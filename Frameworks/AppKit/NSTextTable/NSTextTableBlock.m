/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSTextTableBlock.h>
#import <AppKit/NSTextTable.h>
#import <Foundation/NSException.h>

@implementation NSTextTableBlock

- (id)init {
    [NSException raise:NSInternalInconsistencyException
                format:@"Non-designated initializer called for NSTextTableBlock"];
    return nil;
}

- (id)initWithTable:(NSTextTable *)table
        startingRow:(NSInteger)startingRow
            rowSpan:(NSInteger)rowSpan
     startingColumn:(NSInteger)startingColumn
         columnSpan:(NSInteger)columnSpan {
    if (table == nil) {
        [self release];
        return nil;
    }
    self = [super init];
    if (self != nil) {
        _table = [table retain];
        _startingRow = startingRow;
        _rowSpan = rowSpan;
        _startingColumn = startingColumn;
        _columnSpan = columnSpan;
    }
    return self;
}

- (void)dealloc {
    [_table release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    NSTextTableBlock *copy = [[NSTextTableBlock allocWithZone:zone]
        initWithTable:_table
          startingRow:_startingRow
              rowSpan:_rowSpan
       startingColumn:_startingColumn
           columnSpan:_columnSpan];
    if (copy == nil)
        return nil;
    NSUInteger i, j;
    copy->_verticalAlignment = _verticalAlignment;
    copy->_contentWidth = _contentWidth;
    copy->_contentWidthValueType = _contentWidthValueType;
    for (i = 0; i <= (NSUInteger)NSTextBlockMaximumHeight; i++) {
        copy->_dimensionValues[i] = _dimensionValues[i];
        copy->_dimensionValueTypes[i] = _dimensionValueTypes[i];
    }
    for (i = 0; i < 3; i++) {
        for (j = 0; j <= (NSUInteger)NSMaxYEdge; j++) {
            copy->_layerWidths[i][j] = _layerWidths[i][j];
            copy->_layerValueTypes[i][j] = _layerValueTypes[i][j];
        }
    }
    copy->_backgroundColor = [_backgroundColor retain];
    for (j = 0; j <= (NSUInteger)NSMaxYEdge; j++)
        copy->_borderColors[j] = [_borderColors[j] retain];
    return copy;
}

- (NSTextTable *)table {
    return _table;
}

- (NSInteger)startingRow {
    return _startingRow;
}

- (NSInteger)rowSpan {
    return _rowSpan;
}

- (NSInteger)startingColumn {
    return _startingColumn;
}

- (NSInteger)columnSpan {
    return _columnSpan;
}

- (NSRect)rectForLayoutAtPoint:(NSPoint)point
                        inRect:(NSRect)rect
                 textContainer:(NSTextContainer *)textContainer
                characterRange:(NSRange)range {
    return [_table rectForBlock:self
                  layoutAtPoint:point
                         inRect:rect
                  textContainer:textContainer
                 characterRange:range];
}

- (NSRect)boundsRectForContentRect:(NSRect)contentRect
                            inRect:(NSRect)rect
                     textContainer:(NSTextContainer *)textContainer
                    characterRange:(NSRange)range {
    return [_table boundsRectForBlock:self
                          contentRect:contentRect
                               inRect:rect
                        textContainer:textContainer
                       characterRange:range];
}

- (void)drawBackgroundWithFrame:(NSRect)frame
                         inView:(NSView *)view
                 characterRange:(NSRange)range
                  layoutManager:(NSLayoutManager *)layoutManager {
    [_table drawBackgroundForBlock:self
                         withFrame:frame
                            inView:view
                    characterRange:range
                     layoutManager:layoutManager];
}

@end
