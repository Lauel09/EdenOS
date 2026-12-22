/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSViewController+Storyboard.h -- Clean-room AppKit NSViewController
 * presentation APIs and NSSeguePerforming support.
 */

#import <AppKit/NSViewController.h>
#import <AppKit/NSStoryboard.h>
#import <AppKit/NSPopover.h>

@protocol NSViewControllerPresentationAnimator <NSObject>
@required
- (void)animatePresentationOfViewController:(NSViewController *)viewController
                         fromViewController:(NSViewController *)fromViewController;
- (void)animateDismissalOfViewController:(NSViewController *)viewController
                      fromViewController:(NSViewController *)fromViewController;
@end

@interface NSViewController (NSViewControllerPresentationAndSegues)

- (NSArray *)presentedViewControllers;
- (NSViewController *)presentingViewController;

- (void)presentViewController:(NSViewController *)viewController
                     animator:(id<NSViewControllerPresentationAnimator>)animator;
- (void)dismissViewController:(NSViewController *)viewController;
- (IBAction)dismissController:(id)sender;

- (void)presentViewControllerAsSheet:(NSViewController *)viewController;
- (void)presentViewControllerAsModalWindow:(NSViewController *)viewController;
- (void)presentViewController:(NSViewController *)viewController
      asPopoverRelativeToRect:(NSRect)positioningRect
                       ofView:(NSView *)positioningView
                preferredEdge:(NSRectEdge)preferredEdge
                     behavior:(NSPopoverBehavior)behavior;
- (void)presentViewController:(NSViewController *)viewController
      asPopoverRelativeToRect:(NSRect)positioningRect
                       ofView:(NSView *)positioningView
                preferredEdge:(NSRectEdge)preferredEdge
                     behavior:(NSPopoverBehavior)behavior
           hasFullSizeContent:(BOOL)hasFullSizeContent;

- (BOOL)shouldPerformSegueWithIdentifier:(NSStoryboardSegueIdentifier)identifier sender:(id)sender;
- (void)prepareForSegue:(NSStoryboardSegue *)segue sender:(id)sender;
- (void)performSegueWithIdentifier:(NSStoryboardSegueIdentifier)identifier sender:(id)sender;

/* Internal segue template registration helpers */
- (NSArray *)_storyboardSegueTemplates;
- (void)_setStoryboardSegueTemplates:(NSArray *)templates;
- (void)_addStoryboardSegueTemplate:(id)segueTemplate;

@end
