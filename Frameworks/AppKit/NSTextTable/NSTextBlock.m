/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSTextBlock.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsContext.h>

extern void EdenTextTableInvalidateColumnCache(void);

static NSInteger EdenTextBlockLayerSlot(NSTextBlockLayer layer) {
    return layer + 1;
}

static int EdenTextBlockEdgeInRange(NSRectEdge edge) {
    return edge >= NSMinXEdge && edge <= NSMaxYEdge;
}

static int EdenTextBlockDimensionInRange(NSTextBlockDimension dimension) {
    return dimension >= NSTextBlockWidth &&
           dimension <= NSTextBlockMaximumHeight;
}

static CGFloat EdenTextBlockResolveValue(CGFloat value,
                                         NSTextBlockValueType type,
                                         CGFloat referenceWidth) {
    if (type == NSTextBlockPercentageValueType)
        return value * referenceWidth / 100.0;
    return value;
}

static CGFloat EdenTextBlockResolvedLayerWidth(NSTextBlock *block,
                                               NSTextBlockLayer layer,
                                               NSRectEdge edge,
                                               CGFloat referenceWidth) {
    CGFloat value = [block widthForLayer:layer edge:edge];
    if (value <= 0.0)
        return 0.0;
    return EdenTextBlockResolveValue(
        value, [block widthValueTypeForLayer:layer edge:edge], referenceWidth);
}

static CGFloat EdenTextBlockTotalEdgeInset(NSTextBlock *block, NSRectEdge edge,
                                           CGFloat referenceWidth) {
    return EdenTextBlockResolvedLayerWidth(block, NSTextBlockMargin, edge,
                                           referenceWidth) +
           EdenTextBlockResolvedLayerWidth(block, NSTextBlockBorder, edge,
                                           referenceWidth) +
           EdenTextBlockResolvedLayerWidth(block, NSTextBlockPadding, edge,
                                           referenceWidth);
}

@implementation NSTextBlock

- (id)init {
    self = [super init];
    if (self != nil) {
        _verticalAlignment = NSTextBlockTopAlignment;
        _contentWidth = 0.0;
        _contentWidthValueType = NSTextBlockAbsoluteValueType;
        _backgroundColor = nil;
        NSUInteger i, j;
        for (i = 0; i <= (NSUInteger)NSTextBlockMaximumHeight; i++) {
            _dimensionValues[i] = 0.0;
            _dimensionValueTypes[i] = NSTextBlockAbsoluteValueType;
        }
        for (i = 0; i < 3; i++) {
            for (j = 0; j <= (NSUInteger)NSMaxYEdge; j++) {
                _layerWidths[i][j] = 0.0;
                _layerValueTypes[i][j] = NSTextBlockAbsoluteValueType;
            }
        }
        for (j = 0; j <= (NSUInteger)NSMaxYEdge; j++)
            _borderColors[j] = nil;
        EdenTextTableInvalidateColumnCache();
    }
    return self;
}

- (void)dealloc {
    EdenTextTableInvalidateColumnCache();
    NSUInteger i;
    [_backgroundColor release];
    for (i = 0; i <= (NSUInteger)NSMaxYEdge; i++)
        [_borderColors[i] release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    NSTextBlock *copy = [[NSTextBlock allocWithZone:zone] init];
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

- (CGFloat)contentWidth {
    return _dimensionValues[NSTextBlockWidth];
}

- (NSTextBlockValueType)contentWidthValueType {
    return _dimensionValueTypes[NSTextBlockWidth];
}

- (CGFloat)valueForDimension:(NSTextBlockDimension)dimension {
    if (!EdenTextBlockDimensionInRange(dimension))
        return 0.0;
    return _dimensionValues[dimension];
}

- (NSTextBlockValueType)valueTypeForDimension:(NSTextBlockDimension)dimension {
    if (!EdenTextBlockDimensionInRange(dimension))
        return NSTextBlockAbsoluteValueType;
    return _dimensionValueTypes[dimension];
}

- (CGFloat)widthForLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge {
    NSInteger slot = EdenTextBlockLayerSlot(layer);
    if (slot < 0 || slot >= 3 || !EdenTextBlockEdgeInRange(edge))
        return 0.0;
    return _layerWidths[slot][edge];
}

- (NSTextBlockValueType)widthValueTypeForLayer:(NSTextBlockLayer)layer
                                          edge:(NSRectEdge)edge {
    NSInteger slot = EdenTextBlockLayerSlot(layer);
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
    NSInteger i;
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
    EdenTextTableInvalidateColumnCache();
}

- (void)setContentWidth:(CGFloat)width type:(NSTextBlockValueType)type {
    [self setValue:width type:type forDimension:NSTextBlockWidth];
}

- (void)setValue:(CGFloat)value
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
    EdenTextTableInvalidateColumnCache();
}

- (void)setWidth:(CGFloat)value
            type:(NSTextBlockValueType)type
        forLayer:(NSTextBlockLayer)layer {
    NSInteger slot = EdenTextBlockLayerSlot(layer);
    if (slot < 0 || slot >= 3)
        return;
    NSInteger i;
    for (i = NSMinXEdge; i <= NSMaxYEdge; i++) {
        _layerWidths[slot][i] = value;
        _layerValueTypes[slot][i] = type;
    }
    EdenTextTableInvalidateColumnCache();
}

- (void)setWidth:(CGFloat)value
            type:(NSTextBlockValueType)type
        forLayer:(NSTextBlockLayer)layer
            edge:(NSRectEdge)edge {
    NSInteger slot = EdenTextBlockLayerSlot(layer);
    if (slot < 0 || slot >= 3 || !EdenTextBlockEdgeInRange(edge))
        return;
    _layerWidths[slot][edge] = value;
    _layerValueTypes[slot][edge] = type;
    EdenTextTableInvalidateColumnCache();
}

- (NSRect)rectForLayoutAtPoint:(NSPoint)point
                        inRect:(NSRect)rect
                 textContainer:(NSTextContainer *)textContainer
                characterRange:(NSRange)range {
    (void)textContainer;
    (void)range;
    CGFloat refW = rect.size.width;
    CGFloat left = EdenTextBlockTotalEdgeInset(self, NSMinXEdge, refW);
    CGFloat right = EdenTextBlockTotalEdgeInset(self, NSMaxXEdge, refW);
    CGFloat top = EdenTextBlockTotalEdgeInset(self, NSMinYEdge, refW);

    CGFloat x = rect.origin.x + left;
    CGFloat y = point.y + top;

    CGFloat maxW = rect.size.width - left - right;
    if (maxW < 0.0)
        maxW = 0.0;

    CGFloat w = EdenTextBlockResolveValue(
        [self valueForDimension:NSTextBlockWidth],
        [self valueTypeForDimension:NSTextBlockWidth], refW);
    if (w < 0.0)
        w = 0.0;
    if (w > maxW)
        w = maxW;

    CGFloat h = NSMaxY(rect) - y;
    if (h < 0.0)
        h = 0.0;

    return NSMakeRect(x, y, w, h);
}

- (NSRect)boundsRectForContentRect:(NSRect)contentRect
                            inRect:(NSRect)rect
                     textContainer:(NSTextContainer *)textContainer
                    characterRange:(NSRange)range {
    (void)textContainer;
    (void)range;
    CGFloat refW = rect.size.width;
    CGFloat left = EdenTextBlockTotalEdgeInset(self, NSMinXEdge, refW);
    CGFloat right = EdenTextBlockTotalEdgeInset(self, NSMaxXEdge, refW);
    CGFloat top = EdenTextBlockTotalEdgeInset(self, NSMinYEdge, refW);
    CGFloat bottom = EdenTextBlockTotalEdgeInset(self, NSMaxYEdge, refW);

    CGFloat contentH = contentRect.size.height;
    CGFloat minH = EdenTextBlockResolveValue(
        [self valueForDimension:NSTextBlockHeight],
        [self valueTypeForDimension:NSTextBlockHeight], refW);
    if (minH > contentH)
        contentH = minH;

    return NSMakeRect(contentRect.origin.x - left, contentRect.origin.y - top,
                      contentRect.size.width + left + right,
                      contentH + top + bottom);
}

- (void)drawBackgroundWithFrame:(NSRect)frame
                         inView:(NSView *)view
                 characterRange:(NSRange)range
                  layoutManager:(NSLayoutManager *)layoutManager {
    (void)view;
    (void)range;
    if (layoutManager == nil)
        return;

    NSGraphicsContext *ctx = [NSGraphicsContext currentContext];
    if (ctx == nil)
        return;

    [ctx saveGraphicsState];

    if (_backgroundColor != nil) {
        [_backgroundColor setFill];
        NSRectFillUsingOperation(frame, NSCompositeSourceOver);
    }

    CGFloat refW = frame.size.width;
    CGFloat mMinX = EdenTextBlockResolvedLayerWidth(self, NSTextBlockMargin,
                                                    NSMinXEdge, refW);
    CGFloat mMaxX = EdenTextBlockResolvedLayerWidth(self, NSTextBlockMargin,
                                                    NSMaxXEdge, refW);
    CGFloat mMinY = EdenTextBlockResolvedLayerWidth(self, NSTextBlockMargin,
                                                    NSMinYEdge, refW);
    CGFloat mMaxY = EdenTextBlockResolvedLayerWidth(self, NSTextBlockMargin,
                                                    NSMaxYEdge, refW);

    NSRect borderBox = NSMakeRect(frame.origin.x + mMinX,
                                  frame.origin.y + mMinY,
                                  frame.size.width - mMinX - mMaxX,
                                  frame.size.height - mMinY - mMaxY);

    if (borderBox.size.width > 0.0 && borderBox.size.height > 0.0) {
        CGFloat bMinX = EdenTextBlockResolvedLayerWidth(self, NSTextBlockBorder,
                                                        NSMinXEdge, refW);
        CGFloat bMaxX = EdenTextBlockResolvedLayerWidth(self, NSTextBlockBorder,
                                                        NSMaxXEdge, refW);
        CGFloat bMinY = EdenTextBlockResolvedLayerWidth(self, NSTextBlockBorder,
                                                        NSMinYEdge, refW);
        CGFloat bMaxY = EdenTextBlockResolvedLayerWidth(self, NSTextBlockBorder,
                                                        NSMaxYEdge, refW);

        /* Draw horizontal borders first so vertical borders cover all four
         * corners, matching macOS AppKit. */
        NSColor *minYColor = [self borderColorForEdge:NSMinYEdge];
        if (bMinY > 0.0 && minYColor != nil) {
            [minYColor setFill];
            NSRectFillUsingOperation(
                NSMakeRect(borderBox.origin.x, borderBox.origin.y,
                           borderBox.size.width, bMinY),
                NSCompositeSourceOver);
        }

        NSColor *maxYColor = [self borderColorForEdge:NSMaxYEdge];
        if (bMaxY > 0.0 && maxYColor != nil) {
            [maxYColor setFill];
            NSRectFillUsingOperation(
                NSMakeRect(borderBox.origin.x, NSMaxY(borderBox) - bMaxY,
                           borderBox.size.width, bMaxY),
                NSCompositeSourceOver);
        }

        NSColor *minXColor = [self borderColorForEdge:NSMinXEdge];
        if (bMinX > 0.0 && minXColor != nil) {
            [minXColor setFill];
            NSRectFillUsingOperation(
                NSMakeRect(borderBox.origin.x, borderBox.origin.y, bMinX,
                           borderBox.size.height),
                NSCompositeSourceOver);
        }

        NSColor *maxXColor = [self borderColorForEdge:NSMaxXEdge];
        if (bMaxX > 0.0 && maxXColor != nil) {
            [maxXColor setFill];
            NSRectFillUsingOperation(
                NSMakeRect(NSMaxX(borderBox) - bMaxX, borderBox.origin.y, bMaxX,
                           borderBox.size.height),
                NSCompositeSourceOver);
        }
    }

    [ctx restoreGraphicsState];
}

@end
