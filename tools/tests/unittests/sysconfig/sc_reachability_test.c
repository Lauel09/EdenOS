// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// Unit test for SCNetworkReachability edge cases (#343, #344, #345).

#include <CoreFoundation/CoreFoundation.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <dispatch/dispatch.h>
#include <stdio.h>

static int g_fails = 0;

static void check(const char *name, int ok) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok)
        g_fails++;
}

static void dummy_reach_cb(SCNetworkReachabilityRef target, SCNetworkReachabilityFlags flags,
                           void *info) {
    (void)target;
    (void)flags;
    (void)info;
}

int main(void) {
    /* #343: an unresolvable hostname must report 0 flags (not reachable). */
    SCNetworkReachabilityRef bad =
        SCNetworkReachabilityCreateWithName(NULL, "nonexistent.edenos.test.invalid");
    check("reach_invalid_name_created", bad != NULL);
    if (bad != NULL) {
        SCNetworkReachabilityFlags flags = kSCNetworkReachabilityFlagsReachable;
        Boolean ok = SCNetworkReachabilityGetFlags(bad, &flags);
        check("reach_invalid_name_ok", ok == TRUE);
        check("reach_invalid_name_not_reachable",
              (flags & kSCNetworkReachabilityFlagsReachable) == 0 && flags == 0);
        CFRelease(bad);
    }

    /* Valid loopback name must still resolve as reachable, local, direct. */
    SCNetworkReachabilityRef lo = SCNetworkReachabilityCreateWithName(NULL, "localhost");
    check("reach_localhost_created", lo != NULL);
    if (lo != NULL) {
        SCNetworkReachabilityFlags flags = 0;
        Boolean ok = SCNetworkReachabilityGetFlags(lo, &flags);
        check("reach_localhost_ok", ok == TRUE);
        check("reach_localhost_flags",
              (flags & kSCNetworkReachabilityFlagsReachable) != 0 &&
                  (flags & kSCNetworkReachabilityFlagsIsLocalAddress) != 0 &&
                  (flags & kSCNetworkReachabilityFlagsIsDirect) != 0);
        CFRelease(lo);
    }

    /* #344: rapid schedule/unschedule/release on a dispatch queue must not UAF. */
    dispatch_queue_t q =
        dispatch_queue_create("org.edenos.test.reachability.teardown", DISPATCH_QUEUE_CONCURRENT);
    int teardown_ok = (q != NULL);
    for (int i = 0; teardown_ok && i < 200; i++) {
        SCNetworkReachabilityRef r = SCNetworkReachabilityCreateWithName(NULL, "localhost");
        if (r == NULL) {
            teardown_ok = 0;
            break;
        }
        SCNetworkReachabilityContext ctx = {0, NULL, NULL, NULL, NULL};
        SCNetworkReachabilitySetCallback(r, dummy_reach_cb, &ctx);
        SCNetworkReachabilitySetDispatchQueue(r, q);
        SCNetworkReachabilitySetDispatchQueue(r, NULL);
        CFRelease(r);
    }
    if (q != NULL) {
        dispatch_barrier_sync(q, ^{
                              });
        dispatch_release(q);
    }
    check("reach_teardown_no_uaf", teardown_ok);

    printf("FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
