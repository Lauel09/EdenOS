/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSAnimationContext grouping and handlers. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static void pumpRunLoop(void) {
    [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.03]];
}

int main(void) {
    @autoreleasepool {
        NSAnimationContext *base = [NSAnimationContext currentContext];
        check(base != nil, "current_context_non_nil");
        check([NSAnimationContext currentContext] == base, "current_context_singleton");
        check(base.duration == 0.25, "default_duration_quarter");
        check(base.allowsImplicitAnimation == NO, "default_allows_implicit_no");
        check(base.timingFunction == nil, "default_timing_nil");
        check(base.completionHandler == nil, "default_completion_nil");

        base.duration = 1.25;
        check(base.duration == 1.25, "duration_positive_stored");
        base.duration = -0.5;
        check(base.duration == -0.5, "duration_negative_not_clamped");
        base.duration = 0.5;

        id timing = [NSObject new];
        base.timingFunction = (CAMediaTimingFunction *)timing;
        check(base.timingFunction == timing, "timing_identity");
        base.timingFunction = nil;
        check(base.timingFunction == nil, "timing_clear_nil");

        base.allowsImplicitAnimation = YES;
        [NSAnimationContext beginGrouping];
        NSAnimationContext *inner = [NSAnimationContext currentContext];
        check(inner == base, "grouping_reuses_context");
        check(inner.duration == 0.5, "group_inherits_duration");
        check(inner.allowsImplicitAnimation == YES, "group_inherits_implicit_flag");
        inner.duration = 1.0;
        inner.allowsImplicitAnimation = NO;
        check([NSAnimationContext currentContext].duration == 1.0 &&
                  [NSAnimationContext currentContext].allowsImplicitAnimation == NO,
              "group_changes_active_context");
        [NSAnimationContext endGrouping];
        check(base.duration == 0.5 && base.allowsImplicitAnimation == YES,
              "end_grouping_restores_parent");
        [NSAnimationContext endGrouping];
        check(base.duration == 0.25 && base.allowsImplicitAnimation == NO,
              "extra_end_grouping_resets_root_defaults");
        base.duration = 0.5;
        base.allowsImplicitAnimation = YES;

        __block int ran = 0;
        __block int completed = 0;
        __block NSTimeInterval seen = -1.0;
        [NSAnimationContext
            runAnimationGroup:^(NSAnimationContext *context) {
                ran++;
                context.duration = 0.1;
                seen = context.duration;
            }
            completionHandler:^{
                completed++;
            }];
        check(ran == 1 && seen == 0.1, "run_group_runs_changes");
        check([NSAnimationContext currentContext] == base && base.duration == 0.5 &&
                  base.allowsImplicitAnimation == YES,
              "run_group_restores_state");
        check(completed == 0, "run_group_completion_async");
        pumpRunLoop();
        check(completed == 1, "run_group_completion_fires");

        __block int paramCount = 0;
        __block int contextCount = 0;
        [NSAnimationContext
            runAnimationGroup:^(NSAnimationContext *context) {
                context.completionHandler = ^{
                    contextCount++;
                };
            }
            completionHandler:^{
                paramCount++;
            }];
        pumpRunLoop();
        check(paramCount == 1 && contextCount == 1, "run_group_param_and_context_handlers");

        __block int rootCount = 0;
        __block int childCount = 0;
        base.completionHandler = ^{
            rootCount++;
        };
        [NSAnimationContext beginGrouping];
        check([NSAnimationContext currentContext].completionHandler != nil,
              "group_inherits_completion_handler");
        [NSAnimationContext currentContext].completionHandler = ^{
            childCount++;
        };
        [NSAnimationContext endGrouping];
        pumpRunLoop();
        check(rootCount == 1 && childCount == 1, "end_group_fires_child_and_distinct_root");
        check(base.completionHandler == nil, "root_handler_cleared_after_fire");

        rootCount = 0;
        base.completionHandler = ^{
            rootCount++;
        };
        [NSAnimationContext beginGrouping];
        [NSAnimationContext endGrouping];
        pumpRunLoop();
        check(rootCount == 1, "inherited_handler_fires_once");

        __block int sequentialCount = 0;
        [NSAnimationContext
            runAnimationGroup:^(NSAnimationContext *context) {
            }
            completionHandler:^{
                sequentialCount++;
            }];
        [NSAnimationContext
            runAnimationGroup:^(NSAnimationContext *context) {
            }
            completionHandler:nil];
        check(sequentialCount == 0, "handler_then_nil_handler_waits_for_runloop");
        pumpRunLoop();
        check(sequentialCount == 1, "handler_then_nil_handler_fires_once");

        __block int nestedNilCount = 0;
        [NSAnimationContext
            runAnimationGroup:^(NSAnimationContext *context) {
                [NSAnimationContext runAnimationGroup:^(NSAnimationContext *inner){
                }];
                check(nestedNilCount == 0, "outer_handler_not_fired_after_nested_group");
            }
            completionHandler:^{
                nestedNilCount++;
            }];
        check(nestedNilCount == 0, "outer_handler_deferred_after_nested_returns");
        pumpRunLoop();
        check(nestedNilCount == 1, "outer_handler_fires_once_after_nested_group");

        __block int innerGroupCount = 0;
        [NSAnimationContext
            runAnimationGroup:^(NSAnimationContext *context) {
                [NSAnimationContext beginGrouping];
                [NSAnimationContext endGrouping];
                check(innerGroupCount == 0, "outer_handler_not_fired_in_manual_group");
            }
            completionHandler:^{
                innerGroupCount++;
            }];
        check(innerGroupCount == 0, "outer_handler_deferred_after_manual_group");
        pumpRunLoop();
        check(innerGroupCount == 1, "outer_handler_fires_once_after_manual_group");

        __block int firstHandlerCount = 0;
        __block int secondHandlerCount = 0;
        [NSAnimationContext
            runAnimationGroup:^(NSAnimationContext *context) {
            }
            completionHandler:^{
                firstHandlerCount++;
            }];
        [NSAnimationContext
            runAnimationGroup:^(NSAnimationContext *context) {
            }
            completionHandler:^{
                secondHandlerCount++;
            }];
        check(firstHandlerCount == 0 && secondHandlerCount == 0, "back_to_back_handlers_deferred");
        pumpRunLoop();
        check(firstHandlerCount == 1 && secondHandlerCount == 1,
              "back_to_back_handlers_each_fire_once");

        __block int outerNestedHandlerCount = 0;
        __block int innerNestedHandlerCount = 0;
        [NSAnimationContext
            runAnimationGroup:^(NSAnimationContext *context) {
                [NSAnimationContext
                    runAnimationGroup:^(NSAnimationContext *inner) {
                    }
                    completionHandler:^{
                        innerNestedHandlerCount++;
                    }];
                check(outerNestedHandlerCount == 0 && innerNestedHandlerCount == 0,
                      "nested_handlers_not_fired_in_inner_changes");
            }
            completionHandler:^{
                outerNestedHandlerCount++;
            }];
        check(outerNestedHandlerCount == 0 && innerNestedHandlerCount == 0,
              "nested_handlers_deferred_until_runloop");
        pumpRunLoop();
        check(outerNestedHandlerCount == 1 && innerNestedHandlerCount == 1,
              "nested_handlers_each_fire_once");

        check(![base respondsToSelector:@selector(copyWithZone:)], "no_copy_with_zone");
        BOOL copyRaised = NO;
        @try {
            [base copy];
        } @catch (id exception) {
            copyRaised = YES;
        }
        check(copyRaised, "copy_raises");
    }
    check(appkit_type_encoding_matches([NSAnimationContext class], "NSAnimationContext"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nsanimationcontext_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
