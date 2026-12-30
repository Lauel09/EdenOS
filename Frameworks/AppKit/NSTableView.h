/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
                 2009 Markus Hitter <mah@jump-ing.de>
                 2026 EdenOS Contributors (View-based NSTableView, 64-bit ABI, O(log N) row cache)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSControl.h>
#import <AppKit/NSDragging.h>
#import <AppKit/NSTableCellView.h>
#import <AppKit/NSTableRowView.h>

@class NSTableHeaderView, NSTableColumn, NSNib;

APPKIT_EXPORT NSString *const NSTableViewSelectionIsChangingNotification;
APPKIT_EXPORT NSString *const NSTableViewSelectionDidChangeNotification;
APPKIT_EXPORT NSString *const NSTableViewColumnDidMoveNotification;
APPKIT_EXPORT NSString *const NSTableViewColumnDidResizeNotification;

enum {
    NSTableViewGridNone = 0,
    NSTableViewSolidVerticalGridLineMask = 1 << 0,
    NSTableViewSolidHorizontalGridLineMask = 1 << 1,
    NSTableViewDashedHorizontalGridLineMask = 1 << 3
};

enum {
    NSTableViewStyleAutomatic = 0,
    NSTableViewStyleFullWidth = 1,
    NSTableViewStyleInset = 2,
    NSTableViewStyleSourceList = 3,
    NSTableViewStylePlain = 4,
};
typedef NSInteger NSTableViewStyle;

typedef NS_ENUM(NSUInteger, NSTableViewColumnAutoresizingStyle) {
    NSTableViewNoColumnAutoresizing = 0,
    NSTableViewUniformColumnAutoresizingStyle = 1,
    NSTableViewSequentialColumnAutoresizingStyle = 2,
    NSTableViewReverseSequentialColumnAutoresizingStyle = 3,
    NSTableViewLastColumnOnlyAutoresizingStyle = 4,
    NSTableViewFirstColumnOnlyAutoresizingStyle = 5,
};

typedef NS_ENUM(NSUInteger, NSTableViewDropOperation) {
    NSTableViewDropOn,
    NSTableViewDropAbove
};

typedef NS_OPTIONS(NSUInteger, NSTableViewAnimationOptions) {
    NSTableViewAnimationEffectNone = 0x0,
    NSTableViewAnimationEffectFade = 0x1,
    NSTableViewAnimationEffectGap = 0x2,
    NSTableViewAnimationSlideUp = 0x10,
    NSTableViewAnimationSlideDown = 0x20,
    NSTableViewAnimationSlideLeft = 0x30,
    NSTableViewAnimationSlideRight = 0x40
};

@protocol NSTableViewDataSource;
@protocol NSTableViewDelegate;

@interface NSTableView : NSControl {
    id _target;
    SEL _action;
    SEL _doubleAction;

    id _delegate;
    id _dataSource;

    NSTableHeaderView *_headerView;
    NSView *_cornerView;
    NSMutableArray *_tableColumns;

    NSInteger _rowHeightsCount;
    NSInteger _rowHeightsCapacity;
    CGFloat *_rowHeights;
    CGFloat *_rowOrigins;
    BOOL _rowOriginsValid;
    CGFloat _standardRowHeight;
    NSColor *_backgroundColor;
    NSColor *_gridColor;
    BOOL _allowsColumnReordering;
    BOOL _allowsColumnResizing;
    BOOL _autoresizesAllColumnsToFit;
    BOOL _allowsMultipleSelection;
    BOOL _allowsEmptySelection;
    BOOL _allowsColumnSelection;
    NSSize _intercellSpacing;

    BOOL _alternatingRowBackground;
    NSUInteger _gridStyleMask;
    NSTableViewSelectionHighlightStyle _selectionHighlightStyle;

    // temp ivars
    NSMutableArray *_selectedColumns;
    NSIndexSet *_selectedRowIndexes;
    NSInteger _clickedColumn, _clickedRow;
    NSInteger _editedColumn, _editedRow;
    NSInteger _numberOfRows;
    id _editingCell;
    NSRect _editingFrame, _editingBorder;
    NSArray *_sortDescriptors;

    NSInteger _draggingRow;

    // View-based table state
    NSMutableDictionary *_registeredNibs;
    NSMutableDictionary *_reusePool;
    NSMutableArray *_rowViewReusePool;
    NSMutableDictionary *_visibleRowViews;
    NSTableRowView *_floatingGroupRowView;
    NSInteger _floatingGroupRowIndex;
    BOOL _usesAutomaticRowHeights;
    BOOL _floatsGroupRows;
    NSTableViewRowSizeStyle _rowSizeStyle;
    NSInteger _updateNesting;
    BOOL _inLayoutVisibleRows;
    NSClipView *_observedClipView;
}

@property (assign) id dataSource;
@property (assign) id delegate;
@property CGFloat rowHeight;
@property NSSize intercellSpacing;
@property (copy) NSColor *backgroundColor;
@property (copy) NSColor *gridColor;
@property BOOL usesAlternatingRowBackgroundColors;
@property NSTableViewSelectionHighlightStyle selectionHighlightStyle;
@property NSTableViewStyle style;
@property (readonly) NSTableViewStyle effectiveStyle;
@property NSTableViewColumnAutoresizingStyle columnAutoresizingStyle;
@property BOOL usesAutomaticRowHeights;
@property BOOL floatsGroupRows;
@property NSTableViewRowSizeStyle rowSizeStyle;
@property BOOL allowsMultipleSelection;
@property BOOL allowsEmptySelection;
@property BOOL allowsColumnSelection;
@property BOOL allowsColumnReordering;
@property BOOL allowsColumnResizing;
@property (readonly) NSInteger numberOfRows;
@property (readonly) NSInteger numberOfColumns;

- (SEL)doubleAction;

- (id)dataSource;
- (id)delegate;

- (NSView *)headerView;
- (NSView *)cornerView;

- (CGFloat)rowHeight;
- (NSSize)intercellSpacing;
- (NSColor *)backgroundColor;
- (NSColor *)gridColor;
- (NSString *)autosaveName;

- (BOOL)drawsGrid;
- (BOOL)allowsColumnReordering;
- (BOOL)allowsColumnResizing;
- (BOOL)autoresizesAllColumnsToFit;
- (BOOL)allowsMultipleSelection;
- (BOOL)allowsEmptySelection;
- (BOOL)allowsColumnSelection;
- (BOOL)autosaveTableColumns;

- (BOOL)usesAlternatingRowBackgroundColors;
- (NSUInteger)gridStyleMask;
- (NSTableViewSelectionHighlightStyle)selectionHighlightStyle;
- (NSTableViewStyle)style;
- (NSTableViewStyle)effectiveStyle;
- (void)setStyle:(NSTableViewStyle)style;
- (NSTableViewColumnAutoresizingStyle)columnAutoresizingStyle;
- (void)setColumnAutoresizingStyle:(NSTableViewColumnAutoresizingStyle)style;

- (BOOL)usesAutomaticRowHeights;
- (void)setUsesAutomaticRowHeights:(BOOL)flag;
- (BOOL)floatsGroupRows;
- (void)setFloatsGroupRows:(BOOL)flag;
- (NSTableViewRowSizeStyle)rowSizeStyle;
- (void)setRowSizeStyle:(NSTableViewRowSizeStyle)style;

- (NSInteger)numberOfRows;
- (NSInteger)numberOfColumns;
- (NSArray *)tableColumns;
- (NSInteger)columnWithIdentifier:(NSUserInterfaceItemIdentifier)identifier;
- (NSTableColumn *)tableColumnWithIdentifier:(NSUserInterfaceItemIdentifier)identifier;

- (NSRect)rectOfRow:(NSInteger)row;
- (NSRect)rectOfColumn:(NSInteger)column;
- (NSRange)rowsInRect:(NSRect)rect;
- (NSRange)columnsInRect:(NSRect)rect;
- (NSInteger)rowAtPoint:(NSPoint)point;
- (NSInteger)columnAtPoint:(NSPoint)point;
- (NSRect)frameOfCellAtColumn:(NSInteger)column row:(NSInteger)row;

- (void)setDoubleAction:(SEL)action;

- (void)setDataSource:(id)dataSource;
- (void)setDelegate:(id)delegate;

- (void)setHeaderView:(NSTableHeaderView *)headerView;
- (void)setCornerView:(NSView *)view;

- (void)setRowHeight:(CGFloat)height;
- (void)setIntercellSpacing:(NSSize)size;
- (void)setBackgroundColor:(NSColor *)color;
- (void)setGridColor:(NSColor *)color;
- (void)setAutosaveName:(NSString *)name;

- (void)setDrawsGrid:(BOOL)flag;
- (void)setAllowsColumnReordering:(BOOL)flag;
- (void)setAllowsColumnResizing:(BOOL)flag;
- (void)setAutoresizesAllColumnsToFit:(BOOL)flag;
- (void)setAllowsMultipleSelection:(BOOL)flag;
- (void)setAllowsEmptySelection:(BOOL)flag;
- (void)setAllowsColumnSelection:(BOOL)flag;
- (void)setAutosaveTableColumns:(BOOL)flag;

- (void)setUsesAlternatingRowBackgroundColors:(BOOL)flag;
- (void)setGridStyleMask:(NSUInteger)gridStyle;
- (void)setSelectionHighlightStyle:(NSTableViewSelectionHighlightStyle)value;

- (void)addTableColumn:(NSTableColumn *)column;
- (void)removeTableColumn:(NSTableColumn *)column;
- (void)moveColumn:(NSInteger)columnIndex toColumn:(NSInteger)newIndex;

- (NSInteger)editedRow;
- (NSInteger)editedColumn;
- (void)editColumn:(NSInteger)column row:(NSInteger)row withEvent:(NSEvent *)event select:(BOOL)select;

- (NSInteger)clickedRow;
- (NSInteger)clickedColumn;
- (NSInteger)selectedRow;
- (NSInteger)selectedColumn;
- (NSInteger)numberOfSelectedRows;
- (NSInteger)numberOfSelectedColumns;
- (BOOL)isColumnSelected:(NSInteger)column;
- (BOOL)isRowSelected:(NSInteger)row;
- (NSEnumerator *)selectedRowEnumerator;
- (NSEnumerator *)selectedColumnEnumerator;
- (NSIndexSet *)selectedColumnIndexes;

- (void)selectRow:(NSInteger)row byExtendingSelection:(BOOL)extend;
- (void)selectColumn:(NSInteger)column byExtendingSelection:(BOOL)extend;
- (void)deselectRow:(NSInteger)row;
- (void)deselectColumn:(NSInteger)column;

- (void)selectAll:(id)sender;
- (void)deselectAll:(id)sender;

- (void)scrollRowToVisible:(NSInteger)index;
- (void)scrollColumnToVisible:(NSInteger)index;

- (void)noteNumberOfRowsChanged;
- (void)noteHeightOfRowsWithIndexesChanged:(NSIndexSet *)indexSet;
- (void)reloadData;
- (void)reloadDataForRowIndexes:(NSIndexSet *)rowIndexes columnIndexes:(NSIndexSet *)columnIndexes;
- (void)tile;

- (void)sizeLastColumnToFit;

- (void)highlightSelectionInClipRect:(NSRect)rect;

- (void)drawRow:(NSInteger)row clipRect:(NSRect)rect;
- (void)drawBackgroundInClipRect:(NSRect)rect;
- (void)drawGridInClipRect:(NSRect)rect;
- (NSCell *)preparedCellAtColumn:(NSInteger)columnNumber row:(NSInteger)row;

- (NSIndexSet *)selectedRowIndexes;
- (void)selectRowIndexes:(NSIndexSet *)indexes byExtendingSelection:(BOOL)extend;

- (NSArray *)sortDescriptors;
- (void)setSortDescriptors:(NSArray *)value;

/* Modern View-Based TableView APIs (macOS 10.7+) */
- (void)registerNib:(NSNib *)nib forIdentifier:(NSUserInterfaceItemIdentifier)identifier;
- (NSDictionary *)registeredNibsByIdentifier;
- (id)makeViewWithIdentifier:(NSUserInterfaceItemIdentifier)identifier owner:(id)owner;
- (id)viewAtColumn:(NSInteger)column row:(NSInteger)row makeIfNecessary:(BOOL)makeIfNecessary;
- (NSTableRowView *)rowViewAtRow:(NSInteger)row makeIfNecessary:(BOOL)makeIfNecessary;
- (void)enumerateAvailableRowViewsUsingBlock:(void (^)(NSTableRowView *rowView, NSInteger row))handler;
- (NSInteger)rowForView:(NSView *)view;
- (NSInteger)columnForView:(NSView *)view;

/* Animated Batch Updates */
- (void)beginUpdates;
- (void)endUpdates;
- (void)insertRowsAtIndexes:(NSIndexSet *)indexes withAnimation:(NSTableViewAnimationOptions)animationOptions;
- (void)removeRowsAtIndexes:(NSIndexSet *)indexes withAnimation:(NSTableViewAnimationOptions)animationOptions;
- (void)moveRowAtIndex:(NSInteger)oldIndex toIndex:(NSInteger)newIndex;

/* Subclass hooks for NSOutlineView */
- (BOOL)_isViewBased;
- (BOOL)_isGroupRow:(NSInteger)row;
- (NSTableRowView *)_makeRowViewForRow:(NSInteger)row;
- (NSView *)_makeCellViewForColumn:(NSTableColumn *)column row:(NSInteger)row;
- (void)_configureCellView:(NSView *)cellView inRowView:(NSTableRowView *)rowView forColumn:(NSInteger)colIndex row:(NSInteger)row;
- (void)_layoutVisibleRowViews;
- (void)_recycleAllRowViews;

@end

@protocol NSTableViewDataSource <NSObject>
@optional
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView;
- (id)tableView:(NSTableView *)tableView objectValueForTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (void)tableView:(NSTableView *)tableView setObjectValue:(id)object forTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (BOOL)tableView:(NSTableView *)tableView writeRowsWithIndexes:(NSIndexSet *)indexes toPasteboard:(NSPasteboard *)pasteboard;
- (NSDragOperation)tableView:(NSTableView *)tableView validateDrop:(id<NSDraggingInfo>)draggingInfo proposedRow:(NSInteger)proposedRow proposedDropOperation:(NSTableViewDropOperation)dropOperation;
- (BOOL)tableView:(NSTableView *)tableView acceptDrop:(id<NSDraggingInfo>)draggingInfo row:(NSInteger)row dropOperation:(NSTableViewDropOperation)dropOperation;
- (void)tableView:(NSTableView *)tableView sortDescriptorsDidChange:(NSArray *)oldDescriptors;
@end

@protocol NSTableViewDelegate <NSObject>
@optional
- (NSView *)tableView:(NSTableView *)tableView viewForTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (NSTableRowView *)tableView:(NSTableView *)tableView rowViewForRow:(NSInteger)row;
- (void)tableView:(NSTableView *)tableView didAddRowView:(NSTableRowView *)rowView forRow:(NSInteger)row;
- (void)tableView:(NSTableView *)tableView didRemoveRowView:(NSTableRowView *)rowView forRow:(NSInteger)row;
- (BOOL)tableView:(NSTableView *)tableView isGroupRow:(NSInteger)row;
- (BOOL)tableView:(NSTableView *)tableView shouldEditTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (BOOL)selectionShouldChangeInTableView:(NSTableView *)tableView;
- (CGFloat)tableView:(NSTableView *)tableView heightOfRow:(NSInteger)row;
- (BOOL)tableView:(NSTableView *)tableView shouldSelectRow:(NSInteger)row;
- (BOOL)tableView:(NSTableView *)tableView shouldSelectTableColumn:(NSTableColumn *)tableColumn;
- (void)tableView:(NSTableView *)tableView mouseDownInHeaderOfTableColumn:(NSTableColumn *)tableColumn;
- (void)tableView:(NSTableView *)tableView willDisplayCell:(id)cell forTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (void)tableViewSelectionIsChanging:(NSNotification *)note;
- (void)tableViewSelectionDidChange:(NSNotification *)note;
- (void)tableViewColumnDidMove:(NSNotification *)note;
- (void)tableViewColumnDidResize:(NSNotification *)note;
- (void)tableView:(NSTableView *)tableView didClickTableColumn:(NSTableColumn *)tableColumn;
@end

@interface NSObject (NSTableView_dataSource)
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView;
- (id)tableView:(NSTableView *)tableView objectValueForTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (void)tableView:(NSTableView *)tableView setObjectValue:(id)object forTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (BOOL)tableView:(NSTableView *)tableView writeRowsWithIndexes:(NSIndexSet *)indexes toPasteboard:(NSPasteboard *)pasteboard;
- (NSDragOperation)tableView:(NSTableView *)tableView validateDrop:(id<NSDraggingInfo>)draggingInfo proposedRow:(NSInteger)proposedRow proposedDropOperation:(NSTableViewDropOperation)dropOperation;
- (BOOL)tableView:(NSTableView *)tableView acceptDrop:(id<NSDraggingInfo>)draggingInfo row:(NSInteger)row dropOperation:(NSTableViewDropOperation)dropOperation;
- (void)tableView:(NSTableView *)tableView sortDescriptorsDidChange:(NSArray *)oldDescriptors;
@end

@interface NSObject (NSTableView_delegate)
- (NSView *)tableView:(NSTableView *)tableView viewForTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (NSTableRowView *)tableView:(NSTableView *)tableView rowViewForRow:(NSInteger)row;
- (void)tableView:(NSTableView *)tableView didAddRowView:(NSTableRowView *)rowView forRow:(NSInteger)row;
- (void)tableView:(NSTableView *)tableView didRemoveRowView:(NSTableRowView *)rowView forRow:(NSInteger)row;
- (BOOL)tableView:(NSTableView *)tableView isGroupRow:(NSInteger)row;
- (BOOL)tableView:(NSTableView *)tableView shouldEditTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (BOOL)selectionShouldChangeInTableView:(NSTableView *)tableView;
- (CGFloat)tableView:(NSTableView *)tableView heightOfRow:(NSInteger)row;
- (BOOL)tableView:(NSTableView *)tableView shouldSelectRow:(NSInteger)row;
- (BOOL)tableView:(NSTableView *)tableView shouldSelectTableColumn:(NSTableColumn *)tableColumn;
- (void)tableView:(NSTableView *)tableView mouseDownInHeaderOfTableColumn:(NSTableColumn *)tableColumn;
- (void)tableView:(NSTableView *)tableView willDisplayCell:(id)cell forTableColumn:(NSTableColumn *)tableColumn row:(NSInteger)row;
- (void)tableView:(NSTableView *)tableView didClickTableColumn:(NSTableColumn *)tableColumn;
@end

@interface NSObject (NSTableView_notifications)
- (void)tableViewSelectionIsChanging:(NSNotification *)note;
- (void)tableViewSelectionDidChange:(NSNotification *)note;
- (void)tableViewColumnDidMove:(NSNotification *)note;
- (void)tableViewColumnDidResize:(NSNotification *)note;
@end
