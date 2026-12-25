/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSTextBlock.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSRaise.h>

static int EdenTextBlockLayerSlot(NSTextBlockLayer layer) {
    return (int)layer + 1;
}

static int EdenTextBlockEdgeInRange(NSRectEdge edge) {
    return (int)edge >= NSMinXEdge && (int)edge <= NSMaxYEdge;
}

static int EdenTextBlockDimensionInRange(NSTextBlockDimension dimension) {
    return (int)dimension >= NSTextBlockWidth &&
           (int)dimension <= NSTextBlockMaximumHeight;
}

@implementation NSTextBlock

- (id)init {
    self = [super init];
    if (self != nil) {
        _verticalAlignment = NSTextBlockTopAlignment;
        _contentWidth = 0.0f;
        _contentWidthValueType = NSTextBlockAbsoluteValueType;
        _backgroundColor = nil;
        int i, j;
        for (i = 0; i <= NSTextBlockMaximumHeight; i++) {
            _dimensionValues[i] = 0.0f;
            _dimensionValueTypes[i] = NSTextBlockAbsoluteValueType;
        }
        for (i = 0; i < 3; i++) {
            for (j = 0; j <= NSMaxYEdge; j++) {
                _layerWidths[i][j] = 0.0f;
                _layerValueTypes[i][j] = NSTextBlockAbsoluteValueType;
            }
        }
        for (j = 0; j <= NSMaxYEdge; j++)
            _borderColors[j] = nil;
    }
    return self;
}

- (void)dealloc {
    int i;
    [_backgroundColor release];
    for (i = 0; i <= NSMaxYEdge; i++)
        [_borderColors[i] release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    NSTextBlock *copy = [[NSTextBlock allocWithZone:zone] init];
    if (copy == nil)
        return nil;
    int i, j;
    copy->_verticalAlignment = _verticalAlignment;
    copy->_contentWidth = _contentWidth;
    copy->_contentWidthValueType = _contentWidthValueType;
    for (i = 0; i <= NSTextBlockMaximumHeight; i++) {
        copy->_dimensionValues[i] = _dimensionValues[i];
        copy->_dimensionValueTypes[i] = _dimensionValueTypes[i];
    }
    for (i = 0; i < 3; i++) {
        for (j = 0; j <= NSMaxYEdge; j++) {
            copy->_layerWidths[i][j] = _layerWidths[i][j];
            copy->_layerValueTypes[i][j] = _layerValueTypes[i][j];
        }
    }
    copy->_backgroundColor = [_backgroundColor retain];
    for (j = 0; j <= NSMaxYEdge; j++)
        copy->_borderColors[j] = [_borderColors[j] retain];
    return copy;
}

- (NSColor *)backgroundColor {
    return _backgroundColor;
}

- (NSColor *)borderColorForEdge:(NSRectEdge)edge {
    if (!EdenTextBlockEdgeInRange(edge))
        return nil;
    return _borderColors[edge];
}

- (NSTextBlockVerticalAlignment)verticalAlignment {
    return _verticalAlignment;
}

- (float)contentWidth {
    return _dimensionValues[NSTextBlockWidth];
}

- (NSTextBlockValueType)contentWidthValueType {
    return _dimensionValueTypes[NSTextBlockWidth];
}

- (float)valueForDimension:(NSTextBlockDimension)dimension {
    if (!EdenTextBlockDimensionInRange(dimension))
        return 0.0f;
    return _dimensionValues[dimension];
}

- (NSTextBlockValueType)valueTypeForDimension:(NSTextBlockDimension)dimension {
    if (!EdenTextBlockDimensionInRange(dimension))
        return NSTextBlockAbsoluteValueType;
    return _dimensionValueTypes[dimension];
}

- (float)widthForLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge {
    int slot = EdenTextBlockLayerSlot(layer);
    if (slot < 0 || slot >= 3 || !EdenTextBlockEdgeInRange(edge))
        return 0.0f;
    return _layerWidths[slot][edge];
}

- (NSTextBlockValueType)widthValueTypeForLayer:(NSTextBlockLayer)layer
                                          edge:(NSRectEdge)edge {
    int slot = EdenTextBlockLayerSlot(layer);
    if (slot < 0 || slot >= 3 || !EdenTextBlockEdgeInRange(edge))
        return NSTextBlockAbsoluteValueType;
    return _layerValueTypes[slot][edge];
}

- (void)setBackgroundColor:(NSColor *)color {
    color = [color retain];
    [_backgroundColor release];
    _backgroundColor = color;
}

- (void)setBorderColor:(NSColor *)color {
    int i;
    for (i = NSMinXEdge; i <= NSMaxYEdge; i++)
        [self setBorderColor:color forEdge:(NSRectEdge)i];
}

- (void)setBorderColor:(NSColor *)color forEdge:(NSRectEdge)edge {
    if (!EdenTextBlockEdgeInRange(edge))
        return;
    color = [color retain];
    [_borderColors[edge] release];
    _borderColors[edge] = color;
}

- (void)setVerticalAlignment:(NSTextBlockVerticalAlignment)alignment {
    _verticalAlignment = alignment;
}

- (void)setContentWidth:(float)width type:(NSTextBlockValueType)type {
    [self setValue:width type:type forDimension:NSTextBlockWidth];
}

- (void)setValue:(float)value
            type:(NSTextBlockValueType)type
    forDimension:(NSTextBlockDimension)dimension {
    if (!EdenTextBlockDimensionInRange(dimension))
        return;
    _dimensionValues[dimension] = value;
    _dimensionValueTypes[dimension] = type;
    if (dimension == NSTextBlockWidth) {
        _contentWidth = value;
        _contentWidthValueType = type;
    }
}

- (void)setWidth:(float)value
            type:(NSTextBlockValueType)type
        forLayer:(NSTextBlockLayer)layer {
    int slot = EdenTextBlockLayerSlot(layer);
    if (slot < 0 || slot >= 3)
        return;
    int i;
    for (i = NSMinXEdge; i <= NSMaxYEdge; i++) {
        _layerWidths[slot][i] = value;
        _layerValueTypes[slot][i] = type;
    }
}

- (void)setWidth:(float)value
            type:(NSTextBlockValueType)type
        forLayer:(NSTextBlockLayer)layer
            edge:(NSRectEdge)edge {
    int slot = EdenTextBlockLayerSlot(layer);
    if (slot < 0 || slot >= 3 || !EdenTextBlockEdgeInRange(edge))
        return;
    _layerWidths[slot][edge] = value;
    _layerValueTypes[slot][edge] = type;
}

- (NSRect)rectForLayoutAtPoint:(NSPoint)point
                        inRect:(NSRect)rect
                 textContainer:(NSTextContainer *)textContainer
                characterRange:(NSRange)range {
    NSUnimplementedMethod();
    return NSZeroRect;
}

- (NSRect)boundsRectForContentRect:(NSRect)contentRect
                            inRect:(NSRect)rect
                     textContainer:(NSTextContainer *)textContainer
                    characterRange:(NSRange)range {
    NSUnimplementedMethod();
    return NSZeroRect;
}

- (void)drawBackgroundWithFrame:(NSRect)frame
                         inView:(NSView *)view
                 characterRange:(NSRange)range
                  layoutManager:(NSLayoutManager *)layoutManager {
    NSUnimplementedMethod();
}

@end
