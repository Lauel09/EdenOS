// SPDX-License-Identifier: MPL-2.0
// CF-only survey: CFString encoding/compare/find/mutate edge cases.
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>

static void pr(const char *tag, CFStringRef s) {
    if (!s) { printf("%s NULL\n", tag); return; }
    char buf[256];
    Boolean ok = CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s ok=%d len=%ld [%s]\n", tag, ok, (long)CFStringGetLength(s), ok ? buf : "(noconv)");
}

static void bytesCase(const char *tag, const UInt8 *b, CFIndex n, CFStringEncoding enc) {
    CFStringRef s = CFStringCreateWithBytes(NULL, b, n, enc, false);
    pr(tag, s);
    if (s) {
        UInt8 out[64]; CFIndex used = 0; UInt8 loss = '?';
        CFStringEncoding e2 = (enc == kCFStringEncodingUTF8) ? kCFStringEncodingUTF16LE : kCFStringEncodingUTF8;
        CFIndex got = CFStringGetBytes(s, CFRangeMake(0, CFStringGetLength(s)), e2, loss, false, out, sizeof(out), &used);
        printf("%s getbytes enc=%u got=%ld used=%ld", tag, (unsigned)e2, (long)got, (long)used);
        for (CFIndex i = 0; i < used && i < 16; i++) printf(" %02x", out[i]);
        printf("\n");
    }
    if (s) CFRelease(s);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    bytesCase("utf8.ascii", (const UInt8 *)"hello", 5, kCFStringEncodingUTF8);
    bytesCase("utf8.2byte", (const UInt8 *)"caf\xc3\xa9", 5, kCFStringEncodingUTF8);
    bytesCase("utf8.4byte", (const UInt8 *)"a\xf0\x9f\x98\x80z", 6, kCFStringEncodingUTF8);
    bytesCase("utf8.bad", (const UInt8 *)"a\xffz", 3, kCFStringEncodingUTF8);
    bytesCase("utf8.overlong", (const UInt8 *)"\xc0\xaf", 2, kCFStringEncodingUTF8);
    bytesCase("utf8.truncated", (const UInt8 *)"a\xe2\x82", 3, kCFStringEncodingUTF8);
    bytesCase("utf16be.odd", (const UInt8 *)"\x00a\x00", 3, kCFStringEncodingUTF16BE);
    bytesCase("utf16be.surrogate", (const UInt8 *)"\xd8\x00\x00a", 4, kCFStringEncodingUTF16BE);
    bytesCase("utf16be.lone", (const UInt8 *)"\xd8\x00\xd8\x01", 4, kCFStringEncodingUTF16BE);
    bytesCase("utf32.invalid", (const UInt8 *)"\x00\x11\x00\x00", 4, kCFStringEncodingUTF32LE);
    bytesCase("macroman", (const UInt8 *)"\x8e\xa5", 2, kCFStringEncodingMacRoman);
    bytesCase("latin1", (const UInt8 *)"\xe9\xff", 2, kCFStringEncodingISOLatin1);
    bytesCase("empty", (const UInt8 *)"", 0, kCFStringEncodingUTF8);

    CFStringEncoding encs[] = { kCFStringEncodingUTF8, kCFStringEncodingUTF16, kCFStringEncodingUTF16BE,
        kCFStringEncodingUTF32, kCFStringEncodingMacRoman, kCFStringEncodingISOLatin1,
        kCFStringEncodingShiftJIS, kCFStringEncodingEUC_JP, kCFStringEncodingGB_18030_2000,
        kCFStringEncodingWindowsLatin1, kCFStringEncodingNonLossyASCII, kCFStringEncodingMacJapanese };
    for (unsigned i = 0; i < sizeof(encs)/sizeof(encs[0]); i++) {
        CFStringEncoding e = encs[i];
        CFStringRef iana = CFStringGetNameOfEncoding(e);
        char ib[64] = "(null)";
        if (iana) { CFStringGetCString(iana, ib, sizeof(ib), kCFStringEncodingUTF8); CFRelease(iana); }
        printf("enc %u avail=%d iana=%s ns=%lu\n", (unsigned)e, CFStringIsEncodingAvailable(e),
               ib, (unsigned long)CFStringConvertEncodingToNSStringEncoding(e));
    }
    printf("ianaName UTF8=%s\n", CFStringConvertIANACharSetNameToEncoding(CFSTR("utf-8")) == kCFStringEncodingUTF8 ? "yes" : "no");
    printf("ianaName bogus=%zu\n", (size_t)CFStringConvertIANACharSetNameToEncoding(CFSTR("x-bogus")));

    CFStringRef s = CFSTR("Hello World hello");
    CFRange r = CFStringFind(s, CFSTR("hello"), 0);
    printf("find exact %ld %ld\n", (long)r.location, (long)r.length);
    r = CFStringFind(s, CFSTR("hello"), kCFCompareCaseInsensitive);
    printf("find ci %ld %ld\n", (long)r.location, (long)r.length);
    r = CFStringFind(s, CFSTR("hello"), kCFCompareBackwards | kCFCompareCaseInsensitive);
    printf("find back %ld %ld\n", (long)r.location, (long)r.length);
    r = CFStringFind(s, CFSTR("Hello"), kCFCompareAnchored);
    printf("find anch %ld %ld\n", (long)r.location, (long)r.length);
    printf("rangeOfStr %ld\n", (long)CFStringFindWithOptions(s, CFSTR("o"), CFRangeMake(5, 10), 0, &r));
    printf("cmp ci=%ld cs=%ld num=%ld\n", (long)CFStringCompare(CFSTR("a10"), CFSTR("A2"), kCFCompareCaseInsensitive),
           (long)CFStringCompare(CFSTR("a"), CFSTR("A"), 0),
           (long)CFStringCompare(CFSTR("a10"), CFSTR("a2"), kCFCompareNumerically));
    printf("hasPrefix %d %d\n", (int)CFStringHasPrefix(s, CFSTR("Hello")), (int)CFStringHasSuffix(s, CFSTR("hello")));
    printf("charAt %u first %u last %u\n", (unsigned)CFStringGetCharacterAtIndex(s, 4), (unsigned)CFStringGetCharacterAtIndex(s, 0),
           (unsigned)CFStringGetCharacterAtIndex(s, CFStringGetLength(s)-1));

    pr("upper", CFStringCreateWithCString(NULL, "Stra\xc3\x9f" "e", kCFStringEncodingUTF8));
    CFMutableStringRef m = CFStringCreateMutableCopy(NULL, 0, CFSTR("Stra\xc3\x9f" "e"));
    CFStringUppercase(m, NULL); pr("m.upper", m);
    CFStringLowercase(m, NULL); pr("m.lower", m);
    CFStringCapitalize(m, NULL); pr("m.capitalize", m);

    CFStringRef nfd = CFStringCreateWithCString(NULL, "e\xcc\x81", kCFStringEncodingUTF8);
    CFMutableStringRef mn = CFStringCreateMutableCopy(NULL, 0, nfd);
    CFStringNormalize(mn, kCFStringNormalizationFormC); pr("nfc", mn);
    CFMutableStringRef mn2 = CFStringCreateMutableCopy(NULL, 0, CFSTR("\xc3\xa9"));
    CFStringNormalize(mn2, kCFStringNormalizationFormD); pr("nfd", mn2);
    CFMutableStringRef fold = CFStringCreateMutableCopy(NULL, 0, CFSTR("Stra\xc3\x9f" "e"));
    CFStringFold(fold, kCFCompareCaseInsensitive | kCFCompareDiacriticInsensitive, NULL); pr("fold", fold);

    printf("cmp width=%ld\n", (long)CFStringCompare(CFSTR("\xef\xbd\x81"), CFSTR("a"), kCFCompareWidthInsensitive));
    printf("cmp diacritic=%ld\n", (long)CFStringCompare(CFSTR("\xc3\xa9"), CFSTR("e"), kCFCompareDiacriticInsensitive));

    CFMutableStringRef e = CFStringCreateMutable(NULL, 0);
    CFStringAppend(e, CFSTR("abcdef"));
    CFStringInsert(e, 2, CFSTR("XY"));
    CFStringDelete(e, CFRangeMake(0, 2));
    CFStringReplace(e, CFRangeMake(1, 2), CFSTR("QQ"));
    CFStringPad(e, CFSTR("."), 12, 0);
    pr("edited", e);
    CFStringTrim(e, CFSTR(". ")); pr("trimmed", e);
    CFStringTrimWhitespace(e); pr("trimws", e);
    CFStringAppendFormat(e, NULL, CFSTR("[%d|%s|%.2f]"), 7, "s", 1.5); pr("appendfmt", e);
    CFStringFindAndReplace(e, CFSTR("Q"), CFSTR("zz"), CFRangeMake(0, CFStringGetLength(e)), 0); pr("findreplace", e);

    UInt8 ext[32]; UInt8 loss = '?';
    CFIndex n = CFStringGetBytes(CFSTR("\xc3\xa9\xf0\x9f\x98\x80"), CFRangeMake(0, 2), kCFStringEncodingISOLatin1, loss, true, ext, sizeof(ext), NULL);
    printf("latin1.loss n=%ld %02x %02x\n", (long)n, ext[0], ext[1]);
    n = CFStringGetBytes(CFSTR("\xc3\xa9"), CFRangeMake(0, 1), kCFStringEncodingISOLatin1, loss, false, ext, sizeof(ext), NULL);
    printf("latin1.noloss n=%ld\n", (long)n);
    CFStringRef extRep = CFStringCreateExternalRepresentation(NULL, CFSTR("\xc3\xa9"), kCFStringEncodingISOLatin1, loss);
    printf("extrep %p\n", extRep);
    if (extRep) CFRelease(extRep);

    char fs[64];
    Boolean fok = CFStringGetFileSystemRepresentation(CFSTR("/tmp/a b"), fs, sizeof(fs));
    printf("fsrep %d [%s]\n", fok, fs);
    CFStringRef fromfs = CFStringCreateWithFileSystemRepresentation(NULL, "/tmp/x y");
    pr("fromfs", fromfs);

    printf("nocopy eq=%d\n", (int)(CFStringCreateWithCStringNoCopy(NULL, "abc", kCFStringEncodingUTF8, kCFAllocatorNull) != NULL));

    CFMutableStringRef big = CFStringCreateMutable(NULL, 0);
    for (int i = 0; i < 100; i++) CFStringAppend(big, CFSTR("0123456789"));
    printf("big len=%ld\n", (long)CFStringGetLength(big));
    printf("big hash=%lu eqsame=%d\n", (unsigned long)CFHash(big), (int)CFEqual(big, big));
    return 0;
}
