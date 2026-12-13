#import <QuartzCore/CALayer.h>
#import <QuartzCore/CAAnimation.h>
#import <QuartzCore/CALayerContext.h>
#import <QuartzCore/CATransaction.h>
#import <QuartzCore/CARemoteLayerServer.h>
#import <Foundation/NSDictionary.h>
#import <IOSurface/IOSurface.h>

NSString * const kCAFilterLinear=@"linear";
NSString * const kCAFilterNearest=@"nearest";
NSString * const kCAFilterTrilinear=@"trilinear";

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
   CAAnimation *animation=[self animationForKey:@"bounds"];
   
   if(animation==nil && ![CATransaction disableActions]){
    id action=[self actionForKey:@"bounds"];

    if(action!=nil)
     [self addAnimation:action forKey:@"bounds"];
   }
   
   _bounds=value;
}

-(CGRect)frame {
   CGRect result;
   
   result.size=_bounds.size;
   result.origin.x=_position.x-result.size.width*_anchorPoint.x;
   result.origin.y=_position.y-result.size.height*_anchorPoint.y;
   
   return result;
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
   value=[value retain];
   [_contents release];
   _contents=value;
}

-(CATransform3D)transform {
   return _transform;
}

-(void)setTransform:(CATransform3D)value {
   _transform=value;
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
   _backgroundColor=NULL;
   _hidden=NO;
   _cornerRadius=0.0;
   _masksToBounds=NO;
   _zPosition=0.0;
   _contentsScale=1.0;
   _name=nil;
   _remoteClientId=0;
   _transform=CATransform3DIdentity;
   _sublayerTransform=CATransform3DIdentity;
   _minificationFilter=kCAFilterLinear;
   _magnificationFilter=kCAFilterLinear;
   _animations=[[NSMutableDictionary alloc] init];
   return self;
}

-(void)dealloc {
   if (_backgroundColor != NULL)
      CGColorRelease(_backgroundColor);
   [_contents release];
   [_name release];
   [_sublayers release];
   [_animations release];
   [_minificationFilter release];
   [_magnificationFilter release];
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
}

-(void)drawInContext:(CGContextRef)context {
   if([_delegate respondsToSelector:@selector(drawLayer:inContext:)])
    [_delegate drawLayer:self inContext:context];
}

-(void)renderInContext:(CGContextRef)context {
   if (context == NULL || _hidden || _opacity <= 0.0f)
      return;

   CGContextSaveGState(context);
   if (_opacity < 1.0f)
      CGContextSetAlpha(context, _opacity);

   CGRect drawRect = CGRectMake(0, 0, _bounds.size.width, _bounds.size.height);
   if (_masksToBounds)
      CGContextClipToRect(context, drawRect);

   if (_backgroundColor != NULL) {
      CGContextSetFillColorWithColor(context, _backgroundColor);
      CGContextFillRect(context, drawRect);
   }

   if (_contents != nil) {
      Class o2ImgCls = NSClassFromString(@"O2Image");
      if (o2ImgCls != Nil && [_contents isKindOfClass:o2ImgCls]) {
         CGContextDrawImage(context, drawRect, (CGImageRef)_contents);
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
                        CGContextDrawImage(context, drawRect, img);
                        CGImageRelease(img);
                     }
                  }
               }
            }
            IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
         }
      }
   }

   NSUInteger count = [_sublayers count];
   if (count > 0) {
      /* Stable sort sublayers by zPosition */
      CALayer **ordered = malloc(count * sizeof(CALayer *));
      if (ordered != NULL) {
         for (NSUInteger i = 0; i < count; i++)
            ordered[i] = [_sublayers objectAtIndex:i];
         for (NSUInteger i = 1; i < count; i++) {
            CALayer *key = ordered[i];
            CGFloat kz = [key zPosition];
            NSInteger j = (NSInteger)i - 1;
            while (j >= 0 && [ordered[j] zPosition] > kz) {
               ordered[j + 1] = ordered[j];
               j--;
            }
            ordered[j + 1] = key;
         }
         for (NSUInteger i = 0; i < count; i++) {
            CALayer *child = ordered[i];
            CGRect cf = [child frame];
            CGContextSaveGState(context);
            CGContextTranslateCTM(context, cf.origin.x, cf.origin.y);
            [child renderInContext:context];
            CGContextRestoreGState(context);
         }
         free(ordered);
      }
   }

   CGContextRestoreGState(context);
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
}

-(void)setNeedsDisplayInRect:(CGRect)rect {
   _needsDisplay=YES;
}

-(void)addAnimation:(CAAnimation *)animation forKey:(NSString *)key {
   if(_context==nil)
    return;
    
   [_animations setObject:animation forKey:key];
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
   CABasicAnimation *basic=[CABasicAnimation animationWithKeyPath:key];
   
   [basic setFromValue:[self valueForKey:key]];
   
   return basic;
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
