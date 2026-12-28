/* SPDX-License-Identifier: MPL-2.0 */
/*
 * MIDIServices.h - CoreMIDI client, port, endpoint, and packet list APIs.
 */

#ifndef __MIDIServices_h__
#define __MIDIServices_h__

#include <CoreFoundation/CoreFoundation.h>
#include <MacTypes.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Error codes (matching Apple CoreMIDI/MIDIServices.h) */
enum {
    kMIDIInvalidClient = -10830,
    kMIDIInvalidPort = -10831,
    kMIDIWrongEndpointType = -10832,
    kMIDINoConnection = -10833,
    kMIDIUnknownEndpoint = -10834,
    kMIDIUnknownProperty = -10835,
    kMIDIWrongPropertyType = -10836,
    kMIDINoCurrentSetup = -10837,
    kMIDIMessageSendErr = -10838,
    kMIDIServerStartErr = -10839,
    kMIDISetupFormatErr = -10840,
    kMIDIWrongThread = -10841,
    kMIDIObjectNotFound = -10842,
    kMIDIIDNotUnique = -10843,
    kMIDINotPermitted = -10844,
    kMIDIUnknownError = -10845
};

/* Core object reference types */
typedef UInt32 MIDIObjectRef;
typedef MIDIObjectRef MIDIClientRef;
typedef MIDIObjectRef MIDIPortRef;
typedef MIDIObjectRef MIDIDeviceRef;
typedef MIDIObjectRef MIDIEntityRef;
typedef MIDIObjectRef MIDIEndpointRef;

typedef UInt64 MIDITimeStamp;
typedef SInt32 MIDIUniqueID;

enum {
    kMIDIInvalidUniqueID = 0
};

typedef SInt32 MIDIObjectType;
enum {
    kMIDIObjectType_Other = -1,
    kMIDIObjectType_Device = 0,
    kMIDIObjectType_Entity = 1,
    kMIDIObjectType_Source = 2,
    kMIDIObjectType_Destination = 3,
    kMIDIObjectType_ExternalMask = 0x10,
    kMIDIObjectType_ExternalDevice = kMIDIObjectType_ExternalMask | kMIDIObjectType_Device,
    kMIDIObjectType_ExternalEntity = kMIDIObjectType_ExternalMask | kMIDIObjectType_Entity,
    kMIDIObjectType_ExternalSource = kMIDIObjectType_ExternalMask | kMIDIObjectType_Source,
    kMIDIObjectType_ExternalDestination =
        kMIDIObjectType_ExternalMask | kMIDIObjectType_Destination
};

typedef SInt32 MIDINotificationMessageID;
enum {
    kMIDIMsgSetupChanged = 1,
    kMIDIMsgObjectAdded = 2,
    kMIDIMsgObjectRemoved = 3,
    kMIDIMsgPropertyChanged = 4,
    kMIDIMsgThruConnectionsChanged = 5,
    kMIDIMsgSerialPortOwnerChanged = 6,
    kMIDIMsgIOError = 7
};

struct MIDINotification {
    MIDINotificationMessageID messageID;
    UInt32 messageSize;
};
typedef struct MIDINotification MIDINotification;

struct MIDIObjectAddRemoveNotification {
    MIDINotificationMessageID messageID;
    UInt32 messageSize;
    MIDIObjectRef parent;
    MIDIObjectType parentType;
    MIDIObjectRef child;
    MIDIObjectType childType;
};
typedef struct MIDIObjectAddRemoveNotification MIDIObjectAddRemoveNotification;

struct MIDIObjectPropertyChangeNotification {
    MIDINotificationMessageID messageID;
    UInt32 messageSize;
    MIDIObjectRef object;
    MIDIObjectType objectType;
    CFStringRef propertyName;
};
typedef struct MIDIObjectPropertyChangeNotification MIDIObjectPropertyChangeNotification;

struct MIDIIOErrorNotification {
    MIDINotificationMessageID messageID;
    UInt32 messageSize;
    MIDIDeviceRef driverDevice;
    OSStatus errorCode;
};
typedef struct MIDIIOErrorNotification MIDIIOErrorNotification;

#pragma pack(push, 4)
struct MIDIPacket {
    MIDITimeStamp timeStamp;
    UInt16 length;
    Byte data[256];
};
typedef struct MIDIPacket MIDIPacket;

struct MIDIPacketList {
    UInt32 numPackets;
    MIDIPacket packet[1];
};
typedef struct MIDIPacketList MIDIPacketList;
#pragma pack(pop)

/* SysEx send request */
typedef struct MIDISysexSendRequest MIDISysexSendRequest;
typedef void (*MIDICompletionProc)(MIDISysexSendRequest *request);
struct MIDISysexSendRequest {
    MIDIEndpointRef destination;
    const Byte *data;
    UInt32 bytesToSend;
    Boolean complete;
    Byte reserved[3];
    MIDICompletionProc completionProc;
    void *completionRefCon;
};

/* Callback types */
typedef void (*MIDINotifyProc)(const MIDINotification *message, void *refCon);
typedef void (*MIDIReadProc)(const MIDIPacketList *pktlist, void *readProcRefCon,
                             void *srcConnRefCon);

#ifdef __BLOCKS__
typedef void (^MIDINotifyBlock)(const MIDINotification *message);
typedef void (^MIDIReadBlock)(const MIDIPacketList *pktlist, void *srcConnRefCon);
#endif

/* Property name constants */
extern const CFStringRef kMIDIPropertyName;
extern const CFStringRef kMIDIPropertyManufacturer;
extern const CFStringRef kMIDIPropertyModel;
extern const CFStringRef kMIDIPropertyUniqueID;
extern const CFStringRef kMIDIPropertyDriverVersion;
extern const CFStringRef kMIDIPropertyDisplayName;

/* Clients */
extern OSStatus MIDIClientCreate(CFStringRef name, MIDINotifyProc notifyProc,
                                 void *notifyRefCon, MIDIClientRef *outClient);
#ifdef __BLOCKS__
extern OSStatus MIDIClientCreateWithBlock(CFStringRef name, MIDIClientRef *outClient,
                                          MIDINotifyBlock notifyBlock);
#endif
extern OSStatus MIDIClientDispose(MIDIClientRef client);

/* Ports */
extern OSStatus MIDIInputPortCreate(MIDIClientRef client, CFStringRef portName,
                                    MIDIReadProc readProc, void *refCon,
                                    MIDIPortRef *outPort);
#ifdef __BLOCKS__
extern OSStatus MIDIInputPortCreateWithBlock(MIDIClientRef client, CFStringRef portName,
                                             MIDIPortRef *outPort, MIDIReadBlock readBlock);
#endif
extern OSStatus MIDIOutputPortCreate(MIDIClientRef client, CFStringRef portName,
                                     MIDIPortRef *outPort);
extern OSStatus MIDIPortDispose(MIDIPortRef port);
extern OSStatus MIDIPortConnectSource(MIDIPortRef port, MIDIEndpointRef source,
                                      void *connRefCon);
extern OSStatus MIDIPortDisconnectSource(MIDIPortRef port, MIDIEndpointRef source);

/* Devices & Endpoints */
extern ItemCount MIDIGetNumberOfDevices(void);
extern MIDIDeviceRef MIDIGetDevice(ItemCount deviceIndex0);
extern ItemCount MIDIGetNumberOfSources(void);
extern MIDIEndpointRef MIDIGetSource(ItemCount sourceIndex0);
extern ItemCount MIDIGetNumberOfDestinations(void);
extern MIDIEndpointRef MIDIGetDestination(ItemCount destIndex0);

extern OSStatus MIDISourceCreate(MIDIClientRef client, CFStringRef name,
                                 MIDIEndpointRef *outSrc);
extern OSStatus MIDIDestinationCreate(MIDIClientRef client, CFStringRef name,
                                      MIDIReadProc readProc, void *refCon,
                                      MIDIEndpointRef *outDest);
#ifdef __BLOCKS__
extern OSStatus MIDIDestinationCreateWithBlock(MIDIClientRef client, CFStringRef name,
                                               MIDIEndpointRef *outDest,
                                               MIDIReadBlock readBlock);
#endif
extern OSStatus MIDIEndpointDispose(MIDIEndpointRef endpt);

extern ItemCount MIDIDeviceGetNumberOfEntities(MIDIDeviceRef device);
extern MIDIEntityRef MIDIDeviceGetEntity(MIDIDeviceRef device, ItemCount entityIndex0);
extern ItemCount MIDIEntityGetNumberOfSources(MIDIEntityRef entity);
extern MIDIEndpointRef MIDIEntityGetSource(MIDIEntityRef entity, ItemCount sourceIndex0);
extern ItemCount MIDIEntityGetNumberOfDestinations(MIDIEntityRef entity);
extern MIDIEndpointRef MIDIEntityGetDestination(MIDIEntityRef entity, ItemCount destIndex0);
extern OSStatus MIDIEntityGetDevice(MIDIEntityRef inEntity, MIDIDeviceRef *outDevice);
extern OSStatus MIDIEndpointGetEntity(MIDIEndpointRef inEndpoint, MIDIEntityRef *outEntity);
extern ItemCount MIDIGetNumberOfExternalDevices(void);
extern MIDIDeviceRef MIDIGetExternalDevice(ItemCount deviceIndex0);

extern OSStatus MIDIEndpointSetRefCons(MIDIEndpointRef endpt, void *ref1, void *ref2);
extern OSStatus MIDIEndpointGetRefCons(MIDIEndpointRef endpt, void **ref1, void **ref2);

/* Properties */
extern OSStatus MIDIObjectGetStringProperty(MIDIObjectRef obj, CFStringRef propertyID,
                                            CFStringRef *str);
extern OSStatus MIDIObjectSetStringProperty(MIDIObjectRef obj, CFStringRef propertyID,
                                            CFStringRef str);
extern OSStatus MIDIObjectGetIntegerProperty(MIDIObjectRef obj, CFStringRef propertyID,
                                             SInt32 *outValue);
extern OSStatus MIDIObjectSetIntegerProperty(MIDIObjectRef obj, CFStringRef propertyID,
                                             SInt32 value);
extern OSStatus MIDIObjectGetDataProperty(MIDIObjectRef obj, CFStringRef propertyID,
                                          CFDataRef *outData);
extern OSStatus MIDIObjectSetDataProperty(MIDIObjectRef obj, CFStringRef propertyID,
                                          CFDataRef data);
extern OSStatus MIDIObjectGetDictionaryProperty(MIDIObjectRef obj, CFStringRef propertyID,
                                                CFDictionaryRef *outDict);
extern OSStatus MIDIObjectSetDictionaryProperty(MIDIObjectRef obj, CFStringRef propertyID,
                                                CFDictionaryRef dict);
extern OSStatus MIDIObjectGetProperties(MIDIObjectRef obj, CFPropertyListRef *outProperties,
                                        Boolean deep);
extern OSStatus MIDIObjectRemoveProperty(MIDIObjectRef obj, CFStringRef propertyID);
extern OSStatus MIDIObjectFindByUniqueID(MIDIUniqueID inUniqueID, MIDIObjectRef *outObject,
                                         MIDIObjectType *outObjectType);

/* I/O */
extern OSStatus MIDISend(MIDIPortRef port, MIDIEndpointRef dest,
                         const MIDIPacketList *pktlist);
extern OSStatus MIDIReceived(MIDIEndpointRef src, const MIDIPacketList *pktlist);
extern OSStatus MIDIFlushOutput(MIDIEndpointRef dest);
extern OSStatus MIDISendSysex(MIDISysexSendRequest *request);
extern OSStatus MIDIRestart(void);

/* Packet list helpers */
static inline MIDIPacket *MIDIPacketNext(const MIDIPacket *pkt)
{
#if defined(__arm__) || defined(__arm64__) || defined(__aarch64__)
    return (MIDIPacket *)(((uintptr_t)(&pkt->data[pkt->length]) + 3u) & ~(uintptr_t)3u);
#else
    return (MIDIPacket *)(uintptr_t)&pkt->data[pkt->length];
#endif
}

extern MIDIPacket *MIDIPacketListInit(MIDIPacketList *pktlist);
extern MIDIPacket *MIDIPacketListAdd(MIDIPacketList *pktlist, ByteCount listSize,
                                     MIDIPacket *curPacket, MIDITimeStamp time,
                                     ByteCount nData, const Byte *data);

#ifdef __cplusplus
}
#endif

#endif /* __MIDIServices_h__ */
