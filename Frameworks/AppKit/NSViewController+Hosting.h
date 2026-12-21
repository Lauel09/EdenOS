/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSViewController+Hosting.h — AppKit NSViewController hosting and child
 * containment hooks for SwiftUI NSHostingController.
 */

#import <AppKit/NSViewController.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_OPTIONS(NSUInteger, NSViewControllerTransitionOptions) {
    NSViewControllerTransitionNone                 = 0x0,
    NSViewControllerTransitionCrossfade            = 0x1,
    NSViewControllerTransitionSlideUp              = 0x10,
    NSViewControllerTransitionSlideDown            = 0x20,
    NSViewControllerTransitionSlideLeft            = 0x40,
    NSViewControllerTransitionSlideRight           = 0x80,
    NSViewControllerTransitionSlideForward         = 0x140,
    NSViewControllerTransitionSlideBackward        = 0x180,
    NSViewControllerTransitionAllowUserInteraction = 0x1000,
};

@interface NSViewController (Hosting)

@property (nonatomic) NSSize preferredContentSize;
- (void)preferredContentSizeDidChangeForViewController:(NSViewController *)viewController;

- (void)viewWillLayout;
- (void)viewDidLayout;

@property (nullable, readonly, assign) NSViewController *parentViewController;
@property (copy) NSArray *childViewControllers;

- (void)addChildViewController:(NSViewController *)childViewController;
- (void)insertChildViewController:(NSViewController *)childViewController atIndex:(NSInteger)index;
- (void)removeChildViewControllerAtIndex:(NSInteger)index;
- (void)removeFromParentViewController;

- (void)transitionFromViewController:(NSViewController *)fromViewController
                    toViewController:(NSViewController *)toViewController
                             options:(NSViewControllerTransitionOptions)options
                   completionHandler:(void (^ _Nullable)(void))completion;

@end

NS_ASSUME_NONNULL_END
