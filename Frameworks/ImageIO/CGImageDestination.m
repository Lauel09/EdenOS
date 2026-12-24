/* SPDX-License-Identifier: MPL-2.0 */
/* ImageIO-owned CGImageDestination entry points.
   PNG: own encoder (host-verified: MSAD filter choice, zlib level 1,
   window bits sized to the filtered stream, sRGB/eXIf/pHYs chunks).
   JPEG: Onyx2D libjpeg encoder plus host-shape post-processing
   (JFIF density defaults, EXIF APP1 with pixel dimensions).
   GIF: own GIF87a encoder (uniform 256-colour palette, clear-code LZW).
   Other host-listed types delegate to Onyx2D (TIFF works; the rest are
   a documented gap). Unknown types return NULL, as the host does. */
#import <ImageIO/CGImageDestination.h>
#import <ImageIO/CGImageSource.h>
#import <ImageIO/CGImageMetadata.h>
#import "IIOCodecs.h"
#import "IIOIptcParser.h"
#include "../../Libraries/Libsystem/eden_unimpl.h"
#include "ShareICCData.h"
#include "F151AdobePNGProfile.h"
#import <CoreGraphics/CGImage.h>
#import <CoreGraphics/CGColorSpace.h>
#import <CoreGraphics/CGDataProvider.h>
#import <CoreGraphics/CGDataConsumer.h>
#import <CoreGraphics/CGBitmapContext.h>
#import <CoreGraphics/CGImageProperties.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSMutableDictionary.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSNumber.h>
#import <Onyx2D/O2ImageDestination.h>
#import <Onyx2D/O2DataConsumer.h>
#import <zlib.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>

static const char *const kDestTypeIds[] = {
    "public.jpeg", "public.png", "com.compuserve.gif", "public.tiff",
    "org.webmproject.webp",
    "public.jpeg-2000", "com.apple.atx", "org.khronos.ktx", "org.khronos.ktx2",
    "org.khronos.astc", "com.microsoft.dds", "public.heic", "public.heics",
    "public.avif", "com.microsoft.ico", "com.microsoft.bmp", "com.apple.icns",
    "com.adobe.photoshop-image", "com.adobe.pdf", "com.truevision.tga-image",
    "com.ilm.openexr-image", "public.pbm", "public.pvr", NULL
};

static BOOL uti_in_list(CFStringRef uti)
{
    if (!uti) return NO;
    for (int i = 0; kDestTypeIds[i]; i++) {
        CFStringRef s = CFStringCreateWithCString(NULL, kDestTypeIds[i], kCFStringEncodingUTF8);
        BOOL eq = CFEqual(uti, s);
        CFRelease(s);
        if (eq) return YES;
    }
    return NO;
}
static BOOL uti_is(CFStringRef uti, const char *name)
{
    if (!uti) return NO;
    CFStringRef s = CFStringCreateWithCString(NULL, name, kCFStringEncodingUTF8);
    BOOL eq = CFEqual(uti, s);
    CFRelease(s);
    return eq;
}

const CFStringRef kCGImageDestinationLossyCompressionQuality = (CFStringRef)@"kCGImageDestinationLossyCompressionQuality";
const CFStringRef kCGImageDestinationBackgroundColor = (CFStringRef)@"kCGImageDestinationBackgroundColor";
const CFStringRef kCGImageDestinationImageMaxPixelSize = (CFStringRef)@"kCGImageDestinationImageMaxPixelSize";
const CFStringRef kCGImageDestinationEmbedThumbnail = (CFStringRef)@"kCGImageDestinationEmbedThumbnail";
const CFStringRef kCGImageDestinationOptimizeColorForSharing = (CFStringRef)@"kCGImageDestinationOptimizeColorForSharing";
const CFStringRef kCGImageDestinationMetadata = (CFStringRef)@"kCGImageDestinationMetadata";
const CFStringRef kCGImageDestinationMergeMetadata = (CFStringRef)@"kCGImageDestinationMergeMetadata";
const CFStringRef kCGImageDestinationDateTime = (CFStringRef)@"kCGImageDestinationDateTime";
const CFStringRef kCGImageDestinationOrientation = (CFStringRef)@"kCGImageDestinationOrientation";
const CFStringRef kCGImageDestinationPreserveGainMap = (CFStringRef)@"kCGImageDestinationPreserveGainMap";
const CFStringRef kCGImageMetadataShouldExcludeXMP = (CFStringRef)@"kCGImageMetadataShouldExcludeXMP";
const CFStringRef kCGImageMetadataShouldExcludeGPS = (CFStringRef)@"kCGImageMetadataShouldExcludeGPS";

CFTypeID CGImageDestinationGetTypeID(void)
{
    return (CFTypeID)78; /* host-observed value */
}

CFArrayRef CGImageDestinationCopyTypeIdentifiers(void)
{
    CFMutableArrayRef result = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (int i = 0; kDestTypeIds[i]; i++)
        CFArrayAppendValue(result, CFStringCreateWithCString(NULL, kDestTypeIds[i], kCFStringEncodingUTF8));
    return result;
}

/* ---------- pixel extraction ---------- */
typedef struct {
    uint32_t w, h;
    int ctype; /* PNG colour type: 0 gray, 2 rgb, 3 indexed, 4 gray+alpha, 6 rgba */
    int depth; /* 8 or 16 bits per sample */
    unsigned char palette[256 * 3];
    int paletteCount;
    unsigned char *rows;
    uint32_t stride;
} pixdata;

static void pixdata_free(pixdata *p) { free(p->rows); p->rows = NULL; }

static unsigned rd16(const unsigned char *p, BOOL little)
{
    return little ? ((unsigned)p[0] | ((unsigned)p[1] << 8)) : (((unsigned)p[0] << 8) | p[1]);
}
static void wr16be(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)(v >> 8);
    p[1] = (unsigned char)v;
}
static unsigned unpremult16(unsigned p, unsigned a)
{
    if (a == 65535) return p;
    if (a == 0) return 0;
    unsigned long long c = ((unsigned long long)p * 65535 + a / 2) / a;
    return c > 65535 ? 65535 : (unsigned)c;
}

static unsigned char unpremult(unsigned char p, unsigned char a)
{
    if (a == 255) return p;
    if (a == 0) return 0;
    int c = ((int)p * 255 + a / 2) / a;
    return (unsigned char)(c > 255 ? 255 : c);
}

static BOOL draw_rgba(CGImageRef img, pixdata *out)
{
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    unsigned char *buf = calloc(w * h * 4, 1);
    if (!buf) return NO;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, w * 4, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    if (!ctx) { CGColorSpaceRelease(cs); free(buf); return NO; }
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), img);
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    out->w = w; out->h = h; out->ctype = 6; out->stride = w * 4; out->rows = buf;
    return YES;
}

static BOOL extract_pixels(CGImageRef img, pixdata *out)
{
    memset(out, 0, sizeof *out);
    out->depth = 8;
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    size_t bpc = CGImageGetBitsPerComponent(img), bpp = CGImageGetBitsPerPixel(img);
    size_t bpr = CGImageGetBytesPerRow(img);
    CGBitmapInfo bitmapInfo = CGImageGetBitmapInfo(img);
    CGColorSpaceRef cs = CGImageGetColorSpace(img);
    CGColorSpaceModel model = cs ? CGColorSpaceGetModel(cs) : kCGColorSpaceModelUnknown;
    if (!w || !h) return draw_rgba(img, out);
    CGDataProviderRef prov = CGImageGetDataProvider(img);
    CFDataRef raw = prov ? CGDataProviderCopyData(prov) : NULL;
    if (!raw) return draw_rgba(img, out);
    const unsigned char *src = CFDataGetBytePtr(raw);
    CFIndex rawlen = CFDataGetLength(raw);
    size_t packedStride = w * (bpp / 8);
    size_t srcStride = (bpr && rawlen >= (CFIndex)(bpr * h)) ? bpr : packedStride;
    if (rawlen < (CFIndex)(srcStride * h)) { CFRelease(raw); return draw_rgba(img, out); }
    CGImageAlphaInfo alpha = (CGImageAlphaInfo)(bitmapInfo & kCGBitmapAlphaInfoMask);
    BOOL ok = NO;
    if (bpc == 16) {
        unsigned byteOrder = bitmapInfo & kCGBitmapByteOrderMask;
        BOOL little = (byteOrder == kCGBitmapByteOrder16Little);
        BOOL first = (alpha == kCGImageAlphaPremultipliedFirst || alpha == kCGImageAlphaFirst || alpha == kCGImageAlphaNoneSkipFirst);
        BOOL premult = (alpha == kCGImageAlphaPremultipliedLast || alpha == kCGImageAlphaPremultipliedFirst);
        BOOL hasAlpha = !(alpha == kCGImageAlphaNoneSkipLast || alpha == kCGImageAlphaNoneSkipFirst || alpha == kCGImageAlphaNone);
        size_t ncomp = bpp / 16;
        out->depth = 16;
        if (model == kCGColorSpaceModelMonochrome && (ncomp == 1 || (ncomp == 2 && hasAlpha))) {
            size_t opix = (hasAlpha ? 2 : 1) * 2;
            out->rows = malloc(w * h * opix);
            out->stride = (uint32_t)(w * opix);
            out->ctype = hasAlpha ? 4 : 0;
            for (size_t y = 0; y < h; y++)
                for (size_t x = 0; x < w; x++) {
                    const unsigned char *sp = src + y * srcStride + x * ncomp * 2;
                    unsigned g = rd16(sp + (first ? 2 : 0), little);
                    unsigned a = hasAlpha ? rd16(sp + (first ? 0 : 2), little) : 65535;
                    if (premult) g = unpremult16(g, a);
                    unsigned char *dp = out->rows + (y * w + x) * opix;
                    wr16be(dp, g);
                    if (hasAlpha) wr16be(dp + 2, a);
                }
            ok = YES;
        } else if (model == kCGColorSpaceModelRGB && ncomp >= 3) {
            size_t opix = (hasAlpha ? 4 : 3) * 2;
            out->rows = malloc(w * h * opix);
            out->stride = (uint32_t)(w * opix);
            out->ctype = hasAlpha ? 6 : 2;
            for (size_t y = 0; y < h; y++)
                for (size_t x = 0; x < w; x++) {
                    const unsigned char *sp = src + y * srcStride + x * ncomp * 2;
                    unsigned r = rd16(sp + (first ? 2 : 0), little);
                    unsigned g = rd16(sp + (first ? 4 : 2), little);
                    unsigned b = rd16(sp + (first ? 6 : 4), little);
                    unsigned a = hasAlpha ? rd16(sp + (first ? 0 : 6), little) : 65535;
                    if (premult) { r = unpremult16(r, a); g = unpremult16(g, a); b = unpremult16(b, a); }
                    unsigned char *dp = out->rows + (y * w + x) * opix;
                    wr16be(dp, r); wr16be(dp + 2, g); wr16be(dp + 4, b);
                    if (hasAlpha) wr16be(dp + 6, a);
                }
            ok = YES;
        }
    } else if (bpc != 8) {
        /* unsupported sample size: fall back to the RGBA draw below */
    } else if (model == kCGColorSpaceModelUnknown && bpp == 8 && alpha == kCGImageAlphaOnly) {
        /* alpha-only: the host writes gray+alpha with a zero gray channel */
        out->rows = malloc(w * h * 2);
        out->stride = (uint32_t)(w * 2);
        out->ctype = 4; out->depth = 8;
        for (size_t y = 0; y < h; y++)
            for (size_t x = 0; x < w; x++) {
                out->rows[(y * w + x) * 2] = 0;
                out->rows[(y * w + x) * 2 + 1] = src[y * srcStride + x];
            }
        ok = YES;
    } else if (model == kCGColorSpaceModelIndexed && bpp == 8 && alpha == kCGImageAlphaNone &&
               [(id)cs respondsToSelector:@selector(paletteBytes)]) {
        id ix = (id)cs;
        CGColorSpaceRef base = (CGColorSpaceRef)[ix baseColorSpace];
        unsigned hival = [ix hival];
        const unsigned char *pal = [ix paletteBytes];
        size_t ncomp = base ? CGColorSpaceGetNumberOfComponents(base) : 0;
        if (ncomp == 3 && hival < 256) {
            out->rows = malloc(w * h);
            out->stride = (uint32_t)w;
            out->ctype = 3; out->depth = 8;
            out->paletteCount = (int)hival + 1;
            memcpy(out->palette, pal, (hival + 1) * 3);
            for (size_t y = 0; y < h; y++) memcpy(out->rows + y * w, src + y * srcStride, w);
            ok = YES;
        }
    } else if (model == kCGColorSpaceModelMonochrome && bpp == 8 && alpha == kCGImageAlphaNone) {
        out->rows = malloc(w * h); out->stride = w; out->ctype = 0;
        for (size_t y = 0; y < h; y++) memcpy(out->rows + y * w, src + y * srcStride, w);
        ok = YES;
    } else if (model == kCGColorSpaceModelMonochrome && bpp == 16 && alpha == kCGImageAlphaLast) {
        out->rows = malloc(w * h * 2); out->stride = w * 2; out->ctype = 4;
        for (size_t y = 0; y < h; y++)
            for (size_t x = 0; x < w; x++) {
                const unsigned char *sp = src + y * srcStride + x * 2;
                unsigned char *dp = out->rows + y * w * 2 + x * 2;
                dp[0] = sp[0]; dp[1] = sp[1];
            }
        ok = YES;
    } else if (model == kCGColorSpaceModelRGB && bpp == 24 && alpha == kCGImageAlphaNone) {
        out->rows = malloc(w * h * 3); out->stride = w * 3; out->ctype = 2;
        for (size_t y = 0; y < h; y++) memcpy(out->rows + y * w * 3, src + y * srcStride, w * 3);
        ok = YES;
    } else if (model == kCGColorSpaceModelRGB && bpp == 32) {
        unsigned byteOrder = bitmapInfo & kCGBitmapByteOrderMask;
        BOOL little = (byteOrder == kCGBitmapByteOrder32Little);
        BOOL first = (alpha == kCGImageAlphaPremultipliedFirst || alpha == kCGImageAlphaFirst || alpha == kCGImageAlphaNoneSkipFirst);
        BOOL premult = (alpha == kCGImageAlphaPremultipliedLast || alpha == kCGImageAlphaPremultipliedFirst);
        BOOL hasAlphaOut = !(alpha == kCGImageAlphaNoneSkipLast || alpha == kCGImageAlphaNoneSkipFirst || alpha == kCGImageAlphaNone);
        int chR, chG, chB, chA;
        if (little) { /* 32Little memory: last=R,G,B,A, first=B,G,R,A */
            if (first) { chB = 0; chG = 1; chR = 2; chA = 3; }
            else       { chR = 0; chG = 1; chB = 2; chA = 3; }
        } else { /* 32Big, and ravyn's ByteOrderDefault convention: R,G,B,A */
            chR = 0; chG = 1; chB = 2; chA = 3;
            if (first) { chA = 0; chR = 1; chG = 2; chB = 3; }
        }
        int bppOut = hasAlphaOut ? 4 : 3;
        out->rows = malloc(w * h * bppOut); out->stride = w * bppOut; out->ctype = hasAlphaOut ? 6 : 2;
        for (size_t i = 0; i < w * h; i++) {
            const unsigned char *sp = src + (i / w) * srcStride + (i % w) * 4;
            unsigned char a = sp[chA];
            unsigned char r = sp[chR], g = sp[chG], b = sp[chB];
            if (premult) { r = unpremult(r, a); g = unpremult(g, a); b = unpremult(b, a); }
            unsigned char *dp = out->rows + i * bppOut;
            dp[0] = r; dp[1] = g; dp[2] = b;
            if (hasAlphaOut) dp[3] = a;
        }
        ok = YES;
    }
    CFRelease(raw);
    if (!ok) { pixdata_free(out); return draw_rgba(img, out); }
    out->w = w; out->h = h;
    return YES;
}

/* ---------- PNG writing ---------- */
static void put32be(unsigned char *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void buf_append(CFMutableDataRef md, const void *bytes, CFIndex len) { if (len) CFDataAppendBytes(md, bytes, len); }
static void append_chunk(CFMutableDataRef md, const char tag[4], const unsigned char *data, uint32_t len)
{
    unsigned char tmp[4];
    put32be(tmp, len); buf_append(md, tmp, 4);
    buf_append(md, tag, 4);
    if (len) buf_append(md, data, len);
    uint32_t crc = (uint32_t)crc32(crc32(0, (const unsigned char *)tag, 4), data ? data : (const unsigned char *)"", len);
    put32be(tmp, crc); buf_append(md, tmp, 4);
}

/* Extra EXIF fields carried from CGImageMetadata / {Exif} properties. */
typedef struct {
    BOOL hasDTO; char dto[32];
    BOOL hasExp; uint32_t expN, expD;
    BOOL hasFNum; uint32_t fnumN, fnumD;
    BOOL hasISO; uint32_t iso;
    BOOL hasFocal; uint32_t focalN, focalD;
    BOOL hasExifVer; unsigned char exifVer[4];
    BOOL hasJFIF; int jfifX, jfifY, jfifUnit;
    BOOL hasMake; char make[64];
    BOOL hasModel; char model[64];
    BOOL hasGps; char latRef[4]; double lat;
    BOOL hasColorSpace; int colorSpace;
} f84exifextra;

static BOOL f84_extra_empty(const f84exifextra *e)
{
    return !e || !(e->hasDTO || e->hasExp || e->hasFNum || e->hasISO || e->hasFocal ||
                   e->hasExifVer || e->hasJFIF || e->hasMake || e->hasModel || e->hasGps);
}

typedef struct {
    uint16_t tag, type;
    uint32_t count;
    unsigned char field[4];
    unsigned char ext[40];
    uint32_t extLen;
} exifent;

static void exif_add_short(exifent *list, int *n, uint16_t tag, uint32_t val)
{
    exifent *e = &list[(*n)++];
    memset(e, 0, sizeof *e);
    e->tag = tag; e->type = 3; e->count = 1;
    e->field[1] = (unsigned char)val; e->field[2] = (unsigned char)(val >> 8);
}
static void exif_add_long(exifent *list, int *n, uint16_t tag, uint32_t val)
{
    exifent *e = &list[(*n)++];
    memset(e, 0, sizeof *e);
    e->tag = tag; e->type = 4; e->count = 1;
    put32be(e->field, val);
}
static void exif_add_rational(exifent *list, int *n, uint16_t tag, uint32_t num, uint32_t den)
{
    exifent *e = &list[(*n)++];
    memset(e, 0, sizeof *e);
    e->tag = tag; e->type = 5; e->count = 1;
    put32be(e->ext, num); put32be(e->ext + 4, den);
    e->extLen = 8;
}
static void exif_add_rational3(exifent *list, int *n, uint16_t tag, const uint32_t v[3])
{
    exifent *e = &list[(*n)++];
    memset(e, 0, sizeof *e);
    e->tag = tag; e->type = 5; e->count = 3;
    for (int i = 0; i < 3; i++) { put32be(e->ext + i * 8, v[i]); put32be(e->ext + i * 8 + 4, 1); }
    e->extLen = 24;
}
static void exif_add_ascii(exifent *list, int *n, uint16_t tag, const char *str)
{
    exifent *e = &list[(*n)++];
    memset(e, 0, sizeof *e);
    e->tag = tag; e->type = 2;
    size_t l = strlen(str) + 1;
    e->count = (uint32_t)l;
    if (l <= 4) { memcpy(e->field, str, l); e->extLen = 0; }
    else { memcpy(e->ext, str, l); e->extLen = (uint32_t)l; }
}
static void exif_add_undef4(exifent *list, int *n, uint16_t tag, const unsigned char *v4)
{
    exifent *e = &list[(*n)++];
    memset(e, 0, sizeof *e);
    e->tag = tag; e->type = 7; e->count = 4;
    memcpy(e->field, v4, 4);
}

static uint32_t exif_ext_size(exifent *list, int n)
{
    uint32_t total = 0;
    for (int i = 0; i < n; i++) total += list[i].extLen;
    return total;
}

static void exif_write_ifd(CFMutableDataRef out, exifent *list, int n, uint32_t extBase, uint32_t nextOff)
{
    unsigned char cntb[2] = {(unsigned char)(n >> 8), (unsigned char)n};
    buf_append(out, cntb, 2);
    uint32_t cur = extBase;
    for (int i = 0; i < n; i++) {
        exifent *e = &list[i];
        unsigned char ent[12];
        ent[0] = (unsigned char)(e->tag >> 8); ent[1] = (unsigned char)e->tag;
        ent[2] = (unsigned char)(e->type >> 8); ent[3] = (unsigned char)e->type;
        put32be(ent + 4, e->count);
        if (e->extLen) put32be(ent + 8, cur);
        else memcpy(ent + 8, e->field, 4);
        buf_append(out, ent, 12);
        cur += e->extLen;
    }
    unsigned char next[4];
    put32be(next, nextOff);
    buf_append(out, next, 4);
}
static void exif_write_ext(CFMutableDataRef out, exifent *list, int n)
{
    for (int i = 0; i < n; i++)
        if (list[i].extLen) buf_append(out, list[i].ext, list[i].extLen);
}

/* Build the eXIf TIFF payload. Layout matches the host encoder:
   header, IFD0, ext data, EXIF IFD, ext data, optional IFD1+thumbnail.
   With no extra fields and no thumbnail this is byte-identical to the
   previous builder (IFD0, DPI rationals, EXIF IFD). */
static void build_exif2(CFMutableDataRef out, uint32_t w, uint32_t h,
                        uint32_t dpiX, uint32_t dpiY, BOOL colorSpaceTag, int orientation,
                        const f84exifextra *extra, const unsigned char *thumb, uint32_t thumbLen, BOOL suppressPixelDims)
{
    BOOL hasDPI = dpiX > 0;
    BOOL hasOrient = orientation > 1;
    exifent ifd0[12]; int n0 = 0;
    if (hasOrient) exif_add_short(ifd0, &n0, 0x0112, (uint32_t)orientation);
    if (hasDPI) {
        exif_add_rational(ifd0, &n0, 0x011A, dpiX, 1);
        exif_add_rational(ifd0, &n0, 0x011B, dpiY, 1);
        exif_add_short(ifd0, &n0, 0x0128, 2);
    }
    if (extra && extra->hasMake) exif_add_ascii(ifd0, &n0, 0x010F, extra->make);
    if (extra && extra->hasModel) exif_add_ascii(ifd0, &n0, 0x0110, extra->model);
    /* placeholder for the EXIF pointer, filled once layout is known */
    int exifPtrIdx = n0;
    exif_add_long(ifd0, &n0, 0x8769, 0);
    int gpsPtrIdx = -1;
    if (extra && extra->hasGps) {
        gpsPtrIdx = n0;
        exif_add_long(ifd0, &n0, 0x8825, 0);
    }

    exifent exif[12]; int n1 = 0;
    if (extra) {
        if (extra->hasExp) exif_add_rational(exif, &n1, 0x829A, extra->expN, extra->expD);
        if (extra->hasFNum) exif_add_rational(exif, &n1, 0x829D, extra->fnumN, extra->fnumD);
        if (extra->hasISO) exif_add_short(exif, &n1, 0x8827, extra->iso);
        if (extra->hasExifVer) exif_add_undef4(exif, &n1, 0x9000, extra->exifVer);
        if (extra->hasDTO) exif_add_ascii(exif, &n1, 0x9003, extra->dto);
        if (extra->hasFocal) exif_add_rational(exif, &n1, 0x920A, extra->focalN, extra->focalD);
    }
    if (colorSpaceTag) exif_add_short(exif, &n1, 0xA001, 1);
    else if (extra && extra->hasColorSpace) exif_add_short(exif, &n1, 0xA001, (uint32_t)extra->colorSpace);
    if (!suppressPixelDims) {
        exif_add_long(exif, &n1, 0xA002, w);
        exif_add_long(exif, &n1, 0xA003, h);
    }

    uint32_t ext0Off = 8 + 2 + 12 * (uint32_t)n0 + 4;
    uint32_t exifOff = ext0Off + exif_ext_size(ifd0, n0);
    uint32_t ext1Off = exifOff + 2 + 12 * (uint32_t)n1 + 4;
    uint32_t ifd1Off = ext1Off + exif_ext_size(exif, n1);
    BOOL hasThumb = thumb && thumbLen > 0;
    uint32_t thumbOff = ifd1Off + 2 + 12 * 3 + 4;
    put32be(ifd0[exifPtrIdx].field, exifOff);
    /* GPS IFD goes after the optional thumbnail IFD; the pointer in IFD0
       is the only path to it. */
    exifent gps[4]; int ng = 0;
    uint32_t gpsOff = hasThumb ? thumbOff + thumbLen : ifd1Off;
    uint32_t extgOff = gpsOff + 2 + 12 * (uint32_t)(extra && extra->hasGps ? 2 : 0) + 4;
    if (extra && extra->hasGps) {
        exif_add_ascii(gps, &ng, 0x0001, extra->latRef[0] ? extra->latRef : "N");
        double v = extra->lat < 0 ? -extra->lat : extra->lat;
        uint32_t deg = (uint32_t)v;
        uint32_t min = (uint32_t)((v - deg) * 60.0);
        uint32_t sec = (uint32_t)(((v - deg) * 60.0 - min) * 60.0 + 0.5);
        uint32_t lat3[3] = {deg, min, sec};
        exif_add_rational3(gps, &ng, 0x0002, lat3);
        put32be(ifd0[gpsPtrIdx].field, gpsOff);
    }

    unsigned char hdr[8] = {'M','M',0,42,0,0,0,8};
    buf_append(out, hdr, 8);
    exif_write_ifd(out, ifd0, n0, ext0Off, hasThumb ? ifd1Off : 0);
    exif_write_ext(out, ifd0, n0);
    exif_write_ifd(out, exif, n1, ext1Off, 0);
    exif_write_ext(out, exif, n1);
    if (hasThumb) {
        exifent ifd1[3]; int n2 = 0;
        exif_add_short(ifd1, &n2, 0x0103, 6);
        exif_add_long(ifd1, &n2, 0x0201, thumbOff);
        exif_add_long(ifd1, &n2, 0x0202, thumbLen);
        exif_write_ifd(out, ifd1, n2, thumbOff, 0);
        buf_append(out, thumb, thumbLen);
    }
    if (ng) {
        exif_write_ifd(out, gps, ng, extgOff, 0);
        exif_write_ext(out, gps, ng);
    }
}

static void build_exif(CFMutableDataRef out, uint32_t w, uint32_t h,
                       uint32_t dpiX, uint32_t dpiY, BOOL colorSpaceTag, int orientation)
{
    build_exif2(out, w, h, dpiX, dpiY, colorSpaceTag, orientation, NULL, NULL, 0, NO);
}

static int png_filter_score(const unsigned char *fwd, unsigned n){
    int s = 0;
    for (unsigned i = 0; i < n; i++) s += abs((signed char)fwd[i]);
    return s;
}

static BOOL color_space_is_srgb(CGColorSpaceRef cs)
{
    if (cs == NULL) return NO;
    CFStringRef name = CGColorSpaceCopyName(cs);
    BOOL result = (name != NULL && CFEqual(name, kCGColorSpaceSRGB));
    if (name) CFRelease(name);
    return result;
}

static void append_iccp_chunk(CFMutableDataRef out)
{
    CFMutableDataRef iccp = CFDataCreateMutable(NULL, 0);
    buf_append(iccp, "ICC Profile", 11);
    unsigned char zero = 0;
    buf_append(iccp, &zero, 1);
    buf_append(iccp, kF84ShareICCCompressed, sizeof kF84ShareICCCompressed);
    append_chunk(out, "iCCP", CFDataGetBytePtr(iccp), (uint32_t)CFDataGetLength(iccp));
    CFRelease(iccp);
}

/* iCCP chunk carrying the image's own profile (zlib-compressed here).
   Host (F151 probe): profile name is the colour-space name and the
   payload is zlib level 6 of CGColorSpaceCopyICCData, except
   AdobeRGB1998 where the host PNG profile is 544 B, not 560 B. */
static void append_iccp_profile_chunk(CFMutableDataRef out, CFDataRef profile, CFStringRef csName)
{
    if (!profile || CFDataGetLength(profile) <= 0) return;
    char namebuf[128] = "ICC Profile";
    if (csName != NULL)
        CFStringGetCString(csName, namebuf, sizeof namebuf, kCFStringEncodingUTF8);
    const unsigned char *bytes = CFDataGetBytePtr(profile);
    uLong srcLen = (uLong)CFDataGetLength(profile);
    if (strcmp(namebuf, "kCGColorSpaceAdobeRGB1998") == 0 && srcLen == 560) {
        bytes = kF151AdobePNGProfile;
        srcLen = sizeof kF151AdobePNGProfile;
    }
    uLongf bound = compressBound(srcLen);
    unsigned char *cb = malloc(bound);
    if (!cb) return;
    if (compress(cb, &bound, bytes, srcLen) != Z_OK) {
        free(cb);
        return;
    }
    CFMutableDataRef iccp = CFDataCreateMutable(NULL, 0);
    buf_append(iccp, namebuf, strlen(namebuf));
    unsigned char zero = 0;
    buf_append(iccp, &zero, 1); /* name terminator */
    buf_append(iccp, &zero, 1); /* compression method 0 (zlib) */
    buf_append(iccp, cb, bound);
    append_chunk(out, "iCCP", CFDataGetBytePtr(iccp), (uint32_t)CFDataGetLength(iccp));
    CFRelease(iccp);
    free(cb);
}

/* PNG cICP chunk for the colour spaces the host tags (F151 probe). */
static void append_cicp_chunk(CFMutableDataRef out, CFStringRef csName)
{
    if (csName == NULL) return;
    unsigned char cicp[4];
    if (CFEqual(csName, kCGColorSpaceDisplayP3)) {
        cicp[0] = 12; cicp[1] = 13; cicp[2] = 0; cicp[3] = 1;
    } else if (CFEqual(csName, kCGColorSpaceLinearSRGB)) {
        cicp[0] = 1; cicp[1] = 8; cicp[2] = 0; cicp[3] = 1;
    } else if (CFEqual(csName, kCGColorSpaceITUR_2020)) {
        cicp[0] = 9; cicp[1] = 14; cicp[2] = 0; cicp[3] = 1;
    } else return;
    append_chunk(out, "cICP", cicp, 4);
}

/* Filtered+deflated IDAT payload for one pixdata frame (host rules:
   MSAD filter choice, zlib level 1, window sized to the stream). */
static CFDataRef png_frame_idat(const pixdata *im)
{
    int bpp = (im->ctype == 0 ? 1 : im->ctype == 4 ? 2 : im->ctype == 2 ? 3 : im->ctype == 3 ? 1 : 4) * (im->depth == 16 ? 2 : 1);
    size_t streamLen = (size_t)im->h * (im->stride + 1);
    unsigned char *stream = malloc(streamLen);
    unsigned char *cand = malloc(im->stride);
    unsigned char *prevZero = calloc(im->stride, 1);
    if (!stream || !cand || !prevZero) { free(stream); free(cand); free(prevZero); return NULL; }
    for (uint32_t y = 0; y < im->h; y++) {
        const unsigned char *row = im->rows + y * im->stride;
        const unsigned char *prev = y ? im->rows + (y - 1) * im->stride : prevZero;
        int bestScore = 0x7fffffff, bestFilter = 0;
        unsigned char *dst = stream + y * (im->stride + 1) + 1;
        for (int ft = 0; ft < 5; ft++) {
            for (uint32_t i = 0; i < im->stride; i++) {
                int a = i >= (uint32_t)bpp ? row[i - bpp] : 0;
                int b = prev[i];
                int c = i >= (uint32_t)bpp ? prev[i - bpp] : 0;
                int pr;
                switch (ft) {
                    case 0: pr = 0; break;
                    case 1: pr = a; break;
                    case 2: pr = b; break;
                    case 3: pr = (a + b) / 2; break;
                    default: {
                        int p = a + b - c;
                        int pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
                        pr = (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
                        break;
                    }
                }
                cand[i] = (unsigned char)(row[i] - pr);
            }
            int score = png_filter_score(cand, im->stride);
            if (score < bestScore) { bestScore = score; bestFilter = ft; memcpy(dst, cand, im->stride); }
        }
        stream[y * (im->stride + 1)] = (unsigned char)bestFilter;
    }
    free(cand); free(prevZero);
    /* Host: the deflate window covers the whole stream, while the zlib
       header advertises the smallest window that holds it (probed:
       8x6 RGBA16 stream 390 -> CMF 0x18 but output of window 10). */
    int hdrBits = 8;
    while (hdrBits < 15 && ((size_t)1 << hdrBits) < streamLen) hdrBits++;
    int deflateBits = hdrBits + 1;
    if (deflateBits < 9) deflateBits = 9;
    if (deflateBits > 15) deflateBits = 15;
    z_stream zs; memset(&zs, 0, sizeof zs);
    if (deflateInit2(&zs, 1, Z_DEFLATED, deflateBits, 8, Z_DEFAULT_STRATEGY) != Z_OK) { free(stream); return NULL; }
    CFMutableDataRef idat = CFDataCreateMutable(NULL, 0);
    zs.next_in = stream;
    zs.avail_in = (uInt)streamLen;
    unsigned char chunkbuf[16384];
    int zret;
    do {
        zs.next_out = chunkbuf; zs.avail_out = sizeof chunkbuf;
        zret = deflate(&zs, Z_FINISH);
        buf_append(idat, chunkbuf, sizeof chunkbuf - zs.avail_out);
    } while (zret == Z_OK);
    deflateEnd(&zs);
    free(stream);
    if (CFDataGetLength(idat) >= 2) {
        unsigned char *ib = (unsigned char *)CFDataGetBytePtr(idat);
        unsigned char cmf = (unsigned char)(((hdrBits - 8) << 4) | 8);
        unsigned rem = ((unsigned)cmf << 8) % 31;
        ib[0] = cmf;
        ib[1] = (unsigned char)(rem ? 31 - rem : 0);
    }
    return idat;
}

/* XMP packet for the properties-derived metadata: the same tags the eXIf
   chunk carries, so a reader merging both sees one entry per path. */
static void xmp_add_tag(CGMutableImageMetadataRef md, CFStringRef ns, CFStringRef prefix,
                        const char *name, const char *value)
{
    CFStringRef nm = CFStringCreateWithCString(NULL, name, kCFStringEncodingUTF8);
    CFStringRef vl = CFStringCreateWithCString(NULL, value, kCFStringEncodingUTF8);
    char path[128];
    char pb[32] = "", nb[64] = "";
    CFStringGetCString(prefix, pb, sizeof pb, kCFStringEncodingUTF8);
    CFStringGetCString(nm, nb, sizeof nb, kCFStringEncodingUTF8);
    snprintf(path, sizeof path, "%s:%s", pb, nb);
    CFStringRef pth = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    CGImageMetadataTagRef t = (nm && vl) ? CGImageMetadataTagCreate(ns, prefix, nm, kCGImageMetadataTypeString, vl) : NULL;
    if (t && pth) CGImageMetadataSetTagWithPath(md, NULL, pth, t);
    if (t) CFRelease(t);
    if (pth) CFRelease(pth);
    if (nm) CFRelease(nm);
    if (vl) CFRelease(vl);
}

static void append_xmp_itxt(CFMutableDataRef out, uint32_t w, uint32_t h, const f84exifextra *extra)
{
    if (!extra) return;
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    if (!md) return;
    char vb[64];
    if (extra->hasMake) xmp_add_tag(md, kCGImageMetadataNamespaceTIFF, kCGImageMetadataPrefixTIFF, "Make", extra->make);
    if (extra->hasModel) xmp_add_tag(md, kCGImageMetadataNamespaceTIFF, kCGImageMetadataPrefixTIFF, "Model", extra->model);
    if (extra->hasGps) {
        xmp_add_tag(md, kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, "GPSLatitudeRef", extra->latRef);
        int deg = (int)extra->lat;
        int min = (int)lround((extra->lat - deg) * 60.0);
        snprintf(vb, sizeof vb, "%d,%d%s", deg, min, extra->latRef);
        xmp_add_tag(md, kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, "GPSLatitude", vb);
    }
    if (extra->hasColorSpace) { snprintf(vb, sizeof vb, "%d", extra->colorSpace); xmp_add_tag(md, kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, "ColorSpace", vb); }
    snprintf(vb, sizeof vb, "%u", w); xmp_add_tag(md, kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, "PixelXDimension", vb);
    snprintf(vb, sizeof vb, "%u", h); xmp_add_tag(md, kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, "PixelYDimension", vb);
    CFDataRef xmp = CGImageMetadataCreateXMPData(md, NULL);
    CFRelease(md);
    if (!xmp) return;
    CFMutableDataRef text = CFDataCreateMutable(NULL, 0);
    static const unsigned char hdr[22] = "XML:com.adobe.xmp";
    buf_append(text, hdr, sizeof hdr);
    buf_append(text, CFDataGetBytePtr(xmp), CFDataGetLength(xmp));
    append_chunk(out, "iTXt", CFDataGetBytePtr(text), (uint32_t)CFDataGetLength(text));
    CFRelease(text);
    CFRelease(xmp);
}

static BOOL write_png_ex(CFMutableDataRef out, const pixdata *im, uint32_t dpiXpts, uint32_t dpiYpts, BOOL sRGB, BOOL csTag, int orientation,
                         const f84exifextra *extra, BOOL share, CFDataRef icc, CFStringRef csName)
{
    uint32_t dpiX = dpiXpts ? (uint32_t)lround(dpiXpts * 100.0 / 2.54) : 0;
    uint32_t dpiY = dpiYpts ? (uint32_t)lround(dpiYpts * 100.0 / 2.54) : 0;
    static const unsigned char sig[8] = {137,80,78,71,13,10,26,10};
    buf_append(out, sig, 8);
    unsigned char ihdr[13];
    put32be(ihdr, im->w); put32be(ihdr + 4, im->h);
    ihdr[8] = (unsigned char)im->depth; ihdr[9] = (unsigned char)im->ctype; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    append_chunk(out, "IHDR", ihdr, 13);
    if (im->ctype == 3 && im->paletteCount > 0)
        append_chunk(out, "PLTE", im->palette, (uint32_t)im->paletteCount * 3);
    /* Host (F151): RGB sRGB-named (or device, icc NULL) gets an sRGB
       chunk; every other space with a profile gets iCCP, then cICP
       for DisplayP3/LinearSRGB/ITUR_2020. Gray without profile: none. */
    BOOL wroteICCP = NO;
    if (im->ctype == 2 || im->ctype == 6) {
        if (share) {
            append_iccp_chunk(out);
        } else if (icc && !sRGB) {
            append_iccp_profile_chunk(out, icc, csName);
            wroteICCP = YES;
        } else {
            unsigned char srgb = 0;
            append_chunk(out, "sRGB", &srgb, 1);
        }
    } else if (icc) {
        append_iccp_profile_chunk(out, icc, csName);
        wroteICCP = YES;
    }
    if (wroteICCP) append_cicp_chunk(out, csName);
    {
        CFMutableDataRef exif = CFDataCreateMutable(NULL, 0);
        build_exif2(exif, im->w, im->h, dpiXpts, dpiYpts, sRGB || csTag, orientation, extra, NULL, 0, NO);
        append_chunk(out, "eXIf", CFDataGetBytePtr(exif), (uint32_t)CFDataGetLength(exif));
        CFRelease(exif);
    }
    if (dpiX > 0) {
        unsigned char phys[9];
        put32be(phys, dpiX); put32be(phys + 4, dpiY); phys[8] = 1;
        append_chunk(out, "pHYs", phys, 9);
    }
    append_xmp_itxt(out, im->w, im->h, extra);
    CFDataRef idat = png_frame_idat(im);
    if (!idat) return NO;
    append_chunk(out, "IDAT", CFDataGetBytePtr(idat), (uint32_t)CFDataGetLength(idat));
    CFRelease(idat);
    append_chunk(out, "IEND", NULL, 0);
    return YES;
}

/* ---------- GIF writing ---------- */
typedef struct { unsigned char *rgba; uint32_t w, h; BOOL hasAlpha; BOOL isGray; } gifframe;

/* Host palette model: colors go through the premultiplied roundtrip
   (round(c*a/255) then round(pm*255/a)) before binning. */
static void gifPixel(const unsigned char *px, int *r, int *g, int *b)
{
    int a = px[3], rr = px[0], gg = px[1], bb = px[2];
    if (a == 0) { rr = gg = bb = 0; }
    else if (a < 255) {
        int pr = (rr * a + 127) / 255, pg = (gg * a + 127) / 255, pb = (bb * a + 127) / 255;
        rr = (pr * 255 + a / 2) / a; gg = (pg * 255 + a / 2) / a; bb = (pb * 255 + a / 2) / a;
        if (rr > 255) rr = 255; if (gg > 255) gg = 255; if (bb > 255) bb = 255;
    }
    *r = rr; *g = gg; *b = bb;
}

/* Host palette model (Docs/compat/F153.md): one global palette for all
   frames. Gray sources: exact sorted distinct gray values. RGB sources:
   5-bit-per-channel bins sorted by (g,r,b) with a black and a white seed
   pixel, representative = round-half-up average of the bin including
   seeds. Bins above 256 fall back to coarser bins (host merge unknown).
   A transparent black entry is appended when any frame has alpha or
   there is more than one frame; disposal is 2 for RGB alpha, else 1. */
static BOOL write_gif2(CFMutableDataRef out, gifframe *frames, int nframes, const uint16_t *delaysCs, int loopPlays)
{
    BOOL grayMode = YES, anyAlpha = NO;
    for (int f = 0; f < nframes; f++) {
        if (!frames[f].isGray) grayMode = NO;
        if (frames[f].hasAlpha) anyAlpha = YES;
    }
    BOOL transAppended = anyAlpha || nframes > 1;
    unsigned char pal[257][3];
    int nEntries = 0;
    int idxMap[32768];
    for (int i = 0; i < 32768; i++) idxMap[i] = -1;
    int widths = 5;
    if (grayMode) {
        BOOL present[256] = {0};
        for (int f = 0; f < nframes; f++)
            for (uint32_t i = 0; i < frames[f].w * frames[f].h; i++) {
                const unsigned char *px = frames[f].rgba + i * 4;
                if (px[3] == 0 && transAppended) continue;
                present[px[0]] = YES;
            }
        for (int v = 0; v < 256; v++) if (present[v]) {
            pal[nEntries][0] = pal[nEntries][1] = pal[nEntries][2] = (unsigned char)v;
            nEntries++;
        }
    } else {
        static int32_t *sums = NULL; static int32_t *counts = NULL;
        if (!sums) { sums = calloc(32768 * 3, sizeof(int32_t)); counts = calloc(32768, sizeof(int32_t)); }
        for (widths = 5; widths >= 2; widths--) {
            int nbins = 1 << (3 * widths);
            memset(sums, 0, sizeof(int32_t) * 3 * nbins);
            memset(counts, 0, sizeof(int32_t) * nbins);
            int sh = 8 - widths, maxv = (1 << widths) - 1;
            #define GIFBIN(r_, g_, b_) ((((g_) >> sh) << (2 * widths)) | (((r_) >> sh) << widths) | ((b_) >> sh))
            int bk = GIFBIN(0, 0, 0); counts[bk]++; sums[bk * 3] += 0; sums[bk * 3 + 1] += 0; sums[bk * 3 + 2] += 0;
            bk = GIFBIN(255, 255, 255); counts[bk]++; sums[bk * 3] += 255; sums[bk * 3 + 1] += 255; sums[bk * 3 + 2] += 255;
            int cnt = (counts[0] > 0 ? 1 : 0) + (counts[maxv << (2 * widths) | maxv << widths | maxv] > 0 ? 1 : 0);
            for (int f = 0; f < nframes; f++)
                for (uint32_t i = 0; i < frames[f].w * frames[f].h; i++) {
                    const unsigned char *px = frames[f].rgba + i * 4;
                    if (px[3] == 0 && transAppended) continue;
                    int pr, pg, pb;
                    gifPixel(px, &pr, &pg, &pb);
                    bk = GIFBIN(pr, pg, pb);
                    if (counts[bk] == 0) cnt++;
                    counts[bk]++; sums[bk * 3] += pr; sums[bk * 3 + 1] += pg; sums[bk * 3 + 2] += pb;
                }
            if (cnt + (transAppended ? 1 : 0) <= 256 || widths == 2) {
                int wb = (maxv << (2 * widths)) | (maxv << widths) | maxv;
                for (int b = 0; b < nbins; b++) if (counts[b] > 0) {
                    idxMap[b] = nEntries;
                    if (b == 0) { pal[nEntries][0] = pal[nEntries][1] = pal[nEntries][2] = 0; }
                    else if (b == wb) { pal[nEntries][0] = pal[nEntries][1] = pal[nEntries][2] = 255; }
                    else for (int c = 0; c < 3; c++)
                        pal[nEntries][c] = (unsigned char)((2 * sums[b * 3 + c] + counts[b]) / (2 * counts[b]));
                    nEntries++;
                }
                break;
            }
            #undef GIFBIN
        }
    }
    int transIndex = transAppended ? nEntries : 0;
    if (transAppended) { pal[nEntries][0] = pal[nEntries][1] = pal[nEntries][2] = 0; nEntries++; }
    int gctSize = 2, sizeBits = 0;
    while (gctSize < nEntries) { gctSize <<= 1; sizeBits++; }
    int mincode = sizeBits + 1; if (mincode < 2) mincode = 2;
    unsigned char disposal = anyAlpha ? 2 : 1;

    static const unsigned char hdr[6] = {'G','I','F','8','7','a'};
    buf_append(out, hdr, 6);
    unsigned char lsd[7];
    lsd[0] = frames[0].w & 0xFF; lsd[1] = frames[0].w >> 8;
    lsd[2] = frames[0].h & 0xFF; lsd[3] = frames[0].h >> 8;
    lsd[4] = (unsigned char)(0x80 | (sizeBits << 4) | sizeBits); lsd[5] = 0; lsd[6] = 0;
    buf_append(out, lsd, 7);
    for (int i = 0; i < gctSize; i++) {
        unsigned char rgb[3] = {0, 0, 0};
        if (i < nEntries) { rgb[0] = pal[i][0]; rgb[1] = pal[i][1]; rgb[2] = pal[i][2]; }
        buf_append(out, rgb, 3);
    }
    if (loopPlays >= 0 && loopPlays != 1) {
        unsigned loopword = loopPlays == 0 ? 0 : (unsigned)loopPlays - 1;
        unsigned char ext[19] = {0x21, 0xFF, 11, 'N','E','T','S','C','A','P','E','2','.','0', 3, 1,
                                 (unsigned char)loopword, (unsigned char)(loopword >> 8), 0};
        buf_append(out, ext, sizeof ext);
    }
    int sh = 8 - widths;
    for (int f = 0; f < nframes; f++) {
        uint16_t delay = delaysCs ? delaysCs[f] : 0;
        unsigned char gce[8] = {0x21, 0xF9, 4,
            (unsigned char)((disposal << 2) | (transAppended ? 1 : 0)),
            (unsigned char)delay, (unsigned char)(delay >> 8),
            (unsigned char)(transAppended ? transIndex : 0), 0};
        buf_append(out, gce, 8);
        unsigned char desc[10] = {0x2C, 0,0, 0,0,
            (unsigned char)(frames[f].w & 0xFF), (unsigned char)(frames[f].w >> 8),
            (unsigned char)(frames[f].h & 0xFF), (unsigned char)(frames[f].h >> 8), 0};
        buf_append(out, desc, 10);
        unsigned char mc = (unsigned char)mincode;
        buf_append(out, &mc, 1);
        uint32_t npix = frames[f].w * frames[f].h;
        unsigned char *indices = malloc(npix ? npix : 1);
        for (uint32_t i = 0; i < npix; i++) {
            const unsigned char *px = frames[f].rgba + i * 4;
            int idx;
            if (px[3] < 64 && transAppended) idx = transIndex;
            else if (grayMode) {
                idx = 0;
                for (int e = 0; e < nEntries; e++) if (pal[e][0] == px[0]) { idx = e; break; }
            } else {
                int pr, pg, pb;
                gifPixel(px, &pr, &pg, &pb);
                int bk = (((pg >> sh) << (2 * widths)) | ((pr >> sh) << widths) | (pb >> sh));
                idx = (bk < 32768) ? idxMap[bk] : -1;
                if (idx < 0) idx = transAppended ? transIndex : 0;
            }
            indices[i] = (unsigned char)idx;
        }
        CFMutableDataRef packedData = CFDataCreateMutable(NULL, 0);
        uint32_t bitbuf = 0; int bitcount = 0;
        int codesize = mincode + 1;
        int clearCode = 1 << mincode, eoiCode = clearCode + 1;
        int nextcode = eoiCode + 1;
        static int32_t gifHashKeys[8192]; static int32_t gifHashVals[8192];
        #define GIFEMIT(code_) do { \
            bitbuf |= (uint32_t)(code_) << bitcount; bitcount += codesize; \
            while (bitcount >= 8) { unsigned char byte_ = (unsigned char)bitbuf; buf_append(packedData, &byte_, 1); bitbuf >>= 8; bitcount -= 8; } \
        } while (0)
        #define GIFLOOKUP(prefix_, k_) ({ \
            uint32_t h_ = (((uint32_t)(prefix_) << 8) | (unsigned)(k_)) * 2654435761u >> 19; \
            int found_ = -1; \
            while (gifHashKeys[h_] != 0) { \
                if (gifHashKeys[h_] == (((prefix_) << 8) | (k_)) + 1) { found_ = gifHashVals[h_]; break; } \
                h_ = (h_ + 1) & 8191; \
            } \
            found_; })
        #define GIFINSERT(prefix_, k_, code_) do { \
            uint32_t h_ = (((uint32_t)(prefix_) << 8) | (unsigned)(k_)) * 2654435761u >> 19; \
            while (gifHashKeys[h_] != 0) h_ = (h_ + 1) & 8191; \
            gifHashKeys[h_] = (((prefix_) << 8) | (k_)) + 1; gifHashVals[h_] = (code_); \
        } while (0)
        memset(gifHashKeys, 0, sizeof gifHashKeys);
        GIFEMIT(clearCode);
        if (npix == 0) {
            GIFEMIT(eoiCode);
        } else {
            int w = indices[0];
            for (uint32_t i = 1; i < npix; i++) {
                int k = indices[i];
                int found = GIFLOOKUP(w, k);
                if (found >= 0) { w = found; continue; }
                GIFEMIT(w);
                if (nextcode < 4096) {
                    GIFINSERT(w, k, nextcode); nextcode++;
                    if (nextcode - 1 == (1 << codesize) && codesize < 12) codesize++;
                } else {
                    GIFEMIT(clearCode);
                    memset(gifHashKeys, 0, sizeof gifHashKeys);
                    nextcode = eoiCode + 1; codesize = mincode + 1;
                }
                w = k;
            }
            GIFEMIT(w);
            GIFEMIT(eoiCode);
        }
        if (bitcount > 0) { unsigned char byte_ = (unsigned char)bitbuf; buf_append(packedData, &byte_, 1); }
        #undef GIFEMIT
        #undef GIFLOOKUP
        #undef GIFINSERT
        free(indices);
        const unsigned char *pd = CFDataGetBytePtr(packedData);
        CFIndex plen = CFDataGetLength(packedData);
        CFIndex off = 0;
        while (off < plen) {
            CFIndex n = plen - off > 255 ? 255 : plen - off;
            unsigned char nb = (unsigned char)n;
            buf_append(out, &nb, 1);
            buf_append(out, pd + off, n);
            off += n;
        }
        unsigned char zero = 0;
        buf_append(out, &zero, 1);
        CFRelease(packedData);
    }
    unsigned char trailer = 0x3B;
    buf_append(out, &trailer, 1);
    return YES;
}

/* ---------- JPEG post-processing ---------- */
static BOOL transform_jpeg(CFMutableDataRef out, CFDataRef in, uint32_t imgW, uint32_t imgH, BOOL hasDPI, int orientation, BOOL sRGB,
                           const f84exifextra *extra, const unsigned char *thumb, uint32_t thumbLen, CFDataRef xmpPacket,
                           CFDataRef iptcApp13, CFDataRef icc, BOOL hasProps)
{
    const unsigned char *p = CFDataGetBytePtr(in);
    CFIndex len = CFDataGetLength(in);
    if (len < 2 || p[0] != 0xFF || p[1] != 0xD8) return NO;
    /* SOF dimensions for the EXIF payload */
    uint32_t sofW = imgW, sofH = imgH;
    for (CFIndex i = 2; i + 4 <= len; ) {
        if (p[i] != 0xFF) break;
        unsigned char m = p[i + 1];
        if (m == 0xDA || m == 0xD9) break;
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD8)) { i += 2; continue; }
        uint32_t sl = (p[i + 2] << 8) | p[i + 3];
        if (sl < 2 || i + 2 + sl > len) break;
        if ((m == 0xC0 || m == 0xC1 || m == 0xC2) && sl >= 8) {
            sofH = (p[i + 5] << 8) | p[i + 6];
            sofW = (p[i + 7] << 8) | p[i + 8];
        }
        i += 2 + sl;
    }
    CFMutableDataRef app1 = CFDataCreateMutable(NULL, 0);
    {
        buf_append(app1, "Exif\0\0", 6);
        /* Host: the JPEG EXIF keeps the pixel dimensions but no ColorSpace
           tag, even when the properties name one (PNG and TIFF keep it). */
        BOOL metaExtra = extra != NULL;
        f84exifextra ex2;
        if (metaExtra) { ex2 = *extra; ex2.hasColorSpace = NO; extra = &ex2; }
        build_exif2(app1, sofW, sofH, 0, 0, metaExtra ? NO : sRGB, orientation, extra, thumb, thumbLen, NO);
        CFIndex payloadLen = CFDataGetLength(app1);
        CFMutableDataRef withHdr = CFDataCreateMutable(NULL, 0);
        unsigned char soi[2] = {0xFF, 0xE1};
        buf_append(withHdr, soi, 2);
        unsigned char lenb[2] = {(unsigned char)((payloadLen + 2) >> 8), (unsigned char)(payloadLen + 2)};
        buf_append(withHdr, lenb, 2);
        buf_append(withHdr, CFDataGetBytePtr(app1), payloadLen);
        CFRelease(app1);
        app1 = withHdr;
    }
    if (xmpPacket && CFDataGetLength(xmpPacket) > 0 && CFDataGetLength(xmpPacket) < 65000) {
        static const char xmpHdr[] = "http://ns.adobe.com/xap/1.0/";
        CFIndex pl = (CFIndex)sizeof(xmpHdr) + CFDataGetLength(xmpPacket);
        unsigned char mh[4] = {0xFF, 0xE1, (unsigned char)((pl + 2) >> 8), (unsigned char)(pl + 2)};
        buf_append(app1, mh, 4);
        buf_append(app1, xmpHdr, sizeof(xmpHdr));
        buf_append(app1, CFDataGetBytePtr(xmpPacket), CFDataGetLength(xmpPacket));
    }
    if (iptcApp13 && CFDataGetLength(iptcApp13) > 0 && CFDataGetLength(iptcApp13) < 65530) {
        CFIndex pl = CFDataGetLength(iptcApp13);
        unsigned char mh[4] = {0xFF, 0xED, (unsigned char)((pl + 2) >> 8), (unsigned char)(pl + 2)};
        buf_append(app1, mh, 4);
        buf_append(app1, CFDataGetBytePtr(iptcApp13), pl);
    }
    /* Host (F151): APP2 ICC_PROFILE for every profiled space except
       sRGB-named; sRGB/DeviceRGB JPEGs carry no APP2. */
    CFMutableDataRef app2 = NULL;
    if (!sRGB && icc && CFDataGetLength(icc) > 0) {
        app2 = CFDataCreateMutable(NULL, 0);
        CFIndex total = CFDataGetLength(icc);
        int chunks = (int)((total + 65518) / 65519);
        if (chunks < 1) chunks = 1;
        if (chunks <= 255) {
            const unsigned char *ip = CFDataGetBytePtr(icc);
            for (int k = 0; k < chunks; k++) {
                CFIndex off = (CFIndex)k * 65519;
                CFIndex n = total - off > 65519 ? 65519 : total - off;
                uint32_t sl = (uint32_t)(2 + 14 + n);
                unsigned char mh[4] = {0xFF, 0xE2, (unsigned char)(sl >> 8), (unsigned char)sl};
                buf_append(app2, mh, 4);
                buf_append(app2, "ICC_PROFILE\0", 12);
                unsigned char seq[2] = {(unsigned char)(k + 1), (unsigned char)chunks};
                buf_append(app2, seq, 2);
                buf_append(app2, ip + off, n);
            }
        }
    }
    /* Host: APP13 Photoshop IRB is present iff the image properties
       dictionary was non-empty (Docs/compat/F153.md). */
    static const unsigned char kApp13Payload[54] = {
        0x50,0x68,0x6f,0x74,0x6f,0x73,0x68,0x6f,0x70,0x20,0x33,0x2e,0x30,0x00,
        0x38,0x42,0x49,0x4d,0x04,0x04,0x00,0x00,0x00,0x00,0x00,0x00,
        0x38,0x42,0x49,0x4d,0x04,0x25,0x00,0x00,0x00,0x00,0x00,0x10,
        0xd4,0x1d,0x8c,0xd9,0x8f,0x00,0xb2,0x04,0xe9,0x80,0x09,0x98,0xec,0xf8,0x42,0x7e
    };
    /* Host segment order: APP0, APP1, APP13, APP2, APP14, SOF, DHT,
       DQT, DRI, scan. The libjpeg output is reordered into it. */
    CFIndex segOff[64]; uint32_t segLen[64]; unsigned char segMark[64]; int nseg = 0;
    CFIndex scanStart = len;
    for (CFIndex i = 2; i + 4 <= len && nseg < 64; ) {
        if (p[i] != 0xFF) break;
        unsigned char m = p[i + 1];
        if (m == 0xDA) { scanStart = i; break; }
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD8)) { i += 2; continue; }
        uint32_t sl = (p[i + 2] << 8) | p[i + 3];
        if (sl < 2 || i + 2 + sl > len) break;
        segOff[nseg] = i; segLen[nseg] = sl + 2; segMark[nseg] = m; nseg++;
        i += 2 + sl;
    }
    buf_append(out, p, 2); /* SOI */
    for (int pass = 0; pass < 10; pass++) {
        if (pass == 0) { /* APP0 with JFIF density patch */
            for (int k = 0; k < nseg; k++) if (segMark[k] == 0xE0) {
                if (!hasDPI && segLen[k] >= 15 && !memcmp(p + segOff[k] + 4, "JFIF\0", 5)) {
                    CFMutableDataRef tmp = CFDataCreateMutable(NULL, 0);
                    buf_append(tmp, p + segOff[k], segLen[k]);
                    unsigned char *tp = (unsigned char *)CFDataGetMutableBytePtr(tmp);
                    if (extra && extra->hasJFIF) {
                        tp[4 + 5 + 2] = (unsigned char)extra->jfifUnit;
                        tp[4 + 5 + 3] = (unsigned char)(extra->jfifX >> 8); tp[4 + 5 + 4] = (unsigned char)extra->jfifX;
                        tp[4 + 5 + 5] = (unsigned char)(extra->jfifY >> 8); tp[4 + 5 + 6] = (unsigned char)extra->jfifY;
                    } else {
                        tp[4 + 5 + 2] = 0;
                        tp[4 + 5 + 3] = 0; tp[4 + 5 + 4] = 72;
                        tp[4 + 5 + 5] = 0; tp[4 + 5 + 6] = 72;
                    }
                    buf_append(out, CFDataGetBytePtr(tmp), CFDataGetLength(tmp));
                    CFRelease(tmp);
                } else {
                    buf_append(out, p + segOff[k], segLen[k]);
                }
                break;
            }
        } else if (pass == 1) {
            buf_append(out, CFDataGetBytePtr(app1), CFDataGetLength(app1));
        } else if (pass == 2) {
            if (hasProps) {
                unsigned char mh[4] = {0xFF, 0xED, 0, 56};
                buf_append(out, mh, 4);
                buf_append(out, kApp13Payload, sizeof kApp13Payload);
            }
        } else if (pass == 3) {
            if (app2) buf_append(out, CFDataGetBytePtr(app2), CFDataGetLength(app2));
        } else {
            unsigned char want;
            if (pass == 4) want = 0xEE;       /* APP14 Adobe */
            else if (pass == 5) want = 0xC0;  /* SOF */
            else if (pass == 6) want = 0xC4;  /* DHT */
            else if (pass == 7) want = 0xDB;  /* DQT */
            else if (pass == 8) want = 0xDD;  /* DRI */
            else want = 0xFF;                 /* anything else, in input order */
            for (int k = 0; k < nseg; k++) {
                unsigned char mk = segMark[k];
                BOOL match = (pass < 9) ? (mk == want)
                    : (mk != 0xE0 && mk != 0xEE && mk != 0xC0 && mk != 0xC4 && mk != 0xDB && mk != 0xDD);
                if (match) buf_append(out, p + segOff[k], segLen[k]);
            }
        }
    }
    if (scanStart < len) buf_append(out, p + scanStart, len - scanStart);
    else if (nseg == 0 && len > 2) buf_append(out, p + 2, len - 2);
    CFRelease(app1);
    if (app2) CFRelease(app2);
    return YES;
}

/* ---------- destination wrapper ---------- */
enum { F29SINK_DATA = 0, F29SINK_CONSUMER = 1, F29SINK_URL = 2 };
enum { F29MODE_PNG = 0, F29MODE_JPEG = 1, F29MODE_GIF = 2, F29MODE_TIFF = 3, F29MODE_WEBP = 4, F29MODE_EXR = 5 };

@interface _F84PixFrame : NSObject {
    @public
    pixdata pd;
    CFDictionaryRef props;
    f84exifextra extra;
    BOOL hasExtra;
    BOOL share;
    BOOL srgb;
    BOOL csTag;
    CFDataRef icc;
    CFStringRef csName;
    double dpiXpts, dpiYpts;
    int orientation;
}
@end

@implementation _F84PixFrame
- (void)dealloc
{
    pixdata_free(&pd);
    if (props) CFRelease(props);
    if (icc) CFRelease(icc);
    if (csName) CFRelease(csName);
    [super dealloc];
}
@end

@interface _F29ImageDestination : NSObject {
    @public
    int _mode;
    int _sinkKind;
    CFTypeRef _sink; /* data / consumer / url (retained) */
    NSString *_urlPath;
    FILE *_file;
    CFMutableDataRef _accum;   /* PNG encoded bytes */
    CFMutableDataRef _temp;    /* JPEG temp buffer */
    O2ImageDestinationRef _jpegDest;
    NSMutableArray *_gifFramesData; /* CFData RGBA per frame */
    NSMutableArray *_gifFramesDims; /* NSNumber pair packed */
    NSMutableArray *_gifFramesAlpha; /* NSNumber BOOL: frame source had alpha */
    NSMutableArray *_gifFramesGray; /* NSNumber BOOL: frame source is gray */
    NSMutableArray *_gifDelays;     /* NSNumber cs per GIF frame */
    NSMutableArray *_pngFrames;     /* _F84PixFrame per PNG frame */
    CFStringRef _uti;
    size_t _declaredCount;
    uint32_t _firstW, _firstH;
    CFDictionaryRef _setProps;
    BOOL _finalized;
    BOOL _jpegHasDPI;
    BOOL _jpegHasProps;
    BOOL _jpegSRGB;
    int _jpegOrientation;
    int _added;
    BOOL _embedThumb;
    CFDataRef _thumbData;
    f84exifextra _jpegExtra;
    BOOL _jpegHasExtra;
    CFDataRef _jpegXMP;
    CFDataRef _jpegIPTC;
    CFDataRef _jpegICC;
    O2ImageDestinationRef _tiffDest;
    CFDictionaryRef _tiffProps;
    CGImageRef _tiffWebpImage;
    float _tiffWebpQuality;
    CFDataRef _tiffWebpICC;
    CFMutableArrayRef _webpImages;
    NSMutableArray *_webpDelays;
    float _webpQuality;
    BOOL _webpLossless;
    CFDataRef _webpICC;
    CFDataRef _webpXMP;
    CGImageRef _exrImage;
}
- (BOOL)sinkPut:(CFMutableDataRef)data;
@end

@implementation _F29ImageDestination

- (CFTypeID)_cfTypeID
{
    return CGImageDestinationGetTypeID();
}

- (void)dealloc
{
    if (_file) fclose(_file);
    if (_sink) CFRelease(_sink);
    if (_accum) CFRelease(_accum);
    if (_temp) CFRelease(_temp);
    [_jpegDest release];
    [_gifFramesData release];
    [_gifFramesDims release];
    [_gifFramesAlpha release];
    [_gifFramesGray release];
    [_gifDelays release];
    [_pngFrames release];
    if (_uti) CFRelease(_uti);
    if (_thumbData) CFRelease(_thumbData);
    if (_jpegXMP) CFRelease(_jpegXMP);
    if (_jpegIPTC) CFRelease(_jpegIPTC);
    if (_jpegICC) CFRelease(_jpegICC);
    if (_tiffProps) CFRelease(_tiffProps);
    if (_tiffWebpImage) CGImageRelease(_tiffWebpImage);
    if (_tiffWebpICC) CFRelease(_tiffWebpICC);
    if (_webpImages) CFRelease(_webpImages);
    [_webpDelays release];
    if (_webpICC) CFRelease(_webpICC);
    if (_webpXMP) CFRelease(_webpXMP);
    if (_exrImage) CGImageRelease(_exrImage);
    [_tiffDest release];
    [_urlPath release];
    if (_setProps) CFRelease(_setProps);
    [super dealloc];
}

- (BOOL)sinkPut:(CFMutableDataRef)data
{
    const unsigned char *bytes = CFDataGetBytePtr(data);
    CFIndex n = CFDataGetLength(data);
    if (_sinkKind == F29SINK_DATA) {
        CFDataAppendBytes((CFMutableDataRef)_sink, bytes, n);
        return YES;
    }
    if (_sinkKind == F29SINK_CONSUMER) {
        return O2DataConsumerPutBytes((O2DataConsumerRef)_sink, bytes, n) == (size_t)n;
    }
    if (!_file) return NO;
    return fwrite(bytes, 1, n, _file) == (size_t)n;
}

@end

static _F29ImageDestination *new_dest(int mode, int sinkKind, CFTypeRef sink, CFURLRef url, CFStringRef uti, size_t count, CFDictionaryRef options)
{
    _F29ImageDestination *self = [[_F29ImageDestination alloc] init];
    self->_mode = mode;
    self->_jpegOrientation = 1;
    self->_uti = uti ? (CFStringRef)CFRetain(uti) : NULL;
    self->_declaredCount = count;
    self->_sinkKind = sinkKind;
    self->_sink = sink ? (CFTypeRef)CFRetain(sink) : NULL;
    if (url) {
        /* CFURLCopyPath: see CGImageSource.m (guest canonical fast path faults). */
        CFStringRef pstr = CFURLCopyPath(url);
        if (!pstr) pstr = CFURLCopyFileSystemPath(url, kCFURLPOSIXPathStyle);
        if (pstr) {
            char pathbuf[4096];
            if (CFStringGetCString(pstr, pathbuf, sizeof pathbuf, kCFStringEncodingUTF8)) {
                char *r = pathbuf, *w = pathbuf;
                while (*r) {
                    if (r[0] == '%' && r[1] && r[2]) {
                        int h1 = (r[1] >= '0' && r[1] <= '9') ? r[1] - '0' : (r[1] >= 'a' && r[1] <= 'f') ? r[1] - 'a' + 10 : (r[1] >= 'A' && r[1] <= 'F') ? r[1] - 'A' + 10 : -1;
                        int h2 = (r[2] >= '0' && r[2] <= '9') ? r[2] - '0' : (r[2] >= 'a' && r[2] <= 'f') ? r[2] - 'a' + 10 : (r[2] >= 'A' && r[2] <= 'F') ? r[2] - 'A' + 10 : -1;
                        if (h1 >= 0 && h2 >= 0) { *w++ = (char)(h1 * 16 + h2); r += 3; continue; }
                    }
                    *w++ = *r++;
                }
                *w = 0;
                self->_urlPath = [[NSString alloc] initWithUTF8String:pathbuf];
            }
            CFRelease(pstr);
        }
    }
    if (sinkKind == F29SINK_URL) {
        if (!self->_urlPath || !(self->_file = fopen([self->_urlPath fileSystemRepresentation], "wb"))) {
            [self release];
            return nil;
        }
    }
    if (mode == F29MODE_PNG) {
        self->_accum = CFDataCreateMutable(NULL, 0);
        self->_pngFrames = [[NSMutableArray alloc] init];
    } else if (mode == F29MODE_JPEG) {
        self->_temp = CFDataCreateMutable(NULL, 0);
        self->_jpegDest = O2ImageDestinationCreateWithData(self->_temp, uti, count, options);
    } else if (mode == F29MODE_TIFF) {
        self->_temp = CFDataCreateMutable(NULL, 0);
        self->_tiffDest = O2ImageDestinationCreateWithData(self->_temp, CFSTR("public.tiff"), count, options);
        self->_tiffWebpQuality = 0.85f;
    } else if (mode == F29MODE_WEBP) {
        self->_webpImages = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        self->_webpDelays = [[NSMutableArray alloc] init];
        self->_webpQuality = 0.80f;
    } else if (mode == F29MODE_EXR) {
        /* single HDR image */
    } else {
        self->_gifFramesData = [[NSMutableArray alloc] init];
        self->_gifFramesDims = [[NSMutableArray alloc] init];
        self->_gifFramesAlpha = [[NSMutableArray alloc] init];
        self->_gifFramesGray = [[NSMutableArray alloc] init];
        self->_gifDelays = [[NSMutableArray alloc] init];
    }
    return self;
}

static BOOL dest_is_wrapper(CGImageDestinationRef dst)
{
    return dst && [(id)dst isKindOfClass:[_F29ImageDestination class]];
}

static void dpi_from_props(CFDictionaryRef props, _F29ImageDestination *w, uint32_t *dpiX, uint32_t *dpiY)
{
    *dpiX = *dpiY = 0;
    CFDictionaryRef dicts[2] = {props, w ? w->_setProps : NULL};
    for (int i = 0; i < 2; i++) {
        if (!dicts[i]) continue;
        CFNumberRef nx = (CFNumberRef)CFDictionaryGetValue(dicts[i], CFSTR("DPIWidth"));
        CFNumberRef ny = (CFNumberRef)CFDictionaryGetValue(dicts[i], CFSTR("DPIHeight"));
        if (nx) { double d = 0; CFNumberGetValue(nx, kCFNumberDoubleType, &d); *dpiX = (uint32_t)lround(d * 100.0 / 2.54); }
        if (ny) { double d = 0; CFNumberGetValue(ny, kCFNumberDoubleType, &d); *dpiY = (uint32_t)lround(d * 100.0 / 2.54); }
        if (*dpiX || *dpiY) break;
    }
}

static void dpi_points_from_props(CFDictionaryRef props, _F29ImageDestination *w, double *dpiX, double *dpiY)
{
    *dpiX = *dpiY = 0;
    (void)w;
    if (!props) return;
    CFNumberRef nx = (CFNumberRef)CFDictionaryGetValue(props, CFSTR("DPIWidth"));
    CFNumberRef ny = (CFNumberRef)CFDictionaryGetValue(props, CFSTR("DPIHeight"));
    if (nx) CFNumberGetValue(nx, kCFNumberDoubleType, dpiX);
    if (ny) CFNumberGetValue(ny, kCFNumberDoubleType, dpiY);
}

static int orientation_from_props(CFDictionaryRef props, _F29ImageDestination *w)
{
    (void)w;
    if (!props) return 1;
    CFNumberRef n = (CFNumberRef)CFDictionaryGetValue(props, CFSTR("Orientation"));
    if (!n) {
        CFDictionaryRef td = (CFDictionaryRef)CFDictionaryGetValue(props, CFSTR("{TIFF}"));
        if (td) n = (CFNumberRef)CFDictionaryGetValue(td, CFSTR("Orientation"));
    }
    if (n) { int o = 1; CFNumberGetValue(n, kCFNumberIntType, &o); if (o > 0) return o; }
    return 1;
}

/* Scale to exactly tw x th (8-bit formats keep their bitmap info). */
static CGImageRef f84_scale_to(CGImageRef img, size_t tw, size_t th)
{
    size_t bpc = CGImageGetBitsPerComponent(img), bpp = CGImageGetBitsPerPixel(img);
    size_t sw = CGImageGetWidth(img), sh = CGImageGetHeight(img);
    if (!tw || !th || !bpp) return NULL;
    if (bpc == 8 && (bpp % 8) == 0 && tw <= sw && th <= sh) {
        size_t bytesPerPx = bpp / 8;
        CGColorSpaceRef cs = CGImageGetColorSpace(img);
        CGBitmapInfo bi = CGImageGetBitmapInfo(img);
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        if (rgb) {
            unsigned char *srcbuf = calloc(sw * sh * 4, 1);
            CGContextRef sctx = srcbuf ? CGBitmapContextCreate(srcbuf, sw, sh, 8, sw * 4, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big) : NULL;
            if (sctx) {
                CGContextSetBlendMode(sctx, kCGBlendModeCopy);
                CGContextDrawImage(sctx, CGRectMake(0, 0, sw, sh), img);
                CGContextRelease(sctx);
                unsigned char *boxed = calloc(tw * th * 4, 1);
                if (boxed) {
                    for (size_t dy = 0; dy < th; dy++) {
                        size_t y0 = dy * sh / th, y1 = (dy + 1) * sh / th;
                        if (y1 <= y0) y1 = y0 + 1;
                        if (y1 > sh) y1 = sh;
                        for (size_t dx = 0; dx < tw; dx++) {
                            size_t x0 = dx * sw / tw, x1 = (dx + 1) * sw / tw;
                            if (x1 <= x0) x1 = x0 + 1;
                            if (x1 > sw) x1 = sw;
                            unsigned sum[4] = {0, 0, 0, 0};
                            size_t cnt = 0;
                            for (size_t yy = y0; yy < y1; yy++)
                                for (size_t xx = x0; xx < x1; xx++) {
                                    const unsigned char *px = srcbuf + (yy * sw + xx) * 4;
                                    for (int c = 0; c < 4; c++) sum[c] += px[c];
                                    cnt++;
                                }
                            unsigned char *op = boxed + (dy * tw + dx) * 4;
                            for (int c = 0; c < 4; c++) op[c] = (unsigned char)((sum[c] + cnt / 2) / cnt);
                        }
                    }
                    free(srcbuf);
                    /* Provider does not copy its bytes: boxed must outlive boxedImg. */
                    CGDataProviderRef ndp = CGDataProviderCreateWithData(NULL, boxed, tw * th * 4, NULL);
                    CGImageRef boxedImg = ndp ? CGImageCreate(tw, th, 8, 32, tw * 4, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, ndp, NULL, false, kCGRenderingIntentDefault) : NULL;
                    if (ndp) CGDataProviderRelease(ndp);
                    if (boxedImg) {
                        unsigned char *dstbuf = calloc(tw * th * bytesPerPx, 1);
                        CGContextRef dctx = dstbuf ? CGBitmapContextCreate(dstbuf, tw, th, bpc, tw * bytesPerPx, cs, bi) : NULL;
                        CGImageRef out = NULL;
                        if (dctx) {
                            CGContextSetBlendMode(dctx, kCGBlendModeCopy);
                            CGContextDrawImage(dctx, CGRectMake(0, 0, tw, th), boxedImg);
                            out = CGBitmapContextCreateImage(dctx);
                            CGContextRelease(dctx);
                        }
                        free(dstbuf);
                        CGImageRelease(boxedImg);
                        free(boxed);
                        if (out) { CGColorSpaceRelease(rgb); return out; }
                    } else free(boxed);
                } else free(srcbuf);
            } else free(srcbuf);
            CGColorSpaceRelease(rgb);
        }
    }
    CGColorSpaceRef cs = CGImageGetColorSpace(img);
    unsigned char *buf = NULL;
    CGContextRef ctx = NULL;
    CGBitmapInfo bi = CGImageGetBitmapInfo(img);
    if (bpc == 8 && (bpp % 8) == 0) {
        size_t bytesPerPx = bpp / 8;
        buf = calloc(tw * th * bytesPerPx, 1);
        if (!buf) return NULL;
        ctx = CGBitmapContextCreate(buf, tw, th, bpc, tw * bytesPerPx, cs, bi);
    } else {
        buf = calloc(tw * th * 4, 1);
        if (!buf) return NULL;
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        ctx = CGBitmapContextCreate(buf, tw, th, 8, tw * 4, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
        CGColorSpaceRelease(rgb);
    }
    if (!ctx) { free(buf); return NULL; }
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextDrawImage(ctx, CGRectMake(0, 0, tw, th), img);
    CGImageRef out = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    free(buf);
    return out;
}

/* kCGImageDestinationImageMaxPixelSize: fit inside the box, floor dims.
   Host probe: smaller images are upscaled to the box as well. */
static CGImageRef f84_scaled_maxpx(CGImageRef img, int maxpx)
{
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    if (maxpx <= 0 || !w || !h) return NULL;
    double scale = (double)maxpx / (double)(w > h ? w : h);
    size_t tw = (size_t)(w * scale + 1e-9), th = (size_t)(h * scale + 1e-9);
    if (!tw) tw = 1;
    if (!th) th = 1;
    return f84_scale_to(img, tw, th);
}

/* Flatten onto a solid background colour (JPEG destination option). */
static CGImageRef f84_flatten(CGImageRef img, CGColorRef bg)
{
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    if (!w || !h) return NULL;
    unsigned char *buf = calloc(w * h * 4, 1);
    if (!buf) return NULL;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, w * 4, cs, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!ctx) { free(buf); return NULL; }
    CGContextSetFillColorWithColor(ctx, bg);
    CGContextFillRect(ctx, CGRectMake(0, 0, w, h));
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), img);
    CGImageRef out = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    free(buf);
    return out;
}

/* Render an image with its EXIF orientation baked in (destinations whose
   format cannot store orientation, e.g. GIF, write the rotated pixels). */
static CGImageRef f84_oriented_image(CGImageRef img, int orient)
{
    if (!img || orient <= 1 || orient > 8) return NULL;
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    BOOL swap = (orient >= 5);
    size_t ow = swap ? h : w, oh = swap ? w : h;
    if (!ow || !oh) return NULL;
    unsigned char *buf = calloc(ow * oh * 4, 1);
    if (!buf) return NULL;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, ow, oh, 8, ow * 4, cs, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!ctx) { free(buf); return NULL; }
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    switch (orient) {
        case 2: CGContextTranslateCTM(ctx, w, 0); CGContextScaleCTM(ctx, -1, 1); break;
        case 3: CGContextTranslateCTM(ctx, w, h); CGContextRotateCTM(ctx, M_PI); break;
        case 4: CGContextTranslateCTM(ctx, 0, h); CGContextScaleCTM(ctx, 1, -1); break;
        case 5: CGContextRotateCTM(ctx, -M_PI / 2); CGContextTranslateCTM(ctx, -h, 0); break;
        case 6: CGContextTranslateCTM(ctx, 0, w); CGContextRotateCTM(ctx, -M_PI / 2); break;
        case 7: CGContextTranslateCTM(ctx, h, w); CGContextRotateCTM(ctx, -M_PI / 2); CGContextScaleCTM(ctx, -1, 1); break;
        case 8: CGContextTranslateCTM(ctx, h, 0); CGContextRotateCTM(ctx, M_PI / 2); break;
    }
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), img);
    CGImageRef out = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    free(buf);
    return out;
}

static void f84_extra_from_props(CFDictionaryRef props, f84exifextra *extra)
{
    memset(extra, 0, sizeof *extra);
    if (!props) return;
    CFDictionaryRef tiffd = (CFDictionaryRef)CFDictionaryGetValue(props, CFSTR("{TIFF}"));
    if (tiffd && CFGetTypeID(tiffd) == CFDictionaryGetTypeID()) {
        CFStringRef mk = (CFStringRef)CFDictionaryGetValue(tiffd, CFSTR("Make"));
        CFStringRef md = (CFStringRef)CFDictionaryGetValue(tiffd, CFSTR("Model"));
        if (mk && CFGetTypeID(mk) == CFStringGetTypeID()) {
            CFStringGetCString(mk, extra->make, sizeof extra->make, kCFStringEncodingUTF8);
            extra->hasMake = YES;
        }
        if (md && CFGetTypeID(md) == CFStringGetTypeID()) {
            CFStringGetCString(md, extra->model, sizeof extra->model, kCFStringEncodingUTF8);
            extra->hasModel = YES;
        }
    }
    CFDictionaryRef gpsd = (CFDictionaryRef)CFDictionaryGetValue(props, CFSTR("{GPS}"));
    if (gpsd && CFGetTypeID(gpsd) == CFDictionaryGetTypeID()) {
        CFStringRef ref = (CFStringRef)CFDictionaryGetValue(gpsd, CFSTR("LatitudeRef"));
        CFNumberRef lat = (CFNumberRef)CFDictionaryGetValue(gpsd, CFSTR("Latitude"));
        if (lat && CFGetTypeID(lat) == CFNumberGetTypeID()) {
            double v = 0;
            CFNumberGetValue(lat, kCFNumberDoubleType, &v);
            extra->lat = v;
            extra->hasGps = YES;
            if (ref && CFGetTypeID(ref) == CFStringGetTypeID())
                CFStringGetCString(ref, extra->latRef, sizeof extra->latRef, kCFStringEncodingUTF8);
        }
    }
    CFDictionaryRef exifd = (CFDictionaryRef)CFDictionaryGetValue(props, CFSTR("{Exif}"));
    if (!exifd) return;
    CFNumberRef csn = (CFNumberRef)CFDictionaryGetValue(exifd, CFSTR("ColorSpace"));
    if (csn && CFGetTypeID(csn) == CFNumberGetTypeID()) {
        CFNumberGetValue(csn, kCFNumberIntType, &extra->colorSpace);
        extra->hasColorSpace = YES;
    }
    CFStringRef dto = (CFStringRef)CFDictionaryGetValue(exifd, CFSTR("DateTimeOriginal"));
    if (dto) {
        CFStringGetCString(dto, extra->dto, sizeof extra->dto, kCFStringEncodingUTF8);
        extra->hasDTO = YES;
    }
}

static BOOL f84_parse_rational_str(CFStringRef s, uint32_t *num, uint32_t *den)
{
    if (!s) return NO;
    char b[64] = "";
    CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8);
    unsigned n = 0, d = 1;
    if (sscanf(b, "%u/%u", &n, &d) == 2 && d) { *num = n; *den = d; return YES; }
    return NO;
}

/* Returns orientation override (0 = none). */
static int f84_extra_from_metadata(CGImageMetadataRef metadata, f84exifextra *extra)
{
    memset(extra, 0, sizeof *extra);
    int orient = 0;
    if (!metadata) return 0;
    CFArrayRef tags = CGImageMetadataCopyTags(metadata);
    if (!tags) return 0;
    for (CFIndex i = 0; i < CFArrayGetCount(tags); i++) {
        CGImageMetadataTagRef t = (CGImageMetadataTagRef)CFArrayGetValueAtIndex(tags, i);
        CFStringRef prefix = CGImageMetadataTagCopyPrefix(t);
        CFStringRef name = CGImageMetadataTagCopyName(t);
        CFTypeRef value = CGImageMetadataTagCopyValue(t);
        char pb[64] = "", nb[128] = "";
        if (prefix) CFStringGetCString(prefix, pb, sizeof pb, kCFStringEncodingUTF8);
        if (name) CFStringGetCString(name, nb, sizeof nb, kCFStringEncodingUTF8);
        BOOL isTiff = !strcmp(pb, "tiff"), isExif = !strcmp(pb, "exif");
        if (isTiff && !strcmp(nb, "Orientation") && value && CFGetTypeID(value) == CFStringGetTypeID()) {
            char vb[32] = ""; CFStringGetCString((CFStringRef)value, vb, sizeof vb, kCFStringEncodingUTF8);
            orient = atoi(vb);
        } else if (isExif && !strcmp(nb, "ExposureTime")) {
            if (f84_parse_rational_str((CFStringRef)value, &extra->expN, &extra->expD)) extra->hasExp = YES;
        } else if (isExif && !strcmp(nb, "FNumber")) {
            if (f84_parse_rational_str((CFStringRef)value, &extra->fnumN, &extra->fnumD)) extra->hasFNum = YES;
        } else if (isExif && !strcmp(nb, "FocalLength")) {
            if (f84_parse_rational_str((CFStringRef)value, &extra->focalN, &extra->focalD)) extra->hasFocal = YES;
        } else if (isExif && !strcmp(nb, "ISOSpeedRatings")) {
            if (value && CFGetTypeID(value) == CFArrayGetTypeID() && CFArrayGetCount((CFArrayRef)value) > 0) {
                CGImageMetadataTagRef sub = (CGImageMetadataTagRef)CFArrayGetValueAtIndex((CFArrayRef)value, 0);
                CFTypeRef sv = sub ? CGImageMetadataTagCopyValue(sub) : NULL;
                if (sv && CFGetTypeID(sv) == CFStringGetTypeID()) {
                    char vb[32] = ""; CFStringGetCString((CFStringRef)sv, vb, sizeof vb, kCFStringEncodingUTF8);
                    extra->iso = (uint32_t)atoi(vb); extra->hasISO = YES;
                }
                if (sv) CFRelease(sv);
            }
        } else if (isExif && !strcmp(nb, "ExifVersion")) {
            if (value && CFGetTypeID(value) == CFStringGetTypeID()) {
                char vb[16] = ""; CFStringGetCString((CFStringRef)value, vb, sizeof vb, kCFStringEncodingUTF8);
                size_t l = strlen(vb); if (l > 4) l = 4;
                memcpy(extra->exifVer, vb, l);
                extra->hasExifVer = YES;
            }
        } else if (!strcmp(pb, "photoshop") && !strcmp(nb, "DateCreated")) {
            if (value && CFGetTypeID(value) == CFStringGetTypeID()) {
                char vb[64] = ""; CFStringGetCString((CFStringRef)value, vb, sizeof vb, kCFStringEncodingUTF8);
                for (int k = 0; vb[k] && k < 10; k++) if (vb[k] == '-') vb[k] = ':';
                if (vb[10] == 'T') vb[10] = ' ';
                snprintf(extra->dto, sizeof extra->dto, "%s", vb);
                extra->hasDTO = YES;
            }
        } else if (isExif && !strcmp(nb, "DateTimeOriginal")) {
            if (value && CFGetTypeID(value) == CFStringGetTypeID()) {
                CFStringGetCString((CFStringRef)value, extra->dto, sizeof extra->dto, kCFStringEncodingUTF8);
                extra->hasDTO = YES;
            }
        }
        if (prefix) CFRelease(prefix);
        if (name) CFRelease(name);
        if (value) CFRelease(value);
    }
    CFRelease(tags);
    return orient;
}

/* Properties dictionaries from callers may use pointer-identity key
   callbacks, so a freshly created equal string misses with
   CFDictionaryGetValue; fall back to CFEqual over the keys. */
static CFTypeRef dict_get_equal(CFDictionaryRef d, CFStringRef key)
{
    if (!d || !key) return NULL;
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (v) return v;
    CFIndex n = CFDictionaryGetCount(d);
    if (n <= 0 || n > 4096) return NULL;
    const void **keys = malloc(sizeof(void *) * (size_t)n);
    const void **vals = malloc(sizeof(void *) * (size_t)n);
    if (!keys || !vals) { free(keys); free(vals); return NULL; }
    CFDictionaryGetKeysAndValues(d, keys, vals);
    CFTypeRef found = NULL;
    for (CFIndex i = 0; i < n; i++)
        if (keys[i] && CFGetTypeID(keys[i]) == CFStringGetTypeID() && CFEqual(keys[i], key)) {
            found = vals[i];
            break;
        }
    free(keys);
    free(vals);
    return found;
}

static double f84_subdict_delay(CFDictionaryRef props, const char *dictName)
{
    if (!props) return -1;
    CFStringRef dk = CFStringCreateWithCString(NULL, dictName, kCFStringEncodingUTF8);
    CFDictionaryRef sub = dk ? (CFDictionaryRef)dict_get_equal(props, dk) : NULL;
    if (dk) CFRelease(dk);
    if (!sub || CFGetTypeID(sub) != CFDictionaryGetTypeID()) return -1;
    CFNumberRef n = (CFNumberRef)dict_get_equal(sub, CFSTR("UnclampedDelayTime"));
    if (!n) n = (CFNumberRef)dict_get_equal(sub, CFSTR("DelayTime"));
    double v = -1;
    if (n) CFNumberGetValue(n, kCFNumberDoubleType, &v);
    return v;
}

static void dest_add_image_meta(_F29ImageDestination *w, CGImageRef image, CFDictionaryRef props,
                                const f84exifextra *metaExtra, int metaOrientation)
{
    if (!w || !image) return;
    /* Host probe: an add after finalize leaves the sink untouched (and
       must not touch the already-finalized Onyx2D destination). */
    if (w->_finalized) return;
    w->_added++;
    CGImageRef img = image;
    CGImageRef scaled = NULL, flat = NULL;
    if (props) {
        CFNumberRef mp = (CFNumberRef)CFDictionaryGetValue(props, CFSTR("kCGImageDestinationImageMaxPixelSize"));
        if (mp && CFGetTypeID(mp) == CFNumberGetTypeID()) {
            int v = 0;
            CFNumberGetValue(mp, kCFNumberIntType, &v);
            if (v > 0) { scaled = f84_scaled_maxpx(image, v); if (scaled) img = scaled; }
        }
    }
    if (w->_mode == F29MODE_JPEG && props) {
        CGColorRef bg = (CGColorRef)CFDictionaryGetValue(props, CFSTR("kCGImageDestinationBackgroundColor"));
        if (bg && CFGetTypeID(bg) != CGColorGetTypeID()) bg = NULL; /* host ignores non-CGColor values */
        CGImageAlphaInfo ai = CGImageGetAlphaInfo(img);
        BOOL realAlpha = (ai == kCGImageAlphaLast || ai == kCGImageAlphaPremultipliedLast ||
                          ai == kCGImageAlphaFirst || ai == kCGImageAlphaPremultipliedFirst);
        if (bg && realAlpha) { flat = f84_flatten(img, bg); if (flat) img = flat; }
        if (CFDictionaryGetValue(props, CFSTR("kCGImageDestinationEmbedThumbnail")) == kCFBooleanTrue && !w->_thumbData) {
            /* thumbnail: fit 160x120 (upscaling allowed), host rule */
            size_t tw0 = CGImageGetWidth(img), th0 = CGImageGetHeight(img);
            double sc = 160.0 / (double)tw0;
            double sc2 = 120.0 / (double)th0;
            if (sc2 < sc) sc = sc2;
            size_t tw = (size_t)(tw0 * sc + 1e-6), th = (size_t)(th0 * sc + 1e-6);
            if (!tw) tw = 1;
            if (!th) th = 1;
            CGImageRef thumbImg = f84_scale_to(img, tw, th);
            if (thumbImg) {
                CFMutableDataRef td = CFDataCreateMutable(NULL, 0);
                O2ImageDestinationRef tdest = O2ImageDestinationCreateWithData(td, CFSTR("public.jpeg"), 1, NULL);
                if (tdest) {
                    O2ImageDestinationAddImage(tdest, (O2ImageRef)thumbImg, NULL);
                    if (O2ImageDestinationFinalize(tdest) && CFDataGetLength(td) > 0) w->_thumbData = (CFDataRef)CFRetain(td);
                    CFRelease(tdest);
                }
                CFRelease(td);
                CGImageRelease(thumbImg);
            }
            w->_embedThumb = YES;
        }
    }
    if (w->_mode == F29MODE_PNG) {
        pixdata pd;
        if (!extract_pixels(img, &pd)) { if (scaled) CGImageRelease(scaled); if (flat) CGImageRelease(flat); return; }
        double dpiXpts, dpiYpts;
        dpi_points_from_props(props, w, &dpiXpts, &dpiYpts);
        if (!w->_firstW) { w->_firstW = pd.w; w->_firstH = pd.h; }
        _F84PixFrame *fr = [[_F84PixFrame alloc] init];
        fr->pd = pd;
        fr->props = props ? (CFDictionaryRef)CFRetain(props) : NULL;
        fr->srgb = color_space_is_srgb(CGImageGetColorSpace(img));
        /* Host: a CMYK/Lab source is converted to sRGB for PNG, so the EXIF
           IFD carries ColorSpace=sRGB (A001) even with no iCCP. */
        {
            CGColorSpaceModel m = CGImageGetColorSpace(img) ? CGColorSpaceGetModel(CGImageGetColorSpace(img)) : kCGColorSpaceModelUnknown;
            fr->csTag = (m == kCGColorSpaceModelCMYK || m == kCGColorSpaceModelLab);
        }
        /* Host: CMYK images are converted for PNG and carry an sRGB
           chunk, never the CMYK profile as iCCP. */
        if (CGImageGetColorSpace(img) && CGColorSpaceGetModel(CGImageGetColorSpace(img)) != kCGColorSpaceModelCMYK)
            fr->icc = CGColorSpaceCopyICCData(CGImageGetColorSpace(img));
        if (CGImageGetColorSpace(img)) fr->csName = CGColorSpaceCopyName(CGImageGetColorSpace(img));
        fr->dpiXpts = dpiXpts; fr->dpiYpts = dpiYpts;
        fr->orientation = metaOrientation > 0 ? metaOrientation : orientation_from_props(props, w);
        fr->share = props && CFDictionaryGetValue(props, CFSTR("kCGImageDestinationOptimizeColorForSharing")) == kCFBooleanTrue;
        if (metaExtra) { fr->extra = *metaExtra; fr->hasExtra = YES; }
        else { f84_extra_from_props(props, &fr->extra); fr->hasExtra = !f84_extra_empty(&fr->extra); }
        [w->_pngFrames addObject:fr];
        [fr release];
    } else if (w->_mode == F29MODE_JPEG) {
        if (!w->_firstW) { w->_firstW = (uint32_t)CGImageGetWidth(img); w->_firstH = (uint32_t)CGImageGetHeight(img); }
        w->_jpegSRGB = color_space_is_srgb(CGImageGetColorSpace(img));
        if (w->_jpegICC) { CFRelease(w->_jpegICC); w->_jpegICC = NULL; }
        if (CGImageGetColorSpace(img)) w->_jpegICC = CGColorSpaceCopyICCData(CGImageGetColorSpace(img));
        if (props && CFGetTypeID(props) == CFDictionaryGetTypeID()) {
            CFDictionaryRef iptcD = (CFDictionaryRef)CFDictionaryGetValue(props, CFSTR("{IPTC}"));
            if (iptcD && CFGetTypeID(iptcD) == CFDictionaryGetTypeID()) {
                if (w->_jpegIPTC) { CFRelease(w->_jpegIPTC); w->_jpegIPTC = NULL; }
                w->_jpegIPTC = _iio_serialize_iptc_app13(iptcD);
            }
        }
        w->_jpegHasProps = (props != NULL && CFGetTypeID(props) == CFDictionaryGetTypeID() && CFDictionaryGetCount(props) > 0);
        w->_jpegOrientation = metaOrientation > 0 ? metaOrientation : orientation_from_props(props, w);
        if (metaExtra) { w->_jpegExtra = *metaExtra; w->_jpegHasExtra = YES; }
        else { f84_extra_from_props(props, &w->_jpegExtra); w->_jpegHasExtra = !f84_extra_empty(&w->_jpegExtra); }
        /* Host: the JPEG EXIF carries no ColorSpace tag even when the
           properties dictionary names one (PNG and TIFF do). */
        w->_jpegExtra.hasColorSpace = NO;
        if (w->_jpegDest) {
            double dpiXpts, dpiYpts;
            dpi_points_from_props(props, w, &dpiXpts, &dpiYpts);
            w->_jpegHasDPI = dpiXpts > 0;
            if (dpiXpts > 0) {
                NSMutableDictionary *m = props ? [(NSDictionary *)props mutableCopy] : [[NSMutableDictionary alloc] init];
                NSNumber *nv = [NSNumber numberWithDouble:dpiXpts];
                [m setObject:nv forKey:@"kCGImageDestinationDPI"];
                O2ImageDestinationAddImage(w->_jpegDest, (O2ImageRef)img, (CFDictionaryRef)m);
                [m release];
            } else {
                O2ImageDestinationAddImage(w->_jpegDest, (O2ImageRef)img, props);
            }
        }
    } else if (w->_mode == F29MODE_TIFF) {
        BOOL wantWebpTiff = NO;
        if (props && CFGetTypeID(props) == CFDictionaryGetTypeID()) {
            CFDictionaryRef td = (CFDictionaryRef)CFDictionaryGetValue(props, CFSTR("{TIFF}"));
            if (td && CFGetTypeID(td) == CFDictionaryGetTypeID()) {
                CFNumberRef cn = (CFNumberRef)CFDictionaryGetValue(td, CFSTR("Compression"));
                int cv = 0;
                if (cn && CFNumberGetValue(cn, kCFNumberIntType, &cv) && (cv == 50001 || cv == 34927)) wantWebpTiff = YES;
            }
        }
        if (wantWebpTiff) {
            if (w->_tiffWebpImage) CGImageRelease(w->_tiffWebpImage);
            w->_tiffWebpImage = CGImageRetain(img);
            if (w->_tiffWebpICC) { CFRelease(w->_tiffWebpICC); w->_tiffWebpICC = NULL; }
            if (CGImageGetColorSpace(img)) w->_tiffWebpICC = CGColorSpaceCopyICCData(CGImageGetColorSpace(img));
            CFNumberRef qn = props ? (CFNumberRef)CFDictionaryGetValue(props, kCGImageDestinationLossyCompressionQuality) : NULL;
            if (qn) CFNumberGetValue(qn, kCFNumberFloatType, &w->_tiffWebpQuality);
        } else if (w->_tiffDest) {
            /* Host (F151): TIFF tag 8773 carries the space profile.
               Hand it to the Onyx2D encoder via the properties dict. */
            CFDataRef tiffICC = CGImageGetColorSpace(img) ? CGColorSpaceCopyICCData(CGImageGetColorSpace(img)) : NULL;
            /* Host (F165): an EXIF ColorSpace of 1 adds the sRGB profile
               even when the colour space itself carries none. */
            if (tiffICC == NULL && props != NULL && CFGetTypeID(props) == CFDictionaryGetTypeID()) {
                CFDictionaryRef ed = (CFDictionaryRef)CFDictionaryGetValue(props, CFSTR("{Exif}"));
                CFNumberRef cs = ed && CFGetTypeID(ed) == CFDictionaryGetTypeID() ? (CFNumberRef)CFDictionaryGetValue(ed, CFSTR("ColorSpace")) : NULL;
                int csv = 0;
                if (cs && CFNumberGetValue(cs, kCFNumberIntType, &csv) && csv == 1) {
                    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
                    if (srgb) { tiffICC = CGColorSpaceCopyICCData(srgb); CGColorSpaceRelease(srgb); }
                }
            }
            if (w->_tiffProps) { CFRelease(w->_tiffProps); w->_tiffProps = NULL; }
            if (props != NULL) w->_tiffProps = (CFDictionaryRef)CFRetain(props);
            if (tiffICC != NULL) {
                NSMutableDictionary *m = props ? [(NSDictionary *)props mutableCopy] : [[NSMutableDictionary alloc] init];
                [m setObject:(NSData *)tiffICC forKey:@"EdenTIFFICCData"];
                O2ImageDestinationAddImage(w->_tiffDest, (O2ImageRef)img, (CFDictionaryRef)m);
                [m release];
                CFRelease(tiffICC);
            } else {
                O2ImageDestinationAddImage(w->_tiffDest, (O2ImageRef)img, props);
            }
        }
    } else if (w->_mode == F29MODE_WEBP) {
        if (w->_webpImages) {
            CFArrayAppendValue(w->_webpImages, img);
            double delay = 0.1;
            if (props && CFGetTypeID(props) == CFDictionaryGetTypeID()) {
                CFDictionaryRef wd = (CFDictionaryRef)CFDictionaryGetValue(props, CFSTR("{WebP}"));
                if (wd && CFGetTypeID(wd) == CFDictionaryGetTypeID()) {
                    CFNumberRef dn = (CFNumberRef)CFDictionaryGetValue(wd, CFSTR("UnclampedDelayTime"));
                    if (!dn) dn = (CFNumberRef)CFDictionaryGetValue(wd, CFSTR("DelayTime"));
                    if (dn) CFNumberGetValue(dn, kCFNumberDoubleType, &delay);
                }
                CFNumberRef qn = (CFNumberRef)CFDictionaryGetValue(props, kCGImageDestinationLossyCompressionQuality);
                if (qn) {
                    float q = 0.8f;
                    CFNumberGetValue(qn, kCFNumberFloatType, &q);
                    w->_webpQuality = q;
                    if (q >= 1.0f) w->_webpLossless = YES;
                }
            }
            [w->_webpDelays addObject:[NSNumber numberWithDouble:delay]];
            if (!w->_webpICC && CGImageGetColorSpace(img)) {
                w->_webpICC = CGColorSpaceCopyICCData(CGImageGetColorSpace(img));
            }
        }
    } else if (w->_mode == F29MODE_EXR) {
        if (w->_exrImage) CGImageRelease(w->_exrImage);
        w->_exrImage = CGImageRetain(img);
    } else if (w->_mode == F29MODE_GIF) {
        /* GIF cannot store orientation: the host bakes it into the pixels. */
        int go = orientation_from_props(props, w);
        CGImageRef oriented = go > 1 ? f84_oriented_image(img, go) : NULL;
        CGImageRef gimg = oriented ? oriented : img;
        pixdata pd;
        if (!extract_pixels(gimg, &pd)) { if (oriented) CGImageRelease(oriented); if (scaled) CGImageRelease(scaled); if (flat) CGImageRelease(flat); return; }
        CFMutableDataRef rgba = CFDataCreateMutable(NULL, pd.w * pd.h * 4);
        for (uint32_t i = 0; i < pd.w * pd.h; i++) {
            unsigned char px[4] = {0, 0, 0, 255};
            unsigned bppx = pd.w ? pd.stride / pd.w : 4;
            const unsigned char *sp = pd.rows + i * bppx;
            if (pd.ctype == 0) { px[0] = px[1] = px[2] = sp[0]; }
            else if (pd.ctype == 4) { px[0] = px[1] = px[2] = sp[0]; px[3] = sp[1]; }
            else if (pd.ctype == 2) { px[0] = sp[0]; px[1] = sp[1]; px[2] = sp[2]; }
            else { px[0] = sp[0]; px[1] = sp[1]; px[2] = sp[2]; px[3] = sp[3]; }
            CFDataAppendBytes(rgba, px, 4);
        }
        if (!w->_firstW) { w->_firstW = pd.w; w->_firstH = pd.h; }
        [w->_gifFramesData addObject:(NSData *)rgba];
        [w->_gifFramesDims addObject:[NSNumber numberWithUnsignedLongLong:((unsigned long long)pd.w << 32) | pd.h]];
        {
            CGBitmapInfo gbi = CGImageGetBitmapInfo(gimg);
            CGImageAlphaInfo gai = (CGImageAlphaInfo)(gbi & kCGBitmapAlphaInfoMask);
            BOOL srcAlpha = (gai == kCGImageAlphaPremultipliedLast || gai == kCGImageAlphaPremultipliedFirst ||
                             gai == kCGImageAlphaLast || gai == kCGImageAlphaFirst);
            [w->_gifFramesAlpha addObject:[NSNumber numberWithBool:srcAlpha]];
        }
        [w->_gifFramesGray addObject:[NSNumber numberWithBool:(pd.ctype == 0 || pd.ctype == 4)]];
        double dsec = f84_subdict_delay(props, "{GIF}");
        uint16_t cs = dsec > 0 ? (uint16_t)lround(dsec * 100.0) : 0;
        [w->_gifDelays addObject:[NSNumber numberWithUnsignedShort:cs]];
        CFRelease(rgba);
        pixdata_free(&pd);
        if (oriented) CGImageRelease(oriented);
    }
    if (scaled) CGImageRelease(scaled);
    if (flat) CGImageRelease(flat);
}

static void dest_add_image(_F29ImageDestination *w, CGImageRef image, CFDictionaryRef props, BOOL fromSource)
{
    (void)fromSource;
    dest_add_image_meta(w, image, props, NULL, 0);
}

/* ---------- public API ---------- */
CGImageDestinationRef CGImageDestinationCreateWithData(CFMutableDataRef data, CFStringRef type, size_t imageCount, CFDictionaryRef options)
{
    if (!data || !uti_in_list(type)) return NULL;
    if (uti_is(type, "public.png")) return (CGImageDestinationRef)new_dest(F29MODE_PNG, F29SINK_DATA, data, NULL, type, imageCount, options);
    if (uti_is(type, "public.jpeg")) return (CGImageDestinationRef)new_dest(F29MODE_JPEG, F29SINK_DATA, data, NULL, type, imageCount, options);
    if (uti_is(type, "com.compuserve.gif")) return (CGImageDestinationRef)new_dest(F29MODE_GIF, F29SINK_DATA, data, NULL, type, imageCount, options);
    if (uti_is(type, "public.tiff")) return (CGImageDestinationRef)new_dest(F29MODE_TIFF, F29SINK_DATA, data, NULL, type, imageCount, options);
    if (uti_is(type, "org.webmproject.webp")) return (CGImageDestinationRef)new_dest(F29MODE_WEBP, F29SINK_DATA, data, NULL, type, imageCount, options);
    if (uti_is(type, "com.ilm.openexr-image")) return (CGImageDestinationRef)new_dest(F29MODE_EXR, F29SINK_DATA, data, NULL, type, imageCount, options);
    return (CGImageDestinationRef)O2ImageDestinationCreateWithData(data, type, imageCount, options);
}

CGImageDestinationRef CGImageDestinationCreateWithDataConsumer(CGDataConsumerRef consumer, CFStringRef type, size_t imageCount, CFDictionaryRef options)
{
    if (!consumer || !uti_in_list(type)) return NULL;
    if (uti_is(type, "public.png")) return (CGImageDestinationRef)new_dest(F29MODE_PNG, F29SINK_CONSUMER, consumer, NULL, type, imageCount, options);
    if (uti_is(type, "public.jpeg")) return (CGImageDestinationRef)new_dest(F29MODE_JPEG, F29SINK_CONSUMER, consumer, NULL, type, imageCount, options);
    if (uti_is(type, "com.compuserve.gif")) return (CGImageDestinationRef)new_dest(F29MODE_GIF, F29SINK_CONSUMER, consumer, NULL, type, imageCount, options);
    if (uti_is(type, "public.tiff")) return (CGImageDestinationRef)new_dest(F29MODE_TIFF, F29SINK_CONSUMER, consumer, NULL, type, imageCount, options);
    if (uti_is(type, "org.webmproject.webp")) return (CGImageDestinationRef)new_dest(F29MODE_WEBP, F29SINK_CONSUMER, consumer, NULL, type, imageCount, options);
    if (uti_is(type, "com.ilm.openexr-image")) return (CGImageDestinationRef)new_dest(F29MODE_EXR, F29SINK_CONSUMER, consumer, NULL, type, imageCount, options);
    return (CGImageDestinationRef)O2ImageDestinationCreateWithDataConsumer((O2DataConsumerRef)consumer, type, imageCount, options);
}

CGImageDestinationRef CGImageDestinationCreateWithURL(CFURLRef url, CFStringRef type, size_t imageCount, CFDictionaryRef options)
{
    if (!url || !uti_in_list(type)) return NULL;
    if (uti_is(type, "public.png")) return (CGImageDestinationRef)new_dest(F29MODE_PNG, F29SINK_URL, NULL, url, type, imageCount, options);
    if (uti_is(type, "public.jpeg")) return (CGImageDestinationRef)new_dest(F29MODE_JPEG, F29SINK_URL, NULL, url, type, imageCount, options);
    if (uti_is(type, "com.compuserve.gif")) return (CGImageDestinationRef)new_dest(F29MODE_GIF, F29SINK_URL, NULL, url, type, imageCount, options);
    if (uti_is(type, "public.tiff")) return (CGImageDestinationRef)new_dest(F29MODE_TIFF, F29SINK_URL, NULL, url, type, imageCount, options);
    if (uti_is(type, "org.webmproject.webp")) return (CGImageDestinationRef)new_dest(F29MODE_WEBP, F29SINK_URL, NULL, url, type, imageCount, options);
    if (uti_is(type, "com.ilm.openexr-image")) return (CGImageDestinationRef)new_dest(F29MODE_EXR, F29SINK_URL, NULL, url, type, imageCount, options);
    return (CGImageDestinationRef)O2ImageDestinationCreateWithURL(url, type, imageCount, options);
}

void CGImageDestinationSetProperties(CGImageDestinationRef dst, CFDictionaryRef properties)
{
    if (dest_is_wrapper(dst)) {
        _F29ImageDestination *w = (_F29ImageDestination *)dst;
        if (w->_added > 0) return; /* host ignores properties set after an image was added */
        if (w->_setProps) CFRelease(w->_setProps);
        w->_setProps = properties ? (CFDictionaryRef)CFRetain(properties) : NULL;
        return;
    }
    if (dst) O2ImageDestinationSetProperties((O2ImageDestinationRef)dst, properties);
}

void CGImageDestinationAddImage(CGImageDestinationRef dst, CGImageRef image, CFDictionaryRef properties)
{
    if (dest_is_wrapper(dst)) {
        dest_add_image((_F29ImageDestination *)dst, image, properties, NO);
        return;
    }
    if (dst) O2ImageDestinationAddImage((O2ImageDestinationRef)dst, (O2ImageRef)image, properties);
}

void CGImageDestinationAddImageFromSource(CGImageDestinationRef dst, CGImageSourceRef source, size_t index, CFDictionaryRef properties)
{
    if (dest_is_wrapper(dst)) {
        CGImageRef img = CGImageSourceCreateImageAtIndex(source, index, NULL);
        if (img) {
            dest_add_image((_F29ImageDestination *)dst, img, properties, YES);
            CGImageRelease(img);
        }
        return;
    }
    if (dst) O2ImageDestinationAddImageFromSource((O2ImageDestinationRef)dst, (O2ImageSourceRef)source, index, properties);
}

static BOOL write_apng(CFMutableDataRef out, NSArray *frames, int plays)
{
    _F84PixFrame *first = [frames objectAtIndex:0];
    const pixdata *im = &first->pd;
    static const unsigned char sig[8] = {137,80,78,71,13,10,26,10};
    buf_append(out, sig, 8);
    unsigned char ihdr[13];
    put32be(ihdr, im->w); put32be(ihdr + 4, im->h);
    ihdr[8] = (unsigned char)im->depth; ihdr[9] = (unsigned char)im->ctype; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    append_chunk(out, "IHDR", ihdr, 13);
    {
        unsigned char actl[8];
        put32be(actl, (uint32_t)[frames count]);
        put32be(actl + 4, (uint32_t)plays);
        append_chunk(out, "acTL", actl, 8);
    }
    if (im->ctype == 3 && im->paletteCount > 0)
        append_chunk(out, "PLTE", im->palette, (uint32_t)im->paletteCount * 3);
    BOOL wroteICCP = NO;
    if (im->ctype == 2 || im->ctype == 6) {
        if (first->share) append_iccp_chunk(out);
        else if (first->icc && !first->srgb) { append_iccp_profile_chunk(out, first->icc, first->csName); wroteICCP = YES; }
        else { unsigned char srgb = 0; append_chunk(out, "sRGB", &srgb, 1); }
    } else if (first->icc) {
        append_iccp_profile_chunk(out, first->icc, first->csName);
        wroteICCP = YES;
    }
    if (wroteICCP) append_cicp_chunk(out, first->csName);
    {
        CFMutableDataRef exif = CFDataCreateMutable(NULL, 0);
        build_exif2(exif, im->w, im->h, (uint32_t)lround(first->dpiXpts), (uint32_t)lround(first->dpiYpts),
                    first->srgb || first->csTag, first->orientation, first->hasExtra ? &first->extra : NULL, NULL, 0, NO);
        append_chunk(out, "eXIf", CFDataGetBytePtr(exif), (uint32_t)CFDataGetLength(exif));
        CFRelease(exif);
    }
    if (first->dpiXpts > 0) {
        unsigned char phys[9];
        put32be(phys, (uint32_t)lround(first->dpiXpts * 100.0 / 2.54));
        put32be(phys + 4, (uint32_t)lround(first->dpiYpts * 100.0 / 2.54));
        phys[8] = 1;
        append_chunk(out, "pHYs", phys, 9);
    }
    uint32_t seq = 0;
    for (NSUInteger i = 0; i < [frames count]; i++) {
        _F84PixFrame *fr = [frames objectAtIndex:i];
        double dsec = f84_subdict_delay(fr->props, "{PNG}");
        if (dsec < 0) dsec = 0.1;
        unsigned delayNum = (unsigned)lround(dsec * 1000.0);
        unsigned char fctl[26];
        put32be(fctl, seq++);
        put32be(fctl + 4, fr->pd.w); put32be(fctl + 8, fr->pd.h);
        put32be(fctl + 12, 0); put32be(fctl + 16, 0);
        fctl[20] = (unsigned char)(delayNum >> 8); fctl[21] = (unsigned char)delayNum;
        fctl[22] = 3; fctl[23] = 232; /* 1000 */
        fctl[24] = 0; fctl[25] = 0;
        append_chunk(out, "fcTL", fctl, 26);
        CFDataRef idat = png_frame_idat(&fr->pd);
        if (!idat) return NO;
        if (i == 0) {
            append_chunk(out, "IDAT", CFDataGetBytePtr(idat), (uint32_t)CFDataGetLength(idat));
        } else {
            CFMutableDataRef fdat = CFDataCreateMutable(NULL, 0);
            unsigned char sq[4];
            put32be(sq, seq++);
            buf_append(fdat, sq, 4);
            buf_append(fdat, CFDataGetBytePtr(idat), CFDataGetLength(idat));
            append_chunk(out, "fdAT", CFDataGetBytePtr(fdat), (uint32_t)CFDataGetLength(fdat));
            CFRelease(fdat);
        }
        CFRelease(idat);
    }
    append_chunk(out, "IEND", NULL, 0);
    return YES;
}

static CFMutableDataRef f96_tiff_add_metadata(CFDataRef tiff, CFDictionaryRef props);

bool CGImageDestinationFinalize(CGImageDestinationRef dst)
{
    if (!dest_is_wrapper(dst)) {
        return dst ? O2ImageDestinationFinalize((O2ImageDestinationRef)dst) : false;
    }
    _F29ImageDestination *w = (_F29ImageDestination *)dst;
    if (w->_finalized) {
        /* Host probe: a second finalize returns false and the data sink ends empty. */
        if (w->_sinkKind == F29SINK_DATA) CFDataSetLength((CFMutableDataRef)w->_sink, 0);
        return false;
    }
    w->_finalized = YES;
    /* Host probe: JPEG requires the declared count exactly (under-add fails
       too); the other formats only fail when more images were added. */
    BOOL countBad;
    if (w->_mode == F29MODE_JPEG) countBad = (w->_declaredCount > 0 && (size_t)w->_added != w->_declaredCount);
    else countBad = (w->_declaredCount > 0 && (size_t)w->_added > w->_declaredCount);
    BOOL jpegBad = (w->_mode == F29MODE_JPEG && w->_added > 1);
    BOOL ok = (w->_added > 0) && !countBad && !jpegBad;
    if (!ok) {
        /* Host probe: empty/over-count finalize returns false and writes nothing. */
    } else if (w->_mode == F29MODE_PNG) {
        CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
        ok = NO;
        if ([w->_pngFrames count] == 1) {
            _F84PixFrame *fr = [w->_pngFrames objectAtIndex:0];
            ok = write_png_ex(out, &fr->pd, (uint32_t)lround(fr->dpiXpts), (uint32_t)lround(fr->dpiYpts),
                              fr->srgb, fr->csTag, fr->orientation, fr->hasExtra ? &fr->extra : NULL, fr->share, fr->icc, fr->csName);
        } else if ([w->_pngFrames count] > 1) {
            _F84PixFrame *first = [w->_pngFrames objectAtIndex:0];
            BOOL uniform = YES;
            for (NSUInteger i = 1; i < [w->_pngFrames count]; i++) {
                _F84PixFrame *fr = [w->_pngFrames objectAtIndex:i];
                if (fr->pd.w != first->pd.w || fr->pd.h != first->pd.h) { uniform = NO; break; }
            }
            if (!uniform) {
                /* Host: frames of differing sizes are written as a plain
                   single-frame PNG of the first frame (no acTL). */
                ok = write_png_ex(out, &first->pd, (uint32_t)lround(first->dpiXpts), (uint32_t)lround(first->dpiYpts),
                                  first->srgb, first->csTag, first->orientation, first->hasExtra ? &first->extra : NULL,
                                  first->share, first->icc, first->csName);
            } else {
                int plays = 0;
                if (w->_setProps) {
                    double dv = f84_subdict_delay(w->_setProps, "{PNG}");
                    (void)dv;
                    CFDictionaryRef pg = (CFDictionaryRef)dict_get_equal(w->_setProps, CFSTR("{PNG}"));
                    if (pg && CFGetTypeID(pg) == CFDictionaryGetTypeID()) {
                        CFNumberRef n = (CFNumberRef)dict_get_equal(pg, CFSTR("LoopCount"));
                        if (n) { int v = 0; CFNumberGetValue(n, kCFNumberIntType, &v); plays = v; }
                    }
                }
                ok = write_apng(out, w->_pngFrames, plays);
            }
        }
        if (ok) ok = [w sinkPut:out];
        CFRelease(out);
    } else if (w->_mode == F29MODE_JPEG) {
        if (w->_jpegDest) O2ImageDestinationFinalize(w->_jpegDest);
        CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
        BOOL hasDPI = w->_jpegHasDPI;
        const unsigned char *thumb = NULL;
        uint32_t thumbLen = 0;
        if (w->_embedThumb && w->_thumbData) {
            thumb = CFDataGetBytePtr(w->_thumbData);
            thumbLen = (uint32_t)CFDataGetLength(w->_thumbData);
        }
        if (transform_jpeg(out, w->_temp, w->_firstW, w->_firstH, hasDPI, w->_jpegOrientation, w->_jpegSRGB,
                           w->_jpegHasExtra ? &w->_jpegExtra : NULL, thumb, thumbLen, w->_jpegXMP, w->_jpegIPTC, w->_jpegICC, w->_jpegHasProps)) {
            ok = [w sinkPut:out];
        } else ok = NO;
        CFRelease(out);
    } else if (w->_mode == F29MODE_TIFF) {
        if (w->_tiffWebpImage) {
            CFDataRef encoded = _iio_tiff_encode_webp(w->_tiffWebpImage, w->_tiffWebpQuality, w->_tiffWebpICC);
            if (encoded) {
                CFMutableDataRef md = CFDataCreateMutableCopy(NULL, 0, encoded);
                ok = md ? [w sinkPut:md] : NO;
                if (md) CFRelease(md);
                CFRelease(encoded);
            } else ok = NO;
        } else if (w->_tiffDest && O2ImageDestinationFinalize(w->_tiffDest)) {
            /* Single-page TIFF only: the IFD chain rebuild keeps the strips
               before IFD0 and cannot carry further pages. */
            CFMutableDataRef patched = (w->_tiffProps && w->_added == 1) ? f96_tiff_add_metadata(w->_temp, w->_tiffProps) : NULL;
            if (patched) { CFRelease(w->_temp); w->_temp = patched; }
            ok = [w sinkPut:w->_temp];
        } else ok = NO;
    } else if (w->_mode == F29MODE_WEBP) {
        CFIndex nf = w->_webpImages ? CFArrayGetCount(w->_webpImages) : 0;
        if (nf > 0) {
            CGImageRef *imgs = (CGImageRef *)malloc(sizeof(CGImageRef) * (size_t)nf);
            double *delays = (double *)malloc(sizeof(double) * (size_t)nf);
            for (CFIndex i = 0; i < nf; i++) {
                imgs[i] = (CGImageRef)CFArrayGetValueAtIndex(w->_webpImages, i);
                delays[i] = (i < (CFIndex)[w->_webpDelays count]) ? [[w->_webpDelays objectAtIndex:(NSUInteger)i] doubleValue] : 0.1;
            }
            int loopCount = 0;
            if (w->_setProps) {
                CFDictionaryRef wd = (CFDictionaryRef)dict_get_equal(w->_setProps, CFSTR("{WebP}"));
                if (wd && CFGetTypeID(wd) == CFDictionaryGetTypeID()) {
                    CFNumberRef ln = (CFNumberRef)dict_get_equal(wd, CFSTR("LoopCount"));
                    if (ln) CFNumberGetValue(ln, kCFNumberIntType, &loopCount);
                }
            }
            CFDataRef encoded = _iio_webp_encode_frames(imgs, delays, (size_t)nf, w->_webpQuality, w->_webpLossless, loopCount, w->_webpICC, NULL, w->_webpXMP);
            free(imgs); free(delays);
            if (encoded) {
                CFMutableDataRef md = CFDataCreateMutableCopy(NULL, 0, encoded);
                ok = md ? [w sinkPut:md] : NO;
                if (md) CFRelease(md);
                CFRelease(encoded);
            } else ok = NO;
        } else ok = NO;
    } else if (w->_mode == F29MODE_EXR) {
        if (w->_exrImage) {
            CFDataRef encoded = _iio_exr_encode_image(w->_exrImage);
            if (encoded) {
                CFMutableDataRef md = CFDataCreateMutableCopy(NULL, 0, encoded);
                ok = md ? [w sinkPut:md] : NO;
                if (md) CFRelease(md);
                CFRelease(encoded);
            } else ok = NO;
        } else ok = NO;
    } else if (w->_mode == F29MODE_GIF) {
        int nf = (int)[w->_gifFramesData count];
        if (nf > 0) {
            gifframe *frames = calloc(nf, sizeof(gifframe));
            unsigned char **owned = calloc(nf, sizeof(unsigned char *));
            uint16_t *delays = calloc(nf, sizeof(uint16_t));
            uint32_t canvasW = 0, canvasH = 0;
            for (int i = 0; i < nf; i++) {
                NSData *d = [w->_gifFramesData objectAtIndex:i];
                unsigned long long packed = [[w->_gifFramesDims objectAtIndex:i] unsignedLongLongValue];
                frames[i].w = (uint32_t)(packed >> 32);
                frames[i].h = (uint32_t)packed;
                frames[i].rgba = (unsigned char *)[d bytes];
                frames[i].hasAlpha = (i < (int)[w->_gifFramesAlpha count]) ? [[w->_gifFramesAlpha objectAtIndex:i] boolValue] : NO;
                frames[i].isGray = (w->_gifFramesGray && i < (int)[w->_gifFramesGray count]) ? [[w->_gifFramesGray objectAtIndex:i] boolValue] : NO;
                if (i == 0) { canvasW = frames[i].w; canvasH = frames[i].h; }
                if (w->_gifDelays && i < (int)[w->_gifDelays count])
                    delays[i] = (uint16_t)[[w->_gifDelays objectAtIndex:i] unsignedShortValue];
            }
            for (int i = 0; i < nf; i++) {
                if (frames[i].w == canvasW && frames[i].h == canvasH) continue;
                unsigned char *canvas = calloc((size_t)canvasW * canvasH * 4, 1);
                if (!canvas) continue;
                for (uint32_t y = 0; y < frames[i].h && y < canvasH; y++)
                    memcpy(canvas + (size_t)y * canvasW * 4, frames[i].rgba + (size_t)y * frames[i].w * 4,
                           (size_t)(frames[i].w < canvasW ? frames[i].w : canvasW) * 4);
                frames[i].rgba = canvas; owned[i] = canvas;
                frames[i].w = canvasW; frames[i].h = canvasH;
            }
            int loopPlays = -1;
            if (w->_setProps) {
                CFDictionaryRef gg = (CFDictionaryRef)dict_get_equal(w->_setProps, CFSTR("{GIF}"));
                if (gg && CFGetTypeID(gg) == CFDictionaryGetTypeID()) {
                    CFNumberRef n = (CFNumberRef)dict_get_equal(gg, CFSTR("LoopCount"));
                    if (n) { int v = -1; CFNumberGetValue(n, kCFNumberIntType, &v); loopPlays = v; }
                }
            }
            CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
            write_gif2(out, frames, nf, delays, loopPlays);
            ok = [w sinkPut:out];
            CFRelease(out);
            for (int i = 0; i < nf; i++) free(owned[i]);
            free(owned);
            free(frames);
            free(delays);
        }
    }
    if (w->_file) { fclose(w->_file); w->_file = NULL; }
    return ok ? true : false;
}

/* ---------- metadata-aware additions / copy-from-source ---------- */
void CGImageDestinationAddImageAndMetadata(CGImageDestinationRef dst, CGImageRef image, CGImageMetadataRef metadata, CFDictionaryRef options)
{
    if (dest_is_wrapper(dst)) {
        _F29ImageDestination *w = (_F29ImageDestination *)dst;
        if (metadata) {
            CFDataRef xmp = CGImageMetadataCreateXMPData(metadata, NULL);
            if (xmp) {
                if (w->_mode == F29MODE_JPEG) {
                    if (w->_jpegXMP) CFRelease(w->_jpegXMP);
                    w->_jpegXMP = CFRetain(xmp);
                } else if (w->_mode == F29MODE_WEBP) {
                    if (w->_webpXMP) CFRelease(w->_webpXMP);
                    w->_webpXMP = CFRetain(xmp);
                }
                CFRelease(xmp);
            }
        }
        f84exifextra extra;
        int orient = f84_extra_from_metadata(metadata, &extra);
        dest_add_image_meta(w, image, options, metadata ? &extra : NULL, orient);
        return;
    }
    if (dst && image) {
        EDEN_UNIMPL_LOG("ImageIO", CGImageDestinationAddImageAndMetadata);
        O2ImageDestinationAddImage((O2ImageDestinationRef)dst, (O2ImageRef)image, options);
    }
}

void CGImageDestinationAddImageWithMetadata(CGImageDestinationRef dst, CGImageRef image, CGImageMetadataRef metadata, CFDictionaryRef options)
{
    CGImageDestinationAddImageAndMetadata(dst, image, metadata, options);
}

void CGImageDestinationAddImageFromSourceWithMetadata(CGImageDestinationRef dst, CGImageSourceRef source, size_t index, CGImageMetadataRef metadata, CFDictionaryRef options)
{
    if (dest_is_wrapper(dst)) {
        _F29ImageDestination *w = (_F29ImageDestination *)dst;
        CGImageRef img = CGImageSourceCreateImageAtIndex(source, index, NULL);
        if (img) {
            if (metadata) {
                CFDataRef xmp = CGImageMetadataCreateXMPData(metadata, NULL);
                if (xmp) {
                    if (w->_mode == F29MODE_JPEG) {
                        if (w->_jpegXMP) CFRelease(w->_jpegXMP);
                        w->_jpegXMP = CFRetain(xmp);
                    } else if (w->_mode == F29MODE_WEBP) {
                        if (w->_webpXMP) CFRelease(w->_webpXMP);
                        w->_webpXMP = CFRetain(xmp);
                    }
                    CFRelease(xmp);
                }
            }
            /* Host probe: nil metadata keeps the source's own properties
               (orientation, DateTimeOriginal). */
            CFDictionaryRef sp = metadata ? NULL : CGImageSourceCopyPropertiesAtIndex(source, index, NULL);
            CFMutableDictionaryRef merged = NULL;
            if (sp) {
                merged = [(NSDictionary *)sp mutableCopy];
                if (options) [merged addEntriesFromDictionary:(NSDictionary *)options];
            }
            f84exifextra extra;
            int orient = f84_extra_from_metadata(metadata, &extra);
            dest_add_image_meta(w, img, merged ? (CFDictionaryRef)merged : options, metadata ? &extra : NULL, orient);
            if (merged) [merged release];
            if (sp) CFRelease(sp);
            CGImageRelease(img);
        }
        return;
    }
    if (dst && source) {
        EDEN_UNIMPL_LOG("ImageIO", CGImageDestinationAddImageFromSourceWithMetadata);
        O2ImageDestinationAddImageFromSource((O2ImageDestinationRef)dst, (O2ImageSourceRef)source, index, options);
    }
}

/* ---------- F96: CopyImageSource options (host-probed semantics) ---------- */
#include <time.h>
#include <ctype.h>

typedef struct { uint16_t tag, type; uint32_t count; unsigned char *data; uint32_t dlen; } f96ent;
typedef struct { f96ent *e; int n, cap; } f96ifd;

static uint32_t f96_typesize(uint16_t t)
{
    static const unsigned char sz[13] = {0, 1, 1, 2, 4, 8, 1, 1, 2, 4, 8, 4, 8};
    return t <= 12 ? sz[t] : 1;
}
static uint16_t f96_rd16(const unsigned char *p, int le) { return le ? (uint16_t)(p[0] | (p[1] << 8)) : (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t f96_rd32(const unsigned char *p, int le) { return le ? (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24) : ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static void f96_wr16(unsigned char *p, uint16_t v, int le) { if (le) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); } else { p[0] = (unsigned char)(v >> 8); p[1] = (unsigned char)v; } }
static void f96_wr32(unsigned char *p, uint32_t v, int le) { if (le) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); } else { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; } }

static void f96_ifd_add(f96ifd *ifd, uint16_t tag, uint16_t type, uint32_t count, const unsigned char *data, uint32_t dlen)
{
    if (ifd->n == ifd->cap) { ifd->cap = ifd->cap ? ifd->cap * 2 : 16; ifd->e = realloc(ifd->e, (size_t)ifd->cap * sizeof(f96ent)); }
    f96ent *e = &ifd->e[ifd->n++];
    e->tag = tag; e->type = type; e->count = count; e->dlen = dlen;
    e->data = malloc(dlen ? dlen : 1);
    if (dlen && data) memcpy(e->data, data, dlen);
}
static void f96_ifd_free(f96ifd *ifd)
{
    for (int i = 0; i < ifd->n; i++) free(ifd->e[i].data);
    free(ifd->e); ifd->e = NULL; ifd->n = ifd->cap = 0;
}
static f96ent *f96_ifd_find(f96ifd *ifd, uint16_t tag)
{
    for (int i = 0; i < ifd->n; i++) if (ifd->e[i].tag == tag) return &ifd->e[i];
    return NULL;
}
static void f96_ifd_set(f96ifd *ifd, uint16_t tag, uint16_t type, uint32_t count, const unsigned char *data, uint32_t dlen)
{
    f96ent *e = f96_ifd_find(ifd, tag);
    if (e) {
        unsigned char *nd = malloc(dlen ? dlen : 1);
        if (dlen && data) memcpy(nd, data, dlen);
        free(e->data); e->data = nd; e->type = type; e->count = count; e->dlen = dlen;
    } else f96_ifd_add(ifd, tag, type, count, data, dlen);
}
static void f96_ifd_remove(f96ifd *ifd, uint16_t tag)
{
    for (int i = 0; i < ifd->n; i++) if (ifd->e[i].tag == tag) {
        free(ifd->e[i].data);
        memmove(&ifd->e[i], &ifd->e[i + 1], (size_t)(ifd->n - i - 1) * sizeof(f96ent));
        ifd->n--; return;
    }
}
static BOOL f96_parse_ifd(const unsigned char *p, CFIndex len, int le, uint32_t off, f96ifd *out, uint32_t *nextOut)
{
    if (off + 2 > (uint32_t)len) return NO;
    uint16_t cnt = f96_rd16(p + off, le);
    if (off + 2 + (uint32_t)cnt * 12 + 4 > (uint32_t)len) return NO;
    for (int i = 0; i < cnt; i++) {
        const unsigned char *e = p + off + 2 + (uint32_t)i * 12;
        uint16_t tag = f96_rd16(e, le), type = f96_rd16(e + 2, le);
        uint32_t count = f96_rd32(e + 4, le);
        uint64_t total = (uint64_t)count * f96_typesize(type);
        if (total > (1u << 24)) return NO;
        const unsigned char *data;
        if (total <= 4) data = e + 8;
        else {
            uint32_t voff = f96_rd32(e + 8, le);
            if (voff + total > (uint64_t)len) return NO;
            data = p + voff;
        }
        f96_ifd_add(out, tag, type, count, data, (uint32_t)total);
    }
    if (nextOut) *nextOut = f96_rd32(p + off + 2 + (uint32_t)cnt * 12, le);
    return YES;
}
static uint32_t f96_ifd_extsize(f96ifd *ifd)
{
    uint32_t s = 0;
    for (int i = 0; i < ifd->n; i++) if (ifd->e[i].dlen > 4) s += ifd->e[i].dlen;
    return s;
}
static void f96_ifd_sort(f96ifd *ifd)
{
    for (int i = 0; i < ifd->n; i++) for (int j = i + 1; j < ifd->n; j++)
        if (ifd->e[j].tag < ifd->e[i].tag) { f96ent t = ifd->e[i]; ifd->e[i] = ifd->e[j]; ifd->e[j] = t; }
}
static void f96_write_ifd(CFMutableDataRef out, f96ifd *ifd, int le, uint32_t extOff, uint32_t nextOff)
{
    unsigned char tmp[4];
    f96_wr16(tmp, (uint16_t)ifd->n, le); buf_append(out, tmp, 2);
    uint32_t cur = extOff;
    for (int i = 0; i < ifd->n; i++) {
        f96ent *e = &ifd->e[i];
        unsigned char hdr[12];
        f96_wr16(hdr, e->tag, le); f96_wr16(hdr + 2, e->type, le); f96_wr32(hdr + 4, e->count, le);
        if (e->dlen <= 4) {
            memset(hdr + 8, 0, 4);
            if (e->dlen) memcpy(hdr + 8, e->data, e->dlen);
        } else { f96_wr32(hdr + 8, cur, le); cur += e->dlen; }
        buf_append(out, hdr, 12);
    }
    f96_wr32(tmp, nextOff, le); buf_append(out, tmp, 4);
}
static void f96_write_ext(CFMutableDataRef out, f96ifd *ifd)
{
    for (int i = 0; i < ifd->n; i++) if (ifd->e[i].dlen > 4) buf_append(out, ifd->e[i].data, ifd->e[i].dlen);
}

/* Value-only in-place patch: returns a patched copy when every requested
   edit fits an existing entry of identical size (host patches such cases
   byte-identically), else NULL to fall back to a rebuild. */
static CFMutableDataRef f96_tiff_patch_inplace(CFDataRef tiff, int le, int orient, const char *dtStr, const char *dtoStr, BOOL dropGPS)
{
    const unsigned char *p = (const unsigned char *)CFDataGetBytePtr(tiff);
    CFIndex len = CFDataGetLength(tiff);
    uint32_t ifd0Off = f96_rd32(p + 4, le);
    if (ifd0Off + 2 > (uint32_t)len) return NULL;
    struct patch { uint16_t tag; const unsigned char *data; uint32_t dlen; uint16_t type; uint32_t count; } patches[3];
    int np = 0;
    unsigned char orientVal[2];
    if (orient > 0) { f96_wr16(orientVal, (uint16_t)orient, le); patches[np++] = (struct patch){0x0112, orientVal, 2, 3, 1}; }
    if (dtStr) patches[np++] = (struct patch){0x0132, (const unsigned char *)dtStr, (uint32_t)strlen(dtStr) + 1, 2, (uint32_t)strlen(dtStr) + 1};
    if (dtoStr) patches[np++] = (struct patch){0x9003, (const unsigned char *)dtoStr, (uint32_t)strlen(dtoStr) + 1, 2, (uint32_t)strlen(dtoStr) + 1};
    if (dropGPS) {
        uint16_t cnt = f96_rd16(p + ifd0Off, le);
        if (ifd0Off + 2 + (uint32_t)cnt * 12 + 4 > (uint32_t)len) return NULL;
        for (int i = 0; i < cnt; i++) if (f96_rd16(p + ifd0Off + 2 + i * 12, le) == 0x8825) return NULL;
    }
    CFMutableDataRef out = CFDataCreateMutable(NULL, len);
    CFDataAppendBytes(out, p, len);
    unsigned char *op = (unsigned char *)CFDataGetMutableBytePtr(out);
    uint32_t exifOff = 0;
    uint16_t cnt0 = f96_rd16(p + ifd0Off, le);
    if (ifd0Off + 2 + (uint32_t)cnt0 * 12 + 4 > (uint32_t)len) { CFRelease(out); return NULL; }
    for (int i = 0; i < cnt0; i++) {
        const unsigned char *e = p + ifd0Off + 2 + i * 12;
        uint16_t tag = f96_rd16(e, le);
        if (tag == 0x8769 && f96_rd16(e + 2, le) == 4 && f96_rd32(e + 4, le) == 1) exifOff = f96_rd32(e + 8, le);
    }
    for (int i = 0; i < np; i++) {
        uint16_t wantTag = patches[i].tag;
        BOOL found = NO;
        uint16_t cnt = cnt0; uint32_t base = ifd0Off;
        BOOL usable = YES;
        if (wantTag == 0x9003) {
            if (!exifOff) usable = NO;
            else { cnt = f96_rd16(p + exifOff, le); base = exifOff; }
        }
        if (usable && base + 2 + (uint32_t)cnt * 12 + 4 > (uint32_t)len) { CFRelease(out); return NULL; }
        if (usable) for (int j = 0; j < cnt; j++) {
            const unsigned char *e = p + base + 2 + j * 12;
            if (f96_rd16(e, le) != wantTag) continue;
            uint16_t type = f96_rd16(e + 2, le);
            uint32_t count = f96_rd32(e + 4, le);
            if (type != patches[i].type || count != patches[i].count) { CFRelease(out); return NULL; }
            uint32_t voff = (patches[i].dlen <= 4) ? (base + 2 + j * 12 + 8) : f96_rd32(e + 8, le);
            if (voff + patches[i].dlen > (uint32_t)len) { CFRelease(out); return NULL; }
            memcpy(op + voff, patches[i].data, patches[i].dlen);
            found = YES;
            break;
        }
        if (!found) { CFRelease(out); return NULL; }
    }
    (void)dtoStr;
    return out;
}

/* Rebuild a TIFF payload (JPEG APP1 EXIF / PNG eXIf) applying edits. */
static CFMutableDataRef f96_tiff_edit(CFDataRef tiff, int orient, const char *dtStr, const char *dtoStr, BOOL dropGPS, BOOL forceRebuild)
{
    const unsigned char *p = (const unsigned char *)CFDataGetBytePtr(tiff);
    CFIndex len = CFDataGetLength(tiff);
    if (len < 8) return NULL;
    int le;
    if (p[0] == 'I' && p[1] == 'I') le = 1;
    else if (p[0] == 'M' && p[1] == 'M') le = 0;
    else return NULL;
    if (f96_rd16(p + 2, le) != 42) return NULL;
    if (!forceRebuild) {
        CFMutableDataRef patched = f96_tiff_patch_inplace(tiff, le, orient, dtStr, dtoStr, dropGPS);
        if (patched) return patched;
    }
    f96ifd ifd0 = {0}, exif = {0}, gps = {0}, ifd1 = {0};
    BOOL hasExif = NO, hasGPS = NO, hasIfd1 = NO;
    uint32_t next0 = 0;
    if (!f96_parse_ifd(p, len, le, f96_rd32(p + 4, le), &ifd0, &next0)) { f96_ifd_free(&ifd0); return NULL; }
    {
        f96ent *e = f96_ifd_find(&ifd0, 0x8769);
        if (e && e->type == 4 && e->count == 1 && e->dlen >= 4) hasExif = f96_parse_ifd(p, len, le, f96_rd32(e->data, le), &exif, NULL);
    }
    {
        f96ent *e = f96_ifd_find(&ifd0, 0x8825);
        if (e && e->type == 4 && e->count == 1 && e->dlen >= 4) hasGPS = f96_parse_ifd(p, len, le, f96_rd32(e->data, le), &gps, NULL);
    }
    if (next0) hasIfd1 = f96_parse_ifd(p, len, le, next0, &ifd1, NULL);
    unsigned char *thumb = NULL; uint32_t thumbLen = 0;
    if (hasIfd1) {
        f96ent *to = f96_ifd_find(&ifd1, 0x0201), *tl = f96_ifd_find(&ifd1, 0x0202);
        if (to && tl && to->dlen >= 4 && tl->dlen >= 4) {
            uint32_t off = f96_rd32(to->data, le), tl2 = f96_rd32(tl->data, le);
            if (tl2 > 0 && off + tl2 <= (uint32_t)len) { thumbLen = tl2; thumb = malloc(tl2); memcpy(thumb, p + off, tl2); }
        }
    }
    if (orient > 0) { unsigned char v[2]; f96_wr16(v, (uint16_t)orient, le); f96_ifd_set(&ifd0, 0x0112, 3, 1, v, 2); }
    if (dtStr) f96_ifd_set(&ifd0, 0x0132, 2, (uint32_t)strlen(dtStr) + 1, (const unsigned char *)dtStr, (uint32_t)strlen(dtStr) + 1);
    if (dtoStr) { f96_ifd_set(&exif, 0x9003, 2, (uint32_t)strlen(dtoStr) + 1, (const unsigned char *)dtoStr, (uint32_t)strlen(dtoStr) + 1); hasExif = YES; }
    if (dropGPS) { f96_ifd_remove(&ifd0, 0x8825); hasGPS = NO; }
    if (hasExif) { unsigned char z[4] = {0, 0, 0, 0}; f96_ifd_set(&ifd0, 0x8769, 4, 1, z, 4); }
    if (hasGPS) { unsigned char z[4] = {0, 0, 0, 0}; f96_ifd_set(&ifd0, 0x8825, 4, 1, z, 4); }
    f96_ifd_sort(&ifd0); f96_ifd_sort(&exif); f96_ifd_sort(&gps); f96_ifd_sort(&ifd1);
    uint32_t ext0Off = 8 + 2 + 12 * (uint32_t)ifd0.n + 4;
    uint32_t exifOff = ext0Off + f96_ifd_extsize(&ifd0);
    uint32_t ext1Off = exifOff + (hasExif ? 2 + 12 * (uint32_t)exif.n + 4 : 0);
    uint32_t gpsOff = ext1Off + (hasExif ? f96_ifd_extsize(&exif) : 0);
    uint32_t ext2Off = gpsOff + (hasGPS ? 2 + 12 * (uint32_t)gps.n + 4 : 0);
    uint32_t ifd1Off = ext2Off + (hasGPS ? f96_ifd_extsize(&gps) : 0);
    uint32_t ext3Off = ifd1Off + (hasIfd1 ? 2 + 12 * (uint32_t)ifd1.n + 4 : 0);
    uint32_t thumbOff = ext3Off + (hasIfd1 ? f96_ifd_extsize(&ifd1) : 0);
    {
        f96ent *e;
        if (hasExif && (e = f96_ifd_find(&ifd0, 0x8769))) f96_wr32(e->data, exifOff, le);
        if (hasGPS && (e = f96_ifd_find(&ifd0, 0x8825))) f96_wr32(e->data, gpsOff, le);
        if (thumb && (e = f96_ifd_find(&ifd1, 0x0201))) f96_wr32(e->data, thumbOff, le);
    }
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    {
        unsigned char hdr[8];
        hdr[0] = le ? 'I' : 'M'; hdr[1] = le ? 'I' : 'M';
        f96_wr16(hdr + 2, 42, le); f96_wr32(hdr + 4, 8, le);
        buf_append(out, hdr, 8);
    }
    f96_write_ifd(out, &ifd0, le, ext0Off, hasIfd1 ? ifd1Off : 0);
    f96_write_ext(out, &ifd0);
    if (hasExif) { f96_write_ifd(out, &exif, le, ext1Off, 0); f96_write_ext(out, &exif); }
    else if (hasGPS) { /* ext1Off already accounts */ }
    if (hasGPS) { f96_write_ifd(out, &gps, le, ext2Off, 0); f96_write_ext(out, &gps); }
    if (hasIfd1) { f96_write_ifd(out, &ifd1, le, ext3Off, 0); f96_write_ext(out, &ifd1); }
    if (thumb) buf_append(out, thumb, thumbLen);
    free(thumb);
    f96_ifd_free(&ifd0); f96_ifd_free(&exif); f96_ifd_free(&gps); f96_ifd_free(&ifd1);
    return out;
}

/* Add EXIF/TIFF/GPS metadata to a whole TIFF file whose IFD chain is a
   single page: the image strips before IFD0 are kept verbatim, the IFD and
   its external data are rebuilt (host F165 probe: Make/Model in IFD0, an
   EXIF IFD with ColorSpace/PixelXDimension/PixelYDimension, a GPS IFD with
   LatitudeRef and a 3-rational Latitude). */
static CFMutableDataRef f96_tiff_add_metadata(CFDataRef tiff, CFDictionaryRef props)
{
    if (!tiff || !props) return NULL;
    const unsigned char *p = (const unsigned char *)CFDataGetBytePtr(tiff);
    CFIndex len = CFDataGetLength(tiff);
    if (len < 8) return NULL;
    int le;
    if (p[0] == 'I' && p[1] == 'I') le = 1;
    else if (p[0] == 'M' && p[1] == 'M') le = 0;
    else return NULL;
    if (f96_rd16(p + 2, le) != 42) return NULL;
    uint32_t ifd0Off = f96_rd32(p + 4, le);
    f96ifd ifd0 = {0}, exif = {0}, gps = {0};
    BOOL hasExif = NO, hasGPS = NO;
    uint32_t next0 = 0;
    if (!f96_parse_ifd(p, len, le, ifd0Off, &ifd0, &next0)) { f96_ifd_free(&ifd0); return NULL; }
    if (next0) { f96_ifd_free(&ifd0); return NULL; } /* multi-page: untouched */
    {
        f96ent *e = f96_ifd_find(&ifd0, 0x8769);
        if (e && e->type == 4 && e->count == 1 && e->dlen >= 4) hasExif = f96_parse_ifd(p, len, le, f96_rd32(e->data, le), &exif, NULL);
    }
    {
        f96ent *e = f96_ifd_find(&ifd0, 0x8825);
        if (e && e->type == 4 && e->count == 1 && e->dlen >= 4) hasGPS = f96_parse_ifd(p, len, le, f96_rd32(e->data, le), &gps, NULL);
    }
    CFDictionaryRef td = (CFDictionaryRef)CFDictionaryGetValue(props, CFSTR("{TIFF}"));
    CFDictionaryRef ed = (CFDictionaryRef)CFDictionaryGetValue(props, CFSTR("{Exif}"));
    CFDictionaryRef gd = (CFDictionaryRef)CFDictionaryGetValue(props, CFSTR("{GPS}"));
    BOOL touched = NO;
    if (td && CFGetTypeID(td) == CFDictionaryGetTypeID()) {
        CFStringRef mk = (CFStringRef)CFDictionaryGetValue(td, CFSTR("Make"));
        CFStringRef md = (CFStringRef)CFDictionaryGetValue(td, CFSTR("Model"));
        if (mk && CFGetTypeID(mk) == CFStringGetTypeID()) {
            char b[256]; if (CFStringGetCString(mk, b, sizeof b, kCFStringEncodingUTF8))
                f96_ifd_set(&ifd0, 0x010F, 2, (uint32_t)strlen(b) + 1, (const unsigned char *)b, (uint32_t)strlen(b) + 1);
            touched = YES;
        }
        if (md && CFGetTypeID(md) == CFStringGetTypeID()) {
            char b[256]; if (CFStringGetCString(md, b, sizeof b, kCFStringEncodingUTF8))
                f96_ifd_set(&ifd0, 0x0110, 2, (uint32_t)strlen(b) + 1, (const unsigned char *)b, (uint32_t)strlen(b) + 1);
            touched = YES;
        }
    }
    if (ed && CFGetTypeID(ed) == CFDictionaryGetTypeID()) {
        CFNumberRef n = (CFNumberRef)CFDictionaryGetValue(ed, CFSTR("ColorSpace"));
        if (n && CFGetTypeID(n) == CFNumberGetTypeID()) {
            int v = 0; CFNumberGetValue(n, kCFNumberIntType, &v);
            unsigned char b[2]; f96_wr16(b, (uint16_t)v, le);
            f96_ifd_set(&exif, 0xA001, 3, 1, b, 2);
            hasExif = YES; touched = YES;
        }
        n = (CFNumberRef)CFDictionaryGetValue(ed, CFSTR("PixelXDimension"));
        if (n && CFGetTypeID(n) == CFNumberGetTypeID()) {
            uint32_t v = 0; CFNumberGetValue(n, kCFNumberSInt32Type, &v);
            unsigned char b[4]; f96_wr32(b, v, le);
            f96_ifd_set(&exif, 0xA002, 4, 1, b, 4);
            hasExif = YES; touched = YES;
        }
        n = (CFNumberRef)CFDictionaryGetValue(ed, CFSTR("PixelYDimension"));
        if (n && CFGetTypeID(n) == CFNumberGetTypeID()) {
            uint32_t v = 0; CFNumberGetValue(n, kCFNumberSInt32Type, &v);
            unsigned char b[4]; f96_wr32(b, v, le);
            f96_ifd_set(&exif, 0xA003, 4, 1, b, 4);
            hasExif = YES; touched = YES;
        }
    }
    if (gd && CFGetTypeID(gd) == CFDictionaryGetTypeID()) {
        CFStringRef rf = (CFStringRef)CFDictionaryGetValue(gd, CFSTR("LatitudeRef"));
        CFNumberRef lat = (CFNumberRef)CFDictionaryGetValue(gd, CFSTR("Latitude"));
        if (rf && CFGetTypeID(rf) == CFStringGetTypeID()) {
            char b[8] = "N"; CFStringGetCString(rf, b, sizeof b, kCFStringEncodingUTF8);
            char rb[2] = {b[0] ? b[0] : 'N', 0};
            f96_ifd_set(&gps, 0x0001, 2, 2, (const unsigned char *)rb, 2);
            hasGPS = YES; touched = YES;
        }
        if (lat && CFGetTypeID(lat) == CFNumberGetTypeID()) {
            double v = 0; CFNumberGetValue(lat, kCFNumberDoubleType, &v);
            if (v < 0) v = -v;
            uint32_t deg = (uint32_t)v;
            uint32_t min = (uint32_t)((v - deg) * 60.0);
            uint32_t sec = (uint32_t)(((v - deg) * 60.0 - min) * 60.0 + 0.5);
            uint32_t r3[3] = {deg, min, sec};
            unsigned char b[24];
            for (int i = 0; i < 3; i++) { f96_wr32(b + i * 8, r3[i], le); f96_wr32(b + i * 8 + 4, 1, le); }
            f96_ifd_set(&gps, 0x0002, 5, 3, b, 24);
            hasGPS = YES; touched = YES;
        }
    }
    if (!touched) { f96_ifd_free(&ifd0); f96_ifd_free(&exif); f96_ifd_free(&gps); return NULL; }
    if (hasExif) { unsigned char z[4] = {0, 0, 0, 0}; f96_ifd_set(&ifd0, 0x8769, 4, 1, z, 4); }
    if (hasGPS) { unsigned char z[4] = {0, 0, 0, 0}; f96_ifd_set(&ifd0, 0x8825, 4, 1, z, 4); }
    f96_ifd_sort(&ifd0); f96_ifd_sort(&exif); f96_ifd_sort(&gps);
    uint32_t ext0Off = ifd0Off + 2 + 12 * (uint32_t)ifd0.n + 4;
    uint32_t exifOff = ext0Off + f96_ifd_extsize(&ifd0);
    uint32_t ext1Off = exifOff + (hasExif ? 2 + 12 * (uint32_t)exif.n + 4 : 0);
    uint32_t gpsOff = ext1Off + (hasExif ? f96_ifd_extsize(&exif) : 0);
    uint32_t ext2Off = gpsOff + (hasGPS ? 2 + 12 * (uint32_t)gps.n + 4 : 0);
    {
        f96ent *e;
        if (hasExif && (e = f96_ifd_find(&ifd0, 0x8769))) f96_wr32(e->data, exifOff, le);
        if (hasGPS && (e = f96_ifd_find(&ifd0, 0x8825))) f96_wr32(e->data, gpsOff, le);
    }
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    buf_append(out, p, (uint32_t)ifd0Off);
    f96_write_ifd(out, &ifd0, le, ext0Off, 0);
    f96_write_ext(out, &ifd0);
    if (hasExif) { f96_write_ifd(out, &exif, le, ext1Off, 0); f96_write_ext(out, &exif); }
    if (hasGPS) { f96_write_ifd(out, &gps, le, ext2Off, 0); f96_write_ext(out, &gps); }
    f96_ifd_free(&ifd0); f96_ifd_free(&exif); f96_ifd_free(&gps);
    return out;
}

static void f96_append_xmp_seg(CFMutableDataRef out, CFDataRef packet)
{
    static const char hdrStr[] = "http://ns.adobe.com/xap/1.0/";
    CFIndex pl = (CFIndex)sizeof(hdrStr) + CFDataGetLength(packet);
    unsigned char mh[4] = {0xFF, 0xE1, (unsigned char)((pl + 2) >> 8), (unsigned char)(pl + 2)};
    buf_append(out, mh, 4);
    buf_append(out, hdrStr, sizeof(hdrStr));
    buf_append(out, CFDataGetBytePtr(packet), CFDataGetLength(packet));
}

static CFMutableDataRef f96_jpeg_surgery(CFDataRef raw, int orient, const char *dtStr, const char *dtoStr, BOOL dropGPS, BOOL dropXMP, CFDataRef newXMP, BOOL forceRebuild)
{
    const unsigned char *p = (const unsigned char *)CFDataGetBytePtr(raw);
    CFIndex len = CFDataGetLength(raw);
    if (len < 4 || p[0] != 0xFF || p[1] != 0xD8) return NULL;
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    buf_append(out, p, 2);
    BOOL seenExif = NO, insertedXMP = NO;
    uint32_t sofW = 0, sofH = 0;
    CFIndex i = 2;
    while (i + 4 <= len) {
        if (p[i] != 0xFF) break;
        unsigned char m = p[i + 1];
        if (m == 0xDA) break;
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD8)) { buf_append(out, p + i, 2); i += 2; continue; }
        uint32_t sl = ((uint32_t)p[i + 2] << 8) | p[i + 3];
        if (sl < 2 || i + 2 + sl > (uint32_t)len) break;
        const unsigned char *payload = p + i + 4;
        uint32_t payLen = sl - 2;
        if ((m == 0xC0 || m == 0xC1 || m == 0xC2) && payLen >= 6) {
            sofH = ((uint32_t)payload[1] << 8) | payload[2];
            sofW = ((uint32_t)payload[3] << 8) | payload[4];
        }
        BOOL isExif = (m == 0xE1 && payLen >= 6 && !memcmp(payload, "Exif\0\0", 6));
        BOOL isXMP = (m == 0xE1 && payLen >= 29 && !memcmp(payload, "http://ns.adobe.com/xap/1.0/\0", 29));
        if (isExif) {
            CFDataRef tiff = CFDataCreate(NULL, payload + 6, (CFIndex)payLen - 6);
            CFMutableDataRef edited = tiff ? f96_tiff_edit(tiff, orient, dtStr, dtoStr, dropGPS, forceRebuild) : NULL;
            if (tiff) CFRelease(tiff);
            if (edited) {
                CFIndex pl = 6 + CFDataGetLength(edited);
                unsigned char mh[4] = {0xFF, 0xE1, (unsigned char)((pl + 2) >> 8), (unsigned char)(pl + 2)};
                buf_append(out, mh, 4);
                buf_append(out, "Exif\0\0", 6);
                buf_append(out, CFDataGetBytePtr(edited), CFDataGetLength(edited));
                CFRelease(edited);
            } else buf_append(out, p + i, sl + 2);
            seenExif = YES;
            if (newXMP && !insertedXMP && CFDataGetLength(newXMP) < 65000) { f96_append_xmp_seg(out, newXMP); insertedXMP = YES; }
        } else if (isXMP) {
            if (newXMP || dropXMP) { /* replaced or dropped */ }
            else buf_append(out, p + i, sl + 2);
        } else buf_append(out, p + i, sl + 2);
        i += 2 + sl;
    }
    if (!seenExif && (orient > 0 || dtStr || dtoStr)) {
        CFMutableDataRef app1 = CFDataCreateMutable(NULL, 0);
        buf_append(app1, "Exif\0\0", 6);
        f84exifextra extra; memset(&extra, 0, sizeof extra);
        if (dtoStr) { snprintf(extra.dto, sizeof extra.dto, "%s", dtoStr); extra.hasDTO = YES; }
        build_exif2(app1, sofW, sofH, 0, 0, NO, orient > 0 ? orient : 1, dtoStr ? &extra : NULL, NULL, 0, dtoStr != NULL);
        CFIndex pl = CFDataGetLength(app1);
        unsigned char mh[4] = {0xFF, 0xE1, (unsigned char)((pl + 2) >> 8), (unsigned char)(pl + 2)};
        buf_append(out, mh, 4);
        buf_append(out, CFDataGetBytePtr(app1), pl);
        CFRelease(app1);
        seenExif = YES;
    }
    if (newXMP && !insertedXMP && CFDataGetLength(newXMP) < 65000) f96_append_xmp_seg(out, newXMP);
    if (i < len) buf_append(out, p + i, len - i);
    return out;
}

static CFMutableDataRef f96_png_surgery(CFDataRef raw, int orient, BOOL dropGPS, BOOL dropXMP, BOOL forceRebuild)
{
    const unsigned char *p = (const unsigned char *)CFDataGetBytePtr(raw);
    CFIndex len = CFDataGetLength(raw);
    static const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (len < 8 || memcmp(p, sig, 8)) return NULL;
    BOOL hasExif = NO;
    for (CFIndex i = 8; i + 8 <= len; ) {
        uint32_t L = ((uint32_t)p[i] << 24) | ((uint32_t)p[i + 1] << 16) | ((uint32_t)p[i + 2] << 8) | p[i + 3];
        if (i + 12 + L > (uint32_t)len) return NULL;
        if (!memcmp(p + i + 4, "eXIf", 4)) hasExif = YES;
        i += 12 + L;
    }
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    buf_append(out, sig, 8);
    CFIndex i = 8;
    BOOL insertedExif = NO;
    while (i + 8 <= len) {
        uint32_t L = ((uint32_t)p[i] << 24) | ((uint32_t)p[i + 1] << 16) | ((uint32_t)p[i + 2] << 8) | p[i + 3];
        if (i + 12 + L > (uint32_t)len) { CFRelease(out); return NULL; }
        const unsigned char *type = p + i + 4;
        const unsigned char *data = p + i + 8;
        if (!memcmp(type, "eXIf", 4)) {
            CFDataRef tiff = CFDataCreate(NULL, data, (CFIndex)L);
            CFMutableDataRef edited = tiff ? f96_tiff_edit(tiff, orient, NULL, NULL, dropGPS, forceRebuild) : NULL;
            if (edited) { append_chunk(out, "eXIf", CFDataGetBytePtr(edited), (uint32_t)CFDataGetLength(edited)); CFRelease(edited); }
            else append_chunk(out, "eXIf", data, L);
            if (tiff) CFRelease(tiff);
            insertedExif = YES;
        } else if (dropXMP && !memcmp(type, "iTXt", 4) && L >= 20 && !memcmp(data, "XML:com.adobe.xmp", 17)) {
            /* dropped */
        } else {
            append_chunk(out, (const char *)type, data, L);
            if (!hasExif && orient > 0 && !insertedExif && !memcmp(type, "IHDR", 4) && L >= 8) {
                uint32_t w = ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) | ((uint32_t)data[2] << 8) | data[3];
                uint32_t h = ((uint32_t)data[4] << 24) | ((uint32_t)data[5] << 16) | ((uint32_t)data[6] << 8) | data[7];
                CFMutableDataRef ex = CFDataCreateMutable(NULL, 0);
                build_exif2(ex, w, h, 0, 0, NO, orient, NULL, NULL, 0, NO);
                append_chunk(out, "eXIf", CFDataGetBytePtr(ex), (uint32_t)CFDataGetLength(ex));
                CFRelease(ex);
                insertedExif = YES;
            }
        }
        i += 12 + L;
        if (!memcmp(type, "IEND", 4)) break;
    }
    return out;
}

static CFStringRef f96_cstr(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }

static void f96_remove_gps_tags(CGMutableImageMetadataRef md)
{
    static const char *const names[] = {
        "GPSLatitude", "GPSLongitude", "GPSVersionID", "GPSTimeStamp", "GPSDateStamp", "GPSAltitude",
        "GPSAltitudeRef", "GPSImgDirection", "GPSImgDirectionRef", "GPSDestLatitude", "GPSDestLongitude",
        "GPSSpeed", "GPSSpeedRef", "GPSTrack", "GPSTrackRef", "GPSStatus", "GPSMeasureMode", "GPSDOP",
        "GPSMapDatum", "GPSDestBearing", "GPSDestBearingRef", "GPSDestDistance", "GPSDestDistanceRef",
        "GPSProcessingMethod", "GPSSurveyMeasurementMode", "GPSDifferential", NULL};
    for (int i = 0; names[i]; i++) {
        char path[96];
        snprintf(path, sizeof path, "exif:%s", names[i]);
        CFStringRef pth = f96_cstr(path);
        if (pth) { CGImageMetadataRemoveTagWithPath(md, NULL, pth); CFRelease(pth); }
    }
}

static CGMutableImageMetadataRef f96_merged_metadata(CGImageMetadataRef srcMd, CGImageMetadataRef md, BOOL dropGPS, CGImageSourceRef source)
{
    CGMutableImageMetadataRef out = srcMd ? CGImageMetadataCreateMutableCopy(srcMd) : CGImageMetadataCreateMutable();
    if (!out) return NULL;
    CFArrayRef tags = md ? CGImageMetadataCopyTags(md) : NULL;
    if (tags) {
        for (CFIndex i = 0; i < CFArrayGetCount(tags); i++) {
            CGImageMetadataTagRef t = (CGImageMetadataTagRef)CFArrayGetValueAtIndex(tags, i);
            CFStringRef prefix = CGImageMetadataTagCopyPrefix(t);
            CFStringRef name = CGImageMetadataTagCopyName(t);
            CFTypeRef value = CGImageMetadataTagCopyValue(t);
            char pb[64] = "", nb[128] = "";
            if (prefix) CFStringGetCString(prefix, pb, sizeof pb, kCFStringEncodingUTF8);
            if (name) CFStringGetCString(name, nb, sizeof nb, kCFStringEncodingUTF8);
            if (dropGPS && !strcmp(pb, "exif") && !strncmp(nb, "GPS", 3)) {
                /* skipped below by merged-source GPS removal */
            } else if (!strcmp(pb, "tiff") && !strcmp(nb, "Artist")) {
                /* host: source dc:creator (array) wins over md tiff:Artist;
                   guest source metadata stores it as tiff:Artist */
                CFStringRef pthA = f96_cstr("tiff:Artist");
                CGImageMetadataTagRef exA = pthA ? CGImageMetadataCopyTagWithPath(out, NULL, pthA) : NULL;
                if (pthA) CFRelease(pthA);
                if (!exA) {
                    CFStringRef pthD = f96_cstr("dc:creator");
                    exA = pthD ? CGImageMetadataCopyTagWithPath(out, NULL, pthD) : NULL;
                    if (pthD) CFRelease(pthD);
                }
                if (!exA && source) {
                    CFDictionaryRef sp = CGImageSourceCopyPropertiesAtIndex(source, 0, NULL);
                    CFDictionaryRef td2 = sp ? (CFDictionaryRef)CFDictionaryGetValue(sp, CFSTR("{TIFF}")) : NULL;
                    if (td2 && CFDictionaryGetValue(td2, CFSTR("Artist"))) exA = (CGImageMetadataTagRef)kCFNull;
                    if (sp) CFRelease(sp);
                }
                if (exA && exA != (CGImageMetadataTagRef)kCFNull) CFRelease(exA);
                /* when exA existed the tag is skipped; otherwise fall through via value check below */
                if (!exA && value) {
                    const char *tpb = "dc", *tnb = "creator", *tns = "http://purl.org/dc/elements/1.1/";
                    char path[256];
                    snprintf(path, sizeof path, "%s:%s", tpb, tnb);
                    CFStringRef pth = f96_cstr(path);
                    CFStringRef nsS = f96_cstr(tns), pxS = f96_cstr(tpb), nmS = f96_cstr(tnb);
                    CGImageMetadataTagRef newTag = CGImageMetadataTagCreate(nsS, pxS, nmS, CGImageMetadataTagGetType(t), value);
                    if (pth && newTag) CGImageMetadataSetTagWithPath(out, NULL, pth, newTag);
                    if (newTag) CFRelease(newTag);
                    if (nsS) CFRelease(nsS); if (pxS) CFRelease(pxS); if (nmS) CFRelease(nmS);
                    if (pth) CFRelease(pth);
                }
            } else if (value) {
                const char *tpb = pb, *tnb = nb, *tns = NULL;
                if (!strcmp(pb, "tiff") && !strcmp(nb, "Software")) { tpb = "xmp"; tnb = "CreatorTool"; tns = "http://ns.adobe.com/xap/1.0/"; }
                else if (!strcmp(pb, "tiff") && !strcmp(nb, "Artist")) { tpb = "dc"; tnb = "creator"; tns = "http://purl.org/dc/elements/1.1/"; }
                else if (!strcmp(pb, "tiff") && !strcmp(nb, "DateTime")) { tpb = "xmp"; tnb = "ModifyDate"; tns = "http://ns.adobe.com/xap/1.0/"; }
                char path[256];
                snprintf(path, sizeof path, "%s:%s", tpb, tnb);
                CFStringRef pth = f96_cstr(path);
                BOOL isArr = NO, exists = NO;
                if (pth) {
                    CGImageMetadataTagRef ex = CGImageMetadataCopyTagWithPath(out, NULL, pth);
                    if (ex) {
                        exists = YES;
                        CFTypeRef ev = CGImageMetadataTagCopyValue(ex);
                        if (ev && CFGetTypeID(ev) == CFArrayGetTypeID()) isArr = YES;
                        if (ev) CFRelease(ev);
                        CFRelease(ex);
                    }
                }
                if (!(exists && isArr)) {
                    CGImageMetadataTagRef useTag = t, newTag = NULL;
                    if (tns) {
                        CFStringRef nsS = f96_cstr(tns), pxS = f96_cstr(tpb), nmS = f96_cstr(tnb);
                        newTag = CGImageMetadataTagCreate(nsS, pxS, nmS, CGImageMetadataTagGetType(t), value);
                        if (newTag) useTag = newTag;
                        if (nsS) CFRelease(nsS); if (pxS) CFRelease(pxS); if (nmS) CFRelease(nmS);
                    }
                    if (pth) CGImageMetadataSetTagWithPath(out, NULL, pth, useTag);
                    if (newTag) CFRelease(newTag);
                }
                if (pth) CFRelease(pth);
            }
            if (prefix) CFRelease(prefix);
            if (name) CFRelease(name);
            if (value) CFRelease(value);
        }
        CFRelease(tags);
    }
    if (dropGPS) f96_remove_gps_tags(out);
    return out;
}

typedef struct {
    BOOL hasOpts, hasMd, merge, exclXMP, exclGPS, hasDT, hasOrient;
    char dtStr[32];
    int orient;
} f96copyopts;

static BOOL f96_dt_valid(int Y, int Mo, int D, int h, int mi, int se, char outStr[32])
{
    if (Mo < 1 || Mo > 12 || D < 1 || D > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || se < 0 || se > 59) return NO;
    snprintf(outStr, 32, "%04d:%02d:%02d %02d:%02d:%02d", Y, Mo, D, h, mi, se);
    return YES;
}
static BOOL f96_parse_dt(const char *s, char outStr[32])
{
    int Y, Mo, D, h = 0, mi = 0, se = 0, n = 0;
    if (sscanf(s, "%4d:%2d:%2d %2d:%2d:%2d%n", &Y, &Mo, &D, &h, &mi, &se, &n) == 6) {
        const char *r = s + n; if (*r == 'Z') r++;
        return *r == 0 && f96_dt_valid(Y, Mo, D, h, mi, se, outStr);
    }
    if (sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d%n", &Y, &Mo, &D, &h, &mi, &se, &n) == 6) {
        const char *r = s + n;
        if (*r == 'Z') r++;
        else if (*r == '+' || *r == '-') { r++; int a, b; if (sscanf(r, "%2d:%2d", &a, &b) == 2) r += 5; }
        return *r == 0 && f96_dt_valid(Y, Mo, D, h, mi, se, outStr);
    }
    if (sscanf(s, "%4d:%2d:%2d%n", &Y, &Mo, &D, &n) == 3 && s[n] == 0)
        return f96_dt_valid(Y, Mo, D, 0, 0, 0, outStr);
    if (sscanf(s, "%4d-%2d-%2d%n", &Y, &Mo, &D, &n) == 3 && s[n] == 0)
        return f96_dt_valid(Y, Mo, D, 0, 0, 0, outStr);
    return NO;
}
/* Returns 0 ok, else CGImageMetadata error code (1/2/3). */
static int f96_parse_copy_options(CFDictionaryRef options, f96copyopts *co)
{
    memset(co, 0, sizeof *co);
    if (!options) return 0;
    co->hasOpts = YES;
    CFTypeID mdType = CGImageMetadataGetTypeID();
    CFIndex n = CFDictionaryGetCount(options);
    CFTypeRef *keys = malloc(sizeof(CFTypeRef) * (n ? n : 1));
    CFTypeRef *vals = malloc(sizeof(CFTypeRef) * (n ? n : 1));
    CFDictionaryGetKeysAndValues(options, keys, vals);
    int err = 0;
    for (CFIndex i = 0; i < n && !err; i++) {
        CFStringRef k = (CFStringRef)keys[i];
        CFTypeRef v = vals[i];
        if (CFEqual(k, kCGImageDestinationMetadata)) {
            if (!v || CFGetTypeID(v) != mdType) err = kCGImageMetadataErrorBadArgument;
            else co->hasMd = YES;
        } else if (CFEqual(k, kCGImageDestinationMergeMetadata)) {
            if (v == kCFBooleanTrue) co->merge = YES;
            else if (v != kCFBooleanFalse) err = kCGImageMetadataErrorBadArgument;
        } else if (CFEqual(k, kCGImageMetadataShouldExcludeXMP)) {
            if (v == kCFBooleanTrue) co->exclXMP = YES;
        } else if (CFEqual(k, kCGImageMetadataShouldExcludeGPS)) {
            if (v == kCFBooleanTrue) co->exclGPS = YES;
        } else if (CFEqual(k, kCGImageDestinationDateTime)) {
            char buf[128];
            if (v && CFGetTypeID(v) == CFStringGetTypeID() && CFStringGetCString((CFStringRef)v, buf, sizeof buf, kCFStringEncodingUTF8) && f96_parse_dt(buf, co->dtStr)) co->hasDT = YES;
            else if (v && CFGetTypeID(v) == CFDateGetTypeID()) {
                time_t t = (time_t)(CFDateGetAbsoluteTime((CFDateRef)v) + kCFAbsoluteTimeIntervalSince1970);
                struct tm tmv;
                if (localtime_r(&t, &tmv)) { strftime(co->dtStr, sizeof co->dtStr, "%Y:%m:%d %H:%M:%S", &tmv); co->hasDT = YES; }
                else err = kCGImageMetadataErrorBadArgument;
            } else err = kCGImageMetadataErrorBadArgument;
        } else if (CFEqual(k, kCGImageDestinationOrientation)) {
            long ov = -1;
            if (v && CFGetTypeID(v) == CFNumberGetTypeID()) {
                double dv = 0;
                if (CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &dv)) ov = (long)dv;
            } else if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
                char buf[64];
                if (CFStringGetCString((CFStringRef)v, buf, sizeof buf, kCFStringEncodingUTF8)) {
                    char *end = NULL;
                    long parsed = strtol(buf, &end, 10);
                    if (end && *end == 0 && end != buf) ov = parsed;
                }
            }
            if (ov >= 1 && ov <= 8) { co->hasOrient = YES; co->orient = (int)ov; }
            else err = kCGImageMetadataErrorBadArgument;
        } else err = kCGImageMetadataErrorBadArgument;
    }
    free(keys); free(vals);
    if (err) return err;
    if (co->hasMd && (co->hasDT || co->hasOrient)) return kCGImageMetadataErrorConflictingArguments;
    if ((co->hasDT || co->hasOrient) && co->exclGPS) return kCGImageMetadataErrorConflictingArguments;
    if (co->merge && !co->hasMd) return kCGImageMetadataErrorBadArgument;
    if (co->hasOpts && !co->hasMd && !co->exclXMP && !co->exclGPS && !co->hasDT && !co->hasOrient)
        return kCGImageMetadataErrorBadArgument;
    return 0;
}

static void f96_copy_error(CFErrorRef *err, int code)
{
    if (!err) return;
    CFStringRef desc = CFStringCreateWithCString(NULL, "The operation couldn\xE2\x80\x99t be completed. (kCFErrorDomainCGImageMetadata error -50)", kCFStringEncodingUTF8);
    CFStringRef keys[1] = { kCFErrorDescriptionKey };
    CFTypeRef vals[1] = { desc };
    CFDictionaryRef info = CFDictionaryCreate(NULL, (const void **)keys, (const void **)vals, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    *err = CFErrorCreate(NULL, kCFErrorDomainCGImageMetadata, code, info);
    if (info) CFRelease(info);
    if (desc) CFRelease(desc);
}

/* In-place TIFF file patch (IFD0 entries only); NULL when a required
   edit cannot be applied same-length. Metadata string patches are
   best-effort (applied only when the existing entry has the same length). */
static CFMutableDataRef f96_tiff_file_patch(CFDataRef raw, int orient, const char *dtStr, CGImageMetadataRef mdObj)
{
    const unsigned char *p = (const unsigned char *)CFDataGetBytePtr(raw);
    CFIndex len = CFDataGetLength(raw);
    if (len < 8) return NULL;
    int le;
    if (p[0] == 'I' && p[1] == 'I') le = 1;
    else if (p[0] == 'M' && p[1] == 'M') le = 0;
    else return NULL;
    if (f96_rd16(p + 2, le) != 42) return NULL;
    uint32_t ifd0Off = f96_rd32(p + 4, le);
    if (ifd0Off + 2 > (uint32_t)len) return NULL;
    uint16_t cnt = f96_rd16(p + ifd0Off, le);
    if (ifd0Off + 2 + (uint32_t)cnt * 12 + 4 > (uint32_t)len) return NULL;
    typedef struct { uint16_t tag; unsigned char buf[64]; uint32_t dlen; uint16_t type; BOOL required; } tpatch;
    tpatch patches[16];
    int np = 0;
    if (orient > 0 && np < 16) {
        patches[np].tag = 0x0112; patches[np].type = 3; patches[np].dlen = 2; patches[np].required = YES;
        f96_wr16(patches[np].buf, (uint16_t)orient, le); np++;
    }
    if (dtStr && np < 16) {
        patches[np].tag = 0x0132; patches[np].type = 2; patches[np].dlen = (uint32_t)strlen(dtStr) + 1; patches[np].required = YES;
        memcpy(patches[np].buf, dtStr, patches[np].dlen); np++;
    }
    if (mdObj) {
        static const struct { const char *name; uint16_t tag; } map2[] = {
            {"Software", 0x0131}, {"Artist", 0x013B}, {"Make", 0x010F}, {"Model", 0x0110},
            {"Copyright", 0x8298}, {"ImageDescription", 0x010E}, {"DateTime", 0x0132}, {NULL, 0}};
        CFArrayRef tags = CGImageMetadataCopyTags(mdObj);
        if (tags) {
            for (CFIndex i = 0; i < CFArrayGetCount(tags) && np < 16; i++) {
                CGImageMetadataTagRef tg = (CGImageMetadataTagRef)CFArrayGetValueAtIndex(tags, i);
                CFStringRef px = CGImageMetadataTagCopyPrefix(tg), nm = CGImageMetadataTagCopyName(tg);
                CFTypeRef vv = CGImageMetadataTagCopyValue(tg);
                char pb[64] = "", nb[128] = "";
                if (px) CFStringGetCString(px, pb, sizeof pb, kCFStringEncodingUTF8);
                if (nm) CFStringGetCString(nm, nb, sizeof nb, kCFStringEncodingUTF8);
                if (!strcmp(pb, "tiff") && vv && CFGetTypeID(vv) == CFStringGetTypeID()) {
                    for (int m = 0; map2[m].name; m++) if (!strcmp(nb, map2[m].name)) {
                        char vb[64] = "";
                        CFStringGetCString((CFStringRef)vv, vb, sizeof vb, kCFStringEncodingUTF8);
                        patches[np].tag = map2[m].tag; patches[np].type = 2;
                        patches[np].dlen = (uint32_t)strlen(vb) + 1; patches[np].required = NO;
                        if (patches[np].dlen <= sizeof patches[np].buf) { memcpy(patches[np].buf, vb, patches[np].dlen); np++; }
                        break;
                    }
                }
                if (px) CFRelease(px); if (nm) CFRelease(nm); if (vv) CFRelease(vv);
            }
            CFRelease(tags);
        }
    }
    CFMutableDataRef out = CFDataCreateMutable(NULL, len);
    CFDataAppendBytes(out, p, len);
    unsigned char *op = (unsigned char *)CFDataGetMutableBytePtr(out);
    for (int i = 0; i < np; i++) {
        BOOL found = NO;
        for (int j = 0; j < cnt; j++) {
            const unsigned char *e = p + ifd0Off + 2 + j * 12;
            if (f96_rd16(e, le) != patches[i].tag) continue;
            uint16_t type = f96_rd16(e + 2, le);
            uint32_t count = f96_rd32(e + 4, le);
            if (type != patches[i].type || count * f96_typesize(type) != patches[i].dlen) continue;
            uint32_t voff = (patches[i].dlen <= 4) ? (ifd0Off + 2 + j * 12 + 8) : f96_rd32(e + 8, le);
            if (voff + patches[i].dlen > (uint32_t)len) continue;
            memcpy(op + voff, patches[i].buf, patches[i].dlen);
            found = YES;
            break;
        }
        if (!found && patches[i].required) { CFRelease(out); return NULL; }
    }
    return out;
}

static CFDataRef f96_source_raw(CGImageSourceRef source)
{
    id sw = (id)source;
    if (!sw || ![sw respondsToSelector:@selector(f84RawData)]) return NULL;
    typedef CFDataRef (*f96RawFn)(id, SEL);
    return ((f96RawFn)[sw methodForSelector:@selector(f84RawData)])(sw, @selector(f84RawData));
}


bool CGImageDestinationCopyImageSource(CGImageDestinationRef dst, CGImageSourceRef source, CFDictionaryRef options, CFErrorRef *err)
{
    if (err) *err = NULL;
    if (!dst || !source) return false;
    BOOL isWrapper = dest_is_wrapper(dst);
    _F29ImageDestination *w = isWrapper ? (_F29ImageDestination *)dst : NULL;
    /* Host probe: a copy after finalize still appends; a JPEG destination
       declared for more than one image fails the copy (other formats copy
       fine with count 2). */
    if (w && w->_mode == F29MODE_JPEG && w->_declaredCount > 1) return false;
    CFStringRef dstUti = w ? w->_uti : NULL;
    {
        /* Non-wrapper (Onyx2D) destinations: recover the UTI via source type
           matching below only applies to wrappers; Onyx2D dests are created
           for listed types and report types through the source compare. */
    }
    CFStringRef stype = CGImageSourceGetType(source);
    if (w) {
        if (!stype || !dstUti || !CFEqual(stype, dstUti)) {
            if (err) {
                CFStringRef desc = CFStringCreateWithCString(NULL,
                    "The operation couldn\xE2\x80\x99t be completed. (OSStatus error -50 - image destination UTType does not match image source UTType)",
                    kCFStringEncodingUTF8);
                CFStringRef keys[1] = { kCFErrorDescriptionKey };
                CFTypeRef vals[1] = { desc };
                CFDictionaryRef info = CFDictionaryCreate(NULL, (const void **)keys, (const void **)vals, 1,
                                                          &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                *err = CFErrorCreate(NULL, CFSTR("NSOSStatusErrorDomain"), -50, info);
                CFRelease(info);
                CFRelease(desc);
            }
            return false;
        }
    }
    f96copyopts co;
    int perr = f96_parse_copy_options(options, &co);
    if (perr) { f96_copy_error(err, perr); return false; }
    BOOL isGIF = stype && CFEqual(stype, CFSTR("com.compuserve.gif"));
    if (co.hasOpts && isGIF) { f96_copy_error(err, kCGImageMetadataErrorUnsupportedFormat); return false; }
    if (!isWrapper) {
        /* Onyx2D destination (e.g. TIFF): transcode with adjusted properties. */
        if (!dstUti && stype && CFEqual(stype, CFSTR("public.tiff"))) dstUti = CFSTR("public.tiff");
        CGImageRef img = CGImageSourceCreateImageAtIndex(source, 0, NULL);
        if (!img) return false;
        CFMutableDictionaryRef props = NULL;
        CFDictionaryRef sp = CGImageSourceCopyPropertiesAtIndex(source, 0, NULL);
        if (sp) { props = [(NSDictionary *)sp mutableCopy]; CFRelease(sp); }
        if (!props) props = [[NSMutableDictionary alloc] init];
        if (co.hasMd) {
            f84exifextra extra;
            int mo = f84_extra_from_metadata((CGImageMetadataRef)CFDictionaryGetValue(options, kCGImageDestinationMetadata), &extra);
            (void)mo;
            if (!co.merge) {
                CFMutableDictionaryRef td = [[NSMutableDictionary alloc] init];
                CGImageMetadataRef md = (CGImageMetadataRef)CFDictionaryGetValue(options, kCGImageDestinationMetadata);
                CFArrayRef tags = md ? CGImageMetadataCopyTags(md) : NULL;
                if (tags) {
                    for (CFIndex i = 0; i < CFArrayGetCount(tags); i++) {
                        CGImageMetadataTagRef tg = (CGImageMetadataTagRef)CFArrayGetValueAtIndex(tags, i);
                        CFStringRef px = CGImageMetadataTagCopyPrefix(tg), nm = CGImageMetadataTagCopyName(tg);
                        CFTypeRef vv = CGImageMetadataTagCopyValue(tg);
                        char pb[64] = "", nb[128] = "";
                        if (px) CFStringGetCString(px, pb, sizeof pb, kCFStringEncodingUTF8);
                        if (nm) CFStringGetCString(nm, nb, sizeof nb, kCFStringEncodingUTF8);
                        if (!strcmp(pb, "tiff") && vv && CFGetTypeID(vv) == CFStringGetTypeID()) {
                            char vb[256] = "";
                            CFStringGetCString((CFStringRef)vv, vb, sizeof vb, kCFStringEncodingUTF8);
                            NSString *key = [NSString stringWithUTF8String:nb];
                            if (!strcmp(nb, "Orientation")) [td setObject:[NSNumber numberWithInt:atoi(vb)] forKey:key];
                            else [td setObject:[NSString stringWithUTF8String:vb] forKey:key];
                        }
                        if (px) CFRelease(px); if (nm) CFRelease(nm); if (vv) CFRelease(vv);
                    }
                    CFRelease(tags);
                }
                [props removeObjectForKey:@"{Exif}"];
                [props removeObjectForKey:@"{GPS}"];
                [props removeObjectForKey:@"{IPTC}"];
                [props removeObjectForKey:@"{JFIF}"];
                [props setObject:td forKey:@"{TIFF}"];
                [td release];
            }
        }
        if (co.hasOrient || co.hasDT) {
            NSMutableDictionary *td = [[(NSDictionary *)[props objectForKey:@"{TIFF}"] mutableCopy] autorelease];
            if (!td) td = [NSMutableDictionary dictionary];
            if (co.hasOrient) [td setObject:[NSNumber numberWithInt:co.orient] forKey:@"Orientation"];
            if (co.hasDT) [td setObject:[NSString stringWithUTF8String:co.dtStr] forKey:@"DateTime"];
            [props setObject:td forKey:@"{TIFF}"];
            if (co.hasDT) {
                NSMutableDictionary *ed = [[(NSDictionary *)[props objectForKey:@"{Exif}"] mutableCopy] autorelease];
                if (!ed) ed = [NSMutableDictionary dictionary];
                [ed setObject:[NSString stringWithUTF8String:co.dtStr] forKey:@"DateTimeOriginal"];
                [props setObject:ed forKey:@"{Exif}"];
            }
        }
        if (co.exclGPS) { [props removeObjectForKey:@"{GPS}"]; }
        O2ImageDestinationAddImage((O2ImageDestinationRef)dst, (O2ImageRef)img, (CFDictionaryRef)props);
        CGImageRelease(img);
        [props release];
        return O2ImageDestinationFinalize((O2ImageDestinationRef)dst) ? true : false;
    }
    /* Wrapper destinations (JPEG/PNG/GIF). */
    CFDataRef raw = f96_source_raw(source);
    BOOL haveRaw = raw && CFDataGetLength(raw) > 0;
    BOOL ok = false;
    if (!co.hasOpts) {
        /* host copies the encoded data verbatim */
        if (!haveRaw) { EDEN_UNIMPL_LOG("ImageIO", CGImageDestinationCopyImageSource); if (raw) CFRelease(raw); return false; }
        w->_finalized = YES;
        if (!w->_added) w->_added = 1;
        ok = [w sinkPut:(CFMutableDataRef)raw];
        if (raw) CFRelease(raw);
        if (w->_file) { fclose(w->_file); w->_file = NULL; }
        return ok ? true : false;
    }
    CGImageMetadataRef mdObj = co.hasMd ? (CGImageMetadataRef)CFDictionaryGetValue(options, kCGImageDestinationMetadata) : NULL;
    if (w->_mode == F29MODE_JPEG) {
        if (co.hasMd && !co.merge) {
            if (co.exclXMP) {
                CGImageRef img = CGImageSourceCreateImageAtIndex(source, 0, NULL);
                if (!img) { if (raw) CFRelease(raw); return false; }
                dest_add_image_meta(w, img, NULL, NULL, 0);
                CGImageRelease(img);
                if (raw) CFRelease(raw);
                return CGImageDestinationFinalize(dst);
            }
            CGImageRef img = CGImageSourceCreateImageAtIndex(source, 0, NULL);
            if (!img) { if (raw) CFRelease(raw); return false; }
            f84exifextra extra;
            int orient = f84_extra_from_metadata(mdObj, &extra);
            {
                CFDictionaryRef sp = CGImageSourceCopyPropertiesAtIndex(source, 0, NULL);
                CFDictionaryRef jd = sp ? (CFDictionaryRef)CFDictionaryGetValue(sp, CFSTR("{JFIF}")) : NULL;
                if (jd) {
                    CFNumberRef jx = (CFNumberRef)CFDictionaryGetValue(jd, CFSTR("XDensity"));
                    CFNumberRef jy = (CFNumberRef)CFDictionaryGetValue(jd, CFSTR("YDensity"));
                    CFNumberRef ju = (CFNumberRef)CFDictionaryGetValue(jd, CFSTR("DensityUnit"));
                    if (jx && jy) {
                        CFNumberGetValue(jx, kCFNumberIntType, &extra.jfifX);
                        CFNumberGetValue(jy, kCFNumberIntType, &extra.jfifY);
                        extra.jfifUnit = 0;
                        if (ju) CFNumberGetValue(ju, kCFNumberIntType, &extra.jfifUnit);
                        extra.hasJFIF = YES;
                    }
                }
                if (sp) CFRelease(sp);
            }
            if (w->_jpegXMP) { CFRelease(w->_jpegXMP); w->_jpegXMP = NULL; }
            w->_jpegXMP = CGImageMetadataCreateXMPData(mdObj, NULL);
            dest_add_image_meta(w, img, NULL, &extra, orient);
            CGImageRelease(img);
            if (raw) CFRelease(raw);
            return CGImageDestinationFinalize(dst);
        }
        if (!haveRaw) { EDEN_UNIMPL_LOG("ImageIO", CGImageDestinationCopyImageSource); return false; }
        CFMutableDataRef out = NULL;
        if (co.hasMd && co.merge) {
            CGImageMetadataRef srcMd = CGImageSourceCopyMetadataAtIndex(source, 0, NULL);
            CGMutableImageMetadataRef merged = f96_merged_metadata(srcMd, mdObj, co.exclGPS, source);
            if (srcMd) CFRelease(srcMd);
            CFDataRef xmp = NULL;
            if (!co.exclXMP && merged) xmp = CGImageMetadataCreateXMPData(merged, NULL);
            f84exifextra extra;
            f84_extra_from_metadata(mdObj, &extra);
            const char *dto = (co.exclXMP || !extra.hasDTO) ? NULL : extra.dto;
            out = f96_jpeg_surgery(raw, 0, NULL, dto, co.exclGPS, co.exclXMP, xmp, co.exclXMP);
            if (xmp) CFRelease(xmp);
            if (merged) CFRelease(merged);
        } else if (co.exclXMP && !co.hasDT && !co.hasOrient) {
            /* strip everything: plain re-encode with no metadata */
            CGImageRef img = CGImageSourceCreateImageAtIndex(source, 0, NULL);
            if (!img) { if (raw) CFRelease(raw); return false; }
            dest_add_image_meta(w, img, NULL, NULL, 0);
            CGImageRelease(img);
            if (raw) CFRelease(raw);
            return CGImageDestinationFinalize(dst);
        } else if (co.exclGPS && !co.hasMd && !co.hasDT && !co.hasOrient && !co.exclXMP) {
            /* host: XMP-only rewrite without GPS */
            CGImageMetadataRef srcMd = CGImageSourceCopyMetadataAtIndex(source, 0, NULL);
            CGMutableImageMetadataRef stripped = srcMd ? CGImageMetadataCreateMutableCopy(srcMd) : NULL;
            if (srcMd) CFRelease(srcMd);
            if (stripped) f96_remove_gps_tags(stripped);
            w->_jpegXMP = stripped ? CGImageMetadataCreateXMPData(stripped, NULL) : NULL;
            if (stripped) CFRelease(stripped);
            CGImageRef img = CGImageSourceCreateImageAtIndex(source, 0, NULL);
            if (!img) { if (raw) CFRelease(raw); if (w->_jpegXMP) { CFRelease(w->_jpegXMP); w->_jpegXMP = NULL; } return false; }
            f84exifextra noextra; memset(&noextra, 0, sizeof noextra);
            dest_add_image_meta(w, img, NULL, &noextra, 0);
            CGImageRelease(img);
            if (raw) CFRelease(raw);
            return CGImageDestinationFinalize(dst);
        } else {
            out = f96_jpeg_surgery(raw, co.hasOrient ? co.orient : 0, (co.hasDT && !co.hasOrient) ? co.dtStr : NULL, (co.hasDT && !co.hasOrient) ? co.dtStr : NULL, co.exclGPS, co.exclXMP, NULL, NO); /* host: Orientation wins over DateTime */
        }
        if (!out) { EDEN_UNIMPL_LOG("ImageIO", CGImageDestinationCopyImageSource); if (raw) CFRelease(raw); return false; }
        w->_finalized = YES;
        if (!w->_added) w->_added = 1;
        ok = [w sinkPut:out];
        CFRelease(out);
        if (w->_file) { fclose(w->_file); w->_file = NULL; }
        if (raw) CFRelease(raw);
        return ok ? true : false;
    }
    if (w->_mode == F29MODE_TIFF) {
        if (!haveRaw) { EDEN_UNIMPL_LOG("ImageIO", CGImageDestinationCopyImageSource); return false; }
        CFMutableDataRef out = f96_tiff_file_patch(raw, co.hasOrient ? co.orient : 0, (co.hasDT && !co.hasOrient) ? co.dtStr : NULL, (co.hasMd && !co.merge) ? mdObj : NULL);
        if (raw) CFRelease(raw);
        if (!out) {
            CGImageRef img = CGImageSourceCreateImageAtIndex(source, 0, NULL);
            if (!img) return false;
            CFDictionaryRef sp = CGImageSourceCopyPropertiesAtIndex(source, 0, NULL);
            CFMutableDictionaryRef props = sp ? [(NSDictionary *)sp mutableCopy] : [[NSMutableDictionary alloc] init];
            if (sp) CFRelease(sp);
            if (co.hasOrient || co.hasDT) {
                NSMutableDictionary *td = [[(NSDictionary *)[props objectForKey:@"{TIFF}"] mutableCopy] autorelease];
                if (!td) td = [NSMutableDictionary dictionary];
                if (co.hasOrient) [td setObject:[NSNumber numberWithInt:co.orient] forKey:@"Orientation"];
                if (co.hasDT && !co.hasOrient) [td setObject:[NSString stringWithUTF8String:co.dtStr] forKey:@"DateTime"];
                [props setObject:td forKey:@"{TIFF}"];
            }
            if (co.exclGPS) [props removeObjectForKey:@"{GPS}"];
            dest_add_image_meta(w, img, (CFDictionaryRef)props, NULL, co.hasOrient ? co.orient : 0);
            CGImageRelease(img);
            [props release];
            return CGImageDestinationFinalize(dst);
        }
        w->_finalized = YES;
        if (!w->_added) w->_added = 1;
        ok = [w sinkPut:out];
        CFRelease(out);
        if (w->_file) { fclose(w->_file); w->_file = NULL; }
        return ok ? true : false;
    }
    if (w->_mode == F29MODE_PNG) {
        if (!haveRaw) { EDEN_UNIMPL_LOG("ImageIO", CGImageDestinationCopyImageSource); return false; }
        CFMutableDataRef out = f96_png_surgery(raw, co.hasOrient ? co.orient : 0, co.exclGPS, co.exclXMP, co.hasMd);
        if (raw) CFRelease(raw);
        if (!out) { EDEN_UNIMPL_LOG("ImageIO", CGImageDestinationCopyImageSource); return false; }
        w->_finalized = YES;
        if (!w->_added) w->_added = 1;
        ok = [w sinkPut:out];
        CFRelease(out);
        if (w->_file) { fclose(w->_file); w->_file = NULL; }
        return ok ? true : false;
    }
    if (raw) CFRelease(raw);
    EDEN_UNIMPL_LOG("ImageIO", CGImageDestinationCopyImageSource);
    return false;
}

void CGImageDestinationAddAuxiliaryDataInfo(CGImageDestinationRef dst, CFStringRef auxiliaryImageDataType, CFDictionaryRef auxiliaryDataInfoDictionary)
{
    (void)dst; (void)auxiliaryImageDataType; (void)auxiliaryDataInfoDictionary;
    /* Host accepts and ignores auxiliary data for the formats handled
       here (verified: PNG output identical with/without depth info). */
}

CFArrayRef CGImageDestinationCopyImageFormats(void)
{
    return CGImageDestinationCopyTypeIdentifiers();
}

