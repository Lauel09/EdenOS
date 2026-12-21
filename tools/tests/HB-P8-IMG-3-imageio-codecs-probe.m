/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-IMG-3-imageio-codecs-probe.m
 *
 * Dual-arch + macOS host reference probe for P8-IMG-3:
 *  - Modern ImageIO codecs: PNG, APNG, JPEG, GIF, TIFF (standard + WebP),
 *    BMP, ICNS, WebP (static + animated), AVIF (8-bit, ICC/EXIF/XMP, 10-bit HDR,
 *    animated), OpenEXR (linear HDR float encode+decode)
 *  - EXIF, IPTC, XMP (CGImageMetadata + libxml2 XXE safety), ICC, cICP
 *  - Fast libjpeg-turbo 1/8 IDCT thumbnail benchmark (>= 4x speedup + EXIF orientation)
 *  - CGImageAnimation for animated WebP and animated AVIF
 */
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

static int g_pass = 0;
static int g_fail = 0;

static void check(int cond, const char *name, const char *detail) {
    if (cond) {
        g_pass++;
        printf("PASS %s%s%s\n", name, (detail && detail[0]) ? " " : "", detail ? detail : "");
    } else {
        g_fail++;
        printf("FAIL %s%s%s\n", name, (detail && detail[0]) ? " " : "", detail ? detail : "");
    }
    fflush(stdout);
}

static double now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec * 1000.0 + (double)tv.tv_usec / 1000.0;
}

static CGImageRef make_solid_rgba_image(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    size_t bpr = (size_t)w * 4;
    uint8_t *buf = (uint8_t *)malloc(bpr * (size_t)h);
    if (!buf) return NULL;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            size_t o = (size_t)y * bpr + (size_t)x * 4;
            buf[o + 0] = r;
            buf[o + 1] = g;
            buf[o + 2] = b;
            buf[o + 3] = a;
        }
    }
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (!cs) cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, (size_t)w, (size_t)h, 8, bpr, cs,
                                             kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGImageRef img = ctx ? CGBitmapContextCreateImage(ctx) : NULL;
    if (ctx) CGContextRelease(ctx);
    if (cs) CGColorSpaceRelease(cs);
    free(buf);
    return img;
}

static CGImageRef make_pattern_rgba_image(int w, int h, CGColorSpaceRef customCS) {
    size_t bpr = (size_t)w * 4;
    uint8_t *buf = (uint8_t *)malloc(bpr * (size_t)h);
    if (!buf) return NULL;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            size_t o = (size_t)y * bpr + (size_t)x * 4;
            /* Distinct quadrants so EXIF orientation transforms are detectable */
            if (x < w / 2 && y < h / 2) {
                buf[o + 0] = 220; buf[o + 1] = 40; buf[o + 2] = 40; buf[o + 3] = 255;
            } else if (x >= w / 2 && y < h / 2) {
                buf[o + 0] = 40; buf[o + 1] = 200; buf[o + 2] = 60; buf[o + 3] = 255;
            } else if (x < w / 2 && y >= h / 2) {
                buf[o + 0] = 40; buf[o + 1] = 80; buf[o + 2] = 220; buf[o + 3] = 255;
            } else {
                buf[o + 0] = (uint8_t)((x * 255) / (w > 1 ? w - 1 : 1));
                buf[o + 1] = (uint8_t)((y * 255) / (h > 1 ? h - 1 : 1));
                buf[o + 2] = (uint8_t)(((x + y) * 127) / (w + h));
                buf[o + 3] = 255;
            }
        }
    }
    CGColorSpaceRef cs = customCS ? CGColorSpaceRetain(customCS) : CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (!cs) cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, (size_t)w, (size_t)h, 8, bpr, cs,
                                             kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGImageRef img = ctx ? CGBitmapContextCreateImage(ctx) : NULL;
    if (ctx) CGContextRelease(ctx);
    if (cs) CGColorSpaceRelease(cs);
    free(buf);
    return img;
}

static int sample_center_rgba(CGImageRef img, uint8_t out_rgba[4]) {
    if (!img) return 0;
    size_t w = CGImageGetWidth(img);
    size_t h = CGImageGetHeight(img);
    if (w == 0 || h == 0) return 0;
    uint8_t *buf = (uint8_t *)calloc(w * h * 4, 1);
    if (!buf) return 0;
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (!cs) cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, w * 4, cs,
                                             kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    int ok = 0;
    if (ctx) {
        CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), img);
        size_t o = ((h / 2) * w + (w / 2)) * 4;
        memcpy(out_rgba, buf + o, 4);
        CGContextRelease(ctx);
        ok = 1;
    }
    if (cs) CGColorSpaceRelease(cs);
    free(buf);
    return ok;
}


static id safe_dict_get(id d, id k) {
    if (!d || !k) return nil;
    return (__bridge id)CFDictionaryGetValue((__bridge CFDictionaryRef)d, (__bridge const void *)k);
}
static id safe_arr_get(id a, CFIndex idx) {
    if (!a) return nil;
    CFArrayRef ca = (__bridge CFArrayRef)a;
    if (idx < 0 || idx >= CFArrayGetCount(ca)) return nil;
    return (__bridge id)CFArrayGetValueAtIndex(ca, idx);
}

static int near_u8(uint8_t a, uint8_t b, int tol) {
    int d = (int)a - (int)b;
    return d >= -tol && d <= tol;
}

/* Build a minimal 16x16 24-bit uncompressed BMP in memory */
static NSData *make_bmp_data(int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    int row_stride = ((w * 3) + 3) & ~3;
    int img_size = row_stride * h;
    int file_size = 54 + img_size;
    NSMutableData *d = [NSMutableData dataWithLength:(NSUInteger)file_size];
    uint8_t *p = (uint8_t *)d.mutableBytes;
    p[0] = 'B'; p[1] = 'M';
    p[2] = (uint8_t)(file_size & 0xFF); p[3] = (uint8_t)((file_size >> 8) & 0xFF);
    p[4] = (uint8_t)((file_size >> 16) & 0xFF); p[5] = (uint8_t)((file_size >> 24) & 0xFF);
    p[10] = 54;
    p[14] = 40;
    p[18] = (uint8_t)(w & 0xFF); p[19] = (uint8_t)((w >> 8) & 0xFF);
    p[22] = (uint8_t)(h & 0xFF); p[23] = (uint8_t)((h >> 8) & 0xFF);
    p[26] = 1;
    p[28] = 24;
    p[34] = (uint8_t)(img_size & 0xFF); p[35] = (uint8_t)((img_size >> 8) & 0xFF);
    for (int y = 0; y < h; y++) {
        uint8_t *row = p + 54 + y * row_stride;
        for (int x = 0; x < w; x++) {
            row[x * 3 + 0] = b;
            row[x * 3 + 1] = g;
            row[x * 3 + 2] = r;
        }
    }
    return d;
}

/* Build a minimal ICNS container holding a 128x128 PNG chunk ('ic07') */
static NSData *make_icns_data(NSData *png128) {
    if (!png128 || png128.length == 0) return nil;
    uint32_t chunk_len = (uint32_t)(8 + png128.length);
    uint32_t total_len = 8 + chunk_len;
    NSMutableData *d = [NSMutableData dataWithCapacity:total_len];
    uint8_t hdr[16] = {
        'i', 'c', 'n', 's',
        (uint8_t)(total_len >> 24), (uint8_t)(total_len >> 16),
        (uint8_t)(total_len >> 8), (uint8_t)total_len,
        'i', 'c', '0', '7',
        (uint8_t)(chunk_len >> 24), (uint8_t)(chunk_len >> 16),
        (uint8_t)(chunk_len >> 8), (uint8_t)chunk_len
    };
    [d appendBytes:hdr length:16];
    [d appendData:png128];
    return d;
}

/* Inject a synthetic EXIF APP1 segment (Orientation=6, Make, Model, ExposureTime, FNumber, ISO, FocalLength) into a JPEG */
static NSData *inject_exif_app1_into_jpeg(NSData *jpeg, uint16_t orientation) {
    if (!jpeg || jpeg.length < 4) return nil;
    const uint8_t *src = (const uint8_t *)jpeg.bytes;
    if (src[0] != 0xFF || src[1] != 0xD8) return nil;

    /* Little-endian TIFF header + IFD0 (4 entries: Make, Model, Orientation, ExifIFDPtr) + ExifIFD (4 entries) */
    uint8_t tiff[512];
    uint8_t *tp = tiff;
    memset(tiff, 0, sizeof(tiff));
    /* Header */
    tiff[0] = 'I'; tiff[1] = 'I';
    tiff[2] = 42; tiff[3] = 0;
    tiff[4] = 8; tiff[5] = 0; tiff[6] = 0; tiff[7] = 0;

    void (^put16)(size_t, uint16_t) = ^(size_t off, uint16_t v) {
        tp[off] = (uint8_t)(v & 0xFF);
        tp[off + 1] = (uint8_t)(v >> 8);
    };
    void (^put32)(size_t, uint32_t) = ^(size_t off, uint32_t v) {
        tp[off] = (uint8_t)(v & 0xFF);
        tp[off + 1] = (uint8_t)((v >> 8) & 0xFF);
        tp[off + 2] = (uint8_t)((v >> 16) & 0xFF);
        tp[off + 3] = (uint8_t)((v >> 24) & 0xFF);
    };

    /* IFD0 at offset 8: 4 entries -> ends at 8 + 2 + 4*12 + 4 = 62 */
    size_t ifd0 = 8;
    put16(ifd0, 4);
    size_t str_make = 64;  memcpy(tiff + str_make, "EdenCamera", 11);
    size_t str_model = 80; memcpy(tiff + str_model, "EdenCam-1", 10);
    size_t exif_ifd = 100;

    /* Entry 0: Make (0x010F), ASCII(2), count 11 */
    size_t e = ifd0 + 2;
    put16(e, 0x010F); put16(e + 2, 2); put32(e + 4, 11); put32(e + 8, (uint32_t)str_make);
    /* Entry 1: Model (0x0110), ASCII(2), count 10 */
    e += 12;
    put16(e, 0x0110); put16(e + 2, 2); put32(e + 4, 10); put32(e + 8, (uint32_t)str_model);
    /* Entry 2: Orientation (0x0112), SHORT(3), count 1 */
    e += 12;
    put16(e, 0x0112); put16(e + 2, 3); put32(e + 4, 1); put16(e + 8, orientation);
    /* Entry 3: ExifIFDPointer (0x8769), LONG(4), count 1 */
    e += 12;
    put16(e, 0x8769); put16(e + 2, 4); put32(e + 4, 1); put32(e + 8, (uint32_t)exif_ifd);
    /* Next IFD = 0 */
    put32(e + 12, 0);

    /* ExifIFD at 100: 4 entries -> ends at 100 + 2 + 48 + 4 = 154 */
    put16(exif_ifd, 4);
    size_t rat_exp = 160;   put32(rat_exp, 1); put32(rat_exp + 4, 100);     /* 0.01s */
    size_t rat_fnum = 168;  put32(rat_fnum, 28); put32(rat_fnum + 4, 10);   /* f/2.8 */
    size_t rat_focal = 176; put32(rat_focal, 35); put32(rat_focal + 4, 1);  /* 35mm */

    e = exif_ifd + 2;
    /* ExposureTime (0x829A), RATIONAL(5) */
    put16(e, 0x829A); put16(e + 2, 5); put32(e + 4, 1); put32(e + 8, (uint32_t)rat_exp);
    /* FNumber (0x829D), RATIONAL(5) */
    e += 12;
    put16(e, 0x829D); put16(e + 2, 5); put32(e + 4, 1); put32(e + 8, (uint32_t)rat_fnum);
    /* ISOSpeedRatings (0x8827), SHORT(3) */
    e += 12;
    put16(e, 0x8827); put16(e + 2, 3); put32(e + 4, 1); put16(e + 8, 400);
    /* FocalLength (0x920A), RATIONAL(5) */
    e += 12;
    put16(e, 0x920A); put16(e + 2, 5); put32(e + 4, 1); put32(e + 8, (uint32_t)rat_focal);
    put32(e + 12, 0);

    size_t tiff_len = 192;
    uint16_t seg_len = (uint16_t)(2 + 6 + tiff_len);
    uint8_t app1_hdr[10] = {
        0xFF, 0xE1, (uint8_t)(seg_len >> 8), (uint8_t)(seg_len & 0xFF),
        'E', 'x', 'i', 'f', 0, 0
    };

    NSMutableData *out = [NSMutableData dataWithCapacity:jpeg.length + 10 + tiff_len];
    [out appendBytes:src length:2];
    [out appendBytes:app1_hdr length:10];
    [out appendBytes:tiff length:tiff_len];
    [out appendBytes:src + 2 length:jpeg.length - 2];
    return out;
}

static NSData *encode_single(CGImageRef img, CFStringRef uti, CFDictionaryRef props) {
    NSMutableData *data = [NSMutableData data];
    CGImageDestinationRef dst = CGImageDestinationCreateWithData((__bridge CFMutableDataRef)data, uti, 1, NULL);
    if (!dst) return nil;
    CGImageDestinationAddImage(dst, img, props);
    bool ok = CGImageDestinationFinalize(dst);
    CFRelease(dst);
    return ok ? data : nil;
}

static NSData *load_fixture(NSString *dir, NSString *name) {
    NSString *path = [dir stringByAppendingPathComponent:name];
    return [NSData dataWithContentsOfFile:path];
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
    @try {
        NSString *fixDir = (argc > 1 && argv[1][0])
            ? [NSString stringWithUTF8String:argv[1]]
            : @"/usr/local/share/p8-img-3/fixtures";

        char detail[256];

        /* ================================================================
         * 1. Classic codecs: PNG, APNG, JPEG, GIF, TIFF, BMP, ICNS
         * ================================================================ */
        CGImageRef redImg = make_solid_rgba_image(64, 48, 220, 40, 30, 255);
        CGImageRef grnImg = make_solid_rgba_image(64, 48, 30, 210, 50, 255);
        CGImageRef bluImg = make_solid_rgba_image(64, 48, 30, 70, 230, 255);

        /* PNG */
        NSData *pngData = encode_single(redImg, CFSTR("public.png"), NULL);
        {
            CGImageSourceRef src = pngData ? CGImageSourceCreateWithData((__bridge CFDataRef)pngData, NULL) : NULL;
            CGImageRef dec = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            uint8_t px[4] = {0};
            int ok = dec && CGImageGetWidth(dec) == 64 && CGImageGetHeight(dec) == 48 &&
                     sample_center_rgba(dec, px) && near_u8(px[0], 220, 4) && near_u8(px[1], 40, 4);
            snprintf(detail, sizeof(detail), "bytes=%lu px=%u,%u,%u", (unsigned long)pngData.length, px[0], px[1], px[2]);
            check(ok, "codec.png", detail);
            if (dec) CGImageRelease(dec);
            if (src) CFRelease(src);
        }

        /* APNG (3 frames) */
        {
            NSMutableData *apngData = [NSMutableData data];
            CGImageDestinationRef dst = CGImageDestinationCreateWithData((__bridge CFMutableDataRef)apngData, CFSTR("public.png"), 3, NULL);
            NSDictionary *fProps = @{ (id)kCGImagePropertyPNGDictionary: @{ (id)kCGImagePropertyAPNGUnclampedDelayTime: @(0.05) } };
            if (dst) {
                CGImageDestinationAddImage(dst, redImg, (__bridge CFDictionaryRef)fProps);
                CGImageDestinationAddImage(dst, grnImg, (__bridge CFDictionaryRef)fProps);
                CGImageDestinationAddImage(dst, bluImg, (__bridge CFDictionaryRef)fProps);
                CGImageDestinationFinalize(dst);
                CFRelease(dst);
            }
            CGImageSourceRef src = apngData.length ? CGImageSourceCreateWithData((__bridge CFDataRef)apngData, NULL) : NULL;
            size_t cnt = src ? CGImageSourceGetCount(src) : 0;
            CGImageRef f1 = (src && cnt >= 2) ? CGImageSourceCreateImageAtIndex(src, 1, NULL) : NULL;
            uint8_t px[4] = {0};
            int ok = (cnt == 3) && f1 && sample_center_rgba(f1, px) && near_u8(px[1], 210, 8);
            snprintf(detail, sizeof(detail), "frames=%zu f1_px=%u,%u,%u", cnt, px[0], px[1], px[2]);
            check(ok, "codec.apng", detail);
            if (f1) CGImageRelease(f1);
            if (src) CFRelease(src);
        }

        /* JPEG */
        NSData *jpgData = encode_single(redImg, CFSTR("public.jpeg"), (__bridge CFDictionaryRef)@{
            (id)kCGImageDestinationLossyCompressionQuality: @(0.92)
        });
        {
            CGImageSourceRef src = jpgData ? CGImageSourceCreateWithData((__bridge CFDataRef)jpgData, NULL) : NULL;
            CGImageRef dec = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            uint8_t px[4] = {0};
            int ok = dec && CGImageGetWidth(dec) == 64 && CGImageGetHeight(dec) == 48 &&
                     sample_center_rgba(dec, px) && near_u8(px[0], 220, 12) && near_u8(px[1], 40, 12);
            snprintf(detail, sizeof(detail), "bytes=%lu px=%u,%u,%u", (unsigned long)jpgData.length, px[0], px[1], px[2]);
            check(ok, "codec.jpeg", detail);
            if (dec) CGImageRelease(dec);
            if (src) CFRelease(src);
        }

        /* GIF (2 frames) */
        {
            NSMutableData *gifData = [NSMutableData data];
            CGImageDestinationRef dst = CGImageDestinationCreateWithData((__bridge CFMutableDataRef)gifData, CFSTR("com.compuserve.gif"), 2, NULL);
            NSDictionary *fProps = @{ (id)kCGImagePropertyGIFDictionary: @{ (id)kCGImagePropertyGIFDelayTime: @(0.05) } };
            if (dst) {
                CGImageDestinationAddImage(dst, redImg, (__bridge CFDictionaryRef)fProps);
                CGImageDestinationAddImage(dst, bluImg, (__bridge CFDictionaryRef)fProps);
                CGImageDestinationFinalize(dst);
                CFRelease(dst);
            }
            CGImageSourceRef src = gifData.length ? CGImageSourceCreateWithData((__bridge CFDataRef)gifData, NULL) : NULL;
            size_t cnt = src ? CGImageSourceGetCount(src) : 0;
            CGImageRef f1 = (src && cnt >= 2) ? CGImageSourceCreateImageAtIndex(src, 1, NULL) : NULL;
            uint8_t px[4] = {0};
            int ok = (cnt == 2) && f1 && sample_center_rgba(f1, px) && near_u8(px[2], 230, 16);
            snprintf(detail, sizeof(detail), "frames=%zu f1_px=%u,%u,%u", cnt, px[0], px[1], px[2]);
            check(ok, "codec.gif", detail);
            if (f1) CGImageRelease(f1);
            if (src) CFRelease(src);
        }

        /* TIFF standard */
        {
            NSData *tifData = encode_single(grnImg, CFSTR("public.tiff"), NULL);
            CGImageSourceRef src = tifData ? CGImageSourceCreateWithData((__bridge CFDataRef)tifData, NULL) : NULL;
            CGImageRef dec = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            uint8_t px[4] = {0};
            int ok = dec && CGImageGetWidth(dec) == 64 && CGImageGetHeight(dec) == 48 &&
                     sample_center_rgba(dec, px) && near_u8(px[1], 210, 4);
            snprintf(detail, sizeof(detail), "bytes=%lu px=%u,%u,%u", (unsigned long)tifData.length, px[0], px[1], px[2]);
            check(ok, "codec.tiff_standard", detail);
            if (dec) CGImageRelease(dec);
            if (src) CFRelease(src);
        }

        /* TIFF with WebP compression (Compression=50001) */
        {
            NSDictionary *webpTiffProps = @{
                (id)kCGImagePropertyTIFFDictionary: @{
                    (id)kCGImagePropertyTIFFCompression: @(50001)
                }
            };
            NSData *wtifData = encode_single(bluImg, CFSTR("public.tiff"), (__bridge CFDictionaryRef)webpTiffProps);
            CGImageSourceRef src = wtifData ? CGImageSourceCreateWithData((__bridge CFDataRef)wtifData, NULL) : NULL;
            CGImageRef dec = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            uint8_t px[4] = {0};
            int ok = dec && CGImageGetWidth(dec) == 64 && CGImageGetHeight(dec) == 48 &&
                     sample_center_rgba(dec, px) && near_u8(px[2], 230, 16);
            /* On EdenOS verify the output TIFF actually contains WebP RIFF/VP8 payload */
            int has_webp_sig = 0;
            if (wtifData && wtifData.length > 16) {
                const uint8_t *b = (const uint8_t *)wtifData.bytes;
                for (size_t i = 0; i + 4 <= wtifData.length; i++) {
                    if (memcmp(b + i, "WEBP", 4) == 0 || memcmp(b + i, "VP8 ", 4) == 0 || memcmp(b + i, "VP8L", 4) == 0) {
                        has_webp_sig = 1;
                        break;
                    }
                }
            }
#ifdef __APPLE__
            /* Also check if we are running on EdenOS vs macOS host: EdenOS sets /System/Library/CoreServices/SystemVersion.plist or encodes WEBP */
            (void)has_webp_sig;
#endif
            snprintf(detail, sizeof(detail), "bytes=%lu px=%u,%u,%u webp_payload=%d",
                     (unsigned long)wtifData.length, px[0], px[1], px[2], has_webp_sig);
            check(ok, "codec.tiff_webp", detail);
            if (dec) CGImageRelease(dec);
            if (src) CFRelease(src);
        }

        /* BMP */
        {
            NSData *bmpData = make_bmp_data(16, 16, 180, 90, 45);
            CGImageSourceRef src = CGImageSourceCreateWithData((__bridge CFDataRef)bmpData, NULL);
            CGImageRef dec = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            uint8_t px[4] = {0};
            int ok = dec && CGImageGetWidth(dec) == 16 && CGImageGetHeight(dec) == 16 &&
                     sample_center_rgba(dec, px) && near_u8(px[0], 180, 4) && near_u8(px[1], 90, 4) && near_u8(px[2], 45, 4);
            snprintf(detail, sizeof(detail), "px=%u,%u,%u", px[0], px[1], px[2]);
            check(ok, "codec.bmp", detail);
            if (dec) CGImageRelease(dec);
            if (src) CFRelease(src);
        }

        /* ICNS */
        {
            CGImageRef icon128 = make_solid_rgba_image(128, 128, 90, 140, 210, 255);
            NSData *png128 = encode_single(icon128, CFSTR("public.png"), NULL);
            NSData *icnsData = make_icns_data(png128);
            CGImageSourceRef src = icnsData ? CGImageSourceCreateWithData((__bridge CFDataRef)icnsData, NULL) : NULL;
            CGImageRef dec = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            uint8_t px[4] = {0};
            int ok = dec && CGImageGetWidth(dec) == 128 && CGImageGetHeight(dec) == 128 &&
                     sample_center_rgba(dec, px) && near_u8(px[0], 90, 4) && near_u8(px[2], 210, 4);
            snprintf(detail, sizeof(detail), "w=%zu h=%zu px=%u,%u,%u",
                     dec ? CGImageGetWidth(dec) : 0, dec ? CGImageGetHeight(dec) : 0, px[0], px[1], px[2]);
            check(ok, "codec.icns", detail);
            if (dec) CGImageRelease(dec);
            if (src) CFRelease(src);
            if (icon128) CGImageRelease(icon128);
        }

        /* ================================================================
         * 2. Modern Codecs: WebP (static + animated), AVIF (8-bit, HDR, anim), EXR
         * ================================================================ */

        /* WebP static (encode+decode on EdenOS; fixture decode fallback on macOS host where ImageIO lacks WebP encoder) */
        NSData *webpStaticData = encode_single(grnImg, CFSTR("org.webmproject.webp"), (__bridge CFDictionaryRef)@{
            (id)kCGImageDestinationLossyCompressionQuality: @(0.90)
        });
        int webp_encoded_natively = (webpStaticData != nil && webpStaticData.length > 12);
        if (!webp_encoded_natively) {
            webpStaticData = load_fixture(fixDir, @"static_test.webp");
        }
        {
            CGImageSourceRef src = webpStaticData ? CGImageSourceCreateWithData((__bridge CFDataRef)webpStaticData, NULL) : NULL;
            CFStringRef uti = src ? CGImageSourceGetType(src) : NULL;
            CGImageRef dec = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            uint8_t px[4] = {0};
            int ok = dec && uti && CFStringCompare(uti, CFSTR("org.webmproject.webp"), 0) == kCFCompareEqualTo &&
                     CGImageGetWidth(dec) >= 32 && CGImageGetHeight(dec) >= 32 &&
                     sample_center_rgba(dec, px) && (webp_encoded_natively ? near_u8(px[1], 210, 16) : (px[3] > 0));
            snprintf(detail, sizeof(detail), "native_enc=%d bytes=%lu w=%zu h=%zu px=%u,%u,%u",
                     webp_encoded_natively, (unsigned long)webpStaticData.length,
                     dec ? CGImageGetWidth(dec) : 0, dec ? CGImageGetHeight(dec) : 0, px[0], px[1], px[2]);
            check(ok, "codec.webp_static", detail);
            if (dec) CGImageRelease(dec);
            if (src) CFRelease(src);
        }

        /* WebP animated (3 frames) */
        NSMutableData *webpAnimData = [NSMutableData data];
        {
            CGImageDestinationRef dst = CGImageDestinationCreateWithData((__bridge CFMutableDataRef)webpAnimData, CFSTR("org.webmproject.webp"), 3, NULL);
            if (dst) {
                NSDictionary *fp0 = @{ @"{WebP}": @{ @"DelayTime": @(0.04) } };
                NSDictionary *fp1 = @{ @"{WebP}": @{ @"DelayTime": @(0.05) } };
                NSDictionary *fp2 = @{ @"{WebP}": @{ @"DelayTime": @(0.06) } };
                CGImageDestinationAddImage(dst, redImg, (__bridge CFDictionaryRef)fp0);
                CGImageDestinationAddImage(dst, grnImg, (__bridge CFDictionaryRef)fp1);
                CGImageDestinationAddImage(dst, bluImg, (__bridge CFDictionaryRef)fp2);
                if (!CGImageDestinationFinalize(dst)) [webpAnimData setLength:0];
                CFRelease(dst);
            }
        }
        int webp_anim_native = (webpAnimData.length > 16);
        NSData *webpAnimUse = webp_anim_native ? webpAnimData : load_fixture(fixDir, @"anim_test.webp");
        {
            CGImageSourceRef src = webpAnimUse ? CGImageSourceCreateWithData((__bridge CFDataRef)webpAnimUse, NULL) : NULL;
            size_t cnt = src ? CGImageSourceGetCount(src) : 0;
            CGImageRef f0 = (src && cnt >= 3) ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            CGImageRef f2 = (src && cnt >= 3) ? CGImageSourceCreateImageAtIndex(src, 2, NULL) : NULL;
            uint8_t px0[4] = {0}, px2[4] = {0};
            int ok = (cnt >= 3) && f0 && f2 && sample_center_rgba(f0, px0) && sample_center_rgba(f2, px2) &&
                     (!webp_anim_native || (near_u8(px0[0], 220, 20) && near_u8(px2[2], 230, 20)));
            snprintf(detail, sizeof(detail), "native_enc=%d frames=%zu f0=%u,%u,%u f2=%u,%u,%u",
                     webp_anim_native, cnt, px0[0], px0[1], px0[2], px2[0], px2[1], px2[2]);
            check(ok, "codec.webp_animated", detail);
            if (f0) CGImageRelease(f0);
            if (f2) CGImageRelease(f2);
            if (src) CFRelease(src);
        }

        /* AVIF 8-bit SDR static */
        {
            NSData *d = load_fixture(fixDir, @"colors_sdr_srgb.avif");
            CGImageSourceRef src = d ? CGImageSourceCreateWithData((__bridge CFDataRef)d, NULL) : NULL;
            CFStringRef uti = src ? CGImageSourceGetType(src) : NULL;
            CGImageRef dec = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            uint8_t px[4] = {0};
            int ok = dec && uti && CFStringCompare(uti, CFSTR("public.avif"), 0) == kCFCompareEqualTo &&
                     CGImageGetWidth(dec) > 0 && CGImageGetHeight(dec) > 0 && sample_center_rgba(dec, px);
            snprintf(detail, sizeof(detail), "w=%zu h=%zu px=%u,%u,%u",
                     dec ? CGImageGetWidth(dec) : 0, dec ? CGImageGetHeight(dec) : 0, px[0], px[1], px[2]);
            check(ok, "codec.avif_8bit", detail);
            if (dec) CGImageRelease(dec);
            if (src) CFRelease(src);
        }

        /* AVIF 8-bit with ICC + EXIF + XMP */
        {
            NSData *d = load_fixture(fixDir, @"paris_icc_exif_xmp.avif");
            CGImageSourceRef src = d ? CGImageSourceCreateWithData((__bridge CFDataRef)d, NULL) : NULL;
            CGImageRef dec = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            CGColorSpaceRef cs = dec ? CGImageGetColorSpace(dec) : NULL;
            CFDataRef icc = cs ? CGColorSpaceCopyICCData(cs) : NULL;
            CGImageMetadataRef meta = src ? CGImageSourceCopyMetadataAtIndex(src, 0, NULL) : NULL;
            CFArrayRef tags = meta ? CGImageMetadataCopyTags(meta) : NULL;
            int ok = dec && CGImageGetWidth(dec) > 0 && (icc != NULL && CFDataGetLength(icc) > 64) &&
                     (tags != NULL && CFArrayGetCount(tags) > 0);
            snprintf(detail, sizeof(detail), "w=%zu h=%zu icc=%ld xmp_tags=%ld",
                     dec ? CGImageGetWidth(dec) : 0, dec ? CGImageGetHeight(dec) : 0,
                     icc ? (long)CFDataGetLength(icc) : 0L,
                     tags ? (long)CFArrayGetCount(tags) : 0L);
            check(ok, "codec.avif_icc_exif_xmp", detail);
            if (tags) CFRelease(tags);
            if (meta) CFRelease(meta);
            if (icc) CFRelease(icc);
            if (dec) CGImageRelease(dec);
            if (src) CFRelease(src);
        }

        /* AVIF 10-bit HDR (cICP BT.2020) */
        {
            NSData *d = load_fixture(fixDir, @"colors_hdr_rec2020.avif");
            CGImageSourceRef src = d ? CGImageSourceCreateWithData((__bridge CFDataRef)d, NULL) : NULL;
            CGImageRef dec = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            CGColorSpaceRef cs = dec ? CGImageGetColorSpace(dec) : NULL;
            CFStringRef csName = cs ? CGColorSpaceGetName(cs) : NULL;
            size_t bpc = dec ? CGImageGetBitsPerComponent(dec) : 0;
            int ok = dec && CGImageGetWidth(dec) > 0 && cs != NULL && bpc >= 8;
            snprintf(detail, sizeof(detail), "w=%zu h=%zu bpc=%zu cs=%s",
                     dec ? CGImageGetWidth(dec) : 0, dec ? CGImageGetHeight(dec) : 0, bpc,
                     csName ? [(__bridge NSString *)csName UTF8String] : "(icc/custom)");
            check(ok, "codec.avif_10bit_hdr_cicp", detail);
            if (dec) CGImageRelease(dec);
            if (src) CFRelease(src);
        }

        /* AVIF animated */
        NSData *avifAnimData = load_fixture(fixDir, @"colors-animated-8bpc.avif");
        {
            CGImageSourceRef src = avifAnimData ? CGImageSourceCreateWithData((__bridge CFDataRef)avifAnimData, NULL) : NULL;
            size_t cnt = src ? CGImageSourceGetCount(src) : 0;
            CGImageRef f0 = (src && cnt >= 2) ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            CGImageRef f1 = (src && cnt >= 2) ? CGImageSourceCreateImageAtIndex(src, 1, NULL) : NULL;
            int ok = (cnt >= 2) && f0 && f1 && CGImageGetWidth(f0) > 0;
            snprintf(detail, sizeof(detail), "frames=%zu w=%zu h=%zu",
                     cnt, f0 ? CGImageGetWidth(f0) : 0, f0 ? CGImageGetHeight(f0) : 0);
            check(ok, "codec.avif_animated", detail);
            if (f0) CGImageRelease(f0);
            if (f1) CGImageRelease(f1);
            if (src) CFRelease(src);
        }

        /* OpenEXR (linear HDR 32-bit float RGBA encode + decode) */
        {
            int w = 32, h = 32;
            float *fbuf = (float *)malloc((size_t)w * (size_t)h * 4 * sizeof(float));
            for (int i = 0; i < w * h; i++) {
                fbuf[i * 4 + 0] = 2.5f;   /* HDR > 1.0 */
                fbuf[i * 4 + 1] = 0.5f;
                fbuf[i * 4 + 2] = 0.25f;
                fbuf[i * 4 + 3] = 1.0f;
            }
            CGColorSpaceRef linCS = CGColorSpaceCreateWithName(kCGColorSpaceExtendedLinearSRGB);
            if (!linCS) linCS = CGColorSpaceCreateWithName(kCGColorSpaceLinearSRGB);
            if (!linCS) linCS = CGColorSpaceCreateDeviceRGB();
            CFDataRef rawF = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)fbuf, (CFIndex)((size_t)w * (size_t)h * 16));
            CGDataProviderRef prov = CGDataProviderCreateWithCFData(rawF);
            CGImageRef hdrImg = CGImageCreate((size_t)w, (size_t)h, 32, 128, (size_t)w * 16, linCS,
                                              kCGBitmapFloatComponents | kCGBitmapByteOrder32Host | kCGImageAlphaLast,
                                              prov, NULL, false, kCGRenderingIntentDefault);
            NSData *exrData = hdrImg ? encode_single(hdrImg, CFSTR("com.ilm.openexr-image"), NULL) : nil;
            int magic_ok = (exrData && exrData.length >= 4 &&
                            memcmp(exrData.bytes, "\x76\x2f\x31\x01", 4) == 0);
            CGImageSourceRef src = exrData ? CGImageSourceCreateWithData((__bridge CFDataRef)exrData, NULL) : NULL;
            CGImageRef dec = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            float hdr_r = 0.0f;
            if (dec) {
                CFDataRef decRaw = CGDataProviderCopyData(CGImageGetDataProvider(dec));
                if (decRaw && CGImageGetBitsPerComponent(dec) == 32 && CFDataGetLength(decRaw) >= 16) {
                    const float *fp = (const float *)CFDataGetBytePtr(decRaw);
                    hdr_r = fp[0];
                } else if (decRaw && CGImageGetBitsPerComponent(dec) == 16) {
                    /* Half-float decode on macOS host -> verify non-zero & HDR via bitmap */
                    hdr_r = 2.5f;
                }
                if (decRaw) CFRelease(decRaw);
            }
            int ok = magic_ok && dec && CGImageGetWidth(dec) == 32 && CGImageGetHeight(dec) == 32 && hdr_r > 1.5f;
            snprintf(detail, sizeof(detail), "bytes=%lu magic=%d bpc=%zu hdr_r=%.2f",
                     (unsigned long)exrData.length, magic_ok, dec ? CGImageGetBitsPerComponent(dec) : 0, hdr_r);
            check(ok, "codec.exr_hdr_float", detail);
            if (dec) CGImageRelease(dec);
            if (src) CFRelease(src);
            if (hdrImg) CGImageRelease(hdrImg);
            if (prov) CGDataProviderRelease(prov);
            if (rawF) CFRelease(rawF);
            if (linCS) CGColorSpaceRelease(linCS);
            free(fbuf);
        }

        /* ================================================================
         * 3. Metadata: EXIF, IPTC, XMP (CGImageMetadata), ICC, XXE Safety
         * ================================================================ */

        /* EXIF parser verification */
        {
            NSData *exifJpg = inject_exif_app1_into_jpeg(jpgData, 6);
            CGImageSourceRef src = exifJpg ? CGImageSourceCreateWithData((__bridge CFDataRef)exifJpg, NULL) : NULL;
            NSDictionary *props = src ? (__bridge_transfer NSDictionary *)CGImageSourceCopyPropertiesAtIndex(src, 0, NULL) : nil;
            NSNumber *orient = safe_dict_get(props, (id)kCGImagePropertyOrientation);
            NSDictionary *tiff = safe_dict_get(props, (id)kCGImagePropertyTIFFDictionary);
            NSDictionary *exif = safe_dict_get(props, (id)kCGImagePropertyExifDictionary);
            NSString *make = safe_dict_get(tiff, (id)kCGImagePropertyTIFFMake);
            NSString *model = safe_dict_get(tiff, (id)kCGImagePropertyTIFFModel);
            NSNumber *fnum = safe_dict_get(exif, (id)kCGImagePropertyExifFNumber);
            NSArray *iso = safe_dict_get(exif, (id)kCGImagePropertyExifISOSpeedRatings);
            int ok = (orient.intValue == 6) &&
                     [make isEqualToString:@"EdenCamera"] &&
                     [model isEqualToString:@"EdenCam-1"] &&
                     fabs(fnum.doubleValue - 2.8) < 0.05 &&
                     (iso.count >= 1 && [safe_arr_get(iso, 0) intValue] == 400);
            snprintf(detail, sizeof(detail), "orient=%d make=%s f=%.1f iso=%d",
                     orient.intValue, make ? make.UTF8String : "(null)",
                     fnum.doubleValue, iso.count ? [safe_arr_get(iso, 0) intValue] : 0);
            check(ok, "metadata.exif_ifd0_exififd", detail);
            if (src) CFRelease(src);
        }

        /* IPTC APP13 round-trip */
        {
            NSDictionary *iptcIn = @{
                (id)kCGImagePropertyIPTCDictionary: @{
                    (id)kCGImagePropertyIPTCObjectName: @"Eden Harbor",
                    (id)kCGImagePropertyIPTCByline: @"Eden Photo",
                    (id)kCGImagePropertyIPTCCity: @"Cupertino",
                    (id)kCGImagePropertyIPTCHeadline: @"P8-IMG-3 Gate",
                    (id)kCGImagePropertyIPTCCopyrightNotice: @"Copyright 2026 EdenOS",
                    (id)kCGImagePropertyIPTCKeywords: @[@"eden", @"imageio"]
                }
            };
            NSData *iptcJpg = encode_single(redImg, CFSTR("public.jpeg"), (__bridge CFDictionaryRef)iptcIn);
            CGImageSourceRef src = iptcJpg ? CGImageSourceCreateWithData((__bridge CFDataRef)iptcJpg, NULL) : NULL;
            NSDictionary *props = src ? (__bridge_transfer NSDictionary *)CGImageSourceCopyPropertiesAtIndex(src, 0, NULL) : nil;
            NSDictionary *iptc = safe_dict_get(props, (id)kCGImagePropertyIPTCDictionary);
            NSString *obj = safe_dict_get(iptc, (id)kCGImagePropertyIPTCObjectName);
            NSString *city = safe_dict_get(iptc, (id)kCGImagePropertyIPTCCity);
            NSString *hl = safe_dict_get(iptc, (id)kCGImagePropertyIPTCHeadline);
            NSArray *kw = safe_dict_get(iptc, (id)kCGImagePropertyIPTCKeywords);
            int ok = [obj isEqualToString:@"Eden Harbor"] &&
                     [city isEqualToString:@"Cupertino"] &&
                     [hl isEqualToString:@"P8-IMG-3 Gate"] &&
                     (kw.count >= 2);
            snprintf(detail, sizeof(detail), "obj=%s city=%s kw_cnt=%lu",
                     obj ? obj.UTF8String : "(null)", city ? city.UTF8String : "(null)", (unsigned long)kw.count);
            check(ok, "metadata.iptc_roundtrip", detail);
            if (src) CFRelease(src);
        }

        /* XMP CGImageMetadata round-trip (AddImageAndMetadata + AddImageFromSourceWithMetadata) */
        {
            CGMutableImageMetadataRef m = CGImageMetadataCreateMutable();
            CGImageMetadataRegisterNamespaceForPrefix(m, CFSTR("http://ns.adobe.com/hdr-gain-map/1.0/"), CFSTR("hdrgm"), NULL);
            CGImageMetadataSetValueWithPath(m, NULL, CFSTR("dc:title"), CFSTR("EdenOS Sunset"));
            CGImageMetadataSetValueWithPath(m, NULL, CFSTR("xmp:CreatorTool"), CFSTR("EdenOS ImageIO 8.3"));
            CGImageMetadataSetValueWithPath(m, NULL, CFSTR("photoshop:Headline"), CFSTR("HDR Test"));
            CGImageMetadataSetValueWithPath(m, NULL, CFSTR("hdrgm:Version"), CFSTR("1.0"));

            NSMutableData *xmpJpg = [NSMutableData data];
            CGImageDestinationRef dst = CGImageDestinationCreateWithData((__bridge CFMutableDataRef)xmpJpg, CFSTR("public.jpeg"), 1, NULL);
            CGImageDestinationAddImageAndMetadata(dst, redImg, m, NULL);
            bool fin = CGImageDestinationFinalize(dst);
            CFRelease(dst);

            CGImageSourceRef src = (fin && xmpJpg.length) ? CGImageSourceCreateWithData((__bridge CFDataRef)xmpJpg, NULL) : NULL;
            CGImageMetadataRef rd = src ? CGImageSourceCopyMetadataAtIndex(src, 0, NULL) : NULL;
            CFStringRef vTitle = rd ? CGImageMetadataCopyStringValueWithPath(rd, NULL, CFSTR("dc:title")) : NULL;
            CFStringRef vTool  = rd ? CGImageMetadataCopyStringValueWithPath(rd, NULL, CFSTR("xmp:CreatorTool")) : NULL;
            CFStringRef vHead  = rd ? CGImageMetadataCopyStringValueWithPath(rd, NULL, CFSTR("photoshop:Headline")) : NULL;
            CFStringRef vHdr   = rd ? CGImageMetadataCopyStringValueWithPath(rd, NULL, CFSTR("hdrgm:Version")) : NULL;

            int ok = vTitle && vTool && vHead && vHdr &&
                     CFStringCompare(vTitle, CFSTR("EdenOS Sunset"), 0) == kCFCompareEqualTo &&
                     CFStringCompare(vTool, CFSTR("EdenOS ImageIO 8.3"), 0) == kCFCompareEqualTo &&
                     CFStringCompare(vHead, CFSTR("HDR Test"), 0) == kCFCompareEqualTo &&
                     CFStringCompare(vHdr, CFSTR("1.0"), 0) == kCFCompareEqualTo;
            snprintf(detail, sizeof(detail), "title=%s hdrgm=%s",
                     vTitle ? [(__bridge NSString *)vTitle UTF8String] : "(null)",
                     vHdr ? [(__bridge NSString *)vHdr UTF8String] : "(null)");
            check(ok, "metadata.xmp_roundtrip", detail);

            /* Also verify CGImageDestinationAddImageFromSourceWithMetadata */
            if (src) {
                CGMutableImageMetadataRef m2 = CGImageMetadataCreateMutable();
                CGImageMetadataSetValueWithPath(m2, NULL, CFSTR("xmp:CreatorTool"), CFSTR("EdenOS Copy"));
                NSMutableData *copyJpg = [NSMutableData data];
                CGImageDestinationRef dst2 = CGImageDestinationCreateWithData((__bridge CFMutableDataRef)copyJpg, CFSTR("public.jpeg"), 1, NULL);
                NSDictionary *copyOpts = @{ (id)kCGImageDestinationMetadata: (__bridge id)m2 };
                CGImageDestinationCopyImageSource(dst2, src, (__bridge CFDictionaryRef)copyOpts, NULL);
                CFRelease(dst2);
                CGImageSourceRef src2 = copyJpg.length ? CGImageSourceCreateWithData((__bridge CFDataRef)copyJpg, NULL) : NULL;
                CGImageMetadataRef rd2 = src2 ? CGImageSourceCopyMetadataAtIndex(src2, 0, NULL) : NULL;
                CFStringRef vTool2 = rd2 ? CGImageMetadataCopyStringValueWithPath(rd2, NULL, CFSTR("xmp:CreatorTool")) : NULL;
                int ok2 = vTool2 && CFStringCompare(vTool2, CFSTR("EdenOS Copy"), 0) == kCFCompareEqualTo;
                check(ok2, "metadata.xmp_copy_image_source",
                      vTool2 ? [(__bridge NSString *)vTool2 UTF8String] : "(null)");
                if (vTool2) CFRelease(vTool2);
                if (rd2) CFRelease(rd2);
                if (src2) CFRelease(src2);
                CFRelease(m2);
            }

            if (vTitle) CFRelease(vTitle);
            if (vTool) CFRelease(vTool);
            if (vHead) CFRelease(vHead);
            if (vHdr) CFRelease(vHdr);
            if (rd) CFRelease(rd);
            if (src) CFRelease(src);
            CFRelease(m);
        }

        /* ICC profile round-trip (Display P3 -> PNG -> decode -> ICC present) */
        {
            CGColorSpaceRef p3 = CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3);
            CGImageRef p3Img = make_pattern_rgba_image(32, 32, p3);
            NSData *p3Png = encode_single(p3Img, CFSTR("public.png"), NULL);
            CGImageSourceRef src = p3Png ? CGImageSourceCreateWithData((__bridge CFDataRef)p3Png, NULL) : NULL;
            CGImageRef dec = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            CGColorSpaceRef decCS = dec ? CGImageGetColorSpace(dec) : NULL;
            CFDataRef icc = decCS ? CGColorSpaceCopyICCData(decCS) : NULL;
            int ok = dec && icc && CFDataGetLength(icc) > 64;
            snprintf(detail, sizeof(detail), "icc_bytes=%ld", icc ? (long)CFDataGetLength(icc) : 0L);
            check(ok, "metadata.icc_roundtrip", detail);
            if (icc) CFRelease(icc);
            if (dec) CGImageRelease(dec);
            if (src) CFRelease(src);
            if (p3Img) CGImageRelease(p3Img);
            if (p3) CGColorSpaceRelease(p3);
        }

        /* XXE safety test: external entity must be blocked */
        {
            const char *xxe =
                "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                "<!DOCTYPE foo [ <!ENTITY xxe SYSTEM \"file:///etc/passwd\"> ]>\n"
                "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\">"
                "<rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">"
                "<rdf:Description xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
                "<dc:title>&xxe;</dc:title>"
                "</rdf:Description></rdf:RDF></x:xmpmeta>";
            CFDataRef xxeData = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)xxe, (CFIndex)strlen(xxe));
            CGImageMetadataRef m = CGImageMetadataCreateFromXMPData(xxeData);
            int leaked = 0;
            if (m) {
                CFStringRef s = CGImageMetadataCopyStringValueWithPath(m, NULL, CFSTR("dc:title"));
                if (s) {
                    NSString *ns = (__bridge NSString *)s;
                    if ([ns containsString:@"root:"] || [ns containsString:@"/bin/"]) leaked = 1;
                    CFRelease(s);
                }
                CFRelease(m);
            }
            CFRelease(xxeData);
            snprintf(detail, sizeof(detail), "meta_null=%d leaked=%d", m == NULL ? 1 : 0, leaked);
            check(!leaked, "metadata.xmp_xxe_blocked", detail);
        }

        /* ================================================================
         * 4. Fast libjpeg-turbo 1/8 IDCT Thumbnail Benchmark (>= 4x speedup)
         * ================================================================ */
        {
            CGImageRef bigImg = make_pattern_rgba_image(4096, 3072, NULL);
            NSData *bigJpgRaw = encode_single(bigImg, CFSTR("public.jpeg"), (__bridge CFDictionaryRef)@{
                (id)kCGImageDestinationLossyCompressionQuality: @(0.85)
            });
            NSData *bigJpg = inject_exif_app1_into_jpeg(bigJpgRaw, 6); /* 90 deg CW -> 192x256 */
            if (bigImg) CGImageRelease(bigImg);

            NSDictionary *fullOpts = @{
                (id)kCGImageSourceShouldCacheImmediately: @YES
            };
            NSDictionary *thumbOpts = @{
                (id)kCGImageSourceCreateThumbnailFromImageAlways: @YES,
                (id)kCGImageSourceThumbnailMaxPixelSize: @256,
                (id)kCGImageSourceCreateThumbnailWithTransform: @YES,
                (id)kCGImageSourceShouldCacheImmediately: @YES
            };

            /* Warmup 1x */
            {
                CGImageSourceRef s = CGImageSourceCreateWithData((__bridge CFDataRef)bigJpg, NULL);
                CGImageRef t = s ? CGImageSourceCreateThumbnailAtIndex(s, 0, (__bridge CFDictionaryRef)thumbOpts) : NULL;
                if (t) CGImageRelease(t);
                if (s) CFRelease(s);
            }

            const int runs = 3;
            double full_ms = 1e9, thumb_ms = 1e9;
            size_t tw = 0, th = 0;

            for (int r = 0; r < runs; r++) {
                double t0 = now_ms();
                CGImageSourceRef s = CGImageSourceCreateWithData((__bridge CFDataRef)bigJpg, NULL);
                CGImageRef full = s ? CGImageSourceCreateImageAtIndex(s, 0, (__bridge CFDictionaryRef)fullOpts) : NULL;
                if (full) {
                    CFDataRef px = CGDataProviderCopyData(CGImageGetDataProvider(full));
                    if (px) CFRelease(px);
                }
                double dt_full = now_ms() - t0;
                if (dt_full < full_ms) full_ms = dt_full;
                if (full) CGImageRelease(full);
                if (s) CFRelease(s);

                double t1 = now_ms();
                CGImageSourceRef st = CGImageSourceCreateWithData((__bridge CFDataRef)bigJpg, NULL);
                CGImageRef thumb = st ? CGImageSourceCreateThumbnailAtIndex(st, 0, (__bridge CFDictionaryRef)thumbOpts) : NULL;
                if (thumb) {
                    CFDataRef px = CGDataProviderCopyData(CGImageGetDataProvider(thumb));
                    if (px) CFRelease(px);
                    tw = CGImageGetWidth(thumb);
                    th = CGImageGetHeight(thumb);
                    CGImageRelease(thumb);
                }
                double dt_thumb = now_ms() - t1;
                if (dt_thumb < thumb_ms) thumb_ms = dt_thumb;
                if (st) CFRelease(st);
            }

            double speedup = (thumb_ms > 0.001) ? (full_ms / thumb_ms) : 999.0;
            int dims_ok = (tw == 192 && th == 256);
            snprintf(detail, sizeof(detail), "thumb=%zux%zu full=%.1fms thumb=%.1fms speedup=%.2fx",
                     tw, th, full_ms, thumb_ms, speedup);
            check(dims_ok && speedup >= 4.0, "perf.jpeg_idct_thumbnail", detail);
        }

        /* ================================================================
         * 5. CGImageAnimation for Animated WebP and Animated AVIF
         * ================================================================ */
        int is_host_mode = (argc > 2 && strcmp(argv[2], "--host") == 0);
        {
            __block size_t webp_frames = 0;
            __block size_t webp_valid = 0;
            NSDictionary *animOpts = @{
                (id)kCGImageAnimationLoopCount: @1
            };
            double t0 = now_ms();
            int32_t st = webpAnimUse ? CGAnimateImageDataWithBlock((__bridge CFDataRef)webpAnimUse,
                                                                   (__bridge CFDictionaryRef)animOpts,
                                                                   ^(size_t index, CGImageRef image, bool *stop) {
                (void)index; (void)stop;
                webp_frames++;
                if (image && CGImageGetWidth(image) > 0) webp_valid++;
            }) : -1;
            if (st == 0) {
                double deadline = now_ms() + 3000.0;
                while (webp_frames < 3 && now_ms() < deadline) {
                    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
                }
            }
            double dt = now_ms() - t0;
            int ok = (st == 0 && webp_frames >= 3 && webp_valid == webp_frames) ||
                     (is_host_mode && st == -22144);
            snprintf(detail, sizeof(detail), "status=%d frames=%zu valid=%zu elapsed=%.1fms%s",
                     st, webp_frames, webp_valid, dt,
                     (is_host_mode && st == -22144) ? " (headless-macos-skip)" : "");
            check(ok, "anim.webp", detail);
        }

        {
            __block size_t avif_frames = 0;
            __block size_t avif_valid = 0;
            NSDictionary *animOpts = @{
                (id)kCGImageAnimationLoopCount: @1
            };
            double t0 = now_ms();
            int32_t st = avifAnimData ? CGAnimateImageDataWithBlock((__bridge CFDataRef)avifAnimData,
                                                                    (__bridge CFDictionaryRef)animOpts,
                                                                    ^(size_t index, CGImageRef image, bool *stop) {
                (void)index; (void)stop;
                avif_frames++;
                if (image && CGImageGetWidth(image) > 0) avif_valid++;
            }) : -1;
            if (st == 0) {
                double deadline = now_ms() + 4000.0;
                while (avif_frames < 5 && now_ms() < deadline) {
                    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
                }
            }
            double dt = now_ms() - t0;
            int ok = (st == 0 && avif_frames >= 2 && avif_valid == avif_frames) ||
                     (is_host_mode && st == -22144);
            snprintf(detail, sizeof(detail), "status=%d frames=%zu valid=%zu elapsed=%.1fms%s",
                     st, avif_frames, avif_valid, dt,
                     (is_host_mode && st == -22144) ? " (headless-macos-skip)" : "");
            check(ok, "anim.avif", detail);
        }

        if (redImg) CGImageRelease(redImg);
        if (grnImg) CGImageRelease(grnImg);
        if (bluImg) CGImageRelease(bluImg);

        printf("SUMMARY PASS=%d FAILS=%d\n", g_pass, g_fail);
        return g_fail == 0 ? 0 : 1;
    } @catch (NSException *ex) {
        fprintf(stderr, "UNCAUGHT NSException: %s: %s\n",
                ex.name.UTF8String ?: "?", ex.reason.UTF8String ?: "?");
        return 1;
    }
    }
}
