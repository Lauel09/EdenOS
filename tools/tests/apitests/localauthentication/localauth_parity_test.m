/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <LocalAuthentication/LocalAuthentication.h>
#import <dispatch/dispatch.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, actual);
    if (actual != expected) {
        fprintf(stderr, "FAIL %s: actual=%ld expected=%ld\n", key, actual, expected);
        g_fails++;
    }
}

static void check_double(const char *key, double actual, double expected, double tol) {
    g_checks++;
    printf("CHECK %s: %.3f\n", key, actual);
    if (fabs(actual - expected) > tol) {
        fprintf(stderr, "FAIL %s: actual=%.3f expected=%.3f\n", key, actual, expected);
        g_fails++;
    }
}

static void check_str(const char *key, const char *actual, const char *expected) {
    const char *safe = actual != NULL ? actual : "(null)";
    g_checks++;
    printf("CHECK %s: %s\n", key, safe);
    if (expected == NULL || actual == NULL || strcmp(actual, expected) != 0) {
        fprintf(stderr, "FAIL %s: actual=%s expected=%s\n", key, safe,
                expected != NULL ? expected : "(null)");
        g_fails++;
    }
}

int main(void) {
    @autoreleasepool {
        /* 1. Error domain & scalar constants */
        check_str("const.LAErrorDomain", [LAErrorDomain UTF8String],
                  "com.apple.LocalAuthentication");
        check_double("const.maxReuseDuration", LATouchIDAuthenticationMaximumAllowableReuseDuration,
                     300.0, 0.001);

        /* 2. LAPolicy enum values */
        check_int("enum.policy.biometrics", (long)LAPolicyDeviceOwnerAuthenticationWithBiometrics,
                  1);
        check_int("enum.policy.deviceOwner", (long)LAPolicyDeviceOwnerAuthentication, 2);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        check_int("enum.policy.watch", (long)LAPolicyDeviceOwnerAuthenticationWithWatch, 3);
        check_int("enum.policy.biometricsOrWatch",
                  (long)LAPolicyDeviceOwnerAuthenticationWithBiometricsOrWatch, 4);
#pragma clang diagnostic pop

        /* 3. LABiometryType enum values */
        check_int("enum.biometry.none", (long)LABiometryTypeNone, 0);
        check_int("enum.biometry.touchID", (long)LABiometryTypeTouchID, 1);
        check_int("enum.biometry.faceID", (long)LABiometryTypeFaceID, 2);
        check_int("enum.biometry.opticID", (long)LABiometryTypeOpticID, 4);

        /* 4. LAAccessControlOperation enum values */
        check_int("enum.acl.createItem", (long)LAAccessControlOperationCreateItem, 0);
        check_int("enum.acl.useItem", (long)LAAccessControlOperationUseItem, 1);
        check_int("enum.acl.createKey", (long)LAAccessControlOperationCreateKey, 2);
        check_int("enum.acl.useKeySign", (long)LAAccessControlOperationUseKeySign, 3);
        check_int("enum.acl.useKeyDecrypt", (long)LAAccessControlOperationUseKeyDecrypt, 4);
        check_int("enum.acl.useKeyKeyExchange", (long)LAAccessControlOperationUseKeyKeyExchange, 5);

        /* 5. LACredentialType enum values */
        check_int("enum.cred.appPassword", (long)LACredentialTypeApplicationPassword, 0);
        check_int("enum.cred.smartCardPIN", (long)LACredentialTypeSmartCardPIN, -3);

        /* 6. LAError enum values */
        check_int("enum.err.authFailed", (long)LAErrorAuthenticationFailed, -1);
        check_int("enum.err.userCancel", (long)LAErrorUserCancel, -2);
        check_int("enum.err.userFallback", (long)LAErrorUserFallback, -3);
        check_int("enum.err.systemCancel", (long)LAErrorSystemCancel, -4);
        check_int("enum.err.passcodeNotSet", (long)LAErrorPasscodeNotSet, -5);
        check_int("enum.err.biometryNotAvailable", (long)LAErrorBiometryNotAvailable, -6);
        check_int("enum.err.biometryNotEnrolled", (long)LAErrorBiometryNotEnrolled, -7);
        check_int("enum.err.biometryLockout", (long)LAErrorBiometryLockout, -8);
        check_int("enum.err.appCancel", (long)LAErrorAppCancel, -9);
        check_int("enum.err.invalidContext", (long)LAErrorInvalidContext, -10);
        check_int("enum.err.biometryNotPaired", (long)LAErrorBiometryNotPaired, -12);
        check_int("enum.err.biometryDisconnected", (long)LAErrorBiometryDisconnected, -13);
        check_int("enum.err.invalidDimensions", (long)LAErrorInvalidDimensions, -14);
        check_int("enum.err.notInteractive", (long)LAErrorNotInteractive, -1004);

        /* 7. LAContext initial defaults */
        LAContext *ctx = [[LAContext alloc] init];
        check_int("init.nonnil", ctx != nil ? 1 : 0, 1);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        check_int("init.domainState.nil", ctx.evaluatedPolicyDomainState == nil ? 1 : 0, 1);
#pragma clang diagnostic pop
        check_double("init.reuseDuration", ctx.touchIDAuthenticationAllowableReuseDuration, 0.0,
                     0.001);
        check_int("init.fallbackTitle.nil", ctx.localizedFallbackTitle == nil ? 1 : 0, 1);
        check_int("init.cancelTitle.nil", ctx.localizedCancelTitle == nil ? 1 : 0, 1);
        check_int("init.reason.nil", ctx.localizedReason == nil ? 1 : 0, 1);
        check_int("init.interactionNotAllowed", ctx.interactionNotAllowed ? 1 : 0, 0);
        check_int("init.cred.appPassword.unset",
                  [ctx isCredentialSet:LACredentialTypeApplicationPassword] ? 1 : 0, 0);
        check_int("init.cred.smartCardPIN.unset",
                  [ctx isCredentialSet:LACredentialTypeSmartCardPIN] ? 1 : 0, 0);

        /* 8. Empty localizedReason throws NSInvalidArgumentException */
        int threwInvalidArg = 0;
        @try {
            [ctx evaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics
                localizedReason:@""
                          reply:^(BOOL success, NSError *error) {
                              (void)success;
                              (void)error;
                          }];
        } @catch (NSException *ex) {
            if ([ex.name isEqualToString:NSInvalidArgumentException]) {
                threwInvalidArg = 1;
            }
        }
        check_int("eval.emptyReason.throws", threwInvalidArg, 1);

        /* Detect whether CoreAuthentication XPC is reachable (sandboxed macOS hosts
         * without mach-lookup to CoreAuthentication daemon return NSCocoaErrorDomain 4097/4099). */
        LAContext *probe = [[LAContext alloc] init];
        [probe invalidate];
        NSError *probeErr = nil;
        (void)[probe canEvaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics
                                 error:&probeErr];
        BOOL xpcBlocked = (probeErr != nil && [probeErr.domain isEqualToString:NSCocoaErrorDomain]);

        if (!xpcBlocked) {
            /* 9. Property getters/setters round-trip */
            ctx.localizedFallbackTitle = @"Use Passcode";
            ctx.localizedCancelTitle = @"Abort";
            ctx.localizedReason = @"Unlock vault";
            ctx.interactionNotAllowed = YES;
            ctx.touchIDAuthenticationAllowableReuseDuration = 42.5;

            check_str("prop.fallbackTitle", [ctx.localizedFallbackTitle UTF8String],
                      "Use Passcode");
            check_str("prop.cancelTitle", [ctx.localizedCancelTitle UTF8String], "Abort");
            check_str("prop.reason", [ctx.localizedReason UTF8String], "Unlock vault");
            check_int("prop.interactionNotAllowed", ctx.interactionNotAllowed ? 1 : 0, 1);
            check_double("prop.reuseDuration", ctx.touchIDAuthenticationAllowableReuseDuration,
                         42.5, 0.001);

            ctx.touchIDAuthenticationAllowableReuseDuration =
                LATouchIDAuthenticationMaximumAllowableReuseDuration;
            check_double("prop.reuseDuration.max", ctx.touchIDAuthenticationAllowableReuseDuration,
                         300.0, 0.001);

            ctx.touchIDAuthenticationAllowableReuseDuration = 0.0;
            check_double("prop.reuseDuration.zero", ctx.touchIDAuthenticationAllowableReuseDuration,
                         0.0, 0.001);

            /* 10. setCredential:type: / isCredentialSet: */
            NSData *pw = [@"secret" dataUsingEncoding:NSUTF8StringEncoding];
            BOOL setOk = [ctx setCredential:pw type:LACredentialTypeApplicationPassword];
            check_int("cred.set", setOk ? 1 : 0, 1);
            check_int("cred.isSet",
                      [ctx isCredentialSet:LACredentialTypeApplicationPassword] ? 1 : 0, 1);
            BOOL clrOk = [ctx setCredential:nil type:LACredentialTypeApplicationPassword];
            check_int("cred.clear", clrOk ? 1 : 0, 1);
            check_int("cred.afterClear",
                      [ctx isCredentialSet:LACredentialTypeApplicationPassword] ? 1 : 0, 0);

            /* 11. invalidate -> canEvaluatePolicy & evaluatePolicy fail with LAErrorInvalidContext */
            LAContext *invCtx = [[LAContext alloc] init];
            [invCtx invalidate];

            NSError *invErr = nil;
            BOOL canBio = [invCtx canEvaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics
                                              error:&invErr];
            check_int("invalidate.canEvalBio.ok", canBio ? 1 : 0, 0);
            check_str("invalidate.canEvalBio.domain", [invErr.domain UTF8String],
                      "com.apple.LocalAuthentication");
            check_int("invalidate.canEvalBio.code", (long)invErr.code, (long)LAErrorInvalidContext);

            NSError *invErr2 = nil;
            BOOL canDoa = [invCtx canEvaluatePolicy:LAPolicyDeviceOwnerAuthentication
                                              error:&invErr2];
            check_int("invalidate.canEvalDoa.ok", canDoa ? 1 : 0, 0);
            check_str("invalidate.canEvalDoa.domain", [invErr2.domain UTF8String],
                      "com.apple.LocalAuthentication");
            check_int("invalidate.canEvalDoa.code", (long)invErr2.code,
                      (long)LAErrorInvalidContext);

            dispatch_semaphore_t sem = dispatch_semaphore_create(0);
            __block BOOL evalOk = YES;
            __block NSString *evalDomain = nil;
            __block NSInteger evalCode = 0;
            [invCtx evaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics
                   localizedReason:@"Test invalidated context"
                             reply:^(BOOL success, NSError *error) {
                                 evalOk = success;
                                 evalDomain = [error.domain copy];
                                 evalCode = error.code;
                                 dispatch_semaphore_signal(sem);
                             }];
            long waitRc =
                dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
            check_int("invalidate.eval.completed", waitRc == 0 ? 1 : 0, 1);
            check_int("invalidate.eval.ok", evalOk ? 1 : 0, 0);
            check_str("invalidate.eval.domain", [evalDomain UTF8String],
                      "com.apple.LocalAuthentication");
            check_int("invalidate.eval.code", (long)evalCode, (long)LAErrorInvalidContext);
        }

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-FND-LOCALAUTH-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
