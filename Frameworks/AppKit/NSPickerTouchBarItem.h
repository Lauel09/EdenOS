/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSPickerTouchBarItem — Touch Bar item presenting a segmented picker. */
#ifndef EDEN_NS_PICKER_TOUCH_BAR_ITEM_H
#define EDEN_NS_PICKER_TOUCH_BAR_ITEM_H

#import <Foundation/Foundation.h>
#import <AppKit/NSTouchBar.h>

NS_ASSUME_NONNULL_BEGIN

@class NSImage, NSColor;

typedef NS_ENUM(NSInteger, NSPickerTouchBarItemSelectionMode) {
    NSPickerTouchBarItemSelectionModeSelectOne = 0,
    NSPickerTouchBarItemSelectionModeSelectAny = 1,
    NSPickerTouchBarItemSelectionModeMomentary = 2,
};

typedef NS_ENUM(NSInteger, NSPickerTouchBarItemControlRepresentation) {
    NSPickerTouchBarItemControlRepresentationAutomatic = 0,
    NSPickerTouchBarItemControlRepresentationExpanded = 1,
    NSPickerTouchBarItemControlRepresentationCollapsed = 2,
};

@interface NSPickerTouchBarItem : NSTouchBarItem

+ (instancetype)pickerTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                          labels:(NSArray<NSString *> *)labels
                                   selectionMode:(NSPickerTouchBarItemSelectionMode)selectionMode
                                          target:(nullable id)target
                                          action:(nullable SEL)action;
+ (instancetype)pickerTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                          images:(NSArray<NSImage *> *)images
                                   selectionMode:(NSPickerTouchBarItemSelectionMode)selectionMode
                                          target:(nullable id)target
                                          action:(nullable SEL)action;

@property (readonly) NSInteger numberOfOptions;
- (void)setNumberOfOptions:(NSInteger)numberOfOptions;
@property NSInteger selectedIndex;
@property NSPickerTouchBarItemSelectionMode selectionMode;
@property NSPickerTouchBarItemControlRepresentation controlRepresentation;
@property (nullable, copy) NSString *collapsedRepresentationLabel;
@property (nullable, strong) NSImage *collapsedRepresentationImage;
@property (nullable, copy) NSColor *selectionColor;
@property (nullable, weak) id target;
@property SEL action;
@property (getter=isEnabled) BOOL enabled;
@property (copy) NSString *customizationLabel;

- (nullable NSString *)labelAtIndex:(NSInteger)index;
- (void)setLabel:(nullable NSString *)label atIndex:(NSInteger)index;
- (nullable NSImage *)imageAtIndex:(NSInteger)index;
- (void)setImage:(nullable NSImage *)image atIndex:(NSInteger)index;
- (BOOL)isEnabledAtIndex:(NSInteger)index;
- (void)setEnabled:(BOOL)enabled atIndex:(NSInteger)index;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_PICKER_TOUCH_BAR_ITEM_H */
