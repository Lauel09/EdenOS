/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSStackView.h -- AppKit Cassowary-backed NSStackView.
 */

#import <AppKit/NSView.h>
#import <AppKit/NSView+AutoLayout.h>
#import <CoreAutoLayout/CoreAutoLayout.h>

#ifndef EDEN_NS_USER_INTERFACE_LAYOUT_ORIENTATION_DEFINED
#define EDEN_NS_USER_INTERFACE_LAYOUT_ORIENTATION_DEFINED
typedef NS_ENUM(NSInteger, NSUserInterfaceLayoutOrientation) {
    NSUserInterfaceLayoutOrientationHorizontal = 0,
    NSUserInterfaceLayoutOrientationVertical   = 1
};
#endif

typedef NS_ENUM(NSInteger, NSStackViewGravity) {
    NSStackViewGravityTop      = 1,
    NSStackViewGravityLeading  = 1,
    NSStackViewGravityCenter   = 2,
    NSStackViewGravityBottom   = 3,
    NSStackViewGravityTrailing = 3
};

typedef NS_ENUM(NSInteger, NSStackViewDistribution) {
    NSStackViewDistributionGravityAreas      = -1,
    NSStackViewDistributionFill              = 0,
    NSStackViewDistributionFillEqually       = 1,
    NSStackViewDistributionFillProportionally = 2,
    NSStackViewDistributionEqualSpacing      = 3,
    NSStackViewDistributionEqualCentering    = 4
};

typedef float NSStackViewVisibilityPriority;
static const NSStackViewVisibilityPriority NSStackViewVisibilityPriorityMustHold             = 1000.0f;
static const NSStackViewVisibilityPriority NSStackViewVisibilityPriorityDetachOnlyIfNecessary = 900.0f;
static const NSStackViewVisibilityPriority NSStackViewVisibilityPriorityNotVisible           = 0.0f;

extern const CGFloat NSStackViewSpacingUseDefault;

@interface NSStackView : NSView {
    NSUserInterfaceLayoutOrientation _orientation;
    NSLayoutAttribute                _alignment;
    NSStackViewDistribution          _distribution;
    CGFloat                          _spacing;
    NSEdgeInsets                     _edgeInsets;
    BOOL                             _detachesHiddenViews;

    NSLayoutPriority                 _huggingH;
    NSLayoutPriority                 _huggingV;
    NSLayoutPriority                 _clippingH;
    NSLayoutPriority                 _clippingV;

    NSMutableArray                  *_leadingViews;
    NSMutableArray                  *_centerViews;
    NSMutableArray                  *_trailingViews;
    NSMutableDictionary             *_customSpacing;      /* NSValue(ptr) -> NSNumber(double) */
    NSMutableDictionary             *_visibilityPriority; /* NSValue(ptr) -> NSNumber(float) */

    NSMutableArray                  *_managedConstraints;
    NSMutableArray                  *_spacerGuides;
    NSMutableArray                  *_detachedViews;
}

+ (instancetype)stackViewWithViews:(NSArray *)views;

- (NSUserInterfaceLayoutOrientation)orientation;
- (void)setOrientation:(NSUserInterfaceLayoutOrientation)orientation;

- (NSLayoutAttribute)alignment;
- (void)setAlignment:(NSLayoutAttribute)alignment;

- (NSStackViewDistribution)distribution;
- (void)setDistribution:(NSStackViewDistribution)distribution;

- (CGFloat)spacing;
- (void)setSpacing:(CGFloat)spacing;

- (NSEdgeInsets)edgeInsets;
- (void)setEdgeInsets:(NSEdgeInsets)insets;

- (BOOL)detachesHiddenViews;
- (void)setDetachesHiddenViews:(BOOL)flag;

- (BOOL)hasEqualSpacing;
- (void)setHasEqualSpacing:(BOOL)flag;

- (void)addView:(NSView *)view inGravity:(NSStackViewGravity)gravity;
- (void)insertView:(NSView *)view atIndex:(NSUInteger)index inGravity:(NSStackViewGravity)gravity;
- (void)removeView:(NSView *)view;
- (NSArray *)viewsInGravity:(NSStackViewGravity)gravity;
- (void)setViews:(NSArray *)views inGravity:(NSStackViewGravity)gravity;
- (NSArray *)views;
- (NSArray *)detachedViews;

- (void)addArrangedSubview:(NSView *)view;
- (void)insertArrangedSubview:(NSView *)view atIndex:(NSUInteger)index;
- (void)removeArrangedSubview:(NSView *)view;
- (NSArray *)arrangedSubviews;

- (void)setCustomSpacing:(CGFloat)spacing afterView:(NSView *)view;
- (CGFloat)customSpacingAfterView:(NSView *)view;

- (NSLayoutPriority)huggingPriorityForOrientation:(NSLayoutConstraintOrientation)orientation;
- (void)setHuggingPriority:(NSLayoutPriority)huggingPriority forOrientation:(NSLayoutConstraintOrientation)orientation;

- (NSLayoutPriority)clippingResistancePriorityForOrientation:(NSLayoutConstraintOrientation)orientation;
- (void)setClippingResistancePriority:(NSLayoutPriority)clippingResistancePriority forOrientation:(NSLayoutConstraintOrientation)orientation;

- (void)setVisibilityPriority:(NSStackViewVisibilityPriority)priority forView:(NSView *)view;
- (NSStackViewVisibilityPriority)visibilityPriorityForView:(NSView *)view;

@end
