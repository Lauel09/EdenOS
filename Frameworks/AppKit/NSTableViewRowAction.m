/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTableViewRowAction implementation. */
#import "NSTableViewRowAction.h"

@implementation NSTableViewRowAction {
    NSTableViewRowActionStyle _style;
    NSString *_title;
    NSTableViewRowActionHandler _handler;
    id _backgroundColor;
    id _image;
    BOOL _allowsFullSwipe;
}

+ (instancetype)rowActionWithStyle:(NSTableViewRowActionStyle)style
                             title:(NSString *)title
                           handler:(NSTableViewRowActionHandler)handler {
    NSTableViewRowAction *action = [[self alloc] init];
    action->_style = style;
    action->_title = [title copy];
    action->_handler = [handler copy];
    action->_allowsFullSwipe = YES;
    return [action autorelease];
}

- (void)dealloc {
    [_title release];
    [_handler release];
    [_backgroundColor release];
    [_image release];
    [super dealloc];
}

- (NSTableViewRowActionStyle)style {
    return _style;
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

- (NSTableViewRowActionHandler)handler {
    return _handler;
}

- (id)backgroundColor {
    return _backgroundColor;
}

- (void)setBackgroundColor:(id)backgroundColor {
    if (_backgroundColor != backgroundColor) {
        [_backgroundColor release];
        _backgroundColor = [backgroundColor retain];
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

- (BOOL)allowsFullSwipe {
    return _allowsFullSwipe;
}

- (void)setAllowsFullSwipe:(BOOL)allowsFullSwipe {
    _allowsFullSwipe = allowsFullSwipe ? YES : NO;
}

- (id)copyWithZone:(NSZone *)zone {
    NSTableViewRowAction *copy = [[[self class] alloc] init];
    copy->_style = _style;
    copy->_title = [_title copy];
    copy->_handler = [_handler copy];
    copy->_backgroundColor = [_backgroundColor retain];
    copy->_image = [_image retain];
    copy->_allowsFullSwipe = _allowsFullSwipe;
    return copy;
}

@end
