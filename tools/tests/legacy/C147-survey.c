/*
 * C147 survey - public malloc surface, macOS host vs Eden libsystem_malloc.
 *
 * Loads the Eden dylib with dlopen(RTLD_LAZY|RTLD_LOCAL) and calls its
 * exported entry points next to the host's own, section by section in a
 * forked child so one crash cannot hide the rest.  Prints one
 * "s<sec>.<id> h=<host> e=<eden> <EQ|NE>" line per fact.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <errno.h>
#include <dlfcn.h>
#include <malloc/malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <mach/mach.h>

extern boolean_t malloc_claimed_address(const void *);
static void *(*h_reallocarray)(void *, size_t, size_t);

static void *eh;

static void *(*e_malloc)(size_t);
static void *(*e_calloc)(size_t, size_t);
static void *(*e_realloc)(void *, size_t);
static void (*e_free)(void *);
static size_t (*e_malloc_size)(const void *);
static size_t (*e_malloc_good_size)(size_t);
static void *(*e_valloc)(size_t);
static int (*e_posix_memalign)(void **, size_t, size_t);
static void *(*e_aligned_alloc)(size_t, size_t);
static void *(*e_reallocarray)(void *, size_t, size_t);
static void *(*e_reallocf)(void *, size_t);
static malloc_zone_t *(*e_default_zone)(void);
static malloc_zone_t *(*e_create_zone)(vm_size_t, unsigned);
static void (*e_destroy_zone)(malloc_zone_t *);
static malloc_zone_t *(*e_from_ptr)(const void *);
static void *(*e_zone_malloc)(malloc_zone_t *, size_t);
static void *(*e_zone_calloc)(malloc_zone_t *, size_t, size_t);
static void *(*e_zone_realloc)(malloc_zone_t *, void *, size_t);
static void (*e_zone_free)(malloc_zone_t *, void *);
static void *(*e_zone_memalign_p)(malloc_zone_t *, size_t, size_t);
static boolean_t (*e_enable_discharge)(malloc_zone_t *);
static void (*e_disable_discharge)(malloc_zone_t *);
static void (*e_discharge)(malloc_zone_t *, void *);
static size_t (*e_zone_pressure_relief)(malloc_zone_t *, size_t);
static unsigned (*e_zone_batch_malloc)(malloc_zone_t *, size_t, void **, unsigned);
static void (*e_zone_batch_free)(malloc_zone_t *, void **, unsigned);
static void (*e_set_zone_name)(malloc_zone_t *, const char *);
static const char *(*e_get_zone_name)(malloc_zone_t *);
static void (*e_zone_statistics)(malloc_zone_t *, malloc_statistics_t *);
static boolean_t (*e_zone_check)(malloc_zone_t *);
static void *(*e_zone_malloc_with_options)(malloc_zone_t *, size_t, size_t, uint64_t);
static boolean_t (*e_claimed_address)(const void *);
static malloc_zone_t *(*e_purgeable_zone)(void);
static void (*e_make_purgeable)(void *);
static int (*e_make_nonpurgeable)(void *);
static void (*e_memory_event)(unsigned long);

static void
rec(const char *id, const char *h, const char *e)
{
	printf("%s h=%s e=%s %s\n", id, h, e, strcmp(h, e) == 0 ? "EQ" : "NE");
}

static void
recn(const char *id, long long h, long long e)
{
	char hb[64], eb[64];
	snprintf(hb, sizeof hb, "%lld", h);
	snprintf(eb, sizeof eb, "%lld", e);
	rec(id, hb, eb);
}

static void
recs(const char *id, const char *h, const char *e)
{
	rec(id, h ? h : "(null)", e ? e : "(null)");
}

/* ---- s1: malloc_size / malloc_good_size over the class range ---- */
static void s1(void)
{
	static const size_t sizes[] = {
		0, 1, 2, 3, 4, 7, 8, 9, 15, 16, 17, 24, 32, 48, 63, 64, 65,
		100, 112, 113, 128, 129, 144, 160, 192, 240, 241, 256, 257,
		272, 320, 384, 500, 512, 1000, 1008, 1024, 1025, 2048,
		4095, 4096, 4097, 8192, 8193, 10240, 12000, 16384, 20000,
		32768, 65536, 1 << 20, (1 << 20) + 1, 4 << 20, 16 << 20,
		32 << 20, (32 << 20) + 1, 64 << 20,
	};
	char id[64];
	for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
		size_t n = sizes[i];
		void *hp = malloc(n), *ep = e_malloc(n);
		snprintf(id, sizeof id, "good.%zu", n);
		recn(id, (long long)malloc_good_size(n), (long long)e_malloc_good_size(n));
		snprintf(id, sizeof id, "size.%zu", n);
		recn(id, (long long)malloc_size(hp), (long long)e_malloc_size(ep));
		snprintf(id, sizeof id, "nonnull.%zu", n);
		recn(id, hp != NULL, ep != NULL);
		free(hp);
		e_free(ep);
	}
}

/* ---- s2: malloc/calloc/valloc edge cases ---- */
static void s2(void)
{
	void *a = malloc(0), *b = malloc(0);
	void *c = e_malloc(0), *d = e_malloc(0);
	recn("malloc0.distinct", a != b, c != d);
	recn("malloc0.nonnull", a != NULL && b != NULL, c != NULL && d != NULL);
	free(a); free(b); e_free(c); e_free(d);

	errno = 0; void *h = malloc((size_t)-1); int he = errno;
	errno = 0; void *e = e_malloc((size_t)-1); int ee = errno;
	recn("malloc.max.null", h == NULL, e == NULL);
	recn("malloc.max.errno", he, ee);

	he = ee = 0;
	errno = 0; h = calloc((size_t)-1, 2); he = errno;
	errno = 0; e = e_calloc((size_t)-1, 2); ee = errno;
	recn("calloc.overflow.null", h == NULL, e == NULL);
	recn("calloc.overflow.errno", he, ee);

	errno = 0; h = calloc((size_t)-1 / 2, 3); he = errno;
	errno = 0; e = e_calloc((size_t)-1 / 2, 3); ee = errno;
	recn("calloc.overflow2.null", h == NULL, e == NULL);
	recn("calloc.overflow2.errno", he, ee);

	errno = 0; h = calloc(0, 0); he = errno;
	errno = 0; e = e_calloc(0, 0); ee = errno;
	recn("calloc.0.nonnull", h != NULL, e != NULL);
	recn("calloc.0.errno", he, ee);
	free(h); e_free(e);

	h = valloc(0); e = e_valloc(0);
	recn("valloc0.nonnull", h != NULL, e != NULL);
	recn("valloc0.pagealigned", ((uintptr_t)h % (uintptr_t)sysconf(_SC_PAGESIZE)) == 0,
	    ((uintptr_t)e % (uintptr_t)sysconf(_SC_PAGESIZE)) == 0);
	free(h); e_free(e);

	h = valloc(1); e = e_valloc(1);
	recn("valloc1.pagealigned", ((uintptr_t)h % (uintptr_t)sysconf(_SC_PAGESIZE)) == 0,
	    ((uintptr_t)e % (uintptr_t)sysconf(_SC_PAGESIZE)) == 0);
	recn("valloc1.size_ge", malloc_size(h) >= 1, e_malloc_size(e) >= 1);
	free(h); e_free(e);
}

/* ---- s3: realloc / reallocarray / reallocf edges ---- */
static void s3(void)
{
	void *h = realloc(NULL, 0), *e = e_realloc(NULL, 0);
	recn("realloc.null0.nonnull", h != NULL, e != NULL);
	free(h); e_free(e);

	h = realloc(NULL, 100); e = e_realloc(NULL, 100);
	recn("realloc.null100.size_ge", h && malloc_size(h) >= 100, e && e_malloc_size(e) >= 100);
	free(h); e_free(e);

	h = malloc(100); memset(h, 0x5a, 100);
	e = e_malloc(100); memset(e, 0x5a, 100);
	void *h2 = realloc(h, 0), *e2 = e_realloc(e, 0);
	recn("realloc.p0.retnull", h2 == NULL, e2 == NULL);
	free(h2); e_free(e2);

	h = malloc(100); e = e_malloc(100);
	memset(h, 0x5a, 100); memset(e, 0x5a, 100);
	errno = 0; void *hr = realloc(h, (size_t)-1); int he = errno;
	errno = 0; void *er = e_realloc(e, (size_t)-1); int ee = errno;
	recn("realloc.max.null", hr == NULL, er == NULL);
	recn("realloc.max.errno", he, ee);
	recn("realloc.max.kept", hr == NULL && ((unsigned char *)h)[99] == 0x5a,
	    er == NULL && ((unsigned char *)e)[99] == 0x5a);
	free(h); e_free(e);

	h = malloc(8); e = e_malloc(8);
	errno = 0; h2 = h_reallocarray(h, (size_t)-1, 2); he = errno;
	errno = 0; e2 = e_reallocarray(e, (size_t)-1, 2); ee = errno;
	recn("reallocarray.overflow.null", h2 == NULL, e2 == NULL);
	recn("reallocarray.overflow.errno", he, ee);
	free(h2); e_free(e2);

	h = malloc(8); e = e_malloc(8);
	errno = 0; h2 = h_reallocarray(h, (size_t)-1 / 2, 3); he = errno;
	errno = 0; e2 = e_reallocarray(e, (size_t)-1 / 2, 3); ee = errno;
	recn("reallocarray.overflow2.null", h2 == NULL, e2 == NULL);
	recn("reallocarray.overflow2.errno", he, ee);
	free(h2); e_free(e2);

	h = malloc(8); e = e_malloc(8);
	errno = 0; h2 = reallocf(h, (size_t)-1); he = errno;
	errno = 0; e2 = e_reallocf(e, (size_t)-1); ee = errno;
	recn("reallocf.max.null", h2 == NULL, e2 == NULL);
	recn("reallocf.max.errno", he, ee);
}

/* ---- s4: posix_memalign / aligned_alloc matrix ---- */
static void s4(void)
{
	static const size_t aligns[] = { 0, 1, 2, 3, 4, 8, 16, 32, 64, 4096, (size_t)1 << 63 };
	static const size_t sizes[] = { 0, 1, 16, 100, 4096 };
	char id[64];
	for (unsigned i = 0; i < sizeof aligns / sizeof aligns[0]; i++) {
		for (unsigned j = 0; j < sizeof sizes / sizeof sizes[0]; j++) {
			void *hp = NULL, *ep = NULL;
			errno = 0; int hr = posix_memalign(&hp, aligns[i], sizes[j]); int he = errno;
			errno = 0; int er = e_posix_memalign(&ep, aligns[i], sizes[j]); int ee = errno;
			snprintf(id, sizeof id, "pm.%zu.%zu.rc", aligns[i], sizes[j]);
			recn(id, hr, er);
			snprintf(id, sizeof id, "pm.%zu.%zu.errno", aligns[i], sizes[j]);
			recn(id, he, ee);
			snprintf(id, sizeof id, "pm.%zu.%zu.aligned", aligns[i], sizes[j]);
			recn(id, hp == NULL || ((uintptr_t)hp % (aligns[i] ? aligns[i] : 1)) == 0,
			    ep == NULL || ((uintptr_t)ep % (aligns[i] ? aligns[i] : 1)) == 0);
			free(hp); e_free(ep);
		}
	}
	static const size_t aa[][2] = { {0,0}, {0,8}, {3,12}, {8,0}, {8,8}, {64,64}, {4096,100}, {4096,0} };
	for (unsigned i = 0; i < sizeof aa / sizeof aa[0]; i++) {
		errno = 0; void *hp = aligned_alloc(aa[i][0], aa[i][1]); int he = errno;
		errno = 0; void *ep = e_aligned_alloc(aa[i][0], aa[i][1]); int ee = errno;
		snprintf(id, sizeof id, "aa.%zu.%zu.nonnull", aa[i][0], aa[i][1]);
		recn(id, hp != NULL, ep != NULL);
		snprintf(id, sizeof id, "aa.%zu.%zu.errno", aa[i][0], aa[i][1]);
		recn(id, he, ee);
		free(hp); e_free(ep);
	}
}

/* ---- s5: default zone vtable and from_ptr ---- */
static void s5(void)
{
	malloc_zone_t *hz = malloc_default_zone(), *ez = e_default_zone();
	recn("zone.version", hz->version, ez->version);
	recs("zone.name", hz->zone_name ? hz->zone_name : "(null)",
	    ez->zone_name ? ez->zone_name : "(null)");
	recn("zone.fns", (hz->malloc && hz->calloc && hz->free && hz->realloc && hz->size),
	    (ez->malloc && ez->calloc && ez->free && ez->realloc && ez->size));
	recn("zone.introspect", hz->introspect != NULL, ez->introspect != NULL);
	void *hp = malloc(100), *ep = e_malloc(100);
	recn("zone.size==malloc_size", hz->size(hz, hp) == malloc_size(hp),
	    ez->size(ez, ep) == e_malloc_size(ep));
	recn("fromptr.own", malloc_zone_from_ptr(hp) == hz, e_from_ptr(ep) == ez);
	recn("fromptr.null", malloc_zone_from_ptr(NULL) == NULL, e_from_ptr(NULL) == NULL);
	int stackvar = 0;
	recn("fromptr.stack", malloc_zone_from_ptr(&stackvar) == NULL, e_from_ptr(&stackvar) == NULL);
	static char staticvar[64];
	recn("fromptr.static", malloc_zone_from_ptr(staticvar) == NULL, e_from_ptr(staticvar) == NULL);
	recn("fromptr.interior1", malloc_zone_from_ptr((char *)hp + 1) == hz, e_from_ptr((char *)ep + 1) == ez);
	recn("fromptr.last", malloc_zone_from_ptr((char *)hp + malloc_size(hp) - 1) == hz,
	    e_from_ptr((char *)ep + e_malloc_size(ep) - 1) == ez);
	recn("claimed.own", malloc_claimed_address(hp), e_claimed_address(ep));
	recn("claimed.null", malloc_claimed_address(NULL), e_claimed_address(NULL));
	recn("claimed.stack", malloc_claimed_address(&stackvar), e_claimed_address(&stackvar));
	free(hp); e_free(ep);
}

/* ---- s6: create / name / statistics / destroy ---- */
static void s6(void)
{
	malloc_zone_t *hz = malloc_create_zone(0, 0), *ez = e_create_zone(0, 0);
	recn("create.nonnull", hz != NULL, ez != NULL);
	recs("create.name", hz && hz->zone_name ? hz->zone_name : "(null)",
	    ez && ez->zone_name ? ez->zone_name : "(null)");
	recn("create.version", hz ? hz->version : -1, ez ? ez->version : -1);
	malloc_statistics_t hs = {0}, es = {0};
	malloc_zone_statistics(hz, &hs);
	e_zone_statistics(ez, &es);
	recn("create.stat0", hs.size_in_use == 0 && hs.blocks_in_use == 0 && hs.max_size_in_use == 0,
	    es.size_in_use == 0 && es.blocks_in_use == 0 && es.max_size_in_use == 0);
	void *hp = malloc_zone_malloc(hz, 100), *ep = e_zone_malloc(ez, 100);
	malloc_zone_statistics(hz, &hs); e_zone_statistics(ez, &es);
	recn("create.stat1.blocks", hs.blocks_in_use, es.blocks_in_use);
	recn("create.stat1.size_pos", hs.size_in_use > 0, es.size_in_use > 0);
	recn("create.stat1.max_eq", hs.max_size_in_use == hs.size_in_use,
	    es.max_size_in_use == es.size_in_use);
	malloc_zone_free(hz, hp); e_zone_free(ez, ep);
	malloc_zone_statistics(hz, &hs); e_zone_statistics(ez, &es);
	recn("create.stat2.blocks", hs.blocks_in_use, es.blocks_in_use);
	recn("create.stat2.size", hs.size_in_use == 0, es.size_in_use == 0);
	recn("create.stat2.max_pos", hs.max_size_in_use > 0, es.max_size_in_use > 0);
	malloc_set_zone_name(hz, "C147-renamed");
	e_set_zone_name(ez, "C147-renamed");
	recs("create.renamed", malloc_get_zone_name(hz), e_get_zone_name(ez));
	malloc_set_zone_name(hz, NULL);
	e_set_zone_name(ez, NULL);
	recs("create.name_null", malloc_get_zone_name(hz), e_get_zone_name(ez));
	malloc_destroy_zone(hz); e_destroy_zone(ez);
	recn("create.destroyed_ok", 1, 1);
}

/* ---- s7: batch ---- */
static void s7(void)
{
	static const size_t sizes[] = { 16, 100, 1024, 10000 };
	malloc_zone_t *hz = malloc_default_zone(), *ez = e_default_zone();
	char id[64];
	for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
		void *hr[8] = {0}, *er[8] = {0};
		unsigned hn = malloc_zone_batch_malloc(hz, sizes[i], hr, 8);
		unsigned en = e_zone_batch_malloc(ez, sizes[i], er, 8);
		snprintf(id, sizeof id, "batch.%zu.count", sizes[i]);
		recn(id, hn, en);
		int hok = 1, eok = 1;
		for (unsigned k = 0; k < hn; k++) hok &= hr[k] != NULL && malloc_size(hr[k]) >= sizes[i];
		for (unsigned k = 0; k < en; k++) eok &= er[k] != NULL && e_malloc_size(er[k]) >= sizes[i];
		snprintf(id, sizeof id, "batch.%zu.valid", sizes[i]);
		recn(id, hok, eok);
		malloc_zone_batch_free(hz, hr, hn);
		e_zone_batch_free(ez, er, en);
	}
}

/* ---- s8: pressure relief and memory event handler ---- */
static void s8(void)
{
	malloc_zone_t *hz = malloc_default_zone(), *ez = e_default_zone();
	size_t hr = malloc_zone_pressure_relief(hz, 0);
	size_t er = e_zone_pressure_relief(ez, 0);
	recn("pressure.default.zero_goal_pos", hr >= 0, er >= 0);
	malloc_zone_t *hz2 = malloc_create_zone(0, 0), *ez2 = e_create_zone(0, 0);
	recn("pressure.fresh.zero", malloc_zone_pressure_relief(hz2, 0), e_zone_pressure_relief(ez2, 0));
	malloc_destroy_zone(hz2); e_destroy_zone(ez2);
	e_memory_event(0);
	recn("memory_event.0.ok", 1, 1);
}

/* ---- s9: zone check and malloc_with_options ---- */
static void s9(void)
{
	malloc_zone_t *hz = malloc_default_zone(), *ez = e_default_zone();
	recn("check.default", malloc_zone_check(hz), e_zone_check(ez));
	malloc_zone_t *hz2 = malloc_create_zone(0, 0), *ez2 = e_create_zone(0, 0);
	recn("check.fresh", malloc_zone_check(hz2), e_zone_check(ez2));
	void *h = malloc_zone_malloc_with_options(hz2, 64, 128, 1);
	void *e = e_zone_malloc_with_options(ez2, 64, 128, 1);
	recn("options64.nonnull", h != NULL, e != NULL);
	recn("options64.aligned", h == NULL || ((uintptr_t)h % 64) == 0,
	    e == NULL || ((uintptr_t)e % 64) == 0);
	int hz1 = 1, ez1 = 1;
	for (int i = 0; i < 128 && h; i++) hz1 &= ((unsigned char *)h)[i] == 0;
	for (int i = 0; i < 128 && e; i++) ez1 &= ((unsigned char *)e)[i] == 0;
	recn("options64.cleared", hz1, ez1);
	void *h2 = malloc_zone_malloc_with_options(hz2, 3, 12, 0);
	void *e2 = e_zone_malloc_with_options(ez2, 3, 12, 0);
	recn("options3.null", h2 == NULL, e2 == NULL);
	free(h); e_free(e);
	malloc_destroy_zone(hz2); e_destroy_zone(ez2);
}

/* ---- s10: purgeable ---- */
static void s10(void)
{
	malloc_zone_t *hp = malloc_default_purgeable_zone();
	malloc_zone_t *ep = e_purgeable_zone();
	recn("purgeable.zone_nonnull", hp != NULL, ep != NULL);
	void *h = hp ? malloc_zone_malloc(hp, 4096) : NULL;
	void *e = ep ? e_zone_malloc(ep, 4096) : NULL;
	recn("purgeable.alloc_nonnull", h != NULL, e != NULL);
	if (h) memset(h, 0x5a, 4096);
	if (e) memset(e, 0x5a, 4096);
	if (h) malloc_make_purgeable(h);
	if (e) e_make_purgeable(e);
	int hr = h ? malloc_make_nonpurgeable(h) : -1;
	int er = e ? e_make_nonpurgeable(e) : -1;
	recn("purgeable.nonpurgeable_rc", hr, er);
	int hk = h && ((unsigned char *)h)[100] == 0x5a;
	int ek = e && ((unsigned char *)e)[100] == 0x5a;
	recn("purgeable.contents", hk, ek);
	if (h) malloc_zone_free(hp, h);
	if (e) e_zone_free(ep, e);
}

/* ---- s11: discharge checking ---- */
static void s11(void)
{
	malloc_zone_t *hz = malloc_default_zone(), *ez = e_default_zone();
	recn("discharge.enable_default", malloc_zone_enable_discharge_checking(hz),
	    e_enable_discharge(ez));
	void *h = malloc(100), *e = e_malloc(100);
	malloc_zone_discharge(hz, h);
	e_discharge(ez, e);
	malloc_zone_disable_discharge_checking(hz);
	e_disable_discharge(ez);
	recn("discharge.disabled_ok", 1, 1);
}

typedef void (*section_fn)(void);
static const struct { const char *name; section_fn fn; } sections[] = {
	{"s1", s1}, {"s2", s2}, {"s3", s3}, {"s4", s4}, {"s5", s5},
	{"s6", s6}, {"s7", s7}, {"s8", s8}, {"s9", s9}, {"s10", s10},
	{"s11", s11},
};

int
main(int argc, char **argv)
{
	const char *lib = argc > 1 ? argv[1] : getenv("EDEN_MALLOC_DYLIB");
	if (!lib) lib = "/Users/ariya/eden-os/build/sysroot-C147/usr/lib/system/libsystem_malloc.dylib";
	setvbuf(stdout, NULL, _IONBF, 0);
	eh = dlopen(lib, RTLD_LAZY | RTLD_LOCAL);
	if (!eh) { printf("C147-SURVEY dlopen-fail %s\n", dlerror()); return 1; }
#define SYM(v, n) v = (void *)dlsym(eh, n); if (!v) printf("C147-SURVEY missing %s\n", n)
	h_reallocarray = (void *(*)(void *, size_t, size_t))dlsym(RTLD_DEFAULT, "reallocarray");
	SYM(e_malloc, "malloc"); SYM(e_calloc, "calloc"); SYM(e_realloc, "realloc");
	SYM(e_free, "free"); SYM(e_malloc_size, "malloc_size");
	SYM(e_malloc_good_size, "malloc_good_size"); SYM(e_valloc, "valloc");
	SYM(e_posix_memalign, "posix_memalign"); SYM(e_aligned_alloc, "aligned_alloc");
	SYM(e_reallocarray, "reallocarray"); SYM(e_reallocf, "reallocf");
	SYM(e_default_zone, "malloc_default_zone");
	SYM(e_create_zone, "malloc_create_zone"); SYM(e_destroy_zone, "malloc_destroy_zone");
	SYM(e_from_ptr, "malloc_zone_from_ptr");
	SYM(e_zone_malloc, "malloc_zone_malloc"); SYM(e_zone_calloc, "malloc_zone_calloc");
	SYM(e_zone_realloc, "malloc_zone_realloc"); SYM(e_zone_free, "malloc_zone_free");
	SYM(e_zone_memalign_p, "malloc_zone_memalign");
	SYM(e_zone_pressure_relief, "malloc_zone_pressure_relief");
	SYM(e_zone_batch_malloc, "malloc_zone_batch_malloc");
	SYM(e_zone_batch_free, "malloc_zone_batch_free");
	SYM(e_set_zone_name, "malloc_set_zone_name");
	SYM(e_get_zone_name, "malloc_get_zone_name");
	SYM(e_zone_statistics, "malloc_zone_statistics");
	SYM(e_zone_check, "malloc_zone_check");
	SYM(e_zone_malloc_with_options, "malloc_zone_malloc_with_options");
	SYM(e_enable_discharge, "malloc_zone_enable_discharge_checking");
	SYM(e_disable_discharge, "malloc_zone_disable_discharge_checking");
	SYM(e_discharge, "malloc_zone_discharge");
	SYM(e_claimed_address, "malloc_claimed_address");
	SYM(e_purgeable_zone, "malloc_default_purgeable_zone");
	SYM(e_make_purgeable, "malloc_make_purgeable");
	SYM(e_make_nonpurgeable, "malloc_make_nonpurgeable");
	SYM(e_memory_event, "malloc_memory_event_handler");
	for (unsigned i = 0; i < sizeof sections / sizeof sections[0]; i++) {
		fflush(stdout);
		pid_t pid = fork();
		if (pid == 0) {
			sections[i].fn();
			fflush(stdout);
			_exit(0);
		}
		int st = 0;
		waitpid(pid, &st, 0);
		if (WIFSIGNALED(st)) printf("%s.CRASH signal=%d\n", sections[i].name, WTERMSIG(st));
		else if (WEXITSTATUS(st) != 0) printf("%s.CRASH exit=%d\n", sections[i].name, WEXITSTATUS(st));
	}
	printf("C147-SURVEY DONE\n");
	return 0;
}
