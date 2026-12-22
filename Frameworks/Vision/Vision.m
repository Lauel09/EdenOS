/* SPDX-License-Identifier: MPL-2.0 */
#import "Vision.h"
#include <CoreFoundation/CoreFoundation.h>

/* -------------------------------------------------------------------------- */
/* Exported Constants                                                         */
/* -------------------------------------------------------------------------- */

const CGRect VNNormalizedIdentityRect = {{0.0, 0.0}, {1.0, 1.0}};

NSString *const VNErrorDomain = @"com.apple.Vision";

VNImageOption const VNImageOptionProperties = @"VNImageOptionProperties";
VNImageOption const VNImageOptionCameraIntrinsics = @"VNImageOptionCameraIntrinsics";
VNImageOption const VNImageOptionCIContext = @"VNImageOptionCIContext";

VNBarcodeSymbology const VNBarcodeSymbologyAztec = @"VNBarcodeSymbologyAztec";
VNBarcodeSymbology const VNBarcodeSymbologyCode39 = @"VNBarcodeSymbologyCode39";
VNBarcodeSymbology const VNBarcodeSymbologyCode39Checksum = @"VNBarcodeSymbologyCode39Checksum";
VNBarcodeSymbology const VNBarcodeSymbologyCode39FullASCII = @"VNBarcodeSymbologyCode39FullASCII";
VNBarcodeSymbology const VNBarcodeSymbologyCode39FullASCIIChecksum =
    @"VNBarcodeSymbologyCode39FullASCIIChecksum";
VNBarcodeSymbology const VNBarcodeSymbologyCode93 = @"VNBarcodeSymbologyCode93";
VNBarcodeSymbology const VNBarcodeSymbologyCode93i = @"VNBarcodeSymbologyCode93i";
VNBarcodeSymbology const VNBarcodeSymbologyCode128 = @"VNBarcodeSymbologyCode128";
VNBarcodeSymbology const VNBarcodeSymbologyDataMatrix = @"VNBarcodeSymbologyDataMatrix";
VNBarcodeSymbology const VNBarcodeSymbologyEAN8 = @"VNBarcodeSymbologyEAN8";
VNBarcodeSymbology const VNBarcodeSymbologyEAN13 = @"VNBarcodeSymbologyEAN13";
VNBarcodeSymbology const VNBarcodeSymbologyI2of5 = @"VNBarcodeSymbologyI2of5";
VNBarcodeSymbology const VNBarcodeSymbologyI2of5Checksum = @"VNBarcodeSymbologyI2of5Checksum";
VNBarcodeSymbology const VNBarcodeSymbologyITF14 = @"VNBarcodeSymbologyITF14";
VNBarcodeSymbology const VNBarcodeSymbologyPDF417 = @"VNBarcodeSymbologyPDF417";
VNBarcodeSymbology const VNBarcodeSymbologyQR = @"VNBarcodeSymbologyQR";
VNBarcodeSymbology const VNBarcodeSymbologyUPCE = @"VNBarcodeSymbologyUPCE";
VNBarcodeSymbology const VNBarcodeSymbologyCodabar = @"VNBarcodeSymbologyCodabar";
VNBarcodeSymbology const VNBarcodeSymbologyGS1DataBar = @"VNBarcodeSymbologyGS1DataBar";
VNBarcodeSymbology const VNBarcodeSymbologyGS1DataBarExpanded =
    @"VNBarcodeSymbologyGS1DataBarExpanded";
VNBarcodeSymbology const VNBarcodeSymbologyGS1DataBarLimited =
    @"VNBarcodeSymbologyGS1DataBarLimited";
VNBarcodeSymbology const VNBarcodeSymbologyMicroPDF417 = @"VNBarcodeSymbologyMicroPDF417";
VNBarcodeSymbology const VNBarcodeSymbologyMicroQR = @"VNBarcodeSymbologyMicroQR";
VNBarcodeSymbology const VNBarcodeSymbologyMSIPlessey = @"VNBarcodeSymbologyMSIPlessey";

static NSArray<VNBarcodeSymbology> *vnAllBarcodeSymbologies(void) {
    return @[
        VNBarcodeSymbologyAztec,
        VNBarcodeSymbologyCode39,
        VNBarcodeSymbologyCode39Checksum,
        VNBarcodeSymbologyCode39FullASCII,
        VNBarcodeSymbologyCode39FullASCIIChecksum,
        VNBarcodeSymbologyCode93,
        VNBarcodeSymbologyCode93i,
        VNBarcodeSymbologyCode128,
        VNBarcodeSymbologyDataMatrix,
        VNBarcodeSymbologyEAN8,
        VNBarcodeSymbologyEAN13,
        VNBarcodeSymbologyI2of5,
        VNBarcodeSymbologyI2of5Checksum,
        VNBarcodeSymbologyITF14,
        VNBarcodeSymbologyPDF417,
        VNBarcodeSymbologyQR,
        VNBarcodeSymbologyUPCE,
        VNBarcodeSymbologyCodabar,
        VNBarcodeSymbologyGS1DataBar,
        VNBarcodeSymbologyGS1DataBarExpanded,
        VNBarcodeSymbologyGS1DataBarLimited,
        VNBarcodeSymbologyMicroPDF417,
        VNBarcodeSymbologyMicroQR,
        VNBarcodeSymbologyMSIPlessey,
    ];
}

static NSArray<NSString *> *vnSupportedRecognitionLanguages(void) {
    return @[ @"en-US", @"fr-FR", @"it-IT", @"de-DE", @"es-ES", @"pt-BR" ];
}

/* -------------------------------------------------------------------------- */
/* Internal Request Helpers                                                   */
/* -------------------------------------------------------------------------- */

@interface VNRequest (EdenInternal)
- (BOOL)_isCancelled;
- (void)_setResults:(nullable NSArray<__kindof VNObservation *> *)results;
@end

/* -------------------------------------------------------------------------- */
/* VNObservation & Subclasses                                                 */
/* -------------------------------------------------------------------------- */

@implementation VNObservation

@synthesize uuid = _uuid;
@synthesize confidence = _confidence;
@synthesize requestRevision = _requestRevision;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _uuid = [[NSUUID UUID] retain];
        _confidence = 0.0f;
        _requestRevision = VNRequestRevisionUnspecified;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil) {
        NSUUID *decodedUUID = [coder decodeObjectOfClass:[NSUUID class] forKey:@"uuid"];
        _uuid = [(decodedUUID != nil ? decodedUUID : [NSUUID UUID]) retain];
        _confidence = [coder decodeFloatForKey:@"confidence"];
        _requestRevision = (NSUInteger)[coder decodeIntegerForKey:@"requestRevision"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_uuid forKey:@"uuid"];
    [coder encodeFloat:_confidence forKey:@"confidence"];
    [coder encodeInteger:(NSInteger)_requestRevision forKey:@"requestRevision"];
}

- (id)copyWithZone:(NSZone *)zone {
    VNObservation *copy = [[[self class] allocWithZone:zone] init];
    if (copy != nil) {
        [copy->_uuid release];
        copy->_uuid = [_uuid copyWithZone:zone];
        copy->_confidence = _confidence;
        copy->_requestRevision = _requestRevision;
    }
    return copy;
}

- (void)dealloc {
    [_uuid release];
    [super dealloc];
}

@end

@implementation VNDetectedObjectObservation

@synthesize boundingBox = _boundingBox;

+ (instancetype)observationWithBoundingBox:(CGRect)boundingBox {
    return [self observationWithRequestRevision:VNRequestRevisionUnspecified
                                    boundingBox:boundingBox];
}

+ (instancetype)observationWithRequestRevision:(NSUInteger)requestRevision
                                   boundingBox:(CGRect)boundingBox {
    VNDetectedObjectObservation *obs = [[[self alloc] init] autorelease];
    if (obs != nil) {
        obs->_requestRevision = requestRevision;
        obs->_boundingBox = boundingBox;
        obs->_confidence = 1.0f;
    }
    return obs;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _boundingBox = CGRectZero;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    VNDetectedObjectObservation *copy = [super copyWithZone:zone];
    if (copy != nil) {
        copy->_boundingBox = _boundingBox;
    }
    return copy;
}

@end

@implementation VNRectangleObservation

@synthesize topLeft = _topLeft;
@synthesize topRight = _topRight;
@synthesize bottomLeft = _bottomLeft;
@synthesize bottomRight = _bottomRight;

+ (instancetype)rectangleObservationWithRequestRevision:(NSUInteger)requestRevision
                                                topLeft:(CGPoint)topLeft
                                               topRight:(CGPoint)topRight
                                            bottomRight:(CGPoint)bottomRight
                                             bottomLeft:(CGPoint)bottomLeft {
    VNRectangleObservation *obs = [[[self alloc] init] autorelease];
    if (obs != nil) {
        obs->_requestRevision = requestRevision;
        obs->_topLeft = topLeft;
        obs->_topRight = topRight;
        obs->_bottomLeft = bottomLeft;
        obs->_bottomRight = bottomRight;
        CGFloat minX = topLeft.x < bottomLeft.x ? topLeft.x : bottomLeft.x;
        CGFloat maxX = topRight.x > bottomRight.x ? topRight.x : bottomRight.x;
        CGFloat minY = bottomLeft.y < bottomRight.y ? bottomLeft.y : bottomRight.y;
        CGFloat maxY = topLeft.y > topRight.y ? topLeft.y : topRight.y;
        obs->_boundingBox = CGRectMake(minX, minY, maxX - minX, maxY - minY);
        obs->_confidence = 1.0f;
    }
    return obs;
}

+ (instancetype)rectangleObservationWithRequestRevision:(NSUInteger)requestRevision
                                                topLeft:(CGPoint)topLeft
                                             bottomLeft:(CGPoint)bottomLeft
                                            bottomRight:(CGPoint)bottomRight
                                               topRight:(CGPoint)topRight {
    return [self rectangleObservationWithRequestRevision:requestRevision
                                                 topLeft:topLeft
                                                topRight:topRight
                                             bottomRight:bottomRight
                                              bottomLeft:bottomLeft];
}

- (id)copyWithZone:(NSZone *)zone {
    VNRectangleObservation *copy = [super copyWithZone:zone];
    if (copy != nil) {
        copy->_topLeft = _topLeft;
        copy->_topRight = _topRight;
        copy->_bottomLeft = _bottomLeft;
        copy->_bottomRight = _bottomRight;
    }
    return copy;
}

@end

@implementation VNRecognizedText

@synthesize string = _string;
@synthesize confidence = _confidence;
@synthesize requestRevision = _requestRevision;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _string = [@"" copy];
        _confidence = 0.0f;
        _requestRevision = VNRecognizeTextRequestRevision3;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil) {
        NSString *s = [coder decodeObjectOfClass:[NSString class] forKey:@"string"];
        _string = [(s != nil ? s : @"") copy];
        _confidence = [coder decodeFloatForKey:@"confidence"];
        _requestRevision = (NSUInteger)[coder decodeIntegerForKey:@"requestRevision"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_string forKey:@"string"];
    [coder encodeFloat:_confidence forKey:@"confidence"];
    [coder encodeInteger:(NSInteger)_requestRevision forKey:@"requestRevision"];
}

- (id)copyWithZone:(NSZone *)zone {
    VNRecognizedText *copy = [[[self class] allocWithZone:zone] init];
    if (copy != nil) {
        [copy->_string release];
        copy->_string = [_string copyWithZone:zone];
        copy->_confidence = _confidence;
        copy->_requestRevision = _requestRevision;
    }
    return copy;
}

- (nullable VNRectangleObservation *)boundingBoxForRange:(NSRange)range error:(NSError **)error {
    if (range.location + range.length > _string.length) {
        if (error != NULL) {
            *error = [NSError errorWithDomain:VNErrorDomain
                                         code:VNErrorOutOfBoundsError
                                     userInfo:nil];
        }
        return nil;
    }
    return [VNRectangleObservation
        rectangleObservationWithRequestRevision:_requestRevision
                                        topLeft:CGPointMake(0.0, 1.0)
                                       topRight:CGPointMake(1.0, 1.0)
                                    bottomRight:CGPointMake(1.0, 0.0)
                                     bottomLeft:CGPointMake(0.0, 0.0)];
}

- (void)dealloc {
    [_string release];
    [super dealloc];
}

@end

@implementation VNRecognizedTextObservation

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _candidates = [[NSArray alloc] init];
    }
    return self;
}

- (NSArray<VNRecognizedText *> *)topCandidates:(NSUInteger)maxCandidateCount {
    if (maxCandidateCount == 0 || _candidates.count == 0) {
        return @[];
    }
    NSUInteger limit = maxCandidateCount > 10 ? 10 : maxCandidateCount;
    if (limit >= _candidates.count) {
        return [[_candidates copy] autorelease];
    }
    return [_candidates subarrayWithRange:NSMakeRange(0, limit)];
}

- (id)copyWithZone:(NSZone *)zone {
    VNRecognizedTextObservation *copy = [super copyWithZone:zone];
    if (copy != nil) {
        [copy->_candidates release];
        copy->_candidates = [_candidates copyWithZone:zone];
    }
    return copy;
}

- (void)dealloc {
    [_candidates release];
    [super dealloc];
}

@end

@implementation VNBarcodeObservation

@synthesize symbology = _symbology;
@synthesize barcodeDescriptor = _barcodeDescriptor;
@synthesize payloadStringValue = _payloadStringValue;
@synthesize payloadData = _payloadData;

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _symbology = [VNBarcodeSymbologyQR copy];
        _barcodeDescriptor = nil;
        _payloadStringValue = nil;
        _payloadData = nil;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    VNBarcodeObservation *copy = [super copyWithZone:zone];
    if (copy != nil) {
        [copy->_symbology release];
        copy->_symbology = [_symbology copyWithZone:zone];
        copy->_barcodeDescriptor = [_barcodeDescriptor retain];
        copy->_payloadStringValue = [_payloadStringValue copyWithZone:zone];
        copy->_payloadData = [_payloadData copyWithZone:zone];
    }
    return copy;
}

- (void)dealloc {
    [_symbology release];
    [_barcodeDescriptor release];
    [_payloadStringValue release];
    [_payloadData release];
    [super dealloc];
}

@end

@implementation VNFaceObservation

@synthesize landmarks = _landmarks;
@synthesize faceCaptureQuality = _faceCaptureQuality;
@synthesize roll = _roll;
@synthesize yaw = _yaw;
@synthesize pitch = _pitch;

- (id)copyWithZone:(NSZone *)zone {
    VNFaceObservation *copy = [super copyWithZone:zone];
    if (copy != nil) {
        copy->_landmarks = [_landmarks retain];
        copy->_faceCaptureQuality = [_faceCaptureQuality copyWithZone:zone];
        copy->_roll = [_roll copyWithZone:zone];
        copy->_yaw = [_yaw copyWithZone:zone];
        copy->_pitch = [_pitch copyWithZone:zone];
    }
    return copy;
}

- (void)dealloc {
    [_landmarks release];
    [_faceCaptureQuality release];
    [_roll release];
    [_yaw release];
    [_pitch release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* VNRequest & Subclasses                                                     */
/* -------------------------------------------------------------------------- */

@implementation VNRequest

@synthesize preferBackgroundProcessing = _preferBackgroundProcessing;
@synthesize usesCPUOnly = _usesCPUOnly;
@synthesize results = _results;
@synthesize completionHandler = _completionHandler;
@synthesize revision = _revision;

+ (NSIndexSet *)supportedRevisions {
    return [NSIndexSet indexSetWithIndex:1];
}

+ (NSUInteger)defaultRevision {
    return [[self supportedRevisions] lastIndex];
}

+ (NSUInteger)currentRevision {
    return [[self supportedRevisions] lastIndex];
}

- (instancetype)init {
    return [self initWithCompletionHandler:nil];
}

- (instancetype)initWithCompletionHandler:(nullable VNRequestCompletionHandler)completionHandler {
    self = [super init];
    if (self != nil) {
        _completionHandler = [completionHandler copy];
        _results = nil;
        _preferBackgroundProcessing = NO;
        _usesCPUOnly = NO;
        _revision = [[self class] defaultRevision];
        _cancelled = NO;
    }
    return self;
}

- (void)cancel {
    _cancelled = YES;
}

- (BOOL)_isCancelled {
    return _cancelled;
}

- (void)_setResults:(nullable NSArray<__kindof VNObservation *> *)results {
    if (_results != results) {
        [_results release];
        _results = [results copy];
    }
}

- (id)copyWithZone:(NSZone *)zone {
    VNRequest *copy = [[[self class] allocWithZone:zone]
        initWithCompletionHandler:_completionHandler];
    if (copy != nil) {
        copy->_preferBackgroundProcessing = _preferBackgroundProcessing;
        copy->_usesCPUOnly = _usesCPUOnly;
        copy->_revision = _revision;
        copy->_results = nil;
        copy->_cancelled = NO;
    }
    return copy;
}

- (void)dealloc {
    [_completionHandler release];
    [_results release];
    [super dealloc];
}

@end

@implementation VNImageBasedRequest

@synthesize regionOfInterest = _regionOfInterest;

- (instancetype)initWithCompletionHandler:(nullable VNRequestCompletionHandler)completionHandler {
    self = [super initWithCompletionHandler:completionHandler];
    if (self != nil) {
        _regionOfInterest = VNNormalizedIdentityRect;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    VNImageBasedRequest *copy = [super copyWithZone:zone];
    if (copy != nil) {
        copy->_regionOfInterest = _regionOfInterest;
    }
    return copy;
}

@end

@implementation VNRecognizeTextRequest

@synthesize recognitionLanguages = _recognitionLanguages;
@synthesize customWords = _customWords;
@synthesize recognitionLevel = _recognitionLevel;
@synthesize usesLanguageCorrection = _usesLanguageCorrection;
@synthesize automaticallyDetectsLanguage = _automaticallyDetectsLanguage;
@synthesize minimumTextHeight = _minimumTextHeight;
@synthesize progressHandler = _progressHandler;
@dynamic results;

+ (NSIndexSet *)supportedRevisions {
    return [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(VNRecognizeTextRequestRevision1, 3)];
}

+ (NSUInteger)defaultRevision {
    return VNRecognizeTextRequestRevision3;
}

+ (NSUInteger)currentRevision {
    return VNRecognizeTextRequestRevision3;
}

+ (nullable NSArray<NSString *> *)
    supportedRecognitionLanguagesForTextRecognitionLevel:
        (VNRequestTextRecognitionLevel)recognitionLevel
                                                revision:(NSUInteger)requestRevision
                                                   error:(NSError **)error {
    (void)recognitionLevel;
    if (![[self supportedRevisions] containsIndex:requestRevision]) {
        if (error != NULL) {
            *error = [NSError errorWithDomain:VNErrorDomain
                                         code:VNErrorUnsupportedRevision
                                     userInfo:nil];
        }
        return nil;
    }
    return vnSupportedRecognitionLanguages();
}

- (nullable NSArray<NSString *> *)supportedRecognitionLanguagesAndReturnError:(NSError **)error {
    return [[self class]
        supportedRecognitionLanguagesForTextRecognitionLevel:_recognitionLevel
                                                    revision:_revision
                                                       error:error];
}

- (instancetype)initWithCompletionHandler:(nullable VNRequestCompletionHandler)completionHandler {
    self = [super initWithCompletionHandler:completionHandler];
    if (self != nil) {
        _recognitionLanguages = [@[ @"en_US" ] copy];
        _customWords = [[NSArray alloc] init];
        _recognitionLevel = VNRequestTextRecognitionLevelAccurate;
        _usesLanguageCorrection = YES;
        _automaticallyDetectsLanguage = NO;
        _minimumTextHeight = 0.0f;
        _progressHandler = nil;
    }
    return self;
}

- (BOOL)indeterminate {
    return NO;
}

- (id)copyWithZone:(NSZone *)zone {
    VNRecognizeTextRequest *copy = [super copyWithZone:zone];
    if (copy != nil) {
        copy.recognitionLanguages = _recognitionLanguages;
        copy.customWords = _customWords;
        copy.recognitionLevel = _recognitionLevel;
        copy.usesLanguageCorrection = _usesLanguageCorrection;
        copy.automaticallyDetectsLanguage = _automaticallyDetectsLanguage;
        copy.minimumTextHeight = _minimumTextHeight;
        copy.progressHandler = _progressHandler;
    }
    return copy;
}

- (void)dealloc {
    [_recognitionLanguages release];
    [_customWords release];
    [_progressHandler release];
    [super dealloc];
}

@end

@implementation VNDetectBarcodesRequest

@synthesize symbologies = _symbologies;
@synthesize coalesceCompositeSymbologies = _coalesceCompositeSymbologies;
@dynamic results;

+ (NSIndexSet *)supportedRevisions {
    return [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(VNDetectBarcodesRequestRevision1, 4)];
}

+ (NSUInteger)defaultRevision {
    return VNDetectBarcodesRequestRevision4;
}

+ (NSUInteger)currentRevision {
    return VNDetectBarcodesRequestRevision4;
}

+ (NSArray<VNBarcodeSymbology> *)supportedSymbologies {
    return vnAllBarcodeSymbologies();
}

- (nullable NSArray<VNBarcodeSymbology> *)supportedSymbologiesAndReturnError:(NSError **)error {
    if (![[[self class] supportedRevisions] containsIndex:_revision]) {
        if (error != NULL) {
            *error = [NSError errorWithDomain:VNErrorDomain
                                         code:VNErrorUnsupportedRevision
                                     userInfo:nil];
        }
        return nil;
    }
    return vnAllBarcodeSymbologies();
}

- (instancetype)initWithCompletionHandler:(nullable VNRequestCompletionHandler)completionHandler {
    self = [super initWithCompletionHandler:completionHandler];
    if (self != nil) {
        _symbologies = [vnAllBarcodeSymbologies() copy];
        _coalesceCompositeSymbologies = NO;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    VNDetectBarcodesRequest *copy = [super copyWithZone:zone];
    if (copy != nil) {
        copy.symbologies = _symbologies;
        copy.coalesceCompositeSymbologies = _coalesceCompositeSymbologies;
    }
    return copy;
}

- (void)dealloc {
    [_symbologies release];
    [super dealloc];
}

@end

@implementation VNDetectFaceLandmarksRequest

@synthesize constellation = _constellation;
@synthesize inputFaceObservations = _inputFaceObservations;
@dynamic results;

+ (NSIndexSet *)supportedRevisions {
    return [NSIndexSet
        indexSetWithIndexesInRange:NSMakeRange(VNDetectFaceLandmarksRequestRevision1, 3)];
}

+ (NSUInteger)defaultRevision {
    return VNDetectFaceLandmarksRequestRevision3;
}

+ (NSUInteger)currentRevision {
    return VNDetectFaceLandmarksRequestRevision3;
}

- (instancetype)initWithCompletionHandler:(nullable VNRequestCompletionHandler)completionHandler {
    self = [super initWithCompletionHandler:completionHandler];
    if (self != nil) {
        _constellation = VNRequestFaceLandmarksConstellation76Points;
        _inputFaceObservations = nil;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    VNDetectFaceLandmarksRequest *copy = [super copyWithZone:zone];
    if (copy != nil) {
        copy.constellation = _constellation;
        copy.inputFaceObservations = _inputFaceObservations;
    }
    return copy;
}

- (void)dealloc {
    [_inputFaceObservations release];
    [super dealloc];
}

@end

/* -------------------------------------------------------------------------- */
/* VNImageRequestHandler                                                      */
/* -------------------------------------------------------------------------- */

@implementation VNImageRequestHandler

- (instancetype)_initWithOrientation:(CGImagePropertyOrientation)orientation
                             options:(NSDictionary *)options {
    self = [super init];
    if (self != nil) {
        _cgImage = NULL;
        _pixelBuffer = NULL;
        _ciImage = nil;
        _imageURL = nil;
        _imageData = nil;
        _orientation = orientation;
        _options = options != nil ? [options copy] : [[NSDictionary alloc] init];
    }
    return self;
}

- (instancetype)initWithCVPixelBuffer:(CVPixelBufferRef)pixelBuffer
                              options:(NSDictionary *)options {
    return [self initWithCVPixelBuffer:pixelBuffer orientation:1 options:options];
}

- (instancetype)initWithCVPixelBuffer:(CVPixelBufferRef)pixelBuffer
                          orientation:(CGImagePropertyOrientation)orientation
                              options:(NSDictionary *)options {
    self = [self _initWithOrientation:orientation options:options];
    if (self != nil && pixelBuffer != NULL) {
        _pixelBuffer = (CVPixelBufferRef)CFRetain((CFTypeRef)pixelBuffer);
    }
    return self;
}

- (instancetype)initWithCGImage:(CGImageRef)image
                        options:(NSDictionary *)options {
    return [self initWithCGImage:image orientation:1 options:options];
}

- (instancetype)initWithCGImage:(CGImageRef)image
                    orientation:(CGImagePropertyOrientation)orientation
                        options:(NSDictionary *)options {
    self = [self _initWithOrientation:orientation options:options];
    if (self != nil && image != NULL) {
        _cgImage = CGImageRetain(image);
    }
    return self;
}

- (instancetype)initWithCIImage:(CIImage *)image
                        options:(NSDictionary *)options {
    return [self initWithCIImage:image orientation:1 options:options];
}

- (instancetype)initWithCIImage:(CIImage *)image
                    orientation:(CGImagePropertyOrientation)orientation
                        options:(NSDictionary *)options {
    self = [self _initWithOrientation:orientation options:options];
    if (self != nil) {
        _ciImage = [image retain];
    }
    return self;
}

- (instancetype)initWithURL:(NSURL *)imageURL options:(NSDictionary *)options {
    return [self initWithURL:imageURL orientation:1 options:options];
}

- (instancetype)initWithURL:(NSURL *)imageURL
                orientation:(CGImagePropertyOrientation)orientation
                    options:(NSDictionary *)options {
    self = [self _initWithOrientation:orientation options:options];
    if (self != nil) {
        _imageURL = [imageURL copy];
    }
    return self;
}

- (instancetype)initWithData:(NSData *)imageData options:(NSDictionary *)options {
    return [self initWithData:imageData orientation:1 options:options];
}

- (instancetype)initWithData:(NSData *)imageData
                 orientation:(CGImagePropertyOrientation)orientation
                     options:(NSDictionary *)options {
    self = [self _initWithOrientation:orientation options:options];
    if (self != nil) {
        _imageData = [imageData copy];
    }
    return self;
}

- (BOOL)performRequests:(NSArray<VNRequest *> *)requests error:(NSError **)error {
    if (error != NULL) {
        *error = nil;
    }
    if (requests == nil || requests.count == 0) {
        return YES;
    }
    for (VNRequest *req in requests) {
        if ([req _isCancelled]) {
            [req _setResults:nil];
            NSError *cancelErr = [NSError errorWithDomain:VNErrorDomain
                                                     code:VNErrorRequestCancelled
                                                 userInfo:nil];
            VNRequestCompletionHandler handler = req.completionHandler;
            if (handler != nil) {
                handler(req, cancelErr);
            }
            if (error != NULL && *error == nil) {
                *error = cancelErr;
            }
            continue;
        }
        /* Offline-first clean-room execution: no network/cloud calls. */
        [req _setResults:@[]];
        VNRequestCompletionHandler handler = req.completionHandler;
        if (handler != nil) {
            handler(req, nil);
        }
    }
    return error == NULL || *error == nil;
}

- (void)dealloc {
    if (_cgImage != NULL) {
        CGImageRelease(_cgImage);
        _cgImage = NULL;
    }
    if (_pixelBuffer != NULL) {
        CFRelease((CFTypeRef)_pixelBuffer);
        _pixelBuffer = NULL;
    }
    [_ciImage release];
    [_imageURL release];
    [_imageData release];
    [_options release];
    [super dealloc];
}

@end
