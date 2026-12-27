/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSPopover.h>
#import <objc/runtime.h>
#import <AppKit/NSAppearance.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSScreen.h>
#import <AppKit/NSView.h>
#import <AppKit/NSViewController.h>
#import <AppKit/NSWindow.h>
#import <CoreUI/HarmonyTheme.h>
#import <Foundation/NSNotification.h>
#include <math.h>

extern id objc_storeWeakOrNil(id *location, id object);
extern id objc_loadWeakRetained(id *location);

/* The last window that held keyboard focus (first responder or key window).
 * It is a zeroing weak slot so closing/releasing a window cannot leave a
 * dangling focus target behind. */
static id sEdenLastFocusedWindow = nil;

@interface NSAppearance (EdenPopoverPrivate)
+ (NSAppearance *)_systemAppearance;
@end

@interface NSWindow (EdenAppearance)
- (NSAppearance *)appearance;
- (void)setAppearance:(NSAppearance *)appearance;
- (NSAppearance *)effectiveAppearance;
@end

@interface NSPopover (EdenInternal)
- (BOOL)_attemptDetachToWindow;
- (NSRectEdge)_effectiveEdge;
- (NSWindow *)_popoverWindow;
- (NSWindow *)_anchorWindow;
- (BOOL)_isRelatedKeyWindow:(NSWindow *)newKey;
- (BOOL)_isWindowInParentChain:(NSWindow *)candidate;
+ (void)_edenNoteFocusedWindow:(NSWindow *)window;
+ (void)_edenForgetFocusedWindow:(NSWindow *)window;
@end

NSString *const NSPopoverCloseReasonKey = @"NSPopoverCloseReasonKey";
NSPopoverCloseReasonValue const NSPopoverCloseReasonStandard = @"NSPopoverCloseReasonStandard";
NSPopoverCloseReasonValue const NSPopoverCloseReasonDetachToWindow = @"NSPopoverCloseReasonDetachToWindow";

NSString *const NSPopoverWillShowNotification = @"NSPopoverWillShowNotification";
NSString *const NSPopoverDidShowNotification = @"NSPopoverDidShowNotification";
NSString *const NSPopoverWillCloseNotification = @"NSPopoverWillCloseNotification";
NSString *const NSPopoverDidCloseNotification = @"NSPopoverDidCloseNotification";

static const CGFloat kEdenPopoverCornerRadius = 12.0;
static const CGFloat kEdenPopoverInset = 13.0;
static const CGFloat kEdenPopoverArrowHeight = 13.0;
static const CGFloat kEdenPopoverArrowBase = 16.0;
static const CGFloat kEdenPopoverDetachDragThreshold = 12.0;

static NSRectEdge _edenOppositeEdge(NSRectEdge edge) {
    switch (edge) {
        case NSMinXEdge: return NSMaxXEdge;
        case NSMaxXEdge: return NSMinXEdge;
        case NSMinYEdge: return NSMaxYEdge;
        case NSMaxYEdge:
        default:         return NSMinYEdge;
    }
}

static NSRect _edenPopoverWindowFrameForEdge(NSRectEdge edge,
                                             NSRect anchorRect,
                                             NSSize contentSize) {
    CGFloat inset = kEdenPopoverInset;
    CGFloat winW = contentSize.width + inset * 2.0;
    CGFloat winH = contentSize.height + inset * 2.0;
    CGFloat x = 0.0;
    CGFloat y = 0.0;

    switch (edge) {
        case NSMinXEdge:
            x = NSMinX(anchorRect) - winW;
            y = NSMidY(anchorRect) - winH * 0.5;
            break;
        case NSMaxXEdge:
            x = NSMaxX(anchorRect);
            y = NSMidY(anchorRect) - winH * 0.5;
            break;
        case NSMinYEdge:
            x = NSMidX(anchorRect) - winW * 0.5;
            y = NSMinY(anchorRect) - winH;
            break;
        case NSMaxYEdge:
        default:
            x = NSMidX(anchorRect) - winW * 0.5;
            y = NSMaxY(anchorRect);
            break;
    }
    return NSMakeRect(floor(x), floor(y), ceil(winW), ceil(winH));
}

static BOOL _edenFrameFitsPrimaryAxis(NSRect frame, NSRect visFrame, NSRectEdge edge) {
    switch (edge) {
        case NSMinXEdge: return NSMinX(frame) >= NSMinX(visFrame);
        case NSMaxXEdge: return NSMaxX(frame) <= NSMaxX(visFrame);
        case NSMinYEdge: return NSMinY(frame) >= NSMinY(visFrame);
        case NSMaxYEdge:
        default:         return NSMaxY(frame) <= NSMaxY(visFrame);
    }
}

static NSRect _edenClampPopoverFrame(NSRect frame, NSRect visFrame) {
    if (NSMinX(frame) < NSMinX(visFrame))
        frame.origin.x = NSMinX(visFrame);
    if (NSMaxX(frame) > NSMaxX(visFrame))
        frame.origin.x = NSMaxX(visFrame) - frame.size.width;
    if (NSMinY(frame) < NSMinY(visFrame))
        frame.origin.y = NSMinY(visFrame);
    if (NSMaxY(frame) > NSMaxY(visFrame))
        frame.origin.y = NSMaxY(visFrame) - frame.size.height;
    return frame;
}

/* Arrowed 12pt rounded-corner Harmony popover container (flat translucent tint;
 * heavy compositor backdrop blur strictly OFF by default). */
@interface _EdenPopoverContainerView : NSView {
    NSPopover *_ownerPopover; /* non-retained */
    NSRectEdge _arrowEdge;
    CGFloat _arrowOffset;
    NSPoint _dragStartPoint;
    BOOL _trackingDetachDrag;
}
- (void)setOwnerPopover:(NSPopover *)popover;
- (void)setArrowEdge:(NSRectEdge)edge offset:(CGFloat)offset;
- (NSRect)cardContentRect;
@end

@implementation _EdenPopoverContainerView

- (BOOL)isOpaque {
    return NO;
}

- (void)setOwnerPopover:(NSPopover *)popover {
    _ownerPopover = popover;
}

- (void)setArrowEdge:(NSRectEdge)edge offset:(CGFloat)offset {
    _arrowEdge = edge;
    _arrowOffset = offset;
    [self setNeedsDisplay:YES];
}

- (NSRect)cardContentRect {
    return NSInsetRect([self bounds], kEdenPopoverInset, kEdenPopoverInset);
}

- (NSBezierPath *)_popoverPathForCardRect:(NSRect)card {
    CGFloat r = kEdenPopoverCornerRadius;
    CGFloat ai = kEdenPopoverArrowHeight;
    CGFloat halfBase = kEdenPopoverArrowBase * 0.5;
    BOOL hideArrow = (_ownerPopover != nil && [(id)_ownerPopover shouldHideAnchor]);

    NSRect c = NSInsetRect(card, 0.5, 0.5);
    CGFloat minX = NSMinX(c);
    CGFloat maxX = NSMaxX(c);
    CGFloat minY = NSMinY(c);
    CGFloat maxY = NSMaxY(c);

    /* One continuous outline: the arrow replaces the card edge segment
     * instead of sitting on top of it as a separate stroked triangle. */
    NSBezierPath *path = [NSBezierPath bezierPath];
    [path moveToPoint:NSMakePoint(minX + r, maxY)];
    if (!hideArrow && _arrowEdge == NSMaxYEdge) {
        CGFloat cx = _arrowOffset;
        if (cx < minX + r + halfBase) cx = minX + r + halfBase;
        if (cx > maxX - r - halfBase) cx = maxX - r - halfBase;
        [path lineToPoint:NSMakePoint(cx - halfBase, maxY)];
        [path lineToPoint:NSMakePoint(cx, maxY + ai)];
        [path lineToPoint:NSMakePoint(cx + halfBase, maxY)];
    }
    [path lineToPoint:NSMakePoint(maxX - r, maxY)];
    [path appendBezierPathWithArcWithCenter:NSMakePoint(maxX - r, maxY - r)
                                     radius:r
                                 startAngle:90.0
                                   endAngle:0.0
                                  clockwise:YES];
    if (!hideArrow && _arrowEdge == NSMaxXEdge) {
        CGFloat cy = _arrowOffset;
        if (cy < minY + r + halfBase) cy = minY + r + halfBase;
        if (cy > maxY - r - halfBase) cy = maxY - r - halfBase;
        [path lineToPoint:NSMakePoint(maxX, cy + halfBase)];
        [path lineToPoint:NSMakePoint(maxX + ai, cy)];
        [path lineToPoint:NSMakePoint(maxX, cy - halfBase)];
    }
    [path lineToPoint:NSMakePoint(maxX, minY + r)];
    [path appendBezierPathWithArcWithCenter:NSMakePoint(maxX - r, minY + r)
                                     radius:r
                                 startAngle:0.0
                                   endAngle:-90.0
                                  clockwise:YES];
    if (!hideArrow && _arrowEdge == NSMinYEdge) {
        CGFloat cx = _arrowOffset;
        if (cx < minX + r + halfBase) cx = minX + r + halfBase;
        if (cx > maxX - r - halfBase) cx = maxX - r - halfBase;
        [path lineToPoint:NSMakePoint(cx + halfBase, minY)];
        [path lineToPoint:NSMakePoint(cx, minY - ai)];
        [path lineToPoint:NSMakePoint(cx - halfBase, minY)];
    }
    [path lineToPoint:NSMakePoint(minX + r, minY)];
    [path appendBezierPathWithArcWithCenter:NSMakePoint(minX + r, minY + r)
                                     radius:r
                                 startAngle:-90.0
                                   endAngle:-180.0
                                  clockwise:YES];
    if (!hideArrow && _arrowEdge == NSMinXEdge) {
        CGFloat cy = _arrowOffset;
        if (cy < minY + r + halfBase) cy = minY + r + halfBase;
        if (cy > maxY - r - halfBase) cy = maxY - r - halfBase;
        [path lineToPoint:NSMakePoint(minX, cy - halfBase)];
        [path lineToPoint:NSMakePoint(minX - ai, cy)];
        [path lineToPoint:NSMakePoint(minX, cy + halfBase)];
    }
    [path lineToPoint:NSMakePoint(minX, maxY - r)];
    [path appendBezierPathWithArcWithCenter:NSMakePoint(minX + r, maxY - r)
                                     radius:r
                                 startAngle:180.0
                                   endAngle:90.0
                                  clockwise:YES];
    [path closePath];
    return path;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect card = [self cardContentRect];
    NSBezierPath *path = [self _popoverPathForCardRect:card];

    NSAppearance *effApp = [self effectiveAppearance];
    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    CUIHarmonyAppearance appCode = effApp
        ? (CUIHarmonyAppearance)[effApp _harmonyAppearanceCode]
        : CUIHarmonyAppearanceLight;
    CUIHarmonyAccent accent = (CUIHarmonyAccent)[NSAppearance _harmonyAccent];

    double r = 0.0, g = 0.0, b = 0.0, a = 0.0;
    if (CUIHarmonyThemeCopyColor(family, appCode, accent, "popoverBackgroundColor", &r, &g, &b, &a) ||
        CUIHarmonyThemeCopyColor(family, appCode, accent, "windowBackgroundColor", &r, &g, &b, &a)) {
        [[NSColor colorWithSRGBRed:(CGFloat)r green:(CGFloat)g blue:(CGFloat)b alpha:(CGFloat)a] setFill];
    } else {
        [[NSColor controlBackgroundColor] setFill];
    }
    [path fill];

    double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.0;
    double bw = 1.0;
    if (CUIHarmonyThemeCopyColor(family, appCode, accent, "separatorColor", &sr, &sg, &sb, &sa)) {
        [[NSColor colorWithSRGBRed:(CGFloat)sr green:(CGFloat)sg blue:(CGFloat)sb alpha:(CGFloat)sa] setStroke];
    } else {
        [[NSColor separatorColor] setStroke];
    }
    CUIHarmonyThemeGetMetric(family, "borderWidth", &bw);
    [path setLineWidth:(CGFloat)(bw >= 1.0 ? bw : 1.0)];
    [path stroke];
}

- (void)mouseDown:(NSEvent *)event {
    _dragStartPoint = [event locationInWindow];
    _trackingDetachDrag = YES;
}

- (void)mouseDragged:(NSEvent *)event {
    if (!_trackingDetachDrag || _ownerPopover == nil)
        return;
    NSPoint cur = [event locationInWindow];
    CGFloat dx = cur.x - _dragStartPoint.x;
    CGFloat dy = cur.y - _dragStartPoint.y;
    if (hypot(dx, dy) >= kEdenPopoverDetachDragThreshold) {
        _trackingDetachDrag = NO;
        [_ownerPopover _attemptDetachToWindow];
    }
}

- (void)mouseUp:(NSEvent *)event {
    (void)event;
    _trackingDetachDrag = NO;
}

@end

@interface _EdenPopoverWindow : NSWindow {
    NSPopover *_ownerPopover; /* non-retained */
}
- (void)setOwnerPopover:(NSPopover *)popover;
@end

@implementation _EdenPopoverWindow
- (BOOL)canBecomeKeyWindow { return YES; }
- (BOOL)canBecomeMainWindow { return NO; }
- (BOOL)isKeyWindow {
    if (![self isVisible])
        return NO;
    if (_ownerPopover != nil)
        return [_ownerPopover isShown] && ![_ownerPopover isDetached] &&
               [_ownerPopover _isWindowInParentChain:[NSApp keyWindow]];
    return [NSApp keyWindow] == self;
}
- (void)setOwnerPopover:(NSPopover *)popover { _ownerPopover = popover; }
- (NSPopover *)_ownerPopover { return _ownerPopover; }
- (void)resignKeyWindow {
    NSPopover *owner = _ownerPopover;
    BOOL keepOpen = (owner != nil && [owner behavior] == NSPopoverBehaviorTransient &&
                     [owner _isRelatedKeyWindow:[NSApp keyWindow]]);
    [super resignKeyWindow];
    if (owner != nil && [owner behavior] == NSPopoverBehaviorTransient && !keepOpen)
        [owner close];
}
- (void)keyDown:(NSEvent *)event {
    if ([[event characters] isEqualToString:@"\x1b"] && _ownerPopover != nil &&
        [_ownerPopover behavior] != NSPopoverBehaviorApplicationDefined)
        [_ownerPopover performClose:nil];
    else
        [super keyDown:event];
}
@end

@implementation NSPopover

@dynamic contentViewController;
@dynamic contentSize;
@dynamic behavior;
@dynamic animates;
@dynamic shown;
@dynamic detached;
@dynamic delegate;
@dynamic appearance;
@dynamic effectiveAppearance;
@dynamic positioningRect;
@dynamic hasFullSizeContent;

- (id)init {
    self = [super init];
    if (self) {
        _behavior = NSPopoverBehaviorApplicationDefined;
        _animates = YES;
        _shown = NO;
        _detached = NO;
        _hasFullSizeContent = NO;
        _observingDismissal = NO;
        _contentSize = NSZeroSize;
        _positioningRect = NSZeroRect;
        _preferredEdge = NSMaxYEdge;
        _effectiveEdge = NSMaxYEdge;
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self && [coder allowsKeyedCoding]) {
        _behavior = (NSPopoverBehavior)[coder decodeIntegerForKey:@"NSBehavior"];
        _animates = [coder containsValueForKey:@"NSAnimates"] ? [coder decodeBoolForKey:@"NSAnimates"] : YES;
        _contentSize = [coder decodeSizeForKey:@"NSContentSize"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding]) {
        [coder encodeInteger:_behavior forKey:@"NSBehavior"];
        [coder encodeBool:_animates forKey:@"NSAnimates"];
        [coder encodeSize:_contentSize forKey:@"NSContentSize"];
    }
}

- (void)_removeDismissalObservers {
    if (_observingDismissal) {
        [[NSNotificationCenter defaultCenter] removeObserver:self];
        _observingDismissal = NO;
    }
}

- (void)dealloc {
    [self _removeDismissalObservers];
    if (_popoverWindow != nil) {
        [NSPopover _edenForgetFocusedWindow:_popoverWindow];
        if ([_popoverWindow isKindOfClass:[_EdenPopoverWindow class]])
            [(id)_popoverWindow setOwnerPopover:nil];
        [_popoverWindow orderOut:nil];
        [_popoverWindow release];
        _popoverWindow = nil;
    }
    if (_detachedWindow != nil) {
        [_detachedWindow orderOut:nil];
        [_detachedWindow release];
        _detachedWindow = nil;
    }
    [_contentViewController release];
    [_appearance release];
    [super dealloc];
}

- (NSViewController *)contentViewController {
    return _contentViewController;
}

- (void)setContentViewController:(NSViewController *)viewController {
    if (_contentViewController == viewController)
        return;
    [_contentViewController release];
    _contentViewController = [viewController retain];
    if (_contentViewController != nil && _contentSize.width <= 0.0 && _contentSize.height <= 0.0) {
        NSView *v = [_contentViewController view];
        if (v != nil)
            _contentSize = [v frame].size;
    }
}

- (NSSize)contentSize {
    if (_contentSize.width > 0.0 && _contentSize.height > 0.0)
        return _contentSize;
    if (_contentViewController != nil) {
        NSView *v = [_contentViewController view];
        if (v != nil)
            return [v frame].size;
    }
    return _contentSize;
}

- (void)setContentSize:(NSSize)size {
    _contentSize = size;
    if (_popoverWindow != nil && _shown && !_detached) {
        NSRect f = [_popoverWindow frame];
        f.size = NSMakeSize(size.width + 2.0 * kEdenPopoverInset,
                            size.height + 2.0 * kEdenPopoverInset);
        [_popoverWindow setFrame:f display:YES];
    }
}

- (NSPopoverBehavior)behavior {
    return _behavior;
}

- (void)setBehavior:(NSPopoverBehavior)behavior {
    _behavior = behavior;
}

- (BOOL)animates {
    return _animates;
}

- (void)setAnimates:(BOOL)flag {
    _animates = flag;
}

- (BOOL)isShown {
    return _shown;
}

- (BOOL)isDetached {
    return _detached;
}

- (id<NSPopoverDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<NSPopoverDelegate>)delegate {
    _delegate = delegate;
}

- (NSAppearance *)appearance {
    return _appearance;
}

- (void)setAppearance:(NSAppearance *)appearance {
    if (_appearance == appearance)
        return;
    [_appearance release];
    _appearance = [appearance retain];
    if (_popoverWindow != nil)
        [_popoverWindow setAppearance:_appearance];
    if (_detachedWindow != nil)
        [_detachedWindow setAppearance:_appearance];
}

- (NSAppearance *)effectiveAppearance {
    if (_appearance != nil)
        return _appearance;
    if (_popoverWindow != nil)
        return [_popoverWindow effectiveAppearance];
    return [NSAppearance _systemAppearance];
}

- (NSRect)positioningRect {
    return _positioningRect;
}

- (void)setPositioningRect:(NSRect)rect {
    _positioningRect = rect;
}

- (BOOL)hasFullSizeContent {
    return _hasFullSizeContent;
}

- (void)setHasFullSizeContent:(BOOL)flag {
    _hasFullSizeContent = flag;
}

- (NSRectEdge)_effectiveEdge {
    return _effectiveEdge;
}

- (NSWindow *)_popoverWindow {
    return _popoverWindow;
}

- (NSWindow *)_anchorWindow {
    return [_positioningView window];
}

- (BOOL)_isWindowInParentChain:(NSWindow *)candidate {
    if (candidate == nil || _popoverWindow == nil)
        return NO;
    NSWindow *node = _popoverWindow;
    for (NSUInteger depth = 0; node != nil && depth < 32; depth++) {
        if (node == candidate)
            return YES;
        NSWindow *parent = nil;
        if ([node isKindOfClass:[_EdenPopoverWindow class]]) {
            NSPopover *owner = [(id)node _ownerPopover];
            parent = [owner _anchorWindow];
        }
        if (parent == nil)
            parent = [node sheetParent];
        if (parent == nil || parent == node)
            break;
        node = parent;
    }
    return NO;
}

- (BOOL)_isRelatedKeyWindow:(NSWindow *)newKey {
    if (newKey == nil || _popoverWindow == nil)
        return NO;
    NSWindow *node = newKey;
    for (NSUInteger depth = 0; node != nil && depth < 16; depth++) {
        if (node == _popoverWindow)
            return YES;
        NSWindow *parent = [node sheetParent];
        if (parent == nil || parent == node)
            break;
        node = parent;
    }
    if ([newKey isKindOfClass:[_EdenPopoverWindow class]]) {
        NSPopover *other = [(id)newKey _ownerPopover];
        if (other != nil) {
            NSWindow *anchorWindow = [other _anchorWindow];
            if (anchorWindow == _popoverWindow)
                return YES;
            if ([anchorWindow isKindOfClass:[_EdenPopoverWindow class]] &&
                [(id)anchorWindow _ownerPopover] == self)
                return YES;
        }
    }
    Class menuClass = NSClassFromString(@"NSMenuWindow");
    if (menuClass != nil && [newKey isKindOfClass:menuClass])
        return YES;
    if ([newKey level] == NSPopUpMenuWindowLevel &&
        ![newKey isKindOfClass:[_EdenPopoverWindow class]])
        return YES;
    return NO;
}

- (void)_installDismissalObserversForParentWindow:(NSWindow *)parentWindow {
    [self _removeDismissalObservers];
    if (_behavior != NSPopoverBehaviorTransient && _behavior != NSPopoverBehaviorSemitransient)
        return;

    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    if (_popoverWindow != nil) {
        [nc addObserver:self
               selector:@selector(_handleOutsideDismissalNotification:)
                   name:NSWindowDidResignKeyNotification
                 object:_popoverWindow];
    }
    if (parentWindow != nil) {
        [nc addObserver:self
               selector:@selector(_handleOutsideDismissalNotification:)
                   name:NSWindowDidBecomeKeyNotification
                 object:parentWindow];
    }
    if (_behavior == NSPopoverBehaviorTransient) {
        [nc addObserver:self
               selector:@selector(_handleOutsideDismissalNotification:)
                   name:NSApplicationDidResignActiveNotification
                 object:nil];
    }
    _observingDismissal = YES;
}

- (void)_handleOutsideDismissalNotification:(NSNotification *)note {
    if (!_shown || _detached)
        return;
    if ([[note name] isEqualToString:NSWindowDidResignKeyNotification] &&
        [note object] == _popoverWindow &&
        [self _isRelatedKeyWindow:[NSApp keyWindow]])
        return;
    [self performClose:nil];
}

- (void)_handleDetachedWindowWillClose:(NSNotification *)note {
    (void)note;
    if (!_shown || !_detached)
        return;
    [self close];
}

- (void)showRelativeToRect:(NSRect)positioningRect
                    ofView:(NSView *)positioningView
             preferredEdge:(NSRectEdge)preferredEdge {
    _positioningRect = positioningRect;
    _positioningView = positioningView;
    _preferredEdge = preferredEdge;
    _detached = NO;

    NSSize size = [self contentSize];
    if (size.width < 40.0) size.width = 240.0;
    if (size.height < 30.0) size.height = 160.0;

    NSRect anchorScreenRect = NSMakeRect(120.0, 120.0, 20.0, 20.0);
    NSWindow *parentWindow = [positioningView window];
    if (positioningView != nil && parentWindow != nil) {
        NSRect viewRect = NSIsEmptyRect(positioningRect) ? [positioningView bounds] : positioningRect;
        NSRect winRect = [positioningView convertRect:viewRect toView:nil];
        NSRect parentFrame = [parentWindow frame];
        anchorScreenRect = NSMakeRect(parentFrame.origin.x + winRect.origin.x,
                                      parentFrame.origin.y + winRect.origin.y,
                                      winRect.size.width,
                                      winRect.size.height);
    }

    NSScreen *screen = parentWindow ? [parentWindow screen] : [NSScreen mainScreen];
    if (screen == nil)
        screen = [NSScreen mainScreen];
    NSRect visFrame = screen ? [screen visibleFrame] : NSMakeRect(0.0, 0.0, 1280.0, 800.0);
    if (NSIsEmptyRect(visFrame))
        visFrame = NSMakeRect(0.0, 0.0, 1280.0, 800.0);

    NSRectEdge chosenEdge = preferredEdge;
    NSRect popFrame = _edenPopoverWindowFrameForEdge(chosenEdge, anchorScreenRect, size);
    if (!_edenFrameFitsPrimaryAxis(popFrame, visFrame, chosenEdge)) {
        NSRectEdge opposite = _edenOppositeEdge(chosenEdge);
        NSRect flippedFrame = _edenPopoverWindowFrameForEdge(opposite, anchorScreenRect, size);
        if (_edenFrameFitsPrimaryAxis(flippedFrame, visFrame, opposite)) {
            chosenEdge = opposite;
            popFrame = flippedFrame;
        }
    }
    popFrame = _edenClampPopoverFrame(popFrame, visFrame);

    if (_shown) {
        if (_popoverWindow == nil)
            return;
        _effectiveEdge = chosenEdge;
        [_popoverWindow setFrame:popFrame display:YES];
        NSView *windowContentView = [_popoverWindow contentView];
        if ([windowContentView isKindOfClass:[_EdenPopoverContainerView class]]) {
            _EdenPopoverContainerView *container = (_EdenPopoverContainerView *)windowContentView;
            NSRect containerBounds = NSMakeRect(0.0, 0.0, popFrame.size.width, popFrame.size.height);
            [container setFrame:containerBounds];
            [container setOwnerPopover:self];
            NSRectEdge arrowEdge = _edenOppositeEdge(_effectiveEdge);
            CGFloat arrowOffset = (_effectiveEdge == NSMinYEdge || _effectiveEdge == NSMaxYEdge)
                ? (NSMidX(anchorScreenRect) - NSMinX(popFrame))
                : (NSMidY(anchorScreenRect) - NSMinY(popFrame));
            [container setArrowEdge:arrowEdge offset:arrowOffset];
            NSView *contentView = [_contentViewController view];
            if (contentView != nil)
                [contentView setFrame:[container cardContentRect]];
            [container setNeedsDisplay:YES];
            [_popoverWindow displayIfNeeded];
        }
        [self _installDismissalObserversForParentWindow:parentWindow];
        return;
    }

    _effectiveEdge = chosenEdge;

    NSNotification *willShow = [NSNotification notificationWithName:NSPopoverWillShowNotification object:self];
    if ([_delegate respondsToSelector:@selector(popoverWillShow:)])
        [_delegate popoverWillShow:willShow];
    [[NSNotificationCenter defaultCenter] postNotification:willShow];

    if (_popoverWindow == nil) {
        _popoverWindow = [[_EdenPopoverWindow alloc] initWithContentRect:popFrame
                                                              styleMask:NSBorderlessWindowMask
                                                                backing:NSBackingStoreBuffered
                                                                  defer:NO];
        [_popoverWindow setReleasedWhenClosed:NO];
        [(id)_popoverWindow setOwnerPopover:self];
        [_popoverWindow setOpaque:NO];
        [_popoverWindow setHasShadow:YES];
        [_popoverWindow setBackgroundColor:[NSColor clearColor]];
        [_popoverWindow setLevel:NSPopUpMenuWindowLevel];
    } else {
        [_popoverWindow setFrame:popFrame display:NO];
    }

    if (_appearance != nil)
        [_popoverWindow setAppearance:_appearance];

    NSRect containerBounds = NSMakeRect(0.0, 0.0, popFrame.size.width, popFrame.size.height);
    _EdenPopoverContainerView *container = [[[_EdenPopoverContainerView alloc] initWithFrame:containerBounds] autorelease];
    [container setOwnerPopover:self];

    NSRectEdge arrowEdge = _edenOppositeEdge(_effectiveEdge);
    CGFloat arrowOffset = (_effectiveEdge == NSMinYEdge || _effectiveEdge == NSMaxYEdge)
        ? (NSMidX(anchorScreenRect) - NSMinX(popFrame))
        : (NSMidY(anchorScreenRect) - NSMinY(popFrame));
    [container setArrowEdge:arrowEdge offset:arrowOffset];

    if (_contentViewController != nil) {
        NSView *contentView = [_contentViewController view];
        if (contentView != nil) {
            [contentView setFrame:[container cardContentRect]];
            [container addSubview:contentView];
        }
    }
    [_popoverWindow setContentView:container];

    _shown = YES;
    if (parentWindow != nil) {
        [_popoverWindow orderFront:nil];
    }
    [self _installDismissalObserversForParentWindow:parentWindow];

    NSNotification *didShow = [NSNotification notificationWithName:NSPopoverDidShowNotification object:self];
    if ([_delegate respondsToSelector:@selector(popoverDidShow:)])
        [_delegate popoverDidShow:didShow];
    [[NSNotificationCenter defaultCenter] postNotification:didShow];
}

- (void)_closeWithReason:(NSPopoverCloseReasonValue)reason {
    if (!_shown)
        return;

    [self _removeDismissalObservers];

    NSDictionary *info = [NSDictionary dictionaryWithObject:reason
                                                     forKey:NSPopoverCloseReasonKey];
    NSNotification *willClose = [NSNotification notificationWithName:NSPopoverWillCloseNotification
                                                              object:self
                                                            userInfo:info];
    if ([_delegate respondsToSelector:@selector(popoverWillClose:)])
        [_delegate popoverWillClose:willClose];
    [[NSNotificationCenter defaultCenter] postNotification:willClose];

    _shown = NO;
    _detached = NO;
    if (_popoverWindow != nil) {
        [NSPopover _edenForgetFocusedWindow:_popoverWindow];
        [_popoverWindow orderOut:nil];
    }
    if (_detachedWindow != nil) {
        [_detachedWindow orderOut:nil];
        [_detachedWindow release];
        _detachedWindow = nil;
    }

    NSNotification *didClose = [NSNotification notificationWithName:NSPopoverDidCloseNotification
                                                             object:self
                                                           userInfo:info];
    if ([_delegate respondsToSelector:@selector(popoverDidClose:)])
        [_delegate popoverDidClose:didClose];
    [[NSNotificationCenter defaultCenter] postNotification:didClose];
}

- (BOOL)_attemptDetachToWindow {
    if (!_shown || _detached)
        return NO;
    if (![_delegate respondsToSelector:@selector(popoverShouldDetach:)] ||
        ![_delegate popoverShouldDetach:self]) {
        return NO;
    }

    if ([_delegate respondsToSelector:@selector(detachableWindowForPopover:)]) {
        NSWindow *customWindow = [_delegate detachableWindowForPopover:self];
        if (customWindow != nil) {
            [self _closeWithReason:NSPopoverCloseReasonDetachToWindow];
            [customWindow makeKeyAndOrderFront:self];
            return YES;
        }
    }

    /* Implicit detached window retains contentViewController and keeps isDetached == YES. */
    [self _removeDismissalObservers];
    NSSize size = [self contentSize];
    if (size.width < 40.0) size.width = 240.0;
    if (size.height < 30.0) size.height = 160.0;

    NSPoint origin = _popoverWindow ? [_popoverWindow frame].origin : NSMakePoint(140.0, 140.0);
    NSRect winRect = NSMakeRect(origin.x, origin.y, size.width, size.height);
    NSWindow *detached = [[NSWindow alloc] initWithContentRect:winRect
                                                     styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                                       backing:NSBackingStoreBuffered
                                                         defer:NO];
    if (_appearance != nil)
        [detached setAppearance:_appearance];
    NSString *title = [_contentViewController title];
    if (title != nil)
        [detached setTitle:title];
    if (_contentViewController != nil) {
        NSView *cv = [_contentViewController view];
        if (cv != nil) {
            [cv removeFromSuperview];
            [cv setFrame:NSMakeRect(0.0, 0.0, size.width, size.height)];
            [detached setContentView:cv];
        }
    }

    [_popoverWindow orderOut:nil];
    [_detachedWindow release];
    _detachedWindow = detached;
    _detached = YES;

    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(_handleDetachedWindowWillClose:)
                                                 name:NSWindowWillCloseNotification
                                               object:_detachedWindow];
    _observingDismissal = YES;
    [_detachedWindow makeKeyAndOrderFront:self];

    if ([_delegate respondsToSelector:@selector(popoverDidDetach:)])
        [_delegate popoverDidDetach:self];
    return YES;
}

- (void)performClose:(id)sender {
    (void)sender;
    if (!_shown)
        return;
    if ([_delegate respondsToSelector:@selector(popoverShouldClose:)]) {
        if (![_delegate popoverShouldClose:self])
            return;
    }
    [self close];
}

- (void)close {
    [self _closeWithReason:NSPopoverCloseReasonStandard];
}

- (BOOL)_isEventInsidePopoverWindow:(NSWindow *)target {
    NSWindow *node = target;
    for (NSUInteger depth = 0; node != nil && depth < 16; depth++) {
        if (node == _popoverWindow)
            return YES;
        if ([node isKindOfClass:[_EdenPopoverWindow class]]) {
            NSPopover *owner = [(id)node _ownerPopover];
            if (owner == self)
                return YES;
            if (owner != nil) {
                NSWindow *anchor = [owner _anchorWindow];
                if (anchor == _popoverWindow)
                    return YES;
                if ([anchor isKindOfClass:[_EdenPopoverWindow class]] &&
                    [(id)anchor _ownerPopover] == self)
                    return YES;
            }
        }
        NSWindow *parent = [node sheetParent];
        if (parent == nil || parent == node)
            break;
        node = parent;
    }
    return NO;
}

- (BOOL)_isMenuLikeWindow:(NSWindow *)target {
    if (target == nil || target == _popoverWindow)
        return NO;
    if ([target isKindOfClass:[_EdenPopoverWindow class]])
        return NO;
    Class menuClass = NSClassFromString(@"NSMenuWindow");
    if (menuClass != nil && [target isKindOfClass:menuClass])
        return YES;
    if ([target level] == NSPopUpMenuWindowLevel)
        return YES;
    return NO;
}

- (BOOL)_isWindow:(NSWindow *)window inSheetChainOf:(NSWindow *)ancestor {
    NSWindow *node = window;
    for (NSUInteger depth = 0; node != nil && depth < 16; depth++) {
        if (node == ancestor)
            return YES;
        NSWindow *parent = [node sheetParent];
        if (parent == nil || parent == node)
            break;
        node = parent;
    }
    return NO;
}

+ (void)_edenNoteFocusedWindow:(NSWindow *)window {
    if (window == nil)
        return;
    NSWindow *key = [NSApp keyWindow];
    if (window != key) {
        if (![window isKindOfClass:[_EdenPopoverWindow class]])
            return;
        NSPopover *popover = [(id)window _ownerPopover];
        if (popover == nil || ![popover isShown] || [popover isDetached] || ![window isVisible])
            return;
        if (key == nil || ![popover _isWindowInParentChain:key])
            return;
    }
    objc_storeWeakOrNil(&sEdenLastFocusedWindow, window);
}

+ (void)_edenForgetFocusedWindow:(NSWindow *)window {
    if (window == nil)
        return;
    id current = objc_loadWeakRetained(&sEdenLastFocusedWindow);
    if (current == window)
        objc_storeWeakOrNil(&sEdenLastFocusedWindow, nil);
    [current release];
}

+ (NSWindow *)_edenActivePopoverWindow {
    NSWindow *last = [objc_loadWeakRetained(&sEdenLastFocusedWindow) autorelease];
    if (![last isKindOfClass:[_EdenPopoverWindow class]])
        return nil;
    NSPopover *popover = [(id)last _ownerPopover];
    if (popover == nil || ![popover isShown] || [popover isDetached] || ![last isVisible])
        return nil;
    NSWindow *key = [NSApp keyWindow];
    if (key == nil || ![popover _isWindowInParentChain:key])
        return nil;
    return last;
}

+ (void)_edenDismissPopoversForEvent:(NSEvent *)event {
    NSEventType type = [event type];
    BOOL isMouseDown = (type == NSLeftMouseDown || type == NSRightMouseDown ||
                        type == NSOtherMouseDown);
    BOOL isEscape = NO;
    if (type == NSKeyDown) {
        NSString *chars = [event charactersIgnoringModifiers];
        if ([chars length] == 0)
            chars = [event characters];
        if ([chars length] > 0 && [chars characterAtIndex:0] == 0x1b)
            isEscape = YES;
    }
    if (!isMouseDown && !isEscape)
        return;

    NSWindow *target = isMouseDown ? [event window] : nil;
    NSArray *windows = [NSArray arrayWithArray:[NSApp windows]];
    for (NSWindow *window in windows) {
        if (![window isKindOfClass:[_EdenPopoverWindow class]])
            continue;
        NSPopover *popover = [(id)window _ownerPopover];
        if (popover == nil || ![popover isShown] || [popover isDetached])
            continue;
        NSPopoverBehavior behavior = [popover behavior];
        if (behavior != NSPopoverBehaviorTransient &&
            behavior != NSPopoverBehaviorSemitransient)
            continue;
        if (isEscape) {
            [popover performClose:nil];
            continue;
        }
        if ([popover _isEventInsidePopoverWindow:target])
            continue;
        if ([popover _isMenuLikeWindow:target])
            continue;
        if (behavior == NSPopoverBehaviorTransient) {
            [popover performClose:nil];
        } else {
            NSWindow *anchor = [popover _anchorWindow];
            if (anchor != nil && [popover _isWindow:target inSheetChainOf:anchor])
                [popover performClose:nil];
        }
    }
}

@end

static const void *kEdenShouldHideAnchorKey = &kEdenShouldHideAnchorKey;

@implementation NSPopover (EdenFirefoxGroupC)

- (BOOL)shouldHideAnchor {
    NSNumber *v = objc_getAssociatedObject(self, kEdenShouldHideAnchorKey);
    return v != nil ? [v boolValue] : NO;
}

- (void)setShouldHideAnchor:(BOOL)hide {
    objc_setAssociatedObject(self, kEdenShouldHideAnchorKey, @(hide), OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    if (_popoverWindow != nil) {
        [[_popoverWindow contentView] setNeedsDisplay:YES];
    }
}

@end

