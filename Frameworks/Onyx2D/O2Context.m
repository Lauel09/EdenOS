/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Onyx2D/O2Context.h>
#import <Onyx2D/O2Context_builtin.h>
#import <Onyx2D/O2GraphicsState.h>
#import <Onyx2D/O2Color.h>
#import <Onyx2D/O2ColorSpace.h>
#import <Onyx2D/O2MutablePath.h>
#import <Onyx2D/O2Layer.h>
#import <Onyx2D/O2PDFPage.h>
#import <Onyx2D/O2ClipPhase.h>
#import <Onyx2D/O2Exceptions.h>
#import <Onyx2D/O2Surface.h>
#import <Onyx2D/O2Surface_blur.h>
#import <Foundation/NSBundle.h>
#import <Foundation/NSArray.h>
#import "O2Encoding.h"
#import "O2PDFCharWidths.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

void O2ContextDefaultShowText(O2ContextRef self,const char *text,unsigned length);

@implementation O2Context

static NSMutableArray *possibleContextClasses=nil;

+(void)initialize {
   if(possibleContextClasses==nil){
    possibleContextClasses=[NSMutableArray new];
    
    [possibleContextClasses addObject:@"O2Context_gdi"];
    [possibleContextClasses addObject:@"O2Context_builtin"];
    [possibleContextClasses addObject:@"O2Context_builtin_gdi"];
    [possibleContextClasses addObject:@"O2Context_cairo"];
    
    NSArray *allPaths=[[NSBundle bundleForClass:self] pathsForResourcesOfType:@"cgContext" inDirectory:nil];
    int      i,count=[allPaths count];
    
    for(i=0;i<count;i++){
     NSString *path=[allPaths objectAtIndex:i];
     NSBundle *check=[NSBundle bundleWithPath:path];
     Class     cls=[check principalClass];
     
     if(cls!=Nil)
      [possibleContextClasses addObject:NSStringFromClass([check principalClass])];
    }
   }
}

+(NSArray *)allContextClasses {
   NSMutableArray *result=[NSMutableArray array];
   int             i,count=[possibleContextClasses count];
   
   for(i=0;i<count;i++){
    Class check=NSClassFromString([possibleContextClasses objectAtIndex:i]);
    
    if(check!=Nil)
     [result addObject:check];
   }

	return result;
}

+(O2Context *)createContextWithSize:(O2Size)size window:(CGWindow *)window {
   NSArray *array=[self allContextClasses];
   int      count=[array count];

	while(--count>=0){
    Class check=[array objectAtIndex:count];
    if([check canInitWithWindow:window]){
     O2Context *result=[[check alloc] initWithSize:size window:window];

	if(result!=nil)
      return result;
    }
   }
   
   return nil;
}

+(O2Context *)createBackingContextWithSize:(O2Size)size context:(O2Context *)context deviceDictionary:(NSDictionary *)deviceDictionary {
   NSArray *array=[self allContextClasses];
   int      count=[array count];
   
   while(--count>=0){
    Class check=[array objectAtIndex:count];

    if([check canInitBackingWithContext:context deviceDictionary:deviceDictionary]){
     O2Context *result=[[check alloc] initWithSize:size context:context];
     if(result!=nil)
      return result;
    }
   }
   
   return nil;
}

-initWithBytes:(void *)bytes width:(size_t)width height:(size_t)height bitsPerComponent:(size_t)bitsPerComponent bytesPerRow:(size_t)bytesPerRow colorSpace:(O2ColorSpaceRef)colorSpace bitmapInfo:(O2BitmapInfo)bitmapInfo releaseCallback:(O2BitmapContextReleaseDataCallback)releaseCallback releaseInfo:(void *)releaseInfo {
   return nil;
}

+(O2Context *)createWithBytes:(void *)bytes width:(size_t)width height:(size_t)height bitsPerComponent:(size_t)bitsPerComponent bytesPerRow:(size_t)bytesPerRow colorSpace:(O2ColorSpaceRef)colorSpace bitmapInfo:(O2BitmapInfo)bitmapInfo releaseCallback:(O2BitmapContextReleaseDataCallback)releaseCallback releaseInfo:(void *)releaseInfo {
   NSArray *array=[self allContextClasses];
   int      count=[array count];
   
   while(--count>=0){
    Class check=[array objectAtIndex:count];
    
    if([check canInitBitmap]){
     O2Context *result=[[check alloc] initWithBytes:bytes width:width height:height bitsPerComponent:bitsPerComponent bytesPerRow:bytesPerRow colorSpace:colorSpace bitmapInfo:bitmapInfo releaseCallback:releaseCallback releaseInfo:releaseInfo];

     if(result!=nil)
      return result;
    }
   }
   
   return nil;
}

+(BOOL)canInitWithWindow:(CGWindow *)window {
   return NO;
}

+(BOOL)canInitBackingWithContext:(O2Context *)context deviceDictionary:(NSDictionary *)deviceDictionary {
   return NO;
}

+(BOOL)canInitBitmap {
   return NO;
}

-initWithSize:(O2Size)size window:(CGWindow *)window {
   //O2InvalidAbstractInvocation();
   return [(O2Context_builtin *)self initWithSize:size window:window];
}

-initWithSize:(O2Size)size context:(O2Context *)context {
   //O2InvalidAbstractInvocation();
   return [(O2Context_builtin *)self initWithSize:size context:context];
}

-initWithGraphicsState:(O2GState *)state {
   _userToDeviceTransform=state->_deviceSpaceTransform;
   _layerStack=[NSMutableArray new];
   _stateStack=[NSMutableArray new];
   [_stateStack addObject:state];
   _currentState=state;
   _path=[[O2MutablePath alloc] init];
   _allowsAntialiasing=YES;
   _allowsFontSmoothing=YES;
   _allowsFontSubpixelPositioning=YES;
   _allowsFontSubpixelQuantization=YES;
   _textMatrix=O2AffineTransformIdentity;
   _showTextFunction=O2ContextDefaultShowText;
   _showGlyphsFunction=(O2ContextShowGlyphsFunction)[self methodForSelector:@selector(showGlyphs:advances:count:)];
   return self;
}

-init {
   return [self initWithGraphicsState:[[[O2GState alloc] init] autorelease]];
}

-(void)dealloc {
   [_layerStack release];
   [_stateStack release];
   [_path release];
   [super dealloc];
}

-(O2Surface *)surface {
   return nil;
}

-(O2Surface *)createSurfaceWithWidth:(size_t)width height:(size_t)height {
   return nil;
}

-(void)beginTransparencyLayerWithInfo:(NSDictionary *)unused {
}

-(void)endTransparencyLayer {
}

O2ColorRef O2ContextStrokeColor(O2ContextRef self) {
   return O2GStateStrokeColor(O2ContextCurrentGState(self));
}

O2ColorRef O2ContextFillColor(O2ContextRef self) {
   return O2GStateFillColor(O2ContextCurrentGState(self));
}

-(void)setStrokeAlpha:(O2Float)alpha {
   O2ColorRef color=O2ColorCreateCopyWithAlpha(O2ContextStrokeColor(self),alpha);
   O2ContextSetStrokeColorWithColor(self,color);
   O2ColorRelease(color);
}

-(void)setGrayStrokeColor:(O2Float)gray {
   O2Float alpha=O2ColorGetAlpha(O2ContextStrokeColor(self));
   
   O2ContextSetGrayStrokeColor(self,gray,alpha);
}

-(void)setStrokeColorRed:(O2Float)r green:(O2Float)g blue:(O2Float)b {
   O2Float alpha=O2ColorGetAlpha(O2ContextStrokeColor(self));
   O2ContextSetRGBStrokeColor(self,r,g,b,alpha);
}

-(void)setStrokeColorC:(O2Float)c m:(O2Float)m y:(O2Float)y k:(O2Float)k {
   O2Float alpha=O2ColorGetAlpha(O2ContextStrokeColor(self));
   O2ContextSetCMYKStrokeColor(self,c,m,y,k,alpha);
}

-(void)setFillAlpha:(O2Float)alpha {
   O2ColorRef color=O2ColorCreateCopyWithAlpha(O2ContextFillColor(self),alpha);
   O2ContextSetFillColorWithColor(self,color);
   O2ColorRelease(color);
}

-(void)setGrayFillColor:(O2Float)gray {
   O2Float alpha=O2ColorGetAlpha(O2ContextFillColor(self));
   O2ContextSetGrayFillColor(self,gray,alpha);
}

-(void)setFillColorRed:(O2Float)r green:(O2Float)g blue:(O2Float)b {
   O2Float alpha=O2ColorGetAlpha(O2ContextFillColor(self));
   O2ContextSetRGBFillColor(self,r,g,b,alpha);
}

-(void)setFillColorC:(O2Float)c m:(O2Float)m y:(O2Float)y k:(O2Float)k {
   O2Float alpha=O2ColorGetAlpha(O2ContextFillColor(self));
   O2ContextSetCMYKFillColor(self,c,m,y,k,alpha);
}

-(void)setAlpha:(float)alpha
{
	O2GStateSetAlpha(O2ContextCurrentGState(self), alpha);
	if ([self supportsGlobalAlpha] == NO) {
		[self setStrokeAlpha:alpha];
		[self setFillAlpha:alpha];
	}
}

-(BOOL)supportsGlobalAlpha
{
	return NO;
}

-(BOOL)isBitmapContext
{
    return YES;
}

-(void)drawPath:(O2PathDrawingMode)pathMode {
   //O2InvalidAbstractInvocation();
   [(O2Context_builtin *)self drawPath:pathMode];
// reset path in subclass
}

-(void)replacePathWithStrokedPath {
	O2UnimplementedFunction();
}

-(void)drawShading:(O2Shading *)shading {
   [(O2Context_builtin *)self drawShading:shading];
   //O2InvalidAbstractInvocation();
}

-(void)drawImage:(O2Image *)image inRect:(O2Rect)rect {
   [(O2Context_builtin *)self drawImage:image inRect:rect];
   //O2InvalidAbstractInvocation();
}

-(void)drawLayer:(O2LayerRef)layer inRect:(O2Rect)rect {
   //O2InvalidAbstractInvocation();
}
   
-(void)flush {
   // do nothing
}

-(void)synchronize {
   // do nothing
}

-(BOOL)resizeWithNewSize:(O2Size)size {
   return NO;
}

-(void)beginPage:(const O2Rect *)mediaBox {
   // do nothing
}

-(void)endPage {
   // do nothing
}

-(void)close {
   // do nothing
}

-(O2Size)size {
   return O2SizeMake(0,0);
}

-(O2ContextRef)createCompatibleContextWithSize:(O2Size)size unused:(NSDictionary *)unused {
   return [[object_getClass(self) alloc] initWithSize:size context:self];
}

-(BOOL)getImageableRect:(O2Rect *)rect {
   return NO;
}

// temporary

-(void)setAntialiasingQuality:(int)value {
   [O2ContextCurrentGState(self) setAntialiasingQuality:value];
}

-(void)copyBitsInRect:(O2Rect)rect toPoint:(O2Point)point gState:(int)gState {
   //O2InvalidAbstractInvocation();
}

-(NSData *)captureBitmapInRect:(NSRect)rect {
   //O2InvalidAbstractInvocation();
   return nil;
}

/*
  Notes: OSX generates a clip mask at fill time using the current aliasing setting. Once the fill is complete the clip mask persists with the next clip/fill. This means you can turn off AA, create a clip path, fill, turn on AA, create another clip path, fill, and edges from the first path will be aliased, and ones from the second will not. PDF does not dictate aliasing behavior, so while this is not really expected behavior, it is not a bug. 
    
 */
 
-(void)clipToState:(O2ClipState *)clipState {
   //O2InvalidAbstractInvocation();
}

O2ContextRef O2ContextRetain(O2ContextRef self) {
   return (self!=NULL)?(O2ContextRef)CFRetain(self):NULL;
}

void O2ContextRelease(O2ContextRef self) {
   if(self!=NULL)
    CFRelease(self);
}

// context state
void O2ContextSetAllowsAntialiasing(O2ContextRef self,BOOL yesOrNo) {
   if(self==nil)
    return;

   self->_allowsAntialiasing=yesOrNo;
}

BOOL O2ContextAllowsAntialiasing(O2ContextRef self) {
   return self!=nil?self->_allowsAntialiasing:NO;
}

BOOL O2ContextAllowsFontSmoothing(O2ContextRef self) {
   return self!=nil?self->_allowsFontSmoothing:NO;
}

void O2ContextSetAllowsFontSmoothing(O2ContextRef self,BOOL yesOrNo) {
   if(self!=nil)
    self->_allowsFontSmoothing=yesOrNo;
}

BOOL O2ContextAllowsFontSubpixelPositioning(O2ContextRef self) {
   return self!=nil?self->_allowsFontSubpixelPositioning:NO;
}

void O2ContextSetAllowsFontSubpixelPositioning(O2ContextRef self,BOOL yesOrNo) {
   if(self!=nil)
    self->_allowsFontSubpixelPositioning=yesOrNo;
}

BOOL O2ContextAllowsFontSubpixelQuantization(O2ContextRef self) {
   return self!=nil?self->_allowsFontSubpixelQuantization:NO;
}

void O2ContextSetAllowsFontSubpixelQuantization(O2ContextRef self,BOOL yesOrNo) {
   if(self!=nil)
    self->_allowsFontSubpixelQuantization=yesOrNo;
}

// layers
static BOOL O2ContextHasShadow(O2ContextRef self);

static void O2ExtractShadowRGBA8(O2ColorRef color, O2ColorSpaceRef surfaceSpace,
                                 uint8_t *outR, uint8_t *outG, uint8_t *outB, uint8_t *outA) {
   float r=0.0f,g=0.0f,b=0.0f,a=0.0f;
   if(color!=NULL){
    size_t count=O2ColorGetNumberOfComponents(color);
    const float *components=O2ColorGetComponents(color);
    O2Float converted[8];
    if(surfaceSpace!=NULL &&
       O2ColorSpaceConvertComponents(O2ColorGetColorSpace(color),components,count,surfaceSpace,converted,8)){
     BOOL hasAlpha=count>O2ColorSpaceGetNumberOfComponents(O2ColorGetColorSpace(color));
     components=converted;
     count=O2ColorSpaceGetNumberOfComponents(surfaceSpace)+(hasAlpha?1:0);
    }
    if(count==2){ r=g=b=components[0]; a=components[1]; }
    else if(count==4){ r=components[0]; g=components[1]; b=components[2]; a=components[3]; }
    else if(count==5){ r=(1.0f-components[0])*(1.0f-components[3]); g=(1.0f-components[1])*(1.0f-components[3]); b=(1.0f-components[2])*(1.0f-components[3]); a=components[4]; }
   }
   if(r<0.0f) r=0.0f; else if(r>1.0f) r=1.0f;
   if(g<0.0f) g=0.0f; else if(g>1.0f) g=1.0f;
   if(b<0.0f) b=0.0f; else if(b>1.0f) b=1.0f;
   if(a<0.0f) a=0.0f; else if(a>1.0f) a=1.0f;
   *outR=(uint8_t)lrintf(r*255.0f);
   *outG=(uint8_t)lrintf(g*255.0f);
   *outB=(uint8_t)lrintf(b*255.0f);
   *outA=(uint8_t)lrintf(a*255.0f);
}

static void O2ContextBeginTransparencyLayerInternal(O2ContextRef self, BOOL hasRect, O2Rect userRect, NSDictionary *unused) {
   if(self==nil)
    return;
   if(![self isKindOfClass:[O2Context_builtin class]]){
    if(hasRect)
     [self beginTransparencyLayerWithRect:userRect info:unused];
    else
     [self beginTransparencyLayerWithInfo:unused];
    return;
   }

   O2Surface *parentSurface=([self->_layerStack count]>0)
      ? O2LayerGetSurface([self->_layerStack lastObject])
      : [self surface];
   int parentW=(int)O2ImageGetWidth(parentSurface);
   int parentH=(int)O2ImageGetHeight(parentSurface);
   O2GState *gState=O2ContextCurrentGState(self);

   int bx0=0, by0=0, bx1=parentW, by1=parentH;
   O2Rect userClip=[gState clipBoundingBox];
   if(isinf(userClip.origin.x) || isinf(userClip.origin.y)){
    bx0=by0=bx1=by1=0;
   } else if(userClip.size.width>=0.0f && userClip.size.height>=0.0f){
    O2Rect devClip=[gState convertRectToDeviceSpace:userClip];
    int cx0=(int)floorf(devClip.origin.x);
    int cy0=(int)floorf(devClip.origin.y);
    int cx1=(int)ceilf(devClip.origin.x+devClip.size.width);
    int cy1=(int)ceilf(devClip.origin.y+devClip.size.height);
    if(cx0>bx0) bx0=cx0;
    if(cy0>by0) by0=cy0;
    if(cx1<bx1) bx1=cx1;
    if(cy1<by1) by1=cy1;
   }

   if(O2ContextHasShadow(self) && bx1>bx0 && by1>by0){
    float sigma=(gState->_shadowBlur>0.0f)?(gState->_shadowBlur*0.469f):0.0f;
    int pad=(sigma>0.0f)?O2SurfaceBlurKernelRadius(sigma):0;
    int ox=(int)lrintf(gState->_shadowDeviceOffset.width);
    int oy=(int)lrintf(gState->_shadowDeviceOffset.height);
    int sx0=bx0-ox-pad-1;
    int sy0=by0-oy-pad-1;
    int sx1=bx1-ox+pad+1;
    int sy1=by1-oy+pad+1;
    if(sx0<bx0) bx0=sx0;
    if(sy0<by0) by0=sy0;
    if(sx1>bx1) bx1=sx1;
    if(sy1>by1) by1=sy1;
   }

   if(bx0<0) bx0=0;
   if(by0<0) by0=0;
   if(bx1>parentW) bx1=parentW;
   if(by1>parentH) by1=parentH;

   if(hasRect && bx1>bx0 && by1>by0){
    O2Rect devRect=[gState convertRectToDeviceSpace:userRect];
    int rx0=(int)floorf(devRect.origin.x);
    int ry0=(int)floorf(devRect.origin.y);
    int rx1=(int)ceilf(devRect.origin.x+devRect.size.width);
    int ry1=(int)ceilf(devRect.origin.y+devRect.size.height);
    if(rx0>bx0) bx0=rx0;
    if(ry0>by0) by0=ry0;
    if(rx1<bx1) bx1=rx1;
    if(ry1<by1) by1=ry1;
   }

   BOOL empty=(bx1<=bx0 || by1<=by0);
   int lw=empty?1:(bx1-bx0);
   int lh=empty?1:(by1-by0);
   if(empty){ bx0=0; by0=0; }

   O2LayerRef layer=O2LayerCreateWithContext(self,O2SizeMake((O2Float)lw,(O2Float)lh),unused);
   O2LayerSetDeviceOrigin(layer,O2PointMake((O2Float)bx0,(O2Float)by0));
   if(hasRect)
    O2LayerSetBounds(layer,userRect);

   [self->_layerStack addObject:layer];
   O2LayerRelease(layer);

   O2ContextSaveGState(self);
   O2GState *inner=O2ContextCurrentGState(self);
   O2GStateSetBlendMode(inner,kO2BlendModeNormal);
   [inner setShadowOffset:O2SizeZero blur:0.0f color:nil];
   O2GStateSetAlpha(inner,1.0f);

   inner->_deviceSpaceTransform.tx-=(O2Float)bx0;
   inner->_deviceSpaceTransform.ty-=(O2Float)by0;

   O2GStateResetClip(inner);
   O2MutablePath *boundsPath=[[O2MutablePath alloc] init];
   if(!empty)
    O2PathAddRect(boundsPath,NULL,O2RectMake(0,0,(O2Float)lw,(O2Float)lh));
   else
    O2PathAddRect(boundsPath,NULL,O2RectMake(0,0,0,0));
   O2GStateAddClipToPath(inner,boundsPath);
   [boundsPath release];

   if(!empty && hasRect && (fabsf(inner->_deviceSpaceTransform.b)>1e-5f || fabsf(inner->_deviceSpaceTransform.c)>1e-5f)){
    O2MutablePath *rectPath=[[O2MutablePath alloc] init];
    O2PathAddRect(rectPath,&inner->_deviceSpaceTransform,userRect);
    O2GStateAddClipToPath(inner,rectPath);
    [rectPath release];
   }
   [self clipToState:O2GStateClipState(inner)];
}

void O2ContextBeginTransparencyLayer(O2ContextRef self,NSDictionary *unused) {
   O2ContextBeginTransparencyLayerInternal(self,NO,O2RectZero,unused);
}

void O2ContextBeginTransparencyLayerWithRect(O2ContextRef self,O2Rect rect,NSDictionary *unused) {
   O2ContextBeginTransparencyLayerInternal(self,YES,rect,unused);
}

void O2ContextEndTransparencyLayer(O2ContextRef self) {
   if(self==nil)
    return;
   if(![self isKindOfClass:[O2Context_builtin class]]){
    [self endTransparencyLayer];
    return;
   }
   if([self->_layerStack count]==0)
    return;

   O2LayerRef layer=O2LayerRetain([self->_layerStack lastObject]);
   O2ContextRestoreGState(self);
   [self->_layerStack removeLastObject];

   O2Surface *parentSurface=([self->_layerStack count]>0)
      ? O2LayerGetSurface([self->_layerStack lastObject])
      : [self surface];
   O2Surface *layerSurf=O2LayerGetSurface(layer);
   int parentH=(int)O2ImageGetHeight(parentSurface);
   int lw=(int)O2ImageGetWidth(layerSurf);
   int lh=(int)O2ImageGetHeight(layerSurf);
   O2Point origin=O2LayerIsBounded(layer)?O2LayerGetDeviceOrigin(layer):O2PointZero;
   O2AffineTransform parentDevFlip={1,0,0,-1,0,(O2Float)parentH};

   O2GState *parentState=O2ContextCurrentGState(self);
   if(parentState->_shadowColor!=NULL && lw>0 && lh>0){
    uint8_t sr=0,sg=0,sb=0,sa=0;
    O2ExtractShadowRGBA8(parentState->_shadowColor,O2ImageGetColorSpace(parentSurface),&sr,&sg,&sb,&sa);
    if(sa>0){
     float blur=parentState->_shadowBlur;
     float sigma=(blur>0.0f)?(blur*0.469f):0.0f;
     int pad=(sigma>0.0f)?O2SurfaceBlurKernelRadius(sigma):0;
     int sw=lw+2*pad;
     int sh=lh+2*pad;
     uint8_t *alphaBuf=(uint8_t *)calloc((size_t)sw*(size_t)sh,1);
     O2argb8u *rowBuf=(O2argb8u *)malloc((size_t)sw*sizeof(O2argb8u));
     if(alphaBuf!=NULL && rowBuf!=NULL){
      for(int y=0;y<lh;y++){
       O2argb8u *srcRow=layerSurf->_read_argb8u(layerSurf,0,y,rowBuf,lw);
       const O2argb8u *s=(srcRow!=NULL)?srcRow:rowBuf;
       uint8_t *dstA=alphaBuf+(size_t)(y+pad)*(size_t)sw+(size_t)pad;
       for(int x=0;x<lw;x++)
        dstA[x]=s[x].a;
      }
      if(sigma>0.0f)
       O2SurfaceBlurAlpha8(alphaBuf,sw,sh,sigma);

      O2Surface *shadowSurf=[self createSurfaceWithWidth:(size_t)sw height:(size_t)sh];
      if(shadowSurf!=nil){
       for(int y=0;y<sh;y++){
        O2SurfaceTintAlpha8ToARGB8U(alphaBuf+(size_t)y*(size_t)sw,sw,1,sr,sg,sb,sa,rowBuf,sw);
        O2SurfaceWriteSpan_argb8u_PRE(shadowSurf,0,y,rowBuf,sw);
       }
       O2Size devOff=parentState->_shadowDeviceOffset;
       O2Float dx=origin.x-(O2Float)pad+devOff.width;
       O2Float dy=origin.y-(O2Float)pad+devOff.height;
       O2Rect shadowRect=O2RectMake(dx,(O2Float)parentH-(dy+(O2Float)sh),(O2Float)sw,(O2Float)sh);

       O2ContextSaveGState(self);
       O2GState *tmp=O2ContextCurrentGState(self);
       [tmp setShadowOffset:O2SizeZero blur:0.0f color:nil];
       tmp->_deviceSpaceTransform=parentDevFlip;
       [self drawImage:shadowSurf inRect:shadowRect];
       O2ContextRestoreGState(self);
       [shadowSurf release];
      }
     }
     free(rowBuf);
     free(alphaBuf);
    }
   }

   if(lw>0 && lh>0){
    O2Rect layerRect=O2RectMake(origin.x,(O2Float)parentH-(origin.y+(O2Float)lh),(O2Float)lw,(O2Float)lh);
    O2ContextSaveGState(self);
    O2GState *tmp=O2ContextCurrentGState(self);
    [tmp setShadowOffset:O2SizeZero blur:0.0f color:nil];
    tmp->_deviceSpaceTransform=parentDevFlip;
    [self drawImage:layerSurf inRect:layerRect];
    O2ContextRestoreGState(self);
   }
   O2LayerRelease(layer);
}

// path
BOOL O2ContextIsPathEmpty(O2ContextRef self) {
   if(self==nil)
    return YES;

   return (self->_path==nil)?YES:O2PathIsEmpty(self->_path);
}

O2Point O2ContextGetPathCurrentPoint(O2ContextRef self) {
   if(self==nil)
    return O2PointZero;

   return (self->_path==nil)?O2PointZero:O2PathGetCurrentPoint(self->_path);
}

O2Rect  O2ContextGetPathBoundingBox(O2ContextRef self) {
   if(self==nil)
    return O2RectZero;

   return (self->_path==nil)?O2RectZero:O2PathGetBoundingBox(self->_path);
}

BOOL    O2ContextPathContainsPoint(O2ContextRef self,O2Point point,O2PathDrawingMode pathMode) {
   if(self==nil)
    return NO;

   /* Host CG: the point is in user space like the path, so the CTM is not
      applied; pathMode only chooses the fill rule here (no stroke test). */
   return O2PathContainsPoint(self->_path,NULL,point,pathMode==kO2PathEOFill);
}

void O2ContextBeginPath(O2ContextRef self) {
   if(self==nil)
    return;

   O2PathReset(self->_path);
}

void O2ContextClosePath(O2ContextRef self) {
   if(self==nil)
    return;

   O2PathCloseSubpath(self->_path);
}

/* Path building is affected by the CTM, we transform them here into base coordinates (first quadrant, no transformation)

   A backend can then convert them to where it needs them, base,  current, or device space.
 */

void O2ContextMoveToPoint(O2ContextRef self,O2Float x,O2Float y) {
   if(self==nil)
    return;

   O2AffineTransform ctm=O2GStateUserSpaceTransform(O2ContextCurrentGState(self));

   O2PathMoveToPoint(self->_path,&ctm,x,y);
}

void O2ContextAddLineToPoint(O2ContextRef self,O2Float x,O2Float y) {
   if(self==nil)
    return;

   O2AffineTransform ctm=O2GStateUserSpaceTransform(O2ContextCurrentGState(self));

   O2PathAddLineToPoint(self->_path,&ctm,x,y);
}

void O2ContextAddCurveToPoint(O2ContextRef self,O2Float cx1,O2Float cy1,O2Float cx2,O2Float cy2,O2Float x,O2Float y) {
   if(self==nil)
    return;

   O2AffineTransform ctm=O2GStateUserSpaceTransform(O2ContextCurrentGState(self));

   O2PathAddCurveToPoint(self->_path,&ctm,cx1,cy1,cx2,cy2,x,y);
}

void O2ContextAddQuadCurveToPoint(O2ContextRef self,O2Float cx1,O2Float cy1,O2Float x,O2Float y) {
   if(self==nil)
    return;

   O2AffineTransform ctm=O2GStateUserSpaceTransform(O2ContextCurrentGState(self));

   O2PathAddQuadCurveToPoint(self->_path,&ctm,cx1,cy1,x,y);
}

void O2ContextAddLines(O2ContextRef self,const O2Point *points,unsigned count) {
   if(self==nil)
    return;

   O2AffineTransform ctm=O2GStateUserSpaceTransform(O2ContextCurrentGState(self));

   O2PathAddLines(self->_path,&ctm,points,count);
}

void O2ContextAddRect(O2ContextRef self,O2Rect rect) {
   if(self==nil)
    return;

   O2AffineTransform ctm=O2GStateUserSpaceTransform(O2ContextCurrentGState(self));

   O2PathAddRect(self->_path,&ctm,rect);
}

void O2ContextAddRects(O2ContextRef self,const O2Rect *rects,unsigned count) {
   if(self==nil)
    return;

   O2AffineTransform ctm=O2GStateUserSpaceTransform(O2ContextCurrentGState(self));

   O2PathAddRects(self->_path,&ctm,rects,count);
}

void O2ContextAddArc(O2ContextRef self,O2Float x,O2Float y,O2Float radius,O2Float startRadian,O2Float endRadian,BOOL clockwise) {
   if(self==nil)
    return;

   O2AffineTransform ctm=O2GStateUserSpaceTransform(O2ContextCurrentGState(self));

   O2PathAddArc(self->_path,&ctm,x,y,radius,startRadian,endRadian,clockwise);
}

void O2ContextAddArcToPoint(O2ContextRef self,O2Float x1,O2Float y1,O2Float x2,O2Float y2,O2Float radius) {
   if(self==nil)
    return;

   O2AffineTransform ctm=O2GStateUserSpaceTransform(O2ContextCurrentGState(self));

   O2PathAddArcToPoint(self->_path,&ctm,x1,y1,x2,y2,radius);
}

void O2ContextAddEllipseInRect(O2ContextRef self,O2Rect rect) {
   if(self==nil)
    return;

   O2AffineTransform ctm=O2GStateUserSpaceTransform(O2ContextCurrentGState(self));

   O2PathAddEllipseInRect(self->_path,&ctm,rect);
}

void O2ContextAddPath(O2ContextRef self,O2PathRef path) {
   if(self==nil)
    return;

   O2AffineTransform ctm=O2GStateUserSpaceTransform(O2ContextCurrentGState(self));

   O2PathAddPath(self->_path,&ctm,path);
}

void O2ContextReplacePathWithStrokedPath(O2ContextRef self) {
   if(self==nil)
    return;

	[self replacePathWithStrokedPath];
}

O2Path* O2ContextCopyPath(O2ContextRef self) {
    if(self==nil)
        return nil;
    
    return [self->_path copy];
}

// gstate

void O2ContextSaveGState(O2ContextRef self) {
   if(self==nil){
    return;
   }

   O2GState *current=O2ContextCurrentGState(self),*next;
   if(current==nil){
    return;
   }

   next=O2GStateCopyWithZone(current,NULL);
   [self->_stateStack addObject:next];
   self->_currentState=next;
   [next release];
}

void O2ContextRestoreGState(O2ContextRef self) {
   if(self==nil){
    return;
   }

   /* Host CoreGraphics never pops the base graphics state on stack underflow. */
   if([self->_stateStack count]<=1){
    return;
   }

   [self->_stateStack removeLastObject];
   self->_currentState=[self->_stateStack lastObject];

   O2GState *gState=O2ContextCurrentGState(self);
   if(gState==nil){
    return;
   }

// FIXME, this could be conditional by comparing to previous font
   gState->_fontIsDirty=YES;
   gState->_fillColorIsDirty=YES;
   
   [self clipToState:O2GStateClipState(gState)];
}
      
O2AffineTransform      O2ContextGetUserSpaceToDeviceSpaceTransform(O2ContextRef self) {
   if(self==nil)
    return O2AffineTransformIdentity;

   return O2ContextCurrentGState(self)->_deviceSpaceTransform;
}

O2AffineTransform      O2ContextGetCTM(O2ContextRef self){
   if(self==nil)
    return O2AffineTransformIdentity;

   return O2GStateUserSpaceTransform(O2ContextCurrentGState(self));
}

O2Rect                 O2ContextGetClipBoundingBox(O2ContextRef self) {
   O2GState *gState;
   O2Rect result;
   O2Rect surface;

   if(self==nil)
    return O2RectZero;

   gState=O2ContextCurrentGState(self);
   result=[gState clipBoundingBox];
   surface=[gState convertRectToUserSpace:O2RectMake(0,0,O2ImageGetWidth([self surface]),O2ImageGetHeight([self surface]))];
   if(result.size.width<0)
    return surface;
   if(isinf(result.origin.x) || isinf(result.origin.y))
    return result;

   {
    O2Float minx=MAX(O2RectGetMinX(result),O2RectGetMinX(surface));
    O2Float miny=MAX(O2RectGetMinY(result),O2RectGetMinY(surface));
    O2Float maxx=MIN(O2RectGetMaxX(result),O2RectGetMaxX(surface));
    O2Float maxy=MIN(O2RectGetMaxY(result),O2RectGetMaxY(surface));

    if(maxx<minx || maxy<miny)
     return O2RectMake(INFINITY,INFINITY,0,0);
    result=O2RectMake(minx,miny,maxx-minx,maxy-miny);
   }
   /* Host CG: the exact box with antialiasing, the pixel-aligned one without. */
   if(gState->_shouldAntialias && self->_allowsAntialiasing)
    return result;
   return O2RectIntegral(result);
}

O2AffineTransform      O2ContextGetTextMatrix(O2ContextRef self) {
   if(self==nil)
    return O2AffineTransformIdentity;

   return self->_textMatrix;
}

O2InterpolationQuality O2ContextGetInterpolationQuality(O2ContextRef self) {
   if(self==nil)
    return 0;

   return [O2ContextCurrentGState(self) interpolationQuality];
}

O2Point O2ContextGetTextPosition(O2ContextRef self){
   if(self==nil)
    return O2PointZero;

   O2Point result={self->_textMatrix.tx,self->_textMatrix.ty};
   return result;
}

O2Point O2ContextConvertPointToDeviceSpace(O2ContextRef self,O2Point point) {
   if(self==nil)
    return O2PointZero;

   return [O2ContextCurrentGState(self) convertPointToDeviceSpace:point];
}

O2Point O2ContextConvertPointToUserSpace(O2ContextRef self,O2Point point) {
   if(self==nil)
    return O2PointZero;

   return [O2ContextCurrentGState(self) convertPointToUserSpace:point];
}

O2Size  O2ContextConvertSizeToDeviceSpace(O2ContextRef self,O2Size size) {
   if(self==nil)
    return O2SizeZero;

   return [O2ContextCurrentGState(self) convertSizeToDeviceSpace:size];
}

O2Size  O2ContextConvertSizeToUserSpace(O2ContextRef self,O2Size size) {
   if(self==nil)
    return O2SizeZero;

   return [O2ContextCurrentGState(self) convertSizeToUserSpace:size];
}

O2Rect  O2ContextConvertRectToDeviceSpace(O2ContextRef self,O2Rect rect) {
   if(self==nil)
    return O2RectZero;

   return [O2ContextCurrentGState(self) convertRectToDeviceSpace:rect];
}

O2Rect  O2ContextConvertRectToUserSpace(O2ContextRef self,O2Rect rect) {
   if(self==nil)
    return O2RectZero;

   return [O2ContextCurrentGState(self) convertRectToUserSpace:rect];
}

void O2ContextConcatCTM(O2ContextRef self,O2AffineTransform matrix) {
   if(self==nil)
    return;

   O2GStateConcatCTM(O2ContextCurrentGState(self),matrix);
}

void O2ContextTranslateCTM(O2ContextRef self,O2Float translatex,O2Float translatey) {
   if(self==nil)
    return;

   O2ContextConcatCTM(self,O2AffineTransformMakeTranslation(translatex,translatey));
}

void O2ContextScaleCTM(O2ContextRef self,O2Float scalex,O2Float scaley) {
   if(self==nil)
    return;

   O2ContextConcatCTM(self,O2AffineTransformMakeScale(scalex,scaley));
}

void O2ContextRotateCTM(O2ContextRef self,O2Float radians) {
   if(self==nil)
    return;

   O2ContextConcatCTM(self,O2AffineTransformMakeRotation(radians));
}

void O2ContextClip(O2ContextRef self) {
   if(self==nil)
    return;

   if(O2PathIsEmpty(self->_path))
    return;
   
   O2GState *gState=O2ContextCurrentGState(self);

   O2PathApplyTransform(self->_path,O2AffineTransformInvert(gState->_userSpaceTransform));
   O2PathApplyTransform(self->_path,gState->_deviceSpaceTransform);

   O2GStateAddClipToPath(gState,self->_path);
   
   O2PathReset(self->_path);
   
   [self clipToState:O2GStateClipState(gState)];
}

void O2ContextEOClip(O2ContextRef self) {
   if(self==nil)
    return;

   if(O2PathIsEmpty(self->_path))
    return;

   O2GState *gState=O2ContextCurrentGState(self);

   O2PathApplyTransform(self->_path,O2AffineTransformInvert(gState->_userSpaceTransform));
   O2PathApplyTransform(self->_path,gState->_deviceSpaceTransform);

   O2GStateAddEvenOddClipToPath(gState,self->_path);
   
   O2PathReset(self->_path);
   
   [self clipToState:O2GStateClipState(gState)];
}

void O2ContextClipToMask(O2ContextRef self,O2Rect rect,O2ImageRef image) {
   if(self==nil)
    return;

   O2GState *gState=O2ContextCurrentGState(self);
   
   O2GStateAddClipToMask(gState,image,rect);
   
   [self clipToState:O2GStateClipState(gState)];
}

void O2ContextClipToRect(O2ContextRef self,O2Rect rect) {
   if(self==nil)
    return;
    
   O2AffineTransform ctm=O2GStateUserSpaceTransform(O2ContextCurrentGState(self));

   O2PathReset(self->_path);
   O2PathAddRect(self->_path,&ctm,rect);
   O2ContextClip(self);
}

void O2ContextClipToRects(O2ContextRef self,const O2Rect *rects,unsigned count) {
   if(self==nil)
    return;

   O2AffineTransform ctm=O2GStateUserSpaceTransform(O2ContextCurrentGState(self));

   O2PathReset(self->_path);
   O2PathAddRects(self->_path,&ctm,rects,count);
   O2ContextClip(self);
}

void O2ContextSetStrokeColorSpace(O2ContextRef self,O2ColorSpaceRef colorSpace) {
   if(self==nil)
    return;

   int   i,length=O2ColorSpaceGetNumberOfComponents(colorSpace);
   O2Float components[length+1];
   
   for(i=0;i<length;i++)
    components[i]=0;
   components[i]=1;

   O2ColorRef color=O2ColorCreate(colorSpace,components);
   
   O2ContextSetStrokeColorWithColor(self,color);
   
   O2ColorRelease(color);
}

void O2ContextSetFillColorSpace(O2ContextRef self,O2ColorSpaceRef colorSpace) {
   if(self==nil)
    return;

   int   i,length=O2ColorSpaceGetNumberOfComponents(colorSpace);
   O2Float components[length+1];
   
   for(i=0;i<length;i++)
    components[i]=0;
   components[i]=1;

   O2ColorRef color=O2ColorCreate(colorSpace,components);

   O2ContextSetFillColorWithColor(self,color);
   
   O2ColorRelease(color);
}

void O2ContextSetStrokeColor(O2ContextRef self,const O2Float *components) {
   if(self==nil)
    return;

   O2ColorSpaceRef colorSpace=O2ColorGetColorSpace(O2ContextStrokeColor(self));
   O2ColorRef color=O2ColorCreate(colorSpace,components);
   
   O2ContextSetStrokeColorWithColor(self,color);
   
   O2ColorRelease(color);
}

void O2ContextSetStrokeColorWithColor(O2ContextRef self,O2ColorRef color) {
   if(self==nil)
    return;

   O2GStateSetStrokeColor(O2ContextCurrentGState(self),color);
}

void O2ContextSetGrayStrokeColor(O2ContextRef self,O2Float gray,O2Float alpha) {
   if(self==nil)
    return;

   O2ColorSpaceRef colorSpace=O2ColorSpaceCreateDeviceGray();
   O2Float         components[2]={gray,alpha};
   O2ColorRef color=O2ColorCreate(colorSpace,components);
   
   O2ContextSetStrokeColorWithColor(self,color);
   
   O2ColorRelease(color);
   O2ColorSpaceRelease(colorSpace);
}

void O2ContextSetRGBStrokeColor(O2ContextRef self,O2Float r,O2Float g,O2Float b,O2Float alpha) {
   if(self==nil)
    return;

   O2ColorSpaceRef colorSpace=O2ColorSpaceCreateDeviceRGB();
   O2Float         components[4]={r,g,b,alpha};
   O2ColorRef color=O2ColorCreate(colorSpace,components);
   
   O2ContextSetStrokeColorWithColor(self,color);
   
   O2ColorRelease(color);
   O2ColorSpaceRelease(colorSpace);
}

void O2ContextSetCMYKStrokeColor(O2ContextRef self,O2Float c,O2Float m,O2Float y,O2Float k,O2Float alpha) {
   if(self==nil)
    return;

   O2ColorSpaceRef colorSpace=O2ColorSpaceCreateDeviceCMYK();
   O2Float         components[5]={c,m,y,k,alpha};
   O2ColorRef color=O2ColorCreate(colorSpace,components);
   
   O2ContextSetStrokeColorWithColor(self,color);
   
   O2ColorRelease(color);
   O2ColorSpaceRelease(colorSpace);
}

void O2ContextSetFillColor(O2ContextRef self,const O2Float *components) {
   if(self==nil)
    return;

   O2ColorSpaceRef colorSpace=O2ColorGetColorSpace(O2ContextFillColor(self));
   O2ColorRef color=O2ColorCreate(colorSpace,components);
   
   O2ContextSetFillColorWithColor(self,color);
   
   O2ColorRelease(color);
}

void O2ContextSetFillColorWithColor(O2ContextRef self,O2ColorRef color) {
   if(self==nil)
    return;

   O2GStateSetFillColor(O2ContextCurrentGState(self),color);
}

void O2ContextSetGrayFillColor(O2ContextRef self,O2Float gray,O2Float alpha) {
   if(self==nil)
    return;

   O2ColorSpaceRef colorSpace=O2ColorSpaceCreateDeviceGray();
   O2Float         components[2]={gray,alpha};
   O2ColorRef color=O2ColorCreate(colorSpace,components);
   
   O2ContextSetFillColorWithColor(self,color);
   
   O2ColorRelease(color);
   O2ColorSpaceRelease(colorSpace);
}

void O2ContextSetRGBFillColor(O2ContextRef self,O2Float r,O2Float g,O2Float b,O2Float alpha) {
   if(self==nil)
    return;

   O2ColorSpaceRef colorSpace=O2ColorSpaceCreateDeviceRGB();
   O2Float         components[4]={r,g,b,alpha};
   O2ColorRef color=O2ColorCreate(colorSpace,components);
   
   O2ContextSetFillColorWithColor(self,color);
   
   O2ColorRelease(color);
   O2ColorSpaceRelease(colorSpace);
}

void O2ContextSetCMYKFillColor(O2ContextRef self,O2Float c,O2Float m,O2Float y,O2Float k,O2Float alpha) {
   if(self==nil)
    return;

   O2ColorSpaceRef colorSpace=O2ColorSpaceCreateDeviceCMYK();
   O2Float         components[5]={c,m,y,k,alpha};
   O2ColorRef color=O2ColorCreate(colorSpace,components);
   
   O2ContextSetFillColorWithColor(self,color);
   
   O2ColorRelease(color);
   O2ColorSpaceRelease(colorSpace);
}

void O2ContextSetAlpha(O2ContextRef self,O2Float alpha) {
   if(self==nil)
    return;

	[self setAlpha:alpha];
}

void O2ContextSetPatternPhase(O2ContextRef self,O2Size phase) {
   if(self==nil)
    return;

   O2GStateSetPatternPhase(O2ContextCurrentGState(self),phase);
}

void O2ContextSetStrokePattern(O2ContextRef self,O2PatternRef pattern,const O2Float *components) {
   if(self==nil)
    return;

   [O2ContextCurrentGState(self) setStrokePattern:pattern components:components];
}

void O2ContextSetFillPattern(O2ContextRef self,O2PatternRef pattern,const O2Float *components) {
   if(self==nil)
    return;

   [O2ContextCurrentGState(self) setFillPattern:pattern components:components];
}

void O2ContextSetTextMatrix(O2ContextRef self,O2AffineTransform matrix) {
   if(self==nil)
    return;

   self->_textMatrix=matrix;
   O2ContextCurrentGState(self)->_fontIsDirty=YES;
}

void O2ContextSetTextPosition(O2ContextRef self,O2Float x,O2Float y) {
   if(self==nil)
    return;

   self->_textMatrix.tx=x;
   self->_textMatrix.ty=y;
}

void O2ContextSetCharacterSpacing(O2ContextRef self,O2Float spacing) {
   if(self==nil)
    return;

   O2GStateSetCharacterSpacing(O2ContextCurrentGState(self),spacing);
}

void O2ContextSetTextDrawingMode(O2ContextRef self,O2TextDrawingMode textMode) {
   if(self==nil)
    return;

   [O2ContextCurrentGState(self) setTextDrawingMode:textMode];
}

void O2ContextSetFont(O2ContextRef self,O2FontRef font) {
   if(self==nil)
    return;

   O2GStateSetFont(O2ContextCurrentGState(self),font);
}

void O2ContextSetFontSize(O2ContextRef self,O2Float size) {
   if(self==nil)
    return;

   O2GStateSetFontSize(O2ContextCurrentGState(self),size);
}

void O2ContextSelectFont(O2ContextRef self,const char *name,O2Float size,O2TextEncoding encoding) {
   if(self==nil)
    return;

   [O2ContextCurrentGState(self) selectFontWithName:name size:size encoding:encoding];
}

void O2ContextSetShouldSmoothFonts(O2ContextRef self,BOOL yesOrNo) {
   if(self==nil)
    return;

   [O2ContextCurrentGState(self) setShouldSmoothFonts:yesOrNo];
}

void O2ContextSetFontSmoothingStyle(O2ContextRef self,int style) {
   if(self==nil)
    return;

   [O2ContextCurrentGState(self) setFontSmoothingStyle:style];
}

int O2ContextGetFontSmoothingStyle(O2ContextRef self) {
   if(self==nil)
    return 16;

   return [O2ContextCurrentGState(self) fontSmoothingStyle];
}

void O2ContextSetFontSmoothingBackgroundColor(O2ContextRef self,O2ColorRef color) {
   if(self==nil)
    return;

   O2GStateSetFontSmoothingBackgroundColor(O2ContextCurrentGState(self),color);
}

O2ColorRef O2ContextGetFontSmoothingBackgroundColor(O2ContextRef self) {
   if(self==nil)
    return NULL;

   return O2GStateFontSmoothingBackgroundColor(O2ContextCurrentGState(self));
}

void O2ContextSetLineWidth(O2ContextRef self,O2Float width) {
   if(self==nil)
    return;

   O2GStateSetLineWidth(O2ContextCurrentGState(self),width);
}

void O2ContextSetLineCap(O2ContextRef self,O2LineCap lineCap) {
   if(self==nil)
    return;

   O2GStateSetLineCap(O2ContextCurrentGState(self),lineCap);
}

void O2ContextSetLineJoin(O2ContextRef self,O2LineJoin lineJoin) {
    if(self==nil)
    return;

   O2GStateSetLineJoin(O2ContextCurrentGState(self),lineJoin);
}

void O2ContextSetMiterLimit(O2ContextRef self,O2Float miterLimit) {
   if(self==nil)
    return;

   O2GStateSetMiterLimit(O2ContextCurrentGState(self),miterLimit);
}

void O2ContextSetLineDash(O2ContextRef self,O2Float phase,const O2Float *lengths,unsigned count) {
   if(self==nil)
    return;

   O2GStateSetLineDash(O2ContextCurrentGState(self),phase,lengths,count);
}

void O2ContextSetRenderingIntent(O2ContextRef self,O2ColorRenderingIntent renderingIntent) {
   if(self==nil)
    return;

   [O2ContextCurrentGState(self) setRenderingIntent:renderingIntent];
}

void O2ContextSetBlendMode(O2ContextRef self,O2BlendMode blendMode) {
   if(self==nil)
    return;

   O2GStateSetBlendMode(O2ContextCurrentGState(self),blendMode);
}

void O2ContextSetFlatness(O2ContextRef self,O2Float flatness) {
   if(self==nil)
    return;

   [O2ContextCurrentGState(self) setFlatness:flatness];
}

void O2ContextSetInterpolationQuality(O2ContextRef self,O2InterpolationQuality quality) {
   if(self==nil)
    return;

   [O2ContextCurrentGState(self) setInterpolationQuality:quality];
}

void O2ContextSetShadowWithColor(O2ContextRef self,O2Size offset,O2Float blur,O2ColorRef color) {
   if(self==nil)
    return;

   O2GState *gState=O2ContextCurrentGState(self);
   [gState setShadowOffset:offset blur:blur color:color];
   gState->_shadowDeviceOffset=O2SizeApplyAffineTransform(offset,self->_userToDeviceTransform);
}

void O2ContextSetShadow(O2ContextRef self,O2Size offset,O2Float blur) {
   if(self==nil)
    return;

   O2GState *gState=O2ContextCurrentGState(self);
   [gState setShadowOffset:offset blur:blur];
   gState->_shadowDeviceOffset=O2SizeApplyAffineTransform(offset,self->_userToDeviceTransform);
}

void O2ContextSetShouldAntialias(O2ContextRef self,BOOL yesOrNo) {
   if(self==nil)
    return;

   [O2ContextCurrentGState(self) setShouldAntialias:yesOrNo];
}

// drawing
void O2ContextStrokeLineSegments(O2ContextRef self,const O2Point *points,unsigned count) {
   if(self==nil)
    return;

   int i;
   
   O2ContextBeginPath(self);
   for(i=0;i<count;i+=2){
    O2ContextMoveToPoint(self,points[i].x,points[i].y);
    O2ContextAddLineToPoint(self,points[i+1].x,points[i+1].y);
   }
   O2ContextStrokePath(self);
}

void O2ContextStrokeRect(O2ContextRef self,O2Rect rect) {
   if(self==nil)
    return;

   O2ContextBeginPath(self);
   O2ContextAddRect(self,rect);
   O2ContextStrokePath(self);
}

void O2ContextStrokeRectWithWidth(O2ContextRef self,O2Rect rect,O2Float width) {
   if(self==nil)
    return;

   O2ContextSaveGState(self);
   O2ContextSetLineWidth(self,width);
   O2ContextBeginPath(self);
   O2ContextAddRect(self,rect);
   O2ContextStrokePath(self);
   O2ContextRestoreGState(self);
}

void O2ContextStrokeEllipseInRect(O2ContextRef self,O2Rect rect) {
   if(self==nil)
    return;

   O2ContextBeginPath(self);
   O2ContextAddEllipseInRect(self,rect);
   O2ContextStrokePath(self);
}

void O2ContextFillRect(O2ContextRef self,O2Rect rect) {
   if(self==nil)
    return;

   O2ContextFillRects(self,&rect,1);
}

void O2ContextFillRects(O2ContextRef self,const O2Rect *rects,unsigned count) {
   if(self==nil)
    return;

   O2ContextBeginPath(self);
   O2ContextAddRects(self,rects,count);
   O2ContextFillPath(self);
}

void O2ContextFillEllipseInRect(O2ContextRef self,O2Rect rect) {
   if(self==nil)
    return;

   O2ContextBeginPath(self);
   O2ContextAddEllipseInRect(self,rect);
   O2ContextFillPath(self);
}

static BOOL O2ContextHasShadow(O2ContextRef self) {
   O2GState *gState=O2ContextCurrentGState(self);

   return gState->_shadowKernel!=NULL || gState->_shadowColor!=NULL;
}

void O2ContextDrawPath(O2ContextRef self,O2PathDrawingMode pathMode) {
   if(self==nil)
    return;

   if(O2ContextHasShadow(self)){
    if(self->_path!=nil && !O2PathIsEmpty(self->_path)){
     O2GState *gState=O2ContextCurrentGState(self);
     O2Rect baseBox=O2PathGetBoundingBox(self->_path);
     O2AffineTransform invU=O2AffineTransformInvert(gState->_userSpaceTransform);
     O2Point p0=O2PointApplyAffineTransform(baseBox.origin,invU);
     O2Point p1=O2PointApplyAffineTransform(O2PointMake(baseBox.origin.x+baseBox.size.width,baseBox.origin.y),invU);
     O2Point p2=O2PointApplyAffineTransform(O2PointMake(baseBox.origin.x,baseBox.origin.y+baseBox.size.height),invU);
     O2Point p3=O2PointApplyAffineTransform(O2PointMake(baseBox.origin.x+baseBox.size.width,baseBox.origin.y+baseBox.size.height),invU);
     O2Float minx=fminf(fminf(p0.x,p1.x),fminf(p2.x,p3.x));
     O2Float miny=fminf(fminf(p0.y,p1.y),fminf(p2.y,p3.y));
     O2Float maxx=fmaxf(fmaxf(p0.x,p1.x),fmaxf(p2.x,p3.x));
     O2Float maxy=fmaxf(fmaxf(p0.y,p1.y),fmaxf(p2.y,p3.y));
     O2Float expand=2.0f;
     if(pathMode>=kO2PathStroke)
      expand+=gState->_lineWidth*fmaxf(gState->_miterLimit,1.0f)+2.0f;
     O2Rect tightRect=O2RectMake(minx-expand,miny-expand,(maxx-minx)+2.0f*expand,(maxy-miny)+2.0f*expand);
     O2ContextBeginTransparencyLayerWithRect(self,tightRect,NULL);
    } else {
     O2ContextBeginTransparencyLayer(self,NULL);
    }
    [self drawPath:pathMode];
    O2ContextEndTransparencyLayer(self);
   }
   else
    [self drawPath:pathMode];
}

void O2ContextStrokePath(O2ContextRef self) {
   if(self==nil)
    return;

   O2ContextDrawPath(self,kO2PathStroke);
}

void O2ContextFillPath(O2ContextRef self) {
   if(self==nil)
    return;

   O2ContextDrawPath(self,kO2PathFill);
}

void O2ContextEOFillPath(O2ContextRef self) {
   if(self==nil)
    return;

   O2ContextDrawPath(self,kO2PathEOFill);
}

void O2ContextClearRect(O2ContextRef self,O2Rect rect) {
   if(self==nil)
    return;

// doc.s are not clear. tests say O2ContextClearRect resets the path and does not affect gstate color
   O2ContextSaveGState(self);
   O2ContextSetBlendMode(self,kO2BlendModeCopy); // does it set the blend mode?
   O2ContextSetGrayFillColor(self,0,0);
   O2ContextFillRect(self,rect);
   O2ContextRestoreGState(self);
}

void O2ContextShowGlyphs(O2ContextRef self,const O2Glyph *glyphs,unsigned count) {
   if(self==nil)
    return;

   self->_showGlyphsFunction(self,NULL,glyphs,NULL,count);
}

void O2ContextShowGlyphsAtPoint(O2ContextRef self,O2Float x,O2Float y,const O2Glyph *glyphs,unsigned count) {
   O2ContextSetTextPosition(self,x,y);
   O2ContextShowGlyphs(self,glyphs,count);
}

-(void)showGlyphs:(const O2Glyph *)glyphs advances:(const O2Size *)advances count:(unsigned)count {
#if 1
   //O2InvalidAbstractInvocation();
#else
   O2AffineTransform textMatrix=O2ContextGetTextMatrix(self);
   O2Float             x=textMatrix.tx;
   O2Float             y=textMatrix.ty;
   int i;
   
   for(i=0;i<count;i++){
    [self showGlyphs:glyphs+i count:1];
    
    O2Size advance=O2SizeApplyAffineTransform(advances[i],textMatrix);
    
    x+=advance.width;
    y+=advance.height;
    O2ContextSetTextPosition(self,x,y);
   }
#endif
}

-(void)showGlyphs:(const O2Glyph *)glyphs positions:(const O2Point *)positions count:(size_t)count {
   if(glyphs==NULL || positions==NULL || count==0)
    return;
   O2AffineTransform tm=O2ContextGetTextMatrix(self);
   size_t i;
   for(i=0;i<count;i++){
    O2Float ux=(O2Float)(tm.a*positions[i].x+tm.c*positions[i].y+tm.tx);
    O2Float uy=(O2Float)(tm.b*positions[i].x+tm.d*positions[i].y+tm.ty);
    O2ContextShowGlyphsAtPoint(self,ux,uy,&glyphs[i],1);
   }
}

void O2ContextShowGlyphsWithAdvances(O2ContextRef self,const O2Glyph *glyphs,const O2Size *advances,unsigned count) {
   if(self==nil)
    return;

   self->_showGlyphsFunction(self,NULL,glyphs,advances,count);
}

void O2ContextShowGlyphsAtPositions(O2ContextRef self,const O2Glyph *glyphs,const O2Point *positions,size_t count) {
   if(self==nil || glyphs==NULL || positions==NULL || count==0)
    return;

   [self showGlyphs:glyphs positions:positions count:count];
}

void O2ContextDefaultShowText(O2ContextRef self,const char *text,unsigned length) {
   O2GState        *gState=O2ContextCurrentGState(self);
   O2Encoding      *encoding=O2GStateEncoding(gState);
   O2PDFCharWidths *widths=O2GStateCharWidths(gState);
   O2Glyph          glyphs[length];

   if(encoding==nil){
    static int warned=0;

    if(!warned){
     warned=1;
     NSLog(@"[EDEN-UNIMPL] O2ContextDefaultShowText: no font encoding selected");
    }
    return;
   }

   O2EncodingGetGlyphsForBytes(encoding,glyphs,(const uint8_t *)text,length);
   if(widths==nil && gState->_characterSpacing==0)
    self->_showGlyphsFunction(self,NULL,glyphs,NULL,length);
   else {
    O2Size advances[length];
    int    i;
    
    if(widths!=nil)
     O2PDFCharWidthsGetAdvances(widths,advances,(const uint8_t *)text,length);
    else
     O2ContextGetDefaultAdvances(self,glyphs,advances,length);
    
    for(i=0;i<length;i++){
     advances[i].width+=gState->_characterSpacing;
    }
    
    self->_showGlyphsFunction(self,NULL,glyphs,advances,length);
   }
}


void O2ContextShowText(O2ContextRef self,const char *text,unsigned length) {
   if(self==nil)
    return;

   self->_showTextFunction(self,text,length);
}

void O2ContextShowTextAtPoint(O2ContextRef self,O2Float x,O2Float y,const char *text,unsigned count) {
   if(self==nil)
    return;

   O2ContextSetTextPosition(self,x,y);
   O2ContextShowText(self,text,count);
}

void O2ContextDrawShading(O2ContextRef self,O2ShadingRef shading) {
   if(self==nil)
    return;

   [self drawShading:shading];
}

void O2ContextDrawImage(O2ContextRef self,O2Rect rect,O2ImageRef image) {
   if(self==nil)
    return;

   if(O2ContextHasShadow(self)){
    O2Rect tightRect=O2RectMake(rect.origin.x-1.0f,rect.origin.y-1.0f,rect.size.width+2.0f,rect.size.height+2.0f);
    O2ContextBeginTransparencyLayerWithRect(self,tightRect,NULL);
    [self drawImage:image inRect:rect];
    O2ContextEndTransparencyLayer(self);
   }
   else
    [self drawImage:image inRect:rect];
}

void O2ContextDrawLayerAtPoint(O2ContextRef self,O2Point point,O2LayerRef layer) {
   if(self==nil)
    return;

   O2Size size=O2LayerGetSize(layer);
   O2Rect rect={point,size};
   
   O2ContextDrawLayerInRect(self,rect,layer);
}

void O2ContextDrawLayerInRect(O2ContextRef self,O2Rect rect,O2LayerRef layer) {
   if(self==nil)
    return;

   [self drawLayer:layer inRect:rect];
}

void O2ContextDrawPDFPage(O2ContextRef self,O2PDFPageRef page) {
   if(self==nil)
    return;

// Per doc.s, these are initialized at the beginning of each page only

   O2ContextSetCharacterSpacing(self,0);
   O2ContextSetWordSpacing(self,0);
   O2ContextSetTextHorizontalScaling(self,100);
   O2ContextSetTextLeading(self,0);
   O2ContextSetTextDrawingMode(self,0);
   O2ContextSetTextRise(self,0);

   [page drawInContext:self];
   
   O2ContextSetTextLineMatrix(self,O2AffineTransformIdentity);
   O2ContextSetTextMatrix(self,O2AffineTransformIdentity);
}

void O2ContextFlush(O2ContextRef self) {
   if(self==nil)
    return;

   [self flush];
}

void O2ContextSynchronize(O2ContextRef self) {
   if(self==nil)
    return;

   [self synchronize];
}

// pagination

void O2ContextBeginPage(O2ContextRef self,const O2Rect *mediaBox) {
   if(self==nil)
    return;

   [self beginPage:mediaBox];
}

void O2ContextEndPage(O2ContextRef self) {
   if(self==nil)
    return;

   [self endPage];
}

// **PRIVATE** These are private in Apple's implementation as well as ours.

void O2ContextSetTextLineMatrix(O2ContextRef self,O2AffineTransform matrix) {
   self->_textLineMatrix=matrix;
}

O2AffineTransform O2ContextGetTextLineMatrix(O2ContextRef self) {
   return self->_textLineMatrix;
}

O2Float O2ContextGetTextLeading(O2ContextRef self) {
   return O2GStateTextLeading(O2ContextCurrentGState(self));
}

void O2ContextSetTextLeading(O2ContextRef self,O2Float value) {
   O2GStateSetTextLeading(O2ContextCurrentGState(self),value);
}

void O2ContextSetWordSpacing(O2ContextRef self,O2Float value) {
   O2GStateSetWordSpacing(O2ContextCurrentGState(self),value);
}

void O2ContextSetTextRise(O2ContextRef self,O2Float value) {
   O2GStateSetTextRise(O2ContextCurrentGState(self),value);
}

void O2ContextSetTextHorizontalScaling(O2ContextRef self,O2Float value) {
   O2GStateSetTextHorizontalScaling(O2ContextCurrentGState(self),value);
}

void O2ContextSetEncoding(O2ContextRef self,O2Encoding *value) {
   O2GStateSetFontEncoding(O2ContextCurrentGState(self),value);
}

void O2ContextSetPDFCharWidths(O2ContextRef self,O2PDFCharWidths *value) {
   [O2ContextCurrentGState(self) setPDFCharWidths:value];
}

void O2ContextSetCTM(O2ContextRef self,O2AffineTransform matrix) {
   if(self==nil)
    return;
    
   O2AffineTransform deviceTransform=self->_userToDeviceTransform;
   
   deviceTransform=O2AffineTransformConcat(matrix,deviceTransform);
   
   O2GStateSetDeviceSpaceCTM(O2ContextCurrentGState(self),deviceTransform);

   O2GStateSetUserSpaceCTM(O2ContextCurrentGState(self),matrix);
}

void O2ContextResetClip(O2ContextRef self) {
   if(self==nil)
    return;
    
   O2GState *gState=O2ContextCurrentGState(self);
   
   O2GStateResetClip(gState);
   
   [self clipToState:O2GStateClipState(gState)];
}

O2AffineTransform O2ContextGetTextRenderingMatrix(O2ContextRef self) {
   O2GState *gState=O2ContextCurrentGState(self);

   O2AffineTransform transformToDevice=gState->_deviceSpaceTransform;
   O2AffineTransform Tm=self->_textMatrix;

	return O2AffineTransformConcat(Tm,transformToDevice);
}

void O2ContextGetDefaultAdvances(O2ContextRef self,const O2Glyph *glyphs,O2Size *advances,size_t count) {
   O2GState         *gState=O2ContextCurrentGState(self);
   O2Font           *font=O2GStateFont(gState);
   int               intAdvances[count];
   O2Float           unitsPerEm=O2FontGetUnitsPerEm(font);
   O2Float           pointSize=O2GStatePointSize(gState);
   size_t            i;
   
   O2FontGetGlyphAdvances(font,glyphs,count,intAdvances);
    
    float scale = [font nativeSizeForSize:pointSize]/unitsPerEm;
    for(i=0;i<count;i++){
    advances[i].width=intAdvances[i]*scale;
    advances[i].height=0;
   }
}

void O2ContextConcatAdvancesToTextMatrix(O2ContextRef self,const O2Size *advances,size_t count){
   O2AffineTransform Tm=self->_textMatrix;
   O2Size            totalAdvance=O2SizeMake(0,0);
   size_t            i;
   
   for(i=0;i<count;i++){
    O2Size advance=O2SizeApplyAffineTransform(advances[i],Tm);
    
    totalAdvance.width+=advance.width;
    totalAdvance.height+=advance.height;
   }
      
   self->_textMatrix.tx+=totalAdvance.width;
   self->_textMatrix.ty+=totalAdvance.height;
}

O2GState *O2ContextCurrentGState(O2ContextRef self) {
   return self->_currentState;
}

// Temporary hacks

void O2ContextCopyBits(O2ContextRef self,O2Rect rect,O2Point point,int gState) {
   if(self==nil)
    return;

   [self copyBitsInRect:rect toPoint:point gState:gState];
}

bool O2ContextSupportsGlobalAlpha(O2ContextRef self)
{
	return [self supportsGlobalAlpha];
}

NSData *O2ContextCaptureBitmap(O2ContextRef self,O2Rect rect) {
   return [self captureBitmapInRect:rect];
}

bool O2ContextIsBitmapContext(O2ContextRef self)
{
	return [self isBitmapContext];
}
@end
