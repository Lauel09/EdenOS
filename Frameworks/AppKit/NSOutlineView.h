/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
                 2026 EdenOS Contributors (View-based NSOutlineView, 64-bit ABI)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSTableView.h>
#import <AppKit/NSDragging.h>
#import <AppKit/AppKitExport.h>

@class NSTableColumn, NSButtonCell;

APPKIT_EXPORT NSString *const NSOutlineViewItemWillExpandNotification;
APPKIT_EXPORT NSString *const NSOutlineViewItemDidExpandNotification;
APPKIT_EXPORT NSString *const NSOutlineViewItemWillCollapseNotification;
APPKIT_EXPORT NSString *const NSOutlineViewItemDidCollapseNotification;

APPKIT_EXPORT NSString *const NSOutlineViewColumnDidMoveNotification;
APPKIT_EXPORT NSString *const NSOutlineViewColumnDidResizeNotification;

APPKIT_EXPORT NSString *const NSOutlineViewSelectionDidChangeNotification;
APPKIT_EXPORT NSString *const NSOutlineViewSelectionIsChangingNotification;

APPKIT_EXPORT NSString *const NSOutlineViewDisclosureButtonKey;

@protocol NSOutlineViewDataSource;
@protocol NSOutlineViewDelegate;

@interface NSOutlineView : NSTableView {
    NSTableColumn *_outlineTableColumn;
    NSMapTable *_rowToItem;
    NSMapTable *_itemToRow;
    NSMapTable *_itemToParent;
    NSMapTable *_itemToLevel;
    NSMapTable *_itemToExpansionState;
    NSMapTable *_itemToNumberOfChildren;

    NSInteger _numberOfCachedRows;
    BOOL _rowCacheValid;
    NSButtonCell *_markerCell;
    NSSize _markerSize;
    id _clickedItem;
    CGFloat _widestColumnWidth;

    CGFloat _indentationPerLevel;
    BOOL _indentationMarkerFollowsCell;
    BOOL _autoresizesOutlineColumn;
    BOOL _autosaveExpandedItems;
    BOOL _stronglyReferencesItems;
    CGFloat _editingCellPadding;
}

@property (assign) NSTableColumn *outlineTableColumn;
@property CGFloat indentationPerLevel;
@property BOOL indentationMarkerFollowsCell;
@property BOOL autoresizesOutlineColumn;
@property BOOL autosaveExpandedItems;
@property BOOL stronglyReferencesItems;

- (NSTableColumn *)outlineTableColumn;

- (id)itemAtRow:(NSInteger)row;
- (NSInteger)rowForItem:(id)item;
- (id)parentForItem:(id)item;

- (BOOL)isExpandable:(id)item;
- (NSInteger)levelForItem:(id)item;
- (NSInteger)levelForRow:(NSInteger)row;
- (BOOL)isItemExpanded:(id)item;
- (CGFloat)indentationPerLevel;

- (BOOL)autoresizesOutlineColumn;
- (BOOL)indentationMarkerFollowsCell;
- (BOOL)autosaveExpandedItems;
- (BOOL)stronglyReferencesItems;

- (void)setOutlineTableColumn:(NSTableColumn *)tableColumn;

- (void)setIndentationPerLevel:(CGFloat)value;
- (void)setAutoresizesOutlineColumn:(BOOL)flag;
- (void)setIndentationMarkerFollowsCell:(BOOL)flag;
- (void)setAutosaveExpandedItems:(BOOL)flag;
- (void)setStronglyReferencesItems:(BOOL)flag;

- (void)expandItem:(id)item expandChildren:(BOOL)expandChildren;
- (void)expandItem:(id)item;
- (void)collapseItem:(id)item collapseChildren:(BOOL)collapseChildren;
- (void)collapseItem:(id)item;
- (void)reloadItem:(id)item reloadChildren:(BOOL)reloadChildren;
- (void)reloadItem:(id)item;

- (void)insertItemsAtIndexes:(NSIndexSet *)indexes inParent:(id)parent withAnimation:(NSTableViewAnimationOptions)animationOptions;
- (void)removeItemsAtIndexes:(NSIndexSet *)indexes inParent:(id)parent withAnimation:(NSTableViewAnimationOptions)animationOptions;
- (void)moveItemAtIndex:(NSInteger)fromIndex inParent:(id)oldParent toIndex:(NSInteger)toIndex inParent:(id)newParent;

- (void)setDropItem:(id)item dropChildIndex:(NSInteger)index;
- (BOOL)shouldCollapseAutoExpandedItemsForDeposited:(BOOL)collapse;

- (NSRect)frameOfOutlineCellAtRow:(NSInteger)row;

@end

@protocol NSOutlineViewDataSource <NSObject>
@optional
- (NSInteger)outlineView:(NSOutlineView *)outlineView numberOfChildrenOfItem:(id)item;
- (id)outlineView:(NSOutlineView *)outlineView child:(NSInteger)index ofItem:(id)item;
- (BOOL)outlineView:(NSOutlineView *)outlineView isItemExpandable:(id)item;
- (id)outlineView:(NSOutlineView *)outlineView objectValueForTableColumn:(NSTableColumn *)tableColumn byItem:(id)item;
- (void)outlineView:(NSOutlineView *)outlineView setObjectValue:(id)object forTableColumn:(NSTableColumn *)tableColumn byItem:(id)item;
- (NSDragOperation)outlineView:(NSOutlineView *)outlineView validateDrop:(id<NSDraggingInfo>)info proposedItem:(id)item proposedChildIndex:(NSInteger)index;
- (BOOL)outlineView:(NSOutlineView *)outlineView acceptDrop:(id<NSDraggingInfo>)info item:(id)item childIndex:(NSInteger)index;
@end

@protocol NSOutlineViewDelegate <NSObject>
@optional
- (NSView *)outlineView:(NSOutlineView *)outlineView viewForTableColumn:(NSTableColumn *)tableColumn item:(id)item;
- (NSTableRowView *)outlineView:(NSOutlineView *)outlineView rowViewForItem:(id)item;
- (BOOL)outlineView:(NSOutlineView *)outlineView isGroupItem:(id)item;
- (CGFloat)outlineView:(NSOutlineView *)outlineView heightOfRowByItem:(id)item;
- (BOOL)outlineView:(NSOutlineView *)outlineView shouldExpandItem:(id)item;
- (BOOL)outlineView:(NSOutlineView *)outlineView shouldCollapseItem:(id)item;
- (BOOL)selectionShouldChangeInOutlineView:(NSOutlineView *)outlineView;
- (BOOL)outlineView:(NSOutlineView *)outlineView shouldEditTableColumn:(NSTableColumn *)tableColumn item:(id)item;
- (BOOL)outlineView:(NSOutlineView *)outlineView shouldSelectItem:(id)item;
- (BOOL)outlineView:(NSOutlineView *)outlineView shouldSelectTableColumn:(NSTableColumn *)tableColumn;
- (void)outlineView:(NSOutlineView *)outlineView willDisplayCell:(id)cell forTableColumn:(NSTableColumn *)tableColumn item:(id)item;
- (void)outlineView:(NSOutlineView *)outlineView willDisplayOutlineCell:(id)cell forTableColumn:(NSTableColumn *)tableColumn item:(id)item;
- (void)outlineViewItemWillExpand:(NSNotification *)note;
- (void)outlineViewItemDidExpand:(NSNotification *)note;
- (void)outlineViewItemWillCollapse:(NSNotification *)note;
- (void)outlineViewItemDidCollapse:(NSNotification *)note;
- (void)outlineViewColumnDidMove:(NSNotification *)note;
- (void)outlineViewColumnDidResize:(NSNotification *)note;
- (void)outlineViewSelectionIsChanging:(NSNotification *)note;
- (void)outlineViewSelectionDidChange:(NSNotification *)note;
@end

@interface NSObject (NSOutlineView_dataSource)
- (NSInteger)outlineView:(NSOutlineView *)outlineView numberOfChildrenOfItem:(id)item;
- (BOOL)outlineView:(NSOutlineView *)outlineView isItemExpandable:(id)item;
- (id)outlineView:(NSOutlineView *)outlineView child:(NSInteger)index ofItem:(id)item;
- (id)outlineView:(NSOutlineView *)outlineView objectValueForTableColumn:(NSTableColumn *)tableColumn byItem:(id)item;
- (void)outlineView:(NSOutlineView *)outlineView setObjectValue:(id)object forTableColumn:(NSTableColumn *)tableColumn byItem:(id)item;
@end

@interface NSObject (NSOutlineView_delegate)
- (NSView *)outlineView:(NSOutlineView *)outlineView viewForTableColumn:(NSTableColumn *)tableColumn item:(id)item;
- (NSTableRowView *)outlineView:(NSOutlineView *)outlineView rowViewForItem:(id)item;
- (BOOL)outlineView:(NSOutlineView *)outlineView isGroupItem:(id)item;
- (CGFloat)outlineView:(NSOutlineView *)outlineView heightOfRowByItem:(id)item;
- (BOOL)outlineView:(NSOutlineView *)outlineView shouldExpandItem:(id)item;
- (BOOL)outlineView:(NSOutlineView *)outlineView shouldCollapseItem:(id)item;
- (BOOL)selectionShouldChangeInOutlineView:(NSOutlineView *)outlineView;
- (BOOL)outlineView:(NSOutlineView *)outlineView shouldEditTableColumn:(NSTableColumn *)tableColumn item:(id)item;
- (BOOL)outlineView:(NSOutlineView *)outlineView shouldSelectItem:(id)item;
- (BOOL)outlineView:(NSOutlineView *)outlineView shouldSelectTableColumn:(NSTableColumn *)tableColumn;
- (void)outlineView:(NSOutlineView *)outlineView willDisplayCell:(id)cell forTableColumn:(NSTableColumn *)tableColumn item:(id)item;
- (void)outlineView:(NSOutlineView *)outlineView willDisplayOutlineCell:(id)cell forTableColumn:(NSTableColumn *)tableColumn item:(id)item;
@end

@interface NSObject (NSOutlineView_notifications)
- (void)outlineViewItemWillExpand:(NSNotification *)note;
- (void)outlineViewItemDidExpand:(NSNotification *)note;
- (void)outlineViewItemWillCollapse:(NSNotification *)note;
- (void)outlineViewItemDidCollapse:(NSNotification *)note;
- (void)outlineViewColumnDidMove:(NSNotification *)note;
- (void)outlineViewColumnDidResize:(NSNotification *)note;
- (void)outlineViewSelectionIsChanging:(NSNotification *)note;
- (void)outlineViewSelectionDidChange:(NSNotification *)note;
@end

@interface NSObject (NSOutlineView_cellSizing)
- (CGFloat)outlineView:(NSOutlineView *)outlineView widthOfCell:(id)cell forTableColumn:(NSTableColumn *)tableColumn byItem:(id)item;
@end
