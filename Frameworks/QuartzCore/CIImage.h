#import <Foundation/NSObject.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreVideo/CoreVideo.h>

@class CIColor, CIFilter, NSData, NSDictionary, NSString;

typedef int CIFormat;

extern const CIFormat kCIFormatRGBA8;
extern const CIFormat kCIFormatARGB8;
extern const CIFormat kCIFormatBGRA8;
extern const CIFormat kCIFormatABGR8;

@interface CIImage : NSObject {
    CGImageRef _cgImage;
    CIFilter *_filter;
    CIColor *_color;
    CIImage *_sourceImage;
    CGRect _extent;
    BOOL _hasExtent;
    BOOL _isCropped;
    CGRect _cropRect;
    BOOL _hasTransform;
    CGAffineTransform _transform;
}

+ (CIImage *)emptyImage;
+ (CIImage *)imageWithCGImage:(CGImageRef)image;
+ (CIImage *)imageWithCGImage:(CGImageRef)image options:(NSDictionary *)options;
+ (CIImage *)imageWithColor:(CIColor *)color;
+ (CIImage *)imageWithData:(NSData *)data;
+ (CIImage *)imageWithData:(NSData *)data options:(NSDictionary *)options;
+ (CIImage *)imageWithCVPixelBuffer:(CVPixelBufferRef)pixelBuffer;
+ (CIImage *)imageWithCVPixelBuffer:(CVPixelBufferRef)pixelBuffer options:(NSDictionary *)options;

- (instancetype)initWithCGImage:(CGImageRef)cgImage;
- (instancetype)initWithCGImage:(CGImageRef)cgImage options:(NSDictionary *)options;
- (instancetype)initWithColor:(CIColor *)color;
- (instancetype)initWithData:(NSData *)data;
- (instancetype)initWithData:(NSData *)data options:(NSDictionary *)options;
- (instancetype)initWithCVPixelBuffer:(CVPixelBufferRef)pixelBuffer;
- (instancetype)initWithCVPixelBuffer:(CVPixelBufferRef)pixelBuffer options:(NSDictionary *)options;

- (CGRect)extent;
- (CGImageRef)CGImage;

- (CIImage *)imageByCroppingToRect:(CGRect)rect;
- (CIImage *)imageByApplyingTransform:(CGAffineTransform)matrix;
- (CIImage *)imageByApplyingFilter:(NSString *)filterName withInputParameters:(NSDictionary *)params;

@end
