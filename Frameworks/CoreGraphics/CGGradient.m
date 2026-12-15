/* CoreGraphics CGGradient.
 *
 * Apple: CGGradientCreateWithColorComponents returns an opaque CGGradientRef
 * holding the caller's CGFloat components and locations (evenly spaced from 0
 * to 1 when locations is NULL).  The ravyn stub returned NULL for every call,
 * so a Mac binary could not create a gradient at all.  This is an original
 * implementation of the public API: scalar CGFloat values are copied, never
 * reinterpreted as Onyx2D's float.  No Apple binary was inspected.
 */
#import <CoreFoundation/CFArray.h>
#import <CoreGraphics/CGGradient.h>
#import <CoreGraphics/CGColor.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <CoreGraphics/CGContext.h>
#import <CoreGraphics/CGBitmapContext.h>
#import <CoreGraphics/CGAffineTransform.h>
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
-(void)dealloc {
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

CGGradientRef CGGradientCreateWithColors(CGColorSpaceRef colorSpace,
        CFArrayRef colors, const CGFloat locations[]) {
    CFIndex i, count = CFArrayGetCount(colors);
    size_t numberOfComponents = CGColorSpaceGetNumberOfComponents(colorSpace) + 1;
    CGFloat components[count * numberOfComponents];

    for (i = 0; i < count; i++) {
        CGColorRef color = (CGColorRef)CFArrayGetValueAtIndex(colors, i);
        size_t check = CGColorGetNumberOfComponents(color);
        size_t j;
        if (check == numberOfComponents) {
            const CGFloat *copy = CGColorGetComponents(color);
            for (j = 0; j < numberOfComponents; j++)
                components[i * numberOfComponents + j] = copy[j];
        } else {
            NSLog(@"CGGradientCreateWithColors, color spaces don't match, conversion not implemented");
            for (j = 0; j < numberOfComponents; j++)
                components[i * numberOfComponents + j] = 0;
        }
    }
    return CGGradientCreateWithColorComponents(colorSpace, components, locations, (size_t)count);
}

void CGGradientRelease(CGGradientRef self) {
    if (self == NULL) return;
    CFRelease(self);
}

CGGradientRef CGGradientRetain(CGGradientRef self) {
    if (self == NULL) return NULL;
    return (CGGradientRef)CFRetain(self);
}

/* Gradient drawing (Apple: CGContextDrawLinearGradient draws the gradient
   between the two points, clipped to the current clipping area; locations
   before the first / after the last stop are transparent unless the
   corresponding kCGGradientDraws* option extends the end colors).
   Original implementation: interpolate stop colors in the gradient's color
   space and fill device-space pixels (strips when axis-aligned), which the
   current clip then bounds.  CTM is reset to identity under save/restore so
   pixel positions are device pixels regardless of user-space transform. */

static int Z2GradientColor(CGGradient *g, CGFloat t, CGFloat *out) {
    if (t < g->_locations[0]) t = g->_locations[0];
    if (t > g->_locations[g->_count - 1]) t = g->_locations[g->_count - 1];
    if (g->_count == 1) {
        memcpy(out, g->_components, g->_componentsPerColor * sizeof(CGFloat));
        return 1;
    }
    size_t i = 0;
    while (i + 1 < g->_count && t > g->_locations[i + 1]) i++;
    CGFloat t0 = g->_locations[i], t1 = g->_locations[i + 1];
    CGFloat f = (t1 > t0) ? (t - t0) / (t1 - t0) : 0;
    for (size_t c = 0; c < g->_componentsPerColor; c++)
        out[c] = g->_components[i * g->_componentsPerColor + c] * (1 - f)
               + g->_components[(i + 1) * g->_componentsPerColor + c] * f;
    return 1;
}

static void Z2DeviceBounds(CGContextRef ctx, CGFloat *x0, CGFloat *y0, CGFloat *x1, CGFloat *y1) {
    /* Onyx2D's CGContextGetClipBoundingBox is unimplemented (returns zero),
       so an empty clip box falls back to a superset of the drawable area;
       the real clip is still enforced by the rasterizer on every fill. */
    CGRect clip = CGContextGetClipBoundingBox(ctx); /* user space */
    CGAffineTransform m = CGContextGetCTM(ctx);
    CGFloat mnx = 1e30, mny = 1e30, mxx = -1e30, mxy = -1e30;
    if (clip.size.width > 0 && clip.size.height > 0) {
        CGPoint pts[4] = { clip.origin,
            CGPointMake(clip.origin.x + clip.size.width, clip.origin.y),
            CGPointMake(clip.origin.x, clip.origin.y + clip.size.height),
            CGPointMake(clip.origin.x + clip.size.width, clip.origin.y + clip.size.height) };
        for (int i = 0; i < 4; i++) {
            CGPoint d = CGPointApplyAffineTransform(pts[i], m);
            if (d.x < mnx) mnx = d.x; if (d.x > mxx) mxx = d.x;
            if (d.y < mny) mny = d.y; if (d.y > mxy) mxy = d.y;
        }
    }
    if (CGContextIsBitmapContext(ctx)) {
        CGFloat w = (CGFloat)CGBitmapContextGetWidth(ctx), h = (CGFloat)CGBitmapContextGetHeight(ctx);
        if (mnx == 1e30) { mnx = 0; mny = 0; mxx = w; mxy = h; }
        if (mnx < 0) mnx = 0; if (mny < 0) mny = 0;
        if (mxx > w) mxx = w; if (mxy > h) mxy = h;
    } else if (mnx == 1e30) {
        mnx = 0; mny = 0; mxx = 0; mxy = 0;
    }
    *x0 = mnx; *y0 = mny; *x1 = mxx; *y1 = mxy;
}

void CGContextDrawLinearGradient(CGContextRef ctx, CGGradientRef grad, CGPoint start, CGPoint end,
                                 CGGradientDrawingOptions options) {
    CGGradient *g = (CGGradient *)grad;
    if (!ctx || !g || g->_count == 0) return;
    CGAffineTransform m = CGContextGetCTM(ctx);
    CGPoint ds = CGPointApplyAffineTransform(start, m);
    CGPoint de = CGPointApplyAffineTransform(end, m);
    CGFloat dx = de.x - ds.x, dy = de.y - ds.y;
    CGFloat len = sqrt(dx*dx + dy*dy);
    if (len == 0) return;
    CGFloat ux = dx / len, uy = dy / len;
    CGFloat x0, y0, x1, y1; Z2DeviceBounds(ctx, &x0, &y0, &x1, &y1);
    int ix0 = (int)floor(x0), iy0 = (int)floor(y0), ix1 = (int)ceil(x1), iy1 = (int)ceil(y1);
    CGFloat comps[16]; unsigned ncomp = g->_componentsPerColor > 16 ? 16 : g->_componentsPerColor;
    CGContextSaveGState(ctx);
    CGContextSetCTM(ctx, CGAffineTransformIdentity);
    CGContextSetFillColorSpace(ctx, g->_colorSpace);
    CGContextSetShouldAntialias(ctx, false);
    int axisAligned = (uy == 0 || ux == 0);
    if (axisAligned) {
        /* one strip per device pixel along the axis */
        if (ux != 0) {
            for (int x = ix0; x < ix1; x++) {
                CGFloat px = x + 0.5;
                CGFloat t = ((px - ds.x) * ux + ((y0+y1)/2 - ds.y) * uy) / len;
                if (t < g->_locations[0] && !(options & kCGGradientDrawsBeforeStartLocation)) continue;
                if (t > g->_locations[g->_count-1] && !(options & kCGGradientDrawsAfterEndLocation)) continue;
                if (!Z2GradientColor(g, t, comps)) continue;
                CGContextSetFillColor(ctx, comps);
                CGContextFillRect(ctx, CGRectMake(x, y0, 1, y1 - y0));
            }
        } else {
            for (int y = iy0; y < iy1; y++) {
                CGFloat py = y + 0.5;
                CGFloat t = ((x0+x1)/2 - ds.x) * ux + (py - ds.y) * uy;
                t /= len;
                if (t < g->_locations[0] && !(options & kCGGradientDrawsBeforeStartLocation)) continue;
                if (t > g->_locations[g->_count-1] && !(options & kCGGradientDrawsAfterEndLocation)) continue;
                if (!Z2GradientColor(g, t, comps)) continue;
                CGContextSetFillColor(ctx, comps);
                CGContextFillRect(ctx, CGRectMake(x0, y, x1 - x0, 1));
            }
        }
    } else {
        for (int y = iy0; y < iy1; y++) for (int x = ix0; x < ix1; x++) {
            CGFloat px = x + 0.5, py = y + 0.5;
            CGFloat t = ((px - ds.x) * ux + (py - ds.y) * uy) / len;
            if (t < g->_locations[0] && !(options & kCGGradientDrawsBeforeStartLocation)) continue;
            if (t > g->_locations[g->_count-1] && !(options & kCGGradientDrawsAfterEndLocation)) continue;
            if (!Z2GradientColor(g, t, comps)) continue;
            CGContextSetFillColor(ctx, comps);
            CGContextFillRect(ctx, CGRectMake(x, y, 1, 1));
        }
    }
    (void)ncomp;
    CGContextRestoreGState(ctx);
}

void CGContextDrawRadialGradient(CGContextRef ctx, CGGradientRef grad, CGPoint start, CGFloat startRadius,
                                 CGPoint end, CGFloat endRadius, CGGradientDrawingOptions options) {
    CGGradient *g = (CGGradient *)grad;
    if (!ctx || !g || g->_count == 0) return;
    CGAffineTransform m = CGContextGetCTM(ctx);
    CGPoint ds = CGPointApplyAffineTransform(start, m);
    CGPoint de = CGPointApplyAffineTransform(end, m);
    /* device-space radii scale by average CTM scale */
    CGFloat sx = sqrt(m.a*m.a + m.b*m.b), sy = sqrt(m.c*m.c + m.d*m.d);
    CGFloat scale = (sx + sy) / 2; if (scale == 0) scale = 1;
    CGFloat r0 = startRadius * scale, r1 = endRadius * scale;
    CGFloat Dx = de.x - ds.x, Dy = de.y - ds.y, dr = r1 - r0;
    CGFloat x0, y0, x1, y1; Z2DeviceBounds(ctx, &x0, &y0, &x1, &y1);
    int ix0 = (int)floor(x0), iy0 = (int)floor(y0), ix1 = (int)ceil(x1), iy1 = (int)ceil(y1);
    CGFloat comps[16];
    CGContextSaveGState(ctx);
    CGContextSetCTM(ctx, CGAffineTransformIdentity);
    CGContextSetFillColorSpace(ctx, g->_colorSpace);
    CGContextSetShouldAntialias(ctx, false);
    for (int y = iy0; y < iy1; y++) for (int x = ix0; x < ix1; x++) {
        CGFloat px = x + 0.5, py = y + 0.5;
        CGFloat ex = px - ds.x, ey = py - ds.y;
        /* solve |E - tD| = r0 + t dr for t */
        CGFloat A = Dx*Dx + Dy*Dy - dr*dr;
        CGFloat B = -2 * (ex*Dx + ey*Dy) - 2 * r0 * dr;
        CGFloat C = ex*ex + ey*ey - r0*r0;
        CGFloat t;
        if (fabs(A) < 1e-12) { if (fabs(B) < 1e-12) continue; t = -C / B; }
        else {
            CGFloat disc = B*B - 4*A*C; if (disc < 0) continue;
            CGFloat sq = sqrt(disc);
            CGFloat t1 = (-B + sq) / (2*A), t2 = (-B - sq) / (2*A);
            t = (t1 >= 0 && (t1 <= t2 || t2 < 0)) ? t1 : t2;
            if (t < 0) t = t1 >= 0 ? t1 : t2;
        }
        if (t < g->_locations[0] && !(options & kCGGradientDrawsBeforeStartLocation)) continue;
        if (t > g->_locations[g->_count-1] && !(options & kCGGradientDrawsAfterEndLocation)) continue;
        if (!Z2GradientColor(g, t, comps)) continue;
        CGContextSetFillColor(ctx, comps);
        CGContextFillRect(ctx, CGRectMake(x, y, 1, 1));
    }
    CGContextRestoreGState(ctx);
}

/* SDK: CGContext.h (macOS 14+).  Angle 0 is the positive x axis and grows
   toward positive y; the gradient locations span the full turn.  Same
   per-pixel device-space evaluation as the radial sweep above. */
void CGContextDrawConicGradient(CGContextRef ctx, CGGradientRef grad, CGPoint center, CGFloat angle) {
    CGGradient *g = (CGGradient *)grad;
    if (!ctx || !g || g->_count == 0) return;
    CGAffineTransform m = CGContextGetCTM(ctx);
    CGPoint dc = CGPointApplyAffineTransform(center, m);
    CGFloat x0, y0, x1, y1; Z2DeviceBounds(ctx, &x0, &y0, &x1, &y1);
    int ix0 = (int)floor(x0), iy0 = (int)floor(y0), ix1 = (int)ceil(x1), iy1 = (int)ceil(y1);
    CGFloat comps[16];
    CGContextSaveGState(ctx);
    CGContextSetCTM(ctx, CGAffineTransformIdentity);
    CGContextSetFillColorSpace(ctx, g->_colorSpace);
    CGContextSetShouldAntialias(ctx, false);
    for (int y = iy0; y < iy1; y++) for (int x = ix0; x < ix1; x++) {
        CGFloat px = x + 0.5, py = y + 0.5;
        CGFloat t = atan2(py - dc.y, px - dc.x) - angle;
        while (t < 0) t += 2 * M_PI;
        while (t >= 2 * M_PI) t -= 2 * M_PI;
        t /= (2 * M_PI);
        if (!Z2GradientColor(g, t, comps)) continue;
        CGContextSetFillColor(ctx, comps);
        CGContextFillRect(ctx, CGRectMake(x, y, 1, 1));
    }
    CGContextRestoreGState(ctx);
}
