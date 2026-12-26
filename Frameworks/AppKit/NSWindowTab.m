/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSWindowTab implementation. */
#import "NSWindowTab.h"

@implementation NSWindowTab

- (void)dealloc {
    [_title release];
    [_attributedTitle release];
    [_toolTip release];
    [_image release];
    [_accessoryView release];
    [super dealloc];
}

- (NSString *)title {
    return _title;
}

- (void)setTitle:(NSString *)title {
    if (_title != title) {
        [_title release];
        _title = [title copy];
    }
}

- (NSAttributedString *)attributedTitle {
    return _attributedTitle;
}

- (void)setAttributedTitle:(NSAttributedString *)attributedTitle {
    if (_attributedTitle != attributedTitle) {
        [_attributedTitle release];
        _attributedTitle = [attributedTitle copy];
    }
}

- (NSString *)toolTip {
    return _toolTip != nil ? _toolTip : _title;
}

- (void)setToolTip:(NSString *)toolTip {
    if (_toolTip != toolTip) {
        [_toolTip release];
        _toolTip = [toolTip copy];
    }
}

- (id)image {
    return _image;
}

- (void)setImage:(id)image {
    if (_image != image) {
        [_image release];
        _image = [image retain];
    }
}

- (id)accessoryView {
    return _accessoryView;
}

- (void)setAccessoryView:(id)accessoryView {
    if (_accessoryView != accessoryView) {
        [_accessoryView release];
        _accessoryView = [accessoryView retain];
    }
}

- (BOOL)showIcon {
    return _showIcon;
}

- (void)setShowIcon:(BOOL)showIcon {
    _showIcon = showIcon ? YES : NO;
}

- (id)window {
    return _window;
}

- (void)setWindow:(id)window {
    _window = window;
}

@end
