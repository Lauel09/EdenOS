/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGPath.h>
#import <Onyx2D/O2Path.h>
#import <Onyx2D/O2MutablePath.h>
#import "CGConversions.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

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

/* ---------- path copy operations (SDK: CGPath.h) ----------
   Host-measured by tools/tests/F86.  Curves are flattened by recursive
   midpoint subdivision; a cubic is flat when both control points lie
   within the threshold of their chord parameter positions (t = 1/3, 2/3),
   a quadratic when its control point lies within the threshold of the
   chord midpoint.  Dashing and stroking walk the flattened polyline. */

typedef struct {
    void *ctx;
    void (*move)(void *ctx, CGPoint p);
    void (*line)(void *ctx, CGPoint p);
    void (*closeSub)(void *ctx);
} F86SegSink;

typedef struct {
    F86SegSink *sink;
    const CGAffineTransform *xform;
    CGFloat flatness;
    CGPoint cur;
    CGPoint start;
    int depth;
} F86WalkCtx;

static CGPoint F86Xform(F86WalkCtx *w, CGPoint p) {
    return w->xform ? CGPointApplyAffineTransform(p, *w->xform) : p;
}

static void F86FlattenCubic(F86WalkCtx *w, CGPoint p0, CGPoint p1, CGPoint p2, CGPoint p3) {
    if (w->depth > 24) { w->sink->line(w->sink->ctx, p3); return; }
    CGPoint q1 = CGPointMake(p0.x + (p3.x - p0.x) / 3, p0.y + (p3.y - p0.y) / 3);
    CGPoint q2 = CGPointMake(p0.x + 2 * (p3.x - p0.x) / 3, p0.y + 2 * (p3.y - p0.y) / 3);
    CGFloat d1 = hypot(p1.x - q1.x, p1.y - q1.y);
    CGFloat d2 = hypot(p2.x - q2.x, p2.y - q2.y);
    if (fmax(d1, d2) <= w->flatness) { w->sink->line(w->sink->ctx, p3); return; }
    CGPoint m01 = {(p0.x + p1.x) / 2, (p0.y + p1.y) / 2};
    CGPoint m12 = {(p1.x + p2.x) / 2, (p1.y + p2.y) / 2};
    CGPoint m23 = {(p2.x + p3.x) / 2, (p2.y + p3.y) / 2};
    CGPoint m012 = {(m01.x + m12.x) / 2, (m01.y + m12.y) / 2};
    CGPoint m123 = {(m12.x + m23.x) / 2, (m12.y + m23.y) / 2};
    CGPoint mid = {(m012.x + m123.x) / 2, (m012.y + m123.y) / 2};
    w->depth++;
    F86FlattenCubic(w, p0, m01, m012, mid);
    F86FlattenCubic(w, mid, m123, m23, p3);
    w->depth--;
}

static void F86FlattenQuad(F86WalkCtx *w, CGPoint p0, CGPoint p1, CGPoint p2) {
    if (w->depth > 24) { w->sink->line(w->sink->ctx, p2); return; }
    CGPoint mid = {(p0.x + p2.x) / 2, (p0.y + p2.y) / 2};
    if (hypot(p1.x - mid.x, p1.y - mid.y) <= w->flatness) { w->sink->line(w->sink->ctx, p2); return; }
    CGPoint m01 = {(p0.x + p1.x) / 2, (p0.y + p1.y) / 2};
    CGPoint m12 = {(p1.x + p2.x) / 2, (p1.y + p2.y) / 2};
    CGPoint mm = {(m01.x + m12.x) / 2, (m01.y + m12.y) / 2};
    w->depth++;
    F86FlattenQuad(w, p0, m01, mm);
    F86FlattenQuad(w, mm, m12, p2);
    w->depth--;
}

static void F86WalkApply(void *info, const CGPathElement *el) {
    F86WalkCtx *w = (F86WalkCtx *)info;
    switch (el->type) {
        case kCGPathElementMoveToPoint:
            w->cur = w->start = F86Xform(w, el->points[0]);
            w->sink->move(w->sink->ctx, w->cur);
            break;
        case kCGPathElementAddLineToPoint:
            w->cur = F86Xform(w, el->points[0]);
            w->sink->line(w->sink->ctx, w->cur);
            break;
        case kCGPathElementAddQuadCurveToPoint:
            F86FlattenQuad(w, w->cur, F86Xform(w, el->points[0]), F86Xform(w, el->points[1]));
            w->cur = F86Xform(w, el->points[1]);
            break;
        case kCGPathElementAddCurveToPoint:
            F86FlattenCubic(w, w->cur, F86Xform(w, el->points[0]),
                            F86Xform(w, el->points[1]), F86Xform(w, el->points[2]));
            w->cur = F86Xform(w, el->points[2]);
            break;
        case kCGPathElementCloseSubpath:
            w->sink->closeSub(w->sink->ctx);
            w->cur = w->start;
            break;
    }
}

static void F86EmitMove(void *ctx, CGPoint p) { CGPathMoveToPoint((CGMutablePathRef)ctx, NULL, p.x, p.y); }
static void F86EmitLine(void *ctx, CGPoint p) { CGPathAddLineToPoint((CGMutablePathRef)ctx, NULL, p.x, p.y); }
static void F86EmitClose(void *ctx) { CGPathCloseSubpath((CGMutablePathRef)ctx); }

CGPathRef CGPathCreateCopyByFlattening(CGPathRef path, CGFloat flatteningThreshold) {
    if (path == NULL) return NULL;
    CGMutablePathRef out = CGPathCreateMutable();
    F86SegSink sink = {out, F86EmitMove, F86EmitLine, F86EmitClose};
    F86WalkCtx w = {&sink, NULL, flatteningThreshold, CGPointZero, CGPointZero, 0};
    CGPathApply(path, &w, F86WalkApply);
    return (CGPathRef)out;
}

/* Dashing: pattern restarts at each subpath; phase advances into the
   pattern (odd-length patterns are doubled, as in CGContextSetLineDash). */
typedef struct {
    CGMutablePathRef out;
    CGFloat *lengths;
    size_t count;
    size_t index;
    CGFloat remaining;
    bool on;
    size_t initIndex;
    CGFloat initRemaining;
    bool initOn;
    bool inDash;
    CGPoint cur;
    CGPoint start;
    bool anyDash;
} F86DashCtx;

static void F86DashAdvance(F86DashCtx *d) {
    do {
        d->index = (d->index + 1) % d->count;
    } while (d->lengths[d->index] == 0 && d->index != 0);
    d->on = (d->index % 2) == 0;
    d->remaining = d->lengths[d->index];
}

static void F86DashWalk(F86DashCtx *d, CGPoint to) {
    CGPoint from = d->cur;
    CGFloat total = hypot(to.x - from.x, to.y - from.y);
    CGFloat done = 0;
    while (done < total) {
        if (d->remaining == 0) { F86DashAdvance(d); continue; }
        CGFloat take = fmin(d->remaining, total - done);
        CGFloat f0 = total > 0 ? done / total : 0;
        CGFloat f1 = total > 0 ? (done + take) / total : 0;
        CGPoint a = {from.x + (to.x - from.x) * f0, from.y + (to.y - from.y) * f0};
        CGPoint b = {from.x + (to.x - from.x) * f1, from.y + (to.y - from.y) * f1};
        if (d->on) {
            if (!d->inDash) {
                CGPathMoveToPoint(d->out, NULL, a.x, a.y);
                d->inDash = true;
                d->anyDash = true;
            }
            CGPathAddLineToPoint(d->out, NULL, b.x, b.y);
        } else
            d->inDash = false;
        done += take;
        d->remaining -= take;
        if (d->remaining == 0) F86DashAdvance(d);
    }
    d->cur = to;
}

static void F86DashMove(void *ctx, CGPoint p) {
    F86DashCtx *d = (F86DashCtx *)ctx;
    d->cur = d->start = p;
    d->index = d->initIndex;
    d->on = d->initOn;
    d->remaining = d->initRemaining;
    d->inDash = false;
    d->anyDash = false;
}
static void F86DashLine(void *ctx, CGPoint p) { F86DashWalk((F86DashCtx *)ctx, p); }
static void F86DashClose(void *ctx) {
    F86DashCtx *d = (F86DashCtx *)ctx;
    F86DashWalk(d, d->start);
    if (d->anyDash) CGPathCloseSubpath(d->out);
    d->inDash = false;
}

CGPathRef CGPathCreateCopyByDashingPath(CGPathRef path, const CGAffineTransform *transform,
                                        CGFloat phase, const CGFloat *lengths, size_t count) {
    if (path == NULL) return NULL;
    if (lengths == NULL || count == 0) {
        /* No dash pattern: a transformed copy of the path. */
        CGAffineTransform t = transform ? *transform : CGAffineTransformIdentity;
        return CGPathCreateCopyByTransformingPath(path, &t);
    }
    size_t n = (count % 2) ? count * 2 : count;
    CGFloat *lens = (CGFloat *)malloc(n * sizeof(CGFloat));
    for (size_t i = 0; i < n; i++) lens[i] = lengths[i % count];
    CGFloat total = 0;
    for (size_t i = 0; i < n; i++) total += lens[i];
    if (total == 0) {
        free(lens);
        CGAffineTransform t = transform ? *transform : CGAffineTransformIdentity;
        return CGPathCreateCopyByTransformingPath(path, &t);
    }
    size_t startIndex = 0;
    CGFloat remaining = lens[0];
    bool on = true;
    if (total > 0 && phase != 0) {
        CGFloat p = fmod(phase, total);
        if (p < 0) p += total;
        size_t i = 0;
        while (p >= lens[i]) { p -= lens[i]; i = (i + 1) % n; }
        startIndex = i;
        remaining = lens[i] - p;
        on = (i % 2) == 0;
    }
    F86DashCtx d;
    memset(&d, 0, sizeof d);
    d.out = CGPathCreateMutable();
    d.lengths = lens;
    d.count = n;
    d.index = startIndex;
    d.remaining = remaining;
    d.on = on;
    d.initIndex = startIndex;
    d.initRemaining = remaining;
    d.initOn = on;
    F86SegSink sink = {&d, F86DashMove, F86DashLine, F86DashClose};
    F86WalkCtx w = {&sink, transform, 0.25, CGPointZero, CGPointZero, 0};
    CGPathApply(path, &w, F86WalkApply);
    free(lens);
    return (CGPathRef)d.out;
}

/* Stroking: offset both sides of the flattened polyline with cap/join
   handling and emit the outline as a new path. */
typedef struct {
    CGPoint *pts;
    size_t count, cap;
    bool closed;
} F86Subpath;

typedef struct {
    F86Subpath *subs;
    size_t count, cap;
    CGPoint curStart;
    bool open;
} F86CollectCtx;

static void F86CollectPush(F86CollectCtx *c, CGPoint p) {
    F86Subpath *s = &c->subs[c->count - 1];
    if (s->count == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 8;
        s->pts = (CGPoint *)realloc(s->pts, s->cap * sizeof(CGPoint));
    }
    s->pts[s->count++] = p;
}

static void F86CollectMove(void *ctx, CGPoint p) {
    F86CollectCtx *c = (F86CollectCtx *)ctx;
    if (c->count == c->cap) {
        c->cap = c->cap ? c->cap * 2 : 4;
        c->subs = (F86Subpath *)realloc(c->subs, c->cap * sizeof(F86Subpath));
    }
    memset(&c->subs[c->count], 0, sizeof(F86Subpath));
    c->count++;
    c->open = true;
    c->curStart = p;
    F86CollectPush(c, p);
}
static void F86CollectLine(void *ctx, CGPoint p) {
    F86CollectCtx *c = (F86CollectCtx *)ctx;
    if (!c->open) F86CollectMove(ctx, c->curStart);
    F86CollectPush(c, p);
}
static void F86CollectClose(void *ctx) {
    F86CollectCtx *c = (F86CollectCtx *)ctx;
    if (c->count) c->subs[c->count - 1].closed = true;
    c->open = false;
}

typedef struct {
    CGPoint *pts;
    size_t count, cap;
} F86Poly;

static void F86PolyPush(F86Poly *p, CGPoint pt) {
    if (p->count == p->cap) {
        p->cap = p->cap ? p->cap * 2 : 16;
        p->pts = (CGPoint *)realloc(p->pts, p->cap * sizeof(CGPoint));
    }
    p->pts[p->count++] = pt;
}

static CGPoint F86Normal(CGPoint a, CGPoint b, CGFloat half, int side) {
    CGFloat dx = b.x - a.x, dy = b.y - a.y;
    CGFloat len = hypot(dx, dy);
    if (len == 0) return CGPointZero;
    /* left normal (-dy, dx) for side > 0 */
    return CGPointMake(-dy / len * half * side, dx / len * half * side);
}

/* Offset polyline for one side, built vertex by vertex: endpoints (open
   paths) take their segment normal; interior and closed-loop vertices take
   the join between the incoming and outgoing offset points. */
static void F86StrokeSide(F86Poly *out, F86Subpath *s, CGFloat half, int side,
                          CGLineJoin join, CGFloat miterLimit, bool closedLoop) {
    size_t n = s->count;
    if (n < 2) return;
    size_t v0 = 0, v1 = closedLoop ? n : n - 1;
    for (size_t vi = v0; vi <= v1; vi++) {
        size_t idx = closedLoop ? vi % n : vi;
        CGPoint b = s->pts[idx];
        bool isStart = !closedLoop && vi == 0;
        bool isEnd = !closedLoop && vi == v1;
        if (isStart || isEnd) {
            CGPoint other = isStart ? s->pts[idx + 1] : s->pts[idx - 1];
            CGPoint nn = isStart ? F86Normal(b, other, half, side) : F86Normal(other, b, half, side);
            F86PolyPush(out, CGPointMake(b.x + nn.x, b.y + nn.y));
            continue;
        }
        CGPoint a = s->pts[(idx + n - 1) % n];
        CGPoint c = s->pts[(idx + 1) % n];
        CGPoint n1 = F86Normal(a, b, half, side);
        CGPoint n2 = F86Normal(b, c, half, side);
        CGPoint ob = {b.x + n1.x, b.y + n1.y};
        CGPoint ob2 = {b.x + n2.x, b.y + n2.y};
        CGFloat d1x = b.x - a.x, d1y = b.y - a.y;
        CGFloat d2x = c.x - b.x, d2y = c.y - b.y;
        CGFloat l1 = hypot(d1x, d1y), l2 = hypot(d2x, d2y);
        bool straight = l1 == 0 || l2 == 0 ||
            (fabs((d1x * d2y - d1y * d2x) / (l1 * l2)) < 1e-9 && (d1x * d2x + d1y * d2y) > 0);
        if (straight) {
            F86PolyPush(out, ob);
        } else if (join == kCGLineJoinBevel) {
            F86PolyPush(out, ob);
            F86PolyPush(out, ob2);
        } else if (join == kCGLineJoinRound) {
            F86PolyPush(out, ob);
            CGFloat a0 = atan2(ob.y - b.y, ob.x - b.x);
            CGFloat a1 = atan2(ob2.y - b.y, ob2.x - b.x);
            while (a1 - a0 > M_PI) a1 -= 2 * M_PI;
            while (a1 - a0 < -M_PI) a1 += 2 * M_PI;
            int steps = (int)ceil(fabs(a1 - a0) / (M_PI / 8));
            if (steps < 1) steps = 1;
            for (int k = 1; k < steps; k++) {
                CGFloat ang = a0 + (a1 - a0) * k / steps;
                F86PolyPush(out, CGPointMake(b.x + cos(ang) * half * side,
                                             b.y + sin(ang) * half * side));
            }
            F86PolyPush(out, ob2);
        } else {
            CGFloat A1x = ob.x, A1y = ob.y, A2x = A1x + d1x / l1, A2y = A1y + d1y / l1;
            CGFloat B1x = ob2.x, B1y = ob2.y, B2x = B1x + d2x / l2, B2y = B1y + d2y / l2;
            CGFloat den = (A1x - A2x) * (B1y - B2y) - (A1y - A2y) * (B1x - B2x);
            bool ok = false;
            CGPoint miter = ob;
            if (fabs(den) > 1e-12) {
                CGFloat t = ((A1x - B1x) * (B1y - B2y) - (A1y - B1y) * (B1x - B2x)) / den;
                miter = CGPointMake(A1x + t * (A2x - A1x), A1y + t * (A2y - A1y));
                CGFloat mlen = hypot(miter.x - b.x, miter.y - b.y);
                ok = (half == 0) || (mlen <= miterLimit * 2 * half);
            }
            if (ok) {
                F86PolyPush(out, miter);
            } else {
                F86PolyPush(out, ob);
                F86PolyPush(out, ob2);
            }
        }
    }
}

/* Append cap points between the current outline point (end + fromVec) and
   the opposite offset point, bulging toward forwardDir (unit vector). */
static void F86StrokeCap(F86Poly *out, CGPoint end, CGPoint fromVec, CGPoint forwardDir,
                         CGFloat half, CGLineCap cap) {
    if (cap == kCGLineCapSquare) {
        F86PolyPush(out, CGPointMake(end.x + fromVec.x + forwardDir.x * half,
                                     end.y + fromVec.y + forwardDir.y * half));
    } else if (cap == kCGLineCapRound) {
        CGFloat cross = fromVec.x * forwardDir.y - fromVec.y * forwardDir.x;
        CGFloat sign = cross >= 0 ? 1.0 : -1.0;
        int steps = 8;
        for (int k = 1; k < steps; k++) {
            CGFloat th = sign * M_PI * k / steps;
            CGFloat cs = cos(th), sn = sin(th);
            F86PolyPush(out, CGPointMake(end.x + fromVec.x * cs - fromVec.y * sn,
                                         end.y + fromVec.x * sn + fromVec.y * cs));
        }
    }
}

CGPathRef CGPathCreateCopyByStrokingPath(CGPathRef path, const CGAffineTransform *transform,
                                         CGFloat lineWidth, CGLineCap lineCap,
                                         CGLineJoin lineJoin, CGFloat miterLimit) {
    if (path == NULL) return NULL;
    F86CollectCtx coll;
    memset(&coll, 0, sizeof coll);
    F86SegSink sink = {&coll, F86CollectMove, F86CollectLine, F86CollectClose};
    F86WalkCtx w = {&sink, transform, 0.25, CGPointZero, CGPointZero, 0};
    CGPathApply(path, &w, F86WalkApply);

    CGMutablePathRef out = CGPathCreateMutable();
    CGFloat half = lineWidth / 2;
    for (size_t si = 0; si < coll.count; si++) {
        F86Subpath *s = &coll.subs[si];
        /* drop a duplicated final point equal to the first on closed paths */
        if (s->closed && s->count > 1 &&
            s->pts[s->count - 1].x == s->pts[0].x && s->pts[s->count - 1].y == s->pts[0].y)
            s->count--;
        if (s->count < 2) continue;
        F86Poly left = {0}, right = {0};
        if (s->closed) {
            F86StrokeSide(&left, s, half, 1, lineJoin, miterLimit, true);
            F86StrokeSide(&right, s, half, -1, lineJoin, miterLimit, true);
            for (int sideIdx = 0; sideIdx < 2; sideIdx++) {
                F86Poly *p = sideIdx == 0 ? &left : &right;
                if (p->count < 2) continue;
                CGPathMoveToPoint(out, NULL, p->pts[0].x, p->pts[0].y);
                for (size_t i = 1; i < p->count; i++)
                    CGPathAddLineToPoint(out, NULL, p->pts[i].x, p->pts[i].y);
                CGPathCloseSubpath(out);
            }
        } else {
            F86StrokeSide(&left, s, half, 1, lineJoin, miterLimit, false);
            F86StrokeSide(&right, s, half, -1, lineJoin, miterLimit, false);
            /* outline: left forward, end cap, right backward, start cap */
            F86Poly outline = {0};
            for (size_t i = 0; i < left.count; i++) F86PolyPush(&outline, left.pts[i]);
            CGPoint lastDir = s->pts[s->count - 1];
            CGPoint prev = s->pts[s->count - 2];
            CGFloat ll = hypot(lastDir.x - prev.x, lastDir.y - prev.y);
            CGPoint dirEnd = ll > 0 ? CGPointMake((lastDir.x - prev.x) / ll, (lastDir.y - prev.y) / ll) : CGPointMake(1, 0);
            CGPoint leftN = {-dirEnd.y * half, dirEnd.x * half};
            F86StrokeCap(&outline, lastDir, leftN, dirEnd, half, lineCap);
            for (size_t i = right.count; i-- > 0;) F86PolyPush(&outline, right.pts[i]);
            CGPoint first = s->pts[0], second = s->pts[1];
            CGFloat fl = hypot(second.x - first.x, second.y - first.y);
            CGPoint dirStart = fl > 0 ? CGPointMake((second.x - first.x) / fl, (second.y - first.y) / fl) : CGPointMake(1, 0);
            /* start cap from the right offset, bulging opposite travel */
            CGPoint rightN = {dirStart.y * half, -dirStart.x * half};
            CGPoint backDir = {-dirStart.x, -dirStart.y};
            F86StrokeCap(&outline, first, rightN, backDir, half, lineCap);
            if (outline.count >= 2) {
                CGPathMoveToPoint(out, NULL, outline.pts[0].x, outline.pts[0].y);
                for (size_t i = 1; i < outline.count; i++)
                    CGPathAddLineToPoint(out, NULL, outline.pts[i].x, outline.pts[i].y);
                CGPathCloseSubpath(out);
            }
            free(outline.pts);
        }
        free(left.pts);
        free(right.pts);
    }
    for (size_t si = 0; si < coll.count; si++) free(coll.subs[si].pts);
    free(coll.subs);
    return (CGPathRef)out;
}

/* Intersects: any flattened edges cross or touch, or one path's first
   vertex lies inside the other (ray-cast fill test). */
typedef struct {
    CGPoint a, b;
} F86Seg;

typedef struct {
    F86Seg *segs;
    size_t count, cap;
    CGPoint cur, start;
    bool open;
    CGPoint first;
    bool haveFirst;
} F86SegCtx;

static void F86SegPush(F86SegCtx *c, CGPoint a, CGPoint b) {
    if (c->count == c->cap) {
        c->cap = c->cap ? c->cap * 2 : 32;
        c->segs = (F86Seg *)realloc(c->segs, c->cap * sizeof(F86Seg));
    }
    c->segs[c->count++] = (F86Seg){a, b};
}
static void F86SegMove(void *ctx, CGPoint p) {
    F86SegCtx *c = (F86SegCtx *)ctx;
    c->cur = c->start = p;
    c->open = true;
    if (!c->haveFirst) { c->first = p; c->haveFirst = true; }
}
static void F86SegLine(void *ctx, CGPoint p) {
    F86SegCtx *c = (F86SegCtx *)ctx;
    if (!c->open) F86SegMove(ctx, c->cur);
    F86SegPush(c, c->cur, p);
    c->cur = p;
}
static void F86SegClose(void *ctx) {
    F86SegCtx *c = (F86SegCtx *)ctx;
    F86SegPush(c, c->cur, c->start);
    c->cur = c->start;
    c->open = false;
}

static int F86Orient(CGPoint a, CGPoint b, CGPoint p) {
    CGFloat v = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
    if (v > 1e-12) return 1;
    if (v < -1e-12) return -1;
    return 0;
}
static bool F86OnSeg(CGPoint a, CGPoint p, CGPoint b) {
    return p.x >= fmin(a.x, b.x) - 1e-12 && p.x <= fmax(a.x, b.x) + 1e-12 &&
           p.y >= fmin(a.y, b.y) - 1e-12 && p.y <= fmax(a.y, b.y) + 1e-12;
}
static bool F86SegsTouch(F86Seg s, F86Seg t) {
    int o1 = F86Orient(s.a, s.b, t.a), o2 = F86Orient(s.a, s.b, t.b);
    int o3 = F86Orient(t.a, t.b, s.a), o4 = F86Orient(t.a, t.b, s.b);
    if (o1 != o2 && o3 != o4) return true;
    if (o1 == 0 && F86OnSeg(s.a, t.a, s.b)) return true;
    if (o2 == 0 && F86OnSeg(s.a, t.b, s.b)) return true;
    if (o3 == 0 && F86OnSeg(t.a, s.a, t.b)) return true;
    if (o4 == 0 && F86OnSeg(t.a, s.b, t.b)) return true;
    return false;
}

static bool F86PointInSegs(F86SegCtx *c, CGPoint p) {
    bool inside = false;
    for (size_t i = 0; i < c->count; i++) {
        CGPoint a = c->segs[i].a, b = c->segs[i].b;
        if ((a.y > p.y) != (b.y > p.y)) {
            CGFloat x = a.x + (p.y - a.y) / (b.y - a.y) * (b.x - a.x);
            if (p.x < x) inside = !inside;
        }
    }
    return inside;
}

static bool F86CollectSegs(CGPathRef path, F86SegCtx *c) {
    memset(c, 0, sizeof *c);
    F86SegSink sink = {c, F86SegMove, F86SegLine, F86SegClose};
    F86WalkCtx w = {&sink, NULL, 0.25, CGPointZero, CGPointZero, 0};
    CGPathApply(path, &w, F86WalkApply);
    return c->haveFirst;
}

bool CGPathIntersectsPath(CGPathRef path1, CGPathRef path2, bool evenOddFillRule) {
    (void)evenOddFillRule;
    if (path1 == NULL || path2 == NULL) return false;
    F86SegCtx a, b;
    bool ha = F86CollectSegs(path1, &a);
    bool hb = F86CollectSegs(path2, &b);
    bool hit = false;
    for (size_t i = 0; i < a.count && !hit; i++)
        for (size_t j = 0; j < b.count && !hit; j++)
            if (F86SegsTouch(a.segs[i], b.segs[j])) hit = true;
    if (!hit && ha && hb) {
        if (F86PointInSegs(&b, a.first) || F86PointInSegs(&a, b.first)) hit = true;
    }
    free(a.segs);
    free(b.segs);
    return hit;
}
