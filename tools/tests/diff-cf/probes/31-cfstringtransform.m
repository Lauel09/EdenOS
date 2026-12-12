#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>

static void pstring(const char *tag, CFStringRef s) {
    char buf[256] = "(null)";
    if (s) CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s=[%s]\n", tag, buf);
}

static void apply(const char *tag, CFStringRef transform, const char *utf8) {
    CFStringRef s = CFStringCreateWithCString(NULL, utf8, kCFStringEncodingUTF8);
    CFMutableStringRef m = CFStringCreateMutableCopy(NULL, 0, s);
    Boolean ok = CFStringTransform(m, NULL, transform, false);
    char buf[256] = "";
    CFStringGetCString(m, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s ok=%d => [%s]\n", tag, ok, buf);
    CFRelease(m);
    CFRelease(s);
}

int main(void) {
    @autoreleasepool {
        pstring("StripCombiningMarks", kCFStringTransformStripCombiningMarks);
        pstring("ToLatin", kCFStringTransformToLatin);
        pstring("FullwidthHalfwidth", kCFStringTransformFullwidthHalfwidth);
        pstring("LatinKatakana", kCFStringTransformLatinKatakana);
        pstring("LatinHiragana", kCFStringTransformLatinHiragana);
        pstring("HiraganaKatakana", kCFStringTransformHiraganaKatakana);
        pstring("MandarinLatin", kCFStringTransformMandarinLatin);
        pstring("LatinHangul", kCFStringTransformLatinHangul);
        pstring("LatinArabic", kCFStringTransformLatinArabic);
        pstring("LatinHebrew", kCFStringTransformLatinHebrew);
        pstring("LatinThai", kCFStringTransformLatinThai);
        pstring("LatinCyrillic", kCFStringTransformLatinCyrillic);
        pstring("LatinGreek", kCFStringTransformLatinGreek);
        pstring("ToXMLHex", kCFStringTransformToXMLHex);
        pstring("ToUnicodeName", kCFStringTransformToUnicodeName);
        pstring("StripDiacritics", kCFStringTransformStripDiacritics);

        apply("marks-accent", kCFStringTransformStripCombiningMarks, "caf\xc3\xa9 na\xc3\xafve");
        apply("latin-greek", kCFStringTransformToLatin, "\xce\xb1\xce\xb2\xce\xb3");
        apply("latin-hanzi", kCFStringTransformToLatin, "\xe6\xbc\xa2\xe5\xad\x97");
        apply("fullwidth", kCFStringTransformFullwidthHalfwidth, "\xef\xbc\xa1\xef\xbc\xa2\xef\xbc\xa3");
        apply("katakana", kCFStringTransformLatinKatakana, "katakana");
        apply("hiragana", kCFStringTransformLatinHiragana, "hiragana");
        apply("hira-kata", kCFStringTransformHiraganaKatakana, "\xe3\x81\x82\xe3\x81\x84");
        apply("hangul", kCFStringTransformLatinHangul, "hangul");
        apply("arabic", kCFStringTransformLatinArabic, "arabic");
        apply("hebrew", kCFStringTransformLatinHebrew, "hebrew");
        apply("thai", kCFStringTransformLatinThai, "thai");
        apply("cyrillic", kCFStringTransformLatinCyrillic, "privet");
        apply("greek", kCFStringTransformLatinGreek, "greek");
        apply("xmlhex", kCFStringTransformToXMLHex, "a\xc3\xa9z");
        apply("unicodename", kCFStringTransformToUnicodeName, "a\xc3\xa9");
        apply("stripdia", kCFStringTransformStripDiacritics, "caf\xc3\xa9");
        apply("mandarin", kCFStringTransformMandarinLatin, "\xe6\xbc\xa2\xe5\xad\x97");
        apply("icu-id", CFSTR("Latin-ASCII"), "caf\xc3\xa9");

        CFMutableStringRef m = CFStringCreateMutableCopy(NULL, 0, CFSTR("ab \xce\xb1\xce\xb2\xce\xb3 cd"));
        CFRange r = CFRangeMake(3, 3);
        Boolean ok = CFStringTransform(m, &r, kCFStringTransformToLatin, false);
        char buf[128] = "";
        CFStringGetCString(m, buf, sizeof(buf), kCFStringEncodingUTF8);
        printf("range ok=%d range=%ld,%ld => [%s]\n", ok, (long)r.location, (long)r.length, buf);
        ok = CFStringTransform(m, NULL, CFSTR("Bogus-Transform"), false);
        CFStringGetCString(m, buf, sizeof(buf), kCFStringEncodingUTF8);
        printf("bogus ok=%d => [%s]\n", ok, buf);
        ok = CFStringTransform(m, NULL, CFSTR("Latin-Greek"), false);
        CFStringGetCString(m, buf, sizeof(buf), kCFStringEncodingUTF8);
        printf("latin-greek ok=%d => [%s]\n", ok, buf);
        ok = CFStringTransform(m, NULL, CFSTR("Latin-Greek"), true);
        CFStringGetCString(m, buf, sizeof(buf), kCFStringEncodingUTF8);
        printf("reverse ok=%d => [%s]\n", ok, buf);
        CFRelease(m);
    }
    return 0;
}
