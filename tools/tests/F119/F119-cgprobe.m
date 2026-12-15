/* SPDX-License-Identifier: MPL-2.0 */
/* F119 CoreGraphics/Onyx2D offscreen breadth 9 differential probe: CGFont
   metadata (PostScript name, table tags, glyph bounding boxes, variation
   axes/variations/copy, PostScript subset and encoding).  Every line is a
   gated fact compared against the host golden; the font files are named on
   the command line and are identical on host and guest. */
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

static const char *fontNames[] = {
    "Inter-Regular.ttf",
    "Inter-Bold.ttf",
    "C059-Roman.ttf",
    "NimbusMonoPS-Regular.ttf",
    "FontAwesome6Free-Solid-900.otf",
    "InterVariable.ttf",
    "InterVariable-Italic.ttf",
};
#define NFONTS (sizeof(fontNames) / sizeof(fontNames[0]))

static char fontPath[4096];

static CGDataProviderRef providerForFile(const char *dir, const char *name) {
    snprintf(fontPath, sizeof(fontPath), "%s/%s", dir, name);
    FILE *f = fopen(fontPath, "rb");
    if (f == NULL)
        return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *bytes = (unsigned char *)malloc(len ? len : 1);
    if (fread(bytes, 1, len, f) != (size_t)len) {
        fclose(f);
        free(bytes);
        return NULL;
    }
    fclose(f);
    CGDataProviderRef p = CGDataProviderCreateWithData(NULL, bytes, len, NULL);
    return p;
}

static CGFontRef fontForFile(const char *dir, const char *name) {
    CGDataProviderRef p = providerForFile(dir, name);
    if (p == NULL)
        return NULL;
    CGFontRef font = CGFontCreateWithDataProvider(p);
    CGDataProviderRelease(p);
    return font;
}

static void printString(const char *label, const char *font, CFStringRef s) {
    if (s == NULL) {
        printf("%s %s null\n", label, font);
        return;
    }
    CFStringRef d = CFStringCreateWithFormat(NULL, NULL, CFSTR("%@"), s);
    char buf[1024];
    if (!CFStringGetCString(d, buf, sizeof(buf), kCFStringEncodingUTF8))
        snprintf(buf, sizeof(buf), "<unconvertible>");
    printf("%s %s %s\n", label, font, buf);
    CFRelease(d);
}

static void formatValue(const void *val, char *buf, size_t cap) {
    if (CFGetTypeID(val) == CFNumberGetTypeID()) {
        CFNumberRef n = (CFNumberRef)val;
        double d = 0;
        CFNumberGetValue(n, kCFNumberDoubleType, &d);
        snprintf(buf, cap, "num[type=%ld]=%.6g", (long)CFNumberGetType(n), d);
    } else {
        CFStringRef s = CFStringCreateWithFormat(NULL, NULL, CFSTR("%@"), val);
        CFStringGetCString(s, buf, cap, kCFStringEncodingUTF8);
        CFRelease(s);
    }
}

static void printTags(const char *font, CFArrayRef tags) {
    printf("tags %s", font);
    if (tags == NULL) {
        printf(" null\n");
        return;
    }
    CFIndex n = CFArrayGetCount(tags);
    uint32_t *vals = malloc(sizeof(uint32_t) * (n ? n : 1));
    for (CFIndex i = 0; i < n; i++)
        vals[i] = (uint32_t)(uintptr_t)CFArrayGetValueAtIndex(tags, i);
    for (CFIndex i = 0; i < n; i++)
        for (CFIndex j = i + 1; j < n; j++)
            if (vals[j] < vals[i]) {
                uint32_t t = vals[i]; vals[i] = vals[j]; vals[j] = t;
            }
    for (CFIndex i = 0; i < n; i++) {
        char t[5] = { (char)(vals[i] >> 24), (char)(vals[i] >> 16), (char)(vals[i] >> 8), (char)vals[i], 0 };
        int printable = 1;
        for (int k = 0; k < 4; k++)
            if (t[k] < 32 || t[k] > 126)
                printable = 0;
        if (printable)
            printf(" %s", t);
        else
            printf(" 0x%08x", vals[i]);
    }
    printf("\n");
    free(vals);
}

static CFStringRef cfString(const char *s) {
    return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8);
}

static int gVarBBox = 0;

static void printBBox(const char *font, const char *glyphName, CGFontRef f) {
    CFStringRef gn = cfString(glyphName);
    CGGlyph g = CGFontGetGlyphWithGlyphName(f, gn);
    CFRelease(gn);
    CGRect r = CGRectZero;
    bool ok = CGFontGetGlyphBBoxes(f, &g, 1, &r);
    printf("%sbbox %s %s g=%u ok=%d %.4f %.4f %.4f %.4f\n", gVarBBox ? "var " : "", font, glyphName, (unsigned)g, ok,
           r.origin.x, r.origin.y, r.size.width, r.size.height);
}

static void printAxes(const char *font, CGFontRef f) {
    CFArrayRef axes = CGFontCopyVariationAxes(f);
    if (axes == NULL) {
        printf("varaxes %s null\n", font);
        return;
    }
    printf("varaxes %s n=%ld\n", font, (long)CFArrayGetCount(axes));
    for (CFIndex i = 0; i < CFArrayGetCount(axes); i++) {
        CFDictionaryRef d = CFArrayGetValueAtIndex(axes, i);
        CFIndex dn = CFDictionaryGetCount(d);
        const void **keys = malloc(sizeof(void *) * (dn ? dn : 1));
        const void **vals = malloc(sizeof(void *) * (dn ? dn : 1));
        CFDictionaryGetKeysAndValues(d, keys, vals);
        char kb[64][256], vb[64][256];
        int idx[64];
        for (CFIndex j = 0; j < dn && j < 64; j++) {
            idx[j] = (int)j;
            snprintf(kb[j], 256, "?");
            snprintf(vb[j], 256, "?");
            if (CFGetTypeID(keys[j]) == CFStringGetTypeID())
                CFStringGetCString(keys[j], kb[j], sizeof(kb[j]), kCFStringEncodingUTF8);
            formatValue(vals[j], vb[j], sizeof(vb[j]));
        }
        for (CFIndex j = 0; j < dn && j < 64; j++)
            for (CFIndex k = j + 1; k < dn && k < 64; k++)
                if (strcmp(kb[idx[k]], kb[idx[j]]) < 0) { int t = idx[j]; idx[j] = idx[k]; idx[k] = t; }
        for (CFIndex j = 0; j < dn && j < 64; j++)
            printf(" %s=%s", kb[idx[j]], vb[idx[j]]);
        printf("\n");
        free(keys);
        free(vals);
    }
}

static void printVariations(const char *font, CGFontRef f) {
    CFDictionaryRef v = CGFontCopyVariations(f);
    if (v == NULL) {
        printf("variations %s null\n", font);
        return;
    }
    CFIndex n = CFDictionaryGetCount(v);
    const void **keys = malloc(sizeof(void *) * (n ? n : 1));
    const void **vals = malloc(sizeof(void *) * (n ? n : 1));
    CFDictionaryGetKeysAndValues(v, keys, vals);
    char kb[64][256], vb[64][256];
    int idx[64];
    printf("variations %s n=%ld", font, (long)n);
    for (CFIndex j = 0; j < n && j < 64; j++) {
        idx[j] = (int)j;
        snprintf(kb[j], 256, "?");
        snprintf(vb[j], 256, "?");
        if (CFGetTypeID(keys[j]) == CFStringGetTypeID())
            CFStringGetCString(keys[j], kb[j], sizeof(kb[j]), kCFStringEncodingUTF8);
        formatValue(vals[j], vb[j], sizeof(vb[j]));
    }
    for (CFIndex j = 0; j < n && j < 64; j++)
        for (CFIndex k = j + 1; k < n && k < 64; k++)
            if (strcmp(kb[idx[k]], kb[idx[j]]) < 0) { int t = idx[j]; idx[j] = idx[k]; idx[k] = t; }
    for (CFIndex j = 0; j < n && j < 64; j++)
        printf(" %s=%s", kb[idx[j]], vb[idx[j]]);
    printf("\n");
    free(keys);
    free(vals);
}

static unsigned long long fnv1a(const unsigned char *p, size_t n) {
    unsigned long long h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static void printData(const char *label, const char *font, int fmt, CFDataRef d) {
    if (d == NULL) {
        printf("%s %s %d null\n", label, font, fmt);
        return;
    }
    const unsigned char *p = CFDataGetBytePtr(d);
    CFIndex n = CFDataGetLength(d);
    printf("%s %s %d len=%ld fnv=%016llx\n", label, font, fmt, (long)n, fnv1a(p, n));
    const char *lp = (const char *)p;
    const char *nl = memchr(lp, '\n', n < 200 ? n : 200);
    int ll = nl ? (int)(nl - lp) : (int)(n < 200 ? n : 200);
    printf("%s %s %d first=%.*s\n", label, font, fmt, ll, lp);
}

static int fontHasTable(CGFontRef f, uint32_t tag) {
    CFArrayRef tags = CGFontCopyTableTags(f);
    int found = 0;
    if (tags != NULL) {
        for (CFIndex i = 0; i < CFArrayGetCount(tags); i++)
            if ((uint32_t)(uintptr_t)CFArrayGetValueAtIndex(tags, i) == tag)
                found = 1;
        CFRelease(tags);
    }
    return found;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <fontdir>\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *dir = argv[1];
    for (size_t i = 0; i < NFONTS; i++) {
        const char *name = fontNames[i];
        CGFontRef f = fontForFile(dir, name);
        if (f == NULL) {
            printf("font %s null\n", name);
            continue;
        }
        printf("font %s upem=%d nglyphs=%zu\n", name, CGFontGetUnitsPerEm(f), CGFontGetNumberOfGlyphs(f));
        gVarBBox = fontHasTable(f, 'CFF ');
        printString("psname", name, CGFontCopyPostScriptName(f));
        printString("fullname", name, CGFontCopyFullName(f));
        printTags(name, CGFontCopyTableTags(f));
        printBBox(name, "A", f);
        printBBox(name, "g", f);
        printBBox(name, "space", f);
        {
            CGGlyph bad = (CGGlyph)(CGFontGetNumberOfGlyphs(f) + 5);
            CGRect r = CGRectMake(1, 2, 3, 4);
            bool ok = CGFontGetGlyphBBoxes(f, &bad, 1, &r);
            printf("bbox-bad %s g=%u ok=%d %.4f %.4f %.4f %.4f\n", name, (unsigned)bad, ok,
                   r.origin.x, r.origin.y, r.size.width, r.size.height);
            CGRect r0 = CGRectMake(1, 2, 3, 4);
            bool ok0 = CGFontGetGlyphBBoxes(f, NULL, 0, &r0);
            printf("bbox-count0 %s ok=%d %.4f %.4f %.4f %.4f\n", name, ok0,
                   r0.origin.x, r0.origin.y, r0.size.width, r0.size.height);
        }
        printAxes(name, f);
        printVariations(name, f);
        CGFontRef copy = CGFontCreateCopyWithVariations(f, NULL);
        if (copy == NULL) {
            printf("copyvar %s null\n", name);
        } else {
            printString("copyvar", name, CGFontCopyPostScriptName(copy));
            CGFontRelease(copy);
        }
        if (strstr(name, "Variable") != NULL) {
            int savedVarBBox = gVarBBox;
            /* A variation instance's outlines are interpolated by the font
               engine: bboxes are recorded as measurements (var lines), not
               byte-exact facts (Apple and FreeType round deltas differently). */
            gVarBBox = 1;
            const void *k = CFSTR("Weight");
            int wv = 700;
            CFNumberRef vn = CFNumberCreate(NULL, kCFNumberIntType, &wv);
            CFDictionaryRef vd = CFDictionaryCreate(NULL, &k, (const void **)&vn, 1,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CGFontRef vc = CGFontCreateCopyWithVariations(f, vd);
            printf("copyvar-wght700 %s %s\n", name, vc == NULL ? "null" : "ok");
            if (vc != NULL) {
                printVariations("copyvar-wght700-variations", vc);
                printBBox("copyvar-wght700-bboxA", "A", vc);
                printString("copyvar-wght700-psname", name, CGFontCopyPostScriptName(vc));
                CGFontRelease(vc);
            }
            CFRelease(vd);
            CFRelease(vn);
            const char *axisKeys[] = { "Weight", "Optical size", "FOO", "Weight", "Weight" };
            double axisVals[] = { 650, 17.5, 1, 1000, 400.5 };
            for (int t = 0; t < 5; t++) {
                const void *k2 = CFStringCreateWithCString(NULL, axisKeys[t], kCFStringEncodingUTF8);
                CFNumberRef v2 = CFNumberCreate(NULL, kCFNumberDoubleType, &axisVals[t]);
                CFDictionaryRef d2 = CFDictionaryCreate(NULL, &k2, (const void **)&v2, 1,
                    &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                CGFontRef c2 = CGFontCreateCopyWithVariations(f, d2);
                printf("copyvar-case %s %s %s\n", name, axisKeys[t], c2 == NULL ? "null" : "ok");
                if (c2 != NULL) {
                    printVariations("copyvar-case-variations", c2);
                    printString("copyvar-case-psname", name, CGFontCopyPostScriptName(c2));
                    printBBox("copyvar-case-bboxA", "A", c2);
                    CGFontRelease(c2);
                }
                CFRelease(d2);
                CFRelease(v2);
                CFRelease(k2);
            }
            {
                const void *k4 = CFSTR("Weight");
                CFNumberRef v4 = CFNumberCreate(NULL, kCFNumberDoubleType, &axisVals[0]);
                CFDictionaryRef d4 = CFDictionaryCreate(NULL, &k4, (const void **)&v4, 1,
                    &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                CGFontRef c4 = CGFontCreateCopyWithVariations(f, d4);
                if (c4 != NULL) {
                    double o17 = 17.5;
                    const void *k5 = CFSTR("Optical size");
                    CFNumberRef v5 = CFNumberCreate(NULL, kCFNumberDoubleType, &o17);
                    CFDictionaryRef d5 = CFDictionaryCreate(NULL, &k5, (const void **)&v5, 1,
                        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                    CGFontRef c5 = CGFontCreateCopyWithVariations(c4, d5);
                    printf("copyvar-copy-copy %s %s\n", name, c5 == NULL ? "null" : "ok");
                    if (c5 != NULL) { printVariations("copyvar-copy-copy-variations", c5); printString("copyvar-copy-copy-psname", name, CGFontCopyPostScriptName(c5)); CGFontRelease(c5); }
                    CFRelease(d5);
                    CFRelease(v5);
                    CGFontRelease(c4);
                }
                CFRelease(d4);
                CFRelease(v4);
            }
            {
                CFDictionaryRef empty = CFDictionaryCreate(NULL, NULL, NULL, 0,
                    &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                CGFontRef c3 = CGFontCreateCopyWithVariations(f, empty);
                printf("copyvar-empty %s %s\n", name, c3 == NULL ? "null" : "ok");
                if (c3 != NULL) { printString("copyvar-empty-psname", name, CGFontCopyPostScriptName(c3)); CGFontRelease(c3); }
                CFRelease(empty);
            }
            gVarBBox = savedVarBBox;
        } else {
            const void *k2 = CFSTR("Weight");
            int wv2 = 700;
            CFNumberRef v2 = CFNumberCreate(NULL, kCFNumberIntType, &wv2);
            CFDictionaryRef d2 = CFDictionaryCreate(NULL, &k2, (const void **)&v2, 1,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CGFontRef c2 = CGFontCreateCopyWithVariations(f, d2);
            printf("copyvar-static %s %s\n", name, c2 == NULL ? "null" : "ok");
            if (c2 != NULL) { printVariations("copyvar-static-variations", c2); CGFontRelease(c2); }
            CFRelease(d2);
            CFRelease(v2);
        }
        for (int fmt = 1; fmt <= 42; fmt = fmt == 1 ? 3 : (fmt == 3 ? 42 : 43)) {
            printf("cansubset %s %d %d\n", name, fmt, (int)CGFontCanCreatePostScriptSubset(f, (CGFontPostScriptFormat)fmt));
        }
        CGGlyph enc[256];
        for (int k = 0; k < 256; k++) {
            enc[k] = 0;
            char nm[16];
            snprintf(nm, sizeof(nm), "%d", k);
            CFStringRef gn = cfString(k == 32 ? "space" : nm);
            enc[k] = CGFontGetGlyphWithGlyphName(f, gn);
            CFRelease(gn);
        }
        {
            CGGlyph enc2[256];
            memset(enc2, 0, sizeof(enc2));
            const char *nm2[] = { "A", "B", "g" };
            int codes2[] = { 65, 66, 103 };
            for (int t = 0; t < 3; t++) {
                CFStringRef gn = cfString(nm2[t]);
                enc2[codes2[t]] = CGFontGetGlyphWithGlyphName(f, gn);
                CFRelease(gn);
            }
            CFDataRef ed2 = CGFontCreatePostScriptEncoding(f, enc2);
            if (ed2 == NULL) {
                printf("psenc2 %s null\n", name);
            } else {
                const unsigned char *bp = CFDataGetBytePtr(ed2);
                printf("psenc2 %s len=%ld text=", name, (long)CFDataGetLength(ed2));
                for (CFIndex bi = 0; bi < CFDataGetLength(ed2); bi++)
                    fputc(bp[bi] == 10 ? '|' : bp[bi], stdout);
                printf("\n");
            }
        }
        printData("psenc", name, 0, CGFontCreatePostScriptEncoding(f, enc));
        CGFontRelease(f);
    }
    printf("platformfont-null %s\n", CGFontCreateWithPlatformFont(NULL) == NULL ? "null" : "nonnull");
    printf("F119-DONE\n");
    return 0;
}
