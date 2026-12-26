/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSButtonTouchBarItem implementation. */
#import "NSButtonTouchBarItem.h"
#import <AppKit/NSImage.h>
#import <AppKit/NSColor.h>

@implementation NSButtonTouchBarItem {
    NSString *_title;
    NSImage *_image;
    NSColor *_bezelColor;
    id _target;
    SEL _action;
    BOOL _enabled;
    NSString *_customizationLabel;
}

- (instancetype)initWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    self = [super initWithIdentifier:identifier];
    if (self != nil) {
        _title = [@"" copy];
        _enabled = YES;
        _customizationLabel = [@"" copy];
    }
    return self;
}

- (void)dealloc {
    [_title release];
    [_image release];
    [_bezelColor release];
    [_customizationLabel release];
    [super dealloc];
}

+ (instancetype)buttonTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                           title:(NSString *)title
                                          target:(id)target
                                          action:(SEL)action {
    return [self buttonTouchBarItemWithIdentifier:identifier
                                            title:title
                                            image:nil
                                           target:target
                                           action:action];
}

+ (instancetype)buttonTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                           image:(NSImage *)image
                                          target:(id)target
                                          action:(SEL)action {
    return [self buttonTouchBarItemWithIdentifier:identifier
                                            title:@""
                                            image:image
                                           target:target
                                           action:action];
}

+ (instancetype)buttonTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                           title:(NSString *)title
                                           image:(NSImage *)image
                                          target:(id)target
                                          action:(SEL)action {
    NSButtonTouchBarItem *item = [[self alloc] initWithIdentifier:identifier];
    if (title != nil)
        item.title = title;
    item.image = image;
    item.target = target;
    item.action = action;
    return [item autorelease];
}

- (NSString *)title {
    return _title;
}

- (void)setTitle:(NSString *)title {
    NSString *copy = [title copy] ?: [@"" copy];
    [_title release];
    _title = copy;
}

- (NSImage *)image {
    return _image;
}

- (void)setImage:(NSImage *)image {
    if (_image != image) {
        [_image release];
        _image = [image retain];
    }
}

- (NSColor *)bezelColor {
    return _bezelColor;
}

- (void)setBezelColor:(NSColor *)bezelColor {
    NSColor *copy = [bezelColor copy];
    [_bezelColor release];
    _bezelColor = copy;
}

- (id)target {
    return _target;
}

- (void)setTarget:(id)target {
    _target = target;
}

- (SEL)action {
    return _action;
}

- (void)setAction:(SEL)action {
    _action = action;
}

- (BOOL)isEnabled {
    return _enabled;
}

- (void)setEnabled:(BOOL)enabled {
    _enabled = enabled ? YES : NO;
}

- (NSString *)customizationLabel {
    return _customizationLabel;
}

- (void)setCustomizationLabel:(NSString *)customizationLabel {
    NSString *copy = [customizationLabel copy] ?: [@"" copy];
    [_customizationLabel release];
    _customizationLabel = copy;
}

@end
