/* SPDX-License-Identifier: MPL-2.0 */
/* app_shared_quartzcore_tx_test.m — Host-first differential parity test for
 * APP-SHARED-QUARTZCORE-2: CATransaction, CATransactionGroup, CATransform3D,
 * CABase (CACurrentMediaTime), and CAMediaTimingFunction.
 */

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
        fprintf(stderr, "FAIL %s\n", name);
    }
}

static int nearly_eq_d(double a, double b, double eps) {
    return fabs(a - b) <= eps;
}

static int nearly_eq_f(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

static int xform_nearly_eq(CATransform3D a, CATransform3D b, double eps) {
    const CGFloat *pa = &a.m11;
    const CGFloat *pb = &b.m11;
    for (int i = 0; i < 16; i++) {
        if (fabs((double)pa[i] - (double)pb[i]) > eps) {
            return 0;
        }
    }
    return 1;
}

__attribute__((noinline)) static void install_stack_completion(int *order_ptr, int *slot_ptr) {
    int local_tag = 42;
    [CATransaction setCompletionBlock:^{
        if (local_tag == 42) {
            *slot_ptr = ++(*order_ptr);
        }
    }];
}

__attribute__((noinline)) static void clobber_stack_frame(void) {
    volatile unsigned char scrub[512];
    for (size_t i = 0; i < sizeof(scrub); i++) {
        scrub[i] = (unsigned char)(0xA5 ^ (i & 0xFF));
    }
    (void)scrub[0];
}

struct lock_probe_ctx {
    atomic_int entered;
    atomic_int acquired;
};

static void *lock_probe_worker(void *arg) {
    struct lock_probe_ctx *ctx = (struct lock_probe_ctx *)arg;
    atomic_store(&ctx->entered, 1);
    [CATransaction lock];
    atomic_store(&ctx->acquired, 1);
    [CATransaction unlock];
    return NULL;
}

static int check_timing_preset(NSString *name, float c1x, float c1y, float c2x, float c2y) {
    CAMediaTimingFunction *fn = [CAMediaTimingFunction functionWithName:name];
    if (fn == nil) {
        return 0;
    }
    float p0[2] = {-1, -1}, p1[2] = {-1, -1}, p2[2] = {-1, -1}, p3[2] = {-1, -1};
    [fn getControlPointAtIndex:0 values:p0];
    [fn getControlPointAtIndex:1 values:p1];
    [fn getControlPointAtIndex:2 values:p2];
    [fn getControlPointAtIndex:3 values:p3];
    return nearly_eq_f(p0[0], 0.0f, 1e-5f) && nearly_eq_f(p0[1], 0.0f, 1e-5f) &&
           nearly_eq_f(p1[0], c1x, 1e-5f) && nearly_eq_f(p1[1], c1y, 1e-5f) &&
           nearly_eq_f(p2[0], c2x, 1e-5f) && nearly_eq_f(p2[1], c2y, 1e-5f) &&
           nearly_eq_f(p3[0], 1.0f, 1e-5f) && nearly_eq_f(p3[1], 1.0f, 1e-5f);
}

int main(void) {
    @autoreleasepool {
        /* 1. CATransaction key constants & defaults */
        check("tx_key_duration",
              [kCATransactionAnimationDuration isEqualToString:@"animationDuration"]);
        check("tx_key_disable", [kCATransactionDisableActions isEqualToString:@"disableActions"]);
        check("tx_key_timing",
              [kCATransactionAnimationTimingFunction isEqualToString:@"animationTimingFunction"]);
        check("tx_key_completion",
              [kCATransactionCompletionBlock isEqualToString:@"completionBlock"]);

        check("tx_default_duration", nearly_eq_d([CATransaction animationDuration], 0.25, 1e-9));
        check("tx_default_disable", [CATransaction disableActions] == NO);
        check("tx_default_timing", [CATransaction animationTimingFunction] == nil);
        check("tx_default_completion", [CATransaction completionBlock] == nil);

        /* 2. Nested CATransaction begin/commit inheritance & nil override */
        CAMediaTimingFunction *easeIn =
            [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseIn];
        __block int outerRan = 0;

        [CATransaction begin];
        [CATransaction setAnimationDuration:1.5];
        [CATransaction setDisableActions:YES];
        [CATransaction setAnimationTimingFunction:easeIn];
        [CATransaction setValue:@"outerVal" forKey:@"appSharedKey"];
        [CATransaction setCompletionBlock:^{
            outerRan++;
        }];

        check("tx_outer_values",
              nearly_eq_d([CATransaction animationDuration], 1.5, 1e-9) &&
                  [CATransaction disableActions] == YES &&
                  [[CATransaction animationTimingFunction] isEqual:easeIn] &&
                  [[CATransaction valueForKey:@"appSharedKey"] isEqualToString:@"outerVal"] &&
                  [CATransaction completionBlock] != nil);

        [CATransaction begin];
        check("tx_inner_inherits_outer",
              nearly_eq_d([CATransaction animationDuration], 1.5, 1e-9) &&
                  [CATransaction disableActions] == YES &&
                  [[CATransaction animationTimingFunction] isEqual:easeIn] &&
                  [[CATransaction valueForKey:@"appSharedKey"] isEqualToString:@"outerVal"] &&
                  [CATransaction completionBlock] != nil);

        int nilSetThrew = 0;
        @try {
            [CATransaction setValue:nil forKey:@"appSharedKey"];
            [CATransaction setAnimationTimingFunction:nil];
            [CATransaction setCompletionBlock:nil];
        } @catch (NSException *ex) {
            (void)ex;
            nilSetThrew = 1;
        }
        check("tx_inner_set_nil_no_throw", nilSetThrew == 0);
        check("tx_inner_nil_overrides_outer",
              nilSetThrew == 0 && [CATransaction valueForKey:@"appSharedKey"] == nil &&
                  [CATransaction animationTimingFunction] == nil &&
                  [CATransaction completionBlock] == nil);

        [CATransaction setAnimationDuration:0.75];
        [CATransaction setDisableActions:NO];
        [CATransaction setValue:@"innerOnlyVal" forKey:@"innerOnlyKey"];
        check("tx_inner_overrides_scalars",
              nearly_eq_d([CATransaction animationDuration], 0.75, 1e-9) &&
                  [CATransaction disableActions] == NO &&
                  [[CATransaction valueForKey:@"innerOnlyKey"] isEqualToString:@"innerOnlyVal"]);

        [CATransaction commit];

        check("tx_restored_outer_after_inner_commit",
              nearly_eq_d([CATransaction animationDuration], 1.5, 1e-9) &&
                  [CATransaction disableActions] == YES &&
                  [[CATransaction animationTimingFunction] isEqual:easeIn] &&
                  [[CATransaction valueForKey:@"appSharedKey"] isEqualToString:@"outerVal"] &&
                  [CATransaction valueForKey:@"innerOnlyKey"] == nil &&
                  [CATransaction completionBlock] != nil && outerRan == 0);

        [CATransaction commit];
        check("tx_restored_defaults_after_outer_commit",
              nearly_eq_d([CATransaction animationDuration], 0.25, 1e-9) &&
                  [CATransaction disableActions] == NO &&
                  [CATransaction animationTimingFunction] == nil &&
                  [CATransaction valueForKey:@"appSharedKey"] == nil &&
                  [CATransaction completionBlock] == nil);

        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        check("tx_outer_completion_ran_once", outerRan == 1);

        /* 3. Stack-block copy & nested completion block execution order */
        int order = 0;
        int outerOrder = 0;
        int innerOrder = 0;

        [CATransaction begin];
        install_stack_completion(&order, &outerOrder);
        clobber_stack_frame();

        [CATransaction begin];
        install_stack_completion(&order, &innerOrder);
        clobber_stack_frame();
        [CATransaction commit];

        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        check("tx_nested_inner_completion_ran_first", innerOrder == 1 && outerOrder == 0);

        [CATransaction commit];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        check("tx_nested_outer_completion_ran_second", innerOrder == 1 && outerOrder == 2);

        /* Clearing completion block on a fresh transaction succeeds cleanly */
        [CATransaction begin];
        int clearThrew = 0;
        @try {
            [CATransaction setCompletionBlock:nil];
        } @catch (NSException *ex) {
            (void)ex;
            clearThrew = 1;
        }
        int clearedIsNil = ([CATransaction completionBlock] == nil);
        [CATransaction commit];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        check("tx_set_nil_completion_clean", clearThrew == 0 && clearedIsNil);

        /* 4. Recursive CATransaction lock / unlock & cross-thread mutual exclusion */
        [CATransaction lock];
        [CATransaction lock];
        struct lock_probe_ctx lctx;
        atomic_init(&lctx.entered, 0);
        atomic_init(&lctx.acquired, 0);
        pthread_t thr;
        int pcreate = pthread_create(&thr, NULL, lock_probe_worker, &lctx);
        for (int spin = 0; spin < 100 && atomic_load(&lctx.entered) == 0; spin++) {
            usleep(1000);
        }
        usleep(30000);
        int blocked_while_double_locked = (atomic_load(&lctx.acquired) == 0);
        [CATransaction unlock];
        usleep(20000);
        int still_blocked_while_single_locked = (atomic_load(&lctx.acquired) == 0);
        [CATransaction unlock];
        if (pcreate == 0) {
            pthread_join(thr, NULL);
        }
        int acquired_after_unlock = (atomic_load(&lctx.acquired) == 1);
        check("tx_lock_recursive_and_exclusive", pcreate == 0 && blocked_while_double_locked &&
                                                     still_blocked_while_single_locked &&
                                                     acquired_after_unlock);

        /* 5. CATransform3D math parity */
        check("xform_identity", CATransform3DIsIdentity(CATransform3DIdentity) == true);

        CATransform3D s234 = CATransform3DMakeScale(2.0, 3.0, 4.0);
        CATransform3D trOnScale = CATransform3DTranslate(s234, 10.0, 20.0, 30.0);
        CATransform3D trExpected =
            CATransform3DConcat(CATransform3DMakeTranslation(10.0, 20.0, 30.0), s234);
        check("xform_translate_scaled", xform_nearly_eq(trOnScale, trExpected, 1e-6) &&
                                            nearly_eq_d((double)trOnScale.m41, 20.0, 1e-6) &&
                                            nearly_eq_d((double)trOnScale.m42, 60.0, 1e-6) &&
                                            nearly_eq_d((double)trOnScale.m43, 120.0, 1e-6));

        CATransform3D rotZ90 = CATransform3DMakeRotation(M_PI / 2.0, 0.0, 0.0, 1.0);
        CATransform3D trOnRot = CATransform3DTranslate(rotZ90, 10.0, 0.0, 0.0);
        CATransform3D trOnRotExp =
            CATransform3DConcat(CATransform3DMakeTranslation(10.0, 0.0, 0.0), rotZ90);
        check("xform_translate_rotated", xform_nearly_eq(trOnRot, trOnRotExp, 1e-6) &&
                                             nearly_eq_d((double)trOnRot.m41, 0.0, 1e-6) &&
                                             nearly_eq_d((double)trOnRot.m42, 10.0, 1e-6));

        typedef CATransform3D (*rotate_fn_t)(CATransform3D, CGFloat, CGFloat, CGFloat, CGFloat);
        rotate_fn_t rotate_fn = (rotate_fn_t)dlsym(RTLD_DEFAULT, "CATransform3DRotate");
        check("xform_rotate_symbol_exported", rotate_fn != NULL);

        int rotate_ok = 0;
        if (rotate_fn != NULL) {
            CATransform3D base = CATransform3DTranslate(s234, 5.0, -3.0, 2.0);
            CATransform3D r1 = rotate_fn(base, 0.7, 1.0, 2.0, 3.0);
            CATransform3D r2 =
                CATransform3DConcat(CATransform3DMakeRotation(0.7, 1.0, 2.0, 3.0), base);
            rotate_ok = xform_nearly_eq(r1, r2, 1e-6);
        }
        check("xform_rotate_matches_concat", rotate_ok);

        CATransform3D scOnRot = CATransform3DScale(rotZ90, 2.0, 3.0, 4.0);
        CATransform3D scExpected =
            CATransform3DConcat(CATransform3DMakeScale(2.0, 3.0, 4.0), rotZ90);
        check("xform_scale_matches_concat", xform_nearly_eq(scOnRot, scExpected, 1e-6));

        CATransform3D rotZero = CATransform3DMakeRotation(1.23, 0.0, 0.0, 0.0);
        check("xform_make_rotation_zero_axis", CATransform3DIsIdentity(rotZero) == true);

        CATransform3D general =
            CATransform3DConcat(CATransform3DMakeRotation(0.6, 1.0, 2.0, 3.0),
                                CATransform3DConcat(CATransform3DMakeScale(2.0, 0.5, 3.0),
                                                    CATransform3DMakeTranslation(4.0, -5.0, 6.0)));
        CATransform3D invGeneral = CATransform3DInvert(general);
        CATransform3D prod = CATransform3DConcat(general, invGeneral);
        check("xform_invert_general", xform_nearly_eq(prod, CATransform3DIdentity, 1e-6));

        CATransform3D singular = CATransform3DMakeScale(0.0, 1.0, 1.0);
        singular.m41 = 5.0;
        CATransform3D invSingular = CATransform3DInvert(singular);
        check("xform_invert_singular_unchanged",
              CATransform3DEqualToTransform(invSingular, singular) == true);

        CGAffineTransform aff = CGAffineTransformMake(2.0, 0.5, -0.5, 3.0, 12.0, -7.0);
        CATransform3D fromAff = CATransform3DMakeAffineTransform(aff);
        CGAffineTransform backAff = CATransform3DGetAffineTransform(fromAff);
        check("xform_affine_roundtrip",
              CATransform3DIsAffine(fromAff) == true &&
                  CGAffineTransformEqualToTransform(aff, backAff) == true);

        CATransform3D nonAffZ = CATransform3DMakeTranslation(0.0, 0.0, 1.0);
        CATransform3D nonAffPersp = CATransform3DIdentity;
        nonAffPersp.m34 = -1.0 / 500.0;
        check("xform_non_affine_detected", CATransform3DIsAffine(nonAffZ) == false &&
                                               CATransform3DIsAffine(nonAffPersp) == false);

        /* 6. CABase: CACurrentMediaTime */
        CFTimeInterval t1 = CACurrentMediaTime();
        CFTimeInterval t2 = CACurrentMediaTime();
        usleep(15000);
        CFTimeInterval t3 = CACurrentMediaTime();
        check("media_time_positive_monotonic", isfinite(t1) && t1 > 0.0 && t2 >= t1 && t3 > t1 &&
                                                   (t3 - t1) >= 0.005 && (t3 - t1) < 5.0);

        /* 7. CAMediaTimingFunction presets, control points, isEqual & hash */
        check("timing_const_names",
              [kCAMediaTimingFunctionLinear isEqualToString:@"linear"] &&
                  [kCAMediaTimingFunctionEaseIn isEqualToString:@"easeIn"] &&
                  [kCAMediaTimingFunctionEaseOut isEqualToString:@"easeOut"] &&
                  [kCAMediaTimingFunctionEaseInEaseOut isEqualToString:@"easeInEaseOut"] &&
                  [kCAMediaTimingFunctionDefault isEqualToString:@"default"]);

        check("timing_preset_linear",
              check_timing_preset(kCAMediaTimingFunctionLinear, 0.0f, 0.0f, 1.0f, 1.0f));
        check("timing_preset_ease_in",
              check_timing_preset(kCAMediaTimingFunctionEaseIn, 0.42f, 0.0f, 1.0f, 1.0f));
        check("timing_preset_ease_out",
              check_timing_preset(kCAMediaTimingFunctionEaseOut, 0.0f, 0.0f, 0.58f, 1.0f));
        check("timing_preset_ease_in_out",
              check_timing_preset(kCAMediaTimingFunctionEaseInEaseOut, 0.42f, 0.0f, 0.58f, 1.0f));
        check("timing_preset_default",
              check_timing_preset(kCAMediaTimingFunctionDefault, 0.25f, 0.1f, 0.25f, 1.0f));

        CAMediaTimingFunction *linByName =
            [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionLinear];
        CAMediaTimingFunction *linByPts =
            [CAMediaTimingFunction functionWithControlPoints:0.0f:0.0f:1.0f:1.0f];
        CAMediaTimingFunction *defByName =
            [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionDefault];
        CAMediaTimingFunction *defByPts =
            [CAMediaTimingFunction functionWithControlPoints:0.25f:0.1f:0.25f:1.0f];
        CAMediaTimingFunction *easeOut =
            [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseOut];

        check("timing_is_equal_and_hash",
              [linByName isEqual:linByPts] && [linByName hash] == [linByPts hash] &&
                  [defByName isEqual:defByPts] && [defByName hash] == [defByPts hash] &&
                  ![easeIn isEqual:easeOut] && ![linByName isEqual:@"linear"] &&
                  ![linByName isEqual:nil]);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-QUARTZCORE-TX-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
