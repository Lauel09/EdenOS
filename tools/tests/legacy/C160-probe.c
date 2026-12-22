/*
 * C160 probe - errno across the allocator's first-use initialization.
 *
 * posix_memalign() reports failure through its return value and shall not
 * modify errno; the host leaves it untouched on success and on EINVAL.
 * Eden's first call ran _malloc_initialize (entropy, zone creation,
 * environment) inside the call and leaked its errno (ENOTTY).
 *
 * The host checks pin the contract on the running system allocator.  The
 * fresh checks dlopen a second copy of the dylib whose allocator has never
 * been used, so its very first call is the failing case.
 *
 * Checks are booleans and error numbers only (no addresses).
 *
 * Usage: C160-probe [FRESH_DYLIB]              print checks
 *        C160-probe --check GOLDEN [FRESH_DYLIB] compare with golden
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <dlfcn.h>
#include <errno.h>
#include <malloc/malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXCHK 32
static struct { char id[48]; char val[160]; } checks[MAXCHK];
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
host_checks(void)
{
	void *p = NULL;
	int r;

	errno = 0;
	r = posix_memalign(&p, 16, 64);
	chk("host.ok_ret", r == 0);
	chk("host.ok_errno0", errno == 0);
	free(p);

	p = NULL;
	errno = EDOM;
	r = posix_memalign(&p, 16, 128);
	chk("host.ok_errno_dom", errno == EDOM);
	free(p);

	p = NULL;
	errno = 0;
	r = posix_memalign(&p, 3, 64);
	chk("host.einval_ret", r == EINVAL);
	chk("host.einval_errno0", errno == 0);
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

	host_checks();

	chk("fresh.given", fresh_path != NULL);
	if (fresh_path) {
		void *fh = dlopen(fresh_path, RTLD_LAZY | RTLD_LOCAL);
		chk("fresh.loaded", fh != NULL);
		int (*pm)(void **, size_t, size_t) = fh ? (int (*)(void **, size_t, size_t))dlsym(fh, "posix_memalign") : NULL;
		void (*fr)(void *) = fh ? (void (*)(void *))dlsym(fh, "free") : NULL;
		chk("fresh.sym", pm != NULL && fr != NULL);
		if (pm && fr) {
			void *p = NULL;
			int r;

			errno = 0;
			r = pm(&p, 16, 64);
			chk("fresh.ok_ret", r == 0 && p != NULL);
			chk("fresh.first_errno0", errno == 0);
			fr(p);

			p = NULL;
			errno = EDOM;
			r = pm(&p, 16, 128);
			chk("fresh.ok_errno_dom", errno == EDOM);
			fr(p);

			p = NULL;
			errno = 0;
			r = pm(&p, 3, 64);
			chk("fresh.einval_ret", r == EINVAL);
			chk("fresh.einval_errno0", errno == 0);
		}
	}

	if (!golden_path) {
		for (int i = 0; i < nchecks; i++) printf("c160.%s=%s\n", checks[i].id, checks[i].val);
		printf("C160-DONE n=%d\n", nchecks);
		return 0;
	}

	FILE *g = fopen(golden_path, "r");
	if (!g) { printf("C160-FAIL no-golden %s\n", golden_path); return 1; }
	int ok = 0, bad = 0;
	for (int i = 0; i < nchecks; i++) {
		char line[256], want[160];
		int found = 0;
		rewind(g);
		snprintf(want, sizeof want, "c160.%s=%s", checks[i].id, checks[i].val);
		while (fgets(line, sizeof line, g)) {
			line[strcspn(line, "\n")] = 0;
			if (strcmp(line, want) == 0) { found = 1; break; }
		}
		if (found) ok++;
		else { bad++; printf("C160-MISMATCH %s got %s\n", checks[i].id, checks[i].val); }
	}
	fclose(g);
	if (bad) { printf("C160-FAIL %d/%d\n", ok, nchecks); return 1; }
	printf("C160-PASS %d/%d\n", ok, nchecks);
	return 0;
}
