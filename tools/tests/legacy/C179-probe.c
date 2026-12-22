/*
 * C179 probe - libsystem_malloc breadth 11: zone statistics after free,
 * from_ptr edges, realloc class transitions, valloc/alignment matrices,
 * zone enumeration deltas, good_size/malloc_size invariants.
 *
 * Without an argument the checks run on the process allocator (the host
 * golden); with FRESH_DYLIB they run on a freshly dlopened copy of Eden's
 * dylib, so the same golden pins both sides without a boot.
 *
 * Checks are counts, flags and errno values only (no addresses).
 *
 * Usage: C179-probe [FRESH_DYLIB]                  print checks
 *        C179-probe --check GOLDEN [FRESH_DYLIB]    compare with golden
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
#include <unistd.h>

#define MAXCHK 160
static struct { char id[64]; char val[160]; } checks[MAXCHK];
static int nchecks;

static void
chk(const char *id, long long v)
{
	if (nchecks >= MAXCHK) return;
	snprintf(checks[nchecks].id, sizeof checks[nchecks].id, "%s", id);
	snprintf(checks[nchecks].val, sizeof checks[nchecks].val, "%lld", v);
	nchecks++;
}

static void
chkf(const char *fmt, const char *tag, long long v)
{
	char id[64];
	snprintf(id, sizeof id, fmt, tag);
	chk(id, v);
}

struct api {
	malloc_zone_t *(*default_zone)(void);
	malloc_zone_t *(*create_zone)(vm_size_t, unsigned);
	void (*destroy_zone)(malloc_zone_t *);
	void (*unregister_zone)(malloc_zone_t *);
	malloc_zone_t *(*from_ptr)(const void *);
	void *(*malloc)(size_t);
	void *(*calloc)(size_t, size_t);
	void *(*realloc)(void *, size_t);
	void *(*valloc)(size_t);
	void (*free)(void *);
	size_t (*malloc_size)(const void *);
	size_t (*malloc_good_size)(size_t);
	int (*posix_memalign)(void **, size_t, size_t);
	void *(*aligned_alloc)(size_t, size_t);
	void *(*zone_malloc)(malloc_zone_t *, size_t);
	void *(*zone_calloc)(malloc_zone_t *, size_t, size_t);
	void *(*zone_realloc)(malloc_zone_t *, void *, size_t);
	void *(*zone_valloc)(malloc_zone_t *, size_t);
	void *(*zone_memalign)(malloc_zone_t *, size_t, size_t);
	void (*zone_free)(malloc_zone_t *, void *);
	void (*zone_statistics)(malloc_zone_t *, malloc_statistics_t *);
	int32_t *num_zones;
	kern_return_t (*get_all_zones)(task_t, memory_reader_t, vm_address_t **, unsigned *);
};

static struct api H;

static void
fill_host(struct api *a)
{
	a->default_zone = malloc_default_zone;
	a->create_zone = malloc_create_zone;
	a->destroy_zone = malloc_destroy_zone;
	a->unregister_zone = malloc_zone_unregister;
	a->from_ptr = malloc_zone_from_ptr;
	a->malloc = malloc;
	a->calloc = calloc;
	a->realloc = realloc;
	a->valloc = valloc;
	a->free = free;
	a->malloc_size = malloc_size;
	a->malloc_good_size = malloc_good_size;
	a->posix_memalign = posix_memalign;
	a->aligned_alloc = aligned_alloc;
	a->zone_malloc = malloc_zone_malloc;
	a->zone_calloc = malloc_zone_calloc;
	a->zone_realloc = malloc_zone_realloc;
	a->zone_valloc = malloc_zone_valloc;
	a->zone_memalign = malloc_zone_memalign;
	a->zone_free = malloc_zone_free;
	a->zone_statistics = malloc_zone_statistics;
	a->num_zones = (int32_t *)dlsym(RTLD_DEFAULT, "malloc_num_zones");
	a->get_all_zones = malloc_get_all_zones;
}

static int
fill_fresh(struct api *a, void *fh)
{
	a->default_zone = (malloc_zone_t *(*)(void))dlsym(fh, "malloc_default_zone");
	a->create_zone = (malloc_zone_t *(*)(vm_size_t, unsigned))dlsym(fh, "malloc_create_zone");
	a->destroy_zone = (void (*)(malloc_zone_t *))dlsym(fh, "malloc_destroy_zone");
	a->unregister_zone = (void (*)(malloc_zone_t *))dlsym(fh, "malloc_zone_unregister");
	a->from_ptr = (malloc_zone_t *(*)(const void *))dlsym(fh, "malloc_zone_from_ptr");
	a->malloc = (void *(*)(size_t))dlsym(fh, "malloc");
	a->calloc = (void *(*)(size_t, size_t))dlsym(fh, "calloc");
	a->realloc = (void *(*)(void *, size_t))dlsym(fh, "realloc");
	a->valloc = (void *(*)(size_t))dlsym(fh, "valloc");
	a->free = (void (*)(void *))dlsym(fh, "free");
	a->malloc_size = (size_t (*)(const void *))dlsym(fh, "malloc_size");
	a->malloc_good_size = (size_t (*)(size_t))dlsym(fh, "malloc_good_size");
	a->posix_memalign = (int (*)(void **, size_t, size_t))dlsym(fh, "posix_memalign");
	a->aligned_alloc = (void *(*)(size_t, size_t))dlsym(fh, "aligned_alloc");
	a->zone_malloc = (void *(*)(malloc_zone_t *, size_t))dlsym(fh, "malloc_zone_malloc");
	a->zone_calloc = (void *(*)(malloc_zone_t *, size_t, size_t))dlsym(fh, "malloc_zone_calloc");
	a->zone_realloc = (void *(*)(malloc_zone_t *, void *, size_t))dlsym(fh, "malloc_zone_realloc");
	a->zone_valloc = (void *(*)(malloc_zone_t *, size_t))dlsym(fh, "malloc_zone_valloc");
	a->zone_memalign = (void *(*)(malloc_zone_t *, size_t, size_t))dlsym(fh, "malloc_zone_memalign");
	a->zone_free = (void (*)(malloc_zone_t *, void *))dlsym(fh, "malloc_zone_free");
	a->zone_statistics = (void (*)(malloc_zone_t *, malloc_statistics_t *))dlsym(fh, "malloc_zone_statistics");
	a->num_zones = (int32_t *)dlsym(fh, "malloc_num_zones");
	a->get_all_zones = (kern_return_t (*)(task_t, memory_reader_t, vm_address_t **, unsigned *))dlsym(fh, "malloc_get_all_zones");
	return a->default_zone && a->create_zone && a->destroy_zone && a->from_ptr &&
	    a->malloc && a->calloc && a->realloc && a->valloc && a->free &&
	    a->malloc_size && a->malloc_good_size && a->posix_memalign &&
	    a->aligned_alloc && a->zone_malloc && a->zone_calloc &&
	    a->zone_realloc && a->zone_valloc && a->zone_memalign &&
	    a->zone_free && a->zone_statistics && a->get_all_zones;
}

/* ---- statistics after alloc/free sequences in a created zone ---- */
static void
stats_checks(struct api *a)
{
	static const size_t sizes[] = { 16, 100, 5000, 100000 };
	char id[64];
	for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
		size_t n = sizes[i];
		malloc_zone_t *z = a->create_zone(0, 0);
		malloc_statistics_t s = {0};
		void *p = a->zone_malloc(z, n), *q = a->zone_malloc(z, n);
		a->zone_statistics(z, &s);
		snprintf(id, sizeof id, "st.%zu.2alloc.blocks", n);
		chk(id, s.blocks_in_use);
		snprintf(id, sizeof id, "st.%zu.2alloc.size_pos", n);
		chk(id, s.size_in_use > 0);
		a->zone_free(z, p);
		memset(&s, 0, sizeof s);
		a->zone_statistics(z, &s);
		snprintf(id, sizeof id, "st.%zu.free1.blocks", n);
		chk(id, s.blocks_in_use);
		a->zone_free(z, q);
		memset(&s, 0, sizeof s);
		a->zone_statistics(z, &s);
		snprintf(id, sizeof id, "st.%zu.free2.blocks", n);
		chk(id, s.blocks_in_use);
		snprintf(id, sizeof id, "st.%zu.free2.size_zero", n);
		chk(id, s.size_in_use == 0);
		p = a->zone_malloc(z, n);
		memset(&s, 0, sizeof s);
		a->zone_statistics(z, &s);
		snprintf(id, sizeof id, "st.%zu.reuse.blocks", n);
		chk(id, s.blocks_in_use);
		a->zone_free(z, p);
		memset(&s, 0, sizeof s);
		a->zone_statistics(z, &s);
		snprintf(id, sizeof id, "st.%zu.reuse_free.blocks", n);
		chk(id, s.blocks_in_use);
		a->destroy_zone(z);
	}
}

/* ---- from_ptr edges ---- */
static void
fromptr_checks(struct api *a)
{
	static const size_t sizes[] = { 16, 100, 5000, 100000 };
	char id[64];
	malloc_zone_t *hz = a->default_zone();
	for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
		size_t n = sizes[i];
		malloc_zone_t *z = a->create_zone(0, 0);
		void *p = a->zone_malloc(z, n);
		snprintf(id, sizeof id, "fp.%zu.own", n);
		chk(id, a->from_ptr(p) == z);
		snprintf(id, sizeof id, "fp.%zu.int1", n);
		chk(id, a->from_ptr((char *)p + 1) == z);
		snprintf(id, sizeof id, "fp.%zu.last", n);
		chk(id, a->from_ptr((char *)p + a->malloc_size(p) - 1) == z);
		snprintf(id, sizeof id, "fp.%zu.past", n);
		chk(id, a->from_ptr((char *)p + a->malloc_size(p)) == z);
		a->zone_free(z, p);
		a->destroy_zone(z);
	}
	void *p = a->malloc(100);
	chk("fp.default.own", a->from_ptr(p) == hz);
	chk("fp.default.int1", a->from_ptr((char *)p + 1) == hz);
	a->free(p);
	chk("fp.default.null", a->from_ptr(NULL) == NULL);
	int stackvar = 0;
	chk("fp.default.stack", a->from_ptr(&stackvar) == NULL);
	static char staticvar[64];
	chk("fp.default.static", a->from_ptr(staticvar) == NULL);
	p = a->calloc(1, 100);
	chk("fp.calloc", a->from_ptr(p) == hz);
	a->free(p);
	p = a->realloc(NULL, 100);
	chk("fp.realloc", a->from_ptr(p) == hz);
	a->free(p);
	p = a->valloc(100);
	chk("fp.valloc", a->from_ptr(p) == hz);
	a->free(p);
	p = NULL;
	a->posix_memalign(&p, 256, 100);
	chk("fp.memalign", a->from_ptr(p) == hz);
	a->free(p);
	p = a->malloc(100);
	a->free(p);
	chk("fp.freed", a->from_ptr(p) == NULL);
}

/* ---- realloc across size classes ---- */
static void
realloc_checks(struct api *a)
{
	static const size_t chain[] = { 1000, 5000, 100000, 16, 100, 1008, 1025 };
	char id[64];
	unsigned char *p = a->malloc(16);
	for (int i = 0; i < 16; i++) p[i] = (unsigned char)(i + 1);
	for (unsigned i = 0; i < sizeof chain / sizeof chain[0]; i++) {
		p = a->realloc(p, chain[i]);
		int kept = p != NULL;
		for (int k = 0; k < 16 && kept; k++) kept &= p[k] == (unsigned char)(k + 1);
		snprintf(id, sizeof id, "re.chain.%zu.kept", chain[i]);
		chk(id, kept);
		snprintf(id, sizeof id, "re.chain.%zu.size_ge", chain[i]);
		chk(id, p != NULL && a->malloc_size(p) >= chain[i]);
	}
	a->free(p);

	malloc_zone_t *z = a->create_zone(0, 0);
	p = a->zone_malloc(z, 16);
	for (int i = 0; i < 16; i++) p[i] = (unsigned char)(i + 1);
	for (unsigned i = 0; i < 3; i++) {
		size_t n = chain[i];
		p = a->zone_realloc(z, p, n);
		int kept = p != NULL;
		for (int k = 0; k < 16 && kept; k++) kept &= p[k] == (unsigned char)(k + 1);
		snprintf(id, sizeof id, "zre.chain.%zu.kept", n);
		chk(id, kept);
	}
	a->zone_free(z, p);
	a->destroy_zone(z);

	void *h = a->malloc(100), *e = a->realloc(h, 0);
	chk("re.zero.null", e == NULL);
	h = a->malloc(100);
	e = a->realloc(h, a->malloc_size(h));
	chk("re.same.nonnull", e != NULL);
	a->free(e);
	h = a->valloc(100);
	memset(h, 0x5a, 100);
	e = a->realloc(h, 5000);
	int kept = e != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= ((unsigned char *)e)[i] == 0x5a;
	chk("re.valloc.grow.kept", kept);
	a->free(e);
	h = a->valloc(10000);
	memset(h, 0x5a, 10000);
	e = a->realloc(h, 100);
	kept = e != NULL;
	for (int i = 0; i < 100 && kept; i++) kept &= ((unsigned char *)e)[i] == 0x5a;
	chk("re.valloc.shrink.kept", kept);
	a->free(e);
}

/* ---- valloc ---- */
static void
valloc_checks(struct api *a)
{
	static const size_t sizes[] = { 0, 1, 100, 4096, 4097, 16384, 16385, 100000, (1 << 20) + 1 };
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	char id[64];
	for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
		size_t n = sizes[i];
		void *p = a->valloc(n);
		snprintf(id, sizeof id, "va.%zu.aligned", n);
		chk(id, p != NULL && ((uintptr_t)p % pg) == 0);
		snprintf(id, sizeof id, "va.%zu.size_ge", n);
		chk(id, p != NULL && a->malloc_size(p) >= ((n + pg - 1) / pg) * pg);
		a->free(p);
	}
	malloc_zone_t *z = a->create_zone(0, 0);
	void *p = a->zone_valloc(z, 100);
	chk("va.zone.aligned", p != NULL && ((uintptr_t)p % pg) == 0);
	chk("va.zone.size_ge", p != NULL && a->malloc_size(p) >= pg);
	a->zone_free(z, p);
	a->destroy_zone(z);
}

/* ---- alignment ---- */
static void
align_checks(struct api *a)
{
	static const size_t aligns[] = { 1, 2, 4, 8, 16, 64, 4096, 1 << 20 };
	static const size_t sizes[] = { 1, 100, 4096 };
	char id[64];
	for (unsigned i = 0; i < sizeof aligns / sizeof aligns[0]; i++) {
		for (unsigned j = 0; j < sizeof sizes / sizeof sizes[0]; j++) {
			void *p = NULL;
			errno = 0;
			int rc = a->posix_memalign(&p, aligns[i], sizes[j]);
			int err = errno;
			snprintf(id, sizeof id, "al.%zu.%zu.rc", aligns[i], sizes[j]);
			chk(id, rc);
			snprintf(id, sizeof id, "al.%zu.%zu.errno", aligns[i], sizes[j]);
			chk(id, err);
			snprintf(id, sizeof id, "al.%zu.%zu.ok", aligns[i], sizes[j]);
			chk(id, rc != 0 || (p != NULL && ((uintptr_t)p % aligns[i]) == 0 &&
			    a->malloc_size(p) >= sizes[j]));
			a->free(p);
		}
	}
	static const size_t aa[][2] = { {8, 8}, {64, 64}, {4096, 100}, {3, 12}, {0, 8} };
	for (unsigned i = 0; i < sizeof aa / sizeof aa[0]; i++) {
		errno = 0;
		void *p = a->aligned_alloc(aa[i][0], aa[i][1]);
		int err = errno;
		snprintf(id, sizeof id, "aa.%zu.%zu.nonnull", aa[i][0], aa[i][1]);
		chk(id, p != NULL);
		snprintf(id, sizeof id, "aa.%zu.%zu.errno", aa[i][0], aa[i][1]);
		chk(id, err);
		a->free(p);
	}
	malloc_zone_t *z = a->create_zone(0, 0);
	static const size_t za[] = { 8, 64, 4096 };
	for (unsigned i = 0; i < sizeof za / sizeof za[0]; i++) {
		void *p = a->zone_memalign(z, za[i], 100);
		snprintf(id, sizeof id, "zma.%zu.ok", za[i]);
		chk(id, p != NULL && ((uintptr_t)p % za[i]) == 0 && a->malloc_size(p) >= 100);
		a->zone_free(z, p);
	}
	a->destroy_zone(z);
}

/* ---- zone enumeration ---- */
static kern_return_t
reader_self(task_t task, vm_address_t addr, vm_size_t size, void **local)
{
	(void)task; (void)size;
	*local = (void *)addr;
	return KERN_SUCCESS;
}

static void
enum_checks(struct api *a)
{
	vm_address_t *zones = NULL;
	unsigned count = 0;
	kern_return_t kr = a->get_all_zones(mach_task_self(), reader_self, &zones, &count);
	chk("az.rc", kr);
	chk("az.count_pos", count > 0);
	chk("az.count_num", a->num_zones && count == (unsigned)*a->num_zones);
	int has_default = 0;
	for (unsigned i = 0; i < count; i++) has_default |= zones[i] == (vm_address_t)a->default_zone();
	chk("az.has_default", has_default);
	int32_t n0 = a->num_zones ? *a->num_zones : -1;
	malloc_zone_t *z = a->create_zone(0, 0);
	int32_t n1 = a->num_zones ? *a->num_zones : -1;
	vm_address_t *zones2 = NULL;
	unsigned count2 = 0;
	a->get_all_zones(mach_task_self(), reader_self, &zones2, &count2);
	int has_created = 0;
	for (unsigned i = 0; i < count2; i++) has_created |= zones2[i] == (vm_address_t)z;
	chk("az.created_present", has_created);
	chk("az.create_delta", n1 - n0);
	a->unregister_zone(z);
	int32_t n2 = a->num_zones ? *a->num_zones : -1;
	chk("az.unregister_delta", n2 - n0);
	a->destroy_zone(z);
	int32_t n3 = a->num_zones ? *a->num_zones : -1;
	chk("az.destroy_delta", n3 - n0);
}

/* ---- good_size / malloc_size invariants ---- */
static void
size_checks(struct api *a)
{
	static const size_t sizes[] = { 0, 1, 15, 16, 17, 100, 129, 1000, 1008, 1009, 1025, 4097, 8193, 20000, 65536, (1 << 20) + 1 };
	char id[64];
	for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
		size_t n = sizes[i];
		size_t g = a->malloc_good_size(n);
		snprintf(id, sizeof id, "gs.%zu.ge", n);
		chk(id, g >= n);
		snprintf(id, sizeof id, "gs.%zu.idem", n);
		chk(id, a->malloc_good_size(g) == g);
		void *p = a->malloc(n);
		snprintf(id, sizeof id, "ms.%zu.ge", n);
		chk(id, a->malloc_size(p) >= n);
		snprintf(id, sizeof id, "ms.%zu.ge_good", n);
		chk(id, a->malloc_size(p) >= g);
		a->free(p);
	}
	chk("misc.size_null", a->malloc_size(NULL));
}

/* ---- calloc zeroing across classes ---- */
static void
calloc_checks(struct api *a)
{
	static const size_t sizes[] = { 1, 100, 1000, 10000, 100000 };
	char id[64];
	for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
		size_t n = sizes[i];
		unsigned char *p = a->calloc(1, n);
		int zero = p != NULL;
		for (size_t k = 0; k < n && zero; k++) zero &= p[k] == 0;
		snprintf(id, sizeof id, "cz.%zu", n);
		chk(id, zero);
		a->free(p);
	}
}

int
main(int argc, char **argv)
{
	const char *golden_path = NULL;
	const char *fresh_path = NULL;
	if (argc > 2 && strcmp(argv[1], "--check") == 0) {
		golden_path = argv[2];
		fresh_path = argc > 3 ? argv[3] : NULL;
	} else {
		fresh_path = argc > 1 ? argv[1] : NULL;
	}
	setvbuf(stdout, NULL, _IONBF, 0);

	if (fresh_path) {
		void *fh = dlopen(fresh_path, RTLD_LAZY | RTLD_LOCAL);
		if (!fh || !fill_fresh(&H, fh)) {
			printf("C179-FAIL fresh-load %s\n", fh ? "missing symbol" : dlerror());
			return 1;
		}
	} else {
		fill_host(&H);
	}

	stats_checks(&H);
	fromptr_checks(&H);
	realloc_checks(&H);
	valloc_checks(&H);
	align_checks(&H);
	enum_checks(&H);
	size_checks(&H);
	calloc_checks(&H);

	if (!golden_path) {
		for (int i = 0; i < nchecks; i++) printf("c179.%s=%s\n", checks[i].id, checks[i].val);
		printf("C179-DONE n=%d\n", nchecks);
		return 0;
	}

	FILE *g = fopen(golden_path, "r");
	if (!g) { printf("C179-FAIL no-golden %s\n", golden_path); return 1; }
	int ok = 0, bad = 0;
	for (int i = 0; i < nchecks; i++) {
		char line[256], want[192];
		int found = 0;
		rewind(g);
		snprintf(want, sizeof want, "c179.%s=%s", checks[i].id, checks[i].val);
		while (fgets(line, sizeof line, g)) {
			line[strcspn(line, "\n")] = 0;
			if (strcmp(line, want) == 0) { found = 1; break; }
		}
		if (found) ok++;
		else { bad++; printf("C179-MISMATCH %s got %s\n", checks[i].id, checks[i].val); }
	}
	fclose(g);
	if (bad) { printf("C179-FAIL %d/%d\n", ok, nchecks); return 1; }
	printf("C179-PASS %d/%d\n", ok, nchecks);
	return 0;
}
