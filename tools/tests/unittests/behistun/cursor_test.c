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
 *   hide: hide the cursor with CGDisplayHideCursor and report its result.
 *   show: show the cursor with CGDisplayShowCursor and report its result.
 * The gate captures the framebuffer before, during and after these calls and
 * checks that the cursor pixels really disappear and come back.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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
    if (argc < 2 || (strcmp(argv[1], "hide") != 0 && strcmp(argv[1], "show") != 0)) {
        fprintf(stderr, "usage: %s hide|show\n", argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "hide") == 0) {
        CGError rc = CGDisplayHideCursor(kCGNullDirectDisplay);
        ck("hide_rc", (long)rc, (long)kCGErrorSuccess);
    } else {
        CGError rc = CGDisplayShowCursor(kCGNullDirectDisplay);
        ck("show_rc", (long)rc, (long)kCGErrorSuccess);
    }
    printf("FAILS=%d\n", g_fails);
    printf("BEHISTUN-ISSUE183-EDEN-CURSOR-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
