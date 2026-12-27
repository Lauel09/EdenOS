/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Differential test for NSWindow windowTitlebarLayoutDirection and
 * NSView wantsUpdateLayer / updateLayer pixel rendering. */

#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int ok) {
    g_checks++;
    if (ok) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

@interface EdenTestDrawRectView : NSView
@property (nonatomic, assign) int drawRectCalls;
@property (nonatomic, assign) int updateLayerCalls;
@end

@implementation EdenTestDrawRectView
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    self.drawRectCalls++;
    [[NSColor blueColor] setFill];
    NSRectFill(self.bounds);
}
- (void)updateLayer {
    self.updateLayerCalls++;
}
@end

@interface EdenTestUpdateLayerView : NSView
@property (nonatomic, assign) int updateLayerCalls;
@property (nonatomic, assign) CGColorRef fillColor;
@end

@implementation EdenTestUpdateLayerView
- (void)updateLayer {
    self.updateLayerCalls++;
    if (self.fillColor != NULL && self.layer != nil) {
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        uint32_t px = 0xFF0000FFu; /* opaque red in RGBA/BGRA check below */
        CGContextRef ctx = CGBitmapContextCreate(
            NULL, 16, 16, 8, 16 * 4, cs,
            (CGBitmapInfo)(kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast));
        CGColorSpaceRelease(cs);
        if (ctx != NULL) {
            CGContextSetFillColorWithColor(ctx, self.fillColor);
            CGContextFillRect(ctx, CGRectMake(0, 0, 16, 16));
            CGImageRef img = CGBitmapContextCreateImage(ctx);
            if (img != NULL) {
                self.layer.contents = (id)img;
                CGImageRelease(img);
            }
            CGContextRelease(ctx);
        }
        (void)px;
    }
}
@end

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    NSWindow *win =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 64, 64)
                                    styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                                      backing:NSBackingStoreBuffered
                                        defer:NO];

    NSUserInterfaceLayoutDirection appDir = [NSApp userInterfaceLayoutDirection];
    NSUserInterfaceLayoutDirection tbDir = [win windowTitlebarLayoutDirection];
    check("window_responds_titlebar_layout_dir",
          [win respondsToSelector:@selector(windowTitlebarLayoutDirection)]);
    check("window_titlebar_layout_dir_matches_app", tbDir == appDir);

    NSView *plain = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 16, 16)];
    check("plain_view_wants_update_layer", [plain wantsUpdateLayer] == YES);

    EdenTestDrawRectView *drawView =
        [[EdenTestDrawRectView alloc] initWithFrame:NSMakeRect(0, 0, 16, 16)];
    check("draw_rect_view_wants_update_layer_no", [drawView wantsUpdateLayer] == NO);

    EdenTestUpdateLayerView *updView =
        [[EdenTestUpdateLayerView alloc] initWithFrame:NSMakeRect(0, 0, 16, 16)];
    check("update_layer_view_wants_update_layer_yes", [updView wantsUpdateLayer] == YES);

    /* Create a red CGColor for the updateLayer backing contents. */
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGFloat redComps[4] = {1.0, 0.0, 0.0, 1.0};
    CGColorRef red = CGColorCreate(cs, redComps);
    updView.fillColor = red;
    [updView setWantsLayer:YES];

    /* Display into an offscreen bitmap context and verify pixels. */
    uint8_t buf[16 * 16 * 4];
    memset(buf, 0, sizeof(buf));
    CGContextRef bctx = CGBitmapContextCreate(
        buf, 16, 16, 8, 16 * 4, cs,
        (CGBitmapInfo)(kCGBitmapByteOrder32Big | kCGImageAlphaPremultipliedLast));
    NSGraphicsContext *ngc = [NSGraphicsContext graphicsContextWithGraphicsPort:bctx flipped:NO];
    [updView displayRectIgnoringOpacity:NSMakeRect(0, 0, 16, 16) inContext:ngc];

    check("update_layer_called", updView.updateLayerCalls > 0);
    /* Center pixel should be red (R high, G low, B low, A high). */
    size_t idx = (8 * 16 + 8) * 4;
    check("update_layer_contents_pixel_red",
          buf[idx + 0] > 200 && buf[idx + 1] < 40 && buf[idx + 2] < 40 && buf[idx + 3] > 200);

    /* drawRect:-overriding layer-backed view should call drawRect:, not updateLayer. */
    [drawView setWantsLayer:YES];
    memset(buf, 0, sizeof(buf));
    [drawView displayRectIgnoringOpacity:NSMakeRect(0, 0, 16, 16) inContext:ngc];
    check("draw_rect_view_called_draw_rect", drawView.drawRectCalls > 0);
    check("draw_rect_view_skipped_update_layer", drawView.updateLayerCalls == 0);

    CGContextRelease(bctx);
    CGColorRelease(red);
    CGColorSpaceRelease(cs);
    [updView release];
    [drawView release];
    [plain release];
    [win release];

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-NSWINDOW-TITLEBAR-GROUP-A-PROBE-DONE\n");
    [pool release];
    return g_fails == 0 ? 0 : 1;
}
