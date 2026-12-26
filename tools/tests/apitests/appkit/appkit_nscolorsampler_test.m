/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSColorSampler construction and async contract. */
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
        NSColorSampler *sampler = [[NSColorSampler alloc] init];
        check(sampler != nil, "init_non_nil");
        check([sampler isKindOfClass:[NSColorSampler class]], "init_class");
        check([sampler respondsToSelector:@selector(showSamplerWithSelectionHandler:)],
              "responds_show_sampler");
        check([NSColorSampler instancesRespondToSelector:NSSelectorFromString(@"selectedColor:")],
              "responds_selected_color");

        __block int calls = 0;
        [sampler showSamplerWithSelectionHandler:^(NSColor *color) {
            (void)color;
            calls++;
        }];
        check(calls == 0, "show_does_not_invoke_synchronously");
        check(calls == 0, "handler_remains_queued");
    }
    printf("SUMMARY appkit_nscolorsampler_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
