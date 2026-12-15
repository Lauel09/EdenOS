/*
 * C147 probe - huge alignment in malloc_zone_memalign/posix_memalign.
 *
 * szone_memalign() passed __builtin_ctz((unsigned)alignment) to large_malloc(),
 * truncating 64-bit alignments to 32 bits: for alignment >= 2^33 the request was
 * aligned to 4 GiB only and a misaligned pointer was returned (host returns a
 * pointer aligned to the requested power of two, or NULL).
 *
 * Checks are booleans and small enums only (no addresses, no class sizes):
 *   ok    = pointer is NULL or aligned to the requested alignment
 *   sz    = pointer is NULL or malloc_size() >= requested size
 *   rc    = posix_memalign() return value (0 or errno)
 * rc is compared only where the host answer is machine-independent
 * (alignment <= 2^32, and 2^63 which no 64-bit user address space can satisfy).
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <errno.h>
#include <malloc/malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAXCHK 128
static struct { char id[48]; char val[160]; } checks[MAXCHK];
static int nchecks;

static void
chk(const char *id, int v)
{
	if (nchecks >= MAXCHK) return;
	snprintf(checks[nchecks].id, sizeof checks[nchecks].id, "%s", id);
	snprintf(checks[nchecks].val, sizeof checks[nchecks].val, "%d", v);
	nchecks++;
}

static void
align_case(size_t alignment, size_t size, int want_rc)
{
	malloc_zone_t *zone = malloc_default_zone();
	char id[48];
	if (getenv("C147_TRACE")) fprintf(stderr, "case %zu %zu\n", alignment, size);
	void *p = malloc_zone_memalign(zone, alignment, size);
	int aligned = p == NULL || ((uintptr_t)p % alignment) == 0;
	int sized = p == NULL || malloc_size(p) >= size;
	snprintf(id, sizeof id, "mz.%zu.%zu.ok", alignment, size);
	chk(id, aligned);
	snprintf(id, sizeof id, "mz.%zu.%zu.sz", alignment, size);
	chk(id, sized);
	free(p);
	if (want_rc) {
		void *q = NULL;
		errno = 0;
		int rc = posix_memalign(&q, alignment, size);
		int rc2 = q == NULL || ((uintptr_t)q % alignment) == 0;
		snprintf(id, sizeof id, "pm.%zu.%zu.rc", alignment, size);
		chk(id, rc);
		snprintf(id, sizeof id, "pm.%zu.%zu.ok", alignment, size);
		chk(id, rc2);
		free(q);
	}
}

int
main(int argc, char **argv)
{
	const char *golden_path = NULL;
	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden_path = argv[2];
	setvbuf(stdout, NULL, _IONBF, 0);

	static const size_t aligns[] = {
		8, 16, 64, 4096, 1 << 20, (size_t)1 << 32, (size_t)1 << 33,
		(size_t)1 << 34, (size_t)1 << 40, (size_t)1 << 41,
		(size_t)1 << 46, (size_t)1 << 47, (size_t)1 << 63,
	};
	static const size_t sizes[] = { 1, 100, 4096 };
	align_case(8, 0, 1);
	align_case(4096, 0, 1);
	for (unsigned i = 0; i < sizeof aligns / sizeof aligns[0]; i++) {
		size_t a = aligns[i];
		int want_rc = a <= ((size_t)1 << 32) || a == ((size_t)1 << 63);
		for (unsigned j = 0; j < sizeof sizes / sizeof sizes[0]; j++) {
			align_case(a, sizes[j], want_rc);
		}
	}

	void *m = malloc_zone_memalign(malloc_default_zone(), 3, 12);
	chk("mz.badalign.null", m == NULL);
	free(m);
	void *m64 = malloc_zone_memalign(malloc_default_zone(), 64, 128);
	chk("mz.64.128.ok", m64 != NULL && ((uintptr_t)m64 % 64) == 0 && malloc_size(m64) >= 128);
	free(m64);
	void *v = valloc(100);
	void *r = realloc(v, 20000);
	chk("realloc.valloc.regress", r != NULL && malloc_size(r) >= 20000);
	free(r);
	void *s = malloc(100);
	chk("malloc.basic", s != NULL && malloc_size(s) >= 100);
	free(s);

	if (golden_path == NULL) {
		for (int i = 0; i < nchecks; i++) printf("c147.%s=%s\n", checks[i].id, checks[i].val);
		printf("C147-DONE n=%d\n", nchecks);
		return 0;
	}

	FILE *f = fopen(golden_path, "r");
	if (f == NULL) { printf("C147-CHECK FAIL open=%s\n", golden_path); return 1; }
	char line[256];
	int n = 0, matched = 0, diffs = 0;
	for (int i = 0; i < nchecks; i++) {
		char want[256] = "";
		do {
			if (fgets(line, sizeof line, f) == NULL) { line[0] = 0; break; }
		} while (line[0] == '\n');
		n++;
		snprintf(want, sizeof want, "c147.%s=%s", checks[i].id, checks[i].val);
		char wl[256];
		snprintf(wl, sizeof wl, "%s", line);
		size_t len = strlen(wl);
		if (len && wl[len - 1] == '\n') wl[len - 1] = 0;
		if (strcmp(wl, want) == 0) {
			matched++;
		} else {
			diffs++;
			printf("C147-DIFF %s want=%s\n", want, wl);
		}
	}
	fclose(f);
	printf("C147-CHECK %s n=%d matched=%d variants=0 diffs=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs);
	return diffs == 0 ? 0 : 1;
}
