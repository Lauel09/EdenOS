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

#import <AppKit/NSView.h>
#import <AppKit/NSView+AutoLayout.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSImageCell.h>
#import <AppKit/NSTableCellView.h>

@class NSSlider, NSSliderAccessory, NSColor, NSColorList, NSColorSpace;
@class NSTextField, NSImageView, NSNib;

APPKIT_EXPORT NSTouchBarItemIdentifier const NSTouchBarItemIdentifierCandidateList;
APPKIT_EXPORT NSImageName const NSImageNameTouchBarColorPickerFill;

typedef CGFloat NSSliderAccessoryWidth;
APPKIT_EXPORT const NSSliderAccessoryWidth NSSliderAccessoryWidthDefault;
APPKIT_EXPORT const NSSliderAccessoryWidth NSSliderAccessoryWidthWide;

@interface NSGroupTouchBarItem : NSTouchBarItem {
    NSTouchBar *_groupTouchBar;
    NSUserInterfaceLayoutDirection _groupUserInterfaceLayoutDirection;
    BOOL _prefersEqualWidths;
    CGFloat _preferredItemWidth;
    NSArray *_prioritizedCompressionOptions;
}

+ (instancetype)groupItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                  items:(NSArray *)items;
+ (instancetype)groupItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                  items:(NSArray *)items
              allowedCompressionOptions:(id)allowedCompressionOptions;
+ (instancetype)alertStyleGroupItemWithIdentifier:(NSTouchBarItemIdentifier)identifier;

- (NSTouchBar *)groupTouchBar;
- (void)setGroupTouchBar:(NSTouchBar *)touchBar;

- (void)setCustomizationLabel:(NSString *)label;

- (NSUserInterfaceLayoutDirection)groupUserInterfaceLayoutDirection;
- (void)setGroupUserInterfaceLayoutDirection:(NSUserInterfaceLayoutDirection)direction;

- (BOOL)prefersEqualWidths;
- (void)setPrefersEqualWidths:(BOOL)flag;

- (CGFloat)preferredItemWidth;
- (void)setPreferredItemWidth:(CGFloat)width;

- (id)effectiveCompressionOptions;
- (NSArray *)prioritizedCompressionOptions;
- (void)setPrioritizedCompressionOptions:(NSArray *)options;

@end

@interface NSSliderTouchBarItem : NSTouchBarItem {
    NSSlider *_slider;
    CGFloat _minimumSliderWidth;
    CGFloat _maximumSliderWidth;
    NSString *_label;
    NSSliderAccessory *_minimumValueAccessory;
    NSSliderAccessory *_maximumValueAccessory;
    NSSliderAccessoryWidth _valueAccessoryWidth;
    id _target;
    SEL _action;
}

- (NSSlider *)slider;
- (void)setSlider:(NSSlider *)slider;

- (double)doubleValue;
- (void)setDoubleValue:(double)value;

- (CGFloat)minimumSliderWidth;
- (void)setMinimumSliderWidth:(CGFloat)width;

- (CGFloat)maximumSliderWidth;
- (void)setMaximumSliderWidth:(CGFloat)width;

- (NSString *)label;
- (void)setLabel:(NSString *)label;

- (NSSliderAccessory *)minimumValueAccessory;
- (void)setMinimumValueAccessory:(NSSliderAccessory *)accessory;

- (NSSliderAccessory *)maximumValueAccessory;
- (void)setMaximumValueAccessory:(NSSliderAccessory *)accessory;

- (NSSliderAccessoryWidth)valueAccessoryWidth;
- (void)setValueAccessoryWidth:(NSSliderAccessoryWidth)width;

- (id)target;
- (void)setTarget:(id)target;

- (SEL)action;
- (void)setAction:(SEL)action;

- (void)setCustomizationLabel:(NSString *)label;

@end

@interface NSColorPickerTouchBarItem : NSTouchBarItem {
    NSColor *_color;
    BOOL _showsAlpha;
    NSArray *_allowedColorSpaces;
    NSColorList *_colorList;
    id _target;
    SEL _action;
    BOOL _enabled;
    NSImage *_buttonImage;
}

+ (instancetype)colorPickerWithIdentifier:(NSTouchBarItemIdentifier)identifier;
+ (instancetype)textColorPickerWithIdentifier:(NSTouchBarItemIdentifier)identifier;
+ (instancetype)strokeColorPickerWithIdentifier:(NSTouchBarItemIdentifier)identifier;
+ (instancetype)colorPickerWithIdentifier:(NSTouchBarItemIdentifier)identifier
                              buttonImage:(NSImage *)image;

- (NSColor *)color;
- (void)setColor:(NSColor *)color;

- (BOOL)showsAlpha;
- (void)setShowsAlpha:(BOOL)showsAlpha;

- (NSArray *)allowedColorSpaces;
- (void)setAllowedColorSpaces:(NSArray *)spaces;

- (NSColorList *)colorList;
- (void)setColorList:(NSColorList *)colorList;

- (void)setCustomizationLabel:(NSString *)label;

- (id)target;
- (void)setTarget:(id)target;

- (SEL)action;
- (void)setAction:(SEL)action;

- (BOOL)isEnabled;
- (void)setEnabled:(BOOL)enabled;

@end

@class NSCandidateListTouchBarItem;

@protocol NSCandidateListTouchBarItemDelegate <NSObject>
@optional
- (void)candidateListTouchBarItem:(NSCandidateListTouchBarItem *)anItem
    beginSelectingCandidateAtIndex:(NSInteger)index;
- (void)candidateListTouchBarItem:(NSCandidateListTouchBarItem *)anItem
    changeSelectionFromCandidateAtIndex:(NSInteger)previousIndex
                                toIndex:(NSInteger)index;
- (void)candidateListTouchBarItem:(NSCandidateListTouchBarItem *)anItem
    endSelectingCandidateAtIndex:(NSInteger)index;
- (void)candidateListTouchBarItem:(NSCandidateListTouchBarItem *)anItem
    changedCandidateListVisibility:(BOOL)isVisible;
@end

@interface NSCandidateListTouchBarItem : NSTouchBarItem {
    NSView *_client;
    id<NSCandidateListTouchBarItemDelegate> _delegate;
    BOOL _collapsed;
    BOOL _allowsCollapsing;
    BOOL _candidateListVisible;
    BOOL _allowsTextInputContextCandidates;
    NSAttributedString * (^_attributedStringForCandidate)(id candidate, NSInteger index);
    NSArray *_candidates;
}

- (NSView *)client;
- (void)setClient:(NSView *)client;

- (id<NSCandidateListTouchBarItemDelegate>)delegate;
- (void)setDelegate:(id<NSCandidateListTouchBarItemDelegate>)delegate;

- (BOOL)isCollapsed;
- (void)setCollapsed:(BOOL)collapsed;

- (BOOL)allowsCollapsing;
- (void)setAllowsCollapsing:(BOOL)allowsCollapsing;

- (BOOL)isCandidateListVisible;
- (void)updateWithInsertionPointVisibility:(BOOL)isVisible;

- (BOOL)allowsTextInputContextCandidates;
- (void)setAllowsTextInputContextCandidates:(BOOL)flag;

- (NSAttributedString * (^)(id candidate, NSInteger index))attributedStringForCandidate;
- (void)setAttributedStringForCandidate:(NSAttributedString * (^)(id candidate, NSInteger index))block;

- (NSArray *)candidates;
- (void)setCandidates:(NSArray *)candidates
     forSelectedRange:(NSRange)selectedRange
             inString:(NSString *)originalString;

- (void)setCustomizationLabel:(NSString *)label;

@end

@interface NSView (NSCandidateListTouchBarItem)
- (NSCandidateListTouchBarItem *)candidateListTouchBarItem;
@end

/* --- NSScrubber and companion classes --- */

@class NSScrubber, NSScrubberItemView, NSScrubberSelectionView;
@class NSScrubberLayout, NSScrubberFlowLayout, NSScrubberLayoutAttributes;

typedef NS_ENUM(NSInteger, NSScrubberMode) {
    NSScrubberModeFixed = 0,
    NSScrubberModeFree = 1
};

typedef NS_ENUM(NSInteger, NSScrubberAlignment) {
    NSScrubberAlignmentNone = 0,
    NSScrubberAlignmentLeading = 1,
    NSScrubberAlignmentTrailing = 2,
    NSScrubberAlignmentCenter = 3
};

@protocol NSScrubberDataSource <NSObject>
@required
- (NSInteger)numberOfItemsForScrubber:(NSScrubber *)scrubber;
- (NSScrubberItemView *)scrubber:(NSScrubber *)scrubber viewForItemAtIndex:(NSInteger)index;
@end

@protocol NSScrubberDelegate <NSObject>
@optional
- (void)scrubber:(NSScrubber *)scrubber didSelectItemAtIndex:(NSInteger)selectedIndex;
- (void)scrubber:(NSScrubber *)scrubber didHighlightItemAtIndex:(NSInteger)highlightedIndex;
- (void)scrubber:(NSScrubber *)scrubber didChangeVisibleRange:(NSRange)visibleRange;
- (void)didBeginInteractingWithScrubber:(NSScrubber *)scrubber;
- (void)didFinishInteractingWithScrubber:(NSScrubber *)scrubber;
- (void)didCancelInteractingWithScrubber:(NSScrubber *)scrubber;
@end

@protocol NSScrubberFlowLayoutDelegate <NSScrubberDelegate>
@optional
- (NSSize)scrubber:(NSScrubber *)scrubber
            layout:(NSScrubberFlowLayout *)layout
sizeForItemAtIndex:(NSInteger)itemIndex;
@end

@interface NSScrubberLayoutAttributes : NSObject <NSCopying> {
    NSInteger _itemIndex;
    NSRect _frame;
    CGFloat _alpha;
}

+ (instancetype)layoutAttributesForItemAtIndex:(NSInteger)index;

- (NSInteger)itemIndex;
- (void)setItemIndex:(NSInteger)itemIndex;

- (NSRect)frame;
- (void)setFrame:(NSRect)frame;

- (CGFloat)alpha;
- (void)setAlpha:(CGFloat)alpha;

@end

@interface NSScrubberLayout : NSObject <NSCoding> {
    NSScrubber *_scrubber;
}

+ (Class)layoutAttributesClass;

- (NSScrubber *)scrubber;
- (NSRect)visibleRect;

- (void)invalidateLayout;
- (void)prepareLayout;
- (NSSize)scrubberContentSize;
- (NSScrubberLayoutAttributes *)layoutAttributesForItemAtIndex:(NSInteger)index;
- (NSSet *)layoutAttributesForItemsInRect:(NSRect)rect;

- (BOOL)shouldInvalidateLayoutForSelectionChange;
- (BOOL)shouldInvalidateLayoutForHighlightChange;
- (BOOL)shouldInvalidateLayoutForChangeFromVisibleRect:(NSRect)fromVisibleRect
                                         toVisibleRect:(NSRect)toVisibleRect;
- (BOOL)automaticallyMirrorsInRightToLeftLayout;

@end

@interface NSScrubberFlowLayout : NSScrubberLayout {
    CGFloat _itemSpacing;
    NSSize _itemSize;
}

- (CGFloat)itemSpacing;
- (void)setItemSpacing:(CGFloat)spacing;

- (NSSize)itemSize;
- (void)setItemSize:(NSSize)size;

- (void)invalidateLayoutForItemsAtIndexes:(NSIndexSet *)invalidItemIndexes;

@end

@interface NSScrubberProportionalLayout : NSScrubberLayout {
    NSInteger _numberOfVisibleItems;
}

- (instancetype)initWithNumberOfVisibleItems:(NSInteger)numberOfVisibleItems;

- (NSInteger)numberOfVisibleItems;
- (void)setNumberOfVisibleItems:(NSInteger)count;

@end

@interface NSScrubberArrangedView : NSView {
    BOOL _selected;
    BOOL _highlighted;
}

- (BOOL)isSelected;
- (void)setSelected:(BOOL)selected;

- (BOOL)isHighlighted;
- (void)setHighlighted:(BOOL)highlighted;

- (void)applyLayoutAttributes:(NSScrubberLayoutAttributes *)layoutAttributes;

@end

@interface NSScrubberSelectionView : NSScrubberArrangedView
@end

@interface NSScrubberItemView : NSScrubberArrangedView
@end

@interface NSScrubberTextItemView : NSScrubberItemView {
    NSTextField *_textField;
}

- (NSTextField *)textField;
- (NSString *)title;
- (void)setTitle:(NSString *)title;

@end

@interface NSScrubberImageItemView : NSScrubberItemView {
    NSImageView *_imageView;
    NSImageAlignment _imageAlignment;
}

- (NSImageView *)imageView;
- (NSImage *)image;
- (void)setImage:(NSImage *)image;
- (NSImageAlignment)imageAlignment;
- (void)setImageAlignment:(NSImageAlignment)alignment;

@end

@interface NSScrubberSelectionStyle : NSObject <NSCoding>

+ (NSScrubberSelectionStyle *)outlineOverlayStyle;
+ (NSScrubberSelectionStyle *)roundedBackgroundStyle;

- (NSScrubberSelectionView *)makeSelectionView;

@end

@interface NSScrubber : NSView {
    id<NSScrubberDataSource> _dataSource;
    id<NSScrubberDelegate> _delegate;
    NSScrubberLayout *_scrubberLayout;
    NSInteger _numberOfItems;
    NSInteger _highlightedIndex;
    NSInteger _selectedIndex;
    NSScrubberMode _mode;
    NSScrubberAlignment _itemAlignment;
    BOOL _continuous;
    BOOL _floatsSelectionViews;
    NSScrubberSelectionStyle *_selectionBackgroundStyle;
    NSScrubberSelectionStyle *_selectionOverlayStyle;
    BOOL _showsArrowButtons;
    BOOL _showsAdditionalContentIndicators;
    NSColor *_backgroundColor;
    NSView *_backgroundView;
    NSMutableDictionary *_registeredClasses;
    NSMutableDictionary *_registeredNibs;
    NSMutableDictionary *_reuseQueue;
    NSMutableDictionary *_visibleItems;
}

- (id<NSScrubberDataSource>)dataSource;
- (void)setDataSource:(id<NSScrubberDataSource>)dataSource;

- (id<NSScrubberDelegate>)delegate;
- (void)setDelegate:(id<NSScrubberDelegate>)delegate;

- (NSScrubberLayout *)scrubberLayout;
- (void)setScrubberLayout:(NSScrubberLayout *)layout;

- (NSInteger)numberOfItems;
- (NSInteger)highlightedIndex;

- (NSInteger)selectedIndex;
- (void)setSelectedIndex:(NSInteger)selectedIndex;

- (NSScrubberMode)mode;
- (void)setMode:(NSScrubberMode)mode;

- (NSScrubberAlignment)itemAlignment;
- (void)setItemAlignment:(NSScrubberAlignment)alignment;

- (BOOL)isContinuous;
- (void)setContinuous:(BOOL)continuous;

- (BOOL)floatsSelectionViews;
- (void)setFloatsSelectionViews:(BOOL)flag;

- (NSScrubberSelectionStyle *)selectionBackgroundStyle;
- (void)setSelectionBackgroundStyle:(NSScrubberSelectionStyle *)style;

- (NSScrubberSelectionStyle *)selectionOverlayStyle;
- (void)setSelectionOverlayStyle:(NSScrubberSelectionStyle *)style;

- (BOOL)showsArrowButtons;
- (void)setShowsArrowButtons:(BOOL)flag;

- (BOOL)showsAdditionalContentIndicators;
- (void)setShowsAdditionalContentIndicators:(BOOL)flag;

- (NSColor *)backgroundColor;
- (void)setBackgroundColor:(NSColor *)color;

- (NSView *)backgroundView;
- (void)setBackgroundView:(NSView *)view;

- (void)reloadData;
- (void)performSequentialBatchUpdates:(void (^)(void))updateBlock;
- (void)insertItemsAtIndexes:(NSIndexSet *)indexes;
- (void)removeItemsAtIndexes:(NSIndexSet *)indexes;
- (void)reloadItemsAtIndexes:(NSIndexSet *)indexes;
- (void)moveItemAtIndex:(NSInteger)oldIndex toIndex:(NSInteger)newIndex;

- (void)scrollItemAtIndex:(NSInteger)index toAlignment:(NSScrubberAlignment)alignment;
- (NSScrubberItemView *)itemViewForItemAtIndex:(NSInteger)index;

- (void)registerClass:(Class)itemViewClass
    forItemIdentifier:(NSUserInterfaceItemIdentifier)itemIdentifier;
- (void)registerNib:(NSNib *)nib
  forItemIdentifier:(NSUserInterfaceItemIdentifier)itemIdentifier;
- (NSScrubberItemView *)makeItemWithIdentifier:(NSUserInterfaceItemIdentifier)itemIdentifier
                                         owner:(id)owner;

@end

typedef NS_OPTIONS(NSUInteger, NSTouchPhase) {
    NSTouchPhaseBegan = 1U << 0,
    NSTouchPhaseMoved = 1U << 1,
    NSTouchPhaseStationary = 1U << 2,
    NSTouchPhaseEnded = 1U << 3,
    NSTouchPhaseCancelled = 1U << 4,
    NSTouchPhaseTouching = NSTouchPhaseBegan | NSTouchPhaseMoved | NSTouchPhaseStationary,
    NSTouchPhaseAny = NSUIntegerMax
};

typedef NS_ENUM(NSInteger, NSTouchType) {
    NSTouchTypeDirect = 0,
    NSTouchTypeIndirect = 1
};

typedef NS_OPTIONS(NSUInteger, NSTouchTypeMask) {
    NSTouchTypeMaskDirect = (1U << NSTouchTypeDirect),
    NSTouchTypeMaskIndirect = (1U << NSTouchTypeIndirect)
};

@interface NSTouch : NSObject <NSCopying> {
    id<NSObject, NSCopying> _identity;
    NSTouchPhase _phase;
    NSPoint _normalizedPosition;
    BOOL _resting;
    id _device;
    NSSize _deviceSize;
    NSTouchType _type;
}

- (id<NSObject, NSCopying>)identity;
- (NSTouchPhase)phase;
- (NSPoint)normalizedPosition;
- (BOOL)isResting;
- (id)device;
- (NSSize)deviceSize;
- (NSTouchType)type;
- (NSPoint)locationInView:(NSView *)view;
- (NSPoint)previousLocationInView:(NSView *)view;

@end
