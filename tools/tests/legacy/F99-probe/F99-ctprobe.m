// SPDX-License-Identifier: MPL-2.0
// F99 host/guest differential probe for CoreText breadth 8: exported
// kCTFont* constants (string values and CGFloat weights/widths),
// CTRunGetBaseAdvancesAndOrigins, CTLineEnumerateCaretOffsets,
// CTFramesetterCreateWithTypesetter, CTRunDraw and CTFrameDraw.
// Usage: F99-ctprobe <inter.ttf>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>

extern const CFStringRef kCTFontUIFontDesignTrait, kCTFontUIFontDesignDefault, kCTFontUIFontDesignSerif, kCTFontUIFontDesignAlternate, kCTFontUIFontDesignRounded, kCTFontUIFontDesignMonospaced;
extern const CFStringRef kCTFontContentSizeCategoryXS, kCTFontContentSizeCategoryS, kCTFontContentSizeCategoryM, kCTFontContentSizeCategoryL, kCTFontContentSizeCategoryXL, kCTFontContentSizeCategoryXXL, kCTFontContentSizeCategoryXXXL;
extern const CFStringRef kCTFontContentSizeCategoryAccessibilityM, kCTFontContentSizeCategoryAccessibilityL, kCTFontContentSizeCategoryAccessibilityXL, kCTFontContentSizeCategoryAccessibilityXXL, kCTFontContentSizeCategoryAccessibilityXXXL;
extern const CFStringRef kCTFontFeatureSampleTextKey, kCTFontFeatureTooltipTextKey, kCTImposedGlyphAttributeName;
extern const CFStringRef kCTFontDescriptorLanguageAttribute, kCTFontDesignLanguagesAttribute, kCTFontMarketingNameKey, kCTFontPreferredFamilyNameKey, kCTFontPreferredSubFamilyNameKey, kCTFontSyntheticFamilyNameKey, kCTFontSyntheticNameKey;
extern const CFStringRef kCTFontPaletteAttribute, kCTFontPaletteColorsAttribute, kCTFontLangSysListAttribute, kCTFontOpticalPointSizesAttribute, kCTFontAllowCellularDownloadAttribute;
extern const CGFloat kCTFontWeightUltraLight, kCTFontWeightThin, kCTFontWeightLight, kCTFontWeightRegular, kCTFontWeightMedium, kCTFontWeightSemibold, kCTFontWeightBold, kCTFontWeightHeavy, kCTFontWeightBlack;
extern const CGFloat kCTFontWidthUltraCompressed, kCTFontWidthExtraCompressed, kCTFontWidthCompressed, kCTFontWidthCondensed, kCTFontWidthSemiCondensed, kCTFontWidthStandard, kCTFontWidthSemiExpanded, kCTFontWidthExpanded, kCTFontWidthExtraExpanded, kCTFontWidthUltraExpanded;

static const char *g_marker = "start";
#define MARK(name) (g_marker = (name))
static void watchdog(int sig) {
    (void)sig;
    char buf[128];
    int n = snprintf(buf, sizeof(buf), "WATCHDOG %s\n", g_marker);
    if (n > 0) write(2, buf, (size_t)n);
    _exit(99);
}
static void PStr(const char *name, CFStringRef v) {
    if (!v) { printf("%s null\n", name); return; }
    int isstr = (CFGetTypeID(v) == CFStringGetTypeID()) ? 1 : 0;
    char buf[256] = "";
    if (isstr) CFStringGetCString(v, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s isstr=%d val=%s\n", name, isstr, buf);
    fflush(stdout);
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
static CFMutableAttributedStringRef attrString(NSString *s, CTFontRef font) {
    CFMutableAttributedStringRef mas = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(mas, CFRangeMake(0, 0), (CFStringRef)s);
    if (font) CFAttributedStringSetAttribute(mas, CFRangeMake(0, [s length]), kCTFontAttributeName, font);
    return mas;
}
static long inkCount(CGContextRef ctx) {
    CGImageRef img = CGBitmapContextCreateImage(ctx);
    if (!img) return -1;
    CFDataRef d = (CFDataRef)CGDataProviderCopyData(CGImageGetDataProvider(img));
    const unsigned char *px = CFDataGetBytePtr(d);
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img), bpr = CGImageGetBytesPerRow(img);
    long total = 0;
    for (size_t y = 0; y < h; y++) for (size_t x = 0; x < w; x++) {
        const unsigned char *p = px + y * bpr + x * 4;
        if (p[0] < 250 || p[1] < 250 || p[2] < 250) total++;
    }
    CFRelease(d); CGImageRelease(img);
    return total;
}
static CGContextRef makeCtx(void) {
    CGContextRef ctx = CGBitmapContextCreate(NULL, 200, 60, 8, 200 * 4, CGColorSpaceCreateDeviceRGB(), (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGContextSetRGBFillColor(ctx, 1, 1, 1, 1);
    CGContextFillRect(ctx, CGRectMake(0, 0, 200, 60));
    CGContextSetRGBFillColor(ctx, 0, 0, 0, 1);
    return ctx;
}

int main(int argc, char **argv) {
    signal(SIGALRM, watchdog);
    alarm(60);
    if (argc < 2) { printf("usage: F99-ctprobe <font>\n"); return 2; }
    MARK("consts");
    PStr("designTrait", kCTFontUIFontDesignTrait);
    PStr("designDefault", kCTFontUIFontDesignDefault);
    PStr("designSerif", kCTFontUIFontDesignSerif);
    PStr("designAlternate", kCTFontUIFontDesignAlternate);
    PStr("designRounded", kCTFontUIFontDesignRounded);
    PStr("designMonospaced", kCTFontUIFontDesignMonospaced);
    PStr("cscXS", kCTFontContentSizeCategoryXS);
    PStr("cscS", kCTFontContentSizeCategoryS);
    PStr("cscM", kCTFontContentSizeCategoryM);
    PStr("cscL", kCTFontContentSizeCategoryL);
    PStr("cscXL", kCTFontContentSizeCategoryXL);
    PStr("cscXXL", kCTFontContentSizeCategoryXXL);
    PStr("cscXXXL", kCTFontContentSizeCategoryXXXL);
    PStr("cscAccM", kCTFontContentSizeCategoryAccessibilityM);
    PStr("cscAccL", kCTFontContentSizeCategoryAccessibilityL);
    PStr("cscAccXL", kCTFontContentSizeCategoryAccessibilityXL);
    PStr("cscAccXXL", kCTFontContentSizeCategoryAccessibilityXXL);
    PStr("cscAccXXXL", kCTFontContentSizeCategoryAccessibilityXXXL);
    PStr("featSampleTextKey", kCTFontFeatureSampleTextKey);
    PStr("featTooltipTextKey", kCTFontFeatureTooltipTextKey);
    PStr("imposedGlyph", kCTImposedGlyphAttributeName);
    PStr("descLanguageAttr", kCTFontDescriptorLanguageAttribute);
    PStr("designLanguagesAttr", kCTFontDesignLanguagesAttribute);
    PStr("marketingNameKey", kCTFontMarketingNameKey);
    PStr("preferredFamilyKey", kCTFontPreferredFamilyNameKey);
    PStr("preferredSubFamilyKey", kCTFontPreferredSubFamilyNameKey);
    PStr("syntheticFamilyKey", kCTFontSyntheticFamilyNameKey);
    PStr("syntheticNameKey", kCTFontSyntheticNameKey);
    PStr("paletteAttr", kCTFontPaletteAttribute);
    PStr("paletteColorsAttr", kCTFontPaletteColorsAttribute);
    PStr("langSysListAttr", kCTFontLangSysListAttribute);
    PStr("opticalPointSizesAttr", kCTFontOpticalPointSizesAttribute);
    PStr("allowCellularAttr", kCTFontAllowCellularDownloadAttribute);
    printf("weights %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g\n",
        (double)kCTFontWeightUltraLight, (double)kCTFontWeightThin, (double)kCTFontWeightLight,
        (double)kCTFontWeightRegular, (double)kCTFontWeightMedium, (double)kCTFontWeightSemibold,
        (double)kCTFontWeightBold, (double)kCTFontWeightHeavy, (double)kCTFontWeightBlack);
    printf("widths %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g %.17g\n",
        (double)kCTFontWidthUltraCompressed, (double)kCTFontWidthExtraCompressed, (double)kCTFontWidthCompressed,
        (double)kCTFontWidthCondensed, (double)kCTFontWidthSemiCondensed, (double)kCTFontWidthStandard,
        (double)kCTFontWidthSemiExpanded, (double)kCTFontWidthExpanded, (double)kCTFontWidthExtraExpanded,
        (double)kCTFontWidthUltraExpanded);
    fflush(stdout);

    MARK("font");
    CTFontRef font = fontFromFile([NSString stringWithUTF8String:argv[1]], 24);
    printf("font-nonnull=%d\n", font != NULL);
    fflush(stdout);
    if (!font) return 3;
    CFMutableAttributedStringRef mas = attrString(@"Hello", font);
    CTLineRef line = CTLineCreateWithAttributedString(mas);
    CFArrayRef runs = line ? CTLineGetGlyphRuns(line) : NULL;
    CTRunRef run = (runs && CFArrayGetCount(runs) > 0) ? (CTRunRef)CFArrayGetValueAtIndex(runs, 0) : NULL;
    printf("runs=%ld glyphs=%ld\n", runs ? (long)CFArrayGetCount(runs) : -1L, run ? (long)CTRunGetGlyphCount(run) : -1L);
    fflush(stdout);
    if (!run) return 4;

    MARK("bao");
    CGSize adv[8]; CGPoint org[8];
    memset(adv, 0, sizeof(adv)); memset(org, 0xFF, sizeof(org));
    CTRunGetBaseAdvancesAndOrigins(run, CFRangeMake(0, 0), adv, org);
    for (int i = 0; i < 5; i++)
        printf("bao %d adv=%.6g,%.6g org=%.6g,%.6g\n", i, (double)adv[i].width, (double)adv[i].height, (double)org[i].x, (double)org[i].y);
    memset(adv, 0, sizeof(adv)); memset(org, 0xFF, sizeof(org));
    CTRunGetBaseAdvancesAndOrigins(run, CFRangeMake(1, 2), adv, org);
    printf("bao-part adv0=%.6g,%.6g org0=%.6g,%.6g adv1=%.6g org1=%.6g,%.6g\n",
        (double)adv[0].width, (double)adv[0].height, (double)org[0].x, (double)org[0].y,
        (double)adv[1].width, (double)org[1].x, (double)org[1].y);
    memset(adv, 0, sizeof(adv)); memset(org, 0xFF, sizeof(org));
    CTRunGetBaseAdvancesAndOrigins(run, CFRangeMake(2, 0), adv, org);
    printf("bao-from2 adv0=%.6g org0=%.6g,%.6g adv2=%.6g\n", (double)adv[0].width, (double)org[0].x, (double)org[0].y, (double)adv[2].width);
    CTRunGetBaseAdvancesAndOrigins(run, CFRangeMake(0, 0), NULL, NULL);
    printf("bao-null-ok\n"); fflush(stdout);
    CTRunGetBaseAdvancesAndOrigins(NULL, CFRangeMake(0, 0), adv, org);
    printf("bao-nullrun-ok\n"); fflush(stdout);

    MARK("caret");
    __block int n = 0;
    CTLineEnumerateCaretOffsets(line, ^(double off, CFIndex idx, bool lead, bool *stop) {
        (void)stop;
        printf("caret %d off=%.6g idx=%ld lead=%d\n", n, off, (long)idx, (int)lead);
        fflush(stdout);
        n++;
    });
    printf("caret-total=%d\n", n);
    __block int n2 = 0;
    CTLineEnumerateCaretOffsets(line, ^(double off, CFIndex idx, bool lead, bool *stop) {
        printf("caretstop %d off=%.6g idx=%ld lead=%d\n", n2, off, (long)idx, (int)lead);
        fflush(stdout);
        if (n2 == 1) *stop = true;
        n2++;
    });
    printf("caretstop-total=%d\n", n2);

    MARK("framesetter");
    CTTypesetterRef ts = CTTypesetterCreateWithAttributedString(mas);
    CTFramesetterRef fs = CTFramesetterCreateWithTypesetter(ts);
    printf("fs-nonnull=%d getts-same=%d\n", fs != NULL, (fs && CTFramesetterGetTypesetter(fs) == ts) ? 1 : 0);
    printf("fs-nullts=%d\n", CTFramesetterCreateWithTypesetter(NULL) == NULL ? 1 : 0);
    fflush(stdout);
    CGMutablePathRef path = CGPathCreateMutable();
    CGPathAddRect(path, NULL, CGRectMake(0, 0, 180, 50));
    CTFrameRef fr = fs ? CTFramesetterCreateFrame(fs, CFRangeMake(0, 0), path, NULL) : NULL;
    printf("frame-lines=%ld\n", fr ? (long)CFArrayGetCount(CTFrameGetLines(fr)) : -1L);
    fflush(stdout);

    MARK("draw");
    CGContextRef ctx = makeCtx();
    CGContextTranslateCTM(ctx, 10, 30);
    CTRunDraw(run, ctx, CFRangeMake(0, 0));
    long inkFull = inkCount(ctx);
    CGContextRelease(ctx);
    ctx = makeCtx(); CGContextTranslateCTM(ctx, 10, 30);
    CTRunDraw(run, ctx, CFRangeMake(1, 2));
    long inkPart = inkCount(ctx);
    CGContextRelease(ctx);
    ctx = makeCtx(); CGContextTranslateCTM(ctx, 10, 30);
    CTRunDraw(run, ctx, CFRangeMake(2, 0));
    long inkFrom2 = inkCount(ctx);
    CGContextRelease(ctx);
    printf("rundraw inkFull-pos=%d inkPart-pos=%d inkFrom2-pos=%d full-gt-part=%d full-gt-from2=%d\n",
        inkFull > 0, inkPart > 0, inkFrom2 > 0, inkFull > inkPart, inkFull > inkFrom2);
    fflush(stdout);
    CTRunDraw(NULL, makeCtx(), CFRangeMake(0, 0));
    CTRunDraw(run, NULL, CFRangeMake(0, 0));
    printf("rundraw-null-ok\n"); fflush(stdout);
    if (fr) {
        ctx = makeCtx();
        CTFrameDraw(fr, ctx);
        long inkFrame = inkCount(ctx);
        CGContextRelease(ctx);
        printf("framedraw ink-pos=%d\n", inkFrame > 0);
        fflush(stdout);
        CTFrameDraw(NULL, makeCtx());
        CTFrameDraw(fr, NULL);
        printf("framedraw-null-ok\n"); fflush(stdout);
    }
    printf("done\n");
    return 0;
}
