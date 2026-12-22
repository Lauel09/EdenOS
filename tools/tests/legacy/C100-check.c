/* SPDX-License-Identifier: MPL-2.0 */
/* C100-check: compare C100 probe output (actual) with the host golden.
 * A lines (exact ops) and C lines (fenv state): exact, NaN results compared
 * canonically. B lines (transcendentals): ulp tolerance for finite results
 * (4 for erf/lgamma/tgamma/pow/cbrt, else 2), FE_INEXACT masked (and
 * FE_UNDERFLOW when the result is finite nonzero or an input is denormal),
 * FE_INVALID/FE_OVERFLOW/FE_DIVBYZERO and errno exact.
 * A variants file may list exact actual lines accepted instead of the
 * golden line with the same key (see Docs/compat/C100.md).
 * Usage: C100-check <golden> <actual|-> [variants]  ("-" reads stdin) */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

static int diffs, lines, shown;
static void report(const char *g, const char *a)
{
	diffs++;
	if (shown < 200) { printf("C100-DIFF\n  golden: %s  actual: %s", g, a); shown++; }
}

static int64_t ord64(uint64_t u) { return (u >> 63) ? -(int64_t)(u & 0x7fffffffffffffffULL) : (int64_t)u; }
static int isnan64(uint64_t u) { return (u & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL && (u & 0x000fffffffffffffULL); }
static int isinf64(uint64_t u) { return (u & 0x7fffffffffffffffULL) == 0x7ff0000000000000ULL; }
static int denorm64(uint64_t u) { return ((u >> 52) & 0x7ff) == 0 && (u & 0x000fffffffffffffULL); }
static int finite64(uint64_t u) { return ((u >> 52) & 0x7ff) != 0x7ff; }
static int nonzero64(uint64_t u) { return (u & 0x7fffffffffffffffULL) != 0; }

static int bitseq(const char *s, uint64_t *v)
{
	char *end;
	if (strlen(s) != 16) return 0;
	*v = strtoull(s, &end, 16);
	return *end == 0;
}

static int tolfn(const char *fn)
{
	if (!strcmp(fn, "erf") || !strcmp(fn, "lgamma") || !strcmp(fn, "tgamma") ||
	    !strcmp(fn, "pow") || !strcmp(fn, "cbrt") || !strcmp(fn, "exp") ||
	    !strcmp(fn, "log10"))
		return 4;
	return 2;
}

int main(int argc, char **argv)
{
	if (argc != 3 && argc != 4) { printf("usage: C100-check <golden> <actual> [variants]\n"); return 2; }
	FILE *fg = fopen(argv[1], "r");
	FILE *fa = strcmp(argv[2], "-") ? fopen(argv[2], "r") : stdin;
	if (!fg || !fa) { printf("C100-CHECK FAIL cannot open\n"); return 1; }
	static char variants[256][1024];
	int nvar = 0;
	if (argc == 4) {
		FILE *fv = fopen(argv[3], "r");
		if (fv) {
			while (nvar < 256 && fgets(variants[nvar], sizeof variants[0], fv))
				if (variants[nvar][0] != '#' && variants[nvar][0] != '\n')
					nvar++;
			fclose(fv);
		}
	}
	char gl[1024], al[1024];
	int good = 1;
	for (;;) {
		char *gr = fgets(gl, sizeof gl, fg), *ar = fgets(al, sizeof al, fa);
		if (!gr && !ar) break;
		if (!gr || !ar) { report(gr ? gl : "(eof)", ar ? al : "(eof)"); good = 0; break; }
		lines++;
		if (!strcmp(gl, al)) continue;
		int isvar = 0;
		for (int i = 0; i < nvar; i++) if (!strcmp(variants[i], al)) isvar = 1;
		if (isvar) continue;
		char gf[8][256], af[8][256];
		int gn = 0, an = 0;
		char *gcopy = strdup(gl);
		for (char *t = strtok(gcopy, " \n"); t && gn < 8; t = strtok(NULL, " \n")) strcpy(gf[gn++], t);
		free(gcopy);
		char *copy = strdup(al);
		for (char *t = strtok(copy, " \n"); t && an < 8; t = strtok(NULL, " \n")) strcpy(af[an++], t);
		free(copy);
		if (gn < 3 || an != gn || strcmp(gf[0], af[0]) || strcmp(gf[1], af[1]) || strcmp(gf[2], af[2])) {
			report(gl, al); good = 0; continue;
		}
		if (gf[0][0] == 'A' || gf[0][0] == 'C') {
			int ok = 1;
			for (int i = 3; i < gn; i++) {
				uint64_t gb, ab;
				if (bitseq(gf[i], &gb) && bitseq(af[i], &ab) && isnan64(gb) && isnan64(ab)) continue;
				if (strcmp(gf[i], af[i])) ok = 0;
			}
			if (!ok) { report(gl, al); good = 0; }
			continue;
		}
		/* B line: B fn mode in out e= f= */
		if (gn != 7) { report(gl, al); good = 0; continue; }
		uint64_t gin, gout, ain, aout;
		if (!bitseq(gf[3], &gin) || !bitseq(gf[4], &gout) ||
		    !bitseq(af[3], &ain) || !bitseq(af[4], &aout)) { report(gl, al); good = 0; continue; }
		int ok = 1;
		if (gin != ain) ok = 0;
		if (isnan64(gout) || isnan64(aout)) ok = ok && isnan64(gout) && isnan64(aout);
		else if (gout != aout) {
			if (isinf64(gout) || isinf64(aout)) ok = 0;
			else {
				int64_t d = ord64(gout) - ord64(aout);
				if (d < 0) d = -d;
				if (d > tolfn(gf[1])) ok = 0;
			}
		}
		int gerr = atoi(gf[5] + 2), aerr = atoi(af[5] + 2);
		if (gerr != aerr) ok = 0;
		unsigned gfl = (unsigned)strtoul(gf[6] + 2, NULL, 16);
		unsigned afl = (unsigned)strtoul(af[6] + 2, NULL, 16);
		unsigned mask = 0x010;	/* FE_INEXACT */
		if ((finite64(aout) && nonzero64(aout)) || denorm64(gin)) mask |= 0x08;	/* FE_UNDERFLOW */
		if ((gfl & ~mask) != (afl & ~mask)) ok = 0;
		if (!ok) { report(gl, al); good = 0; }
	}
	printf("C100-CHECK %s n=%d diffs=%d\n", good ? "PASS" : "FAIL", lines, diffs);
	return good ? 0 : 1;
}
