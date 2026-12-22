/*
 * C154 survey - public malloc surface, macOS host vs Eden libsystem_malloc.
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

static struct mstats (*e_mstats)(void);
static kern_return_t (*e_get_all_zones)(task_t, memory_reader_t, vm_address_t **, unsigned *);
static void (*e_zone_print)(malloc_zone_t *, boolean_t);
static void (*e_zone_log)(malloc_zone_t *, void *);
static void (*e_ptr_info)(void *);
static void (*e_printf)(const char *, ...);
static void (*e_vfree)(void *);
static void (*e_register_zone)(malloc_zone_t *);
static void (*e_unregister_zone)(malloc_zone_t *);
static void (*e_enumerate_discharged)(malloc_zone_t *, void (^)(void *, void *));
static uint64_t (*e_get_thread_options)(void);
static void (*e_set_thread_options)(uint64_t);
static int (*e_engaged_nano)(void);
static boolean_t (*e_zone_claimed)(malloc_zone_t *, void *);
static void (*h_vfree)(void *);
static uint64_t (*h_get_thread_options)(void);
static void (*h_set_thread_options)(uint64_t);
static int (*h_engaged_nano)(void);
static boolean_t (*h_zone_claimed)(malloc_zone_t *, void *);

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

static void *ra_ptr;
static int ra_which;
static void
ra_call(void)
{
	if (ra_which == 0) h_reallocarray(ra_ptr, (size_t)-1, 2);
	else if (ra_which == 1) e_reallocarray(ra_ptr, (size_t)-1, 2);
	else if (ra_which == 2) h_reallocarray(ra_ptr, (size_t)-1 / 2, 3);
	else e_reallocarray(ra_ptr, (size_t)-1 / 2, 3);
}

static int
run_signal(void (*fn)(void))
{
	fflush(stdout);
	pid_t pid = fork();
	if (pid == 0) {
		fn();
		_exit(0);
	}
	int st = 0;
	waitpid(pid, &st, 0);
	return WIFSIGNALED(st) ? WTERMSIG(st) : 0;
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
#define MARK(n) printf("s3.mark." #n "\n")
	MARK(1); void *h = realloc(NULL, 0), *e = e_realloc(NULL, 0);
	recn("realloc.null0.nonnull", h != NULL, e != NULL);
	free(h); e_free(e);

	MARK(2); h = realloc(NULL, 100); e = e_realloc(NULL, 100);
	recn("realloc.null100.size_ge", h && malloc_size(h) >= 100, e && e_malloc_size(e) >= 100);
	free(h); e_free(e);

	MARK(3); h = malloc(100); memset(h, 0x5a, 100);
	e = e_malloc(100); memset(e, 0x5a, 100);
	void *h2 = realloc(h, 0), *e2 = e_realloc(e, 0);
	recn("realloc.p0.retnull", h2 == NULL, e2 == NULL);
	free(h2); e_free(e2);

	MARK(4); h = malloc(100); e = e_malloc(100);
	memset(h, 0x5a, 100); memset(e, 0x5a, 100);
	errno = 0; void *hr = realloc(h, (size_t)-1); int he = errno;
	errno = 0; void *er = e_realloc(e, (size_t)-1); int ee = errno;
	recn("realloc.max.null", hr == NULL, er == NULL);
	recn("realloc.max.errno", he, ee);
	recn("realloc.max.kept", hr == NULL && ((unsigned char *)h)[99] == 0x5a,
	    er == NULL && ((unsigned char *)e)[99] == 0x5a);
	free(h); e_free(e);

	MARK(5); h = malloc(8); e = e_malloc(8);
	ra_ptr = h; ra_which = 0; he = run_signal(ra_call);
	ra_ptr = e; ra_which = 1; ee = run_signal(ra_call);
	recn("reallocarray.overflow.signal", he, ee);
	free(h); e_free(e);

	MARK(6); h = malloc(8); e = e_malloc(8);
	ra_ptr = h; ra_which = 2; he = run_signal(ra_call);
	ra_ptr = e; ra_which = 3; ee = run_signal(ra_call);
	recn("reallocarray.overflow2.signal", he, ee);
	free(h); e_free(e);

	MARK(7); h = malloc(8); e = e_malloc(8);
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
	malloc_set_zone_name(hz, "C154-renamed");
	e_set_zone_name(ez, "C154-renamed");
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


/* ---- s12: valloc zeroing and vfree ---- */
static void s12(void)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	unsigned char *h = valloc(pg), *e = e_valloc(pg);
	int hz = 1, ez = 1;
	for (size_t i = 0; h && e && i < pg; i++) { hz &= h[i] == 0; ez &= e[i] == 0; }
	recn("valloc.zeroed", hz, ez);
	if (h_vfree && h) h_vfree(h); else free(h);
	if (e_vfree && e) e_vfree(e); else e_free(e);
	recn("vfree.no_crash", 1, 1);
}

/* ---- s13: zone enumeration ---- */
static kern_return_t
reader_self(task_t task, vm_address_t addr, vm_size_t size, void **local)
{
	(void)task; (void)size;
	*local = (void *)addr;
	return KERN_SUCCESS;
}

static void s13(void)
{
	vm_address_t *ha = NULL, *ea = NULL;
	unsigned hn = 0, en = 0;
	kern_return_t hk = malloc_get_all_zones(mach_task_self(), reader_self, &ha, &hn);
	kern_return_t ek = e_get_all_zones(mach_task_self(), reader_self, &ea, &en);
	recn("allzones.rc", hk, ek);
	recn("allzones.nonzero", hn > 0, en > 0);
	int hd = 0, ed = 0;
	for (unsigned i = 0; i < hn; i++) hd |= ha[i] == (vm_address_t)malloc_default_zone();
	for (unsigned i = 0; i < en; i++) ed |= ea[i] == (vm_address_t)e_default_zone();
	recn("allzones.has_default", hd, ed);
	int32_t *hnz = (int32_t *)dlsym(RTLD_DEFAULT, "malloc_num_zones");
	int32_t *enz = (int32_t *)dlsym(eh, "malloc_num_zones");
	recn("allzones.count_eq_num_zones", hnz && hn == (unsigned)*hnz, enz && en == (unsigned)*enz);
}

/* ---- s14: zone register / unregister ---- */
static void s14(void)
{
	int32_t *hnz = (int32_t *)dlsym(RTLD_DEFAULT, "malloc_num_zones");
	int32_t *enz = (int32_t *)dlsym(eh, "malloc_num_zones");
	if (!hnz || !enz) { recn("zones.syms", hnz != NULL, enz != NULL); return; }
	int h0 = *hnz, e0 = *enz;
	malloc_zone_t *hz = malloc_create_zone(0, 0), *ez = e_create_zone(0, 0);
	recn("zones.create.delta", *hnz - h0, *enz - e0);
	malloc_zone_unregister(hz); e_unregister_zone(ez);
	recn("zones.unregister.delta", *hnz - h0, *enz - e0);
	malloc_destroy_zone(hz); e_destroy_zone(ez);
	recn("zones.destroy.delta", *hnz - h0, *enz - e0);
}

/* ---- s15: print / log / printf output ---- */
static char capbuf[8192];
static long
capture_text(void (*fn)(void))
{
	fflush(stdout);
	int s1 = dup(1), s2 = dup(2);
	FILE *t = tmpfile();
	if (!t || s1 < 0 || s2 < 0) return -1;
	dup2(fileno(t), 1); dup2(fileno(t), 2);
	fn();
	fflush(stdout); fflush(stderr);
	dup2(s1, 1); dup2(s2, 2); close(s1); close(s2);
	long n = ftell(t);
	if (n > 0) {
		rewind(t);
		if (n > (long)sizeof capbuf - 1) n = sizeof capbuf - 1;
		n = (long)fread(capbuf, 1, (size_t)n, t);
		capbuf[n] = 0;
	} else capbuf[0] = 0;
	fclose(t);
	return n;
}
static void cap_h_print(void) { malloc_zone_print(malloc_default_zone(), 1); }
static void cap_e_print(void) { e_zone_print(e_default_zone(), 1); }
static void cap_h_ptr(void) { void *p = malloc(100); malloc_zone_print_ptr_info(p); free(p); }
static void cap_e_ptr(void) { void *p = e_malloc(100); e_ptr_info(p); e_free(p); }
static void cap_h_log(void) { malloc_zone_t *z = malloc_default_zone(); malloc_zone_log(z, (void *)-1); void *p = malloc(64); free(p); malloc_zone_log(z, 0); }
static void cap_e_log(void) { malloc_zone_t *z = e_default_zone(); e_zone_log(z, (void *)-1); void *p = e_malloc(64); e_free(p); e_zone_log(z, 0); }
static void cap_h_printf(void) { malloc_printf("n=%d s=%s y=%y p=%p\n", 7, "abc", (size_t)2048, (void *)0); }
static void cap_e_printf(void) { e_printf("n=%d s=%s y=%y p=%p\n", 7, "abc", (size_t)2048, (void *)0); }
static void s15(void)
{
	capture_text(cap_h_print); long hp = (long)strlen(capbuf);
	capture_text(cap_e_print); long ep = (long)strlen(capbuf);
	recn("print.nonempty", hp > 0, ep > 0);
	capture_text(cap_h_ptr); hp = (long)strlen(capbuf);
	capture_text(cap_e_ptr); ep = (long)strlen(capbuf);
	recn("ptr_info.nonempty", hp > 0, ep > 0);
	capture_text(cap_h_log); hp = (long)strlen(capbuf);
	capture_text(cap_e_log); ep = (long)strlen(capbuf);
	recn("log.nonempty", hp > 0, ep > 0);
	capture_text(cap_h_printf); hp = (long)strlen(capbuf);
	char hb[sizeof capbuf]; memcpy(hb, capbuf, sizeof hb);
	capture_text(cap_e_printf); ep = (long)strlen(capbuf);
	recs("printf.text", hb, capbuf);
}

/* ---- s16: aligned_alloc edges ---- */
static void s16(void)
{
	static const size_t aa[][2] = {
		{0,0},{0,1},{1,1},{1,8},{2,8},{3,12},{4,4},{8,1},{8,8},
		{16,8},{24,24},{32,100},{64,64},{4096,100},{4096,0},
		{(size_t)1 << 20, 1}, {(size_t)1 << 40, 1},
	};
	char id[64];
	for (unsigned i = 0; i < sizeof aa / sizeof aa[0]; i++) {
		size_t a = aa[i][0], n = aa[i][1];
		errno = 0; void *hp = aligned_alloc(a, n); int he = errno;
		errno = 0; void *ep = e_aligned_alloc(a, n); int ee = errno;
		snprintf(id, sizeof id, "aa2.%zu.%zu.nonnull", a, n);
		recn(id, hp != NULL, ep != NULL);
		snprintf(id, sizeof id, "aa2.%zu.%zu.errno", a, n);
		recn(id, he, ee);
		snprintf(id, sizeof id, "aa2.%zu.%zu.aligned", a, n);
		recn(id, hp == NULL || a == 0 || ((uintptr_t)hp % a) == 0,
		    ep == NULL || a == 0 || ((uintptr_t)ep % a) == 0);
		free(hp); e_free(ep);
	}
}

/* ---- s17: malloc_zone_memalign edges ---- */
static void s17(void)
{
	static const size_t aligns[] = { 0, 1, 2, 3, 4, 8, 16, 4096 };
	static const size_t sizes[] = { 0, 1, 100 };
	malloc_zone_t *hz = malloc_default_zone(), *ez = e_default_zone();
	char id[64];
	for (unsigned i = 0; i < sizeof aligns / sizeof aligns[0]; i++) {
		for (unsigned j = 0; j < sizeof sizes / sizeof sizes[0]; j++) {
			size_t a = aligns[i], n = sizes[j];
			void *hp = malloc_zone_memalign(hz, a, n);
			void *ep = e_zone_memalign_p(ez, a, n);
			snprintf(id, sizeof id, "zma.%zu.%zu.nonnull", a, n);
			recn(id, hp != NULL, ep != NULL);
			snprintf(id, sizeof id, "zma.%zu.%zu.aligned", a, n);
			recn(id, hp == NULL || a == 0 || ((uintptr_t)hp % a) == 0,
			    ep == NULL || a == 0 || ((uintptr_t)ep % a) == 0);
			snprintf(id, sizeof id, "zma.%zu.%zu.size_ge", a, n);
			recn(id, hp == NULL || malloc_size(hp) >= n, ep == NULL || e_malloc_size(ep) >= n);
			free(hp); e_free(ep);
		}
	}
}

/* ---- s18: malloc_zone_malloc_with_options edges ---- */
static void s18(void)
{
	static const size_t opts[][3] = {
		{0,0,0},{0,1,0},{0,0,1},{1,1,0},{3,12,0},{8,8,1},
		{64,64,1},{64,100,0},{4096,1,1},{64,0,1},
	};
	malloc_zone_t *hz = malloc_create_zone(0, 0), *ez = e_create_zone(0, 0);
	char id[64];
	for (unsigned i = 0; i < sizeof opts / sizeof opts[0]; i++) {
		size_t a = opts[i][0], n = opts[i][1], o = opts[i][2];
		void *hp = malloc_zone_malloc_with_options(hz, a, n, o);
		void *ep = e_zone_malloc_with_options(ez, a, n, o);
		snprintf(id, sizeof id, "mwo.%zu.%zu.%zu.nonnull", a, n, o);
		recn(id, hp != NULL, ep != NULL);
		snprintf(id, sizeof id, "mwo.%zu.%zu.%zu.aligned", a, n, o);
		recn(id, hp == NULL || a == 0 || ((uintptr_t)hp % a) == 0,
		    ep == NULL || a == 0 || ((uintptr_t)ep % a) == 0);
		int hz0 = 1, ez0 = 1;
		if (o & 1) {
			for (size_t k = 0; hp && k < n; k++) hz0 &= ((unsigned char *)hp)[k] == 0;
			for (size_t k = 0; ep && k < n; k++) ez0 &= ((unsigned char *)ep)[k] == 0;
		}
		snprintf(id, sizeof id, "mwo.%zu.%zu.%zu.cleared", a, n, o);
		recn(id, hz0, ez0);
		free(hp); e_free(ep);
	}
	malloc_destroy_zone(hz); e_destroy_zone(ez);
}

/* ---- s19: malloc_good_size edges ---- */
static void s19(void)
{
	static const size_t sizes[] = { 0, 1, 4096, 4097, (size_t)1 << 32, (size_t)1 << 40, (size_t)-1 };
	char id[64];
	for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
		snprintf(id, sizeof id, "good2.%zu", sizes[i]);
		recn(id, (long long)malloc_good_size(sizes[i]), (long long)e_malloc_good_size(sizes[i]));
	}
}

/* ---- s20: batch edge cases and calloc zeroing ---- */
static void s20(void)
{
	malloc_zone_t *hz = malloc_default_zone(), *ez = e_default_zone();
	void *hr[1] = {0}, *er[1] = {0};
	unsigned hn = malloc_zone_batch_malloc(hz, 16, hr, 0);
	unsigned en = e_zone_batch_malloc(ez, 16, er, 0);
	recn("batch.zero.count", hn, en);
	malloc_zone_batch_free(hz, hr, 0);
	e_zone_batch_free(ez, er, 0);
	recn("batch.zero.free_ok", 1, 1);
	unsigned char *h = calloc(1, 100), *e = e_calloc(1, 100);
	int hz0 = 1, ez0 = 1;
	for (int i = 0; h && e && i < 100; i++) { hz0 &= h[i] == 0; ez0 &= e[i] == 0; }
	recn("calloc.zeroed", hz0, ez0);
	free(h); e_free(e);
}

/* ---- s21: engaged nano, thread options, zone claimed address ---- */
static void s21(void)
{
	recn("engaged_nano", h_engaged_nano ? h_engaged_nano() : -1,
	    e_engaged_nano ? e_engaged_nano() : -1);
	if (h_get_thread_options && h_set_thread_options && e_get_thread_options && e_set_thread_options) {
		uint64_t ho = h_get_thread_options(), eo = e_get_thread_options();
		h_set_thread_options(0); e_set_thread_options(0);
		recn("thread_opts.get0", (long long)h_get_thread_options(), (long long)e_get_thread_options());
		h_set_thread_options(ho); e_set_thread_options(eo);
	}
	malloc_zone_t *hz = malloc_default_zone(), *ez = e_default_zone();
	void *hp = malloc(100), *ep = e_malloc(100);
	int stackvar = 0;
	recn("zone_claimed.own", h_zone_claimed ? h_zone_claimed(hz, hp) : 0, e_zone_claimed(ez, ep));
	recn("zone_claimed.null", h_zone_claimed ? h_zone_claimed(hz, NULL) : 0, e_zone_claimed(ez, NULL));
	recn("zone_claimed.stack", h_zone_claimed ? h_zone_claimed(hz, &stackvar) : 0, e_zone_claimed(ez, &stackvar));
	recn("zone_claimed.interior", h_zone_claimed ? h_zone_claimed(hz, (char *)hp + 1) : 0,
	    e_zone_claimed(ez, (char *)ep + 1));
	free(hp); e_free(ep);
}


/* ---- s22: zone-level edges ---- */
static void s22(void)
{
	malloc_zone_t *hz = malloc_default_zone(), *ez = e_default_zone();
	errno = 0; void *h = malloc_zone_calloc(hz, (size_t)-1, 2); int he = errno;
	errno = 0; void *e = e_zone_calloc(ez, (size_t)-1, 2); int ee = errno;
	recn("zl.calloc_overflow.null", h == NULL, e == NULL);
	recn("zl.calloc_overflow.errno", he, ee);
	h = malloc_zone_realloc(hz, NULL, 0); e = e_zone_realloc(ez, NULL, 0);
	recn("zl.realloc_null0.nonnull", h != NULL, e != NULL);
	free(h); e_free(e);
	h = malloc_zone_realloc(hz, NULL, 100); e = e_zone_realloc(ez, NULL, 100);
	recn("zl.realloc_null100.size_ge", h && malloc_size(h) >= 100, e && e_malloc_size(e) >= 100);
	free(h); e_free(e);
	h = malloc_zone_malloc(hz, 100); e = e_zone_malloc(ez, 100);
	void *h2 = malloc_zone_realloc(hz, h, 0), *e2 = e_zone_realloc(ez, e, 0);
	recn("zl.realloc_p0.null", h2 == NULL, e2 == NULL);
	free(h2); e_free(e2);
	malloc_zone_free(hz, NULL); e_zone_free(ez, NULL);
	recn("zl.free_null.ok", 1, 1);
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	unsigned char *hv = malloc_zone_valloc(hz, pg), *ev = e_zone_malloc(ez, pg);
	int hz0 = 1, ez0 = 1;
	for (size_t i = 0; hv && ev && i < pg; i++) { hz0 &= hv[i] == 0; ez0 &= ev[i] == 0; }
	recn("zl.valloc_zeroed", hz0, ez0);
	recn("zl.valloc_pagealigned", hv == NULL || ((uintptr_t)hv % pg) == 0, ev == NULL || ((uintptr_t)ev % pg) == 0);
	free(hv); e_free(ev);
	malloc_zone_t *hcz = malloc_create_zone(0, 0), *ecz = e_create_zone(0, 0);
	h = malloc_zone_malloc(hcz, 64); e = e_zone_malloc(ecz, 64);
	recn("zl.from_ptr.created", malloc_zone_from_ptr(h) == hcz, e_from_ptr(e) == ecz);
	free(h); e_free(e);
	malloc_destroy_zone(hcz); e_destroy_zone(ecz);
	malloc_statistics_t hs = {0}, es = {0};
	malloc_zone_statistics(NULL, &hs); e_zone_statistics(NULL, &es);
	recn("zl.stats_all.blocks_pos", hs.blocks_in_use > 0, es.blocks_in_use > 0);
	recn("zl.stats_all.size_pos", hs.size_in_use > 0, es.size_in_use > 0);
	recn("zl.check_all", malloc_zone_check(NULL), e_zone_check(NULL));
	size_t hr = malloc_zone_pressure_relief(NULL, 0), er = e_zone_pressure_relief(NULL, 0);
	recn("zl.pressure_all.ge0", hr >= 0, er >= 0);
	void *hb[4] = { malloc(16), malloc(16), malloc(16), malloc(16) };
	void *eb[4] = { e_malloc(16), e_malloc(16), e_malloc(16), e_malloc(16) };
	malloc_zone_batch_free(hz, hb, 4); e_zone_batch_free(ez, eb, 4);
	recn("zl.batch_free_individual.ok", 1, 1);
}

typedef void (*section_fn)(void);
static const struct { const char *name; section_fn fn; } sections[] = {
	{"s1", s1}, {"s2", s2}, {"s3", s3}, {"s4", s4}, {"s5", s5},
	{"s6", s6}, {"s7", s7}, {"s8", s8}, {"s9", s9}, {"s10", s10},
	{"s11", s11}, {"s12", s12}, {"s13", s13}, {"s14", s14},
	{"s15", s15}, {"s16", s16}, {"s17", s17}, {"s18", s18},
	{"s19", s19}, {"s20", s20}, {"s21", s21}, {"s22", s22},
};

int
main(int argc, char **argv)
{
	const char *lib = argc > 1 ? argv[1] : getenv("EDEN_MALLOC_DYLIB");
	if (!lib) lib = "/Users/ariya/eden-os/build/sysroot-C154/usr/lib/system/libsystem_malloc.dylib";
	setvbuf(stdout, NULL, _IONBF, 0);
	eh = dlopen(lib, RTLD_LAZY | RTLD_LOCAL);
	if (!eh) { printf("C154-SURVEY dlopen-fail %s\n", dlerror()); return 1; }
#define SYM(v, n) v = (void *)dlsym(eh, n); if (!v) printf("C154-SURVEY missing %s\n", n)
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
	SYM(e_mstats, "mstats"); SYM(e_get_all_zones, "malloc_get_all_zones");
	SYM(e_zone_print, "malloc_zone_print"); SYM(e_zone_log, "malloc_zone_log");
	SYM(e_ptr_info, "malloc_zone_print_ptr_info"); SYM(e_printf, "malloc_printf");
	SYM(e_vfree, "vfree"); SYM(e_register_zone, "malloc_zone_register");
	SYM(e_unregister_zone, "malloc_zone_unregister");
	SYM(e_enumerate_discharged, "malloc_zone_enumerate_discharged_pointers");
	SYM(e_get_thread_options, "malloc_get_thread_options");
	SYM(e_set_thread_options, "malloc_set_thread_options");
	SYM(e_engaged_nano, "malloc_engaged_nano");
	SYM(e_zone_claimed, "malloc_zone_claimed_address");
	h_vfree = (void *)dlsym(RTLD_DEFAULT, "vfree");
	h_get_thread_options = (void *)dlsym(RTLD_DEFAULT, "malloc_get_thread_options");
	h_set_thread_options = (void *)dlsym(RTLD_DEFAULT, "malloc_set_thread_options");
	h_engaged_nano = (void *)dlsym(RTLD_DEFAULT, "malloc_engaged_nano");
	h_zone_claimed = (void *)dlsym(RTLD_DEFAULT, "malloc_zone_claimed_address");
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
	printf("C154-SURVEY DONE\n");
	return 0;
}
