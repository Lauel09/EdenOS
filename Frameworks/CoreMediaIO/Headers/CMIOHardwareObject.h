/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Clean-room CoreMediaIO hardware object declarations for EdenOS.
 */

#ifndef __CMIOHardwareObject_h__
#define __CMIOHardwareObject_h__

#include <CoreFoundation/CFBase.h>
#include <dispatch/dispatch.h>

#if defined(__cplusplus)
extern "C" {
#endif

#pragma pack(push, 4)

typedef UInt32 CMIOObjectPropertySelector;
typedef UInt32 CMIOObjectPropertyScope;
typedef UInt32 CMIOObjectPropertyElement;

struct CMIOObjectPropertyAddress {
    CMIOObjectPropertySelector mSelector;
    CMIOObjectPropertyScope mScope;
    CMIOObjectPropertyElement mElement;
};
typedef struct CMIOObjectPropertyAddress CMIOObjectPropertyAddress;

enum {
    kCMIOObjectPropertySelectorWildcard = '****',
    kCMIOObjectPropertyScopeWildcard = '****',
    kCMIOObjectPropertyElementWildcard = 0xFFFFFFFFUL
};

typedef UInt32 CMIOClassID;
typedef UInt32 CMIOObjectID;

typedef OSStatus (*CMIOObjectPropertyListenerProc)(
    CMIOObjectID objectID,
    UInt32 numberAddresses,
    const CMIOObjectPropertyAddress addresses[],
    void *clientData);

#if defined(__BLOCKS__)
typedef void (^CMIOObjectPropertyListenerBlock)(
    UInt32 numberAddresses,
    const CMIOObjectPropertyAddress addresses[]);
#endif

enum {
    kCMIOObjectPropertyScopeGlobal = 'glob',
    kCMIOObjectPropertyElementMain = 0UL,
    kCMIOObjectPropertyElementMaster = kCMIOObjectPropertyElementMain,
    kCMIOObjectClassID = 'aobj',
    kCMIOObjectClassIDWildcard = '****',
    kCMIOObjectUnknown = 0UL
};

enum {
    kCMIOObjectPropertyClass = 'clas',
    kCMIOObjectPropertyOwner = 'stdv',
    kCMIOObjectPropertyCreator = 'oplg',
    kCMIOObjectPropertyName = 'lnam',
    kCMIOObjectPropertyManufacturer = 'lmak',
    kCMIOObjectPropertyElementName = 'lchn',
    kCMIOObjectPropertyElementCategoryName = 'lccn',
    kCMIOObjectPropertyElementNumberName = 'lcnn',
    kCMIOObjectPropertyOwnedObjects = 'ownd',
    kCMIOObjectPropertyListenerAdded = 'lisa',
    kCMIOObjectPropertyListenerRemoved = 'lisr'
};

extern void CMIOObjectShow(CMIOObjectID objectID);

extern Boolean CMIOObjectHasProperty(CMIOObjectID objectID,
                                     const CMIOObjectPropertyAddress *address);

extern OSStatus CMIOObjectIsPropertySettable(CMIOObjectID objectID,
                                             const CMIOObjectPropertyAddress *address,
                                             Boolean *isSettable);

extern OSStatus CMIOObjectGetPropertyDataSize(CMIOObjectID objectID,
                                              const CMIOObjectPropertyAddress *address,
                                              UInt32 qualifierDataSize,
                                              const void *qualifierData,
                                              UInt32 *dataSize);

extern OSStatus CMIOObjectGetPropertyData(CMIOObjectID objectID,
                                          const CMIOObjectPropertyAddress *address,
                                          UInt32 qualifierDataSize,
                                          const void *qualifierData,
                                          UInt32 dataSize,
                                          UInt32 *dataUsed,
                                          void *data);

extern OSStatus CMIOObjectSetPropertyData(CMIOObjectID objectID,
                                          const CMIOObjectPropertyAddress *address,
                                          UInt32 qualifierDataSize,
                                          const void *qualifierData,
                                          UInt32 dataSize,
                                          const void *data);

extern OSStatus CMIOObjectAddPropertyListener(CMIOObjectID objectID,
                                              const CMIOObjectPropertyAddress *address,
                                              CMIOObjectPropertyListenerProc listener,
                                              void *clientData);

extern OSStatus CMIOObjectRemovePropertyListener(CMIOObjectID objectID,
                                                 const CMIOObjectPropertyAddress *address,
                                                 CMIOObjectPropertyListenerProc listener,
                                                 void *clientData);

#if defined(__BLOCKS__)
extern OSStatus CMIOObjectAddPropertyListenerBlock(CMIOObjectID objectID,
                                                   const CMIOObjectPropertyAddress *address,
                                                   dispatch_queue_t dispatchQueue,
                                                   CMIOObjectPropertyListenerBlock listener);

extern OSStatus CMIOObjectRemovePropertyListenerBlock(CMIOObjectID objectID,
                                                      const CMIOObjectPropertyAddress *address,
                                                      dispatch_queue_t dispatchQueue,
                                                      CMIOObjectPropertyListenerBlock listener);
#endif

#pragma pack(pop)

#if defined(__cplusplus)
}
#endif

#endif /* __CMIOHardwareObject_h__ */
