/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSView+AutoLayout.m -- Persistent NSISEngine & 3-pass AppKit Auto Layout (MRC).
 *
 * Architecture:
 *   - A single persistent NSISEngine is lazily owned by the window's contentView
 *     (or the highest ancestor NSView for off-window subtrees) and cleaned up on
 *     teardown/dealloc.
 *   - All views and NSLayoutGuides in the subtree share root-relative top-down
 *     coordinates inside the persistent engine, enabling arbitrary cross-hierarchy
 *     constraints (grandchild-to-root, cousins, layout guides).
 *   - True 3-pass layout cycle:
 *       Pass 1: updateConstraintsForSubtreeIfNeeded (bottom-up)
 *       Pass 2: layoutSubtreeIfNeeded (solve + top-down frame application,
 *               respecting alignmentRectInsets and isFlipped)
 *       Pass 3: displayIfNeeded (driven by NSWindow)
 *   - Live resize updates root width/height via persistent NSISEngine edit
 *     variables (am_suggest) with zero constraint rebuilds.
 *   - fittingSize solves an isolated temporary engine with
 *     NSLayoutPriorityFittingSizeCompression (50.0f) without mutating live frames.
 */

#import <AppKit/NSView+AutoLayout.h>
#import <AppKit/NSLayoutGuide.h>
#import <AppKit/NSWindow.h>
#import <objc/runtime.h>
#include <math.h>

@interface NSLayoutConstraint (EdenAutoLayoutInternal)
- (void)_edenSetActiveFlag:(BOOL)active;
@end

/* Stock macOS SDK declares `extern const CGFloat NSViewNoIntrinsicMetric;` in AppKit.
 * CoreAutoLayout.h defines it as `static const`, so export the Mach-O symbol directly. */
extern const CGFloat _edenNSViewNoIntrinsicMetricExport
    __asm("_NSViewNoIntrinsicMetric");
const CGFloat _edenNSViewNoIntrinsicMetricExport
    __asm("_NSViewNoIntrinsicMetric") = -1.0;

/* Associated-object keys */
static char kEdenConstraintsKey;
static char kEdenTranslatesKey;
static char kEdenLayoutDirKey;
static char kEdenHuggingHKey;
static char kEdenHuggingVKey;
static char kEdenCompHKey;
static char kEdenCompVKey;
static char kEdenNeedsLayoutKey;
static char kEdenNeedsUpdateConstraintsKey;
static char kEdenEngineStateKey;
static char kEdenAnchorsKey;

/* ========================================================================= */
/* Persistent root layout engine state                                       */
/* ========================================================================= */

@interface _EdenLayoutEngineState : NSObject {
@public
    NSISEngine       *engine;
    NSISVariable     *rootMinXVar;
    NSISVariable     *rootMinYVar;
    NSISVariable     *rootWidthVar;
    NSISVariable     *rootHeightVar;
    BOOL              rootVarsInstalled;
    NSSize            lastRootSize;
    NSMutableArray   *installedConstraints;      /* explicit NSLayoutConstraints in engine */
    NSMutableArray   *installedAutoresizing;     /* synthesized NSAutoresizingMaskLayoutConstraints */
    NSMutableArray   *installedIntrinsicViews;   /* non-retaining pointer values (NSValue) */
    NSUInteger        lastSubtreeViewCount;
    NSUInteger        lastSubtreeConstraintCount;
    BOOL              structureDirty;
    BOOL              solving;
}
@end

@implementation _EdenLayoutEngineState

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        engine = [[NSISEngine alloc] init];
        installedConstraints = [[NSMutableArray alloc] init];
        installedAutoresizing = [[NSMutableArray alloc] init];
        installedIntrinsicViews = [[NSMutableArray alloc] init];
        lastRootSize = NSMakeSize(-1.0, -1.0);
        structureDirty = YES;
        solving = NO;
    }
    return self;
}

- (void)dealloc {
    [engine release];
    [installedConstraints release];
    [installedAutoresizing release];
    [installedIntrinsicViews release];
    [super dealloc];
}

@end

/* ========================================================================= */
/* Helpers                                                                   */
/* ========================================================================= */

static NSView *_edenViewForItem(id item) {
    if (item == nil) return nil;
    if ([item isKindOfClass:[NSView class]]) return (NSView *)item;
    if ([item isKindOfClass:[NSLayoutGuide class]]) return [(NSLayoutGuide *)item owningView];
    return nil;
}

static NSView *_edenCommonAncestor(NSView *v1, NSView *v2) {
    if (v1 == nil) return v2;
    if (v2 == nil || v1 == v2) return v1;
    NSView *a = v1;
    while (a != nil) {
        NSView *b = v2;
        while (b != nil) {
            if (a == b) return a;
            b = [b superview];
        }
        a = [a superview];
    }
    return v1;
}

static BOOL _edenItemInSet(id item, NSSet *viewSet) {
    if (item == nil) return YES;
    NSView *v = _edenViewForItem(item);
    return (v != nil && [viewSet containsObject:v]);
}

static void _edenCollectSubtree(NSView *view, NSMutableArray *viewsOut, NSMutableArray *constraintsOut) {
    if (view == nil) return;
    [viewsOut addObject:view];
    NSArray *cs = objc_getAssociatedObject(view, &kEdenConstraintsKey);
    if (cs != nil && [cs count] > 0) {
        [constraintsOut addObjectsFromArray:cs];
    }
    NSArray *subs = [view subviews];
    for (NSUInteger i = 0, n = [subs count]; i < n; i++) {
        _edenCollectSubtree([subs objectAtIndex:i], viewsOut, constraintsOut);
    }
}

/*
 * Synthesize real NSAutoresizingMaskLayoutConstraint constraints for a child
 * view whose translatesAutoresizingMaskIntoConstraints == YES inside its
 * superview `parent`. Coordinates are expressed in terms of parent's edges
 * and dimensions so resizing parent moves/scales the child accurately.
 */
static void _edenSynthesizeAutoresizingForView(NSView *child, NSView *parent, NSMutableArray *outList) {
    if (child == nil || parent == nil) return;
    NSRect parentBounds = [parent bounds];
    CGFloat pW = parentBounds.size.width;
    CGFloat pH = parentBounds.size.height;
    NSRect f = [child alignmentRectForFrame:[child frame]];
    NSUInteger mask = [child autoresizingMask];

    CGFloat leftMargin  = f.origin.x;
    CGFloat w           = f.size.width;
    CGFloat rightMargin = pW - (f.origin.x + w);

    BOOL flexL = (mask & NSViewMinXMargin) != 0;
    BOOL flexW = (mask & NSViewWidthSizable) != 0;
    BOOL flexR = (mask & NSViewMaxXMargin) != 0;

    if (!flexL && !flexW) {
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeLeft
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeLeft
                                                                       multiplier:1.0
                                                                         constant:leftMargin]];
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeWidth
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:nil
                                                                        attribute:NSLayoutAttributeNotAnAttribute
                                                                       multiplier:1.0
                                                                         constant:w]];
    } else if (!flexL && flexW && !flexR) {
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeLeft
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeLeft
                                                                       multiplier:1.0
                                                                         constant:leftMargin]];
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeRight
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeRight
                                                                       multiplier:1.0
                                                                         constant:-rightMargin]];
    } else if (flexL && !flexW && !flexR) {
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeRight
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeRight
                                                                       multiplier:1.0
                                                                         constant:-rightMargin]];
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeWidth
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:nil
                                                                        attribute:NSLayoutAttributeNotAnAttribute
                                                                       multiplier:1.0
                                                                         constant:w]];
    } else if (!flexL && flexW && flexR) {
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeLeft
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeLeft
                                                                       multiplier:1.0
                                                                         constant:leftMargin]];
        CGFloat denom = pW - leftMargin;
        CGFloat ratio = (denom > 1e-6) ? (w / denom) : 1.0;
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeWidth
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeWidth
                                                                       multiplier:ratio
                                                                         constant:-ratio * leftMargin]];
    } else if (flexL && flexW && !flexR) {
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeRight
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeRight
                                                                       multiplier:1.0
                                                                         constant:-rightMargin]];
        CGFloat denom = pW - rightMargin;
        CGFloat ratio = (denom > 1e-6) ? (w / denom) : 1.0;
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeWidth
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeWidth
                                                                       multiplier:ratio
                                                                         constant:-ratio * rightMargin]];
    } else if (flexL && !flexW && flexR) {
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeWidth
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:nil
                                                                        attribute:NSLayoutAttributeNotAnAttribute
                                                                       multiplier:1.0
                                                                         constant:w]];
        CGFloat flexSum = leftMargin + rightMargin;
        CGFloat ratio = (flexSum > 1e-6) ? (leftMargin / flexSum) : 0.5;
        /* child.left = parent.left + ratio * (parent.width - w) */
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeCenterX
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeRight
                                                                       multiplier:(pW > 1e-6 ? ((leftMargin + 0.5 * w) / pW) : 0.5)
                                                                         constant:0.0]];
        (void)ratio;
    } else {
        /* flexL && flexW && flexR: all proportional */
        CGFloat wRatio = (pW > 1e-6) ? (w / pW) : 1.0;
        CGFloat xRatio = (pW > 1e-6) ? ((leftMargin + 0.5 * w) / pW) : 0.5;
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeWidth
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeWidth
                                                                       multiplier:wRatio
                                                                         constant:0.0]];
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeCenterX
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeRight
                                                                       multiplier:xRatio
                                                                         constant:0.0]];
    }

    /* Vertical axis (convert to top-down respecting parent.isFlipped) */
    BOOL flipped = [parent isFlipped];
    CGFloat h = f.size.height;
    CGFloat topMargin    = flipped ? f.origin.y : (pH - (f.origin.y + h));
    CGFloat bottomMargin = flipped ? (pH - (f.origin.y + h)) : f.origin.y;
    BOOL flexTop    = flipped ? ((mask & NSViewMinYMargin) != 0) : ((mask & NSViewMaxYMargin) != 0);
    BOOL flexBottom = flipped ? ((mask & NSViewMaxYMargin) != 0) : ((mask & NSViewMinYMargin) != 0);
    BOOL flexH      = (mask & NSViewHeightSizable) != 0;

    if (!flexTop && !flexH) {
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeTop
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeTop
                                                                       multiplier:1.0
                                                                         constant:topMargin]];
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeHeight
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:nil
                                                                        attribute:NSLayoutAttributeNotAnAttribute
                                                                       multiplier:1.0
                                                                         constant:h]];
    } else if (!flexTop && flexH && !flexBottom) {
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeTop
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeTop
                                                                       multiplier:1.0
                                                                         constant:topMargin]];
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeBottom
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeBottom
                                                                       multiplier:1.0
                                                                         constant:-bottomMargin]];
    } else if (flexTop && !flexH && !flexBottom) {
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeBottom
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeBottom
                                                                       multiplier:1.0
                                                                         constant:-bottomMargin]];
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeHeight
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:nil
                                                                        attribute:NSLayoutAttributeNotAnAttribute
                                                                       multiplier:1.0
                                                                         constant:h]];
    } else if (!flexTop && flexH && flexBottom) {
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeTop
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeTop
                                                                       multiplier:1.0
                                                                         constant:topMargin]];
        CGFloat denom = pH - topMargin;
        CGFloat ratio = (denom > 1e-6) ? (h / denom) : 1.0;
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeHeight
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeHeight
                                                                       multiplier:ratio
                                                                         constant:-ratio * topMargin]];
    } else if (flexTop && flexH && !flexBottom) {
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeBottom
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeBottom
                                                                       multiplier:1.0
                                                                         constant:-bottomMargin]];
        CGFloat denom = pH - bottomMargin;
        CGFloat ratio = (denom > 1e-6) ? (h / denom) : 1.0;
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeHeight
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeHeight
                                                                       multiplier:ratio
                                                                         constant:-ratio * bottomMargin]];
    } else if (flexTop && !flexH && flexBottom) {
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeHeight
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:nil
                                                                        attribute:NSLayoutAttributeNotAnAttribute
                                                                       multiplier:1.0
                                                                         constant:h]];
        CGFloat yRatio = (pH > 1e-6) ? ((topMargin + 0.5 * h) / pH) : 0.5;
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeCenterY
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeBottom
                                                                       multiplier:yRatio
                                                                         constant:0.0]];
    } else {
        CGFloat hRatio = (pH > 1e-6) ? (h / pH) : 1.0;
        CGFloat yRatio = (pH > 1e-6) ? ((topMargin + 0.5 * h) / pH) : 0.5;
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeHeight
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeHeight
                                                                       multiplier:hRatio
                                                                         constant:0.0]];
        [outList addObject:[NSAutoresizingMaskLayoutConstraint constraintWithItem:child
                                                                        attribute:NSLayoutAttributeCenterY
                                                                        relatedBy:NSLayoutRelationEqual
                                                                           toItem:parent
                                                                        attribute:NSLayoutAttributeBottom
                                                                       multiplier:yRatio
                                                                         constant:0.0]];
    }
}

/* ========================================================================= */
/* NSView (NSAutoLayout)                                                     */
/* ========================================================================= */

@implementation NSView (NSAutoLayout)

/* ---- Layout engine root discovery ---- */

- (NSView *)_edenLayoutEngineRoot {
    NSWindow *win = [self window];
    NSView *content = (win != nil) ? [win contentView] : nil;
    if (content != nil) {
        NSView *cur = self;
        while (cur != nil) {
            if (cur == content) return content;
            cur = [cur superview];
        }
    }
    NSView *top = self;
    while ([top superview] != nil) {
        top = [top superview];
    }
    return top;
}

- (_EdenLayoutEngineState *)_edenEngineStateCreate:(BOOL)create {
    NSView *root = [self _edenLayoutEngineRoot];
    _EdenLayoutEngineState *state = objc_getAssociatedObject(root, &kEdenEngineStateKey);
    if (state == nil && create) {
        state = [[[_EdenLayoutEngineState alloc] init] autorelease];
        objc_setAssociatedObject(root, &kEdenEngineStateKey, state, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    return state;
}

- (NSISEngine *)_edenLayoutEngine {
    _EdenLayoutEngineState *state = [self _edenEngineStateCreate:NO];
    return state ? state->engine : nil;
}

- (void)_edenMarkEngineStructureDirty {
    _EdenLayoutEngineState *state = [self _edenEngineStateCreate:NO];
    if (state != nil) {
        state->structureDirty = YES;
    }
}

- (void)_edenTeardownLayoutEngine {
    objc_setAssociatedObject(self, &kEdenEngineStateKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

- (void)_edenRemoveConstraintsReferencingSubtreeFromAncestors:(NSView *)oldSuperview {
    if (oldSuperview == nil) return;
    NSMutableArray *subtreeViews = [NSMutableArray array];
    _edenCollectSubtree(self, subtreeViews, nil);
    NSSet *removedViews = [NSSet setWithArray:subtreeViews];

    NSView *ancestor = oldSuperview;
    while (ancestor != nil) {
        NSMutableArray *list = [ancestor _edenMutableConstraintsCreate:NO];
        if (list != nil && [list count] > 0) {
            NSMutableArray *toRemove = nil;
            for (NSUInteger i = 0, n = [list count]; i < n; i++) {
                NSLayoutConstraint *c = [list objectAtIndex:i];
                id item1 = c.firstItem;
                id item2 = c.secondItem;
                NSView *v1 = _edenViewForItem(item1);
                NSView *v2 = _edenViewForItem(item2);
                BOOL stale = (item1 == nil) ||
                             (v1 != nil && [removedViews containsObject:v1]) ||
                             (v2 != nil && [removedViews containsObject:v2]);
                if (stale) {
                    if (toRemove == nil) {
                        toRemove = [NSMutableArray array];
                    }
                    [toRemove addObject:c];
                }
            }
            if (toRemove != nil) {
                for (NSUInteger i = 0, n = [toRemove count]; i < n; i++) {
                    [ancestor removeConstraint:[toRemove objectAtIndex:i]];
                }
            }
        }
        ancestor = [ancestor superview];
    }
    [oldSuperview _edenMarkEngineStructureDirty];
    [oldSuperview setNeedsLayout:YES];
}

- (void)_edenCleanupAutoLayoutOnDealloc {
    NSArray *guides = [self layoutGuides];
    for (NSUInteger i = 0, n = [guides count]; i < n; i++) {
        NSLayoutGuide *g = [guides objectAtIndex:i];
        if ([g owningView] == self) {
            [g setOwningView:nil];
        }
    }
    NSMutableArray *list = [self _edenMutableConstraintsCreate:NO];
    if (list != nil) {
        for (NSUInteger i = 0, n = [list count]; i < n; i++) {
            NSLayoutConstraint *c = [list objectAtIndex:i];
            if ([c respondsToSelector:@selector(_edenSetActiveFlag:)]) {
                [c _edenSetActiveFlag:NO];
            }
        }
        [list removeAllObjects];
    }
    [self _edenTeardownLayoutEngine];
}

/* ---- Translates autoresizing mask ---- */

- (BOOL)translatesAutoresizingMaskIntoConstraints {
    NSNumber *v = objc_getAssociatedObject(self, &kEdenTranslatesKey);
    return (v != nil) ? [v boolValue] : YES;
}

- (void)setTranslatesAutoresizingMaskIntoConstraints:(BOOL)flag {
    if ([self translatesAutoresizingMaskIntoConstraints] == flag) return;
    objc_setAssociatedObject(self, &kEdenTranslatesKey,
                             [NSNumber numberWithBool:flag],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [self _edenMarkEngineStructureDirty];
    [self setNeedsLayout:YES];
    [[self superview] setNeedsLayout:YES];
}

/* ---- Layout direction (RTL / LTR) ---- */

- (NSUserInterfaceLayoutDirection)userInterfaceLayoutDirection {
    NSNumber *v = objc_getAssociatedObject(self, &kEdenLayoutDirKey);
    if (v != nil) {
        return (NSUserInterfaceLayoutDirection)[v integerValue];
    }
    NSView *sv = [self superview];
    if (sv != nil) {
        return [sv userInterfaceLayoutDirection];
    }
    return NSUserInterfaceLayoutDirectionLeftToRight;
}

- (void)setUserInterfaceLayoutDirection:(NSUserInterfaceLayoutDirection)direction {
    objc_setAssociatedObject(self, &kEdenLayoutDirKey,
                             [NSNumber numberWithInteger:(NSInteger)direction],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [self _edenMarkEngineStructureDirty];
    [self setNeedsLayout:YES];
}

/* ---- Alignment rect & baselines ---- */

- (NSEdgeInsets)alignmentRectInsets {
    return (NSEdgeInsets){0.0, 0.0, 0.0, 0.0};
}

- (NSRect)alignmentRectForFrame:(NSRect)frame {
    NSEdgeInsets ins = [self alignmentRectInsets];
    return NSMakeRect(frame.origin.x + ins.left,
                      frame.origin.y + ins.bottom,
                      frame.size.width - ins.left - ins.right,
                      frame.size.height - ins.top - ins.bottom);
}

- (NSRect)frameForAlignmentRect:(NSRect)alignmentRect {
    NSEdgeInsets ins = [self alignmentRectInsets];
    return NSMakeRect(alignmentRect.origin.x - ins.left,
                      alignmentRect.origin.y - ins.bottom,
                      alignmentRect.size.width + ins.left + ins.right,
                      alignmentRect.size.height + ins.top + ins.bottom);
}

- (CGFloat)firstBaselineOffsetFromTop {
    return 0.0;
}

- (CGFloat)lastBaselineOffsetFromBottom {
    return 0.0;
}

/* ---- Constraints storage ---- */

- (NSMutableArray *)_edenMutableConstraintsCreate:(BOOL)create {
    NSMutableArray *list = objc_getAssociatedObject(self, &kEdenConstraintsKey);
    if (list == nil && create) {
        list = [NSMutableArray array];
        objc_setAssociatedObject(self, &kEdenConstraintsKey, list, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    return list;
}

- (NSArray *)constraints {
    NSMutableArray *list = [self _edenMutableConstraintsCreate:NO];
    return list ? [NSArray arrayWithArray:list] : [NSArray array];
}

- (void)addConstraint:(NSLayoutConstraint *)constraint {
    if (constraint == nil) return;
    NSMutableArray *list = [self _edenMutableConstraintsCreate:YES];
    if ([list indexOfObjectIdenticalTo:constraint] == NSNotFound) {
        [list addObject:constraint];
        if ([constraint respondsToSelector:@selector(_edenSetActiveFlag:)]) {
            [constraint _edenSetActiveFlag:YES];
        }
        [self _edenMarkEngineStructureDirty];
        [self setNeedsLayout:YES];
    }
}

- (void)addConstraints:(NSArray *)constraints {
    for (NSLayoutConstraint *c in constraints) {
        [self addConstraint:c];
    }
}

- (void)removeConstraint:(NSLayoutConstraint *)constraint {
    if (constraint == nil) return;
    NSMutableArray *list = [self _edenMutableConstraintsCreate:NO];
    if (list != nil) {
        NSUInteger idx = [list indexOfObjectIdenticalTo:constraint];
        if (idx != NSNotFound) {
            [constraint retain];
            [list removeObjectAtIndex:idx];
            if ([constraint respondsToSelector:@selector(_edenSetActiveFlag:)]) {
                [constraint _edenSetActiveFlag:NO];
            }
            _EdenLayoutEngineState *state = [self _edenEngineStateCreate:NO];
            if (state != nil) {
                [state->engine removeLayoutConstraint:constraint];
                [state->installedConstraints removeObjectIdenticalTo:constraint];
                state->structureDirty = YES;
            }
            [constraint release];
            [self setNeedsLayout:YES];
        }
    }
}

- (void)removeConstraints:(NSArray *)constraints {
    NSArray *copy = [constraints copy];
    for (NSLayoutConstraint *c in copy) {
        [self removeConstraint:c];
    }
    [copy release];
}

- (void)_edenInstallConstraint:(NSLayoutConstraint *)constraint {
    if (constraint == nil) return;
    NSView *v1 = _edenViewForItem(constraint.firstItem);
    NSView *v2 = _edenViewForItem(constraint.secondItem);
    NSView *host = _edenCommonAncestor(v1, v2);
    if (host == nil) host = self;
    [host addConstraint:constraint];
}

- (void)_edenUninstallConstraint:(NSLayoutConstraint *)constraint {
    if (constraint == nil) return;
    NSView *v1 = _edenViewForItem(constraint.firstItem);
    NSView *v2 = _edenViewForItem(constraint.secondItem);
    NSView *host = _edenCommonAncestor(v1, v2);
    if (host != nil) {
        [host removeConstraint:constraint];
    }
    [self removeConstraint:constraint];
    /* Also remove from any ancestor if reparented after install */
    NSView *cur = [self superview];
    while (cur != nil) {
        [cur removeConstraint:constraint];
        cur = [cur superview];
    }
}

- (void)_edenConstraintConstantDidChange:(NSLayoutConstraint *)constraint {
    (void)constraint;
    [self setNeedsLayout:YES];
    [[self _edenLayoutEngineRoot] setNeedsLayout:YES];
}

- (void)_edenLayoutGuidesDidChange {
    [self _edenMarkEngineStructureDirty];
    [self setNeedsLayout:YES];
}

/* ---- Layout Anchors ---- */

- (id)_edenAnchorForAttribute:(NSLayoutAttribute)attr cls:(Class)cls name:(NSString *)name {
    NSMutableDictionary *map = objc_getAssociatedObject(self, &kEdenAnchorsKey);
    if (map == nil) {
        map = [NSMutableDictionary dictionaryWithCapacity:12];
        objc_setAssociatedObject(self, &kEdenAnchorsKey, map, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    NSNumber *key = [NSNumber numberWithInteger:(NSInteger)attr];
    id a = [map objectForKey:key];
    if (a == nil) {
        a = [cls anchorWithItem:self attribute:attr name:name];
        [map setObject:a forKey:key];
    }
    return a;
}

- (NSLayoutXAxisAnchor *)leadingAnchor       { return [self _edenAnchorForAttribute:NSLayoutAttributeLeading       cls:[NSLayoutXAxisAnchor class] name:@"leading"]; }
- (NSLayoutXAxisAnchor *)trailingAnchor      { return [self _edenAnchorForAttribute:NSLayoutAttributeTrailing      cls:[NSLayoutXAxisAnchor class] name:@"trailing"]; }
- (NSLayoutXAxisAnchor *)leftAnchor          { return [self _edenAnchorForAttribute:NSLayoutAttributeLeft          cls:[NSLayoutXAxisAnchor class] name:@"left"]; }
- (NSLayoutXAxisAnchor *)rightAnchor         { return [self _edenAnchorForAttribute:NSLayoutAttributeRight         cls:[NSLayoutXAxisAnchor class] name:@"right"]; }
- (NSLayoutYAxisAnchor *)topAnchor           { return [self _edenAnchorForAttribute:NSLayoutAttributeTop           cls:[NSLayoutYAxisAnchor class] name:@"top"]; }
- (NSLayoutYAxisAnchor *)bottomAnchor        { return [self _edenAnchorForAttribute:NSLayoutAttributeBottom        cls:[NSLayoutYAxisAnchor class] name:@"bottom"]; }
- (NSLayoutDimension *)widthAnchor           { return [self _edenAnchorForAttribute:NSLayoutAttributeWidth         cls:[NSLayoutDimension class]   name:@"width"]; }
- (NSLayoutDimension *)heightAnchor          { return [self _edenAnchorForAttribute:NSLayoutAttributeHeight        cls:[NSLayoutDimension class]   name:@"height"]; }
- (NSLayoutXAxisAnchor *)centerXAnchor       { return [self _edenAnchorForAttribute:NSLayoutAttributeCenterX       cls:[NSLayoutXAxisAnchor class] name:@"centerX"]; }
- (NSLayoutYAxisAnchor *)centerYAnchor       { return [self _edenAnchorForAttribute:NSLayoutAttributeCenterY       cls:[NSLayoutYAxisAnchor class] name:@"centerY"]; }
- (NSLayoutYAxisAnchor *)firstBaselineAnchor { return [self _edenAnchorForAttribute:NSLayoutAttributeFirstBaseline cls:[NSLayoutYAxisAnchor class] name:@"firstBaseline"]; }
- (NSLayoutYAxisAnchor *)lastBaselineAnchor  { return [self _edenAnchorForAttribute:NSLayoutAttributeLastBaseline  cls:[NSLayoutYAxisAnchor class] name:@"lastBaseline"]; }

/* ---- Intrinsic Content Size & Hugging / Compression Resistance ---- */

- (NSSize)intrinsicContentSize {
    return NSMakeSize(NSViewNoIntrinsicMetric, NSViewNoIntrinsicMetric);
}

- (void)invalidateIntrinsicContentSize {
    [self _edenMarkEngineStructureDirty];
    [self setNeedsLayout:YES];
    [[self superview] setNeedsLayout:YES];
}

- (NSLayoutPriority)contentHuggingPriorityForOrientation:(NSLayoutConstraintOrientation)orientation {
    const void *key = (orientation == NSLayoutConstraintOrientationHorizontal) ? &kEdenHuggingHKey : &kEdenHuggingVKey;
    NSNumber *n = objc_getAssociatedObject(self, key);
    return (n != nil) ? [n floatValue] : NSLayoutPriorityDefaultLow;
}

- (void)setContentHuggingPriority:(NSLayoutPriority)priority forOrientation:(NSLayoutConstraintOrientation)orientation {
    const void *key = (orientation == NSLayoutConstraintOrientationHorizontal) ? &kEdenHuggingHKey : &kEdenHuggingVKey;
    objc_setAssociatedObject(self, key, [NSNumber numberWithFloat:priority], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [self _edenMarkEngineStructureDirty];
    [self setNeedsLayout:YES];
}

- (NSLayoutPriority)contentCompressionResistancePriorityForOrientation:(NSLayoutConstraintOrientation)orientation {
    const void *key = (orientation == NSLayoutConstraintOrientationHorizontal) ? &kEdenCompHKey : &kEdenCompVKey;
    NSNumber *n = objc_getAssociatedObject(self, key);
    return (n != nil) ? [n floatValue] : NSLayoutPriorityDefaultHigh;
}

- (void)setContentCompressionResistancePriority:(NSLayoutPriority)priority forOrientation:(NSLayoutConstraintOrientation)orientation {
    const void *key = (orientation == NSLayoutConstraintOrientationHorizontal) ? &kEdenCompHKey : &kEdenCompVKey;
    objc_setAssociatedObject(self, key, [NSNumber numberWithFloat:priority], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [self _edenMarkEngineStructureDirty];
    [self setNeedsLayout:YES];
}

/* ---- Layout Cycle Flags ---- */

- (BOOL)needsLayout {
    NSNumber *n = objc_getAssociatedObject(self, &kEdenNeedsLayoutKey);
    return (n != nil) ? [n boolValue] : NO;
}

- (void)setNeedsLayout:(BOOL)flag {
    objc_setAssociatedObject(self, &kEdenNeedsLayoutKey,
                             [NSNumber numberWithBool:flag],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    if (flag) {
        NSWindow *w = [self window];
        if (w != nil) [w setViewsNeedDisplay:YES];
    }
}

- (BOOL)needsUpdateConstraints {
    NSNumber *n = objc_getAssociatedObject(self, &kEdenNeedsUpdateConstraintsKey);
    return (n != nil) ? [n boolValue] : NO;
}

- (void)setNeedsUpdateConstraints:(BOOL)flag {
    objc_setAssociatedObject(self, &kEdenNeedsUpdateConstraintsKey,
                             [NSNumber numberWithBool:flag],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    if (flag) {
        [self _edenMarkEngineStructureDirty];
        [self setNeedsLayout:YES];
    }
}

- (void)updateConstraints {
    [self setNeedsUpdateConstraints:NO];
}

- (void)updateConstraintsIfNeeded {
    if ([self needsUpdateConstraints]) {
        [self updateConstraints];
    }
}

/* Pass 1: bottom-up constraint update */
- (void)updateConstraintsForSubtreeIfNeeded {
    NSArray *subs = [[self subviews] copy];
    for (NSUInteger i = 0, n = [subs count]; i < n; i++) {
        [[subs objectAtIndex:i] updateConstraintsForSubtreeIfNeeded];
    }
    [subs release];
    [self updateConstraintsIfNeeded];
}

/* ---- Persistent Engine Sync & Solve ---- */

- (BOOL)_edenSubtreeUsesAutoLayout:(NSArray *)views constraints:(NSArray *)constraints {
    if ([constraints count] > 0) return YES;
    for (NSUInteger i = 0, n = [views count]; i < n; i++) {
        NSView *v = [views objectAtIndex:i];
        if (![v translatesAutoresizingMaskIntoConstraints]) return YES;
        if ([[v layoutGuides] count] > 0) return YES;
    }
    return NO;
}

- (void)_edenEnsureRootEditVarsInState:(_EdenLayoutEngineState *)state forSize:(NSSize)alignSize {
    NSISEngine *engine = state->engine;
    if (!state->rootVarsInstalled) {
        state->rootMinXVar   = [engine minXVariableForItem:self];
        state->rootMinYVar   = [engine minYVariableForItem:self];
        state->rootWidthVar  = [engine widthVariableForItem:self];
        state->rootHeightVar = [engine heightVariableForItem:self];

        [engine tryToAddConstraintWithMarker:@"eden-root-minX"
                                  expression:[NSISLinearExpression expressionWithVariable:state->rootMinXVar coefficient:1.0 constant:0.0]
                                    relation:NSLayoutRelationEqual
                                    priority:NSLayoutPriorityRequired
                mutuallyExclusiveConstraints:NULL];
        [engine tryToAddConstraintWithMarker:@"eden-root-minY"
                                  expression:[NSISLinearExpression expressionWithVariable:state->rootMinYVar coefficient:1.0 constant:0.0]
                                    relation:NSLayoutRelationEqual
                                    priority:NSLayoutPriorityRequired
                mutuallyExclusiveConstraints:NULL];

        [engine addEditVariable:state->rootWidthVar priority:NSLayoutPriorityRequired];
        [engine addEditVariable:state->rootHeightVar priority:NSLayoutPriorityRequired];
        state->rootVarsInstalled = YES;
    }

    if (fabs(alignSize.width - state->lastRootSize.width) > 1e-9 ||
        fabs(alignSize.height - state->lastRootSize.height) > 1e-9) {
        [engine suggestValue:(double)alignSize.width forEditVariable:state->rootWidthVar];
        [engine suggestValue:(double)alignSize.height forEditVariable:state->rootHeightVar];
        state->lastRootSize = alignSize;
    }
}

- (void)_edenReconcileEngineState:(_EdenLayoutEngineState *)state
                            views:(NSArray *)views
                      constraints:(NSArray *)constraints {
    NSISEngine *engine = state->engine;
    NSSet *viewSet = [NSSet setWithArray:views];

    /* 1. Remove explicit constraints no longer in subtree or with invalid items */
    NSSet *wantedConstraints = [NSSet setWithArray:constraints];
    NSMutableArray *toRemove = [NSMutableArray array];
    for (NSUInteger i = 0, n = [state->installedConstraints count]; i < n; i++) {
        NSLayoutConstraint *c = [state->installedConstraints objectAtIndex:i];
        id item1 = c.firstItem;
        id item2 = c.secondItem;
        if (![wantedConstraints containsObject:c] ||
            item1 == nil ||
            !_edenItemInSet(item1, viewSet) ||
            !_edenItemInSet(item2, viewSet)) {
            [toRemove addObject:c];
        }
    }
    for (NSUInteger i = 0, n = [toRemove count]; i < n; i++) {
        NSLayoutConstraint *c = [toRemove objectAtIndex:i];
        [engine removeLayoutConstraint:c];
        [state->installedConstraints removeObjectIdenticalTo:c];
    }

    /* 2. Remove old synthesized autoresizing constraints (rebuilt cleanly) */
    for (NSUInteger i = 0, n = [state->installedAutoresizing count]; i < n; i++) {
        [engine removeLayoutConstraint:[state->installedAutoresizing objectAtIndex:i]];
    }
    [state->installedAutoresizing removeAllObjects];

    /* 3. Remove old intrinsic content size constraints */
    for (NSUInteger i = 0, n = [state->installedIntrinsicViews count]; i < n; i++) {
        id item = [[state->installedIntrinsicViews objectAtIndex:i] pointerValue];
        [engine removeIntrinsicContentSizeForItem:item];
    }
    [state->installedIntrinsicViews removeAllObjects];

    /* 4. Add new explicit constraints whose items are inside this subtree */
    NSSet *alreadyInstalled = [NSSet setWithArray:state->installedConstraints];
    for (NSUInteger i = 0, n = [constraints count]; i < n; i++) {
        NSLayoutConstraint *c = [constraints objectAtIndex:i];
        if ([alreadyInstalled containsObject:c]) continue;
        id item1 = c.firstItem;
        id item2 = c.secondItem;
        if (item1 == nil || !_edenItemInSet(item1, viewSet) || !_edenItemInSet(item2, viewSet)) {
            continue;
        }
        [engine addLayoutConstraint:c];
        [state->installedConstraints addObject:c];
    }

    /* 5. Synthesize autoresizing mask constraints & intrinsic content sizes */
    for (NSUInteger i = 0, n = [views count]; i < n; i++) {
        NSView *v = [views objectAtIndex:i];
        if (v != self && [v translatesAutoresizingMaskIntoConstraints]) {
            NSView *parent = [v superview];
            if (parent != nil && [viewSet containsObject:parent]) {
                NSMutableArray *autoCs = [NSMutableArray arrayWithCapacity:4];
                _edenSynthesizeAutoresizingForView(v, parent, autoCs);
                for (NSUInteger j = 0, m = [autoCs count]; j < m; j++) {
                    NSLayoutConstraint *ac = [autoCs objectAtIndex:j];
                    [engine addLayoutConstraint:ac];
                    [state->installedAutoresizing addObject:ac];
                }
            }
        } else if (![v translatesAutoresizingMaskIntoConstraints]) {
            NSSize intr = [v intrinsicContentSize];
            if (intr.width != NSViewNoIntrinsicMetric || intr.height != NSViewNoIntrinsicMetric) {
                [engine addIntrinsicContentSize:intr
                                        forItem:v
                      horizontalHuggingPriority:[v contentHuggingPriorityForOrientation:NSLayoutConstraintOrientationHorizontal]
                        verticalHuggingPriority:[v contentHuggingPriorityForOrientation:NSLayoutConstraintOrientationVertical]
          horizontalCompressionResistancePriority:[v contentCompressionResistancePriorityForOrientation:NSLayoutConstraintOrientationHorizontal]
            verticalCompressionResistancePriority:[v contentCompressionResistancePriorityForOrientation:NSLayoutConstraintOrientationVertical]];
                [state->installedIntrinsicViews addObject:[NSValue valueWithPointer:v]];
            }
        }
    }

    state->lastSubtreeViewCount = [views count];
    state->lastSubtreeConstraintCount = [constraints count];
    state->structureDirty = NO;
}

- (void)_edenApplySolvedFramesFromEngine:(NSISEngine *)engine
                           myAlignInRoot:(NSRect)myAlignInRoot
                        constrainedItems:(NSSet *)constrainedItems {
    NSEdgeInsets myInsets = [self alignmentRectInsets];
    BOOL myFlipped = [self isFlipped];
    CGFloat myBoundsH = [self bounds].size.height;

    /* Update any NSLayoutGuides owned by self */
    NSArray *guides = [self layoutGuides];
    NSUInteger gn = [guides count];
    for (NSUInteger i = 0; i < gn; i++) {
        NSLayoutGuide *g = [guides objectAtIndex:i];
        NSRect gRoot = [engine solvedFrameForItem:g];
        CGFloat gx = (gRoot.origin.x - myAlignInRoot.origin.x) + myInsets.left;
        CGFloat gTop = (gRoot.origin.y - myAlignInRoot.origin.y) + myInsets.top;
        CGFloat gw = (gRoot.size.width > 0.0) ? gRoot.size.width : 0.0;
        CGFloat gh = (gRoot.size.height > 0.0) ? gRoot.size.height : 0.0;
        CGFloat gy = myFlipped ? gTop : (myBoundsH - gTop - gh);
        [g _edenSetSolvedFrame:NSMakeRect(gx, gy, gw, gh)];
    }

    /* Apply frames to direct subviews, then recurse top-down */
    NSArray *subs = [self subviews];
    for (NSUInteger i = 0, n = [subs count]; i < n; i++) {
        NSView *sub = [subs objectAtIndex:i];
        NSRect sRoot = [engine solvedFrameForItem:sub];
        if (![sub translatesAutoresizingMaskIntoConstraints] &&
            (constrainedItems == nil || [constrainedItems containsObject:[NSValue valueWithPointer:sub]])) {
            NSEdgeInsets sInsets = [sub alignmentRectInsets];
            CGFloat alignX   = (sRoot.origin.x - myAlignInRoot.origin.x) + myInsets.left;
            CGFloat alignTop = (sRoot.origin.y - myAlignInRoot.origin.y) + myInsets.top;
            CGFloat alignW   = (sRoot.size.width > 0.0) ? sRoot.size.width : 0.0;
            CGFloat alignH   = (sRoot.size.height > 0.0) ? sRoot.size.height : 0.0;

            CGFloat frameX   = alignX - sInsets.left;
            CGFloat frameTop = alignTop - sInsets.top;
            CGFloat frameW   = alignW + sInsets.left + sInsets.right;
            CGFloat frameH   = alignH + sInsets.top + sInsets.bottom;
            CGFloat frameY   = myFlipped ? frameTop : (myBoundsH - frameTop - frameH);

            CGFloat minX = round(frameX);
            CGFloat maxX = round(frameX + frameW);
            CGFloat minY = round(frameY);
            CGFloat maxY = round(frameY + frameH);
            NSRect newFrame = NSMakeRect(minX, minY,
                                         (maxX > minX) ? (maxX - minX) : 0.0,
                                         (maxY > minY) ? (maxY - minY) : 0.0);
            NSRect oldFrame = [sub frame];
            if (fabs(newFrame.origin.x - oldFrame.origin.x) > 1e-6 ||
                fabs(newFrame.origin.y - oldFrame.origin.y) > 1e-6 ||
                fabs(newFrame.size.width - oldFrame.size.width) > 1e-6 ||
                fabs(newFrame.size.height - oldFrame.size.height) > 1e-6) {
                [sub setFrame:newFrame];
            }
        }
        [sub _edenApplySolvedFramesFromEngine:engine myAlignInRoot:sRoot constrainedItems:constrainedItems];
    }
}

static NSSet *_edenConstrainedItemPointers(_EdenLayoutEngineState *state) {
    NSMutableSet *set = [NSMutableSet setWithCapacity:[state->installedConstraints count] * 2];
    for (NSUInteger i = 0, n = [state->installedConstraints count]; i < n; i++) {
        NSLayoutConstraint *c = [state->installedConstraints objectAtIndex:i];
        id a = c.firstItem;
        id b = c.secondItem;
        if (a != nil) [set addObject:[NSValue valueWithPointer:a]];
        if (b != nil) [set addObject:[NSValue valueWithPointer:b]];
    }
    return set;
}

- (void)_edenSolvePersistentEngine {
    NSView *root = [self _edenLayoutEngineRoot];
    _EdenLayoutEngineState *state = [root _edenEngineStateCreate:NO];
    if (state != nil && state->solving) return;

    NSMutableArray *views = [NSMutableArray array];
    NSMutableArray *constraints = [NSMutableArray array];
    _edenCollectSubtree(root, views, constraints);

    if (![root _edenSubtreeUsesAutoLayout:views constraints:constraints]) {
        return;
    }

    if (state == nil) {
        state = [root _edenEngineStateCreate:YES];
    }

    state->solving = YES;
    NSRect rootAlign = [root alignmentRectForFrame:[root bounds]];
    [root _edenEnsureRootEditVarsInState:state forSize:rootAlign.size];

    if (state->structureDirty ||
        [views count] != state->lastSubtreeViewCount ||
        [constraints count] != state->lastSubtreeConstraintCount) {
        [root _edenReconcileEngineState:state views:views constraints:constraints];
    }

    [state->engine optimize];
    NSRect rootSolved = [state->engine solvedFrameForItem:root];
    [root _edenApplySolvedFramesFromEngine:state->engine myAlignInRoot:rootSolved constrainedItems:_edenConstrainedItemPointers(state)];
    state->solving = NO;
}

/* Fast-path incremental live resize via persistent edit variables (am_suggest) */
- (void)_edenLiveResizeToSize:(NSSize)newSize {
    NSView *root = [self _edenLayoutEngineRoot];
    _EdenLayoutEngineState *state = [root _edenEngineStateCreate:NO];
    if (state == nil || !state->rootVarsInstalled || state->structureDirty) {
        [root layoutSubtreeIfNeeded];
        return;
    }
    if (state->solving) return;

    state->solving = YES;
    NSEdgeInsets rootIns = [root alignmentRectInsets];
    NSSize alignSize = NSMakeSize(newSize.width - rootIns.left - rootIns.right,
                                  newSize.height - rootIns.top - rootIns.bottom);
    [root _edenEnsureRootEditVarsInState:state forSize:alignSize];
    [state->engine optimize];
    NSRect rootSolved = [state->engine solvedFrameForItem:root];
    [root _edenApplySolvedFramesFromEngine:state->engine myAlignInRoot:rootSolved constrainedItems:_edenConstrainedItemPointers(state)];
    state->solving = NO;
}

/* ---- Pass 2: layout & layoutSubtreeIfNeeded ---- */

- (void)layout {
    [self setNeedsLayout:NO];
}

- (void)_edenRunCustomLayoutTopDown {
    if ([self needsLayout]) {
        [self layout];
    }
    NSArray *subs = [[self subviews] copy];
    for (NSUInteger i = 0, n = [subs count]; i < n; i++) {
        [[subs objectAtIndex:i] _edenRunCustomLayoutTopDown];
    }
    [subs release];
}

- (void)layoutSubtreeIfNeeded {
    NSView *root = [self _edenLayoutEngineRoot];

    /* Pass 1: bottom-up updateConstraints */
    [root updateConstraintsForSubtreeIfNeeded];

    /* Pass 2a: solve persistent NSISEngine and apply frames top-down */
    [root _edenSolvePersistentEngine];

    /* Pass 2b: invoke custom -layout overrides top-down */
    [self _edenRunCustomLayoutTopDown];
}

/* ---- fittingSize (isolated temporary engine, FittingSizeCompression = 50.0f) ---- */

- (NSSize)fittingSize {
    [self updateConstraintsForSubtreeIfNeeded];

    NSMutableArray *views = [NSMutableArray array];
    NSMutableArray *constraints = [NSMutableArray array];
    _edenCollectSubtree(self, views, constraints);

    if (![self _edenSubtreeUsesAutoLayout:views constraints:constraints]) {
        NSSize intr = [self intrinsicContentSize];
        if (intr.width != NSViewNoIntrinsicMetric && intr.height != NSViewNoIntrinsicMetric) {
            return intr;
        }
        return [self frame].size;
    }

    NSISEngine *tmp = [[NSISEngine alloc] init];
    tmp.logsInfeasibilityToStderr = NO;

    /* Pin self origin at (0, 0) */
    NSISVariable *xVar = [tmp minXVariableForItem:self];
    NSISVariable *yVar = [tmp minYVariableForItem:self];
    NSISVariable *wVar = [tmp widthVariableForItem:self];
    NSISVariable *hVar = [tmp heightVariableForItem:self];

    [tmp tryToAddConstraintWithMarker:@"fit-minX"
                           expression:[NSISLinearExpression expressionWithVariable:xVar coefficient:1.0 constant:0.0]
                             relation:NSLayoutRelationEqual
                             priority:NSLayoutPriorityRequired
         mutuallyExclusiveConstraints:NULL];
    [tmp tryToAddConstraintWithMarker:@"fit-minY"
                           expression:[NSISLinearExpression expressionWithVariable:yVar coefficient:1.0 constant:0.0]
                             relation:NSLayoutRelationEqual
                             priority:NSLayoutPriorityRequired
         mutuallyExclusiveConstraints:NULL];

    /* Compress width & height at NSLayoutPriorityFittingSizeCompression (50.0f) */
    [tmp tryToAddConstraintWithMarker:@"fit-compress-w"
                           expression:[NSISLinearExpression expressionWithVariable:wVar coefficient:1.0 constant:0.0]
                             relation:NSLayoutRelationEqual
                             priority:NSLayoutPriorityFittingSizeCompression
         mutuallyExclusiveConstraints:NULL];
    [tmp tryToAddConstraintWithMarker:@"fit-compress-h"
                           expression:[NSISLinearExpression expressionWithVariable:hVar coefficient:1.0 constant:0.0]
                             relation:NSLayoutRelationEqual
                             priority:NSLayoutPriorityFittingSizeCompression
         mutuallyExclusiveConstraints:NULL];

    NSSet *viewSet = [NSSet setWithArray:views];
    for (NSUInteger i = 0, n = [constraints count]; i < n; i++) {
        NSLayoutConstraint *c = [constraints objectAtIndex:i];
        id item1 = c.firstItem;
        id item2 = c.secondItem;
        if (item1 == nil || !_edenItemInSet(item1, viewSet) || !_edenItemInSet(item2, viewSet)) {
            continue;
        }
        /* Do not overwrite c.engine (keep live engine pointer intact) */
        NSISEngine *savedEng = c.engine;
        [tmp addLayoutConstraint:c];
        c.engine = savedEng;
    }

    for (NSUInteger i = 0, n = [views count]; i < n; i++) {
        NSView *v = [views objectAtIndex:i];
        if (v != self && [v translatesAutoresizingMaskIntoConstraints]) {
            NSView *parent = [v superview];
            if (parent != nil && [viewSet containsObject:parent]) {
                NSMutableArray *autoCs = [NSMutableArray arrayWithCapacity:4];
                _edenSynthesizeAutoresizingForView(v, parent, autoCs);
                for (NSUInteger j = 0, m = [autoCs count]; j < m; j++) {
                    [tmp addLayoutConstraint:[autoCs objectAtIndex:j]];
                }
            }
        } else if (![v translatesAutoresizingMaskIntoConstraints] || v == self) {
            NSSize intr = [v intrinsicContentSize];
            if (intr.width != NSViewNoIntrinsicMetric || intr.height != NSViewNoIntrinsicMetric) {
                [tmp addIntrinsicContentSize:intr
                                     forItem:v
                   horizontalHuggingPriority:[v contentHuggingPriorityForOrientation:NSLayoutConstraintOrientationHorizontal]
                     verticalHuggingPriority:[v contentHuggingPriorityForOrientation:NSLayoutConstraintOrientationVertical]
       horizontalCompressionResistancePriority:[v contentCompressionResistancePriorityForOrientation:NSLayoutConstraintOrientationHorizontal]
         verticalCompressionResistancePriority:[v contentCompressionResistancePriorityForOrientation:NSLayoutConstraintOrientationVertical]];
            }
        }
    }

    [tmp optimize];
    double w = [tmp valueForVariable:wVar];
    double h = [tmp valueForVariable:hVar];
    [tmp release];

    if (w < 0.0) w = 0.0;
    if (h < 0.0) h = 0.0;
    NSEdgeInsets ins = [self alignmentRectInsets];
    return NSMakeSize((CGFloat)(w + ins.left + ins.right),
                      (CGFloat)(h + ins.top + ins.bottom));
}

/* ---- Introspection ---- */

static BOOL _edenAttrInOrientation(NSLayoutAttribute attr, NSLayoutConstraintOrientation orientation) {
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
    NSMutableArray *res = [NSMutableArray array];
    NSView *cur = self;
    while (cur != nil) {
        for (NSLayoutConstraint *c in [cur constraints]) {
            BOOL match = (c.firstItem == self && _edenAttrInOrientation(c.firstAttribute, orientation)) ||
                         (c.secondItem == self && _edenAttrInOrientation(c.secondAttribute, orientation));
            if (match) [res addObject:c];
        }
        cur = [cur superview];
    }
    return res;
}

- (BOOL)hasAmbiguousLayout {
    if ([self translatesAutoresizingMaskIntoConstraints]) return NO;
    NSSize intr = [self intrinsicContentSize];
    NSUInteger hCount = [[self constraintsAffectingLayoutForOrientation:NSLayoutConstraintOrientationHorizontal] count]
                        + (intr.width != NSViewNoIntrinsicMetric ? 1 : 0);
    NSUInteger vCount = [[self constraintsAffectingLayoutForOrientation:NSLayoutConstraintOrientationVertical] count]
                        + (intr.height != NSViewNoIntrinsicMetric ? 1 : 0);
    return (hCount < 2 || vCount < 2);
}

@end
