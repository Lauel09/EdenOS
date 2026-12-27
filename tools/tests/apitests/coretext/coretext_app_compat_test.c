/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity test for APP-HF-CORETEXT-1:
 *   1. CTFontCreateForString / CTFontCreateForStringWithLanguage fallback
 *      (P1-LIVE-51 Hex Fiend blank hex/ASCII pane & [EDEN-UNIMPL] spam)
 *   2. CTFontDescriptorIsSystemUIFont (vscodium missing CoreText symbol)
 *   3. Exact installed/registered family lookup before system aliases
 *      (registered "Inter" and "Inter Tight" must not map to Inter Variable)
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreText/CoreText.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "coretext_inter_fixtures.inc"

extern bool CTFontDescriptorIsSystemUIFont(CTFontDescriptorRef descriptor);

static int g_checks = 0;
static int g_fails = 0;

static void record_check(const char *name, bool ok, int val) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: ok=%d val=%d\n", name, ok ? 1 : 0, val);
}

static bool size_matches(CTFontRef f, double expected) {
    if (!f) {
        return false;
    }
    return fabs((double)CTFontGetSize(f) - expected) < 0.01;
}

static void check_for_string_nonnull(const char *name, CTFontRef base, const UniChar *chars,
                                     CFIndex len, bool expect_same) {
    CFStringRef s = CFStringCreateWithCharacters(NULL, chars, len);
    CTFontRef res = CTFontCreateForString(base, s, CFRangeMake(0, len));
    bool ok = (res != NULL) && size_matches(res, 14.0);
    if (expect_same && res != NULL) {
        ok = ok && CFEqual(res, base);
    }
    record_check(name, ok, res != NULL ? 1 : 0);
    if (res) {
        CFRelease(res);
    }
    CFRelease(s);
}

static void check_uifont_type(const char *name, CTFontUIFontType type, bool expected) {
    CTFontRef f = CTFontCreateUIFontForLanguage(type, 13.0, NULL);
    bool got = false;
    bool ok = false;
    if (f != NULL) {
        CTFontDescriptorRef d = CTFontCopyFontDescriptor(f);
        if (d != NULL) {
            got = CTFontDescriptorIsSystemUIFont(d);
            ok = (got == expected);
            CFRelease(d);
        }
        CFRelease(f);
    }
    record_check(name, ok, got ? 1 : 0);
}

static bool write_fixture_font(const char *path, const unsigned char *data, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        return false;
    }
    size_t wrote = fwrite(data, 1, len, f);
    fclose(f);
    return wrote == len;
}

static bool font_family_matches(CTFontRef font, CFStringRef expected_family,
                                CFStringRef expected_ps) {
    if (!font) {
        return false;
    }
    CFStringRef family = CTFontCopyFamilyName(font);
    CFStringRef ps = CTFontCopyPostScriptName(font);
    bool ok = family && ps && CFEqual(family, expected_family) && CFEqual(ps, expected_ps);
    if (family) {
        CFRelease(family);
    }
    if (ps) {
        CFRelease(ps);
    }
    return ok;
}

/* Register two test fonts in the process scope: family "Inter" and family
 * "Inter Tight" (starts with "Inter"). Each request must return its own face. */
static void check_registered_inter_families(void) {
    char path_inter[128], path_inter_tight[128];
    snprintf(path_inter, sizeof(path_inter), "/tmp/eden-ctfont-%ld-inter.ttf", (long)getpid());
    snprintf(path_inter_tight, sizeof(path_inter_tight), "/tmp/eden-ctfont-%ld-inter-tight.ttf",
             (long)getpid());
    bool wrote_inter = write_fixture_font(path_inter, kCTInterTestFont, sizeof(kCTInterTestFont));
    bool wrote_inter_tight =
        write_fixture_font(path_inter_tight, kCTInterTightTestFont, sizeof(kCTInterTightTestFont));
    CFURLRef url_inter =
        wrote_inter ? CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path_inter,
                                                              (CFIndex)strlen(path_inter), false)
                    : NULL;
    CFURLRef url_inter_tight =
        wrote_inter_tight
            ? CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path_inter_tight,
                                                      (CFIndex)strlen(path_inter_tight), false)
            : NULL;
    bool reg_inter =
        url_inter && CTFontManagerRegisterFontsForURL(url_inter, kCTFontManagerScopeProcess, NULL);
    bool reg_inter_tight =
        url_inter_tight &&
        CTFontManagerRegisterFontsForURL(url_inter_tight, kCTFontManagerScopeProcess, NULL);

    CTFontRef font_inter = reg_inter ? CTFontCreateWithName(CFSTR("Inter"), 13.0, NULL) : NULL;
    CTFontRef font_inter_tight =
        reg_inter_tight ? CTFontCreateWithName(CFSTR("Inter Tight"), 13.0, NULL) : NULL;
    bool inter_ok = font_family_matches(font_inter, CFSTR("Inter"), CFSTR("InterTest-Regular"));
    bool inter_tight_ok = font_family_matches(font_inter_tight, CFSTR("Inter Tight"),
                                              CFSTR("InterTightTest-Regular"));
    record_check("family_registered_inter_exact", inter_ok, inter_ok ? 1 : 0);
    record_check("family_registered_inter_prefix", inter_tight_ok, inter_tight_ok ? 1 : 0);
    if (font_inter) {
        CFRelease(font_inter);
    }
    if (font_inter_tight) {
        CFRelease(font_inter_tight);
    }
    if (reg_inter) {
        CTFontManagerUnregisterFontsForURL(url_inter, kCTFontManagerScopeProcess, NULL);
    }
    if (reg_inter_tight) {
        CTFontManagerUnregisterFontsForURL(url_inter_tight, kCTFontManagerScopeProcess, NULL);
    }
    if (url_inter) {
        CFRelease(url_inter);
    }
    if (url_inter_tight) {
        CFRelease(url_inter_tight);
    }
    if (wrote_inter) {
        remove(path_inter);
    }
    if (wrote_inter_tight) {
        remove(path_inter_tight);
    }
}

int main(void) {
    CTFontRef base = CTFontCreateWithName(CFSTR("Helvetica"), 14.0, NULL);
    record_check("base_font_created", base != NULL && size_matches(base, 14.0),
                 base != NULL ? 1 : 0);
    if (!base) {
        printf("CHECKS=%d\nFAILS=%d\nHB-APP-HF-CORETEXT-PROBE-DONE\n", g_checks, g_fails);
        return 1;
    }

    /* Part 1: CTFontCreateForString / CTFontCreateForStringWithLanguage */
    CTFontRef volatile null_font = NULL;
    CFStringRef volatile null_str = NULL;

    CTFontRef r_null_font = CTFontCreateForString(null_font, CFSTR("A"), CFRangeMake(0, 1));
    record_check("for_string_null_font", r_null_font == NULL, r_null_font == NULL ? 0 : 1);
    if (r_null_font) {
        CFRelease(r_null_font);
    }

    CTFontRef r_null_str = CTFontCreateForString(base, null_str, CFRangeMake(0, 0));
    record_check("for_string_null_str", r_null_str == NULL, r_null_str == NULL ? 0 : 1);
    if (r_null_str) {
        CFRelease(r_null_str);
    }

    CTFontRef r_oob = CTFontCreateForString(base, CFSTR("A"), CFRangeMake(5, 1));
    record_check("for_string_oob_range", r_oob == NULL, r_oob == NULL ? 0 : 1);
    if (r_oob) {
        CFRelease(r_oob);
    }

    CTFontRef r_empty_range = CTFontCreateForString(base, CFSTR("A"), CFRangeMake(0, 0));
    record_check("for_string_empty_range",
                 r_empty_range != NULL && CFEqual(r_empty_range, base) &&
                     size_matches(r_empty_range, 14.0),
                 r_empty_range != NULL ? 1 : 0);
    if (r_empty_range) {
        CFRelease(r_empty_range);
    }

    CTFontRef r_empty_str = CTFontCreateForString(base, CFSTR(""), CFRangeMake(0, 0));
    record_check("for_string_empty_str",
                 r_empty_str != NULL && CFEqual(r_empty_str, base) &&
                     size_matches(r_empty_str, 14.0),
                 r_empty_str != NULL ? 1 : 0);
    if (r_empty_str) {
        CFRelease(r_empty_str);
    }

    const UniChar ascii[] = {'H', 'e', 'l', 'l', 'o'};
    check_for_string_nonnull("for_string_ascii", base, ascii, 5, true);

    const UniChar ctrl_nul[] = {0x0000};
    check_for_string_nonnull("for_string_ctrl_nul", base, ctrl_nul, 1, false);

    const UniChar ctrl_bel[] = {0x0007};
    check_for_string_nonnull("for_string_ctrl_bel", base, ctrl_bel, 1, false);

    const UniChar ctrl_nel[] = {0x0085};
    check_for_string_nonnull("for_string_ctrl_nel", base, ctrl_nel, 1, false);

    const UniChar pua_e000[] = {0xE000};
    check_for_string_nonnull("for_string_pua_e000", base, pua_e000, 1, false);

    const UniChar nonchar_ffff[] = {0xFFFF};
    check_for_string_nonnull("for_string_nonchar_ffff", base, nonchar_ffff, 1, false);

    const UniChar unass_0378[] = {0x0378};
    check_for_string_nonnull("for_string_unassigned_0378", base, unass_0378, 1, false);

    const UniChar supp_pua[] = {0xDBC0, 0xDFFD};
    check_for_string_nonnull("for_string_supp_pua", base, supp_pua, 2, false);

    const UniChar mix_cov_first[] = {'A', 0x0378};
    check_for_string_nonnull("for_string_mixed_covered_first", base, mix_cov_first, 2, true);

    const UniChar mix_uncov_first[] = {0x0378, 'A'};
    check_for_string_nonnull("for_string_mixed_uncovered_first", base, mix_uncov_first, 2, false);

    const UniChar mix_nul_ascii[] = {0x0000, 'A'};
    check_for_string_nonnull("for_string_mixed_nul_ascii", base, mix_nul_ascii, 2, true);

    CFStringRef s_un = CFStringCreateWithCharacters(NULL, unass_0378, 1);
    CTFontRef r_lang =
        CTFontCreateForStringWithLanguage(base, s_un, CFRangeMake(0, 1), CFSTR("en"));
    record_check("for_string_with_language_unassigned",
                 r_lang != NULL && size_matches(r_lang, 14.0), r_lang != NULL ? 1 : 0);
    if (r_lang) {
        CFRelease(r_lang);
    }
    CFRelease(s_un);

    /* CTLine with mixed ASCII + uncovered PUA/unassigned codepoints (Hex Fiend ASCII pane pattern) */
    const UniChar hf_chars[] = {'0', '0', 0xE000, 0x0378, 'F', 'F'};
    CFStringRef hf_str = CFStringCreateWithCharacters(NULL, hf_chars, 6);
    CFStringRef attr_keys[1] = {kCTFontAttributeName};
    CFTypeRef attr_vals[1] = {base};
    CFDictionaryRef attr_dict =
        CFDictionaryCreate(NULL, (const void **)attr_keys, (const void **)attr_vals, 1,
                           &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef hf_attr = CFAttributedStringCreate(NULL, hf_str, attr_dict);
    CTLineRef hf_line = CTLineCreateWithAttributedString(hf_attr);
    CFIndex hf_glyphs = hf_line ? CTLineGetGlyphCount(hf_line) : 0;
    double hf_width = hf_line ? CTLineGetTypographicBounds(hf_line, NULL, NULL, NULL) : 0.0;
    record_check("ctline_mixed_pua_renderable", hf_line != NULL && hf_glyphs > 0 && hf_width > 0.0,
                 hf_glyphs > 0 ? 1 : 0);
    if (hf_line) {
        CFRelease(hf_line);
    }
    CFRelease(hf_attr);
    CFRelease(attr_dict);
    CFRelease(hf_str);

    /* Part 2: CTFontDescriptorIsSystemUIFont */
    record_check("sysui_null", !CTFontDescriptorIsSystemUIFont(NULL), 0);

    check_uifont_type("sysui_system", kCTFontUIFontSystem, true);
    check_uifont_type("sysui_emphasized", kCTFontUIFontEmphasizedSystem, true);
    check_uifont_type("sysui_small", kCTFontUIFontSmallSystem, true);
    check_uifont_type("sysui_menu_title", kCTFontUIFontMenuTitle, true);
    check_uifont_type("sysui_label", kCTFontUIFontLabel, true);
    check_uifont_type("sysui_user", kCTFontUIFontUser, false);
    check_uifont_type("sysui_user_fixed", kCTFontUIFontUserFixedPitch, false);

    CTFontDescriptorRef d_helv = CTFontCopyFontDescriptor(base);
    bool helv_sys = CTFontDescriptorIsSystemUIFont(d_helv);
    record_check("sysui_helvetica_font", !helv_sys, helv_sys ? 1 : 0);
    CFRelease(d_helv);

    CTFontRef f_asys = CTFontCreateWithName(CFSTR(".AppleSystemUIFont"), 13.0, NULL);
    bool asys_sys = false;
    if (f_asys) {
        CTFontDescriptorRef d_asys = CTFontCopyFontDescriptor(f_asys);
        if (d_asys) {
            asys_sys = CTFontDescriptorIsSystemUIFont(d_asys);
            CFRelease(d_asys);
        }
        CFRelease(f_asys);
    }
    record_check("sysui_applesys_name_font", asys_sys, asys_sys ? 1 : 0);

    CTFontRef f_amono = CTFontCreateWithName(CFSTR(".AppleSystemUIFontMonospaced"), 13.0, NULL);
    bool amono_sys = true;
    if (f_amono) {
        CTFontDescriptorRef d_amono = CTFontCopyFontDescriptor(f_amono);
        if (d_amono) {
            amono_sys = CTFontDescriptorIsSystemUIFont(d_amono);
            CFRelease(d_amono);
        }
        CFRelease(f_amono);
    }
    record_check("sysui_applesys_mono_font", !amono_sys, amono_sys ? 1 : 0);

    CTFontDescriptorRef d_raw_sfns =
        CTFontDescriptorCreateWithNameAndSize(CFSTR(".SFNS-Regular"), 13.0);
    bool raw_sfns = CTFontDescriptorIsSystemUIFont(d_raw_sfns);
    record_check("sysui_raw_desc_sfns", !raw_sfns, raw_sfns ? 1 : 0);
    CFRelease(d_raw_sfns);

    CTFontDescriptorRef d_raw_helv =
        CTFontDescriptorCreateWithNameAndSize(CFSTR("Helvetica"), 13.0);
    bool raw_helv = CTFontDescriptorIsSystemUIFont(d_raw_helv);
    record_check("sysui_raw_desc_helvetica", !raw_helv, raw_helv ? 1 : 0);
    CTFontDescriptorRef d_match_helv =
        CTFontDescriptorCreateMatchingFontDescriptor(d_raw_helv, NULL);
    bool match_helv = d_match_helv ? CTFontDescriptorIsSystemUIFont(d_match_helv) : true;
    record_check("sysui_match_helvetica", d_match_helv != NULL && !match_helv, match_helv ? 1 : 0);
    if (d_match_helv) {
        CFRelease(d_match_helv);
    }
    CFRelease(d_raw_helv);

    CTFontDescriptorRef d_raw_asys =
        CTFontDescriptorCreateWithNameAndSize(CFSTR(".AppleSystemUIFont"), 13.0);
    CTFontDescriptorRef d_match_asys =
        CTFontDescriptorCreateMatchingFontDescriptor(d_raw_asys, NULL);
    bool match_asys = d_match_asys ? CTFontDescriptorIsSystemUIFont(d_match_asys) : false;
    record_check("sysui_match_applesys", d_match_asys != NULL && match_asys, match_asys ? 1 : 0);
    if (d_match_asys) {
        CFRelease(d_match_asys);
    }
    CFRelease(d_raw_asys);

    CFDictionaryRef empty_dict = CFDictionaryCreate(
        NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontDescriptorRef d_empty = CTFontDescriptorCreateWithAttributes(empty_dict);
    bool empty_sys = CTFontDescriptorIsSystemUIFont(d_empty);
    record_check("sysui_raw_desc_empty", !empty_sys, empty_sys ? 1 : 0);
    CFRelease(d_empty);

    CTFontRef ui_sys = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 13.0, NULL);
    CTFontDescriptorRef d_sys = ui_sys ? CTFontCopyFontDescriptor(ui_sys) : NULL;

    CTFontDescriptorRef d_sys_copy =
        d_sys ? CTFontDescriptorCreateCopyWithAttributes(d_sys, empty_dict) : NULL;
    bool copy_sys = d_sys_copy ? CTFontDescriptorIsSystemUIFont(d_sys_copy) : false;
    record_check("sysui_desc_copy_attrs", copy_sys, copy_sys ? 1 : 0);
    if (d_sys_copy) {
        CFRelease(d_sys_copy);
    }

    CTFontRef ui_copy = ui_sys ? CTFontCreateCopyWithAttributes(ui_sys, 16.0, NULL, NULL) : NULL;
    CTFontDescriptorRef d_ui_copy = ui_copy ? CTFontCopyFontDescriptor(ui_copy) : NULL;
    bool uicopy_sys = d_ui_copy ? CTFontDescriptorIsSystemUIFont(d_ui_copy) : false;
    record_check("sysui_font_copy_attrs", uicopy_sys, uicopy_sys ? 1 : 0);
    if (d_ui_copy) {
        CFRelease(d_ui_copy);
    }
    if (ui_copy) {
        CFRelease(ui_copy);
    }

    CTFontRef ui_rt = d_sys ? CTFontCreateWithFontDescriptor(d_sys, 15.0, NULL) : NULL;
    CTFontDescriptorRef d_ui_rt = ui_rt ? CTFontCopyFontDescriptor(ui_rt) : NULL;
    bool uirt_sys = d_ui_rt ? CTFontDescriptorIsSystemUIFont(d_ui_rt) : false;
    record_check("sysui_roundtrip_desc", uirt_sys, uirt_sys ? 1 : 0);
    if (d_ui_rt) {
        CFRelease(d_ui_rt);
    }
    if (ui_rt) {
        CFRelease(ui_rt);
    }

    if (d_sys) {
        CFRelease(d_sys);
    }
    if (ui_sys) {
        CFRelease(ui_sys);
    }
    CFRelease(empty_dict);

    CFStringRef ukeys[1] = {CFSTR("NSCTFontUIUsageAttribute")};
    CFTypeRef uvals[1] = {CFSTR("CTFontRegularUsage")};
    CFDictionaryRef udict =
        CFDictionaryCreate(NULL, (const void **)ukeys, (const void **)uvals, 1,
                           &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontDescriptorRef d_usage = CTFontDescriptorCreateWithAttributes(udict);
    CTFontRef f_usage = CTFontCreateWithFontDescriptor(d_usage, 13.0, NULL);
    CTFontDescriptorRef df_usage = f_usage ? CTFontCopyFontDescriptor(f_usage) : NULL;
    bool usage_sys = df_usage ? CTFontDescriptorIsSystemUIFont(df_usage) : false;
    record_check("sysui_uiusage_font", usage_sys, usage_sys ? 1 : 0);
    if (df_usage) {
        CFRelease(df_usage);
    }
    if (f_usage) {
        CFRelease(f_usage);
    }
    CFRelease(d_usage);
    CFRelease(udict);

    CFRelease(base);

    /* Part 3: exact registered family lookup before system alias substitution */
    check_registered_inter_families();

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-HF-CORETEXT-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
