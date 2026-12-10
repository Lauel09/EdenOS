/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGFunction.h>
#import <Onyx2D/O2Function.h>
#import "CGConversions.h"

CGFunctionRef CGFunctionRetain(CGFunctionRef self) {
   return O2FunctionRetain(self);
}

void CGFunctionRelease(CGFunctionRef self) {
   O2FunctionRelease(self);
}

CGFunctionRef CGFunctionCreate(void *info,size_t domainDimension,const CGFloat *domain,size_t rangeDimension,const CGFloat *range,const CGFunctionCallbacks *callbacks) {
   /* Apple: domain/range are CGFloat (double on LP64) arrays; Onyx2D stores
      O2Float (float).  O2Function copies the values, so stack buffers are
      sufficient. */
   O2Float d[16],r[16];
   const O2Float *od=NULL,*orr=NULL;
   if (domain != NULL) { O2ConvertCGFloatArray(domain,d,domainDimension*2>16?16:domainDimension*2); od=d; }
   if (range  != NULL) { O2ConvertCGFloatArray(range,r,rangeDimension*2>16?16:rangeDimension*2); orr=r; }
   return O2FunctionCreate(info,domainDimension,od,rangeDimension,orr,O2FunctionCallbacksFromCG(callbacks));
}
