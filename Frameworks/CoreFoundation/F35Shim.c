// SPDX-License-Identifier: MPL-2.0
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFCalendar.h>
#include <CoreFoundation/CFDate.h>
#include <CoreFoundation/CFTimeZone.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <limits.h>
#include <dispatch/dispatch.h>
#include "CFRuntime.h"
#include "../../Libraries/Libsystem/eden_unimpl.h"

extern Boolean _CFCalendarComposeAbsoluteTimeV(CFCalendarRef, CFAbsoluteTime *, const char *, int *, int);
extern Boolean _CFCalendarDecomposeAbsoluteTimeV(CFCalendarRef, CFAbsoluteTime, const char *, int **, int);

enum {
    F35I_Era = 0, F35I_Year, F35I_Month, F35I_Day, F35I_Hour, F35I_Minute,
    F35I_Second, F35I_Week, F35I_Weekday, F35I_WeekdayOrdinal, F35I_Quarter,
    F35I_WeekOfMonth, F35I_WeekOfYear, F35I_YearForWeekOfYear, F35I_Nanosecond,
    F35I_DayOfYear, F35I_LeapMonth, F35I_RepeatedDay, F35I_Count
};

static CFOptionFlags const kF35Bits[F35I_Count] = {
    (1UL << 1), (1UL << 2), (1UL << 3), (1UL << 4), (1UL << 5), (1UL << 6),
    (1UL << 7), (1UL << 8), (1UL << 9), (1UL << 10), (1UL << 11), (1UL << 12),
    (1UL << 13), (1UL << 14), (1UL << 15), (1UL << 16), (1UL << 30), (1UL << 31)
};

static int f35Index(CFOptionFlags unit) {
    for (int i = 0; i < F35I_Count; i++) if (unit == kF35Bits[i]) return i;
    return -1;
}

struct __CFDateComponents {
    CFRuntimeBase _base;
    CFCalendarRef _cal;
    CFTimeZoneRef _tz;
    CFIndex _v[F35I_Count];
    uint8_t _set[F35I_Count];
};

static CFTypeID __kF35ComponentsTypeID = _kCFRuntimeNotATypeID;
static CFTypeID __kF35IntervalTypeID = _kCFRuntimeNotATypeID;

struct __CFDateInterval {
    CFRuntimeBase _base;
    CFDateRef _start;
    CFTimeInterval _dur;
};

static void f35ComponentsFinalize(CFTypeRef cf) {
    struct __CFDateComponents *c = (struct __CFDateComponents *)cf;
    if (c->_cal) CFRelease(c->_cal);
    if (c->_tz) CFRelease(c->_tz);
}

static Boolean f35ComponentsEqual(CFTypeRef a, CFTypeRef b) {
    struct __CFDateComponents *x = (struct __CFDateComponents *)a;
    struct __CFDateComponents *y = (struct __CFDateComponents *)b;
    if (x->_cal != y->_cal || x->_tz != y->_tz) return false;
    for (int i = 0; i < F35I_Count; i++) {
        if (x->_set[i] != y->_set[i]) return false;
        if (x->_set[i] && x->_v[i] != y->_v[i]) return false;
    }
    return true;
}

static CFHashCode f35ComponentsHash(CFTypeRef cf) {
    struct __CFDateComponents *c = (struct __CFDateComponents *)cf;
    CFHashCode h = (CFHashCode)(uintptr_t)c->_cal * 31u + (CFHashCode)(uintptr_t)c->_tz;
    for (int i = 0; i < F35I_Count; i++) if (c->_set[i]) h = h * 31u + (CFHashCode)(c->_v[i] * (i + 1));
    return h;
}

static CFStringRef f35ComponentsDesc(CFTypeRef cf) {
    struct __CFDateComponents *c = (struct __CFDateComponents *)cf;
    return CFStringCreateWithFormat(CFGetAllocator(cf), NULL, CFSTR("<CFDateComponents %p> year=%ld month=%ld day=%ld>"),
        cf, c->_set[F35I_Year] ? (long)c->_v[F35I_Year] : -1L,
        c->_set[F35I_Month] ? (long)c->_v[F35I_Month] : -1L,
        c->_set[F35I_Day] ? (long)c->_v[F35I_Day] : -1L);
}

static const CFRuntimeClass __F35ComponentsClass = {
    0, "CFDateComponents", NULL, NULL, f35ComponentsFinalize,
    f35ComponentsEqual, f35ComponentsHash, NULL, f35ComponentsDesc
};

CFTypeID CFDateComponentsGetTypeID(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        __kF35ComponentsTypeID = _CFRuntimeRegisterClass(&__F35ComponentsClass);
    });
    return __kF35ComponentsTypeID;
}

static void f35IntervalFinalize(CFTypeRef cf) {
    struct __CFDateInterval *iv = (struct __CFDateInterval *)cf;
    if (iv->_start) CFRelease(iv->_start);
}

static Boolean f35IntervalEqual(CFTypeRef a, CFTypeRef b) {
    struct __CFDateInterval *x = (struct __CFDateInterval *)a;
    struct __CFDateInterval *y = (struct __CFDateInterval *)b;
    return CFDateGetAbsoluteTime(x->_start) == CFDateGetAbsoluteTime(y->_start) && x->_dur == y->_dur;
}

static CFHashCode f35IntervalHash(CFTypeRef cf) {
    struct __CFDateInterval *iv = (struct __CFDateInterval *)cf;
    return (CFHashCode)CFDateGetAbsoluteTime(iv->_start) * 31u + (CFHashCode)iv->_dur;
}

static CFStringRef f35IntervalDesc(CFTypeRef cf) {
    struct __CFDateInterval *iv = (struct __CFDateInterval *)cf;
    return CFStringCreateWithFormat(CFGetAllocator(cf), NULL, CFSTR("<CFDateInterval %p> start=%0.3f duration=%0.3f>"),
        cf, CFDateGetAbsoluteTime(iv->_start), iv->_dur);
}

static const CFRuntimeClass __F35IntervalClass = {
    0, "CFDateInterval", NULL, NULL, f35IntervalFinalize,
    f35IntervalEqual, f35IntervalHash, NULL, f35IntervalDesc
};

static CFTypeID f35IntervalTypeID(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        __kF35IntervalTypeID = _CFRuntimeRegisterClass(&__F35IntervalClass);
    });
    return __kF35IntervalTypeID;
}

static CFDateComponentsRef f35NewComponents(CFAllocatorRef alloc) {
    uint32_t size = sizeof(struct __CFDateComponents) - sizeof(CFRuntimeBase);
    struct __CFDateComponents *c = (struct __CFDateComponents *)_CFRuntimeCreateInstance(alloc, CFDateComponentsGetTypeID(), size, NULL);
    if (!c) return NULL;
    memset(c->_v, 0, sizeof(c->_v));
    memset(c->_set, 0, sizeof(c->_set));
    c->_cal = NULL;
    c->_tz = NULL;
    return (CFDateComponentsRef)c;
}

CFDateComponentsRef CFDateComponentsCreate(CFAllocatorRef allocator) {
    return f35NewComponents(allocator);
}

CFDateComponentsRef CFDateComponentsCreateCopy(CFAllocatorRef allocator, CFDateComponentsRef comps) {
    if (!comps) return NULL;
    struct __CFDateComponents *src = (struct __CFDateComponents *)comps;
    struct __CFDateComponents *c = (struct __CFDateComponents *)f35NewComponents(allocator);
    if (!c) return NULL;
    memcpy(c->_v, src->_v, sizeof(c->_v));
    memcpy(c->_set, src->_set, sizeof(c->_set));
    c->_cal = src->_cal ? (CFCalendarRef)CFRetain(src->_cal) : NULL;
    c->_tz = src->_tz ? (CFTimeZoneRef)CFRetain(src->_tz) : NULL;
    return (CFDateComponentsRef)c;
}

CFIndex CFDateComponentsGetValue(CFDateComponentsRef comps, CFOptionFlags unit) {
    if (!comps) return (CFIndex)INT64_MAX;
    int i = f35Index(unit);
    if (i < 0) return (CFIndex)INT64_MAX;
    struct __CFDateComponents *c = (struct __CFDateComponents *)comps;
    return c->_set[i] ? c->_v[i] : (CFIndex)INT64_MAX;
}

void CFDateComponentsSetValue(CFDateComponentsRef comps, CFOptionFlags unit, CFIndex value) {
    if (!comps) return;
    int i = f35Index(unit);
    if (i < 0 || i == F35I_RepeatedDay) return;
    struct __CFDateComponents *c = (struct __CFDateComponents *)comps;
    c->_set[i] = 1;
    c->_v[i] = value;
}

CFCalendarRef CFDateComponentsCopyCalendar(CFDateComponentsRef comps) {
    if (!comps) return NULL;
    struct __CFDateComponents *c = (struct __CFDateComponents *)comps;
    return c->_cal ? (CFCalendarRef)CFRetain(c->_cal) : NULL;
}

void CFDateComponentsSetCalendar(CFDateComponentsRef comps, CFCalendarRef calendar) {
    if (!comps) return;
    struct __CFDateComponents *c = (struct __CFDateComponents *)comps;
    if (calendar) CFRetain(calendar);
    if (c->_cal) CFRelease(c->_cal);
    c->_cal = calendar;
}

CFTimeZoneRef CFDateComponentsCopyTimeZone(CFDateComponentsRef comps) {
    if (!comps) return NULL;
    struct __CFDateComponents *c = (struct __CFDateComponents *)comps;
    return c->_tz ? (CFTimeZoneRef)CFRetain(c->_tz) : NULL;
}

void CFDateComponentsSetTimeZone(CFDateComponentsRef comps, CFTimeZoneRef tz) {
    if (!comps) return;
    struct __CFDateComponents *c = (struct __CFDateComponents *)comps;
    if (tz) CFRetain(tz);
    if (c->_tz) CFRelease(c->_tz);
    c->_tz = tz;
}

Boolean CFDateComponentsIsLeapMonth(CFDateComponentsRef comps) {
    if (!comps) return false;
    struct __CFDateComponents *c = (struct __CFDateComponents *)comps;
    return c->_set[F35I_LeapMonth] && c->_v[F35I_LeapMonth] != 0;
}

Boolean CFDateComponentsIsLeapMonthSet(CFDateComponentsRef comps) {
    if (!comps) return false;
    return ((struct __CFDateComponents *)comps)->_set[F35I_LeapMonth] != 0;
}

Boolean CFDateComponentsIsRepeatedDay(CFDateComponentsRef comps) {
    (void)comps;
    return false;
}

Boolean CFDateComponentsIsRepeatedDaySet(CFDateComponentsRef comps) {
    (void)comps;
    return false;
}

static CFCalendarRef f35CalWithTZ(CFCalendarRef cal, CFTimeZoneRef tz, Boolean *owned) {
    *owned = false;
    if (!tz || !cal) return cal;
    CFTimeZoneRef ctz = CFCalendarCopyTimeZone(cal);
    Boolean same = ctz && (ctz == tz || CFEqual(ctz, tz));
    if (ctz) CFRelease(ctz);
    if (same) return cal;
    CFCalendarRef copy = CFCalendarCreateWithIdentifier(kCFAllocatorDefault, CFCalendarGetIdentifier(cal));
    if (!copy) return cal;
    CFLocaleRef loc = CFCalendarCopyLocale(cal);
    if (loc) { CFCalendarSetLocale(copy, loc); CFRelease(loc); }
    CFCalendarSetFirstWeekday(copy, CFCalendarGetFirstWeekday(cal));
    CFCalendarSetMinimumDaysInFirstWeek(copy, CFCalendarGetMinimumDaysInFirstWeek(cal));
    CFCalendarSetTimeZone(copy, tz);
    *owned = true;
    return copy;
}

static const char f35DescChar[F35I_Count] = {
    'G', 'y', 'M', 'd', 'H', 'm', 's', 'w', 'E', 'F', 0, 'W', 'w', 'Y', 0, 'D', 0, 0
};

static int f35BuildComposeDesc(struct __CFDateComponents *c, char *desc, int *vec) {
    int n = 0;
    int weekMode = c->_set[F35I_YearForWeekOfYear] && c->_set[F35I_WeekOfYear] && !c->_set[F35I_Month] && !c->_set[F35I_Day];
    if (weekMode) {
        desc[n] = 'Y'; vec[n++] = (int)c->_v[F35I_YearForWeekOfYear];
        desc[n] = 'w'; vec[n++] = (int)c->_v[F35I_WeekOfYear];
        if (c->_set[F35I_Weekday]) { desc[n] = 'E'; vec[n++] = (int)c->_v[F35I_Weekday]; }
    } else {
        if (c->_set[F35I_Era]) { desc[n] = 'G'; vec[n++] = (int)c->_v[F35I_Era]; }
        if (c->_set[F35I_Year]) { desc[n] = 'y'; vec[n++] = (int)c->_v[F35I_Year]; }
        if (c->_set[F35I_Month]) { desc[n] = 'M'; vec[n++] = (int)c->_v[F35I_Month]; }
        if (c->_set[F35I_Day]) { desc[n] = 'd'; vec[n++] = (int)c->_v[F35I_Day]; }
        if (c->_set[F35I_DayOfYear] && !c->_set[F35I_Month] && !c->_set[F35I_Day]) { desc[n] = 'D'; vec[n++] = (int)c->_v[F35I_DayOfYear]; }
        if (c->_set[F35I_WeekOfMonth] && !c->_set[F35I_Day]) { desc[n] = 'W'; vec[n++] = (int)c->_v[F35I_WeekOfMonth]; }
        if (c->_set[F35I_WeekdayOrdinal] && !c->_set[F35I_Day]) { desc[n] = 'F'; vec[n++] = (int)c->_v[F35I_WeekdayOrdinal]; }
        if (c->_set[F35I_Weekday] && !c->_set[F35I_Month] && !c->_set[F35I_Day]) { desc[n] = 'E'; vec[n++] = (int)c->_v[F35I_Weekday]; }
    }
    if (c->_set[F35I_Hour]) { desc[n] = 'H'; vec[n++] = (int)c->_v[F35I_Hour]; }
    if (c->_set[F35I_Minute]) { desc[n] = 'm'; vec[n++] = (int)c->_v[F35I_Minute]; }
    if (c->_set[F35I_Second]) { desc[n] = 's'; vec[n++] = (int)c->_v[F35I_Second]; }
    desc[n] = '\0';
    return n;
}

static Boolean f35Compose(CFCalendarRef cal, struct __CFDateComponents *c, CFAbsoluteTime *out) {
    char desc[24];
    int vec[24];
    int n = f35BuildComposeDesc(c, desc, vec);
    CFAbsoluteTime at = 0;
    if (!_CFCalendarComposeAbsoluteTimeV(cal, &at, desc, vec, n)) return false;
    if (c->_set[F35I_Nanosecond]) at += (CFAbsoluteTime)c->_v[F35I_Nanosecond] * 1e-9;
    *out = at;
    return true;
}

static CFIndex f35NSOf(CFAbsoluteTime at) {
    double frac = at - floor(at);
    return (CFIndex)llround(frac * 1e9);
}

static void f35DecomposeInto(CFCalendarRef cal, CFAbsoluteTime at, CFOptionFlags mask, struct __CFDateComponents *out) {
    char desc[24];
    int *outs[24];
    int vals[24];
    int n = 0;
    int idxs[24];
    static const int order[] = {F35I_Era, F35I_Year, F35I_YearForWeekOfYear, F35I_Month, F35I_Day, F35I_DayOfYear, F35I_Hour, F35I_Minute, F35I_Second, F35I_Weekday, F35I_WeekdayOrdinal, F35I_WeekOfMonth, F35I_WeekOfYear};
    for (unsigned k = 0; k < sizeof(order) / sizeof(order[0]); k++) {
        int i = order[k];
        if (mask & kF35Bits[i]) {
            desc[n] = f35DescChar[i];
            outs[n] = &vals[n];
            idxs[n] = i;
            n++;
        }
    }
    desc[n] = '\0';
    Boolean needMonth = (mask & kF35Bits[F35I_Quarter]) != 0 && (mask & kF35Bits[F35I_Month]) == 0;
    int monthVal = 0;
    if (n > 0) _CFCalendarDecomposeAbsoluteTimeV(cal, at, desc, outs, n);
    if (needMonth) {
        int mo = 0;
        int *o = &mo;
        _CFCalendarDecomposeAbsoluteTimeV(cal, at, "M", &o, 1);
        monthVal = mo;
    }
    for (int k = 0; k < n; k++) {
        int i = idxs[k];
        out->_set[i] = 1;
        out->_v[i] = vals[k];
        if (i == F35I_Month) monthVal = vals[k];
    }
    if (mask & kF35Bits[F35I_Week]) {
        out->_set[F35I_Week] = 1;
        int v = (mask & kF35Bits[F35I_WeekOfYear]) ? out->_v[F35I_WeekOfYear] : 0;
        if (!(mask & kF35Bits[F35I_WeekOfYear])) {
            int wv = 0;
            int *o = &wv;
            _CFCalendarDecomposeAbsoluteTimeV(cal, at, "w", &o, 1);
            v = wv;
        }
        out->_v[F35I_Week] = v;
    }
    if (mask & kF35Bits[F35I_Quarter]) {
        out->_set[F35I_Quarter] = 1;
        out->_v[F35I_Quarter] = (monthVal - 1) / 3 + 1;
    }
    if (mask & kF35Bits[F35I_Nanosecond]) {
        out->_set[F35I_Nanosecond] = 1;
        out->_v[F35I_Nanosecond] = f35NSOf(at);
    }
}

static Boolean f35ValidIn(CFCalendarRef given, CFDateComponentsRef comps) {
    if (!comps) return false;
    struct __CFDateComponents *c = (struct __CFDateComponents *)comps;
    CFCalendarRef cal = given ? given : c->_cal;
    if (!cal) return false;
    Boolean owned = false;
    CFCalendarRef wcal = f35CalWithTZ(cal, c->_tz, &owned);
    CFAbsoluteTime at;
    Boolean ok = f35Compose(wcal, c, &at);
    if (!ok) { if (owned) CFRelease(wcal); return false; }
    struct __CFDateComponents dec;
    memset(&dec, 0, sizeof(dec));
    CFOptionFlags all = 0;
    for (int i = 0; i < F35I_Count; i++) all |= kF35Bits[i];
    f35DecomposeInto(wcal, at, all, &dec);
    dec._set[F35I_LeapMonth] = 1;
    dec._v[F35I_LeapMonth] = 0;
    dec._set[F35I_RepeatedDay] = 0;
    if (owned) CFRelease(wcal);
    for (int i = 0; i < F35I_Count; i++) {
        if (!c->_set[i]) continue;
        if (i == F35I_Nanosecond) {
            CFIndex diff = dec._v[i] - c->_v[i];
            if (diff < 0) diff = -diff;
            if (diff > 2048) return false;
            continue;
        }
        if (i == F35I_RepeatedDay) continue;
        if (i == F35I_LeapMonth) continue;
        if (!dec._set[i] || dec._v[i] != c->_v[i]) return false;
    }
    return true;
}

Boolean CFDateComponentsIsValidDate(CFDateComponentsRef comps) {
    return f35ValidIn(NULL, comps);
}

Boolean CFDateComponentsIsValidDateInCalendar(CFDateComponentsRef comps, CFCalendarRef calendar) {
    return f35ValidIn(calendar, comps);
}

Boolean CFDateComponentsDateMatchesComponents(CFDateComponentsRef comps, CFDateRef date) {
    (void)comps;
    (void)date;
    EDEN_UNIMPL_LOG("CoreFoundation", CFDateComponentsDateMatchesComponents);
    return false;
}

CFDateComponentsRef CFCalendarCreateDateComponentsFromDate(CFAllocatorRef allocator, CFCalendarRef calendar, CFOptionFlags units, CFDateRef date) {
    if (!calendar || !date) return NULL;
    struct __CFDateComponents *c = (struct __CFDateComponents *)f35NewComponents(allocator);
    if (!c) return NULL;
    CFAbsoluteTime at = CFDateGetAbsoluteTime(date);
    f35DecomposeInto(calendar, at, units, c);
    c->_set[F35I_LeapMonth] = 1;
    c->_v[F35I_LeapMonth] = 0;
    return (CFDateComponentsRef)c;
}

CFDateRef CFCalendarCreateDateFromComponents(CFAllocatorRef allocator, CFCalendarRef calendar, CFDateComponentsRef comps) {
    if (!comps) return NULL;
    struct __CFDateComponents *c = (struct __CFDateComponents *)comps;
    CFCalendarRef cal = calendar ? calendar : c->_cal;
    if (!cal) return NULL;
    Boolean owned = false;
    CFCalendarRef wcal = f35CalWithTZ(cal, c->_tz, &owned);
    CFAbsoluteTime at;
    Boolean ok = f35Compose(wcal, c, &at);
    if (owned) CFRelease(wcal);
    if (!ok) return NULL;
    return CFDateCreate(allocator, at);
}

CFIndex CFCalendarGetComponentFromDate(CFCalendarRef calendar, CFOptionFlags unit, CFDateRef date) {
    if (!calendar || !date) return 0;
    int idx = f35Index(unit);
    if (idx < 0) return 0;
    if (idx == F35I_LeapMonth || idx == F35I_RepeatedDay) return 0;
    struct __CFDateComponents tmp;
    memset(&tmp, 0, sizeof(tmp));
    f35DecomposeInto(calendar, CFDateGetAbsoluteTime(date), unit, &tmp);
    return tmp._set[idx] ? tmp._v[idx] : 0;
}

static CFDateIntervalRef f35NewInterval(CFAllocatorRef alloc, CFDateRef start, CFTimeInterval dur) {
    uint32_t size = sizeof(struct __CFDateInterval) - sizeof(CFRuntimeBase);
    struct __CFDateInterval *iv = (struct __CFDateInterval *)_CFRuntimeCreateInstance(alloc, f35IntervalTypeID(), size, NULL);
    if (!iv) return NULL;
    iv->_start = start ? (CFDateRef)CFRetain(start) : NULL;
    iv->_dur = dur;
    return (CFDateIntervalRef)iv;
}

CFDateIntervalRef CFDateIntervalCreate(CFAllocatorRef allocator, CFDateRef startDate, CFTimeInterval duration) {
    if (!startDate) return NULL;
    return f35NewInterval(allocator, startDate, duration);
}

CFDateIntervalRef CFDateIntervalCreateWithEndDate(CFAllocatorRef allocator, CFDateRef startDate, CFDateRef endDate) {
    if (!startDate || !endDate) return NULL;
    return f35NewInterval(allocator, startDate, CFDateGetAbsoluteTime(endDate) - CFDateGetAbsoluteTime(startDate));
}

CFDateRef CFDateIntervalCopyStartDate(CFDateIntervalRef interval) {
    if (!interval) return NULL;
    struct __CFDateInterval *iv = (struct __CFDateInterval *)interval;
    return iv->_start ? (CFDateRef)CFRetain(iv->_start) : NULL;
}

CFDateRef CFDateIntervalCopyEndDate(CFDateIntervalRef interval) {
    if (!interval) return NULL;
    struct __CFDateInterval *iv = (struct __CFDateInterval *)interval;
    CFAbsoluteTime at = CFDateGetAbsoluteTime(iv->_start) + iv->_dur;
    return CFDateCreate(CFGetAllocator(interval), at);
}

CFTimeInterval CFDateIntervalGetDuration(CFDateIntervalRef interval) {
    if (!interval) return 0;
    return ((struct __CFDateInterval *)interval)->_dur;
}

CFComparisonResult CFDateIntervalCompare(CFDateIntervalRef a, CFDateIntervalRef b) {
    if (!a || !b) return kCFCompareEqualTo;
    struct __CFDateInterval *x = (struct __CFDateInterval *)a;
    struct __CFDateInterval *y = (struct __CFDateInterval *)b;
    CFAbsoluteTime sa = CFDateGetAbsoluteTime(x->_start);
    CFAbsoluteTime sb = CFDateGetAbsoluteTime(y->_start);
    if (sa < sb) return kCFCompareLessThan;
    if (sa > sb) return kCFCompareGreaterThan;
    if (x->_dur < y->_dur) return kCFCompareLessThan;
    if (x->_dur > y->_dur) return kCFCompareGreaterThan;
    return kCFCompareEqualTo;
}

Boolean CFDateIntervalContainsDate(CFDateIntervalRef interval, CFDateRef date) {
    if (!interval || !date) return false;
    struct __CFDateInterval *iv = (struct __CFDateInterval *)interval;
    CFAbsoluteTime s = CFDateGetAbsoluteTime(iv->_start);
    CFAbsoluteTime t = CFDateGetAbsoluteTime(date);
    return t >= s && t <= s + iv->_dur;
}

Boolean CFDateIntervalIntersectsDateInterval(CFDateIntervalRef a, CFDateIntervalRef b) {
    if (!a || !b) return false;
    struct __CFDateInterval *x = (struct __CFDateInterval *)a;
    struct __CFDateInterval *y = (struct __CFDateInterval *)b;
    CFAbsoluteTime xs = CFDateGetAbsoluteTime(x->_start), xe = xs + x->_dur;
    CFAbsoluteTime ys = CFDateGetAbsoluteTime(y->_start), ye = ys + y->_dur;
    CFAbsoluteTime lo = xs > ys ? xs : ys;
    CFAbsoluteTime hi = xe < ye ? xe : ye;
    return lo <= hi;
}

CFDateIntervalRef CFDateIntervalCreateIntersectionWithDateInterval(CFAllocatorRef allocator, CFDateIntervalRef a, CFDateIntervalRef b) {
    if (!a || !b) return NULL;
    struct __CFDateInterval *x = (struct __CFDateInterval *)a;
    struct __CFDateInterval *y = (struct __CFDateInterval *)b;
    CFAbsoluteTime xs = CFDateGetAbsoluteTime(x->_start), xe = xs + x->_dur;
    CFAbsoluteTime ys = CFDateGetAbsoluteTime(y->_start), ye = ys + y->_dur;
    CFAbsoluteTime lo = xs > ys ? xs : ys;
    CFAbsoluteTime hi = xe < ye ? xe : ye;
    if (lo > hi) return NULL;
    CFDateRef start = CFDateCreate(allocator, lo);
    if (!start) return NULL;
    CFDateIntervalRef r = f35NewInterval(allocator, start, hi - lo);
    CFRelease(start);
    return r;
}
