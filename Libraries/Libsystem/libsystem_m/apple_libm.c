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

/* Classification by bit tests, not floating-point compares: macOS returns
 * flagless results for sNaN inputs (host probe tools/tests/C61-probe.c),
 * and its __isnormal is true for finite nonzero values including
 * denormals. */
#include <stdint.h>
#include <string.h>
static int c61_d_isnan(double x) { uint64_t u; memcpy(&u, &x, 8); return (u & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL && (u & 0x000fffffffffffffULL); }
static int c61_d_isinf(double x) { uint64_t u; memcpy(&u, &x, 8); return (u & 0x7fffffffffffffffULL) == 0x7ff0000000000000ULL; }
static int c61_d_isfinite(double x) { uint64_t u; memcpy(&u, &x, 8); return (u & 0x7ff0000000000000ULL) != 0x7ff0000000000000ULL; }
static int c61_d_isnormal(double x) { uint64_t u; memcpy(&u, &x, 8); return (u & 0x7fffffffffffffffULL) != 0 && (u & 0x7ff0000000000000ULL) != 0x7ff0000000000000ULL; }
static int c61_d_signbit(double x) { uint64_t u; memcpy(&u, &x, 8); return (int)(u >> 63); }
static int c61_f_isnan(float x) { uint32_t u; memcpy(&u, &x, 4); return (u & 0x7f800000U) == 0x7f800000U && (u & 0x007fffffU); }
static int c61_f_isinf(float x) { uint32_t u; memcpy(&u, &x, 4); return (u & 0x7fffffffU) == 0x7f800000U; }
static int c61_f_isfinite(float x) { uint32_t u; memcpy(&u, &x, 4); return (u & 0x7f800000U) != 0x7f800000U; }
static int c61_f_isnormal(float x) { uint32_t u; memcpy(&u, &x, 4); return (u & 0x7fffffffU) != 0 && (u & 0x7f800000U) != 0x7f800000U; }
static int c61_f_signbit(float x) { uint32_t u; memcpy(&u, &x, 4); return (int)(u >> 31); }
/* msun_compat.h renamed feraiseexcept to its private impl; use the public
 * (apple_fenv.c) one so FE_INVALID lands in the caller's FPSR. */
#undef feraiseexcept
int feraiseexcept(int);
static int c61_d_snan(double x) { uint64_t u; memcpy(&u, &x, 8); return (u & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL && (u & 0x000fffffffffffffULL) && !(u & 0x0008000000000000ULL); }
static int c61_f_snan(float x) { uint32_t u; memcpy(&u, &x, 4); return (u & 0x7f800000U) == 0x7f800000U && (u & 0x007fffffU) && !(u & 0x00400000U); }
/* macOS isinf raises FE_INVALID for sNaN inputs (it compares magnitudes);
 * bit-test classification must not (see helpers above). */
static int c61_d_isinf_raising(double x) { if (c61_d_snan(x)) feraiseexcept(FE_INVALID); return c61_d_isinf(x); }
static int c61_f_isinf_raising(float x) { if (c61_f_snan(x)) feraiseexcept(FE_INVALID); return c61_f_isinf(x); }
static int c61_l_isnan(long double x) {
#if defined(__arm64__)
	return c61_d_isnan((double)x);
#else
	return __builtin_isnan(x);
#endif
}
static int c61_l_isinf(long double x) {
#if defined(__arm64__)
	return c61_d_isinf_raising((double)x);
#else
	return __builtin_isinf(x);
#endif
}
static int c61_l_isfinite(long double x) {
#if defined(__arm64__)
	return c61_d_isfinite((double)x);
#else
	return __builtin_isfinite(x);
#endif
}
static int c61_l_isnormal(long double x) {
#if defined(__arm64__)
	return c61_d_isnormal((double)x);
#else
	return __builtin_isnormal(x);
#endif
}
static int c61_l_signbit(long double x) {
#if defined(__arm64__)
	return c61_d_signbit((double)x);
#else
	return __builtin_signbit(x);
#endif
}

/* Apple FP_* values (host SDK <math.h>: NAN 1, INFINITE 2, ZERO 3,
 * NORMAL 4, SUBNORMAL 5), not this SDK's. */
static int apple_fpclassify(int isnan_, int isinf_, int iszero, int isnormal_)
{
	if (isnan_) return 1;
	if (isinf_) return 2;
	if (iszero) return 3;
	return isnormal_ ? 4 : 5;
}
static int c61_d_truenormal(double x) { uint64_t u; memcpy(&u, &x, 8); uint64_t e = (u >> 52) & 0x7ff; return e != 0 && e != 0x7ff; }
static int c61_f_truenormal(float x) { uint32_t u; memcpy(&u, &x, 4); uint32_t e = (u >> 23) & 0xff; return e != 0 && e != 0xff; }
int __fpclassifyf(float x) { uint32_t u; memcpy(&u, &x, 4); return apple_fpclassify(c61_f_isnan(x), c61_f_isinf(x), (u & 0x7fffffffU) == 0, c61_f_truenormal(x)); }
int __fpclassifyd(double x) { uint64_t u; memcpy(&u, &x, 8); return apple_fpclassify(c61_d_isnan(x), c61_d_isinf(x), (u & 0x7fffffffffffffffULL) == 0, c61_d_truenormal(x)); }
int __fpclassifyl(long double x) {
#if defined(__arm64__)
	return __fpclassifyd((double)x);
#else
	return apple_fpclassify(__builtin_isnan(x), __builtin_isinf(x), x == 0.0L, __builtin_isnormal(x));
#endif
}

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
int __isnand(double x) { return c61_d_isnan(x); }
int __isfinited(double x) { return c61_d_isfinite(x); }
int __isnormald(double x) { return c61_d_isnormal(x); }
int __signbitd(double x) { return c61_d_signbit(x); }
int __isinfd(double x) { return c61_d_isinf_raising(x); }
int __isinff(float x) { return c61_f_isinf_raising(x); }
int __isinfl(long double x) { return c61_l_isinf(x); }

/* macOS also exports the <math.h> inline helpers by name (older binaries
 * call them); msun's math.h defines static inlines with these names, so the
 * exports use asm labels. */
#define INLINE_EXPORTS(sfx, T, ISNAN, ISINF, ISFINITE, ISNORMAL, SIGNBIT)	\
	int xinl_isnan##sfx(T) __asm__("___inline_isnan" #sfx);		\
	int xinl_isnan##sfx(T x) { return ISNAN(x); }			\
	int xinl_isinf##sfx(T) __asm__("___inline_isinf" #sfx);		\
	int xinl_isinf##sfx(T x) { return ISINF(x); }			\
	int xinl_isfinite##sfx(T) __asm__("___inline_isfinite" #sfx);	\
	int xinl_isfinite##sfx(T x) { return ISFINITE(x); }		\
	int xinl_isnormal##sfx(T) __asm__("___inline_isnormal" #sfx);	\
	int xinl_isnormal##sfx(T x) { return ISNORMAL(x); }		\
	int xinl_signbit##sfx(T) __asm__("___inline_signbit" #sfx);	\
	int xinl_signbit##sfx(T x) { return SIGNBIT(x); }
INLINE_EXPORTS(f, float, c61_f_isnan, c61_f_isinf_raising, c61_f_isfinite, c61_f_isnormal, c61_f_signbit)
INLINE_EXPORTS(d, double, c61_d_isnan, c61_d_isinf_raising, c61_d_isfinite, c61_d_isnormal, c61_d_signbit)
INLINE_EXPORTS(l, long double, c61_l_isnan, c61_l_isinf, c61_l_isfinite, c61_l_isnormal, c61_l_signbit)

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
int __isinf(double x) { return c61_d_isinf_raising(x); }
int isinf(double x) { return c61_d_isinf_raising(x); }	/* legacy export */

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
int isfinite(double x) { return c61_d_isfinite(x); }
int isnormal(double x) { return c61_d_isnormal(x); }
int signbit(double x) { return c61_d_signbit(x); }
