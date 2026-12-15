#import <QuartzCore/CAShapeLayer.h>
#import <Foundation/Foundation.h>
#import <Foundation/Foundation.h>
#include <stdlib.h>
#include <math.h>

CAShapeLayerFillRule const kCAFillRuleNonZero=@"non-zero";
CAShapeLayerFillRule const kCAFillRuleEvenOdd=@"even-odd";

CAShapeLayerLineJoin const kCALineJoinMiter=@"miter";
CAShapeLayerLineJoin const kCALineJoinRound=@"round";
CAShapeLayerLineJoin const kCALineJoinBevel=@"bevel";

CAShapeLayerLineCap const kCALineCapButt=@"butt";
CAShapeLayerLineCap const kCALineCapRound=@"round";
CAShapeLayerLineCap const kCALineCapSquare=@"square";

@interface CALayer (F21Private)
- (void)_renderContentInContext:(CGContextRef)context;
@end

typedef struct {
   CGPoint *segments;
   size_t count;
   size_t capacity;
   CGPoint current;
   CGPoint start;
   size_t *elemStart;
   size_t *elemSegs;
   size_t elemCount;
   size_t elemCapacity;
} F21Flatten;

static void F21FlattenAdd(F21Flatten *f, CGPoint a, CGPoint b) {
   if (a.x == b.x && a.y == b.y)
    return;
   if (f->count + 2 > f->capacity) {
      f->capacity = f->capacity ? f->capacity * 2 : 256;
      f->segments = realloc(f->segments, f->capacity * sizeof(CGPoint));
   }
   f->segments[f->count++] = a;
   f->segments[f->count++] = b;
}

/* The host trims by locating the offset in the accumulated element lengths
 * but interpolating inside an element by parameter, not by length: a cubic
 * at strokeStart 0.2 starts at t = 0.2 (host-measured), while a two-line
 * path at 0.5 starts at the half of the total length.  Record element
 * boundaries so F21TrimPath can reproduce that. */
static void F21FlattenElementEnd(F21Flatten *f, size_t startSeg) {
   size_t segs = f->count / 2 - startSeg;
   if (segs == 0)
    return;
   if (f->elemCount + 1 > f->elemCapacity) {
      f->elemCapacity = f->elemCapacity ? f->elemCapacity * 2 : 16;
      f->elemStart = realloc(f->elemStart, f->elemCapacity * sizeof(size_t));
      f->elemSegs = realloc(f->elemSegs, f->elemCapacity * sizeof(size_t));
   }
   f->elemStart[f->elemCount] = startSeg;
   f->elemSegs[f->elemCount] = segs;
   f->elemCount++;
}

static void F21FlattenCubic(F21Flatten *f, CGPoint p0, CGPoint p1, CGPoint p2, CGPoint p3) {
   const int steps = 24;
   CGPoint prev = p0;

   for (int i = 1; i <= steps; i++) {
      CGFloat t = (CGFloat)i / steps, u = 1 - t;
      CGPoint p = {
         u*u*u*p0.x + 3*u*u*t*p1.x + 3*u*t*t*p2.x + t*t*t*p3.x,
         u*u*u*p0.y + 3*u*u*t*p1.y + 3*u*t*t*p2.y + t*t*t*p3.y
      };
      F21FlattenAdd(f, prev, p);
      prev = p;
   }
}

static void F21FlattenApply(void *info, const CGPathElement *element) {
   F21Flatten *f = info;
   size_t startSeg = f->count / 2;

   switch (element->type) {
    case kCGPathElementMoveToPoint:
     f->current = element->points[0];
     f->start = f->current;
     break;
    case kCGPathElementAddLineToPoint:
     F21FlattenAdd(f, f->current, element->points[0]);
     f->current = element->points[0];
     break;
    case kCGPathElementAddQuadCurveToPoint: {
     CGPoint c = element->points[0], e = element->points[1];
     CGPoint c1 = { f->current.x + 2.0/3.0*(c.x - f->current.x), f->current.y + 2.0/3.0*(c.y - f->current.y) };
     CGPoint c2 = { e.x + 2.0/3.0*(c.x - e.x), e.y + 2.0/3.0*(c.y - e.y) };
     F21FlattenCubic(f, f->current, c1, c2, e);
     f->current = e;
     break;
    }
    case kCGPathElementAddCurveToPoint:
     F21FlattenCubic(f, f->current, element->points[0], element->points[1], element->points[2]);
     f->current = element->points[2];
     break;
    case kCGPathElementCloseSubpath:
     F21FlattenAdd(f, f->current, f->start);
     f->current = f->start;
     break;
   }
   F21FlattenElementEnd(f, startSeg);
}

static double F21PosAtOffset(const F21Flatten *f, const double *elemLen, double offset) {
   double cum = 0;

   for (size_t e = 0; e < f->elemCount; e++) {
      double len = elemLen[e];
      if (offset <= cum + len || e + 1 == f->elemCount) {
         double frac = len > 0 ? (offset - cum) / len : 0;

         if (frac < 0) frac = 0;
         if (frac > 1) frac = 1;
         return (double)f->elemStart[e] + frac * (double)f->elemSegs[e];
      }
      cum += len;
   }
   return (double)(f->count / 2);
}

static CGPathRef F21TrimPath(CGPathRef path, CGFloat start, CGFloat end) {
   F21Flatten f = {0};
   CGPathApply(path, &f, F21FlattenApply);
   if (f.count == 0) {
      free(f.segments);
      free(f.elemStart);
      free(f.elemSegs);
      return NULL;
   }

   size_t n = f.count / 2;
   double *elemLen = calloc(f.elemCount, sizeof(double));
   double total = 0;
   for (size_t e = 0; e < f.elemCount; e++) {
      for (size_t s = 0; s < f.elemSegs[e]; s++) {
         CGPoint a = f.segments[(f.elemStart[e] + s) * 2];
         CGPoint b = f.segments[(f.elemStart[e] + s) * 2 + 1];
         elemLen[e] += hypot(b.x - a.x, b.y - a.y);
      }
      total += elemLen[e];
   }
   if (total <= 0) {
      free(elemLen);
      free(f.segments);
      free(f.elemStart);
      free(f.elemSegs);
      return NULL;
   }

   double from = start * total, to = end * total;
   if (from < 0) from = 0;
   if (to > total) to = total;
   CGMutablePathRef result = CGPathCreateMutable();
   if (to > from) {
      double p0 = F21PosAtOffset(&f, elemLen, from);
      double p1 = F21PosAtOffset(&f, elemLen, to);
      BOOL began = NO;

      for (size_t i = (size_t)p0; i < n && (double)i < p1; i++) {
         CGPoint a = f.segments[i * 2], b = f.segments[i * 2 + 1];
         double t0 = p0 > (double)i ? p0 - (double)i : 0.0;
         double t1 = p1 < (double)i + 1 ? p1 - (double)i : 1.0;
         if (t1 <= t0)
          continue;
         CGPoint q0 = { a.x + (b.x - a.x) * t0, a.y + (b.y - a.y) * t0 };
         CGPoint q1 = { a.x + (b.x - a.x) * t1, a.y + (b.y - a.y) * t1 };
         if (!began) {
            CGPathMoveToPoint(result, NULL, q0.x, q0.y);
            began = YES;
         } else
            CGPathAddLineToPoint(result, NULL, q0.x, q0.y);
         CGPathAddLineToPoint(result, NULL, q1.x, q1.y);
      }
   }

   free(elemLen);
   free(f.segments);
   free(f.elemStart);
   free(f.elemSegs);
   return result;
}

@implementation CAShapeLayer

-init {
   self=[super init];
   if (self != nil) {
      CGFloat black[4] = {0, 0, 0, 1};
      CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
      _fillColor = CGColorCreate(cs, black);
      CGColorSpaceRelease(cs);
      _fillRule = [kCAFillRuleNonZero copy];
      _lineJoin = [kCALineJoinMiter copy];
      _lineCap = [kCALineCapButt copy];
      _strokeEnd = 1.0;
      _lineWidth = 1.0;
      _miterLimit = 10.0;
   }
   return self;
}

-(void)dealloc {
   if (_path != NULL) CGPathRelease(_path);
   if (_fillColor != NULL) CGColorRelease(_fillColor);
   if (_strokeColor != NULL) CGColorRelease(_strokeColor);
   [_fillRule release];
   [_lineJoin release];
   [_lineCap release];
   [_lineDashPattern release];
   [super dealloc];
}

-(CGPathRef)path {
   return _path;
}

-(void)setPath:(CGPathRef)path {
   if (path != NULL) CGPathRetain(path);
   if (_path != NULL) CGPathRelease(_path);
   _path = path;
}

-(CGColorRef)fillColor {
   return _fillColor;
}

-(void)setFillColor:(CGColorRef)color {
   if (color != NULL) CGColorRetain(color);
   if (_fillColor != NULL) CGColorRelease(_fillColor);
   _fillColor = color;
}

-(CGColorRef)strokeColor {
   return _strokeColor;
}

-(void)setStrokeColor:(CGColorRef)color {
   if (color != NULL) CGColorRetain(color);
   if (_strokeColor != NULL) CGColorRelease(_strokeColor);
   _strokeColor = color;
}

-(CAShapeLayerFillRule)fillRule {
   return _fillRule;
}

-(void)setFillRule:(CAShapeLayerFillRule)value {
   value=[value copy];
   [_fillRule release];
   _fillRule=value;
}

-(CAShapeLayerLineJoin)lineJoin {
   return _lineJoin;
}

-(void)setLineJoin:(CAShapeLayerLineJoin)value {
   value=[value copy];
   [_lineJoin release];
   _lineJoin=value;
}

-(CAShapeLayerLineCap)lineCap {
   return _lineCap;
}

-(void)setLineCap:(CAShapeLayerLineCap)value {
   value=[value copy];
   [_lineCap release];
   _lineCap=value;
}

-(CGFloat)strokeStart {
   return _strokeStart;
}

-(void)setStrokeStart:(CGFloat)value {
   _strokeStart=value;
}

-(CGFloat)strokeEnd {
   return _strokeEnd;
}

-(void)setStrokeEnd:(CGFloat)value {
   _strokeEnd=value;
}

-(CGFloat)lineWidth {
   return _lineWidth;
}

-(void)setLineWidth:(CGFloat)value {
   _lineWidth=value;
}

-(CGFloat)miterLimit {
   return _miterLimit;
}

-(void)setMiterLimit:(CGFloat)value {
   _miterLimit=value;
}

-(CGFloat)lineDashPhase {
   return _lineDashPhase;
}

-(void)setLineDashPhase:(CGFloat)value {
   _lineDashPhase=value;
}

-(NSArray *)lineDashPattern {
   return _lineDashPattern;
}

-(void)setLineDashPattern:(NSArray *)value {
   value=[value copy];
   [_lineDashPattern release];
   _lineDashPattern=value;
}

-(void)_drawShapeInContext:(CGContextRef)context {
   if (_path == NULL)
    return;

   CGContextSaveGState(context);
   if (_fillColor != NULL) {
      CGContextAddPath(context, _path);
      CGContextSetFillColorWithColor(context, _fillColor);
      if ([_fillRule isEqualToString:kCAFillRuleEvenOdd])
       CGContextEOFillPath(context);
      else
       CGContextFillPath(context);
   }

   if (_strokeColor != NULL) {
      CGPathRef strokePath = _path;
      if (_strokeStart != 0.0 || _strokeEnd != 1.0)
       strokePath = F21TrimPath(_path, _strokeStart, _strokeEnd);

      if (strokePath != NULL) {
         CGContextAddPath(context, strokePath);
         CGContextSetStrokeColorWithColor(context, _strokeColor);
         CGContextSetLineWidth(context, _lineWidth);
         CGContextSetMiterLimit(context, _miterLimit);
         CGContextSetLineJoin(context,
            [_lineJoin isEqualToString:kCALineJoinRound] ? kCGLineJoinRound :
            [_lineJoin isEqualToString:kCALineJoinBevel] ? kCGLineJoinBevel : kCGLineJoinMiter);
         CGContextSetLineCap(context,
            [_lineCap isEqualToString:kCALineCapRound] ? kCGLineCapRound :
            [_lineCap isEqualToString:kCALineCapSquare] ? kCGLineCapSquare : kCGLineCapButt);
         if (_lineDashPattern != nil) {
            NSUInteger count=[_lineDashPattern count];
            CGFloat *dashes=malloc(count*sizeof(CGFloat));
            for (NSUInteger i=0;i<count;i++)
             dashes[i]=[[_lineDashPattern objectAtIndex:i] doubleValue];
            CGContextSetLineDash(context, _lineDashPhase, dashes, count);
            free(dashes);
         }
         CGContextStrokePath(context);
      }
      if (strokePath != _path && strokePath != NULL)
       CGPathRelease(strokePath);
   }
   CGContextRestoreGState(context);
}

-(void)drawInContext:(CGContextRef)context {
   [self _drawShapeInContext:context];
}

-(void)_renderContentInContext:(CGContextRef)context {
   [self _drawShapeInContext:context];
}

@end
