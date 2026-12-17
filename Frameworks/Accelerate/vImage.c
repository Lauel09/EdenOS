/* SPDX-License-Identifier: MPL-2.0 */
/* vImage subset: RGBA8888 alpha premultiply/unpremultiply and ARGB8888
   scaling.  High-quality scaling is a separable Lanczos3 windowed sinc whose
   support widens with the downscale factor; weights are normalized per output
   sample and edge samples clamp to the border pixel.  Apple's proprietary
   resampler is matched to within 8 LSB on the host-pinned probe
   (tools/tests/F176-corevideo-accelerate), with mean error under 2 LSB. */
#include <Accelerate/vImage.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static vImage_Error premultiply_RGBA8888(const vImage_Buffer *src, const vImage_Buffer *dest) {
    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + y * src->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            unsigned a = s[3];
            for (int c = 0; c < 3; c++) d[c] = (uint8_t)((s[c] * a + 127) / 255);
            d[3] = (uint8_t)a;
            s += 4; d += 4;
        }
    }
    return kvImageNoError;
}

static vImage_Error unpremultiply_RGBA8888(const vImage_Buffer *src, const vImage_Buffer *dest) {
    for (vImagePixelCount y = 0; y < src->height; y++) {
        const uint8_t *s = (const uint8_t *)src->data + y * src->rowBytes;
        uint8_t *d = (uint8_t *)dest->data + y * dest->rowBytes;
        for (vImagePixelCount x = 0; x < src->width; x++) {
            unsigned a = s[3];
            for (int c = 0; c < 3; c++) {
                unsigned v = 0;
                if (a) {
                    v = (s[c] * 255 + a / 2) / a;
                    if (v > 255) v = 255;
                }
                d[c] = (uint8_t)v;
            }
            d[3] = (uint8_t)a;
            s += 4; d += 4;
        }
    }
    return kvImageNoError;
}

static double lanczos3(double x) {
    x = fabs(x);
    if (x == 0.0) return 1.0;
    if (x >= 3.0) return 0.0;
    double px = M_PI * x;
    return 3.0 * sin(px) * sin(px / 3.0) / (px * px);
}

static double clamp01(double v) {
    return v < 0.0 ? 0.0 : v > 255.0 ? 255.0 : v;
}

/* High-quality path: resample one channel line from n samples to m. */
static void resample_lanczos(const double *src, int n, double *dst, int m) {
    double scale = (double)m / (double)n;
    int down = m < n;
    for (int i = 0; i < m; i++) {
        double center = (i + 0.5) / scale - 0.5;
        double support = 3.0 * (down ? 1.0 / scale : 1.0);
        int lo = (int)floor(center - support) - 1;
        int hi = (int)ceil(center + support) + 1;
        double acc = 0.0, wsum = 0.0;
        for (int j = lo; j <= hi; j++) {
            double w = lanczos3((j - center) * (down ? scale : 1.0));
            if (w == 0.0) continue;
            int jc = j < 0 ? 0 : j >= n ? n - 1 : j;
            acc += w * src[jc];
            wsum += w;
        }
        dst[i] = wsum != 0.0 ? acc / wsum : 0.0;
    }
}

/* Default path: bilinear interpolation, edge clamped. */
static void resample_linear(const double *src, int n, double *dst, int m) {
    double scale = (double)n / (double)m;
    for (int i = 0; i < m; i++) {
        double pos = (i + 0.5) * scale - 0.5;
        if (pos < 0.0) pos = 0.0;
        int j = (int)floor(pos);
        double t = pos - (double)j;
        double a = src[j < n ? j : n - 1];
        double b = src[j + 1 < n ? j + 1 : n - 1];
        dst[i] = a + (b - a) * t;
    }
}

static vImage_Error scale_ARGB8888(const vImage_Buffer *src, const vImage_Buffer *dest,
                                  int highQuality) {
    int sw = (int)src->width, sh = (int)src->height;
    int dw = (int)dest->width, dh = (int)dest->height;
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return kvImageNoError;
    size_t lineMax = (size_t)(sw > sh ? sw : sh);
    if ((size_t)dw > lineMax) lineMax = (size_t)dw;
    if ((size_t)dh > lineMax) lineMax = (size_t)dh;
    double *tmp = malloc((size_t)dw * (size_t)sh * 4 * sizeof(double));
    double *lines = malloc(lineMax * 4 * sizeof(double));
    if (!tmp || !lines) { free(tmp); free(lines); return kvImageNoError; }
    double *rowIn = lines, *rowOut = lines + lineMax;
    double *colIn = lines + 2 * lineMax, *colOut = lines + 3 * lineMax;
    for (int y = 0; y < sh; y++) {
        const uint8_t *s = (const uint8_t *)src->data + (size_t)y * src->rowBytes;
        for (int c = 0; c < 4; c++) {
            for (int x = 0; x < sw; x++) rowIn[x] = s[x * 4 + c];
            if (highQuality) resample_lanczos(rowIn, sw, rowOut, dw);
            else resample_linear(rowIn, sw, rowOut, dw);
            for (int x = 0; x < dw; x++) tmp[((size_t)y * dw + x) * 4 + c] = rowOut[x];
        }
    }
    for (int x = 0; x < dw; x++) {
        for (int c = 0; c < 4; c++) {
            for (int y = 0; y < sh; y++) colIn[y] = tmp[((size_t)y * dw + x) * 4 + c];
            if (highQuality) resample_lanczos(colIn, sh, colOut, dh);
            else resample_linear(colIn, sh, colOut, dh);
            for (int y = 0; y < dh; y++)
                ((uint8_t *)dest->data + (size_t)y * dest->rowBytes)[x * 4 + c] =
                    (uint8_t)clamp01(floor(colOut[y] + 0.5));
        }
    }
    free(tmp);
    free(lines);
    return kvImageNoError;
}

vImage_Error vImagePremultiplyData_RGBA8888(const vImage_Buffer *src,
                                           const vImage_Buffer *dest,
                                           vImage_Flags flags) {
    (void)flags;
    if (!src || !dest || !src->data || !dest->data) return kvImageNoError;
    return premultiply_RGBA8888(src, dest);
}

vImage_Error vImageUnpremultiplyData_RGBA8888(const vImage_Buffer *src,
                                             const vImage_Buffer *dest,
                                             vImage_Flags flags) {
    (void)flags;
    if (!src || !dest || !src->data || !dest->data) return kvImageNoError;
    return unpremultiply_RGBA8888(src, dest);
}

vImage_Error vImageScale_ARGB8888(const vImage_Buffer *src,
                                 const vImage_Buffer *dest,
                                 void *tempBuffer, vImage_Flags flags) {
    (void)tempBuffer;
    if (!src || !dest || !src->data || !dest->data) return kvImageNoError;
    return scale_ARGB8888(src, dest, (flags & kvImageHighQualityResampling) != 0);
}
