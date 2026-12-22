// SPDX-License-Identifier: MPL-2.0
// F90 host/guest differential probe for CoreText breadth 7: justification
// distribution (spaces, tabs, squish), ruby inter-character widths, OT->AAT
// feature derivation, Hebrew bidi runs, frame visible string, font-for-string
// cascade contract, ligature caret positions, glyph variants.
// Usage: F90-ctprobe <inter.ttf> <c059.ttf> <mono.ttf> <inter.ttc> <hebrew.ttf> <avestan.ttf>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include <signal.h>
#include <unistd.h>
#include <dlfcn.h>
#include <dirent.h>

static const char *g_marker = "start";
#define MARK(name) (g_marker = (name))
static void watchdog(int sig) {
    (void)sig;
    char buf[128];
    int n = snprintf(buf, sizeof(buf), "WATCHDOG %s\n", g_marker);
    if (n > 0) write(2, buf, (size_t)n);
    _exit(99);
}
static void P(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); printf("\n"); fflush(stdout);
}

// APIs exported by CoreText.tbd but not declared in the SDK headers.
typedef bool (*HasFn)(CTFontRef, uint32_t, uint32_t);
typedef bool (*RTLFn)(CTLineRef);
typedef CFDictionaryRef (*VarFn)(CTFontRef, CGGlyph);
typedef CFStringRef (*FrameVisFn)(CTFrameRef);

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
static CTLineRef lineFor(NSString *s, CTFontRef font) {
    CFMutableAttributedStringRef mas = attrString(s, font);
    if (mas == NULL) return NULL;
    CTLineRef line = CTLineCreateWithAttributedString(mas);
    CFRelease(mas);
    return line;
}
static void collectAdvs(CTLineRef line, double *out, CFIndex maxOut, CFIndex *nOut) {
    CFArrayRef runs = line ? CTLineGetGlyphRuns(line) : NULL;
    CFIndex total = 0;
    for (CFIndex r = 0; runs && r < CFArrayGetCount(runs); r++) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, r);
        CFIndex n = (CFIndex)CTRunGetGlyphCount(run);
        CGSize *adv = calloc(n ? n : 1, sizeof(CGSize));
        CTRunGetAdvances(run, CFRangeMake(0, 0), adv);
        for (CFIndex i = 0; i < n && total < maxOut; i++) out[total++] = adv[i].width;
        free(adv);
    }
    *nOut = total;
}

/* ---- justification ---- */
static void justifyCase(const char *tag, NSString *s, CTFontRef font, double delta, double factor) {
    CTLineRef line = lineFor(s, font);
    double nat = line ? (double)CTLineGetTypographicBounds(line, NULL, NULL, NULL) : 0;
    double target = factor >= 1.0 ? nat + delta : nat + factor * delta;
    CTLineRef j = CTLineCreateJustifiedLine(line, (CGFloat)factor, target);
    double advs[64]; CFIndex n = 0;
    if (j) collectAdvs(j, advs, 64, &n);
    printf("%s nat=%.6g jw=", tag, nat);
    if (j) printf("%.6g", (double)CTLineGetTypographicBounds(j, NULL, NULL, NULL));
    else printf("(null)");
    printf(" adv=");
    for (CFIndex i = 0; i < n; i++) printf("%.6g%s", advs[i], i + 1 < n ? "," : "");
    printf("\n"); fflush(stdout);
    if (j) CFRelease(j);
    if (line) CFRelease(line);
}
static void PJustify(CTFontRef inter, CTFontRef c059) {
    MARK("justify");
    struct { const char *tag; const char *utf8; double delta; } cases[] = {
        {"ju-spaceless60", "abcdef", 60}, {"ju-spaceless-10", "abcdef", -10},
        {"ju-spaceless5", "abcdef", 5}, {"ju-abcd1", "ab cd", 1},
        {"ju-abcd3", "ab cd", 3}, {"ju-abcd7", "ab cd", 7},
        {"ju-abcd14", "ab cd", 14}, {"ju-abcd60", "ab cd", 60},
        {"ju-abcd180", "ab cd", 180}, {"ju-abcd-1", "ab cd", -1},
        {"ju-abcd-3", "ab cd", -3}, {"ju-abcd-10", "ab cd", -10},
        {"ju-abcd-20", "ab cd", -20}, {"ju-a1b60", "a b", 60},
        {"ju-a1b-5", "a b", -5}, {"ju-a2b1", "a  b", 1},
        {"ju-a2b14", "a  b", 14}, {"ju-a2b18", "a  b", 18},
        {"ju-a2b19", "a  b", 19}, {"ju-a2b20", "a  b", 20},
        {"ju-a2b60", "a  b", 60}, {"ju-a2b180", "a  b", 180},
        {"ju-a2b-2", "a  b", -2}, {"ju-a2neg3", "a  b", -3},
        {"ju-a3b60", "a   b", 60}, {"ju-a3b28", "a   b", 28},
        {"ju-a4b60", "a    b", 60}, {"ju-a5b60", "a     b", 60},
        {"ju-words60", "ab cd ef", 60}, {"ju-words7", "ab cd ef", 7},
        {"ju-words14", "ab cd ef", 14}, {"ju-leadsp", " ab", 60},
        {"ju-lead2sp", "  ab", 60}, {"ju-trailsp", "ab ", 60},
        {"ju-trail2sp", "ab  ", 60}, {"ju-allsp", "  ", 60},
        {"ju-single", "a", 60}, {"ju-empty", "", 60},
        {"ju-abc90", "a b c d e", 90}, {"ju-tab1", "ab\tcd", 60},
        {"ju-tab2", "ab\tc", 60}, {"ju-tab3", "a\tbc", 60},
        {"ju-tab4", "ab\tcd ef", 60}, {"ju-neg31", "ab cd", -31},
        {"ju-neg32", "ab cd", -32},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
        justifyCase(cases[i].tag, [NSString stringWithUTF8String:cases[i].utf8], inter, cases[i].delta, 1.0);
    justifyCase("ju-factor-half", @"ab cd", inter, 120, 0.5);
    justifyCase("ju-factor0", @"ab cd", inter, 120, 0.0);
    justifyCase("ju-c059-7", @"ab cd", c059, 7, 1.0);
    justifyCase("ju-c059-60", @"ab cd", c059, 60, 1.0);
    justifyCase("ju-c059-a2b", @"a  b", c059, 60, 1.0);
    justifyCase("ju-c059-neg", @"ab cd", c059, -10, 1.0);
}

/* ---- ruby inter-character ---- */
static CGFloat rubyLineWidth(NSString *base, CTFontRef font, CFRange range, CTRubyAnnotationRef ruby) {
    CFMutableAttributedStringRef mas = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(mas, CFRangeMake(0, 0), (CFStringRef)base);
    CFAttributedStringSetAttribute(mas, CFRangeMake(0, [base length]), kCTFontAttributeName, font);
    if (ruby) CFAttributedStringSetAttribute(mas, range, kCTRubyAnnotationAttributeName, ruby);
    CTLineRef line = CTLineCreateWithAttributedString(mas);
    CFRelease(mas);
    if (!line) return -1;
    CGFloat w = CTLineGetTypographicBounds(line, NULL, NULL, NULL);
    CFRelease(line);
    return w;
}
static void PRuby(CTFontRef inter, CTFontRef c059, CTFontRef mono) {
    MARK("ruby");
    struct { CTFontRef font; const char *tag; } fonts[] = {{inter, "inter"}, {c059, "c059"}, {mono, "mono"}};
    double facs[] = {1.0, 0.5, 0.34};
    for (unsigned fi = 0; fi < 3; fi++) {
        CTFontRef font = fonts[fi].font;
        if (!font) continue;
        CGFloat w0 = rubyLineWidth(@"abcdef", font, CFRangeMake(0, 0), NULL);
        for (unsigned i = 0; i < 3; i++) {
            CFStringRef t[kCTRubyPositionCount] = {NULL, NULL, CFSTR("IC"), NULL};
            CTRubyAnnotationRef ruby = CTRubyAnnotationCreate(kCTRubyAlignmentAuto, kCTRubyOverhangAuto, facs[i], t);
            CGFloat w = rubyLineWidth(@"abcdef", font, CFRangeMake(1, 1), ruby);
            CGFloat wFull = rubyLineWidth(@"abcdef", font, CFRangeMake(0, 6), ruby);
            P("rb-%s-f%g: delta=%.6g deltaFull=%.6g", fonts[fi].tag, facs[i], (double)(w - w0), (double)(wFull - w0));
            CFRelease(ruby);
        }
        CFStringRef t[kCTRubyPositionCount] = {NULL, NULL, CFSTR(""), NULL};
        CTRubyAnnotationRef rubyE = CTRubyAnnotationCreate(kCTRubyAlignmentAuto, kCTRubyOverhangAuto, 1.0, t);
        CGFloat wE = rubyLineWidth(@"abcdef", font, CFRangeMake(1, 1), rubyE);
        P("rb-%s-empty: delta=%.6g", fonts[fi].tag, (double)(wE - w0));
        CFRelease(rubyE);
    }
}

/* ---- features ---- */
static NSString *numStr(CFTypeRef v) {
    if (v == NULL) return @"-";
    if (CFGetTypeID(v) == CFStringGetTypeID()) return (NSString *)v;
    if (CFGetTypeID(v) == CFNumberGetTypeID()) {
        long long x = 0;
        if (CFNumberGetValue(v, kCFNumberLongLongType, &x)) return [NSString stringWithFormat:@"%lld", x];
        return @"num";
    }
    if (CFGetTypeID(v) == CFBooleanGetTypeID()) return CFBooleanGetValue(v) ? @"Y" : @"n";
    return @"?";
}
static void dumpFeatures(CTFontRef font, const char *tag) {
    CFArrayRef feats = font ? CTFontCopyFeatures(font) : NULL;
    P("ft-%s-count: %ld", tag, feats ? (long)CFArrayGetCount(feats) : -1L);
    if (feats) {
        for (CFIndex i = 0; i < CFArrayGetCount(feats); i++) {
            CFDictionaryRef d = (CFDictionaryRef)CFArrayGetValueAtIndex(feats, i);
            CFArrayRef sels = (CFArrayRef)CFDictionaryGetValue(d, kCTFontFeatureTypeSelectorsKey);
            NSMutableString *selStr = [NSMutableString string];
            if (sels) for (CFIndex j = 0; j < CFArrayGetCount(sels); j++) {
                CFDictionaryRef sd = (CFDictionaryRef)CFArrayGetValueAtIndex(sels, j);
                if (j) [selStr appendString:@";"];
                [selStr appendFormat:@"%@:%@:%@", numStr(CFDictionaryGetValue(sd, kCTFontFeatureSelectorIdentifierKey)),
                    numStr(CFDictionaryGetValue(sd, kCTFontFeatureSelectorNameKey)),
                    numStr(CFDictionaryGetValue(sd, kCTFontFeatureSelectorDefaultKey))];
            }
            P("ft-%s-%ld: t=%s nm=%s ex=%s sels=%s",
              tag, (long)i,
              [numStr(CFDictionaryGetValue(d, kCTFontFeatureTypeIdentifierKey)) UTF8String],
              [numStr(CFDictionaryGetValue(d, kCTFontFeatureTypeNameKey)) UTF8String],
              [numStr(CFDictionaryGetValue(d, kCTFontFeatureTypeExclusiveKey)) UTF8String],
              [selStr UTF8String]);
        }
        CFRelease(feats);
    }
    CFArrayRef settings = font ? CTFontCopyFeatureSettings(font) : NULL;
    P("ft-%s-settings: %ld", tag, settings ? (long)CFArrayGetCount(settings) : -1L);
    if (settings) CFRelease(settings);
}
static void PFeatures(CTFontRef inter, CTFontRef c059, CTFontRef mono, CTFontRef heb, HasFn hasF, HasFn hasS) {
    MARK("features");
    dumpFeatures(inter, "inter");
    dumpFeatures(c059, "c059");
    dumpFeatures(mono, "mono");
    dumpFeatures(heb, "heb");
    if (hasF) {
        struct { uint32_t t, s; } q[] = {{1,4},{1,2},{6,0},{6,1},{6,4},{35,2},{35,16},{17,6},{17,7},{0,0},{22,8},{99,0}};
        for (unsigned i = 0; i < 12; i++)
            P("hasf-inter-%u-%u: %d", q[i].t, q[i].s, hasF(inter, q[i].t, q[i].s) ? 1 : 0);
        P("hasf-heb-35-14: %d", hasF(heb, 35, 14) ? 1 : 0);
        P("hasf-heb-17-1: %d", hasF(heb, 17, 1) ? 1 : 0);
        P("hasf-heb-17-2: %d", hasF(heb, 17, 2) ? 1 : 0);
    }
    if (hasS) P("hass-inter-1-4: %d", hasS(inter, 1, 4) ? 1 : 0);
}

/* ---- languages (F78-identical pins; exact sets INFO_NEEDED) ---- */
static void PLangs(CTFontRef *fonts, const char **names, unsigned n) {
    MARK("langs");
    for (unsigned i = 0; i < n; i++) {
        CFArrayRef langs = fonts[i] ? CTFontCopySupportedLanguages(fonts[i]) : NULL;
        bool hasEn = false, hasJa = false;
        CFIndex cnt = langs ? CFArrayGetCount(langs) : 0;
        for (CFIndex j = 0; j < cnt; j++) {
            CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(langs, j);
            if (CFEqual(s, CFSTR("en"))) hasEn = true;
            if (CFEqual(s, CFSTR("ja"))) hasJa = true;
        }
        P("lang-%s: nonempty=%d hasEn=%d hasJa=%d", names[i], cnt > 0 ? 1 : 0, hasEn ? 1 : 0, hasJa ? 1 : 0);
        if (langs) CFRelease(langs);
    }
}

/* ---- Hebrew bidi ---- */
static void dumpRuns(const char *tag, CTLineRef line) {
    CFArrayRef runs = line ? CTLineGetGlyphRuns(line) : NULL;
    P("%s-runs: %ld", tag, runs ? (long)CFArrayGetCount(runs) : -1L);
    if (!runs) return;
    for (CFIndex i = 0; i < CFArrayGetCount(runs); i++) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, i);
        CFRange rr = CTRunGetStringRange(run);
        CFIndex n = (CFIndex)CTRunGetGlyphCount(run);
        /* Advances/offsets not pinned: host uses variable-font (HVAR) instance
           metrics and missing-glyph cascade fallback that Eden's shaping does
           not yet reproduce (Docs/compat/F90.md INFO_NEEDED). Splits pinned. */
        CFIndex *idx = calloc(n ? n : 1, sizeof(CFIndex));
        CTRunGetStringIndices(run, CFRangeMake(0, 0), idx);
        printf(" %s-run%ld range=%ld,%ld status=%d:", tag, (long)i, (long)rr.location, (long)rr.length, (int)CTRunGetStatus(run));
        for (CFIndex j = 0; j < n; j++) printf("[%ld]", (long)idx[j]);
        printf("\n"); fflush(stdout);
        free(idx);
    }
}
static void PBidi(CTFontRef heb, CTFontRef inter, RTLFn rtl) {
    MARK("bidi");
    unichar rc[] = {0x05E9, 0x05DC, 0x05D5, 0x05DD};
    NSString *rstr = [NSString stringWithCharacters:rc length:4];
    CTLineRef line = lineFor(rstr, heb);
    dumpRuns("heb", line);
    if (line) CFRelease(line);
    unichar mc[] = {'a', 'b', 0x05E9, 0x05DC, 'c', 'd'};
    NSString *mstr = [NSString stringWithCharacters:mc length:6];
    CTLineRef mline = lineFor(mstr, heb);
    dumpRuns("hebm", mline);
    if (mline) CFRelease(mline);
    if (rtl) {
        CTLineRef a = lineFor(@"abc", inter);
        CTLineRef b = lineFor(rstr, heb);
        CTLineRef c = lineFor(mstr, heb);
        CTLineRef e = lineFor(@"", inter);
        P("rtl: abc=%d heb=%d mixed=%d empty=%d", rtl(a) ? 1 : 0, rtl(b) ? 1 : 0, rtl(c) ? 1 : 0, rtl(e) ? 1 : 0);
        if (a) CFRelease(a);
        if (b) CFRelease(b);
        if (c) CFRelease(c);
        if (e) CFRelease(e);
    }
}

/* ---- frame visible string ---- */
static void PFrame(CTFontRef inter, FrameVisFn ff) {
    MARK("frame");
    CFMutableAttributedStringRef mas = attrString(@"hello world this is a long string for wrapping", inter);
    CTFramesetterRef fs = CTFramesetterCreateWithAttributedString(mas);
    CGPathRef path = CGPathCreateWithRect(CGRectMake(0, 0, 40, 100), NULL);
    CTFrameRef fr = CTFramesetterCreateFrame(fs, CFRangeMake(0, 0), path, NULL);
    CFRange vr = CTFrameGetVisibleStringRange(fr);
    CFStringRef vis = ff ? ff(fr) : NULL;
    char buf[256] = "";
    if (vis) CFStringGetCString(vis, buf, sizeof(buf), kCFStringEncodingUTF8);
    P("frame-vis range=%ld,%ld str=%s", (long)vr.location, (long)vr.length, vis ? buf : "(null)");
    if (vis) CFRelease(vis);
    if (fr) CFRelease(fr);
    if (path) CGPathRelease(path);
    if (fs) CFRelease(fs);
    CFRelease(mas);
}

/* ---- font for string ---- */
static BOOL coversAll(CTFontRef font, NSString *s, CFRange r) {
    CFCharacterSetRef set = CTFontCopyCharacterSet(font);
    if (!set) return NO;
    BOOL ok = YES;
    for (CFIndex i = r.location; i < r.location + r.length; i++) {
        if (!CFCharacterSetIsCharacterMember(set, [s characterAtIndex:(NSUInteger)i])) { ok = NO; break; }
    }
    CFRelease(set);
    return ok;
}
static void PCreateForString(CTFontRef inter, CTFontRef heb) {
    MARK("createforstring");
    unichar hc[2] = {0x5E9, 0x5DC};
    NSString *hs = [NSString stringWithCharacters:hc length:2];
    CTFontRef r = CTFontCreateForString(inter, CFSTR("abc"), CFRangeMake(0, 3));
    P("cfs-covered: nonnull=%d same=%d", r != NULL, r == inter);
    if (r) CFRelease(r);
    r = CTFontCreateForString(inter, (CFStringRef)hs, CFRangeMake(0, 2));
    P("cfs-heb: nonnull=%d covers=%d size=%.6g", r != NULL, r ? (coversAll(r, hs, CFRangeMake(0, 2)) ? 1 : 0) : 0, r ? (double)CTFontGetSize(r) : -1);
    if (r) CFRelease(r);
    r = CTFontCreateForStringWithLanguage(inter, (CFStringRef)hs, CFRangeMake(0, 2), CFSTR("he"));
    P("cfsl-heb: nonnull=%d covers=%d", r != NULL, r ? (coversAll(r, hs, CFRangeMake(0, 2)) ? 1 : 0) : 0);
    if (r) CFRelease(r);
    r = CTFontCreateForString(heb, (CFStringRef)hs, CFRangeMake(0, 2));
    P("cfs-heb-self: nonnull=%d same=%d", r != NULL, r == heb);
    if (r) CFRelease(r);
    r = CTFontCreateForString(inter, CFSTR("abc"), CFRangeMake(0, 0));
    P("cfs-empty: same=%d", r == inter);
    if (r) CFRelease(r);
    r = CTFontCreateForString(inter, CFSTR("abc"), CFRangeMake(2, 5));
    P("cfs-oob: null=%d", r == NULL);
    if (r) CFRelease(r);
}

/* ---- ligature carets ---- */
static void PLigCarets(CTFontRef inter, CTFontRef ave) {
    MARK("ligcarets");
    CGGlyph g = CTFontGetGlyphWithName(inter, CFSTR("fi"));
    CGFloat pos[8] = {0};
    CFIndex n = CTFontGetLigatureCaretPositions(inter, g, pos, 8);
    P("lig-inter-fi: glyph=%u n=%ld", g, (long)n);
    for (int s = 0; s < 2; s++) {
        CTFontRef f = ave;
        if (s == 1) f = CTFontCreateCopyWithAttributes(ave, 24, NULL, NULL);
        if (!f) continue;
        CGFloat p2[8] = {0};
        CFIndex n2 = CTFontGetLigatureCaretPositions(f, 72, p2, 8);
        printf("lig-ave72-s%d: n=%ld pos=", s ? 24 : 12, (long)n2);
        for (CFIndex j = 0; j < n2 && j < 8; j++) printf("%.6g%s", (double)p2[j], j + 1 < n2 ? "," : "");
        printf("\n"); fflush(stdout);
        if (s == 1) CFRelease(f);
    }
    CFIndex n3 = ave ? CTFontGetLigatureCaretPositions(ave, 72, NULL, 0) : -1;
    P("lig-ave72-max0: n=%ld", (long)n3);
}

/* ---- glyph variants ---- */
static void PVariants(CTFontRef inter, CTFontRef c059, VarFn vf) {
    MARK("variants");
    if (!vf) { P("variants: unavailable"); return; }
    struct { CTFontRef f; const char *tag; unichar ch; } cases[] = {
        {inter, "a", 'a'}, {inter, "f", 'f'}, {inter, "1", '1'}, {inter, "x", 'x'}, {c059, "c059a", 'a'},
    };
    for (unsigned i = 0; i < 5; i++) {
        CGGlyph g = 0;
        CTFontGetGlyphsForCharacters(cases[i].f, &cases[i].ch, &g, 1);
        CFDictionaryRef d = vf(cases[i].f, g);
        P("var-%s glyph=%u count=%ld", cases[i].tag, g, d ? (long)CFDictionaryGetCount(d) : -1L);
        if (d) {
            CFIndex nAll = CFDictionaryGetCount(d);
            const void **keys = calloc(nAll ? nAll : 1, sizeof(void *));
            const void **vals = calloc(nAll ? nAll : 1, sizeof(void *));
            CFDictionaryGetKeysAndValues(d, keys, vals);
            NSMutableArray *sorted = [NSMutableArray array];
            for (CFIndex j = 0; j < nAll; j++) {
                CFTypeRef k = (CFTypeRef)keys[j];
                long long v = 0;
                if (k && CFGetTypeID(k) == CFNumberGetTypeID()) CFNumberGetValue(k, kCFNumberLongLongType, &v);
                [sorted addObject:[NSNumber numberWithLongLong:v]];
            }
            free(keys); free(vals);
            NSArray *sortedArr = [sorted sortedArrayUsingSelector:@selector(compare:)];
            for (NSNumber *num in sortedArr) {
                uint32_t gv = [num unsignedIntValue];
                CFNumberRef k2 = CFNumberCreate(NULL, kCFNumberSInt32Type, &gv);
                CFArrayRef descs = (CFArrayRef)CFDictionaryGetValue(d, k2);
                printf(" var-%s-%u:", cases[i].tag, gv);
                if (descs) for (CFIndex j = 0; j < CFArrayGetCount(descs); j++) {
                    CFDictionaryRef dd = (CFDictionaryRef)CFArrayGetValueAtIndex(descs, j);
                    printf(" [%s:val=%s:t=%s:s=%s]",
                        [(NSString *)CFDictionaryGetValue(dd, CFSTR("CTFeatureOpenTypeTag")) UTF8String],
                        [numStr(CFDictionaryGetValue(dd, CFSTR("CTFeatureOpenTypeValue"))) UTF8String],
                        [numStr(CFDictionaryGetValue(dd, CFSTR("CTFeatureTypeIdentifier"))) UTF8String],
                        [numStr(CFDictionaryGetValue(dd, CFSTR("CTFeatureSelectorIdentifier"))) UTF8String]);
                }
                printf("\n"); fflush(stdout);
                if (k2) CFRelease(k2);
            }
            CFRelease(d);
        }
    }
}

int main(int argc, char **argv) {
    @autoreleasepool {
        signal(SIGALRM, watchdog);
        alarm(120);
        if (argc < 7) { fprintf(stderr, "usage: inter c059 mono coll heb ave\n"); return 2; }
        void *h = dlopen("/System/Library/Frameworks/CoreText.framework/CoreText", RTLD_NOW);
        HasFn hasF = (HasFn)dlsym(h, "CTFontHasFeatureWithTypeAndSelector");
        HasFn hasS = (HasFn)dlsym(h, "CTFontHasFeatureSettingWithTypeAndSelector");
        RTLFn rtl = (RTLFn)dlsym(h, "CTLineIsRightToLeft");
        VarFn vf = (VarFn)dlsym(h, "CTFontCopyVariantsOfGlyph");
        FrameVisFn ff = (FrameVisFn)dlsym(h, "CTFrameCopyVisibleString");
        CTFontRef inter = fontFromFile([NSString stringWithUTF8String:argv[1]], 12);
        CTFontRef c059 = fontFromFile([NSString stringWithUTF8String:argv[2]], 12);
        CTFontRef mono = fontFromFile([NSString stringWithUTF8String:argv[3]], 12);
        CTFontRef heb = fontFromFile([NSString stringWithUTF8String:argv[5]], 12);
        CTFontRef ave = fontFromFile([NSString stringWithUTF8String:argv[6]], 12);
        P("fonts: inter=%d c059=%d mono=%d heb=%d ave=%d", inter != NULL, c059 != NULL, mono != NULL, heb != NULL, ave != NULL);

        PJustify(inter, c059);
        PRuby(inter, c059, mono);
        PFeatures(inter, c059, mono, heb, hasF, hasS);
        {
            CTFontRef fs[] = {inter, c059, mono};
            const char *ns[] = {"text", "serif", "mono"};
            PLangs(fs, ns, 3);
        }
        PBidi(heb, inter, rtl);
        PFrame(inter, ff);
        PCreateForString(inter, heb);
        PLigCarets(inter, ave);
        PVariants(inter, c059, vf);
        alarm(0);
        return 0;
    }
}
