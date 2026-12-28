/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * EdenOS-specific CoreGraphics event fallback behavior (#183):
 * event taps return NULL and post-event access is false until server
 * event-tap delivery is wired (issue #401).
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CGGeometry.h>
#include <CoreGraphics/CGEvent.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int g_fails = 0;
static void ck(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) g_fails++;
}

static CGEventRef dummy_tap(CGEventTapProxy proxy, CGEventType type,
                            CGEventRef event, void *info) {
    (void)proxy; (void)type; (void)info;
    return event;
}

int main(void) {
    setbuf(stdout, NULL);
    ck("preflight_post_false", CGPreflightPostEventAccess() ? 1 : 0, 0);
    ck("request_post_false", CGRequestPostEventAccess() ? 1 : 0, 0);

    CGEventMask mask = CGEventMaskBit(kCGEventKeyDown);
    ck("tap_create_null",
       CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap,
                        kCGEventTapOptionDefault, mask, dummy_tap, NULL) == NULL ? 1 : 0, 1);
    ck("tap_create_listen_null",
       CGEventTapCreate(kCGSessionEventTap, kCGHeadInsertEventTap,
                        kCGEventTapOptionListenOnly, mask, dummy_tap, NULL) == NULL ? 1 : 0, 1);
    uint32_t psn[2] = {0, (uint32_t)getpid()};
    ck("tap_create_psn_null",
       CGEventTapCreateForPSN(psn, kCGHeadInsertEventTap,
                              kCGEventTapOptionDefault, mask, dummy_tap, NULL) == NULL ? 1 : 0, 1);
    ck("tap_create_pid_null",
       CGEventTapCreateForPid(getpid(), kCGHeadInsertEventTap,
                              kCGEventTapOptionDefault, mask, dummy_tap, NULL) == NULL ? 1 : 0, 1);
    ck("tap_create_pid0_null",
       CGEventTapCreateForPid(0, kCGHeadInsertEventTap,
                              kCGEventTapOptionDefault, mask, dummy_tap, NULL) == NULL ? 1 : 0, 1);
    ck("tap_enable_null_is_enabled", CGEventTapIsEnabled(NULL) ? 1 : 0, 0);
    CGEventTapEnable(NULL, true);
    CGEventTapPostEvent(NULL, NULL);

    CGEventTapInformation info;
    memset(&info, 0, sizeof(info));
    uint32_t count = 99;
    CGError e = CGGetEventTapList(1, &info, &count);
    ck("tap_list_error", (long)e, (long)kCGErrorSuccess);
    ck("tap_list_count", (long)count, 0);

    CGEventRef ev = CGEventCreateMouseEvent(NULL, kCGEventMouseMoved,
                                            CGPointMake(10, 10), kCGMouseButtonLeft);
    ck("event_create", ev != NULL ? 1 : 0, 1);
    if (ev != NULL) {
        ck("event_type", (long)CGEventGetType(ev), (long)kCGEventMouseMoved);
        CGEventPostToPid(getpid(), ev);
        CGEventPostToPid(0, ev);
        CGEventPost(kCGSessionEventTap, ev);
        CFRelease(ev);
    }
    ck("post_order_done", 1, 1);

    printf("FAILS=%d\n", g_fails);
    printf("BEHISTUN-ISSUE183-EDEN-CGEVENT-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
