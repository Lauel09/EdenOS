/*
 * Copyright (C) 2026 Zoe Knox. All rights reserved.
 * Portions Copyright (c) 2026 EdenOS Project. All rights reserved.
 *
 * Dual-arch ECAM PCI bridge using MCFG properties.
 */

#include "ACPIPlatformExpert.h"

OSDefineMetaClassAndStructors(ACPIPCIBridge, IOPCIBridge);

static bool readU64Prop(IOService *provider, const char *key, uint64_t *out)
{
    OSObject *obj = provider->getProperty(key);
    if (OSData *d = OSDynamicCast(OSData, obj)) {
        if (d->getLength() >= sizeof(uint64_t)) {
            bcopy(d->getBytesNoCopy(), out, sizeof(uint64_t));
            return true;
        }
    } else if (OSNumber *n = OSDynamicCast(OSNumber, obj)) {
        *out = n->unsigned64BitValue();
        return true;
    }
    return false;
}

static bool readU32Prop(IOService *provider, const char *key, uint32_t *out)
{
    OSObject *obj = provider->getProperty(key);
    if (OSData *d = OSDynamicCast(OSData, obj)) {
        if (d->getLength() >= sizeof(uint32_t)) {
            bcopy(d->getBytesNoCopy(), out, sizeof(uint32_t));
            return true;
        }
    } else if (OSNumber *n = OSDynamicCast(OSNumber, obj)) {
        *out = n->unsigned32BitValue();
        return true;
    }
    return false;
}

bool
ACPIPCIBridge::loadProviderInfo(IOService *provider)
{
    if (!provider) return false;

    uint32_t tmpStart = 0;
    uint32_t tmpEnd = 0;
    if (!readU64Prop(provider, "acpi-mcfg-base", &fMCFGBase)) return false;
    if (!readU32Prop(provider, "acpi-mcfg-start-bus", &tmpStart)) {
        if (!readU32Prop(provider, "start-bus", &tmpStart)) return false;
    }
    if (!readU32Prop(provider, "acpi-mcfg-end-bus", &tmpEnd)) {
        if (!readU32Prop(provider, "end-bus", &tmpEnd)) return false;
    }

    OSData *regData = OSDynamicCast(OSData, provider->getProperty("reg"));
    if (regData && regData->getLength() >= sizeof(fBridgeSpace)) {
        bcopy(regData->getBytesNoCopy(), &fBridgeSpace, sizeof(fBridgeSpace));
    } else {
        bzero(&fBridgeSpace, sizeof(fBridgeSpace));
        fBridgeSpace.s.busNum = (uint8_t)tmpStart;
    }

    fFirstBus = (uint8_t)tmpStart;
    fLastBus  = (uint8_t)tmpEnd;
    return true;
}

bool
ACPIPCIBridge::mapConfig(IOPCIAddressSpace space,
                         UInt8 offset,
                         vm_size_t len,
                         IOMemoryDescriptor **descOut,
                         IOMemoryMap **mapOut,
                         uint32_t *inPageOut)
{
    if (!descOut || !mapOut || !inPageOut)
        return false;
    if (space.s.busNum < fFirstBus || space.s.busNum > fLastBus)
        return false;

    uint64_t cfgAddr = fMCFGBase
                     + (((uint64_t)(space.s.busNum - fFirstBus)) << 20)
                     + (((uint64_t)space.s.deviceNum) << 15)
                     + (((uint64_t)space.s.functionNum) << 12)
                     + (uint64_t)offset;

    uint64_t pageBase = (cfgAddr & ~0xFFFULL);
    uint32_t inPage = (uint32_t)(cfgAddr & 0xFFFULL);
    if ((inPage + len) > 0x1000) return false;

    IOMemoryDescriptor *desc
        = IOMemoryDescriptor::withPhysicalAddress((IOPhysicalAddress)pageBase,
                                                  0x1000,
                                                  kIODirectionInOut);
    if (!desc) return false;
    IOMemoryMap *map = desc->map(0);
    if (!map) {
        desc->release();
        return false;
    }

    *descOut = desc;
    *mapOut = map;
    *inPageOut = inPage;
    return true;
}

bool
ACPIPCIBridge::start(IOService *provider)
{
    if (!loadProviderInfo(provider)) {
        kprintf("ACPIPCIBridge: missing provider properties (%s)\n",
                provider ? provider->getName() : "null");
        return false;
    }
    return IOPCIBridge::start(provider);
}

UInt8 ACPIPCIBridge::firstBusNum(void) { return fFirstBus; }
UInt8 ACPIPCIBridge::lastBusNum(void)  { return fLastBus; }
IOPCIAddressSpace ACPIPCIBridge::getBridgeSpace(void) { return fBridgeSpace; }
IODeviceMemory *ACPIPCIBridge::ioDeviceMemory(void) { return NULL; }

UInt32
ACPIPCIBridge::configRead32(IOPCIAddressSpace space, UInt8 offset)
{
    IOMemoryDescriptor *desc = NULL;
    IOMemoryMap *map = NULL;
    uint32_t inPage = 0;
    if (!mapConfig(space, offset, sizeof(uint32_t), &desc, &map, &inPage))
        return 0xFFFFFFFFU;

    volatile uint32_t *cfg = (volatile uint32_t *)((uintptr_t)map->getVirtualAddress() + inPage);
    uint32_t value = *cfg;
    map->release();
    desc->release();
    return value;
}

UInt16
ACPIPCIBridge::configRead16(IOPCIAddressSpace space, UInt8 offset)
{
    IOMemoryDescriptor *desc = NULL;
    IOMemoryMap *map = NULL;
    uint32_t inPage = 0;
    if (!mapConfig(space, offset, sizeof(uint16_t), &desc, &map, &inPage))
        return 0xFFFFU;

    volatile uint16_t *cfg = (volatile uint16_t *)((uintptr_t)map->getVirtualAddress() + inPage);
    uint16_t value = *cfg;
    map->release();
    desc->release();
    return value;
}

UInt8
ACPIPCIBridge::configRead8(IOPCIAddressSpace space, UInt8 offset)
{
    IOMemoryDescriptor *desc = NULL;
    IOMemoryMap *map = NULL;
    uint32_t inPage = 0;
    if (!mapConfig(space, offset, sizeof(uint8_t), &desc, &map, &inPage))
        return 0xFFU;

    volatile uint8_t *cfg = (volatile uint8_t *)((uintptr_t)map->getVirtualAddress() + inPage);
    uint8_t value = *cfg;
    map->release();
    desc->release();
    return value;
}

void
ACPIPCIBridge::configWrite32(IOPCIAddressSpace space, UInt8 offset, UInt32 data)
{
    IOMemoryDescriptor *desc = NULL;
    IOMemoryMap *map = NULL;
    uint32_t inPage = 0;
    if (!mapConfig(space, offset, sizeof(uint32_t), &desc, &map, &inPage))
        return;

    volatile uint32_t *cfg = (volatile uint32_t *)((uintptr_t)map->getVirtualAddress() + inPage);
    *cfg = data;
    map->release();
    desc->release();
}

void
ACPIPCIBridge::configWrite16(IOPCIAddressSpace space, UInt8 offset, UInt16 data)
{
    IOMemoryDescriptor *desc = NULL;
    IOMemoryMap *map = NULL;
    uint32_t inPage = 0;
    if (!mapConfig(space, offset, sizeof(uint16_t), &desc, &map, &inPage))
        return;

    volatile uint16_t *cfg = (volatile uint16_t *)((uintptr_t)map->getVirtualAddress() + inPage);
    *cfg = data;
    map->release();
    desc->release();
}

void
ACPIPCIBridge::configWrite8(IOPCIAddressSpace space, UInt8 offset, UInt8 data)
{
    IOMemoryDescriptor *desc = NULL;
    IOMemoryMap *map = NULL;
    uint32_t inPage = 0;
    if (!mapConfig(space, offset, sizeof(uint8_t), &desc, &map, &inPage))
        return;

    volatile uint8_t *cfg = (volatile uint8_t *)((uintptr_t)map->getVirtualAddress() + inPage);
    *cfg = data;
    map->release();
    desc->release();
}
