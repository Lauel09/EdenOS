/* SPDX-License-Identifier: MPL-2.0
 *
 * tis_keymods_test.c -- Strictly macOS-clean Carbon TIS, SecureEventInput, TSM,
 * EventTarget/Handler/HotKey & GetCurrentKeyModifiers differential parity test
 * for APP-SUBLIME-4 + APP-CARBON-SHARED-2.
 */

#include <Carbon/Carbon.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void emit_check_int(const char *key, long val, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, val);
    if (val != expected) {
        g_fails++;
        fprintf(stderr, "FAIL %s: got=%ld expected=%ld\n", key, val, expected);
    }
}

static void emit_check_cfstr(const char *key, CFStringRef val, const char *expected) {
    char buf[256] = "<NULL>";
    int match = 0;
    if (val != NULL && CFGetTypeID(val) == CFStringGetTypeID()) {
        if (CFStringGetCString(val, buf, sizeof(buf), kCFStringEncodingUTF8)) {
            match = (strcmp(buf, expected) == 0);
        }
    }
    g_checks++;
    printf("CHECK %s: %s\n", key, buf);
    if (!match) {
        g_fails++;
        fprintf(stderr, "FAIL %s: got=\"%s\" expected=\"%s\"\n", key, buf, expected);
    }
}

static OSStatus test_event_handler(EventHandlerCallRef next_handler, EventRef event,
                                   void *user_data) {
    (void)next_handler;
    (void)event;
    (void)user_data;
    return eventNotHandledErr;
}

int main(void) {
    /* 1. Exact kTISProperty* / kTISCategory* / kTISType* / kTISNotify* constant strings */
    emit_check_cfstr("const_is_ascii_capable", kTISPropertyInputSourceIsASCIICapable,
                     "TISPropertyInputSourceIsASCIICapable");
    emit_check_cfstr("const_bundle_id", kTISPropertyBundleID, "TSMInputSourcePropertyBundleID");
    emit_check_cfstr("const_category", kTISPropertyInputSourceCategory,
                     "TISPropertyInputSourceCategory");
    emit_check_cfstr("const_is_enabled", kTISPropertyInputSourceIsEnabled,
                     "TSMInputSourcePropertyIsEnabled");
    emit_check_cfstr("const_languages", kTISPropertyInputSourceLanguages,
                     "TISPropertyInputSourceLanguages");
    emit_check_cfstr("const_type", kTISPropertyInputSourceType, "TISPropertyInputSourceType");
    emit_check_cfstr("const_localized_name", kTISPropertyLocalizedName,
                     "TSMInputSourcePropertyLocalizedName");
    emit_check_cfstr("const_source_id", kTISPropertyInputSourceID, "TISPropertyInputSourceID");
    emit_check_cfstr("const_unicode_layout", kTISPropertyUnicodeKeyLayoutData,
                     "TISPropertyUnicodeKeyLayoutData");
    emit_check_cfstr("const_cat_keyboard", kTISCategoryKeyboardInputSource,
                     "TISCategoryKeyboardInputSource");
    emit_check_cfstr("const_type_layout", kTISTypeKeyboardLayout, "TISTypeKeyboardLayout");
    emit_check_cfstr("const_type_input_mode", kTISTypeKeyboardInputMode,
                     "TISTypeKeyboardInputMode");
    emit_check_cfstr("const_notify_enabled_changed", kTISNotifyEnabledKeyboardInputSourcesChanged,
                     "com.apple.Carbon.TISNotifyEnabledKeyboardInputSourcesChanged");

    /* 2. TISCopyCurrentASCIICapableKeyboardLayoutInputSource & TISGetInputSourceProperty */
    TISInputSourceRef src = TISCopyCurrentASCIICapableKeyboardLayoutInputSource();
    emit_check_int("ascii_layout_nonnull", src != NULL ? 1 : 0, 1);
    if (src != NULL) {
        void *v_id = TISGetInputSourceProperty(src, kTISPropertyInputSourceID);
        emit_check_int("prop_id_is_str",
                       (v_id != NULL && CFGetTypeID(v_id) == CFStringGetTypeID()) ? 1 : 0, 1);
        emit_check_cfstr("prop_id_val", (CFStringRef)v_id, "com.apple.keylayout.US");

        void *v_ascii = TISGetInputSourceProperty(src, kTISPropertyInputSourceIsASCIICapable);
        emit_check_int("prop_ascii_is_bool",
                       (v_ascii != NULL && CFGetTypeID(v_ascii) == CFBooleanGetTypeID()) ? 1 : 0,
                       1);
        emit_check_int("prop_ascii_val",
                       (v_ascii != NULL && CFGetTypeID(v_ascii) == CFBooleanGetTypeID() &&
                        CFBooleanGetValue((CFBooleanRef)v_ascii))
                           ? 1
                           : 0,
                       1);

        void *v_en = TISGetInputSourceProperty(src, kTISPropertyInputSourceIsEnabled);
        emit_check_int("prop_enabled_is_bool",
                       (v_en != NULL && CFGetTypeID(v_en) == CFBooleanGetTypeID()) ? 1 : 0, 1);
        emit_check_int("prop_enabled_val",
                       (v_en != NULL && CFGetTypeID(v_en) == CFBooleanGetTypeID() &&
                        CFBooleanGetValue((CFBooleanRef)v_en))
                           ? 1
                           : 0,
                       1);

        void *v_cat = TISGetInputSourceProperty(src, kTISPropertyInputSourceCategory);
        emit_check_cfstr("prop_category_val", (CFStringRef)v_cat, "TISCategoryKeyboardInputSource");

        void *v_type = TISGetInputSourceProperty(src, kTISPropertyInputSourceType);
        emit_check_cfstr("prop_type_val", (CFStringRef)v_type, "TISTypeKeyboardLayout");

        void *v_bid = TISGetInputSourceProperty(src, kTISPropertyBundleID);
        emit_check_cfstr("prop_bundle_id_val", (CFStringRef)v_bid, "com.apple.keyboardlayout.all");

        void *v_name = TISGetInputSourceProperty(src, kTISPropertyLocalizedName);
        emit_check_cfstr("prop_localized_name_val", (CFStringRef)v_name, "U.S.");

        void *v_langs = TISGetInputSourceProperty(src, kTISPropertyInputSourceLanguages);
        int langs_ok = 0;
        CFStringRef lang0 = NULL;
        if (v_langs != NULL && CFGetTypeID(v_langs) == CFArrayGetTypeID()) {
            CFArrayRef arr = (CFArrayRef)v_langs;
            if (CFArrayGetCount(arr) >= 1) {
                CFTypeRef elem = CFArrayGetValueAtIndex(arr, 0);
                if (elem != NULL && CFGetTypeID(elem) == CFStringGetTypeID()) {
                    langs_ok = 1;
                    lang0 = (CFStringRef)elem;
                }
            }
        }
        emit_check_int("prop_langs_is_array_ge1", langs_ok, 1);
        emit_check_cfstr("prop_langs_first", lang0, "en");

        void *v_uchr = TISGetInputSourceProperty(src, kTISPropertyUnicodeKeyLayoutData);
        int uchr_ok = 0;
        if (v_uchr != NULL && CFGetTypeID(v_uchr) == CFDataGetTypeID()) {
            if (CFDataGetLength((CFDataRef)v_uchr) >= 16) {
                uchr_ok = 1;
            }
        }
        emit_check_int("prop_uchr_data_ge16", uchr_ok, 1);

        void *v_unk = TISGetInputSourceProperty(src, CFSTR("com.example.nonexistent.tis.key"));
        emit_check_int("prop_unknown_null", v_unk == NULL ? 1 : 0, 1);

        void *v_null_src = TISGetInputSourceProperty(NULL, kTISPropertyInputSourceID);
        emit_check_int("prop_null_src_null", v_null_src == NULL ? 1 : 0, 1);

        CFRelease(src);
    }

    /* 3. Repeated Copy/Release ownership & Get-property stability loop */
    int loop_ok = 1;
    for (int i = 0; i < 32; i++) {
        TISInputSourceRef s = TISCopyCurrentASCIICapableKeyboardLayoutInputSource();
        if (s == NULL) {
            loop_ok = 0;
            break;
        }
        void *p1 = TISGetInputSourceProperty(s, kTISPropertyInputSourceIsASCIICapable);
        void *p2 = TISGetInputSourceProperty(s, kTISPropertyInputSourceLanguages);
        void *p3 = TISGetInputSourceProperty(s, kTISPropertyLocalizedName);
        if (p1 == NULL || p2 == NULL || p3 == NULL) {
            loop_ok = 0;
        }
        CFRelease(s);
    }
    emit_check_int("copy_release_loop_ok", loop_ok, 1);

    /* 4. TISCreateInputSourceList, TISCreateASCIICapableInputSourceList, Override */
    CFArrayRef list_all = TISCreateInputSourceList(NULL, true);
    emit_check_int("tis_list_all_ge1", (list_all != NULL && CFArrayGetCount(list_all) >= 1) ? 1 : 0,
                   1);
    if (list_all != NULL) {
        CFRelease(list_all);
    }

    CFArrayRef list_en = TISCreateInputSourceList(NULL, false);
    emit_check_int("tis_list_enabled_ge1",
                   (list_en != NULL && CFArrayGetCount(list_en) >= 1) ? 1 : 0, 1);
    if (list_en != NULL) {
        CFRelease(list_en);
    }

    const void *fk = kTISPropertyInputSourceID;
    const void *fv_us = CFSTR("com.apple.keylayout.US");
    CFDictionaryRef filt_us =
        CFDictionaryCreate(kCFAllocatorDefault, &fk, &fv_us, 1, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CFArrayRef list_us = TISCreateInputSourceList(filt_us, false);
    emit_check_int("tis_list_us_count", (list_us != NULL) ? (long)CFArrayGetCount(list_us) : -1, 1);
    if (list_us != NULL) {
        CFRelease(list_us);
    }
    CFRelease(filt_us);

    const void *fv_bad = CFSTR("com.example.does.not.exist.layout");
    CFDictionaryRef filt_bad =
        CFDictionaryCreate(kCFAllocatorDefault, &fk, &fv_bad, 1, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CFArrayRef list_bad = TISCreateInputSourceList(filt_bad, false);
    emit_check_int("tis_list_nonexistent_null", list_bad == NULL ? 1 : 0, 1);
    if (list_bad != NULL) {
        CFRelease(list_bad);
    }
    CFRelease(filt_bad);

    CFArrayRef list_ascii = TISCreateASCIICapableInputSourceList();
    int ascii_list_ok = 0;
    if (list_ascii != NULL && CFArrayGetCount(list_ascii) >= 1) {
        TISInputSourceRef first = (TISInputSourceRef)CFArrayGetValueAtIndex(list_ascii, 0);
        void *flag = TISGetInputSourceProperty(first, kTISPropertyInputSourceIsASCIICapable);
        if (flag != NULL && CFGetTypeID(flag) == CFBooleanGetTypeID() &&
            CFBooleanGetValue((CFBooleanRef)flag)) {
            ascii_list_ok = 1;
        }
        CFRelease(list_ascii);
    }
    emit_check_int("tis_list_ascii_ge1", ascii_list_ok, 1);

    TISInputSourceRef ovr = TISCopyInputMethodKeyboardLayoutOverride();
    emit_check_int("tis_ime_override_null", ovr == NULL ? 1 : 0, 1);
    if (ovr != NULL) {
        CFRelease(ovr);
    }

    /* 5. Secure Event Input (ref-counted lifecycle) */
    emit_check_int("sec_init_enabled", IsSecureEventInputEnabled() ? 1 : 0, 0);
    emit_check_int("sec_extra_disable0", (long)DisableSecureEventInput(), (long)paramErr);
    emit_check_int("sec_enable1", (long)EnableSecureEventInput(), (long)noErr);
    emit_check_int("sec_enable2", (long)EnableSecureEventInput(), (long)noErr);
    emit_check_int("sec_disable1", (long)DisableSecureEventInput(), (long)noErr);
    emit_check_int("sec_disable2", (long)DisableSecureEventInput(), (long)noErr);
    emit_check_int("sec_extra_disable3", (long)DisableSecureEventInput(), (long)paramErr);
    emit_check_int("sec_final_enabled", IsSecureEventInputEnabled() ? 1 : 0, 0);

    /* 6. TSM Document Properties */
    TSMDocumentID doc = TSMGetActiveDocument();
    uint32_t tsm_val = 0x12345678U;
    emit_check_int("tsm_set_doc_rc",
                   (long)TSMSetDocumentProperty(doc, 'eden', sizeof(tsm_val), &tsm_val),
                   (long)noErr);
    emit_check_int("tsm_remove_doc_rc", (long)TSMRemoveDocumentProperty(doc, 'eden'), (long)noErr);
    emit_check_int("tsm_set_null_rc",
                   (long)TSMSetDocumentProperty(NULL, 'eden', sizeof(tsm_val), &tsm_val),
                   (long)noErr);
    emit_check_int("tsm_remove_null_rc", (long)TSMRemoveDocumentProperty(NULL, 'eden'),
                   (long)noErr);

    /* 7. GetCurrentKeyModifiers & GetCurrentEventKeyModifiers */
    emit_check_int("keymods_sizeof", (long)sizeof(GetCurrentKeyModifiers()), 4);
    emit_check_int("keymods_val", (long)GetCurrentKeyModifiers(), 0);
    emit_check_int("evt_keymods_sizeof", (long)sizeof(GetCurrentEventKeyModifiers()), 4);
    emit_check_int("evt_keymods_val", (long)GetCurrentEventKeyModifiers(), 0);

    /* 8. Carbon Event Targets, Handlers, Parameters & HotKeys */
    EventTargetRef app_t = GetApplicationEventTarget();
    EventTargetRef disp_t = GetEventDispatcherTarget();
    emit_check_int("evt_app_target_nonnull", app_t != NULL ? 1 : 0, 1);
    emit_check_int("evt_disp_target_nonnull", disp_t != NULL ? 1 : 0, 1);
    emit_check_int("evt_targets_distinct", app_t != disp_t ? 1 : 0, 1);

    EventTypeSpec spec = {kEventClassKeyboard, kEventHotKeyPressed};
    EventHandlerUPP upp = NewEventHandlerUPP(test_event_handler);
    EventHandlerRef href = NULL;
    emit_check_int("evt_install_null_target",
                   (long)InstallEventHandler(NULL, upp, 1, &spec, NULL, &href), (long)paramErr);
    emit_check_int("evt_install_null_handler",
                   (long)InstallEventHandler(app_t, NULL, 1, &spec, NULL, &href), (long)paramErr);
    emit_check_int("evt_install_zero_types",
                   (long)InstallEventHandler(app_t, upp, 0, NULL, NULL, &href), (long)noErr);
    emit_check_int("evt_remove_zero_types", (long)RemoveEventHandler(href), (long)noErr);
    href = NULL;

    emit_check_int("evt_install_valid",
                   (long)InstallEventHandler(app_t, upp, 1, &spec, NULL, &href), (long)noErr);
    emit_check_int("evt_install_href_nonnull", href != NULL ? 1 : 0, 1);
    emit_check_int("evt_remove_null", (long)RemoveEventHandler(NULL), (long)paramErr);
    emit_check_int("evt_remove_valid", (long)RemoveEventHandler(href), (long)noErr);

    EventHotKeyID hkid = {'EDEN', 1};
    EventHotKeyRef hkref = NULL;
    emit_check_int("evt_getparam_null",
                   (long)GetEventParameter(NULL, kEventParamDirectObject, typeEventHotKeyID, NULL,
                                           sizeof(hkid), NULL, &hkid),
                   (long)paramErr);
    emit_check_int("hotkey_reg_null_target",
                   (long)RegisterEventHotKey(0x31, cmdKey | optionKey, hkid, NULL, 0, &hkref),
                   (long)paramErr);
    emit_check_int("hotkey_reg_null_outref",
                   (long)RegisterEventHotKey(0x31, cmdKey | optionKey, hkid, app_t, 0, NULL),
                   (long)paramErr);
    emit_check_int("hotkey_unreg_null", (long)UnregisterEventHotKey(NULL), (long)paramErr);

    OSStatus hk_rc = RegisterEventHotKey(0x31, cmdKey | optionKey, hkid, app_t, 0, &hkref);
    int hk_ok = 0;
    if (hk_rc == noErr) {
        if (hkref != NULL && UnregisterEventHotKey(hkref) == noErr) {
            hk_ok = 1;
        }
    } else if (hk_rc == eventInternalErr && hkref == NULL) {
        /* Headless macOS without WindowServer returns eventInternalErr (-9868). */
        hk_ok = 1;
    }
    emit_check_int("hotkey_lifecycle_ok", hk_ok, 1);

    DisposeEventHandlerUPP(upp);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SUBLIME-CARBON-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
