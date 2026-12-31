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
