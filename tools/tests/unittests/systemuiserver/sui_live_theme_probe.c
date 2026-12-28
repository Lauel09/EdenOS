/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: EdenOS Contributors
 * Contributor email: contributors@edenos.org
 * Year: 2026
 */
/*
 * Guest helper for HB-SUI-menubar-theme-gate.sh. Applies an appearance change
 * the same way System Settings does (AppleInterfaceStyle, SkyLight appearance,
 * themeChanged, delayed distributed notification), as the desktop user.
 *
 * Usage: sui-live-theme-probe <dark:0|1> [immediate:0|1]
 */
#include <CoreFoundation/CoreFoundation.h>
#include "SkyLight/SkyLight.h"
#include <grp.h>
#include <notify.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <dark:0|1> [immediate:0|1]\n", argv[0]);
        return 2;
    }
    if (getuid() == 0 && getenv("SUI_THEME_PROBE_AS_EDEN") == NULL) {
        if (setenv("SUI_THEME_PROBE_AS_EDEN", "1", 1) != 0 || setgid(20) != 0 ||
            setgroups(0, NULL) != 0 || setuid(501) != 0) {
            perror("drop to desktop user");
            return 1;
        }
        setenv("HOME", "/Users/eden", 1);
        setenv("USER", "eden", 1);
        setenv("LOGNAME", "eden", 1);
        execv(argv[0], argv);
        perror("execv");
        return 1;
    }
    int dark = atoi(argv[1]) ? 1 : 0;
    int immediate = (argc >= 3 && atoi(argv[2]) != 0) ? 1 : 0;
    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), dark ? (CFTypeRef)CFSTR("Dark") : NULL,
                          kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                          kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
    CGSConnectionID cid = SLSMainConnectionID();
    if (cid != 0)
        (void)SLSSetAppearanceMode(cid, dark);
    notify_post("org.edenos.harmony.themeChanged");
    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    if (dist != NULL) {
        CFNotificationCenterPostNotification(dist, CFSTR("AppleInterfaceThemeChangedNotification"),
                                             NULL, NULL, immediate ? true : false);
    }
    printf("toggled dark=%d\n", dark);
    return 0;
}
