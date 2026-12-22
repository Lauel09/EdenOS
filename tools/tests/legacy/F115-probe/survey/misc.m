// SPDX-License-Identifier: MPL-2.0
// CF-only survey: locale/formatters/timezone/calendar/charset/tokenizer/uuid/bundle.
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>

static void prStr(const char *tag, CFStringRef s) {
    if (!s) { printf("%s NULL\n", tag); return; }
    char b[256] = {0};
    Boolean ok = CFStringGetCString(s, b, sizeof(b), kCFStringEncodingUTF8);
    printf("%s ok=%d [%s]\n", tag, ok, ok ? b : "?");
}
static CFStringRef mk(const char *s) {
    return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8);
}
static void fmtCase(CFDateFormatterRef df, double t) {
    CFStringRef s = CFDateFormatterCreateStringWithAbsoluteTime(NULL, df, t);
    prStr("  date", s);
    if (s) CFRelease(s);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    double t = 978307200.0; /* 2001-01-01T00:00:00Z */

    CFLocaleRef loc = CFLocaleCreate(NULL, CFSTR("en_US"));
    printf("locale=%d\n", loc != NULL);
    prStr("loc.id", CFLocaleGetIdentifier(loc));
    prStr("loc.name", CFLocaleCopyDisplayNameForPropertyValue(loc, kCFLocaleIdentifier, CFSTR("en_US")));
    CFTypeRef dv = CFLocaleGetValue(loc, kCFLocaleDecimalSeparator);
    printf("loc.decsep type=%d\n", dv ? (int)CFStringGetCharacterAtIndex(dv, 0) : -1);

    CFDateFormatterRef df = CFDateFormatterCreate(NULL, loc, kCFDateFormatterShortStyle, kCFDateFormatterNoStyle);
    prStr("date.short", CFDateFormatterCreateStringWithAbsoluteTime(NULL, df, t));
    prStr("date.full", CFDateFormatterCreateStringWithAbsoluteTime(NULL,
        CFDateFormatterCreate(NULL, loc, kCFDateFormatterFullStyle, kCFDateFormatterFullStyle), t));
    printf("date.tzname="); { CFTypeRef tzp = CFDateFormatterCopyProperty(df, kCFDateFormatterTimeZone);
        if (tzp && CFGetTypeID(tzp) == CFTimeZoneGetTypeID()) prStr("", CFTimeZoneGetName((CFTimeZoneRef)tzp));
        else printf("type=%lu\n", tzp ? (unsigned long)CFGetTypeID(tzp) : 0); if (tzp) CFRelease(tzp); }
    CFDateFormatterRef df2 = CFDateFormatterCreate(NULL, loc, kCFDateFormatterNoStyle, kCFDateFormatterNoStyle);
    CFDateFormatterSetFormat(df2, CFSTR("yyyy-MM-dd HH:mm:ss ZZZ"));
    fmtCase(df2, t);
    CFDateRef parsed = CFDateFormatterCreateDateFromString(NULL, df2, CFSTR("2001-02-03 04:05:06 GMT"), NULL);
    printf("date.parse=%d %.0f\n", parsed != NULL, parsed ? CFDateGetAbsoluteTime(parsed) : -1.0);
    if (parsed) CFRelease(parsed);
    printf("date.locale="); prStr("", CFLocaleGetIdentifier(CFDateFormatterGetLocale(df2)));

    CFNumberFormatterRef nf = CFNumberFormatterCreate(NULL, loc, kCFNumberFormatterDecimalStyle);
    prStr("num.dec", CFNumberFormatterCreateStringWithNumber(NULL, nf, CFNumberCreate(NULL, kCFNumberDoubleType, &(double){1234567.891})));
    prStr("num.cur", CFNumberFormatterCreateStringWithNumber(NULL,
        CFNumberFormatterCreate(NULL, loc, kCFNumberFormatterCurrencyStyle), CFNumberCreate(NULL, kCFNumberDoubleType, &(double){1234.5})));
    prStr("num.pct", CFNumberFormatterCreateStringWithNumber(NULL,
        CFNumberFormatterCreate(NULL, loc, kCFNumberFormatterPercentStyle), CFNumberCreate(NULL, kCFNumberDoubleType, &(double){0.25})));
    CFNumberRef np = CFNumberFormatterCreateNumberFromString(NULL, nf, CFSTR("1,234.5"), NULL, 0);
    double nd = -1; if (np) CFNumberGetValue(np, kCFNumberDoubleType, &nd);
    printf("num.parse=%.3f\n", nd);

    CFTimeZoneRef tz = CFTimeZoneCreateWithName(NULL, CFSTR("America/New_York"), false);
    printf("tz=%d\n", tz != NULL);
    if (tz) {
        printf("tz.offset=%d dst=%d\n", (int)CFTimeZoneGetSecondsFromGMT(tz, t), (int)CFTimeZoneIsDaylightSavingTime(tz, t));
        prStr("tz.abbr", CFTimeZoneCopyAbbreviation(tz, t));
        prStr("tz.name", CFTimeZoneGetName(tz));
        CFTimeZoneRef gmt = CFTimeZoneCopySystem();
        prStr("tz.system", CFTimeZoneGetName(gmt));
    }

    CFCalendarRef cal = CFCalendarCreateWithIdentifier(NULL, kCFGregorianCalendar);
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, se = 0;
    CFCalendarDecomposeAbsoluteTime(cal, 1.0e9, "yMdHms", &y, &mo, &d, &h, &mi, &se);
    printf("cal=%d %d %d %d %d %d\n", y, mo, d, h, mi, se);
    printf("cal.range=%ld\n", (long)CFCalendarGetMaximumRangeOfUnit(cal, kCFCalendarUnitDay).length);
    CFOptionFlags bigger = 0;
    CFAbsoluteTime out = 0;
    Boolean added = CFCalendarAddComponents(cal, &out, 0, "d", 40, NULL);
    printf("cal.add=%d\n", added);

    CFCharacterSetRef cs = CFCharacterSetGetPredefined(kCFCharacterSetAlphaNumeric);
    printf("cs.alpha A=%d 5=%d sp=%d\n",
        (int)CFCharacterSetIsLongCharacterMember(cs, 'A'),
        (int)CFCharacterSetIsLongCharacterMember(cs, '5'),
        (int)CFCharacterSetIsLongCharacterMember(cs, ' '));
    CFMutableCharacterSetRef mcs = CFCharacterSetCreateMutableCopy(NULL, cs);
    CFCharacterSetAddCharactersInString(mcs, CFSTR("! "));
    printf("cs.mut ! =%d\n", (int)CFCharacterSetIsLongCharacterMember(mcs, '!'));
    CFCharacterSetRef inv = CFCharacterSetCreateInvertedSet(NULL, mcs);
    printf("cs.inv A=%d ! =%d\n", (int)CFCharacterSetIsLongCharacterMember(inv, 'A'),
        (int)CFCharacterSetIsLongCharacterMember(inv, '!'));

    CFStringRef toks = mk("Hello, world! 42 caf\xc3\xa9");
    CFLocaleRef en = CFLocaleCreate(NULL, CFSTR("en_US"));
    CFStringTokenizerRef tok = CFStringTokenizerCreate(NULL, toks, CFRangeMake(0, CFStringGetLength(toks)),
        kCFStringTokenizerUnitWord, en);
    int ntok = 0;
    char joined[256] = {0};
    while (CFStringTokenizerAdvanceToNextToken(tok) && ntok < 12) {
        CFStringRef w = CFStringTokenizerCopyCurrentTokenAttribute(tok, kCFStringTokenizerAttributeLatinTranscription);
        CFRange r = CFStringTokenizerGetCurrentTokenRange(tok);
        char wb[64] = {0};
        if (w) { CFStringGetCString(w, wb, sizeof(wb), kCFStringEncodingUTF8); CFRelease(w); }
        size_t cur = strlen(joined);
        snprintf(joined + cur, sizeof(joined) - cur, "%d:%ld-%ld:%s|", ntok, (long)r.location, (long)r.length, wb);
        ntok++;
    }
    printf("tok.count=%d [%s]\n", ntok, joined);

    CFUUIDRef u = CFUUIDCreate(NULL);
    CFStringRef us = CFUUIDCreateString(NULL, u);
    printf("uuid.len=%ld str.len=%ld\n", (long)CFUUIDGetUUIDBytes(u).byte8, (long)CFStringGetLength(us));
    CFUUIDRef u2 = CFUUIDCreateFromString(NULL, us);
    printf("uuid.roundtrip=%d\n", u2 && CFEqual(u, u2));

    CFBundleRef mainb = CFBundleGetMainBundle();
    printf("bundle=%d\n", mainb != NULL);
    if (mainb) prStr("bundle.id", CFBundleGetIdentifier(mainb));

    CFArrayRef allLoc = CFLocaleCopyAvailableLocaleIdentifiers();
    printf("locale.avail=%ld\n", allLoc ? (long)CFArrayGetCount(allLoc) : -1);
    CFArrayRef av = CFLocaleCopyCommonISOCurrencyCodes();
    printf("currencies=%ld\n", av ? (long)CFArrayGetCount(av) : -1);
    return 0;
}
