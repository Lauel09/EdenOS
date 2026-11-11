/*
 * <math.h> for ravynOS (x86_64), compatible with macOS's: same FP_* values,
 * classification as type-generic macros (compiler builtins, so nothing is
 * imported), math_errhandling via __math_errhandling(), and the macOS
 * extensions (__sincos_stret, __exp10, __sinpi ...).  Implemented by
 * libsystem_m (FreeBSD msun + Libraries/Libsystem/libsystem_m/apple_libm.c).
 */
#ifndef __MATH_H__
#define __MATH_H__
#ifndef _MATH_H_
#define _MATH_H_
#endif

#include <sys/cdefs.h>

__BEGIN_DECLS

#if !defined(__FLT_EVAL_METHOD__) || __FLT_EVAL_METHOD__ == 0
typedef float	float_t;
typedef double	double_t;
#elif __FLT_EVAL_METHOD__ == 1
typedef double	float_t;
typedef double	double_t;
#else
typedef long double float_t;
typedef long double double_t;
#endif

#define HUGE_VAL	__builtin_huge_val()
#define HUGE_VALF	__builtin_huge_valf()
#define HUGE_VALL	__builtin_huge_vall()
#define NAN		__builtin_nanf("0x7fc00000")
#define INFINITY	HUGE_VALF

#define FP_NAN		1
#define FP_INFINITE	2
#define FP_ZERO		3
#define FP_NORMAL	4
#define FP_SUBNORMAL	5
#define FP_SUPERNORMAL	6

#define FP_ILOGB0	(-2147483647 - 1)
#define FP_ILOGBNAN	(-2147483647 - 1)

#define MATH_ERRNO	1
#define MATH_ERREXCEPT	2
extern int __math_errhandling(void);
#define math_errhandling (__math_errhandling())

#define fpclassify(x)	__builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, \
			    FP_SUBNORMAL, FP_ZERO, (x))
#define isnormal(x)	__builtin_isnormal(x)
#define isfinite(x)	__builtin_isfinite(x)
#define isinf(x)	__builtin_isinf_sign(x) != 0
#define isnan(x)	__builtin_isnan(x)
#define signbit(x)	__builtin_signbit(x)

#define isgreater(x, y)		__builtin_isgreater((x), (y))
#define isgreaterequal(x, y)	__builtin_isgreaterequal((x), (y))
#define isless(x, y)		__builtin_isless((x), (y))
#define islessequal(x, y)	__builtin_islessequal((x), (y))
#define islessgreater(x, y)	__builtin_islessgreater((x), (y))
#define isunordered(x, y)	__builtin_isunordered((x), (y))

#define __MATH_DECL3(name) \
	extern float name##f(float); extern double name(double); \
	extern long double name##l(long double);
#define __MATH_DECL3_2(name) \
	extern float name##f(float, float); extern double name(double, double); \
	extern long double name##l(long double, long double);

__MATH_DECL3(acos) __MATH_DECL3(asin) __MATH_DECL3(atan) __MATH_DECL3_2(atan2)
__MATH_DECL3(cos) __MATH_DECL3(sin) __MATH_DECL3(tan)
__MATH_DECL3(acosh) __MATH_DECL3(asinh) __MATH_DECL3(atanh)
__MATH_DECL3(cosh) __MATH_DECL3(sinh) __MATH_DECL3(tanh)
__MATH_DECL3(exp) __MATH_DECL3(exp2) __MATH_DECL3(expm1)
__MATH_DECL3(log) __MATH_DECL3(log10) __MATH_DECL3(log2) __MATH_DECL3(log1p)
__MATH_DECL3(logb) __MATH_DECL3(fabs) __MATH_DECL3(cbrt) __MATH_DECL3(sqrt)
__MATH_DECL3_2(hypot) __MATH_DECL3_2(pow)
__MATH_DECL3(erf) __MATH_DECL3(erfc) __MATH_DECL3(lgamma) __MATH_DECL3(tgamma)
__MATH_DECL3(ceil) __MATH_DECL3(floor) __MATH_DECL3(nearbyint) __MATH_DECL3(rint)
__MATH_DECL3(round) __MATH_DECL3(trunc)
__MATH_DECL3_2(fmod) __MATH_DECL3_2(remainder) __MATH_DECL3_2(copysign)
__MATH_DECL3_2(nextafter) __MATH_DECL3_2(fdim) __MATH_DECL3_2(fmax) __MATH_DECL3_2(fmin)

extern float frexpf(float, int *); extern double frexp(double, int *);
extern long double frexpl(long double, int *);
extern int ilogbf(float); extern int ilogb(double); extern int ilogbl(long double);
extern float ldexpf(float, int); extern double ldexp(double, int);
extern long double ldexpl(long double, int);
extern float modff(float, float *); extern double modf(double, double *);
extern long double modfl(long double, long double *);
extern float scalbnf(float, int); extern double scalbn(double, int);
extern long double scalbnl(long double, int);
extern float scalblnf(float, long); extern double scalbln(double, long);
extern long double scalblnl(long double, long);
extern long lrintf(float); extern long lrint(double); extern long lrintl(long double);
extern long long llrintf(float); extern long long llrint(double);
extern long long llrintl(long double);
extern long lroundf(float); extern long lround(double); extern long lroundl(long double);
extern long long llroundf(float); extern long long llround(double);
extern long long llroundl(long double);
extern float remquof(float, float, int *); extern double remquo(double, double, int *);
extern long double remquol(long double, long double, int *);
extern float nanf(const char *); extern double nan(const char *);
extern long double nanl(const char *);
extern float nexttowardf(float, long double); extern double nexttoward(double, long double);
extern long double nexttowardl(long double, long double);
extern float fmaf(float, float, float); extern double fma(double, double, double);
extern long double fmal(long double, long double, long double);

/* macOS extensions */
extern float __exp10f(float); extern double __exp10(double);
extern float __cospif(float); extern double __cospi(double);
extern float __sinpif(float); extern double __sinpi(double);
extern float __tanpif(float); extern double __tanpi(double);
struct __float2 { float __sinval; float __cosval; };
struct __double2 { double __sinval; double __cosval; };
extern struct __float2 __sincosf_stret(float);
extern struct __double2 __sincos_stret(double);
extern struct __float2 __sincospif_stret(float);
extern struct __double2 __sincospi_stret(double);

#if !defined(_ANSI_SOURCE) && !defined(_POSIX_C_SOURCE) || defined(_DARWIN_C_SOURCE)
#define M_E		2.71828182845904523536028747135266250
#define M_LOG2E		1.44269504088896340735992468100189214
#define M_LOG10E	0.434294481903251827651128918916605082
#define M_LN2		0.693147180559945309417232121458176568
#define M_LN10		2.30258509299404568401799145468436421
#define M_PI		3.14159265358979323846264338327950288
#define M_PI_2		1.57079632679489661923132169163975144
#define M_PI_4		0.785398163397448309615660845819875721
#define M_1_PI		0.318309886183790671537767526745028724
#define M_2_PI		0.636619772367581343075535053490057448
#define M_2_SQRTPI	1.12837916709551257389615890312154517
#define M_SQRT2		1.41421356237309504880168872420969808
#define M_SQRT1_2	0.707106781186547524400844362104849039
#define MAXFLOAT	0x1.fffffep+127f
#define FP_SNAN		FP_NAN
#define FP_QNAN		FP_NAN
extern int signgam;
extern double j0(double); extern double j1(double); extern double jn(int, double);
extern double y0(double); extern double y1(double); extern double yn(int, double);
extern double scalb(double, double);
extern double gamma(double);
extern double drem(double, double);
extern int finite(double);
extern double significand(double);
#endif

__END_DECLS
#endif /* __MATH_H__ */
