/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_COREMEDIA_CMTIME_H
#define EDEN_COREMEDIA_CMTIME_H

#include <CoreMedia/CMBase.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 4)

typedef int64_t CMTimeValue;
typedef int32_t CMTimeScale;
typedef int64_t CMTimeEpoch;

typedef uint32_t CMTimeFlags;
enum {
    kCMTimeFlags_Valid                = 1UL << 0,
    kCMTimeFlags_HasBeenRounded       = 1UL << 1,
    kCMTimeFlags_PositiveInfinity     = 1UL << 2,
    kCMTimeFlags_NegativeInfinity     = 1UL << 3,
    kCMTimeFlags_Indefinite           = 1UL << 4,
    kCMTimeFlags_ImpliedValueFlagsMask =
        kCMTimeFlags_PositiveInfinity |
        kCMTimeFlags_NegativeInfinity |
        kCMTimeFlags_Indefinite
};

typedef struct {
    CMTimeValue value;
    CMTimeScale timescale;
    CMTimeFlags flags;
    CMTimeEpoch epoch;
} CMTime;

#pragma pack(pop)

typedef uint32_t CMTimeRoundingMethod;
enum {
    kCMTimeRoundingMethod_RoundHalfAwayFromZero     = 1,
    kCMTimeRoundingMethod_RoundTowardZero           = 2,
    kCMTimeRoundingMethod_RoundAwayFromZero         = 3,
    kCMTimeRoundingMethod_QuickTime                 = 4,
    kCMTimeRoundingMethod_RoundTowardPositiveInfinity = 5,
    kCMTimeRoundingMethod_RoundTowardNegativeInfinity = 6,
    kCMTimeRoundingMethod_Default = kCMTimeRoundingMethod_RoundHalfAwayFromZero
};

#define kCMTimeMaxTimescale 0x7fffffffL

#define CMTIME_IS_VALID(time)              (((time).flags & kCMTimeFlags_Valid) != 0)
#define CMTIME_IS_INVALID(time)            (!CMTIME_IS_VALID(time))
#define CMTIME_IS_POSITIVE_INFINITY(time)  (CMTIME_IS_VALID(time) && (((time).flags & kCMTimeFlags_PositiveInfinity) != 0))
#define CMTIME_IS_NEGATIVE_INFINITY(time)  (CMTIME_IS_VALID(time) && (((time).flags & kCMTimeFlags_NegativeInfinity) != 0))
#define CMTIME_IS_INDEFINITE(time)         (CMTIME_IS_VALID(time) && (((time).flags & kCMTimeFlags_Indefinite) != 0))
#define CMTIME_IS_NUMERIC(time)            (((time).flags & (kCMTimeFlags_Valid | kCMTimeFlags_ImpliedValueFlagsMask)) == kCMTimeFlags_Valid)
#define CMTIME_HAS_BEEN_ROUNDED(time)      (CMTIME_IS_NUMERIC(time) && (((time).flags & kCMTimeFlags_HasBeenRounded) != 0))
#define CMTIME_COMPARE_INLINE(time1, comparator, time2) (CMTimeCompare((time1), (time2)) comparator 0)

CM_EXPORT const CMTime kCMTimeInvalid;
CM_EXPORT const CMTime kCMTimeIndefinite;
CM_EXPORT const CMTime kCMTimePositiveInfinity;
CM_EXPORT const CMTime kCMTimeNegativeInfinity;
CM_EXPORT const CMTime kCMTimeZero;

CM_EXPORT const CFStringRef kCMTimeValueKey;
CM_EXPORT const CFStringRef kCMTimeScaleKey;
CM_EXPORT const CFStringRef kCMTimeEpochKey;
CM_EXPORT const CFStringRef kCMTimeFlagsKey;

CM_EXPORT CMTime CMTimeMake(int64_t value, int32_t timescale);
CM_EXPORT CMTime CMTimeMakeWithEpoch(int64_t value, int32_t timescale, int64_t epoch);
CM_EXPORT CMTime CMTimeMakeWithSeconds(Float64 seconds, int32_t preferredTimescale);
CM_EXPORT Float64 CMTimeGetSeconds(CMTime time);
CM_EXPORT CMTime CMTimeConvertScale(CMTime time, int32_t newTimescale, CMTimeRoundingMethod method);
CM_EXPORT CMTime CMTimeAdd(CMTime lhs, CMTime rhs);
CM_EXPORT CMTime CMTimeSubtract(CMTime lhs, CMTime rhs);
CM_EXPORT CMTime CMTimeMultiply(CMTime time, int32_t multiplier);
CM_EXPORT CMTime CMTimeMultiplyByFloat64(CMTime time, Float64 multiplier);
CM_EXPORT CMTime CMTimeMultiplyByRatio(CMTime time, int32_t multiplier, int32_t divisor);
CM_EXPORT int32_t CMTimeCompare(CMTime time1, CMTime time2);
CM_EXPORT CMTime CMTimeMinimum(CMTime time1, CMTime time2);
CM_EXPORT CMTime CMTimeMaximum(CMTime time1, CMTime time2);
CM_EXPORT CMTime CMTimeAbsoluteValue(CMTime time);
CM_EXPORT CFDictionaryRef CMTimeCopyAsDictionary(CMTime time, CFAllocatorRef allocator);
CM_EXPORT CMTime CMTimeMakeFromDictionary(CFDictionaryRef dictionaryRepresentation);
CM_EXPORT CFStringRef CMTimeCopyDescription(CFAllocatorRef allocator, CMTime time);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREMEDIA_CMTIME_H */
