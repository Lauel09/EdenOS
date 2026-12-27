#import <QuartzCore/CALayer.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSThread.h>
#import <objc/message.h>
#import <objc/runtime.h>
#import <QuartzCore/CAAnimation.h>
#import <QuartzCore/CALayerContext.h>
#import <QuartzCore/CATransaction.h>
#import <QuartzCore/CARemoteLayerServer.h>
#import <Foundation/Foundation.h>
#import <IOSurface/IOSurface.h>
#include <dlfcn.h>
#include <math.h>

NSString * const kCAFilterLinear=@"linear";
NSString * const kCAFilterNearest=@"nearest";
NSString * const kCAFilterTrilinear=@"trilinear";

NSString * const kCAGravityCenter=@"center";
NSString * const kCAGravityTop=@"top";
NSString * const kCAGravityBottom=@"bottom";
NSString * const kCAGravityLeft=@"left";
NSString * const kCAGravityRight=@"right";
NSString * const kCAGravityTopLeft=@"topLeft";
NSString * const kCAGravityTopRight=@"topRight";
NSString * const kCAGravityBottomLeft=@"bottomLeft";
NSString * const kCAGravityBottomRight=@"bottomRight";
NSString * const kCAGravityResize=@"resize";
NSString * const kCAGravityResizeAspect=@"resizeAspect";
NSString * const kCAGravityResizeAspectFill=@"resizeAspectFill";

static BOOL CATransform3DIsAffineTransform(CATransform3D t) {
   return t.m13==0 && t.m14==0 && t.m23==0 && t.m24==0 &&
          t.m31==0 && t.m32==0 && t.m33==1 && t.m34==0 &&
          t.m43==0 && t.m44==1;
}


static const char kEdenLayerDisplayPendingKey;

@interface CALayer (EdenLayerDisplayPrivate)
- (void)_edenScheduleDisplay;
- (void)_edenDisplayScheduled;
- (void)_edenMarkHostDirtyOnMain;
@end

/* Layer contents are rendered directly by AppKit's NSView into the window
 * backing store, so a dirty layer must display itself and mark its host view
 * dirty.  The view is not linked from CALayer, so look it up through the
 * application's window list (the window's content view is checked first). */
static BOOL eden_layer_is_ancestor(CALayer *ancestor, CALayer *layer) {
    for (CALayer *cursor = layer; cursor != nil; cursor = [cursor superlayer]) {
        if (cursor == ancestor)
            return YES;
    }
    return NO;
}

static id eden_find_host_view_in_subtree(id view, CALayer *layer) {
    if (view == nil)
        return nil;
    id viewLayer = ((id (*)(id, SEL))objc_msgSend)(view, sel_registerName("layer"));
    if (viewLayer != nil && eden_layer_is_ancestor((CALayer *)viewLayer, layer))
        return view;
    NSArray *subviews = ((id (*)(id, SEL))objc_msgSend)(view, sel_registerName("subviews"));
    NSUInteger count = [subviews count];
    for (NSUInteger i = 0; i < count; i++) {
        id found = eden_find_host_view_in_subtree([subviews objectAtIndex:i], layer);
        if (found != nil)
            return found;
    }
    return nil;
}

static id eden_layer_host_view(CALayer *layer) {
    Class appClass = NSClassFromString(@"NSApplication");
    if (appClass == Nil)
        return nil;
    id app = ((id (*)(id, SEL))objc_msgSend)((id)appClass,
                                             sel_registerName("sharedApplication"));
    if (app == nil)
        return nil;
    NSArray *windows = ((NSArray * (*)(id, SEL))objc_msgSend)(app, sel_registerName("windows"));
    NSUInteger count = [windows count];
    for (NSUInteger i = 0; i < count; i++) {
        id win = [windows objectAtIndex:i];
        id content = ((id (*)(id, SEL))objc_msgSend)(win, sel_registerName("contentView"));
        id found = eden_find_host_view_in_subtree(content, layer);
        if (found != nil)
            return found;
    }
    return nil;
}

static void eden_layer_mark_host_dirty(CALayer *layer) {
    id view = eden_layer_host_view(layer);
    if (view != nil) {
        ((void (*)(id, SEL, BOOL))objc_msgSend)(view, sel_registerName("setNeedsDisplay:"), YES);
    }
}

static void eden_layer_request_host_redraw(CALayer *layer) {
    if ([NSThread isMainThread]) {
        eden_layer_mark_host_dirty(layer);
    } else {
        [layer performSelectorOnMainThread:@selector(_edenMarkHostDirtyOnMain)
                                withObject:nil
                             waitUntilDone:NO];
    }
}

@implementation CALayer (EdenLayerDisplayPrivate)
- (void)_edenMarkHostDirtyOnMain {
    eden_layer_mark_host_dirty(self);
}
- (void)_edenDisplayScheduled {
    objc_setAssociatedObject(self, &kEdenLayerDisplayPendingKey, nil,
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [self displayIfNeeded];
    eden_layer_request_host_redraw(self);
}
- (void)_edenScheduleDisplay {
    if (objc_getAssociatedObject(self, &kEdenLayerDisplayPendingKey) != nil)
        return;
    objc_setAssociatedObject(self, &kEdenLayerDisplayPendingKey,
                             [NSNumber numberWithBool:YES],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    CALayer *layer = self;
    CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, ^{
        [layer _edenDisplayScheduled];
    });
    CFRunLoopWakeUp(CFRunLoopGetMain());
}
@end

static void eden_layer_schedule_display(CALayer *layer) {
    if ([NSThread isMainThread]) {
        [layer _edenScheduleDisplay];
    } else {
        [layer performSelectorOnMainThread:@selector(_edenScheduleDisplay)
                                withObject:nil
                             waitUntilDone:NO];
    }
}

@implementation CALayer

+layer {
   return [[[self alloc] init] autorelease];
}

-(CALayerContext *)_context {
   return _context;
}

-(void)_setContext:(CALayerContext *)context {
   if(_context!=context){
    [_context deleteTextureId:_textureId];
    [_textureId release];
    _textureId=nil;
   }

   _context=context;
   [_sublayers makeObjectsPerformSelector:@selector(_setContext:) withObject:context];
}

-(CALayer *)superlayer {
   return _superlayer;
}

-(NSArray *)sublayers {
   return _sublayers;
}

-(void)setSublayers:(NSArray *)sublayers {
   for (CALayer *old in _sublayers)
    if ([sublayers indexOfObjectIdenticalTo:old] == NSNotFound)
     [old _setSuperLayer:nil];
   sublayers=[sublayers copy];
   [_sublayers release];
   _sublayers=sublayers;
   [_sublayers makeObjectsPerformSelector:@selector(_setSuperLayer:) withObject:self];
   [_sublayers makeObjectsPerformSelector:@selector(_setContext:) withObject:_context];
}

-(id)delegate {
   return _delegate;
}

-(void)setDelegate:value {
   _delegate=value;
}

-(CGPoint)anchorPoint {
   return _anchorPoint;
}

-(void)setAnchorPoint:(CGPoint)value {
   _anchorPoint=value;
}

-(CGFloat)anchorPointZ {
   return _anchorPointZ;
}

-(void)setAnchorPointZ:(CGFloat)value {
   _anchorPointZ=value;
}

-(CGPoint)position {
   return _position;
}

-(void)setPosition:(CGPoint)value {
   CAAnimation *animation=[self animationForKey:@"position"];

   if(animation==nil && ![CATransaction disableActions]){
    id action=[self actionForKey:@"position"];

    if(action!=nil)
     [self addAnimation:action forKey:@"position"];
   }

   _position=value;
}

-(CGRect)bounds {
   return _bounds;
}

-(void)setBounds:(CGRect)value {
   CGRect oldBounds = _bounds;
   CAAnimation *animation=[self animationForKey:@"bounds"];

   if(animation==nil && ![CATransaction disableActions]){
    id action=[self actionForKey:@"bounds"];

    if(action!=nil)
     [self addAnimation:action forKey:@"bounds"];
   }

   _bounds=value;
   if (!CGRectEqualToRect(oldBounds, value)) {
    if (_needsDisplayOnBoundsChange)
     [self setNeedsDisplay];
    [self setNeedsLayout];
   }
}

-(CGRect)frame {
   CGFloat w=_bounds.size.width,h=_bounds.size.height;
   CGFloat minX=-_anchorPoint.x*w,minY=-_anchorPoint.y*h;
   CGFloat maxX=minX+w,maxY=minY+h;

   if(!CATransform3DIsIdentity(_transform) && CATransform3DIsAffineTransform(_transform)){
    CGAffineTransform a=CATransform3DGetAffineTransform(_transform);
    CGPoint p[4]={ {minX,minY},{maxX,minY},{minX,maxY},{maxX,maxY} };
    CGRect result;

    for(int i=0;i<4;i++){
     p[i]=CGPointApplyAffineTransform(p[i],a);
     if(i==0)
      result=CGRectMake(p[i].x,p[i].y,0,0);
     else
      result=CGRectUnion(result,CGRectMake(p[i].x,p[i].y,0,0));
    }
    result.origin.x+=_position.x;
    result.origin.y+=_position.y;
    return result;
   }

   return CGRectMake(_position.x+minX,_position.y+minY,w,h);
}

-(void)setFrame:(CGRect)value {

   CGPoint position;

   position.x=value.origin.x+value.size.width*_anchorPoint.x;
   position.y=value.origin.y+value.size.height*_anchorPoint.y;

   [self setPosition:position];

   CGRect bounds=_bounds;

   bounds.size=value.size;

   [self setBounds:bounds];
}

-(float)opacity {
   return _opacity;
}

-(void)setOpacity:(float)value {
   CAAnimation *animation=[self animationForKey:@"opacity"];

   if(animation==nil && ![CATransaction disableActions]){
    id action=[self actionForKey:@"opacity"];

    if(action!=nil)
     [self addAnimation:action forKey:@"opacity"];
   }

   _opacity=value;
}

-(BOOL)opaque {
   return _opaque;
}

-(void)setOpaque:(BOOL)value {
   _opaque=value;
}

-(id)contents {
   return _contents;
}

-(void)setContents:(id)value {
   BOOL changed=(_contents!=value);
   value=[value retain];
   [_contents release];
   _contents=value;
   if(changed)
    eden_layer_request_host_redraw(self);
}

-(NSString *)contentsGravity {
   return _contentsGravity;
}

-(void)setContentsGravity:(NSString *)value {
   value=[value copy];
   [_contentsGravity release];
   _contentsGravity=value;
}

-(CATransform3D)transform {
   return _transform;
}

-(void)setTransform:(CATransform3D)value {
   _transform=value;
}

-(CGAffineTransform)affineTransform {
   return CATransform3DGetAffineTransform(_transform);
}

-(void)setAffineTransform:(CGAffineTransform)m {
   _transform=CATransform3DMakeAffineTransform(m);
}

-(CATransform3D)sublayerTransform {
   return _sublayerTransform;
}

-(void)setSublayerTransform:(CATransform3D)value {
   _sublayerTransform=value;
}

-(NSString *)minificationFilter {
   return _minificationFilter;
}

-(void)setMinificationFilter:(NSString *)value {
   value=[value copy];
   [_minificationFilter release];
   _minificationFilter=value;
}

-(NSString *)magnificationFilter {
   return _magnificationFilter;
}

-(void)setMagnificationFilter:(NSString *)value {
   value=[value copy];
   [_magnificationFilter release];
   _magnificationFilter=value;
}

-(CGColorRef)backgroundColor {
   return _backgroundColor;
}

-(void)setBackgroundColor:(CGColorRef)color {
   if (_backgroundColor != color) {
      if (color != NULL) CGColorRetain(color);
      if (_backgroundColor != NULL) CGColorRelease(_backgroundColor);
      _backgroundColor = color;
   }
}

-(BOOL)isHidden {
   return _hidden;
}

-(void)setHidden:(BOOL)value {
   _hidden = value;
}

-(CGFloat)cornerRadius {
   return _cornerRadius;
}

-(void)setCornerRadius:(CGFloat)value {
   _cornerRadius = value;
}

-(CGFloat)borderWidth {
   return _borderWidth;
}

-(void)setBorderWidth:(CGFloat)value {
   _borderWidth = value;
}

-(CGColorRef)borderColor {
   return _borderColor;
}

-(void)setBorderColor:(CGColorRef)color {
   if (_borderColor != color) {
      if (color != NULL) CGColorRetain(color);
      if (_borderColor != NULL) CGColorRelease(_borderColor);
      _borderColor = color;
   }
}

-(BOOL)masksToBounds {
   return _masksToBounds;
}

-(void)setMasksToBounds:(BOOL)value {
   _masksToBounds = value;
}

-(CGFloat)zPosition {
   return _zPosition;
}

-(void)setZPosition:(CGFloat)value {
   _zPosition = value;
}

-(CGFloat)contentsScale {
   return _contentsScale;
}

-(void)setContentsScale:(CGFloat)value {
   _contentsScale = value;
}

-(BOOL)needsDisplayOnBoundsChange {
   return _needsDisplayOnBoundsChange;
}

-(void)setNeedsDisplayOnBoundsChange:(BOOL)value {
   _needsDisplayOnBoundsChange = value ? YES : NO;
}

-(unsigned int)autoresizingMask {
   return _autoresizingMask;
}

-(void)setAutoresizingMask:(unsigned int)value {
   _autoresizingMask = value;
}

-(CFTimeInterval)beginTime { return _beginTime; }
-(void)setBeginTime:(CFTimeInterval)value { _beginTime=value; }
-(CFTimeInterval)duration { return _duration; }
-(void)setDuration:(CFTimeInterval)value { _duration=value; }
-(float)speed { return _speed; }
-(void)setSpeed:(float)value { _speed=value; }
-(CFTimeInterval)timeOffset { return _timeOffset; }
-(void)setTimeOffset:(CFTimeInterval)value { _timeOffset=value; }
-(float)repeatCount { return _repeatCount; }
-(void)setRepeatCount:(float)value { _repeatCount=value; }
-(CFTimeInterval)repeatDuration { return _repeatDuration; }
-(void)setRepeatDuration:(CFTimeInterval)value { _repeatDuration=value; }
-(BOOL)autoreverses { return _autoreverses; }
-(void)setAutoreverses:(BOOL)value { _autoreverses=value; }
-(NSString *)fillMode { return _fillMode; }
-(void)setFillMode:(NSString *)value {
   value=[value copy];
   [_fillMode release];
   _fillMode=value;
}

-(CFTimeInterval)_applyTiming:(CFTimeInterval)t {
   return (t-_beginTime)*_speed+_timeOffset;
}

-(CFTimeInterval)_applyInverseTiming:(CFTimeInterval)t {
   return (t-_timeOffset)/_speed+_beginTime;
}

-(CFTimeInterval)_convertDown:(CFTimeInterval)t includeRoot:(BOOL)includeRoot {
   NSMutableArray *path=[NSMutableArray array];
   for(CALayer *c=self;c!=nil;c=c->_superlayer)
    [path insertObject:c atIndex:0];
   for(NSUInteger i=includeRoot?0:1;i<[path count];i++)
    t=[[path objectAtIndex:i] _applyTiming:t];
   return t;
}

-(CFTimeInterval)convertTime:(CFTimeInterval)t fromLayer:(CALayer *)layer {
   if(layer==nil)
    return [self _convertDown:t includeRoot:YES];
   if(layer==self)
    return t;
   CALayer *common=nil;
   for(CALayer *a=layer;a!=nil && common==nil;a=a->_superlayer)
    for(CALayer *b=self;b!=nil;b=b->_superlayer)
     if(a==b){ common=a; break; }
   if(common!=nil){
    CALayer *x=layer;
    while(x!=common){ t=[x _applyInverseTiming:t]; x=x->_superlayer; }
    NSMutableArray *path=[NSMutableArray array];
    for(CALayer *c=self;c!=common;c=c->_superlayer)
     [path insertObject:c atIndex:0];
    for(CALayer *c in path)
     t=[c _applyTiming:t];
    return t;
   }
   for(CALayer *x=layer;x!=nil;x=x->_superlayer)
    t=[x _applyInverseTiming:t];
   return [self _convertDown:t includeRoot:YES];
}

-(CFTimeInterval)convertTime:(CFTimeInterval)t toLayer:(CALayer *)layer {
   if(layer==nil){
    for(CALayer *x=self;x!=nil;x=x->_superlayer) t=[x _applyInverseTiming:t];
    return t;
   }
   return [layer convertTime:t fromLayer:self];
}

-(NSString *)name {
   return _name;
}

-(void)setName:(NSString *)value {
   value = [value copy];
   [_name release];
   _name = value;
}

-init {
   _superlayer=nil;
   _sublayers=[NSArray new];
   _delegate=nil;
   _anchorPoint=CGPointMake(0.5,0.5);
   _position=CGPointZero;
   _bounds=CGRectZero;
   _opacity=1.0;
   _opaque=YES;
   _contents=nil;
   _contentsGravity=[kCAGravityResize copy];
   _backgroundColor=NULL;
   _hidden=NO;
   _cornerRadius=0.0;
   _borderWidth=0.0;
   _borderColor=NULL;
   _masksToBounds=NO;
   _zPosition=0.0;
   _contentsScale=1.0;
   _needsDisplayOnBoundsChange=NO;
   _needsLayout=NO;
   _autoresizingMask=kCALayerNotSizable;
   _name=nil;
   _remoteClientId=0;
   _anchorPointZ=0.0;
   _transform=CATransform3DIdentity;
   _sublayerTransform=CATransform3DIdentity;
   _minificationFilter=kCAFilterLinear;
   _magnificationFilter=kCAFilterLinear;
   _animations=[[NSMutableDictionary alloc] init];
   _beginTime=0.0;
   _duration=INFINITY;
   _speed=1.0;
   _timeOffset=0.0;
   _repeatCount=0.0;
   _repeatDuration=0.0;
   _autoreverses=NO;
   _fillMode=[kCAFillModeRemoved copy];
   return self;
}

-(void)dealloc {
   if (_backgroundColor != NULL)
      CGColorRelease(_backgroundColor);
   if (_borderColor != NULL)
      CGColorRelease(_borderColor);
   [_contents release];
   [_contentsGravity release];
   [_name release];
   [_sublayers release];
   [_animations release];
   [_minificationFilter release];
   [_magnificationFilter release];
   [_fillMode release];
   [super dealloc];
}

-(void)_setSuperLayer:(CALayer *)parent {
   _superlayer=parent;
}

-(void)_removeSublayer:(CALayer *)child {
   NSMutableArray *layers=[_sublayers mutableCopy];
   [layers removeObjectIdenticalTo:child];
   [self setSublayers:layers];
   [layers release];
}

-(void)addSublayer:(CALayer *)layer {
   [self setSublayers:[_sublayers arrayByAddingObject:layer]];
}

-(void)insertSublayer:(CALayer *)layer atIndex:(unsigned)index {
   NSMutableArray *layers=[_sublayers mutableCopy];

   if(index>[layers count])
    index=[layers count];
   [layers insertObject:layer atIndex:index];
   [self setSublayers:layers];
   [layers release];
}

-(void)insertSublayer:(CALayer *)layer above:(CALayer *)sibling {
   NSUInteger index=[_sublayers indexOfObjectIdenticalTo:sibling];

   if(index==NSNotFound)
    [self addSublayer:layer];
   else
    [self insertSublayer:layer atIndex:(unsigned)(index+1)];
}

-(void)insertSublayer:(CALayer *)layer below:(CALayer *)sibling {
   NSUInteger index=[_sublayers indexOfObjectIdenticalTo:sibling];

   if(index==NSNotFound)
    [self addSublayer:layer];
   else
    [self insertSublayer:layer atIndex:(unsigned)index];
}

-(void)replaceSublayer:(CALayer *)layer with:(CALayer *)other {
   NSMutableArray *layers=[_sublayers mutableCopy];
   NSUInteger      index=[_sublayers indexOfObjectIdenticalTo:layer];

   [layers replaceObjectAtIndex:index withObject:other];

   [self setSublayers:layers];
   [layers release];

   layer->_superlayer=nil;
}

-(void)display {
   if([_delegate respondsToSelector:@selector(displayLayer:)])
    [_delegate displayLayer:self];
   else {
#if 0


#warning create bitmap context

    [self drawInContext:context];
    _contents=image;
    [self setContents:image];
#endif
}
}

-(void)displayIfNeeded {
   if (_needsDisplay) {
    _needsDisplay=NO;
    [self display];
   }
}

-(void)drawInContext:(CGContextRef)context {
   if([_delegate respondsToSelector:@selector(drawLayer:inContext:)])
    [_delegate drawLayer:self inContext:context];
}

-(void)_renderContentInContext:(CGContextRef)context {
}

-(void)renderInContext:(CGContextRef)context {
   if (context == NULL || _hidden || _opacity <= 0.0f)
      return;

   if (_opacity < 1.0f)
      [self _renderGroupInContext:context];
   else
      [self _renderInContext:context];
}

/* Layer opacity is a group composite: the subtree is rendered at full alpha,
 * then blended into the target at _opacity.  Onyx2D stores CGContextSetAlpha
 * but never applies it to paints, so a transparency layer would composite at
 * full alpha; composite through an offscreen bitmap instead and scale the
 * premultiplied pixels ourselves. */
-(void)_renderGroupInContext:(CGContextRef)context {
   Class bitmapClass=NSClassFromString(@"O2BitmapContext");

   if (bitmapClass==Nil || ![context isKindOfClass:bitmapClass]) {
      CGContextSaveGState(context);
      CGContextSetAlpha(context, _opacity);
      CGContextBeginTransparencyLayer(context, NULL);
      [self _renderInContext:context];
      CGContextEndTransparencyLayer(context);
      CGContextRestoreGState(context);
      return;
   }

   size_t width=CGBitmapContextGetWidth(context);
   size_t height=CGBitmapContextGetHeight(context);
   if (width==0 || height==0)
      return;

   CGColorSpaceRef colorSpace=CGBitmapContextGetColorSpace(context);
   CGContextRef offscreen=CGBitmapContextCreate(NULL, width, height, 8,
      width * 4, colorSpace,
      kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast);
   if (offscreen==NULL)
      return;

   CGContextClearRect(offscreen, CGRectMake(0, 0, width, height));
   CGContextConcatCTM(offscreen, CGContextGetCTM(context));
   [self _renderInContext:offscreen];
   CGContextFlush(offscreen);

   unsigned char *pixels=CGBitmapContextGetData(offscreen);
   if (pixels!=NULL) {
      size_t count=width * height * 4;
      float opacity=_opacity;
      for (size_t i=0; i<count; i++)
         pixels[i]=(unsigned char)(pixels[i] * opacity + 0.5f);
   }

   CGImageRef image=CGBitmapContextCreateImage(offscreen);
   if (image!=NULL) {
      CGContextSaveGState(context);
      CGContextConcatCTM(context, CGAffineTransformInvert(CGContextGetCTM(context)));
      CGContextDrawImage(context, CGRectMake(0, 0, width, height), image);
      CGContextRestoreGState(context);
      CGImageRelease(image);
   }
   CGContextRelease(offscreen);
}

-(CGPathRef)_createRoundedPathForRect:(CGRect)r radius:(CGFloat)radius {
   if (radius <= 0.0) return NULL;
   CGFloat maxR = fmin(r.size.width, r.size.height) * 0.5;
   if (radius > maxR) radius = maxR;
   if (radius <= 0.0) return NULL;
   CGMutablePathRef path = CGPathCreateMutable();
   CGPathMoveToPoint(path,NULL,CGRectGetMinX(r)+radius,CGRectGetMinY(r));
   CGPathAddArc(path,NULL,CGRectGetMaxX(r)-radius,CGRectGetMinY(r)+radius,radius,-M_PI_2,0,false);
   CGPathAddArc(path,NULL,CGRectGetMaxX(r)-radius,CGRectGetMaxY(r)-radius,radius,0,M_PI_2,false);
   CGPathAddArc(path,NULL,CGRectGetMinX(r)+radius,CGRectGetMaxY(r)-radius,radius,M_PI_2,M_PI,false);
   CGPathAddArc(path,NULL,CGRectGetMinX(r)+radius,CGRectGetMinY(r)+radius,radius,M_PI,M_PI*1.5,false);
   CGPathCloseSubpath(path);
   return path;
}

-(void)_renderSelfInContext:(CGContextRef)context {
   if (context == NULL || _hidden || _opacity <= 0.0f) return;
   CGContextSaveGState(context);

   CGPathRef cornerPath = [self _createRoundedPathForRect:_bounds radius:_cornerRadius];
   if (_masksToBounds) {
      if (cornerPath != NULL) {
         CGContextAddPath(context, cornerPath);
         CGContextClip(context);
      } else
         CGContextClipToRect(context, _bounds);
   }

   if (_backgroundColor != NULL) {
      CGContextSetFillColorWithColor(context, _backgroundColor);
      if (cornerPath != NULL) {
         CGContextAddPath(context, cornerPath);
         CGContextFillPath(context);
      } else
         CGContextFillRect(context, _bounds);
   }

   if (_contents != nil) {
      Class o2ImgCls = NSClassFromString(@"O2Image");
      CFTypeID (*cgImageTypeID)(void) =
         (CFTypeID (*)(void))dlsym(RTLD_DEFAULT, "CGImageGetTypeID");
      if (o2ImgCls != Nil && [_contents isKindOfClass:o2ImgCls]) {
         CGContextDrawImage(context, _bounds, (CGImageRef)_contents);
      } else if (cgImageTypeID != NULL &&
                 CFGetTypeID((CFTypeRef)_contents) == cgImageTypeID()) {
         CGContextDrawImage(context, _bounds, (CGImageRef)_contents);
      } else if (CFGetTypeID((CFTypeRef)_contents) == IOSurfaceGetTypeID()) {
         IOSurfaceRef surf = (IOSurfaceRef)_contents;
         if (IOSurfaceLock(surf, kIOSurfaceLockReadOnly, NULL) == KERN_SUCCESS) {
            void *base = IOSurfaceGetBaseAddress(surf);
            size_t sw = IOSurfaceGetWidth(surf);
            size_t sh = IOSurfaceGetHeight(surf);
            size_t sbpr = IOSurfaceGetBytesPerRow(surf);
            if (base != NULL && sw > 0 && sh > 0 && sbpr >= sw * 4) {
               CFDataRef cfd = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)base, sbpr * sh);
               if (cfd != NULL) {
                  CGDataProviderRef prov = CGDataProviderCreateWithCFData(cfd);
                  CFRelease(cfd);
                  if (prov != NULL) {
                     CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
                     CGImageRef img = CGImageCreate(
                        sw, sh, 8, 32, sbpr, cs,
                        kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst,
                        prov, NULL, false, kCGRenderingIntentDefault);
                     CGColorSpaceRelease(cs);
                     CGDataProviderRelease(prov);
                     if (img != NULL) {
                        CGContextDrawImage(context, _bounds, img);
                        CGImageRelease(img);
                     }
                  }
               }
            }
            IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
         }
      }
   }

   [self _renderContentInContext:context];

   if (_borderWidth > 0.0 && _borderColor != NULL) {
      CGRect inset = CGRectInset(_bounds, _borderWidth * 0.5, _borderWidth * 0.5);
      CGContextSetStrokeColorWithColor(context, _borderColor);
      CGContextSetLineWidth(context, _borderWidth);
      CGPathRef borderPath = [self _createRoundedPathForRect:inset radius:fmax(0.0, _cornerRadius - _borderWidth * 0.5)];
      if (borderPath != NULL) {
         CGContextAddPath(context, borderPath);
         CGContextStrokePath(context);
         CGPathRelease(borderPath);
      } else {
         CGContextStrokeRect(context, inset);
      }
   }

   if (cornerPath != NULL)
      CGPathRelease(cornerPath);

   CGContextRestoreGState(context);
}

-(void)_renderSublayer:(CALayer *)child inContext:(CGContextRef)context {
   if (child == nil || context == NULL) return;
   CGContextSaveGState(context);
   if (!CATransform3DIsIdentity(_sublayerTransform)) {
      CGFloat ax=_anchorPoint.x*_bounds.size.width;
      CGFloat ay=_anchorPoint.y*_bounds.size.height;
      CGContextTranslateCTM(context, ax, ay);
      CGContextConcatCTM(context, CATransform3DGetAffineTransform(_sublayerTransform));
      CGContextTranslateCTM(context, -ax, -ay);
   }
   CGContextTranslateCTM(context, child->_position.x, child->_position.y);
   if (!CATransform3DIsIdentity(child->_transform))
      CGContextConcatCTM(context, CATransform3DGetAffineTransform(child->_transform));
   CGContextTranslateCTM(context, -child->_anchorPoint.x * child->_bounds.size.width - child->_bounds.origin.x,
                                -child->_anchorPoint.y * child->_bounds.size.height - child->_bounds.origin.y);
   [child renderInContext:context];
   CGContextRestoreGState(context);
}

-(void)_renderInContext:(CGContextRef)context {
   CGContextSaveGState(context);
   CGPathRef clipPath = NULL;
   if (_masksToBounds) {
      clipPath = [self _createRoundedPathForRect:_bounds radius:_cornerRadius];
      if (clipPath != NULL) {
         CGContextAddPath(context, clipPath);
         CGContextClip(context);
      } else {
         CGContextClipToRect(context, _bounds);
      }
   }
   [self _renderSelfInContext:context];
   [self _renderSublayersInContext:context];
   if (clipPath != NULL)
      CGPathRelease(clipPath);
   CGContextRestoreGState(context);
}

-(void)_renderSublayersInContext:(CGContextRef)context {
   NSUInteger childCount=[_sublayers count];
   for (NSUInteger i=0;i<childCount;i++) {
      CALayer *child=[_sublayers objectAtIndex:i];
      [self _renderSublayer:child inContext:context];
   }
}

-(BOOL)needsDisplay {
   return _needsDisplay;
}

-(void)removeFromSuperlayer {
   [_superlayer _removeSublayer:self];
   _superlayer=nil;
   [self _setContext:nil];
}

-(void)setNeedsDisplay {
   _needsDisplay=YES;
   eden_layer_schedule_display(self);
}

-(void)setNeedsDisplayInRect:(CGRect)rect {
   (void)rect;
   _needsDisplay=YES;
   eden_layer_schedule_display(self);
}

-(void)setNeedsLayout {
   _needsLayout=YES;
}

-(BOOL)needsLayout {
   return _needsLayout;
}

-(void)layoutIfNeeded {
   if (_needsLayout) {
    _needsLayout=NO;
    [self layoutSublayers];
   }
}

-(void)layoutSublayers {
   if ([_delegate respondsToSelector:@selector(layoutSublayersOfLayer:)])
    [_delegate layoutSublayersOfLayer:self];
}

-(void)addAnimation:(CAAnimation *)animation forKey:(NSString *)key {
   [_animations setObject:[[animation copy] autorelease] forKey:key];
   if(_context!=nil)
    [_context startTimerIfNeeded];
}

-(CAAnimation *)animationForKey:(NSString *)key {
   return [_animations objectForKey:key];
}

-(void)removeAllAnimations {
   [_animations removeAllObjects];
}

-(void)removeAnimationForKey:(NSString *)key {
   [_animations removeObjectForKey:key];
}

-(NSArray *)animationKeys {
   return [_animations allKeys];
}

-valueForKey:(NSString *)key {
// FIXME: KVC appears broken for structs

   if([key isEqualToString:@"bounds"])
    return [NSValue valueWithRect:_bounds];
   if([key isEqualToString:@"frame"])
    return [NSValue valueWithRect:[self frame]];

   return [super valueForKey:key];
}

-(id <CAAction>)actionForKey:(NSString *)key {
   if([_delegate respondsToSelector:@selector(actionForLayer:forKey:)]){
    id action=[_delegate actionForLayer:self forKey:key];

    if(action==[NSNull null])
     return nil;
    return action;
   }

   return nil;
}

-(NSNumber *)_textureId {
   return _textureId;
}

-(void)_setTextureId:(NSNumber *)value {
   value=[value copy];
   [_textureId release];
   _textureId=value;
}

+ (CALayer *)layerWithRemoteClientId:(uint32_t)client_id {
   CALayer *layer = [self layer];
   layer->_remoteClientId = client_id;
   return layer;
}

@end
