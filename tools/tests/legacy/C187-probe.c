/*
 * C187 probe - libsystem_malloc breadth 13 differential probe.
 *
 * Every case runs in a forked child. In the child the case is called twice:
 * once on the process allocator (side h) and once on the freshly dlopened
 * Eden dylib (side e), printing "c187.<case>.<key> h=<value>" /
 * "c187.<case>.<key> e=<value>" lines. A crash in one case cannot hide the
 * others; the parent pairs the lines and reports EQ/NE per key.
 *
 * Checks are counts, flags, sizes and errno values only (no addresses).
 * Keys prefixed "obs." are recorded observations that are known to differ
 * or are not stable; they are printed but never pinned in the golden.
 *
 * Usage: C187-probe [FRESH_DYLIB]                 print every key
 *        C187-probe --golden [FRESH_DYLIB]        print the pinned h keys
 *        C187-probe --check GOLDEN [FRESH_DYLIB]  compare h keys with golden
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <dlfcn.h>
#include <errno.h>
#include <malloc/malloc.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern void *reallocarray(void *, size_t, size_t);
extern void *reallocf(void *, size_t);
extern void vfree(void *);
extern malloc_zone_t *malloc_default_purgeable_zone(void);
extern void malloc_make_purgeable(void *);
extern int malloc_make_nonpurgeable(void *);
extern int malloc_engaged_nano(void);
extern uint64_t malloc_get_thread_options(void);
extern void malloc_set_thread_options(uint64_t);
extern boolean_t malloc_zone_claimed_address(malloc_zone_t *, void *);
extern boolean_t malloc_claimed_address(void *);

struct api {
	void *(*malloc)(size_t);
	void *(*calloc)(size_t, size_t);
	void *(*realloc)(void *, size_t);
	void *(*reallocf)(void *, size_t);
	void *(*reallocarray)(void *, size_t, size_t);
	void (*free)(void *);
	size_t (*malloc_size)(const void *);
	size_t (*malloc_good_size)(size_t);
	void *(*valloc)(size_t);
	void (*vfree)(void *);
	int (*posix_memalign)(void **, size_t, size_t);
	void *(*aligned_alloc)(size_t, size_t);
	malloc_zone_t *(*default_zone)(void);
	malloc_zone_t *(*create_zone)(vm_size_t, unsigned);
	void (*destroy_zone)(malloc_zone_t *);
	void (*unregister_zone)(malloc_zone_t *);
	malloc_zone_t *(*from_ptr)(const void *);
	void *(*zone_malloc)(malloc_zone_t *, size_t);
	void *(*zone_calloc)(malloc_zone_t *, size_t, size_t);
	void *(*zone_valloc)(malloc_zone_t *, size_t);
	void (*zone_free)(malloc_zone_t *, void *);
	void *(*zone_realloc)(malloc_zone_t *, void *, size_t);
	void *(*zone_memalign)(malloc_zone_t *, size_t, size_t);
	unsigned (*zone_batch_malloc)(malloc_zone_t *, size_t, void **, unsigned);
	void (*zone_batch_free)(malloc_zone_t *, void **, unsigned);
	size_t (*zone_pressure_relief)(malloc_zone_t *, size_t);
	void (*zone_statistics)(malloc_zone_t *, malloc_statistics_t *);
	boolean_t (*zone_check)(malloc_zone_t *);
	boolean_t (*zone_claimed)(malloc_zone_t *, void *);
	boolean_t (*claimed)(void *);
	void (*set_zone_name)(malloc_zone_t *, const char *);
	const char *(*get_zone_name)(malloc_zone_t *);
	void *(*malloc_with_options)(malloc_zone_t *, size_t, size_t, unsigned);
	malloc_zone_t *(*purgeable_zone)(void);
	void (*make_purgeable)(void *);
	int (*make_nonpurgeable)(void *);
	int (*engaged_nano)(void);
	uint64_t (*get_thread_options)(void);
	void (*set_thread_options)(uint64_t);
	struct mstats (*mstats)(void);
	kern_return_t (*get_all_zones)(task_t, memory_reader_t, vm_address_t **, unsigned *);
	int32_t *num_zones;
};

static struct api H, E;

static int
fill(struct api *a, void *handle)
{
#define SYM(field, name) a->field = (void *)dlsym(handle, name)
	SYM(malloc, "malloc");
	SYM(calloc, "calloc");
	SYM(realloc, "realloc");
	SYM(reallocf, "reallocf");
	SYM(reallocarray, "reallocarray");
	if (!a->reallocarray) SYM(reallocarray, "reallocarray$DARWIN_EXTSN");
	SYM(free, "free");
	SYM(malloc_size, "malloc_size");
	SYM(malloc_good_size, "malloc_good_size");
	SYM(valloc, "valloc");
	SYM(vfree, "vfree");
	SYM(posix_memalign, "posix_memalign");
	SYM(aligned_alloc, "aligned_alloc");
	SYM(default_zone, "malloc_default_zone");
	SYM(create_zone, "malloc_create_zone");
	SYM(destroy_zone, "malloc_destroy_zone");
	SYM(unregister_zone, "malloc_zone_unregister");
	SYM(from_ptr, "malloc_zone_from_ptr");
	SYM(zone_malloc, "malloc_zone_malloc");
	SYM(zone_calloc, "malloc_zone_calloc");
	SYM(zone_valloc, "malloc_zone_valloc");
	SYM(zone_free, "malloc_zone_free");
	SYM(zone_realloc, "malloc_zone_realloc");
	SYM(zone_memalign, "malloc_zone_memalign");
	SYM(zone_batch_malloc, "malloc_zone_batch_malloc");
	SYM(zone_batch_free, "malloc_zone_batch_free");
	SYM(zone_pressure_relief, "malloc_zone_pressure_relief");
	SYM(zone_statistics, "malloc_zone_statistics");
	SYM(zone_check, "malloc_zone_check");
	SYM(zone_claimed, "malloc_zone_claimed_address");
	SYM(claimed, "malloc_claimed_address");
	SYM(set_zone_name, "malloc_set_zone_name");
	SYM(get_zone_name, "malloc_get_zone_name");
	SYM(malloc_with_options, "malloc_zone_malloc_with_options");
	SYM(purgeable_zone, "malloc_default_purgeable_zone");
	SYM(make_purgeable, "malloc_make_purgeable");
	SYM(make_nonpurgeable, "malloc_make_nonpurgeable");
	SYM(engaged_nano, "malloc_engaged_nano");
	SYM(get_thread_options, "malloc_get_thread_options");
	SYM(set_thread_options, "malloc_set_thread_options");
	SYM(mstats, "mstats");
	SYM(get_all_zones, "malloc_get_all_zones");
	a->num_zones = (int32_t *)dlsym(handle, "malloc_num_zones");
	return a->malloc && a->calloc && a->realloc && a->free && a->malloc_size &&
	    a->malloc_good_size && a->valloc && a->posix_memalign && a->aligned_alloc &&
	    a->default_zone && a->create_zone && a->destroy_zone && a->from_ptr &&
	    a->zone_malloc && a->zone_free && a->zone_statistics && a->get_all_zones;
}

static const char *g_case;
static const char *g_side;

static void
rec(const char *id, long long v)
{
	printf("c187.%s.%s %s=%lld\n", g_case, id, g_side, v);
}

static void
recs(const char *id, const char *s)
{
	printf("c187.%s.%s %s=%s\n", g_case, id, g_side, s ? s : "(null)");
}

static void
obs(const char *id, long long v)
{
	char id2[64];
	snprintf(id2, sizeof id2, "obs.%s", id);
	rec(id2, v);
}

static void
obss(const char *id, const char *s)
{
	char id2[64];
	snprintf(id2, sizeof id2, "obs.%s", id);
	recs(id2, s);
}

/* ---- reallocarray / reallocf ---- */
static void
c_reallocarray(struct api *a)
{
	if (!a->reallocarray) {
		rec("missing", 1);
		return;
	}
	errno = 0;
	void *p = a->reallocarray(a->malloc(8), (size_t)-1, 2);
	rec("ov.null", p == NULL);
	rec("ov.errno", errno);
	if (p) a->free(p);
	errno = 0;
	p = a->reallocarray(a->malloc(8), (size_t)-1 / 2, 3);
	rec("ov2.null", p == NULL);
	rec("ov2.errno", errno);
	if (p) a->free(p);
	unsigned char *q = a->malloc(16);
	for (int i = 0; i < 16; i++) q[i] = (unsigned char)(i + 1);
	errno = 0;
	q = a->reallocarray(q, 10, 10);
	int kept = q != NULL;
	for (int i = 0; i < 16 && kept; i++) kept &= q[i] == i + 1;
	rec("grow.kept", kept);
	rec("grow.size_ge", q && a->malloc_size(q) >= 100);
	rec("grow.errno", errno);
	a->free(q);
	p = a->reallocarray(NULL, 0, 8);
	rec("null0.nonnull", p != NULL);
	a->free(p);
}

static void
c_reallocf(struct api *a)
{
	if (!a->reallocf) {
		rec("missing", 1);
		return;
	}
	errno = 0;
	void *q = a->reallocf(a->malloc(8), (size_t)-1);
	rec("max.null", q == NULL);
	rec("max.errno", errno);
	unsigned char *r = a->malloc(16);
	for (int i = 0; i < 16; i++) r[i] = (unsigned char)(i + 1);
	r = a->reallocf(r, 5000);
	int kept = r != NULL;
	for (int i = 0; i < 16 && kept; i++) kept &= r[i] == i + 1;
	rec("grow.kept", kept);
	rec("grow.size_ge", r && a->malloc_size(r) >= 5000);
	a->free(r);
	rec("zero.null", a->reallocf(a->malloc(16), 0) == NULL);
}

/* ---- good_size / huge allocations ---- */
static void
c_goodsize(struct api *a)
{
	static const size_t v[] = {
		0, 1, (size_t)1 << 20, ((size_t)1 << 20) + 1, (size_t)1 << 40,
		(size_t)1 << 62, (size_t)-1 - 8192, (size_t)-1,
	};
	char id[64];
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		size_t g = a->malloc_good_size(v[i]);
		snprintf(id, sizeof id, "g%u.ge", i);
		rec(id, g >= v[i]);
		snprintf(id, sizeof id, "g%u.idem", i);
		rec(id, a->malloc_good_size(g) == g);
		snprintf(id, sizeof id, "g%u.val", i);
		rec(id, (long long)g);
	}
}

static void
c_malloc_huge(struct api *a)
{
	static const size_t v[] = { (size_t)-1, (size_t)-1 / 2, (size_t)1 << 62 };
	char id[64];
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) {
		errno = 0;
		void *p = a->malloc(v[i]);
		snprintf(id, sizeof id, "m%u.null", i);
		rec(id, p == NULL);
		snprintf(id, sizeof id, "m%u.errno", i);
		rec(id, errno);
		a->free(p);
	}
}

/* ---- batch ---- */
static void
c_batch(struct api *a)
{
	void *res[16];
	malloc_zone_t *z = a->default_zone();
	unsigned n = a->zone_batch_malloc(z, 64, res, 16);
	rec("d.count_le", n <= 16);
	rec("d.count_pos", n > 0);
	int nonnull = 1, distinct = 1, sized = 1;
	for (unsigned i = 0; i < n && i < 16; i++) {
		nonnull &= res[i] != NULL;
		sized &= res[i] && a->malloc_size(res[i]) >= 64;
		for (unsigned j = 0; j < i; j++) distinct &= res[i] != res[j];
	}
	rec("d.nonnull", nonnull);
	rec("d.distinct", distinct);
	rec("d.size_ge", sized);
	if (n && n <= 16) a->zone_batch_free(z, res, n);
	malloc_zone_t *c = a->create_zone(0, 0);
	n = a->zone_batch_malloc(c, 100, res, 8);
	rec("c.count_le", n <= 8);
	if (n && n <= 8) a->zone_batch_free(c, res, n);
	malloc_statistics_t st = {0};
	a->zone_statistics(c, &st);
	rec("c.blocks_after_free", st.blocks_in_use);
	a->destroy_zone(c);
}

/* ---- malloc_with_options ---- */
static void
c_options(struct api *a)
{
	if (!a->malloc_with_options) {
		rec("missing", 1);
		return;
	}
	malloc_zone_t *z = a->default_zone();
	void *p = a->malloc_with_options(z, 0, 100, 0);
	rec("none.nonnull", p != NULL);
	rec("none.size_ge", p && a->malloc_size(p) >= 100);
	a->free(p);
	p = a->malloc_with_options(z, 64, 100, 0);
	rec("a64.aligned", p && ((uintptr_t)p % 64) == 0);
	a->free(p);
	p = a->malloc_with_options(z, 0, 100, 1);
	int zero = p != NULL;
	if (p) {
		unsigned char *q = p;
		for (int i = 0; i < 100 && zero; i++) zero &= q[i] == 0;
	}
	rec("clear.zeroed", zero);
	a->free(p);
	p = a->malloc_with_options(z, 3, 100, 0);
	rec("a3.null", p == NULL);
	a->free(p);
}

/* ---- pressure relief ---- */
static void
c_pressure(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	void *ps[8];
	for (int i = 0; i < 8; i++) ps[i] = a->zone_malloc(z, 4096);
	size_t got = a->zone_pressure_relief(z, 0);
	obs("created.bytes", (long long)got);
	obs("created.bytes_pos", got > 0);
	for (int i = 0; i < 8; i++) a->zone_free(z, ps[i]);
	a->destroy_zone(z);
	size_t d = a->zone_pressure_relief(a->default_zone(), 0);
	obs("default.bytes", (long long)d);
	rec("default.ge0", 1);
}

/* ---- zone check ---- */
static void
c_zonecheck(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	void *p = a->zone_malloc(z, 100);
	rec("created.after_alloc", a->zone_check(z));
	a->zone_free(z, p);
	rec("created.after_free", a->zone_check(z));
	void *q = a->malloc(100);
	rec("default.after_alloc", a->zone_check(a->default_zone()));
	a->free(q);
	rec("default.after_free", a->zone_check(a->default_zone()));
	a->destroy_zone(z);
}

/* ---- claimed address ---- */
static void
c_claimed(struct api *a)
{
	void *p = a->malloc(100);
	rec("own", a->claimed(p));
	rec("interior", a->claimed((char *)p + 1));
	rec("null", a->claimed(NULL));
	int stackvar = 0;
	rec("stack", a->claimed(&stackvar));
	static char staticvar[64];
	rec("static", a->claimed(staticvar));
	malloc_zone_t *z = a->default_zone();
	rec("zone_own", a->zone_claimed(z, p));
	rec("zone_null", a->zone_claimed(z, NULL));
	a->free(p);
	obs("freed", a->claimed(p));
	malloc_zone_t *c = a->create_zone(0, 0);
	void *q = a->zone_malloc(c, 100);
	rec("zone_created_own", a->zone_claimed(c, q));
	obs("zone_wrong", a->zone_claimed(z, q));
	a->zone_free(c, q);
	a->destroy_zone(c);
}

/* ---- purgeable zone ---- */
static void
c_purgeable(struct api *a)
{
	malloc_zone_t *pz = a->purgeable_zone();
	rec("zone_nonnull", pz != NULL);
	if (!pz) return;
	void *p = a->zone_malloc(pz, 100);
	rec("alloc_nonnull", p != NULL);
	if (!p) return;
	memset(p, 0x5a, 100);
	a->make_purgeable(p);
	int rc = a->make_nonpurgeable(p);
	rec("nonpurgeable_rc", rc);
	int kept = rc == 0;
	for (int i = 0; i < 100 && kept; i++) kept &= ((unsigned char *)p)[i] == 0x5a;
	rec("contents_kept", kept);
	rec("from_ptr_zone", a->from_ptr(p) == pz);
	a->zone_free(pz, p);
}

/* ---- zone name ---- */
static void
c_zonename(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	recs("created", a->get_zone_name(z));
	a->set_zone_name(z, "C187-zone");
	recs("renamed", a->get_zone_name(z));
	a->set_zone_name(z, NULL);
	recs("name_null", a->get_zone_name(z));
	a->destroy_zone(z);
	obss("default", a->get_zone_name(a->default_zone()));
}

/* ---- mstats ---- */
static void
c_mstats(struct api *a)
{
	if (!a->mstats) {
		rec("missing", 1);
		return;
	}
	a->free(a->malloc(16));
	struct mstats b = a->mstats();
	void *p = a->malloc(100);
	struct mstats m = a->mstats();
	rec("alloc.chunks_delta", (long long)m.chunks_used - (long long)b.chunks_used);
	rec("alloc.bytes_pos", m.bytes_used > b.bytes_used);
	a->free(p);
	struct mstats e = a->mstats();
	rec("free.chunks_back", (long long)e.chunks_used - (long long)b.chunks_used);
	obs("chunks_free_pos", b.chunks_free > 0);
}

/* ---- vfree / nano / thread options ---- */
static void
c_vfree(struct api *a)
{
	void *p = a->valloc(100);
	rec("nonnull", p != NULL);
	rec("from_ptr", a->from_ptr(p) == a->default_zone());
	if (a->vfree) a->vfree(p);
	else a->free(p);
	rec("after.no_crash", 1);
	void *q = a->malloc(100);
	rec("next.nonnull", q != NULL);
	a->free(q);
}

static void
c_nano(struct api *a)
{
	if (!a->engaged_nano) {
		rec("missing", 1);
		return;
	}
	obs("engaged", a->engaged_nano());
}

static void
c_threadopts(struct api *a)
{
	if (!a->get_thread_options || !a->set_thread_options) {
		rec("missing", 1);
		return;
	}
	uint64_t orig = a->get_thread_options();
	a->set_thread_options(0);
	rec("zero", a->get_thread_options() == 0);
	a->set_thread_options(orig);
	rec("restored", a->get_thread_options() == orig);
}

/* ---- memalign / posix_memalign errno ---- */
static void
c_memalign(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	volatile size_t big = (size_t)1 << 63;
	void *p = a->zone_memalign(z, (size_t)1 << 20, 100);
	rec("a20.aligned", p && ((uintptr_t)p % ((size_t)1 << 20)) == 0);
	rec("a20.size_ge", p && a->malloc_size(p) >= 100);
	a->zone_free(z, p);
	errno = 0;
	p = a->zone_memalign(z, big, 100);
	rec("a63.null", p == NULL);
	rec("a63.errno", errno);
	a->zone_free(z, p);
	errno = 0;
	p = a->zone_memalign(z, 3, 100);
	rec("a3.null", p == NULL);
	rec("a3.errno", errno);
	a->destroy_zone(z);
	errno = 0;
	p = a->zone_memalign(a->default_zone(), big, 100);
	rec("d.a63.null", p == NULL);
	rec("d.a63.errno", errno);
	a->free(p);
}

static void
c_pm_errno(struct api *a)
{
	volatile size_t big = (size_t)1 << 63;
	volatile size_t max = (size_t)-1;
	volatile size_t half = (size_t)-1 / 2;
	void *p = NULL;
	errno = 0;
	int rc = a->posix_memalign(&p, big, 100);
	rec("a63.rc", rc);
	rec("a63.errno", errno);
	a->free(p);
	errno = 0;
	p = NULL;
	rc = a->posix_memalign(&p, 16, max);
	rec("max.rc", rc);
	rec("max.errno", errno);
	a->free(p);
	errno = 0;
	p = NULL;
	rc = a->posix_memalign(&p, 16, half);
	rec("half.rc", rc);
	rec("half.errno", errno);
	a->free(p);
	errno = 0;
	p = NULL;
	rc = a->posix_memalign(&p, 3, 12);
	rec("a3.rc", rc);
	rec("a3.errno", errno);
	a->free(p);
	errno = 0;
	p = a->aligned_alloc(4096, max);
	rec("aa_max.null", p == NULL);
	rec("aa_max.errno", errno);
	a->free(p);
	errno = 0;
	p = a->aligned_alloc(4096, 100);
	rec("aa4096.nonnull", p != NULL);
	rec("aa4096.errno", errno);
	a->free(p);
}

/* ---- statistics ---- */
static void
c_stats_default(struct api *a)
{
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	malloc_zone_t *z = a->default_zone();
	a->zone_statistics(z, &s0);
	void *p = a->malloc(100);
	a->zone_statistics(z, &s1);
	rec("alloc.blocks_delta", (long long)s1.blocks_in_use - (long long)s0.blocks_in_use);
	obs("alloc.size_delta", (long long)s1.size_in_use - (long long)s0.size_in_use);
	a->free(p);
	a->zone_statistics(z, &s2);
	rec("free.blocks_delta", (long long)s2.blocks_in_use - (long long)s0.blocks_in_use);
	rec("free.size_eq0", s2.size_in_use == s0.size_in_use);
}

static void
c_stats_created(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s0 = {0}, s1 = {0}, s2 = {0};
	a->zone_statistics(z, &s0);
	rec("zero", s0.blocks_in_use == 0 && s0.size_in_use == 0);
	void *p = a->zone_malloc(z, 100);
	a->zone_statistics(z, &s1);
	rec("alloc.blocks", s1.blocks_in_use);
	rec("alloc.size_pos", s1.size_in_use > 0);
	a->zone_free(z, p);
	a->zone_statistics(z, &s2);
	rec("free.blocks", s2.blocks_in_use);
	rec("free.size_zero", s2.size_in_use == 0);
	obs("free.max_pos", s2.max_size_in_use > 0);
	a->destroy_zone(z);
}

/* ---- from_ptr / malloc_size ---- */
static void
c_fromptr(struct api *a)
{
	malloc_zone_t *z = a->default_zone();
	void *p = a->calloc(1, 100);
	rec("calloc", a->from_ptr(p) == z);
	a->free(p);
	p = a->valloc(100);
	rec("valloc", a->from_ptr(p) == z);
	a->free(p);
	p = NULL;
	a->posix_memalign(&p, 256, 100);
	rec("memalign", a->from_ptr(p) == z);
	a->free(p);
	p = a->realloc(NULL, 100);
	rec("realloc_null", a->from_ptr(p) == z);
	a->free(p);
	rec("null", a->from_ptr(NULL) == NULL);
	p = a->malloc(100);
	rec("interior", a->from_ptr((char *)p + 1) == a->default_zone());
	a->free(p);
	rec("freed_null", a->from_ptr(p) == NULL);
}

static void
c_malloc_size(struct api *a)
{
	rec("null", (long long)a->malloc_size(NULL));
	void *p = a->malloc(0);
	rec("zero_pos", a->malloc_size(p) > 0);
	a->free(p);
	p = a->valloc(1);
	rec("valloc_ge_pg", a->malloc_size(p) >= (size_t)sysconf(_SC_PAGESIZE));
	a->free(p);
}

/* ---- zone realloc edges ---- */
static void
c_zone_realloc(struct api *a)
{
	malloc_zone_t *z = a->default_zone();
	errno = 0;
	void *p = a->zone_realloc(z, NULL, 0);
	rec("null0.null", p == NULL);
	rec("null0.errno", errno);
	a->free(p);
	p = a->zone_realloc(z, NULL, 100);
	rec("null100.nonnull", p != NULL);
	rec("null100.size_ge", p && a->malloc_size(p) >= 100);
	a->free(p);
	unsigned char *q = a->zone_malloc(z, 200);
	for (int i = 0; i < 200 && q; i++) q[i] = (unsigned char)(i + 1);
	errno = 0;
	p = a->zone_realloc(z, q, 0);
	rec("to0.null", p == NULL);
	rec("to0.errno", errno);
	a->free(p);
	q = a->zone_malloc(z, 200);
	for (int i = 0; i < 200; i++) q[i] = (unsigned char)(i + 1);
	q = a->zone_realloc(z, q, 8);
	int kept = q != NULL;
	for (int i = 0; i < 8 && kept; i++) kept &= q[i] == (unsigned char)(i + 1);
	rec("shrink.kept", kept);
	rec("shrink.size_ge", q && a->malloc_size(q) >= 8);
	a->free(q);
}

/* ---- realloc edges ---- */
static void
c_realloc_edges(struct api *a)
{
	void *p = a->realloc(NULL, 0);
	rec("null0.null", p == NULL);
	a->free(p);
	p = a->malloc(16);
	if (p) memset(p, 0x5a, 16);
	p = a->realloc(p, 4096);
	int kept = p != NULL;
	for (int i = 0; i < 16 && kept; i++) kept &= ((unsigned char *)p)[i] == 0x5a;
	rec("grow.kept", kept);
	rec("grow.size_ge", p && a->malloc_size(p) >= 4096);
	a->free(p);
	p = a->malloc(4096);
	if (p) memset(p, 0x6b, 4096);
	p = a->realloc(p, 16);
	int kept2 = p != NULL;
	for (int i = 0; i < 16 && kept2; i++) kept2 &= ((unsigned char *)p)[i] == 0x6b;
	rec("shrink.kept", kept2);
	a->free(p);
}

/* ---- calloc overflow ---- */
static void
c_calloc_ov(struct api *a)
{
	void *p;
	errno = 0;
	p = a->calloc((size_t)-1, 2);
	rec("max.null", p == NULL);
	rec("max.errno", errno);
	a->free(p);
	errno = 0;
	p = a->calloc((size_t)1 << 62, 8);
	rec("big.null", p == NULL);
	rec("big.errno", errno);
	a->free(p);
	malloc_zone_t *z = a->default_zone();
	errno = 0;
	p = a->zone_calloc(z, (size_t)-1, 2);
	rec("zone.max.null", p == NULL);
	rec("zone.max.errno", errno);
	a->zone_free(z, p);
	p = a->calloc(0, 0);
	rec("zero.nonnull", p != NULL);
	rec("zero.size_pos", p && a->malloc_size(p) > 0);
	a->free(p);
}

/* ---- posix_memalign alignment edges ---- */
static void
c_pm_align(struct api *a)
{
	static const size_t al[] = { 0, 1, 2, 3, 4, 8, 24, 64 };
	char id[64];
	for (unsigned i = 0; i < sizeof al / sizeof al[0]; i++) {
		void *p = NULL;
		errno = 0;
		int rc = a->posix_memalign(&p, al[i], 100);
		size_t want = al[i] < sizeof(void *) ? sizeof(void *) : al[i];
		snprintf(id, sizeof id, "a%u.rc", i);
		rec(id, rc);
		snprintf(id, sizeof id, "a%u.p_nonnull", i);
		rec(id, p != NULL);
		snprintf(id, sizeof id, "a%u.aligned", i);
		rec(id, p == NULL || ((uintptr_t)p % want) == 0);
		a->free(p);
	}
}

/* ---- zone valloc / calloc / batch edges ---- */
static void
c_zone_extra(struct api *a)
{
	malloc_zone_t *z = a->default_zone();
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	void *p = a->zone_valloc(z, 1);
	rec("valloc.page_aligned", p && ((uintptr_t)p % pg) == 0);
	rec("valloc.size_ge", p && a->malloc_size(p) >= pg);
	a->zone_free(z, p);
	p = a->zone_valloc(z, pg + 1);
	rec("valloc2.page_aligned", p && ((uintptr_t)p % pg) == 0);
	rec("valloc2.size_ge", p && a->malloc_size(p) >= pg + 1);
	a->zone_free(z, p);
	p = a->zone_calloc(z, 10, 10);
	int zero = p != NULL;
	for (int i = 0; i < 100 && zero; i++) zero &= ((unsigned char *)p)[i] == 0;
	rec("calloc.zeroed", zero);
	a->zone_free(z, p);
	void *arr[4];
	unsigned n = a->zone_batch_malloc(z, 16, arr, 0);
	rec("batch0.count", n);
}

/* ---- zone statistics fields ---- */
static void
c_stats_fields(struct api *a)
{
	malloc_zone_t *z = a->create_zone(0, 0);
	malloc_statistics_t s1 = {0}, s2 = {0};
	void *p = a->zone_malloc(z, 100);
	a->zone_statistics(z, &s1);
	obs("alloc.max_pos", s1.max_size_in_use > 0);
	obs("alloc.size_allocated_pos", s1.size_allocated > 0);
	a->zone_free(z, p);
	a->zone_statistics(z, &s2);
	obs("free.max", (long long)s2.max_size_in_use);
	obs("free.size_allocated", (long long)s2.size_allocated);
	a->destroy_zone(z);
	malloc_zone_t *d = a->default_zone();
	malloc_statistics_t d2 = {0};
	void *q = a->malloc(100);
	a->free(q);
	a->zone_statistics(d, &d2);
	obs("default.size_allocated_pos", d2.size_allocated > 0);
	obs("default.free_max_pos", d2.max_size_in_use > 0);
}

/* ---- zone enumeration ---- */
static kern_return_t
reader_self(task_t task, vm_address_t addr, vm_size_t size, void **local)
{
	(void)task;
	(void)size;
	*local = (void *)addr;
	return KERN_SUCCESS;
}

static void
c_zoneenum(struct api *a)
{
	vm_address_t *zones = NULL;
	unsigned n = 0;
	a->get_all_zones(mach_task_self(), reader_self, &zones, &n);
	rec("count_pos", n > 0);
	rec("count_eq_num", a->num_zones && n == (unsigned)*a->num_zones);
	int has_default = 0;
	for (unsigned i = 0; i < n; i++) has_default |= zones[i] == (vm_address_t)a->default_zone();
	obs("has_default", has_default);
	int32_t n0 = a->num_zones ? *a->num_zones : -1;
	malloc_zone_t *z = a->create_zone(0, 0);
	rec("create_delta", a->num_zones ? *a->num_zones - n0 : -1);
	a->unregister_zone(z);
	rec("unregister_delta", a->num_zones ? *a->num_zones - n0 : -1);
	a->destroy_zone(z);
	rec("destroy_delta", a->num_zones ? *a->num_zones - n0 : -1);
}

static const struct {
	const char *name;
	void (*fn)(struct api *);
} cases[] = {
	{ "reallocarray", c_reallocarray },
	{ "reallocf", c_reallocf },
	{ "goodsize", c_goodsize },
	{ "malloc_huge", c_malloc_huge },
	{ "batch", c_batch },
	{ "options", c_options },
	{ "pressure", c_pressure },
	{ "zonecheck", c_zonecheck },
	{ "claimed", c_claimed },
	{ "purgeable", c_purgeable },
	{ "zonename", c_zonename },
	{ "mstats", c_mstats },
	{ "vfree", c_vfree },
	{ "nano", c_nano },
	{ "threadopts", c_threadopts },
	{ "memalign", c_memalign },
	{ "pm_errno", c_pm_errno },
	{ "stats_default", c_stats_default },
	{ "stats_created", c_stats_created },
	{ "fromptr", c_fromptr },
	{ "malloc_size", c_malloc_size },
	{ "zone_realloc", c_zone_realloc },
	{ "realloc_edges", c_realloc_edges },
	{ "calloc_ov", c_calloc_ov },
	{ "pm_align", c_pm_align },
	{ "zone_extra", c_zone_extra },
	{ "stats_fields", c_stats_fields },
	{ "zoneenum", c_zoneenum },
};

struct ent {
	char key[128];
	char h[160];
	char e[160];
	int has_h, has_e;
};

static struct ent ents[1024];
static int nents;

static struct ent *
ent_for(const char *key)
{
	for (int i = 0; i < nents; i++) {
		if (strcmp(ents[i].key, key) == 0) return &ents[i];
	}
	if (nents >= (int)(sizeof ents / sizeof ents[0])) return NULL;
	struct ent *x = &ents[nents++];
	memset(x, 0, sizeof *x);
	snprintf(x->key, sizeof x->key, "%s", key);
	return x;
}

static void
run_case(const char *name, void (*fn)(struct api *))
{
	char buf[65536];
	size_t len = 0;
	fflush(stdout);
	int fd[2];
	if (pipe(fd) != 0) return;
	pid_t pid = fork();
	if (pid == 0) {
		close(fd[0]);
		dup2(fd[1], 1);
		close(fd[1]);
		setvbuf(stdout, NULL, _IONBF, 0);
		alarm(10);
		g_case = name;
		g_side = "h";
		fn(&H);
		g_side = "e";
		fn(&E);
		fflush(stdout);
		_exit(0);
	}
	close(fd[1]);
	ssize_t r;
	while (len < sizeof buf - 1 && (r = read(fd[0], buf + len, sizeof buf - 1 - len)) > 0) {
		len += (size_t)r;
	}
	close(fd[0]);
	int st = 0;
	waitpid(pid, &st, 0);
	buf[len] = 0;
	char *line = buf, *nl;
	while ((nl = strchr(line, '\n'))) {
		*nl = 0;
		char *sp = strchr(line, ' ');
		if (sp && strncmp(line, "c187.", 5) == 0) {
			*sp = 0;
			char *val = sp + 1;
			char *eq = strchr(val, '=');
			if (eq) {
				*eq = 0;
				struct ent *x = ent_for(line);
				if (x) {
					if (strcmp(val, "h") == 0) {
						snprintf(x->h, sizeof x->h, "%s", eq + 1);
						x->has_h = 1;
					} else if (strcmp(val, "e") == 0) {
						snprintf(x->e, sizeof x->e, "%s", eq + 1);
						x->has_e = 1;
					}
				}
			}
		}
		line = nl + 1;
	}
	if (WIFSIGNALED(st)) {
		printf("C187-CASE %s CRASH signal=%d\n", name, WTERMSIG(st));
	}
}

static int
pinned(const char *key)
{
	return strstr(key, ".obs.") == NULL;
}

int
main(int argc, char **argv)
{
	const char *golden = NULL;
	const char *fresh = NULL;
	int want_golden = 0;
	int want_check_e = 0;
	if (argc > 2 && strcmp(argv[1], "--check") == 0) {
		golden = argv[2];
		fresh = argc > 3 ? argv[3] : NULL;
	} else if (argc > 2 && strcmp(argv[1], "--check-e") == 0) {
		golden = argv[2];
		fresh = argc > 3 ? argv[3] : NULL;
		want_check_e = 1;
	} else if (argc > 1 && strcmp(argv[1], "--golden") == 0) {
		want_golden = 1;
		fresh = argc > 2 ? argv[2] : NULL;
	} else {
		fresh = argc > 1 ? argv[1] : NULL;
	}
	setvbuf(stdout, NULL, _IONBF, 0);

	void *fh = NULL;
	if (fresh) {
		fh = dlopen(fresh, RTLD_LAZY | RTLD_LOCAL);
		if (!fh) {
			printf("C187-FAIL fresh-load %s\n", dlerror());
			return 1;
		}
	}
	if (!fill(&H, RTLD_DEFAULT)) {
		printf("C187-FAIL host-symbols\n");
		return 1;
	}
	if (fh) {
		if (!fill(&E, fh)) {
			printf("C187-FAIL eden-symbols\n");
			return 1;
		}
	} else {
		E = H;
	}

	for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
		run_case(cases[i].name, cases[i].fn);
	}

	if (want_golden) {
		for (int i = 0; i < nents; i++) {
			if (pinned(ents[i].key) && ents[i].has_h) printf("%s=%s\n", ents[i].key, ents[i].h);
		}
		return 0;
	}

	if (!golden) {
		int ne = 0, np = 0;
		for (int i = 0; i < nents; i++) {
			struct ent *x = &ents[i];
			int eq = x->has_h && x->has_e && strcmp(x->h, x->e) == 0;
			if (pinned(x->key)) np++;
			if (!eq) {
				ne++;
				printf("C187-DIFF %s h=%s e=%s\n", x->key,
				    x->has_h ? x->h : "(none)", x->has_e ? x->e : "(none)");
			} else if (!pinned(x->key)) {
				printf("C187-OBS %s h=%s\n", x->key, x->h);
			}
		}
		printf("C187-DONE keys=%d pinned=%d ne=%d\n", nents, np, ne);
		return 0;
	}

	FILE *g = fopen(golden, "r");
	if (!g) {
		printf("C187-FAIL no-golden %s\n", golden);
		return 1;
	}
	int ok = 0, bad = 0;
	for (int i = 0; i < nents; i++) {
		struct ent *x = &ents[i];
		if (!pinned(x->key)) continue;
		int has = want_check_e ? x->has_e : x->has_h;
		const char *val = want_check_e ? x->e : x->h;
		char line[256], want[192];
		int found = 0;
		rewind(g);
		snprintf(want, sizeof want, "%s=%s", x->key, has ? val : "(none)");
		while (fgets(line, sizeof line, g)) {
			line[strcspn(line, "\n")] = 0;
			if (strcmp(line, want) == 0) {
				found = 1;
				break;
			}
		}
		if (found) ok++;
		else {
			bad++;
			printf("C187-MISMATCH %s got %s\n", x->key, has ? val : "(none)");
		}
	}
	fclose(g);
	if (bad) {
		printf("C187-FAIL %d/%d\n", ok, ok + bad);
		return 1;
	}
	printf("C187-PASS %d/%d\n", ok, ok);
	return 0;
}
