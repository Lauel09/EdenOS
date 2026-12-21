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
#import <Onyx2D/O2Paint_axialGradient.h>
#import <Onyx2D/O2Shading.h>
#include <math.h>

@implementation O2Paint_axialGradient

ONYX2D_STATIC int linear_span_largb8u_PRE(O2Paint *selfX,int x,int y,O2argb8u *span,int length) {
   O2Paint_axialGradient *self=(O2Paint_axialGradient *)selfX;
   if(length<=0)
    return 0;

   if(self->_oou==0.0f){
    /* Degenerate zero-length gradient: nothing drawn unless extending. */
    if(!self->_extendStart && !self->_extendEnd)
     return -length;
    O2argb8u c=self->_extendEnd ? self->_lut8u[O2_GRADIENT_LUT_SIZE-1] : self->_lut8u[0];
    for(int i=0;i<length;i++)
     span[i]=c;
    return length;
   }

   O2Point p=O2PointApplyAffineTransform(O2PointMake((O2Float)x+0.5f,(O2Float)y+0.5f),self->m_surfaceToPaintMatrix);
   O2Size  d=O2SizeApplyAffineTransform(O2SizeMake(1.0f,0.0f),self->m_surfaceToPaintMatrix);
   O2Float px=p.x-self->_startPoint.x;
   O2Float py=p.y-self->_startPoint.y;

   O2Float t=(px*self->_u.x + py*self->_u.y)*self->_oou;
   O2Float dt=(d.width*self->_u.x + d.height*self->_u.y)*self->_oou;
   const O2argb8u *lut=self->_lut8u;
   const BOOL extStart=self->_extendStart;
   const BOOL extEnd=self->_extendEnd;
   const O2Float scale=(O2Float)(O2_GRADIENT_LUT_SIZE-1);

   int previous=-1;
   for(int i=0;i<length;i++,t+=dt){
    int skip=0;
    O2argb8u value;

    if(t<0.0f){
     if(!extStart)
      skip=1;
     else
      value=lut[0];
    } else if(t>1.0f){
     if(!extEnd)
      skip=1;
     else
      value=lut[O2_GRADIENT_LUT_SIZE-1];
    } else {
     int idx=(int)(t*scale+0.5f);
     if(idx<0) idx=0;
     else if(idx>=O2_GRADIENT_LUT_SIZE) idx=O2_GRADIENT_LUT_SIZE-1;
     value=lut[idx];
    }

    if(skip!=previous){
     if(previous==-1)
      previous=skip;
     else
      return (previous==1)?-i:i;
    }

    if(!skip)
     span[i]=value;
   }
   return (previous==1)?-length:length;
}

ONYX2D_STATIC int linear_span_largb32f_PRE(O2Paint *selfX,int x,int y,O2argb32f *span,int length) {
   O2Paint_axialGradient *self=(O2Paint_axialGradient *)selfX;
   if(length<=0)
    return 0;

   if(self->_oou==0.0f){
    if(!self->_extendStart && !self->_extendEnd)
     return -length;
    O2argb32f c=self->_extendEnd ? self->_lut32f[O2_GRADIENT_LUT_SIZE-1] : self->_lut32f[0];
    for(int i=0;i<length;i++)
     span[i]=c;
    return length;
   }

   O2Point p=O2PointApplyAffineTransform(O2PointMake((O2Float)x+0.5f,(O2Float)y+0.5f),self->m_surfaceToPaintMatrix);
   O2Size  d=O2SizeApplyAffineTransform(O2SizeMake(1.0f,0.0f),self->m_surfaceToPaintMatrix);
   O2Float px=p.x-self->_startPoint.x;
   O2Float py=p.y-self->_startPoint.y;

   O2Float t=(px*self->_u.x + py*self->_u.y)*self->_oou;
   O2Float dt=(d.width*self->_u.x + d.height*self->_u.y)*self->_oou;
   const O2argb32f *lut=self->_lut32f;
   const BOOL extStart=self->_extendStart;
   const BOOL extEnd=self->_extendEnd;
   const O2Float scale=(O2Float)(O2_GRADIENT_LUT_SIZE-1);

   int previous=-1;
   for(int i=0;i<length;i++,t+=dt){
    int skip=0;
    O2argb32f value;

    if(t<0.0f){
     if(!extStart)
      skip=1;
     else
      value=lut[0];
    } else if(t>1.0f){
     if(!extEnd)
      skip=1;
     else
      value=lut[O2_GRADIENT_LUT_SIZE-1];
    } else {
     int idx=(int)(t*scale+0.5f);
     if(idx<0) idx=0;
     else if(idx>=O2_GRADIENT_LUT_SIZE) idx=O2_GRADIENT_LUT_SIZE-1;
     value=lut[idx];
    }

    if(skip!=previous){
     if(previous==-1)
      previous=skip;
     else
      return (previous==1)?-i:i;
    }

    if(!skip)
     span[i]=value;
   }
   return (previous==1)?-length:length;
}

-(void)_initAxialGeometry {
   _paint_largb8u_PRE=linear_span_largb8u_PRE;
   _paint_largb32f_PRE=linear_span_largb32f_PRE;
   _u=Vector2Subtract(_endPoint,_startPoint);
   O2Float usq=Vector2Dot(_u,_u);

   if(usq<=1e-12f){
    _oou=0.0f;
    _rho=0.0f;
   } else {
    _oou=1.0f/usq;
    O2Float dgdx=_oou*_u.x*self->m_surfaceToPaintMatrix.a + _oou*_u.y*self->m_surfaceToPaintMatrix.b;
    O2Float dgdy=_oou*_u.x*self->m_surfaceToPaintMatrix.c + _oou*_u.y*self->m_surfaceToPaintMatrix.d;
    _rho=(O2Float)sqrtf(dgdx*dgdx+dgdy*dgdy);
   }
}

-initWithShading:(O2Shading *)shading deviceTransform:(O2AffineTransform)deviceTransform {
   self=[super initWithShading:shading deviceTransform:deviceTransform numberOfSamples:O2_GRADIENT_LUT_SIZE];
   if(self==nil)
    return nil;
   [self _initAxialGeometry];
   return self;
}

-initWithStartPoint:(O2Point)startPoint
           endPoint:(O2Point)endPoint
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
   [self _initAxialGeometry];
   return self;
}

@end
