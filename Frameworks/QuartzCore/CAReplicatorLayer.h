/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CALayer.h>

@interface CAReplicatorLayer : CALayer {
    NSInteger _instanceCount;
    BOOL _preservesDepth;
    CFTimeInterval _instanceDelay;
    CATransform3D _instanceTransform;
    CGColorRef _instanceColor;
    float _instanceRedOffset;
    float _instanceGreenOffset;
    float _instanceBlueOffset;
    float _instanceAlphaOffset;
}

@property NSInteger instanceCount;
@property BOOL preservesDepth;
@property CFTimeInterval instanceDelay;
@property CATransform3D instanceTransform;
@property CGColorRef instanceColor;
@property float instanceRedOffset;
@property float instanceGreenOffset;
@property float instanceBlueOffset;
@property float instanceAlphaOffset;

@end
