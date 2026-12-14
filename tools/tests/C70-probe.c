// SPDX-License-Identifier: MPL-2.0
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <cache.h>
#include <cache_callbacks.h>

typedef struct cache_info_s {
	uint32_t version, keys, values, accesses, hits, reserved;
	uint64_t total_cost;
} cache_info_t;
typedef struct cache_info_for_key_s { uint8_t valid, accesses; } cache_info_for_key_t;

extern void cache_get(cache_t *, void *, void (^)(void *));
extern cache_t *cache_retain(cache_t *);
extern void cache_release(cache_t *);
extern const char *cache_get_name(cache_t *);
extern void cache_set_name(cache_t *, const char *);
extern size_t cache_get_count_hint(cache_t *);
extern void cache_set_count_hint(cache_t *, size_t);
extern size_t cache_get_cost_hint(cache_t *);
extern void cache_set_cost_hint(cache_t *, size_t);
extern size_t cache_get_minimum_values_hint(cache_t *);
extern void cache_set_minimum_values_hint(cache_t *, size_t);
extern void cache_get_info(cache_t *, cache_info_t *);
extern int cache_get_info_for_key(cache_t *, void *, cache_info_for_key_t *);
extern int cache_get_info_for_keys(cache_t *, size_t, void **, cache_info_for_key_t *);
extern void cache_invoke(cache_t *, void (*)(void *, void *, void *), void *);
extern int cache_remove_with_block(cache_t *, bool (^)(void *, void *));
extern void cache_print(cache_t *);
extern void cache_print_stats(cache_t *);
extern void cache_simulate_memory_warning_event(cache_t *);

#define UD ((void *)0xC70)
static bool NP;
static char logbuf[16384];
static int nlog;
static struct { void *p; const char *n; } tags[64];
static int ntags;
static void regtag(void *p, const char *n) { tags[ntags].p = p; tags[ntags].n = n; ntags++; }
static const char *tagof(void *p) {
	if (p == NULL) return "NULL";
	for (int i = 0; i < ntags; i++) if (tags[i].p == p) return tags[i].n;
	return "?";
}
static void lg(const char *s, void *a) {
	int m = snprintf(logbuf + nlog, sizeof(logbuf) - nlog, "%s:%s;", s, tagof(a));
	if (m > 0) nlog += m;
}
#define RESETLOG() do { nlog = 0; logbuf[0] = 0; } while (0)
static void kretain(void *ki, void **ko, void *ud) { lg(ud == UD ? "kretain" : "kretainBAD", ki); if (ko) *ko = ki; }
static void krel(void *k, void *ud) { (void)ud; lg("krel", k); }
static void vrel(void *v, void *ud) { (void)ud; lg("vrel", v); }
static void vretain(void *v, void *ud) { lg(ud == UD ? "vretain" : "vretainBAD", v); }
static void vpurge(void *v, void *ud) { (void)ud; lg("vpurge", v); }
static bool vnonpurge(void *v, void *ud) { (void)ud; lg("vnonpurge", v); return NP; }
static void kret_null(void *ki, void **ko, void *ud) { (void)ki; (void)ud; *ko = NULL; }

static cache_t *mkc(int ver) {
	cache_attributes_t a;
	memset(&a, 0, sizeof(a));
	a.version = ver;
	a.key_retain_cb = kretain;
	a.key_release_cb = krel;
	a.value_release_cb = vrel;
	a.value_make_purgeable_cb = vpurge;
	a.value_make_nonpurgeable_cb = vnonpurge;
	a.value_retain_cb = vretain;
	a.user_data = UD;
	cache_t *c = NULL;
	int r = cache_create("com.c70.probe", &a, &c);
	if (r != 0 || !c) printf("C70:mkc FAIL r=%d\n", r);
	return c;
}

static cache_t *C;
static int GK1, GK2, GV1, GV2;
static int blk_calls;
static void *blk_last;
static void blk1(void *v) { blk_calls++; blk_last = v; }

static void invcb(void *k, void *v, void *ud) {
	(void)v; (void)ud;
	blk_calls++;
	blk_last = (void *)((uintptr_t)blk_last + (uintptr_t)tagof(k)[1]);
}
static bool rmblk_fn(void *a, void *b) {
	(void)a;
	blk_calls++;
	return b == &GV1;
}

static int crash_sig(void (*f)(void)) {
	pid_t p = fork();
	if (p == 0) { f(); _exit(42); }
	int st; waitpid(p, &st, 0);
	return WIFSIGNALED(st) ? WTERMSIG(st) : 0;
}
static void do_eq_null(void) { (void)cache_key_is_equal_cb_cstring(NULL, NULL, NULL); }
static void do_hc_null(void) { (void)cache_key_hash_cb_cstring(NULL, NULL); }

int main(void) {
	setbuf(stdout, NULL);
	NP = true;
	regtag(&GK1, "k1"); regtag(&GK2, "k2"); regtag(&GV1, "v1"); regtag(&GV2, "v2");

	/* A: create NULLs */
	{
		cache_attributes_t a; memset(&a, 0, sizeof(a)); a.version = 2;
		cache_t *c = (cache_t *)1;
		int r1 = cache_create(NULL, &a, &c);
		int r2 = cache_create("x.y", NULL, &c);
		int r3 = cache_create(NULL, NULL, &c);
		int r4 = cache_create("x.y", &a, NULL);
		printf("C70:create_nulls r=%d,%d,%d,%d untouched=%d\n", r1, r2, r3, r4, c == (cache_t *)1);
	}

	/* B: basic lifecycle */
	C = mkc(2);
	{
		void *o = NULL;
		RESETLOG();
		int r = cache_set_and_retain(C, &GK1, &GV1, 1);
		printf("C70:set r=%d log=[%s]\n", r, logbuf); RESETLOG();
		r = cache_release_value(C, &GV1);
		printf("C70:rel_purge r=%d log=[%s]\n", r, logbuf); RESETLOG();
		blk_calls = 0; blk_last = NULL;
		void (^blk)(void *) = ^(void *v) { blk1(v); };
		cache_get(C, &GK1, blk);
		printf("C70:cg_purged blk=%d eq=%d log=[%s]\n", blk_calls, blk_last == &GV1, logbuf); RESETLOG();
		r = cache_release_value(C, &GV1);
		printf("C70:rel_extra r=%d log=[%s]\n", r, logbuf); RESETLOG();
		r = cache_get_and_retain(C, &GK1, &o);
		printf("C70:get_revived r=%d eq=%d log=[%s]\n", r, o == &GV1, logbuf); RESETLOG();
		r = cache_release_value(C, &GV1);
		printf("C70:rel_purge2 r=%d log=[%s]\n", r, logbuf); RESETLOG();
		r = cache_destroy(C);
		printf("C70:destroy r=%d log=[%s]\n", r, logbuf);
	}

	/* C: replace */
	C = mkc(2);
	{
		void *o = NULL; RESETLOG();
		cache_set_and_retain(C, &GK1, &GV1, 1); RESETLOG();
		int r = cache_set_and_retain(C, &GK1, &GV2, 2);
		printf("C70:replace r=%d log=[%s]\n", r, logbuf); RESETLOG();
		r = cache_get_and_retain(C, &GK1, &o);
		printf("C70:replace_get r=%d eqv2=%d\n", r, o == &GV2);
		r = cache_destroy(C);
		printf("C70:replace_destroy r=%d log=[%s]\n", r, logbuf);
	}

	/* D: same-value replace */
	C = mkc(2);
	{
		RESETLOG();
		cache_set_and_retain(C, &GK1, &GV1, 1); RESETLOG();
		int r = cache_set_and_retain(C, &GK1, &GV1, 3);
		printf("C70:sameval_replace r=%d log=[%s]\n", r, logbuf); RESETLOG();
		r = cache_release_value(C, &GV1);
		printf("C70:sameval_rel1 r=%d log=[%s]\n", r, logbuf); RESETLOG();
		r = cache_release_value(C, &GV1);
		printf("C70:sameval_rel2 r=%d log=[%s]\n", r, logbuf); RESETLOG();
		r = cache_destroy(C);
		printf("C70:sameval_destroy r=%d log=[%s]\n", r, logbuf);
	}

	/* E: remove / orphan */
	C = mkc(2);
	{
		void *o = NULL; RESETLOG();
		cache_set_and_retain(C, &GK1, &GV1, 1);
		cache_set_and_retain(C, &GK2, &GV2, 1);
		cache_get_and_retain(C, &GK2, &o);
		RESETLOG();
		int r = cache_remove(C, &GK1);
		printf("C70:remove r=%d log=[%s]\n", r, logbuf); RESETLOG();
		r = cache_get_and_retain(C, &GK1, &o);
		printf("C70:remove_getmiss r=%d\n", r);
		r = cache_release_value(C, &GV1);
		printf("C70:remove_rel_orphan r=%d log=[%s]\n", r, logbuf); RESETLOG();
		r = cache_remove_all(C);
		printf("C70:remove_all r=%d log=[%s]\n", r, logbuf); RESETLOG();
		r = cache_release_value(C, &GV2);
		printf("C70:removeall_rel1 r=%d log=[%s]\n", r, logbuf); RESETLOG();
		r = cache_release_value(C, &GV2);
		printf("C70:removeall_rel2 r=%d log=[%s]\n", r, logbuf); RESETLOG();
		r = cache_destroy(C);
		printf("C70:remove_destroy r=%d log=[%s]\n", r, logbuf);
	}

	/* F: nonpurgeable false */
	C = mkc(2);
	{
		void *o = NULL; NP = false; RESETLOG();
		cache_set_and_retain(C, &GK1, &GV1, 1);
		cache_get_and_retain(C, &GK1, &o);
		cache_release_value(C, &GV1);
		cache_release_value(C, &GV1);
		RESETLOG();
		int r = cache_get_and_retain(C, &GK1, &o);
		printf("C70:nonpurge_false_get r=%d log=[%s]\n", r, logbuf); RESETLOG();
		cache_print_stats(C);
		NP = true;
		cache_destroy(C);
	}

	/* G: cache_get */
	C = mkc(2);
	{
		void (^blk)(void *) = ^(void *v) { blk1(v); };
		cache_set_and_retain(C, &GK1, &GV1, 1);
		cache_set_and_retain(C, &GK2, &GV2, 1);
		blk_calls = 0; blk_last = NULL;
		cache_get(C, &GK1, blk);
		printf("C70:cg_hit blk=%d eq=%d\n", blk_calls, blk_last == &GV1);
		blk_calls = 0;
		cache_get(C, (void *)0xdead, blk);
		printf("C70:cg_miss blk=%d\n", blk_calls);
		cache_get(C, &GK1, NULL);
		cache_print_stats(C);
		cache_info_for_key_t fk;
		memset(&fk, 0xAA, sizeof(fk));
		cache_get_info_for_key(C, &GK1, &fk);
		printf("C70:cg_fk valid=%u accesses=%u\n", fk.valid, fk.accesses);
		cache_destroy(C);
	}

	/* H: hints */
	C = mkc(2);
	{
		printf("C70:hints_default count=%zu cost=%zu min=%zu\n",
		    cache_get_count_hint(C), cache_get_cost_hint(C), cache_get_minimum_values_hint(C));
		cache_set_count_hint(C, 42);
		cache_set_cost_hint(C, 777);
		cache_set_minimum_values_hint(C, 5);
		printf("C70:hints_set count=%zu cost=%zu min=%zu\n",
		    cache_get_count_hint(C), cache_get_cost_hint(C), cache_get_minimum_values_hint(C));
		cache_set_count_hint(C, 0);
		cache_set_cost_hint(C, 0);
		cache_set_minimum_values_hint(C, 0);
		printf("C70:hints_zero count=%zu cost=%zu min=%zu\n",
		    cache_get_count_hint(C), cache_get_cost_hint(C), cache_get_minimum_values_hint(C));
		cache_destroy(C);
	}

	/* I: info + for_key(s) */
	C = mkc(2);
	{
		cache_info_t inf;
		void *o = NULL;
		memset(&inf, 0xAA, sizeof(inf));
		cache_get_info(C, &inf);
		printf("C70:info_empty ver=%u keys=%u values=%u acc=%u hits=%u cost=%llu\n",
		    inf.version, inf.keys, inf.values, inf.accesses, inf.hits, (unsigned long long)inf.total_cost);
		cache_set_and_retain(C, &GK1, &GV1, 5);
		cache_set_and_retain(C, &GK2, &GV2, 7);
		cache_get_and_retain(C, &GK1, &o);
		cache_get_and_retain(C, (void *)0xdead, &o);
		memset(&inf, 0xAA, sizeof(inf));
		cache_get_info(C, &inf);
		printf("C70:info_2elem ver=%u keys=%u values=%u acc=%u hits=%u cost=%llu\n",
		    inf.version, inf.keys, inf.values, inf.accesses, inf.hits, (unsigned long long)inf.total_cost);
		cache_info_for_key_t fk[3];
		void *keys3[3] = { &GK1, &GK2, (void *)0xdead };
		memset(fk, 0xAA, sizeof(fk));
		cache_get_info_for_keys(C, 3, keys3, fk);
		printf("C70:fks k1=%u/%u k2=%u/%u miss=%u/%u\n", fk[0].valid, fk[0].accesses,
		    fk[1].valid, fk[1].accesses, fk[2].valid, fk[2].accesses);
		cache_remove(C, &GK2);
		memset(&inf, 0xAA, sizeof(inf));
		cache_get_info(C, &inf);
		printf("C70:info_orphan keys=%u values=%u cost=%llu\n", inf.keys, inf.values,
		    (unsigned long long)inf.total_cost);
		cache_release_value(C, &GV2);
		memset(&inf, 0xAA, sizeof(inf));
		cache_get_info(C, &inf);
		printf("C70:info_orphan_released keys=%u values=%u cost=%llu\n", inf.keys, inf.values,
		    (unsigned long long)inf.total_cost);
		cache_destroy(C);
	}

	/* J: hash + equal callbacks */
	{
		printf("C70:hash_empty=0x%llx\n", (unsigned long long)cache_hash_byte_string("", 0));
		printf("C70:hash_abc=0x%llx\n", (unsigned long long)cache_hash_byte_string("abc", 3));
		printf("C70:hash_abcdefgh=0x%llx\n", (unsigned long long)cache_hash_byte_string("abcdefgh", 8));
		printf("C70:hash_nul=0x%llx\n", (unsigned long long)cache_hash_byte_string("\x00", 1));
		printf("C70:hash_ff=0x%llx\n", (unsigned long long)cache_hash_byte_string("\xff", 1));
		printf("C70:hash_hello=0x%llx\n", (unsigned long long)cache_hash_byte_string("hello", 5));
		printf("C70:hash_9=0x%llx\n", (unsigned long long)cache_hash_byte_string("abcdefghi", 9));
		printf("C70:hash_16=0x%llx\n", (unsigned long long)cache_hash_byte_string("abcdefghijklmnop", 16));
		{
			const char binbuf[10] = { 0, 1, 2, 3, 0, 5, 6, 7, 8, 9 };
			printf("C70:hash_bin10=0x%llx\n", (unsigned long long)cache_hash_byte_string(binbuf, 10));
		}
		uintptr_t one = 1, big = 0xdeadbeef;
		printf("C70:hc_str_eq=%d hc_int1_eq=%d hc_intbig_eq=%d\n",
		    cache_key_hash_cb_cstring("abc", NULL) == cache_hash_byte_string("abc", 3),
		    cache_key_hash_cb_integer((void *)1, NULL) == cache_hash_byte_string((const char *)&one, 8),
		    cache_key_hash_cb_integer((void *)(uintptr_t)0xdeadbeef, NULL) == cache_hash_byte_string((const char *)&big, 8));
		printf("C70:eq_str same=%d diff=%d prefix=%d eq_int=%d/%d\n",
		    cache_key_is_equal_cb_cstring("abc", "abc", NULL),
		    cache_key_is_equal_cb_cstring("abc", "abd", NULL),
		    cache_key_is_equal_cb_cstring("ab", "abc", NULL),
		    cache_key_is_equal_cb_integer((void *)5, (void *)5, NULL),
		    cache_key_is_equal_cb_integer((void *)5, (void *)6, NULL));
		printf("C70:crash_eq_null sig=%d\n", crash_sig(do_eq_null));
		printf("C70:crash_hc_null sig=%d\n", crash_sig(do_hc_null));
	}

	/* K: invoke */
	C = mkc(2);
	{
		void *o = NULL;
		cache_set_and_retain(C, &GK1, &GV1, 1);
		cache_set_and_retain(C, &GK2, &GV2, 1);
		cache_get_and_retain(C, &GK1, &o);
		cache_release_value(C, &GV1);
		cache_release_value(C, &GV1);
		blk_calls = 0; blk_last = NULL;
		cache_invoke(C, invcb, UD);
		printf("C70:invoke count=%d tagsum=%d\n", blk_calls, (int)(uintptr_t)blk_last);
		cache_destroy(C);
	}

	/* L: remove_with_block */
	C = mkc(2);
	{
		void *o = NULL;
		cache_set_and_retain(C, &GK1, &GV1, 1);
		cache_set_and_retain(C, &GK2, &GV2, 1);
		RESETLOG();
		bool (^blk)(void *, void *) = ^bool(void *a, void *b) { return rmblk_fn(a, b); };
		blk_calls = 0;
		int r = cache_remove_with_block(C, blk);
		printf("C70:rmblk r=%d calls=%d log=[%s]\n", r, blk_calls, logbuf); RESETLOG();
		printf("C70:rmblk_after k1miss=%d k2hit=%d\n",
		    cache_get_and_retain(C, &GK1, &o) == ENOENT,
		    cache_get_and_retain(C, &GK2, &o) == 0 && o == &GV2);
		cache_destroy(C);
	}

	/* M: eviction by count hint */
	C = mkc(2);
	{
		static int ks[6], vs[6];
		regtag(&ks[0], "ek0"); regtag(&ks[3], "ek3");
		void *o = NULL;
		cache_set_count_hint(C, 2);
		for (int i = 0; i < 3; i++) {
			cache_set_and_retain(C, &ks[i], &vs[i], 1);
			int present = 0;
			for (int j = 0; j <= i; j++) if (cache_get_and_retain(C, &ks[j], &o) == 0) present++;
			printf("C70:evict_count insert%d present=%d\n", i, present);
		}
		cache_set_count_hint(C, 100);
		cache_set_and_retain(C, &ks[3], &vs[3], 1);
		printf("C70:evict_count_raised present=%d\n", cache_get_and_retain(C, &ks[3], &o) == 0);
		cache_destroy(C);
	}

	/* N: eviction by cost hint */
	C = mkc(2);
	{
		static int ks[4], vs[4];
		void *o = NULL;
		cache_set_cost_hint(C, 10);
		for (int i = 0; i < 3; i++) {
			cache_set_and_retain(C, &ks[i], &vs[i], 6);
			int present = 0;
			for (int j = 0; j <= i; j++) if (cache_get_and_retain(C, &ks[j], &o) == 0) present++;
			printf("C70:evict_cost insert%d present=%d\n", i, present);
		}
		cache_destroy(C);
	}

	/* O: destroy with retained cache object */
	C = mkc(2);
	{
		void *o = NULL;
		cache_set_and_retain(C, &GK1, &GV1, 1);
		printf("C70:retain_same=%d\n", cache_retain(C) == C);
		int r = cache_destroy(C);
		int gr = cache_get_and_retain(C, &GK1, &o);
		printf("C70:destroy_retained r=%d get_r=%d eq=%d\n", r, gr, o == &GV1);
		cache_release(C);
		printf("C70:destroy_retained_released\n");
	}

	/* P: key_retain NULL-out */
	{
		cache_attributes_t a;
		memset(&a, 0, sizeof(a));
		a.version = 2;
		a.key_retain_cb = kret_null;
		a.key_release_cb = krel;
		cache_t *c2 = NULL;
		cache_create("com.c70.knull", &a, &c2);
		void *o = NULL; RESETLOG();
		int r = cache_set_and_retain(c2, &GK1, &GV1, 1);
		printf("C70:keyretain_nullout set=%d get=%d\n", r, cache_get_and_retain(c2, &GK1, &o));
		cache_destroy(c2);
	}

	/* Q: cstring keys */
	{
		cache_attributes_t a;
		memset(&a, 0, sizeof(a));
		a.version = 2;
		a.key_hash_cb = cache_key_hash_cb_cstring;
		a.key_is_equal_cb = cache_key_is_equal_cb_cstring;
		a.key_release_cb = krel;
		a.value_release_cb = vrel;
		a.user_data = UD;
		cache_t *c2 = NULL;
		cache_create("com.c70.str", &a, &c2);
		char *s1 = strdup("alpha");
		char s2[] = "alpha";
		char s3[] = "alpha";
		regtag(s1, "ks");
		void *o = NULL; RESETLOG();
		int r1 = cache_set_and_retain(c2, s1, &GV1, 1);
		int r2 = cache_get_and_retain(c2, s2, &o);
		printf("C70:cstring set=%d get_otherptr=%d eq=%d\n", r1, r2, o == &GV1);
		int r3 = cache_remove(c2, s3);
		printf("C70:cstring_remove_otherptr=%d log=[%s]\n", r3, logbuf); RESETLOG();
		cache_destroy(c2);
		free(s1);
	}

	/* R: attrs version 1 (no value_retain) */
	C = mkc(1);
	{
		RESETLOG();
		int r = cache_set_and_retain(C, &GK1, &GV1, 1);
		printf("C70:v1_set r=%d log=[%s]\n", r, logbuf);
		cache_destroy(C);
	}

	/* S: name */
	C = mkc(2);
	{
		const char *n = cache_get_name(C);
		printf("C70:name_initial=%s\n", n ? n : "(null)");
		cache_set_name(C, "com.c70.new");
		n = cache_get_name(C);
		printf("C70:name_after_set=%s\n", n ? n : "(null)");
		char buf[32];
		strcpy(buf, "com.c70.buf");
		cache_set_name(C, buf);
		buf[0] = 'X';
		n = cache_get_name(C);
		printf("C70:name_copied=%s\n", n ? n : "(null)");
		cache_destroy(C);
	}

	/* T: simulate + print (body redirected away; addresses vary) */
	C = mkc(2);
	{
		void *o = NULL;
		cache_set_and_retain(C, &GK1, &GV1, 1);
		cache_set_and_retain(C, &GK2, &GV2, 1);
		cache_simulate_memory_warning_event(C);
		int gr = cache_get_and_retain(C, &GK1, &o);
		int saved = dup(1);
		int devnull = open("/dev/null", O_WRONLY);
		dup2(devnull, 1);
		cache_print(C);
		dup2(saved, 1);
		close(saved);
		close(devnull);
		printf("C70:simulate_print get_after_sim=%d eq=%d printed=1\n", gr, o == &GV1);
		cache_print_stats(C);
		cache_destroy(C);
	}

	/* U: NULL-arg return codes (non-crashing ones) */
	C = mkc(2);
	{
		void *o = NULL;
		int dummy = 3;
		cache_info_for_key_t fk;
		cache_info_t inf;
		void *keys1[1] = { &GK1 };
		bool (^blk)(void *, void *) = ^bool(void *a, void *b) { (void)a; (void)b; return false; };
		printf("C70:nulls se_cache=%d se_key=%d gr_cache=%d gr_key=%d gr_out=%d\n",
		    cache_set_and_retain(NULL, &GK1, &GV1, 1),
		    cache_set_and_retain(C, NULL, &GV1, 1),
		    cache_get_and_retain(NULL, &GK1, &o),
		    cache_get_and_retain(C, NULL, &o),
		    cache_get_and_retain(C, &GK1, NULL));
		printf("C70:nulls2 rm_cache=%d rm_key=%d ra_cache=%d rv_cache=%d rv_unknown=%d rv_nullval=%d\n",
		    cache_remove(NULL, &GK1),
		    cache_remove(C, NULL),
		    cache_remove_all(NULL),
		    cache_release_value(NULL, &GV1),
		    cache_release_value(C, &dummy),
		    cache_release_value(C, NULL));
		printf("C70:nulls3 fk_cache=%d fks_cache=%d rmblk_cache=%d rmblk_nullblk=%d\n",
		    cache_get_info_for_key(NULL, &GK1, &fk),
		    cache_get_info_for_keys(NULL, 1, keys1, &fk),
		    cache_remove_with_block(NULL, blk),
		    cache_remove_with_block(C, NULL));
		cache_destroy(C);
	}

	printf("C70:DONE\n");
	return 0;
}
