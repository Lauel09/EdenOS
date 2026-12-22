// SPDX-License-Identifier: MPL-2.0
// F112 host/guest differential probe for CoreText breadth 12: font variant
// creation (family lookup, symbolic traits, descriptor copies, matrix).
// Usage: F112-ctprobe <fontdir>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>

static const char *g_marker = "start";
#define MARK(name) (g_marker = (name))
static void watchdog(int sig) {
    (void)sig;
    printf("WATCHDOG %s\n", g_marker);
    fflush(stdout);
    _exit(99);
}

static void printName(const char *tag, CTFontRef font) {
    CFStringRef n = font ? CTFontCopyPostScriptName(font) : NULL;
    char buf[128] = "";
    if (n) CFStringGetCString(n, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s: %s\n", tag, font ? (n ? buf : "(noname)") : "(null)");
    if (n) CFRelease(n);
}

static void printMatrix(const char *tag, CTFontRef font) {
    CGAffineTransform m = font ? CTFontGetMatrix(font) : CGAffineTransformIdentity;
    printf("%s: %.3f %.3f %.3f %.3f %.3f %.3f\n", tag, m.a, m.b, m.c, m.d, m.tx, m.ty);
}

static void printSym(const char *tag, CTFontRef font) {
    printf("%s: %u\n", tag, font ? (unsigned)CTFontGetSymbolicTraits(font) : 0);
}

static void printSize(const char *tag, CTFontRef font) {
    printf("%s: %g\n", tag, font ? CTFontGetSize(font) : 0.0);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <fontdir>\n", argv[0]); return 2; }
    signal(SIGALRM, watchdog);
    alarm(20);
    NSString *dir = [NSString stringWithUTF8String:argv[1]];
    const char *files[] = { "Inter-Regular.ttf", "Inter-Bold.ttf", "Inter-Italic.ttf", "Inter-BoldItalic.ttf", "Inter-Medium.ttf" };
    int registered = 0;
    for (unsigned i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        NSString *p = [dir stringByAppendingPathComponent:[NSString stringWithUTF8String:files[i]]];
        if (CTFontManagerRegisterFontsForURL((CFURLRef)[NSURL fileURLWithPath:p], kCTFontManagerScopeProcess, NULL)) registered++;
    }
    printf("reg-count: %d\n", registered);

    CGAffineTransform trans = CGAffineTransformMakeTranslation(5, 6);
    CGAffineTransform scale = CGAffineTransformMakeScale(2, 3);
    CGAffineTransform skew = CGAffineTransformMake(1, 0.5, 0.25, 1, 0, 0);
    CGAffineTransform rot = CGAffineTransformMake(0.5, 0.25, -0.25, 0.5, 3, 4);

    MARK("names");
    printName("name-family", CTFontCreateWithName(CFSTR("Inter"), 17, NULL));
    printName("name-exact", CTFontCreateWithName(CFSTR("Inter-Medium"), 17, NULL));

    MARK("matrix");
    printMatrix("matrix-default", CTFontCreateWithName(CFSTR("Inter-Regular"), 17, NULL));
    printMatrix("matrix-translation", CTFontCreateWithName(CFSTR("Inter-Regular"), 17, &trans));
    printMatrix("matrix-scale", CTFontCreateWithName(CFSTR("Inter-Regular"), 17, &scale));
    printMatrix("matrix-skew", CTFontCreateWithName(CFSTR("Inter-Regular"), 17, &skew));

    MARK("copy-attr");
    CTFontRef base = CTFontCreateWithName(CFSTR("Inter-Regular"), 17, NULL);
    CTFontRef scaled = CTFontCreateWithName(CFSTR("Inter-Regular"), 17, &scale);
    printSize("copy-attr-size0", CTFontCreateCopyWithAttributes(base, 0, NULL, NULL));
    printSize("copy-attr-size22", CTFontCreateCopyWithAttributes(base, 22, NULL, NULL));
    printMatrix("copy-attr-matrix", CTFontCreateCopyWithAttributes(base, 0, &scale, NULL));
    printMatrix("copy-attr-matrix-null", CTFontCreateCopyWithAttributes(scaled, 0, NULL, NULL));

    MARK("family");
    CTFontRef bold = CTFontCreateWithName(CFSTR("Inter-Bold"), 17, NULL);
    CTFontRef medium = CTFontCreateWithName(CFSTR("Inter-Medium"), 17, NULL);
    printName("family-same", CTFontCreateCopyWithFamily(base, 0, NULL, CFSTR("Inter")));
    printName("family-bold", CTFontCreateCopyWithFamily(bold, 0, NULL, CFSTR("Inter")));
    printName("family-medium", CTFontCreateCopyWithFamily(medium, 0, NULL, CFSTR("Inter")));
    printSize("family-size", CTFontCreateCopyWithFamily(base, 21, NULL, CFSTR("Inter")));
    printMatrix("family-matrix", CTFontCreateCopyWithFamily(base, 0, &rot, CFSTR("Inter")));
    printf("family-unknown-null: %d\n", CTFontCreateCopyWithFamily(base, 0, NULL, CFSTR("NoSuchFamily")) == NULL);

    MARK("symbolic");
    CTFontRef italic = CTFontCreateWithName(CFSTR("Inter-Italic"), 17, NULL);
    CTFontRef sb = CTFontCreateCopyWithSymbolicTraits(base, 0, NULL, kCTFontTraitBold, kCTFontTraitBold);
    printName("sym-bold", sb);
    printSym("sym-bold-bits", sb);
    printName("sym-italic", CTFontCreateCopyWithSymbolicTraits(base, 0, NULL, kCTFontTraitItalic, kCTFontTraitItalic));
    CTFontRef sbi = CTFontCreateCopyWithSymbolicTraits(base, 0, NULL, kCTFontTraitBold|kCTFontTraitItalic, kCTFontTraitBold|kCTFontTraitItalic);
    printName("sym-bolditalic", sbi);
    printSym("sym-bolditalic-bits", sbi);
    CTFontRef sib = CTFontCreateCopyWithSymbolicTraits(italic, 0, NULL, kCTFontTraitBold, kCTFontTraitBold);
    printName("sym-from-italic-bold", sib);
    printSym("sym-from-italic-bold-bits", sib);
    printName("sym-mask-only-bold", CTFontCreateCopyWithSymbolicTraits(base, 0, NULL, kCTFontTraitBold|kCTFontTraitItalic, kCTFontTraitBold));
    printName("sym-clear", CTFontCreateCopyWithSymbolicTraits(bold, 0, NULL, 0, kCTFontTraitBold));
    printf("sym-condensed-null: %d\n", CTFontCreateCopyWithSymbolicTraits(base, 0, NULL, kCTFontTraitCondensed, kCTFontTraitCondensed) == NULL);
    printSize("sym-size", CTFontCreateCopyWithSymbolicTraits(base, 21, NULL, kCTFontTraitBold, kCTFontTraitBold));
    printMatrix("sym-matrix-inherit", CTFontCreateCopyWithSymbolicTraits(scaled, 0, NULL, kCTFontTraitBold, kCTFontTraitBold));

    MARK("descriptor");
    CTFontDescriptorRef bd = CTFontCopyFontDescriptor(base);
    CTFontDescriptorRef bbd = CTFontCopyFontDescriptor(bold);
    CTFontDescriptorRef df = CTFontDescriptorCreateCopyWithFamily(bd, CFSTR("Inter"));
    CFDictionaryRef a = df ? CTFontDescriptorCopyAttributes(df) : NULL;
    printf("desc-family-count: %ld\n", a ? (long)CFDictionaryGetCount(a) : -1L);
    if (a) { printName("desc-family-name", CTFontCreateWithFontDescriptor(df, 17, NULL)); CFRelease(a); }
    CTFontDescriptorRef dfb = CTFontDescriptorCreateCopyWithFamily(bbd, CFSTR("Inter"));
    if (dfb) printName("desc-family-bold-name", CTFontCreateWithFontDescriptor(dfb, 17, NULL));
    printf("desc-family-unknown-null: %d\n", CTFontDescriptorCreateCopyWithFamily(bd, CFSTR("NoSuchFamily")) == NULL);
    CTFontDescriptorRef ds = CTFontDescriptorCreateCopyWithSymbolicTraits(bd, kCTFontTraitBold, kCTFontTraitBold);
    CFDictionaryRef as = ds ? CTFontDescriptorCopyAttributes(ds) : NULL;
    printf("desc-sym-count: %ld\n", as ? (long)CFDictionaryGetCount(as) : -1L);
    if (as) {
        CFStringRef n = (CFStringRef)CFDictionaryGetValue(as, kCTFontNameAttribute);
        char buf[128] = "";
        if (n) CFStringGetCString(n, buf, sizeof buf, kCFStringEncodingUTF8);
        printf("desc-sym-name: %s\n", n ? buf : "(none)");
        NSNumber *sz = (NSNumber *)CFDictionaryGetValue(as, kCTFontSizeAttribute);
        printf("desc-sym-size: %g\n", sz ? [sz doubleValue] : -1.0);
        CFRelease(as);
    }
    printf("desc-sym-condensed-null: %d\n", CTFontDescriptorCreateCopyWithSymbolicTraits(bd, kCTFontTraitCondensed, kCTFontTraitCondensed) == NULL);

    MARK("desc-font");
    NSDictionary *tattrs = @{ (id)kCTFontFamilyNameAttribute: @"Inter", (id)kCTFontTraitsAttribute: @{ (id)kCTFontSymbolicTrait: @(kCTFontTraitBold) } };
    printName("descfont-family-trait", CTFontCreateWithFontDescriptor(CTFontDescriptorCreateWithAttributes((CFDictionaryRef)tattrs), 17, NULL));
    NSDictionary *fonly = @{ (id)kCTFontFamilyNameAttribute: @"Inter" };
    printName("descfont-family-only", CTFontCreateWithFontDescriptor(CTFontDescriptorCreateWithAttributes((CFDictionaryRef)fonly), 17, NULL));
    NSDictionary *nt = @{ (id)kCTFontNameAttribute: @"Inter-Regular", (id)kCTFontTraitsAttribute: @{ (id)kCTFontSymbolicTrait: @(kCTFontTraitBold) } };
    printName("descfont-name-trait", CTFontCreateWithFontDescriptor(CTFontDescriptorCreateWithAttributes((CFDictionaryRef)nt), 17, NULL));

    printf("done\n");
    return 0;
}
