/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSMovie implementation: initializers return nil like current AppKit;
 * decoder-created instances carry archive data and URL. */
#import "NSMovie.h"

@implementation NSMovie {
    NSData *_data;
    NSURL *_URL;
}

- (instancetype)init {
    return nil;
}

- (instancetype)initWithMovie:(id)movie {
    (void)movie;
    return nil;
}

- (NSData *)data {
    return _data;
}

- (NSURL *)URL {
    return _URL;
}

- (id)QTMovie {
    return nil;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_data forKey:@"NSData"];
    [coder encodeObject:_URL forKey:@"NSURL"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil) {
        NSData *data = [coder decodeObjectForKey:@"NSData"];
        _data = (data != nil) ? [data retain] : [[NSData alloc] init];
        _URL = [[coder decodeObjectForKey:@"NSURL"] retain];
    }
    return self;
}

- (void)dealloc {
    [_data release];
    [_URL release];
    [super dealloc];
}

@end
