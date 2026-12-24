#import <AppKit/NSAffineTransform.h>
#import <AppKit/NSBezierPath.h>
#import <ApplicationServices/ApplicationServices.h>
#import <AppKit/NSGraphicsContext.h>

@implementation NSAffineTransform(AppKit)

+ (NSAffineTransform *)transformWithCGAffineTransform:(CGAffineTransform)aTransform {
   NSAffineTransform *xform = [[[NSAffineTransform alloc] init] autorelease];
   [xform setCGAffineTransform:aTransform];
   return xform;
}

- (CGAffineTransform)CGAffineTransform {
   NSAffineTransformStruct s = [self transformStruct];
   return CGAffineTransformMake(s.m11, s.m12, s.m21, s.m22, s.tX, s.tY);
}

- (void)setCGAffineTransform:(CGAffineTransform)aTransform {
   NSAffineTransformStruct s;
   s.m11 = aTransform.a;
   s.m12 = aTransform.b;
   s.m21 = aTransform.c;
   s.m22 = aTransform.d;
   s.tX = aTransform.tx;
   s.tY = aTransform.ty;
   [self setTransformStruct:s];
}

- (BOOL)isIdentity {
   NSAffineTransformStruct s = [self transformStruct];
   return s.m11 == 1.0 && s.m12 == 0.0 && s.m21 == 0.0 && s.m22 == 1.0 && s.tX == 0.0 &&
          s.tY == 0.0;
}

- (BOOL)isRectilinear {
   NSAffineTransformStruct s = [self transformStruct];
   return (s.m12 == 0.0 && s.m21 == 0.0) || (s.m11 == 0.0 && s.m22 == 0.0);
}

- (BOOL)isSingular {
   NSAffineTransformStruct s = [self transformStruct];
   return (s.m11 * s.m22 - s.m21 * s.m12) == 0.0;
}

- (void)reset {
   NSAffineTransformStruct s;
   s.m11 = 1.0;
   s.m12 = 0.0;
   s.m21 = 0.0;
   s.m22 = 1.0;
   s.tX = 0.0;
   s.tY = 0.0;
   [self setTransformStruct:s];
}

- (void)concat {
   CGContextRef ctx = [[NSGraphicsContext currentContext] graphicsPort];
   if (ctx != NULL)
      CGContextConcatCTM(ctx, [self CGAffineTransform]);
}

- (void)set {
   CGContextRef ctx = [[NSGraphicsContext currentContext] graphicsPort];
   if (ctx != NULL)
      CGContextSetCTM(ctx, [self CGAffineTransform]);
}

- (NSAffineTransform *)inverseTransform {
   NSAffineTransform *inv = [[self copy] autorelease];
   [inv invert];
   return inv;
}

- (NSPoint)inverseTransformPoint:(NSPoint)aPoint {
   return [[self inverseTransform] transformPoint:aPoint];
}

- (NSSize)inverseTransformSize:(NSSize)aSize {
   return [[self inverseTransform] transformSize:aSize];
}

- (NSRect)inverseTransformRect:(NSRect)aRect {
   return CGRectApplyAffineTransform(aRect, CGAffineTransformInvert([self CGAffineTransform]));
}

- (NSRect)transformRect:(NSRect)aRect {
   return CGRectApplyAffineTransform(aRect, [self CGAffineTransform]);
}

- (NSBezierPath *)transformBezierPath:(NSBezierPath *)bezierPath {
   if (bezierPath == nil)
      return nil;
   NSBezierPath *result = [[bezierPath copy] autorelease];
   [result transformUsingAffineTransform:self];
   return result;
}

@end
