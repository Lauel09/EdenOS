#import <QuartzCore/CAAnimationGroup.h>

@implementation CAAnimationGroup

-(NSArray *)animations {
   return _animations;
}

-(void)setAnimations:(NSArray *)value {
   value=[value copy];
   [_animations release];
   _animations=value;
}

-(void)dealloc {
   [_animations release];
   [super dealloc];
}

-copyWithZone:(NSZone *)zone {
   CAAnimationGroup *copy=[super copyWithZone:zone];

   copy->_animations=[_animations copy];
   return copy;
}

@end
