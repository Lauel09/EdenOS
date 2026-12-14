/* SPDX-License-Identifier: MPL-2.0 */
#if !defined(__FOUNDATION_NSMEASUREMENT__)
#define __FOUNDATION_NSMEASUREMENT__ 1
#import <Foundation/NSObject.h>
#import <Foundation/NSUnit.h>

@interface NSMeasurement : NSObject <NSCopying, NSSecureCoding>
@property (readonly, copy) NSUnit *unit;
@property (readonly) double doubleValue;
- (instancetype)init;
- (instancetype)initWithDoubleValue:(double)doubleValue unit:(NSUnit *)unit;
- (BOOL)canBeConvertedToUnit:(NSUnit *)unit;
- (NSMeasurement *)measurementByConvertingToUnit:(NSUnit *)unit;
- (NSMeasurement *)measurementByAddingMeasurement:(NSMeasurement *)measurement;
- (NSMeasurement *)measurementBySubtractingMeasurement:(NSMeasurement *)measurement;
@end

#endif
