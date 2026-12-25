/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSAccessibilityCustomAction. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        __block int ran = 0;
        NSAccessibilityCustomAction *handler =
            [[NSAccessibilityCustomAction alloc] initWithName:@"Toggle"
                                                      handler:^BOOL {
                                                          ran++;
                                                          return YES;
                                                      }];
        check(handler != nil, "handler_init_non_nil");
        check([handler.name isEqualToString:@"Toggle"], "handler_name");
        check(handler.handler != nil, "handler_stored");
        check(handler.target == nil && handler.selector == NULL, "handler_no_target_selector");
        check(handler.handler(), "handler_invoked");
        check(ran == 1, "handler_ran_once");

        NSObject *target = [[NSObject alloc] init];
        NSAccessibilityCustomAction *action =
            [[NSAccessibilityCustomAction alloc] initWithName:@"Delete"
                                                       target:target
                                                     selector:@selector(copy)];
        check([action.name isEqualToString:@"Delete"], "target_name");
        check(action.target == target, "target_stored");
        check(action.selector == @selector(copy), "selector_stored");
        check(action.handler == nil, "target_no_handler");

        action.name = @"Remove";
        check([action.name isEqualToString:@"Remove"], "name_settable");
        NSAccessibilityCustomAction *other =
            [[NSAccessibilityCustomAction alloc] initWithName:@"Remove"
                                                      handler:^BOOL {
                                                          return NO;
                                                      }];
        check(![action isEqual:other], "identity_equality_default");
    }
    check(appkit_type_encoding_matches([NSAccessibilityCustomAction class],
                                       "NSAccessibilityCustomAction"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nsaccessibilitycustomaction_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
