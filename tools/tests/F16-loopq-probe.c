// SPDX-License-Identifier: MPL-2.0
// Does libdispatch run queue blocks while the process runs a CFRunLoop
// (no dispatch_main)? Serial queue and main queue, 2s deadline each.

#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <stdio.h>

static volatile int g_serial_ran = 0;
static volatile int g_main_ran = 0;

int main(void) {
    dispatch_queue_t q = dispatch_queue_create("com.eden.f16.loopq", DISPATCH_QUEUE_SERIAL);
    dispatch_async(q, ^{
        printf("Q-BLOCK-RAN\n");
        fflush(stdout);
        g_serial_ran = 1;
    });
    dispatch_async(dispatch_get_main_queue(), ^{
        printf("MAINQ-BLOCK-RAN\n");
        fflush(stdout);
        g_main_ran = 1;
    });
    double deadline = CFAbsoluteTimeGetCurrent() + 2.0;
    while ((!g_serial_ran || !g_main_ran) && CFAbsoluteTimeGetCurrent() < deadline)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, true);
    printf("LOOPQ-DONE serial=%d main=%d\n", g_serial_ran, g_main_ran);
    return (g_serial_ran && g_main_ran) ? 0 : 3;
}
