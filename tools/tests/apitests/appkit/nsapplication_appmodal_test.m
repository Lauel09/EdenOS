/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * nsapplication_appmodal_test.m -- Differential parity probe for APPKIT-NSAPPLICATION-APPMODAL:
 * Found by ticket APP-FIREFOX-9.
 *   - -[NSApplication _isRunningAppModal] selector presence & BOOL signature
 *   - Normal run loop state (NO), beginModalSessionForWindow:/endModalSession:
 *     (including nested sessions and stopModal before endModalSession:)
 *   - Active runModalForWindow: session (YES) and return via stopModal/abortModal (NO)
 *   - KVO-wrapped NSApplication instance parity
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <stdio.h>

static int gFails = 0;

static void checkInt(const char *name, long got, long expected) {
    printf("CHECK %s: %ld\n", name, got);
    if (got != expected) {
        printf("FAIL: %s got=%ld expected=%ld\n", name, got, expected);
        gFails++;
    }
}

@interface AppModalStopper : NSObject
@property (nonatomic, assign) BOOL useAbort;
@property (nonatomic, assign) BOOL observedAppModal;
@property (nonatomic, assign) BOOL observedModalWindowMatch;
@property (nonatomic, weak) NSWindow *expectedWindow;
@end

@implementation AppModalStopper

- (void)checkAndStop:(id)sender {
    (void)sender;
    NSApplication *app = [NSApplication sharedApplication];
    SEL sel = @selector(_isRunningAppModal);
    BOOL (*fn)(id, SEL) = (BOOL (*)(id, SEL))[app methodForSelector:sel];
    self.observedAppModal = fn(app, sel);
    self.observedModalWindowMatch = ([app modalWindow] == self.expectedWindow);
    if (self.useAbort) {
        [app abortModal];
    } else {
        [app stopModal];
    }
}

@end

@interface AppModalKVOObserver : NSObject
@end

@implementation AppModalKVOObserver

- (void)observeValueForKeyPath:(NSString *)keyPath
                      ofObject:(id)object
                        change:(NSDictionary *)change
                       context:(void *)context {
    (void)keyPath;
    (void)object;
    (void)change;
    (void)context;
}

@end

int main(void) {
    @autoreleasepool {
        setvbuf(stdout, NULL, _IONBF, 0);

        NSApplication *app = [NSApplication sharedApplication];
        SEL sel = @selector(_isRunningAppModal);

        BOOL resp = [app respondsToSelector:sel];
        Method m = class_getInstanceMethod([app class], sel);
        NSMethodSignature *sig = [app methodSignatureForSelector:sel];

        checkInt("app_nonnull", app != nil ? 1 : 0, 1);
        checkInt("responds_selector", resp ? 1 : 0, 1);
        checkInt("method_exists", m != NULL ? 1 : 0, 1);
        checkInt("sig_nonnull", sig != nil ? 1 : 0, 1);

        if (resp && m != NULL && sig != nil) {
            const char *retType = [sig methodReturnType];
            BOOL isBoolRet = (retType != NULL && (retType[0] == 'B' || retType[0] == 'c'));
            checkInt("sig_arg_count", (long)[sig numberOfArguments], 2);
            checkInt("sig_return_len", (long)[sig methodReturnLength], 1);
            checkInt("sig_return_is_bool", isBoolRet ? 1 : 0, 1);

            BOOL (*fn)(id, SEL) = (BOOL (*)(id, SEL))[app methodForSelector:sel];

            // 1. Normal run-loop state (no modal session)
            checkInt("normal_app_modal", fn(app, sel) ? 1 : 0, 0);
            checkInt("normal_modal_window", [app modalWindow] != nil ? 1 : 0, 0);

            NSWindow *w1 = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 200, 120)
                                                       styleMask:NSWindowStyleMaskTitled
                                                         backing:NSBackingStoreBuffered
                                                           defer:YES];
            NSWindow *w2 = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 180, 100)
                                                       styleMask:NSWindowStyleMaskTitled
                                                         backing:NSBackingStoreBuffered
                                                           defer:YES];

            // 2. beginModalSessionForWindow: / nested session / stopModal / endModalSession:
            NSModalSession s1 = [app beginModalSessionForWindow:w1];
            checkInt("session1_app_modal", fn(app, sel) ? 1 : 0, 1);
            checkInt("session1_modal_window", [app modalWindow] == w1 ? 1 : 0, 1);

            NSModalSession s2 = [app beginModalSessionForWindow:w2];
            checkInt("session2_app_modal", fn(app, sel) ? 1 : 0, 1);
            checkInt("session2_modal_window", [app modalWindow] == w2 ? 1 : 0, 1);

            [app stopModal];
            checkInt("after_stop_before_end_app_modal", fn(app, sel) ? 1 : 0, 1);
            checkInt("after_stop_before_end_modal_window", [app modalWindow] == w2 ? 1 : 0, 1);

            [app endModalSession:s2];
            checkInt("after_end_s2_app_modal", fn(app, sel) ? 1 : 0, 1);
            checkInt("after_end_s2_modal_window", [app modalWindow] == w1 ? 1 : 0, 1);

            [app endModalSession:s1];
            checkInt("after_end_s1_app_modal", fn(app, sel) ? 1 : 0, 0);
            checkInt("after_end_s1_modal_window", [app modalWindow] == nil ? 1 : 0, 1);

            // 3. runModalForWindow: exited via stopModal
            AppModalStopper *stopper = [[AppModalStopper alloc] init];
            stopper.useAbort = NO;
            stopper.expectedWindow = w1;
            [stopper performSelector:@selector(checkAndStop:)
                          withObject:nil
                          afterDelay:0.05
                             inModes:@[ NSModalPanelRunLoopMode, NSRunLoopCommonModes ]];
            [app runModalForWindow:w1];
            checkInt("runmodal_inside_app_modal", stopper.observedAppModal ? 1 : 0, 1);
            checkInt("runmodal_inside_modal_window", stopper.observedModalWindowMatch ? 1 : 0, 1);
            checkInt("runmodal_after_app_modal", fn(app, sel) ? 1 : 0, 0);
            checkInt("runmodal_after_modal_window", [app modalWindow] != nil ? 1 : 0, 0);

            // 4. runModalForWindow: exited via abortModal
            AppModalStopper *aborter = [[AppModalStopper alloc] init];
            aborter.useAbort = YES;
            aborter.expectedWindow = w1;
            [aborter performSelector:@selector(checkAndStop:)
                          withObject:nil
                          afterDelay:0.05
                             inModes:@[ NSModalPanelRunLoopMode, NSRunLoopCommonModes ]];
            [app runModalForWindow:w1];
            checkInt("abortmodal_inside_app_modal", aborter.observedAppModal ? 1 : 0, 1);
            checkInt("abortmodal_after_app_modal", fn(app, sel) ? 1 : 0, 0);

            // 5. KVO-observed NSApplication (mirrors KVONotifying_GeckoNSApplication)
            AppModalKVOObserver *obs = [[AppModalKVOObserver alloc] init];
            [app addObserver:obs forKeyPath:@"effectiveAppearance" options:0 context:NULL];
            checkInt("kvo_responds", [app respondsToSelector:sel] ? 1 : 0, 1);
            checkInt("kvo_normal", fn(app, sel) ? 1 : 0, 0);
            NSModalSession s3 = [app beginModalSessionForWindow:w1];
            checkInt("kvo_in_session", fn(app, sel) ? 1 : 0, 1);
            [app endModalSession:s3];
            checkInt("kvo_after_session", fn(app, sel) ? 1 : 0, 0);
            [app removeObserver:obs forKeyPath:@"effectiveAppearance"];

            [w2 close];
            [w1 close];
        }

        printf("FAILS=%d\n", gFails);
        printf("APPKIT-NSAPPLICATION-APPMODAL-PROBE-DONE\n");
    }
    return gFails == 0 ? 0 : 1;
}
