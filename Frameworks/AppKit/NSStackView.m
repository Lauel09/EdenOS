/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSStackView.m -- Cassowary-backed NSStackView implementation (MRC).
 *
 * All spacing, alignment, gravity areas, and distribution modes (GravityAreas,
 * Fill, FillEqually, FillProportionally, EqualSpacing, EqualCentering) are
 * realized via genuine NSLayoutConstraint + NSLayoutGuide objects solved in
 * the persistent CoreAutoLayout NSISEngine.
 */

#import <AppKit/NSStackView.h>
#import <AppKit/NSLayoutGuide.h>
#import <objc/runtime.h>
#include <float.h>
#include <math.h>

const CGFloat NSStackViewSpacingUseDefault = (CGFloat)FLT_MAX;

@interface NSStackViewContainer : NSView
@end

static char kEdenStackViewContainerViewsKey;

@implementation NSStackViewContainer (EdenStackViewCoding)

- (NSArray *)_edenNonDroppedViews {
    return (NSArray *)objc_getAssociatedObject(self, &kEdenStackViewContainerViewsKey);
}

- (void)_setEdenNonDroppedViews:(NSArray *)views {
    objc_setAssociatedObject(self, &kEdenStackViewContainerViewsKey, views,
                             OBJC_ASSOCIATION_COPY_NONATOMIC);
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil && [coder allowsKeyedCoding]) {
        id views = [coder decodeObjectForKey:@"NSStackViewContainerNonDroppedViews"];
        if (![views isKindOfClass:[NSArray class]]) {
            views = [coder decodeObjectForKey:@"NSStackViewContainerViews"];
        }
        if ([views isKindOfClass:[NSArray class]]) {
            [self _setEdenNonDroppedViews:(NSArray *)views];
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        [coder encodeRect:[self frame] forKey:@"NSFrame"];
        NSArray *views = [self _edenNonDroppedViews];
        if (views != nil) {
            [coder encodeObject:views forKey:@"NSStackViewContainerNonDroppedViews"];
        }
    }
}

@end

@implementation NSStackView

- (void)_edenInitStackDefaults {
    _orientation = NSUserInterfaceLayoutOrientationHorizontal;
    _alignment = NSLayoutAttributeCenterY;
    _distribution = NSStackViewDistributionGravityAreas;
    _spacing = 8.0;
    _edgeInsets = (NSEdgeInsets){0.0, 0.0, 0.0, 0.0};
    _detachesHiddenViews = YES;
    _huggingH = NSLayoutPriorityDefaultLow;
    _huggingV = NSLayoutPriorityDefaultLow;
    _clippingH = NSLayoutPriorityRequired;
    _clippingV = NSLayoutPriorityRequired;

    _leadingViews = [[NSMutableArray alloc] init];
    _centerViews = [[NSMutableArray alloc] init];
    _trailingViews = [[NSMutableArray alloc] init];
    _customSpacing = [[NSMutableDictionary alloc] init];
    _visibilityPriority = [[NSMutableDictionary alloc] init];
    _managedConstraints = [[NSMutableArray alloc] init];
    _spacerGuides = [[NSMutableArray alloc] init];
    _detachedViews = [[NSMutableArray alloc] init];
}

- (id)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self != nil) {
        [self _edenInitStackDefaults];
    }
    return self;
}

- (void)_edenAddDecodedViews:(id)obj inGravity:(NSStackViewGravity)gravity {
    NSArray *views = nil;
    if ([obj isKindOfClass:[NSStackViewContainer class]]) {
        views = [(NSStackViewContainer *)obj _edenNonDroppedViews];
    } else if ([obj isKindOfClass:[NSArray class]]) {
        views = (NSArray *)obj;
    }
    if (views == nil) {
        return;
    }
    for (NSUInteger i = 0, n = [views count]; i < n; i++) {
        id item = [views objectAtIndex:i];
        if ([item isKindOfClass:[NSView class]] && item != self &&
            ![item isKindOfClass:[NSStackViewContainer class]]) {
            [self addView:(NSView *)item inGravity:gravity];
        }
    }
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil) {
        [self _edenInitStackDefaults];
        if ([coder allowsKeyedCoding]) {
            if ([coder containsValueForKey:@"NSStackViewOrientation"]) {
                _orientation =
                    (NSUserInterfaceLayoutOrientation)[coder decodeIntegerForKey:@"NSStackViewOrientation"];
                _alignment = (_orientation == NSUserInterfaceLayoutOrientationVertical)
                                 ? NSLayoutAttributeCenterX
                                 : NSLayoutAttributeCenterY;
            }
            if ([coder containsValueForKey:@"NSStackViewAlignment"]) {
                _alignment = (NSLayoutAttribute)[coder decodeIntegerForKey:@"NSStackViewAlignment"];
            }
            if ([coder containsValueForKey:@"NSStackViewdistribution"]) {
                _distribution =
                    (NSStackViewDistribution)[coder decodeIntegerForKey:@"NSStackViewdistribution"];
            } else if ([coder containsValueForKey:@"NSStackViewDistribution"]) {
                _distribution =
                    (NSStackViewDistribution)[coder decodeIntegerForKey:@"NSStackViewDistribution"];
            } else if ([coder containsValueForKey:@"NSStackViewHasEqualSpacing"] &&
                       [coder decodeBoolForKey:@"NSStackViewHasEqualSpacing"]) {
                _distribution = NSStackViewDistributionEqualSpacing;
            }
            if ([coder containsValueForKey:@"NSStackViewSpacing"]) {
                _spacing = (CGFloat)[coder decodeDoubleForKey:@"NSStackViewSpacing"];
            }
            if ([coder containsValueForKey:@"NSStackViewEdgeInsets.top"]) {
                _edgeInsets.top = (CGFloat)[coder decodeDoubleForKey:@"NSStackViewEdgeInsets.top"];
            }
            if ([coder containsValueForKey:@"NSStackViewEdgeInsets.left"]) {
                _edgeInsets.left = (CGFloat)[coder decodeDoubleForKey:@"NSStackViewEdgeInsets.left"];
            }
            if ([coder containsValueForKey:@"NSStackViewEdgeInsets.bottom"]) {
                _edgeInsets.bottom =
                    (CGFloat)[coder decodeDoubleForKey:@"NSStackViewEdgeInsets.bottom"];
            }
            if ([coder containsValueForKey:@"NSStackViewEdgeInsets.right"]) {
                _edgeInsets.right =
                    (CGFloat)[coder decodeDoubleForKey:@"NSStackViewEdgeInsets.right"];
            }
            _detachesHiddenViews = [coder containsValueForKey:@"NSStackViewDetachesHiddenViews"]
                                       ? [coder decodeBoolForKey:@"NSStackViewDetachesHiddenViews"]
                                       : NO;
            if ([coder containsValueForKey:@"NSStackViewHorizontalHugging"]) {
                _huggingH = [coder decodeFloatForKey:@"NSStackViewHorizontalHugging"];
            }
            if ([coder containsValueForKey:@"NSStackViewVerticalHugging"]) {
                _huggingV = [coder decodeFloatForKey:@"NSStackViewVerticalHugging"];
            }
            if ([coder containsValueForKey:@"NSStackViewHorizontalClippingResistance"]) {
                _clippingH = [coder decodeFloatForKey:@"NSStackViewHorizontalClippingResistance"];
            }
            if ([coder containsValueForKey:@"NSStackViewVerticalClippingResistance"]) {
                _clippingV = [coder decodeFloatForKey:@"NSStackViewVerticalClippingResistance"];
            }

            id beg = [coder decodeObjectForKey:@"NSStackViewBeginningContainer"];
            id mid = [coder decodeObjectForKey:@"NSStackViewMiddleContainer"];
            id end = [coder decodeObjectForKey:@"NSStackViewEndContainer"];
            if (beg != nil || mid != nil || end != nil) {
                [self _edenAddDecodedViews:beg inGravity:NSStackViewGravityLeading];
                [self _edenAddDecodedViews:mid inGravity:NSStackViewGravityCenter];
                [self _edenAddDecodedViews:end inGravity:NSStackViewGravityTrailing];
            } else {
                id arr = [coder decodeObjectForKey:@"NSStackViewArrangedSubviews"];
                if (arr == nil) {
                    arr = [coder decodeObjectForKey:@"NSStackViewViews"];
                }
                if (arr != nil) {
                    [self _edenAddDecodedViews:arr inGravity:NSStackViewGravityLeading];
                } else {
                    NSArray *subs = [[self subviews] copy];
                    [self _edenAddDecodedViews:subs inGravity:NSStackViewGravityLeading];
                    [subs release];
                }
            }
            [self _invalidateStackConstraints];
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if (![coder allowsKeyedCoding]) {
        return;
    }
    [coder encodeRect:[self frame] forKey:@"NSFrame"];
    [coder encodeInteger:_orientation forKey:@"NSStackViewOrientation"];
    [coder encodeInteger:_alignment forKey:@"NSStackViewAlignment"];
    [coder encodeInteger:_distribution forKey:@"NSStackViewdistribution"];
    [coder encodeDouble:(double)_spacing forKey:@"NSStackViewSpacing"];
    [coder encodeDouble:(double)_edgeInsets.top forKey:@"NSStackViewEdgeInsets.top"];
    [coder encodeDouble:(double)_edgeInsets.left forKey:@"NSStackViewEdgeInsets.left"];
    [coder encodeDouble:(double)_edgeInsets.bottom forKey:@"NSStackViewEdgeInsets.bottom"];
    [coder encodeDouble:(double)_edgeInsets.right forKey:@"NSStackViewEdgeInsets.right"];
    [coder encodeBool:_detachesHiddenViews forKey:@"NSStackViewDetachesHiddenViews"];
    [coder encodeFloat:_huggingH forKey:@"NSStackViewHorizontalHugging"];
    [coder encodeFloat:_huggingV forKey:@"NSStackViewVerticalHugging"];
    [coder encodeFloat:_clippingH forKey:@"NSStackViewHorizontalClippingResistance"];
    [coder encodeFloat:_clippingV forKey:@"NSStackViewVerticalClippingResistance"];
    if ([_leadingViews count] > 0) {
        NSStackViewContainer *c = [[[NSStackViewContainer alloc] initWithFrame:NSZeroRect] autorelease];
        [c _setEdenNonDroppedViews:_leadingViews];
        [coder encodeObject:c forKey:@"NSStackViewBeginningContainer"];
    }
    if ([_centerViews count] > 0) {
        NSStackViewContainer *c = [[[NSStackViewContainer alloc] initWithFrame:NSZeroRect] autorelease];
        [c _setEdenNonDroppedViews:_centerViews];
        [coder encodeObject:c forKey:@"NSStackViewMiddleContainer"];
    }
    if ([_trailingViews count] > 0) {
        NSStackViewContainer *c = [[[NSStackViewContainer alloc] initWithFrame:NSZeroRect] autorelease];
        [c _setEdenNonDroppedViews:_trailingViews];
        [coder encodeObject:c forKey:@"NSStackViewEndContainer"];
    }
}

- (void)dealloc {
    [_leadingViews release];
    [_centerViews release];
    [_trailingViews release];
    [_customSpacing release];
    [_visibilityPriority release];
    [_managedConstraints release];
    [_spacerGuides release];
    [_detachedViews release];
    [super dealloc];
}

+ (instancetype)stackViewWithViews:(NSArray *)views {
    NSStackView *sv = [[[self alloc] initWithFrame:NSZeroRect] autorelease];
    for (NSUInteger i = 0, n = [views count]; i < n; i++) {
        [sv addView:[views objectAtIndex:i] inGravity:NSStackViewGravityLeading];
    }
    return sv;
}

- (void)_invalidateStackConstraints {
    [self setNeedsUpdateConstraints:YES];
    [self setNeedsLayout:YES];
}

/* ---- Properties ---- */

- (NSUserInterfaceLayoutOrientation)orientation { return _orientation; }
- (void)setOrientation:(NSUserInterfaceLayoutOrientation)orientation {
    if (_orientation == orientation) return;
    _orientation = orientation;
    if (_orientation == NSUserInterfaceLayoutOrientationHorizontal &&
        (_alignment == NSLayoutAttributeCenterX || _alignment == NSLayoutAttributeLeading ||
         _alignment == NSLayoutAttributeTrailing || _alignment == NSLayoutAttributeLeft ||
         _alignment == NSLayoutAttributeRight)) {
        _alignment = NSLayoutAttributeCenterY;
    } else if (_orientation == NSUserInterfaceLayoutOrientationVertical &&
               (_alignment == NSLayoutAttributeCenterY || _alignment == NSLayoutAttributeTop ||
                _alignment == NSLayoutAttributeBottom || _alignment == NSLayoutAttributeFirstBaseline ||
                _alignment == NSLayoutAttributeLastBaseline)) {
        _alignment = NSLayoutAttributeCenterX;
    }
    [self _invalidateStackConstraints];
}

- (NSLayoutAttribute)alignment { return _alignment; }
- (void)setAlignment:(NSLayoutAttribute)alignment {
    if (_alignment == alignment) return;
    _alignment = alignment;
    [self _invalidateStackConstraints];
}

- (NSStackViewDistribution)distribution { return _distribution; }
- (void)setDistribution:(NSStackViewDistribution)distribution {
    if (_distribution == distribution) return;
    _distribution = distribution;
    [self _invalidateStackConstraints];
}

- (CGFloat)spacing { return _spacing; }
- (void)setSpacing:(CGFloat)spacing {
    if (fabs(_spacing - spacing) <= 1e-9) return;
    _spacing = spacing;
    [self _invalidateStackConstraints];
}

- (NSEdgeInsets)edgeInsets { return _edgeInsets; }
- (void)setEdgeInsets:(NSEdgeInsets)insets {
    _edgeInsets = insets;
    [self _invalidateStackConstraints];
}

- (BOOL)detachesHiddenViews { return _detachesHiddenViews; }
- (void)setDetachesHiddenViews:(BOOL)flag {
    if (_detachesHiddenViews == flag) return;
    _detachesHiddenViews = flag;
    [self _invalidateStackConstraints];
}

- (BOOL)hasEqualSpacing {
    return (_distribution == NSStackViewDistributionEqualSpacing);
}

- (void)setHasEqualSpacing:(BOOL)flag {
    [self setDistribution:flag ? NSStackViewDistributionEqualSpacing : NSStackViewDistributionGravityAreas];
}

/* ---- Priorities ---- */

- (NSLayoutPriority)huggingPriorityForOrientation:(NSLayoutConstraintOrientation)orientation {
    return (orientation == NSLayoutConstraintOrientationHorizontal) ? _huggingH : _huggingV;
}

- (void)setHuggingPriority:(NSLayoutPriority)huggingPriority forOrientation:(NSLayoutConstraintOrientation)orientation {
    if (orientation == NSLayoutConstraintOrientationHorizontal) _huggingH = huggingPriority;
    else _huggingV = huggingPriority;
    [self _invalidateStackConstraints];
}

- (NSLayoutPriority)clippingResistancePriorityForOrientation:(NSLayoutConstraintOrientation)orientation {
    return (orientation == NSLayoutConstraintOrientationHorizontal) ? _clippingH : _clippingV;
}

- (void)setClippingResistancePriority:(NSLayoutPriority)clippingResistancePriority forOrientation:(NSLayoutConstraintOrientation)orientation {
    if (orientation == NSLayoutConstraintOrientationHorizontal) _clippingH = clippingResistancePriority;
    else _clippingV = clippingResistancePriority;
    [self _invalidateStackConstraints];
}

- (void)setVisibilityPriority:(NSStackViewVisibilityPriority)priority forView:(NSView *)view {
    if (view == nil) return;
    [_visibilityPriority setObject:[NSNumber numberWithFloat:priority]
                            forKey:[NSValue valueWithPointer:view]];
    [self _invalidateStackConstraints];
}

- (NSStackViewVisibilityPriority)visibilityPriorityForView:(NSView *)view {
    if (view == nil) return NSStackViewVisibilityPriorityMustHold;
    NSNumber *n = [_visibilityPriority objectForKey:[NSValue valueWithPointer:view]];
    return (n != nil) ? [n floatValue] : NSStackViewVisibilityPriorityMustHold;
}

/* ---- Custom spacing ---- */

- (void)setCustomSpacing:(CGFloat)spacing afterView:(NSView *)view {
    if (view == nil) return;
    NSValue *k = [NSValue valueWithPointer:view];
    if (spacing == NSStackViewSpacingUseDefault) {
        [_customSpacing removeObjectForKey:k];
    } else {
        [_customSpacing setObject:[NSNumber numberWithDouble:(double)spacing] forKey:k];
    }
    [self _invalidateStackConstraints];
}

- (CGFloat)customSpacingAfterView:(NSView *)view {
    if (view == nil) return NSStackViewSpacingUseDefault;
    NSNumber *n = [_customSpacing objectForKey:[NSValue valueWithPointer:view]];
    return (n != nil) ? (CGFloat)[n doubleValue] : NSStackViewSpacingUseDefault;
}

- (CGFloat)_effectiveSpacingAfterView:(NSView *)view {
    CGFloat c = [self customSpacingAfterView:view];
    return (c == NSStackViewSpacingUseDefault) ? _spacing : c;
}

/* ---- Gravity list management ---- */

- (NSMutableArray *)_arrayForGravity:(NSStackViewGravity)gravity {
    switch (gravity) {
        case NSStackViewGravityCenter:   return _centerViews;
        case NSStackViewGravityTrailing: return _trailingViews;
        case NSStackViewGravityLeading:
        default:                         return _leadingViews;
    }
}

- (void)addView:(NSView *)view inGravity:(NSStackViewGravity)gravity {
    if (view == nil) return;
    NSMutableArray *arr = [self _arrayForGravity:gravity];
    [self insertView:view atIndex:[arr count] inGravity:gravity];
}

- (void)insertView:(NSView *)view atIndex:(NSUInteger)index inGravity:(NSStackViewGravity)gravity {
    if (view == nil) return;
    [_leadingViews removeObjectIdenticalTo:view];
    [_centerViews removeObjectIdenticalTo:view];
    [_trailingViews removeObjectIdenticalTo:view];
    NSMutableArray *arr = [self _arrayForGravity:gravity];
    if (index > [arr count]) index = [arr count];
    [arr insertObject:view atIndex:index];
    [view setTranslatesAutoresizingMaskIntoConstraints:NO];
    if ([view superview] != self) {
        [self addSubview:view];
    }
    [self _invalidateStackConstraints];
}

- (void)removeView:(NSView *)view {
    if (view == nil) return;
    [_leadingViews removeObjectIdenticalTo:view];
    [_centerViews removeObjectIdenticalTo:view];
    [_trailingViews removeObjectIdenticalTo:view];
    [_customSpacing removeObjectForKey:[NSValue valueWithPointer:view]];
    [_visibilityPriority removeObjectForKey:[NSValue valueWithPointer:view]];
    if ([view superview] == self) {
        [view removeFromSuperview];
    }
    [self _invalidateStackConstraints];
}

- (NSArray *)viewsInGravity:(NSStackViewGravity)gravity {
    return [NSArray arrayWithArray:[self _arrayForGravity:gravity]];
}

- (void)setViews:(NSArray *)views inGravity:(NSStackViewGravity)gravity {
    NSMutableArray *arr = [self _arrayForGravity:gravity];
    NSArray *old = [arr copy];
    for (NSUInteger i = 0, n = [old count]; i < n; i++) {
        NSView *v = [old objectAtIndex:i];
        if ([views indexOfObjectIdenticalTo:v] == NSNotFound) {
            [self removeView:v];
        }
    }
    [old release];
    [arr removeAllObjects];
    for (NSUInteger i = 0, n = [views count]; i < n; i++) {
        [self addView:[views objectAtIndex:i] inGravity:gravity];
    }
    [self _invalidateStackConstraints];
}

- (NSArray *)views {
    NSMutableArray *all = [NSMutableArray arrayWithCapacity:[_leadingViews count] + [_centerViews count] + [_trailingViews count]];
    [all addObjectsFromArray:_leadingViews];
    [all addObjectsFromArray:_centerViews];
    [all addObjectsFromArray:_trailingViews];
    return all;
}

- (NSArray *)detachedViews {
    return [NSArray arrayWithArray:_detachedViews];
}

- (void)addArrangedSubview:(NSView *)view {
    [self addView:view inGravity:NSStackViewGravityLeading];
}

- (void)insertArrangedSubview:(NSView *)view atIndex:(NSUInteger)index {
    [self insertView:view atIndex:index inGravity:NSStackViewGravityLeading];
}

- (void)removeArrangedSubview:(NSView *)view {
    [self removeView:view];
}

- (NSArray *)arrangedSubviews {
    return [self views];
}

/* ---- Helper for building & registering managed constraints ---- */

- (void)_addManaged:(NSLayoutConstraint *)c {
    if (c == nil) return;
    [_managedConstraints addObject:c];
    [self addConstraint:c];
}

- (NSLayoutConstraint *)_makeConstraint:(id)i1 attr:(NSLayoutAttribute)a1
                                    rel:(NSLayoutRelation)rel
                                     to:(id)i2 attr:(NSLayoutAttribute)a2
                                   mult:(CGFloat)m constVal:(CGFloat)k
                               priority:(NSLayoutPriority)prio {
    NSLayoutConstraint *c = [NSLayoutConstraint constraintWithItem:i1
                                                         attribute:a1
                                                         relatedBy:rel
                                                            toItem:i2
                                                         attribute:a2
                                                        multiplier:m
                                                          constant:k];
    [c setPriority:prio];
    return c;
}

- (NSLayoutGuide *)_addSpacerGuide {
    NSLayoutGuide *g = [[[NSLayoutGuide alloc] init] autorelease];
    [g setIdentifier:@"NSStackViewSpacerGuide"];
    [self addLayoutGuide:g];
    [_spacerGuides addObject:g];
    return g;
}

- (NSMutableArray *)_activeViewsFrom:(NSArray *)list {
    NSMutableArray *res = [NSMutableArray arrayWithCapacity:[list count]];
    for (NSUInteger i = 0, n = [list count]; i < n; i++) {
        NSView *v = [list objectAtIndex:i];
        BOOL hidden = [v isHidden];
        NSStackViewVisibilityPriority vp = [self visibilityPriorityForView:v];
        BOOL detach = (_detachesHiddenViews && hidden) || (vp <= NSStackViewVisibilityPriorityNotVisible);
        if (detach) {
            [_detachedViews addObject:v];
        } else {
            [v setTranslatesAutoresizingMaskIntoConstraints:NO];
            if ([v superview] != self) {
                [self addSubview:v];
            }
            [res addObject:v];
        }
    }
    return res;
}

/* ---- Cassowary Constraint Generation (Pass 1) ---- */

- (void)_rebuildStackConstraints {
    if ([_managedConstraints count] > 0) {
        [self removeConstraints:_managedConstraints];
        [_managedConstraints removeAllObjects];
    }
    for (NSUInteger i = 0, n = [_spacerGuides count]; i < n; i++) {
        [self removeLayoutGuide:[_spacerGuides objectAtIndex:i]];
    }
    [_spacerGuides removeAllObjects];
    [_detachedViews removeAllObjects];

    NSMutableArray *leadAct  = [self _activeViewsFrom:_leadingViews];
    NSMutableArray *centAct  = [self _activeViewsFrom:_centerViews];
    NSMutableArray *trailAct = [self _activeViewsFrom:_trailingViews];

    NSMutableArray *allActive = [NSMutableArray arrayWithCapacity:[leadAct count] + [centAct count] + [trailAct count]];
    [allActive addObjectsFromArray:leadAct];
    [allActive addObjectsFromArray:centAct];
    [allActive addObjectsFromArray:trailAct];

    if ([allActive count] == 0) {
        return;
    }

    BOOL isH = (_orientation == NSUserInterfaceLayoutOrientationHorizontal);
    NSLayoutConstraintOrientation primaryOri = isH ? NSLayoutConstraintOrientationHorizontal : NSLayoutConstraintOrientationVertical;
    NSLayoutConstraintOrientation crossOri   = isH ? NSLayoutConstraintOrientationVertical   : NSLayoutConstraintOrientationHorizontal;

    NSLayoutAttribute pLead   = isH ? NSLayoutAttributeLeading  : NSLayoutAttributeTop;
    NSLayoutAttribute pTrail  = isH ? NSLayoutAttributeTrailing : NSLayoutAttributeBottom;
    NSLayoutAttribute pSize   = isH ? NSLayoutAttributeWidth    : NSLayoutAttributeHeight;
    NSLayoutAttribute pCenter = isH ? NSLayoutAttributeCenterX  : NSLayoutAttributeCenterY;

    NSLayoutAttribute cLead   = isH ? NSLayoutAttributeTop      : NSLayoutAttributeLeading;
    NSLayoutAttribute cTrail  = isH ? NSLayoutAttributeBottom   : NSLayoutAttributeTrailing;
    NSLayoutAttribute cSize   = isH ? NSLayoutAttributeHeight   : NSLayoutAttributeWidth;
    NSLayoutAttribute cCenter = isH ? NSLayoutAttributeCenterY  : NSLayoutAttributeCenterX;

    CGFloat inLead       = isH ? _edgeInsets.left   : _edgeInsets.top;
    CGFloat inTrail      = isH ? _edgeInsets.right  : _edgeInsets.bottom;
    CGFloat inCrossLead  = isH ? _edgeInsets.top    : _edgeInsets.left;
    CGFloat inCrossTrail = isH ? _edgeInsets.bottom : _edgeInsets.right;

    NSLayoutPriority hugPrimary = [self huggingPriorityForOrientation:primaryOri];
    NSLayoutPriority hugCross   = [self huggingPriorityForOrientation:crossOri];
    NSLayoutPriority clipCross  = [self clippingResistancePriorityForOrientation:crossOri];

    /* ---- 1. Cross-axis containment & alignment (matching macOS NSStackView) ---- */
    NSView *firstActive = [allActive objectAtIndex:0];
    for (NSUInteger i = 0, n = [allActive count]; i < n; i++) {
        NSView *v = [allActive objectAtIndex:i];

        /* Required containment within stack bounds (NSStackView.Edge.Top / Bottom) */
        [self _addManaged:[self _makeConstraint:v attr:cLead rel:NSLayoutRelationGreaterThanOrEqual
                                             to:self attr:cLead mult:1.0 constVal:0.0 priority:clipCross]];
        [self _addManaged:[self _makeConstraint:self attr:cTrail rel:NSLayoutRelationGreaterThanOrEqual
                                             to:v attr:cTrail mult:1.0 constVal:0.0 priority:clipCross]];

        /* Soft cross-axis inset hugging (NSStackView.Edge.Min.Top / Bottom just below child hugging) */
        if (hugCross > 0.0f) {
            NSLayoutPriority edgeHugPrio = (hugCross > 1.0f) ? (hugCross - 0.5f) : hugCross;
            [self _addManaged:[self _makeConstraint:v attr:cLead rel:NSLayoutRelationEqual
                                                 to:self attr:cLead mult:1.0 constVal:inCrossLead priority:edgeHugPrio]];
            [self _addManaged:[self _makeConstraint:self attr:cTrail rel:NSLayoutRelationEqual
                                                 to:v attr:cTrail mult:1.0 constVal:inCrossTrail priority:edgeHugPrio]];
        }

        switch (_alignment) {
            case NSLayoutAttributeTop:
            case NSLayoutAttributeLeading:
            case NSLayoutAttributeLeft: {
                NSLayoutAttribute a = (_alignment == NSLayoutAttributeLeft) ? NSLayoutAttributeLeft : cLead;
                [self _addManaged:[self _makeConstraint:v attr:a rel:NSLayoutRelationEqual
                                                     to:self attr:a mult:1.0 constVal:inCrossLead priority:NSLayoutPriorityRequired]];
                break;
            }
            case NSLayoutAttributeBottom:
            case NSLayoutAttributeTrailing:
            case NSLayoutAttributeRight: {
                NSLayoutAttribute a = (_alignment == NSLayoutAttributeRight) ? NSLayoutAttributeRight : cTrail;
                [self _addManaged:[self _makeConstraint:self attr:a rel:NSLayoutRelationEqual
                                                     to:v attr:a mult:1.0 constVal:inCrossTrail priority:NSLayoutPriorityRequired]];
                break;
            }
            case NSLayoutAttributeWidth:
            case NSLayoutAttributeHeight: {
                [self _addManaged:[self _makeConstraint:v attr:cLead rel:NSLayoutRelationEqual
                                                     to:self attr:cLead mult:1.0 constVal:inCrossLead priority:NSLayoutPriorityRequired]];
                [self _addManaged:[self _makeConstraint:self attr:cTrail rel:NSLayoutRelationEqual
                                                     to:v attr:cTrail mult:1.0 constVal:inCrossTrail priority:NSLayoutPriorityRequired]];
                break;
            }
            case NSLayoutAttributeFirstBaseline:
            case NSLayoutAttributeLastBaseline: {
                if (i > 0) {
                    [self _addManaged:[self _makeConstraint:v attr:_alignment rel:NSLayoutRelationEqual
                                                         to:firstActive attr:_alignment mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                }
                break;
            }
            case NSLayoutAttributeCenterX:
            case NSLayoutAttributeCenterY:
            default: {
                NSLayoutPriority alignPrio = (hugCross >= 260.0f) ? (hugCross + 10.0f) : 260.0f;
                if (alignPrio > NSLayoutPriorityRequired) alignPrio = NSLayoutPriorityRequired;
                [self _addManaged:[self _makeConstraint:v attr:cCenter rel:NSLayoutRelationEqual
                                                     to:self attr:cCenter mult:1.0 constVal:0.0 priority:alignPrio]];
                break;
            }
        }
    }

    /* ---- 2. Primary-axis distribution constraints ---- */
    NSUInteger count = [allActive count];

    if (_distribution == NSStackViewDistributionFill ||
        _distribution == NSStackViewDistributionFillEqually ||
        _distribution == NSStackViewDistributionFillProportionally) {

        NSView *first = [allActive objectAtIndex:0];
        NSView *last  = [allActive objectAtIndex:count - 1];

        [self _addManaged:[self _makeConstraint:first attr:pLead rel:NSLayoutRelationEqual
                                             to:self attr:pLead mult:1.0 constVal:inLead priority:NSLayoutPriorityRequired]];
        for (NSUInteger i = 1; i < count; i++) {
            NSView *prev = [allActive objectAtIndex:i - 1];
            NSView *cur  = [allActive objectAtIndex:i];
            CGFloat gap = [self _effectiveSpacingAfterView:prev];
            [self _addManaged:[self _makeConstraint:cur attr:pLead rel:NSLayoutRelationEqual
                                                 to:prev attr:pTrail mult:1.0 constVal:gap priority:NSLayoutPriorityRequired]];
        }
        [self _addManaged:[self _makeConstraint:self attr:pTrail rel:NSLayoutRelationEqual
                                             to:last attr:pTrail mult:1.0 constVal:inTrail priority:NSLayoutPriorityRequired]];

        if (_distribution == NSStackViewDistributionFillEqually && count > 1) {
            for (NSUInteger i = 1; i < count; i++) {
                NSView *cur = [allActive objectAtIndex:i];
                [self _addManaged:[self _makeConstraint:cur attr:pSize rel:NSLayoutRelationEqual
                                                     to:first attr:pSize mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            }
        } else if (_distribution == NSStackViewDistributionFillProportionally && count > 1) {
            NSSize fIntr = [first intrinsicContentSize];
            CGFloat base = isH ? fIntr.width : fIntr.height;
            if (base <= 0.0 || base == NSViewNoIntrinsicMetric) base = 1.0;
            for (NSUInteger i = 1; i < count; i++) {
                NSView *cur = [allActive objectAtIndex:i];
                NSSize cIntr = [cur intrinsicContentSize];
                CGFloat val = isH ? cIntr.width : cIntr.height;
                if (val <= 0.0 || val == NSViewNoIntrinsicMetric) val = base;
                CGFloat ratio = val / base;
                [self _addManaged:[self _makeConstraint:cur attr:pSize rel:NSLayoutRelationEqual
                                                     to:first attr:pSize mult:ratio constVal:0.0 priority:NSLayoutPriorityDefaultHigh]];
            }
        }
        return;
    }

    if (_distribution == NSStackViewDistributionEqualSpacing) {
        NSView *first = [allActive objectAtIndex:0];
        NSView *last  = [allActive objectAtIndex:count - 1];
        [self _addManaged:[self _makeConstraint:first attr:pLead rel:NSLayoutRelationEqual
                                             to:self attr:pLead mult:1.0 constVal:inLead priority:NSLayoutPriorityRequired]];
        [self _addManaged:[self _makeConstraint:self attr:pTrail rel:NSLayoutRelationEqual
                                             to:last attr:pTrail mult:1.0 constVal:inTrail priority:NSLayoutPriorityRequired]];

        NSLayoutGuide *firstSpacer = nil;
        for (NSUInteger i = 1; i < count; i++) {
            NSView *prev = [allActive objectAtIndex:i - 1];
            NSView *cur  = [allActive objectAtIndex:i];
            CGFloat minGap = [self _effectiveSpacingAfterView:prev];
            NSLayoutGuide *sp = [self _addSpacerGuide];
            [self _addManaged:[self _makeConstraint:sp attr:pLead rel:NSLayoutRelationEqual
                                                 to:prev attr:pTrail mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            [self _addManaged:[self _makeConstraint:sp attr:pTrail rel:NSLayoutRelationEqual
                                                 to:cur attr:pLead mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            [self _addManaged:[self _makeConstraint:sp attr:pSize rel:NSLayoutRelationGreaterThanOrEqual
                                                 to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:minGap priority:NSLayoutPriorityRequired]];
            [self _addManaged:[self _makeConstraint:sp attr:cLead rel:NSLayoutRelationEqual
                                                 to:self attr:cLead mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            [self _addManaged:[self _makeConstraint:sp attr:cSize rel:NSLayoutRelationEqual
                                                 to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            if (firstSpacer == nil) {
                firstSpacer = sp;
                [self _addManaged:[self _makeConstraint:sp attr:pSize rel:NSLayoutRelationEqual
                                                     to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:minGap
                                               priority:(hugPrimary > 1.0f ? hugPrimary - 1.0f : 1.0f)]];
            } else {
                [self _addManaged:[self _makeConstraint:sp attr:pSize rel:NSLayoutRelationEqual
                                                     to:firstSpacer attr:pSize mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            }
        }
        return;
    }

    if (_distribution == NSStackViewDistributionEqualCentering) {
        NSView *first = [allActive objectAtIndex:0];
        NSView *last  = [allActive objectAtIndex:count - 1];
        [self _addManaged:[self _makeConstraint:first attr:pLead rel:NSLayoutRelationEqual
                                             to:self attr:pLead mult:1.0 constVal:inLead priority:NSLayoutPriorityRequired]];
        [self _addManaged:[self _makeConstraint:self attr:pTrail rel:NSLayoutRelationEqual
                                             to:last attr:pTrail mult:1.0 constVal:inTrail priority:NSLayoutPriorityRequired]];

        NSLayoutGuide *firstSpan = nil;
        for (NSUInteger i = 1; i < count; i++) {
            NSView *prev = [allActive objectAtIndex:i - 1];
            NSView *cur  = [allActive objectAtIndex:i];
            CGFloat minGap = [self _effectiveSpacingAfterView:prev];
            [self _addManaged:[self _makeConstraint:cur attr:pLead rel:NSLayoutRelationGreaterThanOrEqual
                                                 to:prev attr:pTrail mult:1.0 constVal:minGap priority:NSLayoutPriorityRequired]];

            NSLayoutGuide *sp = [self _addSpacerGuide];
            [self _addManaged:[self _makeConstraint:sp attr:pLead rel:NSLayoutRelationEqual
                                                 to:prev attr:pCenter mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            [self _addManaged:[self _makeConstraint:sp attr:pTrail rel:NSLayoutRelationEqual
                                                 to:cur attr:pCenter mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            [self _addManaged:[self _makeConstraint:sp attr:cLead rel:NSLayoutRelationEqual
                                                 to:self attr:cLead mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            [self _addManaged:[self _makeConstraint:sp attr:cSize rel:NSLayoutRelationEqual
                                                 to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            if (firstSpan == nil) {
                firstSpan = sp;
            } else {
                [self _addManaged:[self _makeConstraint:sp attr:pSize rel:NSLayoutRelationEqual
                                                     to:firstSpan attr:pSize mult:1.0 constVal:0.0 priority:NSLayoutPriorityDefaultHigh]];
            }
        }
        return;
    }

    /* ---- NSStackViewDistributionGravityAreas (default) ---- */
    /* Chain each non-empty gravity group internally */
    if ([leadAct count] > 0) {
        NSView *l0 = [leadAct objectAtIndex:0];
        [self _addManaged:[self _makeConstraint:l0 attr:pLead rel:NSLayoutRelationEqual
                                             to:self attr:pLead mult:1.0 constVal:inLead priority:NSLayoutPriorityRequired]];
        for (NSUInteger i = 1, n = [leadAct count]; i < n; i++) {
            NSView *prev = [leadAct objectAtIndex:i - 1];
            NSView *cur  = [leadAct objectAtIndex:i];
            [self _addManaged:[self _makeConstraint:cur attr:pLead rel:NSLayoutRelationEqual
                                                 to:prev attr:pTrail mult:1.0 constVal:[self _effectiveSpacingAfterView:prev]
                                           priority:NSLayoutPriorityRequired]];
        }
    }

    if ([trailAct count] > 0) {
        NSView *tLast = [trailAct objectAtIndex:[trailAct count] - 1];
        [self _addManaged:[self _makeConstraint:self attr:pTrail rel:NSLayoutRelationEqual
                                             to:tLast attr:pTrail mult:1.0 constVal:inTrail priority:NSLayoutPriorityRequired]];
        for (NSUInteger i = 1, n = [trailAct count]; i < n; i++) {
            NSView *prev = [trailAct objectAtIndex:i - 1];
            NSView *cur  = [trailAct objectAtIndex:i];
            [self _addManaged:[self _makeConstraint:cur attr:pLead rel:NSLayoutRelationEqual
                                                 to:prev attr:pTrail mult:1.0 constVal:[self _effectiveSpacingAfterView:prev]
                                           priority:NSLayoutPriorityRequired]];
        }
    }

    if ([centAct count] > 0) {
        NSView *c0    = [centAct objectAtIndex:0];
        NSView *cLast = [centAct objectAtIndex:[centAct count] - 1];
        for (NSUInteger i = 1, n = [centAct count]; i < n; i++) {
            NSView *prev = [centAct objectAtIndex:i - 1];
            NSView *cur  = [centAct objectAtIndex:i];
            [self _addManaged:[self _makeConstraint:cur attr:pLead rel:NSLayoutRelationEqual
                                                 to:prev attr:pTrail mult:1.0 constVal:[self _effectiveSpacingAfterView:prev]
                                           priority:NSLayoutPriorityRequired]];
        }
        NSLayoutGuide *centerGuide = [self _addSpacerGuide];
        [self _addManaged:[self _makeConstraint:centerGuide attr:pLead rel:NSLayoutRelationEqual
                                             to:c0 attr:pLead mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
        [self _addManaged:[self _makeConstraint:centerGuide attr:pTrail rel:NSLayoutRelationEqual
                                             to:cLast attr:pTrail mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
        [self _addManaged:[self _makeConstraint:centerGuide attr:cLead rel:NSLayoutRelationEqual
                                             to:self attr:cLead mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
        [self _addManaged:[self _makeConstraint:centerGuide attr:cSize rel:NSLayoutRelationEqual
                                             to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
        CGFloat cOff = (inLead - inTrail) * 0.5;
        [self _addManaged:[self _makeConstraint:centerGuide attr:pCenter rel:NSLayoutRelationEqual
                                             to:self attr:pCenter mult:1.0 constVal:cOff priority:NSLayoutPriorityDefaultHigh]];

        if ([leadAct count] > 0) {
            NSView *lLast = [leadAct objectAtIndex:[leadAct count] - 1];
            [self _addManaged:[self _makeConstraint:c0 attr:pLead rel:NSLayoutRelationGreaterThanOrEqual
                                                 to:lLast attr:pTrail mult:1.0 constVal:[self _effectiveSpacingAfterView:lLast]
                                           priority:NSLayoutPriorityRequired]];
        } else {
            [self _addManaged:[self _makeConstraint:c0 attr:pLead rel:NSLayoutRelationGreaterThanOrEqual
                                                 to:self attr:pLead mult:1.0 constVal:inLead priority:NSLayoutPriorityRequired]];
        }

        if ([trailAct count] > 0) {
            NSView *t0 = [trailAct objectAtIndex:0];
            [self _addManaged:[self _makeConstraint:t0 attr:pLead rel:NSLayoutRelationGreaterThanOrEqual
                                                 to:cLast attr:pTrail mult:1.0 constVal:[self _effectiveSpacingAfterView:cLast]
                                           priority:NSLayoutPriorityRequired]];
        } else {
            [self _addManaged:[self _makeConstraint:self attr:pTrail rel:NSLayoutRelationGreaterThanOrEqual
                                                 to:cLast attr:pTrail mult:1.0 constVal:inTrail priority:NSLayoutPriorityRequired]];
        }
    } else {
        /* No center group: separate leading & trailing, or enclose single group */
        if ([leadAct count] > 0 && [trailAct count] > 0) {
            NSView *lLast = [leadAct objectAtIndex:[leadAct count] - 1];
            NSView *t0    = [trailAct objectAtIndex:0];
            [self _addManaged:[self _makeConstraint:t0 attr:pLead rel:NSLayoutRelationGreaterThanOrEqual
                                                 to:lLast attr:pTrail mult:1.0 constVal:[self _effectiveSpacingAfterView:lLast]
                                           priority:NSLayoutPriorityRequired]];
        } else if ([leadAct count] > 0) {
            NSView *lLast = [leadAct objectAtIndex:[leadAct count] - 1];
            [self _addManaged:[self _makeConstraint:self attr:pTrail rel:NSLayoutRelationGreaterThanOrEqual
                                                 to:lLast attr:pTrail mult:1.0 constVal:inTrail priority:NSLayoutPriorityRequired]];
        } else if ([trailAct count] > 0) {
            NSView *t0 = [trailAct objectAtIndex:0];
            [self _addManaged:[self _makeConstraint:t0 attr:pLead rel:NSLayoutRelationGreaterThanOrEqual
                                                 to:self attr:pLead mult:1.0 constVal:inLead priority:NSLayoutPriorityRequired]];
        }
    }

    if (hugPrimary > 0.0f) {
        [self _addManaged:[self _makeConstraint:self attr:pSize rel:NSLayoutRelationEqual
                                             to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:0.0 priority:hugPrimary]];
    }
}

- (void)updateConstraints {
    [self _rebuildStackConstraints];
    [super updateConstraints];
}

/* Also detect hidden-state changes on arranged views if caller flipped [v setHidden:] */
- (void)updateConstraintsForSubtreeIfNeeded {
    if (_detachesHiddenViews) {
        NSArray *all = [self views];
        BOOL hiddenMismatch = NO;
        for (NSUInteger i = 0, n = [all count]; i < n; i++) {
            NSView *v = [all objectAtIndex:i];
            BOOL wasDetached = ([_detachedViews indexOfObjectIdenticalTo:v] != NSNotFound);
            BOOL shouldDetach = [v isHidden] || ([self visibilityPriorityForView:v] <= NSStackViewVisibilityPriorityNotVisible);
            if (wasDetached != shouldDetach) {
                hiddenMismatch = YES;
                break;
            }
        }
        if (hiddenMismatch) {
            [self setNeedsUpdateConstraints:YES];
        }
    }
    [super updateConstraintsForSubtreeIfNeeded];
}

@end
