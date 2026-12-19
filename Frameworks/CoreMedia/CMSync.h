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
typedef CFTypeRef CMClockOrTimebaseRef;

CM_EXPORT CFTypeID CMClockGetTypeID(void);
CM_EXPORT CMClockRef CMClockGetHostTimeClock(void);
CM_EXPORT CMTime CMClockGetTime(CMClockRef clock);
CM_EXPORT CMTime CMClockMakeHostTimeFromSystemUnits(uint64_t hostTime);
CM_EXPORT uint64_t CMClockConvertHostTimeToSystemUnits(CMTime hostTime);
CM_EXPORT CMTime CMSyncGetTime(CMClockOrTimebaseRef clockOrTimebase);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREMEDIA_CMSYNC_H */
