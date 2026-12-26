/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSWindow+ContentLayoutRect.m -- contentLayoutRect and full-size-content frame geometry. */
#import <AppKit/NSWindow.h>
#import <AppKit/NSWindow-Private.h>
#import <AppKit/NSToolbar.h>
#import <AppKit/NSView.h>
#import <Foundation/NSValue.h>
#import <CoreGraphics/CGWindow.h>

@interface NSToolbar (EdenContentLayoutRectPrivate)
- (NSView *)_view;
- (CGFloat)visibleHeight;
- (void)layoutFrameSizeWithWidth:(CGFloat)width;
@end

extern void CGNativeBorderFrameWidthsForStyle(unsigned styleMask, CGFloat *top, CGFloat *left,
                                              CGFloat *bottom, CGFloat *right);

static BOOL EdenContentLayoutUsesFullFrame(NSUInteger styleMask) {
    return (styleMask & (NSWindowStyleMaskFullSizeContentView | NSWindowStyleMaskFullScreen)) != 0;
}

@implementation NSWindow (EdenContentLayoutRect)

+ (NSRect)frameRectForContentRect:(NSRect)contentRect styleMask:(unsigned)styleMask {
    if (EdenContentLayoutUsesFullFrame(styleMask)) {
        return contentRect;
    }
    return CGOutsetRectForNativeWindowBorder(contentRect, styleMask);
}

+ (NSRect)contentRectForFrameRect:(NSRect)frameRect styleMask:(unsigned)styleMask {
    if (EdenContentLayoutUsesFullFrame(styleMask)) {
        return frameRect;
    }
    return CGInsetRectForNativeWindowBorder(frameRect, styleMask);
}

- (NSRect)frameRectForContentRect:(NSRect)contentRect {
    unsigned styleMask = [self styleMask];
    NSRect result = EdenContentLayoutUsesFullFrame(styleMask)
                        ? contentRect
                        : CGOutsetRectForNativeWindowBorder(contentRect, styleMask);
    if (!EdenContentLayoutUsesFullFrame(styleMask) && _toolbar != nil &&
        [_toolbar _view] != nil && ![[_toolbar _view] isHidden]) {
        result.size.height += [[_toolbar _view] frame].size.height;
    }
    return result;
}

- (NSRect)contentRectForFrameRect:(NSRect)frameRect {
    unsigned styleMask = [self styleMask];
    NSRect result = EdenContentLayoutUsesFullFrame(styleMask)
                        ? frameRect
                        : CGInsetRectForNativeWindowBorder(frameRect, styleMask);
    if (!EdenContentLayoutUsesFullFrame(styleMask) && _toolbar != nil &&
        [_toolbar _view] != nil && ![[_toolbar _view] isHidden]) {
        result.size.height -= [[_toolbar _view] frame].size.height;
    }
    return result;
}

- (NSRect)contentLayoutRect {
    unsigned styleMask = [self styleMask];
    CGFloat top = 0.0, left = 0.0, bottom = 0.0, right = 0.0;
    CGNativeBorderFrameWidthsForStyle(styleMask, &top, &left, &bottom, &right);
    (void)left;
    (void)bottom;
    (void)right;

    CGFloat toolbarHeight = 0.0;
    if (_toolbar != nil && [_toolbar isVisible]) {
        NSView *toolbarView = [_toolbar _view];
        if (toolbarView != nil && ![toolbarView isHidden]) {
            toolbarHeight = [toolbarView frame].size.height;
        }
    }

    CGFloat inset;
    if (EdenContentLayoutUsesFullFrame(styleMask)) {
        inset = toolbarHeight > top ? toolbarHeight : top;
    } else {
        inset = top + toolbarHeight;
    }
    CGFloat height = _frame.size.height - inset;
    if (height < 0.0) {
        height = 0.0;
    }
    return NSMakeRect(0.0, 0.0, _frame.size.width, height);
}

- (id)valueForKey:(NSString *)key {
    if ([key isEqualToString:@"contentLayoutRect"]) {
        return [NSValue valueWithRect:[self contentLayoutRect]];
    }
    return [super valueForKey:key];
}

- (void)_toolbarSizeDidChangeFromOldHeight:(CGFloat)oldHeight {
    NSView *toolbarView = [_toolbar _view];
    NSUInteger mask = [[self contentView] autoresizingMask];
    NSRect frame = [self frame];
    BOOL fullSizeContent = EdenContentLayoutUsesFullFrame([self styleMask]);

    [_toolbar layoutFrameSizeWithWidth:NSWidth([[self _backgroundView] bounds])];
    CGFloat newHeight = (_toolbar == nil) ? 0.0 : [_toolbar visibleHeight];
    CGFloat contentHeightDelta = newHeight - oldHeight;

    if (!fullSizeContent) {
        frame.size.height += contentHeightDelta;
        frame.origin.y -= contentHeightDelta;
    }

    NSPoint toolbarOrigin;
    NSRect backgroundBounds = [self _backgroundView].bounds;
    toolbarOrigin.x = backgroundBounds.origin.x;
    toolbarOrigin.y = NSMaxY([[self contentView] frame]) -
                     (fullSizeContent ? newHeight : contentHeightDelta);
    [toolbarView setFrameOrigin:toolbarOrigin];

    if (!fullSizeContent) {
        [[self contentView] setAutoresizingMask:NSViewNotSizable];
        [self setFrame:frame display:NO animate:NO];
        [[self contentView] setAutoresizingMask:mask];
    }
}

@end
