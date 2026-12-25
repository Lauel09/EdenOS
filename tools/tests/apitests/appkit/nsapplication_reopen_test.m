/* SPDX-License-Identifier: MPL-2.0
 *
 * nsapplication_reopen_test.m — Host oracle + EdenOS apitest for
 * NSApplication reopen event delivery (P1-LIVE-82).
 *
 * Verifies real macOS AppKit semantics:
 *   1. Posting kCoreEventClass / kAEReopenApplication ('aevt'/'rapp') via
 *      NSAppleEventManager invokes applicationShouldHandleReopen:hasVisibleWindows:
 *      on the NSApplication delegate.
 *   2. When no visible windows exist, hasVisibleWindows: is NO, and a delegate
 *      that creates & shows a window re-opens the app with a visible window.
 *   3. When a visible window exists, hasVisibleWindows: is YES.
 *   4. When the only window is closed (ordered out), hasVisibleWindows: is NO
 *      again on the next reopen event, and the delegate re-opens a window.
 *   5. When the delegate returns NO, the delegate was still consulted and
 *      reopen stops cleanly without crashing.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

#ifndef kCoreEventClass
#define kCoreEventClass 0x61657674 /* 'aevt' */
#endif
#ifndef kAEReopenApplication
#define kAEReopenApplication 0x72617070 /* 'rapp' */
#endif

static int g_pass = 0;
static int g_fail = 0;

static void check(int cond, const char *name) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
        g_pass++;
    } else {
        printf("CHECK %s: FAIL\n", name);
        g_fail++;
    }
    fflush(stdout);
}

@interface ReopenTestDelegate : NSObject <NSApplicationDelegate>
@property (nonatomic, assign) int reopenCalls;
@property (nonatomic, assign) BOOL lastHasVisibleWindows;
@property (nonatomic, assign) BOOL returnValue;
@property (nonatomic, assign) BOOL createWindowOnNoVisible;
@property (nonatomic, assign) BOOL sawCurrentAppleEvent;
@property (nonatomic, assign) uint32_t lastEventClass;
@property (nonatomic, assign) uint32_t lastEventID;
@property (nonatomic, strong) NSWindow *currentWindow;
@end

@implementation ReopenTestDelegate

- (instancetype)init {
    self = [super init];
    if (self) {
        _returnValue = YES;
        _createWindowOnNoVisible = YES;
    }
    return self;
}

- (NSWindow *)makeVisibleWindowWithTitle:(NSString *)title {
    NSWindow *w = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(120, 120, 320, 220)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                             NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    [w setReleasedWhenClosed:NO];
    [w setTitle:title];
    [w makeKeyAndOrderFront:nil];
    return w;
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return NO;
}

- (BOOL)applicationShouldHandleReopen:(NSApplication *)sender hasVisibleWindows:(BOOL)flag {
    (void)sender;
    _reopenCalls++;
    _lastHasVisibleWindows = flag;

    NSAppleEventDescriptor *ev = [[NSAppleEventManager sharedAppleEventManager] currentAppleEvent];
    if (ev != nil) {
        _sawCurrentAppleEvent = YES;
        _lastEventClass = (uint32_t)[ev eventClass];
        _lastEventID = (uint32_t)[ev eventID];
    } else {
        _sawCurrentAppleEvent = NO;
        _lastEventClass = 0;
        _lastEventID = 0;
    }

    if (!flag && _createWindowOnNoVisible) {
        self.currentWindow = [self
            makeVisibleWindowWithTitle:[NSString stringWithFormat:@"Reopened-%d", _reopenCalls]];
    }
    return _returnValue;
}

@end

static void dispatch_reopen_apple_event(void) {
    NSAppleEventDescriptor *evt =
        [NSAppleEventDescriptor appleEventWithEventClass:kCoreEventClass
                                                 eventID:kAEReopenApplication
                                        targetDescriptor:[NSAppleEventDescriptor nullDescriptor]
                                                returnID:kAutoGenerateReturnID
                                           transactionID:kAnyTransactionID];
    NSAppleEventDescriptor *reply = [NSAppleEventDescriptor nullDescriptor];
    SRefCon refcon = (SRefCon)(uintptr_t)1;
    [[NSAppleEventManager sharedAppleEventManager]
        dispatchRawAppleEvent:(const AppleEvent *)[evt aeDesc]
                 withRawReply:(AppleEvent *)[reply aeDesc]
                handlerRefCon:refcon];
}

static void pump_runloop(double seconds) {
    NSDate *until = [NSDate dateWithTimeIntervalSinceNow:seconds];
    [[NSRunLoop currentRunLoop] runUntilDate:until];
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;

    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];

        ReopenTestDelegate *del = [[ReopenTestDelegate alloc] init];
        [app setDelegate:del];
        [app finishLaunching];
        pump_runloop(0.05);

        /* 1. No windows yet -> reopen should report hasVisibleWindows=NO and open a window. */
        dispatch_reopen_apple_event();
        pump_runloop(0.05);

        check(del.reopenCalls == 1, "reopen_no_windows_calls_delegate");
        check(del.lastHasVisibleWindows == NO, "reopen_no_windows_flag_is_NO");
        check(del.currentWindow != nil && [del.currentWindow isVisible],
              "reopen_no_windows_creates_visible_window");
        check(del.sawCurrentAppleEvent && del.lastEventClass == kCoreEventClass &&
                  del.lastEventID == kAEReopenApplication,
              "reopen_current_apple_event_is_rapp");

        /* 2. Window is now visible -> reopen should report hasVisibleWindows=YES. */
        NSWindow *firstWin = del.currentWindow;
        dispatch_reopen_apple_event();
        pump_runloop(0.05);

        check(del.reopenCalls == 2, "reopen_with_visible_window_calls_delegate");
        check(del.lastHasVisibleWindows == YES, "reopen_with_visible_window_flag_is_YES");
        check(del.currentWindow == firstWin && [firstWin isVisible],
              "reopen_with_visible_window_keeps_window");

        /* 3. Close the window -> reopen should report hasVisibleWindows=NO and re-open. */
        [firstWin close];
        pump_runloop(0.05);
        check(![firstWin isVisible], "closed_window_is_not_visible");

        dispatch_reopen_apple_event();
        pump_runloop(0.05);

        check(del.reopenCalls == 3, "reopen_after_close_calls_delegate");
        check(del.lastHasVisibleWindows == NO, "reopen_after_close_flag_is_NO");
        check(del.currentWindow != nil && del.currentWindow != firstWin &&
                  [del.currentWindow isVisible],
              "reopen_after_close_opens_new_visible_window");

        /* 4. Fast close + reopen repeat. */
        NSWindow *secondWin = del.currentWindow;
        [secondWin close];
        dispatch_reopen_apple_event();
        pump_runloop(0.05);

        check(del.reopenCalls == 4, "fast_close_reopen_calls_delegate");
        check(del.lastHasVisibleWindows == NO, "fast_close_reopen_flag_is_NO");
        check(del.currentWindow != nil && del.currentWindow != secondWin &&
                  [del.currentWindow isVisible],
              "fast_close_reopen_opens_visible_window");

        /* 5. Delegate returns NO -> still invoked cleanly, no window created when disabled. */
        [del.currentWindow close];
        del.currentWindow = nil;
        del.createWindowOnNoVisible = NO;
        del.returnValue = NO;
        dispatch_reopen_apple_event();
        pump_runloop(0.05);

        check(del.reopenCalls == 5, "reopen_delegate_returns_NO_called");
        check(del.lastHasVisibleWindows == NO, "reopen_delegate_returns_NO_flag_is_NO");
        check(del.currentWindow == nil, "reopen_delegate_returns_NO_no_window_created");
    }

    printf("SUMMARY: PASS=%d FAIL=%d FAILS=%d\n", g_pass, g_fail, g_fail);
    fflush(stdout);
    return g_fail == 0 ? 0 : 1;
}
