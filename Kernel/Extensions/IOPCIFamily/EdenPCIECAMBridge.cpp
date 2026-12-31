/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenPCIECAMBridge: ravyn ECAM PCIe host bridge for QEMU virt (arm64).
 * See EdenPCIECAMBridge.h and Docs/arm64/A7.md.
 */
#if defined(__arm64__)

#include <IOKit/system.h>
#include <IOKit/pci/IOPCIBridge.h>
#include <IOKit/pci/IOPCIPrivate.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOPlatformExpert.h>
#include <libkern/c++/OSContainers.h>
#include "EdenPCIECAMBridge.h"

/* QEMU virt static memmap (documented LAST-RESORT fallback only, lane
 * X2): the DT "pci" node published by the loader (compatible
 * pci-host-ecam-generic; BOOT-CONTRACT §6, A7.md §5) is the source of
 * truth for ECAM base/size, bus range (size / 1 MiB), MMIO32/MMIO64/PIO
 * BAR windows and the INTx interrupt-map. These constants are used
 * only when the DT publishes no (valid) window, and every such use is
 * logged; lane X12: never when the loader publishes
 * "ravyn-pci-no-window-fallback" (windows not substituted). MMIO32 {0x10000000,0x2eff0000} and PIO {0x3eff0000,0x10000}
 * are fixed on QEMU virt (QEMU 11.1.3 binary memmap pairs at file
 * offsets 0xa675a8/0xa675b8, Docs/arm64/A7.md). ECAM is NOT fixed:
 * with highmem=on QEMU floats it after RAM at runtime
 * (ROUND_UP(256 GiB + 64 MiB + 1 MiB, 256 MiB) = 0x4010000000 for
 * <=255 GiB RAM, see RAVYN_ECAM_FALLBACK_BASE below) — on any other
 * machine that address is simply wrong, which is why DT discovery,
 * not this constant, is the mechanism. MMIO64 has no fallback: it
 * exists only when the host PA space fits it (INFO_NEEDED, A7.md). */
#define RAVYN_ECAM_FALLBACK_BASE 0x4010000000ULL
#define RAVYN_ECAM_FALLBACK_SIZE 0x10000000ULL
#define RAVYN_MMIO32_FALLBACK_BASE 0x10000000ULL
#define RAVYN_MMIO32_FALLBACK_SIZE 0x2eff0000ULL
#define RAVYN_PIO_FALLBACK_BASE 0x3eff0000ULL
#define RAVYN_PIO_FALLBACK_SIZE 0x00010000ULL

#define super IOPCIBridge
OSDefineMetaClassAndStructors(EdenPCIECAMBridge, IOPCIBridge)

/* Plain single-register MMIO (HVF ISV rule, Docs/arm64/A2c.md). */
static inline UInt32 ravynRd32(UInt64 addr)
{
    UInt32 v;
    __asm__ volatile ("ldr %w0, [%1]" : "=r"(v) : "r"(addr) : "memory");
    return v;
}
static inline void ravynWr32(UInt64 addr, UInt32 v)
{
    __asm__ volatile ("str %w1, [%0]" :: "r"(addr), "r"(v) : "memory");
}

static UInt64 pairU64(const UInt8 *p)
{
    const UInt32 *w = (const UInt32 *)p;
    return ((UInt64)w[1] << 32) | w[0];
}

bool
EdenPCIECAMBridge::readU64Pair(IOService *provider, const char *prop,
                                UInt64 *addr, UInt64 *size)
{
    OSData *data = OSDynamicCast(OSData,
        provider->getProperty(prop, gIODTPlane));
    if (!data)
        data = OSDynamicCast(OSData, provider->getProperty(prop));
    if (!data || data->getLength() < 16)
        return false;
    const UInt8 *b = (const UInt8 *)data->getBytesNoCopy();
    *addr = pairU64(b);
    *size = pairU64(b + 8);
    return true;
}

bool
EdenPCIECAMBridge::lookupIntid(UInt32 bus, UInt32 dev, UInt32 fn,
                                UInt32 pin, UInt64 *intid)
{
    for (UInt32 i = 0; i < fIntMapCount; i++) {
        if (fIntMap[i][0] == bus && fIntMap[i][1] == dev &&
            fIntMap[i][2] == fn && fIntMap[i][3] == pin) {
            *intid = fIntMap[i][4];
            return true;
        }
    }
    return false;
}

bool
EdenPCIECAMBridge::start(IOService *provider)
{
    fLock = IOSimpleLockAlloc();
    if (!fLock)
        return false;
    fEcamMap = NULL;
    fEcamBase = fEcamSize = fEcamVirt = 0;
    fMmio32Base = fMmio32Size = 0;
    fMmio64Base = fMmio64Size = 0;
    fPioBase = fPioSize = 0;
    fIntMapCount = 0;
    fIntControllerName[0] = 0;
    return super::start(provider);
}

bool
EdenPCIECAMBridge::configure(IOService *provider)
{
    /* Loader lane X12/X13: read the refusal flag first so no virt
     * constant (ECAM included) is substituted when it is set. DT string
     * properties import as OSData, not OSString (IODeviceTreeSupport
     * MakeReferenceTable), so accept both -- the OSString-only read
     * silently never fired in the guest (lane X13 round 2). */
    bool noWindowFallback = false;
    {
        OSObject *o = provider->getProperty(
            "ravyn-pci-no-window-fallback", gIODTPlane);
        if (!o)
            o = provider->getProperty("ravyn-pci-no-window-fallback");
        OSString *p = OSDynamicCast(OSString, o);
        if (p && p->getCStringNoCopy() &&
            p->getCStringNoCopy()[0] == '1')
            noWindowFallback = true;
        else {
            OSData *d = OSDynamicCast(OSData, o);
            if (d && d->getLength() >= 1 &&
                ((const char *)d->getBytesNoCopy())[0] == '1')
                noWindowFallback = true;
        }
    }
    /* ECAM window: ravyn "ecam-reg" wins, then standard "reg" pair 0.
     * A DT window counts only if it is a plausible ECAM window
     * (1 MiB-aligned base, size a positive multiple of 1 MiB, at most
     * the 256 MiB / 256-bus ECAM space): anything else is rejected
     * loudly and the documented QEMU virt fallback is used instead.
     * Bus range derives from the accepted size (lastBusNum). */
    if (!readU64Pair(provider, "ecam-reg", &fEcamBase, &fEcamSize))
        readU64Pair(provider, "reg", &fEcamBase, &fEcamSize);
    if (fEcamBase && fEcamSize &&
        ((fEcamBase & 0xfffffULL) || (fEcamSize & 0xfffffULL) ||
         fEcamSize > 0x10000000ULL)) {
        IOLog("EdenPCIECAMBridge: invalid DT ECAM window "
              "base=0x%llx size=0x%llx, ignoring\n", fEcamBase, fEcamSize);
        fEcamBase = fEcamSize = 0;
    }
    if (!fEcamBase || !fEcamSize) {
        if (noWindowFallback) {
            IOLog("EdenPCIECAMBridge: no DT ECAM window, "
                  "QEMU virt fallback refused by loader\n");
            return false;
        }
        fEcamBase = RAVYN_ECAM_FALLBACK_BASE;
        fEcamSize = RAVYN_ECAM_FALLBACK_SIZE;
        IOLog("EdenPCIECAMBridge: no DT ECAM window, using QEMU virt "
              "fallback base=0x%llx size=0x%llx\n", fEcamBase, fEcamSize);
    }
    /* Loader lane X12: "ravyn-pci-no-window-fallback"="1" means the
     * loader refused the QEMU-virt windows (no probe-validated ECAM;
     * _CRS unparseable per Docs/X3.md) -- publish no window instead of
     * substituting virt constants on a non-virt machine. */
    if (!readU64Pair(provider, "mmio32-reg", &fMmio32Base, &fMmio32Size) ||
        !fMmio32Size) {
        if (noWindowFallback) {
            fMmio32Base = fMmio32Size = 0;
            IOLog("EdenPCIECAMBridge: no DT MMIO32 window, "
                  "QEMU virt fallback refused by loader\n");
        } else {
            fMmio32Base = RAVYN_MMIO32_FALLBACK_BASE;
            fMmio32Size = RAVYN_MMIO32_FALLBACK_SIZE;
            IOLog("EdenPCIECAMBridge: no DT MMIO32 window, using QEMU virt "
                  "fallback base=0x%llx size=0x%llx\n", fMmio32Base, fMmio32Size);
        }
    }
    if (!readU64Pair(provider, "mmio64-reg", &fMmio64Base, &fMmio64Size)) {
        fMmio64Base = fMmio64Size = 0; /* no fallback: runtime-dependent */
    } else if (!fMmio64Size) {
        IOLog("EdenPCIECAMBridge: DT MMIO64 window has zero size, "
              "ignoring\n");
        fMmio64Base = 0;
    }
    if (!readU64Pair(provider, "pio-reg", &fPioBase, &fPioSize) ||
        !fPioSize) {
        if (noWindowFallback) {
            fPioBase = fPioSize = 0;
            IOLog("EdenPCIECAMBridge: no DT PIO window, "
                  "QEMU virt fallback refused by loader\n");
        } else {
            fPioBase = RAVYN_PIO_FALLBACK_BASE;
            fPioSize = RAVYN_PIO_FALLBACK_SIZE;
            IOLog("EdenPCIECAMBridge: no DT PIO window, using QEMU virt "
                  "fallback base=0x%llx size=0x%llx\n", fPioBase, fPioSize);
        }
    }

    /* DT interrupt-map: repeated {bus, dev, fn, pin, GIC INTID} u64s. */
    {
        OSData *data = OSDynamicCast(OSData,
            provider->getProperty("interrupt-map", gIODTPlane));
        if (!data)
            data = OSDynamicCast(OSData,
                provider->getProperty("interrupt-map"));
        UInt32 dropped = 0;

        if (data && data->getLength() >= 40) {
            const UInt8 *b = (const UInt8 *)data->getBytesNoCopy();
            UInt32 n = data->getLength() / 40;
            UInt32 buses = (UInt32)(fEcamSize >> 20);

            if (buses == 0 || buses > 256)
                buses = 256;
            for (UInt32 i = 0; i < n; i++) {
                UInt64 e[5];

                for (int k = 0; k < 5; k++)
                    e[k] = pairU64(b + i * 40 + k * 8);
                /* Plausible INTx entry only: bus inside the ECAM
                 * window, devfn/pin in PCI range, INTID a GIC
                 * INTID (32..1019). Anything else is dropped
                 * loudly, never programmed into a nub. */
                if (e[0] >= buses || e[1] >= 32 || e[2] >= 8 ||
                    e[3] < 1 || e[3] > 4 || e[4] < 32 || e[4] > 1019) {
                    dropped++;
                    continue;
                }
                if (fIntMapCount >= RAVYN_PCI_INT_MAP_MAX) {
                    dropped++;
                    continue;
                }
                for (int k = 0; k < 5; k++)
                    fIntMap[fIntMapCount][k] = e[k];
                fIntMapCount++;
            }
            if (dropped)
                IOLog("EdenPCIECAMBridge: dropped %u invalid/overflow "
                      "DT interrupt-map entries\n", dropped);
        }
        if (fIntMapCount == 0)
            IOLog("EdenPCIECAMBridge: no usable DT interrupt-map; "
                  "INTx unavailable (drivers poll)\n");
        /* DT string properties import as OSData (see refusal read above). */
        OSObject *ctlObj = provider->getProperty(
            "interrupt-controller-name", gIODTPlane);
        if (!ctlObj)
            ctlObj = provider->getProperty("interrupt-controller-name");
        OSString *ctl = OSDynamicCast(OSString, ctlObj);
        if (ctl) {
            const char *s = ctl->getCStringNoCopy();
            if (s)
                strncpy(fIntControllerName, s, sizeof(fIntControllerName) - 1);
        } else {
            OSData *d = OSDynamicCast(OSData, ctlObj);
            if (d && d->getLength() >= 1) {
                const char *s = (const char *)d->getBytesNoCopy();
                UInt32 n = (UInt32)d->getLength();
                if (n >= sizeof(fIntControllerName))
                    n = (UInt32)sizeof(fIntControllerName) - 1;
                while (n && s[n - 1] == 0)
                    n--;
                if (n) {
                    strncpy(fIntControllerName, s, n);
                    fIntControllerName[n] = 0;
                }
            }
        }
    }

    /* ECAM is device MMIO: the kernel runs with V=P only over RAM, so
     * config space needs an explicit pmap mapping (same pattern as
     * EdenAHCIPort's BAR map). */
    {
        IOMemoryDescriptor *desc = IOMemoryDescriptor::withPhysicalAddress(
            (IOPhysicalAddress)fEcamBase, (IOByteCount)fEcamSize,
            kIODirectionNone | kIOMemoryMapperNone);
        if (!desc)
            return false;
        fEcamMap = desc->map(kIOMapAnywhere);
        desc->release();
        if (!fEcamMap) {
            IOLog("EdenPCIECAMBridge: cannot map ECAM 0x%llx+0x%llx\n",
                  fEcamBase, fEcamSize);
            return false;
        }
        fEcamVirt = (UInt64)(uintptr_t)fEcamMap->getVirtualAddress();
    }

    /* Host bridge must answer on ECAM before we claim buses. An
     * unassigned window reads 0 (round 2/4 evidence) and an absent
     * function reads 0xffffffff, so both are rejected. */
    {
        UInt32 id = ravynRd32(fEcamVirt);
        if (id == 0 || (id & 0xffffu) == 0xffffu) {
            IOLog("EdenPCIECAMBridge: no host bridge at ECAM 0x%llx "
                  "(virt 0x%llx, id=0x%x)\n", fEcamBase, fEcamVirt, id);
            return false;
        }
    }

    /* BAR assignment ranges for IOPCIConfigurator (addHostBridge). */
    if (fMmio32Size)
        addBridgeMemoryRange(fMmio32Base, fMmio32Size, true);
    if (fMmio64Size)
        addBridgePrefetchableMemoryRange(fMmio64Base, fMmio64Size);
    /* No IO range: arm64 has no port-I/O space; IO BARs behind the PIO
     * window are not mapped by IOPCIFamily (A7.md). */

    setProperty("ravyn-pci-ecam-base", fEcamBase, 64);
    setProperty("ravyn-pci-ecam-size", fEcamSize, 64);
    setProperty("ravyn-pci-bus-count", (UInt64)(fEcamSize >> 20), 64);
    setProperty("ravyn-pci-mmio32-base", fMmio32Base, 64);
    setProperty("ravyn-pci-mmio32-size", fMmio32Size, 64);
    setProperty("ravyn-pci-mmio64-base", fMmio64Base, 64);
    setProperty("ravyn-pci-mmio64-size", fMmio64Size, 64);
    setProperty("ravyn-pci-pio-base", fPioBase, 64);
    setProperty("ravyn-pci-pio-size", fPioSize, 64);
    IOLog("EdenPCIECAMBridge: ECAM 0x%llx+0x%llx buses=%llu "
          "MMIO32 0x%llx+0x%llx MMIO64 0x%llx+0x%llx INTmap=%u\n",
          fEcamBase, fEcamSize, fEcamSize >> 20,
          fMmio32Base, fMmio32Size, fMmio64Base, fMmio64Size,
          fIntMapCount);
    return super::configure(provider);
}

void
EdenPCIECAMBridge::free()
{
    if (fLock) {
        IOSimpleLockFree(fLock);
        fLock = NULL;
    }
    OSSafeReleaseNULL(fEcamMap);
    super::free();
}

UInt8 EdenPCIECAMBridge::firstBusNum(void) { return 0; }

UInt8
EdenPCIECAMBridge::lastBusNum(void)
{
    /* Bus range is the ECAM window size in MiB (DT-discovered size;
     * configure rejects anything over the 256 MiB ECAM space).
     * Before configure, or on a zero window, there are no buses. */
    UInt64 buses = fEcamSize >> 20;
    if (buses == 0)
        return 0;
    if (buses > 256)
        buses = 256;
    return (UInt8)(buses - 1);
}

IOPCIAddressSpace
EdenPCIECAMBridge::getBridgeSpace(void)
{
    IOPCIAddressSpace space;
    space.bits = 0;
    return space;
}

IODeviceMemory *
EdenPCIECAMBridge::ioDeviceMemory(void)
{
    return NULL; /* no mapped host IO space on arm64 (see configure) */
}

/* ECAM address for a config access; extended offset bits live in
 * space.es.registerNumExtended (IOPCIDevice::extendedConfigRead32). */
UInt32
EdenPCIECAMBridge::cfgRead32(IOPCIAddressSpace space, UInt8 offset)
{
    UInt32 full = ((UInt32)space.es.registerNumExtended << 8) | offset;
    UInt64 addr = fEcamVirt
        + (((UInt64)space.s.busNum << 20) | ((UInt64)space.s.deviceNum << 15)
           | ((UInt64)space.s.functionNum << 12)) + full;
    return ravynRd32(addr);
}

void
EdenPCIECAMBridge::cfgWrite32(IOPCIAddressSpace space, UInt8 offset, UInt32 data)
{
    UInt32 full = ((UInt32)space.es.registerNumExtended << 8) | offset;
    UInt64 addr = fEcamVirt
        + (((UInt64)space.s.busNum << 20) | ((UInt64)space.s.deviceNum << 15)
           | ((UInt64)space.s.functionNum << 12)) + full;
    ravynWr32(addr, data);
}

UInt32
EdenPCIECAMBridge::configRead32(IOPCIAddressSpace space, UInt8 offset)
{
    IOSimpleLockLock(fLock);
    UInt32 v = cfgRead32(space, offset);
    IOSimpleLockUnlock(fLock);
    return v;
}

void
EdenPCIECAMBridge::configWrite32(IOPCIAddressSpace space, UInt8 offset, UInt32 data)
{
    IOSimpleLockLock(fLock);
    cfgWrite32(space, offset, data);
    IOSimpleLockUnlock(fLock);
}

UInt16
EdenPCIECAMBridge::configRead16(IOPCIAddressSpace space, UInt8 offset)
{
    IOSimpleLockLock(fLock);
    UInt32 v = cfgRead32(space, offset & ~3u);
    IOSimpleLockUnlock(fLock);
    return (UInt16)(v >> ((offset & 2u) * 8));
}

void
EdenPCIECAMBridge::configWrite16(IOPCIAddressSpace space, UInt8 offset, UInt16 data)
{
    IOSimpleLockLock(fLock);
    UInt32 v = cfgRead32(space, offset & ~3u);
    v &= ~(0xffffu << ((offset & 2u) * 8));
    v |= ((UInt32)data << ((offset & 2u) * 8));
    cfgWrite32(space, offset & ~3u, v);
    IOSimpleLockUnlock(fLock);
}

UInt8
EdenPCIECAMBridge::configRead8(IOPCIAddressSpace space, UInt8 offset)
{
    IOSimpleLockLock(fLock);
    UInt32 v = cfgRead32(space, offset & ~3u);
    IOSimpleLockUnlock(fLock);
    return (UInt8)(v >> ((offset & 3u) * 8));
}

void
EdenPCIECAMBridge::configWrite8(IOPCIAddressSpace space, UInt8 offset, UInt8 data)
{
    IOSimpleLockLock(fLock);
    UInt32 v = cfgRead32(space, offset & ~3u);
    v &= ~(0xffu << ((offset & 3u) * 8));
    v |= ((UInt32)data << ((offset & 3u) * 8));
    cfgWrite32(space, offset & ~3u, v);
    IOSimpleLockUnlock(fLock);
}

/* ECAM config scan for one bus. Base IOPCIBridge::probeBus only publishes
 * pre-created DT nubs, so scan here and publishNub() each function the
 * same way the base DT loop does (props -> init -> initializeNub ->
 * capability subset -> publishNub). Secondary buses behind PCIe bridges
 * are not rescanned (A7.md limitation). */
void
EdenPCIECAMBridge::probeBus(IOService *, UInt8 busNum)
{
    UInt32 index = 0;
    for (UInt32 dev = 0; dev < 32; dev++) {
        IOPCIAddressSpace sp0;
        sp0.bits = 0;
        sp0.s.busNum = busNum;
        sp0.s.deviceNum = (unsigned)dev;
        sp0.s.functionNum = 0;
        UInt32 id0 = configRead32(sp0, 0x00);
        if (id0 == 0 || (id0 & 0xffff) == 0xffff)
            continue;
        UInt32 r0c = configRead32(sp0, 0x0c);
        UInt32 maxfn = (r0c & (1u << 23)) ? 8 : 1;
        for (UInt32 fn = 0; fn < maxfn; fn++) {
            IOPCIAddressSpace sp = sp0;
            sp.s.functionNum = (unsigned)fn;
            UInt32 id = fn ? configRead32(sp, 0x00) : id0;
            if (id == 0 || (id & 0xffff) == 0xffff)
                continue;
            UInt32 r08 = configRead32(sp, 0x08);
            UInt32 r2c = configRead32(sp, 0x2c);
            UInt32 vendor = id & 0xffff;
            UInt32 device = id >> 16;
            UInt32 rev = r08 & 0xff;
            UInt32 classCode = (r08 >> 8) & 0xffffff;

            UInt32 subVendor = r2c & 0xffff;
            UInt32 subDevice = r2c >> 16;

            char nameBuf[24];
            snprintf(nameBuf, sizeof(nameBuf), "pci%04x,%04x", vendor, device);

            OSDictionary *props = OSDictionary::withCapacity(10);
            if (!props)
                continue;
            /* Match Apple IOPCIConfigurator: PCI ID/class properties are 4-byte
             * little-endian OSData (CFDataRef in user space), not OSNumber. */
            if (OSString *s = OSString::withCString(nameBuf)) {
                props->setObject("name", s);
                s->release();
            }
            if (OSData *d = OSData::withBytes(&vendor, sizeof(vendor))) {
                props->setObject("vendor-id", d);
                d->release();
            }
            if (OSData *d = OSData::withBytes(&device, sizeof(device))) {
                props->setObject("device-id", d);
                d->release();
            }
            if (OSData *d = OSData::withBytes(&classCode, sizeof(classCode))) {
                props->setObject("class-code", d);
                d->release();
            }
            if (OSData *d = OSData::withBytes(&rev, sizeof(rev))) {
                props->setObject("revision-id", d);
                d->release();
            }
            if (OSData *d = OSData::withBytes(&subVendor, sizeof(subVendor))) {
                props->setObject("subsystem-vendor-id", d);
                d->release();
            }
            if (OSData *d = OSData::withBytes(&subDevice, sizeof(subDevice))) {
                props->setObject("subsystem-id", d);
                d->release();
            }
            IOPCIAddressSpace regSpace = sp;
            regSpace.s.registerNum = 0;
            regSpace.s.space = kIOPCIConfigSpace;
            regSpace.s.reloc = 0;
            regSpace.s.prefetch = 0;
            regSpace.s.t = 0;
            regSpace.s.resv = 0;
            if (OSData *d = OSData::withBytes(&regSpace, 4)) {
                props->setObject("reg", d);
                d->release();
            }

            IOPCIDevice *nub = createNub(props);
            if (!nub) {
                props->release();
                continue;
            }
            if (!nub->init(props)) {
                nub->release();
                props->release();
                continue;
            }
            initializeNub(nub, props);
            props->release();

            /* headerType/power/msi/express capability fields stay zeroed:
             * IOPCIDevice::reserved is protected and only IOPCIBridge is a
             * friend (IOPCIDevice.h:375), so this subclass cannot fill them
             * without touching Apple files. Consequences: PM, MSI and PCIe
             * ASPM stay inert; matching and BAR assignment use the props
             * above. Root mount works via polling (EdenAHCIPort). */

            /* INTx via DT interrupt-map (MSI is a later lane). No entry:
             * leave InterruptLine untouched; drivers such as
             * EdenAHCIPort poll when no interrupt source resolves.
             * The GIC INTID is deliberately NOT written to the PCI
             * InterruptLine byte: that field is a legacy PIC IRQ number,
             * not a GIC INTID. SPI enable/routing needs an arm64
             * IOInterruptController (A1c) plus a pe_gicv3 SPI-enable API
             * (A2e), neither of which exists yet (Docs/arm64/A7.md). */
            {
                UInt32 pin = configRead8(sp, kIOPCIConfigInterruptPin);
                UInt64 intid = 0;
                if (pin >= 1 && pin <= 4 &&
                    lookupIntid(busNum, dev, fn, pin, &intid)) {
                    nub->setProperty("ravyn-pci-intid", intid, 64);
                    if (fIntControllerName[0]) {
                        OSArray *ctls = OSArray::withCapacity(1);
                        OSArray *specs = OSArray::withCapacity(1);
                        if (ctls && specs) {
                            ctls->setObject(OSString::withCString(
                                fIntControllerName));
                            UInt32 spec = (UInt32)intid;
                            specs->setObject(OSData::withBytes(&spec, 4));
                            nub->setProperty(gIOInterruptControllersKey, ctls);
                            nub->setProperty(gIOInterruptSpecifiersKey, specs);
                        }
                        OSSafeReleaseNULL(ctls);
                        OSSafeReleaseNULL(specs);
                    }
                    IOLog("EdenPCIECAMBridge: %s bus%u dev%u fn%u pin%u "
                          "-> GIC INTID %llu\n", nameBuf, busNum, dev, fn,
                          pin, intid);
                }
            }

            publishNub(nub, index++);
            nub->release();
        }
    }
}

#endif /* __arm64__ */
