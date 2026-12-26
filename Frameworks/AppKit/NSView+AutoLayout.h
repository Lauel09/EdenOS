/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSView+AutoLayout.h -- AppKit Auto Layout integration backed by
 * persistent CoreAutoLayout (starwing/amoeba) NSISEngine.
 */

#import <AppKit/NSView.h>
#import <CoreAutoLayout/CoreAutoLayout.h>

#ifndef EDEN_NS_USER_INTERFACE_LAYOUT_DIRECTION_DEFINED
#define EDEN_NS_USER_INTERFACE_LAYOUT_DIRECTION_DEFINED
typedef NS_ENUM(NSInteger, NSUserInterfaceLayoutDirection) {
    NSUserInterfaceLayoutDirectionLeftToRight = 0,
    NSUserInterfaceLayoutDirectionRightToLeft = 1
};
#endif

@interface NSView (NSAutoLayout)

- (BOOL)translatesAutoresizingMaskIntoConstraints;
- (void)setTranslatesAutoresizingMaskIntoConstraints:(BOOL)flag;

- (NSUserInterfaceLayoutDirection)userInterfaceLayoutDirection;
- (void)setUserInterfaceLayoutDirection:(NSUserInterfaceLayoutDirection)direction;

- (NSEdgeInsets)alignmentRectInsets;
- (NSRect)alignmentRectForFrame:(NSRect)frame;
- (NSRect)frameForAlignmentRect:(NSRect)alignmentRect;

- (CGFloat)firstBaselineOffsetFromTop;
- (CGFloat)lastBaselineOffsetFromBottom;

- (NSArray *)constraints;
- (void)addConstraint:(NSLayoutConstraint *)constraint;
- (void)addConstraints:(NSArray *)constraints;
- (void)removeConstraint:(NSLayoutConstraint *)constraint;
- (void)removeConstraints:(NSArray *)constraints;

- (NSLayoutXAxisAnchor *)leadingAnchor;
- (NSLayoutXAxisAnchor *)trailingAnchor;
- (NSLayoutXAxisAnchor *)leftAnchor;
- (NSLayoutXAxisAnchor *)rightAnchor;
- (NSLayoutYAxisAnchor *)topAnchor;
- (NSLayoutYAxisAnchor *)bottomAnchor;
- (NSLayoutDimension *)widthAnchor;
- (NSLayoutDimension *)heightAnchor;
- (NSLayoutXAxisAnchor *)centerXAnchor;
- (NSLayoutYAxisAnchor *)centerYAnchor;
- (NSLayoutYAxisAnchor *)firstBaselineAnchor;
- (NSLayoutYAxisAnchor *)lastBaselineAnchor;

- (NSSize)intrinsicContentSize;
- (void)invalidateIntrinsicContentSize;
- (NSLayoutPriority)contentHuggingPriorityForOrientation:(NSLayoutConstraintOrientation)orientation;
- (void)setContentHuggingPriority:(NSLayoutPriority)priority forOrientation:(NSLayoutConstraintOrientation)orientation;
- (NSLayoutPriority)contentCompressionResistancePriorityForOrientation:(NSLayoutConstraintOrientation)orientation;
- (void)setContentCompressionResistancePriority:(NSLayoutPriority)priority forOrientation:(NSLayoutConstraintOrientation)orientation;

- (BOOL)needsLayout;
- (void)setNeedsLayout:(BOOL)flag;
- (BOOL)needsUpdateConstraints;
- (void)setNeedsUpdateConstraints:(BOOL)flag;
- (void)updateConstraints;
- (void)updateConstraintsIfNeeded;
- (void)updateConstraintsForSubtreeIfNeeded;
- (void)layout;
- (void)layoutSubtreeIfNeeded;
- (NSSize)fittingSize;

- (BOOL)hasAmbiguousLayout;
- (NSArray *)constraintsAffectingLayoutForOrientation:(NSLayoutConstraintOrientation)orientation;

/* Internal CoreAutoLayout & NSWindow integration hooks */
- (void)_edenInstallConstraint:(NSLayoutConstraint *)constraint;
- (void)_edenUninstallConstraint:(NSLayoutConstraint *)constraint;
- (void)_edenConstraintConstantDidChange:(NSLayoutConstraint *)constraint;
- (void)_edenLayoutGuidesDidChange;
- (void)_edenLiveResizeToSize:(NSSize)newSize;
- (void)_edenTeardownLayoutEngine;
- (void)_edenRemoveConstraintsReferencingSubtreeFromAncestors:(NSView *)oldSuperview;
- (void)_edenCleanupAutoLayoutOnDealloc;
- (NSISEngine *)_edenLayoutEngine;

@end
