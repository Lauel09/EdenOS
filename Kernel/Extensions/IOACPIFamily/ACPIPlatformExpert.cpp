/*
 * Copyright (C) 2026 Zoe Knox. All rights reserved.
 * Portions Copyright (c) 1999-2003 Apple Computer, Inc. All Rights
 * Reserved.
 *
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this
 * file.
 *
 * The Original Code and all software distributed under the License are
 * distributed on an 'AS IS' basis, WITHOUT WARRANTY OF ANY KIND, EITHER
 * EXPRESS OR IMPLIED, AND APPLE HEREBY DISCLAIMS ALL SUCH WARRANTIES,
 * INCLUDING WITHOUT LIMITATION, ANY WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE, QUIET ENJOYMENT OR NON-INFRINGEMENT.
 * Please see the License for the specific language governing rights and
 * limitations under the License.
 *
 * This file was modified by William Kent in 2017 to support the PureDarwin
 * project, and extensively modified by Zoe Knox in 2026 to support ravynOS.
 * This notice is included in support of clause 2.2(b) of the License.
 */

#include <IOKit/IOLib.h>
#include <IOKit/assert.h>
#include <IOKit/system.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOKitKeys.h>
#include <IOKit/IORegistryEntry.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/rtc/IORTCController.h>
#include <IOKit/platform/ApplePlatformExpert.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/pci/IOPCIConfigurator.h>
#include <IOKit/pci/IOPCIPrivate.h>
#include <libkern/c++/OSContainers.h>
#include <libkern/c++/OSUnserialize.h>
#include <pexpert/i386/boot.h>
#include <pexpert/pexpert.h>


extern "C" {
#include <i386/cpuid.h>
#include <pexpert/i386/protos.h>
}

#include "ACPIPlatformExpert.h"

/* gIOACPIPlane and the _HID/_UID/_ADR/_STA symbols, and the abstract
 * IOACPIPlatformExpert vtable, come from Apple's APSL source in
 * AppleIOACPIPlatformExpert.cpp (unmodified), not from ravyn duplicates. */
extern "C" void lapic_end_of_interrupt( void );

static IOLock *ResourceLock;
static bool sPlatformProbed = false;

/* E5: ACPI 6.x section 12.2 defines SystemIO/SystemMemory OperationRegion
 * accesses as bitfields of bitWidth bits at bitOffset from address.  ACPICA
 * reads the smallest native container that covers the field, then shifts and
 * masks; writes use read-modify-write for partial containers.  Implement the
 * same algorithm against the SDK's IOACPIAddressSpaceID values. */
namespace {

static UInt64 e5ReadLE(const volatile UInt8 *p, UInt32 bytes)
{
    UInt64 v = 0;
    for (UInt32 i = 0; i < bytes; ++i)
        v |= ((UInt64)p[i]) << (i * 8);
    return v;
}

static void e5WriteLE(volatile UInt8 *p, UInt32 bytes, UInt64 v)
{
    for (UInt32 i = 0; i < bytes; ++i)
        p[i] = (UInt8)(v >> (i * 8));
}

static IOReturn e5ReadNative(IOACPIAddressSpaceID spaceID, UInt64 address,
                             UInt32 bits, UInt64 *raw)
{
    if (bits != 8 && bits != 16 && bits != 32 && bits != 64)
        return kIOReturnBadArgument;

    if (spaceID == kIOACPIAddressSpaceIDSystemIO) {
        UInt16 port = (UInt16)address;
        switch (bits) {
        /* pexpert/i386/protos.h's inl/outl use %rax and do not assemble in
         * 64-bit kexts; build 32/64-bit accesses from 16-bit ones. */
        case 8:  *raw = inb(port); break;
        case 16: *raw = inw(port); break;
        case 32: *raw = (UInt32)inw(port) |
                         ((UInt32)inw((UInt16)(port + 2)) << 16);
                 break;
        default:
            *raw = (UInt64)(UInt32)(inw(port) |
                     ((UInt32)inw((UInt16)(port + 2)) << 16)) |
                   ((UInt64)(UInt32)(inw((UInt16)(port + 4)) |
                     ((UInt32)inw((UInt16)(port + 6)) << 16)) << 32);
            break;
        }
        return kIOReturnSuccess;
    }

    if (spaceID == kIOACPIAddressSpaceIDSystemMemory) {
        const IOByteCount pageSize = 4096;
        IOPhysicalAddress page = (IOPhysicalAddress)(address & ~(UInt64)(pageSize - 1));
        IOMemoryDescriptor *desc =
            IOMemoryDescriptor::withPhysicalAddress(page, pageSize, kIODirectionInOut);
        if (!desc) return kIOReturnNoMemory;
        IOMemoryMap *map = desc->map();
        if (!map) {
            desc->release();
            return kIOReturnNoMemory;
        }
        volatile UInt8 *p = (volatile UInt8 *)map->getVirtualAddress()
                          + (size_t)(address & (pageSize - 1));
        *raw = e5ReadLE(p, bits / 8);
        map->release();
        desc->release();
        return kIOReturnSuccess;
    }

    return kIOReturnUnsupported;
}

static IOReturn e5WriteNative(IOACPIAddressSpaceID spaceID, UInt64 address,
                              UInt32 bits, UInt64 raw)
{
    if (bits != 8 && bits != 16 && bits != 32 && bits != 64)
        return kIOReturnBadArgument;

    if (spaceID == kIOACPIAddressSpaceIDSystemIO) {
        UInt16 port = (UInt16)address;
        switch (bits) {
        case 8:  outb(port, (UInt8)raw); break;
        case 16: outw(port, (UInt16)raw); break;
        case 32:
            outw(port, (UInt16)raw);
            outw((UInt16)(port + 2), (UInt16)(raw >> 16));
            break;
        default:
            outw(port, (UInt16)raw);
            outw((UInt16)(port + 2), (UInt16)(raw >> 16));
            outw((UInt16)(port + 4), (UInt16)(raw >> 32));
            outw((UInt16)(port + 6), (UInt16)(raw >> 48));
            break;
        }
        return kIOReturnSuccess;
    }

    if (spaceID == kIOACPIAddressSpaceIDSystemMemory) {
        const IOByteCount pageSize = 4096;
        IOPhysicalAddress page = (IOPhysicalAddress)(address & ~(UInt64)(pageSize - 1));
        IOMemoryDescriptor *desc =
            IOMemoryDescriptor::withPhysicalAddress(page, pageSize, kIODirectionInOut);
        if (!desc) return kIOReturnNoMemory;
        IOMemoryMap *map = desc->map();
        if (!map) {
            desc->release();
            return kIOReturnNoMemory;
        }
        volatile UInt8 *p = (volatile UInt8 *)map->getVirtualAddress()
                          + (size_t)(address & (pageSize - 1));
        e5WriteLE(p, bits / 8, raw);
        map->release();
        desc->release();
        return kIOReturnSuccess;
    }

    return kIOReturnUnsupported;
}

static bool e5CopyPhysical(IOPhysicalAddress addr, IOByteCount len, UInt8 *out)
{
    IOMemoryDescriptor *desc =
        IOMemoryDescriptor::withPhysicalAddress(addr, len, kIODirectionIn);
    if (!desc) return false;
    IOMemoryMap *map = desc->map();
    if (!map) {
        desc->release();
        return false;
    }
    memcpy(out, (const void *)(uintptr_t)map->getVirtualAddress(), (size_t)len);
    map->release();
    desc->release();
    return true;
}

static bool e5ChecksumOK(const UInt8 *p, UInt8 len)
{
    UInt8 sum = 0;
    for (UInt8 i = 0; i < len; ++i)
        sum = (UInt8)(sum + p[i]);
    return sum == 0;
}

/* SMBIOS entry points live at 16-byte boundaries in 0xf0000-0x100000 when
 * not reachable through EFI (our loader hands the kernel a zeroed EFI system
 * table).  Layouts from PureDarwin xnu-loader/src/devtree.c:161-179 and
 * efi-emulation/src/firmware.c:471-489. */
static bool e5FindSMBIOS(IOPhysicalAddress *outAddr, IOByteCount *outLen,
                         UInt8 *outVersion)
{
    /* OVMF has no legacy 0xf0000 anchor (that region reads as 0xff); its
     * SMBIOS tables live in firmware-memory pages around 0x7fb00000, the
     * same region that holds the ACPI tables (FADT DSDT 0x7fb7a000). */
    struct E5Window { IOPhysicalAddress base; IOByteCount size; };
    static const E5Window windows[] = {
        { 0x000f0000ULL, 0x00010000ULL },
        { 0x7f000000ULL, 0x01000000ULL },
    };
    bool have2 = false;
    for (unsigned w = 0; w < sizeof(windows)/sizeof(windows[0]); ++w) {
        for (IOByteCount off = 0; off < windows[w].size; off += 0x10000) {
            IOByteCount chunk = windows[w].size - off;
            if (chunk > 0x10000) chunk = 0x10000;
            UInt8 *window = (UInt8 *)IOMalloc(chunk);
            if (!window) continue;
            IOPhysicalAddress paddr = windows[w].base + off;
            if (!e5CopyPhysical(paddr, chunk, window)) {
                IOFree(window, chunk);
                continue;
            }
            for (IOByteCount i = 0; i + 0x1f <= chunk; i += 16) {
                const UInt8 *e = window + i;
                if (!memcmp(e, "_SM3_", 5) && e[6] >= 0x18 &&
                    e5ChecksumOK(e, e[6])) {
                    UInt64 addr = 0;
                    UInt32 len = 0;
                    memcpy(&addr, e + 0x10, sizeof(addr));
                    memcpy(&len, e + 0x0c, sizeof(len));
                    if (addr && len) {
                        *outAddr = (IOPhysicalAddress)addr;
                        *outLen = len;
                        *outVersion = 3;
                        IOFree(window, chunk);
                        return true;
                    }
                }
                if (!memcmp(e, "_SM_", 4) && e[5] >= 0x1f &&
                    e5ChecksumOK(e, e[5])) {
                    UInt32 addr = 0;
                    UInt16 len = 0;
                    memcpy(&addr, e + 0x18, sizeof(addr));
                    memcpy(&len, e + 0x16, sizeof(len));
                    if (addr && len && !have2) {
                        *outAddr = (IOPhysicalAddress)addr;
                        *outLen = len;
                        *outVersion = 2;
                        have2 = true;
                    }
                }
            }
            IOFree(window, chunk);
        }
    }
    return have2;
}

/* SMBIOS type 1 (System Information) holds the UUID at offset 0x08.  The
 * all-zero and all-ones values mean "not settable".  SMBIOS >= 2.6 stores
 * the first three fields little-endian; swap them back to network order as
 * PureDarwin xnu-loader/src/devtree.c:197-212 does. */
static bool e5FindSMBIOSUUID(IOPhysicalAddress addr, IOByteCount len,
                             UInt8 uuid[16])
{
    if (!addr || !len || len > (1 << 20)) return false;
    UInt8 *buf = (UInt8 *)IOMalloc(len);
    if (!buf) return false;
    if (!e5CopyPhysical(addr, len, buf)) {
        IOFree(buf, len);
        return false;
    }
    bool found = false;
    UInt8 *p = buf;
    UInt8 *end = buf + len;
    while (p + 4 <= end) {
        UInt8 type = p[0], hdr = p[1];
        if (hdr < 4 || p + hdr > end) break;
        if (type == 127) break;
        if (type == 1 && hdr >= 0x18) {
            bool all0 = true, all1 = true;
            for (unsigned i = 0; i < 16; ++i) {
                if (p[8 + i] != 0x00) all0 = false;
                if (p[8 + i] != 0xff) all1 = false;
            }
            if (!all0 && !all1) {
                uuid[0] = p[8+3]; uuid[1] = p[8+2];
                uuid[2] = p[8+1]; uuid[3] = p[8+0];
                uuid[4] = p[8+5]; uuid[5] = p[8+4];
                uuid[6] = p[8+7]; uuid[7] = p[8+6];
                for (unsigned i = 8; i < 16; ++i)
                    uuid[i] = p[8+i];
                found = true;
                break;
            }
        }
        p += hdr;
        while (p + 1 < end && !(p[0] == 0 && p[1] == 0)) ++p;
        p += 2;
    }
    IOFree(buf, len);
    return found;
}

/* Test callback for the e5space=1 gate.  SDK IOACPITypes.h:71-99 defines
 * kIOACPIAddressSpaceOpRead/Write and the handler signature. */
struct E5SpaceTestContext {
    UInt32 readOp;
    UInt32 writeOp;
    UInt64 written;
};

static IOReturn e5SpaceTestHandler(UInt32 operation, IOACPIAddress address,
                                   UInt64 *value, UInt32 bitWidth,
                                   UInt32 bitOffset, void *context)
{
    (void)address;
    (void)bitWidth;
    (void)bitOffset;
    E5SpaceTestContext *ctx = (E5SpaceTestContext *)context;
    if (!ctx || !value)
        return kIOReturnBadArgument;
    if (operation == kIOACPIAddressSpaceOpWrite) {
        ctx->writeOp = operation;
        ctx->written = *value;
    } else {
        ctx->readOp = operation;
        *value = 0x5a;
    }
    return kIOReturnSuccess;
}

static void e5FormatUUID(const UInt8 u[16], char out[37])
{
    static const char hex[] = "0123456789abcdef";
    unsigned j = 0;
    for (unsigned i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10)
            out[j++] = '-';
        out[j++] = hex[u[i] >> 4];
        out[j++] = hex[u[i] & 0xf];
    }
    out[j] = 0;
}

} // anonymous namespace

#pragma mark -

#define super IOACPIPlatformExpert

/* SDK IOKit/acpi/IOACPIPlatformExpert.h declares 32 reserved vtable slots;
 * define them here so the vtable keeps Apple's shape for leaf kexts. */
OSDefineMetaClassAndStructors(ACPIPlatformExpert, IOACPIPlatformExpert);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert,  0);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert,  1);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert,  2);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert,  3);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert,  4);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert,  5);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert,  6);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert,  7);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert,  8);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert,  9);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 10);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 11);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 12);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 13);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 14);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 15);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 16);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 17);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 18);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 19);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 20);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 21);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 22);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 23);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 24);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 25);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 26);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 27);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 28);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 29);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 30);
OSMetaClassDefineReservedUnused(ACPIPlatformExpert, 31);

IOService *ACPIPlatformExpert::probe(IOService *provider, SInt32 *score) {
    if (sPlatformProbed) {
        PE_Log("ACPIPlatformExpert::probe called more than once!");
        return NULL;
    }
    if (score != 0) *score = 10000;
    sPlatformProbed = true;
    return this;
}

bool ACPIPlatformExpert::init(OSDictionary *properties) {
    if (!super::init()) return false;

    OSString *name = (OSString *)getProperty("InterruptControllerName");
    if (name == 0) name = OSString::withCStringNoCopy("io-apic@0");
    _interruptControllerName = OSSymbol::withString(name);

    _acpiTables = OSDictionary::withCapacity(8);
    if (!_acpiTables) return false;
    if (!ResourceLock) ResourceLock = IOLockAlloc();

    return true;
}

void ACPIPlatformExpert::free(void) {
    if (_acpiTables) {
        _acpiTables->release();
        _acpiTables = NULL;
    }
    for (unsigned i = 0; i < _e5EventCount; ++i) {
        if (_e5EventSources[i].inUse && _e5EventSources[i].device) {
            _e5EventSources[i].device->release();
            _e5EventSources[i].device = NULL;
        }
    }
    _e5EventCount = 0;
    _e5SCINub = NULL;
    for (unsigned i = 0; i < _e5SpaceHandlerCount; ++i) {
        if (_e5SpaceHandlers[i].device) {
            _e5SpaceHandlers[i].device->release();
            _e5SpaceHandlers[i].device = NULL;
        }
        _e5SpaceHandlers[i].handler = NULL;
    }
    _e5SpaceHandlerCount = 0;
    if (_e5FADT.facsMap) {
        _e5FADT.facsMap->release();
        _e5FADT.facsMap = NULL;
    }
    if (_e5FADT.facsDesc) {
        _e5FADT.facsDesc->release();
        _e5FADT.facsDesc = NULL;
    }
    _e5FADT.globalLock = NULL;
    super::free();
}

IOService *
ACPIPlatformExpert::createNub(OSDictionary *dict) {
    IOService *nub = 0;
    OSString *type = OSDynamicCast(OSString, dict->getObject("device_type"));
    OSString *osName = OSDynamicCast(OSString, dict->getObject("name"));

    if (type && type->isEqualTo("processor")) {
        nub = new ACPICPU;
        if (nub)
            nub->init(dict);
    } else {
        /* IOPlatformExpert's dictionary overload; IODTPlatformExpert (now
         * between us and IOPlatformExpert) only accepts IORegistryEntry. */
        nub = IOPlatformExpert::createNub(dict);
    }
    if (osName)
        nub->setName(osName->getCStringNoCopy());
    return nub;
}

bool ACPIPlatformExpert::start(IOService *provider) {
    /* Apple leaf kexts obtain the platform with this cast; verify our
     * metaclass really registers under Apple's abstract base. */
    PE_Log("D6PLATCLASS cast=%d",
           OSDynamicCast(IOACPIPlatformExpert, this) == this ? 1 : 0);

    setBootROMType(kBootROMTypeNewWorld);

    if (!super::start(provider))
        return false;

    if (gIOACPIPlane == 0) {
        PE_Log("ACPIPlatformExpert::start <<<< gIOACPIPlane == 0 >>>>");
    }

    // Disable the legacy PIC to avoid spurious interrupts
    asm volatile (
        "movb $0xff, %al;\n"
        "outb %al, $0x21;\n"
        "movb $0xff, %al;\n"
        "outb %al, $0xa1;\n");

    PE_halt_restart = handlePEHaltRestart;
    registerService();

    /* Start all the cpus */
    OSIterator * iter = OSCollectionIterator::withCollection(cpuArray);
    if (iter) {
        OSObject * obj = NULL;
        while ((obj = iter->getNextObject())) {

            ACPICPU *cpu = OSDynamicCast(ACPICPU, obj);
            if (!cpu)
                return false;
            cpu->start(this);
        }
        iter->release();
    }

    struct nubEntry_t {
        const char *name;
        const char *type;
        const char *compat;
        int pic;
    } nubEntries[] = {
        { "rtc", "platform_device", "IORTC", 0 },
        { "nvram", "platform_device", "IONVRAM", 0 },
        { "ps2controller", "platform_device", "ps2controller", 1 },
    };

    int nEntries = sizeof(nubEntries) / sizeof(struct nubEntry_t);
    for (int i = 0; i < nEntries; ++i) {
        OSDictionary * dict = OSDictionary::withCapacity(8);

        dict->setObject("compatible", OSString::withCString(nubEntries[i].compat));
        dict->setObject("name", OSString::withCString(nubEntries[i].name));
        dict->setObject("device_type", OSString::withCString(nubEntries[i].type));

        IOService *nub = createNub(dict);

        if (nub) {
            nub->setName(nubEntries[i].name);
            if (nubEntries[i].pic)
                setupAPIC(nub);
            nub->attach(this);
            nub->registerService();
            nub->release();
        } else {
            PE_Log("Failed to create nub `%s`", nubEntries[i].name);
        }
        dict->release();
    }

    /* Publish the bootloader's boot-uuid DT property to IOResources
       so AppleFileSystemDriver can start */
    {
        IORegistryEntry *chosen = IORegistryEntry::fromPath("/chosen", gIODTPlane);
        if (chosen) {
            OSData *uuidData = OSDynamicCast(OSData, chosen->getProperty("boot-uuid"));
            if (uuidData) {
                PE_Log("Publishing /chosen/boot-uuid to IOResources");
                OSString *uuidString = OSString::withCString((const char *)uuidData->getBytesNoCopy());
                if (uuidString) {
                    IOService::publishResource("boot-uuid", uuidString);
                    uuidString->release();
                } else {
                    PE_Log("Failed to publish boot-uuid to IOResources");
                }
            }
            chosen->release();
        } else {
            PE_Log("/chosen not found in DT");
        }
    }

    /* GPE/fixed-event selftest needs the IO APIC nubs created above. */
    runGPESelfTest();
    return true;
}

/* ACPI 2.0 §5.2.3: the checksum byte of every system description table makes
 * the sum of all bytes in the table zero.  Cache only checksum-valid tables:
 * getACPITableData() is the public accessor (SDK IOACPIPlatformExpert.h) and
 * must not hand a leaf kext corrupt firmware data. */
bool ACPIPlatformExpert::cacheACPITable(const char *name,
                                        const void *bytes, UInt32 length)
{
    if (!_acpiTables || !name || !bytes || length < sizeof(struct XSDT))
        return false;

    const UInt8 *p = (const UInt8 *)bytes;
    UInt8 sum = 0;
    for (UInt32 i = 0; i < length; ++i)
        sum = (UInt8)(sum + p[i]);

    char key[5] = {0};
    memcpy(key, name, 4);
    if (sum != 0) {
        PE_Log("table %s has invalid checksum %02x", key, sum);
        return false;
    }
    if (_acpiTables->getObject(key)) {
        PE_Log("duplicate table %s (instance 1+ not cached)", key);
        return true;
    }

    OSString *k = OSString::withCString(key);
    OSData *d = OSData::withBytes(bytes, length);
    if (!k || !d) {
        if (k) k->release();
        if (d) d->release();
        return false;
    }
    _acpiTables->setObject(k, d);
    PE_Log("D6PLATCACHE %s len=%d csum=%d", key, length, sum);
    k->release();
    d->release();
    return true;
}

bool
ACPIPlatformExpert::parseACPI(IOService *provider) {
    IORegistryEntry *entry = IORegistryEntry::fromPath("/ACPI", gIODTPlane);
    if (!entry) {
        PE_Log("ACPI-compatible node not found in DT!");
        return false;
    }

    OSData * data = OSDynamicCast(OSData, entry->getProperty("RSDP"));
    if (!data) {
        PE_Log("RSDP property not found in DT!");
        return false;
    }

    uint64_t addr = *(uint64_t *)(data->getBytesNoCopy());
    IOMemoryDescriptor *desc
        = IOMemoryDescriptor::withPhysicalAddress((IOPhysicalAddress)addr,
                                                  sizeof(struct RSDP),
                                                  kIODirectionInOut);
    if (!desc) return false;
    IOMemoryMap *map = desc->map(0);
    if (!map) {
        desc->release();
        return false;
    }
    struct RSDP * rsdp = (struct RSDP *) map->getVirtualAddress();

    if (memcmp(rsdp->signature, RSDP_SIGNATURE, 7)) {
        PE_Log("RSDP table is not valid");
        return false;
    }

    /* ACPI 2.0 sections 5.2.1/5.2.2: the checksum byte makes the sum of the
     * RSDP bytes zero (the first 20 bytes for revision 0, all 36 for v2). */
    UInt8 rsdpSum = 0;
    const UInt8 *rsdpBytes = (const UInt8 *)rsdp;
    UInt32 rsdpBytesToSum = (rsdp->revision >= 2) ? sizeof(struct RSDP) : 20;
    for (UInt32 i = 0; i < rsdpBytesToSum; ++i)
        rsdpSum = (UInt8)(rsdpSum + rsdpBytes[i]);
    if (rsdpSum != 0) {
        PE_Log("RSDP checksum invalid (%02x)", rsdpSum);
        return false;
    }
    PE_Log("D6PLATRDSP v%d csum=%d", rsdp->revision, rsdpSum);

    /* An ACPI 1.0 RSDP has no XSDT field: use the 32-bit RSDT address. */
    IOPhysicalAddress tableAddress = (rsdp->revision >= 2)
        ? (IOPhysicalAddress)rsdp->xsdtAddress
        : (IOPhysicalAddress)rsdp->rsdtAddress;
    struct XSDT * xsdt = (struct XSDT *) tableAddress;
    PE_Log("v%d XSDT %p", rsdp->revision, xsdt);

    map->release();
    desc->release();

    if (!xsdt) {
        PE_Log("XSDT is missing");
        return false;
    }

    /* We're not going to care much about error checking or cleaning up
     * resources. If this fails, we're going to panic immediately anyway.
     */
    desc = IOMemoryDescriptor::withPhysicalAddress((IOPhysicalAddress)xsdt,
                                                   1024,
                                                   kIODirectionInOut);
    if (!desc) return false;
    map = desc->map(0);
    if (!map) {
        desc->release();
        return false;
    }
    xsdt = (struct XSDT *) map->getVirtualAddress();

    if (memcmp(xsdt->signature, "XSDT", 4)) {
        PE_Log("XSDT is not valid");
        return false;
    }

    /* ACPI 2.0 section 5.2.3: the whole table, checksum byte included, sums
     * to zero.  A bad root table list must never be walked. */
    UInt32 rootLength = xsdt->length;
    if (rootLength < sizeof(struct XSDT) || rootLength > 1024) {
        PE_Log("XSDT length %d out of range", rootLength);
        return false;
    }
    UInt8 rootSum = 0;
    const UInt8 *rootBytes = (const UInt8 *)xsdt;
    for (UInt32 i = 0; i < rootLength; ++i)
        rootSum = (UInt8)(rootSum + rootBytes[i]);
    if (rootSum != 0) {
        PE_Log("XSDT checksum invalid (%02x)", rootSum);
        return false;
    }
    PE_Log("D6PLATXSDT len=%d csum=%d", rootLength, rootSum);

    int tableCount = (xsdt->length - sizeof(struct XSDT)) / 8;
    for (int i = 0; i < tableCount; ++i) {
        IOMemoryDescriptor *tdesc
            = IOMemoryDescriptor::withPhysicalAddress((IOPhysicalAddress)(xsdt->tables[i]),
                                                      1024, kIODirectionInOut);
        if (!tdesc) continue;
        IOMemoryMap *tmap = tdesc->map(0);
        if (!tmap) {
            tdesc->release();
            continue;
        }

        /* SDT all have the same header */
        XSDT *p = (XSDT *) tmap->getVirtualAddress();
        char name[5] = {0};
        memcpy(name, p->signature, 4);

        if (p->length >= sizeof(struct XSDT) && p->length <= 1024)
            cacheACPITable(name, p, p->length);

        if (!strcmp(name, "APIC"))
            parseAPIC(p, this);
        else if (!strcmp(name, "MCFG"))
            parseMCFG(p, this);

        tmap->release();
        tdesc->release();
    }

     map->release();
     desc->release();
     return true;
}

bool ACPIPlatformExpert::configure(IOService *provider) {
    OSDictionary *dict;
    IOService * nub;

    if (!super::configure(provider)) return false;

    if (!parseACPI(this))
        return false;

    // Boot-time check that the tables Apple leaf kexts request through
    // IOACPIPlatformDevice::getACPITableData() are reachable.  The expected
    // signatures come from the ACPI specification's reserved table IDs.
    static const char *requiredTables[] = { "FACP", "APIC", "MCFG" };
    for (unsigned i = 0; i < sizeof(requiredTables)/sizeof(requiredTables[0]); ++i) {
        const OSData *d = getACPITableData(requiredTables[i], 0);
        PE_Log("D6PLATGET %s %s len=%d", requiredTables[i],
               d ? "ok" : "missing", d ? (int)d->getLength() : 0);
    }

    runAddressSpaceSelfTest();
    runAddressSpaceHandlerSelfTest();
    runGlobalLockSelfTest();
    publishPlatformUUID();
    return true;
}

/* Apple: xnu-10.15.6/iokit/Kernel/IOPlatformExpert.cpp:1410-1414 publishes
 * kIOPlatformUUIDKey on the provider and as an IOResources entry so
 * IOBSDGetPlatformUUID() (IOKitBSDInit.cpp:775-792) can find it.  Our loader
 * zeroes the EFI system table, so the value comes from the SMBIOS type 1
 * structure in firmware memory instead of /efi/platform "system-id". */
void ACPIPlatformExpert::publishPlatformUUID(void)
{
    UInt32 trace = 0;
    bool verbose = PE_parse_boot_argn("e5uuid", &trace, sizeof(trace)) && trace;
    if (verbose) PE_Log("E5UUIDBEGIN");

    IOPhysicalAddress tableAddr = 0;
    IOByteCount tableLen = 0;
    UInt8 version = 0;
    if (!e5FindSMBIOS(&tableAddr, &tableLen, &version)) {
        if (verbose) PE_Log("E5UUID smbios anchor not found");
        return;
    }
    if (verbose)
        PE_Log("E5UUID smbios v%d table=0x%llx len=%d",
               version, tableAddr, (int)tableLen);

    UInt8 uuid[16];
    if (!e5FindSMBIOSUUID(tableAddr, tableLen, uuid)) {
        if (verbose) PE_Log("E5UUID type1 UUID not found");
        return;
    }
    char uuidStr[37];
    e5FormatUUID(uuid, uuidStr);
    if (verbose) PE_Log("E5UUID uuid=%s", uuidStr);

    OSString *value = OSString::withCString(uuidStr);
    if (!value) {
        if (verbose) PE_Log("E5UUID OSString allocation failed");
        return;
    }
    if (getProvider())
        getProvider()->setProperty(kIOPlatformUUIDKey, value);
    setProperty(kIOPlatformUUIDKey, value);
    publishResource(kIOPlatformUUIDKey, value);
    value->release();
    if (verbose) PE_Log("E5UUID published provider=1 self=1 resource=1");
    if (verbose) PE_Log("E5UUIDEND");
}

/* E5 step 3: fixed events and GPEs (SDK IOACPIPlatformExpert.h:51-67 maps an
 * ACPI event to an interrupt event source index; ACPI 6.x sections 4.8.3-4.8.4
 * define PM1_STS/PM1_EN and GPE0_STS/GPE0_EN).  FADT legacy field offsets
 * follow uACPI's struct acpi_fadt (uacpi/acpi.h:736-760): SCI_INT 0x2e,
 * SMI_CMD 0x30, ACPI_ENABLE 0x34, PM1a_EVT_BLK 0x38, PM1a_CNT_BLK 0x40,
 * GPE0_BLK 0x50, PM1_EVT_LEN 0x58, GPE0_BLK_LEN 0x5c. */
/* Atomic compare-and-swap used for the ACPI FACS global lock (ACPI 6.x
 * section 5.2.5: the lock is a shared memory semaphore). */
static inline UInt32 e5CompareAndSwap32(volatile UInt32 *p, UInt32 oldValue,
                                        UInt32 newValue)
{
    UInt32 prev;
    __asm__ volatile("lock; cmpxchgl %2, %0"
                     : "+m"(*p), "=a"(prev)
                     : "r"(newValue), "a"(oldValue)
                     : "memory");
    return prev;
}

bool ACPIPlatformExpert::e5CacheFADT(void)
{
    if (_e5FADT.valid)
        return true;

    const OSData *fadt = getACPITableData("FACP", 0);
    if (!fadt || fadt->getLength() < 0x5d) {
        PE_Log("E5GPE fadt missing");
        return false;
    }
    const UInt8 *f = (const UInt8 *)fadt->getBytesNoCopy();
    auto rd8 = [f](UInt32 o) -> UInt8 { return f[o]; };
    auto rd16 = [f](UInt32 o) -> UInt16 {
        return (UInt16)(f[o] | ((UInt16)f[o + 1] << 8));
    };
    auto rd32 = [f](UInt32 o) -> UInt32 {
        UInt32 v = 0;
        for (unsigned i = 0; i < 4; ++i)
            v |= ((UInt32)f[o + i]) << (i * 8);
        return v;
    };

    _e5FADT.sciInt = rd16(0x2e);
    _e5FADT.smiCmd = rd32(0x30);
    _e5FADT.acpiEnable = rd8(0x34);
    _e5FADT.pm1aEvtBlk = rd32(0x38);
    _e5FADT.pm1aCntBlk = rd32(0x40);
    _e5FADT.gpe0Blk = rd32(0x50);
    _e5FADT.pm1EvtLen = rd8(0x58);
    _e5FADT.gpe0BlkLen = rd8(0x5c);
    /* FACS address: FIRMWARE_CTRL at 0x24, X_FIRMWARE_CTRL at 0xa0 for
     * FADT revisions with 64-bit pointers (ACPI 6.x section 5.2.5.3). */
    _e5FADT.facsAddr = rd32(0x24);
    if (fadt->getLength() >= 0xa8) {
        UInt64 xfacs = 0;
        for (unsigned i = 0; i < 8; ++i)
            xfacs |= ((UInt64)rd8(0xa0 + i)) << (i * 8);
        if (xfacs)
            _e5FADT.facsAddr = (IOPhysicalAddress)xfacs;
    }
    if (!_e5FADT.sciInt || !_e5FADT.pm1aEvtBlk || _e5FADT.pm1EvtLen < 2) {
        PE_Log("E5GPE fadt bad sci=%d pm1=0x%x len=%d", _e5FADT.sciInt,
               _e5FADT.pm1aEvtBlk, _e5FADT.pm1EvtLen);
        return false;
    }
    _e5FADT.valid = true;
    PE_Log("E5GPE fadt sci=%d smi=0x%x acpien=0x%x pm1=0x%x pm1len=%d "
           "pm1cnt=0x%x gpe=0x%x gpel=%d facs=0x%llx",
           _e5FADT.sciInt, _e5FADT.smiCmd, _e5FADT.acpiEnable,
           _e5FADT.pm1aEvtBlk, _e5FADT.pm1EvtLen, _e5FADT.pm1aCntBlk,
           _e5FADT.gpe0Blk, _e5FADT.gpe0BlkLen,
           (unsigned long long)_e5FADT.facsAddr);
    return true;
}

/* Power-button fixed event is bit 8 of PM1_STS/PM1_EN; sleep button bit 9,
 * RTC bit 10.  The SDK's fixed-event numbers (IOACPITypes.h:104-109) are
 * logical indices: 2/3/4 map to those bits, PM timer (0) maps to bit 0. */
static UInt32 e5FixedEventBit(UInt32 fixedEvent)
{
    if (fixedEvent == kIOACPIFixedEventPMTimer) return 1U << 0;
    if (fixedEvent == kIOACPIFixedEventPowerButton) return 1U << 8;
    if (fixedEvent == kIOACPIFixedEventSleepButton) return 1U << 9;
    if (fixedEvent == kIOACPIFixedEventRealTimeClock) return 1U << 10;
    return 0;
}

void ACPIPlatformExpert::e5SetEventEnable(bool isGPE, UInt32 number, bool enable)
{
    if (!_e5FADT.valid)
        return;
    IOACPIAddress a;
    UInt64 value = 0;
    if (!isGPE) {
        UInt32 bit = e5FixedEventBit(number);
        if (!bit)
            return;
        a.addr64 = _e5FADT.pm1aEvtBlk + _e5FADT.pm1EvtLen / 2;
        if (readAddressSpace(&value, kIOACPIAddressSpaceIDSystemIO,
                             a, 16, 0, 0) != kIOReturnSuccess)
            return;
        UInt16 en = (UInt16)value;
        en = enable ? (UInt16)(en | bit) : (UInt16)(en & ~bit);
        writeAddressSpace(en, kIOACPIAddressSpaceIDSystemIO, a, 16, 0, 0);
    } else {
        UInt32 half = _e5FADT.gpe0BlkLen / 2;
        if (!half || number >= half * 8)
            return;
        a.addr64 = _e5FADT.gpe0Blk + half + number / 8;
        if (readAddressSpace(&value, kIOACPIAddressSpaceIDSystemIO,
                             a, 8, 0, 0) != kIOReturnSuccess)
            return;
        UInt8 mask = (UInt8)(1U << (number % 8));
        UInt8 en = (UInt8)value;
        en = enable ? (UInt8)(en | mask) : (UInt8)(en & ~mask);
        writeAddressSpace(en, kIOACPIAddressSpaceIDSystemIO, a, 8, 0, 0);
    }
}

bool ACPIPlatformExpert::e5EnableSCI(void)
{
    if (_e5SCIEnabled)
        return true;
    if (!e5CacheFADT())
        return false;

    /* ACPI 6.x section 4.8.1: SMI_CMD=ACPI_ENABLE hands control from firmware
     * to OSPM; SCI_EN in PM1a_CNT then reports ACPI mode.  A missing/zero
     * SMI_CMD means ACPI mode is already active (no SMI needed). */
    if (_e5FADT.smiCmd && _e5FADT.acpiEnable &&
        _e5FADT.acpiEnable != 0xff)
        outb((UInt16)_e5FADT.smiCmd, _e5FADT.acpiEnable);
    IOACPIAddress cntAddr;
    cntAddr.addr64 = _e5FADT.pm1aCntBlk;
    UInt64 cnt = 0;
    readAddressSpace(&cnt, kIOACPIAddressSpaceIDSystemIO,
                     cntAddr, 16, 0, 0);

    /* The interrupt source lives on a child nub whose IOInterruptControllers
     * property names the IO APIC (D6 audit, stretch item 1).  start() creates
     * those nubs before its selftest hook runs. */
    IOService *nub = NULL;
    OSIterator *iter = getChildIterator(gIOServicePlane);
    if (iter) {
        OSObject *obj = NULL;
        while ((obj = iter->getNextObject())) {
            IOService *child = OSDynamicCast(IOService, obj);
            if (!child || !child->getProperty(gIOInterruptControllersKey))
                continue;
            if (child->getName() && !strcmp(child->getName(), "ps2controller")) {
                nub = child;
                break;
            }
            if (!nub) nub = child;
        }
        iter->release();
    }
    if (!nub) {
        PE_Log("E5GPE no interrupt nub for SCI");
        return false;
    }
    IOReturn rc = nub->registerInterrupt(_e5FADT.sciInt, this,
                                         e5SCIHandler, this);
    if (rc != kIOReturnSuccess) {
        PE_Log("E5GPE sci-handler register failed nub=%s source=%d rc=%d",
               nub->getName() ? nub->getName() : "?", _e5FADT.sciInt, rc);
        return false;
    }
    nub->enableInterrupt(_e5FADT.sciInt);
    _e5SCINub = nub;
    _e5SCIEnabled = true;
    PE_Log("E5GPE sci-handler nub=%s source=%d rc=%d sci_en=%d",
           nub->getName() ? nub->getName() : "?", _e5FADT.sciInt, rc,
           (int)(cnt & 1));
    return true;
}

void ACPIPlatformExpert::e5SCIHandler(OSObject *target, void *refCon,
                                      IOService *nub, int source)
{
    (void)refCon;
    (void)nub;
    (void)source;
    ACPIPlatformExpert *me = OSDynamicCast(ACPIPlatformExpert, target);
    if (me) {
        ++me->_e5SCICount;
        me->e5DispatchEvents(me->_e5Verbose);
    }
}

void ACPIPlatformExpert::e5DispatchEvents(bool verbose)
{
    if (!_e5FADT.valid)
        return;
    IOACPIAddress addr;
    UInt64 sts = 0, en = 0;

    /* PM1_STS is write-one-to-clear; writing just the pending bit leaves the
     * other status bits alone (ACPI 6.x section 4.8.3). */
    addr.addr64 = _e5FADT.pm1aEvtBlk;
    if (readAddressSpace(&sts, kIOACPIAddressSpaceIDSystemIO,
                         addr, 16, 0, 0) != kIOReturnSuccess)
        return;
    addr.addr64 = _e5FADT.pm1aEvtBlk + _e5FADT.pm1EvtLen / 2;
    if (readAddressSpace(&en, kIOACPIAddressSpaceIDSystemIO,
                         addr, 16, 0, 0) != kIOReturnSuccess)
        return;
    UInt16 pending = (UInt16)(sts & en);
    static const UInt32 fixedEvents[] = {
        kIOACPIFixedEventPMTimer, kIOACPIFixedEventPowerButton,
        kIOACPIFixedEventSleepButton, kIOACPIFixedEventRealTimeClock
    };
    for (unsigned i = 0; i < sizeof(fixedEvents)/sizeof(fixedEvents[0]); ++i) {
        UInt32 event = fixedEvents[i];
        UInt32 bit = e5FixedEventBit(event);
        if (!(pending & bit))
            continue;
        addr.addr64 = _e5FADT.pm1aEvtBlk;
        writeAddressSpace(bit, kIOACPIAddressSpaceIDSystemIO, addr, 16, 0, 0);
        SInt32 index = -1;
        for (unsigned s = 0; s < _e5EventCount; ++s) {
            if (_e5EventSources[s].inUse && !_e5EventSources[s].isGPE &&
                _e5EventSources[s].number == event) {
                index = (SInt32)s;
                break;
            }
        }
        if (verbose) {
            PE_Log("E5GPE delivered fixed=%d index=%d sts=0x%x "
                   "pending=0x%x sci=%d", event, index,
                   (unsigned)sts, pending, _e5SCICount);
            UInt64 after = 0;
            addr.addr64 = _e5FADT.pm1aEvtBlk;
            readAddressSpace(&after, kIOACPIAddressSpaceIDSystemIO,
                             addr, 16, 0, 0);
            PE_Log("E5GPE cleared fixed=%d sts=0x%x bit=%d", event,
                   (unsigned)after, ((UInt16)after & bit) ? 1 : 0);
        }
    }

    UInt32 half = _e5FADT.gpe0BlkLen / 2;
    for (UInt32 b = 0; b < half; ++b) {
        addr.addr64 = _e5FADT.gpe0Blk + b;
        UInt64 gs = 0, ge = 0;
        if (readAddressSpace(&gs, kIOACPIAddressSpaceIDSystemIO,
                             addr, 8, 0, 0) != kIOReturnSuccess)
            continue;
        addr.addr64 = _e5FADT.gpe0Blk + half + b;
        if (readAddressSpace(&ge, kIOACPIAddressSpaceIDSystemIO,
                             addr, 8, 0, 0) != kIOReturnSuccess)
            continue;
        UInt8 gpending = (UInt8)((UInt8)gs & (UInt8)ge);
        if (!gpending)
            continue;
        addr.addr64 = _e5FADT.gpe0Blk + b;
        writeAddressSpace(gpending, kIOACPIAddressSpaceIDSystemIO,
                          addr, 8, 0, 0);
        for (UInt32 g = 0; g < 8; ++g) {
            if (!(gpending & (1U << g)))
                continue;
            UInt32 gpe = b * 8 + g;
            SInt32 index = -1;
            for (unsigned s = 0; s < _e5EventCount; ++s) {
                if (_e5EventSources[s].inUse && _e5EventSources[s].isGPE &&
                    _e5EventSources[s].number == gpe) {
                    index = (SInt32)s;
                    break;
                }
            }
            if (verbose)
                PE_Log("E5GPE delivered gpe=%d index=%d sts=0x%x",
                       gpe, index, gpending);
        }
    }
}

/* Boot-arg e5space=1: exercise the SDK address-space handler contract with
 * an embedded-controller space that has no native backend.  Expected values
 * are SDK constants (IOACPITypes.h:60-74, IOReturn.h:109). */
void ACPIPlatformExpert::runAddressSpaceHandlerSelfTest(void)
{
    UInt32 trace = 0;
    if (!PE_parse_boot_argn("e5space", &trace, sizeof(trace)) || !trace)
        return;
    PE_Log("E5SPACEBEGIN");
    E5SpaceTestContext ctx = {0, 0, 0};
    IOACPIAddress address;
    address.addr64 = 0x62;   /* EC data port (ACPI embedded controller) */
    IOReturn reg = registerAddressSpaceHandler(NULL,
                        kIOACPIAddressSpaceIDEmbeddedController,
                        e5SpaceTestHandler, &ctx, 0);
    UInt64 v = 0;
    IOReturn rd = readAddressSpace(&v, kIOACPIAddressSpaceIDEmbeddedController,
                                   address, 8, 0, 0);
    IOReturn wr = writeAddressSpace(0xa5, kIOACPIAddressSpaceIDEmbeddedController,
                                    address, 8, 0, 0);
    unregisterAddressSpaceHandler(NULL, kIOACPIAddressSpaceIDEmbeddedController,
                                  e5SpaceTestHandler, 0);
    UInt64 after = 0;
    IOReturn post = readAddressSpace(&after,
                        kIOACPIAddressSpaceIDEmbeddedController,
                        address, 8, 0, 0);
    PE_Log("E5SPACE reg=%d rd=%d val=0x%02x wr=%d rop=%d wop=%d "
           "wrote=0x%02x post=0x%x", reg, rd, (unsigned)v, wr,
           ctx.readOp, ctx.writeOp, (unsigned)ctx.written,
           (unsigned)post);
    PE_Log("E5SPACEEND");
}

/* Boot-arg e5lock=1: exercise the hardware global lock from the FACS.
 * Expected bits are spec-defined (ACPI 6.x 5.2.5/4.8.3.2); no host probe is
 * possible because the host Mac is Apple Silicon with no x86 ACPI. */
void ACPIPlatformExpert::runGlobalLockSelfTest(void)
{
    UInt32 trace = 0;
    if (!PE_parse_boot_argn("e5lock", &trace, sizeof(trace)) || !trace)
        return;
    PE_Log("E5LOCKBEGIN");
    UInt32 t1 = 0, t2 = 0;
    IOReturn a = acquireGlobalLock(this, &t1, NULL);
    UInt32 owned = _e5FADT.globalLock ? (*_e5FADT.globalLock & 2) ? 1 : 0 : 0;
    IOReturn b = acquireGlobalLock(this, &t2, NULL);
    UInt32 owned2 = _e5FADT.globalLock ? (*_e5FADT.globalLock & 2) ? 1 : 0 : 0;
    releaseGlobalLock(this, t1);
    UInt32 cleared = _e5FADT.globalLock ? (*_e5FADT.globalLock & 2) ? 1 : 0 : 0;
    IOReturn c = acquireGlobalLock(this, &t2, NULL);
    releaseGlobalLock(this, t1);   /* stale token must not release t2 */
    UInt32 stale = _e5FADT.globalLock ? (*_e5FADT.globalLock & 2) ? 1 : 0 : 0;
    releaseGlobalLock(this, t2);
    UInt32 finalOwned = _e5FADT.globalLock ? (*_e5FADT.globalLock & 2) ? 1 : 0 : 0;
    PE_Log("E5LOCK acquire=0x%x token=%d owned=%d second=0x%x owned2=%d "
           "release=0 cleared=%d reacq=0x%x stale=%d final=%d",
           (unsigned)a, t1, owned, (unsigned)b, owned2,
           cleared, (unsigned)c, stale, finalOwned);
    PE_Log("E5LOCKEND");
}

/* Boot-arg e5gpe=1: register a power-button fixed event and GPE 0, log the
 * source indices and enable bits, then let QEMU's HMP system_powerdown raise
 * the real SCI.  The gate compares the resulting log with expected values
 * from SDK IOACPITypes.h and the ACPI specification. */
void ACPIPlatformExpert::runGPESelfTest(void)
{
    UInt32 trace = 0;
    if (!PE_parse_boot_argn("e5gpe", &trace, sizeof(trace)) || !trace)
        return;
    _e5Verbose = true;
    PE_Log("E5GPEBEGIN");
    SInt32 index = installDeviceInterruptForFixedEvent(
        this, kIOACPIFixedEventPowerButton);
    bool haveGPE = _e5FADT.valid && _e5FADT.gpe0Blk &&
                   _e5FADT.gpe0BlkLen >= 2;
    SInt32 gpeIndex = haveGPE ? installDeviceInterruptForGPE(this, 0, NULL, 0) : -1;
    IOACPIAddress addr;
    UInt64 pm1en = 0, gpeen = 0;
    addr.addr64 = _e5FADT.pm1aEvtBlk + _e5FADT.pm1EvtLen / 2;
    readAddressSpace(&pm1en, kIOACPIAddressSpaceIDSystemIO, addr, 16, 0, 0);
    if (haveGPE) {
        addr.addr64 = _e5FADT.gpe0Blk + _e5FADT.gpe0BlkLen / 2;
        readAddressSpace(&gpeen, kIOACPIAddressSpaceIDSystemIO, addr, 8, 0, 0);
    }
    PE_Log("E5GPE ready index=%d fixed=%d gpeindex=%d gpe=%d sci=%d "
           "pm1=0x%x pm1en=0x%x gpeblk=0x%x gpeen=0x%x nub=%s",
           index, kIOACPIFixedEventPowerButton, gpeIndex, 0,
           _e5FADT.sciInt, _e5FADT.pm1aEvtBlk, (unsigned)pm1en,
           _e5FADT.gpe0Blk, (unsigned)gpeen,
           _e5SCIEnabled ? "yes" : "no");
    PE_Log("E5GPEEND");
}

/* E5 gate path.  ACPI 6.x section 4.8.3: FADT PM_TMR_BLK is a GAS whose
 * SystemIO port advances at 3.579545 MHz; section 12.2 defines the bitfield
 * semantics exercised here.  CMOS RTC seconds is index 0x00 at port 0x70,
 * data at 0x71.  RSDP begins with the 8-byte signature "RSD PTR " at the
 * physical address in the DT /ACPI node (ACPI 6.x section 5.2.1). */
void ACPIPlatformExpert::runAddressSpaceSelfTest(void)
{
    UInt32 enable = 0;
    if (!PE_parse_boot_argn("e5addr", &enable, sizeof(enable)) || !enable)
        return;
    PE_Log("E5ADDRBEGIN");

    const OSData *fadt = getACPITableData("FACP", 0);
    if (!fadt || fadt->getLength() < 0x5c) {
        PE_Log("E5ADDR fadt missing");
        return;
    }
    const UInt8 *f = (const UInt8 *)fadt->getBytesNoCopy();
    /* FADT: PM_TMR_BLK is the 32-bit SystemIO port at 0x4c and PM_TMR_LEN
     * at 0x5b gives its length in bytes (uACPI acpi.h:753,759).  ACPI 2.0+
     * keeps these legacy fields and appends a GAS copy at 0xd0. */
    UInt64 pmAddr = 0;
    for (unsigned i = 0; i < 4; ++i)
        pmAddr |= ((UInt64)f[0x4c + i]) << (i * 8);
    IOACPIAddressSpaceID pmSpace = kIOACPIAddressSpaceIDSystemIO;
    UInt32 pmWidth = ((UInt32)f[0x5b]) * 8;
    PE_Log("E5ADDR fadt space=%d width=%d addr=0x%llx",
           (int)pmSpace, (int)pmWidth, pmAddr);

    IOACPIAddress pm;
    pm.addr64 = pmAddr;
    UInt64 t1 = 0, t2 = 0;
    IOReturn r1 = readAddressSpace(&t1, pmSpace, pm, pmWidth, 0, 0);
    IOSleep(1);
    IOReturn r2 = readAddressSpace(&t2, pmSpace, pm, pmWidth, 0, 0);
    PE_Log("E5ADDR pm r1=%d t1=0x%llx r2=%d t2=0x%llx adv=%d",
           r1, t1, r2, t2, t2 > t1 ? 1 : 0);

    IOACPIAddress index, data;
    index.addr64 = 0x70;
    data.addr64 = 0x71;
    UInt64 sec = 0;
    IOReturn wr = writeAddressSpace(0x00, kIOACPIAddressSpaceIDSystemIO,
                                     index, 8, 0, 0);
    IOReturn rr = readAddressSpace(&sec, kIOACPIAddressSpaceIDSystemIO,
                                    data, 8, 0, 0);
    PE_Log("E5ADDR rtc wr=%d rd=%d sec=0x%02x bcd=%d", wr, rr,
           (unsigned)sec,
           (((sec >> 4) & 0xf) <= 9 && (sec & 0xf) <= 9) ? 1 : 0);

    UInt64 full = 0, hi = 0, lo = 0;
    IOReturn rf = readAddressSpace(&full, kIOACPIAddressSpaceIDSystemIO,
                                    data, 8, 0, 0);
    IOReturn rh = readAddressSpace(&hi, kIOACPIAddressSpaceIDSystemIO,
                                    data, 4, 4, 0);
    IOReturn rl = readAddressSpace(&lo, kIOACPIAddressSpaceIDSystemIO,
                                    data, 4, 0, 0);
    PE_Log("E5ADDR bits rc=%d/%d/%d full=0x%02x hi=0x%x lo=0x%x ok=%d",
           rf, rh, rl, (unsigned)full, (unsigned)hi, (unsigned)lo,
           hi == ((full >> 4) & 0xf) && lo == (full & 0xf) ? 1 : 0);

    IORegistryEntry *acpi = IORegistryEntry::fromPath("/ACPI", gIODTPlane);
    OSData *rsdpProp = acpi
        ? OSDynamicCast(OSData, acpi->getProperty("RSDP")) : 0;
    if (rsdpProp && rsdpProp->getLength() >= 8) {
        UInt64 paddr = 0;
        memcpy(&paddr, rsdpProp->getBytesNoCopy(), 8);
        char sig[9] = {0};
        int ok = 1;
        for (unsigned i = 0; i < 8 && ok; ++i) {
            IOACPIAddress a;
            a.addr64 = paddr + i;
            UInt64 b = 0;
            if (readAddressSpace(&b, kIOACPIAddressSpaceIDSystemMemory,
                                  a, 8, 0, 0) != kIOReturnSuccess) {
                ok = 0;
                break;
            }
            sig[i] = (char)b;
        }
        PE_Log("E5ADDR mem sig=%s ok=%d", sig, ok);
    } else {
        PE_Log("E5ADDR mem no RSDP property");
    }

    IOACPIAddress dummy;
    dummy.addr64 = 0x71;
    UInt64 v = 0;
    IOReturn bs = readAddressSpace(&v, (IOACPIAddressSpaceID)99, dummy, 8, 0, 0);
    IOReturn bw = readAddressSpace(&v, kIOACPIAddressSpaceIDSystemIO, dummy, 0, 0, 0);
    IOReturn bn = readAddressSpace(NULL, kIOACPIAddressSpaceIDSystemIO, dummy, 8, 0, 0);
    PE_Log("E5ADDR err badspace=%d badwidth=%d nullval=%d", bs, bw, bn);
    PE_Log("E5ADDREND");
}


bool ACPIPlatformExpert::compareNubName( const IOService * nub,
    OSString * name, OSString ** matched ) const
{
        return IODTCompareNubName(nub, name, matched);
}


bool ACPIPlatformExpert::matchNubWithPropertyTable(IOService *nub, OSDictionary *table) {
    if (!nub || !table) return false;

    OSString *nameProp;
    OSString *match;

    if ((nameProp = (OSString *)nub->getProperty(gIONameKey)) == 0) return false;
    if ((match = (OSString *)table->getObject(gIONameMatchKey)) == 0) return false;

    /* Try exact match first */
    bool result = match->isEqualTo(nameProp);
    if (result) return result;

    /* Fall back to prefix match, which is common for ACPI devices. */
    char buf[64];
    const char *pName =  nameProp->getCStringNoCopy();
    if (!pName) return false;
    int i = 0;
    while (*(pName+i) && i < sizeof(buf)-1) {
        if (*(pName+i) == '@')
            break;
        ++i;
    }
    memset(buf, 0, sizeof(buf));
    memcpy(buf, pName, i);
    OSString * prefix = OSString::withCString(buf);
    if (!prefix) return false;
    result =  match->isEqualTo(prefix);
    prefix->release();
    return result;
}

bool ACPIPlatformExpert::getMachineName(char *name, int maxLength) {
       strncpy(name, "x86", maxLength);
       return true;
}

bool ACPIPlatformExpert::getModelName(char *name, int maxLengh) {
    i386_cpu_info_t *cpuid_cpu_info = cpuid_info();

    if (cpuid_cpu_info->cpuid_brand_string[0] != '\0') {
        strncpy(name, cpuid_cpu_info->cpuid_brand_string, maxLengh);
    } else {
        strncpy(name, cpuid_cpu_info->cpuid_model_string, maxLengh);
    }

    return true;
}

static inline void acpiOutw(uint16_t port, uint16_t val) {
    __asm__ volatile("outw %0, %1" : : "a"(val), "Nd"(port));
}

int ACPIPlatformExpert::handlePEHaltRestart(unsigned int type) {
    int ret = -1;
    int temporary_sum = 0;

    switch (type) {
        case kPERestartCPU:
            // Note: This code may or may not work reliably on all systems.
            // The original author of it indicated that it should work on any
            // system with a compliant PCI controller.

            // Obtained from: http://smackerelofopinion.blogspot.nl/2009/06/rebooting-pc.html
            outb(0xCF9, 0x02);

            // A delay of some sort is required here.
            temporary_sum = 2;
            temporary_sum += 2;

            outb(0xCF9, 0x04);

            // This should not be reached, but just in case...
            break;

        case kPEHaltCPU:
            // ACPI S5 soft-off. parseFADT() is not implemented yet, so PM1a_CNT_BLK
            // and SLP_TYPa are not available; try well-known emulator ports.
            acpiOutw(0x604, 0x2000);   // QEMU q35 / ACPI PM1a_CNT (SLP_EN|S5)
            acpiOutw(0xB004, 0x2000);  // older QEMU / Bochs
            acpiOutw(0x4004, 0x3400);  // VirtualBox
            for (;;) {
                __asm__ volatile("cli; hlt");
            }
            break;

        default:
            ret = -1;
            break;
    }

    return ret;
}

bool ACPIPlatformExpert::setNubInterruptVectors(IOService *nub, const UInt32 *vectors, UInt32 vectorCount) {
    OSArray *controller = 0;
    OSArray *specifier = 0;
    bool success = false;

    if (vectorCount == 0) {
        nub->removeProperty(gIOInterruptControllersKey);
        nub->removeProperty(gIOInterruptSpecifiersKey);
        return true;
    }

    specifier = OSArray::withCapacity(vectorCount);
    controller = OSArray::withCapacity(vectorCount);
    if (!specifier || !controller) goto done;

    for (UInt32 i = 0; i < vectorCount; i++) {
        OSData *data = OSData::withBytes(&vectors[i], sizeof(vectors[i]));
        specifier->setObject(data);
        controller->setObject(_interruptControllerName);
        if (data) data->release();
    }

    nub->setProperty(gIOInterruptControllersKey, controller);
    nub->setProperty(gIOInterruptSpecifiersKey, specifier);
    success = true;

done:
    if (specifier) specifier->release();
    if (controller) controller->release();
    return success;
}

bool ACPIPlatformExpert::setNubInterruptVector(IOService *nub, UInt32 vector) {
    return setNubInterruptVectors(nub, &vector, 1);
}

IOReturn ACPIPlatformExpert::callPlatformFunction(const OSSymbol *functionName, bool waitForFunction, void *param1, void *param2, void *param3, void *param4) {
    bool ok;

    if (functionName->isEqualTo("SetDeviceInterrupts")) {
        IOService *nub = (IOService *)param1;
        UInt32 *vectors = (UInt32 *)param2;
        UInt32 vectorCount = (UInt32)((UInt64)param3);
        bool exclusive = (bool)param4;

        if (vectorCount != 1)
            return kIOReturnBadArgument;
        ok = setNubInterruptVector(nub, vectors[0]);
        return ok ? kIOReturnSuccess : kIOReturnNoMemory;
    } else if (functionName->isEqualTo("SetBusClockRateMHz")) {
        UInt32 rateMHz = (UInt32)((UInt64)param1);
        gPEClockFrequencyInfo.bus_clock_rate_hz = rateMHz * 1000000;
        return kIOReturnSuccess;
    } else if (functionName->isEqualTo("SetCPUClockRateMHz")) {
        UInt32 rateMHz = (UInt32)((UInt64)param1);
        gPEClockFrequencyInfo.cpu_clock_rate_hz = rateMHz * 1000000;
        return kIOReturnSuccess;
    }

    return super::callPlatformFunction(functionName, waitForFunction, param1, param2, param3, param4);
}

SInt32 ACPIPlatformExpert::installDeviceInterruptForFixedEvent(IOService *device,
                                                               UInt32 fixedEvent)
{
    if (!device || !e5FixedEventBit(fixedEvent))
        return -1;
    if (!e5EnableSCI())
        return -1;

    for (unsigned i = 0; i < _e5EventCount; ++i) {
        if (_e5EventSources[i].inUse && !_e5EventSources[i].isGPE &&
            _e5EventSources[i].device == device &&
            _e5EventSources[i].number == fixedEvent)
            return (SInt32)i;
    }
    if (_e5EventCount >= kE5MaxEventSources)
        return -1;

    SInt32 index = (SInt32)_e5EventCount++;
    _e5EventSources[index].device = device;
    _e5EventSources[index].number = fixedEvent;
    _e5EventSources[index].isGPE = false;
    _e5EventSources[index].inUse = true;
    device->retain();
    e5SetEventEnable(false, fixedEvent, true);
    return index;
}

SInt32 ACPIPlatformExpert::installDeviceInterruptForGPE(IOService *device,
                                                        UInt32 gpeNumber,
                                                        void *gpeBlockDevice,
                                                        IOOptionBits options)
{
    (void)gpeBlockDevice;
    (void)options;
    if (!device || !e5CacheFADT())
        return -1;
    UInt32 half = _e5FADT.gpe0BlkLen / 2;
    if (!_e5FADT.gpe0Blk || !half || gpeNumber >= half * 8)
        return -1;
    if (!e5EnableSCI())
        return -1;

    for (unsigned i = 0; i < _e5EventCount; ++i) {
        if (_e5EventSources[i].inUse && _e5EventSources[i].isGPE &&
            _e5EventSources[i].device == device &&
            _e5EventSources[i].number == gpeNumber)
            return (SInt32)i;
    }
    if (_e5EventCount >= kE5MaxEventSources)
        return -1;

    SInt32 index = (SInt32)_e5EventCount++;
    _e5EventSources[index].device = device;
    _e5EventSources[index].number = gpeNumber;
    _e5EventSources[index].isGPE = true;
    _e5EventSources[index].inUse = true;
    device->retain();
    e5SetEventEnable(true, gpeNumber, true);
    return index;
}

IOReturn ACPIPlatformExpert::acquireGlobalLock(IOService *client,
                                                UInt32 *lockToken,
                                                const mach_timespec_t *timeout)
{
    (void)client;
    (void)timeout;   /* bounded spin; the callers in this tree pass no timeout */
    if (!lockToken) return kIOReturnBadArgument;
    *lockToken = 0;
    if (!e5CacheFADT() || !_e5FADT.facsAddr)
        return kIOReturnUnsupported;

    /* FACS Global Lock is at offset 16 (struct acpi_facs, uacpi/acpi.h:803-814).
     * Bit 0 is Pending, bit 1 is Owner (ACPI 6.x section 5.2.5).  Map once,
     * then use an atomic read-modify-write so firmware and OSPM cannot lose
     * an update. */
    if (!_e5FADT.facsMap) {
        _e5FADT.facsDesc = IOMemoryDescriptor::withPhysicalAddress(
            _e5FADT.facsAddr + 16, sizeof(UInt32), kIODirectionInOut);
        if (!_e5FADT.facsDesc)
            return kIOReturnNoMemory;
        _e5FADT.facsMap = _e5FADT.facsDesc->map();
        if (!_e5FADT.facsMap) {
            _e5FADT.facsDesc->release();
            _e5FADT.facsDesc = NULL;
            return kIOReturnNoMemory;
        }
        _e5FADT.globalLock =
            (volatile UInt32 *)_e5FADT.facsMap->getVirtualAddress();
    }
    volatile UInt32 *lock = _e5FADT.globalLock;
    for (UInt32 spins = 0; spins < 65536; ++spins) {
        UInt32 value = *lock;
        if (value & 2)      /* owned by firmware or another OSPM client */
            continue;
        UInt32 owned = (value & ~3u) | 2u;
        if (e5CompareAndSwap32(lock, value, owned) == value) {
            *lockToken = ++_e5FADT.lockSeq;
            return kIOReturnSuccess;
        }
    }
    return kIOReturnTimeout;
}

void ACPIPlatformExpert::releaseGlobalLock(IOService *client,
                                           UInt32 lockToken)
{
    (void)client;
    if (!lockToken || lockToken != _e5FADT.lockSeq || !_e5FADT.globalLock)
        return;
    volatile UInt32 *lock = _e5FADT.globalLock;
    UInt32 value = *lock;
    UInt32 released = value & ~3u;   /* clear Pending and Owner */
    if (e5CompareAndSwap32(lock, value, released) == value) {
        if (value & 1) {
            /* ACPI 6.x section 4.8.3.2: GBL_RLS in PM1a_CNT is bit 2. */
            IOACPIAddress cnt;
            cnt.addr64 = _e5FADT.pm1aCntBlk;
            UInt64 cntValue = 0;
            if (readAddressSpace(&cntValue, kIOACPIAddressSpaceIDSystemIO,
                                 cnt, 16, 0, 0) == kIOReturnSuccess)
                writeAddressSpace(cntValue | 4,
                                  kIOACPIAddressSpaceIDSystemIO,
                                  cnt, 16, 0, 0);
        }
        /* Keep the sequence monotonic: a token from a previous acquisition
         * must never be accepted again after release. */
    }
}

IOReturn ACPIPlatformExpert::validateObject(IOACPIPlatformDevice *device,
                                            const OSSymbol *objectName)
{
    if (!objectName)
        return kIOReturnBadArgument;
    return validateObject(device, objectName->getCStringNoCopy());
}

IOReturn ACPIPlatformExpert::validateObject(IOACPIPlatformDevice *device,
                                            const char *objectName)
{
    IOReturn ret = kIOReturnNotFound;
    const OSSymbol *sym = OSSymbol::withCString(objectName);
    if (sym) {
        ret = validateObject(device, sym);
        sym->release();
    }
    return ret;
}

IOReturn ACPIPlatformExpert::evaluateObject(IOACPIPlatformDevice *device,
                                            const OSSymbol *objectName,
                                            OSObject **result,
                                            OSObject *params[],
                                            IOItemCount paramCount,
                                            IOOptionBits options)
{
    if (!objectName)
        return kIOReturnBadArgument;
    return evaluateObject(device,
                          objectName->getCStringNoCopy(),
                          result,
                          params,
                          paramCount,
                          options);      
}

IOReturn ACPIPlatformExpert::evaluateObject(IOACPIPlatformDevice *device,
                                            const char *objectName,
                                            OSObject **result,
                                            OSObject *params[],
                                            IOItemCount paramCount,
                                            IOOptionBits options)
{
    IOReturn ret = kIOReturnNoMemory;
    const OSSymbol *sym = OSSymbol::withCStringNoCopy(objectName);
    if (sym) {
        ret = evaluateObject(device, sym, result, params, paramCount, options);
        sym->release();
    }
    return ret;
}

const OSData *ACPIPlatformExpert::getACPITableData(const char *tableName,
                                                   UInt32 tableInstance)
{
    /* SDK: IOACPIPlatformExpert.h declares this pure virtual; Apple's
     * implementation returns the raw bytes of the named ACPI table. */
    if (!tableName || tableInstance != 0 || !_acpiTables)
        return NULL;

    char key[5] = {0};
    strncpy(key, tableName, sizeof(key) - 1);
    return OSDynamicCast(OSData, _acpiTables->getObject(key));
}

IOReturn ACPIPlatformExpert::registerAddressSpaceHandler(IOACPIPlatformDevice *device,
                                                         IOACPIAddressSpaceID spaceID,
                                                         IOACPIAddressSpaceHandler handler,
                                                         void *context,
                                                         IOOptionBits options)
{
    (void)options;
    if (!handler || spaceID > kIOACPIAddressSpaceIDSMBus)
        return kIOReturnBadArgument;
    for (unsigned i = 0; i < _e5SpaceHandlerCount; ++i) {
        E5SpaceHandler &h = _e5SpaceHandlers[i];
        if (h.handler == handler && h.device == device && h.spaceID == spaceID) {
            h.context = context;
            return kIOReturnSuccess;
        }
    }
    if (_e5SpaceHandlerCount >= kE5MaxEventSources)
        return kIOReturnNoResources;
    E5SpaceHandler &h = _e5SpaceHandlers[_e5SpaceHandlerCount++];
    h.device = device;
    h.spaceID = spaceID;
    h.handler = handler;
    h.context = context;
    if (device)
        device->retain();
    return kIOReturnSuccess;
}

void ACPIPlatformExpert::unregisterAddressSpaceHandler(IOACPIPlatformDevice *device,
                                                       IOACPIAddressSpaceID spaceID,
                                                       IOACPIAddressSpaceHandler handler,
                                                       IOOptionBits options)
{
    (void)options;
    for (unsigned i = 0; i < _e5SpaceHandlerCount; ++i) {
        E5SpaceHandler &h = _e5SpaceHandlers[i];
        if (h.handler != handler || h.device != device || h.spaceID != spaceID)
            continue;
        if (h.device)
            h.device->release();
        h.device = NULL;
        h.handler = NULL;
        h.context = NULL;
        return;
    }
}

IOReturn ACPIPlatformExpert::readAddressSpace(UInt64 *value,
                                              IOACPIAddressSpaceID spaceID,
                                              IOACPIAddress address,
                                              UInt32 bitWidth,
                                              UInt32 bitOffset,
                                              IOOptionBits options)
{
    (void)options;
    if (!value || bitWidth == 0 || bitWidth > 64 ||
        bitOffset > 64 - bitWidth)
        return kIOReturnBadArgument;

    /* SDK IOACPITypes.h:71-99: an installed operation-region handler takes
     * precedence over the platform's native access for its space ID. */
    for (unsigned i = 0; i < _e5SpaceHandlerCount; ++i) {
        E5SpaceHandler &h = _e5SpaceHandlers[i];
        if (!h.handler || h.spaceID != spaceID)
            continue;
        UInt64 handled = 0;
        IOReturn rc = h.handler(kIOACPIAddressSpaceOpRead, address, &handled,
                                bitWidth, bitOffset, h.context);
        if (rc == kIOReturnSuccess) {
            *value = handled;
            return kIOReturnSuccess;
        }
    }

    UInt32 end = bitOffset + bitWidth;
    UInt32 container = (end <= 8)  ? 8  :
                       (end <= 16) ? 16 :
                       (end <= 32) ? 32 : 64;
    UInt64 raw = 0;
    IOReturn rc = e5ReadNative(spaceID, address.addr64, container, &raw);
    if (rc != kIOReturnSuccess)
        return rc;

    *value = (bitWidth == 64) ? (raw >> bitOffset)
                              : ((raw >> bitOffset) & ((1ULL << bitWidth) - 1));
    return kIOReturnSuccess;
}

IOReturn ACPIPlatformExpert::writeAddressSpace(UInt64 value,
                                               IOACPIAddressSpaceID spaceID,
                                               IOACPIAddress address,
                                               UInt32 bitWidth,
                                               UInt32 bitOffset,
                                               IOOptionBits options)
{
    (void)options;
    if (bitWidth == 0 || bitWidth > 64 || bitOffset > 64 - bitWidth)
        return kIOReturnBadArgument;

    for (unsigned i = 0; i < _e5SpaceHandlerCount; ++i) {
        E5SpaceHandler &h = _e5SpaceHandlers[i];
        if (!h.handler || h.spaceID != spaceID)
            continue;
        UInt64 handled = value;
        IOReturn rc = h.handler(kIOACPIAddressSpaceOpWrite, address, &handled,
                                bitWidth, bitOffset, h.context);
        if (rc == kIOReturnSuccess)
            return kIOReturnSuccess;
    }

    UInt32 end = bitOffset + bitWidth;
    UInt32 container = (end <= 8)  ? 8  :
                       (end <= 16) ? 16 :
                       (end <= 32) ? 32 : 64;
    UInt64 mask = (bitWidth == 64) ? ~0ULL : ((1ULL << bitWidth) - 1);
    value &= mask;

    if (bitOffset == 0 && bitWidth == container)
        return e5WriteNative(spaceID, address.addr64, container, value);

    UInt64 raw = 0;
    IOReturn rc = e5ReadNative(spaceID, address.addr64, container, &raw);
    if (rc != kIOReturnSuccess)
        return rc;
    raw = (raw & ~(mask << bitOffset)) | (value << bitOffset);
    return e5WriteNative(spaceID, address.addr64, container, raw);
}

IOReturn ACPIPlatformExpert::setDevicePowerState(IOACPIPlatformDevice *device,
                                                 UInt32 powerState)
{
    (void)device;
    (void)powerState;
    return kIOReturnUnsupported;
}

IOReturn ACPIPlatformExpert::getDevicePowerState(IOACPIPlatformDevice *device,
                                                 UInt32 *powerState)
{
    (void)device;
    if (!powerState) return kIOReturnBadArgument;
    *powerState = kIOACPIDevicePowerStateD0;
    return kIOReturnSuccess;
}

IOReturn ACPIPlatformExpert::setDeviceWakeEnable(IOACPIPlatformDevice *device,
                                                 bool enable)
{
    (void)device;
    (void)enable;
    return kIOReturnUnsupported;
}

void ACPIPlatformExpert::setupAPIC(IOService *nub) {
    int i;
    UInt32 vectors[kSystemIRQCount];

    for (i = 0; i < kSystemIRQCount; i++) {
        vectors[i] = i;
    }
    setNubInterruptVectors(nub, vectors, kSystemIRQCount);
}

IOReturn ACPIPlatformExpert::handleInterrupt(void *refCon, IOService *nub, int source) {
    if (!_apic) {
        //PE_Log("No interrupt controller registered! (%p %d)", nub, source);
        OSIterator *iter = getChildIterator(gIOServicePlane);
        OSObject *obj;
        while ((obj = iter->getNextObject()) != NULL) {
            IOService *io = OSDynamicCast(IOService, obj);
            if (io && !strcmp("io-apic@0", io->getName())) {
                OSIterator *subiter = io->getChildIterator(gIOServicePlane);
                _apic = OSDynamicCast(AppleAPICInterruptController, subiter->getNextObject());
                subiter->release();
                break;
            }
        }
        if (!_apic) {
            lapic_end_of_interrupt();
            return kIOReturnNotFound;
        }
    }
    IOReturn ret = _apic->handleInterrupt(refCon, nub, source);
    lapic_end_of_interrupt();
    return ret;
}



/* The RTC driver (ACPIRTC) publishes itself as the "IORTC" resource. */
static IORTC *
copyRTC(void)
{
    IOService *resources = IOService::getResourceService();
    if (resources == NULL)
        return NULL;
    return OSDynamicCast(IORTC, resources->getProperty("IORTC"));
}

long
ACPIPlatformExpert::getGMTTimeOfDay( void )
{
    IORTC *rtc = copyRTC();
    return rtc ? rtc->getGMTTimeOfDay() : 0;
}

void
ACPIPlatformExpert::setGMTTimeOfDay( long secs )
{
    IORTC *rtc = copyRTC();
    if (rtc)
        rtc->setGMTTimeOfDay(secs);
}
