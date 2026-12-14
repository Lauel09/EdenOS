/* SPDX-License-Identifier: MPL-2.0 */
/* C61 differential probe: libsystem_m scalar behavior (CANON Phase 1).
 * Same source on host (golden) and guest. Deterministic output: result
 * bits, errno, fenv flags, signgam/integer side results. NaN results are
 * printed raw; C61-check compares them canonically (see Docs/compat/C61.md). */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <dlfcn.h>
#include <math.h>
#include <errno.h>
#include <fenv.h>
#include <float.h>
#include "C61-exports.h"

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
#undef sqrt
#undef fmax
#undef fmin
#undef fmod
#undef lgamma
#undef exp2
#undef hypot
#undef nearbyint
#undef sin
#undef cos

extern int signgam;
extern const char __Libm_version[];
extern double lgamma_r(double, int *);
extern float lgammaf_r(float, int *);
/* fpclassify/gamma/isfinite/isnormal/signbit(double) are not host exports
 * (header macros over the __ helpers below); ours exports them as legacy
 * extras delegating to the same helpers (Docs/compat/C61.md). */
extern int __fpclassifyd(double), __fpclassifyf(float);
extern int __isnand(double), __isinfd(double), __isfinited(double), __isnormald(double), __signbitd(double);
extern int __isnanf(float), __isinff(float), __isfinitef(float), __isnormalf(float), __signbitf(float);
extern int __fegetfltrounds(void), __math_errhandling(void);
extern int isnan(double), isinf(double);

static uint64_t db(double x) { uint64_t u; memcpy(&u, &x, 8); return u; }
static double df(uint64_t u) { double x; memcpy(&x, &u, 8); return x; }
static uint32_t fb(float x) { uint32_t u; memcpy(&u, &x, 4); return u; }
static float ff(uint32_t u) { float x; memcpy(&x, &u, 4); return x; }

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

#define RESET() do { errno = 0; feclearexcept(FE_ALL_EXCEPT); } while (0);
#define FLAGS() fetestexcept(FE_ALL_EXCEPT)

#define UD(fn) do { for (unsigned i = 0; i < NXD; i++) { double x = df(XD[i]); RESET(); double r = fn(x); \
	printf("D %s %016llx %016llx %d %x\n", #fn, (unsigned long long)XD[i], (unsigned long long)db(r), errno, FLAGS()); } } while (0);
#define UDL(fn) do { for (unsigned i = 0; i < NXD; i++) { long double x = df(XD[i]); RESET(); long double r = fn(x); \
	printf("D %s %016llx %016llx %d %x\n", #fn "l", (unsigned long long)XD[i], (unsigned long long)db((double)r), errno, FLAGS()); } } while (0);
#define UF(fn) do { for (unsigned i = 0; i < NXF; i++) { float x = ff(XF[i]); RESET(); float r = fn(x); \
	printf("F %s %08x %08x %d %x\n", #fn, XF[i], fb(r), errno, FLAGS()); } } while (0);
#define BD(fn) do { for (unsigned i = 0; i < NXD; i++) { double x = df(XD[i]), y = df(XD[(i * 7 + 3) % NXD]); RESET(); double r = fn(x, y); \
	printf("B %s %016llx %016llx %016llx %d %x\n", #fn, (unsigned long long)db(x), (unsigned long long)db(y), (unsigned long long)db(r), errno, FLAGS()); } } while (0);
#define BF(fn) do { for (unsigned i = 0; i < NXF; i++) { float x = ff(XF[i]), y = ff(XF[(i * 5 + 2) % NXF]); RESET(); float r = fn(x, y); \
	printf("G %s %08x %08x %08x %d %x\n", #fn, fb(x), fb(y), fb(r), errno, FLAGS()); } } while (0);

int main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);

	/* exports + version */
	void *def = RTLD_DEFAULT;
	for (unsigned i = 0; i < sizeof c61_host_exports / sizeof c61_host_exports[0]; i++)
		printf("export %s %d\n", c61_host_exports[i], dlsym(def, c61_host_exports[i]) != NULL);
	printf("ver %s\n", __Libm_version);

	/* double unary transcendentals and exact ops */
	UD(sin) UD(cos) UD(tan) UD(asin) UD(acos) UD(atan) UD(sinh) UD(cosh) UD(tanh)
	UD(asinh) UD(acosh) UD(atanh) UD(exp) UD(exp2) UD(__exp10) UD(expm1)
	UD(log) UD(log2) UD(log10) UD(log1p) UD(sqrt) UD(cbrt) UD(erf) UD(erfc)
	UD(j0) UD(j1) UD(__sinpi) UD(__cospi) UD(__tanpi)
	UD(fabs) UD(ceil) UD(floor) UD(trunc) UD(round) UD(rint) UD(nearbyint) UD(logb)
	UDL(sin) UDL(sqrt) UDL(exp) UDL(log)

	/* lgamma/gamma with signgam */
	for (unsigned i = 0; i < NXD; i++) { double x = df(XD[i]); RESET(); signgam = 777; double r = lgamma(x);
		printf("D lgamma %016llx %016llx %d %x %d\n", (unsigned long long)XD[i], (unsigned long long)db(r), errno, FLAGS(), signgam); }
	for (unsigned i = 0; i < NXD; i++) { double x = df(XD[i]); RESET(); int sg = 777; double r = lgamma_r(x, &sg);
		printf("D lgamma_r %016llx %016llx %d %x %d\n", (unsigned long long)XD[i], (unsigned long long)db(r), errno, FLAGS(), sg); }

	/* double binary */
	BD(atan2) BD(pow) BD(hypot) BD(fmod) BD(remainder) BD(fmax) BD(fmin) BD(fdim) BD(copysign) BD(nextafter)
	for (unsigned i = 0; i < NXD; i++) { double x = df(XD[i]), y = df(XD[(i * 3 + 5) % NXD]), z = df(XD[(i * 11 + 1) % NXD]); RESET(); double r = fma(x, y, z);
		printf("T fma %016llx %016llx %016llx %016llx %d %x\n", (unsigned long long)db(x), (unsigned long long)db(y), (unsigned long long)db(z), (unsigned long long)db(r), errno, FLAGS()); }
	/* scalbn/ldexp/scalbln */
	{ static const int ns[] = { 0, 1, -1, 31, -31, 1023, -1023, 2048, -2048, 100000 };
	  for (unsigned i = 0; i < NXD; i++) for (unsigned k = 0; k < sizeof ns / sizeof ns[0]; k++) {
		double x = df(XD[i]); RESET(); double r = scalbn(x, ns[k]);
		printf("S scalbn %016llx %d %016llx %d %x\n", (unsigned long long)XD[i], ns[k], (unsigned long long)db(r), errno, FLAGS()); } }
	for (unsigned i = 0; i < NXD; i++) { double x = df(XD[i]); RESET(); double r = ldexp(x, (int)(i * 37 % 300) - 150);
		printf("S ldexp %016llx %d %016llx %d %x\n", (unsigned long long)XD[i], (int)(i * 37 % 300) - 150, (unsigned long long)db(r), errno, FLAGS()); }
	/* frexp/modf/remquo side outputs */
	for (unsigned i = 0; i < NXD; i++) { double x = df(XD[i]); int e = -777; RESET(); double r = frexp(x, &e);
		printf("D frexp %016llx %016llx %d %x %d\n", (unsigned long long)XD[i], (unsigned long long)db(r), errno, FLAGS(), e); }
	for (unsigned i = 0; i < NXD; i++) { double x = df(XD[i]); double ip = 0; RESET(); double r = modf(x, &ip);
		printf("D modf %016llx %016llx %d %x %016llx\n", (unsigned long long)XD[i], (unsigned long long)db(r), errno, FLAGS(), (unsigned long long)db(ip)); }
	for (unsigned i = 0; i < NXD; i++) { double x = df(XD[i]), y = df(XD[(i * 5 + 2) % NXD]); int q = -777; RESET(); double r = remquo(x, y, &q);
		printf("B remquo %016llx %016llx %016llx %d %x %d\n", (unsigned long long)db(x), (unsigned long long)db(y), (unsigned long long)db(r), errno, FLAGS(), q); }
	/* integer-result double */
#define ID(fn) do { for (unsigned i = 0; i < NXD; i++) { double x = df(XD[i]); RESET(); long long r = fn(x); \
	printf("I %s %016llx %lld %d %x\n", #fn, (unsigned long long)XD[i], r, errno, FLAGS()); } } while (0);
	ID(ilogb) ID(lrint) ID(llrint) ID(lround) ID(llround)
	/* significand is not a host arm64 export; cover via frexp identity in checker docs. */

	/* float unary/binary */
	UF(sinf) UF(cosf) UF(tanf) UF(asinf) UF(acosf) UF(atanf) UF(sinhf) UF(coshf) UF(tanhf)
	UF(asinhf) UF(acoshf) UF(atanhf) UF(expf) UF(exp2f) UF(__exp10f) UF(expm1f)
	UF(logf) UF(log2f) UF(log10f) UF(log1pf) UF(sqrtf) UF(cbrtf) UF(erff) UF(erfcf)
	UF(tgammaf) UF(fabsf) UF(ceilf) UF(floorf) UF(truncf) UF(roundf) UF(rintf) UF(nearbyintf) UF(logbf)
	UF(__sinpif) UF(__cospif) UF(__tanpif)
	for (unsigned i = 0; i < NXF; i++) { float x = ff(XF[i]); RESET(); signgam = 777; float r = lgammaf(x);
		printf("F lgammaf %08x %08x %d %x %d\n", XF[i], fb(r), errno, FLAGS(), signgam); }
	BF(atan2f) BF(powf) BF(hypotf) BF(fmodf) BF(remainderf) BF(fmaxf) BF(fminf) BF(fdimf) BF(copysignf) BF(nextafterf)
	for (unsigned i = 0; i < NXF; i++) { float x = ff(XF[i]), y = ff(XF[(i * 3 + 1) % NXF]), z = ff(XF[(i * 7 + 2) % NXF]); RESET(); float r = fmaf(x, y, z);
		printf("H fmaf %08x %08x %08x %08x %d %x\n", fb(x), fb(y), fb(z), fb(r), errno, FLAGS()); }
#define KF(fn) do { for (unsigned i = 0; i < NXF; i++) { float x = ff(XF[i]); RESET(); long long r = fn(x); \
	printf("K %s %08x %lld %d %x\n", #fn, XF[i], r, errno, FLAGS()); } } while (0);
	KF(ilogbf) KF(lrintf) KF(llrintf) KF(lroundf) KF(llroundf)

	/* classification (double and float forms, legacy + __ helpers) */
#define CD(name, call) do { for (unsigned i = 0; i < NXD; i++) { double x = df(XD[i]); RESET(); int r = (call); \
	printf("I %s %016llx %d %d %x\n", name, (unsigned long long)XD[i], r, errno, FLAGS()); } } while (0);
	CD("__fpclassifyd", __fpclassifyd(x))
	CD("isnan", isnan(x)) CD("isinf", isinf(x))
	CD("__isnand", __isnand(x)) CD("__isinfd", __isinfd(x)) CD("__isfinited", __isfinited(x)) CD("__isnormald", __isnormald(x)) CD("__signbitd", __signbitd(x))
#define CF(name, call) do { for (unsigned i = 0; i < NXF; i++) { float x = ff(XF[i]); RESET(); int r = (call); \
	printf("K %s %08x %d %d %x\n", name, XF[i], r, errno, FLAGS()); } } while (0);
	CF("__fpclassifyf", __fpclassifyf(x)) CF("__isnanf", __isnanf(x)) CF("__isinff", __isinff(x))
	CF("__isfinitef", __isfinitef(x)) CF("__isnormalf", __isnormalf(x)) CF("__signbitf", __signbitf(x))

	/* deterministic pseudo-random corpus (fixed LCG, integer-only) */
	{ uint64_t s = 0x243f6a8885a308d3ULL;
	  for (int k = 0; k < 32; k++) {
		s = s * 6364136223846793005ULL + 1442695040888963407ULL; double x = df(s);
		s = s * 6364136223846793005ULL + 1442695040888963407ULL; double y = df(s);
		RESET(); double a = sin(x); printf("D sin %016llx %016llx %d %x\n", (unsigned long long)db(x), (unsigned long long)db(a), errno, FLAGS());
		RESET(); a = cos(x); printf("D cos %016llx %016llx %d %x\n", (unsigned long long)db(x), (unsigned long long)db(a), errno, FLAGS());
		RESET(); a = exp(x); printf("D exp %016llx %016llx %d %x\n", (unsigned long long)db(x), (unsigned long long)db(a), errno, FLAGS());
		RESET(); a = log(x); printf("D log %016llx %016llx %d %x\n", (unsigned long long)db(x), (unsigned long long)db(a), errno, FLAGS());
		RESET(); a = sqrt(x); printf("D sqrt %016llx %016llx %d %x\n", (unsigned long long)db(x), (unsigned long long)db(a), errno, FLAGS());
		RESET(); a = tanh(x); printf("D tanh %016llx %016llx %d %x\n", (unsigned long long)db(x), (unsigned long long)db(a), errno, FLAGS());
		RESET(); a = pow(x, y); printf("B pow %016llx %016llx %016llx %d %x\n", (unsigned long long)db(x), (unsigned long long)db(y), (unsigned long long)db(a), errno, FLAGS());
		RESET(); a = hypot(x, y); printf("B hypot %016llx %016llx %016llx %d %x\n", (unsigned long long)db(x), (unsigned long long)db(y), (unsigned long long)db(a), errno, FLAGS());
	  } }

	/* rounding modes */
	{ static const int modes[] = { FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO };
	  static const char *mn[] = { "nearest", "upward", "downward", "towardzero" };
	  for (int m = 0; m < 4; m++) {
		int rc = fesetround(modes[m]);
		printf("V setround %s rc %d get %x flt %d\n", mn[m], rc, fegetround(), __fegetfltrounds());
		double xs2[] = { 2.5, -2.5, 0.5, 1.5, 8388609.0, 0.1 };
		for (unsigned i = 0; i < 6; i++) { RESET(); double r = rint(xs2[i]); printf("D rint %016llx %016llx %d %x\n", (unsigned long long)db(xs2[i]), (unsigned long long)db(r), errno, FLAGS());
			RESET(); r = nearbyint(xs2[i]); printf("D nearbyint %016llx %016llx %d %x\n", (unsigned long long)db(xs2[i]), (unsigned long long)db(r), errno, FLAGS());
			RESET(); r = sqrt(xs2[i] < 0 ? -xs2[i] : xs2[i]); printf("D sqrt %016llx %016llx %d %x\n", (unsigned long long)db(xs2[i] < 0 ? -xs2[i] : xs2[i]), (unsigned long long)db(r), errno, FLAGS()); }
	  }
	  fesetround(FE_TONEAREST);
	  printf("V setround_invalid rc %d get %x\n", fesetround(0x1234), fegetround());
	  printf("V setround_neg rc %d get %x\n", fesetround(-1), fegetround());
	}

	/* fenv flag operations */
	{ static const int fl[] = { FE_INVALID, FE_DIVBYZERO, FE_OVERFLOW, FE_UNDERFLOW, FE_INEXACT };
	  static const char *fn2[] = { "invalid", "divbyzero", "overflow", "underflow", "inexact" };
	  for (int i = 0; i < 5; i++) {
		feclearexcept(FE_ALL_EXCEPT); int rc = feraiseexcept(fl[i]);
		printf("V raise %s rc %d test %x all %x\n", fn2[i], rc, fetestexcept(FE_ALL_EXCEPT), fetestexcept(fl[i]));
		fexcept_t ex = 0; int rc2 = fegetexceptflag(&ex, FE_ALL_EXCEPT);
		printf("V getflag %s rc %d ex %x\n", fn2[i], rc2, (unsigned)ex);
		feclearexcept(FE_ALL_EXCEPT); int rc3 = fesetexceptflag(&ex, fl[i]);
		printf("V setflag %s rc %d test %x\n", fn2[i], rc3, fetestexcept(FE_ALL_EXCEPT));
		feclearexcept(fl[i]);
		printf("V clear %s test %x\n", fn2[i], fetestexcept(FE_ALL_EXCEPT));
	  }
	  feclearexcept(FE_ALL_EXCEPT); feraiseexcept(FE_INEXACT | FE_OVERFLOW);
	  fenv_t env; int rc = fegetenv(&env);
	  printf("V getenv rc %d fpsr %016llx fpcr %016llx\n", rc, (unsigned long long)env.__fpsr, (unsigned long long)env.__fpcr);
	  feclearexcept(FE_ALL_EXCEPT); fesetround(FE_UPWARD); feraiseexcept(FE_INVALID);
	  rc = feupdateenv(&env);
	  printf("V updateenv rc %d test %x getround %x\n", rc, fetestexcept(FE_ALL_EXCEPT), fegetround());
	  feclearexcept(FE_ALL_EXCEPT); fesetround(FE_DOWNWARD); feraiseexcept(FE_INEXACT);
	  fenv_t held; rc = feholdexcept(&held);
	  printf("V holdexcept rc %d heldflags %016llx heldfpcr %016llx test %x getround %x\n", rc,
		 (unsigned long long)held.__fpsr, (unsigned long long)held.__fpcr, fetestexcept(FE_ALL_EXCEPT), fegetround());
	  rc = fesetenv(&held);
	  printf("V setenv_held rc %d test %x getround %x\n", rc, fetestexcept(FE_ALL_EXCEPT), fegetround());
	  rc = fesetenv(FE_DFL_ENV);
	  printf("V setenv_dfl rc %d test %x getround %x flt %d\n", rc, fetestexcept(FE_ALL_EXCEPT), fegetround(), __fegetfltrounds());
	  printf("V math_errhandling %d\n", __math_errhandling());
	}

	printf("C61-DONE\n");
	return 0;
}
