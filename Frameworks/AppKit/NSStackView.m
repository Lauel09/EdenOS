/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSStackView.m -- Clean-room AppKit NSStackView layout implementation.
 */

#import <AppKit/NSStackView.h>
#include <math.h>

@implementation NSStackView

+ (instancetype)stackViewWithViews:(NSArray *)views {
    NSStackView *sv = [[[self alloc] initWithFrame:NSZeroRect] autorelease];
    for (NSView *v in views) {
        [sv addArrangedSubview:v];
    }
    return sv;
}

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (!self) return nil;
    _arrangedSubviews = [[NSMutableArray alloc] init];
    _orientation = NSUserInterfaceLayoutOrientationHorizontal;
    _alignment = NSLayoutAttributeCenterY;
    _distribution = NSStackViewDistributionFill;
    _spacing = 8.0;
    _edgeInsets = (NSEdgeInsets){0.0, 0.0, 0.0, 0.0};
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (!self) return nil;
    _arrangedSubviews = [[NSMutableArray alloc] init];
    _orientation = [coder containsValueForKey:@"NSStackViewOrientation"]
        ? (NSUserInterfaceLayoutOrientation)[coder decodeIntegerForKey:@"NSStackViewOrientation"]
        : NSUserInterfaceLayoutOrientationHorizontal;
    _spacing = [coder containsValueForKey:@"NSStackViewSpacing"]
        ? (CGFloat)[coder decodeDoubleForKey:@"NSStackViewSpacing"] : 8.0;
    _alignment = [coder containsValueForKey:@"NSStackViewAlignment"]
        ? (NSLayoutAttribute)[coder decodeIntegerForKey:@"NSStackViewAlignment"] : NSLayoutAttributeCenterY;
    _distribution = [coder containsValueForKey:@"NSStackViewDistribution"]
        ? (NSStackViewDistribution)[coder decodeIntegerForKey:@"NSStackViewDistribution"] : NSStackViewDistributionFill;
    _edgeInsets = (NSEdgeInsets){0.0, 0.0, 0.0, 0.0};
    for (NSView *sub in [self subviews]) {
        [_arrangedSubviews addObject:sub];
    }
    return self;
}

- (void)dealloc {
    [_arrangedSubviews release];
    [super dealloc];
}

- (NSArray *)arrangedSubviews {
    return [NSArray arrayWithArray:_arrangedSubviews];
}

- (void)addArrangedSubview:(NSView *)view {
    if (!view) return;
    if ([_arrangedSubviews indexOfObjectIdenticalTo:view] == NSNotFound) {
        [_arrangedSubviews addObject:view];
    }
    if ([view superview] != self) {
        [self addSubview:view];
    }
    [self setNeedsLayout:YES];
}

- (void)insertArrangedSubview:(NSView *)view atIndex:(NSInteger)index {
    if (!view) return;
    if (index < 0) index = 0;
    if ((NSUInteger)index > [_arrangedSubviews count]) index = (NSInteger)[_arrangedSubviews count];
    [_arrangedSubviews removeObjectIdenticalTo:view];
    [_arrangedSubviews insertObject:view atIndex:(NSUInteger)index];
    if ([view superview] != self) {
        [self addSubview:view];
    }
    [self setNeedsLayout:YES];
}

- (void)removeArrangedSubview:(NSView *)view {
    if (!view) return;
    [_arrangedSubviews removeObjectIdenticalTo:view];
    [self setNeedsLayout:YES];
}

- (void)addView:(NSView *)aView inGravity:(NSStackViewGravity)gravity {
    (void)gravity;
    [self addArrangedSubview:aView];
}

- (NSArray *)viewsInGravity:(NSStackViewGravity)gravity {
    (void)gravity;
    return [self arrangedSubviews];
}

- (NSUserInterfaceLayoutOrientation)orientation { return _orientation; }
- (void)setOrientation:(NSUserInterfaceLayoutOrientation)orientation {
    _orientation = orientation;
    [self setNeedsLayout:YES];
}

- (NSLayoutAttribute)alignment { return _alignment; }
- (void)setAlignment:(NSLayoutAttribute)alignment {
    _alignment = alignment;
    [self setNeedsLayout:YES];
}

- (NSStackViewDistribution)distribution { return _distribution; }
- (void)setDistribution:(NSStackViewDistribution)distribution {
    _distribution = distribution;
    [self setNeedsLayout:YES];
}

- (CGFloat)spacing { return _spacing; }
- (void)setSpacing:(CGFloat)spacing {
    _spacing = spacing;
    [self setNeedsLayout:YES];
}

- (NSEdgeInsets)edgeInsets { return _edgeInsets; }
- (void)setEdgeInsets:(NSEdgeInsets)insets {
    _edgeInsets = insets;
    [self setNeedsLayout:YES];
}

- (BOOL)_edenHasAutoLayoutWork {
    return NO;
}

- (BOOL)_edenNeedsLayoutCheck {
    return [_arrangedSubviews count] > 0;
}

- (void)layout {
    [super layout];

    NSMutableArray *visible = [NSMutableArray array];
    for (NSView *v in _arrangedSubviews) {
        if (![v isHidden]) [visible addObject:v];
    }
    NSUInteger n = [visible count];
    if (n == 0) return;

    NSRect b = [self bounds];
    CGFloat innerW = fmax(0.0, b.size.width - _edgeInsets.left - _edgeInsets.right);
    CGFloat innerH = fmax(0.0, b.size.height - _edgeInsets.top - _edgeInsets.bottom);
    CGFloat totalSpacing = (n > 1) ? _spacing * (CGFloat)(n - 1) : 0.0;

    CGFloat x = _edgeInsets.left;
    CGFloat yTop = b.size.height - _edgeInsets.top;
    CGFloat equalW = (innerW > totalSpacing) ? ((innerW - totalSpacing) / (CGFloat)n) : 0.0;
    CGFloat equalH = (innerH > totalSpacing) ? ((innerH - totalSpacing) / (CGFloat)n) : 0.0;

    for (NSUInteger i = 0; i < n; i++) {
        NSView *v = [visible objectAtIndex:i];
        CGFloat cW = -1.0, cH = -1.0;
        for (NSLayoutConstraint *c in [v constraints]) {
            if (![c isActive]) continue;
            if ([c firstItem] == v && [c secondItem] == nil && [c relation] == NSLayoutRelationEqual) {
                if ([c firstAttribute] == NSLayoutAttributeWidth && [c constant] > 0.0) cW = [c constant];
                else if ([c firstAttribute] == NSLayoutAttributeHeight && [c constant] > 0.0) cH = [c constant];
            }
        }
        NSSize intr = [v intrinsicContentSize];
        if (_orientation == NSUserInterfaceLayoutOrientationHorizontal) {
            CGFloat vw = (cW > 0.0) ? cW
                       : ((_distribution == NSStackViewDistributionFillEqually) ? equalW
                       : ((intr.width != NSViewNoIntrinsicMetric && intr.width > 0.0) ? intr.width
                       : (([v frame].size.width > 0.0) ? [v frame].size.width : equalW)));
            CGFloat vh = (cH > 0.0) ? cH
                       : ((intr.height != NSViewNoIntrinsicMetric && intr.height > 0.0) ? intr.height
                       : (([v frame].size.height > 0.0) ? [v frame].size.height : innerH));
            if (vh > innerH && innerH > 0.0) vh = innerH;
            CGFloat vy = _edgeInsets.bottom + (innerH - vh) * 0.5;
            if (_alignment == NSLayoutAttributeTop) vy = b.size.height - _edgeInsets.top - vh;
            else if (_alignment == NSLayoutAttributeBottom) vy = _edgeInsets.bottom;
            NSRect nf = NSMakeRect(floor(x), floor(vy), floor(vw), floor(vh));
            if (!NSEqualRects([v frame], nf)) {
                [v setFrame:nf];
                [v setNeedsDisplay:YES];
            }
            x += vw + _spacing;
        } else {
            CGFloat vh = (cH > 0.0) ? cH
                       : ((_distribution == NSStackViewDistributionFillEqually) ? equalH
                       : ((intr.height != NSViewNoIntrinsicMetric && intr.height > 0.0) ? intr.height
                       : (([v frame].size.height > 0.0) ? [v frame].size.height : equalH)));
            CGFloat vw = (cW > 0.0) ? cW
                       : ((intr.width != NSViewNoIntrinsicMetric && intr.width > 0.0) ? intr.width
                       : (([v frame].size.width > 0.0) ? [v frame].size.width : innerW));
            if (vw > innerW && innerW > 0.0) vw = innerW;
            CGFloat vx = _edgeInsets.left + (innerW - vw) * 0.5;
            if (_alignment == NSLayoutAttributeLeading || _alignment == NSLayoutAttributeLeft) vx = _edgeInsets.left;
            else if (_alignment == NSLayoutAttributeTrailing || _alignment == NSLayoutAttributeRight) vx = b.size.width - _edgeInsets.right - vw;
            yTop -= vh;
            NSRect nf = NSMakeRect(floor(vx), floor(yTop), floor(vw), floor(vh));
            if (!NSEqualRects([v frame], nf)) {
                [v setFrame:nf];
                [v setNeedsDisplay:YES];
            }
            yTop -= _spacing;
        }
    }
}

@end
