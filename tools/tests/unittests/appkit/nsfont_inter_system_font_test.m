/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: EdenOS Contributors
 * Contributor email: contributors@edenos.org
 * Year: 2026
 *
 * nsfont_inter_system_font_test.m -- EdenOS-only system font contract check
 * for issue #173. Every AppKit/CTFont system UI font method must resolve to
 * the Inter variable face (PS name starting "InterVariable"); Menlo/Monaco
 * must map to DejaVu Sans Mono; SF Mono, Andale Mono, JetBrains Mono and
 * .AppleSystemUIFontMonospaced stay on JetBrains Mono; and the
 * monospacedDigitSystemFontOfSize:weight: result must be cached.
 */
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>

static int g_fails = 0;
static int g_checks = 0;

static const char *ps_name_of_font(NSFont *f) {
    if (!f)
        return NULL;
    CGFontRef cg = [f cgFont];
    if (!cg)
        return NULL;
    CFStringRef ps = CGFontCopyPostScriptName(cg);
    static char buf[128];
    buf[0] = '\0';
    if (ps) {
        const char *s = [(NSString *)ps UTF8String];
        if (s)
            snprintf(buf, sizeof(buf), "%s", s);
        CFRelease(ps);
    }
    return buf[0] ? buf : NULL;
}

static void check_system_method(const char *key, NSFont *font) {
    g_checks++;
    const char *ps = ps_name_of_font(font);
    int ok = (ps != NULL && strncmp(ps, "InterVariable", 13) == 0);
    printf("CHECK %s: %s ps=%s\n", key, ok ? "PASS" : "FAIL", ps ? ps : "(null)");
    if (!ok)
        g_fails++;
}

static void check_ps_prefix(const char *key, NSFont *font, const char *prefix) {
    g_checks++;
    const char *ps = ps_name_of_font(font);
    size_t n = strlen(prefix);
    int ok = (ps != NULL && strncmp(ps, prefix, n) == 0);
    printf("CHECK %s: %s ps=%s expect=%s\n", key, ok ? "PASS" : "FAIL", ps ? ps : "(null)", prefix);
    if (!ok)
        g_fails++;
}

static void check_ctfont_prefix(const char *key, CTFontRef font, const char *prefix) {
    g_checks++;
    CFStringRef ps = font ? CTFontCopyPostScriptName(font) : NULL;
    const char *s = ps ? [(NSString *)ps UTF8String] : NULL;
    size_t n = strlen(prefix);
    int ok = (s != NULL && strncmp(s, prefix, n) == 0);
    printf("CHECK %s: %s ps=%s expect=%s\n", key, ok ? "PASS" : "FAIL", s ? s : "(null)", prefix);
    if (ps)
        CFRelease(ps);
    if (!ok)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSFont *reg = [NSFont systemFontOfSize:13.0];
        check_system_method("nsfont_system_13", reg);
        check_system_method("nsfont_system_0", [NSFont systemFontOfSize:0.0]);
        check_system_method("nsfont_system_weight_regular",
                            [NSFont systemFontOfSize:13.0 weight:NSFontWeightRegular]);
        check_system_method("nsfont_system_weight_medium",
                            [NSFont systemFontOfSize:13.0 weight:NSFontWeightMedium]);
        check_system_method("nsfont_system_weight_semibold",
                            [NSFont systemFontOfSize:13.0 weight:NSFontWeightSemibold]);
        check_system_method("nsfont_system_weight_bold",
                            [NSFont systemFontOfSize:13.0 weight:NSFontWeightBold]);
        check_system_method("nsfont_system_weight_ultralight",
                            [NSFont systemFontOfSize:13.0 weight:NSFontWeightUltraLight]);
        check_system_method("nsfont_system_weight_black",
                            [NSFont systemFontOfSize:13.0 weight:NSFontWeightBlack]);
        check_system_method("nsfont_monospaced_digit_13_reg",
                            [NSFont monospacedDigitSystemFontOfSize:13.0
                                                             weight:NSFontWeightRegular]);
        check_system_method("nsfont_monospaced_digit_13_bold",
                            [NSFont monospacedDigitSystemFontOfSize:13.0 weight:NSFontWeightBold]);
        check_system_method("nsfont_monospaced_digit_11_med",
                            [NSFont monospacedDigitSystemFontOfSize:11.0
                                                             weight:NSFontWeightMedium]);
        check_system_method("nsfont_bold_system_13", [NSFont boldSystemFontOfSize:13.0]);
        check_system_method("nsfont_message_13", [NSFont messageFontOfSize:13.0]);
        check_system_method("nsfont_menu_13", [NSFont menuFontOfSize:13.0]);
        check_system_method("nsfont_label_10", [NSFont labelFontOfSize:10.0]);
        check_system_method("nsfont_label_13", [NSFont labelFontOfSize:13.0]);
        check_system_method("nsfont_control_content_12", [NSFont controlContentFontOfSize:12.0]);
        check_system_method("nsfont_menu_bar_13", [NSFont menuBarFontOfSize:13.0]);
        check_system_method("nsfont_palette_11", [NSFont paletteFontOfSize:11.0]);
        check_system_method("nsfont_title_bar_13", [NSFont titleBarFontOfSize:13.0]);
        check_system_method("nsfont_tooltips_11", [NSFont toolTipsFontOfSize:11.0]);
        check_system_method("nsfont_user_12", [NSFont userFontOfSize:12.0]);

        /* Monospace family mapping contract. */
        check_ps_prefix("nsfont_menlo", [NSFont fontWithName:@"Menlo" size:13.0], "DejaVuSansMono");
        check_ps_prefix("nsfont_menlo_regular", [NSFont fontWithName:@"Menlo-Regular" size:13.0],
                        "DejaVuSansMono");
        check_ps_prefix("nsfont_menlo_bold", [NSFont fontWithName:@"Menlo-Bold" size:13.0],
                        "DejaVuSansMono");
        check_ps_prefix("nsfont_monaco", [NSFont fontWithName:@"Monaco" size:13.0],
                        "DejaVuSansMono");
        check_ps_prefix("nsfont_dejavu_mono", [NSFont fontWithName:@"DejaVuSansMono" size:13.0],
                        "DejaVuSansMono");
        check_ps_prefix("nsfont_sfmono", [NSFont fontWithName:@"SFMono-Regular" size:13.0],
                        "JetBrainsMono");
        check_ps_prefix("nsfont_jetbrains",
                        [NSFont fontWithName:@"JetBrainsMono-Regular" size:13.0], "JetBrainsMono");
        check_ps_prefix("nsfont_apple_monospaced",
                        [NSFont fontWithName:@".AppleSystemUIFontMonospaced" size:13.0],
                        "JetBrainsMono");
        check_ps_prefix("nsfont_andale", [NSFont fontWithName:@"Andale Mono" size:13.0],
                        "JetBrainsMono");
        check_ps_prefix("nsfont_monospaced_system",
                        [NSFont monospacedSystemFontOfSize:13.0 weight:NSFontWeightRegular],
                        "JetBrainsMono");
        check_ps_prefix("nsfont_user_fixed_pitch", [NSFont userFixedPitchFontOfSize:11.0],
                        "JetBrainsMono");

        /* CoreText entry points use the same mapping. */
        CTFontRef ctSystem = CTFontCreateUIFontForLanguage(kCTFontSystemFontType, 13.0, NULL);
        check_ctfont_prefix("ctfont_system_ui", ctSystem, "InterVariable");
        if (ctSystem)
            CFRelease(ctSystem);
        CTFontRef ctMenlo = CTFontCreateWithName(CFSTR("Menlo"), 13.0, NULL);
        check_ctfont_prefix("ctfont_menlo", ctMenlo, "DejaVuSansMono");
        if (ctMenlo)
            CFRelease(ctMenlo);
        CTFontRef ctMonaco = CTFontCreateWithName(CFSTR("Monaco"), 13.0, NULL);
        check_ctfont_prefix("ctfont_monaco", ctMonaco, "DejaVuSansMono");
        if (ctMonaco)
            CFRelease(ctMonaco);
        CTFontRef ctSFMono = CTFontCreateWithName(CFSTR("SFMono-Regular"), 13.0, NULL);
        check_ctfont_prefix("ctfont_sfmono", ctSFMono, "JetBrainsMono");
        if (ctSFMono)
            CFRelease(ctSFMono);
        CTFontRef ctAppleMono =
            CTFontCreateWithName(CFSTR(".AppleSystemUIFontMonospaced"), 13.0, NULL);
        check_ctfont_prefix("ctfont_apple_monospaced", ctAppleMono, "JetBrainsMono");
        if (ctAppleMono)
            CFRelease(ctAppleMono);

        /* monospacedDigitSystemFontOfSize:weight: must return the cached object. */
        g_checks++;
        NSFont *a = [NSFont monospacedDigitSystemFontOfSize:13.0 weight:NSFontWeightRegular];
        NSFont *b = [NSFont monospacedDigitSystemFontOfSize:13.0 weight:NSFontWeightRegular];
        int cache_ok = (a != nil && a == b);
        printf("CHECK nsfont_monospaced_digit_cache: %s same=%d\n", cache_ok ? "PASS" : "FAIL",
               a == b);
        if (!cache_ok)
            g_fails++;
        g_checks++;
        NSFont *c = [NSFont monospacedDigitSystemFontOfSize:13.0 weight:NSFontWeightSemibold];
        NSFont *d = [NSFont monospacedDigitSystemFontOfSize:13.0 weight:NSFontWeightSemibold];
        int distinct_ok = (c != nil && c == d && c != a);
        printf("CHECK nsfont_monospaced_digit_cache_weight_distinct: %s same=%d distinct=%d\n",
               distinct_ok ? "PASS" : "FAIL", c == d, c != a);
        if (!distinct_ok)
            g_fails++;

        printf("NSFONT_INTER_SUMMARY checks=%d FAILS=%d\n", g_checks, g_fails);
        printf("PROBE_DONE FAILS=%d\n", g_fails);
    }
    return g_fails ? 1 : 0;
}
