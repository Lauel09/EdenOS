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
    self = [self init];
    if (self != nil) {
        if ([coder allowsKeyedCoding]) {
            NSImage *image = [coder decodeObjectForKey:@"NSSliderAccessoryImage"];
            if (image != nil) {
                [_image release];
                _image = [image retain];
            }
            NSSliderAccessoryBehavior *behavior =
                [coder decodeObjectForKey:@"NSSliderAccessoryBehavior"];
            if (behavior != nil)
                [self setBehavior:behavior];
            _enabled = [coder decodeBoolForKey:@"NSSliderAccessoryEnabled"];
        } else {
            NSImage *image = [coder decodeObject];
            if (image != nil) {
                [_image release];
                _image = [image retain];
            }
            NSSliderAccessoryBehavior *behavior = [coder decodeObject];
            if (behavior != nil)
                [self setBehavior:behavior];
            [coder decodeValueOfObjCType:@encode(BOOL) at:&_enabled];
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    // Fixed encodeWithCoder: to archive the accessory state because image, behavior and enabled values were lost during coding.
    if (coder == nil)
        return;
    if ([coder allowsKeyedCoding]) {
        if (_image != nil)
            [coder encodeObject:_image forKey:@"NSSliderAccessoryImage"];
        if (_behavior != nil)
            [coder encodeObject:_behavior forKey:@"NSSliderAccessoryBehavior"];
        [coder encodeBool:_enabled forKey:@"NSSliderAccessoryEnabled"];
    } else {
        [coder encodeObject:_image];
        [coder encodeObject:_behavior];
        [coder encodeValueOfObjCType:@encode(BOOL) at:&_enabled];
    }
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
