/* SPDX-License-Identifier: MPL-2.0 */
/*
 * macOS arm64 behavior fixes on top of FreeBSD msun, measured against the
 * host (tools/tests/C85-probe.c golden, host probes in the C85 report):
 * - scalb: exponent is trunc(y) saturated to int range and a non-integer
 *   finite y raises FE_INEXACT; NaN operands pass through quieted
 *   (FE_INVALID only for sNaN). msun returns NaN for non-integers.
 * - y0/y1/yn: x==0 returns -Inf and x<0 returns NaN, both flagless;
 *   msun raises FE_DIVBYZERO/FE_INVALID. Drop only newly raised bits.
 * - tgamma/tgammal: finite overflow to Inf raises FE_OVERFLOW|FE_INEXACT
 *   and drops the msun FE_DIVBYZERO leak (as tgammaf in c61_libm.c).
 * - llrint/lrint (+f): NaN returns INT64_MIN with FE_INVALID (msun
 *   fcvt path returns 0). llround/lround (+f): same NaN rule, plus
 *   FE_INEXACT when the rounded result differs from the input.
 * - nexttoward/nexttowardf: a qNaN operand returns that operand
 *   flagless; other NaN cases follow nextafter.
 * - fma/fmaf/fmal: hardware FMADD (msun software fma raises FE_INEXACT
 *   even when the exact result is representable).
 * - complex: Apple signed-zero branches (ccos y==0: im=-x*y; csin y==0:
 *   im=y; ccosh x==0: im=x*y; csinh x==0: re=x; cexp y==0: im=+0),
 *   overflow-branch FE_INVALID leaks (|component| > ~1419.6 with a zero
 *   cofactor), ctan/ctanh vanishing component = copysign(0,sin(2*other))
 *   for |other| >= 19.5, catan/catanh FE_INVALID/FE_OVERFLOW/FE_DIVBYZERO
 *   for infinite or square-overflowing components, and cpow special
 *   cases from the host grid (magnitude/angle overflow taxonomy).
 * arm64 only (long double is double there); empty on x86_64.
 */
#if defined(__arm64__)
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
#include <complex.h>
#include "fenv.h"

#undef fegetenv
#undef feholdexcept
#undef fesetexceptflag
#undef feraiseexcept
#undef feupdateenv
#undef feenableexcept
#undef fegetround
#undef fesetround
#undef feclearexcept
#undef fegetexceptflag
#undef fetestexcept
#undef fesetenv
#undef fegetexcept
int feclearexcept(int);
int feraiseexcept(int);
int fetestexcept(int);

#undef scalb
#undef y0
#undef y1
#undef yn
#undef tgamma
#undef tgammal
#undef llrint
#undef lrint
#undef llround
#undef lround
#undef llrintf
#undef lrintf
#undef llroundf
#undef lroundf
#undef nexttoward
#undef nexttowardl
#undef nexttowardf
#undef nextafter
#undef nextafterf
#undef nextafterl
#undef lroundl
#undef llroundl
#undef csqrt
#undef csqrtf
#undef csqrtl
#undef fdiml
#undef catan
#undef catanh
#undef catanf
#undef catanhf
#undef cacosl
#undef cacosh
#undef casinl
#undef casinhl
#undef ccos
#undef csin
#undef ccosh
#undef csinh
#undef csinhf
#undef cexp
#undef ctan
#undef ctanh
#undef ctanf
#undef ctanhf
#undef cpow
#undef cpowf
#undef fma
#undef fmaf
#undef fmal

double ___c85_scalb_impl(double, double);
double ___c85_y0_impl(double);
double ___c85_y1_impl(double);
double ___c85_yn_impl(int, double);
double ___c85_tgamma_impl(double);
long long ___c85_llrint_impl(double);
long ___c85_lrint_impl(double);
long long ___c85_llround_impl(double);
long ___c85_lround_impl(double);
long long ___c85_llrintf_impl(float);
long ___c85_lrintf_impl(float);
long long ___c85_llroundf_impl(float);
long ___c85_lroundf_impl(float);
double complex ___c85_csqrt_impl(double complex);
double fdim(double, double);
long double ___c85_fdiml_impl(long double, long double);
double complex ___c85_catan_impl(double complex);
double complex ___c85_catanh_impl(double complex);
float complex ___c85_catanf_impl(float complex);
float complex ___c85_catanhf_impl(float complex);
double ___c85_nextafter_impl(double, double);
float ___c85_nextafterf_impl(float, float);
double complex ___c85_ccos_impl(double complex);
double complex ___c85_csin_impl(double complex);
double complex ___c85_ccosh_impl(double complex);
double complex ___c85_csinh_impl(double complex);
float complex ___c85_csinhf_impl(float complex);
double complex ___c85_cexp_impl(double complex);
double complex ___c85_ctan_impl(double complex);
double complex ___c85_ctanh_impl(double complex);
float complex ___c85_ctanf_impl(float complex);
double complex ___c85_cpow_impl(double complex, double complex);
float complex ___c85_cpowf_impl(float complex, float complex);
double ___c85_fma_impl(double, double, double);
float ___c85_fmaf_impl(float, float, float);

static uint64_t dbits(double x) { uint64_t u; memcpy(&u, &x, 8); return u; }
static double dfrom(uint64_t u) { double x; memcpy(&x, &u, 8); return x; }
static uint32_t fbits(float x) { uint32_t u; memcpy(&u, &x, 4); return u; }
static float ffrom(uint32_t u) { float x; memcpy(&x, &u, 4); return x; }
static int dis_snan(double x) { uint64_t u = dbits(x); return (u & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL && (u & 0x000fffffffffffffULL) && !(u & 0x0008000000000000ULL); }
static int fis_snan(float x) { uint32_t u = fbits(x); return (u & 0x7f800000U) == 0x7f800000U && (u & 0x007fffffU) && !(u & 0x00400000U); }
static int d_isnanb(double x) { uint64_t u = dbits(x); return (u & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL && (u & 0x000fffffffffffffULL); }
static int f_isnanb(float x) { uint32_t u = fbits(x); return (u & 0x7f800000U) == 0x7f800000U && (u & 0x007fffffU); }
static int d_isinfb(double x) { return (dbits(x) & 0x7fffffffffffffffULL) == 0x7ff0000000000000ULL; }
static int f_isinfb(float x) { return (fbits(x) & 0x7fffffffU) == 0x7f800000U; }
static double dquiet(double x) { return dfrom(dbits(x) | 0x0008000000000000ULL); }
static float fquiet(float x) { return ffrom(fbits(x) | 0x00400000U); }
static void drop_new(int before, int bit)
{
	if (!(before & bit) && (fetestexcept(FE_ALL_EXCEPT) & bit))
		feclearexcept(bit);
}

double scalb(double x, double y)
{
	if (d_isnanb(x) && d_isnanb(y)) { feraiseexcept(FE_INVALID); return dquiet(y); }
	if (d_isnanb(y)) { if (dis_snan(y)) feraiseexcept(FE_INVALID); return dquiet(y); }
	if (d_isnanb(x)) { if (dis_snan(x)) feraiseexcept(FE_INVALID); return dquiet(x); }
	double ty = __builtin_trunc(y);
	int n = ty > (double)INT_MAX ? INT_MAX : ty < (double)INT_MIN ? INT_MIN : (int)ty;
	double r = scalbn(x, n);
	if (__builtin_isfinite(y) && y != ty)
		feraiseexcept(FE_INEXACT);
	return r;
}

static double ywrap(double x, double r, int before, int drop_neginf)
{
	if (x == 0.0)
		drop_new(before, FE_DIVBYZERO);
	else if (x < 0.0 && !d_isnanb(x) && (__builtin_isfinite(x) || drop_neginf))
		drop_new(before, FE_INVALID);
	return r;
}
double y0(double x) { int b = fetestexcept(FE_ALL_EXCEPT); return ywrap(x, ___c85_y0_impl(x), b, 0); }
double y1(double x) { int b = fetestexcept(FE_ALL_EXCEPT); return ywrap(x, ___c85_y1_impl(x), b, 0); }
double yn(int n, double x) { int b = fetestexcept(FE_ALL_EXCEPT); return ywrap(x, ___c85_yn_impl(n, x), b, 1); }

double tgamma(double x)
{
	int before = fetestexcept(FE_ALL_EXCEPT);
	double r = ___c85_tgamma_impl(x);
	if (d_isinfb(r) && __builtin_isfinite(x) && x != 0.0 && !(x < 0.0 && x == __builtin_trunc(x))) {
		if (!(before & FE_DIVBYZERO))
			feclearexcept(FE_DIVBYZERO);
		feraiseexcept(FE_OVERFLOW | FE_INEXACT);
	}
	return r;
}
__strong_reference(tgamma, tgammal);

long long llrint(double x)
{
	if (d_isnanb(x)) { feraiseexcept(FE_INVALID); return INT64_MIN; }
	return ___c85_llrint_impl(x);
}
long lrint(double x)
{
	if (d_isnanb(x)) { feraiseexcept(FE_INVALID); return INT64_MIN; }
	return ___c85_lrint_impl(x);
}
long long llround(double x)
{
	if (d_isnanb(x)) { feraiseexcept(FE_INVALID); return INT64_MIN; }
	long long r = ___c85_llround_impl(x);
	if (__builtin_isfinite(x) && x > -9223372036854775808.0 && x < 9223372036854775808.0 && x != __builtin_trunc(x))
		feraiseexcept(FE_INEXACT);
	return r;
}
long lround(double x)
{
	if (d_isnanb(x)) { feraiseexcept(FE_INVALID); return INT64_MIN; }
	long r = ___c85_lround_impl(x);
	if (__builtin_isfinite(x) && x > -9223372036854775808.0 && x < 9223372036854775808.0 && x != __builtin_trunc(x))
		feraiseexcept(FE_INEXACT);
	return r;
}
long long llrintf(float x)
{
	if (f_isnanb(x)) { feraiseexcept(FE_INVALID); return INT64_MIN; }
	return ___c85_llrintf_impl(x);
}
long lrintf(float x)
{
	if (f_isnanb(x)) { feraiseexcept(FE_INVALID); return INT64_MIN; }
	return ___c85_lrintf_impl(x);
}
long long llroundf(float x)
{
	if (f_isnanb(x)) { feraiseexcept(FE_INVALID); return INT64_MIN; }
	long long r = ___c85_llroundf_impl(x);
	if (__builtin_isfinite(x) && x != __builtin_truncf(x))
		feraiseexcept(FE_INEXACT);
	return r;
}
long lroundf(float x)
{
	if (f_isnanb(x)) { feraiseexcept(FE_INVALID); return INT64_MIN; }
	long r = ___c85_lroundf_impl(x);
	if (__builtin_isfinite(x) && x != __builtin_truncf(x))
		feraiseexcept(FE_INEXACT);
	return r;
}

double nextafter(double x, double y) { return ___c85_nextafter_impl(x, y); }
__strong_reference(nextafter, nextafterl);
double nexttoward(double x, long double y)
{
	double dy = (double)y;
	if (d_isnanb(x)) {
		if (dis_snan(x)) feraiseexcept(FE_INVALID);
		else return x;
	}
	if (d_isnanb(dy) && !dis_snan(dy))
		return dy;
	return ___c85_nextafter_impl(x, dy);
}
long double nexttowardl(long double x, long double y)
{
	double dx = (double)x, dy = (double)y;
	if (d_isnanb(dx) && !dis_snan(dx)) {
		if (dis_snan(dy)) feraiseexcept(FE_INVALID);
		return x;
	}
	if (d_isnanb(dy) && !dis_snan(dy)) {
		if (dis_snan(dx)) feraiseexcept(FE_INVALID);
		return (long double)dy;
	}
	return (long double)___c85_nextafter_impl(dx, dy);
}
float nextafterf(float x, float y) { return ___c85_nextafterf_impl(x, y); }
float nexttowardf(float x, long double y)
{
	float fy = (float)y;
	if (f_isnanb(x) && !fis_snan(x))
		return x;
	if (f_isnanb(fy) && !fis_snan(fy)) {
		if (fis_snan(x)) feraiseexcept(FE_INVALID);
		return fy;
	}
	return ___c85_nextafterf_impl(x, fy);
}

double fma(double x, double y, double z) { return __builtin_fma(x, y, z); }
float fmaf(float x, float y, float z) { return __builtin_fmaf(x, y, z); }
long double fmal(long double x, long double y, long double z)
{
	return (long double)__builtin_fma((double)x, (double)y, (double)z);
}
/* Apple csqrt takes the vanishing component from sqrt((hypot-|x|)/2):
 * when hypot(x,y) == |x| that component is exactly zero, where msun's
 * division form leaves a denormal residual. */
double complex csqrt(double complex z)
{
	double complex r = ___c85_csqrt_impl(z);
	double a = __builtin_creal(z), b = __builtin_cimag(z);
	double t = __builtin_hypot(a, b);
	double ry = __builtin_cimag(r), rx = __builtin_creal(r);
	int ry_den = ry != 0.0 && (dbits(ry) & 0x7ff0000000000000ULL) == 0;
	int rx_den = rx != 0.0 && (dbits(rx) & 0x7ff0000000000000ULL) == 0;
	if (a >= 0.0 && t == a && ry_den)
		r = CMPLX(rx, __builtin_copysign(0.0, b));
	else if (a < 0.0 && t == -a && rx_den)
		r = CMPLX(__builtin_copysign(0.0, b), ry);
	return r;
}
__strong_reference(csqrt, csqrtl);

long double fdiml(long double x, long double y) { return (long double)fdim((double)x, (double)y); }

static double dabsq(double x) { return dfrom(dbits(x) & 0x7fffffffffffffffULL); }
static double dnegq(double x) { return dfrom((dbits(x) | 0x0008000000000000ULL) ^ 0x8000000000000000ULL); }
static float fabsq(float x) { return ffrom(fbits(x) & 0x7fffffffU); }
static float fnegq(float x) { return ffrom((fbits(x) | 0x00400000U) ^ 0x80000000U); }
static const double C85_PI2 = 0x1.921fb54442d18p+0;
static const double C85_PI4 = 0x1.921fb54442d18p-1;
#define C85_OVFL2 1454.916015625
#define C85_SQMAX 0x1p512
#define C85_HALFMAX 8.98846567431158e307

double complex catan(double complex z)
{
	double x = __builtin_creal(z), y = __builtin_cimag(z);
	if (x == 0.0 && (__builtin_fabs(y) == 1.0)) {
		feraiseexcept(FE_DIVBYZERO | FE_INEXACT);
		return CMPLX(__builtin_copysign(C85_PI4, x), __builtin_copysign(INFINITY, y));
	}
	if (d_isnanb(y) && (__builtin_isinf(x) || __builtin_fabs(x) > C85_SQMAX)) {
		if (dis_snan(y)) feraiseexcept(FE_INVALID);
		return CMPLX(__builtin_copysign(C85_PI2, x), dquiet(y));
	}
	if (d_isnanb(x) && y == 0.0) {
		if (dis_snan(x)) feraiseexcept(FE_INVALID);
		return CMPLX(dnegq(x), dfrom((dbits(x) | 0x0008000000000000ULL) | 0x8000000000000000ULL));
	}
	if (d_isnanb(x) && (__builtin_isinf(y) || __builtin_fabs(y) > C85_SQMAX)) {
		if (dis_snan(x)) feraiseexcept(FE_INVALID);
		double re = C85_PI2;
		uint64_t u; memcpy(&u, &re, 8);
		u ^= (__builtin_signbit(x) ^ __builtin_signbit(y) ^ 1) ? 0x8000000000000000ULL : 0;
		memcpy(&re, &u, 8);
		return CMPLX(re, dquiet(x));
	}
	int before = fetestexcept(FE_ALL_EXCEPT);
	double complex r = ___c85_catan_impl(z);
	if (__builtin_isinf(y))
		feraiseexcept(FE_INVALID);
	else if (__builtin_isfinite(x) && __builtin_isfinite(y)) {
		if (x == 0.0 && __builtin_fabs(y) > C85_HALFMAX)
			feraiseexcept(FE_INVALID | FE_DIVBYZERO);
		else if (y == 0.0 && __builtin_fabs(x) > C85_HALFMAX)
			feraiseexcept(FE_DIVBYZERO);
		else if (x != 0.0 && y != 0.0 && (__builtin_fabs(x) > C85_HALFMAX || __builtin_fabs(y) > C85_HALFMAX)) {
			drop_new(before, FE_DIVBYZERO);
			feraiseexcept(FE_OVERFLOW);
		}
	}
	return r;
}
__strong_reference(catan, catanl);

double complex catanh(double complex z)
{
	double x = __builtin_creal(z), y = __builtin_cimag(z);
	if (x == 0.0 && d_isnanb(y)) {
		if (dis_snan(y)) feraiseexcept(FE_INVALID);
		return CMPLX(dquiet(dabsq(y)), dnegq(y));
	}
	if (d_isnanb(y) && (__builtin_isinf(x) || __builtin_fabs(x) > C85_SQMAX)) {
		if (dis_snan(y)) feraiseexcept(FE_INVALID);
		return CMPLX(dnegq(y), __builtin_copysign(C85_PI2, y));
	}
	if (d_isnanb(x) && (__builtin_isinf(y) || __builtin_fabs(y) > C85_SQMAX)) {
		if (dis_snan(x)) feraiseexcept(FE_INVALID);
		return CMPLX(dquiet(x), __builtin_copysign(C85_PI2, y));
	}
	if (__builtin_fabs(x) == 1.0 && y == 0.0) {
		feraiseexcept(FE_DIVBYZERO | FE_INEXACT);
		return CMPLX(__builtin_copysign(INFINITY, x), __builtin_copysign(C85_PI4, y));
	}
	int before = fetestexcept(FE_ALL_EXCEPT);
	double complex r = ___c85_catanh_impl(z);
	if (__builtin_isinf(x) && !d_isnanb(y))
		feraiseexcept(FE_INVALID);
	else if (__builtin_isfinite(x) && __builtin_isfinite(y)) {
		if (x == 0.0 && __builtin_fabs(y) > C85_HALFMAX)
			feraiseexcept(FE_DIVBYZERO);
		else if (y == 0.0 && __builtin_fabs(x) > C85_HALFMAX)
			feraiseexcept(FE_INVALID | FE_DIVBYZERO);
		else if (x != 0.0 && y != 0.0 && __builtin_fabs(x) > 355.0 && __builtin_fabs(y) > C85_HALFMAX) {
			drop_new(before, FE_DIVBYZERO);
			feraiseexcept(FE_OVERFLOW);
		}
	}
	return r;
}
__strong_reference(catanh, catanhl);
__strong_reference(cacos, cacosl);
__strong_reference(cacosh, cacoshl);
__strong_reference(casin, casinl);
__strong_reference(casinh, casinhl);

float complex catanf(float complex z)
{
	float x = __builtin_crealf(z), y = __builtin_cimagf(z);
	if (x == 0.0f && __builtin_fabsf(y) == 1.0f) {
		feraiseexcept(FE_DIVBYZERO | FE_INEXACT);
		return CMPLXF(__builtin_copysignf(ffrom(0x3f490fdbU), x), __builtin_copysignf(INFINITY, y));
	}
	if (f_isnanb(y) && (__builtin_isinf(x) || __builtin_fabsf(x) > 0x1p64f)) {
		if (fis_snan(y)) feraiseexcept(FE_INVALID);
		return CMPLXF(__builtin_copysignf(ffrom(0x3fc90fdbU), x), fquiet(y));
	}
	if (f_isnanb(x) && (__builtin_isinf(y) || __builtin_fabsf(y) > 0x1p64f)) {
		if (fis_snan(x)) feraiseexcept(FE_INVALID);
		float re = __builtin_copysignf(ffrom(0x3fc90fdbU), x);
		if (!__builtin_signbitf(y)) re = -re;
		return CMPLXF(re, fquiet(x));
	}
	if (f_isnanb(x) && y == 0.0f) {
		if (fis_snan(x)) feraiseexcept(FE_INVALID);
		return CMPLXF(fnegq(x), ffrom((fbits(x) | 0x00400000U) | 0x80000000U));
	}
	int before = fetestexcept(FE_ALL_EXCEPT);
	float complex r = ___c85_catanf_impl(z);
	if (__builtin_isinf(y))
		feraiseexcept(FE_INVALID);
	else if (__builtin_isfinite(x) && __builtin_isfinite(y)) {
		if (x == 0.0f && __builtin_fabsf(y) > 1.7014118e38f)
			feraiseexcept(FE_INVALID | FE_DIVBYZERO);
		else if (y == 0.0f && __builtin_fabsf(x) > 1.7014118e38f)
			feraiseexcept(FE_DIVBYZERO);
		else if (x != 0.0f && y != 0.0f && (__builtin_fabsf(x) > 1.7014118e38f || __builtin_fabsf(y) > 1.7014118e38f)) {
			drop_new(before, FE_DIVBYZERO);
			feraiseexcept(FE_OVERFLOW);
		}
	}
	return r;
}

float complex catanhf(float complex z)
{
	float x = __builtin_crealf(z), y = __builtin_cimagf(z);
	if (x == 0.0f && f_isnanb(y)) {
		if (fis_snan(y)) feraiseexcept(FE_INVALID);
		return CMPLXF(fquiet(fabsq(y)), fnegq(y));
	}
	if (f_isnanb(y) && (__builtin_isinf(x) || __builtin_fabsf(x) > 0x1p64f)) {
		if (fis_snan(y)) feraiseexcept(FE_INVALID);
		return CMPLXF(fnegq(y), __builtin_copysignf(ffrom(0x3fc90fdbU), y));
	}
	if (f_isnanb(x) && (__builtin_isinf(y) || __builtin_fabsf(y) > 0x1p64f)) {
		if (fis_snan(x)) feraiseexcept(FE_INVALID);
		return CMPLXF(fquiet(x), __builtin_copysignf(ffrom(0x3fc90fdbU), y));
	}
	int before = fetestexcept(FE_ALL_EXCEPT);
	float complex r = ___c85_catanhf_impl(z);
	if (__builtin_isinf(x) && !f_isnanb(y)) {
		if (__builtin_isfinite(y))
			r = CMPLXF(__builtin_copysignf(0.0f, x), __builtin_copysignf(ffrom(0x3fc90fdbU), y));
		feraiseexcept(FE_INVALID);
	} else if (__builtin_isfinite(x) && __builtin_isfinite(y)) {
		if (x == 0.0f && __builtin_fabsf(y) > 1.7014118e38f)
			feraiseexcept(FE_DIVBYZERO);
		else if (y == 0.0f && __builtin_fabsf(x) > 1.7014118e38f)
			feraiseexcept(FE_INVALID | FE_DIVBYZERO);
		else if (x != 0.0f && y != 0.0f && (__builtin_fabsf(x) > 1.7014118e38f || __builtin_fabsf(y) > 1.7014118e38f)) {
			drop_new(before, FE_DIVBYZERO);
			feraiseexcept(FE_OVERFLOW);
		}
	}
	return r;
}
__strong_reference(catanhf, catanhfl);
__strong_reference(ctanhf, ctanhfl);
__strong_reference(csinhf, csinhfl);
__strong_reference(cpowf, cpowfl);

double complex ccos(double complex z)
{
	double x = __builtin_creal(z), y = __builtin_cimag(z);
	double complex r = ___c85_ccos_impl(z);
	if (y == 0.0 && __builtin_isfinite(x))
		return CMPLX(__builtin_creal(r), -x * y);
	if (x == 0.0 && d_isnanb(y))
		return CMPLX(__builtin_creal(r), x);
	if (x == 0.0 && __builtin_isfinite(y) && __builtin_fabs(y) > C85_OVFL2)
		feraiseexcept(FE_INVALID);
	return r;
}

double complex csin(double complex z)
{
	double x = __builtin_creal(z), y = __builtin_cimag(z);
	double complex r = ___c85_csin_impl(z);
	if (y == 0.0 && __builtin_isfinite(x))
		return CMPLX(__builtin_creal(r), y);
	if (x == 0.0 && __builtin_isfinite(y) && __builtin_fabs(y) > C85_OVFL2)
		feraiseexcept(FE_INVALID);
	return r;
}

double complex ccosh(double complex z)
{
	double x = __builtin_creal(z), y = __builtin_cimag(z);
	double complex r = ___c85_ccosh_impl(z);
	if (x == 0.0 && __builtin_isfinite(y))
		return CMPLX(__builtin_creal(r), x * y);
	if (y == 0.0 && d_isnanb(x))
		return CMPLX(__builtin_creal(r), __builtin_copysign(0.0, y));
	if (y == 0.0 && __builtin_isfinite(x) && __builtin_fabs(x) > C85_OVFL2)
		feraiseexcept(FE_INVALID);
	return r;
}

double complex csinh(double complex z)
{
	double x = __builtin_creal(z), y = __builtin_cimag(z);
	double complex r = ___c85_csinh_impl(z);
	if (x == 0.0 && __builtin_isfinite(y))
		return CMPLX(x, __builtin_cimag(r));
	if (y == 0.0 && __builtin_isfinite(x) && __builtin_fabs(x) > C85_OVFL2)
		feraiseexcept(FE_INVALID);
	return r;
}

float complex csinhf(float complex z)
{
	float x = __builtin_crealf(z), y = __builtin_cimagf(z);
	float complex r = ___c85_csinhf_impl(z);
	if (x == 0.0f && __builtin_isfinite(y))
		return CMPLXF(x, __builtin_cimagf(r));
	return r;
}

double complex cexp(double complex z)
{
	double x = __builtin_creal(z), y = __builtin_cimag(z);
	if (x == INFINITY && y == -INFINITY) {
		feraiseexcept(FE_INVALID);
		return CMPLX(NAN, NAN);
	}
	double complex r = ___c85_cexp_impl(z);
	if (y == 0.0 && !d_isnanb(x))
		return CMPLX(__builtin_creal(r), 0.0);
	return r;
}
__strong_reference(cexp, cexpl);

double complex ctan(double complex z)
{
	double x = __builtin_creal(z), y = __builtin_cimag(z);
	if ((d_isnanb(x) || __builtin_isinf(x)) && __builtin_isfinite(y)) {
		if (dis_snan(x)) feraiseexcept(FE_INVALID);
		double re = d_isnanb(x) ? dquiet(x) : NAN;
		double im = d_isnanb(x) ? __builtin_copysign(dquiet(x), y) : __builtin_copysign(NAN, y);
		return CMPLX(re, im);
	}
	double complex r = ___c85_ctan_impl(z);
	if (__builtin_isfinite(x) && __builtin_fabs(y) >= 19.5)
		r = CMPLX(__builtin_copysign(0.0, __builtin_sin(2 * x)), __builtin_cimag(r));
	return r;
}

double complex ctanh(double complex z)
{
	double x = __builtin_creal(z), y = __builtin_cimag(z);
	if (x == 0.0 && (__builtin_isinf(y) || d_isnanb(y))) {
		if (dis_snan(y)) feraiseexcept(FE_INVALID);
		double re = d_isnanb(y) ? __builtin_copysign(dquiet(y), x) : __builtin_copysign(NAN, x);
		double im = d_isnanb(y) ? dquiet(y) : NAN;
		return CMPLX(re, im);
	}
	double complex r = ___c85_ctanh_impl(z);
	if (__builtin_isfinite(y) && __builtin_fabs(x) >= 19.5)
		r = CMPLX(__builtin_creal(r), __builtin_copysign(0.0, __builtin_sin(2 * y)));
	return r;
}

float complex ctanf(float complex z)
{
	float x = __builtin_crealf(z), y = __builtin_cimagf(z);
	if ((f_isnanb(x) || __builtin_isinf(x)) && __builtin_isfinite(y)) {
		if (fis_snan(x)) feraiseexcept(FE_INVALID);
		float re = f_isnanb(x) ? fquiet(x) : NAN;
		float im = f_isnanb(x) ? __builtin_copysignf(fquiet(x), y) : __builtin_copysignf(NAN, y);
		return CMPLXF(re, im);
	}
	float complex r = ___c85_ctanf_impl(z);
	if (__builtin_isfinite(x) && __builtin_fabsf(y) >= 19.5f)
		r = CMPLXF(__builtin_copysignf(0.0f, __builtin_sinf(2 * x)), __builtin_cimagf(r));
	return r;
}

double complex cpow(double complex z, double complex w)
{
	double x = __builtin_creal(z), y = __builtin_cimag(z);
	double u = __builtin_creal(w), v = __builtin_cimag(w);
	if (x == 1.0 && y == 0.0) {
		if (__builtin_isinf(u) || __builtin_isinf(v) || dis_snan(u) || dis_snan(v))
			feraiseexcept(FE_INVALID);
		if (__builtin_isinf(u) || __builtin_isinf(v))
			return CMPLX(NAN, NAN);
		return CMPLX(1.0, 0.0);
	}
	if (x == 0.0 && y == 0.0 && u == 0.0 && v == 0.0) {
		feraiseexcept(FE_INVALID | FE_DIVBYZERO);
		return CMPLX(NAN, NAN);
	}
	double a = __builtin_hypot(x, y);
	int special = __builtin_isinf(u) || __builtin_isinf(v) || d_isnanb(u) || d_isnanb(v) ||
	    __builtin_isinf(a) || a == 0.0 || d_isnanb(a);
	double ln = __builtin_log(a);
	double b = __builtin_atan2(y, x);
	double primary = u * ln;
	double tre = primary - v * b;
	double tim = u * b + v * ln;
	if (!special && !__builtin_isinf(tre) && !__builtin_isinf(tim) && !d_isnanb(tre) && !d_isnanb(tim))
		return ___c85_cpow_impl(z, w);
	if (primary == INFINITY || tre == INFINITY) {
		if (tim == INFINITY || d_isnanb(tim)) {
			feraiseexcept(FE_INVALID);
			return CMPLX(INFINITY, NAN);
		}
		if (tim == -INFINITY) {
			feraiseexcept(FE_INVALID);
			return CMPLX(NAN, NAN);
		}
		return ___c85_cpow_impl(z, w);
	}
	if (primary == -INFINITY || tre == -INFINITY) {
		if (d_isnanb(tim)) {
			feraiseexcept(FE_INVALID);
			return CMPLX(0.0, 0.0);
		}
		if (__builtin_isinf(tim))
			return CMPLX(0.0, __builtin_copysign(0.0, tim));
		return ___c85_cpow_impl(z, w);
	}
	if (d_isnanb(tre))
		return CMPLX(NAN, __builtin_copysign(NAN, tim));
	if (__builtin_isinf(tim)) {
		double mag = __builtin_exp(tre);
		if (__builtin_isinf(mag)) {
			if (tim > 0) {
				feraiseexcept(FE_INVALID);
				return CMPLX(INFINITY, NAN);
			}
			feraiseexcept(FE_INVALID);
			return CMPLX(NAN, NAN);
		}
		if (mag == 0.0)
			return CMPLX(0.0, __builtin_copysign(0.0, tim));
		return CMPLX(NAN, NAN);
	}
	if (d_isnanb(tim))
		return CMPLX(NAN, NAN);
	return ___c85_cpow_impl(z, w);
}

float complex cpowf(float complex z, float complex w)
{
	float x = __builtin_crealf(z), y = __builtin_cimagf(z);
	float u = __builtin_crealf(w), v = __builtin_cimagf(w);
	if (x == 1.0f && y == 0.0f) {
		if (__builtin_isinf(u) || __builtin_isinf(v) || fis_snan(u) || fis_snan(v))
			feraiseexcept(FE_INVALID);
		if (__builtin_isinf(u) || __builtin_isinf(v))
			return CMPLXF(NAN, NAN);
		return CMPLXF(1.0f, 0.0f);
	}
	if (x == 0.0f && y == 0.0f && u == 0.0f && v == 0.0f) {
		feraiseexcept(FE_INVALID | FE_DIVBYZERO);
		return CMPLXF(NAN, NAN);
	}
	float a = __builtin_hypotf(x, y);
	int special = __builtin_isinf(u) || __builtin_isinf(v) || f_isnanb(u) || f_isnanb(v) ||
	    __builtin_isinf(a) || a == 0.0f || f_isnanb(a);
	float ln = __builtin_logf(a);
	float b = __builtin_atan2f(y, x);
	float primary = u * ln;
	float tre = primary - v * b;
	float tim = u * b + v * ln;
	if (!special && !__builtin_isinf(tre) && !__builtin_isinf(tim) && !f_isnanb(tre) && !f_isnanb(tim))
		return ___c85_cpowf_impl(z, w);
	if (primary == INFINITY || tre == INFINITY) {
		if (tim == INFINITY || f_isnanb(tim)) {
			feraiseexcept(FE_INVALID);
			return CMPLXF(INFINITY, NAN);
		}
		if (tim == -INFINITY) {
			feraiseexcept(FE_INVALID);
			return CMPLXF(NAN, NAN);
		}
		return ___c85_cpowf_impl(z, w);
	}
	if (primary == -INFINITY || tre == -INFINITY) {
		if (f_isnanb(tim)) {
			feraiseexcept(FE_INVALID);
			return CMPLXF(0.0f, 0.0f);
		}
		if (__builtin_isinf(tim))
			return CMPLXF(0.0f, __builtin_copysignf(0.0f, tim));
		return ___c85_cpowf_impl(z, w);
	}
	if (f_isnanb(tre))
		return CMPLXF(NAN, __builtin_copysignf(NAN, tim));
	if (__builtin_isinf(tim)) {
		float mag = __builtin_expf(tre);
		if (__builtin_isinf(mag)) {
			feraiseexcept(FE_INVALID);
			if (tim > 0)
				return CMPLXF(INFINITY, NAN);
			return CMPLXF(NAN, NAN);
		}
		if (mag == 0.0f)
			return CMPLXF(0.0f, __builtin_copysignf(0.0f, tim));
		return CMPLXF(NAN, NAN);
	}
	if (f_isnanb(tim))
		return CMPLXF(NAN, NAN);
	return ___c85_cpowf_impl(z, w);
}

#endif /* __arm64__ */
