/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CoreGraphicsExport.h>
#import <CoreFoundation/CFBase.h>
#import <CoreFoundation/CFDictionary.h>
#include <stdbool.h>
#include <float.h>
#include <math.h>

/* Apple: SDK CoreGraphics/CGBase.h -- CGFloat is double when __LP64__, float
   otherwise.  A real 64-bit Mac binary passes CGPoint/CGSize/CGRect as four
   doubles, so the old float typedef garbled every geometry argument. */
#ifndef CF_DEFINES_CG_TYPES
#if defined(__LP64__) && __LP64__
#define CGFLOAT_TYPE double
#define CGFLOAT_IS_DOUBLE 1
#define CGFLOAT_MIN DBL_MIN
#define CGFLOAT_MAX DBL_MAX
#define CGFLOAT_EPSILON DBL_EPSILON
#else
#define CGFLOAT_TYPE float
#define CGFLOAT_IS_DOUBLE 0
#define CGFLOAT_MIN FLT_MIN
#define CGFLOAT_MAX FLT_MAX
#define CGFLOAT_EPSILON FLT_EPSILON
#endif

typedef CGFLOAT_TYPE CGFloat;
#define CGFLOAT_DEFINED 1
#endif /* CF_DEFINES_CG_TYPES */

#if defined(CGFLOAT_IS_DOUBLE) && CGFLOAT_IS_DOUBLE
#define CGFLOAT_SCAN "%lg"
#else
#define CGFLOAT_SCAN "%g"
#endif

typedef struct CGPoint {
    CGFloat x;
    CGFloat y;
} CGPoint;

typedef struct CGSize {
    CGFloat width;
    CGFloat height;
} CGSize;

typedef struct CGRect {
    CGPoint origin;
    CGSize size;
} CGRect;

typedef struct CGVector {
    CGFloat dx;
    CGFloat dy;
} CGVector;

COREGRAPHICS_EXPORT const CGRect CGRectZero;
COREGRAPHICS_EXPORT const CGRect CGRectNull;
COREGRAPHICS_EXPORT const CGRect CGRectInfinite;
COREGRAPHICS_EXPORT const CGPoint CGPointZero;
COREGRAPHICS_EXPORT const CGSize CGSizeZero;
COREGRAPHICS_EXPORT const CGVector CGVectorZero;

/* Apple: SDK CGGeometry.h -- only the Make functions are CG_INLINE; the
   accessors, predicates and geometry operations are exported symbols that
   host binaries import from CoreGraphics (dyld_info -exports). */
COREGRAPHICS_EXPORT CGFloat CGRectGetMinX(CGRect rect);
COREGRAPHICS_EXPORT CGFloat CGRectGetMidX(CGRect rect);
COREGRAPHICS_EXPORT CGFloat CGRectGetMaxX(CGRect rect);
COREGRAPHICS_EXPORT CGFloat CGRectGetMinY(CGRect rect);
COREGRAPHICS_EXPORT CGFloat CGRectGetMidY(CGRect rect);
COREGRAPHICS_EXPORT CGFloat CGRectGetMaxY(CGRect rect);
COREGRAPHICS_EXPORT CGFloat CGRectGetWidth(CGRect rect);
COREGRAPHICS_EXPORT CGFloat CGRectGetHeight(CGRect rect);
COREGRAPHICS_EXPORT bool CGPointEqualToPoint(CGPoint point1, CGPoint point2);
COREGRAPHICS_EXPORT bool CGSizeEqualToSize(CGSize size1, CGSize size2);
COREGRAPHICS_EXPORT bool CGRectEqualToRect(CGRect rect1, CGRect rect2);
COREGRAPHICS_EXPORT CGRect CGRectStandardize(CGRect rect);
COREGRAPHICS_EXPORT bool CGRectIsEmpty(CGRect rect);
COREGRAPHICS_EXPORT bool CGRectIsNull(CGRect rect);
COREGRAPHICS_EXPORT bool CGRectIsInfinite(CGRect rect);
COREGRAPHICS_EXPORT CGRect CGRectInset(CGRect rect, CGFloat dx, CGFloat dy);
COREGRAPHICS_EXPORT CGRect CGRectIntegral(CGRect rect);
COREGRAPHICS_EXPORT CGRect CGRectUnion(CGRect r1, CGRect r2);
COREGRAPHICS_EXPORT CGRect CGRectIntersection(CGRect r1, CGRect r2);
COREGRAPHICS_EXPORT CGRect CGRectOffset(CGRect rect, CGFloat dx, CGFloat dy);
typedef enum {
    CGRectMinXEdge = 0,
    CGRectMinYEdge = 1,
    CGRectMaxXEdge = 2,
    CGRectMaxYEdge = 3,
} CGRectEdge;

COREGRAPHICS_EXPORT void CGRectDivide(CGRect rect, CGRect *slice, CGRect *remainder,
                                     CGFloat amount, CGRectEdge edge);
COREGRAPHICS_EXPORT bool CGRectContainsPoint(CGRect rect, CGPoint point);
COREGRAPHICS_EXPORT bool CGRectContainsRect(CGRect rect1, CGRect rect2);
COREGRAPHICS_EXPORT bool CGRectIntersectsRect(CGRect rect1, CGRect rect2);
COREGRAPHICS_EXPORT CFDictionaryRef CGPointCreateDictionaryRepresentation(CGPoint point);
COREGRAPHICS_EXPORT bool CGPointMakeWithDictionaryRepresentation(CFDictionaryRef dictionary, CGPoint *point);
COREGRAPHICS_EXPORT CFDictionaryRef CGSizeCreateDictionaryRepresentation(CGSize size);
COREGRAPHICS_EXPORT bool CGSizeMakeWithDictionaryRepresentation(CFDictionaryRef dictionary, CGSize *size);
COREGRAPHICS_EXPORT CFDictionaryRef CGRectCreateDictionaryRepresentation(CGRect rect);
COREGRAPHICS_EXPORT bool CGRectMakeWithDictionaryRepresentation(CFDictionaryRef dictionary, CGRect *rect);

static inline CGRect CGRectMake(CGFloat x, CGFloat y, CGFloat width, CGFloat height) {
    CGRect result = {{x, y}, {width, height}};
    return result;
}

static inline CGPoint CGPointMake(CGFloat x, CGFloat y) {
    CGPoint result = {x, y};
    return result;
}

static inline CGSize CGSizeMake(CGFloat x, CGFloat y) {
    CGSize result = {x, y};
    return result;
}

static inline CGVector CGVectorMake(CGFloat dx, CGFloat dy) {
    CGVector result = {dx, dy};
    return result;
}

