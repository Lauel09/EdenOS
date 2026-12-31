/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
                 2009 Markus Hitter <mah@jump-ing.de>
                 2026 EdenOS Contributors (View-based NSTableView, 64-bit ABI, O(log N) row cache)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <sys/param.h>
#import <stdlib.h>
#import <string.h>
#import <math.h>
#import <objc/runtime.h>
#import <AppKit/AppKit.h>
#import <AppKit/NSTableCornerView.h>
#import <Foundation/NSKeyedArchiver.h>
#import "NSKeyValueBinding/NSMultipleValueBinder.h"
#import "NSKeyValueBinding/NSKVOBinder.h"
#import <AppKit/NSRaise.h>

NSString *const NSTableViewSelectionIsChangingNotification = @"NSTableViewSelectionIsChangingNotification";
NSString *const NSTableViewSelectionDidChangeNotification = @"NSTableViewSelectionDidChangeNotification";
NSString *const NSTableViewColumnDidMoveNotification = @"NSTableViewColumnDidMoveNotification";
NSString *const NSTableViewColumnDidResizeNotification = @"NSTableViewColumnDidResizeNotification";

extern const float NSTableViewDefaultRowHeight;
const float NSTableViewDefaultRowHeight = 24.0f;

static const CGFloat kEdenTableHeaderHeight = 28.0;

static const NSUInteger kEdenMaxReusePoolPerIdentifier = 32;
static const NSUInteger kEdenMaxRowViewReusePool = 32;

@interface NSTableView (NSTableView_notifications)
- (BOOL)delegateShouldSelectTableColumn:(NSTableColumn *)tableColumn;
- (BOOL)delegateShouldSelectRow:(NSInteger)row;
- (BOOL)delegateShouldEditTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (BOOL)delegateSelectionShouldChange;
- (void)noteSelectionIsChanging;
- (void)noteSelectionDidChange;
- (void)noteColumnDidResizeWithOldWidth:(CGFloat)oldWidth;
- (BOOL)dataSourceCanSetObjectValue;
- (void)dataSourceSetObjectValue:(id)object forTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
@end

static char _edenTableViewAutosaveNameKey;
static char _edenTableViewAutosaveColumnsKey;

static void EdenTableViewSaveAutosave(NSTableView *tableView) {
    if(![tableView autosaveTableColumns])
        return;
    NSString *name=[tableView autosaveName];
    if([name length]==0)
        return;
    NSMutableDictionary *state=[NSMutableDictionary dictionary];
    NSMutableArray *order=[NSMutableArray array];
    NSMutableDictionary *widths=[NSMutableDictionary dictionary];
    for(NSTableColumn *column in [tableView tableColumns]){
        NSString *identifier=[column identifier];
        if([identifier length]==0)
            continue;
        [order addObject:identifier];
        [widths setObject:[NSNumber numberWithDouble:[column width]] forKey:identifier];
    }
    [state setObject:order forKey:@"order"];
    [state setObject:widths forKey:@"widths"];
    [[NSUserDefaults standardUserDefaults] setObject:state forKey:[NSString stringWithFormat:@"NSTableView Columns %@",name]];
}

static void EdenTableViewRestoreAutosave(NSTableView *tableView) {
    NSString *name=[tableView autosaveName];
    if([name length]==0)
        return;
    NSDictionary *state=[[NSUserDefaults standardUserDefaults] dictionaryForKey:[NSString stringWithFormat:@"NSTableView Columns %@",name]];
    if(state==nil)
        return;
    NSDictionary *widths=[state objectForKey:@"widths"];
    if([widths isKindOfClass:[NSDictionary class]]){
        for(NSTableColumn *column in [tableView tableColumns]){
            NSString *identifier=[column identifier];
            NSNumber *width=[widths objectForKey:identifier];
            if(width!=nil)
                [column setWidth:(CGFloat)[width doubleValue]];
        }
    }
    NSArray *order=[state objectForKey:@"order"];
    if([order isKindOfClass:[NSArray class]]){
        for(NSUInteger i=0;i<[order count];i++){
            NSString *identifier=[order objectAtIndex:i];
            for(NSUInteger j=i;j<[[tableView tableColumns] count];j++){
                NSTableColumn *column=[[tableView tableColumns] objectAtIndex:j];
                if([[column identifier] isEqualToString:identifier]){
                    if(j!=i)
                        [tableView moveColumn:(NSInteger)j toColumn:(NSInteger)i];
                    break;
                }
            }
        }
    }
    [tableView tile];
}

@implementation NSTableView

- (void)_initViewBasedState {
    _registeredNibs = [[NSMutableDictionary alloc] init];
    _reusePool = [[NSMutableDictionary alloc] init];
    _rowViewReusePool = [[NSMutableArray alloc] init];
    _visibleRowViews = [[NSMutableDictionary alloc] init];
    _floatingGroupRowView = nil;
    _floatingGroupRowIndex = -1;
    _usesAutomaticRowHeights = NO;
    _floatsGroupRows = YES;
    _rowSizeStyle = NSTableViewRowSizeStyleDefault;
    _updateNesting = 0;
    _inLayoutVisibleRows = NO;
    _observedClipView = nil;
    _rowHeightsCount = 0;
    _rowHeightsCapacity = 0;
    _rowHeights = NULL;
    _rowOrigins = NULL;
    _rowOriginsValid = NO;
}

- (id)_replacementKeyPathForBinding:(id)binding {
    if ([binding isEqual:@"selectionIndexes"])
        return @"selectedRowIndexes";
    return [super _replacementKeyPathForBinding:binding];
}

+ (Class)_binderClassForBinding:(id)binding {
    if ([binding isEqual:@"content"])
        return [_NSTableViewContentBinder class];
    return [_NSKVOBinder class];
}

- (void)_boundValuesChanged {
    [_tableColumns makeObjectsPerformSelector:@selector(_boundValuesChanged)];
    [self reloadData];
}

- (void)_establishBindingsWithDestinationIfUnbound:(id)destination {
    if ([[self _allUsedBinders] count] == 0) {
        [self bind:@"content" toObject:destination withKeyPath:@"arrangedObjects" options:nil];
        [self bind:@"sortDescriptors" toObject:destination withKeyPath:@"sortDescriptors" options:nil];
        [self bind:@"selectionIndexes" toObject:destination withKeyPath:@"selectionIndexes" options:nil];
    }
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if(![coder allowsKeyedCoding])
        return;
    unsigned flags=0;
    if(_allowsColumnReordering)
        flags|=0x80000000;
    if(_allowsColumnResizing)
        flags|=0x40000000;
    if(_autoresizesAllColumnsToFit)
        flags|=0x00008000;
    if(_allowsMultipleSelection)
        flags|=0x08000000;
    if(_allowsEmptySelection)
        flags|=0x10000000;
    if(_allowsColumnSelection)
        flags|=0x04000000;
    if(_alternatingRowBackground)
        flags|=0x00800000;
    [coder encodeInt:(int)flags forKey:@"NSTvFlags"];
    if(_headerView!=nil)
        [coder encodeObject:_headerView forKey:@"NSHeaderView"];
    if(_cornerView!=nil)
        [coder encodeObject:_cornerView forKey:@"NSCornerView"];
    if(_tableColumns!=nil)
        [coder encodeObject:_tableColumns forKey:@"NSTableColumns"];
    if(_backgroundColor!=nil)
        [coder encodeObject:_backgroundColor forKey:@"NSBackgroundColor"];
    if(_gridColor!=nil)
        [coder encodeObject:_gridColor forKey:@"NSGridColor"];
    [coder encodeDouble:_standardRowHeight forKey:@"NSRowHeight"];
    [coder encodeInt:(int)_gridStyleMask forKey:@"NSGridStyleMask"];
}

- (id)initWithCoder:(NSCoder *)coder {
    [super initWithCoder:coder];

    if ([coder allowsKeyedCoding]) {
        NSKeyedUnarchiver *keyed = (NSKeyedUnarchiver *)coder;
        unsigned flags = [keyed decodeIntForKey:@"NSTvFlags"];

        [self _initViewBasedState];

        _headerView = [[keyed decodeObjectForKey:@"NSHeaderView"] retain];
        [_headerView setTableView:self];
        _cornerView = [[keyed decodeObjectForKey:@"NSCornerView"] retain];
        _tableColumns = [[NSMutableArray alloc] initWithArray:[keyed decodeObjectForKey:@"NSTableColumns"]];
        [_tableColumns makeObjectsPerformSelector:@selector(setTableView:) withObject:self];
        _backgroundColor = [[keyed decodeObjectForKey:@"NSBackgroundColor"] retain];
        _gridColor = [[keyed decodeObjectForKey:@"NSGridColor"] retain];
        _standardRowHeight = (CGFloat)[keyed decodeDoubleForKey:@"NSRowHeight"];
        if (_standardRowHeight <= 0.0)
            _standardRowHeight = NSTableViewDefaultRowHeight;
        _allowsColumnReordering = (flags & 0x80000000) ? YES : NO;
        _allowsColumnResizing = (flags & 0x40000000) ? YES : NO;
        _autoresizesAllColumnsToFit = (flags & 0x00008000) ? YES : NO;
        _allowsMultipleSelection = (flags & 0x08000000) ? YES : NO;
        _allowsEmptySelection = (flags & 0x10000000) ? YES : NO;
        _allowsColumnSelection = (flags & 0x04000000) ? YES : NO;
        _intercellSpacing = NSMakeSize(3.0, 2.0);
        _selectedRowIndexes = [[NSIndexSet alloc] init];
        _selectedColumns = [[NSMutableArray alloc] init];
        _editedColumn = -1;
        _editedRow = -1;
        _numberOfRows = -1;
        _draggingRow = -1;

        _alternatingRowBackground = (flags & 0x00800000) ? YES : NO;
        if ([keyed containsValueForKey:@"NSGridStyleMask"])
            _gridStyleMask = [keyed decodeIntForKey:@"NSGridStyleMask"];
        else
            _gridStyleMask = NSTableViewGridNone;
    } else {
        [NSException raise:NSInvalidArgumentException
                    format:@"-[%@ %s] is not implemented for coder %@", [self class], sel_getName(_cmd), coder];
    }
    return self;
}

- (id)initWithFrame:(NSRect)frame {
    [super initWithFrame:frame];
    [self _initViewBasedState];

    _standardRowHeight = NSTableViewDefaultRowHeight;
    _intercellSpacing = NSMakeSize(3.0, 2.0);
    _selectedRowIndexes = [[NSIndexSet alloc] init];
    _selectedColumns = [[NSMutableArray alloc] init];
    _editedColumn = -1;
    _editedRow = -1;
    _numberOfRows = -1;
    _draggingRow = -1;

    _allowsColumnReordering = YES;
    _allowsColumnResizing = YES;
    _autoresizesAllColumnsToFit = NO;
    _allowsMultipleSelection = NO;
    _allowsEmptySelection = YES;
    _allowsColumnSelection = YES;

    _headerView = [[NSTableHeaderView alloc] initWithFrame:NSMakeRect(0, 0, [self bounds].size.width, kEdenTableHeaderHeight)];
    [_headerView setTableView:self];

    _cornerView = [[NSTableCornerView alloc] initWithFrame:NSMakeRect(0, 0, _standardRowHeight, _standardRowHeight)];

    _tableColumns = [[NSMutableArray alloc] init];
    _backgroundColor = [[NSColor controlBackgroundColor] retain];
    _gridColor = [[NSColor gridColor] retain];

    _alternatingRowBackground = NO;
    _gridStyleMask = NSTableViewGridNone;

    return self;
}

- (void)_stopObservingClipView {
    if (_observedClipView != nil) {
        [[NSNotificationCenter defaultCenter] removeObserver:self
                                                        name:NSViewBoundsDidChangeNotification
                                                      object:_observedClipView];
        _observedClipView = nil;
    }
}

- (void)dealloc {
    [self _stopObservingClipView];
    if (_delegate != nil) {
        [[NSNotificationCenter defaultCenter] removeObserver:_delegate name:nil object:self];
    }
    free(_rowHeights);
    free(_rowOrigins);
    [_registeredNibs release];
    [_reusePool release];
    [_rowViewReusePool release];
    [_visibleRowViews release];
    [_floatingGroupRowView release];
    [_headerView release];
    [_cornerView release];
    [_tableColumns release];
    [_backgroundColor release];
    [_gridColor release];
    [_selectedRowIndexes release];
    [_selectedColumns release];
    [_sortDescriptors release];
    [super dealloc];
}

- (id)target {
    return _target;
}

- (SEL)action {
    return _action;
}

- (SEL)doubleAction {
    return _doubleAction;
}

- (id)dataSource {
    return _dataSource;
}

- (id)delegate {
    return _delegate;
}

- (NSView *)headerView {
    return _headerView;
}

- (NSView *)cornerView {
    return [[_cornerView retain] autorelease];
}

- (CGFloat)rowHeight {
    return _standardRowHeight;
}

- (NSSize)intercellSpacing {
    return _intercellSpacing;
}

- (NSColor *)backgroundColor {
    return _backgroundColor;
}

- (NSColor *)gridColor {
    return _gridColor;
}

- (NSString *)autosaveName {
    return objc_getAssociatedObject(self,&_edenTableViewAutosaveNameKey);
}

- (BOOL)drawsGrid {
    return _gridStyleMask != NSTableViewGridNone;
}

static char _edenTableViewStyleAssocKey;
static char _edenTableViewColAutoStyleAssocKey;

- (NSTableViewSelectionHighlightStyle)selectionHighlightStyle {
    return _selectionHighlightStyle;
}

- (NSTableViewColumnAutoresizingStyle)columnAutoresizingStyle {
    NSNumber *num = objc_getAssociatedObject(self, &_edenTableViewColAutoStyleAssocKey);
    if (num != nil)
        return (NSTableViewColumnAutoresizingStyle)[num unsignedIntegerValue];
    return _autoresizesAllColumnsToFit ? NSTableViewUniformColumnAutoresizingStyle
                                       : NSTableViewLastColumnOnlyAutoresizingStyle;
}

- (void)setColumnAutoresizingStyle:(NSTableViewColumnAutoresizingStyle)style {
    objc_setAssociatedObject(self, &_edenTableViewColAutoStyleAssocKey,
                             [NSNumber numberWithUnsignedInteger:style],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    _autoresizesAllColumnsToFit = (style == NSTableViewUniformColumnAutoresizingStyle);
}

- (NSTableViewStyle)style {
    NSNumber *num = objc_getAssociatedObject(self, &_edenTableViewStyleAssocKey);
    return num ? (NSTableViewStyle)[num integerValue] : NSTableViewStyleAutomatic;
}

- (void)setStyle:(NSTableViewStyle)style {
    objc_setAssociatedObject(self, &_edenTableViewStyleAssocKey,
                             [NSNumber numberWithInteger:style],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [self setNeedsDisplay:YES];
}

- (NSTableViewStyle)effectiveStyle {
    NSTableViewStyle s = [self style];
    if (s != NSTableViewStyleAutomatic)
        return s;
    if (_selectionHighlightStyle == NSTableViewSelectionHighlightStyleSourceList)
        return NSTableViewStyleSourceList;
    return NSTableViewStyleInset;
}

- (BOOL)usesAutomaticRowHeights {
    return _usesAutomaticRowHeights;
}

- (void)setUsesAutomaticRowHeights:(BOOL)flag {
    if (_usesAutomaticRowHeights != flag) {
        _usesAutomaticRowHeights = flag;
        if (flag && [self _isViewBased]) {
            [self _layoutVisibleRowViews];
        }
    }
}

- (BOOL)floatsGroupRows {
    return _floatsGroupRows;
}

- (void)setFloatsGroupRows:(BOOL)flag {
    if (_floatsGroupRows != flag) {
        _floatsGroupRows = flag;
        if (!flag && _floatingGroupRowView != nil) {
            [_floatingGroupRowView setFloating:NO];
            [_floatingGroupRowView release];
            _floatingGroupRowView = nil;
            _floatingGroupRowIndex = -1;
        }
        [self _layoutVisibleRowViews];
    }
}

- (NSTableViewRowSizeStyle)rowSizeStyle {
    return _rowSizeStyle;
}

- (void)setRowSizeStyle:(NSTableViewRowSizeStyle)style {
    _rowSizeStyle = style;
    switch (style) {
        case NSTableViewRowSizeStyleSmall:
            [self setRowHeight:17.0];
            break;
        case NSTableViewRowSizeStyleMedium:
            [self setRowHeight:24.0];
            break;
        case NSTableViewRowSizeStyleLarge:
            [self setRowHeight:32.0];
            break;
        default:
            break;
    }
}

- (BOOL)allowsColumnReordering {
    return _allowsColumnReordering;
}

- (BOOL)allowsColumnResizing {
    return _allowsColumnResizing;
}

- (BOOL)autoresizesAllColumnsToFit {
    return _autoresizesAllColumnsToFit;
}

- (BOOL)allowsMultipleSelection {
    return _allowsMultipleSelection;
}

- (BOOL)allowsEmptySelection {
    return _allowsEmptySelection;
}

- (BOOL)allowsColumnSelection {
    return _allowsColumnSelection;
}

- (BOOL)autosaveTableColumns {
    return [objc_getAssociatedObject(self,&_edenTableViewAutosaveColumnsKey) boolValue];
}

- (BOOL)usesAlternatingRowBackgroundColors {
    return _alternatingRowBackground;
}

- (NSUInteger)gridStyleMask {
    return _gridStyleMask;
}

- (NSInteger)numberOfRows {
    if (_numberOfRows < 0) {
        id binding = [self _binderForBinding:@"content"];
        if (binding)
            _numberOfRows = [binding numberOfRows];

        if (_numberOfRows < 0) {
            if (_dataSource == nil) {
                _numberOfRows = 0;
            } else if ([_dataSource respondsToSelector:@selector(numberOfRowsInTableView:)]) {
                _numberOfRows = [_dataSource numberOfRowsInTableView:self];
                if (_numberOfRows < 0)
                    _numberOfRows = 0;
            } else {
                _numberOfRows = 0;
            }
        }
    }
    return _numberOfRows;
}

- (NSInteger)numberOfColumns {
    return (NSInteger)[_tableColumns count];
}

- (NSArray *)tableColumns {
    return _tableColumns;
}

- (NSInteger)columnWithIdentifier:(NSUserInterfaceItemIdentifier)identifier {
    NSInteger count = (NSInteger)[_tableColumns count];
    for (NSInteger i = 0; i < count; i++) {
        NSTableColumn *column = [_tableColumns objectAtIndex:(NSUInteger)i];
        if ([[column identifier] isEqual:identifier])
            return i;
    }
    return -1;
}

- (NSTableColumn *)tableColumnWithIdentifier:(NSUserInterfaceItemIdentifier)identifier {
    NSInteger idx = [self columnWithIdentifier:identifier];
    return (idx >= 0) ? [_tableColumns objectAtIndex:(NSUInteger)idx] : nil;
}

#pragma mark - O(log N) Row-Origin Prefix-Sum Cache

- (void)_ensureRowHeightStorageForCount:(NSInteger)count {
    if (count < 0) count = 0;
    if (count > _rowHeightsCapacity) {
        NSInteger newCap = _rowHeightsCapacity > 0 ? _rowHeightsCapacity : 64;
        while (newCap < count)
            newCap *= 2;
        _rowHeights = (CGFloat *)realloc(_rowHeights, sizeof(CGFloat) * (size_t)newCap);
        _rowOrigins = (CGFloat *)realloc(_rowOrigins, sizeof(CGFloat) * (size_t)(newCap + 1));
        for (NSInteger i = _rowHeightsCount; i < newCap; i++) {
            _rowHeights[i] = _standardRowHeight;
        }
        _rowHeightsCapacity = newCap;
    }
    if (count > _rowHeightsCount) {
        for (NSInteger i = _rowHeightsCount; i < count; i++) {
            _rowHeights[i] = _standardRowHeight;
        }
        _rowHeightsCount = count;
        _rowOriginsValid = NO;
    } else if (count < _rowHeightsCount) {
        _rowHeightsCount = count;
        _rowOriginsValid = NO;
    }
}

- (void)_ensureRowOrigins {
    NSInteger count = [self numberOfRows];
    if (count != _rowHeightsCount) {
        [self _ensureRowHeightStorageForCount:count];
    }
    if (_rowOriginsValid && _rowOrigins != NULL)
        return;

    if (_rowOrigins == NULL) {
        NSInteger cap = MAX(count, 1);
        _rowOrigins = (CGFloat *)realloc(_rowOrigins, sizeof(CGFloat) * (size_t)(cap + 1));
        if (_rowHeightsCapacity < cap) {
            _rowHeights = (CGFloat *)realloc(_rowHeights, sizeof(CGFloat) * (size_t)cap);
            for (NSInteger i = _rowHeightsCount; i < cap; i++)
                _rowHeights[i] = _standardRowHeight;
            _rowHeightsCapacity = cap;
        }
    }

    CGFloat y = 0.0;
    CGFloat spacingY = _intercellSpacing.height;
    _rowOrigins[0] = 0.0;
    for (NSInteger i = 0; i < count; i++) {
        CGFloat h = _rowHeights[i];
        if (h < 0.0) h = 0.0;
        y += h + spacingY;
        _rowOrigins[i + 1] = y;
    }
    _rowOriginsValid = YES;
}

static inline CGFloat rowHeightAtIndex(NSTableView *self, NSInteger index) {
    if (index >= 0 && index < self->_rowHeightsCount && self->_rowHeights != NULL)
        return self->_rowHeights[index];
    return self->_standardRowHeight;
}

/* Binary search: returns smallest row r in [0, count] such that _rowOrigins[r+1] > y (or count if none). */
- (NSInteger)_binarySearchRowForY:(CGFloat)y count:(NSInteger)count {
    if (count <= 0)
        return 0;
    if (y <= 0.0)
        return 0;
    if (y >= _rowOrigins[count])
        return count;

    NSInteger lo = 0;
    NSInteger hi = count - 1;
    while (lo < hi) {
        NSInteger mid = lo + ((hi - lo) >> 1);
        if (_rowOrigins[mid + 1] <= y) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo;
}

- (CGFloat)_horizontalOverheadForVisibleColumnCount:(NSInteger)visCount {
    if (visCount <= 0)
        return 0.0;
    if ([self _usesInsetPillSelection]) {
        /* macOS 26.3.1 NSTableViewStyleInset / SourceList:
         * 10pt outer inset on each side + 6pt first/last edge pad + (n - 1) * intercellSpacing.width. */
        return 32.0 + (CGFloat)(visCount - 1) * _intercellSpacing.width;
    }
    return (CGFloat)visCount * _intercellSpacing.width;
}

- (void)_columnMetricsAtIndex:(NSInteger)column
                       rectX:(CGFloat *)outRectX
                   rectWidth:(CGFloat *)outRectW
                       cellX:(CGFloat *)outCellX
                   cellWidth:(CGFloat *)outCellW {
    BOOL inset = [self _usesInsetPillSelection];
    CGFloat halfSp = _intercellSpacing.width * 0.5;
    NSInteger colCount = (NSInteger)[_tableColumns count];
    NSInteger firstVis = -1;
    NSInteger lastVis = -1;

    for (NSInteger i = 0; i < colCount; i++) {
        if (![[_tableColumns objectAtIndex:(NSUInteger)i] isHidden]) {
            if (firstVis < 0)
                firstVis = i;
            lastVis = i;
        }
    }

    CGFloat x = inset ? 10.0 : 0.0;
    for (NSInteger i = 0; i < colCount; i++) {
        NSTableColumn *c = [_tableColumns objectAtIndex:(NSUInteger)i];
        if ([c isHidden])
            continue;
        CGFloat leftPad = (inset && i == firstVis) ? 6.0 : halfSp;
        CGFloat rightPad = (inset && i == lastVis) ? 6.0 : halfSp;
        CGFloat cw = [c width];
        CGFloat rw = cw + leftPad + rightPad;
        if (i == column) {
            if (outRectX) *outRectX = x;
            if (outRectW) *outRectW = rw;
            if (outCellX) *outCellX = x + leftPad;
            if (outCellW) *outCellW = cw;
            return;
        }
        x += rw;
    }

    if (outRectX) *outRectX = 0.0;
    if (outRectW) *outRectW = 0.0;
    if (outCellX) *outCellX = 0.0;
    if (outCellW) *outCellW = 0.0;
}

- (CGFloat)_displayWidthOfColumns {
    NSInteger count = (NSInteger)[_tableColumns count];
    CGFloat colSum = 0.0;
    NSInteger visCount = 0;
    for (NSInteger i = 0; i < count; i++) {
        NSTableColumn *col = [_tableColumns objectAtIndex:(NSUInteger)i];
        if (![col isHidden]) {
            colSum += [col width];
            visCount++;
        }
    }
    if (visCount == 0)
        return 0.0;
    return colSum + [self _horizontalOverheadForVisibleColumnCount:visCount];
}

- (NSRect)rectOfRow:(NSInteger)row {
    NSInteger count = [self numberOfRows];
    if (row < 0 || row >= count)
        return NSZeroRect;

    [self _ensureRowOrigins];
    CGFloat y = _rowOrigins[row];
    CGFloat h = _rowOrigins[row + 1] - y;
    CGFloat w = [self _displayWidthOfColumns];
    if (w < _bounds.size.width)
        w = _bounds.size.width;
    return NSMakeRect(0.0, y, w, h);
}

- (NSRect)rectOfColumn:(NSInteger)column {
    NSInteger colCount = (NSInteger)[_tableColumns count];
    if (column < 0 || column >= colCount) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"rectOfColumn: invalid index %ld (valid {0, %ld})", (long)column, (long)colCount];
    }

    NSTableColumn *target = [_tableColumns objectAtIndex:(NSUInteger)column];
    if ([target isHidden])
        return NSZeroRect;

    CGFloat x = 0.0;
    CGFloat rw = 0.0;
    [self _columnMetricsAtIndex:column rectX:&x rectWidth:&rw cellX:NULL cellWidth:NULL];

    NSInteger numberOfRows = [self numberOfRows];
    [self _ensureRowOrigins];
    CGFloat totalH = (numberOfRows > 0 && _rowOrigins != NULL) ? _rowOrigins[numberOfRows] : 0.0;
    CGFloat superH = ([self superview] != nil) ? [[self superview] bounds].size.height : 0.0;
    totalH = MAX(totalH, superH);

    return NSMakeRect(x, 0.0, rw, totalH);
}

- (NSRange)rowsInRect:(NSRect)rect {
    NSInteger numberOfRows = [self numberOfRows];
    if (numberOfRows <= 0)
        return NSMakeRange(0, 0);

    [self _ensureRowOrigins];

    CGFloat minY = rect.origin.y;
    CGFloat maxY = rect.origin.y + rect.size.height;
    if (maxY < 0.0 || minY >= _rowOrigins[numberOfRows])
        return NSMakeRange(0, 0);

    NSInteger firstRow = [self _binarySearchRowForY:minY count:numberOfRows];
    if (firstRow >= numberOfRows)
        return NSMakeRange(0, 0);

    NSInteger lastRow;
    if (rect.size.height <= 0.0) {
        lastRow = firstRow;
    } else {
        /* Find last row whose origin.y < maxY */
        NSInteger lo = firstRow;
        NSInteger hi = numberOfRows - 1;
        while (lo < hi) {
            NSInteger mid = lo + ((hi - lo + 1) >> 1);
            if (_rowOrigins[mid] < maxY) {
                lo = mid;
            } else {
                hi = mid - 1;
            }
        }
        lastRow = lo;
    }

    return NSMakeRange((NSUInteger)firstRow, (NSUInteger)(lastRow - firstRow + 1));
}

- (NSRange)columnsInRect:(NSRect)rect {
    NSInteger numberOfColumns = [self numberOfColumns];
    if (numberOfColumns <= 0)
        return NSMakeRange(0, 0);

    NSInteger first = -1;
    NSInteger last = -1;
    CGFloat maxX = rect.origin.x + rect.size.width;

    for (NSInteger i = 0; i < numberOfColumns; i++) {
        NSTableColumn *col = [_tableColumns objectAtIndex:(NSUInteger)i];
        if ([col isHidden])
            continue;
        CGFloat x = 0.0;
        CGFloat colW = 0.0;
        [self _columnMetricsAtIndex:i rectX:&x rectWidth:&colW cellX:NULL cellWidth:NULL];
        if (x + colW > rect.origin.x && x <= maxX) {
            if (first < 0) first = i;
            last = i;
        }
        if (x + colW > maxX && first >= 0)
            break;
    }

    if (first < 0)
        return NSMakeRange(0, 0);
    return NSMakeRange((NSUInteger)first, (NSUInteger)(last - first + 1));
}

- (NSInteger)rowAtPoint:(NSPoint)point {
    NSInteger numberOfRows = [self numberOfRows];
    if (numberOfRows <= 0 || point.y < 0.0)
        return -1;
    [self _ensureRowOrigins];
    if (point.y >= _rowOrigins[numberOfRows])
        return -1;
    NSInteger row = [self _binarySearchRowForY:point.y count:numberOfRows];
    return (row >= 0 && row < numberOfRows) ? row : -1;
}

- (NSInteger)columnAtPoint:(NSPoint)point {
    if (point.x < 0.0)
        return -1;
    NSInteger numberOfColumns = [self numberOfColumns];
    for (NSInteger i = 0; i < numberOfColumns; i++) {
        NSTableColumn *col = [_tableColumns objectAtIndex:(NSUInteger)i];
        if ([col isHidden])
            continue;
        CGFloat x = 0.0;
        CGFloat colW = 0.0;
        [self _columnMetricsAtIndex:i rectX:&x rectWidth:&colW cellX:NULL cellWidth:NULL];
        if (point.x >= x && point.x < x + colW)
            return i;
    }
    return -1;
}

- (NSRect)frameOfCellAtColumn:(NSInteger)column row:(NSInteger)row {
    NSInteger numCols = [self numberOfColumns];
    NSInteger numRows = [self numberOfRows];
    if (column < 0 || column >= numCols || row < 0 || row >= numRows)
        return NSZeroRect;

    NSTableColumn *target = [_tableColumns objectAtIndex:(NSUInteger)column];
    if ([target isHidden])
        return NSZeroRect;

    [self _ensureRowOrigins];

    CGFloat cx = 0.0;
    CGFloat cw = 0.0;
    [self _columnMetricsAtIndex:column rectX:NULL rectWidth:NULL cellX:&cx cellWidth:&cw];

    CGFloat y = _rowOrigins[row];
    CGFloat h = _rowOrigins[row + 1] - y;
    return NSMakeRect(cx, y, cw, h);
}

#pragma mark - Setters

- (void)setTarget:(id)target {
    _target = target;
}

- (void)setAction:(SEL)action {
    _action = action;
}

- (void)setDoubleAction:(SEL)action {
    _doubleAction = action;
}

- (void)setDataSource:(id)dataSource {
    _dataSource = dataSource;
    [self tile];
}

- (void)setDelegate:(id)delegate {
    struct {
        NSString *name;
        SEL selector;
    } notes[] = {
        { NSTableViewSelectionDidChangeNotification, @selector(tableViewSelectionDidChange:) },
        { NSTableViewColumnDidMoveNotification, @selector(tableViewColumnDidMove:) },
        { NSTableViewColumnDidResizeNotification, @selector(tableViewColumnDidResize:) },
        { NSTableViewSelectionIsChangingNotification, @selector(tableViewSelectionIsChanging:) },
        { nil, NULL }
    };

    if (_delegate != nil) {
        for (int i = 0; notes[i].name != nil; ++i)
            [[NSNotificationCenter defaultCenter] removeObserver:_delegate name:notes[i].name object:self];
    }

    _delegate = delegate;

    for (int i = 0; notes[i].name != nil; ++i) {
        if ([_delegate respondsToSelector:notes[i].selector])
            [[NSNotificationCenter defaultCenter] addObserver:_delegate
                                                     selector:notes[i].selector
                                                         name:notes[i].name
                                                       object:self];
    }
}

- (void)setHeaderView:(NSTableHeaderView *)headerView {
    [headerView retain];
    [_headerView release];
    _headerView = headerView;
    [_headerView setTableView:self];
    [[self enclosingScrollView] tile];
}

- (void)setCornerView:(NSView *)view {
    [view retain];
    [_cornerView release];
    _cornerView = view;
    [[self enclosingScrollView] tile];
}

- (void)setRowHeight:(CGFloat)height {
    if (height > 0.0)
        _standardRowHeight = height;
    else
        _standardRowHeight = 0.0;

    for (NSInteger i = 0; i < _rowHeightsCount; i++)
        _rowHeights[i] = _standardRowHeight;
    _rowOriginsValid = NO;

    [self tile];
}

- (void)setIntercellSpacing:(NSSize)size {
    _intercellSpacing = size;
    _rowOriginsValid = NO;
    [self setNeedsDisplay:YES];
}

- (void)setBackgroundColor:(NSColor *)color {
    color = [color retain];
    [_backgroundColor release];
    _backgroundColor = color;
    [self setNeedsDisplay:YES];
}

- (void)setGridColor:(NSColor *)color {
    color = [color retain];
    [_gridColor release];
    _gridColor = color;
    [self setNeedsDisplay:YES];
}

- (void)setAutosaveName:(NSString *)name {
    objc_setAssociatedObject(self,&_edenTableViewAutosaveNameKey,name!=nil ? [name copy] : nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    if([self autosaveTableColumns])
        EdenTableViewRestoreAutosave(self);
}

- (void)setDrawsGrid:(BOOL)flag {
    if (flag)
        _gridStyleMask = NSTableViewSolidVerticalGridLineMask | NSTableViewSolidHorizontalGridLineMask;
    else
        _gridStyleMask = NSTableViewGridNone;
    [self setNeedsDisplay:YES];
}

- (void)setAllowsColumnReordering:(BOOL)flag {
    _allowsColumnReordering = flag;
}

- (void)setAllowsColumnResizing:(BOOL)flag {
    _allowsColumnResizing = flag;
}

- (void)setAutoresizesAllColumnsToFit:(BOOL)flag {
    _autoresizesAllColumnsToFit = flag;
    [self setColumnAutoresizingStyle:flag ? NSTableViewUniformColumnAutoresizingStyle
                                          : NSTableViewLastColumnOnlyAutoresizingStyle];
}

- (void)setAllowsMultipleSelection:(BOOL)flag {
    _allowsMultipleSelection = flag;
}

- (void)setAllowsEmptySelection:(BOOL)flag {
    _allowsEmptySelection = flag;
}

- (void)setAllowsColumnSelection:(BOOL)flag {
    _allowsColumnSelection = flag;
}

- (void)setAutosaveTableColumns:(BOOL)flag {
    objc_setAssociatedObject(self,&_edenTableViewAutosaveColumnsKey,[NSNumber numberWithBool:flag],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    if(flag){
        EdenTableViewRestoreAutosave(self);
        EdenTableViewSaveAutosave(self);
    }
}

- (void)setUsesAlternatingRowBackgroundColors:(BOOL)flag {
    _alternatingRowBackground = flag;
    if ([self _isViewBased])
        [self _updateRowViewStates];
    [self setNeedsDisplay:YES];
}

- (void)setGridStyleMask:(NSUInteger)gridStyle {
    _gridStyleMask = gridStyle;
    if ([self _isViewBased])
        [self _updateRowViewStates];
    [self setNeedsDisplay:YES];
}

- (void)setSelectionHighlightStyle:(NSTableViewSelectionHighlightStyle)value {
    _selectionHighlightStyle = value;
    if ([self _isViewBased])
        [self _updateRowViewStates];
    [self setNeedsDisplay:YES];
}

- (void)addTableColumn:(NSTableColumn *)column {
    [_tableColumns addObject:column];
    [column setTableView:self];
    [self reloadData];
    [_headerView setNeedsDisplay:YES];
}

- (void)removeTableColumn:(NSTableColumn *)column {
    [column setTableView:nil];
    [_tableColumns removeObject:column];
    [self reloadData];
    [_headerView setNeedsDisplay:YES];
}

- (void)moveColumn:(NSInteger)columnIndex toColumn:(NSInteger)newIndex {
    if (columnIndex < 0 || columnIndex >= (NSInteger)[_tableColumns count] ||
        newIndex < 0 || newIndex >= (NSInteger)[_tableColumns count] ||
        columnIndex == newIndex)
        return;
    NSTableColumn *col = [[_tableColumns objectAtIndex:(NSUInteger)columnIndex] retain];
    [_tableColumns removeObjectAtIndex:(NSUInteger)columnIndex];
    [_tableColumns insertObject:col atIndex:(NSUInteger)newIndex];
    [col release];
    [[NSNotificationCenter defaultCenter] postNotificationName:NSTableViewColumnDidMoveNotification
                                                        object:self
                                                      userInfo:[NSDictionary dictionaryWithObjectsAndKeys:
                                                                [NSNumber numberWithInteger:columnIndex], @"NSOldColumn",
                                                                [NSNumber numberWithInteger:newIndex], @"NSNewColumn",
                                                                nil]];
    [self reloadData];
    [_headerView setNeedsDisplay:YES];
    EdenTableViewSaveAutosave(self);
}

#pragma mark - Modern View-Based NSTableView Support

- (BOOL)_isViewBased {
    return (_delegate != nil &&
            [_delegate respondsToSelector:@selector(tableView:viewForTableColumn:row:)]);
}

- (BOOL)_isGroupRow:(NSInteger)row {
    if (_delegate != nil && [_delegate respondsToSelector:@selector(tableView:isGroupRow:)]) {
        return [_delegate tableView:self isGroupRow:row];
    }
    return NO;
}

- (void)registerNib:(NSNib *)nib forIdentifier:(NSUserInterfaceItemIdentifier)identifier {
    if (identifier == nil)
        return;
    if (nib == nil) {
        [_registeredNibs removeObjectForKey:identifier];
    } else {
        [_registeredNibs setObject:nib forKey:identifier];
    }
}

- (NSDictionary *)registeredNibsByIdentifier {
    return [[_registeredNibs copy] autorelease];
}

- (id)makeViewWithIdentifier:(NSUserInterfaceItemIdentifier)identifier owner:(id)owner {
    if (identifier == nil)
        return nil;

    NSMutableArray *pool = [_reusePool objectForKey:identifier];
    if (pool != nil && [pool count] > 0) {
        NSView *recycled = [[pool lastObject] retain];
        [pool removeLastObject];
        [recycled prepareForReuse];
        return [recycled autorelease];
    }

    NSNib *nib = [_registeredNibs objectForKey:identifier];
    if (nib != nil) {
        NSArray *topLevel = nil;
        if ([nib respondsToSelector:@selector(instantiateWithOwner:topLevelObjects:)]) {
            [nib instantiateWithOwner:owner topLevelObjects:&topLevel];
        } else if ([nib respondsToSelector:@selector(instantiateNibWithOwner:topLevelObjects:)]) {
            [nib instantiateNibWithOwner:owner topLevelObjects:&topLevel];
        }
        for (id obj in topLevel) {
            if ([obj isKindOfClass:[NSView class]]) {
                NSView *view = (NSView *)obj;
                if ([view identifier] == nil)
                    [view setIdentifier:identifier];
                return [[view retain] autorelease];
            }
        }
    }

    return nil;
}

- (void)_enqueueCellViewForReuse:(NSView *)view {
    if (view == nil)
        return;
    NSUserInterfaceItemIdentifier ident = [view identifier];
    [view removeFromSuperview];
    if (ident == nil || [ident length] == 0)
        return;
    NSMutableArray *pool = [_reusePool objectForKey:ident];
    if (pool == nil) {
        pool = [NSMutableArray array];
        [_reusePool setObject:pool forKey:ident];
    }
    if ([pool count] < kEdenMaxReusePoolPerIdentifier) {
        [pool addObject:view];
    }
}

- (void)_recycleRowView:(NSTableRowView *)rowView forRow:(NSInteger)row {
    if (rowView == nil)
        return;

    NSArray *colViews = [[rowView _columnViews] copy];
    for (id obj in colViews) {
        if ([obj isKindOfClass:[NSView class]]) {
            [self _enqueueCellViewForReuse:(NSView *)obj];
        }
    }
    [colViews release];

    /* Also remove any extra subviews (such as outline disclosure buttons). */
    NSArray *remaining = [[rowView subviews] copy];
    for (NSView *sub in remaining) {
        [sub removeFromSuperview];
    }
    [remaining release];

    [rowView removeFromSuperview];

    if (_delegate != nil && [_delegate respondsToSelector:@selector(tableView:didRemoveRowView:forRow:)]) {
        [_delegate tableView:self didRemoveRowView:rowView forRow:row];
    }

    [rowView prepareForReuse];
    if ([_rowViewReusePool count] < kEdenMaxRowViewReusePool) {
        [_rowViewReusePool addObject:rowView];
    }
}

- (void)_recycleAllRowViews {
    NSArray *keys = [[_visibleRowViews allKeys] copy];
    for (NSNumber *rowKey in keys) {
        NSTableRowView *rv = [[_visibleRowViews objectForKey:rowKey] retain];
        [_visibleRowViews removeObjectForKey:rowKey];
        [self _recycleRowView:rv forRow:[rowKey integerValue]];
        [rv release];
    }
    [keys release];

    if (_floatingGroupRowView != nil) {
        [_floatingGroupRowView setFloating:NO];
        [_floatingGroupRowView release];
        _floatingGroupRowView = nil;
        _floatingGroupRowIndex = -1;
    }
}

- (NSTableRowView *)_makeRowViewForRow:(NSInteger)row {
    NSTableRowView *rv = nil;
    if (_delegate != nil && [_delegate respondsToSelector:@selector(tableView:rowViewForRow:)]) {
        rv = [_delegate tableView:self rowViewForRow:row];
    }
    if (rv == nil) {
        if ([_rowViewReusePool count] > 0) {
            rv = [[[_rowViewReusePool lastObject] retain] autorelease];
            [_rowViewReusePool removeLastObject];
            [rv prepareForReuse];
        } else {
            rv = [[[NSTableRowView alloc] initWithFrame:[self rectOfRow:row]] autorelease];
        }
    }
    return rv;
}

- (NSView *)_makeCellViewForColumn:(NSTableColumn *)column row:(NSInteger)row {
    if (_delegate != nil && [_delegate respondsToSelector:@selector(tableView:viewForTableColumn:row:)]) {
        return [_delegate tableView:self viewForTableColumn:column row:row];
    }
    return nil;
}

- (void)_configureCellView:(NSView *)cellView inRowView:(NSTableRowView *)rowView forColumn:(NSInteger)colIndex row:(NSInteger)row {
    if (cellView == nil || colIndex < 0 || (NSUInteger)colIndex >= [_tableColumns count])
        return;
    if ([cellView isKindOfClass:[NSTableCellView class]]) {
        NSTableColumn *column = [_tableColumns objectAtIndex:(NSUInteger)colIndex];
        NSTableCellView *tableCellView = (NSTableCellView *)cellView;
        [tableCellView setObjectValue:[self dataSourceObjectValueForTableColumn:column row:row]];
        [tableCellView setRowSizeStyle:_rowSizeStyle];
        BOOL selected = [self isRowSelected:row];
        [tableCellView setBackgroundStyle:(selected && [self _isSelectionEmphasized]) ? NSBackgroundStyleEmphasized : NSBackgroundStyleNormal];
    }
    if (rowView != nil)
        [cellView setHidden:[rowView isHidden]];
}

- (NSColor *)_backgroundColorForRow:(NSInteger)row {
    if (_alternatingRowBackground) {
        NSAppearance *app = [self effectiveAppearance];
        BOOL isDark = (app != nil && [app _harmonyAppearanceCode] == 1);
        if ((row & 1) == 0) {
            return (_backgroundColor != nil) ? _backgroundColor : [NSColor controlBackgroundColor];
        }
        /* Refined Harmony alternating row tint — calm sunlit alabaster / forest-basalt step. */
        if (isDark) {
            return [NSColor colorWithSRGBRed:1.0 green:1.0 blue:1.0 alpha:0.032];
        }
        return [NSColor colorWithSRGBRed:0.12 green:0.14 blue:0.13 alpha:0.032];
    }
    return (_backgroundColor != nil) ? _backgroundColor : [NSColor controlBackgroundColor];
}

- (void)_applyStyleStateToRowView:(NSTableRowView *)rowView row:(NSInteger)row {
    BOOL groupRow = [self _isGroupRow:row];
    BOOL sel = [self isRowSelected:row];
    BOOL emp = [self _isSelectionEmphasized];
    [rowView setGroupRowStyle:groupRow];
    [rowView setSelected:sel];
    [rowView setEmphasized:emp];
    [rowView setPreviousRowSelected:(row > 0 && [self isRowSelected:row - 1])];
    [rowView setNextRowSelected:(row + 1 < [self numberOfRows] && [self isRowSelected:row + 1])];
    [rowView setSelectionHighlightStyle:_selectionHighlightStyle];
    [rowView setBackgroundColor:[self _backgroundColorForRow:row]];
    [rowView _setDrawsHorizontalSeparator:((_gridStyleMask & NSTableViewSolidHorizontalGridLineMask) != 0)];
    [rowView _setRowIndex:row];
}

- (void)_updateRowViewStates {
    for (NSNumber *rowKey in _visibleRowViews) {
        NSTableRowView *rv = [_visibleRowViews objectForKey:rowKey];
        [self _applyStyleStateToRowView:rv row:[rowKey integerValue]];
    }
}

- (NSTableRowView *)_materializeRowViewForRow:(NSInteger)row {
    NSInteger numRows = [self numberOfRows];
    if (row < 0 || row >= numRows)
        return nil;

    NSNumber *key = [NSNumber numberWithInteger:row];
    NSTableRowView *existing = [_visibleRowViews objectForKey:key];
    if (existing != nil)
        return existing;

    NSRect rowRect = [self rectOfRow:row];
    NSTableRowView *rowView = [self _makeRowViewForRow:row];
    [rowView setFrame:rowRect];
    [self _applyStyleStateToRowView:rowView row:row];

    BOOL groupRow = [rowView isGroupRowStyle];
    BOOL insetPill = [self _usesInsetPillSelection];
    NSInteger colCount = (NSInteger)[_tableColumns count];
    NSMutableArray *colViews = [NSMutableArray arrayWithCapacity:(NSUInteger)MAX(colCount, 1)];

    if (groupRow) {
        NSView *groupCell = [self _makeCellViewForColumn:nil row:row];
        if (groupCell == nil && colCount > 0) {
            groupCell = [self _makeCellViewForColumn:[_tableColumns objectAtIndex:0] row:row];
        }
        if (groupCell != nil) {
            CGFloat padX = insetPill ? 12.0 : 8.0;
            [groupCell setFrame:NSMakeRect(padX, 0.0, MAX(0.0, rowRect.size.width - 2.0 * padX), rowRect.size.height)];
            [rowView addSubview:groupCell];
            [colViews addObject:groupCell];
        }
    } else {
        for (NSInteger col = 0; col < colCount; col++) {
            NSTableColumn *tableColumn = [_tableColumns objectAtIndex:(NSUInteger)col];
            if ([tableColumn isHidden]) {
                [colViews addObject:[NSNull null]];
                continue;
            }
            NSView *cellView = [self _makeCellViewForColumn:tableColumn row:row];
            if (cellView != nil) {
                CGFloat cx = 0.0;
                CGFloat cw = 0.0;
                [self _columnMetricsAtIndex:col rectX:NULL rectWidth:NULL cellX:&cx cellWidth:&cw];
                [cellView setFrame:NSMakeRect(cx, 0.0, MAX(0.0, cw), rowRect.size.height)];
                [rowView addSubview:cellView];
                [self _configureCellView:cellView inRowView:rowView forColumn:col row:row];
                [colViews addObject:cellView];
            } else {
                [colViews addObject:[NSNull null]];
            }
        }
    }

    [rowView _setColumnViews:colViews];
    [self addSubview:rowView];
    [_visibleRowViews setObject:rowView forKey:key];

    /* Automatic row height solving against column widths */
    if (_usesAutomaticRowHeights && !groupRow) {
        CGFloat fittedH = _standardRowHeight;
        for (id obj in colViews) {
            if ([obj isKindOfClass:[NSView class]]) {
                NSView *cv = (NSView *)obj;
                if ([cv respondsToSelector:@selector(layoutSubtreeIfNeeded)]) {
                    [cv layoutSubtreeIfNeeded];
                }
                NSSize fs = [cv fittingSize];
                if (fs.height > fittedH) {
                    fittedH = ceil(fs.height);
                }
            }
        }
        if (fabs(fittedH - rowHeightAtIndex(self, row)) > 0.5) {
            CGFloat oldH = rowHeightAtIndex(self, row);
            CGFloat delta = fittedH - oldH;
            [self _ensureRowHeightStorageForCount:numRows];
            _rowHeights[row] = fittedH;
            _rowOriginsValid = NO;
            [self _ensureRowOrigins];

            NSRect updatedRowRect = [self rectOfRow:row];
            [rowView setFrame:updatedRowRect];
            for (NSView *sub in [rowView subviews]) {
                NSRect sf = [sub frame];
                sf.size.height = updatedRowRect.size.height;
                [sub setFrame:sf];
            }

            /* Preserve scroll position if row is above current visible top to prevent scroll-jump. */
            if (_observedClipView != nil) {
                NSRect clipBounds = [_observedClipView bounds];
                if (updatedRowRect.origin.y < clipBounds.origin.y) {
                    clipBounds.origin.y += delta;
                    [_observedClipView setBoundsOrigin:clipBounds.origin];
                }
            }
        }
    }

    if (_delegate != nil && [_delegate respondsToSelector:@selector(tableView:didAddRowView:forRow:)]) {
        [_delegate tableView:self didAddRowView:rowView forRow:row];
    }

    return rowView;
}

- (void)_updateFloatingGroupRowForVisibleRect:(NSRect)visRect visibleRange:(NSRange)visRange {
    if (!_floatsGroupRows || ![self _isViewBased] || [self numberOfRows] <= 0) {
        if (_floatingGroupRowView != nil) {
            [_floatingGroupRowView setFloating:NO];
            [_floatingGroupRowView release];
            _floatingGroupRowView = nil;
            _floatingGroupRowIndex = -1;
        }
        return;
    }

    if (visRect.origin.y <= 0.0) {
        if (_floatingGroupRowView != nil) {
            [_floatingGroupRowView setFloating:NO];
            NSRect natural = [self rectOfRow:_floatingGroupRowIndex];
            [_floatingGroupRowView setFrame:natural];
            [_floatingGroupRowView release];
            _floatingGroupRowView = nil;
            _floatingGroupRowIndex = -1;
        }
        return;
    }

    /* Find highest group row at or above visRange.location */
    NSInteger topRow = (NSInteger)visRange.location;
    NSInteger groupRow = -1;
    for (NSInteger r = topRow; r >= 0; r--) {
        if ([self _isGroupRow:r]) {
            groupRow = r;
            break;
        }
    }

    if (groupRow < 0) {
        if (_floatingGroupRowView != nil) {
            [_floatingGroupRowView setFloating:NO];
            [_floatingGroupRowView release];
            _floatingGroupRowView = nil;
            _floatingGroupRowIndex = -1;
        }
        return;
    }

    /* Find next group row below groupRow to clamp push-up transition */
    NSInteger numRows = [self numberOfRows];
    CGFloat pinnedY = visRect.origin.y;
    NSRect groupNatural = [self rectOfRow:groupRow];
    for (NSInteger r = groupRow + 1; r < numRows && r <= (NSInteger)NSMaxRange(visRange) + 1; r++) {
        if ([self _isGroupRow:r]) {
            NSRect nextRect = [self rectOfRow:r];
            if (nextRect.origin.y < pinnedY + groupNatural.size.height) {
                pinnedY = nextRect.origin.y - groupNatural.size.height;
            }
            break;
        }
    }

    if (_floatingGroupRowIndex != groupRow && _floatingGroupRowView != nil) {
        [_floatingGroupRowView setFloating:NO];
        NSRect oldNatural = [self rectOfRow:_floatingGroupRowIndex];
        [_floatingGroupRowView setFrame:oldNatural];
        [_floatingGroupRowView release];
        _floatingGroupRowView = nil;
        _floatingGroupRowIndex = -1;
    }

    NSTableRowView *rv = [self _materializeRowViewForRow:groupRow];
    if (rv != nil) {
        _floatingGroupRowView = [rv retain];
        _floatingGroupRowIndex = groupRow;
        [rv setFloating:YES];
        NSRect f = groupNatural;
        f.origin.y = pinnedY;
        [rv setFrame:f];
        /* Bring floating group row to front of subview stack */
        [rv retain];
        [rv removeFromSuperviewWithoutNeedingDisplay];
        [self addSubview:rv];
        [rv release];
    }
}

- (void)_layoutColumnViewsInRowView:(NSTableRowView *)rowView row:(NSInteger)row {
    (void)row;
    if (rowView == nil)
        return;

    NSRect rowRect = [rowView frame];
    BOOL groupRow = [rowView isGroupRowStyle];
    BOOL insetPill = [self _usesInsetPillSelection];
    NSArray *colViews = [rowView _columnViews];

    if (groupRow) {
        if ([colViews count] > 0) {
            id obj = [colViews objectAtIndex:0];
            if ([obj isKindOfClass:[NSView class]]) {
                CGFloat padX = insetPill ? 12.0 : 8.0;
                NSRect f = NSMakeRect(padX, 0.0, MAX(0.0, rowRect.size.width - 2.0 * padX), rowRect.size.height);
                if (!NSEqualRects([(NSView *)obj frame], f)) {
                    [(NSView *)obj setFrame:f];
                }
            }
        }
        return;
    }

    NSTableColumn *outlineCol = nil;
    if ([self respondsToSelector:@selector(outlineTableColumn)]) {
        outlineCol = [(id)self outlineTableColumn];
    }

    NSInteger colCount = (NSInteger)[_tableColumns count];
    for (NSInteger col = 0; col < colCount; col++) {
        NSTableColumn *tableColumn = [_tableColumns objectAtIndex:(NSUInteger)col];
        if ([tableColumn isHidden])
            continue;
        if (col < (NSInteger)[colViews count]) {
            id obj = [colViews objectAtIndex:(NSUInteger)col];
            if ([obj isKindOfClass:[NSView class]]) {
                NSView *cellView = (NSView *)obj;
                CGFloat cx = 0.0;
                CGFloat cw = 0.0;
                [self _columnMetricsAtIndex:col rectX:NULL rectWidth:NULL cellX:&cx cellWidth:&cw];
                cw = MAX(0.0, cw);
                NSRect f;
                if (outlineCol != nil && tableColumn == outlineCol) {
                    /* Preserve NSOutlineView's disclosure/indentation origin.x. */
                    f = [cellView frame];
                    CGFloat rightEdge = cx + cw;
                    f.size.width = MAX(0.0, rightEdge - f.origin.x);
                    f.size.height = rowRect.size.height;
                } else {
                    f = NSMakeRect(cx, 0.0, cw, rowRect.size.height);
                }
                if (!NSEqualRects([cellView frame], f)) {
                    [cellView setFrame:f];
                }
            }
        }
    }
}

- (void)_layoutVisibleRowViews {
    if (![self _isViewBased] || _inLayoutVisibleRows)
        return;

    _inLayoutVisibleRows = YES;
    NSInteger numRows = [self numberOfRows];
    if (numRows <= 0) {
        [self _recycleAllRowViews];
        _inLayoutVisibleRows = NO;
        return;
    }

    [self _ensureRowOrigins];

    NSRect visRect = ([self superview] != nil) ? [self visibleRect] : [self bounds];
    if (NSIsEmptyRect(visRect))
        visRect = [self bounds];

    NSRange visRange = [self rowsInRect:visRect];
    NSInteger startRow = (visRange.length > 0) ? (NSInteger)visRange.location : 0;
    NSInteger endRow = (visRange.length > 0) ? (NSInteger)NSMaxRange(visRange) : 0;

    /* Bounded 1-row overscan above & below: guarantees live row views <= visibleRows + 4 (incl. floating header). */
    NSInteger activeStart = (startRow > 0) ? (startRow - 1) : 0;
    NSInteger activeEnd = MIN(numRows, endRow + 1);

    /* Determine floating group row index first so we don't thrash it during recycling. */
    NSInteger keepFloatingRow = -1;
    if (_floatsGroupRows && visRect.origin.y > 0.0 && visRange.length > 0) {
        for (NSInteger r = (NSInteger)visRange.location; r >= 0; r--) {
            if ([self _isGroupRow:r]) {
                keepFloatingRow = r;
                break;
            }
        }
    }

    /* 1. Recycle rows outside [activeStart, activeEnd) */
    NSArray *existingKeys = [[_visibleRowViews allKeys] copy];
    for (NSNumber *rowKey in existingKeys) {
        NSInteger r = [rowKey integerValue];
        if ((r < activeStart || r >= activeEnd) && r != keepFloatingRow) {
            NSTableRowView *rv = [[_visibleRowViews objectForKey:rowKey] retain];
            [_visibleRowViews removeObjectForKey:rowKey];
            if (rv == _floatingGroupRowView) {
                [_floatingGroupRowView release];
                _floatingGroupRowView = nil;
                _floatingGroupRowIndex = -1;
            }
            [self _recycleRowView:rv forRow:r];
            [rv release];
        }
    }
    [existingKeys release];

    /* 2. Materialize & position rows in [activeStart, activeEnd) */
    for (NSInteger r = activeStart; r < activeEnd; r++) {
        NSTableRowView *rv = [self _materializeRowViewForRow:r];
        if (rv != nil && r != keepFloatingRow) {
            NSRect expectedFrame = [self rectOfRow:r];
            if (!NSEqualRects([rv frame], expectedFrame)) {
                [rv setFrame:expectedFrame];
            }
            [self _layoutColumnViewsInRowView:rv row:r];
            [self _applyStyleStateToRowView:rv row:r];
        }
    }

    /* 3. Pin floating group row if applicable */
    [self _updateFloatingGroupRowForVisibleRect:visRect visibleRange:visRange];

    /* 4. Sync document height if automatic row heights adjusted total height */
    if (_usesAutomaticRowHeights && _rowOrigins != NULL) {
        CGFloat totalH = _rowOrigins[numRows];
        NSSize curSize = [self frame].size;
        if (fabs(curSize.height - totalH) > 0.5) {
            curSize.height = MAX(totalH, ([self superview] != nil) ? [[self superview] bounds].size.height : 0.0);
            [super setFrameSize:curSize];
        }
    }

    _inLayoutVisibleRows = NO;
}

- (void)_clipViewBoundsDidChange:(NSNotification *)note {
    (void)note;
    if ([self _isViewBased]) {
        [self _layoutVisibleRowViews];
    }
}

- (NSTableRowView *)rowViewAtRow:(NSInteger)row makeIfNecessary:(BOOL)makeIfNecessary {
    if (row < 0 || row >= [self numberOfRows])
        return nil;
    NSTableRowView *rv = [_visibleRowViews objectForKey:[NSNumber numberWithInteger:row]];
    if (rv == nil && makeIfNecessary && [self _isViewBased]) {
        rv = [self _materializeRowViewForRow:row];
    }
    return rv;
}

- (id)viewAtColumn:(NSInteger)column row:(NSInteger)row makeIfNecessary:(BOOL)makeIfNecessary {
    NSTableRowView *rv = [self rowViewAtRow:row makeIfNecessary:makeIfNecessary];
    if (rv == nil)
        return nil;
    return [rv viewAtColumn:column];
}

- (void)enumerateAvailableRowViewsUsingBlock:(void (^)(NSTableRowView *rowView, NSInteger row))handler {
    if (handler == nil)
        return;
    NSArray *sortedKeys = [[_visibleRowViews allKeys] sortedArrayUsingSelector:@selector(compare:)];
    for (NSNumber *rowKey in sortedKeys) {
        NSTableRowView *rv = [_visibleRowViews objectForKey:rowKey];
        if (rv != nil) {
            handler(rv, [rowKey integerValue]);
        }
    }
}

- (NSInteger)rowForView:(NSView *)view {
    NSView *cur = view;
    while (cur != nil && cur != self) {
        if ([cur isKindOfClass:[NSTableRowView class]] && [cur superview] == self) {
            return [(NSTableRowView *)cur _rowIndex];
        }
        cur = [cur superview];
    }
    return -1;
}

- (NSInteger)columnForView:(NSView *)view {
    NSInteger row = [self rowForView:view];
    if (row < 0)
        return -1;
    NSTableRowView *rv = [_visibleRowViews objectForKey:[NSNumber numberWithInteger:row]];
    if (rv == nil)
        return -1;
    NSArray *cols = [rv _columnViews];
    NSInteger count = (NSInteger)[cols count];
    for (NSInteger c = 0; c < count; c++) {
        id cv = [cols objectAtIndex:(NSUInteger)c];
        if ([cv isKindOfClass:[NSView class]]) {
            if (cv == view || [view isDescendantOf:(NSView *)cv])
                return c;
        }
    }
    return -1;
}

#pragma mark - Animated Batch Updates

- (void)beginUpdates {
    _updateNesting++;
}

- (void)endUpdates {
    if (_updateNesting > 0)
        _updateNesting--;
    if (_updateNesting == 0) {
        _numberOfRows = -1;
        if ([self _isViewBased]) {
            [self _recycleAllRowViews];
        }
        /* Keep _updateNesting == 1 across noteNumberOfRowsChanged so it does not double-layout. */
        _updateNesting = 1;
        [self noteNumberOfRowsChanged];
        _updateNesting = 0;
        if ([self _isViewBased]) {
            [self _layoutVisibleRowViews];
        }
        [self setNeedsDisplay:YES];
    }
}

- (void)insertRowsAtIndexes:(NSIndexSet *)indexes withAnimation:(NSTableViewAnimationOptions)animationOptions {
    (void)animationOptions;
    if (indexes == nil || [indexes count] == 0)
        return;

    /* Adjust selection indexes upward for inserted rows */
    if ([_selectedRowIndexes count] > 0) {
        NSMutableIndexSet *newSel = [NSMutableIndexSet indexSet];
        NSUInteger idx = [_selectedRowIndexes firstIndex];
        while (idx != NSNotFound) {
            NSUInteger shift = [indexes countOfIndexesInRange:NSMakeRange(0, idx + 1)];
            [newSel addIndex:idx + shift];
            idx = [_selectedRowIndexes indexGreaterThanIndex:idx];
        }
        [_selectedRowIndexes release];
        _selectedRowIndexes = [newSel copy];
    }

    _numberOfRows = -1;
    _rowOriginsValid = NO;

    if (_updateNesting == 0) {
        if ([self _isViewBased]) {
            [self _recycleAllRowViews];
        }
        [self noteNumberOfRowsChanged];
        [self setNeedsDisplay:YES];
    }
}

- (void)removeRowsAtIndexes:(NSIndexSet *)indexes withAnimation:(NSTableViewAnimationOptions)animationOptions {
    (void)animationOptions;
    if (indexes == nil || [indexes count] == 0)
        return;

    /* Adjust selection indexes downward and drop removed indices */
    if ([_selectedRowIndexes count] > 0) {
        NSMutableIndexSet *newSel = [NSMutableIndexSet indexSet];
        NSUInteger idx = [_selectedRowIndexes firstIndex];
        while (idx != NSNotFound) {
            if (![indexes containsIndex:idx]) {
                NSUInteger shift = [indexes countOfIndexesInRange:NSMakeRange(0, idx)];
                [newSel addIndex:idx - shift];
            }
            idx = [_selectedRowIndexes indexGreaterThanIndex:idx];
        }
        [_selectedRowIndexes release];
        _selectedRowIndexes = [newSel copy];
    }

    _numberOfRows = -1;
    _rowOriginsValid = NO;

    if (_updateNesting == 0) {
        if ([self _isViewBased]) {
            [self _recycleAllRowViews];
        }
        [self noteNumberOfRowsChanged];
        [self setNeedsDisplay:YES];
    }
}

- (void)moveRowAtIndex:(NSInteger)oldIndex toIndex:(NSInteger)newIndex {
    if (oldIndex == newIndex || oldIndex < 0 || newIndex < 0)
        return;

    if ([_selectedRowIndexes containsIndex:(NSUInteger)oldIndex]) {
        NSMutableIndexSet *newSel = [[_selectedRowIndexes mutableCopy] autorelease];
        [newSel removeIndex:(NSUInteger)oldIndex];
        [newSel addIndex:(NSUInteger)newIndex];
        [_selectedRowIndexes release];
        _selectedRowIndexes = [newSel copy];
    }

    _rowOriginsValid = NO;
    if (_updateNesting == 0) {
        if ([self _isViewBased]) {
            [self _recycleAllRowViews];
            [self _layoutVisibleRowViews];
        }
        [self setNeedsDisplay:YES];
    }
}

- (void)reloadDataForRowIndexes:(NSIndexSet *)rowIndexes columnIndexes:(NSIndexSet *)columnIndexes {
    (void)columnIndexes;
    if (rowIndexes == nil || [rowIndexes count] == 0)
        return;

    if ([self _isViewBased]) {
        BOOL touchedVisible = NO;
        NSArray *visKeys = [[_visibleRowViews allKeys] copy];
        for (NSNumber *key in visKeys) {
            NSInteger r = [key integerValue];
            if ([rowIndexes containsIndex:(NSUInteger)r]) {
                NSTableRowView *rv = [[_visibleRowViews objectForKey:key] retain];
                if (rv != nil) {
                    [_visibleRowViews removeObjectForKey:key];
                    [self _recycleRowView:rv forRow:r];
                    [rv release];
                    touchedVisible = YES;
                }
            }
        }
        [visKeys release];
        if (touchedVisible) {
            [self _layoutVisibleRowViews];
        }
    }
    [self setNeedsDisplay:YES];
}

#pragma mark - Editing & Selection

- (NSInteger)editedRow {
    return _editedRow;
}

- (NSInteger)editedColumn {
    return _editedColumn;
}

- (id)dataSourceObjectValueForTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row {
    if (_dataSource != nil &&
        [_dataSource respondsToSelector:@selector(tableView:objectValueForTableColumn:row:)]) {
        return [_dataSource tableView:self objectValueForTableColumn:tableColumn row:row];
    }

    id binder = [tableColumn _binderForBinding:@"value"];
    id vals = [[binder destination] valueForKeyPath:[binder valueForKey:@"keyPath"]];
    if (vals != nil) {
        return [vals objectAtIndex:(NSUInteger)row];
    }
    return nil;
}

- (NSRect)_adjustedFrame:(NSRect)frame forCell:(NSCell *)dataCell {
    frame.origin.y += floor(_intercellSpacing.height * 0.5);
    frame.size.height -= _intercellSpacing.height;
    if ([dataCell isKindOfClass:[NSTextFieldCell class]])
        frame.size.height--;
    else {
        frame.origin.x--;
        frame.origin.y--;
    }
    if (frame.origin.x < 0.0) frame.origin.x = 0.0;
    if (frame.origin.y < 0.0) frame.origin.y = 0.0;
    if (frame.size.width < 0.0) frame.size.width = 0.0;
    if (frame.size.height < 0.0) frame.size.height = 0.0;

    return frame;
}

- (void)editColumn:(NSInteger)column row:(NSInteger)row withEvent:(NSEvent *)event select:(BOOL)select {
    if (_editingCell)
        [self textDidEndEditing:nil];

    NSCell *editingCell;
    NSTableColumn *editingColumn = [_tableColumns objectAtIndex:(NSUInteger)column];
    NSInteger numberOfRows = [self numberOfRows];

    if (row < 0 || row >= numberOfRows)
        [NSException raise:NSInvalidArgumentException
                    format:@"invalid row in %@", NSStringFromSelector(_cmd)];

    if (![editingColumn isEditable])
        return;

    if ([self delegateShouldEditTableColumn:editingColumn row:row] == NO)
        return;

    if ([self dataSourceCanSetObjectValue] == NO && [[editingColumn _binderForBinding:@"value" create:NO] allowsEditingForRow:(int)row] == NO)
        [NSException raise:NSInternalInconsistencyException
                    format:@"data source does not respond to tableView:setObjectValue:forTableColumn:row: and binding is read-only"];

    editingCell = [[self preparedCellAtColumn:column row:row] copy];

    [_editingCell release];
    _editingCell = nil;
    _editedColumn = column;
    _editedRow = row;
    _editingFrame = _editingBorder = [self frameOfCellAtColumn:column row:row];
    _editingFrame = [self _adjustedFrame:_editingFrame forCell:editingCell];
    _editingBorder.origin.x--;
    _editingBorder.origin.y--;
    _editingBorder.size.width++;
    _editingBorder.size.height++;
    if ([editingCell isKindOfClass:[NSTextFieldCell class]]) {
        _editingCell = editingCell;

        [_editingCell setDrawsBackground:YES];
        [_editingCell setBackgroundColor:_backgroundColor];

        NSText *oldEditor = _currentEditor;
        [_currentEditor setDelegate:nil];
        NSText *editor = [[self window] fieldEditor:YES forObject:self];
        _currentEditor = [[_editingCell setUpFieldEditorAttributes:editor] retain];
        [_currentEditor setDelegate:self];
        [oldEditor release];

        if (select == YES)
            [_editingCell selectWithFrame:_editingFrame inView:self editor:_currentEditor delegate:self start:0 length:[[_editingCell stringValue] length]];
        else
            [_editingCell editWithFrame:_editingFrame inView:self editor:_currentEditor delegate:self event:event];

        [self setNeedsDisplay:YES];
    } else {
        [editingCell release];
    }
}

- (NSInteger)clickedRow {
    return _clickedRow;
}

- (NSInteger)clickedColumn {
    return _clickedColumn;
}

- (NSArray *)sortDescriptors {
    if (!_sortDescriptors)
        _sortDescriptors = [NSArray new];
    return [[_sortDescriptors retain] autorelease];
}

- (void)setSortDescriptors:(NSArray *)value {
    NSArray *oldDescriptors = _sortDescriptors ? [[_sortDescriptors copy] autorelease] : [NSArray array];
    NSArray *newDescriptors = value ? [value copy] : [[NSArray alloc] init];
    if ([oldDescriptors isEqualToArray:newDescriptors]) {
        [newDescriptors release];
        return;
    }
    [_sortDescriptors release];
    _sortDescriptors = newDescriptors;
    if ([_dataSource respondsToSelector:@selector(tableView:sortDescriptorsDidChange:)]) {
        [_dataSource tableView:self sortDescriptorsDidChange:oldDescriptors];
    }
}

- (NSIndexSet *)selectedRowIndexes {
    return _selectedRowIndexes;
}

- (void)_setSelectedRowIndexes:(NSIndexSet *)value {
    value = [value copy];
    [_selectedRowIndexes release];
    _selectedRowIndexes = value;

    if ([_selectedRowIndexes count] == 0 && !_allowsEmptySelection && [self numberOfRows] > 0) {
        [_selectedRowIndexes release];
        _selectedRowIndexes = [[NSIndexSet alloc] initWithIndex:0];
    }

    if ([_selectedRowIndexes count] > 0 && [_selectedColumns count] > 0) {
        [_selectedColumns removeAllObjects];
        [self setNeedsDisplay:YES];
        [_headerView setNeedsDisplay:YES];
    }

    if ([self _isViewBased]) {
        [self _updateRowViewStates];
    }

    [self noteSelectionDidChange];
}

- (void)selectRowIndexes:(NSIndexSet *)indexes byExtendingSelection:(BOOL)extend {
    NSIndexSet *newIndexes;
    NSInteger numberOfRows = [self numberOfRows];
    BOOL changed = NO;

    if ([indexes firstIndex] != NSNotFound &&
        ((NSInteger)[indexes lastIndex] >= numberOfRows))
        return;

    if ([_selectedColumns count]) {
        [_selectedColumns removeAllObjects];
        [self setNeedsDisplay:YES];
        [_headerView setNeedsDisplay:YES];
        changed = YES;
    }

    if (extend) {
        NSMutableIndexSet *mutableIndexes = [[NSMutableIndexSet alloc] initWithIndexSet:_selectedRowIndexes];
        [mutableIndexes addIndexes:indexes];
        newIndexes = [[[NSIndexSet alloc] initWithIndexSet:mutableIndexes] autorelease];
        [mutableIndexes release];
    } else {
        newIndexes = indexes;
    }

    if (![newIndexes isEqualToIndexSet:_selectedRowIndexes]) {
        changed = YES;
        if (_editedRow >= 0 && _editingCell != nil) {
            if ([_selectedRowIndexes containsIndex:(NSUInteger)_editedRow] != [newIndexes containsIndex:(NSUInteger)_editedRow])
                [self textDidEndEditing:nil];
        }
        [self setNeedsDisplay:YES];
    }

    if (changed)
        [self _setSelectedRowIndexes:newIndexes];
}

- (NSInteger)selectedRow {
    NSUInteger row = [_selectedRowIndexes firstIndex];
    if (row == NSNotFound)
        return -1;
    return (NSInteger)row;
}

- (NSInteger)selectedColumn {
    if ([_selectedColumns count] == 0)
        return -1;
    return (NSInteger)[_tableColumns indexOfObject:[_selectedColumns objectAtIndex:0]];
}

- (NSInteger)numberOfSelectedRows {
    return (NSInteger)[_selectedRowIndexes count];
}

- (NSInteger)numberOfSelectedColumns {
    return (NSInteger)[_selectedColumns count];
}

- (BOOL)isRowSelected:(NSInteger)row {
    if (row < 0)
        return NO;
    return [_selectedRowIndexes containsIndex:(NSUInteger)row];
}

- (BOOL)isColumnSelected:(NSInteger)col {
    if (col < 0 || col >= (NSInteger)[_tableColumns count])
        return NO;
    return [_selectedColumns containsObject:[_tableColumns objectAtIndex:(NSUInteger)col]];
}

- (NSEnumerator *)selectedColumnEnumerator {
    return [_selectedColumns objectEnumerator];
}

- (NSIndexSet *)selectedColumnIndexes {
    NSMutableIndexSet *result = [NSMutableIndexSet indexSet];
    NSUInteger count = [_selectedColumns count];
    for (NSUInteger i = 0; i < count; i++) {
        NSUInteger index = [_tableColumns indexOfObjectIdenticalTo:[_selectedColumns objectAtIndex:i]];
        if (index != NSNotFound)
            [result addIndex:index];
    }
    return result;
}

- (NSEnumerator *)selectedRowEnumerator {
    NSMutableArray *rows = [NSMutableArray array];
    NSUInteger idx = [_selectedRowIndexes firstIndex];
    while (idx != NSNotFound) {
        [rows addObject:[NSNumber numberWithUnsignedInteger:idx]];
        idx = [_selectedRowIndexes indexGreaterThanIndex:idx];
    }
    return [rows objectEnumerator];
}

- (void)selectRow:(NSInteger)row byExtendingSelection:(BOOL)extend {
    if (row < 0)
        return;
    if (extend && [self selectedRow] >= 0) {
        NSInteger startRow = [self selectedRow];
        NSInteger endRow = row;
        if (startRow > endRow) {
            endRow = startRow;
            startRow = row;
        }
        [self selectRowIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange((NSUInteger)startRow, (NSUInteger)(endRow - startRow + 1))]
          byExtendingSelection:NO];
    } else {
        [self selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)row] byExtendingSelection:NO];
    }
}

- (void)selectColumn:(NSInteger)column byExtendingSelection:(BOOL)extend {
    NSTableColumn *tableColumn = [_tableColumns objectAtIndex:(NSUInteger)column];

    [self selectRowIndexes:[NSIndexSet indexSet] byExtendingSelection:NO];

    if (extend == NO)
        [_selectedColumns removeAllObjects];

    if ([_selectedColumns containsObject:tableColumn] == NO) {
        if ([self delegateShouldSelectTableColumn:tableColumn] == YES)
            [_selectedColumns addObject:tableColumn];
    }

    [self noteSelectionDidChange];
    [self setNeedsDisplay:YES];
    [_headerView setNeedsDisplay:YES];
}

- (void)deselectRow:(NSInteger)row {
    if (row < 0)
        return;
    NSIndexSet *selectedRowIndexes = [self selectedRowIndexes];
    if ([selectedRowIndexes containsIndex:(NSUInteger)row]) {
        NSMutableIndexSet *newSelection = [[selectedRowIndexes mutableCopy] autorelease];
        [newSelection removeIndex:(NSUInteger)row];
        [self selectRowIndexes:newSelection byExtendingSelection:NO];
    }
}

- (void)deselectColumn:(NSInteger)column {
    NSTableColumn *col = [_tableColumns objectAtIndex:(NSUInteger)column];
    if ([_selectedColumns containsObject:col]) {
        [_selectedColumns removeObject:col];
        [self setNeedsDisplayInRect:[self rectOfColumn:column]];
        [_headerView setNeedsDisplay:YES];
    }
}

- (void)selectAll:(id)sender {
    (void)sender;
    NSInteger n = [self numberOfRows];
    if (n > 0)
        [self selectRowIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0, (NSUInteger)n)] byExtendingSelection:NO];
}

- (void)deselectAll:(id)sender {
    (void)sender;
    [self selectRowIndexes:[NSIndexSet indexSet] byExtendingSelection:NO];
    [_selectedColumns removeAllObjects];
}

- (void)scrollRowToVisible:(NSInteger)index {
    if (index < 0 || index >= [self numberOfRows])
        return;
    [self scrollRectToVisible:[self rectOfRow:index]];
    if ([self _isViewBased])
        [self _layoutVisibleRowViews];
}

- (void)scrollColumnToVisible:(NSInteger)index {
    if (index < 0 || index >= [self numberOfColumns])
        return;
    [self scrollRectToVisible:[self rectOfColumn:index]];
}

#pragma mark - Layout & Reload

- (void)noteHeightOfRowsWithIndexesChanged:(NSIndexSet *)indexSet {
    NSInteger numberOfRows = [self numberOfRows];
    if ([indexSet firstIndex] != NSNotFound &&
        (NSInteger)[indexSet lastIndex] >= numberOfRows) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Index set %@ out of range (valid are 0 to %ld).", indexSet, (long)numberOfRows];
    }

    [self _ensureRowHeightStorageForCount:numberOfRows];

    BOOL hasHeightDelegate = (_delegate != nil &&
                              [_delegate respondsToSelector:@selector(tableView:heightOfRow:)]);

    NSUInteger row = [indexSet firstIndex];
    while (row != NSNotFound) {
        if (hasHeightDelegate) {
            CGFloat h = [_delegate tableView:self heightOfRow:(NSInteger)row];
            _rowHeights[row] = (h > 0.0) ? h : _standardRowHeight;
        } else {
            _rowHeights[row] = _standardRowHeight;
        }
        row = [indexSet indexGreaterThanIndex:row];
    }
    _rowOriginsValid = NO;

    if ([self _isViewBased] && _updateNesting == 0) {
        [self _ensureRowOrigins];
        NSSize size = [self frame].size;
        CGFloat totalH = (numberOfRows > 0 && _rowOrigins != NULL) ? _rowOrigins[numberOfRows] : 0.0;
        CGFloat superH = ([self superview] != nil) ? [[self superview] bounds].size.height : 0.0;
        size.height = MAX(totalH, superH);
        [super setFrameSize:size];
        [self _layoutVisibleRowViews];
    }
}

- (void)noteNumberOfRowsChanged {
    NSSize size = [self frame].size;
    NSSize headerSize = [_headerView frame].size;

    _numberOfRows = -1;
    NSInteger numberOfRows = [self numberOfRows];

    [self _ensureRowHeightStorageForCount:numberOfRows];
    if (numberOfRows > 0) {
        BOOL hasHeightDelegate = (_delegate != nil &&
                                  [_delegate respondsToSelector:@selector(tableView:heightOfRow:)]);
        if (hasHeightDelegate) {
            for (NSInteger r = 0; r < numberOfRows; r++) {
                CGFloat h = [_delegate tableView:self heightOfRow:r];
                _rowHeights[r] = (h > 0.0) ? h : _standardRowHeight;
            }
        } else {
            for (NSInteger r = 0; r < numberOfRows; r++) {
                _rowHeights[r] = _standardRowHeight;
            }
        }
    }
    _rowOriginsValid = NO;
    [self _ensureRowOrigins];

    if (_editingCell != nil)
        [self textDidEndEditing:nil];

    CGFloat colW = [self _displayWidthOfColumns];
    CGFloat superW = ([self superview] != nil) ? [[self superview] bounds].size.width : 0.0;
    size.width = MAX(colW, superW);

    CGFloat totalH = (numberOfRows > 0 && _rowOrigins != NULL) ? _rowOrigins[numberOfRows] : 0.0;
    CGFloat superH = ([self superview] != nil) ? [[self superview] bounds].size.height : 0.0;
    size.height = MAX(totalH, superH);

    headerSize.width = size.width;

    [self setFrameSize:size];
    [_headerView setFrameSize:headerSize];

    if ([_selectedRowIndexes count] > 0) {
        NSMutableIndexSet *selection = [[_selectedRowIndexes mutableCopy] autorelease];
        if (numberOfRows == 0) {
            [selection removeAllIndexes];
        } else {
            NSUInteger lastIdx = [selection lastIndex];
            while (lastIdx != NSNotFound && (NSInteger)lastIdx >= numberOfRows) {
                [selection removeIndex:lastIdx];
                lastIdx = [selection lastIndex];
            }
        }
        if (![selection isEqualToIndexSet:_selectedRowIndexes])
            [self _setSelectedRowIndexes:selection];
    }

    if ([self _isViewBased] && _updateNesting == 0) {
        [self _layoutVisibleRowViews];
    }
}

- (void)reloadData {
    if ([self _isViewBased]) {
        [self _recycleAllRowViews];
    }
    [self noteNumberOfRowsChanged];
    if ([self _isViewBased]) {
        [self _layoutVisibleRowViews];
    }
    [self setNeedsDisplay:YES];
    [_headerView setNeedsDisplay:YES];
}

- (void)_resizeColumnsForContainerWidth:(CGFloat)containerW {
    NSTableViewColumnAutoresizingStyle style = [self columnAutoresizingStyle];
    if (style == NSTableViewNoColumnAutoresizing)
        return;

    NSMutableArray *visCols = [NSMutableArray arrayWithCapacity:[_tableColumns count]];
    CGFloat currentColsW = 0.0;
    for (NSTableColumn *c in _tableColumns) {
        if (![c isHidden]) {
            [visCols addObject:c];
            currentColsW += [c width];
        }
    }
    NSInteger visCount = (NSInteger)[visCols count];
    if (visCount == 0)
        return;

    CGFloat spacingTotal = [self _horizontalOverheadForVisibleColumnCount:visCount];
    CGFloat delta = containerW - spacingTotal - currentColsW;
    if (fabs(delta) < 0.001)
        return;

    if (style == NSTableViewLastColumnOnlyAutoresizingStyle) {
        NSTableColumn *c = [visCols objectAtIndex:(NSUInteger)(visCount - 1)];
        CGFloat minW = [c minWidth];
        CGFloat maxW = ([c maxWidth] >= minW) ? [c maxWidth] : CGFLOAT_MAX;
        CGFloat target = MAX(minW, MIN(maxW, [c width] + delta));
        [c setWidth:target];
    } else if (style == NSTableViewFirstColumnOnlyAutoresizingStyle) {
        NSTableColumn *c = [visCols objectAtIndex:0];
        CGFloat minW = [c minWidth];
        CGFloat maxW = ([c maxWidth] >= minW) ? [c maxWidth] : CGFLOAT_MAX;
        CGFloat target = MAX(minW, MIN(maxW, [c width] + delta));
        [c setWidth:target];
    } else if (style == NSTableViewSequentialColumnAutoresizingStyle) {
        CGFloat remaining = delta;
        for (NSInteger i = visCount - 1; i >= 0 && fabs(remaining) >= 0.001; i--) {
            NSTableColumn *c = [visCols objectAtIndex:(NSUInteger)i];
            CGFloat oldW = [c width];
            CGFloat minW = [c minWidth];
            CGFloat maxW = ([c maxWidth] >= minW) ? [c maxWidth] : CGFLOAT_MAX;
            CGFloat target = MAX(minW, MIN(maxW, oldW + remaining));
            [c setWidth:target];
            remaining -= (target - oldW);
        }
    } else if (style == NSTableViewReverseSequentialColumnAutoresizingStyle) {
        CGFloat remaining = delta;
        for (NSInteger i = 0; i < visCount && fabs(remaining) >= 0.001; i++) {
            NSTableColumn *c = [visCols objectAtIndex:(NSUInteger)i];
            CGFloat oldW = [c width];
            CGFloat minW = [c minWidth];
            CGFloat maxW = ([c maxWidth] >= minW) ? [c maxWidth] : CGFLOAT_MAX;
            CGFloat target = MAX(minW, MIN(maxW, oldW + remaining));
            [c setWidth:target];
            remaining -= (target - oldW);
        }
    } else if (style == NSTableViewUniformColumnAutoresizingStyle) {
        CGFloat remaining = delta;
        for (NSInteger pass = 0; pass < visCount && fabs(remaining) >= 0.001; pass++) {
            NSInteger activeCount = 0;
            for (NSInteger i = 0; i < visCount; i++) {
                NSTableColumn *c = [visCols objectAtIndex:(NSUInteger)i];
                CGFloat oldW = [c width];
                CGFloat minW = [c minWidth];
                CGFloat maxW = ([c maxWidth] >= minW) ? [c maxWidth] : CGFLOAT_MAX;
                if ((remaining > 0.0 && oldW < maxW - 0.001) ||
                    (remaining < 0.0 && oldW > minW + 0.001)) {
                    activeCount++;
                }
            }
            if (activeCount == 0)
                break;
            CGFloat share = remaining / (CGFloat)activeCount;
            CGFloat applied = 0.0;
            for (NSInteger i = 0; i < visCount; i++) {
                NSTableColumn *c = [visCols objectAtIndex:(NSUInteger)i];
                CGFloat oldW = [c width];
                CGFloat minW = [c minWidth];
                CGFloat maxW = ([c maxWidth] >= minW) ? [c maxWidth] : CGFLOAT_MAX;
                if ((remaining > 0.0 && oldW < maxW - 0.001) ||
                    (remaining < 0.0 && oldW > minW + 0.001)) {
                    CGFloat target = MAX(minW, MIN(maxW, oldW + share));
                    [c setWidth:target];
                    applied += (target - oldW);
                }
            }
            if (fabs(applied) < 0.0001)
                break;
            remaining -= applied;
        }
    }
}

- (void)tile {
    NSRect rect;

    [self noteNumberOfRowsChanged];
    rect = [_headerView frame];
    rect.size.width = [self frame].size.width;
    [_headerView setFrameSize:rect.size];

    [[self enclosingScrollView] setVerticalLineScroll:_standardRowHeight + _intercellSpacing.height];

    if ([self _isViewBased]) {
        [self _layoutVisibleRowViews];
    }
    [self setNeedsDisplay:YES];
    [_headerView setNeedsDisplay:YES];
}

- (void)sizeLastColumnToFit {
    NSClipView *clipView = (NSClipView *)[self superview];

    if ([clipView isKindOfClass:[NSClipView class]]) {
        NSSize size = [clipView bounds].size;
        NSInteger count = (NSInteger)[_tableColumns count];
        NSTableColumn *lastVisible = nil;
        CGFloat usedW = 0.0;
        NSInteger visibleCols = 0;

        for (NSInteger i = 0; i < count; ++i) {
            NSTableColumn *c = [_tableColumns objectAtIndex:(NSUInteger)i];
            if (![c isHidden]) {
                lastVisible = c;
                visibleCols++;
            }
        }
        if (lastVisible == nil)
            return;

        CGFloat lastWidth = size.width - [self _horizontalOverheadForVisibleColumnCount:visibleCols];
        for (NSInteger i = 0; i < count; ++i) {
            NSTableColumn *c = [_tableColumns objectAtIndex:(NSUInteger)i];
            if (![c isHidden] && c != lastVisible) {
                usedW += [c width];
            }
        }
        lastWidth -= usedW;

        CGFloat minW = [lastVisible minWidth];
        CGFloat maxW = ([lastVisible maxWidth] >= minW) ? [lastVisible maxWidth] : CGFLOAT_MAX;
        CGFloat clamped = MAX(minW, MIN(maxW, lastWidth));
        [lastVisible setWidth:clamped];

        if ([self _isViewBased]) {
            [self _layoutVisibleRowViews];
        }
        [self setNeedsDisplay:YES];
    }
}

- (void)layout {
    [super layout];
    if ([self _isViewBased]) {
        [self _layoutVisibleRowViews];
    }
}

#pragma mark - Drawing (Dual-Mode: View-Based + Legacy NSCell Fallback)

- (BOOL)_isSelectionEmphasized {
    NSWindow *win = [self window];
    if (win == nil)
        return YES;
    return ([win isKeyWindow] || [win isMainWindow]);
}

- (BOOL)_usesInsetPillSelection {
    NSTableViewStyle eff = [self effectiveStyle];
    return (eff == NSTableViewStyleInset || eff == NSTableViewStyleSourceList);
}

- (void)drawHighlightedSelectionForColumn:(NSInteger)column row:(NSInteger)row inRect:(NSRect)rect {
    (void)column;
    (void)row;
    NSColor *selColor = [self _isSelectionEmphasized]
        ? [NSColor selectedContentBackgroundColor]
        : [NSColor unemphasizedSelectedContentBackgroundColor];
    [selColor setFill];
    NSRectFill(rect);
}

- (void)highlightSelectionInClipRect:(NSRect)rect {
    if (_selectionHighlightStyle == NSTableViewSelectionHighlightStyleNone)
        return;

    NSInteger numberOfRows = [self numberOfRows];
    BOOL emphasized = [self _isSelectionEmphasized];
    NSColor *selColor = emphasized
        ? [NSColor selectedContentBackgroundColor]
        : [NSColor unemphasizedSelectedContentBackgroundColor];
    BOOL insetPill = [self _usesInsetPillSelection];

    if ([_selectedRowIndexes count] > 0) {
        NSRange visibleRows = [self rowsInRect:rect];
        NSInteger endRow = MIN(numberOfRows, (NSInteger)NSMaxRange(visibleRows));
        for (NSInteger row = (NSInteger)visibleRows.location; row < endRow; ++row) {
            if (![self isRowSelected:row])
                continue;
            if (row == _editedRow && _editedColumn >= 0)
                continue;
            NSRect rowRect = [self rectOfRow:row];
            if (rowRect.size.width < [self bounds].size.width)
                rowRect.size.width = [self bounds].size.width;
            if (insetPill) {
                NSRect pill = NSInsetRect(rowRect, 8.0, 1.5);
                if (pill.size.width > 4.0 && pill.size.height > 4.0) {
                    NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:6.0 yRadius:6.0];
                    [selColor setFill];
                    [path fill];
                }
            } else {
                [selColor setFill];
                NSRectFill(rowRect);
            }
        }
    }

    if ([_selectedColumns count] > 0) {
        for (NSInteger column = 0; column < (NSInteger)[_tableColumns count]; ++column) {
            if (![self isColumnSelected:column])
                continue;
            for (NSInteger row = 0; row < numberOfRows; ++row) {
                if (!(row == _editedRow && column == _editedColumn))
                    [self drawHighlightedSelectionForColumn:column row:row inRect:[self frameOfCellAtColumn:column row:row]];
            }
        }
    }
}

- (NSCell *)preparedCellAtColumn:(NSInteger)columnNumber row:(NSInteger)row {
    NSTableColumn *column = [_tableColumns objectAtIndex:(NSUInteger)columnNumber];
    NSCell *dataCell = [column dataCellForRow:row];

    [dataCell setControlView:self];
    id value = [self dataSourceObjectValueForTableColumn:column row:row];
    if ([dataCell isKindOfClass:[NSPopUpButtonCell class]]) {
        [(NSPopUpButtonCell *)dataCell selectItemAtIndex:[value intValue]];
    } else {
        [dataCell setObjectValue:value];
    }

    if ([dataCell respondsToSelector:@selector(setTextColor:)]) {
        if ([self isRowSelected:row] || [self isColumnSelected:columnNumber]) {
            [(NSTextFieldCell *)dataCell setDrawsBackground:NO];
            NSColor *selFg = [self _isSelectionEmphasized] ? [NSColor whiteColor] : [NSColor labelColor];
            [(NSTextFieldCell *)dataCell setTextColor:selFg];
        } else {
            [(NSTextFieldCell *)dataCell setTextColor:[NSColor labelColor]];
        }
    }

    [column prepareCell:dataCell inRow:row];

    if ([_delegate respondsToSelector:@selector(tableView:willDisplayCell:forTableColumn:row:)])
        [_delegate tableView:self willDisplayCell:dataCell forTableColumn:column row:row];

    return dataCell;
}

- (void)drawRow:(NSInteger)row clipRect:(NSRect)clipRect {
    NSRange visibleColumns = [self columnsInRect:clipRect];
    NSInteger drawThisColumn = (NSInteger)visibleColumns.location;
    NSInteger numberOfRows = [self numberOfRows];

    if (row < 0 || row >= numberOfRows)
        [NSException raise:NSInvalidArgumentException format:@"invalid row in drawRow:clipRect:"];

    for (; drawThisColumn < (NSInteger)NSMaxRange(visibleColumns); drawThisColumn++) {
        NSTableColumn *col = [_tableColumns objectAtIndex:(NSUInteger)drawThisColumn];
        if ([col isHidden])
            continue;

        if (row == _editedRow && drawThisColumn == _editedColumn && _editingCell != nil) {
            [_backgroundColor setFill];
            NSRectFill(_editingBorder);
            [_editingCell setControlView:self];
            [_editingCell drawWithFrame:_editingFrame inView:self];
            if ([_editingCell focusRingType] != NSFocusRingTypeNone) {
                [[NSColor keyboardFocusIndicatorColor] setStroke];
                NSFrameRectWithWidth(_editingBorder, 2.0);
            }
        } else {
            NSCell *dataCell = [self preparedCellAtColumn:drawThisColumn row:row];
            NSRect cellRect = [self _adjustedFrame:[self frameOfCellAtColumn:drawThisColumn row:row] forCell:dataCell];
            if ([dataCell isKindOfClass:[NSTextFieldCell class]]) {
                NSSize textSz = [[dataCell attributedStringValue] size];
                if (textSz.height > 0 && textSz.height < cellRect.size.height) {
                    cellRect.origin.y += floor((cellRect.size.height - textSz.height) * 0.5);
                    cellRect.size.height = textSz.height;
                }
            }
            [dataCell drawWithFrame:cellRect inView:self];
        }
    }
}

- (void)drawBackgroundInClipRect:(NSRect)clipRect {
    NSArray *rowColors = [NSColor alternatingContentBackgroundColors];
    NSUInteger colorCount = [rowColors count];

    if ([self _isViewBased] || colorCount == 0 || !_alternatingRowBackground) {
        NSColor *bg = (_backgroundColor != nil) ? _backgroundColor : [NSColor controlBackgroundColor];
        if ([self effectiveStyle] == NSTableViewStyleSourceList &&
            (_backgroundColor == nil || [_backgroundColor isEqual:[NSColor controlBackgroundColor]])) {
            NSHarmonyControlTheme ct;
            [NSAppearance _getHarmonyControlTheme:&ct forAppearance:[self effectiveAppearance]];
            bg = [NSColor colorWithSRGBRed:ct.sidebarBg[0] green:ct.sidebarBg[1]
                                      blue:ct.sidebarBg[2] alpha:ct.sidebarBg[3]];
        }
        if ([bg alphaComponent] > 0.001) {
            [bg setFill];
            NSRectFillUsingOperation(clipRect, NSCompositeSourceOver);
        }
    } else if (colorCount == 1) {
        [(NSColor *)[rowColors objectAtIndex:0] setFill];
        NSRectFill(clipRect);
    } else {
        NSRange rangeOfRows = [self rowsInRect:clipRect];
        NSInteger i = (NSInteger)rangeOfRows.location;
        NSInteger end = (NSInteger)NSMaxRange(rangeOfRows);
        NSRect rectToFill = clipRect;
        CGFloat heightFilled = clipRect.origin.y;

        for (; i < end; i++) {
            rectToFill = [self rectOfRow:i];
            [(NSColor *)[rowColors objectAtIndex:((NSUInteger)i % colorCount)] setFill];
            NSRectFill(rectToFill);
            heightFilled = rectToFill.origin.y + rectToFill.size.height;
        }
        if (_standardRowHeight > 0.0) {
            rectToFill.origin.x = clipRect.origin.x;
            rectToFill.size.width = clipRect.size.width;
            rectToFill.origin.y = heightFilled;
            rectToFill.size.height = _standardRowHeight + _intercellSpacing.height;
            CGFloat limitY = clipRect.origin.y + clipRect.size.height;
            while (heightFilled < limitY) {
                [(NSColor *)[rowColors objectAtIndex:((NSUInteger)i % colorCount)] setFill];
                NSRectFill(rectToFill);
                heightFilled += rectToFill.size.height;
                rectToFill.origin.y = heightFilled;
                i++;
            }
        }
    }
}

- (void)drawGridInClipRect:(NSRect)clipRect {
    NSBezierPath *line = [NSBezierPath bezierPath];
    [line setLineWidth:0.5];
    BOOL insetPill = [self _usesInsetPillSelection];
    CGFloat horizInset = insetPill ? 10.0 : 0.0;

    [[NSColor separatorColor] setStroke];

    if ((_gridStyleMask & NSTableViewSolidVerticalGridLineMask) == NSTableViewSolidVerticalGridLineMask) {
        NSRange rangeOfColumns = [self columnsInRect:clipRect];
        NSInteger n = (NSInteger)NSMaxRange(rangeOfColumns);
        for (NSInteger i = (NSInteger)rangeOfColumns.location; i < n; i++) {
            NSTableColumn *col = [_tableColumns objectAtIndex:(NSUInteger)i];
            if ([col isHidden]) continue;
            NSRect columnRect = [self rectOfColumn:i];
            CGFloat x = columnRect.origin.x + columnRect.size.width + ((i < n - 1) ? -0.5 : 0.5);
            CGFloat y = clipRect.origin.y;
            [line moveToPoint:NSMakePoint(x, y)];
            [line lineToPoint:NSMakePoint(x, y + clipRect.size.height)];
        }
    }

    if (![self _isViewBased] &&
        (_gridStyleMask & NSTableViewSolidHorizontalGridLineMask) == NSTableViewSolidHorizontalGridLineMask) {
        NSRange rangeOfRows = [self rowsInRect:clipRect];
        NSInteger n = (NSInteger)NSMaxRange(rangeOfRows);
        for (NSInteger i = (NSInteger)rangeOfRows.location; i < n; i++) {
            NSRect rowRect = [self rectOfRow:i];
            CGFloat x = clipRect.origin.x + horizInset;
            CGFloat y = rowRect.origin.y + rowRect.size.height - 0.5;
            [line moveToPoint:NSMakePoint(x, y)];
            [line lineToPoint:NSMakePoint(clipRect.origin.x + clipRect.size.width - horizInset, y)];
        }
    }

    [line stroke];
}

- (void)viewDidMoveToSuperview {
    [super viewDidMoveToSuperview];
    [self _stopObservingClipView];

    NSView *sv = [self superview];
    if ([sv isKindOfClass:[NSClipView class]]) {
        _observedClipView = (NSClipView *)sv;
        [_observedClipView setPostsBoundsChangedNotifications:YES];
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(_clipViewBoundsDidChange:)
                                                     name:NSViewBoundsDidChangeNotification
                                                   object:_observedClipView];
    }

    if (sv != nil) {
        CGFloat containerW = [sv bounds].size.width;
        if ([self _displayWidthOfColumns] > containerW + 0.5) {
            [self _resizeColumnsForContainerWidth:containerW];
        }
        [self tile];
    }
}

- (void)resizeWithOldSuperviewSize:(NSSize)oldSize {
    (void)oldSize;
    CGFloat containerW = ([self superview] != nil) ? [[self superview] bounds].size.width : [self frame].size.width;

    [self _resizeColumnsForContainerWidth:containerW];

    NSSize size = [self frame].size;
    CGFloat displayW = [self _displayWidthOfColumns];
    CGFloat targetW = MAX(containerW, displayW);
    if (fabs(size.width - targetW) > 0.5) {
        size.width = targetW;
        [self setFrameSize:size];
    }

    [self tile];
}

- (BOOL)isFlipped {
    return YES;
}

- (BOOL)delegateShouldSelectTableColumn:(NSTableColumn *)tableColumn {
    if ([_delegate respondsToSelector:@selector(tableView:shouldSelectTableColumn:)])
        return [_delegate tableView:self shouldSelectTableColumn:tableColumn];
    return YES;
}

- (BOOL)delegateShouldSelectRow:(NSInteger)row {
    if ([self _isGroupRow:row])
        return NO;
    if ([_delegate respondsToSelector:@selector(tableView:shouldSelectRow:)])
        return [_delegate tableView:self shouldSelectRow:row];
    return YES;
}

- (void)dataSourceSetObjectValue:(id)object forTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row {
    if ([_dataSource respondsToSelector:@selector(tableView:setObjectValue:forTableColumn:row:)])
        [_dataSource tableView:self setObjectValue:object forTableColumn:tableColumn row:row];
}

- (BOOL)abortEditing {
    [super abortEditing];
    [_editingCell release];
    _editingCell = nil;
    [self setNeedsDisplayInRect:NSInsetRect(_editingBorder, -1, -1)];
    _editingFrame = NSMakeRect(-1, -1, -1, -1);
    _editedRow = -1;
    _editedColumn = -1;
    return NO;
}

- (void)textDidEndEditing:(NSNotification *)note {
    NSTableColumn *editedColumn = [_tableColumns objectAtIndex:(NSUInteger)_editedColumn];
    NSInteger numberOfRows = [self numberOfRows];

    [_editingCell endEditing:_currentEditor];

    if (_editedRow >= 0 && _editedRow < numberOfRows) {
        if ([self dataSourceCanSetObjectValue]) {
            [self dataSourceSetObjectValue:[_editingCell objectValue] forTableColumn:editedColumn row:_editedRow];
        } else {
            [[editedColumn _binderForBinding:@"value" create:NO] applyFromCell:_editingCell inRow:(int)_editedRow];
        }
    }

    [self abortEditing];
    [_window makeFirstResponder:nil];
    _editedColumn = -1;
    _editedRow = -1;
    (void)note;
}

- (BOOL)delegateShouldEditTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row {
    if ([_delegate respondsToSelector:@selector(tableView:shouldEditTableColumn:row:)])
        return [_delegate tableView:self shouldEditTableColumn:tableColumn row:row];
    return YES;
}

- (void)updateCell:(NSCell *)sender {
    (void)sender;
    [self setNeedsDisplay:YES];
}

- (void)updateCellInside:(NSCell *)cell {
    (void)cell;
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)clipRect {
    NSInteger numberOfRows = [self numberOfRows];

    [self drawBackgroundInClipRect:clipRect];

    if ([self _isViewBased]) {
        [self _layoutVisibleRowViews];
    } else if (numberOfRows > 0) {
        [self highlightSelectionInClipRect:clipRect];

        NSRange visibleRows = [self rowsInRect:clipRect];
        if (visibleRows.length > 0) {
            NSInteger drawThisRow = (NSInteger)visibleRows.location;
            NSInteger endRow = MIN(numberOfRows, (NSInteger)NSMaxRange(visibleRows));
            while (drawThisRow < endRow) {
                NSAutoreleasePool *rowPool = [[NSAutoreleasePool alloc] init];
                [self drawRow:drawThisRow++ clipRect:clipRect];
                [rowPool drain];
            }
        }
    }

    if ([self drawsGrid])
        [self drawGridInClipRect:clipRect];

    if (_draggingRow >= 0) {
        NSRect rowRect;
        [[NSColor controlAccentColor] setStroke];
        if ([self numberOfRows] == 0) {
            [NSBezierPath strokeLineFromPoint:NSMakePoint(0, 0) toPoint:NSMakePoint([self bounds].size.width, 0)];
        } else {
            if (_draggingRow == [self numberOfRows]) {
                rowRect = NSIntersectionRect([self rectOfRow:_draggingRow - 1], [self visibleRect]);
                [NSBezierPath strokeLineFromPoint:NSMakePoint(0, rowRect.origin.y + rowRect.size.height)
                                          toPoint:NSMakePoint(rowRect.size.width, rowRect.origin.y + rowRect.size.height)];
            } else {
                rowRect = NSIntersectionRect([self rectOfRow:_draggingRow], [self visibleRect]);
                [NSBezierPath strokeLineFromPoint:NSMakePoint(0, rowRect.origin.y)
                                          toPoint:NSMakePoint(rowRect.size.width, rowRect.origin.y)];
            }
        }
    }
}

- (BOOL)delegateSelectionShouldChange {
    if ([_delegate respondsToSelector:@selector(selectionShouldChangeInTableView:)])
        return [_delegate selectionShouldChangeInTableView:self];
    return YES;
}

- (void)noteSelectionIsChanging {
    [[NSNotificationCenter defaultCenter] postNotificationName:NSTableViewSelectionIsChangingNotification
                                                        object:self];
}

- (void)noteSelectionDidChange {
    [[NSNotificationCenter defaultCenter] postNotificationName:NSTableViewSelectionDidChangeNotification
                                                        object:self];
}

- (void)noteColumnDidResizeWithOldWidth:(CGFloat)oldWidth {
    [[NSNotificationCenter defaultCenter] postNotificationName:NSTableViewColumnDidResizeNotification
                                                        object:self
                                                      userInfo:[NSDictionary dictionaryWithObjectsAndKeys:
                                                                [NSNumber numberWithDouble:(double)oldWidth], @"NSOldWidth", nil]];
    EdenTableViewSaveAutosave(self);
}

- (BOOL)dataSourceCanSetObjectValue {
    return [_dataSource respondsToSelector:@selector(tableView:setObjectValue:forTableColumn:row:)];
}

- (void)mouseDown:(NSEvent *)event {
    NSPoint location = [self convertPoint:[event locationInWindow] fromView:nil];
    NSInteger numberOfRows = [self numberOfRows];

    if ([self acceptsFirstResponder] && [_window firstResponder] != self) {
        [_window makeFirstResponder:self];
    }

    _clickedColumn = [self columnAtPoint:location];
    _clickedRow = [self rowAtPoint:location];

    if (_clickedRow < 0) {
        if (_editingCell != nil)
            [self textDidEndEditing:nil];
        if (_allowsEmptySelection)
            [self selectRowIndexes:[NSIndexSet indexSet] byExtendingSelection:NO];
        [_selectedColumns removeAllObjects];
        return;
    }

    NSTableColumn *clickedColumnObject = (_clickedColumn >= 0 && _clickedColumn < (NSInteger)[_tableColumns count])
        ? [_tableColumns objectAtIndex:(NSUInteger)_clickedColumn] : nil;

    if (clickedColumnObject != nil && ![self delegateShouldSelectTableColumn:clickedColumnObject])
        return;
    if (![self delegateShouldSelectRow:_clickedRow])
        return;

    if (![self _isViewBased] && clickedColumnObject != nil) {
        NSCell *clickedCell = [clickedColumnObject dataCellForRow:_clickedRow];
        [clickedCell setControlView:self];
        if ([clickedCell isKindOfClass:[NSButtonCell class]]) {
            [clickedCell setObjectValue:[self dataSourceObjectValueForTableColumn:clickedColumnObject row:_clickedRow]];
            if ([clickedCell trackMouse:event inRect:[self frameOfCellAtColumn:_clickedColumn row:_clickedRow] ofView:self untilMouseUp:YES]) {
                [clickedCell setNextState];
                NSNumber *value = nil;
                if ([clickedCell isKindOfClass:[NSPopUpButtonCell class]]) {
                    value = [NSNumber numberWithInt:[(NSPopUpButtonCell *)clickedCell indexOfSelectedItem]];
                } else {
                    value = [NSNumber numberWithInt:[clickedCell state]];
                }
                [self dataSourceSetObjectValue:value forTableColumn:clickedColumnObject row:_clickedRow];
                [self sendAction:[clickedCell action] to:[clickedCell target]];
            }
            [self setNeedsDisplay:YES];
            return;
        }
    }

    NSUInteger selectionMods =
        [event modifierFlags] & (NSAlternateKeyMask | NSCommandKeyMask | NSShiftKeyMask);
    if ([event clickCount] < 2 || selectionMods != 0 || ![self isRowSelected:_clickedRow]) {
        if ([self delegateSelectionShouldChange] == NO)
            return;

        if ([event modifierFlags] & (NSAlternateKeyMask | NSCommandKeyMask)) {
            if ([self isRowSelected:_clickedRow]) {
                if ([self allowsEmptySelection] || [self numberOfSelectedRows] > 1)
                    [self deselectRow:_clickedRow];
            } else if ([self allowsMultipleSelection]) {
                [self selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)_clickedRow]
                  byExtendingSelection:YES];
            } else {
                [self selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)_clickedRow]
                  byExtendingSelection:NO];
            }
        } else if ([event modifierFlags] & NSShiftKeyMask) {
            if ([self allowsMultipleSelection] && [self selectedRow] != -1) {
                NSInteger startRow = [self selectedRow];
                NSInteger endRow = _clickedRow;
                if (_clickedRow < startRow) {
                    endRow = startRow;
                    startRow = _clickedRow;
                }
                [self selectRowIndexes:[NSIndexSet
                                           indexSetWithIndexesInRange:NSMakeRange(
                                                                          (NSUInteger)startRow,
                                                                          (NSUInteger)(endRow -
                                                                                       startRow +
                                                                                       1))]
                  byExtendingSelection:NO];
            } else {
                [self selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)_clickedRow]
                  byExtendingSelection:NO];
            }
        } else {
            [self selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)_clickedRow]
              byExtendingSelection:NO];
        }
    }

    /* macOS: even clicks send doubleAction (action when it is NULL), odd clicks send action. */
    NSInteger clickCount = [event clickCount];
    if (clickCount > 0 && clickCount % 2 == 0) {
        BOOL interpretedAsEdit = NO;
        if (clickCount == 2 && ![self _isViewBased] && clickedColumnObject != nil &&
            [clickedColumnObject isEditable]) {
            id binder = [clickedColumnObject _binderForBinding:@"value" create:NO];
            if ([self dataSourceCanSetObjectValue] ||
                [binder allowsEditingForRow:(int)_clickedRow]) {
                if (_clickedColumn != -1 && _clickedRow != -1) {
                    if ([self delegateShouldEditTableColumn:clickedColumnObject
                                                        row:_clickedRow]) {
                        interpretedAsEdit = YES;
                        [self editColumn:_clickedColumn
                                     row:_clickedRow
                               withEvent:event
                                  select:YES];
                    }
                }
            }
        }
        if (!interpretedAsEdit) {
            if ([self doubleAction] != NULL)
                [self sendAction:[self doubleAction] to:[self target]];
            else
                [self sendAction:[self action] to:[self target]];
        }
    } else {
        [self sendAction:[self action] to:[self target]];
    }
    (void)numberOfRows;
}

- (void)_tightenUpColumn:(NSTableColumn *)column {
    if ([self _isViewBased])
        return;
    NSInteger i, numberOfRows = [self numberOfRows];
    CGFloat minWidth = 0.0, width;

    for (i = 0; i < numberOfRows; ++i) {
        NSCell *dataCell = [column dataCellForRow:i];
        [dataCell setControlView:self];
        [dataCell setObjectValue:[self dataSourceObjectValueForTableColumn:column row:i]];

        width = [[dataCell attributedStringValue] size].width;
        if (width > minWidth)
            minWidth = width;
    }
    width = [[[column headerCell] attributedStringValue] size].width;
    if (width > minWidth)
        minWidth = width;

    [column setMinWidth:minWidth];
}

- (void)sizeToFit {
    NSInteger count = (NSInteger)[_tableColumns count];
    for (NSInteger i = 0; i < count; ++i) {
        NSTableColumn *column = [_tableColumns objectAtIndex:(NSUInteger)i];
        [self _tightenUpColumn:column];
        [column setWidth:[column minWidth]];
    }
    [self tile];
}

- (NSDragOperation)draggingSourceOperationMaskForLocal:(BOOL)isLocal {
    (void)isLocal;
    return NSDragOperationCopy;
}

- (NSInteger)_getDraggedRow:(id<NSDraggingInfo>)info {
    NSPoint dragPoint = [self convertPoint:[info draggingLocation] fromView:nil];
    NSInteger draggedRow = [self rowAtPoint:dragPoint];
    if (-1 == draggedRow && [self numberOfRows] > 0) {
        if (dragPoint.y >= [self rectOfRow:[self numberOfRows] - 1].origin.y) {
            draggedRow = [self numberOfRows];
        }
    }
    return draggedRow;
}

- (NSDragOperation)_validateDraggedRow:(id<NSDraggingInfo>)info {
    NSDragOperation result = NSDragOperationNone;
    NSInteger proposedRow = [self _getDraggedRow:info];

    if ([_dataSource respondsToSelector:@selector(tableView:validateDrop:proposedRow:proposedDropOperation:)]) {
        result = [_dataSource tableView:self validateDrop:info proposedRow:proposedRow proposedDropOperation:NSTableViewDropAbove];
        _draggingRow = (result != NSDragOperationNone) ? proposedRow : -1;
    }

    [self display];
    return result;
}

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    for (NSUInteger i = 0; i < [[self _draggedTypes] count]; i++) {
        if ([[[sender draggingPasteboard] types] containsObject:[[self _draggedTypes] objectAtIndex:i]])
            return [self _validateDraggedRow:sender];
    }
    return NSDragOperationNone;
}

- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender {
    for (NSUInteger i = 0; i < [[self _draggedTypes] count]; i++) {
        if ([[[sender draggingPasteboard] types] containsObject:[[self _draggedTypes] objectAtIndex:i]])
            return [self _validateDraggedRow:sender];
    }
    return NSDragOperationNone;
}

- (void)draggingExited:(id<NSDraggingInfo>)sender {
    (void)sender;
    _draggingRow = -1;
    [self display];
}

- (BOOL)prepareForDragOperation:(id<NSDraggingInfo>)sender {
    (void)sender;
    _draggingRow = -1;
    [self display];
    return YES;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    return [_dataSource tableView:self acceptDrop:sender row:[self _getDraggedRow:sender] dropOperation:NSTableViewDropAbove];
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<%@ %p tableColumns: %@>", [self class], self, _tableColumns];
}

- (void)_moveUp:(BOOL)up extend:(BOOL)extend {
    NSInteger rowToSelect = -1;

    if ([_selectedRowIndexes count] == 0) {
        if ([self numberOfRows] > 0)
            rowToSelect = 0;
    } else if (up) {
        NSInteger first = (NSInteger)[_selectedRowIndexes firstIndex];
        if (first > 0)
            rowToSelect = first - 1;
        else if (!extend)
            rowToSelect = first;
    } else {
        NSInteger last = (NSInteger)[_selectedRowIndexes lastIndex];
        if (last < [self numberOfRows] - 1)
            rowToSelect = last + 1;
        else if (!extend)
            rowToSelect = last;
    }

    if (rowToSelect != -1) {
        [self selectRow:rowToSelect byExtendingSelection:extend];
        [self scrollRowToVisible:rowToSelect];
    }
}

- (void)moveUp:(id)sender {
    (void)sender;
    [self _moveUp:YES extend:NO];
}

- (void)moveUpAndModifySelection:(id)sender {
    (void)sender;
    [self _moveUp:YES extend:YES];
}

- (void)moveDown:(id)sender {
    (void)sender;
    [self _moveUp:NO extend:NO];
}

- (void)moveDownAndModifySelection:(id)sender {
    (void)sender;
    [self _moveUp:NO extend:YES];
}

- (void)keyDown:(NSEvent *)event {
    NSUInteger mods = [event modifierFlags];
    if ((mods & (NSCommandKeyMask | NSControlKeyMask | NSAlternateKeyMask)) == 0) {
        NSString *chars = [event charactersIgnoringModifiers];
        if ([chars length] == 1) {
            unichar ch = [chars characterAtIndex:0];
            BOOL shift = (mods & NSShiftKeyMask) != 0;
            if (ch == NSUpArrowFunctionKey) {
                if (shift)
                    [self moveUpAndModifySelection:self];
                else
                    [self moveUp:self];
                return;
            }
            if (ch == NSDownArrowFunctionKey) {
                if (shift)
                    [self moveDownAndModifySelection:self];
                else
                    [self moveDown:self];
                return;
            }
            if (!shift && ch == NSLeftArrowFunctionKey &&
                [self respondsToSelector:@selector(moveLeft:)]) {
                [self performSelector:@selector(moveLeft:) withObject:self];
                return;
            }
            if (!shift && ch == NSRightArrowFunctionKey &&
                [self respondsToSelector:@selector(moveRight:)]) {
                [self performSelector:@selector(moveRight:) withObject:self];
                return;
            }
        }
    }
    [super keyDown:event];
}

@end

@implementation NSTableView (Bindings)
@end
