/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTintConfiguration — tinting configuration for controls and images. */
#ifndef EDEN_NS_TINT_CONFIGURATION_H
#define EDEN_NS_TINT_CONFIGURATION_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface NSTintConfiguration : NSObject <NSCopying>

+ (NSTintConfiguration *)defaultTintConfiguration;
+ (NSTintConfiguration *)monochromeTintConfiguration;
+ (instancetype)tintConfigurationWithFixedColor:(id)color;
+ (instancetype)tintConfigurationWithPreferredColor:(id)color;

@property (nullable, readonly, strong) id baseTintColor;
@property (nullable, readonly, strong) id equivalentContentTintColor;
@property (readonly) BOOL adaptsToUserAccentColor;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TINT_CONFIGURATION_H */
