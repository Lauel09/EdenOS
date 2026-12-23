/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKitExport.h>

@class NSView, NSViewController, NSImage, NSGestureRecognizer;

typedef NSString *NSTouchBarCustomizationIdentifier;
typedef NSString *NSTouchBarItemIdentifier;
typedef float NSTouchBarItemPriority;

APPKIT_EXPORT NSTouchBarItemIdentifier const NSTouchBarItemIdentifierCharacterPicker;
APPKIT_EXPORT NSTouchBarItemIdentifier const NSTouchBarItemIdentifierFixedSpaceLarge;
APPKIT_EXPORT NSTouchBarItemIdentifier const NSTouchBarItemIdentifierFixedSpaceSmall;
APPKIT_EXPORT NSTouchBarItemIdentifier const NSTouchBarItemIdentifierFlexibleSpace;
APPKIT_EXPORT NSTouchBarItemIdentifier const NSTouchBarItemIdentifierOtherItemsProxy;

@class NSTouchBar, NSTouchBarItem;

@protocol NSTouchBarDelegate <NSObject>
@optional
- (NSTouchBarItem *)touchBar:(NSTouchBar *)touchBar makeItemForIdentifier:(NSTouchBarItemIdentifier)identifier;
@end

@interface NSTouchBar : NSObject <NSCoding> {
    NSTouchBarCustomizationIdentifier _customizationIdentifier;
    NSArray *_customizationAllowedItemIdentifiers;
    NSArray *_customizationRequiredItemIdentifiers;
    NSArray *_defaultItemIdentifiers;
    NSArray *_itemIdentifiers;
    NSTouchBarItemIdentifier _principalItemIdentifier;
    NSTouchBarItemIdentifier _escapeKeyReplacementItemIdentifier;
    NSSet *_templateItems;
    id<NSTouchBarDelegate> _delegate;
}

- (NSTouchBarCustomizationIdentifier)customizationIdentifier;
- (void)setCustomizationIdentifier:(NSTouchBarCustomizationIdentifier)identifier;

- (NSArray *)customizationAllowedItemIdentifiers;
- (void)setCustomizationAllowedItemIdentifiers:(NSArray *)identifiers;

- (NSArray *)customizationRequiredItemIdentifiers;
- (void)setCustomizationRequiredItemIdentifiers:(NSArray *)identifiers;

- (NSArray *)defaultItemIdentifiers;
- (void)setDefaultItemIdentifiers:(NSArray *)identifiers;

- (NSArray *)itemIdentifiers;

- (NSTouchBarItemIdentifier)principalItemIdentifier;
- (void)setPrincipalItemIdentifier:(NSTouchBarItemIdentifier)identifier;

- (NSTouchBarItemIdentifier)escapeKeyReplacementItemIdentifier;
- (void)setEscapeKeyReplacementItemIdentifier:(NSTouchBarItemIdentifier)identifier;

- (NSSet *)templateItems;
- (void)setTemplateItems:(NSSet *)items;

- (id<NSTouchBarDelegate>)delegate;
- (void)setDelegate:(id<NSTouchBarDelegate>)delegate;

- (BOOL)isVisible;

- (NSTouchBarItem *)itemForIdentifier:(NSTouchBarItemIdentifier)identifier;

@end

@interface NSTouchBarItem : NSObject <NSCoding> {
    NSTouchBarItemIdentifier _identifier;
    NSTouchBarItemPriority _visibilityPriority;
    NSView *_view;
    NSViewController *_viewController;
    NSString *_customizationLabel;
}

- (instancetype)initWithIdentifier:(NSTouchBarItemIdentifier)identifier;

- (NSTouchBarItemIdentifier)identifier;

- (NSTouchBarItemPriority)visibilityPriority;
- (void)setVisibilityPriority:(NSTouchBarItemPriority)priority;

- (NSView *)view;
- (NSViewController *)viewController;
- (NSString *)customizationLabel;
- (BOOL)isVisible;

@end

@interface NSCustomTouchBarItem : NSTouchBarItem

- (void)setView:(NSView *)view;
- (void)setViewController:(NSViewController *)viewController;
- (void)setCustomizationLabel:(NSString *)label;

@end

@interface NSPopoverTouchBarItem : NSTouchBarItem {
    NSTouchBar *_popoverTouchBar;
    NSView *_collapsedRepresentation;
    NSImage *_collapsedRepresentationImage;
    NSString *_collapsedRepresentationLabel;
    NSTouchBar *_pressAndHoldTouchBar;
    BOOL _showsCloseButton;
}

- (NSTouchBar *)popoverTouchBar;
- (void)setPopoverTouchBar:(NSTouchBar *)touchBar;

- (void)setCustomizationLabel:(NSString *)label;

- (NSView *)collapsedRepresentation;
- (void)setCollapsedRepresentation:(NSView *)view;

- (NSImage *)collapsedRepresentationImage;
- (void)setCollapsedRepresentationImage:(NSImage *)image;

- (NSString *)collapsedRepresentationLabel;
- (void)setCollapsedRepresentationLabel:(NSString *)label;

- (NSTouchBar *)pressAndHoldTouchBar;
- (void)setPressAndHoldTouchBar:(NSTouchBar *)touchBar;

- (BOOL)showsCloseButton;
- (void)setShowsCloseButton:(BOOL)flag;

- (void)showPopover:(id)sender;
- (void)dismissPopover:(id)sender;
- (NSGestureRecognizer *)makeStandardActivatePopoverGestureRecognizer;

@end

#import <AppKit/NSResponder.h>
#import <AppKit/NSApplication.h>

@protocol NSTouchBarProvider <NSObject>
@required
- (NSTouchBar *)touchBar;
@end

@interface NSResponder (NSTouchBarProvider) <NSTouchBarProvider>
- (NSTouchBar *)touchBar;
- (void)setTouchBar:(NSTouchBar *)touchBar;
- (NSTouchBar *)makeTouchBar;
@end

@interface NSApplication (NSTouchBarCustomization)
- (BOOL)isAutomaticCustomizeTouchBarMenuItemEnabled;
- (void)setAutomaticCustomizeTouchBarMenuItemEnabled:(BOOL)flag;
- (void)toggleTouchBarCustomizationPalette:(id)sender;
@end

typedef NS_ENUM(NSInteger, NSHapticFeedbackPattern) {
    NSHapticFeedbackPatternGeneric = 0,
    NSHapticFeedbackPatternAlignment = 1,
    NSHapticFeedbackPatternLevelChange = 2
};

typedef NS_ENUM(NSUInteger, NSHapticFeedbackPerformanceTime) {
    NSHapticFeedbackPerformanceTimeDefault = 0,
    NSHapticFeedbackPerformanceTimeNow = 1,
    NSHapticFeedbackPerformanceTimeDrawCompleted = 2
};

@protocol NSHapticFeedbackPerformer <NSObject>
@required
- (void)performFeedbackPattern:(NSHapticFeedbackPattern)pattern
               performanceTime:(NSHapticFeedbackPerformanceTime)performanceTime;
@end

@interface NSHapticFeedbackManager : NSObject
+ (id<NSHapticFeedbackPerformer>)defaultPerformer;
@end

@class NSMenuItem;
@protocol NSSharingServicePickerDelegate;
@class NSSharingServicePickerTouchBarItem;

@protocol NSSharingServicePickerTouchBarItemDelegate <NSSharingServicePickerDelegate>
@required
- (NSArray *)itemsForSharingServicePickerTouchBarItem:
    (NSSharingServicePickerTouchBarItem *)pickerTouchBarItem;
@end

@interface NSSharingServicePickerTouchBarItem : NSTouchBarItem {
    id<NSSharingServicePickerTouchBarItemDelegate> _delegate;
    BOOL _enabled;
    id _activityItemsConfiguration;
    NSString *_buttonTitle;
    NSImage *_buttonImage;
    NSMenuItem *_menuFormRepresentation;
}

- (id<NSSharingServicePickerTouchBarItemDelegate>)delegate;
- (void)setDelegate:(id<NSSharingServicePickerTouchBarItemDelegate>)delegate;

- (BOOL)isEnabled;
- (void)setEnabled:(BOOL)enabled;

- (id)activityItemsConfiguration;
- (void)setActivityItemsConfiguration:(id)activityItemsConfiguration;

- (NSString *)buttonTitle;
- (void)setButtonTitle:(NSString *)buttonTitle;

- (NSImage *)buttonImage;
- (void)setButtonImage:(NSImage *)buttonImage;

- (NSMenuItem *)menuFormRepresentation;
- (void)setMenuFormRepresentation:(NSMenuItem *)menuFormRepresentation;

@end
