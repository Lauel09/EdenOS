/* SPDX-License-Identifier: MPL-2.0 */
/* F101 ImageIO breadth probe: destination MaxPixelSize upscaling,
   CopyImageSource lifecycle/count rules, AddImageFromSourceWithMetadata
   nil-metadata source property preservation. Host golden is authoritative. */
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include "F80-fixtures.h"
#include "F80-extra-fixtures.h"
#include "F84-fixtures.h"

extern const CFStringRef kCGImageSourceThumbnailMaxPixelSize;
extern const CFStringRef kCGImageSourceSubsampleFactor;
void CGImageDestinationAddImageFromSourceWithMetadata(CGImageDestinationRef, CGImageSourceRef, size_t, CGImageMetadataRef, CFDictionaryRef);
bool CGImageDestinationCopyImageSource(CGImageDestinationRef, CGImageSourceRef, CFDictionaryRef, CFErrorRef *);

static void emit(const char *fmt, ...)
{
    char buf[1024]; va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    printf("F101 %s\n", buf); fflush(stdout);
}

#define JPG CFSTR("public.jpeg")
#define PNGT CFSTR("public.png")

static CFMutableDictionaryRef mkdict(void) { return CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); }
static void setnum(CFMutableDictionaryRef d, CFStringRef k, long v)
{
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberLongType, &v);
    CFDictionarySetValue(d, k, n); CFRelease(n);
}
static void setstr(CFMutableDictionaryRef d, const char *k, const char *v)
{
    CFStringRef kk = CFStringCreateWithCString(NULL, k, kCFStringEncodingUTF8);
    CFStringRef vv = CFStringCreateWithCString(NULL, v, kCFStringEncodingUTF8);
    CFDictionarySetValue(d, kk, vv); CFRelease(kk); CFRelease(vv);
}
static char *cstr(CFTypeRef t)
{
    if (!t) return strdup("-");
    if (CFGetTypeID(t) == CFStringGetTypeID()) {
        char b[256] = ""; CFStringGetCString((CFStringRef)t, b, sizeof b, kCFStringEncodingUTF8);
        return strdup(b);
    }
    if (CFGetTypeID(t) == CFNumberGetTypeID()) {
        long v = 0; CFNumberGetValue((CFNumberRef)t, kCFNumberLongType, &v);
        char b[64]; snprintf(b, sizeof b, "%ld", v); return strdup(b);
    }
    return strdup("?");
}
static CGImageRef make_pattern(size_t w, size_t h)
{
    unsigned char *buf = calloc(w * h * 4, 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, w * 4, cs, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    for (size_t y = 0; y < h; y++) for (size_t x = 0; x < w; x++) {
        CGContextSetRGBFillColor(ctx, (x * 17 % 256) / 255.0, (y * 29 % 256) / 255.0, ((x + y) * 11 % 256) / 255.0, 1);
        CGContextFillRect(ctx, CGRectMake(x, y, 1, 1));
    }
    CGImageRef img = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx); free(buf); return img;
}

static void maxpx_case(const char *nm, size_t w, size_t h, long max, CFStringRef type, int viaMeta)
{
    CGImageRef pat = make_pattern(w, h);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef d = CGImageDestinationCreateWithData(out, type, 1, NULL);
    CFMutableDictionaryRef o = mkdict();
    setnum(o, CFSTR("kCGImageDestinationImageMaxPixelSize"), max);
    if (d && pat) {
        if (viaMeta) CGImageDestinationAddImageAndMetadata(d, pat, NULL, o);
        else CGImageDestinationAddImage(d, pat, o);
    }
    BOOL fin = d ? CGImageDestinationFinalize(d) : NO;
    size_t ow = 0, oh = 0;
    if (fin && CFDataGetLength(out)) {
        CGImageSourceRef s = CGImageSourceCreateWithData(out, NULL);
        CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, 0, NULL) : NULL;
        if (im) { ow = CGImageGetWidth(im); oh = CGImageGetHeight(im); CGImageRelease(im); }
        if (s) CFRelease(s);
    }
    emit("maxpx_%s fin=%d w=%zu h=%zu", nm, fin ? 1 : 0, ow, oh);
    CFRelease(o); if (pat) CGImageRelease(pat); if (d) CFRelease(d); CFRelease(out);
}
static void maxpx_str_case(const char *nm, size_t w, size_t h)
{
    CGImageRef pat = make_pattern(w, h);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef d = CGImageDestinationCreateWithData(out, PNGT, 1, NULL);
    CFMutableDictionaryRef o = mkdict();
    setstr(o, "kCGImageDestinationImageMaxPixelSize", "x");
    if (d && pat) CGImageDestinationAddImage(d, pat, o);
    BOOL fin = d ? CGImageDestinationFinalize(d) : NO;
    size_t ow = 0, oh = 0;
    if (fin && CFDataGetLength(out)) {
        CGImageSourceRef s = CGImageSourceCreateWithData(out, NULL);
        CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, 0, NULL) : NULL;
        if (im) { ow = CGImageGetWidth(im); oh = CGImageGetHeight(im); CGImageRelease(im); }
        if (s) CFRelease(s);
    }
    emit("maxpx_%s fin=%d w=%zu h=%zu", nm, fin ? 1 : 0, ow, oh);
    CFRelease(o); if (pat) CGImageRelease(pat); if (d) CFRelease(d); CFRelease(out);
}

static void copy_lifecycle(const char *nm, CFDataRef src, CFStringRef type, size_t count, int adds, int finals)
{
    CGImageSourceRef s = CGImageSourceCreateWithData(src, NULL);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef d = CGImageDestinationCreateWithData(out, type, count, NULL);
    CGImageRef pat = adds ? make_pattern(8, 6) : NULL;
    long lA = 0, l0 = 0, l1 = 0, lB = 0; int ok0 = 0, ok1 = 0, finA = 0, finB = 0;
    if (d && pat) CGImageDestinationAddImage(d, pat, NULL);
    if (d && finals) { finA = CGImageDestinationFinalize(d) ? 1 : 0; lA = (long)CFDataGetLength(out); }
    if (d) ok0 = CGImageDestinationCopyImageSource(d, s, NULL, NULL) ? 1 : 0;
    l0 = (long)CFDataGetLength(out);
    if (d) ok1 = CGImageDestinationCopyImageSource(d, s, NULL, NULL) ? 1 : 0;
    l1 = (long)CFDataGetLength(out);
    if (d && finals) { finB = CGImageDestinationFinalize(d) ? 1 : 0; lB = (long)CFDataGetLength(out); }
    emit("%s ok=%d,%d fin=%d,%d d0=%ld d1=%ld lB=%ld", nm, ok0, ok1, finA, finB, l0 - lA, l1 - l0, finals ? lB : -1);
    if (pat) CGImageRelease(pat); if (d) CFRelease(d); if (s) CFRelease(s); CFRelease(out);
}

static void afs_nil_case(const char *nm, CFDataRef src, CFStringRef type)
{
    CGImageSourceRef s = CGImageSourceCreateWithData(src, NULL);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef d = CGImageDestinationCreateWithData(out, type, 1, NULL);
    if (d && s) CGImageDestinationAddImageFromSourceWithMetadata(d, s, 0, NULL, NULL);
    BOOL fin = d ? CGImageDestinationFinalize(d) : NO;
    char *ori = strdup("-"), *dto = strdup("-");
    size_t ow = 0, oh = 0;
    if (fin && CFDataGetLength(out)) {
        CGImageSourceRef rs = CGImageSourceCreateWithData(out, NULL);
        CFDictionaryRef p = rs ? CGImageSourceCopyPropertiesAtIndex(rs, 0, NULL) : NULL;
        CFDictionaryRef td = p ? (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{TIFF}")) : NULL;
        CFDictionaryRef ed = p ? (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{Exif}")) : NULL;
        free(ori); free(dto);
        ori = cstr(td ? CFDictionaryGetValue(td, CFSTR("Orientation")) : NULL);
        dto = cstr(ed ? CFDictionaryGetValue(ed, CFSTR("DateTimeOriginal")) : NULL);
        CGImageRef im = rs ? CGImageSourceCreateImageAtIndex(rs, 0, NULL) : NULL;
        if (im) { ow = CGImageGetWidth(im); oh = CGImageGetHeight(im); CGImageRelease(im); }
        if (p) CFRelease(p);
        if (rs) CFRelease(rs);
    }
    emit("afs_nil_%s fin=%d orient=%s dto=%s w=%zu h=%zu", nm, fin ? 1 : 0, ori, dto, ow, oh);
    free(ori); free(dto);
    if (d) CFRelease(d); if (s) CFRelease(s); CFRelease(out);
}

static void sub_case(const char *nm, const unsigned char *bytes, unsigned long len, long factor)
{
    CFDataRef data = CFDataCreate(NULL, bytes, len);
    CGImageSourceRef s = CGImageSourceCreateWithData(data, NULL);
    CFMutableDictionaryRef o = mkdict();
    setnum(o, CFSTR("kCGImageSourceSubsampleFactor"), factor);
    CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, 0, o) : NULL;
    emit("sub_%s_%ld img=%d w=%zu h=%zu", nm, factor, im ? 1 : 0, im ? CGImageGetWidth(im) : 0, im ? CGImageGetHeight(im) : 0);
    if (im) CGImageRelease(im);
    if (s) CFRelease(s);
    CFRelease(o); CFRelease(data);
}
static void thumb_neg_case(void)
{
    CFDataRef jd = CFDataCreate(NULL, kFxJpegExif6, kFxJpegExif6Len);
    CGImageSourceRef s = CGImageSourceCreateWithData(jd, NULL);
    CFMutableDictionaryRef o = mkdict();
    setnum(o, CFSTR("kCGImageSourceThumbnailMaxPixelSize"), -3);
    CFDictionarySetValue(o, CFSTR("kCGImageSourceCreateThumbnailFromImageAlways"), kCFBooleanTrue);
    CGImageRef th = s ? CGImageSourceCreateThumbnailAtIndex(s, 0, o) : NULL;
    emit("thumb_maxneg img=%d w=%zu h=%zu", th ? 1 : 0, th ? CGImageGetWidth(th) : 0, th ? CGImageGetHeight(th) : 0);
    if (th) CGImageRelease(th);
    CFRelease(o); if (s) CFRelease(s); CFRelease(jd);
}
static void count_case(const char *nm, CFStringRef type, size_t count, int adds)
{
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef d = CGImageDestinationCreateWithData(out, type, count, NULL);
    CGImageRef pat = make_pattern(8, 6);
    for (int i = 0; i < adds && d && pat; i++) CGImageDestinationAddImage(d, pat, NULL);
    BOOL fin = d ? CGImageDestinationFinalize(d) : NO;
    emit("count_%s fin=%d len0=%d", nm, fin ? 1 : 0, CFDataGetLength(out) == 0);
    if (pat) CGImageRelease(pat);
    if (d) CFRelease(d);
    CFRelease(out);
}
static void bg_bad_case(const char *nm, int variant)
{
    /* variant 1 bg string, 2 bg number (wrong types): must not crash */
    CGImageRef pat = make_pattern(16, 10);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef d = CGImageDestinationCreateWithData(out, JPG, 1, NULL);
    CFMutableDictionaryRef o = mkdict();
    if (variant == 1) setstr(o, "kCGImageDestinationBackgroundColor", "red");
    else setnum(o, CFSTR("kCGImageDestinationBackgroundColor"), 5);
    if (d && pat) CGImageDestinationAddImage(d, pat, o);
    BOOL fin = d ? CGImageDestinationFinalize(d) : NO;
    size_t w = 0, h = 0;
    if (fin) {
        CGImageSourceRef s = CGImageSourceCreateWithData(out, NULL);
        CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, 0, NULL) : NULL;
        if (im) { w = CGImageGetWidth(im); h = CGImageGetHeight(im); CGImageRelease(im); }
        if (s) CFRelease(s);
    }
    emit("bgcolor_%s fin=%d img=%d w=%zu h=%zu", nm, fin ? 1 : 0, w ? 1 : 0, w, h);
    CFRelease(o); if (pat) CGImageRelease(pat); if (d) CFRelease(d); CFRelease(out);
}

int main(void)
{
    maxpx_case("png_16x10_max20", 16, 10, 20, PNGT, 0);
    maxpx_case("png_16x10_max17", 16, 10, 17, PNGT, 0);
    maxpx_case("png_16x10_max32", 16, 10, 32, PNGT, 0);
    maxpx_case("png_7x3_max10", 7, 3, 10, PNGT, 0);
    maxpx_case("png_7x3_max5", 7, 3, 5, PNGT, 0);
    maxpx_case("png_3x7_max10", 3, 7, 10, PNGT, 0);
    maxpx_case("png_10x10_max30", 10, 10, 30, PNGT, 0);
    maxpx_case("png_16x10_max0", 16, 10, 0, PNGT, 0);
    maxpx_case("png_16x10_maxneg", 16, 10, -3, PNGT, 0);
    maxpx_str_case("png_16x10_maxstr", 16, 10);
    maxpx_case("jpg_16x10_max20", 16, 10, 20, JPG, 0);
    maxpx_case("jpg_meta_16x10_max20", 16, 10, 20, JPG, 1);

    CFDataRef jd = CFDataCreate(NULL, kFxJpegExifFull, kFxJpegExifFullLen);
    CFDataRef pd = CFDataCreate(NULL, kFxPngExif, kFxPngExifLen);
    long jlen = (long)kFxJpegExifFullLen;
    copy_lifecycle("copy_twice", jd, JPG, 1, 0, 0);
    copy_lifecycle("copy_after_fin", jd, JPG, 1, 1, 1);
    copy_lifecycle("copy_count0", jd, JPG, 0, 0, 0);
    copy_lifecycle("copy_count2", jd, JPG, 2, 0, 0);
    emit("copy_srclen jpeg=%ld", jlen);
    {
        CGImageSourceRef s = CGImageSourceCreateWithData(pd, NULL);
        CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(out, JPG, 1, NULL);
        CFErrorRef err = NULL;
        bool ok = d && s ? CGImageDestinationCopyImageSource(d, s, NULL, &err) : false;
        emit("copy_mismatch ok=%d err=%ld dom=%s len0=%d", ok ? 1 : 0, err ? (long)CFErrorGetCode(err) : -1,
             err ? cstr((CFTypeRef)CFErrorGetDomain(err)) : "-", CFDataGetLength(out) == 0);
        if (err) CFRelease(err); if (d) CFRelease(d); if (s) CFRelease(s); CFRelease(out);
    }

    afs_nil_case("jpeg", jd, JPG);
    afs_nil_case("png", pd, PNGT);
    afs_nil_case("gif", jd, CFSTR("com.compuserve.gif"));

    thumb_neg_case();
    sub_case("jpeg", kFxJpegExifFull, kFxJpegExifFullLen, 3);
    sub_case("jpeg", kFxJpegExifFull, kFxJpegExifFullLen, 5);
    sub_case("jpeg", kFxJpegExifFull, kFxJpegExifFullLen, 8);
    sub_case("png", kFxPngExif, kFxPngExifLen, 3);
    sub_case("png", kFxPngExif, kFxPngExifLen, 8);
    sub_case("tiff", kFx84Tiff2p, kFx84Tiff2pLen, 2);
    sub_case("tiff", kFx84Tiff2p, kFx84Tiff2pLen, 4);
    count_case("jpeg_c2a1", JPG, 2, 1);
    count_case("png_c2a1", PNGT, 2, 1);
    count_case("jpeg_c1a0", JPG, 1, 0);
    bg_bad_case("str", 1);
    bg_bad_case("num", 2);

    CFRelease(jd); CFRelease(pd);
    emit("DONE");
    return 0;
}
