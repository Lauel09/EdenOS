/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

#import <QuartzCore/CABasicAnimation.h>
#import <CoreGraphics/CoreGraphics.h>

@interface CASpringAnimation : CABasicAnimation {
    CGFloat _mass;
    CGFloat _stiffness;
    CGFloat _damping;
    CGFloat _initialVelocity;
    BOOL _allowsOverdamping;
}

@property CGFloat mass;
@property CGFloat stiffness;
@property CGFloat damping;
@property CGFloat initialVelocity;
@property BOOL allowsOverdamping;
@property(readonly) CFTimeInterval settlingDuration;
@property(readonly) CFTimeInterval perceptualDuration;
@property(readonly) CGFloat bounce;

- (instancetype)initWithPerceptualDuration:(CFTimeInterval)perceptualDuration
                                    bounce:(CGFloat)bounce;

@end
