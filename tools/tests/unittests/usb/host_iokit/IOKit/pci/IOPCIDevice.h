// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
#ifndef _HOST_IOKIT_PCI_IOPCIDEVICE_H
#define _HOST_IOKIT_PCI_IOPCIDEVICE_H

#include <IOKit/IOService.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOInterruptEventSource.h>

enum {
    kIOInterruptTypePCIMessaged = 0x00010000,
};

enum {
    kIOPCIConfigVendorID = 0x00,
    kIOPCIConfigDeviceID = 0x02,
    kIOPCIConfigCommand = 0x04,
    kIOPCIConfigStatus = 0x06,
    kIOPCIConfigRevisionID = 0x08,
    kIOPCIConfigClassCode = 0x09,
    kIOPCIConfigBaseAddress0 = 0x10,
    kIOPCIConfigBaseAddress1 = 0x14,
    kIOPCIConfigMemoryBase = 0x20,
    kIOPCIConfigMemoryLimit = 0x22,
};

struct IOPCIPhysicalAddress {
    union {
        struct {
            UInt32 registerNum : 8;
            UInt32 functionNum : 3;
            UInt32 deviceNum : 5;
            UInt32 busNum : 8;
            UInt32 space : 2;
            UInt32 reserved : 6;
        } s;
        UInt32 bits;
    } physHi;
    UInt32 physMid;
    UInt32 physLo;
    UInt32 lengthHi;
    UInt32 lengthLo;
};

class IODeviceMemory : public IOMemoryDescriptor {
  OSDeclareDefaultStructors(IODeviceMemory) public
      : static IODeviceMemory *withRange(void *virt, IOByteCount len) {
        IODeviceMemory *m = new IODeviceMemory();
        m->fData = virt;
        m->fLength = len;
        m->fDirection = kIODirectionInOut;
        m->fOwnsData = false;
        return m;
    }
};

class IOPCIDevice : public IOService {
    OSDeclareDefaultStructors(IOPCIDevice) IODeviceMemory *fBar0;
    uint8_t fConfig[256];
    IOInterruptEventSource *fInterruptSource;

  public:
    void setBar0Memory(void *virt, IOByteCount len) {
        if (fBar0)
            fBar0->release();
        fBar0 = IODeviceMemory::withRange(virt, len);
    }
    void setConfigIds(uint16_t vendor, uint16_t device, uint32_t classCode) {
        *(uint16_t *)&fConfig[kIOPCIConfigVendorID] = vendor;
        *(uint16_t *)&fConfig[kIOPCIConfigDeviceID] = device;
        *(uint32_t *)&fConfig[kIOPCIConfigRevisionID] = (classCode << 8);
    }
    void setRegisteredInterrupt(IOInterruptEventSource *src) {
        fInterruptSource = src;
    }
    int registeredInterruptIndex() const {
        return fInterruptSource ? fInterruptSource->intIndex() : -1;
    }
    virtual IOReturn getInterruptType(int source, int *interruptType) {
        if (!interruptType)
            return kIOReturnBadArgument;
        /* Match IOPCIBridge::getNubResources() (msiDefault == false):
         * index 0 is legacy INTx, index 1 is MSI. */
        if (source == 0) {
            *interruptType = 0;
            return kIOReturnSuccess;
        }
        if (source == 1) {
            *interruptType = kIOInterruptTypePCIMessaged;
            return kIOReturnSuccess;
        }
        return kIOReturnUnsupported;
    }
    void triggerMSI() {
        if (fInterruptSource)
            fInterruptSource->fireInterrupt(1);
    }
    virtual void free() override {
        if (fBar0) {
            fBar0->release();
            fBar0 = NULL;
        }
        IOService::free();
    }
    virtual IODeviceMemory *getDeviceMemoryWithRegister(UInt8 reg) {
        if (reg == kIOPCIConfigBaseAddress0)
            return fBar0;
        return NULL;
    }
    virtual void setMemoryEnable(bool enable) {
        (void)enable;
    }
    virtual void setBusMasterEnable(bool enable) {
        (void)enable;
    }
    virtual UInt32 configRead32(UInt8 offset) {
        if (offset + 4 > sizeof(fConfig))
            return 0;
        UInt32 v;
        memcpy(&v, &fConfig[offset], 4);
        return v;
    }
    virtual UInt16 configRead16(UInt8 offset) {
        if (offset + 2 > sizeof(fConfig))
            return 0;
        UInt16 v;
        memcpy(&v, &fConfig[offset], 2);
        return v;
    }
    virtual UInt8 configRead8(UInt8 offset) {
        return (offset < sizeof(fConfig)) ? fConfig[offset] : 0;
    }
    virtual void configWrite32(UInt8 offset, UInt32 data) {
        if (offset + 4 <= sizeof(fConfig))
            memcpy(&fConfig[offset], &data, 4);
    }
    virtual void configWrite16(UInt8 offset, UInt16 data) {
        if (offset + 2 <= sizeof(fConfig))
            memcpy(&fConfig[offset], &data, 2);
    }
    virtual void configWrite8(UInt8 offset, UInt8 data) {
        if (offset < sizeof(fConfig))
            fConfig[offset] = data;
    }
};

#endif
