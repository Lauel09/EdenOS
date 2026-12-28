/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSTableHeaderView.h>
#import <AppKit/NSTableView.h>
#import <AppKit/NSTableColumn.h>
#import <AppKit/NSCell.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsStyle.h>
#import <AppKit/NSCursor.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSScrollView.h>
#import <AppKit/NSClipView.h>
#import <Foundation/NSKeyedArchiver.h>
#import <AppKit/NSRaise.h>

@interface NSTableView(NSTableView_private)
-(void)noteColumnDidResizeWithOldWidth:(float)oldWidth;
@end

@implementation NSTableHeaderView

-initWithCoder:(NSCoder *)coder {
   [super initWithCoder:coder];
   
   if([coder allowsKeyedCoding]){
    // NSKeyedUnarchiver *keyed=(NSKeyedUnarchiver *)coder;
    // nothing
   }
   return self;
}

-(NSTableView *)tableView {
    return _tableView;
}

-(NSInteger)resizedColumn {
    return _resizedColumn;
}

-(NSInteger)draggedColumn {
    NSUnimplementedMethod();
    return -1;
}

-(CGFloat)draggedDistance {
    NSUnimplementedMethod();
    return -1;
}

-(void)setTableView:(NSTableView *)tableView {
    _tableView = tableView;
}

-(NSRect)headerRectOfColumn:(NSInteger)column {
    NSArray *tableColumns = [_tableView tableColumns];
    NSRect headerRect = _bounds;

    if (column < 0 || column >= (NSInteger)[tableColumns count]) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"headerRectOfColumn: invalid index %ld (valid {%d, %lu})",
            (long)column, 0, (unsigned long)[tableColumns count]];
    }

    NSRect colRect = [_tableView rectOfColumn:column];
    if (NSIsEmptyRect(colRect))
        return NSZeroRect;

    headerRect.origin.x = colRect.origin.x;
    headerRect.size.width = colRect.size.width;
    return headerRect;
}

-(NSInteger)columnAtPoint:(NSPoint)point {
    NSInteger i, count = (NSInteger)[[_tableView tableColumns] count];

    for (i = 0; i < count; ++i) {
        if (NSMouseInRect(point, [self headerRectOfColumn:i],[self isFlipped]))
            return i;
    }

    return NSNotFound;
}

-(void)drawRect:(NSRect)rect {
    (void)rect;
    NSArray *tableColumns = [_tableView tableColumns];
    NSInteger i, count = (NSInteger)[tableColumns count];

    [[self graphicsStyle] drawTableViewCornerInRect:_bounds];

    for (i = 0; i < count; ++i) {
        NSTableColumn *column = [tableColumns objectAtIndex:(NSUInteger)i];
        if ([column isHidden])
            continue;

        NSRect columnRect = [self headerRectOfColumn:i];
        [[column headerCell] setHighlighted:[_tableView isColumnSelected:i]];
        [[column headerCell] setControlView:self];
        [[column headerCell] drawWithFrame:columnRect inView:self];
    }
}

-(NSRect)_resizeRectAfterColumn:(NSInteger)column {
    NSRect rect=[self headerRectOfColumn:column];

    rect.origin.x = NSMaxX(rect) - 3;
    rect.size.width = 6;

    return rect;
}

-(NSRect)_resizeRectBeforeColumn:(NSInteger)column {
    NSRect rect=[self headerRectOfColumn:column];

    rect.origin.x -= 2;
    rect.size.width = 6;

    return rect;
}

-(void)mouseDown:(NSEvent *)theEvent {
    NSPoint location = [self convertPoint:[theEvent locationInWindow] fromView:nil];
    NSArray *tableColumns = [_tableView tableColumns];
    NSInteger count = (NSInteger)[tableColumns count];

    if ([_tableView allowsColumnResizing]) {
        for (NSInteger i = 0; i < count; ++i) {
            NSTableColumn *resizingColumn = [tableColumns objectAtIndex:(NSUInteger)i];
            if ([resizingColumn isHidden])
                continue;
            if (NSMouseInRect(location, [self _resizeRectAfterColumn:i], [self isFlipped])) {
                if (![resizingColumn isResizable])
                    return;

                // if there is any editing going on, we have to end it. Apple ends editing, sends the
                // setObjectValue, but does NOT select any following cells. sending nil to textDidEndEditing
                // will cause a 0 or NSIllegalTextMovement, so no editing chain stuff will happen.
                if ([_tableView editedColumn] != -1 || [_tableView editedRow] != -1)
                    [[self window] endEditingFor:nil];

                CGFloat resizedColumnWidth = [resizingColumn width];
                CGFloat colMinX = NSMinX([self headerRectOfColumn:i]);

                _resizedColumn = i;
                do {
                    theEvent = [[self window] nextEventMatchingMask:NSLeftMouseUpMask|NSLeftMouseDraggedMask];
                    NSPoint newPoint = [self convertPoint:[theEvent locationInWindow] fromView:nil];
                    CGFloat newWidth = newPoint.x - colMinX;

                    [resizingColumn setWidth:newWidth];
                    [_tableView tile];

                    NSRect newRect;
                    newRect.origin = [_tableView convertPoint:newPoint fromView:self];
                    newRect.size = NSMakeSize(10, 10);
                    [_tableView scrollRectToVisible:newRect];
                } while ([theEvent type] != NSLeftMouseUp);

                [[self window] invalidateCursorRectsForView:self];
                [_tableView noteColumnDidResizeWithOldWidth:resizedColumnWidth];

                _resizedColumn = -1;
                return;
            }
        }
    }

    NSInteger clickedColumn = [self columnAtPoint:location];
    if (clickedColumn < 0 || clickedColumn >= count)
        return;

    NSTableColumn *column = [tableColumns objectAtIndex:(NSUInteger)clickedColumn];
    if ([[_tableView delegate] respondsToSelector:@selector(tableView:mouseDownInHeaderOfTableColumn:)])
        [[_tableView delegate] tableView:_tableView mouseDownInHeaderOfTableColumn:column];

    NSEvent *upEvent = theEvent;
    while ([upEvent type] != NSLeftMouseUp) {
        upEvent = [[self window] nextEventMatchingMask:NSLeftMouseUpMask|NSLeftMouseDraggedMask];
    }
    NSPoint upLocation = [self convertPoint:[upEvent locationInWindow] fromView:nil];
    if ([self columnAtPoint:upLocation] != clickedColumn)
        return;

    if ([_tableView allowsColumnSelection]) {
        if ([theEvent modifierFlags] & NSAlternateKeyMask) {		// extend/change selection
            if ([_tableView isColumnSelected:clickedColumn])		// deselect previously selected?
                [_tableView deselectColumn:clickedColumn];
            else if ([_tableView allowsMultipleSelection] == YES) {
                [_tableView selectColumn:clickedColumn byExtendingSelection:YES];	// add to selection
            }
        }
        else if ([theEvent modifierFlags] & NSShiftKeyMask) {
            NSInteger startColumn = [_tableView selectedColumn];
            NSInteger endColumn = clickedColumn;

            if (startColumn == -1)
                startColumn = 0;
            if (startColumn > endColumn) {
                endColumn = startColumn;
                startColumn = clickedColumn;
            }

            [_tableView deselectAll:nil];
            while (startColumn <= endColumn)
                [_tableView selectColumn:startColumn++ byExtendingSelection:YES];
        }
        else
            [_tableView selectColumn:clickedColumn byExtendingSelection:NO];
    }

    if ([[_tableView delegate] respondsToSelector:@selector(tableView:didClickTableColumn:)])
        [[_tableView delegate] tableView:_tableView didClickTableColumn:column];

    [column _sort];
}

-(void)resetCursorRects {
    NSArray *tableColumns = [_tableView tableColumns];
    NSInteger count = (NSInteger)[tableColumns count];

    for (NSInteger i = 0; i < count; ++i) {
        NSTableColumn *column = [tableColumns objectAtIndex:(NSUInteger)i];
        if (![column isHidden] && [column isResizable])
            [self addCursorRect:[self _resizeRectAfterColumn:i] cursor:[NSCursor resizeLeftRightCursor]];
    }
}

-(void)resizeWithOldSuperviewSize:(NSSize)size {
    [self resetCursorRects];
}

@end
