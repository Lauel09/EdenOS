/* SPDX-License-Identifier: MPL-2.0 */
/* C53 differential probe: libsystem_m surface and behavior (CANON Phase 1).
 * Built once on the macOS host against the host SDK, run on the host for the
 * golden file and in the Eden guest.  Deterministic: hex bits, hashes and
 * booleans only; no addresses, pids or timings. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <dlfcn.h>
#include <math.h>
#include <float.h>
#include <simd/simd.h>

#undef fma
#undef fmod
#undef pow
#undef hypot
#undef nextafter
#undef remainder
#undef atan2
#undef exp10
#undef sinpi
#undef cospi
#undef tanpi
#undef sincos

extern simd_double2 __cos_d2(simd_double2);
extern simd_double2 __sin_d2(simd_double2);
extern simd_float4 __cos_f4(simd_float4);
extern simd_float4 __sin_f4(simd_float4);
extern const char __Libm_version[];

#define P(...) do { printf(__VA_ARGS__); putchar('\n'); } while (0)

static const char *export_names[] = {
	"__ceilf16", "__copysignf16", "__cos_d2", "__cos_f4", "__fabsf16",
	"__floorf16", "__fmaf16", "__fmaxf16", "__fminf16", "__hypotf16",
	"__invert_d2", "__invert_d3", "__invert_d4", "__invert_f2", "__invert_f3",
	"__invert_f4", "__invert_h2", "__invert_h3", "__invert_h4",
	"__Libm_version", "__nextafterf16", "__rintf16", "__roundf16", "__sin_d2",
	"__sin_f4", "__sqrtf16", "__truncf16",
	"_simd_acos_d2", "_simd_acos_f4", "_simd_acosh_d2", "_simd_acosh_f4",
	"_simd_asin_d2", "_simd_asin_f4", "_simd_asinh_d2", "_simd_asinh_f4",
	"_simd_atan_d2", "_simd_atan_f4", "_simd_atan2_d2", "_simd_atan2_f4",
	"_simd_atanh_d2", "_simd_atanh_f4", "_simd_cbrt_d2", "_simd_cbrt_f4",
	"_simd_cos_d2", "_simd_cos_f4", "_simd_cosh_d2", "_simd_cosh_f4",
	"_simd_cospi_d2", "_simd_cospi_f4", "_simd_erf_d2", "_simd_erf_f4",
	"_simd_erfc_d2", "_simd_erfc_f4", "_simd_exp_d2", "_simd_exp_f4",
	"_simd_exp10_d2", "_simd_exp10_f4", "_simd_exp2_d2", "_simd_exp2_f4",
	"_simd_expm1_d2", "_simd_expm1_f4", "_simd_fma_d2", "_simd_fma_f4",
	"_simd_fmod_d2", "_simd_fmod_f4", "_simd_hypot_d2", "_simd_hypot_f4",
	"_simd_incircle_pd2", "_simd_incircle_pf2", "_simd_incircle_ph2",
	"_simd_insphere_pd3", "_simd_insphere_pf3", "_simd_insphere_ph3",
	"_simd_lgamma_d2", "_simd_lgamma_f4", "_simd_log_d2", "_simd_log_f4",
	"_simd_log10_d2", "_simd_log10_f4", "_simd_log1p_d2", "_simd_log1p_f4",
	"_simd_log2_d2", "_simd_log2_f4", "_simd_nextafter_d2", "_simd_nextafter_f4",
	"_simd_orient_pd2", "_simd_orient_pd3", "_simd_orient_pf2", "_simd_orient_pf3",
	"_simd_orient_ph2", "_simd_orient_ph3", "_simd_orient_vd2", "_simd_orient_vd3",
	"_simd_orient_vf2", "_simd_orient_vf3", "_simd_orient_vh2", "_simd_orient_vh3",
	"_simd_pow_d2", "_simd_pow_f4", "_simd_remainder_d2", "_simd_remainder_f4",
	"_simd_round_d2", "_simd_round_f4", "_simd_sin_d2", "_simd_sin_f4",
	"_simd_sincos_d2", "_simd_sincos_f4", "_simd_sincospi_d2", "_simd_sincospi_f4",
	"_simd_sinh_d2", "_simd_sinh_f4", "_simd_sinpi_d2", "_simd_sinpi_f4",
	"_simd_tan_d2", "_simd_tan_f4", "_simd_tanh_d2", "_simd_tanh_f4",
	"_simd_tanpi_d2", "_simd_tanpi_f4", "_simd_tgamma_d2", "_simd_tgamma_f4",
	"matrix_identity_double2x2", "matrix_identity_double3x3",
	"matrix_identity_double4x4", "matrix_identity_float2x2",
	"matrix_identity_float3x3", "matrix_identity_float4x4",
	"matrix_identity_half2x2", "matrix_identity_half3x3",
	"matrix_identity_half4x4",
};

static uint64_t fnv(uint64_t h, uint64_t v)
{
	h ^= v;
	return h * 1099511628211ULL;
}

static uint16_t hcanon(_Float16 x) { uint16_t u; memcpy(&u, &x, 2); if (x != x) return 0x7e00; return u; }
static uint32_t fcanon(float x) { uint32_t u; memcpy(&u, &x, 4); if (x != x) return 0x7fc00000; return u; }
static uint64_t dcanon(double x) { uint64_t u; memcpy(&u, &x, 8); if (x != x) return 0x7ff8000000000000ULL; return u; }

static int within_d(double a, double b, int ulps)
{
	if (a != a && b != b) return 1;
	if (a == b) return 1;
	if (a != a || b != b) return 0;
	double m = fabs(a) > fabs(b) ? fabs(a) : fabs(b);
	int e;
	frexp(m, &e);
	return fabs(a - b) <= ulps * ldexp(1.0, e - 53);
}
static int within_f(float a, float b, int ulps)
{
	if (a != a && b != b) return 1;
	if (a == b) return 1;
	if (a != a || b != b) return 0;
	float m = fabsf(a) > fabsf(b) ? fabsf(a) : fabsf(b);
	int e;
	frexpf(m, &e);
	return fabsf(a - b) <= ulps * ldexpf(1.0f, e - 24);
}
static int within_h(_Float16 a, _Float16 b, int ulps)
{
	if (a != a && b != b) return 1;
	if (a == b) return 1;
	if (a != a || b != b) return 0;
	float af = (float)a, bf = (float)b;
	float m = fabsf(af) > fabsf(bf) ? fabsf(af) : fabsf(bf);
	int e;
	frexpf(m, &e);
	return fabsf(af - bf) <= ulps * ldexpf(1.0f, e - 11);
}

#define H1(fn) do { \
	uint64_t h = 1469598103934665603ULL; \
	for (int i = 0; i < 65536; i++) { _Float16 x; uint16_t u = (uint16_t)i; memcpy(&x, &u, 2); h = fnv(h, hcanon(__##fn(x))); } \
	P("f16 %s %016llx", #fn, (unsigned long long)h); } while (0)
#define H2(fn) do { \
	uint64_t h = 1469598103934665603ULL; \
	for (int i = 0; i < 65536; i++) { _Float16 x; uint16_t u = (uint16_t)i; memcpy(&x, &u, 2); \
		const uint16_t ys[] = { 0x0000, 0x8000, 0x3c00, 0xbc00, 0x7c00, 0x7e00, 0x0001, 0x7bff }; \
		for (unsigned k = 0; k < sizeof ys / sizeof ys[0]; k++) { _Float16 y; memcpy(&y, &ys[k], 2); h = fnv(h, hcanon(__##fn(x, y))); } } \
	P("f16 %s %016llx", #fn, (unsigned long long)h); } while (0)
#define H3(fn) do { \
	uint64_t h = 1469598103934665603ULL; \
	for (int i = 0; i < 65536; i++) { _Float16 x; uint16_t u = (uint16_t)i; memcpy(&x, &u, 2); \
		const uint16_t ys[] = { 0x0000, 0x3c00, 0xbc00, 0x7bff, 0x7e00 }; \
		for (unsigned k = 0; k < sizeof ys / sizeof ys[0]; k++) { _Float16 y, z; memcpy(&y, &ys[k], 2); memcpy(&z, &ys[(k + 2) % 5], 2); h = fnv(h, hcanon(__##fn(x, y, z))); } } \
	P("f16 %s %016llx", #fn, (unsigned long long)h); } while (0)

static simd_double2 d2c[] = { {0.5, 2.0}, {-1.5, 0.25}, {0.0, -0.0}, {3.0, -0.5}, {0.7, 10.0} };
static simd_float4 f4c[] = { {0.5f, 2.0f, -1.5f, 0.25f}, {0.0f, -0.0f, 3.0f, -0.5f}, {-1.0f, 1.0f, 0.0f, 100.0f} };
static simd_half2 h2c[] = { {0.5f16, 2.0f16}, {-1.5f16, 0.25f16}, {0.0f16, -0.0f16} };

#define SIMD_U(vfn, sfn, VT, n, sfx, corpus, nc, wf) do { \
	int ok = 1; \
	for (int c = 0; c < (nc); c++) { VT x = corpus[c]; VT r = _simd_##vfn##_##sfx(x); \
		for (int i = 0; i < (n); i++) if (!wf(r[i], sfn(x[i]), 4)) ok = 0; } \
	P("simd %s_%s lanes %d ok %d", #vfn, #sfx, n, ok); } while (0)
#define SIMD_B(vfn, sfn, VT, n, sfx, corpus, nc, wf) do { \
	int ok = 1; \
	for (int c = 0; c < (nc); c++) { VT x = corpus[c], y = corpus[((nc) - 1) - c]; VT r = _simd_##vfn##_##sfx(x, y); \
		for (int i = 0; i < (n); i++) if (!wf(r[i], sfn(x[i], y[i]), 4)) ok = 0; } \
	P("simd %s_%s lanes %d ok %d", #vfn, #sfx, n, ok); } while (0)

#define D2U(fn) SIMD_U(fn, fn, simd_double2, 2, d2, d2c, 5, within_d)
#define F4U(fn) SIMD_U(fn, fn##f, simd_float4, 4, f4, f4c, 3, within_f)
#define D2B(fn) SIMD_B(fn, fn, simd_double2, 2, d2, d2c, 5, within_d)
#define F4B(fn) SIMD_B(fn, fn##f, simd_float4, 4, f4, f4c, 3, within_f)

static void vec_dump_d2(const char *tag, simd_double2 v) { P("%s %016llx %016llx", tag, (unsigned long long)dcanon(v[0]), (unsigned long long)dcanon(v[1])); }
static void vec_dump_f4(const char *tag, simd_float4 v) { P("%s %08x %08x %08x %08x", tag, fcanon(v[0]), fcanon(v[1]), fcanon(v[2]), fcanon(v[3])); }
static void mat_dump_d2(const char *tag, simd_double2x2 m) { for (int c = 0; c < 2; c++) for (int r = 0; r < 2; r++) P("%s %d %d %016llx", tag, c, r, (unsigned long long)dcanon(m.columns[c][r])); }
static void mat_dump_f2(const char *tag, simd_float2x2 m) { for (int c = 0; c < 2; c++) for (int r = 0; r < 2; r++) P("%s %d %d %08x", tag, c, r, fcanon(m.columns[c][r])); }
static void mat_dump_h2(const char *tag, simd_half2x2 m) { for (int c = 0; c < 2; c++) for (int r = 0; r < 2; r++) P("%s %d %d %04x", tag, c, r, hcanon(m.columns[c][r])); }
static void mat_dump_d3(const char *tag, simd_double3x3 m) { for (int c = 0; c < 3; c++) for (int r = 0; r < 3; r++) P("%s %d %d %016llx", tag, c, r, (unsigned long long)dcanon(m.columns[c][r])); }
static void mat_dump_f3(const char *tag, simd_float3x3 m) { for (int c = 0; c < 3; c++) for (int r = 0; r < 3; r++) P("%s %d %d %08x", tag, c, r, fcanon(m.columns[c][r])); }
static void mat_dump_d4(const char *tag, simd_double4x4 m) { for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) P("%s %d %d %016llx", tag, c, r, (unsigned long long)dcanon(m.columns[c][r])); }
static void mat_dump_f4(const char *tag, simd_float4x4 m) { for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) P("%s %d %d %08x", tag, c, r, fcanon(m.columns[c][r])); }
static void mat_dump_h3(const char *tag, simd_half3x3 m) { for (int c = 0; c < 3; c++) for (int r = 0; r < 3; r++) P("%s %d %d %04x", tag, c, r, hcanon(m.columns[c][r])); }
static void mat_dump_h4(const char *tag, simd_half4x4 m) { for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) P("%s %d %d %04x", tag, c, r, hcanon(m.columns[c][r])); }

int main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	void *lm = dlopen("/usr/lib/system/libsystem_m.dylib", RTLD_NOW);
	if (!lm) { P("dlopen FAIL"); return 1; }

	for (unsigned i = 0; i < sizeof export_names / sizeof export_names[0]; i++)
		P("export %s %d", export_names[i], dlsym(lm, export_names[i]) != NULL);

	H1(fabsf16); H1(sqrtf16); H1(ceilf16); H1(floorf16); H1(rintf16); H1(roundf16); H1(truncf16);
	H2(copysignf16); H2(fmaxf16); H2(fminf16); H2(nextafterf16); H2(hypotf16); H3(fmaf16);

	D2U(acos); F4U(acos); D2U(acosh); F4U(acosh); D2U(asin); F4U(asin); D2U(asinh); F4U(asinh);
	D2U(atan); F4U(atan); D2U(atanh); F4U(atanh); D2U(cbrt); F4U(cbrt); D2U(cos); F4U(cos);
	D2U(cosh); F4U(cosh); D2U(erf); F4U(erf); D2U(erfc); F4U(erfc);
	D2U(exp); F4U(exp); D2U(exp2); F4U(exp2); D2U(expm1); F4U(expm1);
	D2U(lgamma); F4U(lgamma); D2U(log); F4U(log); D2U(log10); F4U(log10); D2U(log1p); F4U(log1p);
	D2U(log2); F4U(log2); D2U(round); F4U(round); D2U(sin); F4U(sin); D2U(sinh); F4U(sinh);
	D2U(tan); F4U(tan); D2U(tanh); F4U(tanh);
	D2U(tgamma); F4U(tgamma);
	D2B(atan2); F4B(atan2); D2B(fmod); F4B(fmod); D2B(hypot); F4B(hypot);
	D2B(nextafter); F4B(nextafter); D2B(pow); F4B(pow); D2B(remainder); F4B(remainder);

	{
		int ok = 1;
		for (int c = 0; c < 5; c++) { simd_double2 x = d2c[c], y = d2c[(c + 1) % 5], z = d2c[(c + 2) % 5];
			simd_double2 r = _simd_fma_d2(x, y, z);
			for (int i = 0; i < 2; i++) if (!within_d(r[i], fma(x[i], y[i], z[i]), 4)) ok = 0; }
		P("simd fma_d2 lanes 2 ok %d", ok);
	}
	{
		int ok = 1;
		for (int c = 0; c < 3; c++) { simd_float4 x = f4c[c], y = f4c[(c + 1) % 3], z = f4c[(c + 2) % 3];
			simd_float4 r = _simd_fma_f4(x, y, z);
			for (int i = 0; i < 4; i++) if (!within_f(r[i], fmaf(x[i], y[i], z[i]), 4)) ok = 0; }
		P("simd fma_f4 lanes 4 ok %d", ok);
	}
	for (int c = 0; c < 5; c++) {
		simd_double2 s, co, s2, c2;
		_simd_sincos_d2(d2c[c], &s, &co);
		s2 = _simd_sin_d2(d2c[c]);
		c2 = _simd_cos_d2(d2c[c]);
		P("sincos_d2 %d sin_ok %d cos_ok %d", c, within_d(s[0], s2[0], 4) && within_d(s[1], s2[1], 4),
		  within_d(co[0], c2[0], 4) && within_d(co[1], c2[1], 4));
	}
	{
		int ok = 1;
		for (int c = 0; c < 5; c++) { simd_double2 x = d2c[c], y = d2c[(c + 1) % 5], z = d2c[(c + 2) % 5];
			simd_double2 r = _simd_fma_d2(x, y, z);
			for (int i = 0; i < 2; i++) if (!within_d(r[i], fma(x[i], y[i], z[i]), 4)) ok = 0; }
		P("simd fma_d2 lanes 2 ok %d", ok);
	}
	{
		int ok = 1;
		for (int c = 0; c < 3; c++) { simd_float4 x = f4c[c], y = f4c[(c + 1) % 3], z = f4c[(c + 2) % 3];
			simd_float4 r = _simd_fma_f4(x, y, z);
			for (int i = 0; i < 4; i++) if (!within_f(r[i], fmaf(x[i], y[i], z[i]), 4)) ok = 0; }
		P("simd fma_f4 lanes 4 ok %d", ok);
	}
	for (int c = 0; c < 5; c++) {
		simd_double2 s, co, s2, c2;
		_simd_sincospi_d2(d2c[c], &s, &co);
		s2 = _simd_sinpi_d2(d2c[c]);
		c2 = _simd_cospi_d2(d2c[c]);
		P("sincospi_d2 %d sin_ok %d cos_ok %d", c, within_d(s[0], s2[0], 4) && within_d(s[1], s2[1], 4),
		  within_d(co[0], c2[0], 4) && within_d(co[1], c2[1], 4));
	}
	for (int c = 0; c < 3; c++) {
		simd_float4 s, co, s2, c2;
		_simd_sincos_f4(f4c[c], &s, &co);
		s2 = _simd_sin_f4(f4c[c]);
		c2 = _simd_cos_f4(f4c[c]);
		int ok = 1;
		for (int i = 0; i < 4; i++) ok = ok && within_f(s[i], s2[i], 4) && within_f(co[i], c2[i], 4);
		P("sincos_f4 %d ok %d", c, ok);
	}
	for (int c = 0; c < 3; c++) {
		simd_float4 s, co, s2, c2;
		_simd_sincospi_f4(f4c[c], &s, &co);
		s2 = _simd_sinpi_f4(f4c[c]);
		c2 = _simd_cospi_f4(f4c[c]);
		int ok = 1;
		for (int i = 0; i < 4; i++) ok = ok && within_f(s[i], s2[i], 4) && within_f(co[i], c2[i], 4);
		P("sincospi_f4 %d ok %d", c, ok);
	}
	{
		int ok = 1;
		for (int c = 0; c < 5; c++) { simd_double2 r = __cos_d2(d2c[c]);
			for (int i = 0; i < 2; i++) if (!within_d(r[i], cos(d2c[c][i]), 4)) ok = 0; }
		P("cos_d2 lanes 2 ok %d", ok);
	}
	{
		int ok = 1;
		for (int c = 0; c < 5; c++) { simd_double2 r = __sin_d2(d2c[c]);
			for (int i = 0; i < 2; i++) if (!within_d(r[i], sin(d2c[c][i]), 4)) ok = 0; }
		P("sin_d2 lanes 2 ok %d", ok);
	}
	{
		int ok = 1;
		for (int c = 0; c < 3; c++) { simd_float4 r = __cos_f4(f4c[c]);
			for (int i = 0; i < 4; i++) if (!within_f(r[i], cosf(f4c[c][i]), 4)) ok = 0; }
		P("cos_f4 lanes 4 ok %d", ok);
	}
	{
		int ok = 1;
		for (int c = 0; c < 3; c++) { simd_float4 r = __sin_f4(f4c[c]);
			for (int i = 0; i < 4; i++) if (!within_f(r[i], sinf(f4c[c][i]), 4)) ok = 0; }
		P("sin_f4 lanes 4 ok %d", ok);
	}

	{
		simd_double2x2 m = {{{1, 2}, {3, 4}}};
		mat_dump_d2("inv_d2", __invert_d2(m));
		simd_float2x2 mf = {{{1, 2}, {3, 4}}};
		mat_dump_f2("inv_f2", __invert_f2(mf));
		simd_half2x2 mh = {{{1, 2}, {3, 4}}};
		mat_dump_h2("inv_h2", __invert_h2(mh));
		simd_double3x3 m3 = {{{1, 0, 2}, {2, 1, 3}, {3, 1, 4}}};
		mat_dump_d3("inv_d3", __invert_d3(m3));
		simd_float3x3 mf3 = {{{1, 0, 2}, {2, 1, 3}, {3, 1, 4}}};
		mat_dump_f3("inv_f3", __invert_f3(mf3));
		simd_double4x4 m4 = {{{1, 1, 0, 0}, {0, 1, 1, 0}, {0, 0, 1, 1}, {0, 0, 0, 1}}};
		mat_dump_d4("inv_d4", __invert_d4(m4));
		simd_float4x4 mf4 = {{{1, 1, 0, 0}, {0, 1, 1, 0}, {0, 0, 1, 1}, {0, 0, 0, 1}}};
		mat_dump_f4("inv_f4", __invert_f4(mf4));
		simd_half4x4 mh4 = {{{1, 1, 0, 0}, {0, 1, 1, 0}, {0, 0, 1, 1}, {0, 0, 0, 1}}};
		mat_dump_h4("inv_h4", __invert_h4(mh4));
	}

	{
		const simd_double2x2 *id2 = &matrix_identity_double2x2;
		const simd_double3x3 *id3 = &matrix_identity_double3x3;
		const simd_double4x4 *id4 = &matrix_identity_double4x4;
		const simd_float2x2 *if2 = &matrix_identity_float2x2;
		const simd_float3x3 *if3 = &matrix_identity_float3x3;
		const simd_float4x4 *if4 = &matrix_identity_float4x4;
		const simd_half2x2 *ih2 = &matrix_identity_half2x2;
		const simd_half3x3 *ih3 = &matrix_identity_half3x3;
		const simd_half4x4 *ih4 = &matrix_identity_half4x4;
		mat_dump_d2("identity_d2", *id2); mat_dump_f2("identity_f2", *if2); mat_dump_h2("identity_h2", *ih2);
		mat_dump_d3("identity_d3", *id3); mat_dump_f3("identity_f3", *if3);
		mat_dump_d4("identity_d4", *id4); mat_dump_f4("identity_f4", *if4); mat_dump_h4("identity_h4", *ih4);
		mat_dump_h3("identity_h3", *ih3);
	}

	{
		simd_float2 a = {3, 5}, b = {7, 11}, c = {-2, 4}, d = {1, 1};
		P("orient_vf2 %08x", fcanon(_simd_orient_vf2(a, b)));
		P("orient_pf2 %08x", fcanon(_simd_orient_pf2(a, b, c)));
		P("incircle_pf2 %08x", fcanon(_simd_incircle_pf2(a, b, c, d)));
		simd_double2 ad = {3, 5}, bd = {7, 11}, cd = {-2, 4}, dd = {1, 1};
		P("orient_vd2 %016llx", (unsigned long long)dcanon(_simd_orient_vd2(ad, bd)));
		P("orient_pd2 %016llx", (unsigned long long)dcanon(_simd_orient_pd2(ad, bd, cd)));
		P("incircle_pd2 %016llx", (unsigned long long)dcanon(_simd_incircle_pd2(ad, bd, cd, dd)));
		simd_half2 ah = {3, 5}, bh = {7, 11}, ch = {1, 2}, dh = {1, 1};
		P("orient_vh2 %04x", hcanon(_simd_orient_vh2(ah, bh)));
		P("orient_ph2 %04x", hcanon(_simd_orient_ph2(ah, bh, ch)));
		P("incircle_ph2 %04x", hcanon(_simd_incircle_ph2(ah, bh, ch, dh)));
		simd_float3 a3 = {1, 2, 3}, b3 = {4, 5, 6}, c3 = {7, 8, 10}, d3p = {1, 1, 1}, e3 = {0, 1, 0};
		P("orient_vf3 %08x", fcanon(_simd_orient_vf3(a3, b3, c3)));
		P("orient_pf3 %08x", fcanon(_simd_orient_pf3(a3, b3, c3, d3p)));
		P("insphere_pf3 %08x", fcanon(_simd_insphere_pf3(a3, b3, c3, d3p, e3)));
		simd_half3 ah3 = {1, 2, 3}, bh3 = {4, 5, 6}, ch3 = {7, 8, 10}, dh3 = {1, 1, 1}, eh3 = {0, 1, 0};
		P("orient_vh3 %04x", hcanon(_simd_orient_vh3(ah3, bh3, ch3)));
		P("orient_ph3 %04x", hcanon(_simd_orient_ph3(ah3, bh3, ch3, dh3)));
		P("insphere_ph3 %04x", hcanon(_simd_insphere_ph3(ah3, bh3, ch3, dh3, eh3)));
		double pb[12] = {1, 2, 3, 0, 4, 5, 6, 0, 7, 8, 10, 0};
		P("orient_vd3 %016llx", (unsigned long long)dcanon(_simd_orient_vd3(pb)));
		double pb4[16] = {1, 2, 3, 0, 4, 5, 6, 0, 7, 8, 10, 0, 1, 1, 1, 0};
		P("orient_pd3 %016llx", (unsigned long long)dcanon(_simd_orient_pd3(pb4)));
		double pb5[20] = {1, 2, 3, 0, 4, 5, 6, 0, 7, 8, 10, 0, 1, 1, 1, 0, 0, 1, 0, 0};
		P("insphere_pd3 %016llx", (unsigned long long)dcanon(_simd_insphere_pd3(pb5)));
	}

	{
		const char *v = __Libm_version;
		P("Libm_version present %d prefix %d", v != NULL, v != NULL && strncmp(v, "@(#) Libm-", 10) == 0);
	}
	P("C53-DONE");
	return 0;
}
