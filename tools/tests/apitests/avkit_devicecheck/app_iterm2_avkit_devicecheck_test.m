/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity test for APP-ITERM2-AVKIT-DEVICECHECK-1:
 * Verifies AVKit (AVPlayerView subclass of NSView, defaults, round-trip
 * properties, trimming/chapter/PiP selectors) and DeviceCheck (DCErrorDomain,
 * DCError codes, DCAppAttestService, DCDevice, privacy-first unsupported
 * callbacks) against host macOS. */

#import <AVFoundation/AVFoundation.h>
#import <AVKit/AVKit.h>
#import <AppKit/AppKit.h>
#import <DeviceCheck/DeviceCheck.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", name, cond ? 1 : 0);
}

static int double_eq(double a, double b) {
    return fabs(a - b) < 1e-5;
}

static int rect_eq(NSRect a, NSRect b) {
    return double_eq((double)a.origin.x, (double)b.origin.x) &&
           double_eq((double)a.origin.y, (double)b.origin.y) &&
           double_eq((double)a.size.width, (double)b.size.width) &&
           double_eq((double)a.size.height, (double)b.size.height);
}

@interface TestAVPlayerViewDelegate : NSObject <AVPlayerViewDelegate>
@end

@implementation TestAVPlayerViewDelegate
@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. AVKit classes & enums */
        check_bool("avkit_class_playerview",
                   NSClassFromString(@"AVPlayerView") == [AVPlayerView class]);
        check_bool("avkit_enum_controls_style",
                   AVPlayerViewControlsStyleNone == 0 && AVPlayerViewControlsStyleInline == 1 &&
                       AVPlayerViewControlsStyleFloating == 2 &&
                       AVPlayerViewControlsStyleMinimal == 3 &&
                       AVPlayerViewControlsStyleDefault == AVPlayerViewControlsStyleInline);
        check_bool("avkit_enum_trim_result",
                   AVPlayerViewTrimOKButton == 0 && AVPlayerViewTrimCancelButton == 1);

        /* 2. AVPlayerView defaults */
        AVPlayerView *pv = [[AVPlayerView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 320.0, 240.0)];
        check_bool("avkit_is_nsview", pv != nil && [pv isKindOfClass:[NSView class]]);
        check_bool("avkit_default_player_and_style",
                   pv.player == nil && pv.controlsStyle == AVPlayerViewControlsStyleInline);
        check_bool("avkit_default_gravity",
                   pv.videoGravity != nil &&
                       [pv.videoGravity isEqualToString:AVLayerVideoGravityResizeAspect]);
        check_bool("avkit_default_display_state", pv.isReadyForDisplay == NO &&
                                                      rect_eq(pv.videoBounds, NSZeroRect) &&
                                                      pv.contentOverlayView != nil);
        check_bool("avkit_default_flags",
                   pv.updatesNowPlayingInfoCenter == YES && pv.delegate == nil &&
                       pv.showsFrameSteppingButtons == NO && pv.showsSharingServiceButton == NO &&
                       pv.showsFullScreenToggleButton == NO && pv.showsTimecodes == NO &&
                       pv.canBeginTrimming == NO && pv.allowsPictureInPicturePlayback == NO &&
                       pv.allowsMagnification == NO && double_eq((double)pv.magnification, 1.0));

        /* 3. AVPlayerView round-trip setters & player attachment */
        AVPlayer *player = [[AVPlayer alloc] init];
        TestAVPlayerViewDelegate *del = [[TestAVPlayerViewDelegate alloc] init];
        pv.player = player;
        pv.controlsStyle = AVPlayerViewControlsStyleFloating;
        pv.videoGravity = AVLayerVideoGravityResizeAspectFill;
        pv.updatesNowPlayingInfoCenter = NO;
        pv.delegate = del;
        pv.showsFrameSteppingButtons = YES;
        pv.showsSharingServiceButton = YES;
        pv.showsFullScreenToggleButton = YES;
        pv.showsTimecodes = YES;
        pv.allowsPictureInPicturePlayback = YES;
        pv.allowsMagnification = YES;
        pv.magnification = 2.5;
        check_bool("avkit_roundtrip_core",
                   pv.player == player && pv.controlsStyle == AVPlayerViewControlsStyleFloating &&
                       [pv.videoGravity isEqualToString:AVLayerVideoGravityResizeAspectFill] &&
                       pv.updatesNowPlayingInfoCenter == NO && pv.delegate == del);
        check_bool("avkit_roundtrip_flags",
                   pv.showsFrameSteppingButtons == YES && pv.showsSharingServiceButton == YES &&
                       pv.showsFullScreenToggleButton == YES && pv.showsTimecodes == YES &&
                       pv.allowsPictureInPicturePlayback == YES &&
                       double_eq((double)pv.magnification, 2.5));

        pv.player = nil;
        check_bool("avkit_clear_player", pv.player == nil);
        check_bool("avkit_selectors",
                   [pv respondsToSelector:@selector(beginTrimmingWithCompletionHandler:)] &&
                       [pv respondsToSelector:@selector(flashChapterNumber:chapterTitle:)] &&
                       [pv respondsToSelector:@selector(setMagnification:centeredAtPoint:)]);

        /* 4. DeviceCheck classes, error domain, and codes */
        check_bool("dc_classes",
                   NSClassFromString(@"DCAppAttestService") == [DCAppAttestService class] &&
                       NSClassFromString(@"DCDevice") == [DCDevice class]);
        check_bool("dc_error_domain",
                   [DCErrorDomain isEqualToString:@"com.apple.devicecheck.error"]);
        check_bool("dc_error_codes", DCErrorUnknownSystemFailure == 0 &&
                                         DCErrorFeatureUnsupported == 1 &&
                                         DCErrorInvalidInput == 2 && DCErrorInvalidKey == 3 &&
                                         DCErrorServerUnavailable == 4);

        /* 5. DCAppAttestService & DCDevice singletons and privacy-first unsupported behavior */
        DCAppAttestService *svc = [DCAppAttestService sharedService];
        DCDevice *dev = [DCDevice currentDevice];
        check_bool("dc_singletons", svc != nil && svc == [DCAppAttestService sharedService] &&
                                        dev != nil && dev == [DCDevice currentDevice]);
        check_bool("dc_unsupported_on_mac", svc.isSupported == NO && dev.isSupported == NO);

        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block BOOL genCbCalled = NO;
        __block BOOL genCbOk = NO;
        [svc generateKeyWithCompletionHandler:^(NSString *keyId, NSError *err) {
            genCbCalled = YES;
            genCbOk = (keyId == nil && err != nil && [err.domain isEqualToString:DCErrorDomain]);
            dispatch_semaphore_signal(sem);
        }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        check_bool("dc_generate_key_error_domain", genCbCalled && genCbOk);

        NSData *hash = [@"01234567890123456789012345678901" dataUsingEncoding:NSUTF8StringEncoding];
        __block BOOL attestCbCalled = NO;
        __block BOOL attestCbOk = NO;
        [svc attestKey:@"test-key"
               clientDataHash:hash
            completionHandler:^(NSData *attObj, NSError *err) {
                attestCbCalled = YES;
                attestCbOk =
                    (attObj == nil && err != nil && [err.domain isEqualToString:DCErrorDomain]);
                dispatch_semaphore_signal(sem);
            }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        check_bool("dc_attest_key_error_domain", attestCbCalled && attestCbOk);

        __block BOOL assertCbCalled = NO;
        __block BOOL assertCbOk = NO;
        [svc generateAssertion:@"test-key"
                clientDataHash:hash
             completionHandler:^(NSData *assertObj, NSError *err) {
                 assertCbCalled = YES;
                 assertCbOk =
                     (assertObj == nil && err != nil && [err.domain isEqualToString:DCErrorDomain]);
                 dispatch_semaphore_signal(sem);
             }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        check_bool("dc_generate_assertion_error_domain", assertCbCalled && assertCbOk);

        __block BOOL tokCbCalled = NO;
        __block BOOL tokCbOk = NO;
        [dev generateTokenWithCompletionHandler:^(NSData *tok, NSError *err) {
            tokCbCalled = YES;
            tokCbOk = (tok == nil && err != nil && [err.domain isEqualToString:DCErrorDomain]);
            dispatch_semaphore_signal(sem);
        }];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        check_bool("dc_generate_token_error_domain", tokCbCalled && tokCbOk);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-ITERM2-AVKIT-DEVICECHECK-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
