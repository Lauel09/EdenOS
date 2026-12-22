/* SPDX-License-Identifier: MPL-2.0 */
/* F117 survey: incremental source, animation surface, destination encode
   roundtrip, properties copy roundtrip. Forked cases so a guest crash in one
   case does not hide the rest. Host first, then guest. */
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <unistd.h>
#include <sys/wait.h>

#include "F80-fixtures.h"
#include "F80-extra-fixtures.h"
#include "F84-fixtures.h"

extern bool CGImageSourceCanAnimate(CGImageSourceRef);

static void emit(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("F120S ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

#define RUN_CASE(label, ...) do { \
    emit("MARK %s", label); \
    pid_t _p = fork(); \
    if (_p == 0) { dup2(1, 2); __VA_ARGS__; fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        emit("CRASH %s sig=%d rc=%d", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WEXITSTATUS(_st) : -1); \
} while (0)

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

static const char *valstr(CFTypeRef v, char *b, size_t n)
{
    if (!v) return "-";
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID())
        return CFStringGetCString((CFStringRef)v, b, (CFIndex)n, kCFStringEncodingUTF8) ? b : "?s";
    if (t == CFNumberGetTypeID()) {
        double d = 0; CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &d);
        snprintf(b, n, "%g", d); return b;
    }
    if (t == CFBooleanGetTypeID()) return CFBooleanGetValue((CFBooleanRef)v) ? "true" : "false";
    if (t == CFArrayGetTypeID()) { snprintf(b, n, "[%ld]", (long)CFArrayGetCount((CFArrayRef)v)); return b; }
    if (t == CFDictionaryGetTypeID()) { snprintf(b, n, "{%ld}", (long)CFDictionaryGetCount((CFDictionaryRef)v)); return b; }
    if (t == CFDataGetTypeID()) { snprintf(b, n, "d%ld", (long)CFDataGetLength((CFDataRef)v)); return b; }
    snprintf(b, n, "?%lu", (unsigned long)t); return b;
}

static int cmpstr(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void dump_dict_level(const char *prefix, CFDictionaryRef d)
{
    if (!d) { emit("%s=null", prefix); return; }
    CFIndex n = CFDictionaryGetCount(d);
    const void **keys = calloc(n ? n : 1, sizeof *keys);
    const void **vals = calloc(n ? n : 1, sizeof *vals);
    CFDictionaryGetKeysAndValues(d, keys, vals);
    char **ss = calloc(n ? n : 1, sizeof *ss);
    for (CFIndex i = 0; i < n; i++) {
        char kb[256] = "?";
        valstr(keys[i], kb, sizeof kb);
        ss[i] = strdup(kb);
    }
    qsort(ss, n, sizeof *ss, cmpstr);
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef k = CFStringCreateWithCString(NULL, ss[i], kCFStringEncodingUTF8);
        CFTypeRef v = k ? CFDictionaryGetValue(d, k) : NULL;
        char vb[512];
        if (v && CFGetTypeID(v) == CFDictionaryGetTypeID()) {
            char p2[320];
            snprintf(p2, sizeof p2, "%s.%s", prefix, ss[i]);
            dump_dict_level(p2, (CFDictionaryRef)v);
        } else {
            emit("%s.%s=%s", prefix, ss[i], valstr(v, vb, sizeof vb));
        }
        if (k) CFRelease(k);
    }
    for (CFIndex i = 0; i < n; i++) free(ss[i]);
    free(ss); free((void *)keys); free((void *)vals);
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

static int mean_abs_diff(CGImageRef a, CGImageRef b, int *mae)
{
    size_t wa, ha, wb, hb;
    unsigned char *pa = canonical_rgba(a, &wa, &ha);
    unsigned char *pb = canonical_rgba(b, &wb, &hb);
    int ok = 0;
    if (pa && pb && wa == wb && ha == hb) {
        unsigned long long s = 0;
        for (size_t i = 0; i < wa * ha * 4; i++) s += (unsigned)(pa[i] > pb[i] ? pa[i] - pb[i] : pb[i] - pa[i]);
        *mae = (int)(s / (wa * ha * 4));
        ok = 1;
    }
    free(pa); free(pb);
    return ok;
}

static CFDataRef file_data(const unsigned char *b, unsigned long n)
{
    return CFDataCreate(NULL, b, (CFIndex)n);
}

static struct { const char *n; const unsigned char *b; unsigned long l; } g_fx[] = {
    {"gif3", kFxGif3, kFxGif3Len},
    {"gifloop0", kFxGifLoop0, kFxGifLoop0Len},
    {"gifdelays", kFxGifDelays, kFxGifDelaysLen},
    {"apng", kFxApng, kFxApngLen},
    {"apng2", kFx84Apng2, kFx84Apng2Len},
    {"apng00", kFx84Apng00, kFx84Apng00Len},
    {"png16rgb", kFxPng16Rgb, kFxPng16RgbLen},
    {"png16rgba", kFxPng16Rgba, kFxPng16RgbaLen},
    {"pngalpha", kFxPngAlpha, kFxPngAlphaLen},
    {"jpg", kFxJpegPlain, kFxJpegPlainLen},
    {"jpg6", kFxJpegO6, kFxJpegO6Len},
    {"pngexif", kFxPngExif, kFxPngExifLen},
};
#define NFX (sizeof g_fx / sizeof g_fx[0])

static void anim_case(size_t fi)
{
    const unsigned char *b = g_fx[fi].b; unsigned long n = g_fx[fi].l;
    const char *name = g_fx[fi].n;
    CFDataRef d = file_data(b, n);
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    if (!s) { emit("A.%s src=null", name); CFRelease(d); return; }
    size_t cnt = CGImageSourceGetCount(s);
    emit("A.%s count=%zu cananim=%d", name, cnt, CGImageSourceCanAnimate(s) ? 1 : 0);
    CFDictionaryRef fp = CGImageSourceCopyProperties(s, NULL);
    char lab[64]; snprintf(lab, sizeof lab, "A.%s.file", name);
    dump_dict_level(lab, fp);
    if (fp) CFRelease(fp);
    for (size_t i = 0; i < cnt && i < 4; i++) {
        CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(s, i, NULL);
        snprintf(lab, sizeof lab, "A.%s.p%zu", name, i);
        dump_dict_level(lab, p);
        if (p) CFRelease(p);
        CGImageRef im = CGImageSourceCreateImageAtIndex(s, i, NULL);
        snprintf(lab, sizeof lab, "A.%s.i%zu", name, i);
        imgfacts(lab, im);
        if (im) CGImageRelease(im);
    }
    CFRelease(s); CFRelease(d);
}

static void inc_case(size_t fi, const double *fr, int nfr, const char *tag)
{
    const unsigned char *b = g_fx[fi].b; unsigned long n = g_fx[fi].l;
    const char *name = g_fx[fi].n;
    CGImageSourceRef s = CGImageSourceCreateIncremental(NULL);
    emit("%s.%s start st=%d s0=%d cnt=%zu type=%d", tag, name,
         (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0),
         CGImageSourceGetCount(s), CGImageSourceGetType(s) ? 1 : 0);
    for (int i = 0; i < nfr; i++) {
        unsigned long upto = (unsigned long)(n * fr[i]);
        CFDataRef d = file_data(b, upto);
        CGImageSourceUpdateData(s, d, false); CFRelease(d);
        CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(s, 0, NULL);
        CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
        emit("%s.%s inc%d len=%lu st=%d s0=%d s1=%d cnt=%zu type=%d props=%d img=%d",
             tag, name, i, upto, (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0),
             (int)CGImageSourceGetStatusAtIndex(s, 1), CGImageSourceGetCount(s),
             CGImageSourceGetType(s) ? 1 : 0, p ? 1 : 0, im ? 1 : 0);
        if (p) CFRelease(p);
        if (im) CGImageRelease(im);
    }
    CFDataRef full = file_data(b, n);
    CGImageSourceUpdateData(s, full, true);
    CFRelease(full);
    CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
    emit("%s.%s final st=%d s0=%d cnt=%zu img=%d", tag, name,
         (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0),
         CGImageSourceGetCount(s), im ? 1 : 0);
    if (im) CGImageRelease(im);
    CFDataRef tail = file_data(b + n / 2, n - n / 2);
    CGImageSourceUpdateData(s, tail, false); CFRelease(tail);
    emit("%s.%s postfinal st=%d cnt=%zu", tag, name, (int)CGImageSourceGetStatus(s), CGImageSourceGetCount(s));
    CFRelease(s);
}

static void encode_case(size_t fi, CFStringRef type, const char *tn, double quality)
{
    const char *name = g_fx[fi].n;
    CFDataRef d = file_data(g_fx[fi].b, g_fx[fi].l);
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, 0, NULL) : NULL;
    if (s) CFRelease(s);
    CFRelease(d);
    if (!im) { emit("C.%s.%s src=null", name, tn); return; }
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, type, 1, NULL);
    if (!dst) { emit("C.%s.%s dst=null", name, tn); CFRelease(out); CGImageRelease(im); return; }
    CFMutableDictionaryRef opts = NULL;
    if (quality > 0) {
        opts = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFNumberRef qn = CFNumberCreate(NULL, kCFNumberDoubleType, &quality);
        CFDictionarySetValue(opts, CFSTR("kCGImageDestinationLossyCompressionQuality"), qn);
        CFRelease(qn);
    }
    CGImageDestinationAddImage(dst, im, opts);
    bool ok = CGImageDestinationFinalize(dst);
    CFRelease(dst);
    if (opts) CFRelease(opts);
    emit("C.%s.%s ok=%d len=%ld", name, tn, ok ? 1 : 0, (long)CFDataGetLength(out));
    if (ok && CFDataGetLength(out) > 0) {
        CGImageSourceRef rs = CGImageSourceCreateWithData(out, NULL);
        CGImageRef rim = rs ? CGImageSourceCreateImageAtIndex(rs, 0, NULL) : NULL;
        char lab[96];
        snprintf(lab, sizeof lab, "C.%s.%s.rt", name, tn);
        imgfacts(lab, rim);
        if (rim) {
            int mae = -1;
            if (mean_abs_diff(im, rim, &mae)) {
                size_t w, h; unsigned char *a = canonical_rgba(im, &w, &h);
                unsigned char *c = canonical_rgba(rim, &w, &h);
                int exact = (a && c && !memcmp(a, c, w * h * 4));
                free(a); free(c);
                emit("C.%s.%s.mae=%d exact=%d", name, tn, mae, exact);
            }
            CGImageRelease(rim);
        }
        if (rs) { CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(rs, 0, NULL); emit("C.%s.%s rtprops=%d", name, tn, p ? 1 : 0); if (p) CFRelease(p); }
        if (rs) CFRelease(rs);
    }
    CGImageRelease(im);
    CFRelease(out);
}

static void propcopy_case(size_t fi, CFStringRef type, int addAfterFinal)
{
    const char *name = g_fx[fi].n;
    CFDataRef d = file_data(g_fx[fi].b, g_fx[fi].l);
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    if (!s) { emit("D.%s src=null", name); CFRelease(d); return; }
    CFDictionaryRef p0 = CGImageSourceCopyPropertiesAtIndex(s, 0, NULL);
    CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, type, 1, NULL);
    if (!dst || !im) {
        emit("D.%s dst=%d im=%d", name, dst ? 1 : 0, im ? 1 : 0);
        if (dst) CFRelease(dst);
        if (im) CGImageRelease(im);
        if (p0) CFRelease(p0);
        CFRelease(s); CFRelease(d); CFRelease(out);
        return;
    }
    CGImageDestinationAddImage(dst, im, p0);
    bool ok = CGImageDestinationFinalize(dst);
    emit("D.%s ok=%d len=%ld", name, ok ? 1 : 0, (long)CFDataGetLength(out));
    if (ok) {
        CGImageSourceRef rs = CGImageSourceCreateWithData(out, NULL);
        CFDictionaryRef p1 = rs ? CGImageSourceCopyPropertiesAtIndex(rs, 0, NULL) : NULL;
        char lab[64]; snprintf(lab, sizeof lab, "D.%s.re", name);
        dump_dict_level(lab, p1);
        if (p1) CFRelease(p1);
        if (rs) CFRelease(rs);
    }
    if (addAfterFinal) {
        CGImageDestinationAddImage(dst, im, p0);
        emit("D.%s addafterfinal done", name);
    }
    CFRelease(dst); CGImageRelease(im); if (p0) CFRelease(p0);
    CFRelease(s); CFRelease(d); CFRelease(out);
}

static void copyimgsrc_case(size_t fi, CFStringRef type, const char *tn)
{
    const char *name = g_fx[fi].n;
    CFDataRef d = file_data(g_fx[fi].b, g_fx[fi].l);
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = s ? CGImageDestinationCreateWithData(out, type, 1, NULL) : NULL;
    if (!dst) { emit("E.%s.%s dst=null", name, tn); if (s) CFRelease(s); CFRelease(d); CFRelease(out); return; }
    CFErrorRef err = NULL;
    bool ok = CGImageDestinationCopyImageSource(dst, s, NULL, &err);
    bool fin = ok ? CGImageDestinationFinalize(dst) : false;
    emit("E.%s.%s ok=%d fin=%d len=%ld err=%ld", name, tn, ok ? 1 : 0, fin ? 1 : 0, (long)CFDataGetLength(out), err ? (long)CFErrorGetCode(err) : -1);
    if (err) CFRelease(err);
    if (fin && CFDataGetLength(out) > 0) {
        CGImageSourceRef rs = CGImageSourceCreateWithData(out, NULL);
        CGImageRef rim = rs ? CGImageSourceCreateImageAtIndex(rs, 0, NULL) : NULL;
        char lab[96]; snprintf(lab, sizeof lab, "E.%s.%s.rt", name, tn);
        imgfacts(lab, rim);
        if (rim) CGImageRelease(rim);
        if (rs) { emit("E.%s.%s cnt=%zu", name, tn, CGImageSourceGetCount(rs)); CFRelease(rs); }
    }
    CFRelease(dst); CFRelease(s); CFRelease(d); CFRelease(out);
}

int main(void)
{
    for (size_t i = 0; i < NFX; i++) { char lab[32]; snprintf(lab, sizeof lab, "anim-%s", g_fx[i].n); RUN_CASE(lab, anim_case(i)); }
    double fr1[] = {0.02, 0.05, 0.10, 0.20, 0.35, 0.50, 0.70, 0.85, 0.95};
    double fr2[] = {0.20, 0.50, 0.90};
    for (size_t i = 0; i < NFX; i++) { char lab[32]; snprintf(lab, sizeof lab, "inc-%s", g_fx[i].n); RUN_CASE(lab, inc_case(i, fr1, 9, "B")); snprintf(lab, sizeof lab, "inc2-%s", g_fx[i].n); RUN_CASE(lab, inc_case(i, fr2, 3, "B2")); }
    for (size_t i = 0; i < NFX; i++) {
        char lab[40];
        snprintf(lab, sizeof lab, "enc-%s-png", g_fx[i].n); RUN_CASE(lab, encode_case(i, CFSTR("public.png"), "png", 0));
        snprintf(lab, sizeof lab, "enc-%s-jpg", g_fx[i].n); RUN_CASE(lab, encode_case(i, CFSTR("public.jpeg"), "jpg", 0));
        snprintf(lab, sizeof lab, "enc-%s-jpgq50", g_fx[i].n); RUN_CASE(lab, encode_case(i, CFSTR("public.jpeg"), "jpgq50", 0.5));
        snprintf(lab, sizeof lab, "enc-%s-tiff", g_fx[i].n); RUN_CASE(lab, encode_case(i, CFSTR("public.tiff"), "tiff", 0));
        snprintf(lab, sizeof lab, "enc-%s-gif", g_fx[i].n); RUN_CASE(lab, encode_case(i, CFSTR("com.compuserve.gif"), "gif", 0));
        snprintf(lab, sizeof lab, "enc-%s-bmp", g_fx[i].n); RUN_CASE(lab, encode_case(i, CFSTR("com.microsoft.bmp"), "bmp", 0));
        snprintf(lab, sizeof lab, "cp-%s-png", g_fx[i].n); RUN_CASE(lab, copyimgsrc_case(i, CFSTR("public.png"), "png"));
        snprintf(lab, sizeof lab, "cp-%s-jpg", g_fx[i].n); RUN_CASE(lab, copyimgsrc_case(i, CFSTR("public.jpeg"), "jpg"));
    }
    RUN_CASE("prop-jpg", propcopy_case(9, CFSTR("public.jpeg"), 0));
    RUN_CASE("prop-jpg6", propcopy_case(10, CFSTR("public.jpeg"), 0));
    RUN_CASE("prop-png", propcopy_case(6, CFSTR("public.png"), 0));
    RUN_CASE("prop-pngexif", propcopy_case(11, CFSTR("public.png"), 0));
    RUN_CASE("prop-gif", propcopy_case(0, CFSTR("com.compuserve.gif"), 0));
    RUN_CASE("prop-apng", propcopy_case(4, CFSTR("public.png"), 0));
    RUN_CASE("prop-addafterfinal", propcopy_case(9, CFSTR("public.jpeg"), 1));
    emit("DONE");
    return 0;
}
