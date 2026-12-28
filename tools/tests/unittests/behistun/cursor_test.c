/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * EdenOS-specific cursor visibility effect test (#183).
 *
 * The host-parity probe checks only the CGDisplayHideCursor /
 * CGDisplayShowCursor return codes because macOS's deprecated
 * CGCursorIsVisible() is not a reliable hide/show oracle.  This EdenOS-only
 * helper is driven by the gate around real compositor screenshots:
 *   hide-wait-show [secs]: one process hides the cursor, waits so the gate
 *                          can capture the hidden framebuffer, then shows it
 *                          again in the same process.
 *   hide-hold:             hide the cursor and stay alive until the gate
 *                          kills the process; the pointer must come back
 *                          when that client disconnects.
 *   hide / show:           issue one hide or show call and exit.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef unsigned int CGDirectDisplayID;
typedef int32_t CGError;
#define kCGNullDirectDisplay 0u
#define kCGErrorSuccess 0

extern CGError CGDisplayHideCursor(CGDirectDisplayID display);
extern CGError CGDisplayShowCursor(CGDirectDisplayID display);

static int g_fails = 0;
static void ck(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) g_fails++;
}

int main(int argc, char **argv) {
    setbuf(stdout, NULL);
    if (argc < 2) {
        fprintf(stderr, "usage: %s hide-wait-show [secs] | hide-hold | hide | show\n", argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "hide-wait-show") == 0) {
        int wait_secs = argc >= 3 ? atoi(argv[2]) : 3;
        if (wait_secs < 1)
            wait_secs = 1;
        CGError hide_rc = CGDisplayHideCursor(kCGNullDirectDisplay);
        ck("hide_rc", (long)hide_rc, (long)kCGErrorSuccess);
        printf("CURSOR_STATE=hidden\n");
        printf("BEHISTUN-ISSUE183-EDEN-CURSOR-HIDDEN\n");
        sleep((unsigned)wait_secs);
        CGError show_rc = CGDisplayShowCursor(kCGNullDirectDisplay);
        ck("show_rc", (long)show_rc, (long)kCGErrorSuccess);
        printf("CURSOR_STATE=shown\n");
    } else if (strcmp(argv[1], "hide-hold") == 0) {
        CGError hide_rc = CGDisplayHideCursor(kCGNullDirectDisplay);
        ck("hide_rc", (long)hide_rc, (long)kCGErrorSuccess);
        printf("CURSOR_STATE=hidden\n");
        printf("BEHISTUN-ISSUE183-EDEN-CURSOR-HIDDEN\n");
        for (;;)
            sleep(60);
    } else if (strcmp(argv[1], "hide") == 0) {
        CGError hide_rc = CGDisplayHideCursor(kCGNullDirectDisplay);
        ck("hide_rc", (long)hide_rc, (long)kCGErrorSuccess);
    } else if (strcmp(argv[1], "show") == 0) {
        CGError show_rc = CGDisplayShowCursor(kCGNullDirectDisplay);
        ck("show_rc", (long)show_rc, (long)kCGErrorSuccess);
    } else {
        fprintf(stderr, "usage: %s hide-wait-show [secs] | hide-hold | hide | show\n", argv[0]);
        return 2;
    }
    printf("FAILS=%d\n", g_fails);
    printf("BEHISTUN-ISSUE183-EDEN-CURSOR-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
