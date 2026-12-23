/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_FORCEFEEDBACK_H
#define EDEN_FORCEFEEDBACK_H

#include <CoreFoundation/CoreFoundation.h>
#include "ForceFeedbackConstants.h"
#include <MacTypes.h>
#include <mach/mach.h>

#if defined(__cplusplus)
extern "C" {
#endif

#if !defined(FF_EXPORT)
#define FF_EXPORT __attribute__((visibility("default"))) extern
#endif

#ifndef __IOKIT_IOTYPES_H
typedef mach_port_t io_service_t;
typedef uint32_t IOByteCount;
#endif

struct FFCONSTANTFORCE {
    LONG lMagnitude;
};
typedef struct FFCONSTANTFORCE FFCONSTANTFORCE;
typedef FFCONSTANTFORCE *PFFCONSTANTFORCE;

struct FFRAMPFORCE {
    LONG lStart;
    LONG lEnd;
};
typedef struct FFRAMPFORCE FFRAMPFORCE;
typedef FFRAMPFORCE *PFFRAMPFORCE;

struct FFPERIODIC {
    DWORD dwMagnitude;
    LONG lOffset;
    DWORD dwPhase;
    DWORD dwPeriod;
};
typedef struct FFPERIODIC FFPERIODIC;
typedef FFPERIODIC *PFFPERIODIC;

struct FFCONDITION {
    LONG lOffset;
    LONG lPositiveCoefficient;
    LONG lNegativeCoefficient;
    DWORD dwPositiveSaturation;
    DWORD dwNegativeSaturation;
    LONG lDeadBand;
};
typedef struct FFCONDITION FFCONDITION;
typedef FFCONDITION *PFFCONDITION;

struct FFCUSTOMFORCE {
    DWORD cChannels;
    DWORD dwSamplePeriod;
    DWORD cSamples;
    LPLONG rglForceData;
};
typedef struct FFCUSTOMFORCE FFCUSTOMFORCE;
typedef FFCUSTOMFORCE *PFFCUSTOMFORCE;

struct FFENVELOPE {
    DWORD dwSize;
    DWORD dwAttackLevel;
    DWORD dwAttackTime;
    DWORD dwFadeLevel;
    DWORD dwFadeTime;
};
typedef struct FFENVELOPE FFENVELOPE;
typedef FFENVELOPE *PFFENVELOPE;

struct FFEFFECT {
    DWORD dwSize;
    DWORD dwFlags;
    DWORD dwDuration;
    DWORD dwSamplePeriod;
    DWORD dwGain;
    DWORD dwTriggerButton;
    DWORD dwTriggerRepeatInterval;
    DWORD cAxes;
    LPDWORD rgdwAxes;
    LPLONG rglDirection;
    PFFENVELOPE lpEnvelope;
    DWORD cbTypeSpecificParams;
    void *lpvTypeSpecificParams;
    DWORD dwStartDelay;
};
typedef struct FFEFFECT FFEFFECT;
typedef FFEFFECT *PFFEFFECT;

struct FFEFFESCAPE {
    DWORD dwSize;
    DWORD dwCommand;
    void *lpvInBuffer;
    DWORD cbInBuffer;
    void *lpvOutBuffer;
    DWORD cbOutBuffer;
};
typedef struct FFEFFESCAPE FFEFFESCAPE;
typedef FFEFFESCAPE *PFFEFFESCAPE;

struct FFCAPABILITIES {
    NumVersion ffSpecVer;
    UInt32 supportedEffects;
    UInt32 emulatedEffects;
    UInt32 subType;
    UInt32 numFfAxes;
    UInt8 ffAxes[32];
    UInt32 storageCapacity;
    UInt32 playbackCapacity;
    NumVersion firmwareVer;
    NumVersion hardwareVer;
    NumVersion driverVer;
};
typedef struct FFCAPABILITIES FFCAPABILITIES;
typedef FFCAPABILITIES *PFFCAPABILITIES;

typedef struct __FFDHIDDEN *FFDeviceObjectReference;
typedef struct __FFEHIDDEN *FFEffectObjectReference;

FF_EXPORT HRESULT FFIsForceFeedback(io_service_t hidDevice);
FF_EXPORT HRESULT FFCreateDevice(io_service_t hidDevice,
                                 FFDeviceObjectReference *pDeviceReference);
FF_EXPORT HRESULT FFReleaseDevice(FFDeviceObjectReference deviceReference);
FF_EXPORT HRESULT FFDeviceGetForceFeedbackCapabilities(FFDeviceObjectReference deviceReference,
                                                       PFFCAPABILITIES pFFCapabilities);
FF_EXPORT HRESULT FFDeviceCreateEffect(FFDeviceObjectReference deviceReference, CFUUIDRef uuidRef,
                                       FFEFFECT *pEffectDefinition,
                                       FFEffectObjectReference *pEffectReference);
FF_EXPORT HRESULT FFDeviceReleaseEffect(FFDeviceObjectReference deviceReference,
                                        FFEffectObjectReference effectReference);
FF_EXPORT HRESULT FFDeviceEscape(FFDeviceObjectReference deviceReference,
                                 FFEFFESCAPE *pFFEffectEscape);
FF_EXPORT HRESULT FFDeviceGetForceFeedbackState(FFDeviceObjectReference deviceReference,
                                                FFState *pFFState);
FF_EXPORT HRESULT FFDeviceSendForceFeedbackCommand(FFDeviceObjectReference deviceReference,
                                                   FFCommandFlag flags);
FF_EXPORT HRESULT FFDeviceSetForceFeedbackProperty(FFDeviceObjectReference deviceReference,
                                                   FFProperty property, void *pValue);
FF_EXPORT HRESULT FFDeviceGetForceFeedbackProperty(FFDeviceObjectReference deviceReference,
                                                   FFProperty property, void *pValue,
                                                   IOByteCount valueSize);
FF_EXPORT HRESULT FFEffectDownload(FFEffectObjectReference effectReference);
FF_EXPORT HRESULT FFEffectUnload(FFEffectObjectReference effectReference);
FF_EXPORT HRESULT FFEffectEscape(FFEffectObjectReference effectReference,
                                 FFEFFESCAPE *pFFEffectEscape);
FF_EXPORT HRESULT FFEffectGetEffectStatus(FFEffectObjectReference effectReference,
                                          FFEffectStatusFlag *pFlags);
FF_EXPORT HRESULT FFEffectGetParameters(FFEffectObjectReference effectReference,
                                        FFEFFECT *pFFEffect, FFEffectParameterFlag flags);
FF_EXPORT HRESULT FFEffectSetParameters(FFEffectObjectReference effectReference,
                                        FFEFFECT *pFFEffect, FFEffectParameterFlag flags);
FF_EXPORT HRESULT FFEffectStart(FFEffectObjectReference effectReference, UInt32 iterations,
                                FFEffectStartFlag flags);
FF_EXPORT HRESULT FFEffectStop(FFEffectObjectReference effectReference);

#if defined(__cplusplus)
}
#endif

#endif /* EDEN_FORCEFEEDBACK_H */
