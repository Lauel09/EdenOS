/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGColor.h>
#import <Onyx2D/O2Color.h>
#import <Onyx2D/O2ColorSpace.h>
#import <CoreFoundation/CFString.h>
#include <pthread.h>

CGColorRef CGColorRetain(CGColorRef self) {
   return O2ColorRetain(self);
}

void CGColorRelease(CGColorRef self) {
   O2ColorRelease(self);
}

CGColorRef CGColorCreate(CGColorSpaceRef colorSpace,const CGFloat *components) {
   /* Apple: components is a CGFloat (double on LP64) array.  Convert
      element-by-element; casting the pointer to O2Float* reads the low 32 bits
      of each double (1.0 -> 0.0f). */
   return O2ColorCreateWithCGFloatComponents(colorSpace,components);
}

CGColorRef CGColorCreateGenericGray(CGFloat gray,CGFloat a) {
   /* Host: the color's space is kCGColorSpaceGenericGray, not DeviceGray
      (F143 probe: csColorGray prints name=kCGColorSpaceGenericGray). */
   CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceGenericGray);
   CGColorRef result = CGColorCreate(space, (CGFloat[]){ gray, a });
   CGColorSpaceRelease(space);
   return result;
}

CGColorRef CGColorCreateGenericRGB(CGFloat r,CGFloat g,CGFloat b,CGFloat a) {
    return O2ColorCreateGenericRGBWithCGFloat(r,g,b,a);
}

CGColorRef CGColorCreateGenericCMYK(CGFloat c,CGFloat m,CGFloat y,CGFloat k,CGFloat a) {
   return O2ColorCreateGenericCMYKWithCGFloat(c,m,y,k,a);
}

CGColorRef CGColorCreateWithPattern(CGColorSpaceRef colorSpace,CGPatternRef pattern,const CGFloat *components) {
   return O2ColorCreateWithCGFloatComponentsAndPattern(colorSpace,pattern,components);
}

CGColorRef CGColorCreateCopy(CGColorRef self) {
   return O2ColorCreateCopy(self);
}

CGColorRef CGColorCreateCopyWithAlpha(CGColorRef self,CGFloat a) {
   return O2ColorCreateCopyWithAlphaCGFloat(self,a);
}

bool CGColorEqualToColor(CGColorRef self,CGColorRef other) {
   /* Host (F86): colors in different named spaces are not equal even with
      identical components (sRGB vs Generic RGB).  O2 equality is by model
      only, so also require the same space name when both spaces have one. */
   if (self != NULL && other != NULL) {
       CGColorSpaceRef s1 = CGColorGetColorSpace(self);
       CGColorSpaceRef s2 = CGColorGetColorSpace(other);
       if (s1 != s2) {
           CFStringRef n1 = s1 ? CGColorSpaceGetName(s1) : NULL;
           CFStringRef n2 = s2 ? CGColorSpaceGetName(s2) : NULL;
           if (n1 != NULL && n2 != NULL && !CFEqual(n1, n2))
               return false;
           if ((n1 == NULL) != (n2 == NULL))
               return false;
       }
   }
   return O2ColorEqualToColor(self,other);
}

CGColorSpaceRef CGColorGetColorSpace(CGColorRef self) {
   return O2ColorGetColorSpace(self);
}

size_t CGColorGetNumberOfComponents(CGColorRef self) {
   return O2ColorGetNumberOfComponents(self);
}

const CGFloat *CGColorGetComponents(CGColorRef self) {
   /* Apple returns a const CGFloat* array valid until the color is released. */
   return O2ColorGetCGFloatComponents(self);
}

CGFloat CGColorGetAlpha(CGColorRef self) {
   return O2ColorGetAlphaCGFloat(self);
}

CGPatternRef CGColorGetPattern(CGColorRef self) {
   return O2ColorGetPattern(self);
}

const CFStringRef kCGColorWhite = CFSTR("kCGColorWhite");
const CFStringRef kCGColorBlack = CFSTR("kCGColorBlack");
const CFStringRef kCGColorClear = CFSTR("kCGColorClear");

static CGColorRef sWhite, sBlack, sClear;
static pthread_once_t sOnce = PTHREAD_ONCE_INIT;

static void createConstantColors(void) {
    sWhite = O2ColorCreateGenericGrayWithCGFloat(1, 1);
    sBlack = O2ColorCreateGenericGrayWithCGFloat(0, 1);
    sClear = O2ColorCreateGenericGrayWithCGFloat(0, 0);
}

CGColorRef CGColorGetConstantColor(CFStringRef name) {
    pthread_once(&sOnce, createConstantColors);
    if (name == NULL)
        return NULL;
    if (CFEqual(name, kCGColorWhite))
        return sWhite;
    if (CFEqual(name, kCGColorBlack))
        return sBlack;
    if (CFEqual(name, kCGColorClear))
        return sClear;
    return NULL;
}

CGColorRef CGColorCreateSRGB(CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGColorRef result = CGColorCreate(space, (CGFloat[]){ r, g, b, a });
    CGColorSpaceRelease(space);
    return result;
}

CGColorRef CGColorCreateGenericGrayGamma2_2(CGFloat gray, CGFloat a) {
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2);
    CGColorRef result = CGColorCreate(space, (CGFloat[]){ gray, a });
    CGColorSpaceRelease(space);
    return result;
}

/* Host-measured: every SDR color reports headroom 1; only HDR spaces carry
   more, and ravyn has none. */
float CGColorGetContentHeadroom(CGColorRef self) {
    return self != NULL ? 1.0f : 0.0f;
}

CGColorRef CGColorCreateWithContentHeadroom(float headroom, CGColorSpaceRef space,
        CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
    if (space == NULL || headroom > 1.0f)
        return NULL; /* the host rejects HDR headroom on an SDR space */
    return CGColorCreate(space, (CGFloat[]){ r, g, b, a });
}
