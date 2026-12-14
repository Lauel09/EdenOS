/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CAGradientLayer.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdlib.h>

CAGradientLayerType const kCAGradientLayerAxial=@"axial";
CAGradientLayerType const kCAGradientLayerRadial=@"radial";
CAGradientLayerType const kCAGradientLayerConic=@"conic";

@interface CALayer (F26Private)
- (void)_renderContentInContext:(CGContextRef)context;
@end

@implementation CAGradientLayer

-init {
   [super init];
   _colors=nil;
   _locations=nil;
   _startPoint=CGPointMake(0.5,0.0);
   _endPoint=CGPointMake(0.5,1.0);
   _type=[kCAGradientLayerAxial copy];
   return self;
}

-(void)dealloc {
   [_colors release];
   [_locations release];
   [_type release];
   [super dealloc];
}

-(NSArray *)colors {
   return _colors;
}

-(void)setColors:(NSArray *)value {
   value=[value copy];
   [_colors release];
   _colors=value;
}

-(NSArray *)locations {
   return _locations;
}

-(void)setLocations:(NSArray *)value {
   value=[value copy];
   [_locations release];
   _locations=value;
}

-(CGPoint)startPoint {
   return _startPoint;
}

-(void)setStartPoint:(CGPoint)value {
   _startPoint=value;
}

-(CGPoint)endPoint {
   return _endPoint;
}

-(void)setEndPoint:(CGPoint)value {
   _endPoint=value;
}

-(CAGradientLayerType)type {
   return _type;
}

-(void)setType:(CAGradientLayerType)value {
   value=[value copy];
   [_type release];
   _type=value;
}

-(BOOL)_validColors {
   for(id color in _colors)
    if(color==nil)
     return NO;
   return YES;
}

-(BOOL)_validLocations {
   if(_locations==nil)
    return YES;
   if([_locations count]!=[_colors count])
    return NO;
   CGFloat previous=-1;
   for(NSNumber *n in _locations){
    CGFloat v=[n doubleValue];
    if(v<0 || v>1 || v<previous)
     return NO;
    previous=v;
   }
   return YES;
}

-(void)_renderContentInContext:(CGContextRef)context {
   NSUInteger count=[_colors count];

   if(context==NULL || count<2 || ![self _validColors])
    return;
   if(![self _validLocations])
    return;

   CGFloat *locations=NULL;
   if(_locations!=nil){
    locations=(CGFloat *)malloc(sizeof(CGFloat)*count);
    if(locations==NULL)
     return;
    for(NSUInteger i=0;i<count;i++)
     locations[i]=[[_locations objectAtIndex:i] doubleValue];
   }
   CGColorSpaceRef space=CGColorSpaceCreateDeviceRGB();
   CGGradientRef gradient=CGGradientCreateWithColors(space,
      (CFArrayRef)_colors, locations);
   CGColorSpaceRelease(space);
   free(locations);
   if(gradient==NULL)
    return;

   CGRect b=_bounds;
   CGPoint start=CGPointMake(b.origin.x+_startPoint.x*b.size.width,
      b.origin.y+_startPoint.y*b.size.height);
   CGPoint end=CGPointMake(b.origin.x+_endPoint.x*b.size.width,
      b.origin.y+_endPoint.y*b.size.height);
   CGContextSaveGState(context);
   CGContextClipToRect(context,b);
   if([_type isEqualToString:kCAGradientLayerRadial]){
    CGFloat radius=hypot(end.x-start.x,end.y-start.y);
    CGContextDrawRadialGradient(context,gradient,start,0,end,radius,
       kCGGradientDrawsBeforeStartLocation|kCGGradientDrawsAfterEndLocation);
   } else if([_type isEqualToString:kCAGradientLayerConic]){
    static int warned=0;
    if(!warned){
     warned=1;
     fprintf(stderr,"[EDEN-UNIMPL] CAGradientLayer conic gradient drawn as axial\n");
    }
    CGContextDrawLinearGradient(context,gradient,start,end,
       kCGGradientDrawsBeforeStartLocation|kCGGradientDrawsAfterEndLocation);
   } else {
    CGContextDrawLinearGradient(context,gradient,start,end,
       kCGGradientDrawsBeforeStartLocation|kCGGradientDrawsAfterEndLocation);
   }
   CGContextRestoreGState(context);
   CGGradientRelease(gradient);
}

@end
