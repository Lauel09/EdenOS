/* SPDX-License-Identifier: MPL-2.0 */
/* F136 ImageIO breadth 18 differential probe: ICC-profile color spaces.
   Decodes PNG (iCCP) and JPEG (APP2 ICC_PROFILE) fixtures carrying system
   ICC profiles, then re-encodes each image to PNG and JPEG and reports the
   color model, profile name, color space model/components, ICC payload
   hash and Exif ColorSpace tag. Gated lines must match the host golden
   exactly; "var " lines are measurements the gate counts but does not
   fail (the host recognizes standard ICC profiles as named ColorSync
   spaces, a known limit already recorded by F124, and carries source
   Exif provenance through CGImage for JPEG-sourced images). */

#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "F136-fixtures.h"

extern CFDataRef CGColorSpaceCopyICCData(CGColorSpaceRef);

static uint64_t fnv64(const unsigned char *p, size_t n) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}

static const char *cstr(CFStringRef s, char *buf, size_t cap) {
    if (s == NULL) return "(null)";
    if (!CFStringGetCString(s, buf, cap, kCFStringEncodingUTF8)) return "(unconv)";
    return buf;
}

static int infoOnly(const char *name) {
    return strstr(name, "srgbicc") != NULL;
}

static int dbgOn(void) {
    static int on = -1;
    if (on < 0) on = getenv("F136_DEBUG") != NULL;
    return on;
}

static void dbgImage(const char *name, const char *kind, CGImageRef im) {
    if (!dbgOn()) return;
    if (!im) { printf("dbg %s %s image=null\n", name, kind); return; }
    CGColorSpaceRef cs = CGImageGetColorSpace(im);
    CFDataRef icc = cs ? CGColorSpaceCopyICCData(cs) : NULL;
    CGDataProviderRef dp = CGImageGetDataProvider(im);
    CFDataRef raw = dp ? CGDataProviderCopyData(dp) : NULL;
    printf("dbg %s %s bpc=%zu bpp=%zu bpr=%zu model=%d alpha=%u bmi=%u rawlen=%ld icclen=%ld\n",
           name, kind, CGImageGetBitsPerComponent(im), CGImageGetBitsPerPixel(im),
           CGImageGetBytesPerRow(im), cs ? (int)CGColorSpaceGetModel(cs) : -1,
           (unsigned)CGImageGetAlphaInfo(im), (unsigned)CGImageGetBitmapInfo(im),
           raw ? (long)CFDataGetLength(raw) : -1, icc ? (long)CFDataGetLength(icc) : -1);
    if (raw) CFRelease(raw);
    if (icc) CFRelease(icc);
}

static void dbgEncoded(const char *name, const char *kind, CFDataRef d) {
    if (!dbgOn()) return;
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    if (len >= 8 && !memcmp(p, "\x89PNG", 4)) {
        printf("dbg %s %s png len=%ld", name, kind, (long)len);
        for (CFIndex pos = 8; pos + 12 <= len; ) {
            uint32_t clen = ((uint32_t)p[pos] << 24) | (p[pos + 1] << 16) | (p[pos + 2] << 8) | p[pos + 3];
            printf(" %.4s=%u", p + pos + 4, clen);
            pos += 12 + clen;
        }
        printf("\n");
    } else if (len >= 2 && p[0] == 0xFF && p[1] == 0xD8) {
        int segs = 0;
        long icc = 0;
        for (CFIndex i = 2; i + 4 <= len; ) {
            if (p[i] != 0xFF) break;
            unsigned char m = p[i + 1];
            if (m == 0xDA || m == 0xD9) break;
            uint32_t sl = ((uint32_t)p[i + 2] << 8) | p[i + 3];
            if (m == 0xE2 && sl >= 16 && !memcmp(p + i + 4, "ICC_PROFILE\0", 12)) { segs++; icc += (long)sl - 16; }
            i += 2 + sl;
        }
        printf("dbg %s %s jpeg len=%ld iccsegs=%d icclen=%ld\n", name, kind, (long)len, segs, icc);
    } else {
        printf("dbg %s %s data len=%ld\n", name, kind, (long)len);
    }
}

/* Profiles the host turns into named ColorSync spaces keep their ICC payload
   behind Apple's profile database, which this tree does not have (F124 known
   limit); for the no-ICC fixtures the fallback space is named sRGB, so its
   payload cannot match. ICC-carrying fixtures gate the payload. */
static int payloadGated(const char *name) {
    return !strstr(name, "noicc") && !strstr(name, "badicc");
}

static void line(const char *name, const char *kind, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void line(const char *name, const char *kind, const char *fmt, ...) {
    char body[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(body, sizeof body, fmt, ap);
    va_end(ap);
    printf("%s%s %s %s\n", infoOnly(name) ? "var " : "", name, kind, body);
}

static void propsline(const char *name, const char *kind, CFDictionaryRef d) {
    int depth = -1, hasAlpha = -1;
    char cm[128] = "(null)", pn[256] = "(null)";
    if (d) {
        CFNumberRef n = CFDictionaryGetValue(d, kCGImagePropertyDepth);
        if (n) CFNumberGetValue(n, kCFNumberIntType, &depth);
        CFBooleanRef b = CFDictionaryGetValue(d, kCGImagePropertyHasAlpha);
        if (b) hasAlpha = CFBooleanGetValue(b);
        cstr(CFDictionaryGetValue(d, kCGImagePropertyColorModel), cm, sizeof cm);
        cstr(CFDictionaryGetValue(d, kCGImagePropertyProfileName), pn, sizeof pn);
    }
    line(name, kind, "colorModel=%s depth=%d profileName=%s hasAlpha=%d", cm, depth, pn, hasAlpha);
}

static void csline(const char *name, const char *kind, CGColorSpaceRef cs) {
    if (cs == NULL) { line(name, kind, "cs=null"); return; }
    CFDataRef icc = CGColorSpaceCopyICCData(cs);
    char body[512];
    snprintf(body, sizeof body, "model=%d ncomp=%zu icclen=%ld icchash=%016llx",
             (int)CGColorSpaceGetModel(cs), CGColorSpaceGetNumberOfComponents(cs),
             icc ? (long)CFDataGetLength(icc) : -1,
             icc ? (unsigned long long)fnv64(CFDataGetBytePtr(icc), CFDataGetLength(icc)) : 0ULL);
    if (payloadGated(name) && !infoOnly(name)) printf("%s %s %s\n", name, kind, body);
    else printf("var %s %s %s\n", name, kind, body);
    CFStringRef nm = CGColorSpaceCopyName(cs);
    char nb[256];
    printf("var %s %s-name name=%s\n", name, kind, cstr(nm, nb, sizeof nb));
    if (nm) CFRelease(nm);
    if (icc) CFRelease(icc);
}

static int exifColorSpace(CFDictionaryRef d) {
    CFDictionaryRef ex = d ? (CFDictionaryRef)CFDictionaryGetValue(d, kCGImagePropertyExifDictionary) : NULL;
    CFNumberRef n = ex ? (CFNumberRef)CFDictionaryGetValue(ex, kCGImagePropertyExifColorSpace) : NULL;
    int v = -100;
    if (n) CFNumberGetValue(n, kCFNumberIntType, &v);
    return v;
}

static void encode(const char *name, const char *kind, CGImageRef im, CFStringRef type, int gateExif) {
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, type, 1, NULL);
    if (!dst) { line(name, kind, "dst=null"); CFRelease(out); return; }
    CGImageDestinationAddImage(dst, im, NULL);
    bool ok = CGImageDestinationFinalize(dst);
    CFRelease(dst);
    line(name, kind, "ok=%d", ok);
    if (ok) dbgEncoded(name, kind, out);
    if (ok) {
        CGImageSourceRef rs = CGImageSourceCreateWithData(out, NULL);
        CFDictionaryRef p = rs ? CGImageSourceCopyPropertiesAtIndex(rs, 0, NULL) : NULL;
        propsline(name, kind, p);
        CGImageRef ri = rs ? CGImageSourceCreateImageAtIndex(rs, 0, NULL) : NULL;
        csline(name, kind, ri ? CGImageGetColorSpace(ri) : NULL);
        if (gateExif) line(name, kind, "exifCS=%d", exifColorSpace(p));
        else printf("var %s %s exifCS=%d\n", name, kind, exifColorSpace(p));
        if (ri) CGImageRelease(ri);
        if (p) CFRelease(p);
        if (rs) CFRelease(rs);
    }
    CFRelease(out);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    for (unsigned i = 0; i < F136_FIXTURE_COUNT; i++) {
        const f136fixture *fx = &kFixtures[i];
        CFDataRef data = CFDataCreate(NULL, fx->bytes, (CFIndex)fx->len);
        CGImageSourceRef src = CGImageSourceCreateWithData(data, NULL);
        printf("%s%s\n", infoOnly(fx->name) ? "var " : "", fx->name);
        if (src) {
            char tb[128];
            line(fx->name, "src", "count=%zu type=%s", CGImageSourceGetCount(src),
                 cstr(CGImageSourceGetType(src), tb, sizeof tb));
            CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(src, 0, NULL);
            propsline(fx->name, "props", p);
            CGImageRef im = CGImageSourceCreateImageAtIndex(src, 0, NULL);
            dbgImage(fx->name, "cs", im);
            csline(fx->name, "cs", im ? CGImageGetColorSpace(im) : NULL);
            if (im) {
                encode(fx->name, "enc-png", im, CFSTR("public.png"), 1);
                encode(fx->name, "enc-jpeg", im, CFSTR("public.jpeg"),
                       strncmp(fx->name, "png-", 4) == 0);
                CGImageRelease(im);
            }
            if (p) CFRelease(p);
            CFRelease(src);
        } else {
            line(fx->name, "src", "src=null");
        }
        CFRelease(data);
    }
    if (dbgOn()) printf("F136-DEBUG-END\n");
    return 0;
}
