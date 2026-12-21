/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSGridView.m -- CoreAutoLayout-backed NSGridView, NSGridRow, NSGridColumn,
 * and NSGridCell implementation (MRC).
 */

#import <AppKit/NSGridView.h>
#import <AppKit/NSLayoutGuide.h>
#include <float.h>
#include <math.h>

const CGFloat NSGridViewSizeForContent = (CGFloat)FLT_MIN;

@interface NSGridView (EdenGridInternal)
- (void)_edenInvalidateGridConstraints;
@end

@interface NSGridCell (EdenGridCellInternal)
- (void)_setRow:(NSGridRow *)row column:(NSGridColumn *)col;
- (NSGridCell *)_mergeHead;
- (void)_setMergeHead:(NSGridCell *)head;
- (NSUInteger)_colSpan;
- (void)_setColSpan:(NSUInteger)span;
- (NSUInteger)_rowSpan;
- (void)_setRowSpan:(NSUInteger)span;
@end

@interface NSGridRow (EdenGridRowInternal)
- (instancetype)_initWithGridView:(NSGridView *)grid;
- (NSMutableArray *)_mutableCells;
- (void)_setGridView:(NSGridView *)grid;
@end

@interface NSGridColumn (EdenGridColInternal)
- (instancetype)_initWithGridView:(NSGridView *)grid;
- (void)_setGridView:(NSGridView *)grid;
@end

/* ========================================================================= */
/* NSGridCell                                                                */
/* ========================================================================= */

@implementation NSGridCell

+ (NSView *)emptyContentView {
    static NSView *sEmpty = nil;
    if (sEmpty == nil) {
        sEmpty = [[NSView alloc] initWithFrame:NSZeroRect];
    }
    return sEmpty;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _xPlacement = NSGridCellPlacementInherited;
        _yPlacement = NSGridCellPlacementInherited;
        _rowAlignment = NSGridRowAlignmentInherited;
        _customPlacementConstraints = [[NSArray alloc] init];
        _mergeHead = self;
        _colSpan = 1;
        _rowSpan = 1;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (self != nil) {
        _xPlacement = (NSGridCellPlacement)[coder decodeIntegerForKey:@"NSGridCellXPlacement"];
        _yPlacement = (NSGridCellPlacement)[coder decodeIntegerForKey:@"NSGridCellYPlacement"];
        _rowAlignment = (NSGridRowAlignment)[coder decodeIntegerForKey:@"NSGridCellRowAlignment"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInteger:_xPlacement forKey:@"NSGridCellXPlacement"];
    [coder encodeInteger:_yPlacement forKey:@"NSGridCellYPlacement"];
    [coder encodeInteger:_rowAlignment forKey:@"NSGridCellRowAlignment"];
}

- (void)dealloc {
    [_contentView release];
    [_customPlacementConstraints release];
    [super dealloc];
}

- (void)_setRow:(NSGridRow *)row column:(NSGridColumn *)col {
    _row = row;
    _column = col;
}

- (NSGridCell *)_mergeHead { return _mergeHead ?: self; }
- (void)_setMergeHead:(NSGridCell *)head { _mergeHead = head; }
- (NSUInteger)_colSpan { return _colSpan; }
- (void)_setColSpan:(NSUInteger)span { _colSpan = span; }
- (NSUInteger)_rowSpan { return _rowSpan; }
- (void)_setRowSpan:(NSUInteger)span { _rowSpan = span; }

- (NSView *)contentView { return _contentView; }

- (void)setContentView:(NSView *)contentView {
    if (contentView == [NSGridCell emptyContentView]) {
        contentView = nil;
    }
    if (_contentView == contentView) return;
    NSGridView *grid = [_row gridView];
    if (_contentView != nil && [_contentView superview] == grid) {
        [_contentView removeFromSuperview];
    }
    [_contentView release];
    _contentView = [contentView retain];
    if (_contentView != nil && grid != nil) {
        [_contentView setTranslatesAutoresizingMaskIntoConstraints:NO];
        if ([_contentView superview] != grid) {
            [grid addSubview:_contentView];
        }
    }
    [grid _edenInvalidateGridConstraints];
}

- (NSGridRow *)row { return _row; }
- (NSGridColumn *)column { return _column; }

- (NSGridCellPlacement)xPlacement { return _xPlacement; }
- (void)setXPlacement:(NSGridCellPlacement)p {
    if (_xPlacement == p) return;
    _xPlacement = p;
    [[_row gridView] _edenInvalidateGridConstraints];
}

- (NSGridCellPlacement)yPlacement { return _yPlacement; }
- (void)setYPlacement:(NSGridCellPlacement)p {
    if (_yPlacement == p) return;
    _yPlacement = p;
    [[_row gridView] _edenInvalidateGridConstraints];
}

- (NSGridRowAlignment)rowAlignment { return _rowAlignment; }
- (void)setRowAlignment:(NSGridRowAlignment)a {
    if (_rowAlignment == a) return;
    _rowAlignment = a;
    [[_row gridView] _edenInvalidateGridConstraints];
}

- (NSArray *)customPlacementConstraints { return _customPlacementConstraints; }
- (void)setCustomPlacementConstraints:(NSArray *)cs {
    if (_customPlacementConstraints != cs) {
        [_customPlacementConstraints release];
        _customPlacementConstraints = cs ? [cs copy] : [[NSArray alloc] init];
        [[_row gridView] _edenInvalidateGridConstraints];
    }
}

@end

/* ========================================================================= */
/* NSGridRow                                                                 */
/* ========================================================================= */

@implementation NSGridRow

- (instancetype)_initWithGridView:(NSGridView *)grid {
    self = [super init];
    if (self != nil) {
        _gridView = grid;
        _cells = [[NSMutableArray alloc] init];
        _yPlacement = NSGridCellPlacementInherited;
        _rowAlignment = NSGridRowAlignmentInherited;
        _height = NSGridViewSizeForContent;
        _topPadding = 0.0;
        _bottomPadding = 0.0;
        _hidden = NO;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [self _initWithGridView:nil];
    if (self != nil) {
        _yPlacement = (NSGridCellPlacement)[coder decodeIntegerForKey:@"NSGridRowYPlacement"];
        _rowAlignment = (NSGridRowAlignment)[coder decodeIntegerForKey:@"NSGridRowAlignment"];
        _hidden = [coder decodeBoolForKey:@"NSGridRowHidden"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInteger:_yPlacement forKey:@"NSGridRowYPlacement"];
    [coder encodeInteger:_rowAlignment forKey:@"NSGridRowAlignment"];
    [coder encodeBool:_hidden forKey:@"NSGridRowHidden"];
}

- (void)dealloc {
    [_cells release];
    [super dealloc];
}

- (NSMutableArray *)_mutableCells { return _cells; }
- (void)_setGridView:(NSGridView *)grid { _gridView = grid; }
- (NSGridView *)gridView { return _gridView; }
- (NSInteger)numberOfCells { return (NSInteger)[_cells count]; }

- (NSGridCell *)cellAtIndex:(NSInteger)index {
    if (index < 0 || (NSUInteger)index >= [_cells count]) return nil;
    return [_cells objectAtIndex:(NSUInteger)index];
}

- (NSGridCellPlacement)yPlacement { return _yPlacement; }
- (void)setYPlacement:(NSGridCellPlacement)p {
    if (_yPlacement == p) return;
    _yPlacement = p;
    [_gridView _edenInvalidateGridConstraints];
}

- (NSGridRowAlignment)rowAlignment { return _rowAlignment; }
- (void)setRowAlignment:(NSGridRowAlignment)a {
    if (_rowAlignment == a) return;
    _rowAlignment = a;
    [_gridView _edenInvalidateGridConstraints];
}

- (CGFloat)height { return _height; }
- (void)setHeight:(CGFloat)h {
    _height = h;
    [_gridView _edenInvalidateGridConstraints];
}

- (CGFloat)topPadding { return _topPadding; }
- (void)setTopPadding:(CGFloat)p {
    _topPadding = p;
    [_gridView _edenInvalidateGridConstraints];
}

- (CGFloat)bottomPadding { return _bottomPadding; }
- (void)setBottomPadding:(CGFloat)p {
    _bottomPadding = p;
    [_gridView _edenInvalidateGridConstraints];
}

- (BOOL)isHidden { return _hidden; }
- (void)setHidden:(BOOL)hidden {
    if (_hidden == hidden) return;
    _hidden = hidden;
    [_gridView _edenInvalidateGridConstraints];
}

- (void)mergeCellsInRange:(NSRange)range {
    if (_gridView == nil) return;
    NSInteger rowIdx = [_gridView indexOfRow:self];
    if (rowIdx == NSNotFound) return;
    [_gridView mergeCellsInHorizontalRange:range verticalRange:NSMakeRange((NSUInteger)rowIdx, 1)];
}

@end

/* ========================================================================= */
/* NSGridColumn                                                              */
/* ========================================================================= */

@implementation NSGridColumn

- (instancetype)_initWithGridView:(NSGridView *)grid {
    self = [super init];
    if (self != nil) {
        _gridView = grid;
        _xPlacement = NSGridCellPlacementInherited;
        _width = NSGridViewSizeForContent;
        _leadingPadding = 0.0;
        _trailingPadding = 0.0;
        _hidden = NO;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [self _initWithGridView:nil];
    if (self != nil) {
        _xPlacement = (NSGridCellPlacement)[coder decodeIntegerForKey:@"NSGridColXPlacement"];
        _hidden = [coder decodeBoolForKey:@"NSGridColHidden"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInteger:_xPlacement forKey:@"NSGridColXPlacement"];
    [coder encodeBool:_hidden forKey:@"NSGridColHidden"];
}

- (void)_setGridView:(NSGridView *)grid { _gridView = grid; }
- (NSGridView *)gridView { return _gridView; }
- (NSInteger)numberOfCells { return _gridView ? [_gridView numberOfRows] : 0; }

- (NSGridCell *)cellAtIndex:(NSInteger)index {
    if (_gridView == nil) return nil;
    NSInteger colIdx = [_gridView indexOfColumn:self];
    if (colIdx == NSNotFound) return nil;
    return [_gridView cellAtColumnIndex:colIdx rowIndex:index];
}

- (NSGridCellPlacement)xPlacement { return _xPlacement; }
- (void)setXPlacement:(NSGridCellPlacement)p {
    if (_xPlacement == p) return;
    _xPlacement = p;
    [_gridView _edenInvalidateGridConstraints];
}

- (CGFloat)width { return _width; }
- (void)setWidth:(CGFloat)w {
    _width = w;
    [_gridView _edenInvalidateGridConstraints];
}

- (CGFloat)leadingPadding { return _leadingPadding; }
- (void)setLeadingPadding:(CGFloat)p {
    _leadingPadding = p;
    [_gridView _edenInvalidateGridConstraints];
}

- (CGFloat)trailingPadding { return _trailingPadding; }
- (void)setTrailingPadding:(CGFloat)p {
    _trailingPadding = p;
    [_gridView _edenInvalidateGridConstraints];
}

- (BOOL)isHidden { return _hidden; }
- (void)setHidden:(BOOL)hidden {
    if (_hidden == hidden) return;
    _hidden = hidden;
    [_gridView _edenInvalidateGridConstraints];
}

- (void)mergeCellsInRange:(NSRange)range {
    if (_gridView == nil) return;
    NSInteger colIdx = [_gridView indexOfColumn:self];
    if (colIdx == NSNotFound) return;
    [_gridView mergeCellsInHorizontalRange:NSMakeRange((NSUInteger)colIdx, 1) verticalRange:range];
}

@end

/* ========================================================================= */
/* NSGridView                                                                */
/* ========================================================================= */

@implementation NSGridView

- (void)_edenInitGridDefaults {
    _rows = [[NSMutableArray alloc] init];
    _columns = [[NSMutableArray alloc] init];
    _xPlacement = NSGridCellPlacementLeading;
    _yPlacement = NSGridCellPlacementTop;
    _rowAlignment = NSGridRowAlignmentNone;
    _rowSpacing = 6.0;
    _columnSpacing = 6.0;
    _managedConstraints = [[NSMutableArray alloc] init];
    _managedGuides = [[NSMutableArray alloc] init];
}

- (id)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self != nil) {
        [self _edenInitGridDefaults];
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil) {
        [self _edenInitGridDefaults];
    }
    return self;
}

- (void)dealloc {
    [_rows release];
    [_columns release];
    [_managedConstraints release];
    [_managedGuides release];
    [super dealloc];
}

+ (instancetype)gridViewWithNumberOfColumns:(NSInteger)columnCount rows:(NSInteger)rowCount {
    NSGridView *gv = [[[self alloc] initWithFrame:NSZeroRect] autorelease];
    for (NSInteger c = 0; c < columnCount; c++) {
        [gv addColumnWithViews:[NSArray array]];
    }
    for (NSInteger r = 0; r < rowCount; r++) {
        [gv addRowWithViews:[NSArray array]];
    }
    return gv;
}

+ (instancetype)gridViewWithViews:(NSArray *)rows {
    NSGridView *gv = [[[self alloc] initWithFrame:NSZeroRect] autorelease];
    for (NSUInteger i = 0, n = [rows count]; i < n; i++) {
        NSArray *rowViews = [rows objectAtIndex:i];
        [gv addRowWithViews:rowViews];
    }
    return gv;
}

- (void)_edenInvalidateGridConstraints {
    [self setNeedsUpdateConstraints:YES];
    [self setNeedsLayout:YES];
}

- (NSInteger)numberOfRows    { return (NSInteger)[_rows count]; }
- (NSInteger)numberOfColumns { return (NSInteger)[_columns count]; }

- (NSGridCellPlacement)xPlacement { return _xPlacement; }
- (void)setXPlacement:(NSGridCellPlacement)p {
    if (_xPlacement == p) return;
    _xPlacement = p;
    [self _edenInvalidateGridConstraints];
}

- (NSGridCellPlacement)yPlacement { return _yPlacement; }
- (void)setYPlacement:(NSGridCellPlacement)p {
    if (_yPlacement == p) return;
    _yPlacement = p;
    [self _edenInvalidateGridConstraints];
}

- (NSGridRowAlignment)rowAlignment { return _rowAlignment; }
- (void)setRowAlignment:(NSGridRowAlignment)a {
    if (_rowAlignment == a) return;
    _rowAlignment = a;
    [self _edenInvalidateGridConstraints];
}

- (CGFloat)rowSpacing { return _rowSpacing; }
- (void)setRowSpacing:(CGFloat)s {
    if (fabs(_rowSpacing - s) <= 1e-9) return;
    _rowSpacing = s;
    [self _edenInvalidateGridConstraints];
}

- (CGFloat)columnSpacing { return _columnSpacing; }
- (void)setColumnSpacing:(CGFloat)s {
    if (fabs(_columnSpacing - s) <= 1e-9) return;
    _columnSpacing = s;
    [self _edenInvalidateGridConstraints];
}

- (NSGridRow *)rowAtIndex:(NSInteger)index {
    if (index < 0 || (NSUInteger)index >= [_rows count]) return nil;
    return [_rows objectAtIndex:(NSUInteger)index];
}

- (NSInteger)indexOfRow:(NSGridRow *)row {
    NSUInteger idx = [_rows indexOfObjectIdenticalTo:row];
    return (idx == NSNotFound) ? NSNotFound : (NSInteger)idx;
}

- (NSGridColumn *)columnAtIndex:(NSInteger)index {
    if (index < 0 || (NSUInteger)index >= [_columns count]) return nil;
    return [_columns objectAtIndex:(NSUInteger)index];
}

- (NSInteger)indexOfColumn:(NSGridColumn *)column {
    NSUInteger idx = [_columns indexOfObjectIdenticalTo:column];
    return (idx == NSNotFound) ? NSNotFound : (NSInteger)idx;
}

- (NSGridCell *)cellAtColumnIndex:(NSInteger)columnIndex rowIndex:(NSInteger)rowIndex {
    NSGridRow *row = [self rowAtIndex:rowIndex];
    return [row cellAtIndex:columnIndex];
}

- (NSGridCell *)cellForView:(NSView *)view {
    if (view == nil) return nil;
    for (NSUInteger r = 0, rn = [_rows count]; r < rn; r++) {
        NSGridRow *row = [_rows objectAtIndex:r];
        NSMutableArray *cells = [row _mutableCells];
        for (NSUInteger c = 0, cn = [cells count]; c < cn; c++) {
            NSGridCell *cell = [cells objectAtIndex:c];
            if ([cell contentView] == view) return cell;
        }
    }
    return nil;
}

/* ---- Row & Column Mutations ---- */

- (void)_ensureColumnCount:(NSUInteger)needed {
    while ([_columns count] < needed) {
        NSGridColumn *col = [[[NSGridColumn alloc] _initWithGridView:self] autorelease];
        [_columns addObject:col];
        for (NSUInteger r = 0, rn = [_rows count]; r < rn; r++) {
            NSGridRow *row = [_rows objectAtIndex:r];
            NSGridCell *cell = [[[NSGridCell alloc] init] autorelease];
            [cell _setRow:row column:col];
            [[row _mutableCells] addObject:cell];
        }
    }
}

- (NSGridRow *)addRowWithViews:(NSArray *)views {
    return [self insertRowAtIndex:(NSInteger)[_rows count] withViews:views];
}

- (NSGridRow *)insertRowAtIndex:(NSInteger)index withViews:(NSArray *)views {
    if (index < 0) index = 0;
    if ((NSUInteger)index > [_rows count]) index = (NSInteger)[_rows count];
    if ([views count] > [_columns count]) {
        [self _ensureColumnCount:[views count]];
    }
    NSGridRow *row = [[[NSGridRow alloc] _initWithGridView:self] autorelease];
    [_rows insertObject:row atIndex:(NSUInteger)index];

    for (NSUInteger c = 0, cn = [_columns count]; c < cn; c++) {
        NSGridColumn *col = [_columns objectAtIndex:c];
        NSGridCell *cell = [[[NSGridCell alloc] init] autorelease];
        [cell _setRow:row column:col];
        [[row _mutableCells] addObject:cell];
        if (c < [views count]) {
            NSView *v = [views objectAtIndex:c];
            if (v != nil && v != [NSGridCell emptyContentView]) {
                [cell setContentView:v];
            }
        }
    }
    [self _edenInvalidateGridConstraints];
    return row;
}

- (void)moveRowAtIndex:(NSInteger)fromIndex toIndex:(NSInteger)toIndex {
    if (fromIndex < 0 || (NSUInteger)fromIndex >= [_rows count]) return;
    if (toIndex < 0 || (NSUInteger)toIndex >= [_rows count]) return;
    if (fromIndex == toIndex) return;
    NSGridRow *row = [[_rows objectAtIndex:(NSUInteger)fromIndex] retain];
    [_rows removeObjectAtIndex:(NSUInteger)fromIndex];
    [_rows insertObject:row atIndex:(NSUInteger)toIndex];
    [row release];
    [self _edenInvalidateGridConstraints];
}

- (void)removeRowAtIndex:(NSInteger)index {
    if (index < 0 || (NSUInteger)index >= [_rows count]) return;
    NSGridRow *row = [_rows objectAtIndex:(NSUInteger)index];
    for (NSGridCell *cell in [row _mutableCells]) {
        if ([cell contentView] != nil && [[cell contentView] superview] == self) {
            [[cell contentView] removeFromSuperview];
        }
    }
    [row _setGridView:nil];
    [_rows removeObjectAtIndex:(NSUInteger)index];
    [self _edenInvalidateGridConstraints];
}

- (NSGridColumn *)addColumnWithViews:(NSArray *)views {
    return [self insertColumnAtIndex:(NSInteger)[_columns count] withViews:views];
}

- (NSGridColumn *)insertColumnAtIndex:(NSInteger)index withViews:(NSArray *)views {
    if (index < 0) index = 0;
    if ((NSUInteger)index > [_columns count]) index = (NSInteger)[_columns count];
    while ([_rows count] < [views count]) {
        NSGridRow *row = [[[NSGridRow alloc] _initWithGridView:self] autorelease];
        [_rows addObject:row];
        for (NSUInteger c = 0, cn = [_columns count]; c < cn; c++) {
            NSGridCell *cell = [[[NSGridCell alloc] init] autorelease];
            [cell _setRow:row column:[_columns objectAtIndex:c]];
            [[row _mutableCells] addObject:cell];
        }
    }
    NSGridColumn *col = [[[NSGridColumn alloc] _initWithGridView:self] autorelease];
    [_columns insertObject:col atIndex:(NSUInteger)index];

    for (NSUInteger r = 0, rn = [_rows count]; r < rn; r++) {
        NSGridRow *row = [_rows objectAtIndex:r];
        NSGridCell *cell = [[[NSGridCell alloc] init] autorelease];
        [cell _setRow:row column:col];
        [[row _mutableCells] insertObject:cell atIndex:(NSUInteger)index];
        if (r < [views count]) {
            NSView *v = [views objectAtIndex:r];
            if (v != nil && v != [NSGridCell emptyContentView]) {
                [cell setContentView:v];
            }
        }
    }
    [self _edenInvalidateGridConstraints];
    return col;
}

- (void)moveColumnAtIndex:(NSInteger)fromIndex toIndex:(NSInteger)toIndex {
    if (fromIndex < 0 || (NSUInteger)fromIndex >= [_columns count]) return;
    if (toIndex < 0 || (NSUInteger)toIndex >= [_columns count]) return;
    if (fromIndex == toIndex) return;
    NSGridColumn *col = [[_columns objectAtIndex:(NSUInteger)fromIndex] retain];
    [_columns removeObjectAtIndex:(NSUInteger)fromIndex];
    [_columns insertObject:col atIndex:(NSUInteger)toIndex];
    [col release];
    for (NSUInteger r = 0, rn = [_rows count]; r < rn; r++) {
        NSMutableArray *cells = [[_rows objectAtIndex:r] _mutableCells];
        NSGridCell *cell = [[cells objectAtIndex:(NSUInteger)fromIndex] retain];
        [cells removeObjectAtIndex:(NSUInteger)fromIndex];
        [cells insertObject:cell atIndex:(NSUInteger)toIndex];
        [cell release];
    }
    [self _edenInvalidateGridConstraints];
}

- (void)removeColumnAtIndex:(NSInteger)index {
    if (index < 0 || (NSUInteger)index >= [_columns count]) return;
    NSGridColumn *col = [_columns objectAtIndex:(NSUInteger)index];
    for (NSUInteger r = 0, rn = [_rows count]; r < rn; r++) {
        NSMutableArray *cells = [[_rows objectAtIndex:r] _mutableCells];
        NSGridCell *cell = [cells objectAtIndex:(NSUInteger)index];
        if ([cell contentView] != nil && [[cell contentView] superview] == self) {
            [[cell contentView] removeFromSuperview];
        }
        [cells removeObjectAtIndex:(NSUInteger)index];
    }
    [col _setGridView:nil];
    [_columns removeObjectAtIndex:(NSUInteger)index];
    [self _edenInvalidateGridConstraints];
}

- (void)mergeCellsInHorizontalRange:(NSRange)hRange verticalRange:(NSRange)vRange {
    if (hRange.length == 0 || vRange.length == 0) return;
    if (NSMaxRange(hRange) > [_columns count] || NSMaxRange(vRange) > [_rows count]) return;

    NSGridCell *head = [self cellAtColumnIndex:(NSInteger)hRange.location rowIndex:(NSInteger)vRange.location];
    if (head == nil) return;
    [head _setMergeHead:head];
    [head _setColSpan:hRange.length];
    [head _setRowSpan:vRange.length];

    for (NSUInteger r = vRange.location; r < NSMaxRange(vRange); r++) {
        for (NSUInteger c = hRange.location; c < NSMaxRange(hRange); c++) {
            NSGridCell *cell = [self cellAtColumnIndex:(NSInteger)c rowIndex:(NSInteger)r];
            if (cell == head) continue;
            if ([head contentView] == nil && [cell contentView] != nil) {
                NSView *v = [[cell contentView] retain];
                [cell setContentView:nil];
                [head setContentView:v];
                [v release];
            } else if ([cell contentView] != nil) {
                [cell setContentView:nil];
            }
            [cell _setMergeHead:head];
            [cell _setColSpan:1];
            [cell _setRowSpan:1];
        }
    }
    [self _edenInvalidateGridConstraints];
}

/* ---- Constraint Generation (CoreAutoLayout) ---- */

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

- (NSLayoutGuide *)_addGridGuide:(NSString *)ident {
    NSLayoutGuide *g = [[[NSLayoutGuide alloc] init] autorelease];
    [g setIdentifier:ident];
    [self addLayoutGuide:g];
    [_managedGuides addObject:g];
    return g;
}

- (NSGridCellPlacement)_resolvedXPlacementForCell:(NSGridCell *)cell col:(NSGridColumn *)col {
    if ([cell xPlacement] != NSGridCellPlacementInherited) return [cell xPlacement];
    if ([col xPlacement] != NSGridCellPlacementInherited) return [col xPlacement];
    return (_xPlacement != NSGridCellPlacementInherited) ? _xPlacement : NSGridCellPlacementLeading;
}

- (NSGridCellPlacement)_resolvedYPlacementForCell:(NSGridCell *)cell row:(NSGridRow *)row {
    if ([cell yPlacement] != NSGridCellPlacementInherited) return [cell yPlacement];
    if ([row yPlacement] != NSGridCellPlacementInherited) return [row yPlacement];
    return (_yPlacement != NSGridCellPlacementInherited) ? _yPlacement : NSGridCellPlacementTop;
}

- (NSGridRowAlignment)_resolvedRowAlignmentForCell:(NSGridCell *)cell row:(NSGridRow *)row {
    if ([cell rowAlignment] != NSGridRowAlignmentInherited) return [cell rowAlignment];
    if ([row rowAlignment] != NSGridRowAlignmentInherited) return [row rowAlignment];
    return (_rowAlignment != NSGridRowAlignmentInherited) ? _rowAlignment : NSGridRowAlignmentNone;
}

- (void)_rebuildGridConstraints {
    if ([_managedConstraints count] > 0) {
        [self removeConstraints:_managedConstraints];
        [_managedConstraints removeAllObjects];
    }
    for (NSUInteger i = 0, n = [_managedGuides count]; i < n; i++) {
        [self removeLayoutGuide:[_managedGuides objectAtIndex:i]];
    }
    [_managedGuides removeAllObjects];

    NSUInteger nCols = [_columns count];
    NSUInteger nRows = [_rows count];
    if (nCols == 0 || nRows == 0) return;

    /* 1. Create column guides and chain visible columns */
    NSMutableArray *colGuides = [NSMutableArray arrayWithCapacity:nCols];
    NSLayoutGuide *prevVisColGuide = nil;
    NSGridColumn  *prevVisCol      = nil;

    for (NSUInteger c = 0; c < nCols; c++) {
        NSGridColumn *col = [_columns objectAtIndex:c];
        NSLayoutGuide *cg = [self _addGridGuide:[NSString stringWithFormat:@"NSGridCol-%lu", (unsigned long)c]];
        [colGuides addObject:cg];

        /* Pin column guide vertically to grid */
        [self _addManaged:[self _makeConstraint:cg attr:NSLayoutAttributeTop rel:NSLayoutRelationEqual
                                             to:self attr:NSLayoutAttributeTop mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
        [self _addManaged:[self _makeConstraint:cg attr:NSLayoutAttributeBottom rel:NSLayoutRelationEqual
                                             to:self attr:NSLayoutAttributeBottom mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];

        if ([col isHidden]) {
            [self _addManaged:[self _makeConstraint:cg attr:NSLayoutAttributeWidth rel:NSLayoutRelationEqual
                                                 to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            if (prevVisColGuide != nil) {
                [self _addManaged:[self _makeConstraint:cg attr:NSLayoutAttributeLeading rel:NSLayoutRelationEqual
                                                     to:prevVisColGuide attr:NSLayoutAttributeTrailing mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            } else {
                [self _addManaged:[self _makeConstraint:cg attr:NSLayoutAttributeLeading rel:NSLayoutRelationEqual
                                                     to:self attr:NSLayoutAttributeLeading mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            }
        } else {
            if (prevVisColGuide == nil) {
                [self _addManaged:[self _makeConstraint:cg attr:NSLayoutAttributeLeading rel:NSLayoutRelationEqual
                                                     to:self attr:NSLayoutAttributeLeading mult:1.0 constVal:[col leadingPadding] priority:NSLayoutPriorityRequired]];
            } else {
                CGFloat gap = [prevVisCol trailingPadding] + _columnSpacing + [col leadingPadding];
                [self _addManaged:[self _makeConstraint:cg attr:NSLayoutAttributeLeading rel:NSLayoutRelationEqual
                                                     to:prevVisColGuide attr:NSLayoutAttributeTrailing mult:1.0 constVal:gap priority:NSLayoutPriorityRequired]];
            }
            if ([col width] != NSGridViewSizeForContent && [col width] >= 0.0) {
                [self _addManaged:[self _makeConstraint:cg attr:NSLayoutAttributeWidth rel:NSLayoutRelationEqual
                                                     to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:[col width] priority:NSLayoutPriorityRequired]];
            } else {
                [self _addManaged:[self _makeConstraint:cg attr:NSLayoutAttributeWidth rel:NSLayoutRelationEqual
                                                     to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:0.0 priority:NSLayoutPriorityFittingSizeCompression]];
            }
            prevVisColGuide = cg;
            prevVisCol = col;
        }
    }
    if (prevVisColGuide != nil) {
        [self _addManaged:[self _makeConstraint:self attr:NSLayoutAttributeTrailing rel:NSLayoutRelationEqual
                                             to:prevVisColGuide attr:NSLayoutAttributeTrailing mult:1.0 constVal:[prevVisCol trailingPadding] priority:NSLayoutPriorityRequired]];
    } else {
        [self _addManaged:[self _makeConstraint:self attr:NSLayoutAttributeWidth rel:NSLayoutRelationEqual
                                             to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
    }

    /* 2. Create row guides and chain visible rows */
    NSMutableArray *rowGuides = [NSMutableArray arrayWithCapacity:nRows];
    NSLayoutGuide *prevVisRowGuide = nil;
    NSGridRow     *prevVisRow      = nil;

    for (NSUInteger r = 0; r < nRows; r++) {
        NSGridRow *row = [_rows objectAtIndex:r];
        NSLayoutGuide *rg = [self _addGridGuide:[NSString stringWithFormat:@"NSGridRow-%lu", (unsigned long)r]];
        [rowGuides addObject:rg];

        [self _addManaged:[self _makeConstraint:rg attr:NSLayoutAttributeLeading rel:NSLayoutRelationEqual
                                             to:self attr:NSLayoutAttributeLeading mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
        [self _addManaged:[self _makeConstraint:rg attr:NSLayoutAttributeTrailing rel:NSLayoutRelationEqual
                                             to:self attr:NSLayoutAttributeTrailing mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];

        if ([row isHidden]) {
            [self _addManaged:[self _makeConstraint:rg attr:NSLayoutAttributeHeight rel:NSLayoutRelationEqual
                                                 to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            if (prevVisRowGuide != nil) {
                [self _addManaged:[self _makeConstraint:rg attr:NSLayoutAttributeTop rel:NSLayoutRelationEqual
                                                     to:prevVisRowGuide attr:NSLayoutAttributeBottom mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            } else {
                [self _addManaged:[self _makeConstraint:rg attr:NSLayoutAttributeTop rel:NSLayoutRelationEqual
                                                     to:self attr:NSLayoutAttributeTop mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            }
        } else {
            if (prevVisRowGuide == nil) {
                [self _addManaged:[self _makeConstraint:rg attr:NSLayoutAttributeTop rel:NSLayoutRelationEqual
                                                     to:self attr:NSLayoutAttributeTop mult:1.0 constVal:[row topPadding] priority:NSLayoutPriorityRequired]];
            } else {
                CGFloat gap = [prevVisRow bottomPadding] + _rowSpacing + [row topPadding];
                [self _addManaged:[self _makeConstraint:rg attr:NSLayoutAttributeTop rel:NSLayoutRelationEqual
                                                     to:prevVisRowGuide attr:NSLayoutAttributeBottom mult:1.0 constVal:gap priority:NSLayoutPriorityRequired]];
            }
            if ([row height] != NSGridViewSizeForContent && [row height] >= 0.0) {
                [self _addManaged:[self _makeConstraint:rg attr:NSLayoutAttributeHeight rel:NSLayoutRelationEqual
                                                     to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:[row height] priority:NSLayoutPriorityRequired]];
            } else {
                [self _addManaged:[self _makeConstraint:rg attr:NSLayoutAttributeHeight rel:NSLayoutRelationEqual
                                                     to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:0.0 priority:NSLayoutPriorityFittingSizeCompression]];
            }
            prevVisRowGuide = rg;
            prevVisRow = row;
        }
    }
    if (prevVisRowGuide != nil) {
        [self _addManaged:[self _makeConstraint:self attr:NSLayoutAttributeBottom rel:NSLayoutRelationEqual
                                             to:prevVisRowGuide attr:NSLayoutAttributeBottom mult:1.0 constVal:[prevVisRow bottomPadding] priority:NSLayoutPriorityRequired]];
    } else {
        [self _addManaged:[self _makeConstraint:self attr:NSLayoutAttributeHeight rel:NSLayoutRelationEqual
                                             to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
    }

    /* 3. Place each cell's contentView within its row/column guide span */
    for (NSUInteger r = 0; r < nRows; r++) {
        NSGridRow *row = [_rows objectAtIndex:r];
        NSView *rowFirstBaselineRef = nil;
        NSView *rowLastBaselineRef  = nil;

        for (NSUInteger c = 0; c < nCols; c++) {
            NSGridCell *cell = [row cellAtIndex:(NSInteger)c];
            if (cell == nil || [cell _mergeHead] != cell) continue;

            NSView *v = [cell contentView];
            if (v == nil || v == [NSGridCell emptyContentView]) continue;

            NSUInteger cSpan = [cell _colSpan];
            NSUInteger rSpan = [cell _rowSpan];
            if (c + cSpan > nCols) cSpan = nCols - c;
            if (r + rSpan > nRows) rSpan = nRows - r;

            /* Find first & last visible column and row within span */
            NSInteger firstVisC = -1, lastVisC = -1;
            for (NSUInteger cc = c; cc < c + cSpan; cc++) {
                if (![[_columns objectAtIndex:cc] isHidden]) {
                    if (firstVisC < 0) firstVisC = (NSInteger)cc;
                    lastVisC = (NSInteger)cc;
                }
            }
            NSInteger firstVisR = -1, lastVisR = -1;
            for (NSUInteger rr = r; rr < r + rSpan; rr++) {
                if (![[_rows objectAtIndex:rr] isHidden]) {
                    if (firstVisR < 0) firstVisR = (NSInteger)rr;
                    lastVisR = (NSInteger)rr;
                }
            }

            if (firstVisC < 0 || firstVisR < 0) {
                [v setHidden:YES];
                continue;
            }
            [v setHidden:NO];
            [v setTranslatesAutoresizingMaskIntoConstraints:NO];
            if ([v superview] != self) {
                [self addSubview:v];
            }

            NSLayoutGuide *leftG   = [colGuides objectAtIndex:(NSUInteger)firstVisC];
            NSLayoutGuide *rightG  = [colGuides objectAtIndex:(NSUInteger)lastVisC];
            NSLayoutGuide *topG    = [rowGuides objectAtIndex:(NSUInteger)firstVisR];
            NSLayoutGuide *bottomG = [rowGuides objectAtIndex:(NSUInteger)lastVisR];

            /* Enclosure inside cell span */
            [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeLeading rel:NSLayoutRelationGreaterThanOrEqual
                                                 to:leftG attr:NSLayoutAttributeLeading mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            [self _addManaged:[self _makeConstraint:rightG attr:NSLayoutAttributeTrailing rel:NSLayoutRelationGreaterThanOrEqual
                                                 to:v attr:NSLayoutAttributeTrailing mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeTop rel:NSLayoutRelationGreaterThanOrEqual
                                                 to:topG attr:NSLayoutAttributeTop mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
            [self _addManaged:[self _makeConstraint:bottomG attr:NSLayoutAttributeBottom rel:NSLayoutRelationGreaterThanOrEqual
                                                 to:v attr:NSLayoutAttributeBottom mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];

            /* Horizontal placement */
            NSGridColumn *col = [_columns objectAtIndex:c];
            NSGridCellPlacement xP = [self _resolvedXPlacementForCell:cell col:col];
            switch (xP) {
                case NSGridCellPlacementLeading:
                    [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeLeading rel:NSLayoutRelationEqual
                                                         to:leftG attr:NSLayoutAttributeLeading mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                    break;
                case NSGridCellPlacementTrailing:
                    [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeTrailing rel:NSLayoutRelationEqual
                                                         to:rightG attr:NSLayoutAttributeTrailing mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                    break;
                case NSGridCellPlacementCenter: {
                    NSLayoutGuide *spanG = leftG;
                    if (firstVisC != lastVisC) {
                        spanG = [self _addGridGuide:@"NSGridXSpan"];
                        [self _addManaged:[self _makeConstraint:spanG attr:NSLayoutAttributeLeading rel:NSLayoutRelationEqual
                                                             to:leftG attr:NSLayoutAttributeLeading mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                        [self _addManaged:[self _makeConstraint:spanG attr:NSLayoutAttributeTrailing rel:NSLayoutRelationEqual
                                                             to:rightG attr:NSLayoutAttributeTrailing mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                        [self _addManaged:[self _makeConstraint:spanG attr:NSLayoutAttributeTop rel:NSLayoutRelationEqual
                                                             to:topG attr:NSLayoutAttributeTop mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                        [self _addManaged:[self _makeConstraint:spanG attr:NSLayoutAttributeHeight rel:NSLayoutRelationEqual
                                                             to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                    }
                    [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeCenterX rel:NSLayoutRelationEqual
                                                         to:spanG attr:NSLayoutAttributeCenterX mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                    break;
                }
                case NSGridCellPlacementFill:
                    [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeLeading rel:NSLayoutRelationEqual
                                                         to:leftG attr:NSLayoutAttributeLeading mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                    [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeTrailing rel:NSLayoutRelationEqual
                                                         to:rightG attr:NSLayoutAttributeTrailing mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                    break;
                case NSGridCellPlacementNone:
                default:
                    break;
            }

            /* Row baseline alignment or Vertical placement */
            NSGridRowAlignment rAlign = (rSpan == 1) ? [self _resolvedRowAlignmentForCell:cell row:row] : NSGridRowAlignmentNone;
            if (rAlign == NSGridRowAlignmentFirstBaseline) {
                if (rowFirstBaselineRef == nil) {
                    rowFirstBaselineRef = v;
                } else {
                    [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeFirstBaseline rel:NSLayoutRelationEqual
                                                         to:rowFirstBaselineRef attr:NSLayoutAttributeFirstBaseline mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                }
            } else if (rAlign == NSGridRowAlignmentLastBaseline) {
                if (rowLastBaselineRef == nil) {
                    rowLastBaselineRef = v;
                } else {
                    [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeLastBaseline rel:NSLayoutRelationEqual
                                                         to:rowLastBaselineRef attr:NSLayoutAttributeLastBaseline mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                }
            } else {
                NSGridCellPlacement yP = [self _resolvedYPlacementForCell:cell row:row];
                switch (yP) {
                    case NSGridCellPlacementTop:
                        [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeTop rel:NSLayoutRelationEqual
                                                             to:topG attr:NSLayoutAttributeTop mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                        break;
                    case NSGridCellPlacementBottom:
                        [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeBottom rel:NSLayoutRelationEqual
                                                             to:bottomG attr:NSLayoutAttributeBottom mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                        break;
                    case NSGridCellPlacementCenter: {
                        NSLayoutGuide *spanG = topG;
                        if (firstVisR != lastVisR) {
                            spanG = [self _addGridGuide:@"NSGridYSpan"];
                            [self _addManaged:[self _makeConstraint:spanG attr:NSLayoutAttributeTop rel:NSLayoutRelationEqual
                                                                 to:topG attr:NSLayoutAttributeTop mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                            [self _addManaged:[self _makeConstraint:spanG attr:NSLayoutAttributeBottom rel:NSLayoutRelationEqual
                                                                 to:bottomG attr:NSLayoutAttributeBottom mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                            [self _addManaged:[self _makeConstraint:spanG attr:NSLayoutAttributeLeading rel:NSLayoutRelationEqual
                                                                 to:leftG attr:NSLayoutAttributeLeading mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                            [self _addManaged:[self _makeConstraint:spanG attr:NSLayoutAttributeWidth rel:NSLayoutRelationEqual
                                                                 to:nil attr:NSLayoutAttributeNotAnAttribute mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                        }
                        [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeCenterY rel:NSLayoutRelationEqual
                                                             to:spanG attr:NSLayoutAttributeCenterY mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                        break;
                    }
                    case NSGridCellPlacementFill:
                        [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeTop rel:NSLayoutRelationEqual
                                                             to:topG attr:NSLayoutAttributeTop mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                        [self _addManaged:[self _makeConstraint:v attr:NSLayoutAttributeBottom rel:NSLayoutRelationEqual
                                                             to:bottomG attr:NSLayoutAttributeBottom mult:1.0 constVal:0.0 priority:NSLayoutPriorityRequired]];
                        break;
                    case NSGridCellPlacementNone:
                    default:
                        break;
                }
            }

            /* Custom per-cell placement constraints */
            NSArray *custom = [cell customPlacementConstraints];
            for (NSUInteger k = 0, kn = [custom count]; k < kn; k++) {
                [self _addManaged:[custom objectAtIndex:k]];
            }
        }
    }
}

- (void)updateConstraints {
    [self _rebuildGridConstraints];
    [super updateConstraints];
}

@end
