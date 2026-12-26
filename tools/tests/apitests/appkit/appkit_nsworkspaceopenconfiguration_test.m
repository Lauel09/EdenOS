/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSWorkspaceOpenConfiguration. */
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
        NSWorkspaceOpenConfiguration *config = [NSWorkspaceOpenConfiguration configuration];
        check(config != nil, "factory_non_nil");
        check([config isKindOfClass:[NSWorkspaceOpenConfiguration class]], "factory_class");
        check(config.promptsUserIfNeeded, "default_prompts_yes");
        check(config.addsToRecentItems, "default_adds_recent_yes");
        check(config.activates, "default_activates_yes");
        check(!config.hides, "default_hides_no");
        check(!config.hidesOthers, "default_hides_others_no");
        check(![config isForPrinting], "default_for_printing_no");
        check(!config.createsNewApplicationInstance, "default_creates_instance_no");
        check(config.allowsRunningApplicationSubstitution, "default_allows_substitution_yes");
        check(!config.requiresUniversalLinks, "default_requires_universal_links_no");
        check(config.architecture == -1, "default_architecture_any");
        check(config.arguments.count == 0 && config.environment.count == 0,
              "default_arguments_environment_empty");
        check(config.appleEvent == nil, "default_apple_event_nil");

        config.hides = YES;
        config.activates = NO;
        config.architecture = 0x0100000c;
        config.forPrinting = YES;
        check(config.hides && !config.activates && config.architecture == 0x0100000c &&
                  [config isForPrinting],
              "scalar_setters");

        NSMutableArray *arguments = [@[ @"--a" ] mutableCopy];
        config.arguments = arguments;
        [arguments addObject:@"--b"];
        check(config.arguments.count == 1, "arguments_snapshot_copied");
        NSMutableDictionary *environment = [@{@"K" : @"V"} mutableCopy];
        config.environment = environment;
        [environment setObject:@"W" forKey:@"K2"];
        check(config.environment.count == 1, "environment_snapshot_copied");

        NSArray *nilArguments = nil;
        NSDictionary *nilEnvironment = nil;
        config.arguments = nilArguments;
        config.environment = nilEnvironment;
        check(config.arguments.count == 0 && config.environment.count == 0,
              "nil_arguments_environment_empty");

        config.hidesOthers = YES;
        config.requiresUniversalLinks = YES;
        config.arguments = @[ @"x", @"y" ];
        NSWorkspaceOpenConfiguration *copy = [config copy];
        check(copy != nil && copy != config, "copy_distinct");
        check([copy isKindOfClass:[NSWorkspaceOpenConfiguration class]], "copy_class");
        check(copy.hides && !copy.activates && copy.hidesOthers && copy.requiresUniversalLinks &&
                  [copy isForPrinting] && copy.architecture == 0x0100000c &&
                  copy.arguments.count == 2,
              "copy_carries_state");
        check(copy.promptsUserIfNeeded && copy.addsToRecentItems &&
                  copy.allowsRunningApplicationSubstitution,
              "copy_carries_defaults");
    }
    check(appkit_type_encoding_matches([NSWorkspaceOpenConfiguration class],
                                       "NSWorkspaceOpenConfiguration"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nsworkspaceopenconfiguration_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
