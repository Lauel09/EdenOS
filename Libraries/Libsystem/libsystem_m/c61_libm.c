/* SPDX-License-Identifier: MPL-2.0 */
/*
 * macOS arm64 behavior fixes on top of FreeBSD msun, measured against the
 * host (tools/tests/C61-probe.c goldens):
 * - ceil/floor/trunc/round: msun raises FE_INEXACT via its huge+x trick;
 *   macOS raises none (frintp). Use the builtin, drop only a newly raised
 *   FE_INEXACT so a caller's pre-existing flag survives.
 * - sqrt: msun's software sqrt raises no FE_INEXACT; macOS sqrt raises it
 *   when the result is inexact. Use the hardware builtin.
 * - fmax/fmin: propagate a lone sNaN (quieted, FE_INVALID) like macOS;
 *   msun returns the numeric operand. Both-NaN returns the second operand.
 * - nearbyint: builtin (msun's fesetenv restore drops sNaN FE_INVALID).
 * - hypot: Inf operand returns +Inf flagless; drop intermediate
 *   FE_INEXACT/FE_UNDERFLOW when the smaller operand cannot affect the
 *   result (its scaled square is below half an ulp), as macOS does.
 * - fmod/lgamma/exp2: renamed msun implementations (see Makefile
 *   CFLAGS.<file>) called by wrappers for macOS domain specials:
 *   fmod(Inf,.)/fmod(.,0) = +NaN with no flags; lgamma(+-0) = +Inf with
 *   signgam untouched and no flags; exp2(-0) raises FE_INEXACT.
 * arm64 only: on x86_64 the msun sources stay unrenamed (long double is
 * ld80 there and these definitions would collide); this file is empty.
 */
#if defined(__arm64__)
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "fenv.h"

/* msun_compat.h renamed the fenv names to its private impls; restore the
 * public (apple_fenv.c) ones for this file. */
#undef fegetenv
#undef feholdexcept
#undef fesetexceptflag
#undef feraiseexcept
#undef feupdateenv
#undef feenableexcept
#undef fedisableexcept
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

#undef ceil
#undef floor
#undef trunc
#undef round
#undef sqrt
#undef fmax
#undef fmin
#undef fmod
#undef lgamma
#undef lgamma_r
#undef exp2
#undef hypot
#undef nearbyint
#undef tan
#undef cosh
#undef ilogb
#undef remquo
#undef cbrt
#undef sinpi
#undef cospi
#undef tanpi
#undef modf
#undef atanf
#undef atan2f
#undef expm1
#undef pow
#undef fdim
#undef ceilf
#undef floorf
#undef truncf
#undef roundf
#undef fmaxf
#undef fminf
#undef fmodf
#undef lgammaf
#undef lgammaf_r
#undef hypotf
#undef nearbyintf
#undef coshf
#undef ilogbf
#undef remquof
#undef cbrtf
#undef sinpif
#undef cospif
#undef tanpif
#undef modff
#undef expm1f
#undef powf
#undef fdimf
#undef remainderf
#undef tgammaf

double ___c61_fmod_impl(double, double);
float ___c61_fmodf_impl(float, float);
double ___c61_lgamma_impl(double);
double ___c61_lgamma_r_impl(double, int *);
float ___c61_lgammaf_impl(float);
float ___c61_lgammaf_r_impl(float, int *);
double ___c61_exp2_impl(double);
double ___c61_hypot_impl(double, double);
float ___c61_hypotf_impl(float, float);
double ___c61_tan_impl(double);
double ___c61_cosh_impl(double);
float ___c61_coshf_impl(float);
int ___c61_ilogb_impl(double);
int ___c61_ilogbf_impl(float);
double ___c61_remquo_impl(double, double, int *);
float ___c61_remquof_impl(float, float, int *);
extern int signgam;
double ___c61_pow_impl(double, double);
float ___c61_powf_impl(float, float);
double ___c61_cbrt_impl(double);
float ___c61_cbrtf_impl(float);
double ___c61_sinpi_impl(double), ___c61_cospi_impl(double), ___c61_tanpi_impl(double);
float ___c61_sinpif_impl(float), ___c61_cospif_impl(float), ___c61_tanpif_impl(float);
double ___c61_modf_impl(double, double *);
float ___c61_modff_impl(float, float *);
float ___c61_atanf_impl(float);
float ___c61_atan2f_impl(float, float);
double ___c61_expm1_impl(double);
float ___c61_expm1f_impl(float);
double ___c61_fdim_impl(double, double);
float ___c61_fdimf_impl(float, float);
float ___c61_remainderf_impl(float, float);
float ___c61_tgammaf_impl(float);

static uint64_t dbits(double x) { uint64_t u; memcpy(&u, &x, 8); return u; }
static double dfrom(uint64_t u) { double x; memcpy(&x, &u, 8); return x; }
static uint32_t fbits(float x) { uint32_t u; memcpy(&u, &x, 4); return u; }
static float ffrom(uint32_t u) { float x; memcpy(&x, &u, 4); return x; }

static int dis_snan(double x)
{
	uint64_t u = dbits(x);
	return (u & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL &&
	    (u & 0x000fffffffffffffULL) != 0 && (u & 0x0008000000000000ULL) == 0;
}
static int fis_snan(float x)
{
	uint32_t u = fbits(x);
	return (u & 0x7f800000U) == 0x7f800000U && (u & 0x007fffffU) != 0 &&
	    (u & 0x00400000U) == 0;
}
static double dquiet(double x) { return dfrom(dbits(x) | 0x0008000000000000ULL); }
static float fquiet(float x) { return ffrom(fbits(x) | 0x00400000U); }
/* Bit-test NaN/Inf checks: __builtin_isnan on an sNaN raises FE_INVALID,
 * which macOS classification-style checks in these wrappers must not do. */
static int d_isnanb(double x) { uint64_t u = dbits(x); return (u & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL && (u & 0x000fffffffffffffULL); }
static int f_isnanb(float x) { uint32_t u = fbits(x); return (u & 0x7f800000U) == 0x7f800000U && (u & 0x007fffffU); }
static int d_isinfb(double x) { return (dbits(x) & 0x7fffffffffffffffULL) == 0x7ff0000000000000ULL; }
static int f_isinfb(float x) { return (fbits(x) & 0x7fffffffU) == 0x7f800000U; }

/* Drop FE_INEXACT only if this call raised it (before == flags on entry). */
static void drop_new_inexact(int before)
{
	if (!(before & FE_INEXACT) && (fetestexcept(FE_ALL_EXCEPT) & FE_INEXACT))
		feclearexcept(FE_INEXACT);
}

double ceil(double x) { int b = fetestexcept(FE_ALL_EXCEPT); double r = __builtin_ceil(x); drop_new_inexact(b); return r; }
double floor(double x) { int b = fetestexcept(FE_ALL_EXCEPT); double r = __builtin_floor(x); drop_new_inexact(b); return r; }
double trunc(double x) { int b = fetestexcept(FE_ALL_EXCEPT); double r = __builtin_trunc(x); drop_new_inexact(b); return r; }
double round(double x) { int b = fetestexcept(FE_ALL_EXCEPT); double r = __builtin_round(x); drop_new_inexact(b); return r; }
float ceilf(float x) { int b = fetestexcept(FE_ALL_EXCEPT); float r = __builtin_ceilf(x); drop_new_inexact(b); return r; }
float floorf(float x) { int b = fetestexcept(FE_ALL_EXCEPT); float r = __builtin_floorf(x); drop_new_inexact(b); return r; }
float truncf(float x) { int b = fetestexcept(FE_ALL_EXCEPT); float r = __builtin_truncf(x); drop_new_inexact(b); return r; }
float roundf(float x) { int b = fetestexcept(FE_ALL_EXCEPT); float r = __builtin_roundf(x); drop_new_inexact(b); return r; }

double sqrt(double x) { return __builtin_sqrt(x); }

double nearbyint(double x) { int b = fetestexcept(FE_ALL_EXCEPT); double r = __builtin_nearbyint(x); drop_new_inexact(b); return r; }
float nearbyintf(float x) { int b = fetestexcept(FE_ALL_EXCEPT); float r = __builtin_nearbyintf(x); drop_new_inexact(b); return r; }

double hypot(double x, double y)
{
	if (d_isinfb(x) || d_isinfb(y)) return INFINITY;
	int before = fetestexcept(FE_ALL_EXCEPT);
	double r = ___c61_hypot_impl(x, y);
	double ax = __builtin_fabs(x), ay = __builtin_fabs(y);
	double hi = ax > ay ? ax : ay, lo = ax > ay ? ay : ax;
	if (hi > 0.0 && r == hi && (lo == 0.0 || (lo / hi) * (lo / hi) == 0.0) &&
	    !(before & (FE_INEXACT | FE_UNDERFLOW)))
		feclearexcept(FE_INEXACT | FE_UNDERFLOW);
	return r;
}
float hypotf(float x, float y)
{
	if (f_isinfb(x) || f_isinfb(y)) return INFINITY;
	if (f_isnanb(x)) { if (fis_snan(x)) { feraiseexcept(FE_INVALID); return fquiet(x); } return x; }
	if (f_isnanb(y)) { if (fis_snan(y)) { feraiseexcept(FE_INVALID); return fquiet(y); } return y; }
	int before = fetestexcept(FE_ALL_EXCEPT);
	float r = ___c61_hypotf_impl(x, y);
	float ax = __builtin_fabsf(x), ay = __builtin_fabsf(y);
	float hi = ax > ay ? ax : ay, lo = ax > ay ? ay : ax;
	if (hi > 0.0f && r == hi && (lo == 0.0f || (lo / hi) * (lo / hi) == 0.0f) &&
	    !(before & (FE_INEXACT | FE_UNDERFLOW)))
		feclearexcept(FE_INEXACT | FE_UNDERFLOW);
	return r;
}

double fmax(double x, double y)
{
	int xn = d_isnanb(x), yn = d_isnanb(y);
	if (xn && yn) { if (dis_snan(x) || dis_snan(y)) feraiseexcept(FE_INVALID); return y; }
	if (xn) { if (dis_snan(x)) { feraiseexcept(FE_INVALID); return dquiet(x); } return y; }
	if (yn) { if (dis_snan(y)) { feraiseexcept(FE_INVALID); return dquiet(y); } return x; }
	if (x == y) return x == 0.0 ? (signbit(x) && signbit(y)) ? -0.0 : 0.0 : x;
	return x > y ? x : y;
}
double fmin(double x, double y)
{
	int xn = d_isnanb(x), yn = d_isnanb(y);
	if (xn && yn) { if (dis_snan(x) || dis_snan(y)) feraiseexcept(FE_INVALID); return y; }
	if (xn) { if (dis_snan(x)) { feraiseexcept(FE_INVALID); return dquiet(x); } return y; }
	if (yn) { if (dis_snan(y)) { feraiseexcept(FE_INVALID); return dquiet(y); } return x; }
	if (x == y) return x == 0.0 ? (signbit(x) || signbit(y)) ? -0.0 : 0.0 : x;
	return x < y ? x : y;
}
float fmaxf(float x, float y)
{
	int xn = f_isnanb(x), yn = f_isnanb(y);
	if (xn && yn) { if (fis_snan(x) || fis_snan(y)) feraiseexcept(FE_INVALID); return y; }
	if (xn) { if (fis_snan(x)) { feraiseexcept(FE_INVALID); return fquiet(x); } return y; }
	if (yn) { if (fis_snan(y)) { feraiseexcept(FE_INVALID); return fquiet(y); } return x; }
	if (x == y) return x == 0.0f ? (signbit(x) && signbit(y)) ? -0.0f : 0.0f : x;
	return x > y ? x : y;
}
float fminf(float x, float y)
{
	int xn = f_isnanb(x), yn = f_isnanb(y);
	if (xn && yn) { if (fis_snan(x) || fis_snan(y)) feraiseexcept(FE_INVALID); return y; }
	if (xn) { if (fis_snan(x)) { feraiseexcept(FE_INVALID); return fquiet(x); } return y; }
	if (yn) { if (fis_snan(y)) { feraiseexcept(FE_INVALID); return fquiet(y); } return x; }
	if (x == y) return x == 0.0f ? (signbit(x) || signbit(y)) ? -0.0f : 0.0f : x;
	return x < y ? x : y;
}

double fmod(double x, double y)
{
	if (d_isnanb(x) || d_isnanb(y)) {
		if (dis_snan(x) || dis_snan(y)) feraiseexcept(FE_INVALID);
		return d_isnanb(y) ? dquiet(y) : dquiet(x);
	}
	if (d_isinfb(x) || (dbits(y) & 0x7fffffffffffffffULL) == 0) return dfrom(0x7ff8000000000000ULL);
	return ___c61_fmod_impl(x, y);
}
float fmodf(float x, float y)
{
	if (f_isnanb(x) || f_isnanb(y)) {
		if (fis_snan(x) || fis_snan(y)) feraiseexcept(FE_INVALID);
		return f_isnanb(y) ? fquiet(y) : fquiet(x);
	}
	if (f_isinfb(x) || (fbits(y) & 0x7fffffffU) == 0) return ffrom(0x7fc00000U);
	return ___c61_fmodf_impl(x, y);
}
double fdim(double x, double y)
{
	if (d_isnanb(x) || d_isnanb(y)) {
		if (dis_snan(x) || dis_snan(y)) feraiseexcept(FE_INVALID);
		return d_isnanb(y) ? dquiet(y) : dquiet(x);
	}
	return ___c61_fdim_impl(x, y);
}
float fdimf(float x, float y)
{
	if (f_isnanb(x) || f_isnanb(y)) {
		if (fis_snan(x) || fis_snan(y)) feraiseexcept(FE_INVALID);
		return f_isnanb(y) ? fquiet(y) : fquiet(x);
	}
	return ___c61_fdimf_impl(x, y);
}
double pow(double x, double y)
{
	if (y == 0.0) return 1.0;
	if (d_isnanb(y)) {
		if (dis_snan(y)) feraiseexcept(FE_INVALID);
		return dquiet(y);
	}
	if (d_isnanb(x)) {
		if (dis_snan(x)) { feraiseexcept(FE_INVALID); return dquiet(x); }
		return x;
	}
	double r = ___c61_pow_impl(x, y);
	if (d_isinfb(r) && __builtin_isfinite(x) && __builtin_isfinite(y) && x != 0.0)
		feraiseexcept(FE_OVERFLOW | FE_INEXACT);
	return r;
}
float powf(float x, float y)
{
	if (y == 0.0f) return 1.0f;
	if (f_isnanb(y)) {
		if (fis_snan(y)) feraiseexcept(FE_INVALID);
		return fquiet(y);
	}
	if (f_isnanb(x)) {
		if (fis_snan(x)) { feraiseexcept(FE_INVALID); return fquiet(x); }
		return x;
	}
	float r = ___c61_powf_impl(x, y);
	if (f_isinfb(r) && __builtin_isfinite(x) && __builtin_isfinite(y) && x != 0.0f)
		feraiseexcept(FE_OVERFLOW | FE_INEXACT);
	return r;
}
double cbrt(double x) { return d_isnanb(x) ? x : ___c61_cbrt_impl(x); }
float cbrtf(float x) { if (f_isnanb(x)) { if (fis_snan(x)) { feraiseexcept(FE_INVALID); return fquiet(x); } return x; } return ___c61_cbrtf_impl(x); }
double sinpi(double x) { if (d_isnanb(x)) { if (dis_snan(x)) { feraiseexcept(FE_INVALID); return dquiet(x); } return x; } return ___c61_sinpi_impl(x); }
double cospi(double x) { if (d_isnanb(x)) { if (dis_snan(x)) { feraiseexcept(FE_INVALID); return dquiet(x); } return x; } return ___c61_cospi_impl(x); }
double tanpi(double x) { if (d_isnanb(x)) { if (dis_snan(x)) { feraiseexcept(FE_INVALID); return dquiet(x); } return x; } return ___c61_tanpi_impl(x); }
float sinpif(float x) { if (f_isnanb(x)) { if (fis_snan(x)) { feraiseexcept(FE_INVALID); return fquiet(x); } return x; } return ___c61_sinpif_impl(x); }
float cospif(float x) { if (f_isnanb(x)) { if (fis_snan(x)) { feraiseexcept(FE_INVALID); return fquiet(x); } return x; } return ___c61_cospif_impl(x); }
float tanpif(float x) { if (f_isnanb(x)) { if (fis_snan(x)) { feraiseexcept(FE_INVALID); return fquiet(x); } return x; } return ___c61_tanpif_impl(x); }
double modf(double x, double *i) { if (d_isnanb(x)) { *i = x; return x; } return ___c61_modf_impl(x, i); }
float modff(float x, float *i) { if (f_isnanb(x)) { *i = x; return x; } return ___c61_modff_impl(x, i); }
float atanf(float x)
{
	if (f_isinfb(x)) { feraiseexcept(FE_INEXACT); return signbit(x) ? -0x1.921fb4p+0f : 0x1.921fb4p+0f; }
	return ___c61_atanf_impl(x);
}
float atan2f(float y, float x)
{
	float r = ___c61_atan2f_impl(y, x);
	if (f_isinfb(x) && x < 0 && __builtin_isfinite(y) && y != 0.0f)
		return ffrom(0x40490fdaU ^ (signbit(y) ? 0x80000000U : 0));
	if (y == 0.0f && x > 0.0f) feraiseexcept(FE_INEXACT);
	else if (f_isinfb(x) && !f_isinfb(y) && r == 0.0f) feraiseexcept(FE_INEXACT);
	return r;
}
double expm1(double x)
{
	if (d_isinfb(x) && signbit(x)) { feraiseexcept(FE_INEXACT); return -1.0; }
	return ___c61_expm1_impl(x);
}
float expm1f(float x)
{
	if (f_isinfb(x) && signbit(x)) { feraiseexcept(FE_INEXACT); return -1.0f; }
	return ___c61_expm1f_impl(x);
}
float remainderf(float x, float y)
{
	if (f_isnanb(x)) return x;
	if (f_isnanb(y)) return y;
	return ___c61_remainderf_impl(x, y);
}
float tgammaf(float x)
{
	int before = fetestexcept(FE_ALL_EXCEPT);
	float r = ___c61_tgammaf_impl(x);
	if (f_isinfb(r) && __builtin_isfinite(x) && x != 0.0f && !(x < 0.0f && x == __builtin_truncf(x))) {
		if (!(before & FE_DIVBYZERO)) feclearexcept(FE_DIVBYZERO);
		feraiseexcept(FE_OVERFLOW | FE_INEXACT);
	}
	return r;
}

/* macOS leaves signgam untouched for +-0 (above), Inf and NaN inputs. */
double lgamma(double x)
{
	if (x == 0.0) return INFINITY;
	if (d_isnanb(x) || d_isinfb(x)) { int s = signgam; double r = ___c61_lgamma_impl(x); signgam = s; return r; }
	return ___c61_lgamma_impl(x);
}
double lgamma_r(double x, int *sg)
{
	if (x == 0.0) return INFINITY;
	if (d_isnanb(x) || d_isinfb(x)) { int s = *sg; double r = ___c61_lgamma_r_impl(x, sg); *sg = s; return r; }
	return ___c61_lgamma_r_impl(x, sg);
}
float lgammaf(float x)
{
	if (x == 0.0f) return INFINITY;
	if (f_isnanb(x) || f_isinfb(x)) { int s = signgam; float r = ___c61_lgammaf_impl(x); signgam = s; return r; }
	return ___c61_lgammaf_impl(x);
}
float lgammaf_r(float x, int *sg)
{
	if (x == 0.0f) return INFINITY;
	if (f_isnanb(x) || f_isinfb(x)) { int s = *sg; float r = ___c61_lgammaf_r_impl(x, sg); *sg = s; return r; }
	return ___c61_lgammaf_r_impl(x, sg);
}

double tan(double x)
{
	double r = ___c61_tan_impl(x);
	if (d_isnanb(x) && !dis_snan(x)) feraiseexcept(FE_INVALID);
	return r;
}
double cosh(double x)
{
	double r = ___c61_cosh_impl(x);
	if (d_isinfb(r) && !d_isinfb(x) && !d_isnanb(x))
		feraiseexcept(FE_OVERFLOW | FE_INEXACT);
	return r;
}
float coshf(float x)
{
	float r = ___c61_coshf_impl(x);
	if (f_isinfb(r) && !f_isinfb(x) && !f_isnanb(x))
		feraiseexcept(FE_OVERFLOW | FE_INEXACT);
	return r;
}
int ilogb(double x)
{
	if (d_isnanb(x) || x == 0.0) { feraiseexcept(FE_INVALID); return -2147483647 - 1; }
	if (d_isinfb(x)) { feraiseexcept(FE_INVALID); return 2147483647; }
	return ___c61_ilogb_impl(x);
}
int ilogbf(float x)
{
	if (f_isnanb(x) || x == 0.0f) { feraiseexcept(FE_INVALID); return -2147483647 - 1; }
	if (f_isinfb(x)) { feraiseexcept(FE_INVALID); return 2147483647; }
	return ___c61_ilogbf_impl(x);
}
double remquo(double x, double y, int *q)
{
	if (d_isnanb(x) || d_isnanb(y) || d_isinfb(x) || y == 0.0) *q = 0;
	return ___c61_remquo_impl(x, y, q);
}
float remquof(float x, float y, int *q)
{
	if (f_isnanb(x) || f_isnanb(y) || f_isinfb(x) || y == 0.0f) *q = 0;
	return ___c61_remquof_impl(x, y, q);
}

double exp2(double x)
{
	double r = ___c61_exp2_impl(x);
	if (x == 0.0 && signbit(x)) feraiseexcept(FE_INEXACT);
	return r;
}

__strong_reference(ceil, ceill);
__strong_reference(floor, floorl);
__strong_reference(trunc, truncl);
__strong_reference(round, roundl);
__strong_reference(sqrt, sqrtl);
__strong_reference(fmax, fmaxl);
__strong_reference(fmin, fminl);
__strong_reference(fmod, fmodl);
__strong_reference(lgamma, lgammal);
__strong_reference(lgamma_r, lgammal_r);
__strong_reference(exp2, exp2l);
__strong_reference(hypot, hypotl);
__strong_reference(nearbyint, nearbyintl);
__strong_reference(tan, tanl);
__strong_reference(cosh, coshl);
__strong_reference(remquo, remquol);
__strong_reference(pow, powl);
__strong_reference(cbrt, cbrtl);
__strong_reference(sinpi, sinpil);
__strong_reference(cospi, cospil);
__strong_reference(tanpi, tanpil);
__strong_reference(expm1, expm1l);
#endif /* __arm64__ */
