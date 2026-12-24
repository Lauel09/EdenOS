/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreGraphics/CoreGraphics.h>
#import <CoreImage/CoreImage.h>
#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, actual);
    if (actual != expected) {
        g_fails++;
    }
}

static void check_str(const char *key, NSString *actual, const char *expected) {
    const char *val = actual ? [actual UTF8String] : "(null)";
    g_checks++;
    printf("CHECK %s: %s\n", key, val);
    if (actual == nil || strcmp(val, expected) != 0) {
        g_fails++;
    }
}

static int near_f(double a, double b, double eps) {
    return fabs(a - b) <= eps ? 1 : 0;
}

static CGImageRef create_solid_cgimage(size_t w, size_t h, uint8_t r, uint8_t g, uint8_t b,
                                       uint8_t a) {
    size_t rowBytes = w * 4;
    uint8_t *buf = (uint8_t *)calloc(h, rowBytes);
    if (!buf) {
        return NULL;
    }
    for (size_t i = 0; i < w * h; i++) {
        buf[i * 4 + 0] = r;
        buf[i * 4 + 1] = g;
        buf[i * 4 + 2] = b;
        buf[i * 4 + 3] = a;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, rowBytes, cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGImageRef img = ctx ? CGBitmapContextCreateImage(ctx) : NULL;
    if (ctx) {
        CGContextRelease(ctx);
    }
    CGColorSpaceRelease(cs);
    free(buf);
    return img;
}

static CGImageRef create_step_cgimage(size_t w, size_t h) {
    size_t rowBytes = w * 4;
    uint8_t *buf = (uint8_t *)calloc(h, rowBytes);
    if (!buf) {
        return NULL;
    }
    for (size_t y = 0; y < h; y++) {
        for (size_t x = 0; x < w; x++) {
            uint8_t v = (x < w / 2) ? 255 : 0;
            size_t idx = (y * w + x) * 4;
            buf[idx + 0] = v;
            buf[idx + 1] = v;
            buf[idx + 2] = v;
            buf[idx + 3] = 255;
        }
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, rowBytes, cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGImageRef img = ctx ? CGBitmapContextCreateImage(ctx) : NULL;
    if (ctx) {
        CGContextRelease(ctx);
    }
    CGColorSpaceRelease(cs);
    free(buf);
    return img;
}

static int sample_cgimage_pixel(CGImageRef img, size_t x, size_t y, uint8_t out_rgba[4]) {
    if (!img) {
        return 0;
    }
    size_t w = CGImageGetWidth(img);
    size_t h = CGImageGetHeight(img);
    if (w == 0 || h == 0 || x >= w || y >= h) {
        return 0;
    }
    uint8_t *buf = (uint8_t *)calloc(h, w * 4);
    if (!buf) {
        return 0;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, w * 4, cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    if (ctx) {
        CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), img);
        size_t idx = (y * w + x) * 4;
        out_rgba[0] = buf[idx + 0];
        out_rgba[1] = buf[idx + 1];
        out_rgba[2] = buf[idx + 2];
        out_rgba[3] = buf[idx + 3];
        CGContextRelease(ctx);
    }
    CGColorSpaceRelease(cs);
    free(buf);
    return ctx != NULL ? 1 : 0;
}

int main(void) {
    @autoreleasepool {
        /* 1. CIColor parity */
        CIColor *cRgba = [CIColor colorWithRed:0.25 green:0.50 blue:0.75 alpha:0.80];
        check_int("cicolor.rgba.nonnull", cRgba != nil, 1);
        check_int("cicolor.rgba.ncomp", (long)[cRgba numberOfComponents], 4);
        check_int("cicolor.rgba.components", [cRgba components] != NULL, 1);
        check_int("cicolor.rgba.r", near_f([cRgba red], 0.25, 0.01), 1);
        check_int("cicolor.rgba.g", near_f([cRgba green], 0.50, 0.01), 1);
        check_int("cicolor.rgba.b", near_f([cRgba blue], 0.75, 0.01), 1);
        check_int("cicolor.rgba.a", near_f([cRgba alpha], 0.80, 0.01), 1);

        CIColor *cRgb = [CIColor colorWithRed:0.20 green:0.40 blue:0.60];
        check_int("cicolor.rgb.alpha1", near_f([cRgb alpha], 1.0, 0.01), 1);

        CGColorSpaceRef rgbCs = CGColorSpaceCreateDeviceRGB();
        CGFloat comps[4] = {0.1, 0.9, 0.3, 0.7};
        CGColorRef cgCol = CGColorCreate(rgbCs, comps);
        CIColor *cFromCg = [CIColor colorWithCGColor:cgCol];
        check_int("cicolor.cg.nonnull", cFromCg != nil, 1);
        check_int("cicolor.cg.r", near_f([cFromCg red], 0.1, 0.01), 1);
        check_int("cicolor.cg.g", near_f([cFromCg green], 0.9, 0.01), 1);
        check_int("cicolor.cg.b", near_f([cFromCg blue], 0.3, 0.01), 1);
        check_int("cicolor.cg.a", near_f([cFromCg alpha], 0.7, 0.01), 1);
        CGColorRelease(cgCol);

        /* 2. CIVector parity */
        CIVector *v2 = [CIVector vectorWithX:3.5 Y:7.25];
        check_int("civector.xy.count", (long)[v2 count], 2);
        check_int("civector.xy.x", near_f([v2 X], 3.5, 0.001), 1);
        check_int("civector.xy.y", near_f([v2 Y], 7.25, 0.001), 1);
        check_int("civector.xy.oob_zero", near_f([v2 valueAtIndex:5], 0.0, 0.001), 1);

        CIVector *v4 = [CIVector vectorWithX:1.0 Y:2.0 Z:3.0 W:4.0];
        CIVector *v4b = [CIVector vectorWithX:1.0 Y:2.0 Z:3.0 W:4.0];
        CIVector *v4c = [CIVector vectorWithX:1.0 Y:2.0 Z:3.0 W:5.0];
        check_int("civector.xyzw.count", (long)[v4 count], 4);
        check_int("civector.xyzw.eq", [v4 isEqual:v4b] ? 1 : 0, 1);
        check_int("civector.xyzw.neq", [v4 isEqual:v4c] ? 1 : 0, 0);

        CGRect testRect = CGRectMake(10.0, 20.0, 30.0, 40.0);
        CIVector *vRect = [CIVector vectorWithCGRect:testRect];
        check_int("civector.rect.count", (long)[vRect count], 4);
        CGRect gotRect = [vRect CGRectValue];
        check_int("civector.rect.eq", CGRectEqualToRect(gotRect, testRect) ? 1 : 0, 1);

        /* 3. CIImage parity */
        CIImage *emptyImg = [CIImage emptyImage];
        check_int("ciimage.empty.nonnull", emptyImg != nil, 1);
        CGRect emptyExt = [emptyImg extent];
        check_int("ciimage.empty.isEmpty", CGRectIsEmpty(emptyExt) ? 1 : 0, 1);
        check_int("ciimage.empty.zeroSize",
                  (emptyExt.size.width == 0 && emptyExt.size.height == 0) ? 1 : 0, 1);

        CIImage *colorImg = [CIImage imageWithColor:[CIColor colorWithRed:0.0
                                                                    green:1.0
                                                                     blue:0.0
                                                                    alpha:1.0]];
        check_int("ciimage.color.nonnull", colorImg != nil, 1);
        check_int("ciimage.color.isInfinite", CGRectIsInfinite([colorImg extent]) ? 1 : 0, 1);

        CGImageRef redCg = create_solid_cgimage(16, 16, 255, 0, 0, 255);
        CIImage *redImg = [CIImage imageWithCGImage:redCg];
        check_int("ciimage.cg.nonnull", redImg != nil, 1);
        check_int("ciimage.cg.ext",
                  CGRectEqualToRect([redImg extent], CGRectMake(0, 0, 16, 16)) ? 1 : 0, 1);

        CIImage *redImgOpt = [CIImage imageWithCGImage:redCg options:@{}];
        check_int("ciimage.cgopt.nonnull", redImgOpt != nil, 1);
        check_int("ciimage.cgopt.ext",
                  CGRectEqualToRect([redImgOpt extent], CGRectMake(0, 0, 16, 16)) ? 1 : 0, 1);

        /* 2x2 solid red RGBA PNG */
        static const uint8_t kRedPng2x2[74] = {
            0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49,
            0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x08, 0x06,
            0x00, 0x00, 0x00, 0x72, 0xb6, 0x0d, 0x24, 0x00, 0x00, 0x00, 0x11, 0x49, 0x44,
            0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0xf0, 0x1f, 0x84, 0x19, 0x60,
            0x0c, 0x00, 0x47, 0xca, 0x07, 0xf9, 0x67, 0x59, 0x6e, 0xb7, 0x00, 0x00, 0x00,
            0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
        NSData *pngData = [NSData dataWithBytes:kRedPng2x2 length:sizeof(kRedPng2x2)];
        CIImage *dataImg = [CIImage imageWithData:pngData];
        check_int("ciimage.data.nonnull", dataImg != nil, 1);
        check_int("ciimage.data.ext",
                  CGRectEqualToRect([dataImg extent], CGRectMake(0, 0, 2, 2)) ? 1 : 0, 1);
        CIImage *badDataImg = [CIImage imageWithData:[NSData data]];
        check_int("ciimage.data.empty_nil", badDataImg == nil, 1);

        /* CVPixelBuffer -> CIImage (4x4 BGRA solid blue: B=255, G=0, R=0, A=255) */
        CVPixelBufferRef pb = NULL;
        CVReturn cvrc =
            CVPixelBufferCreate(kCFAllocatorDefault, 4, 4, kCVPixelFormatType_32BGRA, NULL, &pb);
        check_int("ciimage.cvpb.create", cvrc == kCVReturnSuccess && pb != NULL, 1);
        if (pb) {
            CVPixelBufferLockBaseAddress(pb, 0);
            uint8_t *base = (uint8_t *)CVPixelBufferGetBaseAddress(pb);
            size_t bpr = CVPixelBufferGetBytesPerRow(pb);
            for (size_t y = 0; y < 4; y++) {
                uint8_t *row = base + y * bpr;
                for (size_t x = 0; x < 4; x++) {
                    row[x * 4 + 0] = 255; /* B */
                    row[x * 4 + 1] = 0;   /* G */
                    row[x * 4 + 2] = 0;   /* R */
                    row[x * 4 + 3] = 255; /* A */
                }
            }
            CVPixelBufferUnlockBaseAddress(pb, 0);
        }
        CIImage *pbImg = pb ? [CIImage imageWithCVPixelBuffer:pb] : nil;
        check_int("ciimage.cvpb.nonnull", pbImg != nil, 1);
        check_int("ciimage.cvpb.ext",
                  pbImg ? (CGRectEqualToRect([pbImg extent], CGRectMake(0, 0, 4, 4)) ? 1 : 0) : 0,
                  1);

        /* Cropping & Transform & ApplyingFilter */
        CIImage *cropped = [redImg imageByCroppingToRect:CGRectMake(2, 3, 8, 6)];
        check_int("ciimage.crop.ext",
                  CGRectEqualToRect([cropped extent], CGRectMake(2, 3, 8, 6)) ? 1 : 0, 1);

        CIImage *croppedColor = [colorImg imageByCroppingToRect:CGRectMake(0, 0, 10, 10)];
        check_int("ciimage.cropColor.ext",
                  CGRectEqualToRect([croppedColor extent], CGRectMake(0, 0, 10, 10)) ? 1 : 0, 1);

        CIImage *scaled = [redImg imageByApplyingTransform:CGAffineTransformMakeScale(2.0, 3.0)];
        check_int("ciimage.transform.ext",
                  CGRectEqualToRect([scaled extent], CGRectMake(0, 0, 32, 48)) ? 1 : 0, 1);

        CIImage *filtered = [redImg imageByApplyingFilter:@"CIGaussianBlur"
                                      withInputParameters:@{
                                          kCIInputRadiusKey : @2.0
                                      }];
        check_int("ciimage.applyFilter.nonnull", filtered != nil, 1);
        check_int("ciimage.applyFilter.ext",
                  CGRectEqualToRect([filtered extent], CGRectMake(-6, -6, 28, 28)) ? 1 : 0, 1);

        /* 4. CIFilter parity */
        check_int("cifilter.unknown.nil", [CIFilter filterWithName:@"CINoSuchFilterXYZ"] == nil, 1);
        check_int("cifilter.unknownParams.nil",
                  [CIFilter filterWithName:@"CINoSuchFilterXYZ" withInputParameters:@{}] == nil, 1);

        NSArray<NSString *> *supported = @[
            @"CIGaussianBlur", @"CIBoxBlur", @"CILinearGradient", @"CIConstantColorGenerator",
            @"CIAffineTransform", @"CICrop", @"CISourceOverCompositing"
        ];
        int allSupported = 1;
        for (NSString *fname in supported) {
            CIFilter *f = [CIFilter filterWithName:fname];
            if (f == nil || ![[f name] isEqualToString:fname]) {
                allSupported = 0;
            }
        }
        check_int("cifilter.supported.all", allSupported, 1);

        CIFilter *gBlur = [CIFilter filterWithName:@"CIGaussianBlur"];
        [gBlur setDefaults];
        check_str("cifilter.gblur.name", [gBlur name], "CIGaussianBlur");
        check_int("cifilter.gblur.defaultRadius",
                  near_f([[gBlur valueForKey:kCIInputRadiusKey] doubleValue], 10.0, 0.01), 1);

        CIFilter *bBlur = [CIFilter filterWithName:@"CIBoxBlur"
                               withInputParameters:@{
                                   kCIInputImageKey : redImg,
                                   kCIInputRadiusKey : @3.0
                               }];
        check_int("cifilter.bblur.nonnull", bBlur != nil, 1);
        CIImage *bBlurOut = [bBlur outputImage];
        check_int("cifilter.bblur.out.nonnull", bBlurOut != nil, 1);
        check_int("cifilter.bblur.out.ext",
                  CGRectEqualToRect([bBlurOut extent], CGRectMake(-1, -1, 18, 18)) ? 1 : 0, 1);

        CIFilter *constGen = [CIFilter filterWithName:@"CIConstantColorGenerator"];
        [constGen setDefaults];
        CIColor *defColor = [constGen valueForKey:@"inputColor"];
        check_int("cifilter.constColor.defaultRed",
                  defColor && near_f([defColor red], 1.0, 0.01) &&
                      near_f([defColor green], 0.0, 0.01),
                  1);
        check_int("cifilter.constColor.outInfinite",
                  CGRectIsInfinite([[constGen outputImage] extent]) ? 1 : 0, 1);

        CIFilter *cropF =
            [CIFilter filterWithName:@"CICrop"
                 withInputParameters:@{
                     kCIInputImageKey : redImg,
                     @"inputRectangle" : [CIVector vectorWithCGRect:CGRectMake(1, 2, 6, 5)]
                 }];
        check_int("cifilter.crop.outExt",
                  CGRectEqualToRect([[cropF outputImage] extent], CGRectMake(1, 2, 6, 5)) ? 1 : 0,
                  1);

        /* 5. CIContext selectors & rendering parity */
        check_int("cicontext.sel.context",
                  [CIContext respondsToSelector:@selector(context)] ? 1 : 0, 1);
        check_int("cicontext.sel.contextWithOptions",
                  [CIContext respondsToSelector:@selector(contextWithOptions:)] ? 1 : 0, 1);
        check_int("cicontext.sel.initWithOptions",
                  [CIContext instancesRespondToSelector:@selector(initWithOptions:)] ? 1 : 0, 1);
        check_int("cicontext.sel.createCGImage",
                  [CIContext instancesRespondToSelector:@selector(createCGImage:fromRect:)] ? 1 : 0,
                  1);
        check_int(
            "cicontext.sel.renderToBitmap",
            [CIContext
                instancesRespondToSelector:@selector(
                                               render:toBitmap:rowBytes:bounds:format:colorSpace:)]
                ? 1
                : 0,
            1);

        CIContext *ciCtx = [CIContext contextWithOptions:nil];
        if (ciCtx != nil) {
            /* 5a. createCGImage:fromRect: on plain CGImage-backed CIImage */
            CGImageRef outRed = [ciCtx createCGImage:redImg fromRect:CGRectMake(0, 0, 16, 16)];
            uint8_t px[4] = {0, 0, 0, 0};
            int okRed = (outRed != NULL && CGImageGetWidth(outRed) == 16 &&
                         CGImageGetHeight(outRed) == 16 && sample_cgimage_pixel(outRed, 8, 8, px) &&
                         px[0] >= 240 && px[1] <= 15 && px[2] <= 15 && px[3] >= 240);
            check_int("cicontext.createCGImage.plain", okRed, 1);
            if (outRed) {
                CGImageRelease(outRed);
            }

            /* 5b. createCGImage:fromRect: on CIColor-backed CIImage */
            CGImageRef outGreen = [ciCtx createCGImage:colorImg fromRect:CGRectMake(0, 0, 8, 8)];
            memset(px, 0, sizeof(px));
            int okGreen =
                (outGreen != NULL && CGImageGetWidth(outGreen) == 8 &&
                 CGImageGetHeight(outGreen) == 8 && sample_cgimage_pixel(outGreen, 4, 4, px) &&
                 px[0] <= 15 && px[1] >= 240 && px[2] <= 15 && px[3] >= 240);
            check_int("cicontext.createCGImage.color", okGreen, 1);
            if (outGreen) {
                CGImageRelease(outGreen);
            }

            /* 5c. createCGImage:fromRect: on CVPixelBuffer-backed CIImage (solid blue) */
            CGImageRef outBlue = [ciCtx createCGImage:pbImg fromRect:CGRectMake(0, 0, 4, 4)];
            memset(px, 0, sizeof(px));
            int okBlue =
                (outBlue != NULL && CGImageGetWidth(outBlue) == 4 &&
                 CGImageGetHeight(outBlue) == 4 && sample_cgimage_pixel(outBlue, 2, 2, px) &&
                 px[0] <= 15 && px[1] <= 15 && px[2] >= 240 && px[3] >= 240);
            check_int("cicontext.createCGImage.cvpb", okBlue, 1);
            if (outBlue) {
                CGImageRelease(outBlue);
            }

            /* 5d. createCGImage:fromRect: on PNG data-backed CIImage (solid red) */
            CGImageRef outPng = [ciCtx createCGImage:dataImg fromRect:CGRectMake(0, 0, 2, 2)];
            memset(px, 0, sizeof(px));
            int okPng = (outPng != NULL && CGImageGetWidth(outPng) == 2 &&
                         CGImageGetHeight(outPng) == 2 && sample_cgimage_pixel(outPng, 1, 1, px) &&
                         px[0] >= 240 && px[1] <= 15 && px[2] <= 15 && px[3] >= 240);
            check_int("cicontext.createCGImage.data", okPng, 1);
            if (outPng) {
                CGImageRelease(outPng);
            }

            /* 5e. render:toBitmap:rowBytes:bounds:format:colorSpace: RGBA8 & BGRA8 */
            CIImage *mixImg = [CIImage imageWithColor:[CIColor colorWithRed:200.0 / 255.0
                                                                      green:100.0 / 255.0
                                                                       blue:50.0 / 255.0
                                                                      alpha:1.0]];
            uint8_t bmpRgba[4 * 4 * 4];
            memset(bmpRgba, 0, sizeof(bmpRgba));
            [ciCtx render:mixImg
                  toBitmap:bmpRgba
                  rowBytes:16
                    bounds:CGRectMake(0, 0, 4, 4)
                    format:kCIFormatRGBA8
                colorSpace:rgbCs];
            int okRgba = (abs((int)bmpRgba[0] - 200) <= 10 && abs((int)bmpRgba[1] - 100) <= 10 &&
                          abs((int)bmpRgba[2] - 50) <= 10 && bmpRgba[3] >= 245);
            check_int("cicontext.render.rgba8", okRgba, 1);

            uint8_t bmpBgra[4 * 4 * 4];
            memset(bmpBgra, 0, sizeof(bmpBgra));
            [ciCtx render:mixImg
                  toBitmap:bmpBgra
                  rowBytes:16
                    bounds:CGRectMake(0, 0, 4, 4)
                    format:kCIFormatBGRA8
                colorSpace:rgbCs];
            int okBgra = (abs((int)bmpBgra[0] - 50) <= 10 && abs((int)bmpBgra[1] - 100) <= 10 &&
                          abs((int)bmpBgra[2] - 200) <= 10 && bmpBgra[3] >= 245);
            check_int("cicontext.render.bgra8", okBgra, 1);

            /* 5f. drawImage:inRect:fromRect: plain, color, gaussian blur, box blur, sourceOver */
            uint8_t dstBuf[16 * 16 * 4];
            memset(dstBuf, 0, sizeof(dstBuf));
            CGContextRef dstCg = CGBitmapContextCreate(
                dstBuf, 16, 16, 8, 16 * 4, rgbCs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
            CIContext *drawCtx = [CIContext contextWithCGContext:dstCg options:nil];

            [drawCtx drawImage:redImg
                        inRect:CGRectMake(0, 0, 16, 16)
                      fromRect:CGRectMake(0, 0, 16, 16)];
            size_t mid = (8 * 16 + 8) * 4;
            int okDrawPlain = (dstBuf[mid + 0] >= 240 && dstBuf[mid + 1] <= 15 &&
                               dstBuf[mid + 2] <= 15 && dstBuf[mid + 3] >= 240);
            check_int("cicontext.drawImage.plain", okDrawPlain, 1);

            memset(dstBuf, 0, sizeof(dstBuf));
            CGImageRef stepCg = create_step_cgimage(16, 16);
            CIImage *stepImg = [CIImage imageWithCGImage:stepCg];
            CIImage *gBlurred = [stepImg imageByApplyingFilter:@"CIGaussianBlur"
                                           withInputParameters:@{
                                               kCIInputRadiusKey : @2.0
                                           }];
            [drawCtx drawImage:gBlurred
                        inRect:CGRectMake(0, 0, 16, 16)
                      fromRect:CGRectMake(0, 0, 16, 16)];
            uint8_t edgeLeft = dstBuf[(8 * 16 + 7) * 4];
            uint8_t edgeRight = dstBuf[(8 * 16 + 8) * 4];
            int okGBlur = (edgeLeft > 20 && edgeLeft < 245) && (edgeRight > 10 && edgeRight < 235);
            check_int("cicontext.drawImage.gaussianBlur", okGBlur, 1);

            memset(dstBuf, 0, sizeof(dstBuf));
            CIImage *bBlurred = [stepImg imageByApplyingFilter:@"CIBoxBlur"
                                           withInputParameters:@{
                                               kCIInputRadiusKey : @5.0
                                           }];
            [drawCtx drawImage:bBlurred
                        inRect:CGRectMake(0, 0, 16, 16)
                      fromRect:CGRectMake(0, 0, 16, 16)];
            uint8_t bEdgeLeft = dstBuf[(8 * 16 + 7) * 4];
            uint8_t bEdgeRight = dstBuf[(8 * 16 + 8) * 4];
            int okBBlur =
                (bEdgeLeft > 20 && bEdgeLeft < 245) && (bEdgeRight > 10 && bEdgeRight < 235);
            check_int("cicontext.drawImage.boxBlur", okBBlur, 1);

            /* CISourceOverCompositing: 50% red over solid blue */
            memset(dstBuf, 0, sizeof(dstBuf));
            CIImage *bgBlue = [CIImage imageWithColor:[CIColor colorWithRed:0
                                                                      green:0
                                                                       blue:1
                                                                      alpha:1]];
            CIImage *fgHalfRed = [CIImage imageWithColor:[CIColor colorWithRed:1
                                                                         green:0
                                                                          blue:0
                                                                         alpha:0.5]];
            CIFilter *overF = [CIFilter filterWithName:@"CISourceOverCompositing"
                                   withInputParameters:@{
                                       kCIInputImageKey : fgHalfRed,
                                       @"inputBackgroundImage" : bgBlue
                                   }];
            [drawCtx drawImage:[overF outputImage]
                        inRect:CGRectMake(0, 0, 16, 16)
                      fromRect:CGRectMake(0, 0, 16, 16)];
            int okOver = (dstBuf[mid + 0] >= 80 && dstBuf[mid + 2] >= 80 && dstBuf[mid + 3] >= 240);
            check_int("cicontext.drawImage.sourceOver", okOver, 1);

            CGImageRelease(stepCg);
            CGContextRelease(dstCg);
        }

        if (pb) {
            CVPixelBufferRelease(pb);
        }
        CGImageRelease(redCg);
        CGColorSpaceRelease(rgbCs);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-SHARED-COREIMAGE-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
