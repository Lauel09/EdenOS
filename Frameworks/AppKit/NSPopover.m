/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSPopover.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSBezierPath.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSView.h>
#import <AppKit/NSViewController.h>
#import <AppKit/NSWindow.h>
#import <Foundation/NSNotification.h>

@interface NSAppearance : NSObject
+ (NSAppearance *)_systemAppearance;
- (NSString *)name;
@end

@interface NSWindow (EdenAppearance)
- (NSAppearance *)appearance;
- (void)setAppearance:(NSAppearance *)appearance;
- (NSAppearance *)effectiveAppearance;
@end

NSString *const NSPopoverCloseReasonKey = @"NSPopoverCloseReasonKey";
NSString *const NSPopoverCloseReasonStandard = @"NSPopoverCloseReasonStandard";
NSString *const NSPopoverCloseReasonDetachToWindow = @"NSPopoverCloseReasonDetachToWindow";

NSString *const NSPopoverWillShowNotification = @"NSPopoverWillShowNotification";
NSString *const NSPopoverDidShowNotification = @"NSPopoverDidShowNotification";
NSString *const NSPopoverWillCloseNotification = @"NSPopoverWillCloseNotification";
NSString *const NSPopoverDidCloseNotification = @"NSPopoverDidCloseNotification";

/* Modern macOS rounded popover container view with Light/Dark semantic tokens. */
@interface _EdenPopoverContainerView : NSView
@end

@implementation _EdenPopoverContainerView

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect bounds = [self bounds];
    NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(bounds, 0.5, 0.5)
                                                        xRadius:10.0
                                                        yRadius:10.0];
    [[NSColor controlBackgroundColor] setFill];
    [path fill];

    [[NSColor separatorColor] setStroke];
    [path setLineWidth:1.0];
    [path stroke];

    /* Subtle inner highlight rim for crisp macOS popover depth */
    NSBezierPath *inner = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(bounds, 1.5, 1.5)
                                                         xRadius:9.0
                                                         yRadius:9.0];
    [[NSColor colorWithCalibratedWhite:1.0 alpha:0.12] setStroke];
    [inner setLineWidth:1.0];
    [inner stroke];
}

@end

@implementation NSPopover

- (id)init {
    self = [super init];
    if (self) {
        _behavior = NSPopoverBehaviorApplicationDefined;
        _animates = YES;
        _shown = NO;
        _detached = NO;
        _contentSize = NSZeroSize;
        _positioningRect = NSZeroRect;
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

- (void)dealloc {
    if (_popoverWindow != nil) {
        [_popoverWindow orderOut:nil];
        [_popoverWindow release];
        _popoverWindow = nil;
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
    if (_popoverWindow != nil && _shown) {
        NSRect f = [_popoverWindow frame];
        f.size = size;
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

- (void)showRelativeToRect:(NSRect)positioningRect
                    ofView:(NSView *)positioningView
             preferredEdge:(NSRectEdge)preferredEdge {
    _positioningRect = positioningRect;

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

    NSRect popFrame = NSMakeRect(0, 0, size.width, size.height);
    const CGFloat gap = 6.0;
    switch (preferredEdge) {
        case NSMinXEdge:
            popFrame.origin.x = NSMinX(anchorScreenRect) - size.width - gap;
            popFrame.origin.y = NSMidY(anchorScreenRect) - size.height * 0.5;
            break;
        case NSMaxXEdge:
            popFrame.origin.x = NSMaxX(anchorScreenRect) + gap;
            popFrame.origin.y = NSMidY(anchorScreenRect) - size.height * 0.5;
            break;
        case NSMinYEdge:
            popFrame.origin.x = NSMidX(anchorScreenRect) - size.width * 0.5;
            popFrame.origin.y = NSMinY(anchorScreenRect) - size.height - gap;
            break;
        case NSMaxYEdge:
        default:
            popFrame.origin.x = NSMidX(anchorScreenRect) - size.width * 0.5;
            popFrame.origin.y = NSMaxY(anchorScreenRect) + gap;
            break;
    }

    NSNotification *willShow = [NSNotification notificationWithName:NSPopoverWillShowNotification object:self];
    if ([_delegate respondsToSelector:@selector(popoverWillShow:)])
        [_delegate popoverWillShow:willShow];
    [[NSNotificationCenter defaultCenter] postNotification:willShow];

    if (_popoverWindow == nil) {
        _popoverWindow = [[NSWindow alloc] initWithContentRect:popFrame
                                                     styleMask:NSBorderlessWindowMask
                                                       backing:NSBackingStoreBuffered
                                                         defer:NO];
        [_popoverWindow setOpaque:NO];
        [_popoverWindow setHasShadow:YES];
        [_popoverWindow setBackgroundColor:[NSColor clearColor]];
        [_popoverWindow setLevel:NSPopUpMenuWindowLevel];
    } else {
        [_popoverWindow setFrame:popFrame display:NO];
    }

    if (_appearance != nil)
        [_popoverWindow setAppearance:_appearance];

    _EdenPopoverContainerView *container = [[[_EdenPopoverContainerView alloc] initWithFrame:NSMakeRect(0, 0, size.width, size.height)] autorelease];
    if (_contentViewController != nil) {
        NSView *contentView = [_contentViewController view];
        if (contentView != nil) {
            [contentView setFrame:NSMakeRect(0, 0, size.width, size.height)];
            [container addSubview:contentView];
        }
    }
    [_popoverWindow setContentView:container];

    _shown = YES;
    if (parentWindow != nil) {
        [_popoverWindow orderFront:nil];
    }

    NSNotification *didShow = [NSNotification notificationWithName:NSPopoverDidShowNotification object:self];
    if ([_delegate respondsToSelector:@selector(popoverDidShow:)])
        [_delegate popoverDidShow:didShow];
    [[NSNotificationCenter defaultCenter] postNotification:didShow];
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
    if (!_shown)
        return;

    NSDictionary *info = [NSDictionary dictionaryWithObject:NSPopoverCloseReasonStandard
                                                     forKey:NSPopoverCloseReasonKey];
    NSNotification *willClose = [NSNotification notificationWithName:NSPopoverWillCloseNotification
                                                              object:self
                                                            userInfo:info];
    if ([_delegate respondsToSelector:@selector(popoverWillClose:)])
        [_delegate popoverWillClose:willClose];
    [[NSNotificationCenter defaultCenter] postNotification:willClose];

    _shown = NO;
    if (_popoverWindow != nil)
        [_popoverWindow orderOut:nil];

    NSNotification *didClose = [NSNotification notificationWithName:NSPopoverDidCloseNotification
                                                             object:self
                                                           userInfo:info];
    if ([_delegate respondsToSelector:@selector(popoverDidClose:)])
        [_delegate popoverDidClose:didClose];
    [[NSNotificationCenter defaultCenter] postNotification:didClose];
}

@end
