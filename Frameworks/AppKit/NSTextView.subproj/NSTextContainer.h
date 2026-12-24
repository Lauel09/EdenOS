/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/Foundation.h>
#import <AppKit/NSParagraphStyle.h>

@class NSLayoutManager, NSTextView;

typedef enum {
    NSLineSweepLeft = 0,
    NSLineSweepRight = 1,
    NSLineSweepDown = 2,
    NSLineSweepUp = 3,
} NSLineSweepDirection;

typedef enum {
    NSLineDoesntMove = 0,
    NSLineMovesLeft = 1,
    NSLineMovesRight = 2,
    NSLineMovesDown = 3,
    NSLineMovesUp = 4,
} NSLineMovementDirection;

/*
 * Canonical @implementation NSTextContainer lives in UIFoundation.framework
 * (re-exported by AppKit via -Wl,-reexport_framework,UIFoundation).
 */
@interface NSTextContainer : NSObject <NSCoding, NSSecureCoding>

- (instancetype)initWithSize:(NSSize)size;
- (instancetype)initWithContainerSize:(NSSize)size;

- (NSSize)size;
- (void)setSize:(NSSize)size;

- (NSSize)containerSize;
- (void)setContainerSize:(NSSize)size;

- (NSTextView *)textView;
- (void)setTextView:(NSTextView *)textView;
- (BOOL)widthTracksTextView;
- (void)setWidthTracksTextView:(BOOL)flag;
- (BOOL)heightTracksTextView;
- (void)setHeightTracksTextView:(BOOL)flag;

- (NSLayoutManager *)layoutManager;
- (void)setLayoutManager:(NSLayoutManager *)layoutManager;
- (void)replaceLayoutManager:(NSLayoutManager *)layoutManager;

- (CGFloat)lineFragmentPadding;
- (void)setLineFragmentPadding:(CGFloat)padding;

- (NSLineBreakMode)lineBreakMode;
- (void)setLineBreakMode:(NSLineBreakMode)lineBreakMode;

- (NSUInteger)maximumNumberOfLines;
- (void)setMaximumNumberOfLines:(NSUInteger)maximumNumberOfLines;

- (NSArray *)exclusionPaths;
- (void)setExclusionPaths:(NSArray *)exclusionPaths;

- (BOOL)isSimpleRectangularTextContainer;

- (BOOL)containsPoint:(NSPoint)point;

- (NSRect)lineFragmentRectForProposedRect:(NSRect)proposedRect
                                  atIndex:(NSUInteger)characterIndex
                         writingDirection:(NSWritingDirection)baseWritingDirection
                            remainingRect:(NSRectPointer)remainingRect;

- (NSRect)lineFragmentRectForProposedRect:(NSRect)proposed
                           sweepDirection:(NSLineSweepDirection)sweep
                        movementDirection:(NSLineMovementDirection)movement
                            remainingRect:(NSRectPointer)remaining;

@end
