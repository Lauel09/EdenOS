/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenOS-specific LaunchServices handler persistence unit test.
 * Tests synthetic unregistered bundle-ID roundtrips for URL-scheme and
 * content-type role handlers (kept under unittests/ because stock macOS lsd
 * restricts synthetic unregistered bundle IDs, lowercases returned IDs,
 * excludes unregistered overrides from LSCopyAllHandlersForURLScheme, and
 * persists mutations globally with no delete API).
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("UNIT_CHECK %s: ok=%d\n", name, cond ? 1 : 0);
}

static int cfstr_equals_cstr(CFStringRef s, const char *expected) {
    char buf[256];
    if (s == NULL) {
        return 0;
    }
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        return 0;
    }
    return strcmp(buf, expected) == 0;
}

int main(void) {
    /* 1. URL-scheme handler set / case-insensitive get / copy-all / overwrite / clear */
    {
        int rtOk = 1;
        OSStatus rc1 = LSSetDefaultHandlerForURLScheme(CFSTR("x-eden-probe-scheme-731"),
                                                       CFSTR("org.eden.probe.Browser"));
        if (rc1 != noErr) {
            rtOk = 0;
        }
        CFStringRef got1 = LSCopyDefaultHandlerForURLScheme(CFSTR("X-EDEN-PROBE-SCHEME-731"));
        if (!cfstr_equals_cstr(got1, "org.eden.probe.Browser")) {
            rtOk = 0;
        }
        if (got1) {
            CFRelease(got1);
        }

        CFArrayRef all = LSCopyAllHandlersForURLScheme(CFSTR("x-eden-probe-scheme-731"));
        int foundInAll = 0;
        if (all != NULL) {
            CFIndex n = CFArrayGetCount(all);
            for (CFIndex i = 0; i < n; i++) {
                CFStringRef item = (CFStringRef)CFArrayGetValueAtIndex(all, i);
                if (cfstr_equals_cstr(item, "org.eden.probe.Browser")) {
                    foundInAll = 1;
                    break;
                }
            }
            CFRelease(all);
        }
        if (!foundInAll) {
            rtOk = 0;
        }

        if (LSSetDefaultHandlerForURLScheme(CFSTR("x-eden-probe-scheme-731"),
                                            CFSTR("org.eden.probe.Browser2")) != noErr) {
            rtOk = 0;
        }
        CFStringRef got2 = LSCopyDefaultHandlerForURLScheme(CFSTR("x-eden-probe-scheme-731"));
        if (!cfstr_equals_cstr(got2, "org.eden.probe.Browser2")) {
            rtOk = 0;
        }
        if (got2) {
            CFRelease(got2);
        }

        /* Clean up test override and confirm removal */
        (void)LSSetDefaultHandlerForURLScheme(CFSTR("x-eden-probe-scheme-731"), CFSTR(""));
        CFStringRef cleared = LSCopyDefaultHandlerForURLScheme(CFSTR("x-eden-probe-scheme-731"));
        if (cleared != NULL) {
            rtOk = 0;
            CFRelease(cleared);
        }

        check_bool("ls_url_scheme_roundtrip", rtOk);
    }

    /* 2. Content-type role handler set / get / role separation / clear */
    {
        int ctOk = 1;
        OSStatus rc1 = LSSetDefaultRoleHandlerForContentType(
            CFSTR("org.eden.probe-uti-731"), kLSRolesViewer, CFSTR("org.eden.probe.Viewer"));
        if (rc1 != noErr) {
            ctOk = 0;
        }
        CFStringRef gotViewer =
            LSCopyDefaultRoleHandlerForContentType(CFSTR("org.eden.probe-uti-731"), kLSRolesViewer);
        if (!cfstr_equals_cstr(gotViewer, "org.eden.probe.Viewer")) {
            ctOk = 0;
        }
        if (gotViewer) {
            CFRelease(gotViewer);
        }

        if (LSSetDefaultRoleHandlerForContentType(CFSTR("org.eden.probe-uti-731"), kLSRolesAll,
                                                  CFSTR("org.eden.probe.AllRole")) != noErr) {
            ctOk = 0;
        }
        CFStringRef gotAll =
            LSCopyDefaultRoleHandlerForContentType(CFSTR("org.eden.probe-uti-731"), kLSRolesAll);
        if (!cfstr_equals_cstr(gotAll, "org.eden.probe.AllRole")) {
            ctOk = 0;
        }
        if (gotAll) {
            CFRelease(gotAll);
        }

        /* Clean up test overrides and confirm removal */
        (void)LSSetDefaultRoleHandlerForContentType(CFSTR("org.eden.probe-uti-731"), kLSRolesViewer,
                                                    CFSTR(""));
        (void)LSSetDefaultRoleHandlerForContentType(CFSTR("org.eden.probe-uti-731"), kLSRolesAll,
                                                    CFSTR(""));
        CFStringRef cleared =
            LSCopyDefaultRoleHandlerForContentType(CFSTR("org.eden.probe-uti-731"), kLSRolesAll);
        if (cleared != NULL) {
            ctOk = 0;
            CFRelease(cleared);
        }

        check_bool("ls_content_type_roundtrip", ctOk);
    }

    /* 3. Parameter validation */
    {
        CFStringRef nullStr = NULL;
        OSStatus r1 = LSSetDefaultHandlerForURLScheme(nullStr, CFSTR("org.eden.probe.Browser"));
        OSStatus r2 = LSSetDefaultHandlerForURLScheme(CFSTR("x-eden-probe-scheme-731"), nullStr);
        OSStatus r3 = LSSetDefaultHandlerForURLScheme(CFSTR(""), CFSTR("org.eden.probe.Browser"));
        OSStatus r4 = LSSetDefaultRoleHandlerForContentType(nullStr, kLSRolesAll,
                                                            CFSTR("org.eden.probe.Viewer"));
        OSStatus r5 = LSSetDefaultRoleHandlerForContentType(CFSTR("org.eden.probe-uti-731"), 0,
                                                            CFSTR("org.eden.probe.Viewer"));
        OSStatus r6 = LSSetDefaultRoleHandlerForContentType(CFSTR("org.eden.probe-uti-731"),
                                                            kLSRolesAll, nullStr);
        check_bool("ls_handler_param_validation", r1 == paramErr && r2 == paramErr &&
                                                      r3 == paramErr && r4 == paramErr &&
                                                      r5 == paramErr && r6 == paramErr);
    }

    printf("UNIT_CHECKS=%d\n", g_checks);
    printf("UNIT_FAILS=%d\n", g_fails);
    printf("HB-FND-CORESERVICES-LS-UNIT-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
