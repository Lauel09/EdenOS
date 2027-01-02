// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// Unit test for SCNetworkReachability edge cases (#343, #344, #345).

#include <CoreFoundation/CoreFoundation.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <stdio.h>

static int g_fails = 0;

static void check(const char *name, int ok) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok)
        g_fails++;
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

    printf("FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
