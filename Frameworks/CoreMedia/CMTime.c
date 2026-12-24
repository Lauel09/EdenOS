/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreMedia/CMTime.h>
#include <CoreMedia/CMTimeRange.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

const CMTime kCMTimeInvalid          = { 0, 0, 0, 0 };
const CMTime kCMTimeIndefinite       = { 0, 0, kCMTimeFlags_Valid | kCMTimeFlags_Indefinite, 0 };
const CMTime kCMTimePositiveInfinity = { 0, 0, kCMTimeFlags_Valid | kCMTimeFlags_PositiveInfinity, 0 };
const CMTime kCMTimeNegativeInfinity = { 0, 0, kCMTimeFlags_Valid | kCMTimeFlags_NegativeInfinity, 0 };
const CMTime kCMTimeZero             = { 0, 1, kCMTimeFlags_Valid, 0 };

const CFStringRef kCMTimeValueKey = CFSTR("value");
const CFStringRef kCMTimeScaleKey = CFSTR("timescale");
const CFStringRef kCMTimeEpochKey = CFSTR("epoch");
const CFStringRef kCMTimeFlagsKey = CFSTR("flags");

const CMTimeRange kCMTimeRangeZero = {
    { 0, 1, kCMTimeFlags_Valid, 0 },
    { 0, 1, kCMTimeFlags_Valid, 0 }
};
const CMTimeRange kCMTimeRangeInvalid = {
    { 0, 0, 0, 0 },
    { 0, 0, 0, 0 }
};
const CMTimeMapping kCMTimeMappingInvalid = {
    { { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
    { { 0, 0, 0, 0 }, { 0, 0, 0, 0 } }
};

const CFStringRef kCMTimeRangeStartKey    = CFSTR("start");
const CFStringRef kCMTimeRangeDurationKey = CFSTR("duration");

static uint64_t u64_gcd(uint64_t a, uint64_t b) {
    while (b != 0) {
        uint64_t t = a % b;
        a = b;
        b = t;
    }
    return a ? a : 1;
}

static int64_t div_round_i128(__int128 num, __int128 den, CMTimeRoundingMethod method, bool *did_round) {
    if (den < 0) {
        num = -num;
        den = -den;
    }
    __int128 q = num / den;
    __int128 r = num % den;
    if (r == 0) {
        *did_round = false;
        if (q > INT64_MAX) return INT64_MAX;
        if (q < INT64_MIN) return INT64_MIN;
        return (int64_t)q;
    }
    *did_round = true;
    __int128 abs_r = r < 0 ? -r : r;
    switch (method) {
        case kCMTimeRoundingMethod_RoundTowardZero:
            break;
        case kCMTimeRoundingMethod_RoundAwayFromZero:
            if (num > 0) q += 1;
            else q -= 1;
            break;
        case kCMTimeRoundingMethod_RoundTowardPositiveInfinity:
            if (num > 0) q += 1;
            break;
        case kCMTimeRoundingMethod_RoundTowardNegativeInfinity:
            if (num < 0) q -= 1;
            break;
        case kCMTimeRoundingMethod_QuickTime:
            /* Round toward zero if shrinking timescale, half away otherwise; approximate as half-away */
            if (abs_r * 2 >= den) {
                if (num > 0) q += 1;
                else q -= 1;
            }
            break;
        case kCMTimeRoundingMethod_RoundHalfAwayFromZero:
        default:
            if (abs_r * 2 >= den) {
                if (num > 0) q += 1;
                else q -= 1;
            }
            break;
    }
    if (q > INT64_MAX) return INT64_MAX;
    if (q < INT64_MIN) return INT64_MIN;
    return (int64_t)q;
}

CMTime CMTimeMake(int64_t value, int32_t timescale) {
    return CMTimeMakeWithEpoch(value, timescale, 0);
}

CMTime CMTimeMakeWithEpoch(int64_t value, int32_t timescale, int64_t epoch) {
    if (timescale <= 0) {
        return kCMTimeInvalid;
    }
    CMTime t;
    t.value = value;
    t.timescale = timescale;
    t.flags = kCMTimeFlags_Valid;
    t.epoch = epoch;
    return t;
}

CMTime CMTimeMakeWithSeconds(Float64 seconds, int32_t preferredTimescale) {
    if (isinf(seconds)) {
        return seconds > 0 ? kCMTimePositiveInfinity : kCMTimeNegativeInfinity;
    }
    if (preferredTimescale <= 0) {
        return kCMTimeInvalid;
    }
    if (isnan(seconds)) {
        CMTime t = CMTimeMake(0, preferredTimescale);
        t.flags |= kCMTimeFlags_HasBeenRounded;
        return t;
    }
    double scaled = seconds * (double)preferredTimescale;
    double rounded = round(scaled);
    if (rounded >= (double)INT64_MAX) return kCMTimePositiveInfinity;
    if (rounded <= (double)INT64_MIN) return kCMTimeNegativeInfinity;
    CMTime t = CMTimeMake((int64_t)rounded, preferredTimescale);
    if (fabs(scaled - rounded) > 1e-9) {
        t.flags |= kCMTimeFlags_HasBeenRounded;
    }
    return t;
}

Float64 CMTimeGetSeconds(CMTime time) {
    if (CMTIME_IS_INVALID(time) || CMTIME_IS_INDEFINITE(time)) {
        return NAN;
    }
    if (CMTIME_IS_POSITIVE_INFINITY(time)) return INFINITY;
    if (CMTIME_IS_NEGATIVE_INFINITY(time)) return -INFINITY;
    if (time.timescale == 0) return NAN;
    return (Float64)time.value / (Float64)time.timescale;
}

CMTime CMTimeConvertScale(CMTime time, int32_t newTimescale, CMTimeRoundingMethod method) {
    if (CMTIME_IS_INVALID(time)) return kCMTimeInvalid;
    if (CMTIME_IS_INDEFINITE(time)) return kCMTimeIndefinite;
    if (CMTIME_IS_POSITIVE_INFINITY(time)) return kCMTimePositiveInfinity;
    if (CMTIME_IS_NEGATIVE_INFINITY(time)) return kCMTimeNegativeInfinity;
    if (newTimescale <= 0 || time.timescale <= 0) return kCMTimeInvalid;
    if (time.timescale == newTimescale) return time;

    CMTimeRoundingMethod eff_method = method;
    if (method == kCMTimeRoundingMethod_QuickTime) {
        eff_method = (newTimescale < time.timescale)
            ? kCMTimeRoundingMethod_RoundTowardZero
            : kCMTimeRoundingMethod_RoundHalfAwayFromZero;
    }

    __int128 num = (__int128)time.value * (__int128)newTimescale;
    __int128 den = (__int128)time.timescale;
    bool did_round = false;
    int64_t val = div_round_i128(num, den, eff_method, &did_round);

    CMTime out;
    out.value = val;
    out.timescale = newTimescale;
    out.flags = kCMTimeFlags_Valid | (time.flags & kCMTimeFlags_HasBeenRounded);
    if (did_round) out.flags |= kCMTimeFlags_HasBeenRounded;
    out.epoch = time.epoch;
    return out;
}

CMTime CMTimeAdd(CMTime lhs, CMTime rhs) {
    if (CMTIME_IS_INVALID(lhs) || CMTIME_IS_INVALID(rhs)) return kCMTimeInvalid;
    if (CMTIME_IS_INDEFINITE(lhs) || CMTIME_IS_INDEFINITE(rhs)) return kCMTimeIndefinite;
    if (CMTIME_IS_POSITIVE_INFINITY(lhs)) {
        return CMTIME_IS_NEGATIVE_INFINITY(rhs) ? kCMTimeInvalid : kCMTimePositiveInfinity;
    }
    if (CMTIME_IS_NEGATIVE_INFINITY(lhs)) {
        return CMTIME_IS_POSITIVE_INFINITY(rhs) ? kCMTimeInvalid : kCMTimeNegativeInfinity;
    }
    if (CMTIME_IS_POSITIVE_INFINITY(rhs)) return kCMTimePositiveInfinity;
    if (CMTIME_IS_NEGATIVE_INFINITY(rhs)) return kCMTimeNegativeInfinity;

    if (lhs.timescale == 0) return rhs;
    if (rhs.timescale == 0) return lhs;

    int64_t out_epoch = 0;
    if (lhs.epoch == rhs.epoch) {
        out_epoch = 0;
    } else if (lhs.epoch == 0) {
        out_epoch = rhs.epoch;
    } else if (rhs.epoch == 0) {
        out_epoch = lhs.epoch;
    } else {
        return kCMTimeInvalid;
    }

    uint64_t g = u64_gcd((uint64_t)lhs.timescale, (uint64_t)rhs.timescale);
    __int128 lcm = ((__int128)lhs.timescale / (__int128)g) * (__int128)rhs.timescale;
    uint32_t rounded_flag = (lhs.flags | rhs.flags) & kCMTimeFlags_HasBeenRounded;

    if (lcm <= kCMTimeMaxTimescale) {
        __int128 s1 = (__int128)lhs.value * (lcm / lhs.timescale);
        __int128 s2 = (__int128)rhs.value * (lcm / rhs.timescale);
        __int128 sum = s1 + s2;
        if (sum >= INT64_MIN && sum <= INT64_MAX) {
            CMTime out = CMTimeMakeWithEpoch((int64_t)sum, (int32_t)lcm, out_epoch);
            out.flags |= rounded_flag;
            return out;
        }
    }

    int32_t target_ts = lhs.timescale > rhs.timescale ? lhs.timescale : rhs.timescale;
    __int128 num = (__int128)lhs.value * (__int128)rhs.timescale +
                   (__int128)rhs.value * (__int128)lhs.timescale;
    __int128 den = (__int128)lhs.timescale * (__int128)rhs.timescale;
    bool did_round = false;
    int64_t val = div_round_i128(num * target_ts, den, kCMTimeRoundingMethod_Default, &did_round);
    CMTime out = CMTimeMakeWithEpoch(val, target_ts, out_epoch);
    out.flags |= rounded_flag | (did_round ? kCMTimeFlags_HasBeenRounded : 0);
    return out;
}

CMTime CMTimeSubtract(CMTime lhs, CMTime rhs) {
    if (CMTIME_IS_INVALID(lhs) || CMTIME_IS_INVALID(rhs)) return kCMTimeInvalid;
    if (CMTIME_IS_INDEFINITE(lhs) || CMTIME_IS_INDEFINITE(rhs)) return kCMTimeIndefinite;
    CMTime neg_rhs = rhs;
    if (CMTIME_IS_POSITIVE_INFINITY(rhs)) {
        neg_rhs = kCMTimeNegativeInfinity;
    } else if (CMTIME_IS_NEGATIVE_INFINITY(rhs)) {
        neg_rhs = kCMTimePositiveInfinity;
    } else if (CMTIME_IS_NUMERIC(rhs)) {
        neg_rhs.value = -rhs.value;
    }
    return CMTimeAdd(lhs, neg_rhs);
}

CMTime CMTimeMultiply(CMTime time, int32_t multiplier) {
    if (CMTIME_IS_INVALID(time)) return kCMTimeInvalid;
    if (CMTIME_IS_INDEFINITE(time)) return kCMTimeIndefinite;
    if (CMTIME_IS_POSITIVE_INFINITY(time)) {
        return multiplier >= 0 ? kCMTimePositiveInfinity : kCMTimeNegativeInfinity;
    }
    if (CMTIME_IS_NEGATIVE_INFINITY(time)) {
        return multiplier >= 0 ? kCMTimeNegativeInfinity : kCMTimePositiveInfinity;
    }
    __int128 prod = (__int128)time.value * (__int128)multiplier;
    if (prod > INT64_MAX) return kCMTimePositiveInfinity;
    if (prod < INT64_MIN) return kCMTimeNegativeInfinity;
    CMTime out = time;
    out.value = (int64_t)prod;
    return out;
}

CMTime CMTimeMultiplyByFloat64(CMTime time, Float64 multiplier) {
    if (CMTIME_IS_INVALID(time) || isnan(multiplier)) return kCMTimeInvalid;
    if (CMTIME_IS_INDEFINITE(time)) return kCMTimeIndefinite;
    if (isinf(multiplier)) {
        if (CMTIME_IS_NUMERIC(time) && time.value == 0) return kCMTimeIndefinite;
        bool pos = (CMTIME_IS_POSITIVE_INFINITY(time) || (CMTIME_IS_NUMERIC(time) && time.value > 0)) == (multiplier > 0);
        return pos ? kCMTimePositiveInfinity : kCMTimeNegativeInfinity;
    }
    if (!CMTIME_IS_NUMERIC(time)) {
        if (multiplier == 0.0) return kCMTimeIndefinite;
        bool pos = CMTIME_IS_POSITIVE_INFINITY(time) == (multiplier > 0.0);
        return pos ? kCMTimePositiveInfinity : kCMTimeNegativeInfinity;
    }
    double scaled = (double)time.value * multiplier;
    double rounded = round(scaled);
    if (rounded >= (double)INT64_MAX) return kCMTimePositiveInfinity;
    if (rounded <= (double)INT64_MIN) return kCMTimeNegativeInfinity;
    CMTime out = time;
    out.value = (int64_t)rounded;
    if (fabs(scaled - rounded) > 1e-9) out.flags |= kCMTimeFlags_HasBeenRounded;
    return out;
}

CMTime CMTimeMultiplyByRatio(CMTime time, int32_t multiplier, int32_t divisor) {
    if (CMTIME_IS_INVALID(time)) return kCMTimeInvalid;
    if (CMTIME_IS_INDEFINITE(time)) return kCMTimeIndefinite;
    if (divisor == 0) {
        if (CMTIME_IS_NUMERIC(time)) {
            __int128 prod = (__int128)time.value * (__int128)multiplier;
            if (prod == 0) return kCMTimeIndefinite;
            return prod > 0 ? kCMTimePositiveInfinity : kCMTimeNegativeInfinity;
        }
        return kCMTimeIndefinite;
    }
    if (!CMTIME_IS_NUMERIC(time)) {
        if (multiplier == 0) return kCMTimeIndefinite;
        bool same_sign = (multiplier > 0) == (divisor > 0);
        bool pos = CMTIME_IS_POSITIVE_INFINITY(time) ? same_sign : !same_sign;
        return pos ? kCMTimePositiveInfinity : kCMTimeNegativeInfinity;
    }
    __int128 num = (__int128)time.value * (__int128)multiplier;
    __int128 den = (__int128)divisor;
    bool did_round = false;
    int64_t val = div_round_i128(num, den, kCMTimeRoundingMethod_RoundHalfAwayFromZero, &did_round);
    CMTime out = time;
    out.value = val;
    if (did_round) out.flags |= kCMTimeFlags_HasBeenRounded;
    return out;
}

static int cmtime_rank(CMTime t) {
    if (CMTIME_IS_NEGATIVE_INFINITY(t)) return 0;
    if (CMTIME_IS_NUMERIC(t)) return 1;
    if (CMTIME_IS_INDEFINITE(t)) return 2;
    if (CMTIME_IS_POSITIVE_INFINITY(t)) return 3;
    return 4; /* invalid */
}

int32_t CMTimeCompare(CMTime time1, CMTime time2) {
    int r1 = cmtime_rank(time1);
    int r2 = cmtime_rank(time2);
    if (r1 != r2) return r1 < r2 ? -1 : 1;
    if (r1 != 1) return 0; /* both same non-numeric category */

    if (time1.epoch != time2.epoch) {
        return time1.epoch < time2.epoch ? -1 : 1;
    }
    if (time1.timescale == time2.timescale) {
        if (time1.value < time2.value) return -1;
        if (time1.value > time2.value) return 1;
        return 0;
    }
    __int128 lhs = (__int128)time1.value * (__int128)time2.timescale;
    __int128 rhs = (__int128)time2.value * (__int128)time1.timescale;
    if (lhs < rhs) return -1;
    if (lhs > rhs) return 1;
    return 0;
}

CMTime CMTimeMinimum(CMTime time1, CMTime time2) {
    return CMTimeCompare(time1, time2) <= 0 ? time1 : time2;
}

CMTime CMTimeMaximum(CMTime time1, CMTime time2) {
    return CMTimeCompare(time1, time2) >= 0 ? time1 : time2;
}

CMTime CMTimeAbsoluteValue(CMTime time) {
    if (CMTIME_IS_INVALID(time)) return kCMTimeInvalid;
    if (CMTIME_IS_INDEFINITE(time)) return kCMTimeIndefinite;
    if (CMTIME_IS_NEGATIVE_INFINITY(time)) return kCMTimePositiveInfinity;
    if (CMTIME_IS_POSITIVE_INFINITY(time)) return kCMTimePositiveInfinity;
    CMTime out = time;
    if (out.value < 0) {
        out.value = (out.value == INT64_MIN) ? INT64_MAX : -out.value;
    }
    return out;
}

CFDictionaryRef CMTimeCopyAsDictionary(CMTime time, CFAllocatorRef allocator) {
    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        alloc, 4, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) return NULL;

    CFNumberRef v = CFNumberCreate(alloc, kCFNumberSInt64Type, &time.value);
    CFNumberRef s = CFNumberCreate(alloc, kCFNumberSInt32Type, &time.timescale);
    CFNumberRef e = CFNumberCreate(alloc, kCFNumberSInt64Type, &time.epoch);
    int32_t fl = (int32_t)time.flags;
    CFNumberRef f = CFNumberCreate(alloc, kCFNumberSInt32Type, &fl);

    if (v) { CFDictionarySetValue(dict, kCMTimeValueKey, v); CFRelease(v); }
    if (s) { CFDictionarySetValue(dict, kCMTimeScaleKey, s); CFRelease(s); }
    if (e) { CFDictionarySetValue(dict, kCMTimeEpochKey, e); CFRelease(e); }
    if (f) { CFDictionarySetValue(dict, kCMTimeFlagsKey, f); CFRelease(f); }
    return dict;
}

CMTime CMTimeMakeFromDictionary(CFDictionaryRef dict) {
    if (!dict) return kCMTimeInvalid;
    CFNumberRef v = (CFNumberRef)CFDictionaryGetValue(dict, kCMTimeValueKey);
    CFNumberRef s = (CFNumberRef)CFDictionaryGetValue(dict, kCMTimeScaleKey);
    CFNumberRef e = (CFNumberRef)CFDictionaryGetValue(dict, kCMTimeEpochKey);
    CFNumberRef f = (CFNumberRef)CFDictionaryGetValue(dict, kCMTimeFlagsKey);
    if (!v || !s || !e || !f) return kCMTimeInvalid;
    CMTime t = kCMTimeInvalid;
    int32_t fl = 0;
    if (!CFNumberGetValue(v, kCFNumberSInt64Type, &t.value)) return kCMTimeInvalid;
    if (!CFNumberGetValue(s, kCFNumberSInt32Type, &t.timescale)) return kCMTimeInvalid;
    if (!CFNumberGetValue(e, kCFNumberSInt64Type, &t.epoch)) return kCMTimeInvalid;
    if (!CFNumberGetValue(f, kCFNumberSInt32Type, &fl)) return kCMTimeInvalid;
    t.flags = (CMTimeFlags)fl;
    return t;
}

CFStringRef CMTimeCopyDescription(CFAllocatorRef allocator, CMTime time) {
    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    char buf[128];
    if (CMTIME_IS_INVALID(time)) {
        snprintf(buf, sizeof(buf), "{INVALID}");
    } else if (CMTIME_IS_INDEFINITE(time)) {
        snprintf(buf, sizeof(buf), "{INDEFINITE}");
    } else if (CMTIME_IS_POSITIVE_INFINITY(time)) {
        snprintf(buf, sizeof(buf), "{+INFINITY}");
    } else if (CMTIME_IS_NEGATIVE_INFINITY(time)) {
        snprintf(buf, sizeof(buf), "{-INFINITY}");
    } else {
        snprintf(buf, sizeof(buf), "{%lld/%d = %.3f}",
                 (long long)time.value, (int)time.timescale, CMTimeGetSeconds(time));
    }
    return CFStringCreateWithCString(alloc, buf, kCFStringEncodingUTF8);
}

/* ---- CMTimeRange & CMTimeMapping ---- */

CMTimeRange CMTimeRangeMake(CMTime start, CMTime duration) {
    CMTimeRange r;
    r.start = start;
    r.duration = duration;
    if (CMTIMERANGE_IS_INVALID(r)) return kCMTimeRangeInvalid;
    return r;
}

CMTimeRange CMTimeRangeFromTimeToTime(CMTime start, CMTime end) {
    if (CMTIME_IS_INVALID(start) || CMTIME_IS_INVALID(end)) return kCMTimeRangeInvalid;
    if (CMTimeCompare(start, end) > 0) {
        CMTime tmp = start;
        start = end;
        end = tmp;
    }
    CMTime dur = CMTimeSubtract(end, start);
    dur.epoch = 0;
    return CMTimeRangeMake(start, dur);
}

CMTime CMTimeRangeGetEnd(CMTimeRange range) {
    if (CMTIMERANGE_IS_INVALID(range)) return kCMTimeInvalid;
    return CMTimeAdd(range.start, range.duration);
}

CMTimeRange CMTimeRangeGetIntersection(CMTimeRange range, CMTimeRange otherRange) {
    if (CMTIMERANGE_IS_INVALID(range) || CMTIMERANGE_IS_INVALID(otherRange)) {
        return kCMTimeRangeInvalid;
    }
    CMTime start = CMTimeMaximum(range.start, otherRange.start);
    CMTime end1 = CMTimeRangeGetEnd(range);
    CMTime end2 = CMTimeRangeGetEnd(otherRange);
    CMTime end = CMTimeMinimum(end1, end2);
    if (CMTimeCompare(start, end) >= 0) {
        return kCMTimeRangeZero;
    }
    return CMTimeRangeFromTimeToTime(start, end);
}

CMTimeRange CMTimeRangeGetUnion(CMTimeRange range, CMTimeRange otherRange) {
    if (CMTIMERANGE_IS_INVALID(range) || CMTIMERANGE_IS_INVALID(otherRange)) {
        return kCMTimeRangeInvalid;
    }
    if (CMTIMERANGE_IS_EMPTY(range)) return otherRange;
    if (CMTIMERANGE_IS_EMPTY(otherRange)) return range;
    CMTime start = CMTimeMinimum(range.start, otherRange.start);
    CMTime end = CMTimeMaximum(CMTimeRangeGetEnd(range), CMTimeRangeGetEnd(otherRange));
    return CMTimeRangeFromTimeToTime(start, end);
}

Boolean CMTimeRangeContainsTime(CMTimeRange range, CMTime time) {
    if (CMTIMERANGE_IS_INVALID(range) || CMTIME_IS_INVALID(time)) return false;
    if (CMTimeCompare(time, range.start) < 0) return false;
    CMTime end = CMTimeRangeGetEnd(range);
    if (CMTIMERANGE_IS_EMPTY(range)) return false;
    return CMTimeCompare(time, end) < 0;
}

Boolean CMTimeRangeContainsTimeRange(CMTimeRange range, CMTimeRange otherRange) {
    if (CMTIMERANGE_IS_INVALID(range) || CMTIMERANGE_IS_INVALID(otherRange)) return false;
    if (CMTIMERANGE_IS_EMPTY(otherRange)) {
        return CMTimeRangeContainsTime(range, otherRange.start);
    }
    if (CMTimeCompare(otherRange.start, range.start) < 0) return false;
    return CMTimeCompare(CMTimeRangeGetEnd(otherRange), CMTimeRangeGetEnd(range)) <= 0;
}

Boolean CMTimeRangeEqual(CMTimeRange range1, CMTimeRange range2) {
    if (CMTIMERANGE_IS_INVALID(range1) && CMTIMERANGE_IS_INVALID(range2)) return true;
    if (CMTIMERANGE_IS_INVALID(range1) || CMTIMERANGE_IS_INVALID(range2)) return false;
    return CMTimeCompare(range1.start, range2.start) == 0 &&
           CMTimeCompare(range1.duration, range2.duration) == 0;
}

CFDictionaryRef CMTimeRangeCopyAsDictionary(CMTimeRange range, CFAllocatorRef allocator) {
    if (CMTIMERANGE_IS_INVALID(range)) return NULL;
    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    CFDictionaryRef sd = CMTimeCopyAsDictionary(range.start, alloc);
    CFDictionaryRef dd = CMTimeCopyAsDictionary(range.duration, alloc);
    if (!sd || !dd) {
        if (sd) CFRelease(sd);
        if (dd) CFRelease(dd);
        return NULL;
    }
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        alloc, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (dict) {
        CFDictionarySetValue(dict, kCMTimeRangeStartKey, sd);
        CFDictionarySetValue(dict, kCMTimeRangeDurationKey, dd);
    }
    CFRelease(sd);
    CFRelease(dd);
    return dict;
}

CMTimeRange CMTimeRangeMakeFromDictionary(CFDictionaryRef dict) {
    if (!dict) return kCMTimeRangeInvalid;
    CFDictionaryRef sd = (CFDictionaryRef)CFDictionaryGetValue(dict, kCMTimeRangeStartKey);
    CFDictionaryRef dd = (CFDictionaryRef)CFDictionaryGetValue(dict, kCMTimeRangeDurationKey);
    if (!sd || !dd) return kCMTimeRangeInvalid;
    return CMTimeRangeMake(CMTimeMakeFromDictionary(sd), CMTimeMakeFromDictionary(dd));
}

CMTimeMapping CMTimeMappingMake(CMTimeRange source, CMTimeRange target) {
    CMTimeMapping m;
    m.source = source;
    m.target = target;
    return m;
}

CMTimeMapping CMTimeMappingMakeEmpty(CMTimeRange target) {
    CMTimeMapping m;
    m.source = kCMTimeRangeInvalid;
    m.target = target;
    return m;
}
