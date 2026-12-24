#import <QuartzCore/CIImage.h>
#import <QuartzCore/CIColor.h>
#import <QuartzCore/CIFilter.h>
#import <CoreGraphics/CGImageSource.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSString.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

const CIFormat kCIFormatRGBA8 = 264;
const CIFormat kCIFormatARGB8 = 265;
const CIFormat kCIFormatBGRA8 = 266;
const CIFormat kCIFormatABGR8 = 267;

@implementation CIImage

+ (CIImage *)emptyImage {
    return [[[self alloc] initWithCGImage:NULL] autorelease];
}

+ (CIImage *)imageWithCGImage:(CGImageRef)image {
    return [self imageWithCGImage:image options:nil];
}

+ (CIImage *)imageWithCGImage:(CGImageRef)image options:(NSDictionary *)options {
    if (image == NULL) {
        return nil;
    }
    return [[[self alloc] initWithCGImage:image options:options] autorelease];
}

+ (CIImage *)imageWithColor:(CIColor *)color {
    if (color == nil) {
        return nil;
    }
    return [[[self alloc] initWithColor:color] autorelease];
}

+ (CIImage *)imageWithData:(NSData *)data {
    return [self imageWithData:data options:nil];
}

+ (CIImage *)imageWithData:(NSData *)data options:(NSDictionary *)options {
    return [[[self alloc] initWithData:data options:options] autorelease];
}

+ (CIImage *)imageWithCVPixelBuffer:(CVPixelBufferRef)pixelBuffer {
    return [self imageWithCVPixelBuffer:pixelBuffer options:nil];
}

+ (CIImage *)imageWithCVPixelBuffer:(CVPixelBufferRef)pixelBuffer options:(NSDictionary *)options {
    return [[[self alloc] initWithCVPixelBuffer:pixelBuffer options:options] autorelease];
}

- (instancetype)initWithCGImage:(CGImageRef)cgImage {
    return [self initWithCGImage:cgImage options:nil];
}

- (instancetype)initWithCGImage:(CGImageRef)cgImage options:(NSDictionary *)options {
    (void)options;
    self = [super init];
    if (self == nil) {
        return nil;
    }
    _cgImage = CGImageRetain(cgImage);
    _filter = nil;
    _color = nil;
    _sourceImage = nil;
    _transform = CGAffineTransformIdentity;
    if (_cgImage != NULL) {
        _extent = CGRectMake(0.0, 0.0, (CGFloat)CGImageGetWidth(_cgImage),
                             (CGFloat)CGImageGetHeight(_cgImage));
        _hasExtent = YES;
    } else {
        _extent = CGRectZero;
        _hasExtent = NO;
    }
    return self;
}

- (instancetype)initWithColor:(CIColor *)color {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    if (color == nil) {
        [self release];
        return nil;
    }
    _color = [color retain];
    _extent = CGRectInfinite;
    _hasExtent = YES;
    _transform = CGAffineTransformIdentity;
    return self;
}

- (instancetype)initWithData:(NSData *)data {
    return [self initWithData:data options:nil];
}

- (instancetype)initWithData:(NSData *)data options:(NSDictionary *)options {
    (void)options;
    if (data == nil || [data length] == 0) {
        [self release];
        return nil;
    }
    CGImageSourceRef src = CGImageSourceCreateWithData((CFDataRef)data, NULL);
    if (src == NULL) {
        [self release];
        return nil;
    }
    CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, NULL);
    CFRelease(src);
    if (img == NULL) {
        [self release];
        return nil;
    }
    self = [self initWithCGImage:img options:options];
    CGImageRelease(img);
    return self;
}

- (instancetype)initWithCVPixelBuffer:(CVPixelBufferRef)pixelBuffer {
    return [self initWithCVPixelBuffer:pixelBuffer options:nil];
}

- (instancetype)initWithCVPixelBuffer:(CVPixelBufferRef)pixelBuffer
                              options:(NSDictionary *)options {
    (void)options;
    if (pixelBuffer == NULL) {
        [self release];
        return nil;
    }
    size_t w = CVPixelBufferGetWidth(pixelBuffer);
    size_t h = CVPixelBufferGetHeight(pixelBuffer);
    if (w == 0 || h == 0) {
        [self release];
        return nil;
    }
    if (CVPixelBufferLockBaseAddress(pixelBuffer, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) {
        [self release];
        return nil;
    }
    const uint8_t *srcBase = (const uint8_t *)CVPixelBufferGetBaseAddress(pixelBuffer);
    size_t srcBpr = CVPixelBufferGetBytesPerRow(pixelBuffer);
    OSType fmt = CVPixelBufferGetPixelFormatType(pixelBuffer);
    if (srcBase == NULL || srcBpr < w * 4) {
        CVPixelBufferUnlockBaseAddress(pixelBuffer, kCVPixelBufferLock_ReadOnly);
        [self release];
        return nil;
    }
    size_t dstBpr = w * 4;
    uint8_t *rgba = (uint8_t *)calloc(h, dstBpr);
    if (rgba == NULL) {
        CVPixelBufferUnlockBaseAddress(pixelBuffer, kCVPixelBufferLock_ReadOnly);
        [self release];
        return nil;
    }
    for (size_t y = 0; y < h; y++) {
        const uint8_t *srow = srcBase + y * srcBpr;
        uint8_t *drow = rgba + y * dstBpr;
        for (size_t x = 0; x < w; x++) {
            const uint8_t *sp = srow + x * 4;
            uint8_t *dp = drow + x * 4;
            if (fmt == kCVPixelFormatType_32BGRA) {
                dp[0] = sp[2];
                dp[1] = sp[1];
                dp[2] = sp[0];
                dp[3] = sp[3];
            } else if (fmt == kCVPixelFormatType_32ARGB) {
                dp[0] = sp[1];
                dp[1] = sp[2];
                dp[2] = sp[3];
                dp[3] = sp[0];
            } else if (fmt == kCVPixelFormatType_32ABGR) {
                dp[0] = sp[3];
                dp[1] = sp[2];
                dp[2] = sp[1];
                dp[3] = sp[0];
            } else {
                dp[0] = sp[0];
                dp[1] = sp[1];
                dp[2] = sp[2];
                dp[3] = sp[3];
            }
        }
    }
    CVPixelBufferUnlockBaseAddress(pixelBuffer, kCVPixelBufferLock_ReadOnly);

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(rgba, w, h, 8, dstBpr, cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGImageRef cgImg = ctx ? CGBitmapContextCreateImage(ctx) : NULL;
    if (ctx) {
        CGContextRelease(ctx);
    }
    CGColorSpaceRelease(cs);
    free(rgba);

    if (cgImg == NULL) {
        [self release];
        return nil;
    }
    self = [self initWithCGImage:cgImg options:options];
    CGImageRelease(cgImg);
    return self;
}

- (void)dealloc {
    CGImageRelease(_cgImage);
    [_filter release];
    [_color release];
    [_sourceImage release];
    [super dealloc];
}

- (CGRect)extent {
    if (_hasExtent) {
        return _extent;
    }
    if (_cgImage != NULL) {
        return CGRectMake(0.0, 0.0, (CGFloat)CGImageGetWidth(_cgImage),
                          (CGFloat)CGImageGetHeight(_cgImage));
    }
    if (_color != nil) {
        return CGRectInfinite;
    }
    return CGRectZero;
}

- (CGImageRef)CGImage {
    return _cgImage;
}

- (CIFilter *)filter {
    return _filter;
}

- (void)setFilter:(CIFilter *)filter {
    filter = [filter retain];
    [_filter release];
    _filter = filter;
}

- (void)setExtent:(CGRect)extent {
    _extent = extent;
    _hasExtent = YES;
}

- (CIColor *)color {
    return _color;
}

- (CIImage *)sourceImage {
    return _sourceImage;
}

- (BOOL)isCropped {
    return _isCropped;
}

- (CGRect)cropRect {
    return _cropRect;
}

- (BOOL)hasTransform {
    return _hasTransform;
}

- (CGAffineTransform)transform {
    return _transform;
}

- (CIImage *)imageByCroppingToRect:(CGRect)rect {
    CIImage *result = [[[CIImage alloc] initWithCGImage:NULL] autorelease];
    result->_sourceImage = [self retain];
    result->_isCropped = YES;
    result->_cropRect = rect;
    CGRect srcExt = [self extent];
    if (CGRectIsInfinite(srcExt)) {
        result->_extent = rect;
    } else if (CGRectIsEmpty(srcExt) || CGRectIsEmpty(rect)) {
        result->_extent = CGRectZero;
    } else {
        CGRect inter = CGRectIntersection(srcExt, rect);
        result->_extent = CGRectIsNull(inter) ? CGRectZero : inter;
    }
    result->_hasExtent = YES;
    return result;
}

- (CIImage *)imageByApplyingTransform:(CGAffineTransform)matrix {
    CIImage *result = [[[CIImage alloc] initWithCGImage:NULL] autorelease];
    result->_sourceImage = [self retain];
    result->_hasTransform = YES;
    result->_transform = matrix;
    CGRect srcExt = [self extent];
    if (CGRectIsInfinite(srcExt)) {
        result->_extent = CGRectInfinite;
    } else if (CGRectIsEmpty(srcExt)) {
        result->_extent = CGRectZero;
    } else {
        result->_extent = CGRectApplyAffineTransform(srcExt, matrix);
    }
    result->_hasExtent = YES;
    return result;
}

- (CIImage *)imageByApplyingFilter:(NSString *)filterName
               withInputParameters:(NSDictionary *)params {
    CIFilter *f = [CIFilter filterWithName:filterName withInputParameters:params];
    if (f == nil) {
        return nil;
    }
    [f setValue:self forKey:@"inputImage"];
    return [f outputImage];
}

@end
