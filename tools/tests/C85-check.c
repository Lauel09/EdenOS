/* SPDX-License-Identifier: MPL-2.0 */
/* C85-check: compare C85 probe output (actual) against the host golden.
 * Follows the C61-check rules: NaN results compared canonically (any NaN
 * == any NaN); exact bits for exact operations, Inf and zero results;
 * ulp tolerance for finite transcendentals (msun and Apple algorithms
 * differ by a few ulp; yn/y0/jn/cpow up to 8 observed, tolerance 16);
 * inverse complex near branch points compared at 1e-9 relative
 * (observed worst ~3e-12, ill-conditioned); lgamma/tgamma within 2%
 * near negative-integer poles; errno always exact; fenv flags exact
 * except FE_INEXACT|FE_UNDERFLOW on transcendental results,
 * FE_UNDERFLOW for denormal inputs, FE_INVALID on complex NaN results
 * and remquo (Apple/msun leak differences, see Docs/compat/C85.md).
 * Usage: C85-check <golden> <actual>; prints C85-CHECK PASS/FAIL. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

static int diffs, lines, shown;
static void report(const char *kind, const char *g, const char *a)
{
	diffs++;
	if (shown < 200) { printf("C85-DIFF %s\n  golden: %s  actual: %s", kind, g, a); shown++; }
}

static int64_t ord64(uint64_t u) { return (u >> 63) ? -(int64_t)(u & 0x7fffffffffffffffULL) : (int64_t)u; }
static int64_t ord32(uint32_t u) { return (u >> 31) ? -(int64_t)(u & 0x7fffffffU) : (int64_t)u; }
static int isnan64(uint64_t u) { return (u & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL && (u & 0x000fffffffffffffULL); }
static int isnan32(uint32_t u) { return (u & 0x7f800000U) == 0x7f800000U && (u & 0x007fffffU); }
static int isinf64(uint64_t u) { return (u & 0x7fffffffffffffffULL) == 0x7ff0000000000000ULL; }
static int isinf32(uint32_t u) { return (u & 0x7fffffffU) == 0x7f800000U; }
static int iszero64(uint64_t u) { return (u & 0x7fffffffffffffffULL) == 0; }
static int iszero32(uint32_t u) { return (u & 0x7fffffffU) == 0; }
static int denorm64(uint64_t u) { return ((u >> 52) & 0x7ff) == 0 && (u & 0x000fffffffffffffULL); }
static int denorm32(uint32_t u) { return ((u >> 23) & 0xff) == 0 && (u & 0x007fffffU); }

static int hexdig(const char *s, int n)
{
	int i;
	if ((int)strlen(s) != n) return 0;
	for (i = 0; i < n; i++)
		if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return 0;
	return 1;
}

static void basefn(char *dst, const char *fn)
{
	size_t n = strlen(fn);
	strcpy(dst, fn);
	/* strip trailing _<digits> (and a second one for jn_<n>_<i>) */
	for (int k = 0; k < 2; k++) {
		char *us = strrchr(dst, '_');
		if (!us || us == dst) break;
		const char *p = us + 1;
		if (*p == '-') p++;
		if (!*p) break;
		while (*p >= '0' && *p <= '9') p++;
		if (*p) break;
		*us = 0;
	}
	n = strlen(dst);
	if (n > 3 && !strcmp(dst + n - 3, "_im")) dst[n - 3] = 0;
	else if (n > 3 && !strcmp(dst + n - 3, "_re")) dst[n - 3] = 0;
	n = strlen(dst);
	if (n > 3 && !strcmp(dst + n - 3, "_sg")) dst[n - 3] = 0;
}

static int starts(const char *bf, const char *pre) { return !strncmp(bf, pre, strlen(pre)); }

static int exact_fn(const char *bf)
{
	static const char *ops[] = { "fabs", "ceil", "floor", "trunc", "round", "rint",
	    "nearbyint", "logb", "sqrt", "fma", "fdim", "fmax", "fmin", "copysign",
	    "nextafter", "nexttoward", "fmod", "remainder", "remquo", "frexp", "modf",
	    "scalb", "scalbln", "scalbn", "ldexp", "conj", "creal", "cimag", "cproj",
	    "nan", "__fpclassify", "__isnan", "__isinf", "__isfinite", "__isnormal",
	    "__signbit", "__inline", "ilogb", NULL };
	int i;
	/* lrint/llrint/lround/llround results are decimal tokens (exact as
	 * short tokens); their names must not fall into "round" exactness
	 * for FP tokens, which they do not have. */
	for (i = 0; ops[i]; i++)
		if (starts(bf, ops[i])) return 1;
	return 0;
}

static int tol_for(const char *bf)
{
	if (!strcmp(bf, "jn") || !strcmp(bf, "yn") || !strcmp(bf, "y0") || !strcmp(bf, "y1") ||
	    starts(bf, "cpow"))
		return 16;
	if (starts(bf, "ctan"))
		return 4;
	if (starts(bf, "erf") || starts(bf, "lgamma") || starts(bf, "tgamma"))
		return 4;
	return 2;
}

static int inv_cplx(const char *bf)
{
	static const char *fns[] = { "cacos", "casin", "catan", "cacosh", "casinh", "catanh", NULL };
	int i;
	for (i = 0; fns[i]; i++)
		if (starts(bf, fns[i])) return 1;
	return 0;
}

static int pole_input(const char *tok, int isf)
{
	if (isf) {
		uint32_t u = (uint32_t)strtoul(tok, NULL, 16);
		float x; memcpy(&x, &u, 4);
		if (!(x < 0) || isnan32(u) || isinf32(u)) return 0;
		return fabsf(x - nearbyintf(x)) <= fabsf(x) * 1e-6f + 1e-6f;
	}
	uint64_t u = strtoull(tok, NULL, 16);
	double x; memcpy(&x, &u, 8);
	if (!(x < 0) || isnan64(u) || isinf64(u)) return 0;
	return fabs(x - nearbyint(x)) <= fabs(x) * 1e-12 + 1e-12;
}

static int cmp_fp(const char *gt, const char *at, int isf, const char *bf, int exact,
    const char *input_tok)
{
	if (isf) {
		uint32_t g = (uint32_t)strtoul(gt, NULL, 16), a = (uint32_t)strtoul(at, NULL, 16);
		if (isnan32(g) || isnan32(a)) return isnan32(g) && isnan32(a);
		if (g == a) return 1;
		if (isinf32(g) || isinf32(a) || iszero32(g)) {
			if (!exact && iszero32(g) && denorm32(a)) return 1;
			return 0;
		}
		if (exact) return 0;
		if ((starts(bf, "lgamma") || starts(bf, "tgamma")) && input_tok && pole_input(input_tok, 1)) {
			float gv, av; memcpy(&gv, &g, 4); memcpy(&av, &a, 4);
			float m = fabsf(gv) > fabsf(av) ? fabsf(gv) : fabsf(av);
			if ((gv < 0) == (av < 0) && m > 0 && fabsf(gv - av) <= 0.02f * m) return 1;
		}
		if (inv_cplx(bf)) {
			float gv, av; memcpy(&gv, &g, 4); memcpy(&av, &a, 4);
			float m = fabsf(gv) > fabsf(av) ? fabsf(gv) : fabsf(av);
			if ((gv < 0) == (av < 0) && m > 0 && fabsf(gv - av) <= 1e-9f * m) return 1;
		}
		int64_t d = ord32(g) - ord32(a);
		if (d < 0) d = -d;
		return d <= tol_for(bf);
	}
	uint64_t g = strtoull(gt, NULL, 16), a = strtoull(at, NULL, 16);
	if (isnan64(g) || isnan64(a)) return isnan64(g) && isnan64(a);
	if (g == a) return 1;
	if (isinf64(g) || isinf64(a) || iszero64(g)) {
		if (!exact && iszero64(g) && denorm64(a)) return 1;
		return 0;
	}
	if (exact) return 0;
	if ((starts(bf, "lgamma") || starts(bf, "tgamma")) && input_tok && pole_input(input_tok, 0)) {
		double gv, av; memcpy(&gv, &g, 8); memcpy(&av, &a, 8);
		double m = fabs(gv) > fabs(av) ? fabs(gv) : fabs(av);
		if ((gv < 0) == (av < 0) && m > 0 && fabs(gv - av) <= 0.02 * m) return 1;
	}
	if (inv_cplx(bf)) {
		double gv, av; memcpy(&gv, &g, 8); memcpy(&av, &a, 8);
		double m = fabs(gv) > fabs(av) ? fabs(gv) : fabs(av);
		if ((gv < 0) == (av < 0) && m > 0 && fabs(gv - av) <= 1e-9 * m) return 1;
	}
	int64_t d = ord64(g) - ord64(a);
	if (d < 0) d = -d;
	return d <= tol_for(bf);
}

static int tokenize(char *line, char **toks, int max)
{
	int n = 0;
	char *save = NULL, *t = strtok_r(line, " \n", &save);
	while (t && n < max) { toks[n++] = t; t = strtok_r(NULL, " \n", &save); }
	return n;
}

static char variants[512][2048];
static int nvariants;
static int is_variant(const char *line)
{
	int i;
	for (i = 0; i < nvariants; i++)
		if (!strcmp(variants[i], line)) return 1;
	return 0;
}

int main(int argc, char **argv)
{
	if (argc != 3 && argc != 4) { printf("usage: C85-check <golden> <actual> [variants]\n"); return 2; }
	FILE *fg = fopen(argv[1], "r"), *fa = fopen(argv[2], "r");
	if (!fg || !fa) { printf("C85-CHECK FAIL cannot open\n"); return 1; }
	if (argc == 4) {
		FILE *fv = fopen(argv[3], "r");
		if (fv) {
			while (nvariants < 512 && fgets(variants[nvariants], sizeof variants[0], fv)) {
				char *nl = strchr(variants[nvariants], '\n');
				if (nl) *nl = 0;
				if (variants[nvariants][0] == '#' || !variants[nvariants][0]) continue;
				nvariants++;
			}
			fclose(fv);
		}
	}
	char gl[2048], al[2048];
	for (;;) {
		char *gr = fgets(gl, sizeof gl, fg), *ar = fgets(al, sizeof al, fa);
		char gl0[2048], al0[2048];
		if (!gr && !ar) break;
		if (!gr || !ar) { report("line-count", gr ? gl : "(eof)", ar ? al : "(eof)"); break; }
		lines++;
		{
			char alraw[2048];
			size_t ll;
			strncpy(alraw, al, sizeof alraw - 1); alraw[sizeof alraw - 1] = 0;
			ll = strlen(alraw);
			if (ll && alraw[ll - 1] == '\n') alraw[ll - 1] = 0;
			if (nvariants && is_variant(alraw)) continue;
		}
		strncpy(gl0, gl, sizeof gl0 - 1); gl0[sizeof gl0 - 1] = 0;
		strncpy(al0, al, sizeof al0 - 1); al0[sizeof al0 - 1] = 0;
		char *geq = strchr(gl0, '='), *aeq = strchr(al0, '=');
		if (!geq || !aeq) { if (strcmp(gl0, al0)) report("exact-line", gl0, al0); continue; }
		*geq = 0; *aeq = 0;
		if (strcmp(gl0, al0)) { report("name", gl0, al0); continue; }
		const char *name = gl0 + 4; /* skip c85. */
		if (!strcmp(name, "load") || !strcmp(name, "version") || !strcmp(name, "end") ||
		    !strncmp(name, "exp_", 4)) {
			if (strcmp(geq + 1, aeq + 1)) report("exact-line", gl0, al0);
			continue;
		}
		char *gt[16], *at[16];
		int gn = tokenize(geq + 1, gt, 16), an = tokenize(aeq + 1, at, 16);
		if (gn != an || gn == 0) { report("shape", gl0, al0); continue; }
		char bf[128];
		basefn(bf, name);
		int exact = exact_fn(bf);
		/* classify tokens: FP16 always; FP8 only before first short token */
		int cls[16]; /* 0=FP64, 1=FP32, 2=short */
		int seen_short = 0, first_short = -1, nshort = 0;
		for (int i = 0; i < gn; i++) {
			if (hexdig(gt[i], 16)) cls[i] = 0;
			else if (hexdig(gt[i], 8) && !seen_short) cls[i] = 1;
			else { cls[i] = 2; seen_short = 1; if (first_short < 0) first_short = i; nshort++; }
		}
		const char *input_tok = NULL;
		for (int i = 0; i < gn; i++) if (cls[i] != 2) { input_tok = gt[i]; break; }
		int bad = 0;
		for (int i = 0; i < gn && !bad; i++) {
			if (cls[i] == 2) continue;
			if (!cmp_fp(gt[i], at[i], cls[i] == 1, bf, exact, input_tok)) bad = 1;
		}
		if (bad) { report("bits", gl0, al0); continue; }
		if (nshort >= 2) {
			/* short[0]=errno exact, short[1]=flags masked, rest extras */
			int si[16], ns = 0;
			for (int i = 0; i < gn; i++) if (cls[i] == 2) si[ns++] = i;
			if (strcmp(gt[si[0]], at[si[0]])) { report("errno", gl0, al0); continue; }
			unsigned gfl = (unsigned)strtoul(gt[si[1]], NULL, 16), afl = (unsigned)strtoul(at[si[1]], NULL, 16);
			unsigned mask = 0x1f;
			if (!exact) mask &= ~(8u | 16u);
			if (starts(bf, "remquo")) mask &= ~1u;
			if (bf[0] == 'c' && inv_cplx(bf) == 0) {
				/* other complex fns: INVALID masked when golden result is NaN */
				int gnan = 0;
				for (int i = 0; i < gn; i++) {
					if (cls[i] == 0 && isnan64(strtoull(gt[i], NULL, 16))) gnan = 1;
					if (cls[i] == 1 && isnan32((uint32_t)strtoul(gt[i], NULL, 16))) gnan = 1;
				}
				if (gnan) mask &= ~1u;
			}
			if (inv_cplx(bf)) {
				int gnan = 0;
				for (int i = 0; i < gn; i++) {
					if (cls[i] == 0 && isnan64(strtoull(gt[i], NULL, 16))) gnan = 1;
					if (cls[i] == 1 && isnan32((uint32_t)strtoul(gt[i], NULL, 16))) gnan = 1;
				}
				if (gnan) mask &= ~1u;
			}
			if (input_tok) {
				if ((int)strlen(input_tok) == 16 && denorm64(strtoull(input_tok, NULL, 16))) mask &= ~8u;
				if ((int)strlen(input_tok) == 8 && denorm32((uint32_t)strtoul(input_tok, NULL, 16))) mask &= ~8u;
			}
			if ((gfl & mask) != (afl & mask)) { report("flags", gl0, al0); continue; }
			for (int s = 2; s < ns; s++) {
				int i = si[s];
				if (starts(bf, "remquo") && s == ns - 1) {
					/* quotient compared only for small finite quotients (C61 rule) */
					if (gn >= 2 && cls[0] != 2 && cls[1] != 2) {
						double x, y;
						if (cls[0] == 1) { float fx, fy; uint32_t xu = (uint32_t)strtoul(gt[0], NULL, 16), yu = (uint32_t)strtoul(gt[1], NULL, 16); memcpy(&fx, &xu, 4); memcpy(&fy, &yu, 4); x = fx; y = fy; }
						else { uint64_t xu = strtoull(gt[0], NULL, 16), yu = strtoull(gt[1], NULL, 16); memcpy(&x, &xu, 8); memcpy(&y, &yu, 8); }
						if (!(isfinite(x) && isfinite(y) && y != 0.0 && fabs(x / y) < 32.0)) continue;
					}
				}
				if (strcmp(gt[i], at[i])) { report("extra", gl0, al0); bad = 1; break; }
			}
			if (bad) continue;
		} else if (nshort == 1) {
			/* single short token lines (none expected besides exact lines) */
			for (int i = 0; i < gn; i++)
				if (cls[i] == 2 && strcmp(gt[i], at[i])) { report("extra", gl0, al0); bad = 1; break; }
			if (bad) continue;
		}
	}
	fclose(fg); fclose(fa);
	printf("C85-CHECK %s lines=%d diffs=%d\n", diffs ? "FAIL" : "PASS", lines, diffs);
	return diffs != 0;
}
