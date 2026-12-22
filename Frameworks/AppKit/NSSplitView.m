/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
                 2009 Markus Hitter <mah@jump-ing.de>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSSplitView.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSCursor.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSWindow.h>
#import <CoreUI/HarmonyTheme.h>
#import <Foundation/NSKeyedArchiver.h>
#import <math.h>

NSString *const NSSplitViewDidResizeSubviewsNotification =
    @"NSSplitViewDidResizeSubviewsNotification";
NSString *const NSSplitViewWillResizeSubviewsNotification =
    @"NSSplitViewWillResizeSubviewsNotification";

@implementation NSSplitView

- (void)_splitViewCommonInit {
    _dividerStyle = NSSplitViewDividerStyleThick;
    _arrangesAllSubviews = YES;
    _arrangedSubviews = [[NSMutableArray alloc] init];
    _holdingPriorities = [[NSMutableArray alloc] init];
}

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self != nil) {
        [self _splitViewCommonInit];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding]) {
        [coder encodeBool:_isVertical forKey:@"NSIsVertical"];
        [coder encodeInteger:_dividerStyle forKey:@"NSDividerStyle"];
        [coder encodeBool:_arrangesAllSubviews forKey:@"NSArrangesAllSubviews"];
        if (_autosaveName != nil) {
            [coder encodeObject:_autosaveName forKey:@"NSAutosaveName"];
        }
    }
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self == nil) {
        return nil;
    }

    [self _splitViewCommonInit];

    if ([coder allowsKeyedCoding]) {
        _isVertical = [coder decodeBoolForKey:@"NSIsVertical"];
        if ([coder containsValueForKey:@"NSDividerStyle"]) {
            _dividerStyle = (NSSplitViewDividerStyle)[coder decodeIntegerForKey:@"NSDividerStyle"];
        }
        if ([coder containsValueForKey:@"NSArrangesAllSubviews"]) {
            _arrangesAllSubviews = [coder decodeBoolForKey:@"NSArrangesAllSubviews"];
        }
        _autosaveName = [[coder decodeObjectForKey:@"NSAutosaveName"] copy];

        if (_arrangesAllSubviews) {
            for (NSView *sub in _subviews) {
                [_arrangedSubviews addObject:sub];
                [_holdingPriorities addObject:[NSNumber numberWithFloat:NSLayoutPriorityDefaultLow]];
            }
        }
        [self resizeSubviewsWithOldSize:[self bounds].size];
    } else {
        [NSException raise:NSInvalidArgumentException
                    format:@"-[%@ %s] is not implemented for coder %@", [self class],
                           sel_getName(_cmd), coder];
    }

    return self;
}

- (void)dealloc {
    if (_delegate != nil) {
        [[NSNotificationCenter defaultCenter] removeObserver:_delegate
                                                        name:NSSplitViewDidResizeSubviewsNotification
                                                      object:self];
        [[NSNotificationCenter defaultCenter] removeObserver:_delegate
                                                        name:NSSplitViewWillResizeSubviewsNotification
                                                      object:self];
    }
    [_arrangedSubviews release];
    [_holdingPriorities release];
    [_autosaveName release];
    [super dealloc];
}

- (id<NSSplitViewDelegate>)delegate {
    return _delegate;
}

- (BOOL)isVertical {
    return _isVertical;
}

- (NSString *)autosaveName {
    return _autosaveName;
}

- (void)setAutosaveName:(NSString *)name {
    if (_autosaveName != name) {
        [_autosaveName release];
        _autosaveName = [name copy];
    }
}

- (void)_postNoteWillResize {
    [[NSNotificationCenter defaultCenter]
        postNotificationName:NSSplitViewWillResizeSubviewsNotification
                      object:self];
}

- (void)_postNoteDidResize {
    [[NSNotificationCenter defaultCenter]
        postNotificationName:NSSplitViewDidResizeSubviewsNotification
                      object:self];
}

- (void)setDelegate:(id<NSSplitViewDelegate>)delegate {
    if ([_delegate respondsToSelector:@selector(splitViewDidResizeSubviews:)]) {
        [[NSNotificationCenter defaultCenter] removeObserver:_delegate
                                                        name:NSSplitViewDidResizeSubviewsNotification
                                                      object:self];
    }
    if ([_delegate respondsToSelector:@selector(splitViewWillResizeSubviews:)]) {
        [[NSNotificationCenter defaultCenter] removeObserver:_delegate
                                                        name:NSSplitViewWillResizeSubviewsNotification
                                                      object:self];
    }

    _delegate = delegate;

    if ([_delegate respondsToSelector:@selector(splitViewDidResizeSubviews:)]) {
        [[NSNotificationCenter defaultCenter] addObserver:_delegate
                                                 selector:@selector(splitViewDidResizeSubviews:)
                                                     name:NSSplitViewDidResizeSubviewsNotification
                                                   object:self];
    }
    if ([_delegate respondsToSelector:@selector(splitViewWillResizeSubviews:)]) {
        [[NSNotificationCenter defaultCenter] addObserver:_delegate
                                                 selector:@selector(splitViewWillResizeSubviews:)
                                                     name:NSSplitViewWillResizeSubviewsNotification
                                                   object:self];
    }
}

- (void)setVertical:(BOOL)flag {
    if (_isVertical == flag) {
        return;
    }
    _isVertical = flag;
    [self adjustSubviews];
}

- (BOOL)isFlipped {
    return YES;
}

- (BOOL)isSubviewCollapsed:(NSView *)subview {
    if (subview == nil) {
        return NO;
    }
    return [subview isHidden];
}

- (void)setDividerStyle:(NSSplitViewDividerStyle)style {
    if (_dividerStyle != style) {
        _dividerStyle = style;
        [self adjustSubviews];
        [self setNeedsDisplay:YES];
    }
}

- (NSSplitViewDividerStyle)dividerStyle {
    return _dividerStyle;
}

- (BOOL)arrangesAllSubviews {
    return _arrangesAllSubviews;
}

- (void)setArrangesAllSubviews:(BOOL)flag {
    if (_arrangesAllSubviews == flag) {
        return;
    }
    _arrangesAllSubviews = flag;
    if (_arrangesAllSubviews) {
        for (NSView *sub in _subviews) {
            if ([_arrangedSubviews indexOfObjectIdenticalTo:sub] == NSNotFound) {
                [_arrangedSubviews addObject:sub];
                [_holdingPriorities addObject:[NSNumber numberWithFloat:NSLayoutPriorityDefaultLow]];
            }
        }
        [self adjustSubviews];
    }
}

- (NSArray *)arrangedSubviews {
    return [[_arrangedSubviews copy] autorelease];
}

- (void)addArrangedSubview:(NSView *)view {
    if (view == nil) {
        return;
    }
    [self insertArrangedSubview:view atIndex:(NSInteger)[_arrangedSubviews count]];
}

- (void)insertArrangedSubview:(NSView *)view atIndex:(NSInteger)index {
    if (view == nil) {
        return;
    }
    NSUInteger existingIdx = [_arrangedSubviews indexOfObjectIdenticalTo:view];
    NSNumber *priority = [NSNumber numberWithFloat:NSLayoutPriorityDefaultLow];
    if (existingIdx != NSNotFound) {
        priority = [[[_holdingPriorities objectAtIndex:existingIdx] retain] autorelease];
        [_arrangedSubviews removeObjectAtIndex:existingIdx];
        [_holdingPriorities removeObjectAtIndex:existingIdx];
    }

    NSUInteger count = [_arrangedSubviews count];
    NSUInteger clampedIdx = (index < 0) ? 0 : ((NSUInteger)index > count ? count : (NSUInteger)index);
    [_arrangedSubviews insertObject:view atIndex:clampedIdx];
    [_holdingPriorities insertObject:priority atIndex:clampedIdx];

    if ([view superview] != self) {
        [super addSubview:view];
    }
    [self adjustSubviews];
}

- (void)removeArrangedSubview:(NSView *)view {
    if (view == nil) {
        return;
    }
    NSUInteger idx = [_arrangedSubviews indexOfObjectIdenticalTo:view];
    if (idx != NSNotFound) {
        [_arrangedSubviews removeObjectAtIndex:idx];
        [_holdingPriorities removeObjectAtIndex:idx];
    }
    if (_arrangesAllSubviews && [view superview] == self) {
        [view removeFromSuperview];
    }
    [self adjustSubviews];
}

- (NSLayoutPriority)holdingPriorityForSubviewAtIndex:(NSInteger)subviewIndex {
    if (subviewIndex < 0 || (NSUInteger)subviewIndex >= [_holdingPriorities count]) {
        return NSLayoutPriorityDefaultLow;
    }
    return [[_holdingPriorities objectAtIndex:(NSUInteger)subviewIndex] floatValue];
}

- (void)setHoldingPriority:(NSLayoutPriority)priority forSubviewAtIndex:(NSInteger)subviewIndex {
    if (subviewIndex < 0 || (NSUInteger)subviewIndex >= [_holdingPriorities count]) {
        return;
    }
    [_holdingPriorities replaceObjectAtIndex:(NSUInteger)subviewIndex
                                  withObject:[NSNumber numberWithFloat:priority]];
}

- (BOOL)_shouldHideDividerAtIndex:(NSInteger)index {
    NSUInteger count = [_arrangedSubviews count];
    if (index < 0 || (NSUInteger)(index + 1) >= count) {
        return NO;
    }
    NSView *v0 = [_arrangedSubviews objectAtIndex:(NSUInteger)index];
    NSView *v1 = [_arrangedSubviews objectAtIndex:(NSUInteger)(index + 1)];
    if (![self isSubviewCollapsed:v0] && ![self isSubviewCollapsed:v1]) {
        return NO;
    }
    if ([_delegate respondsToSelector:@selector(splitView:shouldHideDividerAtIndex:)]) {
        return [_delegate splitView:self shouldHideDividerAtIndex:index];
    }
    return NO;
}

- (void)_adjustSubviewWidths {
    NSRect bounds = [self bounds];
    CGFloat height = NSHeight(bounds);
    NSUInteger count = [_arrangedSubviews count];
    if (count == 0) {
        return;
    }

    CGFloat divThick = [self dividerThickness];
    CGFloat totalDividerWidth = 0.0;
    NSUInteger visibleCount = 0;
    CGFloat totalWidthBefore = 0.0;

    for (NSUInteger i = 0; i < count; i++) {
        NSView *subview = [_arrangedSubviews objectAtIndex:i];
        if (![self isSubviewCollapsed:subview]) {
            visibleCount++;
            totalWidthBefore += NSWidth([subview frame]);
        }
        if (i + 1 < count && ![self _shouldHideDividerAtIndex:(NSInteger)i]) {
            totalDividerWidth += divThick;
        }
    }

    if (visibleCount == 0) {
        return;
    }

    CGFloat totalWidthAfter = NSWidth(bounds) - totalDividerWidth;
    if (totalWidthAfter < 0.0) {
        totalWidthAfter = 0.0;
    }

    CGFloat x = bounds.origin.x;
    NSUInteger seenVisible = 0;
    for (NSUInteger i = 0; i < count; i++) {
        NSView *subview = [_arrangedSubviews objectAtIndex:i];
        if (![self isSubviewCollapsed:subview]) {
            seenVisible++;
            CGFloat w;
            if (seenVisible == visibleCount) {
                w = MAX(0.0, NSMaxX(bounds) - x);
            } else if (totalWidthBefore > 0.0) {
                w = floor(NSWidth([subview frame]) * (totalWidthAfter / totalWidthBefore));
            } else {
                w = floor(totalWidthAfter / (CGFloat)visibleCount);
            }
            [subview setFrame:NSMakeRect(x, bounds.origin.y, w, height)];
            x += w;
        }
        if (i + 1 < count && ![self _shouldHideDividerAtIndex:(NSInteger)i]) {
            x += divThick;
        }
    }
}

- (void)_adjustSubviewHeights {
    NSRect bounds = [self bounds];
    CGFloat width = NSWidth(bounds);
    NSUInteger count = [_arrangedSubviews count];
    if (count == 0) {
        return;
    }

    CGFloat divThick = [self dividerThickness];
    CGFloat totalDividerHeight = 0.0;
    NSUInteger visibleCount = 0;
    CGFloat totalHeightBefore = 0.0;

    for (NSUInteger i = 0; i < count; i++) {
        NSView *subview = [_arrangedSubviews objectAtIndex:i];
        if (![self isSubviewCollapsed:subview]) {
            visibleCount++;
            totalHeightBefore += NSHeight([subview frame]);
        }
        if (i + 1 < count && ![self _shouldHideDividerAtIndex:(NSInteger)i]) {
            totalDividerHeight += divThick;
        }
    }

    if (visibleCount == 0) {
        return;
    }

    CGFloat totalHeightAfter = NSHeight(bounds) - totalDividerHeight;
    if (totalHeightAfter < 0.0) {
        totalHeightAfter = 0.0;
    }

    CGFloat y = bounds.origin.y;
    NSUInteger seenVisible = 0;
    for (NSUInteger i = 0; i < count; i++) {
        NSView *subview = [_arrangedSubviews objectAtIndex:i];
        if (![self isSubviewCollapsed:subview]) {
            seenVisible++;
            CGFloat h;
            if (seenVisible == visibleCount) {
                h = MAX(0.0, NSMaxY(bounds) - y);
            } else if (totalHeightBefore > 0.0) {
                h = floor(NSHeight([subview frame]) * (totalHeightAfter / totalHeightBefore));
            } else {
                h = floor(totalHeightAfter / (CGFloat)visibleCount);
            }
            [subview setFrame:NSMakeRect(bounds.origin.x, y, width, h)];
            y += h;
        }
        if (i + 1 < count && ![self _shouldHideDividerAtIndex:(NSInteger)i]) {
            y += divThick;
        }
    }
}

- (void)adjustSubviews {
    if ([_arrangedSubviews count] == 0) {
        return;
    }

    [self _postNoteWillResize];

    if ([self isVertical]) {
        [self _adjustSubviewWidths];
    } else {
        [self _adjustSubviewHeights];
    }

    [self setNeedsDisplay:YES];
    [self _postNoteDidResize];
}

- (CGFloat)dividerThickness {
    switch (_dividerStyle) {
        case NSSplitViewDividerStyleThin:
            return 1.0;
        case NSSplitViewDividerStylePaneSplitter:
            return 10.0;
        case NSSplitViewDividerStyleThick:
        default:
            return 9.0;
    }
}

- (NSColor *)dividerColor {
    NSAppearance *effApp = [self effectiveAppearance];
    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    CUIHarmonyAppearance appCode = effApp
        ? (CUIHarmonyAppearance)[effApp _harmonyAppearanceCode]
        : CUIHarmonyAppearanceLight;
    CUIHarmonyAccent accent = (CUIHarmonyAccent)[NSAppearance _harmonyAccent];

    double r = 0.0, g = 0.0, b = 0.0, a = 0.14;
    if (CUIHarmonyThemeCopyColor(family, appCode, accent, "separatorColor", &r, &g, &b, &a)) {
        return [NSColor colorWithSRGBRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b alpha:(CGFloat)a];
    }
    return [NSColor separatorColor];
}

- (NSImage *)dimpleImage {
    if ([self isVertical]) {
        return [NSImage imageNamed:@"NSSplitViewVDimple"];
    }
    return [NSImage imageNamed:@"NSSplitViewHDimple"];
}

- (void)drawDividerInRect:(NSRect)rect {
    if (_dividerStyle == NSSplitViewDividerStyleThin) {
        [[self dividerColor] setFill];
        NSRectFillUsingOperation(rect, NSCompositeSourceOver);
        return;
    }

    if (_dividerStyle != NSSplitViewDividerStylePaneSplitter) {
        [[self dividerColor] setFill];
        NSRectFillUsingOperation(rect, NSCompositeSourceOver);
    }

    NSImage *image = [self dimpleImage];
    if (image != nil) {
        NSSize imageSize = [image size];
        NSPoint point = rect.origin;
        point.x += floor((NSWidth(rect) - imageSize.width) / 2.0);
        point.y += floor((NSHeight(rect) - imageSize.height) / 2.0);
        [image drawAtPoint:point
                  fromRect:NSZeroRect
                 operation:NSCompositeSourceOver
                  fraction:1.0];
    }
}

- (void)addSubview:(NSView *)view {
    [super addSubview:view];
    if (_arrangesAllSubviews && view != nil &&
        [_arrangedSubviews indexOfObjectIdenticalTo:view] == NSNotFound) {
        [_arrangedSubviews addObject:view];
        [_holdingPriorities addObject:[NSNumber numberWithFloat:NSLayoutPriorityDefaultLow]];
        [self adjustSubviews];
    }
}

- (void)willRemoveSubview:(NSView *)subview {
    [super willRemoveSubview:subview];
    NSUInteger idx = [_arrangedSubviews indexOfObjectIdenticalTo:subview];
    if (idx != NSNotFound) {
        [_arrangedSubviews removeObjectAtIndex:idx];
        [_holdingPriorities removeObjectAtIndex:idx];
    }
}

- (void)resizeSubviewsWithOldSize:(NSSize)oldSize {
    NSSize size = [self bounds].size;
    if (size.width < 1.0) size.width = 1.0;
    if (size.height < 1.0) size.height = 1.0;
    if (oldSize.width < 1.0) oldSize.width = 1.0;
    if (oldSize.height < 1.0) oldSize.height = 1.0;

    if ([_delegate respondsToSelector:@selector(splitView:resizeSubviewsWithOldSize:)]) {
        [_delegate splitView:self resizeSubviewsWithOldSize:oldSize];
    } else {
        [self adjustSubviews];
    }
}

- (NSRect)dividerRectAtIndex:(NSUInteger)index {
    if (index >= [_arrangedSubviews count]) {
        return NSZeroRect;
    }
    NSRect rect = [[_arrangedSubviews objectAtIndex:index] frame];
    CGFloat divThick = [self dividerThickness];

    if ([self isVertical]) {
        rect.origin.x = NSMaxX(rect);
        rect.size.width = divThick;
        rect.origin.y = [self bounds].origin.y;
        rect.size.height = NSHeight([self bounds]);
    } else {
        rect.origin.y = NSMaxY(rect);
        rect.size.height = divThick;
        rect.origin.x = [self bounds].origin.x;
        rect.size.width = NSWidth([self bounds]);
    }

    return rect;
}

- (void)drawRect:(NSRect)rect {
    NSUInteger count = [_arrangedSubviews count];
    if (count < 2 || [self dividerThickness] <= 0.0) {
        return;
    }
    for (NSUInteger i = 0; i + 1 < count; i++) {
        if ([self _shouldHideDividerAtIndex:(NSInteger)i]) {
            continue;
        }
        NSRect divRect = [self dividerRectAtIndex:i];
        if (NSIntersectsRect(divRect, rect)) {
            [self drawDividerInRect:divRect];
        }
    }
}

- (NSUInteger)dividerIndexAtPoint:(NSPoint)point {
    NSUInteger count = [_arrangedSubviews count];
    for (NSUInteger i = 0; i + 1 < count; i++) {
        if ([self _shouldHideDividerAtIndex:(NSInteger)i]) {
            continue;
        }
        NSRect rect = [self dividerRectAtIndex:i];
        if ([_delegate respondsToSelector:@selector(splitView:effectiveRect:forDrawnRect:ofDividerAtIndex:)]) {
            rect = [_delegate splitView:self
                          effectiveRect:rect
                           forDrawnRect:rect
                       ofDividerAtIndex:(NSInteger)i];
        }
        if (NSMouseInRect(point, rect, [self isFlipped])) {
            return i;
        }
    }
    return NSNotFound;
}

static CGFloat constrainTo(CGFloat value, CGFloat min, CGFloat max) {
    if (value < min) value = min;
    if (value > max) value = max;
    return value;
}

- (void)mouseDown:(NSEvent *)event {
    NSPoint firstPoint = [self convertPoint:[event locationInWindow] fromView:nil];
    NSUInteger divider = [self dividerIndexAtPoint:firstPoint];

    if (divider == NSNotFound) {
        return;
    }

    NSEventType eventType;
    [self _postNoteWillResize];

    do {
        NSAutoreleasePool *pool = [NSAutoreleasePool new];
        event = [[self window] nextEventMatchingMask:NSLeftMouseUpMask | NSLeftMouseDraggedMask];
        eventType = [event type];
        NSPoint point = [self convertPoint:[event locationInWindow] fromView:nil];

        if ([self isVertical]) {
            [self setPosition:point.x ofDividerAtIndex:(NSInteger)divider];
        } else {
            [self setPosition:point.y ofDividerAtIndex:(NSInteger)divider];
        }
        [pool release];
    } while (eventType != NSLeftMouseUp);

    if ([self dividerThickness] > 0.0) {
        [[self window] invalidateCursorRectsForView:self];
    }

    [self _postNoteDidResize];
}

- (void)resetCursorRects {
    if ([self dividerThickness] <= 0.0) {
        return;
    }

    NSUInteger count = [_arrangedSubviews count];
    NSCursor *cursor = [self isVertical]
        ? [NSCursor resizeLeftRightCursor]
        : [NSCursor resizeUpDownCursor];

    for (NSUInteger i = 0; i + 1 < count; i++) {
        if ([self _shouldHideDividerAtIndex:(NSInteger)i]) {
            continue;
        }
        NSRect rect = [self dividerRectAtIndex:i];
        rect.origin.y -= 1.0;
        [self addCursorRect:rect cursor:cursor];
    }
}

- (CGFloat)minPossiblePositionOfDividerAtIndex:(NSInteger)dividerIndex {
    NSUInteger count = [_arrangedSubviews count];
    if (dividerIndex < 0 || (NSUInteger)(dividerIndex + 1) >= count) {
        return 0.0;
    }

    NSView *subview0 = [_arrangedSubviews objectAtIndex:(NSUInteger)dividerIndex];
    NSView *subview1 = [_arrangedSubviews objectAtIndex:(NSUInteger)(dividerIndex + 1)];
    CGFloat minPos = 0.0;
    if (![self isSubviewCollapsed:subview0]) {
        minPos = [self isVertical] ? NSMinX([subview0 frame]) : NSMinY([subview0 frame]);
    } else if (![self isSubviewCollapsed:subview1]) {
        minPos = [self isVertical] ? NSMinX([subview1 frame]) : NSMinY([subview1 frame]);
    }

    if ([_delegate respondsToSelector:@selector(splitView:constrainMinCoordinate:ofSubviewAt:)]) {
        minPos = [_delegate splitView:self
               constrainMinCoordinate:minPos
                          ofSubviewAt:dividerIndex];
    }
    return minPos;
}

- (CGFloat)maxPossiblePositionOfDividerAtIndex:(NSInteger)dividerIndex {
    NSUInteger count = [_arrangedSubviews count];
    if (dividerIndex < 0 || (NSUInteger)(dividerIndex + 1) >= count) {
        return 0.0;
    }

    NSView *subview0 = [_arrangedSubviews objectAtIndex:(NSUInteger)dividerIndex];
    NSView *subview1 = [_arrangedSubviews objectAtIndex:(NSUInteger)(dividerIndex + 1)];
    CGFloat divThick = [self dividerThickness];
    CGFloat maxPos = 0.0;
    if (![self isSubviewCollapsed:subview1]) {
        maxPos = ([self isVertical] ? NSMaxX([subview1 frame]) : NSMaxY([subview1 frame])) - divThick;
    } else if (![self isSubviewCollapsed:subview0]) {
        maxPos = ([self isVertical] ? NSMaxX([subview0 frame]) : NSMaxY([subview0 frame])) - divThick;
    } else {
        maxPos = ([self isVertical] ? NSWidth([self bounds]) : NSHeight([self bounds])) - divThick;
    }
    if (maxPos < 0.0) {
        maxPos = 0.0;
    }

    if ([_delegate respondsToSelector:@selector(splitView:constrainMaxCoordinate:ofSubviewAt:)]) {
        maxPos = [_delegate splitView:self
               constrainMaxCoordinate:maxPos
                          ofSubviewAt:dividerIndex];
    }
    return maxPos;
}

- (void)setPosition:(CGFloat)position ofDividerAtIndex:(NSInteger)dividerIndex {
    NSUInteger count = [_arrangedSubviews count];
    if (dividerIndex < 0 || (NSUInteger)(dividerIndex + 1) >= count) {
        return;
    }

    NSView *subview0 = [_arrangedSubviews objectAtIndex:(NSUInteger)dividerIndex];
    NSView *subview1 = [_arrangedSubviews objectAtIndex:(NSUInteger)(dividerIndex + 1)];
    BOOL subview0Expanded = ![self isSubviewCollapsed:subview0];
    BOOL subview1Expanded = ![self isSubviewCollapsed:subview1];

    NSRect bounds = [self bounds];
    NSRect frame0 = subview0Expanded ? [subview0 frame] : NSZeroRect;
    NSRect frame1 = subview1Expanded ? [subview1 frame] : NSZeroRect;
    CGFloat divThick = [self dividerThickness];

    CGFloat spanStart = 0.0;
    CGFloat spanEnd = [self isVertical] ? NSWidth(bounds) : NSHeight(bounds);

    if (subview0Expanded) {
        spanStart = [self isVertical] ? NSMinX(frame0) : NSMinY(frame0);
    } else if (subview1Expanded) {
        spanStart = [self isVertical] ? NSMinX(frame1) : NSMinY(frame1);
    }

    if (subview1Expanded) {
        spanEnd = [self isVertical] ? NSMaxX(frame1) : NSMaxY(frame1);
    } else if (subview0Expanded) {
        spanEnd = [self isVertical] ? NSMaxX(frame0) : NSMaxY(frame0);
    }

    CGFloat minPosition = spanStart;
    CGFloat maxPosition = MAX(spanStart, spanEnd - divThick);

    if ([_delegate respondsToSelector:@selector(splitView:constrainMinCoordinate:ofSubviewAt:)]) {
        minPosition = [_delegate splitView:self
                    constrainMinCoordinate:minPosition
                               ofSubviewAt:dividerIndex];
    }
    if ([_delegate respondsToSelector:@selector(splitView:constrainMaxCoordinate:ofSubviewAt:)]) {
        maxPosition = [_delegate splitView:self
                    constrainMaxCoordinate:maxPosition
                               ofSubviewAt:dividerIndex];
    }
    if (maxPosition < minPosition) {
        maxPosition = minPosition;
    }

    if ([_delegate respondsToSelector:@selector(splitView:constrainSplitPosition:ofSubviewAt:)]) {
        position = [_delegate splitView:self
                 constrainSplitPosition:position
                            ofSubviewAt:dividerIndex];
    }

    BOOL canCheckCollapse = [_delegate respondsToSelector:@selector(splitView:canCollapseSubview:)];
    BOOL collapseStateChanged = NO;

    if (canCheckCollapse) {
        if (position < minPosition && [_delegate splitView:self canCollapseSubview:subview0]) {
            if (![subview0 isHidden]) {
                [subview0 setHidden:YES];
                collapseStateChanged = YES;
            }
            if ([subview1 isHidden]) {
                [subview1 setHidden:NO];
                collapseStateChanged = YES;
            }
        } else if (position > maxPosition && [_delegate splitView:self canCollapseSubview:subview1]) {
            if (![subview1 isHidden]) {
                [subview1 setHidden:YES];
                collapseStateChanged = YES;
            }
            if ([subview0 isHidden]) {
                [subview0 setHidden:NO];
                collapseStateChanged = YES;
            }
        } else {
            if (position >= minPosition && [subview0 isHidden]) {
                [subview0 setHidden:NO];
                collapseStateChanged = YES;
            }
            if (position <= maxPosition && [subview1 isHidden]) {
                [subview1 setHidden:NO];
                collapseStateChanged = YES;
            }
        }
    }

    if (collapseStateChanged) {
        [self adjustSubviews];
        return;
    }

    CGFloat clamped = floor(constrainTo(position, minPosition, maxPosition));

    [self _postNoteWillResize];
    if ([self isVertical]) {
        CGFloat w0 = MAX(0.0, clamped - spanStart);
        CGFloat x1 = clamped + divThick;
        CGFloat w1 = MAX(0.0, spanEnd - x1);
        if (![subview0 isHidden]) {
            [subview0 setFrame:NSMakeRect(spanStart, bounds.origin.y, w0, NSHeight(bounds))];
            [subview0 setNeedsDisplay:YES];
        }
        if (![subview1 isHidden]) {
            [subview1 setFrame:NSMakeRect(x1, bounds.origin.y, w1, NSHeight(bounds))];
            [subview1 setNeedsDisplay:YES];
        }
    } else {
        CGFloat h0 = MAX(0.0, clamped - spanStart);
        CGFloat y1 = clamped + divThick;
        CGFloat h1 = MAX(0.0, spanEnd - y1);
        if (![subview0 isHidden]) {
            [subview0 setFrame:NSMakeRect(bounds.origin.x, spanStart, NSWidth(bounds), h0)];
            [subview0 setNeedsDisplay:YES];
        }
        if (![subview1 isHidden]) {
            [subview1 setFrame:NSMakeRect(bounds.origin.x, y1, NSWidth(bounds), h1)];
            [subview1 setNeedsDisplay:YES];
        }
    }
    [self setNeedsDisplay:YES];
    [self _postNoteDidResize];
}

@end
