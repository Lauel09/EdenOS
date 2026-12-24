#import <Foundation/NSObject.h>
#import <CoreGraphics/CoreGraphics.h>
#import <QuartzCore/CIImage.h>
#include <stddef.h>

@class NSDictionary;

@interface CIContext : NSObject {
    CGContextRef _cgContext;
    NSDictionary *_options;
}

+ (CIContext *)context;
+ (CIContext *)contextWithOptions:(NSDictionary *)options;
+ (CIContext *)contextWithCGContext:(CGContextRef)cgContext options:(NSDictionary *)options;

- (instancetype)init;
- (instancetype)initWithOptions:(NSDictionary *)options;
- (instancetype)initWithCGContext:(CGContextRef)cgContext options:(NSDictionary *)options;

- (CGImageRef)createCGImage:(CIImage *)image fromRect:(CGRect)fromRect;
- (void)render:(CIImage *)image
      toBitmap:(void *)data
      rowBytes:(ptrdiff_t)rowBytes
        bounds:(CGRect)bounds
        format:(CIFormat)format
    colorSpace:(CGColorSpaceRef)colorSpace;

- (void)drawImage:(CIImage *)image atPoint:(CGPoint)atPoint fromRect:(CGRect)fromRect;
- (void)drawImage:(CIImage *)image inRect:(CGRect)inRect fromRect:(CGRect)fromRect;

@end
