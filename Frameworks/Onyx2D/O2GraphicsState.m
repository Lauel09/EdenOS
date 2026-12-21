/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Onyx2D/O2GraphicsState.h>

#import <Onyx2D/O2Geometry.h>
#import <Onyx2D/O2Color.h>
#import <Onyx2D/O2ColorSpace.h>
#import <Onyx2D/O2MutablePath.h>
#import <Onyx2D/O2Font.h>
#import <Onyx2D/O2ClipState.h>
#import <Onyx2D/O2ClipPhase.h>
#import <Onyx2D/O2Path.h>
#import <Foundation/NSArray.h>
#import <Onyx2D/O2Exceptions.h>
#import <Onyx2D/O2Surface.h>

@implementation O2GState

-initWithDeviceTransform:(O2AffineTransform)deviceTransform {
   _deviceSpaceTransform=deviceTransform;
   _userSpaceTransform=O2AffineTransformIdentity;
   _clipState=[[O2ClipState alloc] init];
   _strokeColor=[[O2Color alloc] init];
   _fillColor=[[O2Color alloc] init];
   _fillColorIsDirty=YES;
   _font=nil;
   _pointSize=0;
   _fontIsDirty=YES;
   _encoding=nil;
   _pdfCharWidths=nil;
   _fontState=nil;
   _patternPhase=O2SizeMake(0,0);
   _lineWidth=1.0;
   _miterLimit=10;
   _blendMode=kO2BlendModeNormal;
   _interpolationQuality=kO2InterpolationDefault;
   _shouldAntialias=YES;
   _shouldSubpixelPositionFonts=YES;
   _shouldSubpixelQuantizeFonts=YES;
   _shouldSmoothFonts=YES;
   _fontSmoothingStyle=16;
   _fontSmoothingBackgroundColor=NULL;
   _hasFontSmoothingBackgroundColor=NO;
   _renderingIntent=kO2RenderingIntentRelativeColorimetric;
   _antialiasingQuality=64;
	_alpha = 1.;
   return self;
}

-initFlippedWithDeviceHeight:(O2Float)height {
   O2AffineTransform flip={1,0,0,-1,0,height};
   
   return [self initWithDeviceTransform:flip];
}

-initFlippedWithDeviceHeight:(O2Float)height concat:(O2AffineTransform)concat {
   O2AffineTransform flip={1,0,0,-1,0,height};

   return [self initWithDeviceTransform:O2AffineTransformConcat(flip,concat)];
}

-init {
   return [self initWithDeviceTransform:O2AffineTransformIdentity];
}

-(void)dealloc {
   [_clipState release];
   O2ColorRelease(_strokeColor);
   O2ColorRelease(_fillColor);
   [_font release];
   [_encoding release];
   [_pdfCharWidths release];
   [_fontState release];
   if(_dashLengths!=NULL)
    NSZoneFree(NULL,_dashLengths);
   O2ColorRelease(_fontSmoothingBackgroundColor);
   O2ColorRelease(_shadowColor);
   O2GaussianKernelRelease(_shadowKernel);
   NSDeallocateObject(self);
   return;
   [super dealloc];
}

O2GState *O2GStateCopyWithZone(O2GState *self,NSZone *zone) {
   O2GState *copy=NSCopyObject(self,0,zone);

   copy->_clipState=O2ClipStateCreateCopy(self->_clipState);
   copy->_strokeColor=O2ColorCreateCopy(self->_strokeColor);
   copy->_fillColor=O2ColorCreateCopy(self->_fillColor);
   copy->_font=[self->_font retain];
   copy->_encoding=[self->_encoding retain];
   copy->_pdfCharWidths=[self->_pdfCharWidths retain];
   copy->_fontState=[self->_fontState retain];
   if(self->_dashLengths!=NULL){
    int i;
    
    copy->_dashLengths=NSZoneMalloc(zone,sizeof(float)*self->_dashLengthsCount);
    for(i=0;i<self->_dashLengthsCount;i++)
     copy->_dashLengths[i]=self->_dashLengths[i];
   }
    
   copy->_shadowDeviceOffset=self->_shadowDeviceOffset;
   copy->_shadowColor=O2ColorCreateCopy(self->_shadowColor);
   
   copy->_shadowKernel=O2GaussianKernelRetain(self->_shadowKernel);
   
	copy->_alpha = self->_alpha;
	copy->_shouldSubpixelPositionFonts = self->_shouldSubpixelPositionFonts;
	copy->_shouldSubpixelQuantizeFonts = self->_shouldSubpixelQuantizeFonts;
	copy->_fontSmoothingStyle = self->_fontSmoothingStyle;
	copy->_fontSmoothingBackgroundColor = O2ColorCreateCopy(self->_fontSmoothingBackgroundColor);
	copy->_hasFontSmoothingBackgroundColor = self->_hasFontSmoothingBackgroundColor;
	
   return copy;
}

-(O2AffineTransform)userSpaceToDeviceSpaceTransform {
   return _deviceSpaceTransform;
}

O2AffineTransform O2GStateUserSpaceTransform(O2GState *self) {
   return self->_userSpaceTransform;
}

static O2Rect O2RectApplyTransform(O2Rect rect,O2AffineTransform transform) {
   O2Point p0=O2PointApplyAffineTransform(rect.origin,transform);
   O2Point p1=O2PointApplyAffineTransform(O2PointMake(rect.origin.x+rect.size.width,rect.origin.y),transform);
   O2Point p2=O2PointApplyAffineTransform(O2PointMake(rect.origin.x,rect.origin.y+rect.size.height),transform);
   O2Point p3=O2PointApplyAffineTransform(O2PointMake(rect.origin.x+rect.size.width,rect.origin.y+rect.size.height),transform);
   O2Float minx=MIN(MIN(p0.x,p1.x),MIN(p2.x,p3.x));
   O2Float miny=MIN(MIN(p0.y,p1.y),MIN(p2.y,p3.y));
   O2Float maxx=MAX(MAX(p0.x,p1.x),MAX(p2.x,p3.x));
   O2Float maxy=MAX(MAX(p0.y,p1.y),MAX(p2.y,p3.y));

   return O2RectMake(minx,miny,maxx-minx,maxy-miny);
}

-(O2Rect)clipBoundingBox {
   O2ClipState *clipState=O2GStateClipState(self);
   NSArray *phases=[clipState clipPhases];
   O2Rect result=O2RectZero;
   BOOL haveRect=NO;
   unsigned i;

   for(i=0;i<[phases count];i++){
    O2ClipPhase *phase=[phases objectAtIndex:i];
    O2Rect pathRect;

    if(O2ClipPhasePhaseType(phase)==O2ClipPhaseMask)
     pathRect=O2RectApplyTransform(O2ClipPhaseRect(phase),O2ClipPhaseTransform(phase));
    else
     pathRect=O2PathGetBoundingBox(O2ClipPhaseObject(phase));

    if(!haveRect){
     result=pathRect;
     haveRect=YES;
    }
    else {
     O2Float minx=MAX(O2RectGetMinX(result),O2RectGetMinX(pathRect));
     O2Float miny=MAX(O2RectGetMinY(result),O2RectGetMinY(pathRect));
     O2Float maxx=MIN(O2RectGetMaxX(result),O2RectGetMaxX(pathRect));
     O2Float maxy=MIN(O2RectGetMaxY(result),O2RectGetMaxY(pathRect));

     /* Disjoint clips are an empty clip: host CG reports CGRectNull, while a
        zero-area clip keeps its (non-null) rect. */
     if(maxx<minx || maxy<miny)
      return O2RectMake(INFINITY,INFINITY,0,0);
     result=O2RectMake(minx,miny,maxx-minx,maxy-miny);
    }
   }
   if(!haveRect)
    return O2RectMake(0,0,-1,-1);
   return [self convertRectToUserSpace:result];
}

-(O2InterpolationQuality)interpolationQuality {
   return _interpolationQuality;
}

-(O2Point)convertPointToDeviceSpace:(O2Point)point {
   return O2PointApplyAffineTransform(point,_deviceSpaceTransform);
}

-(O2Point)convertPointToUserSpace:(O2Point)point {
   return O2PointApplyAffineTransform(point,O2AffineTransformInvert(_deviceSpaceTransform));
}

-(O2Size)convertSizeToDeviceSpace:(O2Size)size {
   return O2SizeApplyAffineTransform(size,_deviceSpaceTransform);
}

-(O2Size)convertSizeToUserSpace:(O2Size)size {
   return O2SizeApplyAffineTransform(size,O2AffineTransformInvert(_deviceSpaceTransform));
}

-(O2Rect)convertRectToDeviceSpace:(O2Rect)rect {
   O2Point p0=[self convertPointToDeviceSpace:rect.origin];
   O2Point p1=[self convertPointToDeviceSpace:O2PointMake(rect.origin.x+rect.size.width,rect.origin.y)];
   O2Point p2=[self convertPointToDeviceSpace:O2PointMake(rect.origin.x,rect.origin.y+rect.size.height)];
   O2Point p3=[self convertPointToDeviceSpace:O2PointMake(rect.origin.x+rect.size.width,rect.origin.y+rect.size.height)];
   O2Float x0=p0.x,x1=p0.x,y0=p0.y,y1=p0.y;

   if(p1.x<x0)x0=p1.x; if(p1.x>x1)x1=p1.x; if(p1.y<y0)y0=p1.y; if(p1.y>y1)y1=p1.y;
   if(p2.x<x0)x0=p2.x; if(p2.x>x1)x1=p2.x; if(p2.y<y0)y0=p2.y; if(p2.y>y1)y1=p2.y;
   if(p3.x<x0)x0=p3.x; if(p3.x>x1)x1=p3.x; if(p3.y<y0)y0=p3.y; if(p3.y>y1)y1=p3.y;
   return O2RectMake(x0,y0,x1-x0,y1-y0);
}

-(O2Rect)convertRectToUserSpace:(O2Rect)rect {
   O2Point p0=[self convertPointToUserSpace:rect.origin];
   O2Point p1=[self convertPointToUserSpace:O2PointMake(rect.origin.x+rect.size.width,rect.origin.y)];
   O2Point p2=[self convertPointToUserSpace:O2PointMake(rect.origin.x,rect.origin.y+rect.size.height)];
   O2Point p3=[self convertPointToUserSpace:O2PointMake(rect.origin.x+rect.size.width,rect.origin.y+rect.size.height)];
   O2Float x0=p0.x,x1=p0.x,y0=p0.y,y1=p0.y;

   if(p1.x<x0)x0=p1.x; if(p1.x>x1)x1=p1.x; if(p1.y<y0)y0=p1.y; if(p1.y>y1)y1=p1.y;
   if(p2.x<x0)x0=p2.x; if(p2.x>x1)x1=p2.x; if(p2.y<y0)y0=p2.y; if(p2.y>y1)y1=p2.y;
   if(p3.x<x0)x0=p3.x; if(p3.x>x1)x1=p3.x; if(p3.y<y0)y0=p3.y; if(p3.y>y1)y1=p3.y;
   return O2RectMake(x0,y0,x1-x0,y1-y0);
}

void O2GStateSetDeviceSpaceCTM(O2GState *self,O2AffineTransform transform){
   self->_deviceSpaceTransform=transform;
   self->_fontIsDirty=YES;
}

void O2GStateSetUserSpaceCTM(O2GState *self,O2AffineTransform transform) {
   self->_userSpaceTransform=transform;
   self->_fontIsDirty=YES;
}

void O2GStateConcatCTM(O2GState *self,O2AffineTransform transform) {
   self->_deviceSpaceTransform=O2AffineTransformConcat(transform,self->_deviceSpaceTransform);
   self->_userSpaceTransform=O2AffineTransformConcat(transform,self->_userSpaceTransform);
   self->_fontIsDirty=YES;
}

O2ClipState *O2GStateClipState(O2GState *self){
   return self->_clipState;
}

void O2GStateResetClip(O2GState *self){
   O2ClipStateReset(self->_clipState);
}

void O2GStateAddClipToPath(O2GState *self,O2Path *path) {
   [self->_clipState addNonZeroWindingPath:path];
}

void O2GStateAddEvenOddClipToPath(O2GState *self,O2Path *path) {
   [self->_clipState addEvenOddWindingPath:path];
}

void O2GStateAddClipToMask(O2GState *self,O2Image *image,O2Rect rect) {
   [self->_clipState addMask:image inRect:rect transform:self->_deviceSpaceTransform];
}

O2ColorRef O2GStateStrokeColor(O2GState *self){
   return self->_strokeColor;
}

O2ColorRef O2GStateFillColor(O2GState *self){
   return self->_fillColor;
}

void O2GStateSetStrokeColor(O2GState *self,O2ColorRef color) {
   color=[color retain];
   [self->_strokeColor release];
   self->_strokeColor=color;
}

void O2GStateSetFillColor(O2GState *self,O2ColorRef color) {
   color=[color retain];
   [self->_fillColor release];
   self->_fillColor=color;
   self->_fillColorIsDirty=YES;
}

O2Size O2GStatePatternPhase(O2GState *self) {
   return self->_patternPhase;
}

void O2GStateSetPatternPhase(O2GState *self,O2Size value) {
   self->_patternPhase=value;
}

-(void)setStrokePattern:(O2Pattern *)pattern components:(const float *)components {
   O2ColorSpaceRef space=O2ColorGetColorSpace(_strokeColor);
   size_t count=O2ColorSpaceGetNumberOfComponents(space)+1;
   CGFloat values[count];

   for(size_t i=0;i<count;i++)
    values[i]=(components!=NULL)?components[i]:((i+1==count)?1.0f:0.0f);
   O2ColorRef color=O2ColorCreateWithCGFloatComponentsAndPattern(space,pattern,values);

   O2GStateSetStrokeColor(self,color);
   O2ColorRelease(color);
}

-(void)setFillPattern:(O2Pattern *)pattern components:(const float *)components {
   O2ColorSpaceRef space=O2ColorGetColorSpace(_fillColor);
   size_t count=O2ColorSpaceGetNumberOfComponents(space)+1;
   CGFloat values[count];

   for(size_t i=0;i<count;i++)
    values[i]=(components!=NULL)?components[i]:((i+1==count)?1.0f:0.0f);
   O2ColorRef color=O2ColorCreateWithCGFloatComponentsAndPattern(space,pattern,values);

   O2GStateSetFillColor(self,color);
   O2ColorRelease(color);
}

-(void)setTextDrawingMode:(int)textMode {
   _textDrawingMode=textMode;
}

O2FontRef O2GStateFont(O2GState *self){
   return self->_font;
}

O2Float O2GStatePointSize(O2GState *self) {
   return self->_pointSize;
}

O2Encoding *O2GStateEncoding(O2GState *self) {
   return self->_encoding;
}

O2PDFCharWidths *O2GStateCharWidths(O2GState *self) {
   return self->_pdfCharWidths;
}

-(O2Encoding *)encoding {
   return _encoding;
}

-(O2PDFCharWidths *)pdfCharWidths {
   return _pdfCharWidths;
}

-(void)setPDFCharWidths:(O2PDFCharWidths *)value {
   value=[value retain];
   [_pdfCharWidths release];
   _pdfCharWidths=value;
}

void O2GStateClearFontIsDirty(O2GState *self){
   self->_fontIsDirty=NO;
}

-(id)fontState {
   return _fontState;
}

-(void)setFontState:(id)fontState {
   fontState=[fontState retain];
   [_fontState release];
   _fontState=fontState;
}

void O2GStateSetFont(O2GState *self,O2Font *font) {
   if(font!=self->_font){
    font=[font retain];
    [self->_font release];
    self->_font=font;

    O2Encoding *encoding=[self->_font createEncodingForTextEncoding:kO2EncodingFontSpecific];     
    O2GStateSetFontEncoding(self,encoding);
    [encoding release];

    self->_fontIsDirty=YES;
   }
}

void O2GStateSetFontSize(O2GState *self,float size) {
   if(self->_pointSize!=size){
    self->_pointSize=size;
    self->_fontIsDirty=YES;
   }
}

void O2GStateSetFontEncoding(O2GState *self,O2Encoding *encoding){
   encoding=[encoding retain];
   [self->_encoding release];
   self->_encoding=encoding;
}

-(void)selectFontWithName:(const char *)name size:(float)size encoding:(O2TextEncoding)textEncoding {
   O2Font *font=O2FontCreateWithFontName([NSString stringWithCString:name encoding:NSUTF8StringEncoding]);
   
   O2GStateSetFont(self,font);
   O2GStateSetFontSize(self,size);
   O2Encoding *encoding=[_font createEncodingForTextEncoding:textEncoding];
   O2GStateSetFontEncoding(self,encoding);
   [encoding release];
   }
   
CGFloat O2GStateCharacterSpacing(O2GState *self) {
   return self->_characterSpacing;
}

CGFloat O2GStateWordSpacing(O2GState *self) {
   return self->_wordSpacing;
}

CGFloat O2GStateTextLeading(O2GState *self) {
   return self->_textLeading;
}

CGFloat O2GStateTextRise(O2GState *self) {
   return self->_textRise;
}

CGFloat O2GStateTextHorizontalScaling(O2GState *self) {
   return self->_textHorizontalScaling;
}

void O2GStateSetCharacterSpacing(O2GState *self,CGFloat value) {
   self->_characterSpacing=value;
}

void O2GStateSetWordSpacing(O2GState *self,CGFloat value) {
   self->_wordSpacing=value;
}

void O2GStateSetTextLeading(O2GState *self,CGFloat value) {
   self->_textLeading=value;
}

void O2GStateSetTextRise(O2GState *self,CGFloat value) {
   self->_textRise=value;
}

void O2GStateSetTextHorizontalScaling(O2GState *self,CGFloat value) {
   self->_textHorizontalScaling=value;
}

-(void)setShouldSmoothFonts:(BOOL)yesOrNo {
   _shouldSmoothFonts=yesOrNo;
   _fontIsDirty=YES;
}

-(void)setFontSmoothingStyle:(int)style {
   _fontSmoothingStyle=style;
   _fontIsDirty=YES;
}

-(int)fontSmoothingStyle {
   return _fontSmoothingStyle;
}

void O2GStateSetFontSmoothingBackgroundColor(O2GState *self,O2ColorRef color) {
   if(self==nil)
    return;
   O2ColorRef copy=(color!=NULL)?O2ColorCreateCopy(color):NULL;
   O2ColorRelease(self->_fontSmoothingBackgroundColor);
   self->_fontSmoothingBackgroundColor=copy;
   self->_hasFontSmoothingBackgroundColor=(copy!=NULL);
}

O2ColorRef O2GStateFontSmoothingBackgroundColor(O2GState *self) {
   return (self!=nil && self->_hasFontSmoothingBackgroundColor)?self->_fontSmoothingBackgroundColor:NULL;
}

void O2GStateSetLineWidth(O2GState *self,float width){
   self->_lineWidth=width;
}

void O2GStateSetLineCap(O2GState *self,int lineCap){
   self->_lineCap=lineCap;
}

void O2GStateSetLineJoin(O2GState *self,int lineJoin) {
   self->_lineJoin=lineJoin;
}

void O2GStateSetMiterLimit(O2GState *self,float limit) {
   self->_miterLimit=limit;
}

void O2GStateSetLineDash(O2GState *self,float phase,const float *lengths,unsigned count){
   self->_dashPhase=phase;
   self->_dashLengthsCount=count;
   
   if(self->_dashLengths!=NULL)
    NSZoneFree(NULL,self->_dashLengths);
    
   if(lengths==NULL || count==0)
    self->_dashLengths=NULL;
   else {
    int i;
    
    self->_dashLengths=NSZoneMalloc(NULL,sizeof(float)*count);
    for(i=0;i<count;i++)
     self->_dashLengths[i]=lengths[i];
   }
}

-(void)setRenderingIntent:(O2ColorRenderingIntent)intent {
   _renderingIntent=intent;
}

O2BlendMode O2GStateBlendMode(O2GState *self) {
	return self->_blendMode;
}

void O2GStateSetBlendMode(O2GState *self,O2BlendMode mode){
	self->_blendMode=mode;
}

float O2GStateAlpha(O2GState *self) {
	return self->_alpha;
}

void O2GStateSetAlpha(O2GState *self,float alpha){
	self->_alpha=alpha;
}

-(void)setFlatness:(float)flatness {
   _flatness=flatness;
}

-(void)setInterpolationQuality:(O2InterpolationQuality)quality {
   _interpolationQuality=quality;
}

-(void)setShadowOffset:(O2Size)offset blur:(float)blur color:(O2ColorRef )color {
   _shadowOffset=offset;
   _shadowDeviceOffset=O2SizeMake(offset.width,-offset.height);
   _shadowBlur=blur;
   color=[color retain];
   [_shadowColor release];
   _shadowColor=color;
   O2GaussianKernelRelease(_shadowKernel);
   /* CG blur b has an effective Gaussian sigma of ~0.469*b (measured on the
      host for b=2..40).  Blur 0 is a hard shadow, not a tiny blur (F67
      probe), so it keeps no kernel and the context composites it directly. */
   _shadowKernel=(_shadowColor==nil || blur<=0.0f)?NULL:O2CreateGaussianKernelWithDeviation(blur*0.469f);
}

-(void)setShadowOffset:(O2Size)offset blur:(float)blur {
   O2ColorSpaceRef colorSpace=O2ColorSpaceCreateDeviceRGB();
   float         components[4]={0,0,0,1.0/3.0};
   O2ColorRef color=O2ColorCreate(colorSpace,components);

   [self setShadowOffset:offset blur:blur color:color];
   [color release];
   [colorSpace release];
}

-(void)setShouldAntialias:(BOOL)flag {
   _shouldAntialias=flag;
}

// temporary

-(void)setAntialiasingQuality:(int)value {
   _antialiasingQuality=value;
}

@end
