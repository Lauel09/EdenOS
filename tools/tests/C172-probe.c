/*
 * C172 probe - malloc_zone_batch_malloc across the size classes.
 *
 * szone_batch_malloc() only served tiny requests, so batch allocation of
 * small, medium or large blocks returned zero while the host returns up to
 * the requested count for every size.  The API contract calls the result a
 * best attempt, so serving the rest one block at a time is valid, but a
 * client asking for eight 1 KB blocks getting none is a parity gap.
 *
 * Without an argument the checks run on the process allocator (the host
 * golden); with FRESH_DYLIB they run on a freshly dlopened copy of Eden's
 * dylib, so the same golden pins both sides without a boot.
 *
 * Checks are counts and booleans only (no addresses).
 *
 * Usage: C172-probe [FRESH_DYLIB]                  print checks
 *        C172-probe --check GOLDEN [FRESH_DYLIB]    compare with golden
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <dlfcn.h>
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
batch_checks(malloc_zone_t *zone,
    unsigned (*batch)(malloc_zone_t *, size_t, void **, unsigned),
    void (*batch_free)(malloc_zone_t *, void **, unsigned),
    size_t (*zone_size)(const void *))
{
	static const size_t sizes[] = { 0, 16, 100, 1024, 10000, 65536, 1000000 };
	char id[48];

	for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
		void *r[8] = {0};
		unsigned n = batch(zone, sizes[i], r, 8);
		int valid = 1;
		for (unsigned k = 0; k < n; k++) {
			valid &= r[k] != NULL && zone_size(r[k]) >= sizes[i];
		}
		snprintf(id, sizeof id, "batch.%zu.count", sizes[i]);
		chk(id, n);
		snprintf(id, sizeof id, "batch.%zu.valid", sizes[i]);
		chk(id, valid);
		batch_free(zone, r, n);
	}

	void *r[8] = {0};
	chk("batch.partial.count3", batch(zone, 1024, r, 3));
	batch_free(zone, r, 3);
	chk("batch.zero.count", batch(zone, 1024, r, 0));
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
		malloc_zone_t *(*defzone)(void) = fh ? (malloc_zone_t *(*)(void))dlsym(fh, "malloc_default_zone") : NULL;
		unsigned (*batch)(malloc_zone_t *, size_t, void **, unsigned) =
		    fh ? (unsigned (*)(malloc_zone_t *, size_t, void **, unsigned))dlsym(fh, "malloc_zone_batch_malloc") : NULL;
		void (*batch_free)(malloc_zone_t *, void **, unsigned) =
		    fh ? (void (*)(malloc_zone_t *, void **, unsigned))dlsym(fh, "malloc_zone_batch_free") : NULL;
		size_t (*zone_size)(const void *) = fh ? (size_t (*)(const void *))dlsym(fh, "malloc_size") : NULL;
		if (!defzone || !batch || !batch_free || !zone_size) {
			printf("C172-FAIL fresh-load %s\n", fh ? "missing symbol" : dlerror());
			return 1;
		}
		batch_checks(defzone(), batch, batch_free, zone_size);
	} else {
		batch_checks(malloc_default_zone(), malloc_zone_batch_malloc, malloc_zone_batch_free, malloc_size);
	}

	if (!golden_path) {
		for (int i = 0; i < nchecks; i++) printf("c172.%s=%s\n", checks[i].id, checks[i].val);
		printf("C172-DONE n=%d\n", nchecks);
		return 0;
	}

	FILE *g = fopen(golden_path, "r");
	if (!g) { printf("C172-FAIL no-golden %s\n", golden_path); return 1; }
	int ok = 0, bad = 0;
	for (int i = 0; i < nchecks; i++) {
		char line[256], want[160];
		int found = 0;
		rewind(g);
		snprintf(want, sizeof want, "c172.%s=%s", checks[i].id, checks[i].val);
		while (fgets(line, sizeof line, g)) {
			line[strcspn(line, "\n")] = 0;
			if (strcmp(line, want) == 0) { found = 1; break; }
		}
		if (found) ok++;
		else { bad++; printf("C172-MISMATCH %s got %s\n", checks[i].id, checks[i].val); }
	}
	fclose(g);
	if (bad) { printf("C172-FAIL %d/%d\n", ok, nchecks); return 1; }
	printf("C172-PASS %d/%d\n", ok, nchecks);
	return 0;
}
