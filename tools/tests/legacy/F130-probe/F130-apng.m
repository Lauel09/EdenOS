/* SPDX-License-Identifier: MPL-2.0 */
/* F130 APNG frame probe: source facts, APNG file/frame properties and the
   decoded frame image facts (layout + canonical RGBA hash + raw provider
   hash) for the APNG fixtures. The apng fixture's third frame is excluded:
   host sequence-number handling blanks it, see Docs/compat/F130.md. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include "F80-extra-fixtures.h"
#include "F84-fixtures.h"

static struct { const char *n; const unsigned char *b; unsigned long l; unsigned maxFrames; } g_fx[] = {
    {"apng", kFxApng, kFxApngLen, 2},
    {"apng2", kFx84Apng2, kFx84Apng2Len, 4},
    {"apng00", kFx84Apng00, kFx84Apng00Len, 2},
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
    if (!s) { printf("F130A SRC %s src=null\n", name); CFRelease(d); return; }
    printf("F130A SRC %s count=%zu type=%d\n", name, CGImageSourceGetCount(s),
           CGImageSourceGetType(s) ? 1 : 0);
    CFDictionaryRef fp = CGImageSourceCopyProperties(s, NULL);
    CFDictionaryRef png = fp ? (CFDictionaryRef)CFDictionaryGetValue(fp, kCGImagePropertyPNGDictionary) : NULL;
    CFArrayRef frames = png ? (CFArrayRef)CFDictionaryGetValue(png, kCGImagePropertyAPNGFrameInfoArray) : NULL;
    printf("F130A FILE %s frames=%ld loop=%g cw=%g ch=%g\n", name,
           frames && CFGetTypeID(frames) == CFArrayGetTypeID() ? (long)CFArrayGetCount(frames) : -1L,
           num(png, kCGImagePropertyAPNGLoopCount),
           num(png, kCGImagePropertyAPNGCanvasPixelWidth),
           num(png, kCGImagePropertyAPNGCanvasPixelHeight));
    if (fp) CFRelease(fp);
    for (unsigned i = 0; i < g_fx[fi].maxFrames; i++) {
        CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(s, i, NULL);
        if (!p) { printf("F130A PROP %s.%u null\n", name, i); }
        else {
            CFDictionaryRef ppng = (CFDictionaryRef)CFDictionaryGetValue(p, kCGImagePropertyPNGDictionary);
            CFBooleanRef ha = (CFBooleanRef)CFDictionaryGetValue(p, kCGImagePropertyHasAlpha);
            printf("F130A PROP %s.%u hasalpha=%d depth=%g pw=%g ph=%g delay=%g udelay=%g interlace=%g\n",
                   name, i, ha ? (CFBooleanGetValue(ha) ? 1 : 0) : -1,
                   num(p, kCGImagePropertyDepth), num(p, kCGImagePropertyPixelWidth),
                   num(p, kCGImagePropertyPixelHeight),
                   num(ppng, kCGImagePropertyAPNGDelayTime),
                   num(ppng, kCGImagePropertyAPNGUnclampedDelayTime),
                   num(ppng, kCGImagePropertyPNGInterlaceType));
            CFRelease(p);
        }
        CGImageRef im = CGImageSourceCreateImageAtIndex(s, i, NULL);
        if (!im) { printf("F130A IMG %s.%u img=null\n", name, i); continue; }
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
        printf("F130A IMG %s.%u w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u order=%u hash=%016llx raw=%ld:%016llx\n",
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
    printf("F130A MARK %s\n", label); fflush(stdout); \
    pid_t _p = fork(); \
    if (_p == 0) { dup2(1, 2); __VA_ARGS__; fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        printf("F130A CRASH %s sig=%d rc=%d\n", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WEXITSTATUS(_st) : -1); \
} while (0)

int main(void)
{
    for (size_t i = 0; i < NFX; i++) { char lab[32]; snprintf(lab, sizeof lab, "apng-%s", g_fx[i].n); RUN_CASE(lab, source_case(i)); }
    return 0;
}
