/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSSwitch.h - Modern macOS pill toggle switch control for EdenOS AppKit
 */

#import <AppKit/NSControl.h>

@interface NSSwitch : NSControl {
    NSInteger _state;
    BOOL _isHighlighted;
}

@property NSInteger state;

- (NSInteger)state;
- (void)setState:(NSInteger)state;

@end
