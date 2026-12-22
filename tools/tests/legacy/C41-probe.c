/* SPDX-License-Identifier: MPL-2.0
 * C41 differential probe: libsystem_malloc / libsystem_blocks /
 * libsystem_platform surface used by unmodified macOS CLI binaries.
 * One deterministic line per check, compared host golden vs guest.
 */
#include <Block.h>
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <malloc/malloc.h>
#include <mach/mach.h>
#include <os/lock.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef long os_once_t;
typedef void (*os_function_t)(void *);
extern void _os_once(os_once_t *val, void *ctxt, os_function_t func);

typedef void *os_workgroup_t;
struct c41_join_token { uint32_t sig; char opaque[36]; };
extern os_workgroup_t os_workgroup_create(const char *name, void *attr);
extern int os_workgroup_copy_port(os_workgroup_t wg, mach_port_t *port_out);
extern void os_workgroup_cancel(os_workgroup_t wg);
extern bool os_workgroup_testcancel(os_workgroup_t wg);
extern int os_workgroup_join(os_workgroup_t wg, struct c41_join_token *tok);
extern void os_workgroup_leave(os_workgroup_t wg, struct c41_join_token *tok);
extern os_workgroup_t os_workgroup_parallel_create(const char *name, void *attr);
extern int os_workgroup_max_parallel_threads(os_workgroup_t wg, void *attr);

static int nchecks;
static char outbuf[262144];
static size_t outlen;
static int check_mode;
static const char *golden_path;
static const char *variants_path;

static void
emit(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(outbuf + outlen, sizeof(outbuf) - outlen, fmt, ap);
	va_end(ap);
	if (n > 0) {
		outlen += (size_t)n < sizeof(outbuf) - outlen ?
		    (size_t)n : sizeof(outbuf) - outlen - 1;
	}
}

static void
line(const char *name, const char *fmt, ...)
{
	va_list ap;
	emit("c41.%s=", name);
	va_start(ap, fmt);
	char tmp[512];
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	emit("%s\n", tmp);
	nchecks++;
}

static void
b(const char *name, bool v)
{
	line(name, "%d", v ? 1 : 0);
}

static void
u(const char *name, unsigned long long v)
{
	line(name, "%llu", v);
}

static void
s(const char *name, int err)
{
	line(name, "%d", err);
}

static void
malloc_sizes(void)
{
	static const size_t req[] = {
		0, 1, 7, 8, 9, 15, 16, 17, 24, 31, 32, 33, 47, 48, 49,
		63, 64, 65, 100, 127, 128, 129, 255, 256, 257, 500, 512,
		513, 1000, 1023, 1024, 1025, 2048, 4095, 4096, 4097,
		10000, 65536, 100000, 1048576,
	};
	char name[64];
	for (size_t i = 0; i < sizeof(req) / sizeof(req[0]); i++) {
		void *p = malloc(req[i]);
		snprintf(name, sizeof(name), "malloc.size.%zu", req[i]);
		b(name, p != NULL && malloc_size(p) >= req[i]);
		snprintf(name, sizeof(name), "malloc.usable.%zu", req[i]);
		u(name, p ? malloc_size(p) : 0);
		free(p);
		snprintf(name, sizeof(name), "malloc.good.%zu", req[i]);
		u(name, malloc_good_size(req[i]));
	}
	b("malloc.good.idempotent", malloc_good_size(malloc_good_size(1234)) ==
	    malloc_good_size(1234));
	b("malloc.good.ge", malloc_good_size(12345) >= 12345);
	void *z = malloc(0);
	b("malloc.zero.nonnull", z != NULL);
	free(z);
}

static void
malloc_align(void)
{
	static const size_t aligns[] = {
		1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 4096, 8192, 16384,
	};
	char name[64];
	for (size_t i = 0; i < sizeof(aligns) / sizeof(aligns[0]); i++) {
		size_t a = aligns[i];
		void *p = NULL;
		errno = 0;
		int err = posix_memalign(&p, a, 100);
		snprintf(name, sizeof(name), "align.err.%zu", a);
		s(name, err);
		snprintf(name, sizeof(name), "align.ok.%zu", a);
		b(name, err == 0 && p != NULL &&
		    ((uintptr_t)p % a) == 0 && malloc_size(p) >= 100);
		free(p);
	}
	void *p = (void *)0x1;
	int err = posix_memalign(&p, 3, 16);
	line("align.bad3", "err=%d", err);
	p = (void *)0x1;
	err = posix_memalign(&p, 0, 16);
	line("align.bad0", "err=%d", err);
	p = malloc_zone_memalign(malloc_default_zone(), 64, 100);
	b("align.zone64", p != NULL && ((uintptr_t)p % 64) == 0 &&
	    malloc_size(p) >= 100);
	free(p);
}

static void
malloc_edges(void)
{
	void *p = realloc(NULL, 40);
	b("realloc.null", p != NULL && malloc_size(p) >= 40);
	void *q = realloc(p, 100);
	b("realloc.grow", q != NULL && malloc_size(q) >= 100);
	void *r = realloc(q, 0);
	line("realloc.zero", "null=%d", r == NULL);
	if (r) {
		free(r);
	}
	void *c0 = calloc(0, 0);
	b("calloc.00.nonnull", c0 != NULL);
	free(c0);
	unsigned char *cz = calloc(64, 4);
	bool zero = cz != NULL;
	if (cz) {
		for (int i = 0; i < 256; i++) {
			if (cz[i]) {
				zero = false;
			}
		}
	}
	b("calloc.zeroed", zero);
	free(cz);
	errno = 0;
	void *big = malloc(SIZE_MAX);
	line("malloc.huge", "null=%d errno=%d", big == NULL, errno);
	void *zp = NULL;
	int zerr = posix_memalign(&zp, 64, 0);
	line("align.zero", "err=%d nonnull=%d aligned=%d", zerr,
	    zp != NULL, zp != NULL && ((uintptr_t)zp % 64) == 0);
	free(zp);
	void *rn = realloc(NULL, 0);
	b("realloc.null.zero", rn != NULL);
	free(rn);
	errno = 0;
	void *ov = calloc(SIZE_MAX / 2, 4);
	line("calloc.overflow", "null=%d errno=%d", ov == NULL, errno);
	free(ov);
}

static void
malloc_zones(void)
{
	malloc_zone_t *def = malloc_default_zone();
	b("zone.default.nonnull", def != NULL);
	const char *dn = malloc_get_zone_name(def);
	line("zone.default.name", "%s", dn ? dn : "(null)");

	static const size_t sz[] = { 1, 16, 100, 1000, 10000, 100000, 1000000 };
	char name[64];
	for (size_t i = 0; i < sizeof(sz) / sizeof(sz[0]); i++) {
		void *p = malloc(sz[i]);
		malloc_zone_t *z = malloc_zone_from_ptr(p);
		snprintf(name, sizeof(name), "zone.owner.%zu.isdefault", sz[i]);
		b(name, z == def);
		snprintf(name, sizeof(name), "zone.owner.%zu.nonnull", sz[i]);
		b(name, z != NULL);
		free(p);
	}
	void *np = malloc(8);
	b("zone.nullptr", malloc_zone_from_ptr(NULL) == NULL);
	b("zone.badptr", malloc_zone_from_ptr((void *)np + 1) == NULL);
	free(np);

	malloc_statistics_t st;
	memset(&st, 0, sizeof(st));
	malloc_zone_statistics(def, &st);
	u("zone.stats.sizeof", sizeof(malloc_statistics_t));
	b("zone.stats.blocks", st.blocks_in_use > 0);
	b("zone.stats.size", st.size_in_use > 0);
	b("zone.stats.alloc", st.size_allocated >= st.size_in_use);
	b("zone.check", malloc_zone_check(def) != 0);

	vm_address_t *zones = NULL;
	unsigned nzones = 0;
	kern_return_t zkr = malloc_get_all_zones(mach_task_self(), NULL, &zones,
	    &nzones);
	line("zone.all.kr", "%d", (int)zkr);
	b("zone.all.nonempty", zkr == 0 && nzones > 0 && zones != NULL);
	bool has_def = false, names_ok = true;
	for (unsigned i = 0; zkr == 0 && i < nzones; i++) {
		malloc_zone_t *z = (malloc_zone_t *)zones[i];
		if (z == def) {
			has_def = true;
		}
		const char *zn = malloc_get_zone_name(z);
		if (zn == NULL) {
			names_ok = false;
		}
	}
	b("zone.all.has_default", has_def);
	b("zone.all.names_ok", names_ok);

	malloc_zone_t *nz = malloc_create_zone(0, 0);
	b("zone.create", nz != NULL);
	if (nz) {
		const char *nn = malloc_get_zone_name(nz);
		line("zone.create.name", "%s", nn ? nn : "(null)");
		void *p = malloc_zone_malloc(nz, 32);
		b("zone.create.owner", malloc_zone_from_ptr(p) == nz);
		malloc_zone_free(nz, p);
		malloc_destroy_zone(nz);
	}
}

typedef struct { int x; } big_t;

static void
blocks(void)
{
	void (^global)(void) = ^{};
	void *gc = Block_copy(global);
	b("block.global.copy.same", gc == (void *)global);
	Block_release(gc);

	int captured = 42;
	void (^stack)(void) = ^{ (void)captured; };
	void *h1 = Block_copy(stack);
	void *h2 = Block_copy(h1);
	b("block.heap.differs", h1 != (void *)stack);
	b("block.heap.copy.same", h1 == h2);
	Block_release(h2);
	typedef bool (*try_retain_fn)(const void *);
	try_retain_fn tr = (try_retain_fn)dlsym(RTLD_DEFAULT, "_Block_tryRetain");
	line("block.tryretain.sym", "%d", tr != NULL);
	Block_release(h1);

	void *nulp = Block_copy(NULL);
	b("block.copy.null", nulp == NULL);
	Block_release(NULL);

	typedef size_t (*block_size_fn)(const void *);
	block_size_fn bsz = (block_size_fn)dlsym(RTLD_DEFAULT, "Block_size");
	line("block.size.sym", "%d", bsz != NULL);
	if (bsz) {
		u("block.size.int", bsz(stack));
		big_t bt = { 1 };
		void (^stack2)(void) = ^{ (void)bt; };
		u("block.size.struct", bsz(stack2));
	}

	if (tr) {
		int cap2 = 7;
		void (^sb)(void) = ^{ (void)cap2; };
		void *hb = Block_copy(sb);
		b("block.tryretain.heap", tr(hb));
		Block_release(hb);
	}
}

static void
locks(void)
{
	os_unfair_lock l = OS_UNFAIR_LOCK_INIT;
	b("lock.unfair.init", l._os_unfair_lock_opaque == 0);
	b("lock.unfair.try.free", os_unfair_lock_trylock(&l));
	b("lock.unfair.try.held", !os_unfair_lock_trylock(&l));
	os_unfair_lock_unlock(&l);
	b("lock.unfair.try.after", os_unfair_lock_trylock(&l));
	os_unfair_lock_unlock(&l);
	os_unfair_lock_lock(&l);
	os_unfair_lock_assert_owner(&l);
	os_unfair_lock_unlock(&l);
	os_unfair_lock_assert_not_owner(&l);
	b("lock.unfair.seq", true);

	typedef void (*lock_flags_fn)(os_unfair_lock_t, unsigned int);
	lock_flags_fn lf = (lock_flags_fn)dlsym(RTLD_DEFAULT,
	    "os_unfair_lock_lock_with_flags");
	if (!lf) {
		lf = (lock_flags_fn)dlsym(RTLD_DEFAULT,
		    "os_unfair_lock_lock_with_options");
	}
	line("lock.unfair.flags.sym", "%d", lf != NULL);
	if (lf) {
		os_unfair_lock l2 = OS_UNFAIR_LOCK_INIT;
		lf(&l2, 0);
		b("lock.unfair.flags.held", !os_unfair_lock_trylock(&l2));
		os_unfair_lock_unlock(&l2);
		b("lock.unfair.flags.done", true);
	}
}

static int once_calls;

static void
once_fn(void *ctxt)
{
	(void)ctxt;
	__atomic_add_fetch(&once_calls, 1, __ATOMIC_SEQ_CST);
}

static void *
once_thread(void *arg)
{
	_os_once((os_once_t *)arg, NULL, once_fn);
	return NULL;
}

static void
once(void)
{
	os_once_t o = 0;
	_os_once(&o, NULL, once_fn);
	_os_once(&o, NULL, once_fn);
	u("once.seq.calls", (unsigned)once_calls);

	once_calls = 0;
	os_once_t o2 = 0;
	pthread_t t[4];
	for (int i = 0; i < 4; i++) {
		pthread_create(&t[i], NULL, once_thread, &o2);
	}
	for (int i = 0; i < 4; i++) {
		pthread_join(t[i], NULL);
	}
	u("once.mt.calls", (unsigned)once_calls);
}

static void
workgroup_checks(os_workgroup_t wg, const char *tag)
{
	char name[64];
	bool fresh_cancel = !os_workgroup_testcancel(wg);
	snprintf(name, sizeof(name), "wg.%s.testcancel.fresh", tag);
	b(name, fresh_cancel);
	mach_port_t port = 0;
	kern_return_t kr = os_workgroup_copy_port(wg, &port);
	snprintf(name, sizeof(name), "wg.%s.copy_port", tag);
	line(name, "kr=%d port=%d", (int)kr, kr == 0 && port != 0);
	if (kr == 0 && port) {
		mach_port_deallocate(mach_task_self(), port);
	}
	struct c41_join_token tok;
	memset(&tok, 0, sizeof(tok));
	int jerr = os_workgroup_join(wg, &tok);
	snprintf(name, sizeof(name), "wg.%s.join", tag);
	line(name, "err=%d", jerr);
	if (jerr == 0) {
		os_workgroup_leave(wg, &tok);
	}
	os_workgroup_cancel(wg);
	snprintf(name, sizeof(name), "wg.%s.testcancel.cancelled", tag);
	b(name, os_workgroup_testcancel(wg));
}

static void
workgroups(void)
{
	os_workgroup_t wg = os_workgroup_create("c41", NULL);
	line("wg.create.null", "%d", wg == NULL);
	if (wg) {
		b("wg.create.testcancel.fresh", !os_workgroup_testcancel(wg));
		os_workgroup_cancel(wg);
		b("wg.create.testcancel.cancelled", os_workgroup_testcancel(wg));
	}
	os_workgroup_t pg = os_workgroup_parallel_create("c41p", NULL);
	line("wg.parallel.null", "%d", pg == NULL);
	if (pg) {
		int mpt = os_workgroup_max_parallel_threads(pg, NULL);
		b("wg.parallel.mpt.positive", mpt > 0);
		workgroup_checks(pg, "parallel");
	}
}

static char *
read_file(const char *path, size_t *len_out)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		return NULL;
	}
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *buf = malloc((size_t)n + 1);
	if (buf && n >= 0 && fread(buf, 1, (size_t)n, f) == (size_t)n) {
		buf[n] = 0;
		if (len_out) {
			*len_out = (size_t)n;
		}
	} else {
		free(buf);
		buf = NULL;
	}
	fclose(f);
	return buf;
}

static int
split_lines(char *buf, char **lines, int max)
{
	int n = 0;
	char *p = buf;
	while (p && *p && n < max) {
		char *nl = strchr(p, '\n');
		if (nl) {
			*nl = 0;
		}
		size_t l = strlen(p);
		if (l && p[l - 1] == '\r') {
			p[l - 1] = 0;
		}
		if (*p) {
			lines[n++] = p;
		}
		p = nl ? nl + 1 : NULL;
	}
	return n;
}

static int
check_output(void)
{
	int diffs = 0, variants = 0, matched = 0;
	char *gbuf = read_file(golden_path, NULL);
	if (!gbuf) {
		printf("C41-CHECK FAIL cannot read golden %s\n", golden_path);
		return 1;
	}
	char *vbuf = variants_path ? read_file(variants_path, NULL) : NULL;
	static char *gold[4096];
	static char *got[4096];
	static char *var[1024];
	int ng = split_lines(gbuf, gold, 4096);
	int no = split_lines(outbuf, got, 4096);
	int nv = vbuf ? split_lines(vbuf, var, 1024) : 0;
	for (int i = 0; i < ng; i++) {
		for (int j = 0; j < no; j++) {
			if (gold[i] && got[j] && strcmp(gold[i], got[j]) == 0) {
				gold[i] = got[j] = NULL;
				matched++;
				break;
			}
		}
	}
	for (int j = 0; j < no; j++) {
		if (!got[j]) {
			continue;
		}
		bool is_variant = false;
		for (int k = 0; k < nv; k++) {
			if (var[k][0] != '#' && strcmp(var[k], got[j]) == 0) {
				is_variant = true;
				break;
			}
		}
		if (is_variant) {
			char *eq = strchr(got[j], '=');
			int len = eq ? (int)(eq - got[j]) : (int)strlen(got[j]);
			for (int i = 0; i < ng; i++) {
				if (gold[i] && strncmp(gold[i], got[j], (size_t)len) == 0 &&
				    gold[i][len] == '=') {
					gold[i] = NULL;
					break;
				}
			}
			printf("C41-VARIANT %s\n", got[j]);
			variants++;
			continue;
		}
		printf("C41-DIFF extra=%s\n", got[j]);
		diffs++;
	}
	for (int i = 0; i < ng; i++) {
		if (gold[i]) {
			printf("C41-DIFF missing=%s\n", gold[i]);
			diffs++;
		}
	}
	if (diffs) {
		printf("C41-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n",
		    ng, matched, diffs, variants);
		return 1;
	}
	printf("C41-CHECK PASS n=%d matched=%d variants=%d\n", ng, matched,
	    variants);
	return 0;
}

int
main(int argc, char **argv)
{
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--check") == 0 && i + 1 < argc) {
			check_mode = 1;
			golden_path = argv[++i];
			if (i + 1 < argc && strncmp(argv[i + 1], "--", 2) != 0) {
				variants_path = argv[++i];
			}
		} else {
			fprintf(stderr, "usage: %s [--check golden [variants]]\n",
			    argv[0]);
			return 2;
		}
	}
	malloc_sizes();
	malloc_align();
	malloc_edges();
	malloc_zones();
	blocks();
	locks();
	once();
	workgroups();
	fputs(outbuf, stdout);
	return check_mode ? check_output() : 0;
}
