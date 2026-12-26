/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSPathControlItem implementation. */
#import "NSPathControlItem.h"

@implementation NSPathControlItem {
    NSString *_title;
    NSAttributedString *_attributedTitle;
    NSImage *_image;
    NSURL *_URL;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _title = [@"" copy];
        _attributedTitle = [[NSAttributedString alloc] initWithString:@""];
    }
    return self;
}

- (void)dealloc {
    [_title release];
    [_attributedTitle release];
    [_image release];
    [_URL release];
    [super dealloc];
}

- (NSString *)title {
    return _title;
}

- (void)setTitle:(NSString *)title {
    NSString *copy = [title copy] ?: [@"" copy];
    [_title release];
    _title = copy;
    NSAttributedString *attributed = [[NSAttributedString alloc] initWithString:_title];
    [_attributedTitle release];
    _attributedTitle = attributed;
}

- (NSAttributedString *)attributedTitle {
    return _attributedTitle;
}

- (void)setAttributedTitle:(NSAttributedString *)attributedTitle {
    NSAttributedString *copy =
        [attributedTitle copy] ?: [[NSAttributedString alloc] initWithString:@""];
    [_attributedTitle release];
    _attributedTitle = copy;
    NSString *titleCopy = [_attributedTitle.string copy];
    [_title release];
    _title = titleCopy;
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

- (NSURL *)URL {
    return _URL;
}

- (void)setURL:(NSURL *)URL {
    if (_URL != URL) {
        [_URL release];
        _URL = [URL copy];
    }
}

@end
