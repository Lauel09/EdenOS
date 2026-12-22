/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CAEmitterCell.h>
#include <math.h>

@implementation CAEmitterCell

+ (instancetype)emitterCell {
    return [[[self alloc] init] autorelease];
}

+ (id)defaultValueForKey:(NSString *)key {
    if ([key isEqualToString:@"enabled"]) {
        return [NSNumber numberWithBool:YES];
    }
    if ([key isEqualToString:@"scale"] || [key isEqualToString:@"contentsScale"] ||
        [key isEqualToString:@"speed"]) {
        return [NSNumber numberWithDouble:1.0];
    }
    if ([key isEqualToString:@"duration"]) {
        return [NSNumber numberWithDouble:INFINITY];
    }
    if ([key isEqualToString:@"fillMode"]) {
        return kCAFillModeRemoved;
    }
    if ([key isEqualToString:@"minificationFilter"] ||
        [key isEqualToString:@"magnificationFilter"]) {
        return kCAFilterLinear;
    }
    if ([key isEqualToString:@"contentsRect"]) {
        CGRect r = CGRectMake(0.0, 0.0, 1.0, 1.0);
        return [NSValue valueWithBytes:&r objCType:@encode(CGRect)];
    }
    return nil;
}

- (BOOL)shouldArchiveValueForKey:(NSString *)key {
    (void)key;
    return YES;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _enabled = YES;
        _scale = 1.0;
        _color = CGColorCreateGenericRGB(1.0, 1.0, 1.0, 1.0);
        _contentsRect = CGRectMake(0.0, 0.0, 1.0, 1.0);
        _contentsScale = 1.0;
        _minificationFilter = [kCAFilterLinear copy];
        _magnificationFilter = [kCAFilterLinear copy];
        _duration = INFINITY;
        _speed = 1.0f;
        _fillMode = [kCAFillModeRemoved copy];
    }
    return self;
}

- (void)dealloc {
    [_name release];
    if (_color != NULL) {
        CGColorRelease(_color);
    }
    [_contents release];
    [_minificationFilter release];
    [_magnificationFilter release];
    [_emitterCells release];
    [_style release];
    [_fillMode release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    CAEmitterCell *copy = [[[self class] allocWithZone:zone] init];
    if (copy != nil) {
        copy.name = _name;
        copy->_enabled = _enabled;
        copy->_birthRate = _birthRate;
        copy->_lifetime = _lifetime;
        copy->_lifetimeRange = _lifetimeRange;
        copy->_emissionLatitude = _emissionLatitude;
        copy->_emissionLongitude = _emissionLongitude;
        copy->_emissionRange = _emissionRange;
        copy->_velocity = _velocity;
        copy->_velocityRange = _velocityRange;
        copy->_xAcceleration = _xAcceleration;
        copy->_yAcceleration = _yAcceleration;
        copy->_zAcceleration = _zAcceleration;
        copy->_scale = _scale;
        copy->_scaleRange = _scaleRange;
        copy->_scaleSpeed = _scaleSpeed;
        copy->_spin = _spin;
        copy->_spinRange = _spinRange;
        copy.color = _color;
        copy->_redRange = _redRange;
        copy->_greenRange = _greenRange;
        copy->_blueRange = _blueRange;
        copy->_alphaRange = _alphaRange;
        copy->_redSpeed = _redSpeed;
        copy->_greenSpeed = _greenSpeed;
        copy->_blueSpeed = _blueSpeed;
        copy->_alphaSpeed = _alphaSpeed;
        copy.contents = _contents;
        copy->_contentsRect = _contentsRect;
        copy->_contentsScale = _contentsScale;
        copy.minificationFilter = _minificationFilter;
        copy.magnificationFilter = _magnificationFilter;
        copy->_minificationFilterBias = _minificationFilterBias;
        copy.emitterCells = _emitterCells;
        copy.style = _style;
        copy->_autoreverses = _autoreverses;
        copy->_beginTime = _beginTime;
        copy->_duration = _duration;
        copy.fillMode = _fillMode;
        copy->_repeatCount = _repeatCount;
        copy->_repeatDuration = _repeatDuration;
        copy->_speed = _speed;
        copy->_timeOffset = _timeOffset;
    }
    return copy;
}

- (NSString *)name { return _name; }
- (void)setName:(NSString *)name {
    NSString *copied = [name copy];
    [_name release];
    _name = copied;
}

- (BOOL)isEnabled { return _enabled; }
- (void)setEnabled:(BOOL)enabled { _enabled = enabled; }

- (float)birthRate { return _birthRate; }
- (void)setBirthRate:(float)birthRate { _birthRate = birthRate; }

- (float)lifetime { return _lifetime; }
- (void)setLifetime:(float)lifetime { _lifetime = lifetime; }

- (float)lifetimeRange { return _lifetimeRange; }
- (void)setLifetimeRange:(float)lifetimeRange { _lifetimeRange = lifetimeRange; }

- (CGFloat)emissionLatitude { return _emissionLatitude; }
- (void)setEmissionLatitude:(CGFloat)v { _emissionLatitude = v; }

- (CGFloat)emissionLongitude { return _emissionLongitude; }
- (void)setEmissionLongitude:(CGFloat)v { _emissionLongitude = v; }

- (CGFloat)emissionRange { return _emissionRange; }
- (void)setEmissionRange:(CGFloat)v { _emissionRange = v; }

- (CGFloat)velocity { return _velocity; }
- (void)setVelocity:(CGFloat)v { _velocity = v; }

- (CGFloat)velocityRange { return _velocityRange; }
- (void)setVelocityRange:(CGFloat)v { _velocityRange = v; }

- (CGFloat)xAcceleration { return _xAcceleration; }
- (void)setXAcceleration:(CGFloat)v { _xAcceleration = v; }

- (CGFloat)yAcceleration { return _yAcceleration; }
- (void)setYAcceleration:(CGFloat)v { _yAcceleration = v; }

- (CGFloat)zAcceleration { return _zAcceleration; }
- (void)setZAcceleration:(CGFloat)v { _zAcceleration = v; }

- (CGFloat)scale { return _scale; }
- (void)setScale:(CGFloat)v { _scale = v; }

- (CGFloat)scaleRange { return _scaleRange; }
- (void)setScaleRange:(CGFloat)v { _scaleRange = v; }

- (CGFloat)scaleSpeed { return _scaleSpeed; }
- (void)setScaleSpeed:(CGFloat)v { _scaleSpeed = v; }

- (CGFloat)spin { return _spin; }
- (void)setSpin:(CGFloat)v { _spin = v; }

- (CGFloat)spinRange { return _spinRange; }
- (void)setSpinRange:(CGFloat)v { _spinRange = v; }

- (CGColorRef)color { return _color; }
- (void)setColor:(CGColorRef)color {
    if (color != NULL) {
        CGColorRetain(color);
    }
    if (_color != NULL) {
        CGColorRelease(_color);
    }
    _color = color;
}

- (float)redRange { return _redRange; }
- (void)setRedRange:(float)v { _redRange = v; }
- (float)greenRange { return _greenRange; }
- (void)setGreenRange:(float)v { _greenRange = v; }
- (float)blueRange { return _blueRange; }
- (void)setBlueRange:(float)v { _blueRange = v; }
- (float)alphaRange { return _alphaRange; }
- (void)setAlphaRange:(float)v { _alphaRange = v; }

- (float)redSpeed { return _redSpeed; }
- (void)setRedSpeed:(float)v { _redSpeed = v; }
- (float)greenSpeed { return _greenSpeed; }
- (void)setGreenSpeed:(float)v { _greenSpeed = v; }
- (float)blueSpeed { return _blueSpeed; }
- (void)setBlueSpeed:(float)v { _blueSpeed = v; }
- (float)alphaSpeed { return _alphaSpeed; }
- (void)setAlphaSpeed:(float)v { _alphaSpeed = v; }

- (id)contents { return _contents; }
- (void)setContents:(id)contents {
    [contents retain];
    [_contents release];
    _contents = contents;
}

- (CGRect)contentsRect { return _contentsRect; }
- (void)setContentsRect:(CGRect)contentsRect { _contentsRect = contentsRect; }

- (CGFloat)contentsScale { return _contentsScale; }
- (void)setContentsScale:(CGFloat)contentsScale { _contentsScale = contentsScale; }

- (NSString *)minificationFilter { return _minificationFilter; }
- (void)setMinificationFilter:(NSString *)v {
    NSString *copied = [v copy];
    [_minificationFilter release];
    _minificationFilter = copied;
}

- (NSString *)magnificationFilter { return _magnificationFilter; }
- (void)setMagnificationFilter:(NSString *)v {
    NSString *copied = [v copy];
    [_magnificationFilter release];
    _magnificationFilter = copied;
}

- (float)minificationFilterBias { return _minificationFilterBias; }
- (void)setMinificationFilterBias:(float)v { _minificationFilterBias = v; }

- (NSArray *)emitterCells { return _emitterCells; }
- (void)setEmitterCells:(NSArray *)emitterCells {
    NSArray *copied = [emitterCells copy];
    [_emitterCells release];
    _emitterCells = copied;
}

- (NSDictionary *)style { return _style; }
- (void)setStyle:(NSDictionary *)style {
    NSDictionary *copied = [style copy];
    [_style release];
    _style = copied;
}

- (BOOL)autoreverses { return _autoreverses; }
- (void)setAutoreverses:(BOOL)v { _autoreverses = v; }

- (CFTimeInterval)beginTime { return _beginTime; }
- (void)setBeginTime:(CFTimeInterval)v { _beginTime = v; }

- (CFTimeInterval)duration { return _duration; }
- (void)setDuration:(CFTimeInterval)v { _duration = v; }

- (NSString *)fillMode { return _fillMode; }
- (void)setFillMode:(NSString *)v {
    NSString *copied = [v copy];
    [_fillMode release];
    _fillMode = copied;
}

- (float)repeatCount { return _repeatCount; }
- (void)setRepeatCount:(float)v { _repeatCount = v; }

- (CFTimeInterval)repeatDuration { return _repeatDuration; }
- (void)setRepeatDuration:(CFTimeInterval)v { _repeatDuration = v; }

- (float)speed { return _speed; }
- (void)setSpeed:(float)v { _speed = v; }

- (CFTimeInterval)timeOffset { return _timeOffset; }
- (void)setTimeOffset:(CFTimeInterval)v { _timeOffset = v; }

@end
