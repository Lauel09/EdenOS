/* SPDX-License-Identifier: MPL-2.0 */
/* F123 16-bit PNG incremental probe: per-step status/count/type/props/img
   for truncated incremental feeds of the 16-bit PNG fixtures, plus the
   decoded image facts. Fields are host-golden checked. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include "F80-fixtures.h"
#include "F80-extra-fixtures.h"
#include "F84-fixtures.h"

static struct { const char *n; const unsigned char *b; unsigned long l; } g_fx[] = {
    {"png16rgb", kFxPng16Rgb, kFxPng16RgbLen},
    {"png16rgba", kFxPng16Rgba, kFxPng16RgbaLen},
};
#define NFX (sizeof g_fx / sizeof g_fx[0])

static unsigned long long fnv(const unsigned char *p, size_t n)
{
    unsigned long long h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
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

static void imgfacts(const char *label, CGImageRef img)
{
    if (!img) { printf("P %s img=null\n", label); return; }
    size_t w = 0, h = 0;
    unsigned char *px = canonical_rgba(img, &w, &h);
    CGBitmapInfo bi = CGImageGetBitmapInfo(img);
    printf("P %s w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u order=%u hash=%016llx\n",
         label, CGImageGetWidth(img), CGImageGetHeight(img),
         CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
         (unsigned)(bi & kCGBitmapAlphaInfoMask), (unsigned)(bi & kCGBitmapByteOrderMask),
         px ? fnv(px, w * h * 4) : 0ULL);
    free(px);
}

#define RUN_CASE(label, ...) do { \
    printf("P MARK %s\n", label); fflush(stdout); \
    pid_t _p = fork(); \
    if (_p == 0) { dup2(1, 2); __VA_ARGS__; fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        printf("P CRASH %s sig=%d rc=%d\n", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WEXITSTATUS(_st) : -1); \
    fflush(stdout); \
} while (0)

static void inc_case(size_t fi, const double *fr, int nfr)
{
    const unsigned char *b = g_fx[fi].b; unsigned long n = g_fx[fi].l;
    const char *name = g_fx[fi].n;
    CGImageSourceRef s = CGImageSourceCreateIncremental(NULL);
    printf("P %s start st=%d s0=%d cnt=%zu type=%d\n", name,
           (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0),
           CGImageSourceGetCount(s), CGImageSourceGetType(s) ? 1 : 0);
    for (int i = 0; i < nfr; i++) {
        unsigned long upto = (unsigned long)(n * fr[i]);
        CFDataRef d = CFDataCreate(NULL, b, (CFIndex)upto);
        CGImageSourceUpdateData(s, d, false); CFRelease(d);
        CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(s, 0, NULL);
        CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
        printf("P %s inc%d len=%lu st=%d s0=%d s1=%d cnt=%zu type=%d props=%d img=%d",
               name, i, upto, (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0),
               (int)CGImageSourceGetStatusAtIndex(s, 1), CGImageSourceGetCount(s),
               CGImageSourceGetType(s) ? 1 : 0, p ? 1 : 0, im ? 1 : 0);
        if (im) printf(" w=%zu h=%zu", CGImageGetWidth(im), CGImageGetHeight(im));
        printf("\n");
        char lab[64];
        if (im) {
            snprintf(lab, sizeof lab, "%s.i%d", name, i);
            imgfacts(lab, im);
            CGImageRelease(im);
        }
        if (p) CFRelease(p);
    }
    CFDataRef full = CFDataCreate(NULL, b, (CFIndex)n);
    CGImageSourceUpdateData(s, full, true);
    CFRelease(full);
    CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
    printf("P %s final st=%d s0=%d cnt=%zu img=%d", name,
           (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0),
           CGImageSourceGetCount(s), im ? 1 : 0);
    if (im) printf(" w=%zu h=%zu", CGImageGetWidth(im), CGImageGetHeight(im));
    printf("\n");
    if (im) { char lab[64]; snprintf(lab, sizeof lab, "%s.final", name); imgfacts(lab, im); CGImageRelease(im); }
    CFRelease(s);
}

int main(void)
{
    double fr1[] = {0.02, 0.05, 0.10, 0.20, 0.35, 0.50, 0.70, 0.85, 0.95};
    double fr2[] = {0.20, 0.50, 0.90};
    for (size_t i = 0; i < NFX; i++) {
        char lab[32];
        snprintf(lab, sizeof lab, "inc-%s", g_fx[i].n);
        RUN_CASE(lab, inc_case(i, fr1, 9));
        snprintf(lab, sizeof lab, "inc2-%s", g_fx[i].n);
        RUN_CASE(lab, inc_case(i, fr2, 3));
    }
    printf("P DONE\n");
    return 0;
}
