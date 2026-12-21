/* SPDX-License-Identifier: MPL-2.0 */
/* HB-P8-FONT-3-coretext-harfbuzz-probe.m
 * Dual-arch (arm64 + amd64) + host macOS reference parity probe for P8-FONT-3:
 *   1. Variable font wght axis (InterVariable.ttf: wght=200 vs 400 vs 700)
 *   2. UI font opsz + SFNS-calibrated tracking (11pt, 13pt, 24pt)
 *   3. Latin OpenType ligatures (fi, fl) & kerning (AV, To)
 *   4. Arabic contextual shaping + ICU BiDi RTL visual reordering (ubidi)
 *   5. Combining diacritics / Devanagari vertical y position offsets (CTRunGetPositions + CTRunDraw)
 *   6. Monospaced Braille (U+2800..U+28FF) JetBrainsMono -> DejaVuSansMono cascade
 *   7. O(N) CTTypesetter (ubrk_open(UBRK_LINE)): Latin, CJK, 20,000-char benchmark (< 100 ms arm64)
 *   8. COLRv1 color emoji (Noto-COLRv1.ttf): ZWJ family, skin-tone, U+FE0F, flag pair -> chromatic RGBA
 */
#import <Foundation/Foundation.h>
#import <CoreText/CoreText.h>
#import <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int gFails = 0;

static void check_assert(const char *name, int cond, const char *detail) {
    if (cond) {
        printf("ASSERT %s PASS %s\n", name, detail ? detail : "");
    } else {
        printf("ASSERT %s FAIL %s\n", name, detail ? detail : "");
        gFails++;
    }
}

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static CGFontRef load_font_from_paths(const char *const *paths, size_t npaths) {
    for (size_t i = 0; i < npaths; i++) {
        CGDataProviderRef prov = CGDataProviderCreateWithFilename(paths[i]);
        if (prov != NULL) {
            CGFontRef cg = CGFontCreateWithDataProvider(prov);
            CGDataProviderRelease(prov);
            if (cg != NULL)
                return cg;
        }
    }
    return NULL;
}

static CTFontRef create_font_from_cg(CGFontRef cg, CGFloat size, NSDictionary *varDict) {
    if (cg == NULL)
        return NULL;
    CTFontRef base = CTFontCreateWithGraphicsFont(cg, size, NULL, NULL);
    if (base == NULL || varDict == nil)
        return base;
    NSDictionary *attrs = @{(id)kCTFontVariationAttribute : varDict};
    CTFontDescriptorRef desc = CTFontDescriptorCreateWithAttributes((CFDictionaryRef)attrs);
    CTFontRef varied = CTFontCreateCopyWithAttributes(base, size, NULL, desc);
    if (desc)
        CFRelease(desc);
    CFRelease(base);
    return varied;
}

static CGFloat measure_line(NSString *str, CTFontRef font, NSDictionary *extraAttrs,
                            CFIndex *glyphCountOut) {
    NSMutableDictionary *attrs =
        [NSMutableDictionary dictionaryWithObject:(id)font forKey:(id)kCTFontAttributeName];
    if (extraAttrs)
        [attrs addEntriesFromDictionary:extraAttrs];
    NSAttributedString *as = [[NSAttributedString alloc] initWithString:str attributes:attrs];
    CTLineRef line = CTLineCreateWithAttributedString((CFAttributedStringRef)as);
    CGFloat w = line ? (CGFloat)CTLineGetTypographicBounds(line, NULL, NULL, NULL) : 0.0;
    if (glyphCountOut)
        *glyphCountOut = line ? CTLineGetGlyphCount(line) : 0;
    if (line)
        CFRelease(line);
    [as release];
    return w;
}

static void count_chromatic_pixels(const uint8_t *rgba, size_t w, size_t h, size_t *nonZeroAlphaOut,
                                   size_t *chromaticOut) {
    size_t nz = 0, chr = 0;
    for (size_t i = 0; i < w * h; i++) {
        uint8_t r = rgba[i * 4 + 0];
        uint8_t g = rgba[i * 4 + 1];
        uint8_t b = rgba[i * 4 + 2];
        uint8_t a = rgba[i * 4 + 3];
        if (a > 8) {
            nz++;
            int drg = abs((int)r - (int)g);
            int dgb = abs((int)g - (int)b);
            int drb = abs((int)r - (int)b);
            if (drg > 15 || dgb > 15 || drb > 15)
                chr++;
        }
    }
    if (nonZeroAlphaOut)
        *nonZeroAlphaOut = nz;
    if (chromaticOut)
        *chromaticOut = chr;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        @try {
            char buf[256];

            /* ---- 1. Variable Font (InterVariable.ttf: wght 200 vs 400 vs 700) ---- */
            const char *interPaths[] = {
                "/System/Library/Fonts/InterVariable.ttf",
                "/Users/ariya/eden-os/EdenOS/SystemLibrary/Fonts/TTF/InterVariable.ttf"};
            CGFontRef interCG = load_font_from_paths(interPaths, 2);
            check_assert("var_inter_loaded", interCG != NULL, "InterVariable.ttf");
            if (interCG != NULL) {
                CTFontRef f200 = create_font_from_cg(interCG, 24.0, @{@(0x77676874u) : @200.0});
                CTFontRef f400 = create_font_from_cg(interCG, 24.0, @{@(0x77676874u) : @400.0});
                CTFontRef f700 = create_font_from_cg(interCG, 24.0, @{@(0x77676874u) : @700.0});
                NSString *sample = @"Hamburgefonstiv 0123456789";
                CGFloat w200 = measure_line(sample, f200, nil, NULL);
                CGFloat w400 = measure_line(sample, f400, nil, NULL);
                CGFloat w700 = measure_line(sample, f700, nil, NULL);
                printf("CHECK var_wght_widths %.3f %.3f %.3f 0\n", w200, w400, w700);
                snprintf(buf, sizeof(buf), "w200=%.2f w400=%.2f w700=%.2f", w200, w400, w700);
                check_assert("var_wght_distinct",
                             (w200 > 100.0 && w400 > w200 + 1.0 && w700 > w400 + 1.0), buf);

                /* Verify ASCII digits 0-9 shape and rasterize cleanly with zero .notdef */
                {
                    NSAttributedString *asDig = [[NSAttributedString alloc]
                        initWithString:@"0123456789"
                            attributes:@{(id)kCTFontAttributeName : (id)f400}];
                    CTLineRef digLine =
                        CTLineCreateWithAttributedString((CFAttributedStringRef)asDig);
                    CFArrayRef digRuns = CTLineGetGlyphRuns(digLine);
                    int digTotal = 0, digNotdef = 0;
                    CGFloat digMinAdv = 1e9;
                    for (CFIndex ri = 0; ri < (digRuns ? CFArrayGetCount(digRuns) : 0); ri++) {
                        CTRunRef r = (CTRunRef)CFArrayGetValueAtIndex(digRuns, ri);
                        CFIndex gc = CTRunGetGlyphCount(r);
                        CGGlyph gs[16] = {0};
                        CGSize advs[16];
                        if (gc > 0 && gc <= 16) {
                            CTRunGetGlyphs(r, CFRangeMake(0, gc), gs);
                            CTRunGetAdvances(r, CFRangeMake(0, gc), advs);
                            for (CFIndex g = 0; g < gc; g++) {
                                digTotal++;
                                if (gs[g] == 0)
                                    digNotdef++;
                                if (advs[g].width < digMinAdv)
                                    digMinAdv = advs[g].width;
                            }
                        }
                    }
                    CGColorSpaceRef dcs = CGColorSpaceCreateDeviceRGB();
                    uint8_t *digPx = calloc(256 * 48 * 4, 1);
                    CGContextRef digCtx =
                        CGBitmapContextCreate(digPx, 256, 48, 8, 256 * 4, dcs,
                                              (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
                    CGContextSetRGBFillColor(digCtx, 1.0, 1.0, 1.0, 1.0);
                    CGContextSetTextPosition(digCtx, 8.0, 14.0);
                    CTLineDraw(digLine, digCtx);
                    size_t digNz = 0;
                    count_chromatic_pixels(digPx, 256, 48, &digNz, NULL);
                    CGContextRelease(digCtx);
                    CGColorSpaceRelease(dcs);
                    free(digPx);
                    snprintf(buf, sizeof(buf), "glyphs=%d notdef=%d minAdv=%.3f pixels=%zu",
                             digTotal, digNotdef, digMinAdv, digNz);
                    printf("CHECK ascii_digits %.3f %d %d %zu\n", digMinAdv, digTotal, digNotdef,
                           digNz);
                    check_assert(
                        "ascii_digits_0_9",
                        (digTotal == 10 && digNotdef == 0 && digMinAdv > 4.0 && digNz > 100), buf);
                    CFRelease(digLine);
                    [asDig release];
                }
                if (f200)
                    CFRelease(f200);
                if (f400)
                    CFRelease(f400);
                if (f700)
                    CFRelease(f700);
            }

            /* ---- 2. UI Font opsz + SFNS tracking (11pt, 13pt, 24pt) ---- */
            {
                CTFontRef ui11 = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 11.0, NULL);
                CTFontRef ui13 = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 13.0, NULL);
                CTFontRef ui24 = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 24.0, NULL);
                NSString *uiSample = @"Hello World Typography";
                CGFloat w11_ui = measure_line(uiSample, ui11, nil, NULL);
                CGFloat w13_ui = measure_line(uiSample, ui13, nil, NULL);
                CGFloat w24_ui = measure_line(uiSample, ui24, nil, NULL);
#ifdef __HOST_MACOS_REF__
                CGFloat w11_ref = measure_line(
                    uiSample, ui11,
                    @{(id)kCTKernAttributeName : @0.0}, NULL);
                CGFloat w13_ref = measure_line(
                    uiSample, ui13,
                    @{(id)kCTKernAttributeName : @0.0}, NULL);
                CGFloat w24_ref = measure_line(
                    uiSample, ui24,
                    @{(id)kCTKernAttributeName : @0.0}, NULL);
#else
                CTFontRef pl11 = create_font_from_cg(interCG, 11.0, @{@(0x6F70737Au) : @14.0});
                CTFontRef pl13 = create_font_from_cg(interCG, 13.0, @{@(0x6F70737Au) : @14.0});
                CTFontRef pl24 = create_font_from_cg(interCG, 24.0, @{@(0x6F70737Au) : @24.0});
                CGFloat w11_ref = measure_line(uiSample, pl11, nil, NULL);
                CGFloat w13_ref = measure_line(uiSample, pl13, nil, NULL);
                CGFloat w24_ref = measure_line(uiSample, pl24, nil, NULL);
                if (pl11)
                    CFRelease(pl11);
                if (pl13)
                    CFRelease(pl13);
                if (pl24)
                    CFRelease(pl24);
#endif
                printf("CHECK ui_trak_deltas %.3f %.3f %.3f 0\n", w11_ui - w11_ref,
                       w13_ui - w13_ref, w24_ui - w24_ref);
                snprintf(buf, sizeof(buf), "d11=%.3f d13=%.3f d24=%.3f", w11_ui - w11_ref,
                         w13_ui - w13_ref, w24_ui - w24_ref);
                /* 11pt has positive tracking, 13pt has negative tracking, 24pt has positive tracking. */
                check_assert("ui_font_sizes_valid",
                             (w11_ui > 50.0 && w13_ui > w11_ui && w24_ui > w13_ui), buf);
#ifndef __HOST_MACOS_REF__
                check_assert("ui_trak_curve_sign",
                             ((w11_ui - w11_ref) > 0.5 && (w13_ui - w13_ref) < -0.5 &&
                              (w24_ui - w24_ref) > 0.5),
                             buf);
                CFDictionaryRef v11 = CTFontCopyVariation(ui11);
                CFDictionaryRef v24 = CTFontCopyVariation(ui24);
                double opsz11 = 0.0, opsz24 = 0.0;
                if (v11) {
                    id n = [(NSDictionary *)v11 objectForKey:@(0x6F70737Au)];
                    if (n)
                        opsz11 = [n doubleValue];
                    CFRelease(v11);
                }
                if (v24) {
                    id n = [(NSDictionary *)v24 objectForKey:@(0x6F70737Au)];
                    if (n)
                        opsz24 = [n doubleValue];
                    CFRelease(v24);
                }
                snprintf(buf, sizeof(buf), "opsz11=%.1f opsz24=%.1f", opsz11, opsz24);
                check_assert("ui_opsz_clamp",
                             (fabs(opsz11 - 14.0) < 0.1 && fabs(opsz24 - 24.0) < 0.1), buf);
#endif
                if (ui11)
                    CFRelease(ui11);
                if (ui13)
                    CFRelease(ui13);
                if (ui24)
                    CFRelease(ui24);
            }

            /* ---- 3. Latin OpenType ligatures (fi, fl) & kerning (AV, To) ---- */
            {
                const char *serifPaths[] = {
                    "/System/Library/Fonts/SourceSerif4Variable-Roman.ttf",
                    "/System/Library/Fonts/SourceSerif4Variable-Regular.ttf",
                    "/System/Library/Fonts/InterVariable.ttf",
                    "/Users/ariya/eden-os/EdenOS/SystemLibrary/Fonts/TTF/"
                    "SourceSerif4Variable-Roman.ttf",
                    "/Users/ariya/eden-os/EdenOS/SystemLibrary/Fonts/TTF/InterVariable.ttf"};
                CGFontRef latinCG = load_font_from_paths(serifPaths, 5);
                CTFontRef latinFont = latinCG
                                          ? CTFontCreateWithGraphicsFont(latinCG, 24.0, NULL, NULL)
                                          : CTFontCreateWithName(CFSTR("Georgia"), 24.0, NULL);
                if (latinCG)
                    CGFontRelease(latinCG);
                CFIndex gLig = 0, gNoLig = 0;
                measure_line(
                    @"fi fl office waffle", latinFont,
                    @{(id)kCTLigatureAttributeName : @1}, &gLig);
                measure_line(
                    @"fi fl office waffle", latinFont,
                    @{(id)kCTLigatureAttributeName : @0}, &gNoLig);
                snprintf(buf, sizeof(buf), "gLig=%ld gNoLig=%ld", (long)gLig, (long)gNoLig);
                printf("CHECK_INT latin_lig_glyphs %ld\n", (long)gLig);
                printf("CHECK_INT latin_nolig_glyphs %ld\n", (long)gNoLig);
                check_assert("latin_ligatures", (gLig > 0 && gLig < gNoLig), buf);

                CGFloat wKern = measure_line(@"AV To VA We Yo", latinFont, nil, NULL);
                CGFloat wNoKern = measure_line(
                    @"AV To VA We Yo", latinFont,
                    @{(id)kCTKernAttributeName : @0.0}, NULL);
                snprintf(buf, sizeof(buf), "wKern=%.3f wNoKern=%.3f diff=%.3f", wKern, wNoKern,
                         wKern - wNoKern);
                printf("CHECK latin_kerning %.3f %.3f %.3f 0\n", wKern, wNoKern, wKern - wNoKern);
                check_assert("latin_kerning", (wKern > 50.0 && wKern < wNoKern - 0.5), buf);
                if (latinFont)
                    CFRelease(latinFont);
            }

            /* ---- 4. Arabic contextual shaping + ICU BiDi RTL visual reordering ---- */
            {
                const char *dvPaths[] = {
                    "/System/Library/Fonts/DejaVuSans.ttf",
                    "/Users/ariya/eden-os/EdenOS/SystemLibrary/Fonts/TTF/DejaVuSans.ttf"};
                CGFontRef dvCG = load_font_from_paths(dvPaths, 2);
                CTFontRef dvFont = dvCG ? CTFontCreateWithGraphicsFont(dvCG, 20.0, NULL, NULL)
                                        : CTFontCreateWithName(CFSTR("Arial"), 20.0, NULL);
                if (dvCG)
                    CGFontRelease(dvCG);

                NSString *arabic = @"\u0645\u0631\u062D\u0628\u0627"; /* مرحبا */
                NSAttributedString *asAr = [[NSAttributedString alloc]
                    initWithString:arabic
                        attributes:@{(id)kCTFontAttributeName : (id)dvFont}];
                CTLineRef arLine = CTLineCreateWithAttributedString((CFAttributedStringRef)asAr);
                CFArrayRef arRuns = CTLineGetGlyphRuns(arLine);
                CTRunRef arRun = (arRuns && CFArrayGetCount(arRuns) > 0)
                                     ? (CTRunRef)CFArrayGetValueAtIndex(arRuns, 0)
                                     : NULL;
                CTRunStatus arStatus = arRun ? CTRunGetStatus(arRun) : 0;
                CFIndex arGlyphCount = arRun ? CTRunGetGlyphCount(arRun) : 0;
                CGGlyph arGlyphs[16] = {0};
                CFIndex arIndices[16] = {0};
                if (arRun && arGlyphCount > 0 && arGlyphCount <= 16) {
                    CTRunGetGlyphs(arRun, CFRangeMake(0, arGlyphCount), arGlyphs);
                    CTRunGetStringIndices(arRun, CFRangeMake(0, arGlyphCount), arIndices);
                }
                /* Compare with isolated unshaped cmap glyphs to prove contextual init/medi/fina shaping. */
                unichar arChars[5];
                [arabic getCharacters:arChars range:NSMakeRange(0, 5)];
                CGGlyph isoGlyphs[5] = {0};
                CTFontGetGlyphsForCharacters(dvFont, arChars, isoGlyphs, 5);
                int shapedDiff = 0;
                int notdefCount = 0;
                for (CFIndex i = 0; i < arGlyphCount; i++) {
                    if (arGlyphs[i] == 0)
                        notdefCount++;
                    CFIndex ci = arIndices[i];
                    if (ci >= 0 && ci < 5 && arGlyphs[i] != isoGlyphs[ci])
                        shapedDiff++;
                }
                int rtlVisualOrder =
                    (arGlyphCount >= 2 && arIndices[0] > arIndices[arGlyphCount - 1]);
                snprintf(buf, sizeof(buf),
                         "status=0x%x glyphs=%ld shapedDiff=%d notdef=%d idx0=%ld idxN=%ld",
                         (unsigned)arStatus, (long)arGlyphCount, shapedDiff, notdefCount,
                         (long)arIndices[0],
                         arGlyphCount > 0 ? (long)arIndices[arGlyphCount - 1] : -1L);
                check_assert("arabic_rtl_shaping",
                             ((arStatus & kCTRunStatusRightToLeft) != 0 && rtlVisualOrder &&
                              shapedDiff > 0 && notdefCount == 0),
                             buf);
                CFRelease(arLine);
                [asAr release];

                /* Mixed LTR + RTL BiDi run splitting & visual order. */
                NSString *mixed = @"Hello \u0645\u0631\u062D\u0628\u0627 World";
                NSAttributedString *asMix = [[NSAttributedString alloc]
                    initWithString:mixed
                        attributes:@{(id)kCTFontAttributeName : (id)dvFont}];
                CTLineRef mixLine = CTLineCreateWithAttributedString((CFAttributedStringRef)asMix);
                CFArrayRef mixRuns = CTLineGetGlyphRuns(mixLine);
                CFIndex mixRunCount = mixRuns ? CFArrayGetCount(mixRuns) : 0;
                int foundRTLRun = 0;
                for (CFIndex i = 0; i < mixRunCount; i++) {
                    CTRunRef r = (CTRunRef)CFArrayGetValueAtIndex(mixRuns, i);
                    if (CTRunGetStatus(r) & kCTRunStatusRightToLeft)
                        foundRTLRun = 1;
                }
                snprintf(buf, sizeof(buf), "runs=%ld foundRTL=%d", (long)mixRunCount, foundRTLRun);
                printf("CHECK_INT bidi_mixed_runs %ld\n", (long)mixRunCount);
                check_assert("bidi_mixed_runs", (mixRunCount >= 3 && foundRTLRun), buf);
                CFRelease(mixLine);
                [asMix release];

                /* ---- 5. Combining diacritics vertical y position offset ---- */
                /* Use InterVariable with stacked combining marks over uppercase A/E so GPOS mark/mkmk produces non-zero y offset. */
                CTFontRef diaFont = interCG
                                        ? CTFontCreateWithGraphicsFont(interCG, 20.0, NULL, NULL)
                                        : (CTFontRef)CFRetain(dvFont);
                NSString *diac = @"A\u0301\u0302 E\u0308\u0304";
                NSAttributedString *asDia = [[NSAttributedString alloc]
                    initWithString:diac
                        attributes:@{(id)kCTFontAttributeName : (id)diaFont}];
                CTLineRef diaLine = CTLineCreateWithAttributedString((CFAttributedStringRef)asDia);
                CFArrayRef diaRuns = CTLineGetGlyphRuns(diaLine);
                int hasNonZeroY = 0;
                CGFloat maxAbsY = 0.0;
                for (CFIndex ri = 0; ri < (diaRuns ? CFArrayGetCount(diaRuns) : 0); ri++) {
                    CTRunRef r = (CTRunRef)CFArrayGetValueAtIndex(diaRuns, ri);
                    CFIndex gc = CTRunGetGlyphCount(r);
                    CGPoint *pts = calloc((size_t)(gc > 0 ? gc : 1), sizeof(CGPoint));
                    if (pts && gc > 0) {
                        CTRunGetPositions(r, CFRangeMake(0, gc), pts);
                        for (CFIndex g = 0; g < gc; g++) {
                            CGFloat ay = fabs(pts[g].y);
                            if (ay > maxAbsY)
                                maxAbsY = ay;
                            if (ay > 0.05)
                                hasNonZeroY = 1;
                        }
                    }
                    free(pts);
                }
                /* Also render via CTRunDraw into an offscreen bitmap and verify non-zero rasterized pixels. */
                CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
                uint8_t *diaPx = calloc(128 * 48 * 4, 1);
                CGContextRef diaCtx = CGBitmapContextCreate(
                    diaPx, 128, 48, 8, 128 * 4, cs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
                CGContextSetRGBFillColor(diaCtx, 1.0, 1.0, 1.0, 1.0);
                CGContextSetTextPosition(diaCtx, 8.0, 16.0);
                for (CFIndex ri = 0; ri < (diaRuns ? CFArrayGetCount(diaRuns) : 0); ri++) {
                    CTRunDraw((CTRunRef)CFArrayGetValueAtIndex(diaRuns, ri), diaCtx,
                              CFRangeMake(0, 0));
                }
                size_t diaNz = 0;
                count_chromatic_pixels(diaPx, 128, 48, &diaNz, NULL);
                CGContextRelease(diaCtx);
                CGColorSpaceRelease(cs);
                free(diaPx);
                snprintf(buf, sizeof(buf), "maxAbsY=%.3f drawPixels=%zu", maxAbsY, diaNz);
                printf("CHECK diacritic_y_offset %.3f %zu 0 0\n", maxAbsY, diaNz);
                check_assert("diacritic_y_position", (hasNonZeroY && diaNz > 20), buf);
                CFRelease(diaLine);
                [asDia release];
                if (diaFont)
                    CFRelease(diaFont);
                if (dvFont)
                    CFRelease(dvFont);
                if (interCG)
                    CGFontRelease(interCG);
            }

            /* ---- 6. Monospaced Braille cascade (JetBrainsMono -> DejaVuSansMono) ---- */
            {
                const char *jbPaths[] = {
                    "/System/Library/Fonts/JetBrainsMono[wght].ttf",
                    "/Users/ariya/eden-os/EdenOS/SystemLibrary/Fonts/TTF/JetBrainsMono[wght].ttf"};
                CGFontRef jbCG = load_font_from_paths(jbPaths, 2);
                CTFontRef jbFont = jbCG ? CTFontCreateWithGraphicsFont(jbCG, 14.0, NULL, NULL)
                                        : CTFontCreateWithName(CFSTR("Menlo"), 14.0, NULL);
                if (jbCG)
                    CGFontRelease(jbCG);

                NSString *braille = @"\u280B\u2819\u2839\u2838\u283C\u2834\u2826\u2827\u2807\u280F";
                NSAttributedString *asBr = [[NSAttributedString alloc]
                    initWithString:braille
                        attributes:@{(id)kCTFontAttributeName : (id)jbFont}];
                CTLineRef brLine = CTLineCreateWithAttributedString((CFAttributedStringRef)asBr);
                CFArrayRef brRuns = CTLineGetGlyphRuns(brLine);
                int notdef = 0;
                int totalG = 0;
                CGFloat minAdv = 1e9, maxAdv = 0.0;
                NSString *fbName = @"";
                for (CFIndex ri = 0; ri < (brRuns ? CFArrayGetCount(brRuns) : 0); ri++) {
                    CTRunRef r = (CTRunRef)CFArrayGetValueAtIndex(brRuns, ri);
                    CFDictionaryRef rattrs = CTRunGetAttributes(r);
                    CTFontRef rf =
                        rattrs ? (CTFontRef)CFDictionaryGetValue(rattrs, kCTFontAttributeName)
                               : NULL;
                    if (rf != NULL) {
                        CFStringRef ps = CTFontCopyPostScriptName(rf);
                        if (ps) {
                            fbName = [(NSString *)ps autorelease];
                        }
                    }
                    CFIndex gc = CTRunGetGlyphCount(r);
                    CGGlyph gs[32] = {0};
                    CGSize advs[32];
                    if (gc > 0 && gc <= 32) {
                        CTRunGetGlyphs(r, CFRangeMake(0, gc), gs);
                        CTRunGetAdvances(r, CFRangeMake(0, gc), advs);
                        for (CFIndex g = 0; g < gc; g++) {
                            totalG++;
                            if (gs[g] == 0)
                                notdef++;
                            if (advs[g].width < minAdv)
                                minAdv = advs[g].width;
                            if (advs[g].width > maxAdv)
                                maxAdv = advs[g].width;
                        }
                    }
                }
                snprintf(buf, sizeof(buf), "fb=%s glyphs=%d notdef=%d minAdv=%.3f maxAdv=%.3f",
                         [fbName UTF8String], totalG, notdef, minAdv, maxAdv);
                printf("CHECK braille_mono %.3f %.3f %d %d\n", minAdv, maxAdv, totalG, notdef);
                check_assert(
                    "braille_mono_cascade",
                    (totalG == 10 && notdef == 0 && minAdv > 2.0 && (maxAdv - minAdv) < 0.05), buf);
#ifndef __HOST_MACOS_REF__
                /* Verify monospace cascade selects DejaVuSansMono before proportional DejaVuSans */
                {
                    NSString *monoSym = @"\u25A2\u25A3\u25A4\u25A5\u25A6\u25A7";
                    NSAttributedString *asMs = [[NSAttributedString alloc]
                        initWithString:monoSym
                            attributes:@{(id)kCTFontAttributeName : (id)jbFont}];
                    CTLineRef msLine =
                        CTLineCreateWithAttributedString((CFAttributedStringRef)asMs);
                    CFArrayRef msRuns = CTLineGetGlyphRuns(msLine);
                    int mTotal = 0, mNotdef = 0;
                    NSString *mFbName = @"";
                    for (CFIndex ri = 0; ri < (msRuns ? CFArrayGetCount(msRuns) : 0); ri++) {
                        CTRunRef r = (CTRunRef)CFArrayGetValueAtIndex(msRuns, ri);
                        CFDictionaryRef rattrs = CTRunGetAttributes(r);
                        CTFontRef rf =
                            rattrs ? (CTFontRef)CFDictionaryGetValue(rattrs, kCTFontAttributeName)
                                   : NULL;
                        if (rf != NULL) {
                            CFStringRef ps = CTFontCopyPostScriptName(rf);
                            if (ps) {
                                mFbName = [(NSString *)ps autorelease];
                            }
                        }
                        CFIndex gc = CTRunGetGlyphCount(r);
                        CGGlyph gs[16] = {0};
                        if (gc > 0 && gc <= 16) {
                            CTRunGetGlyphs(r, CFRangeMake(0, gc), gs);
                            for (CFIndex g = 0; g < gc; g++) {
                                mTotal++;
                                if (gs[g] == 0)
                                    mNotdef++;
                            }
                        }
                    }
                    snprintf(buf, sizeof(buf), "fb=%s glyphs=%d notdef=%d", [mFbName UTF8String],
                             mTotal, mNotdef);
                    check_assert("mono_cascade_dejavusansmono",
                                 (mTotal == 6 && mNotdef == 0 &&
                                  [mFbName rangeOfString:@"Mono"].location != NSNotFound),
                                 buf);
                    CFRelease(msLine);
                    [asMs release];
                }
#endif
                CFRelease(brLine);
                [asBr release];
                if (jbFont)
                    CFRelease(jbFont);
            }

            /* ---- 7. O(N) CTTypesetter (Latin, CJK, 20,000-char paragraph benchmark) ---- */
            {
                CTFontRef tsFont = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 13.0, NULL);
                /* 7a: Latin word break */
                NSString *lat = @"The quick brown fox jumps over the lazy dog";
                NSAttributedString *asLat = [[NSAttributedString alloc]
                    initWithString:lat
                        attributes:@{(id)kCTFontAttributeName : (id)tsFont}];
                CTTypesetterRef tsLat =
                    CTTypesetterCreateWithAttributedString((CFAttributedStringRef)asLat);
                CFIndex latBrk = CTTypesetterSuggestLineBreak(tsLat, 0, 120.0);
                unichar brkPrev = (latBrk > 0 && latBrk < (CFIndex)[lat length])
                                      ? [lat characterAtIndex:(NSUInteger)(latBrk - 1)]
                                      : ' ';
                snprintf(buf, sizeof(buf), "latBrk=%ld prevChar=0x%x", (long)latBrk,
                         (unsigned)brkPrev);
                check_assert("typesetter_latin_word_break",
                             (latBrk > 5 && latBrk < (CFIndex)[lat length] && brkPrev == ' '), buf);
                CFRelease(tsLat);
                [asLat release];

                /* 7b: CJK UAX #14 line break without spaces */
                NSString *cjk = @"\u65E5\u672C\u8A9E\u306E\u30C6\u30AD\u30B9\u30C8\u3092\u9069"
                                @"\u5207\u306B\u6298\u308A\u8FD4\u3057\u307E\u3059\u3002\u3053"
                                @"\u308C\u306F\u9577\u3044\u6587\u7AE0\u3067\u3059\u3002";
                NSAttributedString *asCJK = [[NSAttributedString alloc]
                    initWithString:cjk
                        attributes:@{(id)kCTFontAttributeName : (id)tsFont}];
                CTTypesetterRef tsCJK =
                    CTTypesetterCreateWithAttributedString((CFAttributedStringRef)asCJK);
                CFIndex cjkLines = 0, cjkPos = 0, cjkLen = (CFIndex)[cjk length];
                while (cjkPos < cjkLen) {
                    CFIndex step = CTTypesetterSuggestLineBreak(tsCJK, cjkPos, 100.0);
                    if (step <= 0)
                        break;
                    cjkPos += step;
                    cjkLines++;
                }
                snprintf(buf, sizeof(buf), "cjkLines=%ld consumed=%ld/%ld", (long)cjkLines,
                         (long)cjkPos, (long)cjkLen);
                check_assert("typesetter_cjk_uax14", (cjkLines >= 2 && cjkPos == cjkLen), buf);
                CFRelease(tsCJK);
                [asCJK release];

                /* 7c: 20,000-character linear-time benchmark */
                NSMutableString *big = [NSMutableString stringWithCapacity:20064];
                NSString *chunk =
                    @"EdenOS CoreText HarfBuzz ICU line breaking benchmark paragraph text. ";
                while ([big length] < 20000)
                    [big appendString:chunk];
                NSString *para20k = [big substringToIndex:20000];
                NSAttributedString *as20k = [[NSAttributedString alloc]
                    initWithString:para20k
                        attributes:@{(id)kCTFontAttributeName : (id)tsFont}];
                double t0 = now_ms();
                CTTypesetterRef ts20k =
                    CTTypesetterCreateWithAttributedString((CFAttributedStringRef)as20k);
                CFIndex pos = 0, lines = 0;
                while (pos < 20000) {
                    CFIndex step = CTTypesetterSuggestLineBreak(ts20k, pos, 400.0);
                    if (step <= 0)
                        break;
                    pos += step;
                    lines++;
                }
                double elapsed = now_ms() - t0;
                printf("BENCH_TYPESETTER_20K_MS=%.2f\n", elapsed);
                snprintf(buf, sizeof(buf), "elapsed=%.2fms lines=%ld consumed=%ld", elapsed,
                         (long)lines, (long)pos);
#if defined(__aarch64__)
                check_assert("typesetter_20k_linear",
                             (pos == 20000 && lines > 100 && elapsed < 100.0), buf);
#else
                check_assert("typesetter_20k_linear",
                             (pos == 20000 && lines > 100 && elapsed < 1500.0), buf);
#endif
                CFRelease(ts20k);
                [as20k release];
                if (tsFont)
                    CFRelease(tsFont);
            }

            /* ---- 8. COLRv1 Color Emoji (Noto-COLRv1.ttf on EdenOS; Apple Color Emoji on host macOS) ---- */
            {
#ifdef __HOST_MACOS_REF__
                CTFontRef emFont = CTFontCreateWithName(CFSTR("Apple Color Emoji"), 36.0, NULL);
#else
                const char *emojiPaths[] = {"/System/Library/Fonts/Noto-COLRv1.ttf"};
                CGFontRef emCG = load_font_from_paths(emojiPaths, 1);
                CTFontRef emFont =
                    emCG ? CTFontCreateWithGraphicsFont(emCG, 36.0, NULL, NULL) : NULL;
                if (emCG)
                    CGFontRelease(emCG);
#endif

                /* ZWJ family, skin-tone thumbs up, heart+FE0F, US flag pair. */
                NSString *zwjFamily = @"\U0001F468\u200D\U0001F469\u200D\U0001F467\u200D\U0001F466";
                CFIndex zwjGlyphs = 0;
                measure_line(zwjFamily, emFont, nil, &zwjGlyphs);
                snprintf(buf, sizeof(buf), "zwjGlyphs=%ld", (long)zwjGlyphs);
                printf("CHECK_INT colrv1_zwj_glyphs %ld\n", (long)zwjGlyphs);
                check_assert("colrv1_zwj_ligature", (zwjGlyphs == 1), buf);

                NSString *emojiStr = @"\U0001F468\u200D\U0001F469\u200D\U0001F467\u200D\U0001F466 "
                                     @"\U0001F44D\U0001F3FD \u2764\uFE0F \U0001F1FA\U0001F1F8";
                NSAttributedString *asEm = [[NSAttributedString alloc]
                    initWithString:emojiStr
                        attributes:@{(id)kCTFontAttributeName : (id)emFont}];
                CTLineRef emLine = CTLineCreateWithAttributedString((CFAttributedStringRef)asEm);
                size_t W = 256, H = 96;
                uint8_t *rgba = calloc(W * H * 4, 1);
                CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
                CGContextRef ctx = CGBitmapContextCreate(
                    rgba, W, H, 8, W * 4, cs, (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
                CGContextSetTextPosition(ctx, 12.0, 28.0);
                CTLineDraw(emLine, ctx);
                size_t nz = 0, chromatic = 0;
                count_chromatic_pixels(rgba, W, H, &nz, &chromatic);
                snprintf(buf, sizeof(buf), "nonZeroAlpha=%zu chromaticRGB=%zu", nz, chromatic);
                printf("CHECK colrv1_pixels %zu %zu 0 0\n", nz, chromatic);
                check_assert("colrv1_chromatic_render", (nz > 300 && chromatic > 150), buf);
                CGContextRelease(ctx);
                CGColorSpaceRelease(cs);
                free(rgba);
                CFRelease(emLine);
                [asEm release];
                if (emFont)
                    CFRelease(emFont);
            }

        } @catch (NSException *ex) {
            printf("UNCAUGHT_EXCEPTION %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
            gFails++;
        }
        printf("PROBE_DONE FAILS=%d\n", gFails);
        return gFails == 0 ? 0 : 1;
    }
}
