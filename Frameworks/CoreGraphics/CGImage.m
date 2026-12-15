/* Copyright (c) 2006 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGImage.h>
#import <Foundation/NSString.h>
#import <Onyx2D/O2Image.h>
#import "CGConversions.h"

/* Apple: decode/masking-color arrays are CGFloat (double on LP64); Onyx2D's
   are O2Float (float).  Convert element-by-element, never by pointer cast. */
static const O2Float *CGDecodeToO2(const CGFloat *decode,O2Float *buf,size_t count) {
   if (decode == NULL) return NULL;
   O2ConvertCGFloatArray(decode,buf,count);
   return buf;
}

CGImageRef CGImageRetain(CGImageRef image) {
   return O2ImageRetain(image);
}

void CGImageRelease(CGImageRef image) {
   O2ImageRelease(image);
}

CGImageRef CGImageCreate(size_t width,size_t height,size_t bitsPerComponent,size_t bitsPerPixel,size_t bytesPerRow,CGColorSpaceRef colorSpace,CGBitmapInfo bitmapInfo,CGDataProviderRef dataProvider,const CGFloat *decode,bool interpolate,CGColorRenderingIntent renderingIntent) {
   return O2ImageCreateWithCGFloatDecode(width,height,bitsPerComponent,bitsPerPixel,bytesPerRow,colorSpace,bitmapInfo,dataProvider,decode,16,interpolate,renderingIntent);
}

CGImageRef CGImageMaskCreate(size_t width,size_t height,size_t bitsPerComponent,size_t bitsPerPixel,size_t bytesPerRow,CGDataProviderRef dataProvider,const CGFloat *decode,bool interpolate) {
   O2Float d[16];
   return O2ImageMaskCreate(width,height,bitsPerComponent,bitsPerPixel,bytesPerRow,dataProvider,CGDecodeToO2(decode,d,16),interpolate);
}

CGImageRef CGImageCreateCopy(CGImageRef self) {
   return O2ImageCreateCopy(self);
}

CGImageRef CGImageCreateCopyWithColorSpace(CGImageRef self,CGColorSpaceRef colorSpace) {
   return O2ImageCreateCopyWithColorSpace(self,colorSpace);
}

CGImageRef CGImageCreateWithImageInRect(CGImageRef self,CGRect rect) {
   return O2ImageCreateWithImageInRect(self,rect);
}

CGImageRef CGImageCreateWithJPEGDataProvider(CGDataProviderRef jpegProvider,const CGFloat *decode,bool interpolate,CGColorRenderingIntent renderingIntent) {
   O2Float d[16];
   return O2ImageCreateWithJPEGDataProvider(jpegProvider,CGDecodeToO2(decode,d,16),interpolate,renderingIntent);
}

CGImageRef CGImageCreateWithPNGDataProvider(CGDataProviderRef pngProvider,const CGFloat *decode,bool interpolate,CGColorRenderingIntent renderingIntent) {
   O2Float d[16];
   return O2ImageCreateWithPNGDataProvider(pngProvider,CGDecodeToO2(decode,d,16),interpolate,renderingIntent);
}

CGImageRef CGImageCreateWithMask(CGImageRef self,CGImageRef mask) {
   return O2ImageCreateWithMask(self,mask);
}

CGImageRef CGImageCreateWithMaskingColors(CGImageRef self,const CGFloat *components) {
   O2Float c[16];
   return O2ImageCreateWithMaskingColors(self,CGDecodeToO2(components,c,16));
}

size_t CGImageGetWidth(CGImageRef self) {
   return O2ImageGetWidth(self);
}

size_t CGImageGetHeight(CGImageRef self) {
   return O2ImageGetHeight(self);
}

size_t CGImageGetBitsPerComponent(CGImageRef self) {
   return O2ImageGetBitsPerComponent(self);
}

size_t CGImageGetBitsPerPixel(CGImageRef self) {
   return O2ImageGetBitsPerPixel(self);
}

size_t CGImageGetBytesPerRow(CGImageRef self) {
   return O2ImageGetBytesPerRow(self);
}

CGColorSpaceRef CGImageGetColorSpace(CGImageRef self) {
   return O2ImageGetColorSpace(self);
}

CGBitmapInfo CGImageGetBitmapInfo(CGImageRef self) {
   return O2ImageGetBitmapInfo(self);
}

CGDataProviderRef CGImageGetDataProvider(CGImageRef self) {
   return O2ImageGetDataProvider(self);
}

const CGFloat *CGImageGetDecode(CGImageRef self) {
   return O2ImageGetCGFloatDecode(self);
}

bool CGImageGetShouldInterpolate(CGImageRef self) {
   return O2ImageGetShouldInterpolate(self);
}

CGColorRenderingIntent CGImageGetRenderingIntent(CGImageRef self) {
   return O2ImageGetRenderingIntent(self);
}

bool CGImageIsMask(CGImageRef self) {
   return O2ImageIsMask(self);
}

CGImageAlphaInfo CGImageGetAlphaInfo(CGImageRef self) {
   return O2ImageGetAlphaInfo(self);
}

/* SDK: CGImage.h.  The info values are the corresponding CGBitmapInfo
   fields of the image (host-measured by tools/tests/F86); a Default byte
   order resolves to the concrete host order for the component size. */
CGImageByteOrderInfo CGImageGetByteOrderInfo(CGImageRef image) {
   if (image == NULL) return kCGImageByteOrderDefault;
   CGBitmapInfo info = CGImageGetBitmapInfo(image);
   CGImageByteOrderInfo order = (CGImageByteOrderInfo)(info & kCGBitmapByteOrderMask);
   if (order == kCGImageByteOrderDefault) {
#ifdef __BIG_ENDIAN__
       order = CGImageGetBitsPerComponent(image) <= 8 ? kCGImageByteOrder32Big : kCGImageByteOrder16Big;
#else
       order = CGImageGetBitsPerComponent(image) <= 8 ? kCGImageByteOrder32Little : kCGImageByteOrder16Little;
#endif
   }
   return order;
}

CGImagePixelFormatInfo CGImageGetPixelFormatInfo(CGImageRef image) {
   if (image == NULL) return kCGImagePixelFormatPacked;
   CGBitmapInfo info = CGImageGetBitmapInfo(image);
   CGImagePixelFormatInfo format = (CGImagePixelFormatInfo)(info & kCGImagePixelFormatMask);
   if (format != kCGImagePixelFormatPacked) return format;
   size_t bpc = CGImageGetBitsPerComponent(image), bpp = CGImageGetBitsPerPixel(image);
   bool hasAlpha = CGImageGetAlphaInfo(image) != kCGImageAlphaNone;
   if (bpc == 5 && bpp == 16)
       return hasAlpha ? kCGImagePixelFormatRGB555 : kCGImagePixelFormatRGB565;
   if (bpc == 10 && bpp == 32)
       return hasAlpha ? kCGImagePixelFormatRGB101010 : kCGImagePixelFormatPacked;
   return kCGImagePixelFormatPacked;
}

