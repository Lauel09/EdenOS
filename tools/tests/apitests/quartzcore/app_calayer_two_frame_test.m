/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * app_calayer_two_frame_test.m -- CALayer redraw and on-screen display test.
 *
 * With --small-view, a small layer-backed subview inside a layer-backed
 * content view changes its drawn contents and must redraw only itself; the
 * host macOS run is the reference.  Otherwise creates a window whose content
 * view is backed by a CALayer subclass that publishes red (frame 1) and green
 * (frame 2) contents from -display.  Each frame is requested only through
 * -[CALayer setNeedsDisplayInRect:], the same path Sublime Text's OpenGLLayer
 * uses from its CVDisplayLink callback.  A host QMP driver verifies the
 * on-screen pixels; markers coordinate frames.
 */

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *kRedReady = "/tmp/calayer-two-frame-red.ready";
static const char *kGoGreen = "/tmp/calayer-two-frame-go-green";
static const char *kGreenReady = "/tmp/calayer-two-frame-green.ready";
static const char *kExit = "/tmp/calayer-two-frame-exit";

@interface TwoFrameLayer : CALayer {
    BOOL _green;
    int _displayCount;
}
@property (nonatomic) BOOL green;
@property (nonatomic) int displayCount;
@end

static void release_image_bytes(void *info, const void *data, size_t size) {
    (void)info;
    (void)size;
    free((void *)data);
}

@implementation TwoFrameLayer

@synthesize green = _green;
@synthesize displayCount = _displayCount;

- (void)display {
    _displayCount++;
    size_t w = (size_t)lround(self.bounds.size.width);
    size_t h = (size_t)lround(self.bounds.size.height);
    if (w < 1) {
        w = 1;
    }
    if (h < 1) {
        h = 1;
    }
    size_t rowBytes = w * 4;
    size_t total = rowBytes * h;
    uint8_t *pixels = (uint8_t *)malloc(total);
    if (pixels == NULL) {
        return;
    }
    uint8_t r = _green ? 0 : 255;
    uint8_t g = _green ? 255 : 0;
    for (size_t i = 0; i < w * h; i++) {
        pixels[i * 4 + 0] = r;
        pixels[i * 4 + 1] = g;
        pixels[i * 4 + 2] = 0;
        pixels[i * 4 + 3] = 255;
    }
    CGDataProviderRef provider =
        CGDataProviderCreateWithData(NULL, pixels, total, release_image_bytes);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGImageRef image = NULL;
    if (provider != NULL && cs != NULL) {
        image = CGImageCreate(w, h, 8, 32, rowBytes, cs,
                              kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, provider,
                              NULL, false, kCGRenderingIntentDefault);
    }
    if (cs != NULL) {
        CGColorSpaceRelease(cs);
    }
    if (provider != NULL) {
        CGDataProviderRelease(provider);
    }
    if (image != NULL) {
        [self setContents:(__bridge id)image];
        CGImageRelease(image);
    }
}

@end

static void write_marker(const char *path) {
    FILE *f = fopen(path, "w");
    if (f != NULL) {
        fputs("ready\n", f);
        fclose(f);
    }
}

static BOOL marker_exists(const char *path) {
    return access(path, F_OK) == 0;
}

@interface FrameController : NSObject {
    TwoFrameLayer *_layer;
    NSTimer *_timer;
    int _state;
}
- (instancetype)initWithLayer:(TwoFrameLayer *)layer;
- (void)tick:(NSTimer *)timer;
@end

@implementation FrameController

- (instancetype)initWithLayer:(TwoFrameLayer *)layer {
    self = [super init];
    if (self != nil) {
        _layer = layer;
        _state = 0;
    }
    return self;
}

- (void)tick:(NSTimer *)timer {
    (void)timer;
    if (_state == 0) {
        _layer.green = NO;
        [_layer setNeedsDisplayInRect:_layer.bounds];
        write_marker(kRedReady);
        _state = 1;
    } else if (_state == 1) {
        if (marker_exists(kGoGreen)) {
            _layer.green = YES;
            [_layer setNeedsDisplayInRect:_layer.bounds];
            write_marker(kGreenReady);
            _state = 2;
        }
    } else if (_state == 2) {
        if (marker_exists(kExit)) {
            printf("DISPLAY_COUNT=%d\n", _layer.displayCount);
            fflush(stdout);
            [_timer invalidate];
            [NSApp terminate:nil];
        }
    }
}

@end

static int gSmallViewContentDraws = 0;
static int gSmallViewSmallDraws = 0;
static int gSmallViewOtherDraws = 0;

@interface SmallViewRedrawProbe : NSView {
  @public
    int _probeRole;
    int _probeState;
}
@end

@implementation SmallViewRedrawProbe

- (void)drawRect:(NSRect)rect {
    if (_probeRole == 0) {
        gSmallViewContentDraws++;
        [[NSColor colorWithCalibratedRed:0.8 green:0.8 blue:0.8 alpha:1.0] setFill];
    } else if (_probeRole == 1) {
        gSmallViewSmallDraws++;
        if (_probeState == 0) {
            [[NSColor colorWithCalibratedRed:0.1 green:0.3 blue:0.9 alpha:1.0] setFill];
        } else {
            [[NSColor colorWithCalibratedRed:0.9 green:0.1 blue:0.2 alpha:1.0] setFill];
        }
    } else {
        gSmallViewOtherDraws++;
        [[NSColor colorWithCalibratedRed:0.2 green:0.7 blue:0.3 alpha:1.0] setFill];
    }
    NSRectFill(rect);
}

@end

static void pump_run_loop(NSTimeInterval seconds) {
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:seconds]];
}

static int run_small_view_redraw_test(void) {
    @autoreleasepool {
        gSmallViewContentDraws = 0;
        gSmallViewSmallDraws = 0;
        gSmallViewOtherDraws = 0;

        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        [app finishLaunching];

        NSRect contentRect = NSMakeRect(100.0, 100.0, 320.0, 240.0);
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:contentRect
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [win setTitle:@"CALayer Small View Redraw"];

        SmallViewRedrawProbe *content =
            [[SmallViewRedrawProbe alloc] initWithFrame:NSMakeRect(0.0, 0.0, 320.0, 240.0)];
        content->_probeRole = 0;
        [content setWantsLayer:YES];
        [win setContentView:content];

        SmallViewRedrawProbe *small =
            [[SmallViewRedrawProbe alloc] initWithFrame:NSMakeRect(40.0, 50.0, 80.0, 60.0)];
        small->_probeRole = 1;
        [small setWantsLayer:YES];
        [content addSubview:small];

        SmallViewRedrawProbe *other =
            [[SmallViewRedrawProbe alloc] initWithFrame:NSMakeRect(180.0, 50.0, 80.0, 60.0)];
        other->_probeRole = 2;
        [other setWantsLayer:YES];
        [content addSubview:other];

        [win makeKeyAndOrderFront:nil];
        pump_run_loop(0.4);
        [win displayIfNeeded];
        pump_run_loop(0.1);

        gSmallViewContentDraws = 0;
        gSmallViewSmallDraws = 0;
        gSmallViewOtherDraws = 0;

        small->_probeState = 1;
        [small.layer setNeedsDisplay];
        pump_run_loop(0.3);
        [win displayIfNeeded];
        pump_run_loop(0.1);

        int fails = 0;
        if (gSmallViewSmallDraws != 1) {
            fails++;
            fprintf(stderr, "FAIL small_view_small_draws: got=%d expected=1\n",
                    gSmallViewSmallDraws);
        }
        if (gSmallViewContentDraws != 0) {
            fails++;
            fprintf(stderr, "FAIL small_view_content_draws: got=%d expected=0\n",
                    gSmallViewContentDraws);
        }
        if (gSmallViewOtherDraws != 0) {
            fails++;
            fprintf(stderr, "FAIL small_view_other_draws: got=%d expected=0\n",
                    gSmallViewOtherDraws);
        }
        printf("CHECK small_view_small_draws: %d\n", gSmallViewSmallDraws);
        printf("CHECK small_view_content_draws: %d\n", gSmallViewContentDraws);
        printf("CHECK small_view_other_draws: %d\n", gSmallViewOtherDraws);
        printf("CHECKS=3\nFAILS=%d\nHB-APP-CALAYER-SMALL-VIEW-DONE\n", fails);
        fflush(stdout);
        [win close];
        [other release];
        [small release];
        [content release];
        [win release];
        return fails ? 1 : 0;
    }
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--small-view") == 0)
        return run_small_view_redraw_test();
    (void)argc;
    (void)argv;
    @autoreleasepool {
        unlink(kRedReady);
        unlink(kGoGreen);
        unlink(kGreenReady);
        unlink(kExit);

        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        [app finishLaunching];

        NSRect content = NSMakeRect(440.0, 250.0, 400.0, 300.0);
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:content
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [win setTitle:@"CALayer Two Frame"];
        NSView *view = [win contentView];
        TwoFrameLayer *layer = [[TwoFrameLayer alloc] init];
        layer.bounds = [view bounds];
        layer.position = CGPointMake(0.0, 0.0);
        layer.anchorPoint = CGPointMake(0.0, 0.0);
        [view setWantsLayer:YES];
        [view setLayer:layer];
        [win makeKeyAndOrderFront:nil];

        FrameController *controller = [[FrameController alloc] initWithLayer:layer];
        [NSTimer scheduledTimerWithTimeInterval:0.05
                                         target:controller
                                       selector:@selector(tick:)
                                       userInfo:nil
                                        repeats:YES];
        [app run];
    }
    return 0;
}
