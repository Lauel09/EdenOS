/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSStackView.h -- Clean-room AppKit NSStackView backed by Auto Layout.
 */

#import <AppKit/NSView.h>
#import <AppKit/NSView+AutoLayout.h>

typedef NSInteger NSUserInterfaceLayoutOrientation;
enum {
    NSUserInterfaceLayoutOrientationHorizontal = 0,
    NSUserInterfaceLayoutOrientationVertical   = 1
};

typedef NSInteger NSStackViewGravity;
enum {
    NSStackViewGravityTop      = 1,
    NSStackViewGravityLeading  = 1,
    NSStackViewGravityCenter   = 2,
    NSStackViewGravityBottom   = 3,
    NSStackViewGravityTrailing = 3
};

typedef NSInteger NSStackViewDistribution;
enum {
    NSStackViewDistributionGravityAreas     = -1,
    NSStackViewDistributionFill             = 0,
    NSStackViewDistributionFillEqually      = 1,
    NSStackViewDistributionFillProportionally = 2,
    NSStackViewDistributionEqualSpacing     = 3,
    NSStackViewDistributionEqualCentering   = 4
};

#import <Foundation/NSGeometry.h>

APPKIT_EXPORT
@interface NSStackView : NSView {
    NSMutableArray *_arrangedSubviews;
    NSUserInterfaceLayoutOrientation _orientation;
    NSLayoutAttribute _alignment;
    NSStackViewDistribution _distribution;
    CGFloat _spacing;
    NSEdgeInsets _edgeInsets;
}

+ (instancetype)stackViewWithViews:(NSArray *)views;

- (NSArray *)arrangedSubviews;
- (void)addArrangedSubview:(NSView *)view;
- (void)insertArrangedSubview:(NSView *)view atIndex:(NSInteger)index;
- (void)removeArrangedSubview:(NSView *)view;
- (void)addView:(NSView *)aView inGravity:(NSStackViewGravity)gravity;
- (NSArray *)viewsInGravity:(NSStackViewGravity)gravity;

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

@end
