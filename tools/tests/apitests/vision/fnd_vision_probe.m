/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity probe for FND-VISION-1 (Vision.framework). */

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <Vision/Vision.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static CGImageRef create_blank_image(size_t w, size_t h) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    size_t rowBytes = w * 4;
    uint8_t *buf = (uint8_t *)calloc(h, rowBytes);
    if (buf == NULL) {
        CGColorSpaceRelease(cs);
        return NULL;
    }
    memset(buf, 255, h * rowBytes);
    CGContextRef ctx = CGBitmapContextCreate(
        buf, w, h, 8, rowBytes, cs, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGImageRef img = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    free(buf);
    return img;
}

int main(void) {
    @autoreleasepool {
        /* 1. Exported string & geometry constants */
        check("const_error_domain", [VNErrorDomain isEqualToString:@"com.apple.Vision"]);
        check("const_opt_properties",
              [VNImageOptionProperties isEqualToString:@"VNImageOptionProperties"]);
        check("const_opt_camera_intrinsics",
              [VNImageOptionCameraIntrinsics isEqualToString:@"VNImageOptionCameraIntrinsics"]);
        check("const_opt_ci_context",
              [VNImageOptionCIContext isEqualToString:@"VNImageOptionCIContext"]);
        check("const_identity_rect", VNNormalizedIdentityRect.origin.x == 0.0 &&
                                         VNNormalizedIdentityRect.origin.y == 0.0 &&
                                         VNNormalizedIdentityRect.size.width == 1.0 &&
                                         VNNormalizedIdentityRect.size.height == 1.0);

        /* 2. All 17 core VNBarcodeSymbology* constants required by VSCodium */
        check("sym_aztec", [VNBarcodeSymbologyAztec isEqualToString:@"VNBarcodeSymbologyAztec"]);
        check("sym_code39", [VNBarcodeSymbologyCode39 isEqualToString:@"VNBarcodeSymbologyCode39"]);
        check("sym_code39_checksum", [VNBarcodeSymbologyCode39Checksum
                                         isEqualToString:@"VNBarcodeSymbologyCode39Checksum"]);
        check("sym_code39_full_ascii", [VNBarcodeSymbologyCode39FullASCII
                                           isEqualToString:@"VNBarcodeSymbologyCode39FullASCII"]);
        check("sym_code39_full_ascii_checksum",
              [VNBarcodeSymbologyCode39FullASCIIChecksum
                  isEqualToString:@"VNBarcodeSymbologyCode39FullASCIIChecksum"]);
        check("sym_code93", [VNBarcodeSymbologyCode93 isEqualToString:@"VNBarcodeSymbologyCode93"]);
        check("sym_code93i",
              [VNBarcodeSymbologyCode93i isEqualToString:@"VNBarcodeSymbologyCode93i"]);
        check("sym_code128",
              [VNBarcodeSymbologyCode128 isEqualToString:@"VNBarcodeSymbologyCode128"]);
        check("sym_datamatrix",
              [VNBarcodeSymbologyDataMatrix isEqualToString:@"VNBarcodeSymbologyDataMatrix"]);
        check("sym_ean8", [VNBarcodeSymbologyEAN8 isEqualToString:@"VNBarcodeSymbologyEAN8"]);
        check("sym_ean13", [VNBarcodeSymbologyEAN13 isEqualToString:@"VNBarcodeSymbologyEAN13"]);
        check("sym_i2of5", [VNBarcodeSymbologyI2of5 isEqualToString:@"VNBarcodeSymbologyI2of5"]);
        check("sym_i2of5_checksum",
              [VNBarcodeSymbologyI2of5Checksum isEqualToString:@"VNBarcodeSymbologyI2of5Checksum"]);
        check("sym_itf14", [VNBarcodeSymbologyITF14 isEqualToString:@"VNBarcodeSymbologyITF14"]);
        check("sym_pdf417", [VNBarcodeSymbologyPDF417 isEqualToString:@"VNBarcodeSymbologyPDF417"]);
        check("sym_qr", [VNBarcodeSymbologyQR isEqualToString:@"VNBarcodeSymbologyQR"]);
        check("sym_upce", [VNBarcodeSymbologyUPCE isEqualToString:@"VNBarcodeSymbologyUPCE"]);

        /* 3. Class hierarchy matching macOS */
        check("cls_request_super", class_getSuperclass([VNRequest class]) == [NSObject class]);
        check("cls_image_req_super",
              class_getSuperclass([VNImageBasedRequest class]) == [VNRequest class]);
        check("cls_text_req_super",
              class_getSuperclass([VNRecognizeTextRequest class]) == [VNImageBasedRequest class]);
        check("cls_barcode_req_super",
              class_getSuperclass([VNDetectBarcodesRequest class]) == [VNImageBasedRequest class]);
        check("cls_face_req_super", class_getSuperclass([VNDetectFaceLandmarksRequest class]) ==
                                        [VNImageBasedRequest class]);
        check("cls_handler_super",
              class_getSuperclass([VNImageRequestHandler class]) == [NSObject class]);
        check("cls_obs_super", class_getSuperclass([VNObservation class]) == [NSObject class]);
        check("cls_detected_obs_super",
              class_getSuperclass([VNDetectedObjectObservation class]) == [VNObservation class]);
        check("cls_rect_obs_super", class_getSuperclass([VNRectangleObservation class]) ==
                                        [VNDetectedObjectObservation class]);
        check("cls_text_obs_super", class_getSuperclass([VNRecognizedTextObservation class]) ==
                                        [VNRectangleObservation class]);
        check("cls_recognized_text_super",
              class_getSuperclass([VNRecognizedText class]) == [NSObject class]);
        check("cls_barcode_obs_super",
              class_getSuperclass([VNBarcodeObservation class]) == [VNRectangleObservation class]);
        check("cls_face_obs_super", class_getSuperclass([VNFaceObservation class]) ==
                                        [VNDetectedObjectObservation class]);

        check("secure_coding_obs", [VNObservation supportsSecureCoding] &&
                                       [VNDetectedObjectObservation supportsSecureCoding] &&
                                       [VNRecognizedText supportsSecureCoding]);

        /* 4. VNRecognizeTextRequest defaults & mutators */
        VNRecognizeTextRequest *tr = [[VNRecognizeTextRequest alloc] init];
        check("tr_defaults",
              tr != nil && tr.recognitionLevel == VNRequestTextRecognitionLevelAccurate &&
                  tr.usesLanguageCorrection == YES && tr.minimumTextHeight == 0.0f &&
                  tr.recognitionLanguages.count >= 1 &&
                  [tr.recognitionLanguages[0] isEqualToString:@"en_US"] &&
                  CGRectEqualToRect(tr.regionOfInterest, VNNormalizedIdentityRect) &&
                  tr.revision == VNRecognizeTextRequestRevision3 &&
                  tr.preferBackgroundProcessing == NO && tr.usesCPUOnly == NO && tr.results == nil);

        tr.recognitionLevel = VNRequestTextRecognitionLevelFast;
        tr.usesLanguageCorrection = NO;
        tr.minimumTextHeight = 0.25f;
        tr.recognitionLanguages = @[ @"en-US", @"fr-FR" ];
        tr.regionOfInterest = CGRectMake(0.1, 0.2, 0.5, 0.5);
        tr.preferBackgroundProcessing = YES;
        tr.usesCPUOnly = YES;

        VNRecognizeTextRequest *trCopy = [tr copy];
        check("tr_copy",
              trCopy != nil && trCopy.recognitionLevel == VNRequestTextRecognitionLevelFast &&
                  trCopy.usesLanguageCorrection == NO && trCopy.minimumTextHeight == 0.25f &&
                  trCopy.recognitionLanguages.count == 2 &&
                  CGRectEqualToRect(trCopy.regionOfInterest, CGRectMake(0.1, 0.2, 0.5, 0.5)) &&
                  trCopy.preferBackgroundProcessing == YES && trCopy.usesCPUOnly == YES &&
                  trCopy.results == nil);

        NSError *langErr = nil;
        NSArray<NSString *> *supLangs = [tr supportedRecognitionLanguagesAndReturnError:&langErr];
        check("tr_supported_langs", supLangs != nil && supLangs.count >= 1 && langErr == nil);

        /* 5. VNDetectBarcodesRequest defaults & supportedSymbologies */
        VNDetectBarcodesRequest *br = [[VNDetectBarcodesRequest alloc] init];
        NSError *symErr = nil;
        NSArray<VNBarcodeSymbology> *supSyms = [br supportedSymbologiesAndReturnError:&symErr];
        check("br_defaults",
              br != nil && br.symbologies.count >= 17 && supSyms != nil && supSyms.count >= 17 &&
                  symErr == nil && [supSyms containsObject:VNBarcodeSymbologyQR] &&
                  [supSyms containsObject:VNBarcodeSymbologyCode128] &&
                  [supSyms containsObject:VNBarcodeSymbologyEAN13] &&
                  CGRectEqualToRect(br.regionOfInterest, VNNormalizedIdentityRect) &&
                  br.revision == VNDetectBarcodesRequestRevision4 && br.results == nil);

        br.symbologies = @[ VNBarcodeSymbologyQR, VNBarcodeSymbologyEAN13 ];
        VNDetectBarcodesRequest *brCopy = [br copy];
        check("br_copy", brCopy != nil && brCopy.symbologies.count == 2 &&
                             [brCopy.symbologies[0] isEqualToString:VNBarcodeSymbologyQR]);

        /* 6. VNDetectFaceLandmarksRequest defaults */
        VNDetectFaceLandmarksRequest *fr = [[VNDetectFaceLandmarksRequest alloc] init];
        check("fr_defaults",
              fr != nil && fr.constellation == VNRequestFaceLandmarksConstellation76Points &&
                  CGRectEqualToRect(fr.regionOfInterest, VNNormalizedIdentityRect) &&
                  fr.revision == VNDetectFaceLandmarksRequestRevision3 && fr.results == nil);

        /* 7. VNImageRequestHandler initializers & performRequests:error: */
        CGImageRef img = create_blank_image(32, 32);
        check("cgimage_created", img != NULL);

        VNImageRequestHandler *hCG = [[VNImageRequestHandler alloc] initWithCGImage:img
                                                                            options:@{}];
        VNImageRequestHandler *hData = [[VNImageRequestHandler alloc] initWithData:[NSData data]
                                                                           options:@{}];
        VNImageRequestHandler *hURL =
            [[VNImageRequestHandler alloc] initWithURL:[NSURL fileURLWithPath:@"/tmp/nonexistent"]
                                               options:@{}];
        check("handlers_nonnull", hCG != nil && hData != nil && hURL != nil);

        NSError *emptyErr = nil;
        BOOL emptyOk = [hCG performRequests:@[] error:&emptyErr];
        check("perform_empty", emptyOk == YES && emptyErr == nil);

        __block int trCalled = 0;
        VNRecognizeTextRequest *trRun = [[VNRecognizeTextRequest alloc]
            initWithCompletionHandler:^(VNRequest *req, NSError *err) {
                (void)req;
                (void)err;
                trCalled++;
            }];
        trRun.usesCPUOnly = YES;
        NSError *runErr1 = nil;
        (void)[hCG performRequests:@[ trRun ] error:&runErr1];
        check("perform_tr_cb", trCalled == 1 && trRun.results.count == 0);

        __block int brCalled = 0;
        VNDetectBarcodesRequest *brRun = [[VNDetectBarcodesRequest alloc]
            initWithCompletionHandler:^(VNRequest *req, NSError *err) {
                (void)req;
                (void)err;
                brCalled++;
            }];
        brRun.usesCPUOnly = YES;
        NSError *runErr2 = nil;
        (void)[hCG performRequests:@[ brRun ] error:&runErr2];
        check("perform_br_cb", brCalled == 1 && brRun.results.count == 0);

        __block int frCalled = 0;
        VNDetectFaceLandmarksRequest *frRun = [[VNDetectFaceLandmarksRequest alloc]
            initWithCompletionHandler:^(VNRequest *req, NSError *err) {
                (void)req;
                (void)err;
                frCalled++;
            }];
        frRun.usesCPUOnly = YES;
        NSError *runErr3 = nil;
        (void)[hCG performRequests:@[ frRun ] error:&runErr3];
        check("perform_fr_cb", frCalled == 1 && frRun.results.count == 0);

        /* 8. Request cancel safety */
        VNRecognizeTextRequest *trCancel = [[VNRecognizeTextRequest alloc] init];
        [trCancel cancel];
        check("req_cancel_safe", 1);

        CGImageRelease(img);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-FND-VISION-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
