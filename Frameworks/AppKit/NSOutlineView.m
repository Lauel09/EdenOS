/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>
                 2026 EdenOS Contributors (View-based NSOutlineView, Harmony disclosure chevrons, 64-bit ABI)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <sys/param.h>
#import <AppKit/NSOutlineView.h>
#import <AppKit/NSInterfaceStyle.h>
#import <AppKit/NSGraphicsStyle.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSImageCell.h>
#import <AppKit/NSTextFieldCell.h>
#import <AppKit/NSTableColumn.h>
#import <AppKit/NSStringDrawing.h>
#import <AppKit/NSButtonCell.h>
#import <AppKit/NSGraphicsContextFunctions.h>
#import <Foundation/NSKeyedArchiver.h>
#import <AppKit/NSRaise.h>
#import <objc/runtime.h>

@interface NSTableView (EdenOutlineSelectionPrivate)
- (BOOL)_usesInsetPillSelection;
@end
static char kOutlineDropItemKey;
static char kOutlineDropChildIndexKey;

NSString *const NSOutlineViewItemWillExpandNotification = @"NSOutlineViewItemWillExpandNotification";
NSString *const NSOutlineViewItemDidExpandNotification = @"NSOutlineViewItemDidExpandNotification";
NSString *const NSOutlineViewItemWillCollapseNotification = @"NSOutlineViewItemWillCollapseNotification";
NSString *const NSOutlineViewItemDidCollapseNotification = @"NSOutlineViewItemDidCollapseNotification";

NSString *const NSOutlineViewColumnDidMoveNotification = @"NSOutlineViewColumnDidMoveNotification";
NSString *const NSOutlineViewColumnDidResizeNotification = @"NSOutlineViewColumnDidResizeNotification";

NSString *const NSOutlineViewSelectionDidChangeNotification = @"NSOutlineViewSelectionDidChangeNotification";
NSString *const NSOutlineViewSelectionIsChangingNotification = @"NSOutlineViewSelectionIsChangingNotification";

NSString *const NSOutlineViewDisclosureButtonKey = @"NSOutlineViewDisclosureButtonKey";

/* Clean Harmony vector disclosure chevron view for view-based NSOutlineView rows */
@interface _EdenOutlineDisclosureView : NSView {
    NSOutlineView *_outlineView;
    id _item;
    BOOL _expanded;
    NSBackgroundStyle _backgroundStyle;
}
- (id)initWithFrame:(NSRect)frame outlineView:(NSOutlineView *)ov item:(id)item expanded:(BOOL)expanded;
- (void)setBackgroundStyle:(NSBackgroundStyle)style;
@end

@implementation _EdenOutlineDisclosureView

- (id)initWithFrame:(NSRect)frame outlineView:(NSOutlineView *)ov item:(id)item expanded:(BOOL)expanded {
    self = [super initWithFrame:frame];
    if (self != nil) {
        _outlineView = ov;
        _item = item;
        _expanded = expanded;
        _backgroundStyle = NSBackgroundStyleNormal;
    }
    return self;
}

- (BOOL)isFlipped {
    return YES;
}

- (void)setBackgroundStyle:(NSBackgroundStyle)style {
    if (_backgroundStyle != style) {
        _backgroundStyle = style;
        [self setNeedsDisplay:YES];
    }
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    CGFloat cx = b.origin.x + b.size.width * 0.5;
    CGFloat cy = b.origin.y + b.size.height * 0.5;
    CGFloat r = 3.2;

    NSColor *strokeColor = (_backgroundStyle == NSBackgroundStyleEmphasized)
        ? [NSColor whiteColor]
        : [NSColor secondaryLabelColor];
    [strokeColor setStroke];

    NSBezierPath *chevron = [NSBezierPath bezierPath];
    [chevron setLineWidth:1.5];
    [chevron setLineCapStyle:NSRoundLineCapStyle];
    [chevron setLineJoinStyle:NSRoundLineJoinStyle];

    if (_expanded) {
        /* Down-pointing chevron */
        [chevron moveToPoint:NSMakePoint(cx - r, cy - r * 0.45)];
        [chevron lineToPoint:NSMakePoint(cx, cy + r * 0.55)];
        [chevron lineToPoint:NSMakePoint(cx + r, cy - r * 0.45)];
    } else {
        /* Right-pointing chevron */
        [chevron moveToPoint:NSMakePoint(cx - r * 0.45, cy - r)];
        [chevron lineToPoint:NSMakePoint(cx + r * 0.55, cy)];
        [chevron lineToPoint:NSMakePoint(cx - r * 0.45, cy + r)];
    }
    [chevron stroke];
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
    if (_outlineView != nil && _item != nil) {
        if ([_outlineView isItemExpanded:_item]) {
            [_outlineView collapseItem:_item];
        } else {
            [_outlineView expandItem:_item];
        }
    }
}

@end

@interface NSTableView (NSTableView_notifications)
- (BOOL)delegateShouldSelectTableColumn:(NSTableColumn *)tableColumn;
- (BOOL)delegateShouldSelectRow:(NSInteger)row;
- (BOOL)delegateShouldEditTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (BOOL)delegateSelectionShouldChange;
- (void)noteSelectionIsChanging;
- (void)noteSelectionDidChange;
- (void)noteColumnDidResizeWithOldWidth:(CGFloat)oldWidth;
- (id)dataSourceObjectValueForTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (BOOL)dataSourceCanSetObjectValue;
- (void)dataSourceSetObjectValue:(id)object forTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (void)drawHighlightedSelectionForColumn:(NSInteger)column row:(NSInteger)row inRect:(NSRect)rect;
@end

@implementation NSOutlineView

static inline BOOL isItemExpanded(NSOutlineView *self, id item) {
    return (NSMapGet(self->_itemToExpansionState, item) != NULL) ? YES : NO;
}

static inline NSInteger numberOfChildrenOfItemAndReload(NSOutlineView *self, id item, BOOL reload) {
    NSInteger result;
    if (!reload) {
        result = (NSInteger)(intptr_t)NSMapGet(self->_itemToNumberOfChildren, item);
    } else {
        if (self->_dataSource != nil &&
            [self->_dataSource respondsToSelector:@selector(outlineView:numberOfChildrenOfItem:)]) {
            result = [self->_dataSource outlineView:self numberOfChildrenOfItem:item];
            if (result < 0) result = 0;
        } else {
            result = 0;
        }
        NSMapInsert(self->_itemToNumberOfChildren, item, (void *)(intptr_t)result);
    }
    return result;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if([coder allowsKeyedCoding]){
        if(_outlineTableColumn!=nil)
            [coder encodeObject:_outlineTableColumn forKey:@"NSOutlineTableColumn"];
    }
}

- (void)invalidateRowCache {
    _numberOfCachedRows = 0;
    _rowCacheValid = NO;
}

- (void)_initOutlineMaps {
    _rowToItem = NSCreateMapTable(NSIntegerMapKeyCallBacks, NSNonOwnedPointerMapValueCallBacks, 0);
    _itemToRow = NSCreateMapTable(NSNonOwnedPointerOrNullMapKeyCallBacks, NSIntegerMapValueCallBacks, 0);
    _itemToParent = NSCreateMapTable(NSNonOwnedPointerOrNullMapKeyCallBacks, NSNonOwnedPointerMapValueCallBacks, 0);
    _itemToLevel = NSCreateMapTable(NSNonOwnedPointerOrNullMapKeyCallBacks, NSIntegerMapValueCallBacks, 0);
    _itemToExpansionState = NSCreateMapTable(NSNonOwnedPointerOrNullMapKeyCallBacks, NSIntegerMapValueCallBacks, 0);
    _itemToNumberOfChildren = NSCreateMapTable(NSNonOwnedPointerOrNullMapKeyCallBacks, NSIntegerMapValueCallBacks, 0);

    _markerCell = [[NSButtonCell alloc] initImageCell:nil];
    [_markerCell setBezelStyle:NSDisclosureBezelStyle];

    [self setIndentationPerLevel:12.0];
    [self setIndentationMarkerFollowsCell:YES];
    [self setAutoresizesOutlineColumn:YES];
    [self setAutosaveExpandedItems:NO];
    _stronglyReferencesItems = NO;
    _editingCellPadding = 10.0;

    [self invalidateRowCache];
}

- (id)initWithCoder:(NSCoder *)coder {
    [super initWithCoder:coder];

    if ([coder allowsKeyedCoding]) {
        [self _initOutlineMaps];
        if ([[self tableColumns] count] > 0) {
            _outlineTableColumn = [[[self tableColumns] objectAtIndex:0] retain];
        }
    } else {
        [NSException raise:NSInvalidArgumentException
                    format:@"-[%@ %s] is not implemented for coder %@", [self class], sel_getName(_cmd), coder];
    }
    return self;
}

- (id)initWithFrame:(NSRect)frame {
    [super initWithFrame:frame];
    [self _initOutlineMaps];
    return self;
}

- (void)dealloc {
    NSFreeMapTable(_rowToItem);
    NSFreeMapTable(_itemToRow);
    NSFreeMapTable(_itemToParent);
    NSFreeMapTable(_itemToLevel);
    NSFreeMapTable(_itemToExpansionState);
    NSFreeMapTable(_itemToNumberOfChildren);

    [_markerCell release];
    [_outlineTableColumn release];

    [super dealloc];
}

- (NSTableColumn *)outlineTableColumn {
    if (_outlineTableColumn == nil && [_tableColumns count] > 0)
        return [_tableColumns objectAtIndex:0];
    return _outlineTableColumn;
}

- (id)itemAtRow:(NSInteger)row {
    if (!_rowCacheValid)
        [self loadRootItem];
    if (row < 0 || row >= _numberOfCachedRows)
        return nil;
    return (id)NSMapGet(_rowToItem, (void *)(intptr_t)row);
}

- (NSInteger)rowForItem:(id)item {
    if (item == nil)
        return -1;
    if (!_rowCacheValid)
        [self loadRootItem];
    void *origKey = NULL;
    void *val = NULL;
    if (NSMapMember(_itemToRow, item, &origKey, &val)) {
        return (NSInteger)(intptr_t)val;
    }
    return -1;
}

- (id)parentForItem:(id)item {
    if (!_rowCacheValid)
        [self loadRootItem];
    return (id)NSMapGet(_itemToParent, item);
}

- (BOOL)isExpandable:(id)item {
    if (item == nil)
        return YES;
    if (_dataSource != nil && [_dataSource respondsToSelector:@selector(outlineView:isItemExpandable:)])
        return [_dataSource outlineView:self isItemExpandable:item];
    return NO;
}

- (NSInteger)levelForItem:(id)item {
    if (item == nil)
        return -1;
    if (!_rowCacheValid)
        [self loadRootItem];
    return (NSInteger)(intptr_t)NSMapGet(_itemToLevel, item);
}

- (NSInteger)levelForRow:(NSInteger)row {
    id item = [self itemAtRow:row];
    return (item != nil) ? [self levelForItem:item] : 0;
}

- (BOOL)isItemExpanded:(id)item {
    if (item == nil)
        return YES;
    return isItemExpanded(self, item);
}

- (CGFloat)indentationPerLevel {
    return _indentationPerLevel;
}

- (BOOL)autoresizesOutlineColumn {
    return _autoresizesOutlineColumn;
}

- (BOOL)indentationMarkerFollowsCell {
    return _indentationMarkerFollowsCell;
}

- (BOOL)autosaveExpandedItems {
    return _autosaveExpandedItems;
}

- (BOOL)stronglyReferencesItems {
    return _stronglyReferencesItems;
}

- (void)setOutlineTableColumn:(NSTableColumn *)tableColumn {
    [tableColumn retain];
    [_outlineTableColumn release];
    _outlineTableColumn = tableColumn;
}

- (void)setIndentationPerLevel:(CGFloat)value {
    _indentationPerLevel = value;
}

- (void)setAutoresizesOutlineColumn:(BOOL)flag {
    _autoresizesOutlineColumn = flag;
}

- (void)setIndentationMarkerFollowsCell:(BOOL)flag {
    _indentationMarkerFollowsCell = flag;
}

- (void)setAutosaveExpandedItems:(BOOL)flag {
    _autosaveExpandedItems = flag;
}

- (void)setStronglyReferencesItems:(BOOL)flag {
    _stronglyReferencesItems = flag;
}

- (BOOL)_delayResizeButExpandItem:(id)item expandChildren:(BOOL)expandChildren {
    if (item == nil) {
        if (expandChildren) {
            NSInteger count = numberOfChildrenOfItemAndReload(self, nil, YES);
            for (NSInteger i = 0; i < count; i++) {
                id child = [_dataSource outlineView:self child:i ofItem:nil];
                [self _delayResizeButExpandItem:child expandChildren:YES];
            }
        }
        return YES;
    }

    if (![self isExpandable:item])
        return YES;

    BOOL expandThisItem = YES;
    if ([_delegate respondsToSelector:@selector(outlineView:shouldExpandItem:)]) {
        if ([_delegate outlineView:self shouldExpandItem:item] == NO)
            expandThisItem = NO;
    }

    if (expandThisItem) {
        NSDictionary *userInfo = [NSDictionary dictionaryWithObjectsAndKeys:item, @"NSObject", nil];
        [[NSNotificationCenter defaultCenter] postNotificationName:NSOutlineViewItemWillExpandNotification
                                                            object:self
                                                          userInfo:userInfo];

        NSMapInsert(_itemToExpansionState, item, (void *)(intptr_t)1);
        [self invalidateRowCache];

        [[NSNotificationCenter defaultCenter] postNotificationName:NSOutlineViewItemDidExpandNotification
                                                            object:self
                                                          userInfo:userInfo];
    }

    if (expandChildren) {
        NSInteger numberOfChildren = numberOfChildrenOfItemAndReload(self, item, YES);
        for (NSInteger i = 0; i < numberOfChildren; ++i) {
            id child = [_dataSource outlineView:self child:i ofItem:item];
            [self _delayResizeButExpandItem:child expandChildren:YES];
        }
    }

    return YES;
}

- (id)_objectValueForTableColumn:(NSTableColumn *)column byItem:(id)item {
    if ([_dataSource respondsToSelector:@selector(outlineView:objectValueForTableColumn:byItem:)])
        return [_dataSource outlineView:self objectValueForTableColumn:column byItem:item];
    if ([_delegate respondsToSelector:@selector(outlineView:objectValueForTableColumn:byItem:)])
        return [_delegate outlineView:self objectValueForTableColumn:column byItem:item];
    return nil;
}

- (void)_tightenUpColumn:(NSTableColumn *)column forItem:(id)item {
    if ([self _isViewBased] || column == nil)
        return;
    CGFloat minWidth = [column width], width;
    NSInteger rootLevel = [self levelForItem:item];
    NSInteger i = [self rowForItem:item] + 1, numberOfRows = [self numberOfRows];

    for (; i < numberOfRows; i++) {
        NSCell *dataCell = [column dataCellForRow:i];
        id rowItem = [self itemAtRow:i];
        NSInteger level = [self levelForItem:rowItem];

        if (level <= rootLevel)
            break;

        id objectValue = [self _objectValueForTableColumn:column byItem:rowItem];
        if (objectValue != nil)
            [dataCell setObjectValue:objectValue];

        width = [[dataCell attributedStringValue] size].width + level * _indentationPerLevel;
        if (width > minWidth)
            minWidth = width;
    }
    width = [[[column headerCell] attributedStringValue] size].width;
    if (width > minWidth)
        minWidth = width;

    [column setMinWidth:minWidth];
}

- (void)_tightenUpColumn:(NSTableColumn *)column {
    [self _tightenUpColumn:column forItem:[self itemAtRow:0]];
}

- (NSArray *)_snapshotSelectedItems {
    NSMutableArray *items = [NSMutableArray array];
    NSIndexSet *indexes = [self selectedRowIndexes];
    NSUInteger idx = [indexes firstIndex];
    while (idx != NSNotFound) {
        id rowItem = [self itemAtRow:(NSInteger)idx];
        if (rowItem != nil)
            [items addObject:rowItem];
        idx = [indexes indexGreaterThanIndex:idx];
    }
    return items;
}

- (BOOL)_restoreSelectedItems:(NSArray *)selectedItems collapsedParent:(id)collapsedParent {
    if ([selectedItems count] == 0)
        return NO;

    NSMutableIndexSet *newIndexes = [NSMutableIndexSet indexSet];
    BOOL itemsChanged = NO;
    NSUInteger count = [selectedItems count];
    for (NSUInteger i = 0; i < count; i++) {
        id selItem = [selectedItems objectAtIndex:i];
        NSInteger newRow = [self rowForItem:selItem];
        if (newRow >= 0) {
            [newIndexes addIndex:(NSUInteger)newRow];
        } else {
            itemsChanged = YES;
        }
    }

    if ([newIndexes count] == 0 && ![self allowsEmptySelection]) {
        NSInteger fallbackRow = (collapsedParent != nil) ? [self rowForItem:collapsedParent] : -1;
        if (fallbackRow < 0 && [self numberOfRows] > 0)
            fallbackRow = 0;
        if (fallbackRow >= 0) {
            [newIndexes addIndex:(NSUInteger)fallbackRow];
            itemsChanged = YES;
        }
    }

    [_selectedRowIndexes release];
    _selectedRowIndexes = [newIndexes copy];
    return itemsChanged;
}

- (void)expandItem:(id)item expandChildren:(BOOL)expandChildren {
    NSArray *selectedItems = [self _snapshotSelectedItems];
    if ([self _delayResizeButExpandItem:item expandChildren:expandChildren]) {
        [self _resetMapTables];
        [self invalidateRowCache];
        BOOL selectionItemsChanged = [self _restoreSelectedItems:selectedItems collapsedParent:nil];
        if ([self _isViewBased])
            [self _recycleAllRowViews];
        [self noteNumberOfRowsChanged];
        if (selectionItemsChanged)
            [self noteSelectionDidChange];
        if (_autoresizesOutlineColumn && ![self _isViewBased]) {
            NSTableColumn *col = [self outlineTableColumn];
            [self _tightenUpColumn:col forItem:item];
            if ([col width] < [col minWidth])
                [col setWidth:[col minWidth]];
        }
        [self setNeedsDisplay:YES];
    }
}

- (void)expandItem:(id)item {
    [self expandItem:item expandChildren:NO];
}

- (void)collapseItem:(id)item collapseChildren:(BOOL)collapseChildren {
    if (item == nil) {
        if (collapseChildren) {
            NSInteger count = numberOfChildrenOfItemAndReload(self, nil, YES);
            for (NSInteger i = 0; i < count; i++) {
                id child = [_dataSource outlineView:self child:i ofItem:nil];
                [self collapseItem:child collapseChildren:YES];
            }
        }
        return;
    }

    BOOL collapseThisItem = YES;
    if ([_delegate respondsToSelector:@selector(outlineView:shouldCollapseItem:)]) {
        if ([_delegate outlineView:self shouldCollapseItem:item] == NO)
            collapseThisItem = NO;
    }

    if (collapseChildren) {
        NSInteger numberOfChildren = numberOfChildrenOfItemAndReload(self, item, YES);
        for (NSInteger i = 0; i < numberOfChildren; ++i) {
            id child = [_dataSource outlineView:self child:i ofItem:item];
            if (isItemExpanded(self, child))
                [self collapseItem:child collapseChildren:YES];
        }
    }

    if (collapseThisItem) {
        NSArray *selectedItems = [self _snapshotSelectedItems];
        NSDictionary *userInfo = [NSDictionary dictionaryWithObjectsAndKeys:item, @"NSObject", nil];
        [[NSNotificationCenter defaultCenter] postNotificationName:NSOutlineViewItemWillCollapseNotification
                                                            object:self
                                                          userInfo:userInfo];

        NSMapRemove(_itemToExpansionState, item);
        [self _resetMapTables];
        [self invalidateRowCache];
        BOOL selectionItemsChanged = [self _restoreSelectedItems:selectedItems collapsedParent:item];
        if ([self _isViewBased])
            [self _recycleAllRowViews];
        [self noteNumberOfRowsChanged];
        if (selectionItemsChanged)
            [self noteSelectionDidChange];

        [[NSNotificationCenter defaultCenter] postNotificationName:NSOutlineViewItemDidCollapseNotification
                                                            object:self
                                                          userInfo:userInfo];
    }

    if (_autoresizesOutlineColumn && ![self _isViewBased]) {
        [self _tightenUpColumn:[self outlineTableColumn]];
    }
    [self setNeedsDisplay:YES];
}

- (void)collapseItem:(id)item {
    [self collapseItem:item collapseChildren:NO];
}

- (void)_resetMapTables {
    NSResetMapTable(_rowToItem);
    NSResetMapTable(_itemToRow);
    NSResetMapTable(_itemToParent);
    NSResetMapTable(_itemToLevel);
    NSResetMapTable(_itemToNumberOfChildren);
}

- (void)reloadData {
    [self _resetMapTables];
    [self invalidateRowCache];
    [super reloadData];
}

- (void)reloadItem:(id)item reloadChildren:(BOOL)reloadChildren {
    (void)item;
    (void)reloadChildren;
    [self _resetMapTables];
    [self invalidateRowCache];
    if ([self _isViewBased])
        [self _recycleAllRowViews];
    [self noteNumberOfRowsChanged];
    [self setNeedsDisplay:YES];
}

- (void)reloadItem:(id)item {
    [self reloadItem:item reloadChildren:NO];
}

- (void)insertItemsAtIndexes:(NSIndexSet *)indexes inParent:(id)parent withAnimation:(NSTableViewAnimationOptions)animationOptions {
    (void)indexes;
    (void)parent;
    (void)animationOptions;
    [self reloadItem:parent reloadChildren:YES];
}

- (void)removeItemsAtIndexes:(NSIndexSet *)indexes inParent:(id)parent withAnimation:(NSTableViewAnimationOptions)animationOptions {
    (void)indexes;
    (void)parent;
    (void)animationOptions;
    [self reloadItem:parent reloadChildren:YES];
}

- (void)moveItemAtIndex:(NSInteger)fromIndex inParent:(id)oldParent toIndex:(NSInteger)toIndex inParent:(id)newParent {
    (void)fromIndex;
    (void)oldParent;
    (void)toIndex;
    (void)newParent;
    [self reloadData];
}

- (void)setDropItem:(id)item dropChildIndex:(NSInteger)index {
    objc_setAssociatedObject(self, &kOutlineDropItemKey, item, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kOutlineDropChildIndexKey, [NSNumber numberWithInteger:index], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [self setNeedsDisplay:YES];
}

- (NSDragOperation)_edenValidateOutlineDrop:(id<NSDraggingInfo>)info {
    if (![_dataSource respondsToSelector:@selector(outlineView:validateDrop:proposedItem:proposedChildIndex:)])
        return NSDragOperationNone;
    NSPoint point = [self convertPoint:[info draggingLocation] fromView:nil];
    NSInteger row = [self rowAtPoint:point];
    id proposedItem = nil;
    NSInteger proposedChildIndex = -1;
    if (row >= 0) {
        proposedItem = [self itemAtRow:row];
        proposedChildIndex = -1;
        if (proposedItem != nil && ![self isExpandable:proposedItem]) {
            proposedItem = [self parentForItem:proposedItem];
            proposedChildIndex = 0;
        }
    } else if ([self numberOfRows] > 0 && point.y >= [self rectOfRow:[self numberOfRows] - 1].origin.y) {
        proposedItem = nil;
        proposedChildIndex = [self numberOfRows];
    }
    NSDragOperation result = [_dataSource outlineView:self validateDrop:info proposedItem:proposedItem proposedChildIndex:proposedChildIndex];
    if (result != NSDragOperationNone)
        [self setNeedsDisplay:YES];
    return result;
}

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    return [self _edenValidateOutlineDrop:sender];
}

- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender {
    return [self _edenValidateOutlineDrop:sender];
}

- (void)draggingExited:(id<NSDraggingInfo>)sender {
    (void)sender;
    objc_setAssociatedObject(self, &kOutlineDropItemKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kOutlineDropChildIndexKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [self setNeedsDisplay:YES];
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    if (![_dataSource respondsToSelector:@selector(outlineView:acceptDrop:item:childIndex:)])
        return NO;
    id item = objc_getAssociatedObject(self, &kOutlineDropItemKey);
    NSNumber *indexValue = objc_getAssociatedObject(self, &kOutlineDropChildIndexKey);
    NSInteger childIndex = indexValue != nil ? [indexValue integerValue] : -1;
    BOOL accepted = [_dataSource outlineView:self acceptDrop:sender item:item childIndex:childIndex];
    objc_setAssociatedObject(self, &kOutlineDropItemKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, &kOutlineDropChildIndexKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    return accepted;
}

- (BOOL)shouldCollapseAutoExpandedItemsForDeposited:(BOOL)collapse {
    return !collapse;
}

/* Modern macOS view-based NSOutlineView data sources only need child/isItemExpandable/numberOfChildrenOfItem. */
- (void)setDataSource:(id)dataSource {
    SEL requiredSelectors[] = {
        @selector(outlineView:child:ofItem:),
        @selector(outlineView:isItemExpandable:),
        @selector(outlineView:numberOfChildrenOfItem:),
        NULL
    };

    for (int i = 0; requiredSelectors[i] != NULL; ++i) {
        if (dataSource != nil && ![dataSource respondsToSelector:requiredSelectors[i]]) {
            [NSException raise:NSInternalInconsistencyException
                        format:@"NSOutlineView dataSource does not respond to %@", NSStringFromSelector(requiredSelectors[i])];
        }
    }

    _dataSource = dataSource;
    [self _resetMapTables];
    [self invalidateRowCache];
    [self tile];
}

- (void)setDelegate:(id)delegate {
    struct {
        NSString *name;
        SEL selector;
    } notes[] = {
        { NSOutlineViewItemWillExpandNotification, @selector(outlineViewItemWillExpand:) },
        { NSOutlineViewItemDidExpandNotification, @selector(outlineViewItemDidExpand:) },
        { NSOutlineViewItemWillCollapseNotification, @selector(outlineViewItemWillCollapse:) },
        { NSOutlineViewItemDidCollapseNotification, @selector(outlineViewItemDidCollapse:) },
        { NSOutlineViewColumnDidMoveNotification, @selector(outlineViewColumnDidMove:) },
        { NSOutlineViewColumnDidResizeNotification, @selector(outlineViewColumnDidResize:) },
        { NSOutlineViewSelectionIsChangingNotification, @selector(outlineViewSelectionIsChanging:) },
        { NSOutlineViewSelectionDidChangeNotification, @selector(outlineViewSelectionDidChange:) },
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

#pragma mark - View-Based NSOutlineView Hooks

- (BOOL)_isViewBased {
    return (_delegate != nil &&
            [_delegate respondsToSelector:@selector(outlineView:viewForTableColumn:item:)]);
}

- (BOOL)_isGroupRow:(NSInteger)row {
    id item = [self itemAtRow:row];
    if (item != nil && _delegate != nil && [_delegate respondsToSelector:@selector(outlineView:isGroupItem:)]) {
        return [_delegate outlineView:self isGroupItem:item];
    }
    return [super _isGroupRow:row];
}

- (NSTableRowView *)_makeRowViewForRow:(NSInteger)row {
    id item = [self itemAtRow:row];
    if (item != nil && _delegate != nil && [_delegate respondsToSelector:@selector(outlineView:rowViewForItem:)]) {
        NSTableRowView *rv = [_delegate outlineView:self rowViewForItem:item];
        if (rv != nil)
            return rv;
    }
    return [super _makeRowViewForRow:row];
}

- (NSView *)_makeCellViewForColumn:(NSTableColumn *)column row:(NSInteger)row {
    id item = [self itemAtRow:row];
    if (item != nil && _delegate != nil && [_delegate respondsToSelector:@selector(outlineView:viewForTableColumn:item:)]) {
        return [_delegate outlineView:self viewForTableColumn:column item:item];
    }
    return [super _makeCellViewForColumn:column row:row];
}

- (void)_configureCellView:(NSView *)cellView inRowView:(NSTableRowView *)rowView forColumn:(NSInteger)colIndex row:(NSInteger)row {
    NSTableColumn *col = (colIndex >= 0 && colIndex < (NSInteger)[_tableColumns count])
        ? [_tableColumns objectAtIndex:(NSUInteger)colIndex] : nil;
    if (col != [self outlineTableColumn])
        return;

    id item = [self itemAtRow:row];
    if (item == nil)
        return;

    NSInteger level = [self levelForItem:item];
    CGFloat indentX = (CGFloat)level * _indentationPerLevel;
    CGFloat chevronW = 14.0;
    NSRect cellFrame = [cellView frame];
    CGFloat baseX = MAX(6.0, cellFrame.origin.x - 4.0);

    if ([self isExpandable:item]) {
        CGFloat discX = baseX + (_indentationMarkerFollowsCell ? indentX : 0.0);
        NSRect discFrame = NSMakeRect(discX, 0.0, chevronW, cellFrame.size.height);
        _EdenOutlineDisclosureView *disc = [[_EdenOutlineDisclosureView alloc] initWithFrame:discFrame
                                                                                 outlineView:self
                                                                                        item:item
                                                                                    expanded:isItemExpanded(self, item)];
        [disc setBackgroundStyle:[rowView interiorBackgroundStyle]];
        [rowView addSubview:disc];
        [disc release];
    }

    CGFloat origRight = cellFrame.origin.x + cellFrame.size.width;
    CGFloat totalShift = indentX + chevronW;
    cellFrame.origin.x = baseX + totalShift;
    cellFrame.size.width = MAX(0.0, origRight - cellFrame.origin.x);
    [cellView setFrame:cellFrame];
}

static void loadItemIntoMapTables(NSOutlineView *self, id item, NSInteger *rowCountPtr, NSInteger recursionLevel, NSHashTable *removeItems) {
    NSInteger numberOfChildren = numberOfChildrenOfItemAndReload(self, item, YES);

    for (NSInteger i = 0; i < numberOfChildren; ++i) {
        id child = [self->_dataSource outlineView:self child:i ofItem:item];
        if (child == nil)
            continue;

        NSHashRemove(removeItems, child);

        NSMapInsert(self->_rowToItem, (void *)(intptr_t)(*rowCountPtr), child);
        NSMapInsert(self->_itemToRow, child, (void *)(intptr_t)(*rowCountPtr));
        NSMapInsert(self->_itemToParent, child, item);
        NSMapInsert(self->_itemToLevel, child, (void *)(intptr_t)recursionLevel);

        (*rowCountPtr)++;

        if (isItemExpanded(self, child))
            loadItemIntoMapTables(self, child, rowCountPtr, recursionLevel + 1, removeItems);
    }
}

- (void)loadRootItem {
    _numberOfCachedRows = 0;
    if (_dataSource == nil) {
        _rowCacheValid = YES;
        return;
    }

    NSHashTable *removeItems = NSCreateHashTable(NSNonOwnedPointerHashCallBacks, 0);
    {
        NSMapEnumerator state = NSEnumerateMapTable(_itemToExpansionState);
        void *key, *value;
        while (NSNextMapEnumeratorPair(&state, &key, &value))
            NSHashInsert(removeItems, key);
    }

    loadItemIntoMapTables(self, nil, &_numberOfCachedRows, 0, removeItems);

    {
        NSHashEnumerator state = NSEnumerateHashTable(removeItems);
        void *key;
        while ((key = NSNextHashEnumeratorItem(&state)) != NULL)
            NSMapRemove(_itemToExpansionState, key);
    }
    NSFreeHashTable(removeItems);
    _rowCacheValid = YES;
}

- (NSInteger)numberOfRows {
    if (!_rowCacheValid) {
        [self loadRootItem];
    }
    return _numberOfCachedRows;
}

- (NSRect)frameOfOutlineCellAtRow:(NSInteger)row {
    NSTableColumn *outlineCol = [self outlineTableColumn];
    NSInteger column = (outlineCol != nil) ? (NSInteger)[_tableColumns indexOfObjectIdenticalTo:outlineCol] : 0;
    if (column == NSNotFound || column >= (NSInteger)[_tableColumns count])
        return NSZeroRect;
    NSRect result = [super frameOfCellAtColumn:column row:row];
    NSInteger level = [self levelForRow:row];
    CGFloat indentPixels = (CGFloat)level * _indentationPerLevel;

    if ([self _usesInsetPillSelection] && column == 0) {
        result.origin.x += 10.0;
    }
    if (_indentationMarkerFollowsCell)
        result.origin.x += indentPixels;

    result.size.width = MAX(_indentationPerLevel, 18.0);
    return result;
}

- (NSRect)_adjustedFrameOfCellAtColumn:(NSInteger)column row:(NSInteger)row objectValue:(id)objectValue {
    (void)objectValue;
    NSRect cellRect = [super frameOfCellAtColumn:column row:row];
    NSTableColumn *tableColumn = [_tableColumns objectAtIndex:(NSUInteger)column];

    if (tableColumn == [self outlineTableColumn]) {
        NSCell *dataCell = [tableColumn dataCellForRow:row];
        CGFloat indentPixels = (CGFloat)[self levelForRow:row] * _indentationPerLevel;
        CGFloat cellWidth;

        cellRect.origin.x += (indentPixels + _standardRowHeight) + _intercellSpacing.width;

        if ([_delegate respondsToSelector:@selector(outlineView:widthOfCell:forTableColumn:byItem:)]) {
            cellWidth = [_delegate outlineView:self widthOfCell:dataCell forTableColumn:tableColumn byItem:[self itemAtRow:row]] + _intercellSpacing.width;
        } else {
            cellWidth = cellRect.size.width - (indentPixels + _standardRowHeight);
        }

        if (column == _editedColumn && row == _editedRow)
            cellWidth += _editingCellPadding;

        cellRect.size.width = MIN(cellWidth, MAX(0.0, cellRect.size.width - (indentPixels + _standardRowHeight)));
    }

    return cellRect;
}

- (NSRect)frameOfCellAtColumn:(NSInteger)column row:(NSInteger)row {
    if (column < 0 || column >= (NSInteger)[_tableColumns count])
        return NSZeroRect;
    NSTableColumn *tableColumn = [_tableColumns objectAtIndex:(NSUInteger)column];
    if (tableColumn == [self outlineTableColumn] && ![self _isViewBased]) {
        id objectValue = [self _objectValueForTableColumn:tableColumn byItem:[self itemAtRow:row]];
        if (objectValue != nil)
            return [self _adjustedFrameOfCellAtColumn:column row:row objectValue:objectValue];
    }
    return [super frameOfCellAtColumn:column row:row];
}

- (void)drawHighlightedSelectionForColumn:(NSInteger)column row:(NSInteger)row inRect:(NSRect)rect {
    [super drawHighlightedSelectionForColumn:column row:row inRect:rect];
}

- (void)_drawGridForItem:(id)item style:(NSGraphicsStyle *)style level:(NSInteger)level {
    (void)style;
    (void)level;
    if (item == nil)
        return;
    NSInteger row = [self rowForItem:item];
    if (row < 0)
        return;
    NSRect rowRect = NSIntersectionRect([self rectOfRow:row], [self visibleRect]);
    if (!NSIsEmptyRect(rowRect))
        [super drawGridInClipRect:rowRect];
}

- (void)drawGridInClipRect:(NSRect)clipRect {
    [super drawGridInClipRect:clipRect];
}

- (NSCell *)preparedCellAtColumn:(NSInteger)columnNumber row:(NSInteger)row {
    NSTableColumn *column = [_tableColumns objectAtIndex:(NSUInteger)columnNumber];
    NSCell *result = [super preparedCellAtColumn:columnNumber row:row];

    if ([_delegate respondsToSelector:@selector(outlineView:willDisplayCell:forTableColumn:item:)])
        [_delegate outlineView:self willDisplayCell:result forTableColumn:column item:[self itemAtRow:row]];

    return result;
}

- (void)drawRow:(NSInteger)row clipRect:(NSRect)rect {
    NSRange visibleColumns = [self columnsInRect:rect];
    NSInteger drawThisColumn = (NSInteger)visibleColumns.location;

    if (row < 0 || row >= [self numberOfRows])
        [NSException raise:NSInvalidArgumentException format:@"invalid row in drawRow:clipRect:"];

    for (; drawThisColumn < (NSInteger)NSMaxRange(visibleColumns); drawThisColumn++) {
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
            [dataCell drawWithFrame:[self frameOfCellAtColumn:drawThisColumn row:row] inView:self];
        }

        NSTableColumn *column = [_tableColumns objectAtIndex:(NSUInteger)drawThisColumn];
        if (column == [self outlineTableColumn]) {
            id item = [self itemAtRow:row];
            if ([self isExpandable:item]) {
                NSRect outlineCellFrame = [self frameOfOutlineCellAtRow:row];
                if (!NSIsEmptyRect(outlineCellFrame)) {
                    [_markerCell setState:isItemExpanded(self, item) ? NSOnState : NSOffState];
                    if ([_delegate respondsToSelector:@selector(outlineView:willDisplayOutlineCell:forTableColumn:item:)])
                        [_delegate outlineView:self willDisplayOutlineCell:_markerCell forTableColumn:column item:item];
                    [_markerCell setControlView:self];
                    [_markerCell drawWithFrame:outlineCellFrame inView:self];
                }
            }
        }
    }
}

- (void)mouseDown:(NSEvent *)event {
    NSPoint location = [self convertPoint:[event locationInWindow] fromView:nil];

    _clickedColumn = [self columnAtPoint:location];
    _clickedRow = [self rowAtPoint:location];
    _clickedItem = [self itemAtRow:_clickedRow];

    if (_clickedColumn >= 0 && _clickedRow >= 0 &&
        _clickedColumn < (NSInteger)[_tableColumns count] &&
        [_tableColumns objectAtIndex:(NSUInteger)_clickedColumn] == [self outlineTableColumn]) {
        if (NSPointInRect(location, [self frameOfOutlineCellAtRow:_clickedRow]) && [self isExpandable:_clickedItem]) {
            if (!isItemExpanded(self, _clickedItem))
                [self expandItem:_clickedItem];
            else
                [self collapseItem:_clickedItem];
            return;
        }
    }

    [super mouseDown:event];
}

- (BOOL)delegateShouldSelectTableColumn:(NSTableColumn *)tableColumn {
    if ([_delegate respondsToSelector:@selector(outlineView:shouldSelectTableColumn:)])
        return [_delegate outlineView:self shouldSelectTableColumn:tableColumn];
    return YES;
}

- (BOOL)delegateShouldSelectRow:(NSInteger)row {
    if ([self _isGroupRow:row])
        return NO;
    if ([_delegate respondsToSelector:@selector(outlineView:shouldSelectItem:)])
        return [_delegate outlineView:self shouldSelectItem:[self itemAtRow:row]];
    return YES;
}

- (BOOL)delegateShouldEditTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row {
    if ([_delegate respondsToSelector:@selector(outlineView:shouldEditTableColumn:item:)])
        return [_delegate outlineView:self shouldEditTableColumn:tableColumn item:[self itemAtRow:row]];
    return YES;
}

- (BOOL)delegateSelectionShouldChange {
    if ([_delegate respondsToSelector:@selector(selectionShouldChangeInOutlineView:)])
        return [_delegate selectionShouldChangeInOutlineView:self];
    return YES;
}

- (void)noteSelectionIsChanging {
    [[NSNotificationCenter defaultCenter] postNotificationName:NSOutlineViewSelectionIsChangingNotification object:self];
}

- (void)noteSelectionDidChange {
    [[NSNotificationCenter defaultCenter] postNotificationName:NSOutlineViewSelectionDidChangeNotification object:self];
}

- (void)noteColumnDidResizeWithOldWidth:(CGFloat)oldWidth {
    [[NSNotificationCenter defaultCenter] postNotificationName:NSOutlineViewColumnDidResizeNotification
                                                        object:self
                                                      userInfo:[NSDictionary dictionaryWithObjectsAndKeys:
                                                                [NSNumber numberWithDouble:(double)oldWidth], @"NSOldWidth", nil]];
}

- (BOOL)dataSourceCanSetObjectValue {
    return [_dataSource respondsToSelector:@selector(outlineView:setObjectValue:forTableColumn:byItem:)];
}

- (void)dataSourceSetObjectValue:(id)object forTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row {
    [_dataSource outlineView:self setObjectValue:object forTableColumn:tableColumn byItem:[self itemAtRow:row]];
}

- (id)dataSourceObjectValueForTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row {
    return [_dataSource outlineView:self objectValueForTableColumn:tableColumn byItem:[self itemAtRow:row]];
}

- (void)_willDisplayCell:(NSCell *)cell forTableColumn:(NSTableColumn *)column row:(NSInteger)row {
    if ([_delegate respondsToSelector:@selector(outlineView:willDisplayCell:forTableColumn:item:)])
        [_delegate outlineView:self willDisplayCell:cell forTableColumn:column item:[self itemAtRow:row]];
}

- (void)moveLeft:(id)sender {
    (void)sender;
    NSInteger row = [self selectedRow];
    if (row < 0 || row >= [self numberOfRows])
        return;
    id item = [self itemAtRow:row];
    if (item == nil)
        return;
    if ([self isExpandable:item] && [self isItemExpanded:item]) {
        [self collapseItem:item];
        if (row < [self numberOfRows]) {
            [self selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)row]
              byExtendingSelection:NO];
            [self scrollRowToVisible:row];
        }
    } else {
        id parent = [self parentForItem:item];
        if (parent != nil) {
            NSInteger parentRow = [self rowForItem:parent];
            if (parentRow >= 0) {
                [self selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)parentRow]
                  byExtendingSelection:NO];
                [self scrollRowToVisible:parentRow];
            }
        }
    }
}

- (void)moveRight:(id)sender {
    (void)sender;
    NSInteger row = [self selectedRow];
    if (row < 0 || row >= [self numberOfRows])
        return;
    id item = [self itemAtRow:row];
    if (item != nil && [self isExpandable:item] && ![self isItemExpanded:item]) {
        [self expandItem:item];
    }
}

@end
