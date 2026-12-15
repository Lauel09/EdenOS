/* SPDX-License-Identifier: MPL-2.0 */
/* F110 probe: CGImageSourceCreateThumbnailAtIndex option matrix.
   Runs on the macOS host and in the ravynOS guest; every line starts
   with "F110 " and is compared against the host golden. */
#import <ImageIO/ImageIO.h>
#import <ImageIO/CGImageSource.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "F80-fixtures.h"
#include "F80-extra-fixtures.h"
#include "F84-fixtures.h"

static void emit(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("F110 ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static unsigned char *canonical_rgba(CGImageRef img, size_t *wOut, size_t *hOut)
{
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    if (!w || !h) return NULL;
    unsigned char *buf = calloc(w * h * 4, 1);
    if (!buf) return NULL;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, w * 4, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!ctx) { free(buf); return NULL; }
    CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), img);
    CGContextRelease(ctx);
    *wOut = w; *hOut = h;
    return buf;
}

static void facts(const char *label, CGImageRef img)
{
    if (!img) { emit("%s nil", label); return; }
    size_t w = 0, h = 0;
    unsigned char *px = canonical_rgba(img, &w, &h);
    CGBitmapInfo bi = CGImageGetBitmapInfo(img);
    char mean[64] = "mean=-";
    if (px && w && h) {
        double s[4] = {0, 0, 0, 0};
        for (size_t i = 0; i < w * h; i++) for (int c = 0; c < 4; c++) s[c] += px[i * 4 + c];
        snprintf(mean, sizeof mean, "mean=%d,%d,%d,%d",
            (int)(s[0] / (w * h) + 0.5), (int)(s[1] / (w * h) + 0.5),
            (int)(s[2] / (w * h) + 0.5), (int)(s[3] / (w * h) + 0.5));
    }
    emit("%s w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u order=%u %s",
         label, CGImageGetWidth(img), CGImageGetHeight(img),
         CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
         (unsigned)(bi & kCGBitmapAlphaInfoMask), (unsigned)(bi & kCGBitmapByteOrderMask), mean);
    free(px);
}

int main(void)
{
    struct { const char *name; const unsigned char *b; unsigned long n; } fx[] = {
        {"jpg1", kFxJpegPlain, kFxJpegPlainLen},
        {"jpg6", kFxJpegO6, kFxJpegO6Len},
        {"pngrgb", kFxPng16Rgb, kFxPng16RgbLen},
        {"pngrgba", kFxPng16Rgba, kFxPng16RgbaLen},
        {"gif3", kFxGif3, kFxGif3Len},
        {"apng2", kFx84Apng2, kFx84Apng2Len},
    };
    struct { const char *n; int absent, always, maxpx, transform; } cs[] = {
        {"def", 0, 0, -1, 0},
        {"abs", 1, 0, -1, 0},
        {"alw", 0, 1, -1, 0},
        {"tr", 0, 0, -1, 1},
        {"max0", 0, 0, 0, 0},
        {"mx6", 0, 0, 6, 0},
        {"mx6t", 0, 0, 6, 1},
        {"mx100t", 0, 0, 100, 1},
        {"mxneg", 0, 0, -3, 0},
        {"alwmx100t", 0, 1, 100, 1},
        {"alwmxneg", 0, 1, -3, 0},
    };
    for (size_t i = 0; i < sizeof fx / sizeof fx[0]; i++) {
        CFDataRef data = CFDataCreate(NULL, fx[i].b, (CFIndex)fx[i].n);
        CGImageSourceRef src = data ? CGImageSourceCreateWithData(data, NULL) : NULL;
        char label[96];
        snprintf(label, sizeof label, "src.%s.img0", fx[i].name);
        facts(label, src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL);
        for (size_t c = 0; c < sizeof cs / sizeof cs[0]; c++) {
            CFMutableDictionaryRef o = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            if (cs[c].absent) CFDictionarySetValue(o, kCGImageSourceCreateThumbnailFromImageIfAbsent, kCFBooleanTrue);
            if (cs[c].always) CFDictionarySetValue(o, kCGImageSourceCreateThumbnailFromImageAlways, kCFBooleanTrue);
            if (cs[c].maxpx >= 0) {
                int v = cs[c].maxpx;
                CFNumberRef num = CFNumberCreate(NULL, kCFNumberIntType, &v);
                CFDictionarySetValue(o, kCGImageSourceThumbnailMaxPixelSize, num);
                CFRelease(num);
            }
            if (cs[c].transform) CFDictionarySetValue(o, kCGImageSourceCreateThumbnailWithTransform, kCFBooleanTrue);
            CGImageRef t = src ? CGImageSourceCreateThumbnailAtIndex(src, 0, o) : NULL;
            snprintf(label, sizeof label, "thumb.%s.%s", fx[i].name, cs[c].n);
            facts(label, t);
            if (t) CGImageRelease(t);
            CFRelease(o);
        }
        if (src) CFRelease(src);
        CFRelease(data);
    }
    return 0;
}
