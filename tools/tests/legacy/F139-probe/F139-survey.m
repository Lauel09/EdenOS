/* SPDX-License-Identifier: MPL-2.0 */
/* F139 survey: CGImageDestination encode lengths/structure, roundtrip facts
   and the animation surface (cananim raw code + CGAnimateImage public result).
   Same source on host Mac and guest; every line starts with "F139S ". */
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/wait.h>
#include <dlfcn.h>
#include "F80-fixtures.h"
#include "F80-extra-fixtures.h"
#include "F84-fixtures.h"

#define RUN_CASE(label, ...) do { \
    emit("MARK %s", label); \
    pid_t _p = fork(); \
    if (_p == 0) { dup2(1, 2); __VA_ARGS__; fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        emit("CRASH %s sig=%d rc=%d", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WEXITSTATUS(_st) : -1); \
} while (0)

static void emit(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("F139S ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

/* Lines whose text starts with "var " are recorded but not gated: encoder
   bitstream internals that the host's closed encoders make unreproducible. */
static void emitvar(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("F139S var ");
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

static void imgfacts(const char *label, CGImageRef img, BOOL gateHash)
{
    if (!img) { emit("%s img=null", label); return; }
    size_t w = 0, h = 0;
    unsigned char *px = canonical_rgba(img, &w, &h);
    CGBitmapInfo bi = CGImageGetBitmapInfo(img);
    CGColorSpaceRef cs = CGImageGetColorSpace(img);
    char csb[128] = "-";
    int model = -1;
    if (cs) {
        model = (int)CGColorSpaceGetModel(cs);
        CFStringRef nm = CGColorSpaceCopyName(cs);
        if (nm) {
            CFStringGetCString(nm, csb, sizeof csb, kCFStringEncodingUTF8);
            CFRelease(nm);
        } else snprintf(csb, sizeof csb, "(unnamed)");
    }
    unsigned long long hash = px ? fnv(px, w * h * 4) : 0ULL;
    {
        /* Raw provider bytes: separates decoder output from the RGBA render. */
        CGDataProviderRef prov = CGImageGetDataProvider(img);
        CFDataRef raw = prov ? CGDataProviderCopyData(prov) : NULL;
        unsigned long long rh = raw ? fnv(CFDataGetBytePtr(raw), CFDataGetLength(raw)) : 0ULL;
        emitvar("%s rawhash=%016llx rawlen=%ld bpr=%zu", label, rh,
                raw ? (long)CFDataGetLength(raw) : 0L, CGImageGetBytesPerRow(img));
        if (raw) CFRelease(raw);
    }
    if (gateHash)
        emit("%s w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u order=%u cs=%s model=%d hash=%016llx",
             label, CGImageGetWidth(img), CGImageGetHeight(img),
             CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
             (unsigned)(bi & kCGBitmapAlphaInfoMask), (unsigned)(bi & kCGBitmapByteOrderMask),
             csb, model, hash);
    else {
        emit("%s w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u order=%u cs=%s model=%d",
             label, CGImageGetWidth(img), CGImageGetHeight(img),
             CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
             (unsigned)(bi & kCGBitmapAlphaInfoMask), (unsigned)(bi & kCGBitmapByteOrderMask),
             csb, model);
        emitvar("%s hash=%016llx", label, hash);
    }
    free(px);
}

static CFDataRef file_data(const unsigned char *b, unsigned long n)
{
    return CFDataCreate(NULL, b, (CFIndex)n);
}

/* eXIf payload tag list (var only): IFD0 and the EXIF sub-IFD. */
static void exif_tag_dump(const char *label, const unsigned char *q, uint32_t clen)
{
    if (clen < 8) return;
    int le = q[0] == 'I';
    #define ERD16(z) (le ? ((unsigned)(z)[1]<<8|(z)[0]) : ((unsigned)(z)[0]<<8|(z)[1]))
    #define ERD32(z) (le ? ((uint32_t)(z)[3]<<24|(uint32_t)(z)[2]<<16|(uint32_t)(z)[1]<<8|(z)[0]) : ((uint32_t)(z)[0]<<24|(uint32_t)(z)[1]<<16|(uint32_t)(z)[2]<<8|(z)[3]))
    uint32_t off = ERD32(q + 4);
    if (off + 2 > clen) return;
    unsigned n = ERD16(q + off);
    char buf[512]; size_t bl = 0;
    bl += (size_t)snprintf(buf + bl, sizeof buf - bl, " ifd0=%u:", n);
    for (unsigned i = 0; i < n && off + 2 + 12 * i + 12 <= clen; i++) {
        const unsigned char *e = q + off + 2 + 12 * i;
        bl += (size_t)snprintf(buf + bl, sizeof buf - bl, " %04x/%u/%u", ERD16(e), ERD16(e + 2), ERD32(e + 4));
        if (ERD16(e) == 0x8769) {
            uint32_t eo = ERD32(e + 8);
            if (eo + 2 <= clen) {
                unsigned en = ERD16(q + eo);
                bl += (size_t)snprintf(buf + bl, sizeof buf - bl, " exif=%u:", en);
                for (unsigned j = 0; j < en && eo + 2 + 12 * j + 12 <= clen; j++) {
                    const unsigned char *ee = q + eo + 2 + 12 * j;
                    bl += (size_t)snprintf(buf + bl, sizeof buf - bl, " %04x/%u/%u", ERD16(ee), ERD16(ee + 2), ERD32(ee + 4));
                }
            }
        }
    }
    #undef ERD16
    #undef ERD32
    emitvar("%s png exif%s", label, buf);
}

/* PNG: per-chunk lengths in file order. The iCCP payload is the ICC profile
   supplied by ColorSync for a named colour space (host gray = Apple's
   4508-byte profile), not an ImageIO encoder choice, so its length and the
   file total are recorded as var; everything else stays gated. */
static void png_struct(const char *label, CFDataRef d)
{
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    printf("F139S %s png", label);
    uint32_t idat0 = 0;
    BOOL hasIdat0 = NO;
    uint32_t iccpLen = 0;
    const unsigned char *exifPtr = NULL; uint32_t exifLen = 0;
    if (len >= 8 && !memcmp(p, "\x89PNG", 4)) {
        if (len >= 33) printf(" w=%u h=%u depth=%u ctype=%u",
            ((unsigned)p[16] << 24) | (p[17] << 16) | (p[18] << 8) | p[19],
            ((unsigned)p[20] << 24) | (p[21] << 16) | (p[22] << 8) | p[23],
            p[24], p[25]);
        for (CFIndex pos = 8; pos + 12 <= len; ) {
            uint32_t clen = ((uint32_t)p[pos] << 24) | (p[pos + 1] << 16) | (p[pos + 2] << 8) | p[pos + 3];
            if (!memcmp(p + pos + 4, "iCCP", 4)) iccpLen = clen;
            else printf(" %.4s=%u", p + pos + 4, clen);
            if (!memcmp(p + pos + 4, "eXIf", 4) && !exifPtr) { exifPtr = p + pos + 8; exifLen = clen; }
            if (!memcmp(p + pos + 4, "IDAT", 4) && clen >= 4 && !hasIdat0) {
                idat0 = ((uint32_t)p[pos + 8] << 24) | ((uint32_t)p[pos + 9] << 16) |
                        ((uint32_t)p[pos + 10] << 8) | p[pos + 11];
                hasIdat0 = YES;
            }
            pos += 12 + clen;
        }
    }
    printf("\n"); fflush(stdout);
    emitvar("%s png len=%ld iCCP=%u", label, (long)len, iccpLen);
    if (hasIdat0) emitvar("%s png idat0=%08x", label, idat0);
    if (exifPtr) exif_tag_dump(label, exifPtr, exifLen);
}

/* GIF graphic control extensions, in file order: packed flags and the
   transparent colour index. The packed byte's low bit is the transparency
   flag; the decoded CGImage's alpha info follows it. */
static void gif_gce_facts(const char *label, CFDataRef d)
{
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    if (len < 13 || memcmp(p, "GIF8", 4)) return;
    int hasGct = (p[10] & 0x80) != 0;
    CFIndex pos = 13 + (hasGct ? 3 * (1 << ((p[10] & 7) + 1)) : 0);
    char buf[256]; size_t bl = 0;
    int frames = 0;
    while (pos < len && frames < 8) {
        unsigned char blk = p[pos];
        if (blk == 0x21 && pos + 1 < len) {
            if (p[pos + 1] == 0xF9 && pos + 7 < len) {
                bl |= (size_t)snprintf(buf + bl, sizeof buf - bl, " gce%d=%02x/%u", frames, p[pos + 3], p[pos + 6]);
                frames++;
            }
            pos += 2;
            while (pos < len && p[pos]) pos += 1 + p[pos];
            pos++;
        } else if (blk == 0x2C) {
            if (pos + 9 >= len) break;
            int lct = (p[pos + 9] & 0x80) != 0;
            pos += 10 + (lct ? 3 * (1 << ((p[pos + 9] & 7) + 1)) : 0);
            pos++;
            while (pos < len && p[pos]) pos += 1 + p[pos];
            pos++;
        } else break;
    }
    emitvar("%s gif frames=%d%s", label, frames, buf);
}

/* JPEG: gated facts are the SOF geometry; the marker sequence and lengths are
   the host encoder's private bitstream choices, recorded but not gated. */
static void jpeg_struct(const char *label, CFDataRef d)
{
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    unsigned dw = 0, dh = 0, nc = 0;
    char mbuf[512]; size_t mlen = 0;
    mbuf[0] = 0;
    if (len >= 2 && p[0] == 0xFF && p[1] == 0xD8) {
        for (CFIndex i = 2; i + 4 <= len; ) {
            if (p[i] != 0xFF) break;
            unsigned m = p[i + 1];
            unsigned sl = ((unsigned)p[i + 2] << 8) | p[i + 3];
            if (mlen + 16 < sizeof mbuf)
                mlen += (size_t)snprintf(mbuf + mlen, sizeof mbuf - mlen, " %02X=%u", m, sl);
            if (m >= 0xC0 && m <= 0xC2 && i + 9 < len) {
                dh = ((unsigned)p[i + 5] << 8) | p[i + 6];
                dw = ((unsigned)p[i + 7] << 8) | p[i + 8];
                nc = p[i + 9];
            }
            if (m == 0xDA) break;
            i += 2 + sl;
        }
    }
    printf("F139S %s jpg dw=%u dh=%u nc=%u\n", label, dw, dh, nc);
    emitvar("%s jpg len=%ld markers=%s", label, (long)len, mbuf + 1);
}

/* TIFF IFD0 layout tags (var only): bit depth, samples, extra samples,
   photometric, compression, ICC presence. */
static void tiff_ifd_facts(const char *label, CFDataRef d)
{
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex len = CFDataGetLength(d);
    if (len < 8) return;
    int le = p[0] == 'I';
    #define TRD16(z) (le ? ((unsigned)(z)[1]<<8|(z)[0]) : ((unsigned)(z)[0]<<8|(z)[1]))
    #define TRD32(z) (le ? ((uint32_t)(z)[3]<<24|(uint32_t)(z)[2]<<16|(uint32_t)(z)[1]<<8|(z)[0]) : ((uint32_t)(z)[0]<<24|(uint32_t)(z)[1]<<16|(uint32_t)(z)[2]<<8|(z)[3]))
    uint32_t off = TRD32(p + 4);
    if (off + 2 > (uint32_t)len) return;
    unsigned n = TRD16(p + off);
    char buf[768]; size_t bl = 0;
    bl += (size_t)snprintf(buf + bl, sizeof buf - bl, " ifd0=%u:", n);
    for (unsigned i = 0; i < n && off + 2 + 12 * i + 12 <= (uint32_t)len; i++) {
        const unsigned char *e = p + off + 2 + 12 * i;
        unsigned tag = TRD16(e);
        switch (tag) {
        case 0x0100: case 0x0101: case 0x0102: case 0x0103: case 0x0106:
        case 0x0111: case 0x0112: case 0x0115: case 0x0116: case 0x0117:
        case 0x011A: case 0x011B: case 0x011C: case 0x0152: case 0x8773:
            if (bl + 40 < sizeof buf)
                bl += (size_t)snprintf(buf + bl, sizeof buf - bl, " %04x/%u/%u:%u",
                                      tag, TRD16(e + 2), TRD32(e + 4), TRD16(e + 8));
            break;
        default: break;
        }
    }
    #undef TRD16
    #undef TRD32
    emitvar("%s tiff%s", label, buf);
}

static void dest_struct(const char *label, CFStringRef type, CFDataRef d)
{
    if (type && CFEqual(type, CFSTR("public.png"))) png_struct(label, d);
    else if (type && CFEqual(type, CFSTR("public.jpeg"))) jpeg_struct(label, d);
    else {
        emitvar("%s other len=%ld", label, (long)CFDataGetLength(d));
        if (type && CFEqual(type, CFSTR("com.compuserve.gif"))) gif_gce_facts(label, d);
        if (type && CFEqual(type, CFSTR("public.tiff"))) tiff_ifd_facts(label, d);
    }
}

static const CFStringRef kTypes[4] = { CFSTR("public.png"), CFSTR("public.jpeg"),
                                      CFSTR("com.compuserve.gif"), CFSTR("public.tiff") };
static const char *const kTypeNames[4] = { "png", "jpg", "gif", "tiff" };

static void src_facts(const char *name, CGImageRef im)
{
    if (!im) { emitvar("SRC.%s img=null", name); return; }
    CGColorSpaceRef cs = CGImageGetColorSpace(im);
    char csb[128] = "-";
    int model = -1;
    if (cs) {
        model = (int)CGColorSpaceGetModel(cs);
        CFStringRef nm = CGColorSpaceCopyName(cs);
        if (nm) { CFStringGetCString(nm, csb, sizeof csb, kCFStringEncodingUTF8); CFRelease(nm); }
        else snprintf(csb, sizeof csb, "(unnamed)");
    }
    CGBitmapInfo bi = CGImageGetBitmapInfo(im);
    /* o2m: the model Onyx2D's own O2ColorSpaceGetModel reports (the value the
       O2 encoders check); cgm above is CoreGraphics's. srchash: the source
       pixels as the canonical render, so a decoder difference is separable
       from an encoder difference. */
    typedef int (*model_fn)(void *);
    model_fn om = (model_fn)dlsym(RTLD_DEFAULT, "O2ColorSpaceGetModel");
    int o2m = (om && cs) ? om(cs) : -99;
    size_t hw = 0, hh = 0;
    unsigned char *px = canonical_rgba(im, &hw, &hh);
    unsigned long long sh = px ? fnv(px, hw * hh * 4) : 0ULL;
    free(px);
    typedef CFDataRef (*icc_copy_fn)(CGColorSpaceRef);
    icc_copy_fn iccf = (cs && dlsym(RTLD_DEFAULT, "CGColorSpaceCopyICCData")) ? (icc_copy_fn)dlsym(RTLD_DEFAULT, "CGColorSpaceCopyICCData") : NULL;
    CFDataRef icc = iccf ? iccf(cs) : NULL;
    emitvar("SRC.%s w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u order=%u cs=%s model=%d o2m=%d srchash=%016llx icclen=%ld",
            name, CGImageGetWidth(im), CGImageGetHeight(im),
            CGImageGetBitsPerComponent(im), CGImageGetBitsPerPixel(im),
            (unsigned)(bi & kCGBitmapAlphaInfoMask), (unsigned)(bi & kCGBitmapByteOrderMask),
            csb, model, o2m, sh, icc ? (long)CFDataGetLength(icc) : -1L);
    if (icc) CFRelease(icc);
}

static void encode_one(const char *name, CGImageRef im, int roundtrip, BOOL lossySrc)
{
    if (!im) return;
    src_facts(name, im);
    for (int t = 0; t < 4; t++) {
        CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, kTypes[t], 1, NULL);
        char lab[128];
        snprintf(lab, sizeof lab, "ENC.%s.%s", name, kTypeNames[t]);
        if (!dst) { emit("%s dst=null", lab); CFRelease(out); continue; }
        CGImageDestinationAddImage(dst, im, NULL);
        bool ok = CGImageDestinationFinalize(dst);
        CFRelease(dst);
        emit("%s ok=%d", lab, ok ? 1 : 0);
        if (ok) {
            dest_struct(lab, kTypes[t], out);
            if (roundtrip) {
                CGImageSourceRef rs = CGImageSourceCreateWithData(out, NULL);
                CGImageRef rim = rs ? CGImageSourceCreateImageAtIndex(rs, 0, NULL) : NULL;
                char rl[128];
                snprintf(rl, sizeof rl, "RT.%s.%s", name, kTypeNames[t]);
                /* Lossless container roundtrips keep the host-exact pixel hash
                   gated; lossy/quantising ones (JPEG, GIF) and already-lossy
                   sources only record it. */
                BOOL gateHash = (t == 0 || t == 3) && !lossySrc;
                imgfacts(rl, rim, gateHash);
                if (rim) CGImageRelease(rim);
                if (rs) CFRelease(rs);
            }
        }
        CFRelease(out);
    }
}

static struct { const char *n; const unsigned char *b; unsigned long l; } g_fx[] = {
    {"gif3", kFxGif3, kFxGif3Len},
    {"apng", kFxApng, kFxApngLen},
    {"apng2", kFx84Apng2, kFx84Apng2Len},
    {"png16rgb", kFxPng16Rgb, kFxPng16RgbLen},
    {"png16rgba", kFxPng16Rgba, kFxPng16RgbaLen},
    {"pngalpha", kFxPngAlpha, kFxPngAlphaLen},
    {"pngsrgb", kFxPngSrgb, kFxPngSrgbLen},
    {"pnggama", kFxPngGama, kFxPngGamaLen},
    {"pngexif", kFxPngExif, kFxPngExifLen},
    {"jpg", kFxJpegPlain, kFxJpegPlainLen},
    {"jpg6", kFxJpegO6, kFxJpegO6Len},
    {"jpgexif", kFxJpegExifFull, kFxJpegExifFullLen},
    {"tiffle", kFxTiffLeRgb, kFxTiffLeRgbLen},
    {"tiffbe", kFxTiffBeGray, kFxTiffBeGrayLen},
    {"bmp24", kFxBmp24, kFxBmp24Len},
};
#define NFX (sizeof g_fx / sizeof g_fx[0])

static void encode_fixture(size_t fi)
{
    CFDataRef d = file_data(g_fx[fi].b, g_fx[fi].l);
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, 0, NULL) : NULL;
    if (s) CFRelease(s);
    CFRelease(d);
    encode_one(g_fx[fi].n, im, 1, !strncmp(g_fx[fi].n, "jpg", 3));
    if (im) CGImageRelease(im);
}

/* Synthetic images: deterministic 8x6 gradient. */
static CGImageRef synth8(CGBitmapInfo bi, size_t bpp, CGColorSpaceRef cs)
{
    size_t w = 8, h = 6, stride = w * bpp / 8;
    unsigned char *buf = malloc(stride * h);
    for (size_t y = 0; y < h; y++)
        for (size_t x = 0; x < stride; x++)
            buf[y * stride + x] = (unsigned char)(x * 31 + y * 17 + 3);
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, stride, cs, bi);
    if (!ctx) { free(buf); return NULL; }
    CGContextSetRGBFillColor(ctx, 0.9, 0.2, 0.45, 0.85);
    CGContextFillRect(ctx, CGRectMake(0, 0, 3, 2));
    CGContextSetRGBFillColor(ctx, 0.1, 0.7, 0.3, 0.4);
    CGContextFillRect(ctx, CGRectMake(2, 1, 4, 4));
    CGImageRef im = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    free(buf);
    return im;
}

static CGImageRef synth16rgb(void)
{
    size_t w = 4, h = 3;
    static unsigned char buf[4 * 3 * 6];
    for (size_t i = 0; i < sizeof buf; i++) buf[i] = (unsigned char)(i * 37 + 11);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, buf, sizeof buf, NULL);
    CGImageRef im = CGImageCreate(w, h, 16, 48, w * 6, cs, kCGImageAlphaNone,
                                 dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
    return im;
}

static CGImageRef synth16rgba(void)
{
    size_t w = 4, h = 3;
    static unsigned char buf[4 * 3 * 8];
    for (size_t i = 0; i < sizeof buf; i++) buf[i] = (unsigned char)(i * 29 + 5);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, buf, sizeof buf, NULL);
    CGImageRef im = CGImageCreate(w, h, 16, 64, w * 8, cs, kCGImageAlphaPremultipliedLast,
                                 dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
    return im;
}

static CGImageRef synthGray8(void)
{
    size_t w = 8, h = 6;
    /* static: the provider keeps this pointer past the function's return */
    static unsigned char buf[8 * 6];
    for (size_t y = 0; y < h; y++)
        for (size_t x = 0; x < w; x++)
            buf[y * w + x] = (unsigned char)(x * 31 + y * 17 + 3);
    /* Two flat patches, values chosen in plain C: drawing into a gray context
       is Onyx2D compositing, not an ImageIO encoder fact. */
    for (size_t y = 0; y < 2; y++)
        for (size_t x = 0; x < 3; x++) buf[y * w + x] = 0x7e;
    for (size_t y = 1; y < 5; y++)
        for (size_t x = 2; x < 6; x++) buf[y * w + x] = 0x64;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, buf, sizeof buf, NULL);
    CGImageRef im = CGImageCreate(w, h, 8, 8, w, cs, kCGImageAlphaNone,
                                 dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
    return im;
}

static void synth_case(void)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGImageRef a = synth8(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, 32, rgb);
    CGImageRef b = synth8(kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big, 32, rgb);
    CGImageRef c = synthGray8();
    CGImageRef d = synth16rgb();
    CGImageRef e = synth16rgba();
    encode_one("syn-rgba8", a, 1, NO);
    encode_one("syn-rgb8", b, 1, NO);
    encode_one("syn-gray8", c, 1, NO);
    encode_one("syn-rgb16", d, 1, NO);
    encode_one("syn-rgba16", e, 1, NO);
    if (a) CGImageRelease(a);
    if (b) CGImageRelease(b);
    if (c) CGImageRelease(c);
    if (d) CGImageRelease(d);
    if (e) CGImageRelease(e);
    CGColorSpaceRelease(rgb);
}

/* Animation: raw cananim int (SPI dlsym) + public CGAnimateImageDataWithBlock. */
typedef int32_t (*cananim_fn)(CGImageSourceRef);
typedef int32_t (*animate_fn)(CFDataRef, CFDictionaryRef, void (^)(size_t, CGImageRef, bool *));

static size_t g_animCalls;
static size_t g_animIdx[8];
static size_t g_animCount;
static bool g_animDone;

static void anim_case(size_t fi)
{
    const char *name = g_fx[fi].n;
    CFDataRef d = file_data(g_fx[fi].b, g_fx[fi].l);
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    if (!s) { emit("ANIM.%s src=null", name); CFRelease(d); return; }
    cananim_fn ca = (cananim_fn)dlsym(RTLD_DEFAULT, "CGImageSourceCanAnimate");
    int32_t raw = ca ? ca(s) : 12345;
    size_t count = CGImageSourceGetCount(s);
    emit("ANIM.%s count=%zu cananim_raw=%d", name, count, (int)raw);
    CFRelease(s);

    animate_fn an = (animate_fn)dlsym(RTLD_DEFAULT, "CGAnimateImageDataWithBlock");
    if (!an) { emit("ANIM.%s animate=no-symbol", name); CFRelease(d); return; }
    g_animCalls = 0; g_animDone = false; g_animCount = count;
    memset(g_animIdx, 0, sizeof g_animIdx);
    CFMutableDictionaryRef opts = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    int loops = 1;
    CFNumberRef ln = CFNumberCreate(NULL, kCFNumberIntType, &loops);
    CFDictionarySetValue(opts, CFSTR("LoopCount"), ln);
    CFRelease(ln);
    int32_t rc = an(d, opts, ^(size_t index, CGImageRef image, bool *stop) {
        if (g_animCalls < 8) g_animIdx[g_animCalls] = index;
        g_animCalls++;
        if (g_animCalls >= g_animCount || g_animCalls >= 8) { *stop = true; g_animDone = true; }
    });
    CFRelease(opts);
    /* pump until one full play was delivered or 3 s pass */
    CFAbsoluteTime start = CFAbsoluteTimeGetCurrent();
    while (rc == 0 && !g_animDone && CFAbsoluteTimeGetCurrent() - start < 3.0)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, true);
    emit("ANIM.%s animate rc=%d calls=%zu idx=%zu,%zu,%zu", name, (int)rc, g_animCalls,
         g_animIdx[0], g_animIdx[1], g_animIdx[2]);
    CFRelease(d);
}

/* Optional argv[1]: run only the cases whose label contains it, so a
   focused guest run stays inside the console capture. No argument runs
   everything, which is what the golden generation uses. */
int main(int argc, char **argv)
{
    const char *only = argc > 1 ? argv[1] : NULL;
    for (size_t i = 0; i < NFX; i++) {
        char lab[64];
        snprintf(lab, sizeof lab, "enc-%s", g_fx[i].n);
        if (only && !strstr(lab, only)) continue;
        size_t ii = i;
        RUN_CASE(lab, encode_fixture(ii));
    }
    if (!only || strstr("synth", only)) RUN_CASE("synth", synth_case());
    static const char *const animNames[] = { "gif3", "apng", "pngalpha", "jpg", "tiffle" };
    for (size_t i = 0; i < NFX; i++) {
        int wanted = 0;
        for (size_t k = 0; k < sizeof animNames / sizeof animNames[0]; k++)
            if (!strcmp(g_fx[i].n, animNames[k])) wanted = 1;
        if (!wanted) continue;
        char lab[64];
        snprintf(lab, sizeof lab, "anim-%s", g_fx[i].n);
        if (only && !strstr(lab, only)) continue;
        size_t ii = i;
        RUN_CASE(lab, anim_case(ii));
    }
    return 0;
}
