/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreGraphics/CoreGraphics.h>
#import <CoreImage/CoreImage.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_str(const char *key, NSString *actual, const char *expected) {
    const char *val = actual ? [actual UTF8String] : "(null)";
    g_checks++;
    printf("CHECK %s: %s\n", key, val);
    if (actual == nil || strcmp(val, expected) != 0) {
        g_fails++;
    }
}

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, actual);
    if (actual != expected) {
        g_fails++;
    }
}

int main(void) {
    @autoreleasepool {
        /* 1. Verify all 10 required CoreImage string constants */
        check_str("const.kCIContextOutputColorSpace", kCIContextOutputColorSpace,
                  "output_color_space");
        check_str("const.kCIContextWorkingColorSpace", kCIContextWorkingColorSpace,
                  "working_color_space");
        check_str("const.kCIInputImageKey", kCIInputImageKey, "inputImage");
        check_str("const.kCIOutputImageKey", kCIOutputImageKey, "outputImage");
        check_str("const.kCIInputRadiusKey", kCIInputRadiusKey, "inputRadius");
        check_str("const.CIDetectorAccuracy", CIDetectorAccuracy, "CIDetectorAccuracy");
        check_str("const.CIDetectorAccuracyHigh", CIDetectorAccuracyHigh, "CIDetectorAccuracyHigh");
        check_str("const.CIDetectorAccuracyLow", CIDetectorAccuracyLow, "CIDetectorAccuracyLow");
        check_str("const.CIDetectorTypeFace", CIDetectorTypeFace, "CIDetectorTypeFace");
        check_str("const.CIDetectorTypeText", CIDetectorTypeText, "CIDetectorTypeText");

        /* 2. Verify NSClassFromString resolution for all CoreImage classes */
        check_int("class.CIContext", NSClassFromString(@"CIContext") != Nil, 1);
        check_int("class.CIFilter", NSClassFromString(@"CIFilter") != Nil, 1);
        check_int("class.CIImage", NSClassFromString(@"CIImage") != Nil, 1);
        check_int("class.CIVector", NSClassFromString(@"CIVector") != Nil, 1);
        check_int("class.CIDetector", NSClassFromString(@"CIDetector") != Nil, 1);
        check_int("class.CIFeature", NSClassFromString(@"CIFeature") != Nil, 1);

        /* 3. Basic instantiation for CIVector, CIFilter, CIImage, CIContext */
        CIVector *vec = [CIVector vectorWithX:1.0 Y:2.0 Z:3.0 W:4.0];
        check_int("civector.nonnull", vec != nil, 1);
        check_int("civector.count", (long)[vec count], 4);
        check_int("civector.sum", (long)([vec X] + [vec Y] + [vec Z] + [vec W]), 10);

        CIFilter *flt = [CIFilter filterWithName:@"CIBoxBlur"];
        check_int("cifilter.nonnull", flt != nil, 1);
        [flt setDefaults];
        [flt setValue:@(5.0) forKey:kCIInputRadiusKey];
        NSNumber *radiusVal = [flt valueForKey:kCIInputRadiusKey];
        check_int("cifilter.radius", (long)[radiusVal intValue], 5);

        CIImage *emptyImg = [CIImage emptyImage];
        check_int("ciimage.empty.nonnull", emptyImg != nil, 1);

        unsigned char pixels[16 * 16 * 4];
        memset(pixels, 0x80, sizeof(pixels));
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGContextRef cgCtx = CGBitmapContextCreate(pixels, 16, 16, 8, 16 * 4, cs,
                                                   (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
        check_int("cgctx.nonnull", cgCtx != NULL, 1);

        CGImageRef cgImg = CGBitmapContextCreateImage(cgCtx);
        check_int("cgimg.nonnull", cgImg != NULL, 1);

        CIImage *solidImg = [[CIImage alloc] initWithCGImage:cgImg];
        check_int("ciimage.solid.nonnull", solidImg != nil, 1);
        CGRect ext = [solidImg extent];
        check_int("ciimage.solid.width", (long)ext.size.width, 16);
        check_int("ciimage.solid.height", (long)ext.size.height, 16);

        check_int("cicontext.responds.contextWithCGContext",
                  [CIContext respondsToSelector:@selector(contextWithCGContext:options:)] ? 1 : 0,
                  1);
        check_int("cicontext.instancesRespond.drawImage",
                  [CIContext instancesRespondToSelector:@selector(drawImage:inRect:fromRect:)] ? 1
                                                                                               : 0,
                  1);
        CIContext *ciCtx = [CIContext contextWithCGContext:cgCtx options:nil];

        /* 4. CIDetector known vs unknown/nil types & featuresInImage: */
        CIDetector *faceDet =
            [CIDetector detectorOfType:CIDetectorTypeFace
                               context:nil
                               options:@{CIDetectorAccuracy : CIDetectorAccuracyHigh}];
        check_int("cidetector.face.nonnull", faceDet != nil, 1);

        CIDetector *textDet =
            [CIDetector detectorOfType:CIDetectorTypeText
                               context:ciCtx
                               options:@{CIDetectorAccuracy : CIDetectorAccuracyLow}];
        check_int("cidetector.text.nonnull", textDet != nil, 1);

        CIDetector *unkDet = [CIDetector detectorOfType:@"NoSuchDetectorType"
                                                context:nil
                                                options:nil];
        check_int("cidetector.unknown.nil", unkDet == nil, 1);

        NSString *nilType = nil;
        CIDetector *nilDet = [CIDetector detectorOfType:nilType context:nil options:nil];
        check_int("cidetector.nil.nil", nilDet == nil, 1);

        NSArray *faceFeatures = [faceDet featuresInImage:solidImg];
        check_int("cidetector.face.features.nonnull", faceFeatures != nil, 1);
        check_int("cidetector.face.features.count", (long)[faceFeatures count], 0);

        NSArray *textFeatures = [textDet featuresInImage:solidImg options:nil];
        check_int("cidetector.text.features.nonnull", textFeatures != nil, 1);
        check_int("cidetector.text.features.count", (long)[textFeatures count], 0);

        CGImageRelease(cgImg);
        CGContextRelease(cgCtx);
        CGColorSpaceRelease(cs);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-FND-COREIMAGE-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
