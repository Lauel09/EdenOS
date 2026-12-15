/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGBitmapContext.h>
#import <Onyx2D/O2BitmapContext.h>
#import <Onyx2D/O2ColorSpace.h>
#include <stdlib.h>

/* Pixel formats Apple refuses, measured on the host (tools/tests/F67): the
   remaining combinations keep their previous O2 behavior. */
static BOOL CGBitmapInfoIsSupported(CGColorSpaceRef colorSpace,size_t bitsPerComponent,size_t bitsPerPixel,CGBitmapInfo bitmapInfo) {
   CGImageAlphaInfo alpha=(CGImageAlphaInfo)(bitmapInfo&kCGBitmapAlphaInfoMask);
   unsigned order=bitmapInfo&kCGBitmapByteOrderMask;
   O2ColorSpaceModel model=O2ColorSpaceGetModel(colorSpace);
   BOOL isFloat=(bitmapInfo&kCGBitmapFloatComponents)!=0;

   if(isFloat) {
    if(bitsPerComponent!=32)
     return NO;
    if(order!=kCGBitmapByteOrderDefault && order!=kCGBitmapByteOrder32Little && order!=kCGBitmapByteOrder32Big)
     return NO;
   }
   else if(bitsPerComponent==16) {
    if(order!=kCGBitmapByteOrderDefault && order!=kCGBitmapByteOrder16Little && order!=kCGBitmapByteOrder16Big)
     return NO;
   }
   else if(bitsPerComponent==8) {
    if(order==kCGBitmapByteOrder16Little || order==kCGBitmapByteOrder16Big) {
     if(bitsPerPixel!=16)
      return NO;
    }
    else if(order==kCGBitmapByteOrder32Little || order==kCGBitmapByteOrder32Big) {
     if(bitsPerPixel!=32)
      return NO;
    }
   }

   switch(model) {
    case kO2ColorSpaceModelRGB:
     if(bitsPerComponent==16)
      return alpha==kCGImageAlphaPremultipliedLast || alpha==kCGImageAlphaNoneSkipLast;
     if(isFloat)
      return alpha==kCGImageAlphaPremultipliedLast || alpha==kCGImageAlphaNoneSkipLast;
     switch(alpha) {
      case kCGImageAlphaPremultipliedLast:
      case kCGImageAlphaPremultipliedFirst:
      case kCGImageAlphaNoneSkipLast:
      case kCGImageAlphaNoneSkipFirst:
       break;
      default:
       return NO;
     }
     break;

    case kO2ColorSpaceModelMonochrome:
     if(bitsPerComponent==16 || isFloat)
      return alpha==kCGImageAlphaNone;
     switch(alpha) {
      case kCGImageAlphaNone:
      case kCGImageAlphaOnly:
      case kCGImageAlphaPremultipliedLast:
       break;
      case kCGImageAlphaNoneSkipLast:
       if(order!=kCGBitmapByteOrderDefault)
        return NO;
       break;
      default:
       return NO;
     }
     break;

    case kO2ColorSpaceModelCMYK:
     if(alpha!=kCGImageAlphaNone)
      return NO;
     break;

    default:
     break;
   }
   return YES;
}

CGContextRef CGBitmapContextCreate(void *bytes,size_t width,size_t height,size_t bitsPerComponent,size_t bytesPerRow,CGColorSpaceRef colorSpace,CGBitmapInfo bitmapInfo) {
   if(colorSpace==NULL)
    return NULL;
   if(bytes!=NULL && bytesPerRow==0)
    return NULL;

   size_t components=O2ColorSpaceGetNumberOfComponents(colorSpace);
   CGImageAlphaInfo alpha=(CGImageAlphaInfo)(bitmapInfo&kCGBitmapAlphaInfoMask);
   size_t bitsPerPixel=bitsPerComponent*components;

   if(alpha!=kCGImageAlphaNone && alpha!=kCGImageAlphaOnly)
    bitsPerPixel+=bitsPerComponent;

   if(!CGBitmapInfoIsSupported(colorSpace,bitsPerComponent,bitsPerPixel,bitmapInfo))
    return NULL;

   return O2BitmapContextCreate(bytes,width,height,bitsPerComponent,bytesPerRow,colorSpace,bitmapInfo);
}

/* Apple: releaseCallback(releaseInfo, data, size) runs when the context is
   freed.  O2BitmapContext's callback is (info, data); adapt and supply the
   buffer size, freeing the adapter block after the app callback. */
typedef struct {
   CGBitmapContextReleaseDataCallback callback;
   void *info;
   size_t size;
} F86BitmapReleaseWrap;

static void F86BitmapReleaseAdapter(void *wrapInfo, void *data) {
   F86BitmapReleaseWrap *wrap = (F86BitmapReleaseWrap *)wrapInfo;
   if (wrap->callback != NULL)
       wrap->callback(wrap->info, data, wrap->size);
   free(wrap);
}

CGContextRef CGBitmapContextCreateWithData(void *data,size_t width,size_t height,size_t bitsPerComponent,size_t bytesPerRow,CGColorSpaceRef colorSpace,CGBitmapInfo bitmapInfo,CGBitmapContextReleaseDataCallback releaseCallback,void *releaseInfo) {
   if(colorSpace==NULL)
    return NULL;
   size_t components=O2ColorSpaceGetNumberOfComponents(colorSpace);
   CGImageAlphaInfo alpha=(CGImageAlphaInfo)(bitmapInfo&kCGBitmapAlphaInfoMask);
   size_t bitsPerPixel=bitsPerComponent*components;
   if(alpha!=kCGImageAlphaNone && alpha!=kCGImageAlphaOnly)
    bitsPerPixel+=bitsPerComponent;
   if(!CGBitmapInfoIsSupported(colorSpace,bitsPerComponent,bitsPerPixel,bitmapInfo))
    return NULL;
   if(releaseCallback==NULL)
    return O2BitmapContextCreate(data,width,height,bitsPerComponent,bytesPerRow,colorSpace,bitmapInfo);
   F86BitmapReleaseWrap *wrap = (F86BitmapReleaseWrap *)malloc(sizeof(F86BitmapReleaseWrap));
   wrap->callback=releaseCallback;
   wrap->info=releaseInfo;
   wrap->size=(bytesPerRow!=0?bytesPerRow:(width*bitsPerPixel+7)/8)*height;
   return O2BitmapContextCreateWithData(data,width,height,bitsPerComponent,bytesPerRow,colorSpace,bitmapInfo,F86BitmapReleaseAdapter,wrap);
}

void *CGBitmapContextGetData(CGContextRef self) {
   return O2BitmapContextGetData(self);
}

size_t CGBitmapContextGetWidth(CGContextRef self) {
   return O2BitmapContextGetWidth(self);
}

size_t CGBitmapContextGetHeight(CGContextRef self) {
   return O2BitmapContextGetHeight(self);
}

size_t CGBitmapContextGetBitsPerComponent(CGContextRef self) {
   return O2BitmapContextGetBitsPerComponent(self);
}

size_t CGBitmapContextGetBytesPerRow(CGContextRef self) {
   return O2BitmapContextGetBytesPerRow(self);
}

CGColorSpaceRef CGBitmapContextGetColorSpace(CGContextRef self) {
   if(CGBitmapContextGetAlphaInfo(self)==kCGImageAlphaOnly)
    return NULL;
   return O2BitmapContextGetColorSpace(self);
}

CGBitmapInfo CGBitmapContextGetBitmapInfo(CGContextRef self) {
   return O2BitmapContextGetBitmapInfo(self);
}

size_t CGBitmapContextGetBitsPerPixel(CGContextRef self) {
   return O2BitmapContextGetBitsPerPixel(self);
}

CGImageAlphaInfo CGBitmapContextGetAlphaInfo(CGContextRef self) {
   return O2BitmapContextGetAlphaInfo(self);
}

CGImageRef CGBitmapContextCreateImage(CGContextRef self) {
   return O2BitmapContextCreateImage(self);
}

