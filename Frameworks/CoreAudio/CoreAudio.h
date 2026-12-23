/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CoreAudio.h -- Clean-room CoreAudio HAL & HostTime public interface.
 *
 * Types, FourCC selectors, error codes, and function prototypes match the
 * macOS SDK (SDK: CoreAudio/AudioHardware.h, CoreAudio/AudioHardwareBase.h,
 * CoreAudio/HostTime.h, CoreAudioTypes/CoreAudioBaseTypes.h).
 */

#ifndef EDEN_COREAUDIO_H
#define EDEN_COREAUDIO_H

#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif

#ifndef CA_EXTERN
#define CA_EXTERN extern __attribute__((visibility("default")))
#endif

/* ---- Primitive aliases (LP64-safe, arch-neutral) ---- */

#ifndef __MACTYPES__
typedef int32_t  OSStatus;
typedef uint32_t UInt32;
typedef int32_t  SInt32;
typedef uint16_t UInt16;
typedef int16_t  SInt16;
typedef uint64_t UInt64;
typedef float    Float32;
typedef double   Float64;
typedef uint8_t  Boolean;
#endif

typedef UInt32 AudioObjectID;
typedef UInt32 AudioClassID;
typedef UInt32 AudioObjectPropertySelector;
typedef UInt32 AudioObjectPropertyScope;
typedef UInt32 AudioObjectPropertyElement;
typedef AudioObjectID AudioDeviceID;
typedef AudioObjectID AudioStreamID;
typedef AudioObjectPropertySelector AudioDevicePropertyID;
typedef AudioObjectPropertySelector AudioHardwarePropertyID;
typedef UInt32 AudioFormatID;
typedef UInt32 AudioFormatFlags;
typedef UInt32 AudioChannelLabel;
typedef UInt32 AudioChannelLayoutTag;
typedef UInt32 AudioChannelBitmap;
typedef UInt32 AudioChannelFlags;
typedef UInt32 AudioTimeStampFlags;

/* ---- CoreAudio Base Types ---- */

typedef struct AudioValueRange {
    Float64 mMinimum;
    Float64 mMaximum;
} AudioValueRange;

typedef struct AudioStreamBasicDescription {
    Float64          mSampleRate;
    AudioFormatID    mFormatID;
    AudioFormatFlags mFormatFlags;
    UInt32           mBytesPerPacket;
    UInt32           mFramesPerPacket;
    UInt32           mBytesPerFrame;
    UInt32           mChannelsPerFrame;
    UInt32           mBitsPerChannel;
    UInt32           mReserved;
} AudioStreamBasicDescription;

typedef struct AudioStreamRangedDescription {
    AudioStreamBasicDescription mFormat;
    AudioValueRange             mSampleRateRange;
} AudioStreamRangedDescription;

typedef struct AudioBuffer {
    UInt32 mNumberChannels;
    UInt32 mDataByteSize;
    void  *mData;
} AudioBuffer;

typedef struct AudioBufferList {
    UInt32      mNumberBuffers;
    AudioBuffer mBuffers[1];
} AudioBufferList;

typedef struct AudioChannelDescription {
    AudioChannelLabel mChannelLabel;
    AudioChannelFlags mChannelFlags;
    Float32           mCoordinates[3];
} AudioChannelDescription;

typedef struct AudioChannelLayout {
    AudioChannelLayoutTag   mChannelLayoutTag;
    AudioChannelBitmap      mChannelBitmap;
    UInt32                  mNumberChannelDescriptions;
    AudioChannelDescription mChannelDescriptions[1];
} AudioChannelLayout;

typedef struct SMPTETime {
    SInt16 mSubframes;
    SInt16 mSubframeDivisor;
    UInt32 mCounter;
    UInt32 mType;
    UInt32 mFlags;
    SInt16 mHours;
    SInt16 mMinutes;
    SInt16 mSeconds;
    SInt16 mFrames;
} SMPTETime;

typedef struct AudioTimeStamp {
    Float64             mSampleTime;
    UInt64              mHostTime;
    Float64             mRateScalar;
    UInt64              mWordClockTime;
    SMPTETime           mSMPTETime;
    AudioTimeStampFlags mFlags;
    UInt32              mReserved;
} AudioTimeStamp;

typedef struct AudioObjectPropertyAddress {
    AudioObjectPropertySelector mSelector;
    AudioObjectPropertyScope    mScope;
    AudioObjectPropertyElement  mElement;
} AudioObjectPropertyAddress;

/* ---- Format, Channel Layout & Timestamp Constants ---- */

enum {
    kAudioFormatLinearPCM = 'lpcm'
};

enum {
    kAudioFormatFlagIsFloat             = (1U << 0),
    kAudioFormatFlagIsBigEndian         = (1U << 1),
    kAudioFormatFlagIsSignedInteger     = (1U << 2),
    kAudioFormatFlagIsPacked            = (1U << 3),
    kAudioFormatFlagIsAlignedHigh       = (1U << 4),
    kAudioFormatFlagIsNonInterleaved    = (1U << 5),
    kAudioFormatFlagsNativeEndian       = 0,
    kAudioFormatFlagsNativeFloatPacked  = kAudioFormatFlagIsFloat | kAudioFormatFlagsNativeEndian | kAudioFormatFlagIsPacked
};

enum {
    kAudioChannelLayoutTag_Stereo = (101U << 16) | 2U,
    kAudioChannelLayoutTag_Mono   = (100U << 16) | 1U
};

enum {
    kAudioTimeStampNothingValid         = 0,
    kAudioTimeStampSampleTimeValid      = (1U << 0),
    kAudioTimeStampHostTimeValid        = (1U << 1),
    kAudioTimeStampRateScalarValid      = (1U << 2),
    kAudioTimeStampWordClockTimeValid   = (1U << 3),
    kAudioTimeStampSMPTETimeValid       = (1U << 4),
    kAudioTimeStampSampleHostTimeValid  = (kAudioTimeStampSampleTimeValid | kAudioTimeStampHostTimeValid)
};

/* ---- HAL Error Codes (SDK: CoreAudio/AudioHardwareBase.h) ---- */

enum {
    kAudioHardwareNoError                   = 0,
    kAudioHardwareNotRunningError           = 'stop',
    kAudioHardwareUnspecifiedError          = 'what',
    kAudioHardwareUnknownPropertyError      = 'who?',
    kAudioHardwareBadPropertySizeError      = '!siz',
    kAudioHardwareIllegalOperationError     = 'nope',
    kAudioHardwareBadObjectError            = '!obj',
    kAudioHardwareBadDeviceError            = '!dev',
    kAudioHardwareBadStreamError            = '!str',
    kAudioHardwareUnsupportedOperationError = 'unop'
};

/* ---- Object IDs, Class IDs, Scopes & Elements ---- */

enum {
    kAudioObjectUnknown      = 0,
    kAudioObjectSystemObject = 1
};

enum {
    kAudioObjectClassID          = 'aobj',
    kAudioSystemObjectClassID    = 'asys',
    kAudioDeviceClassID          = 'adev',
    kAudioStreamClassID          = 'astr',
    kAudioAggregateDeviceClassID = 'aagg'
};

enum {
    kAudioObjectPropertyScopeGlobal     = 'glob',
    kAudioObjectPropertyScopeInput      = 'inpt',
    kAudioObjectPropertyScopeOutput     = 'outp',
    kAudioObjectPropertyScopeWildcard   = '****',
    kAudioObjectPropertyElementMain     = 0,
    kAudioObjectPropertyElementMaster   = 0,
    kAudioObjectPropertyElementWildcard = 0xFFFFFFFFU
};

enum {
    kAudioDeviceTransportTypeBuiltIn   = 'bltn',
    kAudioDeviceTransportTypeVirtual   = 'virt',
    kAudioDeviceTransportTypeAggregate = 'grup'
};

/* ---- Property Selectors ---- */

enum {
    /* AudioObject */
    kAudioObjectPropertyBaseClass     = 'bcls',
    kAudioObjectPropertyClass         = 'clas',
    kAudioObjectPropertyOwner         = 'stdv',
    kAudioObjectPropertyName          = 'lnam',
    kAudioObjectPropertyManufacturer  = 'lmak',
    kAudioObjectPropertyOwnedObjects  = 'ownd',

    /* System Object */
    kAudioHardwarePropertyDevices                   = 'dev#',
    kAudioHardwarePropertyDefaultInputDevice        = 'dIn ',
    kAudioHardwarePropertyDefaultOutputDevice       = 'dOut',
    kAudioHardwarePropertyDefaultSystemOutputDevice = 'sOut',
    kAudioHardwarePropertyTranslateUIDToDevice      = 'uidd',
    kAudioHardwarePropertyIsInitingOrExiting        = 'inot',
    kAudioHardwarePropertyRunLoop                   = 'rnlp',
    kAudioHardwarePropertyProcessIsAudible          = 'pmut',
    kAudioHardwarePropertySleepingIsAllowed         = 'slep',

    /* AudioDevice */
    kAudioDevicePropertyDeviceUID                   = 'uid ',
    kAudioDevicePropertyTransportType               = 'tran',
    kAudioDevicePropertyDeviceIsAlive               = 'livn',
    kAudioDevicePropertyDeviceIsRunning             = 'goin',
    kAudioDevicePropertyDeviceIsRunningSomewhere    = 'gone',
    kAudioDevicePropertyHogMode                     = 'oink',
    kAudioDevicePropertyNominalSampleRate           = 'nsrt',
    kAudioDevicePropertyAvailableNominalSampleRates = 'nsr#',
    kAudioDevicePropertyBufferFrameSize             = 'fsiz',
    kAudioDevicePropertyBufferFrameSizeRange        = 'fsz#',
    kAudioDevicePropertyBufferSize                  = 'bsiz',
    kAudioDevicePropertyStreams                     = 'stm#',
    kAudioDevicePropertyStreamFormat                = 'sfmt',
    kAudioDevicePropertyStreamFormats               = 'sfm#',
    kAudioDevicePropertyStreamConfiguration         = 'slay',
    kAudioDevicePropertyPreferredChannelsForStereo  = 'dch2',
    kAudioDevicePropertyPreferredChannelLayout      = 'srnd',
    kAudioDevicePropertyLatency                     = 'ltnc',
    kAudioDevicePropertySafetyOffset                = 'saft',
    kAudioDevicePropertyClockDomain                 = 'clkd',
    kAudioDevicePropertyIOThreadOSWorkgroup         = 'oswg',
    kAudioDevicePropertyVolumeScalar                = 'volm',
    kAudioDevicePropertyVolumeDecibels              = 'vold',
    kAudioDevicePropertyVolumeRangeDecibels         = 'vdb#',
    kAudioDevicePropertyVolumeScalarToDecibels      = 'v2db',
    kAudioDevicePropertyVolumeDecibelsToScalar      = 'db2v',
    kAudioDevicePropertyMute                        = 'mute',
    kAudioHardwareServiceDeviceProperty_VirtualMainVolume   = 'vmvc',
    kAudioHardwareServiceDeviceProperty_VirtualMasterVolume = 'vmvc',

    /* AudioStream */
    kAudioStreamPropertyDirection                   = 'sdir',
    kAudioStreamPropertyStartingChannel             = 'schn',
    kAudioStreamPropertyVirtualFormat               = 'sfmt',
    kAudioStreamPropertyPhysicalFormat              = 'pft ',
    kAudioStreamPropertyAvailableVirtualFormats     = 'sfma',
    kAudioStreamPropertyAvailablePhysicalFormats    = 'pfta'
};

/* ---- Aggregate Device Dictionary Keys ---- */

#define kAudioAggregateDeviceNameKey "name"
#define kAudioAggregateDeviceUIDKey  "uid"

/* ---- Callback Types ---- */

typedef OSStatus (*AudioObjectPropertyListenerProc)(
    AudioObjectID                     inObjectID,
    UInt32                            inNumberAddresses,
    const AudioObjectPropertyAddress *inAddresses,
    void                             *inClientData);

typedef OSStatus (*AudioDeviceIOProc)(
    AudioObjectID          inDevice,
    const AudioTimeStamp  *inNow,
    const AudioBufferList *inInputData,
    const AudioTimeStamp  *inInputTime,
    AudioBufferList       *outOutputData,
    const AudioTimeStamp  *inOutputTime,
    void                  *inClientData);

typedef AudioDeviceIOProc AudioDeviceIOProcID;

#if defined(__BLOCKS__)
#include <dispatch/dispatch.h>

typedef void (^AudioObjectPropertyListenerBlock)(
    UInt32                            inNumberAddresses,
    const AudioObjectPropertyAddress *inAddresses);

typedef void (^AudioDeviceIOBlock)(
    const AudioTimeStamp  *inNow,
    const AudioBufferList *inInputData,
    const AudioTimeStamp  *inInputTime,
    AudioBufferList       *outOutputData,
    const AudioTimeStamp  *inOutputTime);
#endif

/* ---- Modern AudioObject API ---- */

CA_EXTERN Boolean AudioObjectHasProperty(
    AudioObjectID                     inObjectID,
    const AudioObjectPropertyAddress *inAddress);

CA_EXTERN OSStatus AudioObjectIsPropertySettable(
    AudioObjectID                     inObjectID,
    const AudioObjectPropertyAddress *inAddress,
    Boolean                          *outIsSettable);

CA_EXTERN OSStatus AudioObjectGetPropertyDataSize(
    AudioObjectID                     inObjectID,
    const AudioObjectPropertyAddress *inAddress,
    UInt32                            inQualifierDataSize,
    const void                       *inQualifierData,
    UInt32                           *outDataSize);

CA_EXTERN OSStatus AudioObjectGetPropertyData(
    AudioObjectID                     inObjectID,
    const AudioObjectPropertyAddress *inAddress,
    UInt32                            inQualifierDataSize,
    const void                       *inQualifierData,
    UInt32                           *ioDataSize,
    void                             *outData);

CA_EXTERN OSStatus AudioObjectSetPropertyData(
    AudioObjectID                     inObjectID,
    const AudioObjectPropertyAddress *inAddress,
    UInt32                            inQualifierDataSize,
    const void                       *inQualifierData,
    UInt32                            inDataSize,
    const void                       *inData);

CA_EXTERN OSStatus AudioObjectAddPropertyListener(
    AudioObjectID                     inObjectID,
    const AudioObjectPropertyAddress *inAddress,
    AudioObjectPropertyListenerProc   inListener,
    void                             *inClientData);

CA_EXTERN OSStatus AudioObjectRemovePropertyListener(
    AudioObjectID                     inObjectID,
    const AudioObjectPropertyAddress *inAddress,
    AudioObjectPropertyListenerProc   inListener,
    void                             *inClientData);

#if defined(__BLOCKS__)
CA_EXTERN OSStatus AudioObjectAddPropertyListenerBlock(
    AudioObjectID                    inObjectID,
    const AudioObjectPropertyAddress *inAddress,
    dispatch_queue_t                 inDispatchQueue,
    AudioObjectPropertyListenerBlock inListener);

CA_EXTERN OSStatus AudioObjectRemovePropertyListenerBlock(
    AudioObjectID                    inObjectID,
    const AudioObjectPropertyAddress *inAddress,
    dispatch_queue_t                 inDispatchQueue,
    AudioObjectPropertyListenerBlock inListener);
#endif

/* ---- Aggregate Device API ---- */

CA_EXTERN OSStatus AudioHardwareCreateAggregateDevice(
    CFDictionaryRef inDescription,
    AudioObjectID  *outDeviceID);

CA_EXTERN OSStatus AudioHardwareDestroyAggregateDevice(
    AudioObjectID inDeviceID);

/* ---- Legacy AudioHardware / AudioDevice Property API ---- */

CA_EXTERN OSStatus AudioHardwareGetPropertyInfo(
    AudioHardwarePropertyID inPropertyID,
    UInt32                 *outSize,
    Boolean                *outWritable);

CA_EXTERN OSStatus AudioHardwareGetProperty(
    AudioHardwarePropertyID inPropertyID,
    UInt32                 *ioPropertyDataSize,
    void                   *outPropertyData);

CA_EXTERN OSStatus AudioDeviceGetPropertyInfo(
    AudioDeviceID         inDevice,
    UInt32                inChannel,
    Boolean               isInput,
    AudioDevicePropertyID inPropertyID,
    UInt32               *outSize,
    Boolean              *outWritable);

CA_EXTERN OSStatus AudioDeviceGetProperty(
    AudioDeviceID         inDevice,
    UInt32                inChannel,
    Boolean               isInput,
    AudioDevicePropertyID inPropertyID,
    UInt32               *ioPropertyDataSize,
    void                 *outPropertyData);

/* ---- IOProc & Device Clock API ---- */

CA_EXTERN OSStatus AudioDeviceCreateIOProcID(
    AudioObjectID        inDevice,
    AudioDeviceIOProc    inProc,
    void                *inClientData,
    AudioDeviceIOProcID *outIOProcID);

#if defined(__BLOCKS__)
CA_EXTERN OSStatus AudioDeviceCreateIOProcIDWithBlock(
    AudioDeviceIOProcID *outIOProcID,
    AudioObjectID        inDevice,
    void                *inDispatchQueue,
    AudioDeviceIOBlock   inIOBlock);
#endif

CA_EXTERN OSStatus AudioDeviceDestroyIOProcID(
    AudioObjectID       inDevice,
    AudioDeviceIOProcID inIOProcID);

CA_EXTERN OSStatus AudioDeviceStart(
    AudioObjectID       inDevice,
    AudioDeviceIOProcID inProcID);

CA_EXTERN OSStatus AudioDeviceStop(
    AudioObjectID       inDevice,
    AudioDeviceIOProcID inProcID);

CA_EXTERN OSStatus AudioDeviceGetCurrentTime(
    AudioObjectID   inDevice,
    AudioTimeStamp *outTime);

CA_EXTERN OSStatus AudioDeviceTranslateTime(
    AudioObjectID         inDevice,
    const AudioTimeStamp *inTime,
    AudioTimeStamp       *outTime);

CA_EXTERN OSStatus AudioDeviceDuck(
    AudioDeviceID         inDevice,
    Float32               inDuckedLevel,
    const AudioTimeStamp *inStartTime,
    Float32               inRampDuration);

/* ---- HostTime API (SDK: CoreAudio/HostTime.h) ---- */

CA_EXTERN UInt64  AudioGetCurrentHostTime(void);
CA_EXTERN Float64 AudioGetHostClockFrequency(void);
CA_EXTERN UInt32  AudioGetHostClockMinimumTimeDelta(void);
CA_EXTERN UInt64  AudioConvertHostTimeToNanos(UInt64 inHostTime);
CA_EXTERN UInt64  AudioConvertNanosToHostTime(UInt64 inNanos);

#if defined(__cplusplus)
}
#endif

#endif /* EDEN_COREAUDIO_H */
