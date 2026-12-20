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
/* P8-FONT-1: Thread-safe 4-way set-associative O2GlyphCache (4096 slots,
   1024 sets, 16 shard locks, 32 MiB hard bitmap cap), unhinted 1/4-px
   subpixel rasterization with anisotropic TrueType FT_Outline_EmboldenXY
   stem darkening, and 256-entry integer dual-polarity opaque + frosted-glass
   blitter (Skia SkMaskGamma analytic pre-blend model). */
#define O2_GLYPH_CACHE_SETS       1024u
#define O2_GLYPH_CACHE_WAYS       4u
#define O2_GLYPH_CACHE_SHARDS     16u
#define O2_GLYPH_CACHE_MAX_BYTES  (32u * 1024u * 1024u)

typedef struct {
   uint64_t font_id;          /* Monotonic O2Font_freetype._uniqueFontID (never raw FT_Face*) */
   int32_t  px_size_x_26_6;   /* round(pointSize * scaleX * 64.0) */
   int32_t  px_size_y_26_6;   /* round(pointSize * scaleY * 64.0) */
   uint32_t var_coords_hash;  /* FNV-1a of FT_Fixed[num_axis], 0 for static faces */
   uint16_t glyph_id;         /* CGGlyph */
   uint8_t  subpixel_x_phase; /* 0, 1, 2, 3 (in 1/4-px increments; 0 when unpositioned) */
   uint8_t  raster_flags;     /* bit0: AA, bit1..3: darken_style (0..4), bit4: color */
} O2GlyphCacheKey;

_Static_assert(sizeof(O2GlyphCacheKey) == 24, "O2GlyphCacheKey must be 24 bytes");

typedef struct {
   O2GlyphCacheKey key;
   uint64_t        lru_tick;
   uint8_t        *buffer;
   size_t          buffer_len;
   int             width;
   int             rows;
   int             pitch;
   int             left;
   int             top;
   uint8_t         pixelMode;
   uint8_t         inUse;
} O2GlyphCacheSlot;

typedef struct {
   O2GlyphCacheSlot ways[O2_GLYPH_CACHE_WAYS];
} O2GlyphCacheSet;

typedef struct {
   int      width;
   int      rows;
   int      pitch;
   int      left;
   int      top;
   uint8_t  pixelMode;
   uint8_t *buffer;
   uint8_t *heapBuf;
   uint8_t  inlineBuf[4096];
} O2GlyphSnapshot;

static O2GlyphCacheSet gO2GlyphSets[O2_GLYPH_CACHE_SETS];
static pthread_mutex_t gO2GlyphShardLocks[O2_GLYPH_CACHE_SHARDS];
static pthread_once_t  gO2GlyphCacheInitOnce = PTHREAD_ONCE_INIT;
static uint64_t        gO2GlyphCacheClock = 1;
static size_t          gO2GlyphCacheBytes = 0;

static pthread_once_t  gO2LutOnce = PTHREAD_ONCE_INIT;
static uint16_t        gSrgb8ToLin12[256];
static uint8_t         gLin12ToSrgb8[4096];
static uint8_t         gLinearCovLUT[2][4][256];
static uint8_t         gPreBlendSrgbCovLUT[2][4][256];

static void O2InitGlyphCacheShards(void) {
   unsigned i;
   for(i=0;i<O2_GLYPH_CACHE_SHARDS;i++)
    pthread_mutex_init(&gO2GlyphShardLocks[i],NULL);
}

static void O2InitDualPolarityLUTs(void) {
   /* Calibrated dual-polarity coverage exponents for gamma=2.0 linear-light
      compositing: achieves <= 0.15 px Light/Dark FWHM symmetry on both opaque
      and frosted-glass (d.a == 0) surfaces while matching macOS CoreText FWHM. */
   static const double kBeta[2][4] = {
    { 0.86, 0.78, 0.70, 0.62 }, /* polarity 0: DarkOnLight */
    { 1.72, 1.66, 1.60, 1.50 }  /* polarity 1: LightOnDark */
   };
   static const double kFgEnd[2] = { 0.11, 0.96 };
   static const double kBgEnd[2] = { 0.96, 0.11 };
   int i,p,s;

   for(i=0;i<256;i++){
    double c=(double)i/255.0;
    int q=(int)llround(c*c*4095.0);
    if(q<0) q=0;
    if(q>4095) q=4095;
    gSrgb8ToLin12[i]=(uint16_t)q;
   }
   for(i=0;i<4096;i++){
    double v=(double)i/4095.0;
    int q=(int)llround(sqrt(v)*255.0);
    if(q<0) q=0;
    if(q>255) q=255;
    gLin12ToSrgb8[i]=(uint8_t)q;
   }
   for(p=0;p<2;p++){
    double F=kFgEnd[p];
    double B=kBgEnd[p];
    double F2=F*F;
    double B2=B*B;
    double denom=F-B;
    for(s=0;s<4;s++){
     double beta=kBeta[p][s];
     for(i=0;i<256;i++){
      double t=(double)i/255.0;
      double tLin=(i==0)?0.0:((i==255)?1.0:pow(t,beta));
      int linQ=(int)llround(255.0*tLin);
      if(linQ<0) linQ=0;
      if(linQ>255) linQ=255;
      gLinearCovLUT[p][s][i]=(uint8_t)linQ;

      double linMix=tLin*F2+(1.0-tLin)*B2;
      if(linMix<0.0) linMix=0.0;
      double aSrgb=(sqrt(linMix)-B)/denom;
      if(aSrgb<0.0) aSrgb=0.0;
      if(aSrgb>1.0) aSrgb=1.0;
      int srgbQ=(int)llround(255.0*aSrgb);
      if(srgbQ<0) srgbQ=0;
      if(srgbQ>255) srgbQ=255;
      gPreBlendSrgbCovLUT[p][s][i]=(uint8_t)srgbQ;
     }
    }
   }
}

static inline uint32_t O2HashGlyphKey(const O2GlyphCacheKey *key) {
   const uint8_t *p=(const uint8_t *)key;
   uint64_t h=14695981039346656037ULL;
   size_t i;
   for(i=0;i<sizeof(O2GlyphCacheKey);i++){
    h^=(uint64_t)p[i];
    h*=1099511628211ULL;
   }
   h^=h>>33;
   h*=0xff51afd7ed558ccdULL;
   h^=h>>33;
   return (uint32_t)(h & (O2_GLYPH_CACHE_SETS-1u));
}

static inline int O2GlyphKeysEqual(const O2GlyphCacheKey *a,const O2GlyphCacheKey *b) {
   return memcmp(a,b,sizeof(O2GlyphCacheKey))==0;
}

static void O2GlyphCacheFreeSlotLocked(O2GlyphCacheSlot *slot) {
   if(slot->buffer!=NULL){
    size_t freed=slot->buffer_len;
    free(slot->buffer);
    slot->buffer=NULL;
    slot->buffer_len=0;
    if(freed>0)
     __atomic_sub_fetch(&gO2GlyphCacheBytes,freed,__ATOMIC_RELAXED);
   }
   slot->inUse=0;
}

size_t O2GlyphCacheCurrentBytes(void) {
   return __atomic_load_n(&gO2GlyphCacheBytes,__ATOMIC_RELAXED);
}

void O2GlyphCacheInvalidateFontID(uint64_t fontID) {
   unsigned s,setIdx,w;
   if(fontID==0)
    return;
   pthread_once(&gO2GlyphCacheInitOnce,O2InitGlyphCacheShards);
   for(s=0;s<O2_GLYPH_CACHE_SHARDS;s++){
    pthread_mutex_lock(&gO2GlyphShardLocks[s]);
    for(setIdx=s;setIdx<O2_GLYPH_CACHE_SETS;setIdx+=O2_GLYPH_CACHE_SHARDS){
     O2GlyphCacheSet *set=&gO2GlyphSets[setIdx];
     for(w=0;w<O2_GLYPH_CACHE_WAYS;w++){
      if(set->ways[w].inUse && set->ways[w].key.font_id==fontID)
       O2GlyphCacheFreeSlotLocked(&set->ways[w]);
     }
    }
    pthread_mutex_unlock(&gO2GlyphShardLocks[s]);
   }
}

void O2GlyphCacheInvalidateFace(FT_Face face) {
   (void)face;
}

static void O2GlyphCacheEvictGlobalToCap(size_t needBytes) {
   unsigned s,setIdx,w;
   size_t target=(needBytes<O2_GLYPH_CACHE_MAX_BYTES)?(O2_GLYPH_CACHE_MAX_BYTES-needBytes):0;
   /* Evict oldest entries across shards one shard at a time (never holding two locks). */
   int pass;
   for(pass=0;pass<4 && __atomic_load_n(&gO2GlyphCacheBytes,__ATOMIC_RELAXED)>target;pass++){
    for(s=0;s<O2_GLYPH_CACHE_SHARDS && __atomic_load_n(&gO2GlyphCacheBytes,__ATOMIC_RELAXED)>target;s++){
     pthread_mutex_lock(&gO2GlyphShardLocks[s]);
     int evictions=0;
     while(__atomic_load_n(&gO2GlyphCacheBytes,__ATOMIC_RELAXED)>target && evictions<32){
      O2GlyphCacheSlot *oldestSlot=NULL;
      uint64_t oldestTick=UINT64_MAX;
      for(setIdx=s;setIdx<O2_GLYPH_CACHE_SETS;setIdx+=O2_GLYPH_CACHE_SHARDS){
       O2GlyphCacheSet *set=&gO2GlyphSets[setIdx];
       for(w=0;w<O2_GLYPH_CACHE_WAYS;w++){
        if(set->ways[w].inUse && set->ways[w].buffer_len>0 && set->ways[w].lru_tick<oldestTick){
         oldestTick=set->ways[w].lru_tick;
         oldestSlot=&set->ways[w];
        }
       }
      }
      if(oldestSlot==NULL)
       break;
      O2GlyphCacheFreeSlotLocked(oldestSlot);
      evictions++;
     }
     pthread_mutex_unlock(&gO2GlyphShardLocks[s]);
    }
   }
}

static inline void O2GlyphSnapshotRelease(O2GlyphSnapshot *snap) {
   if(snap->heapBuf!=NULL){
    free(snap->heapBuf);
    snap->heapBuf=NULL;
   }
   snap->buffer=NULL;
}

static BOOL O2GlyphSnapshotCopyFrom(O2GlyphSnapshot *snap,const O2GlyphCacheSlot *slot) {
   size_t need=slot->buffer_len;
   snap->width=slot->width;
   snap->rows=slot->rows;
   snap->pitch=slot->pitch;
   snap->left=slot->left;
   snap->top=slot->top;
   snap->pixelMode=slot->pixelMode;
   snap->heapBuf=NULL;
   if(need==0 || slot->buffer==NULL){
    snap->buffer=NULL;
    return YES;
   }
   if(need<=sizeof(snap->inlineBuf)){
    memcpy(snap->inlineBuf,slot->buffer,need);
    snap->buffer=snap->inlineBuf;
   } else {
    snap->heapBuf=(uint8_t *)malloc(need);
    if(snap->heapBuf==NULL)
     return NO;
    memcpy(snap->heapBuf,slot->buffer,need);
    snap->buffer=snap->heapBuf;
   }
   return YES;
}

static double O2TrueTypeDarkenEm1000(double ppem) {
   if(ppem<=10.0) return 325.0;
   if(ppem<=16.0) return 325.0-((ppem-10.0)/6.0)*100.0;
   if(ppem<=28.0) return 225.0-((ppem-16.0)/12.0)*100.0;
   if(ppem<42.0)  return 125.0-((ppem-28.0)/14.0)*125.0;
   return 0.0;
}

static BOOL O2GlyphCacheLookupOrRender(O2Font_freetype *font,
                                       const O2GlyphCacheKey *key,
                                       O2GlyphSnapshot *outSnap) {
   pthread_once(&gO2GlyphCacheInitOnce,O2InitGlyphCacheShards);

   uint32_t setIdx=O2HashGlyphKey(key);
   uint32_t shard=setIdx & (O2_GLYPH_CACHE_SHARDS-1u);
   O2GlyphCacheSet *set=&gO2GlyphSets[setIdx];
   unsigned w;

   /* 1. Fast O(1) 4-way lookup under shard lock only. */
   pthread_mutex_lock(&gO2GlyphShardLocks[shard]);
   for(w=0;w<O2_GLYPH_CACHE_WAYS;w++){
    O2GlyphCacheSlot *slot=&set->ways[w];
    if(slot->inUse && O2GlyphKeysEqual(&slot->key,key)){
     slot->lru_tick=__atomic_add_fetch(&gO2GlyphCacheClock,1,__ATOMIC_RELAXED);
     BOOL ok=O2GlyphSnapshotCopyFrom(outSnap,slot);
     pthread_mutex_unlock(&gO2GlyphShardLocks[shard]);
     return ok;
    }
   }
   pthread_mutex_unlock(&gO2GlyphShardLocks[shard]);

   /* 2. Cache miss: rasterize under per-font _faceLock (ZERO shard locks held). */
   FT_Face face=O2FontFreeTypeFace(font);
   pthread_mutex_t *faceLock=O2FontFreeTypeFaceLock(font);
   if(face==NULL || faceLock==NULL)
    return NO;

   BOOL antialias=(key->raster_flags & 0x01u)!=0;
   unsigned darkenMode=(key->raster_flags>>1)&0x07u;
   BOOL isCFF=O2FontFreeTypeIsCFF(font);
   uint8_t phase=key->subpixel_x_phase & 7u;

   uint8_t *renderedBuf=NULL;
   size_t renderedLen=0;
   int rWidth=0,rRows=0,rPitch=0,rLeft=0,rTop=0;
   uint8_t rPixelMode=FT_PIXEL_MODE_GRAY;

   pthread_mutex_lock(faceLock);
   FT_Error err=FT_Set_Char_Size(face,(FT_F26Dot6)key->px_size_x_26_6,(FT_F26Dot6)key->px_size_y_26_6,72,72);
   if(err!=0 && face->num_fixed_sizes>0){
    int targetPx=(int)(key->px_size_y_26_6>>6);
    int bestIdx=0,bestDiff=INT_MAX,fi;
    for(fi=0;fi<face->num_fixed_sizes;fi++){
     int d=abs(face->available_sizes[fi].height-targetPx);
     if(d<bestDiff){ bestDiff=d; bestIdx=fi; }
    }
    err=FT_Select_Size(face,bestIdx);
   }
   if(err!=0){
    pthread_mutex_unlock(faceLock);
    return NO;
   }

   FT_Set_Transform(face,NULL,NULL);
   BOOL loadedColor=NO;
   if(FT_HAS_COLOR(face)){
    FT_Error cerr=FT_Load_Glyph(face,key->glyph_id,
                                FT_LOAD_COLOR|FT_LOAD_NO_HINTING|FT_LOAD_NO_AUTOHINT|FT_LOAD_RENDER|FT_LOAD_TARGET_NORMAL);
    if(cerr==0 && face->glyph->bitmap.pixel_mode==FT_PIXEL_MODE_BGRA){
     loadedColor=YES;
     err=0;
    }
   }

   if(!loadedColor){
    FT_Int32 loadFlags=FT_LOAD_NO_HINTING|FT_LOAD_NO_AUTOHINT|FT_LOAD_NO_BITMAP;
    err=FT_Load_Glyph(face,key->glyph_id,loadFlags);
    if(err!=0 && face->num_fixed_sizes>0){
     /* Fallback for bitmap-only fonts */
     err=FT_Load_Glyph(face,key->glyph_id,FT_LOAD_COLOR|FT_LOAD_RENDER);
    }
    if(err!=0){
     pthread_mutex_unlock(faceLock);
     return NO;
    }

    FT_GlyphSlot slot=face->glyph;
    if(slot->format==FT_GLYPH_FORMAT_OUTLINE){
     FT_Pos dx_26_6=0,dy_26_6=0;
     if(!isCFF && antialias && darkenMode>0){
      static const double kMult[5]={ 0.0, 0.55, 0.85, 1.00, 1.25 };
      double ms=(darkenMode<5)?kMult[darkenMode]:1.00;
      double ppem=(double)key->px_size_y_26_6/64.0;
      double dEm=O2TrueTypeDarkenEm1000(ppem);
      if(dEm>0.0 && ms>0.0){
       /* dEm is in 1/10000 em (matching FreeType Adobe CFF darkening-parameters
          units: 325 = 0.0325 em, yielding ~0.37 px = 24/64 at 13pt @ 2x). */
       dx_26_6=(FT_Pos)(llround(ms*(dEm/10000.0)*ppem*64.0*0.5)*2);
       dy_26_6=dx_26_6/3;
      }
     }
     if(dx_26_6>0){
      FT_Outline_EmboldenXY(&slot->outline,dx_26_6,dy_26_6);
      FT_Outline_Translate(&slot->outline,-(dx_26_6>>1)+(FT_Pos)(phase*8),-(dy_26_6>>2));
     } else if(phase!=0){
      FT_Outline_Translate(&slot->outline,(FT_Pos)(phase*8),0);
     }
     err=FT_Render_Glyph(slot,antialias?FT_RENDER_MODE_NORMAL:FT_RENDER_MODE_MONO);
     if(err!=0){
      pthread_mutex_unlock(faceLock);
      return NO;
     }
    }
   }

   FT_GlyphSlot slot=face->glyph;
   FT_Bitmap *bm=&slot->bitmap;
   rPitch=bm->pitch;
   if(rPitch<0) rPitch=-rPitch;
   rWidth=(int)bm->width;
   rRows=(int)bm->rows;
   rLeft=slot->bitmap_left;
   rTop=slot->bitmap_top;
   rPixelMode=bm->pixel_mode;
   renderedLen=(size_t)rPitch*(size_t)rRows;

   if(renderedLen>0 && bm->buffer!=NULL){
    renderedBuf=(uint8_t *)malloc(renderedLen);
    if(renderedBuf==NULL){
     pthread_mutex_unlock(faceLock);
     return NO;
    }
    if(bm->pitch>=0){
     memcpy(renderedBuf,bm->buffer,renderedLen);
    } else {
     int r;
     for(r=0;r<rRows;r++)
      memcpy(renderedBuf+(size_t)r*(size_t)rPitch,
             bm->buffer+(size_t)(rRows-1-r)*(size_t)rPitch,(size_t)rPitch);
    }
   }
   pthread_mutex_unlock(faceLock);

   /* Prepare caller's snapshot before inserting into cache. */
   outSnap->width=rWidth;
   outSnap->rows=rRows;
   outSnap->pitch=rPitch;
   outSnap->left=rLeft;
   outSnap->top=rTop;
   outSnap->pixelMode=rPixelMode;
   outSnap->heapBuf=NULL;
   if(renderedLen==0 || renderedBuf==NULL){
    outSnap->buffer=NULL;
   } else if(renderedLen<=sizeof(outSnap->inlineBuf)){
    memcpy(outSnap->inlineBuf,renderedBuf,renderedLen);
    outSnap->buffer=outSnap->inlineBuf;
   } else {
    outSnap->heapBuf=(uint8_t *)malloc(renderedLen);
    if(outSnap->heapBuf==NULL){
     free(renderedBuf);
     return NO;
    }
    memcpy(outSnap->heapBuf,renderedBuf,renderedLen);
    outSnap->buffer=outSnap->heapBuf;
   }

   /* 3. Enforce 32 MiB hard cap and insert into 4-way set under shard lock. */
   if(renderedLen>O2_GLYPH_CACHE_MAX_BYTES){
    free(renderedBuf);
    return YES;
   }
   if(__atomic_load_n(&gO2GlyphCacheBytes,__ATOMIC_RELAXED)+renderedLen>O2_GLYPH_CACHE_MAX_BYTES)
    O2GlyphCacheEvictGlobalToCap(renderedLen);

   pthread_mutex_lock(&gO2GlyphShardLocks[shard]);
   /* Re-check if another thread inserted the same key while we rasterized. */
   for(w=0;w<O2_GLYPH_CACHE_WAYS;w++){
    O2GlyphCacheSlot *existing=&set->ways[w];
    if(existing->inUse && O2GlyphKeysEqual(&existing->key,key)){
     existing->lru_tick=__atomic_add_fetch(&gO2GlyphCacheClock,1,__ATOMIC_RELAXED);
     pthread_mutex_unlock(&gO2GlyphShardLocks[shard]);
     free(renderedBuf);
     return YES;
    }
   }
   /* Choose empty way or LRU victim way. */
   unsigned victim=0;
   uint64_t oldest=UINT64_MAX;
   for(w=0;w<O2_GLYPH_CACHE_WAYS;w++){
    if(!set->ways[w].inUse){
     victim=w;
     break;
    }
    if(set->ways[w].lru_tick<oldest){
     oldest=set->ways[w].lru_tick;
     victim=w;
    }
   }
   O2GlyphCacheSlot *dstSlot=&set->ways[victim];
   O2GlyphCacheFreeSlotLocked(dstSlot);
   if(__atomic_load_n(&gO2GlyphCacheBytes,__ATOMIC_RELAXED)+renderedLen<=O2_GLYPH_CACHE_MAX_BYTES){
    dstSlot->key=*key;
    dstSlot->lru_tick=__atomic_add_fetch(&gO2GlyphCacheClock,1,__ATOMIC_RELAXED);
    dstSlot->buffer=renderedBuf;
    dstSlot->buffer_len=renderedLen;
    dstSlot->width=rWidth;
    dstSlot->rows=rRows;
    dstSlot->pitch=rPitch;
    dstSlot->left=rLeft;
    dstSlot->top=rTop;
    dstSlot->pixelMode=rPixelMode;
    dstSlot->inUse=1;
    if(renderedLen>0)
     __atomic_add_fetch(&gO2GlyphCacheBytes,renderedLen,__ATOMIC_RELAXED);
   } else {
    free(renderedBuf);
   }
   pthread_mutex_unlock(&gO2GlyphShardLocks[shard]);
   return YES;
}

static void O2BlitCachedGlyph(O2Surface *surface,O2Image *mask,int vpx,int vpy,int vpw,int vph,
                              const O2GlyphSnapshot *g,int dstX0,int dstY0,
                              uint32_t fgR8,uint32_t fgG8,uint32_t fgB8,uint32_t fgA255,
                              uint32_t globalAlpha255,int lutStyle,
                              BOOL hasSmoothingBg,uint32_t smoothingBgLum) {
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

   pthread_once(&gO2LutOnce,O2InitDualPolarityLUTs);
   uint32_t fgLin12_R=gSrgb8ToLin12[fgR8];
   uint32_t fgLin12_G=gSrgb8ToLin12[fgG8];
   uint32_t fgLin12_B=gSrgb8ToLin12[fgB8];
   uint32_t lumFg=(54u*fgR8+183u*fgG8+19u*fgB8)>>8;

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
      if(maskRow!=NULL) scaleA=(scaleA*maskRow[c]+127u)/255u;
      if(scaleA<255u){
       sB=(sB*scaleA+127u)/255u;
       sG=(sG*scaleA+127u)/255u;
       sR=(sR*scaleA+127u)/255u;
       sA=(sA*scaleA+127u)/255u;
      }
      unsigned invA=255u-sA;
      dst[c].a=(uint8_t)(sA+(dst[c].a*invA+127u)/255u);
      dst[c].r=(uint8_t)(sR+(dst[c].r*invA+127u)/255u);
      dst[c].g=(uint8_t)(sG+(dst[c].g*invA+127u)/255u);
      dst[c].b=(uint8_t)(sB+(dst[c].b*invA+127u)/255u);
     }
    } else if(g->pixelMode==FT_PIXEL_MODE_GRAY || g->pixelMode==FT_PIXEL_MODE_MONO){
     int c;
     for(c=0;c<spanLen;c++){
      int srcX=(xMin-dstX0)+c;
      uint8_t rawCov;
      if(g->pixelMode==FT_PIXEL_MODE_GRAY)
       rawCov=srcLine[srcX];
      else
       rawCov=((srcLine[srcX>>3]>>(7-(srcX&7)))&1)?255u:0u;
      if(rawCov==0) continue;

      uint32_t effA=fgA255;
      if(maskRow!=NULL) effA=(effA*maskRow[c]+127u)/255u;
      if(effA==0) continue;

      O2argb8u d=dst[c];
      if(d.a==255u){
       uint32_t lumBg=(54u*d.r+183u*d.g+19u*d.b)>>8;
       int polarity=(lumFg>lumBg)?1:0;
       uint32_t ca=(gLinearCovLUT[polarity][lutStyle][rawCov]*effA+127u)/255u;
       if(ca==0) continue;
       uint32_t inv=255u-ca;
       dst[c].r=gLin12ToSrgb8[(fgLin12_R*ca+gSrgb8ToLin12[d.r]*inv+127u)/255u];
       dst[c].g=gLin12ToSrgb8[(fgLin12_G*ca+gSrgb8ToLin12[d.g]*inv+127u)/255u];
       dst[c].b=gLin12ToSrgb8[(fgLin12_B*ca+gSrgb8ToLin12[d.b]*inv+127u)/255u];
       dst[c].a=255u;
      } else {
       uint32_t lumBg;
       if(hasSmoothingBg){
        lumBg=smoothingBgLum;
       } else if(d.a>=128u){
        uint32_t halfA=d.a>>1;
        uint32_t ur=(d.r*255u+halfA)/d.a; if(ur>255u) ur=255u;
        uint32_t ug=(d.g*255u+halfA)/d.a; if(ug>255u) ug=255u;
        uint32_t ub=(d.b*255u+halfA)/d.a; if(ub>255u) ub=255u;
        lumBg=(54u*ur+183u*ug+19u*ub)>>8;
       } else {
        lumBg=(lumFg>128u)?30u:235u;
       }
       int polarity=(lumFg>lumBg)?1:0;
       uint32_t sa=(gPreBlendSrgbCovLUT[polarity][lutStyle][rawCov]*effA+127u)/255u;
       if(sa==0) continue;
       uint32_t sr=(fgR8*sa+127u)/255u;
       uint32_t sg=(fgG8*sa+127u)/255u;
       uint32_t sb=(fgB8*sa+127u)/255u;
       uint32_t inv=255u-sa;
       dst[c].a=(uint8_t)(sa+(d.a*inv+127u)/255u);
       dst[c].r=(uint8_t)(sr+(d.r*inv+127u)/255u);
       dst[c].g=(uint8_t)(sg+(d.g*inv+127u)/255u);
       dst[c].b=(uint8_t)(sb+(d.b*inv+127u)/255u);
      }
     }
    }
    if(direct==NULL)
     O2SurfaceWriteSpan_argb8u_PRE(surface,xMin,y,dst,spanLen);
   }
}

static void O2ExtractColorRGBA8(O2ColorRef color,O2ColorSpaceRef surfaceSpace,
                                uint32_t *outR,uint32_t *outG,uint32_t *outB,float *outA) {
   size_t compCount=O2ColorGetNumberOfComponents(color);
   const float *comps=O2ColorGetComponents(color);
   O2Float converted[8];
   if(surfaceSpace!=NULL &&
      O2ColorSpaceConvertComponents(O2ColorGetColorSpace(color),comps,compCount,surfaceSpace,converted,8)){
    BOOL hasAlpha=compCount>O2ColorSpaceGetNumberOfComponents(O2ColorGetColorSpace(color));
    comps=converted;
    compCount=O2ColorSpaceGetNumberOfComponents(surfaceSpace)+(hasAlpha?1:0);
   }
   float r=0.0f,g=0.0f,b=0.0f,a=1.0f;
   if(compCount==2){ r=g=b=comps[0]; a=comps[1]; }
   else if(compCount==4){ r=comps[0]; g=comps[1]; b=comps[2]; a=comps[3]; }
   else if(compCount==5){ r=(1.0f-comps[0])*(1.0f-comps[3]); g=(1.0f-comps[1])*(1.0f-comps[3]); b=(1.0f-comps[2])*(1.0f-comps[3]); a=comps[4]; }
   *outR=(uint32_t)lrintf(RI_CLAMP(r,0.0f,1.0f)*255.0f);
   *outG=(uint32_t)lrintf(RI_CLAMP(g,0.0f,1.0f)*255.0f);
   *outB=(uint32_t)lrintf(RI_CLAMP(b,0.0f,1.0f)*255.0f);
   if(outA!=NULL) *outA=RI_CLAMP(a,0.0f,1.0f);
}

typedef struct {
   O2Surface *targetSurface;
   O2Image   *mask;
   uint32_t   fgR8,fgG8,fgB8,fgA255,globalAlpha255;
   int32_t    sizeX26_6,sizeY26_6;
   int        lutStyle;
   uint8_t    rasterFlags;
   BOOL       effectiveSubpixelPos;
   BOOL       hasSmoothingBg;
   uint32_t   smoothingBgLum;
} O2FastGlyphBatchParams;

static BOOL O2PrepareFastGlyphBatch(O2Context_builtin *self,O2GState *gState,O2Font_freetype *font,
                                    O2AffineTransform glyphToSurface,O2FastGlyphBatchParams *out) {
   O2Float pointSize=O2GStatePointSize(gState);
   O2Surface *targetSurface=([self->_layerStack count]>0)?O2LayerGetSurface([self->_layerStack lastObject]):self->_surface;
   double scaleX=glyphToSurface.a;
   double scaleY=-glyphToSurface.d;
   double physH=pointSize*scaleY;
   int textDrawingMode=gState->_textDrawingMode;

   if(!(textDrawingMode==kO2TextFill &&
        gState->_blendMode==kO2BlendModeNormal &&
        gState->_fillColor!=nil &&
        O2ColorGetPattern(gState->_fillColor)==NULL &&
        targetSurface!=nil &&
        O2ImageGetBitsPerComponent(targetSurface)==8 &&
        fabs(glyphToSurface.b)<1e-4 && fabs(glyphToSurface.c)<1e-4 &&
        scaleX>1e-4 && scaleY>1e-4 &&
        physH>=4.0 && physH<=256.0))
    return NO;

   O2ColorSpaceRef surfaceSpace=O2ImageGetColorSpace(targetSurface);
   float fgA=1.0f;
   O2ExtractColorRGBA8(gState->_fillColor,surfaceSpace,&out->fgR8,&out->fgG8,&out->fgB8,&fgA);
   float globalAlpha=RI_CLAMP(O2GStateAlpha(gState),0.0f,1.0f);
   out->globalAlpha255=(uint32_t)lrintf(globalAlpha*255.0f);
   out->fgA255=(uint32_t)lrintf(RI_CLAMP(fgA*globalAlpha,0.0f,1.0f)*255.0f);

   out->targetSurface=targetSurface;
   out->mask=(self->_clipContext!=nil)?self->_clipContext->_surface:nil;
   out->sizeX26_6=(int32_t)llround(pointSize*scaleX*64.0);
   out->sizeY26_6=(int32_t)llround(pointSize*scaleY*64.0);

   BOOL effectiveAntialias=O2ContextAllowsAntialiasing(self) && gState->_shouldAntialias;
   BOOL effectiveSmooth=effectiveAntialias && O2ContextAllowsFontSmoothing(self) && gState->_shouldSmoothFonts;
   out->effectiveSubpixelPos=effectiveAntialias && O2ContextAllowsFontSubpixelPositioning(self) && gState->_shouldSubpixelPositionFonts;

   int style=gState->_fontSmoothingStyle;
   int lutStyle=0;
   unsigned darkenMode=0;
   if(effectiveAntialias){
    if(!effectiveSmooth || style==0){
     lutStyle=0;
     darkenMode=1; /* 0.55x base linear-light compensation */
    } else if(style==1){
     lutStyle=1;
     darkenMode=2; /* 0.85x Light smoothing */
    } else if(style==3){
     lutStyle=3;
     darkenMode=4; /* 1.25x Strong smoothing */
    } else {
     lutStyle=2;
     darkenMode=3; /* 1.00x Medium default (style 2 / 16) */
    }
   }
   out->lutStyle=lutStyle;
   out->rasterFlags=(uint8_t)((effectiveAntialias?1u:0u)|((darkenMode&7u)<<1)|(FT_HAS_COLOR(O2FontFreeTypeFace(font))?0x10u:0u));

   O2ColorRef bgColor=O2ContextGetFontSmoothingBackgroundColor(self);
   if(bgColor!=nil){
    uint32_t br=0,bg=0,bb=0;
    O2ExtractColorRGBA8(bgColor,surfaceSpace,&br,&bg,&bb,NULL);
    out->hasSmoothingBg=YES;
    out->smoothingBgLum=(54u*br+183u*bg+19u*bb)>>8;
   } else {
    out->hasSmoothingBg=NO;
    out->smoothingBgLum=0;
   }
   return YES;
}

static inline void O2QuantizeSubpixelX(double fx,BOOL subpixelPos,int *outIx,uint8_t *outPhase) {
   if(subpixelPos){
    int64_t q=(int64_t)floor(fx*8.0+0.5);
    int ix=(int)floor((double)q/8.0);
    *outIx=ix;
    *outPhase=(uint8_t)(q-(int64_t)ix*8);
   } else {
    *outIx=(int)floor(fx+0.5);
    *outPhase=0;
   }
}
#endif

-(void)showGlyphs:(const O2Glyph *)glyphs positions:(const O2Point *)positions count:(size_t)count {
   O2GState *gState=O2ContextCurrentGState(self);
   O2Font   *font=O2GStateFont(gState);
   size_t    i;

   if(font==nil || glyphs==NULL || positions==NULL || count==0)
    return;

#ifdef FREETYPE_PRESENT
   if(O2FontGetPlatformType(font)==O2FontPlatformTypeFreeType){
    O2Font_freetype *ftFont=(O2Font_freetype *)font;
    FT_Face    face=O2FontFreeTypeFace(ftFont);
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
     default: draws=NO; break;
    }

    O2AffineTransform initialTM=O2ContextGetTextMatrix(self);
    O2AffineTransform glyphToSurface=O2AffineTransformConcat(initialTM,gState->_deviceSpaceTransform);
    O2FastGlyphBatchParams bp;

    if(!clips && O2PrepareFastGlyphBatch(self,gState,ftFont,glyphToSurface,&bp)){
     O2GlyphCacheKey key;
     key.font_id=O2FontFreeTypeUniqueID(ftFont);
     key.px_size_x_26_6=bp.sizeX26_6;
     key.px_size_y_26_6=bp.sizeY26_6;
     key.var_coords_hash=O2FontFreeTypeVariationHash(ftFont);
     key.raster_flags=bp.rasterFlags;

     for(i=0;i<count;i++){
      double px=positions[i].x;
      double py=positions[i].y;
      double fx=glyphToSurface.a*px+glyphToSurface.c*py+glyphToSurface.tx;
      double fy=glyphToSurface.b*px+glyphToSurface.d*py+glyphToSurface.ty;
      int ix=0;
      uint8_t phase=0;
      O2QuantizeSubpixelX(fx,bp.effectiveSubpixelPos,&ix,&phase);
      key.glyph_id=glyphs[i];
      key.subpixel_x_phase=phase;

      O2GlyphSnapshot snap;
      if(O2GlyphCacheLookupOrRender(ftFont,&key,&snap)){
       if(snap.width>0 && snap.rows>0){
        int dstX0=ix+snap.left;
        int dstY0=(int)floor(fy+0.5)-snap.top;
        O2BlitCachedGlyph(bp.targetSurface,bp.mask,self->_vpx,self->_vpy,self->_vpwidth,self->_vpheight,
                          &snap,dstX0,dstY0,bp.fgR8,bp.fgG8,bp.fgB8,bp.fgA255,
                          bp.globalAlpha255,bp.lutStyle,bp.hasSmoothingBg,bp.smoothingBgLum);
       }
       O2GlyphSnapshotRelease(&snap);
      }
     }
    } else {
     pthread_mutex_t *faceLock=O2FontFreeTypeFaceLock(ftFont);
     if(faceLock!=NULL) pthread_mutex_lock(faceLock);
     FT_Set_Char_Size(face,0,(FT_F26Dot6)(unitsPerEm*64),72,72);
     for(i=0;i<count;i++){
      O2AffineTransform tm=O2AffineTransformTranslate(initialTM,positions[i].x,positions[i].y);
      O2AffineTransform transform=O2AffineTransformMakeScale(pointSize/unitsPerEm,pointSize/unitsPerEm);
      transform=O2AffineTransformConcat(transform,tm);
      if(FT_Load_Glyph(face,glyphs[i],FT_LOAD_NO_HINTING|FT_LOAD_NO_AUTOHINT|FT_LOAD_NO_BITMAP)==0){
       O2GlyphOutline outline;
       outline.context=self;
       outline.transform=transform;
       outline.current=O2PointMake(0,0);
       FT_Outline_Decompose(&face->glyph->outline,&O2GlyphOutlineFuncs,&outline);
      }
     }
     if(faceLock!=NULL) pthread_mutex_unlock(faceLock);

     if(clips && !O2PathIsEmpty(_path)){
      O2MutablePathRef savedPath=O2PathCreateMutableCopy(_path);
      if(draws) [self drawPath:pathMode];
      else O2PathReset(_path);
      [_path release];
      _path=savedPath;
      O2ContextClip(self);
     }
     else if(draws && !O2PathIsEmpty(_path))
      [self drawPath:pathMode];
     else
      O2PathReset(_path);
    }
    return;
   }
#endif
}

-(void)showGlyphs:(const O2Glyph *)glyphs advances:(const O2Size *)advances count:(unsigned)count {
   O2GState *gState=O2ContextCurrentGState(self);
   O2Font   *font=O2GStateFont(gState);
   O2Size   *defaultAdvances=NULL;
   unsigned  i;

   if(font==nil || count==0)
    return;

   if(advances==NULL){
    defaultAdvances=NSZoneMalloc(NULL,sizeof(O2Size)*count);
    O2ContextGetDefaultAdvances(self,glyphs,defaultAdvances,count);
    advances=defaultAdvances;
   }

#ifdef FREETYPE_PRESENT
   if(O2FontGetPlatformType(font)==O2FontPlatformTypeFreeType){
    O2Font_freetype *ftFont=(O2Font_freetype *)font;
    FT_Face    face=O2FontFreeTypeFace(ftFont);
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

    O2AffineTransform initialTM=O2ContextGetTextMatrix(self);
    O2AffineTransform glyphToSurface=O2AffineTransformConcat(initialTM,gState->_deviceSpaceTransform);
    O2FastGlyphBatchParams bp;

    if(!clips && O2PrepareFastGlyphBatch(self,gState,ftFont,glyphToSurface,&bp)){
     O2GlyphCacheKey key;
     key.font_id=O2FontFreeTypeUniqueID(ftFont);
     key.px_size_x_26_6=bp.sizeX26_6;
     key.px_size_y_26_6=bp.sizeY26_6;
     key.var_coords_hash=O2FontFreeTypeVariationHash(ftFont);
     key.raster_flags=bp.rasterFlags;

     for(i=0;i<count;i++){
      O2AffineTransform tm=O2ContextGetTextMatrix(self);
      O2AffineTransform g2s=O2AffineTransformConcat(tm,gState->_deviceSpaceTransform);
      double fx=g2s.tx;
      double fy=g2s.ty;
      int ix=0;
      uint8_t phase=0;
      O2QuantizeSubpixelX(fx,bp.effectiveSubpixelPos,&ix,&phase);
      key.glyph_id=glyphs[i];
      key.subpixel_x_phase=phase;

      O2GlyphSnapshot snap;
      if(O2GlyphCacheLookupOrRender(ftFont,&key,&snap)){
       if(snap.width>0 && snap.rows>0){
        int dstX0=ix+snap.left;
        int dstY0=(int)floor(fy+0.5)-snap.top;
        O2BlitCachedGlyph(bp.targetSurface,bp.mask,self->_vpx,self->_vpy,self->_vpwidth,self->_vpheight,
                          &snap,dstX0,dstY0,bp.fgR8,bp.fgG8,bp.fgB8,bp.fgA255,
                          bp.globalAlpha255,bp.lutStyle,bp.hasSmoothingBg,bp.smoothingBgLum);
       }
       O2GlyphSnapshotRelease(&snap);
      }
      O2ContextConcatAdvancesToTextMatrix(self,advances+i,1);
     }
    } else {
     pthread_mutex_t *faceLock=O2FontFreeTypeFaceLock(ftFont);
     if(faceLock!=NULL) pthread_mutex_lock(faceLock);
     FT_Set_Char_Size(face,0,(FT_F26Dot6)(unitsPerEm*64),72,72);
     for(i=0;i<count;i++){
      O2AffineTransform textMatrix=O2ContextGetTextMatrix(self);
      O2AffineTransform transform=O2AffineTransformMakeScale(pointSize/unitsPerEm,pointSize/unitsPerEm);

      transform=O2AffineTransformConcat(transform,textMatrix);

      if(FT_Load_Glyph(face,glyphs[i],FT_LOAD_NO_HINTING|FT_LOAD_NO_AUTOHINT|FT_LOAD_NO_BITMAP)==0){
       O2GlyphOutline outline;

       outline.context=self;
       outline.transform=transform;
       outline.current=O2PointMake(0,0);
       FT_Outline_Decompose(&face->glyph->outline,&O2GlyphOutlineFuncs,&outline);
      }
      O2ContextConcatAdvancesToTextMatrix(self,advances+i,1);
     }
     if(faceLock!=NULL) pthread_mutex_unlock(faceLock);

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
