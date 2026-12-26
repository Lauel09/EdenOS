/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSColorSampler implementation. */
#import "NSColorSampler.h"
#import <AppKit/NSColor.h>

@implementation NSColorSampler {
    NSMutableArray *_completionHandlers;
}

- (instancetype)init {
    self = [super init];
    if (self != nil)
        _completionHandlers = [[NSMutableArray alloc] init];
    return self;
}

- (void)dealloc {
    [_completionHandlers release];
    [super dealloc];
}

- (void)showSamplerWithSelectionHandler:(void (^)(NSColor *))selectionHandler {
    if (selectionHandler != nil)
        [_completionHandlers addObject:[[selectionHandler copy] autorelease]];
}

- (void)selectedColor:(NSColor *)color {
    NSArray *handlers = [_completionHandlers copy];
    [_completionHandlers removeAllObjects];
    for (void (^handler)(NSColor *) in handlers)
        handler(color);
    [handlers release];
}

@end
