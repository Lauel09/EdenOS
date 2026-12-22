/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <LocalAuthentication/LocalAuthentication.h>
#import <dispatch/dispatch.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, actual);
    if (actual != expected) {
        g_fails++;
    }
}

static int count_open_sockets(void) {
    int count = 0;
    for (int fd = 0; fd < 256; fd++) {
        struct stat st;
        if (fstat(fd, &st) == 0 && S_ISSOCK(st.st_mode)) {
            count++;
        }
    }
    return count;
}

int main(void) {
    @autoreleasepool {
        int socketsBefore = count_open_sockets();

        /* 1. Headless EdenOS VM has no biometric hardware */
        LAContext *ctx = [[LAContext alloc] init];
        check_int("eden.biometryType", (long)ctx.biometryType, (long)LABiometryTypeNone);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        check_int("eden.domainState.nil", ctx.evaluatedPolicyDomainState == nil ? 1 : 0, 1);
#pragma clang diagnostic pop

        /* 2. Biometric policy fails cleanly with LAErrorBiometryNotAvailable */
        NSError *err = nil;
        BOOL canBio = [ctx canEvaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics
                                       error:&err];
        check_int("eden.canEvalBio.ok", canBio ? 1 : 0, 0);
        check_int("eden.canEvalBio.domain",
                  (err != nil && [err.domain isEqualToString:LAErrorDomain]) ? 1 : 0, 1);
        check_int("eden.canEvalBio.code", (long)err.code, (long)LAErrorBiometryNotAvailable);

        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block BOOL evalOk = YES;
        __block NSString *evalDomain = nil;
        __block NSInteger evalCode = 0;
        [ctx evaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics
            localizedReason:@"Verify Eden biometric unavailability"
                      reply:^(BOOL success, NSError *error) {
                          evalOk = success;
                          evalDomain = [error.domain copy];
                          evalCode = error.code;
                          dispatch_semaphore_signal(sem);
                      }];
        long waitRc =
            dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        check_int("eden.evalBio.completed", waitRc == 0 ? 1 : 0, 1);
        check_int("eden.evalBio.ok", evalOk ? 1 : 0, 0);
        check_int("eden.evalBio.domain",
                  (evalDomain != nil && [evalDomain isEqualToString:LAErrorDomain]) ? 1 : 0, 1);
        check_int("eden.evalBio.code", (long)evalCode, (long)LAErrorBiometryNotAvailable);

        /* 3. interactionNotAllowed on DeviceOwnerAuthentication returns LAErrorNotInteractive */
        ctx.interactionNotAllowed = YES;
        NSError *niErr = nil;
        BOOL canDoa = [ctx canEvaluatePolicy:LAPolicyDeviceOwnerAuthentication error:&niErr];
        check_int("eden.nonInteractive.ok", canDoa ? 1 : 0, 0);
        check_int("eden.nonInteractive.domain",
                  (niErr != nil && [niErr.domain isEqualToString:LAErrorDomain]) ? 1 : 0, 1);
        check_int("eden.nonInteractive.code", (long)niErr.code, (long)LAErrorNotInteractive);

        /* 4. evaluateAccessControl fails cleanly */
        ctx.interactionNotAllowed = NO;
        dispatch_semaphore_t aclSem = dispatch_semaphore_create(0);
        __block BOOL aclOk = YES;
        __block NSString *aclDomain = nil;
        __block NSInteger aclCode = 0;
        [ctx evaluateAccessControl:NULL
                         operation:LAAccessControlOperationUseItem
                   localizedReason:@"Verify Eden ACL evaluation"
                             reply:^(BOOL success, NSError *error) {
                                 aclOk = success;
                                 aclDomain = [error.domain copy];
                                 aclCode = error.code;
                                 dispatch_semaphore_signal(aclSem);
                             }];
        long aclWait =
            dispatch_semaphore_wait(aclSem, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        check_int("eden.evalAcl.completed", aclWait == 0 ? 1 : 0, 1);
        check_int("eden.evalAcl.ok", aclOk ? 1 : 0, 0);
        check_int("eden.evalAcl.domain",
                  (aclDomain != nil && [aclDomain isEqualToString:LAErrorDomain]) ? 1 : 0, 1);
        check_int("eden.evalAcl.code", (long)aclCode, (long)LAErrorBiometryNotAvailable);

        /* 5. Defensive clamping of touchIDAuthenticationAllowableReuseDuration */
        ctx.touchIDAuthenticationAllowableReuseDuration = 999.0;
        check_int("eden.reuseDuration.clampHigh",
                  ctx.touchIDAuthenticationAllowableReuseDuration == 300.0 ? 1 : 0, 1);
        ctx.touchIDAuthenticationAllowableReuseDuration = -5.0;
        check_int("eden.reuseDuration.clampLow",
                  ctx.touchIDAuthenticationAllowableReuseDuration == 0.0 ? 1 : 0, 1);

        /* 6. invalidate clears credentials and yields LAErrorInvalidContext */
        NSData *pw = [@"eden-secret" dataUsingEncoding:NSUTF8StringEncoding];
        check_int("eden.cred.set",
                  [ctx setCredential:pw type:LACredentialTypeApplicationPassword] ? 1 : 0, 1);
        check_int("eden.cred.isSet",
                  [ctx isCredentialSet:LACredentialTypeApplicationPassword] ? 1 : 0, 1);
        [ctx invalidate];
        check_int("eden.cred.afterInvalidate",
                  [ctx isCredentialSet:LACredentialTypeApplicationPassword] ? 1 : 0, 0);
        check_int("eden.cred.setAfterInvalidate",
                  [ctx setCredential:pw type:LACredentialTypeApplicationPassword] ? 1 : 0, 0);

        NSError *invErr = nil;
        BOOL canAfterInv = [ctx canEvaluatePolicy:LAPolicyDeviceOwnerAuthenticationWithBiometrics
                                            error:&invErr];
        check_int("eden.invalidate.ok", canAfterInv ? 1 : 0, 0);
        check_int("eden.invalidate.code", (long)invErr.code, (long)LAErrorInvalidContext);

        /* 7. Zero network sockets opened */
        int socketsAfter = count_open_sockets();
        check_int("eden.zero_new_sockets", (socketsAfter - socketsBefore) == 0 ? 1 : 0, 1);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-FND-LOCALAUTH-EDEN-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
