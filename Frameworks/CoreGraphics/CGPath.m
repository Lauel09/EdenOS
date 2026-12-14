/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGPath.h>
#import <Onyx2D/O2Path.h>
#import <Onyx2D/O2MutablePath.h>
#import "CGConversions.h"
#include <math.h>

void CGPathRelease(CGPathRef self) {
   O2PathRelease(self);
}

CGPathRef CGPathRetain(CGPathRef self) {
   return (CGPathRef)O2PathRetain(self);
}

bool CGPathEqualToPath(CGPathRef self,CGPathRef other) {
   return O2PathEqualToPath(self,other);
}

CGRect CGPathGetBoundingBox(CGPathRef self) {
   /* Host: the geometric bounding box of an empty path is CGRectNull. */
   if (self == NULL || O2PathIsEmpty(self))
       return CGRectNull;
   return O2PathGetBoundingBox(self);
}

CGPoint CGPathGetCurrentPoint(CGPathRef self) {
   return O2PathGetCurrentPoint(self);
}

bool CGPathIsEmpty(CGPathRef self) {
   return O2PathIsEmpty(self);
}

bool CGPathIsRect(CGPathRef self,CGRect *rect) {
   return O2PathIsRect(self,rect);
}

void CGPathApply(CGPathRef self,void *info,CGPathApplierFunction function) {
   return O2PathApply(self,info,O2PathApplierFunctionFromCG(function));
}

CGMutablePathRef CGPathCreateMutableCopy(CGPathRef self) {
   return O2PathCreateMutableCopy(self);
}

CGPathRef CGPathCreateCopy(CGPathRef self) {
   return (CGPathRef)O2PathCreateCopy(self);
}

CGMutablePathRef CGPathCreateMutableCopyByTransformingPath(CGPathRef path, const CGAffineTransform *transform) {
   CGMutablePathRef result = CGPathCreateMutableCopy(path);
   if (result != NULL && transform != NULL)
       O2PathApplyTransform(result, O2AffineTransformFromCG(*transform));
   return result;
}

CGPathRef CGPathCreateCopyByTransformingPath(CGPathRef path, const CGAffineTransform *transform) {
   CGMutablePathRef mutable = CGPathCreateMutableCopyByTransformingPath(path, transform);
   CGPathRef result = CGPathCreateCopy(mutable);
   CGPathRelease(mutable);
   return result;
}

bool CGPathContainsPoint(CGPathRef self,const CGAffineTransform *xform,CGPoint point,bool evenOdd) {
   return O2PathContainsPoint(self,O2AffineTransformPtrFromCG(xform),point,evenOdd);
}

CGMutablePathRef CGPathCreateMutable(void) {
   return O2PathCreateMutable();
}

void CGPathMoveToPoint(CGMutablePathRef self,const CGAffineTransform *xform,CGFloat x,CGFloat y) {
   O2PathMoveToPoint(self,O2AffineTransformPtrFromCG(xform),x,y);
}

void CGPathAddLineToPoint(CGMutablePathRef self,const CGAffineTransform *xform,CGFloat x,CGFloat y) {
   O2PathAddLineToPoint(self,O2AffineTransformPtrFromCG(xform),x,y);
}

void CGPathAddCurveToPoint(CGMutablePathRef self,const CGAffineTransform *xform,CGFloat cp1x,CGFloat cp1y,CGFloat cp2x,CGFloat cp2y,CGFloat x,CGFloat y) {
   O2PathAddCurveToPoint(self,O2AffineTransformPtrFromCG(xform),cp1x,cp1y,cp2x,cp2y,x,y);
}

void CGPathAddQuadCurveToPoint(CGMutablePathRef self,const CGAffineTransform *xform,CGFloat cpx,CGFloat cpy,CGFloat x,CGFloat y) {
   O2PathAddQuadCurveToPoint(self,O2AffineTransformPtrFromCG(xform),cpx,cpy,x,y);
}

void CGPathCloseSubpath(CGMutablePathRef self) {
   O2PathCloseSubpath(self);
}

void CGPathAddLines(CGMutablePathRef self,const CGAffineTransform *xform,const CGPoint *points,size_t count) {
   O2PathAddLines(self,O2AffineTransformPtrFromCG(xform),points,count);
}

void CGPathAddRect(CGMutablePathRef self,const CGAffineTransform *xform,CGRect rect) {
   O2PathAddRect(self,O2AffineTransformPtrFromCG(xform),rect);
}

CGPathRef CGPathCreateWithRect(CGRect rect,const CGAffineTransform *transform) {
   CGMutablePathRef mutablePath=CGPathCreateMutable();
   CGPathRef path;
   CGPoint corner[4]={
    {CGRectGetMinX(rect),CGRectGetMinY(rect)},
    {CGRectGetMaxX(rect),CGRectGetMinY(rect)},
    {CGRectGetMaxX(rect),CGRectGetMaxY(rect)},
    {CGRectGetMinX(rect),CGRectGetMaxY(rect)},
   };

   /* Apply the matrix in CGFloat (double) here: Onyx2D transforms are float,
      and the host-measured element coordinates are exact doubles. */
   for(int i=0;i<4;i++){
    if(transform!=NULL)
     corner[i]=CGPointApplyAffineTransform(corner[i],*transform);
    if(i==0)
     CGPathMoveToPoint(mutablePath,NULL,corner[i].x,corner[i].y);
    else
     CGPathAddLineToPoint(mutablePath,NULL,corner[i].x,corner[i].y);
   }
   CGPathCloseSubpath(mutablePath);
   path=CGPathCreateCopy(mutablePath);
   CGPathRelease(mutablePath);
   return path;
}

void CGPathAddRects(CGMutablePathRef self,const CGAffineTransform *xform,const CGRect *rects,size_t count) {
   O2PathAddRects(self,O2AffineTransformPtrFromCG(xform),rects,count);
}

/* Arcs are built here, not via O2PathAddArc: Onyx2D's sweep uses
   __builtin_abs on a double, truncating pi/2 to 1.0 radian. Apple segments
   an arc into cubics of at most 90 degrees (host probe, F41-cgprobe). */
static void addArc(CGMutablePathRef self, const CGAffineTransform *xform,
                   CGFloat cx, CGFloat cy, CGFloat radius, CGFloat startAngle, CGFloat sweep) {
    double a0 = startAngle;
    double sx = cx + radius * cos(a0), sy = cy + radius * sin(a0);
    if (CGPathIsEmpty(self))
        CGPathMoveToPoint(self, xform, sx, sy);
    else
        CGPathAddLineToPoint(self, xform, sx, sy);
    if (sweep == 0 || radius == 0)
        return;
    /* Host CG uses 90 degree segments plus a remainder (not equal segments),
       each an exact circle cubic with tangent k = 4/3 tan(step/4). */
    double dir = sweep < 0 ? -1 : 1;
    double remainder = fabs((double)sweep);
    double angle = a0;
    while (remainder > 1e-9) {
        double step = remainder > M_PI / 2 ? M_PI / 2 : remainder;
        double k = 4.0 / 3.0 * tan(step / 4.0) * radius;
        double a = angle, b = angle + dir * step;
        double x0 = cx + radius * cos(a), y0 = cy + radius * sin(a);
        double x1 = cx + radius * cos(b), y1 = cy + radius * sin(b);
        CGPathAddCurveToPoint(self, xform,
                              x0 - dir * k * sin(a), y0 + dir * k * cos(a),
                              x1 + dir * k * sin(b), y1 - dir * k * cos(b),
                              x1, y1);
        angle = b;
        remainder -= step;
    }
}

void CGPathAddArc(CGMutablePathRef self,const CGAffineTransform *xform,CGFloat x,CGFloat y,CGFloat radius,CGFloat startRadian,CGFloat endRadian,bool clockwise) {
    /* Host CG keeps the raw angles: a 0..2pi arc is a full circle, a 0..0 arc
       is only the start point (fmod would collapse both to sweep 0). */
    double twoPi = 2 * M_PI;
    double sweep = endRadian - startRadian;
    if (!clockwise) {
        while (sweep < 0) sweep += twoPi;
        while (sweep > twoPi + 1e-9) sweep -= twoPi;
        if (sweep > twoPi) sweep = twoPi;
    } else {
        while (sweep > 0) sweep -= twoPi;
        while (sweep < -twoPi - 1e-9) sweep += twoPi;
        if (sweep < -twoPi) sweep = -twoPi;
    }
    addArc(self, xform, x, y, radius, startRadian, sweep);
}

void CGPathAddRelativeArc(CGMutablePathRef self,const CGAffineTransform *xform,CGFloat x,CGFloat y,CGFloat radius,CGFloat startAngle,CGFloat delta) {
    addArc(self, xform, x, y, radius, startAngle, delta);
}

void CGPathAddArcToPoint(CGMutablePathRef self,const CGAffineTransform *xform,CGFloat tx1,CGFloat ty1,CGFloat tx2,CGFloat ty2,CGFloat radius) {
   O2PathAddArcToPoint(self,O2AffineTransformPtrFromCG(xform),tx1,ty1,tx2,ty2,radius);
}

void CGPathAddEllipseInRect(CGMutablePathRef self,const CGAffineTransform *xform,CGRect rect) {
   O2PathAddEllipseInRect(self,O2AffineTransformPtrFromCG(xform),rect);
}

void CGPathAddPath(CGMutablePathRef self,const CGAffineTransform *xform,CGPathRef other) {
   O2PathAddPath(self,O2AffineTransformPtrFromCG(xform),other);
}

/* Host-measured element constants (tools/tests/F41): Apple's four cubic
   segments per ellipse use the classic kappa = 4(sqrt(2)-1)/3. */
#define F41_KAPPA 0.5522847498307936

static void addEllipse(CGMutablePathRef path, const CGAffineTransform *xform, CGRect rect) {
    CGFloat rx = rect.size.width / 2, ry = rect.size.height / 2;
    CGFloat cx = rect.origin.x + rx, cy = rect.origin.y + ry;
    CGFloat kx = rx * F41_KAPPA, ky = ry * F41_KAPPA;
    CGPathMoveToPoint(path, xform, cx + rx, cy);
    CGPathAddCurveToPoint(path, xform, cx + rx, cy + ky, cx + kx, cy + ry, cx, cy + ry);
    CGPathAddCurveToPoint(path, xform, cx - kx, cy + ry, cx - rx, cy + ky, cx - rx, cy);
    CGPathAddCurveToPoint(path, xform, cx - rx, cy - ky, cx - kx, cy - ry, cx, cy - ry);
    CGPathAddCurveToPoint(path, xform, cx + kx, cy - ry, cx + rx, cy - ky, cx + rx, cy);
    CGPathCloseSubpath(path);
}

CGPathRef CGPathCreateWithEllipseInRect(CGRect rect, const CGAffineTransform *transform) {
    CGMutablePathRef path = CGPathCreateMutable();
    addEllipse(path, transform, rect);
    CGPathRef result = CGPathCreateCopy(path);
    CGPathRelease(path);
    return result;
}

void CGPathAddRoundedRect(CGMutablePathRef path, const CGAffineTransform *xform, CGRect rect,
                         CGFloat cornerWidth, CGFloat cornerHeight) {
    CGFloat x = rect.origin.x, y = rect.origin.y, w = rect.size.width, h = rect.size.height;
    CGFloat rx = cornerWidth < 0 ? 0 : cornerWidth, ry = cornerHeight < 0 ? 0 : cornerHeight;
    if (rx > w / 2) rx = w / 2;
    if (ry > h / 2) ry = h / 2;
    if (rx == 0 || ry == 0) {
        CGPathAddRect(path, xform, rect);
        return;
    }
    CGFloat kx = rx * F41_KAPPA, ky = ry * F41_KAPPA;
    CGPathMoveToPoint(path, xform, x + w, y + h / 2);
    CGPathAddLineToPoint(path, xform, x + w, y + h - ry);
    CGPathAddCurveToPoint(path, xform, x + w, y + h - ry + ky, x + w - rx + kx, y + h, x + w - rx, y + h);
    CGPathAddLineToPoint(path, xform, x + rx, y + h);
    CGPathAddCurveToPoint(path, xform, x + rx - kx, y + h, x, y + h - ry + ky, x, y + h - ry);
    CGPathAddLineToPoint(path, xform, x, y + ry);
    CGPathAddCurveToPoint(path, xform, x, y + ry - ky, x + rx - kx, y, x + rx, y);
    CGPathAddLineToPoint(path, xform, x + w - rx, y);
    CGPathAddCurveToPoint(path, xform, x + w - rx + kx, y, x + w, y + ry - ky, x + w, y + ry);
    CGPathCloseSubpath(path);
}

CGPathRef CGPathCreateWithRoundedRect(CGRect rect, CGFloat cornerWidth, CGFloat cornerHeight,
                                     const CGAffineTransform *transform) {
    CGMutablePathRef path = CGPathCreateMutable();
    CGPathAddRoundedRect(path, transform, rect, cornerWidth, cornerHeight);
    CGPathRef result = CGPathCreateCopy(path);
    CGPathRelease(path);
    return result;
}

static CGFloat cubicAt(CGFloat p0, CGFloat p1, CGFloat p2, CGFloat p3, CGFloat t) {
    CGFloat u = 1 - t;
    return u * u * u * p0 + 3 * u * u * t * p1 + 3 * u * t * t * p2 + t * t * t * p3;
}

static void includePoint(CGRect *box, CGFloat x, CGFloat y, bool *any) {
    if (!*any) {
        box->origin.x = x; box->origin.y = y; box->size.width = 0; box->size.height = 0;
        *any = true;
        return;
    }
    CGFloat maxX = box->origin.x + box->size.width, maxY = box->origin.y + box->size.height;
    if (x < box->origin.x) box->origin.x = x;
    if (y < box->origin.y) box->origin.y = y;
    if (x > maxX) maxX = x;
    if (y > maxY) maxY = y;
    box->size.width = maxX - box->origin.x;
    box->size.height = maxY - box->origin.y;
}

/* Extrema of one Bezier component: solve B'(t)=0 in (0,1) and add the
   curve's points at those t. */
static void includeQuad(CGRect *box, CGPoint p0, CGPoint p1, CGPoint p2, bool *any) {
    includePoint(box, p2.x, p2.y, any);
    for (int axis = 0; axis < 2; axis++) {
        CGFloat a = axis ? p0.y : p0.x, b = axis ? p1.y : p1.x, c = axis ? p2.y : p2.x;
        CGFloat den = a - 2 * b + c;
        if (den != 0) {
            CGFloat t = (a - b) / den;
            if (t > 0 && t < 1) {
                CGFloat u = 1 - t;
                CGFloat v = u * u * a + 2 * u * t * b + t * t * c;
                if (axis) includePoint(box, p2.x, v, any);
                else includePoint(box, v, p2.y, any);
            }
        }
    }
}

static void includeCubic(CGRect *box, CGPoint p0, CGPoint p1, CGPoint p2, CGPoint p3, bool *any) {
    includePoint(box, p3.x, p3.y, any);
    for (int axis = 0; axis < 2; axis++) {
        CGFloat a = axis ? p0.y : p0.x, b = axis ? p1.y : p1.x;
        CGFloat c = axis ? p2.y : p2.x, d = axis ? p3.y : p3.x;
        CGFloat qa = -a + 3 * b - 3 * c + d;
        CGFloat qb = 2 * (a - 2 * b + c);
        CGFloat qc = b - a;
        CGFloat ts[2];
        int nt = 0;
        if (qa == 0) {
            if (qb != 0) ts[nt++] = -qc / qb;
        } else {
            CGFloat disc = qb * qb - 4 * qa * qc;
            if (disc >= 0) {
                CGFloat sq = sqrt(disc);
                ts[nt++] = (-qb + sq) / (2 * qa);
                ts[nt++] = (-qb - sq) / (2 * qa);
            }
        }
        for (int i = 0; i < nt; i++) {
            CGFloat t = ts[i];
            if (t > 0 && t < 1) {
                CGFloat v = cubicAt(a, b, c, d, t);
                if (axis) includePoint(box, p3.x, v, any);
                else includePoint(box, v, p3.y, any);
            }
        }
    }
}

CGRect CGPathGetPathBoundingBox(CGPathRef self) {
    CGRect box = CGRectNull;
    bool any = false;
    if (self == NULL)
        return CGRectNull;
    unsigned n = O2PathNumberOfElements(self);
    const unsigned char *elements = O2PathElements(self);
    const O2Point *points = O2PathPoints(self);
    CGPoint current = {0, 0};
    unsigned pi = 0;
    for (unsigned i = 0; i < n; i++) {
        switch (elements[i]) {
        case kO2PathElementMoveToPoint:
            current = CGPointMake(points[pi].x, points[pi].y);
            includePoint(&box, current.x, current.y, &any);
            pi += 1;
            break;
        case kO2PathElementAddLineToPoint:
            current = CGPointMake(points[pi].x, points[pi].y);
            includePoint(&box, current.x, current.y, &any);
            pi += 1;
            break;
        case kO2PathElementAddQuadCurveToPoint: {
            CGPoint c = CGPointMake(points[pi].x, points[pi].y);
            CGPoint e = CGPointMake(points[pi + 1].x, points[pi + 1].y);
            includeQuad(&box, current, c, e, &any);
            current = e;
            pi += 2;
            break;
        }
        case kO2PathElementAddCurveToPoint: {
            CGPoint c1 = CGPointMake(points[pi].x, points[pi].y);
            CGPoint c2 = CGPointMake(points[pi + 1].x, points[pi + 1].y);
            CGPoint e = CGPointMake(points[pi + 2].x, points[pi + 2].y);
            includeCubic(&box, current, c1, c2, e, &any);
            current = e;
            pi += 3;
            break;
        }
        case kO2PathElementCloseSubpath:
        default:
            break;
        }
    }
    return any ? box : CGRectNull;
}

typedef struct {
    CGPathApplyBlock block;
} CGPathBlockInfo;

static void applyBlock(void *info, const CGPathElement *element) {
    ((CGPathBlockInfo *)info)->block(element);
}

void CGPathApplyWithBlock(CGPathRef path, CGPathApplyBlock block) {
    if (path == NULL || block == NULL)
        return;
    CGPathBlockInfo info = {block};
    CGPathApply(path, &info, applyBlock);
}
