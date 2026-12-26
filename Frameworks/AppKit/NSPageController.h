/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSPageController — page-based navigation view controller. */
#ifndef EDEN_NS_PAGE_CONTROLLER_H
#define EDEN_NS_PAGE_CONTROLLER_H

#import <AppKit/NSViewController.h>

NS_ASSUME_NONNULL_BEGIN

@class NSView;
@protocol NSPageControllerDelegate;

typedef NS_ENUM(NSInteger, NSPageControllerTransitionStyle) {
    NSPageControllerTransitionStyleStackHistory = 0,
    NSPageControllerTransitionStyleStackBook = 1,
    NSPageControllerTransitionStyleHorizontalStrip = 2,
};

@interface NSPageController : NSViewController

@property (nullable, weak) id<NSPageControllerDelegate> delegate;
@property (copy) NSArray *arrangedObjects;
@property NSInteger selectedIndex;
@property (nullable, readonly, strong) NSViewController *selectedViewController;
@property (copy) NSString *currentIdentifier;
@property NSPageControllerTransitionStyle transitionStyle;

- (void)navigateForward:(nullable id)sender;
- (void)navigateBack:(nullable id)sender;
- (void)takeSelectedIndexFrom:(nullable id)sender;
- (void)navigateForwardToObject:(id)object;
- (void)removeForwardNavigableObjects;
- (void)completeTransition;

@end

@protocol NSPageControllerDelegate <NSObject>
@optional
- (NSString *)pageController:(NSPageController *)pageController
         identifierForObject:(id)object;
- (NSViewController *)pageController:(NSPageController *)pageController
        viewControllerForIdentifier:(NSString *)identifier;
- (void)pageController:(NSPageController *)pageController
    didTransitionToObject:(id)object;
- (void)pageControllerDidEndLiveTransition:(NSPageController *)pageController;
@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_PAGE_CONTROLLER_H */
