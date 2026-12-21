/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_COREMEDIA_CMSYNC_H
#define EDEN_COREMEDIA_CMSYNC_H

#include <CoreMedia/CMBase.h>
#include <CoreMedia/CMTime.h>
#include <CoreFoundation/CoreFoundation.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OpaqueCMClock *CMClockRef;
typedef struct OpaqueCMTimebase *CMTimebaseRef;
typedef CFTypeRef CMClockOrTimebaseRef;

enum {
    kCMClockError_MissingRequiredParameter    = -12745,
    kCMClockError_InvalidParameter            = -12746,
    kCMClockError_AllocationFailed            = -12747,
    kCMClockError_UnsupportedOperation        = -12756,

    kCMTimebaseError_MissingRequiredParameter = -12748,
    kCMTimebaseError_InvalidParameter         = -12749,
    kCMTimebaseError_AllocationFailed         = -12750,
    kCMTimebaseError_TimerIntervalTooShort    = -12751,
    kCMTimebaseError_ReadOnly                 = -12757,

    kCMSyncError_MissingRequiredParameter     = -12752,
    kCMSyncError_InvalidParameter             = -12753,
    kCMSyncError_AllocationFailed             = -12754,
    kCMSyncError_RateMustBeNonZero            = -12755
};

/* ---- CMClock ---- */
CM_EXPORT CFTypeID CMClockGetTypeID(void);
CM_EXPORT CMClockRef CMClockGetHostTimeClock(void);
CM_EXPORT CMTime CMClockGetTime(CMClockRef clock);
CM_EXPORT CMTime CMClockMakeHostTimeFromSystemUnits(uint64_t hostTime);
CM_EXPORT uint64_t CMClockConvertHostTimeToSystemUnits(CMTime hostTime);
CM_EXPORT OSStatus CMClockGetAnchorTime(CMClockRef clock, CMTime *clockTimeOut, CMTime *referenceClockTimeOut);
CM_EXPORT Boolean CMClockMightDrift(CMClockRef clock, CMClockRef otherClock);
CM_EXPORT void CMClockInvalidate(CMClockRef clock);

/* ---- CMAudioClock ---- */
CM_EXPORT OSStatus CMAudioClockCreate(CFAllocatorRef allocator, CMClockRef *clockOut);

/* ---- CMTimebase ---- */
CM_EXPORT CFTypeID CMTimebaseGetTypeID(void);

CM_EXPORT OSStatus CMTimebaseCreateWithSourceClock(
    CFAllocatorRef allocator,
    CMClockRef sourceClock,
    CMTimebaseRef *timebaseOut);

CM_EXPORT OSStatus CMTimebaseCreateWithMasterClock(
    CFAllocatorRef allocator,
    CMClockRef masterClock,
    CMTimebaseRef *timebaseOut);

CM_EXPORT OSStatus CMTimebaseCreateWithSourceTimebase(
    CFAllocatorRef allocator,
    CMTimebaseRef sourceTimebase,
    CMTimebaseRef *timebaseOut);

CM_EXPORT OSStatus CMTimebaseCreateWithMasterTimebase(
    CFAllocatorRef allocator,
    CMTimebaseRef masterTimebase,
    CMTimebaseRef *timebaseOut);

CM_EXPORT CMClockRef CMTimebaseCopySourceClock(CMTimebaseRef timebase);
CM_EXPORT CMClockRef CMTimebaseCopyMasterClock(CMTimebaseRef timebase);
CM_EXPORT CMClockRef CMTimebaseGetMasterClock(CMTimebaseRef timebase);
CM_EXPORT CMTimebaseRef CMTimebaseCopySourceTimebase(CMTimebaseRef timebase);
CM_EXPORT CMTimebaseRef CMTimebaseCopyMasterTimebase(CMTimebaseRef timebase);
CM_EXPORT CMTimebaseRef CMTimebaseGetMasterTimebase(CMTimebaseRef timebase);
CM_EXPORT CMClockOrTimebaseRef CMTimebaseCopySource(CMTimebaseRef timebase);
CM_EXPORT CMClockOrTimebaseRef CMTimebaseCopyMaster(CMTimebaseRef timebase);
CM_EXPORT CMClockOrTimebaseRef CMTimebaseGetMaster(CMTimebaseRef timebase);
CM_EXPORT CMClockRef CMTimebaseCopyUltimateSourceClock(CMTimebaseRef timebase);
CM_EXPORT CMClockRef CMTimebaseCopyUltimateMasterClock(CMTimebaseRef timebase);

CM_EXPORT CMTime CMTimebaseGetTime(CMTimebaseRef timebase);
CM_EXPORT CMTime CMTimebaseGetTimeWithTimeScale(
    CMTimebaseRef timebase,
    CMTimeScale timescale,
    CMTimeRoundingMethod method);

CM_EXPORT OSStatus CMTimebaseSetTime(CMTimebaseRef timebase, CMTime time);
CM_EXPORT OSStatus CMTimebaseSetAnchorTime(
    CMTimebaseRef timebase,
    CMTime timebaseTime,
    CMTime immediateSourceTime);

CM_EXPORT Float64 CMTimebaseGetRate(CMTimebaseRef timebase);
CM_EXPORT Float64 CMTimebaseGetEffectiveRate(CMTimebaseRef timebase);
CM_EXPORT OSStatus CMTimebaseSetRate(CMTimebaseRef timebase, Float64 rate);
CM_EXPORT OSStatus CMTimebaseSetRateAndAnchorTime(
    CMTimebaseRef timebase,
    Float64 rate,
    CMTime timebaseTime,
    CMTime immediateSourceTime);

/* ---- CMSync ---- */
CM_EXPORT CMTime CMSyncGetTime(CMClockOrTimebaseRef clockOrTimebase);
CM_EXPORT Float64 CMSyncGetRelativeRate(
    CMClockOrTimebaseRef ofClockOrTimebase,
    CMClockOrTimebaseRef relativeToClockOrTimebase);
CM_EXPORT OSStatus CMSyncGetRelativeRateAndAnchorTime(
    CMClockOrTimebaseRef ofClockOrTimebase,
    CMClockOrTimebaseRef relativeToClockOrTimebase,
    Float64 *outRelativeRate,
    CMTime *outOfClockOrTimebaseAnchorTime,
    CMTime *outRelativeToClockOrTimebaseAnchorTime);
CM_EXPORT CMTime CMSyncConvertTime(
    CMTime time,
    CMClockOrTimebaseRef fromClockOrTimebase,
    CMClockOrTimebaseRef toClockOrTimebase);
CM_EXPORT Boolean CMSyncMightDrift(
    CMClockOrTimebaseRef clockOrTimebase1,
    CMClockOrTimebaseRef clockOrTimebase2);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREMEDIA_CMSYNC_H */
