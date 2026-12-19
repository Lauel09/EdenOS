/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CGImageSourceICNS.m -- Apple .icns icon container parser and decoder.
 *
 * Reuses ImageIO's existing PNG decoder (CGImageSourceCreateWithData) for
 * PNG-backed icon chunks (icp4..icp6, ic07..ic14) and implements classic
 * PackBits RLE decoding for legacy RGB+mask pairs (is32+s8mk, il32+l8mk,
 * ih32+h8mk, it32+t8mk) and ARGB chunks (ic04, ic05).
 */

#import "CGImageSourceICNS.h"
#import <ImageIO/CGImageSource.h>
#import <ImageIO/CGImageProperties.h>
#import <CoreGraphics/CGImage.h>
#import <CoreGraphics/CGColorSpace.h>
#import <CoreGraphics/CGDataProvider.h>
#import <Foundation/Foundation.h>
#include <stdlib.h>
#include <string.h>

static inline uint32_t icns_be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
}

static inline uint32_t icns_fourcc(char a, char b, char c, char d)
{
    return ((uint32_t)(unsigned char)a << 24) |
           ((uint32_t)(unsigned char)b << 16) |
           ((uint32_t)(unsigned char)c << 8)  |
            (uint32_t)(unsigned char)d;
}

typedef enum {
    ICNS_FMT_NONE = 0,
    ICNS_FMT_PNG,
    ICNS_FMT_RLE_RGB,
    ICNS_FMT_RLE_ARGB
} icns_fmt_t;

typedef struct {
    uint32_t tag;
    uint32_t width;
    uint32_t height;
    int scale; /* 1 or 2 */
    icns_fmt_t fmt;
    const unsigned char *data;
    uint32_t data_len;
    const unsigned char *mask;
    uint32_t mask_len;
} icns_rep_t;

#define ICNS_MAX_REPS 64

typedef struct {
    icns_rep_t reps[ICNS_MAX_REPS];
    unsigned count;
} icns_list_t;

static bool is_png_magic(const unsigned char *p, uint32_t len)
{
    return len >= 24 && memcmp(p, "\x89PNG\r\n\x1a\n", 8) == 0;
}

static bool is_argb_magic(const unsigned char *p, uint32_t len)
{
    return len >= 4 && p[0] == 'A' && p[1] == 'R' && p[2] == 'G' && p[3] == 'B';
}

static bool classify_icns_tag(uint32_t tag, const unsigned char *pay, uint32_t pay_len,
                              uint32_t *out_w, uint32_t *out_h, int *out_scale, icns_fmt_t *out_fmt)
{
    uint32_t dim = 0;
    int scale = 1;
    icns_fmt_t fmt = ICNS_FMT_NONE;

    if      (tag == icns_fourcc('i','c','p','4')) { dim = 16;   scale = 1; }
    else if (tag == icns_fourcc('i','c','p','5')) { dim = 32;   scale = 1; }
    else if (tag == icns_fourcc('i','c','p','6')) { dim = 64;   scale = 1; }
    else if (tag == icns_fourcc('i','c','0','7')) { dim = 128;  scale = 1; }
    else if (tag == icns_fourcc('i','c','0','8')) { dim = 256;  scale = 1; }
    else if (tag == icns_fourcc('i','c','0','9')) { dim = 512;  scale = 1; }
    else if (tag == icns_fourcc('i','c','1','0')) { dim = 1024; scale = 2; }
    else if (tag == icns_fourcc('i','c','1','1')) { dim = 32;   scale = 2; }
    else if (tag == icns_fourcc('i','c','1','2')) { dim = 64;   scale = 2; }
    else if (tag == icns_fourcc('i','c','1','3')) { dim = 256;  scale = 2; }
    else if (tag == icns_fourcc('i','c','1','4')) { dim = 512;  scale = 2; }
    else if (tag == icns_fourcc('i','c','0','4')) { dim = 16;   scale = 1; }
    else if (tag == icns_fourcc('i','c','0','5')) { dim = 32;   scale = 1; }
    else if (tag == icns_fourcc('i','s','3','2')) { dim = 16;   scale = 1; fmt = ICNS_FMT_RLE_RGB; }
    else if (tag == icns_fourcc('i','l','3','2')) { dim = 32;   scale = 1; fmt = ICNS_FMT_RLE_RGB; }
    else if (tag == icns_fourcc('i','h','3','2')) { dim = 48;   scale = 1; fmt = ICNS_FMT_RLE_RGB; }
    else if (tag == icns_fourcc('i','t','3','2')) { dim = 128;  scale = 1; fmt = ICNS_FMT_RLE_RGB; }
    else {
        return false;
    }

    if (fmt == ICNS_FMT_RLE_RGB) {
        if (pay_len == 0) return false;
        *out_w = dim;
        *out_h = dim;
        *out_scale = scale;
        *out_fmt = fmt;
        return true;
    }

    if (is_png_magic(pay, pay_len)) {
        uint32_t pw = dim, ph = dim;
        if (pay_len >= 24 && memcmp(pay + 12, "IHDR", 4) == 0) {
            uint32_t iw = icns_be32(pay + 16);
            uint32_t ih = icns_be32(pay + 20);
            if (iw > 0 && ih > 0 && iw <= 8192 && ih <= 8192) {
                pw = iw;
                ph = ih;
            }
        }
        *out_w = pw;
        *out_h = ph;
        *out_scale = scale;
        *out_fmt = ICNS_FMT_PNG;
        return true;
    }

    if ((tag == icns_fourcc('i','c','0','4') || tag == icns_fourcc('i','c','0','5')) &&
        is_argb_magic(pay, pay_len)) {
        *out_w = dim;
        *out_h = dim;
        *out_scale = scale;
        *out_fmt = ICNS_FMT_RLE_ARGB;
        return true;
    }

    return false;
}

static uint32_t mask_tag_for_rgb(uint32_t tag)
{
    if (tag == icns_fourcc('i','s','3','2')) return icns_fourcc('s','8','m','k');
    if (tag == icns_fourcc('i','l','3','2')) return icns_fourcc('l','8','m','k');
    if (tag == icns_fourcc('i','h','3','2')) return icns_fourcc('h','8','m','k');
    if (tag == icns_fourcc('i','t','3','2')) return icns_fourcc('t','8','m','k');
    return 0;
}

bool _eden_icns_sniff(const unsigned char *p, CFIndex len)
{
    if (!p || len < 8) return false;
    if (p[0] != 'i' || p[1] != 'c' || p[2] != 'n' || p[3] != 's') return false;
    uint32_t total = icns_be32(p + 4);
    return total >= 8;
}

static void icns_parse(const unsigned char *p, CFIndex len, icns_list_t *out)
{
    memset(out, 0, sizeof(*out));
    if (!_eden_icns_sniff(p, len)) return;

    uint32_t total = icns_be32(p + 4);
    size_t limit = (size_t)len;
    if (total < limit) limit = total;

    /* Pass 1: collect alpha masks (s8mk, l8mk, h8mk, t8mk) */
    const unsigned char *s8 = NULL, *l8 = NULL, *h8 = NULL, *t8 = NULL;
    uint32_t s8_len = 0, l8_len = 0, h8_len = 0, t8_len = 0;

    size_t pos = 8;
    while (pos + 8 <= limit) {
        uint32_t tag = icns_be32(p + pos);
        uint32_t clen = icns_be32(p + pos + 4);
        if (clen < 8 || pos + clen > limit) break;
        const unsigned char *pay = p + pos + 8;
        uint32_t pay_len = clen - 8;

        if      (tag == icns_fourcc('s','8','m','k')) { s8 = pay; s8_len = pay_len; }
        else if (tag == icns_fourcc('l','8','m','k')) { l8 = pay; l8_len = pay_len; }
        else if (tag == icns_fourcc('h','8','m','k')) { h8 = pay; h8_len = pay_len; }
        else if (tag == icns_fourcc('t','8','m','k')) { t8 = pay; t8_len = pay_len; }

        pos += clen;
    }

    /* Pass 2: collect valid image representations in container order */
    pos = 8;
    while (pos + 8 <= limit && out->count < ICNS_MAX_REPS) {
        uint32_t tag = icns_be32(p + pos);
        uint32_t clen = icns_be32(p + pos + 4);
        if (clen < 8 || pos + clen > limit) break;
        const unsigned char *pay = p + pos + 8;
        uint32_t pay_len = clen - 8;

        /* Explicitly skip known metadata/TOC/mask chunks */
        if (tag == icns_fourcc('T','O','C',' ') ||
            tag == icns_fourcc('i','c','n','V') ||
            tag == icns_fourcc('n','a','m','e') ||
            tag == icns_fourcc('i','n','f','o') ||
            tag == icns_fourcc('s','8','m','k') ||
            tag == icns_fourcc('l','8','m','k') ||
            tag == icns_fourcc('h','8','m','k') ||
            tag == icns_fourcc('t','8','m','k')) {
            pos += clen;
            continue;
        }

        uint32_t w = 0, h = 0;
        int scale = 1;
        icns_fmt_t fmt = ICNS_FMT_NONE;
        if (classify_icns_tag(tag, pay, pay_len, &w, &h, &scale, &fmt)) {
            icns_rep_t *r = &out->reps[out->count++];
            r->tag = tag;
            r->width = w;
            r->height = h;
            r->scale = scale;
            r->fmt = fmt;
            r->data = pay;
            r->data_len = pay_len;
            r->mask = NULL;
            r->mask_len = 0;
            uint32_t mtag = mask_tag_for_rgb(tag);
            if (mtag == icns_fourcc('s','8','m','k'))      { r->mask = s8; r->mask_len = s8_len; }
            else if (mtag == icns_fourcc('l','8','m','k')) { r->mask = l8; r->mask_len = l8_len; }
            else if (mtag == icns_fourcc('h','8','m','k')) { r->mask = h8; r->mask_len = h8_len; }
            else if (mtag == icns_fourcc('t','8','m','k')) { r->mask = t8; r->mask_len = t8_len; }
        }

        pos += clen;
    }

    /* Sort largest-to-smallest (width desc, scale desc, PNG before RLE) to match macOS ImageIO */
    for (unsigned i = 1; i < out->count; i++) {
        icns_rep_t key = out->reps[i];
        int j = (int)i - 1;
        while (j >= 0) {
            const icns_rep_t *a = &out->reps[j];
            bool swap = false;
            if (key.width > a->width) swap = true;
            else if (key.width == a->width && key.scale > a->scale) swap = true;
            else if (key.width == a->width && key.scale == a->scale && key.fmt < a->fmt) swap = true;
            if (!swap) break;
            out->reps[j + 1] = out->reps[j];
            j--;
        }
        out->reps[j + 1] = key;
    }
}

unsigned _eden_icns_count(const unsigned char *p, CFIndex len)
{
    icns_list_t list;
    icns_parse(p, len, &list);
    return list.count;
}

CFDictionaryRef _eden_icns_copy_properties(const unsigned char *p, CFIndex len, unsigned index)
{
    icns_list_t list;
    icns_parse(p, len, &list);
    if (index >= list.count) return NULL;

    const icns_rep_t *r = &list.reps[index];
    int dpi = (r->scale == 2) ? 144 : 72;

    NSMutableDictionary *d = [[NSMutableDictionary alloc] init];
    [d setObject:[NSNumber numberWithUnsignedInt:r->width]  forKey:(NSString *)kCGImagePropertyPixelWidth];
    [d setObject:[NSNumber numberWithUnsignedInt:r->height] forKey:(NSString *)kCGImagePropertyPixelHeight];
    [d setObject:[NSNumber numberWithInt:8]                 forKey:(NSString *)kCGImagePropertyDepth];
    [d setObject:@"RGB"                                     forKey:(NSString *)kCGImagePropertyColorModel];
    [d setObject:[NSNumber numberWithBool:YES]              forKey:(NSString *)kCGImagePropertyHasAlpha];
    [d setObject:[NSNumber numberWithInt:dpi]               forKey:(NSString *)kCGImagePropertyDPIWidth];
    [d setObject:[NSNumber numberWithInt:dpi]               forKey:(NSString *)kCGImagePropertyDPIHeight];
    [d setObject:@"sRGB IEC61966-2.1"                       forKey:(NSString *)kCGImagePropertyProfileName];

    CFDictionaryRef out = (CFDictionaryRef)[d copy];
    [d release];
    return out;
}

static void icns_free_rgba(void *info, const void *data, size_t size)
{
    (void)info;
    (void)size;
    free((void *)data);
}

static CGImageRef icns_make_rgba_image(unsigned char *rgba_owned, uint32_t w, uint32_t h)
{
    size_t bpr = (size_t)w * 4;
    size_t total = bpr * (size_t)h;
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, rgba_owned, total, icns_free_rgba);
    if (!dp) {
        free(rgba_owned);
        return NULL;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (!cs) cs = CGColorSpaceCreateDeviceRGB();
    if (!cs) {
        CGDataProviderRelease(dp);
        return NULL;
    }
    CGImageRef img = CGImageCreate(w, h, 8, 32, bpr, cs,
                                   (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrderDefault),
                                   dp, NULL, false, kCGRenderingIntentDefault);
    CGColorSpaceRelease(cs);
    CGDataProviderRelease(dp);
    return img;
}

/* Decode one channel (or multiple concatenated channels) of ICNS PackBits RLE. */
static bool icns_decode_packbits(const unsigned char *src, size_t src_len,
                                 unsigned char *dst, size_t dst_len)
{
    size_t sp = 0, dp = 0;
    while (dp < dst_len && sp < src_len) {
        unsigned char ctrl = src[sp++];
        if (ctrl < 128) {
            size_t cnt = (size_t)ctrl + 1;
            if (sp + cnt > src_len) cnt = src_len - sp;
            if (dp + cnt > dst_len) cnt = dst_len - dp;
            memcpy(dst + dp, src + sp, cnt);
            sp += cnt;
            dp += cnt;
        } else {
            size_t cnt = (size_t)(ctrl - 125); /* (ctrl & 0x7F) + 3 */
            if (sp >= src_len) break;
            unsigned char val = src[sp++];
            if (dp + cnt > dst_len) cnt = dst_len - dp;
            memset(dst + dp, val, cnt);
            dp += cnt;
        }
    }
    return dp == dst_len;
}

static CGImageRef icns_decode_rle_rgb(const icns_rep_t *r)
{
    uint32_t w = r->width, h = r->height;
    size_t npix = (size_t)w * (size_t)h;
    unsigned char *rgba = (unsigned char *)calloc(npix, 4);
    if (!rgba) return NULL;

    const unsigned char *src = r->data;
    size_t src_len = r->data_len;

    if (src_len == npix * 4) {
        /* Uncompressed 32-bit xRGB */
        for (size_t i = 0; i < npix; i++) {
            unsigned char a = (r->mask && r->mask_len >= npix) ? r->mask[i] : 255;
            unsigned char cr = src[i * 4 + 1];
            unsigned char cg = src[i * 4 + 2];
            unsigned char cb = src[i * 4 + 3];
            rgba[i * 4 + 0] = (unsigned char)(((unsigned)cr * a + 127u) / 255u);
            rgba[i * 4 + 1] = (unsigned char)(((unsigned)cg * a + 127u) / 255u);
            rgba[i * 4 + 2] = (unsigned char)(((unsigned)cb * a + 127u) / 255u);
            rgba[i * 4 + 3] = a;
        }
        return icns_make_rgba_image(rgba, w, h);
    }

    /* it32 begins with 4 zero bytes before the RLE stream */
    if (r->tag == icns_fourcc('i','t','3','2') && src_len >= 4 &&
        src[0] == 0 && src[1] == 0 && src[2] == 0 && src[3] == 0) {
        src += 4;
        src_len -= 4;
    }

    unsigned char *planar = (unsigned char *)calloc(npix, 3);
    if (!planar) {
        free(rgba);
        return NULL;
    }

    if (!icns_decode_packbits(src, src_len, planar, npix * 3)) {
        free(planar);
        free(rgba);
        return NULL;
    }

    const unsigned char *rp = planar;
    const unsigned char *gp = planar + npix;
    const unsigned char *bp = planar + npix * 2;
    for (size_t i = 0; i < npix; i++) {
        unsigned char a = (r->mask && r->mask_len >= npix) ? r->mask[i] : 255;
        rgba[i * 4 + 0] = (unsigned char)(((unsigned)rp[i] * a + 127u) / 255u);
        rgba[i * 4 + 1] = (unsigned char)(((unsigned)gp[i] * a + 127u) / 255u);
        rgba[i * 4 + 2] = (unsigned char)(((unsigned)bp[i] * a + 127u) / 255u);
        rgba[i * 4 + 3] = a;
    }

    free(planar);
    return icns_make_rgba_image(rgba, w, h);
}

static CGImageRef icns_decode_rle_argb(const icns_rep_t *r)
{
    uint32_t w = r->width, h = r->height;
    size_t npix = (size_t)w * (size_t)h;
    if (r->data_len < 4) return NULL;

    unsigned char *planar = (unsigned char *)calloc(npix, 4);
    unsigned char *rgba = (unsigned char *)calloc(npix, 4);
    if (!planar || !rgba) {
        free(planar);
        free(rgba);
        return NULL;
    }

    if (!icns_decode_packbits(r->data + 4, r->data_len - 4, planar, npix * 4)) {
        free(planar);
        free(rgba);
        return NULL;
    }

    const unsigned char *ap = planar;
    const unsigned char *rp = planar + npix;
    const unsigned char *gp = planar + npix * 2;
    const unsigned char *bp = planar + npix * 3;
    for (size_t i = 0; i < npix; i++) {
        unsigned char a = ap[i];
        rgba[i * 4 + 0] = (unsigned char)(((unsigned)rp[i] * a + 127u) / 255u);
        rgba[i * 4 + 1] = (unsigned char)(((unsigned)gp[i] * a + 127u) / 255u);
        rgba[i * 4 + 2] = (unsigned char)(((unsigned)bp[i] * a + 127u) / 255u);
        rgba[i * 4 + 3] = a;
    }

    free(planar);
    return icns_make_rgba_image(rgba, w, h);
}

static CGImageRef icns_decode_png(const icns_rep_t *r)
{
    /* Reuse existing ImageIO PNG decoder via CGImageSourceCreateWithData */
    CFDataRef pngData = CFDataCreate(NULL, r->data, (CFIndex)r->data_len);
    if (!pngData) return NULL;
    CGImageSourceRef subSrc = CGImageSourceCreateWithData(pngData, NULL);
    CFRelease(pngData);
    if (!subSrc) return NULL;
    CGImageRef decoded = CGImageSourceCreateImageAtIndex(subSrc, 0, NULL);
    CFRelease(subSrc);
    if (!decoded) return NULL;

    size_t w = CGImageGetWidth(decoded);
    size_t h = CGImageGetHeight(decoded);
    if (w == 0 || h == 0) {
        CGImageRelease(decoded);
        return NULL;
    }

    /* Normalize to premultiplied RGBA8 for consistent icon consumers */
    size_t bpc = CGImageGetBitsPerComponent(decoded);
    size_t bpp = CGImageGetBitsPerPixel(decoded);
    size_t srcBpr = CGImageGetBytesPerRow(decoded);
    CGImageAlphaInfo ai = CGImageGetAlphaInfo(decoded);

    if (bpc == 8 && bpp == 32 && ai == kCGImageAlphaPremultipliedLast && srcBpr == w * 4) {
        return decoded;
    }

    CGDataProviderRef prov = CGImageGetDataProvider(decoded);
    CFDataRef raw = prov ? CGDataProviderCopyData(prov) : NULL;
    if (!raw) {
        return decoded;
    }

    const unsigned char *sp = CFDataGetBytePtr(raw);
    size_t rawLen = (size_t)CFDataGetLength(raw);
    unsigned char *rgba = (unsigned char *)calloc(w * h, 4);
    if (!rgba) {
        CFRelease(raw);
        return decoded;
    }

    if (bpc == 8 && bpp == 32 && rawLen >= srcBpr * h) {
        for (size_t y = 0; y < h; y++) {
            const unsigned char *srow = sp + y * srcBpr;
            unsigned char *drow = rgba + y * w * 4;
            for (size_t x = 0; x < w; x++) {
                unsigned char cr, cg, cb, ca;
                if (ai == kCGImageAlphaPremultipliedFirst || ai == kCGImageAlphaFirst ||
                    ai == kCGImageAlphaNoneSkipFirst) {
                    ca = (ai == kCGImageAlphaNoneSkipFirst) ? 255 : srow[x * 4 + 0];
                    cr = srow[x * 4 + 1];
                    cg = srow[x * 4 + 2];
                    cb = srow[x * 4 + 3];
                } else {
                    cr = srow[x * 4 + 0];
                    cg = srow[x * 4 + 1];
                    cb = srow[x * 4 + 2];
                    ca = (ai == kCGImageAlphaNoneSkipLast || ai == kCGImageAlphaNone) ? 255 : srow[x * 4 + 3];
                }
                if (ai == kCGImageAlphaLast || ai == kCGImageAlphaFirst) {
                    cr = (unsigned char)(((unsigned)cr * ca + 127u) / 255u);
                    cg = (unsigned char)(((unsigned)cg * ca + 127u) / 255u);
                    cb = (unsigned char)(((unsigned)cb * ca + 127u) / 255u);
                }
                drow[x * 4 + 0] = cr;
                drow[x * 4 + 1] = cg;
                drow[x * 4 + 2] = cb;
                drow[x * 4 + 3] = ca;
            }
        }
        CFRelease(raw);
        CGImageRelease(decoded);
        return icns_make_rgba_image(rgba, (uint32_t)w, (uint32_t)h);
    }

    if (bpc == 8 && bpp == 8 && rawLen >= srcBpr * h) {
        for (size_t y = 0; y < h; y++) {
            const unsigned char *srow = sp + y * srcBpr;
            unsigned char *drow = rgba + y * w * 4;
            for (size_t x = 0; x < w; x++) {
                unsigned char g = srow[x];
                drow[x * 4 + 0] = g;
                drow[x * 4 + 1] = g;
                drow[x * 4 + 2] = g;
                drow[x * 4 + 3] = 255;
            }
        }
        CFRelease(raw);
        CGImageRelease(decoded);
        return icns_make_rgba_image(rgba, (uint32_t)w, (uint32_t)h);
    }

    if (bpc == 8 && bpp == 16 && rawLen >= srcBpr * h) {
        for (size_t y = 0; y < h; y++) {
            const unsigned char *srow = sp + y * srcBpr;
            unsigned char *drow = rgba + y * w * 4;
            for (size_t x = 0; x < w; x++) {
                unsigned char g = srow[x * 2 + 0];
                unsigned char a = srow[x * 2 + 1];
                unsigned char pg = (unsigned char)(((unsigned)g * a + 127u) / 255u);
                drow[x * 4 + 0] = pg;
                drow[x * 4 + 1] = pg;
                drow[x * 4 + 2] = pg;
                drow[x * 4 + 3] = a;
            }
        }
        CFRelease(raw);
        CGImageRelease(decoded);
        return icns_make_rgba_image(rgba, (uint32_t)w, (uint32_t)h);
    }

    free(rgba);
    CFRelease(raw);
    return decoded;
}

CGImageRef _eden_icns_create_image(const unsigned char *p, CFIndex len, unsigned index)
{
    icns_list_t list;
    icns_parse(p, len, &list);
    if (index >= list.count) return NULL;

    const icns_rep_t *r = &list.reps[index];
    switch (r->fmt) {
    case ICNS_FMT_PNG:
        return icns_decode_png(r);
    case ICNS_FMT_RLE_RGB:
        return icns_decode_rle_rgb(r);
    case ICNS_FMT_RLE_ARGB:
        return icns_decode_rle_argb(r);
    default:
        return NULL;
    }
}
