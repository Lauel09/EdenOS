/* SPDX-License-Identifier: MPL-2.0 */
#include "Headers/ForceFeedback.h"

/* Compile-time ABI verification against host macOS ForceFeedback.framework */
_Static_assert(sizeof(FFCAPABILITIES) == 72, "FFCAPABILITIES size mismatch");
_Static_assert(sizeof(FFEFFECT) == 80, "FFEFFECT size mismatch");
_Static_assert(sizeof(FFCONSTANTFORCE) == 4, "FFCONSTANTFORCE size mismatch");
_Static_assert(sizeof(FFRAMPFORCE) == 8, "FFRAMPFORCE size mismatch");
_Static_assert(sizeof(FFPERIODIC) == 16, "FFPERIODIC size mismatch");
_Static_assert(sizeof(FFCONDITION) == 24, "FFCONDITION size mismatch");
_Static_assert(sizeof(FFCUSTOMFORCE) == 24, "FFCUSTOMFORCE size mismatch");
_Static_assert(sizeof(FFENVELOPE) == 20, "FFENVELOPE size mismatch");
_Static_assert(sizeof(FFEFFESCAPE) == 40, "FFEFFESCAPE size mismatch");

HRESULT
FFIsForceFeedback(io_service_t hidDevice) {
    if (hidDevice == MACH_PORT_NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_NOINTERFACE;
}

HRESULT
FFCreateDevice(io_service_t hidDevice, FFDeviceObjectReference *pDeviceReference) {
    if (hidDevice == MACH_PORT_NULL || pDeviceReference == NULL) {
        return FFERR_INVALIDPARAM;
    }
    *pDeviceReference = NULL;
    return FFERR_NOINTERFACE;
}

HRESULT
FFReleaseDevice(FFDeviceObjectReference deviceReference) {
    if (deviceReference == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}

HRESULT
FFDeviceGetForceFeedbackCapabilities(FFDeviceObjectReference deviceReference,
                                     PFFCAPABILITIES pFFCapabilities) {
    if (deviceReference == NULL || pFFCapabilities == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}

HRESULT
FFDeviceCreateEffect(FFDeviceObjectReference deviceReference, CFUUIDRef uuidRef,
                     FFEFFECT *pEffectDefinition, FFEffectObjectReference *pEffectReference) {
    (void)pEffectDefinition;
    if (deviceReference == NULL || uuidRef == NULL || pEffectReference == NULL) {
        return FFERR_INVALIDPARAM;
    }
    *pEffectReference = NULL;
    return FFERR_INVALIDPARAM;
}

HRESULT
FFDeviceReleaseEffect(FFDeviceObjectReference deviceReference,
                      FFEffectObjectReference effectReference) {
    if (deviceReference == NULL || effectReference == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}

HRESULT
FFDeviceEscape(FFDeviceObjectReference deviceReference, FFEFFESCAPE *pFFEffectEscape) {
    if (deviceReference == NULL || pFFEffectEscape == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_UNSUPPORTED;
}

HRESULT
FFDeviceGetForceFeedbackState(FFDeviceObjectReference deviceReference, FFState *pFFState) {
    if (deviceReference == NULL || pFFState == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}

HRESULT
FFDeviceSendForceFeedbackCommand(FFDeviceObjectReference deviceReference, FFCommandFlag flags) {
    (void)flags;
    if (deviceReference == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}

HRESULT
FFDeviceSetForceFeedbackProperty(FFDeviceObjectReference deviceReference, FFProperty property,
                                 void *pValue) {
    (void)property;
    if (deviceReference == NULL || pValue == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}

HRESULT
FFDeviceGetForceFeedbackProperty(FFDeviceObjectReference deviceReference, FFProperty property,
                                 void *pValue, IOByteCount valueSize) {
    (void)property;
    (void)valueSize;
    if (deviceReference == NULL || pValue == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}

HRESULT
FFEffectDownload(FFEffectObjectReference effectReference) {
    if (effectReference == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}

HRESULT
FFEffectUnload(FFEffectObjectReference effectReference) {
    if (effectReference == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}

HRESULT
FFEffectEscape(FFEffectObjectReference effectReference, FFEFFESCAPE *pFFEffectEscape) {
    if (effectReference == NULL || pFFEffectEscape == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_UNSUPPORTED;
}

HRESULT
FFEffectGetEffectStatus(FFEffectObjectReference effectReference, FFEffectStatusFlag *pFlags) {
    if (effectReference == NULL || pFlags == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}

HRESULT
FFEffectGetParameters(FFEffectObjectReference effectReference, FFEFFECT *pFFEffect,
                      FFEffectParameterFlag flags) {
    (void)flags;
    if (effectReference == NULL || pFFEffect == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}

HRESULT
FFEffectSetParameters(FFEffectObjectReference effectReference, FFEFFECT *pFFEffect,
                      FFEffectParameterFlag flags) {
    (void)flags;
    if (effectReference == NULL || pFFEffect == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}

HRESULT
FFEffectStart(FFEffectObjectReference effectReference, UInt32 iterations, FFEffectStartFlag flags) {
    (void)iterations;
    (void)flags;
    if (effectReference == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}

HRESULT
FFEffectStop(FFEffectObjectReference effectReference) {
    if (effectReference == NULL) {
        return FFERR_INVALIDPARAM;
    }
    return FFERR_INVALIDPARAM;
}
