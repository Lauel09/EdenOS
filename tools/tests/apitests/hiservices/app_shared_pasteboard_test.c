/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_pasteboard_test.c
 * Host macOS + EdenOS differential oracle for APP-SHARED-PASTEBOARD-1:
 *   - PasteboardGetTypeID / PasteboardCreate (named + kPasteboardUniqueName)
 *   - PasteboardCopyName
 *   - PasteboardClear (clears items + paste location, takes ownership, bumps generation)
 *   - PasteboardSynchronize (kPasteboardModified + kPasteboardClientIsOwner across two handles)
 *   - PasteboardPutItemFlavor / PasteboardGetItemCount / PasteboardGetItemIdentifier (1-based)
 *   - PasteboardCopyItemFlavors / PasteboardCopyItemFlavorData / PasteboardGetItemFlavorFlags
 *   - PasteboardSetPasteLocation / PasteboardCopyPasteLocation
 *   - Error paths: paramErr, notPasteboardOwnerErr, duplicatePasteboardFlavorErr,
 *     badPasteboardIndexErr, badPasteboardItemErr, badPasteboardFlavorErr,
 *     noPasteboardPromiseKeeperErr
 */

#include <ApplicationServices/ApplicationServices.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

/* Bounded sync helper for asynchronous macOS pboard XPC generation propagation.
 * Succeeds on attempt 0 on synchronous stores (EdenOS) and waits up to 200ms on macOS. */
static PasteboardSyncFlags sync_wait_for_modified(PasteboardRef pb) {
    PasteboardSyncFlags sf = 0;
    for (int attempt = 0; attempt < 200; attempt++) {
        sf = PasteboardSynchronize(pb);
        if ((sf & kPasteboardModified) != 0) {
            return sf;
        }
        usleep(1000);
    }
    return sf;
}

/* Bounded retry helper for asynchronous macOS pboard XPC paste-location propagation.
 * Succeeds on attempt 0 on synchronous stores (EdenOS) and waits up to 200ms on macOS. */
static OSStatus copy_paste_location_wait(PasteboardRef pb, CFURLRef *outUrl) {
    OSStatus err = badPasteboardFlavorErr;
    for (int attempt = 0; attempt < 200; attempt++) {
        (void)PasteboardSynchronize(pb);
        *outUrl = NULL;
        err = PasteboardCopyPasteLocation(pb, outUrl);
        if (err != badPasteboardFlavorErr) {
            return err;
        }
        usleep(1000);
    }
    return err;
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

static void test_abi_constants(void) {
    check_bool("abi.err_sync", badPasteboardSyncErr == -25130);
    check_bool("abi.err_index", badPasteboardIndexErr == -25131);
    check_bool("abi.err_item", badPasteboardItemErr == -25132);
    check_bool("abi.err_flavor", badPasteboardFlavorErr == -25133);
    check_bool("abi.err_dup", duplicatePasteboardFlavorErr == -25134);
    check_bool("abi.err_not_owner", notPasteboardOwnerErr == -25135);
    check_bool("abi.err_no_promise", noPasteboardPromiseKeeperErr == -25136);
    check_bool("abi.flag_modified", kPasteboardModified == (1U << 0));
    check_bool("abi.flag_client_owner", kPasteboardClientIsOwner == (1U << 1));
    check_bool("abi.flavor_not_saved", kPasteboardFlavorNotSaved == (1U << 2));
    check_bool("abi.typeid_valid", PasteboardGetTypeID() != 0);
}

static void test_null_params(void) {
    PasteboardRef nullPb = NULL;
    PasteboardRef *nullPbOut = NULL;
    CFURLRef nullUrl = NULL;

    check_bool("param.create_null_out",
               PasteboardCreate(kPasteboardUniqueName, nullPbOut) == paramErr);
    check_bool("param.clear_null", PasteboardClear(nullPb) == paramErr);
    CFStringRef name = NULL;
    check_bool("param.copy_name_null", PasteboardCopyName(nullPb, &name) == paramErr);
    ItemCount cnt = 0;
    check_bool("param.count_null", PasteboardGetItemCount(nullPb, &cnt) == paramErr);
    PasteboardItemID iid = NULL;
    check_bool("param.ident_null", PasteboardGetItemIdentifier(nullPb, 1, &iid) == paramErr);
    CFArrayRef flv = NULL;
    check_bool("param.flavors_null",
               PasteboardCopyItemFlavors(nullPb, (PasteboardItemID)1, &flv) == paramErr);
    PasteboardFlavorFlags flags = 0;
    check_bool("param.flags_null",
               PasteboardGetItemFlavorFlags(nullPb, (PasteboardItemID)1,
                                            CFSTR("public.utf8-plain-text"), &flags) == paramErr);
    CFDataRef data = NULL;
    check_bool("param.data_null",
               PasteboardCopyItemFlavorData(nullPb, (PasteboardItemID)1,
                                            CFSTR("public.utf8-plain-text"), &data) == paramErr);
    CFURLRef url = NULL;
    check_bool("param.copy_loc_null", PasteboardCopyPasteLocation(nullPb, &url) == paramErr);
    check_bool("param.set_loc_null", PasteboardSetPasteLocation(nullPb, nullUrl) == paramErr);
}

static void test_pasteboard_lifecycle(void) {
    PasteboardRef pb1 = NULL;
    PasteboardRef pb2 = NULL;
    PasteboardRef pb_unique2 = NULL;

    OSStatus err = PasteboardCreate(kPasteboardUniqueName, &pb1);
    check_bool("create.unique1_ok", err == noErr && pb1 != NULL);
    if (err != noErr || !pb1) {
        return;
    }

    check_bool("create.cftypeid", CFGetTypeID(pb1) == PasteboardGetTypeID());

    CFStringRef name1 = NULL;
    err = PasteboardCopyName(pb1, &name1);
    check_bool("name.unique1_nonempty",
               err == noErr && name1 != NULL && CFStringGetLength(name1) > 0);

    err = PasteboardCreate(kPasteboardUniqueName, &pb_unique2);
    check_bool("create.unique2_ok", err == noErr && pb_unique2 != NULL);
    CFStringRef name2 = NULL;
    if (pb_unique2) {
        err = PasteboardCopyName(pb_unique2, &name2);
        check_bool("name.unique_distinct",
                   err == noErr && name1 != NULL && name2 != NULL && !CFEqual(name1, name2));
        if (name2) {
            CFRelease(name2);
        }
        CFRelease(pb_unique2);
    }

    /* Open second handle to the same named pasteboard */
    err = PasteboardCreate(name1, &pb2);
    check_bool("create.named_second_handle", err == noErr && pb2 != NULL);
    if (err != noErr || !pb2) {
        if (name1) {
            CFRelease(name1);
        }
        CFRelease(pb1);
        return;
    }

    CFStringRef name2_copy = NULL;
    err = PasteboardCopyName(pb2, &name2_copy);
    check_bool("name.second_handle_matches",
               err == noErr && name2_copy != NULL && CFEqual(name1, name2_copy));
    if (name2_copy) {
        CFRelease(name2_copy);
    }

    /* Establish pb2 baseline generation before pb1 clears */
    (void)PasteboardSynchronize(pb2);

    /* Ownership enforcement before PasteboardClear */
    const UInt8 hello[] = "Hello, EdenOS!";
    CFDataRef helloData = CFDataCreate(kCFAllocatorDefault, hello, (CFIndex)(sizeof(hello) - 1));
    err = PasteboardPutItemFlavor(pb2, (PasteboardItemID)(uintptr_t)101,
                                  CFSTR("public.utf8-plain-text"), helloData,
                                  kPasteboardFlavorNoFlags);
    check_bool("put.before_clear_not_owner", err == notPasteboardOwnerErr);

    /* pb1 clears and takes ownership */
    err = PasteboardClear(pb1);
    check_bool("clear.pb1_ok", err == noErr);

    PasteboardSyncFlags sf1 = PasteboardSynchronize(pb1);
    check_bool("sync.pb1_owner_not_modified",
               (sf1 & kPasteboardClientIsOwner) != 0 && (sf1 & kPasteboardModified) == 0);

    PasteboardSyncFlags sf2 = sync_wait_for_modified(pb2);
    check_bool("sync.pb2_sees_modified", (sf2 & kPasteboardModified) != 0);

    PasteboardSyncFlags sf2_again = PasteboardSynchronize(pb2);
    check_bool("sync.pb2_second_sync_clean", (sf2_again & kPasteboardModified) == 0);

    /* Put item 1 with two flavors, plus item 2 with one flavor */
    PasteboardItemID item1 = (PasteboardItemID)(uintptr_t)0x1001;
    PasteboardItemID item2 = (PasteboardItemID)(uintptr_t)0x2002;
    const UInt8 html[] = "<b>Eden</b>";
    CFDataRef htmlData = CFDataCreate(kCFAllocatorDefault, html, (CFIndex)(sizeof(html) - 1));

    err = PasteboardPutItemFlavor(pb1, item1, CFSTR("public.utf8-plain-text"), helloData,
                                  kPasteboardFlavorNotSaved);
    check_bool("put.item1_text_ok", err == noErr);

    err = PasteboardPutItemFlavor(pb1, item1, CFSTR("public.utf8-plain-text"), helloData,
                                  kPasteboardFlavorNoFlags);
    check_bool("put.duplicate_flavor_err", err == duplicatePasteboardFlavorErr);

    err = PasteboardPutItemFlavor(pb1, item1, CFSTR("public.html"), kPasteboardPromisedData,
                                  kPasteboardFlavorNoFlags);
    check_bool("put.promise_without_keeper_err", err == noPasteboardPromiseKeeperErr);

    err = PasteboardPutItemFlavor(pb1, item1, CFSTR("public.html"), htmlData,
                                  kPasteboardFlavorSenderTranslated);
    check_bool("put.item1_html_ok", err == noErr);

    err = PasteboardPutItemFlavor(pb1, item2, CFSTR("com.edenos.test.alpha"), helloData,
                                  kPasteboardFlavorNoFlags);
    check_bool("put.item2_alpha_ok", err == noErr);

    err = PasteboardPutItemFlavor(pb1, item2, CFSTR("com.edenos.test.beta"), htmlData,
                                  kPasteboardFlavorNoFlags);
    check_bool("put.item2_beta_ok", err == noErr);

    /* On macOS only PasteboardClear bumps generation, not PasteboardPutItemFlavor */
    sf2 = PasteboardSynchronize(pb2);
    check_bool("sync.pb2_not_modified_after_puts", (sf2 & kPasteboardModified) == 0);

    ItemCount count = 0;
    err = PasteboardGetItemCount(pb2, &count);
    check_bool("items.count_is_2", err == noErr && count == 2);

    PasteboardItemID got0 = NULL, got1 = NULL, got2 = NULL, got3 = NULL;
    check_bool("items.index_0_err",
               PasteboardGetItemIdentifier(pb2, 0, &got0) == badPasteboardIndexErr);
    err = PasteboardGetItemIdentifier(pb2, 1, &got1);
    check_bool("items.index_1_ok", err == noErr && got1 != NULL);
    err = PasteboardGetItemIdentifier(pb2, 2, &got2);
    check_bool("items.index_2_ok", err == noErr && got2 != NULL && got2 != got1);
    check_bool("items.index_3_err",
               PasteboardGetItemIdentifier(pb2, 3, &got3) == badPasteboardIndexErr);

    CFArrayRef flavors = NULL;
    err = PasteboardCopyItemFlavors(pb2, got1, &flavors);
    check_bool("flavors.item1_count_ge_2",
               err == noErr && flavors != NULL && CFArrayGetCount(flavors) >= 2);
    if (flavors) {
        CFStringRef f0 = (CFStringRef)CFArrayGetValueAtIndex(flavors, 0);
        CFStringRef f1 = (CFStringRef)CFArrayGetValueAtIndex(flavors, 1);
        check_bool("flavors.item1_order", CFEqual(f0, CFSTR("public.utf8-plain-text")) &&
                                              CFEqual(f1, CFSTR("public.html")));
        CFRelease(flavors);
        flavors = NULL;
    }

    err = PasteboardCopyItemFlavors(pb2, got2, &flavors);
    check_bool("flavors.item2_custom_count_2",
               err == noErr && flavors != NULL && CFArrayGetCount(flavors) == 2);
    if (flavors) {
        CFStringRef f0 = (CFStringRef)CFArrayGetValueAtIndex(flavors, 0);
        CFStringRef f1 = (CFStringRef)CFArrayGetValueAtIndex(flavors, 1);
        check_bool("flavors.item2_custom_order", CFEqual(f0, CFSTR("com.edenos.test.alpha")) &&
                                                     CFEqual(f1, CFSTR("com.edenos.test.beta")));
        CFRelease(flavors);
        flavors = NULL;
    }

    PasteboardFlavorFlags flvFlags = 0;
    err = PasteboardGetItemFlavorFlags(pb2, got1, CFSTR("public.utf8-plain-text"), &flvFlags);
    check_bool("flags.item1_not_saved",
               err == noErr && (flvFlags & kPasteboardFlavorNotSaved) != 0);

    err = PasteboardGetItemFlavorFlags(pb2, got1, CFSTR("public.html"), &flvFlags);
    check_bool("flags.item1_sender_translated",
               err == noErr && (flvFlags & kPasteboardFlavorSenderTranslated) != 0);

    CFDataRef outData = NULL;
    err = PasteboardCopyItemFlavorData(pb2, got1, CFSTR("public.utf8-plain-text"), &outData);
    check_bool(
        "data.item1_text_matches",
        err == noErr && outData != NULL && CFDataGetLength(outData) == CFDataGetLength(helloData) &&
            memcmp(CFDataGetBytePtr(outData), hello, (size_t)CFDataGetLength(helloData)) == 0);
    if (outData) {
        CFRelease(outData);
        outData = NULL;
    }

    /* Bad item / bad flavor error paths */
    PasteboardItemID bogus = (PasteboardItemID)(uintptr_t)0xdeadbeef;
    check_bool("err.copy_flavors_bad_item",
               PasteboardCopyItemFlavors(pb2, bogus, &flavors) == badPasteboardItemErr);
    check_bool("err.get_flags_bad_item",
               PasteboardGetItemFlavorFlags(pb2, bogus, CFSTR("public.utf8-plain-text"),
                                            &flvFlags) == badPasteboardItemErr);
    check_bool("err.copy_data_bad_item",
               PasteboardCopyItemFlavorData(pb2, bogus, CFSTR("public.utf8-plain-text"),
                                            &outData) == badPasteboardItemErr);
    check_bool("err.get_flags_bad_flavor",
               PasteboardGetItemFlavorFlags(pb2, got1, CFSTR("com.example.missing"), &flvFlags) ==
                   badPasteboardFlavorErr);
    check_bool("err.copy_data_bad_flavor",
               PasteboardCopyItemFlavorData(pb2, got1, CFSTR("com.example.missing"), &outData) ==
                   badPasteboardFlavorErr);

    /* Paste location set / copy / clear */
    CFURLRef locOut = NULL;
    check_bool("loc.empty_err",
               PasteboardCopyPasteLocation(pb1, &locOut) == badPasteboardFlavorErr);

    CFURLRef tmpUrl = CFURLCreateWithFileSystemPath(kCFAllocatorDefault, CFSTR("/tmp"),
                                                    kCFURLPOSIXPathStyle, true);
    err = PasteboardSetPasteLocation(pb2, tmpUrl);
    check_bool("loc.set_ok", err == noErr);

    err = copy_paste_location_wait(pb1, &locOut);
    check_bool("loc.copy_matches", err == noErr && locOut != NULL && CFEqual(locOut, tmpUrl));
    if (locOut) {
        CFRelease(locOut);
        locOut = NULL;
    }

    /* pb2 clears: empties items + paste location, transfers ownership */
    err = PasteboardClear(pb2);
    check_bool("clear.pb2_ok", err == noErr);
    check_bool("loc.cleared_after_clear",
               PasteboardCopyPasteLocation(pb2, &locOut) == badPasteboardIndexErr);
    err = PasteboardGetItemCount(pb2, &count);
    check_bool("items.count_0_after_clear", err == noErr && count == 0);

    sf1 = sync_wait_for_modified(pb1);
    check_bool("sync.pb1_modified_after_pb2_clear", (sf1 & kPasteboardModified) != 0);

    CFRelease(tmpUrl);
    CFRelease(htmlData);
    CFRelease(helloData);
    CFRelease(name1);
    CFRelease(pb2);
    CFRelease(pb1);
}

int main(void) {
    test_abi_constants();
    test_null_params();
    test_pasteboard_lifecycle();

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SHARED-PASTEBOARD-PROBE-DONE\n");
    return (g_fails == 0) ? 0 : 1;
}
