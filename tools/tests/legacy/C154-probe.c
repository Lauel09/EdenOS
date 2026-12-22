/*
 * C154 probe - malloc_get_all_zones before the first allocation.
 *
 * malloc_get_all_zones() read malloc_zones/malloc_num_zones without
 * initializing the allocator, so a caller that had not allocated yet got
 * zero zones (the host returns the registered zones).  The primary checks
 * pin the public contract (success, a non-empty list, and the create /
 * unregister / destroy deltas); the fresh checks dlopen a second copy of
 * the dylib and ask that uninitialized instance, which is the failing case.
 *
 * Checks are booleans, small deltas and counts only (no addresses).
 *
 * Usage: C154-probe [FRESH_DYLIB]              print checks
 *        C154-probe --check GOLDEN [FRESH_DYLIB] compare with golden
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <dlfcn.h>
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <stdint.h>
#include <stdio.h>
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

static kern_return_t
reader_self(task_t task, vm_address_t addr, vm_size_t size, void **local)
{
	(void)task; (void)size;
	*local = (void *)addr;
	return KERN_SUCCESS;
}

static unsigned
zone_count(void)
{
	vm_address_t *addrs = NULL;
	unsigned count = 0;
	if (malloc_get_all_zones(mach_task_self(), reader_self, &addrs, &count) != KERN_SUCCESS) {
		return 0;
	}
	return count;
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

	vm_address_t *addrs = NULL;
	unsigned count = 0;
	kern_return_t kr = malloc_get_all_zones(mach_task_self(), reader_self, &addrs, &count);
	chk("allzones.rc", kr == KERN_SUCCESS);
	chk("allzones.count_pos", count > 0);
	int nonnull = 1;
	for (unsigned i = 0; i < count; i++) nonnull &= addrs && addrs[i] != 0;
	chk("allzones.all_nonnull", nonnull);

	malloc_zone_t *z = malloc_create_zone(0, 0);
	chk("allzones.create_delta", (long long)zone_count() - (long long)count);
	malloc_zone_unregister(z);
	chk("allzones.unregister_delta", (long long)zone_count() - (long long)count);
	malloc_destroy_zone(z);
	chk("allzones.destroy_delta", (long long)zone_count() - (long long)count);

	chk("fresh.given", fresh_path != NULL);
	if (fresh_path) {
		void *fh = dlopen(fresh_path, RTLD_LAZY | RTLD_LOCAL);
		chk("fresh.loaded", fh != NULL);
		if (fh) {
			kern_return_t (*gz)(task_t, memory_reader_t, vm_address_t **, unsigned *) =
			    (kern_return_t (*)(task_t, memory_reader_t, vm_address_t **, unsigned *))
			    dlsym(fh, "malloc_get_all_zones");
			int32_t *nz = (int32_t *)dlsym(fh, "malloc_num_zones");
			vm_address_t *fa = NULL;
			unsigned fc = 0;
			kern_return_t fk = gz ? gz(mach_task_self(), reader_self, &fa, &fc) : (kern_return_t)-1;
			chk("fresh.rc", gz && fk == KERN_SUCCESS);
			chk("fresh.count_pos", fc > 0);
			chk("fresh.count_eq_num", nz && fc == (unsigned)*nz);
			chk("fresh.addr_nonnull", fa && fc > 0 && fa[0] != 0);
		}
	}

	if (!golden_path) {
		for (int i = 0; i < nchecks; i++) printf("c154.%s=%s\n", checks[i].id, checks[i].val);
		printf("C154-DONE n=%d\n", nchecks);
		return 0;
	}

	FILE *g = fopen(golden_path, "r");
	if (!g) { printf("C154-FAIL no-golden %s\n", golden_path); return 1; }
	int ok = 0, bad = 0;
	for (int i = 0; i < nchecks; i++) {
		char line[256], want[160];
		int found = 0;
		rewind(g);
		snprintf(want, sizeof want, "c154.%s=%s", checks[i].id, checks[i].val);
		while (fgets(line, sizeof line, g)) {
			line[strcspn(line, "\n")] = 0;
			if (strcmp(line, want) == 0) { found = 1; break; }
		}
		if (found) ok++;
		else { bad++; printf("C154-MISMATCH %s got %s\n", checks[i].id, checks[i].val); }
	}
	fclose(g);
	if (bad) { printf("C154-FAIL %d/%d\n", ok, nchecks); return 1; }
	printf("C154-PASS %d/%d\n", ok, nchecks);
	return 0;
}
