// SPDX-License-Identifier: MPL-2.0
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

typedef struct __CFDateComponents *CFDateComponentsRef;
typedef struct __CFDateInterval *CFDateIntervalRef;
CFTypeID CFDateComponentsGetTypeID(void);
CFDateComponentsRef CFDateComponentsCreate(CFAllocatorRef);
CFDateComponentsRef CFDateComponentsCreateCopy(CFAllocatorRef, CFDateComponentsRef);
CFIndex CFDateComponentsGetValue(CFDateComponentsRef, CFOptionFlags);
void CFDateComponentsSetValue(CFDateComponentsRef, CFOptionFlags, CFIndex);
CFCalendarRef CFDateComponentsCopyCalendar(CFDateComponentsRef);
void CFDateComponentsSetCalendar(CFDateComponentsRef, CFCalendarRef);
CFTimeZoneRef CFDateComponentsCopyTimeZone(CFDateComponentsRef);
void CFDateComponentsSetTimeZone(CFDateComponentsRef, CFTimeZoneRef);
Boolean CFDateComponentsIsLeapMonth(CFDateComponentsRef);
Boolean CFDateComponentsIsLeapMonthSet(CFDateComponentsRef);
Boolean CFDateComponentsIsRepeatedDay(CFDateComponentsRef);
Boolean CFDateComponentsIsRepeatedDaySet(CFDateComponentsRef);
Boolean CFDateComponentsIsValidDate(CFDateComponentsRef);
Boolean CFDateComponentsIsValidDateInCalendar(CFDateComponentsRef, CFCalendarRef);
Boolean CFDateComponentsDateMatchesComponents(CFDateComponentsRef, CFDateRef);
CFDateComponentsRef CFCalendarCreateDateComponentsFromDate(CFAllocatorRef, CFCalendarRef, CFOptionFlags, CFDateRef);
CFDateRef CFCalendarCreateDateFromComponents(CFAllocatorRef, CFCalendarRef, CFDateComponentsRef);
CFIndex CFCalendarGetComponentFromDate(CFCalendarRef, CFOptionFlags, CFDateRef);
CFDateIntervalRef CFDateIntervalCreate(CFAllocatorRef, CFDateRef, CFTimeInterval);
CFDateIntervalRef CFDateIntervalCreateWithEndDate(CFAllocatorRef, CFDateRef, CFDateRef);
CFDateRef CFDateIntervalCopyStartDate(CFDateIntervalRef);
CFDateRef CFDateIntervalCopyEndDate(CFDateIntervalRef);
CFTimeInterval CFDateIntervalGetDuration(CFDateIntervalRef);
CFComparisonResult CFDateIntervalCompare(CFDateIntervalRef, CFDateIntervalRef);
Boolean CFDateIntervalContainsDate(CFDateIntervalRef, CFDateRef);
Boolean CFDateIntervalIntersectsDateInterval(CFDateIntervalRef, CFDateIntervalRef);
CFDateIntervalRef CFDateIntervalCreateIntersectionWithDateInterval(CFAllocatorRef, CFDateIntervalRef, CFDateIntervalRef);

#define NSU (1UL << 15)
#define CALU (1UL << 20)
#define TZU (1UL << 21)
#define LEAPU (1UL << 30)
#define REPU (1UL << 31)

static CFCalendarRef cal;
static CFTimeZoneRef utc;

static void pv(const char *tag, CFDateComponentsRef c, CFOptionFlags u) {
    CFIndex v = CFDateComponentsGetValue(c, u);
    if (v == (CFIndex)INT64_MAX) printf(" %s=U", tag);
    else if (u == NSU) printf(" %s=%ld", tag, (long)(v / 1000));
    else printf(" %s=%ld", tag, (long)v);
}

static void pall(const char *tag, CFDateComponentsRef c) {
    printf("%s", tag);
    pv("era", c, kCFCalendarUnitEra); pv("y", c, kCFCalendarUnitYear);
    pv("yfw", c, kCFCalendarUnitYearForWeekOfYear); pv("q", c, kCFCalendarUnitQuarter);
    pv("mo", c, kCFCalendarUnitMonth); pv("d", c, kCFCalendarUnitDay);
    pv("doy", c, kCFCalendarUnitDayOfYear); pv("h", c, kCFCalendarUnitHour);
    pv("mi", c, kCFCalendarUnitMinute); pv("s", c, kCFCalendarUnitSecond);
    pv("nsus", c, NSU); pv("wd", c, kCFCalendarUnitWeekday);
    pv("wdo", c, kCFCalendarUnitWeekdayOrdinal); pv("wom", c, kCFCalendarUnitWeekOfMonth);
    pv("woy", c, kCFCalendarUnitWeekOfYear); pv("wk", c, (CFOptionFlags)kCFCalendarUnitWeek);
    pv("leap", c, LEAPU); pv("rep", c, REPU);
    printf(" leap=%d/%d rep=%d/%d valid=%d\n",
        CFDateComponentsIsLeapMonth(c), CFDateComponentsIsLeapMonthSet(c),
        CFDateComponentsIsRepeatedDay(c), CFDateComponentsIsRepeatedDaySet(c),
        CFDateComponentsIsValidDate(c));
}

static CFDateComponentsRef mkcomps(void) {
    CFDateComponentsRef c = CFDateComponentsCreate(kCFAllocatorDefault);
    CFDateComponentsSetCalendar(c, cal);
    CFDateComponentsSetTimeZone(c, utc);
    return c;
}

static void sv(CFDateComponentsRef c, CFOptionFlags u, CFIndex v) { CFDateComponentsSetValue(c, u, v); }

static CFDateComponentsRef fullcomps(int withns) {
    CFDateComponentsRef c = mkcomps();
    sv(c, kCFCalendarUnitEra, 1); sv(c, kCFCalendarUnitYear, 2024);
    sv(c, kCFCalendarUnitQuarter, 1); sv(c, kCFCalendarUnitMonth, 2);
    sv(c, kCFCalendarUnitDay, 29); sv(c, kCFCalendarUnitHour, 12);
    sv(c, kCFCalendarUnitMinute, 34); sv(c, kCFCalendarUnitSecond, 56);
    if (withns) sv(c, NSU, 123456789);
    sv(c, kCFCalendarUnitWeekday, 5); sv(c, kCFCalendarUnitWeekdayOrdinal, 5);
    sv(c, kCFCalendarUnitWeekOfMonth, 5); sv(c, kCFCalendarUnitWeekOfYear, 9);
    sv(c, kCFCalendarUnitYearForWeekOfYear, 2024); sv(c, kCFCalendarUnitDayOfYear, 60);
    return c;
}

static void did_tests(CFAbsoluteTime at) {
    CFDateRef d0 = CFDateCreate(kCFAllocatorDefault, at);
    CFDateRef d1 = CFDateCreate(kCFAllocatorDefault, at + 3600);
    CFDateRef d2 = CFDateCreate(kCFAllocatorDefault, at + 1800);
    CFDateRef d4 = CFDateCreate(kCFAllocatorDefault, at + 3601);
    CFDateIntervalRef a = CFDateIntervalCreate(kCFAllocatorDefault, d0, 3600);
    CFDateIntervalRef b = CFDateIntervalCreateWithEndDate(kCFAllocatorDefault, d0, d1);
    CFDateIntervalRef cc = CFDateIntervalCreate(kCFAllocatorDefault, d2, 3600);
    CFDateIntervalRef e = CFDateIntervalCreate(kCFAllocatorDefault, d0, 7200);
    CFDateRef s = CFDateIntervalCopyStartDate(a);
    CFDateRef en = CFDateIntervalCopyEndDate(a);
    printf("DI dur=%.1f bd=%.1f start=%.1f end=%.1f typeok=%d\n",
        CFDateIntervalGetDuration(a), CFDateIntervalGetDuration(b),
        CFDateGetAbsoluteTime(s) - at, CFDateGetAbsoluteTime(en) - at, CFGetTypeID(a) != 0);
    CFRelease(s); CFRelease(en);
    printf("DI cmp_ab=%d cmp_ba=%d cmp_aa=%d cmp_ae=%d cmp_ea=%d cmp_ac=%d\n",
        (int)CFDateIntervalCompare(a, b), (int)CFDateIntervalCompare(b, a),
        (int)CFDateIntervalCompare(a, a), (int)CFDateIntervalCompare(a, e),
        (int)CFDateIntervalCompare(e, a), (int)CFDateIntervalCompare(a, cc));
    printf("DI contains_start=%d contains_end=%d contains_mid=%d contains_after=%d\n",
        CFDateIntervalContainsDate(a, d0), CFDateIntervalContainsDate(a, d1),
        CFDateIntervalContainsDate(a, d2), CFDateIntervalContainsDate(a, d4));
    CFDateIntervalRef dd = CFDateIntervalCreate(kCFAllocatorDefault, d1, 600);
    CFDateRef d3at = CFDateCreate(kCFAllocatorDefault, at + 7200);
    CFDateIntervalRef far = CFDateIntervalCreate(kCFAllocatorDefault, d3at, 600);
    printf("DI intersects_ab=%d intersects_ac=%d intersects_touch=%d intersects_far=%d\n",
        CFDateIntervalIntersectsDateInterval(a, b), CFDateIntervalIntersectsDateInterval(a, cc),
        CFDateIntervalIntersectsDateInterval(a, dd), CFDateIntervalIntersectsDateInterval(a, far));
    CFDateIntervalRef x = CFDateIntervalCreateIntersectionWithDateInterval(kCFAllocatorDefault, a, cc);
    CFDateRef xs = x ? CFDateIntervalCopyStartDate(x) : NULL;
    CFDateRef xe = x ? CFDateIntervalCopyEndDate(x) : NULL;
    printf("DI inter_ac_off=%.1f..%.1f dur=%.1f\n", xs ? CFDateGetAbsoluteTime(xs) - at : -1,
        xe ? CFDateGetAbsoluteTime(xe) - at : -1, x ? CFDateIntervalGetDuration(x) : -1);
    if (xs) CFRelease(xs);
    if (xe) CFRelease(xe);
    if (x) CFRelease(x);
    CFDateIntervalRef y = CFDateIntervalCreateIntersectionWithDateInterval(kCFAllocatorDefault, a, far);
    CFDateIntervalRef z = CFDateIntervalCreateIntersectionWithDateInterval(kCFAllocatorDefault, a, dd);
    printf("DI inter_disjoint_nil=%d inter_touch_dur=%.1f\n", y == NULL, z ? CFDateIntervalGetDuration(z) : -1);
    if (y) CFRelease(y);
    if (z) CFRelease(z);
    CFDateIntervalRef neg = CFDateIntervalCreate(kCFAllocatorDefault, d0, -3600);
    CFDateIntervalRef rev = CFDateIntervalCreateWithEndDate(kCFAllocatorDefault, d1, d0);
    printf("DI neg_dur=%.1f neg_contains_start=%d neg_intersects_self=%d rev_dur=%.1f\n",
        CFDateIntervalGetDuration(neg), CFDateIntervalContainsDate(neg, d0),
        CFDateIntervalIntersectsDateInterval(neg, neg), CFDateIntervalGetDuration(rev));
    CFRelease(a); CFRelease(b); CFRelease(cc); CFRelease(e); CFRelease(dd); CFRelease(far);
    CFRelease(neg); CFRelease(rev);
    CFRelease(d0); CFRelease(d1); CFRelease(d2); CFRelease(d4); CFRelease(d3at);
}

static void validity_case(const char *name, CFDateComponentsRef c) {
    printf("V %s valid=%d validInCal=%d\n", name, CFDateComponentsIsValidDate(c),
        CFDateComponentsIsValidDateInCalendar(c, cal));
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    cal = CFCalendarCreateWithIdentifier(kCFAllocatorDefault, kCFGregorianCalendar);
    utc = CFTimeZoneCreateWithName(kCFAllocatorDefault, CFSTR("UTC"), true);
    CFCalendarSetTimeZone(cal, utc);
    CFAbsoluteTime at0;
    Boolean cok = CFCalendarComposeAbsoluteTime(cal, &at0, "yMdHms", 2024, 2, 29, 12, 34, 56);
    printf("SETUP compose_ok=%d at0=%.1f\n", cok, at0);
    CFAbsoluteTime at = at0 + 0.123456789;
    CFDateRef d = CFDateCreate(kCFAllocatorDefault, at);

    did_tests(at0);

    CFDateComponentsRef c = CFDateComponentsCreate(kCFAllocatorDefault);
    printf("DC create typeok=%d calnil=%d tznil=%d\n", CFDateComponentsGetTypeID() == CFGetTypeID(c),
        CFDateComponentsCopyCalendar(c) == NULL, CFDateComponentsCopyTimeZone(c) == NULL);
    pall("DC create:", c);
    CFRelease(c);

    c = fullcomps(1);
    pall("DC full:", c);
    printf("DC full validInCal=%d matches_exact=%d\n", CFDateComponentsIsValidDateInCalendar(c, cal),
        CFDateComponentsDateMatchesComponents(c, d));
    CFDateRef far = CFDateCreate(kCFAllocatorDefault, at + 86400.0 * 365);
    printf("DC matches_far=%d matches_empty=%d\n", CFDateComponentsDateMatchesComponents(c, far),
        CFDateComponentsDateMatchesComponents(CFDateComponentsCreate(kCFAllocatorDefault), d));
    CFRelease(far);

    CFDateComponentsRef cp = CFDateComponentsCreateCopy(kCFAllocatorDefault, c);
    sv(cp, kCFCalendarUnitYear, 1999);
    printf("DC copy y=%ld orig_y=%ld\n", (long)CFDateComponentsGetValue(cp, kCFCalendarUnitYear),
        (long)CFDateComponentsGetValue(c, kCFCalendarUnitYear));
    CFCalendarRef cpc = CFDateComponentsCopyCalendar(cp);
    printf("DC copy_cal_isgreg=%d\n", cpc && CFStringCompare(CFCalendarGetIdentifier(cpc), kCFGregorianCalendar, 0) == kCFCompareEqualTo);
    if (cpc) CFRelease(cpc);
    CFRelease(cp);
    CFRelease(c);

    c = CFDateComponentsCreate(kCFAllocatorDefault);
    sv(c, kCFCalendarUnitYear, 777); sv(c, CALU, 777); sv(c, TZU, 777); sv(c, LEAPU, 777); sv(c, REPU, 777);
    sv(c, 0, 777); sv(c, (1UL << 17), 777);
    printf("DC setget y=%ld cal=", (long)CFDateComponentsGetValue(c, kCFCalendarUnitYear));
    pv("cal", c, CALU); pv("tz", c, TZU); pv("leap", c, LEAPU); pv("rep", c, REPU); pv("zero", c, 0);
    printf(" leap=%d/%d rep=%d/%d\n", CFDateComponentsIsLeapMonth(c), CFDateComponentsIsLeapMonthSet(c),
        CFDateComponentsIsRepeatedDay(c), CFDateComponentsIsRepeatedDaySet(c));
    CFRelease(c);

    struct { const char *n; int y, mo, dd, h, mi; } cases[] = {
        {"yonly", 2024, -1, -1, -1, -1}, {"ym", 2024, 2, -1, -1, -1},
        {"ymd", 2024, 2, 29, -1, -1}, {"feb29x2023", 2023, 2, 29, -1, -1},
        {"mo13", 2024, 13, 1, -1, -1}, {"mo0", 2024, 0, 1, -1, -1},
        {"d0", 2024, 2, 0, -1, -1}, {"d32jan", 2024, 1, 32, -1, -1},
        {"h24", 2024, 2, 29, 24, -1}, {"m60", 2024, 2, 29, -1, 60},
        {"negy", -5, 2, 29, -1, -1},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        CFDateComponentsRef v = mkcomps();
        sv(v, kCFCalendarUnitYear, cases[i].y);
        if (cases[i].mo >= 0) sv(v, kCFCalendarUnitMonth, cases[i].mo);
        if (cases[i].dd >= 0) sv(v, kCFCalendarUnitDay, cases[i].dd);
        if (cases[i].h >= 0) sv(v, kCFCalendarUnitHour, cases[i].h);
        if (cases[i].mi >= 0) sv(v, kCFCalendarUnitMinute, cases[i].mi);
        validity_case(cases[i].n, v);
        CFRelease(v);
    }
    c = mkcomps();
    validity_case("empty_withcal", c);
    CFRelease(c);
    c = fullcomps(1); sv(c, kCFCalendarUnitWeekday, 4); validity_case("full_wd4", c); CFRelease(c);
    c = fullcomps(1); sv(c, kCFCalendarUnitSecond, 60); validity_case("full_s60", c); CFRelease(c);
    c = fullcomps(1); sv(c, NSU, 1000000000); validity_case("full_ns1e9", c); CFRelease(c);
    c = mkcomps(); sv(c, kCFCalendarUnitYear, 2024); sv(c, kCFCalendarUnitQuarter, 2); validity_case("y_q2", c); CFRelease(c);
    c = CFDateComponentsCreate(kCFAllocatorDefault);
    sv(c, kCFCalendarUnitYear, 2024); sv(c, kCFCalendarUnitMonth, 2); sv(c, kCFCalendarUnitDay, 29);
    printf("V nocal2024 valid=%d validInCal=%d\n", CFDateComponentsIsValidDate(c),
        CFDateComponentsIsValidDateInCalendar(c, cal));
    CFRelease(c);

    CFOptionFlags some = kCFCalendarUnitEra | kCFCalendarUnitYear | kCFCalendarUnitMonth | kCFCalendarUnitDay |
        kCFCalendarUnitHour | kCFCalendarUnitMinute | kCFCalendarUnitSecond | kCFCalendarUnitWeekday | NSU;
    c = CFCalendarCreateDateComponentsFromDate(kCFAllocatorDefault, cal, some, d);
    pall("GCD some:", c);
    printf("GCD some calnil=%d tznil=%d\n", CFDateComponentsCopyCalendar(c) == NULL, CFDateComponentsCopyTimeZone(c) == NULL);
    CFDateComponentsSetCalendar(c, cal); CFDateComponentsSetTimeZone(c, utc);
    printf("GCD some+setcal valid=%d\n", CFDateComponentsIsValidDate(c));
    CFRelease(c);

    CFOptionFlags all = kCFCalendarUnitEra | kCFCalendarUnitYear | kCFCalendarUnitYearForWeekOfYear |
        kCFCalendarUnitQuarter | kCFCalendarUnitMonth | kCFCalendarUnitDay | kCFCalendarUnitDayOfYear |
        kCFCalendarUnitHour | kCFCalendarUnitMinute | kCFCalendarUnitSecond | NSU | kCFCalendarUnitWeekday |
        kCFCalendarUnitWeekdayOrdinal | kCFCalendarUnitWeekOfMonth | kCFCalendarUnitWeekOfYear | kCFCalendarUnitWeek;
    c = CFCalendarCreateDateComponentsFromDate(kCFAllocatorDefault, cal, all, d);
    pall("GCD all:", c);
    CFDateComponentsSetCalendar(c, cal); CFDateComponentsSetTimeZone(c, utc);
    printf("GCD all+setcal valid=%d\n", CFDateComponentsIsValidDate(c));
    CFRelease(c);

    struct { const char *n; CFOptionFlags u; } gus[] = {
        {"era", kCFCalendarUnitEra}, {"y", kCFCalendarUnitYear}, {"yfw", kCFCalendarUnitYearForWeekOfYear},
        {"q", kCFCalendarUnitQuarter}, {"mo", kCFCalendarUnitMonth}, {"d", kCFCalendarUnitDay},
        {"doy", kCFCalendarUnitDayOfYear}, {"h", kCFCalendarUnitHour}, {"mi", kCFCalendarUnitMinute},
        {"s", kCFCalendarUnitSecond}, {"wd", kCFCalendarUnitWeekday}, {"wdo", kCFCalendarUnitWeekdayOrdinal},
        {"wom", kCFCalendarUnitWeekOfMonth}, {"woy", kCFCalendarUnitWeekOfYear}, {"isleap", LEAPU},
        {"isrep", REPU}, {"cal", CALU}, {"tz", TZU},
    };
    printf("GDF");
    for (unsigned i = 0; i < sizeof(gus) / sizeof(gus[0]); i++)
        printf(" %s=%ld", gus[i].n, (long)CFCalendarGetComponentFromDate(cal, gus[i].u, d));
    printf(" nsus=%ld\n", (long)(CFCalendarGetComponentFromDate(cal, NSU, d) / 1000));

    c = fullcomps(0);
    CFDateRef fd = CFCalendarCreateDateFromComponents(kCFAllocatorDefault, cal, c);
    printf("CFD full_off=%.3f\n", fd ? CFDateGetAbsoluteTime(fd) - at0 : -1);
    if (fd) CFRelease(fd);
    CFRelease(c);

    c = mkcomps();
    sv(c, kCFCalendarUnitYearForWeekOfYear, 2024); sv(c, kCFCalendarUnitWeekOfYear, 9);
    sv(c, kCFCalendarUnitWeekday, 5); sv(c, kCFCalendarUnitHour, 12);
    sv(c, kCFCalendarUnitMinute, 34); sv(c, kCFCalendarUnitSecond, 56);
    printf("CFD weekbased valid=%d ", CFDateComponentsIsValidDate(c));
    fd = CFCalendarCreateDateFromComponents(kCFAllocatorDefault, cal, c);
    printf("off=%.3f\n", fd ? CFDateGetAbsoluteTime(fd) - at0 : -1);
    if (fd) CFRelease(fd);
    CFRelease(c);

    c = mkcomps();
    sv(c, kCFCalendarUnitYear, 2024); sv(c, kCFCalendarUnitDayOfYear, 60);
    sv(c, kCFCalendarUnitHour, 12); sv(c, kCFCalendarUnitMinute, 34); sv(c, kCFCalendarUnitSecond, 56);
    printf("CFD doy60 valid=%d ", CFDateComponentsIsValidDate(c));
    fd = CFCalendarCreateDateFromComponents(kCFAllocatorDefault, cal, c);
    printf("off=%.3f\n", fd ? CFDateGetAbsoluteTime(fd) - at0 : -1);
    if (fd) CFRelease(fd);
    CFRelease(c);

    c = mkcomps();
    sv(c, kCFCalendarUnitYear, 2024); sv(c, kCFCalendarUnitMonth, 3); sv(c, kCFCalendarUnitDay, 1);
    sv(c, kCFCalendarUnitHour, 24);
    printf("CFD h24 valid=%d ", CFDateComponentsIsValidDate(c));
    fd = CFCalendarCreateDateFromComponents(kCFAllocatorDefault, cal, c);
    printf("hours_from_feb29mid=%.1f\n", fd ? (CFDateGetAbsoluteTime(fd) - (at0 - 45296.0)) / 3600.0 : -1);
    if (fd) CFRelease(fd);
    CFRelease(c);

    CFTimeZoneRef ny = CFTimeZoneCreateWithName(kCFAllocatorDefault, CFSTR("America/New_York"), true);
    CFCalendarRef ncal = CFCalendarCreateWithIdentifier(kCFAllocatorDefault, kCFGregorianCalendar);
    CFCalendarSetTimeZone(ncal, ny);
    printf("TZ gcd_ny_hour=%ld\n", (long)CFCalendarGetComponentFromDate(ncal, kCFCalendarUnitHour, d));
    c = CFDateComponentsCreate(kCFAllocatorDefault);
    CFDateComponentsSetTimeZone(c, utc);
    sv(c, kCFCalendarUnitYear, 2024); sv(c, kCFCalendarUnitMonth, 2); sv(c, kCFCalendarUnitDay, 29);
    sv(c, kCFCalendarUnitHour, 12); sv(c, kCFCalendarUnitMinute, 34); sv(c, kCFCalendarUnitSecond, 56);
    fd = CFCalendarCreateDateFromComponents(kCFAllocatorDefault, ncal, c);
    printf("TZ cfd_nycal_utccomps_off=%.0f\n", fd ? CFDateGetAbsoluteTime(fd) - at0 : -1);
    if (fd) CFRelease(fd);
    CFRelease(c);
    c = CFDateComponentsCreate(kCFAllocatorDefault);
    sv(c, kCFCalendarUnitYear, 2024); sv(c, kCFCalendarUnitMonth, 2); sv(c, kCFCalendarUnitDay, 29);
    sv(c, kCFCalendarUnitHour, 12); sv(c, kCFCalendarUnitMinute, 34); sv(c, kCFCalendarUnitSecond, 56);
    fd = CFCalendarCreateDateFromComponents(kCFAllocatorDefault, ncal, c);
    printf("TZ cfd_nycal_notz_off=%.0f\n", fd ? CFDateGetAbsoluteTime(fd) - at0 : -1);
    if (fd) CFRelease(fd);
    CFRelease(c);
    CFRelease(ny);
    CFRelease(ncal);

    CFRelease(d);
    printf("F35-DATES DONE\n");
    return 0;
}
