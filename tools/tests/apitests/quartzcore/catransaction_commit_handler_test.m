// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// catransaction_commit_handler_test.m -- Differential host-vs-EdenOS parity probe
// for +[CATransaction addCommitHandler:forPhase:] and CATransactionPhase ordering.

#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <string.h>

@interface CATransaction (EdenCommitHandlerSPI)
+ (BOOL)addCommitHandler:(void (^)(void))block forPhase:(int)phase;
@end

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, BOOL cond, const char *detail) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (%s)\n", name, detail ? detail : "mismatch");
    }
}

static void check_str(const char *name, const char *got, const char *expected) {
    g_checks++;
    if (got && expected && strcmp(got, expected) == 0) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (got=%s expected=%s)\n", name, got ? got : "(null)",
               expected ? expected : "(null)");
    }
}

static void check_int(const char *name, long got, long expected) {
    g_checks++;
    if (got == expected) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (got=%ld expected=%ld)\n", name, got, expected);
    }
}

int main(void) {
    @autoreleasepool {
        Class cls = [CATransaction class];
        SEL sel = @selector(addCommitHandler:forPhase:);

        // 1. Selector presence and exact type encoding
        BOOL responds = [cls respondsToSelector:sel];
        check_bool("responds_to_addCommitHandler_forPhase", responds, "selector missing");

        Method m = class_getClassMethod(cls, sel);
        check_bool("class_method_exists", m != NULL, "class_getClassMethod returned NULL");
        const char *enc = m ? method_getTypeEncoding(m) : NULL;
        check_str("method_type_encoding", enc, "B28@0:8@?16i24");

        if (!responds) {
            printf("CHECKS=%d\n", g_checks);
            printf("FAILS=%d\n", g_fails);
            printf("QUARTZCORE-CATRANSACTION-COMMIT-HANDLER-PROBE-DONE\n");
            return g_fails == 0 ? 0 : 1;
        }

        // 2. All 6 valid phases (0..5) around begin/commit
        NSMutableArray<NSString *> *order = [NSMutableArray array];
        [CATransaction begin];
        BOOL reg_ok = YES;
        for (int p = 0; p <= 5; p++) {
            BOOL r = [CATransaction
                addCommitHandler:^{
                    [order addObject:[NSString stringWithFormat:@"p%d", p]];
                }
                        forPhase:p];
            if (!r) {
                reg_ok = NO;
            }
        }
        check_bool("phases_0_to_5_register_yes", reg_ok, "one or more valid phases returned NO");
        check_int("phases_not_run_before_commit", (long)[order count], 0);
        [CATransaction commit];
        check_int("phases_all_6_ran_on_commit", (long)[order count], 6);
        check_str("phases_exact_order", [[order componentsJoinedByString:@","] UTF8String],
                  "p4,p0,p3,p1,p2,p5");

        // 3. Reverse registration + multiple handlers per phase (LIFO within phase)
        [order removeAllObjects];
        [CATransaction begin];
        for (int p = 4; p >= 0; p--) {
            [CATransaction
                addCommitHandler:^{
                    [order addObject:[NSString stringWithFormat:@"p%d_a", p]];
                }
                        forPhase:p];
            [CATransaction
                addCommitHandler:^{
                    [order addObject:[NSString stringWithFormat:@"p%d_b", p]];
                }
                        forPhase:p];
        }
        [CATransaction commit];
        check_int("multi_handler_count", (long)[order count], 10);
        check_str("multi_handler_lifo_order", [[order componentsJoinedByString:@","] UTF8String],
                  "p4_b,p4_a,p0_b,p0_a,p3_b,p3_a,p1_b,p1_a,p2_b,p2_a");

        // 4. Nested transactions: nothing on inner commit, all on outer commit
        [order removeAllObjects];
        [CATransaction begin];
        [CATransaction
            addCommitHandler:^{
                [order addObject:@"outer_p0"];
            }
                    forPhase:0];
        [CATransaction
            addCommitHandler:^{
                [order addObject:@"outer_p1"];
            }
                    forPhase:1];
        [CATransaction
            addCommitHandler:^{
                [order addObject:@"outer_p2"];
            }
                    forPhase:2];
        [CATransaction begin];
        [CATransaction
            addCommitHandler:^{
                [order addObject:@"inner_p0"];
            }
                    forPhase:0];
        [CATransaction
            addCommitHandler:^{
                [order addObject:@"inner_p1"];
            }
                    forPhase:1];
        [CATransaction
            addCommitHandler:^{
                [order addObject:@"inner_p2"];
            }
                    forPhase:2];
        [CATransaction commit];
        check_int("nested_inner_commit_count", (long)[order count], 0);
        [CATransaction commit];
        check_int("nested_outer_commit_count", (long)[order count], 6);
        check_str("nested_outer_commit_order", [[order componentsJoinedByString:@","] UTF8String],
                  "inner_p0,outer_p0,inner_p1,outer_p1,inner_p2,outer_p2");

        // 5. Single-shot semantics across sequential transactions
        __block int shot_count = 0;
        [CATransaction begin];
        [CATransaction
            addCommitHandler:^{
                shot_count++;
            }
                    forPhase:1];
        [CATransaction commit];
        [CATransaction begin];
        [CATransaction commit];
        check_int("single_shot_handler_count", shot_count, 1);

        // 6. Nil block safety
        BOOL nil_ok = YES;
        BOOL nil_threw = NO;
        @try {
            [CATransaction begin];
            if ([CATransaction addCommitHandler:nil forPhase:0])
                nil_ok = NO;
            if ([CATransaction addCommitHandler:nil forPhase:1])
                nil_ok = NO;
            if ([CATransaction addCommitHandler:nil forPhase:2])
                nil_ok = NO;
            [CATransaction commit];
        } @catch (NSException *ex) {
            (void)ex;
            nil_threw = YES;
        }
        check_bool("nil_block_returns_no", nil_ok, "nil block returned YES");
        check_bool("nil_block_no_exception", !nil_threw, "nil block threw exception");

        // 7. Invalid phase handling: -1 throws CATransaction; -2 and 6 return NO
        BOOL null_phase_threw = NO;
        NSString *null_phase_exc_name = nil;
        [CATransaction begin];
        @try {
            [CATransaction
                addCommitHandler:^{
                }
                        forPhase:-1];
        } @catch (NSException *ex) {
            null_phase_threw = YES;
            null_phase_exc_name = [ex name];
        }
        BOOL neg2_ret = [CATransaction
            addCommitHandler:^{
            }
                    forPhase:-2];
        BOOL over_ret = [CATransaction
            addCommitHandler:^{
            }
                    forPhase:6];
        [CATransaction commit];
        check_bool("null_phase_throws", null_phase_threw, "phase -1 did not throw");
        check_str("null_phase_exception_name",
                  null_phase_exc_name ? [null_phase_exc_name UTF8String] : NULL, "CATransaction");
        check_bool("invalid_phase_neg2_returns_no", !neg2_ret, "phase -2 returned YES");
        check_bool("invalid_phase_6_returns_no", !over_ret, "phase 6 returned YES");

        // 8. Re-entrant registration during phase 0
        [order removeAllObjects];
        __block BOOL re_p4 = YES, re_p0 = YES, re_p3 = NO, re_p1 = NO, re_p2 = NO;
        [CATransaction begin];
        [CATransaction
            addCommitHandler:^{
                [order addObject:@"p0_orig"];
                re_p4 = [CATransaction
                    addCommitHandler:^{
                        [order addObject:@"re_p4"];
                    }
                            forPhase:4];
                re_p0 = [CATransaction
                    addCommitHandler:^{
                        [order addObject:@"re_p0"];
                    }
                            forPhase:0];
                re_p3 = [CATransaction
                    addCommitHandler:^{
                        [order addObject:@"re_p3"];
                    }
                            forPhase:3];
                re_p1 = [CATransaction
                    addCommitHandler:^{
                        [order addObject:@"re_p1"];
                    }
                            forPhase:1];
                re_p2 = [CATransaction
                    addCommitHandler:^{
                        [order addObject:@"re_p2"];
                    }
                            forPhase:2];
            }
                    forPhase:0];
        [CATransaction commit];
        check_bool("reentrant_earlier_p4_returns_no", !re_p4, "earlier phase returned YES");
        check_bool("reentrant_same_p0_returns_no", !re_p0, "same phase returned YES");
        check_bool("reentrant_later_p3_returns_yes", re_p3, "later phase p3 returned NO");
        check_bool("reentrant_later_p1_returns_yes", re_p1, "later phase p1 returned NO");
        check_bool("reentrant_later_p2_returns_yes", re_p2, "later phase p2 returned NO");
        check_str("reentrant_order", [[order componentsJoinedByString:@","] UTF8String],
                  "p0_orig,re_p3,re_p1,re_p2");

        // Earlier-phase handler (p4) deferred to the next commit; same-phase (p0) dropped
        [order removeAllObjects];
        [CATransaction begin];
        [CATransaction commit];
        check_str("reentrant_deferred_next_commit",
                  [[order componentsJoinedByString:@","] UTF8String], "re_p4");

        // 9. Commit handlers run synchronously before completionBlock on runloop
        [order removeAllObjects];
        [CATransaction begin];
        [CATransaction setCompletionBlock:^{
            [order addObject:@"completion"];
        }];
        [CATransaction
            addCommitHandler:^{
                [order addObject:@"p0"];
            }
                    forPhase:0];
        [CATransaction
            addCommitHandler:^{
                [order addObject:@"p1"];
            }
                    forPhase:1];
        [CATransaction
            addCommitHandler:^{
                [order addObject:@"p2"];
            }
                    forPhase:2];
        [CATransaction commit];
        check_str("sync_before_completion_block",
                  [[order componentsJoinedByString:@","] UTF8String], "p0,p1,p2");
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        check_str("completion_block_after_runloop",
                  [[order componentsJoinedByString:@","] UTF8String], "p0,p1,p2,completion");

        // 10. Thread isolation
        __block NSMutableArray<NSString *> *bgOrder = [NSMutableArray array];
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            [CATransaction begin];
            [CATransaction
                addCommitHandler:^{
                    [bgOrder addObject:@"bg_p0"];
                }
                        forPhase:0];
            [CATransaction
                addCommitHandler:^{
                    [bgOrder addObject:@"bg_p1"];
                }
                        forPhase:1];
            [CATransaction commit];
            dispatch_semaphore_signal(sem);
        });
        dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
        check_str("bg_thread_isolation", [[bgOrder componentsJoinedByString:@","] UTF8String],
                  "bg_p0,bg_p1");

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("QUARTZCORE-CATRANSACTION-COMMIT-HANDLER-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
