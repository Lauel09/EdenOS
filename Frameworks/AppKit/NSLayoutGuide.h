/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSLayoutGuide.h -- AppKit virtual layout region participating directly in
 * the owning NSView's persistent NSISEngine without creating an NSView.
 */

#import <AppKit/NSView.h>
#import <CoreAutoLayout/CoreAutoLayout.h>

@interface NSLayoutGuide : NSObject <NSCoding> {
    NSRect    _frame;
    NSView   *_owningView; /* weak / non-retaining */
    NSString *_identifier;

    NSLayoutXAxisAnchor *_leadingAnchor;
    NSLayoutXAxisAnchor *_trailingAnchor;
    NSLayoutXAxisAnchor *_leftAnchor;
    NSLayoutXAxisAnchor *_rightAnchor;
    NSLayoutYAxisAnchor *_topAnchor;
    NSLayoutYAxisAnchor *_bottomAnchor;
    NSLayoutDimension   *_widthAnchor;
    NSLayoutDimension   *_heightAnchor;
    NSLayoutXAxisAnchor *_centerXAnchor;
    NSLayoutYAxisAnchor *_centerYAnchor;
}

@property (readonly) NSRect frame;
@property (assign) NSView *owningView;
@property (copy) NSString *identifier;

@property (readonly, retain) NSLayoutXAxisAnchor *leadingAnchor;
@property (readonly, retain) NSLayoutXAxisAnchor *trailingAnchor;
@property (readonly, retain) NSLayoutXAxisAnchor *leftAnchor;
@property (readonly, retain) NSLayoutXAxisAnchor *rightAnchor;
@property (readonly, retain) NSLayoutYAxisAnchor *topAnchor;
@property (readonly, retain) NSLayoutYAxisAnchor *bottomAnchor;
@property (readonly, retain) NSLayoutDimension   *widthAnchor;
@property (readonly, retain) NSLayoutDimension   *heightAnchor;
@property (readonly, retain) NSLayoutXAxisAnchor *centerXAnchor;
@property (readonly, retain) NSLayoutYAxisAnchor *centerYAnchor;

@property (readonly) BOOL hasAmbiguousLayout;
- (NSArray *)constraintsAffectingLayoutForOrientation:(NSLayoutConstraintOrientation)orientation;

/* Internal layout engine update hook */
- (void)_edenSetSolvedFrame:(NSRect)frame;

@end

@interface NSView (NSLayoutGuideSupport)

- (void)addLayoutGuide:(NSLayoutGuide *)guide;
- (void)removeLayoutGuide:(NSLayoutGuide *)guide;
- (NSArray *)layoutGuides;
- (NSLayoutGuide *)safeAreaLayoutGuide;
- (NSEdgeInsets)safeAreaInsets;

@end
