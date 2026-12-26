/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextInsertionIndicator — text insertion caret view. */
#ifndef EDEN_NS_TEXT_INSERTION_INDICATOR_H
#define EDEN_NS_TEXT_INSERTION_INDICATOR_H

#import "NSView.h"

NS_ASSUME_NONNULL_BEGIN

@class NSColor;

typedef NS_ENUM(NSInteger, NSTextInsertionIndicatorDisplayMode) {
    NSTextInsertionIndicatorDisplayModeAutomatic = 0,
    NSTextInsertionIndicatorDisplayModeHidden = 1,
    NSTextInsertionIndicatorDisplayModeVisible = 2,
};

typedef NS_OPTIONS(NSInteger, NSTextInsertionIndicatorAutomaticModeOptions) {
    NSTextInsertionIndicatorAutomaticModeOptionsShowEffectsView = 1 << 0,
    NSTextInsertionIndicatorAutomaticModeOptionsShowWhileTracking = 1 << 1,
};

@interface NSTextInsertionIndicator : NSView

@property NSTextInsertionIndicatorDisplayMode displayMode;
@property (copy) NSColor *color;
@property NSTextInsertionIndicatorAutomaticModeOptions automaticModeOptions;
@property (nullable, copy) void (^effectsViewInserter)(NSView *view);

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_INSERTION_INDICATOR_H */
