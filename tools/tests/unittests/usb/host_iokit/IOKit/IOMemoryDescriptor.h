// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_IOMEMORYDESCRIPTOR_H
#define _HOST_IOKIT_IOMEMORYDESCRIPTOR_H

#include <libkern/c++/OSObject.h>
#include <IOKit/IOTypes.h>
#include <string.h>

class IOMemoryMap : public OSObject {
    OSDeclareDefaultStructors(IOMemoryMap) IOVirtualAddress fVirt;
    IOByteCount fLen;
    IOPhysicalAddress fPhys;

  public:
    static IOMemoryMap *withRange(IOVirtualAddress virt, IOByteCount len,
                                  IOPhysicalAddress phys = 0) {
        IOMemoryMap *m = new IOMemoryMap();
        m->fVirt = virt;
        m->fLen = len;
        m->fPhys = phys ? phys : (IOPhysicalAddress)virt;
        return m;
    }
    virtual IOVirtualAddress getVirtualAddress() {
        return fVirt;
    }
    virtual IOByteCount getLength() {
        return fLen;
    }
    virtual IOPhysicalAddress getPhysicalAddress() {
        return fPhys;
    }
};

class IOMemoryDescriptor : public OSObject {
  OSDeclareDefaultStructors(IOMemoryDescriptor) protected : void *fData;
    IOByteCount fLength;
    IODirection fDirection;
    bool fOwnsData;

  public:
    static IOMemoryDescriptor *withAddress(void *address, IOByteCount withLength,
                                           IODirection withDirection) {
        IOMemoryDescriptor *d = new IOMemoryDescriptor();
        d->fData = address;
        d->fLength = withLength;
        d->fDirection = withDirection;
        d->fOwnsData = false;
        return d;
    }

    static IOMemoryDescriptor *withPhysicalAddress(IOPhysicalAddress address,
                                                   IOByteCount withLength,
                                                   IODirection withDirection) {
        return withAddress((void *)(uintptr_t)address, withLength, withDirection);
    }

    virtual IOReturn prepare(IODirection forDirection = kIODirectionNone) {
        (void)forDirection;
        return kIOReturnSuccess;
    }
    virtual IOReturn complete(IODirection forDirection = kIODirectionNone) {
        (void)forDirection;
        return kIOReturnSuccess;
    }
    virtual IOByteCount getLength() const {
        return fLength;
    }
    virtual IODirection getDirection() const {
        return fDirection;
    }

    virtual IOByteCount readBytes(IOByteCount offset, void *bytes, IOByteCount withLength) {
        if (!fData || !bytes || offset >= fLength)
            return 0;
        IOByteCount avail = fLength - offset;
        IOByteCount n = (withLength < avail) ? withLength : avail;
        memcpy(bytes, (const uint8_t *)fData + offset, (size_t)n);
        return n;
    }

    virtual IOByteCount writeBytes(IOByteCount offset, const void *bytes, IOByteCount withLength) {
        if (!fData || !bytes || offset >= fLength)
            return 0;
        IOByteCount avail = fLength - offset;
        IOByteCount n = (withLength < avail) ? withLength : avail;
        memcpy((uint8_t *)fData + offset, bytes, (size_t)n);
        return n;
    }

    virtual IOPhysicalAddress getPhysicalAddress() {
        return (IOPhysicalAddress)(uintptr_t)fData;
    }

    virtual IOMemoryMap *map(IOOptionBits options = 0) {
        (void)options;
        return IOMemoryMap::withRange((IOVirtualAddress)(uintptr_t)fData, fLength,
                                      (IOPhysicalAddress)(uintptr_t)fData);
    }

    virtual void *getBytesNoCopy() {
        return fData;
    }
};

#endif
