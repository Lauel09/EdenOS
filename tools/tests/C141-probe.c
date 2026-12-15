/*
 * C141 probe - realloc of valloc()/memalign() large blocks.
 *
 * A valloc()/memalign() block is a large allocation even when its size is
 * below the small/medium thresholds.  realloc() must not route it through
 * the small or medium in-place paths (they pick the rack by size alone and
 * corrupt it); contents and size after the realloc are checked here.
 *
 * Same source runs on the macOS host and in the EdenOS guest.  Without
 * --check it prints "c141.<id>=<value>" lines; with --check <golden> it
 * compares each value against the host golden and prints
 * "C141-CHECK PASS n=N matched=N variants=0 diffs=0" or C141-DIFF lines.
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
#include <malloc/malloc.h>

#define MAXCHK 64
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

static int data_ok(void *p, size_t n, unsigned seed)
{
	unsigned char *b = p;
	for (size_t i = 0; i < n; i++) if (b[i] != (unsigned char)(seed + i * 7)) return 0;
	return 1;
}

static void data_fill(void *p, size_t n, unsigned seed)
{
	unsigned char *b = p;
	for (size_t i = 0; i < n; i++) b[i] = (unsigned char)(seed + i * 7);
}

enum kind { K_VALLOC, K_MEMALIGN, K_ZONE_MEMALIGN };

static void realloc_case(const char *id, enum kind k, size_t sz, size_t ns, unsigned seed)
{
	size_t ps = pagesize();
	void *p = NULL;
	if (k == K_VALLOC) p = valloc(sz);
	else if (k == K_MEMALIGN) {
		if (posix_memalign(&p, ps, sz)) p = NULL;
	} else {
		p = malloc_zone_memalign(malloc_default_zone(), ps, sz);
	}
	if (!p) { chk(id, "0,0,0"); return; }
	data_fill(p, sz, seed);
	void *q = realloc(p, ns);
	size_t keep = sz < ns ? sz : ns;
	int ok = q && malloc_size(q) >= ns && data_ok(q, keep, seed);
	chk(id, "%d,%d", q != NULL, ok);
	free(q);
}

int main(int argc, char **argv)
{
	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden_path = argv[2];

	/* valloc block realloc'd into the small range (shrink/grow) */
	realloc_case("v100.1000", K_VALLOC, 100, 1000, 1);
	realloc_case("v100.100", K_VALLOC, 100, 100, 2);
	realloc_case("v5000.1000", K_VALLOC, 5000, 1000, 3);
	realloc_case("v16384.1000", K_VALLOC, 16384, 1000, 4);
	realloc_case("v32768.1000", K_VALLOC, 32768, 1000, 5);
	/* valloc block realloc'd into the medium range */
	realloc_case("v100.20000", K_VALLOC, 100, 20000, 6);
	realloc_case("v40000.50000", K_VALLOC, 40000, 50000, 7);
	realloc_case("v40000.9000", K_VALLOC, 40000, 9000, 8);
	/* memalign'd large blocks take the same paths */
	realloc_case("ma100.1000", K_MEMALIGN, 100, 1000, 9);
	realloc_case("ma100.20000", K_MEMALIGN, 100, 20000, 10);
	realloc_case("zm100.1000", K_ZONE_MEMALIGN, 100, 1000, 11);
	realloc_case("zm100.20000", K_ZONE_MEMALIGN, 100, 20000, 12);
	/* reallocf must behave the same */
	{
		void *p = valloc(100);
		data_fill(p, 100, 13);
		void *q = reallocf(p, 20000);
		chk("rf100.20000", "%d,%d", q != NULL, q ? data_ok(q, 100, 13) : 0);
		free(q);
	}
	/* the zone must still be consistent after all of the above */
	chk("zone.check", "%d", malloc_zone_check(malloc_default_zone()) != 0);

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
					snprintf(want_id, sizeof want_id, "c141.%s", checks[i].id);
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
				printf("C141-DIFF c141.%s host=%s guest=%s\n", checks[i].id,
				       found ? want : "(missing)", checks[i].val);
			}
		}
		if (g) fclose(g);
		if (diffs == 0)
			printf("C141-CHECK PASS n=%d matched=%d variants=0 diffs=0\n", nchecks, matched);
		else
			printf("C141-CHECK FAIL n=%d matched=%d diffs=%d\n", nchecks, matched, diffs);
		return diffs == 0 ? 0 : 1;
	}
	for (int i = 0; i < nchecks; i++) printf("c141.%s=%s\n", checks[i].id, checks[i].val);
	printf("C141-DONE n=%d\n", nchecks);
	return 0;
}
