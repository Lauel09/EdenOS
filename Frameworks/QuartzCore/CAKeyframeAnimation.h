/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#import <QuartzCore/CAPropertyAnimation.h>
#import <CoreGraphics/CGPath.h>

typedef NSString * CAAnimationCalculationMode;
typedef NSString * CAAnimationRotationMode;

CA_EXPORT CAAnimationCalculationMode const kCAAnimationLinear;
CA_EXPORT CAAnimationCalculationMode const kCAAnimationDiscrete;
CA_EXPORT CAAnimationCalculationMode const kCAAnimationPaced;
CA_EXPORT CAAnimationCalculationMode const kCAAnimationCubic;
CA_EXPORT CAAnimationCalculationMode const kCAAnimationCubicPaced;

CA_EXPORT CAAnimationRotationMode const kCAAnimationRotateAuto;
CA_EXPORT CAAnimationRotationMode const kCAAnimationRotateAutoReverse;

@interface CAKeyframeAnimation : CAPropertyAnimation {
    NSArray *_values;
    CGPathRef _path;
    NSArray *_keyTimes;
    NSArray *_timingFunctions;
    CAAnimationCalculationMode _calculationMode;
    NSArray *_tensionValues;
    NSArray *_continuityValues;
    NSArray *_biasValues;
    CAAnimationRotationMode _rotationMode;
}

@property(copy) NSArray *values;
@property CGPathRef path;
@property(copy) NSArray *keyTimes;
@property(copy) NSArray *timingFunctions;
@property(copy) CAAnimationCalculationMode calculationMode;
@property(copy) NSArray *tensionValues;
@property(copy) NSArray *continuityValues;
@property(copy) NSArray *biasValues;
@property(copy) CAAnimationRotationMode rotationMode;

@end
