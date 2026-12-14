/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGGeometry.h>
#import <CoreFoundation/CFDictionary.h>
#import <CoreFoundation/CFNumber.h>
#import <CoreFoundation/CFString.h>

const CGRect CGRectZero = {{0, 0}, {0, 0}};
const CGRect CGRectNull = {{INFINITY, INFINITY}, {0, 0}};
const CGRect CGRectInfinite = {{-DBL_MAX / 2, -DBL_MAX / 2}, {DBL_MAX, DBL_MAX}};
const CGPoint CGPointZero = {0, 0};
const CGSize CGSizeZero = {0, 0};
const CGVector CGVectorZero = {0, 0};

/* Semantics below are host-measured: tools/tests/F41/F41-cgprobe.c
   (macOS 26, arm64), every check pinned in golden/f41-cgprobe.host.txt. */

CGFloat CGRectGetMinX(CGRect rect) { return rect.origin.x; }
CGFloat CGRectGetMidX(CGRect rect) { return rect.origin.x + rect.size.width / 2; }
CGFloat CGRectGetMaxX(CGRect rect) { return rect.origin.x + rect.size.width; }
CGFloat CGRectGetMinY(CGRect rect) { return rect.origin.y; }
CGFloat CGRectGetMidY(CGRect rect) { return rect.origin.y + rect.size.height / 2; }
CGFloat CGRectGetMaxY(CGRect rect) { return rect.origin.y + rect.size.height; }
CGFloat CGRectGetWidth(CGRect rect) { return rect.size.width; }
CGFloat CGRectGetHeight(CGRect rect) { return rect.size.height; }

bool CGPointEqualToPoint(CGPoint point1, CGPoint point2) {
    return point1.x == point2.x && point1.y == point2.y;
}

bool CGSizeEqualToSize(CGSize size1, CGSize size2) {
    return size1.width == size2.width && size1.height == size2.height;
}

bool CGRectEqualToRect(CGRect rect1, CGRect rect2) {
    return CGPointEqualToPoint(rect1.origin, rect2.origin) &&
           CGSizeEqualToSize(rect1.size, rect2.size);
}

CGRect CGRectStandardize(CGRect rect) {
    if (rect.size.width < 0) {
        rect.origin.x += rect.size.width;
        rect.size.width = -rect.size.width;
    }
    if (rect.size.height < 0) {
        rect.origin.y += rect.size.height;
        rect.size.height = -rect.size.height;
    }
    return rect;
}

bool CGRectIsEmpty(CGRect rect) {
    return rect.size.width == 0 || rect.size.height == 0;
}

bool CGRectIsNull(CGRect rect) {
    return CGRectEqualToRect(rect, CGRectNull);
}

bool CGRectIsInfinite(CGRect rect) {
    return CGRectEqualToRect(rect, CGRectInfinite);
}

CGRect CGRectInset(CGRect rect, CGFloat dx, CGFloat dy) {
    rect = CGRectStandardize(rect);
    rect.origin.x += dx;
    rect.origin.y += dy;
    rect.size.width -= dx * 2;
    rect.size.height -= dy * 2;
    if (rect.size.width < 0 || rect.size.height < 0)
        return CGRectNull;
    return rect;
}

CGRect CGRectIntegral(CGRect rect) {
    if (CGRectIsNull(rect) || CGRectIsInfinite(rect))
        return rect;
    rect = CGRectStandardize(rect);
    CGFloat maxX = ceil(CGRectGetMaxX(rect));
    CGFloat maxY = ceil(CGRectGetMaxY(rect));
    rect.origin.x = floor(rect.origin.x);
    rect.origin.y = floor(rect.origin.y);
    rect.size.width = maxX - rect.origin.x;
    rect.size.height = maxY - rect.origin.y;
    return rect;
}

CGRect CGRectUnion(CGRect a, CGRect b) {
    if (CGRectIsNull(a))
        return b;
    if (CGRectIsNull(b))
        return a;
    a = CGRectStandardize(a);
    b = CGRectStandardize(b);
    CGFloat minX = fmin(CGRectGetMinX(a), CGRectGetMinX(b));
    CGFloat minY = fmin(CGRectGetMinY(a), CGRectGetMinY(b));
    CGFloat maxX = fmax(CGRectGetMaxX(a), CGRectGetMaxX(b));
    CGFloat maxY = fmax(CGRectGetMaxY(a), CGRectGetMaxY(b));
    return CGRectMake(minX, minY, maxX - minX, maxY - minY);
}

CGRect CGRectIntersection(CGRect a, CGRect b) {
    a = CGRectStandardize(a);
    b = CGRectStandardize(b);
    CGFloat minX = fmax(CGRectGetMinX(a), CGRectGetMinX(b));
    CGFloat maxX = fmin(CGRectGetMaxX(a), CGRectGetMaxX(b));
    CGFloat minY = fmax(CGRectGetMinY(a), CGRectGetMinY(b));
    CGFloat maxY = fmin(CGRectGetMaxY(a), CGRectGetMaxY(b));
    if (maxX < minX || maxY < minY)
        return CGRectNull;
    return CGRectMake(minX, minY, maxX - minX, maxY - minY);
}

CGRect CGRectOffset(CGRect rect, CGFloat dx, CGFloat dy) {
    rect.origin.x += dx;
    rect.origin.y += dy;
    return rect;
}

void CGRectDivide(CGRect rect, CGRect *slice, CGRect *remainder, CGFloat amount, CGRectEdge edge) {
    rect = CGRectStandardize(rect);
    CGFloat w = rect.size.width, h = rect.size.height;
    CGRect s, r;
    switch (edge) {
    case CGRectMinXEdge: {
        CGFloat a = amount < 0 ? 0 : (amount > w ? w : amount);
        s = CGRectMake(rect.origin.x, rect.origin.y, a, h);
        r = CGRectMake(rect.origin.x + a, rect.origin.y, w - a, h);
        break;
    }
    case CGRectMaxXEdge: {
        CGFloat a = amount < 0 ? 0 : (amount > w ? w : amount);
        s = CGRectMake(rect.origin.x + w - a, rect.origin.y, a, h);
        r = CGRectMake(rect.origin.x, rect.origin.y, w - a, h);
        break;
    }
    case CGRectMinYEdge: {
        CGFloat a = amount < 0 ? 0 : (amount > h ? h : amount);
        s = CGRectMake(rect.origin.x, rect.origin.y, w, a);
        r = CGRectMake(rect.origin.x, rect.origin.y + a, w, h - a);
        break;
    }
    case CGRectMaxYEdge:
    default: {
        CGFloat a = amount < 0 ? 0 : (amount > h ? h : amount);
        s = CGRectMake(rect.origin.x, rect.origin.y + h - a, w, a);
        r = CGRectMake(rect.origin.x, rect.origin.y, w, h - a);
        break;
    }
    }
    if (slice)
        *slice = s;
    if (remainder)
        *remainder = r;
}

bool CGRectContainsPoint(CGRect rect, CGPoint point) {
    rect = CGRectStandardize(rect);
    return point.x >= CGRectGetMinX(rect) && point.x < CGRectGetMaxX(rect) &&
           point.y >= CGRectGetMinY(rect) && point.y < CGRectGetMaxY(rect);
}

bool CGRectContainsRect(CGRect rect1, CGRect rect2) {
    rect1 = CGRectStandardize(rect1);
    rect2 = CGRectStandardize(rect2);
    return CGRectGetMinX(rect2) >= CGRectGetMinX(rect1) &&
           CGRectGetMaxX(rect2) <= CGRectGetMaxX(rect1) &&
           CGRectGetMinY(rect2) >= CGRectGetMinY(rect1) &&
           CGRectGetMaxY(rect2) <= CGRectGetMaxY(rect1);
}

static bool emptyAxisFits(CGFloat eOrigin, CGFloat eSize, CGFloat oMin, CGFloat oMax) {
    if (eSize == 0)
        return eOrigin >= oMin && eOrigin < oMax;
    return eOrigin + eSize > oMin && eOrigin < oMax;
}

bool CGRectIntersectsRect(CGRect rect1, CGRect rect2) {
    if (CGRectIsNull(rect1) || CGRectIsNull(rect2))
        return false;
    rect1 = CGRectStandardize(rect1);
    rect2 = CGRectStandardize(rect2);
    bool e1 = CGRectIsEmpty(rect1), e2 = CGRectIsEmpty(rect2);
    if (e1 && e2)
        return rect1.origin.x == rect2.origin.x && rect1.origin.y == rect2.origin.y;
    if (e1)
        return emptyAxisFits(rect1.origin.x, rect1.size.width, CGRectGetMinX(rect2), CGRectGetMaxX(rect2)) &&
               emptyAxisFits(rect1.origin.y, rect1.size.height, CGRectGetMinY(rect2), CGRectGetMaxY(rect2));
    if (e2)
        return emptyAxisFits(rect2.origin.x, rect2.size.width, CGRectGetMinX(rect1), CGRectGetMaxX(rect1)) &&
               emptyAxisFits(rect2.origin.y, rect2.size.height, CGRectGetMinY(rect1), CGRectGetMaxY(rect1));
    return !(CGRectGetMaxX(rect1) <= CGRectGetMinX(rect2) || CGRectGetMaxX(rect2) <= CGRectGetMinX(rect1) ||
             CGRectGetMaxY(rect1) <= CGRectGetMinY(rect2) || CGRectGetMaxY(rect2) <= CGRectGetMinY(rect1));
}

static CFDictionaryRef dictWithNumbers(CFStringRef k1, CGFloat v1, CFStringRef k2, CGFloat v2) {
    CFStringRef keys[2] = {k1, k2};
    CFNumberRef values[2];
    double d1 = v1, d2 = v2;
    values[0] = CFNumberCreate(NULL, kCFNumberDoubleType, &d1);
    values[1] = CFNumberCreate(NULL, kCFNumberDoubleType, &d2);
    CFDictionaryRef d = CFDictionaryCreate(NULL, (const void **)keys, (const void **)values, 2,
                                           &kCFTypeDictionaryKeyCallBacks,
                                           &kCFTypeDictionaryValueCallBacks);
    CFRelease(values[0]);
    CFRelease(values[1]);
    return d;
}

CFDictionaryRef CGPointCreateDictionaryRepresentation(CGPoint point) {
    return dictWithNumbers(CFSTR("X"), point.x, CFSTR("Y"), point.y);
}

CFDictionaryRef CGSizeCreateDictionaryRepresentation(CGSize size) {
    return dictWithNumbers(CFSTR("Width"), size.width, CFSTR("Height"), size.height);
}

CFDictionaryRef CGRectCreateDictionaryRepresentation(CGRect rect) {
    CFStringRef keys[4] = {CFSTR("X"), CFSTR("Y"), CFSTR("Width"), CFSTR("Height")};
    double v[4] = {rect.origin.x, rect.origin.y, rect.size.width, rect.size.height};
    CFNumberRef values[4];
    for (int i = 0; i < 4; i++)
        values[i] = CFNumberCreate(NULL, kCFNumberDoubleType, &v[i]);
    CFDictionaryRef d = CFDictionaryCreate(NULL, (const void **)keys, (const void **)values, 4,
                                           &kCFTypeDictionaryKeyCallBacks,
                                           &kCFTypeDictionaryValueCallBacks);
    for (int i = 0; i < 4; i++)
        CFRelease(values[i]);
    return d;
}

static bool numberForKey(CFDictionaryRef dict, CFStringRef key, CGFloat *out) {
    if (!dict)
        return false;
    CFTypeRef v = CFDictionaryGetValue(dict, key);
    if (!v || CFGetTypeID(v) != CFNumberGetTypeID())
        return false;
    double d;
    if (!CFNumberGetValue(v, kCFNumberDoubleType, &d))
        return false;
    *out = d;
    return true;
}

bool CGPointMakeWithDictionaryRepresentation(CFDictionaryRef dictionary, CGPoint *point) {
    CGPoint p;
    if (!numberForKey(dictionary, CFSTR("X"), &p.x) || !numberForKey(dictionary, CFSTR("Y"), &p.y))
        return false;
    if (point)
        *point = p;
    return true;
}

bool CGSizeMakeWithDictionaryRepresentation(CFDictionaryRef dictionary, CGSize *size) {
    CGSize s;
    if (!numberForKey(dictionary, CFSTR("Width"), &s.width) ||
        !numberForKey(dictionary, CFSTR("Height"), &s.height))
        return false;
    if (size)
        *size = s;
    return true;
}

bool CGRectMakeWithDictionaryRepresentation(CFDictionaryRef dictionary, CGRect *rect) {
    CGRect r;
    if (!numberForKey(dictionary, CFSTR("X"), &r.origin.x) ||
        !numberForKey(dictionary, CFSTR("Y"), &r.origin.y) ||
        !numberForKey(dictionary, CFSTR("Width"), &r.size.width) ||
        !numberForKey(dictionary, CFSTR("Height"), &r.size.height))
        return false;
    if (rect)
        *rect = r;
    return true;
}
