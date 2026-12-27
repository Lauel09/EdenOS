/*
 * SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 EdenOS Contributors.
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * live_input_grab_rect_probe.m -- Live arm64 two-process AppKit/SkyLight probe
 * and real _appkit_should_deliver_pointer integration unit test for modal
 * input grabs and window input rects.
 *
 * Modes:
 *   --mode unit
 *       Runs SkyLightServer's sls_build_win_list_entries() output directly
 *       through AppKit's exported _appkit_should_deliver_pointer() and
 *       _appkit_win_list_has_grab_blocker() across inside-popup, owner's main
 *       window, empty desktop, and another app's window (plus input_rect).
 *   --mode app_b --log <path>
 *       Borderless AppKit window B_main (level 0) at AppKit (200,200,700,400)
 *       (SkyLight [200,900) x [200,600) on 1280x800@1x).
 *   --mode app_a_grab --log <path> --flags <0|1>
 *       AppKit A_main (level 0, AppKit 60,250,120,200) + AppKit popup A_popup
 *       (level 101, AppKit 300,320,240,180) with SLSAcquireInputGrab().
 *   --mode app_a_rect --log <path>
 *       AppKit A_rect (level 3, AppKit 200,200,700,400) covering B_main, with
 *       SLSSetWindowInputRect(0, 0, 250, 400) so right half [450,900) passes
 *       through to B_main while left half [200,450) hits A_rect with full frame.
 *   --mode shield --log <path>
 *       Fullscreen SkyLight window at CA_SHIELDING_WINDOW_LEVEL (2147483629).
 *   --mode notify_state --topic <name>
 *       Prints current Darwin notifyd uint64 state for <name>.
 */

#import <AppKit/AppKit.h>
#import <AppKit/NSToolTipWindow.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <IOSurface/IOSurfaceRef.h>
#include <math.h>
#include <notify.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "CARenderProto.h"
#include "CARenderServerCore.h"
#include "SkyLight.h"

/* Real exported AppKit HID hit-test helpers (Frameworks/AppKit/NSApplication.m). */
typedef struct AppKitSkyLightWinInfo {
    uint32_t wid;
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    int32_t level;
    uint32_t onscreen;
    uint32_t minimized;
    uint32_t titled;
    uint64_t z_order;
} AppKitSkyLightWinInfo;

extern BOOL _appkit_win_list_has_grab_blocker(const AppKitSkyLightWinInfo *wins, uint32_t count);
extern BOOL _appkit_should_deliver_pointer(double x, double y, double backingScale,
                                           BOOL shieldActive, BOOL processOwnsShield,
                                           uint32_t capturedWid, const AppKitSkyLightWinInfo *wins,
                                           uint32_t count, BOOL (^ownsWid)(uint32_t wid),
                                           uint32_t *outTargetWid);

static volatile sig_atomic_t g_stop = 0;

static void on_term_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static FILE *g_log_fp = NULL;

static void probe_log(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    if (g_log_fp != NULL) {
        va_list ap2;
        va_copy(ap2, ap);
        vfprintf(g_log_fp, fmt, ap2);
        fflush(g_log_fp);
        va_end(ap2);
    }
    vprintf(fmt, ap);
    fflush(stdout);
    va_end(ap);
}

/* ---- Part 1: Real _appkit_should_deliver_pointer integration unit test ---- */

static int g_unit_pass = 0;
static int g_unit_fail = 0;

#define UNIT_CHECK(cond, name)                                                                     \
    do {                                                                                           \
        if (cond) {                                                                                \
            g_unit_pass++;                                                                         \
            printf("UNIT_CHECK %s: PASS\n", (name));                                               \
        } else {                                                                                   \
            g_unit_fail++;                                                                         \
            printf("UNIT_CHECK %s: FAIL\n", (name));                                               \
        }                                                                                          \
    } while (0)

static void convert_ca_to_appkit_list(const ca_win_info_t *src, uint32_t count,
                                      AppKitSkyLightWinInfo *dst) {
    for (uint32_t i = 0; i < count; i++) {
        memset(&dst[i], 0, sizeof(dst[i]));
        dst[i].wid = src[i].wid;
        dst[i].x = src[i].x;
        dst[i].y = src[i].y;
        dst[i].w = src[i].w;
        dst[i].h = src[i].h;
        dst[i].level = src[i].level;
        dst[i].onscreen = src[i].onscreen;
        dst[i].minimized = src[i].minimized;
        dst[i].titled = src[i].titled;
        dst[i].z_order = (src[i].wid == CA_INPUT_GRAB_BLOCKER_WID) ? 0ULL : (uint64_t)(i + 1u);
    }
}

static int run_unit_mode(void) {
    /* Owner A: main wid=100 [60,180)x[350,550) level 0 + popup wid=200 [300,540)x[300,480) level 101
     * Owner B: main wid=300 [200,900)x[200,600) level 0 */
    const uint64_t ownerA = 0xA001ULL;
    const uint64_t ownerB = 0xB002ULL;
    sls_winlist_source_t src[3];
    memset(src, 0, sizeof(src));

    src[0].used = 1;
    src[0].has_surface = 1;
    src[0].onscreen = 1;
    src[0].wid = 100u;
    src[0].owner_id = ownerA;
    src[0].owner_pid = 1001;
    src[0].x = 60;
    src[0].y = 350;
    src[0].w = 120;
    src[0].h = 200;
    src[0].level = 0;
    src[0].z_order = 10u;

    src[1].used = 1;
    src[1].has_surface = 1;
    src[1].onscreen = 1;
    src[1].wid = 200u;
    src[1].owner_id = ownerA;
    src[1].owner_pid = 1001;
    src[1].x = 300;
    src[1].y = 300;
    src[1].w = 240;
    src[1].h = 180;
    src[1].level = 101;
    src[1].z_order = 30u;

    src[2].used = 1;
    src[2].has_surface = 1;
    src[2].onscreen = 1;
    src[2].wid = 300u;
    src[2].owner_id = ownerB;
    src[2].owner_pid = 2002;
    src[2].x = 200;
    src[2].y = 200;
    src[2].w = 700;
    src[2].h = 400;
    src[2].level = 0;
    src[2].z_order = 20u;

    BOOL (^ownsA)(uint32_t) = ^BOOL(uint32_t wid) {
        return (wid == 100u || wid == 200u);
    };
    BOOL (^ownsB)(uint32_t) = ^BOOL(uint32_t wid) {
        return (wid == 300u);
    };

    const double pts[4][2] = {
        {420.0, 390.0},  /* 0: inside popup (over B_main too) */
        {120.0, 420.0},  /* 1: owner A's main window */
        {1100.0, 380.0}, /* 2: empty desktop */
        {700.0, 380.0},  /* 3: another app's window (B_main) */
    };

    /* 1. Active grab with CA_INPUT_GRAB_DEFAULT */
    sls_modal_grab_t grab;
    memset(&grab, 0, sizeof(grab));
    uint32_t replaced = 0u;
    int rc = sls_modal_grab_acquire(&grab, 200u, ownerA, CA_INPUT_GRAB_DEFAULT, 0, &replaced);
    UNIT_CHECK(rc == 0, "default_grab_acquire");

    ca_win_info_t ca_wins[CA_WIN_LIST_MAX];
    AppKitSkyLightWinInfo ak_wins[CA_WIN_LIST_MAX];
    uint32_t n = sls_build_win_list_entries(src, 3u, 100u, 1, 1, 420, 390, 1280u, 800u, &grab,
                                            1000LL, 0, NULL, ca_wins, CA_WIN_LIST_MAX);
    convert_ca_to_appkit_list(ca_wins, n, ak_wins);

    /* Server list must carry blocker + A_main + A_popup with REAL frames (never 0,0,1280,800). */
    UNIT_CHECK(n == 3u && ca_wins[0].wid == CA_INPUT_GRAB_BLOCKER_WID &&
                   _appkit_win_list_has_grab_blocker(ak_wins, n),
               "default_grab_has_blocker");
    UNIT_CHECK(ca_wins[2].wid == 200u && ca_wins[2].x == 300 && ca_wins[2].y == 300 &&
                   ca_wins[2].w == 240 && ca_wins[2].h == 180 && ca_wins[2].level == 101,
               "default_grab_popup_real_frame");

    uint32_t target = 0u;
    BOOL delA, delB;

    /* Inside popup */
    delA = _appkit_should_deliver_pointer(pts[0][0], pts[0][1], 1.0, NO, NO, 0u, ak_wins, n, ownsA,
                                          &target);
    UNIT_CHECK(delA && target == 200u, "default_inside_popup_ownerA");
    delB = _appkit_should_deliver_pointer(pts[0][0], pts[0][1], 1.0, NO, NO, 0u, ak_wins, n, ownsB,
                                          &target);
    UNIT_CHECK(!delB && target == 0u, "default_inside_popup_ownerB_blocked");

    /* Owner's main window */
    delA = _appkit_should_deliver_pointer(pts[1][0], pts[1][1], 1.0, NO, NO, 0u, ak_wins, n, ownsA,
                                          &target);
    UNIT_CHECK(delA && target == 100u, "default_owner_main_ownerA");
    delB = _appkit_should_deliver_pointer(pts[1][0], pts[1][1], 1.0, NO, NO, 0u, ak_wins, n, ownsB,
                                          &target);
    UNIT_CHECK(!delB && target == 0u, "default_owner_main_ownerB_blocked");

    /* Empty desktop */
    delA = _appkit_should_deliver_pointer(pts[2][0], pts[2][1], 1.0, NO, NO, 0u, ak_wins, n, ownsA,
                                          &target);
    UNIT_CHECK(!delA && target == 0u, "default_empty_desktop_ownerA_blocked");
    delB = _appkit_should_deliver_pointer(pts[2][0], pts[2][1], 1.0, NO, NO, 0u, ak_wins, n, ownsB,
                                          &target);
    UNIT_CHECK(!delB && target == 0u, "default_empty_desktop_ownerB_blocked");

    /* Another app's window */
    delA = _appkit_should_deliver_pointer(pts[3][0], pts[3][1], 1.0, NO, NO, 0u, ak_wins, n, ownsA,
                                          &target);
    UNIT_CHECK(!delA && target == 0u, "default_other_app_ownerA_blocked");
    delB = _appkit_should_deliver_pointer(pts[3][0], pts[3][1], 1.0, NO, NO, 0u, ak_wins, n, ownsB,
                                          &target);
    UNIT_CHECK(!delB && target == 0u, "default_other_app_ownerB_blocked");

    /* 2. Active grab with CA_INPUT_GRAB_WINDOW_ONLY */
    memset(&grab, 0, sizeof(grab));
    rc = sls_modal_grab_acquire(&grab, 200u, ownerA, CA_INPUT_GRAB_WINDOW_ONLY, 0, &replaced);
    UNIT_CHECK(rc == 0, "winonly_grab_acquire");
    n = sls_build_win_list_entries(src, 3u, 100u, 1, 1, 120, 420, 1280u, 800u, &grab, 1000LL, 0,
                                   NULL, ca_wins, CA_WIN_LIST_MAX);
    convert_ca_to_appkit_list(ca_wins, n, ak_wins);
    UNIT_CHECK(n == 2u && ca_wins[0].wid == CA_INPUT_GRAB_BLOCKER_WID && ca_wins[1].wid == 200u,
               "winonly_list_only_blocker_and_popup");

    delA = _appkit_should_deliver_pointer(pts[0][0], pts[0][1], 1.0, NO, NO, 0u, ak_wins, n, ownsA,
                                          &target);
    UNIT_CHECK(delA && target == 200u, "winonly_inside_popup_ownerA");
    delA = _appkit_should_deliver_pointer(pts[1][0], pts[1][1], 1.0, NO, NO, 0u, ak_wins, n, ownsA,
                                          &target);
    UNIT_CHECK(!delA && target == 0u, "winonly_owner_main_ownerA_blocked");
    delA = _appkit_should_deliver_pointer(pts[2][0], pts[2][1], 1.0, NO, NO, 0u, ak_wins, n, ownsA,
                                          &target);
    UNIT_CHECK(!delA && target == 0u, "winonly_empty_desktop_blocked");
    delB = _appkit_should_deliver_pointer(pts[3][0], pts[3][1], 1.0, NO, NO, 0u, ak_wins, n, ownsB,
                                          &target);
    UNIT_CHECK(!delB && target == 0u, "winonly_other_app_ownerB_blocked");

    /* 3. Post-dismiss swallow window blocks all 4 points for both apps */
    uint32_t dismissed = 0u;
    sls_modal_grab_down_t down_act =
        sls_modal_grab_on_pointer_down(&grab, 0, 5000LL, 150000000LL, &dismissed);
    UNIT_CHECK(down_act == SLS_MODAL_GRAB_DOWN_DISMISS && dismissed == 200u,
               "swallow_dismiss_returned_wid");
    n = sls_build_win_list_entries(src, 3u, 100u, 1, 1, 420, 390, 1280u, 800u, &grab, 5100LL, 0,
                                   NULL, ca_wins, CA_WIN_LIST_MAX);
    convert_ca_to_appkit_list(ca_wins, n, ak_wins);
    UNIT_CHECK(n == 1u && _appkit_win_list_has_grab_blocker(ak_wins, n), "swallow_only_blocker");
    for (int i = 0; i < 4; i++) {
        delA = _appkit_should_deliver_pointer(pts[i][0], pts[i][1], 1.0, NO, NO, 0u, ak_wins, n,
                                              ownsA, &target);
        delB = _appkit_should_deliver_pointer(pts[i][0], pts[i][1], 1.0, NO, NO, 0u, ak_wins, n,
                                              ownsB, &target);
        char cname[64];
        snprintf(cname, sizeof(cname), "swallow_point_%d_blocked_both", i);
        UNIT_CHECK(!delA && !delB, cname);
    }

    /* 4. Input rect on CA_WIN_LIST_FOR_INPUT | CA_WIN_LIST_HAS_QUERY_POINT */
    sls_winlist_source_t rect_src[2];
    memset(rect_src, 0, sizeof(rect_src));
    rect_src[0] = src[2]; /* B_main wid=300 at (200,200,700,400) level 0 */
    rect_src[1].used = 1;
    rect_src[1].has_surface = 1;
    rect_src[1].onscreen = 1;
    rect_src[1].wid = 400u;
    rect_src[1].owner_id = ownerA;
    rect_src[1].owner_pid = 1001;
    rect_src[1].x = 200;
    rect_src[1].y = 200;
    rect_src[1].w = 700;
    rect_src[1].h = 400;
    rect_src[1].level = 3;
    rect_src[1].z_order = 50u;
    rect_src[1].has_input_rect = 1;
    rect_src[1].input_x = 0;
    rect_src[1].input_y = 0;
    rect_src[1].input_w = 250;
    rect_src[1].input_h = 400;

    BOOL (^ownsARect)(uint32_t) = ^BOOL(uint32_t wid) {
        return (wid == 400u);
    };

    /* Inside input_rect (300, 380): wid=400 wins with unchanged full 700x400 frame */
    n = sls_build_win_list_entries(rect_src, 2u, 300u, 1, 1, 300, 380, 1280u, 800u, NULL, 0LL, 0,
                                   NULL, ca_wins, CA_WIN_LIST_MAX);
    convert_ca_to_appkit_list(ca_wins, n, ak_wins);
    UNIT_CHECK(n == 2u && ca_wins[1].wid == 400u && ca_wins[1].x == 200 && ca_wins[1].y == 200 &&
                   ca_wins[1].w == 700 && ca_wins[1].h == 400,
               "input_rect_inside_preserves_full_frame");
    delA = _appkit_should_deliver_pointer(300.0, 380.0, 1.0, NO, NO, 0u, ak_wins, n, ownsARect,
                                          &target);
    UNIT_CHECK(delA && target == 400u, "input_rect_inside_hits_top_ownerA");
    delB =
        _appkit_should_deliver_pointer(300.0, 380.0, 1.0, NO, NO, 0u, ak_wins, n, ownsB, &target);
    UNIT_CHECK(!delB && target == 0u, "input_rect_inside_blocks_underneath_ownerB");

    /* Outside input_rect (700, 380): wid=400 omitted, underneath B_main wid=300 wins */
    n = sls_build_win_list_entries(rect_src, 2u, 300u, 1, 1, 700, 380, 1280u, 800u, NULL, 0LL, 0,
                                   NULL, ca_wins, CA_WIN_LIST_MAX);
    convert_ca_to_appkit_list(ca_wins, n, ak_wins);
    UNIT_CHECK(n == 1u && ca_wins[0].wid == 300u, "input_rect_excluded_omits_top");
    delA = _appkit_should_deliver_pointer(700.0, 380.0, 1.0, NO, NO, 0u, ak_wins, n, ownsARect,
                                          &target);
    UNIT_CHECK(!delA && target == 0u, "input_rect_excluded_misses_top_ownerA");
    delB =
        _appkit_should_deliver_pointer(700.0, 380.0, 1.0, NO, NO, 0u, ak_wins, n, ownsB, &target);
    UNIT_CHECK(delB && target == 300u, "input_rect_excluded_hits_underneath_ownerB");

    printf("SUMMARY: PASS=%d FAIL=%d FAILS=%d\n", g_unit_pass, g_unit_fail, g_unit_fail);
    return (g_unit_fail == 0) ? 0 : 1;
}

/* ---- Part 2: Live AppKit windows for two-process arm64 probe ---- */

@interface ProbeWindow : NSWindow
@end

@implementation ProbeWindow
- (BOOL)canBecomeKeyWindow {
    return YES;
}
- (BOOL)canBecomeMainWindow {
    return YES;
}
@end

@interface ProbeView : NSView {
    NSString *_label;
    NSColor *_fillColor;
}
- (id)initWithFrame:(NSRect)frame label:(NSString *)label color:(NSColor *)color;
@end

@implementation ProbeView
- (id)initWithFrame:(NSRect)frame label:(NSString *)label color:(NSColor *)color {
    self = [super initWithFrame:frame];
    if (self != nil) {
        _label = [label copy];
        _fillColor = [color retain];
        [self registerForDraggedTypes:[NSArray arrayWithObject:NSPasteboardTypeString]];
    }
    return self;
}
- (void)dealloc {
    [_label release];
    [_fillColor release];
    [super dealloc];
}
- (BOOL)isOpaque {
    return YES;
}
- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    [_fillColor setFill];
    NSRectFill([self bounds]);
}
- (void)mouseDown:(NSEvent *)event {
    NSWindow *w = [self window];
    NSPoint loc = [event locationInWindow];
    NSRect f = [w frame];
    probe_log("CLICK target=%s wid=%ld loc=(%.1f,%.1f) frame=(%.1f,%.1f,%.1f,%.1f)\n",
              [_label UTF8String], (long)[w windowNumber], (double)loc.x, (double)loc.y,
              (double)f.origin.x, (double)f.origin.y, (double)f.size.width, (double)f.size.height);
}
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    (void)sender;
    NSWindow *w = [self window];
    probe_log("DRAG target=%s wid=%ld event=enter\n", [_label UTF8String], (long)[w windowNumber]);
    return NSDragOperationCopy;
}
- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender {
    (void)sender;
    return NSDragOperationCopy;
}
- (BOOL)prepareForDragOperation:(id<NSDraggingInfo>)sender {
    (void)sender;
    return YES;
}
- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    (void)sender;
    NSWindow *w = [self window];
    probe_log("DRAG target=%s wid=%ld event=drop\n", [_label UTF8String], (long)[w windowNumber]);
    return YES;
}
@end

@interface ProbeMonitor : NSObject {
    int _dismissTok;
    uint32_t _grabWid;
    BOOL _hasGrab;
}
- (id)initWithDismissToken:(int)tok grabWid:(uint32_t)wid hasGrab:(BOOL)hasGrab;
- (void)tick:(NSTimer *)timer;
@end

@implementation ProbeMonitor
- (id)initWithDismissToken:(int)tok grabWid:(uint32_t)wid hasGrab:(BOOL)hasGrab {
    self = [super init];
    if (self != nil) {
        _dismissTok = tok;
        _grabWid = wid;
        _hasGrab = hasGrab;
    }
    return self;
}
- (void)tick:(NSTimer *)timer {
    (void)timer;
    if (_dismissTok != NOTIFY_TOKEN_INVALID) {
        int changed = 0;
        if (notify_check(_dismissTok, &changed) == NOTIFY_STATUS_OK && changed) {
            uint64_t state = 0;
            if (notify_get_state(_dismissTok, &state) == NOTIFY_STATUS_OK) {
                uint32_t reason = CA_GRAB_DISMISS_REASON(state);
                uint32_t dwid = CA_GRAB_DISMISS_WID(state);
                if (reason != CA_GRAB_DISMISS_NONE) {
                    probe_log("DISMISSED reason=%u wid=%u\n", reason, dwid);
                    if (dwid == _grabWid)
                        _hasGrab = NO;
                }
            }
        }
    }
    if (g_stop) {
        if (_hasGrab && _grabWid != 0u) {
            (void)SLSReleaseInputGrab(SLSMainConnectionID(), _grabWid);
            _hasGrab = NO;
        }
        [NSApp stop:nil];
        NSEvent *wake = [NSEvent otherEventWithType:NSApplicationDefined
                                           location:NSZeroPoint
                                      modifierFlags:0
                                          timestamp:0.0
                                       windowNumber:0
                                            context:nil
                                            subtype:0
                                              data1:0
                                              data2:0];
        [NSApp postEvent:wake atStart:YES];
    }
}
@end

@interface TipTrigger : NSObject
- (void)tick:(NSTimer *)timer;
@end

@implementation TipTrigger
- (void)tick:(NSTimer *)timer {
    (void)timer;
    if (access("/tmp/p_b_tip.cmd", F_OK) == 0) {
        unlink("/tmp/p_b_tip.cmd");
        NSToolTipWindow *tip = [NSToolTipWindow sharedToolTipWindow];
        [tip setToolTip:@"Click-through tooltip"];
        [tip orderFront:nil];
        NSRect f = [tip frame];
        CGFloat screenH = 800.0;
        NSArray *screens = [NSScreen screens];
        if ([screens count] > 0)
            screenH = [[screens objectAtIndex:0] frame].size.height;
        double qx = f.origin.x + f.size.width * 0.5;
        double qy = screenH - (f.origin.y + f.size.height * 0.5);
        probe_log("TOOLTIP_SHOW wid=%ld frame=(%.1f,%.1f,%.1f,%.1f) qmp=(%.1f,%.1f)\n",
                  (long)[tip windowNumber], (double)f.origin.x, (double)f.origin.y,
                  (double)f.size.width, (double)f.size.height, qx, qy);
    }
    if (access("/tmp/p_b_tip_hide.cmd", F_OK) == 0) {
        unlink("/tmp/p_b_tip_hide.cmd");
        NSToolTipWindow *tip = [NSToolTipWindow sharedToolTipWindow];
        [tip orderOut:nil];
        probe_log("TOOLTIP_HIDE\n");
    }
}
@end

static ProbeWindow *make_probe_window(NSRect frame, NSInteger level, NSString *label,
                                      NSColor *color) {
    ProbeWindow *win = [[ProbeWindow alloc] initWithContentRect:frame
                                                      styleMask:NSBorderlessWindowMask
                                                        backing:NSBackingStoreBuffered
                                                          defer:NO];
    [win setLevel:level];
    [win setOpaque:YES];
    [win setHasShadow:NO];
    [win setReleasedWhenClosed:NO];
    ProbeView *v =
        [[[ProbeView alloc] initWithFrame:NSMakeRect(0.0, 0.0, frame.size.width, frame.size.height)
                                    label:label
                                    color:color] autorelease];
    [win setContentView:v];
    [win orderFront:nil];
    [win display];
    return win;
}

static int run_app_b_mode(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSApplication *app = [NSApplication sharedApplication];
    [app setActivationPolicy:NSApplicationActivationPolicyRegular];
    [app finishLaunching];

    ProbeWindow *winB =
        make_probe_window(NSMakeRect(200.0, 200.0, 700.0, 400.0), NSNormalWindowLevel, @"B_main",
                          [NSColor colorWithCalibratedRed:0.15 green:0.35 blue:0.75 alpha:1.0]);
    usleep(120000);
    probe_log("READY_B pid=%d wid=%ld\n", (int)getpid(), (long)[winB windowNumber]);

    ProbeMonitor *mon = [[ProbeMonitor alloc] initWithDismissToken:NOTIFY_TOKEN_INVALID
                                                           grabWid:0u
                                                           hasGrab:NO];
    [NSTimer scheduledTimerWithTimeInterval:0.03
                                     target:mon
                                   selector:@selector(tick:)
                                   userInfo:nil
                                    repeats:YES];
    TipTrigger *tipTrig = [[TipTrigger alloc] init];
    [NSTimer scheduledTimerWithTimeInterval:0.03
                                     target:tipTrig
                                   selector:@selector(tick:)
                                   userInfo:nil
                                    repeats:YES];
    [app run];
    [winB orderOut:nil];
    [winB release];
    [mon release];
    [tipTrig release];
    [pool release];
    return 0;
}

static int run_app_a_grab_mode(uint32_t flags) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSApplication *app = [NSApplication sharedApplication];
    [app setActivationPolicy:NSApplicationActivationPolicyRegular];
    [app finishLaunching];

    ProbeWindow *winMain =
        make_probe_window(NSMakeRect(60.0, 250.0, 120.0, 200.0), NSNormalWindowLevel, @"A_main",
                          [NSColor colorWithCalibratedRed:0.20 green:0.65 blue:0.30 alpha:1.0]);
    ProbeWindow *winPopup = make_probe_window(NSMakeRect(300.0, 320.0, 240.0, 180.0),
                                              NSPopUpMenuWindowLevel, @"A_popup",
                                              [NSColor colorWithCalibratedRed:0.85
                                                                        green:0.45
                                                                         blue:0.15
                                                                        alpha:1.0]);
    /* Click-through window owned by the grab owner, over B_main and away from
     * A_main/A_popup.  It must not count as an owner window for modal grabs. */
    ProbeWindow *winGhost =
        make_probe_window(NSMakeRect(640.0, 250.0, 180.0, 100.0), NSFloatingWindowLevel, @"A_ghost",
                          [NSColor colorWithCalibratedRed:0.45 green:0.25 blue:0.70 alpha:1.0]);
    [winGhost setIgnoresMouseEvents:YES];
    usleep(120000);

    int dismissTok = NOTIFY_TOKEN_INVALID;
    if (notify_register_check(kSLSInputGrabDismissedNotification, &dismissTok) ==
            NOTIFY_STATUS_OK &&
        dismissTok != NOTIFY_TOKEN_INVALID) {
        int prime = 0;
        (void)notify_check(dismissTok, &prime);
    }

    CGSWindowID popupWid = (CGSWindowID)[winPopup windowNumber];
    int grabRc = SLSAcquireInputGrab(SLSMainConnectionID(), popupWid, flags);
    probe_log("READY_A pid=%d popup_wid=%u main_wid=%ld flags=%u grab_rc=%d\n", (int)getpid(),
              popupWid, (long)[winMain windowNumber], flags, grabRc);

    ProbeMonitor *mon = [[ProbeMonitor alloc] initWithDismissToken:dismissTok
                                                           grabWid:popupWid
                                                           hasGrab:(grabRc == 0)];
    [NSTimer scheduledTimerWithTimeInterval:0.03
                                     target:mon
                                   selector:@selector(tick:)
                                   userInfo:nil
                                    repeats:YES];
    [app run];
    if (dismissTok != NOTIFY_TOKEN_INVALID)
        (void)notify_cancel(dismissTok);
    [winGhost orderOut:nil];
    [winPopup orderOut:nil];
    [winMain orderOut:nil];
    [winGhost release];
    [winPopup release];
    [winMain release];
    [mon release];
    [pool release];
    return (grabRc == 0) ? 0 : 1;
}

static int run_app_a_rect_mode(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSApplication *app = [NSApplication sharedApplication];
    [app setActivationPolicy:NSApplicationActivationPolicyRegular];
    [app finishLaunching];

    ProbeWindow *winRect =
        make_probe_window(NSMakeRect(200.0, 200.0, 700.0, 400.0), NSFloatingWindowLevel, @"A_rect",
                          [NSColor colorWithCalibratedRed:0.65 green:0.20 blue:0.60 alpha:1.0]);
    usleep(120000);
    CGSWindowID wid = (CGSWindowID)[winRect windowNumber];
    /* Left 250px interactive ([200,450)), right 450px excluded ([450,900) over B_main). */
    int rc = SLSSetWindowInputRect(SLSMainConnectionID(), wid, CGRectMake(0.0, 0.0, 250.0, 400.0));
    probe_log("READY_RECT pid=%d wid=%u rect_rc=%d\n", (int)getpid(), wid, rc);

    ProbeMonitor *mon = [[ProbeMonitor alloc] initWithDismissToken:NOTIFY_TOKEN_INVALID
                                                           grabWid:0u
                                                           hasGrab:NO];
    [NSTimer scheduledTimerWithTimeInterval:0.03
                                     target:mon
                                   selector:@selector(tick:)
                                   userInfo:nil
                                    repeats:YES];
    [app run];
    [winRect orderOut:nil];
    [winRect release];
    [mon release];
    [pool release];
    return (rc == 0) ? 0 : 1;
}

static int run_app_a_clickthrough_mode(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSApplication *app = [NSApplication sharedApplication];
    [app setActivationPolicy:NSApplicationActivationPolicyRegular];
    [app finishLaunching];

    ProbeWindow *winGhost =
        make_probe_window(NSMakeRect(640.0, 250.0, 180.0, 100.0), NSFloatingWindowLevel, @"A_ghost",
                          [NSColor colorWithCalibratedRed:0.45 green:0.25 blue:0.70 alpha:1.0]);
    [winGhost setIgnoresMouseEvents:YES];
    usleep(120000);
    probe_log("READY_CT pid=%d ghost_wid=%ld\n", (int)getpid(), (long)[winGhost windowNumber]);

    ProbeMonitor *mon = [[ProbeMonitor alloc] initWithDismissToken:NOTIFY_TOKEN_INVALID
                                                           grabWid:0u
                                                           hasGrab:NO];
    [NSTimer scheduledTimerWithTimeInterval:0.03
                                     target:mon
                                   selector:@selector(tick:)
                                   userInfo:nil
                                    repeats:YES];
    [app run];
    [winGhost orderOut:nil];
    [winGhost release];
    [mon release];
    [pool release];
    return 0;
}

static int run_drag_source_mode(int x, int y) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    (void)[NSApplication sharedApplication];
    NSPasteboard *pb = [NSPasteboard pasteboardWithName:NSPasteboardNameDrag];
    [pb clearContents];
    NSPasteboardItem *item = [[[NSPasteboardItem alloc] init] autorelease];
    [item setString:@"click-through-drag" forType:NSPasteboardTypeString];
    BOOL wrote = [pb writeObjects:[NSArray arrayWithObject:item]];
    CGSConnectionID cid = SLSMainConnectionID();
    uint32_t sid = 0;
    int rc = (cid != 0 && wrote) ? SLSDragBegin(cid, 0, "Apple CFPasteboard drag", 1u, x, y, NULL,
                                                48, 48, 24, 24, &sid)
                                 : -1;
    probe_log("DRAG_SOURCE begin rc=%d sid=%u at=(%d,%d) wrote=%d\n", rc, sid, x, y, wrote ? 1 : 0);
    usleep(500000);
    int drop_rc = (sid != 0) ? SLSDragDrop(cid, sid, x, y) : -1;
    probe_log("DRAG_SOURCE drop rc=%d\n", drop_rc);
    usleep(700000);
    SLSDragState st;
    memset(&st, 0, sizeof(st));
    int qrc = SLSDragQueryState(cid, &st);
    probe_log("DRAG_SOURCE state q=%d active=%u target_wid=%u accepted_op=%u events_sent=%u\n", qrc,
              st.active, st.target_wid, st.accepted_op, st.events_sent);
    [pool release];
    return (rc == 0 && drop_rc == 0) ? 0 : 1;
}

static int run_shield_mode(void) {
    CGSConnectionID cid = SLSMainConnectionID();
    if (!cid)
        return 1;
    CGRect rect = CGRectMake(0.0, 0.0, 1280.0, 800.0);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&rect, &rgn) != 0 || !rgn)
        return 2;
    CGSWindowID wid = 0;
    if (SLSNewWindow(cid, 2, 0.0f, 0.0f, rgn, &wid) != 0 || wid == 0) {
        SLSReleaseRegion(rgn);
        return 3;
    }
    SLSReleaseRegion(rgn);

    int w = 1280, h = 800, bpe = 4, bpr = w * bpe;
    int32_t pf = (int32_t)'BGRA';
    CFNumberRef cfW = CFNumberCreate(NULL, kCFNumberIntType, &w);
    CFNumberRef cfH = CFNumberCreate(NULL, kCFNumberIntType, &h);
    CFNumberRef cfBpe = CFNumberCreate(NULL, kCFNumberIntType, &bpe);
    CFNumberRef cfBpr = CFNumberCreate(NULL, kCFNumberIntType, &bpr);
    CFNumberRef cfPf = CFNumberCreate(NULL, kCFNumberSInt32Type, &pf);
    const void *keys[5] = {kIOSurfaceWidth, kIOSurfaceHeight, kIOSurfaceBytesPerElement,
                           kIOSurfaceBytesPerRow, kIOSurfacePixelFormat};
    const void *vals[5] = {cfW, cfH, cfBpe, cfBpr, cfPf};
    CFDictionaryRef props = CFDictionaryCreate(NULL, keys, vals, 5, &kCFTypeDictionaryKeyCallBacks,
                                               &kCFTypeDictionaryValueCallBacks);
    IOSurfaceRef surf = IOSurfaceCreate(props);
    CFRelease(props);
    CFRelease(cfW);
    CFRelease(cfH);
    CFRelease(cfBpe);
    CFRelease(cfBpr);
    CFRelease(cfPf);
    if (surf != NULL)
        (void)SLSSetWindowSurface(cid, wid, surf);
    (void)SLSSetWindowLevel(cid, wid, CA_SHIELDING_WINDOW_LEVEL);
    (void)SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);
    probe_log("SHIELD_UP pid=%d wid=%u\n", (int)getpid(), wid);
    while (!g_stop)
        usleep(30000);
    (void)SLSOrderWindow(cid, wid, kCGSOrderOut, 0);
    (void)SLSReleaseWindow(cid, wid);
    if (surf != NULL)
        CFRelease(surf);
    probe_log("SHIELD_DOWN wid=%u\n", wid);
    return 0;
}

static int run_notify_state_mode(const char *topic) {
    if (topic == NULL || topic[0] == '\0')
        return 2;
    int tok = NOTIFY_TOKEN_INVALID;
    if (notify_register_check(topic, &tok) != NOTIFY_STATUS_OK || tok == NOTIFY_TOKEN_INVALID) {
        fprintf(stderr, "notify_register_check failed for %s\n", topic);
        return 1;
    }
    uint64_t state = 0;
    uint32_t rc = notify_get_state(tok, &state);
    (void)notify_cancel(tok);
    if (rc != NOTIFY_STATUS_OK) {
        fprintf(stderr, "notify_get_state failed for %s\n", topic);
        return 1;
    }
    printf("STATE %s=%llu\n", topic, (unsigned long long)state);
    return 0;
}

int main(int argc, char **argv) {
    const char *mode = NULL;
    const char *log_path = NULL;
    const char *topic = NULL;
    uint32_t flags = 0u;
    int drag_x = 0, drag_y = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            mode = argv[++i];
        } else if (strcmp(argv[i], "--log") == 0 && i + 1 < argc) {
            log_path = argv[++i];
        } else if (strcmp(argv[i], "--flags") == 0 && i + 1 < argc) {
            flags = (uint32_t)strtoul(argv[++i], NULL, 0);
        } else if (strcmp(argv[i], "--topic") == 0 && i + 1 < argc) {
            topic = argv[++i];
        } else if (strcmp(argv[i], "--x") == 0 && i + 1 < argc) {
            drag_x = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--y") == 0 && i + 1 < argc) {
            drag_y = atoi(argv[++i]);
        }
    }

    if (mode == NULL) {
        fprintf(stderr,
                "usage: %s --mode "
                "<unit|app_b|app_a_grab|app_a_rect|app_a_clickthrough|drag_source|shield|"
                "notify_state>\n",
                argv[0]);
        return 2;
    }

    signal(SIGTERM, on_term_signal);
    signal(SIGINT, on_term_signal);

    if (log_path != NULL && log_path[0] != '\0') {
        g_log_fp = fopen(log_path, "a");
        if (g_log_fp == NULL) {
            perror("fopen log");
            return 2;
        }
    }

    int rc = 2;
    if (strcmp(mode, "unit") == 0) {
        rc = run_unit_mode();
    } else if (strcmp(mode, "app_b") == 0) {
        rc = run_app_b_mode();
    } else if (strcmp(mode, "app_a_grab") == 0) {
        rc = run_app_a_grab_mode(flags);
    } else if (strcmp(mode, "app_a_rect") == 0) {
        rc = run_app_a_rect_mode();
    } else if (strcmp(mode, "app_a_clickthrough") == 0) {
        rc = run_app_a_clickthrough_mode();
    } else if (strcmp(mode, "drag_source") == 0) {
        rc = run_drag_source_mode(drag_x, drag_y);
    } else if (strcmp(mode, "shield") == 0) {
        rc = run_shield_mode();
    } else if (strcmp(mode, "notify_state") == 0) {
        rc = run_notify_state_mode(topic);
    } else {
        fprintf(stderr, "unknown mode: %s\n", mode);
    }

    if (g_log_fp != NULL)
        fclose(g_log_fp);
    return rc;
}
