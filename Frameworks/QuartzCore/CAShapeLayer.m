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
}

static CGPathRef F21TrimPath(CGPathRef path, CGFloat start, CGFloat end) {
   F21Flatten f = {0};
   CGPathApply(path, &f, F21FlattenApply);
   if (f.count == 0) {
      free(f.segments);
      return NULL;
   }

   size_t n = f.count / 2;
   double total = 0;
   for (size_t i = 0; i < n; i++) {
      CGPoint a = f.segments[i*2], b = f.segments[i*2+1];
      total += hypot(b.x - a.x, b.y - a.y);
   }
   if (total <= 0) {
      free(f.segments);
      return NULL;
   }

   double from = start * total, to = end * total;
   CGMutablePathRef result = CGPathCreateMutable();
   double pos = 0;
   BOOL began = NO;

   for (size_t i = 0; i < n; i++) {
      CGPoint a = f.segments[i*2], b = f.segments[i*2+1];
      double len = hypot(b.x - a.x, b.y - a.y);
      double s0 = pos, s1 = pos + len;
      pos = s1;
      if (s1 <= from || s0 >= to)
       continue;
      double t0 = (from > s0 ? from - s0 : 0) / len;
      double t1 = (to < s1 ? to - s0 : len) / len;
      CGPoint p0 = { a.x + (b.x - a.x) * t0, a.y + (b.y - a.y) * t0 };
      CGPoint p1 = { a.x + (b.x - a.x) * t1, a.y + (b.y - a.y) * t1 };
      if (!began) {
         CGPathMoveToPoint(result, NULL, p0.x, p0.y);
         began = YES;
      } else
         CGPathAddLineToPoint(result, NULL, p0.x, p0.y);
      CGPathAddLineToPoint(result, NULL, p1.x, p1.y);
   }

   free(f.segments);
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
