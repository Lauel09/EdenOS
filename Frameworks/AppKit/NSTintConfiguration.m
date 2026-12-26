/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTintConfiguration implementation. */
#import "NSTintConfiguration.h"

typedef NS_ENUM(NSInteger, EdenTintConfigurationKind) {
    EdenTintConfigurationDefault = 0,
    EdenTintConfigurationMonochrome = 1,
    EdenTintConfigurationFixed = 2,
    EdenTintConfigurationPreferred = 3,
};

@implementation NSTintConfiguration {
    EdenTintConfigurationKind _kind;
    id _tintColor;
    BOOL _adaptsToUserAccentColor;
}

+ (NSTintConfiguration *)defaultTintConfiguration {
    NSTintConfiguration *configuration = [[self alloc] init];
    configuration->_kind = EdenTintConfigurationDefault;
    configuration->_adaptsToUserAccentColor = NO;
    return [configuration autorelease];
}

+ (NSTintConfiguration *)monochromeTintConfiguration {
    NSTintConfiguration *configuration = [[self alloc] init];
    configuration->_kind = EdenTintConfigurationMonochrome;
    configuration->_adaptsToUserAccentColor = NO;
    return [configuration autorelease];
}

+ (instancetype)tintConfigurationWithFixedColor:(id)color {
    NSTintConfiguration *configuration = [[self alloc] init];
    configuration->_kind = EdenTintConfigurationFixed;
    configuration->_tintColor = [color retain];
    configuration->_adaptsToUserAccentColor = NO;
    return [configuration autorelease];
}

+ (instancetype)tintConfigurationWithPreferredColor:(id)color {
    NSTintConfiguration *configuration = [[self alloc] init];
    configuration->_kind = EdenTintConfigurationPreferred;
    configuration->_tintColor = [color retain];
    configuration->_adaptsToUserAccentColor = YES;
    return [configuration autorelease];
}

- (void)dealloc {
    [_tintColor release];
    [super dealloc];
}

- (id)baseTintColor {
    return _tintColor;
}

- (id)equivalentContentTintColor {
    return _tintColor;
}

- (BOOL)adaptsToUserAccentColor {
    return _adaptsToUserAccentColor;
}

- (id)copyWithZone:(NSZone *)zone {
    NSTintConfiguration *copy = [[[self class] alloc] init];
    copy->_kind = _kind;
    copy->_tintColor = [_tintColor retain];
    copy->_adaptsToUserAccentColor = _adaptsToUserAccentColor;
    return copy;
}

@end
