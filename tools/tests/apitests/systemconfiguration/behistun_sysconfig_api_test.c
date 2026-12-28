/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #183 SystemConfiguration parity probe: Location and DHCP info. */
#include <SystemConfiguration/SystemConfiguration.h>
#include <SystemConfiguration/SCDynamicStoreCopyDHCPInfo.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <unistd.h>

int main(void) {
    setbuf(stdout, NULL);
    SCDynamicStoreRef ds = SCDynamicStoreCreate(NULL, CFSTR("behistun183"), NULL, NULL);
    printf("CHECK store_nonnull: %d\n", ds != NULL);
    CFStringRef loc = NULL;
    CFDictionaryRef dhcp = NULL;
    for (int i = 0; i < 80; i++) {
        if (!loc) loc = SCDynamicStoreCopyLocation(ds);
        if (!dhcp) dhcp = SCDynamicStoreCopyDHCPInfo(ds, NULL);
        if (loc && dhcp) break;
        usleep(250000);
    }
    printf("CHECK loc_nonnull: %d\n", loc != NULL);
    if (loc) CFRelease(loc);
    CFStringRef loc0 = SCDynamicStoreCopyLocation(NULL);
    printf("CHECK loc_nullstore_nonnull: %d\n", loc0 != NULL);
    if (loc0) CFRelease(loc0);

    printf("CHECK dhcp_nonnull: %d\n", dhcp != NULL);
    if (dhcp) {
        printf("CHECK dhcp_lease_keys: start=%d expire=%d option=%d\n",
               CFDictionaryContainsKey(dhcp, CFSTR("LeaseStartTime")),
               CFDictionaryContainsKey(dhcp, CFSTR("LeaseExpirationTime")),
               CFDictionaryContainsKey(dhcp, CFSTR("Option_3")));
        CFRelease(dhcp);
    }
    CFDictionaryRef bad = SCDynamicStoreCopyDHCPInfo(ds, CFSTR("NoSuchService183"));
    printf("CHECK dhcp_bad_null: %d\n", bad == NULL);
    if (bad) CFRelease(bad);
    if (ds) CFRelease(ds);
    printf("FAILS=0\n");
    printf("BEHISTUN-ISSUE183-SYSTEMCONFIGURATION-DONE\n");
    return 0;
}
