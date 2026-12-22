/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

#import <Foundation/Foundation.h>
#import <QuartzCore/CALayer.h>
#import <QuartzCore/CAMediaTiming.h>

@interface CAEmitterCell : NSObject <NSCopying, CAMediaTiming> {
    NSString *_name;
    BOOL _enabled;
    float _birthRate;
    float _lifetime;
    float _lifetimeRange;
    CGFloat _emissionLatitude;
    CGFloat _emissionLongitude;
    CGFloat _emissionRange;
    CGFloat _velocity;
    CGFloat _velocityRange;
    CGFloat _xAcceleration;
    CGFloat _yAcceleration;
    CGFloat _zAcceleration;
    CGFloat _scale;
    CGFloat _scaleRange;
    CGFloat _scaleSpeed;
    CGFloat _spin;
    CGFloat _spinRange;
    CGColorRef _color;
    float _redRange;
    float _greenRange;
    float _blueRange;
    float _alphaRange;
    float _redSpeed;
    float _greenSpeed;
    float _blueSpeed;
    float _alphaSpeed;
    id _contents;
    CGRect _contentsRect;
    CGFloat _contentsScale;
    NSString *_minificationFilter;
    NSString *_magnificationFilter;
    float _minificationFilterBias;
    NSArray *_emitterCells;
    NSDictionary *_style;
    BOOL _autoreverses;
    CFTimeInterval _beginTime;
    CFTimeInterval _duration;
    NSString *_fillMode;
    float _repeatCount;
    CFTimeInterval _repeatDuration;
    float _speed;
    CFTimeInterval _timeOffset;
}

+ (instancetype)emitterCell;
+ (id)defaultValueForKey:(NSString *)key;
- (BOOL)shouldArchiveValueForKey:(NSString *)key;

@property(copy) NSString *name;
@property(getter=isEnabled) BOOL enabled;
@property float birthRate;
@property float lifetime;
@property float lifetimeRange;
@property CGFloat emissionLatitude;
@property CGFloat emissionLongitude;
@property CGFloat emissionRange;
@property CGFloat velocity;
@property CGFloat velocityRange;
@property CGFloat xAcceleration;
@property CGFloat yAcceleration;
@property CGFloat zAcceleration;
@property CGFloat scale;
@property CGFloat scaleRange;
@property CGFloat scaleSpeed;
@property CGFloat spin;
@property CGFloat spinRange;
@property CGColorRef color;
@property float redRange;
@property float greenRange;
@property float blueRange;
@property float alphaRange;
@property float redSpeed;
@property float greenSpeed;
@property float blueSpeed;
@property float alphaSpeed;
@property(retain) id contents;
@property CGRect contentsRect;
@property CGFloat contentsScale;
@property(copy) NSString *minificationFilter;
@property(copy) NSString *magnificationFilter;
@property float minificationFilterBias;
@property(copy) NSArray *emitterCells;
@property(copy) NSDictionary *style;

@end
