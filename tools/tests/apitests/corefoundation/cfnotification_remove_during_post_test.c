/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #317: an observer removed and freed during delivery is not called. */
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>

static int g_checks = 0, g_fails = 0;
static void check(const char *name, int ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

typedef struct {
    int magic;
} obs_token_t;
static int g_hits1, g_hits2;
static void *g_second;
static CFNotificationCenterRef g_center;
static CFStringRef g_name;

static void second_cb(CFNotificationCenterRef c, void *observer, CFNotificationName n,
                      const void *object, CFDictionaryRef userInfo) {
    (void)c;
    (void)observer;
    (void)n;
    (void)object;
    (void)userInfo;
    g_hits2++;
}

static void first_cb(CFNotificationCenterRef c, void *observer, CFNotificationName n,
                     const void *object, CFDictionaryRef userInfo) {
    (void)observer;
    (void)n;
    (void)object;
    (void)userInfo;
    g_hits1++;
    CFNotificationCenterRemoveObserver(c, g_second, g_name, NULL);
    free(g_second);
    g_second = NULL;
}

int main(void) {
    g_center = CFNotificationCenterGetLocalCenter();
    g_name =
        CFStringCreateWithCString(kCFAllocatorDefault, "org.eden.test.317", kCFStringEncodingUTF8);
    obs_token_t *o1 = (obs_token_t *)malloc(sizeof(*o1));
    g_second = malloc(sizeof(obs_token_t));
    if (!o1 || !g_second) {
        fprintf(stderr, "malloc failed\n");
        free(o1);
        free(g_second);
        CFRelease(g_name);
        return 1;
    }
    o1->magic = 0x1111;
    ((obs_token_t *)g_second)->magic = 0x2222;
    CFNotificationCenterAddObserver(g_center, o1, first_cb, g_name, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(g_center, g_second, second_cb, g_name, NULL,
                                    CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterPostNotification(g_center, g_name, NULL, NULL, true);
    check("first_observer_called", g_hits1 == 1);
    check("removed_observer_not_called", g_hits2 == 0);
    CFNotificationCenterRemoveEveryObserver(g_center, o1);
    free(o1);
    CFRelease(g_name);
    printf("CHECKS=%d\nFAILS=%d\nCF-NOTIFICATION-REMOVE-DURING-POST-PROBE-DONE\n", g_checks,
           g_fails);
    return g_fails == 0 ? 0 : 1;
}
