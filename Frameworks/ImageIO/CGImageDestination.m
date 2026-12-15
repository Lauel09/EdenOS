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

/* Build the eXIf TIFF payload. Layout matches the host encoder:
   header, IFD0, rationals (DPI only), EXIF IFD. */
static void build_exif(CFMutableDataRef out, uint32_t w, uint32_t h,
                       uint32_t dpiX, uint32_t dpiY, BOOL colorSpaceTag, int orientation)
{
    BOOL hasDPI = dpiX > 0;
    BOOL hasOrient = orientation > 1;
    uint32_t n0 = (hasDPI ? 4 : 1) + (hasOrient ? 1 : 0);
    uint32_t n1 = colorSpaceTag ? 3 : 2;
    uint32_t ratOff = 8 + 2 + 12 * n0 + 4;
    uint32_t exifOff = ratOff + (hasDPI ? 16 : 0);
    unsigned char hdr[8] = {'M','M',0,42,0,0,0,8};
    buf_append(out, hdr, 8);
    unsigned char ent[12];
    #define ENT(tag, type, cnt, val) do { \
        ent[0]=(tag)>>8; ent[1]=(tag); ent[2]=(type)>>8; ent[3]=(type); \
        put32be(ent+4,(cnt)); put32be(ent+8,(val)); buf_append(out, ent, 12); } while (0)
    unsigned char cntb[2] = {(unsigned char)(n0 >> 8), (unsigned char)n0};
    buf_append(out, cntb, 2);
    if (hasOrient) ENT(0x0112, 3, 1, ((uint32_t)orientation) << 16);
    if (hasDPI) {
        ENT(0x011A, 5, 1, ratOff);
        ENT(0x011B, 5, 1, ratOff + 8);
        ENT(0x0128, 3, 1, 2 << 16);
    }
    ENT(0x8769, 4, 1, exifOff);
    unsigned char next[4] = {0,0,0,0};
    buf_append(out, next, 4);
    if (hasDPI) {
        unsigned char rat[8];
        put32be(rat, dpiX); put32be(rat + 4, 1); buf_append(out, rat, 8);
        put32be(rat, dpiY); put32be(rat + 4, 1); buf_append(out, rat, 8);
    }
    unsigned char cnt1[2] = {(unsigned char)(n1 >> 8), (unsigned char)n1};
    buf_append(out, cnt1, 2);
    if (colorSpaceTag) {
        unsigned char cs[12] = {0xA0,0x01, 0,3, 0,0,0,1, 0,1,0,0};
        buf_append(out, cs, 12);
    }
    ENT(0xA002, 4, 1, w);
    ENT(0xA003, 4, 1, h);
    buf_append(out, next, 4);
    #undef ENT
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

static BOOL write_png(CFMutableDataRef out, const pixdata *im, uint32_t dpiXpts, uint32_t dpiYpts, BOOL sRGB, int orientation)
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
    if (im->ctype == 2 || im->ctype == 6) {
        unsigned char srgb = 0;
        append_chunk(out, "sRGB", &srgb, 1);
    }
    {
        CFMutableDataRef exif = CFDataCreateMutable(NULL, 0);
        build_exif(exif, im->w, im->h, dpiXpts, dpiYpts, sRGB, orientation);
        append_chunk(out, "eXIf", CFDataGetBytePtr(exif), (uint32_t)CFDataGetLength(exif));
        CFRelease(exif);
    }
    if (dpiX > 0) {
        unsigned char phys[9];
        put32be(phys, dpiX); put32be(phys + 4, dpiY); phys[8] = 1;
        append_chunk(out, "pHYs", phys, 9);
    }
    /* filter rows (MSAD heuristic, ties keep the lower filter number) */
    int bpp = (im->ctype == 0 ? 1 : im->ctype == 4 ? 2 : im->ctype == 2 ? 3 : im->ctype == 3 ? 1 : 4) * (im->depth == 16 ? 2 : 1);
    size_t streamLen = (size_t)im->h * (im->stride + 1);
    unsigned char *stream = malloc(streamLen);
    unsigned char *cand = malloc(im->stride);
    unsigned char *prevZero = calloc(im->stride, 1);
    if (!stream || !cand || !prevZero) { free(stream); free(cand); free(prevZero); return NO; }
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
    /* zlib level 1, window bits sized to the filtered stream (host rule) */
    int wbits = 8;
    while (wbits < 15 && ((size_t)1 << wbits) < streamLen) wbits++;
    int deflateBits = wbits < 9 ? 9 : wbits;
    z_stream zs; memset(&zs, 0, sizeof zs);
    if (deflateInit2(&zs, 1, Z_DEFLATED, deflateBits, 8, Z_DEFAULT_STRATEGY) != Z_OK) { free(stream); return NO; }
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
    if (wbits == 8 && CFDataGetLength(idat) >= 2) {
        /* host header for the 8-bit window: 08 1d (stock zlib writes 18 19) */
        unsigned char *ib = (unsigned char *)CFDataGetBytePtr(idat);
        int rem = (0x08 << 8) % 31;
        ib[0] = 0x08;
        ib[1] = (unsigned char)(rem ? 31 - rem : 0);
    }
    append_chunk(out, "IDAT", CFDataGetBytePtr(idat), (uint32_t)CFDataGetLength(idat));
    CFRelease(idat);
    append_chunk(out, "IEND", NULL, 0);
    return YES;
}

/* ---------- GIF writing ---------- */
typedef struct { unsigned char *rgba; uint32_t w, h; } gifframe;

static uint32_t gif_index(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
{
    if (a < 128) return 0;
    return ((r >> 5) << 5) | ((g >> 5) << 2) | (b >> 6);
}

static BOOL write_gif(CFMutableDataRef out, gifframe *frames, int nframes)
{
    static const unsigned char hdr[6] = {'G','I','F','8','7','a'};
    buf_append(out, hdr, 6);
    unsigned char lsd[7];
    lsd[0] = frames[0].w & 0xFF; lsd[1] = frames[0].w >> 8;
    lsd[2] = frames[0].h & 0xFF; lsd[3] = frames[0].h >> 8;
    lsd[4] = 0xF7; lsd[5] = 0; lsd[6] = 0;
    buf_append(out, lsd, 7);
    for (int i = 0; i < 256; i++) {
        unsigned char rgb[3] = {
            (unsigned char)lround(((i >> 5) & 7) * 255.0 / 7.0),
            (unsigned char)lround(((i >> 2) & 7) * 255.0 / 7.0),
            (unsigned char)lround((i & 3) * 255.0 / 3.0)
        };
        buf_append(out, rgb, 3);
    }
    for (int f = 0; f < nframes; f++) {
        /* Graphic Control Extension: delay 10cs, transparent index 0 */
        unsigned char gce[8] = {0x21, 0xF9, 4, 1, 0, 0, 0, 0};
        buf_append(out, gce, 8);
        unsigned char desc[10] = {0x2C, 0,0, 0,0,
            (unsigned char)(frames[f].w & 0xFF), (unsigned char)(frames[f].w >> 8),
            (unsigned char)(frames[f].h & 0xFF), (unsigned char)(frames[f].h >> 8), 0};
        buf_append(out, desc, 10);
        unsigned char mincode = 8;
        buf_append(out, &mincode, 1);
        /* clear-code-separated literals at fixed 9-bit width */
        CFMutableDataRef packedData = CFDataCreateMutable(NULL, 0);
        uint32_t bitbuf = 0; int bitcount = 0;
        #define EMIT(code_) do { \
            bitbuf |= (uint32_t)(code_) << bitcount; bitcount += 9; \
            while (bitcount >= 8) { unsigned char byte_ = (unsigned char)bitbuf; buf_append(packedData, &byte_, 1); bitbuf >>= 8; bitcount -= 8; } \
        } while (0)
        EMIT(256);
        for (uint32_t i = 0; i < frames[f].w * frames[f].h; i++) {
            const unsigned char *px = frames[f].rgba + i * 4;
            EMIT(gif_index(px[0], px[1], px[2], px[3]));
            EMIT(256);
        }
        EMIT(257);
        if (bitcount > 0) { unsigned char byte_ = (unsigned char)bitbuf; buf_append(packedData, &byte_, 1); }
        #undef EMIT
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
static BOOL transform_jpeg(CFMutableDataRef out, CFDataRef in, uint32_t imgW, uint32_t imgH, BOOL hasDPI, int orientation)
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
        build_exif(app1, sofW, sofH, 0, 0, NO, orientation);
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
    BOOL inserted = NO;
    buf_append(out, p, 2); /* SOI */
    CFIndex i = 2;
    while (i + 4 <= len) {
        if (p[i] != 0xFF) break;
        unsigned char m = p[i + 1];
        if (m == 0xDA) { /* scan data: copy the rest verbatim */
            if (!inserted) { buf_append(out, CFDataGetBytePtr(app1), CFDataGetLength(app1)); inserted = YES; }
            buf_append(out, p + i, len - i);
            CFRelease(app1);
            return YES;
        }
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD8)) { buf_append(out, p + i, 2); i += 2; continue; }
        uint32_t sl = (p[i + 2] << 8) | p[i + 3];
        if (sl < 2 || i + 2 + sl > len) break;
        /* copy segment, patching JFIF density when no DPI was requested */
        if (m == 0xE0 && !hasDPI && sl >= 13 && !memcmp(p + i + 4, "JFIF\0", 5)) {
            CFMutableDataRef tmp = CFDataCreateMutable(NULL, 0);
            buf_append(tmp, p + i, sl + 2);
            unsigned char *tp = (unsigned char *)CFDataGetMutableBytePtr(tmp);
            /* APP0 payload offsets: "JFIF\0" ver(2) unit(1) xdens(2) ydens(2) */
            tp[4 + 5 + 2] = 0;
            tp[4 + 5 + 3] = 0; tp[4 + 5 + 4] = 72;
            tp[4 + 5 + 5] = 0; tp[4 + 5 + 6] = 72;
            buf_append(out, CFDataGetBytePtr(tmp), CFDataGetLength(tmp));
            CFRelease(tmp);
            if (!inserted) { buf_append(out, CFDataGetBytePtr(app1), CFDataGetLength(app1)); inserted = YES; }
        } else {
            buf_append(out, p + i, sl + 2);
            if (m == 0xE0 && !inserted) { buf_append(out, CFDataGetBytePtr(app1), CFDataGetLength(app1)); inserted = YES; }
        }
        i += 2 + sl;
    }
    if (!inserted && len > 2) buf_append(out, CFDataGetBytePtr(app1), CFDataGetLength(app1));
    if (i < len) buf_append(out, p + i, len - i);
    CFRelease(app1);
    return YES;
}

/* ---------- destination wrapper ---------- */
enum { F29SINK_DATA = 0, F29SINK_CONSUMER = 1, F29SINK_URL = 2 };
enum { F29MODE_PNG = 0, F29MODE_JPEG = 1, F29MODE_GIF = 2 };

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
    uint32_t _firstW, _firstH;
    CFDictionaryRef _setProps;
    BOOL _finalized;
    BOOL _jpegHasDPI;
    int _jpegOrientation;
    int _added;
}
- (BOOL)sinkPut:(CFMutableDataRef)data;
@end

@implementation _F29ImageDestination

- (void)dealloc
{
    if (_file) fclose(_file);
    if (_sink) CFRelease(_sink);
    if (_accum) CFRelease(_accum);
    if (_temp) CFRelease(_temp);
    [_jpegDest release];
    [_gifFramesData release];
    [_gifFramesDims release];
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
    } else if (mode == F29MODE_JPEG) {
        self->_temp = CFDataCreateMutable(NULL, 0);
        self->_jpegDest = O2ImageDestinationCreateWithData(self->_temp, uti, count, options);
    } else {
        self->_gifFramesData = [[NSMutableArray alloc] init];
        self->_gifFramesDims = [[NSMutableArray alloc] init];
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

static void dest_add_image(_F29ImageDestination *w, CGImageRef image, CFDictionaryRef props, BOOL fromSource)
{
    (void)fromSource;
    if (!w || !image) return;
    w->_added++;
    if (w->_mode == F29MODE_PNG) {
        pixdata pd;
        if (!extract_pixels(image, &pd)) return;
        double dpiXpts, dpiYpts;
        dpi_points_from_props(props, w, &dpiXpts, &dpiYpts);
        if (!w->_firstW) { w->_firstW = pd.w; w->_firstH = pd.h; }
        write_png(w->_accum, &pd, (uint32_t)lround(dpiXpts), (uint32_t)lround(dpiYpts), color_space_is_srgb(CGImageGetColorSpace(image)), orientation_from_props(props, w));
        pixdata_free(&pd);
    } else if (w->_mode == F29MODE_JPEG) {
        if (!w->_firstW) { w->_firstW = (uint32_t)CGImageGetWidth(image); w->_firstH = (uint32_t)CGImageGetHeight(image); }
        w->_jpegOrientation = orientation_from_props(props, w);
        if (w->_jpegDest) {
            double dpiXpts, dpiYpts;
            dpi_points_from_props(props, w, &dpiXpts, &dpiYpts);
            w->_jpegHasDPI = dpiXpts > 0;
            if (dpiXpts > 0) {
                NSMutableDictionary *m = props ? [(NSDictionary *)props mutableCopy] : [[NSMutableDictionary alloc] init];
                NSNumber *nv = [NSNumber numberWithDouble:dpiXpts];
                [m setObject:nv forKey:@"kCGImageDestinationDPI"];
                O2ImageDestinationAddImage(w->_jpegDest, (O2ImageRef)image, (CFDictionaryRef)m);
                [m release];
            } else {
                O2ImageDestinationAddImage(w->_jpegDest, (O2ImageRef)image, props);
            }
        }
    } else if (w->_mode == F29MODE_GIF) {
        pixdata pd;
        if (!extract_pixels(image, &pd)) return;
        /* convert to RGBA regardless of source colour type */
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
        CFRelease(rgba);
        pixdata_free(&pd);
    }
}

/* ---------- public API ---------- */
CGImageDestinationRef CGImageDestinationCreateWithData(CFMutableDataRef data, CFStringRef type, size_t imageCount, CFDictionaryRef options)
{
    if (!data || !uti_in_list(type)) return NULL;
    if (uti_is(type, "public.png")) return (CGImageDestinationRef)new_dest(F29MODE_PNG, F29SINK_DATA, data, NULL, type, imageCount, options);
    if (uti_is(type, "public.jpeg")) return (CGImageDestinationRef)new_dest(F29MODE_JPEG, F29SINK_DATA, data, NULL, type, imageCount, options);
    if (uti_is(type, "com.compuserve.gif")) return (CGImageDestinationRef)new_dest(F29MODE_GIF, F29SINK_DATA, data, NULL, type, imageCount, options);
    return (CGImageDestinationRef)O2ImageDestinationCreateWithData(data, type, imageCount, options);
}

CGImageDestinationRef CGImageDestinationCreateWithDataConsumer(CGDataConsumerRef consumer, CFStringRef type, size_t imageCount, CFDictionaryRef options)
{
    if (!consumer || !uti_in_list(type)) return NULL;
    if (uti_is(type, "public.png")) return (CGImageDestinationRef)new_dest(F29MODE_PNG, F29SINK_CONSUMER, consumer, NULL, type, imageCount, options);
    if (uti_is(type, "public.jpeg")) return (CGImageDestinationRef)new_dest(F29MODE_JPEG, F29SINK_CONSUMER, consumer, NULL, type, imageCount, options);
    if (uti_is(type, "com.compuserve.gif")) return (CGImageDestinationRef)new_dest(F29MODE_GIF, F29SINK_CONSUMER, consumer, NULL, type, imageCount, options);
    return (CGImageDestinationRef)O2ImageDestinationCreateWithDataConsumer((O2DataConsumerRef)consumer, type, imageCount, options);
}

CGImageDestinationRef CGImageDestinationCreateWithURL(CFURLRef url, CFStringRef type, size_t imageCount, CFDictionaryRef options)
{
    if (!url || !uti_in_list(type)) return NULL;
    if (uti_is(type, "public.png")) return (CGImageDestinationRef)new_dest(F29MODE_PNG, F29SINK_URL, NULL, url, type, imageCount, options);
    if (uti_is(type, "public.jpeg")) return (CGImageDestinationRef)new_dest(F29MODE_JPEG, F29SINK_URL, NULL, url, type, imageCount, options);
    if (uti_is(type, "com.compuserve.gif")) return (CGImageDestinationRef)new_dest(F29MODE_GIF, F29SINK_URL, NULL, url, type, imageCount, options);
    return (CGImageDestinationRef)O2ImageDestinationCreateWithURL(url, type, imageCount, options);
}

void CGImageDestinationSetProperties(CGImageDestinationRef dst, CFDictionaryRef properties)
{
    if (dest_is_wrapper(dst)) {
        _F29ImageDestination *w = (_F29ImageDestination *)dst;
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
    BOOL ok = (w->_added > 0);
    if (!ok) {
        /* Host probe: finalize of an empty destination returns false and writes nothing. */
    } else if (w->_mode == F29MODE_PNG) {
        ok = [w sinkPut:w->_accum];
    } else if (w->_mode == F29MODE_JPEG) {
        if (w->_jpegDest) O2ImageDestinationFinalize(w->_jpegDest);
        CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
        BOOL hasDPI = w->_jpegHasDPI;
        if (transform_jpeg(out, w->_temp, w->_firstW, w->_firstH, hasDPI, w->_jpegOrientation)) {
            ok = [w sinkPut:out];
        } else ok = NO;
        CFRelease(out);
    } else if (w->_mode == F29MODE_GIF) {
        int nf = (int)[w->_gifFramesData count];
        if (nf > 0) {
            gifframe *frames = calloc(nf, sizeof(gifframe));
            unsigned char **owned = calloc(nf, sizeof(unsigned char *));
            uint32_t canvasW = 0, canvasH = 0;
            for (int i = 0; i < nf; i++) {
                NSData *d = [w->_gifFramesData objectAtIndex:i];
                unsigned long long packed = [[w->_gifFramesDims objectAtIndex:i] unsignedLongLongValue];
                frames[i].w = (uint32_t)(packed >> 32);
                frames[i].h = (uint32_t)packed;
                frames[i].rgba = (unsigned char *)[d bytes];
                if (i == 0) { canvasW = frames[i].w; canvasH = frames[i].h; }
            }
            /* Host reports every frame at the logical-screen canvas size. */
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
            CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
            write_gif(out, frames, nf);
            ok = [w sinkPut:out];
            CFRelease(out);
            for (int i = 0; i < nf; i++) free(owned[i]);
            free(owned);
            free(frames);
        }
    }
    if (w->_file) { fclose(w->_file); w->_file = NULL; }
    return ok ? true : false;
}
