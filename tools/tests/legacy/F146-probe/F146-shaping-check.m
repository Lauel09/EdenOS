// SPDX-License-Identifier: MPL-2.0
// Host-only shaping check: Apple CGFont supplies the font and the character
// mapping, our KTShaping supplies GSUB substitutions and GPOS positioning.
// The glyph run, the pen (base) advances and the glyph origins must equal the
// ones of Apple's CTLine for the same string: glyph ids, base advances from
// CTRunGetBaseAdvancesAndOrigins, positions from CTRunGetPositions. The gate
// diffs the output against F146-shaping-check.host.txt.
// Font Awesome is not compared: it has no GPOS, and its combining marks all
// map to one glyph, so the host's pre-shaping composition there is not a
// shaping result (the full probe golden covers FA in the guest).
// Usage: F146-shaping-check <font.ttf> [font.ttf...]
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#import "KTShaping.h"

static CTFontRef g_ct;
static CGFontRef g_font;
static double g_scale;

static CTLineRef makeLineKern(const char *word, int kernValue) {
    CFStringRef s = CFStringCreateWithCString(NULL, word, kCFStringEncodingUTF8);
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCTFontAttributeName, g_ct);
    if (kernValue >= 0) {
        CFNumberRef v = CFNumberCreate(NULL, kCFNumberIntType, &kernValue);
        CFDictionarySetValue(attrs, kCTKernAttributeName, v);
        CFRelease(v);
    }
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, s, attrs);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    CFRelease(as);
    CFRelease(attrs);
    CFRelease(s);
    return line;
}

static CTLineRef makeLine(const char *word) {
    return makeLineKern(word, -1);
}

static void checkShapeKern(const char *tag, const char *word, int kernValue) {
    CFStringRef s = CFStringCreateWithCString(NULL, word, kCFStringEncodingUTF8);
    CFIndex n = CFStringGetLength(s);
    UniChar *chars = calloc((size_t)n, sizeof(UniChar));
    CGGlyph *glyphs = calloc((size_t)n, sizeof(CGGlyph));
    unsigned *clusters = calloc((size_t)n, sizeof(unsigned));
    int *hmtx = calloc((size_t)n, sizeof(int));
    CFStringGetCharacters(s, CFRangeMake(0, n), chars);
    unsigned m = 0;
    if (CTFontGetGlyphsForCharacters(g_ct, chars, glyphs, n)) {
        for (CFIndex i = 0; i < n; i++) clusters[i] = (unsigned)i;
        m = KTApplyGSUB(g_font, glyphs, clusters, (unsigned)n, 1);
    }
    KTGPOSAdjustment *adj = calloc(m ? m : 1, sizeof(KTGPOSAdjustment));
    KTGetGPOSAdjustmentsWithKern(g_font, glyphs, m, adj, kernValue != 0);
    CGFontGetGlyphAdvances(g_font, glyphs, m, hmtx);

    CTLineRef line = makeLineKern(word, kernValue);
    CGGlyph *hg = NULL;
    CGPoint *hpos = NULL;
    CGSize *hbadv = NULL;
    CGPoint *hori = NULL;
    CFIndex hc = 0;
    if (line) {
        CFArrayRef runs = CTLineGetGlyphRuns(line);
        if (runs && CFArrayGetCount(runs) > 0) {
            CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, 0);
            hc = CTRunGetGlyphCount(run);
            hg = calloc((size_t)hc, sizeof(CGGlyph));
            hpos = calloc((size_t)hc, sizeof(CGPoint));
            hbadv = calloc((size_t)hc, sizeof(CGSize));
            hori = calloc((size_t)hc, sizeof(CGPoint));
            CTRunGetGlyphs(run, CFRangeMake(0, 0), hg);
            CTRunGetPositions(run, CFRangeMake(0, 0), hpos);
            CTRunGetBaseAdvancesAndOrigins(run, CFRangeMake(0, 0), hbadv, hori);
        }
    }
    int glyphsOK = ((CFIndex)m == hc);
    double dx = 0, dy = 0, dadv = 0;
    int *ourPen = calloc(m ? m : 1, sizeof(int));
    for (unsigned i = 0; i < m; i++) ourPen[i] = hmtx[i] + adj[i].xAdvance;
    for (CFIndex i = 0; glyphsOK && i < hc; i++) {
        if (hg[i] != glyphs[i]) glyphsOK = 0;
        double pen = 0;
        for (CFIndex k = 0; k < i; k++) pen += ourPen[k] * g_scale;
        double ox = pen + adj[i].xPlacement * g_scale;
        double oy = adj[i].yPlacement * g_scale;
        double d = fabs(ox - hpos[i].x); if (d > dx) dx = d;
        d = fabs(oy - hpos[i].y); if (d > dy) dy = d;
        d = fabs(ourPen[i] * g_scale - hbadv[i].width); if (d > dadv) dadv = d;
    }
    printf("shape %-14s: n=%u/%ld glyphs=%s dx=%.4f dy=%.4f dadv=%.4f\n", tag, m, (long)hc,
           glyphsOK ? "ok" : "DIFF", dx, dy, dadv);
    free(chars); free(glyphs); free(clusters); free(hmtx); free(adj); free(ourPen);
    free(hg); free(hpos); free(hbadv); free(hori);
    if (line) CFRelease(line);
    CFRelease(s);
}

static void checkShape(const char *tag, const char *word) {
    checkShapeKern(tag, word, -1);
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
        g_scale = 17.0 / CGFontGetUnitsPerEm(g_font);
        char name[64] = "";
        CFStringRef ps = CTFontCopyPostScriptName(g_ct);
        if (ps) { CFStringGetCString(ps, name, sizeof(name), kCFStringEncodingUTF8); CFRelease(ps); }
        printf("== %s\n", name);
        checkShape("kern", "Wol");
        checkShape("kern-mix", "AVATAR To. Wol");
        checkShape("mark-QV", "Q\u0301V");
        checkShape("mark-VA", "V\u0301A");
        checkShape("cc-Aacute", "A\u0301");
        checkShape("cc-Agrave", "A\u0300");
        checkShape("cc-odier", "o\u0308");
        checkShape("cc-ntilde", "n\u0303");
        checkShape("cc-ring", "A\u030A");
        checkShape("mk2-A", "A\u0301\u0302");
        checkShape("mk2-Q", "Q\u0301\u0308");
        checkShape("mk2-Qr", "Q\u0308\u0301");
        checkShape("mk2-e", "e\u0301\u0308");
        checkShape("nomark", "x\u0301");
        checkShape("nomark-Q", "Q\u0301");
        checkShape("liga", "office ffi fi");
    checkShape("lig-mark", "fi\u0301");
    checkShape("lig-mark2", "ffi\u0308");
    checkShape("lig-mark3", "Wol fi\u0301");
        CFRelease(g_ct);
        CGFontRelease(g_font);
        CGDataProviderRelease(provider);
    }
    [pool release];
    return 0;
}
