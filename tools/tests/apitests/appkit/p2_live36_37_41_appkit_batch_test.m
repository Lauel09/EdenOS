/* SPDX-License-Identifier: MPL-2.0
 * P2-LIVE-36 / P2-LIVE-37 / P2-LIVE-41 differential parity test (macOS-clean):
 *   1. P2-LIVE-36: NSWorkspace launchApplication: and
 *      launchApplication:showIcon:autolaunch: (no NSInvalidAbstractInvocation,
 *      resolves app path/name cleanly, returns NO on missing app, launches valid
 *      app bundle).
 *   2. P2-LIVE-37: NSSavePanel / NSOpenPanel showsHiddenFiles default (NO) and
 *      setShowsHiddenFiles: toggle semantics.
 *   3. P2-LIVE-41: NSWindow zoom: / un-zoom restores both exact size AND exact
 *      pre-zoom origin across multiple cycles, plus simultaneous move+resize
 *      setFrame:display:.
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_fails = 0;

static void check(const char *name, BOOL cond, const char *detail) {
    if (cond) {
        printf("CHECK %s PASS\n", name);
    } else {
        printf("CHECK %s FAIL (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
}

static void test_p2_live36_workspace_launch(BOOL runLive) {
    NSWorkspace *ws = [NSWorkspace sharedWorkspace];
    check("ws_shared_non_nil", ws != nil, "sharedWorkspace returned nil");
    check("ws_responds_launch",
          [ws respondsToSelector:@selector(launchApplication:)] &&
              [ws respondsToSelector:@selector(launchApplication:showIcon:autolaunch:)],
          "NSWorkspace missing launchApplication: selectors");
    check("ws_responds_fullpath", [ws respondsToSelector:@selector(fullPathForApplication:)],
          "NSWorkspace missing fullPathForApplication:");

    BOOL threw1 = NO;
    BOOL ret1 = YES;
    @try {
        ret1 = [ws launchApplication:@"EdenNonExistentApp_P2LIVE36_99999"];
    } @catch (NSException *ex) {
        threw1 = YES;
        (void)ex;
    }
    check("ws_launch_missing_no_throw", !threw1, "launchApplication: threw on missing app");
    check("ws_launch_missing_returns_no", !threw1 && ret1 == NO,
          "launchApplication: expected NO for missing app");

    BOOL threw2 = NO;
    BOOL ret2 = YES;
    @try {
        ret2 = [ws launchApplication:@"EdenNonExistentApp_P2LIVE36_99999"
                            showIcon:YES
                          autolaunch:NO];
    } @catch (NSException *ex) {
        threw2 = YES;
        (void)ex;
    }
    check("ws_launch_opts_missing_no_throw", !threw2,
          "launchApplication:showIcon:autolaunch: threw on missing app");
    check("ws_launch_opts_missing_returns_no", !threw2 && ret2 == NO,
          "launchApplication:showIcon:autolaunch: expected NO for missing app");

    BOOL threw3 = NO;
    BOOL ret3 = YES;
    @try {
        ret3 = [ws launchApplication:@""];
    } @catch (NSException *ex) {
        threw3 = YES;
        (void)ex;
    }
    check("ws_launch_empty_no_throw", !threw3, "launchApplication:@\"\" threw");
    check("ws_launch_empty_returns_no", !threw3 && ret3 == NO,
          "launchApplication:@\"\" expected NO");

    BOOL threw4 = NO;
    NSString *missingPath = nil;
    @try {
        missingPath = [ws fullPathForApplication:@"EdenNonExistentApp_P2LIVE36_99999"];
    } @catch (NSException *ex) {
        threw4 = YES;
        (void)ex;
    }
    check("ws_fullpath_missing_nil", !threw4 && missingPath == nil,
          "fullPathForApplication: expected nil for missing app");

    NSString *tmpRoot = [NSString stringWithFormat:@"/tmp/p2_live36_%d", (int)getpid()];
    NSString *appPath = [tmpRoot stringByAppendingPathComponent:@"P2Live36Probe.app"];
    NSString *macosDir = [appPath stringByAppendingPathComponent:@"Contents/MacOS"];
    NSString *plistPath = [appPath stringByAppendingPathComponent:@"Contents/Info.plist"];
    NSString *execPath = [macosDir stringByAppendingPathComponent:@"P2Live36Probe"];

    NSFileManager *fm = [NSFileManager defaultManager];
    [fm removeItemAtPath:tmpRoot error:NULL];
    BOOL mkOk = [fm createDirectoryAtPath:macosDir
              withIntermediateDirectories:YES
                               attributes:nil
                                    error:NULL];
    NSDictionary *plist = @{
        @"CFBundleExecutable" : @"P2Live36Probe",
        @"CFBundleIdentifier" : @"org.edenos.p2live36probe",
        @"CFBundleName" : @"P2Live36Probe",
        @"CFBundlePackageType" : @"APPL",
        @"CFBundleShortVersionString" : @"1.0",
        @"CFBundleVersion" : @"1",
        @"LSUIElement" : @YES,
    };
    BOOL plistOk = [plist writeToFile:plistPath atomically:YES];
    BOOL binOk = [fm copyItemAtPath:@"/usr/bin/true" toPath:execPath error:NULL];
    if (binOk) {
        chmod([execPath fileSystemRepresentation], 0755);
    }

    check("ws_temp_bundle_setup", mkOk && plistOk && binOk, "failed to create temp .app bundle");

    BOOL threw5 = NO;
    NSString *resolved = nil;
    @try {
        resolved = [ws fullPathForApplication:appPath];
    } @catch (NSException *ex) {
        threw5 = YES;
        (void)ex;
    }
    check("ws_fullpath_abs_bundle",
          !threw5 && resolved != nil && [resolved isEqualToString:appPath],
          "fullPathForApplication: failed on absolute .app path");

    if (runLive) {
        BOOL threw6 = NO;
        BOOL launched = NO;
        @try {
            launched = [ws launchApplication:appPath];
        } @catch (NSException *ex) {
            threw6 = YES;
            (void)ex;
        }
        check("live_ws_launch_abs_bundle", !threw6 && launched == YES,
              "launchApplication: failed on valid .app bundle");
    }

    [fm removeItemAtPath:tmpRoot error:NULL];
}

static void test_p2_live37_savepanel_shows_hidden(BOOL runLive) {
    check("sp_instances_respond_shows_hidden",
          [NSSavePanel instancesRespondToSelector:@selector(showsHiddenFiles)] &&
              [NSSavePanel instancesRespondToSelector:@selector(setShowsHiddenFiles:)],
          "NSSavePanel missing showsHiddenFiles / setShowsHiddenFiles:");
    check("op_instances_respond_shows_hidden",
          [NSOpenPanel instancesRespondToSelector:@selector(showsHiddenFiles)] &&
              [NSOpenPanel instancesRespondToSelector:@selector(setShowsHiddenFiles:)],
          "NSOpenPanel missing showsHiddenFiles / setShowsHiddenFiles:");

    if (!runLive) {
        return;
    }

    NSSavePanel *sp = [NSSavePanel savePanel];
    check("live_sp_non_nil", sp != nil, "savePanel returned nil");

    BOOL threw = NO;
    BOOL defVal = YES;
    BOOL afterYes = NO;
    BOOL afterNo = YES;
    @try {
        defVal = [sp showsHiddenFiles];
        [sp setShowsHiddenFiles:YES];
        afterYes = [sp showsHiddenFiles];
        [sp setShowsHiddenFiles:NO];
        afterNo = [sp showsHiddenFiles];
    } @catch (NSException *ex) {
        threw = YES;
        (void)ex;
    }
    check("live_sp_shows_hidden_no_throw", !threw, "NSSavePanel showsHiddenFiles threw");
    check("live_sp_shows_hidden_default_no", !threw && defVal == NO,
          "NSSavePanel showsHiddenFiles default must be NO");
    check("live_sp_shows_hidden_toggle_yes", !threw && afterYes == YES,
          "NSSavePanel setShowsHiddenFiles:YES did not stick");
    check("live_sp_shows_hidden_toggle_no", !threw && afterNo == NO,
          "NSSavePanel setShowsHiddenFiles:NO did not stick");

    NSOpenPanel *op = [NSOpenPanel openPanel];
    BOOL opThrew = NO;
    BOOL opDef = YES;
    BOOL opYes = NO;
    @try {
        opDef = [op showsHiddenFiles];
        [op setShowsHiddenFiles:YES];
        opYes = [op showsHiddenFiles];
    } @catch (NSException *ex) {
        opThrew = YES;
        (void)ex;
    }
    check("live_op_shows_hidden_inherited", !opThrew && opDef == NO && opYes == YES,
          "NSOpenPanel showsHiddenFiles inheritance failed");
}

static BOOL rect_close(NSRect a, NSRect b, CGFloat tol) {
    return fabs(a.origin.x - b.origin.x) <= tol && fabs(a.origin.y - b.origin.y) <= tol &&
           fabs(a.size.width - b.size.width) <= tol && fabs(a.size.height - b.size.height) <= tol;
}

static void test_p2_live41_window_unzoom_position(BOOL runLive) {
    check("win_responds_zoom",
          [NSWindow instancesRespondToSelector:@selector(zoom:)] &&
              [NSWindow instancesRespondToSelector:@selector(performZoom:)] &&
              [NSWindow instancesRespondToSelector:@selector(isZoomed)],
          "NSWindow missing zoom: / performZoom: / isZoomed");

    if (!runLive || [[NSScreen screens] count] == 0) {
        return;
    }

    NSUInteger mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                      NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(209, 120, 480, 320)
                                                styleMask:mask
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    [win orderFront:nil];
    NSRect orig = [win frame];
    char buf[256];

    check("live_win_initial_not_zoomed", [win isZoomed] == NO, "new window should not be zoomed");

    /* Cycle 1: zoom -> un-zoom */
    [win zoom:nil];
    NSRect zoomed = [win frame];
    snprintf(buf, sizeof(buf), "orig=%s zoomed=%s", NSStringFromRect(orig).UTF8String,
             NSStringFromRect(zoomed).UTF8String);
    check("live_win_zoom1_is_zoomed", [win isZoomed] == YES, buf);
    check("live_win_zoom1_changed_frame", !rect_close(zoomed, orig, 1.0), buf);

    [win zoom:nil];
    NSRect restored1 = [win frame];
    snprintf(buf, sizeof(buf), "orig=%s restored1=%s", NSStringFromRect(orig).UTF8String,
             NSStringFromRect(restored1).UTF8String);
    check("live_win_unzoom1_not_zoomed", [win isZoomed] == NO, buf);
    check("live_win_unzoom1_size",
          fabs(restored1.size.width - orig.size.width) <= 1.0 &&
              fabs(restored1.size.height - orig.size.height) <= 1.0,
          buf);
    check("live_win_unzoom1_origin",
          fabs(restored1.origin.x - orig.origin.x) <= 1.0 &&
              fabs(restored1.origin.y - orig.origin.y) <= 1.0,
          buf);

    /* Simultaneous move + resize via setFrame:display: */
    NSRect movedTarget = NSMakeRect(160, 140, 520, 340);
    [win setFrame:movedTarget display:YES];
    NSRect afterSet = [win frame];
    snprintf(buf, sizeof(buf), "target=%s actual=%s", NSStringFromRect(movedTarget).UTF8String,
             NSStringFromRect(afterSet).UTF8String);
    check("live_win_setframe_move_and_resize", rect_close(afterSet, movedTarget, 1.0), buf);

    /* Cycle 2: zoom -> un-zoom from the new origin */
    [win zoom:nil];
    check("live_win_zoom2_is_zoomed", [win isZoomed] == YES, "second zoom did not mark zoomed");

    [win zoom:nil];
    NSRect restored2 = [win frame];
    snprintf(buf, sizeof(buf), "expected=%s restored2=%s", NSStringFromRect(afterSet).UTF8String,
             NSStringFromRect(restored2).UTF8String);
    check("live_win_unzoom2_not_zoomed", [win isZoomed] == NO, buf);
    check("live_win_unzoom2_origin_and_size", rect_close(restored2, afterSet, 1.0), buf);

    [win orderOut:nil];
    [win release];
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        [NSApplication sharedApplication];
        BOOL runLive = (getenv("P2_BATCH_HOST_SANDBOX") == NULL);
        test_p2_live36_workspace_launch(runLive);
        test_p2_live37_savepanel_shows_hidden(runLive);
        test_p2_live41_window_unzoom_position(runLive);
        printf("FAILS=%d\n", g_fails);
        printf("P2-LIVE-36-37-41-APPKIT-BATCH-PROBE-DONE\n");
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
