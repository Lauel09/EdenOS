// SPDX-License-Identifier: MPL-2.0
// Host-only shaping check: Apple CGFont supplies the font and the glyph
// mapping, our KTShaping supplies GPOS pair kerning and GSUB substitutions.
// Kern sums at 17 pt must equal the width Apple's CTLine produces for the same
// string, and the GSUB glyph run must equal the glyphs of Apple's CTLine run
// with the same kCTLigatureAttributeName value. F137-gate.sh diffs the output
// against F137-shaping-check.host.txt, which pins the table parsing without a
// guest boot.
// Usage: F137-shaping-check <font.ttf> [font.ttf...]
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#import "KTShaping.h"

static CTFontRef g_ct;
static CGFontRef g_font;

static CTLineRef makeLine(const char *word, int ligMode, int ligValue) {
    CFStringRef s = CFStringCreateWithCString(NULL, word, kCFStringEncodingUTF8);
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCTFontAttributeName, g_ct);
    if (ligMode >= 0) {
        CFNumberRef v = CFNumberCreate(NULL, kCFNumberIntType, &ligValue);
        CFDictionarySetValue(attrs, kCTLigatureAttributeName, v);
        CFRelease(v);
    }
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, s, attrs);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    CFRelease(as);
    CFRelease(attrs);
    CFRelease(s);
    return line;
}

static void printHostGlyphs(const char *tag, const char *word, int ligMode, int ligValue) {
    CTLineRef line = makeLine(word, ligMode, ligValue);
    printf("%s.host:", tag);
    CFArrayRef runs = line ? CTLineGetGlyphRuns(line) : NULL;
    for (CFIndex i = 0; runs && i < CFArrayGetCount(runs); i++) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, i);
        CFIndex gc = CTRunGetGlyphCount(run);
        CGGlyph *g = calloc((size_t)gc, sizeof(CGGlyph));
        CTRunGetGlyphs(run, CFRangeMake(0, 0), g);
        for (CFIndex j = 0; j < gc; j++) printf(" %u", (unsigned)g[j]);
        free(g);
    }
    printf("\n");
    if (line) CFRelease(line);
}

static void checkGSUB(const char *tag, const char *word, int ligMode, int ligValue) {
    CFStringRef s = CFStringCreateWithCString(NULL, word, kCFStringEncodingUTF8);
    CFIndex n = CFStringGetLength(s);
    UniChar *chars = calloc((size_t)n, sizeof(UniChar));
    CGGlyph *glyphs = calloc((size_t)n, sizeof(CGGlyph));
    unsigned *clusters = calloc((size_t)n, sizeof(unsigned));
    CFStringGetCharacters(s, CFRangeMake(0, n), chars);
    printf("%s.ours:", tag);
    if (CTFontGetGlyphsForCharacters(g_ct, chars, glyphs, n)) {
        for (CFIndex i = 0; i < n; i++) clusters[i] = (unsigned)i;
        int level = ligMode < 0 ? 1 : ligValue;
        unsigned m = KTApplyGSUB(g_font, glyphs, clusters, (unsigned)n, level);
        for (unsigned i = 0; i < m; i++) printf(" %u", (unsigned)glyphs[i]);
    }
    printf("\n");
    printHostGlyphs(tag, word, ligMode, ligValue);
    free(chars); free(glyphs); free(clusters);
    CFRelease(s);
}

static void checkKern(const char *word) {
    CFStringRef s = CFStringCreateWithCString(NULL, word, kCFStringEncodingUTF8);
    CFIndex n = CFStringGetLength(s);
    UniChar *chars = calloc((size_t)n, sizeof(UniChar));
    CGGlyph *glyphs = calloc((size_t)n, sizeof(CGGlyph));
    int *advances = calloc((size_t)n, sizeof(int));
    int *adjustments = calloc((size_t)n, sizeof(int));
    CFStringGetCharacters(s, CFRangeMake(0, n), chars);
    if (CTFontGetGlyphsForCharacters(g_ct, chars, glyphs, n)) {
        CGFontGetGlyphAdvances(g_font, glyphs, (unsigned)n, advances);
        KTGetGPOSKerning(g_font, glyphs, (unsigned)n, adjustments);
        long sum = 0;
        for (CFIndex i = 0; i < n; i++) sum += advances[i] + adjustments[i];
        CTLineRef line = makeLine(word, 0, 0);
        double host = line ? CTLineGetTypographicBounds(line, NULL, NULL, NULL) : 0;
        printf("kern %s: ours=%.4f host=%.4f\n", word, sum * 17.0 / CGFontGetUnitsPerEm(g_font), host);
        if (line) CFRelease(line);
    }
    free(chars); free(glyphs); free(advances); free(adjustments);
    CFRelease(s);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <font.ttf> [font.ttf...]\n", argv[0]); return 2; }
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    for (int a = 1; a < argc; a++) {
        NSData *data = [NSData dataWithContentsOfFile:[NSString stringWithUTF8String:argv[a]]];
        CGDataProviderRef provider = CGDataProviderCreateWithCFData((CFDataRef)data);
        g_font = CGFontCreateWithDataProvider(provider);
        if (g_font == NULL) { fprintf(stderr, "cannot load %s\n", argv[a]); return 2; }
        g_ct = CTFontCreateWithGraphicsFont(g_font, 17, NULL, NULL);
        char name[64] = "";
        CFStringRef ps = CTFontCopyPostScriptName(g_ct);
        if (ps) { CFStringGetCString(ps, name, sizeof(name), kCFStringEncodingUTF8); CFRelease(ps); }
        printf("== %s\n", name);
        checkKern("Wol");
        checkKern("AVATAR To. Wol");
        checkKern("Q\u0301V");
        checkKern("V\u0301A");
        checkGSUB("fi-d", "office ffi fi", -1, 0);
        checkGSUB("fi-0", "office ffi fi", 0, 0);
        checkGSUB("fi-1", "office ffi fi", 1, 1);
        checkGSUB("fi-2", "office ffi fi", 1, 2);
        checkGSUB("heart-d", "heart", -1, 0);
        checkGSUB("heart-0", "heart", 0, 0);
        checkGSUB("heart-1", "heart", 1, 1);
        checkGSUB("heart-2", "heart", 1, 2);
        CFRelease(g_ct);
        CGFontRelease(g_font);
        CGDataProviderRelease(provider);
    }
    [pool release];
    return 0;
}
