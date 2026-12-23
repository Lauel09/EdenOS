/* SPDX-License-Identifier: MPL-2.0
 *
 * Host-first differential parity test for APP-VSCODIUM-SYSCONF-1:
 *   - kSCDynamicStoreUseSessionKeys export, CFString type, and "UseSessionKeys" value
 *   - SCDynamicStoreKeyCreate* helpers
 *   - SCDynamicStoreCreateWithOptions option validation and session-key semantics
 */

#include <CoreFoundation/CoreFoundation.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void emit_check_int(const char *id, int value, int expected) {
    g_checks++;
    printf("CHECK %s: %d\n", id, value);
    if (value != expected) {
        g_fails++;
        fprintf(stderr, "FAIL %s: got=%d expected=%d\n", id, value, expected);
    }
}

static void emit_check_str(const char *id, const char *value, const char *expected) {
    g_checks++;
    printf("CHECK %s: %s\n", id, value ? value : "(null)");
    if ((value == NULL) || (strcmp(value, expected) != 0)) {
        g_fails++;
        fprintf(stderr, "FAIL %s: got=%s expected=%s\n", id, value ? value : "(null)", expected);
    }
}

static void check_cfstring(const char *id, CFStringRef s, const char *expected) {
    char buf[256] = {0};
    if ((s != NULL) && (CFGetTypeID(s) == CFStringGetTypeID())) {
        (void)CFStringGetCString(s, buf, (CFIndex)sizeof(buf), kCFStringEncodingUTF8);
    }
    emit_check_str(id, buf, expected);
}

int main(void) {
    /* 1. kSCDynamicStoreUseSessionKeys constant identity and value */
    emit_check_int("key_nonnull", kSCDynamicStoreUseSessionKeys != NULL, 1);
    emit_check_int("key_is_cfstring",
                   (kSCDynamicStoreUseSessionKeys != NULL) &&
                       (CFGetTypeID(kSCDynamicStoreUseSessionKeys) == CFStringGetTypeID()),
                   1);
    check_cfstring("key_value", kSCDynamicStoreUseSessionKeys, "UseSessionKeys");
    emit_check_int("key_equal_cfstr",
                   (kSCDynamicStoreUseSessionKeys != NULL) &&
                       CFEqual(kSCDynamicStoreUseSessionKeys, CFSTR("UseSessionKeys")),
                   1);
    emit_check_int("key_length",
                   (kSCDynamicStoreUseSessionKeys != NULL)
                       ? (int)CFStringGetLength(kSCDynamicStoreUseSessionKeys)
                       : -1,
                   14);
    emit_check_int("store_typeid_nonzero", SCDynamicStoreGetTypeID() != 0, 1);

    /* 2. Options dictionary construction & key lookup */
    const void *k = kSCDynamicStoreUseSessionKeys;
    const void *vTrue = kCFBooleanTrue;
    const void *vFalse = kCFBooleanFalse;
    CFDictionaryRef optsTrue = CFDictionaryCreate(
        NULL, &k, &vTrue, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionaryRef optsFalse = CFDictionaryCreate(
        NULL, &k, &vFalse, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionaryRef optsEmpty = CFDictionaryCreate(
        NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    emit_check_int("opts_true_lookup",
                   (optsTrue != NULL) &&
                       (CFDictionaryGetValue(optsTrue, CFSTR("UseSessionKeys")) == kCFBooleanTrue),
                   1);
    emit_check_int(
        "opts_false_lookup",
        (optsFalse != NULL) &&
            (CFDictionaryGetValue(optsFalse, CFSTR("UseSessionKeys")) == kCFBooleanFalse),
        1);

    /* 3. SCDynamicStoreKey helpers */
    CFStringRef kProxies = SCDynamicStoreKeyCreateProxies(NULL);
    check_cfstring("key_proxies", kProxies, "State:/Network/Global/Proxies");
    if (kProxies != NULL)
        CFRelease(kProxies);

    CFStringRef kConsole = SCDynamicStoreKeyCreateConsoleUser(NULL);
    check_cfstring("key_console_user", kConsole, "State:/Users/ConsoleUser");
    if (kConsole != NULL)
        CFRelease(kConsole);

    CFStringRef kComp = SCDynamicStoreKeyCreateComputerName(NULL);
    check_cfstring("key_computer_name", kComp, "Setup:/System");
    if (kComp != NULL)
        CFRelease(kComp);

    CFStringRef kHost = SCDynamicStoreKeyCreateHostNames(NULL);
    check_cfstring("key_hostnames", kHost, "Setup:/Network/HostNames");
    if (kHost != NULL)
        CFRelease(kHost);

    /* 4. Invalid options type must fail cleanly without crashing */
    SCDynamicStoreRef badDictStore =
        SCDynamicStoreCreateWithOptions(NULL, CFSTR("app.vscodium.sysconf.baddict"),
                                        (CFDictionaryRef)CFSTR("not-a-dictionary"), NULL, NULL);
    emit_check_int("invalid_nondict_rejected", badDictStore == NULL, 1);
    if (badDictStore != NULL)
        CFRelease(badDictStore);

    /* 5. Live configd session checks (skipped only if host Seatbelt blocks configd with 1100) */
    SCDynamicStoreRef probe = SCDynamicStoreCreateWithOptions(
        NULL, CFSTR("app.vscodium.sysconf.probe"), NULL, NULL, NULL);
    int probeErr = SCError();
    if ((probe == NULL) && (probeErr == 1100)) {
        fprintf(stderr, "NOTE: host sandbox blocked configd bootstrap (err=1100); skipping live "
                        "session checks\n");
    } else {
        emit_check_int("create_null_opts", probe != NULL, 1);
        if (probe != NULL)
            CFRelease(probe);

        SCDynamicStoreRef sEmpty = SCDynamicStoreCreateWithOptions(
            NULL, CFSTR("app.vscodium.sysconf.empty"), optsEmpty, NULL, NULL);
        emit_check_int("create_empty_opts", sEmpty != NULL, 1);
        if (sEmpty != NULL)
            CFRelease(sEmpty);

        SCDynamicStoreRef sTrue = SCDynamicStoreCreateWithOptions(
            NULL, CFSTR("app.vscodium.sysconf.true"), optsTrue, NULL, NULL);
        emit_check_int("create_session_keys_true", sTrue != NULL, 1);

        SCDynamicStoreRef sFalse = SCDynamicStoreCreateWithOptions(
            NULL, CFSTR("app.vscodium.sysconf.false"), optsFalse, NULL, NULL);
        emit_check_int("create_session_keys_false", sFalse != NULL, 1);

        /* Invalid value type for kSCDynamicStoreUseSessionKeys */
        const void *vBad = CFSTR("not-a-bool");
        CFDictionaryRef optsBadVal = CFDictionaryCreate(
            NULL, &k, &vBad, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        SCDynamicStoreRef sBadVal = SCDynamicStoreCreateWithOptions(
            NULL, CFSTR("app.vscodium.sysconf.badval"), optsBadVal, NULL, NULL);
        if (sBadVal != NULL)
            CFRelease(sBadVal);
        if (optsBadVal != NULL)
            CFRelease(optsBadVal);
        emit_check_int("invalid_nonbool_rejected", sBadVal == NULL, 1);

        /* Read-only proxy query through session-keys store */
        CFDictionaryRef proxies = (sTrue != NULL) ? SCDynamicStoreCopyProxies(sTrue) : NULL;
        emit_check_int("copy_proxies_nonnull", proxies != NULL, 1);
        if (proxies != NULL)
            CFRelease(proxies);

        /* Root-only dynamic store session-key write/read/update/remove roundtrip */
        if ((sTrue != NULL) && (geteuid() == 0)) {
            CFStringRef testKey = CFSTR("State:/EdenTest/VSCodiumSysconf/SessionKey");
            (void)SCDynamicStoreRemoveValue(sTrue, testKey);

            Boolean added = SCDynamicStoreAddValue(sTrue, testKey, CFSTR("val1"));
            CFPropertyListRef got1 = SCDynamicStoreCopyValue(sTrue, testKey);
            int got1Ok = (got1 != NULL) && (CFGetTypeID(got1) == CFStringGetTypeID()) &&
                         CFEqual(got1, CFSTR("val1"));
            if (got1 != NULL)
                CFRelease(got1);

            Boolean updated = SCDynamicStoreSetValue(sTrue, testKey, CFSTR("val2"));
            CFPropertyListRef got2 = SCDynamicStoreCopyValue(sTrue, testKey);
            int got2Ok = (got2 != NULL) && (CFGetTypeID(got2) == CFStringGetTypeID()) &&
                         CFEqual(got2, CFSTR("val2"));
            if (got2 != NULL)
                CFRelease(got2);

            Boolean removed = SCDynamicStoreRemoveValue(sTrue, testKey);
            CFPropertyListRef got3 = SCDynamicStoreCopyValue(sTrue, testKey);
            int got3Nil = (got3 == NULL);
            if (got3 != NULL)
                CFRelease(got3);

            emit_check_int("session_add_copy_set_remove",
                           added && got1Ok && updated && got2Ok && removed && got3Nil, 1);
        }

        if (sTrue != NULL)
            CFRelease(sTrue);
        if (sFalse != NULL)
            CFRelease(sFalse);
    }

    if (optsTrue != NULL)
        CFRelease(optsTrue);
    if (optsFalse != NULL)
        CFRelease(optsFalse);
    if (optsEmpty != NULL)
        CFRelease(optsEmpty);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VSCODIUM-SYSCONF-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}
