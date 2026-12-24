/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_servicemanagement_test.m -- Host-first differential parity probe
 * for APP-SHARED-SERVICEMANAGEMENT-1 (ServiceManagement.framework).
 *
 * Strictly macOS-clean: compiles and runs against stock MacOSX.sdk on host
 * macOS as the ground-truth oracle, and cross-compiled against MacOSX.sdk
 * on EdenOS arm64 HVF. Does NOT mutate any real host login items or jobs.
 */

#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#import <ServiceManagement/ServiceManagement.h>
#include <dispatch/dispatch.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

extern const CFStringRef kSMDomainLocalLaunchd;
extern const CFStringRef kSMInfoKeyAuthorizedClients;
extern const CFStringRef kSMInfoKeyPrivilegedExecutables;

static int g_checks = 0;
static int g_fails = 0;

static void emit_str(const char *key, const char *val) {
    g_checks++;
    printf("CHECK %s: %s\n", key, val ? val : "<NULL>");
}

static void expect_cond(const char *key, int cond, const char *val) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, val);
}

static const char *cfstr_utf8(CFStringRef s) {
    if (!s)
        return "<NULL>";
    return [(__bridge NSString *)s UTF8String];
}

static void check_nserr(const char *key, BOOL ok, NSError *err) {
    int err_nn = (err != nil) ? 1 : 0;
    const char *dom = (err && err.domain) ? [err.domain UTF8String] : "<nil>";
    int code_nz = (err && err.code != 0) ? 1 : 0;
    char buf[256];
    snprintf(buf, sizeof(buf), "ok=%d err=%d domain=%s code_nz=%d", ok ? 1 : 0, err_nn, dom,
             code_nz);
    int pass = (!ok && err_nn && strcmp(dom, "SMAppServiceErrorDomain") == 0 && code_nz);
    expect_cond(key, pass, buf);
}

static void check_cferr_nz(const char *key, Boolean ok, CFErrorRef err) {
    int err_nn = (err != NULL) ? 1 : 0;
    const char *dom = err ? cfstr_utf8(CFErrorGetDomain(err)) : "<NULL>";
    CFIndex code = err ? CFErrorGetCode(err) : 0;
    int code_nz = (code != 0) ? 1 : 0;
    char buf[256];
    snprintf(buf, sizeof(buf), "ok=%d err=%d domain=%s code_nz=%d", ok ? 1 : 0, err_nn, dom,
             code_nz);
    int pass = (!ok && err_nn && strcmp(dom, "CFErrorDomainLaunchd") == 0 && code_nz);
    if (err)
        CFRelease(err);
    expect_cond(key, pass, buf);
}

static void check_cferr_exact(const char *key, Boolean ok, CFErrorRef err, CFIndex expected_code) {
    int err_nn = (err != NULL) ? 1 : 0;
    const char *dom = err ? cfstr_utf8(CFErrorGetDomain(err)) : "<NULL>";
    CFIndex code = err ? CFErrorGetCode(err) : 0;
    char buf[256];
    snprintf(buf, sizeof(buf), "ok=%d err=%d domain=%s code=%ld", ok ? 1 : 0, err_nn, dom,
             (long)code);
    int pass = (!ok && err_nn && strcmp(dom, "CFErrorDomainLaunchd") == 0 && code == expected_code);
    if (err)
        CFRelease(err);
    expect_cond(key, pass, buf);
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

int main(void) {
    @autoreleasepool {
        /* 1. Exported domain / error / info string constants */
        emit_str("const_domain_system", cfstr_utf8(kSMDomainSystemLaunchd));
        emit_str("const_domain_user", cfstr_utf8(kSMDomainUserLaunchd));
        emit_str("const_domain_local", cfstr_utf8(kSMDomainLocalLaunchd));
        emit_str("const_err_ipc", cfstr_utf8(kSMErrorDomainIPC));
        emit_str("const_err_framework", cfstr_utf8(kSMErrorDomainFramework));
        emit_str("const_err_launchd", cfstr_utf8(kSMErrorDomainLaunchd));
        emit_str("const_info_auth_clients", cfstr_utf8(kSMInfoKeyAuthorizedClients));
        emit_str("const_info_priv_execs", cfstr_utf8(kSMInfoKeyPrivilegedExecutables));
        emit_str("const_app_service_err_domain",
                 SMAppServiceErrorDomain ? [SMAppServiceErrorDomain UTF8String] : "<NULL>");

        /* 2. Enum values & header macros */
        char buf[256];
        snprintf(buf, sizeof(buf), "%ld,%ld,%ld,%ld", (long)SMAppServiceStatusNotRegistered,
                 (long)SMAppServiceStatusEnabled, (long)SMAppServiceStatusRequiresApproval,
                 (long)SMAppServiceStatusNotFound);
        expect_cond("enum_status_vals", strcmp(buf, "0,1,2,3") == 0, buf);

        snprintf(buf, sizeof(buf), "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d", kSMErrorInternalFailure,
                 kSMErrorInvalidSignature, kSMErrorAuthorizationFailure, kSMErrorToolNotValid,
                 kSMErrorJobNotFound, kSMErrorServiceUnavailable, kSMErrorJobPlistNotFound,
                 kSMErrorJobMustBeEnabled, kSMErrorInvalidPlist, kSMErrorLaunchDeniedByUser,
                 kSMErrorAlreadyRegistered);
        expect_cond("enum_sm_errors", strcmp(buf, "2,3,4,5,6,7,8,9,10,11,12") == 0, buf);

        snprintf(buf, sizeof(buf), "%s|%s", kSMRightBlessPrivilegedHelper,
                 kSMRightModifySystemDaemons);
        expect_cond("macro_rights",
                    strcmp(buf, "com.apple.ServiceManagement.blesshelper|"
                                "com.apple.ServiceManagement.daemons.modify") == 0,
                    buf);

        /* 3. SMAppService factory, singleton, equality, hash, description, status */
        SMAppService *m1 = [SMAppService mainAppService];
        SMAppService *m2 = [SMAppService mainAppService];
        snprintf(buf, sizeof(buf), "ptr_eq=%d eq=%d hash_eq=%d", (m1 == m2) ? 1 : 0,
                 [m1 isEqual:m2] ? 1 : 0, ([m1 hash] == [m2 hash]) ? 1 : 0);
        expect_cond("sm_main_singleton",
                    (m1 != nil && m1 == m2 && [m1 isEqual:m2] && [m1 hash] == [m2 hash]), buf);
        emit_str("sm_main_desc", [[m1 description] UTF8String]);
        snprintf(buf, sizeof(buf), "%ld", (long)m1.status);
        emit_str("sm_main_status", buf);

        SMAppService *li1 =
            [SMAppService loginItemServiceWithIdentifier:@"com.edenos.nonexistent.loginitem.99999"];
        SMAppService *li2 =
            [SMAppService loginItemServiceWithIdentifier:@"com.edenos.nonexistent.loginitem.99999"];
        snprintf(buf, sizeof(buf), "ptr_eq=%d eq_self=%d eq_other=%d", (li1 == li2) ? 1 : 0,
                 [li1 isEqual:li1] ? 1 : 0, [li1 isEqual:li2] ? 1 : 0);
        expect_cond(
            "sm_login_identity",
            (li1 != nil && li2 != nil && li1 != li2 && [li1 isEqual:li1] && ![li1 isEqual:li2]),
            buf);
        emit_str("sm_login_desc", [[li1 description] UTF8String]);
        snprintf(buf, sizeof(buf), "%ld", (long)li1.status);
        emit_str("sm_login_status", buf);

        SMAppService *ag1 =
            [SMAppService agentServiceWithPlistName:@"com.edenos.nonexistent.agent.99999.plist"];
        SMAppService *ag2 =
            [SMAppService agentServiceWithPlistName:@"com.edenos.nonexistent.agent.99999.plist"];
        SMAppService *da1 =
            [SMAppService daemonServiceWithPlistName:@"com.edenos.nonexistent.agent.99999.plist"];
        snprintf(buf, sizeof(buf), "ptr_eq=%d eq_self=%d eq_other=%d eq_daemon=%d",
                 (ag1 == ag2) ? 1 : 0, [ag1 isEqual:ag1] ? 1 : 0, [ag1 isEqual:ag2] ? 1 : 0,
                 [ag1 isEqual:da1] ? 1 : 0);
        expect_cond("sm_agent_identity",
                    (ag1 != nil && ag2 != nil && da1 != nil && ag1 != ag2 && [ag1 isEqual:ag1] &&
                     ![ag1 isEqual:ag2] && ![ag1 isEqual:da1]),
                    buf);
        emit_str("sm_agent_desc", [[ag1 description] UTF8String]);
        snprintf(buf, sizeof(buf), "%ld", (long)ag1.status);
        emit_str("sm_agent_status", buf);

        emit_str("sm_daemon_desc", [[da1 description] UTF8String]);
        snprintf(buf, sizeof(buf), "%ld", (long)da1.status);
        emit_str("sm_daemon_status", buf);

        /* 4. SMAppService register/unregister error paths on nonexistent services */
        NSError *err = nil;
        BOOL ok = [li1 registerAndReturnError:&err];
        check_nserr("sm_login_reg_err", ok, err);

        err = nil;
        ok = [li1 unregisterAndReturnError:&err];
        check_nserr("sm_login_unreg_err", ok, err);

        err = nil;
        ok = [ag1 registerAndReturnError:&err];
        check_nserr("sm_agent_reg_err", ok, err);

        err = nil;
        ok = [ag1 unregisterAndReturnError:&err];
        check_nserr("sm_agent_unreg_err", ok, err);

        err = nil;
        ok = [da1 registerAndReturnError:&err];
        check_nserr("sm_daemon_reg_err", ok, err);

        err = nil;
        ok = [da1 unregisterAndReturnError:&err];
        check_nserr("sm_daemon_unreg_err", ok, err);

        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block NSError *asyncErr = nil;
        __block int called = 0;
        [ag1 unregisterWithCompletionHandler:^(NSError *_Nullable e) {
            asyncErr = e;
            called = 1;
            dispatch_semaphore_signal(sem);
        }];
        long waited =
            dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        const char *adom = (asyncErr && asyncErr.domain) ? [asyncErr.domain UTF8String] : "<nil>";
        int acode_nz = (asyncErr && asyncErr.code != 0) ? 1 : 0;
        snprintf(buf, sizeof(buf), "waited=%ld called=%d err=%d domain=%s code_nz=%d", waited,
                 called, asyncErr ? 1 : 0, adom, acode_nz);
        expect_cond("sm_agent_unreg_async",
                    (waited == 0 && called == 1 && asyncErr != nil &&
                     strcmp(adom, "SMAppServiceErrorDomain") == 0 && acode_nz == 1),
                    buf);

        /* 5. SMAppService +statusForLegacyURL: */
        NSURL *nonexistTmp =
            [NSURL fileURLWithPath:@"/tmp/com.edenos.nonexistent.legacy.99999.plist"];
        NSURL *nonexistSys = [NSURL
            fileURLWithPath:@"/Library/LaunchDaemons/com.edenos.nonexistent.legacy.99999.plist"];
        NSURL *httpUrl = [NSURL URLWithString:@"https://example.com/test.plist"];
        NSURL *nonPlist = [NSURL fileURLWithPath:@"/etc/hosts"];

        snprintf(buf, sizeof(buf), "%ld", (long)[SMAppService statusForLegacyURL:nonexistTmp]);
        emit_str("sm_legacy_nonexist_tmp", buf);
        snprintf(buf, sizeof(buf), "%ld", (long)[SMAppService statusForLegacyURL:nonexistSys]);
        emit_str("sm_legacy_nonexist_sys", buf);
        snprintf(buf, sizeof(buf), "%ld", (long)[SMAppService statusForLegacyURL:httpUrl]);
        emit_str("sm_legacy_http", buf);
        snprintf(buf, sizeof(buf), "%ld", (long)[SMAppService statusForLegacyURL:nonPlist]);
        emit_str("sm_legacy_nonplist", buf);

        NSString *tmpPlistPath =
            [NSString stringWithFormat:@"/tmp/com.edenos.sm.legacy.%d.plist", (int)getpid()];
        NSDictionary *tmpDict =
            @{@"Label" : @"com.edenos.sm.legacy.tmp",
              @"ProgramArguments" : @[ @"/usr/bin/true" ]};
        [tmpDict writeToFile:tmpPlistPath atomically:YES];
        SMAppServiceStatus tmpSt =
            [SMAppService statusForLegacyURL:[NSURL fileURLWithPath:tmpPlistPath]];
        [[NSFileManager defaultManager] removeItemAtPath:tmpPlistPath error:nil];
        snprintf(buf, sizeof(buf), "%ld", (long)tmpSt);
        emit_str("sm_legacy_valid_tmp_plist", buf);

        /* 6. C APIs: SMJobCopyDictionary, SMCopyAllJobDictionaries, SMJobSubmit, SMJobRemove, SMJobBless, SMLoginItemSetEnabled */
        CFDictionaryRef d1 =
            SMJobCopyDictionary(kSMDomainUserLaunchd, CFSTR("com.edenos.nonexistent.job.99999"));
        CFDictionaryRef d2 =
            SMJobCopyDictionary(kSMDomainSystemLaunchd, CFSTR("com.edenos.nonexistent.job.99999"));
        CFDictionaryRef d3 = SMJobCopyDictionary(CFSTR("com.edenos.invalid.domain"),
                                                 CFSTR("com.edenos.nonexistent.job.99999"));
        CFDictionaryRef d4 = SMJobCopyDictionary(NULL, CFSTR("com.edenos.nonexistent.job.99999"));
        snprintf(buf, sizeof(buf), "user=%d sys=%d invdom=%d null=%d", d1 != NULL, d2 != NULL,
                 d3 != NULL, d4 != NULL);
        expect_cond("sm_job_copy_nonexist", (!d1 && !d2 && !d3 && !d4), buf);
        if (d1)
            CFRelease(d1);
        if (d2)
            CFRelease(d2);
        if (d3)
            CFRelease(d3);
        if (d4)
            CFRelease(d4);

        CFArrayRef a1 = SMCopyAllJobDictionaries(kSMDomainUserLaunchd);
        CFArrayRef a2 = SMCopyAllJobDictionaries(kSMDomainSystemLaunchd);
        CFArrayRef a3 = SMCopyAllJobDictionaries(CFSTR("com.edenos.invalid.domain"));
        CFArrayRef a4 = SMCopyAllJobDictionaries(NULL);
        int t1 = (a1 != NULL && CFGetTypeID(a1) == CFArrayGetTypeID()) ? 1 : 0;
        int t2 = (a2 != NULL && CFGetTypeID(a2) == CFArrayGetTypeID()) ? 1 : 0;
        int t3 = (a3 != NULL && CFGetTypeID(a3) == CFArrayGetTypeID()) ? 1 : 0;
        int t4 = (a4 != NULL && CFGetTypeID(a4) == CFArrayGetTypeID()) ? 1 : 0;
        snprintf(buf, sizeof(buf), "user=%d,%d sys=%d,%d invdom=%d,%d null=%d,%d", a1 != NULL, t1,
                 a2 != NULL, t2, a3 != NULL, t3, a4 != NULL, t4);
        expect_cond("sm_copy_all_types", (t1 && t2 && t3 && t4), buf);
        if (a1)
            CFRelease(a1);
        if (a2)
            CFRelease(a2);
        if (a3)
            CFRelease(a3);
        if (a4)
            CFRelease(a4);

        CFErrorRef cferr = NULL;
        NSDictionary *emptyDict = @{};
        Boolean bok =
            SMJobSubmit(kSMDomainUserLaunchd, (__bridge CFDictionaryRef)emptyDict, NULL, &cferr);
        check_cferr_nz("sm_job_submit_empty", bok, cferr);

        cferr = NULL;
        bok = SMJobSubmit(CFSTR("com.edenos.invalid.domain"), (__bridge CFDictionaryRef)emptyDict,
                          NULL, &cferr);
        check_cferr_nz("sm_job_submit_invdom", bok, cferr);

        cferr = NULL;
        bok = SMJobSubmit(NULL, (__bridge CFDictionaryRef)emptyDict, NULL, &cferr);
        check_cferr_nz("sm_job_submit_nulldom", bok, cferr);

        CFErrorRef rmErr1 = NULL, rmErr2 = NULL, rmErr3 = NULL;
        Boolean rm1 = SMJobRemove(kSMDomainUserLaunchd, CFSTR("com.edenos.nonexistent.job.99999"),
                                  NULL, false, &rmErr1);
        Boolean rm2 = SMJobRemove(CFSTR("com.edenos.invalid.domain"),
                                  CFSTR("com.edenos.nonexistent.job.99999"), NULL, false, &rmErr2);
        Boolean rm3 =
            SMJobRemove(NULL, CFSTR("com.edenos.nonexistent.job.99999"), NULL, false, &rmErr3);
        snprintf(buf, sizeof(buf), "user=%d,%d invdom=%d,%d null=%d,%d", rm1 ? 1 : 0,
                 rmErr1 ? 1 : 0, rm2 ? 1 : 0, rmErr2 ? 1 : 0, rm3 ? 1 : 0, rmErr3 ? 1 : 0);
        expect_cond("sm_job_remove_nonexist", (rm1 && !rmErr1 && rm2 && !rmErr2 && rm3 && !rmErr3),
                    buf);
        if (rmErr1)
            CFRelease(rmErr1);
        if (rmErr2)
            CFRelease(rmErr2);
        if (rmErr3)
            CFRelease(rmErr3);

        cferr = NULL;
        bok = SMJobBless(kSMDomainSystemLaunchd, CFSTR("com.edenos.nonexistent.helper.99999"), NULL,
                         &cferr);
        check_cferr_exact("sm_job_bless_nonexist", bok, cferr, kSMErrorInternalFailure);

        cferr = NULL;
        bok = SMJobBless(kSMDomainUserLaunchd, CFSTR("com.edenos.nonexistent.helper.99999"), NULL,
                         &cferr);
        check_cferr_exact("sm_job_bless_userdom", bok, cferr, kSMErrorInternalFailure);

        cferr = NULL;
        bok = SMJobBless(CFSTR("com.edenos.invalid.domain"),
                         CFSTR("com.edenos.nonexistent.helper.99999"), NULL, &cferr);
        check_cferr_exact("sm_job_bless_invdom", bok, cferr, kSMErrorInternalFailure);

        cferr = NULL;
        bok = SMJobBless(NULL, CFSTR("com.edenos.nonexistent.helper.99999"), NULL, &cferr);
        check_cferr_exact("sm_job_bless_nulldom", bok, cferr, kSMErrorInternalFailure);

        Boolean liOff =
            SMLoginItemSetEnabled(CFSTR("com.edenos.nonexistent.loginitem.99999"), false);
        Boolean liOn = SMLoginItemSetEnabled(CFSTR("com.edenos.nonexistent.loginitem.99999"), true);
        snprintf(buf, sizeof(buf), "off=%d on=%d", liOff ? 1 : 0, liOn ? 1 : 0);
        expect_cond("sm_login_item_set_nonexist", (!liOff && !liOn), buf);
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-SERVICEMANAGEMENT-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}

#pragma clang diagnostic pop
