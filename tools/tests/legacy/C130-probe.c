/*
 * C130 probe - libsystem_malloc breadth: zone queries, realloc/dealloc edges,
 * aligned_alloc/posix_memalign, zone lifecycle, fork, malloc env vars.
 *
 * Same source runs on the macOS host and in the EdenOS guest.  Without
 * --check it prints "c130.<id>=<value>" lines; with --check <golden> it
 * compares each value against the host golden and prints
 * "C130-CHECK PASS n=N matched=N variants=0 diffs=0" or C130-DIFF lines.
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
#include <mach/mach.h>
#include <malloc/malloc.h>

#define MAXCHK 128
static struct { char id[48]; char val[160]; } checks[MAXCHK];
static int nchecks;
static const char *prog_path = "C130-probe";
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

static kern_return_t same_task_reader(task_t task, vm_address_t addr, vm_size_t size, void **local)
{
	*local = (void *)addr;
	return 0;
}

static const char *zn(malloc_zone_t *z)
{
	return z ? (z->zone_name ? z->zone_name : "unnamed") : "NULL";
}

static size_t pagesize(void)
{
	long ps = sysconf(_SC_PAGESIZE);
	return ps > 0 ? (size_t)ps : 4096;
}

static void *thread_fn(void *arg)
{
	long id = (long)arg;
	for (int i = 0; i < 20000; i++) {
		size_t sz = (size_t)((i * 37 + id * 11) % 5000) + 1;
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

static int child_env_value(const char *var, const char *extra, char *out, size_t outsz)
{
	int fds[2];
	if (pipe(fds)) return -1;
	fflush(NULL);
	pid_t pid = fork();
	if (pid == 0) {
		close(fds[0]);
		dup2(fds[1], 1);
		close(fds[1]);
		if (var) setenv(var, "1", 1);
		if (extra) setenv(extra, "1", 1);
		setenv("C130_CHILD", var ? var : "none", 1);
		execvp(prog_path, (char *[]){ (char *)prog_path, "--child", NULL });
		_exit(127);
	}
	close(fds[1]);
	char buf[256]; ssize_t n = read(fds[0], buf, sizeof buf - 1);
	close(fds[0]);
	int st = 0; waitpid(pid, &st, 0);
	if (n <= 0) return -1;
	buf[n] = 0;
	buf[strcspn(buf, "\n")] = 0;
	snprintf(out, outsz, "%s", buf);
	int v = -1;
	sscanf(buf, "%d", &v);
	return v;
}

static void child_main(void)
{
	const char *which = getenv("C130_CHILD");
	unsigned char *p = malloc(64);
	if (!which) _exit(1);
	if (strcmp(which, "MallocScribble") == 0 || strcmp(which, "MallocPreScribble") == 0) {
		printf("%d\n", p[0]);
	} else if (strcmp(which, "MallocNanoZone") == 0) {
		malloc_zone_t *z = malloc_zone_from_ptr(p);
		printf("%d %s\n", (int)malloc_size(p), zn(z));
	} else {
		printf("0\n");
	}
	fflush(stdout);
	_exit(0);
}

struct blk { void *p; size_t sz; unsigned char byte; };
#define NBLK 100

static int check_contents(struct blk *b, int n)
{
	for (int i = 0; i < n; i++) {
		unsigned char *c = b[i].p;
		for (size_t j = 0; j < b[i].sz; j++)
			if (c[j] != b[i].byte) return 0;
	}
	return 1;
}

int main(int argc, char **argv)
{
	prog_path = argv[0];
	if (argc > 1 && strcmp(argv[1], "--child") == 0) child_main();
	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden_path = argv[2];

	malloc_zone_t *dz = malloc_default_zone();

	/* A: zone queries */
	chk("a.default.name", "%s", zn(dz));
	chk("a.default.version", "%u", dz->version);
	static const size_t fixed[] = {0, 1, 16, 17, 100, 128};
	for (unsigned i = 0; i < sizeof(fixed)/sizeof(fixed[0]); i++) {
		void *p = malloc(fixed[i]);
		char id[48]; snprintf(id, sizeof id, "a.size.%zu", fixed[i]);
		chk(id, "%zu", malloc_size(p));
		snprintf(id, sizeof id, "a.good.%zu", fixed[i]);
		chk(id, "%zu", malloc_good_size(fixed[i]));
		free(p);
	}
	static const size_t range[] = {129, 200, 255, 256, 257, 1000, 4096, 10000, 100000, 1048576};
	int range_ok = 1;
	for (unsigned i = 0; i < sizeof(range)/sizeof(range[0]); i++) {
		void *p = malloc(range[i]);
		size_t s = malloc_size(p), g = malloc_good_size(range[i]);
		if (!p || s < range[i] || s != g || (s % 16) != 0) range_ok = 0;
		free(p);
	}
	chk("a.size.range", "%d", range_ok);
	int mono = 1, geq = 1, quantum = 1;
	size_t prev = 0;
	for (size_t s = 0; s < 100000; s = s * 2 + 1) {
		size_t g = malloc_good_size(s);
		if (g < s) geq = 0;
		if (g < prev) mono = 0;
		if (g % 16) quantum = 0;
		prev = g;
	}
	chk("a.good.props", "%d,%d,%d", geq, mono, quantum);
	chk("a.size.null", "%zu", malloc_size(NULL));
	chk("a.fromptr.null", "%s", zn(malloc_zone_from_ptr(NULL)));
	int stackvar = 0; static int globalvar = 0;
	chk("a.fromptr.stack", "%s", zn(malloc_zone_from_ptr(&stackvar)));
	chk("a.fromptr.global", "%s", zn(malloc_zone_from_ptr(&globalvar)));
	chk("a.fromptr.literal", "%s", zn(malloc_zone_from_ptr("hello")));
	void *dp = malloc(100);
	chk("a.fromptr.default", "%d", malloc_zone_from_ptr(dp) == dz);
	free(dp);
	malloc_statistics_t s0, s1;
	malloc_zone_statistics(dz, &s0);
	void *keep[64];
	for (int i = 0; i < 64; i++) keep[i] = malloc(1000);
	malloc_zone_statistics(dz, &s1);
	chk("a.stats", "%d,%d,%d", s1.blocks_in_use > 0, s1.size_in_use > 0, s1.size_allocated >= s1.size_in_use);
	chk("a.stats.grow", "%d,%d", s1.size_in_use > s0.size_in_use, s1.blocks_in_use >= s0.blocks_in_use + 64);
	for (int i = 0; i < 64; i++) free(keep[i]);
	chk("a.check", "%d,%d", malloc_zone_check(dz), malloc_zone_check(NULL));
	chk("a.mstats", "%d", mstats().bytes_used > 0);

	/* B: realloc/dealloc edges */
	void *rn = realloc(NULL, 30);
	chk("b.realloc.null", "%zu", malloc_size(rn));
	void *rz1 = realloc(rn, 0), *rz2 = realloc(malloc(0), 0);
	chk("b.realloc.zero", "%d,%d,%d", rz1 && rz2, rz1 != rz2, malloc_size(rz1) >= 1);
	free(rz1); free(rz2);
	char *cg = malloc(40);
	memset(cg, 0x5a, 40);
	char *big = realloc(cg, 400);
	int ok = 1;
	for (int i = 0; i < 40; i++) if (big[i] != 0x5a) ok = 0;
	chk("b.realloc.grow", "%d,%d", ok, malloc_size(big) >= 400 && malloc_size(big) == malloc_good_size(400));
	free(big);
	char *big2 = malloc(1000);
	memset(big2, 0x37, 1000);
	char *bigger = realloc(big2, 300000);
	ok = 1;
	for (int i = 0; i < 1000; i++) if (bigger[i] != 0x37) ok = 0;
	chk("b.realloc.big", "%d,%d,%d", ok, malloc_size(bigger) >= 300000, (malloc_size(bigger) % pagesize()) == 0);
	free(bigger);
	char *sh = malloc(1000);
	memset(sh, 0x21, 1000);
	char *shr = realloc(sh, 100);
	ok = 1;
	for (int i = 0; i < 100; i++) if (shr[i] != 0x21) ok = 0;
	chk("b.realloc.shrink", "%d,%d", ok, malloc_size(shr) >= 100);
	free(shr);
	unsigned char *cz = calloc(64, 4);
	ok = 1;
	for (int i = 0; i < 256; i++) if (cz[i]) ok = 0;
	chk("b.calloc.zero", "%d", ok);
	free(cz);
	void *c00 = calloc(0, 0);
	chk("b.calloc.00", "%d", c00 != NULL);
	free(c00);
	errno = 0;
	volatile size_t halfmax = SIZE_MAX / 2;
	void *volatile hov = calloc(halfmax, 3);
	void *ov = hov;
	chk("b.calloc.overflow", "%s,%d", ov ? "ptr" : "null", errno);
	errno = 0;
	volatile size_t vmax = (size_t)-1;
	void *volatile hhm = malloc(vmax);
	void *hm = hhm;
	chk("b.malloc.max", "%s,%d", hm ? "ptr" : "null", errno);
	void *m0a = malloc(0), *m0b = malloc(0);
	chk("b.malloc0", "%d", m0a && m0b && m0a != m0b);
	free(m0a); free(m0b);
	free(NULL);
	chk("b.free.null", "ok");

	/* C: aligned_alloc / posix_memalign */
	static const size_t val_aligns[] = {8, 16, 32, 64, 4096};
	int pm_ok = 1;
	char pmvals[64] = "";
	for (unsigned i = 0; i < sizeof(val_aligns)/sizeof(val_aligns[0]); i++) {
		void *p = NULL;
		int rc = posix_memalign(&p, val_aligns[i], 100);
		if (rc != 0 || !p || ((uintptr_t)p % val_aligns[i]) != 0) pm_ok = 0;
		char tmp[16]; snprintf(tmp, sizeof tmp, "%d,", rc);
		strlcat(pmvals, tmp, sizeof pmvals);
		free(p);
	}
	chk("c.pm.valid", "%d,%s", pm_ok, pmvals);
	static const size_t inv_aligns[] = {0, 1, 3, 7, 24};
	int pm_inv_ok = 1;
	for (unsigned i = 0; i < sizeof(inv_aligns)/sizeof(inv_aligns[0]); i++) {
		void *p = (void *)0xdeadbeef;
		int rc = posix_memalign(&p, inv_aligns[i], 100);
		if (rc != EINVAL || p != (void *)0xdeadbeef) pm_inv_ok = 0;
	}
	chk("c.pm.invalid", "%d", pm_inv_ok);
	void *aa = aligned_alloc(64, 128);
	chk("c.aa.valid", "%d,%d,%d", aa != NULL, aa ? (int)((uintptr_t)aa % 64) : -1, aa ? malloc_size(aa) >= 128 : 0);
	free(aa);
	errno = 0; void *aa_bad = aligned_alloc(64, 100);
	chk("c.aa.size", "%s,%d", aa_bad ? "ptr" : "null", errno);
	errno = 0; void *aa_a3 = aligned_alloc(3, 100);
	chk("c.aa.align3", "%s,%d", aa_a3 ? "ptr" : "null", errno);
	errno = 0; void *aa_a8 = aligned_alloc(8, 100);
	chk("c.aa.align8", "%s,%d", aa_a8 ? "ptr" : "null", errno);
	void *aa0 = aligned_alloc(64, 0);
	chk("c.aa.zero", "%d,%d", aa0 != NULL, aa0 ? (int)((uintptr_t)aa0 % 64) : -1);
	free(aa0);
	chk("c.zm.invalid", "%s", malloc_zone_memalign(dz, 3, 100) ? "ptr" : "null");
	void *zm = malloc_zone_memalign(dz, 64, 100);
	chk("c.zm.64", "%d", zm ? (int)((uintptr_t)zm % 64) : -1);
	free(zm);

	/* D: zone lifecycle */
	malloc_zone_t *nz = malloc_create_zone(0, 0);
	malloc_set_zone_name(nz, "CustomA");
	chk("d.name", "%s", malloc_get_zone_name(nz));
	malloc_set_zone_name(nz, NULL);
	chk("d.name.unset", "%d", malloc_get_zone_name(nz) == NULL);
	malloc_set_zone_name(nz, "LifecycleZ");
	void *za = malloc_zone_malloc(nz, 10);
	int map_ok = malloc_zone_from_ptr(za) == nz;
	size_t za_size = malloc_size(za);
	malloc_zone_free(nz, za);
	malloc_zone_unregister(nz);
	int gone = malloc_zone_from_ptr(nz) == NULL;
	malloc_destroy_zone(nz);
	chk("d.mapping", "%d,%d,%d", map_ok, za_size >= 10, gone);
	chk("d.lifecycle", "ok");
	malloc_zone_t *pz = malloc_create_zone(0, 0);
	malloc_destroy_zone(pz);
	chk("d.plain", "ok");
	vm_address_t *addrs = NULL; unsigned count = 0;
	kern_return_t kr = malloc_get_all_zones(mach_task_self(), same_task_reader, &addrs, &count);
	chk("d.allzones", "%d,%d", kr == 0, count > 0);
	void *batch[8];
	unsigned got = malloc_zone_batch_malloc(dz, 32, batch, 8);
	int distinct = 1;
	for (unsigned i = 0; i < got; i++) {
		if (!batch[i]) distinct = 0;
		for (unsigned j = 0; j < i; j++) if (batch[i] == batch[j]) distinct = 0;
	}
	chk("d.batch", "%d,%d", got >= 1, distinct);
	if (got) malloc_zone_batch_free(dz, batch, got);
	malloc_zone_t *pur = malloc_default_purgeable_zone();
	chk("d.purgeable.name", "%s", zn(pur));
	void *pp = malloc_zone_malloc(pur, 100);
	malloc_make_purgeable(pp);
	chk("d.purgeable.nonpurgeable", "%d", malloc_make_nonpurgeable(pp));
	free(pp);
	chk("d.pressure", "%d", malloc_zone_pressure_relief(dz, 0) != (size_t)-1);
	malloc_zone_log(dz, (void *)-1);
	malloc_zone_log(dz, NULL);
	chk("d.log", "ok");

	/* E: fork with live allocations */
	struct blk b[NBLK];
	for (int i = 0; i < NBLK; i++) {
		b[i].sz = (size_t)(i * 13 + 1);
		b[i].byte = (unsigned char)(i + 1);
		b[i].p = malloc(b[i].sz);
		memset(b[i].p, b[i].byte, b[i].sz);
	}
	fflush(NULL);
	pid_t pid = fork();
	if (pid == 0) {
		void *x = malloc(700);
		int ok2 = check_contents(b, NBLK) && x && malloc_size(x) >= 700;
		free(x);
		_exit(ok2 ? 0 : 1);
	}
	int st = 0;
	waitpid(pid, &st, 0);
	chk("e.fork.child", "%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	chk("e.fork.parent", "%d", check_contents(b, NBLK));
	for (int i = 0; i < NBLK; i++) free(b[i].p);

	/* threads */
	pthread_t th[4];
	for (long t = 0; t < 4; t++) pthread_create(&th[t], NULL, thread_fn, (void *)t);
	int th_ok = 1;
	for (int t = 0; t < 4; t++) { void *rv; pthread_join(th[t], &rv); if (!rv) th_ok = 0; }
	chk("e.threads", "%d", th_ok);

	/* F: malloc env vars, observed in a re-exec'd child */
	char envbuf[64];
	child_env_value("MallocScribble", NULL, envbuf, sizeof envbuf);
	chk("f.env.scribble", "%s", envbuf);
	child_env_value("MallocPreScribble", NULL, envbuf, sizeof envbuf);
	chk("f.env.prescribble", "%s", envbuf);
	child_env_value("MallocNanoZone", NULL, envbuf, sizeof envbuf);
	chk("f.env.nanozone", "%s", envbuf);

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
					snprintf(want_id, sizeof want_id, "c130.%s", checks[i].id);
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
				printf("C130-DIFF c130.%s host=%s guest=%s\n", checks[i].id,
				       found ? want : "(missing)", checks[i].val);
			}
		}
		if (g) fclose(g);
		if (diffs == 0)
			printf("C130-CHECK PASS n=%d matched=%d variants=0 diffs=0\n", nchecks, matched);
		else
			printf("C130-CHECK FAIL n=%d matched=%d diffs=%d\n", nchecks, matched, diffs);
		return diffs == 0 ? 0 : 1;
	}
	for (int i = 0; i < nchecks; i++) printf("c130.%s=%s\n", checks[i].id, checks[i].val);
	printf("C130-DONE n=%d\n", nchecks);
	return 0;
}
