/*------------------------------------------------------------------------
 *
 * Derivative of the OpenVG 1.0.1 Reference Implementation
 * -------------------------------------
 *
 * Copyright (c) 2007 The Khronos Group Inc.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and /or associated documentation files
 * (the "Materials "), to deal in the Materials without restriction,
 * including without limitation the rights to use, copy, modify, merge,
 * publish, distribute, sublicense, and/or sell copies of the Materials,
 * and to permit persons to whom the Materials are furnished to do so,
 * subject to the following conditions: 
 *
 * The above copyright notice and this permission notice shall be included 
 * in all copies or substantial portions of the Materials. 
 *
 * THE MATERIALS ARE PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
 * DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
 * OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE MATERIALS OR
 * THE USE OR OTHER DEALINGS IN THE MATERIALS.
 *
 *-------------------------------------------------------------------*/

#import <Onyx2D/O2Paint.h>
#import <Onyx2D/O2Pattern.h>

@class O2Surface;

@interface O2Paint_pattern : O2Paint {
    O2Image *_image;
    O2Size _phase;
    O2Point _boundsOrigin;
    O2Float _xStep;
    O2Float _yStep;
    BOOL _isStencil;
    O2argb32f _stencilColor;
    O2argb8u _stencilColor8u;
}

- initWithImage:(O2Image *)image surfaceToPaintTransform:(O2AffineTransform)xform phase:(O2Size)phase;

- initWithImage:(O2Image *)image
surfaceToPatternTransform:(O2AffineTransform)surfaceToPattern
   boundsOrigin:(O2Point)boundsOrigin
          xStep:(O2Float)xStep
          yStep:(O2Float)yStep
      isStencil:(BOOL)isStencil
   stencilColor:(O2argb32f)stencilColor;

/* Thread-safe bounded tile cache keyed by O2PatternRef. */
+ (O2Surface *)cachedSurfaceForPattern:(O2PatternRef)pattern;
+ (void)cacheSurface:(O2Surface *)surface forPattern:(O2PatternRef)pattern;

@end
