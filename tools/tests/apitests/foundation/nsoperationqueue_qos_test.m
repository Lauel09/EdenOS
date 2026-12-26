/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * nsoperationqueue_qos_test.m — FND-NSOPERATIONQUEUE-QOS differential API test
 * Found by ticket APP-COTEDITOR-5.
 *
 * Verifies macOS parity for NSOperationQueue qualityOfService / setQualityOfService:
 * and NSQualityOfService constants (including mainQueue immutability, unknown value
 * coercion to NSQualityOfServiceDefault, KVC access, underlyingQueue interaction,
 * and operation execution at each QoS level).
 */

#import <Foundation/Foundation.h>
#import <dispatch/dispatch.h>
#import <pthread/qos.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static NSQualityOfService expected_qos_for_pthread_qos(qos_class_t qc) {
    switch (qc) {
    case QOS_CLASS_USER_INTERACTIVE:
        return NSQualityOfServiceUserInteractive;
    case QOS_CLASS_USER_INITIATED:
        return NSQualityOfServiceUserInitiated;
    case QOS_CLASS_UTILITY:
        return NSQualityOfServiceUtility;
    case QOS_CLASS_BACKGROUND:
        return NSQualityOfServiceBackground;
    case QOS_CLASS_DEFAULT:
    case QOS_CLASS_UNSPECIFIED:
    default:
        return NSQualityOfServiceDefault;
    }
}

static void check_eq_long(const char *name, long got, long expected) {
    g_checks++;
    if (got == expected) {
        printf("CHECK %s: %ld\n", name, got);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL got=%ld expected=%ld\n", name, got, expected);
    }
}

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static long safe_get_qos(NSOperationQueue *q, int *threw_out) {
    *threw_out = 0;
    @try {
        return (long)[q qualityOfService];
    } @catch (NSException *ex) {
        *threw_out = 1;
        fprintf(stderr, "EXCEPTION %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
        return -999999;
    }
}

static void safe_set_qos(NSOperationQueue *q, NSInteger qos, int *threw_out) {
    *threw_out = 0;
    @try {
        [q setQualityOfService:(NSQualityOfService)qos];
    } @catch (NSException *ex) {
        *threw_out = 1;
        fprintf(stderr, "EXCEPTION %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
    }
}

int main(void) {
    @autoreleasepool {
        /* 1. Constant values */
        check_eq_long("const_user_interactive", (long)NSQualityOfServiceUserInteractive, 0x21);
        check_eq_long("const_user_initiated", (long)NSQualityOfServiceUserInitiated, 0x19);
        check_eq_long("const_utility", (long)NSQualityOfServiceUtility, 0x11);
        check_eq_long("const_background", (long)NSQualityOfServiceBackground, 0x09);
        check_eq_long("const_default", (long)NSQualityOfServiceDefault, -1);

        /* 2. Selector availability */
        NSOperationQueue *q = [[NSOperationQueue alloc] init];
        NSOperationQueue *mq = [NSOperationQueue mainQueue];
        check_bool("instances_respond_getter",
                   [NSOperationQueue instancesRespondToSelector:@selector(qualityOfService)]);
        check_bool("instances_respond_setter",
                   [NSOperationQueue instancesRespondToSelector:@selector(setQualityOfService:)]);
        check_bool("queue_responds_getter", [q respondsToSelector:@selector(qualityOfService)]);
        check_bool("queue_responds_setter", [q respondsToSelector:@selector(setQualityOfService:)]);
        check_bool("mainqueue_responds_getter",
                   [mq respondsToSelector:@selector(qualityOfService)]);
        check_bool("mainqueue_responds_setter",
                   [mq respondsToSelector:@selector(setQualityOfService:)]);

        /* 3. Default values */
        int threw = 0;
        long q_def = safe_get_qos(q, &threw);
        check_bool("regular_default_no_exception", !threw);
        check_eq_long("regular_default_qos", q_def, NSQualityOfServiceDefault);

        long expected_mq_qos = (long)expected_qos_for_pthread_qos(qos_class_main());
        long mq_def = safe_get_qos(mq, &threw);
        check_bool("mainqueue_default_no_exception", !threw);
        check_bool("mainqueue_default_matches_qos_class_main", mq_def == expected_mq_qos);

        /* 4. Round-trip all valid QoS levels on regular queue */
        struct {
            const char *name;
            NSQualityOfService qos;
        } valid_cases[] = {
            {"regular_set_user_interactive", NSQualityOfServiceUserInteractive},
            {"regular_set_user_initiated", NSQualityOfServiceUserInitiated},
            {"regular_set_utility", NSQualityOfServiceUtility},
            {"regular_set_background", NSQualityOfServiceBackground},
            {"regular_set_default", NSQualityOfServiceDefault},
        };
        for (size_t i = 0; i < sizeof(valid_cases) / sizeof(valid_cases[0]); i++) {
            int set_threw = 0;
            int get_threw = 0;
            safe_set_qos(q, valid_cases[i].qos, &set_threw);
            long got = safe_get_qos(q, &get_threw);
            char noex_name[96];
            snprintf(noex_name, sizeof(noex_name), "%s_no_exception", valid_cases[i].name);
            check_bool(noex_name, !set_threw && !get_threw);
            check_eq_long(valid_cases[i].name, got, (long)valid_cases[i].qos);
        }

        /* 5. Unknown / out-of-range QoS values coerce to NSQualityOfServiceDefault without throwing */
        struct {
            const char *name;
            NSInteger raw;
        } invalid_cases[] = {
            {"regular_set_invalid_0", 0},
            {"regular_set_invalid_42", 42},
            {"regular_set_invalid_neg99", -99},
            {"regular_set_invalid_0x15", 0x15},
        };
        for (size_t i = 0; i < sizeof(invalid_cases) / sizeof(invalid_cases[0]); i++) {
            int set_threw = 0;
            int get_threw = 0;
            safe_set_qos(q, NSQualityOfServiceUserInteractive, &set_threw);
            safe_set_qos(q, invalid_cases[i].raw, &set_threw);
            long got = safe_get_qos(q, &get_threw);
            char noex_name[96];
            snprintf(noex_name, sizeof(noex_name), "%s_no_exception", invalid_cases[i].name);
            check_bool(noex_name, !set_threw && !get_threw);
            check_eq_long(invalid_cases[i].name, got, (long)NSQualityOfServiceDefault);
        }

        /* 6. mainQueue accepts setQualityOfService: without throwing and keeps its initial QoS */
        struct {
            const char *name;
            NSInteger raw;
        } mq_cases[] = {
            {"mainqueue_set_utility", NSQualityOfServiceUtility},
            {"mainqueue_set_background", NSQualityOfServiceBackground},
            {"mainqueue_set_default", NSQualityOfServiceDefault},
            {"mainqueue_set_invalid_42", 42},
        };
        for (size_t i = 0; i < sizeof(mq_cases) / sizeof(mq_cases[0]); i++) {
            int set_threw = 0;
            int get_threw = 0;
            safe_set_qos(mq, mq_cases[i].raw, &set_threw);
            long got = safe_get_qos(mq, &get_threw);
            char noex_name[96];
            snprintf(noex_name, sizeof(noex_name), "%s_no_exception", mq_cases[i].name);
            check_bool(noex_name, !set_threw && !get_threw);
            check_bool(mq_cases[i].name, got == mq_def);
        }

        /* 7. KVC round-trip */
        int kvc_threw = 0;
        long kvc_got = -999999;
        @try {
            [q setValue:@(NSQualityOfServiceUtility) forKey:@"qualityOfService"];
            kvc_got = [[q valueForKey:@"qualityOfService"] integerValue];
        } @catch (NSException *ex) {
            kvc_threw = 1;
            fprintf(stderr, "EXCEPTION %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
        }
        check_bool("kvc_no_exception", !kvc_threw);
        check_eq_long("kvc_roundtrip_utility", kvc_got, (long)NSQualityOfServiceUtility);

        /* 8. underlyingQueue interaction */
        NSOperationQueue *q2 = [[NSOperationQueue alloc] init];
        dispatch_queue_t dq = dispatch_queue_create("org.edenos.qos.test", DISPATCH_QUEUE_SERIAL);
        int uq_threw = 0;
        safe_set_qos(q2, NSQualityOfServiceUserInitiated, &uq_threw);
        [q2 setUnderlyingQueue:dq];
        long after_uq = safe_get_qos(q2, &uq_threw);
        check_eq_long("underlying_queue_preserves_qos", after_uq,
                      (long)NSQualityOfServiceUserInitiated);
        safe_set_qos(q2, NSQualityOfServiceBackground, &uq_threw);
        long after_uq_set = safe_get_qos(q2, &uq_threw);
        check_eq_long("underlying_queue_allows_qos_update", after_uq_set,
                      (long)NSQualityOfServiceBackground);
        [q2 release];
        dispatch_release(dq);

        /* 9. Operation execution at each QoS level */
        NSOperationQueue *execQ = [[NSOperationQueue alloc] init];
        __block int executed = 0;
        long expected_block_qos[5] = {
            (long)QOS_CLASS_USER_INTERACTIVE, (long)QOS_CLASS_USER_INITIATED,
            (long)QOS_CLASS_UTILITY,          (long)QOS_CLASS_BACKGROUND,
            (long)QOS_CLASS_DEFAULT,
        };
        const char *block_qos_names[5] = {
            "exec_user_interactive_block_qos", "exec_user_initiated_block_qos",
            "exec_utility_block_qos",          "exec_background_block_qos",
            "exec_default_block_qos",
        };
        for (size_t i = 0; i < sizeof(valid_cases) / sizeof(valid_cases[0]); i++) {
            int set_threw = 0;
            __block long observed_qos = 0;
            safe_set_qos(execQ, valid_cases[i].qos, &set_threw);
            [execQ addOperationWithBlock:^{
                observed_qos = (long)qos_class_self();
                __sync_fetch_and_add(&executed, 1);
            }];
            [execQ waitUntilAllOperationsAreFinished];
            check_eq_long(block_qos_names[i], observed_qos, expected_block_qos[i]);
        }
        check_eq_long("exec_all_qos_levels_ran", (long)executed, 5);
        [execQ release];
        [q release];

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("FND-NSOPERATIONQUEUE-QOS-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
