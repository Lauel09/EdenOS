/* SPDX-License-Identifier: MPL-2.0
 * C85 differential probe: libsystem_m breadth beyond C61/C53 (CANON Phase 1).
 * Bessel jn/yn, tgamma, scalb family, nexttoward, nan, sincos*, complex c*,
 * long-double sweep, *l classification + inline_* exports, host-export
 * presence. One c85.* line per check: canonical-NaN bits (sign kept),
 * errno, fetched fenv flags. --check golden [variants] multiset-compares.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include <dlfcn.h>
#include <math.h>
#include <complex.h>
#include <errno.h>
#include <fenv.h>
#include <float.h>
#include "C85-exports.h"

#undef isnan
#undef isinf
#undef isfinite
#undef isnormal
#undef signbit
#undef fpclassify
#undef ceil
#undef floor
#undef trunc
#undef round
#undef fmax
#undef fmin
#undef fmod
#undef lgamma
#undef exp2
#undef hypot
#undef nearbyint
#undef sincos
#undef cabs
#undef carg

extern int signgam;
extern void __sincospi(double, double *, double *), __sincospif(float, float *, float *);
extern const char __Libm_version[];
extern double lgamma_r(double, int *);
extern float lgammaf_r(float, int *);
extern long double lgammal_r(long double, int *);
extern int __fpclassifyl(long double);
extern int __isnanl(long double), __isinfl(long double), __isfinitel(long double);
extern int __isnormall(long double), __signbitl(long double);
extern int __inline_isnanl(long double), __inline_isinfl(long double);
extern int __inline_isfinitel(long double), __inline_isnormall(long double);
extern int __inline_signbitl(long double);
extern int __inline_isnand(double), __inline_isinfd(double), __inline_isfinited(double);
extern int __inline_isnormald(double), __inline_signbitd(double);
extern int __inline_isnanf(float), __inline_isinff(float), __inline_isfinitef(float);
extern int __inline_isnormalf(float), __inline_signbitf(float);
extern void __sincos(double, double *, double *), __sincosf(float, float *, float *);

static char outbuf[1048576];
static size_t outlen;
static int check_mode;
static const char *golden_path, *variants_path;

static void line(const char *name, const char *fmt, ...)
{
	char tmp[1024];
	va_list ap;
	int n;
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	n = snprintf(outbuf + outlen, sizeof(outbuf) - outlen, "c85.%s=%s\n", name, tmp);
	if (n > 0)
		outlen += (size_t)n < sizeof(outbuf) - outlen ? (size_t)n : sizeof(outbuf) - outlen - 1;
}

static char *read_file(const char *path)
{
	FILE *f = fopen(path, "r");
	long n;
	char *buf;
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = malloc((size_t)n + 1);
	if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) {
		free(buf);
		buf = NULL;
	}
	if (buf)
		buf[n] = 0;
	fclose(f);
	return buf;
}

static int split_lines(char *buf, char **lines, int max)
{
	int n = 0;
	char *p = buf;
	while (p && *p && n < max) {
		char *nl = strchr(p, '\n');
		if (nl)
			*nl = 0;
		if (*p)
			lines[n++] = p;
		p = nl ? nl + 1 : NULL;
	}
	return n;
}

static int check_output(void)
{
	int diffs = 0, variants = 0, matched = 0;
	char *gbuf = read_file(golden_path);
	char *vbuf = variants_path ? read_file(variants_path) : NULL;
	static char *gold[16384];
	static char *got[16384];
	static char *var[512];
	int ng, no, nv, x, y;
	if (!gbuf) {
		printf("C85-CHECK FAIL cannot read golden %s\n", golden_path);
		return 1;
	}
	ng = split_lines(gbuf, gold, 16384);
	no = split_lines(outbuf, got, 16384);
	nv = vbuf ? split_lines(vbuf, var, 512) : 0;
	for (x = 0; x < ng; x++) {
		for (y = 0; y < no; y++) {
			if (gold[x] && got[y] && strcmp(gold[x], got[y]) == 0) {
				gold[x] = got[y] = NULL;
				matched++;
				break;
			}
		}
	}
	for (y = 0; y < no; y++) {
		int isv = 0, k, len;
		char *eq;
		if (!got[y])
			continue;
		for (k = 0; k < nv; k++) {
			if (var[k][0] != '#' && strcmp(var[k], got[y]) == 0) {
				isv = 1;
				break;
			}
		}
		if (!isv) {
			printf("C85-DIFF extra=%s\n", got[y]);
			diffs++;
			continue;
		}
		eq = strchr(got[y], '=');
		len = eq ? (int)(eq - got[y]) : (int)strlen(got[y]);
		for (x = 0; x < ng; x++) {
			if (gold[x] && strncmp(gold[x], got[y], (size_t)len) == 0 && gold[x][len] == '=')
				gold[x] = NULL;
		}
		printf("C85-VARIANT %s\n", got[y]);
		variants++;
	}
	for (x = 0; x < ng; x++) {
		if (gold[x]) {
			printf("C85-DIFF missing=%s\n", gold[x]);
			diffs++;
		}
	}
	if (diffs) {
		printf("C85-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n", ng, matched, diffs, variants);
		return 1;
	}
	printf("C85-CHECK PASS n=%d matched=%d variants=%d\n", ng, matched, variants);
	return 0;
}

static uint64_t dbits(double x) { uint64_t u; memcpy(&u, &x, 8); return u; }
static double dfrom(uint64_t u) { double x; memcpy(&x, &u, 8); return x; }
static uint32_t fbits(float x) { uint32_t u; memcpy(&u, &x, 4); return u; }
static float ffrom(uint32_t u) { float x; memcpy(&x, &u, 4); return x; }
static int disnanb(double x) { uint64_t u = dbits(x); return (u & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL && (u & 0x000fffffffffffffULL); }
static int fisnanb(float x) { uint32_t u = fbits(x); return (u & 0x7f800000U) == 0x7f800000U && (u & 0x007fffffU); }
static uint64_t dcanon(double x) { uint64_t u = dbits(x); return disnanb(x) ? (u & 0x8000000000000000ULL) | 0x7ff8000000000000ULL : u; }
static uint32_t fcanon(float x) { uint32_t u = fbits(x); return fisnanb(x) ? (u & 0x80000000U) | 0x7fc00000U : u; }
static uint64_t lcanon(long double x) { return dcanon((double)x); }

static const uint64_t XD[] = {
 0x0000000000000000ULL, 0x8000000000000000ULL, 0x3ff0000000000000ULL, 0xbff0000000000000ULL,
 0x3fe0000000000000ULL, 0xbfe0000000000000ULL, 0x4000000000000000ULL, 0xc000000000000000ULL,
 0x3fd5555555555555ULL, 0x4024000000000000ULL, 0xc024000000000000ULL, 0x4059000000000000ULL,
 0x400921fb54442d18ULL, 0x3ff0000000000001ULL, 0xbfefffffffffffffULL, 0x0000000000000001ULL,
 0x000fffffffffffffULL, 0x0010000000000000ULL, 0x7fefffffffffffffULL, 0x7ff0000000000000ULL,
 0xfff0000000000000ULL, 0x7ff8000000000123ULL, 0x7ff0000000000001ULL, 0x3e45798ee2308c3aULL,
 0x408f400000000000ULL, 0x43e0000000000000ULL, 0x3fd0000000000000ULL, 0x40c0000000000000ULL,
 0x40924c0000000000ULL, 0xc08f400000000000ULL, 0x7ff4000000000001ULL, 0xfff8000000000000ULL,
};
#define NXD (sizeof XD / sizeof XD[0])
static const uint32_t XF[] = {
 0x00000000U, 0x80000000U, 0x3f800000U, 0xbf800000U, 0x3f000000U, 0x40000000U,
 0xc0000000U, 0x40200000U, 0x41200000U, 0x42b40000U, 0x7f7fffffU, 0x7f800000U,
 0xff800000U, 0x7fc00000U, 0x7f800001U, 0x00000001U, 0x007fffffU, 0x00800000U,
 0x3dcccccdU, 0x4b000001U, 0x7fc00001U, 0xbf000000U,
};
#define NXF (sizeof XF / sizeof XF[0])

#define RESET() do { errno = 0; feclearexcept(FE_ALL_EXCEPT); } while (0)
#define FL() fetestexcept(FE_ALL_EXCEPT)
#define TN(buf, fn, idx) snprintf(buf, sizeof buf, "%s_%u", fn, idx)

static void exports_section(void)
{
	void *h = dlopen("/usr/lib/system/libsystem_m.dylib", RTLD_NOW);
	char tn[128];
	line("load", "%d", h != NULL);
	for (unsigned i = 0; i < sizeof c85_host_exports / sizeof c85_host_exports[0]; i++) {
		TN(tn, "exp", i);
		line(tn, "%s=%d", c85_host_exports[i], h && dlsym(h, c85_host_exports[i]) != NULL);
	}
	line("version", "%s", __Libm_version);
}

#define UDL_(fn); do { for (unsigned i = 0; i < NXD; i++) { long double x = (long double)dfrom(XD[i]); RESET(); long double r = fn(x); \
	char tn[64]; TN(tn, #fn, i); line(tn, "%016llx %016llx %d %x", (unsigned long long)XD[i], (unsigned long long)lcanon(r), errno, FL()); } } while (0)
#define UDL_R(fn) do { for (unsigned i = 0; i < NXD; i++) { long double x = (long double)dfrom(XD[i]); RESET(); int sg = 777; long double r = fn(x, &sg); \
	char tn[64]; TN(tn, #fn, i); line(tn, "%016llx %016llx %d %x %d", (unsigned long long)XD[i], (unsigned long long)lcanon(r), errno, FL(), sg); } } while (0)
#define BDL_(fn); do { for (unsigned i = 0; i < NXD; i++) { long double x = (long double)dfrom(XD[i]), y = (long double)dfrom(XD[(i * 7 + 3) % NXD]); RESET(); long double r = fn(x, y); \
	char tn[64]; TN(tn, #fn, i); line(tn, "%016llx %016llx %016llx %d %x", (unsigned long long)lcanon(x), (unsigned long long)lcanon(y), (unsigned long long)lcanon(r), errno, FL()); } } while (0)
#define IDL_(fn); do { for (unsigned i = 0; i < NXD; i++) { long double x = (long double)dfrom(XD[i]); RESET(); long long r = fn(x); \
	char tn[64]; TN(tn, #fn, i); line(tn, "%016llx %lld %d %x", (unsigned long long)XD[i], r, errno, FL()); } } while (0)
#define CDL_(name, call); do { for (unsigned i = 0; i < NXD; i++) { long double x = (long double)dfrom(XD[i]); RESET(); int r = (call); \
	char tn[80]; TN(tn, name, i); line(tn, "%016llx %d %d %x", (unsigned long long)XD[i], r, errno, FL()); } } while (0)

static void longdouble_section(void)
{
	UDL_(sinl); UDL_(cosl); UDL_(tanl); UDL_(asinl); UDL_(acosl); UDL_(atanl);
	UDL_(sinhl); UDL_(coshl); UDL_(tanhl); UDL_(asinhl); UDL_(acoshl); UDL_(atanhl);
	UDL_(expl); UDL_(exp2l); UDL_(expm1l); UDL_(logl); UDL_(log2l); UDL_(log10l);
	UDL_(log1pl); UDL_(sqrtl); UDL_(cbrtl); UDL_(erfl); UDL_(erfcl); UDL_(tgammal);
	UDL_(fabsl); UDL_(ceill); UDL_(floorl); UDL_(truncl); UDL_(roundl); UDL_(rintl);
	UDL_(nearbyintl); UDL_(logbl);
	BDL_(atan2l); BDL_(powl); BDL_(hypotl); BDL_(fmodl); BDL_(remainderl);
	BDL_(fmaxl); BDL_(fminl); BDL_(fdiml); BDL_(copysignl); BDL_(nextafterl);
	/* fmal ternary */
	for (unsigned i = 0; i < NXD; i++) { long double x = dfrom(XD[i]), y = dfrom(XD[(i * 3 + 5) % NXD]), z = dfrom(XD[(i * 11 + 1) % NXD]); RESET(); long double r = fmal(x, y, z);
		char tn[64]; TN(tn, "fmal", i); line(tn, "%016llx %016llx %016llx %016llx %d %x", (unsigned long long)lcanon(x), (unsigned long long)lcanon(y), (unsigned long long)lcanon(z), (unsigned long long)lcanon(r), errno, FL()); }
	IDL_(ilogbl); IDL_(lrintl); IDL_(llrintl); IDL_(lroundl); IDL_(llroundl);
	/* lgammal with signgam global + _r form */
	for (unsigned i = 0; i < NXD; i++) { long double x = dfrom(XD[i]); RESET(); signgam = 777; long double r = lgammal(x);
		char tn[64]; TN(tn, "lgammal_sg", i); line(tn, "%016llx %016llx %d %x %d", (unsigned long long)XD[i], (unsigned long long)lcanon(r), errno, FL(), signgam); }
	UDL_R(lgammal_r);
	/* frexpl/modfl/scalbnl/remquol/nexttowardl(ld)/scalblnl */
	for (unsigned i = 0; i < NXD; i++) { long double x = dfrom(XD[i]); int e = -777; RESET(); long double r = frexpl(x, &e);
		char tn[64]; TN(tn, "frexpl", i); line(tn, "%016llx %016llx %d %x %d", (unsigned long long)XD[i], (unsigned long long)lcanon(r), errno, FL(), e); }
	for (unsigned i = 0; i < NXD; i++) { long double x = dfrom(XD[i]); long double ip = 0; RESET(); long double r = modfl(x, &ip);
		char tn[64]; TN(tn, "modfl", i); line(tn, "%016llx %016llx %d %x %016llx", (unsigned long long)XD[i], (unsigned long long)lcanon(r), errno, FL(), (unsigned long long)lcanon(ip)); }
	for (unsigned i = 0; i < NXD; i++) { long double x = dfrom(XD[i]); RESET(); long double r = scalbnl(x, (int)(i * 37 % 300) - 150);
		char tn[64]; TN(tn, "scalbnl", i); line(tn, "%016llx %016llx %d %x", (unsigned long long)XD[i], (unsigned long long)lcanon(r), errno, FL()); }
	for (unsigned i = 0; i < NXD; i++) { long double x = dfrom(XD[i]), y = dfrom(XD[(i * 5 + 2) % NXD]); int q = -777; RESET(); long double r = remquol(x, y, &q);
		char tn[64]; TN(tn, "remquol", i); line(tn, "%016llx %016llx %d %x %d", (unsigned long long)lcanon(x), (unsigned long long)lcanon(r), errno, FL(), q); }
	/* classification long double */
	CDL_("fpclassifyl", __fpclassifyl(x));
	CDL_("isnanl", __isnanl(x)); CDL_("isinfl", __isinfl(x)); CDL_("isfinitel", __isfinitel(x));
	CDL_("isnormall", __isnormall(x)); CDL_("signbitl", __signbitl(x));
	CDL_("inline_isnanl", __inline_isnanl(x)); CDL_("inline_isinfl", __inline_isinfl(x));
	CDL_("inline_isfinitel", __inline_isfinitel(x)); CDL_("inline_isnormall", __inline_isnormall(x));
	CDL_("inline_signbitl", __inline_signbitl(x));
}

static void bessel_tgamma_section(void)
{
	static const int ns[] = { -2, -1, 0, 1, 2, 5, 100 };
	for (unsigned i = 0; i < NXD; i++) for (unsigned k = 0; k < sizeof ns / sizeof ns[0]; k++) {
		double x = dfrom(XD[i]); RESET(); double r = jn(ns[k], x);
		char tn[64]; snprintf(tn, sizeof tn, "jn_%d_%u", ns[k], i); line(tn, "%016llx %016llx %d %x", (unsigned long long)XD[i], (unsigned long long)dcanon(r), errno, FL());
	}
	for (unsigned i = 0; i < NXD; i++) for (unsigned k = 0; k < sizeof ns / sizeof ns[0]; k++) {
		double x = dfrom(XD[i]); RESET(); double r = yn(ns[k], x);
		char tn[64]; snprintf(tn, sizeof tn, "yn_%d_%u", ns[k], i); line(tn, "%016llx %016llx %d %x", (unsigned long long)XD[i], (unsigned long long)dcanon(r), errno, FL());
	}
#define UD_(fn); do { for (unsigned i = 0; i < NXD; i++) { double x = dfrom(XD[i]); RESET(); double r = fn(x); \
	char tn[64]; TN(tn, #fn, i); line(tn, "%016llx %016llx %d %x", (unsigned long long)XD[i], (unsigned long long)dcanon(r), errno, FL()); } } while (0)
	UD_(y0); UD_(y1); UD_(tgamma);
}

static void scalar_gaps_section(void)
{
	/* scalb: y from corpus (int-valued and extreme exponents) */
	for (unsigned i = 0; i < NXD; i++) { double x = dfrom(XD[i]), y = dfrom(XD[(i * 7 + 3) % NXD]); RESET(); double r = scalb(x, y);
		char tn[64]; TN(tn, "scalb", i); line(tn, "%016llx %016llx %016llx %d %x", (unsigned long long)dcanon(x), (unsigned long long)dcanon(y), (unsigned long long)dcanon(r), errno, FL()); }
	/* scalbln double */
	for (unsigned i = 0; i < NXD; i++) { double x = dfrom(XD[i]); RESET(); double r = scalbln(x, (long)(i * 53 % 400) - 200);
		char tn[64]; TN(tn, "scalbln", i); line(tn, "%016llx %016llx %d %x", (unsigned long long)XD[i], (unsigned long long)dcanon(r), errno, FL()); }
	/* nexttoward double/long double args */
	for (unsigned i = 0; i < NXD; i++) { double x = dfrom(XD[i]); long double y = dfrom(XD[(i * 7 + 3) % NXD]); RESET(); double r = nexttoward(x, y);
		char tn[64]; TN(tn, "nexttoward", i); line(tn, "%016llx %016llx %d %x", (unsigned long long)XD[i], (unsigned long long)dcanon(r), errno, FL()); }
	for (unsigned i = 0; i < NXF; i++) { float x = ffrom(XF[i]); long double y = ffrom(XF[(i * 5 + 2) % NXF]); RESET(); float r = nexttowardf(x, y);
		char tn[64]; TN(tn, "nexttowardf", i); line(tn, "%08x %08x %d %x", XF[i], fcanon(r), errno, FL()); }
	for (unsigned i = 0; i < NXD; i++) { long double x = dfrom(XD[i]), y = dfrom(XD[(i * 7 + 3) % NXD]); RESET(); long double r = nexttowardl(x, y);
		char tn[64]; TN(tn, "nexttowardl", i); line(tn, "%016llx %016llx %d %x", (unsigned long long)lcanon(x), (unsigned long long)lcanon(r), errno, FL()); }
	/* nan family */
	{
		static const char *ss[] = { "", "0", "12345", "0x123", "0x7ff8", "abc", "0x1p-1074", "999999999999999999999" };
		for (unsigned i = 0; i < sizeof ss / sizeof ss[0]; i++) {
			char tn[64];
			RESET(); double r = nan(ss[i]); TN(tn, "nan", i); line(tn, "%016llx %d %x", (unsigned long long)dcanon(r), errno, FL());
			RESET(); float rf = nanf(ss[i]); TN(tn, "nanf", i); line(tn, "%08x %d %x", fcanon(rf), errno, FL());
			RESET(); long double rl = nanl(ss[i]); TN(tn, "nanl", i); line(tn, "%016llx %d %x", (unsigned long long)lcanon(rl), errno, FL());
		}
	}
	/* float gaps: scalbnf/ldexpf/frexpf/modff/remquof/scalblnf */
	for (unsigned i = 0; i < NXF; i++) { float x = ffrom(XF[i]); RESET(); float r = scalbnf(x, (int)(i * 29 % 300) - 150);
		char tn[64]; TN(tn, "scalbnf", i); line(tn, "%08x %08x %d %x", XF[i], fcanon(r), errno, FL()); }
	for (unsigned i = 0; i < NXF; i++) { float x = ffrom(XF[i]); RESET(); float r = ldexpf(x, (int)(i * 41 % 300) - 150);
		char tn[64]; TN(tn, "ldexpf", i); line(tn, "%08x %08x %d %x", XF[i], fcanon(r), errno, FL()); }
	for (unsigned i = 0; i < NXF; i++) { float x = ffrom(XF[i]); RESET(); float r = scalblnf(x, (long)(i * 31 % 300) - 150);
		char tn[64]; TN(tn, "scalblnf", i); line(tn, "%08x %08x %d %x", XF[i], fcanon(r), errno, FL()); }
	for (unsigned i = 0; i < NXF; i++) { float x = ffrom(XF[i]); int e = -777; RESET(); float r = frexpf(x, &e);
		char tn[64]; TN(tn, "frexpf", i); line(tn, "%08x %08x %d %x %d", XF[i], fcanon(r), errno, FL(), e); }
	for (unsigned i = 0; i < NXF; i++) { float x = ffrom(XF[i]); float ip = 0; RESET(); float r = modff(x, &ip);
		char tn[64]; TN(tn, "modff", i); line(tn, "%08x %08x %d %x %08x", XF[i], fcanon(r), errno, FL(), fcanon(ip)); }
	for (unsigned i = 0; i < NXF; i++) { float x = ffrom(XF[i]), y = ffrom(XF[(i * 5 + 2) % NXF]); int q = -777; RESET(); float r = remquof(x, y, &q);
		char tn[64]; TN(tn, "remquof", i); line(tn, "%08x %08x %d %x %d", fcanon(x), fcanon(y), errno, FL(), q); (void)r; }
	/* lgammaf_r with signgam out */
	for (unsigned i = 0; i < NXF; i++) { float x = ffrom(XF[i]); RESET(); int sg = 777; float r = lgammaf_r(x, &sg);
		char tn[64]; TN(tn, "lgammaf_r", i); line(tn, "%08x %08x %d %x %d", XF[i], fcanon(r), errno, FL(), sg); }
	/* inline classification double/float exports */
#define CD_(name, call); do { for (unsigned i = 0; i < NXD; i++) { double x = dfrom(XD[i]); RESET(); int r = (call); \
	char tn[80]; TN(tn, name, i); line(tn, "%016llx %d %d %x", (unsigned long long)XD[i], r, errno, FL()); } } while (0)
#define CF_(name, call); do { for (unsigned i = 0; i < NXF; i++) { float x = ffrom(XF[i]); RESET(); int r = (call); \
	char tn[80]; TN(tn, name, i); line(tn, "%08x %d %d %x", XF[i], r, errno, FL()); } } while (0)
	CD_("inline_isnand", __inline_isnand(x)); CD_("inline_isinfd", __inline_isinfd(x));
	CD_("inline_isfinited", __inline_isfinited(x)); CD_("inline_isnormald", __inline_isnormald(x));
	CD_("inline_signbitd", __inline_signbitd(x));
	CF_("inline_isnanf", __inline_isnanf(x)); CF_("inline_isinff", __inline_isinff(x));
	CF_("inline_isfinitef", __inline_isfinitef(x)); CF_("inline_isnormalf", __inline_isnormalf(x));
	CF_("inline_signbitf", __inline_signbitf(x));
}

static void sincos_section(void)
{
	for (unsigned i = 0; i < NXD; i++) { double x = dfrom(XD[i]); double s = 0, c = 0; RESET(); __sincos(x, &s, &c);
		char tn[64]; TN(tn, "sincos", i); line(tn, "%016llx %016llx %016llx %d %x", (unsigned long long)XD[i], (unsigned long long)dcanon(s), (unsigned long long)dcanon(c), errno, FL()); }
	for (unsigned i = 0; i < NXF; i++) { float x = ffrom(XF[i]); float s = 0, c = 0; RESET(); __sincosf(x, &s, &c);
		char tn[64]; TN(tn, "sincosf", i); line(tn, "%08x %08x %08x %d %x", XF[i], fcanon(s), fcanon(c), errno, FL()); }
	for (unsigned i = 0; i < NXD; i++) { double x = dfrom(XD[i]); RESET(); struct __double2 r = __sincos_stret(x);
		char tn[64]; TN(tn, "sincos_stret", i); line(tn, "%016llx %016llx %d %x", (unsigned long long)dcanon(r.__sinval), (unsigned long long)dcanon(r.__cosval), errno, FL()); }
	for (unsigned i = 0; i < NXF; i++) { float x = ffrom(XF[i]); RESET(); struct __float2 r = __sincosf_stret(x);
		char tn[64]; TN(tn, "sincosf_stret", i); line(tn, "%08x %08x %d %x", fcanon(r.__sinval), fcanon(r.__cosval), errno, FL()); }
	for (unsigned i = 0; i < NXD; i++) { double x = dfrom(XD[i]); RESET(); struct __double2 r = __sincospi_stret(x);
		char tn[64]; TN(tn, "sincospi_stret", i); line(tn, "%016llx %016llx %d %x", (unsigned long long)dcanon(r.__sinval), (unsigned long long)dcanon(r.__cosval), errno, FL()); }
	for (unsigned i = 0; i < NXF; i++) { float x = ffrom(XF[i]); RESET(); struct __float2 r = __sincospif_stret(x);
		char tn[64]; TN(tn, "sincospif_stret", i); line(tn, "%08x %08x %d %x", fcanon(r.__sinval), fcanon(r.__cosval), errno, FL()); }
	/* __sincospi pointer form via sincospi() */
	for (unsigned i = 0; i < NXD; i++) { double x = dfrom(XD[i]); double s = 0, c = 0; RESET(); __sincospi(x, &s, &c);
		char tn[64]; TN(tn, "sincospi", i); line(tn, "%016llx %016llx %016llx %d %x", (unsigned long long)XD[i], (unsigned long long)dcanon(s), (unsigned long long)dcanon(c), errno, FL()); }
	for (unsigned i = 0; i < NXF; i++) { float x = ffrom(XF[i]); float s = 0, c = 0; RESET(); __sincospif(x, &s, &c);
		char tn[64]; TN(tn, "sincospif", i); line(tn, "%08x %08x %08x %d %x", XF[i], fcanon(s), fcanon(c), errno, FL()); }
}

static void complex_section(void)
{
#define C1(fn); do { for (unsigned i = 0; i < NXD; i++) { double complex z = CMPLX(dfrom(XD[i]), dfrom(XD[(i * 7 + 3) % NXD])); RESET(); double complex r = fn(z); \
	char tn[64]; TN(tn, #fn, i); line(tn, "%016llx %016llx %016llx %d %x", (unsigned long long)dcanon(creal(z)), (unsigned long long)dcanon(cimag(z)), (unsigned long long)dcanon(creal(r)), errno, FL()); \
	TN(tn, #fn "_im", i); line(tn, "%016llx", (unsigned long long)dcanon(cimag(r))); } } while (0)
	C1(ccos); C1(csin); C1(ctan); C1(ccosh); C1(csinh); C1(ctanh);
	C1(cacos); C1(casin); C1(catan); C1(cacosh); C1(casinh); C1(catanh);
	C1(cexp); C1(clog); C1(csqrt);
	for (unsigned i = 0; i < NXD; i++) { double complex z = CMPLX(dfrom(XD[i]), dfrom(XD[(i * 7 + 3) % NXD])); RESET(); double r = cabs(z);
		char tn[64]; TN(tn, "cabs", i); line(tn, "%016llx %016llx %d %x", (unsigned long long)dcanon(creal(z)), (unsigned long long)dcanon(r), errno, FL()); }
	for (unsigned i = 0; i < NXD; i++) { double complex z = CMPLX(dfrom(XD[i]), dfrom(XD[(i * 7 + 3) % NXD])); RESET(); double r = carg(z);
		char tn[64]; TN(tn, "carg", i); line(tn, "%016llx %016llx %d %x", (unsigned long long)dcanon(cimag(z)), (unsigned long long)dcanon(r), errno, FL()); }
	for (unsigned i = 0; i < NXD; i++) { double complex z = CMPLX(dfrom(XD[i]), dfrom(XD[(i * 7 + 3) % NXD])); RESET(); double complex r = conj(z);
		char tn[64]; TN(tn, "conj", i); line(tn, "%016llx %016llx %016llx %d %x", (unsigned long long)dcanon(creal(r)), (unsigned long long)dcanon(cimag(r)), (unsigned long long)dcanon(creal(z)), errno, FL()); }
	for (unsigned i = 0; i < NXD; i++) { double complex z = CMPLX(dfrom(XD[i]), dfrom(XD[(i * 7 + 3) % NXD])); RESET();
		double rr = creal(z); double ii = cimag(z); double complex pr = cproj(z);
		char tn[64]; TN(tn, "creal", i); line(tn, "%016llx %d %x", (unsigned long long)dcanon(rr), errno, FL());
		TN(tn, "cimag", i); line(tn, "%016llx %d %x", (unsigned long long)dcanon(ii), errno, FL());
		TN(tn, "cproj_re", i); line(tn, "%016llx %016llx %d %x", (unsigned long long)dcanon(creal(pr)), (unsigned long long)dcanon(cimag(pr)), errno, FL()); }
	for (unsigned i = 0; i < NXD; i++) { double complex z = CMPLX(dfrom(XD[i]), dfrom(XD[(i * 7 + 3) % NXD])), w = CMPLX(dfrom(XD[(i * 3 + 5) % NXD]), dfrom(XD[(i * 11 + 1) % NXD])); RESET(); double complex r = cpow(z, w);
		char tn[64]; TN(tn, "cpow_re", i); line(tn, "%016llx %016llx %d %x", (unsigned long long)dcanon(creal(r)), (unsigned long long)dcanon(cimag(r)), errno, FL()); }
	/* float complex */
#define CF1(fn); do { for (unsigned i = 0; i < NXF; i++) { float complex z = CMPLXF(ffrom(XF[i]), ffrom(XF[(i * 5 + 2) % NXF])); RESET(); float complex r = fn(z); \
	char tn[64]; TN(tn, #fn, i); line(tn, "%08x %08x %d %x", fcanon(crealf(r)), fcanon(cimagf(r)), errno, FL()); } } while (0)
	CF1(ccosf); CF1(csinf); CF1(ctanf); CF1(ccoshf); CF1(csinhf); CF1(ctanhf);
	CF1(cacosf); CF1(casinf); CF1(catanf); CF1(cacoshf); CF1(casinhf); CF1(catanhf);
	CF1(cexpf); CF1(clogf); CF1(csqrtf);
	for (unsigned i = 0; i < NXF; i++) { float complex z = CMPLXF(ffrom(XF[i]), ffrom(XF[(i * 5 + 2) % NXF])); RESET(); float r = cabsf(z);
		char tn[64]; TN(tn, "cabsf", i); line(tn, "%08x %d %x", fcanon(r), errno, FL()); }
	for (unsigned i = 0; i < NXF; i++) { float complex z = CMPLXF(ffrom(XF[i]), ffrom(XF[(i * 5 + 2) % NXF])); RESET(); float r = cargf(z);
		char tn[64]; TN(tn, "cargf", i); line(tn, "%08x %d %x", fcanon(r), errno, FL()); }
	for (unsigned i = 0; i < NXF; i++) { float complex z = CMPLXF(ffrom(XF[i]), ffrom(XF[(i * 5 + 2) % NXF])); RESET(); float complex r = conjf(z);
		char tn[64]; TN(tn, "conjf", i); line(tn, "%08x %08x %d %x", fcanon(crealf(r)), fcanon(cimagf(r)), errno, FL()); }
	for (unsigned i = 0; i < NXF; i++) { float complex z = CMPLXF(ffrom(XF[i]), ffrom(XF[(i * 5 + 2) % NXF])), w = CMPLXF(ffrom(XF[(i * 3 + 1) % NXF]), ffrom(XF[(i * 7 + 2) % NXF])); RESET(); float complex r = cpowf(z, w);
		char tn[64]; TN(tn, "cpowf", i); line(tn, "%08x %08x %d %x", fcanon(crealf(r)), fcanon(cimagf(r)), errno, FL()); }
	/* long double complex aliases spot sweep */
#define CL1(fn); do { for (unsigned i = 0; i < NXD; i++) { long double complex z = CMPLXL(dfrom(XD[i]), dfrom(XD[(i * 7 + 3) % NXD])); RESET(); long double complex r = fn(z); \
	char tn[64]; TN(tn, #fn, i); line(tn, "%016llx %016llx %d %x", (unsigned long long)lcanon(creall(r)), (unsigned long long)lcanon(cimagl(r)), errno, FL()); } } while (0)
	CL1(ccosl); CL1(csinl); CL1(cexpl); CL1(clogl); CL1(csqrtl);
	for (unsigned i = 0; i < NXD; i++) { long double complex z = CMPLXL(dfrom(XD[i]), dfrom(XD[(i * 7 + 3) % NXD])); RESET(); long double r = cabsl(z);
		char tn[64]; TN(tn, "cabsl", i); line(tn, "%016llx %d %x", (unsigned long long)lcanon(r), errno, FL()); }
	for (unsigned i = 0; i < NXD; i++) { long double complex z = CMPLXL(dfrom(XD[i]), dfrom(XD[(i * 7 + 3) % NXD])), w = CMPLXL(dfrom(XD[(i * 3 + 5) % NXD]), dfrom(XD[(i * 11 + 1) % NXD])); RESET(); long double complex r = cpowl(z, w);
		char tn[64]; TN(tn, "cpowl", i); line(tn, "%016llx %016llx %d %x", (unsigned long long)lcanon(creall(r)), (unsigned long long)lcanon(cimagl(r)), errno, FL()); }
}

int main(int argc, char **argv)
{
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--check") == 0)
			check_mode = 1;
		else if (check_mode && golden_path == NULL)
			golden_path = argv[i];
		else if (check_mode)
			variants_path = argv[i];
	}
	exports_section();
	longdouble_section();
	bessel_tgamma_section();
	scalar_gaps_section();
	sincos_section();
	complex_section();
	line("end", "1");
	fputs(outbuf, stdout);
	return check_mode ? check_output() : 0;
}
