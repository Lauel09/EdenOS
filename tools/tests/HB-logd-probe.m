/* SPDX-License-Identifier: MPL-2.0 */
/* HB-logd-probe.m: In-guest verification probe exercising os_log_create,
 * os_log_info, os_log_error, os_signpost_event_emit, and NSLog.
 */

#import <Foundation/Foundation.h>
#include <os/log.h>
#include <os/signpost.h>
#include <stdio.h>
#include <unistd.h>

int main(void) {
    @autoreleasepool {
        pid_t pid = getpid();
        printf("HB_LOGD_PROBE_PID=%d\n", (int)pid);
        fflush(stdout);

        os_log_t net_log = os_log_create("com.eden.test", "net");
        os_log_info(net_log, "eden-info-ping pid=%d", (int)pid);
        os_log_error(net_log, "eden-error-boom code=%d", 503);

        os_signpost_id_t spid = os_signpost_id_generate(net_log);
        os_signpost_event_emit(net_log, spid, "net_handshake", "latency_ms=%d", 12);

        NSLog(@"eden-nslog-hello pid=%d", (int)pid);
        fflush(stdout);
        fflush(stderr);
    }
    return 0;
}
