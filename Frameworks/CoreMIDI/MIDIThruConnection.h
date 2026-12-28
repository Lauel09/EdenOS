/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#ifndef __MIDIThruConnection_h__
#define __MIDIThruConnection_h__
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/MIDIServices.h>

typedef MIDIObjectRef MIDIThruConnectionRef;

struct MIDIValueMap { UInt8 value[128]; };
typedef struct MIDIValueMap MIDIValueMap;

typedef UInt16 MIDITransformType;
enum {
    kMIDITransform_None = 0,
    kMIDITransform_FilterOut = 1,
    kMIDITransform_MapControl = 2,
    kMIDITransform_Add = 8,
    kMIDITransform_Scale = 9,
    kMIDITransform_MinValue = 10,
    kMIDITransform_MaxValue = 11,
    kMIDITransform_MapValue = 12
};
enum { kMIDIThruConnection_MaxEndpoints = 8 };

typedef UInt8 MIDITransformControlType;
enum {
    kMIDIControlType_7Bit = 0,
    kMIDIControlType_14Bit = 1,
    kMIDIControlType_7BitRPN = 2,
    kMIDIControlType_14BitRPN = 3,
    kMIDIControlType_7BitNRPN = 4,
    kMIDIControlType_14BitNRPN = 5
};

struct MIDITransform {
    MIDITransformType transform;
    SInt16 param;
};
typedef struct MIDITransform MIDITransform;

struct MIDIControlTransform {
    MIDITransformControlType controlType;
    MIDITransformControlType remappedControlType;
    UInt16 controlNumber;
    MIDITransformType transform;
    SInt16 param;
};
typedef struct MIDIControlTransform MIDIControlTransform;

struct MIDIThruConnectionEndpoint {
    MIDIEndpointRef endpointRef;
    MIDIUniqueID uniqueID;
};
typedef struct MIDIThruConnectionEndpoint MIDIThruConnectionEndpoint;

struct MIDIThruConnectionParams {
    UInt32 version;
    UInt32 numSources;
    MIDIThruConnectionEndpoint sources[kMIDIThruConnection_MaxEndpoints];
    UInt32 numDestinations;
    MIDIThruConnectionEndpoint destinations[kMIDIThruConnection_MaxEndpoints];
    UInt8 channelMap[16];
    UInt8 lowVelocity, highVelocity;
    UInt8 lowNote, highNote;
    MIDITransform noteNumber;
    MIDITransform velocity;
    MIDITransform keyPressure;
    MIDITransform channelPressure;
    MIDITransform programChange;
    MIDITransform pitchBend;
    UInt8 filterOutSysEx;
    UInt8 filterOutMTC;
    UInt8 filterOutBeatClock;
    UInt8 filterOutTuneRequest;
    UInt8 reserved2[3];
    UInt8 filterOutAllControls;
    UInt16 numControlTransforms;
    UInt16 numMaps;
    UInt16 reserved3[4];
};
typedef struct MIDIThruConnectionParams MIDIThruConnectionParams;

static inline size_t MIDIThruConnectionParamsSize(const MIDIThruConnectionParams *ptr)
{
    return sizeof(MIDIThruConnectionParams) +
           (size_t)ptr->numControlTransforms * sizeof(MIDIControlTransform) +
           (size_t)ptr->numMaps * sizeof(MIDIValueMap);
}

#ifdef __cplusplus
extern "C" {
#endif
extern void MIDIThruConnectionParamsInitialize(MIDIThruConnectionParams *inConnectionParams);
extern OSStatus MIDIThruConnectionCreate(CFStringRef inPersistentOwnerID,
                                         CFDataRef inConnectionParams,
                                         MIDIThruConnectionRef *outConnection);
extern OSStatus MIDIThruConnectionDispose(MIDIThruConnectionRef connection);
extern OSStatus MIDIThruConnectionGetParams(MIDIThruConnectionRef connection,
                                            CFDataRef *outConnectionParams);
extern OSStatus MIDIThruConnectionSetParams(MIDIThruConnectionRef connection,
                                            CFDataRef inConnectionParams);
extern OSStatus MIDIThruConnectionFind(CFStringRef inPersistentOwnerID,
                                       CFDataRef *outConnectionList);
#ifdef __cplusplus
}
#endif
#endif
