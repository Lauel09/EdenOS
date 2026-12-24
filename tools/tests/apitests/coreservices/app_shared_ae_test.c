/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_ae_test.c -- APP-SHARED-AE-1
 * Differential parity probe for CoreServices AppleEvents (AE) dispatch,
 * nested descriptor parameters, scalar/text coercions, and handler lifecycle.
 *
 * Must compile and pass cleanly on host macOS first (zero EdenOS-only checks).
 */

#include <ApplicationServices/ApplicationServices.h>
#include <CoreServices/CoreServices.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *key, long actual, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, actual);
    if (actual != expected) {
        printf("FAIL %s: expected %ld got %ld\n", key, expected, actual);
        g_fails++;
    }
}

static void check_hex32(const char *key, uint32_t actual, uint32_t expected) {
    g_checks++;
    printf("CHECK %s: 0x%08x\n", key, actual);
    if (actual != expected) {
        printf("FAIL %s: expected 0x%08x got 0x%08x\n", key, expected, actual);
        g_fails++;
    }
}

static void check_str(const char *key, const char *actual, const char *expected) {
    g_checks++;
    printf("CHECK %s: %s\n", key, actual ? actual : "(null)");
    if (actual == NULL || strcmp(actual, expected) != 0) {
        printf("FAIL %s: expected '%s' got '%s'\n", key, expected, actual ? actual : "(null)");
        g_fails++;
    }
}

static int g_handler_calls = 0;
static long g_last_refcon = 0;
static int g_reentrant_install_rc = -1;
static int g_reentrant_remove_rc = -1;

static OSErr echo_handler(const AppleEvent *ev, AppleEvent *reply, SRefCon refcon) {
    g_handler_calls++;
    g_last_refcon = (long)(intptr_t)refcon;

    char inbuf[64];
    memset(inbuf, 0, sizeof(inbuf));
    DescType actualType = 0;
    Size actualSize = 0;
    OSErr grc = AEGetParamPtr(ev, keyDirectObject, typeUTF8Text, &actualType, inbuf,
                              (Size)(sizeof(inbuf) - 1), &actualSize);

    if (reply != NULL) {
        if (grc == noErr && actualSize > 0) {
            (void)AEPutParamPtr(reply, keyDirectObject, typeUTF8Text, inbuf, actualSize);
        } else {
            (void)AEPutParamPtr(reply, keyDirectObject, typeUTF8Text, "pong", 4);
        }
        int32_t tag = (int32_t)g_last_refcon;
        (void)AEPutParamPtr(reply, 'rtag', typeSInt32, &tag, (Size)sizeof(tag));
    }
    return noErr;
}

static OSErr alt_handler(const AppleEvent *ev, AppleEvent *reply, SRefCon refcon) {
    (void)ev;
    g_handler_calls++;
    g_last_refcon = (long)(intptr_t)refcon;
    if (reply != NULL) {
        (void)AEPutParamPtr(reply, keyDirectObject, typeUTF8Text, "alt", 3);
    }
    return noErr;
}

static OSErr custom_err_handler(const AppleEvent *ev, AppleEvent *reply, SRefCon refcon) {
    (void)ev;
    (void)reply;
    (void)refcon;
    return -1234;
}

static OSErr reentrant_handler(const AppleEvent *ev, AppleEvent *reply, SRefCon refcon) {
    (void)ev;
    (void)reply;
    (void)refcon;
    g_reentrant_install_rc =
        (int)AEInstallEventHandler('aeR1', 'reEv', alt_handler, (SRefCon)(intptr_t)77, false);
    g_reentrant_remove_rc = (int)AERemoveEventHandler('aeR1', 'reEv', alt_handler, false);
    return noErr;
}

static void test_self_dispatch_and_reply(void) {
    ProcessSerialNumber psn = {0, kCurrentProcess};
    AEAddressDesc psnAddr = {typeNull, NULL};
    check_int("psn_addr_rc",
              (long)AECreateDesc(typeProcessSerialNumber, &psn, sizeof(psn), &psnAddr), noErr);

    AppleEvent ev = {typeNull, NULL};
    AppleEvent reply = {typeNull, NULL};
    check_int("create_ev_rc",
              (long)AECreateAppleEvent('aeT1', 'ev01', &psnAddr, kAutoGenerateReturnID,
                                       kAnyTransactionID, &ev),
              noErr);
    check_int("put_direct_rc",
              (long)AEPutParamPtr(&ev, keyDirectObject, typeUTF8Text, "hello-ae", 8), noErr);

    /* Unhandled self-targeted event -> errAEEventNotHandled (-1708) */
    OSStatus rc = AESendMessage(&ev, &reply, kAEWaitReply, kAEDefaultTimeout);
    check_int("unhandled_self_rc", (long)rc, errAEEventNotHandled);
    (void)AEDisposeDesc(&reply);

    /* Install handler and dispatch via PSN with kAEWaitReply */
    check_int(
        "install_h1_rc",
        (long)AEInstallEventHandler('aeT1', 'ev01', echo_handler, (SRefCon)(intptr_t)42, false),
        noErr);

    g_handler_calls = 0;
    rc = AESendMessage(&ev, &reply, kAEWaitReply, kAEDefaultTimeout);
    check_int("psn_wait_reply_rc", (long)rc, noErr);
    check_int("psn_wait_reply_calls", g_handler_calls, 1);
    check_int("psn_wait_reply_refcon", g_last_refcon, 42);
    check_hex32("psn_reply_type", (uint32_t)reply.descriptorType, (uint32_t)typeAppleEvent);

    char buf[64];
    memset(buf, 0, sizeof(buf));
    DescType actualType = 0;
    Size actualSize = 0;
    OSErr grc = AEGetParamPtr(&reply, keyDirectObject, typeUTF8Text, &actualType, buf,
                              (Size)(sizeof(buf) - 1), &actualSize);
    check_int("psn_reply_param_rc", (long)grc, noErr);
    check_str("psn_reply_param_val", buf, "hello-ae");

    int32_t rtag = 0;
    grc = AEGetParamPtr(&reply, 'rtag', typeSInt32, &actualType, &rtag, (Size)sizeof(rtag),
                        &actualSize);
    check_int("psn_reply_tag_rc", (long)grc, noErr);
    check_int("psn_reply_tag_val", (long)rtag, 42);
    (void)AEDisposeDesc(&reply);

    /* kAENoReply with reply == NULL */
    rc = AESendMessage(&ev, NULL, kAENoReply, kAEDefaultTimeout);
    check_int("psn_noreply_null_rc", (long)rc, noErr);
    check_int("psn_noreply_null_calls", g_handler_calls, 2);

    /* Self-targeted via typeKernelProcessID */
    pid_t pid = getpid();
    AEAddressDesc kpidAddr = {typeNull, NULL};
    check_int("kpid_addr_rc", (long)AECreateDesc(typeKernelProcessID, &pid, sizeof(pid), &kpidAddr),
              noErr);
    AppleEvent kpidEv = {typeNull, NULL};
    check_int("kpid_ev_rc",
              (long)AECreateAppleEvent('aeT1', 'ev01', &kpidAddr, kAutoGenerateReturnID,
                                       kAnyTransactionID, &kpidEv),
              noErr);
    rc = AESendMessage(&kpidEv, &reply, kAEWaitReply, kAEDefaultTimeout);
    check_int("kpid_self_rc", (long)rc, noErr);
    memset(buf, 0, sizeof(buf));
    grc = AEGetParamPtr(&reply, keyDirectObject, typeUTF8Text, &actualType, buf,
                        (Size)(sizeof(buf) - 1), &actualSize);
    check_int("kpid_reply_rc", (long)grc, noErr);
    check_str("kpid_reply_val", buf, "pong");
    (void)AEDisposeDesc(&reply);
    (void)AEDisposeDesc(&kpidEv);
    (void)AEDisposeDesc(&kpidAddr);

    /* Handler returning custom error propagates directly */
    check_int("install_err_rc",
              (long)AEInstallEventHandler('aeT1', 'er01', custom_err_handler, NULL, false), noErr);
    AppleEvent errEv = {typeNull, NULL};
    (void)AECreateAppleEvent('aeT1', 'er01', &psnAddr, kAutoGenerateReturnID, kAnyTransactionID,
                             &errEv);
    rc = AESendMessage(&errEv, &reply, kAEWaitReply, kAEDefaultTimeout);
    check_int("custom_err_rc", (long)rc, -1234);
    (void)AEDisposeDesc(&reply);
    (void)AEDisposeDesc(&errEv);
    (void)AERemoveEventHandler('aeT1', 'er01', custom_err_handler, false);

    /* Non-existent external targets -> procNotFound (-600) */
    pid_t badPid = 999999;
    AEAddressDesc badKpid = {typeNull, NULL};
    (void)AECreateDesc(typeKernelProcessID, &badPid, sizeof(badPid), &badKpid);
    AppleEvent badEv = {typeNull, NULL};
    (void)AECreateAppleEvent('aeT1', 'ev01', &badKpid, kAutoGenerateReturnID, kAnyTransactionID,
                             &badEv);
    rc = AESendMessage(&badEv, &reply, kAEWaitReply, kAEDefaultTimeout);
    check_int("bad_kpid_rc", (long)rc, procNotFound);
    (void)AEDisposeDesc(&reply);
    (void)AEDisposeDesc(&badEv);
    (void)AEDisposeDesc(&badKpid);

    const char *badBid = "com.edenos.nonexistent.target.99999";
    AEAddressDesc badBidAddr = {typeNull, NULL};
    (void)AECreateDesc(typeApplicationBundleID, badBid, (Size)strlen(badBid), &badBidAddr);
    (void)AECreateAppleEvent('aeT1', 'ev01', &badBidAddr, kAutoGenerateReturnID, kAnyTransactionID,
                             &badEv);
    rc = AESendMessage(&badEv, &reply, kAEWaitReply, kAEDefaultTimeout);
    check_int("bad_bid_rc", (long)rc, procNotFound);
    (void)AEDisposeDesc(&reply);
    (void)AEDisposeDesc(&badEv);
    (void)AEDisposeDesc(&badBidAddr);

    /* Cleanup */
    (void)AERemoveEventHandler('aeT1', 'ev01', echo_handler, false);
    (void)AEDisposeDesc(&ev);
    (void)AEDisposeDesc(&psnAddr);
}

static void test_wildcard_and_lifecycle(void) {
    ProcessSerialNumber psn = {0, kCurrentProcess};
    AEAddressDesc psnAddr = {typeNull, NULL};
    (void)AECreateDesc(typeProcessSerialNumber, &psn, sizeof(psn), &psnAddr);

    /* Overwrite/replace semantics */
    (void)AEInstallEventHandler('aeL1', 'evL1', echo_handler, (SRefCon)(intptr_t)10, false);
    (void)AEInstallEventHandler('aeL1', 'evL1', alt_handler, (SRefCon)(intptr_t)20, false);

    AppleEvent ev = {typeNull, NULL};
    AppleEvent reply = {typeNull, NULL};
    (void)AECreateAppleEvent('aeL1', 'evL1', &psnAddr, kAutoGenerateReturnID, kAnyTransactionID,
                             &ev);
    OSStatus rc = AESendMessage(&ev, &reply, kAEWaitReply, kAEDefaultTimeout);
    check_int("overwrite_send_rc", (long)rc, noErr);
    check_int("overwrite_refcon", g_last_refcon, 20);
    (void)AEDisposeDesc(&reply);

    /* Non-matching handler in AERemoveEventHandler leaves installed handler intact */
    (void)AERemoveEventHandler('aeL1', 'evL1', echo_handler, false);
    rc = AESendMessage(&ev, NULL, kAENoReply, kAEDefaultTimeout);
    check_int("remove_mismatch_still_works", (long)rc, noErr);

    /* NULL handler removes any handler for (class, id) */
    check_int("remove_null_rc", (long)AERemoveEventHandler('aeL1', 'evL1', NULL, false), noErr);
    check_int("remove_again_rc", (long)AERemoveEventHandler('aeL1', 'evL1', NULL, false),
              errAEHandlerNotFound);
    rc = AESendMessage(&ev, NULL, kAENoReply, kAEDefaultTimeout);
    check_int("after_remove_unhandled_rc", (long)rc, errAEEventNotHandled);
    (void)AEDisposeDesc(&ev);

    /* Precedence: app (cls, *) beats sys (cls, id) */
    (void)AEInstallEventHandler('aeW1', 'evW1', echo_handler, (SRefCon)(intptr_t)101, true);
    (void)AEInstallEventHandler('aeW1', typeWildCard, echo_handler, (SRefCon)(intptr_t)202, false);
    (void)AECreateAppleEvent('aeW1', 'evW1', &psnAddr, kAutoGenerateReturnID, kAnyTransactionID,
                             &ev);
    rc = AESendMessage(&ev, NULL, kAENoReply, kAEDefaultTimeout);
    check_int("prec_app_wc_vs_sys_exact_rc", (long)rc, noErr);
    check_int("prec_app_wc_vs_sys_exact_refcon", g_last_refcon, 202);

    /* Remove app (cls, *), install app (*, id) -> beats sys exact */
    (void)AERemoveEventHandler('aeW1', typeWildCard, NULL, false);
    (void)AEInstallEventHandler(typeWildCard, 'evW1', echo_handler, (SRefCon)(intptr_t)303, false);
    rc = AESendMessage(&ev, NULL, kAENoReply, kAEDefaultTimeout);
    check_int("prec_app_wc_cls_refcon", g_last_refcon, 303);

    /* Remove app (*, id), install app (*, *) -> beats sys exact */
    (void)AERemoveEventHandler(typeWildCard, 'evW1', NULL, false);
    (void)AEInstallEventHandler(typeWildCard, typeWildCard, echo_handler, (SRefCon)(intptr_t)404,
                                false);
    rc = AESendMessage(&ev, NULL, kAENoReply, kAEDefaultTimeout);
    check_int("prec_app_wc_both_refcon", g_last_refcon, 404);

    /* Remove app (*, *) -> falls back to sys exact */
    (void)AERemoveEventHandler(typeWildCard, typeWildCard, NULL, false);
    rc = AESendMessage(&ev, NULL, kAENoReply, kAEDefaultTimeout);
    check_int("prec_sys_exact_refcon", g_last_refcon, 101);
    (void)AERemoveEventHandler('aeW1', 'evW1', NULL, true);
    (void)AEDisposeDesc(&ev);

    /* Re-entrant AE API calls inside handler must not deadlock */
    (void)AEInstallEventHandler('aeR0', 're01', reentrant_handler, NULL, false);
    (void)AECreateAppleEvent('aeR0', 're01', &psnAddr, kAutoGenerateReturnID, kAnyTransactionID,
                             &ev);
    rc = AESendMessage(&ev, NULL, kAENoReply, kAEDefaultTimeout);
    check_int("reentrant_send_rc", (long)rc, noErr);
    check_int("reentrant_install_rc", g_reentrant_install_rc, noErr);
    check_int("reentrant_remove_rc", g_reentrant_remove_rc, noErr);
    (void)AERemoveEventHandler('aeR0', 're01', NULL, false);
    (void)AEDisposeDesc(&ev);
    (void)AEDisposeDesc(&psnAddr);
}

static void test_nested_params_and_coercions(void) {
    ProcessSerialNumber psn = {0, kCurrentProcess};
    AEAddressDesc psnAddr = {typeNull, NULL};
    (void)AECreateDesc(typeProcessSerialNumber, &psn, sizeof(psn), &psnAddr);

    AppleEvent ev = {typeNull, NULL};
    (void)AECreateAppleEvent('aeP1', 'pm01', &psnAddr, kAutoGenerateReturnID, kAnyTransactionID,
                             &ev);

    /* Nested AppleEvent deep-copy via AEPutParamDesc / AEGetParamDesc */
    AppleEvent inner = {typeNull, NULL};
    (void)AECreateAppleEvent('inCl', 'inID', &psnAddr, kAutoGenerateReturnID, kAnyTransactionID,
                             &inner);
    (void)AEPutParamPtr(&inner, 'inKy', typeUTF8Text, "nested-val", 10);
    check_int("put_nested_ae_rc", (long)AEPutParamDesc(&ev, 'nest', &inner), noErr);
    (void)AEDisposeDesc(&inner); /* Dispose source to prove deep copy */

    AEDesc gotNested = {typeNull, NULL};
    check_int("get_nested_ae_rc", (long)AEGetParamDesc(&ev, 'nest', typeWildCard, &gotNested),
              noErr);
    check_hex32("get_nested_ae_type", (uint32_t)gotNested.descriptorType, (uint32_t)typeAppleEvent);

    char buf[64];
    memset(buf, 0, sizeof(buf));
    DescType actualType = 0;
    Size actualSize = 0;
    check_int("get_nested_inner_rc",
              (long)AEGetParamPtr(&gotNested, 'inKy', typeUTF8Text, &actualType, buf,
                                  (Size)(sizeof(buf) - 1), &actualSize),
              noErr);
    check_str("get_nested_inner_val", buf, "nested-val");
    (void)AEDisposeDesc(&gotNested);

    /* Nested typeNull desc */
    AEDesc nullDesc = {typeNull, NULL};
    check_int("put_null_desc_rc", (long)AEPutParamDesc(&ev, 'knul', &nullDesc), noErr);
    AEDesc gotNull = {typeNull, NULL};
    check_int("get_null_desc_rc", (long)AEGetParamDesc(&ev, 'knul', typeWildCard, &gotNull), noErr);
    check_hex32("get_null_desc_type", (uint32_t)gotNull.descriptorType, (uint32_t)typeNull);
    (void)AEDisposeDesc(&gotNull);

    /* typeUTF8Text <-> typeChar coercion */
    (void)AEPutParamPtr(&ev, 'kutf', typeUTF8Text, "utf8str", 7);
    memset(buf, 0, sizeof(buf));
    check_int("utf8_to_char_rc",
              (long)AEGetParamPtr(&ev, 'kutf', typeChar, &actualType, buf, (Size)(sizeof(buf) - 1),
                                  &actualSize),
              noErr);
    check_hex32("utf8_to_char_type", (uint32_t)actualType, (uint32_t)typeChar);
    check_str("utf8_to_char_val", buf, "utf8str");

    (void)AEPutParamPtr(&ev, 'kchr', typeChar, "charstr", 7);
    memset(buf, 0, sizeof(buf));
    check_int("char_to_utf8_rc",
              (long)AEGetParamPtr(&ev, 'kchr', typeUTF8Text, &actualType, buf,
                                  (Size)(sizeof(buf) - 1), &actualSize),
              noErr);
    check_hex32("char_to_utf8_type", (uint32_t)actualType, (uint32_t)typeUTF8Text);
    check_str("char_to_utf8_val", buf, "charstr");

    /* AEGetParamDesc coercion UTF8 -> typeChar */
    AEDesc coercedDesc = {typeNull, NULL};
    check_int("desc_utf8_to_char_rc", (long)AEGetParamDesc(&ev, 'kutf', typeChar, &coercedDesc),
              noErr);
    check_hex32("desc_utf8_to_char_type", (uint32_t)coercedDesc.descriptorType, (uint32_t)typeChar);
    memset(buf, 0, sizeof(buf));
    check_int("desc_utf8_to_char_data_rc",
              (long)AEGetDescData(&coercedDesc, buf, (Size)(sizeof(buf) - 1)), noErr);
    check_str("desc_utf8_to_char_val", buf, "utf8str");
    (void)AEDisposeDesc(&coercedDesc);

    /* Scalar coercions: SInt32 <-> SInt64, Boolean <-> SInt32 */
    int32_t v32 = 12345;
    (void)AEPutParamPtr(&ev, 'ki32', typeSInt32, &v32, (Size)sizeof(v32));
    int64_t v64 = 0;
    check_int("s32_to_s64_rc",
              (long)AEGetParamPtr(&ev, 'ki32', typeSInt64, &actualType, &v64, (Size)sizeof(v64),
                                  &actualSize),
              noErr);
    check_hex32("s32_to_s64_type", (uint32_t)actualType, (uint32_t)typeSInt64);
    check_int("s32_to_s64_val", (long)v64, 12345);

    int64_t src64 = 777;
    (void)AEPutParamPtr(&ev, 'ki64', typeSInt64, &src64, (Size)sizeof(src64));
    int32_t dst32 = 0;
    check_int("s64_to_s32_rc",
              (long)AEGetParamPtr(&ev, 'ki64', typeSInt32, &actualType, &dst32, (Size)sizeof(dst32),
                                  &actualSize),
              noErr);
    check_hex32("s64_to_s32_type", (uint32_t)actualType, (uint32_t)typeSInt32);
    check_int("s64_to_s32_val", (long)dst32, 777);

    Boolean btrue = 1;
    (void)AEPutParamPtr(&ev, 'kbol', typeBoolean, &btrue, (Size)sizeof(btrue));
    dst32 = -1;
    check_int("bool_to_s32_rc",
              (long)AEGetParamPtr(&ev, 'kbol', typeSInt32, &actualType, &dst32, (Size)sizeof(dst32),
                                  &actualSize),
              noErr);
    check_int("bool_to_s32_val", (long)dst32, 1);

    int32_t one32 = 1;
    (void)AEPutParamPtr(&ev, 'kone', typeSInt32, &one32, (Size)sizeof(one32));
    Boolean dstb = 0;
    check_int("s32_1_to_bool_rc",
              (long)AEGetParamPtr(&ev, 'kone', typeBoolean, &actualType, &dstb, (Size)sizeof(dstb),
                                  &actualSize),
              noErr);
    check_int("s32_1_to_bool_val", (long)dstb, 1);

    /* Missing key -> errAEDescNotFound (-1701) */
    check_int("missing_key_ptr_rc",
              (long)AEGetParamPtr(&ev, 'none', typeWildCard, &actualType, buf,
                                  (Size)(sizeof(buf) - 1), &actualSize),
              errAEDescNotFound);
    check_int("missing_key_desc_rc", (long)AEGetParamDesc(&ev, 'none', typeWildCard, &coercedDesc),
              errAEDescNotFound);

    /* Unsupported coercion -> errAECoercionFail (-1700) */
    check_int("bad_coerce_desc_rc", (long)AEGetParamDesc(&ev, 'kutf', typeAERecord, &coercedDesc),
              errAECoercionFail);
    check_int("bad_coerce_s32_bool_rc",
              (long)AEGetParamPtr(&ev, 'ki32', typeBoolean, &actualType, &dstb, (Size)sizeof(dstb),
                                  &actualSize),
              errAECoercionFail);

    (void)AEDisposeDesc(&ev);
    (void)AEDisposeDesc(&psnAddr);
}

int main(void) {
    test_self_dispatch_and_reply();
    test_wildcard_and_lifecycle();
    test_nested_params_and_coercions();

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-AE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
