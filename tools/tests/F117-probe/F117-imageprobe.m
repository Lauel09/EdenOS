/* SPDX-License-Identifier: MPL-2.0 */
/* F117 animation-surface probe: GIF frame compositing (disposal, transparent
   index, per-frame canvas), frame formats and GIF delay properties, plus
   APNG frame counts. Every field is compared exactly against the host. */
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

#include "F80-fixtures.h"
#include "F80-extra-fixtures.h"
#include "F84-fixtures.h"

static void emit(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("F117 ");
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

static unsigned long long fnv(const unsigned char *p, size_t n)
{
    unsigned long long h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}

static void imgfacts(const char *label, CGImageRef img)
{
    if (!img) { emit("%s img=null", label); return; }
    size_t w = 0, h = 0;
    unsigned char *px = canonical_rgba(img, &w, &h);
    CGBitmapInfo bi = CGImageGetBitmapInfo(img);
    emit("%s w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u order=%u hash=%016llx",
         label, CGImageGetWidth(img), CGImageGetHeight(img),
         CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
         (unsigned)(bi & kCGBitmapAlphaInfoMask), (unsigned)(bi & kCGBitmapByteOrderMask),
         px ? fnv(px, w * h * 4) : 0ULL);
    free(px);
}

static CFDataRef file_data(const unsigned char *b, unsigned long n)
{
    return CFDataCreate(NULL, b, (CFIndex)n);
}

static void delay_props(const char *label, CGImageSourceRef s, size_t index, const char *dictKey)
{
    CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(s, index, NULL);
    if (!p) { emit("%s=null", label); return; }
    CFStringRef dk = CFStringCreateWithCString(NULL, dictKey, kCFStringEncodingUTF8);
    CFDictionaryRef sub = dk ? (CFDictionaryRef)CFDictionaryGetValue(p, dk) : NULL;
    if (dk) CFRelease(dk);
    if (!sub) { emit("%s=-", label); CFRelease(p); return; }
    CFNumberRef dt = (CFNumberRef)CFDictionaryGetValue(sub, CFSTR("DelayTime"));
    CFNumberRef ud = (CFNumberRef)CFDictionaryGetValue(sub, CFSTR("UnclampedDelayTime"));
    double d = -1, u = -1;
    if (dt) CFNumberGetValue(dt, kCFNumberDoubleType, &d);
    if (ud) CFNumberGetValue(ud, kCFNumberDoubleType, &u);
    emit("%s d=%.4f u=%.4f", label, d, u);
    CFRelease(p);
}

static void gif_case(const char *name, const unsigned char *b, unsigned long n)
{
    CFDataRef d = file_data(b, n);
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    if (!s) { emit("%s src=null", name); CFRelease(d); return; }
    size_t cnt = CGImageSourceGetCount(s);
    emit("%s count=%zu", name, cnt);
    for (size_t i = 0; i < cnt && i < 4; i++) {
        char lab[64];
        snprintf(lab, sizeof lab, "%s.i%zu", name, i);
        CGImageRef im = CGImageSourceCreateImageAtIndex(s, i, NULL);
        imgfacts(lab, im);
        if (im) CGImageRelease(im);
        snprintf(lab, sizeof lab, "%s.d%zu", name, i);
        delay_props(lab, s, i, "{GIF}");
    }
    CFRelease(s); CFRelease(d);
}

static void apng_count_case(const char *name, const unsigned char *b, unsigned long n)
{
    CFDataRef d = file_data(b, n);
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    if (!s) { emit("%s src=null", name); CFRelease(d); return; }
    emit("%s count=%zu", name, CGImageSourceGetCount(s));
    for (size_t i = 0; i < CGImageSourceGetCount(s) && i < 4; i++) {
        char lab[64];
        snprintf(lab, sizeof lab, "%s.d%zu", name, i);
        delay_props(lab, s, i, "{PNG}");
    }
    CFRelease(s); CFRelease(d);
}

int main(void)
{
    gif_case("gif3", kFxGif3, kFxGif3Len);
    gif_case("gifloop0", kFxGifLoop0, kFxGifLoop0Len);
    apng_count_case("apng", kFxApng, kFxApngLen);
    apng_count_case("apng2", kFx84Apng2, kFx84Apng2Len);
    apng_count_case("apng00", kFx84Apng00, kFx84Apng00Len);
    emit("DONE");
    return 0;
}
