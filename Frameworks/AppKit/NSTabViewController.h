/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTabViewController — tabbed container view controller. */
#ifndef EDEN_NS_TAB_VIEW_CONTROLLER_H
#define EDEN_NS_TAB_VIEW_CONTROLLER_H

#import <Foundation/Foundation.h>
#import <AppKit/NSViewController.h>

NS_ASSUME_NONNULL_BEGIN

@class NSTabView;
@class NSTabViewItem;

typedef NS_ENUM(NSInteger, NSTabViewControllerTabStyle) {
    NSTabViewControllerTabStyleSegmentedControlOnTop = 0,
    NSTabViewControllerTabStyleSegmentedControlOnBottom = 1,
    NSTabViewControllerTabStyleToolbar = 2,
    NSTabViewControllerTabStyleUnspecified = -1,
};

@interface NSTabViewController : NSViewController

@property NSTabViewControllerTabStyle tabStyle;
@property (nullable, strong) NSTabView *tabView;
@property NSUInteger transitionOptions;
@property BOOL canPropagateSelectedChildViewControllerTitle;
@property (copy) NSArray<NSTabViewItem *> *tabViewItems;
@property NSInteger selectedTabViewItemIndex;

- (void)addTabViewItem:(NSTabViewItem *)tabViewItem;
- (void)insertTabViewItem:(NSTabViewItem *)tabViewItem atIndex:(NSInteger)index;
- (void)removeTabViewItem:(NSTabViewItem *)tabViewItem;
- (nullable NSTabViewItem *)tabViewItemForViewController:(NSViewController *)viewController;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TAB_VIEW_CONTROLLER_H */
