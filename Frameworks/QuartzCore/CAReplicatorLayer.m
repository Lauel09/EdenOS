/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CAReplicatorLayer.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

@interface CALayer (F26ReplicatorPrivate)
- (void)_renderSublayersInContext:(CGContextRef)context;
@end

@implementation CAReplicatorLayer

-init {
   [super init];
   _instanceCount=1;
   _preservesDepth=NO;
   _instanceDelay=0.0;
   _instanceTransform=CATransform3DIdentity;
   _instanceColor=CGColorCreateGenericRGB(1,1,1,1);
   _instanceRedOffset=0.0;
   _instanceGreenOffset=0.0;
   _instanceBlueOffset=0.0;
   _instanceAlphaOffset=0.0;
   return self;
}

-(void)dealloc {
   if(_instanceColor!=NULL)
    CGColorRelease(_instanceColor);
   [super dealloc];
}

-(NSInteger)instanceCount {
   return _instanceCount;
}

-(void)setInstanceCount:(NSInteger)value {
   _instanceCount=value;
}

-(BOOL)preservesDepth {
   return _preservesDepth;
}

-(void)setPreservesDepth:(BOOL)value {
   _preservesDepth=value;
}

-(CFTimeInterval)instanceDelay {
   return _instanceDelay;
}

-(void)setInstanceDelay:(CFTimeInterval)value {
   _instanceDelay=value;
}

-(CATransform3D)instanceTransform {
   return _instanceTransform;
}

-(void)setInstanceTransform:(CATransform3D)value {
   _instanceTransform=value;
}

-(CGColorRef)instanceColor {
   return _instanceColor;
}

-(void)setInstanceColor:(CGColorRef)value {
   if(value!=NULL)
    CGColorRetain(value);
   if(_instanceColor!=NULL)
    CGColorRelease(_instanceColor);
   _instanceColor=value;
}

-(float)instanceRedOffset { return _instanceRedOffset; }
-(void)setInstanceRedOffset:(float)value { _instanceRedOffset=value; }
-(float)instanceGreenOffset { return _instanceGreenOffset; }
-(void)setInstanceGreenOffset:(float)value { _instanceGreenOffset=value; }
-(float)instanceBlueOffset { return _instanceBlueOffset; }
-(void)setInstanceBlueOffset:(float)value { _instanceBlueOffset=value; }
-(float)instanceAlphaOffset { return _instanceAlphaOffset; }
-(void)setInstanceAlphaOffset:(float)value { _instanceAlphaOffset=value; }

-(void)_renderSublayersInContext:(CGContextRef)context {
   NSInteger count=_instanceCount<1 ? 1 : _instanceCount;
   CGPoint center=CGPointMake(_bounds.origin.x+_bounds.size.width/2,
      _bounds.origin.y+_bounds.size.height/2);

   for(NSInteger i=0;i<count;i++){
    CGContextSaveGState(context);
    if(i>0){
     CGContextTranslateCTM(context,center.x,center.y);
     CATransform3D t=CATransform3DIdentity;
     for(NSInteger k=0;k<i;k++)
      t=CATransform3DConcat(t,_instanceTransform);
     CGContextConcatCTM(context,CATransform3DGetAffineTransform(t));
     CGContextTranslateCTM(context,-center.x,-center.y);
    }
    [super _renderSublayersInContext:context];
    CGContextRestoreGState(context);
   }
}

@end
