/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_COREMEDIA_CMTIMERANGE_H
#define EDEN_COREMEDIA_CMTIMERANGE_H

#include <CoreMedia/CMBase.h>
#include <CoreMedia/CMTime.h>
#include <CoreFoundation/CoreFoundation.h>

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 4)

typedef struct {
    CMTime start;
    CMTime duration;
} CMTimeRange;

typedef struct {
    CMTimeRange source;
    CMTimeRange target;
} CMTimeMapping;

#pragma pack(pop)

#define CMTIMERANGE_IS_VALID(range) \
    (CMTIME_IS_VALID((range).start) && CMTIME_IS_VALID((range).duration) && \
     ((range).duration.epoch == 0) && ((range).duration.value >= 0))
#define CMTIMERANGE_IS_INVALID(range) (!CMTIMERANGE_IS_VALID(range))
#define CMTIMERANGE_IS_INDEFINITE(range) \
    (CMTIMERANGE_IS_VALID(range) && (CMTIME_IS_INDEFINITE((range).start) || CMTIME_IS_INDEFINITE((range).duration)))
#define CMTIMERANGE_IS_EMPTY(range) \
    (CMTIMERANGE_IS_VALID(range) && (CMTIME_COMPARE_INLINE((range).duration, ==, kCMTimeZero)))

CM_EXPORT const CMTimeRange kCMTimeRangeZero;
CM_EXPORT const CMTimeRange kCMTimeRangeInvalid;
CM_EXPORT const CMTimeMapping kCMTimeMappingInvalid;

CM_EXPORT const CFStringRef kCMTimeRangeStartKey;
CM_EXPORT const CFStringRef kCMTimeRangeDurationKey;

CM_EXPORT CMTimeRange CMTimeRangeMake(CMTime start, CMTime duration);
CM_EXPORT CMTimeRange CMTimeRangeFromTimeToTime(CMTime start, CMTime end);
CM_EXPORT CMTime CMTimeRangeGetEnd(CMTimeRange range);
CM_EXPORT CMTimeRange CMTimeRangeGetIntersection(CMTimeRange range, CMTimeRange otherRange);
CM_EXPORT CMTimeRange CMTimeRangeGetUnion(CMTimeRange range, CMTimeRange otherRange);
CM_EXPORT Boolean CMTimeRangeContainsTime(CMTimeRange range, CMTime time);
CM_EXPORT Boolean CMTimeRangeContainsTimeRange(CMTimeRange range, CMTimeRange otherRange);
CM_EXPORT Boolean CMTimeRangeEqual(CMTimeRange range1, CMTimeRange range2);
CM_EXPORT CFDictionaryRef CMTimeRangeCopyAsDictionary(CMTimeRange range, CFAllocatorRef allocator);
CM_EXPORT CMTimeRange CMTimeRangeMakeFromDictionary(CFDictionaryRef dictionaryRepresentation);
CM_EXPORT CMTimeMapping CMTimeMappingMake(CMTimeRange source, CMTimeRange target);
CM_EXPORT CMTimeMapping CMTimeMappingMakeEmpty(CMTimeRange target);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREMEDIA_CMTIMERANGE_H */
