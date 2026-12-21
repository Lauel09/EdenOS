/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSTableRowView.m — Modern macOS view-based NSTableView row container
 *                    styled with EdenOS Harmony semantic tokens (Light + Dark,
 *                    Modern + Classic, heavy blur OFF by default).
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <AppKit/NSTableRowView.h>
#import <AppKit/NSTableCellView.h>
#import <AppKit/NSTableView.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSGraphics.h>
#import <CoreUI/HarmonyTheme.h>

@implementation NSTableRowView

- (id)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self != nil) {
        _selectionHighlightStyle = NSTableViewSelectionHighlightStyleRegular;
        _emphasized = YES;
        _groupRowStyle = NO;
        _selected = NO;
        _previousRowSelected = NO;
        _nextRowSelected = NO;
        _floating = NO;
        _targetForDropOperation = NO;
        _draggingDestinationFeedbackStyle = NSTableViewDraggingDestinationFeedbackStyleRegular;
        _indentationForDropOperation = 0.0;
        _backgroundColor = nil;
        _columnViews = [[NSMutableArray alloc] init];
        _rowIndex = -1;
        _drawsHorizontalSeparator = NO;
    }
    return self;
}

- (void)dealloc {
    [_backgroundColor release];
    [_columnViews release];
    [super dealloc];
}

- (BOOL)isFlipped {
    return YES;
}

- (NSTableViewSelectionHighlightStyle)selectionHighlightStyle {
    return _selectionHighlightStyle;
}

- (void)setSelectionHighlightStyle:(NSTableViewSelectionHighlightStyle)style {
    if (_selectionHighlightStyle != style) {
        _selectionHighlightStyle = style;
        [self _propagateBackgroundStyle];
        [self setNeedsDisplay:YES];
    }
}

- (BOOL)isEmphasized {
    return _emphasized;
}

- (void)setEmphasized:(BOOL)emphasized {
    if (_emphasized != emphasized) {
        _emphasized = emphasized;
        [self _propagateBackgroundStyle];
        [self setNeedsDisplay:YES];
    }
}

- (BOOL)isGroupRowStyle {
    return _groupRowStyle;
}

- (void)setGroupRowStyle:(BOOL)groupRowStyle {
    if (_groupRowStyle != groupRowStyle) {
        _groupRowStyle = groupRowStyle;
        [self _propagateBackgroundStyle];
        [self setNeedsDisplay:YES];
    }
}

- (BOOL)isSelected {
    return _selected;
}

- (void)setSelected:(BOOL)selected {
    if (_selected != selected) {
        _selected = selected;
        [self _propagateBackgroundStyle];
        [self setNeedsDisplay:YES];
    }
}

- (BOOL)isPreviousRowSelected {
    return _previousRowSelected;
}

- (void)setPreviousRowSelected:(BOOL)previousRowSelected {
    if (_previousRowSelected != previousRowSelected) {
        _previousRowSelected = previousRowSelected;
        [self setNeedsDisplay:YES];
    }
}

- (BOOL)isNextRowSelected {
    return _nextRowSelected;
}

- (void)setNextRowSelected:(BOOL)nextRowSelected {
    if (_nextRowSelected != nextRowSelected) {
        _nextRowSelected = nextRowSelected;
        [self setNeedsDisplay:YES];
    }
}

- (BOOL)isFloating {
    return _floating;
}

- (void)setFloating:(BOOL)floating {
    if (_floating != floating) {
        _floating = floating;
        [self setNeedsDisplay:YES];
    }
}

- (BOOL)isTargetForDropOperation {
    return _targetForDropOperation;
}

- (void)setTargetForDropOperation:(BOOL)target {
    if (_targetForDropOperation != target) {
        _targetForDropOperation = target;
        [self setNeedsDisplay:YES];
    }
}

- (NSTableViewDraggingDestinationFeedbackStyle)draggingDestinationFeedbackStyle {
    return _draggingDestinationFeedbackStyle;
}

- (void)setDraggingDestinationFeedbackStyle:(NSTableViewDraggingDestinationFeedbackStyle)style {
    _draggingDestinationFeedbackStyle = style;
}

- (CGFloat)indentationForDropOperation {
    return _indentationForDropOperation;
}

- (void)setIndentationForDropOperation:(CGFloat)indentation {
    _indentationForDropOperation = indentation;
}

- (NSBackgroundStyle)interiorBackgroundStyle {
    if (_selected && _emphasized &&
        _selectionHighlightStyle != NSTableViewSelectionHighlightStyleNone) {
        return NSBackgroundStyleEmphasized;
    }
    return NSBackgroundStyleNormal;
}

- (void)_propagateBackgroundStyle {
    NSBackgroundStyle style = [self interiorBackgroundStyle];
    NSArray *subs = [self subviews];
    NSUInteger count = [subs count];
    for (NSUInteger i = 0; i < count; i++) {
        NSView *sub = [subs objectAtIndex:i];
        if ([sub respondsToSelector:@selector(setBackgroundStyle:)]) {
            [(NSTableCellView *)sub setBackgroundStyle:style];
        }
    }
}

- (NSColor *)backgroundColor {
    return _backgroundColor;
}

- (void)setBackgroundColor:(NSColor *)color {
    if (_backgroundColor != color) {
        NSColor *copied = [color copy];
        [_backgroundColor release];
        _backgroundColor = copied;
        [self setNeedsDisplay:YES];
    }
}

- (NSInteger)numberOfColumns {
    return (NSInteger)[_columnViews count];
}

- (id)viewAtColumn:(NSInteger)column {
    if (column < 0 || column >= (NSInteger)[_columnViews count])
        return nil;
    id v = [_columnViews objectAtIndex:(NSUInteger)column];
    return (v == [NSNull null]) ? nil : v;
}

- (void)_setColumnViews:(NSArray *)views {
    [_columnViews removeAllObjects];
    if (views != nil) {
        [_columnViews addObjectsFromArray:views];
    }
    [self _propagateBackgroundStyle];
}

- (NSArray *)_columnViews {
    return _columnViews;
}

- (NSInteger)_rowIndex {
    return _rowIndex;
}

- (void)_setRowIndex:(NSInteger)row {
    _rowIndex = row;
}

- (void)_setDrawsHorizontalSeparator:(BOOL)flag {
    if (_drawsHorizontalSeparator != flag) {
        _drawsHorizontalSeparator = flag;
        [self setNeedsDisplay:YES];
    }
}

- (void)prepareForReuse {
    [super prepareForReuse];
    _selected = NO;
    _emphasized = YES;
    _groupRowStyle = NO;
    _previousRowSelected = NO;
    _nextRowSelected = NO;
    _floating = NO;
    _targetForDropOperation = NO;
    _selectionHighlightStyle = NSTableViewSelectionHighlightStyleRegular;
    _rowIndex = -1;
    [_backgroundColor release];
    _backgroundColor = nil;
    [_columnViews removeAllObjects];
}

- (BOOL)_usesInsetPillStyle {
    if (_selectionHighlightStyle == NSTableViewSelectionHighlightStyleSourceList)
        return YES;
    NSView *sv = [self superview];
    if ([sv isKindOfClass:[NSTableView class]]) {
        NSTableViewStyle eff = [(NSTableView *)sv effectiveStyle];
        return (eff == NSTableViewStyleInset || eff == NSTableViewStyleSourceList);
    }
    return NO;
}

- (void)drawBackgroundInRect:(NSRect)dirtyRect {
    NSRect bounds = [self bounds];
    NSAppearance *app = [self effectiveAppearance];
    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    CUIHarmonyAppearance appCode = app ? (CUIHarmonyAppearance)[app _harmonyAppearanceCode]
                                       : CUIHarmonyAppearanceLight;
    CUIHarmonyAccent accent = (CUIHarmonyAccent)[NSAppearance _harmonyAccent];

    if (_groupRowStyle) {
        /* Crisp lightweight Harmony tinted section header — zero heavy Gaussian blur by default. */
        double r = 0.965, g = 0.961, b = 0.945, a = 1.0;
        BOOL isDark = (appCode == CUIHarmonyAppearanceDark);
        const char *tok = _floating ? "titlebarBackgroundColor" : "windowBackgroundColor";
        if (CUIHarmonyThemeCopyColor(family, appCode, accent, tok, &r, &g, &b, &a)) {
            [[NSColor colorWithSRGBRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b
                                 alpha:_floating ? 0.97 : (CGFloat)a] setFill];
        } else {
            [[NSColor windowBackgroundColor] setFill];
        }
        NSRectFillUsingOperation(bounds, NSCompositeSourceOver);

        /* Subtle botanical/surface elevation tint so group headers never blend into alternating rows. */
        [[NSColor colorWithSRGBRed:(isDark ? 0.20 : 0.12)
                             green:(isDark ? 0.70 : 0.48)
                              blue:(isDark ? 0.57 : 0.39)
                             alpha:(isDark ? 0.08 : 0.045)] setFill];
        NSRectFillUsingOperation(bounds, NSCompositeSourceOver);

        if (CUIHarmonyThemeSupportsClassicBevel(family)) {
            /* Harmony Classic subtle top satin highlight. */
            [[NSColor colorWithCalibratedWhite:1.0
                                         alpha:(isDark ? 0.06 : 0.45)] setFill];
            NSRectFillUsingOperation(NSMakeRect(bounds.origin.x, bounds.origin.y, bounds.size.width, 1.0),
                                     NSCompositeSourceOver);
        }

        /* Crisp top (for non-first group rows) & bottom hairline dividers. */
        double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.14;
        if (CUIHarmonyThemeCopyColor(family, appCode, accent, "separatorColor", &sr, &sg, &sb, &sa)) {
            [[NSColor colorWithSRGBRed:(CGFloat)sr green:(CGFloat)sg blue:(CGFloat)sb
                                 alpha:(CGFloat)MAX(sa, isDark ? 0.20 : 0.14)] setFill];
        } else {
            [[NSColor separatorColor] setFill];
        }
        if (_rowIndex > 0 && !_floating) {
            NSRectFillUsingOperation(NSMakeRect(bounds.origin.x, bounds.origin.y, bounds.size.width, 1.0),
                                     NSCompositeSourceOver);
        }
        NSRectFillUsingOperation(NSMakeRect(bounds.origin.x, bounds.origin.y + bounds.size.height - 1.0,
                                            bounds.size.width, 1.0),
                                 NSCompositeSourceOver);
        return;
    }

    if (_backgroundColor != nil && [_backgroundColor alphaComponent] > 0.001) {
        [_backgroundColor setFill];
        NSRectFillUsingOperation(dirtyRect, NSCompositeSourceOver);
    }
}

- (void)drawSelectionInRect:(NSRect)dirtyRect {
    if (!_selected || _selectionHighlightStyle == NSTableViewSelectionHighlightStyleNone)
        return;

    NSRect bounds = [self bounds];
    NSAppearance *app = [self effectiveAppearance];
    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    CUIHarmonyAppearance appCode = app ? (CUIHarmonyAppearance)[app _harmonyAppearanceCode]
                                       : CUIHarmonyAppearanceLight;
    CUIHarmonyAccent accent = (CUIHarmonyAccent)[NSAppearance _harmonyAccent];

    NSColor *selColor = nil;
    double r = 0.0, g = 0.0, b = 0.0, a = 1.0;
    const char *token = _emphasized ? "selectedContentBackgroundColor"
                                    : "unemphasizedSelectedContentBackgroundColor";
    if (CUIHarmonyThemeCopyColor(family, appCode, accent, token, &r, &g, &b, &a)) {
        selColor = [NSColor colorWithSRGBRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b alpha:(CGFloat)a];
    } else {
        selColor = _emphasized ? [NSColor selectedContentBackgroundColor]
                               : [NSColor unemphasizedSelectedContentBackgroundColor];
    }

    BOOL insetPill = [self _usesInsetPillStyle];
    if (insetPill) {
        NSRect pill = NSInsetRect(bounds, 6.0, 2.0);
        if (pill.size.width > 4.0 && pill.size.height > 4.0) {
            double cornerR = 6.0;
            if (!CUIHarmonyThemeGetMetric(family, "controlCornerRadius", &cornerR)) {
                cornerR = (family == CUIHarmonyThemeFamilyClassic) ? 4.0 : 6.0;
            }
            NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:pill
                                                                 xRadius:(CGFloat)cornerR
                                                                 yRadius:(CGFloat)cornerR];
            [selColor setFill];
            [path fill];

            if (CUIHarmonyThemeSupportsClassicBevel(family) && _emphasized) {
                /* Harmony Classic tactile top satin rim inside pill. */
                NSRect highlight = NSMakeRect(pill.origin.x + 2.0, pill.origin.y + 0.5,
                                              pill.size.width - 4.0, 1.0);
                [[NSColor colorWithCalibratedWhite:1.0 alpha:0.22] setFill];
                NSRectFillUsingOperation(highlight, NSCompositeSourceOver);
            }
        }
    } else {
        [selColor setFill];
        NSRectFill(bounds);
        if (CUIHarmonyThemeSupportsClassicBevel(family) && _emphasized) {
            [[NSColor colorWithCalibratedWhite:1.0 alpha:0.18] setFill];
            NSRectFillUsingOperation(NSMakeRect(bounds.origin.x, bounds.origin.y, bounds.size.width, 1.0),
                                     NSCompositeSourceOver);
        }
    }
}

- (void)drawSeparatorInRect:(NSRect)dirtyRect {
    if (!_drawsHorizontalSeparator || _groupRowStyle || _selected)
        return;

    NSRect bounds = [self bounds];
    CGFloat horizInset = [self _usesInsetPillStyle] ? 10.0 : 0.0;
    NSAppearance *app = [self effectiveAppearance];
    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    CUIHarmonyAppearance appCode = app ? (CUIHarmonyAppearance)[app _harmonyAppearanceCode]
                                       : CUIHarmonyAppearanceLight;
    CUIHarmonyAccent accent = (CUIHarmonyAccent)[NSAppearance _harmonyAccent];
    BOOL isDark = (appCode == CUIHarmonyAppearanceDark);

    double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.08;
    if (CUIHarmonyThemeCopyColor(family, appCode, accent, "separatorColor", &sr, &sg, &sb, &sa)) {
        [[NSColor colorWithSRGBRed:(CGFloat)sr green:(CGFloat)sg blue:(CGFloat)sb
                             alpha:(CGFloat)MIN(sa, isDark ? 0.16 : 0.10)] setFill];
    } else {
        [[NSColor separatorColor] setFill];
    }
    NSRect sep = NSMakeRect(bounds.origin.x + horizInset,
                            bounds.origin.y + bounds.size.height - 1.0,
                            MAX(0.0, bounds.size.width - 2.0 * horizInset),
                            1.0);
    NSRectFillUsingOperation(sep, NSCompositeSourceOver);
}

- (void)drawDraggingDestinationFeedbackInRect:(NSRect)dirtyRect {
    if (!_targetForDropOperation ||
        _draggingDestinationFeedbackStyle == NSTableViewDraggingDestinationFeedbackStyleNone)
        return;

    NSRect bounds = [self bounds];
    NSRect ring = NSInsetRect(bounds, 2.0 + _indentationForDropOperation, 1.0);
    [[NSColor controlAccentColor] setStroke];
    NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:ring xRadius:4.0 yRadius:4.0];
    [path setLineWidth:1.5];
    [path stroke];
}

- (void)drawRect:(NSRect)dirtyRect {
    [self drawBackgroundInRect:dirtyRect];
    if (_selected) {
        [self drawSelectionInRect:dirtyRect];
    }
    [self drawSeparatorInRect:dirtyRect];
    if (_targetForDropOperation) {
        [self drawDraggingDestinationFeedbackInRect:dirtyRect];
    }
}

@end
