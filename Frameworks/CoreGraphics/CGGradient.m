/* CoreGraphics CGGradient.
 *
 * P8-CG-1: Span-level 1024-entry LUT linear, radial (two-circle quadratic),
 * and conic gradients routed directly into Onyx2D's O2Context_builtin span
 * pipeline, replacing the legacy 1x1 CGContextFillRect loop.
 */
#import <CoreFoundation/CFArray.h>
#import <CoreGraphics/CGGradient.h>
#import <CoreGraphics/CGColor.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <CoreGraphics/CGContext.h>
#import <CoreGraphics/CGBitmapContext.h>
#import <CoreGraphics/CGAffineTransform.h>
#import <Onyx2D/O2Context_builtin.h>
#import <Onyx2D/O2ColorSpace.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

@interface CGGradient : NSObject {
@public
    CGColorSpaceRef _colorSpace;
    size_t _count;
    size_t _componentsPerColor;
    CGFloat *_components;
    CGFloat *_locations;
}
@end

@implementation CGGradient
- (void)dealloc {
    if (_colorSpace != NULL) CFRelease(_colorSpace);
    if (_components != NULL) free(_components);
    if (_locations != NULL) free(_locations);
    [super dealloc];
}
@end

CGGradientRef CGGradientCreateWithColorComponents(CGColorSpaceRef colorSpace,
        const CGFloat components[], const CGFloat locations[], size_t count) {
    if (colorSpace == NULL || components == NULL || count == 0)
        return NULL;

    CGGradient *self = [CGGradient alloc];
    self->_colorSpace = (CGColorSpaceRef)CFRetain(colorSpace);
    self->_count = count;
    self->_componentsPerColor = CGColorSpaceGetNumberOfComponents(colorSpace) + 1;
    size_t n = self->_componentsPerColor * count;
    self->_components = (CGFloat *)malloc(n * sizeof(CGFloat));
    if (self->_components == NULL) { [self release]; return NULL; }
    memcpy(self->_components, components, n * sizeof(CGFloat));

    self->_locations = (CGFloat *)malloc(count * sizeof(CGFloat));
    if (self->_locations == NULL) { [self release]; return NULL; }
    if (locations != NULL) {
        memcpy(self->_locations, locations, count * sizeof(CGFloat));
    } else {
        for (size_t i = 0; i < count; i++)
            self->_locations[i] = (count == 1) ? 0.0 : (CGFloat)i / (CGFloat)(count - 1);
    }
    return (CGGradientRef)self;
}

static void CGGradientColorToRGBA(CGColorRef color, CGFloat outRGBA[4]) {
    outRGBA[0] = 0.0; outRGBA[1] = 0.0; outRGBA[2] = 0.0; outRGBA[3] = 1.0;
    if (color == NULL)
        return;
    size_t n = CGColorGetNumberOfComponents(color);
    const CGFloat *c = CGColorGetComponents(color);
    if (c == NULL || n == 0)
        return;
    if (n == 2) {
        outRGBA[0] = c[0]; outRGBA[1] = c[0]; outRGBA[2] = c[0]; outRGBA[3] = c[1];
    } else if (n == 4) {
        outRGBA[0] = c[0]; outRGBA[1] = c[1]; outRGBA[2] = c[2]; outRGBA[3] = c[3];
    } else if (n == 5) {
        CGFloat w = 1.0 - c[3];
        outRGBA[0] = (c[0] > w) ? 0.0 : (w - c[0]);
        outRGBA[1] = (c[1] > w) ? 0.0 : (w - c[1]);
        outRGBA[2] = (c[2] > w) ? 0.0 : (w - c[2]);
        outRGBA[3] = c[4];
    } else {
        outRGBA[0] = c[0]; outRGBA[1] = c[0]; outRGBA[2] = c[0]; outRGBA[3] = c[n - 1];
    }
}

CGGradientRef CGGradientCreateWithColors(CGColorSpaceRef colorSpace,
        CFArrayRef colors, const CGFloat locations[]) {
    if (colors == NULL)
        return NULL;
    CFIndex count = CFArrayGetCount(colors);
    if (count <= 0)
        return NULL;

    CGColorSpaceRef targetSpace = colorSpace;
    BOOL releaseSpace = NO;
    if (targetSpace == NULL) {
        CGColorRef first = (CGColorRef)CFArrayGetValueAtIndex(colors, 0);
        targetSpace = (first != NULL) ? CGColorGetColorSpace(first) : NULL;
        if (targetSpace == NULL) {
            targetSpace = CGColorSpaceCreateDeviceRGB();
            releaseSpace = YES;
        }
    }

    size_t numberOfComponents = CGColorSpaceGetNumberOfComponents(targetSpace) + 1;
    CGFloat *components = (CGFloat *)calloc((size_t)count * numberOfComponents, sizeof(CGFloat));
    if (components == NULL) {
        if (releaseSpace) CGColorSpaceRelease(targetSpace);
        return NULL;
    }

    for (CFIndex i = 0; i < count; i++) {
        CGColorRef color = (CGColorRef)CFArrayGetValueAtIndex(colors, i);
        size_t check = (color != NULL) ? CGColorGetNumberOfComponents(color) : 0;
        CGFloat *dst = components + (size_t)i * numberOfComponents;

        if (color != NULL && check == numberOfComponents &&
            CGColorGetColorSpace(color) == targetSpace) {
            const CGFloat *copy = CGColorGetComponents(color);
            for (size_t j = 0; j < numberOfComponents; j++)
                dst[j] = copy[j];
        } else {
            /* Convert into target color space via normalized RGBA. */
            CGFloat rgba[4];
            CGGradientColorToRGBA(color, rgba);
            if (numberOfComponents == 2) {
                dst[0] = 0.2126 * rgba[0] + 0.7152 * rgba[1] + 0.0722 * rgba[2];
                dst[1] = rgba[3];
            } else if (numberOfComponents == 4) {
                dst[0] = rgba[0]; dst[1] = rgba[1]; dst[2] = rgba[2]; dst[3] = rgba[3];
            } else if (numberOfComponents == 5) {
                CGFloat k = 1.0 - fmax(rgba[0], fmax(rgba[1], rgba[2]));
                if (k >= 1.0 - 1e-6) {
                    dst[0] = 0.0; dst[1] = 0.0; dst[2] = 0.0; dst[3] = 1.0;
                } else {
                    dst[0] = (1.0 - rgba[0] - k) / (1.0 - k);
                    dst[1] = (1.0 - rgba[1] - k) / (1.0 - k);
                    dst[2] = (1.0 - rgba[2] - k) / (1.0 - k);
                    dst[3] = k;
                }
                dst[4] = rgba[3];
            } else {
                for (size_t j = 0; j + 1 < numberOfComponents; j++)
                    dst[j] = (j < 3) ? rgba[j] : 0.0;
                dst[numberOfComponents - 1] = rgba[3];
            }
        }
    }

    CGGradientRef grad = CGGradientCreateWithColorComponents(targetSpace, components, locations, (size_t)count);
    free(components);
    if (releaseSpace) CGColorSpaceRelease(targetSpace);
    return grad;
}

void CGGradientRelease(CGGradientRef self) {
    if (self == NULL) return;
    CFRelease(self);
}

CGGradientRef CGGradientRetain(CGGradientRef self) {
    if (self == NULL) return NULL;
    return (CGGradientRef)CFRetain(self);
}

static void CGGradientPrepareStops(CGGradient *g,
                                   O2Float *outLocs,
                                   O2argb32f *outColors,
                                   size_t count) {
    size_t nc = g->_componentsPerColor;
    for (size_t i = 0; i < count; i++) {
        outLocs[i] = (O2Float)g->_locations[i];
        const CGFloat *c = g->_components + i * nc;
        O2Float r = 0.0f, gr = 0.0f, b = 0.0f, a = 1.0f;
        if (nc == 2) {
            r = gr = b = (O2Float)c[0];
            a = (O2Float)c[1];
        } else if (nc == 4) {
            r = (O2Float)c[0];
            gr = (O2Float)c[1];
            b = (O2Float)c[2];
            a = (O2Float)c[3];
        } else if (nc == 5) {
            O2Float w = 1.0f - (O2Float)c[3];
            r = ((O2Float)c[0] > w) ? 0.0f : (w - (O2Float)c[0]);
            gr = ((O2Float)c[1] > w) ? 0.0f : (w - (O2Float)c[1]);
            b = ((O2Float)c[2] > w) ? 0.0f : (w - (O2Float)c[2]);
            a = (O2Float)c[4];
        } else if (nc >= 1) {
            r = gr = b = (O2Float)c[0];
            a = (nc > 1) ? (O2Float)c[nc - 1] : 1.0f;
        }
        outColors[i] = O2argb32fInit(r, gr, b, a);
    }
}

void CGContextDrawLinearGradient(CGContextRef ctx, CGGradientRef grad, CGPoint start, CGPoint end,
                                 CGGradientDrawingOptions options) {
    CGGradient *g = (CGGradient *)grad;
    if (!ctx || !g || g->_count == 0)
        return;

    size_t count = g->_count;
    O2Float stackLocs[32];
    O2argb32f stackColors[32];
    O2Float *locs = (count <= 32) ? stackLocs : (O2Float *)malloc(count * sizeof(O2Float));
    O2argb32f *colors = (count <= 32) ? stackColors : (O2argb32f *)malloc(count * sizeof(O2argb32f));
    if (locs == NULL || colors == NULL) {
        if (locs != stackLocs) free(locs);
        if (colors != stackColors) free(colors);
        return;
    }
    CGGradientPrepareStops(g, locs, colors, count);

    id ctxObj = (id)ctx;
    if ([ctxObj isKindOfClass:[O2Context_builtin class]]) {
        O2ContextDrawLinearGradient_builtin((O2Context_builtin *)ctxObj,
                                            O2PointMake((O2Float)start.x, (O2Float)start.y),
                                            O2PointMake((O2Float)end.x, (O2Float)end.y),
                                            (options & kCGGradientDrawsBeforeStartLocation) != 0,
                                            (options & kCGGradientDrawsAfterEndLocation) != 0,
                                            count, locs, colors);
    }

    if (locs != stackLocs) free(locs);
    if (colors != stackColors) free(colors);
}

void CGContextDrawRadialGradient(CGContextRef ctx, CGGradientRef grad, CGPoint start, CGFloat startRadius,
                                 CGPoint end, CGFloat endRadius, CGGradientDrawingOptions options) {
    CGGradient *g = (CGGradient *)grad;
    if (!ctx || !g || g->_count == 0)
        return;

    size_t count = g->_count;
    O2Float stackLocs[32];
    O2argb32f stackColors[32];
    O2Float *locs = (count <= 32) ? stackLocs : (O2Float *)malloc(count * sizeof(O2Float));
    O2argb32f *colors = (count <= 32) ? stackColors : (O2argb32f *)malloc(count * sizeof(O2argb32f));
    if (locs == NULL || colors == NULL) {
        if (locs != stackLocs) free(locs);
        if (colors != stackColors) free(colors);
        return;
    }
    CGGradientPrepareStops(g, locs, colors, count);

    id ctxObj = (id)ctx;
    if ([ctxObj isKindOfClass:[O2Context_builtin class]]) {
        O2ContextDrawRadialGradient_builtin((O2Context_builtin *)ctxObj,
                                            O2PointMake((O2Float)start.x, (O2Float)start.y),
                                            (O2Float)startRadius,
                                            O2PointMake((O2Float)end.x, (O2Float)end.y),
                                            (O2Float)endRadius,
                                            (options & kCGGradientDrawsBeforeStartLocation) != 0,
                                            (options & kCGGradientDrawsAfterEndLocation) != 0,
                                            count, locs, colors);
    }

    if (locs != stackLocs) free(locs);
    if (colors != stackColors) free(colors);
}

void CGContextDrawConicGradient(CGContextRef ctx, CGGradientRef grad, CGPoint center, CGFloat angle) {
    CGGradient *g = (CGGradient *)grad;
    if (!ctx || !g || g->_count == 0)
        return;

    size_t count = g->_count;
    O2Float stackLocs[32];
    O2argb32f stackColors[32];
    O2Float *locs = (count <= 32) ? stackLocs : (O2Float *)malloc(count * sizeof(O2Float));
    O2argb32f *colors = (count <= 32) ? stackColors : (O2argb32f *)malloc(count * sizeof(O2argb32f));
    if (locs == NULL || colors == NULL) {
        if (locs != stackLocs) free(locs);
        if (colors != stackColors) free(colors);
        return;
    }
    CGGradientPrepareStops(g, locs, colors, count);

    id ctxObj = (id)ctx;
    if ([ctxObj isKindOfClass:[O2Context_builtin class]]) {
        O2ContextDrawConicGradient_builtin((O2Context_builtin *)ctxObj,
                                           O2PointMake((O2Float)center.x, (O2Float)center.y),
                                           (O2Float)angle,
                                           count, locs, colors);
    }

    if (locs != stackLocs) free(locs);
    if (colors != stackColors) free(colors);
}
