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
#import <Onyx2D/O2Paint_image.h>
#import <Onyx2D/O2ColorTransformCache.h>
#include <os/lock.h>
#include <stdatomic.h>
#include <stdlib.h>

#ifndef ABS
#define ABS __builtin_abs
#endif

/* Side table mapping O2Paint_image instances to retained non-identity
   O2ColorTransformRef handles (no ivar added to O2Paint_image). */
typedef struct {
   O2Paint_image *paint;
   O2ColorTransformRef xform;
} O2PaintXformEntry;

static os_unfair_lock sPaintXformLock = OS_UNFAIR_LOCK_INIT;
static O2PaintXformEntry *sPaintXformEntries = NULL;
static size_t sPaintXformCap = 0;
static _Atomic size_t sPaintXformCount = 0;

static void O2PaintSetColorTransform(O2Paint_image *paint, O2ColorTransformRef xform) {
   if (paint == nil || xform == NULL || O2ColorTransformIsIdentity(xform))
    return;
   os_unfair_lock_lock(&sPaintXformLock);
   size_t count = atomic_load_explicit(&sPaintXformCount, memory_order_relaxed);
   for (size_t i = 0; i < count; i++) {
    if (sPaintXformEntries[i].paint == paint) {
     O2ColorTransformRef old = sPaintXformEntries[i].xform;
     sPaintXformEntries[i].xform = O2ColorTransformRetain(xform);
     os_unfair_lock_unlock(&sPaintXformLock);
     O2ColorTransformRelease(old);
     return;
    }
   }
   if (count == sPaintXformCap) {
    size_t newCap = sPaintXformCap == 0 ? 32 : sPaintXformCap * 2;
    O2PaintXformEntry *next = (O2PaintXformEntry *)realloc(
        sPaintXformEntries, newCap * sizeof(O2PaintXformEntry));
    if (next == NULL) {
     os_unfair_lock_unlock(&sPaintXformLock);
     return;
    }
    sPaintXformEntries = next;
    sPaintXformCap = newCap;
   }
   sPaintXformEntries[count].paint = paint;
   sPaintXformEntries[count].xform = O2ColorTransformRetain(xform);
   atomic_store_explicit(&sPaintXformCount, count + 1, memory_order_release);
   os_unfair_lock_unlock(&sPaintXformLock);
}

static void O2PaintClearColorTransform(O2Paint_image *paint) {
   if (atomic_load_explicit(&sPaintXformCount, memory_order_acquire) == 0)
    return;
   O2ColorTransformRef old = NULL;
   os_unfair_lock_lock(&sPaintXformLock);
   size_t count = atomic_load_explicit(&sPaintXformCount, memory_order_relaxed);
   for (size_t i = 0; i < count; i++) {
    if (sPaintXformEntries[i].paint == paint) {
     old = sPaintXformEntries[i].xform;
     sPaintXformEntries[i] = sPaintXformEntries[count - 1];
     atomic_store_explicit(&sPaintXformCount, count - 1, memory_order_release);
     break;
    }
   }
   os_unfair_lock_unlock(&sPaintXformLock);
   if (old != NULL)
    O2ColorTransformRelease(old);
}

static O2ColorTransformRef O2PaintCopyColorTransform(O2Paint_image *paint) {
   if (atomic_load_explicit(&sPaintXformCount, memory_order_acquire) == 0)
    return NULL;
   O2ColorTransformRef found = NULL;
   os_unfair_lock_lock(&sPaintXformLock);
   size_t count = atomic_load_explicit(&sPaintXformCount, memory_order_relaxed);
   for (size_t i = 0; i < count; i++) {
    if (sPaintXformEntries[i].paint == paint) {
     found = O2ColorTransformRetain(sPaintXformEntries[i].xform);
     break;
    }
   }
   os_unfair_lock_unlock(&sPaintXformLock);
   return found;
}

ONYX2D_STATIC void O2PaintApplyColorTransform8u(O2Paint_image *self, O2argb8u *span, int length) {
   O2ColorTransformRef xform = O2PaintCopyColorTransform(self);
   if (xform != NULL) {
    O2ColorTransformApplyARGB8uSpan(xform, span, length);
    O2ColorTransformRelease(xform);
   }
}

ONYX2D_STATIC void O2PaintApplyColorTransform32f(O2Paint_image *self, O2argb32f *span, int length) {
   O2ColorTransformRef xform = O2PaintCopyColorTransform(self);
   if (xform != NULL) {
    O2ColorTransformApplyARGB32fSpan(xform, (float *)span, length);
    O2ColorTransformRelease(xform);
   }
}

ONYX2D_STATIC void O2PaintApplyMaskSpan32f(O2argb32f *span, const O2argb8u *maskSpan, int length) {
   for (int i = 0; i < length; i++) {
    O2Float alpha = O2Float32FromByte(maskSpan[i].r);
    span[i].r *= alpha;
    span[i].g *= alpha;
    span[i].b *= alpha;
    span[i].a *= alpha;
   }
}

@implementation O2Paint_image

ONYX2D_STATIC int O2PaintReadResampledHighSpan_largb8u_PRE(O2Paint *selfX,int x,int y,O2argb8u *span,int length){   
   O2Paint_image *self=(O2Paint_image *)selfX;

   O2ImageHighQuality_largb8u_PRE(self->_image,x,y,span,length,self->m_surfaceToPaintMatrix);
   O2PaintApplyColorTransform8u(self,span,length);
   
   if(self->_mask!=NULL){
    O2argb8u maskSpan[length];
    
    O2ImageHighQuality_largb8u_PRE(self->_mask,x,y,maskSpan,length,self->_surfaceToMask);
    O2PaintApplyMaskSpan(span,maskSpan,length);
   }
   
   return length;
}

ONYX2D_STATIC int O2PaintReadResampledHighSpan_largb32f_PRE(O2Paint *selfX,int x,int y,O2argb32f *span,int length){   
   O2Paint_image *self=(O2Paint_image *)selfX;
   
   O2ImageHighQuality_largb32f_PRE(self->_image,x,y,span,length,self->m_surfaceToPaintMatrix);
   O2PaintApplyColorTransform32f(self,span,length);
   if(self->_mask!=NULL){
    O2argb8u maskSpan[length];
    O2ImageHighQuality_largb8u_PRE(self->_mask,x,y,maskSpan,length,self->_surfaceToMask);
    O2PaintApplyMaskSpan32f(span,maskSpan,length);
   }
   return length;
}

ONYX2D_STATIC int O2PaintReadResampledLowSpan_largb32f_PRE(O2Paint *selfX,int x,int y,O2argb32f *span,int length){   
   O2Paint_image *self=(O2Paint_image *)selfX;
   
   O2ImageBilinear_largb32f_PRE(self->_image,x,y,span,length,self->m_surfaceToPaintMatrix);
   O2PaintApplyColorTransform32f(self,span,length);
   if(self->_mask!=NULL){
    O2argb8u maskSpan[length];
    O2ImageBilinear_largb8u_PRE(self->_mask,x,y,maskSpan,length,self->_surfaceToMask);
    O2PaintApplyMaskSpan32f(span,maskSpan,length);
   }
   return length;
}

ONYX2D_STATIC int O2PaintReadResampledNoneSpan_largb32f_PRE(O2Paint *selfX,int x,int y,O2argb32f *span,int length){   
   O2Paint_image *self=(O2Paint_image *)selfX;
   
   O2ImagePointSampling_largb32f_PRE(self->_image,x,y,span,length,self->m_surfaceToPaintMatrix);
   O2PaintApplyColorTransform32f(self,span,length);
   if(self->_mask!=NULL){
    O2argb8u maskSpan[length];
    O2ImagePointSampling_largb8u_PRE(self->_mask,x,y,maskSpan,length,self->_surfaceToMask);
    O2PaintApplyMaskSpan32f(span,maskSpan,length);
   }
   return length;
}

//

void O2PaintApplyMaskSpan(O2argb8u *span,O2argb8u *maskSpan,int length){
   int i;
   
   for(i=0;i<length;i++){
    uint8_t alpha=maskSpan[i].r;
    
    span[i].r=O2Image_8u_mul_8u_div_255(span[i].r,alpha);
    span[i].g=O2Image_8u_mul_8u_div_255(span[i].g,alpha);
    span[i].b=O2Image_8u_mul_8u_div_255(span[i].b,alpha);
    span[i].a=O2Image_8u_mul_8u_div_255(span[i].a,alpha);
   }
}

#if 0
// Bicubic is kept only as a reference; High uses the measured 2-tap kernel.
ONYX2D_STATIC int O2PaintReadResampledBicubicSpan_largb8u_PRE(O2Paint *selfX,int x,int y,O2argb8u *span,int length){   
   O2Paint_image *self=(O2Paint_image *)selfX;

   O2ImageBicubic_largb8u_PRE(self->_image,x,y,span,length,self->m_surfaceToPaintMatrix);
   
   if(self->_mask!=NULL){
    O2argb8u maskSpan[length];
    
    O2ImageBicubic_largb8u_PRE(self->_mask,x,y,maskSpan,length,self->_surfaceToMask);
    O2PaintApplyMaskSpan(span,maskSpan,length);
   }
   
   return length;
}
#endif

ONYX2D_STATIC int O2PaintReadResampledLowSpan_largb8u_PRE(O2Paint *selfX,int x,int y,O2argb8u *span,int length){   
   O2Paint_image *self=(O2Paint_image *)selfX;

   O2ImageBilinear_largb8u_PRE(self->_image,x,y,span,length,self->m_surfaceToPaintMatrix);
   O2PaintApplyColorTransform8u(self,span,length);

   if(self->_mask!=NULL){
    O2argb8u maskSpan[length];
    
    O2ImageBilinear_largb8u_PRE(self->_mask,x,y,maskSpan,length,self->_surfaceToMask);
    O2PaintApplyMaskSpan(span,maskSpan,length);
   }

   return length;
}

ONYX2D_STATIC int O2PaintReadResampledLowSpanFloatTranslate_largb8u_PRE(O2Paint *selfX,int x,int y,O2argb8u *span,int length){   
   O2Paint_image *self=(O2Paint_image *)selfX;

   O2ImageBilinearFloatTranslate_largb8u_PRE(self->_image,x,y,span,length,self->m_surfaceToPaintMatrix);
   O2PaintApplyColorTransform8u(self,span,length);

   if(self->_mask!=NULL){
    O2argb8u maskSpan[length];
    
    O2ImageBilinear_largb8u_PRE(self->_mask,x,y,maskSpan,length,self->_surfaceToMask);
    O2PaintApplyMaskSpan(span,maskSpan,length);
   }
   return length;
}

ONYX2D_STATIC int O2PaintReadResampledNoneSpan_largb8u_PRE(O2Paint *selfX,int x,int y,O2argb8u *span,int length){   
   O2Paint_image *self=(O2Paint_image *)selfX;

   O2ImagePointSampling_largb8u_PRE(self->_image,x,y,span,length,self->m_surfaceToPaintMatrix);
   O2PaintApplyColorTransform8u(self,span,length);
   if(self->_mask!=NULL){
    O2argb8u maskSpan[length];
    
    O2ImagePointSampling_largb8u_PRE(self->_mask,x,y,maskSpan,length,self->_surfaceToMask);
    O2PaintApplyMaskSpan(span,maskSpan,length);
   }
   
   return length;
}


ONYX2D_STATIC int O2PaintReadIntegerTranslateSpan_largb8u_PRE(O2Paint *selfX,int x,int y,O2argb8u *span,int length){   
   O2Paint_image *self=(O2Paint_image *)selfX;
   
   O2ImageIntegerTranslate_largb8u_PRE(self->_image,x,y,span,length,self->m_surfaceToPaintMatrix);
   O2PaintApplyColorTransform8u(self,span,length);

   if(self->_mask!=NULL){
    O2argb8u maskSpan[length];
    
    O2ImagePointSampling_largb8u_PRE(self->_mask,x,y,maskSpan,length,self->_surfaceToMask);
    O2PaintApplyMaskSpan(span,maskSpan,length);
   }

   return length;
}

ONYX2D_STATIC int multiply(O2Paint *selfX,int x,int y,O2argb32f *span,int length){
   O2Paint_image *self=(O2Paint_image *)selfX;

   O2PaintReadSpan_largb32f_PRE(self->_paint,x,y,span,length);

   O2argb32f imageSpan[length];
   
// FIXME: Should this take into account the interpolation quality? (depends on how it is used)
   O2PaintReadResampledNoneSpan_largb32f_PRE(self,x,y,imageSpan,length);

   int i;
   
   for(i=0;i<length;i++,x++){
	//evaluate paint
	O2argb32f s=span[i];
    O2argb32f im=imageSpan[i];
    
	//apply image 
	// paint MULTIPLY image: convert paint to image number of channels, multiply with image, and convert to dst

			im.r *= s.r;
			im.g *= s.g;
			im.b *= s.b;
			im.a *= s.a;
			s = im;

    span[i]=s;
   }
   return length;
}

ONYX2D_STATIC int stencil(O2Paint *selfX,int x,int y,O2argb32f *span,int length){
   O2Paint_image *self=(O2Paint_image *)selfX;

   self->_paint->_paint_largb32f_PRE(self->_paint,x,y,span,length);

   O2argb32f imageSpan[length];
// FIXME: Should this take into account the interpolation quality? (depends on how it is used)
   O2PaintReadResampledNoneSpan_largb32f_PRE(self,x,y,imageSpan,length);

   int i;
   
   for(i=0;i<length;i++,x++){
	//evaluate paint
	O2argb32f s=span[i];
    O2argb32f im=imageSpan[i];
    
	//apply image 
	// paint STENCIL image: convert paint to dst, convert image to dst number of channels, multiply

{
 // FIX
 // This needs to be changed to a nonpremultplied form. This is the only case which used ar, ag, ab premultiplied values for source.

	O2Float ar = s.a, ag = s.a, ab = s.a;
			//the result will be in paint color space.
			//dst == RGB && image == RGB: RGB*RGB
			//dst == RGB && image == L  : RGB*LLL
			//dst == L   && image == RGB: L*(0.2126 R + 0.7152 G + 0.0722 B)
			//dst == L   && image == L  : L*L

			s.r *= im.r;
			s.g *= im.g;
			s.b *= im.b;
			s.a *= im.a;
			ar *= im.r;
			ag *= im.g;
			ab *= im.b;
			//in nonpremultiplied form the result is
			// s.rgb = paint.a * paint.rgb * image.a * image.rgb
			// s.a = paint.a * image.a
			// argb = paint.a * image.a * image.rgb

	RI_ASSERT(s.r >= 0.0f && s.r <= s.a && s.r <= ar);
	RI_ASSERT(s.g >= 0.0f && s.g <= s.a && s.g <= ag);
	RI_ASSERT(s.b >= 0.0f && s.b <= s.a && s.b <= ab);
}

    span[i]=s;
   }
   return length;
}


-initWithImage:(O2Image *)image mask:(O2ImageRef)mask mode:(O2SurfaceMode)mode paint:(O2Paint *)paint interpolationQuality:(O2InterpolationQuality)interpolationQuality surfaceToImage:(O2AffineTransform)surfaceToImage surfaceToMask:(O2AffineTransform)surfaceToMask {
   bool integerTranslate=FALSE;
   bool floatTranslate=FALSE;
   /* Magnifying or 1:1: the host's Low filter equals High (measured, out/F143
      downprobe/fracprobe). Only minification gives Low a wider kernel. */
   bool magnify=surfaceToImage.a*surfaceToImage.a+surfaceToImage.b*surfaceToImage.b<=1.0 &&
                surfaceToImage.c*surfaceToImage.c+surfaceToImage.d*surfaceToImage.d<=1.0;
   
   O2PaintInitWithTransform(self,surfaceToImage);
   
   if(surfaceToImage.a==1.0f && surfaceToImage.b==0.0f && surfaceToImage.c==0.0f && ABS(surfaceToImage.d)==1.0f){
    if(surfaceToImage.tx==RI_FLOOR_TO_INT(surfaceToImage.tx) && surfaceToImage.ty==RI_FLOOR_TO_INT(surfaceToImage.ty))
     integerTranslate=TRUE;
    else
     floatTranslate=TRUE;
   }
#if 0
   else
      NSLog(@"surfaceToImage a=%f, b=%f, c=%f, d=%f, tx=%f, ty=%f",surfaceToImage.a,surfaceToImage.b,surfaceToImage.c,surfaceToImage.d,surfaceToImage.tx,surfaceToImage.ty);
#endif

   switch(mode){
   
    case VG_DRAW_IMAGE_MULTIPLY:
     _paint_largb32f_PRE=multiply;
     break;
     
    case VG_DRAW_IMAGE_STENCIL:
     _paint_largb32f_PRE=stencil;
     break;
     
    default:
     switch(interpolationQuality){
      case kO2InterpolationMedium:
      case kO2InterpolationHigh:
       if(integerTranslate)
        _paint_largb8u_PRE=O2PaintReadIntegerTranslateSpan_largb8u_PRE;
       else
        _paint_largb8u_PRE=O2PaintReadResampledHighSpan_largb8u_PRE;
       _paint_largb32f_PRE=O2PaintReadResampledHighSpan_largb32f_PRE;
       break;

      case kO2InterpolationLow:
       if(magnify){
        if(integerTranslate)
         _paint_largb8u_PRE=O2PaintReadIntegerTranslateSpan_largb8u_PRE;
        else
         _paint_largb8u_PRE=O2PaintReadResampledHighSpan_largb8u_PRE;
        _paint_largb32f_PRE=O2PaintReadResampledHighSpan_largb32f_PRE;
        break;
       }
       if(integerTranslate)
        _paint_largb8u_PRE=O2PaintReadIntegerTranslateSpan_largb8u_PRE;
       else if(floatTranslate)
        _paint_largb8u_PRE=O2PaintReadResampledLowSpanFloatTranslate_largb8u_PRE;
       else
       _paint_largb8u_PRE=O2PaintReadResampledLowSpan_largb8u_PRE;
        
       _paint_largb32f_PRE=O2PaintReadResampledLowSpan_largb32f_PRE;
       break;

      case kO2InterpolationNone:
      default:
       if(integerTranslate)
        _paint_largb8u_PRE=O2PaintReadIntegerTranslateSpan_largb8u_PRE;
       else
       _paint_largb8u_PRE=O2PaintReadResampledNoneSpan_largb8u_PRE;
       _paint_largb32f_PRE=O2PaintReadResampledNoneSpan_largb32f_PRE;
       break;
    
     }
     break;
   }
   
   _image=O2ImageRetain(image);
   _mask=O2ImageRetain(mask);
   _mode=mode;
   _paint=[paint retain];
   _interpolationQuality=interpolationQuality;
   _surfaceToMask=surfaceToMask;

   if (_image != nil && !O2ImageIsMask(_image)) {
    O2ColorSpaceRef srcCS = O2ImageGetColorSpace(_image);
    if (srcCS != NULL) {
     O2ColorSpaceModel srcModel = O2ColorSpaceGetModel(srcCS);
     O2ColorSpaceProfile srcProfile = O2ColorSpaceGetProfile(srcCS);
     size_t srcIccLen = 0;
     const void *srcIccBytes = O2ColorSpaceGetICCDataBytes(srcCS, &srcIccLen);
     BOOL needsTransform = NO;

     /* CMYK images convert in O2ImageRead_CMYK8888_to_argb8u; RGB/ICC
        images convert their sampled RGB spans into working sRGB here. */
     if (srcModel == kO2ColorSpaceModelRGB) {
      if (srcIccLen > 0 ||
          (srcProfile != kO2ColorSpaceProfileUnknown && srcProfile != kO2ColorSpaceProfileSRGB))
       needsTransform = YES;
     } else if (srcModel == kO2ColorSpaceModelMonochrome && srcIccLen > 0) {
      needsTransform = YES;
     }

     if (needsTransform) {
      O2ColorTransformSpaceDesc srcDesc = {
          .model = (int)srcModel,
          .profile = (int)srcProfile,
          .iccBytes = srcIccBytes,
          .iccLength = srcIccLen,
      };
      O2ColorTransformSpaceDesc dstDesc = {
          .model = (int)kO2ColorSpaceModelRGB,
          .profile = (int)kO2ColorSpaceProfileSRGB,
          .iccBytes = NULL,
          .iccLength = 0,
      };
      O2ColorTransformRef xform = O2ColorTransformCacheGet(
          &srcDesc, &dstDesc, (int)O2ImageGetRenderingIntent(_image));
      if (xform != NULL) {
       if (!O2ColorTransformIsIdentity(xform))
        O2PaintSetColorTransform(self, xform);
       O2ColorTransformRelease(xform);
      }
     }
    }
   }
   
   return self;
}

-(void)dealloc {
   O2PaintClearColorTransform(self);
   [_image release];
   [_mask release];
   O2PaintRelease(_paint);
   [super dealloc];
}

@end
