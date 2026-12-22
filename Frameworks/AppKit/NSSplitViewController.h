/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSSplitViewController.h -- AppKit container view controller managing
 * side-by-side NSSplitViewItem panes and their NSSplitView.
 */

#import <AppKit/AppKitExport.h>
#import <AppKit/NSSplitView.h>
#import <AppKit/NSSplitViewItem.h>
#import <AppKit/NSUserInterfaceValidation.h>
#import <AppKit/NSViewController.h>

APPKIT_EXPORT const CGFloat NSSplitViewControllerAutomaticDimension;

#ifndef EDEN_NS_USER_INTERFACE_VALIDATIONS_DEFINED
#define EDEN_NS_USER_INTERFACE_VALIDATIONS_DEFINED
@protocol NSUserInterfaceValidations
- (BOOL)validateUserInterfaceItem:(id<NSValidatedUserInterfaceItem>)item;
@end
#endif

APPKIT_EXPORT
@interface NSSplitViewController : NSViewController <NSSplitViewDelegate, NSUserInterfaceValidations> {
    NSSplitView *_splitView;
    NSMutableArray *_splitViewItems;
    CGFloat _minimumThicknessForInlineSidebars;
    BOOL _syncingFromSplitView;
}

@property (retain) NSSplitView *splitView;
@property (copy) NSArray *splitViewItems;
@property CGFloat minimumThicknessForInlineSidebars;

- (void)addSplitViewItem:(NSSplitViewItem *)splitViewItem;
- (void)insertSplitViewItem:(NSSplitViewItem *)splitViewItem atIndex:(NSInteger)index;
- (void)removeSplitViewItem:(NSSplitViewItem *)splitViewItem;
- (NSSplitViewItem *)splitViewItemForViewController:(NSViewController *)viewController;

- (BOOL)validateUserInterfaceItem:(id<NSValidatedUserInterfaceItem>)item;

- (void)viewDidLoad;

- (BOOL)splitView:(NSSplitView *)splitView canCollapseSubview:(NSView *)subview;
- (BOOL)splitView:(NSSplitView *)splitView shouldCollapseSubview:(NSView *)subview forDoubleClickOnDividerAtIndex:(NSInteger)dividerIndex;
- (CGFloat)splitView:(NSSplitView *)splitView constrainMinCoordinate:(CGFloat)proposedMinimumPosition ofSubviewAt:(NSInteger)dividerIndex;
- (CGFloat)splitView:(NSSplitView *)splitView constrainMaxCoordinate:(CGFloat)proposedMaximumPosition ofSubviewAt:(NSInteger)dividerIndex;
- (BOOL)splitView:(NSSplitView *)splitView shouldHideDividerAtIndex:(NSInteger)dividerIndex;
- (NSRect)splitView:(NSSplitView *)splitView effectiveRect:(NSRect)proposedEffectiveRect forDrawnRect:(NSRect)drawnRect ofDividerAtIndex:(NSInteger)dividerIndex;
- (NSRect)splitView:(NSSplitView *)splitView additionalEffectiveRectOfDividerAtIndex:(NSInteger)dividerIndex;

@end

@interface NSSplitViewController (NSSplitViewControllerToggleSidebarAction)
- (IBAction)toggleSidebar:(id)sender;
- (IBAction)toggleInspector:(id)sender;
@end
