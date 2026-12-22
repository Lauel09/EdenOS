/* SPDX-License-Identifier: MPL-2.0 */
/* F126 16-bit PNG incremental probe: byte-exact truncated feeds of the
   16-bit PNG fixtures (plus an 8-bit control) around the IDAT boundaries,
   per-step status/count/type/props/img, image facts (layout + canonical
   RGBA hash) and the final decode facts. Fields are host-golden checked. */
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
    {"png16gray", kFxPng16Gray, kFxPng16GrayLen},
    {"png8alpha", kFxPngAlpha, kFxPngAlphaLen},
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
    long rawLen = 0;
    unsigned long long rawHash = 0;
    CGDataProviderRef dp = CGImageGetDataProvider(img);
    if (dp) {
        CFDataRef raw = CGDataProviderCopyData(dp);
        if (raw) {
            rawLen = (long)CFDataGetLength(raw);
            rawHash = fnv(CFDataGetBytePtr(raw), (size_t)rawLen);
            CFRelease(raw);
        }
    }
    printf("P %s w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u order=%u hash=%016llx raw=%ld:%016llx\n",
         label, CGImageGetWidth(img), CGImageGetHeight(img),
         CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
         (unsigned)(bi & kCGBitmapAlphaInfoMask), (unsigned)(bi & kCGBitmapByteOrderMask),
         px ? fnv(px, w * h * 4) : 0ULL, rawLen, rawHash);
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

static uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* Feed lengths: a fixed sweep plus marks around the IDAT chunk (header,
   payload start/end, chunk end) and the IEND, each with small offsets. */
static int feed_lengths(const unsigned char *b, unsigned long n, unsigned long *v)
{
    static const unsigned long fixed[] = {
        8, 16, 24, 32, 33, 36, 40, 41, 44, 45, 48, 52, 56, 60, 64, 65, 72, 73,
        80, 88, 96, 104, 112, 120, 128, 140, 160, 180, 200, 229, 256, 300, 320, 340
    };
    unsigned long marks[16];
    int nm = 0, cnt = 0;
    for (unsigned long i = 0; i < sizeof fixed / sizeof fixed[0]; i++)
        if (fixed[i] < n) v[cnt++] = fixed[i];
    unsigned long pos = 8;
    while (pos + 8 <= n) {
        unsigned long clen = be32(b + pos);
        if (!memcmp(b + pos + 4, "IDAT", 4)) {
            marks[nm++] = pos + 8;          /* payload start */
            marks[nm++] = pos + 8 + clen;   /* payload end */
            marks[nm++] = pos + 12 + clen;  /* chunk end */
        }
        if (!memcmp(b + pos + 4, "IEND", 4)) break;
        pos += 12 + clen;
    }
    marks[nm++] = n - 12;
    marks[nm++] = n - 1;
    for (int i = 0; i < nm; i++) {
        int offs[] = {-3, -2, -1, 0, 1, 2, 3, 8};
        for (int k = 0; k < 8; k++) {
            long x = (long)marks[i] + offs[k];
            if (x >= 1 && (unsigned long)x < n) v[cnt++] = (unsigned long)x;
        }
    }
    for (int i = 0; i < cnt; i++)
        for (int j = i + 1; j < cnt; j++)
            if (v[j] < v[i]) { unsigned long t = v[i]; v[i] = v[j]; v[j] = t; }
    int out = 0;
    for (int i = 0; i < cnt; i++)
        if (out == 0 || v[i] != v[out - 1]) v[out++] = v[i];
    return out;
}

static void inc_case(size_t fi)
{
    const unsigned char *b = g_fx[fi].b; unsigned long n = g_fx[fi].l;
    const char *name = g_fx[fi].n;
    unsigned long lens[128];
    int nl = feed_lengths(b, n, lens);
    CGImageSourceRef s = CGImageSourceCreateIncremental(NULL);
    printf("P %s start st=%d s0=%d cnt=%zu type=%d\n", name,
           (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0),
           CGImageSourceGetCount(s), CGImageSourceGetType(s) ? 1 : 0);
    for (int i = 0; i < nl; i++) {
        unsigned long upto = lens[i];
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
        if (im) {
            char lab[64];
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
    for (size_t i = 0; i < NFX; i++) {
        char lab[32];
        snprintf(lab, sizeof lab, "inc-%s", g_fx[i].n);
        RUN_CASE(lab, inc_case(i));
    }
    printf("P DONE\n");
    return 0;
}
