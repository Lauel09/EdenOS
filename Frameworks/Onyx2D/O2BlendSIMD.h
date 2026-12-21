/* SPDX-License-Identifier: MPL-2.0 */
/*
 * O2BlendSIMD.h -- Dual-arch (arm64 NEON + amd64 SSE2/SSSE3, zero-AVX)
 * 8-bit premultiplied ARGB span blenders and coverage compositors for Onyx2D.
 */
#ifndef O2_BLEND_SIMD_H
#define O2_BLEND_SIMD_H

#include <stdint.h>
#include <Onyx2D/O2argb8u.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Blend a span of premultiplied 8-bit pixels in-place into `src[0..length-1]`
 * against `dst[0..length-1]`, matching O2BlendSpan*_8888 calling convention.
 *
 * Supported O2BlendMode values (17 SIMD-accelerated modes):
 *   kO2BlendModeNormal (0), kO2BlendModeMultiply (1), kO2BlendModeScreen (2),
 *   kO2BlendModeDarken (4), kO2BlendModeLighten (5),
 *   kO2BlendModeClear (16), kO2BlendModeCopy (17),
 *   kO2BlendModeSourceIn (18), kO2BlendModeSourceOut (19),
 *   kO2BlendModeSourceAtop (20), kO2BlendModeDestinationOver (21),
 *   kO2BlendModeDestinationIn (22), kO2BlendModeDestinationOut (23),
 *   kO2BlendModeDestinationAtop (24), kO2BlendModeXOR (25),
 *   kO2BlendModePlusDarker (26), kO2BlendModePlusLighter (27).
 *
 * Returns 1 if handled, 0 if mode is not in the 8-bit SIMD set.
 */
int O2BlendSIMD_Span_8888(int blendMode, O2argb8u *src, const O2argb8u *dst, int length);

/* Portable C99 scalar reference (bit-exact with O2BlendSIMD_Span_8888). */
int O2BlendSIMD_SpanScalar_8888(int blendMode, O2argb8u *src, const O2argb8u *dst, int length);

/*
 * Fast SIMD coverage-modulated SourceOver and Copy compositors writing directly
 * into `dst[0..length-1]`, where `coverage` is in [0..256].
 */
void O2BlendSIMD_SoverByCoverage_8888(const O2argb8u *src, O2argb8u *dst, unsigned coverage, int length);
void O2BlendSIMD_SoverByCoverageScalar_8888(const O2argb8u *src, O2argb8u *dst, unsigned coverage, int length);

void O2BlendSIMD_CopyByCoverage_8888(const O2argb8u *src, O2argb8u *dst, unsigned coverage, int length);
void O2BlendSIMD_CopyByCoverageScalar_8888(const O2argb8u *src, O2argb8u *dst, unsigned coverage, int length);

#ifdef __cplusplus
}
#endif

#endif /* O2_BLEND_SIMD_H */
