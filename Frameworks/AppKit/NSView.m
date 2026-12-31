/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
                 2009-2010 Markus Hitter <mah@jump-ing.de>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#include <stdlib.h>
#include <string.h>
#import <objc/runtime.h>
#import <AppKit/NSView.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSWindow-Private.h>
#import <AppKit/NSCursor.h>
#import <AppKit/NSCursorRect.h>
#import <AppKit/NSTrackingArea.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSScrollView.h>
#import <AppKit/NSClipView.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsContextFunctions.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSBitmapImageRep.h>
#import <AppKit/NSWorkspace.h>
#import <AppKit/NSDraggingManager.h>
#import <AppKit/NSDragging.h>
#import <AppKit/NSPrintOperation.h>
#import <AppKit/NSPrintInfo.h>
#import <Foundation/NSKeyedArchiver.h>
#import <AppKit/NSPasteboard.h>
#import <AppKit/NSObject+BindingSupport.h>
#import <Onyx2D/O2Context.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSViewBackingLayer.h>
#import <CoreGraphics/CGWindow.h>
#import <QuartzCore/CALayerContext.h>
#import <QuartzCore/CABasicAnimation.h>
#import <QuartzCore/CATransaction.h>
#import <AppKit/NSView+AutoLayout.h>

NSString * const NSViewFrameDidChangeNotification=@"NSViewFrameDidChangeNotification";
NSString * const NSViewBoundsDidChangeNotification=@"NSViewBoundsDidChangeNotification";
NSString * const NSViewFocusDidChangeNotification=@"NSViewFocusDidChangeNotification";
NSString * const NSTextInputContextKeyboardSelectionDidChangeNotification = @"NSTextInputContextKeyboardSelectionDidChangeNotification";

static char kNSViewFrameCenterRotationKey;
static char kNSViewAlphaValueKey;
static char kNSViewBackgroundFiltersKey;
static char kNSViewPreservesContentKey;
static char kNSViewCanDrawConcurrentlyKey;
static char kNSViewAcceptsTouchKey;
static char kNSViewWantsRestingTouchesKey;
static char kNSViewFullScreenKey;
static char kNSViewFullScreenSavedStyleKey;
static char kNSViewFullScreenSavedFrameKey;
static char kNSViewAnimatorProxyKey;
static char kEdenViewAppearanceKey;
static char kEdenViewBestResolutionOpenGLKey;

@interface CALayer (EdenAppKitRender)
- (void)_renderSelfInContext:(CGContextRef)ctx;
- (void)_renderSublayer:(CALayer *)sublayer inContext:(CGContextRef)ctx;
- (BOOL)contentsAreFlipped;
@end

static inline void edenSyncLayerGeometryFlipped(NSView *self, CALayer *layer) {
   if (layer == nil || ![layer respondsToSelector:@selector(setGeometryFlipped:)])
      return;
   CALayer *parentLayer = [[self superview] layer];
   BOOL parentFlipped = (parentLayer != nil && [parentLayer respondsToSelector:@selector(contentsAreFlipped)])
       ? [parentLayer contentsAreFlipped]
       : NO;
   [layer setGeometryFlipped:([self isFlipped] != parentFlipped)];
}

static inline void edenRenderLayerSelf(NSView *self, CGContextRef ctx) {
   CALayer *layer = [self layer];
   if (layer == nil || ctx == NULL)
      return;
   BOOL flipDiff = ([layer contentsAreFlipped] != [self isFlipped]);
   if (flipDiff) {
      NSRect b = [self bounds];
      CGContextSaveGState(ctx);
      CGContextTranslateCTM(ctx, 0.0, b.origin.y * 2.0 + b.size.height);
      CGContextScaleCTM(ctx, 1.0, -1.0);
   }
   [layer _renderSelfInContext:ctx];
   if (flipDiff)
      CGContextRestoreGState(ctx);
}

@interface NSView(NSView_forward)
-(CGAffineTransform)transformFromWindow;
-(CGAffineTransform)transformToWindow;
-(CGAffineTransform)transformToLayer;
-(void)_trackingAreasChanged;
-(void)_edenRemoveConstraintsReferencingSubtreeFromAncestors:(NSView *)oldSuperview;
-(void)_edenCleanupAutoLayoutOnDealloc;
@end

@protocol NSTextInputClient
- (void)insertText:(id)string replacementRange:(NSRange)replacementRange;
- (void)doCommandBySelector:(SEL)selector;
- (void)setMarkedText:(id)string selectedRange:(NSRange)selectedRange replacementRange:(NSRange)replacementRange;
- (void)unmarkText;
- (NSRange)selectedRange;
- (NSRange)markedRange;
- (BOOL)hasMarkedText;
- (NSAttributedString *)attributedSubstringForProposedRange:(NSRange)range actualRange:(NSRangePointer)actualRange;
- (NSArray *)validAttributesForMarkedText;
- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actualRange;
- (NSUInteger)characterIndexForPoint:(NSPoint)point;
@optional
- (NSAttributedString *)attributedString;
- (CGFloat)fractionOfDistanceThroughGlyphForPoint:(NSPoint)point;
- (CGFloat)baselineDeltaForCharacterAtIndex:(NSUInteger)anIndex;
- (NSInteger)windowLevel;
- (BOOL)drawsVerticallyForCharacterAtIndex:(NSUInteger)charIndex;
@end

@interface CALayer (EdenHostViewLink)
- (void)_edenSetHostView:(NSView *)view;
- (NSView *)_edenHostView;
@end

@interface NSWindow (EdenAppearanceRedraw)
- (void)_edenNoteRedrawFromView:(NSView *)view rect:(NSRect)rect;
- (BOOL)_isBackingCGContext:(CGContextRef)ctx;
@end

static inline void NSViewAttachLayerHost(NSView *self, CALayer *layer) {
   if(layer!=nil)
    [layer _edenSetHostView:self];
}

static inline void NSViewDetachLayerHost(NSView *self, CALayer *layer) {
   if(layer!=nil && [layer _edenHostView]==self)
    [layer _edenSetHostView:nil];
}

@interface _NSViewAnimatorProxy : NSObject {
   NSView *_target;
}
- (instancetype)initWithTarget:(NSView *)target;
@end

@implementation _NSViewAnimatorProxy
- (instancetype)initWithTarget:(NSView *)target {
   self=[super init];
   if(self!=nil)
    _target=target;
   return self;
}
- (id)forwardingTargetForSelector:(SEL)selector {
   (void)selector;
   return _target;
}
- (BOOL)respondsToSelector:(SEL)selector {
   return [super respondsToSelector:selector] || [_target respondsToSelector:selector];
}
- (BOOL)isKindOfClass:(Class)aClass {
   return [super isKindOfClass:aClass] || [_target isKindOfClass:aClass];
}
- (NSMethodSignature *)methodSignatureForSelector:(SEL)selector {
   NSMethodSignature *signature=[super methodSignatureForSelector:selector];
   if(signature!=nil)
    return signature;
   return [_target methodSignatureForSelector:selector];
}
- (void)forwardInvocation:(NSInvocation *)invocation {
   if(_target!=nil && [_target respondsToSelector:[invocation selector]])
    [invocation invokeWithTarget:_target];
   else
    [super forwardInvocation:invocation];
}
@end

@implementation NSView

static BOOL NSViewLayersEnabled=YES;

+(void)initialize {
   if(self!=[NSView class])
    return;

   /* Enabled by default on EdenOS; set NSViewLayersEnabled=0 to disable. */
   const char *value=getenv("NSViewLayersEnabled");
   if(value!=NULL && *value!='\0' && strcmp(value,"0")==0)
    NSViewLayersEnabled=NO;
   else
    NSViewLayersEnabled=YES;
}

+(NSView *)focusView {
   return [NSCurrentFocusStack() lastObject];
}

+(NSMenu *)defaultMenu {
   return nil;
}

+(NSFocusRingType)defaultFocusRingType {
   return NSFocusRingTypeExterior;
}

-(void)encodeWithCoder:(NSCoder *)coder {
   if([super respondsToSelector:@selector(encodeWithCoder:)])
    [super encodeWithCoder:coder];
   if([coder allowsKeyedCoding]){
    [coder encodeRect:_frame forKey:@"NSFrame"];
    [coder encodeRect:_bounds forKey:@"NSBounds"];
    [coder encodeBool:_isHidden forKey:@"NSHidden"];
    [coder encodeInteger:_tag forKey:@"NSTag"];
    [coder encodeInteger:_autoresizingMask forKey:@"NSAutoresizingMask"];
    [coder encodeBool:_autoresizesSubviews forKey:@"NSAutoresizesSubviews"];
    [coder encodeBool:_postsNotificationOnFrameChange forKey:@"NSPostsFrameChangedNotifications"];
    [coder encodeBool:_postsNotificationOnBoundsChange forKey:@"NSPostsBoundsChangedNotifications"];
    [coder encodeDouble:_frameRotation forKey:@"NSFrameRotation"];
    [coder encodeDouble:_boundsRotation forKey:@"NSBoundsRotation"];
    [coder encodeInteger:_focusRingType forKey:@"NSFocusRingType"];
    if(_subviews!=nil)
     [coder encodeObject:_subviews forKey:@"NSSubviews"];
   }
}

-(id)initWithCoder:(NSCoder *)coder {
   [super initWithCoder:coder];

   if([coder allowsKeyedCoding]){
    NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;
    unsigned           vFlags=[keyed decodeIntForKey:@"NSvFlags"];

    _frame=NSZeroRect;
    if([keyed containsValueForKey:@"NSFrame"])
     _frame=[keyed decodeRectForKey:@"NSFrame"];
    else if([keyed containsValueForKey:@"NSFrameSize"])
     _frame.size=[keyed decodeSizeForKey:@"NSFrameSize"];

    _bounds.origin=NSMakePoint(0,0);
    _bounds.size=_frame.size;
    _window=nil;
    _superview=nil;
    _subviews=[NSMutableArray new];
    _postsNotificationOnFrameChange=YES;
    _postsNotificationOnBoundsChange=YES;
    _autoresizingMask=vFlags&0x3F;
    if([keyed containsValueForKey:@"NSvFlags"]) {
     _autoresizesSubviews=(vFlags&0x100)?YES:NO;
    }
// Despite the fact it appears _autoresizesSubviews is encoded in the flags, it should always be ON
// *** Do not turn off or base on the flags unless you have an alternative for enabling it when it
// should be.
     _autoresizesSubviews=YES;
    _isHidden=(vFlags&0x80000000)?YES:NO;
    _tag= 0; // IB assigns a default tag id of 0 - which is different from the default in the docs.
    if([keyed containsValueForKey:@"NSTag"])
     _tag=[keyed decodeIntegerForKey:@"NSTag"];

    // Subviews come in from the nib in back to front order
    NSArray *decodedSubviews = [keyed decodeObjectForKey:@"NSSubviews"];
    if ([decodedSubviews isKindOfClass:[NSArray class]]) {
     for (id sub in decodedSubviews) {
      if ([sub isKindOfClass:[NSView class]] && sub != self)
       [_subviews addObject:sub];
     }
    }
    [_subviews makeObjectsPerformSelector:@selector(viewWillMoveToSuperview:) withObject:self];
    [_subviews makeObjectsPerformSelector:@selector(_setSuperview:) withObject:self];
    [_subviews makeObjectsPerformSelector:@selector(viewDidMoveToSuperview)];

    _needsDisplay=YES;
    _invalidRectCount=0;
    _invalidRects=NULL;
    _trackingAreas=[[NSMutableArray alloc] init];
    if([keyed containsValueForKey:@"NSClipsToBounds"])
     [self setClipsToBounds:[keyed decodeBoolForKey:@"NSClipsToBounds"]];
    [self setWantsLayer:[keyed decodeBoolForKey:@"NSViewIsLayerTreeHost"]];

    _layerContentsRedrawPolicy=[keyed decodeIntegerForKey:@"NSViewLayerContentsRedrawPolicy"];

    _contentFilters=[[keyed decodeObjectForKey:@"NSViewContentFilters"] retain];
    NSString *ident=[keyed decodeObjectForKey:@"NSReuseIdentifierKey"];
    if(ident==nil)
     ident=[keyed decodeObjectForKey:@"NSUserInterfaceItemIdentifier"];
    if([ident isKindOfClass:[NSString class]])
     [self setIdentifier:ident];
   }
   else {
    [NSException raise:NSInvalidArgumentException format:@"%@ can not initWithCoder:%@",[self class], [coder class]];
   }

   return self;
}

-(id)init {
   return [self initWithFrame:NSMakeRect(0,0,1,1)];
}

-(id)initWithFrame:(NSRect)frame {
   _frame=frame;
   _bounds.origin=NSMakePoint(0,0);
   _bounds.size=frame.size;
   _window=nil;
   _menu=nil;
   _superview=nil;
   _subviews=[NSMutableArray new];
   _postsNotificationOnFrameChange=YES;
   _postsNotificationOnBoundsChange=YES;
   _autoresizesSubviews=YES;
   _autoresizingMask=NSViewNotSizable;
   _tag=-1; // according to the docs - loading from a nib gets a default of 0.
   _needsDisplay=YES;
   _invalidRectCount=0;
   _invalidRects=NULL;
   _trackingAreas=[[NSMutableArray alloc] init];

   _validTransforms=NO;
   _transformFromWindow=CGAffineTransformIdentity;
   _transformToWindow=CGAffineTransformIdentity;
   _transformToLayer=CGAffineTransformIdentity;

   return self;
}

-(void)dealloc {

    // Do this first?
    [self _unbindAllBindings];
    [self _edenCleanupAutoLayoutOnDealloc];

   _window=nil;
   [_menu release];

   _superview=nil;
   [_subviews makeObjectsPerformSelector:@selector(_setSuperview:) withObject:nil];

   [_subviews release];
   [_draggedTypes release];
   [_trackingAreas release];
   [_contentFilters release];

   if(_invalidRects!=NULL) {
    NSZoneFree(NULL,_invalidRects);
   }

    if (_rectsBeingRedrawn!=NULL) {
        NSZoneFree(NULL, _rectsBeingRedrawn);
    }
   NSViewDetachLayerHost(self,_layer);
   [_layer release];

   [_layerContext invalidate];
   [_layerContext release];

   [super dealloc];
}

static void invalidateTransform(NSView *self){
   self->_validTransforms=NO;
   self->_validTrackingAreas=NO;

   for(NSView *check in self->_subviews)
    invalidateTransform(check);

}

static CGAffineTransform concatViewTransform(CGAffineTransform result,NSView *view,NSView *superview,BOOL doFrame,BOOL flip){
   (void)superview;
   NSRect bounds=[view bounds];
   NSRect frame=[view frame];

   if(doFrame)
   result=CGAffineTransformTranslate(result,frame.origin.x,frame.origin.y);

    // Apply bounds scaling to fit in the frame
    CGFloat sx = (NSWidth(bounds) != 0) ? (NSWidth(frame)/NSWidth(bounds)) : 1.0;
    CGFloat sy = (NSHeight(bounds) != 0) ? (NSHeight(frame)/NSHeight(bounds)) : 1.0;
    CGAffineTransform scale = CGAffineTransformMakeScale(sx, sy);
    result=CGAffineTransformConcat(scale,result);

   if(flip){
    CGAffineTransform flipTransform=CGAffineTransformMake(1,0,0,-1,0,bounds.size.height);

    result=CGAffineTransformConcat(flipTransform,result);
   }
   result=CGAffineTransformTranslate(result,-bounds.origin.x,-bounds.origin.y);

   CGFloat centerRot=[objc_getAssociatedObject(view,&kNSViewFrameCenterRotationKey) doubleValue];
   if(centerRot!=0.0){
    CGFloat cx=NSMidX(frame),cy=NSMidY(frame);
    result=CGAffineTransformTranslate(result,cx,cy);
    result=CGAffineTransformRotate(result,centerRot*3.14159265358979323846/180.0);
    result=CGAffineTransformTranslate(result,-cx,-cy);
   }
   if(view->_frameRotation!=0.0)
    result=CGAffineTransformRotate(result,view->_frameRotation*3.14159265358979323846/180.0);
   if(view->_boundsRotation!=0.0){
    CGFloat bx=NSMidX(bounds),by=NSMidY(bounds);
    result=CGAffineTransformTranslate(result,bx,by);
    result=CGAffineTransformRotate(result,view->_boundsRotation*3.14159265358979323846/180.0);
    result=CGAffineTransformTranslate(result,-bx,-by);
   }

   return result;
}

-(CGAffineTransform)createTransformToWindow {
   CGAffineTransform result;
   NSView *superview=[self superview];
   BOOL    doFrame=YES;
   BOOL    flip;

   if(superview==nil){
    result=CGAffineTransformIdentity;
    flip=[self isFlipped];
   }
   else {
    result=[superview transformToWindow];
    flip=([self isFlipped]!=[superview isFlipped]);
   }

   result=concatViewTransform(result,self,superview,doFrame,flip);

   return result;
}

-(CGAffineTransform)createTransformToLayer {
   CGAffineTransform result=CGAffineTransformIdentity;
   NSRect bounds=[self bounds];

   if([self isFlipped]){
    CGAffineTransform flip=CGAffineTransformMake(1,0,0,-1,0,bounds.size.height);

    result=CGAffineTransformConcat(flip,result);
   }
   result=CGAffineTransformTranslate(result,-bounds.origin.x,-bounds.origin.y);

   return result;
}

-(NSRect)calculateVisibleRect {
   if([self isHiddenOrHasHiddenAncestor])
    return NSZeroRect;

   if([self superview]==nil)
    return [self bounds];
   else {
    NSRect result=[[self superview] visibleRect];

    result=[self convertRect:result fromView:[self superview]];

    result=NSIntersectionRect(result,[self bounds]);

    return result;
   }
}

static inline void configureLayerGeometry(NSView *self){
   CALayer *layer=self->_layer;

   if(layer==nil)
    return;

   [CATransaction begin];
   [CATransaction setDisableActions:YES];

   [layer setAnchorPoint:CGPointMake(0,0)];

   if([layer superlayer]==nil)
    [layer setPosition:CGPointMake(0,0)];
   else
    [layer setPosition:self->_frame.origin];

   [layer setBounds:self->_bounds];
   [CATransaction commit];
}

static inline void buildTransformsIfNeeded(NSView *self) {
   if(!self->_validTransforms){
    self->_transformToWindow=[self createTransformToWindow];
    self->_transformFromWindow=CGAffineTransformInvert(self->_transformToWindow);
    self->_transformToLayer=[self createTransformToLayer];
    self->_validTransforms=YES;

    self->_visibleRect=[self calculateVisibleRect];
    configureLayerGeometry(self);
   }
}

-(CGAffineTransform)transformFromWindow {
   buildTransformsIfNeeded(self);

   return _transformFromWindow;
}

-(CGAffineTransform)transformToWindow {
   buildTransformsIfNeeded(self);

   return _transformToWindow;
}


-(CGAffineTransform)transformToLayer {
   buildTransformsIfNeeded(self);

   return _transformToLayer;
}

-(NSRect)frame {
   return _frame;
}

-(CGFloat)frameRotation {
   return _frameRotation;
}

-(CGFloat)frameCenterRotation {
   return [objc_getAssociatedObject(self,&kNSViewFrameCenterRotationKey) doubleValue];
}

-(NSRect)bounds {
   return _bounds;
}

-(CGFloat)boundsRotation {
   return _boundsRotation;
}

-(BOOL)isRotatedFromBase {
   return _frameRotation!=0.0 || _boundsRotation!=0.0;
}

-(BOOL)isRotatedOrScaledFromBase {
   if([self isRotatedFromBase])
    return YES;
   return _bounds.size.width!=_frame.size.width || _bounds.size.height!=_frame.size.height;
}

-(void)translateOriginToPoint:(NSPoint)point {
   NSRect bounds=[self bounds];
   bounds.origin.x+=point.x;
   bounds.origin.y+=point.y;
   [self setBounds:bounds];
}

-(void)rotateByAngle:(CGFloat)angle {
   [self setBoundsRotation:[self boundsRotation]+angle];
}

-(BOOL)postsFrameChangedNotifications {
   return _postsNotificationOnFrameChange;
}

-(BOOL)postsBoundsChangedNotifications {
   return _postsNotificationOnBoundsChange;
}

-(void)scaleUnitSquareToSize:(NSSize)size {
   if(size.width==0.0 || size.height==0.0)
    return;
   NSRect bounds=[self bounds];
   bounds.size.width/=size.width;
   bounds.size.height/=size.height;
   [self setBounds:bounds];
}

-(NSWindow *)window {
   return _window;
}

-(NSView *)superview {
   return _superview;
}

-(BOOL)isDescendantOf:(NSView *)other {
   NSView *check=self;

   do {
    if(check==other)
     return YES;

    check=[check superview];
   }while(check!=nil);

   return NO;
}

-(NSView *)ancestorSharedWithView:(NSView *)view {
   if(view==nil)
    return nil;
   if(view==self)
    return self;
   NSView *a=self;
   while(a!=nil){
    NSView *b=view;
    while(b!=nil){
     if(a==b)
      return a;
     b=[b superview];
    }
    a=[a superview];
   }
   return nil;
}

-(NSScrollView *)enclosingScrollView {
   id result=[self superview];

   for(;result!=nil;result=[result superview])
    if([result isKindOfClass:[NSScrollView class]])
     return result;

   return nil;
}

-(NSRect)adjustScroll:(NSRect)toRect {
   return toRect;
}

-(NSArray *)subviews {
   return _subviews;
}

-(BOOL)autoresizesSubviews {
   return _autoresizesSubviews;
}

-(NSUInteger)autoresizingMask {
   return _autoresizingMask;
}

-(NSFocusRingType)focusRingType {
   return _focusRingType;
}

static const char kNSViewIdentifierKey = 0;

-(NSString *)identifier {
   return objc_getAssociatedObject(self, &kNSViewIdentifierKey);
}

-(void)setIdentifier:(NSString *)identifier {
   objc_setAssociatedObject(self, &kNSViewIdentifierKey, identifier, OBJC_ASSOCIATION_COPY_NONATOMIC);
}

-(NSInteger)tag {
   return _tag;
}

-(BOOL)isFlipped {
   return NO;
}

-(BOOL)isOpaque {
   return NO;
}

-(BOOL)allowsVibrancy {
   return NO;
}

-(CGFloat)alphaValue {
   NSNumber *value=objc_getAssociatedObject(self,&kNSViewAlphaValueKey);
   return value!=nil ? [value doubleValue] : 1.0;
}

-(void)setAlphaValue:(CGFloat)alpha {
   if(alpha<0.0)
    alpha=0.0;
   else if(alpha>1.0)
    alpha=1.0;
   objc_setAssociatedObject(self,&kNSViewAlphaValueKey,[NSNumber numberWithDouble:alpha],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   [self setNeedsDisplay:YES];
}

-(NSInteger)gState {
   return 0;
}

-(NSRect)visibleRect {
   buildTransformsIfNeeded(self);

   return _visibleRect;
}

-(BOOL)wantsDefaultClipping {
   return YES;
}

-(NSBitmapImageRep *)bitmapImageRepForCachingDisplayInRect:(NSRect)rect {
   NSRect backing=[self convertRectToBacking:rect];
   NSInteger width=(NSInteger)ceil(backing.size.width);
   NSInteger height=(NSInteger)ceil(backing.size.height);
   if(width<1)
    width=1;
   if(height<1)
    height=1;
   NSBitmapImageRep *rep=[[NSBitmapImageRep alloc]
                           initWithBitmapDataPlanes:NULL
                           pixelsWide:width
                           pixelsHigh:height
                           bitsPerSample:8
                           samplesPerPixel:4
                           hasAlpha:YES
                           isPlanar:NO
                           colorSpaceName:NSDeviceRGBColorSpace
                           bytesPerRow:0
                           bitsPerPixel:0];
   return [rep autorelease];
}

-(void)cacheDisplayInRect:(NSRect)rect toBitmapImageRep:(NSBitmapImageRep *)imageRep {
   if(imageRep==nil)
    return;
   NSGraphicsContext *context=[NSGraphicsContext graphicsContextWithBitmapImageRep:imageRep];
   if(context==nil)
    return;
   [NSGraphicsContext saveGraphicsState];
   [NSGraphicsContext setCurrentContext:context];
   CGFloat scale=[self _backingScaleFactor];
   CGContextRef cg=[context graphicsPort];
   CGContextScaleCTM(cg,scale,scale);
   CGContextTranslateCTM(cg,-rect.origin.x,-rect.origin.y);
   [self displayRectIgnoringOpacity:rect inContext:context];
   [NSGraphicsContext restoreGraphicsState];
}

-(BOOL)isHidden {
   return _isHidden;
}

-(BOOL)isHiddenOrHasHiddenAncestor {
   return _isHidden || [_superview isHiddenOrHasHiddenAncestor];
}

-(void)setHidden:(BOOL)flag {
    flag=flag?YES:NO;

    if (_isHidden != flag) {
        invalidateTransform(self);
        if ((_isHidden = flag)) {
            id view=[_window firstResponder];

            if ([view isKindOfClass:[NSView class]])
                for (; view; view = [view superview]) {
                    if (self==view) {
                        [_window makeFirstResponder:[self nextValidKeyView]];
                        break;
                    }
                }
        }

        [[self superview] setNeedsDisplay:YES];

        if(_isHidden)
            [self viewDidHide];
        else
            [self viewDidUnhide];
   }
}

-(void)viewDidHide {
    // do nothing?
}

-(void)viewDidUnhide {
    // do nothing?
}

-(BOOL)canBecomeKeyView {
   return [self acceptsFirstResponder] && ![self isHiddenOrHasHiddenAncestor];
}

// Cocoa does that for views, despite the "The default implementation returns NO" from the documentation
-(BOOL)needsPanelToBecomeKey {
    return [self acceptsFirstResponder];
}

-(NSView *)nextKeyView {
   return _nextKeyView;
}

-(NSView *)nextValidKeyView {
   NSView *result=[self nextKeyView];

    while(result!=nil && ![result canBecomeKeyView]) {
        // prevent an infinite loop
        if(result==self)
            return nil;

        result=[result nextKeyView];
    }


   return result;
}

-(NSView *)previousKeyView {
   return _previousKeyView;
}

-(NSView *)previousValidKeyView {
    NSView *result=[self previousKeyView];

    while(result!=nil && ![result canBecomeKeyView]) {
        // prevent an infinite loop
        if(result==self)
            return nil;
        result=[result previousKeyView];
    }

    return result;
}

-(NSMenu *)menu {
   return _menu;
}

-(NSMenu *)menuForEvent:(NSEvent *)event {
   NSMenu *result=[self menu];

   if(result==nil) {
    result=[[self class] defaultMenu];

    if(result) {
     NSArray *itemArray=[result itemArray];
     int i,count=[itemArray count];
     for(i=0;i<count;i++) {
      NSMenuItem *item = [itemArray objectAtIndex:i];
      [item setTarget:self];
     }
    }
   }

   return result;
}

static const char kNSViewEnclosingMenuItemKey = 0;

-(void)_setEnclosingMenuItem:(NSMenuItem *)item {
   objc_setAssociatedObject(self, &kNSViewEnclosingMenuItemKey, item, OBJC_ASSOCIATION_ASSIGN);
}

-(NSMenuItem *)enclosingMenuItem {
   for (NSView *view = self; view != nil; view = [view superview]) {
      NSMenuItem *item = objc_getAssociatedObject(view, &kNSViewEnclosingMenuItemKey);
      if (item != nil)
         return item;
   }
   return nil;
}

-(NSString *)toolTip {
   NSUInteger i,count=[_trackingAreas count];
   NSString *toolTip=nil;

   // In case there's more than one ToolTip the behavior
   // is undocumented. Return the first one.
   for(i=0;i<count;i++){
    NSTrackingArea *area=[_trackingAreas objectAtIndex:i];

    if([area _isToolTip]==YES){
     toolTip=[area owner];
     break;
    }
   }

   return toolTip;
}

-(id)viewWithTag:(NSInteger)tag {
   NSUInteger i,count=[_subviews count];

   if(_tag==tag)
    return self;

   for(i=0;i<count;i++){
    NSView *view=[[_subviews objectAtIndex:i] viewWithTag:tag];

    if(view!=nil)
     return view;
   }

   return nil;
}

-(NSView *)hitTest:(NSPoint)point
{
    if(_isHidden) {
        return nil;
    }

    point = [self convertPoint:point fromView:[self superview]];

    if(NSMouseInRect(point, [self visibleRect], [self isFlipped]) == NO){
        return nil;
    } else {
        // Subviews are ordered back to front so we need to go
        // front to back in order to hit test correctly.
        NSArray *subviews = [self subviews];
        int      count = [subviews count];

        while (--count >= 0) {
            NSView *check = [subviews objectAtIndex: count];
            NSView *hit = [check hitTest: point];

            if (hit != nil) {
                return hit;
            }
        }
    }
    return self;
}

-(NSPoint)convertPoint:(NSPoint)point fromView:(NSView *)viewOrNil {
   NSView           *fromView=(viewOrNil!=nil)?viewOrNil:[[self window] _backgroundView];
   CGAffineTransform toWindow=[fromView transformToWindow];
   CGAffineTransform fromWindow=[self transformFromWindow];

   return CGPointApplyAffineTransform(CGPointApplyAffineTransform(point,toWindow),fromWindow);
}

-(NSPoint)convertPoint:(NSPoint)point toView:(NSView *)viewOrNil {
   NSView           *toView=(viewOrNil!=nil)?viewOrNil:[[self window] _backgroundView];
   CGAffineTransform toWindow=[self transformToWindow];
   CGAffineTransform fromWindow=[toView transformFromWindow];

   return CGPointApplyAffineTransform(CGPointApplyAffineTransform(point,toWindow),fromWindow);
}

-(NSSize)convertSize:(NSSize)size fromView:(NSView *)viewOrNil {
   NSView           *fromView=(viewOrNil!=nil)?viewOrNil:[[self window] _backgroundView];
   CGAffineTransform toWindow=[fromView transformToWindow];
   CGAffineTransform fromWindow=[self transformFromWindow];

   return CGSizeApplyAffineTransform(CGSizeApplyAffineTransform(size,toWindow),fromWindow);
}

-(NSSize)convertSize:(NSSize)size toView:(NSView *)viewOrNil {
   NSView           *toView=(viewOrNil!=nil)?viewOrNil:[[self window] _backgroundView];
   CGAffineTransform toWindow=[self transformToWindow];
   CGAffineTransform fromWindow=[toView transformFromWindow];

   return CGSizeApplyAffineTransform(CGSizeApplyAffineTransform(size,toWindow),fromWindow);
}

-(NSRect)convertRect:(NSRect)rect fromView:(NSView *)viewOrNil {
   NSView           *fromView=(viewOrNil!=nil)?viewOrNil:[[self window] _backgroundView];
   CGAffineTransform toWindow=[fromView transformToWindow];
   CGAffineTransform fromWindow=[self transformFromWindow];
   NSPoint           point1=rect.origin;
   NSPoint           point2=NSMakePoint(NSMaxX(rect),NSMaxY(rect));

   point1= CGPointApplyAffineTransform(CGPointApplyAffineTransform(point1,toWindow),fromWindow);
   point2= CGPointApplyAffineTransform(CGPointApplyAffineTransform(point2,toWindow),fromWindow);
   if(point2.y<point1.y){
    float temp=point2.y;
    point2.y=point1.y;
    point1.y=temp;
   }

   return NSMakeRect(point1.x,point1.y,point2.x-point1.x,point2.y-point1.y);
}

-(NSRect)convertRect:(NSRect)rect toView:(NSView *)viewOrNil {
   NSView           *toView=(viewOrNil!=nil)?viewOrNil:[[self window] _backgroundView];
   CGAffineTransform toWindow=[self transformToWindow];
   CGAffineTransform fromWindow=[toView transformFromWindow];
   NSPoint           point1=rect.origin;
   NSPoint           point2=NSMakePoint(NSMaxX(rect),NSMaxY(rect));

   point1= CGPointApplyAffineTransform(CGPointApplyAffineTransform(point1,toWindow),fromWindow);
   point2= CGPointApplyAffineTransform(CGPointApplyAffineTransform(point2,toWindow),fromWindow);
   if(point2.y<point1.y){
    float temp=point2.y;
    point2.y=point1.y;
    point1.y=temp;
   }

   return NSMakeRect(point1.x,point1.y,point2.x-point1.x,point2.y-point1.y);
}

-(NSRect)centerScanRect:(NSRect)rect {
   float minx=floor(NSMinX(rect)+0.5);
   float miny=floor(NSMinY(rect)+0.5);
   float maxx=floor(NSMaxX(rect)+0.5);
   float maxy=floor(NSMaxY(rect)+0.5);

   return NSMakeRect(minx,miny,maxx-minx,maxy-miny);
}

typedef struct _NSViewFrameNotifSuppress {
   NSView *view;
   struct _NSViewFrameNotifSuppress *prev;
} _NSViewFrameNotifSuppress;

static __thread _NSViewFrameNotifSuppress *s_frameNotifSuppress = NULL;

static BOOL _nsviewIsSuppressingFrameNotif(NSView *view) {
   for (_NSViewFrameNotifSuppress *node = s_frameNotifSuppress; node != NULL; node = node->prev) {
      if (node->view == view)
         return YES;
   }
   return NO;
}

-(void)setFrame:(NSRect)frame {
   BOOL originWillChange = !NSEqualPoints(_frame.origin, frame.origin);
   BOOL sizeWillChange = !NSEqualSizes(_frame.size, frame.size);

   if (originWillChange && sizeWillChange) {
      NSPoint oldOrigin = _frame.origin;
      NSSize oldSize = _frame.size;
      _NSViewFrameNotifSuppress suppress = { self, s_frameNotifSuppress };
      s_frameNotifSuppress = &suppress;
      [self setFrameOrigin:frame.origin];
      s_frameNotifSuppress = suppress.prev;

      [self setFrameSize:frame.size];

      if (NSEqualSizes(_frame.size, oldSize) && !NSEqualPoints(_frame.origin, oldOrigin) &&
          _postsNotificationOnFrameChange && !_nsviewIsSuppressingFrameNotif(self))
         [[NSNotificationCenter defaultCenter] postNotificationName:NSViewFrameDidChangeNotification object:self];
   } else {
      [self setFrameOrigin:frame.origin];
      [self setFrameSize:frame.size];
   }
}

-(void)setFrameSize:(NSSize)size {
   if(NSEqualSizes(_frame.size, size))
    return;

   NSSize oldSize=_bounds.size;

    if (_bounds.size.width == 0 || _bounds.size.height == 0 || _frame.size.width == 0 || _frame.size.height == 0) {
        // No valid current bounds or frame size - just update bounds size to match frame size
        _bounds.size=size;
    } else {
        // Get the bounds->frame transform
        CGAffineTransform transform=concatViewTransform(CGAffineTransformIdentity,self,nil,YES,NO);
        // ... and invert it so we can get the new bounds size from the new frame size
        transform = CGAffineTransformInvert(transform);

        _bounds.size=CGSizeApplyAffineTransform(size, transform);
    }
    _frame.size=size;
    [self setNeedsLayout:YES];

    [_window invalidateCursorRectsForView:self]; // this also invalidates tracking areas

   if(_autoresizesSubviews){
    [self resizeSubviewsWithOldSize:oldSize];
   }

    NSRect layerFrame=_frame;

    if(_superview!=nil)
        layerFrame=[_superview convertRect:layerFrame toView:nil];

    [_layerContext setFrame:layerFrame];

   invalidateTransform(self);

   if(_postsNotificationOnFrameChange && !_nsviewIsSuppressingFrameNotif(self))
    [[NSNotificationCenter defaultCenter] postNotificationName:NSViewFrameDidChangeNotification object:self];
}

-(void)setFrameOrigin:(NSPoint)origin {
   if(NSEqualPoints(_frame.origin, origin))
    return;

   _frame.origin=origin;

   [_window invalidateCursorRectsForView:self]; // this also invalidates tracking areas

   NSRect layerFrame=_frame;

   if(_superview!=nil)
       layerFrame=[_superview convertRect:layerFrame toView:nil];

   [_layerContext setFrame:layerFrame];

   invalidateTransform(self);

   if(_postsNotificationOnFrameChange && !_nsviewIsSuppressingFrameNotif(self))
    [[NSNotificationCenter defaultCenter] postNotificationName:NSViewFrameDidChangeNotification object:self];
}

-(void)setFrameRotation:(CGFloat)angle {
   if(_frameRotation==angle)
    return;
   _frameRotation=angle;
   invalidateTransform(self);
   [self setNeedsDisplay:YES];
}

-(void)setFrameCenterRotation:(CGFloat)angle {
   objc_setAssociatedObject(self,&kNSViewFrameCenterRotationKey,[NSNumber numberWithDouble:angle],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   invalidateTransform(self);
   [self setNeedsDisplay:YES];
}

-(void)setBounds:(NSRect)bounds {
    if (!NSEqualRects(bounds, _bounds)) {
        _bounds=bounds;
        invalidateTransform(self);

        [_window invalidateCursorRectsForView:self]; // this also invalidates tracking areas

        if(_postsNotificationOnBoundsChange)
            [[NSNotificationCenter defaultCenter] postNotificationName:NSViewBoundsDidChangeNotification object:self];
    }
}

-(void)setBoundsSize:(NSSize)size {
   NSRect bounds=[self bounds];

   bounds.size=size;

   [self setBounds:bounds];
}

-(void)setBoundsOrigin:(NSPoint)origin {
   NSRect bounds=[self bounds];

   bounds.origin=origin;

   [self setBounds:bounds];
}

-(void)setBoundsRotation:(CGFloat)angle {
   if(_boundsRotation==angle)
    return;
   _boundsRotation=angle;
   invalidateTransform(self);
   [self setNeedsDisplay:YES];
}

-(void)setPostsFrameChangedNotifications:(BOOL)flag {
   _postsNotificationOnFrameChange=flag;
}

-(void)setPostsBoundsChangedNotifications:(BOOL)flag {
   _postsNotificationOnBoundsChange=flag;
}

-(void)_setWindow:(NSWindow *)window {
    if (_window != window) {
        BOOL windowRecalulatesKeyViewLoop = [window autorecalculatesKeyViewLoop];
        if (windowRecalulatesKeyViewLoop)
            [self setNextKeyView:nil];

        [self viewWillMoveToWindow:window];

        _window=window;

        [_subviews makeObjectsPerformSelector:_cmd withObject:window];
        _validTrackingAreas=NO;
        [_window invalidateCursorRectsForView:self]; // this also invalidates tracking areas

        if (windowRecalulatesKeyViewLoop)
            [_window recalculateKeyViewLoop];

        [self viewDidMoveToWindow];
    }
}

-(void)_setSuperview:superview {
   _superview=superview;

   [_window invalidateCursorRectsForView:self]; // this also invalidates tracking areas

   [self setNextResponder:superview];
}

-(void)_insertSubview:(NSView *)view atIndex:(NSUInteger)index {
   if(view==nil || view==self || [self isDescendantOf:view])
    return;

   [view retain];
   if([view superview]==self)
    [_subviews removeObjectIdenticalTo:view];
   else{
    [view removeFromSuperview];

    [view _setWindow:_window];

    [view viewWillMoveToSuperview:self];
    [view _setSuperview:self];
   }

   if(index==NSNotFound)
    [_subviews addObject:view];
   else
    [_subviews insertObject:view atIndex:index];
   [view release];

   invalidateTransform(view);

   [self setNeedsDisplayInRect:[view frame]];

   [view viewDidMoveToSuperview];

   if(_wantsLayer){
    if(![view wantsLayer])
     [view setWantsLayer:YES];
    else
     [view _addLayerToSuperlayer];
   }
}

-(void)addSubview:(NSView *)view {
   if(view==nil) // yes, this is silently ignored
    return;

   [self _insertSubview:view atIndex:NSNotFound];
}

-(void)addSubview:(NSView *)view positioned:(NSWindowOrderingMode)ordering relativeTo:(NSView *)relativeTo {
   NSUInteger index=[_subviews indexOfObjectIdenticalTo:relativeTo];

   if(index==NSNotFound)
    index=(ordering==NSWindowBelow)?0:NSNotFound;
   else
    index=(ordering==NSWindowBelow)?index:((index+1==[_subviews count])?NSNotFound:index+1);

   [self _insertSubview:view atIndex:index];
}

-(void)replaceSubview:(NSView *)oldView with:(NSView *)newView {
   NSUInteger index=[_subviews indexOfObjectIdenticalTo:oldView];

   [oldView retain];
   [oldView removeFromSuperview];
   [self _insertSubview:newView atIndex:index];
   [oldView release];
}

-(void)setSubviews:(NSArray *)array {
// This method marks as needing display per doc.s

   while([_subviews count])
    [[_subviews lastObject] removeFromSuperview];

   for(NSView *view in array){
    [self addSubview:view];
    [view setNeedsDisplay:YES];
}
}

-(void)sortSubviewsUsingFunction:(NSComparisonResult (*)(id, id, void *))compareFunction context:(void *)context {
   if(compareFunction==NULL)
    return;
   [_subviews sortUsingFunction:compareFunction context:context];
}

-(void)didAddSubview:(NSView *)subview {
   // MACOS-NOOP: macOS default hook is empty.
   (void)subview;
}

-(void)willRemoveSubview:(NSView *)subview {
   // MACOS-NOOP: macOS default hook is empty.
   (void)subview;
}

-(void)setAutoresizesSubviews:(BOOL)flag {
   _autoresizesSubviews=flag;
}

-(void)setAutoresizingMask:(NSUInteger)mask {
   _autoresizingMask=mask;
}

-(void)setFocusRingType:(NSFocusRingType)value {
   _focusRingType=value;
   [self setNeedsDisplay:YES];
}

-(void)setTag:(NSInteger)tag {
   _tag=tag;
}

-(void)_setPreviousKeyView:(NSView *)previous {
    _previousKeyView = previous;
}

-(void)setNextKeyView:(NSView *)next {
    if (next)
        [next _setPreviousKeyView:self];
    else
        [_nextKeyView _setPreviousKeyView:nil];

    _nextKeyView = next;
}

-(BOOL)acceptsFirstMouse:(NSEvent *)event {
   // MACOS-NOOP: macOS default NSView returns NO.
   (void)event;
   return NO;
}

-(BOOL)acceptsTouchEvents {
   return [objc_getAssociatedObject(self,&kNSViewAcceptsTouchKey) boolValue];
}

-(void)setAcceptsTouchEvents:(BOOL)accepts {
   objc_setAssociatedObject(self,&kNSViewAcceptsTouchKey,[NSNumber numberWithBool:accepts],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(BOOL)wantsRestingTouches {
   return [objc_getAssociatedObject(self,&kNSViewWantsRestingTouchesKey) boolValue];
}

-(void)setWantsRestingTouches:(BOOL)wants {
   objc_setAssociatedObject(self,&kNSViewWantsRestingTouchesKey,[NSNumber numberWithBool:wants],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

static const char kNSViewAllowedTouchTypesKey = 0;

-(NSTouchTypeMask)allowedTouchTypes {
   NSNumber *val=objc_getAssociatedObject(self,&kNSViewAllowedTouchTypesKey);
   return val ? [val unsignedIntegerValue] : NSTouchTypeMaskDirect;
}

-(void)setAllowedTouchTypes:(NSTouchTypeMask)mask {
   objc_setAssociatedObject(self,&kNSViewAllowedTouchTypesKey,[NSNumber numberWithUnsignedInteger:mask],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)setToolTip:(NSString *)string {
   [self removeAllToolTips];
   if(string!=nil && ![string isEqualToString:@""])
    [self addToolTipRect:[self bounds] owner:string userData:NULL];
}

-(NSToolTipTag)addToolTipRect:(NSRect)rect owner:object userData:(void *)userData {
   NSTrackingArea *area=nil;

   area=[[NSTrackingArea alloc] _initWithRect:rect options:0 owner:object userData:userData retainUserData:NO isToolTip:YES isLegacy:NO];
   [_trackingAreas addObject:area];
   [area release];

   [self _trackingAreasChanged];

   return (NSToolTipTag)(intptr_t)area;
}

-(void)removeToolTip:(NSToolTipTag)tag {
   [self removeTrackingArea:(NSTrackingArea *)(intptr_t)tag];
}

-(void)removeAllToolTips {
   NSInteger count=[_trackingAreas count];

   while(--count>=0){
    if([[_trackingAreas objectAtIndex:count] _isToolTip]==YES)
     [_trackingAreas removeObjectAtIndex:count];
   }

   [self _trackingAreasChanged];
}

-(void)addCursorRect:(NSRect)rect cursor:(NSCursor *)cursor {
   NSCursorRect *cursorRect=[[NSCursorRect alloc] initWithCursor:cursor];
   NSTrackingArea *area=nil;

   area=[[NSTrackingArea alloc] _initWithRect:rect options:NSTrackingCursorUpdate|NSTrackingActiveInKeyWindow owner:cursorRect userData:cursorRect retainUserData:YES isToolTip:NO isLegacy:YES];
   [_trackingAreas addObject:area];
   [area release];
   [cursorRect release];

   [self _trackingAreasChanged];
}

-(void)removeCursorRect:(NSRect)rect cursor:(NSCursor *)cursor {
   NSInteger count=[_trackingAreas count];

   while(--count>=0){
    NSTrackingArea *area=[_trackingAreas objectAtIndex:count];
    NSObject *candidate=[area owner];

    if([area _isLegacy]==YES &&
       [candidate isKindOfClass:[NSCursorRect class]]==YES &&
       [(NSCursorRect *)candidate cursor]==cursor){
     [_trackingAreas removeObjectAtIndex:count];
     break;
    }
   }

   [self _trackingAreasChanged];
}

-(void)discardCursorRects {
   NSInteger count=[_trackingAreas count];

   while(--count>=0){
    NSTrackingArea *area=[_trackingAreas objectAtIndex:count];

    if([area _isLegacy]==YES && ([area options]&NSTrackingCursorUpdate)){
     [_trackingAreas removeObjectAtIndex:count];
    }
   }

   [[self subviews] makeObjectsPerformSelector:_cmd];

   [self _trackingAreasChanged];
}

-(void)resetCursorRects {
   // do nothing
}

-(NSCursor *)_edenCursorForWindowPoint:(NSPoint)windowPoint {
   if (_isHidden)
      return nil;

   NSPoint local = [self convertPoint:windowPoint fromView:nil];
   if (!NSMouseInRect(local, [self bounds], [self isFlipped]))
      return nil;

   if ([self methodForSelector:@selector(resetCursorRects)] !=
       [NSView instanceMethodForSelector:@selector(resetCursorRects)]) {
      NSInteger idx = (NSInteger)[_trackingAreas count];
      while (--idx >= 0) {
         NSTrackingArea *area = [_trackingAreas objectAtIndex:(NSUInteger)idx];
         if ([area _isLegacy] && ([area options] & NSTrackingCursorUpdate)) {
            [_trackingAreas removeObjectAtIndex:(NSUInteger)idx];
         }
      }
      [self resetCursorRects];
   }

   NSInteger count = (NSInteger)[_trackingAreas count];
   while (--count >= 0) {
      NSTrackingArea *area = [_trackingAreas objectAtIndex:(NSUInteger)count];
      if (!([area options] & NSTrackingCursorUpdate))
         continue;
      if (!NSMouseInRect(local, [area rect], [self isFlipped]))
         continue;
      id owner = [area owner];
      if ([owner isKindOfClass:[NSCursorRect class]]) {
         return [(NSCursorRect *)owner cursor];
      }
   }
   return nil;
}

-(void)_collectTrackingAreasForWindowInto:(NSMutableArray *)collector {
   if(_isHidden==NO){
    NSUInteger  i,count;

    if(!_validTrackingAreas){
     /* We don't clear the tracking areas, they are managed by the view with add/remove
      */
     [self updateTrackingAreas];
     _validTrackingAreas=YES;
    }

    count=[_trackingAreas count];
    for(i=0;i<count;i++){
     NSTrackingArea *area=[_trackingAreas objectAtIndex:i];
     NSRect          rectOfInterest;

     rectOfInterest=NSIntersectionRect([area rect], [self bounds]);

     if(rectOfInterest.size.width>0. && rectOfInterest.size.height>0.){
      [area _setView:self];

      [area _setRectInWindow:[self convertRect:rectOfInterest toView:nil]];

      [collector addObject:[_trackingAreas objectAtIndex:i]];
     }
    }

    NSArray *subviews=[self subviews];
    // Collect subviews' areas _after_ collecting our own.
    count=[subviews count];
    for(i=0;i<count;i++)
     [(NSView *)[subviews objectAtIndex:i] _collectTrackingAreasForWindowInto:collector];
   }
}

-(NSArray *)trackingAreas {
   return _trackingAreas;
}

-(void)_trackingAreasChanged {
   [[self window] _invalidateTrackingAreas];
}

-(void)addTrackingArea:(NSTrackingArea *)trackingArea {
   [_trackingAreas addObject:trackingArea];
   [self _trackingAreasChanged];
}

-(void)removeTrackingArea:(NSTrackingArea *)trackingArea {
   [_trackingAreas removeObjectIdenticalTo:trackingArea];
   [self _trackingAreasChanged];
}

-(void)updateTrackingAreas {
   [self _trackingAreasChanged];
}

-(NSTrackingRectTag)addTrackingRect:(NSRect)rect owner:owner userData:(void *)userData assumeInside:(BOOL)assumeInside {
   NSTrackingAreaOptions options=NSTrackingMouseEnteredAndExited|NSTrackingActiveAlways;
   NSTrackingArea *area=nil;

   if(assumeInside==YES)
    options|=NSTrackingAssumeInside;

   area=[[NSTrackingArea alloc] _initWithRect:rect options:options owner:owner userData:NULL retainUserData:NO isToolTip:NO isLegacy:NO];
   [_trackingAreas addObject:area];
   [area release];

   [self _trackingAreasChanged];

   return (NSTrackingRectTag)(intptr_t)area;
}

-(void)removeTrackingRect:(NSTrackingRectTag)tag {
   [self removeTrackingArea:(NSTrackingArea *)(intptr_t)tag];
}

static const char kNSViewInputContextKey = 0;

-(NSTextInputContext *)inputContext {
   Protocol *proto = @protocol(NSTextInputClient);
   if (proto == NULL || ![self conformsToProtocol:proto])
      return nil;

   id ctx = objc_getAssociatedObject(self, &kNSViewInputContextKey);
   if (ctx != nil)
      return (NSTextInputContext *)ctx;

   Class cls = NSClassFromString(@"NSTextInputContext");
   ctx = [[(id)[cls alloc] performSelector:@selector(initWithClient:) withObject:self] autorelease];
   if (ctx != nil) {
      objc_setAssociatedObject(self, &kNSViewInputContextKey, ctx, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   return (NSTextInputContext *)ctx;
}

-(void)registerForDraggedTypes:(NSArray *)types {
   types=[types copy];
   [_draggedTypes release];
   _draggedTypes=types;
}

-(void)unregisterDraggedTypes {
   [_draggedTypes release];
   _draggedTypes=nil;
}

-(NSArray *)registeredDraggedTypes {
   return _draggedTypes;
}

-(void)_deepResignFirstResponder {
   if([_window firstResponder]==self)
    [_window makeFirstResponder:nil];

   [[self subviews] makeObjectsPerformSelector:_cmd];
}

-(void)removeFromSuperview {
   [_superview setNeedsDisplayInRect:[self frame]];
   [self removeFromSuperviewWithoutNeedingDisplay];
}

-(void)_removeViewWithoutDisplay:(NSView *)view  {
   [_subviews removeObjectIdenticalTo:view];
}

-(void)removeFromSuperviewWithoutNeedingDisplay {
   NSView *removeFrom=_superview;
   NSWindow *window=[self window];

   [self _deepResignFirstResponder];
   [self _edenRemoveConstraintsReferencingSubtreeFromAncestors:removeFrom];
   [self _setSuperview:nil];
   [self _setWindow:nil];

   [removeFrom _removeViewWithoutDisplay:self];
   [window _invalidateTrackingAreas];
}

-(void)viewWillMoveToSuperview:(NSView *)view {
   // Intentionally empty.
}

-(void)viewDidMoveToSuperview {
   // Intentionally empty.
}

-(void)viewWillMoveToWindow:(NSWindow *)window {
   // Intentionally empty.
}

-(void)viewDidMoveToWindow {
   // Default implementation does nothing
}

-(BOOL)shouldDelayWindowOrderingForEvent:(NSEvent *)event {
   // MACOS-NOOP: macOS default NSView returns NO.
   (void)event;
   return NO;
}

-(void)resizeSubviewsWithOldSize:(NSSize)oldSize {
   int i,count=[_subviews count];

   for(i=0;i<count;i++)
    [[_subviews objectAtIndex:i] resizeWithOldSuperviewSize:oldSize];
}

-(void)resizeWithOldSuperviewSize:(NSSize)oldSize {
   NSRect superFrame=[_superview frame];
   NSRect frame=[self frame];
   BOOL   originChanged=NO,sizeChanged=NO;

   if(_autoresizingMask&NSViewMinXMargin){
    if(_autoresizingMask&NSViewWidthSizable){
     if(_autoresizingMask&NSViewMaxXMargin){
      frame.origin.x+=((superFrame.size.width-oldSize.width)/3);
      frame.size.width+=((superFrame.size.width-oldSize.width)/3);
     }
     else {
      frame.origin.x+=((superFrame.size.width-oldSize.width)/2);
      frame.size.width+=((superFrame.size.width-oldSize.width)/2);
     }
     originChanged=YES;
     sizeChanged=YES;
    }
    else if(_autoresizingMask&NSViewMaxXMargin){
     frame.origin.x+=((superFrame.size.width-oldSize.width)/2);
     originChanged=YES;
    }
    else{
     frame.origin.x+=superFrame.size.width-oldSize.width;
     originChanged=YES;
    }
   }
   else if(_autoresizingMask&NSViewWidthSizable){
    if(_autoresizingMask&NSViewMaxXMargin)
     frame.size.width+=((superFrame.size.width-oldSize.width)/2);
    else
     frame.size.width+=superFrame.size.width-oldSize.width;
    sizeChanged=YES;
   }
   else if(_autoresizingMask&NSViewMaxXMargin){
    // don't move or resize
   }


   if(_autoresizingMask& NSViewMinYMargin){
    if(_autoresizingMask& NSViewHeightSizable){
     if(_autoresizingMask& NSViewMaxYMargin){
      frame.origin.y+=((superFrame.size.height-oldSize.height)/3);
      frame.size.height+=((superFrame.size.height-oldSize.height)/3);
     }
     else {
      frame.origin.y+=((superFrame.size.height-oldSize.height)/2);
      frame.size.height+=((superFrame.size.height-oldSize.height)/2);
     }
     originChanged=YES;
     sizeChanged=YES;
    }
    else if(_autoresizingMask& NSViewMaxYMargin){
     frame.origin.y+=((superFrame.size.height-oldSize.height)/2);
     originChanged=YES;
    }
    else {
     frame.origin.y+=superFrame.size.height-oldSize.height;
     originChanged=YES;
    }
   }
   else if(_autoresizingMask&NSViewHeightSizable){
    if(_autoresizingMask& NSViewMaxYMargin)
     frame.size.height+=((superFrame.size.height-oldSize.height)/2);
    else
     frame.size.height+=superFrame.size.height-oldSize.height;
    sizeChanged=YES;
   }

   if(originChanged || sizeChanged)
    [self setFrame:frame];
}

-(BOOL)inLiveResize {
   return _inLiveResize;
}

-(BOOL)preservesContentDuringLiveResize {
   return [objc_getAssociatedObject(self,&kNSViewPreservesContentKey) boolValue];
}

-(NSRect)rectPreservedDuringLiveResize {
   if([self preservesContentDuringLiveResize])
    return [self visibleRect];
   return NSZeroRect;
}

-(void)viewWillStartLiveResize {
    _inLiveResize=YES;
   [_subviews makeObjectsPerformSelector:_cmd];
}

-(void)viewDidEndLiveResize {
   _inLiveResize=NO;
   [_subviews makeObjectsPerformSelector:_cmd];
}

-(BOOL)enterFullScreenMode:(NSScreen *)screen withOptions:(NSDictionary *)options {
   (void)options;
   if(_window==nil)
    return NO;
   if([objc_getAssociatedObject(self,&kNSViewFullScreenKey) boolValue])
    return YES;
   [[NSNotificationCenter defaultCenter] postNotificationName:NSWindowWillEnterFullScreenNotification object:_window];
   objc_setAssociatedObject(self,&kNSViewFullScreenKey,[NSNumber numberWithBool:YES],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   objc_setAssociatedObject(self,&kNSViewFullScreenSavedStyleKey,[NSNumber numberWithUnsignedInteger:[_window styleMask]],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   objc_setAssociatedObject(self,&kNSViewFullScreenSavedFrameKey,[NSValue valueWithRect:[_window frame]],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   if(screen==nil)
    screen=[_window screen];
   [_window setStyleMask:([_window styleMask]|NSWindowStyleMaskFullScreen)];
   if(screen!=nil)
    [_window setFrame:[screen frame] display:YES];
   [[NSNotificationCenter defaultCenter] postNotificationName:NSWindowDidEnterFullScreenNotification object:_window];
   return YES;
}

-(BOOL)isInFullScreenMode {
// dont issue warning
   // Fixed isInFullScreenMode to read the stored full screen flag because the view tracks that state when entering and exiting full screen.
   return [objc_getAssociatedObject(self,&kNSViewFullScreenKey) boolValue];
}

-(void)exitFullScreenModeWithOptions:(NSDictionary *)options {
   (void)options;
   if(![objc_getAssociatedObject(self,&kNSViewFullScreenKey) boolValue])
    return;
   [[NSNotificationCenter defaultCenter] postNotificationName:NSWindowWillExitFullScreenNotification object:_window];
   objc_setAssociatedObject(self,&kNSViewFullScreenKey,[NSNumber numberWithBool:NO],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   NSNumber *style=objc_getAssociatedObject(self,&kNSViewFullScreenSavedStyleKey);
   NSValue *frame=objc_getAssociatedObject(self,&kNSViewFullScreenSavedFrameKey);
   if(style!=nil)
    [_window setStyleMask:[style unsignedIntegerValue]];
   if(frame!=nil)
    [_window setFrame:[frame rectValue] display:YES];
   objc_setAssociatedObject(self,&kNSViewFullScreenSavedStyleKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   objc_setAssociatedObject(self,&kNSViewFullScreenSavedFrameKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   [[NSNotificationCenter defaultCenter] postNotificationName:NSWindowDidExitFullScreenNotification object:_window];
}

-(NSClipView *)_enclosingClipView {
   id result=[self superview];

   for(;result!=nil;result=[result superview])
    if([result isKindOfClass:[NSClipView class]])
     return result;

   return nil;
}

-(void)scrollPoint:(NSPoint)point {
   NSClipView *clipView=[self _enclosingClipView];

   if(clipView!=nil){
    NSPoint origin=[self convertPoint:point toView:clipView];

    [clipView scrollToPoint:origin];
   }
}

-(BOOL)scrollRectToVisible:(NSRect)rect {
    NSClipView *clipView = [self _enclosingClipView];
    NSView *documentView = [clipView documentView];
    // Current the document view visible rect in document view space
    NSRect vRect = [clipView documentVisibleRect];
    // Convert what we want in the document view space
    rect = [documentView convertRect:rect fromView:self];

    // Do the minimal amount of scrolling to show the rect

    // Missing amount on the four directions
    float missingLeft = NSMinX(vRect) - NSMinX(rect);
    float missingRight = NSMaxX(rect) - NSMaxX(vRect);

    float missingTop = NSMinY(vRect) - NSMinY(rect);
    float missingBottom = NSMaxY(rect) - NSMaxY(vRect);

    float dx = 0.;
    float dy = 0.;

    if (missingLeft * missingRight < 0) {
        // We need to scroll in one direction - no need to scroll if we're missing bits both ways or
        // if everything is visible

        // Let's do the minimal amount of scrolling
        if (fabs(missingLeft) < fabs(missingRight)) {
            dx = -missingLeft;
        } else {
            dx = missingRight;
        }
    }

    if (missingTop * missingBottom < 0) {
        // We need to scroll in one direction - no need to scroll if we're missing bits both ways or
        // if everything is visible

        // Let's do the minimal amount of scrolling
        if (fabs(missingTop) < fabs(missingBottom)) {
            dy = -missingTop;
        } else {
            dy = missingBottom;
        }
    }
    if (dx != 0 || dy != 0) {
        NSPoint pt = vRect.origin;
        pt.x += dx;
        pt.y += dy;
        pt = [documentView convertPoint:pt toView:clipView];
        [clipView scrollToPoint:pt];
        return YES;
    }
    return NO;
}

-(void)scrollClipView:(NSClipView *)clipView toPoint:(NSPoint)newOrigin {
   [clipView setBoundsOrigin:newOrigin];
}

-(BOOL)mouse:(NSPoint)point inRect:(NSRect)rect {
   return NSMouseInRect(point, rect, [self isFlipped]);
}

-(void)reflectScrolledClipView:(NSClipView *)view {
   (void)view;
   [self setNeedsDisplayInRect:[self visibleRect]];
}

-(void)allocateGState {
   // unimplemented
}

-(void)releaseGState {
   // unimplemented
}

-(void)setUpGState {
   // do nothing
}

-(void)renewGState {
   // do nothing
}

-(BOOL)wantsLayer {
   return _wantsLayer;
}

-(BOOL)wantsUpdateLayer {
   return [self methodForSelector:@selector(drawRect:)] ==
          [NSView instanceMethodForSelector:@selector(drawRect:)];
}

-(void)updateLayer {
   // Subclasses override to update backing layer properties instead of drawRect:.
}

static const char kNSViewClipsToBoundsKey = 0;

-(BOOL)clipsToBounds {
   NSNumber *val=objc_getAssociatedObject(self,&kNSViewClipsToBoundsKey);
   return val ? [val boolValue] : YES;
}

-(void)setClipsToBounds:(BOOL)flag {
   flag=flag?YES:NO;
   BOOL prev=[self clipsToBounds];
   objc_setAssociatedObject(self,&kNSViewClipsToBoundsKey,[NSNumber numberWithBool:flag],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   if(_layer!=nil && [_layer respondsToSelector:@selector(setMasksToBounds:)])
    [_layer setMasksToBounds:flag];
   if(prev!=flag)
    [self setNeedsDisplay:YES];
}

-(CALayer *)layer {
   return _layer;
}

-(CALayer *)makeBackingLayer {
   return [NSViewBackingLayer layer];
}

-(void)_removeLayerFromSuperlayer {
   NSViewDetachLayerHost(self,_layer);
   [_layer removeFromSuperlayer];
   [_layerContext invalidate];
   [_layerContext release];
   _layerContext=nil;
}

-(void)_createLayerContextIfNeeded {
   /* Layer trees composite directly into the window CGContext and commit
    * via CATransaction/CARenderServer without requiring a legacy CGL context. */
}

-(void)_addLayerToSuperlayer {
   NSViewAttachLayerHost(self,_layer);
   [[_superview layer] addSublayer:_layer];
   edenSyncLayerGeometryFlipped(self,_layer);
   [self _createLayerContextIfNeeded];
}

/*
  When turning off layering, we only turn off layers below us which did not want a layer
  Layers which did want a layer are not touched, nor are their children.
 */
-(void)_removeLayerBackedViewsFromTree {
   if(_wantsLayer)
    [self _createLayerContextIfNeeded];
   else {
    [self _removeLayerFromSuperlayer];

// A backing layer is removed regardless of whether it was set implicitly or explicitly
    if([_layer isKindOfClass:[NSViewBackingLayer class]]){
     [_layer release];
     _layer=nil;
    }

    [_subviews makeObjectsPerformSelector:_cmd];
   }
}

-(void)_createLayersInTreeIfNeeded {
   if(!NSViewLayersEnabled)
    return;

   if(_layer==nil){
    _layer=[[self makeBackingLayer] retain];
    if([_layer respondsToSelector:@selector(setMasksToBounds:)])
     [_layer setMasksToBounds:[self clipsToBounds]];
    edenSyncLayerGeometryFlipped(self,_layer);
    configureLayerGeometry(self);
   }

   [self _addLayerToSuperlayer];

   [_subviews makeObjectsPerformSelector:_cmd];
}

-(void)setWantsLayer:(BOOL)value {
   if(!value){
    if(_wantsLayer){
     _wantsLayer=NO;
     [self _removeLayerBackedViewsFromTree];
    }
   }
   else {
    if(!_wantsLayer){
     _wantsLayer=YES;
     [self _createLayersInTreeIfNeeded];
     edenSyncLayerGeometryFlipped(self,_layer);
    }
   }
}

-(void)setLayer:(CALayer *)value {
   if(!NSViewLayersEnabled)
    return;

   if(value!=_layer){
    [_subviews makeObjectsPerformSelector:@selector(_removeLayerFromSuperlayer)];

    value=[value retain];
    edenSyncLayerGeometryFlipped(self,value);

    if(_layer==nil){
     if(value!=nil){
      _layer=value;
      [self _addLayerToSuperlayer];
     }
    }
    else if(value==nil){
     [self _removeLayerFromSuperlayer];
     [_layer release];
     _layer=nil;
    }
    else {
     NSViewDetachLayerHost(self,_layer);
     [[_superview layer] replaceSublayer:_layer with:value];
     [_layer release];
      _layer=value;
     NSViewAttachLayerHost(self,_layer);
    }

    [_subviews makeObjectsPerformSelector:@selector(_addLayerToSuperlayer)];
   }
}

-(NSViewLayerContentsPlacement)layerContentsPlacement {
   return _layerContentsPlacement;
}

-(void)setLayerContentsPlacement:(NSViewLayerContentsPlacement)value {
   _layerContentsPlacement=value;
}

-(NSViewLayerContentsRedrawPolicy)layerContentsRedrawPolicy {
   return _layerContentsRedrawPolicy;
}

-(void)setLayerContentsRedrawPolicy:(NSViewLayerContentsRedrawPolicy)value {
   _layerContentsRedrawPolicy=value;
}


-(NSArray *)backgroundFilters {
   return objc_getAssociatedObject(self,&kNSViewBackgroundFiltersKey);
}

-(void)setBackgroundFilters:(NSArray *)filters {
   NSArray *copied=[filters copy];
   objc_setAssociatedObject(self,&kNSViewBackgroundFiltersKey,copied,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   [copied release];
   [self setNeedsDisplay:YES];
}

-(NSArray *)contentFilters {
   return _contentFilters;
}

-(void)setContentFilters:(NSArray *)filters {
   filters=[filters copy];
   [_contentFilters release];
   _contentFilters=filters;
}

-(CIFilter *)compositingFilter {
   return _compositingFilter;
}

-(void)setCompositingFilter:(CIFilter *)filter {
   filter=[filter copy];
   [_compositingFilter release];
   _compositingFilter=filter;
}

-(NSShadow *)shadow {
   return _shadow;
}

-(void)setShadow:(NSShadow *)shadow {
   shadow=[shadow copy];
   [_shadow release];
   _shadow=shadow;
}

-(BOOL)needsDisplay {
   return _needsDisplay;
}

-(BOOL)_needsFullDisplay {
   return _needsDisplay && _invalidRectCount == 0;
}

/*
   If _needsDisplay is YES and there are no _invalidRects, invalid rect is bounds
   If _needsDisplay is YES and there are _invalidRects, invalid rect is union
   You can't just keep a running invalid rect because setting YES then changing the
   bounds should redraw the new bounds, but changing the bounds should not alter the
   invalidated rects.
 */

 static NSRect unionOfInvalidRects(NSView *self){
   NSRect result;

   if(self->_invalidRectCount==0)
    result=[self visibleRect];
   else {
    int i;

    result=self->_invalidRects[0];

    for(i=1;i<(int)self->_invalidRectCount;i++)
     result=NSUnionRect(result,self->_invalidRects[i]);
   }

   return result;
}

static void removeRectFromInvalidInVisibleRect(NSView *self,NSRect rect,NSRect visibleRect) {
   int count=self->_invalidRectCount;

   while(--count>=0){
    self->_invalidRects[count]=NSIntersectionRect(self->_invalidRects[count],visibleRect);

    if(NSContainsRect(rect,self->_invalidRects[count])){
     int i;

     self->_invalidRectCount--;
     for(i=count;i<(int)self->_invalidRectCount;i++)
      self->_invalidRects[i]=self->_invalidRects[i+1];
    }
   }
    if(self->_invalidRectCount==0){
        if(self->_invalidRects!=NULL) {
            NSZoneFree(NULL,self->_invalidRects);
            self->_invalidRects=NULL;
            // We killed the last invalidRect - we're clean now
            self->_needsDisplay=NO;
        } else if (NSContainsRect(rect, visibleRect)) {
            // We had no invalidRect, which means the full visibleRect was dirty
            // We're now clean
            self->_needsDisplay=NO;
        }
    }
}

static void clearRectsBeingRedrawn(NSView *self){
    if (self->_rectsBeingRedrawn) {
        NSZoneFree(NULL, self->_rectsBeingRedrawn);
        self->_rectsBeingRedrawn = NULL;
        self->_rectsBeingRedrawnCount = 0;
    }
}

static void clearInvalidRects(NSView *self){
   if(self->_invalidRects!=NULL)
    NSZoneFree(NULL,self->_invalidRects);
   self->_invalidRects=NULL;
   self->_invalidRectCount=0;
    clearRectsBeingRedrawn(self);

}

static void clearNeedsDisplay(NSView *self){
    if ([NSGraphicsContext inQuartzDebugMode]) {
        return;
    }
   clearInvalidRects(self);
   self->_needsDisplay=NO;
}

-(void)setNeedsDisplay:(BOOL)flag {
   _needsDisplay=flag;

// We removed them for YES to indicate entire view, and NO for obvious reasons
   clearInvalidRects(self);

   if(_needsDisplay)
    [[self window] setViewsNeedDisplay:YES];
}

-(void)setNeedsDisplayInRect:(NSRect)rect {
// We only add rects if its not the entire view
   if(!_needsDisplay || _invalidRects!=NULL){
       NSRect visibleRect = [self visibleRect];
       rect = NSIntersectionRect(visibleRect, rect);
       if (NSContainsRect(rect, visibleRect)) {
           clearInvalidRects(self); // Everything is dirty
       } else {
           // All of our clipping done by the context is rounded - so we need to do the same
           // here else we might get some artifact on clipping borders
           rect = [self convertRect:rect toView:nil];
           rect = NSIntegralRect(rect);
           rect = [self convertRect:rect fromView:nil];
           _invalidRectCount++;
           _invalidRects=NSZoneRealloc(NULL,_invalidRects,sizeof(NSRect)*_invalidRectCount);
           _invalidRects[_invalidRectCount-1]=rect;
       }
       clearRectsBeingRedrawn(self);

       // An opaque layer-backed view has its own pixels and needs no ancestor
       // redraw.  See-through views must invalidate what is behind them within
       // the changed area so their translucent pixels are not painted twice.
       NSView *opaqueAncestor = [self opaqueAncestor];
       if (opaqueAncestor == nil)
            opaqueAncestor = [[self window] _backgroundView];
       if (opaqueAncestor != nil && opaqueAncestor != self) {
            NSRect dirtyRect = [self convertRect:rect toView:opaqueAncestor];
            [opaqueAncestor setNeedsDisplayInRect:dirtyRect];
       }
   }

   _needsDisplay=YES;
   [[self window] setViewsNeedDisplay:YES];
}

-(void)setKeyboardFocusRingNeedsDisplayInRect:(NSRect)rect {
   [self setNeedsDisplayInRect:rect];
}

-(void)translateRectsNeedingDisplayInRect:(NSRect)rect by:(NSSize)delta {
   NSRect moved=NSOffsetRect(rect,delta.width,delta.height);
   [self setNeedsDisplayInRect:NSUnionRect(rect,moved)];
}

-(BOOL)canDraw {
   return _window!=nil && ![self isHiddenOrHasHiddenAncestor];
}

-(BOOL)canDrawConcurrently {
   return [objc_getAssociatedObject(self,&kNSViewCanDrawConcurrentlyKey) boolValue];
}

-(void)viewWillDraw {
    [_subviews makeObjectsPerformSelector:_cmd];
}

-(void)setCanDrawConcurrently:(BOOL)canDraw {
   objc_setAssociatedObject(self,&kNSViewCanDrawConcurrentlyKey,[NSNumber numberWithBool:canDraw],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

static NSGraphicsContext *graphicsContextForView(NSView *view){
   return [[view window] graphicsContext];
}

-(CGFloat)_backingScaleFactor {
    CGFloat scale = (_window != nil) ? [_window backingScaleFactor] : 1.0;
    return (scale >= 1.0) ? scale : 1.0;
}

-(NSRect)convertRectToBacking:(NSRect)rect {
    CGFloat s = [self _backingScaleFactor];
    return NSMakeRect(rect.origin.x * s, rect.origin.y * s,
                      rect.size.width * s, rect.size.height * s);
}

-(NSRect)convertRectFromBacking:(NSRect)rect {
    CGFloat s = [self _backingScaleFactor];
    return NSMakeRect(rect.origin.x / s, rect.origin.y / s,
                      rect.size.width / s, rect.size.height / s);
}

-(NSSize)convertSizeToBacking:(NSSize)size {
    CGFloat s = [self _backingScaleFactor];
    return NSMakeSize(size.width * s, size.height * s);
}

-(NSSize)convertSizeFromBacking:(NSSize)size {
    CGFloat s = [self _backingScaleFactor];
    return NSMakeSize(size.width / s, size.height / s);
}

-(NSPoint)convertPointToBacking:(NSPoint)point {
    CGFloat s = [self _backingScaleFactor];
    return NSMakePoint(point.x * s, point.y * s);
}

static CGFloat _edenAlignAxisValue(CGFloat v, BOOL inward, BOOL outward, BOOL nearest, BOOL inwardIsPlusInf) {
    const double eps = 1e-9;
    if (nearest)
        return (CGFloat)floor((double)v + 0.5);
    if (inward)
        return inwardIsPlusInf ? (CGFloat)ceil((double)v - eps) : (CGFloat)floor((double)v + eps);
    if (outward)
        return inwardIsPlusInf ? (CGFloat)floor((double)v + eps) : (CGFloat)ceil((double)v - eps);
    return v;
}

static void _edenAlignAxis(CGFloat minV, CGFloat sizeV,
                           BOOL minIn, BOOL minOut, BOOL minNear,
                           BOOL maxIn, BOOL maxOut, BOOL maxNear,
                           BOOL szIn, BOOL szOut, BOOL szNear,
                           const char *axisDesc,
                           CGFloat *outMin, CGFloat *outSize) {
    BOOL hasMin = minIn || minOut || minNear;
    BOOL hasMax = maxIn || maxOut || maxNear;
    BOOL hasSz = szIn || szOut || szNear;
    int count = (hasMin ? 1 : 0) + (hasMax ? 1 : 0) + (hasSz ? 1 : 0);
    if (count != 2) {
        [NSException raise:NSInvalidArgumentException
                    format:@"The options parameter is invalid. There should be specifiers for exactly two out of %s.",
                           axisDesc];
    }
    CGFloat maxV = minV + sizeV;
    if (hasMin && hasMax) {
        CGFloat aMin = _edenAlignAxisValue(minV, minIn, minOut, minNear, YES);
        CGFloat aMax = _edenAlignAxisValue(maxV, maxIn, maxOut, maxNear, NO);
        *outMin = aMin;
        *outSize = (aMax > aMin) ? (aMax - aMin) : 0.0;
    } else if (hasMin && hasSz) {
        CGFloat aMin = _edenAlignAxisValue(minV, minIn, minOut, minNear, YES);
        CGFloat aSz = _edenAlignAxisValue(sizeV, szIn, szOut, szNear, NO);
        if (aSz < 0.0)
            aSz = 0.0;
        *outMin = aMin;
        *outSize = aSz;
    } else {
        CGFloat aMax = _edenAlignAxisValue(maxV, maxIn, maxOut, maxNear, NO);
        CGFloat aSz = _edenAlignAxisValue(sizeV, szIn, szOut, szNear, NO);
        if (aSz < 0.0)
            aSz = 0.0;
        *outMin = aMax - aSz;
        *outSize = aSz;
    }
}

NSRect _appkit_align_rect_with_options(NSRect rect, NSAlignmentOptions options);
NSRect _appkit_align_rect_with_options(NSRect rect, NSAlignmentOptions options) {
    CGFloat x = 0.0, w = 0.0, y = 0.0, h = 0.0;
    _edenAlignAxis(rect.origin.x, rect.size.width,
                   (options & NSAlignMinXInward) != 0,
                   (options & NSAlignMinXOutward) != 0,
                   (options & NSAlignMinXNearest) != 0,
                   (options & NSAlignMaxXInward) != 0,
                   (options & NSAlignMaxXOutward) != 0,
                   (options & NSAlignMaxXNearest) != 0,
                   (options & NSAlignWidthInward) != 0,
                   (options & NSAlignWidthOutward) != 0,
                   (options & NSAlignWidthNearest) != 0,
                   "{minX, maxX, width}",
                   &x, &w);
    _edenAlignAxis(rect.origin.y, rect.size.height,
                   (options & NSAlignMinYInward) != 0,
                   (options & NSAlignMinYOutward) != 0,
                   (options & NSAlignMinYNearest) != 0,
                   (options & NSAlignMaxYInward) != 0,
                   (options & NSAlignMaxYOutward) != 0,
                   (options & NSAlignMaxYNearest) != 0,
                   (options & NSAlignHeightInward) != 0,
                   (options & NSAlignHeightOutward) != 0,
                   (options & NSAlignHeightNearest) != 0,
                   "{minY, maxY, height}",
                   &y, &h);
    return NSMakeRect(x, y, w, h);
}

-(NSRect)backingAlignedRect:(NSRect)rect options:(NSAlignmentOptions)options {
    NSRect backing = [self convertRectToBacking:rect];
    NSRect aligned = _appkit_align_rect_with_options(backing, options);
    return [self convertRectFromBacking:aligned];
}

-(NSPoint)convertPointFromBacking:(NSPoint)point {
    CGFloat s = [self _backingScaleFactor];
    return NSMakePoint(point.x / s, point.y / s);
}

-(void)_lockFocusInContext:(NSGraphicsContext *)context {
    CGContextRef graphicsPort=[context graphicsPort];

    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:context];

    [[context focusStack] addObject:self];

    CGContextSaveGState(graphicsPort);
    CGContextResetClip(graphicsPort);
    CGAffineTransform ctm = [self transformToWindow];
    CGFloat scale = [self _backingScaleFactor];
    if (scale != 1.0) {
        ctm = CGAffineTransformConcat(ctm, CGAffineTransformMakeScale(scale, scale));
    }
    CGContextSetCTM(graphicsPort, ctm);
    CGContextClipToRect(graphicsPort,[self visibleRect]);

    [self setUpGState];
}

-(void)lockFocus {
   [self _lockFocusInContext:graphicsContextForView(self)];
}

-(BOOL)lockFocusIfCanDraw {
   if([self canDraw]){
    [self lockFocus];
    return YES;
   }
   return NO;
}

-(BOOL)lockFocusIfCanDrawInContext:(NSGraphicsContext *)context {
   if(context!=nil){
    [self _lockFocusInContext:context];
    return YES;
   }
   return NO;
}


-(void)_unlockFocusWithDrawnRect:(NSRect)drawnRect {
   NSGraphicsContext *graphicsContext=[NSGraphicsContext currentContext];
   CGContextRef       context=[graphicsContext graphicsPort];
   NSWindow          *win=[self window];
   BOOL               isWindowBacking=(win!=nil && graphicsContext!=nil &&
                                       context!=NULL && [win _isBackingCGContext:context]);

   CGContextRestoreGState(context);

   [[graphicsContext focusStack] removeLastObject];
   [NSGraphicsContext restoreGraphicsState];

   if (isWindowBacking && !NSIsEmptyRect(drawnRect)) {
       [win _edenNoteRedrawFromView:self rect:drawnRect];
   }
}

-(void)unlockFocus {
   [self _unlockFocusWithDrawnRect:[self visibleRect]];
}

-(BOOL)needsToDrawRect:(NSRect)rect {
    BOOL needsToDrawRect = NO;

    if (NSIntersectsRect(rect, _visibleRect)) {
        const NSRect *rects;
        NSUInteger count;
        [self getRectsBeingDrawn:&rects count:&count];
        if (count) {
            for(int i=0; i<(int)count && needsToDrawRect == NO;i++) {
                needsToDrawRect = NSIntersectsRect(rect, rects[i]);
            }
        }
    }
    return needsToDrawRect;
}

-(void)getRectsBeingDrawn:(const NSRect **)rects count:(NSInteger *)count {
    // This method returns all the rects being drawn concerning the view
    // That's all of the dirty rects from the view, but also all the ones
    // from the superview that might have caused the redraw.
    // Since invalidating a rect also invalidates the first opaque superview,
    // only the opaque views need to be checked
    *rects = _rectsBeingRedrawn;
    *count = _rectsBeingRedrawnCount;

    if  (_rectsBeingRedrawn == NULL) {
        NSView *opaqueAncestor = [self opaqueAncestor];
        if (opaqueAncestor != nil && opaqueAncestor != self) {
            // Ask our opaque ancestor what to draw
            const NSRect *ancestorRects = NULL;
            NSInteger ancestorCount = 0;
            [opaqueAncestor getRectsBeingDrawn:&ancestorRects count:&ancestorCount];
            if (ancestorCount > 0 && ancestorRects != NULL) {
                _rectsBeingRedrawnCount = ancestorCount;
                _rectsBeingRedrawn = NSZoneCalloc(NULL, _rectsBeingRedrawnCount, sizeof(NSRect));
                int rectsCount = 0;
                for (int i = 0; i < (int)_rectsBeingRedrawnCount; ++i) {
                    NSRect r = [opaqueAncestor convertRect:ancestorRects[i] toView:self];
                    // No need for the rects that are outside of the visibleRect
                    if (NSIntersectsRect(r, _visibleRect)) {
                        _rectsBeingRedrawn[rectsCount++] = r;
                    }
                }
                _rectsBeingRedrawnCount = rectsCount;
                *rects = _rectsBeingRedrawn;
                *count = rectsCount;
            }
        } else if (opaqueAncestor == self) {
            // We're opaque - concatenate our invalid rect with the one from the previous opaque view
            NSView *view = [self superview];
            if (view) {
                NSView *parentOpaque = [view opaqueAncestor];
                const NSRect *ancestorRects = NULL;
                NSInteger ancestorRectsCount = 0;
                if (parentOpaque != nil) {
                    [parentOpaque getRectsBeingDrawn:&ancestorRects count:&ancestorRectsCount];
                }
                if ((ancestorRectsCount > 0 && ancestorRects != NULL) || _invalidRectCount > 0) {
                    _rectsBeingRedrawn = NSZoneCalloc(NULL, _invalidRectCount + ancestorRectsCount, sizeof(NSRect));
                    int rectsCount = 0;
                    if (parentOpaque != nil && ancestorRects != NULL) {
                        for (int i = 0; i < ancestorRectsCount; ++i) {
                            NSRect r = [parentOpaque convertRect:ancestorRects[i] toView:self];
                            // No need for the rects that are outside of the visibleRect
                            if (NSIntersectsRect(r, _visibleRect)) {
                                _rectsBeingRedrawn[rectsCount++] = r;
                            }
                        }
                    }
                    for (int i = 0; i < (int)_invalidRectCount; ++i) {
                        _rectsBeingRedrawn[rectsCount++] = _invalidRects[i];
                    }
                    _rectsBeingRedrawnCount = rectsCount;
                    *rects = _rectsBeingRedrawn;
                    *count = _rectsBeingRedrawnCount;
                }
            }
        }
    }
    // We had no info and no opaque ancestor gave us any useful rect - just use our invalid rects
    if (*rects == NULL) {
        if (_invalidRects == NULL) {
            if (_needsDisplay) {
                *rects = &_visibleRect;
                *count = 1;
            }
        } else {
            *rects = _invalidRects;
            *count = _invalidRectCount;
        }
    }
}

-(void)getRectsExposedDuringLiveResize:(NSRect[4])rects count:(NSInteger *)count {
   NSInteger n=0;
   if(_inLiveResize && rects!=NULL){
    rects[0]=[self visibleRect];
    n=1;
   }
   if(count!=NULL)
    *count=n;
}

-(BOOL)shouldDrawColor {
   return YES;
}

-(NSView *)opaqueAncestor {
   if([self isOpaque])
    return self;

   return [[self superview] opaqueAncestor];
}

-(void)display {
   [self displayRect:[self visibleRect]];
}

- (NSEnumerator*)_subviewsInDisplayOrderEnumerator
{
    // Subviews are ordered back to front -
    return [_subviews objectEnumerator];
}

-(void)_displayIfNeededWithoutViewWillDraw {
   if([self needsDisplay]){
    [self displayRect:unionOfInvalidRects(self)];
    clearNeedsDisplay(self);
   }

    NSEnumerator* viewEnumerator = [self _subviewsInDisplayOrderEnumerator];

    NSView* subView = nil;
    while ((subView = [viewEnumerator nextObject])) {
        [subView _displayIfNeededWithoutViewWillDraw];
    }
}

-(void)displayIfNeeded {
   [self viewWillDraw];
   [self _displayIfNeededWithoutViewWillDraw];
}

-(void)displayIfNeededInRect:(NSRect)rect {

   rect=NSIntersectionRect(unionOfInvalidRects(self), rect);

   if([self needsDisplay]) {
    [self displayRect:rect];
   }

    NSEnumerator* viewEnumerator = [self _subviewsInDisplayOrderEnumerator];

    NSView* child = nil;
    while ((child = [viewEnumerator nextObject])) {
        NSRect converted=NSIntersectionRect([self convertRect:rect toView:child],[child bounds]);
        if(!NSIsEmptyRect(converted)) {
         [child displayIfNeededInRect:converted];
        }
    }
}

-(void)displayIfNeededInRectIgnoringOpacity:(NSRect)rect {

   rect=NSIntersectionRect(unionOfInvalidRects(self), rect);

   if([self needsDisplay]) {
    [self displayRectIgnoringOpacity:rect];
   }

    NSEnumerator* viewEnumerator = [self _subviewsInDisplayOrderEnumerator];

    NSView* child = nil;
    while ((child = [viewEnumerator nextObject])) {
        NSRect  converted=NSIntersectionRect([self convertRect:rect toView:child],[child bounds]);

        if(!NSIsEmptyRect(converted)) {
            [child displayIfNeededInRectIgnoringOpacity:converted];
        }
   }
}

-(void)displayIfNeededIgnoringOpacity {

   if([self needsDisplay]) {
    [self displayRectIgnoringOpacity:unionOfInvalidRects(self)];
   }

    NSEnumerator* viewEnumerator = [self _subviewsInDisplayOrderEnumerator];

    NSView* child = nil;
    while ((child = [viewEnumerator nextObject])) {
        [child displayIfNeededIgnoringOpacity];
    }
}

-(void)displayRect:(NSRect)rect {
   if (_layer != nil && [self isOpaque]) {
      [self displayRectIgnoringOpacity:rect];
      return;
   }
   NSView *opaque=[self opaqueAncestor];
   if(opaque==nil)
    opaque=[[self window] _backgroundView] ?: self;

   if(opaque!=self)
    rect=[self convertRect:rect toView:opaque];
   [opaque displayRectIgnoringOpacity:rect];
}

-(void)displayRectIgnoringOpacity:(NSRect)rect {
   NSRect visibleRect=[self visibleRect];

   rect=NSIntersectionRect(rect,visibleRect);

   if(NSIsEmptyRect(rect))
    return;

   if ([self canDraw]) {
      NSAutoreleasePool *selfPool = [[NSAutoreleasePool alloc] init];
      // This view must be locked/unlocked prior to drawing subviews otherwise gState changes may affect subviews.
      [self lockFocus];

      NSGraphicsContext *context=[NSGraphicsContext currentContext];
      CGContextRef       graphicsPort=[context graphicsPort];

       if (!NSEqualRects(rect, visibleRect))
           CGContextClipToRect(graphicsPort,rect);

       const NSRect *rects;
       NSUInteger rectsCount;
       [self getRectsBeingDrawn:&rects count:&rectsCount];
       // If there is only one rect, it's the visible rect - it's already clipped
       if (rectsCount > 1)
           CGContextClipToRects(graphicsPort, rects, rectsCount);

      // [_window dirtyRect:[self convertRect:rect toView:nil]];
       BOOL useUpdateLayer = (_layer != nil && [self wantsUpdateLayer]);
       if ([NSGraphicsContext inQuartzDebugMode]) {
           if (_layer != nil) {
               configureLayerGeometry(self);
               edenRenderLayerSelf(self, graphicsPort);
           }
           [[NSColor yellowColor] set];
           NSRectFill(rect);
       }
       else if (useUpdateLayer) {
           NSAppearance *eff = [self effectiveAppearance];
           if (eff != nil) {
               [eff performAsCurrentDrawingAppearance:^{
                   [self updateLayer];
               }];
           } else {
               [self updateLayer];
           }
           configureLayerGeometry(self);
           edenRenderLayerSelf(self, graphicsPort);
       }
       else {
           if (_layer != nil) {
               configureLayerGeometry(self);
               edenRenderLayerSelf(self, graphicsPort);
           }
           NSAppearance *eff = [self effectiveAppearance];
           if (eff != nil) {
               [eff performAsCurrentDrawingAppearance:^{
                   [self drawRect:rect];
               }];
           } else {
               [self drawRect:rect];
           }
       }

      [self _unlockFocusWithDrawnRect:rect];
      [selfPool drain];

       NSEnumerator *viewEnumerator = [self _subviewsInDisplayOrderEnumerator];

       NSView *child = nil;
       while ((child = [viewEnumerator nextObject])) {
           NSRect check=[self convertRect:rect toView:child];

           check=NSIntersectionRect(check,[child bounds]);

           if(!NSIsEmptyRect(check)) {
               NSAutoreleasePool *childPool = [[NSAutoreleasePool alloc] init];
               [child displayRectIgnoringOpacity:check];
               [childPool drain];
           }
       }

       if (_layer != nil) {
           NSArray *sublayers = [_layer sublayers];
           if ([sublayers count] > 0) {
               NSAutoreleasePool *layerPool = [[NSAutoreleasePool alloc] init];
               [self lockFocus];
               CGContextRef layerPort = [[NSGraphicsContext currentContext] graphicsPort];
               if (!NSEqualRects(rect, visibleRect))
                   CGContextClipToRect(layerPort, rect);
               BOOL flipDiff = ([_layer contentsAreFlipped] != [self isFlipped]);
               if (flipDiff) {
                   CGContextSaveGState(layerPort);
                   CGContextTranslateCTM(layerPort, 0.0, _bounds.origin.y * 2.0 + _bounds.size.height);
                   CGContextScaleCTM(layerPort, 1.0, -1.0);
               }
               for (CALayer *sublayer in sublayers) {
                   BOOL isSubviewLayer = NO;
                   for (NSView *sv in _subviews) {
                       if ([sv layer] == sublayer) {
                           isSubviewLayer = YES;
                           break;
                       }
                   }
                   if (!isSubviewLayer) {
                       [_layer _renderSublayer:sublayer inContext:layerPort];
                   }
               }
               if (flipDiff)
                   CGContextRestoreGState(layerPort);
               [self _unlockFocusWithDrawnRect:rect];
               [layerPool drain];
           }
       }
   }

   if (_layer != nil && [_superview layer] == nil) {
       [CATransaction flush];
   }

    // Don't do anything to interfere with what will be drawn in non-debug mode
    if ([NSGraphicsContext inQuartzDebugMode] == NO) {
        removeRectFromInvalidInVisibleRect(self,rect,visibleRect);

        // Rects being drawn are only valid while we redraw
        clearRectsBeingRedrawn(self);
    }

   // We do the flushWindow here. If any of the display* methods are being used, you want it to update on screen immediately.
   // If the view hierarchy is being displayed as needed at the end of an event, flushing will be disabled and this will just
   // mark the window as needing flushing which will happen when all the views have finished being displayed
   [[self window] flushWindow];
}

-(void)_displayRectIgnoringOpacity:(NSRect)rect inContext:(NSGraphicsContext *)context isRoot:(BOOL)isRoot {
   if (context == nil || [self isHidden])
      return;

   NSRect drawRect = NSIntersectionRect(rect, [self bounds]);
   if (NSIsEmptyRect(drawRect))
      return;

   CGContextRef graphicsPort = [context graphicsPort];
   NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

   [NSGraphicsContext saveGraphicsState];
   [NSGraphicsContext setCurrentContext:context];
   [[context focusStack] addObject:self];
   CGContextSaveGState(graphicsPort);

   if (isRoot) {
      if ([self isFlipped]) {
         CGAffineTransform flip = CGAffineTransformMake(1, 0, 0, -1, 0, _bounds.size.height);
         CGContextConcatCTM(graphicsPort, flip);
      }
      CGContextTranslateCTM(graphicsPort, -_bounds.origin.x, -_bounds.origin.y);
   }
   CGContextClipToRect(graphicsPort, drawRect);
   [self setUpGState];

   NSAppearance *eff = [self effectiveAppearance];
   if (_layer != nil && [self wantsUpdateLayer]) {
      if (eff != nil) {
         [eff performAsCurrentDrawingAppearance:^{
            [self updateLayer];
         }];
      } else {
         [self updateLayer];
      }
      configureLayerGeometry(self);
      edenRenderLayerSelf(self, graphicsPort);
   } else {
      if (eff != nil) {
         [eff performAsCurrentDrawingAppearance:^{
            [self drawRect:drawRect];
         }];
      } else {
         [self drawRect:drawRect];
      }
   }

   CGContextRestoreGState(graphicsPort);
   [[context focusStack] removeLastObject];
   [NSGraphicsContext restoreGraphicsState];
   [pool drain];

   NSEnumerator *viewEnumerator = [self _subviewsInDisplayOrderEnumerator];
   NSView *child = nil;
   while ((child = [viewEnumerator nextObject])) {
      if ([child isHidden])
         continue;
      NSRect childFrame = [child frame];
      NSRect inter = NSIntersectionRect(drawRect, childFrame);
      if (NSIsEmptyRect(inter))
         continue;
      NSRect childRect = [self convertRect:inter toView:child];
      childRect = NSIntersectionRect(childRect, [child bounds]);
      if (NSIsEmptyRect(childRect))
         continue;

      CGContextSaveGState(graphicsPort);
      if (isRoot) {
         if ([self isFlipped]) {
            CGAffineTransform rootFlip = CGAffineTransformMake(1, 0, 0, -1, 0, _bounds.size.height);
            CGContextConcatCTM(graphicsPort, rootFlip);
         }
         CGContextTranslateCTM(graphicsPort, -_bounds.origin.x, -_bounds.origin.y);
      }
      BOOL flip = ([child isFlipped] != [self isFlipped]);
      CGAffineTransform xf = concatViewTransform(CGAffineTransformIdentity, child, self, YES, flip);
      CGContextConcatCTM(graphicsPort, xf);
      [child _displayRectIgnoringOpacity:childRect inContext:context isRoot:NO];
      CGContextRestoreGState(graphicsPort);
   }
}

-(void)displayRectIgnoringOpacity:(NSRect)rect inContext:(NSGraphicsContext *)context {
   [self _displayRectIgnoringOpacity:rect inContext:context isRoot:YES];
}

-(void)drawRect:(NSRect)rect {
   // do nothing
}

-(BOOL)autoscroll:(NSEvent *)event {
   return [[self superview] autoscroll:event];
}

-(void)scrollRect:(NSRect)rect by:(NSSize)delta {
   NSRect visibleRect=[self visibleRect];
   NSRect srcRect=NSIntersectionRect(rect,visibleRect);
   if(NSIsEmptyRect(srcRect))
    return;
   NSRect dstRect=NSIntersectionRect(NSOffsetRect(srcRect,delta.width,delta.height),visibleRect);
   if(NSIsEmptyRect(dstRect))
    return;
   srcRect=NSOffsetRect(dstRect,-delta.width,-delta.height);

   if([self lockFocusIfCanDraw]){
    NSCopyBits([self gState],srcRect,dstRect.origin);
    [self _unlockFocusWithDrawnRect:dstRect];
   }
}

-(BOOL)mouseDownCanMoveWindow {
   return NO;
}

-(void)print:sender {
   [[NSPrintOperation printOperationWithView:self] runOperation];
}

-(void)beginDocument {
}

-(void)endDocument {
}

-(void)beginPageInRect:(NSRect)rect atPlacement:(NSPoint)placement {
   CGContextRef      graphicsPort=NSCurrentGraphicsPort();
   CGRect            mediaBox=NSMakeRect(0,0,rect.size.width,rect.size.height);
   NSPrintInfo      *printInfo=[[NSPrintOperation currentOperation] printInfo];
   CGAffineTransform transform=CGAffineTransformIdentity;

   [NSCurrentFocusStack() addObject:self];

    CGContextBeginPage(graphicsPort,&mediaBox);
    CGContextSaveGState(graphicsPort);

   transform=CGAffineTransformIdentity;
   if([self isFlipped]){
       transform=CGAffineTransformMake(1,0,0,-1,0,[printInfo paperSize].height);
   }

   transform=CGAffineTransformTranslate(transform,-rect.origin.x,-rect.origin.y);
   transform=CGAffineTransformTranslate(transform,placement.x,placement.y);

   CGContextConcatCTM(graphicsPort,transform);

   [self setUpGState];
}

-(void)endPage {
   CGContextRef graphicsPort=NSCurrentGraphicsPort();

   CGContextRestoreGState(graphicsPort);
   CGContextEndPage(graphicsPort);
   [NSCurrentFocusStack() removeLastObject];
}

-(NSAttributedString *)pageHeader {
   return nil;
}

-(NSAttributedString *)pageFooter {
   return nil;
}

-(NSString *)printJobTitle {
   NSString *title=[[self window] title];
   return title!=nil ? title : @"";
}

-(void)drawSheetBorderWithSize:(NSSize)size {
   (void)size;
   NSRect bounds=[self bounds];
   if([self lockFocusIfCanDraw]){
    [[NSColor blackColor] setStroke];
    NSFrameRect(bounds);
    [self unlockFocus];
   }
}

-(void)drawPageBorderWithSize:(NSSize)size {
   (void)size;
   NSRect bounds=[self bounds];
   if([self lockFocusIfCanDraw]){
    [[NSColor blackColor] setStroke];
    NSFrameRect(bounds);
    [self unlockFocus];
   }
}


-(CGFloat)widthAdjustLimit {
   return 0.5;
}

-(CGFloat)heightAdjustLimit {
   return 0.5;
}

-(void)adjustPageWidthNew:(CGFloat *)adjusted left:(CGFloat)left right:(CGFloat)right limit:(CGFloat)limit {
// FIX, give subviews a chance
   if(adjusted==NULL)
    return;
   CGFloat proposed=*adjusted;
   if(proposed<left)
    proposed=left;
   if(proposed>right)
    proposed=right;
   CGFloat contentRight=NSMaxX([self bounds]);
   for(NSView *subview in _subviews){
    if([subview isHidden])
     continue;
    NSRect frame=[subview frame];
    if(NSMaxX(frame)>contentRight)
     contentRight=NSMaxX(frame);
   }
   CGFloat minimumRight=MIN(proposed,MAX(limit,left));
   if(contentRight<proposed){
    if(contentRight>minimumRight)
     minimumRight=contentRight;
    *adjusted=minimumRight;
   } else {
    *adjusted=proposed;
   }
}

-(void)adjustPageHeightNew:(CGFloat *)adjust top:(CGFloat)top bottom:(CGFloat)bottom limit:(CGFloat)limit {
// FIX, give subviews a chance
   if(adjust==NULL)
    return;
   CGFloat proposed=*adjust;
   BOOL flipped=[self isFlipped];
   CGFloat contentEdge=flipped?NSMaxY([self bounds]):NSMinY([self bounds]);
   for(NSView *subview in _subviews){
    if([subview isHidden])
     continue;
    NSRect frame=[subview frame];
    if(flipped){
     if(NSMaxY(frame)>contentEdge)
      contentEdge=NSMaxY(frame);
    } else {
     if(NSMinY(frame)<contentEdge)
      contentEdge=NSMinY(frame);
    }
   }
   if(flipped){
    if(proposed<top)
     proposed=top;
    if(proposed>bottom)
     proposed=bottom;
    CGFloat minimumBottom=limit;
    if(minimumBottom<top)
     minimumBottom=top;
    if(minimumBottom>proposed)
     minimumBottom=proposed;
    if(contentEdge<proposed){
     if(contentEdge>minimumBottom)
      minimumBottom=contentEdge;
     *adjust=minimumBottom;
    } else {
     *adjust=proposed;
    }
   } else {
    if(proposed>top)
     proposed=top;
    if(proposed<bottom)
     proposed=bottom;
    CGFloat maximumBottom=limit;
    if(maximumBottom>top)
     maximumBottom=top;
    if(maximumBottom<proposed)
     maximumBottom=proposed;
    if(contentEdge>proposed){
     if(contentEdge<maximumBottom)
      maximumBottom=contentEdge;
     *adjust=maximumBottom;
    } else {
     *adjust=proposed;
    }
   }
}

-(BOOL)knowsPageRange:(NSRange *)range {
   return NO;
}

-(NSPoint)locationOfPrintRect:(NSRect)rect {
   NSPrintInfo *printInfo=[[NSPrintOperation currentOperation] printInfo];
   if(printInfo==nil)
    return NSZeroPoint;
   NSRect imageable=[printInfo imageablePageBounds];
   NSPoint location=NSMakePoint([printInfo leftMargin],[printInfo bottomMargin]);
   if([printInfo isHorizontallyCentered])
    location.x+=(imageable.size.width-rect.size.width)/2.0;
   if([printInfo isVerticallyCentered])
    location.y+=(imageable.size.height-rect.size.height)/2.0;
   if(location.x<0)
    location.x=0;
   if(location.y<0)
    location.y=0;
   return location;
}

-(NSRect)rectForPage:(NSInteger)page {
   return NSZeroRect;
}

-(NSData *)dataWithEPSInsideRect:(NSRect)rect {
   NSMutableData    *result=[NSMutableData data];
   NSPrintOperation *operation=[NSPrintOperation EPSOperationWithView:self insideRect:rect toData:result];

   [operation runOperation];

   return result;
}

-(NSData *)dataWithPDFInsideRect:(NSRect)rect {
   NSMutableData    *result=[NSMutableData data];
   NSPrintOperation *operation=[NSPrintOperation PDFOperationWithView:self insideRect:rect toData:result];

   [operation runOperation];

   return result;
}

-(void)writeEPSInsideRect:(NSRect)rect toPasteboard:(NSPasteboard *)pasteboard {
   NSData *data=[self dataWithEPSInsideRect:rect];

   [pasteboard declareTypes:[NSArray arrayWithObject:NSPostScriptPboardType] owner:nil];
   [pasteboard setData:data forType:NSPostScriptPboardType];
}

-(void)writePDFInsideRect:(NSRect)rect toPasteboard:(NSPasteboard *)pasteboard {
   NSData *data=[self dataWithPDFInsideRect:rect];

   [pasteboard declareTypes:[NSArray arrayWithObject:NSPDFPboardType] owner:nil];
   [pasteboard setData:data forType:NSPDFPboardType];
}

-(void)dragImage:(NSImage *)image at:(NSPoint)location offset:(NSSize)offset event:(NSEvent *)event pasteboard:(NSPasteboard *)pasteboard source:source slideBack:(BOOL)slideBack {
    location = [self convertPoint:location toView:nil];
   [[NSDraggingManager draggingManager] dragImage:image at:location offset:offset event:event pasteboard:pasteboard source:source slideBack:slideBack];
}

-(BOOL)dragFile:(NSString *)path fromRect:(NSRect)rect slideBack:(BOOL)slideBack event:(NSEvent *)event {
   if(path==nil)
    return NO;
   NSPasteboard *pasteboard=[NSPasteboard pasteboardWithName:NSDragPboard];
   [pasteboard declareTypes:[NSArray arrayWithObject:NSFilenamesPboardType] owner:self];
   [pasteboard setPropertyList:[NSArray arrayWithObject:path] forType:NSFilenamesPboardType];
   NSImage *icon=[[NSWorkspace sharedWorkspace] iconForFile:path];
   NSPoint location=NSMakePoint(NSMidX(rect),NSMidY(rect));
   [self dragImage:icon at:location offset:NSZeroSize event:event pasteboard:pasteboard source:self slideBack:slideBack];
   return YES;
}

-(BOOL)acceptsFirstResponder {
   return NO;
}

-(void)scrollWheel:(NSEvent *)event {
    NSScrollView *scrollView=[self enclosingScrollView];

    if(scrollView==nil) {
        /* If we can't handle it, pass up responder chain, yep, it does this. */
        [super scrollWheel:event];
    }
    else {
        NSView *documentView=[scrollView documentView];
        NSRect bounds=[documentView bounds];
        NSRect visible=[documentView visibleRect];
        float  direction=[documentView isFlipped]?-1:1;

        visible.origin.x+=[event deltaX]*[scrollView horizontalLineScroll];
        visible.origin.y+=[event deltaY]*direction*[scrollView verticalLineScroll];

        // Something equivalent to this should be in scrollRectToVisible:
        if(visible.origin.y<bounds.origin.y)
            visible.origin.y=bounds.origin.y;
        if(visible.origin.x<bounds.origin.x)
            visible.origin.x=bounds.origin.x;
        if(NSMaxY(visible)>NSMaxY(bounds))
            visible.origin.y=NSMaxY(bounds)-visible.size.height;
        if(NSMaxX(visible)>NSMaxX(bounds))
            visible.origin.x=NSMaxX(bounds)-visible.size.width;

        [documentView scrollRectToVisible:visible];
    }
}

-(BOOL)performKeyEquivalent:(NSEvent *)event {
   int i,count=[_subviews count];

   for(i=0;i<count;i++){
    NSView *check=[_subviews objectAtIndex:i];

    if([check performKeyEquivalent:event])
     return YES;
   }
   return NO;
}

-(BOOL)performMnemonic:(NSString *)string {
   if(string==nil || [string length]==0)
    return NO;
   for(NSView *subview in _subviews){
    if([subview performMnemonic:string])
     return YES;
   }
   return NO;
}

-(void)setMenu:(NSMenu *)menu {
   menu=[menu retain];
   [_menu release];
   _menu=menu;
}

-(void)rightMouseDown:(NSEvent *)event {
   [NSMenu popUpContextMenu:[self menuForEvent:event] withEvent:event forView:self];
}


// default NSDraggingDestination
-(NSDragOperation)draggingEntered:(id <NSDraggingInfo>)sender {
   return NSDragOperationNone;
}

-(NSDragOperation)draggingUpdated:(id <NSDraggingInfo>)sender {
   return [sender draggingSourceOperationMask];
}

-(void)draggingExited:(id <NSDraggingInfo>)sender {
   // do nothing
}

-(BOOL)prepareForDragOperation:(id <NSDraggingInfo>)sender {
   return NO;
}

-(BOOL)performDragOperation:(id <NSDraggingInfo>)sender {
   return NO;
}

-(void)concludeDragOperation:(id <NSDraggingInfo>)sender {
   // do nothing
}

-(NSArray *)_draggedTypes {
   return _draggedTypes;
}

- (BOOL)dragPromisedFilesOfTypes:(NSArray *)types fromRect:(NSRect)rect source:(id)source slideBack:(BOOL)slideBack event:(NSEvent *)event {
   if([types count]==0)
    return NO;
   NSPasteboard *pasteboard=[NSPasteboard pasteboardWithName:NSDragPboard];
   [pasteboard declareTypes:[NSArray arrayWithObject:@"NSFilesPromisePboardType"] owner:source];
   [pasteboard setPropertyList:types forType:@"NSFilesPromisePboardType"];
   NSImage *icon=[NSImage imageNamed:NSImageNameMultipleDocuments];
   NSPoint location=NSMakePoint(NSMidX(rect),NSMidY(rect));
   [self dragImage:icon at:location offset:NSZeroSize event:event pasteboard:pasteboard source:source slideBack:slideBack];
   return YES;
}

-(NSPoint)convertPointFromBase:(NSPoint)aPoint {
   return aPoint;
}

-(NSPoint)convertPointToBase:(NSPoint)aPoint {
   return aPoint;
}

-(NSSize)convertSizeFromBase:(NSSize)aSize {
   return aSize;
}

-(NSSize)convertSizeToBase:(NSSize)aSize {
   return aSize;
}

-(NSRect)convertRectFromBase:(NSRect)aRect {
   return aRect;
}

-(NSRect)convertRectToBase:(NSRect)aRect {
   return aRect;
}

-(void)showDefinitionForAttributedString:(NSAttributedString *)string atPoint:(NSPoint)origin {
   (void)origin;
   if(string==nil)
    return;
   NSString *term=[string string];
   if([term length]==0)
    return;
   NSPasteboard *pasteboard=[NSPasteboard generalPasteboard];
   [pasteboard declareTypes:[NSArray arrayWithObject:NSStringPboardType] owner:nil];
   [pasteboard setString:term forType:NSStringPboardType];
   [[NSNotificationCenter defaultCenter] postNotificationName:NSTextInputContextKeyboardSelectionDidChangeNotification object:self];
}

+(id)defaultAnimationForKey:(NSString *)key {
   if(key==nil)
    return nil;
   if([key isEqualToString:@"frame"] ||
      [key isEqualToString:@"frameOrigin"] ||
      [key isEqualToString:@"frameSize"] ||
      [key isEqualToString:@"bounds"] ||
      [key isEqualToString:@"boundsOrigin"] ||
      [key isEqualToString:@"boundsSize"] ||
      [key isEqualToString:@"alphaValue"] ||
      [key isEqualToString:@"hidden"] ||
      [key isEqualToString:@"position"] ||
      [key isEqualToString:@"opacity"])
    return [CABasicAnimation animation];
   return nil;
}

-(id)animator {
   id proxy=objc_getAssociatedObject(self,&kNSViewAnimatorProxyKey);
   if(proxy==nil){
    proxy=[[_NSViewAnimatorProxy alloc] initWithTarget:self];
    objc_setAssociatedObject(self,&kNSViewAnimatorProxyKey,proxy,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [proxy release];
   }
   return proxy;
}

-(NSDictionary *)animations {
   return _animations;
}

-(id)animationForKey:(NSString *)key {
   return [_animations objectForKey:key];
}

-(void)setAnimations:(NSDictionary *)dictionary {
   dictionary=[dictionary copy];
   [_animations release];
   _animations=dictionary;
}

// Blocks aren't supported by the compiler yet.
//-(void)showDefinitionForAttributedString:(NSAttributedString *)string range:(NSRange)range options:(NSDictionary *)options baselineOriginProvider:(NSPoint (^)(NSRange adjustedRange))originProvider {
//   NSUnimplementedMethod();
//}

-(NSString *)description {
    return [NSString stringWithFormat:@"<%@[0x%lx] frame: %@>", [self class], self, NSStringFromRect(_frame)];
}


- (void)setWantsBestResolutionOpenGLSurface:(BOOL)flag {
    objc_setAssociatedObject(self,&kEdenViewBestResolutionOpenGLKey,
                             [NSNumber numberWithBool:flag],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}
- (BOOL)wantsBestResolutionOpenGLSurface {
    return [objc_getAssociatedObject(self,&kEdenViewBestResolutionOpenGLKey) boolValue];
}
- (NSAppearance *)appearance {
    return objc_getAssociatedObject(self, &kEdenViewAppearanceKey);
}
- (void)setAppearance:(NSAppearance *)appearance {
    objc_setAssociatedObject(self, &kEdenViewAppearanceKey, appearance, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [self _propagateEffectiveAppearanceChange];
}
- (NSAppearance *)effectiveAppearance {
    NSAppearance *own = [self appearance];
    if (own != nil) return own;
    if ([self superview] != nil) return [[self superview] effectiveAppearance];
    if ([self window] != nil) return [[self window] effectiveAppearance];
    return NSApp ? [NSApp effectiveAppearance] : [NSAppearance _systemAppearance];
}
- (void)viewDidChangeEffectiveAppearance {
    /* Subclasses override to react to Light/Dark appearance changes. */
}
- (void)_notifyEffectiveAppearanceChange {
    NSAppearance *eff = [self effectiveAppearance];
    [eff performAsCurrentDrawingAppearance:^{
        [self viewDidChangeEffectiveAppearance];
    }];
    NSArray *subs = [[self subviews] copy];
    for (NSView *sub in subs) {
        [sub _notifyEffectiveAppearanceChange];
    }
    [subs release];
}
- (void)_markNeedsDisplayForEffectiveAppearanceChange {
    [self setNeedsDisplay:YES];
    NSArray *subs = [[self subviews] copy];
    for (NSView *sub in subs) {
        [sub _markNeedsDisplayForEffectiveAppearanceChange];
    }
    [subs release];
}
- (void)_propagateEffectiveAppearanceChange {
    [self _notifyEffectiveAppearanceChange];
    [self _markNeedsDisplayForEffectiveAppearanceChange];
}
@end

@interface NSTextInputContext : NSObject {
   id _client;
   BOOL _acceptsGlyphInfo;
}
+(NSTextInputContext *)currentInputContext;
-(instancetype)initWithClient:(id)client;
-(id)client;
-(void)activate;
-(void)deactivate;
-(void)invalidateCharacterCoordinates;
-(void)discardMarkedText;
-(BOOL)handleEvent:(NSEvent *)event;
-(BOOL)acceptsGlyphInfo;
-(void)setAcceptsGlyphInfo:(BOOL)flag;
-(NSString *)selectedKeyboardInputSource;
-(NSArray *)keyboardInputSources;
@end

static NSTextInputContext *s_currentInputContext = nil;

@implementation NSTextInputContext
+(NSTextInputContext *)currentInputContext { return s_currentInputContext; }
-(instancetype)initWithClient:(id)client {
   if ((self = [super init])) {
      _client = client;
      if (!s_currentInputContext) s_currentInputContext = self;
   }
   return self;
}
-(id)client { return _client; }
-(void)activate { s_currentInputContext = self; }
-(void)deactivate { if (s_currentInputContext == self) s_currentInputContext = nil; }
-(void)invalidateCharacterCoordinates {}
-(void)discardMarkedText {}
-(BOOL)acceptsGlyphInfo { return _acceptsGlyphInfo; }
-(void)setAcceptsGlyphInfo:(BOOL)flag { _acceptsGlyphInfo = flag; }
-(NSString *)selectedKeyboardInputSource { return @"com.apple.keylayout.US"; }
-(NSArray *)keyboardInputSources { return [NSArray arrayWithObject:@"com.apple.keylayout.US"]; }
-(BOOL)handleEvent:(NSEvent *)event {
   if (!_client || !event) return NO;
   if ([event type] == NSKeyDown) {
      if ([_client respondsToSelector:@selector(interpretKeyEvents:)]) {
         [_client interpretKeyEvents:[NSArray arrayWithObject:event]];
         return YES;
      }
   }
   return NO;
}
@end

@implementation NSView (EdenFirefoxGroupA)

-(void)willOpenMenu:(NSMenu *)menu withEvent:(NSEvent *)event {
   (void)menu;
   (void)event;
}

-(void)didCloseMenu:(NSMenu *)menu withEvent:(NSEvent *)event {
   (void)menu;
   (void)event;
}

-(void)showContextMenuForSelection:(id)sender {
   NSResponder *next = [self nextResponder];
   if (next && [next respondsToSelector:_cmd]) {
      [next performSelector:_cmd withObject:sender];
   }
}

@end
