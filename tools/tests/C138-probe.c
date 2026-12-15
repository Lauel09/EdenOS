/*
 * C138 probe - zero-on-free default (host-pinned): macOS zeroes freed
 * blocks whose size class is at most ZERO_ON_FREE_LIMIT (8192 bytes,
 * measured: 8192 zeroed, 10240 not) and keeps larger blocks' contents.
 *
 * Same source runs on the macOS host and in the EdenOS guest.  Without
 * --check it prints "c138.<id>=<value>" lines; with --check <golden> it
 * compares each value against the host golden and prints
 * "C138-CHECK PASS n=N matched=N variants=0 diffs=0" or C138-DIFF lines.
 *
 * The post-free reads are deliberately reading freed memory: zero-on-free
 * is only observable that way (or by a non-deterministic reuse).  Payload
 * bytes are only checked in the window [32, n-16): a free block keeps
 * allocator bookkeeping in its first bytes (free-list links, stored free
 * size) and at its end (the following block's previous size), on both
 * allocators, so only that middle window is payload on both sides.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <unistd.h>
#include <malloc/malloc.h>

#define MAXCHK 64
#define WIN_LO 32
#define WIN_HI 16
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
	fprintf(stderr, "C138-STEP %s\n", checks[nchecks].id);
	nchecks++;
}

static int all_byte(const void *p, size_t from, size_t to, unsigned char b)
{
	const unsigned char *v = p;
	for (size_t i = from; i < to; i++) if (v[i] != b) return 0;
	return 1;
}

static int win_zero(const void *p, size_t n) { return all_byte(p, WIN_LO, n - WIN_HI, 0); }
static int win_ab(const void *p, size_t n) { return all_byte(p, WIN_LO, n - WIN_HI, 0xAB); }

int main(int argc, char **argv)
{
	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden_path = argv[2];
	malloc_zone_t *dz = malloc_default_zone();

	/* A: free() zeroes up to the limit */
	static const size_t zs[] = { 100, 1000, 4000, 8192 };
	for (unsigned i = 0; i < sizeof zs / sizeof zs[0]; i++) {
		size_t n = zs[i];
		unsigned char *p = malloc(n);
		memset(p, 0xAB, n);
		free(p);
		char id[48];
		snprintf(id, sizeof id, "zero.%zu", n);
		chk(id, "%d", win_zero(p, n));
	}

	/* B: free() keeps contents above the limit (8193 is the first Eden
	 * class above it; 12000 and 20000 are small blocks on both sides) */
	static const size_t ks[] = { 8193, 12000, 20000 };
	for (unsigned i = 0; i < sizeof ks / sizeof ks[0]; i++) {
		size_t n = ks[i];
		unsigned char *p = malloc(n);
		memset(p, 0xAB, n);
		free(p);
		char id[48];
		snprintf(id, sizeof id, "keep.%zu", n);
		chk(id, "%d", win_ab(p, n));
	}

	/* C: free_definite_size (known-size path) */
	{
		unsigned char *p = malloc(1000);
		memset(p, 0xAB, 1000);
		dz->free_definite_size(dz, p, malloc_size(p));
		chk("definite.zero", "%d", win_zero(p, 1000));
		p = malloc(12000);
		memset(p, 0xAB, 12000);
		dz->free_definite_size(dz, p, malloc_size(p));
		chk("definite.keep", "%d", win_ab(p, 12000));
	}

	/* D: reused block payload is zero */
	{
		unsigned char *p = malloc(1000);
		memset(p, 0xAB, 1000);
		free(p);
		unsigned char *q = malloc(1000);
		chk("reuse.1000", "%d", win_zero(q, 1000));
		free(q);
	}

	/* E: batch_free goes straight to the free list (tiny).  batch_free may
	 * overwrite the array (Eden nulls freed entries), so read saved copies. */
	{
		void *res[4] = { 0 };
		void *saved[4] = { 0 };
		unsigned n = malloc_zone_batch_malloc(dz, 64, res, 4);
		for (unsigned i = 0; i < n; i++) {
			saved[i] = res[i];
			memset(res[i], 0xAB, 64);
		}
		malloc_zone_batch_free(dz, res, n);
		int ok = n > 0;
		for (unsigned i = 0; i < n; i++) ok = ok && win_zero(saved[i], 64);
		chk("batch.free", "%d,%u", ok, n);
	}

	/* F: calloc stays zeroed */
	{
		unsigned char *c = calloc(10, 100);
		chk("calloc", "%d", c ? win_zero(c, 1000) : 0);
		free(c);
	}

	/* G: heap consistency after all of the above */
	chk("zone.check", "%d", malloc_zone_check(dz) && malloc_zone_check(NULL));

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
					snprintf(want_id, sizeof want_id, "c138.%s", checks[i].id);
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
				printf("C138-DIFF c138.%s host=%s guest=%s\n", checks[i].id,
				       found ? want : "(missing)", checks[i].val);
			}
		}
		if (g) fclose(g);
		if (diffs == 0)
			printf("C138-CHECK PASS n=%d matched=%d variants=0 diffs=0\n", nchecks, matched);
		else
			printf("C138-CHECK FAIL n=%d matched=%d diffs=%d\n", nchecks, matched, diffs);
		return diffs == 0 ? 0 : 1;
	}
	for (int i = 0; i < nchecks; i++) printf("c138.%s=%s\n", checks[i].id, checks[i].val);
	printf("C138-DONE n=%d\n", nchecks);
	return 0;
}
