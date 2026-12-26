/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* FND-NSPROCESSINFO differential parity test:
 * Found by ticket APP-SHARED-NSPROCESSINFO-1.
 * NSProcessInfo activity assertions, thermal & power state, and sudden &
 * automatic termination parity (host macOS oracle vs EdenOS arm64 HVF). */

#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_fails = 0;

static void check_int(const char *name, int got, int want) {
    if (got == want) {
        printf("CHECK %s: %d\n", name, got);
    } else {
        printf("FAIL: %s got=%d want=%d\n", name, got, want);
        g_fails++;
    }
}

static void check_u64(const char *name, uint64_t got, uint64_t want) {
    if (got == want) {
        printf("CHECK %s: 0x%llx\n", name, (unsigned long long)got);
    } else {
        printf("FAIL: %s got=0x%llx want=0x%llx\n", name, (unsigned long long)got,
               (unsigned long long)want);
        g_fails++;
    }
}

typedef struct {
    int threadIndex;
    atomic_int *completedActivities;
    atomic_int *completedTerminations;
    atomic_int *errorCount;
} StressCtx;

static void *stress_worker(void *arg) {
    StressCtx *ctx = (StressCtx *)arg;
    NSProcessInfo *pi = [NSProcessInfo processInfo];
    for (int i = 0; i < 50; i++) {
        @autoreleasepool {
            @try {
                NSString *reason =
                    [NSString stringWithFormat:@"worker-%d-iter-%d", ctx->threadIndex, i];
                id<NSObject> tok = [pi beginActivityWithOptions:NSActivityBackground reason:reason];
                if (tok != nil) {
                    [pi endActivity:tok];
                    atomic_fetch_add(ctx->completedActivities, 1);
                } else {
                    atomic_fetch_add(ctx->errorCount, 1);
                }

                __block int ran = 0;
                [pi performActivityWithOptions:NSActivityUserInitiatedAllowingIdleSystemSleep
                                        reason:reason
                                    usingBlock:^{
                                        ran = 1;
                                    }];
                if (ran != 1) {
                    atomic_fetch_add(ctx->errorCount, 1);
                }

                [pi disableSuddenTermination];
                [pi enableSuddenTermination];
                [pi disableAutomaticTermination:reason];
                [pi enableAutomaticTermination:reason];
                atomic_fetch_add(ctx->completedTerminations, 1);
            } @catch (NSException *ex) {
                (void)ex;
                atomic_fetch_add(ctx->errorCount, 1);
            }
        }
    }
    return NULL;
}

int main(void) {
    @autoreleasepool {
        NSProcessInfo *pi = [NSProcessInfo processInfo];

        /* 1. NSActivityOptions & NSProcessInfoThermalState constants + notification names */
        check_u64("opt_idle_display_sleep", (uint64_t)NSActivityIdleDisplaySleepDisabled,
                  (1ULL << 40));
        check_u64("opt_idle_system_sleep", (uint64_t)NSActivityIdleSystemSleepDisabled,
                  (1ULL << 20));
        check_u64("opt_sudden_term", (uint64_t)NSActivitySuddenTerminationDisabled, (1ULL << 14));
        check_u64("opt_auto_term", (uint64_t)NSActivityAutomaticTerminationDisabled, (1ULL << 15));
        check_u64("opt_user_initiated", (uint64_t)NSActivityUserInitiated,
                  (0x00FFFFFFULL | (1ULL << 20)));
        check_u64("opt_user_initiated_allow_sleep",
                  (uint64_t)NSActivityUserInitiatedAllowingIdleSystemSleep,
                  (0x00FFFFFFULL & ~(1ULL << 20)));
        check_u64("opt_background", (uint64_t)NSActivityBackground, 0x000000FFULL);
        check_u64("opt_latency_critical", (uint64_t)NSActivityLatencyCritical, 0xFF00000000ULL);

        check_int("thermal_enum_nominal", (int)NSProcessInfoThermalStateNominal, 0);
        check_int("thermal_enum_fair", (int)NSProcessInfoThermalStateFair, 1);
        check_int("thermal_enum_serious", (int)NSProcessInfoThermalStateSerious, 2);
        check_int("thermal_enum_critical", (int)NSProcessInfoThermalStateCritical, 3);

        check_int("thermal_notif_match",
                  (NSProcessInfoThermalStateDidChangeNotification != nil &&
                   [NSProcessInfoThermalStateDidChangeNotification
                       isEqualToString:@"NSProcessInfoThermalStateDidChangeNotification"])
                      ? 1
                      : 0,
                  1);
        check_int("power_notif_match",
                  (NSProcessInfoPowerStateDidChangeNotification != nil &&
                   [NSProcessInfoPowerStateDidChangeNotification
                       isEqualToString:@"NSProcessInfoPowerStateDidChangeNotification"])
                      ? 1
                      : 0,
                  1);

        /* 2. Thermal & power state */
        check_int("responds_thermal_state", [pi respondsToSelector:@selector(thermalState)] ? 1 : 0,
                  1);
        check_int("responds_low_power_mode",
                  [pi respondsToSelector:@selector(isLowPowerModeEnabled)] ? 1 : 0, 1);

        NSProcessInfoThermalState thermal = [pi thermalState];
        check_int("thermal_state_valid",
                  (thermal >= NSProcessInfoThermalStateNominal &&
                   thermal <= NSProcessInfoThermalStateCritical)
                      ? 1
                      : 0,
                  1);
        check_int("thermal_state_nominal", (int)thermal, (int)NSProcessInfoThermalStateNominal);

        BOOL lowPower = [pi isLowPowerModeEnabled];
        check_int("low_power_mode_bool", (lowPower == NO || lowPower == YES) ? 1 : 0, 1);
        check_int("low_power_mode_off", lowPower ? 1 : 0, 0);

        /* 3. Activity assertions */
        check_int("responds_begin_activity",
                  [pi respondsToSelector:@selector(beginActivityWithOptions:reason:)] ? 1 : 0, 1);
        check_int("responds_end_activity", [pi respondsToSelector:@selector(endActivity:)] ? 1 : 0,
                  1);
        check_int("responds_perform_activity",
                  [pi respondsToSelector:@selector(performActivityWithOptions:reason:usingBlock:)]
                      ? 1
                      : 0,
                  1);

        {
            id<NSObject> retainedTok = nil;
            int conformsObj = 0;
            @autoreleasepool {
                id<NSObject> tok = [pi beginActivityWithOptions:NSActivityUserInitiated
                                                         reason:@"download-file"];
                if (tok != nil) {
                    Protocol *nsObjProto = objc_getProtocol("NSObject");
                    conformsObj =
                        (nsObjProto != nil && [tok conformsToProtocol:nsObjProto]) ? 1 : 0;
                    retainedTok = [tok retain];
                }
            }
            check_int("begin_normal_nonnil", retainedTok != nil ? 1 : 0, 1);
            check_int("begin_normal_conforms_nsobject", conformsObj, 1);

            int doubleEndOk = 1;
            @try {
                [pi endActivity:retainedTok];
                [pi endActivity:retainedTok];
            } @catch (NSException *ex) {
                (void)ex;
                doubleEndOk = 0;
            }
            [retainedTok release];
            check_int("end_double_safe", doubleEndOk, 1);
        }

        /* Token dealloc without explicit endActivity: must auto-end cleanly */
        {
            int deallocAutoEndOk = 1;
            @try {
                @autoreleasepool {
                    id<NSObject> tok = [pi beginActivityWithOptions:NSActivityBackground
                                                             reason:@"auto-end-on-dealloc"];
                    if (tok == nil) {
                        deallocAutoEndOk = 0;
                    }
                }
            } @catch (NSException *ex) {
                (void)ex;
                deallocAutoEndOk = 0;
            }
            check_int("activity_dealloc_auto_end_safe", deallocAutoEndOk, 1);
        }

        /* Zero options, nil reason, and empty reason match host macOS behavior */
        {
            id<NSObject> tok0 = [pi beginActivityWithOptions:0 reason:@"zero-opts"];
            check_int("begin_zero_opts_nonnil", tok0 != nil ? 1 : 0, 1);
            [pi endActivity:tok0];

            NSString *nilReason = nil;
            id<NSObject> tokNil = [pi beginActivityWithOptions:NSActivityBackground
                                                        reason:nilReason];
            check_int("begin_nil_reason_nonnil", tokNil != nil ? 1 : 0, 1);
            if (tokNil != nil) {
                [pi endActivity:tokNil];
            }

            id<NSObject> tokEmpty = [pi beginActivityWithOptions:NSActivityBackground reason:@""];
            check_int("begin_empty_reason_nonnil", tokEmpty != nil ? 1 : 0, 1);
            if (tokEmpty != nil) {
                [pi endActivity:tokEmpty];
            }
        }

        /* endActivity: with nil and foreign objects must not crash or throw */
        {
            int endInvalidOk = 1;
            @try {
                id<NSObject> nilAct = nil;
                [pi endActivity:nilAct];
                [pi endActivity:@"foreign-string"];
                NSObject *foreignObj = [[[NSObject alloc] init] autorelease];
                [pi endActivity:foreignObj];
            } @catch (NSException *ex) {
                (void)ex;
                endInvalidOk = 0;
            }
            check_int("end_nil_and_foreign_safe", endInvalidOk, 1);
        }

        /* performActivityWithOptions:reason:usingBlock: normal, nested, invalid reason, throw */
        {
            __block int order = 0;
            [pi performActivityWithOptions:NSActivityBackground
                                    reason:@"outer-work"
                                usingBlock:^{
                                    order = order * 10 + 1;
                                    [pi performActivityWithOptions:NSActivityUserInitiated
                                                            reason:@"inner-work"
                                                        usingBlock:^{
                                                            order = order * 10 + 2;
                                                        }];
                                    order = order * 10 + 3;
                                }];
            check_int("perform_nested_order", order, 123);

            int nilReasonThrewInvalidArg = 0;
            __block int nilReasonRan = 0;
            @try {
                NSString *nilReason = nil;
                [pi performActivityWithOptions:NSActivityBackground
                                        reason:nilReason
                                    usingBlock:^{
                                        nilReasonRan = 1;
                                    }];
            } @catch (NSException *ex) {
                if ([[ex name] isEqualToString:NSInvalidArgumentException]) {
                    nilReasonThrewInvalidArg = 1;
                }
            }
            check_int("perform_nil_reason_throws_invalid_arg", nilReasonThrewInvalidArg, 1);
            check_int("perform_nil_reason_block_skipped", nilReasonRan, 0);

            int emptyReasonThrewInvalidArg = 0;
            __block int emptyReasonRan = 0;
            @try {
                [pi performActivityWithOptions:NSActivityBackground
                                        reason:@""
                                    usingBlock:^{
                                        emptyReasonRan = 1;
                                    }];
            } @catch (NSException *ex) {
                if ([[ex name] isEqualToString:NSInvalidArgumentException]) {
                    emptyReasonThrewInvalidArg = 1;
                }
            }
            check_int("perform_empty_reason_throws_invalid_arg", emptyReasonThrewInvalidArg, 1);
            check_int("perform_empty_reason_block_skipped", emptyReasonRan, 0);

            int blockThrowPropagated = 0;
            @try {
                [pi performActivityWithOptions:NSActivityBackground
                                        reason:@"throwing-work"
                                    usingBlock:^{
                                        [NSException raise:@"EdenActivityTestException"
                                                    format:@"simulated failure"];
                                    }];
            } @catch (NSException *ex) {
                if ([[ex name] isEqualToString:@"EdenActivityTestException"]) {
                    blockThrowPropagated = 1;
                }
            }
            check_int("perform_block_exception_propagates", blockThrowPropagated, 1);
        }

        /* 4. Sudden & automatic termination */
        check_int("responds_disable_sudden",
                  [pi respondsToSelector:@selector(disableSuddenTermination)] ? 1 : 0, 1);
        check_int("responds_enable_sudden",
                  [pi respondsToSelector:@selector(enableSuddenTermination)] ? 1 : 0, 1);
        check_int("responds_disable_auto",
                  [pi respondsToSelector:@selector(disableAutomaticTermination:)] ? 1 : 0, 1);
        check_int("responds_enable_auto",
                  [pi respondsToSelector:@selector(enableAutomaticTermination:)] ? 1 : 0, 1);
        check_int("responds_auto_support_get",
                  [pi respondsToSelector:@selector(automaticTerminationSupportEnabled)] ? 1 : 0, 1);
        check_int("responds_auto_support_set",
                  [pi respondsToSelector:@selector(setAutomaticTerminationSupportEnabled:)] ? 1 : 0,
                  1);

        {
            int suddenOk = 1;
            @try {
                [pi disableSuddenTermination];
                [pi disableSuddenTermination];
                [pi enableSuddenTermination];
                [pi enableSuddenTermination];
                [pi enableSuddenTermination];
            } @catch (NSException *ex) {
                (void)ex;
                suddenOk = 0;
            }
            check_int("sudden_termination_safe", suddenOk, 1);

            int autoTermOk = 1;
            @try {
                NSString *nilReason = nil;
                [pi disableAutomaticTermination:@"transfer-a"];
                [pi disableAutomaticTermination:@"transfer-a"];
                [pi enableAutomaticTermination:@"transfer-a"];
                [pi enableAutomaticTermination:@"transfer-a"];
                [pi disableAutomaticTermination:nilReason];
                [pi enableAutomaticTermination:nilReason];
                [pi disableAutomaticTermination:@""];
                [pi enableAutomaticTermination:@""];
                [pi enableAutomaticTermination:@"unmatched-reason"];
            } @catch (NSException *ex) {
                (void)ex;
                autoTermOk = 0;
            }
            check_int("auto_termination_safe", autoTermOk, 1);

            BOOL defaultAutoSupport = [pi automaticTerminationSupportEnabled];
            check_int("auto_support_default_no", defaultAutoSupport ? 1 : 0, 0);

            int autoSupportSetterOk = 1;
            BOOL afterYes = NO;
            BOOL afterNo = NO;
            @try {
                [pi setAutomaticTerminationSupportEnabled:YES];
                afterYes = [pi automaticTerminationSupportEnabled];
                [pi setAutomaticTerminationSupportEnabled:NO];
                afterNo = [pi automaticTerminationSupportEnabled];
            } @catch (NSException *ex) {
                (void)ex;
                autoSupportSetterOk = 0;
            }
            check_int("auto_support_setter_safe", autoSupportSetterOk, 1);
            check_int("auto_support_after_yes", afterYes ? 1 : 0, 0);
            check_int("auto_support_after_no", afterNo ? 1 : 0, 0);
        }

        /* 5. Multi-threaded concurrency stress */
        {
            enum { kThreads = 4 };
            pthread_t tids[kThreads];
            StressCtx ctxs[kThreads];
            atomic_int completedActivities = 0;
            atomic_int completedTerminations = 0;
            atomic_int errorCount = 0;
            int created = 0;

            for (int i = 0; i < kThreads; i++) {
                ctxs[i].threadIndex = i;
                ctxs[i].completedActivities = &completedActivities;
                ctxs[i].completedTerminations = &completedTerminations;
                ctxs[i].errorCount = &errorCount;
                if (pthread_create(&tids[i], NULL, stress_worker, &ctxs[i]) == 0) {
                    created++;
                }
            }
            for (int i = 0; i < created; i++) {
                pthread_join(tids[i], NULL);
            }

            check_int("mt_threads_created", created, kThreads);
            check_int("mt_activities_completed", atomic_load(&completedActivities), kThreads * 50);
            check_int("mt_terminations_completed", atomic_load(&completedTerminations),
                      kThreads * 50);
            check_int("mt_errors", atomic_load(&errorCount), 0);
        }
    }

    printf("FAILS=%d\n", g_fails);
    printf("FND-NSPROCESSINFO-PROBE-DONE\n");
    fflush(stdout);
    return (g_fails == 0) ? 0 : 1;
}
