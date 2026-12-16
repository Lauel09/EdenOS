// SPDX-License-Identifier: MPL-2.0
/* Shared host-safe keychain isolation helpers for EdenOS Security probes.
 * Guarantees zero macOS login-keychain prompts and zero mutations to the
 * user's real login keychain:
 *   1. Calls SecKeychainSetUserInteractionAllowed(false) before any Security
 *      call (and in forked children).
 *   2. Creates temporary keychains strictly inside $TMPDIR (never touching
 *      ~/Library/Keychains/login.keychain-db).
 *   3. Provides explicit kSecMatchSearchList / kSecUseKeychain scoping and
 *      unconditional cleanup (SecKeychainDelete + unlink) on exit.
 */
#ifndef EDEN_SEC_TEST_ISOLATE_H
#define EDEN_SEC_TEST_ISOLATE_H

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static unsigned int g_sec_test_kc_seq = 0;

static inline void sec_test_disable_ui(void) {
    (void)SecKeychainSetUserInteractionAllowed(false);
}

static inline const char *sec_test_tmpdir(void) {
    const char *td = getenv("TMPDIR");
    return (td && td[0]) ? td : "/tmp";
}

static inline void sec_test_temp_kc_path(char *buf, size_t sz, const char *tag) {
    const char *td = sec_test_tmpdir();
    size_t len = strlen(td);
    const char *sep = (len > 0 && td[len - 1] == '/') ? "" : "/";
    snprintf(buf, sz, "%s%s%s-%d-%u.keychain-db", td, sep,
             (tag && tag[0]) ? tag : "eden-sec", (int)getpid(), ++g_sec_test_kc_seq);
}

static inline OSStatus sec_test_create_temp_keychain(char *path, size_t path_sz,
                                                     const char *tag,
                                                     const char *password,
                                                     SecKeychainRef *out_kc) {
    sec_test_disable_ui();
    sec_test_temp_kc_path(path, path_sz, tag);
    unlink(path);
    const char *pw = password ? password : "edentest";
    return SecKeychainCreate(path, (UInt32)strlen(pw), pw, false, NULL, out_kc);
}

static inline void sec_test_cleanup_temp_keychain(SecKeychainRef *kc, const char *path) {
    if (kc && *kc) {
        (void)SecKeychainDelete(*kc);
        CFRelease(*kc);
        *kc = NULL;
    }
    if (path && path[0]) {
        unlink(path);
        char db[512];
        snprintf(db, sizeof db, "%s-db", path);
        unlink(db);
    }
}

static inline CFArrayRef sec_test_make_search_list(SecKeychainRef kc) {
    if (!kc) return NULL;
    const void *vals[1] = { kc };
    return CFArrayCreate(kCFAllocatorDefault, vals, 1, &kCFTypeArrayCallBacks);
}

#endif /* EDEN_SEC_TEST_ISOLATE_H */
