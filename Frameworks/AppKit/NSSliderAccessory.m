/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSSliderAccessory implementation. */
#import "NSSliderAccessory.h"

@implementation NSSliderAccessory {
    NSImage *_image;
    NSSliderAccessoryBehavior *_behavior;
    BOOL _enabled;
    NSSlider *_enclosingSlider;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _enabled = YES;
        _behavior = [[NSSliderAccessoryBehavior automaticBehavior] retain];
    }
    return self;
}

+ (instancetype)accessoryWithImage:(NSImage *)image {
    NSSliderAccessory *accessory = [[self alloc] init];
    accessory->_image = [image retain];
    return [accessory autorelease];
}

- (void)dealloc {
    [_image release];
    [_behavior release];
    [super dealloc];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    return [self init];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (id)_image {
    return _image;
}

- (NSSliderAccessoryBehavior *)behavior {
    return _behavior;
}

- (void)setBehavior:(NSSliderAccessoryBehavior *)behavior {
    NSSliderAccessoryBehavior *copy =
        behavior != nil ? [behavior copy] : [[NSSliderAccessoryBehavior automaticBehavior] retain];
    [_behavior release];
    _behavior = copy;
}

- (BOOL)isEnabled {
    return _enabled;
}

- (void)setEnabled:(BOOL)enabled {
    _enabled = enabled ? YES : NO;
}

- (NSSlider *)enclosingSlider {
    return _enclosingSlider;
}

- (void)setEnclosingSlider:(NSSlider *)enclosingSlider {
    _enclosingSlider = enclosingSlider;
}

- (BOOL)repeatsOnLongPress {
    return [_behavior repeatsOnLongPressForAccessory:self];
}

@end
