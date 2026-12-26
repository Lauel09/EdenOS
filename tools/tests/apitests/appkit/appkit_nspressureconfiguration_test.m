/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSPressureConfiguration behavior storage. */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSPressureConfiguration *plain = [[NSPressureConfiguration alloc] init];
        check(plain.pressureBehavior == NSPressureBehaviorPrimaryDefault,
              "plain_init_primary_default");

        NSPressureConfiguration *deep = [[NSPressureConfiguration alloc]
            initWithPressureBehavior:NSPressureBehaviorPrimaryDeepClick];
        check(deep.pressureBehavior == NSPressureBehaviorPrimaryDeepClick, "deep_click_stored");

        NSPressureConfiguration *accelerator = [[NSPressureConfiguration alloc]
            initWithPressureBehavior:NSPressureBehaviorPrimaryAccelerator];
        check(accelerator.pressureBehavior == NSPressureBehaviorPrimaryAccelerator,
              "accelerator_stored");

        [deep set];
        check(deep.pressureBehavior == NSPressureBehaviorPrimaryDeepClick,
              "set_preserves_behavior");
    }
    printf("SUMMARY appkit_nspressureconfiguration_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
