#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>

static CFStringRef mkstr(const char *c) {
    return CFStringCreateWithCString(NULL, c, kCFStringEncodingUTF8);
}

static void pstr(CFStringRef s) {
    if (!s) { printf("(null)"); return; }
    char buf[512];
    if (CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) printf("%s", buf);
    else printf("<unconv>");
}

static void prange(CFRange r) {
    if (r.location == kCFNotFound) { printf("NF"); return; }
    printf("%ld,%ld", (long)r.location, (long)r.length);
}

static CFDictionaryRef makeattrs(const char *a, const char *b) {
    CFStringRef keys[2], vals[2];
    int n = 0;
    if (a) { keys[n] = mkstr("kA"); vals[n++] = mkstr(a); }
    if (b) { keys[n] = mkstr("kB"); vals[n++] = mkstr(b); }
    CFDictionaryRef d = CFDictionaryCreate(NULL, (const void **)keys, (const void **)vals, n,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    for (int i = 0; i < n; i++) { CFRelease(keys[i]); CFRelease(vals[i]); }
    return d;
}

static void dump(const char *tag, CFAttributedStringRef a) {
    CFIndex n = CFAttributedStringGetLength(a);
    printf("%s len=%ld str=", tag, (long)n);
    pstr(CFAttributedStringGetString(a));
    printf("\n");
    CFIndex i = 0;
    while (i < n) {
        CFRange eff;
        CFDictionaryRef d = CFAttributedStringGetAttributesAndLongestEffectiveRange(a, i, CFRangeMake(i, n - i), &eff);
        printf("%s run ", tag);
        prange(eff);
        const char *names[3] = { "kA", "kB", "kC" };
        for (int k = 0; k < 3; k++) {
            CFStringRef key = mkstr(names[k]);
            CFTypeRef v = CFDictionaryGetValue(d, key);
            printf(" %s=", names[k]);
            if (v && CFGetTypeID(v) == CFStringGetTypeID()) pstr(v);
            else if (v) printf("<nonstr>");
            else printf("-");
            CFRelease(key);
        }
        printf("\n");
        if (eff.length <= 0) break;
        i = eff.location + eff.length;
    }
}

int main(void) {
    @autoreleasepool {
        CFStringRef str = mkstr("Hello, world");
        CFDictionaryRef at = makeattrs("A", "B");
        CFAttributedStringRef a = CFAttributedStringCreate(NULL, str, at);
        printf("typeid nonzero=%d match=%d notstring=%d\n",
            CFAttributedStringGetTypeID() != 0,
            CFGetTypeID(a) == CFAttributedStringGetTypeID(),
            CFAttributedStringGetTypeID() != CFStringGetTypeID());
        printf("stringEqual=%d\n", CFEqual(CFAttributedStringGetString(a), str));
        dump("base", a);

        CFRange eff = CFRangeMake(-7, -7);
        CFDictionaryRef got = CFAttributedStringGetAttributes(a, 3, &eff);
        CFStringRef ka = mkstr("kA");
        printf("attrs count=%ld kA=", (long)CFDictionaryGetCount(got));
        pstr(CFDictionaryGetValue(got, ka));
        printf(" effContains=%d\n", eff.location <= 3 && 3 < eff.location + eff.length);

        eff = CFRangeMake(-7, -7);
        CFTypeRef v = CFAttributedStringGetAttribute(a, 3, ka, &eff);
        printf("attr kA=");
        pstr(v);
        printf(" effContains=%d\n", eff.location <= 3 && 3 < eff.location + eff.length);
        CFStringRef kz = mkstr("kZ");
        printf("attrMissing=%d\n", CFAttributedStringGetAttribute(a, 3, kz, NULL) == NULL);

        CFMutableAttributedStringRef m = CFAttributedStringCreateMutableCopy(NULL, 0, a);
        CFStringRef kc = mkstr("kC");
        CFStringRef vc = mkstr("C");
        CFStringRef va2 = mkstr("A2");
        CFStringRef kb = mkstr("kB");
        CFAttributedStringSetAttribute(m, CFRangeMake(2, 3), kc, vc);
        CFAttributedStringSetAttribute(m, CFRangeMake(5, 4), ka, va2);
        CFAttributedStringRemoveAttribute(m, CFRangeMake(0, 2), kb);
        dump("mut", m);

        CFRange longest = CFRangeMake(-7, -7);
        got = CFAttributedStringGetAttributesAndLongestEffectiveRange(m, 3, CFRangeMake(0, 5), &longest);
        printf("longest ");
        prange(longest);
        printf(" count=%ld kC=", (long)CFDictionaryGetCount(got));
        pstr(CFDictionaryGetValue(got, kc));
        printf("\n");

        CFStringRef rep = mkstr("XY");
        CFAttributedStringReplaceString(m, CFRangeMake(1, 2), rep);
        dump("replaced", m);

        CFAttributedStringRef sub = CFAttributedStringCreateWithSubstring(NULL, a, CFRangeMake(2, 6));
        dump("sub", sub);

        CFAttributedStringRef cp = CFAttributedStringCreateCopy(NULL, sub);
        dump("copy", cp);

        CFAttributedStringReplaceAttributedString(m, CFRangeMake(2, 2), sub);
        dump("replattr", m);

        CFMutableStringRef ms = CFAttributedStringGetMutableString(m);
        printf("mutstring nonnull=%d mutable=%d\n", ms != NULL,
            ms != NULL && CFStringGetLength(ms) == CFAttributedStringGetLength(m));
        if (ms) {
            CFStringAppend(ms, mkstr("!!"));
            dump("append", m);
        }

        CFAttributedStringBeginEditing(m);
        CFAttributedStringBeginEditing(m);
        CFAttributedStringSetAttribute(m, CFRangeMake(0, 2), kb, mkstr("BB"));
        CFAttributedStringEndEditing(m);
        dump("editing1", m);
        CFAttributedStringEndEditing(m);
        dump("editing2", m);

        CFMutableAttributedStringRef empty = CFAttributedStringCreateMutable(NULL, 0);
        dump("empty", empty);

        CFAttributedStringReplaceString(empty, CFRangeMake(0, 0), mkstr("abc"));
        CFAttributedStringSetAttribute(empty, CFRangeMake(1, 1), ka, mkstr("E"));
        dump("emptyfill", empty);
    }
    return 0;
}
