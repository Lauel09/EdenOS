// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_STORAGE_IOMEDIA_H
#define _HOST_IOKIT_STORAGE_IOMEDIA_H
#include <IOKit/IOService.h>
typedef UInt32 IOStorageSynchronizeOptions;
struct IOStorageAttributes {
    UInt32 options;
};
typedef void (*IOStorageCompletionAction)(void *target, void *parameter, IOReturn status,
                                          UInt64 actualByteCount);
struct IOStorageCompletion {
    void *target;
    IOStorageCompletionAction action;
    void *parameter;
};
class IOMedia : public IOService {
    OSDeclareDefaultStructors(IOMedia)
};
#endif
