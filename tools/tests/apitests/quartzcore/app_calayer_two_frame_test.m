/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * app_calayer_two_frame_test.m -- On-screen two-frame CALayer display test.
 *
 * Creates a window whose content view is backed by a CALayer subclass that
 * publishes red (frame 1) and green (frame 2) contents from -display.  Each
 * frame is requested only through -[CALayer setNeedsDisplayInRect:], the same
 * path Sublime Text's OpenGLLayer uses from its CVDisplayLink callback.
 * A host QMP driver verifies the on-screen pixels; markers coordinate frames.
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

int main(int argc, char **argv) {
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
