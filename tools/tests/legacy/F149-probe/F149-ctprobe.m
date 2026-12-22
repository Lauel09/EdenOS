// SPDX-License-Identifier: MPL-2.0
// F149 host/guest differential probe for OpenType positioning: GPOS 3
// (cursive), 7 (context) and 8 (chain context), each format exercised by its
// own synthetic font (mkfont.py), plus real-font shaping breadth. Every case
// is one font file and one string; the expected values are whatever the macOS
// host prints (two identical host runs are the golden), so nothing here
// encodes an expected position.
// Usage: F149-ctprobe <fontdir>   (fontdir holds cases.txt and the fonts)
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>

static const char *g_marker = "start";
#define MARK(name) (g_marker = (name))
#define GUARD(tag, ...) do { @try { __VA_ARGS__; } @catch (NSException *e) { \
    printf("EXC %s: %s %s\n", tag, [[e name] UTF8String], [[e reason] UTF8String]); } } while (0)

static void watchdog(int sig) {
    (void)sig;
    printf("WATCHDOG %s\n", g_marker);
    fflush(stdout);
    _exit(99);
}

// Font from the exact file, so ambient installed fonts can never answer.
static CTFontRef fontFromFile(NSString *dir, NSString *file) {
    NSURL *url = [NSURL fileURLWithPath:[dir stringByAppendingPathComponent:file]];
    CFArrayRef descs = CTFontManagerCreateFontDescriptorsFromURL((CFURLRef)url);
    if (descs == NULL || CFArrayGetCount(descs) == 0) {
        if (descs) CFRelease(descs);
        return NULL;
    }
    CTFontRef f = CTFontCreateWithFontDescriptor((CTFontDescriptorRef)CFArrayGetValueAtIndex(descs, 0), 17, NULL);
    CFRelease(descs);
    return f;
}

// Attributed string with the font and ligatures off, so one character is one
// glyph and the positioning lookups are what the rows show. Kerning is left
// at its default: the synthetic fonts put their lookups under 'kern'.
static CFAttributedStringRef attrString(CFStringRef text, CTFontRef font) {
    int zero = 0;
    CFNumberRef z = CFNumberCreate(NULL, kCFNumberIntType, &zero);
    CFStringRef keys[] = { kCTFontAttributeName, kCTLigatureAttributeName };
    CFTypeRef vals[] = { font, z };
    CFDictionaryRef attrs = CFDictionaryCreate(NULL, (const void **)keys, (const void **)vals, 2,
                                              &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, text, attrs);
    CFRelease(attrs);
    CFRelease(z);
    return as;
}

static void lineCase(const char *tag, CTFontRef font, CFStringRef text) {
    if (font == NULL) { printf("%s: null font\n", tag); return; }
    CFAttributedStringRef as = attrString(text, font);
    CTLineRef line = as ? CTLineCreateWithAttributedString(as) : NULL;
    if (line == NULL) { printf("%s: null line\n", tag); if (as) CFRelease(as); return; }
    CGFloat asc, desc, lead;
    double w = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
    CFRange lr = CTLineGetStringRange(line);
    CFArrayRef runs = CTLineGetGlyphRuns(line);
    printf("%s: upem=%u w=%.4f asc=%.4f desc=%.4f lead=%.4f glyphs=%ld runs=%ld range=%ld,%ld\n",
           tag, (unsigned)CTFontGetUnitsPerEm(font), w, asc, desc, lead,
           (long)CTLineGetGlyphCount(line), (long)(runs ? CFArrayGetCount(runs) : 0),
           (long)lr.location, (long)lr.length);
    for (CFIndex r = 0; runs && r < CFArrayGetCount(runs); r++) {
        CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, r);
        CGFloat ra, rd, rl;
        double rw = CTRunGetTypographicBounds(run, CFRangeMake(0, 0), &ra, &rd, &rl);
        CFIndex gc = CTRunGetGlyphCount(run);
        CFRange sr = CTRunGetStringRange(run);
        CGGlyph *glyphs = calloc((size_t)gc, sizeof(CGGlyph));
        CGPoint *pos = calloc((size_t)gc, sizeof(CGPoint));
        CGSize *adv = calloc((size_t)gc, sizeof(CGSize));
        CFIndex *si = calloc((size_t)gc, sizeof(CFIndex));
        CGSize *badv = calloc((size_t)gc, sizeof(CGSize));
        CGPoint *bori = calloc((size_t)gc, sizeof(CGPoint));
        CTRunGetGlyphs(run, CFRangeMake(0, 0), glyphs);
        CTRunGetPositions(run, CFRangeMake(0, 0), pos);
        CTRunGetAdvances(run, CFRangeMake(0, 0), adv);
        CTRunGetStringIndices(run, CFRangeMake(0, 0), si);
        CTRunGetBaseAdvancesAndOrigins(run, CFRangeMake(0, 0), badv, bori);
        printf("%s.run%ld: gc=%ld sr=%ld,%ld w=%.4f asc=%.4f desc=%.4f lead=%.4f status=%u\n",
               tag, (long)r, (long)gc, (long)sr.location, (long)sr.length, rw, ra, rd, rl,
               (unsigned)CTRunGetStatus(run));
        for (CFIndex i = 0; i < gc; i++)
            printf("%s.run%ld.g%ld: id=%u pos=%.4f,%.4f adv=%.4f si=%ld base=%.4f@%.4f,%.4f\n",
                   tag, (long)r, (long)i, (unsigned)glyphs[i], pos[i].x, pos[i].y, adv[i].width,
                   (long)si[i], badv[i].width, bori[i].x, bori[i].y);
        free(glyphs); free(pos); free(adv); free(si); free(badv); free(bori);
    }
    CFRelease(line);
    CFRelease(as);
}

// Reads cases.txt: one "<font file> TAB <utf8 string>" per line.
static int runManifest(NSString *dir, NSString *manifest) {
    NSString *path = [dir stringByAppendingPathComponent:manifest];
    NSString *all = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:NULL];
    if (all == nil) { printf("missing manifest %s\n", [manifest UTF8String]); return 0; }
    int n = 0;
    for (NSString *line in [all componentsSeparatedByString:@"\n"]) {
        if ([line length] == 0) continue;
        NSRange tab = [line rangeOfString:@"\t"];
        if (tab.location == NSNotFound) continue;
        NSString *file = [line substringToIndex:tab.location];
        NSString *text = [line substringFromIndex:tab.location + 1];
        CTFontRef f = fontFromFile(dir, file);
        char tag[160];
        snprintf(tag, sizeof(tag), "case %s", [[file stringByDeletingPathExtension] UTF8String]);
        MARK(tag);
        GUARD(tag, lineCase(tag, f, (CFStringRef)text));
        if (f) CFRelease(f);
        n++;
    }
    return n;
}

// Real-font breadth: the same strings through Inter, kern on and off.
static void realFont(NSString *dir, NSString *file, const char *strings[], int count) {
    CTFontRef f = fontFromFile(dir, file);
    if (f == NULL) { printf("real %s: null font\n", [file UTF8String]); return; }
    for (int i = 0; i < count; i++) {
        CFStringRef s = CFStringCreateWithCString(NULL, strings[i], kCFStringEncodingUTF8);
        char tag[160];
        snprintf(tag, sizeof(tag), "real %s %d", [[file stringByDeletingPathExtension] UTF8String], i);
        MARK(tag);
        GUARD(tag, lineCase(tag, f, s));
        CFRelease(s);
    }
    CFRelease(f);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <fontdir>\n", argv[0]); return 2; }
    signal(SIGALRM, watchdog);
    alarm(30);
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *dir = [NSString stringWithUTF8String:argv[1]];
    const char *inter[] = {
        "AV", "fi", "office", "A\xCC\x81", "Q\xCC\xA7", "To", "WAVE To",
    };
    realFont(dir, @"Inter-Regular.ttf", inter, 7);
    realFont(dir, @"Inter-Bold.ttf", inter, 3);
    int n = runManifest(dir, @"cases.txt");
    printf("cases=%d\n", n);
    [pool release];
    return 0;
}
