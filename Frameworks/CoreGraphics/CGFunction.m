/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGFunction.h>
#import <Onyx2D/O2Function.h>
#import "CGConversions.h"
#include <stdlib.h>
#include <stdio.h>

/* Apple calls evaluate with CGFloat (double) arrays; O2Function calls back
   with float*.  Adapt so binaries built against the Apple SDK work. */
typedef struct {
    void *appInfo;
    void (*evaluate)(void *, const CGFloat *, CGFloat *);
    void (*releaseInfo)(void *);
    size_t inCount;
    size_t outCount;
} F86FunctionWrap;

static void F86FunctionEvaluate(void *info, const float *in, float *out) {
    F86FunctionWrap *wrap = (F86FunctionWrap *)info;
    size_t nIn = wrap->inCount < 32 ? wrap->inCount : 32;
    size_t nOut = wrap->outCount < 32 ? wrap->outCount : 32;
    if (wrap->evaluate == NULL) {
        fprintf(stderr, "[EDEN-UNIMPL] CGFunction evaluate callback missing\n");
        for (size_t i = 0; i < nOut; i++) out[i] = 0;
        return;
    }
    CGFloat cin[32], cout[32];
    for (size_t i = 0; i < nIn; i++) cin[i] = in[i];
    for (size_t i = 0; i < nOut; i++) cout[i] = 0;
    wrap->evaluate(wrap->appInfo, cin, cout);
    for (size_t i = 0; i < nOut; i++) out[i] = (float)cout[i];
}

static void F86FunctionRelease(void *info) {
    F86FunctionWrap *wrap = (F86FunctionWrap *)info;
    if (wrap->releaseInfo != NULL)
        wrap->releaseInfo(wrap->appInfo);
    free(wrap);
}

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
   F86FunctionWrap *wrap = (F86FunctionWrap *)calloc(1, sizeof(F86FunctionWrap));
   wrap->appInfo = info;
   wrap->inCount = domainDimension;
   wrap->outCount = rangeDimension;
   O2FunctionCallbacks ocbs;
   ocbs.version = 0;
   ocbs.evaluate = F86FunctionEvaluate;
   ocbs.releaseInfo = F86FunctionRelease;
   if (callbacks != NULL) {
       wrap->evaluate = callbacks->evaluate;
       wrap->releaseInfo = callbacks->releaseInfo;
   }
   return O2FunctionCreate(wrap,domainDimension,od,rangeDimension,orr,&ocbs);
}
