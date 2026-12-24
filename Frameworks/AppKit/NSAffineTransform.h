#import <Foundation/NSAffineTransform.h>
#import <CoreGraphics/CoreGraphics.h>

@class NSBezierPath;

@interface NSAffineTransform (AppKit)

+ (NSAffineTransform *)transformWithCGAffineTransform:(CGAffineTransform)aTransform;
@property (readonly) CGAffineTransform CGAffineTransform;
- (void)setCGAffineTransform:(CGAffineTransform)aTransform;

@property (readonly, getter=isIdentity) BOOL identity;
@property (readonly, getter=isRectilinear) BOOL rectilinear;
@property (readonly, getter=isSingular) BOOL singular;

- (void)reset;
- (void)concat;
- (void)set;

- (NSPoint)inverseTransformPoint:(NSPoint)aPoint;
- (NSSize)inverseTransformSize:(NSSize)aSize;
- (NSRect)inverseTransformRect:(NSRect)aRect;

- (NSRect)transformRect:(NSRect)aRect;
- (NSBezierPath *)transformBezierPath:(NSBezierPath *)bezierPath;

@end
