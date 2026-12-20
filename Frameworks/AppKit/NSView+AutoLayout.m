/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSView+AutoLayout.m -- Cassowary Auto Layout pass wired into AppKit NSView.
 */

#import <AppKit/NSView+AutoLayout.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSControl.h>
#import <AppKit/NSButton.h>
#import <AppKit/NSTextField.h>
#import <AppKit/NSCell.h>
#import <objc/runtime.h>
#include <math.h>

@interface _NSViewAutoLayoutState : NSObject {
@public
    BOOL translatesAutoresizingMaskIntoConstraints;
    BOOL needsLayout;
    BOOL needsUpdateConstraints;
    BOOL hasSolvedOnce;
    BOOL inLayout;
    BOOL inUpdateConstraints;
    NSRect lastSolvedBounds;
    NSMutableArray *constraints;
    NSLayoutPriority hHugging;
    NSLayoutPriority vHugging;
    NSLayoutPriority hCompression;
    NSLayoutPriority vCompression;
}
@end

@implementation _NSViewAutoLayoutState
- (instancetype)init {
    self = [super init];
    if (self) {
        translatesAutoresizingMaskIntoConstraints = YES;
        needsLayout = NO;
        needsUpdateConstraints = NO;
        hasSolvedOnce = NO;
        lastSolvedBounds = NSZeroRect;
        constraints = [[NSMutableArray alloc] init];
        hHugging = NSLayoutPriorityDefaultLow;
        vHugging = NSLayoutPriorityDefaultLow;
        hCompression = NSLayoutPriorityDefaultHigh;
        vCompression = NSLayoutPriorityDefaultHigh;
    }
    return self;
}
- (void)dealloc {
    [constraints release];
    [super dealloc];
}
@end

static const char kALStateKey = 0;

static _NSViewAutoLayoutState *al_state(NSView *view, BOOL create) {
    _NSViewAutoLayoutState *st = objc_getAssociatedObject(view, &kALStateKey);
    if (!st && create) {
        st = [[_NSViewAutoLayoutState alloc] init];
        objc_setAssociatedObject(view, &kALStateKey, st, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [st release];
    }
    return st;
}

@implementation NSView (NSAutoLayout)

- (BOOL)translatesAutoresizingMaskIntoConstraints {
    _NSViewAutoLayoutState *st = al_state(self, NO);
    return st ? st->translatesAutoresizingMaskIntoConstraints : YES;
}

- (void)setTranslatesAutoresizingMaskIntoConstraints:(BOOL)flag {
    _NSViewAutoLayoutState *st = al_state(self, YES);
    st->translatesAutoresizingMaskIntoConstraints = flag ? YES : NO;
    [self setNeedsLayout:YES];
    [[self superview] setNeedsLayout:YES];
}

- (NSArray *)constraints {
    _NSViewAutoLayoutState *st = al_state(self, NO);
    return st ? [NSArray arrayWithArray:st->constraints] : [NSArray array];
}

- (void)addConstraint:(NSLayoutConstraint *)constraint {
    if (!constraint) return;
    _NSViewAutoLayoutState *st = al_state(self, YES);
    if ([st->constraints indexOfObjectIdenticalTo:constraint] == NSNotFound) {
        [st->constraints addObject:constraint];
    }
    [self setNeedsLayout:YES];
}

- (void)addConstraints:(NSArray *)constraints {
    for (NSLayoutConstraint *c in constraints) {
        [self addConstraint:c];
    }
}

- (void)removeConstraint:(NSLayoutConstraint *)constraint {
    if (!constraint) return;
    _NSViewAutoLayoutState *st = al_state(self, NO);
    if (st) {
        [st->constraints removeObjectIdenticalTo:constraint];
        [self setNeedsLayout:YES];
    }
}

- (void)removeConstraints:(NSArray *)constraints {
    for (NSLayoutConstraint *c in constraints) {
        [self removeConstraint:c];
    }
}

/* ---- Common ancestor & NSLayoutConstraint.active hooks ---- */

- (NSView *)_edenCommonAncestorWithView:(NSView *)other {
    if (!other || other == self) return self;
    NSView *a = self;
    while (a) {
        NSView *b = other;
        while (b) {
            if (a == b) return a;
            b = [b superview];
        }
        a = [a superview];
    }
    return nil;
}

- (void)_edenInstallConstraint:(NSLayoutConstraint *)constraint {
    if (!constraint) return;
    id first = [constraint firstItem];
    id second = [constraint secondItem];
    NSView *host = nil;
    if ([first isKindOfClass:[NSView class]] && [second isKindOfClass:[NSView class]]) {
        host = [(NSView *)first _edenCommonAncestorWithView:(NSView *)second];
    } else if ([first isKindOfClass:[NSView class]]) {
        host = (NSView *)first;
        /* Single-item width/height constraint: also mark superview for layout */
        [[host superview] setNeedsLayout:YES];
    } else if ([second isKindOfClass:[NSView class]]) {
        host = (NSView *)second;
        [[host superview] setNeedsLayout:YES];
    }
    if (host) {
        [host addConstraint:constraint];
    }
}

- (void)_edenUninstallConstraint:(NSLayoutConstraint *)constraint {
    if (!constraint) return;
    id first = [constraint firstItem];
    id second = [constraint secondItem];
    NSView *host = nil;
    if ([first isKindOfClass:[NSView class]] && [second isKindOfClass:[NSView class]]) {
        host = [(NSView *)first _edenCommonAncestorWithView:(NSView *)second];
    } else if ([first isKindOfClass:[NSView class]]) {
        host = (NSView *)first;
    } else if ([second isKindOfClass:[NSView class]]) {
        host = (NSView *)second;
    }
    if (host) {
        [host removeConstraint:constraint];
    }
}

/* ---- NSLayoutAnchor properties ---- */

- (NSLayoutXAxisAnchor *)leadingAnchor {
    return [NSLayoutXAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeLeading name:@"leading"];
}
- (NSLayoutXAxisAnchor *)trailingAnchor {
    return [NSLayoutXAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeTrailing name:@"trailing"];
}
- (NSLayoutXAxisAnchor *)leftAnchor {
    return [NSLayoutXAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeLeft name:@"left"];
}
- (NSLayoutXAxisAnchor *)rightAnchor {
    return [NSLayoutXAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeRight name:@"right"];
}
- (NSLayoutYAxisAnchor *)topAnchor {
    return [NSLayoutYAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeTop name:@"top"];
}
- (NSLayoutYAxisAnchor *)bottomAnchor {
    return [NSLayoutYAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeBottom name:@"bottom"];
}
- (NSLayoutDimension *)widthAnchor {
    return [NSLayoutDimension anchorWithItem:self attribute:NSLayoutAttributeWidth name:@"width"];
}
- (NSLayoutDimension *)heightAnchor {
    return [NSLayoutDimension anchorWithItem:self attribute:NSLayoutAttributeHeight name:@"height"];
}
- (NSLayoutXAxisAnchor *)centerXAnchor {
    return [NSLayoutXAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeCenterX name:@"centerX"];
}
- (NSLayoutYAxisAnchor *)centerYAnchor {
    return [NSLayoutYAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeCenterY name:@"centerY"];
}
- (NSLayoutYAxisAnchor *)firstBaselineAnchor {
    return [NSLayoutYAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeFirstBaseline name:@"firstBaseline"];
}
- (NSLayoutYAxisAnchor *)lastBaselineAnchor {
    return [NSLayoutYAxisAnchor anchorWithItem:self attribute:NSLayoutAttributeLastBaseline name:@"lastBaseline"];
}

/* ---- Intrinsic content size & priorities ---- */

- (NSSize)intrinsicContentSize {
    if ([self isKindOfClass:[NSControl class]]) {
        NSCell *cell = [(NSControl *)self cell];
        if (cell) {
            NSSize sz = [cell cellSize];
            if (sz.width > 0.0 && sz.height > 0.0 && sz.width < 10000.0 && sz.height < 10000.0) {
                return sz;
            }
        }
        if ([self isKindOfClass:[NSButton class]]) {
            return NSMakeSize(80.0, 28.0);
        }
        if ([self isKindOfClass:[NSTextField class]]) {
            return NSMakeSize(120.0, 22.0);
        }
    }
    return NSMakeSize(NSViewNoIntrinsicMetric, NSViewNoIntrinsicMetric);
}

- (void)invalidateIntrinsicContentSize {
    [self setNeedsLayout:YES];
    [[self superview] setNeedsLayout:YES];
}

- (NSLayoutPriority)contentHuggingPriorityForOrientation:(NSLayoutConstraintOrientation)orientation {
    _NSViewAutoLayoutState *st = al_state(self, NO);
    if (!st) return NSLayoutPriorityDefaultLow;
    return (orientation == NSLayoutConstraintOrientationHorizontal) ? st->hHugging : st->vHugging;
}

- (void)setContentHuggingPriority:(NSLayoutPriority)priority forOrientation:(NSLayoutConstraintOrientation)orientation {
    _NSViewAutoLayoutState *st = al_state(self, YES);
    if (orientation == NSLayoutConstraintOrientationHorizontal) st->hHugging = priority;
    else st->vHugging = priority;
    [self setNeedsLayout:YES];
}

- (NSLayoutPriority)contentCompressionResistancePriorityForOrientation:(NSLayoutConstraintOrientation)orientation {
    _NSViewAutoLayoutState *st = al_state(self, NO);
    if (!st) return NSLayoutPriorityDefaultHigh;
    return (orientation == NSLayoutConstraintOrientationHorizontal) ? st->hCompression : st->vCompression;
}

- (void)setContentCompressionResistancePriority:(NSLayoutPriority)priority forOrientation:(NSLayoutConstraintOrientation)orientation {
    _NSViewAutoLayoutState *st = al_state(self, YES);
    if (orientation == NSLayoutConstraintOrientationHorizontal) st->hCompression = priority;
    else st->vCompression = priority;
    [self setNeedsLayout:YES];
}

/* ---- Layout invalidation & Cassowary solver pass ---- */

- (BOOL)needsLayout {
    _NSViewAutoLayoutState *st = al_state(self, NO);
    return st ? st->needsLayout : NO;
}

- (void)setNeedsLayout:(BOOL)flag {
    _NSViewAutoLayoutState *st = al_state(self, flag);
    if (st) st->needsLayout = flag ? YES : NO;
    if (flag) {
        [[self window] setViewsNeedDisplay:YES];
    }
}

- (BOOL)needsUpdateConstraints {
    _NSViewAutoLayoutState *st = al_state(self, NO);
    return st ? st->needsUpdateConstraints : NO;
}

- (void)setNeedsUpdateConstraints:(BOOL)flag {
    _NSViewAutoLayoutState *st = al_state(self, flag);
    if (st) st->needsUpdateConstraints = flag ? YES : NO;
    if (flag) [self setNeedsLayout:YES];
}

- (void)updateConstraints {
    _NSViewAutoLayoutState *st = al_state(self, NO);
    if (st) st->needsUpdateConstraints = NO;
}

- (void)updateConstraintsIfNeeded {
    static int s_updateConstraintsDepth = 0;
    if (s_updateConstraintsDepth > 128) return;
    _NSViewAutoLayoutState *st = al_state(self, NO);
    if (st && st->inUpdateConstraints) return;
    if (st) st->inUpdateConstraints = YES;
    s_updateConstraintsDepth++;

    NSArray *subs = [[self subviews] copy];
    for (NSView *sub in subs) {
        if (sub != self) [sub updateConstraintsIfNeeded];
    }
    [subs release];

    st = al_state(self, NO);
    if (st && st->needsUpdateConstraints) {
        st->needsUpdateConstraints = NO;
        [self updateConstraints];
    }
    s_updateConstraintsDepth--;
    st = al_state(self, NO);
    if (st) st->inUpdateConstraints = NO;
}

- (BOOL)_edenHasAutoLayoutWork {
    _NSViewAutoLayoutState *st = al_state(self, NO);
    if (st && [st->constraints count] > 0) return YES;
    for (NSView *sub in [self subviews]) {
        if (![sub translatesAutoresizingMaskIntoConstraints]) return YES;
        _NSViewAutoLayoutState *sst = al_state(sub, NO);
        if (sst && [sst->constraints count] > 0) return YES;
    }
    return NO;
}

static void pin_var(NSISEngine *engine, NSISVariable *var, double val, NSString *marker) {
    NSISLinearExpression *expr = [NSISLinearExpression expressionWithVariable:var
                                                                  coefficient:1.0
                                                                     constant:-val];
    [engine tryToAddConstraintWithMarker:marker
                              expression:expr
                                relation:NSLayoutRelationEqual
                                priority:NSLayoutPriorityRequired
            mutuallyExclusiveConstraints:NULL];
}

- (void)_edenSolveAutoLayout {
    if (![self _edenHasAutoLayoutWork]) return;

    NSRect bounds = [self bounds];
    CGFloat superW = bounds.size.width;
    CGFloat superH = bounds.size.height;
    if (superW <= 0.0 || superH <= 0.0) return;

    NSISEngine *engine = [[NSISEngine alloc] init];
    [engine setLogsInfeasibilityToStderr:NO];

    /* Pin container bounds in top-down coordinate space: (0, 0, superW, superH) */
    pin_var(engine, [engine minXVariableForItem:self],   0.0,    @"self.minX");
    pin_var(engine, [engine minYVariableForItem:self],   0.0,    @"self.minY");
    pin_var(engine, [engine widthVariableForItem:self],  superW, @"self.width");
    pin_var(engine, [engine heightVariableForItem:self], superH, @"self.height");

    BOOL flipped = [self isFlipped];
    NSArray *subviews = [self subviews];

    /* Add intrinsic content size or pinned frame for each direct subview */
    for (NSView *sub in subviews) {
        if ([sub translatesAutoresizingMaskIntoConstraints]) {
            NSRect sf = [sub frame];
            double topY = flipped ? sf.origin.y : (superH - (sf.origin.y + sf.size.height));
            NSString *tag = [NSString stringWithFormat:@"pin-%p", sub];
            pin_var(engine, [engine minXVariableForItem:sub],   sf.origin.x,  [tag stringByAppendingString:@".x"]);
            pin_var(engine, [engine minYVariableForItem:sub],   topY,         [tag stringByAppendingString:@".y"]);
            pin_var(engine, [engine widthVariableForItem:sub],  sf.size.width, [tag stringByAppendingString:@".w"]);
            pin_var(engine, [engine heightVariableForItem:sub], sf.size.height,[tag stringByAppendingString:@".h"]);
        } else {
            NSSize intr = [sub intrinsicContentSize];
            if (intr.width != NSViewNoIntrinsicMetric || intr.height != NSViewNoIntrinsicMetric) {
                [engine addIntrinsicContentSize:intr
                                        forItem:sub
                      horizontalHuggingPriority:[sub contentHuggingPriorityForOrientation:NSLayoutConstraintOrientationHorizontal]
                        verticalHuggingPriority:[sub contentHuggingPriorityForOrientation:NSLayoutConstraintOrientationVertical]
                horizontalCompressionResistancePriority:[sub contentCompressionResistancePriorityForOrientation:NSLayoutConstraintOrientationHorizontal]
                  verticalCompressionResistancePriority:[sub contentCompressionResistancePriorityForOrientation:NSLayoutConstraintOrientationVertical]];
            }
        }
    }

    /* Install container's constraints */
    _NSViewAutoLayoutState *selfState = al_state(self, NO);
    if (selfState) {
        for (NSLayoutConstraint *c in selfState->constraints) {
            [engine addLayoutConstraint:c];
        }
    }

    /* Also install single-view (self-sizing) constraints stored directly on each subview */
    for (NSView *sub in subviews) {
        _NSViewAutoLayoutState *sst = al_state(sub, NO);
        if (!sst) continue;
        for (NSLayoutConstraint *c in sst->constraints) {
            id item1 = [c firstItem];
            id item2 = [c secondItem];
            if (item1 == sub && (item2 == nil || item2 == sub)) {
                [engine addLayoutConstraint:c];
            }
        }
    }

    [engine optimize];

    /* Apply solved frames to Auto Layout subviews (converting top-down -> AppKit coords) */
    for (NSView *sub in subviews) {
        if ([sub translatesAutoresizingMaskIntoConstraints]) continue;
        NSRect solved = [engine solvedFrameForItem:sub];
        CGFloat x = solved.origin.x;
        CGFloat w = solved.size.width;
        CGFloat h = solved.size.height;
        if (w < 0.0) w = 0.0;
        if (h < 0.0) h = 0.0;
        CGFloat y = flipped ? solved.origin.y : (superH - (solved.origin.y + h));
        /* Snap tiny floating-point noise */
        if (fabs(x - round(x)) < 1e-4) x = round(x);
        if (fabs(y - round(y)) < 1e-4) y = round(y);
        if (fabs(w - round(w)) < 1e-4) w = round(w);
        if (fabs(h - round(h)) < 1e-4) h = round(h);
        NSRect newFrame = NSMakeRect(x, y, w, h);
        if (!NSEqualRects([sub frame], newFrame)) {
            [sub setFrame:newFrame];
            [sub setNeedsDisplay:YES];
        }
    }

    [engine release];
}

- (BOOL)_edenNeedsLayoutCheck {
    return [self _edenHasAutoLayoutWork];
}

- (void)layout {
    _NSViewAutoLayoutState *st = al_state(self, YES);
    if (st) {
        st->needsLayout = NO;
        st->hasSolvedOnce = YES;
        st->lastSolvedBounds = [self bounds];
    }
    [self _edenSolveAutoLayout];
    st = al_state(self, NO);
    if (st) {
        st->lastSolvedBounds = [self bounds];
    }
}

- (void)layoutSubtreeIfNeeded {
    static int s_layoutDepth = 0;
    if (s_layoutDepth > 128) return;
    _NSViewAutoLayoutState *st = al_state(self, NO);
    if (st && st->inLayout) return;
    if (st) st->inLayout = YES;
    s_layoutDepth++;

    [self updateConstraintsIfNeeded];
    st = al_state(self, NO);
    NSRect curBounds = [self bounds];
    BOOL needSolve = (st && st->needsLayout);
    if (!needSolve && [self _edenNeedsLayoutCheck]) {
        if (!st || !st->hasSolvedOnce || !NSEqualRects(st->lastSolvedBounds, curBounds)) {
            needSolve = YES;
        }
    }
    if (needSolve) {
        st = al_state(self, YES);
        st->inLayout = YES;
        st->needsLayout = NO;
        st->hasSolvedOnce = YES;
        st->lastSolvedBounds = curBounds;
        [self layout];
    }

    NSArray *subs = [[self subviews] copy];
    for (NSView *sub in subs) {
        if (sub != self) [sub layoutSubtreeIfNeeded];
    }
    [subs release];

    s_layoutDepth--;
    st = al_state(self, NO);
    if (st) st->inLayout = NO;
}

- (NSSize)fittingSize {
    [self layoutSubtreeIfNeeded];
    NSSize intr = [self intrinsicContentSize];
    if (intr.width != NSViewNoIntrinsicMetric && intr.height != NSViewNoIntrinsicMetric) {
        return intr;
    }
    return [self frame].size;
}

@end
