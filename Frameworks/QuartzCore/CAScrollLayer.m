/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CAScrollLayer.h>
#import <Foundation/Foundation.h>

CAScrollLayerScrollMode const kCAScrollNone=@"none";
CAScrollLayerScrollMode const kCAScrollVertically=@"vertically";
CAScrollLayerScrollMode const kCAScrollHorizontally=@"horizontally";
CAScrollLayerScrollMode const kCAScrollBoth=@"both";

@implementation CAScrollLayer

-init {
   [super init];
   _scrollMode=[kCAScrollBoth copy];
   [self setMasksToBounds:YES];
   return self;
}

-(void)dealloc {
   [_scrollMode release];
   [super dealloc];
}

-(CAScrollLayerScrollMode)scrollMode {
   return _scrollMode;
}

-(void)setScrollMode:(CAScrollLayerScrollMode)value {
   value=[value copy];
   [_scrollMode release];
   _scrollMode=value;
}

-(void)scrollToPoint:(CGPoint)p {
   CGRect b=self.bounds;

   if([_scrollMode isEqualToString:kCAScrollNone])
    return;
   if([_scrollMode isEqualToString:kCAScrollHorizontally])
    b.origin.x=p.x;
   else if([_scrollMode isEqualToString:kCAScrollVertically])
    b.origin.y=p.y;
   else
    b.origin=p;
   self.bounds=b;
}

-(void)scrollToRect:(CGRect)r {
   CGPoint p=self.bounds.origin;

   if(r.origin.x<p.x)
    p.x=r.origin.x;
   else if(CGRectGetMaxX(r)>p.x+self.bounds.size.width)
    p.x=CGRectGetMaxX(r)-self.bounds.size.width;
   if(r.origin.y<p.y)
    p.y=r.origin.y;
   else if(CGRectGetMaxY(r)>p.y+self.bounds.size.height)
    p.y=CGRectGetMaxY(r)-self.bounds.size.height;
   [self scrollToPoint:p];
}

@end

@implementation CALayer (CALayerScrolling)

-(CAScrollLayer *)_scrollAncestor {
   for(CALayer *l=[self superlayer];l!=nil;l=[l superlayer])
    if([l isKindOfClass:[CAScrollLayer class]])
     return (CAScrollLayer *)l;
   return nil;
}

-(CGPoint)_originInScrollLayer:(CAScrollLayer *)scroll {
   CGPoint origin=CGPointZero;

   for(CALayer *l=self;l!=nil && l!=scroll;l=[l superlayer]){
    CGRect frame=[l frame];
    origin.x+=frame.origin.x;
    origin.y+=frame.origin.y;
   }
   return origin;
}

-(void)scrollPoint:(CGPoint)p {
   CAScrollLayer *scroll=[self _scrollAncestor];

   if(scroll==nil)
    return;
   CGPoint origin=[self _originInScrollLayer:scroll];
   [scroll scrollToPoint:CGPointMake(p.x+origin.x,p.y+origin.y)];
}

-(void)scrollRectToVisible:(CGRect)r {
   CAScrollLayer *scroll=[self _scrollAncestor];

   if(scroll==nil)
    return;
   CGPoint origin=[self _originInScrollLayer:scroll];
   [scroll scrollToRect:CGRectOffset(r,origin.x,origin.y)];
}

-(CGRect)visibleRect {
   CAScrollLayer *scroll=[self _scrollAncestor];

   if(scroll==nil)
    return [self bounds];
   CGPoint origin=[self _originInScrollLayer:scroll];
   CGRect visible=[scroll bounds];
   CGRect frame=[self frame];
   CGRect inScroll=CGRectOffset(frame,origin.x,origin.y);
   CGRect intersection=CGRectIntersection(visible,inScroll);

   return CGRectOffset(intersection,-origin.x,-origin.y);
}

@end
