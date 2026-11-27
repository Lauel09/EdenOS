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
    return true;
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
    kprintf("STUB 1\n");
    (void)device;
    (void)fixedEvent;
    return -1;
}

SInt32 ACPIPlatformExpert::installDeviceInterruptForGPE(IOService *device,
                                                        UInt32 gpeNumber,
                                                        void *gpeBlockDevice,
                                                        IOOptionBits options)
{
    kprintf("STUB 2\n");
    (void)device;
    (void)gpeNumber;
    (void)gpeBlockDevice;
    (void)options;
    return -1;
}

IOReturn ACPIPlatformExpert::acquireGlobalLock(IOService *client,
                                                UInt32 *lockToken,
                                                const mach_timespec_t *timeout)
{
    (void)client;
    (void)timeout;
    if (!lockToken) return kIOReturnBadArgument;
    *lockToken = 0;
    return kIOReturnSuccess;
}

void ACPIPlatformExpert::releaseGlobalLock(IOService *client,
                                           UInt32 lockToken)
{
    (void)client;
    (void)lockToken;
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
    kprintf("STUB 4\n");
    (void)device;
    (void)spaceID;
    (void)handler;
    (void)context;
    (void)options;
    return kIOReturnUnsupported;
}

void ACPIPlatformExpert::unregisterAddressSpaceHandler(IOACPIPlatformDevice *device,
                                                       IOACPIAddressSpaceID spaceID,
                                                       IOACPIAddressSpaceHandler handler,
                                                       IOOptionBits options)
{
    (void)device;
    (void)spaceID;
    (void)handler;
    (void)options;
}

IOReturn ACPIPlatformExpert::readAddressSpace(UInt64 *value,
                                              IOACPIAddressSpaceID spaceID,
                                              IOACPIAddress address,
                                              UInt32 bitWidth,
                                              UInt32 bitOffset,
                                              IOOptionBits options)
{
    kprintf("STUB 5\n");
    (void)value;
    (void)spaceID;
    (void)address;
    (void)bitWidth;
    (void)bitOffset;
    (void)options;
    return kIOReturnUnsupported;
}

IOReturn ACPIPlatformExpert::writeAddressSpace(UInt64 value,
                                               IOACPIAddressSpaceID spaceID,
                                               IOACPIAddress address,
                                               UInt32 bitWidth,
                                               UInt32 bitOffset,
                                               IOOptionBits options)
{
    kprintf("STUB 6\n");
    (void)value;
    (void)spaceID;
    (void)address;
    (void)bitWidth;
    (void)bitOffset;
    (void)options;
    return kIOReturnUnsupported;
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
