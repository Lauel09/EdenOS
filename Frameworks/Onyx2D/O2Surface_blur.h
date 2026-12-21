/* SPDX-License-Identifier: MPL-2.0 */
/*
 * O2Surface_blur.h -- Tight 1-channel (uint8_t) alpha-only separable Gaussian
 * blur and shadow tinting for Onyx2D (arm64 NEON + amd64 SSE2, zero-AVX).
 */
#ifndef O2_SURFACE_BLUR_H
#define O2_SURFACE_BLUR_H

#include <stdint.h>
#include <Onyx2D/O2argb8u.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Compute kernel half-radius ceil(3 * sigma), clamped to [0, 128]. */
int O2SurfaceBlurKernelRadius(float sigma);

/*
 * In-place 1-channel (uint8_t) separable horizontal + vertical Gaussian blur
 * on a tightly bounded `width x height` alpha buffer.
 * Uses zero-extended boundaries so shadows feather cleanly to 0 at edges.
 */
void O2SurfaceBlurAlpha8(uint8_t *alpha, int width, int height, float sigma);

/*
 * Extract alpha channel from an O2argb8u surface (`srcW x srcH`, row stride in
 * pixels `srcStridePx`) into a zero-initialized `dstW x dstH` 1-channel buffer
 * placed at offset `(padX, padY)`.
 */
void O2SurfaceExtractAlpha8FromARGB8U(const O2argb8u *src, int srcW, int srcH, int srcStridePx,
                                      uint8_t *dstAlpha, int dstW, int dstH,
                                      int padX, int padY);

/*
 * Tint a 1-channel `uint8_t` blurred alpha mask by unpremultiplied shadow color
 * `(sr, sg, sb, sa)` into premultiplied `O2argb8u` pixels (`dst`, row stride in
 * pixels `dstStridePx`).
 */
void O2SurfaceTintAlpha8ToARGB8U(const uint8_t *alpha, int width, int height,
                                 uint8_t sr, uint8_t sg, uint8_t sb, uint8_t sa,
                                 O2argb8u *dst, int dstStridePx);

#ifdef __cplusplus
}
#endif

#endif /* O2_SURFACE_BLUR_H */
