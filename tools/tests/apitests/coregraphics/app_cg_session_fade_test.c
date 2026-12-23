/* SPDX-License-Identifier: MPL-2.0 */
/* app_cg_session_fade_test.c
 * Differential parity probe for APP-VLC-ITERM2-CG-1:
 *   - CGSessionCopyCurrentDictionary() (iTerm2 3.7.10)
 *   - CGAcquireDisplayFadeReservation / CGDisplayFade /
 *     CGReleaseDisplayFadeReservation / CGConfigureDisplayFadeEffect (VLC 3.0.24)
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <pwd.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int g_fails = 0;

static void check_eq_int(const char *key, int got, int expected) {
    printf("CHECK %s: %d\n", key, got);
    if (got != expected) {
        fprintf(stderr, "FAIL: %s got=%d expected=%d\n", key, got, expected);
        g_fails++;
    }
}

static void check_eq_str(const char *key, const char *got, const char *expected) {
    printf("CHECK %s: %s\n", key, got != NULL ? got : "(null)");
    if (got == NULL || strcmp(got, expected) != 0) {
        fprintf(stderr, "FAIL: %s got=%s expected=%s\n", key, got != NULL ? got : "(null)",
                expected);
        g_fails++;
    }
}

static void check_key_string(const char *check_name, CFStringRef cfkey, const char *expected) {
    char buf[128];
    buf[0] = '\0';
    bool ok = (cfkey != NULL) &&
              CFStringGetCString(cfkey, buf, (CFIndex)sizeof(buf), kCFStringEncodingUTF8);
    check_eq_str(check_name, ok ? buf : "(err)", expected);
}

static void test_session_dictionary(void) {
    check_key_string("key_user_id", kCGSessionUserIDKey, "kCGSSessionUserIDKey");
    check_key_string("key_user_name", kCGSessionUserNameKey, "kCGSSessionUserNameKey");
    check_key_string("key_console_set", kCGSessionConsoleSetKey, "kCGSSessionConsoleSetKey");
    check_key_string("key_on_console", kCGSessionOnConsoleKey, "kCGSSessionOnConsoleKey");
    check_key_string("key_login_done", kCGSessionLoginDoneKey, "kCGSessionLoginDoneKey");

    CFDictionaryRef dict = CGSessionCopyCurrentDictionary();
    if (dict == NULL) {
        /* Headless/sandboxed macOS host without WindowServer access returns NULL.
         * EdenOS guest gate asserts session_dict_types_ok=1 so guest never skips. */
        printf("NOTE: CGSessionCopyCurrentDictionary returned NULL (no WindowServer session)\n");
        return;
    }

    int is_dict = (CFGetTypeID(dict) == CFDictionaryGetTypeID()) ? 1 : 0;
    int count_ok = (CFDictionaryGetCount(dict) >= 4) ? 1 : 0;

    CFTypeRef uid_ref = CFDictionaryGetValue(dict, kCGSessionUserIDKey);
    int uid_type_ok = (uid_ref != NULL && CFGetTypeID(uid_ref) == CFNumberGetTypeID()) ? 1 : 0;
    int uid_val = -1;
    int uid_read_ok =
        uid_type_ok && CFNumberGetValue((CFNumberRef)uid_ref, kCFNumberIntType, &uid_val);
    int uid_matches = (uid_read_ok && uid_val == (int)getuid()) ? 1 : 0;

    CFTypeRef user_ref = CFDictionaryGetValue(dict, kCGSessionUserNameKey);
    int user_type_ok = (user_ref != NULL && CFGetTypeID(user_ref) == CFStringGetTypeID()) ? 1 : 0;
    char user_buf[256];
    user_buf[0] = '\0';
    int user_nonempty = user_type_ok &&
                        CFStringGetCString((CFStringRef)user_ref, user_buf,
                                           (CFIndex)sizeof(user_buf), kCFStringEncodingUTF8) &&
                        user_buf[0] != '\0';

    struct passwd *pw = getpwuid(getuid());
    int user_matches_pw = 1;
    if (pw != NULL && pw->pw_name != NULL && pw->pw_name[0] != '\0') {
        user_matches_pw = (user_nonempty && strcmp(user_buf, pw->pw_name) == 0) ? 1 : 0;
    }

    CFTypeRef console_ref = CFDictionaryGetValue(dict, kCGSessionConsoleSetKey);
    int console_type_ok =
        (console_ref == NULL || CFGetTypeID(console_ref) == CFNumberGetTypeID()) ? 1 : 0;

    CFTypeRef on_console_ref = CFDictionaryGetValue(dict, kCGSessionOnConsoleKey);
    int on_console_is_bool =
        (on_console_ref != NULL && CFGetTypeID(on_console_ref) == CFBooleanGetTypeID()) ? 1 : 0;

    CFTypeRef login_done_ref = CFDictionaryGetValue(dict, kCGSessionLoginDoneKey);
    int login_done_true =
        (login_done_ref != NULL && CFGetTypeID(login_done_ref) == CFBooleanGetTypeID() &&
         CFBooleanGetValue((CFBooleanRef)login_done_ref))
            ? 1
            : 0;

    int all_types_ok = (is_dict && count_ok && uid_type_ok && user_type_ok && console_type_ok &&
                        on_console_is_bool && login_done_true)
                           ? 1
                           : 0;

    check_eq_int("session_dict_types_ok", all_types_ok, 1);
    check_eq_int("session_uid_matches", uid_matches, 1);
    check_eq_int("session_user_nonempty", user_nonempty, 1);
    check_eq_int("session_user_matches_pw", user_matches_pw, 1);
    check_eq_int("session_console_set_type_ok", console_type_ok, 1);
    check_eq_int("session_on_console_is_bool", on_console_is_bool, 1);
    check_eq_int("session_login_done_true", login_done_true, 1);

    /* Verify Create/Copy ownership rule: second copy and independent CFRelease */
    CFDictionaryRef dict2 = CGSessionCopyCurrentDictionary();
    int copy2_ok = (dict2 != NULL && CFGetTypeID(dict2) == CFDictionaryGetTypeID()) ? 1 : 0;
    if (dict2 != NULL) {
        CFRelease(dict2);
    }
    CFRelease(dict);
    check_eq_int("session_copy_release_ok", copy2_ok, 1);
}

static void test_display_fade(void) {
    check_eq_int("const_max_reservation_15", (kCGMaxDisplayReservationInterval == 15.0f) ? 1 : 0,
                 1);
    check_eq_int("const_invalid_token_0", (kCGDisplayFadeReservationInvalidToken == 0u) ? 1 : 0, 1);
    check_eq_int("const_blend_normal_0", (kCGDisplayBlendNormal == 0.0) ? 1 : 0, 1);
    check_eq_int("const_blend_solid_1", (kCGDisplayBlendSolidColor == 1.0) ? 1 : 0, 1);

    /* Parameter validation that executes locally before WindowServer RPC on macOS */
    check_eq_int("acquire_null_token", (int)CGAcquireDisplayFadeReservation(1.0f, NULL),
                 (int)kCGErrorIllegalArgument);

    CGDisplayFadeReservationToken tok = 0x12345678u;
    CGError err = CGAcquireDisplayFadeReservation(-1.0f, &tok);
    check_eq_int("acquire_neg_interval_err", (int)err, (int)kCGErrorIllegalArgument);
    check_eq_int("acquire_neg_interval_tok", (int)tok, (int)kCGDisplayFadeReservationInvalidToken);

    tok = 0x12345678u;
    err = CGAcquireDisplayFadeReservation(0.0f, &tok);
    check_eq_int("acquire_zero_interval_err", (int)err, (int)kCGErrorIllegalArgument);
    check_eq_int("acquire_zero_interval_tok", (int)tok, (int)kCGDisplayFadeReservationInvalidToken);

    /* CGConfigureDisplayFadeEffect (begin config first so CG is initialized on macOS) */
    CGDisplayConfigRef cfg = NULL;
    err = CGBeginDisplayConfiguration(&cfg);
    check_eq_int("begin_display_cfg", (int)err, (int)kCGErrorSuccess);
    check_eq_int("configure_fade_null_cfg",
                 (int)CGConfigureDisplayFadeEffect(NULL, 0.3f, 0.5f, 0.0f, 0.0f, 0.0f),
                 (int)kCGErrorIllegalArgument);
    if (err == kCGErrorSuccess && cfg != NULL) {
        check_eq_int("configure_fade_valid",
                     (int)CGConfigureDisplayFadeEffect(cfg, 0.3f, 0.5f, 0.0f, 0.0f, 0.0f),
                     (int)kCGErrorSuccess);
        check_eq_int("configure_fade_zero",
                     (int)CGConfigureDisplayFadeEffect(cfg, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f),
                     (int)kCGErrorSuccess);
        check_eq_int("configure_fade_neg_out",
                     (int)CGConfigureDisplayFadeEffect(cfg, -1.0f, 0.5f, 0.0f, 0.0f, 0.0f),
                     (int)kCGErrorSuccess);
        check_eq_int("configure_fade_neg_in",
                     (int)CGConfigureDisplayFadeEffect(cfg, 0.5f, -1.0f, 0.0f, 0.0f, 0.0f),
                     (int)kCGErrorSuccess);
        check_eq_int("configure_fade_large",
                     (int)CGConfigureDisplayFadeEffect(cfg, 20.0f, 0.5f, 0.0f, 0.0f, 0.0f),
                     (int)kCGErrorSuccess);
        check_eq_int("cancel_display_cfg", (int)CGCancelDisplayConfiguration(cfg),
                     (int)kCGErrorSuccess);
    }

    /* Release of invalid/zero tokens returns kCGErrorSuccess on unsandboxed host macOS */
    CGError rel_zero = CGReleaseDisplayFadeReservation(kCGDisplayFadeReservationInvalidToken);
    CGError rel_bogus = CGReleaseDisplayFadeReservation(0xdeadbeefu);
    if ((uint32_t)rel_zero != 0x10000003u) {
        check_eq_int("release_zero_ok", (int)rel_zero, (int)kCGErrorSuccess);
        check_eq_int("release_bogus_ok", (int)rel_bogus, (int)kCGErrorSuccess);
    }

    /* Live reservation token lifecycle */
    tok = kCGDisplayFadeReservationInvalidToken;
    err = CGAcquireDisplayFadeReservation(2.0f, &tok);
    if ((uint32_t)err == 0x10000003u || err == kCGErrorInvalidOperation ||
        err == kCGErrorNotImplemented) {
        /* MACH_SEND_INVALID_DEST (sandboxed), kCGErrorInvalidOperation, or
         * kCGErrorNotImplemented (host macOS fade unavailable). EdenOS guest gate
         * asserts fade_lifecycle_ok=1 so guest never skips. */
        printf("NOTE: CGAcquireDisplayFadeReservation returned %d (host fade unavailable)\n",
               (int)err);
        return;
    }

    int acquired_ok =
        (err == kCGErrorSuccess && tok != kCGDisplayFadeReservationInvalidToken) ? 1 : 0;
    check_eq_int("fade_acquire_ok", acquired_ok, 1);

    CGDisplayFadeReservationToken bad_tok = 0x12345678u;
    CGError over_err = CGAcquireDisplayFadeReservation(15.1f, &bad_tok);
    check_eq_int(
        "fade_acquire_over_max_rejected",
        (over_err != kCGErrorSuccess && bad_tok == kCGDisplayFadeReservationInvalidToken) ? 1 : 0,
        1);

    bad_tok = 0x12345678u;
    CGError nan_err = CGAcquireDisplayFadeReservation(NAN, &bad_tok);
    check_eq_int(
        "fade_acquire_nan_rejected",
        (nan_err != kCGErrorSuccess && bad_tok == kCGDisplayFadeReservationInvalidToken) ? 1 : 0,
        1);

    check_eq_int("fade_invalid_zero_token_rejected",
                 (CGDisplayFade(kCGDisplayFadeReservationInvalidToken, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                0.0f, false) != kCGErrorSuccess)
                     ? 1
                     : 0,
                 1);
    check_eq_int(
        "fade_invalid_bogus_token_rejected",
        (CGDisplayFade(0xdeadbeefu, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false) != kCGErrorSuccess)
            ? 1
            : 0,
        1);
    check_eq_int(
        "fade_neg_duration_rejected",
        (CGDisplayFade(tok, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false) != kCGErrorSuccess) ? 1 : 0,
        1);
    check_eq_int("fade_valid_async_ok",
                 (int)CGDisplayFade(tok, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false),
                 (int)kCGErrorSuccess);
    check_eq_int("fade_valid_sync_ok",
                 (int)CGDisplayFade(tok, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, true),
                 (int)kCGErrorSuccess);

    check_eq_int("release_valid_ok", (int)CGReleaseDisplayFadeReservation(tok),
                 (int)kCGErrorSuccess);
    check_eq_int("release_double_ok", (int)CGReleaseDisplayFadeReservation(tok),
                 (int)kCGErrorSuccess);
    check_eq_int(
        "fade_after_release_rejected",
        (CGDisplayFade(tok, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false) != kCGErrorSuccess) ? 1 : 0,
        1);

    /* Re-acquire after clean release */
    CGDisplayFadeReservationToken tok2 = kCGDisplayFadeReservationInvalidToken;
    CGError err2 = CGAcquireDisplayFadeReservation(1.0f, &tok2);
    int reacquire_ok =
        (err2 == kCGErrorSuccess && tok2 != kCGDisplayFadeReservationInvalidToken) ? 1 : 0;
    check_eq_int("fade_reacquire_ok", reacquire_ok, 1);
    if (reacquire_ok) {
        check_eq_int("fade_release2_ok", (int)CGReleaseDisplayFadeReservation(tok2),
                     (int)kCGErrorSuccess);
    }

    check_eq_int("fade_lifecycle_ok", (acquired_ok && reacquire_ok) ? 1 : 0, 1);
}

int main(void) {
    test_session_dictionary();
    test_display_fade();
    printf("FAILS=%d\n", g_fails);
    printf("APP-CG-SESSION-FADE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
