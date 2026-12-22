// SPDX-License-Identifier: MPL-2.0
// F100 host/guest differential probe for CoreText breadth 9: exported
// kCTFont*/kCT* constants, CTFontCopyStringForGlyph, CTFontGetMaximumAdvance,
// CTFontGetWeight/GetWidth, CTFontDescriptorGetSymbolicTraits,
// CTFontGetTextStyle, CTRunGetFont and the system-visible-fonts flag.
// Constants are looked up with dlsym so the probe does not redeclare symbols
// the SDK already declares (some are marked unavailable on macOS).
// Usage: F100-ctprobe <inter.ttf>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <dlfcn.h>

static const char *kConstNames[] = {
    "kCTAdaptiveImageProviderAttributeName",
    "kCTBaselineAttributeName",
    "kCTBaselineClassICFBottom",
    "kCTBaselineClassICFTop",
    "kCTBaselineVerticalOriginalFont",
    "kCTFallbackWritingDirectionAttributeName",
    "kCTFontAssetFontInfoKey",
    "kCTFontAssetType",
    "kCTFontCSSFamilyCursive",
    "kCTFontCSSFamilyEmoji",
    "kCTFontCSSFamilyFangSong",
    "kCTFontCSSFamilyFantasy",
    "kCTFontCSSFamilyMonospace",
    "kCTFontCSSFamilyMonospaceUI",
    "kCTFontCSSFamilyRoundedUI",
    "kCTFontCSSFamilySansSerif",
    "kCTFontCSSFamilySerif",
    "kCTFontCSSFamilySerifUI",
    "kCTFontCSSFamilySystemUI",
    "kCTFontCSSWeightAttribute",
    "kCTFontCSSWidthAttribute",
    "kCTFontCacheGlyphImagesAttribute",
    "kCTFontCodableVariationAttribute",
    "kCTFontCollectionIncludeInvisibleFontsOption",
    "kCTFontCollectionIncludeStubFontsOption",
    "kCTFontCompatibleFullNameKey",
    "kCTFontComponentListAttribute",
    "kCTFontDescriptorMatchingCancelDownloadHandler",
    "kCTFontDescriptorMatchingEstimatedSecondsRemaining",
    "kCTFontDescriptorMatchingLocalizedDescription",
    "kCTFontDescriptorMatchingLocalizedFamilyName",
    "kCTFontDescriptorMatchingProcessedAssetCount",
    "kCTFontDescriptorMatchingTotalAssetCount",
    "kCTFontDescriptorTextStyleAttribute",
    "kCTFontDescriptorTextStyleBlack",
    "kCTFontDescriptorTextStyleBlackItalic",
    "kCTFontDescriptorTextStyleBold",
    "kCTFontDescriptorTextStyleBoldItalic",
    "kCTFontDescriptorTextStyleEmphasized",
    "kCTFontDescriptorTextStyleEmphasizedOblique",
    "kCTFontDescriptorTextStyleHeavy",
    "kCTFontDescriptorTextStyleHeavyItalic",
    "kCTFontDescriptorTextStyleLight",
    "kCTFontDescriptorTextStyleLightItalic",
    "kCTFontDescriptorTextStyleMedium",
    "kCTFontDescriptorTextStyleMediumItalic",
    "kCTFontDescriptorTextStyleOblique",
    "kCTFontDescriptorTextStyleRegular",
    "kCTFontDescriptorTextStyleSemibold",
    "kCTFontDescriptorTextStyleSemiboldItalic",
    "kCTFontDescriptorTextStyleThin",
    "kCTFontDescriptorTextStyleThinAlways",
    "kCTFontDescriptorTextStyleThinItalic",
    "kCTFontDescriptorTextStyleUltraLight",
    "kCTFontDescriptorTextStyleUltraLightAlways",
    "kCTFontDescriptorTextStyleUltraLightItalic",
    "kCTFontDownloadableStubAttribute",
    "kCTFontEmojiMLUpscalingTimeoutAttribute",
    "kCTFontFallbackOptionAttribute",
    "kCTFontFeatureSampleTextNameIDKey",
    "kCTFontFeatureSelectorNameIDKey",
    "kCTFontFeatureTooltipTextNameIDKey",
    "kCTFontFeatureTypeNameIDKey",
    "kCTFontGradeTrait",
    "kCTFontIgnoreLegibilityWeightAttribute",
    "kCTFontIgnoreScriptAnalysisAttribute",
    "kCTFontLanguageAwareLineHeightRatioAttribute",
    "kCTFontLegibilityWeightAttribute",
    "kCTFontLineSpacingOverrideAttribute",
    "kCTFontManagerAvailableFontURLsAddedKey",
    "kCTFontManagerAvailableFontURLsRemovedKey",
    "kCTFontManagerErrorFontAssetNameKey",
    "kCTFontManagerErrorFontDescriptorsKey",
    "kCTFontPostScriptNameAttribute",
    "kCTFontQuickdrawEncodingKey",
    "kCTFontQuickdrawFamilyIdentifierKey",
    "kCTFontQuickdrawFamilyNameKey",
    "kCTFontQuickdrawStyleKey",
    "kCTFontReferenceURLAttribute",
    "kCTFontRegistrationUserInfoAttribute",
    "kCTFontSearchDomainAttribute",
    "kCTFontShapingGlyphsAttribute",
    "kCTFontSizeCategoryAttribute",
    "kCTFontSystemAlternate",
    "kCTFontSystemAlternateBlack",
    "kCTFontSystemAlternateBlackItalic",
    "kCTFontSystemAlternateBold",
    "kCTFontSystemAlternateBoldItalic",
    "kCTFontSystemAlternateDemi",
    "kCTFontSystemAlternateDemiItalic",
    "kCTFontSystemAlternateHeavy",
    "kCTFontSystemAlternateHeavyItalic",
    "kCTFontSystemAlternateItalic",
    "kCTFontSystemAlternateLight",
    "kCTFontSystemAlternateLightItalic",
    "kCTFontSystemAlternateMedium",
    "kCTFontSystemAlternateMediumItalic",
    "kCTFontSystemAlternateThin",
    "kCTFontSystemAlternateThinItalic",
    "kCTFontSystemAlternateUltraLight",
    "kCTFontSystemAlternateUltraLightItalic",
    "kCTFontSystemCondensed",
    "kCTFontSystemCondensedBlack",
    "kCTFontSystemCondensedBold",
    "kCTFontSystemCondensedDemi",
    "kCTFontSystemCondensedHeavy",
    "kCTFontSystemCondensedLight",
    "kCTFontSystemCondensedMedium",
    "kCTFontSystemCondensedThin",
    "kCTFontSystemCondensedUltraLight",
    "kCTFontSystemCore",
    "kCTFontSystemCoreBlack",
    "kCTFontSystemCoreBlackItalic",
    "kCTFontSystemCoreBold",
    "kCTFontSystemCoreBoldItalic",
    "kCTFontSystemCoreCondensed",
    "kCTFontSystemCoreCondensedBlack",
    "kCTFontSystemCoreCondensedBold",
    "kCTFontSystemCoreCondensedDemi",
    "kCTFontSystemCoreCondensedHeavy",
    "kCTFontSystemCoreCondensedLight",
    "kCTFontSystemCoreCondensedMedium",
    "kCTFontSystemCoreCondensedThin",
    "kCTFontSystemCoreCondensedUltraLight",
    "kCTFontSystemCoreDemi",
    "kCTFontSystemCoreDemiItalic",
    "kCTFontSystemCoreHeavy",
    "kCTFontSystemCoreHeavyItalic",
    "kCTFontSystemCoreItalic",
    "kCTFontSystemCoreLight",
    "kCTFontSystemCoreLightItalic",
    "kCTFontSystemCoreMedium",
    "kCTFontSystemCoreMediumItalic",
    "kCTFontSystemCoreThin",
    "kCTFontSystemCoreThinItalic",
    "kCTFontSystemCoreUltraLight",
    "kCTFontSystemCoreUltraLightItalic",
    "kCTFontSystemPreferredSizeBold",
    "kCTFontSystemPreferredSizeRegular",
    "kCTFontTargetEnvironmentAttribute",
    "kCTFontTextStylePlatformAttribute",
    "kCTFontTextStyleTraitsAttribute",
    "kCTFontTrackAttribute",
    "kCTFontUIFontDesignCompact",
    "kCTFontUIFontDesignCompactRounded",
    "kCTFontUIFontDesignCompactSoft",
    "kCTFontUIFontDesignCore",
    "kCTFontUIFontDesignSoft",
    "kCTFontUnscaledTrackingAttribute",
    "kCTFontUserInstalledAttribute",
    "kCTFontValidationActivationInfo",
    "kCTFontValidationFontMD5",
    "kCTFontValidationOptionActivationInfoKeep",
    "kCTFontValidationOptionDynamicActivationInfo",
    "kCTFontValidationOptionDynamicGlyphTests",
    "kCTFontValidationOptionFontSummaryOnly",
    "kCTFontValidationOptionGenerateFontChecksum",
    "kCTFontValidationOptionIgnoreDumpFiles",
    "kCTFontValidationOptionIgnoreErrors",
    "kCTFontValidationOptionRulesList",
    "kCTFontValidationOptionRunDynamic",
    "kCTFontValidationOptionSkipDuplicateFontCheck",
    "kCTFontValidationOverallResult",
    "kCTFontValidationPostScriptName",
    "kCTFontValidationResults",
    "kCTFontValidationRuleAuthor",
    "kCTFontValidationRuleComponents",
    "kCTFontValidationRuleCoverage",
    "kCTFontValidationRuleDescription",
    "kCTFontValidationRuleFormat",
    "kCTFontValidationRuleName",
    "kCTFontValidationRulePriority",
    "kCTFontValidationRuleResult",
    "kCTFontValidationRuleSeverity",
    "kCTFontValidationRuleVersion",
    "kCTFontValidationTestsFailed",
    "kCTFontValidationTestsPassed",
    "kCTFontValidationTestsRun",
    "kCTFontValidationTestsWarned",
    "kCTFontWildcardNameMatchAttribute",
    "kCTFontWildcardNameMatchKeyName",
    "kCTFontWildcardNameMatchKeyString",
    "kCTFontWildcardNameMatchKeyType",
    "kCTFrameForceNonRectPathAttributeName",
    "kCTFrameHangingDescendersAttributeName",
    "kCTFrameHangingLeadingAttributeName",
    "kCTFrameIntegerLineMetricsAttributeName",
    "kCTFrameMaximumNumberOfLinesAttributeName",
    "kCTIntegerMetricsAttributeName",
    "kCTPaletteAttributeName",
    "kCTRenderingStyleAttributeName",
    "kCTRubyAnnotationDrawBaseTextAttributeName",
    "kCTRunMetricsDelegateAttributeName",
    "kCTSecondaryScaleAttributeName",
    "kCTStrikethroughColorAttributeName",
    "kCTStrikethroughStyleAttributeName",
    "kCTTextEffectsContextAttributeName",
    "kCTTextEncapsulationAttributeName",
    "kCTTextEncapsulationTraitEnclosureColor",
    "kCTTextEncapsulationTraitLineWeight",
    "kCTTextEncapsulationTraitPlatterSize",
    "kCTTextEncapsulationTraitScale",
    "kCTTextEncapsulationTraitShape",
    "kCTTextEncapsulationTraitStyle",
    "kCTTextScaleAttributeName",
    "kCTTextScaleRatioAttributeName",
    "kCTTextScaleSecondary",
    "kCTTextScaleStaticWeightMatchingAttributeName",
    "kCTTrimWhitespaceBackgroundAttributeName",
    "kCTTypesetterOptionBidiLevelsProvider",
    "kCTTypesetterOptionVerticalLayout",
    "kCTUIFontTextStyleBody",
    "kCTUIFontTextStyleCallout",
    "kCTUIFontTextStyleCaption1",
    "kCTUIFontTextStyleCaption2",
    "kCTUIFontTextStyleCaption3",
    "kCTUIFontTextStyleEmphasizedBody",
    "kCTUIFontTextStyleEmphasizedExtraLargeTitle",
    "kCTUIFontTextStyleEmphasizedExtraLargeTitle2",
    "kCTUIFontTextStyleExtraLargeTitle",
    "kCTUIFontTextStyleExtraLargeTitle2",
    "kCTUIFontTextStyleFootnote",
    "kCTUIFontTextStyleFootnote1",
    "kCTUIFontTextStyleFootnote2",
    "kCTUIFontTextStyleHeadline",
    "kCTUIFontTextStyleHeadline1",
    "kCTUIFontTextStyleHeadline2",
    "kCTUIFontTextStyleHeadline3",
    "kCTUIFontTextStyleItalicBody",
    "kCTUIFontTextStyleSection1",
    "kCTUIFontTextStyleSection2",
    "kCTUIFontTextStyleSection3",
    "kCTUIFontTextStyleShortBody",
    "kCTUIFontTextStyleShortCaption1",
    "kCTUIFontTextStyleShortFootnote",
    "kCTUIFontTextStyleShortHeadline",
    "kCTUIFontTextStyleShortSubhead",
    "kCTUIFontTextStyleSubhead",
    "kCTUIFontTextStyleSubhead1",
    "kCTUIFontTextStyleSubhead2",
    "kCTUIFontTextStyleSubtitle1",
    "kCTUIFontTextStyleSubtitle2",
    "kCTUIFontTextStyleSubtitle3",
    "kCTUIFontTextStyleTallBody",
    "kCTUIFontTextStyleTitle0",
    "kCTUIFontTextStyleTitle1",
    "kCTUIFontTextStyleTitle2",
    "kCTUIFontTextStyleTitle3",
    "kCTUIFontTextStyleTitle4",
};

extern CFStringRef CTFontCopyStringForGlyph(CTFontRef font, CGGlyph glyph);
extern CGFloat CTFontGetMaximumAdvance(CTFontRef font);
extern CGFloat CTFontGetWeight(CTFontRef font);
extern CGFloat CTFontGetWidth(CTFontRef font);
extern unsigned CTFontDescriptorGetSymbolicTraits(CTFontDescriptorRef desc);
extern CFStringRef CTFontGetTextStyle(CTFontRef font);
extern CTFontRef CTRunGetFont(CTRunRef run);
extern void CTFontManagerEnableSystemVisibleFonts(bool enable);
extern bool CTFontManagerSystemVisibleFontsEnabled(void);

static const char *g_marker = "start";
#define MARK(name) (g_marker = (name))
static void watchdog(int sig) {
    (void)sig;
    char buf[128];
    int n = snprintf(buf, sizeof(buf), "WATCHDOG %s\n", g_marker);
    if (n > 0) write(2, buf, (size_t)n);
    _exit(99);
}
static void PStr(const char *tag, CFStringRef s) {
    if (!s) { printf("%s null\n", tag); fflush(stdout); return; }
    CFIndex len = CFStringGetLength(s);
    char buf[256] = "";
    CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s len=%ld utf8=%s\n", tag, (long)len, buf);
    fflush(stdout);
}
static void printConstant(const char *name) {
    void *sym = dlsym(RTLD_DEFAULT, name);
    if (sym == NULL) { printf("C %s MISSING\n", name); return; }
    const void *v = *(const void **)sym;
    printf("C %s=%s\n", name, v ? [(NSString *)v UTF8String] : "(null)");
}
static CTFontRef fontFromFile(NSString *path, CGFloat size) {
    NSData *data = [NSData dataWithContentsOfFile:path];
    if (data == nil) return NULL;
    CTFontDescriptorRef desc = CTFontManagerCreateFontDescriptorFromData((CFDataRef)data);
    if (desc == NULL) return NULL;
    CTFontRef font = CTFontCreateWithFontDescriptor(desc, size, NULL);
    CFRelease(desc);
    return font;
}

int main(int argc, char **argv) {
    signal(SIGALRM, watchdog);
    alarm(60);
    if (argc < 2) { printf("usage: F100-ctprobe <font>\n"); return 2; }
    MARK("font");
    CTFontRef font = fontFromFile([NSString stringWithUTF8String:argv[1]], 24);
    if (font == NULL) { printf("font null\n"); return 2; }
    printf("font glyphs=%ld\n", (long)CTFontGetGlyphCount(font));
    fflush(stdout);

    MARK("constants");
    for (size_t i = 0; i < sizeof(kConstNames) / sizeof(kConstNames[0]); i++) printConstant(kConstNames[i]);
    {
        void *sym = dlsym(RTLD_DEFAULT, "kCTFontWidthExtraCondensed");
        if (sym) printf("kCTFontWidthExtraCondensed=%.17g\n", *(const double *)sym);
        else printf("kCTFontWidthExtraCondensed MISSING\n");
        sym = dlsym(RTLD_DEFAULT, "kCTFontDefaultWeights");
        if (sym) { for (int i = 0; i < 9; i++) printf("kCTFontDefaultWeights[%d]=%.17g\n", i, ((const double *)sym)[i]); }
        else printf("kCTFontDefaultWeights MISSING\n");
    }
    fflush(stdout);

    MARK("copy-string-for-glyph");
    PStr("csg null", CTFontCopyStringForGlyph(NULL, 36));
    PStr("csg g0", CTFontCopyStringForGlyph(font, 0));
    unichar chars[] = { 'A', 'a', 'g', '.', ' ', 0x01C5, 0x00E9 };
    CGGlyph glyphs[7];
    CTFontGetGlyphsForCharacters(font, chars, glyphs, 7);
    char tag[64];
    for (int i = 0; i < 7; i++) {
        snprintf(tag, sizeof(tag), "csg U+%04X g%u", chars[i], (unsigned)glyphs[i]);
        PStr(tag, CTFontCopyStringForGlyph(font, glyphs[i]));
    }
    PStr("csg oor", CTFontCopyStringForGlyph(font, (CGGlyph)99999));

    MARK("maximum-advance");
    printf("maxadv=%.17g\n", (double)CTFontGetMaximumAdvance(font));
    printf("maxadv null=%.17g\n", (double)CTFontGetMaximumAdvance(NULL));

    MARK("weight-width");
    printf("weight=%.17g width=%.17g\n", (double)CTFontGetWeight(font), (double)CTFontGetWidth(font));
    printf("weight null=%.17g width null=%.17g\n", (double)CTFontGetWeight(NULL), (double)CTFontGetWidth(NULL));

    MARK("descriptor-symbolic-traits");
    NSDictionary *traits = @{ (id)kCTFontSymbolicTrait: [NSNumber numberWithUnsignedInt:0x12345678u],
                              (id)kCTFontWeightTrait: @0.4 };
    NSDictionary *attrs = @{ (id)kCTFontFamilyNameAttribute: @"Helvetica",
                             (id)kCTFontTraitsAttribute: traits,
                             (id)kCTFontSizeAttribute: @12 };
    CTFontDescriptorRef desc = CTFontDescriptorCreateWithAttributes((CFDictionaryRef)attrs);
    printf("descsym traits=0x%x\n", CTFontDescriptorGetSymbolicTraits(desc));
    CFRelease(desc);
    printf("descsym null=0x%x\n", CTFontDescriptorGetSymbolicTraits(NULL));

    MARK("text-style");
    CFStringRef tsAttr = (CFStringRef)*(void **)dlsym(RTLD_DEFAULT, "kCTFontDescriptorTextStyleAttribute");
    CFStringRef tsBold = (CFStringRef)*(void **)dlsym(RTLD_DEFAULT, "kCTFontDescriptorTextStyleBold");
    CFURLRef fontURL = (CFURLRef)[NSURL fileURLWithPath:[NSString stringWithUTF8String:argv[1]]];
    printf("textstyle register=%d\n", (int)CTFontManagerRegisterFontsForURL(fontURL, kCTFontManagerScopeProcess, NULL));
    NSDictionary *tsAttrs = @{ (id)kCTFontNameAttribute: @"Inter-Medium",
                               (id)kCTFontSizeAttribute: @24,
                               (id)tsAttr: (id)tsBold };
    CTFontDescriptorRef tsDesc = CTFontDescriptorCreateWithAttributes((CFDictionaryRef)tsAttrs);
    CTFontRef tsFont = CTFontCreateWithFontDescriptor(tsDesc, 24, NULL);
    CFRelease(tsDesc);
    PStr("textstyle", CTFontGetTextStyle(tsFont));
    CTFontDescriptorRef copyDesc = tsFont ? CTFontCopyFontDescriptor(tsFont) : NULL;
    CFStringRef copyUsage = copyDesc ? (CFStringRef)CTFontDescriptorCopyAttribute(copyDesc, tsAttr) : NULL;
    PStr("textstyle copydesc", copyUsage);
    if (copyUsage) CFRelease(copyUsage);
    if (copyDesc) CFRelease(copyDesc);
    if (tsFont) CFRelease(tsFont);
    CTFontManagerUnregisterFontsForURL(fontURL, kCTFontManagerScopeProcess, NULL);
    PStr("textstyle noattr", CTFontGetTextStyle(font));
    PStr("textstyle nullfont", CTFontGetTextStyle(NULL));

    MARK("run-font");
    NSMutableAttributedString *mas = [[NSMutableAttributedString alloc] initWithString:@"Hello"];
    [mas addAttribute:(id)kCTFontAttributeName value:(id)font range:NSMakeRange(0, 5)];
    CTLineRef line = CTLineCreateWithAttributedString((CFAttributedStringRef)mas);
    [mas release];
    CFArrayRef runs = line ? CTLineGetGlyphRuns(line) : NULL;
    printf("runfont count=%ld\n", runs ? (long)CFArrayGetCount(runs) : -1L);
    if (runs && CFArrayGetCount(runs) > 0) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, 0);
        printf("runfont eq=%d\n", CTRunGetFont(run) == font);
    }
    printf("runfont null=%d\n", CTRunGetFont(NULL) == NULL);
    if (line) CFRelease(line);

    MARK("system-visible-fonts");
    printf("visible before=%d\n", (int)CTFontManagerSystemVisibleFontsEnabled());
    CTFontManagerEnableSystemVisibleFonts(false);
    printf("visible after-false=%d\n", (int)CTFontManagerSystemVisibleFontsEnabled());
    CTFontManagerEnableSystemVisibleFonts(true);
    printf("visible after-true=%d\n", (int)CTFontManagerSystemVisibleFontsEnabled());
    fflush(stdout);

    CFRelease(font);
    MARK("done");
    printf("done\n");
    return 0;
}
