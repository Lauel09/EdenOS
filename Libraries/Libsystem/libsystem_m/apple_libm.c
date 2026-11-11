/*
 * macOS-specific libsystem_m entry points, on top of FreeBSD msun.
 * Names and ABI follow macOS libm exports: the classification helpers that
 * <math.h> macros fall back to, __sincos_stret (struct return in xmm0/xmm1),
 * __exp10, and the __sinpi family.
 */
#include <math.h>
#include <fenv.h>
#include <float.h>

/* Do not let <math.h> macros rewrite these definitions. */
#undef isnan	/* msun s_isnan.c already exports isnan(double) */
#undef isinf
#undef isfinite
#undef isnormal
#undef signbit
#undef fpclassify

int __math_errhandling(void) { return MATH_ERREXCEPT; }

int __fpclassifyf(float x) { return __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, x); }
int __fpclassifyd(double x) { return __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, x); }
int __fpclassifyl(long double x) { return __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, x); }

/* msun's math.h maps these names to its static inlines; undo that here. */
#undef __isnan
#undef __isnanf
#undef __isnanl
#undef __isinf
#undef __isinff
#undef __isinfl
#undef __isfinite
#undef __isfinitef
#undef __isfinitel
#undef __isnormal
#undef __isnormalf
#undef __isnormall
#undef __signbit
#undef __signbitf
#undef __signbitl

/* msun already exports the float and long double __isnan/__isfinite/
 * __isnormal/__signbit helpers; add the macOS "d" (double) forms and
 * __isinf*, which msun leaves to libc. */
int __isnand(double x) { return __builtin_isnan(x); }
int __isfinited(double x) { return __builtin_isfinite(x); }
int __isnormald(double x) { return __builtin_isnormal(x); }
int __signbitd(double x) { return __builtin_signbit(x); }
int __isinfd(double x) { return __builtin_isinf(x); }
int __isinff(float x) { return __builtin_isinf(x); }
int __isinfl(long double x) { return __builtin_isinf(x); }

/* macOS also exports the <math.h> inline helpers by name (older binaries
 * call them); msun's math.h defines static inlines with these names, so the
 * exports use asm labels. */
#define INLINE_EXPORTS(sfx, T)						\
	int xinl_isnan##sfx(T) __asm__("___inline_isnan" #sfx);		\
	int xinl_isnan##sfx(T x) { return __builtin_isnan(x); }		\
	int xinl_isinf##sfx(T) __asm__("___inline_isinf" #sfx);		\
	int xinl_isinf##sfx(T x) { return __builtin_isinf(x); }		\
	int xinl_isfinite##sfx(T) __asm__("___inline_isfinite" #sfx);	\
	int xinl_isfinite##sfx(T x) { return __builtin_isfinite(x); }	\
	int xinl_isnormal##sfx(T) __asm__("___inline_isnormal" #sfx);	\
	int xinl_isnormal##sfx(T x) { return __builtin_isnormal(x); }	\
	int xinl_signbit##sfx(T) __asm__("___inline_signbit" #sfx);	\
	int xinl_signbit##sfx(T x) { return __builtin_signbit(x); }
INLINE_EXPORTS(f, float)
INLINE_EXPORTS(d, double)
INLINE_EXPORTS(l, long double)

int __fegetfltrounds(void)
{
	switch (fegetround()) {
	case FE_TONEAREST:	return 1;
	case FE_UPWARD:		return 2;
	case FE_DOWNWARD:	return 3;
	case FE_TOWARDZERO:	return 0;
	}
	return -1;
}

double __exp10(double x) { return pow(10.0, x); }
float __exp10f(float x) { return powf(10.0f, x); }

double __sinpi(double x) { return sinpi(x); }
float __sinpif(float x) { return sinpif(x); }
double __cospi(double x) { return cospi(x); }
float __cospif(float x) { return cospif(x); }
double __tanpi(double x) { return tanpi(x); }
float __tanpif(float x) { return tanpif(x); }

void __sincos(double x, double *s, double *c) { sincos(x, s, c); }
void __sincosf(float x, float *s, float *c) { sincosf(x, s, c); }
void __sincospi(double x, double *s, double *c) { *s = sinpi(x); *c = cospi(x); }
void __sincospif(float x, float *s, float *c) { *s = sinpif(x); *c = cospif(x); }

struct __double2 { double __sinval; double __cosval; };
struct __float2 { float __sinval; float __cosval; };

struct __double2 __sincos_stret(double x)
{
	struct __double2 r;
	sincos(x, &r.__sinval, &r.__cosval);
	return r;
}

struct __float2 __sincosf_stret(float x)
{
	struct __float2 r;
	sincosf(x, &r.__sinval, &r.__cosval);
	return r;
}

struct __double2 __sincospi_stret(double x)
{
	struct __double2 r = { sinpi(x), cospi(x) };
	return r;
}

struct __float2 __sincospif_stret(float x)
{
	struct __float2 r = { sinpif(x), cospif(x) };
	return r;
}

/* FreeBSD keeps these in libc, not msun. */
#undef fabs
double fabs(double x) { return __builtin_fabs(x); }	/* andpd, no call */
double ldexp(double x, int n) { return scalbn(x, n); }	/* FLT_RADIX == 2 */
int __isinf(double x) { return __builtin_isinf(x); }
int isinf(double x) { return __builtin_isinf(x); }	/* legacy export */

/*
 * ravynOS legacy ABI: the SDK's math.h before 2026-11-11 declared these
 * classification macros as double-argument functions, and binaries built
 * against it (libsystem_c, ICU, CoreFoundation, Foundation, /bin/sleep)
 * import them.  macOS has none of these except isinf; the current math.h
 * uses compiler builtins, so new code does not import them.
 */
#undef fpclassify
#undef isnan	/* msun s_isnan.c already exports isnan(double) */
#undef isfinite
#undef isnormal
#undef signbit
int fpclassify(double x) { return __fpclassifyd(x); }
int isfinite(double x) { return __builtin_isfinite(x); }
int isnormal(double x) { return __builtin_isnormal(x); }
int signbit(double x) { return __builtin_signbit(x); }
