/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreImage/CoreImage.h>

NSString *const kCIContextOutputColorSpace = @"output_color_space";
NSString *const kCIContextWorkingColorSpace = @"working_color_space";
NSString *const kCIInputImageKey = @"inputImage";
NSString *const kCIOutputImageKey = @"outputImage";
NSString *const kCIInputRadiusKey = @"inputRadius";

NSString *const CIDetectorTypeFace = @"CIDetectorTypeFace";
NSString *const CIDetectorTypeRectangle = @"CIDetectorTypeRectangle";
NSString *const CIDetectorTypeQRCode = @"CIDetectorTypeQRCode";
NSString *const CIDetectorTypeText = @"CIDetectorTypeText";

NSString *const CIDetectorAccuracy = @"CIDetectorAccuracy";
NSString *const CIDetectorAccuracyLow = @"CIDetectorAccuracyLow";
NSString *const CIDetectorAccuracyHigh = @"CIDetectorAccuracyHigh";

@implementation CIFeature

- (instancetype)initWithType:(NSString *)type bounds:(CGRect)bounds {
    self = [super init];
    if (self != nil) {
        _type = [type copy];
        _bounds = bounds;
    }
    return self;
}

- (void)dealloc {
    [_type release];
    [super dealloc];
}

- (NSString *)type {
    return _type;
}

- (CGRect)bounds {
    return _bounds;
}

@end

@implementation CIDetector

static BOOL ci_is_known_detector_type(NSString *type) {
    if (type == nil) {
        return NO;
    }
    return [type isEqualToString:CIDetectorTypeFace] ||
           [type isEqualToString:CIDetectorTypeText] ||
           [type isEqualToString:CIDetectorTypeRectangle] ||
           [type isEqualToString:CIDetectorTypeQRCode];
}

- (instancetype)initWithType:(NSString *)type
                     context:(CIContext *)context
                     options:(NSDictionary *)options {
    self = [super init];
    if (self != nil) {
        _type = [type copy];
        _context = [context retain];
        _options = [options copy];
    }
    return self;
}

- (void)dealloc {
    [_type release];
    [_context release];
    [_options release];
    [super dealloc];
}

+ (CIDetector *)detectorOfType:(NSString *)type
                       context:(CIContext *)context
                       options:(NSDictionary *)options {
    if (!ci_is_known_detector_type(type)) {
        return nil;
    }
    return [[[self alloc] initWithType:type context:context options:options] autorelease];
}

- (NSArray *)featuresInImage:(CIImage *)image {
    return [self featuresInImage:image options:nil];
}

- (NSArray *)featuresInImage:(CIImage *)image options:(NSDictionary *)options {
    (void)image;
    (void)options;
    return [NSArray array];
}

@end
