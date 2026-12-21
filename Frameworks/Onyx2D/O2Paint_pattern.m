/*------------------------------------------------------------------------
 *
 * Derivative of the OpenVG 1.0.1 Reference Implementation
 * -------------------------------------
 *
 * Copyright (c) 2007 The Khronos Group Inc.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and /or associated documentation files
 * (the "Materials "), to deal in the Materials without restriction,
 * including without limitation the rights to use, copy, modify, merge,
 * publish, distribute, sublicense, and/or sell copies of the Materials,
 * and to permit persons to whom the Materials are furnished to do so,
 * subject to the following conditions: 
 *
 * The above copyright notice and this permission notice shall be included 
 * in all copies or substantial portions of the Materials. 
 *
 * THE MATERIALS ARE PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
 * DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
 * OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE MATERIALS OR
 * THE USE OR OTHER DEALINGS IN THE MATERIALS.
 *
 *-------------------------------------------------------------------*/
#import <Onyx2D/O2Paint_pattern.h>
#import <Onyx2D/O2Surface.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>

#define O2_PATTERN_CACHE_MAX_ENTRIES 16
#define O2_PATTERN_CACHE_MAX_BYTES   (4u * 1024u * 1024u)

typedef struct {
    O2PatternRef pattern;
    O2Surface   *surface;
    size_t       bytes;
    uint64_t     tick;
} O2PatternCacheEntry;

static pthread_mutex_t     gPatternCacheLock = PTHREAD_MUTEX_INITIALIZER;
static O2PatternCacheEntry gPatternCache[O2_PATTERN_CACHE_MAX_ENTRIES];
static size_t              gPatternCacheBytes = 0;
static uint64_t            gPatternCacheClock = 1;

@implementation O2Paint_pattern

+ (O2Surface *)cachedSurfaceForPattern:(O2PatternRef)pattern {
    if (pattern == nil)
        return nil;

    O2Surface *found = nil;
    pthread_mutex_lock(&gPatternCacheLock);
    for (int i = 0; i < O2_PATTERN_CACHE_MAX_ENTRIES; i++) {
        if (gPatternCache[i].pattern == pattern && gPatternCache[i].surface != nil) {
            gPatternCache[i].tick = ++gPatternCacheClock;
            found = [gPatternCache[i].surface retain];
            break;
        }
    }
    pthread_mutex_unlock(&gPatternCacheLock);
    return found;
}

+ (void)cacheSurface:(O2Surface *)surface forPattern:(O2PatternRef)pattern {
    if (pattern == nil || surface == nil)
        return;

    size_t w = O2ImageGetWidth(surface);
    size_t h = O2ImageGetHeight(surface);
    size_t bytes = w * h * 4u;
    if (bytes == 0 || bytes > O2_PATTERN_CACHE_MAX_BYTES)
        return;

    pthread_mutex_lock(&gPatternCacheLock);
    for (int i = 0; i < O2_PATTERN_CACHE_MAX_ENTRIES; i++) {
        if (gPatternCache[i].pattern == pattern) {
            gPatternCache[i].tick = ++gPatternCacheClock;
            pthread_mutex_unlock(&gPatternCacheLock);
            return;
        }
    }

    while (gPatternCacheBytes + bytes > O2_PATTERN_CACHE_MAX_BYTES) {
        int victim = -1;
        uint64_t oldest = UINT64_MAX;
        for (int i = 0; i < O2_PATTERN_CACHE_MAX_ENTRIES; i++) {
            if (gPatternCache[i].surface != nil && gPatternCache[i].tick < oldest) {
                oldest = gPatternCache[i].tick;
                victim = i;
            }
        }
        if (victim < 0)
            break;
        gPatternCacheBytes -= gPatternCache[victim].bytes;
        [gPatternCache[victim].surface release];
        O2PatternRelease(gPatternCache[victim].pattern);
        gPatternCache[victim].pattern = nil;
        gPatternCache[victim].surface = nil;
        gPatternCache[victim].bytes = 0;
        gPatternCache[victim].tick = 0;
    }

    int slot = -1;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < O2_PATTERN_CACHE_MAX_ENTRIES; i++) {
        if (gPatternCache[i].surface == nil) {
            slot = i;
            break;
        }
        if (gPatternCache[i].tick < oldest) {
            oldest = gPatternCache[i].tick;
            slot = i;
        }
    }

    if (slot >= 0) {
        if (gPatternCache[slot].surface != nil) {
            gPatternCacheBytes -= gPatternCache[slot].bytes;
            [gPatternCache[slot].surface release];
            O2PatternRelease(gPatternCache[slot].pattern);
        }
        gPatternCache[slot].pattern = O2PatternRetain(pattern);
        gPatternCache[slot].surface = [surface retain];
        gPatternCache[slot].bytes = bytes;
        gPatternCache[slot].tick = ++gPatternCacheClock;
        gPatternCacheBytes += bytes;
    }
    pthread_mutex_unlock(&gPatternCacheLock);
}

ONYX2D_STATIC_INLINE O2Float O2WrapPositive(O2Float v, O2Float step) {
    O2Float r = fmodf(v, step);
    if (r < 0.0f)
        r += step;
    if (r >= step)
        r = 0.0f;
    return r;
}

ONYX2D_STATIC_INLINE O2argb8u O2MakeARGB8u(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    O2argb8u out;
    out.r = r; out.g = g; out.b = b; out.a = a;
    return out;
}

ONYX2D_STATIC_INLINE O2argb8u O2ReadTilePixel8u(O2Image *image, int tx, int ty, int w, int h) {
    if (tx < 0 || ty < 0 || tx >= w || ty >= h)
        return O2MakeARGB8u(0, 0, 0, 0);
    O2argb8u tmp;
    O2argb8u *direct = image->_read_argb8u(image, tx, ty, &tmp, 1);
    return (direct != NULL) ? *direct : tmp;
}

ONYX2D_STATIC_INLINE O2argb8u O2SamplePatternPixel8u(O2Paint_pattern *self, O2Float u, O2Float v,
                                                      int imgW, int imgH, O2Float sx, O2Float sy,
                                                      BOOL useBilinear) {
    O2Float tx = O2WrapPositive(u - self->_boundsOrigin.x, sx);
    O2Float ty = O2WrapPositive(v - self->_boundsOrigin.y, sy);

    O2argb8u sample;
    if (!useBilinear) {
        int ix = (int)floorf(tx);
        int iy = imgH - 1 - (int)floorf(ty);
        if (ix < 0 || ix >= imgW || iy < 0 || iy >= imgH)
            return O2MakeARGB8u(0, 0, 0, 0);
        sample = O2ReadTilePixel8u(self->_image, ix, iy, imgW, imgH);
    } else {
        /* Map pattern-space (tx, ty) where ty=0 is bottom to image-space (fx, fy)
           where fy=0 is top. */
        O2Float fx = tx - 0.5f;
        O2Float fy = ((O2Float)imgH - ty) - 0.5f;

        if (tx >= (O2Float)imgW || ty >= (O2Float)imgH)
            return O2MakeARGB8u(0, 0, 0, 0);

        int x0 = (int)floorf(fx);
        int y0 = (int)floorf(fy);
        O2Float wx = fx - (O2Float)x0;
        O2Float wy = fy - (O2Float)y0;
        int x1 = x0 + 1;
        int y1 = y0 + 1;

        /* Wrap bilinear neighbors if tile fills the step cleanly, else clamp to transparent. */
        BOOL wrapX = (fabsf(sx - (O2Float)imgW) < 1e-3f);
        BOOL wrapY = (fabsf(sy - (O2Float)imgH) < 1e-3f);
        if (wrapX) {
            if (x0 < 0) x0 += imgW;
            if (x1 >= imgW) x1 -= imgW;
        }
        if (wrapY) {
            if (y0 < 0) y0 += imgH;
            if (y1 >= imgH) y1 -= imgH;
        }

        O2argb8u c00 = O2ReadTilePixel8u(self->_image, x0, y0, imgW, imgH);
        O2argb8u c10 = O2ReadTilePixel8u(self->_image, x1, y0, imgW, imgH);
        O2argb8u c01 = O2ReadTilePixel8u(self->_image, x0, y1, imgW, imgH);
        O2argb8u c11 = O2ReadTilePixel8u(self->_image, x1, y1, imgW, imgH);

        O2Float w00 = (1.0f - wx) * (1.0f - wy);
        O2Float w10 = wx * (1.0f - wy);
        O2Float w01 = (1.0f - wx) * wy;
        O2Float w11 = wx * wy;

        sample.r = (uint8_t)lrintf(c00.r * w00 + c10.r * w10 + c01.r * w01 + c11.r * w11);
        sample.g = (uint8_t)lrintf(c00.g * w00 + c10.g * w10 + c01.g * w01 + c11.g * w11);
        sample.b = (uint8_t)lrintf(c00.b * w00 + c10.b * w10 + c01.b * w01 + c11.b * w11);
        sample.a = (uint8_t)lrintf(c00.a * w00 + c10.a * w10 + c01.a * w01 + c11.a * w11);
    }

    if (self->_isStencil) {
        unsigned a = sample.a;
        if (a == 0)
            return O2MakeARGB8u(0, 0, 0, 0);
        /* Premultiplied stencilColor8u modulated by stencil alpha a/255 */
        O2argb8u out;
        out.r = (uint8_t)((self->_stencilColor8u.r * a + 127u) / 255u);
        out.g = (uint8_t)((self->_stencilColor8u.g * a + 127u) / 255u);
        out.b = (uint8_t)((self->_stencilColor8u.b * a + 127u) / 255u);
        out.a = (uint8_t)((self->_stencilColor8u.a * a + 127u) / 255u);
        return out;
    }
    return sample;
}

ONYX2D_STATIC int o2pattern_largb8u_PRE(O2Paint *selfX, int x, int y, O2argb8u *span, int length) {
    O2Paint_pattern *self = (O2Paint_pattern *)selfX;
    O2Image *image = self->_image;
    int imgW = (int)O2ImageGetWidth(image);
    int imgH = (int)O2ImageGetHeight(image);
    if (imgW <= 0 || imgH <= 0 || length <= 0) {
        for (int i = 0; i < length; i++)
            span[i] = O2MakeARGB8u(0, 0, 0, 0);
        return length;
    }

    O2Float sx = (self->_xStep > 1e-4f) ? self->_xStep : (O2Float)imgW;
    O2Float sy = (self->_yStep > 1e-4f) ? self->_yStep : (O2Float)imgH;

    O2Point p = O2PointApplyAffineTransform(O2PointMake((O2Float)x + 0.5f, (O2Float)y + 0.5f), self->m_surfaceToPaintMatrix);
    O2Size  d = O2SizeApplyAffineTransform(O2SizeMake(1.0f, 0.0f), self->m_surfaceToPaintMatrix);

    /* Use nearest sampling when axis-aligned with 1:1 scale, bilinear when rotated/scaled. */
    BOOL axisUnit = (fabsf(self->m_surfaceToPaintMatrix.b) < 1e-4f &&
                     fabsf(self->m_surfaceToPaintMatrix.c) < 1e-4f &&
                     fabsf(fabsf(self->m_surfaceToPaintMatrix.a) - 1.0f) < 1e-4f &&
                     fabsf(fabsf(self->m_surfaceToPaintMatrix.d) - 1.0f) < 1e-4f);
    BOOL useBilinear = !axisUnit;

    O2Float u = p.x, v = p.y;
    for (int i = 0; i < length; i++, u += d.width, v += d.height) {
        span[i] = O2SamplePatternPixel8u(self, u, v, imgW, imgH, sx, sy, useBilinear);
    }
    return length;
}

ONYX2D_STATIC int o2pattern_largb32f_PRE(O2Paint *selfX, int x, int y, O2argb32f *span, int length) {
    O2argb8u tmp[256];
    int offset = 0;
    while (offset < length) {
        int chunk = length - offset;
        if (chunk > 256)
            chunk = 256;
        o2pattern_largb8u_PRE(selfX, x + offset, y, tmp, chunk);
        for (int i = 0; i < chunk; i++)
            span[offset + i] = O2argb32fInit(tmp[i].r / 255.0f, tmp[i].g / 255.0f, tmp[i].b / 255.0f, tmp[i].a / 255.0f);
        offset += chunk;
    }
    return length;
}

- initWithImage:(O2Image *)image surfaceToPaintTransform:(O2AffineTransform)xform phase:(O2Size)phase {
    O2AffineTransform m = O2AffineTransformConcat(xform, O2AffineTransformMakeTranslation(-phase.width, -phase.height));
    O2PaintInitWithTransform(self, m);
    _paint_largb8u_PRE = o2pattern_largb8u_PRE;
    _paint_largb32f_PRE = o2pattern_largb32f_PRE;
    _image = [image retain];
    _phase = phase;
    _boundsOrigin = O2PointMake(0, 0);
    _xStep = (O2Float)O2ImageGetWidth(image);
    _yStep = (O2Float)O2ImageGetHeight(image);
    _isStencil = NO;
    _stencilColor = O2argb32fInit(1, 1, 1, 1);
    _stencilColor8u = O2MakeARGB8u(255, 255, 255, 255);
    isOpaque = FALSE;
    return self;
}

- initWithImage:(O2Image *)image
surfaceToPatternTransform:(O2AffineTransform)surfaceToPattern
   boundsOrigin:(O2Point)boundsOrigin
          xStep:(O2Float)xStep
          yStep:(O2Float)yStep
      isStencil:(BOOL)isStencil
   stencilColor:(O2argb32f)stencilColor {
    O2PaintInitWithTransform(self, surfaceToPattern);
    _paint_largb8u_PRE = o2pattern_largb8u_PRE;
    _paint_largb32f_PRE = o2pattern_largb32f_PRE;
    _image = [image retain];
    _phase = O2SizeZero;
    _boundsOrigin = boundsOrigin;
    _xStep = fabsf(xStep);
    _yStep = fabsf(yStep);
    _isStencil = isStencil;
    _stencilColor = stencilColor;

    O2argb32f pre = O2argb32fPremultiply(stencilColor);
    _stencilColor8u.r = (uint8_t)lrintf(RI_CLAMP(pre.r, 0.0f, 1.0f) * 255.0f);
    _stencilColor8u.g = (uint8_t)lrintf(RI_CLAMP(pre.g, 0.0f, 1.0f) * 255.0f);
    _stencilColor8u.b = (uint8_t)lrintf(RI_CLAMP(pre.b, 0.0f, 1.0f) * 255.0f);
    _stencilColor8u.a = (uint8_t)lrintf(RI_CLAMP(pre.a, 0.0f, 1.0f) * 255.0f);
    isOpaque = FALSE;
    return self;
}

- (void)dealloc {
    [_image release];
    [super dealloc];
}

@end
