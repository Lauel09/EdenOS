/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Additional libsystem_m exports required by the macOS arm64 surface that
 * FreeBSD msun does not provide: _Float16 scalar math, the simd/ vector math
 * entry points, simd matrix inversion and identity constants.
 */
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <fenv.h>

double sinpi(double);
float sinpif(float);
double cospi(double);
float cospif(float);
double tanpi(double);
float tanpif(float);

typedef _Float16 vhalf;
typedef float vfloat;
typedef double vdouble;

#define VEC(n, t) __attribute__((ext_vector_type(n))) t

typedef VEC(2, vhalf) vh2;
typedef VEC(3, vhalf) vh3;
typedef VEC(4, vhalf) vh4;
typedef VEC(2, vfloat) vf2;
typedef VEC(3, vfloat) vf3;
typedef VEC(4, vfloat) vf4;
typedef VEC(2, vdouble) vd2;
typedef VEC(3, vdouble) __attribute__((aligned(16))) vd3;
typedef VEC(4, vdouble) __attribute__((aligned(16))) vd4;

typedef struct { vd2 columns[2]; } md2;
typedef struct { vd3 columns[3]; } md3;
typedef struct { vd4 columns[4]; } md4;
typedef struct { vf2 columns[2]; } mf2;
typedef struct { vf3 columns[3]; } mf3;
typedef struct { vf4 columns[4]; } mf4;
typedef struct { vh2 columns[2]; } mh2;
typedef struct { vh3 columns[3]; } mh3;
typedef struct { vh4 columns[4]; } mh4;

/* ---- _Float16 scalar functions ---- */

static inline uint16_t hbits(vhalf h) { uint16_t u; memcpy(&u, &h, 2); return u; }
static inline vhalf hfrombits(uint16_t u) { vhalf h; memcpy(&h, &u, 2); return h; }

vhalf __fabsf16(vhalf x) { return hfrombits(hbits(x) & 0x7fff); }
vhalf __copysignf16(vhalf x, vhalf y) { return hfrombits((hbits(x) & 0x7fff) | (hbits(y) & 0x8000)); }
vhalf __sqrtf16(vhalf x) { return (vhalf)sqrt((double)x); }
vhalf __ceilf16(vhalf x) { return (vhalf)ceilf((float)x); }
vhalf __floorf16(vhalf x) { return (vhalf)floorf((float)x); }
vhalf __rintf16(vhalf x) { return (vhalf)rintf((float)x); }
vhalf __roundf16(vhalf x) { return (vhalf)roundf((float)x); }
vhalf __truncf16(vhalf x) { return (vhalf)truncf((float)x); }
vhalf __fmaf16(vhalf x, vhalf y, vhalf z) { return (vhalf)fma((double)x, (double)y, (double)z); }
vhalf __hypotf16(vhalf x, vhalf y) { return (vhalf)hypot((double)x, (double)y); }

static int h_issnan(vhalf x)
{
	uint16_t u = hbits(x);
	return (u & 0x7c00) == 0x7c00 && (u & 0x03ff) != 0 && (u & 0x0200) == 0;
}
static vhalf h_quiet(vhalf x) { return hfrombits(hbits(x) | 0x0200); }

vhalf __fmaxf16(vhalf x, vhalf y)
{
	if (h_issnan(x)) return h_quiet(x);
	if (h_issnan(y)) return h_quiet(y);
	if (__builtin_isnan(x)) return y;
	if (__builtin_isnan(y)) return x;
	if (x == y) return (hbits(x) & 0x8000) ? y : x;
	return x > y ? x : y;
}

vhalf __fminf16(vhalf x, vhalf y)
{
	if (h_issnan(x)) return h_quiet(x);
	if (h_issnan(y)) return h_quiet(y);
	if (__builtin_isnan(x)) return y;
	if (__builtin_isnan(y)) return x;
	if (x == y) return (hbits(x) & 0x8000) ? x : y;
	return x < y ? x : y;
}

vhalf __nextafterf16(vhalf x, vhalf y)
{
	if (h_issnan(x)) return h_quiet(x);
	if (h_issnan(y)) return h_quiet(y);
	if (__builtin_isnan(x)) return x;
	if (__builtin_isnan(y)) return y;
	if (x == y) return y;
	uint16_t ux = hbits(x), uy = hbits(y);
	if ((ux & 0x7fff) == 0) {
		if ((uy & 0x7fff) == 0) return y;
		return hfrombits((uy & 0x8000) ? 0x8001 : 0x0001);
	}
	int inc = (x > 0) ? (y > x) : (y < x);
	return hfrombits(inc ? ux + 1 : ux - 1);
}

/* ---- simd vector functions ---- */

#define DEF_U1(cname, vt, n, fn) \
	vt cname(vt x) { vt r; for (int i = 0; i < (n); i++) r[i] = fn(x[i]); return r; }
#define DEF_U2(cname, vt, n, fn) \
	vt cname(vt x, vt y) { vt r; for (int i = 0; i < (n); i++) r[i] = fn(x[i], y[i]); return r; }
#define DEF_U3(cname, vt, n, fn) \
	vt cname(vt x, vt y, vt z) { vt r; for (int i = 0; i < (n); i++) r[i] = fn(x[i], y[i], z[i]); return r; }

#define FOR_EACH_D2(F) F(d2, vd2, 2)
#define FOR_EACH_F4(F) F(f4, vf4, 4)

#define D2_U(fn) DEF_U1(_simd_##fn##_d2, vd2, 2, fn)
#define F4_U(fn) DEF_U1(_simd_##fn##_f4, vf4, 4, fn##f)
#define D2_B(fn) DEF_U2(_simd_##fn##_d2, vd2, 2, fn)
#define F4_B(fn) DEF_U2(_simd_##fn##_f4, vf4, 4, fn##f)

D2_U(acos) F4_U(acos)
D2_U(acosh) F4_U(acosh)
D2_U(asin) F4_U(asin)
D2_U(asinh) F4_U(asinh)
D2_U(atan) F4_U(atan)
D2_U(atanh) F4_U(atanh)
D2_U(cbrt) F4_U(cbrt)
D2_U(cos) F4_U(cos)
D2_U(cosh) F4_U(cosh)
D2_U(cospi) F4_U(cospi)
D2_U(erf) F4_U(erf)
D2_U(erfc) F4_U(erfc)
D2_U(exp) F4_U(exp)
vd2 _simd_exp10_d2(vd2 x) { return (vd2){ pow(10.0, x[0]), pow(10.0, x[1]) }; }
vf4 _simd_exp10_f4(vf4 x) { return (vf4){ powf(10.0f, x[0]), powf(10.0f, x[1]), powf(10.0f, x[2]), powf(10.0f, x[3]) }; }
D2_U(exp2) F4_U(exp2)
D2_U(expm1) F4_U(expm1)
D2_U(lgamma) F4_U(lgamma)
D2_U(log) F4_U(log)
D2_U(log10) F4_U(log10)
D2_U(log1p) F4_U(log1p)
D2_U(log2) F4_U(log2)
D2_U(round) F4_U(round)
D2_U(sin) F4_U(sin)
D2_U(sinh) F4_U(sinh)
D2_U(sinpi) F4_U(sinpi)
D2_U(tan) F4_U(tan)
D2_U(tanh) F4_U(tanh)
D2_U(tanpi) F4_U(tanpi)
D2_U(tgamma) F4_U(tgamma)

D2_B(atan2) F4_B(atan2)
vd2 _simd_fma_d2(vd2 x, vd2 y, vd2 z) { return (vd2){ fma(x[0], y[0], z[0]), fma(x[1], y[1], z[1]) }; }
vf4 _simd_fma_f4(vf4 x, vf4 y, vf4 z) { return (vf4){ fmaf(x[0], y[0], z[0]), fmaf(x[1], y[1], z[1]), fmaf(x[2], y[2], z[2]), fmaf(x[3], y[3], z[3]) }; }
D2_B(fmod) F4_B(fmod)
D2_B(hypot) F4_B(hypot)
D2_B(nextafter) F4_B(nextafter)
D2_B(pow) F4_B(pow)
D2_B(remainder) F4_B(remainder)

void _simd_sincos_d2(vd2 x, vd2 *sinp, vd2 *cosp)
{
	for (int i = 0; i < 2; i++) { (*sinp)[i] = sin(x[i]); (*cosp)[i] = cos(x[i]); }
}
void _simd_sincos_f4(vf4 x, vf4 *sinp, vf4 *cosp)
{
	for (int i = 0; i < 4; i++) { (*sinp)[i] = sinf(x[i]); (*cosp)[i] = cosf(x[i]); }
}
void _simd_sincospi_d2(vd2 x, vd2 *sinp, vd2 *cosp)
{
	for (int i = 0; i < 2; i++) { (*sinp)[i] = sinpi(x[i]); (*cosp)[i] = cospi(x[i]); }
}
void _simd_sincospi_f4(vf4 x, vf4 *sinp, vf4 *cosp)
{
	for (int i = 0; i < 4; i++) { (*sinp)[i] = sinpif(x[i]); (*cosp)[i] = cospif(x[i]); }
}

vd2 __cos_d2(vd2 x) { return (vd2){ cos(x[0]), cos(x[1]) }; }
vd2 __sin_d2(vd2 x) { return (vd2){ sin(x[0]), sin(x[1]) }; }
vf4 __cos_f4(vf4 x) { return (vf4){ cosf(x[0]), cosf(x[1]), cosf(x[2]), cosf(x[3]) }; }
vf4 __sin_f4(vf4 x) { return (vf4){ sinf(x[0]), sinf(x[1]), sinf(x[2]), sinf(x[3]) }; }

/* ---- geometry predicates ---- */

float _simd_orient_vf2(vf2 a, vf2 b) { return a[0] * b[1] - a[1] * b[0]; }
double _simd_orient_vd2(vd2 a, vd2 b) { return a[0] * b[1] - a[1] * b[0]; }
vhalf _simd_orient_vh2(vh2 a, vh2 b) { return (vhalf)(a[0] * b[1] - a[1] * b[0]); }

float _simd_orient_pf2(vf2 a, vf2 b, vf2 c)
{
	float bx = b[0] - a[0], by = b[1] - a[1], cx = c[0] - a[0], cy = c[1] - a[1];
	return bx * cy - by * cx;
}
double _simd_orient_pd2(vd2 a, vd2 b, vd2 c)
{
	double bx = b[0] - a[0], by = b[1] - a[1], cx = c[0] - a[0], cy = c[1] - a[1];
	return bx * cy - by * cx;
}
vhalf _simd_orient_ph2(vh2 a, vh2 b, vh2 c)
{
	vhalf bx = b[0] - a[0], by = b[1] - a[1], cx = c[0] - a[0], cy = c[1] - a[1];
	return (vhalf)(bx * cy - by * cx);
}

float _simd_incircle_pf2(vf2 a, vf2 b, vf2 c, vf2 d)
{
	float ax = a[0] - d[0], ay = a[1] - d[1];
	float bx = b[0] - d[0], by = b[1] - d[1];
	float cx = c[0] - d[0], cy = c[1] - d[1];
	return (ax * ax + ay * ay) * (cx * by - cy * bx)
	     - (cx * cx + cy * cy) * (ax * by - ay * bx)
	     + (bx * bx + by * by) * (ax * cy - ay * cx);
}
double _simd_incircle_pd2(vd2 a, vd2 b, vd2 c, vd2 d)
{
	double ax = a[0] - d[0], ay = a[1] - d[1];
	double bx = b[0] - d[0], by = b[1] - d[1];
	double cx = c[0] - d[0], cy = c[1] - d[1];
	return (ax * ax + ay * ay) * (cx * by - cy * bx)
	     - (cx * cx + cy * cy) * (ax * by - ay * bx)
	     + (bx * bx + by * by) * (ax * cy - ay * cx);
}
vhalf _simd_incircle_ph2(vh2 a, vh2 b, vh2 c, vh2 d)
{
	vhalf ax = a[0] - d[0], ay = a[1] - d[1];
	vhalf bx = b[0] - d[0], by = b[1] - d[1];
	vhalf cx = c[0] - d[0], cy = c[1] - d[1];
	return (vhalf)((ax * ax + ay * ay) * (cx * by - cy * bx)
	     - (cx * cx + cy * cy) * (ax * by - ay * bx)
	     + (bx * bx + by * by) * (ax * cy - ay * cx));
}

static float det3f(vf3 a, vf3 b, vf3 c)
{
	return a[0] * (b[1] * c[2] - b[2] * c[1])
	     - a[1] * (b[0] * c[2] - b[2] * c[0])
	     + a[2] * (b[0] * c[1] - b[1] * c[0]);
}
static double det3d(vd3 a, vd3 b, vd3 c)
{
	return a[0] * (b[1] * c[2] - b[2] * c[1])
	     - a[1] * (b[0] * c[2] - b[2] * c[0])
	     + a[2] * (b[0] * c[1] - b[1] * c[0]);
}
static vhalf det3h(vh3 a, vh3 b, vh3 c)
{
	return (vhalf)(a[0] * (b[1] * c[2] - b[2] * c[1])
	     - a[1] * (b[0] * c[2] - b[2] * c[0])
	     + a[2] * (b[0] * c[1] - b[1] * c[0]));
}

float _simd_orient_vf3(vf3 a, vf3 b, vf3 c) { return det3f(a, b, c); }
float _simd_orient_pf3(vf3 a, vf3 b, vf3 c, vf3 d) { return det3f(a - d, b - d, c - d); }
double _simd_orient_vd3(const double *p)
{
	vd3 a = { p[0], p[1], p[2] }, b = { p[4], p[5], p[6] }, c = { p[8], p[9], p[10] };
	return det3d(a, b, c);
}
double _simd_orient_pd3(const double *p)
{
	vd3 a = { p[0], p[1], p[2] }, b = { p[4], p[5], p[6] }, c = { p[8], p[9], p[10] }, d = { p[12], p[13], p[14] };
	return det3d(a - d, b - d, c - d);
}

static float insphere4f(vf3 x, vf3 a, vf3 b, vf3 c, vf3 d)
{
	vf3 ad = a - x, bd = b - x, cd = c - x, dd = d - x;
	float al = ad[0] * ad[0] + ad[1] * ad[1] + ad[2] * ad[2];
	float bl = bd[0] * bd[0] + bd[1] * bd[1] + bd[2] * bd[2];
	float cl = cd[0] * cd[0] + cd[1] * cd[1] + cd[2] * cd[2];
	float dl = dd[0] * dd[0] + dd[1] * dd[1] + dd[2] * dd[2];
	return -al * det3f(bd, cd, dd) + bl * det3f(ad, cd, dd)
	     - cl * det3f(ad, bd, dd) + dl * det3f(ad, bd, cd);
}
float _simd_insphere_pf3(vf3 x, vf3 a, vf3 b, vf3 c, vf3 d) { return insphere4f(x, a, b, c, d); }

static double insphere4d(vd3 x, vd3 a, vd3 b, vd3 c, vd3 d)
{
	vd3 ad = a - x, bd = b - x, cd = c - x, dd = d - x;
	double al = ad[0] * ad[0] + ad[1] * ad[1] + ad[2] * ad[2];
	double bl = bd[0] * bd[0] + bd[1] * bd[1] + bd[2] * bd[2];
	double cl = cd[0] * cd[0] + cd[1] * cd[1] + cd[2] * cd[2];
	double dl = dd[0] * dd[0] + dd[1] * dd[1] + dd[2] * dd[2];
	return -al * det3d(bd, cd, dd) + bl * det3d(ad, cd, dd)
	     - cl * det3d(ad, bd, dd) + dl * det3d(ad, bd, cd);
}
double _simd_insphere_pd3(const double *p)
{
	vd3 x = { p[0], p[1], p[2] }, a = { p[4], p[5], p[6] }, b = { p[8], p[9], p[10] },
	    c = { p[12], p[13], p[14] }, d = { p[16], p[17], p[18] };
	return insphere4d(x, a, b, c, d);
}

vhalf _simd_orient_vh3(vh3 a, vh3 b, vh3 c) { return det3h(a, b, c); }
vhalf _simd_orient_ph3(vh3 a, vh3 b, vh3 c, vh3 d) { return det3h(a - d, b - d, c - d); }
vhalf _simd_insphere_ph3(vh3 x, vh3 a, vh3 b, vh3 c, vh3 d)
{
	vh3 ad = a - x, bd = b - x, cd = c - x, dd = d - x;
	vhalf al = ad[0] * ad[0] + ad[1] * ad[1] + ad[2] * ad[2];
	vhalf bl = bd[0] * bd[0] + bd[1] * bd[1] + bd[2] * bd[2];
	vhalf cl = cd[0] * cd[0] + cd[1] * cd[1] + cd[2] * cd[2];
	vhalf dl = dd[0] * dd[0] + dd[1] * dd[1] + dd[2] * dd[2];
	return (vhalf)(-al * det3h(bd, cd, dd) + bl * det3h(ad, cd, dd)
	     - cl * det3h(ad, bd, dd) + dl * det3h(ad, bd, cd));
}

/* ---- matrix inversion and identity constants ---- */

const md2 matrix_identity_double2x2 = {{{1.0, 0.0}, {0.0, 1.0}}};
const md3 matrix_identity_double3x3 = {{{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}}};
const md4 matrix_identity_double4x4 = {{{1.0, 0.0, 0.0, 0.0}, {0.0, 1.0, 0.0, 0.0}, {0.0, 0.0, 1.0, 0.0}, {0.0, 0.0, 0.0, 1.0}}};
const mf2 matrix_identity_float2x2 = {{{1.0f, 0.0f}, {0.0f, 1.0f}}};
const mf3 matrix_identity_float3x3 = {{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}};
const mf4 matrix_identity_float4x4 = {{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}};
const mh2 matrix_identity_half2x2 = {{{1.0f16, 0.0f16}, {0.0f16, 1.0f16}}};
const mh3 matrix_identity_half3x3 = {{{1.0f16, 0.0f16, 0.0f16}, {0.0f16, 1.0f16, 0.0f16}, {0.0f16, 0.0f16, 1.0f16}}};
const mh4 matrix_identity_half4x4 = {{{1.0f16, 0.0f16, 0.0f16, 0.0f16}, {0.0f16, 1.0f16, 0.0f16, 0.0f16}, {0.0f16, 0.0f16, 1.0f16, 0.0f16}, {0.0f16, 0.0f16, 0.0f16, 1.0f16}}};

md2 __invert_d2(md2 m)
{
	double a = m.columns[0][0], c = m.columns[0][1];
	double b = m.columns[1][0], d = m.columns[1][1];
	double det = a * d - b * c;
	double inv = 1.0 / det;
	md2 r;
	r.columns[0] = (vd2){ d * inv, -c * inv };
	r.columns[1] = (vd2){ -b * inv, a * inv };
	return r;
}
mf2 __invert_f2(mf2 m)
{
	float a = m.columns[0][0], c = m.columns[0][1];
	float b = m.columns[1][0], d = m.columns[1][1];
	float det = a * d - b * c;
	float inv = 1.0f / det;
	mf2 r;
	r.columns[0] = (vf2){ d * inv, -c * inv };
	r.columns[1] = (vf2){ -b * inv, a * inv };
	return r;
}
mh2 __invert_h2(mh2 m)
{
	float a = m.columns[0][0], c = m.columns[0][1];
	float b = m.columns[1][0], d = m.columns[1][1];
	float det = a * d - b * c;
	float inv = 1.0f / det;
	mh2 r;
	r.columns[0] = (vh2){ (vhalf)(d * inv), (vhalf)(-c * inv) };
	r.columns[1] = (vh2){ (vhalf)(-b * inv), (vhalf)(a * inv) };
	return r;
}

md3 __invert_d3(md3 m)
{
	double a = m.columns[0][0], b = m.columns[1][0], c = m.columns[2][0];
	double d = m.columns[0][1], e = m.columns[1][1], f = m.columns[2][1];
	double g = m.columns[0][2], h = m.columns[1][2], i = m.columns[2][2];
	double A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
	double det = a * A + b * B + c * C;
	double inv = 1.0 / det;
	md3 r;
	r.columns[0] = (vd3){ A * inv, B * inv, C * inv };
	r.columns[1] = (vd3){ -(b * i - c * h) * inv, (a * i - c * g) * inv, -(a * h - b * g) * inv };
	r.columns[2] = (vd3){ (b * f - c * e) * inv, -(a * f - c * d) * inv, (a * e - b * d) * inv };
	return r;
}

mf3 __invert_f3(mf3 m)
{
	float a = m.columns[0][0], b = m.columns[1][0], c = m.columns[2][0];
	float d = m.columns[0][1], e = m.columns[1][1], f = m.columns[2][1];
	float g = m.columns[0][2], h = m.columns[1][2], i = m.columns[2][2];
	float A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
	float det = a * A + b * B + c * C;
	float inv = 1.0f / det;
	mf3 r;
	r.columns[0] = (vf3){ A * inv, B * inv, C * inv };
	r.columns[1] = (vf3){ -(b * i - c * h) * inv, (a * i - c * g) * inv, -(a * h - b * g) * inv };
	r.columns[2] = (vf3){ (b * f - c * e) * inv, -(a * f - c * d) * inv, (a * e - b * d) * inv };
	return r;
}

md4 __invert_d4(md4 m)
{
	double s0 = m.columns[0][0] * m.columns[1][1] - m.columns[1][0] * m.columns[0][1];
	double s1 = m.columns[0][0] * m.columns[1][2] - m.columns[1][0] * m.columns[0][2];
	double s2 = m.columns[0][0] * m.columns[1][3] - m.columns[1][0] * m.columns[0][3];
	double s3 = m.columns[0][1] * m.columns[1][2] - m.columns[1][1] * m.columns[0][2];
	double s4 = m.columns[0][1] * m.columns[1][3] - m.columns[1][1] * m.columns[0][3];
	double s5 = m.columns[0][2] * m.columns[1][3] - m.columns[1][2] * m.columns[0][3];
	double c5 = m.columns[2][2] * m.columns[3][3] - m.columns[3][2] * m.columns[2][3];
	double c4 = m.columns[2][1] * m.columns[3][3] - m.columns[3][1] * m.columns[2][3];
	double c3 = m.columns[2][1] * m.columns[3][2] - m.columns[3][1] * m.columns[2][2];
	double c2 = m.columns[2][0] * m.columns[3][3] - m.columns[3][0] * m.columns[2][3];
	double c1 = m.columns[2][0] * m.columns[3][2] - m.columns[3][0] * m.columns[2][2];
	double c0 = m.columns[2][0] * m.columns[3][1] - m.columns[3][0] * m.columns[2][1];
	double det = s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
	double inv = 1.0 / det;
	md4 r;
	r.columns[0][0] = ( m.columns[1][1] * c5 - m.columns[1][2] * c4 + m.columns[1][3] * c3) * inv;
	r.columns[0][1] = (-m.columns[0][1] * c5 + m.columns[0][2] * c4 - m.columns[0][3] * c3) * inv;
	r.columns[0][2] = ( m.columns[3][1] * s5 - m.columns[3][2] * s4 + m.columns[3][3] * s3) * inv;
	r.columns[0][3] = (-m.columns[2][1] * s5 + m.columns[2][2] * s4 - m.columns[2][3] * s3) * inv;
	r.columns[1][0] = (-m.columns[1][0] * c5 + m.columns[1][2] * c2 - m.columns[1][3] * c1) * inv;
	r.columns[1][1] = ( m.columns[0][0] * c5 - m.columns[0][2] * c2 + m.columns[0][3] * c1) * inv;
	r.columns[1][2] = (-m.columns[3][0] * s5 + m.columns[3][2] * s2 - m.columns[3][3] * s1) * inv;
	r.columns[1][3] = ( m.columns[2][0] * s5 - m.columns[2][2] * s2 + m.columns[2][3] * s1) * inv;
	r.columns[2][0] = ( m.columns[1][0] * c4 - m.columns[1][1] * c2 + m.columns[1][3] * c0) * inv;
	r.columns[2][1] = (-m.columns[0][0] * c4 + m.columns[0][1] * c2 - m.columns[0][3] * c0) * inv;
	r.columns[2][2] = ( m.columns[3][0] * s4 - m.columns[3][1] * s2 + m.columns[3][3] * s0) * inv;
	r.columns[2][3] = (-m.columns[2][0] * s4 + m.columns[2][1] * s2 - m.columns[2][3] * s0) * inv;
	r.columns[3][0] = (-m.columns[1][0] * c3 + m.columns[1][1] * c1 - m.columns[1][2] * c0) * inv;
	r.columns[3][1] = ( m.columns[0][0] * c3 - m.columns[0][1] * c1 + m.columns[0][2] * c0) * inv;
	r.columns[3][2] = (-m.columns[3][0] * s3 + m.columns[3][1] * s1 - m.columns[3][2] * s0) * inv;
	r.columns[3][3] = ( m.columns[2][0] * s3 - m.columns[2][1] * s1 + m.columns[2][2] * s0) * inv;
	return r;
}

mf4 __invert_f4(mf4 m)
{
	float s0 = m.columns[0][0] * m.columns[1][1] - m.columns[1][0] * m.columns[0][1];
	float s1 = m.columns[0][0] * m.columns[1][2] - m.columns[1][0] * m.columns[0][2];
	float s2 = m.columns[0][0] * m.columns[1][3] - m.columns[1][0] * m.columns[0][3];
	float s3 = m.columns[0][1] * m.columns[1][2] - m.columns[1][1] * m.columns[0][2];
	float s4 = m.columns[0][1] * m.columns[1][3] - m.columns[1][1] * m.columns[0][3];
	float s5 = m.columns[0][2] * m.columns[1][3] - m.columns[1][2] * m.columns[0][3];
	float c5 = m.columns[2][2] * m.columns[3][3] - m.columns[3][2] * m.columns[2][3];
	float c4 = m.columns[2][1] * m.columns[3][3] - m.columns[3][1] * m.columns[2][3];
	float c3 = m.columns[2][1] * m.columns[3][2] - m.columns[3][1] * m.columns[2][2];
	float c2 = m.columns[2][0] * m.columns[3][3] - m.columns[3][0] * m.columns[2][3];
	float c1 = m.columns[2][0] * m.columns[3][2] - m.columns[3][0] * m.columns[2][2];
	float c0 = m.columns[2][0] * m.columns[3][1] - m.columns[3][0] * m.columns[2][1];
	float det = s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
	float inv = 1.0f / det;
	mf4 r;
	r.columns[0][0] = ( m.columns[1][1] * c5 - m.columns[1][2] * c4 + m.columns[1][3] * c3) * inv;
	r.columns[0][1] = (-m.columns[0][1] * c5 + m.columns[0][2] * c4 - m.columns[0][3] * c3) * inv;
	r.columns[0][2] = ( m.columns[3][1] * s5 - m.columns[3][2] * s4 + m.columns[3][3] * s3) * inv;
	r.columns[0][3] = (-m.columns[2][1] * s5 + m.columns[2][2] * s4 - m.columns[2][3] * s3) * inv;
	r.columns[1][0] = (-m.columns[1][0] * c5 + m.columns[1][2] * c2 - m.columns[1][3] * c1) * inv;
	r.columns[1][1] = ( m.columns[0][0] * c5 - m.columns[0][2] * c2 + m.columns[0][3] * c1) * inv;
	r.columns[1][2] = (-m.columns[3][0] * s5 + m.columns[3][2] * s2 - m.columns[3][3] * s1) * inv;
	r.columns[1][3] = ( m.columns[2][0] * s5 - m.columns[2][2] * s2 + m.columns[2][3] * s1) * inv;
	r.columns[2][0] = ( m.columns[1][0] * c4 - m.columns[1][1] * c2 + m.columns[1][3] * c0) * inv;
	r.columns[2][1] = (-m.columns[0][0] * c4 + m.columns[0][1] * c2 - m.columns[0][3] * c0) * inv;
	r.columns[2][2] = ( m.columns[3][0] * s4 - m.columns[3][1] * s2 + m.columns[3][3] * s0) * inv;
	r.columns[2][3] = (-m.columns[2][0] * s4 + m.columns[2][1] * s2 - m.columns[2][3] * s0) * inv;
	r.columns[3][0] = (-m.columns[1][0] * c3 + m.columns[1][1] * c1 - m.columns[1][2] * c0) * inv;
	r.columns[3][1] = ( m.columns[0][0] * c3 - m.columns[0][1] * c1 + m.columns[0][2] * c0) * inv;
	r.columns[3][2] = (-m.columns[3][0] * s3 + m.columns[3][1] * s1 - m.columns[3][2] * s0) * inv;
	r.columns[3][3] = ( m.columns[2][0] * s3 - m.columns[2][1] * s1 + m.columns[2][2] * s0) * inv;
	return r;
}

mf3 __to_f3(mh3 m)
{
	mf3 r;
	for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r.columns[i][j] = (float)m.columns[i][j];
	return r;
}
mh3 __invert_h3(mh3 m)
{
	mf3 f = __invert_f3(__to_f3(m));
	mh3 r;
	for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r.columns[i][j] = (vhalf)f.columns[i][j];
	return r;
}
mh4 __invert_h4(mh4 m)
{
	mf4 f;
	for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) f.columns[i][j] = (float)m.columns[i][j];
	f = __invert_f4(f);
	mh4 r;
	for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) r.columns[i][j] = (vhalf)f.columns[i][j];
	return r;
}

const char __Libm_version[] = "@(#) Libm-3307.0.1 Aug  2 2025 19:08:37";
