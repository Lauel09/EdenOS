/*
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
 */
#include <sys/param.h>
#import <Onyx2D/O2Context_builtin.h>
#import <Onyx2D/O2MutablePath.h>
#import <Onyx2D/O2Image.h>
#import <Onyx2D/O2Color.h>
#import <Onyx2D/O2Surface.h>
#import <Onyx2D/O2Exceptions.h>
#import <Onyx2D/O2GraphicsState.h>
#import <Onyx2D/O2Font.h>
#import <Onyx2D/O2Font_freetype.h>
#ifdef FREETYPE_PRESENT
#include <pthread.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include FT_OUTLINE_H
#endif
#import "VGPath.h"
#import <Onyx2D/O2Paint_image.h>
#import <Onyx2D/O2Paint_color.h>
#import <Onyx2D/O2Paint_axialGradient.h>
#import <Onyx2D/O2Paint_radialGradient.h>
#import <Onyx2D/O2Paint_pattern.h>
#import "O2ClipState.h"
#import "O2ClipPhase.h"
#import <Onyx2D/O2Shading.h>

#define MAX_SAMPLES     COVERAGE_MULTIPLIER

void O2DContextClipAndFillEdges(O2Context_builtin *self,int fillRuleMask);

@implementation O2Context_builtin

+(BOOL)canInitBitmap {
   return YES;
}

+(BOOL)canInitBackingWithContext:(O2Context *)context deviceDictionary:(NSDictionary *)deviceDictionary {
   NSString *name=[deviceDictionary objectForKey:@"CGContext"];

   if(name==nil)
    return YES;
    
   return [name isEqual:@"Onyx"];
}

-(void)reallocateForSurface {
   size_t width=O2ImageGetWidth(_surface);
   
   if(self->_winding!=NULL)
    free(self->_winding);
    // +1 is so we can modify the the next winding value without a bounds check
    self->_winding=calloc((width*MAX_SAMPLES)+1,sizeof(int));
   if(self->_increase!=NULL)
    free(self->_increase);
    self->_increase=malloc(width*sizeof(int));
    int i;
    for(i=0;i<width;i++)
     self->_increase[i]=INT_MAX;
}


-initWithSurface:(O2Surface *)surface flipped:(BOOL)flipped {
   [super initWithSurface:surface flipped:flipped];
        
   _clipContext=nil;
   
   O2PaintRef paint=[[O2Paint_color alloc] initWithGray:0 alpha:1 surfaceToPaintTransform:O2AffineTransformIdentity];

   O2ContextSetupPaintAndBlendMode(self,paint,kO2BlendModeNormal);

   O2PaintRelease(paint);
   
   _vpwidth=self->_vpheight=0;
   
   _edgeCount=0;
   _edgeCapacity=256;
   _edges=NSZoneMalloc(NULL,self->_edgeCapacity*sizeof(Edge *));
   _sortCache=NSZoneMalloc(NULL,(self->_edgeCapacity/2 + 1)*sizeof(Edge *));
   
   sampleSizeShift=0;
   numSamples=0;
   samplesWeight=0;
   samplesX=NSZoneMalloc(NULL,MAX_SAMPLES*sizeof(O2Float));

   O2RasterizerSetViewport(self,0,0,O2ImageGetWidth(_surface),O2ImageGetHeight(_surface));
   [self reallocateForSurface];
   return self;
}

-initWithSize:(O2Size)size context:(O2Context *)context {
   O2Surface *surface=[context createSurfaceWithWidth:size.width height:size.height];
   
   if(surface==nil){
    [self dealloc];
    return nil;
   }
   
   [self initWithSurface:surface flipped:NO];
   
   [surface release];
   
   return self;
}

-(void)dealloc {
   [_clipContext release];
   [_paint release];
   
   if(_edges!=NULL){
    int i;
    for(i=0;i<_edgeCount;i++)
     NSZoneFree(NULL,_edges[i]);

    NSZoneFree(NULL,_edges);
   }
   if(_sortCache!=NULL)
    NSZoneFree(NULL,_sortCache);

   if(_winding!=NULL) 
    free(_winding);
   if(_increase!=NULL)
    free(_increase);
   if(samplesX!=NULL)
    NSZoneFree(NULL,samplesX);
   
   [super dealloc];
}

-(O2Surface *)surface {
   return _surface;
}

-(void)setWidth:(size_t)width height:(size_t)height reallocateOnlyIfRequired:(BOOL)roir {
   [_surface setWidth:width height:height reallocateOnlyIfRequired:roir];
   [self reallocateForSurface];
   O2RasterizerSetViewport(self,0,0,O2ImageGetWidth(_surface),O2ImageGetHeight(_surface));
   O2AffineTransform flip={1,0,0,-1,0,O2ImageGetHeight(_surface)};
   O2GStateSetDeviceSpaceCTM(O2ContextCurrentGState(self),flip);
}

-(O2Surface *)createSurfaceWithWidth:(size_t)width height:(size_t)height {
  return [[[self surfaceClass] alloc] initWithBytes:NULL width:width height:height bitsPerComponent:O2ImageGetBitsPerComponent(_surface) bytesPerRow:0 colorSpace:O2ImageGetColorSpace(_surface) bitmapInfo:O2ImageGetBitmapInfo(_surface)];
}

-(O2Size)size {
   return O2SizeMake(O2ImageGetWidth(_surface),O2ImageGetHeight(_surface));
}

-(BOOL)supportsGlobalAlpha {
   return YES;
}

-(void)beginTransparencyLayerWithInfo:(NSDictionary *)unused {
   O2LayerRef layer=O2LayerCreateWithContext(self,[self size],unused);
   
   [self->_layerStack addObject:layer];
   O2LayerRelease(layer);
   O2ContextSaveGState(self);
	
	/**
	 * From Cocoa doc :
	 * graphics state parameters remain unchanged except for alpha (which is set to 1), shadow (which is turned off), blend mode (which is set to normal), 
	 * and other parameters that affect the final composite.
	 */
	O2GStateSetBlendMode(O2ContextCurrentGState(self), kO2BlendModeNormal);
	[O2ContextCurrentGState(self) setShadowOffset:O2SizeZero blur:0. color:nil];
	O2GStateSetAlpha(O2ContextCurrentGState(self), 1.);
}

-(void)beginTransparencyLayerWithRect:(O2Rect)rect info:(NSDictionary *)unused {
   [self beginTransparencyLayerWithInfo:unused];
   O2LayerSetBounds([self->_layerStack lastObject],rect);
   O2ContextClipToRect(self,rect);
}

/* Hard shadow (blur 0): tint the layer by the shadow colour and let the
   caller draw it at the offset.  The host draws a sharp shadow here (F67
   probe), not a Gaussian one. */
static void O2CompositeHardShadow(O2Surface *dst,O2Surface *src,O2ColorRef color) {
   size_t width=O2ImageGetWidth(src),height=O2ImageGetHeight(src);
   size_t count=O2ColorGetNumberOfComponents(color);
   const float *components=O2ColorGetComponents(color);
   O2Float r=0,g=0,b=0,a=1;

   if(count==2) { r=g=b=components[0]; a=components[1]; }
   else if(count>=4) { r=components[0]; g=components[1]; b=components[2]; a=components[3]; }

   O2argb32f *row=NSZoneMalloc(NULL,sizeof(O2argb32f)*width);
   size_t y,x;

   for(y=0;y<height;y++) {
    O2Image_read_argb32f(src,0,y,row,width);
    for(x=0;x<width;x++) {
     row[x].a=row[x].a*a;
     row[x].r=r*row[x].a;
     row[x].g=g*row[x].a;
     row[x].b=b*row[x].a;
    }
    O2SurfaceWriteSpan_largb32f_PRE(dst,0,y,row,width);
   }
   NSZoneFree(NULL,row);
}

-(void)endTransparencyLayer {
   if([self->_layerStack count]==0)
    return;

   O2LayerRef layer=O2LayerRetain([self->_layerStack lastObject]);

   O2ContextRestoreGState(self);
   [self->_layerStack removeLastObject];

   O2Size size=[self size];
   O2GState *shadowState=O2ContextCurrentGState(self);

   if (shadowState->_shadowKernel) {
    O2Surface *shadow=[self createSurfaceWithWidth:O2ImageGetWidth(_surface) height:O2ImageGetHeight(_surface)];
    O2Size shadowOffset=shadowState->_shadowOffset;
    O2GaussianKernelRef kernel=O2GaussianKernelRetain((O2GaussianKernelRef)shadowState->_shadowKernel);
    O2ColorRef shadowColor=O2ColorRetain(shadowState->_shadowColor);

    O2ContextSaveGState(self);
    [O2ContextCurrentGState(self) setShadowOffset:O2SizeZero blur:0. color:nil];
    O2SurfaceGaussianBlur(shadow,O2LayerGetSurface(layer),kernel,shadowColor);
    O2ContextDrawImage(self,O2RectMake(shadowOffset.width,shadowOffset.height,size.width,size.height),shadow);
    O2ContextRestoreGState(self);
    O2GaussianKernelRelease(kernel);
    O2ColorRelease(shadowColor);
   }
   else if (shadowState->_shadowColor) {
    O2Surface *shadow=[self createSurfaceWithWidth:O2ImageGetWidth(_surface) height:O2ImageGetHeight(_surface)];
    O2Size shadowOffset=shadowState->_shadowOffset;
    O2ColorRef shadowColor=O2ColorRetain(shadowState->_shadowColor);

    O2ContextSaveGState(self);
    [O2ContextCurrentGState(self) setShadowOffset:O2SizeZero blur:0. color:nil];
    O2CompositeHardShadow(shadow,O2LayerGetSurface(layer),shadowColor);
    O2ContextDrawImage(self,O2RectMake(shadowOffset.width,shadowOffset.height,size.width,size.height),shadow);
    O2ContextRestoreGState(self);
    O2ColorRelease(shadowColor);
   }

   O2ContextSaveGState(self);
   if(O2LayerHasBounds(layer))
    O2ContextClipToRect(self,O2LayerGetBounds(layer));
   O2ContextDrawLayerInRect(self,O2RectMake(0,0,size.width,size.height),layer);
   O2ContextRestoreGState(self);
   O2LayerRelease(layer);
}

void O2ContextDeviceClipReset_builtin(O2Context_builtin *self){
   O2RasterizerSetViewport(self,0,0,O2ImageGetWidth(self->_surface),O2ImageGetHeight(self->_surface));
}

ONYX2D_STATIC void O2ContextClipViewportToPath(O2Context_builtin *self,O2Path *path) {
   O2Rect viewport=O2RectMake(self->_vpx,self->_vpy,self->_vpwidth,self->_vpheight);
   O2Rect rect=O2PathGetBoundingBox(path);
    
   rect=O2RectIntegral(rect);
    
   viewport=O2RectIntersection(viewport,rect);

   self->_vpx=viewport.origin.x;
   self->_vpy=viewport.origin.y;
   self->_vpwidth=viewport.size.width;
   self->_vpheight=viewport.size.height;
}

void O2ContextDeviceClipToNonZeroPath_builtin(O2Context_builtin *self,O2Path *path){
   O2ContextClipViewportToPath(self,path);
}

void O2ContextDeviceClipToEvenOddPath_builtin(O2Context_builtin *self,O2Path *path){
   O2ContextClipViewportToPath(self,path);
}

static uint8_t O2SampleMaskGray(O2Image *image,int x,int y) {
   uint8_t value=0;
   int width=(int)O2ImageGetWidth(image),height=(int)O2ImageGetHeight(image);

   if(width<=0 || height<=0)
    return 0;
   if(x<0) x=0;
   if(y<0) y=0;
   if(x>=width) x=width-1;
   if(y>=height) y=height-1;
   if(image->_read_a8u!=NULL)
    image->_read_a8u(image,x,y,&value,1);
   else
    O2Image_read_a8u_src_argb8u(image,x,y,&value,1);
   return value;
}

static void O2RenderClipMaskSurface(O2Surface *surface,O2Image *mask,O2Rect rect,O2AffineTransform transform) {
   size_t width=O2ImageGetWidth(surface),height=O2ImageGetHeight(surface);
   int imageWidth=(int)O2ImageGetWidth(mask),imageHeight=(int)O2ImageGetHeight(mask);
   O2AffineTransform inverse=O2AffineTransformInvert(transform);
   O2argb8u *row=__builtin_alloca(width*sizeof(O2argb8u));
   size_t x,y;

   if(imageWidth<=0 || imageHeight<=0 || rect.size.width<=0 || rect.size.height<=0)
    return;

   for(y=0;y<height;y++){
    for(x=0;x<width;x++){
     O2Point userPoint=O2PointApplyAffineTransform(O2PointMake((O2Float)x+0.5f,(O2Float)y+0.5f),inverse);
     double fx,fy;
     int x0,y0;
     double tx,ty,top,bottom,value;
     uint8_t gray;

     if(userPoint.x<(double)rect.origin.x || userPoint.x>=(double)(rect.origin.x+rect.size.width) ||
        userPoint.y<(double)rect.origin.y || userPoint.y>=(double)(rect.origin.y+rect.size.height)){
      row[x].a=0; row[x].r=0; row[x].g=0; row[x].b=0;
      continue;
     }
     fx=((double)userPoint.x-(double)rect.origin.x)/(double)rect.size.width*(double)imageWidth-0.5;
     fy=(double)imageHeight-1.0-(((double)userPoint.y-(double)rect.origin.y)/(double)rect.size.height*(double)imageHeight-0.5);
     x0=(int)floor(fx);y0=(int)floor(fy);
     tx=fx-(double)x0;ty=fy-(double)y0;
     top=(double)O2SampleMaskGray(mask,x0,y0)*(1.0-tx)+(double)O2SampleMaskGray(mask,x0+1,y0)*tx;
     bottom=(double)O2SampleMaskGray(mask,x0,y0+1)*(1.0-tx)+(double)O2SampleMaskGray(mask,x0+1,y0+1)*tx;
     value=top*(1.0-ty)+bottom*ty;
     gray=(uint8_t)(value+0.5);

     row[x].a=gray; row[x].r=gray; row[x].g=gray; row[x].b=gray;
    }
    O2SurfaceWriteSpan_argb8u_PRE(surface,0,(int)y,row,(int)width);
   }
}

-(void)clipToState:(O2ClipState *)clipState {
   O2GState *gState=O2ContextCurrentGState(self);
   NSArray *phases=[O2GStateClipState(gState) clipPhases];
   int      i,count=[phases count];

   O2ContextDeviceClipReset_builtin(self);

   for(i=0;i<count;i++){
    O2ClipPhase *phase=[phases objectAtIndex:i];
    O2Path       *path;

    switch(O2ClipPhasePhaseType(phase)){

     case O2ClipPhaseNonZeroPath:;
      path=O2ClipPhaseObject(phase);
   O2ContextDeviceClipToNonZeroPath_builtin(self,path);
      break;

     case O2ClipPhaseEOPath:;
      path=O2ClipPhaseObject(phase);
   O2ContextDeviceClipToEvenOddPath_builtin(self,path);
      break;

     case O2ClipPhaseMask:
      break;
}

   }

   [_clipContext release];
   _clipContext=nil;
   if(count>0){
    O2Surface *maskSurface=[self createSurfaceWithWidth:O2ImageGetWidth(_surface) height:O2ImageGetHeight(_surface)];
    size_t mw=O2ImageGetWidth(_surface), mh=O2ImageGetHeight(_surface);

    _clipContext=[[O2Context_builtin alloc] initWithSurface:maskSurface flipped:YES];
    [maskSurface release];
    for(i=0;i<count;i++){
     O2ClipPhase *phase=[phases objectAtIndex:i];

     if(O2ClipPhasePhaseType(phase)==O2ClipPhaseMask){
      O2Surface *phaseSurface=[self createSurfaceWithWidth:mw height:mh];
      O2argb8u *phBuf=__builtin_alloca(mw*sizeof(O2argb8u));
      O2argb8u *outBuf=__builtin_alloca(mw*sizeof(O2argb8u));
      size_t x,y;

      O2RenderClipMaskSurface(phaseSurface,(O2Image *)O2ClipPhaseObject(phase),O2ClipPhaseRect(phase),O2ClipPhaseTransform(phase));
      for(y=0;y<mh;y++){
       O2argb8u *ph=phaseSurface->_read_argb8u(phaseSurface,0,(int)y,phBuf,(int)mw);
       O2argb8u *msk=maskSurface->_read_argb8u(maskSurface,0,(int)y,outBuf,(int)mw);

       if(ph==NULL) ph=phBuf;
       if(msk==NULL) msk=outBuf;
       for(x=0;x<mw;x++){
        unsigned a=(i==0)?(unsigned)ph[x].a:(unsigned)((unsigned)msk[x].a*ph[x].a/255);

        outBuf[x].a=a; outBuf[x].r=a; outBuf[x].g=a; outBuf[x].b=a;
       }
       O2SurfaceWriteSpan_argb8u_PRE(maskSurface,0,(int)y,outBuf,(int)mw);
      }
      [phaseSurface release];
      continue;
     }

     O2Context_builtin *targetCtx=_clipContext;
     O2Surface *targetSurface=maskSurface;

     if(i>0){
      O2Surface *phaseSurface=[self createSurfaceWithWidth:mw height:mh];

      targetCtx=[[O2Context_builtin alloc] initWithSurface:phaseSurface flipped:YES];
      [phaseSurface release];
      targetSurface=phaseSurface;
     }
     O2ContextSetShouldAntialias(targetCtx,O2ContextCurrentGState(self)->_shouldAntialias);
     O2ContextSetRGBFillColor(targetCtx,1,1,1,1);
     O2ContextSetBlendMode(targetCtx,kO2BlendModeNormal);
     O2ContextAddPath(targetCtx,O2ClipPhaseObject(phase));
     if(O2ClipPhasePhaseType(phase)==O2ClipPhaseEOPath)
      O2ContextEOFillPath(targetCtx);
     else
      O2ContextFillPath(targetCtx);
     if(i>0){
      size_t x,y;
      O2argb8u *mskBuf=__builtin_alloca(mw*sizeof(O2argb8u));
      O2argb8u *phBuf=__builtin_alloca(mw*sizeof(O2argb8u));
      O2argb8u *outBuf=__builtin_alloca(mw*sizeof(O2argb8u));

      for(y=0;y<mh;y++){
       O2argb8u *msk=maskSurface->_read_argb8u(maskSurface,0,y,mskBuf,mw);
       O2argb8u *ph=targetSurface->_read_argb8u(targetSurface,0,y,phBuf,mw);

       if(msk==NULL) msk=mskBuf;
       if(ph==NULL) ph=phBuf;
       for(x=0;x<mw;x++){
        unsigned a=(unsigned)((unsigned)msk[x].a*ph[x].a/255);

        outBuf[x].a=a; outBuf[x].r=a; outBuf[x].g=a; outBuf[x].b=a;
       }
       O2SurfaceWriteSpan_argb8u_PRE(maskSurface,0,y,outBuf,mw);
      }
      [targetCtx release];
     }
    }
   }
}

ONYX2D_STATIC O2Paint *paintFromColor(O2Context_builtin *self,O2ColorRef color,O2AffineTransform surfaceToPaintMatrix){
   O2Paint      *result=nil;
   O2PatternRef pattern=O2ColorGetPattern(color);
   
   if(pattern!=NULL){
    O2GState        *gState=O2ContextCurrentGState(self);
    O2Size           size=[pattern bounds].size;
    O2Surface       *surface=[self createSurfaceWithWidth:size.width height:size.height];
    O2BitmapContext *context=[[object_getClass(self) alloc] initWithSurface:surface flipped:NO];

    O2ContextClearRect(context,O2RectMake(0,0,size.width,size.height));
// do save/restore? probably pointless
    if(![pattern isColored]){
     O2ColorSpaceRef base=[O2ColorGetColorSpace(color) baseColorSpace];

     if(base!=NULL){
      O2ColorRef baseColor=O2ColorCreate(base,O2ColorGetComponents(color));

      O2ContextSetFillColorWithColor(context,baseColor);
      O2ColorRelease(baseColor);
     }
    }
    [pattern drawInContext:context];
    
    result=[[O2Paint_pattern alloc] initWithImage:surface surfaceToPaintTransform:surfaceToPaintMatrix phase:O2GStatePatternPhase(gState)];
    
    O2ContextRelease(context);
    [surface release];
   }
   else {
    size_t    count=O2ColorGetNumberOfComponents(color);
    const float *components=O2ColorGetComponents(color);
    O2ColorSpaceRef surfaceSpace=O2ImageGetColorSpace([(O2BitmapContext *)self surface]);
    O2Float   converted[8];

    if(O2ColorSpaceConvertComponents(O2ColorGetColorSpace(color),components,count,surfaceSpace,converted,8)){
     BOOL hasAlpha=count>O2ColorSpaceGetNumberOfComponents(O2ColorGetColorSpace(color));

     components=converted;
     count=O2ColorSpaceGetNumberOfComponents(surfaceSpace)+(hasAlpha?1:0);
    }

    if(count==2)
     result=[[O2Paint_color alloc] initWithGray:components[0]  alpha:components[1] surfaceToPaintTransform:surfaceToPaintMatrix];
    else if(count==5 && (O2ColorSpaceGetModel(surfaceSpace)==kO2ColorSpaceModelCMYK ||
                         O2ColorSpaceGetModel(O2ColorGetColorSpace(color))==kO2ColorSpaceModelCMYK))
     /* CMYK components reach the RGB paint pipeline as (1-c)(1-k) etc.;
        the CMYK surface writer converts back (host profile conversion
        differs in detail, F86 var lines). */
     result=[[O2Paint_color alloc] initWithRed:(1-components[0])*(1-components[3]) green:(1-components[1])*(1-components[3]) blue:(1-components[2])*(1-components[3]) alpha:components[4] surfaceToPaintTransform:surfaceToPaintMatrix];
    else if(count==4)
     result=[[O2Paint_color alloc] initWithRed:components[0] green:components[1] blue:components[2] alpha:components[3] surfaceToPaintTransform:surfaceToPaintMatrix];
    else
     result=[[O2Paint_color alloc] initWithGray:0 alpha:1 surfaceToPaintTransform:surfaceToPaintMatrix];
   }
    
   return result;
   }

-(void)drawPath:(O2PathDrawingMode)drawingMode {
   O2GState *gState=O2ContextCurrentGState(self);
   
   O2RasterizerSetShouldAntialias(self,gState->_shouldAntialias,gState->_antialiasingQuality);

/* Path construction is affected by the CTM, and the stroke pen is affected by the CTM , this means path points and the stroke can be affected by different transforms as the CTM can change during path construction and before stroking. For example, creation of transformed shapes which are drawn using an untransformed pen. The current tesselator expects everything to be in user coordinates and it tesselates from there into device space, but the path points are already in base coordinates. So, path points are brought from base coordinates into the active coordinate space using an inverted transform and then everything is tesselated using the CTM into device space.  */
 
   O2AffineTransform userToSurfaceMatrix=gState->_deviceSpaceTransform;

   O2PathApplyTransform(_path,O2AffineTransformInvert(gState->_userSpaceTransform));
   VGPath *vgPath=[[VGPath alloc] initWithKGPath:_path];

   if(drawingMode!=kO2PathStroke){
    O2AffineTransform surfaceToPaintMatrix =userToSurfaceMatrix;//context->m_pathUserToSurface * context->m_fillPaintToUser;
    
    surfaceToPaintMatrix=O2AffineTransformInvert(surfaceToPaintMatrix);

    O2Paint *paint=paintFromColor(self,gState->_fillColor,surfaceToPaintMatrix);

    O2ContextSetupPaintAndBlendMode(self,paint,gState->_blendMode);
    O2PaintRelease(paint);
    
     VGPathFill(vgPath,userToSurfaceMatrix,self);
                
     VGFillRuleMask fillRule=(drawingMode==kO2PathFill || drawingMode==kO2PathFillStroke)?VG_NON_ZERO:VG_EVEN_ODD;
                
     O2DContextClipAndFillEdges(self,fillRule);
   }

   if(drawingMode>=kO2PathStroke){
    if(gState->_lineWidth > 0.0f){
     O2AffineTransform surfaceToPaintMatrix=userToSurfaceMatrix;// = context->m_pathUserToSurface * context->m_strokePaintToUser;

     surfaceToPaintMatrix=O2AffineTransformInvert(surfaceToPaintMatrix);

     O2Paint *paint=paintFromColor(self,gState->_strokeColor,surfaceToPaintMatrix);
     O2ContextSetupPaintAndBlendMode(self,paint,gState->_blendMode);
     O2PaintRelease(paint);
     
      O2RasterizerClear(self);
                                 
      VGPathStroke(vgPath,userToSurfaceMatrix, self, gState->_dashLengths,gState->_dashLengthsCount, gState->_dashPhase, YES /* context->m_strokeDashPhaseReset ? YES : NO*/,
        gState->_lineWidth, gState->_lineCap,  gState->_lineJoin, RI_MAX(gState->_miterLimit, 1.0f));

      O2DContextClipAndFillEdges(self,VG_NON_ZERO);
    }
   }

   O2ContextSetPaint(self,nil);
   [vgPath release];
   O2RasterizerClear(self);
   O2PathReset(_path);
}

#ifdef FREETYPE_PRESENT
typedef struct {
   O2Context_builtin *context;
   O2AffineTransform   transform;
   O2Point             current;
} O2GlyphOutline;

static O2Point O2GlyphOutlinePoint(O2GlyphOutline *info,const FT_Vector *vector) {
   O2Point point=O2PointMake(vector->x/64.0,vector->y/64.0);

   return O2PointApplyAffineTransform(point,info->transform);
}

static int O2GlyphOutlineMoveTo(const FT_Vector *to,void *info) {
   O2GlyphOutline *outline=info;
   O2Point         point=O2GlyphOutlinePoint(outline,to);

   outline->current=O2PointMake(to->x/64.0,to->y/64.0);
   O2ContextMoveToPoint(outline->context,point.x,point.y);
   return 0;
}

static int O2GlyphOutlineLineTo(const FT_Vector *to,void *info) {
   O2GlyphOutline *outline=info;
   O2Point         point=O2GlyphOutlinePoint(outline,to);

   outline->current=O2PointMake(to->x/64.0,to->y/64.0);
   O2ContextAddLineToPoint(outline->context,point.x,point.y);
   return 0;
}

static int O2GlyphOutlineConicTo(const FT_Vector *control,const FT_Vector *to,void *info) {
   O2GlyphOutline *outline=info;
   O2Point         start=outline->current;
   O2Point         quadControl=O2PointMake(control->x/64.0,control->y/64.0);
   O2Point         end=O2PointMake(to->x/64.0,to->y/64.0);
   O2Point         control1=O2PointMake(start.x+(quadControl.x-start.x)*2.0/3.0,start.y+(quadControl.y-start.y)*2.0/3.0);
   O2Point         control2=O2PointMake(end.x+(quadControl.x-end.x)*2.0/3.0,end.y+(quadControl.y-end.y)*2.0/3.0);
   O2Point         p1=O2PointApplyAffineTransform(control1,outline->transform);
   O2Point         p2=O2PointApplyAffineTransform(control2,outline->transform);
   O2Point         p3=O2PointApplyAffineTransform(end,outline->transform);

   outline->current=end;
   O2ContextAddCurveToPoint(outline->context,p1.x,p1.y,p2.x,p2.y,p3.x,p3.y);
   return 0;
}

static int O2GlyphOutlineCubicTo(const FT_Vector *control1,const FT_Vector *control2,const FT_Vector *to,void *info) {
   O2GlyphOutline *outline=info;
   O2Point         p1=O2GlyphOutlinePoint(outline,control1);
   O2Point         p2=O2GlyphOutlinePoint(outline,control2);
   O2Point         p3=O2GlyphOutlinePoint(outline,to);

   outline->current=O2PointMake(to->x/64.0,to->y/64.0);
   O2ContextAddCurveToPoint(outline->context,p1.x,p1.y,p2.x,p2.y,p3.x,p3.y);
   return 0;
}

static const FT_Outline_Funcs O2GlyphOutlineFuncs={
   O2GlyphOutlineMoveTo,
   O2GlyphOutlineLineTo,
   O2GlyphOutlineConicTo,
   O2GlyphOutlineCubicTo,
   0,0
};
/* Native HiDPI FreeType glyph cache (4-phase 1/4-px horizontal subpixel
   positioning), linear-light sRGB gamma blending, Dark Mode stem darkening,
   and BGRA color emoji blitting. */
#define O2_GLYPH_CACHE_SIZE 512

typedef struct {
   FT_Face  face;
   O2Glyph  glyph;
   int32_t  sizeX26_6;
   int32_t  sizeY26_6;
   uint8_t  phase;
   uint8_t  pixelMode;
   uint8_t  inUse;
   int      width;
   int      rows;
   int      pitch;
   int      left;
   int      top;
   uint8_t *buffer;
   size_t   bufferCap;
   uint64_t lru;
} O2CachedGlyph;

static pthread_mutex_t gO2GlyphCacheLock = PTHREAD_MUTEX_INITIALIZER;
static O2CachedGlyph   gO2GlyphCache[O2_GLYPH_CACHE_SIZE];
static uint64_t        gO2GlyphCacheClock = 1;

static pthread_once_t  gO2GammaOnce = PTHREAD_ONCE_INIT;
static float           gO2SrgbToLin[256];
static uint8_t         gO2LinToSrgb[4096];

static void O2InitGammaTables(void) {
   int i;
   for(i=0;i<256;i++){
    float c=i/255.0f;
    gO2SrgbToLin[i]=(c<=0.04045f)?(c/12.92f):powf((c+0.055f)/1.055f,2.4f);
   }
   for(i=0;i<4096;i++){
    float v=i/4095.0f;
    float s=(v<=0.0031308f)?(v*12.92f):(1.055f*powf(v,1.0f/2.4f)-0.055f);
    int q=(int)lrintf(s*255.0f);
    if(q<0) q=0;
    if(q>255) q=255;
    gO2LinToSrgb[i]=(uint8_t)q;
   }
}

static inline uint8_t O2LinearToSrgb8(float v) {
   if(v<=0.0f) return 0;
   if(v>=1.0f) return 255;
   int idx=(int)(v*4095.0f+0.5f);
   if(idx<0) idx=0;
   if(idx>4095) idx=4095;
   return gO2LinToSrgb[idx];
}

void O2GlyphCacheInvalidateFace(FT_Face face) {
   int i;
   pthread_mutex_lock(&gO2GlyphCacheLock);
   for(i=0;i<O2_GLYPH_CACHE_SIZE;i++){
    if(gO2GlyphCache[i].inUse && gO2GlyphCache[i].face==face)
     gO2GlyphCache[i].inUse=0;
   }
   pthread_mutex_unlock(&gO2GlyphCacheLock);
}

static O2CachedGlyph *O2GlyphCacheLookupOrRender(FT_Face face,O2Glyph glyph,int32_t sizeX26_6,int32_t sizeY26_6,uint8_t phase) {
   int i,victim=0;
   uint64_t oldest=UINT64_MAX;
   O2CachedGlyph *entry;
   FT_Error err;
   FT_Vector delta;

   for(i=0;i<O2_GLYPH_CACHE_SIZE;i++){
    entry=&gO2GlyphCache[i];
    if(entry->inUse && entry->face==face && entry->glyph==glyph &&
       entry->sizeX26_6==sizeX26_6 && entry->sizeY26_6==sizeY26_6 && entry->phase==phase){
     entry->lru=++gO2GlyphCacheClock;
     return entry;
    }
    if(!entry->inUse){
     victim=i;
     oldest=0;
    } else if(entry->lru<oldest){
     oldest=entry->lru;
     victim=i;
    }
   }

   err=FT_Set_Char_Size(face,(FT_F26Dot6)sizeX26_6,(FT_F26Dot6)sizeY26_6,72,72);
   if(err!=0 && face->num_fixed_sizes>0){
    int targetPx=(int)(sizeY26_6>>6);
    int bestIdx=0,bestDiff=INT_MAX;
    for(i=0;i<face->num_fixed_sizes;i++){
     int d=abs(face->available_sizes[i].height-targetPx);
     if(d<bestDiff){ bestDiff=d; bestIdx=i; }
    }
    err=FT_Select_Size(face,bestIdx);
   }
   if(err!=0)
    return NULL;

   delta.x=(FT_Pos)(phase*16);
   delta.y=0;
   FT_Set_Transform(face,NULL,&delta);
   err=FT_Load_Glyph(face,glyph,FT_LOAD_COLOR|FT_LOAD_RENDER|FT_LOAD_TARGET_NORMAL);
   FT_Set_Transform(face,NULL,NULL);
   if(err!=0)
    return NULL;

   FT_GlyphSlot slot=face->glyph;
   FT_Bitmap *bm=&slot->bitmap;
   int pitch=bm->pitch;
   if(pitch<0) pitch=-pitch;
   size_t need=(size_t)pitch*(size_t)bm->rows;

   entry=&gO2GlyphCache[victim];
   if(need>entry->bufferCap){
    uint8_t *nb=(uint8_t *)realloc(entry->buffer,need);
    if(nb==NULL)
     return NULL;
    entry->buffer=nb;
    entry->bufferCap=need;
   }
   if(need>0 && bm->buffer!=NULL){
    if(bm->pitch>=0){
     memcpy(entry->buffer,bm->buffer,need);
    } else {
     int r;
     for(r=0;r<(int)bm->rows;r++)
      memcpy(entry->buffer+(size_t)r*pitch,bm->buffer+(size_t)(bm->rows-1-r)*pitch,pitch);
    }
   }
   entry->face=face;
   entry->glyph=glyph;
   entry->sizeX26_6=sizeX26_6;
   entry->sizeY26_6=sizeY26_6;
   entry->phase=phase;
   entry->pixelMode=bm->pixel_mode;
   entry->width=(int)bm->width;
   entry->rows=(int)bm->rows;
   entry->pitch=pitch;
   entry->left=slot->bitmap_left;
   entry->top=slot->bitmap_top;
   entry->inUse=1;
   entry->lru=++gO2GlyphCacheClock;
   return entry;
}

static void O2BlitCachedGlyph(O2Surface *surface,O2Image *mask,int vpx,int vpy,int vpw,int vph,
                              const O2CachedGlyph *g,int dstX0,int dstY0,
                              float fgR,float fgG,float fgB,float fgA,float globalAlpha,
                              BOOL smoothFonts,int smoothingStyle,float physH) {
   if(g->width<=0 || g->rows<=0 || g->buffer==NULL)
    return;
   int xMin=MAX(vpx,dstX0);
   int yMin=MAX(vpy,dstY0);
   int xMax=MIN(vpx+vpw,dstX0+g->width);
   int yMax=MIN(vpy+vph,dstY0+g->rows);
   if(xMin>=xMax || yMin>=yMax)
    return;

   int spanLen=xMax-xMin;
   O2argb8u *tmpRow=__builtin_alloca((size_t)spanLen*sizeof(O2argb8u));
   uint8_t  *maskRow=(mask!=NULL)?__builtin_alloca((size_t)spanLen):NULL;

   pthread_once(&gO2GammaOnce,O2InitGammaTables);
   float fgLinR=gO2SrgbToLin[(int)lrintf(RI_CLAMP(fgR,0.0f,1.0f)*255.0f)];
   float fgLinG=gO2SrgbToLin[(int)lrintf(RI_CLAMP(fgG,0.0f,1.0f)*255.0f)];
   float fgLinB=gO2SrgbToLin[(int)lrintf(RI_CLAMP(fgB,0.0f,1.0f)*255.0f)];
   float lumFg=0.2126f*fgLinR+0.7152f*fgLinG+0.0722f*fgLinB;
   unsigned globalAlpha255=(unsigned)lrintf(RI_CLAMP(globalAlpha,0.0f,1.0f)*255.0f);

   /* Polarity-calibrated linear-light gamma exponents matching macOS Retina:
      - Light Mode (dark text on bright bg): pure sRGB 2.4 linear blending thins
        dark strokes; lightExp < 1.0 restores crisp, balanced dark-on-light weight.
      - Dark Mode (light text on dark bg): pure sRGB 2.4 linear blending blooms
        bright edges while naive sRGB thins them; darkExp > 1.0 calibrates
        linear-light stem darkening so 11-13pt UI text has authentic macOS
        weight without haloing or spindly collapse.
      - Respects CGContextSetShouldSmoothFonts / CGContextSetFontSmoothingStyle
        and smoothly tapers toward neutral at display sizes (>= 28..64px). */
   float lightBase=0.90f, darkBase=1.82f;
   if(smoothFonts && smoothingStyle!=0){
    if(smoothingStyle==1)      { lightBase=0.80f; darkBase=1.70f; }
    else if(smoothingStyle==3) { lightBase=0.60f; darkBase=1.38f; }
    else                       { lightBase=0.72f; darkBase=1.56f; } /* style 2 / 16 default */
   }
   float sizeT=RI_CLAMP((physH-28.0f)/36.0f,0.0f,1.0f);
   float lightExp=lightBase+(0.90f-lightBase)*sizeT;
   float darkExp=darkBase+(1.82f-darkBase)*sizeT;

   int y;
   for(y=yMin;y<yMax;y++){
    int srcY=y-dstY0;
    const uint8_t *srcLine=g->buffer+(size_t)srcY*(size_t)g->pitch;
    O2argb8u *direct=surface->_read_argb8u(surface,xMin,y,tmpRow,spanLen);
    O2argb8u *dst=(direct!=NULL)?direct:tmpRow;

    if(mask!=NULL)
     O2Image_read_a8u(mask,xMin,y,maskRow,spanLen);

    if(g->pixelMode==FT_PIXEL_MODE_BGRA){
     int c;
     for(c=0;c<spanLen;c++){
      int srcX=(xMin-dstX0)+c;
      const uint8_t *px=srcLine+srcX*4;
      unsigned sB=px[0],sG=px[1],sR=px[2],sA=px[3];
      if(sA==0) continue;
      unsigned scaleA=globalAlpha255;
      if(maskRow!=NULL) scaleA=(scaleA*maskRow[c]+127)/255;
      if(scaleA<255){
       sB=(sB*scaleA+127)/255;
       sG=(sG*scaleA+127)/255;
       sR=(sR*scaleA+127)/255;
       sA=(sA*scaleA+127)/255;
      }
      unsigned invA=255-sA;
      dst[c].a=(uint8_t)(sA+(dst[c].a*invA+127)/255);
      dst[c].r=(uint8_t)(sR+(dst[c].r*invA+127)/255);
      dst[c].g=(uint8_t)(sG+(dst[c].g*invA+127)/255);
      dst[c].b=(uint8_t)(sB+(dst[c].b*invA+127)/255);
     }
    } else if(g->pixelMode==FT_PIXEL_MODE_GRAY || g->pixelMode==FT_PIXEL_MODE_MONO){
     int c;
     for(c=0;c<spanLen;c++){
      int srcX=(xMin-dstX0)+c;
      uint8_t rawCov;
      if(g->pixelMode==FT_PIXEL_MODE_GRAY)
       rawCov=srcLine[srcX];
      else
       rawCov=((srcLine[srcX>>3]>>(7-(srcX&7)))&1)?255:0;
      if(rawCov==0) continue;
      float cov=(rawCov/255.0f)*fgA;
      if(maskRow!=NULL) cov*=(maskRow[c]/255.0f);
      if(cov<=0.0f) continue;
      if(cov>1.0f) cov=1.0f;

      O2argb8u d=dst[c];
      if(d.a==0){
       uint8_t outA=(uint8_t)lrintf(cov*255.0f);
       dst[c].a=outA;
       dst[c].r=(uint8_t)lrintf(fgR*outA);
       dst[c].g=(uint8_t)lrintf(fgG*outA);
       dst[c].b=(uint8_t)lrintf(fgB*outA);
      } else if(d.a==255){
       float bgLinR=gO2SrgbToLin[d.r];
       float bgLinG=gO2SrgbToLin[d.g];
       float bgLinB=gO2SrgbToLin[d.b];
       float lumBg=0.2126f*bgLinR+0.7152f*bgLinG+0.0722f*bgLinB;
       if(lumFg>lumBg+0.12f)
        cov=powf(cov,darkExp);
       else if(lumBg>lumFg+0.12f)
        cov=powf(cov,lightExp);
       float invCov=1.0f-cov;
       dst[c].a=255;
       dst[c].r=O2LinearToSrgb8(fgLinR*cov+bgLinR*invCov);
       dst[c].g=O2LinearToSrgb8(fgLinG*cov+bgLinG*invCov);
       dst[c].b=O2LinearToSrgb8(fgLinB*cov+bgLinB*invCov);
      } else {
       float dA=d.a/255.0f;
       int ur=(int)lrintf((d.r/dA)); if(ur>255) ur=255;
       int ug=(int)lrintf((d.g/dA)); if(ug>255) ug=255;
       int ub=(int)lrintf((d.b/dA)); if(ub>255) ub=255;
       float bgLinR=gO2SrgbToLin[ur];
       float bgLinG=gO2SrgbToLin[ug];
       float bgLinB=gO2SrgbToLin[ub];
       if(d.a>=128){
        float lumBg=0.2126f*bgLinR+0.7152f*bgLinG+0.0722f*bgLinB;
        if(lumFg>lumBg+0.12f)
         cov=powf(cov,darkExp);
        else if(lumBg>lumFg+0.12f)
         cov=powf(cov,lightExp);
       }
       float outA=cov+dA*(1.0f-cov);
       float wBg=dA*(1.0f-cov);
       float oR=O2LinearToSrgb8((fgLinR*cov+bgLinR*wBg)/outA)/255.0f;
       float oG=O2LinearToSrgb8((fgLinG*cov+bgLinG*wBg)/outA)/255.0f;
       float oB=O2LinearToSrgb8((fgLinB*cov+bgLinB*wBg)/outA)/255.0f;
       dst[c].a=(uint8_t)lrintf(outA*255.0f);
       dst[c].r=(uint8_t)lrintf(oR*outA*255.0f);
       dst[c].g=(uint8_t)lrintf(oG*outA*255.0f);
       dst[c].b=(uint8_t)lrintf(oB*outA*255.0f);
      }
     }
    }
    if(direct==NULL)
     O2SurfaceWriteSpan_argb8u_PRE(surface,xMin,y,dst,spanLen);
   }
}
#endif

-(void)showGlyphs:(const O2Glyph *)glyphs advances:(const O2Size *)advances count:(unsigned)count {
   O2GState *gState=O2ContextCurrentGState(self);
   O2Font   *font=O2GStateFont(gState);
   O2Size   *defaultAdvances=NULL;
   unsigned  i;

   if(font==nil)
    return;

   if(advances==NULL){
    defaultAdvances=NSZoneMalloc(NULL,sizeof(O2Size)*count);
    O2ContextGetDefaultAdvances(self,glyphs,defaultAdvances,count);
    advances=defaultAdvances;
   }

#ifdef FREETYPE_PRESENT
   if(O2FontGetPlatformType(font)==O2FontPlatformTypeFreeType){
    FT_Face    face=O2FontFreeTypeFace((O2Font_freetype *)font);
    O2Float    pointSize=O2GStatePointSize(gState);
    O2Float    unitsPerEm=O2FontGetUnitsPerEm(font);
    int        textDrawingMode=gState->_textDrawingMode;
    BOOL       draws=YES;
    BOOL       clips=NO;
    O2PathDrawingMode pathMode=kO2PathFill;

    switch(textDrawingMode){
     case kO2TextFill: pathMode=kO2PathFill; break;
     case kO2TextStroke: pathMode=kO2PathStroke; break;
     case kO2TextFillStroke: pathMode=kO2PathFillStroke; break;
     case kO2TextInvisible: draws=NO; break;
     case kO2TextFillClip: pathMode=kO2PathFill; clips=YES; break;
     case kO2TextStrokeClip: pathMode=kO2PathStroke; clips=YES; break;
     case kO2TextFillStrokeClip: pathMode=kO2PathFillStroke; clips=YES; break;
     case kO2TextClip: draws=NO; clips=YES; break;
     default: {
      static int warned=0;

      draws=NO;
      if(!warned){
       warned=1;
       NSLog(@"[EDEN-UNIMPL] O2Context showGlyphs: text drawing mode %d",textDrawingMode);
      }
     } break;
    }

    O2Surface *targetSurface=([self->_layerStack count]>0)?O2LayerGetSurface([self->_layerStack lastObject]):self->_surface;
    O2AffineTransform initialTM=O2ContextGetTextMatrix(self);
    O2AffineTransform glyphToSurface=O2AffineTransformConcat(initialTM,gState->_deviceSpaceTransform);
    double scaleX=glyphToSurface.a;
    double scaleY=-glyphToSurface.d;
    double physH=pointSize*scaleY;
    BOOL canFastRaster=(textDrawingMode==kO2TextFill && !clips &&
                        gState->_blendMode==kO2BlendModeNormal &&
                        gState->_fillColor!=nil &&
                        O2ColorGetPattern(gState->_fillColor)==NULL &&
                        targetSurface!=nil &&
                        O2ImageGetBitsPerComponent(targetSurface)==8 &&
                        fabs(glyphToSurface.b)<1e-4 && fabs(glyphToSurface.c)<1e-4 &&
                        scaleX>1e-4 && scaleY>1e-4 &&
                        physH>=4.0 && physH<=256.0);

    if(canFastRaster){
     O2Image *mask=(self->_clipContext!=nil)?self->_clipContext->_surface:nil;
     size_t compCount=O2ColorGetNumberOfComponents(gState->_fillColor);
     const float *comps=O2ColorGetComponents(gState->_fillColor);
     O2ColorSpaceRef surfaceSpace=O2ImageGetColorSpace(targetSurface);
     O2Float converted[8];
     if(O2ColorSpaceConvertComponents(O2ColorGetColorSpace(gState->_fillColor),comps,compCount,surfaceSpace,converted,8)){
      BOOL hasAlpha=compCount>O2ColorSpaceGetNumberOfComponents(O2ColorGetColorSpace(gState->_fillColor));
      comps=converted;
      compCount=O2ColorSpaceGetNumberOfComponents(surfaceSpace)+(hasAlpha?1:0);
     }
     float fgR=0.0f,fgG=0.0f,fgB=0.0f,fgA=1.0f;
     if(compCount==2){ fgR=fgG=fgB=comps[0]; fgA=comps[1]; }
     else if(compCount==4){ fgR=comps[0]; fgG=comps[1]; fgB=comps[2]; fgA=comps[3]; }
     else if(compCount==5){ fgR=(1.0f-comps[0])*(1.0f-comps[3]); fgG=(1.0f-comps[1])*(1.0f-comps[3]); fgB=(1.0f-comps[2])*(1.0f-comps[3]); fgA=comps[4]; }
     float globalAlpha=O2GStateAlpha(gState);
     fgA*=globalAlpha;
     int32_t sizeX26_6=(int32_t)llround(pointSize*scaleX*64.0);
     int32_t sizeY26_6=(int32_t)llround(pointSize*scaleY*64.0);

     BOOL smoothFonts=gState->_shouldSmoothFonts && O2ContextAllowsFontSmoothing(self);
     int smoothingStyle=gState->_fontSmoothingStyle;
     pthread_mutex_lock(&gO2GlyphCacheLock);
     for(i=0;i<count;i++){
      O2AffineTransform tm=O2ContextGetTextMatrix(self);
      O2AffineTransform g2s=O2AffineTransformConcat(tm,gState->_deviceSpaceTransform);
      double fx=g2s.tx;
      double fy=g2s.ty;
      int ix=(int)floor(fx);
      uint8_t phase=(uint8_t)(((int)floor((fx-(double)ix)*4.0))&3);
      O2CachedGlyph *cached=O2GlyphCacheLookupOrRender(face,glyphs[i],sizeX26_6,sizeY26_6,phase);
      if(cached!=NULL && cached->width>0 && cached->rows>0){
       int dstX0=ix+cached->left;
       int dstY0=(int)llround(fy)-cached->top;
       O2BlitCachedGlyph(targetSurface,mask,self->_vpx,self->_vpy,self->_vpwidth,self->_vpheight,
                         cached,dstX0,dstY0,fgR,fgG,fgB,fgA,globalAlpha,
                         smoothFonts,smoothingStyle,(float)physH);
      }
      O2ContextConcatAdvancesToTextMatrix(self,advances+i,1);
     }
     pthread_mutex_unlock(&gO2GlyphCacheLock);
    } else {
     for(i=0;i<count;i++){
      O2AffineTransform textMatrix=O2ContextGetTextMatrix(self);
      O2AffineTransform transform=O2AffineTransformMakeScale(pointSize/unitsPerEm,pointSize/unitsPerEm);

      transform=O2AffineTransformConcat(transform,textMatrix);

      FT_Set_Char_Size(face,0,(FT_F26Dot6)(unitsPerEm*64),72,72);
      if(FT_Load_Glyph(face,glyphs[i],FT_LOAD_NO_HINTING|FT_LOAD_NO_BITMAP)==0){
       O2GlyphOutline outline;

       outline.context=self;
       outline.transform=transform;
       outline.current=O2PointMake(0,0);
       FT_Outline_Decompose(&face->glyph->outline,&O2GlyphOutlineFuncs,&outline);
      }
      O2ContextConcatAdvancesToTextMatrix(self,advances+i,1);
     }

     if(clips && !O2PathIsEmpty(_path)){
      O2MutablePathRef savedPath=O2PathCreateMutableCopy(_path);

      if(draws)
       [self drawPath:pathMode];
      else
       O2PathReset(_path);
      [_path release];
      _path=savedPath;
      O2ContextClip(self);
     }
     else if(draws && !O2PathIsEmpty(_path))
      [self drawPath:pathMode];
     else
      O2PathReset(_path);
    }
   }
   else
#endif
   {
    for(i=0;i<count;i++)
     O2ContextConcatAdvancesToTextMatrix(self,advances+i,1);
   }

   if(defaultAdvances!=NULL)
    NSZoneFree(NULL,defaultAdvances);
}

-(void)drawShading:(O2Shading *)shading {
   O2GState    *gState=O2ContextCurrentGState(self);
   O2ClipState *clipState=O2GStateClipState(gState);
   O2Paint         *paint;

   O2RasterizerSetShouldAntialias(self,gState->_shouldAntialias,gState->_antialiasingQuality);

   if([shading isAxial])
    paint=[[O2Paint_axialGradient alloc] initWithShading:shading deviceTransform:gState->_deviceSpaceTransform];
   else
    paint=[[O2Paint_radialGradient alloc] initWithShading:shading deviceTransform:gState->_deviceSpaceTransform];
  
   O2ContextSetupPaintAndBlendMode(self,paint,gState->_blendMode);
   O2PaintRelease(paint);
 
   switch(O2ClipStateGetType(clipState)){
   
    case O2ClipStateTypeOnePath:
    case O2ClipStateTypeOneRectOnePath:;
     VGPath *vgPath=[[VGPath alloc] initWithKGPath:O2ClipStateOnePath(clipState)];
     VGPathFill(vgPath,O2AffineTransformIdentity,self);
     break;
    
    default:
    case O2ClipStateTypeNone:     
    case O2ClipStateTypeOneRect:
    case O2ClipStateTypeOneRectManyPaths:
    case O2ClipStateTypeManyPaths:
    case O2ClipStateTypeManyPathsAndMasks:
   O2DContextAddEdge(self,O2PointMake(0,0), O2PointMake(0,O2ImageGetHeight(_surface)));
   O2DContextAddEdge(self,O2PointMake(O2ImageGetWidth(_surface),0), O2PointMake(O2ImageGetWidth(_surface),O2ImageGetHeight(_surface)));
     break;
   }

   O2DContextClipAndFillEdges(self,VG_NON_ZERO);
   O2ContextSetPaint(self,nil);
   O2RasterizerClear(self);
}

static inline O2AffineTransform createImageToSurfaceTransform(O2ImageRef image,O2Rect rect,O2AffineTransform deviceTransform){
   O2AffineTransform result=O2AffineTransformMakeTranslation(rect.origin.x,rect.origin.y);
   
   result=O2AffineTransformScale(result,rect.size.width/(O2Float)O2ImageGetWidth(image),rect.size.height/(O2Float)O2ImageGetHeight(image));
   result=O2AffineTransformConcat(result,deviceTransform);
   
   O2AffineTransform i2u=O2AffineTransformMakeTranslation(0,O2ImageGetHeight(image));
   i2u=O2AffineTransformScale(i2u,1,-1);

   result=O2AffineTransformConcat(i2u,result);

   return result;
}

-(void)drawImage:(O2Image *)image inRect:(O2Rect)rect {
   O2GState  *gState=O2ContextCurrentGState(self);
   O2ImageRef softMask=O2ImageGetMask(image);
        
   O2AffineTransform imageToSurface=createImageToSurfaceTransform(image,rect,gState->_deviceSpaceTransform);
   O2AffineTransform maskToSurface;
   
   if(softMask==NULL)
    maskToSurface=O2AffineTransformIdentity;
   else
    maskToSurface=createImageToSurfaceTransform(softMask,rect,gState->_deviceSpaceTransform);

		//transform image corners into the surface space
   O2Point p0=O2PointMake(0, 0);
   O2Point p1=O2PointMake(0, (O2Float)O2ImageGetHeight(image));
   O2Point p2=O2PointMake((O2Float)O2ImageGetWidth(image), (O2Float)O2ImageGetHeight(image));
   O2Point p3=O2PointMake((O2Float)O2ImageGetWidth(image), 0);
   p0 = O2PointApplyAffineTransform(p0,imageToSurface);
   p1 = O2PointApplyAffineTransform(p1,imageToSurface);
   p2 = O2PointApplyAffineTransform(p2,imageToSurface);
   p3 = O2PointApplyAffineTransform(p3,imageToSurface);


   O2RasterizerSetShouldAntialias(self,gState->_shouldAntialias,gState->_antialiasingQuality);

 // FIX, adjustable, do we even need this ??
   O2AffineTransform fillPaintToUser=O2AffineTransformIdentity;

   O2AffineTransform surfaceToPaintMatrix = O2AffineTransformConcat(imageToSurface,fillPaintToUser);
        
   surfaceToPaintMatrix=O2AffineTransformInvert(surfaceToPaintMatrix);

   O2Paint *paint=paintFromColor(self,gState->_fillColor,surfaceToPaintMatrix);
   O2InterpolationQuality iq;
   if(gState->_interpolationQuality==kO2InterpolationDefault)
    iq=kO2InterpolationLow;
   else
    iq=gState->_interpolationQuality;

   O2Paint *imagePaint=[[O2Paint_image allocWithZone:NULL] initWithImage:image mask:softMask mode:VG_DRAW_IMAGE_NORMAL paint:paint interpolationQuality:iq surfaceToImage:O2AffineTransformInvert(imageToSurface) surfaceToMask:O2AffineTransformInvert(maskToSurface)];
        
   O2ContextSetupPaintAndBlendMode(self,imagePaint,gState->_blendMode);
   
   O2PaintRelease(paint);
   O2PaintRelease(imagePaint);


   O2DContextAddEdge(self,p0, p1);
   O2DContextAddEdge(self,p1, p2);
   O2DContextAddEdge(self,p2, p3);
   O2DContextAddEdge(self,p3, p0);
   O2DContextClipAndFillEdges(self,VG_EVEN_ODD);

   O2ContextSetPaint(self,nil);

   O2RasterizerClear(self);
}

-(void)drawLayer:(O2LayerRef)layer inRect:(O2Rect)rect {
   O2ImageRef image=O2LayerGetSurface(layer);
   
   [self drawImage:image inRect:rect];
}

void O2RasterizerSetViewport(O2Context_builtin *self,int x,int y,int width,int height) {
	RI_ASSERT(vpwidth >= 0 && vpheight >= 0);
    self->_vpx=x;
    self->_vpy=y;
    self->_vpwidth=width;
    self->_vpheight=height;
}

void O2RasterizerClear(O2Context_builtin *self) {
   int i;
   for(i=0;i<self->_edgeCount;i++)
    NSZoneFree(NULL,self->_edges[i]);
    
   self->_edgeCount=0;   
}

void O2DContextAddEdge(O2Context_builtin *self,const O2Point v0, const O2Point v1) {

	if(v0.y == v1.y)
		return;	//skip horizontal edges (they don't affect rasterization since we scan horizontally)

    if(v0.y<self->_vpy && v1.y<self->_vpy)  // ignore below miny
     return;
    
    int MaxY=self->_vpy+self->_vpheight;
    
    if(v0.y>=MaxY && v1.y>=MaxY) // ignore above maxy
     return;
         
	Edge *edge=NSZoneMalloc(NULL,sizeof(Edge));
    if(self->_edgeCount+1>=self->_edgeCapacity){
     self->_edgeCapacity*=2;
     self->_edges=NSZoneRealloc(NULL,self->_edges,self->_edgeCapacity*sizeof(Edge *));
     self->_sortCache=NSZoneRealloc(NULL,self->_sortCache,(self->_edgeCapacity/2 + 1)*sizeof(Edge *));
    }
    self->_edges[self->_edgeCount]=edge;
    self->_edgeCount++;
    
    if(v0.y < v1.y){	//edge is going upward
        edge->v0 = v0;
        edge->v1 = v1;
        edge->direction = 1;
    }
    else {	//edge is going downward
        edge->v0 = v1;
        edge->v1 = v0;
        edge->direction = -1;
    }

    edge->next=NULL;
}

// Returns a radical inverse of a given integer for Hammersley point set.
ONYX2D_STATIC double radicalInverseBase2(unsigned int i)
{
	if( i == 0 )
		return 0.0;
	double p = 0.0;
	double f = 0.5f;
	double ff = f;
    unsigned int j;
	for(j=0;j<32;j++)
	{
		if( i & (1<<j) )
			p += f;
		f *= ff;
	}
	return p;
}

void O2RasterizerSetShouldAntialias(O2Context_builtin *self,BOOL antialias,int quality) {
   quality=RI_INT_CLAMP(quality,1,MAX_SAMPLES);
   
   self->alias=(!antialias || quality==1)?YES:NO;
   
#if 0
   {
    self->numSamples=1;
			self->samplesX[0] = 0.5;
			self->samplesInitialY = 0.5;
			self->samplesDeltaY = 0;
			self->samplesWeight = MAX_SAMPLES;
   }
   else
#endif   
   
   if(self->numSamples==quality)
    return;
    
   int shift;
   int numberOfSamples=1;

   for(shift=0;numberOfSamples<quality;shift++)
    numberOfSamples<<=1;

// quality is a hint and may not match the number of samples, recheck for optimization
   if(self->numSamples==numberOfSamples)
    return;
    
   self->sampleSizeShift=shift;
   self->numSamples = numberOfSamples;

   self->samplesInitialY = ((O2Float)(0.5f)) / (O2Float)numberOfSamples;
   self->samplesDeltaY = ((O2Float)(1.0f)) / (O2Float)numberOfSamples;

   int i;
   for(i=0;i<numberOfSamples;i++){
    self->samplesX[i] = (O2Float)radicalInverseBase2(i);
    self->samplesWeight=MAX_SAMPLES/numberOfSamples;
   }
}

ONYX2D_STATIC void O2ApplyCoverageAndMaskToSpan_largb32f_PRE(O2argb32f *dst,int icoverage,O2Float *mask,O2argb32f *src,int length){
   int i;
   
   for(i=0;i<length;i++){
    O2argb32f r=src[i];
    O2argb32f d=dst[i];
    O2Float coverage=zeroToOneFromCoverage(icoverage);
    O2Float cov=mask[i]*coverage;
     
    dst[i]=O2argb32fAdd(O2argb32fMultiplyByFloat(r , cov) , O2argb32fMultiplyByFloat(d , (1.0f - cov)));
   }
}

ONYX2D_STATIC void O2ApplyCoverageToSpan_largb32f_PRE(O2argb32f *dst,int icoverage,O2argb32f *src,int length){
   int i;
   O2Float coverage=zeroToOneFromCoverage(icoverage);
   
   for(i=0;i<length;i++){
    O2argb32f r=src[i];
    O2argb32f d=dst[i];
     
    dst[i]=O2argb32fAdd(O2argb32fMultiplyByFloat(r , coverage) , O2argb32fMultiplyByFloat(d , (1.0f - coverage)));
   }
}
         
   
/* Paint functions can selectively paint or not paint at all, e.g. gradients with extend turned off, they do this by returning a negative chunk for a pixels which aren't generated and positive chunk for pixels that are. We need to make sure we cover the entire span so we loop until the span is complete.
 */
ONYX2D_STATIC_INLINE void O2RasterizeWriteCoverageSpan8888_Normal(O2Surface *surface,O2Surface *mask,O2Paint *paint,int x, int y,int coverage,int length,O2BlendSpan_argb8u blendFunction) {
    O2argb8u *dst=__builtin_alloca(length*sizeof(O2argb8u));
    O2argb8u *direct=surface->_read_argb8u(surface,x,y,dst,length);
   
    if(direct!=NULL)
     dst=direct;
     
    O2argb8u *src=__builtin_alloca(length*sizeof(O2argb8u));
    
    while(YES){
     int chunk=O2PaintReadSpan_argb8u_PRE(paint,x,y,src,length);
           
     if(chunk<0) // skip
      chunk=-chunk;
     else if(mask!=NULL){
      uint8_t maskSpan[chunk];
      int mi;

      O2Image_read_a8u(mask,x,y,maskSpan,chunk);
      for(mi=0;mi<chunk;mi++)
       O2argb8u_sover_by_coverage(src+mi,dst+mi,coverage*maskSpan[mi]/255,1);
      if(direct==NULL)
       O2SurfaceWriteSpan_argb8u_PRE(surface,x,y,dst,chunk);
     }
     else {
      O2argb8u_sover_by_coverage(src,dst,coverage,chunk);

      if(direct==NULL){
   	 //write result to the destination surface
       O2SurfaceWriteSpan_argb8u_PRE(surface,x,y,dst,chunk);
      }
     }
     length-=chunk;
     if(length==0)
      break;
      
     x+=chunk;
     src+=chunk;
     dst+=chunk;
    }
}


ONYX2D_STATIC_INLINE void O2RasterizeWriteCoverageSpan8888_Copy(O2Surface *surface,O2Surface *mask,O2Paint *paint,int x, int y,int coverage,int length,O2BlendSpan_argb8u blendFunction) {
   O2argb8u *dst=__builtin_alloca(length*sizeof(O2argb8u));
   O2argb8u *direct=surface->_read_argb8u(surface,x,y,dst,length);
   
   if(direct!=NULL)
    dst=direct;
     
   O2argb8u *src=__builtin_alloca(length*sizeof(O2argb8u));
    
   while(YES){
    int chunk=O2PaintReadSpan_argb8u_PRE(paint,x,y,src,length);
           
    if(chunk<0) // skip
     chunk=-chunk;
     else if(mask!=NULL){
      uint8_t maskSpan[chunk];
      int mi;

      O2Image_read_a8u(mask,x,y,maskSpan,chunk);
      for(mi=0;mi<chunk;mi++)
       O2argb8u_copy_by_coverage(src+mi,dst+mi,coverage*maskSpan[mi]/255,1);
      if(direct==NULL)
       O2SurfaceWriteSpan_argb8u_PRE(surface,x,y,dst,chunk);
     }
    else {
     O2argb8u_copy_by_coverage(src,dst,coverage,chunk);

     if(direct==NULL){
     //write result to the destination surface
      O2SurfaceWriteSpan_argb8u_PRE(surface,x,y,dst,chunk);
     }
    }
    
    length-=chunk;
    if(length==0)
     break;
      
    x+=chunk;
    src+=chunk;
    dst+=chunk;
   }
}

ONYX2D_STATIC_INLINE void O2RasterizeWriteCoverageSpan8888(O2Surface *surface,O2Surface *mask,O2Paint *paint,int x, int y,int coverage,int length,O2BlendSpan_argb8u blendFunction) {
   O2argb8u *dst=__builtin_alloca(length*sizeof(O2argb8u));
   O2argb8u *direct=surface->_read_argb8u(surface,x,y,dst,length);
   
   if(direct!=NULL)
    dst=direct;
     
   O2argb8u *src=__builtin_alloca(length*sizeof(O2argb8u));
   
   while(YES){
    int chunk=O2PaintReadSpan_argb8u_PRE(paint,x,y,src,length);

    if(chunk<0) // skip
     chunk=-chunk;
    else {
     blendFunction(src,dst,chunk);
    
     //apply masking
     if(mask==NULL)
      O2ApplyCoverageToSpan_largb8u_PRE(dst,coverage,src,chunk);
     else {
      uint8_t maskSpan[chunk];
     
      O2Image_read_a8u(mask,x,y,maskSpan,chunk);
      O2ApplyCoverageAndMaskToSpan_largb8u_PRE(dst,coverage,maskSpan,src,chunk);
     }

     if(direct==NULL){
      //write result to the destination surface
      O2SurfaceWriteSpan_argb8u_PRE(surface,x,y,dst,chunk);
     }
    }
    
    length-=chunk;
    if(length==0)
     break;
      
    x+=chunk;
    src+=chunk;
    dst+=chunk;
   }
}

ONYX2D_STATIC_INLINE void O2RasterizeWriteCoverageSpanffff(O2Surface *surface,O2Surface *mask,O2Paint *paint,int x, int y,int coverage,int length,O2BlendSpan_argb32f blendFunction) {
   O2argb32f *dst=__builtin_alloca(length*sizeof(O2argb32f));
   O2argb32f *direct=O2Image_read_argb32f(surface,x,y,dst,length);

   if(direct!=NULL)
    dst=direct;

   O2argb32f *src=__builtin_alloca(length*sizeof(O2argb32f));

   while(YES){
    int chunk=O2PaintReadSpan_largb32f_PRE(paint,x,y,src,length);
    
    if(chunk<0) // skip
     chunk=-chunk;
    else {
     blendFunction(src,dst,chunk);
    
     //apply masking
 	 if(mask==NULL)
      O2ApplyCoverageToSpan_largb32f_PRE(dst,coverage,src,chunk);
     else {
      O2Float maskSpan[length];
     
      O2ImageReadSpan_Af_MASK(mask,x,y,maskSpan,chunk);
      O2ApplyCoverageAndMaskToSpan_largb32f_PRE(dst,coverage,maskSpan,src,chunk);
     }
    
     if(direct==NULL){
  	 //write result to the destination surface
      O2SurfaceWriteSpan_largb32f_PRE(surface,x,y,dst,chunk);
     }
    }

    length-=chunk;
    if(length==0)
     break;
      
    x+=chunk;
    src+=chunk;
    dst+=chunk;
   }
}

ONYX2D_STATIC_INLINE void sortEdgesByMinY(Edge **edges,int count,Edge **B){
  int h, i, j, k, l, m, n = count;
  Edge  *A;

  for (h = 1; h < n; h += h)
  {
     for (m = n - 1 - h; m >= 0; m -= h + h)
     {
        l = m - h + 1;
        if (l < 0)
           l = 0;

        for (i = 0, j = l; j <= m; i++, j++)
           B[i] = edges[j];

        for (i = 0, k = l; k < j && j <= m + h; k++)
        {
           A = edges[j];
           if (A->v0.y>B[i]->v0.y)
              edges[k] = B[i++];
           else
           {
              edges[k] = A;
              j++;
           }
        }

        while (k < j)
           edges[k++] = B[i++];
     }
  }
}

ONYX2D_STATIC_INLINE void initEdgeForAET(O2Context_builtin *self,Edge *edge,int scany){
   //compute edge min and max x-coordinates for this scanline
   
   O2Point vd = Vector2Subtract(edge->v1,edge->v0);
   O2Float wl = 1.0f /vd.y;
   edge->vdxwl=vd.x*wl;

   if(edge->v0.x<edge->v1.x){
    edge->isVertical=0;
    edge->bminx=edge->v0.x;
    edge->bmaxx=edge->v1.x;
   }
   else {
    edge->isVertical=(edge->v0.x==edge->v1.x)?1:0;
    edge->bminx=edge->v1.x;
    edge->bmaxx=edge->v0.x;
   }
       
   edge->sxPre = edge->v0.x-(edge->v0.y*edge->vdxwl);
   edge->exPre=edge->sxPre;
   edge->sxPre+=(scany-1)*edge->vdxwl;
   edge->exPre+=(scany+1)*edge->vdxwl;

   O2Float autosx = RI_CLAMP(edge->sxPre, edge->bminx, edge->bmaxx);
   O2Float autoex  = RI_CLAMP(edge->exPre, edge->bminx, edge->bmaxx); 
   O2Float minx=RI_MIN(autosx,autoex);
      
   edge->minx = MAX(self->_vpx,minx);
   edge->samples=NSZoneMalloc(NULL,sizeof(O2Float)*self->numSamples);
   
   O2Float *pre=edge->samples;
   int      i,numberOfSamples=self->numSamples;
   O2Float  sampleY=self->samplesInitialY;
   O2Float  deltaY=self->samplesDeltaY;
   O2Float *samplesX=self->samplesX;
       
   O2Float  normalX=edge->v0.y-edge->v1.y;
   O2Float  normalY=edge->v0.x-edge->v1.x;
   O2Float min=0,max=0;
       
   for(i=0;i<numberOfSamples;sampleY+=deltaY,samplesX++,i++){
    O2Float value=sampleY*normalY-*samplesX*normalX;
        
    *pre++ = value;
        
    if(i==0)
     min=max=value;
    else {
     min=MIN(min,value);
     max=MAX(max,value);
    }
   }
   edge->minSample=min;
   edge->maxSample=max;
}

ONYX2D_STATIC_INLINE void incrementEdgeForAET(Edge *edge,int vpx){
   edge->sxPre+= edge->vdxwl;
   edge->exPre+= edge->vdxwl;
   
   O2Float autosx=RI_CLAMP(edge->sxPre, edge->bminx, edge->bmaxx);
   O2Float autoex=RI_CLAMP(edge->exPre, edge->bminx, edge->bmaxx); 
   O2Float minx=RI_MIN(autosx,autoex);
      
   edge->minx = MAX(vpx,minx);
}

ONYX2D_STATIC_INLINE void removeEdgeFromAET(Edge *edge){
   NSZoneFree(NULL,edge->samples);
}

typedef struct CoverageNode {
   struct CoverageNode *next;
   int scanx;
   int coverage;
   int length;
} CoverageNode;

void O2DContextFillEdgesOnSurface(O2Context_builtin *self,O2Surface *surface,O2Image *mask,O2Paint *paint,int fillRuleMask) {
   int    edgeCount=self->_edgeCount;
   Edge **edges=self->_edges;
      
   CoverageNode *freeCoverage=NULL;
   CoverageNode *currentCoverage=NULL;
   
   sortEdgesByMinY(edges,edgeCount,self->_sortCache);

   int ylimit=self->_vpy+self->_vpheight;
   int xlimit=self->_vpx+self->_vpwidth;

   Edge *activeRoot=NULL;
   int nextAvailableEdge=0;

   int scany;

   int *winding=self->_winding;
   int  numberOfSamples=self->numSamples;
   int  shiftNumberOfSamples=self->sampleSizeShift;
   int  totalActiveEdges=0;
   int  totalActiveVerticalEdgesFullCoverage=0;
   
   for(scany=self->_vpy;scany<ylimit;scany++){
    Edge *edge,*previous=NULL;
    int   unchangedActiveEdges=1;
    
    // increment and remove edges out of range
    for(edge=activeRoot;edge!=NULL;edge=edge->next){
     if(edge->v1.y>scany){
      incrementEdgeForAET(edge,self->_vpx);
      previous=edge;
      
      if(edge->isVertical){
       if(edge->v0.y<scany && edge->v1.y>=(scany+1)){
        if(!edge->isFullCoverage){
         edge->isFullCoverage=1;
         unchangedActiveEdges=0;
         totalActiveVerticalEdgesFullCoverage++;
        }
       }
       else {
        if(edge->isFullCoverage){
         edge->isFullCoverage=0;
         unchangedActiveEdges=0;
         totalActiveVerticalEdgesFullCoverage--;
        }
       }
      }
     }
     else {
      unchangedActiveEdges=0;
      
      totalActiveEdges--;
      if(edge->isVertical && edge->isFullCoverage)
       totalActiveVerticalEdgesFullCoverage--;
      
      removeEdgeFromAET(edge);
      if(previous==NULL)
       activeRoot=edge->next;
      else
       previous->next=edge->next;
     }
    }

     // load more available edges
    for(;nextAvailableEdge<edgeCount;nextAvailableEdge++){
     edge=edges[nextAvailableEdge];
        
     if(edge->v0.y>=(scany+1))
      break;
     
     unchangedActiveEdges=0;
     edge->next=activeRoot;
     activeRoot=edge;
     initEdgeForAET(self,edge,scany);
     totalActiveEdges++;
     
     if(edge->isVertical){
      if(edge->v0.y<scany && edge->v1.y>=(scany+1)){
       edge->isFullCoverage=1;
       totalActiveVerticalEdgesFullCoverage++;
      }
      else {
       edge->isFullCoverage=0;
      }
     }
    }

    if(unchangedActiveEdges){
     if(activeRoot==NULL && nextAvailableEdge==edgeCount)
      break;
      
     if(totalActiveVerticalEdgesFullCoverage==totalActiveEdges){
      CoverageNode *node;
      
      for(node=currentCoverage;node!=NULL;node=node->next){
#if 0
       if(node->scanx<self->_vpx || node->scanx+node->length>xlimit || scany>=ylimit || scany<self->_vpy){
        NSLog(@"drawing out of viewport, node %d %d %d",node->scanx,scany,node->length);
        NSLog(@"viewport=%d %d %d %d",self->_vpx,self->_vpy,self->_vpwidth,self->_vpheight);
        NSLog(@"xlimit=%d,ylimit=%d",xlimit,ylimit);
        }
#endif
       self->_writeCoverageFunction(surface,mask,paint,node->scanx,scany,node->coverage,node->length,self->_blendFunction);
      }
      continue;
     }
    }
    
    int minx=xlimit,maxx=0;
    int *increase=self->_increase;

    for(edge=activeRoot;edge!=NULL;edge=edge->next){
     if(edge->minx>=xlimit){
      maxx=MAX(maxx,xlimit);
      continue;
     }

     O2Float  deltaY=self->samplesDeltaY;
     O2Float  scanFloatY=scany+self->samplesInitialY;
     O2Float  v0y=edge->v0.y;
     O2Float  v1y=edge->v1.y;

     int      belowY=0;
     int      aboveY;
       
     for(;scanFloatY<v0y && belowY<numberOfSamples;scanFloatY+=deltaY)
      belowY++;

     if(scany+1<v1y)
      aboveY=numberOfSamples;
     else {
      aboveY=belowY;
      for(;scanFloatY<v1y && aboveY<numberOfSamples;scanFloatY+=deltaY)
       aboveY++;
     }
      
      // it is possible for the edge to be inside the scanline a tiny bit and below/above first/last sample, skip it
     if(aboveY-belowY==0)
      continue;

     int direction=edge->direction;
     int scanx=edge->minx;
       
     minx=MIN(minx,scanx);

     O2Float normalX=edge->v0.y-edge->v1.y;
     O2Float normalY=edge->v0.x-edge->v1.x;
     O2Float pcxnormal=(scanx-edge->v0.x)*normalX-(scany-edge->v0.y)*normalY;
        
     int *windptr=winding+(scanx<<shiftNumberOfSamples);
            
     O2Float *pre=edge->samples;
            
     for(;;pcxnormal+=normalX,windptr+=numberOfSamples){
      /*
        Some edges do have pcxnormal>edge->maxSample when the normalX is less than zero
        we should be able to eliminate that condition prior to the loop to avoid an iteration.
        
        For now they just end up in the general loop
       */
       
      if(increase[scanx]==INT_MAX)
       increase[scanx]=0;
                       
      if(pcxnormal<=edge->minSample){
        windptr[belowY]+=direction;
                                   
        if(aboveY!=numberOfSamples)
         windptr[aboveY]-=direction;
        else if(belowY==0){
         increase[scanx]+=direction;
         break;
        }
       }
       else {
        int idx=belowY;

         while(idx<aboveY){
          if(pcxnormal<=pre[idx]){
           windptr[idx]+=direction;
           windptr[idx+1]-=direction;
          }
                         
          idx++;
         }
          
        if(aboveY==numberOfSamples){
         // if we overwrote past the last value, undo it, this is cheaper than not writing it
         if(pcxnormal<=pre[idx-1])
          windptr[idx]+=direction;
        }
       }

      scanx++;
      if(scanx==xlimit)
       break;
     }

     maxx=MAX(maxx,scanx);

    }        
    minx=MAX(self->_vpx,minx);
    maxx=MIN(xlimit,maxx+1);
        
    int *maxAdvance=increase+maxx;

    increase+=minx;
    for(;increase<maxAdvance;increase++)               
     if(*increase!=INT_MAX){
      break;
     }
         
 	int accum=0;

    int *windptr=winding+((increase-self->_increase)<<shiftNumberOfSamples);
    int *windend=windptr+numberOfSamples;
    
    CoverageNode *node;
    for(node=currentCoverage;node!=NULL;){
     CoverageNode *next=node->next;
     node->next=freeCoverage;
     freeCoverage=node;
     node=next;
    }
    currentCoverage=NULL;    

    for(;increase<maxAdvance;){
     int total=accum;
     int coverage=0;

     if(fillRuleMask==1){
      do{       
       total+=*windptr;
       
       coverage+=(total&0x01);

       *windptr++=0;
      }while(windptr<windend);
     }
     else {
      do{
       total+=*windptr;
       
       coverage+=total?1:0;

       *windptr++=0;
      }while(windptr<windend);
     }

     int *advance=increase+1;
     for(;advance<maxAdvance;advance++)
      if(*advance!=INT_MAX){
       break;
      }

	    if(coverage>0){

      if(self->alias)
       coverage=256;
      else
       coverage*=self->samplesWeight;
      
      int scanx=increase-self->_increase;
      
      CoverageNode *node;
      
      if(freeCoverage==NULL)
       node=NSZoneMalloc(NULL,sizeof(CoverageNode));
      else {
       node=freeCoverage;
       freeCoverage=freeCoverage->next;
      }
      node->next=currentCoverage;
      currentCoverage=node;
      node->scanx=scanx;
      node->coverage=coverage;
      node->length=(advance-increase);
     }
     
     windend+=(advance-increase)<<shiftNumberOfSamples;
     windptr=windend-numberOfSamples;

     accum+=*increase;
     *increase=INT_MAX;
     increase=advance;
    }
    
    for(node=currentCoverage;node!=NULL;node=node->next){
#if 0
#warning viewport assert enabled
       if(node->scanx<self->_vpx || node->scanx+node->length>xlimit || scany>=ylimit || scany<self->_vpy){
        NSLog(@"drawing out of viewport, node %d %d %d",node->scanx,scany,node->length);
        NSLog(@"viewport=%d %d %d %d",self->_vpx,self->_vpy,self->_vpwidth,self->_vpheight);
        NSLog(@"xlimit=%d,ylimit=%d",xlimit,ylimit);
        }
#endif
     self->_writeCoverageFunction(surface,mask,paint,node->scanx,scany,node->coverage,node->length,self->_blendFunction);
    }
   }
      
   for(;activeRoot!=NULL;activeRoot=activeRoot->next)
    removeEdgeFromAET(activeRoot);

   CoverageNode *node,*next;
   for(node=freeCoverage;node!=NULL;node=next){
    next=node->next;
    NSZoneFree(NULL,node);
   }
   for(node=currentCoverage;node!=NULL;node=next){
    next=node->next;
    NSZoneFree(NULL,node);    
   }
}

void O2DContextClipAndFillEdges(O2Context_builtin *self,int fillRuleMask){
   O2Image *mask=(self->_clipContext!=nil)?self->_clipContext->_surface:nil;
   O2Surface *surface;
   
   if([self->_layerStack count]>0)
    surface=O2LayerGetSurface([self->_layerStack lastObject]);
   else
    surface=self->_surface;
    
   O2DContextFillEdgesOnSurface(self,surface,mask,self->_paint,fillRuleMask);
}

void O2ContextSetupPaintAndBlendMode(O2Context_builtin *self,O2PaintRef paint,O2BlendMode blendMode) {
   RI_ASSERT(blendMode >= kO2BlendModeNormal && blendMode <= kO2BlendModePlusLighter);
   
   self->_blend_argb8u_PRE=NULL;
   self->_writeCoverage_argb8u_PRE=NULL;
   
   O2ContextSetPaint(self,paint);

   O2Float globalAlpha=O2GStateAlpha(O2ContextCurrentGState(self));

   if(O2PaintIsOpaque(self->_paint) && (blendMode==kO2BlendModeNormal) && globalAlpha>=1.0f)
    blendMode=kO2BlendModeCopy;
   
   switch(blendMode){
   
    case kO2BlendModeNormal:
     self->_blend_argb8u_PRE=O2BlendSpanNormal_8888;
     self->_blend_argb32f_PRE=O2BlendSpanNormal_ffff;
     self->_writeCoverage_argb8u_PRE=O2RasterizeWriteCoverageSpan8888_Normal;
     break;
     
	case kO2BlendModeMultiply:
     self->_blend_argb32f_PRE=O2BlendSpanMultiply_ffff;
     break;
     
	case kO2BlendModeScreen:
     self->_blend_argb32f_PRE=O2BlendSpanScreen_ffff;
	 break;

	case kO2BlendModeOverlay:
     self->_blend_argb32f_PRE=O2BlendSpanOverlay_ffff;
     break;
        
	case kO2BlendModeDarken:
     self->_blend_argb32f_PRE=O2BlendSpanDarken_ffff;
     break;

	case kO2BlendModeLighten:
     self->_blend_argb32f_PRE=O2BlendSpanLighten_ffff;
     break;

	case kO2BlendModeColorDodge:
     self->_blend_argb32f_PRE=O2BlendSpanColorDodge_ffff;
     break;
        
	case kO2BlendModeColorBurn:
     self->_blend_argb32f_PRE=O2BlendSpanColorBurn_ffff;
     break;
        
	case kO2BlendModeHardLight:
     self->_blend_argb32f_PRE=O2BlendSpanHardLight_ffff;
     break;
        
	case kO2BlendModeSoftLight:
     self->_blend_argb32f_PRE=O2BlendSpanSoftLight_ffff;
     break;
        
	case kO2BlendModeDifference:
     self->_blend_argb32f_PRE=O2BlendSpanDifference_ffff;
     break;
        
	case kO2BlendModeExclusion:
     self->_blend_argb32f_PRE=O2BlendSpanExclusion_ffff;
     break;
        
	case kO2BlendModeHue:
     self->_blend_argb32f_PRE=O2BlendSpanHue_ffff;
     break; 
        
	case kO2BlendModeSaturation:
     self->_blend_argb32f_PRE=O2BlendSpanSaturation_ffff;
     break;
        
	case kO2BlendModeColor:
     self->_blend_argb32f_PRE=O2BlendSpanColor_ffff;
     break;
        
	case kO2BlendModeLuminosity:
     self->_blend_argb32f_PRE=O2BlendSpanLuminosity_ffff;
     break;
        
	case kO2BlendModeClear:
     self->_blend_argb8u_PRE=O2BlendSpanClear_8888;
     self->_blend_argb32f_PRE=O2BlendSpanClear_ffff;
     break;

	case kO2BlendModeCopy:
     self->_blend_argb8u_PRE=O2BlendSpanCopy_8888;
     self->_blend_argb32f_PRE=O2BlendSpanCopy_ffff;
     self->_writeCoverage_argb8u_PRE=O2RasterizeWriteCoverageSpan8888_Copy;
     break;

	case kO2BlendModeSourceIn:
     self->_blend_argb8u_PRE=O2BlendSpanSourceIn_8888;
     self->_blend_argb32f_PRE=O2BlendSpanSourceIn_ffff;
     break;

	case kO2BlendModeSourceOut:
     self->_blend_argb32f_PRE=O2BlendSpanSourceOut_ffff;
     break;

	case kO2BlendModeSourceAtop:
     self->_blend_argb32f_PRE=O2BlendSpanSourceAtop_ffff;
     break;

	case kO2BlendModeDestinationOver:
     self->_blend_argb32f_PRE=O2BlendSpanDestinationOver_ffff;
     break;

	case kO2BlendModeDestinationIn:
     self->_blend_argb32f_PRE=O2BlendSpanDestinationIn_ffff;
     break;

	case kO2BlendModeDestinationOut:
     self->_blend_argb32f_PRE=O2BlendSpanDestinationOut_ffff;
     break;

	case kO2BlendModeDestinationAtop:
     self->_blend_argb32f_PRE=O2BlendSpanDestinationAtop_ffff;
     break;

	case kO2BlendModeXOR:
     self->_blend_argb8u_PRE=O2BlendSpanXOR_8888;
     self->_blend_argb32f_PRE=O2BlendSpanXOR_ffff;
     break;

	case kO2BlendModePlusDarker:
     self->_blend_argb32f_PRE=O2BlendSpanPlusDarker_ffff;
     break;

	case kO2BlendModePlusLighter:
     self->_blend_argb8u_PRE=O2BlendSpanPlusLighter_8888;
     self->_blend_argb32f_PRE=O2BlendSpanPlusLighter_ffff;
     break;
   }

   if(globalAlpha<1.0f){
    O2Paint *alphaPaint=[[O2Paint_alpha alloc] initWithPaint:self->_paint alpha:globalAlpha];
    O2ContextSetPaint(self,alphaPaint);
    [alphaPaint release];
   }

   BOOL highPrecision = O2ImageGetBitsPerComponent(self->_surface) > 8;

   if(!highPrecision && self->_writeCoverage_argb8u_PRE!=NULL){
    self->_blendFunction=NULL;
    self->_writeCoverageFunction=self->_writeCoverage_argb8u_PRE;
   }
   else if(self->_blend_argb32f_PRE!=NULL){
    self->_blendFunction=self->_blend_argb32f_PRE;
    self->_writeCoverageFunction=O2RasterizeWriteCoverageSpanffff;
   }
   else {
    if(self->_blend_argb8u_PRE!=NULL){
     self->_blendFunction=self->_blend_argb8u_PRE;
     self->_writeCoverageFunction=O2RasterizeWriteCoverageSpan8888;
    }
   }
}

void O2ContextSetPaint(O2Context_builtin *self,O2PaintRef paint) {
   paint=O2PaintRetain(paint);
   O2PaintRelease(self->_paint);
   self->_paint=paint;
}


@end
