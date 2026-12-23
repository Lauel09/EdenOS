/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_FORCEFEEDBACKCONSTANTS_H
#define EDEN_FORCEFEEDBACKCONSTANTS_H

#include <CoreFoundation/CFPlugInCOM.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdint.h>

typedef uint32_t DWORD;
typedef DWORD *LPDWORD;
typedef int32_t LONG;
typedef LONG *LPLONG;

#define FF_INFINITE 0xFFFFFFFFUL
#define FF_DEGREES 100
#define FF_FFNOMINALMAX 10000
#define FF_SECONDS 1000000

/* Effect type UUIDs */
#define kFFEffectType_ConstantForce_ID                                                            \
    CFUUIDGetConstantUUIDWithBytes(NULL, 0x13, 0x54, 0x1C, 0x20, 0x8E, 0x33, 0x11, 0xD0, 0x9A,   \
                                   0xD0, 0x00, 0xA0, 0xC9, 0xA0, 0x6E, 0x35)
#define kFFEffectType_RampForce_ID                                                                \
    CFUUIDGetConstantUUIDWithBytes(NULL, 0x13, 0x54, 0x1C, 0x21, 0x8E, 0x33, 0x11, 0xD0, 0x9A,   \
                                   0xD0, 0x00, 0xA0, 0xC9, 0xA0, 0x6E, 0x35)
#define kFFEffectType_Square_ID                                                                   \
    CFUUIDGetConstantUUIDWithBytes(NULL, 0x13, 0x54, 0x1C, 0x22, 0x8E, 0x33, 0x11, 0xD0, 0x9A,   \
                                   0xD0, 0x00, 0xA0, 0xC9, 0xA0, 0x6E, 0x35)
#define kFFEffectType_Sine_ID                                                                     \
    CFUUIDGetConstantUUIDWithBytes(NULL, 0x13, 0x54, 0x1C, 0x23, 0x8E, 0x33, 0x11, 0xD0, 0x9A,   \
                                   0xD0, 0x00, 0xA0, 0xC9, 0xA0, 0x6E, 0x35)
#define kFFEffectType_Triangle_ID                                                                 \
    CFUUIDGetConstantUUIDWithBytes(NULL, 0x13, 0x54, 0x1C, 0x24, 0x8E, 0x33, 0x11, 0xD0, 0x9A,   \
                                   0xD0, 0x00, 0xA0, 0xC9, 0xA0, 0x6E, 0x35)
#define kFFEffectType_SawtoothUp_ID                                                               \
    CFUUIDGetConstantUUIDWithBytes(NULL, 0x13, 0x54, 0x1C, 0x25, 0x8E, 0x33, 0x11, 0xD0, 0x9A,   \
                                   0xD0, 0x00, 0xA0, 0xC9, 0xA0, 0x6E, 0x35)
#define kFFEffectType_SawtoothDown_ID                                                             \
    CFUUIDGetConstantUUIDWithBytes(NULL, 0x13, 0x54, 0x1C, 0x26, 0x8E, 0x33, 0x11, 0xD0, 0x9A,   \
                                   0xD0, 0x00, 0xA0, 0xC9, 0xA0, 0x6E, 0x35)
#define kFFEffectType_Spring_ID                                                                   \
    CFUUIDGetConstantUUIDWithBytes(NULL, 0x13, 0x54, 0x1C, 0x27, 0x8E, 0x33, 0x11, 0xD0, 0x9A,   \
                                   0xD0, 0x00, 0xA0, 0xC9, 0xA0, 0x6E, 0x35)
#define kFFEffectType_Damper_ID                                                                   \
    CFUUIDGetConstantUUIDWithBytes(NULL, 0x13, 0x54, 0x1C, 0x28, 0x8E, 0x33, 0x11, 0xD0, 0x9A,   \
                                   0xD0, 0x00, 0xA0, 0xC9, 0xA0, 0x6E, 0x35)
#define kFFEffectType_Inertia_ID                                                                  \
    CFUUIDGetConstantUUIDWithBytes(NULL, 0x13, 0x54, 0x1C, 0x29, 0x8E, 0x33, 0x11, 0xD0, 0x9A,   \
                                   0xD0, 0x00, 0xA0, 0xC9, 0xA0, 0x6E, 0x35)
#define kFFEffectType_Friction_ID                                                                 \
    CFUUIDGetConstantUUIDWithBytes(NULL, 0x13, 0x54, 0x1C, 0x2A, 0x8E, 0x33, 0x11, 0xD0, 0x9A,   \
                                   0xD0, 0x00, 0xA0, 0xC9, 0xA0, 0x6E, 0x35)
#define kFFEffectType_CustomForce_ID                                                              \
    CFUUIDGetConstantUUIDWithBytes(NULL, 0x13, 0x54, 0x1C, 0x2B, 0x8E, 0x33, 0x11, 0xD0, 0x9A,   \
                                   0xD0, 0x00, 0xA0, 0xC9, 0xA0, 0x6E, 0x35)

enum {
    FFEFF_OBJECTOFFSETS = 0x00000002L,
    FFEFF_CARTESIAN = 0x00000010L,
    FFEFF_POLAR = 0x00000020L,
    FFEFF_SPHERICAL = 0x00000040L,
};
typedef uint32_t FFCoordinateSystemFlag;

enum {
    FFEP_DURATION = 0x00000001L,
    FFEP_SAMPLEPERIOD = 0x00000002L,
    FFEP_GAIN = 0x00000004L,
    FFEP_TRIGGERBUTTON = 0x00000008L,
    FFEP_TRIGGERREPEATINTERVAL = 0x00000010L,
    FFEP_AXES = 0x00000020L,
    FFEP_DIRECTION = 0x00000040L,
    FFEP_ENVELOPE = 0x00000080L,
    FFEP_TYPESPECIFICPARAMS = 0x00000100L,
    FFEP_STARTDELAY = 0x00000200L,
    FFEP_ALLPARAMS = 0x000003FFL,
    FFEP_START = 0x20000000L,
    FFEP_NORESTART = 0x40000000L,
    FFEP_NODOWNLOAD = 0x80000000L,
    FFEB_NOTRIGGER = 0xFFFFFFFFL,
};
typedef uint32_t FFEffectParameterFlag;

enum {
    FFES_SOLO = 0x00000001L,
    FFES_NODOWNLOAD = 0x80000000L,
};
typedef uint32_t FFEffectStartFlag;

enum {
    FFEGES_NOTPLAYING = 0x00000000L,
    FFEGES_PLAYING = 0x00000001L,
    FFEGES_EMULATED = 0x00000002L,
};
typedef uint32_t FFEffectStatusFlag;

enum {
    FFSFFC_RESET = 0x00000001L,
    FFSFFC_STOPALL = 0x00000002L,
    FFSFFC_PAUSE = 0x00000004L,
    FFSFFC_CONTINUE = 0x00000008L,
    FFSFFC_SETACTUATORSON = 0x00000010L,
    FFSFFC_SETACTUATORSOFF = 0x00000020L,
};
typedef uint32_t FFCommandFlag;

enum {
    FFGFFS_EMPTY = 0x00000001L,
    FFGFFS_STOPPED = 0x00000002L,
    FFGFFS_PAUSED = 0x00000004L,
    FFGFFS_ACTUATORSON = 0x00000010L,
    FFGFFS_ACTUATORSOFF = 0x00000020L,
    FFGFFS_POWERON = 0x00000040L,
    FFGFFS_POWEROFF = 0x00000080L,
    FFGFFS_SAFETYSWITCHON = 0x00000100L,
    FFGFFS_SAFETYSWITCHOFF = 0x00000200L,
    FFGFFS_USERFFSWITCHON = 0x00000400L,
    FFGFFS_USERFFSWITCHOFF = 0x00000800L,
    FFGFFS_DEVICELOST = 0x80000000L,
};
typedef uint32_t FFState;

enum {
    FFPROP_FFGAIN = 1,
    FFPROP_AUTOCENTER = 3,
};
typedef uint32_t FFProperty;

enum {
    FFCAP_ET_CONSTANTFORCE = 0x00000001L,
    FFCAP_ET_RAMPFORCE = 0x00000002L,
    FFCAP_ET_SQUARE = 0x00000004L,
    FFCAP_ET_SINE = 0x00000008L,
    FFCAP_ET_TRIANGLE = 0x00000010L,
    FFCAP_ET_SAWTOOTHUP = 0x00000020L,
    FFCAP_ET_SAWTOOTHDOWN = 0x00000040L,
    FFCAP_ET_SPRING = 0x00000080L,
    FFCAP_ET_DAMPER = 0x00000100L,
    FFCAP_ET_INERTIA = 0x00000200L,
    FFCAP_ET_FRICTION = 0x00000400L,
    FFCAP_ET_CUSTOMFORCE = 0x00000800L,
};
typedef uint32_t FFCapabilitiesEffectType;

enum {
    FFCAP_ST_KINESTHETIC = 1,
    FFCAP_ST_VIBRATION = 2,
};
typedef uint32_t FFCapabilitiesEffectSubType;

#define FF_OK S_OK
#define FF_FALSE S_FALSE
#define FF_DOWNLOADSKIPPED ((HRESULT)0x00000003L)
#define FF_EFFECTRESTARTED ((HRESULT)0x00000004L)
#define FF_TRUNCATED ((HRESULT)0x00000008L)
#define FF_TRUNCATEDANDRESTARTED ((HRESULT)0x0000000CL)

#define FFERR_INVALIDPARAM E_INVALIDARG
#define FFERR_NOINTERFACE E_NOINTERFACE
#define FFERR_GENERIC E_FAIL
#define FFERR_OUTOFMEMORY E_OUTOFMEMORY
#define FFERR_UNSUPPORTED E_NOTIMPL
#define FFERR_DEVICEFULL ((HRESULT)0x80040201L)
#define FFERR_MOREDATA ((HRESULT)0x80040202L)
#define FFERR_NOTDOWNLOADED ((HRESULT)0x80040203L)
#define FFERR_HASEFFECTS ((HRESULT)0x80040204L)
#define FFERR_INCOMPLETEEFFECT ((HRESULT)0x80040206L)
#define FFERR_EFFECTPLAYING ((HRESULT)0x80040208L)
#define FFERR_UNPLUGGED ((HRESULT)0x80040209L)
#define FFERR_INVALIDDOWNLOADID ((HRESULT)0x80040300L)
#define FFERR_DEVICEPAUSED ((HRESULT)0x80040301L)
#define FFERR_INTERNAL ((HRESULT)0x80040302L)
#define FFERR_EFFECTTYPEMISMATCH ((HRESULT)0x80040303L)
#define FFERR_UNSUPPORTEDAXIS ((HRESULT)0x80040304L)
#define FFERR_NOTINITIALIZED ((HRESULT)0x80040305L)
#define FFERR_EFFECTTYPENOTSUPPORTED ((HRESULT)0x80040306L)
#define FFERR_DEVICERELEASED ((HRESULT)0x80040307L)

#endif /* EDEN_FORCEFEEDBACKCONSTANTS_H */
