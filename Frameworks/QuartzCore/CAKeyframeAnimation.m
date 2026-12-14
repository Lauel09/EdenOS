/* SPDX-License-Identifier: MPL-2.0 */
#import <QuartzCore/CAKeyframeAnimation.h>
#import <Foundation/Foundation.h>

CAAnimationCalculationMode const kCAAnimationLinear=@"linear";
CAAnimationCalculationMode const kCAAnimationDiscrete=@"discrete";
CAAnimationCalculationMode const kCAAnimationPaced=@"paced";
CAAnimationCalculationMode const kCAAnimationCubic=@"cubic";
CAAnimationCalculationMode const kCAAnimationCubicPaced=@"cubicPaced";

CAAnimationRotationMode const kCAAnimationRotateAuto=@"auto";
CAAnimationRotationMode const kCAAnimationRotateAutoReverse=@"autoReverse";

@implementation CAKeyframeAnimation

-init {
   [super init];
   _calculationMode=[kCAAnimationLinear copy];
   return self;
}

-(void)dealloc {
   [_values release];
   if(_path!=NULL)
    CGPathRelease(_path);
   [_keyTimes release];
   [_timingFunctions release];
   [_calculationMode release];
   [_tensionValues release];
   [_continuityValues release];
   [_biasValues release];
   [_rotationMode release];
   [super dealloc];
}

-(NSArray *)values {
   return _values;
}

-(void)setValues:(NSArray *)value {
   value=[value copy];
   [_values release];
   _values=value;
}

-(CGPathRef)path {
   return _path;
}

-(void)setPath:(CGPathRef)value {
   if(value!=NULL)
    CGPathRetain(value);
   if(_path!=NULL)
    CGPathRelease(_path);
   _path=value;
}

-(NSArray *)keyTimes {
   return _keyTimes;
}

-(void)setKeyTimes:(NSArray *)value {
   value=[value copy];
   [_keyTimes release];
   _keyTimes=value;
}

-(NSArray *)timingFunctions {
   return _timingFunctions;
}

-(void)setTimingFunctions:(NSArray *)value {
   value=[value copy];
   [_timingFunctions release];
   _timingFunctions=value;
}

-(CAAnimationCalculationMode)calculationMode {
   return _calculationMode;
}

-(void)setCalculationMode:(CAAnimationCalculationMode)value {
   value=[value copy];
   [_calculationMode release];
   _calculationMode=value;
}

-(NSArray *)tensionValues {
   return _tensionValues;
}

-(void)setTensionValues:(NSArray *)value {
   value=[value copy];
   [_tensionValues release];
   _tensionValues=value;
}

-(NSArray *)continuityValues {
   return _continuityValues;
}

-(void)setContinuityValues:(NSArray *)value {
   value=[value copy];
   [_continuityValues release];
   _continuityValues=value;
}

-(NSArray *)biasValues {
   return _biasValues;
}

-(void)setBiasValues:(NSArray *)value {
   value=[value copy];
   [_biasValues release];
   _biasValues=value;
}

-(CAAnimationRotationMode)rotationMode {
   return _rotationMode;
}

-(void)setRotationMode:(CAAnimationRotationMode)value {
   value=[value copy];
   [_rotationMode release];
   _rotationMode=value;
}

-copyWithZone:(NSZone *)zone {
   CAKeyframeAnimation *copy=[super copyWithZone:zone];

   copy->_values=[_values copy];
   if(_path!=NULL)
    copy->_path=CGPathCreateCopy(_path);
   copy->_keyTimes=[_keyTimes copy];
   copy->_timingFunctions=[_timingFunctions copy];
   copy->_calculationMode=[_calculationMode copy];
   copy->_tensionValues=[_tensionValues copy];
   copy->_continuityValues=[_continuityValues copy];
   copy->_biasValues=[_biasValues copy];
   copy->_rotationMode=[_rotationMode copy];
   return copy;
}

@end
