/* SPDX-License-Identifier: MPL-2.0 */
/* F96 ImageIO breadth 7 probe: CGImageDestinationCopyImageSource options,
   incremental-source edges, allowable types, thumbnail/animation/destination
   edges. Same source on host Mac and guest; every line starts with "F96 ". */
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/wait.h>
#include "F80-fixtures.h"
#include "F80-extra-fixtures.h"
#include "F84-fixtures.h"

extern const CFStringRef kCGImageSourceCreateThumbnailFromImageAlways;
extern const CFStringRef kCGImageSourceThumbnailMaxPixelSize;
extern const CFStringRef kCGImageDestinationMergeMetadata;
extern const CFStringRef kCGImageDestinationDateTime;
extern const CFStringRef kCGImageDestinationOrientation;
extern const CFStringRef kCGImageDestinationMetadata;
extern const CFStringRef kCGImageMetadataShouldExcludeXMP;
extern const CFStringRef kCGImageMetadataShouldExcludeGPS;
extern const CFStringRef kCGImageAnimationLoopCount;
extern const CFStringRef kCGImageAnimationStartIndex;
int32_t CGAnimateImageDataWithBlock(CFDataRef, CFDictionaryRef, CGImageSourceAnimationBlock);
int32_t CGAnimateImageAtURLWithBlock(CFURLRef, CFDictionaryRef, CGImageSourceAnimationBlock);
int32_t CGImageSourceSetAllowableTypes(CFArrayRef);
CFStringRef CGImageSourceGetTypeWithExtension(CFStringRef);
CGImageMetadataRef CGImageMetadataCreateFromMetadataProperties(CFDictionaryRef);

static void emit(const char *fmt, ...)
{
    char buf[4096]; va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    printf("%s\n", buf); fflush(stdout);
}
#define RUN_CASE(label, ...) do { \
    emit("F96 MARK %s", label); fflush(stdout); \
    pid_t _p = fork(); \
    if (_p == 0) { dup2(1, 2); __VA_ARGS__; fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        emit("F96 CRASH %s sig=%d rc=%d", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WEXITSTATUS(_st) : -1); \
} while (0)

static CFMutableDictionaryRef f96dict(void) { return CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); }
static void setstr(CFMutableDictionaryRef d, const char *k, const char *v)
{
    CFStringRef kk = CFStringCreateWithCString(NULL, k, kCFStringEncodingUTF8), vv = CFStringCreateWithCString(NULL, v, kCFStringEncodingUTF8);
    CFDictionarySetValue(d, kk, vv); CFRelease(kk); CFRelease(vv);
}
static void setnum(CFMutableDictionaryRef d, CFStringRef k, long v)
{
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberLongType, &v);
    CFDictionarySetValue(d, k, n); CFRelease(n);
}
static char *cstr(CFTypeRef v)
{
    if (!v) return "-";
    char b[256] = "?";
    if (CFGetTypeID(v) == CFStringGetTypeID()) { CFStringGetCString((CFStringRef)v, b, sizeof b, kCFStringEncodingUTF8); return strdup(b); }
    if (CFGetTypeID(v) == CFNumberGetTypeID()) { long long x = 0; CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &x); snprintf(b, sizeof b, "%lld", x); return strdup(b); }
    return "?";
}
static int contains_bytes(CFDataRef d, const char *s)
{
    if (!d) return 0;
    const unsigned char *p = CFDataGetBytePtr(d); CFIndex n = CFDataGetLength(d); size_t m = strlen(s);
    if (n < (CFIndex)m) return 0;
    for (CFIndex i = 0; i + (CFIndex)m <= n; i++) if (!memcmp(p + i, s, m)) return 1;
    return 0;
}
static CGImageMetadataRef mkmd(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    struct { const char *path, *ns, *px, *nm, *val; } t[] = {
        {"tiff:Software", "http://ns.adobe.com/tiff/1.0/", "tiff", "Software", "NewSoft"},
        {"exif:DateTimeOriginal", "http://ns.adobe.com/exif/1.0/", "exif", "DateTimeOriginal", "2030:01:01 00:00:00"},
        {"tiff:Artist", "http://ns.adobe.com/tiff/1.0/", "tiff", "Artist", "NewArtist"}};
    for (int i = 0; i < 3; i++) {
        CFStringRef ns = CFStringCreateWithCString(NULL, t[i].ns, kCFStringEncodingUTF8), px = CFStringCreateWithCString(NULL, t[i].px, kCFStringEncodingUTF8), nm = CFStringCreateWithCString(NULL, t[i].nm, kCFStringEncodingUTF8), vv = CFStringCreateWithCString(NULL, t[i].val, kCFStringEncodingUTF8), pth = CFStringCreateWithCString(NULL, t[i].path, kCFStringEncodingUTF8);
        CGImageMetadataTagRef tag = CGImageMetadataTagCreate(ns, px, nm, kCGImageMetadataTypeString, vv);
        CGImageMetadataSetTagWithPath(md, NULL, pth, tag);
        if (tag) CFRelease(tag);
        CFRelease(ns); CFRelease(px); CFRelease(nm); CFRelease(vv); CFRelease(pth);
    }
    return md;
}
static void dump_props(const char *label, CFDataRef out, const unsigned char *src, unsigned long slen)
{
    BOOL isTiff = (label[0] == 'c' && label[1] == 't' && label[2] == '_');
    if (isTiff) {
        /* TIFF XMP packet (tag 700) presence and ExifIFD DTO creation need a
           TIFF rewrite; pinned only via the in-place-safe properties below. */
        emit("F96 %s same=%d",
             label,
             (out && CFDataGetLength(out) == (CFIndex)slen && !memcmp(CFDataGetBytePtr(out), src, slen)) ? 1 : 0);
    } else {
        emit("F96 %s same=%d xmp=%d newsoft=%d newartist=%d y2030=%d",
             label,
             (out && CFDataGetLength(out) == (CFIndex)slen && !memcmp(CFDataGetBytePtr(out), src, slen)) ? 1 : 0,
             contains_bytes(out, "<x:xmpmeta"), contains_bytes(out, "NewSoft"), contains_bytes(out, "NewArtist"), contains_bytes(out, "2030"));
    }
    if (!out) return;
    CGImageSourceRef s = CGImageSourceCreateWithData(out, NULL);
    if (!s) { emit("F96 %s reparse=null", label); return; }
    CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(s, 0, NULL);
    CFDictionaryRef td = p ? (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{TIFF}")) : NULL;
    CFDictionaryRef ed = p ? (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{Exif}")) : NULL;
    CFDictionaryRef gd = p ? (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{GPS}")) : NULL;
    CFDictionaryRef idd = p ? (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{IPTC}")) : NULL;
    if (isTiff) {
        emit("F96 %s orient=%s soft=%s artist=%s tdt=%s gps=%s iptc=%s",
             label,
             cstr(td ? CFDictionaryGetValue(td, CFSTR("Orientation")) : NULL),
             cstr(td ? CFDictionaryGetValue(td, CFSTR("Software")) : NULL),
             cstr(td ? CFDictionaryGetValue(td, CFSTR("Artist")) : NULL),
             cstr(td ? CFDictionaryGetValue(td, CFSTR("DateTime")) : NULL),
             gd ? "y" : "-", cstr(idd ? CFDictionaryGetValue(idd, CFSTR("Caption/Abstract")) : NULL));
    } else {
        emit("F96 %s orient=%s soft=%s artist=%s tdt=%s dto=%s gps=%s iptc=%s",
             label,
             cstr(td ? CFDictionaryGetValue(td, CFSTR("Orientation")) : NULL),
             cstr(td ? CFDictionaryGetValue(td, CFSTR("Software")) : NULL),
             cstr(td ? CFDictionaryGetValue(td, CFSTR("Artist")) : NULL),
             cstr(td ? CFDictionaryGetValue(td, CFSTR("DateTime")) : NULL),
             cstr(ed ? CFDictionaryGetValue(ed, CFSTR("DateTimeOriginal")) : NULL),
             gd ? "y" : "-", cstr(idd ? CFDictionaryGetValue(idd, CFSTR("Caption/Abstract")) : NULL));
    }
    CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
    emit("F96 %s img=%d w=%zu h=%zu", label, im ? 1 : 0, im ? CGImageGetWidth(im) : 0, im ? CGImageGetHeight(im) : 0);
    if (im) CGImageRelease(im);
    if (p) CFRelease(p);
    CFRelease(s);
}
static void copycase(const char *label, const unsigned char *bytes, unsigned long len, CFStringRef destType, CFDictionaryRef opts)
{
    CFDataRef data = CFDataCreate(NULL, bytes, len);
    CGImageSourceRef s = CGImageSourceCreateWithData(data, NULL);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = s ? CGImageDestinationCreateWithData(out, destType, 1, NULL) : NULL;
    CFErrorRef err = (CFErrorRef)CFSTR("sentinel");
    bool ok = dst ? CGImageDestinationCopyImageSource(dst, s, opts, &err) : false;
    long ec = -1; char dom[64] = "-";
    if (err && err != (CFErrorRef)CFSTR("sentinel")) {
        ec = (long)CFErrorGetCode(err);
        CFStringRef d = CFErrorGetDomain(err);
        if (d) CFStringGetCString(d, dom, sizeof dom, kCFStringEncodingUTF8);
        CFRelease(err);
    } else if (err == (CFErrorRef)CFSTR("sentinel")) ec = 7777;
    emit("F96 %s ok=%d err=%ld dom=%s", label, ok ? 1 : 0, ec, dom);
    if (ok) dump_props(label, out, bytes, len);
    if (dst) CFRelease(dst);
    if (s) CFRelease(s);
    CFRelease(out); CFRelease(data);
}
#define JPG CFSTR("public.jpeg")
#define PNGT CFSTR("public.png")
#define GIFT CFSTR("com.compuserve.gif")
#define TIFF CFSTR("public.tiff")

static void probe_copy_errors(void)
{
    const unsigned char *jpg = kFx84JpegStr; unsigned long jl = kFx84JpegStrLen;
    { CFMutableDictionaryRef o = f96dict(); copycase("c_empty", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setstr(o, "kCGImageDestinationBogus", "x"); copycase("c_unknown", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageDestinationMergeMetadata, kCFBooleanTrue); copycase("c_mergeonly", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageDestinationMergeMetadata, kCFBooleanFalse); copycase("c_mergefalseonly", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeXMP, kCFBooleanFalse); copycase("c_exclfalseonly", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setstr(o, "kCGImageDestinationMetadata", "nope"); copycase("c_mdbadval", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setnum(o, kCGImageDestinationDateTime, 5); copycase("c_dtnum", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setstr(o, "kCGImageDestinationDateTime", "garbage"); copycase("c_dtbad", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setnum(o, kCGImageDestinationOrientation, 9); copycase("c_orient9", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setnum(o, kCGImageDestinationOrientation, 0); copycase("c_orient0", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setstr(o, "kCGImageDestinationOrientation", "x"); copycase("c_orientstrx", jpg, jl, JPG, o); CFRelease(o); }
    { CGMutableImageMetadataRef md = (CGMutableImageMetadataRef)mkmd(); CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageDestinationMetadata, md); setstr(o, "kCGImageDestinationDateTime", "2031:02:03 04:05:06"); copycase("c_dtandmd", jpg, jl, JPG, o); CFRelease(o); CFRelease(md); }
    { CGMutableImageMetadataRef md = (CGMutableImageMetadataRef)mkmd(); CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageDestinationMetadata, md); setnum(o, kCGImageDestinationOrientation, 3); copycase("c_orientandmd", jpg, jl, JPG, o); CFRelease(o); CFRelease(md); }
    { CFMutableDictionaryRef o = f96dict(); setstr(o, "kCGImageDestinationDateTime", "2031:02:03 04:05:06"); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeGPS, kCFBooleanTrue); copycase("c_dt_exclgps", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setnum(o, kCGImageDestinationOrientation, 3); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeGPS, kCFBooleanTrue); copycase("c_orient_exclgps", jpg, jl, JPG, o); CFRelease(o); }
    { CGMutableImageMetadataRef md = (CGMutableImageMetadataRef)mkmd(); CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageDestinationMetadata, md); copycase("c_gif_md", kFxGif3, kFxGif3Len, GIFT, o); CFRelease(o); CFRelease(md); }
    { CFMutableDictionaryRef o = f96dict(); copycase("c_gif_empty", kFxGif3, kFxGif3Len, GIFT, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeXMP, kCFBooleanTrue); copycase("c_gif_excl", kFxGif3, kFxGif3Len, GIFT, o); CFRelease(o); }
    copycase("c_mismatch", kFx84JpegStr, kFx84JpegStrLen, PNGT, NULL);
}

static void probe_copy_jpeg(void)
{
    const unsigned char *jpg = kFx84JpegStr; unsigned long jl = kFx84JpegStrLen;
    copycase("cj_none", jpg, jl, JPG, NULL);
    { CGMutableImageMetadataRef md = (CGMutableImageMetadataRef)mkmd(); CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageDestinationMetadata, md); copycase("cj_md", jpg, jl, JPG, o); CFRelease(o); CFRelease(md); }
    { CGMutableImageMetadataRef md = (CGMutableImageMetadataRef)mkmd(); CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageDestinationMetadata, md); CFDictionarySetValue(o, kCGImageDestinationMergeMetadata, kCFBooleanTrue); copycase("cj_mdmerge", jpg, jl, JPG, o); CFRelease(o); CFRelease(md); }
    { CGMutableImageMetadataRef md = (CGMutableImageMetadataRef)mkmd(); CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageDestinationMetadata, md); CFDictionarySetValue(o, kCGImageDestinationMergeMetadata, kCFBooleanTrue); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeXMP, kCFBooleanTrue); copycase("cj_mdmerge_exclxmp", jpg, jl, JPG, o); CFRelease(o); CFRelease(md); }
    { CGMutableImageMetadataRef md = (CGMutableImageMetadataRef)mkmd(); CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageDestinationMetadata, md); CFDictionarySetValue(o, kCGImageDestinationMergeMetadata, kCFBooleanTrue); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeGPS, kCFBooleanTrue); copycase("cj_mdmerge_exclgps", jpg, jl, JPG, o); CFRelease(o); CFRelease(md); }
    { CGMutableImageMetadataRef md = (CGMutableImageMetadataRef)mkmd(); CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageDestinationMetadata, md); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeXMP, kCFBooleanTrue); copycase("cj_md_exclxmp", jpg, jl, JPG, o); CFRelease(o); CFRelease(md); }
    { CFMutableDictionaryRef o = f96dict(); setstr(o, "kCGImageDestinationDateTime", "2031:02:03 04:05:06"); copycase("cj_dtstr", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setstr(o, "kCGImageDestinationDateTime", "2031-02-03T04:05:06Z"); copycase("cj_dtiso", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); CFDateRef dt = CFDateCreate(NULL, 0); CFDictionarySetValue(o, kCGImageDestinationDateTime, dt); CFRelease(dt);
      /* CFDate wall-clock value is normalised: pin tdt==dto consistency only (see dump) */
      CFDataRef data = CFDataCreate(NULL, jpg, jl); CGImageSourceRef s = CGImageSourceCreateWithData(data, NULL);
      CFMutableDataRef out = CFDataCreateMutable(NULL, 0); CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, JPG, 1, NULL);
      CFErrorRef err = NULL; bool ok = CGImageDestinationCopyImageSource(dst, s, o, &err);
      emit("F96 cj_dtdate ok=%d err=%ld", ok ? 1 : 0, err ? (long)CFErrorGetCode(err) : -1);
      if (ok) { CGImageSourceRef rs = CGImageSourceCreateWithData(out, NULL); CFDictionaryRef p = rs ? CGImageSourceCopyPropertiesAtIndex(rs, 0, NULL) : NULL;
        CFDictionaryRef td = p ? (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{TIFF}")) : NULL;
        CFDictionaryRef ed = p ? (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{Exif}")) : NULL;
        CFTypeRef tdt = td ? CFDictionaryGetValue(td, CFSTR("DateTime")) : NULL;
        CFTypeRef dto = ed ? CFDictionaryGetValue(ed, CFSTR("DateTimeOriginal")) : NULL;
        emit("F96 cj_dtdate consistent=%d", (tdt && dto && CFEqual(tdt, dto)) ? 1 : 0);
        if (p) CFRelease(p); if (rs) CFRelease(rs); }
      if (err) CFRelease(err); CFRelease(dst); CFRelease(s); CFRelease(out); CFRelease(data); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setnum(o, kCGImageDestinationOrientation, 3); copycase("cj_orient3", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setstr(o, "kCGImageDestinationOrientation", "3"); copycase("cj_orientstr", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setnum(o, kCGImageDestinationOrientation, 6); copycase("cj_orient6", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setnum(o, kCGImageDestinationOrientation, 3); setstr(o, "kCGImageDestinationDateTime", "2031:02:03 04:05:06"); copycase("cj_orientdt", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setstr(o, "kCGImageDestinationDateTime", "2031:02:03 04:05:06"); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeXMP, kCFBooleanTrue); copycase("cj_dt_exclxmp", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeXMP, kCFBooleanTrue); copycase("cj_exclxmp", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeGPS, kCFBooleanTrue); copycase("cj_exclgps", jpg, jl, JPG, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeXMP, kCFBooleanTrue); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeGPS, kCFBooleanTrue); copycase("cj_exclboth", jpg, jl, JPG, o); CFRelease(o); }
}

static void probe_copy_png_tiff(void)
{
    copycase("cp_none", kFxPngExif, kFxPngExifLen, PNGT, NULL);
    { CFMutableDictionaryRef o = f96dict(); setnum(o, kCGImageDestinationOrientation, 3); setstr(o, "kCGImageDestinationDateTime", "2031:02:03 04:05:06"); copycase("cp_orientdt", kFxPngExif, kFxPngExifLen, PNGT, o); CFRelease(o); }
    { CGMutableImageMetadataRef md = (CGMutableImageMetadataRef)mkmd(); CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageDestinationMetadata, md); copycase("cp_md", kFxPngExif, kFxPngExifLen, PNGT, o); CFRelease(o); CFRelease(md); }
    { CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeXMP, kCFBooleanTrue); copycase("cp_exclxmp", kFxPngExif, kFxPngExifLen, PNGT, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); CFDictionarySetValue(o, kCGImageMetadataShouldExcludeGPS, kCFBooleanTrue); copycase("cp_exclgps", kFxPngExif, kFxPngExifLen, PNGT, o); CFRelease(o); }
    copycase("ct_none", kFx84Tiff2p, kFx84Tiff2pLen, TIFF, NULL);
    { CFMutableDictionaryRef o = f96dict(); setnum(o, kCGImageDestinationOrientation, 3); copycase("ct_orient", kFx84Tiff2p, kFx84Tiff2pLen, TIFF, o); CFRelease(o); }
    { CFMutableDictionaryRef o = f96dict(); setstr(o, "kCGImageDestinationDateTime", "2031:02:03 04:05:06"); copycase("ct_dt", kFx84Tiff2p, kFx84Tiff2pLen, TIFF, o); CFRelease(o); }
}

static void probe_inc_jpeg(void)
{
    CGImageSourceRef s = CGImageSourceCreateIncremental(NULL);
    double fr[] = {0, 0.02, 0.1, 0.3, 0.6, 1.0};
    for (int i = 0; i < 6; i++) {
        unsigned long upto = (unsigned long)(kFx84JpegStrLen * fr[i]);
        CFDataRef d = CFDataCreate(NULL, kFx84JpegStr, upto);
        CGImageSourceUpdateData(s, d, i == 5); CFRelease(d);
        CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(s, 0, NULL);
        CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
        emit("F96 ij%d st=%d s0=%d cnt=%zu type=%d props=%d img=%d", i, (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0), CGImageSourceGetCount(s), CGImageSourceGetType(s) ? 1 : 0, p ? 1 : 0, im ? 1 : 0);
        if (p) CFRelease(p); if (im) CGImageRelease(im);
    }
    CFRelease(s);
    /* one-shot + 8-byte-first + 300-byte-first */
    const unsigned firsts[] = {0, 300};
    for (int t = 0; t < 2; t++) {
        CGImageSourceRef s2 = CGImageSourceCreateIncremental(NULL);
        if (firsts[t]) { CFDataRef d = CFDataCreate(NULL, kFx84JpegStr, firsts[t]); CGImageSourceUpdateData(s2, d, false); CFRelease(d); }
        CFDataRef d = CFDataCreate(NULL, kFx84JpegStr, kFx84JpegStrLen);
        CGImageSourceUpdateData(s2, d, true); CFRelease(d);
        CGImageRef im = CGImageSourceCreateImageAtIndex(s2, 0, NULL);
        emit("F96 ij_first%u fin st=%d cnt=%zu img=%d", firsts[t], (int)CGImageSourceGetStatus(s2), CGImageSourceGetCount(s2), im ? 1 : 0);
        if (im) CGImageRelease(im);
        CFRelease(s2);
    }
}

static void probe_inc_gif_png(void)
{
    CGImageSourceRef s = CGImageSourceCreateIncremental(NULL);
    double fr[] = {0, 0.2, 0.5, 0.8, 1.0};
    for (int i = 0; i < 5; i++) {
        unsigned long upto = (unsigned long)(kFxGif3Len * fr[i]);
        CFDataRef d = CFDataCreate(NULL, kFxGif3, upto);
        CGImageSourceUpdateData(s, d, i == 4); CFRelease(d);
        emit("F96 ig%d st=%d s0=%d s1=%d s2=%d cnt=%zu", i, (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0), (int)CGImageSourceGetStatusAtIndex(s, 1), (int)CGImageSourceGetStatusAtIndex(s, 2), CGImageSourceGetCount(s));
        if (i == 2 || i == 4) for (int ix = 0; ix < 3; ix++) {
            CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(s, ix, NULL);
            CGImageRef im = CGImageSourceCreateImageAtIndex(s, ix, NULL);
            emit("F96 ig%d ix%d props=%d img=%d", i, ix, p ? 1 : 0, im ? 1 : 0);
            if (p) CFRelease(p); if (im) CGImageRelease(im);
        }
    }
    CFRelease(s);
    CGImageSourceRef s2 = CGImageSourceCreateIncremental(NULL);
    unsigned sz[] = {4, 8, 12, 20};
    for (int i = 0; i < 4; i++) {
        CFDataRef d = CFDataCreate(NULL, kFxPngExif, sz[i]);
        CGImageSourceUpdateData(s2, d, false); CFRelease(d);
        emit("F96 ip%u st=%d s0=%d cnt=%zu type=%d", sz[i], (int)CGImageSourceGetStatus(s2), (int)CGImageSourceGetStatusAtIndex(s2, 0), CGImageSourceGetCount(s2), CGImageSourceGetType(s2) ? 1 : 0);
    }
    CFRelease(s2);
    /* garbage + truncated-final + post-final-other-format */
    CGImageSourceRef s3 = CGImageSourceCreateIncremental(NULL);
    unsigned char g[32]; memset(g, 'x', sizeof g);
    CFDataRef d = CFDataCreate(NULL, g, 16); CGImageSourceUpdateData(s3, d, false); CFRelease(d);
    emit("F96 igarbage pre st=%d s0=%d cnt=%zu", (int)CGImageSourceGetStatus(s3), (int)CGImageSourceGetStatusAtIndex(s3, 0), CGImageSourceGetCount(s3));
    d = CFDataCreate(NULL, g, 16); CGImageSourceUpdateData(s3, d, true); CFRelease(d);
    emit("F96 igarbage fin st=%d s0=%d cnt=%zu", (int)CGImageSourceGetStatus(s3), (int)CGImageSourceGetStatusAtIndex(s3, 0), CGImageSourceGetCount(s3));
    CFRelease(s3);
    struct { const char *n; const unsigned char *b; unsigned long l; double f; } tr[] = {
        {"png", kFxPngAlpha, kFxPngAlphaLen, 0.5}, {"jpg", kFx84JpegStr, kFx84JpegStrLen, 0.3}, {"gif", kFxGif3, kFxGif3Len, 0.5}};
    for (int i = 0; i < 3; i++) {
        CGImageSourceRef s4 = CGImageSourceCreateIncremental(NULL);
        CFDataRef dd = CFDataCreate(NULL, tr[i].b, (unsigned long)(tr[i].l * tr[i].f));
        CGImageSourceUpdateData(s4, dd, true); CFRelease(dd);
        emit("F96 itrunc_%s_pre st=%d cnt=%zu", tr[i].n, (int)CGImageSourceGetStatus(s4), CGImageSourceGetCount(s4));
        CGImageRef im = CGImageSourceCreateImageAtIndex(s4, 0, NULL);
        emit("F96 itrunc_%s st=%d cnt=%zu img=%d", tr[i].n, (int)CGImageSourceGetStatus(s4), CGImageSourceGetCount(s4), im ? 1 : 0);
        if (im) CGImageRelease(im); CFRelease(s4);
    }
    CGImageSourceRef s5 = CGImageSourceCreateIncremental(NULL);
    d = CFDataCreate(NULL, kFx84JpegStr, kFx84JpegStrLen); CGImageSourceUpdateData(s5, d, true); CFRelease(d);
    d = CFDataCreate(NULL, kFxPngAlpha, kFxPngAlphaLen); CGImageSourceUpdateData(s5, d, true); CFRelease(d);
    { CFStringRef t = CGImageSourceGetType(s5); char tb[64] = "-"; if (t) CFStringGetCString(t, tb, sizeof tb, kCFStringEncodingUTF8);
      emit("F96 ipostfin st=%d cnt=%zu type=%s", (int)CGImageSourceGetStatus(s5), CGImageSourceGetCount(s5), tb); }
    CFRelease(s5);
    /* UpdateDataProvider one-shot partial then full */
    CGImageSourceRef s6 = CGImageSourceCreateIncremental(NULL);
    d = CFDataCreate(NULL, kFx84JpegStr, 400);
    CGDataProviderRef pr = CGDataProviderCreateWithCFData(d);
    CGImageSourceUpdateDataProvider(s6, pr, false);
    emit("F96 iprov half st=%d cnt=%zu type=%d", (int)CGImageSourceGetStatus(s6), CGImageSourceGetCount(s6), CGImageSourceGetType(s6) ? 1 : 0);
    CGDataProviderRelease(pr); CFRelease(d);
    d = CFDataCreate(NULL, kFx84JpegStr, kFx84JpegStrLen);
    pr = CGDataProviderCreateWithCFData(d);
    CGImageSourceUpdateDataProvider(s6, pr, true);
    { CGImageRef im = CGImageSourceCreateImageAtIndex(s6, 0, NULL);
      emit("F96 iprov full st=%d cnt=%zu img=%d", (int)CGImageSourceGetStatus(s6), CGImageSourceGetCount(s6), im ? 1 : 0);
      if (im) CGImageRelease(im); }
    CGDataProviderRelease(pr); CFRelease(d); CFRelease(s6);
}

static void probe_thumbs_ext(void)
{
    CFDataRef data = CFDataCreate(NULL, kFx84JpegStr, kFx84JpegStrLen);
    CGImageSourceRef s = CGImageSourceCreateWithData(data, NULL);
    struct { const char *n; int mode; long mx; } t[] = {{"max0", 0, 0}, {"nomaxalways", 1, 0}, {"nomaxnoflag", 2, 0}, {"maxstr", 3, 0}};
    for (int i = 0; i < 4; i++) {
        CFMutableDictionaryRef o = f96dict();
        if (t[i].mode == 0) setnum(o, kCGImageSourceThumbnailMaxPixelSize, 0);
        if (t[i].mode == 1) CFDictionarySetValue(o, kCGImageSourceCreateThumbnailFromImageAlways, kCFBooleanTrue);
        if (t[i].mode == 3) CFDictionarySetValue(o, kCGImageSourceThumbnailMaxPixelSize, CFSTR("big"));
        CGImageRef im = s ? CGImageSourceCreateThumbnailAtIndex(s, 0, o) : NULL;
        emit("F96 th_%s img=%d w=%zu alpha=%lu", t[i].n, im ? 1 : 0, im ? CGImageGetWidth(im) : 0, im ? (unsigned long)(CGImageGetBitmapInfo(im) & kCGBitmapAlphaInfoMask) : 0UL);
        if (im) CGImageRelease(im);
        CFRelease(o);
    }
    { CFMutableDictionaryRef o = f96dict(); setnum(o, kCGImageSourceThumbnailMaxPixelSize, 8);
      CGImageRef im = s ? CGImageSourceCreateThumbnailAtIndex(s, 99, o) : NULL;
      emit("F96 th_idx99 img=%d", im ? 1 : 0); if (im) CGImageRelease(im); CFRelease(o); }
    if (s) CFRelease(s);
    CFRelease(data);
    const char *e[] = {"", "JPG", ".png", "xyz"};
    for (int i = 0; i < 4; i++) {
        CFStringRef ex = CFStringCreateWithCString(NULL, e[i], kCFStringEncodingUTF8);
        CFStringRef ty = CGImageSourceGetTypeWithExtension(ex);
        char tb[64] = "-"; if (ty) CFStringGetCString(ty, tb, sizeof tb, kCFStringEncodingUTF8);
        emit("F96 ext_%d -> %s", i, tb);
        CFRelease(ex); if (ty) CFRelease(ty);
    }
}

static void pump_until(volatile int *calls, int target, double seconds)
{
    CFAbsoluteTime t0 = CFAbsoluteTimeGetCurrent();
    while (*calls < target && CFAbsoluteTimeGetCurrent() - t0 < seconds)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
}
static void probe_anim_stop(void)
{
    CFDataRef d = CFDataCreate(NULL, kFxGif3, kFxGif3Len);
    __block int calls = 0; __block char *seq = strdup("");
    int32_t rc = CGAnimateImageDataWithBlock(d, NULL, ^(size_t idx, CGImageRef im, bool *stop) {
        char b[16]; snprintf(b, sizeof b, "%d,", (int)idx); strcat(seq, b); calls++; if (calls >= 3) *stop = true;
    });
    pump_until(&calls, 3, 6);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, true);
    emit("F96 an_stop rc=%d calls=%d seq=%s", (int)rc, calls, seq);
    free(seq);
    CFRelease(d);
}
static void probe_anim_loop0(void)
{
    CFDataRef d = CFDataCreate(NULL, kFxGif3, kFxGif3Len);
    __block int calls = 0;
    CFMutableDictionaryRef o = f96dict(); setnum(o, kCGImageAnimationLoopCount, 0);
    int32_t rc = CGAnimateImageDataWithBlock(d, o, ^(size_t idx, CGImageRef im, bool *stop) { calls++; if (calls >= 4) *stop = true; });
    pump_until(&calls, 4, 1.5);
    emit("F96 an_loop0 rc=%d calls=%d", (int)rc, calls);
    CFRelease(o);
    CFRelease(d);
}
static void probe_anim_loopneg(void)
{
    CFDataRef d = CFDataCreate(NULL, kFxGif3, kFxGif3Len);
    __block int calls = 0;
    CFMutableDictionaryRef o = f96dict(); setnum(o, kCGImageAnimationLoopCount, -1);
    int32_t rc = CGAnimateImageDataWithBlock(d, o, ^(size_t idx, CGImageRef im, bool *stop) { calls++; if (calls >= 4) *stop = true; });
    pump_until(&calls, 4, 6);
    emit("F96 an_loopneg rc=%d calls=%d", (int)rc, calls);
    CFRelease(o);
    CFRelease(d);
}
static void probe_anim_negstart(void)
{
    CFDataRef d = CFDataCreate(NULL, kFxGif3, kFxGif3Len);
    __block int calls = 0; __block char *seq = strdup("");
    CFMutableDictionaryRef o = f96dict(); setnum(o, kCGImageAnimationStartIndex, -1);
    int32_t rc = CGAnimateImageDataWithBlock(d, o, ^(size_t idx, CGImageRef im, bool *stop) {
        char b[16]; snprintf(b, sizeof b, "%d,", (int)idx); strcat(seq, b); calls++; if (calls >= 3) *stop = true;
    });
    pump_until(&calls, 3, 6);
    emit("F96 an_negstart rc=%d calls=%d seq=%s", (int)rc, calls, seq);
    free(seq); CFRelease(o);
    CFRelease(d);
}
static void probe_anim_bad(void)
{
    unsigned char g[8] = "garbage!";
    CFDataRef gd = CFDataCreate(NULL, g, 8);
    emit("F96 an_garbage rc=%d", (int)CGAnimateImageDataWithBlock(gd, NULL, ^(size_t i, CGImageRef im, bool *s) {}));
    CFRelease(gd);
    CFDataRef pd2 = CFDataCreate(NULL, kFxPngAlpha, kFxPngAlphaLen);
    emit("F96 an_singlepng rc=%d", (int)CGAnimateImageDataWithBlock(pd2, NULL, ^(size_t i, CGImageRef im, bool *s) {}));
    CFRelease(pd2);
    emit("F96 an_nulldata rc=%d", (int)CGAnimateImageDataWithBlock(NULL, NULL, ^(size_t i, CGImageRef im, bool *s) {}));
    CFURLRef u = CFURLCreateWithFileSystemPath(NULL, CFSTR("/nonexistent-f96.gif"), kCFURLPOSIXPathStyle, false);
    emit("F96 an_badsurl rc=%d", (int)CGAnimateImageAtURLWithBlock(u, NULL, ^(size_t i, CGImageRef im, bool *s) {}));
    CFRelease(u);
}

static void probe_dest_edges(void)
{
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CFDataRef d = CFDataCreate(NULL, kFxPngAlpha, kFxPngAlphaLen);
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, 0, NULL) : NULL;
    emit("F96 de_bogus=%d", CGImageDestinationCreateWithData(out, CFSTR("com.example.bogus"), 1, NULL) ? 1 : 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, CFSTR("public.png"), 0, NULL);
    if (dst) { CGImageDestinationAddImage(dst, im, NULL); emit("F96 de_count0 fin=%d len=%ld", CGImageDestinationFinalize(dst) ? 1 : 0, (long)CFDataGetLength(out)); CFRelease(dst); }
    CFDataSetLength(out, 0);
    dst = CGImageDestinationCreateWithData(out, CFSTR("public.png"), 1, NULL);
    CGImageDestinationAddImage(dst, im, NULL);
    bool f1 = CGImageDestinationFinalize(dst); long l1 = (long)CFDataGetLength(out);
    bool f2 = CGImageDestinationFinalize(dst);
    emit("F96 de_fin2 f1=%d len1nz=%d f2=%d len2=%ld", f1 ? 1 : 0, l1 > 0 ? 1 : 0, f2 ? 1 : 0, (long)CFDataGetLength(out));
    if (dst) CFRelease(dst);
    CFDataSetLength(out, 0);
    dst = CGImageDestinationCreateWithData(out, CFSTR("public.png"), 1, NULL);
    CGImageDestinationAddImage(dst, im, NULL); CGImageDestinationAddImage(dst, im, NULL);
    bool f4 = CGImageDestinationFinalize(dst);
    emit("F96 de_overadd fin=%d len=%ld", f4 ? 1 : 0, (long)CFDataGetLength(out));
    if (dst) CFRelease(dst);
    /* SetProperties after AddImage: GIF loop must not appear */
    CFMutableDataRef gout = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef gd2 = CGImageDestinationCreateWithData(gout, CFSTR("com.compuserve.gif"), 1, NULL);
    CGImageDestinationAddImage(gd2, im, NULL);
    CFMutableDictionaryRef pr = f96dict(); CFMutableDictionaryRef gd = f96dict();
    setnum(gd, CFSTR("LoopCount"), 7);
    CFDictionarySetValue(pr, CFSTR("{GIF}"), gd);
    CGImageDestinationSetProperties(gd2, pr);
    bool gf = CGImageDestinationFinalize(gd2);
    emit("F96 de_setpropsafter fin=%d netscape=%d", gf ? 1 : 0, contains_bytes(gout, "NETSCAPE"));
    CFRelease(pr); CFRelease(gd); CFRelease(gd2); CFRelease(gout);
    if (im) CGImageRelease(im);
    if (s) CFRelease(s);
    CFRelease(d); CFRelease(out);
}

static void probe_mdprops_empty(void)
{
    CFMutableDictionaryRef p = f96dict();
    CGImageMetadataRef md = CGImageMetadataCreateFromMetadataProperties(p);
    CFArrayRef tags = md ? CGImageMetadataCopyTags(md) : NULL;
    emit("F96 mdprops_empty md=%d tags=%d", md ? 1 : 0, tags ? (int)CFArrayGetCount(tags) : -1);
    if (tags) CFRelease(tags);
    if (md) CFRelease(md);
    CFRelease(p);
}

static int src_summary(const unsigned char *b, unsigned long l)
{
    CFDataRef d = CFDataCreate(NULL, b, l);
    CGImageSourceRef s = d ? CGImageSourceCreateWithData(d, NULL) : NULL;
    int cnt = s ? (int)CGImageSourceGetCount(s) : -1;
    int ty = (s && CGImageSourceGetType(s)) ? 1 : 0;
    if (s) CFRelease(s);
    if (d) CFRelease(d);
    return cnt * 10 + ty;
}
/* NOTE: allowable-types cases run last; each is forked from a parent that
   never called CGImageSourceSetAllowableTypes. */
static void probe_allowable(void)
{
    emit("F96 al_mainjpg=%d", src_summary(kFx84JpegStr, kFx84JpegStrLen));
}

int main(void)
{
    RUN_CASE("copy_errors", probe_copy_errors());
    RUN_CASE("copy_jpeg", probe_copy_jpeg());
    RUN_CASE("copy_png_tiff", probe_copy_png_tiff());
    RUN_CASE("inc_jpeg", probe_inc_jpeg());
    RUN_CASE("inc_gif_png", probe_inc_gif_png());
    RUN_CASE("thumbs_ext", probe_thumbs_ext());
    RUN_CASE("dest_edges", probe_dest_edges());
    RUN_CASE("mdprops_empty", probe_mdprops_empty());
    RUN_CASE("anim_stop", probe_anim_stop());
    RUN_CASE("anim_loop0", probe_anim_loop0());
    RUN_CASE("anim_loopneg", probe_anim_loopneg());
    RUN_CASE("anim_negstart", probe_anim_negstart());
    RUN_CASE("anim_bad", probe_anim_bad());
    RUN_CASE("allowable_main", probe_allowable());
    RUN_CASE("allowable_set", {
        CFArrayRef a1 = CFArrayCreate(NULL, (const void *[]){CFSTR("public.jpeg")}, 1, &kCFTypeArrayCallBacks);
        emit("F96 al_set1=%d", (int)CGImageSourceSetAllowableTypes(a1));
        emit("F96 al_jpg1=%d", src_summary(kFx84JpegStr, kFx84JpegStrLen));
        emit("F96 al_png1=%d", src_summary(kFxPngAlpha, kFxPngAlphaLen));
        CFArrayRef a2 = CFArrayCreate(NULL, (const void *[]){CFSTR("public.png")}, 1, &kCFTypeArrayCallBacks);
        emit("F96 al_set2=%d", (int)CGImageSourceSetAllowableTypes(a2));
        emit("F96 al_png2=%d", src_summary(kFxPngAlpha, kFxPngAlphaLen));
        emit("F96 al_jpg2=%d", src_summary(kFx84JpegStr, kFx84JpegStrLen));
    });
    RUN_CASE("allowable_null", {
        emit("F96 al_null=%d", (int)CGImageSourceSetAllowableTypes(NULL));
        emit("F96 al_null_jpg=%d", src_summary(kFx84JpegStr, kFx84JpegStrLen));
    });
    RUN_CASE("allowable_empty", {
        CFArrayRef a = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
        emit("F96 al_empty=%d", (int)CGImageSourceSetAllowableTypes(a));
        emit("F96 al_empty_jpg=%d", src_summary(kFx84JpegStr, kFx84JpegStrLen));
    });
    emit("F96 DONE");
    return 0;
}
