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
#import <Onyx2D/O2Paint_ramp.h>
#import <Onyx2D/O2Shading.h>
#import <Onyx2D/O2ColorSpace.h>
#import <Onyx2D/O2Function.h>
#include <math.h>
#include <stdlib.h>

@implementation O2Paint_ramp

ONYX2D_STATIC_INLINE void GrayAToRGBA(float *input,float *output){
   output[0]=input[0];
   output[1]=input[0];
   output[2]=input[0];
   output[3]=input[1];
}

ONYX2D_STATIC_INLINE void RGBAToRGBA(float *input,float *output){
   output[0]=input[0];
   output[1]=input[1];
   output[2]=input[2];
   output[3]=input[3];
}

ONYX2D_STATIC_INLINE void CMYKAToRGBA(float *input,float *output){
   float white=1.0f-input[3];
   
   output[0]=(input[0]>white)?0.0f:white-input[0];
   output[1]=(input[1]>white)?0.0f:white-input[1];
   output[2]=(input[2]>white)?0.0f:white-input[2];
   output[3]=input[4];
}

ONYX2D_STATIC_INLINE O2argb8u O2argb8uRoundedFrom32f(O2argb32f c) {
   O2argb8u out;
   out.r=(uint8_t)lrintf(RI_CLAMP(c.r,0.0f,1.0f)*255.0f);
   out.g=(uint8_t)lrintf(RI_CLAMP(c.g,0.0f,1.0f)*255.0f);
   out.b=(uint8_t)lrintf(RI_CLAMP(c.b,0.0f,1.0f)*255.0f);
   out.a=(uint8_t)lrintf(RI_CLAMP(c.a,0.0f,1.0f)*255.0f);
   return out;
}

-initWithShading:(O2Shading *)shading deviceTransform:(O2AffineTransform)deviceTransform numberOfSamples:(int)numberOfSamples {
   O2PaintInitWithTransform(self,O2AffineTransformInvert(deviceTransform));
   
   _startPoint=[shading startPoint];
   _endPoint=[shading endPoint];
   _extendStart=[shading extendStart];
   _extendEnd=[shading extendEnd];
   
   O2Function      *function=[shading function];
   O2ColorSpace    *colorSpace=O2ShadingColorSpace(shading);
   O2ColorSpaceModel colorSpaceType=[colorSpace type];
   size_t           nComp=O2ColorSpaceGetNumberOfComponents(colorSpace);
   float            output[16];
   void           (*outputToRGBA)(float *,float *);
   float            rgba[4];

   if(nComp+1>16){
    [self release];
    return nil;
   }

   switch(colorSpaceType){

    case kO2ColorSpaceModelMonochrome:
     outputToRGBA=GrayAToRGBA;
     break;
     
    case kO2ColorSpaceModelRGB:
     outputToRGBA=RGBAToRGBA;
     break;
     
    case kO2ColorSpaceModelCMYK:
     outputToRGBA=CMYKAToRGBA;
     break;
     
    default:
     NSLog(@"shading can't deal with colorspace %@",colorSpace);
     [self release];
     return nil;
   }

   (void)numberOfSamples;
   _numberOfColorStops=O2_GRADIENT_LUT_SIZE;
   _colorStops=NSZoneMalloc(NULL,_numberOfColorStops*sizeof(GradientStop));
   isOpaque=TRUE;
   
   for(int i=0;i<O2_GRADIENT_LUT_SIZE;i++){
    O2Float t=(O2Float)i/(O2Float)(O2_GRADIENT_LUT_SIZE-1);
    output[nComp]=1.0f;
    O2FunctionEvaluate(function,t,output);
    outputToRGBA(output,rgba);
    
    rgba[0]=RI_CLAMP(rgba[0],0.0f,1.0f);
    rgba[1]=RI_CLAMP(rgba[1],0.0f,1.0f);
    rgba[2]=RI_CLAMP(rgba[2],0.0f,1.0f);
    rgba[3]=RI_CLAMP(rgba[3],0.0f,1.0f);

    if(rgba[3]<1.0f)
     isOpaque=FALSE;
     
    O2argb32f pre=O2argb32fPremultiply(O2argb32fInit(rgba[0],rgba[1],rgba[2],rgba[3]));
    O2argb8u  pre8=O2argb8uRoundedFrom32f(pre);
    _lut32f[i]=pre;
    _lut8u[i]=pre8;
    _colorStops[i].offset=t;
    _colorStops[i].color32f=pre;
    _colorStops[i].color8u=pre8;
   }
   _hasLUT=YES;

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
   O2PaintInitWithTransform(self,O2AffineTransformInvert(deviceTransform));

   _startPoint=startPoint;
   _endPoint=endPoint;
   _extendStart=extendStart;
   _extendEnd=extendEnd;
   _numberOfColorStops=0;
   _colorStops=NULL;
   isOpaque=TRUE;

   if(stopCount==0 || unpremulColors==NULL){
    for(int i=0;i<O2_GRADIENT_LUT_SIZE;i++){
     _lut32f[i]=O2argb32fInit(0,0,0,0);
     _lut8u[i]=(O2argb8u){ .r = 0, .g = 0, .b = 0, .a = 0 };
    }
    isOpaque=FALSE;
    _hasLUT=YES;
    return self;
   }

   for(size_t s=0;s<stopCount;s++){
    if(unpremulColors[s].a < 1.0f - 1e-6f){
     isOpaque=FALSE;
     break;
    }
   }

   /* Precompute 1024-entry LUT by linearly interpolating unpremultiplied RGBA
      between adjacent stops (matching CoreGraphics) and then premultiplying. */
   for(int k=0;k<O2_GRADIENT_LUT_SIZE;k++){
    O2Float t=(O2Float)k/(O2Float)(O2_GRADIENT_LUT_SIZE-1);
    O2argb32f c;

    if(stopCount==1 || t<=locations[0]){
     c=unpremulColors[0];
    } else if(t>=locations[stopCount-1]){
     c=unpremulColors[stopCount-1];
    } else {
     size_t idx=0;
     while(idx+1<stopCount && t>locations[idx+1])
      idx++;
     O2Float t0=locations[idx];
     O2Float t1=locations[idx+1];
     O2Float f=(t1>t0)?((t-t0)/(t1-t0)):0.0f;
     O2Float inv=1.0f-f;
     c.r=unpremulColors[idx].r*inv + unpremulColors[idx+1].r*f;
     c.g=unpremulColors[idx].g*inv + unpremulColors[idx+1].g*f;
     c.b=unpremulColors[idx].b*inv + unpremulColors[idx+1].b*f;
     c.a=unpremulColors[idx].a*inv + unpremulColors[idx+1].a*f;
    }

    c.r=RI_CLAMP(c.r,0.0f,1.0f);
    c.g=RI_CLAMP(c.g,0.0f,1.0f);
    c.b=RI_CLAMP(c.b,0.0f,1.0f);
    c.a=RI_CLAMP(c.a,0.0f,1.0f);

    O2argb32f pre=O2argb32fPremultiply(c);
    _lut32f[k]=pre;
    _lut8u[k]=O2argb8uRoundedFrom32f(pre);
   }
   _hasLUT=YES;

   return self;
}

-(void)dealloc {
   if(_colorStops!=NULL)
    NSZoneFree(NULL,_colorStops);
   
   [super dealloc];
}

ONYX2D_STATIC_INLINE O2argb32f readStopColor(GradientStop *colorRampStops, int i) {
   return colorRampStops[i].color32f;
}

O2argb32f O2PaintIntegrateColorRamp(O2Paint_ramp *self,O2Float gmin, O2Float gmax) { 
   O2argb32f c=O2argb32fInit(0,0,0,0);
   if(self->_colorStops==NULL || self->_numberOfColorStops<2)
    return c;
   if(gmin == 1.0f || gmax == 0.0f)
    return c;

   int i=RI_FLOOR_TO_INT(gmin*(self->_numberOfColorStops-1));
   for(;i<(int)self->_numberOfColorStops-1;i++) {
    if(gmin >= self->_colorStops[i].offset && gmin < self->_colorStops[i+1].offset) {
     O2Float s = self->_colorStops[i].offset;
     O2Float e = self->_colorStops[i+1].offset;
     O2Float g = (e > s) ? ((gmin - s) / (e - s)) : 0.0f;
     O2argb32f sc = readStopColor(self->_colorStops, i);
     O2argb32f ec = readStopColor(self->_colorStops, i+1);
     O2argb32f rc = O2argb32fAdd(O2argb32fMultiplyByFloat(sc, (1.0f-g)),O2argb32fMultiplyByFloat(ec , g));
     c=O2argb32fSubtract(c,O2argb32fMultiplyByFloat(O2argb32fAdd(sc,rc) , 0.5f*(gmin - s)));
     break;
    }
   }

   for(;i<(int)self->_numberOfColorStops-1;i++) {
    O2Float s = self->_colorStops[i].offset;
    O2Float e = self->_colorStops[i+1].offset;
    O2argb32f sc = readStopColor(self->_colorStops, i);
    O2argb32f ec = readStopColor(self->_colorStops, i+1);
    c=O2argb32fAdd(c , O2argb32fMultiplyByFloat(O2argb32fAdd(sc , ec), 0.5f*(e-s)));
    if(gmax >= self->_colorStops[i].offset && gmax < self->_colorStops[i+1].offset) {
     O2Float g = (e > s) ? ((gmax - s) / (e - s)) : 0.0f;
     O2argb32f rc = O2argb32fAdd(O2argb32fMultiplyByFloat(sc , (1.0f-g)),O2argb32fMultiplyByFloat( ec , g));
     c=O2argb32fSubtract(c,O2argb32fMultiplyByFloat(O2argb32fAdd(rc , ec) , 0.5f*(e - gmax)));
     break;
    }
   }

   return c;
}

O2argb32f O2PaintColorRamp(O2Paint_ramp *self,O2Float gradient, O2Float rho,int *skip)  {
   (void)rho;
   if(gradient < 0.0f){
    if(!self->_extendStart){
     *skip=1;
     return O2argb32fInit(0,0,0,0);
    }
    return self->_lut32f[0];
   }
   if(gradient > 1.0f){
    if(!self->_extendEnd){
     *skip=1;
     return O2argb32fInit(0,0,0,0);
    }
    return self->_lut32f[O2_GRADIENT_LUT_SIZE-1];
   }
   int idx=(int)(gradient*(O2Float)(O2_GRADIENT_LUT_SIZE-1)+0.5f);
   if(idx<0) idx=0;
   if(idx>=O2_GRADIENT_LUT_SIZE) idx=O2_GRADIENT_LUT_SIZE-1;
   return self->_lut32f[idx];
}

@end

@implementation O2Paint_conicGradient

ONYX2D_STATIC int conic_span_largb8u_PRE(O2Paint *selfX,int x,int y,O2argb8u *span,int length) {
   O2Paint_conicGradient *self=(O2Paint_conicGradient *)selfX;
   O2Point p=O2PointApplyAffineTransform(O2PointMake((O2Float)x+0.5f,(O2Float)y+0.5f),self->m_surfaceToPaintMatrix);
   O2Size  d=O2SizeApplyAffineTransform(O2SizeMake(1.0f,0.0f),self->m_surfaceToPaintMatrix);
   O2Float px=p.x-self->_center.x;
   O2Float py=p.y-self->_center.y;
   const O2Float invTwoPi=(O2Float)(1.0/(2.0*M_PI));
   const O2Float twoPi=(O2Float)(2.0*M_PI);

   for(int i=0;i<length;i++,px+=d.width,py+=d.height){
    O2Float a=atan2f(py,px)-self->_angle;
    while(a<0.0f) a+=twoPi;
    while(a>=twoPi) a-=twoPi;
    O2Float t=a*invTwoPi;
    int idx=(int)(t*(O2Float)(O2_GRADIENT_LUT_SIZE-1)+0.5f);
    if(idx<0) idx=0;
    if(idx>=O2_GRADIENT_LUT_SIZE) idx=O2_GRADIENT_LUT_SIZE-1;
    span[i]=self->_lut8u[idx];
   }
   return length;
}

ONYX2D_STATIC int conic_span_largb32f_PRE(O2Paint *selfX,int x,int y,O2argb32f *span,int length) {
   O2Paint_conicGradient *self=(O2Paint_conicGradient *)selfX;
   O2Point p=O2PointApplyAffineTransform(O2PointMake((O2Float)x+0.5f,(O2Float)y+0.5f),self->m_surfaceToPaintMatrix);
   O2Size  d=O2SizeApplyAffineTransform(O2SizeMake(1.0f,0.0f),self->m_surfaceToPaintMatrix);
   O2Float px=p.x-self->_center.x;
   O2Float py=p.y-self->_center.y;
   const O2Float invTwoPi=(O2Float)(1.0/(2.0*M_PI));
   const O2Float twoPi=(O2Float)(2.0*M_PI);

   for(int i=0;i<length;i++,px+=d.width,py+=d.height){
    O2Float a=atan2f(py,px)-self->_angle;
    while(a<0.0f) a+=twoPi;
    while(a>=twoPi) a-=twoPi;
    O2Float t=a*invTwoPi;
    int idx=(int)(t*(O2Float)(O2_GRADIENT_LUT_SIZE-1)+0.5f);
    if(idx<0) idx=0;
    if(idx>=O2_GRADIENT_LUT_SIZE) idx=O2_GRADIENT_LUT_SIZE-1;
    span[i]=self->_lut32f[idx];
   }
   return length;
}

-initWithCenter:(O2Point)center
          angle:(O2Float)angle
deviceTransform:(O2AffineTransform)deviceTransform
      stopCount:(size_t)stopCount
  stopLocations:(const O2Float *)locations
     stopColors:(const O2argb32f *)unpremulColors {
   self=[super initWithStartPoint:center
                         endPoint:center
                      extendStart:YES
                        extendEnd:YES
                  deviceTransform:deviceTransform
                        stopCount:stopCount
                    stopLocations:locations
                       stopColors:unpremulColors];
   if(self==nil)
    return nil;

   _center=center;
   _angle=angle;
   _paint_largb8u_PRE=conic_span_largb8u_PRE;
   _paint_largb32f_PRE=conic_span_largb32f_PRE;
   return self;
}

@end
