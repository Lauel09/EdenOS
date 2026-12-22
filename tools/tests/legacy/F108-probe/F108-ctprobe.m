// SPDX-License-Identifier: MPL-2.0
// F108 host/guest differential probe for CoreText breadth 11: font descriptor
// matching and font collections over the installed + process-registered fonts.
// Usage: F108-ctprobe <font.ttf>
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
    char buf[128];
    int n = snprintf(buf, sizeof(buf), "WATCHDOG %s\n", g_marker);
    if (n > 0) write(2, buf, (size_t)n);
    _exit(99);
}

static void printString(const char *tag, CFStringRef s) {
    char buf[256] = "";
    if (s) CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s: %s\n", tag, s ? buf : "(null)");
}

static int hasPS(CFArrayRef array, CFStringRef want) {
    int found = 0;
    for (CFIndex i = 0; array && i < CFArrayGetCount(array); i++) {
        CFStringRef ps = (CFStringRef)CTFontDescriptorCopyAttribute((CTFontDescriptorRef)CFArrayGetValueAtIndex(array, i), kCTFontNameAttribute);
        if (ps && CFEqual(ps, want)) found = 1;
        if (ps) CFRelease(ps);
    }
    return found;
}

static int allAttrCount(CFArrayRef array, CFIndex want) {
    if (array == NULL) return -1;
    for (CFIndex i = 0; i < CFArrayGetCount(array); i++) {
        CFDictionaryRef attrs = CTFontDescriptorCopyAttributes((CTFontDescriptorRef)CFArrayGetValueAtIndex(array, i));
        CFIndex n = attrs ? CFDictionaryGetCount(attrs) : -1;
        if (attrs) CFRelease(attrs);
        if (n != want) return 0;
    }
    return 1;
}

static CTFontDescriptorRef makeDesc(CFDictionaryRef attrs) {
    return CTFontDescriptorCreateWithAttributes(attrs);
}

static CFArrayRef oneDesc(CTFontDescriptorRef desc) {
    return CFArrayCreate(NULL, (const void **)&desc, 1, &kCFTypeArrayCallBacks);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <font.ttf>\n", argv[0]); return 2; }
    signal(SIGALRM, watchdog);
    alarm(20);
    CFStringRef psName = CFSTR("Inter-Medium");
    CFStringRef famName = CFSTR("Inter");
    CFURLRef url = (CFURLRef)[NSURL fileURLWithPath:[NSString stringWithUTF8String:argv[1]]];

    MARK("register");
    printf("reg-ok: %d\n", CTFontManagerRegisterFontsForURL(url, kCTFontManagerScopeProcess, NULL) ? 1 : 0);

    MARK("name-match");
    CTFontDescriptorRef q = makeDesc((CFDictionaryRef)@{ (id)kCTFontNameAttribute: (id)psName });
    CFArrayRef m = CTFontDescriptorCreateMatchingFontDescriptors(q, NULL);
    printf("name-count: %ld\n", m ? (long)CFArrayGetCount(m) : -1L);
    if (m && CFArrayGetCount(m) > 0) {
        CTFontDescriptorRef d = (CTFontDescriptorRef)CFArrayGetValueAtIndex(m, 0);
        CFStringRef v = (CFStringRef)CTFontDescriptorCopyAttribute(d, kCTFontNameAttribute);
        printString("name-ps", v); if (v) CFRelease(v);
        v = (CFStringRef)CTFontDescriptorCopyAttribute(d, kCTFontFamilyNameAttribute);
        printString("name-family", v); if (v) CFRelease(v);
        CFURLRef u = (CFURLRef)CTFontDescriptorCopyAttribute(d, kCTFontURLAttribute);
        CFStringRef us = u ? CFURLGetString(u) : NULL;
        printf("name-url-suffix: %d\n", us && CFStringHasSuffix(us, CFSTR("/Inter-Medium.ttf")) ? 1 : 0);
        if (u) CFRelease(u);
        CFDictionaryRef attrs = CTFontDescriptorCopyAttributes(d);
        printf("name-attrs: %ld\n", attrs ? (long)CFDictionaryGetCount(attrs) : -1L);
        if (attrs) CFRelease(attrs);
    }
    if (m) CFRelease(m);
    CFRelease(q);

    MARK("family-match");
    q = makeDesc((CFDictionaryRef)@{ (id)kCTFontFamilyNameAttribute: (id)famName });
    m = CTFontDescriptorCreateMatchingFontDescriptors(q, NULL);
    printf("fam-count: %ld\n", m ? (long)CFArrayGetCount(m) : -1L);
    printString("fam-ps", m && CFArrayGetCount(m) > 0 ? (CFStringRef)CTFontDescriptorCopyAttribute((CTFontDescriptorRef)CFArrayGetValueAtIndex(m, 0), kCTFontNameAttribute) : NULL);
    if (m) CFRelease(m);
    CFRelease(q);

    MARK("family-name-match");
    q = makeDesc((CFDictionaryRef)@{ (id)kCTFontFamilyNameAttribute: (id)famName, (id)kCTFontNameAttribute: (id)psName });
    m = CTFontDescriptorCreateMatchingFontDescriptors(q, NULL);
    printf("famname-count: %ld\n", m ? (long)CFArrayGetCount(m) : -1L);
    if (m) CFRelease(m);
    CFRelease(q);

    MARK("empty-match");
    q = makeDesc((CFDictionaryRef)@{});
    m = CTFontDescriptorCreateMatchingFontDescriptors(q, NULL);
    printf("empty-nonnull: %d\n", m != NULL ? 1 : 0);
    printf("empty-has-ps: %d\n", hasPS(m, psName));
    printf("empty-all-attrs1: %d\n", allAttrCount(m, 1));
    if (m) CFRelease(m);
    CFRelease(q);

    MARK("other-matches");
    q = makeDesc((CFDictionaryRef)@{ (id)kCTFontFamilyNameAttribute: @"NoSuchFamilyF108" });
    m = CTFontDescriptorCreateMatchingFontDescriptors(q, NULL);
    printf("unknown-family-null: %d\n", m == NULL ? 1 : 0);
    if (m) CFRelease(m);
    CFRelease(q);
    printf("null-desc-null: %d\n", CTFontDescriptorCreateMatchingFontDescriptors(NULL, NULL) == NULL ? 1 : 0);

    MARK("available-collection");
    CTFontCollectionRef avail = CTFontCollectionCreateFromAvailableFonts(NULL);
    CFArrayRef am = avail ? CTFontCollectionCreateMatchingFontDescriptors(avail) : NULL;
    printf("avail-nonnull: %d\n", am != NULL ? 1 : 0);
    printf("avail-has-ps: %d\n", hasPS(am, psName));
    printf("avail-all-attrs1: %d\n", allAttrCount(am, 1));
    if (am) CFRelease(am);
    if (avail) CFRelease(avail);

    MARK("collection-query");
    q = makeDesc((CFDictionaryRef)@{ (id)kCTFontFamilyNameAttribute: (id)famName });
    CFArrayRef qa = oneDesc(q);
    CTFontCollectionRef coll = CTFontCollectionCreateWithFontDescriptors(qa, NULL);
    CFArrayRef cm = coll ? CTFontCollectionCreateMatchingFontDescriptors(coll) : NULL;
    printf("coll-fam-count: %ld\n", cm ? (long)CFArrayGetCount(cm) : -1L);
    printString("coll-fam-ps", cm && CFArrayGetCount(cm) > 0 ? (CFStringRef)CTFontDescriptorCopyAttribute((CTFontDescriptorRef)CFArrayGetValueAtIndex(cm, 0), kCTFontNameAttribute) : NULL);
    if (cm) CFRelease(cm);
    CFArrayRef fm = coll ? CTFontCollectionCreateMatchingFontDescriptorsForFamily(coll, famName, NULL) : NULL;
    printf("coll-forfamily-count: %ld\n", fm ? (long)CFArrayGetCount(fm) : -1L);
    if (fm) CFRelease(fm);
    fm = coll ? CTFontCollectionCreateMatchingFontDescriptorsForFamily(coll, CFSTR("NoSuchFamilyF108"), NULL) : NULL;
    printf("coll-forfamily-nomatch-null: %d\n", fm == NULL);
    if (fm) CFRelease(fm);

    MARK("collection-forfamily-replaces-query");
    CTFontDescriptorRef nq = makeDesc((CFDictionaryRef)@{ (id)kCTFontNameAttribute: (id)psName });
    CFArrayRef nqa = oneDesc(nq);
    CTFontCollectionRef ncoll = CTFontCollectionCreateWithFontDescriptors(nqa, NULL);
    fm = ncoll ? CTFontCollectionCreateMatchingFontDescriptorsForFamily(ncoll, famName, NULL) : NULL;
    printf("coll-forfamily-from-name-count: %ld\n", fm ? (long)CFArrayGetCount(fm) : -1L);
    if (fm) CFRelease(fm);
    if (ncoll) CFRelease(ncoll);
    if (nqa) CFRelease(nqa);
    if (nq) CFRelease(nq);

    MARK("collection-no-dedupe");
    CTFontDescriptorRef dupq[2] = { q, q };
    CFArrayRef dupqa = CFArrayCreate(NULL, (const void **)dupq, 2, &kCFTypeArrayCallBacks);
    CTFontCollectionRef dupcoll = CTFontCollectionCreateWithFontDescriptors(dupqa, NULL);
    cm = dupcoll ? CTFontCollectionCreateMatchingFontDescriptors(dupcoll) : NULL;
    printf("coll-two-same-query-count: %ld\n", cm ? (long)CFArrayGetCount(cm) : -1L);
    if (cm) CFRelease(cm);
    if (dupcoll) CFRelease(dupcoll);
    if (dupqa) CFRelease(dupqa);

    MARK("collection-exclusion");
    CTMutableFontCollectionRef mc = coll ? CTFontCollectionCreateMutableCopy(coll) : NULL;
    CTFontDescriptorRef x = makeDesc((CFDictionaryRef)@{ (id)kCTFontNameAttribute: (id)psName });
    CFArrayRef xa = oneDesc(x);
    if (mc) CTFontCollectionSetExclusionDescriptors(mc, xa);
    cm = mc ? CTFontCollectionCreateMatchingFontDescriptors(mc) : NULL;
    printf("coll-excl-name-count: %ld\n", cm ? (long)CFArrayGetCount(cm) : -1L);
    if (cm) CFRelease(cm);
    if (xa) CFRelease(xa);
    if (x) CFRelease(x);
    if (mc) CFRelease(mc);
    mc = coll ? CTFontCollectionCreateMutableCopy(coll) : NULL;
    x = makeDesc((CFDictionaryRef)@{ (id)kCTFontFamilyNameAttribute: (id)famName });
    xa = oneDesc(x);
    if (mc) CTFontCollectionSetExclusionDescriptors(mc, xa);
    cm = mc ? CTFontCollectionCreateMatchingFontDescriptors(mc) : NULL;
    printf("coll-excl-family-count: %ld\n", cm ? (long)CFArrayGetCount(cm) : -1L);
    if (cm) CFRelease(cm);
    if (xa) CFRelease(xa);
    if (x) CFRelease(x);
    if (mc) CFRelease(mc);

    MARK("collection-forfamily-excluded");
    mc = coll ? CTFontCollectionCreateMutableCopy(coll) : NULL;
    x = makeDesc((CFDictionaryRef)@{ (id)kCTFontNameAttribute: (id)psName });
    xa = oneDesc(x);
    if (mc) CTFontCollectionSetExclusionDescriptors(mc, xa);
    fm = mc ? CTFontCollectionCreateMatchingFontDescriptorsForFamily(mc, famName, NULL) : NULL;
    printf("coll-forfamily-excluded-null: %d count: %ld\n", fm == NULL, fm ? (long)CFArrayGetCount(fm) : -1L);
    if (fm) CFRelease(fm);
    if (xa) CFRelease(xa);
    if (x) CFRelease(x);
    if (mc) CFRelease(mc);

    MARK("collection-null-query");
    CTFontCollectionRef emptyColl = CTFontCollectionCreateWithFontDescriptors(NULL, NULL);
    cm = emptyColl ? CTFontCollectionCreateMatchingFontDescriptors(emptyColl) : NULL;
    printf("coll-null-query-null: %d\n", cm == NULL ? 1 : 0);
    if (cm) CFRelease(cm);
    if (emptyColl) CFRelease(emptyColl);

    MARK("collection-copy-attribute");
    CFArrayRef names = coll ? CTFontCollectionCopyFontAttribute(coll, kCTFontNameAttribute, kCTFontCollectionCopyDefaultOptions) : NULL;
    printf("copyattr-default: %ld\n", names ? (long)CFArrayGetCount(names) : -1L);
    if (names) CFRelease(names);
    names = coll ? CTFontCollectionCopyFontAttribute(coll, kCTFontNameAttribute, kCTFontCollectionCopyUnique) : NULL;
    printf("copyattr-unique: %ld\n", names ? (long)CFArrayGetCount(names) : -1L);
    if (names) CFRelease(names);
    names = coll ? CTFontCollectionCopyFontAttribute(coll, kCTFontNameAttribute, kCTFontCollectionCopyStandardSort) : NULL;
    printf("copyattr-sorted: %ld\n", names ? (long)CFArrayGetCount(names) : -1L);
    printString("copyattr-sorted-ps", names && CFArrayGetCount(names) > 0 ? (CFStringRef)CFArrayGetValueAtIndex(names, 0) : NULL);
    if (names) CFRelease(names);
    if (coll) CFRelease(coll);
    if (qa) CFRelease(qa);
    if (q) CFRelease(q);

    MARK("unregister");
    printf("unreg-ok: %d\n", CTFontManagerUnregisterFontsForURL(url, kCTFontManagerScopeProcess, NULL) ? 1 : 0);
    alarm(0);
    return 0;
}
