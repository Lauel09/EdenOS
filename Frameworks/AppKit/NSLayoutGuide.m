/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSLayoutGuide.m -- AppKit NSLayoutGuide implementation (MRC).
 *
 * Guides are lightweight non-view layout items whose minX/minY/width/height
 * NSISVariables participate directly in the owning view's persistent NSISEngine.
 */

#import <AppKit/NSLayoutGuide.h>
#import <AppKit/NSView+AutoLayout.h>
#import <objc/runtime.h>

@interface NSView (EdenAutoLayoutPrivateGuideHooks)
- (void)_edenLayoutGuidesDidChange;
- (NSISEngine *)_edenActiveLayoutEngine;
- (NSArray *)_edenAllConstraintsInSubtree;
@end

@implementation NSLayoutGuide

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _frame = NSZeroRect;
        _owningView = nil;
        _identifier = [@"" copy];
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (self != nil) {
        NSString *ident = [coder decodeObjectForKey:@"NSIdentifier"];
        if (ident != nil) {
            [_identifier release];
            _identifier = [ident copy];
        }
        _owningView = [coder decodeObjectForKey:@"NSOwningView"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (_identifier != nil) {
        [coder encodeObject:_identifier forKey:@"NSIdentifier"];
    }
    if (_owningView != nil) {
        [coder encodeConditionalObject:_owningView forKey:@"NSOwningView"];
    }
}

- (void)dealloc {
    [_identifier release];
    [_leadingAnchor release];
    [_trailingAnchor release];
    [_leftAnchor release];
    [_rightAnchor release];
    [_topAnchor release];
    [_bottomAnchor release];
    [_widthAnchor release];
    [_heightAnchor release];
    [_centerXAnchor release];
    [_centerYAnchor release];
    [super dealloc];
}

- (NSRect)frame {
    return _frame;
}

- (void)_edenSetSolvedFrame:(NSRect)frame {
    _frame = frame;
}

- (NSView *)owningView {
    return _owningView;
}

- (void)setOwningView:(NSView *)owningView {
    _owningView = owningView;
}

- (NSString *)identifier {
    return _identifier;
}

- (void)setIdentifier:(NSString *)identifier {
    if (_identifier != identifier) {
        [_identifier release];
        _identifier = identifier ? [identifier copy] : [@"" copy];
    }
}

- (NSInteger)userInterfaceLayoutDirection {
    if (_owningView != nil) {
        return (NSInteger)[_owningView userInterfaceLayoutDirection];
    }
    return (NSInteger)NSUserInterfaceLayoutDirectionLeftToRight;
}

- (NSLayoutXAxisAnchor *)leadingAnchor {
    if (_leadingAnchor == nil)
        _leadingAnchor = [[NSLayoutXAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeLeading name:@"leading"] retain];
    return _leadingAnchor;
}

- (NSLayoutXAxisAnchor *)trailingAnchor {
    if (_trailingAnchor == nil)
        _trailingAnchor = [[NSLayoutXAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeTrailing name:@"trailing"] retain];
    return _trailingAnchor;
}

- (NSLayoutXAxisAnchor *)leftAnchor {
    if (_leftAnchor == nil)
        _leftAnchor = [[NSLayoutXAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeLeft name:@"left"] retain];
    return _leftAnchor;
}

- (NSLayoutXAxisAnchor *)rightAnchor {
    if (_rightAnchor == nil)
        _rightAnchor = [[NSLayoutXAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeRight name:@"right"] retain];
    return _rightAnchor;
}

- (NSLayoutYAxisAnchor *)topAnchor {
    if (_topAnchor == nil)
        _topAnchor = [[NSLayoutYAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeTop name:@"top"] retain];
    return _topAnchor;
}

- (NSLayoutYAxisAnchor *)bottomAnchor {
    if (_bottomAnchor == nil)
        _bottomAnchor = [[NSLayoutYAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeBottom name:@"bottom"] retain];
    return _bottomAnchor;
}

- (NSLayoutDimension *)widthAnchor {
    if (_widthAnchor == nil)
        _widthAnchor = [[NSLayoutDimension anchorWithItem:self attribute:NSLayoutAttributeWidth name:@"width"] retain];
    return _widthAnchor;
}

- (NSLayoutDimension *)heightAnchor {
    if (_heightAnchor == nil)
        _heightAnchor = [[NSLayoutDimension anchorWithItem:self attribute:NSLayoutAttributeHeight name:@"height"] retain];
    return _heightAnchor;
}

- (NSLayoutXAxisAnchor *)centerXAnchor {
    if (_centerXAnchor == nil)
        _centerXAnchor = [[NSLayoutXAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeCenterX name:@"centerX"] retain];
    return _centerXAnchor;
}

- (NSLayoutYAxisAnchor *)centerYAnchor {
    if (_centerYAnchor == nil)
        _centerYAnchor = [[NSLayoutYAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeCenterY name:@"centerY"] retain];
    return _centerYAnchor;
}

static BOOL _edenAttrMatchesOrientation(NSLayoutAttribute attr, NSLayoutConstraintOrientation orientation) {
    if (orientation == NSLayoutConstraintOrientationHorizontal) {
        return (attr == NSLayoutAttributeLeft ||
                attr == NSLayoutAttributeRight ||
                attr == NSLayoutAttributeLeading ||
                attr == NSLayoutAttributeTrailing ||
                attr == NSLayoutAttributeWidth ||
                attr == NSLayoutAttributeCenterX);
    }
    return (attr == NSLayoutAttributeTop ||
            attr == NSLayoutAttributeBottom ||
            attr == NSLayoutAttributeHeight ||
            attr == NSLayoutAttributeCenterY ||
            attr == NSLayoutAttributeFirstBaseline ||
            attr == NSLayoutAttributeLastBaseline);
}

- (NSArray *)constraintsAffectingLayoutForOrientation:(NSLayoutConstraintOrientation)orientation {
    if (_owningView == nil) return [NSArray array];
    NSMutableArray *result = [NSMutableArray array];
    NSView *cur = _owningView;
    while (cur != nil) {
        for (NSLayoutConstraint *c in [cur constraints]) {
            BOOL touches = (c.firstItem == self && _edenAttrMatchesOrientation(c.firstAttribute, orientation)) ||
                           (c.secondItem == self && _edenAttrMatchesOrientation(c.secondAttribute, orientation));
            if (touches) {
                [result addObject:c];
            }
        }
        cur = [cur superview];
    }
    return result;
}

- (BOOL)hasAmbiguousLayout {
    if (_owningView == nil) return NO;
    NSArray *h = [self constraintsAffectingLayoutForOrientation:NSLayoutConstraintOrientationHorizontal];
    NSArray *v = [self constraintsAffectingLayoutForOrientation:NSLayoutConstraintOrientationVertical];
    /* A guide needs at least 2 constraints per axis to be fully determined */
    return ([h count] < 2 || [v count] < 2);
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<NSLayoutGuide:%p '%@' frame=%@>",
            self, _identifier ?: @"", NSStringFromRect(_frame)];
}

@end

/* ========================================================================= */
/* NSView (NSLayoutGuideSupport)                                             */
/* ========================================================================= */

static char kEdenLayoutGuidesKey;
static char kEdenSafeAreaGuideKey;
static char kEdenSafeAreaConstraintsKey;

@implementation NSView (NSLayoutGuideSupport)

- (NSMutableArray *)_edenMutableLayoutGuidesCreate:(BOOL)create {
    NSMutableArray *guides = objc_getAssociatedObject(self, &kEdenLayoutGuidesKey);
    if (guides == nil && create) {
        guides = [NSMutableArray array];
        objc_setAssociatedObject(self, &kEdenLayoutGuidesKey, guides, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    return guides;
}

- (NSArray *)layoutGuides {
    NSMutableArray *guides = [self _edenMutableLayoutGuidesCreate:NO];
    return guides ? [NSArray arrayWithArray:guides] : [NSArray array];
}

- (void)addLayoutGuide:(NSLayoutGuide *)guide {
    if (guide == nil) return;
    if ([guide owningView] == self) return;
    if ([guide owningView] != nil) {
        [[guide owningView] removeLayoutGuide:guide];
    }
    NSMutableArray *guides = [self _edenMutableLayoutGuidesCreate:YES];
    [guides addObject:guide];
    [guide setOwningView:self];
    [self _edenLayoutGuidesDidChange];
}

- (void)removeLayoutGuide:(NSLayoutGuide *)guide {
    if (guide == nil || [guide owningView] != self) return;
    /* Remove any constraints referencing this guide from ancestor chain */
    NSView *cur = self;
    while (cur != nil) {
        NSArray *cs = [[cur constraints] copy];
        for (NSLayoutConstraint *c in cs) {
            if (c.firstItem == guide || c.secondItem == guide) {
                [cur removeConstraint:c];
            }
        }
        [cs release];
        cur = [cur superview];
    }
    NSMutableArray *guides = [self _edenMutableLayoutGuidesCreate:NO];
    [guide setOwningView:nil];
    [guides removeObjectIdenticalTo:guide];
    [self _edenLayoutGuidesDidChange];
}

- (NSEdgeInsets)safeAreaInsets {
    return (NSEdgeInsets){0.0, 0.0, 0.0, 0.0};
}

- (NSLayoutGuide *)safeAreaLayoutGuide {
    NSLayoutGuide *guide = objc_getAssociatedObject(self, &kEdenSafeAreaGuideKey);
    if (guide == nil) {
        guide = [[[NSLayoutGuide alloc] init] autorelease];
        [guide setIdentifier:@"NSViewSafeAreaLayoutGuide"];
        objc_setAssociatedObject(self, &kEdenSafeAreaGuideKey, guide, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [self addLayoutGuide:guide];

        NSEdgeInsets ins = [self safeAreaInsets];
        NSLayoutConstraint *cLeft   = [guide.leftAnchor constraintEqualToAnchor:self.leftAnchor constant:ins.left];
        NSLayoutConstraint *cRight  = [guide.rightAnchor constraintEqualToAnchor:self.rightAnchor constant:-ins.right];
        NSLayoutConstraint *cTop    = [guide.topAnchor constraintEqualToAnchor:self.topAnchor constant:ins.top];
        NSLayoutConstraint *cBottom = [guide.bottomAnchor constraintEqualToAnchor:self.bottomAnchor constant:-ins.bottom];
        NSArray *cs = [NSArray arrayWithObjects:cLeft, cRight, cTop, cBottom, nil];
        objc_setAssociatedObject(self, &kEdenSafeAreaConstraintsKey, cs, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [self addConstraints:cs];
    } else {
        /* Keep safeAreaInsets constants synchronized */
        NSArray *cs = objc_getAssociatedObject(self, &kEdenSafeAreaConstraintsKey);
        if ([cs count] == 4) {
            NSEdgeInsets ins = [self safeAreaInsets];
            [(NSLayoutConstraint *)[cs objectAtIndex:0] setConstant:ins.left];
            [(NSLayoutConstraint *)[cs objectAtIndex:1] setConstant:-ins.right];
            [(NSLayoutConstraint *)[cs objectAtIndex:2] setConstant:ins.top];
            [(NSLayoutConstraint *)[cs objectAtIndex:3] setConstant:-ins.bottom];
        }
    }
    return guide;
}

@end
