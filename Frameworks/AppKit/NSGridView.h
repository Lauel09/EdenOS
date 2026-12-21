/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSGridView.h -- AppKit CoreAutoLayout-backed 2D grid layout container:
 * NSGridView, NSGridRow, NSGridColumn, and NSGridCell.
 */

#import <AppKit/NSView.h>
#import <AppKit/NSView+AutoLayout.h>
#import <CoreAutoLayout/CoreAutoLayout.h>

extern const CGFloat NSGridViewSizeForContent;

typedef NS_ENUM(NSInteger, NSGridCellPlacement) {
    NSGridCellPlacementInherited = 0,
    NSGridCellPlacementNone      = 1,
    NSGridCellPlacementLeading   = 2,
    NSGridCellPlacementTop       = NSGridCellPlacementLeading,
    NSGridCellPlacementTrailing  = 3,
    NSGridCellPlacementBottom    = NSGridCellPlacementTrailing,
    NSGridCellPlacementCenter    = 4,
    NSGridCellPlacementFill      = 5
};

typedef NS_ENUM(NSInteger, NSGridRowAlignment) {
    NSGridRowAlignmentInherited     = 0,
    NSGridRowAlignmentNone          = 1,
    NSGridRowAlignmentFirstBaseline = 2,
    NSGridRowAlignmentLastBaseline  = 3
};

@class NSGridView, NSGridRow, NSGridColumn, NSGridCell;

@interface NSGridCell : NSObject <NSCoding> {
    NSView              *_contentView;
    NSGridRow           *_row;    /* weak */
    NSGridColumn        *_column; /* weak */
    NSGridCellPlacement  _xPlacement;
    NSGridCellPlacement  _yPlacement;
    NSGridRowAlignment   _rowAlignment;
    NSArray             *_customPlacementConstraints;

    /* Merge tracking (internal) */
    NSGridCell          *_mergeHead; /* weak; self if unmerged or head */
    NSUInteger           _colSpan;
    NSUInteger           _rowSpan;
}

+ (NSView *)emptyContentView;

@property (retain) NSView *contentView;
@property (readonly, assign) NSGridRow *row;
@property (readonly, assign) NSGridColumn *column;
@property NSGridCellPlacement xPlacement;
@property NSGridCellPlacement yPlacement;
@property NSGridRowAlignment rowAlignment;
@property (copy) NSArray *customPlacementConstraints;

@end

@interface NSGridRow : NSObject <NSCoding> {
    NSGridView          *_gridView; /* weak */
    NSMutableArray      *_cells;
    NSGridCellPlacement  _yPlacement;
    NSGridRowAlignment   _rowAlignment;
    CGFloat              _height;
    CGFloat              _topPadding;
    CGFloat              _bottomPadding;
    BOOL                 _hidden;
}

@property (readonly, assign) NSGridView *gridView;
@property (readonly) NSInteger numberOfCells;
@property NSGridCellPlacement yPlacement;
@property NSGridRowAlignment rowAlignment;
@property CGFloat height;
@property CGFloat topPadding;
@property CGFloat bottomPadding;
@property (getter=isHidden) BOOL hidden;

- (NSGridCell *)cellAtIndex:(NSInteger)index;
- (void)mergeCellsInRange:(NSRange)range;

@end

@interface NSGridColumn : NSObject <NSCoding> {
    NSGridView          *_gridView; /* weak */
    NSGridCellPlacement  _xPlacement;
    CGFloat              _width;
    CGFloat              _leadingPadding;
    CGFloat              _trailingPadding;
    BOOL                 _hidden;
}

@property (readonly, assign) NSGridView *gridView;
@property (readonly) NSInteger numberOfCells;
@property NSGridCellPlacement xPlacement;
@property CGFloat width;
@property CGFloat leadingPadding;
@property CGFloat trailingPadding;
@property (getter=isHidden) BOOL hidden;

- (NSGridCell *)cellAtIndex:(NSInteger)index;
- (void)mergeCellsInRange:(NSRange)range;

@end

@interface NSGridView : NSView {
    NSMutableArray      *_rows;
    NSMutableArray      *_columns;
    NSGridCellPlacement  _xPlacement;
    NSGridCellPlacement  _yPlacement;
    NSGridRowAlignment   _rowAlignment;
    CGFloat              _rowSpacing;
    CGFloat              _columnSpacing;

    NSMutableArray      *_managedConstraints;
    NSMutableArray      *_managedGuides;
}

+ (instancetype)gridViewWithNumberOfColumns:(NSInteger)columnCount rows:(NSInteger)rowCount;
+ (instancetype)gridViewWithViews:(NSArray *)rows;

@property (readonly) NSInteger numberOfRows;
@property (readonly) NSInteger numberOfColumns;
@property NSGridCellPlacement xPlacement;
@property NSGridCellPlacement yPlacement;
@property NSGridRowAlignment rowAlignment;
@property CGFloat rowSpacing;
@property CGFloat columnSpacing;

- (NSGridRow *)rowAtIndex:(NSInteger)index;
- (NSInteger)indexOfRow:(NSGridRow *)row;
- (NSGridColumn *)columnAtIndex:(NSInteger)index;
- (NSInteger)indexOfColumn:(NSGridColumn *)column;
- (NSGridCell *)cellAtColumnIndex:(NSInteger)columnIndex rowIndex:(NSInteger)rowIndex;
- (NSGridCell *)cellForView:(NSView *)view;

- (NSGridRow *)addRowWithViews:(NSArray *)views;
- (NSGridRow *)insertRowAtIndex:(NSInteger)index withViews:(NSArray *)views;
- (void)moveRowAtIndex:(NSInteger)fromIndex toIndex:(NSInteger)toIndex;
- (void)removeRowAtIndex:(NSInteger)index;

- (NSGridColumn *)addColumnWithViews:(NSArray *)views;
- (NSGridColumn *)insertColumnAtIndex:(NSInteger)index withViews:(NSArray *)views;
- (void)moveColumnAtIndex:(NSInteger)fromIndex toIndex:(NSInteger)toIndex;
- (void)removeColumnAtIndex:(NSInteger)index;

- (void)mergeCellsInHorizontalRange:(NSRange)hRange verticalRange:(NSRange)vRange;

@end
