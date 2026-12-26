/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSComboButton implementation. */
#import "NSComboButton.h"
#import <AppKit/NSImage.h>
#import <AppKit/NSMenu.h>

@implementation NSComboButton {
    NSString *_title;
    NSImage *_image;
    NSImageScaling _imageScaling;
    NSMenu *_menu;
    NSComboButtonStyle _style;
    id _comboTarget;
    SEL _comboAction;
}

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self != nil) {
        _title = [@"" copy];
        _style = NSComboButtonStyleSplit;
        _imageScaling = NSImageScaleProportionallyDown;
        _menu = [[NSMenu alloc] init];
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil && _title == nil)
        _title = [@"" copy];
    return self;
}

- (void)dealloc {
    [_title release];
    [_image release];
    [_menu release];
    [super dealloc];
}

+ (instancetype)comboButtonWithTitle:(NSString *)title
                               image:(NSImage *)image
                                menu:(NSMenu *)menu
                              target:(id)target
                              action:(SEL)action {
    NSComboButton *button = [[self alloc] initWithFrame:NSZeroRect];
    button.title = title;
    button.image = image;
    button.menu = menu;
    button.target = target;
    button.action = action;
    return [button autorelease];
}

+ (instancetype)comboButtonWithTitle:(NSString *)title
                                menu:(NSMenu *)menu
                              target:(id)target
                              action:(SEL)action {
    return [self comboButtonWithTitle:title
                                image:nil
                                 menu:menu
                               target:target
                               action:action];
}

+ (instancetype)comboButtonWithImage:(NSImage *)image
                                menu:(NSMenu *)menu
                              target:(id)target
                              action:(SEL)action {
    return [self comboButtonWithTitle:@""
                                image:image
                                 menu:menu
                               target:target
                               action:action];
}

- (NSString *)title {
    return _title;
}

- (void)setTitle:(NSString *)title {
    NSString *copy = [title copy];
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

- (NSImageScaling)imageScaling {
    return _imageScaling;
}

- (void)setImageScaling:(NSImageScaling)imageScaling {
    _imageScaling = imageScaling;
}

- (NSMenu *)menu {
    return _menu;
}

- (void)setMenu:(NSMenu *)menu {
    if (_menu != menu) {
        [_menu release];
        _menu = [menu retain];
    }
}

- (NSComboButtonStyle)style {
    return _style;
}

- (void)setStyle:(NSComboButtonStyle)style {
    _style = style;
}

- (id)target {
    return _comboTarget;
}

- (void)setTarget:(id)target {
    _comboTarget = target;
}

- (SEL)action {
    return _comboAction;
}

- (void)setAction:(SEL)action {
    _comboAction = action;
}

@end
