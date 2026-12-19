/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSView+AutoLayout.h -- AppKit Auto Layout integration backed by CoreAutoLayout.
 */

#import <AppKit/NSView.h>
#import <CoreAutoLayout/CoreAutoLayout.h>

@interface NSView (NSAutoLayout)

- (BOOL)translatesAutoresizingMaskIntoConstraints;
- (void)setTranslatesAutoresizingMaskIntoConstraints:(BOOL)flag;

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
- (void)layout;
- (void)layoutSubtreeIfNeeded;
- (NSSize)fittingSize;

/* CoreAutoLayout NSLayoutConstraint.active hook */
- (void)_edenInstallConstraint:(NSLayoutConstraint *)constraint;
- (void)_edenUninstallConstraint:(NSLayoutConstraint *)constraint;

@end
