/* SPDX-License-Identifier: MPL-2.0
 * APP-MACVIM-8 reproducer & host macOS differential oracle:
 * Verifies that during NSApplication startup / kAEOpenApplication ('oapp')
 * handling, -[NSApplicationDelegate applicationShouldOpenUntitledFile:] sees
 * NSAppleEventManager.sharedAppleEventManager.currentAppleEvent with
 * eventClass == kCoreEventClass ('aevt') and eventID == kAEOpenApplication ('oapp'),
 * and that NSArgumentDomain parses `-MMNoWindow yes` as YES so MacVim suppresses
 * its extra untitled window when launched via `Vim -g -f <file>`.
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>

static int g_fails = 0;
static BOOL g_should_open_called = NO;
static BOOL g_open_untitled_called = NO;
static BOOL g_did_finish_called = NO;

static void check(const char *name, BOOL cond, const char *detail) {
    if (cond) {
        printf("CHECK %s PASS\n", name);
    } else {
        printf("CHECK %s FAIL (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
}

@interface OAppTestDelegate : NSObject <NSApplicationDelegate>
@end

@implementation OAppTestDelegate

- (BOOL)applicationShouldOpenUntitledFile:(NSApplication *)sender {
    (void)sender;
    g_should_open_called = YES;
    NSAppleEventDescriptor *evt = [[NSAppleEventManager sharedAppleEventManager] currentAppleEvent];
    AEEventClass cls = [evt eventClass];
    AEEventID eid = [evt eventID];
    BOOL noWin = [[NSUserDefaults standardUserDefaults] boolForKey:@"MMNoWindow"];

    char buf[128];
    snprintf(buf, sizeof(buf), "evt=%p cls=0x%08x eid=0x%08x", (void *)evt, (unsigned)cls,
             (unsigned)eid);
    check("currentAppleEvent_non_nil", evt != nil, buf);
    check("currentAppleEvent_class_aevt", cls == (AEEventClass)0x61657674 /* 'aevt' */, buf);
    check("currentAppleEvent_id_oapp", eid == (AEEventID)0x6f617070 /* 'oapp' */, buf);
    check("defaults_MMNoWindow_yes", noWin == YES, "expected -MMNoWindow yes -> YES");

    /* Exact MacVim -[MMAppController applicationShouldOpenUntitledFile:] rule */
    if (eid == (AEEventID)0x6f617070 && noWin) {
        return NO;
    }
    return YES;
}

- (BOOL)applicationOpenUntitledFile:(NSApplication *)sender {
    (void)sender;
    g_open_untitled_called = YES;
    return YES;
}

- (void)applicationDidFinishLaunching:(NSNotification *)note {
    (void)note;
    g_did_finish_called = YES;
}

@end

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        OAppTestDelegate *del = [[OAppTestDelegate alloc] init];
        [app setDelegate:del];
        [app finishLaunching];

        /* On macOS, LaunchServices sends kCoreEventClass/kAEOpenApplication
         * after finishLaunching registers AppKit's core AE handlers. If
         * finishLaunching did not already invoke applicationShouldOpenUntitledFile:
         * synchronously, dispatch the synthetic 'oapp' event just as macOS does. */
        if (!g_should_open_called) {
            NSAppleEventDescriptor *oapp = [NSAppleEventDescriptor
                appleEventWithEventClass:kCoreEventClass
                                 eventID:kAEOpenApplication
                        targetDescriptor:[NSAppleEventDescriptor nullDescriptor]
                                returnID:kAutoGenerateReturnID
                           transactionID:kAnyTransactionID];
            AppleEvent reply = {typeNull, NULL};
            (void)[[NSAppleEventManager sharedAppleEventManager] dispatchRawAppleEvent:[oapp aeDesc]
                                                                          withRawReply:&reply
                                                                         handlerRefCon:(SRefCon)0];
        }

        check("shouldOpenUntitled_called", g_should_open_called, "delegate method was not invoked");
        check("openUntitled_suppressed", !g_open_untitled_called,
              "untitled window opened despite -MMNoWindow yes");
        check("didFinishLaunching_called", g_did_finish_called,
              "applicationDidFinishLaunching: not called");
        check("currentAppleEvent_cleared_after",
              [[NSAppleEventManager sharedAppleEventManager] currentAppleEvent] == nil,
              "currentAppleEvent leaked after startup");

        printf("FAILS=%d\n", g_fails);
        printf("APP-MACVIM-8-OAPP-PROBE-DONE\n");
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
