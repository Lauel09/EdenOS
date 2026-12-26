/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextInsertionIndicator implementation. */
#import "NSTextInsertionIndicator.h"
#import <AppKit/NSColor.h>

@implementation NSTextInsertionIndicator {
    NSTextInsertionIndicatorDisplayMode _displayMode;
    NSInteger _currentState;
    BOOL _displayModeApplied;
    NSTextInsertionIndicatorAutomaticModeOptions _automaticModeOptions;
    NSColor *_color;
    void (^_effectsViewInserter)(NSView *);
}

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self != nil) {
        _displayMode = NSTextInsertionIndicatorDisplayModeAutomatic;
        _currentState = 100;
        _automaticModeOptions =
            NSTextInsertionIndicatorAutomaticModeOptionsShowEffectsView;
        _color = [[NSColor textInsertionPointColor] retain];
    }
    return self;
}

- (instancetype)init {
    return [self initWithFrame:NSMakeRect(0, 0, 0, 0)];
}

- (void)dealloc {
    [_color release];
    [_effectsViewInserter release];
    [super dealloc];
}

- (NSTextInsertionIndicatorDisplayMode)displayMode {
    if ([self window] != nil && _displayModeApplied)
        return _displayMode;
    return (NSTextInsertionIndicatorDisplayMode)_currentState;
}

- (void)setDisplayMode:(NSTextInsertionIndicatorDisplayMode)displayMode {
    _displayMode = displayMode;
    if ([self window] != nil) {
        _displayModeApplied = YES;
        _currentState = displayMode;
    }
}

- (NSColor *)color {
    return _color;
}

- (void)setColor:(NSColor *)color {
    NSColor *resolved =
        color != nil ? color : [NSColor textInsertionPointColor];
    NSColor *copy = [resolved copy];
    [_color release];
    _color = copy;
}

- (NSTextInsertionIndicatorAutomaticModeOptions)automaticModeOptions {
    return _automaticModeOptions;
}

- (void)setAutomaticModeOptions:
    (NSTextInsertionIndicatorAutomaticModeOptions)automaticModeOptions {
    _automaticModeOptions = automaticModeOptions;
}

- (void (^)(NSView *))effectsViewInserter {
    return _effectsViewInserter;
}

- (void)setEffectsViewInserter:(void (^)(NSView *))effectsViewInserter {
    void (^copy)(NSView *) = [effectsViewInserter copy];
    [_effectsViewInserter release];
    _effectsViewInserter = copy;
}

@end
