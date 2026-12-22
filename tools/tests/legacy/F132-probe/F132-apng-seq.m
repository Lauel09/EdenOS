/* SPDX-License-Identifier: MPL-2.0 */
/* F132 APNG sequence-number probe: source facts, file/frame properties and
   decoded frame facts for APNGs whose fcTL/fdAT sequence numbers are
   patched. Host rule pinned in Docs/compat/F132.md: an fcTL whose sequence
   number exceeds the fcTL+fdAT chunks before it collapses the animation to
   one frame; a bad fdAT sequence only loses that frame's data (blank). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include "F80-extra-fixtures.h"
#include "F132-seq-fixtures.h"

static struct { const char *n; const unsigned char *b; unsigned long l; unsigned maxFrames; int props; } g_fx[] = {
    {"orig", kFxApng, kFxApngLen, 3, 1},
#define FX(x, nf, pr) {#x, kFxSeq_##x, kFxSeq_##x##Len, nf, pr}
    FX(fixed, 3, 1),
    FX(gapfd, 3, 1),
    FX(dupfd, 3, 1),
    FX(backfd, 3, 1),
    FX(fdonly_bad, 3, 1),
    FX(fc1_bad, 3, 1),
    FX(fc2_bad, 3, 1),
    FX(fc0_bad, 3, 0),
    FX(splitfd1, 3, 1),
#undef FX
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

static double num(CFDictionaryRef d, CFStringRef key)
{
    CFNumberRef n = d ? (CFNumberRef)CFDictionaryGetValue(d, key) : NULL;
    double v = -1;
    if (n && CFGetTypeID(n) == CFNumberGetTypeID()) CFNumberGetValue(n, kCFNumberDoubleType, &v);
    return v;
}

static void source_case(size_t fi)
{
    const char *name = g_fx[fi].n;
    CFDataRef d = CFDataCreate(NULL, g_fx[fi].b, (CFIndex)g_fx[fi].l);
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    if (!s) { printf("F132A SRC %s src=null\n", name); CFRelease(d); return; }
    printf("F132A SRC %s count=%zu type=%d\n", name, CGImageSourceGetCount(s),
           CGImageSourceGetType(s) ? 1 : 0);
    if (g_fx[fi].props) {
        CFDictionaryRef fp = CGImageSourceCopyProperties(s, NULL);
        CFDictionaryRef png = fp ? (CFDictionaryRef)CFDictionaryGetValue(fp, kCGImagePropertyPNGDictionary) : NULL;
        CFArrayRef frames = png ? (CFArrayRef)CFDictionaryGetValue(png, kCGImagePropertyAPNGFrameInfoArray) : NULL;
        printf("F132A FILE %s frames=%ld loop=%g cw=%g ch=%g\n", name,
               frames && CFGetTypeID(frames) == CFArrayGetTypeID() ? (long)CFArrayGetCount(frames) : -1L,
               num(png, kCGImagePropertyAPNGLoopCount),
               num(png, kCGImagePropertyAPNGCanvasPixelWidth),
               num(png, kCGImagePropertyAPNGCanvasPixelHeight));
        if (fp) CFRelease(fp);
    }
    for (unsigned i = 0; i < g_fx[fi].maxFrames; i++) {
        if (g_fx[fi].props) {
            CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(s, i, NULL);
            if (!p) { printf("F132A PROP %s.%u null\n", name, i); }
            else {
                CFDictionaryRef ppng = (CFDictionaryRef)CFDictionaryGetValue(p, kCGImagePropertyPNGDictionary);
                CFBooleanRef ha = (CFBooleanRef)CFDictionaryGetValue(p, kCGImagePropertyHasAlpha);
                printf("F132A PROP %s.%u hasalpha=%d depth=%g pw=%g ph=%g delay=%g udelay=%g interlace=%g\n",
                       name, i, ha ? (CFBooleanGetValue(ha) ? 1 : 0) : -1,
                       num(p, kCGImagePropertyDepth), num(p, kCGImagePropertyPixelWidth),
                       num(p, kCGImagePropertyPixelHeight),
                       num(ppng, kCGImagePropertyAPNGDelayTime),
                       num(ppng, kCGImagePropertyAPNGUnclampedDelayTime),
                       num(ppng, kCGImagePropertyPNGInterlaceType));
                CFRelease(p);
            }
        }
        CGImageRef im = CGImageSourceCreateImageAtIndex(s, i, NULL);
        if (!im) { printf("F132A IMG %s.%u img=null\n", name, i); continue; }
        size_t w = 0, h = 0;
        unsigned char *px = canonical_rgba(im, &w, &h);
        CGBitmapInfo bi = CGImageGetBitmapInfo(im);
        long rawLen = 0;
        unsigned long long rawHash = 0;
        CGDataProviderRef dp = CGImageGetDataProvider(im);
        if (dp) {
            CFDataRef raw = CGDataProviderCopyData(dp);
            if (raw) { rawLen = (long)CFDataGetLength(raw); rawHash = fnv(CFDataGetBytePtr(raw), (size_t)rawLen); CFRelease(raw); }
        }
        printf("F132A IMG %s.%u w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u order=%u hash=%016llx raw=%ld:%016llx\n",
               name, i, CGImageGetWidth(im), CGImageGetHeight(im),
               CGImageGetBitsPerComponent(im), CGImageGetBitsPerPixel(im),
               (unsigned)(bi & kCGBitmapAlphaInfoMask), (unsigned)(bi & kCGBitmapByteOrderMask),
               px ? fnv(px, w * h * 4) : 0ULL, rawLen, rawHash);
        free(px);
        CGImageRelease(im);
    }
    CFRelease(s);
    CFRelease(d);
}

#define RUN_CASE(label, ...) do { \
    printf("F132A MARK %s\n", label); fflush(stdout); \
    pid_t _p = fork(); \
    if (_p == 0) { dup2(1, 2); __VA_ARGS__; fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        printf("F132A CRASH %s sig=%d rc=%d\n", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WEXITSTATUS(_st) : -1); \
} while (0)

int main(void)
{
    for (size_t i = 0; i < NFX; i++) { char lab[32]; snprintf(lab, sizeof lab, "apng-%s", g_fx[i].n); RUN_CASE(lab, source_case(i)); }
    return 0;
}
