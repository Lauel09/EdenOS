/* SPDX-License-Identifier: MPL-2.0
 * app_vlc_4_animator_test.m
 *
 * Differential host-vs-EdenOS parity probe for APP-VLC-4:
 *   1. NSWindow NSAnimatablePropertyContainer conformance:
 *      - conformsToProtocol:@protocol(NSAnimatablePropertyContainer)
 *      - -animator returns non-nil proxy != window, responds to setFrame:display:,
 *        setAlphaValue:, and updates window frame and alphaValue
 *      - -animations / -setAnimations: round-trip (default non-nil empty dict, copy semantics)
 *      - -animationForKey: returns custom animation when set and falls back to
 *        +defaultAnimationForKey:
 *   2. NSAnimationContext parity:
 *      - +currentContext non-nil outside and inside grouping
 *      - +beginGrouping / +endGrouping nesting, inheritance, and restoration
 *      - duration (default 0.25), allowsImplicitAnimation (default NO),
 *        timingFunction (default nil) getter/setter & nested isolation
 *      - per-thread context stack isolation
 *      - completionHandler invoked after endGrouping
 *      - +runAnimationGroup:completionHandler: and 1-arg +runAnimationGroup:
 */
#import <AppKit/AppKit.h>
#import <AppKit/NSAnimationContext.h>
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#include <math.h>
#import <objc/runtime.h>
#include <stdio.h>

static int g_fails = 0;

static void check_int(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) {
        printf("FAIL: %s got=%ld want=%ld\n", key, got, want);
        g_fails++;
    }
}

@interface ThreadCtxProbe : NSObject {
  @public
    int nonNil;
    int defaultDurOk;
    int customDurOk;
    int done;
}
@end

@implementation ThreadCtxProbe
- (void)runProbe:(id)unused {
    (void)unused;
    @autoreleasepool {
        NSAnimationContext *c = [NSAnimationContext currentContext];
        nonNil = (c != nil) ? 1 : 0;
        defaultDurOk = (fabs([c duration] - 0.25) < 0.001) ? 1 : 0;
        [NSAnimationContext beginGrouping];
        [[NSAnimationContext currentContext] setDuration:0.75];
        customDurOk = (fabs([[NSAnimationContext currentContext] duration] - 0.75) < 0.001) ? 1 : 0;
        [NSAnimationContext endGrouping];
        done = 1;
    }
}
@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. NSWindow NSAnimatablePropertyContainer */
        Protocol *animProto = objc_getProtocol("NSAnimatablePropertyContainer");
        check_int("win_conforms_animatable",
                  (animProto != NULL && [NSWindow conformsToProtocol:animProto]) ? 1 : 0, 1);

        NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 300, 200)
                                                    styleMask:NSWindowStyleMaskTitled
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        id anim = [win animator];
        check_int("win_animator_nonnil", (anim != nil) ? 1 : 0, 1);
        check_int("win_animator_is_proxy", (anim != win) ? 1 : 0, 1);
        check_int("win_animator_resp_setFrame",
                  [anim respondsToSelector:@selector(setFrame:display:)] ? 1 : 0, 1);
        check_int("win_animator_resp_setAlpha",
                  [anim respondsToSelector:@selector(setAlphaValue:)] ? 1 : 0, 1);

        NSDictionary *defAnims = [win animations];
        check_int("win_animations_default_nonnil", (defAnims != nil) ? 1 : 0, 1);
        check_int("win_animations_default_count", (long)[defAnims count], 0);

        check_int("win_defaultAnim_alpha",
                  ([NSWindow defaultAnimationForKey:@"alphaValue"] != nil) ? 1 : 0, 1);
        check_int("win_defaultAnim_frame",
                  ([NSWindow defaultAnimationForKey:@"frame"] != nil) ? 1 : 0, 1);
        check_int("win_defaultAnim_unknown",
                  ([NSWindow defaultAnimationForKey:@"nonexistentKey"] != nil) ? 1 : 0, 0);

        check_int("win_animForKey_alpha_fallback",
                  ([win animationForKey:@"alphaValue"] != nil) ? 1 : 0, 1);
        check_int("win_animForKey_frame_fallback", ([win animationForKey:@"frame"] != nil) ? 1 : 0,
                  1);
        check_int("win_animForKey_unknown_nil",
                  ([win animationForKey:@"nonexistentKey"] != nil) ? 1 : 0, 0);

        CABasicAnimation *customAnim = [CABasicAnimation animation];
        NSMutableDictionary *mutDict = [NSMutableDictionary dictionaryWithObject:customAnim
                                                                          forKey:@"alphaValue"];
        [win setAnimations:mutDict];
        [mutDict setObject:[CABasicAnimation animation] forKey:@"extraKey"];
        check_int("win_animations_count_copied", (long)[[win animations] count], 1);
        check_int("win_animForKey_custom_hit",
                  ([win animationForKey:@"alphaValue"] == customAnim) ? 1 : 0, 1);
        check_int("win_animForKey_frame_still_fallback",
                  ([win animationForKey:@"frame"] != nil) ? 1 : 0, 1);
        [win setAnimations:[NSDictionary dictionary]];
        check_int("win_animations_cleared", (long)[[win animations] count], 0);

        /* 2. NSAnimationContext grouping, defaults, nesting, timingFunction, completionHandler */
        NSAnimationContext *c0 = [NSAnimationContext currentContext];
        check_int("ctx_outside_nonnil", (c0 != nil) ? 1 : 0, 1);
        check_int("ctx_default_dur_250ms", (fabs([c0 duration] - 0.25) < 0.001) ? 1 : 0, 1);
        check_int("ctx_default_implicit_no", [c0 allowsImplicitAnimation] ? 1 : 0, 0);
        check_int("ctx_default_timing_nil", ([c0 timingFunction] == nil) ? 1 : 0, 1);

        [NSAnimationContext beginGrouping];
        NSAnimationContext *c1 = [NSAnimationContext currentContext];
        check_int("ctx_outer_nonnil", (c1 != nil) ? 1 : 0, 1);
        check_int("ctx_outer_same_facade", (c1 == c0) ? 1 : 0, 1);
        [c1 setDuration:0.5];
        [c1 setAllowsImplicitAnimation:YES];
        CAMediaTimingFunction *tfEaseIn =
            [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseIn];
        [c1 setTimingFunction:tfEaseIn];

        [NSAnimationContext beginGrouping];
        NSAnimationContext *c2 = [NSAnimationContext currentContext];
        check_int("ctx_inner_inherits_dur", (fabs([c2 duration] - 0.5) < 0.001) ? 1 : 0, 1);
        check_int("ctx_inner_inherits_implicit", [c2 allowsImplicitAnimation] ? 1 : 0, 1);
        check_int("ctx_inner_inherits_timing", ([c2 timingFunction] == tfEaseIn) ? 1 : 0, 1);

        [c2 setDuration:0.1];
        [c2 setAllowsImplicitAnimation:NO];
        CAMediaTimingFunction *tfLinear =
            [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionLinear];
        [c2 setTimingFunction:tfLinear];
        check_int("ctx_inner_set_dur", (fabs([c2 duration] - 0.1) < 0.001) ? 1 : 0, 1);
        check_int("ctx_inner_set_implicit", [c2 allowsImplicitAnimation] ? 1 : 0, 0);
        check_int("ctx_inner_set_timing", ([c2 timingFunction] == tfLinear) ? 1 : 0, 1);

        __block int innerDone = 0;
        [c2 setCompletionHandler:^{
            innerDone = 1;
        }];
        [NSAnimationContext endGrouping];

        /* Outer restored after inner endGrouping */
        check_int("ctx_outer_restored_dur",
                  (fabs([[NSAnimationContext currentContext] duration] - 0.5) < 0.001) ? 1 : 0, 1);
        check_int("ctx_outer_restored_implicit",
                  [[NSAnimationContext currentContext] allowsImplicitAnimation] ? 1 : 0, 1);
        check_int("ctx_outer_restored_timing",
                  ([[NSAnimationContext currentContext] timingFunction] == tfEaseIn) ? 1 : 0, 1);

        /* Per-thread isolation while main thread is inside outer grouping (duration=0.5) */
        ThreadCtxProbe *tp = [[ThreadCtxProbe alloc] init];
        [NSThread detachNewThreadSelector:@selector(runProbe:) toTarget:tp withObject:nil];
        for (int i = 0; i < 200 && !tp->done; i++) {
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.005]];
        }
        check_int("ctx_thread_done", tp->done, 1);
        check_int("ctx_thread_nonnil", tp->nonNil, 1);
        check_int("ctx_thread_default_dur", tp->defaultDurOk, 1);
        check_int("ctx_thread_custom_dur", tp->customDurOk, 1);
        check_int("ctx_main_unaffected_by_thread",
                  (fabs([[NSAnimationContext currentContext] duration] - 0.5) < 0.001) ? 1 : 0, 1);
        [tp release];

        [NSAnimationContext endGrouping];

        /* 3. +runAnimationGroup:completionHandler: & window animator mutations */
        __block int grpRan = 0;
        __block int grpDone = 0;
        [NSAnimationContext
            runAnimationGroup:^(NSAnimationContext *ctx) {
                grpRan = (ctx == [NSAnimationContext currentContext]) ? 1 : 0;
                [ctx setDuration:0.0];
                [[win animator] setAlphaValue:0.5];
                [[win animator] setFrame:NSMakeRect(120, 140, 400, 300) display:NO];
            }
            completionHandler:^{
                grpDone = 1;
            }];

        /* Pump run loop briefly so completion handlers fire */
        for (int i = 0; i < 40 && (!innerDone || !grpDone); i++) {
            [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
        check_int("ctx_inner_completion_fired", innerDone, 1);
        check_int("ctx_group_ran", grpRan, 1);
        check_int("ctx_group_completion_fired", grpDone, 1);
        check_int("win_animator_updated_alpha", (fabs([win alphaValue] - 0.5) < 0.01) ? 1 : 0, 1);
        NSRect f = [win frame];
        check_int("win_animator_updated_frame_size",
                  (fabs(f.size.width - 400.0) < 1.0 && fabs(f.size.height - 300.0) < 1.0) ? 1 : 0,
                  1);

        /* 4. 1-arg +runAnimationGroup: */
        __block int grp1Ran = 0;
        [NSAnimationContext runAnimationGroup:^(NSAnimationContext *ctx) {
            grp1Ran = (ctx != nil) ? 1 : 0;
            [ctx setDuration:0.0];
            [[win animator] setAlphaValue:1.0];
        }];
        check_int("ctx_group1_ran", grp1Ran, 1);
        check_int("win_animator_restored_alpha", (fabs([win alphaValue] - 1.0) < 0.01) ? 1 : 0, 1);

        [win release];
    }

    printf("FAILS=%d\n", g_fails);
    printf("APP-VLC-4-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
