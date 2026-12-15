/*
 * C134 probe - valloc whole-page contract (host-pinned), plus the
 * malloc survey checks that do not depend on the size-class table.
 *
 * Same source runs on the macOS host and in the EdenOS guest.  Without
 * --check it prints "c134.<id>=<value>" lines; with --check <golden> it
 * compares each value against the host golden and prints
 * "C134-CHECK PASS n=N matched=N variants=0 diffs=0" or C134-DIFF lines.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <errno.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/wait.h>
#include <malloc/malloc.h>

#define MAXCHK 128
static struct { char id[48]; char val[160]; } checks[MAXCHK];
static int nchecks;
static const char *golden_path;

static void chk(const char *id, const char *fmt, ...)
{
	va_list ap;
	if (nchecks >= MAXCHK) return;
	snprintf(checks[nchecks].id, sizeof checks[nchecks].id, "%s", id);
	va_start(ap, fmt);
	vsnprintf(checks[nchecks].val, sizeof checks[nchecks].val, fmt, ap);
	va_end(ap);
	nchecks++;
}

static size_t pagesize(void)
{
	long ps = sysconf(_SC_PAGESIZE);
	return ps > 0 ? (size_t)ps : 4096;
}

static size_t roundup(size_t x, size_t a)
{
	return (x + a - 1) & ~(a - 1);
}

/* Fill a block with a size-dependent pattern and verify it. */
static int data_ok(void *p, size_t n, unsigned seed)
{
	unsigned char *b = p;
	for (size_t i = 0; i < n; i++) b[i] = (unsigned char)(seed + i * 7);
	for (size_t i = 0; i < n; i++) if (b[i] != (unsigned char)(seed + i * 7)) return 0;
	return 1;
}

static void *thread_fn(void *arg)
{
	long id = (long)arg;
	for (int i = 0; i < 2000; i++) {
		size_t sz = (size_t)((i * 37 + id * 11) % 3000) + 1;
		unsigned char *p = malloc(sz);
		if (!p || malloc_size(p) < sz) return (void *)0;
		memset(p, (int)(id + 1), sz);
		unsigned char *q = realloc(p, sz + 100);
		if (!q || malloc_size(q) < sz + 100) return (void *)0;
		for (size_t j = 0; j < sz; j++) if (q[j] != (unsigned char)(id + 1)) return (void *)0;
		free(q);
	}
	return (void *)1;
}

int main(int argc, char **argv)
{
	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden_path = argv[2];

	size_t ps = pagesize();
	malloc_zone_t *dz = malloc_default_zone();

	/* A: valloc returns whole pages, page aligned, fully writable */
	static const size_t vs[] = {0, 1, 15, 16, 17, 100, 511, 1000, 4096, 16383,
		16384, 16385, 65536, 100000, 1048576, 8388609};
	for (unsigned i = 0; i < sizeof vs / sizeof vs[0]; i++) {
		char id[48];
		void *p = valloc(vs[i]);
		size_t want = roundup(vs[i] ? vs[i] : 1, ps);
		int ok = p && malloc_size(p) == want && ((uintptr_t)p % ps) == 0;
		if (ok && vs[i]) ok = data_ok(p, vs[i], i);
		snprintf(id, sizeof id, "v.%zu", vs[i]);
		chk(id, "%d,%d,%d", p != NULL, p ? malloc_size(p) == want : 0,
		    p ? (int)((uintptr_t)p % ps) == 0 : 0);
		free(p);
	}

	/* B: valloc with zones, realloc and concurrency */
	void *vz = valloc(100);
	chk("v.zone", "%d", malloc_zone_from_ptr(vz) == dz);
	free(vz);
	void *vd = malloc_zone_valloc(dz, 100);
	chk("v.zone_valloc", "%d,%d,%d", vd != NULL, vd ? malloc_size(vd) == ps : 0,
	    vd ? (int)((uintptr_t)vd % ps) == 0 : 0);
	free(vd);
	malloc_zone_t *nz = malloc_create_zone(0, 0);
	void *vn = malloc_zone_valloc(nz, 100);
	chk("v.custom", "%d,%d,%d", vn != NULL, vn ? malloc_size(vn) == ps : 0,
	    vn ? (int)((uintptr_t)vn % ps) == 0 : 0);
	free(vn);
	malloc_destroy_zone(nz);
	void *v1 = valloc(ps);
	int dok = data_ok(v1, ps, 3);
	void *v2 = realloc(v1, 100);
	chk("v.realloc.small", "%d,%d,%d", v2 != NULL, dok, v2 ? malloc_size(v2) >= 100 : 0);
	void *v3 = realloc(v2, 200000);
	int dok2 = v3 && data_ok(v3, 100, 3);
	chk("v.realloc.big", "%d,%d,%d", v3 != NULL, dok2,
	    v3 ? (malloc_size(v3) % ps) == 0 : 0);
	free(v3);
	void *many[8];
	int distinct = 1, aligned = 1, contents = 1;
	for (int i = 0; i < 8; i++) {
		many[i] = valloc((size_t)(i + 1) * 777);
		if (many[i]) aligned = aligned && ((uintptr_t)many[i] % ps) == 0;
		if (many[i]) contents = contents && data_ok(many[i], (size_t)(i + 1) * 777, i);
		for (int j = 0; j < i; j++) if (many[i] == many[j]) distinct = 0;
	}
	chk("v.many", "%d,%d,%d", distinct, aligned, contents);
	for (int i = 0; i < 8; i++) free(many[i]);
	void *v0 = valloc(0);
	chk("v.zero", "%d,%d", v0 != NULL, v0 ? malloc_size(v0) == ps : 0);
	free(v0);
	chk("v.check", "%d", malloc_zone_check(dz) && malloc_zone_check(NULL));

	/* C: survey parity checks independent of the size-class table */
	unsigned char *op = malloc_zone_malloc_with_options(dz, 0, 64, 1);
	int oz = 1;
	for (int i = 0; i < 64; i++) if (op[i]) oz = 0;
	chk("opts.clear", "%d,%d", oz, op ? malloc_size(op) >= 64 : 0);
	free(op);
	static const size_t biga[] = {65536, 1048576};
	for (unsigned i = 0; i < sizeof biga / sizeof biga[0]; i++) {
		void *p = malloc_zone_memalign(dz, biga[i], 10);
		char id[32];
		snprintf(id, sizeof id, "zm.big.%zu", biga[i]);
		chk(id, "%d,%d,%d", p != NULL, p ? malloc_size(p) >= 10 : 0,
		    p ? (int)((uintptr_t)p % biga[i]) == 0 : 0);
		free(p);
	}
	malloc_zone_t *cz = malloc_create_zone(0, 0);
	void *cp = malloc_zone_malloc(cz, 500);
	memset(cp, 0x22, 500);
	void *cr = malloc_zone_realloc(cz, cp, 1000);
	chk("zone.realloc", "%d,%d,%d", cr != NULL, cr ? malloc_zone_from_ptr(cr) == cz : 0,
	    cr ? malloc_size(cr) >= 1000 : 0);
	free(cr);
	malloc_destroy_zone(cz);
	void *pi = (void *)0xdeadbeef;
	int prc = posix_memalign(&pi, 3, 100);
	chk("pm.invalid", "%d,%d", prc == EINVAL, pi == (void *)0xdeadbeef);
	void *aa = aligned_alloc(64, 128);
	chk("aa.valid", "%d,%d", aa != NULL, aa ? (int)((uintptr_t)aa % 64) == 0 : 0);
	free(aa);
	volatile size_t halfmax = SIZE_MAX / 2;
	void *volatile hov = calloc(halfmax, 3);
	chk("calloc.overflow", "%s", hov ? "ptr" : "null");
	malloc_zone_t *pur = malloc_default_purgeable_zone();
	unsigned char *pp = malloc_zone_malloc(pur, ps);
	memset(pp, 0x5c, ps);
	malloc_make_purgeable(pp);
	int np = malloc_make_nonpurgeable(pp);
	int pc = 1;
	for (size_t i = 0; i < ps; i++) if (pp[i] != 0x5c) pc = 0;
	chk("pur.cycle", "%d,%d", np == 0, pc);
	free(pp);

	pthread_t th[4];
	for (long t = 0; t < 4; t++) pthread_create(&th[t], NULL, thread_fn, (void *)t);
	int th_ok = 1;
	for (int t = 0; t < 4; t++) { void *rv; pthread_join(th[t], &rv); if (!rv) th_ok = 0; }
	chk("threads", "%d", th_ok);

	void *live[50];
	for (int i = 0; i < 50; i++) {
		live[i] = malloc((size_t)i * 9 + 1);
		memset(live[i], i + 1, (size_t)i * 9 + 1);
	}
	fflush(NULL);
	pid_t pid = fork();
	if (pid == 0) {
		int ok = malloc_size(live[49]) >= 49 * 9 + 1;
		void *x = valloc(300);
		ok = ok && x && malloc_size(x) >= 300;
		free(x);
		_exit(ok ? 0 : 1);
	}
	int st = 0;
	waitpid(pid, &st, 0);
	chk("fork.child", "%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	for (int i = 0; i < 50; i++) free(live[i]);
	chk("mstats", "%d", mstats().chunks_used > 0);
	chk("zone.check", "%d", malloc_zone_check(dz));

	/* Report */
	int matched = 0, diffs = 0;
	FILE *g = golden_path ? fopen(golden_path, "r") : NULL;
	char gline[256];
	if (golden_path) {
		for (int i = 0; i < nchecks; i++) {
			char want[256] = "";
			int found = 0;
			if (g) {
				rewind(g);
				while (fgets(gline, sizeof gline, g)) {
					char *eq = strchr(gline, '=');
					if (!eq) continue;
					*eq = 0;
					char want_id[64];
					snprintf(want_id, sizeof want_id, "c134.%s", checks[i].id);
					if (strcmp(gline, want_id) == 0) {
						char *nl = strchr(eq + 1, '\n');
						if (nl) *nl = 0;
						snprintf(want, sizeof want, "%s", eq + 1);
						found = 1;
						break;
					}
				}
			}
			if (found && strcmp(want, checks[i].val) == 0) {
				matched++;
			} else {
				diffs++;
				printf("C134-DIFF c134.%s host=%s guest=%s\n", checks[i].id,
				       found ? want : "(missing)", checks[i].val);
			}
		}
		if (g) fclose(g);
		if (diffs == 0)
			printf("C134-CHECK PASS n=%d matched=%d variants=0 diffs=0\n", nchecks, matched);
		else
			printf("C134-CHECK FAIL n=%d matched=%d diffs=%d\n", nchecks, matched, diffs);
		return diffs == 0 ? 0 : 1;
	}
	for (int i = 0; i < nchecks; i++) printf("c134.%s=%s\n", checks[i].id, checks[i].val);
	printf("C134-DONE n=%d\n", nchecks);
	return 0;
}
