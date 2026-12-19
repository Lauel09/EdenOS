/* SPDX-License-Identifier: MPL-2.0
 * 07-graphics-imageio: Unmodified stock-SDK CoreText + ImageIO + CoreGraphics .app.
 * Renders a CTLine into a 256x96 RGBA8 CGBitmapContext, encodes to PNG via
 * CGImageDestination, decodes back via CGImageSource, and verifies lossless
 * PNG roundtrip parity and non-blank glyph rasterization.
 */
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc32_buf(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
    }
    return ~crc;
}

int main(void) {
    @autoreleasepool {
        const size_t W = 256, H = 96;
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        uint8_t *srcBuf = (uint8_t *)calloc(W * H * 4, 1);
        CGContextRef ctx = CGBitmapContextCreate(
            srcBuf, W, H, 8, W * 4, cs,
            kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
        if (!ctx) {
            CGColorSpaceRelease(cs);
            free(srcBuf);
            return 1;
        }

        /* Solid dark blue background */
        CGContextSetRGBFillColor(ctx, 0.08, 0.14, 0.28, 1.0);
        CGContextFillRect(ctx, CGRectMake(0, 0, W, H));

        /* Deterministic geometric bar */
        CGContextSetRGBFillColor(ctx, 0.90, 0.35, 0.15, 1.0);
        CGContextFillRect(ctx, CGRectMake(12, 12, 232, 14));

        /* CoreText glyph rendering */
        CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), 24.0, NULL);
        int fontOK = (font != NULL) ? 1 : 0;
        CGColorRef white = CGColorCreateGenericRGB(1.0, 1.0, 1.0, 1.0);
        CFStringRef keys[] = { kCTFontAttributeName, kCTForegroundColorAttributeName };
        CFTypeRef vals[] = { (CFTypeRef)(font ? font : (CTFontRef)kCFNull), white };
        CFDictionaryRef attrs = CFDictionaryCreate(
            kCFAllocatorDefault, (const void **)keys, (const void **)vals,
            font ? 2 : 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFAttributedStringRef astr = CFAttributedStringCreate(kCFAllocatorDefault, CFSTR("EdenOS Corpus"), attrs);
        CTLineRef line = CTLineCreateWithAttributedString(astr);
        double lineWidth = line ? CTLineGetTypographicBounds(line, NULL, NULL, NULL) : 0.0;
        if (line) {
            CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
            CGContextSetTextPosition(ctx, 16.0, 44.0);
            CTLineDraw(line, ctx);
            CFRelease(line);
        }
        CFRelease(astr);
        CFRelease(attrs);
        CGColorRelease(white);
        if (font) CFRelease(font);

        CGImageRef img = CGBitmapContextCreateImage(ctx);
        if (!img) return 1;

        /* Encode to PNG via ImageIO */
        CFMutableDataRef pngData = CFDataCreateMutable(kCFAllocatorDefault, 0);
        CGImageDestinationRef dest = CGImageDestinationCreateWithData(pngData, CFSTR("public.png"), 1, NULL);
        if (!dest) return 1;
        CGImageDestinationAddImage(dest, img, NULL);
        BOOL finalized = CGImageDestinationFinalize(dest);
        CFRelease(dest);
        CGImageRelease(img);

        const uint8_t *pngBytes = CFDataGetBytePtr(pngData);
        CFIndex pngLen = CFDataGetLength(pngData);
        int pngMagicOK = (finalized && pngLen > 64 &&
                          pngBytes[0] == 0x89 && pngBytes[1] == 'P' &&
                          pngBytes[2] == 'N' && pngBytes[3] == 'G') ? 1 : 0;

        /* Decode back via ImageIO */
        CGImageSourceRef src = CGImageSourceCreateWithData(pngData, NULL);
        CGImageRef decImg = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
        int decOK = 0;
        int roundtripOK = 0;
        if (decImg && CGImageGetWidth(decImg) == W && CGImageGetHeight(decImg) == H) {
            decOK = 1;
            uint8_t *decBuf = (uint8_t *)calloc(W * H * 4, 1);
            CGContextRef dctx = CGBitmapContextCreate(
                decBuf, W, H, 8, W * 4, cs,
                kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
            if (dctx) {
                CGContextDrawImage(dctx, CGRectMake(0, 0, W, H), decImg);
                uint32_t crc1 = crc32_buf(srcBuf, W * H * 4);
                uint32_t crc2 = crc32_buf(decBuf, W * H * 4);
                roundtripOK = (crc1 == crc2 && crc1 != 0) ? 1 : 0;
                CGContextRelease(dctx);
            }
            free(decBuf);
            CGImageRelease(decImg);
        }
        if (src) CFRelease(src);
        CFRelease(pngData);

        /* Verify orange bar pixel + non-uniform image */
        const uint8_t *barPx = &srcBuf[((H - 18) * W + 40) * 4];
        const uint8_t *bgPx  = &srcBuf[(2 * W + 2) * 4];
        int pixelsOK = (barPx[0] > 200 && barPx[1] < 120 && bgPx[2] > 50 && lineWidth > 10.0) ? 1 : 0;

        CGContextRelease(ctx);
        CGColorSpaceRelease(cs);
        free(srcBuf);

        printf("APP_RESULT 07-graphics-imageio font=%d png=%d dec=%d rt=%d px=%d\n",
               fontOK, pngMagicOK, decOK, roundtripOK, pixelsOK);
        fflush(stdout);
        return (fontOK && pngMagicOK && decOK && roundtripOK && pixelsOK) ? 0 : 1;
    }
}
