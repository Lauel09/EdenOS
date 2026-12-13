// SPDX-License-Identifier: MPL-2.0
// f19-hyph: hyphenation semantics that do not depend on linguistic pattern
// data: locales the host reports as unavailable and out-of-range indexes.
// The host golden is committed beside this file; en_US hyphenation points
// are a documented divergence (no pattern data in this tree).
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

static void show(const char *tag, CFStringRef s, CFIndex loc, CFRange limit,
                 CFLocaleRef l) {
    UTF32Char ch = 0xFFFF;
    CFIndex r = CFStringGetHyphenationLocationBeforeIndex(s, loc, limit, 0, l, &ch);
    printf("%s loc=%ld -> %ld ch=%u\n", tag, (long)loc, (long)r, (unsigned)ch);
}

int main(void) {
    CFLocaleRef c = CFLocaleCreate(NULL, CFSTR("C"));
    CFLocaleRef ja = CFLocaleCreate(NULL, CFSTR("ja_JP"));
    CFStringRef s = CFStringCreateWithCString(NULL, "representation",
                                             kCFStringEncodingUTF8);
    CFStringRef empty = CFStringCreateWithCString(NULL, "",
                                                 kCFStringEncodingUTF8);
    printf("AVAIL-C %d\n", (int)CFStringIsHyphenationAvailableForLocale(c));
    printf("AVAIL-ja %d\n", (int)CFStringIsHyphenationAvailableForLocale(ja));
    show("NEG", s, -1, CFRangeMake(0, 14), c);
    show("OOR", s, 99, CFRangeMake(0, 14), c);
    show("EMPTY", empty, 0, CFRangeMake(0, 0), c);
    CFRelease(empty);
    CFRelease(s);
    CFRelease(ja);
    CFRelease(c);
    printf("F19-HYPH-DONE\n");
    return 0;
}
