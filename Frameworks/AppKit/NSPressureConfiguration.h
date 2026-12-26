/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSPressureConfiguration — pressure behavior opted into by a view. */
#ifndef EDEN_NS_PRESSURE_CONFIGURATION_H
#define EDEN_NS_PRESSURE_CONFIGURATION_H

#import <Foundation/Foundation.h>
#import <AppKit/NSEvent.h>

NS_ASSUME_NONNULL_BEGIN

@interface NSPressureConfiguration : NSObject {
    NSPressureBehavior _pressureBehavior;
}

- (instancetype)initWithPressureBehavior:(NSPressureBehavior)pressureBehavior;
@property (readonly) NSPressureBehavior pressureBehavior;
- (void)set;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_PRESSURE_CONFIGURATION_H */
