#import <QuartzCore/CAAnimation.h>
#import <QuartzCore/CATransaction.h>
#import <Foundation/NSRaise.h>

NSString * const kCAFillModeForwards=@"forwards";
NSString * const kCAFillModeBackwards=@"backwards";
NSString * const kCAFillModeBoth=@"both";
NSString * const kCAFillModeRemoved=@"removed";

@implementation CAAnimation

+animation {
   return [[[self alloc] init] autorelease];
}

-init {
   _duration=0.0;
   _speed=1.0;
   _removedOnCompletion=YES;
   _fillMode=[kCAFillModeRemoved copy];
   return self;
}

-(void)dealloc {
   [_timingFunction release];
   [_fillMode release];
   [super dealloc];
}

-copyWithZone:(NSZone *)zone {
   CAAnimation *copy=[[[self class] allocWithZone:zone] init];

   copy->_delegate=_delegate;
   copy->_removedOnCompletion=_removedOnCompletion;
   copy->_timingFunction=[_timingFunction retain];
   copy->_autoreverses=_autoreverses;
   copy->_beginTime=_beginTime;
   copy->_duration=_duration;
   copy->_fillMode=[_fillMode copy];
   copy->_repeatCount=_repeatCount;
   copy->_repeatDuration=_repeatDuration;
   copy->_speed=_speed;
   copy->_timeOffset=_timeOffset;
   return copy;
}

-delegate {
   return _delegate;
}

-(void)setDelegate:object {
   object=[object retain];
   [_delegate release];
   _delegate=object;
}

-(BOOL)isRemovedOnCompletion {
   return _removedOnCompletion;
}

-(void)setRemovedOnCompletion:(BOOL)value {
   _removedOnCompletion=value;
}

-(CAMediaTimingFunction *)timingFunction {
   return _timingFunction;
}

-(void)setTimingFunction:(CAMediaTimingFunction *)value {
   value=[value retain];
   [_timingFunction release];
   _timingFunction=value;
}

-(BOOL)autoreverses {
   return _autoreverses;
}

-(void)setAutoreverses:(BOOL)value {
   _autoreverses=value;
}

-(CFTimeInterval)beginTime {
   return _beginTime;
}

-(void)setBeginTime:(CFTimeInterval)value {
   _beginTime=value;
}

-(CFTimeInterval)duration {
   return _duration;
}

-(void)setDuration:(CFTimeInterval)value {
   _duration=value;
}

-(NSString *)fillMode {
   return _fillMode;
}

-(void)setFillMode:(NSString *)value {
   value=[value copy];
   [_fillMode release];
   _fillMode=value;
}

-(float)repeatCount {
   return _repeatCount;
}

-(void)setRepeatCount:(float)value {
   _repeatCount=value;
}

-(CFTimeInterval)repeatDuration {
   return _repeatDuration;
}

-(void)setRepeatDuration:(CFTimeInterval)value {
   _repeatDuration=value;
}

-(float)speed {
   return _speed;
}

-(void)setSpeed:(float)value {
   _speed=value;
}

-(CFTimeInterval)timeOffset {
   return _timeOffset;
}

-(void)setTimeOffset:(CFTimeInterval)value {
   _timeOffset=value;
}

@end
