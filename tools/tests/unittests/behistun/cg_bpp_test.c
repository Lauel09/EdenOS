/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 * EdenOS-specific CGDisplayBitsPerPixel behavior (#183): real main display
 * depth, zero for unknown displays instead of a fabricated 32.
 */
#include <stddef.h>
#include <stdio.h>

typedef unsigned int CGDirectDisplayID;
extern CGDirectDisplayID CGMainDisplayID(void);
extern size_t CGDisplayBitsPerPixel(CGDirectDisplayID display);

static int g_fails = 0;
static void ck(const char *key, long got, long want) {
    printf("CHECK %s: %ld\n", key, got);
    if (got != want) g_fails++;
}

int main(void) {
    setbuf(stdout, NULL);
    CGDirectDisplayID maind = CGMainDisplayID();
    ck("main_nonzero", maind != 0 ? 1 : 0, 1);
    ck("main_bpp_32", (long)CGDisplayBitsPerPixel(maind), 32);
    ck("zero_display_bpp_zero", (long)CGDisplayBitsPerPixel(0), 0);
    ck("unknown_display_bpp_zero", (long)CGDisplayBitsPerPixel(0xdeadbeef), 0);
    printf("FAILS=%d\n", g_fails);
    printf("BEHISTUN-ISSUE183-EDEN-CGBPP-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
