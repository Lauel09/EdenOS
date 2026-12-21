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
#import <Onyx2D/O2Paint_radialGradient.h>
#import <Onyx2D/O2Shading.h>
#include <math.h>

@implementation O2Paint_radialGradient

/* Solve the PDF / CoreGraphics two-circle radial gradient equation:
   |(px, py) - (c0 + t*cd)|^2 = (r0 + t*dr)^2 with r0 + t*dr >= 0.
   Returns 1 and writes *outT if a valid root exists within extension flags;
   returns 0 if the pixel should be skipped. */
ONYX2D_STATIC_INLINE int O2RadialSolveT(O2Float pdx, O2Float pdy,
                                        O2Float cdx, O2Float cdy,
                                        O2Float r0, O2Float dr,
                                        O2Float A, O2Float invA,
                                        BOOL extStart, BOOL extEnd,
                                        O2Float *outT) {
   O2Float B = pdx * cdx + pdy * cdy + r0 * dr;
   O2Float C = pdx * pdx + pdy * pdy - r0 * r0;

   if(fabsf(A) < 1e-6f){
    if(fabsf(B) < 1e-6f)
     return 0;
    O2Float t = C / (2.0f * B);
    if(r0 + t * dr < 0.0f)
     return 0;
    if((t < 0.0f && !extStart) || (t > 1.0f && !extEnd))
     return 0;
    *outT = t;
    return 1;
   }

   O2Float disc = B * B - A * C;
   if(disc < 0.0f)
    return 0;

   O2Float sq = sqrtf(disc);
   O2Float t1 = (B + sq) * invA;
   O2Float t2 = (B - sq) * invA;

   /* CoreGraphics / PDF paints circles from t=0..1, so the larger valid t
      is on top. Order hi >= lo. */
   O2Float hi = (t1 >= t2) ? t1 : t2;
   O2Float lo = (t1 >= t2) ? t2 : t1;

   if(r0 + hi * dr >= 0.0f && (hi >= 0.0f || extStart) && (hi <= 1.0f || extEnd)){
    *outT = hi;
    return 1;
   }
   if(r0 + lo * dr >= 0.0f && (lo >= 0.0f || extStart) && (lo <= 1.0f || extEnd)){
    *outT = lo;
    return 1;
   }
   return 0;
}

ONYX2D_STATIC int radial_span_largb8u_PRE(O2Paint *selfX,int x,int y,O2argb8u *span,int length) {
   O2Paint_radialGradient *self=(O2Paint_radialGradient *)selfX;
   if(length<=0)
    return 0;

   O2Point p=O2PointApplyAffineTransform(O2PointMake((O2Float)x+0.5f,(O2Float)y+0.5f),self->m_surfaceToPaintMatrix);
   O2Size  d=O2SizeApplyAffineTransform(O2SizeMake(1.0f,0.0f),self->m_surfaceToPaintMatrix);

   const O2Float cdx=self->_endPoint.x - self->_startPoint.x;
   const O2Float cdy=self->_endPoint.y - self->_startPoint.y;
   const O2Float r0=self->_startRadius;
   const O2Float dr=self->_endRadius - r0;
   const O2Float A=cdx*cdx + cdy*cdy - dr*dr;
   const O2Float invA=(fabsf(A)>=1e-6f)?(1.0f/A):0.0f;
   const BOOL extStart=self->_extendStart;
   const BOOL extEnd=self->_extendEnd;
   const O2argb8u *lut=self->_lut8u;
   const O2Float scale=(O2Float)(O2_GRADIENT_LUT_SIZE-1);

   O2Float pdx=p.x - self->_startPoint.x;
   O2Float pdy=p.y - self->_startPoint.y;

   /* Fast concentric path (cdx == 0 && cdy == 0 && fabsf(dr) > 1e-6f):
      t = (hypot(pdx, pdy) - r0) / dr */
   int previous=-1;
   if(fabsf(cdx)<1e-6f && fabsf(cdy)<1e-6f && fabsf(dr)>1e-6f){
    const O2Float invDr=1.0f/dr;
    for(int i=0;i<length;i++,pdx+=d.width,pdy+=d.height){
     O2Float dist=sqrtf(pdx*pdx+pdy*pdy);
     O2Float t=(dist - r0)*invDr;
     int skip=0;
     O2argb8u value;
     if(t<0.0f){
      if(!extStart) skip=1;
      else value=lut[0];
     } else if(t>1.0f){
      if(!extEnd) skip=1;
      else value=lut[O2_GRADIENT_LUT_SIZE-1];
     } else {
      int idx=(int)(t*scale+0.5f);
      if(idx<0) idx=0;
      else if(idx>=O2_GRADIENT_LUT_SIZE) idx=O2_GRADIENT_LUT_SIZE-1;
      value=lut[idx];
     }
     if(skip!=previous){
      if(previous==-1) previous=skip;
      else return (previous==1)?-i:i;
     }
     if(!skip) span[i]=value;
    }
    return (previous==1)?-length:length;
   }

   for(int i=0;i<length;i++,pdx+=d.width,pdy+=d.height){
    O2Float t=0.0f;
    int valid=O2RadialSolveT(pdx,pdy,cdx,cdy,r0,dr,A,invA,extStart,extEnd,&t);
    int skip=!valid;
    if(skip!=previous){
     if(previous==-1) previous=skip;
     else return (previous==1)?-i:i;
    }
    if(!skip){
     if(t<=0.0f)
      span[i]=lut[0];
     else if(t>=1.0f)
      span[i]=lut[O2_GRADIENT_LUT_SIZE-1];
     else {
      int idx=(int)(t*scale+0.5f);
      if(idx<0) idx=0;
      else if(idx>=O2_GRADIENT_LUT_SIZE) idx=O2_GRADIENT_LUT_SIZE-1;
      span[i]=lut[idx];
     }
    }
   }
   return (previous==1)?-length:length;
}

ONYX2D_STATIC int radial_span_largb32f_PRE(O2Paint *selfX,int x,int y,O2argb32f *span,int length) {
   O2Paint_radialGradient *self=(O2Paint_radialGradient *)selfX;
   if(length<=0)
    return 0;

   O2Point p=O2PointApplyAffineTransform(O2PointMake((O2Float)x+0.5f,(O2Float)y+0.5f),self->m_surfaceToPaintMatrix);
   O2Size  d=O2SizeApplyAffineTransform(O2SizeMake(1.0f,0.0f),self->m_surfaceToPaintMatrix);

   const O2Float cdx=self->_endPoint.x - self->_startPoint.x;
   const O2Float cdy=self->_endPoint.y - self->_startPoint.y;
   const O2Float r0=self->_startRadius;
   const O2Float dr=self->_endRadius - r0;
   const O2Float A=cdx*cdx + cdy*cdy - dr*dr;
   const O2Float invA=(fabsf(A)>=1e-6f)?(1.0f/A):0.0f;
   const BOOL extStart=self->_extendStart;
   const BOOL extEnd=self->_extendEnd;
   const O2argb32f *lut=self->_lut32f;
   const O2Float scale=(O2Float)(O2_GRADIENT_LUT_SIZE-1);

   O2Float pdx=p.x - self->_startPoint.x;
   O2Float pdy=p.y - self->_startPoint.y;

   int previous=-1;
   for(int i=0;i<length;i++,pdx+=d.width,pdy+=d.height){
    O2Float t=0.0f;
    int valid=O2RadialSolveT(pdx,pdy,cdx,cdy,r0,dr,A,invA,extStart,extEnd,&t);
    int skip=!valid;
    if(skip!=previous){
     if(previous==-1) previous=skip;
     else return (previous==1)?-i:i;
    }
    if(!skip){
     if(t<=0.0f)
      span[i]=lut[0];
     else if(t>=1.0f)
      span[i]=lut[O2_GRADIENT_LUT_SIZE-1];
     else {
      int idx=(int)(t*scale+0.5f);
      if(idx<0) idx=0;
      else if(idx>=O2_GRADIENT_LUT_SIZE) idx=O2_GRADIENT_LUT_SIZE-1;
      span[i]=lut[idx];
     }
    }
   }
   return (previous==1)?-length:length;
}

-initWithShading:(O2Shading *)shading deviceTransform:(O2AffineTransform)deviceTransform {
   self=[super initWithShading:shading deviceTransform:deviceTransform numberOfSamples:O2_GRADIENT_LUT_SIZE];
   if(self==nil)
    return nil;
   _paint_largb8u_PRE=radial_span_largb8u_PRE;
   _paint_largb32f_PRE=radial_span_largb32f_PRE;
   _startRadius=[shading startRadius];
   _endRadius=[shading endRadius];
   return self;
}

-initWithStartPoint:(O2Point)startPoint
        startRadius:(O2Float)startRadius
           endPoint:(O2Point)endPoint
          endRadius:(O2Float)endRadius
        extendStart:(BOOL)extendStart
          extendEnd:(BOOL)extendEnd
    deviceTransform:(O2AffineTransform)deviceTransform
          stopCount:(size_t)stopCount
      stopLocations:(const O2Float *)locations
         stopColors:(const O2argb32f *)unpremulColors {
   self=[super initWithStartPoint:startPoint
                         endPoint:endPoint
                      extendStart:extendStart
                        extendEnd:extendEnd
                  deviceTransform:deviceTransform
                        stopCount:stopCount
                    stopLocations:locations
                       stopColors:unpremulColors];
   if(self==nil)
    return nil;
   _paint_largb8u_PRE=radial_span_largb8u_PRE;
   _paint_largb32f_PRE=radial_span_largb32f_PRE;
   _startRadius=startRadius;
   _endRadius=endRadius;
   return self;
}

@end
