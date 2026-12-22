/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_COREIMAGE_CIDETECTOR_H
#define EDEN_COREIMAGE_CIDETECTOR_H

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>

@class CIContext;
@class CIImage;

extern NSString *const CIDetectorTypeFace;
extern NSString *const CIDetectorTypeRectangle;
extern NSString *const CIDetectorTypeQRCode;
extern NSString *const CIDetectorTypeText;

extern NSString *const CIDetectorAccuracy;
extern NSString *const CIDetectorAccuracyLow;
extern NSString *const CIDetectorAccuracyHigh;

@interface CIFeature : NSObject {
    NSString *_type;
    CGRect _bounds;
}

@property (readonly, retain) NSString *type;
@property (readonly, assign) CGRect bounds;

@end

@interface CIDetector : NSObject {
    NSString *_type;
    CIContext *_context;
    NSDictionary *_options;
}

+ (CIDetector *)detectorOfType:(NSString *)type
                       context:(CIContext *)context
                       options:(NSDictionary *)options;

- (NSArray *)featuresInImage:(CIImage *)image;
- (NSArray *)featuresInImage:(CIImage *)image options:(NSDictionary *)options;

@end

#endif /* EDEN_COREIMAGE_CIDETECTOR_H */
