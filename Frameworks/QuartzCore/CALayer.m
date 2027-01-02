#import <QuartzCore/CALayer.h>
#import <Foundation/NSRunLoop.h>
#import <Foundation/NSThread.h>
#import <objc/message.h>
#import <objc/runtime.h>

extern id objc_storeWeak(id *location, id obj);
extern id objc_loadWeakRetained(id *location);
extern void objc_destroyWeak(id *location);
#import <QuartzCore/CAAnimation.h>
#import <QuartzCore/CALayerContext.h>
#import <QuartzCore/CATransaction.h>
#import <QuartzCore/CARemoteLayerServer.h>
#import <Foundation/Foundation.h>
#import <IOSurface/IOSurface.h>
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>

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
static const char kEdenLayerPendingDirtyRectKey;
static const char kEdenLayerHostViewKey;

@interface CALayer (EdenLayerDisplayPrivate)
- (void)_edenScheduleDisplayWithRect:(CGRect)rect;
- (void)_edenScheduleDisplayOnMain:(NSValue *)rectValue;
- (void)_edenDisplayScheduled;
- (void)_edenMarkHostDirtyOnMain:(NSValue *)rectValue;
- (void)_edenSetHostView:(id)view;
- (id)_edenHostView;
- (CALayer *)_edenRetainedSuperlayer;
@end

static CGPoint eden_layer_apply_transform(CATransform3D transform, CGPoint point) {
    if (CATransform3DIsIdentity(transform))
        return point;
    if (CATransform3DIsAffine(transform))
        return CGPointApplyAffineTransform(point, CATransform3DGetAffineTransform(transform));
    CGFloat x = transform.m11 * point.x + transform.m21 * point.y + transform.m41;
    CGFloat y = transform.m12 * point.x + transform.m22 * point.y + transform.m42;
    CGFloat w = transform.m14 * point.x + transform.m24 * point.y + transform.m44;
    if (w != 0.0 && w != 1.0)
        return CGPointMake(x / w, y / w);
    return CGPointMake(x, y);
}

static CGRect eden_layer_rect_to_parent(CALayer *child, CALayer *parent, CGRect rect) {
    CGRect bounds = [child bounds];
    CGPoint anchorPoint = [child anchorPoint];
    CGPoint position = [child position];
    CATransform3D childTransform = [child transform];
    CGPoint anchor = CGPointMake(bounds.origin.x + anchorPoint.x * bounds.size.width,
                                 bounds.origin.y + anchorPoint.y * bounds.size.height);
    CATransform3D parentTransform =
        parent ? [parent sublayerTransform] : CATransform3DIdentity;
    if (CATransform3DIsIdentity(childTransform) &&
        CATransform3DIsIdentity(parentTransform)) {
        return CGRectOffset(rect, position.x - anchor.x, position.y - anchor.y);
    }
    CGRect parentBounds = parent ? [parent bounds] : CGRectZero;
    CGPoint parentAnchorPoint = parent ? [parent anchorPoint] : CGPointZero;
    CGFloat parentAnchorX = parentAnchorPoint.x * parentBounds.size.width;
    CGFloat parentAnchorY = parentAnchorPoint.y * parentBounds.size.height;
    CGPoint corners[4] = {
        CGPointMake(CGRectGetMinX(rect), CGRectGetMinY(rect)),
        CGPointMake(CGRectGetMaxX(rect), CGRectGetMinY(rect)),
        CGPointMake(CGRectGetMinX(rect), CGRectGetMaxY(rect)),
        CGPointMake(CGRectGetMaxX(rect), CGRectGetMaxY(rect)),
    };
    CGFloat minX = 0.0, minY = 0.0, maxX = 0.0, maxY = 0.0;
    for (int i = 0; i < 4; i++) {
        CGPoint p = corners[i];
        p.x -= anchor.x;
        p.y -= anchor.y;
        p = eden_layer_apply_transform(childTransform, p);
        p.x += position.x;
        p.y += position.y;
        if (parent != nil && !CATransform3DIsIdentity(parentTransform)) {
            p.x -= parentAnchorX;
            p.y -= parentAnchorY;
            p = eden_layer_apply_transform(parentTransform, p);
            p.x += parentAnchorX;
            p.y += parentAnchorY;
        }
        if (i == 0) {
            minX = maxX = p.x;
            minY = maxY = p.y;
        } else {
            if (p.x < minX)
                minX = p.x;
            if (p.x > maxX)
                maxX = p.x;
            if (p.y < minY)
                minY = p.y;
            if (p.y > maxY)
                maxY = p.y;
        }
    }
    return CGRectMake(minX, minY, maxX - minX, maxY - minY);
}

/* Layer contents are rendered by AppKit's NSView into the window backing
 * store.  NSView links its layer to itself without retaining; walk up from
 * the changed layer to the nearest view and mark only the changed area. */
static void eden_layer_mark_host_dirty(CALayer *layer, CGRect rect) {
    CALayer *cursor = [layer retain];
    while (cursor != nil) {
        id view = objc_getAssociatedObject(cursor, &kEdenLayerHostViewKey);
        if (view != nil) {
            ((void (*)(id, SEL, CGRect))objc_msgSend)(
                view, sel_registerName("setNeedsDisplayInRect:"), rect);
            [cursor release];
            return;
        }
        CALayer *parent = [cursor _edenRetainedSuperlayer];
        if (parent == nil) {
            [cursor release];
            break;
        }
        rect = eden_layer_rect_to_parent(cursor, parent, rect);
        [cursor release];
        cursor = parent;
    }
}

static NSValue *eden_layer_rect_value(CGRect rect) {
    return [NSValue valueWithBytes:&rect objCType:@encode(CGRect)];
}

typedef struct {
    CALayer *layer;
    CGRect rect;
} EdenPendingLayerRedraw;

static pthread_mutex_t sEdenRedrawLock = PTHREAD_MUTEX_INITIALIZER;
static EdenPendingLayerRedraw *sEdenRedrawQueue = NULL;
static size_t sEdenRedrawCount = 0;
static size_t sEdenRedrawCap = 0;
static BOOL sEdenRedrawScheduled = NO;

static void eden_layer_drain_host_redraws(void) {
    EdenPendingLayerRedraw *items = NULL;
    size_t count = 0;
    pthread_mutex_lock(&sEdenRedrawLock);
    items = sEdenRedrawQueue;
    count = sEdenRedrawCount;
    sEdenRedrawQueue = NULL;
    sEdenRedrawCount = 0;
    sEdenRedrawCap = 0;
    sEdenRedrawScheduled = NO;
    pthread_mutex_unlock(&sEdenRedrawLock);

    for (size_t i = 0; i < count; i++) {
        eden_layer_mark_host_dirty(items[i].layer, items[i].rect);
        [items[i].layer release];
    }
    free(items);
}

static void eden_layer_request_host_redraw(CALayer *layer, CGRect rect) {
    if (layer == nil)
        return;
    if ([NSThread isMainThread]) {
        eden_layer_mark_host_dirty(layer, rect);
        return;
    }
    BOOL needSchedule = NO;
    pthread_mutex_lock(&sEdenRedrawLock);
    BOOL merged = NO;
    for (size_t i = 0; i < sEdenRedrawCount; i++) {
        if (sEdenRedrawQueue[i].layer == layer) {
            sEdenRedrawQueue[i].rect = CGRectUnion(sEdenRedrawQueue[i].rect, rect);
            merged = YES;
            break;
        }
    }
    if (!merged) {
        if (sEdenRedrawCount == sEdenRedrawCap) {
            size_t newCap = sEdenRedrawCap ? sEdenRedrawCap * 2 : 32;
            EdenPendingLayerRedraw *nq = (EdenPendingLayerRedraw *)realloc(
                sEdenRedrawQueue, newCap * sizeof(EdenPendingLayerRedraw));
            if (nq != NULL) {
                sEdenRedrawQueue = nq;
                sEdenRedrawCap = newCap;
            }
        }
        if (sEdenRedrawCount < sEdenRedrawCap) {
            sEdenRedrawQueue[sEdenRedrawCount].layer = [layer retain];
            sEdenRedrawQueue[sEdenRedrawCount].rect = rect;
            sEdenRedrawCount++;
        }
    }
    if (!sEdenRedrawScheduled && sEdenRedrawCount > 0) {
        sEdenRedrawScheduled = YES;
        needSchedule = YES;
    }
    pthread_mutex_unlock(&sEdenRedrawLock);

    if (needSchedule) {
        CFRunLoopRef mainRL = CFRunLoopGetMain();
        if (mainRL != NULL) {
            CFRunLoopPerformBlock(mainRL, kCFRunLoopCommonModes, ^{
                eden_layer_drain_host_redraws();
            });
            CFRunLoopWakeUp(mainRL);
        } else {
            eden_layer_drain_host_redraws();
        }
    }
}

@implementation CALayer (EdenLayerDisplayPrivate)
- (void)_edenSetHostView:(id)view {
    objc_setAssociatedObject(self, &kEdenLayerHostViewKey, view, OBJC_ASSOCIATION_ASSIGN);
}
- (id)_edenHostView {
    return objc_getAssociatedObject(self, &kEdenLayerHostViewKey);
}
- (CALayer *)_edenRetainedSuperlayer {
    return objc_loadWeakRetained((id *)&_superlayer);
}
- (void)_edenMarkHostDirtyOnMain:(NSValue *)rectValue {
    CGRect rect = self->_bounds;
    if (rectValue != nil)
        [rectValue getValue:&rect];
    eden_layer_mark_host_dirty(self, rect);
}
- (void)_edenDisplayScheduled {
    objc_setAssociatedObject(self, &kEdenLayerDisplayPendingKey, nil,
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    NSValue *rectValue = objc_getAssociatedObject(self, &kEdenLayerPendingDirtyRectKey);
    CGRect rect = self->_bounds;
    if (rectValue != nil) {
        [rectValue getValue:&rect];
        objc_setAssociatedObject(self, &kEdenLayerPendingDirtyRectKey, nil,
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    [self displayIfNeeded];
    eden_layer_mark_host_dirty(self, rect);
}
- (void)_edenScheduleDisplayOnMain:(NSValue *)rectValue {
    CGRect rect = self->_bounds;
    if (rectValue != nil)
        [rectValue getValue:&rect];
    [self _edenScheduleDisplayWithRect:rect];
}
- (void)_edenScheduleDisplayWithRect:(CGRect)rect {
    if (objc_getAssociatedObject(self, &kEdenLayerDisplayPendingKey) != nil) {
        NSValue *existing = objc_getAssociatedObject(self, &kEdenLayerPendingDirtyRectKey);
        if (existing != nil) {
            CGRect oldRect;
            [existing getValue:&oldRect];
            CGRect unionRect = CGRectUnion(oldRect, rect);
            objc_setAssociatedObject(self, &kEdenLayerPendingDirtyRectKey,
                                     eden_layer_rect_value(unionRect),
                                     OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        }
        return;
    }
    objc_setAssociatedObject(self, &kEdenLayerDisplayPendingKey,
                             [NSNumber numberWithBool:YES],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kEdenLayerPendingDirtyRectKey,
                             eden_layer_rect_value(rect),
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    CALayer *layer = self;
    CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopCommonModes, ^{
        [layer _edenDisplayScheduled];
    });
    CFRunLoopWakeUp(CFRunLoopGetMain());
}
@end

static void eden_layer_schedule_display(CALayer *layer, CGRect rect) {
    if ([NSThread isMainThread]) {
        [layer _edenScheduleDisplayWithRect:rect];
    } else {
        CALayer *retained = [layer retain];
        CFRunLoopRef mainRL = CFRunLoopGetMain();
        if (mainRL != NULL) {
            CFRunLoopPerformBlock(mainRL, kCFRunLoopCommonModes, ^{
                [retained _edenScheduleDisplayWithRect:rect];
                [retained release];
            });
            CFRunLoopWakeUp(mainRL);
        } else {
            [retained release];
        }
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
   NSArray *snapshot = nil;
   @synchronized(self) {
    snapshot = [_sublayers retain];
   }
   [snapshot makeObjectsPerformSelector:@selector(_setContext:) withObject:context];
   [snapshot release];
}

-(CALayer *)superlayer {
   return [objc_loadWeakRetained((id *)&_superlayer) autorelease];
}

-(NSArray *)sublayers {
   NSArray *snapshot = nil;
   @synchronized(self) {
    snapshot = [_sublayers retain];
   }
   return [snapshot autorelease];
}

-(void)setSublayers:(NSArray *)sublayers {
   NSArray *newSublayers = [sublayers copy];
   NSArray *oldSublayers = nil;
   @synchronized(self) {
    oldSublayers = _sublayers;
    _sublayers = newSublayers;
   }
   for (CALayer *old in oldSublayers)
    if ([newSublayers indexOfObjectIdenticalTo:old] == NSNotFound)
     [old _setSuperLayer:nil];
   [oldSublayers release];
   [newSublayers makeObjectsPerformSelector:@selector(_setSuperLayer:) withObject:self];
   [newSublayers makeObjectsPerformSelector:@selector(_setContext:) withObject:_context];
   eden_layer_request_host_redraw(self, _bounds);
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
   CGPoint oldPos = _position;
   CAAnimation *animation=[self animationForKey:@"position"];

   if(animation==nil && ![CATransaction disableActions]){
    id action=[self actionForKey:@"position"];

    if(action!=nil)
     [self addAnimation:action forKey:@"position"];
   }

   if (!CGPointEqualToPoint(oldPos, value)) {
    eden_layer_request_host_redraw(self, _bounds);
    _position=value;
    eden_layer_request_host_redraw(self, _bounds);
   } else {
    _position=value;
   }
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

   if (!CGRectEqualToRect(oldBounds, value)) {
    eden_layer_request_host_redraw(self, oldBounds);
    _bounds=value;
    if (_needsDisplayOnBoundsChange)
     [self setNeedsDisplay];
    [self setNeedsLayout];
    eden_layer_request_host_redraw(self, value);
   } else {
    _bounds=value;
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
   id c = nil;
   @synchronized(self) {
      c = [_contents retain];
   }
   return [c autorelease];
}

-(void)setContents:(id)value {
   id oldContents = nil;
   BOOL changed = NO;
   value = [value retain];
   @synchronized(self) {
      changed = (_contents != value);
      oldContents = _contents;
      _contents = value;
   }
   [oldContents release];
   if(changed)
    eden_layer_request_host_redraw(self, _bounds);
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
   BOOL changed = !CATransform3DEqualToTransform(_transform, value);
   if (changed)
    eden_layer_request_host_redraw(self, _bounds);
   _transform=value;
   if (changed)
    eden_layer_request_host_redraw(self, _bounds);
}

-(CGAffineTransform)affineTransform {
   return CATransform3DGetAffineTransform(_transform);
}

-(void)setAffineTransform:(CGAffineTransform)m {
   [self setTransform:CATransform3DMakeAffineTransform(m)];
}

-(CATransform3D)sublayerTransform {
   return _sublayerTransform;
}

-(void)setSublayerTransform:(CATransform3D)value {
   BOOL changed = !CATransform3DEqualToTransform(_sublayerTransform, value);
   _sublayerTransform=value;
   if (changed)
    eden_layer_request_host_redraw(self, _bounds);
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
   for(CALayer *c=self;c!=nil;c=[c superlayer])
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
   for(CALayer *a=layer;a!=nil && common==nil;a=[a superlayer])
    for(CALayer *b=self;b!=nil;b=[b superlayer])
     if(a==b){ common=a; break; }
   if(common!=nil){
    CALayer *x=layer;
    while(x!=common){ t=[x _applyInverseTiming:t]; x=[x superlayer]; }
    NSMutableArray *path=[NSMutableArray array];
    for(CALayer *c=self;c!=common;c=[c superlayer])
     [path insertObject:c atIndex:0];
    for(CALayer *c in path)
     t=[c _applyTiming:t];
    return t;
   }
   for(CALayer *x=layer;x!=nil;x=[x superlayer])
    t=[x _applyInverseTiming:t];
   return [self _convertDown:t includeRoot:YES];
}

-(CFTimeInterval)convertTime:(CFTimeInterval)t toLayer:(CALayer *)layer {
   if(layer==nil){
    for(CALayer *x=self;x!=nil;x=[x superlayer]) t=[x _applyInverseTiming:t];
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
   objc_setAssociatedObject(self, &kEdenLayerHostViewKey, nil, OBJC_ASSOCIATION_ASSIGN);
   if (_backgroundColor != NULL)
      CGColorRelease(_backgroundColor);
   if (_borderColor != NULL)
      CGColorRelease(_borderColor);
   [_contents release];
   [_contentsGravity release];
   [_name release];
   for (CALayer *child in _sublayers) {
      CALayer *childSuper = objc_loadWeakRetained((id *)&child->_superlayer);
      if (childSuper == self)
         objc_storeWeak((id *)&child->_superlayer, nil);
      [childSuper release];
   }
   [_sublayers release];
   [_animations release];
   [_minificationFilter release];
   [_magnificationFilter release];
   [_fillMode release];
   objc_destroyWeak((id *)&_superlayer);
   [super dealloc];
}

-(void)_setSuperLayer:(CALayer *)parent {
   objc_storeWeak((id *)&_superlayer, parent);
}

-(void)_removeSublayer:(CALayer *)child {
   NSArray *current = nil;
   @synchronized(self) {
      current = [_sublayers retain];
   }
   if (current == nil)
      return;
   NSMutableArray *layers=[current mutableCopy];
   [current release];
   [layers removeObjectIdenticalTo:child];
   [self setSublayers:layers];
   [layers release];
}

-(void)addSublayer:(CALayer *)layer {
   if (layer == nil)
      return;
   CALayer *oldParent = objc_loadWeakRetained((id *)&layer->_superlayer);
   if (oldParent != nil && oldParent != self)
      [oldParent _removeSublayer:layer];
   [oldParent release];
   NSArray *current = nil;
   @synchronized(self) {
      current = [_sublayers retain];
   }
   if (current == nil)
      [self setSublayers:[NSArray arrayWithObject:layer]];
   else
      [self setSublayers:[current arrayByAddingObject:layer]];
   [current release];
}

-(void)insertSublayer:(CALayer *)layer atIndex:(unsigned)index {
   if (layer == nil)
      return;
   CALayer *oldParent = objc_loadWeakRetained((id *)&layer->_superlayer);
   if (oldParent != nil && oldParent != self)
      [oldParent _removeSublayer:layer];
   [oldParent release];
   NSArray *current = nil;
   @synchronized(self) {
      current = [_sublayers retain];
   }
   NSMutableArray *layers=current ? [current mutableCopy] : [[NSMutableArray alloc] init];
   [current release];

   if(index>[layers count])
    index=(unsigned)[layers count];
   [layers insertObject:layer atIndex:index];
   [self setSublayers:layers];
   [layers release];
}

-(void)insertSublayer:(CALayer *)layer above:(CALayer *)sibling {
   NSArray *current = nil;
   @synchronized(self) {
      current = [_sublayers retain];
   }
   NSUInteger index=[current indexOfObjectIdenticalTo:sibling];
   [current release];

   if(index==NSNotFound)
    [self addSublayer:layer];
   else
    [self insertSublayer:layer atIndex:(unsigned)(index+1)];
}

-(void)insertSublayer:(CALayer *)layer below:(CALayer *)sibling {
   NSArray *current = nil;
   @synchronized(self) {
      current = [_sublayers retain];
   }
   NSUInteger index=[current indexOfObjectIdenticalTo:sibling];
   [current release];

   if(index==NSNotFound)
    [self addSublayer:layer];
   else
    [self insertSublayer:layer atIndex:(unsigned)index];
}

-(void)replaceSublayer:(CALayer *)layer with:(CALayer *)other {
   if (layer == nil || other == nil)
      return;
   NSArray *current = nil;
   @synchronized(self) {
      current = [_sublayers retain];
   }
   if (current == nil)
      return;
   NSUInteger index=[current indexOfObjectIdenticalTo:layer];
   if (index == NSNotFound) {
      [current release];
      return;
   }
   NSMutableArray *layers=[current mutableCopy];
   [current release];
   [layers replaceObjectAtIndex:index withObject:other];

   [self setSublayers:layers];
   [layers release];

   [layer _setSuperLayer:nil];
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

static void eden_draw_image_for_layer(CALayer *self, CGContextRef context, CGRect rect, CGImageRef img) {
   if ([self contentsAreFlipped]) {
      CGContextSaveGState(context);
      CGContextTranslateCTM(context, 0.0, rect.origin.y * 2.0 + rect.size.height);
      CGContextScaleCTM(context, 1.0, -1.0);
      CGContextDrawImage(context, rect, img);
      CGContextRestoreGState(context);
   } else {
      CGContextDrawImage(context, rect, img);
   }
}

-(BOOL)contentsAreFlipped {
   BOOL flipped = NO;
   CALayer *cur = [self retain];
   while (cur != nil) {
      if ([cur isGeometryFlipped])
         flipped = !flipped;
      CALayer *parent = [[cur superlayer] retain];
      [cur release];
      cur = parent;
   }
   return flipped;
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

   id contents = nil;
   @synchronized(self) {
      contents = [_contents retain];
   }
   if (contents != nil) {
      Class o2ImgCls = NSClassFromString(@"O2Image");
      CFTypeID (*cgImageTypeID)(void) =
         (CFTypeID (*)(void))dlsym(RTLD_DEFAULT, "CGImageGetTypeID");
      if (o2ImgCls != Nil && [contents isKindOfClass:o2ImgCls]) {
         eden_draw_image_for_layer(self, context, _bounds, (CGImageRef)contents);
      } else if (cgImageTypeID != NULL &&
                 CFGetTypeID((CFTypeRef)contents) == cgImageTypeID()) {
         eden_draw_image_for_layer(self, context, _bounds, (CGImageRef)contents);
      } else if (CFGetTypeID((CFTypeRef)contents) == IOSurfaceGetTypeID()) {
         IOSurfaceRef surf = (IOSurfaceRef)contents;
         if (IOSurfaceLock(surf, kIOSurfaceLockReadOnly, NULL) == KERN_SUCCESS) {
            size_t sw = IOSurfaceGetWidth(surf);
            size_t sh = IOSurfaceGetHeight(surf);
            OSType pf = IOSurfaceGetPixelFormat(surf);
            if ((pf == '420v' || pf == '420f') && sw > 0 && sh > 0 &&
                IOSurfaceGetPlaneCount(surf) >= 2) {
               const uint8_t *yBase = (const uint8_t *)IOSurfaceGetBaseAddressOfPlane(surf, 0);
               const uint8_t *uvBase = (const uint8_t *)IOSurfaceGetBaseAddressOfPlane(surf, 1);
               size_t yBpr = IOSurfaceGetBytesPerRowOfPlane(surf, 0);
               size_t uvBpr = IOSurfaceGetBytesPerRowOfPlane(surf, 1);
               size_t uvRowMin = ((sw + 1) / 2) * 2;
               if (yBase != NULL && uvBase != NULL && yBpr >= sw && uvBpr >= uvRowMin &&
                   sw <= (SIZE_MAX / 4) / sh) {
                  size_t bgraBpr = sw * 4;
                  size_t totalBytes = bgraBpr * sh;
                  uint8_t *bgra = (uint8_t *)malloc(totalBytes);
                  if (bgra != NULL) {
                     int fullRange = (pf == '420f');
                     int bt709 = (sw >= 1280 || sh >= 720);
                     for (size_t y = 0; y < sh; y++) {
                        const uint8_t *yRow = yBase + y * yBpr;
                        const uint8_t *uvRow = uvBase + (y >> 1) * uvBpr;
                        uint8_t *dst = bgra + y * bgraBpr;
                        for (size_t x = 0; x < sw; x++) {
                           int Y = (int)yRow[x];
                           size_t uvOff = (x >> 1) * 2;
                           int Cb = (int)uvRow[uvOff] - 128;
                           int Cr = (int)uvRow[uvOff + 1] - 128;
                           int r, g, b;
                           if (fullRange) {
                              if (bt709) {
                                 r = Y + ((403 * Cr + 128) >> 8);
                                 g = Y - ((48 * Cb + 120 * Cr + 128) >> 8);
                                 b = Y + ((475 * Cb + 128) >> 8);
                              } else {
                                 r = Y + ((359 * Cr + 128) >> 8);
                                 g = Y - ((88 * Cb + 183 * Cr + 128) >> 8);
                                 b = Y + ((454 * Cb + 128) >> 8);
                              }
                           } else {
                              int C = Y - 16;
                              if (C < 0) C = 0;
                              int cy = 298 * C;
                              if (bt709) {
                                 r = (cy + 459 * Cr + 128) >> 8;
                                 g = (cy - 55 * Cb - 136 * Cr + 128) >> 8;
                                 b = (cy + 541 * Cb + 128) >> 8;
                              } else {
                                 r = (cy + 409 * Cr + 128) >> 8;
                                 g = (cy - 100 * Cb - 208 * Cr + 128) >> 8;
                                 b = (cy + 516 * Cb + 128) >> 8;
                              }
                           }
                           if (r < 0) r = 0; else if (r > 255) r = 255;
                           if (g < 0) g = 0; else if (g > 255) g = 255;
                           if (b < 0) b = 0; else if (b > 255) b = 255;
                           dst[x * 4 + 0] = (uint8_t)b;
                           dst[x * 4 + 1] = (uint8_t)g;
                           dst[x * 4 + 2] = (uint8_t)r;
                           dst[x * 4 + 3] = 255;
                        }
                     }
                     CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, bgra, totalBytes, NULL);
                     if (prov != NULL) {
                        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
                        CGImageRef img = CGImageCreate(
                           sw, sh, 8, 32, bgraBpr, cs,
                           kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst,
                           prov, NULL, false, kCGRenderingIntentDefault);
                        CGColorSpaceRelease(cs);
                        CGDataProviderRelease(prov);
                        if (img != NULL) {
                           eden_draw_image_for_layer(self, context, _bounds, img);
                           CGImageRelease(img);
                        }
                     }
                     free(bgra);
                  }
               }
            } else {
               void *base = IOSurfaceGetBaseAddress(surf);
               size_t sbpr = IOSurfaceGetBytesPerRow(surf);
               if (base != NULL && sw > 0 && sh > 0 && sbpr >= sw * 4) {
                  CGDataProviderRef prov = CGDataProviderCreateWithData(NULL, base, sbpr * sh, NULL);
                  if (prov != NULL) {
                     CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
                     CGImageRef img = CGImageCreate(
                        sw, sh, 8, 32, sbpr, cs,
                        kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst,
                        prov, NULL, false, kCGRenderingIntentDefault);
                     CGColorSpaceRelease(cs);
                     CGDataProviderRelease(prov);
                     if (img != NULL) {
                        eden_draw_image_for_layer(self, context, _bounds, img);
                        CGImageRelease(img);
                     }
                  }
               }
            }
            IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
         }
      }
      [contents release];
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
   if ([child isGeometryFlipped]) {
      CGContextTranslateCTM(context, 0.0, child->_bounds.origin.y * 2.0 + child->_bounds.size.height);
      CGContextScaleCTM(context, 1.0, -1.0);
   }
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
   NSArray *snapshot = nil;
   @synchronized(self) {
      snapshot = [_sublayers retain];
   }
   NSUInteger childCount=[snapshot count];
   for (NSUInteger i=0;i<childCount;i++) {
      CALayer *child=[snapshot objectAtIndex:i];
      [self _renderSublayer:child inContext:context];
   }
   [snapshot release];
}

-(BOOL)needsDisplay {
   return _needsDisplay;
}

-(void)removeFromSuperlayer {
   CALayer *parent = objc_loadWeakRetained((id *)&_superlayer);
   if (parent != nil) {
      [parent _removeSublayer:self];
      [parent release];
   }
   objc_storeWeak((id *)&_superlayer, nil);
   [self _setContext:nil];
}

-(void)setNeedsDisplay {
   _needsDisplay=YES;
   eden_layer_schedule_display(self, _bounds);
}

-(void)setNeedsDisplayInRect:(CGRect)rect {
   _needsDisplay=YES;
   eden_layer_schedule_display(self, rect);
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
