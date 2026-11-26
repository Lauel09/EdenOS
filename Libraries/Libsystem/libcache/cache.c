/*
 * D7: clean-room libcache (SDK: /usr/include/cache.h, 2008 Apple Inc.,
 * public API; host behaviour probes in tools/tests/D7-probe4.c).
 *
 * A small pointer-keyed dictionary implementing the public cache.h contract:
 *  - cache_create/set/get/release/destroy return 0 on success;
 *  - cache_get_and_retain returns ENOENT when the key is absent;
 *  - the default callbacks are NULL (pointer identity for keys, no retain).
 * The three exported convenience callbacks have the host-observed behaviour:
 * release_cb_free frees its argument; make_purgeable is a no-op;
 * make_nonpurgeable returns true (1).
 *
 * Apple's private cache_hash_byte_string() is NOT implemented here: no Apple
 * OSS source or public header documents its algorithm.  D7 filed an RE
 * request (coord/s9/RE-REQUESTS.md, D7-4) for it.
 */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <cache.h>

struct cache_entry {
	void *key;
	void *value;
	cache_cost_t cost;
	struct cache_entry *next;
};

struct cache_s {
	struct cache_entry *head;
};

int
cache_create(const char *name, const cache_attributes_t *attrs,
    cache_t **cache_out)
{
	cache_t *c;

	(void)name;
	(void)attrs;
	if (cache_out == NULL)
		return EINVAL;
	c = calloc(1, sizeof(*c));
	if (c == NULL)
		return ENOMEM;
	*cache_out = c;
	return 0;
}

int
cache_set_and_retain(cache_t *cache, void *key, void *value, cache_cost_t cost)
{
	struct cache_entry *e;

	if (cache == NULL || key == NULL)
		return EINVAL;
	for (e = cache->head; e != NULL; e = e->next) {
		if (e->key == key) {
			e->value = value;
			e->cost = cost;
			return 0;
		}
	}
	e = malloc(sizeof(*e));
	if (e == NULL)
		return ENOMEM;
	e->key = key;
	e->value = value;
	e->cost = cost;
	e->next = cache->head;
	cache->head = e;
	return 0;
}

int
cache_get_and_retain(cache_t *cache, void *key, void **value_out)
{
	struct cache_entry *e;

	if (cache == NULL || key == NULL || value_out == NULL)
		return EINVAL;
	for (e = cache->head; e != NULL; e = e->next) {
		if (e->key == key) {
			*value_out = e->value;
			return 0;
		}
	}
	return ENOENT;
}

int
cache_release_value(cache_t *cache, void *value)
{
	(void)cache;
	(void)value;
	return 0;
}

int
cache_destroy(cache_t *cache)
{
	struct cache_entry *e, *next;

	if (cache == NULL)
		return EINVAL;
	for (e = cache->head; e != NULL; e = next) {
		next = e->next;
		free(e);
	}
	free(cache);
	return 0;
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
