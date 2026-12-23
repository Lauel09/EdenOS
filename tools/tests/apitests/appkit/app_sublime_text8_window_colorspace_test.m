/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>

static int gFails = 0;

static void check_int(const char *name, long long got, long long want) {
    printf("CHECK %s %lld\n", name, got);
    if (got != want) {
        printf("FAIL: %s got=%lld want=%lld\n", name, got, want);
        gFails++;
    }
}

@interface ProfileObserver : NSObject {
  @public
    int count;
}
- (void)onProfileChange:(NSNotification *)note;
@end

@implementation ProfileObserver
- (void)onProfileChange:(NSNotification *)note {
    (void)note;
    count++;
}
@end

static int verify_cg_image_with_cs(CGColorSpaceRef cgCS) {
    if (cgCS == NULL)
        return 0;
    unsigned char pixels[4 * 4 * 4] = {0};
    CGContextRef bmp = CGBitmapContextCreate(pixels, 4, 4, 8, 16, cgCS,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    if (bmp == NULL)
        return 0;
    CGImageRef bmpImg = CGBitmapContextCreateImage(bmp);
    CGContextRelease(bmp);
    if (bmpImg == NULL)
        return 0;
    CGImageRelease(bmpImg);

    CGDataProviderRef provider = CGDataProviderCreateWithData(NULL, pixels, sizeof(pixels), NULL);
    if (provider == NULL)
        return 0;
    CGImageRef rawImg =
        CGImageCreate(4, 4, 8, 32, 16, cgCS, (CGBitmapInfo)kCGImageAlphaPremultipliedLast, provider,
                      NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(provider);
    if (rawImg == NULL)
        return 0;
    CGImageRelease(rawImg);
    return 1;
}

int main(void) {
    NSAutoreleasePool *outer = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    /* 1. Selector & notification symbol availability */
    check_int("responds_colorSpace",
              [[NSWindow class] instancesRespondToSelector:@selector(colorSpace)] ? 1 : 0, 1);
    check_int("responds_setColorSpace",
              [[NSWindow class] instancesRespondToSelector:@selector(setColorSpace:)] ? 1 : 0, 1);
    check_int("notif_const_nonnull", (NSWindowDidChangeScreenProfileNotification != nil) ? 1 : 0,
              1);

    /* 2. NSScreen mainScreen colorSpace & CoreGraphics usability (when a screen exists) */
    NSScreen *mainScreen = [NSScreen mainScreen];
    if (mainScreen != nil) {
        NSColorSpace *screenCS = [mainScreen colorSpace];
        CGColorSpaceRef screenCG = [screenCS CGColorSpace];
        check_int("screen_cs_nonnull", (screenCS != nil) ? 1 : 0, 1);
        check_int("screen_cg_nonnull", (screenCG != NULL) ? 1 : 0, 1);
        check_int("screen_cs_model_rgb",
                  ([screenCS colorSpaceModel] == NSColorSpaceModelRGB) ? 1 : 0, 1);
        check_int("screen_cs_components", (long long)[screenCS numberOfColorComponents], 3);
        check_int("screen_cg_bitmap_and_image", verify_cg_image_with_cs(screenCG), 1);
    } else {
        /* Headless macOS shell without attached display: verify fallback sRGB works */
        NSColorSpace *fallbackCS = [NSColorSpace sRGBColorSpace];
        CGColorSpaceRef fallbackCG = [fallbackCS CGColorSpace];
        check_int("screen_cs_nonnull", (fallbackCS != nil) ? 1 : 0, 1);
        check_int("screen_cg_nonnull", (fallbackCG != NULL) ? 1 : 0, 1);
        check_int("screen_cs_model_rgb",
                  ([fallbackCS colorSpaceModel] == NSColorSpaceModelRGB) ? 1 : 0, 1);
        check_int("screen_cs_components", (long long)[fallbackCS numberOfColorComponents], 3);
        check_int("screen_cg_bitmap_and_image", verify_cg_image_with_cs(fallbackCG), 1);
    }

    /* 3. Default [window colorSpace] on newly created NSWindow */
    NSWindow *win = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(100, 100, 320, 240)
                  styleMask:(NSTitledWindowMask | NSClosableWindowMask | NSResizableWindowMask)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    [win setReleasedWhenClosed:NO];

    ProfileObserver *obs = [[ProfileObserver alloc] init];
    [[NSNotificationCenter defaultCenter] addObserver:obs
                                             selector:@selector(onProfileChange:)
                                                 name:NSWindowDidChangeScreenProfileNotification
                                               object:win];

    NSColorSpace *defaultCS = [win colorSpace];
    check_int("default_cs_nonnull", (defaultCS != nil) ? 1 : 0, 1);
    CGColorSpaceRef defaultCG = [defaultCS CGColorSpace];
    check_int("default_cg_nonnull", (defaultCG != NULL) ? 1 : 0, 1);
    check_int("default_cs_model_rgb", ([defaultCS colorSpaceModel] == NSColorSpaceModelRGB) ? 1 : 0,
              1);
    check_int("default_cs_components", (long long)[defaultCS numberOfColorComponents], 3);
    check_int("default_cg_bitmap_and_image", verify_cg_image_with_cs(defaultCG), 1);

    /* 4. setColorSpace: round-trips */
    NSColorSpace *srgb = [NSColorSpace sRGBColorSpace];
    [win setColorSpace:srgb];
    NSColorSpace *gotSRGB = [win colorSpace];
    check_int("set_srgb_nonnull", (gotSRGB != nil) ? 1 : 0, 1);
    check_int("set_srgb_equal", [gotSRGB isEqual:srgb] ? 1 : 0, 1);
    check_int("set_srgb_cg_nonnull", ([gotSRGB CGColorSpace] != NULL) ? 1 : 0, 1);

    NSColorSpace *p3 = [NSColorSpace displayP3ColorSpace];
    [win setColorSpace:p3];
    NSColorSpace *gotP3 = [win colorSpace];
    check_int("set_p3_nonnull", (gotP3 != nil) ? 1 : 0, 1);
    check_int("set_p3_equal", [gotP3 isEqual:p3] ? 1 : 0, 1);
    check_int("set_p3_cg_nonnull", ([gotP3 CGColorSpace] != NULL) ? 1 : 0, 1);

    NSColorSpace *genRGB = [NSColorSpace genericRGBColorSpace];
    [win setColorSpace:genRGB];
    NSColorSpace *gotGenRGB = [win colorSpace];
    check_int("set_genrgb_nonnull", (gotGenRGB != nil) ? 1 : 0, 1);
    check_int("set_genrgb_equal", [gotGenRGB isEqual:genRGB] ? 1 : 0, 1);
    check_int("set_genrgb_cg_nonnull", ([gotGenRGB CGColorSpace] != NULL) ? 1 : 0, 1);

    /* 5. setColorSpace:nil resets to non-nil default */
    [win setColorSpace:nil];
    NSColorSpace *resetCS = [win colorSpace];
    check_int("reset_nil_nonnull", (resetCS != nil) ? 1 : 0, 1);
    check_int("reset_nil_cg_nonnull", ([resetCS CGColorSpace] != NULL) ? 1 : 0, 1);
    check_int("reset_nil_model_rgb", ([resetCS colorSpaceModel] == NSColorSpaceModelRGB) ? 1 : 0,
              1);
    check_int("reset_nil_components", (long long)[resetCS numberOfColorComponents], 3);
    check_int("reset_cg_bitmap_and_image", verify_cg_image_with_cs([resetCS CGColorSpace]), 1);

    /* Host macOS does not post NSWindowDidChangeScreenProfileNotification on setColorSpace: */
    check_int("profile_notif_on_set", (long long)obs->count, 0);

    [[NSNotificationCenter defaultCenter] removeObserver:obs];
    [obs release];

    /* 6. Retain/release safety with freshly allocated custom NSColorSpace across dealloc */
    {
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        NSWindow *tempWin = [[NSWindow alloc] initWithContentRect:NSMakeRect(20, 20, 160, 120)
                                                        styleMask:NSTitledWindowMask
                                                          backing:NSBackingStoreBuffered
                                                            defer:NO];
        [tempWin setReleasedWhenClosed:NO];
        CGColorSpaceRef devRGB = CGColorSpaceCreateDeviceRGB();
        NSColorSpace *customCS = [[NSColorSpace alloc] initWithCGColorSpace:devRGB];
        CGColorSpaceRelease(devRGB);

        [tempWin setColorSpace:customCS];
        [customCS release];

        NSColorSpace *afterRelease = [tempWin colorSpace];
        check_int("retained_after_caller_release",
                  (afterRelease != nil && [afterRelease CGColorSpace] != NULL) ? 1 : 0, 1);

        [tempWin close];
        [tempWin release];
        [pool drain];
        check_int("dealloc_clean", 1, 1);
    }

    [win close];
    [win release];

    printf("FAILS=%d\n", gFails);
    printf("APP-SUBLIME-TEXT-8-PROBE-DONE\n");
    fflush(stdout);

    [outer drain];
    return gFails ? 1 : 0;
}
