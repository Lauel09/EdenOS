#import <QuartzCore/CIContext.h>
#import <QuartzCore/CIImage.h>
#import <QuartzCore/CIFilter.h>
#import <QuartzCore/CIColor.h>
#import <QuartzCore/CIVector.h>
#import <Foundation/NSAffineTransform.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSString.h>
#import <Foundation/NSValue.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

@interface CIImage (CIContextPrivate)
- (CIFilter *)filter;
- (CGImageRef)CGImage;
- (CIColor *)color;
- (CIImage *)sourceImage;
- (BOOL)isCropped;
- (CGRect)cropRect;
- (BOOL)hasTransform;
- (CGAffineTransform)transform;
@end

typedef struct {
    CGFloat _C0[4];
    CGFloat _C1[4];
} CIGradientColors;

static void ci_gradient_evaluate(void *info, const CGFloat *inVal, CGFloat *output) {
    CGFloat x = inVal[0];
    CIGradientColors *colors = (CIGradientColors *)info;
    for (int i = 0; i < 4; i++) {
        output[i] = colors->_C0[i] + x * (colors->_C1[i] - colors->_C0[i]);
    }
}

static void ci_box_blur_rgba_pass(uint8_t *src, uint8_t *tmp, size_t w, size_t h, int radius) {
    if (radius <= 0 || w == 0 || h == 0) {
        return;
    }
    /* Horizontal pass: src -> tmp */
    for (size_t y = 0; y < h; y++) {
        const uint8_t *srow = src + y * w * 4;
        uint8_t *trow = tmp + y * w * 4;
        for (size_t x = 0; x < w; x++) {
            uint32_t sum[4] = {0, 0, 0, 0};
            uint32_t count = 0;
            int x0 = (int)x - radius;
            int x1 = (int)x + radius;
            if (x0 < 0) {
                x0 = 0;
            }
            if (x1 >= (int)w) {
                x1 = (int)w - 1;
            }
            for (int kx = x0; kx <= x1; kx++) {
                const uint8_t *p = srow + (size_t)kx * 4;
                sum[0] += p[0];
                sum[1] += p[1];
                sum[2] += p[2];
                sum[3] += p[3];
                count++;
            }
            uint8_t *dp = trow + x * 4;
            dp[0] = (uint8_t)(sum[0] / count);
            dp[1] = (uint8_t)(sum[1] / count);
            dp[2] = (uint8_t)(sum[2] / count);
            dp[3] = (uint8_t)(sum[3] / count);
        }
    }
    /* Vertical pass: tmp -> src */
    for (size_t y = 0; y < h; y++) {
        uint8_t *drow = src + y * w * 4;
        int y0 = (int)y - radius;
        int y1 = (int)y + radius;
        if (y0 < 0) {
            y0 = 0;
        }
        if (y1 >= (int)h) {
            y1 = (int)h - 1;
        }
        for (size_t x = 0; x < w; x++) {
            uint32_t sum[4] = {0, 0, 0, 0};
            uint32_t count = 0;
            for (int ky = y0; ky <= y1; ky++) {
                const uint8_t *p = tmp + ((size_t)ky * w + x) * 4;
                sum[0] += p[0];
                sum[1] += p[1];
                sum[2] += p[2];
                sum[3] += p[3];
                count++;
            }
            uint8_t *dp = drow + x * 4;
            dp[0] = (uint8_t)(sum[0] / count);
            dp[1] = (uint8_t)(sum[1] / count);
            dp[2] = (uint8_t)(sum[2] / count);
            dp[3] = (uint8_t)(sum[3] / count);
        }
    }
}

static CGAffineTransform ci_ctx_extract_transform(id obj) {
    if ([obj isKindOfClass:[NSAffineTransform class]]) {
        NSAffineTransformStruct ts = [(NSAffineTransform *)obj transformStruct];
        return CGAffineTransformMake(ts.m11, ts.m12, ts.m21, ts.m22, ts.tX, ts.tY);
    }
    if ([obj isKindOfClass:[NSValue class]]) {
        CGAffineTransform t = CGAffineTransformIdentity;
        [(NSValue *)obj getValue:&t];
        return t;
    }
    return CGAffineTransformIdentity;
}

@implementation CIContext

+ (CIContext *)context {
    return [self contextWithOptions:nil];
}

+ (CIContext *)contextWithOptions:(NSDictionary *)options {
    return [[[self alloc] initWithOptions:options] autorelease];
}

+ (CIContext *)contextWithCGContext:(CGContextRef)cgContext options:(NSDictionary *)options {
    return [[[self alloc] initWithCGContext:cgContext options:options] autorelease];
}

- (instancetype)init {
    return [self initWithOptions:nil];
}

- (instancetype)initWithOptions:(NSDictionary *)options {
    return [self initWithCGContext:NULL options:options];
}

- (instancetype)initWithCGContext:(CGContextRef)cgContext options:(NSDictionary *)options {
    self = [super init];
    if (self == nil) {
        return nil;
    }
    _cgContext = cgContext ? CGContextRetain(cgContext) : NULL;
    _options = [options copy];
    return self;
}

- (void)dealloc {
    if (_cgContext != NULL) {
        CGContextRelease(_cgContext);
    }
    [_options release];
    [super dealloc];
}

- (void)_renderImage:(CIImage *)image
       intoCGContext:(CGContextRef)ctx
              inRect:(CGRect)inRect
            fromRect:(CGRect)fromRect {
    if (ctx == NULL || image == nil) {
        return;
    }
    if (CGRectIsEmpty(inRect) || CGRectIsEmpty(fromRect) ||
        inRect.size.width <= 0.0 || inRect.size.height <= 0.0 ||
        fromRect.size.width <= 0.0 || fromRect.size.height <= 0.0) {
        return;
    }

    CIFilter *filter = [image filter];
    if (filter != nil) {
        NSString *filterName = [filter name];

        if ([filterName isEqualToString:@"CIConstantColorGenerator"]) {
            CIColor *c = [filter valueForKey:@"inputColor"];
            if (c != nil) {
                CGContextSaveGState(ctx);
                CGContextSetRGBFillColor(ctx, [c red], [c green], [c blue], [c alpha]);
                CGContextFillRect(ctx, inRect);
                CGContextRestoreGState(ctx);
            }
            return;
        }

        if ([filterName isEqualToString:@"CILinearGradient"]) {
            CIColor *startColor = [filter valueForKey:@"inputColor0"];
            CIColor *endColor = [filter valueForKey:@"inputColor1"];
            CIVector *startVector = [filter valueForKey:@"inputPoint0"];
            CIVector *endVector = [filter valueForKey:@"inputPoint1"];
            if (startColor != nil && endColor != nil && startVector != nil && endVector != nil) {
                CGFloat domain[2] = {0.0, 1.0};
                CGFloat range[8] = {0.0, 1.0, 0.0, 1.0, 0.0, 1.0, 0.0, 1.0};
                CGFunctionCallbacks callbacks = {0, ci_gradient_evaluate, NULL};
                CIGradientColors colors;
                colors._C0[0] = [startColor red];
                colors._C0[1] = [startColor green];
                colors._C0[2] = [startColor blue];
                colors._C0[3] = [startColor alpha];
                colors._C1[0] = [endColor red];
                colors._C1[1] = [endColor green];
                colors._C1[2] = [endColor blue];
                colors._C1[3] = [endColor alpha];

                CGFunctionRef function = CGFunctionCreate(&colors, 1, domain, 4, range, &callbacks);
                CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
                CGShadingRef shading = CGShadingCreateAxial(
                    colorSpace, CGPointMake([startVector X], [startVector Y]),
                    CGPointMake([endVector X], [endVector Y]), function, true, true);

                CGContextSaveGState(ctx);
                CGContextClipToRect(ctx, inRect);
                CGFloat sx = inRect.size.width / fromRect.size.width;
                CGFloat sy = inRect.size.height / fromRect.size.height;
                CGContextTranslateCTM(ctx, inRect.origin.x - fromRect.origin.x * sx,
                                      inRect.origin.y - fromRect.origin.y * sy);
                CGContextScaleCTM(ctx, sx, sy);
                CGContextDrawShading(ctx, shading);
                CGContextRestoreGState(ctx);

                CGShadingRelease(shading);
                CGColorSpaceRelease(colorSpace);
                CGFunctionRelease(function);
            }
            return;
        }

        if ([filterName isEqualToString:@"CIGaussianBlur"] ||
            [filterName isEqualToString:@"CIBoxBlur"]) {
            CIImage *inputImage = [filter valueForKey:@"inputImage"];
            if (inputImage == nil) {
                return;
            }
            NSNumber *radiusNum = [filter valueForKey:@"inputRadius"];
            double radius = radiusNum ? [radiusNum doubleValue] : 10.0;
            size_t bw = (size_t)ceil(fromRect.size.width);
            size_t bh = (size_t)ceil(fromRect.size.height);
            if (bw == 0 || bh == 0) {
                return;
            }
            uint8_t *buf = (uint8_t *)calloc(bh, bw * 4);
            if (buf == NULL) {
                return;
            }
            CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
            CGContextRef tmpCtx = CGBitmapContextCreate(
                buf, bw, bh, 8, bw * 4, cs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
            if (tmpCtx != NULL) {
                [self _renderImage:inputImage
                     intoCGContext:tmpCtx
                            inRect:CGRectMake(0.0, 0.0, (CGFloat)bw, (CGFloat)bh)
                          fromRect:fromRect];
                if (radius > 0.0) {
                    uint8_t *scratch = (uint8_t *)calloc(bh, bw * 4);
                    if (scratch != NULL) {
                        if ([filterName isEqualToString:@"CIBoxBlur"]) {
                            int r = (int)floor(radius / 2.0);
                            if (r < 1 && radius >= 1.0) {
                                r = 1;
                            }
                            ci_box_blur_rgba_pass(buf, scratch, bw, bh, r);
                        } else {
                            int r = (int)llround(radius);
                            if (r < 1) {
                                r = 1;
                            }
                            for (int pass = 0; pass < 3; pass++) {
                                ci_box_blur_rgba_pass(buf, scratch, bw, bh, r);
                            }
                        }
                        free(scratch);
                    }
                }
                CGImageRef blurredImg = CGBitmapContextCreateImage(tmpCtx);
                if (blurredImg != NULL) {
                    CGContextSaveGState(ctx);
                    CGContextDrawImage(ctx, inRect, blurredImg);
                    CGContextRestoreGState(ctx);
                    CGImageRelease(blurredImg);
                }
                CGContextRelease(tmpCtx);
            }
            CGColorSpaceRelease(cs);
            free(buf);
            return;
        }

        if ([filterName isEqualToString:@"CICrop"]) {
            CIImage *inputImage = [filter valueForKey:@"inputImage"];
            CIVector *rectVec = [filter valueForKey:@"inputRectangle"];
            if (inputImage == nil) {
                return;
            }
            if (rectVec != nil) {
                CGRect cropRect = [rectVec CGRectValue];
                CGRect inter = CGRectIntersection(fromRect, cropRect);
                if (CGRectIsNull(inter) || CGRectIsEmpty(inter)) {
                    return;
                }
                CGFloat sx = inRect.size.width / fromRect.size.width;
                CGFloat sy = inRect.size.height / fromRect.size.height;
                CGRect mappedClip = CGRectMake(
                    inRect.origin.x + (inter.origin.x - fromRect.origin.x) * sx,
                    inRect.origin.y + (inter.origin.y - fromRect.origin.y) * sy,
                    inter.size.width * sx, inter.size.height * sy);
                CGContextSaveGState(ctx);
                CGContextClipToRect(ctx, mappedClip);
                [self _renderImage:inputImage intoCGContext:ctx inRect:inRect fromRect:fromRect];
                CGContextRestoreGState(ctx);
            } else {
                [self _renderImage:inputImage intoCGContext:ctx inRect:inRect fromRect:fromRect];
            }
            return;
        }

        if ([filterName isEqualToString:@"CIAffineTransform"]) {
            CIImage *inputImage = [filter valueForKey:@"inputImage"];
            if (inputImage == nil) {
                return;
            }
            CGAffineTransform t = ci_ctx_extract_transform([filter valueForKey:@"inputTransform"]);
            CGContextSaveGState(ctx);
            CGContextClipToRect(ctx, inRect);
            CGFloat sx = inRect.size.width / fromRect.size.width;
            CGFloat sy = inRect.size.height / fromRect.size.height;
            CGContextTranslateCTM(ctx, inRect.origin.x - fromRect.origin.x * sx,
                                  inRect.origin.y - fromRect.origin.y * sy);
            CGContextScaleCTM(ctx, sx, sy);
            CGContextConcatCTM(ctx, t);
            CGRect srcExt = [inputImage extent];
            if (!CGRectIsEmpty(srcExt) && !CGRectIsInfinite(srcExt)) {
                [self _renderImage:inputImage intoCGContext:ctx inRect:srcExt fromRect:srcExt];
            } else {
                [self _renderImage:inputImage intoCGContext:ctx inRect:fromRect fromRect:fromRect];
            }
            CGContextRestoreGState(ctx);
            return;
        }

        if ([filterName isEqualToString:@"CISourceOverCompositing"]) {
            CIImage *bg = [filter valueForKey:@"inputBackgroundImage"];
            CIImage *fg = [filter valueForKey:@"inputImage"];
            if (bg != nil) {
                [self _renderImage:bg intoCGContext:ctx inRect:inRect fromRect:fromRect];
            }
            if (fg != nil) {
                [self _renderImage:fg intoCGContext:ctx inRect:inRect fromRect:fromRect];
            }
            return;
        }

        /* Generic fallback for any other filter with inputImage */
        CIImage *fallbackInput = [filter valueForKey:@"inputImage"];
        if (fallbackInput != nil) {
            [self _renderImage:fallbackInput intoCGContext:ctx inRect:inRect fromRect:fromRect];
        }
        return;
    }

    /* CIColor-backed image */
    CIColor *solidColor = [image color];
    if (solidColor != nil) {
        CGContextSaveGState(ctx);
        CGContextSetRGBFillColor(ctx, [solidColor red], [solidColor green], [solidColor blue],
                                 [solidColor alpha]);
        CGContextFillRect(ctx, inRect);
        CGContextRestoreGState(ctx);
        return;
    }

    /* Cropped image */
    if ([image isCropped]) {
        CIImage *src = [image sourceImage];
        if (src == nil) {
            return;
        }
        CGRect cropRect = [image cropRect];
        CGRect inter = CGRectIntersection(fromRect, cropRect);
        if (CGRectIsNull(inter) || CGRectIsEmpty(inter)) {
            return;
        }
        CGFloat sx = inRect.size.width / fromRect.size.width;
        CGFloat sy = inRect.size.height / fromRect.size.height;
        CGRect mappedClip = CGRectMake(
            inRect.origin.x + (inter.origin.x - fromRect.origin.x) * sx,
            inRect.origin.y + (inter.origin.y - fromRect.origin.y) * sy,
            inter.size.width * sx, inter.size.height * sy);
        CGContextSaveGState(ctx);
        CGContextClipToRect(ctx, mappedClip);
        [self _renderImage:src intoCGContext:ctx inRect:inRect fromRect:fromRect];
        CGContextRestoreGState(ctx);
        return;
    }

    /* Transformed image */
    if ([image hasTransform]) {
        CIImage *src = [image sourceImage];
        if (src == nil) {
            return;
        }
        CGAffineTransform t = [image transform];
        CGContextSaveGState(ctx);
        CGContextClipToRect(ctx, inRect);
        CGFloat sx = inRect.size.width / fromRect.size.width;
        CGFloat sy = inRect.size.height / fromRect.size.height;
        CGContextTranslateCTM(ctx, inRect.origin.x - fromRect.origin.x * sx,
                              inRect.origin.y - fromRect.origin.y * sy);
        CGContextScaleCTM(ctx, sx, sy);
        CGContextConcatCTM(ctx, t);
        CGRect srcExt = [src extent];
        if (!CGRectIsEmpty(srcExt) && !CGRectIsInfinite(srcExt)) {
            [self _renderImage:src intoCGContext:ctx inRect:srcExt fromRect:srcExt];
        } else {
            [self _renderImage:src intoCGContext:ctx inRect:fromRect fromRect:fromRect];
        }
        CGContextRestoreGState(ctx);
        return;
    }

    /* Plain CGImage-backed CIImage */
    CGImageRef cgImg = [image CGImage];
    if (cgImg != NULL) {
        CGFloat imgW = (CGFloat)CGImageGetWidth(cgImg);
        CGFloat imgH = (CGFloat)CGImageGetHeight(cgImg);
        if (imgW <= 0.0 || imgH <= 0.0) {
            return;
        }
        CGContextSaveGState(ctx);
        CGContextClipToRect(ctx, inRect);
        CGFloat sx = inRect.size.width / fromRect.size.width;
        CGFloat sy = inRect.size.height / fromRect.size.height;
        CGRect drawRect = CGRectMake(inRect.origin.x - fromRect.origin.x * sx,
                                     inRect.origin.y - fromRect.origin.y * sy,
                                     imgW * sx, imgH * sy);
        CGContextDrawImage(ctx, drawRect, cgImg);
        CGContextRestoreGState(ctx);
    }
}

- (CGImageRef)createCGImage:(CIImage *)image fromRect:(CGRect)fromRect {
    if (image == nil || CGRectIsEmpty(fromRect) || CGRectIsInfinite(fromRect) ||
        fromRect.size.width <= 0.0 || fromRect.size.height <= 0.0) {
        return NULL;
    }
    size_t w = (size_t)ceil(fromRect.size.width);
    size_t h = (size_t)ceil(fromRect.size.height);
    if (w == 0 || h == 0) {
        return NULL;
    }
    uint8_t *buf = (uint8_t *)calloc(h, w * 4);
    if (buf == NULL) {
        return NULL;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, w * 4, cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGImageRef result = NULL;
    if (ctx != NULL) {
        [self _renderImage:image
             intoCGContext:ctx
                    inRect:CGRectMake(0.0, 0.0, (CGFloat)w, (CGFloat)h)
                  fromRect:fromRect];
        result = CGBitmapContextCreateImage(ctx);
        CGContextRelease(ctx);
    }
    CGColorSpaceRelease(cs);
    free(buf);
    return result;
}

- (void)render:(CIImage *)image
      toBitmap:(void *)data
      rowBytes:(ptrdiff_t)rowBytes
        bounds:(CGRect)bounds
        format:(CIFormat)format
    colorSpace:(CGColorSpaceRef)colorSpace {
    if (image == nil || data == NULL || rowBytes <= 0 || CGRectIsEmpty(bounds) ||
        CGRectIsInfinite(bounds) || bounds.size.width <= 0.0 || bounds.size.height <= 0.0) {
        return;
    }
    size_t w = (size_t)ceil(bounds.size.width);
    size_t h = (size_t)ceil(bounds.size.height);
    if (w == 0 || h == 0 || (size_t)rowBytes < w * 4) {
        return;
    }
    uint8_t *rgba = (uint8_t *)calloc(h, w * 4);
    if (rgba == NULL) {
        return;
    }
    CGColorSpaceRef cs = colorSpace ? CGColorSpaceRetain(colorSpace) : CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(rgba, w, h, 8, w * 4, cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    if (ctx != NULL) {
        [self _renderImage:image
             intoCGContext:ctx
                    inRect:CGRectMake(0.0, 0.0, (CGFloat)w, (CGFloat)h)
                  fromRect:bounds];
        CGContextRelease(ctx);
    }
    CGColorSpaceRelease(cs);

    uint8_t *dstBase = (uint8_t *)data;
    for (size_t y = 0; y < h; y++) {
        const uint8_t *srow = rgba + y * w * 4;
        uint8_t *drow = dstBase + y * (size_t)rowBytes;
        for (size_t x = 0; x < w; x++) {
            const uint8_t *sp = srow + x * 4;
            uint8_t *dp = drow + x * 4;
            if (format == kCIFormatBGRA8) {
                dp[0] = sp[2];
                dp[1] = sp[1];
                dp[2] = sp[0];
                dp[3] = sp[3];
            } else if (format == kCIFormatARGB8) {
                dp[0] = sp[3];
                dp[1] = sp[0];
                dp[2] = sp[1];
                dp[3] = sp[2];
            } else if (format == kCIFormatABGR8) {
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
    free(rgba);
}

- (void)drawImage:(CIImage *)image atPoint:(CGPoint)atPoint fromRect:(CGRect)fromRect {
    CGRect inRect = CGRectMake(atPoint.x, atPoint.y, fromRect.size.width, fromRect.size.height);
    [self drawImage:image inRect:inRect fromRect:fromRect];
}

- (void)drawImage:(CIImage *)image inRect:(CGRect)inRect fromRect:(CGRect)fromRect {
    [self _renderImage:image intoCGContext:_cgContext inRect:inRect fromRect:fromRect];
}

@end
