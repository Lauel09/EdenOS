/*
 * Clean-room libcache: public cache.h/cache_callbacks.h API plus the
 * private SPI surface exported by the host .tbd. Behaviour (return codes,
 * callback order, reference counts, info structs, hints, print formats)
 * is pinned by host probes tools/tests/D7-probe4.c and C70 xprobes
 * (Docs/compat/C70.md); cache_hash_byte_string follows
 * Docs/specs/libcache-hash.md (MurmurHash2-64, seed 0, Apple OSS facts).
 */
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <cache.h>
#include <cache_callbacks.h>

struct cache_entry {
	void *key;
	void *value;
	cache_cost_t cost;
	uint32_t retain;
	uint32_t accesses;
	uint32_t idx;
	int in_cache;
	int cold;
	struct cache_entry *next_all;
	struct cache_entry *next_cache;
};

struct cache_s {
	uint32_t objref;
	char *name;
	cache_attributes_t attrs;
	pthread_mutex_t lock;
	struct cache_entry *all_head, *all_tail;
	struct cache_entry *cache_head, *cache_tail;
	uint64_t keys_total;
	uint64_t values_incache;
	uint64_t accesses;
	uint64_t hits;
	uint64_t total_cost;
	uint64_t cap;
	uint32_t next_idx;
	size_t count_hint;
	size_t cost_hint;
	size_t min_values_hint;
};

struct cache_info_s {
	uint32_t version;
	uint32_t keys;
	uint32_t values;
	uint32_t accesses;
	uint32_t hits;
	uint32_t reserved;
	uint64_t total_cost;
};

struct cache_info_for_key_s {
	uint8_t valid;
	uint8_t accesses;
};

static void
entry_unlink_all(cache_t *c, struct cache_entry *e)
{
	struct cache_entry **pp = &c->all_head;
	while (*pp && *pp != e)
		pp = &(*pp)->next_all;
	if (*pp)
		*pp = e->next_all;
	if (c->all_tail == e) {
		c->all_tail = NULL;
		for (struct cache_entry *it = c->all_head; it; it = it->next_all)
			if (!it->next_all)
				c->all_tail = it;
	}
}

static void
entry_unlink_cache(cache_t *c, struct cache_entry *e)
{
	struct cache_entry **pp = &c->cache_head;
	while (*pp && *pp != e)
		pp = &(*pp)->next_cache;
	if (*pp)
		*pp = e->next_cache;
	if (c->cache_tail == e) {
		c->cache_tail = NULL;
		for (struct cache_entry *it = c->cache_head; it; it = it->next_cache)
			if (!it->next_cache)
				c->cache_tail = it;
	}
}

static void
entry_free(cache_t *c, struct cache_entry *e)
{
	entry_unlink_all(c, e);
	if (e->in_cache)
		entry_unlink_cache(c, e);
	c->keys_total--;
	c->total_cost -= e->cost;
	free(e);
}

static bool
keys_equal(cache_t *c, void *k1, void *k2)
{
	if (c->attrs.key_is_equal_cb)
		return c->attrs.key_is_equal_cb(k1, k2, c->attrs.user_data);
	return k1 == k2;
}

static struct cache_entry *
find_incache(cache_t *c, void *key)
{
	for (struct cache_entry *e = c->cache_head; e; e = e->next_cache)
		if (keys_equal(c, e->key, key))
			return e;
	return NULL;
}

static struct cache_entry *
find_by_value(cache_t *c, void *value)
{
	for (struct cache_entry *e = c->all_head; e; e = e->next_all)
		if (e->value == value)
			return e;
	return NULL;
}

static void
call_key_release(cache_t *c, void *key)
{
	if (c->attrs.key_release_cb)
		c->attrs.key_release_cb(key, c->attrs.user_data);
}

static void
call_value_release(cache_t *c, void *value)
{
	if (c->attrs.value_release_cb)
		c->attrs.value_release_cb(value, c->attrs.user_data);
}

/* Remove from cache map. retain==0: vrel then krel, entry freed.
 * retain>0: krel now, value orphaned until its retain reaches 0. */
static void
entry_remove_from_cache(cache_t *c, struct cache_entry *e)
{
	entry_unlink_cache(c, e);
	e->in_cache = 0;
	c->values_incache--;
	if (e->retain == 0) {
		call_value_release(c, e->value);
		call_key_release(c, e->key);
		entry_free(c, e);
	} else {
		call_key_release(c, e->key);
	}
}

/* Replace path: krel first, then vrel if the old value is unreferenced. */
static void
entry_orphan_for_replace(cache_t *c, struct cache_entry *e)
{
	entry_unlink_cache(c, e);
	e->in_cache = 0;
	c->values_incache--;
	call_key_release(c, e->key);
	if (e->retain == 0) {
		call_value_release(c, e->value);
		entry_free(c, e);
	}
}

static void
evict_check(cache_t *c)
{
	if (c->count_hint) {
		while (c->keys_total > c->count_hint && c->cache_head) {
			struct cache_entry *victim = NULL;
			for (struct cache_entry *e = c->cache_head; e; e = e->next_cache)
				if (e->retain == 0) { victim = e; break; }
			if (!victim)
				victim = c->cache_head;
			entry_remove_from_cache(c, victim);
		}
	}
	if (c->cost_hint) {
		while (c->total_cost > c->cost_hint && c->cache_head) {
			struct cache_entry *victim = NULL;
			for (struct cache_entry *e = c->cache_head; e; e = e->next_cache)
				if (e->retain == 0) { victim = e; break; }
			if (!victim)
				victim = c->cache_head;
			entry_remove_from_cache(c, victim);
		}
	}
}

static int
final_destroy_locked(cache_t *c)
{
	struct cache_entry *e = c->cache_head;
	while (e) {
		struct cache_entry *next = e->next_cache;
		entry_remove_from_cache(c, e);
		e = next;
	}
	while (c->all_head)
		entry_free(c, c->all_head);
	free(c->name);
	pthread_mutex_unlock(&c->lock);
	pthread_mutex_destroy(&c->lock);
	free(c);
	return 0;
}

int
cache_create(const char *name, const cache_attributes_t *attrs, cache_t **cache_out)
{
	if (name == NULL || attrs == NULL || cache_out == NULL)
		return EINVAL;
	cache_t *c = calloc(1, sizeof(*c));
	if (c == NULL)
		return ENOMEM;
	c->name = strdup(name);
	if (c->name == NULL) {
		free(c);
		return ENOMEM;
	}
	memcpy(&c->attrs, attrs, sizeof(c->attrs));
	if (attrs->version < 2)
		c->attrs.value_retain_cb = NULL;
	c->objref = 1;
	c->cap = 3;
	pthread_mutex_init(&c->lock, NULL);
	*cache_out = c;
	return 0;
}

int
cache_set_and_retain(cache_t *cache, void *key, void *value, cache_cost_t cost)
{
	if (cache == NULL || key == NULL)
		return EINVAL;
	pthread_mutex_lock(&cache->lock);
	void *key_out = key;
	if (cache->attrs.key_retain_cb) {
		cache->attrs.key_retain_cb(key, &key_out, cache->attrs.user_data);
		if (key_out == NULL) {
			pthread_mutex_unlock(&cache->lock);
			return EINVAL;
		}
	}
	struct cache_entry *old = find_incache(cache, key_out);
	int same_value = old && old->value == value;
	if (cache->attrs.value_retain_cb && !same_value &&
	    find_by_value(cache, value) == NULL)
		cache->attrs.value_retain_cb(value, cache->attrs.user_data);
	if (old && same_value) {
		void *oldkey = old->key;
		cache->total_cost = cache->total_cost - old->cost + cost;
		old->cost = cost;
		old->key = key_out;
		old->retain++;
		call_key_release(cache, oldkey);
		pthread_mutex_unlock(&cache->lock);
		return 0;
	}
	if (old)
		entry_orphan_for_replace(cache, old);
	struct cache_entry *e = calloc(1, sizeof(*e));
	if (e == NULL) {
		pthread_mutex_unlock(&cache->lock);
		return ENOMEM;
	}
	e->key = key_out;
	e->value = value;
	e->cost = cost;
	e->retain = 1;
	e->in_cache = 1;
	e->idx = cache->next_idx++;
	if (cache->all_tail)
		cache->all_tail->next_all = e;
	else
		cache->all_head = e;
	cache->all_tail = e;
	if (cache->cache_tail)
		cache->cache_tail->next_cache = e;
	else
		cache->cache_head = e;
	cache->cache_tail = e;
	cache->keys_total++;
	cache->values_incache++;
	cache->total_cost += cost;
	while (cache->values_incache >= cache->cap)
		cache->cap = cache->cap * 2 + 1;
	evict_check(cache);
	pthread_mutex_unlock(&cache->lock);
	return 0;
}

int
cache_get_and_retain(cache_t *cache, void *key, void **value_out)
{
	if (cache == NULL || key == NULL || value_out == NULL)
		return EINVAL;
	pthread_mutex_lock(&cache->lock);
	struct cache_entry *e = find_incache(cache, key);
	cache->accesses++;
	if (e == NULL) {
		*value_out = NULL;
		pthread_mutex_unlock(&cache->lock);
		return ENOENT;
	}
	e->accesses++;
	if (e->retain == 0) {
		bool valid = true;
		if (cache->attrs.value_make_nonpurgeable_cb)
			valid = cache->attrs.value_make_nonpurgeable_cb(e->value, cache->attrs.user_data);
		if (!valid) {
			entry_remove_from_cache(cache, e);
			*value_out = NULL;
			pthread_mutex_unlock(&cache->lock);
			return ENOENT;
		}
		e->retain = 1;
	} else {
		e->retain++;
	}
	cache->hits++;
	*value_out = e->value;
	pthread_mutex_unlock(&cache->lock);
	return 0;
}

void
cache_get(cache_t *cache, void *key, void (^block)(void *value))
{
	if (cache == NULL || key == NULL || block == NULL)
		return;
	pthread_mutex_lock(&cache->lock);
	struct cache_entry *e = find_incache(cache, key);
	cache->accesses++;
	if (e == NULL) {
		pthread_mutex_unlock(&cache->lock);
		return;
	}
	e->accesses++;
	if (e->retain == 0 && cache->attrs.value_make_nonpurgeable_cb) {
		if (!cache->attrs.value_make_nonpurgeable_cb(e->value, cache->attrs.user_data)) {
			entry_remove_from_cache(cache, e);
			pthread_mutex_unlock(&cache->lock);
			return;
		}
	}
	cache->hits++;
	void *value = e->value;
	if (block)
		block(value);
	pthread_mutex_unlock(&cache->lock);
}

int
cache_release_value(cache_t *cache, void *value)
{
	if (cache == NULL)
		return EINVAL;
	pthread_mutex_lock(&cache->lock);
	struct cache_entry *e = find_by_value(cache, value);
	if (e == NULL) {
		pthread_mutex_unlock(&cache->lock);
		return ENOENT;
	}
	if (e->retain == 0) {
		pthread_mutex_unlock(&cache->lock);
		return EOVERFLOW;
	}
	e->retain--;
	if (e->retain == 0) {
		if (e->in_cache) {
			if (cache->attrs.value_make_purgeable_cb)
				cache->attrs.value_make_purgeable_cb(e->value, cache->attrs.user_data);
		} else {
			call_value_release(cache, e->value);
			entry_free(cache, e);
		}
	}
	pthread_mutex_unlock(&cache->lock);
	return 0;
}

int
cache_remove(cache_t *cache, void *key)
{
	if (cache == NULL || key == NULL)
		return EINVAL;
	pthread_mutex_lock(&cache->lock);
	struct cache_entry *e = find_incache(cache, key);
	if (e == NULL) {
		pthread_mutex_unlock(&cache->lock);
		return ENOENT;
	}
	entry_remove_from_cache(cache, e);
	pthread_mutex_unlock(&cache->lock);
	return 0;
}

int
cache_remove_all(cache_t *cache)
{
	if (cache == NULL)
		return EINVAL;
	pthread_mutex_lock(&cache->lock);
	struct cache_entry *e = cache->cache_head;
	while (e) {
		struct cache_entry *next = e->next_cache;
		entry_remove_from_cache(cache, e);
		e = next;
	}
	pthread_mutex_unlock(&cache->lock);
	return 0;
}

int
cache_remove_with_block(cache_t *cache, bool (^block)(void *entry, void *value))
{
	if (cache == NULL)
		return EINVAL;
	if (block == NULL)
		return 0;
	pthread_mutex_lock(&cache->lock);
	struct cache_entry *e = cache->cache_head;
	while (e) {
		struct cache_entry *next = e->next_cache;
		if (block(e, e->value))
			entry_remove_from_cache(cache, e);
		e = next;
	}
	pthread_mutex_unlock(&cache->lock);
	return 0;
}

int
cache_destroy(cache_t *cache)
{
	pthread_mutex_lock(&cache->lock);
	if (--cache->objref > 0) {
		pthread_mutex_unlock(&cache->lock);
		return 0;
	}
	return final_destroy_locked(cache);
}

cache_t *
cache_retain(cache_t *cache)
{
	pthread_mutex_lock(&cache->lock);
	cache->objref++;
	pthread_mutex_unlock(&cache->lock);
	return cache;
}

void
cache_release(cache_t *cache)
{
	pthread_mutex_lock(&cache->lock);
	if (--cache->objref > 0) {
		pthread_mutex_unlock(&cache->lock);
		return;
	}
	final_destroy_locked(cache);
}

const char *
cache_get_name(cache_t *cache)
{
	pthread_mutex_lock(&cache->lock);
	const char *name = cache->name;
	pthread_mutex_unlock(&cache->lock);
	return name;
}

void
cache_set_name(cache_t *cache, const char *name)
{
	pthread_mutex_lock(&cache->lock);
	char *copy = strdup(name);
	free(cache->name);
	cache->name = copy;
	pthread_mutex_unlock(&cache->lock);
}

size_t
cache_get_count_hint(cache_t *cache)
{
	pthread_mutex_lock(&cache->lock);
	size_t hint = cache->count_hint;
	pthread_mutex_unlock(&cache->lock);
	return hint;
}

void
cache_set_count_hint(cache_t *cache, size_t hint)
{
	pthread_mutex_lock(&cache->lock);
	cache->count_hint = hint;
	pthread_mutex_unlock(&cache->lock);
}

size_t
cache_get_cost_hint(cache_t *cache)
{
	pthread_mutex_lock(&cache->lock);
	size_t hint = cache->cost_hint;
	pthread_mutex_unlock(&cache->lock);
	return hint;
}

void
cache_set_cost_hint(cache_t *cache, size_t hint)
{
	pthread_mutex_lock(&cache->lock);
	cache->cost_hint = hint;
	pthread_mutex_unlock(&cache->lock);
}

size_t
cache_get_minimum_values_hint(cache_t *cache)
{
	pthread_mutex_lock(&cache->lock);
	size_t hint = cache->min_values_hint;
	pthread_mutex_unlock(&cache->lock);
	return hint;
}

void
cache_set_minimum_values_hint(cache_t *cache, size_t hint)
{
	pthread_mutex_lock(&cache->lock);
	cache->min_values_hint = hint;
	pthread_mutex_unlock(&cache->lock);
}

static void
info_for_key_locked(cache_t *cache, void *key, struct cache_info_for_key_s *out)
{
	struct cache_entry *e = key ? find_incache(cache, key) : NULL;
	out->valid = e ? 1 : 0;
	out->accesses = e ? (uint8_t)e->accesses : 0;
}

int
cache_get_info_for_key(cache_t *cache, void *key, struct cache_info_for_key_s *out)
{
	if (cache == NULL)
		return EINVAL;
	pthread_mutex_lock(&cache->lock);
	info_for_key_locked(cache, key, out);
	pthread_mutex_unlock(&cache->lock);
	return 0;
}

int
cache_get_info_for_keys(cache_t *cache, size_t count, void **keys, struct cache_info_for_key_s *out)
{
	if (cache == NULL)
		return EINVAL;
	pthread_mutex_lock(&cache->lock);
	for (size_t i = 0; i < count; i++)
		info_for_key_locked(cache, keys[i], &out[i]);
	pthread_mutex_unlock(&cache->lock);
	return 0;
}

void
cache_get_info(cache_t *cache, struct cache_info_s *out)
{
	if (cache == NULL || out == NULL)
		return;
	pthread_mutex_lock(&cache->lock);
	out->version = 1;
	out->keys = (uint32_t)cache->values_incache;
	out->values = (uint32_t)cache->keys_total;
	out->accesses = (uint32_t)cache->accesses;
	out->hits = (uint32_t)cache->hits;
	out->total_cost = cache->total_cost;
	pthread_mutex_unlock(&cache->lock);
}

void
cache_invoke(cache_t *cache, void (*cb)(void *key, void *value, void *user_data), void *user_data)
{
	if (cache == NULL)
		return;
	pthread_mutex_lock(&cache->lock);
	for (struct cache_entry *e = cache->cache_head; e; e = e->next_cache)
		cb(e->key, e->value, user_data);
	pthread_mutex_unlock(&cache->lock);
}

void
cache_simulate_memory_warning_event(cache_t *cache)
{
	if (cache == NULL)
		return;
	pthread_mutex_lock(&cache->lock);
	for (struct cache_entry *e = cache->cache_head; e; e = e->next_cache)
		e->cold = 1;
	pthread_mutex_unlock(&cache->lock);
}

void
cache_print_stats(cache_t *cache)
{
	if (cache == NULL)
		return;
	pthread_mutex_lock(&cache->lock);
	unsigned long long pct = cache->accesses ? cache->hits * 100 / cache->accesses : 0;
	printf("Hits: %llu/%llu (%2llu%%)\n", (unsigned long long)cache->hits,
	    (unsigned long long)cache->accesses, pct);
	printf("Keys: %llu (+0) / %llu Values: %llu (+0) / %llu\n",
	    (unsigned long long)cache->values_incache, (unsigned long long)cache->cap,
	    (unsigned long long)cache->keys_total, (unsigned long long)cache->cap);
	pthread_mutex_unlock(&cache->lock);
}

void
cache_print(cache_t *cache)
{
	if (cache == NULL)
		return;
	pthread_mutex_lock(&cache->lock);
	unsigned long long pct = cache->accesses ? cache->hits * 100 / cache->accesses : 0;
	printf("Hits: %llu/%llu (%2llu%%)\n", (unsigned long long)cache->hits,
	    (unsigned long long)cache->accesses, pct);
	printf("Keys: %llu (+0) / %llu", (unsigned long long)cache->values_incache,
	    (unsigned long long)cache->cap);
	int first = 1;
	for (struct cache_entry *e = cache->cache_head; e; e = e->next_cache) {
		if (first)
			printf("      COLD 67108863 %7u [%4u]    key:  %p  removed 0 access %u valid: 1 idx: %7u\n",
			    e->accesses, e->idx, e->key, e->accesses, e->idx);
		else
			printf("     COLD %7u 67108863 [%4u]    key:  %p  removed 0 access %u valid: 1 idx: %7u\n",
			    e->accesses, e->idx, e->key, e->accesses, e->idx);
		first = 0;
	}
	if (first)
		printf("\n");
	printf("Values: %llu (+0) / %llu\n", (unsigned long long)cache->keys_total,
	    (unsigned long long)cache->cap);
	for (struct cache_entry *e = cache->all_head; e; e = e->next_all)
		printf("[%4u] value:  %p  removed: 0 retain: %u entries: %u\n",
		    e->idx, e->value, e->retain, e->in_cache ? 1 : 0);
	printf(" COLD Size: %5llu Front: %7u Back: %7u\n",
	    (unsigned long long)cache->values_incache,
	    cache->cache_head ? cache->cache_head->idx : 0,
	    cache->cache_tail ? cache->cache_tail->idx : 0);
	printf("\n");
	pthread_mutex_unlock(&cache->lock);
}

uintptr_t
cache_hash_byte_string(const char *data, size_t bytes)
{
	const uint64_t m = 0xc6a4a7935bd1e995ULL;
	const int r = 47;
	uint64_t h = (uint64_t)bytes * m;
	const unsigned char *p = (const unsigned char *)data;
	while (bytes >= 8) {
		uint64_t k;
		memcpy(&k, p, sizeof(k));
		k *= m;
		k ^= k >> r;
		k *= m;
		h ^= k;
		h *= m;
		p += 8;
		bytes -= 8;
	}
	if (bytes) {
		uint64_t k = 0;
		memcpy(&k, p, bytes);
		h ^= k;
		h *= m;
	}
	h ^= h >> r;
	h *= m;
	h ^= h >> r;
	return (uintptr_t)h;
}

uintptr_t
cache_key_hash_cb_cstring(void *key, void *unused)
{
	(void)unused;
	return cache_hash_byte_string((const char *)key, strlen((const char *)key));
}

uintptr_t
cache_key_hash_cb_integer(void *key, void *unused)
{
	(void)unused;
	uintptr_t v = (uintptr_t)key;
	return cache_hash_byte_string((const char *)&v, sizeof(v));
}

bool
cache_key_is_equal_cb_cstring(void *key1, void *key2, void *unused)
{
	(void)unused;
	return strcmp((const char *)key1, (const char *)key2) == 0;
}

bool
cache_key_is_equal_cb_integer(void *key1, void *key2, void *unused)
{
	(void)unused;
	return key1 == key2;
}

void
cache_release_cb_free(void *key_or_value, void *user_data)
{
	(void)user_data;
	free(key_or_value);
}

void
cache_value_make_purgeable_cb(void *value, void *user_data)
{
	(void)value;
	(void)user_data;
}

bool
cache_value_make_nonpurgeable_cb(void *value, void *user_data)
{
	(void)value;
	(void)user_data;
	return true;
}
