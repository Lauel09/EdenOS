/* SPDX-License-Identifier: MPL-2.0
 *
 * tis_keymods_test.c -- Strictly macOS-clean Carbon TIS & GetCurrentKeyModifiers
 * differential parity test for APP-SUBLIME-4:
 *   - TISCopyCurrentASCIICapableKeyboardLayoutInputSource
 *   - kTISPropertyInputSourceIsASCIICapable
 *   - kTISPropertyBundleID
 *   - kTISPropertyInputSourceCategory
 *   - kTISPropertyInputSourceIsEnabled
 *   - kTISPropertyInputSourceLanguages
 *   - kTISPropertyInputSourceType
 *   - kTISPropertyLocalizedName
 *   - TISGetInputSourceProperty (all keys + unknown key + NULL source)
 *   - GetCurrentKeyModifiers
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

int main(void) {
    /* 1. Exact kTISProperty* constant string values */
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

    /* 2. TISCopyCurrentASCIICapableKeyboardLayoutInputSource */
    TISInputSourceRef src = TISCopyCurrentASCIICapableKeyboardLayoutInputSource();
    emit_check_int("ascii_layout_nonnull", src != NULL ? 1 : 0, 1);
    if (src != NULL) {
        /* InputSourceID */
        void *v_id = TISGetInputSourceProperty(src, kTISPropertyInputSourceID);
        emit_check_int("prop_id_is_str",
                       (v_id != NULL && CFGetTypeID(v_id) == CFStringGetTypeID()) ? 1 : 0, 1);
        emit_check_cfstr("prop_id_val", (CFStringRef)v_id, "com.apple.keylayout.US");

        /* IsASCIICapable */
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

        /* IsEnabled */
        void *v_en = TISGetInputSourceProperty(src, kTISPropertyInputSourceIsEnabled);
        emit_check_int("prop_enabled_is_bool",
                       (v_en != NULL && CFGetTypeID(v_en) == CFBooleanGetTypeID()) ? 1 : 0, 1);
        emit_check_int("prop_enabled_val",
                       (v_en != NULL && CFGetTypeID(v_en) == CFBooleanGetTypeID() &&
                        CFBooleanGetValue((CFBooleanRef)v_en))
                           ? 1
                           : 0,
                       1);

        /* Category */
        void *v_cat = TISGetInputSourceProperty(src, kTISPropertyInputSourceCategory);
        emit_check_cfstr("prop_category_val", (CFStringRef)v_cat, "TISCategoryKeyboardInputSource");

        /* Type */
        void *v_type = TISGetInputSourceProperty(src, kTISPropertyInputSourceType);
        emit_check_cfstr("prop_type_val", (CFStringRef)v_type, "TISTypeKeyboardLayout");

        /* BundleID */
        void *v_bid = TISGetInputSourceProperty(src, kTISPropertyBundleID);
        emit_check_cfstr("prop_bundle_id_val", (CFStringRef)v_bid, "com.apple.keyboardlayout.all");

        /* LocalizedName */
        void *v_name = TISGetInputSourceProperty(src, kTISPropertyLocalizedName);
        emit_check_cfstr("prop_localized_name_val", (CFStringRef)v_name, "U.S.");

        /* Languages */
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

        /* UnicodeKeyLayoutData */
        void *v_uchr = TISGetInputSourceProperty(src, kTISPropertyUnicodeKeyLayoutData);
        int uchr_ok = 0;
        if (v_uchr != NULL && CFGetTypeID(v_uchr) == CFDataGetTypeID()) {
            if (CFDataGetLength((CFDataRef)v_uchr) >= 16) {
                uchr_ok = 1;
            }
        }
        emit_check_int("prop_uchr_data_ge16", uchr_ok, 1);

        /* Unknown key & NULL inputSource */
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

    /* 4. GetCurrentKeyModifiers return size and mask */
    emit_check_int("keymods_sizeof", (long)sizeof(GetCurrentKeyModifiers()), 4);
    UInt32 mods = GetCurrentKeyModifiers();
    /* No hardware modifier keys are held during automated test execution. */
    emit_check_int("keymods_val", (long)mods, 0);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SUBLIME-CARBON-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
