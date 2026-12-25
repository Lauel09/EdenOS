/* SPDX-License-Identifier: MPL-2.0
 * NSAppKitModernAdditions.h -- Modern AppKit constants and classes for macOS ABI parity.
 */
#import <AppKit/AppKitExport.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSTabView.h>
#import <AppKit/NSTabViewItem.h>
#import <AppKit/NSToolbarItem.h>
#import <AppKit/NSView.h>
#import <AppKit/NSViewController.h>
#import <Foundation/Foundation.h>

@class NSColor, NSImage, NSToolbar;

/* Exported AppKit string constants */
APPKIT_EXPORT NSString *const NSAllRomanInputSourcesLocaleIdentifier;
APPKIT_EXPORT NSString *const NSFontDescriptorSystemDesignSerif;
APPKIT_EXPORT NSString *const NSTextContentTypeURL;
APPKIT_EXPORT NSString *const NSToolbarInspectorTrackingSeparatorItemIdentifier;
APPKIT_EXPORT NSString *const NSToolbarSidebarTrackingSeparatorItemIdentifier;
APPKIT_EXPORT NSString *const NSToolbarToggleInspectorItemIdentifier;
APPKIT_EXPORT NSString *const NSToolbarToggleSidebarItemIdentifier;
APPKIT_EXPORT NSString *const NSToolbarWritingToolsItemIdentifier;
APPKIT_EXPORT NSString *const NSWindowDidExitVersionBrowserNotification;
APPKIT_EXPORT NSString *const NSWindowWillEnterVersionBrowserNotification;
APPKIT_EXPORT NSString *const NSAccessibilityLayoutChangedNotification;
APPKIT_EXPORT NSString *const NSAccessibilityRequiredAttribute;
APPKIT_EXPORT NSString *const NSImageHintCTM;
APPKIT_EXPORT NSString *const NSMenuDidBeginTrackingNotification;
APPKIT_EXPORT NSString *const NSWindowDidChangeBackingPropertiesNotification;
APPKIT_EXPORT NSString *const NSWorkspaceScreensDidSleepNotification;
APPKIT_EXPORT NSString *const NSWorkspaceScreensDidWakeNotification;

APPKIT_EXPORT NSArray *NSAccessibilityUnignoredChildren(NSArray *originalChildren);

/* NSAccessibilityRemoteUIElement */
@interface NSAccessibilityRemoteUIElement : NSObject {
    void *_elementRef;
    pid_t _processIdentifier;
    id _windowUIElement;
    id _topLevelUIElement;
    NSView *_presenterView;
}
+ (BOOL)isRemoteUIApp;
+ (void)setRemoteUIApp:(BOOL)flag;
+ (void)registerRemoteUIProcessIdentifier:(pid_t)pid;
+ (void)unregisterRemoteUIProcessIdentifier:(pid_t)pid;
+ (NSData *)remoteTokenForLocalUIElement:(id)element;
- (instancetype)initWithRemoteToken:(NSData *)token;
- (instancetype)initWithAXUIElement:(void *)element;
- (void *)AXUIElement;
- (pid_t)processIdentifier;
- (id)topLevelUIElement;
- (void)setTopLevelUIElement:(id)element;
- (id)windowUIElement;
- (void)setWindowUIElement:(id)element;
- (NSView *)presenterView;
- (void)setPresenterView:(NSView *)view;
- (BOOL)accessibilityIsIgnored;
- (NSArray *)accessibilityAttributeNames;
- (id)accessibilityAttributeValue:(NSString *)attribute;
- (BOOL)accessibilityIsAttributeSettable:(NSString *)attribute;
- (id)accessibilityHitTest:(NSPoint)point;
- (id)accessibilityFocusedUIElement;
@end

/* NSColorSampler */
@interface NSColorSampler : NSObject
- (void)showSamplerWithSelectionHandler:(void (^)(NSColor *selectedColor))selectionHandler;
- (void)selectedColor:(NSColor *)color;
@end

/* NSGlassEffectContainerView */
@interface NSGlassEffectContainerView : NSView {
    NSView *_contentView;
    CGFloat _spacing;
}
- (NSView *)contentView;
- (void)setContentView:(NSView *)contentView;
- (CGFloat)spacing;
- (void)setSpacing:(CGFloat)spacing;
@end

/* NSMenuItemBadge */
typedef NS_ENUM(NSInteger, NSMenuItemBadgeType) {
    NSMenuItemBadgeTypeNone = 0,
    NSMenuItemBadgeTypeUpdates = 1,
    NSMenuItemBadgeTypeNewItems = 2,
    NSMenuItemBadgeTypeAlerts = 3
};

@interface NSMenuItemBadge : NSObject <NSCopying> {
    NSInteger _itemCount;
    NSMenuItemBadgeType _type;
    NSString *_stringValue;
}
+ (instancetype)updatesWithCount:(NSInteger)itemCount;
+ (instancetype)newItemsWithCount:(NSInteger)itemCount;
+ (instancetype)alertsWithCount:(NSInteger)itemCount;
- (instancetype)initWithCount:(NSInteger)itemCount type:(NSMenuItemBadgeType)type;
- (instancetype)initWithCount:(NSInteger)itemCount;
- (instancetype)initWithString:(NSString *)string;
- (NSInteger)itemCount;
- (NSMenuItemBadgeType)type;
- (NSString *)stringValue;
@end

/* NSMenuToolbarItem */
@interface NSMenuToolbarItem : NSToolbarItem {
    NSMenu *_menu;
    BOOL _showsIndicator;
}
- (NSMenu *)menu;
- (void)setMenu:(NSMenu *)menu;
- (BOOL)showsIndicator;
- (void)setShowsIndicator:(BOOL)showsIndicator;
@end

/* NSSharingServicePickerToolbarItem */
@protocol NSSharingServicePickerToolbarItemDelegate <NSObject>
- (NSArray *)itemsForSharingServicePickerToolbarItem:(id)pickerToolbarItem;
@end

@interface NSSharingServicePickerToolbarItem : NSToolbarItem {
    id _sharingDelegate;
}
- (id)delegate;
- (void)setDelegate:(id)delegate;
@end

/* NSSliderAccessory & NSSliderAccessoryBehavior */
@class NSSliderAccessory;

@interface NSSliderAccessoryBehavior : NSObject <NSCoding, NSCopying> {
    NSInteger _kind;
    id _target;
    SEL _action;
    void (^_handler)(NSSliderAccessory *);
}
+ (NSSliderAccessoryBehavior *)automaticBehavior;
+ (NSSliderAccessoryBehavior *)valueStepBehavior;
+ (NSSliderAccessoryBehavior *)valueResetBehavior;
+ (NSSliderAccessoryBehavior *)behaviorWithTarget:(id)target action:(SEL)action;
+ (NSSliderAccessoryBehavior *)behaviorWithHandler:(void (^)(NSSliderAccessory *))handler;
- (void)handleAction:(NSSliderAccessory *)sender;
@end

@interface NSSliderAccessory : NSObject <NSCoding> {
    NSImage *_image;
    NSSliderAccessoryBehavior *_behavior;
    BOOL _enabled;
}
+ (NSSliderAccessory *)accessoryWithImage:(NSImage *)image;
- (NSSliderAccessoryBehavior *)behavior;
- (void)setBehavior:(NSSliderAccessoryBehavior *)behavior;
- (BOOL)isEnabled;
- (void)setEnabled:(BOOL)enabled;
@end

/* NSSplitViewItemAccessoryViewController */
@interface NSSplitViewItemAccessoryViewController : NSViewController {
    BOOL _hidden;
    BOOL _automaticallyAppliesContentInsets;
}
- (BOOL)isHidden;
- (void)setHidden:(BOOL)hidden;
- (BOOL)automaticallyAppliesContentInsets;
- (void)setAutomaticallyAppliesContentInsets:(BOOL)flag;
@end

/* NSTabViewItem viewController convenience */
@interface NSTabViewItem (NSAppKitModernAdditions)
+ (instancetype)tabViewItemWithViewController:(NSViewController *)viewController;
- (NSViewController *)viewController;
- (void)setViewController:(NSViewController *)viewController;
@end

/* NSTabViewController */
typedef NS_ENUM(NSInteger, NSTabViewControllerTabStyle) {
    NSTabViewControllerTabStyleSegmentedControlOnTop = 0,
    NSTabViewControllerTabStyleSegmentedControlOnBottom = 1,
    NSTabViewControllerTabStyleToolbar = 2,
    NSTabViewControllerTabStyleUnspecified = -1
};

@interface NSTabViewController : NSViewController {
    NSTabViewControllerTabStyle _tabStyle;
    NSTabView *_tabView;
    NSUInteger _transitionOptions;
    BOOL _canPropagateSelectedChildViewControllerTitle;
    NSMutableArray *_tabViewItems;
    NSInteger _selectedTabViewItemIndex;
}
- (NSTabViewControllerTabStyle)tabStyle;
- (void)setTabStyle:(NSTabViewControllerTabStyle)tabStyle;
- (NSTabView *)tabView;
- (void)setTabView:(NSTabView *)tabView;
- (NSUInteger)transitionOptions;
- (void)setTransitionOptions:(NSUInteger)options;
- (BOOL)canPropagateSelectedChildViewControllerTitle;
- (void)setCanPropagateSelectedChildViewControllerTitle:(BOOL)flag;
- (NSArray *)tabViewItems;
- (void)setTabViewItems:(NSArray *)items;
- (NSInteger)selectedTabViewItemIndex;
- (void)setSelectedTabViewItemIndex:(NSInteger)index;
- (void)addTabViewItem:(NSTabViewItem *)tabViewItem;
- (void)insertTabViewItem:(NSTabViewItem *)tabViewItem atIndex:(NSInteger)index;
- (void)removeTabViewItem:(NSTabViewItem *)tabViewItem;
- (NSTabViewItem *)tabViewItemForViewController:(NSViewController *)viewController;
@end

/* NSTextInsertionIndicator */
typedef NS_ENUM(NSInteger, NSTextInsertionIndicatorDisplayMode) {
    NSTextInsertionIndicatorDisplayModeHidden = 0,
    NSTextInsertionIndicatorDisplayModeVisible = 1,
    NSTextInsertionIndicatorDisplayModeAutomatic = 100
};

typedef NS_OPTIONS(NSInteger, NSTextInsertionIndicatorAutomaticModeOptions) {
    NSTextInsertionIndicatorAutomaticModeOptionsShowEffectsView = 1 << 0,
    NSTextInsertionIndicatorAutomaticModeOptionsShowWhileTracking = 1 << 1
};

@interface NSTextInsertionIndicator : NSView {
    NSTextInsertionIndicatorDisplayMode _displayMode;
    NSColor *_color;
    NSTextInsertionIndicatorAutomaticModeOptions _automaticModeOptions;
    void (^_effectsViewInserter)(NSView *);
}
- (NSTextInsertionIndicatorDisplayMode)displayMode;
- (void)setDisplayMode:(NSTextInsertionIndicatorDisplayMode)mode;
- (NSColor *)color;
- (void)setColor:(NSColor *)color;
- (NSTextInsertionIndicatorAutomaticModeOptions)automaticModeOptions;
- (void)setAutomaticModeOptions:(NSTextInsertionIndicatorAutomaticModeOptions)options;
- (void (^)(NSView *))effectsViewInserter;
- (void)setEffectsViewInserter:(void (^)(NSView *))inserter;
@end

/* NSWritingToolsCoordinator */
typedef NS_ENUM(NSInteger, NSWritingToolsCoordinatorState) {
    NSWritingToolsCoordinatorStateInactive = 0,
    NSWritingToolsCoordinatorStateNoninteractive = 1,
    NSWritingToolsCoordinatorStateInteractiveResting = 2,
    NSWritingToolsCoordinatorStateInteractiveStreaming = 3
};

@interface NSWritingToolsCoordinator : NSObject {
    id _delegate;
    NSView *_view;
    NSView *_effectContainerView;
    NSView *_decorationContainerView;
    NSWritingToolsCoordinatorState _state;
    NSInteger _preferredBehavior;
    NSUInteger _preferredResultOptions;
    BOOL _includesTextListMarkers;
}
+ (BOOL)isWritingToolsAvailable;
- (instancetype)initWithDelegate:(id)delegate;
- (id)delegate;
- (NSView *)view;
- (NSView *)effectContainerView;
- (void)setEffectContainerView:(NSView *)view;
- (NSView *)decorationContainerView;
- (void)setDecorationContainerView:(NSView *)view;
- (NSWritingToolsCoordinatorState)state;
- (void)stopWritingTools;
- (NSInteger)preferredBehavior;
- (void)setPreferredBehavior:(NSInteger)behavior;
- (NSInteger)behavior;
- (NSUInteger)preferredResultOptions;
- (void)setPreferredResultOptions:(NSUInteger)options;
- (NSUInteger)resultOptions;
- (BOOL)includesTextListMarkers;
- (void)setIncludesTextListMarkers:(BOOL)flag;
- (void)updateRange:(NSRange)range
           withText:(NSAttributedString *)replacementText
             reason:(NSInteger)reason
    forContextWithIdentifier:(id)contextID;
- (void)updateForReflowedTextInContextWithIdentifier:(id)contextID;
@end
