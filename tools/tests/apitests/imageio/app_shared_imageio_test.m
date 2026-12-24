/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_imageio_test.m
 * Differential macOS parity probe for APP-SHARED-IMAGEIO-1.
 * Covers ImageIO CGImageSource / CGImageDestination APIs and property keys
 * imported by Firefox 162.0.1, iTerm2 3.7.10, and CotEditor 7.2.1.
 */

#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void emit_check_str(const char *key, const char *val) {
    g_checks++;
    printf("CHECK %s: %s\n", key, val ? val : "<null>");
}

static void emit_check_int(const char *key, long long val) {
    g_checks++;
    printf("CHECK %s: %lld\n", key, val);
}

static void emit_cfstr(const char *key, CFStringRef s) {
    if (!s) {
        emit_check_str(key, "<null>");
        return;
    }
    char buf[256];
    if (CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        emit_check_str(key, buf);
    } else {
        emit_check_str(key, "<unconvertible>");
    }
}

static void emit_dict_int(const char *key, CFDictionaryRef dict, CFStringRef propKey) {
    if (!dict || !propKey) {
        emit_check_str(key, "<missing>");
        return;
    }
    CFTypeRef v = CFDictionaryGetValue(dict, propKey);
    if (!v) {
        emit_check_str(key, "<missing>");
        return;
    }
    if (CFGetTypeID(v) == CFNumberGetTypeID()) {
        double d = 0.0;
        CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &d);
        emit_check_int(key, llround(d));
    } else {
        emit_check_str(key, "<non-number>");
    }
}

static CGImageRef create_test_image(size_t w, size_t h, BOOL withAlpha) {
    size_t bpr = w * 4;
    uint8_t *buf = (uint8_t *)calloc(h, bpr);
    if (!buf) {
        return NULL;
    }
    for (size_t y = 0; y < h; y++) {
        for (size_t x = 0; x < w; x++) {
            uint8_t *px = buf + y * bpr + x * 4;
            if (y < h / 2 && x < w / 2) {
                /* Top-left: red */
                px[0] = 220;
                px[1] = 40;
                px[2] = 30;
                px[3] = 255;
            } else if (y < h / 2 && x >= w / 2) {
                /* Top-right: green */
                px[0] = 30;
                px[1] = 200;
                px[2] = 50;
                px[3] = 255;
            } else if (y >= h / 2 && x < w / 2) {
                /* Bottom-left: blue */
                px[0] = 40;
                px[1] = 60;
                px[2] = 230;
                px[3] = 255;
            } else {
                /* Bottom-right: warm yellow (opaque or semi-transparent) */
                px[0] = 240;
                px[1] = 200;
                px[2] = 40;
                px[3] = withAlpha ? 180 : 255;
            }
        }
    }
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (!cs) {
        cs = CGColorSpaceCreateDeviceRGB();
    }
    CGBitmapInfo bi = (CGBitmapInfo)((withAlpha ? kCGImageAlphaLast : kCGImageAlphaNoneSkipLast) |
                                     kCGBitmapByteOrder32Big);
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, buf, (CFIndex)(h * bpr));
    free(buf);
    if (!data) {
        CGColorSpaceRelease(cs);
        return NULL;
    }
    CGDataProviderRef dp = CGDataProviderCreateWithCFData(data);
    CFRelease(data);
    CGImageRef img = NULL;
    if (dp) {
        img = CGImageCreate(w, h, 8, 32, bpr, cs, bi, dp, NULL, false, kCGRenderingIntentDefault);
        CGDataProviderRelease(dp);
    }
    CGColorSpaceRelease(cs);
    return img;
}

static BOOL read_rgba_pixel(CGImageRef img, size_t x, size_t y, uint8_t out[4]) {
    if (!img) {
        return NO;
    }
    size_t w = CGImageGetWidth(img);
    size_t h = CGImageGetHeight(img);
    if (x >= w || y >= h) {
        return NO;
    }
    uint8_t *buf = (uint8_t *)calloc(w * h, 4);
    if (!buf) {
        return NO;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        buf, w, h, 8, w * 4, cs,
        (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big));
    CGColorSpaceRelease(cs);
    if (!ctx) {
        free(buf);
        return NO;
    }
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), img);
    CGContextRelease(ctx);
    memcpy(out, buf + (y * w + x) * 4, 4);
    free(buf);
    return YES;
}

static void test_constants(void) {
    emit_cfstr("const.ShouldAllowFloat", kCGImageSourceShouldAllowFloat);
    emit_cfstr("const.TypeIdentifierHint", kCGImageSourceTypeIdentifierHint);
    emit_cfstr("const.PixelWidth", kCGImagePropertyPixelWidth);
    emit_cfstr("const.PixelHeight", kCGImagePropertyPixelHeight);
    emit_cfstr("const.DPIWidth", kCGImagePropertyDPIWidth);
    emit_cfstr("const.DPIHeight", kCGImagePropertyDPIHeight);
    emit_cfstr("const.Orientation", kCGImagePropertyOrientation);
    emit_cfstr("const.PNGDictionary", kCGImagePropertyPNGDictionary);
    emit_cfstr("const.PNGInterlaceType", kCGImagePropertyPNGInterlaceType);
}

static void test_png_data_roundtrip(void) {
    CGImageRef img = create_test_image(16, 12, NO);
    emit_check_int("png.data.src_img_nonnull", img != NULL ? 1 : 0);
    if (!img) {
        g_fails++;
        return;
    }

    CFMutableDataRef pngData = CFDataCreateMutable(kCFAllocatorDefault, 0);
    CGImageDestinationRef dst =
        CGImageDestinationCreateWithData(pngData, CFSTR("public.png"), 1, NULL);
    emit_check_int("png.data.dst_nonnull", dst != NULL ? 1 : 0);

    NSDictionary *pngSub = @{
        (__bridge NSString *)kCGImagePropertyPNGInterlaceType : @0,
    };
    NSDictionary *props = @{
        (__bridge NSString *)kCGImagePropertyDPIWidth : @144,
        (__bridge NSString *)kCGImagePropertyDPIHeight : @144,
        (__bridge NSString *)kCGImagePropertyPNGDictionary : pngSub,
    };
    CGImageDestinationAddImage(dst, img, (__bridge CFDictionaryRef)props);
    bool fin = CGImageDestinationFinalize(dst);
    emit_check_int("png.data.finalize", fin ? 1 : 0);
    CFIndex len = CFDataGetLength(pngData);
    emit_check_int("png.data.nonempty", len > 32 ? 1 : 0);
    const uint8_t *bytes = CFDataGetBytePtr(pngData);
    int hasPngMagic = (len >= 8 && memcmp(bytes, "\x89PNG\r\n\x1a\n", 8) == 0) ? 1 : 0;
    emit_check_int("png.data.magic", hasPngMagic);

    /* TypeID checks using live dst & src */
    NSDictionary *srcOpts = @{
        (__bridge NSString *)kCGImageSourceTypeIdentifierHint : @"public.png",
        (__bridge NSString *)kCGImageSourceShouldAllowFloat : @YES,
    };
    CGImageSourceRef src = CGImageSourceCreateWithData(pngData, (__bridge CFDictionaryRef)srcOpts);
    emit_check_int("png.data.src_nonnull", src != NULL ? 1 : 0);

    CFTypeID srcTID = CGImageSourceGetTypeID();
    CFTypeID dstTID = CGImageDestinationGetTypeID();
    emit_check_int("typeid.src_nonzero", srcTID != 0 ? 1 : 0);
    emit_check_int("typeid.dst_nonzero", dstTID != 0 ? 1 : 0);
    emit_check_int("typeid.distinct_src_dst", srcTID != dstTID ? 1 : 0);
    emit_check_int("typeid.src_matches_cfgettypeid", (src && CFGetTypeID(src) == srcTID) ? 1 : 0);
    emit_check_int("typeid.dst_matches_cfgettypeid", (dst && CFGetTypeID(dst) == dstTID) ? 1 : 0);
    emit_check_int("typeid.src_ne_cfdata", (src && CFGetTypeID(src) != CFDataGetTypeID()) ? 1 : 0);
    emit_check_int("typeid.dst_ne_cfdata", (dst && CFGetTypeID(dst) != CFDataGetTypeID()) ? 1 : 0);

    if (src) {
        emit_cfstr("png.data.type", CGImageSourceGetType(src));
        emit_check_int("png.data.count", (long long)CGImageSourceGetCount(src));

        CFDictionaryRef readProps = CGImageSourceCopyPropertiesAtIndex(src, 0, NULL);
        emit_check_int("png.data.props_nonnull", readProps != NULL ? 1 : 0);
        if (readProps) {
            emit_dict_int("png.data.width", readProps, kCGImagePropertyPixelWidth);
            emit_dict_int("png.data.height", readProps, kCGImagePropertyPixelHeight);
            emit_dict_int("png.data.dpi_w", readProps, kCGImagePropertyDPIWidth);
            emit_dict_int("png.data.dpi_h", readProps, kCGImagePropertyDPIHeight);
            CFDictionaryRef readPngSub =
                (CFDictionaryRef)CFDictionaryGetValue(readProps, kCGImagePropertyPNGDictionary);
            emit_check_int("png.data.pngdict_nonnull", readPngSub != NULL ? 1 : 0);
            emit_dict_int("png.data.interlace", readPngSub, kCGImagePropertyPNGInterlaceType);
            CFRelease(readProps);
        }

        NSDictionary *imgOpts = @{
            (__bridge NSString *)kCGImageSourceShouldAllowFloat : @YES,
        };
        CGImageRef decoded =
            CGImageSourceCreateImageAtIndex(src, 0, (__bridge CFDictionaryRef)imgOpts);
        emit_check_int("png.data.decoded_nonnull", decoded != NULL ? 1 : 0);
        if (decoded) {
            emit_check_int("png.data.decoded_w", (long long)CGImageGetWidth(decoded));
            emit_check_int("png.data.decoded_h", (long long)CGImageGetHeight(decoded));
            uint8_t tl[4] = {0}, tr[4] = {0}, bl[4] = {0}, br[4] = {0};
            read_rgba_pixel(decoded, 2, 2, tl);
            read_rgba_pixel(decoded, 12, 2, tr);
            read_rgba_pixel(decoded, 2, 9, bl);
            read_rgba_pixel(decoded, 12, 9, br);
            emit_check_int("png.data.px_tl_exact",
                           (tl[0] == 220 && tl[1] == 40 && tl[2] == 30 && tl[3] == 255) ? 1 : 0);
            emit_check_int("png.data.px_tr_exact",
                           (tr[0] == 30 && tr[1] == 200 && tr[2] == 50 && tr[3] == 255) ? 1 : 0);
            emit_check_int("png.data.px_bl_exact",
                           (bl[0] == 40 && bl[1] == 60 && bl[2] == 230 && bl[3] == 255) ? 1 : 0);
            emit_check_int("png.data.px_br_exact",
                           (br[0] == 240 && br[1] == 200 && br[2] == 40 && br[3] == 255) ? 1 : 0);
            CGImageRelease(decoded);
        }

        /* Out-of-range index on valid 1-image source */
        CFDictionaryRef oorProps1 = CGImageSourceCopyPropertiesAtIndex(src, 1, NULL);
        CFDictionaryRef oorProps99 = CGImageSourceCopyPropertiesAtIndex(src, 99, NULL);
        CGImageRef oorImg1 = CGImageSourceCreateImageAtIndex(src, 1, NULL);
        CGImageRef oorImg99 = CGImageSourceCreateImageAtIndex(src, 99, NULL);
        emit_check_int("edge.oor_props_1_null", oorProps1 == NULL ? 1 : 0);
        emit_check_int("edge.oor_props_99_null", oorProps99 == NULL ? 1 : 0);
        emit_check_int("edge.oor_img_1_null", oorImg1 == NULL ? 1 : 0);
        emit_check_int("edge.oor_img_99_null", oorImg99 == NULL ? 1 : 0);
        if (oorProps1)
            CFRelease(oorProps1);
        if (oorProps99)
            CFRelease(oorProps99);
        if (oorImg1)
            CGImageRelease(oorImg1);
        if (oorImg99)
            CGImageRelease(oorImg99);

        CFRelease(src);
    }

    /* Double finalize parity */
    bool fin2 = CGImageDestinationFinalize(dst);
    emit_check_int("edge.double_finalize_ret", fin2 ? 1 : 0);
    emit_check_int("edge.double_finalize_datalen_zero", CFDataGetLength(pngData) == 0 ? 1 : 0);

    CFRelease(dst);
    CFRelease(pngData);
    CGImageRelease(img);
}

static void test_png_url_roundtrip(void) {
    char path[256];
    snprintf(path, sizeof(path), "/tmp/app_shared_imageio_png_%d.png", (int)getpid());
    unlink(path);
    NSURL *url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path]];

    CGImageRef img = create_test_image(24, 16, YES);
    CGImageDestinationRef dst =
        CGImageDestinationCreateWithURL((__bridge CFURLRef)url, CFSTR("public.png"), 1, NULL);
    emit_check_int("png.url.dst_nonnull", dst != NULL ? 1 : 0);

    NSDictionary *props = @{
        (__bridge NSString *)kCGImagePropertyDPIWidth : @300,
        (__bridge NSString *)kCGImagePropertyDPIHeight : @150,
        (__bridge NSString *)kCGImagePropertyPNGDictionary : @{
            (__bridge NSString *)kCGImagePropertyPNGInterlaceType : @0,
        },
    };
    CGImageDestinationAddImage(dst, img, (__bridge CFDictionaryRef)props);
    bool fin = CGImageDestinationFinalize(dst);
    emit_check_int("png.url.finalize", fin ? 1 : 0);
    CFRelease(dst);
    CGImageRelease(img);

    NSDictionary *srcOpts = @{
        (__bridge NSString *)kCGImageSourceTypeIdentifierHint : @"public.png",
    };
    CGImageSourceRef src =
        CGImageSourceCreateWithURL((__bridge CFURLRef)url, (__bridge CFDictionaryRef)srcOpts);
    emit_check_int("png.url.src_nonnull", src != NULL ? 1 : 0);
    if (src) {
        emit_cfstr("png.url.type", CGImageSourceGetType(src));
        emit_check_int("png.url.count", (long long)CGImageSourceGetCount(src));
        CFDictionaryRef readProps = CGImageSourceCopyPropertiesAtIndex(src, 0, NULL);
        if (readProps) {
            emit_dict_int("png.url.width", readProps, kCGImagePropertyPixelWidth);
            emit_dict_int("png.url.height", readProps, kCGImagePropertyPixelHeight);
            emit_dict_int("png.url.dpi_w", readProps, kCGImagePropertyDPIWidth);
            emit_dict_int("png.url.dpi_h", readProps, kCGImagePropertyDPIHeight);
            CFDictionaryRef readPngSub =
                (CFDictionaryRef)CFDictionaryGetValue(readProps, kCGImagePropertyPNGDictionary);
            emit_dict_int("png.url.interlace", readPngSub, kCGImagePropertyPNGInterlaceType);
            CFRelease(readProps);
        }
        CGImageRef decoded = CGImageSourceCreateImageAtIndex(src, 0, NULL);
        emit_check_int("png.url.decoded_nonnull", decoded != NULL ? 1 : 0);
        if (decoded) {
            emit_check_int("png.url.decoded_w", (long long)CGImageGetWidth(decoded));
            emit_check_int("png.url.decoded_h", (long long)CGImageGetHeight(decoded));
            uint8_t tl[4] = {0};
            read_rgba_pixel(decoded, 2, 2, tl);
            emit_check_int("png.url.px_tl_red",
                           (tl[0] == 220 && tl[1] == 40 && tl[2] == 30) ? 1 : 0);
            CGImageRelease(decoded);
        }
        CFRelease(src);
    }
    unlink(path);
}

static void test_jpeg_roundtrip(void) {
    /* 1. JPEG via CFMutableDataRef with orientation = 6 */
    CGImageRef img = create_test_image(32, 24, NO);
    CFMutableDataRef jpgData = CFDataCreateMutable(kCFAllocatorDefault, 0);
    CGImageDestinationRef dst =
        CGImageDestinationCreateWithData(jpgData, CFSTR("public.jpeg"), 1, NULL);
    emit_check_int("jpeg.data.dst_nonnull", dst != NULL ? 1 : 0);

    NSDictionary *props = @{
        (__bridge NSString *)kCGImagePropertyOrientation : @6,
        (__bridge NSString *)kCGImageDestinationLossyCompressionQuality : @0.95,
    };
    CGImageDestinationAddImage(dst, img, (__bridge CFDictionaryRef)props);
    bool fin = CGImageDestinationFinalize(dst);
    emit_check_int("jpeg.data.finalize", fin ? 1 : 0);
    CFIndex len = CFDataGetLength(jpgData);
    emit_check_int("jpeg.data.nonempty", len > 64 ? 1 : 0);
    const uint8_t *bytes = CFDataGetBytePtr(jpgData);
    emit_check_int("jpeg.data.magic", (len >= 2 && bytes[0] == 0xFF && bytes[1] == 0xD8) ? 1 : 0);
    CFRelease(dst);

    NSDictionary *srcOpts = @{
        (__bridge NSString *)kCGImageSourceTypeIdentifierHint : @"public.jpeg",
        (__bridge NSString *)kCGImageSourceShouldAllowFloat : @NO,
    };
    CGImageSourceRef src = CGImageSourceCreateWithData(jpgData, (__bridge CFDictionaryRef)srcOpts);
    emit_check_int("jpeg.data.src_nonnull", src != NULL ? 1 : 0);
    if (src) {
        emit_cfstr("jpeg.data.type", CGImageSourceGetType(src));
        emit_check_int("jpeg.data.count", (long long)CGImageSourceGetCount(src));
        CFDictionaryRef readProps = CGImageSourceCopyPropertiesAtIndex(src, 0, NULL);
        emit_check_int("jpeg.data.props_nonnull", readProps != NULL ? 1 : 0);
        if (readProps) {
            emit_dict_int("jpeg.data.width", readProps, kCGImagePropertyPixelWidth);
            emit_dict_int("jpeg.data.height", readProps, kCGImagePropertyPixelHeight);
            emit_dict_int("jpeg.data.orientation", readProps, kCGImagePropertyOrientation);
            CFRelease(readProps);
        }
        CGImageRef decoded = CGImageSourceCreateImageAtIndex(src, 0, NULL);
        emit_check_int("jpeg.data.decoded_nonnull", decoded != NULL ? 1 : 0);
        if (decoded) {
            emit_check_int("jpeg.data.decoded_w", (long long)CGImageGetWidth(decoded));
            emit_check_int("jpeg.data.decoded_h", (long long)CGImageGetHeight(decoded));
            uint8_t tl[4] = {0}, tr[4] = {0}, bl[4] = {0};
            read_rgba_pixel(decoded, 4, 4, tl);
            read_rgba_pixel(decoded, 26, 4, tr);
            read_rgba_pixel(decoded, 4, 18, bl);
            emit_check_int("jpeg.data.px_tl_redish",
                           (tl[0] > 170 && tl[1] < 90 && tl[2] < 90) ? 1 : 0);
            emit_check_int("jpeg.data.px_tr_greenish",
                           (tr[1] > 150 && tr[0] < 90 && tr[2] < 100) ? 1 : 0);
            emit_check_int("jpeg.data.px_bl_blueish",
                           (bl[2] > 170 && bl[0] < 90 && bl[1] < 110) ? 1 : 0);
            CGImageRelease(decoded);
        }
        CFRelease(src);
    }
    CFRelease(jpgData);

    /* 2. JPEG via CFURLRef with orientation = 3 */
    char path[256];
    snprintf(path, sizeof(path), "/tmp/app_shared_imageio_jpg_%d.jpg", (int)getpid());
    unlink(path);
    NSURL *url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path]];

    CGImageDestinationRef udst =
        CGImageDestinationCreateWithURL((__bridge CFURLRef)url, CFSTR("public.jpeg"), 1, NULL);
    emit_check_int("jpeg.url.dst_nonnull", udst != NULL ? 1 : 0);
    NSDictionary *uprops = @{
        (__bridge NSString *)kCGImagePropertyOrientation : @3,
    };
    CGImageDestinationAddImage(udst, img, (__bridge CFDictionaryRef)uprops);
    emit_check_int("jpeg.url.finalize", CGImageDestinationFinalize(udst) ? 1 : 0);
    CFRelease(udst);
    CGImageRelease(img);

    CGImageSourceRef usrc = CGImageSourceCreateWithURL((__bridge CFURLRef)url, NULL);
    emit_check_int("jpeg.url.src_nonnull", usrc != NULL ? 1 : 0);
    if (usrc) {
        emit_cfstr("jpeg.url.type", CGImageSourceGetType(usrc));
        emit_check_int("jpeg.url.count", (long long)CGImageSourceGetCount(usrc));
        CFDictionaryRef rp = CGImageSourceCopyPropertiesAtIndex(usrc, 0, NULL);
        if (rp) {
            emit_dict_int("jpeg.url.width", rp, kCGImagePropertyPixelWidth);
            emit_dict_int("jpeg.url.height", rp, kCGImagePropertyPixelHeight);
            emit_dict_int("jpeg.url.orientation", rp, kCGImagePropertyOrientation);
            CFRelease(rp);
        }
        CGImageRef dec = CGImageSourceCreateImageAtIndex(usrc, 0, NULL);
        emit_check_int("jpeg.url.decoded_nonnull", dec != NULL ? 1 : 0);
        if (dec) {
            emit_check_int("jpeg.url.decoded_w", (long long)CGImageGetWidth(dec));
            emit_check_int("jpeg.url.decoded_h", (long long)CGImageGetHeight(dec));
            CGImageRelease(dec);
        }
        CFRelease(usrc);
    }
    unlink(path);
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnonnull"
static void test_error_edges(void) {
    /* NULL data */
    CGImageSourceRef sNull = CGImageSourceCreateWithData(NULL, NULL);
    emit_check_int("edge.src_null_data_is_null", sNull == NULL ? 1 : 0);
    if (sNull)
        CFRelease(sNull);

    /* Empty data */
    CFDataRef empty = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)"", 0);
    CGImageSourceRef sEmpty = CGImageSourceCreateWithData(empty, NULL);
    emit_check_int("edge.src_empty_nonnull", sEmpty != NULL ? 1 : 0);
    if (sEmpty) {
        emit_cfstr("edge.src_empty_type", CGImageSourceGetType(sEmpty));
        emit_check_int("edge.src_empty_count", (long long)CGImageSourceGetCount(sEmpty));
        CFDictionaryRef ep = CGImageSourceCopyPropertiesAtIndex(sEmpty, 0, NULL);
        CGImageRef ei = CGImageSourceCreateImageAtIndex(sEmpty, 0, NULL);
        emit_check_int("edge.src_empty_props_null", ep == NULL ? 1 : 0);
        emit_check_int("edge.src_empty_img_null", ei == NULL ? 1 : 0);
        if (ep)
            CFRelease(ep);
        if (ei)
            CGImageRelease(ei);
        CFRelease(sEmpty);
    }
    CFRelease(empty);

    /* Truncated / garbage data */
    const uint8_t garbage[] = "NOT_AN_IMAGE_AT_ALL";
    CFDataRef garData = CFDataCreate(kCFAllocatorDefault, garbage, (CFIndex)sizeof(garbage));
    CGImageSourceRef sGar = CGImageSourceCreateWithData(garData, NULL);
    emit_check_int("edge.src_garbage_nonnull", sGar != NULL ? 1 : 0);
    if (sGar) {
        emit_cfstr("edge.src_garbage_type", CGImageSourceGetType(sGar));
        emit_check_int("edge.src_garbage_count", (long long)CGImageSourceGetCount(sGar));
        CGImageRef gi = CGImageSourceCreateImageAtIndex(sGar, 0, NULL);
        emit_check_int("edge.src_garbage_img_null", gi == NULL ? 1 : 0);
        if (gi)
            CGImageRelease(gi);
        CFRelease(sGar);
    }
    CFRelease(garData);

    /* Truncated PNG (only magic + partial IHDR, no IDAT) */
    const uint8_t truncPng[16] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n',
                                  0,    0,   0,   13,  'I',  'H',  'D',  'R'};
    CFDataRef truncData = CFDataCreate(kCFAllocatorDefault, truncPng, (CFIndex)sizeof(truncPng));
    CGImageSourceRef sTrunc = CGImageSourceCreateWithData(truncData, NULL);
    emit_check_int("edge.src_trunc_png_nonnull", sTrunc != NULL ? 1 : 0);
    if (sTrunc) {
        emit_cfstr("edge.src_trunc_png_type", CGImageSourceGetType(sTrunc));
        CGImageRef ti = CGImageSourceCreateImageAtIndex(sTrunc, 0, NULL);
        emit_check_int("edge.src_trunc_png_img_null", ti == NULL ? 1 : 0);
        if (ti)
            CGImageRelease(ti);
        CFRelease(sTrunc);
    }
    CFRelease(truncData);

    /* NULL URL & nonexistent URL */
    CGImageSourceRef sNullUrl = CGImageSourceCreateWithURL(NULL, NULL);
    emit_check_int("edge.src_null_url_is_null", sNullUrl == NULL ? 1 : 0);
    if (sNullUrl)
        CFRelease(sNullUrl);

    NSURL *noSuchUrl = [NSURL fileURLWithPath:@"/tmp/nonexistent_app_shared_imageio_999999.png"];
    CGImageSourceRef sNoUrl = CGImageSourceCreateWithURL((__bridge CFURLRef)noSuchUrl, NULL);
    emit_check_int("edge.src_missing_url_is_null", sNoUrl == NULL ? 1 : 0);
    if (sNoUrl)
        CFRelease(sNoUrl);

    /* 0-image finalize */
    CFMutableDataRef zeroData = CFDataCreateMutable(kCFAllocatorDefault, 0);
    CGImageDestinationRef dZero =
        CGImageDestinationCreateWithData(zeroData, CFSTR("public.png"), 1, NULL);
    emit_check_int("edge.zero_img_dst_nonnull", dZero != NULL ? 1 : 0);
    if (dZero) {
        bool zfin = CGImageDestinationFinalize(dZero);
        emit_check_int("edge.zero_img_finalize", zfin ? 1 : 0);
        emit_check_int("edge.zero_img_datalen_zero", CFDataGetLength(zeroData) == 0 ? 1 : 0);
        CFRelease(dZero);
    }
    CFRelease(zeroData);

    /* Invalid destination UTI & NULL sinks */
    CFMutableDataRef badUtiData = CFDataCreateMutable(kCFAllocatorDefault, 0);
    CGImageDestinationRef dBadUti =
        CGImageDestinationCreateWithData(badUtiData, CFSTR("com.example.not-an-image"), 1, NULL);
    emit_check_int("edge.dst_bad_uti_data_null", dBadUti == NULL ? 1 : 0);
    if (dBadUti)
        CFRelease(dBadUti);

    CGImageDestinationRef dNullData =
        CGImageDestinationCreateWithData(NULL, CFSTR("public.png"), 1, NULL);
    emit_check_int("edge.dst_null_data_null", dNullData == NULL ? 1 : 0);
    if (dNullData)
        CFRelease(dNullData);

    NSURL *badUrl = [NSURL fileURLWithPath:@"/tmp/app_shared_imageio_bad_uti.bin"];
    CGImageDestinationRef dBadUrlUti = CGImageDestinationCreateWithURL(
        (__bridge CFURLRef)badUrl, CFSTR("com.example.not-an-image"), 1, NULL);
    emit_check_int("edge.dst_bad_uti_url_null", dBadUrlUti == NULL ? 1 : 0);
    if (dBadUrlUti)
        CFRelease(dBadUrlUti);

    CGImageDestinationRef dNullUrl =
        CGImageDestinationCreateWithURL(NULL, CFSTR("public.png"), 1, NULL);
    emit_check_int("edge.dst_null_url_null", dNullUrl == NULL ? 1 : 0);
    if (dNullUrl)
        CFRelease(dNullUrl);

    CFRelease(badUtiData);
}
#pragma clang diagnostic pop

int main(void) {
    @autoreleasepool {
        test_constants();
        test_png_data_roundtrip();
        test_png_url_roundtrip();
        test_jpeg_roundtrip();
        test_error_edges();
        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-SHARED-IMAGEIO-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
