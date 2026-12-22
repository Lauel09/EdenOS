/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_VISION_H
#define EDEN_VISION_H

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#include <stdint.h>

NS_ASSUME_NONNULL_BEGIN

#ifndef VN_EXPORT
#define VN_EXPORT __attribute__((visibility("default"))) extern
#endif

#ifndef __CVBUFFER__
typedef struct __CVBuffer *CVPixelBufferRef;
#endif

#ifndef kCGImagePropertyOrientationUp
typedef uint32_t CGImagePropertyOrientation;
#endif

@class CIImage;
@class CIBarcodeDescriptor;
@class VNFaceLandmarks2D;
@class VNRequest;
@class VNObservation;
@class VNFaceObservation;
@class VNRectangleObservation;
@class VNRecognizedTextObservation;
@class VNBarcodeObservation;

typedef float VNConfidence;
typedef float VNAspectRatio;
typedef float VNDegrees;

VN_EXPORT const CGRect VNNormalizedIdentityRect;

/* -------------------------------------------------------------------------- */
/* Error Domain & Codes                                                       */
/* -------------------------------------------------------------------------- */

VN_EXPORT NSString *const VNErrorDomain;

typedef NS_ENUM(NSInteger, VNErrorCode) {
    VNErrorTuriCoreErrorCode = -1,
    VNErrorOK = 0,
    VNErrorRequestCancelled,
    VNErrorInvalidFormat,
    VNErrorOperationFailed,
    VNErrorOutOfBoundsError,
    VNErrorInvalidOption,
    VNErrorIOError,
    VNErrorMissingOption,
    VNErrorNotImplemented,
    VNErrorInternalError,
    VNErrorOutOfMemory,
    VNErrorUnknownError,
    VNErrorInvalidOperation,
    VNErrorInvalidImage,
    VNErrorInvalidArgument,
    VNErrorInvalidModel,
    VNErrorUnsupportedRevision,
    VNErrorDataUnavailable,
    VNErrorTimeStampNotFound,
    VNErrorUnsupportedRequest,
    VNErrorTimeout,
    VNErrorUnsupportedComputeStage,
    VNErrorUnsupportedComputeDevice,
};

/* -------------------------------------------------------------------------- */
/* Image Options & Barcode Symbologies                                        */
/* -------------------------------------------------------------------------- */

typedef NSString *VNImageOption;

VN_EXPORT VNImageOption const VNImageOptionProperties;
VN_EXPORT VNImageOption const VNImageOptionCameraIntrinsics;
VN_EXPORT VNImageOption const VNImageOptionCIContext;

typedef NSString *VNBarcodeSymbology;

VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyAztec;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyCode39;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyCode39Checksum;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyCode39FullASCII;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyCode39FullASCIIChecksum;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyCode93;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyCode93i;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyCode128;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyDataMatrix;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyEAN8;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyEAN13;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyI2of5;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyI2of5Checksum;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyITF14;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyPDF417;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyQR;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyUPCE;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyCodabar;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyGS1DataBar;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyGS1DataBarExpanded;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyGS1DataBarLimited;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyMicroPDF417;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyMicroQR;
VN_EXPORT VNBarcodeSymbology const VNBarcodeSymbologyMSIPlessey;

/* -------------------------------------------------------------------------- */
/* Request Enums, Revisions & Protocols                                       */
/* -------------------------------------------------------------------------- */

typedef void (^VNRequestCompletionHandler)(VNRequest *request, NSError *_Nullable error);
typedef void (^VNRequestProgressHandler)(VNRequest *request, double fractionCompleted,
                                         NSError *_Nullable error);

static const NSUInteger VNRequestRevisionUnspecified = 0;

typedef NS_ENUM(NSInteger, VNRequestTextRecognitionLevel) {
    VNRequestTextRecognitionLevelAccurate = 0,
    VNRequestTextRecognitionLevelFast = 1,
};

static const NSUInteger VNRecognizeTextRequestRevision1 = 1;
static const NSUInteger VNRecognizeTextRequestRevision2 = 2;
static const NSUInteger VNRecognizeTextRequestRevision3 = 3;

static const NSUInteger VNDetectBarcodesRequestRevision1 = 1;
static const NSUInteger VNDetectBarcodesRequestRevision2 = 2;
static const NSUInteger VNDetectBarcodesRequestRevision3 = 3;
static const NSUInteger VNDetectBarcodesRequestRevision4 = 4;

typedef NS_ENUM(NSUInteger, VNRequestFaceLandmarksConstellation) {
    VNRequestFaceLandmarksConstellationNotDefined = 0,
    VNRequestFaceLandmarksConstellation65Points = 1,
    VNRequestFaceLandmarksConstellation76Points = 2,
};

static const NSUInteger VNDetectFaceLandmarksRequestRevision1 = 1;
static const NSUInteger VNDetectFaceLandmarksRequestRevision2 = 2;
static const NSUInteger VNDetectFaceLandmarksRequestRevision3 = 3;

@protocol VNRequestRevisionProviding <NSObject>
@property(nonatomic, readonly, assign) NSUInteger requestRevision;
@end

@protocol VNRequestProgressProviding <NSObject>
@property(readwrite, nonatomic, copy, nullable) VNRequestProgressHandler progressHandler;
@property(readonly) BOOL indeterminate;
@end

@protocol VNFaceObservationAccepting <NSObject>
@property(readwrite, nonatomic, copy, nullable)
    NSArray<VNFaceObservation *> *inputFaceObservations;
@end

/* -------------------------------------------------------------------------- */
/* Observations                                                               */
/* -------------------------------------------------------------------------- */

@interface VNObservation : NSObject <NSCopying, NSSecureCoding, VNRequestRevisionProviding> {
  @protected
    NSUUID *_uuid;
    VNConfidence _confidence;
    NSUInteger _requestRevision;
}
@property(readonly, nonatomic, strong) NSUUID *uuid;
@property(readonly, nonatomic, assign) VNConfidence confidence;
@property(readonly, nonatomic, assign) NSUInteger requestRevision;
@end

@interface VNDetectedObjectObservation : VNObservation {
  @protected
    CGRect _boundingBox;
}
+ (instancetype)observationWithBoundingBox:(CGRect)boundingBox;
+ (instancetype)observationWithRequestRevision:(NSUInteger)requestRevision
                                   boundingBox:(CGRect)boundingBox;
@property(readonly, nonatomic, assign) CGRect boundingBox;
@end

@interface VNRectangleObservation : VNDetectedObjectObservation {
  @protected
    CGPoint _topLeft;
    CGPoint _topRight;
    CGPoint _bottomLeft;
    CGPoint _bottomRight;
}
+ (instancetype)rectangleObservationWithRequestRevision:(NSUInteger)requestRevision
                                                topLeft:(CGPoint)topLeft
                                               topRight:(CGPoint)topRight
                                            bottomRight:(CGPoint)bottomRight
                                             bottomLeft:(CGPoint)bottomLeft;
+ (instancetype)rectangleObservationWithRequestRevision:(NSUInteger)requestRevision
                                                topLeft:(CGPoint)topLeft
                                             bottomLeft:(CGPoint)bottomLeft
                                            bottomRight:(CGPoint)bottomRight
                                               topRight:(CGPoint)topRight;
@property(readonly, nonatomic, assign) CGPoint topLeft;
@property(readonly, nonatomic, assign) CGPoint topRight;
@property(readonly, nonatomic, assign) CGPoint bottomLeft;
@property(readonly, nonatomic, assign) CGPoint bottomRight;
@end

@interface VNRecognizedText : NSObject <NSCopying, NSSecureCoding, VNRequestRevisionProviding> {
  @private
    NSString *_string;
    VNConfidence _confidence;
    NSUInteger _requestRevision;
}
@property(readonly, nonatomic, copy) NSString *string;
@property(readonly, nonatomic, assign) VNConfidence confidence;
@property(readonly, nonatomic, assign) NSUInteger requestRevision;
- (nullable VNRectangleObservation *)boundingBoxForRange:(NSRange)range error:(NSError **)error;
@end

@interface VNRecognizedTextObservation : VNRectangleObservation {
  @private
    NSArray<VNRecognizedText *> *_candidates;
}
- (NSArray<VNRecognizedText *> *)topCandidates:(NSUInteger)maxCandidateCount;
@end

@interface VNBarcodeObservation : VNRectangleObservation {
  @private
    VNBarcodeSymbology _symbology;
    CIBarcodeDescriptor *_Nullable _barcodeDescriptor;
    NSString *_Nullable _payloadStringValue;
    NSData *_Nullable _payloadData;
}
@property(readonly, nonatomic, copy) VNBarcodeSymbology symbology;
@property(readonly, nonatomic, strong, nullable) CIBarcodeDescriptor *barcodeDescriptor;
@property(readonly, nonatomic, copy, nullable) NSString *payloadStringValue;
@property(readonly, nonatomic, copy, nullable) NSData *payloadData;
@end

@interface VNFaceObservation : VNDetectedObjectObservation {
  @private
    VNFaceLandmarks2D *_Nullable _landmarks;
    NSNumber *_Nullable _faceCaptureQuality;
    NSNumber *_Nullable _roll;
    NSNumber *_Nullable _yaw;
    NSNumber *_Nullable _pitch;
}
@property(readonly, nonatomic, strong, nullable) VNFaceLandmarks2D *landmarks;
@property(readonly, nonatomic, strong, nullable) NSNumber *faceCaptureQuality;
@property(readonly, nonatomic, strong, nullable) NSNumber *roll;
@property(readonly, nonatomic, strong, nullable) NSNumber *yaw;
@property(readonly, nonatomic, strong, nullable) NSNumber *pitch;
@end

/* -------------------------------------------------------------------------- */
/* Requests                                                                   */
/* -------------------------------------------------------------------------- */

@interface VNRequest : NSObject <NSCopying> {
  @protected
    VNRequestCompletionHandler _Nullable _completionHandler;
    NSArray<__kindof VNObservation *> *_Nullable _results;
    BOOL _preferBackgroundProcessing;
    BOOL _usesCPUOnly;
    NSUInteger _revision;
    BOOL _cancelled;
}
- (instancetype)init;
- (instancetype)initWithCompletionHandler:(nullable VNRequestCompletionHandler)completionHandler
    NS_DESIGNATED_INITIALIZER;

@property(readwrite, nonatomic, assign) BOOL preferBackgroundProcessing;
@property(readwrite, nonatomic, assign) BOOL usesCPUOnly;
@property(readonly, nonatomic, copy, nullable) NSArray<__kindof VNObservation *> *results;
@property(readonly, nonatomic, copy, nullable) VNRequestCompletionHandler completionHandler;
@property(readwrite, nonatomic, assign) NSUInteger revision;

@property(class, readonly, nonatomic, copy) NSIndexSet *supportedRevisions;
@property(class, readonly, nonatomic, assign) NSUInteger defaultRevision;
@property(class, readonly, nonatomic, assign) NSUInteger currentRevision;

- (void)cancel;
@end

@interface VNImageBasedRequest : VNRequest {
  @protected
    CGRect _regionOfInterest;
}
@property(readwrite, nonatomic, assign) CGRect regionOfInterest;
@end

@interface VNRecognizeTextRequest : VNImageBasedRequest <VNRequestProgressProviding> {
  @private
    NSArray<NSString *> *_recognitionLanguages;
    NSArray<NSString *> *_customWords;
    VNRequestTextRecognitionLevel _recognitionLevel;
    BOOL _usesLanguageCorrection;
    BOOL _automaticallyDetectsLanguage;
    float _minimumTextHeight;
    VNRequestProgressHandler _Nullable _progressHandler;
}
+ (nullable NSArray<NSString *> *)
    supportedRecognitionLanguagesForTextRecognitionLevel:
        (VNRequestTextRecognitionLevel)recognitionLevel
                                                revision:(NSUInteger)requestRevision
                                                   error:(NSError **)error;
- (nullable NSArray<NSString *> *)supportedRecognitionLanguagesAndReturnError:(NSError **)error;

@property(readwrite, nonatomic, copy) NSArray<NSString *> *recognitionLanguages;
@property(readwrite, nonatomic, copy) NSArray<NSString *> *customWords;
@property(readwrite, nonatomic, assign) VNRequestTextRecognitionLevel recognitionLevel;
@property(readwrite, nonatomic, assign) BOOL usesLanguageCorrection;
@property(readwrite, nonatomic, assign) BOOL automaticallyDetectsLanguage;
@property(readwrite, nonatomic, assign) float minimumTextHeight;
@property(readonly, copy, nullable) NSArray<VNRecognizedTextObservation *> *results;
@end

@interface VNDetectBarcodesRequest : VNImageBasedRequest {
  @private
    NSArray<VNBarcodeSymbology> *_symbologies;
    BOOL _coalesceCompositeSymbologies;
}
@property(class, nonatomic, readonly, copy) NSArray<VNBarcodeSymbology> *supportedSymbologies;
- (nullable NSArray<VNBarcodeSymbology> *)supportedSymbologiesAndReturnError:(NSError **)error;

@property(readwrite, nonatomic, copy) NSArray<VNBarcodeSymbology> *symbologies;
@property(readwrite, nonatomic, assign) BOOL coalesceCompositeSymbologies;
@property(readonly, copy, nullable) NSArray<VNBarcodeObservation *> *results;
@end

@interface VNDetectFaceLandmarksRequest : VNImageBasedRequest <VNFaceObservationAccepting> {
  @private
    VNRequestFaceLandmarksConstellation _constellation;
    NSArray<VNFaceObservation *> *_Nullable _inputFaceObservations;
}
@property(readwrite, nonatomic, assign) VNRequestFaceLandmarksConstellation constellation;
@property(readonly, copy, nullable) NSArray<VNFaceObservation *> *results;
@end

/* -------------------------------------------------------------------------- */
/* Image Request Handler                                                      */
/* -------------------------------------------------------------------------- */

@interface VNImageRequestHandler : NSObject {
  @private
    CGImageRef _Nullable _cgImage;
    CVPixelBufferRef _Nullable _pixelBuffer;
    CIImage *_Nullable _ciImage;
    NSURL *_Nullable _imageURL;
    NSData *_Nullable _imageData;
    NSDictionary *_options;
    CGImagePropertyOrientation _orientation;
}
- (instancetype)init NS_UNAVAILABLE;

- (instancetype)initWithCVPixelBuffer:(CVPixelBufferRef)pixelBuffer options:(NSDictionary *)options;
- (instancetype)initWithCVPixelBuffer:(CVPixelBufferRef)pixelBuffer
                          orientation:(CGImagePropertyOrientation)orientation
                              options:(NSDictionary *)options;

- (instancetype)initWithCGImage:(CGImageRef)image options:(NSDictionary *)options;
- (instancetype)initWithCGImage:(CGImageRef)image
                    orientation:(CGImagePropertyOrientation)orientation
                        options:(NSDictionary *)options;

- (instancetype)initWithCIImage:(CIImage *)image options:(NSDictionary *)options;
- (instancetype)initWithCIImage:(CIImage *)image
                    orientation:(CGImagePropertyOrientation)orientation
                        options:(NSDictionary *)options;

- (instancetype)initWithURL:(NSURL *)imageURL options:(NSDictionary *)options;
- (instancetype)initWithURL:(NSURL *)imageURL
                orientation:(CGImagePropertyOrientation)orientation
                    options:(NSDictionary *)options;

- (instancetype)initWithData:(NSData *)imageData options:(NSDictionary *)options;
- (instancetype)initWithData:(NSData *)imageData
                 orientation:(CGImagePropertyOrientation)orientation
                     options:(NSDictionary *)options;

- (BOOL)performRequests:(NSArray<VNRequest *> *)requests error:(NSError **)error;
@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_VISION_H */
