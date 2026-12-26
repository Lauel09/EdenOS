/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSHelpManager state, registry, validation and notifications. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

@interface HelpProbeKey : NSObject
@end
@implementation HelpProbeKey
@end

int main(void) {
    @autoreleasepool {
        NSHelpManager *manager = [NSHelpManager sharedHelpManager];
        check(manager != nil, "shared_non_nil");
        check(manager == [NSHelpManager sharedHelpManager], "shared_singleton");
        check([manager class] == [NSHelpManager class], "shared_class");
        check([NSHelpManager isContextHelpModeActive] == NO, "context_help_mode_default_no");
        check([NSContextHelpModeDidActivateNotification
                  isEqualToString:@"NSContextHelpModeDidActivateNotification"],
              "activate_notification_name");
        check([NSContextHelpModeDidDeactivateNotification
                  isEqualToString:@"NSContextHelpModeDidDeactivateNotification"],
              "deactivate_notification_name");

        NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
        __block int activateCount = 0;
        __block int deactivateCount = 0;
        __block id activateObject = nil;
        __block id deactivateObject = nil;
        id activateToken = [center addObserverForName:NSContextHelpModeDidActivateNotification
                                               object:nil
                                                queue:nil
                                           usingBlock:^(NSNotification *notification) {
                                               activateCount++;
                                               activateObject = notification.object;
                                           }];
        id deactivateToken = [center addObserverForName:NSContextHelpModeDidDeactivateNotification
                                                 object:nil
                                                  queue:nil
                                             usingBlock:^(NSNotification *notification) {
                                                 deactivateCount++;
                                                 deactivateObject = notification.object;
                                             }];

        [NSHelpManager setContextHelpModeActive:YES];
        check([NSHelpManager isContextHelpModeActive] == YES, "mode_activated");
        check(activateCount == 1, "activate_notification_posted");
        check(activateObject == [NSHelpManager class], "activate_notification_object_class");
        [NSHelpManager setContextHelpModeActive:YES];
        check(activateCount == 1, "activate_duplicate_not_posted");
        [NSHelpManager setContextHelpModeActive:NO];
        check([NSHelpManager isContextHelpModeActive] == NO, "mode_deactivated");
        check(deactivateCount == 1, "deactivate_notification_posted");
        check(deactivateObject == [NSHelpManager class], "deactivate_notification_object_class");
        [NSHelpManager setContextHelpModeActive:NO];
        check(deactivateCount == 1, "deactivate_duplicate_not_posted");
        [center removeObserver:activateToken];
        [center removeObserver:deactivateToken];

        id object = [[NSObject alloc] init];
        id other = [[NSObject alloc] init];
        NSAttributedString *first = [[NSAttributedString alloc] initWithString:@"Click to save."];
        NSAttributedString *second = [[NSAttributedString alloc] initWithString:@"Second help."];
        check([manager contextHelpForObject:object] == nil, "no_help_registered_initially");
        [manager setContextHelp:first forObject:object];
        check([manager contextHelpForObject:object] == first, "help_identity_stored");
        check([[manager contextHelpForObject:object].string isEqualToString:@"Click to save."],
              "help_string_retrieved");
        check([manager contextHelpForObject:other] == nil, "unrelated_object_has_no_help");
        [manager setContextHelp:second forObject:object];
        check([manager contextHelpForObject:object] == second, "help_replaced_identity");
        check([[manager contextHelpForObject:object].string isEqualToString:@"Second help."],
              "help_replaced_string");
#ifdef EDEN_GUEST_BUILD
        check([manager showContextHelpForObject:object locationHint:NSMakePoint(5, 6)] == NO,
              "show_registered_help_returns_no_unimplemented");
#else
        check([manager respondsToSelector:@selector(showContextHelpForObject:locationHint:)] == YES,
              "show_context_help_method_present");
#endif

        NSMutableAttributedString *mutableHelp =
            [[NSMutableAttributedString alloc] initWithString:@"one"];
        [manager setContextHelp:mutableHelp forObject:other];
        check([manager contextHelpForObject:other] == mutableHelp, "mutable_help_same_identity");
        [mutableHelp appendAttributedString:[[NSAttributedString alloc] initWithString:@"two"]];
        check([manager contextHelpForObject:other].length == 6,
              "mutable_help_external_mutation_visible");

        [manager removeContextHelpForObject:object];
        check([manager contextHelpForObject:object] == nil, "help_removed");
        check([manager contextHelpForObject:other] == mutableHelp, "other_help_survives_remove");
        [manager removeContextHelpForObject:object];
        check([manager contextHelpForObject:object] == nil, "remove_unknown_object_safe");
        [manager removeContextHelpForObject:other];
        check([manager contextHelpForObject:other] == nil, "other_help_removed");

        BOOL raised = NO;
        NSString *raisedReason = nil;
        @try {
            [manager setContextHelp:nil forObject:object];
        } @catch (NSException *exception) {
            raised = [exception.name isEqualToString:NSInternalInconsistencyException];
            raisedReason = exception.reason;
        }
        check(raised, "set_nil_help_raises");
        check([raisedReason isEqualToString:@"Invalid parameter not satisfying: attrString"],
              "set_nil_help_reason");

        raised = NO;
        raisedReason = nil;
        @try {
            [manager setContextHelp:first forObject:nil];
        } @catch (NSException *exception) {
            raised = [exception.name isEqualToString:NSInternalInconsistencyException];
            raisedReason = exception.reason;
        }
        check(raised, "set_nil_object_raises");
        check([raisedReason isEqualToString:@"Invalid parameter not satisfying: object"],
              "set_nil_object_reason");

        raised = NO;
        raisedReason = nil;
        @try {
            (void)[manager contextHelpForObject:nil];
        } @catch (NSException *exception) {
            raised = [exception.name isEqualToString:NSInternalInconsistencyException];
            raisedReason = exception.reason;
        }
        check(raised, "get_nil_object_raises");
        check([raisedReason isEqualToString:@"Invalid parameter not satisfying: object"],
              "get_nil_object_reason");

        raised = NO;
        raisedReason = nil;
        @try {
            [manager removeContextHelpForObject:nil];
        } @catch (NSException *exception) {
            raised = [exception.name isEqualToString:NSInternalInconsistencyException];
            raisedReason = exception.reason;
        }
        check(raised, "remove_nil_object_raises");
        check([raisedReason isEqualToString:@"Invalid parameter not satisfying: object"],
              "remove_nil_object_reason");

        check([manager showContextHelpForObject:object locationHint:NSMakePoint(1, 2)] == NO,
              "show_missing_help_returns_no");
        raised = NO;
        raisedReason = nil;
        @try {
            (void)[manager showContextHelpForObject:nil locationHint:NSMakePoint(1, 2)];
        } @catch (NSException *exception) {
            raised = [exception.name isEqualToString:NSInternalInconsistencyException];
            raisedReason = exception.reason;
        }
        check(raised, "show_nil_object_raises");
        check([raisedReason isEqualToString:@"Invalid parameter not satisfying: object"],
              "show_nil_object_reason");

        __weak HelpProbeKey *weakKey = nil;
        @autoreleasepool {
            HelpProbeKey *key = [[HelpProbeKey alloc] init];
            weakKey = key;
            [manager setContextHelp:first forObject:key];
            check([manager contextHelpForObject:key] == first, "weak_key_lookup_while_alive");
            check(weakKey != nil, "weak_key_alive_in_scope");
        }
        check(weakKey == nil, "manager_does_not_retain_key");
    }
    check(appkit_type_encoding_matches([NSHelpManager class], "NSHelpManager"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nshelpmanager_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
