/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSTableRowView.h — Modern macOS view-based NSTableView row container
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <AppKit/NSView.h>
#import <AppKit/NSCell.h>
#import <AppKit/NSTableCellView.h>
#import <AppKit/AppKitExport.h>

@class NSColor;

#ifndef EDEN_NSTABLEVIEWSELECTIONHIGHLIGHTSTYLE_DEFINED
#define EDEN_NSTABLEVIEWSELECTIONHIGHLIGHTSTYLE_DEFINED
enum {
    NSTableViewSelectionHighlightStyleNone = -1,
    NSTableViewSelectionHighlightStyleRegular = 0,
    NSTableViewSelectionHighlightStyleSourceList = 1,
};
typedef NSInteger NSTableViewSelectionHighlightStyle;
#endif

typedef NS_ENUM(NSInteger, NSTableViewDraggingDestinationFeedbackStyle) {
    NSTableViewDraggingDestinationFeedbackStyleNone = -1,
    NSTableViewDraggingDestinationFeedbackStyleRegular = 0,
    NSTableViewDraggingDestinationFeedbackStyleSourceList = 1,
    NSTableViewDraggingDestinationFeedbackStyleFeedback = 2
};

@interface NSTableRowView : NSView {
    NSTableViewSelectionHighlightStyle _selectionHighlightStyle;
    BOOL _emphasized;
    BOOL _groupRowStyle;
    BOOL _selected;
    BOOL _previousRowSelected;
    BOOL _nextRowSelected;
    BOOL _floating;
    BOOL _targetForDropOperation;
    NSTableViewDraggingDestinationFeedbackStyle _draggingDestinationFeedbackStyle;
    CGFloat _indentationForDropOperation;
    NSColor *_backgroundColor;
    NSMutableArray *_columnViews;
    NSInteger _rowIndex;
    BOOL _drawsHorizontalSeparator;
}

@property NSTableViewSelectionHighlightStyle selectionHighlightStyle;
@property (getter=isEmphasized) BOOL emphasized;
@property (getter=isGroupRowStyle) BOOL groupRowStyle;
@property (getter=isSelected) BOOL selected;
@property (getter=isPreviousRowSelected) BOOL previousRowSelected;
@property (getter=isNextRowSelected) BOOL nextRowSelected;
@property (getter=isFloating) BOOL floating;
@property (getter=isTargetForDropOperation) BOOL targetForDropOperation;
@property NSTableViewDraggingDestinationFeedbackStyle draggingDestinationFeedbackStyle;
@property CGFloat indentationForDropOperation;
@property (readonly) NSBackgroundStyle interiorBackgroundStyle;
@property (copy) NSColor *backgroundColor;
@property (readonly) NSInteger numberOfColumns;

- (NSTableViewSelectionHighlightStyle)selectionHighlightStyle;
- (void)setSelectionHighlightStyle:(NSTableViewSelectionHighlightStyle)style;

- (BOOL)isEmphasized;
- (void)setEmphasized:(BOOL)emphasized;

- (BOOL)isGroupRowStyle;
- (void)setGroupRowStyle:(BOOL)groupRowStyle;

- (BOOL)isSelected;
- (void)setSelected:(BOOL)selected;

- (BOOL)isPreviousRowSelected;
- (void)setPreviousRowSelected:(BOOL)previousRowSelected;

- (BOOL)isNextRowSelected;
- (void)setNextRowSelected:(BOOL)nextRowSelected;

- (BOOL)isFloating;
- (void)setFloating:(BOOL)floating;

- (BOOL)isTargetForDropOperation;
- (void)setTargetForDropOperation:(BOOL)target;

- (NSTableViewDraggingDestinationFeedbackStyle)draggingDestinationFeedbackStyle;
- (void)setDraggingDestinationFeedbackStyle:(NSTableViewDraggingDestinationFeedbackStyle)style;

- (CGFloat)indentationForDropOperation;
- (void)setIndentationForDropOperation:(CGFloat)indentation;

- (NSBackgroundStyle)interiorBackgroundStyle;

- (NSColor *)backgroundColor;
- (void)setBackgroundColor:(NSColor *)color;

- (NSInteger)numberOfColumns;
- (id)viewAtColumn:(NSInteger)column;

- (void)drawBackgroundInRect:(NSRect)dirtyRect;
- (void)drawSelectionInRect:(NSRect)dirtyRect;
- (void)drawSeparatorInRect:(NSRect)dirtyRect;
- (void)drawDraggingDestinationFeedbackInRect:(NSRect)dirtyRect;

- (void)prepareForReuse;

/* Internal helpers used by NSTableView */
- (void)_setColumnViews:(NSArray *)views;
- (NSArray *)_columnViews;
- (NSInteger)_rowIndex;
- (void)_setRowIndex:(NSInteger)row;
- (void)_setDrawsHorizontalSeparator:(BOOL)flag;

@end
