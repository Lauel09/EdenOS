/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSPressureConfiguration implementation. */
#import "NSPressureConfiguration.h"

@implementation NSPressureConfiguration

- (instancetype)init {
    return [self initWithPressureBehavior:NSPressureBehaviorPrimaryDefault];
}

- (instancetype)initWithPressureBehavior:(NSPressureBehavior)pressureBehavior {
    self = [super init];
    if (self != nil)
        _pressureBehavior = pressureBehavior;
    return self;
}

- (NSPressureBehavior)pressureBehavior {
    return _pressureBehavior;
}

- (void)set {
    /* Applying the configuration needs the active pressure event sequence. */
}

@end
