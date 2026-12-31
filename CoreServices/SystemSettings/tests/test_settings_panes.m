/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit tests for System Settings pane helpers (Issue #508).
 */

#import <Foundation/Foundation.h>
#import <stdio.h>
#import <string.h>

#import "../SSBackend.h"

static int g_checks = 0;
static int g_failures = 0;

static void check_bool(const char *name, BOOL cond) {
    g_checks++;
    if (!cond) {
        g_failures++;
        fprintf(stderr, "FAIL: %s\n", name);
    }
}

static void check_eq_str(const char *name, NSString *got, NSString *want) {
    g_checks++;
    if (!got || ![got isEqualToString:want]) {
        g_failures++;
        fprintf(stderr, "FAIL: %s (got='%s', want='%s')\n", name, got ? [got UTF8String] : "(null)",
                want ? [want UTF8String] : "(null)");
    }
}

static void check_eq_int(const char *name, NSInteger got, NSInteger want) {
    g_checks++;
    if (got != want) {
        g_failures++;
        fprintf(stderr, "FAIL: %s (got=%ld, want=%ld)\n", name, (long)got, (long)want);
    }
}

int main(void) {
    @autoreleasepool {
        /* Clock sample formatting (2026-01-03 14:05:09 UTC -> Sat) */
        NSDate *fixed = [NSDate dateWithTimeIntervalSince1970:1767449109];
        NSTimeZone *utc = [NSTimeZone timeZoneWithName:@"UTC"];
        check_eq_str("clock 12h day",
                     [SSBackend formatClockSampleFor24Hour:NO
                                               showSeconds:NO
                                             showDayOfWeek:YES
                                                      date:fixed
                                                  timeZone:utc],
                     @"Sat 2:05 PM");
        check_eq_str("clock 24h sec day",
                     [SSBackend formatClockSampleFor24Hour:YES
                                               showSeconds:YES
                                             showDayOfWeek:YES
                                                      date:fixed
                                                  timeZone:utc],
                     @"Sat 14:05:09");
        check_eq_str("clock 24h no day",
                     [SSBackend formatClockSampleFor24Hour:YES
                                               showSeconds:NO
                                             showDayOfWeek:NO
                                                      date:fixed
                                                  timeZone:utc],
                     @"14:05");
        check_eq_str("clock 12h sec no day",
                     [SSBackend formatClockSampleFor24Hour:NO
                                               showSeconds:YES
                                             showDayOfWeek:NO
                                                      date:fixed
                                                  timeZone:utc],
                     @"2:05:09 PM");

        /* Clock default values sanity */
        check_bool("clock 12h sec day",
                   [[SSBackend formatClockSampleFor24Hour:NO
                                              showSeconds:YES
                                            showDayOfWeek:YES
                                                     date:fixed
                                                 timeZone:utc] isEqualToString:@"Sat 2:05:09 PM"]);
        check_bool("clock 24h sec no day",
                   [[SSBackend formatClockSampleFor24Hour:YES
                                              showSeconds:YES
                                            showDayOfWeek:NO
                                                     date:fixed
                                                 timeZone:utc] isEqualToString:@"14:05:09"]);

        printf("test_settings_panes: %d checks, %d failures\n", g_checks, g_failures);
    }
    return g_failures == 0 ? 0 : 1;
}
