/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSSplitViewItem.h -- AppKit NSSplitViewItem configuration model for
 * NSSplitViewController panes (Default, Sidebar, ContentList, Inspector).
 */

#import <AppKit/AppKitExport.h>
#import <CoreAutoLayout/CoreAutoLayout.h>
#import <Foundation/Foundation.h>

@class NSViewController, NSSplitViewController, NSSplitViewItemAccessoryViewController;

#ifndef EDEN_NS_TITLEBAR_SEPARATOR_STYLE_DEFINED
#define EDEN_NS_TITLEBAR_SEPARATOR_STYLE_DEFINED
typedef NS_ENUM(NSInteger, NSTitlebarSeparatorStyle) {
    NSTitlebarSeparatorStyleAutomatic = 0,
    NSTitlebarSeparatorStyleNone = 1,
    NSTitlebarSeparatorStyleLine = 2,
    NSTitlebarSeparatorStyleShadow = 3
};
#endif

typedef NS_ENUM(NSInteger, NSSplitViewItemBehavior) {
    NSSplitViewItemBehaviorDefault = 0,
    NSSplitViewItemBehaviorSidebar = 1,
    NSSplitViewItemBehaviorContentList = 2,
    NSSplitViewItemBehaviorInspector = 3
};

typedef NS_ENUM(NSInteger, NSSplitViewItemCollapseBehavior) {
    NSSplitViewItemCollapseBehaviorDefault = 0,
    NSSplitViewItemCollapseBehaviorPreferResizingSplitViewWithFixedSiblings = 1,
    NSSplitViewItemCollapseBehaviorPreferResizingSiblingsWithFixedSplitView = 2,
    NSSplitViewItemCollapseBehaviorUseConstraints = 3
};

APPKIT_EXPORT const CGFloat NSSplitViewItemUnspecifiedDimension;

APPKIT_EXPORT
@interface NSSplitViewItem : NSObject <NSSecureCoding> {
    NSSplitViewItemBehavior _behavior;
    NSViewController *_viewController;
    BOOL _collapsed;
    BOOL _canCollapse;
    BOOL _canCollapseFromWindowResize;
    NSSplitViewItemCollapseBehavior _collapseBehavior;
    CGFloat _minimumThickness;
    CGFloat _maximumThickness;
    CGFloat _preferredThicknessFraction;
    NSLayoutPriority _holdingPriority;
    CGFloat _automaticMaximumThickness;
    BOOL _springLoaded;
    BOOL _allowsFullHeightLayout;
    NSTitlebarSeparatorStyle _titlebarSeparatorStyle;
    NSSplitViewController *_splitViewController; /* assign */
    NSMutableArray *_topAlignedAccessoryViewControllers;
    NSMutableArray *_bottomAlignedAccessoryViewControllers;
    BOOL _automaticallyAdjustsSafeAreaInsets;
}

+ (instancetype)splitViewItemWithViewController:(NSViewController *)viewController;
+ (instancetype)sidebarWithViewController:(NSViewController *)viewController;
+ (instancetype)contentListWithViewController:(NSViewController *)viewController;
+ (instancetype)inspectorWithViewController:(NSViewController *)viewController;

@property (readonly) NSSplitViewItemBehavior behavior;
@property (retain) NSViewController *viewController;
@property (getter=isCollapsed) BOOL collapsed;
@property BOOL canCollapse;
@property BOOL canCollapseFromWindowResize;
@property NSSplitViewItemCollapseBehavior collapseBehavior;
@property CGFloat minimumThickness;
@property CGFloat maximumThickness;
@property CGFloat preferredThicknessFraction;
@property NSLayoutPriority holdingPriority;
@property CGFloat automaticMaximumThickness;
@property (getter=isSpringLoaded) BOOL springLoaded;
@property BOOL allowsFullHeightLayout;
@property NSTitlebarSeparatorStyle titlebarSeparatorStyle;
@property BOOL automaticallyAdjustsSafeAreaInsets;
@property (copy) NSArray<NSSplitViewItemAccessoryViewController *> *topAlignedAccessoryViewControllers;
@property (copy) NSArray<NSSplitViewItemAccessoryViewController *> *bottomAlignedAccessoryViewControllers;

- (void)addTopAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)childViewController;
- (void)insertTopAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)childViewController atIndex:(NSInteger)index;
- (void)removeTopAlignedAccessoryViewControllerAtIndex:(NSInteger)index;
- (void)addBottomAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)childViewController;
- (void)insertBottomAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)childViewController atIndex:(NSInteger)index;
- (void)removeBottomAlignedAccessoryViewControllerAtIndex:(NSInteger)index;

- (id)animator;

@end
