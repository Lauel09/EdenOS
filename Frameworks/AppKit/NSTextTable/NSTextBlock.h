/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSObject.h>
#import <Foundation/NSGeometry.h>
#import <Foundation/NSRange.h>
#import <Foundation/NSZone.h>

@class NSColor, NSMutableArray, NSTextContainer, NSView, NSLayoutManager;

typedef enum : NSUInteger {
    NSTextBlockTopAlignment = 0,
    NSTextBlockMiddleAlignment = 1,
    NSTextBlockBottomAlignment = 2,
    NSTextBlockBaselineAlignment = 3
} NSTextBlockVerticalAlignment;

typedef enum : NSUInteger {
    NSTextBlockAbsoluteValueType = 0,
    NSTextBlockPercentageValueType = 1,
} NSTextBlockValueType;

typedef enum : NSUInteger {
    NSTextBlockWidth = 0,
    NSTextBlockMinimumWidth = 1,
    NSTextBlockMaximumWidth = 2,
    NSTextBlockHeight = 4,
    NSTextBlockMinimumHeight = 5,
    NSTextBlockMaximumHeight = 6,
} NSTextBlockDimension;

typedef enum : NSInteger {
    NSTextBlockPadding = -1,
    NSTextBlockBorder = 0,
    NSTextBlockMargin = 1,
} NSTextBlockLayer;

@interface NSTextBlock : NSObject <NSCopying> {
    NSColor *_backgroundColor;
    NSColor *_borderColors[4];
    NSTextBlockVerticalAlignment _verticalAlignment;
    CGFloat _contentWidth;
    NSTextBlockValueType _contentWidthValueType;
    CGFloat _dimensionValues[7];
    NSTextBlockValueType _dimensionValueTypes[7];
    CGFloat _layerWidths[3][4];
    NSTextBlockValueType _layerValueTypes[3][4];
}

- (id)init;

- (NSColor *)backgroundColor;
- (NSColor *)borderColorForEdge:(NSRectEdge)edge;
- (NSTextBlockVerticalAlignment)verticalAlignment;
- (CGFloat)contentWidth;
- (NSTextBlockValueType)contentWidthValueType;
- (CGFloat)valueForDimension:(NSTextBlockDimension)dimension;
- (NSTextBlockValueType)valueTypeForDimension:(NSTextBlockDimension)dimension;
- (CGFloat)widthForLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge;
- (NSTextBlockValueType)widthValueTypeForLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge;

- (void)setBackgroundColor:(NSColor *)color;
- (void)setBorderColor:(NSColor *)color;
- (void)setBorderColor:(NSColor *)color forEdge:(NSRectEdge)edge;
- (void)setVerticalAlignment:(NSTextBlockVerticalAlignment)alignment;
- (void)setContentWidth:(CGFloat)width type:(NSTextBlockValueType)type;
- (void)setValue:(CGFloat)value type:(NSTextBlockValueType)type forDimension:(NSTextBlockDimension)dimension;
- (void)setWidth:(CGFloat)value type:(NSTextBlockValueType)type forLayer:(NSTextBlockLayer)layer;
- (void)setWidth:(CGFloat)value type:(NSTextBlockValueType)type forLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge;

- (NSRect)rectForLayoutAtPoint:(NSPoint)point inRect:(NSRect)rect textContainer:(NSTextContainer *)textContainer characterRange:(NSRange)range;
- (NSRect)boundsRectForContentRect:(NSRect)contentRect inRect:(NSRect)rect textContainer:(NSTextContainer *)textContainer characterRange:(NSRange)range;

- (void)drawBackgroundWithFrame:(NSRect)frame inView:(NSView *)view characterRange:(NSRange)range layoutManager:(NSLayoutManager *)layoutManager;

@end
