/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSView.h>
#import <AppKit/NSScroller.h>
#import <AppKit/AppKitExport.h>

@class NSClipView, NSScroller, NSColor, NSRulerView;

APPKIT_EXPORT NSString *const NSScrollViewWillStartLiveScrollNotification;
APPKIT_EXPORT NSString *const NSScrollViewDidLiveScrollNotification;
APPKIT_EXPORT NSString *const NSScrollViewDidEndLiveScrollNotification;

typedef NS_ENUM(NSInteger, NSScrollElasticity) {
    NSScrollElasticityAutomatic = 0,
    NSScrollElasticityNone = 1,
    NSScrollElasticityAllowed = 2,
};

@interface NSScrollView : NSView {
    NSClipView *_clipView;
    NSClipView *_headerClipView;
    NSView *_cornerView;
    NSScroller *_verticalScroller;
    NSScroller *_horizontalScroller;
    NSRulerView *_horizontalRuler;
    NSRulerView *_verticalRuler;
    NSColor *_backgroundColor;
    CGFloat _verticalLineScroll;
    CGFloat _verticalPageScroll;
    CGFloat _horizontalLineScroll;
    CGFloat _horizontalPageScroll;
    NSBorderType _borderType;
    BOOL _drawsBackground;
    BOOL _hasVerticalScroller;
    BOOL _hasHorizontalScroller;
    BOOL _hasHorizontalRuler;
    BOOL _hasVerticalRuler;
    BOOL _rulersVisible;
    BOOL _scrollsDynamically;
    BOOL _autohidesScrollers;
    NSCursor *_documentCursor;
    NSScrollElasticity _verticalScrollElasticity;
    NSScrollElasticity _horizontalScrollElasticity;
    NSScrollerStyle _scrollerStyle;
    NSScrollerKnobStyle _scrollerKnobStyle;
    BOOL _usesPredominantAxisScrolling;
    BOOL _allowsMagnification;
    CGFloat _magnification;
    CGFloat _minMagnification;
    CGFloat _maxMagnification;
    BOOL _automaticallyAdjustsContentInsets;
    NSEdgeInsets _contentInsets;
    NSEdgeInsets _scrollerInsets;
}

+ (NSSize)frameSizeForContentSize:(NSSize)contentSize hasHorizontalScroller:(BOOL)hasHorizontalScroller hasVerticalScroller:(BOOL)hasVerticalScroller borderType:(NSBorderType)borderType;
+ (NSSize)contentSizeForFrameSize:(NSSize)fSize hasHorizontalScroller:(BOOL)hasHorizontalScroller hasVerticalScroller:(BOOL)hasVerticalScroller borderType:(NSBorderType)borderType;
+ (NSSize)frameSizeForContentSize:(NSSize)contentSize horizontalScrollerClass:(Class)horizontalScrollerClass verticalScrollerClass:(Class)verticalScrollerClass borderType:(NSBorderType)borderType controlSize:(NSControlSize)controlSize scrollerStyle:(NSScrollerStyle)scrollerStyle;
+ (NSSize)contentSizeForFrameSize:(NSSize)fSize horizontalScrollerClass:(Class)horizontalScrollerClass verticalScrollerClass:(Class)verticalScrollerClass borderType:(NSBorderType)borderType controlSize:(NSControlSize)controlSize scrollerStyle:(NSScrollerStyle)scrollerStyle;

+ (void)setRulerViewClass:(Class)aClass;
+ (Class)rulerViewClass;

- (NSSize)contentSize;

- (id)documentView;
- (NSClipView *)contentView;
- (NSRect)documentVisibleRect;

- (BOOL)drawsBackground;
- (NSColor *)backgroundColor;
- (NSBorderType)borderType;
- (NSScroller *)verticalScroller;
- (NSScroller *)horizontalScroller;
- (void)setVerticalRulerView:(NSRulerView *)ruler;
- (NSRulerView *)verticalRulerView;
- (void)setHorizontalRulerView:(NSRulerView *)ruler;
- (NSRulerView *)horizontalRulerView;
- (BOOL)hasVerticalScroller;
- (BOOL)hasHorizontalScroller;
- (BOOL)hasVerticalRuler;
- (BOOL)hasHorizontalRuler;
- (BOOL)rulersVisible;
- (CGFloat)verticalLineScroll;
- (CGFloat)horizontalLineScroll;
- (CGFloat)verticalPageScroll;
- (CGFloat)horizontalPageScroll;
- (CGFloat)lineScroll;
- (CGFloat)pageScroll;
- (BOOL)scrollsDynamically;
- (BOOL)autohidesScrollers;

- (NSCursor *)documentCursor;

- (void)setDocumentView:(NSView *)view;
- (void)setContentView:(NSClipView *)clipView;
- (void)setDrawsBackground:(BOOL)value;
- (void)setBackgroundColor:(NSColor *)color;
- (void)setBorderType:(NSBorderType)borderType;
- (void)setVerticalScroller:(NSScroller *)scroller;
- (void)setHorizontalScroller:(NSScroller *)scroller;
- (void)setHasVerticalScroller:(BOOL)flag;
- (void)setHasHorizontalScroller:(BOOL)flag;
- (void)setHasVerticalRuler:(BOOL)flag;
- (void)setHasHorizontalRuler:(BOOL)flag;
- (void)setRulersVisible:(BOOL)flag;
- (void)setVerticalLineScroll:(CGFloat)value;
- (void)setHorizontalLineScroll:(CGFloat)value;
- (void)setVerticalPageScroll:(CGFloat)value;
- (void)setHorizontalPageScroll:(CGFloat)value;
- (void)setLineScroll:(CGFloat)value;
- (void)setPageScroll:(CGFloat)value;
- (void)setScrollsDynamically:(BOOL)flag;
- (void)setDocumentCursor:(NSCursor *)cursor;
- (void)setAutohidesScrollers:(BOOL)value;

- (NSScrollerStyle)scrollerStyle;
- (void)setScrollerStyle:(NSScrollerStyle)style;
- (NSScrollerKnobStyle)scrollerKnobStyle;
- (void)setScrollerKnobStyle:(NSScrollerKnobStyle)style;
- (void)flashScrollers;

- (NSScrollElasticity)verticalScrollElasticity;
- (void)setVerticalScrollElasticity:(NSScrollElasticity)value;
- (NSScrollElasticity)horizontalScrollElasticity;
- (void)setHorizontalScrollElasticity:(NSScrollElasticity)value;
- (BOOL)usesPredominantAxisScrolling;
- (void)setUsesPredominantAxisScrolling:(BOOL)flag;

- (BOOL)allowsMagnification;
- (void)setAllowsMagnification:(BOOL)flag;
- (CGFloat)magnification;
- (void)setMagnification:(CGFloat)value;
- (CGFloat)minMagnification;
- (void)setMinMagnification:(CGFloat)value;
- (CGFloat)maxMagnification;
- (void)setMaxMagnification:(CGFloat)value;
- (void)setMagnification:(CGFloat)magnification centeredAtPoint:(NSPoint)point;
- (void)magnifyToFitRect:(NSRect)rect;

- (BOOL)automaticallyAdjustsContentInsets;
- (void)setAutomaticallyAdjustsContentInsets:(BOOL)flag;
- (NSEdgeInsets)contentInsets;
- (void)setContentInsets:(NSEdgeInsets)insets;
- (NSEdgeInsets)scrollerInsets;
- (void)setScrollerInsets:(NSEdgeInsets)insets;

- (void)tile;
- (void)reflectScrolledClipView:(NSClipView *)clipView;

@end
