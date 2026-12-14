/* SPDX-License-Identifier: MPL-2.0 */
/* C61-check: compare C61 probe output (actual) against the host golden.
 * Exact bits (NaN results compared canonically: any NaN == any NaN, payload
 * propagation is implementation-defined and noted in Docs/compat/C61.md) for
 * special inputs and exact operations; ulp tolerance for finite
 * transcendentals (msun and Apple algorithms differ by a few ulp); errno
 * always exact; fenv flags exact except FE_INEXACT|FE_UNDERFLOW on finite
 * transcendental results, FE_INEXACT|FE_UNDERFLOW for exp2 (Apple leaks
 * intermediate flags there), and lgamma within 2% near negative-integer
 * poles (ill-conditioned: 1 ulp of input is ~1e16 ulp of output).
 * FE_UNDERFLOW is also masked when an input is denormal (Apple raises it
 * for denormal operands, msun does not; denormal inputs also get ulp
 * tolerance for transcendentals, whose results there are still
 * approximate, and scalbn/ldexp get 1 ulp for denormal results where
 * msun double-rounds), and remquo's FE_INVALID plus its
 * quotient beyond |q|<32 are not compared (Apple truncates the quotient
 * to 7 bits, e.g. 819 -> 51; see Docs/compat/C61.md).
 * Usage: C61-check <golden> <actual>; prints C61-CHECK PASS/FAIL. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <fenv.h>

static int diffs, lines, shown;
static void report(const char *kind, const char *g, const char *a)
{
	diffs++;
	if (shown < 500) { printf("C61-DIFF %s\n  golden: %s  actual: %s", kind, g, a); shown++; }
}
static int64_t ord64(uint64_t u) { return (u >> 63) ? -(int64_t)(u & 0x7fffffffffffffffULL) : (int64_t)u; }
static int64_t ord32(uint32_t u) { return (u >> 31) ? -(int64_t)(u & 0x7fffffffU) : (int64_t)u; }
static int isnan64(uint64_t u) { return (u & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL && (u & 0x000fffffffffffffULL); }
static int isnan32(uint32_t u) { return (u & 0x7f800000U) == 0x7f800000U && (u & 0x007fffffU); }
static int isinf64(uint64_t u) { return (u & 0x7fffffffffffffffULL) == 0x7ff0000000000000ULL; }
static int isinf32(uint32_t u) { return (u & 0x7fffffffU) == 0x7f800000U; }
static int special64(uint64_t u)       /* Inf/NaN or zero: bits must match exactly */
{
	uint64_t e = (u >> 52) & 0x7ff;
	return e == 0x7ff || (e == 0 && (u & 0x000fffffffffffffULL) == 0);
}
static int special32(uint32_t u)
{
	uint32_t e = (u >> 23) & 0xff;
	return e == 0xff || (e == 0 && (u & 0x007fffffU) == 0);
}
static int denorm64(uint64_t u) { return ((u >> 52) & 0x7ff) == 0 && (u & 0x000fffffffffffffULL); }
static int denorm32(uint32_t u) { return ((u >> 23) & 0xff) == 0 && (u & 0x007fffffU); }
static int exactop(const char *fn)
{
	static const char *ops[] = { "fabs", "ceil", "floor", "trunc", "round", "rint",
		"nearbyint", "logb", "sqrt", "fma", "fdim", "fmax", "fmin", "copysign",
		"nextafter", "fmod", "remainder", "remquo", "frexp", "modf", NULL };
	for (int i = 0; ops[i]; i++) if (!strcmp(fn, ops[i])) return 1;
	return 0;
}
static int istol(const char *fn)       /* ulp tolerance for finite results */
{
	if (!strcmp(fn, "erf") || !strcmp(fn, "erfc") || !strcmp(fn, "lgamma") ||
	    !strcmp(fn, "lgamma_r") || !strcmp(fn, "gamma") || !strcmp(fn, "tgamma") ||
	    !strcmp(fn, "pow") || !strcmp(fn, "j0") || !strcmp(fn, "j1") ||
	    !strcmp(fn, "jn") || !strcmp(fn, "y0") || !strcmp(fn, "y1") || !strcmp(fn, "__exp10"))
		return 4;
	return 2;
}
static void basefn(char *dst, const char *fn)
{
	size_t n = strlen(fn);
	strcpy(dst, fn);
	if (n > 1 && dst[n - 1] == 'f' && dst[n - 2] != 'f') dst[n - 1] = 0;
	if (!strcmp(dst, "__exp10")) strcpy(dst, "__exp10");
	if (!strcmp(dst, "lgammaf")) strcpy(dst, "lgamma");
	if (!strcmp(dst, "lgammaf_r")) strcpy(dst, "lgamma_r");
	if (!strcmp(dst, "tgammaf")) strcpy(dst, "tgamma");
	if (!strcmp(dst, "erff")) strcpy(dst, "erf");
	if (!strcmp(dst, "erfcf")) strcpy(dst, "erfc");
}

/* Compare one double result. mode: 0 exact, 1 ulp-tolerant finite. */
static int cmp64(uint64_t g, uint64_t a, int mode, int tol)
{
	if (isnan64(g) || isnan64(a)) return isnan64(g) && isnan64(a);
	if (g == a) return 1;
	if (mode == 0) return 0;
	if (isinf64(g) || isinf64(a)) return 0;   /* equal-sign Infs handled by g==a */
	int64_t d = ord64(g) - ord64(a);
	if (d < 0) d = -d;
	return d <= tol;
}
static int cmp32(uint32_t g, uint32_t a, int mode, int tol)
{
	if (isnan32(g) || isnan32(a)) return isnan32(g) && isnan32(a);
	if (g == a) return 1;
	if (mode == 0) return 0;
	if (isinf32(g) || isinf32(a)) return 0;
	int64_t d = ord32(g) - ord32(a);
	if (d < 0) d = -d;
	return d <= tol;
}
static int pole64(uint64_t in)
{
	double x; memcpy(&x, &in, 8);
	if (!(x < 0) || isnan64(in) || isinf64(in)) return 0;
	return fabs(x - nearbyint(x)) <= fabs(x) * 1e-12 + 1e-12;
}

int main(int argc, char **argv)
{
	if (argc != 3) { printf("usage: C61-check <golden> <actual>\n"); return 2; }
	FILE *fg = fopen(argv[1], "r"), *fa = fopen(argv[2], "r");
	if (!fg || !fa) { printf("C61-CHECK FAIL cannot open\n"); return 1; }
	char gl[1024], al[1024];
	for (;;) {
		char *gr = fgets(gl, sizeof gl, fg), *ar = fgets(al, sizeof al, fa);
		if (!gr && !ar) break;
		if (!gr || !ar) { report("line-count", gr ? gl : "(eof)", ar ? al : "(eof)"); break; }
		lines++;
		/* exact whole-line types */
		if (!strncmp(gl, "export ", 7) || !strncmp(gl, "ver ", 4) ||
		    !strncmp(gl, "V ", 2) || !strncmp(gl, "C61-DONE", 8)) {
			if (!strncmp(gl, "V ", 2)) {
				/* FPCR DN bit (0x2000000) is process-entry state: Eden
				 * starts processes with it set, macOS exec clears it.
				 * fegetenv correctly reports it either way; mask it. */
				char *gp = strstr(gl, "fpcr "), *ap = strstr(al, "fpcr ");
				if (gp && ap) {
					unsigned long long gv = strtoull(gp + 5, NULL, 16) & ~0x2000000ULL;
					unsigned long long av = strtoull(ap + 5, NULL, 16) & ~0x2000000ULL;
					char gb[1024], ab[1024];
					snprintf(gb, sizeof gb, "%.*s%llx%s", (int)(gp + 5 - gl), gl, gv, gp + 5 + strspn(gp + 5, "0123456789abcdef"));
					snprintf(ab, sizeof ab, "%.*s%llx%s", (int)(ap + 5 - al), al, av, ap + 5 + strspn(ap + 5, "0123456789abcdef"));
					if (strcmp(gb, ab)) report("exact-line", gl, al);
					continue;
				}
			}
			if (strcmp(gl, al)) report("exact-line", gl, al);
			continue;
		}
		if (gl[0] == 'I' || gl[0] == 'K') {          /* integer results: all exact */
			if (strcmp(gl, al)) report("int-line", gl, al);
			continue;
		}
		/* token types D F B G T H S */
		char gt[8][40], at[8][40];
		char gl0[1024], al0[1024];
		strncpy(gl0, gl, sizeof gl0 - 1); gl0[sizeof gl0 - 1] = 0;
		strncpy(al0, al, sizeof al0 - 1); al0[sizeof al0 - 1] = 0;
		int gn = 0, an = 0;
		{ char *save = NULL, *t = strtok_r(gl, " \n", &save);
		  while (t && gn < 8) { strncpy(gt[gn++], t, 39); gt[gn - 1][39] = 0; t = strtok_r(NULL, " \n", &save); } }
		{ char *save = NULL, *t = strtok_r(al, " \n", &save);
		  while (t && an < 8) { strncpy(at[an++], t, 39); at[an - 1][39] = 0; t = strtok_r(NULL, " \n", &save); } }
		if (gn != an || gn < 5 || strcmp(gt[0], at[0]) || strcmp(gt[1], at[1])) {
			report("shape", gl0, al0); continue;
		}
		char type = gt[0][0], bf[40];
		basefn(bf, gt[1]);
		int isf = (type == 'F' || type == 'G' || type == 'H');
		/* field positions */
		int ipos[3], oi, ei, ni;
		if (type == 'D' || type == 'F') { ipos[0] = 2; oi = 3; ei = 4; ni = 5; }
		else if (type == 'B' || type == 'G') { ipos[0] = 2; ipos[1] = 3; oi = 4; ei = 5; ni = 6; }
		else if (type == 'T' || type == 'H') { ipos[0] = 2; ipos[1] = 3; ipos[2] = 4; oi = 5; ei = 6; ni = 7; }
		else if (type == 'S') { ipos[0] = 2; oi = 4; ei = 5; ni = 6; }
		else { report("type", gl0, al0); continue; }
		int ninput = (type == 'T' || type == 'H') ? 3 : (type == 'B' || type == 'G') ? 2 : 1;
		int spec = 0;
		for (int k = 0; k < ninput; k++) {
			if (isf) spec |= special32((uint32_t)strtoul(gt[ipos[k]], NULL, 16));
			else if (type == 'S' && k == 0) spec |= special64(strtoull(gt[ipos[k]], NULL, 16));
			else if (type != 'S') spec |= special64(strtoull(gt[ipos[k]], NULL, 16));
		}
		int denorm = 0;
		for (int k = 0; k < ninput; k++) {
			if (isf) { uint32_t u = (uint32_t)strtoul(gt[ipos[k]], NULL, 16); denorm |= ((u >> 23) & 0xff) == 0 && (u & 0x007fffffU); }
			else if (type != 'S') { uint64_t u = strtoull(gt[ipos[k]], NULL, 16); denorm |= ((u >> 52) & 0x7ff) == 0 && (u & 0x000fffffffffffffULL); }
		}
		int exact = exactop(bf) || type == 'S' || spec;
		int mode = exact ? 0 : 1;
		int bmode = mode, btol = istol(bf);
		if (type == 'S') {       /* scalbn/ldexp: msun double-rounds denormal results by <=1 ulp */
			uint64_t gu = strtoull(gt[oi], NULL, 16);
			if (denorm64(gu)) { bmode = 1; btol = 1; }
		}
		int okbits;
		if (isf) okbits = cmp32((uint32_t)strtoul(gt[oi], NULL, 16), (uint32_t)strtoul(at[oi], NULL, 16), bmode, btol);
		else okbits = cmp64(strtoull(gt[oi], NULL, 16), strtoull(at[oi], NULL, 16), bmode, btol);
		/* lgamma near-pole loose compare */
		if (!okbits && !isf && (!strcmp(bf, "lgamma") || !strcmp(bf, "lgamma_r") || !strcmp(bf, "gamma")) &&
		    pole64(strtoull(gt[ipos[0]], NULL, 16))) {
			double g, a; uint64_t gu = strtoull(gt[oi], NULL, 16), au = strtoull(at[oi], NULL, 16);
			memcpy(&g, &gu, 8); memcpy(&a, &au, 8);
			double m = fabs(g) > fabs(a) ? fabs(g) : fabs(a);
			if ((g < 0) == (a < 0) && m > 0 && fabs(g - a) <= 0.02 * m) okbits = 1;
		}
		if (!okbits) { report("bits", gl0, al0); continue; }
		if (strcmp(gt[ei], at[ei])) report("errno", gl0, al0);
		/* flags */
		unsigned gfl = (unsigned)strtoul(gt[ni], NULL, 16), afl = (unsigned)strtoul(at[ni], NULL, 16);
		unsigned mask = FE_ALL_EXCEPT;
		if (!strcmp(bf, "exp2")) {
			/* Apple exp2 leaks intermediate INEXACT/UNDERFLOW (documented);
			 * compare the rest, plus I|U when the result over/underflows. */
			uint64_t gu = strtoull(gt[oi], NULL, 16);
			double gv; memcpy(&gv, &gu, 8);
			if (gv != 0.0 && !isinf64(gu)) mask &= ~(FE_INEXACT | FE_UNDERFLOW);
		} else if (mode == 1) {
			mask &= ~(FE_INEXACT | FE_UNDERFLOW);
		}
		if (denorm) mask &= ~FE_UNDERFLOW;
		if (!strcmp(bf, "remquo")) mask &= ~FE_INVALID;
		if ((gfl & mask) != (afl & mask)) report("flags", gl0, al0);
		/* extra trailing fields (signgam, exponents, modf parts) exact;
		 * remquo quotient only compared for small finite quotients. */
		for (int k = ni + 1; k < gn; k++) {
			if (!strcmp(bf, "remquo") && k == gn - 1) {
				double x, y;
				if (isf) { float fx, fy; uint32_t xu = (uint32_t)strtoul(gt[ipos[0]], NULL, 16), yu = (uint32_t)strtoul(gt[ipos[1]], NULL, 16); memcpy(&fx, &xu, 4); memcpy(&fy, &yu, 4); x = fx; y = fy; }
				else { uint64_t xu = strtoull(gt[ipos[0]], NULL, 16), yu = strtoull(gt[ipos[1]], NULL, 16); memcpy(&x, &xu, 8); memcpy(&y, &yu, 8); }
				if (!(isfinite(x) && isfinite(y) && y != 0.0 && fabs(x / y) < 32.0)) continue;
			}
			if (strcmp(gt[k], at[k])) { report("extra", gl0, al0); break; }
		}
	}
	fclose(fg); fclose(fa);
	printf("C61-CHECK %s lines=%d diffs=%d\n", diffs ? "FAIL" : "PASS", lines, diffs);
	return diffs != 0;
}
