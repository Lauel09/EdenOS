/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted,free of charge,to any person obtaining a copy of this software and associated documentation files (the "Software"),to deal in the Software without restriction,including without limitation the rights to use,copy,modify,merge,publish,distribute,sublicense,and/or sell copies of the Software,and to permit persons to whom the Software is furnished to do so,subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS",WITHOUT WARRANTY OF ANY KIND,EXPRESS OR IMPLIED,INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,DAMAGES OR OTHER LIABILITY,WHETHER IN AN ACTION OF CONTRACT,TORT OR OTHERWISE,ARISING FROM,OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGContext.h>
#import <Onyx2D/O2Context.h>
#import <Onyx2D/O2GraphicsState.h>
#import <Onyx2D/O2Color.h>
#import <Onyx2D/O2ColorSpace.h>
#import <Onyx2D/O2MutablePath.h>
#import "CGConversions.h"
#import <Foundation/NSArray.h>
#import <Foundation/NSValue.h>
#include <objc/runtime.h>
#include <stdlib.h>

static char kCGFontSmoothingStackKey;

static NSMutableArray *Z2FontSmoothingStack(CGContextRef context, bool create) {
   if (context == NULL) return nil;
   NSMutableArray *stack = (NSMutableArray *)objc_getAssociatedObject((id)context, &kCGFontSmoothingStackKey);
   if (stack == nil && create) {
      stack = [NSMutableArray arrayWithObject:[NSNumber numberWithInt:16]];
      objc_setAssociatedObject((id)context, &kCGFontSmoothingStackKey, stack, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   return stack;
}

/* Apple: CGContext.h uses CGFloat (double on LP64) for every geometry and
   color-component argument; Onyx2D's O2Float is float.  Scalar arguments
   convert implicitly, but component *arrays* must be converted element by
   element -- reinterpreting a CGFloat* as a float* reads the low 32 bits of
   each IEEE double, which is not a numeric conversion (0.0 -> 0.0, 1.0 -> 0.0)
   and is the cause of garbled colors/geometry in real Mac apps. */
static unsigned Z2ColorComponentCount(CGContextRef context, bool stroke) {
   O2ColorRef color = stroke ? O2ContextStrokeColor(context) : O2ContextFillColor(context);
   if (color == nil) return 4;
   O2ColorSpaceRef cs = O2ColorGetColorSpace(color);
   return (unsigned)O2ColorSpaceGetNumberOfComponents(cs) + 1; /* + alpha */
}

static void Z2ConvertComponents(const CGFloat *src, O2Float *dst, unsigned count) {
   for (unsigned i = 0; i < count; i++) dst[i] = (O2Float)src[i];
}

CGContextRef CGContextRetain(CGContextRef context) {
  return O2ContextRetain(context);
}

void CGContextRelease(CGContextRef context) {
   O2ContextRelease(context);
}

void CGContextSetAllowsAntialiasing(CGContextRef context,bool yesOrNo) {
   O2ContextSetAllowsAntialiasing(context,yesOrNo);
}

void CGContextBeginTransparencyLayer(CGContextRef context,CFDictionaryRef unused) {
   O2ContextBeginTransparencyLayer(context,(NSDictionary *)unused);
}

void CGContextBeginTransparencyLayerWithRect(CGContextRef context,CGRect rect,CFDictionaryRef unused) {
   O2ContextBeginTransparencyLayerWithRect(context,rect,(NSDictionary *)unused);
}

void CGContextEndTransparencyLayer(CGContextRef context) {
   O2ContextEndTransparencyLayer(context);
}

bool CGContextIsPathEmpty(CGContextRef context) {
   return O2ContextIsPathEmpty(context);
}

CGPoint CGContextGetPathCurrentPoint(CGContextRef context) {
   return O2ContextGetPathCurrentPoint(context);
}

CGRect CGContextGetPathBoundingBox(CGContextRef context) {
   if (O2ContextIsPathEmpty(context))
       return CGRectNull;
   return O2ContextGetPathBoundingBox(context);
}

bool CGContextSupportsGlobalAlpha(CGContextRef context) {
	return O2ContextSupportsGlobalAlpha(context);
}

bool CGContextIsBitmapContext(CGContextRef context) {
	return O2ContextIsBitmapContext(context);
}

bool CGContextPathContainsPoint(CGContextRef context,CGPoint point,CGPathDrawingMode pathMode) {
	return O2ContextPathContainsPoint(context,point,pathMode);
}

void CGContextBeginPath(CGContextRef context) {
   O2ContextBeginPath(context);
}

void CGContextClosePath(CGContextRef context) {
   O2ContextClosePath(context);
}

void CGContextMoveToPoint(CGContextRef context,CGFloat x,CGFloat y) {
   O2ContextMoveToPoint(context,x,y);
}

void CGContextAddLineToPoint(CGContextRef context,CGFloat x,CGFloat y) {
   O2ContextAddLineToPoint(context,x,y);
}

void CGContextAddCurveToPoint(CGContextRef context,CGFloat cx1,CGFloat cy1,CGFloat cx2,CGFloat cy2,CGFloat x,CGFloat y) {
   O2ContextAddCurveToPoint(context,cx1,cy1,cx2,cy2,x,y);
}

void CGContextAddQuadCurveToPoint(CGContextRef context,CGFloat cx1,CGFloat cy1,CGFloat x,CGFloat y) {
   O2ContextAddQuadCurveToPoint(context,cx1,cy1,x,y);
}

void CGContextAddLines(CGContextRef context,const CGPoint *points,size_t count) {
   O2ContextAddLines(context,points,count);
}

void CGContextAddRect(CGContextRef context,CGRect rect) {
   O2ContextAddRect(context,rect);
}

void CGContextAddRects(CGContextRef context,const CGRect *rects,size_t count) {
   O2ContextAddRects(context,rects,count);
}

void CGContextAddArc(CGContextRef context,CGFloat x,CGFloat y,CGFloat radius,CGFloat startRadian,CGFloat endRadian,bool clockwise) {
   O2ContextAddArc(context,x,y,radius,startRadian,endRadian,clockwise);
}

void CGContextAddArcToPoint(CGContextRef context,CGFloat x1,CGFloat y1,CGFloat x2,CGFloat y2,CGFloat radius) {
   O2ContextAddArcToPoint(context,x1,y1,x2,y2,radius);
}

void CGContextAddEllipseInRect(CGContextRef context,CGRect rect) {
   O2ContextAddEllipseInRect(context,rect);
}

void CGContextAddPath(CGContextRef context,CGPathRef path) {
   O2ContextAddPath(context,path);
}

void CGContextReplacePathWithStrokedPath(CGContextRef context) {
   O2ContextReplacePathWithStrokedPath(context);
}

CGPathRef CGContextCopyPath(CGContextRef context)
{
    return O2ContextCopyPath(context);
}

void CGContextSaveGState(CGContextRef context){
   NSMutableArray *stack = Z2FontSmoothingStack(context, false);
   if (stack != nil && [stack count] > 0) {
      [stack addObject:[stack lastObject]];
   }
   O2ContextSaveGState(context);
}

void CGContextRestoreGState(CGContextRef context){
   NSMutableArray *stack = Z2FontSmoothingStack(context, false);
   if (stack != nil && [stack count] > 1) {
      [stack removeLastObject];
   }
   O2ContextRestoreGState(context);
}

CGAffineTransform CGContextGetUserSpaceToDeviceSpaceTransform(CGContextRef context) {
   return CGAffineTransformFromO2(O2ContextGetUserSpaceToDeviceSpaceTransform(context));
}

CGAffineTransform CGContextGetCTM(CGContextRef context) {
   return CGAffineTransformFromO2(O2ContextGetCTM(context));
}

CGRect CGContextGetClipBoundingBox(CGContextRef context) {
   return O2ContextGetClipBoundingBox(context);
}

CGAffineTransform CGContextGetTextMatrix(CGContextRef context) {
   return CGAffineTransformFromO2(O2ContextGetTextMatrix(context));
}

CGInterpolationQuality CGContextGetInterpolationQuality(CGContextRef context) {
   return O2ContextGetInterpolationQuality(context);
}

CGPoint CGContextGetTextPosition(CGContextRef context) {
   return O2ContextGetTextPosition(context);
}

CGPoint CGContextConvertPointToDeviceSpace(CGContextRef context,CGPoint point) {
   return O2ContextConvertPointToDeviceSpace(context,point);
}

CGPoint CGContextConvertPointToUserSpace(CGContextRef context,CGPoint point) {
   return O2ContextConvertPointToUserSpace(context,point);
}

CGSize CGContextConvertSizeToDeviceSpace(CGContextRef context,CGSize size) {
   return O2ContextConvertSizeToDeviceSpace(context,size);
}

CGSize CGContextConvertSizeToUserSpace(CGContextRef context,CGSize size) {
   return O2ContextConvertSizeToUserSpace(context,size);
}

CGRect CGContextConvertRectToDeviceSpace(CGContextRef context,CGRect rect) {
   return O2ContextConvertRectToDeviceSpace(context,rect);
}

CGRect CGContextConvertRectToUserSpace(CGContextRef context,CGRect rect) {
   return O2ContextConvertRectToUserSpace(context,rect);
}

void CGContextSetCTM(CGContextRef context,CGAffineTransform matrix) {
   O2ContextSetCTM(context,O2AffineTransformFromCG(matrix));
}

void CGContextConcatCTM(CGContextRef context,CGAffineTransform matrix) {
   O2ContextConcatCTM(context,O2AffineTransformFromCG(matrix));
}

void CGContextTranslateCTM(CGContextRef context,CGFloat tx,CGFloat ty){
   O2ContextTranslateCTM(context,tx,ty);
}

void CGContextScaleCTM(CGContextRef context,CGFloat scalex,CGFloat scaley){
   O2ContextScaleCTM(context,scalex,scaley);
}

void CGContextRotateCTM(CGContextRef context,CGFloat radians) {
   O2ContextRotateCTM(context,radians);
}

void CGContextClip(CGContextRef context) {
   O2ContextClip(context);
}

void CGContextEOClip(CGContextRef context) {
   O2ContextEOClip(context);
}

void CGContextClipToMask(CGContextRef context,CGRect rect,CGImageRef image) {
   O2ContextClipToMask(context,rect,image);
}

void CGContextClipToRect(CGContextRef context,CGRect rect){
   O2ContextClipToRect(context,rect);
}

void CGContextClipToRects(CGContextRef context,const CGRect *rects,size_t count) {
   O2ContextClipToRects(context,rects,count);
}

void CGContextSetStrokeColorSpace(CGContextRef context,CGColorSpaceRef colorSpace) {
   O2ContextSetStrokeColorSpace(context,colorSpace);
}

void CGContextSetFillColorSpace(CGContextRef context,CGColorSpaceRef colorSpace) {
   O2ContextSetFillColorSpace(context,colorSpace);
}

void CGContextSetStrokeColor(CGContextRef context,const CGFloat *components) {
   O2Float f[16]; unsigned n = Z2ColorComponentCount(context, true);
   if (n > 16) n = 16;
   Z2ConvertComponents(components, f, n);
   O2ContextSetStrokeColor(context,f);
}

void CGContextSetStrokeColorWithColor(CGContextRef context,CGColorRef color) {
   O2ContextSetStrokeColorWithColor(context,color);
}

void CGContextSetGrayStrokeColor(CGContextRef context,CGFloat gray,CGFloat alpha) {
   O2ContextSetGrayStrokeColor(context,gray,alpha);
}

void CGContextSetRGBStrokeColor(CGContextRef context,CGFloat r,CGFloat g,CGFloat b,CGFloat alpha) {
   O2ContextSetRGBStrokeColor(context,r,g,b,alpha);
}

void CGContextSetCMYKStrokeColor(CGContextRef context,CGFloat c,CGFloat m,CGFloat y,CGFloat k,CGFloat alpha) {
   O2ContextSetCMYKStrokeColor(context,c,m,y,k,alpha);
}

void CGContextSetFillColor(CGContextRef context,const CGFloat *components) {
   O2Float f[16]; unsigned n = Z2ColorComponentCount(context, false);
   if (n > 16) n = 16;
   Z2ConvertComponents(components, f, n);
   O2ContextSetFillColor(context,f);
}

void CGContextSetFillColorWithColor(CGContextRef context,CGColorRef color) {
   O2ContextSetFillColorWithColor(context,color);
}

void CGContextSetGrayFillColor(CGContextRef context,CGFloat gray,CGFloat alpha) {
   O2ContextSetGrayFillColor(context,gray,alpha);
}

void CGContextSetRGBFillColor(CGContextRef context,CGFloat r,CGFloat g,CGFloat b,CGFloat alpha) {
   O2ContextSetRGBFillColor(context,r,g,b,alpha);
}

void CGContextSetCMYKFillColor(CGContextRef context,CGFloat c,CGFloat m,CGFloat y,CGFloat k,CGFloat alpha) {
   O2ContextSetCMYKFillColor(context,c,m,y,k,alpha);
}

void CGContextSetAlpha(CGContextRef context,CGFloat alpha) {
   if(alpha<0)
    alpha=0;
   else if(alpha>1)
    alpha=1;
   O2ContextSetAlpha(context,alpha);
}

void CGContextSetPatternPhase(CGContextRef context,CGSize phase) {
   O2ContextSetPatternPhase(context,phase);
}

void CGContextSetStrokePattern(CGContextRef context,CGPatternRef pattern,const CGFloat *components) {
   /* Colored patterns pass NULL components (SDK); O2 defaults them. */
   if (components == NULL) { O2ContextSetStrokePattern(context,pattern,NULL); return; }
   O2Float f[4]; Z2ConvertComponents(components, f, 4);
   O2ContextSetStrokePattern(context,pattern,f);
}

void CGContextSetFillPattern(CGContextRef context,CGPatternRef pattern,const CGFloat *components) {
   if (components == NULL) { O2ContextSetFillPattern(context,pattern,NULL); return; }
   O2Float f[4]; Z2ConvertComponents(components, f, 4);
   O2ContextSetFillPattern(context,pattern,f);
}

void CGContextSetTextMatrix(CGContextRef context,CGAffineTransform matrix) {
   O2ContextSetTextMatrix(context,O2AffineTransformFromCG(matrix));
}

void CGContextSetTextPosition(CGContextRef context,CGFloat x,CGFloat y) {
   O2ContextSetTextPosition(context,x,y);
}

void CGContextSetCharacterSpacing(CGContextRef context,CGFloat spacing) {
   O2ContextSetCharacterSpacing(context,spacing);
}

void CGContextSetTextDrawingMode(CGContextRef context,CGTextDrawingMode textMode) {
   O2ContextSetTextDrawingMode(context,textMode);
}

void CGContextSetFont(CGContextRef context,CGFontRef font) {
   O2ContextSetFont(context,font);
}

void CGContextSetFontSize(CGContextRef context,CGFloat size) {
   O2ContextSetFontSize(context,size);
}

void CGContextSelectFont(CGContextRef context,const char *name,CGFloat size,CGTextEncoding encoding) {
   O2ContextSelectFont(context,name,size,encoding);
}

void CGContextSetShouldSmoothFonts(CGContextRef context,bool yesOrNo) {
   O2ContextSetShouldSmoothFonts(context,yesOrNo);
}

void CGContextSetLineWidth(CGContextRef context,CGFloat width) {
   if(width<0)
    return;
   O2ContextSetLineWidth(context,width);
}

void CGContextSetLineCap(CGContextRef context,CGLineCap lineCap) {
   if(lineCap<kCGLineCapButt || lineCap>kCGLineCapSquare)
    lineCap=kCGLineCapButt;
   O2ContextSetLineCap(context,lineCap);
}

void CGContextSetLineJoin(CGContextRef context,CGLineJoin lineJoin) {
   if(lineJoin<kCGLineJoinMiter || lineJoin>kCGLineJoinBevel)
    lineJoin=kCGLineJoinMiter;
   O2ContextSetLineJoin(context,lineJoin);
}

void CGContextSetMiterLimit(CGContextRef context,CGFloat miterLimit) {
   if(miterLimit<1)
    miterLimit=1;
   O2ContextSetMiterLimit(context,miterLimit);
}

void CGContextSetLineDash(CGContextRef context,CGFloat phase,const CGFloat *lengths,size_t count) {
   O2Float *f = (O2Float *)malloc(count * sizeof(O2Float));
   if (f == NULL) return;
   for (size_t i = 0; i < count; i++) f[i] = (O2Float)lengths[i];
   O2ContextSetLineDash(context,(O2Float)phase,f,(unsigned)count);
   free(f);
}

/* CG and O2 order the last two intents differently (CG: perceptual,
   saturation; O2: saturation, perceptual), so both directions map. */
static O2ColorRenderingIntent O2FromCGRenderingIntent(CGColorRenderingIntent intent) {
   switch (intent) {
    case kCGRenderingIntentPerceptual: return kO2RenderingIntentPerceptual;
    case kCGRenderingIntentSaturation: return kO2RenderingIntentSaturation;
    default: return (O2ColorRenderingIntent)intent;
   }
}

static CGColorRenderingIntent CGFromO2RenderingIntent(O2ColorRenderingIntent intent) {
   switch (intent) {
    case kO2RenderingIntentPerceptual: return kCGRenderingIntentPerceptual;
    case kO2RenderingIntentSaturation: return kCGRenderingIntentSaturation;
    default: return (CGColorRenderingIntent)intent;
   }
}

void CGContextSetRenderingIntent(CGContextRef context,CGColorRenderingIntent renderingIntent) {
   if(renderingIntent<kCGRenderingIntentDefault || renderingIntent>kCGRenderingIntentSaturation)
    return;
   O2ContextSetRenderingIntent(context,O2FromCGRenderingIntent(renderingIntent));
}

void CGContextSetBlendMode(CGContextRef context,CGBlendMode blendMode) {
   if(blendMode<kCGBlendModeNormal || blendMode>kCGBlendModePlusLighter)
    return;
   O2ContextSetBlendMode(context,blendMode);
}

void CGContextSetFlatness(CGContextRef context,CGFloat flatness) {
   if(flatness<0)
    return;
   O2ContextSetFlatness(context,flatness);
}

void CGContextSetInterpolationQuality(CGContextRef context,CGInterpolationQuality quality) {
   O2ContextSetInterpolationQuality(context,quality);
} 

void CGContextSetShadowWithColor(CGContextRef context,CGSize offset,CGFloat blur,CGColorRef color) {
   O2ContextSetShadowWithColor(context,offset,blur,color);
}

void CGContextSetShadow(CGContextRef context,CGSize offset,CGFloat blur) {
   O2ContextSetShadow(context,offset,blur);
}

void CGContextSetShouldAntialias(CGContextRef context,bool yesOrNo) {
   O2ContextSetShouldAntialias(context,yesOrNo);
}

void CGContextStrokeLineSegments(CGContextRef context,const CGPoint *points,size_t count) {
   O2ContextStrokeLineSegments(context,points,count);
}

void CGContextStrokeRect(CGContextRef context,CGRect rect) {
   O2ContextStrokeRect(context,rect);
}

void CGContextStrokeRectWithWidth(CGContextRef context,CGRect rect,CGFloat width) {
   O2ContextStrokeRectWithWidth(context,rect,width);
}

void CGContextStrokeEllipseInRect(CGContextRef context,CGRect rect) {
   O2ContextStrokeEllipseInRect(context,rect);
}

void CGContextFillRect(CGContextRef context,CGRect rect) {
   O2ContextFillRect(context,rect);
}

void CGContextFillRects(CGContextRef context,const CGRect *rects,size_t count) {
   O2ContextFillRects(context,rects,count);
}

void CGContextFillEllipseInRect(CGContextRef context,CGRect rect) {
   O2ContextFillEllipseInRect(context,rect);
}

void CGContextDrawPath(CGContextRef context,CGPathDrawingMode pathMode) {
   O2ContextDrawPath(context,pathMode);
}

void CGContextStrokePath(CGContextRef context) {
   O2ContextStrokePath(context);
}

void CGContextFillPath(CGContextRef context) {
   O2ContextFillPath(context);
}

void CGContextEOFillPath(CGContextRef context) {
   O2ContextEOFillPath(context);
}

void CGContextClearRect(CGContextRef context,CGRect rect) {
   O2ContextClearRect(context,rect);
}

void CGContextShowGlyphs(CGContextRef context,const CGGlyph *glyphs,size_t count) {
   O2ContextShowGlyphs(context,glyphs,count);
}

void CGContextShowGlyphsAtPoint(CGContextRef context,CGFloat x,CGFloat y,const CGGlyph *glyphs,size_t count) {
   O2ContextShowGlyphsAtPoint(context,x,y,glyphs,count);
}

void CGContextShowGlyphsAtPositions(CGContextRef context,const CGGlyph *glyphs,const CGPoint *Lpositions,size_t count) {
   if (context == NULL || glyphs == NULL || Lpositions == NULL || count == 0)
      return;
   CGAffineTransform tm = CGContextGetTextMatrix(context);
   for (size_t i = 0; i < count; i++) {
      CGFloat ux = tm.a * Lpositions[i].x + tm.c * Lpositions[i].y + tm.tx;
      CGFloat uy = tm.b * Lpositions[i].x + tm.d * Lpositions[i].y + tm.ty;
      O2ContextShowGlyphsAtPoint(context, (O2Float)ux, (O2Float)uy, &glyphs[i], 1);
   }
}

void CGContextShowGlyphsWithAdvances(CGContextRef context,const CGGlyph *glyphs,const CGSize *advances,size_t count) {
   O2ContextShowGlyphsWithAdvances(context,glyphs,advances,count);
}

void CGContextShowText(CGContextRef context,const char *text,size_t count) {
   O2ContextShowText(context,text,count);
}

void CGContextShowTextAtPoint(CGContextRef context,CGFloat x,CGFloat y,const char *text,size_t count) {
   O2ContextShowTextAtPoint(context,x,y,text,count);
}

void CGContextDrawShading(CGContextRef context,CGShadingRef shading) {
   O2ContextDrawShading(context,shading);
}  

void CGContextDrawImage(CGContextRef context,CGRect rect,CGImageRef image) {
   O2ContextDrawImage(context,rect,image);
}

void CGContextDrawLayerAtPoint(CGContextRef context,CGPoint point,CGLayerRef layer) {
   O2ContextDrawLayerAtPoint(context,point,layer);
}

void CGContextDrawLayerInRect(CGContextRef context,CGRect rect,CGLayerRef layer) {
   O2ContextDrawLayerInRect(context,rect,layer);
}

void CGContextDrawPDFPage(CGContextRef context,CGPDFPageRef page) {
   O2ContextDrawPDFPage(context,page);
}

void CGContextFlush(CGContextRef context) {
   O2ContextFlush(context);
}

void CGContextSynchronize(CGContextRef context) {
   O2ContextSynchronize(context);
}

void CGContextBeginPage(CGContextRef context,const CGRect *mediaBox) {
   O2ContextBeginPage(context,mediaBox);
}

void CGContextEndPage(CGContextRef context) {
   O2ContextEndPage(context);
}

/// temporary hacks

void CGContextResetClip(CGContextRef context) {
   O2ContextResetClip(context);
}

void CGContextCopyBits(CGContextRef context,CGRect rect,CGPoint point,int gState) {
   O2ContextCopyBits(context,rect,point,gState);
}

CFDataRef CGContextCaptureBitmap(CGContextRef context,CGRect rect) {
   return (CFDataRef)O2ContextCaptureBitmap(context,rect);
}

/* Host-measured state getters: the values live in the current O2 graphics
   state (except allows-antialiasing, which is context level and is not
   saved/restored, matching the host). */
static O2GState *Z2CurrentState(CGContextRef context) {
    return context != NULL ? O2ContextCurrentGState(context) : NULL;
}

CGFloat CGContextGetLineWidth(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? state->_lineWidth : 0;
}

CGLineCap CGContextGetLineCap(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? (CGLineCap)state->_lineCap : kCGLineCapButt;
}

CGLineJoin CGContextGetLineJoin(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? (CGLineJoin)state->_lineJoin : kCGLineJoinMiter;
}

CGFloat CGContextGetMiterLimit(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? state->_miterLimit : 0;
}

CGFloat CGContextGetAlpha(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? state->_alpha : 0;
}

CGBlendMode CGContextGetBlendMode(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? (CGBlendMode)state->_blendMode : kCGBlendModeNormal;
}

CGFloat CGContextGetFlatness(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? state->_flatness : 0;
}

bool CGContextGetShouldAntialias(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? state->_shouldAntialias : false;
}

bool CGContextGetAllowsAntialiasing(CGContextRef context) {
    return O2ContextAllowsAntialiasing(context) ? true : false;
}

CGColorRenderingIntent CGContextGetRenderingIntent(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? CGFromO2RenderingIntent(state->_renderingIntent) : kCGRenderingIntentDefault;
}

CGFloat CGContextGetCharacterSpacing(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? state->_characterSpacing : 0;
}

CGTextDrawingMode CGContextGetTextDrawingMode(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? (CGTextDrawingMode)state->_textDrawingMode : kCGTextFill;
}

CGFontRef CGContextGetFont(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? (CGFontRef)state->_font : NULL;
}

CGFloat CGContextGetFontSize(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? state->_pointSize : 0;
}

bool CGContextGetShouldSmoothFonts(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? state->_shouldSmoothFonts : false;
}

void CGContextSetAllowsFontSmoothing(CGContextRef context, bool yesOrNo) {
    O2ContextSetAllowsFontSmoothing(context, yesOrNo);
}

bool CGContextGetAllowsFontSmoothing(CGContextRef context) {
    return O2ContextAllowsFontSmoothing(context) ? true : false;
}

void CGContextSetFontSmoothingStyle(CGContextRef context, int style) {
    NSMutableArray *stack = Z2FontSmoothingStack(context, true);
    if (stack != nil && [stack count] > 0) {
        [stack replaceObjectAtIndex:[stack count] - 1 withObject:[NSNumber numberWithInt:style]];
    }
}

int CGContextGetFontSmoothingStyle(CGContextRef context) {
    NSMutableArray *stack = Z2FontSmoothingStack(context, false);
    if (stack != nil && [stack count] > 0) {
        return [[stack lastObject] intValue];
    }
    return 16;
}

void CGContextSetAllowsFontSubpixelPositioning(CGContextRef context, bool yesOrNo) {
    O2ContextSetAllowsFontSubpixelPositioning(context, yesOrNo);
}

bool CGContextGetAllowsFontSubpixelPositioning(CGContextRef context) {
    return O2ContextAllowsFontSubpixelPositioning(context) ? true : false;
}

void CGContextSetAllowsFontSubpixelQuantization(CGContextRef context, bool yesOrNo) {
    O2ContextSetAllowsFontSubpixelQuantization(context, yesOrNo);
}

bool CGContextGetAllowsFontSubpixelQuantization(CGContextRef context) {
    return O2ContextAllowsFontSubpixelQuantization(context) ? true : false;
}

void CGContextSetShouldSubpixelPositionFonts(CGContextRef context, bool yesOrNo) {
    O2GState *state = Z2CurrentState(context);
    if (state != NULL) state->_shouldSubpixelPositionFonts = yesOrNo;
}

bool CGContextGetShouldSubpixelPositionFonts(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? state->_shouldSubpixelPositionFonts : false;
}

void CGContextSetShouldSubpixelQuantizeFonts(CGContextRef context, bool yesOrNo) {
    O2GState *state = Z2CurrentState(context);
    if (state != NULL) state->_shouldSubpixelQuantizeFonts = yesOrNo;
}

bool CGContextGetShouldSubpixelQuantizeFonts(CGContextRef context) {
    O2GState *state = Z2CurrentState(context);
    return state != NULL ? state->_shouldSubpixelQuantizeFonts : false;
}

/* Host-measured: a bitmap context reports headroom 1 and rejects a set
   (returns false, value unchanged).  No ravyn context is EDR capable. */
float CGContextGetEDRTargetHeadroom(CGContextRef context) {
    return 1.0f;
}

bool CGContextSetEDRTargetHeadroom(CGContextRef context, float headroom) {
    return false;
}

void CGContextSynchronizeAttributes(CGContextRef context) {
    if (context != NULL)
        O2ContextSynchronize(context);
}

/* Host-measured: the image is scaled to rect's size, then tiles the whole
   clip with the grid anchored at rect's origin; rect does not clip. */
void CGContextDrawTiledImage(CGContextRef context, CGRect rect, CGImageRef image) {
    if (context == NULL || image == NULL)
        return;
    CGFloat width = rect.size.width, height = rect.size.height;
    if (width <= 0 || height <= 0)
        return;
    CGRect clip = CGContextGetClipBoundingBox(context);
    CGFloat startX = rect.origin.x + floor((clip.origin.x - rect.origin.x) / width) * width;
    CGFloat startY = rect.origin.y + floor((clip.origin.y - rect.origin.y) / height) * height;
    for (CGFloat y = startY; y < CGRectGetMaxY(clip); y += height)
        for (CGFloat x = startX; x < CGRectGetMaxX(clip); x += width)
            CGContextDrawImage(context, CGRectMake(x, y, width, height), image);
}
