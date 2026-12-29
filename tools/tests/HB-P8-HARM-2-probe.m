/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-HARM-2-probe.m -- Guest verification probe for Phase 8.0 P8-HARM-2:
 *   1. Thread-local NSAppearance stack & cross-thread isolation
 *   2. Centralized live theme refresh (AppleInterfaceThemeChangedNotification
 *      + org.edenos.harmony.themeChanged)
 *   3. NSColor_catalog routed through CoreUI HarmonyTheme (Modern + Classic,
 *      Light/Dark/High-Contrast, all 6 Eden accents)
 *   4. NSImageSymbolConfiguration forwarding to PlutoSVG CoreUISymbols
 *      (scale, weight, hierarchical, palette, monochrome)
 *   5. NSVisualEffectView opt-in blur gate (default OFF -> opaque Harmony
 *      elevated surface; opt-in ON -> SkyLight alpha=0 clear + backdrop flag)
 *   6. NSWindow standardWindowButton: + Harmony stock controls rendering
 *      (NSThemeFrame, NSButton, NSSwitch, NSToolbarView)
 */

#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreUI/HarmonyTheme.h>

#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

@interface NSWindow (Harm2ProbePrivate)
- (BOOL)_hasActiveBehindWindowVisualEffectView;
@end

@interface NSAppearance (EdenHarmony)
+ (void)_refreshSystemAppearance;
+ (NSAppearance *)_systemAppearance;
+ (CUIHarmonyThemeFamily)_harmonyThemeFamily;
+ (CUIHarmonyAccent)_harmonyAccent;
+ (BOOL)_harmonyBackdropBlurEnabled;
+ (BOOL)_harmonyIncreaseContrastEnabled;
- (CUIHarmonyAppearance)_harmonyAppearanceCode;
@end

static int g_fails = 0;

static void report_check(const char *name, int pass, const char *detail) {
    if (pass) {
        printf("CHECK %s: PASS (%s)\n", name, detail ? detail : "ok");
    } else {
        printf("CHECK %s: FAIL (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
    fflush(stdout);
}

static int color_close(NSColor *c, double tr, double tg, double tb, double tol) {
    if (!c) return 0;
    NSColor *rgb = [c colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
    if (!rgb) rgb = c;
    double dr = fabs([rgb redComponent] - tr);
    double dg = fabs([rgb greenComponent] - tg);
    double db = fabs([rgb blueComponent] - tb);
    return (dr <= tol && dg <= tol && db <= tol);
}

static void set_harmony_pref(CFStringRef key, CFPropertyListRef val) {
    CFPreferencesSetAppValue(key, val, CFSTR("org.edenos.Harmony"));
    CFPreferencesAppSynchronize(CFSTR("org.edenos.Harmony"));
}

static void set_global_pref(CFStringRef key, CFPropertyListRef val) {
    CFPreferencesSetAppValue(key, val, kCFPreferencesAnyApplication);
    CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
}

static void reset_harmony_prefs(void) {
    set_harmony_pref(CFSTR("ThemeFamily"), NULL);
    set_harmony_pref(CFSTR("AccentColor"), NULL);
    set_harmony_pref(CFSTR("EnableBackdropBlur"), NULL);
    set_harmony_pref(CFSTR("IncreaseContrast"), NULL);
    set_global_pref(CFSTR("AppleInterfaceStyle"), NULL);
    [NSAppearance _refreshSystemAppearance];
}

/* --------------------------------------------------------------------------
 * 1. Thread-local NSAppearance stack & concurrent cross-thread isolation
 * -------------------------------------------------------------------------- */
typedef struct {
    int is_dark;
    int ok;
    double luma_sum;
} tls_worker_arg_t;

static void *tls_worker_fn(void *arg) {
    tls_worker_arg_t *w = (tls_worker_arg_t *)arg;
    @autoreleasepool {
        NSAppearance *app = [NSAppearance appearanceNamed:
            w->is_dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
        __block int all_ok = 1;
        __block double sum = 0.0;
        for (int i = 0; i < 40; i++) {
            [app performAsCurrentDrawingAppearance:^{
                NSAppearance *cur = [NSAppearance currentDrawingAppearance];
                CUIHarmonyAppearance code = [cur _harmonyAppearanceCode];
                if (w->is_dark && code != CUIHarmonyAppearanceDark) all_ok = 0;
                if (!w->is_dark && code != CUIHarmonyAppearanceLight) all_ok = 0;

                NSColor *bg = [[NSColor windowBackgroundColor]
                    colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
                double luma = 0.2126 * [bg redComponent]
                            + 0.7152 * [bg greenComponent]
                            + 0.0722 * [bg blueComponent];
                sum += luma;
                if (w->is_dark && luma > 0.35) all_ok = 0;
                if (!w->is_dark && luma < 0.70) all_ok = 0;
            }];
        }
        w->ok = all_ok;
        w->luma_sum = sum / 40.0;
    }
    return NULL;
}

static void test_appearance_tls(void) {
    reset_harmony_prefs();
    NSAppearance *light = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
    NSAppearance *dark = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    NSAppearance *hcDark = [NSAppearance appearanceNamed:NSAppearanceNameAccessibilityHighContrastDarkAqua];

    [NSAppearance setCurrentAppearance:light];
    __block int nest_ok = 1;
    if ([[NSAppearance currentDrawingAppearance] _harmonyAppearanceCode] != CUIHarmonyAppearanceLight)
        nest_ok = 0;

    [dark performAsCurrentDrawingAppearance:^{
        if ([[NSAppearance currentDrawingAppearance] _harmonyAppearanceCode] != CUIHarmonyAppearanceDark)
            nest_ok = 0;
        [hcDark performAsCurrentDrawingAppearance:^{
            if ([[NSAppearance currentDrawingAppearance] _harmonyAppearanceCode] != CUIHarmonyAppearanceHighContrastDark)
                nest_ok = 0;
        }];
        if ([[NSAppearance currentDrawingAppearance] _harmonyAppearanceCode] != CUIHarmonyAppearanceDark)
            nest_ok = 0;
    }];

    if ([[NSAppearance currentDrawingAppearance] _harmonyAppearanceCode] != CUIHarmonyAppearanceLight)
        nest_ok = 0;

    tls_worker_arg_t a_light = { .is_dark = 0, .ok = 0, .luma_sum = 0.0 };
    tls_worker_arg_t a_dark  = { .is_dark = 1, .ok = 0, .luma_sum = 0.0 };
    pthread_t t1, t2;
    pthread_create(&t1, NULL, tls_worker_fn, &a_light);
    pthread_create(&t2, NULL, tls_worker_fn, &a_dark);
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    char msg[160];
    snprintf(msg, sizeof(msg), "nest=%d light_tls=%d(luma=%.2f) dark_tls=%d(luma=%.2f)",
             nest_ok, a_light.ok, a_light.luma_sum, a_dark.ok, a_dark.luma_sum);
    report_check("APPEARANCE_TLS_AND_ISOLATION",
                 nest_ok && a_light.ok && a_dark.ok, msg);
}

/* --------------------------------------------------------------------------
 * 2. Centralized live theme refresh
 * -------------------------------------------------------------------------- */
@interface Harm2ObserverView : NSView
@property (nonatomic, assign) int changeCount;
@end

@implementation Harm2ObserverView
- (void)viewDidChangeEffectiveAppearance {
    self.changeCount += 1;
}
@end

static void test_live_refresh(void) {
    reset_harmony_prefs();
    NSWindow *win = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(40, 40, 200, 120)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    Harm2ObserverView *obs = [[Harm2ObserverView alloc] initWithFrame:NSMakeRect(0, 0, 200, 120)];
    [[win contentView] addSubview:obs];
    int before = obs.changeCount;

    /* Switch to Dark + Classic + Amber and trigger live notification */
    set_global_pref(CFSTR("AppleInterfaceStyle"), CFSTR("Dark"));
    set_harmony_pref(CFSTR("ThemeFamily"), CFSTR("Classic"));
    set_harmony_pref(CFSTR("AccentColor"), CFSTR("Amber"));

    [[NSDistributedNotificationCenter defaultCenter]
        postNotificationName:@"org.edenos.harmony.themeChanged"
                      object:nil
                    userInfo:nil
          deliverImmediately:YES];
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.15]];

    /* Also verify direct refresh path */
    [NSAppearance _refreshSystemAppearance];
    [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];

    CUIHarmonyAppearance appCode = [[NSAppearance _systemAppearance] _harmonyAppearanceCode];
    CUIHarmonyThemeFamily fam = [NSAppearance _harmonyThemeFamily];
    CUIHarmonyAccent acc = [NSAppearance _harmonyAccent];
    int after = obs.changeCount;

    int pass = (appCode == CUIHarmonyAppearanceDark) &&
               (fam == CUIHarmonyThemeFamilyClassic) &&
               (acc == CUIHarmonyAccentAmber) &&
               (after > before);

    char msg[160];
    snprintf(msg, sizeof(msg), "app=%d fam=%d acc=%d viewChanges=%d->%d",
             (int)appCode, (int)fam, (int)acc, before, after);
    report_check("CENTRALIZED_LIVE_REFRESH", pass, msg);

    [win close];
    reset_harmony_prefs();
}

/* --------------------------------------------------------------------------
 * 3. NSColor_catalog -> CoreUI HarmonyTheme tokens (2 families x 4 modes x 6 accents)
 * -------------------------------------------------------------------------- */
static void test_color_catalog_tokens(void) {
    reset_harmony_prefs();
    __block int ok = 1;
    __block int checks = 0;

    const char *famNames[2] = { "Modern", "Classic" };
    CUIHarmonyThemeFamily fams[2] = { CUIHarmonyThemeFamilyModern, CUIHarmonyThemeFamilyClassic };
    NSAppearanceName appNames[4] = {
        NSAppearanceNameAqua,
        NSAppearanceNameDarkAqua,
        NSAppearanceNameAccessibilityHighContrastAqua,
        NSAppearanceNameAccessibilityHighContrastDarkAqua
    };
    CUIHarmonyAppearance appCodes[4] = {
        CUIHarmonyAppearanceLight,
        CUIHarmonyAppearanceDark,
        CUIHarmonyAppearanceHighContrastLight,
        CUIHarmonyAppearanceHighContrastDark
    };

    for (int f = 0; f < 2; f++) {
        CFStringRef cfFam = CFStringCreateWithCString(NULL, famNames[f], kCFStringEncodingUTF8);
        set_harmony_pref(CFSTR("ThemeFamily"), cfFam);
        CFRelease(cfFam);
        [NSAppearance _refreshSystemAppearance];
        CUIHarmonyThemeFamily curFam = fams[f];

        for (int a = 0; a < 4; a++) {
            NSAppearance *ap = [NSAppearance appearanceNamed:appNames[a]];
            CUIHarmonyAppearance curApp = appCodes[a];
            [ap performAsCurrentDrawingAppearance:^{
                double r, g, b, al;
                if (CUIHarmonyThemeCopyColor(curFam, curApp, CUIHarmonyAccentTeal,
                                             "windowBackgroundColor", &r, &g, &b, &al)) {
                    if (!color_close([NSColor windowBackgroundColor], r, g, b, 0.02)) ok = 0;
                    checks++;
                }
                if (CUIHarmonyThemeCopyColor(curFam, curApp, CUIHarmonyAccentTeal,
                                             "underPageBackgroundColor", &r, &g, &b, &al)) {
                    if (!color_close([NSColor underPageBackgroundColor], r, g, b, 0.02)) ok = 0;
                    checks++;
                }
                if (CUIHarmonyThemeCopyColor(curFam, curApp, CUIHarmonyAccentTeal,
                                             "labelColor", &r, &g, &b, &al)) {
                    if (!color_close([NSColor labelColor], r, g, b, 0.02)) ok = 0;
                    checks++;
                }
            }];
        }
    }

    /* Verify all 6 Eden accents resolve to distinct colors matching CoreUI */
    const char *accNames[6] = { "Teal", "Sage", "Amber", "Terracotta", "Indigo", "Graphite" };
    CUIHarmonyAccent accEnums[6] = {
        CUIHarmonyAccentTeal, CUIHarmonyAccentSage, CUIHarmonyAccentAmber,
        CUIHarmonyAccentTerracotta, CUIHarmonyAccentIndigo, CUIHarmonyAccentGraphite
    };
    double accR[6], accG[6], accB[6];
    set_harmony_pref(CFSTR("ThemeFamily"), CFSTR("Modern"));

    NSAppearance *light = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
    for (int i = 0; i < 6; i++) {
        CFStringRef cfAcc = CFStringCreateWithCString(NULL, accNames[i], kCFStringEncodingUTF8);
        set_harmony_pref(CFSTR("AccentColor"), cfAcc);
        CFRelease(cfAcc);
        [NSAppearance _refreshSystemAppearance];
        CUIHarmonyAccent curAcc = accEnums[i];

        __block double rr = 0, gg = 0, bb = 0;
        [light performAsCurrentDrawingAppearance:^{
            NSColor *c = [[NSColor controlAccentColor]
                colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
            rr = [c redComponent]; gg = [c greenComponent]; bb = [c blueComponent];
            double tr, tg, tb, ta;
            if (CUIHarmonyThemeGetAccentColor(curAcc, CUIHarmonyAppearanceLight, true,
                                              &tr, &tg, &tb, &ta)) {
                if (!color_close(c, tr, tg, tb, 0.02)) ok = 0;
                checks++;
            }
        }];
        accR[i] = rr; accG[i] = gg; accB[i] = bb;
    }

    int distinct_pairs = 0;
    for (int i = 0; i < 6; i++) {
        for (int j = i + 1; j < 6; j++) {
            double d = fabs(accR[i] - accR[j]) + fabs(accG[i] - accG[j]) + fabs(accB[i] - accB[j]);
            if (d > 0.05) distinct_pairs++;
        }
    }
    if (distinct_pairs < 15) ok = 0;

    char msg[160];
    snprintf(msg, sizeof(msg), "tokenChecks=%d distinctAccentPairs=%d/15", checks, distinct_pairs);
    report_check("NSCOLOR_CATALOG_HARMONY_TOKENS", ok && checks >= 24, msg);
    reset_harmony_prefs();
}

/* --------------------------------------------------------------------------
 * 4. NSImageSymbolConfiguration -> PlutoSVG CoreUISymbols
 * -------------------------------------------------------------------------- */
typedef struct {
    int non_empty;
    int colored_pixels;
    int red_dominant;
    int blue_dominant;
} bitmap_stats_t;

static bitmap_stats_t render_image_stats(NSImage *img, int w, int h) {
    bitmap_stats_t st = {0, 0, 0, 0};
    if (!img) return st;
    uint8_t *px = (uint8_t *)calloc((size_t)(w * h * 4), 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(px, (size_t)w, (size_t)h, 8, (size_t)(w * 4),
                                             cs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    NSGraphicsContext *gctx = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:NO];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:gctx];
    [img drawInRect:NSMakeRect(0, 0, w, h)
           fromRect:NSZeroRect
          operation:NSCompositingOperationSourceOver
           fraction:1.0];
    [NSGraphicsContext restoreGraphicsState];

    for (int i = 0; i < w * h; i++) {
        uint8_t r = px[i * 4 + 0];
        uint8_t g = px[i * 4 + 1];
        uint8_t b = px[i * 4 + 2];
        uint8_t a = px[i * 4 + 3];
        if (a > 16) {
            st.non_empty++;
            int maxc = r > g ? (r > b ? r : b) : (g > b ? g : b);
            int minc = r < g ? (r < b ? r : b) : (g < b ? g : b);
            if (maxc - minc > 25) st.colored_pixels++;
            if (r > b + 35 && r > g + 20) st.red_dominant++;
            if (b > r + 35 && b > g + 15) st.blue_dominant++;
        }
    }

    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    free(px);
    return st;
}

static void test_symbol_configuration(void) {
    NSImage *base = [NSImage imageWithSystemSymbolName:@"folder" accessibilityDescription:nil];
    int base_ok = (base != nil && [base isTemplate]);

    NSImageSymbolConfiguration *cSmall = [NSImageSymbolConfiguration
        configurationWithPointSize:20.0 weight:NSFontWeightRegular scale:NSImageSymbolScaleSmall];
    NSImageSymbolConfiguration *cMed = [NSImageSymbolConfiguration
        configurationWithPointSize:20.0 weight:NSFontWeightRegular scale:NSImageSymbolScaleMedium];
    NSImageSymbolConfiguration *cLarge = [NSImageSymbolConfiguration
        configurationWithPointSize:20.0 weight:NSFontWeightRegular scale:NSImageSymbolScaleLarge];

    NSImage *iSmall = [base imageWithSymbolConfiguration:cSmall];
    NSImage *iMed   = [base imageWithSymbolConfiguration:cMed];
    NSImage *iLarge = [base imageWithSymbolConfiguration:cLarge];
    int scale_ok = (iSmall && iMed && iLarge &&
                    iSmall.size.width < iMed.size.width &&
                    iMed.size.width < iLarge.size.width);

    NSImageSymbolConfiguration *cThin = [NSImageSymbolConfiguration
        configurationWithPointSize:32.0 weight:NSFontWeightThin scale:NSImageSymbolScaleMedium];
    NSImageSymbolConfiguration *cBold = [NSImageSymbolConfiguration
        configurationWithPointSize:32.0 weight:NSFontWeightBold scale:NSImageSymbolScaleMedium];
    bitmap_stats_t sThin = render_image_stats([base imageWithSymbolConfiguration:cThin], 48, 48);
    bitmap_stats_t sBold = render_image_stats([base imageWithSymbolConfiguration:cBold], 48, 48);
    int weight_ok = (sThin.non_empty > 40 && sBold.non_empty > sThin.non_empty);

    NSImageSymbolConfiguration *cHier = [NSImageSymbolConfiguration
        configurationWithHierarchicalColor:[NSColor colorWithCalibratedRed:0.06 green:0.46 blue:0.43 alpha:1.0]];
    NSImage *iHier = [base imageWithSymbolConfiguration:cHier];
    bitmap_stats_t sHier = render_image_stats(iHier, 48, 48);
    int hier_ok = (iHier != nil && ![iHier isTemplate] && sHier.colored_pixels > 40);

    NSImage *bell = [NSImage imageWithSystemSymbolName:@"bell" accessibilityDescription:nil];
    NSImageSymbolConfiguration *cPal = [NSImageSymbolConfiguration
        configurationWithPaletteColors:@[
            [NSColor colorWithCalibratedRed:0.90 green:0.15 blue:0.15 alpha:1.0],
            [NSColor colorWithCalibratedRed:0.15 green:0.25 blue:0.90 alpha:1.0]
        ]];
    NSImage *iPal = [(bell ? bell : base) imageWithSymbolConfiguration:cPal];
    bitmap_stats_t sPal = render_image_stats(iPal, 48, 48);
    int pal_ok = (iPal != nil && ![iPal isTemplate] && sPal.colored_pixels > 40);

    char msg[200];
    snprintf(msg, sizeof(msg),
             "base=%d scale=%.1f<%.1f<%.1f weight=%d<%d hier=%d(col=%d) pal=%d(col=%d)",
             base_ok,
             iSmall ? iSmall.size.width : 0.0,
             iMed ? iMed.size.width : 0.0,
             iLarge ? iLarge.size.width : 0.0,
             sThin.non_empty, sBold.non_empty,
             hier_ok, sHier.colored_pixels,
             pal_ok, sPal.colored_pixels);
    report_check("NSIMAGE_SYMBOL_CONFIG_PLUTOSVG",
                 base_ok && scale_ok && weight_ok && hier_ok && pal_ok, msg);
}

/* --------------------------------------------------------------------------
 * 5. NSVisualEffectView opt-in blur gate
 * -------------------------------------------------------------------------- */
static void sample_vev_center(NSVisualEffectView *v, uint8_t pre_r, uint8_t pre_g,
                              uint8_t pre_b, uint8_t pre_a, uint8_t out_rgba[4]) {
    int w = 80, h = 80;
    uint8_t *px = (uint8_t *)malloc((size_t)(w * h * 4));
    for (int i = 0; i < w * h; i++) {
        px[i * 4 + 0] = pre_r;
        px[i * 4 + 1] = pre_g;
        px[i * 4 + 2] = pre_b;
        px[i * 4 + 3] = pre_a;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(px, (size_t)w, (size_t)h, 8, (size_t)(w * 4),
                                             cs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    NSGraphicsContext *gctx = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:NO];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:gctx];
    [v drawRect:NSMakeRect(0, 0, w, h)];
    [NSGraphicsContext restoreGraphicsState];

    int mid = (h / 2) * w + (w / 2);
    out_rgba[0] = px[mid * 4 + 0];
    out_rgba[1] = px[mid * 4 + 1];
    out_rgba[2] = px[mid * 4 + 2];
    out_rgba[3] = px[mid * 4 + 3];

    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    free(px);
}

static void test_visual_effect_opt_in_blur(void) {
    reset_harmony_prefs();
    NSWindow *win = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(20, 20, 200, 140)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    NSVisualEffectView *vev = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0, 0, 80, 80)];
    vev.blendingMode = NSVisualEffectBlendingModeBehindWindow;
    vev.material = NSVisualEffectMaterialSidebar;
    vev.state = NSVisualEffectStateActive;
    [[win contentView] addSubview:vev];

    /* Default (Modern): EnableBackdropBlur == true -> SkyLight alpha=0 clear */
    BOOL def_blur = [NSAppearance _harmonyBackdropBlurEnabled];
    BOOL def_opaque = [vev isOpaque];
    BOOL def_win_flag = [win _hasActiveBehindWindowVisualEffectView];
    uint8_t on_px[4] = {255, 0, 255, 255};
    uint8_t *on_ptr = on_px;
    [[NSAppearance appearanceNamed:NSAppearanceNameAqua] performAsCurrentDrawingAppearance:^{
        sample_vev_center(vev, 255, 0, 255, 255, on_ptr);
    }];
    int on_ok = (def_blur && !def_opaque && def_win_flag && on_px[3] == 0);

    /* Explicit OFF (Reduce transparency): EnableBackdropBlur == false -> crisp opaque surface */
    set_harmony_pref(CFSTR("EnableBackdropBlur"), kCFBooleanFalse);
    [NSAppearance _refreshSystemAppearance];
    BOOL off_blur = [NSAppearance _harmonyBackdropBlurEnabled];
    BOOL off_opaque = [vev isOpaque];
    BOOL off_win_flag = [win _hasActiveBehindWindowVisualEffectView];
    uint8_t off_px[4] = {0, 0, 0, 0};
    uint8_t *off_ptr = off_px;
    [[NSAppearance appearanceNamed:NSAppearanceNameAqua] performAsCurrentDrawingAppearance:^{
        sample_vev_center(vev, 0, 0, 0, 0, off_ptr);
    }];
    int off_ok = (!off_blur && off_opaque && !off_win_flag && off_px[3] >= 250);

    /* Classic never blurs even when EnableBackdropBlur == true */
    set_harmony_pref(CFSTR("ThemeId"), CFSTR("classic"));
    set_harmony_pref(CFSTR("EnableBackdropBlur"), kCFBooleanTrue);
    [NSAppearance _refreshSystemAppearance];
    BOOL cls_blur = [NSAppearance _harmonyBackdropBlurEnabled];
    BOOL cls_opaque = [vev isOpaque];
    BOOL cls_win_flag = [win _hasActiveBehindWindowVisualEffectView];
    uint8_t cls_px[4] = {0, 0, 0, 0};
    uint8_t *cls_ptr = cls_px;
    [[NSAppearance appearanceNamed:NSAppearanceNameAqua] performAsCurrentDrawingAppearance:^{
        sample_vev_center(vev, 0, 0, 0, 0, cls_ptr);
    }];
    int cls_ok = (!cls_blur && cls_opaque && !cls_win_flag && cls_px[3] >= 250);

    char msg[260];
    snprintf(msg, sizeof(msg),
             "on(blur=%d,opq=%d,win=%d,a=%u) off(blur=%d,opq=%d,win=%d,a=%u) classic(blur=%d,opq=%d,win=%d,a=%u)",
             def_blur, def_opaque, def_win_flag, (unsigned)on_px[3],
             off_blur, off_opaque, off_win_flag, (unsigned)off_px[3],
             cls_blur, cls_opaque, cls_win_flag, (unsigned)cls_px[3]);
    report_check("NSVISUALEFFECTVIEW_OPTIN_BLUR", on_ok && off_ok && cls_ok, msg);

    [win close];
    reset_harmony_prefs();
}

/* --------------------------------------------------------------------------
 * 6. NSWindow standardWindowButton: & Harmony Stock Controls Rendering
 * -------------------------------------------------------------------------- */
static int render_view_non_empty(NSView *v, int w, int h) {
    uint8_t *px = (uint8_t *)calloc((size_t)(w * h * 4), 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(px, (size_t)w, (size_t)h, 8, (size_t)(w * 4),
                                             cs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    NSGraphicsContext *gctx = [NSGraphicsContext graphicsContextWithCGContext:ctx flipped:NO];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:gctx];
    [v drawRect:NSMakeRect(0, 0, w, h)];
    [NSGraphicsContext restoreGraphicsState];
    int count = 0;
    for (int i = 0; i < w * h; i++) {
        if (px[i * 4 + 3] > 16) count++;
    }
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    free(px);
    return count;
}

static void test_window_buttons_and_controls(void) {
    reset_harmony_prefs();
    NSWindow *win = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(50, 50, 320, 200)
                  styleMask:(NSWindowStyleMaskTitled |
                             NSWindowStyleMaskClosable |
                             NSWindowStyleMaskMiniaturizable |
                             NSWindowStyleMaskResizable)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    NSButton *bClose = [win standardWindowButton:NSWindowCloseButton];
    NSButton *bMini  = [win standardWindowButton:NSWindowMiniaturizeButton];
    NSButton *bZoom  = [win standardWindowButton:NSWindowZoomButton];

    int btns_ok = (bClose != nil && bMini != nil && bZoom != nil &&
                   [bClose isKindOfClass:[NSButton class]] &&
                   [bClose action] == @selector(performClose:) &&
                   [bMini action] == @selector(performMiniaturize:) &&
                   [bZoom action] == @selector(performZoom:) &&
                   [bClose target] == win);

    NSButton *btn = [[NSButton alloc] initWithFrame:NSMakeRect(10, 10, 100, 32)];
    [btn setTitle:@"Harmony"];
    [btn setBezelStyle:NSBezelStyleRounded];

    NSSwitch *sw = [[NSSwitch alloc] initWithFrame:NSMakeRect(10, 50, 44, 24)];
    [sw setState:NSControlStateValueOff];
    int sw_off_px = render_view_non_empty(sw, 44, 24);
    [sw setState:NSControlStateValueOn];
    int sw_on_px = render_view_non_empty(sw, 44, 24);

    int btn_px = render_view_non_empty(btn, 100, 32);

    /* Switch to Classic Dark and render again to ensure zero crashes */
    set_harmony_pref(CFSTR("ThemeFamily"), CFSTR("Classic"));
    [NSAppearance _refreshSystemAppearance];
    __block int dark_btn_px = 0;
    [[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua] performAsCurrentDrawingAppearance:^{
        dark_btn_px = render_view_non_empty(btn, 100, 32);
    }];

    char msg[180];
    snprintf(msg, sizeof(msg), "stdBtns=%d btnPx=%d darkBtnPx=%d swOff=%d swOn=%d",
             btns_ok, btn_px, dark_btn_px, sw_off_px, sw_on_px);
    report_check("WINDOW_BUTTONS_AND_HARMONY_CONTROLS",
                 btns_ok && btn_px > 200 && dark_btn_px > 200 && sw_off_px > 100 && sw_on_px > 100,
                 msg);

    [win close];
    reset_harmony_prefs();
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    @autoreleasepool {
        [NSApplication sharedApplication];
        test_appearance_tls();
        test_live_refresh();
        test_color_catalog_tokens();
        test_symbol_configuration();
        test_visual_effect_opt_in_blur();
        test_window_buttons_and_controls();
        printf("=== HB-P8-HARM-2-PROBE FAILS=%d ===\n", g_fails);
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
