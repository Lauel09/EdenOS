/* SPDX-License-Identifier: MPL-2.0 */
/*
 * O2ColorTransformCache.h -- Thread-safe 3-tier color transform cache for Onyx2D.
 *
 * Tier-0: Identity bypass when source and destination color spaces match.
 * Tier-1: Fast sRGB <-> Display P3 3x3 linear matrix + LUT path (arch-neutral C,
 *         zero AVX/AVX2/FMA).
 * Tier-2: Cached LittleCMS 2 (lcms2) transforms for arbitrary ICC profiles,
 *         CMYK, and all four ICC rendering intents.
 */
#ifndef O2_COLOR_TRANSFORM_CACHE_H
#define O2_COLOR_TRANSFORM_CACHE_H

#include <Onyx2D/O2argb8u.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    kO2ColorTransformTier0Identity = 0,
    kO2ColorTransformTier1MatrixLUT = 1,
    kO2ColorTransformTier2LCMS = 2,
} O2ColorTransformTier;

/* Mirrors O2ColorSpaceModel, O2ColorSpaceProfile, and O2ColorRenderingIntent
   values so pure-C callers do not depend on Objective-C headers. */
typedef struct {
    int model;
    int profile;
    const void *iccBytes;
    size_t iccLength;
} O2ColorTransformSpaceDesc;

typedef struct O2ColorTransform *O2ColorTransformRef;

/* Look up or create a cached color transform. Returns a retained reference
   that the caller must release with O2ColorTransformRelease, or NULL if no
   transform can be constructed for the given pair. */
O2ColorTransformRef O2ColorTransformCacheGet(const O2ColorTransformSpaceDesc *src,
                                             const O2ColorTransformSpaceDesc *dst,
                                             int renderingIntent);

O2ColorTransformRef O2ColorTransformRetain(O2ColorTransformRef xform);
void O2ColorTransformRelease(O2ColorTransformRef xform);

O2ColorTransformTier O2ColorTransformGetTier(O2ColorTransformRef xform);
bool O2ColorTransformIsIdentity(O2ColorTransformRef xform);

/* Convert a single color's float components (plus optional trailing alpha).
   CMYK components are in CoreGraphics [0.0, 1.0] range. */
bool O2ColorTransformApplyComponents(O2ColorTransformRef xform, const float *src, size_t srcCount,
                                     float *dst, size_t dstCount);

/* Transform an in-place span of premultiplied 8-bit ARGB pixels (RGB -> RGB). */
void O2ColorTransformApplyARGB8uSpan(O2ColorTransformRef xform, O2argb8u *span, int length);

/* Transform an in-place span of premultiplied float ARGB pixels laid out as
   O2argb32f { a, r, g, b } (RGB -> RGB). */
void O2ColorTransformApplyARGB32fSpan(O2ColorTransformRef xform, float *argbSpan, int length);

/* Convert a span of 8-bit CMYK pixels (4 bytes/pixel: C, M, Y, K) to opaque
   O2argb8u pixels using a Tier-2 lcms2 transform. Returns false if the
   transform is not a CMYK->RGB Tier-2 transform. */
bool O2ColorTransformApplyCMYK8ToARGB8uSpan(O2ColorTransformRef xform, const uint8_t *cmykBytes,
                                            O2argb8u *dstSpan, int length);

/* Evict all cached transforms (existing retained references remain valid until
   released). */
void O2ColorTransformCacheClear(void);

#ifdef __cplusplus
}
#endif

#endif /* O2_COLOR_TRANSFORM_CACHE_H */
