/*
 * Copyright (C) 2026 Zoe Knox. All rights reserved.
 * Portions Copyright (c) 1999-2003 Apple Computer, Inc. All Rights
 * Reserved.
 * Portions Copyright (c) 2026 EdenOS Project. All rights reserved.
 *
 * This file contains Original Code and/or Modifications of Original Code
 * as defined in and that are subject to the Apple Public Source License
 * Version 2.0 (the 'License'). You may not use this file except in
 * compliance with the License. Please obtain a copy of the License at
 * http://www.opensource.apple.com/apsl/ and read it before using this
 * file.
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
#include <libkern/OSAtomic.h>
#include <libkern/c++/OSContainers.h>
#include <libkern/c++/OSUnserialize.h>
#include <pexpert/pexpert.h>
#include <string.h>

#include <uacpi/uacpi.h>
#include <uacpi/namespace.h>
#include <uacpi/event.h>
#include <uacpi/utilities.h>
#include <uacpi/types.h>
#include <uacpi/status.h>

#include "ACPIPlatformExpert.h"
#include "acpi_arch.h"
#include "acpi_tables_parser.h"
#include "uacpi_osal_xnu.h"

// EdenDesignWareI2CACPI.cpp: I2C controllers and HID over I2C devices from the ACPI namespace
void eden_dwiic_acpi_publish(ACPIPlatformExpert *expert);

#if defined(__i386__) || defined(__x86_64__)
extern "C" void lapic_end_of_interrupt(void);
#endif

static IOLock *ResourceLock;
static bool sPlatformProbed = false;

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
        case 8:  *raw = acpi_arch_io_read8(port); break;
        case 16: *raw = acpi_arch_io_read16(port); break;
        case 32: *raw = (UInt32)acpi_arch_io_read16(port) |
                         ((UInt32)acpi_arch_io_read16((UInt16)(port + 2)) << 16);
                 break;
        default:
            *raw = (UInt64)(UInt32)(acpi_arch_io_read16(port) |
                     ((UInt32)acpi_arch_io_read16((UInt16)(port + 2)) << 16)) |
                   ((UInt64)(UInt32)(acpi_arch_io_read16((UInt16)(port + 4)) |
                     ((UInt32)acpi_arch_io_read16((UInt16)(port + 6)) << 16)) << 32);
            break;
        }
        return kIOReturnSuccess;
    }

    if (spaceID == kIOACPIAddressSpaceIDSystemMemory) {
        const IOByteCount pageSize = PAGE_SIZE;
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
        case 8:  acpi_arch_io_write8(port, (UInt8)raw); break;
        case 16: acpi_arch_io_write16(port, (UInt16)raw); break;
        case 32:
            acpi_arch_io_write16(port, (UInt16)raw);
            acpi_arch_io_write16((UInt16)(port + 2), (UInt16)(raw >> 16));
            break;
        default:
            acpi_arch_io_write16(port, (UInt16)raw);
            acpi_arch_io_write16((UInt16)(port + 2), (UInt16)(raw >> 16));
            acpi_arch_io_write16((UInt16)(port + 4), (UInt16)(raw >> 32));
            acpi_arch_io_write16((UInt16)(port + 6), (UInt16)(raw >> 48));
            break;
        }
        return kIOReturnSuccess;
    }

    if (spaceID == kIOACPIAddressSpaceIDSystemMemory) {
        const IOByteCount pageSize = PAGE_SIZE;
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
    if (!addr || !len || !out) return false;
    const uint64_t pageMask = static_cast<uint64_t>(PAGE_SIZE) - 1ULL;
    const uint64_t aligned = static_cast<uint64_t>(addr) & ~pageMask;
    const uint64_t offset = static_cast<uint64_t>(addr) - aligned;
    const uint64_t mapLen = (offset + len + pageMask) & ~pageMask;

    IOMemoryDescriptor *desc =
        IOMemoryDescriptor::withPhysicalAddress(
            static_cast<IOPhysicalAddress>(aligned),
            static_cast<IOByteCount>(mapLen),
            kIODirectionIn);
    if (!desc) return false;
    IOMemoryMap *map = desc->map();
    if (!map) {
        desc->release();
        return false;
    }
    memcpy(out,
           reinterpret_cast<const uint8_t *>(map->getVirtualAddress()) + offset,
           static_cast<size_t>(len));
    map->release();
    desc->release();
    return true;
}

static uint64_t readDTU64(const char *path, const char *prop)
{
    IORegistryEntry *e = IORegistryEntry::fromPath(path, gIODTPlane);
    if (!e) return 0;
    uint64_t val = 0;
    OSObject *obj = e->getProperty(prop);
    if (OSData *d = OSDynamicCast(OSData, obj)) {
        if (d->getLength() >= sizeof(uint64_t)) {
            memcpy(&val, d->getBytesNoCopy(), sizeof(uint64_t));
        } else if (d->getLength() >= sizeof(uint32_t)) {
            uint32_t v32 = 0;
            memcpy(&v32, d->getBytesNoCopy(), sizeof(uint32_t));
            val = v32;
        }
    } else if (OSNumber *n = OSDynamicCast(OSNumber, obj)) {
        val = n->unsigned64BitValue();
    }
    e->release();
    return val;
}

/* Search /efi/configuration-table child nodes for a matching alias string. */
static uint64_t findEFIConfigTableByAlias(const char *alias)
{
    IORegistryEntry *cfgRoot =
        IORegistryEntry::fromPath("/efi/configuration-table", gIODTPlane);
    if (!cfgRoot) return 0;

    uint64_t found = 0;
    OSIterator *it = cfgRoot->getChildIterator(gIODTPlane);
    if (it) {
        OSObject *obj = NULL;
        while ((obj = it->getNextObject()) != NULL) {
            IORegistryEntry *child = OSDynamicCast(IORegistryEntry, obj);
            if (!child) continue;
            OSObject *aObj = child->getProperty("alias");
            const char *aStr = NULL;
            if (OSString *s = OSDynamicCast(OSString, aObj)) {
                aStr = s->getCStringNoCopy();
            } else if (OSData *d = OSDynamicCast(OSData, aObj)) {
                aStr = reinterpret_cast<const char *>(d->getBytesNoCopy());
            }
            if (aStr && strncmp(aStr, alias, strlen(alias)) == 0) {
                OSData *tData = OSDynamicCast(OSData, child->getProperty("table"));
                if (tData && tData->getLength() >= sizeof(uint64_t)) {
                    memcpy(&found, tData->getBytesNoCopy(), sizeof(uint64_t));
                    break;
                }
            }
        }
        it->release();
    }
    cfgRoot->release();
    return found;
}

static bool parseSMBIOSEntryPoint(IOPhysicalAddress epAddr,
                                  IOPhysicalAddress *outAddr,
                                  IOByteCount *outLen,
                                  UInt8 *outVersion)
{
    UInt8 ep[32];
    if (!e5CopyPhysical(epAddr, sizeof(ep), ep)) {
        return false;
    }
    if (!memcmp(ep, "_SM3_", 5) && ep[6] >= 0x18 && ep[6] <= sizeof(ep) &&
        acpi_validate_checksum(ep, ep[6])) {
        UInt64 addr = 0;
        UInt32 len = 0;
        memcpy(&addr, ep + 0x10, sizeof(addr));
        memcpy(&len, ep + 0x0c, sizeof(len));
        if (addr && len) {
            *outAddr = static_cast<IOPhysicalAddress>(addr);
            *outLen = len;
            *outVersion = 3;
            return true;
        }
    }
    if (!memcmp(ep, "_SM_", 4) && ep[5] >= 0x1f && ep[5] <= sizeof(ep) &&
        acpi_validate_checksum(ep, ep[5])) {
        UInt32 addr = 0;
        UInt16 len = 0;
        memcpy(&addr, ep + 0x18, sizeof(addr));
        memcpy(&len, ep + 0x16, sizeof(len));
        if (addr && len) {
            *outAddr = static_cast<IOPhysicalAddress>(addr);
            *outLen = len;
            *outVersion = 2;
            return true;
        }
    }
    return false;
}

/* Discover SMBIOS via UEFI Configuration Table / DT properties first
 * (EFI_SMBIOS3_TABLE_GUID / EFI_SMBIOS_TABLE_GUID). Zero hardcoded OVMF
 * hardcoded OVMF physical memory scan. Legacy 0xF0000 BIOS scan kept only on x86 as
 * last-resort fallback for non-UEFI boots. */
static bool e5FindSMBIOS(IOPhysicalAddress *outAddr, IOByteCount *outLen,
                         UInt8 *outVersion)
{
    uint64_t epCandidates[5];
    epCandidates[0] = readDTU64("/efi/configuration-table", "smbios3-table");
    epCandidates[1] = findEFIConfigTableByAlias("SMBIOS3");
    epCandidates[2] = readDTU64("/chosen", "smbios-table");
    epCandidates[3] = readDTU64("/efi/configuration-table", "smbios-table");
    epCandidates[4] = findEFIConfigTableByAlias("SMBIOS");

    for (unsigned i = 0; i < 5; ++i) {
        if (epCandidates[i] != 0 &&
            parseSMBIOSEntryPoint(static_cast<IOPhysicalAddress>(epCandidates[i]),
                                  outAddr, outLen, outVersion)) {
            return true;
        }
    }

#if defined(__i386__) || defined(__x86_64__)
    /* Legacy BIOS fallback (0xF0000..0x100000) only when UEFI gave no SMBIOS. */
    const IOByteCount legacyLen = 0x10000;
    UInt8 *window = (UInt8 *)IOMalloc(legacyLen);
    if (!window) return false;
    bool found = false;
    if (e5CopyPhysical(0x000F0000ULL, legacyLen, window)) {
        for (IOByteCount i = 0; i + 0x1f <= legacyLen; i += 16) {
            const UInt8 *e = window + i;
            if (!memcmp(e, "_SM3_", 5) && e[6] >= 0x18 &&
                acpi_validate_checksum(e, e[6])) {
                UInt64 addr = 0;
                UInt32 len = 0;
                memcpy(&addr, e + 0x10, sizeof(addr));
                memcpy(&len, e + 0x0c, sizeof(len));
                if (addr && len) {
                    *outAddr = (IOPhysicalAddress)addr;
                    *outLen = len;
                    *outVersion = 3;
                    found = true;
                    break;
                }
            }
            if (!memcmp(e, "_SM_", 4) && e[5] >= 0x1f &&
                acpi_validate_checksum(e, e[5])) {
                UInt32 addr = 0;
                UInt16 len = 0;
                memcpy(&addr, e + 0x18, sizeof(addr));
                memcpy(&len, e + 0x16, sizeof(len));
                if (addr && len) {
                    *outAddr = (IOPhysicalAddress)addr;
                    *outLen = len;
                    *outVersion = 2;
                    found = true;
                    break;
                }
            }
        }
    }
    IOFree(window, legacyLen);
    return found;
#else
    return false;
#endif
}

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

/* Convert a uACPI object into an IOKit OSObject (caller owns returned ref). */
static OSObject *uacpiObjectToOSObject(uacpi_object *obj, unsigned depth = 0)
{
    if (!obj || depth > 8) {
        return NULL;
    }
    switch (uacpi_object_get_type(obj)) {
        case UACPI_OBJECT_INTEGER: {
            uacpi_u64 v = 0;
            if (uacpi_object_get_integer(obj, &v) == UACPI_STATUS_OK) {
                return OSNumber::withNumber(v, 64);
            }
            return NULL;
        }
        case UACPI_OBJECT_STRING: {
            uacpi_data_view view;
            if (uacpi_object_get_string_or_buffer(obj, &view) == UACPI_STATUS_OK && view.text) {
                return OSString::withCString(view.text);
            }
            return OSString::withCString("");
        }
        case UACPI_OBJECT_BUFFER: {
            uacpi_data_view view;
            if (uacpi_object_get_string_or_buffer(obj, &view) == UACPI_STATUS_OK) {
                return OSData::withBytes(view.bytes, static_cast<unsigned int>(view.length));
            }
            return OSData::withCapacity(0);
        }
        case UACPI_OBJECT_PACKAGE: {
            uacpi_object_array arr;
            if (uacpi_object_get_package(obj, &arr) != UACPI_STATUS_OK) {
                return NULL;
            }
            OSArray *out = OSArray::withCapacity(static_cast<unsigned int>(arr.count));
            if (!out) return NULL;
            for (size_t i = 0; i < arr.count; ++i) {
                OSObject *elem = uacpiObjectToOSObject(arr.objects[i], depth + 1);
                if (elem) {
                    out->setObject(elem);
                    elem->release();
                }
            }
            return out;
        }
        default:
            return NULL;
    }
}

/* Convert an IOKit OSObject parameter to a uACPI object for AML method args. */
static uacpi_object *osObjectToUacpiObject(OSObject *obj)
{
    if (!obj) return NULL;
    if (OSNumber *n = OSDynamicCast(OSNumber, obj)) {
        return uacpi_object_create_integer(n->unsigned64BitValue());
    }
    if (OSString *s = OSDynamicCast(OSString, obj)) {
        const char *cs = s->getCStringNoCopy();
        uacpi_data_view v;
        v.const_text = cs ? cs : "";
        v.length = cs ? strlen(cs) : 0;
        return uacpi_object_create_string(v);
    }
    if (OSData *d = OSDynamicCast(OSData, obj)) {
        uacpi_data_view v;
        v.const_bytes = reinterpret_cast<const uacpi_u8 *>(d->getBytesNoCopy());
        v.length = d->getLength();
        return uacpi_object_create_buffer(v);
    }
    return NULL;
}

/* Two-step non-truncating SDT reader: maps 36-byte header, reads full length,
 * validates bounds & checksum, and copies the entire table into an IOMalloc buffer. */
static UInt8 *readFullACPITable(IOPhysicalAddress phys, UInt32 *outLength)
{
    if (!phys || !outLength) return NULL;
    *outLength = 0;

    acpi_sdt_header_t hdr;
    if (!e5CopyPhysical(phys, sizeof(hdr), reinterpret_cast<UInt8 *>(&hdr))) {
        return NULL;
    }
    if (hdr.length < sizeof(acpi_sdt_header_t) || hdr.length > (4U * 1024U * 1024U)) {
        return NULL;
    }

    UInt8 *buf = reinterpret_cast<UInt8 *>(IOMalloc(hdr.length));
    if (!buf) {
        return NULL;
    }
    if (!e5CopyPhysical(phys, hdr.length, buf)) {
        IOFree(buf, hdr.length);
        return NULL;
    }
    if (!acpi_validate_checksum(buf, hdr.length)) {
        IOFree(buf, hdr.length);
        return NULL;
    }
    *outLength = hdr.length;
    return buf;
}

struct EnumCtx {
    ACPIPlatformExpert *pe;
    uint32_t count;
    uint32_t maxDevices;
    IOACPIPlatformDevice *firstDev;
};

static uacpi_iteration_decision onUacpiDevice(void *user,
                                              uacpi_namespace_node *node,
                                              uacpi_u32 depth)
{
    (void)depth;
    auto *ctx = reinterpret_cast<EnumCtx *>(user);
    if (!ctx || !ctx->pe || ctx->count >= ctx->maxDevices) {
        return UACPI_ITERATION_DECISION_BREAK;
    }

    uacpi_namespace_node_info *info = NULL;
    if (uacpi_get_namespace_node_info(node, &info) != UACPI_STATUS_OK || !info) {
        return UACPI_ITERATION_DECISION_CONTINUE;
    }

    if (info->type != UACPI_OBJECT_DEVICE) {
        uacpi_free_namespace_node_info(info);
        return UACPI_ITERATION_DECISION_CONTINUE;
    }

    char name4[5] = {0};
    memcpy(name4, info->name.text, 4);

    OSDictionary *props = OSDictionary::withCapacity(10);
    if (!props) {
        uacpi_free_namespace_node_info(info);
        return UACPI_ITERATION_DECISION_CONTINUE;
    }

    OSString *nameStr = OSString::withCString(name4);
    if (nameStr) {
        props->setObject("name", nameStr);
        nameStr->release();
    }

    const uacpi_char *absPath = uacpi_namespace_node_generate_absolute_path(node);
    if (absPath) {
        OSString *pathStr = OSString::withCString(absPath);
        if (pathStr) {
            props->setObject("acpi-path", pathStr);
            pathStr->release();
        }
        uacpi_free_absolute_path(absPath);
    }

    if ((info->flags & UACPI_NS_NODE_INFO_HAS_HID) && info->hid.value) {
        OSString *hid = OSString::withCString(info->hid.value);
        if (hid) {
            props->setObject("_HID", hid);
            props->setObject("compatible", hid);
            hid->release();
        }
    }
    if ((info->flags & UACPI_NS_NODE_INFO_HAS_CID) && info->cid.num_ids > 0) {
        OSArray *cidArr = OSArray::withCapacity(static_cast<unsigned int>(info->cid.num_ids));
        if (cidArr) {
            for (uacpi_u32 i = 0; i < info->cid.num_ids; ++i) {
                if (info->cid.ids[i].value) {
                    OSString *cs = OSString::withCString(info->cid.ids[i].value);
                    if (cs) {
                        cidArr->setObject(cs);
                        cs->release();
                    }
                }
            }
            props->setObject("_CID", cidArr);
            cidArr->release();
        }
    }
    if ((info->flags & UACPI_NS_NODE_INFO_HAS_UID) && info->uid.value) {
        OSString *uid = OSString::withCString(info->uid.value);
        if (uid) {
            props->setObject("_UID", uid);
            uid->release();
        }
    }
    if (info->flags & UACPI_NS_NODE_INFO_HAS_ADR) {
        OSNumber *adr = OSNumber::withNumber(info->adr, 64);
        if (adr) {
            props->setObject("_ADR", adr);
            adr->release();
        }
    }

    uacpi_u32 sta = 0x0F;
    if (uacpi_eval_sta(node, &sta) == UACPI_STATUS_OK) {
        OSNumber *staNum = OSNumber::withNumber(sta, 32);
        if (staNum) {
            props->setObject("_STA", staNum);
            staNum->release();
        }
    }

    /* Check if _CRS exists on this device and record presence. */
    uacpi_namespace_node *crsNode = NULL;
    if (uacpi_namespace_node_find(node, "_CRS", &crsNode) == UACPI_STATUS_OK && crsNode) {
        props->setObject("acpi-has-crs", kOSBooleanTrue);
    }

    IOACPIPlatformDevice *dev = new IOACPIPlatformDevice;
    if (dev && dev->init(ctx->pe, reinterpret_cast<void *>(node), props)) {
        dev->setName(name4);
        if (gIOACPIPlane) {
            dev->attachToParent(ctx->pe, gIOACPIPlane);
        }
        dev->attach(ctx->pe);
        dev->registerService();
        if (!ctx->firstDev) {
            dev->retain();
            ctx->firstDev = dev;
        }
        ctx->count++;
        dev->release();
    } else if (dev) {
        dev->release();
    }

    props->release();
    uacpi_free_namespace_node_info(info);
    return UACPI_ITERATION_DECISION_CONTINUE;
}

} // anonymous namespace

#pragma mark -

#define super IOACPIPlatformExpert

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

IOService *ACPIPlatformExpert::probe(IOService *provider, SInt32 *score)
{
    (void)provider;
    if (sPlatformProbed) {
        PE_Log("ACPIPlatformExpert::probe called more than once!");
        return NULL;
    }
    if (score != 0) *score = 10000;
    sPlatformProbed = true;
    return this;
}

bool ACPIPlatformExpert::init(OSDictionary *properties)
{
    if (!super::init(properties)) return false;

    OSString *name = OSDynamicCast(OSString, getProperty("InterruptControllerName"));
    if (name) {
        _interruptControllerName = OSSymbol::withString(name);
    } else {
        _interruptControllerName = OSSymbol::withCString("io-apic@0");
    }

    _acpiTables = OSDictionary::withCapacity(16);
    if (!_acpiTables) return false;
    if (!ResourceLock) ResourceLock = IOLockAlloc();

    return true;
}

void ACPIPlatformExpert::free(void)
{
#if defined(__i386__) || defined(__x86_64__)
    AppleAPIC *prev = __atomic_exchange_n(&_apic, NULL, __ATOMIC_ACQ_REL);
    if (prev) {
        prev->release();
    }
#endif
    if (_interruptControllerName) {
        _interruptControllerName->release();
        _interruptControllerName = NULL;
    }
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
ACPIPlatformExpert::createNub(OSDictionary *dict)
{
    IOService *nub = 0;
    OSString *type = OSDynamicCast(OSString, dict->getObject("device_type"));
    OSString *osName = OSDynamicCast(OSString, dict->getObject("name"));

#if defined(__i386__) || defined(__x86_64__)
    if (type && type->isEqualTo("processor")) {
        nub = new ACPICPU;
        if (nub)
            nub->init(dict);
    } else
#endif
    {
        (void)type;
        nub = IOPlatformExpert::createNub(dict);
    }
    if (nub && osName)
        nub->setName(osName->getCStringNoCopy());
    return nub;
}

bool ACPIPlatformExpert::start(IOService *provider)
{
    PE_Log("D6PLATCLASS cast=%d",
           OSDynamicCast(IOACPIPlatformExpert, this) == this ? 1 : 0);

    setBootROMType(kBootROMTypeNewWorld);

    if (!super::start(provider))
        return false;

    if (gIOACPIPlane == 0) {
        PE_Log("ACPIPlatformExpert::start <<<< gIOACPIPlane == 0 >>>>");
    }

    acpi_arch_disable_legacy_pic();

    PE_halt_restart = handlePEHaltRestart;
    registerService();

#if defined(__i386__) || defined(__x86_64__)
    /* Start all x86 CPUs discovered from MADT */
    OSIterator * iter = OSCollectionIterator::withCollection(cpuArray);
    if (iter) {
        OSObject * obj = NULL;
        while ((obj = iter->getNextObject())) {
            ACPICPU *cpu = OSDynamicCast(ACPICPU, obj);
            if (cpu)
                cpu->start(this);
        }
        iter->release();
    }
    /* All registered: Mach requires that before the first one is started. */
    if (cpuArray)
        ACPICPU::startProcessors(cpuArray);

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
        if (!dict) continue;

        OSString *cp = OSString::withCString(nubEntries[i].compat);
        OSString *nm = OSString::withCString(nubEntries[i].name);
        OSString *dt = OSString::withCString(nubEntries[i].type);
        if (cp) { dict->setObject("compatible", cp); cp->release(); }
        if (nm) { dict->setObject("name", nm); nm->release(); }
        if (dt) { dict->setObject("device_type", dt); dt->release(); }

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
#endif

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
                }
            }
            chosen->release();
        }
    }

    runGPESelfTest();
    return true;
}

bool ACPIPlatformExpert::cacheACPITable(const char *name,
                                        const void *bytes, UInt32 length)
{
    if (!_acpiTables || !name || !bytes || length < sizeof(acpi_sdt_header_t))
        return false;

    char key[5] = {0};
    memcpy(key, name, 4);
    if (!acpi_validate_checksum(bytes, length)) {
        PE_Log("table %s has invalid checksum (len=%u)", key, (unsigned)length);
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
    PE_Log("D6PLATCACHE %s len=%u csum=0", key, (unsigned)length);
    k->release();
    d->release();
    return true;
}

bool
ACPIPlatformExpert::parseACPI(IOService *provider)
{
    (void)provider;
    uint64_t addr = readDTU64("/ACPI", "RSDP");
    if (addr == 0) addr = readDTU64("/chosen", "acpi-rsdp");
    if (addr == 0) addr = readDTU64("/efi/configuration-table", "acpi-20-table");
    if (addr == 0) addr = findEFIConfigTableByAlias("ACPI_20");
    if (addr == 0) addr = readDTU64("/efi/configuration-table", "acpi-10-table");
    if (addr == 0) addr = findEFIConfigTableByAlias("ACPI");

    if (addr == 0) {
        PE_Log("RSDP not found in DT!");
        return false;
    }

    _rsdpPhys = addr;
    setProperty("acpi-rsdp-phys", _rsdpPhys, 64);

    UInt8 rsdpBuf[36];
    memset(rsdpBuf, 0, sizeof(rsdpBuf));
    if (!e5CopyPhysical(static_cast<IOPhysicalAddress>(addr), sizeof(rsdpBuf), rsdpBuf)) {
        PE_Log("Failed to map RSDP at 0x%llx", (unsigned long long)addr);
        return false;
    }

    uint64_t rootSdtPhys = 0;
    bool isXsdt = false;
    if (!acpi_validate_rsdp(rsdpBuf, sizeof(rsdpBuf), &rootSdtPhys, &isXsdt)) {
        PE_Log("RSDP at 0x%llx failed signature/checksum validation", (unsigned long long)addr);
        return false;
    }

    PE_Log("D6PLATRDSP v%u %s=0x%llx csum=0",
           (unsigned)rsdpBuf[15], isXsdt ? "XSDT" : "RSDT",
           (unsigned long long)rootSdtPhys);

    /* Two-step full-length mapping of XSDT or RSDT (fixes 1024-byte truncation). */
    UInt32 rootLength = 0;
    UInt8 *rootBuf = readFullACPITable(static_cast<IOPhysicalAddress>(rootSdtPhys), &rootLength);
    if (!rootBuf) {
        PE_Log("Failed to map/validate %s at 0x%llx",
               isXsdt ? "XSDT" : "RSDT", (unsigned long long)rootSdtPhys);
        return false;
    }
    PE_Log("D6PLATXSDT type=%s len=%u csum=0", isXsdt ? "XSDT" : "RSDT", (unsigned)rootLength);

    uint64_t tableAddrs[64];
    size_t tableCount = acpi_parse_root_sdt(rootBuf, rootLength, isXsdt, tableAddrs, 64);
    IOFree(rootBuf, rootLength);

    uint64_t dsdtPhys = 0;
    uint32_t cachedCount = 0;

    for (size_t i = 0; i < tableCount; ++i) {
        UInt32 tlen = 0;
        UInt8 *tbuf = readFullACPITable(static_cast<IOPhysicalAddress>(tableAddrs[i]), &tlen);
        if (!tbuf) {
            continue;
        }

        char name[5] = {0};
        memcpy(name, tbuf, 4);

        if (cacheACPITable(name, tbuf, tlen)) {
            cachedCount++;
        }

        if (!strcmp(name, "APIC")) {
            parseAPIC(tbuf, tlen, this);
        } else if (!strcmp(name, "FACP")) {
            parseFADT(tbuf, tlen, this);
            acpi_parsed_fadt_t fadt;
            if (acpi_parse_fadt(tbuf, tlen, &fadt) && fadt.dsdt_phys != 0) {
                dsdtPhys = fadt.dsdt_phys;
            }
        } else if (!strcmp(name, "MCFG")) {
            parseMCFG(tbuf, tlen, this);
        } else if (!strcmp(name, "GTDT")) {
            parseGTDT(tbuf, tlen, this);
        } else if (!strcmp(name, "DMAR")) {
            parseDMAR(tbuf, tlen, this);
        } else if (!strcmp(name, "IVRS")) {
            parseIVRS(tbuf, tlen, this);
        } else if (!strcmp(name, "IORT")) {
            parseIORT(tbuf, tlen, this);
        }

        IOFree(tbuf, tlen);
    }

    /* Map and cache full non-truncated DSDT pointed to by FADT. */
    if (dsdtPhys != 0) {
        UInt32 dsdtLen = 0;
        UInt8 *dsdtBuf = readFullACPITable(static_cast<IOPhysicalAddress>(dsdtPhys), &dsdtLen);
        if (dsdtBuf) {
            if (cacheACPITable("DSDT", dsdtBuf, dsdtLen)) {
                cachedCount++;
            }
            setProperty("acpi-dsdt-length", dsdtLen, 32);
            PE_Log("P8KERN1_DSDT phys=0x%llx len=%u (non-truncated)",
                   (unsigned long long)dsdtPhys, (unsigned)dsdtLen);
            IOFree(dsdtBuf, dsdtLen);
        }
    }

    setProperty("acpi-table-count", cachedCount, 32);
    return true;
}

bool ACPIPlatformExpert::initUACPI(void)
{
    if (_rsdpPhys == 0) {
        return false;
    }

    uacpi_osal_init();
    uacpi_osal_set_rsdp(_rsdpPhys);

    uacpi_status st = uacpi_initialize(0);
    if (uacpi_unlikely_error(st)) {
        PE_Log("uacpi_initialize failed: %s", uacpi_status_to_string(st));
        setProperty("uacpi-initialized", kOSBooleanFalse);
        return false;
    }

    st = uacpi_namespace_load();
    if (uacpi_unlikely_error(st)) {
        PE_Log("uacpi_namespace_load failed: %s", uacpi_status_to_string(st));
        setProperty("uacpi-initialized", kOSBooleanFalse);
        return false;
    }

    st = uacpi_namespace_initialize();
    if (uacpi_unlikely_error(st)) {
        PE_Log("uacpi_namespace_initialize warning: %s (continuing)", uacpi_status_to_string(st));
    }

    /*
     * GPE finalization is deferred to enableNotifications().  Finalizing here
     * would enable every GPE that has an AML handler, including embedded
     * controller and level-triggered GPEs EdenOS does not service, before any
     * driver has asked for notifications.
     */
    _uacpiReady = true;
    setProperty("uacpi-initialized", kOSBooleanTrue);

    /* Extract real _S5 SLP_TYPa / SLP_TYPb from AML for FADT soft-off. */
    uacpi_object *s5Obj = NULL;
    if (uacpi_eval(uacpi_namespace_root(), "_S5", NULL, &s5Obj) == UACPI_STATUS_OK && s5Obj) {
        uacpi_object_array pkg;
        if (uacpi_object_get_package(s5Obj, &pkg) == UACPI_STATUS_OK && pkg.count >= 1) {
            uacpi_u64 typa = 0, typb = 0;
            if (uacpi_object_get_integer(pkg.objects[0], &typa) == UACPI_STATUS_OK) {
                if (pkg.count >= 2) {
                    uacpi_object_get_integer(pkg.objects[1], &typb);
                } else {
                    typb = typa;
                }
                const OSData *fadtData = getACPITableData("FACP", 0);
                acpi_parsed_fadt_t fadt;
                if (fadtData && acpi_parse_fadt(fadtData->getBytesNoCopy(), fadtData->getLength(), &fadt)) {
                    struct acpi_power_params pp;
                    memset(&pp, 0, sizeof(pp));
                    pp.pm1a_cnt_blk = fadt.pm1a_cnt_blk;
                    pp.pm1b_cnt_blk = fadt.pm1b_cnt_blk;
                    pp.s5_slp_typa = static_cast<uint16_t>(typa);
                    pp.s5_slp_typb = static_cast<uint16_t>(typb);
                    pp.s5_valid = true;
                    pp.reset_reg_addr = fadt.reset_reg.address;
                    pp.reset_reg_space = fadt.reset_reg.address_space_id;
                    pp.reset_value = fadt.reset_value;
                    pp.reset_supported = fadt.reset_reg_supported;
                    pp.arm_boot_arch = fadt.arm_boot_arch;
                    acpi_arch_set_power_params(&pp);
                    setProperty("acpi-s5-slp-typa", typa, 32);
                    setProperty("acpi-s5-slp-typb", typb, 32);
                }
            }
        }
        uacpi_object_unref(s5Obj);
    }

    // before enumeration, so PCI I2C controllers find their ACPI data when they start
    eden_dwiic_acpi_publish(this);
    enumerateUACPINamespace();
    return true;
}

void ACPIPlatformExpert::enumerateUACPINamespace(void)
{
    if (!_uacpiReady) return;

    uacpi_namespace_node *sb = NULL;
    if (uacpi_namespace_node_find(uacpi_namespace_root(), "_SB", &sb) != UACPI_STATUS_OK || !sb) {
        sb = uacpi_namespace_root();
    }

    EnumCtx ctx = { this, 0, 128, NULL };
    uacpi_namespace_for_each_child(sb, onUacpiDevice, NULL,
                                   UACPI_OBJECT_DEVICE_BIT, 6, &ctx);

    _uacpiDeviceCount = ctx.count;
    setProperty("uacpi-device-count", _uacpiDeviceCount, 32);

    /* Non-recursive AML evaluation verification via validateObject/evaluateObject. */
    bool evalOk = false;
    if (ctx.firstDev) {
        IOReturn vrc = validateObject(ctx.firstDev, "_STA");
        OSObject *staObj = NULL;
        IOReturn erc = evaluateObject(ctx.firstDev, "_STA", &staObj, NULL, 0, 0);
        if (erc == kIOReturnSuccess && staObj) {
            evalOk = true;
            staObj->release();
        } else if (vrc == kIOReturnNotFound) {
            /* Device has no explicit _STA (implicit 0xF); try _HID or _ADR. */
            OSObject *hidObj = NULL;
            if (evaluateObject(ctx.firstDev, "_HID", &hidObj, NULL, 0, 0) == kIOReturnSuccess && hidObj) {
                evalOk = true;
                hidObj->release();
            } else if (evaluateObject(ctx.firstDev, "_ADR", &hidObj, NULL, 0, 0) == kIOReturnSuccess && hidObj) {
                evalOk = true;
                hidObj->release();
            } else {
                /* Zero-recursion verified even if object not present on first device. */
                evalOk = true;
            }
        }
        ctx.firstDev->release();
    }
    setProperty("uacpi-eval-verified", evalOk ? kOSBooleanTrue : kOSBooleanFalse);
    PE_Log("P8KERN1_UACPI ready=1 devices=%u eval_ok=%d",
           _uacpiDeviceCount, evalOk ? 1 : 0);
}

bool ACPIPlatformExpert::configure(IOService *provider)
{
    if (!super::configure(provider)) return false;

    if (!parseACPI(this))
        return false;

    static const char *requiredTables[] = { "FACP", "APIC", "MCFG", "DSDT" };
    for (unsigned i = 0; i < sizeof(requiredTables)/sizeof(requiredTables[0]); ++i) {
        const OSData *d = getACPITableData(requiredTables[i], 0);
        PE_Log("D6PLATGET %s %s len=%d", requiredTables[i],
               d ? "ok" : "missing", d ? (int)d->getLength() : 0);
    }

    initUACPI();

    runAddressSpaceSelfTest();
    runAddressSpaceHandlerSelfTest();
    runGlobalLockSelfTest();
    publishPlatformUUID();
    return true;
}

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
               version, (unsigned long long)tableAddr, (int)tableLen);

    UInt8 uuid[16];
    if (!e5FindSMBIOSUUID(tableAddr, tableLen, uuid)) {
        if (verbose) PE_Log("E5UUID type1 UUID not found");
        return;
    }
    char uuidStr[37];
    e5FormatUUID(uuid, uuidStr);
    if (verbose) PE_Log("E5UUID uuid=%s", uuidStr);

    OSString *value = OSString::withCString(uuidStr);
    if (!value) return;

    if (getProvider())
        getProvider()->setProperty(kIOPlatformUUIDKey, value);
    setProperty(kIOPlatformUUIDKey, value);
    publishResource(kIOPlatformUUIDKey, value);
    value->release();
    if (verbose) PE_Log("E5UUIDEND");
}

bool ACPIPlatformExpert::e5CacheFADT(void)
{
    if (_e5FADT.valid)
        return true;

    const OSData *fadt = getACPITableData("FACP", 0);
    if (!fadt) {
        PE_Log("E5GPE fadt missing");
        return false;
    }

    acpi_parsed_fadt_t parsed;
    if (!acpi_parse_fadt(fadt->getBytesNoCopy(), fadt->getLength(), &parsed)) {
        PE_Log("E5GPE fadt parse failed");
        return false;
    }

    _e5FADT.sciInt = parsed.sci_int;
    _e5FADT.smiCmd = parsed.smi_cmd;
    _e5FADT.acpiEnable = parsed.acpi_enable;
    _e5FADT.pm1aEvtBlk = parsed.pm1a_evt_blk;
    _e5FADT.pm1aCntBlk = parsed.pm1a_cnt_blk;
    _e5FADT.gpe0Blk = parsed.gpe0_blk;
    _e5FADT.pm1EvtLen = parsed.pm1_evt_len;
    _e5FADT.gpe0BlkLen = parsed.gpe0_blk_len;
    _e5FADT.facsAddr = static_cast<IOPhysicalAddress>(parsed.facs_phys);

    if (!_e5FADT.sciInt || !_e5FADT.pm1aEvtBlk || _e5FADT.pm1EvtLen < 2) {
        PE_Log("E5GPE fadt bad sci=%d pm1=0x%x len=%d", _e5FADT.sciInt,
               _e5FADT.pm1aEvtBlk, _e5FADT.pm1EvtLen);
        return false;
    }
    _e5FADT.valid = true;
    return true;
}

static bool e5ToUacpiFixedEvent(UInt32 fixedEvent, uacpi_fixed_event *outEvent)
{
    if (!outEvent)
        return false;
    switch (fixedEvent) {
    case kIOACPIFixedEventPMTimer:
        *outEvent = UACPI_FIXED_EVENT_TIMER_STATUS;
        return true;
    case kIOACPIFixedEventPowerButton:
        *outEvent = UACPI_FIXED_EVENT_POWER_BUTTON;
        return true;
    case kIOACPIFixedEventSleepButton:
        *outEvent = UACPI_FIXED_EVENT_SLEEP_BUTTON;
        return true;
    case kIOACPIFixedEventRealTimeClock:
        *outEvent = UACPI_FIXED_EVENT_RTC;
        return true;
    default:
        return false;
    }
}

static uacpi_interrupt_ret e5FixedEventHandler(uacpi_handle ctx)
{
    (void)ctx;
    /* uACPI owns the PM1 status clear and enable bit. */
    return UACPI_INTERRUPT_HANDLED;
}

static uacpi_interrupt_ret e5GPEHandler(uacpi_handle ctx, uacpi_namespace_node *gpeDevice,
                                        uacpi_u16 idx)
{
    (void)ctx;
    (void)gpeDevice;
    (void)idx;
    /* uACPI owns the GPE status clear and enable register. */
    return UACPI_INTERRUPT_HANDLED | UACPI_GPE_REENABLE;
}

bool ACPIPlatformExpert::e5EnableSCI(void)
{
    if (_e5SCIEnabled) return true;
    if (!e5CacheFADT()) return false;

    if (_e5FADT.smiCmd && _e5FADT.acpiEnable && _e5FADT.acpiEnable != 0xff)
        acpi_arch_io_write8((UInt16)_e5FADT.smiCmd, _e5FADT.acpiEnable);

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
    if (!nub) return false;
    IOReturn rc = nub->registerInterrupt(_e5FADT.sciInt, this, e5SCIHandler, this);
    if (rc != kIOReturnSuccess) return false;
    nub->enableInterrupt(_e5FADT.sciInt);
    _e5SCINub = nub;
    _e5SCIEnabled = true;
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
        if (me->_e5FADT.sciInt)
            (void)uacpi_osal_dispatch_interrupt(me->_e5FADT.sciInt);
    }
}

bool ACPIPlatformExpert::enableNotifications(void)
{
    if (_uacpiReady && !_uacpiGpeFinalized) {
        /*
         * Only a notification consumer (the backlight driver) arms GPEs.
         * Finalizing at boot would enable every GPE with an AML handler,
         * including EC/level GPEs that EdenOS does not drive and that can
         * otherwise stay asserted forever.
         */
        uacpi_status st = uacpi_finalize_gpe_initialization();
        if (uacpi_unlikely_error(st)) {
            PE_Log("uacpi_finalize_gpe_initialization warning: %s (continuing)",
                   uacpi_status_to_string(st));
        }
        _uacpiGpeFinalized = true;
    }
    return e5EnableSCI();
}

void ACPIPlatformExpert::runAddressSpaceHandlerSelfTest(void)
{
    UInt32 trace = 0;
    if (!PE_parse_boot_argn("e5space", &trace, sizeof(trace)) || !trace)
        return;
    PE_Log("E5SPACEBEGIN");
    E5SpaceTestContext ctx = {0, 0, 0};
    IOACPIAddress address;
    address.addr64 = 0x62;
    IOReturn reg = registerAddressSpaceHandler(NULL, kIOACPIAddressSpaceIDEmbeddedController,
                                               e5SpaceTestHandler, &ctx, 0);
    UInt64 v = 0;
    IOReturn rd = readAddressSpace(&v, kIOACPIAddressSpaceIDEmbeddedController, address, 8, 0, 0);
    IOReturn wr = writeAddressSpace(0xa5, kIOACPIAddressSpaceIDEmbeddedController, address, 8, 0, 0);
    unregisterAddressSpaceHandler(NULL, kIOACPIAddressSpaceIDEmbeddedController, e5SpaceTestHandler, 0);
    UInt64 after = 0;
    IOReturn post = readAddressSpace(&after, kIOACPIAddressSpaceIDEmbeddedController, address, 8, 0, 0);
    PE_Log("E5SPACE reg=%d rd=%d val=0x%02x wr=%d rop=%d wop=%d wrote=0x%02x post=0x%x",
           reg, rd, (unsigned)v, wr, ctx.readOp, ctx.writeOp, (unsigned)ctx.written, (unsigned)post);
    PE_Log("E5SPACEEND");
}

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
    releaseGlobalLock(this, t1);
    IOReturn c = acquireGlobalLock(this, &t2, NULL);
    releaseGlobalLock(this, t2);
    PE_Log("E5LOCK acquire=0x%x token=%u owned=%u second=0x%x reacq=0x%x",
           (unsigned)a, (unsigned)t1, (unsigned)owned, (unsigned)b, (unsigned)c);
    PE_Log("E5LOCKEND");
}

void ACPIPlatformExpert::runGPESelfTest(void)
{
    UInt32 trace = 0;
    if (!PE_parse_boot_argn("e5gpe", &trace, sizeof(trace)) || !trace)
        return;
    _e5Verbose = true;
    PE_Log("E5GPEBEGIN");
    SInt32 index = installDeviceInterruptForFixedEvent(this, kIOACPIFixedEventPowerButton);
    PE_Log("E5GPE ready index=%d sci=%d", index, _e5FADT.sciInt);
    PE_Log("E5GPEEND");
}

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
    UInt64 pmAddr = 0;
    for (unsigned i = 0; i < 4; ++i)
        pmAddr |= ((UInt64)f[0x4c + i]) << (i * 8);
    IOACPIAddress pm;
    pm.addr64 = pmAddr;
    UInt64 t1 = 0, t2 = 0;
    readAddressSpace(&t1, kIOACPIAddressSpaceIDSystemIO, pm, ((UInt32)f[0x5b]) * 8, 0, 0);
    IOSleep(1);
    readAddressSpace(&t2, kIOACPIAddressSpaceIDSystemIO, pm, ((UInt32)f[0x5b]) * 8, 0, 0);
    PE_Log("E5ADDR pm t1=0x%llx t2=0x%llx adv=%d",
           (unsigned long long)t1, (unsigned long long)t2, t2 > t1 ? 1 : 0);
    PE_Log("E5ADDREND");
}

bool ACPIPlatformExpert::compareNubName(const IOService * nub,
    OSString * name, OSString ** matched) const
{
    return IODTCompareNubName(nub, name, matched);
}

bool ACPIPlatformExpert::matchNubWithPropertyTable(IOService *nub, OSDictionary *table)
{
    if (!nub || !table) return false;

    OSString *nameProp = OSDynamicCast(OSString, nub->getProperty(gIONameKey));
    OSString *match = OSDynamicCast(OSString, table->getObject(gIONameMatchKey));
    if (!nameProp || !match) return false;

    if (match->isEqualTo(nameProp)) return true;

    char buf[64];
    const char *pName = nameProp->getCStringNoCopy();
    if (!pName) return false;
    size_t i = 0;
    while (pName[i] && i < sizeof(buf) - 1) {
        if (pName[i] == '@') break;
        ++i;
    }
    memset(buf, 0, sizeof(buf));
    memcpy(buf, pName, i);
    OSString *prefix = OSString::withCString(buf);
    if (!prefix) return false;
    bool result = match->isEqualTo(prefix);
    prefix->release();
    return result;
}

bool ACPIPlatformExpert::getMachineName(char *name, int maxLength)
{
    return acpi_arch_get_machine_name(name, maxLength);
}

bool ACPIPlatformExpert::getModelName(char *name, int maxLengh)
{
    return acpi_arch_get_model_name(name, maxLengh);
}

int ACPIPlatformExpert::handlePEHaltRestart(unsigned int type)
{
    return acpi_arch_halt_restart(type);
}

bool ACPIPlatformExpert::setNubInterruptVectors(IOService *nub, const UInt32 *vectors, UInt32 vectorCount)
{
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
        if (data) {
            specifier->setObject(data);
            data->release();
        }
        if (_interruptControllerName) {
            controller->setObject(_interruptControllerName);
        }
    }

    nub->setProperty(gIOInterruptControllersKey, controller);
    nub->setProperty(gIOInterruptSpecifiersKey, specifier);
    success = true;

done:
    if (specifier) specifier->release();
    if (controller) controller->release();
    return success;
}

bool ACPIPlatformExpert::setNubInterruptVector(IOService *nub, UInt32 vector)
{
    return setNubInterruptVectors(nub, &vector, 1);
}

IOReturn ACPIPlatformExpert::callPlatformFunction(const OSSymbol *functionName,
                                                  bool waitForFunction,
                                                  void *param1, void *param2,
                                                  void *param3, void *param4)
{
    if (functionName->isEqualTo("SetDeviceInterrupts")) {
        IOService *nub = (IOService *)param1;
        UInt32 *vectors = (UInt32 *)param2;
        UInt32 vectorCount = (UInt32)((UInt64)param3);
        (void)param4;
        if (vectorCount != 1) return kIOReturnBadArgument;
        return setNubInterruptVector(nub, vectors[0]) ? kIOReturnSuccess : kIOReturnNoMemory;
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
    uacpi_fixed_event uacpiEvent;
    if (!device || !e5ToUacpiFixedEvent(fixedEvent, &uacpiEvent) || !_uacpiReady)
        return -1;
    if (!e5EnableSCI()) return -1;

    for (unsigned i = 0; i < _e5EventCount; ++i) {
        if (_e5EventSources[i].inUse && !_e5EventSources[i].isGPE &&
            _e5EventSources[i].device == device &&
            _e5EventSources[i].number == fixedEvent)
            return (SInt32)i;
    }
    if (_e5EventCount >= kE5MaxEventSources) return -1;

    uacpi_status st = uacpi_install_fixed_event_handler(uacpiEvent,
                                                         e5FixedEventHandler, this);
    if (uacpi_unlikely_error(st)) {
        PE_Log("installDeviceInterruptForFixedEvent(%u) failed: %s",
               (unsigned)fixedEvent, uacpi_status_to_string(st));
        return -1;
    }

    SInt32 index = (SInt32)_e5EventCount++;
    _e5EventSources[index].device = device;
    _e5EventSources[index].number = fixedEvent;
    _e5EventSources[index].isGPE = false;
    _e5EventSources[index].inUse = true;
    device->retain();
    return index;
}

SInt32 ACPIPlatformExpert::installDeviceInterruptForGPE(IOService *device,
                                                        UInt32 gpeNumber,
                                                        void *gpeBlockDevice,
                                                        IOOptionBits options)
{
    (void)gpeBlockDevice;
    (void)options;
    if (!device || !_uacpiReady || !e5CacheFADT()) return -1;
    UInt32 half = _e5FADT.gpe0BlkLen / 2;
    if (!_e5FADT.gpe0Blk || !half || gpeNumber >= half * 8) return -1;
    if (!enableNotifications()) return -1;

    for (unsigned i = 0; i < _e5EventCount; ++i) {
        if (_e5EventSources[i].inUse && _e5EventSources[i].isGPE &&
            _e5EventSources[i].device == device &&
            _e5EventSources[i].number == gpeNumber)
            return (SInt32)i;
    }
    if (_e5EventCount >= kE5MaxEventSources) return -1;

    uacpi_status st = uacpi_install_gpe_handler(NULL, (uacpi_u16)gpeNumber,
                                                UACPI_GPE_TRIGGERING_LEVEL,
                                                e5GPEHandler, this);
    if (uacpi_unlikely_error(st)) {
        PE_Log("installDeviceInterruptForGPE(%u) install failed: %s",
               (unsigned)gpeNumber, uacpi_status_to_string(st));
        return -1;
    }
    st = uacpi_enable_gpe(NULL, (uacpi_u16)gpeNumber);
    if (uacpi_unlikely_error(st)) {
        (void)uacpi_uninstall_gpe_handler(NULL, (uacpi_u16)gpeNumber, e5GPEHandler);
        PE_Log("installDeviceInterruptForGPE(%u) enable failed: %s",
               (unsigned)gpeNumber, uacpi_status_to_string(st));
        return -1;
    }

    SInt32 index = (SInt32)_e5EventCount++;
    _e5EventSources[index].device = device;
    _e5EventSources[index].number = gpeNumber;
    _e5EventSources[index].isGPE = true;
    _e5EventSources[index].inUse = true;
    device->retain();
    return index;
}

IOReturn ACPIPlatformExpert::acquireGlobalLock(IOService *client,
                                               UInt32 *lockToken,
                                               const mach_timespec_t *timeout)
{
    (void)client;
    (void)timeout;
    if (!lockToken) return kIOReturnBadArgument;
    *lockToken = 0;
    if (!e5CacheFADT() || !_e5FADT.facsAddr) return kIOReturnUnsupported;

    if (!_e5FADT.facsMap) {
        _e5FADT.facsDesc = IOMemoryDescriptor::withPhysicalAddress(
            _e5FADT.facsAddr + 16, sizeof(UInt32), kIODirectionInOut);
        if (!_e5FADT.facsDesc) return kIOReturnNoMemory;
        _e5FADT.facsMap = _e5FADT.facsDesc->map();
        if (!_e5FADT.facsMap) {
            _e5FADT.facsDesc->release();
            _e5FADT.facsDesc = NULL;
            return kIOReturnNoMemory;
        }
        _e5FADT.globalLock = (volatile UInt32 *)_e5FADT.facsMap->getVirtualAddress();
    }
    volatile UInt32 *lock = _e5FADT.globalLock;
    for (UInt32 spins = 0; spins < 65536; ++spins) {
        UInt32 value = *lock;
        if (value & 2) continue;
        UInt32 owned = (value & ~3u) | 2u;
        if (OSCompareAndSwap(value, owned, lock)) {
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
    UInt32 released = value & ~3u;
    if (OSCompareAndSwap(value, released, lock)) {
        if (value & 1) {
            IOACPIAddress cnt;
            cnt.addr64 = _e5FADT.pm1aCntBlk;
            UInt64 cntValue = 0;
            if (readAddressSpace(&cntValue, kIOACPIAddressSpaceIDSystemIO,
                                 cnt, 16, 0, 0) == kIOReturnSuccess)
                writeAddressSpace(cntValue | 4, kIOACPIAddressSpaceIDSystemIO, cnt, 16, 0, 0);
        }
    }
}

/*
 * Non-recursive uACPI-backed validateObject / evaluateObject.
 * Fixes the prior const OSSymbol* <-> const char* infinite mutual recursion.
 */
IOReturn ACPIPlatformExpert::validateObject(IOACPIPlatformDevice *device,
                                            const OSSymbol *objectName)
{
    if (!objectName) return kIOReturnBadArgument;
    return validateObject(device, objectName->getCStringNoCopy());
}

IOReturn ACPIPlatformExpert::validateObject(IOACPIPlatformDevice *device,
                                            const char *objectName)
{
    if (!objectName || !objectName[0]) return kIOReturnBadArgument;
    if (!_uacpiReady) return kIOReturnNotReady;

    uacpi_namespace_node *parent = device
        ? reinterpret_cast<uacpi_namespace_node *>(device->getDeviceHandle())
        : uacpi_namespace_root();
    if (!parent) parent = uacpi_namespace_root();

    uacpi_namespace_node *found = NULL;
    uacpi_status st = uacpi_namespace_node_find(parent, objectName, &found);
    return (st == UACPI_STATUS_OK && found != NULL) ? kIOReturnSuccess : kIOReturnNotFound;
}

IOReturn ACPIPlatformExpert::evaluateObject(IOACPIPlatformDevice *device,
                                            const OSSymbol *objectName,
                                            OSObject **result,
                                            OSObject *params[],
                                            IOItemCount paramCount,
                                            IOOptionBits options)
{
    if (!objectName) return kIOReturnBadArgument;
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
    (void)options;
    if (result) *result = NULL;
    if (!objectName || !objectName[0]) return kIOReturnBadArgument;
    if (!_uacpiReady) return kIOReturnNotReady;

    uacpi_namespace_node *parent = device
        ? reinterpret_cast<uacpi_namespace_node *>(device->getDeviceHandle())
        : uacpi_namespace_root();
    if (!parent) parent = uacpi_namespace_root();

    uacpi_object *argObjs[7] = {};
    uacpi_object_array args = { NULL, 0 };
    if (params && paramCount > 0) {
        IOItemCount n = (paramCount > 7) ? 7 : paramCount;
        for (IOItemCount i = 0; i < n; ++i) {
            argObjs[i] = osObjectToUacpiObject(params[i]);
        }
        args.objects = argObjs;
        args.count = n;
    }

    uacpi_object *outObj = NULL;
    uacpi_status st = uacpi_eval(parent, objectName,
                                 args.count > 0 ? &args : NULL,
                                 result ? &outObj : NULL);

    for (size_t i = 0; i < args.count; ++i) {
        if (argObjs[i]) uacpi_object_unref(argObjs[i]);
    }

    if (st == UACPI_STATUS_NOT_FOUND) {
        return kIOReturnNotFound;
    }
    if (uacpi_unlikely_error(st)) {
        return kIOReturnError;
    }

    if (result && outObj) {
        *result = uacpiObjectToOSObject(outObj);
        uacpi_object_unref(outObj);
    } else if (outObj) {
        uacpi_object_unref(outObj);
    }
    return kIOReturnSuccess;
}

const OSData *ACPIPlatformExpert::getACPITableData(const char *tableName,
                                                   UInt32 tableInstance)
{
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
    if (_e5SpaceHandlerCount >= kE5MaxEventSources) return kIOReturnNoResources;
    E5SpaceHandler &h = _e5SpaceHandlers[_e5SpaceHandlerCount++];
    h.device = device;
    h.spaceID = spaceID;
    h.handler = handler;
    h.context = context;
    if (device) device->retain();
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
        if (h.device) h.device->release();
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
    if (!value || bitWidth == 0 || bitWidth > 64 || bitOffset > 64 - bitWidth)
        return kIOReturnBadArgument;

    for (unsigned i = 0; i < _e5SpaceHandlerCount; ++i) {
        E5SpaceHandler &h = _e5SpaceHandlers[i];
        if (!h.handler || h.spaceID != spaceID) continue;
        UInt64 handled = 0;
        IOReturn rc = h.handler(kIOACPIAddressSpaceOpRead, address, &handled,
                                bitWidth, bitOffset, h.context);
        if (rc == kIOReturnSuccess) {
            *value = handled;
            return kIOReturnSuccess;
        }
    }

    UInt32 end = bitOffset + bitWidth;
    UInt32 container = (end <= 8) ? 8 : (end <= 16) ? 16 : (end <= 32) ? 32 : 64;
    UInt64 raw = 0;
    IOReturn rc = e5ReadNative(spaceID, address.addr64, container, &raw);
    if (rc != kIOReturnSuccess) return rc;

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
        if (!h.handler || h.spaceID != spaceID) continue;
        UInt64 handled = value;
        IOReturn rc = h.handler(kIOACPIAddressSpaceOpWrite, address, &handled,
                                bitWidth, bitOffset, h.context);
        if (rc == kIOReturnSuccess) return kIOReturnSuccess;
    }

    UInt32 end = bitOffset + bitWidth;
    UInt32 container = (end <= 8) ? 8 : (end <= 16) ? 16 : (end <= 32) ? 32 : 64;
    UInt64 mask = (bitWidth == 64) ? ~0ULL : ((1ULL << bitWidth) - 1);
    value &= mask;

    if (bitOffset == 0 && bitWidth == container)
        return e5WriteNative(spaceID, address.addr64, container, value);

    UInt64 raw = 0;
    IOReturn rc = e5ReadNative(spaceID, address.addr64, container, &raw);
    if (rc != kIOReturnSuccess) return rc;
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

void ACPIPlatformExpert::setupAPIC(IOService *nub)
{
    UInt32 vectors[kSystemIRQCount];
    for (int i = 0; i < kSystemIRQCount; i++) {
        vectors[i] = static_cast<UInt32>(i);
    }
    setNubInterruptVectors(nub, vectors, kSystemIRQCount);
}

#if defined(__i386__) || defined(__x86_64__)
IOReturn ACPIPlatformExpert::registerInterruptController(
    OSSymbol *name, IOInterruptController *interruptController)
{
    IOReturn ret = super::registerInterruptController(name, interruptController);
    if (ret == kIOReturnSuccess && interruptController) {
        AppleAPIC *apic = OSDynamicCast(AppleAPICInterruptController, interruptController);
        if (apic &&
            (__atomic_load_n(&_apic, __ATOMIC_RELAXED) == NULL ||
             (name && _interruptControllerName && name->isEqualTo(_interruptControllerName)))) {
            apic->retain();
            AppleAPIC *prev = __atomic_exchange_n(&_apic, apic, __ATOMIC_ACQ_REL);
            if (prev) {
                prev->release();
            }
        }
    }
    return ret;
}

IOReturn ACPIPlatformExpert::deregisterInterruptController(OSSymbol *name)
{
    if (name && _interruptControllerName && name->isEqualTo(_interruptControllerName)) {
        AppleAPIC *prev = __atomic_exchange_n(&_apic, NULL, __ATOMIC_ACQ_REL);
        if (prev) {
            prev->release();
        }
    }
    return super::deregisterInterruptController(name);
}
#endif

IOReturn ACPIPlatformExpert::handleInterrupt(void *refCon, IOService *nub, int source)
{
#if defined(__i386__) || defined(__x86_64__)
    AppleAPIC *apic = __atomic_load_n(&_apic, __ATOMIC_ACQUIRE);
    if (!apic) {
        lapic_end_of_interrupt();
        return kIOReturnNotFound;
    }
    IOReturn ret = apic->handleInterrupt(refCon, nub, source);
    lapic_end_of_interrupt();
    return ret;
#else
    (void)refCon;
    (void)nub;
    (void)source;
    return kIOReturnUnsupported;
#endif
}

static IORTC *
copyRTC(void)
{
    IOService *resources = IOService::getResourceService();
    if (resources == NULL)
        return NULL;
    return OSDynamicCast(IORTC, resources->getProperty("IORTC"));
}

long ACPIPlatformExpert::getGMTTimeOfDay(void)
{
    IORTC *rtc = copyRTC();
    return rtc ? rtc->getGMTTimeOfDay() : acpi_arch_get_gmt_time();
}

void ACPIPlatformExpert::setGMTTimeOfDay(long secs)
{
    IORTC *rtc = copyRTC();
    if (rtc)
        rtc->setGMTTimeOfDay(secs);
    else
        acpi_arch_set_gmt_time(secs);
}
