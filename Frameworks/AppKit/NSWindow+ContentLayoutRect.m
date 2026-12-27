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

@end
