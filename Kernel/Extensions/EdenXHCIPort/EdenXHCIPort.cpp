/*
 * EdenOS — derived from ravynOS (2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenXHCIPort: minimal xHCI host controller driver + USB Mass Storage
 * (bulk-only transport) enumeration.
 *
 * Copyright (C) 2026 ravynOS Project. All rights reserved.
 * Portions Copyright (c) 2026 The PureDarwin Project.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#include <IOKit/IOLib.h>
#include <IOKit/storage/IOMedia.h>
#include <kern/thread.h>
#include "EdenXHCIPort.h"
#include "EdenXHCIMassStorageDisk.h"
#include "EdenXHCIUSBBus.h"
#include <IOKit/usb/IOUSBDevice.h>

#define super IOService
OSDefineMetaClassAndStructors(EdenXHCIPort, IOService);

#define kAssignedAddrKey "assigned-addresses"
#define kMaxSlotIds 64
#define kMaxPortAttempts 6
#define kTeardownRetryPolls 4
#define kRingTRBs   256   /* TRBs per ring segment, last one reserved for LINK */

#define XHCI_DMA_LOG(name, mem) \
    do { \
        if (mem) XHCI_Log("DMA %-18s virt=%p phys=%016llx len=%llu%s", \
            name, (mem)->getBytesNoCopy(), \
            (unsigned long long)(mem)->getPhysicalAddress(), \
            (unsigned long long)(mem)->getLength(), \
            ((mem)->getPhysicalAddress() > 0xFFFFFFFFULL) ? " above4G" : ""); \
        else XHCI_Log("DMA %-18s <null>", name); \
    } while (0)

#define XHCI_PORT_LOG(where, port) \
    do { \
        UInt32 _sc = portRead32((port), XHCI_PORTSC); \
        XHCI_Log("Port %u %-24s PORTSC=%08x PMSC=%08x LI=%08x CCS=%u PED=%u PP=%u PLS=%u speed=%u rw1c=%08x", \
            (port), where, _sc, portRead32((port), XHCI_PORTPMSC), \
            portRead32((port), XHCI_PORTLI), \
            !!(_sc & XHCI_PORTSC_CCS), !!(_sc & XHCI_PORTSC_PED), \
            !!(_sc & XHCI_PORTSC_PP), XHCI_PORTSC_PLS(_sc), \
            XHCI_PORTSC_SPEED(_sc), _sc & XHCI_PORTSC_RW1CS); \
    } while (0)

#define XHCI_DMA_LOG_ADDR(name, phys, len) \
    do { \
        XHCI_Log("DMA %-18s phys=%016llx len=%llu%s", \
            name, (unsigned long long)(phys), \
            (unsigned long long)(len), ((UInt64)(phys) > 0xFFFFFFFFULL) ? " above4G" : ""); \
    } while (0)

static volatile thread_t gXHCIQuietThread = THREAD_NULL;

/* RAII hold of one slot's EP0 serialization lock. */
struct EdenEp0LockGuard {
    IOLock *lock;
    explicit EdenEp0LockGuard(IOLock *l) : lock(l) {
        if (lock) IOLockLock(lock);
    }
    ~EdenEp0LockGuard() {
        if (lock) IOLockUnlock(lock);
    }
};

void XHCI_Log(const char *fmt, ...)
{
    if (gXHCIQuietThread == current_thread()) return;
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf) - 1, fmt, args);
    va_end(args);
    kprintf("[EdenXHCIPort] %s\n", buf);
}

static IOMemoryMap *
mapUsableBAR(IOPCIDevice *provider, UInt8 reg)
{
    if (!provider) return NULL;
    IODeviceMemory *range = provider->getDeviceMemoryWithRegister(reg);
    if (!range) {
        XHCI_Log("BAR%u has no IODeviceMemory range", (reg - kIOPCIConfigBaseAddress0) / 4);
        return NULL;
    }
    IOByteCount length = range->getLength();
    if (!length) {
        XHCI_Log("BAR%u IODeviceMemory has zero length; skipping provider map",
                (reg - kIOPCIConfigBaseAddress0) / 4);
        return NULL;
    }
    return range->map(kIOMapAnywhere);
}

static bool
mapBARFromAssignedAddresses(IOPCIDevice         * provider,
                            IOMemoryDescriptor ** outDesc,
                            IOMemoryMap        ** outMap)
{
    if (!provider || !outDesc || !outMap) return false;

    OSData *assigned = OSDynamicCast(OSData, provider->copyProperty(kAssignedAddrKey));
    if (!assigned) {
        XHCI_Log("no assigned-addresses property");
        return false;
    }

    const uint32_t kEntrySize = sizeof(IOPCIPhysicalAddress);
    const uint8_t * bytes = (const uint8_t *)assigned->getBytesNoCopy();
    const uint32_t len = (uint32_t)assigned->getLength();

    for (uint32_t off = 0; off + kEntrySize <= len; off += kEntrySize) {
        const IOPCIPhysicalAddress *a = (const IOPCIPhysicalAddress *)(bytes + off);
        const uint8_t reg = a->physHi.s.registerNum;
        uint64_t base0 = ((uint64_t)a->physMid << 32) | a->physLo;
        uint64_t size0 = ((uint64_t)a->lengthHi << 32) | a->lengthLo;
        XHCI_Log("assigned-addresses reg=%u space=%u base=%p size=%llu",
                (reg - kIOPCIConfigBaseAddress0) / 4, a->physHi.s.space,
                (void *)(uintptr_t)base0, (uint64_t)size0);
        if (reg != kIOPCIConfigBaseAddress0)
            continue;
        if (a->physHi.s.space == 1) continue; /* I/O space */

        uint64_t base = base0;
        uint64_t size = size0;
        if (!base || !size) continue;
        if (size < 0x2000) size = 0x2000;

        IOMemoryDescriptor *desc = IOMemoryDescriptor::withPhysicalAddress(
            (IOPhysicalAddress)base, (IOByteCount)size, kIODirectionNone | kIOMemoryMapperNone);
        if (!desc) continue;
        IOMemoryMap *map = desc->map(kIOMapAnywhere);
        if (!map) { desc->release(); continue; }

        *outDesc = desc;
        *outMap = map;
        assigned->release();
        return true;
    }
    assigned->release();
    return false;
}

/* Some firmware (observed with QEMU's qemu-xhci) never sizes/assigns BAR0 at
 * all - it reads back as just the type bits (e.g. 0x00000004: 64-bit MMIO,
 * memory space, zero address). Real PCI BIOS/UEFI normally does this during
 * POST; when it hasn't, do the standard BAR-sizing dance ourselves: disable
 * decode, write all-1s, read back the size mask, then program a real base.
 * Lane X13: that base must come from the host bridge's enumerated MMIO32
 * window (ravyn-pci-mmio32-base/size properties the bridge publishes on
 * itself, EdenPCIECAMBridge.cpp), never a compiled-in address: a guessed
 * base is wrong on any machine whose windows differ. No window discovered
 * (e.g. loader refused windows, lane X12) means refuse, not guess. */
static bool
bridgeMMIO32Window(IOPCIDevice *provider, uint64_t *outBase, uint64_t *outSize)
{
    IORegistryEntry *svc = provider;
    for (int depth = 0; svc && depth < 8; depth++) {
        OSNumber *baseNum = OSDynamicCast(OSNumber,
            svc->getProperty("ravyn-pci-mmio32-base"));
        OSNumber *sizeNum = OSDynamicCast(OSNumber,
            svc->getProperty("ravyn-pci-mmio32-size"));
        if (baseNum && sizeNum) {
            uint64_t b = baseNum->unsigned64BitValue();
            uint64_t s = sizeNum->unsigned64BitValue();
            if (b && s) {
                *outBase = b;
                *outSize = s;
                return true;
            }
        }
        svc = svc->getParentEntry(gIOServicePlane);
    }
    return false;
}

/* Always run the standard BAR-sizing dance (disable decode, write all-1s,
 * read back the size mask, restore) to learn the BAR's real size - needed
 * even when firmware DID assign a real base: real hardware observed with
 * caplen=128/dboff=0x3000/rtsoff=0x2000 needs far more than the 0x2000-byte
 * window we used to hardcode for "already assigned" BARs, and reading/
 * writing the doorbell array past the end of an undersized mapping faults
 * (this is what caused the real-hardware panic in ringDoorbell()). If
 * *outBase is already nonzero on entry, only the size is (re)computed and
 * the existing base is preserved; if it's zero, a new base is chosen and
 * programmed (the QEMU qemu-xhci case, where firmware left BAR0 completely
 * unassigned). */
static bool
sizeAndAssignBAR0(IOPCIDevice *provider, uint64_t *outBase, uint64_t *outSize)
{
    const bool haveBase = (*outBase != 0);
    const uint16_t cmd = provider->configRead16(kIOPCIConfigCommand);
    provider->configWrite16(kIOPCIConfigCommand, cmd & ~(uint16_t)0x2 /* memory space */);

    const uint32_t origBar0 = provider->configRead32(kIOPCIConfigBaseAddress0);
    const uint32_t origBar1 = provider->configRead32(kIOPCIConfigBaseAddress1);
    const bool is64 = (origBar0 & 0x6) == 0x4;

    provider->configWrite32(kIOPCIConfigBaseAddress0, 0xFFFFFFFFU);
    uint32_t sizeMaskLo = provider->configRead32(kIOPCIConfigBaseAddress0);
    uint32_t sizeMaskHi = 0xFFFFFFFFU;
    if (is64) {
        provider->configWrite32(kIOPCIConfigBaseAddress1, 0xFFFFFFFFU);
        sizeMaskHi = provider->configRead32(kIOPCIConfigBaseAddress1);
    }

    uint64_t mask = ((uint64_t)sizeMaskHi << 32) | (sizeMaskLo & ~0xFU);
    uint64_t size = mask ? (~mask + 1) : 0;
    XHCI_Log("BAR0 sizing: is64=%d sizeMaskLo=%08x sizeMaskHi=%08x -> size=0x%llx",
            is64, sizeMaskLo, sizeMaskHi, (unsigned long long)size);

    /* Always restore the original BARs before reprogramming anything
     * origBar0/origBar1 hold the real base when haveBase is true. */
    provider->configWrite32(kIOPCIConfigBaseAddress0, origBar0);
    if (is64) provider->configWrite32(kIOPCIConfigBaseAddress1, origBar1);

    if (!size || size > 0x10000000ULL /* 256MB sanity cap */) {
        provider->configWrite16(kIOPCIConfigCommand, cmd);
        return false;
    }

    uint64_t base = *outBase;
    if (!haveBase) {
        uint64_t winBase = 0, winSize = 0;
        if (!bridgeMMIO32Window(provider, &winBase, &winSize) ||
            size > winSize || (size & (size - 1))) {
            XHCI_Log("BAR0 unassigned and no usable bridge MMIO32 window "
                     "discovered; refusing guessed base");
            provider->configWrite16(kIOPCIConfigCommand, cmd);
            return false;
        }
        /* End of the discovered window, size-aligned: firmware assigns
         * BARs upward from the window start, so the tail is the least
         * likely to collide with an enumerated device. */
        base = (winBase + (winSize - size)) & ~(size - 1);
        if (base < winBase || base + size > winBase + winSize) {
            XHCI_Log("BAR0 size=0x%llx does not fit bridge MMIO32 window "
                     "base=0x%llx size=0x%llx; refusing",
                     (unsigned long long)size,
                     (unsigned long long)winBase,
                     (unsigned long long)winSize);
            provider->configWrite16(kIOPCIConfigCommand, cmd);
            return false;
        }
        XHCI_Log("BAR0 assigning from bridge MMIO32 window base=0x%llx "
                 "size=0x%llx -> base=0x%llx",
                 (unsigned long long)winBase, (unsigned long long)winSize,
                 (unsigned long long)base);
        provider->configWrite32(kIOPCIConfigBaseAddress0, (uint32_t)(base & 0xFFFFFFF0U) | (origBar0 & 0xFU));
        if (is64) provider->configWrite32(kIOPCIConfigBaseAddress1, (uint32_t)(base >> 32));
    }

    provider->configWrite16(kIOPCIConfigCommand, cmd | 0x2 /* memory space */ | 0x4 /* bus master */);

    XHCI_Log("BAR0 %s base=0x%llx size=0x%llx", haveBase ? "sized" : "assigned",
            (unsigned long long)base, (unsigned long long)size);
    *outBase = base;
    *outSize = size;
    return true;
}

static bool
mapBARFromConfig(IOPCIDevice         * provider,
                 IOMemoryDescriptor ** outDesc,
                 IOMemoryMap        ** outMap)
{
    if (!provider || !outDesc || !outMap) return false;
    const uint16_t cmd  = provider->configRead16(kIOPCIConfigCommand);
    const uint32_t bar0 = provider->configRead32(kIOPCIConfigBaseAddress0);
    const uint32_t bar1 = provider->configRead32(kIOPCIConfigBaseAddress1);
    XHCI_Log("config fallback CMD=%04x BAR0=%08x BAR1=%08x", cmd, bar0, bar1);
    uint64_t phys = 0;
    uint64_t size = 0x2000;
    if (!(bar0 & 0x1) && bar0 != 0xffffffffU && (bar0 & ~0xfU)) {
        phys = (uint64_t)(bar0 & ~0xfU);
        if ((bar0 & 0x6) == 0x4) phys |= ((uint64_t)bar1 << 32);
    }
    {
        XHCI_Log("config fallback: %s BAR0, sizing it", phys ? "have" : "no");
        uint64_t base = phys, realSize = 0;
        if (!sizeAndAssignBAR0(provider, &base, &realSize)) {
            XHCI_Log("config fallback: BAR0 sizing failed");
            if (!phys) return false;
            /* Fall back to the hardcoded minimum for an already-assigned BAR
             * whose size we simply couldn't determine. */
        } else {
            phys = base;
            size = realSize;
        }
    }

    IOMemoryDescriptor *desc = IOMemoryDescriptor::withPhysicalAddress(
        (IOPhysicalAddress)phys, (IOByteCount)size, kIODirectionNone | kIOMemoryMapperNone);
    if (!desc) return false;
    IOMemoryMap *map = desc->map(kIOMapAnywhere);
    if (!map) { desc->release(); return false; }
    *outDesc = desc;
    *outMap = map;
    return true;
}

IOService *
EdenXHCIPort::probe(IOService *provider, SInt32 *score)
{
    IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, provider);
    if (!pci) return NULL;
    if (score) *score += 1000;
    return super::probe(provider, score);
}

bool EdenXHCIPort::start(IOService *provider)
{
    fProvider = OSDynamicCast(IOPCIDevice, provider);
    if (!fProvider || !super::start(provider)) return false;

    fProvider->retain();
    fProvider->setMemoryEnable(true);
    fProvider->setBusMasterEnable(true);

    fCmdLock = IOLockAlloc();
    if (!fCmdLock) {
        XHCI_Log("Failed to alloc command lock");
        return false;
    }
    fEventLock = IOLockAlloc();
    if (!fEventLock) {
        XHCI_Log("Failed to alloc event lock");
        return false;
    }
    fBotLock = IOLockAlloc();
    if (!fBotLock) {
        XHCI_Log("Failed to alloc BOT lock");
        return false;
    }
    bzero(fEp0Locks, sizeof(fEp0Locks));
    for (int i = 0; i < 64; i++) {
        fEp0Locks[i] = IOLockAlloc();
        if (!fEp0Locks[i]) {
            XHCI_Log("Failed to alloc EP0 lock %d", i);
            return false;
        }
    }
    fXferQueues = (XferEventQueue *)IOMalloc(64 * 32 * sizeof(XferEventQueue));
    if (!fXferQueues) {
        XHCI_Log("Failed to alloc transfer event queues");
        return false;
    }
    bzero(fXferQueues, 64 * 32 * sizeof(XferEventQueue));
    bzero(fLastXferEvent, sizeof(fLastXferEvent));
    fCmdDonePending = false;

    fWorkLoop = NULL;
    fInterruptSource = NULL;
    fInterruptsEnabled = false;
    fInterruptsMessaged = false;
    fEventWaitLock = NULL;
    fEventWaitChannel = 0;
    fEventSeq = 0;
    fUSBBus = NULL;
    fControllerOrphanedDma = NULL;

    uint16_t vendor = fProvider->configRead16(kIOPCIConfigVendorID);
    uint16_t device = fProvider->configRead16(kIOPCIConfigDeviceID);
    uint32_t classCode = fProvider->configRead32(kIOPCIConfigRevisionID) >> 8;
    XHCI_Log("start provider=%p pci%x,%x pciclass,%06x", provider, vendor, device, classCode);

    fBARMap = mapUsableBAR(fProvider, kIOPCIConfigBaseAddress0);
    if (!fBARMap) mapBARFromAssignedAddresses(fProvider, &fBARDesc, &fBARMap);
    if (!fBARMap) mapBARFromConfig(fProvider, &fBARDesc, &fBARMap);
    if (!fBARMap) {
        XHCI_Log("Failed to map BAR0!");
        return false;
    }

    fCapRegs = (volatile UInt8 *)fBARMap->getVirtualAddress();
    UInt8 capLength = *(volatile UInt8 *)(fCapRegs + XHCI_CAPLENGTH);
    fOpRegs = fCapRegs + capLength;

    UInt32 hcsp1 = capRead32(XHCI_HCSPARAMS1);
    UInt32 hccp1 = capRead32(XHCI_HCCPARAMS1);
    fMaxSlots = XHCI_HCSP1_MAXSLOTS(hcsp1);
    fMaxPorts = XHCI_HCSP1_MAXPORTS(hcsp1);
    fContextSize = XHCI_HCCP1_CSZ(hccp1) ? 64 : 32;

    UInt32 dboff = capRead32(XHCI_DBOFF) & ~0x3U;
    UInt32 rtsoff = capRead32(XHCI_RTSOFF) & ~0x1FU;
    fDBRegs = fCapRegs + dboff;
    fRTRegs = fCapRegs + rtsoff;

    XHCI_Log("caplen=%u maxslots=%u maxports=%u ctxsize=%u dboff=%x rtsoff=%x",
            capLength, fMaxSlots, fMaxPorts, fContextSize, dboff, rtsoff);
    XHCI_Log("HCSPARAMS1=%08x HCCPARAMS1=%08x AC64=%u CSZ=%u xECP=%x",
            hcsp1, hccp1, XHCI_HCCP1_AC64(hccp1), XHCI_HCCP1_CSZ(hccp1),
            XHCI_HCCP1_XECP(hccp1));
    XHCI_Log("HCSPARAMS2=%08x HCSPARAMS3=%08x HCCPARAMS2=%08x PAGESIZE=%08x",
            capRead32(XHCI_HCSPARAMS2), capRead32(XHCI_HCSPARAMS3),
            capRead32(XHCI_HCCPARAMS2), opRead32(XHCI_PAGESIZE));

    if (fContextSize != 32) {
        /* 64-byte contexts (CSZ=1) need every context-array struct doubled up;
         * not implemented - bail cleanly rather than corrupt DMA memory. */
        XHCI_Log("64-byte contexts not supported, refusing to attach");
        return false;
    }

    claimBIOSOwnership();

    if (!resetController()) {
        XHCI_Log("controller reset failed");
        return false;
    }
    XHCI_Log("checkpoint after resetController: USBCMD=%08x USBSTS=%08x",
            opRead32(XHCI_USBCMD), opRead32(XHCI_USBSTS));

    parseExtendedCapabilities();

    if (!setupDCBAA() || !setupCommandRing() || !setupEventRing()) {
        XHCI_Log("ring/DCBAA setup failed");
        return false;
    }
    XHCI_Log("checkpoint after ring/DCBAA setup: USBCMD=%08x USBSTS=%08x",
            opRead32(XHCI_USBCMD), opRead32(XHCI_USBSTS));

    /* Scan PCI interrupt indices: IOPCIBridge resolves legacy INTx at index 0
     * and MSI/MSI-X at index 1+ (msiDefault == false). Prefer a messaged
     * interrupt (MSI/MSI-X) when present; fall back to legacy INTx otherwise.
     * waitTransferEvent() stays on adaptive polling until at least one real IRQ
     * has fired (fEventSeq > 0), so silent/unrouted IRQs never stall I/O. */
    fEventWaitLock = IOLockAlloc();
    fWorkLoop = fEventWaitLock ? IOWorkLoop::workLoop() : NULL;
    if (fWorkLoop) {
        int chosenIdx = -1;
        bool chosenMessaged = false;
        for (int idx = 0; idx < 8; idx++) {
            int type = 0;
            if (fProvider->getInterruptType(idx, &type) != kIOReturnSuccess)
                continue;
            if (type & kIOInterruptTypePCIMessaged) {
                chosenIdx = idx;
                chosenMessaged = true;
                break;
            }
            if (chosenIdx < 0)
                chosenIdx = idx;
        }
        if (chosenIdx >= 0) {
            fInterruptSource = IOInterruptEventSource::interruptEventSource(
                this, &EdenXHCIPort::interruptOccurredStatic, fProvider, chosenIdx);
            if (fInterruptSource && fWorkLoop->addEventSource(fInterruptSource) == kIOReturnSuccess) {
                fInterruptSource->enable();
                opWrite32(XHCI_USBCMD, opRead32(XHCI_USBCMD) | XHCI_USBCMD_INTE);
                fInterruptsEnabled = true;
                fInterruptsMessaged = chosenMessaged;
                XHCI_Log("using %s interrupt (source %d)",
                         chosenMessaged ? "MSI" : "legacy INTx", chosenIdx);
            } else {
                if (fInterruptSource) { fInterruptSource->release(); fInterruptSource = NULL; }
                XHCI_Log("interrupt registration failed (source %d), event ring stays polling-only",
                         chosenIdx);
            }
        } else {
            XHCI_Log("no PCI interrupt source available, event ring stays polling-only");
        }
    }

    /* CONFIG.MaxSlotsEn */
    opWrite32(XHCI_CONFIG, fMaxSlots < kMaxSlotIds ? fMaxSlots : kMaxSlotIds - 1);
    XHCI_Log("checkpoint after CONFIG write: USBCMD=%08x USBSTS=%08x",
            opRead32(XHCI_USBCMD), opRead32(XHCI_USBSTS));

    /* Run */
    opWrite32(XHCI_USBCMD, opRead32(XHCI_USBCMD) | XHCI_USBCMD_RS);
    XHCI_Log("checkpoint after RS write: USBCMD=%08x USBSTS=%08x",
            opRead32(XHCI_USBCMD), opRead32(XHCI_USBSTS));

    bzero(fMSC, sizeof(fMSC));
    bzero(fDiskNubs, sizeof(fDiskNubs));
    bzero(fUSBDevices, sizeof(fUSBDevices));
    bzero(fIntrIn, sizeof(fIntrIn));
    bzero(fSlots, sizeof(fSlots));
    bzero(fHubs, sizeof(fHubs));
    /* 0xFF = unassigned; 0 is a valid root port number. */
    memset(fSlotRootPort, 0xFF, sizeof(fSlotRootPort));
    bzero(fSlotParentHub, sizeof(fSlotParentHub));
    bzero(fSlotParentPort, sizeof(fSlotParentPort));
    bzero(fSlotRouteString, sizeof(fSlotRouteString));
    bzero(fPortOccupied, sizeof(fPortOccupied));
    bzero(fPortFailures, sizeof(fPortFailures));
    bzero(fPortRetryWait, sizeof(fPortRetryWait));
    bzero(fXferActive, sizeof(fXferActive));
    bzero(fAbortRequested, sizeof(fAbortRequested));
    bzero(fSlotGoingAway, sizeof(fSlotGoingAway));
    bzero(fSlotTeardownPending, sizeof(fSlotTeardownPending));
    bzero(fSlotTeardownRetryWait, sizeof(fSlotTeardownRetryWait));
    bzero(fSlotToken, sizeof(fSlotToken));
    fSlotTokenCounter = 0;

    fUSBBus = OSTypeAlloc(EdenXHCIUSBBus);
    if (fUSBBus && !fUSBBus->initWithPort(this)) {
        fUSBBus->release();
        fUSBBus = NULL;
    }
    if (!fUSBBus)
        XHCI_Log("failed to create EdenXHCIUSBBus - generic USB devices (composite etc) won't be published");

    scanPorts();

    XHCI_Log("start complete");
    registerService();

    fHotplugRunning = true;
    thread_t hpThread = THREAD_NULL;
    if (kernel_thread_start((thread_continue_t)&EdenXHCIPort::hotplugThread, this, &hpThread) == KERN_SUCCESS) {
        thread_deallocate(hpThread);
    } else {
        XHCI_Log("failed to start hotplug poll thread");
        fHotplugRunning = false;
    }
    return true;
}

void EdenXHCIPort::stop(IOService *provider)
{
    fHotplugRunning = false;
    if (fInterruptSource)
        fInterruptSource->disable();
    if (fOpRegs)
        resetController();
    super::stop(provider);
}

void EdenXHCIPort::free()
{
    releaseAllOrphanedDmaBuffers();
    for (int i = 0; i < 16; i++) {
        if (fDiskNubs[i]) { fDiskNubs[i]->release(); fDiskNubs[i] = NULL; }
    }
    for (int i = 0; i < 64; i++) {
        if (fUSBDevices[i]) { fUSBDevices[i]->release(); fUSBDevices[i] = NULL; }
    }
    for (int slot = 0; slot < 64; slot++) {
        for (int ep = 0; ep < 16; ep++) {
            if (fIntrIn[slot][ep].reportMem) {
                fIntrIn[slot][ep].reportMem->release();
                fIntrIn[slot][ep].reportMem = NULL;
            }
        }
        if (fHubs[slot].statusBuf) {
            fHubs[slot].statusBuf->release();
            fHubs[slot].statusBuf = NULL;
        }
    }
    if (fWorkLoop && fInterruptSource)
        fWorkLoop->removeEventSource(fInterruptSource);
    if (fInterruptSource) { fInterruptSource->release(); fInterruptSource = NULL; }
    if (fWorkLoop) { fWorkLoop->release(); fWorkLoop = NULL; }
    if (fEventWaitLock) { IOLockFree(fEventWaitLock); fEventWaitLock = NULL; }
    if (fUSBBus) { fUSBBus->release(); fUSBBus = NULL; }

    if (fCmdLock) { IOLockFree(fCmdLock); fCmdLock = NULL; }
    if (fEventLock) { IOLockFree(fEventLock); fEventLock = NULL; }
    if (fBotLock) { IOLockFree(fBotLock); fBotLock = NULL; }
    for (int i = 0; i < 64; i++) {
        if (fEp0Locks[i]) { IOLockFree(fEp0Locks[i]); fEp0Locks[i] = NULL; }
    }
    if (fXferQueues) { IOFree(fXferQueues, 64 * 32 * sizeof(XferEventQueue)); fXferQueues = NULL; }
    if (fBARMap) { fBARMap->release(); fBARMap = NULL; }
    if (fBARDesc) { fBARDesc->release(); fBARDesc = NULL; }
    if (fProvider) { fProvider->release(); fProvider = NULL; }
    super::free();
}

bool EdenXHCIPort::resetController()
{
    /* Stop if running. */
    if (!(opRead32(XHCI_USBSTS) & XHCI_USBSTS_HCH)) {
        opWrite32(XHCI_USBCMD, opRead32(XHCI_USBCMD) & ~XHCI_USBCMD_RS);
        for (int i = 0; i < 2000 && !(opRead32(XHCI_USBSTS) & XHCI_USBSTS_HCH); i++)
            IOSleep(1);
    }

    opWrite32(XHCI_USBCMD, opRead32(XHCI_USBCMD) | XHCI_USBCMD_HCRST);
    for (int i = 0; i < 2000; i++) {
        if (!(opRead32(XHCI_USBCMD) & XHCI_USBCMD_HCRST) &&
            !(opRead32(XHCI_USBSTS) & XHCI_USBSTS_CNR)) {
            releaseAllOrphanedDmaBuffers();
            return true;
        }
        IOSleep(1);
    }
    XHCI_Log("reset timed out USBCMD=%08x USBSTS=%08x", opRead32(XHCI_USBCMD), opRead32(XHCI_USBSTS));
    return false;
}

void EdenXHCIPort::claimBIOSOwnership()
{
    UInt32 hccp1 = capRead32(XHCI_HCCPARAMS1);
    UInt32 off = XHCI_HCCP1_XECP(hccp1) * 4;

    for (int guard = 0; guard < 64 && off > 0 && off < 0x10000; guard++) {
        UInt32 cap = *(volatile UInt32 *)(fCapRegs + off);
        UInt32 id = XHCI_XECP_ID(cap);
        UInt32 next = XHCI_XECP_NEXT(cap);

        if (id == XHCI_XECP_ID_LEGACY_SUPPORT) {
            volatile UInt32 *legSup = (volatile UInt32 *)(fCapRegs + off);
            volatile UInt32 *legCtl = (volatile UInt32 *)(fCapRegs + off + XHCI_LEGACY_CONTROL_STATUS);
            UInt32 before = *legSup;

            XHCI_Log("Legacy Support cap at %x before=%08x ctl=%08x", off, before, *legCtl);
            *legSup = before | XHCI_LEGACY_OS_OWNED;
            for (int i = 0; i < 1000; i++) {
                UInt32 now = *legSup;
                if ((now & XHCI_LEGACY_OS_OWNED) && !(now & XHCI_LEGACY_BIOS_OWNED)) {
                    break;
                }
                IOSleep(1);
            }

            /* Disable legacy SMI sources after handoff. Controllers generally
             * ignore this once BIOS Owned is clear, but leaving them armed can
             * keep firmware in the path on some PCs. */
            *legCtl = 0;
            XHCI_Log("Legacy Support cap after=%08x ctl=%08x", *legSup, *legCtl);
        }

        if (!next) break;
        off += next * 4;
    }
}

void EdenXHCIPort::parseExtendedCapabilities()
{
    for (UInt32 i = 0; i < 64; i++) { fPortMajorRev[i] = 0; fPairedPort[i] = 0xFF; }

    UInt32 hccp1 = capRead32(XHCI_HCCPARAMS1);
    UInt32 xecpWords = XHCI_HCCP1_XECP(hccp1);
    if (!xecpWords) {
        XHCI_Log("no Extended Capabilities list; falling back to PORTSC.Speed guesses for port pairing");
        return;
    }

    /* Extended Capabilities are relative to the MMIO base (fCapRegs), NOT
     * CAPLENGTH-relative like the operational registers. */
    UInt32 off = xecpWords * 4;
    UInt8  usb2Ports[64]; UInt32 nUsb2 = 0;
    UInt8  usb3Ports[64]; UInt32 nUsb3 = 0;

    for (int guard = 0; guard < 64 && off > 0 && off < 0x10000; guard++) {
        UInt32 dw0 = *(volatile UInt32 *)(fCapRegs + off);
        UInt32 id = XHCI_XECP_ID(dw0);
        UInt32 next = XHCI_XECP_NEXT(dw0);

        if (id == XHCI_XECP_ID_SUPPORTED_PROTOCOL) {
            UInt32 dw2 = *(volatile UInt32 *)(fCapRegs + off + 8);
            UInt32 majorRev = XHCI_SP_MAJOR_REV(dw0);
            UInt32 portOffset = XHCI_SP_PORT_OFFSET(dw2); /* 1-based */
            UInt32 portCount = XHCI_SP_PORT_COUNT(dw2);
            XHCI_Log("Extended Cap: Supported Protocol major=%u ports=[%u..%u]",
                    majorRev, portOffset, portOffset + portCount - 1);
            for (UInt32 p = portOffset; p < portOffset + portCount && p <= 64; p++) {
                UInt32 idx0 = p - 1; /* 0-based */
                if (idx0 >= 64) continue;
                fPortMajorRev[idx0] = (UInt8)majorRev;
                if (majorRev == 2 && nUsb2 < 64) usb2Ports[nUsb2++] = (UInt8)idx0;
                else if (majorRev == 3 && nUsb3 < 64) usb3Ports[nUsb3++] = (UInt8)idx0;
            }
        }

        if (!next) break;
        off += next * 4;
    }

    /* No explicit per-port pairing field exists in the generic Supported
     * Protocol structure. Keep a best-effort positional companion map for
     * diagnostics, but do not let it suppress scanning either protocol
     * view: real USB3 hubs usually expose a SuperSpeed hub and a separate
     * USB2 companion hub. The Realtek hub on Gemini Lake reports USB3
     * ports [10..16] and USB2 ports [1..9]; the boot stick can be visible
     * only through the USB2 view even while the SuperSpeed hub is present. */
    if (nUsb2 == nUsb3 && nUsb2 > 0) {
        for (UInt32 i = 0; i < nUsb2; i++) {
            fPairedPort[usb2Ports[i]] = usb3Ports[i];
            fPairedPort[usb3Ports[i]] = usb2Ports[i];
            XHCI_Log("Paired port %u (USB2) <-> port %u (USB3)", usb2Ports[i], usb3Ports[i]);
        }
    } else if (nUsb2 > 0 || nUsb3 > 0) {
        XHCI_Log("USB2 (%u) / USB3 (%u) root-port counts differ; scanning protocol views independently",
                nUsb2, nUsb3);
    }
}

bool EdenXHCIPort::setupDCBAA()
{
    UInt64 mask = 0xFFFFFFFFFFFFFFFFULL;
    fDCBAAMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        (fMaxSlots + 1) * sizeof(UInt64), mask);
    if (!fDCBAAMem) return false;
    fDCBAA = (volatile UInt64 *)fDCBAAMem->getBytesNoCopy();
    bzero((void *)fDCBAA, (fMaxSlots + 1) * sizeof(UInt64));
    XHCI_DMA_LOG("DCBAA", fDCBAAMem);
    opWrite64(XHCI_DCBAAP, fDCBAAMem->getPhysicalAddress());
    XHCI_Log("DCBAAP programmed=%016llx readback=%016llx",
            (unsigned long long)fDCBAAMem->getPhysicalAddress(),
            (unsigned long long)opRead64(XHCI_DCBAAP));

    /* Scratchpad buffers: real xHCI silicon almost always needs some pages
     * of controller-owned working memory (unlike QEMU's emulated xHCI,
     * which never asked for any and let this go unnoticed). If
     * HCSPARAMS2.Max Scratchpad Buffers is nonzero, DCBAA[0] must point at
     * an array of that many page-sized buffers' physical addresses before
     * the controller can process any command; skipping it is exactly why
     * ringing the doorbell for the very first command (Enable Slot) halted
     * the controller with USBSTS.HSE on real hardware while working fine
     * under QEMU. */
    UInt32 hcsp2 = capRead32(XHCI_HCSPARAMS2);
    UInt32 maxScratchHi = (hcsp2 >> 21) & 0x1F;
    UInt32 maxScratchLo = (hcsp2 >> 27) & 0x1F;
    UInt32 maxScratchpadBufs = (maxScratchHi << 5) | maxScratchLo;
    XHCI_Log("HCSPARAMS2=%08x maxScratchpadBufs=%u", hcsp2, maxScratchpadBufs);
    if (maxScratchpadBufs > 32) {
        XHCI_Log("maxScratchpadBufs %u exceeds fixed array size, capping at 32", maxScratchpadBufs);
        maxScratchpadBufs = 32;
    }

    if (maxScratchpadBufs > 0) {
        fScratchpadArrayMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
            maxScratchpadBufs * sizeof(UInt64), mask);
        if (!fScratchpadArrayMem) return false;
        XHCI_DMA_LOG("scratchArray", fScratchpadArrayMem);
        volatile UInt64 *scratchArray = (volatile UInt64 *)fScratchpadArrayMem->getBytesNoCopy();
        bzero((void *)scratchArray, maxScratchpadBufs * sizeof(UInt64));

        for (UInt32 i = 0; i < maxScratchpadBufs; i++) {
            IOBufferMemoryDescriptor *buf = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
                kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut, 0x1000, mask);
            if (!buf) return false;
            bzero((void *)buf->getBytesNoCopy(), 0x1000);
            scratchArray[i] = buf->getPhysicalAddress();
            fScratchpadBufMem[i] = buf;
            if (i < 4 || i + 1 == maxScratchpadBufs) {
                XHCI_Log("scratch[%u]=%016llx%s", i,
                        (unsigned long long)scratchArray[i],
                        (scratchArray[i] > 0xFFFFFFFFULL) ? " above4G" : "");
            }
        }
        fDCBAA[0] = fScratchpadArrayMem->getPhysicalAddress();
        XHCI_Log("DCBAA[0] scratch array=%016llx",
                (unsigned long long)fDCBAA[0]);
    }
    return true;
}

bool EdenXHCIPort::allocRing(IOBufferMemoryDescriptor **outMem, volatile XHCITRB **outVirt, UInt32 trbCount)
{
    UInt64 mask = 0xFFFFFFFFFFFFFFFFULL;
    IOBufferMemoryDescriptor *mem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        trbCount * sizeof(XHCITRB), mask);
    if (!mem) return false;
    volatile XHCITRB *virt = (volatile XHCITRB *)mem->getBytesNoCopy();
    bzero((void *)virt, trbCount * sizeof(XHCITRB));
    *outMem = mem;
    *outVirt = virt;
    return true;
}

bool EdenXHCIPort::setupCommandRing()
{
    if (!allocRing(&fCmdRingMem, &fCmdRing, kRingTRBs)) return false;
    if (!fCmdRingMem || !fCmdRing) return false;
    XHCI_DMA_LOG("cmdRing", fCmdRingMem);
    fCmdRingEnqueue = 0;
    fCmdRingCycle = 1;

    /* Link the last TRB back to TRB 0, toggle cycle. */
    UInt64 base = fCmdRingMem->getPhysicalAddress();
    fCmdRing[kRingTRBs - 1].param = base;
    fCmdRing[kRingTRBs - 1].status = 0;
    fCmdRing[kRingTRBs - 1].control = TRB_SET_TYPE(TRB_TYPE_LINK) | TRB_TC | TRB_CYCLE;

    opWrite64(XHCI_CRCR, (base & ~0xFULL) | XHCI_CRCR_RCS);
    XHCI_Log("CRCR programmed=%016llx readback=%016llx link[param=%016llx control=%08x]",
            (unsigned long long)((base & ~0xFULL) | XHCI_CRCR_RCS),
            (unsigned long long)opRead64(XHCI_CRCR),
            (unsigned long long)fCmdRing[kRingTRBs - 1].param,
            fCmdRing[kRingTRBs - 1].control);
    return true;
}

bool EdenXHCIPort::setupEventRing()
{
    if (!allocRing(&fEventRingMem, &fEventRing, kRingTRBs)) return false;
    XHCI_DMA_LOG("eventRing", fEventRingMem);
    fEventRingDequeue = 0;
    fEventRingCycle = 1;

    UInt64 mask = 0xFFFFFFFFFFFFFFFFULL;
    fERSTMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut, 16, mask);
    if (!fERSTMem) return false;
    XHCI_DMA_LOG("ERST", fERSTMem);
    volatile UInt32 *erst = (volatile UInt32 *)fERSTMem->getBytesNoCopy();
    UInt64 ringBase = fEventRingMem->getPhysicalAddress();
    erst[0] = (UInt32)(ringBase & 0xFFFFFFFFU);
    erst[1] = (UInt32)(ringBase >> 32);
    erst[2] = kRingTRBs;
    erst[3] = 0;

    rtWrite32(XHCI_RT_IR0 + XHCI_IR_ERSTSZ, 1);
    rtWrite64(XHCI_RT_IR0 + XHCI_IR_ERDP, ringBase);
    rtWrite64(XHCI_RT_IR0 + XHCI_IR_ERSTBA, fERSTMem->getPhysicalAddress());
    XHCI_Log("ERST entry base=%016llx size=%u ERSTBA=%016llx ERDP=%016llx",
            (unsigned long long)ringBase, kRingTRBs,
            (unsigned long long)rtRead64(XHCI_RT_IR0 + XHCI_IR_ERSTBA),
            (unsigned long long)rtRead64(XHCI_RT_IR0 + XHCI_IR_ERDP));

    /* IMAN.IE (Interrupter Enable) is only supposed to gate the actual
     * interrupt/MSI signal per spec, not whether the xHC queues events at
     * all, but we're polling (no ISR registered, and USBCMD.INTE stays 0
     * so this can't actually assert a system interrupt line) and it costs
     * nothing to set it in case some real silicon ties event posting to it
     * more strictly than the spec requires. */
    rtWrite32(XHCI_RT_IR0 + XHCI_IR_IMAN, XHCI_IMAN_IE);
    return true;
}

void EdenXHCIPort::pushTRB(volatile XHCITRB *ring, UInt32 &enqueue, UInt8 &cycle, UInt32 ringSizeTRBs,
                            UInt64 param, UInt32 status, UInt32 control)
{
    ring[enqueue].param = param;
    ring[enqueue].status = status;
    /* Ensure param and status are visible in DMA memory before flipping Cycle bit (ARM64). */
    __sync_synchronize();
    ring[enqueue].control = control | (cycle ? TRB_CYCLE : 0);
    enqueue++;
    if (enqueue == ringSizeTRBs - 1) {
        /* LINK TRB sits at ringSizeTRBs-1; toggle our own cycle and loop. */
        __sync_synchronize();
        ring[enqueue].control = (ring[enqueue].control & ~TRB_CYCLE) | (cycle ? TRB_CYCLE : 0);
        enqueue = 0;
        cycle ^= 1;
    }
    __sync_synchronize();
}

void EdenXHCIPort::interruptOccurredStatic(OSObject *owner, IOInterruptEventSource *sender, int count)
{
    EdenXHCIPort *self = OSDynamicCast(EdenXHCIPort, owner);
    if (!self)
        return;
    self->interruptOccurred(sender, count);
}

void EdenXHCIPort::interruptOccurred(IOInterruptEventSource *sender, int count)
{
    /* xHCI 1.2 §4.17.5: clear USBSTS.EINT (RW1C) and IMAN.IP (RW1C) so both
     * legacy level-triggered INTx and MSI/MSI-X can re-arm cleanly. */
    UInt32 usbsts = opRead32(XHCI_USBSTS);
    if (usbsts & XHCI_USBSTS_EINT)
        opWrite32(XHCI_USBSTS, XHCI_USBSTS_EINT);

    UInt32 iman = rtRead32(XHCI_RT_IR0 + XHCI_IR_IMAN);
    rtWrite32(XHCI_RT_IR0 + XHCI_IR_IMAN, iman);

    serviceEventRing();

    if (fEventWaitLock) {
        IOLockLock(fEventWaitLock);
        fEventSeq++;
        IOLockWakeup(fEventWaitLock, &fEventWaitChannel, false);
        IOLockUnlock(fEventWaitLock);
    }
}

void EdenXHCIPort::serviceEventRing()
{
    /* Sole consumer of the event ring. Drains every currently-available
     * event and files each completion into the per-(slot,DCI) transfer table
     * or the command-completion slot, so concurrent waiters (disk I/O + the
     * keyboard poll thread) never consume and discard each other's events. */
    IOLockLock(fEventLock);
    for (;;) {
        UInt32 evControl = fEventRing[fEventRingDequeue].control;
        if ((evControl & TRB_CYCLE) != (fEventRingCycle ? TRB_CYCLE : 0))
            break; /* ring empty (cycle bit doesn't match producer) */
        /* Acquire barrier: read evParam/evStatus only after observing producer Cycle bit. */
        __sync_synchronize();
        UInt64 evParam   = fEventRing[fEventRingDequeue].param;
        UInt32 evStatus  = fEventRing[fEventRingDequeue].status;

        UInt32 type = TRB_TYPE(evControl);
        if (type == TRB_TYPE_CMD_COMPLETION) {
            fCmdDoneParam   = evParam;
            fCmdDoneCC      = TRB_CC(evStatus);
            fCmdDoneSlot    = TRB_GET_SLOT(evControl);
            fCmdDonePending = true;
        } else if (type == TRB_TYPE_TRANSFER_EVENT) {
            UInt32 slot = TRB_GET_SLOT(evControl);
            UInt32 dci  = (evControl >> 16) & 0x1F; /* Endpoint ID field */
            if (slot < 64 && dci < 32 && fXferQueues) {
                XferEvent ev;
                ev.param   = evParam;
                ev.status  = evStatus;
                ev.control = evControl;
                ev.cc      = TRB_CC(evStatus);
                fLastXferEvent[slot][dci] = ev;

                XferEventQueue &q = fXferQueues[slot * 32 + dci];
                if (q.count >= kXferEventQueueCap) {
                    q.head = (UInt8)((q.head + 1) % kXferEventQueueCap);
                    q.count--;
                }
                UInt8 tail = (UInt8)((q.head + q.count) % kXferEventQueueCap);
                q.entries[tail] = ev;
                q.count++;
            }
        }

        fEventRingDequeue++;
        if (fEventRingDequeue == kRingTRBs) { fEventRingDequeue = 0; fEventRingCycle ^= 1; }
        /* ERDP.EHB (Event Handler Busy, bit3) must be explicitly written as 1
         * to acknowledge the event; real hardware stops posting new events
         * until it's cleared (QEMU didn't enforce this). */
        UInt64 newErdp = fEventRingMem->getPhysicalAddress() + fEventRingDequeue * sizeof(XHCITRB);
        rtWrite64(XHCI_RT_IR0 + XHCI_IR_ERDP, (newErdp & ~0xFULL) | XHCI_ERDP_EHB);
    }
    IOLockUnlock(fEventLock);
}

void EdenXHCIPort::clearTransferEvents(UInt32 slotId, UInt32 dci)
{
    if (slotId >= 64 || dci >= 32 || !fEventLock)
        return;
    IOLockLock(fEventLock);
    if (fXferQueues) {
        fXferQueues[slotId * 32 + dci].head = 0;
        fXferQueues[slotId * 32 + dci].count = 0;
    }
    bzero(&fLastXferEvent[slotId][dci], sizeof(fLastXferEvent[slotId][dci]));
    IOLockUnlock(fEventLock);
}

bool EdenXHCIPort::dequeueTransferEvent(UInt32 slotId, UInt32 dci, XferEvent *outEv)
{
    if (slotId >= 64 || dci >= 32 || !fEventLock || !fXferQueues)
        return false;
    IOLockLock(fEventLock);
    XferEventQueue &q = fXferQueues[slotId * 32 + dci];
    bool found = (q.count > 0);
    if (found) {
        if (outEv)
            *outEv = q.entries[q.head];
        q.head = (UInt8)((q.head + 1) % kXferEventQueueCap);
        q.count--;
    }
    IOLockUnlock(fEventLock);
    return found;
}

UInt32 EdenXHCIPort::drainTransferEvents(UInt32 slotId, UInt32 dci,
                                         XferEvent *outBuf, UInt32 maxOut)
{
    if (slotId >= 64 || dci >= 32 || !fEventLock)
        return 0;
    serviceEventRing();
    UInt32 copied = 0;
    IOLockLock(fEventLock);
    if (fXferQueues) {
        XferEventQueue &q = fXferQueues[slotId * 32 + dci];
        while (q.count > 0) {
            if (outBuf && copied < maxOut)
                outBuf[copied++] = q.entries[q.head];
            q.head = (UInt8)((q.head + 1) % kXferEventQueueCap);
            q.count--;
        }
    }
    IOLockUnlock(fEventLock);
    return copied;
}

bool EdenXHCIPort::evaluateNormalStopEvents(const TRBInfo *trbs, UInt32 trbCount,
                                            UInt64 lastTRBPhys, UInt32 reqLen,
                                            const XferEvent *events, UInt32 eventCount,
                                            bool priorShort, UInt64 priorShortTRB,
                                            UInt32 priorShortRes, UInt32 *outActual)
{
    if (outActual) *outActual = 0;

    bool sawShort = priorShort;
    UInt64 shortTRB = priorShortTRB;
    UInt32 shortRes = priorShortRes;
    bool completed = false;
    UInt32 completedActual = 0;
    UInt32 partialActual = 0;

    for (UInt32 e = 0; e < eventCount; e++) {
        const XferEvent &ev = events[e];
        UInt32 res = ev.status & 0xFFFFFFU;

        if (ev.cc == TRB_CC_SHORT_PACKET) {
            for (UInt32 i = 0; i < trbCount; i++) {
                if (trbs[i].phys == ev.param) {
                    if (!sawShort) {
                        sawShort = true;
                        shortTRB = ev.param;
                        shortRes = res;
                    }
                    UInt32 gotInTrb = (shortRes <= trbs[i].len) ? (trbs[i].len - shortRes) : 0;
                    completed = true;
                    completedActual = trbs[i].off + gotInTrb;
                    break;
                }
            }
            if (!completed && ev.param == lastTRBPhys) {
                completed = true;
                completedActual = (res <= reqLen) ? (reqLen - res) : 0;
            }
        } else if (ev.cc == TRB_CC_SUCCESS && ev.param == lastTRBPhys) {
            completed = true;
            if (sawShort) {
                bool matched = false;
                for (UInt32 i = 0; i < trbCount; i++) {
                    if (trbs[i].phys == shortTRB) {
                        UInt32 gotInTrb = (shortRes <= trbs[i].len) ? (trbs[i].len - shortRes) : 0;
                        completedActual = trbs[i].off + gotInTrb;
                        matched = true;
                        break;
                    }
                }
                if (!matched)
                    completedActual = (res <= reqLen) ? (reqLen - res) : 0;
            } else {
                completedActual = (res <= reqLen) ? (reqLen - res) : 0;
            }
        } else if (ev.cc == TRB_CC_STOPPED_SHORT_PACKET) {
            /* xHCI §4.6.9 / §6.4.2.1: TRB Transfer Length carries EDTLA (bytes
             * transferred). Only meaningful if the event belongs to the current
             * TD; a stale event proves nothing about this TD. */
            bool inTd = false;
            for (UInt32 i = 0; i < trbCount; i++) {
                if (trbs[i].phys == ev.param) {
                    inTd = true;
                    break;
                }
            }
            if (inTd)
                partialActual = (res <= reqLen) ? res : reqLen;
        } else if (ev.cc == TRB_CC_STOPPED) {
            bool matched = false;
            for (UInt32 i = 0; i < trbCount; i++) {
                if (trbs[i].phys == ev.param) {
                    UInt32 gotInTrb = (res <= trbs[i].len) ? (trbs[i].len - res) : 0;
                    partialActual = trbs[i].off + gotInTrb;
                    matched = true;
                    break;
                }
            }
            /* A STOPPED event for a TRB not in the current TD proves nothing
             * about how many bytes this TD transferred: leave partialActual
             * (0, or the bytes already proven by an earlier event) untouched
             * instead of reporting the full request length. */
            if (!matched)
                ; /* no-op: keep partialActual as-is */
        }
    }

    if (completed) {
        if (completedActual > reqLen) completedActual = reqLen;
        if (outActual) *outActual = completedActual;
        return true;
    }
    if (partialActual == 0 && sawShort) {
        for (UInt32 i = 0; i < trbCount; i++) {
            if (trbs[i].phys == shortTRB) {
                UInt32 gotInTrb = (shortRes <= trbs[i].len) ? (trbs[i].len - shortRes) : 0;
                partialActual = trbs[i].off + gotInTrb;
                break;
            }
        }
    }
    if (partialActual > reqLen) partialActual = reqLen;
    if (outActual) *outActual = partialActual;
    return false;
}

bool EdenXHCIPort::doCommand(UInt64 param, UInt32 status, UInt32 controlNoCycle,
                              UInt8 *outCC, UInt32 *outSlotId, UInt64 timeoutMs)
{
    IOLockLock(fCmdLock);

    /* Physical address of the TRB we're about to enqueue, so we can confirm
     * a Command Completion Event actually belongs to THIS command (its
     * param field is the Command TRB Pointer) rather than blindly accepting
     * the first completion we see. Without this, a stray late completion
     * for an earlier timed-out command gets misattributed to whichever
     * command asks next - observed on real hardware where two ports with
     * bogus PORTSC speed values timed out on Enable Slot and appeared to
     * poison enumeration of the next (real) port. */
    UInt64 cmdTRBPhys = fCmdRingMem->getPhysicalAddress() + (UInt64)fCmdRingEnqueue * sizeof(XHCITRB);

    fCmdDonePending = false;
    pushTRB(fCmdRing, fCmdRingEnqueue, fCmdRingCycle, kRingTRBs, param, status, controlNoCycle);
    ringDoorbell(0, 0);

    bool ok = false;
    for (UInt64 waited = 0; waited < timeoutMs; waited++) {
        UInt64 seenSeq = 0;
        if (fEventWaitLock) {
            IOLockLock(fEventWaitLock);
            seenSeq = fEventSeq;
            IOLockUnlock(fEventWaitLock);
        }

        serviceEventRing();
        if (fCmdDonePending && fCmdDoneParam == cmdTRBPhys) {
            if (outCC) *outCC = fCmdDoneCC;
            if (outSlotId) *outSlotId = fCmdDoneSlot;
            fCmdDonePending = false;
            ok = true;
            break;
        }
        if (fInterruptsEnabled && fEventWaitLock) {
            AbsoluteTime deadline;
            clock_interval_to_deadline(1, kMillisecondScale, &deadline);
            IOLockLock(fEventWaitLock);
            if (fEventSeq == seenSeq) {
                IOLockSleepDeadline(fEventWaitLock, &fEventWaitChannel, deadline, THREAD_UNINT);
            }
            IOLockUnlock(fEventWaitLock);
        } else {
            IOSleep(1);
        }
    }
    IOLockUnlock(fCmdLock);
    if (!ok) {
        /* Dump enough state to tell apart "doorbell never reached the
         * controller"/"controller halted"/"command ring not running" from
         * "event ring genuinely empty" without another blind guess-and-wait
         * real-hardware round trip. */
        UInt32 usbcmd = opRead32(XHCI_USBCMD);
        UInt32 usbsts = opRead32(XHCI_USBSTS);
        UInt64 crcr = opRead64(XHCI_CRCR);
        UInt64 erdp = rtRead64(XHCI_RT_IR0 + XHCI_IR_ERDP);
        UInt32 iman = rtRead32(XHCI_RT_IR0 + XHCI_IR_IMAN);
        UInt64 evParamDbg   = fEventRing[fEventRingDequeue].param;
        UInt32 evStatusDbg  = fEventRing[fEventRingDequeue].status;
        UInt32 evControlDbg = fEventRing[fEventRingDequeue].control;
        XHCI_Log("doCommand timed out (type=%u) USBCMD=%08x USBSTS=%08x CRCR=%016llx "
                "ERDP=%016llx IMAN=%08x deqIdx=%u expectCycle=%u eventAt[param=%016llx "
                "status=%08x control=%08x]",
                (unsigned)TRB_TYPE(controlNoCycle), usbcmd, usbsts,
                (unsigned long long)crcr, (unsigned long long)erdp, iman,
                fEventRingDequeue, fEventRingCycle,
                (unsigned long long)evParamDbg, evStatusDbg, evControlDbg);
    }
    return ok;
}

bool EdenXHCIPort::waitTransferEvent(UInt32 slotId, UInt32 epDCI, UInt8 *outCC, UInt32 timeoutMs,
                                     UInt64 *outParam, UInt32 *outStatus, bool *outAborted)
{
    if (outAborted) *outAborted = false;
    if (slotId >= 64 || epDCI >= 32) return false;
    AbsoluteTime endDeadline = 0;
    clock_interval_to_deadline(timeoutMs, kMillisecondScale, &endDeadline);
    UInt32 pollIter = 0;

    for (;;) {
        UInt64 seenSeq = 0;
        if (fEventWaitLock) {
            IOLockLock(fEventWaitLock);
            bool aborted = fAbortRequested[slotId][epDCI];
            seenSeq = fEventSeq;
            IOLockUnlock(fEventWaitLock);
            if (aborted) {
                if (outAborted) *outAborted = true;
                return false;
            }
        }

        serviceEventRing();
        XferEvent ev;
        if (dequeueTransferEvent(slotId, epDCI, &ev)) {
            if (outCC) *outCC = ev.cc;
            if (outParam) *outParam = ev.param;
            if (outStatus) *outStatus = ev.status;
            return true;
        }

        AbsoluteTime now = 0;
        clock_get_uptime(&now);
        if (now >= endDeadline)
            return false;

        if (fInterruptsEnabled && fEventWaitLock && seenSeq > 0) {
            /* Verified interrupt-driven wait: at least one real IRQ has fired
             * (fEventSeq > 0), and ringDoorbell() already issued a full memory
             * barrier before its MMIO write, so sleep until an interrupt
             * advances fEventSeq, an abort arrives, or endDeadline expires. */
            IOLockLock(fEventWaitLock);
            if (fAbortRequested[slotId][epDCI]) {
                IOLockUnlock(fEventWaitLock);
                if (outAborted) *outAborted = true;
                return false;
            }
            if (fEventSeq == seenSeq) {
                IOLockSleepDeadline(fEventWaitLock, &fEventWaitChannel, endDeadline, THREAD_UNINT);
            }
            bool aborted = fAbortRequested[slotId][epDCI];
            IOLockUnlock(fEventWaitLock);
            if (aborted) {
                if (outAborted) *outAborted = true;
                return false;
            }
            continue;
        }

        /* Polling fallback when MSI is unavailable or before the first IRQ is
         * observed: stay responsive at 1 ms for the first few ticks, then back
         * off up to 16 ms while idle. */
        UInt32 pollMs = 1;
        if (pollIter >= 4) {
            UInt32 shift = pollIter - 3;
            if (shift > 4) shift = 4;
            pollMs = 1U << shift;
        }
        pollIter++;

        AbsoluteTime sliceDeadline = 0;
        clock_interval_to_deadline(pollMs, kMillisecondScale, &sliceDeadline);
        if (sliceDeadline > endDeadline)
            sliceDeadline = endDeadline;
        if (fEventWaitLock) {
            IOLockLock(fEventWaitLock);
            if (fAbortRequested[slotId][epDCI]) {
                IOLockUnlock(fEventWaitLock);
                if (outAborted) *outAborted = true;
                return false;
            }
            if (fEventSeq == seenSeq) {
                IOLockSleepDeadline(fEventWaitLock, &fEventWaitChannel, sliceDeadline, THREAD_UNINT);
            }
            bool aborted = fAbortRequested[slotId][epDCI];
            IOLockUnlock(fEventWaitLock);
            if (aborted) {
                if (outAborted) *outAborted = true;
                return false;
            }
        } else {
            IOSleep(pollMs);
        }
    }
}

IOReturn EdenXHCIPort::abortEndpoint(UInt32 slotId, UInt32 dci)
{
    return abortEndpointInternal(slotId, 0, false, dci);
}

IOReturn EdenXHCIPort::abortEndpointOwned(UInt32 slotId, UInt64 ownerToken, UInt32 dci)
{
    return abortEndpointInternal(slotId, ownerToken, true, dci);
}

IOReturn EdenXHCIPort::abortEndpointInternal(UInt32 slotId, UInt64 ownerToken,
                                             bool requireOwner, UInt32 dci)
{
    if (slotId >= 64 || dci == 0 || dci >= 32)
        return kIOReturnBadArgument;
    if (!fEventWaitLock)
        return requireOwner ? kIOReturnNoDevice : kIOReturnNotReady;

    AbsoluteTime deadline = 0;
    clock_interval_to_deadline(2000, kMillisecondScale, &deadline);

    IOLockLock(fEventWaitLock);
    if (requireOwner && !slotAllowedLocked(slotId, ownerToken, true)) {
        IOLockUnlock(fEventWaitLock);
        return kIOReturnNoDevice;
    }
    if (!fXferActive[slotId][dci]) {
        IOLockUnlock(fEventWaitLock);
        /* An idle Interrupt-IN endpoint may still have a persistent TD armed
         * between reads; cancel it now so the ring and buffer are quiesced. */
        if ((dci & 1U) && dci >= 3U) {
            UInt8 epNum = (UInt8)(dci >> 1);
            if (epNum < 16 && fIntrIn[slotId][epNum].valid &&
                fIntrIn[slotId][epNum].tdOutstanding) {
                cancelInterruptInEndpoint(slotId, epNum);
            }
        }
        return kIOReturnSuccess;
    }
    fAbortRequested[slotId][dci] = true;
    IOLockWakeup(fEventWaitLock, &fEventWaitChannel, false);

    while (fXferActive[slotId][dci]) {
        AbsoluteTime now = 0;
        clock_get_uptime(&now);
        if (now >= deadline)
            break;
        AbsoluteTime slice = 0;
        clock_interval_to_deadline(5, kMillisecondScale, &slice);
        if (slice > deadline)
            slice = deadline;
        IOLockSleepDeadline(fEventWaitLock, &fEventWaitChannel, slice, THREAD_UNINT);
    }
    bool quiesced = !fXferActive[slotId][dci];
    IOLockUnlock(fEventWaitLock);
    if (!quiesced) {
        /* The transfer never drained within the wait window. Report the
         * failure so the caller keeps whatever that transfer uses (rings,
         * device context, DMA buffers) instead of freeing them under it. */
        XHCI_Log("abortEndpoint: slot=%u dci=%u still active after wait", slotId, dci);
        return kIOReturnTimeout;
    }
    return kIOReturnSuccess;
}

void EdenXHCIPort::markSlotGoingAway(UInt32 slotId)
{
    if (!fEventWaitLock || slotId >= 64)
        return;
    IOLockLock(fEventWaitLock);
    fSlotGoingAway[slotId] = true;
    IOLockWakeup(fEventWaitLock, &fEventWaitChannel, false);
    IOLockUnlock(fEventWaitLock);
}

bool EdenXHCIPort::slotAllowedLocked(UInt32 slotId, UInt64 ownerToken,
                                      bool requireOwner) const
{
    if (slotId == 0 || slotId >= 64)
        return false;
    if (fSlotGoingAway[slotId])
        return false;
    if (requireOwner && (ownerToken == 0 || fSlotToken[slotId] != ownerToken))
        return false;
    return true;
}

UInt64 EdenXHCIPort::currentSlotToken(UInt32 slotId)
{
    if (!fEventWaitLock || slotId >= 64)
        return 0;
    IOLockLock(fEventWaitLock);
    UInt64 token = fSlotToken[slotId];
    IOLockUnlock(fEventWaitLock);
    return token;
}

bool EdenXHCIPort::slotOwned(UInt32 slotId, UInt64 ownerToken)
{
    if (!fEventWaitLock || slotId >= 64 || ownerToken == 0)
        return false;
    IOLockLock(fEventWaitLock);
    bool ok = slotAllowedLocked(slotId, ownerToken, true);
    IOLockUnlock(fEventWaitLock);
    return ok;
}

void EdenXHCIPort::finishTransfer(UInt32 slotId, UInt32 dci)
{
    if (!fEventWaitLock || slotId >= 64 || dci == 0 || dci >= 32)
        return;
    IOLockLock(fEventWaitLock);
    fXferActive[slotId][dci] = false;
    fAbortRequested[slotId][dci] = false;
    IOLockWakeup(fEventWaitLock, &fEventWaitChannel, false);
    IOLockUnlock(fEventWaitLock);
}

/* Detach/terminate every nub published for a slot and remove its MSC table
 * entries before the slot number can be reused. The per-slot token is
 * invalidated under the same lock, so any open handle still holding an old
 * disk/device reaches this generation token mismatch and gets NoDevice even
 * if termination or final release is delayed by an open file. */
void EdenXHCIPort::releaseSlotNubs(UInt32 slotId)
{
    if (slotId == 0 || slotId >= 64)
        return;
    EdenXHCIMassStorageDisk *disks[16];
    int nDisks = 0;
    IOUSBDevice *dev = NULL;

    if (fEventWaitLock) IOLockLock(fEventWaitLock);
    for (int i = 0; i < 16; i++) {
        bool match = (fMSC[i].valid && fMSC[i].slotId == slotId) ||
                     (fDiskNubs[i] && fDiskNubs[i]->getSlotId() == slotId);
        if (!match)
            continue;
        if (fDiskNubs[i] && nDisks < 16)
            disks[nDisks++] = fDiskNubs[i];
        fDiskNubs[i] = NULL;
        fMSC[i].valid = false;
        fMSC[i].token = 0;
    }
    if (fUSBDevices[slotId]) {
        dev = fUSBDevices[slotId];
        fUSBDevices[slotId] = NULL;
    }
    fSlotToken[slotId] = 0;
    if (fEventWaitLock) IOLockUnlock(fEventWaitLock);

    for (int i = 0; i < nDisks; i++) {
        EdenXHCIMassStorageDisk *disk = disks[i];
        disk->invalidate();
        disk->terminate(kIOServiceRequired);
        disk->detach(this);
        disk->release();
    }
    if (dev) {
        dev->terminate(kIOServiceRequired);
        dev->detach(this);
        dev->release();
    }
}

bool EdenXHCIPort::anyTransfersActive(UInt32 slotId)
{
    if (!fEventWaitLock || slotId >= 64)
        return false;
    bool active = false;
    IOLockLock(fEventWaitLock);
    for (UInt32 dci = 1; dci < 32; dci++) {
        if (fXferActive[slotId][dci]) {
            active = true;
            break;
        }
    }
    IOLockUnlock(fEventWaitLock);
    return active;
}

void EdenXHCIPort::scanPorts()
{
    /* Explicitly power every port on. Ports come up powered after HCRST on
     * most real controllers, but not guaranteed, and PP is a normal
     * read-write bit we must set ourselves per spec rather than assume.
     * Give the device a moment to settle onto the bus before the first
     * connect-status read. */
    for (UInt32 p = 0; p < fMaxPorts; p++) {
        UInt32 portsc = portRead32(p, XHCI_PORTSC);
        if (!(portsc & XHCI_PORTSC_PP)) {
            portWrite32(p, XHCI_PORTSC, (portsc & ~(XHCI_PORTSC_RW1CS | XHCI_PORTSC_PR)) | XHCI_PORTSC_PP);
        }
    }
    XHCI_Log("checkpoint after port power-up loop: USBCMD=%08x USBSTS=%08x",
            opRead32(XHCI_USBCMD), opRead32(XHCI_USBSTS));
    IOSleep(20);

    /* Redetect: a device that hasn't finished attaching/negotiating yet
     * won't show CCS on the very first pass. Poll a handful of times with
     * a short delay between rounds instead of a single one-shot scan,
     * matching how real USB stacks handle late-appearing connect events. */
    bool seen[64] = { false };
    for (int pass = 0; pass < 10; pass++) {
        bool anyNew = false;

        /* USB3-view ports first. Do not mark paired USB2 ports as consumed:
         * USB3 hub silicon normally exposes two independent devices, a
         * SuperSpeed hub on the USB3 protocol ports and a companion USB2 hub
         * on the USB2 protocol ports. Boot media and keyboards behind that
         * hub can be present only on the USB2 side. */
        for (UInt32 p = 0; p < fMaxPorts && p < 64; p++) {
            if (seen[p] || fPortMajorRev[p] != 3) continue;
            UInt32 portsc = portRead32(p, XHCI_PORTSC);
            if (!(portsc & XHCI_PORTSC_CCS)) continue;
            seen[p] = true;
            anyNew = true;
            XHCI_Log("Port %u connected, portsc=%08x speed=%u", p, portsc, XHCI_PORTSC_SPEED(portsc));
            attemptPort(p);
        }

        /* Everything else: USB2 protocol ports and unknown protocol ports.
         * Even if a paired USB3 port is connected, enumerate this side too;
         * it may be the companion hub carrying high-/full-/low-speed
         * devices. Exception: if the paired USB3 port was JUST enumerated
         * in this very pass, skip - on real dual-hub silicon a companion
         * device would show up on a later pass (it takes time to settle),
         * not in lockstep on the same pass. QEMU's qemu-xhci instead
         * reports CCS on both protocol views of the *same* physical port
         * simultaneously for a single plugged device (e.g. usb-kbd/usb-
         * mouse), which without this check double-attaches one device as
         * two, producing doubled keystrokes/clicks. */
        for (UInt32 p = 0; p < fMaxPorts && p < 64; p++) {
            if (seen[p] || fPortMajorRev[p] == 3) continue;
            if (fPairedPort[p] != 0xFF && fPortOccupied[fPairedPort[p]] && seen[fPairedPort[p]]) continue;
            UInt32 portsc = portRead32(p, XHCI_PORTSC);
            if (!(portsc & XHCI_PORTSC_CCS)) continue;
            seen[p] = true;
            anyNew = true;
            XHCI_Log("Port %u connected, portsc=%08x speed=%u", p, portsc, XHCI_PORTSC_SPEED(portsc));
            attemptPort(p);
        }

        if (!anyNew && pass > 0) break;
        IOSleep(50);
    }
}

/* Background hotplug poll: xHCI Port Status Change events arrive on the
 * interrupter/event ring, and (when MSI registration in start() succeeded)
 * the ISR now drains that ring same as any other event - but nothing reads
 * PORTSC.CCS on its own initiative from an event alone. Without *something*
 * re-checking CCS after boot, a device plugged in after start() completes is
 * invisible forever. This thread periodically re-reads every root port's CCS
 * bit and runs the normal enumeration path on any port that's newly connected
 * and not already occupied. On a CCS drop it also performs full teardown:
 * marks the slot going away, invalidates the generation token, terminates and
 * clears the slot's disk/IOUSBDevice nubs, aborts in-flight transfers, then
 * disables and frees the slot so a replug can safely reuse it. */
void EdenXHCIPort::hotplugThread(void *arg, wait_result_t)
{
    EdenXHCIPort *self = (EdenXHCIPort *)arg;
    self->hotplugLoop();
    thread_terminate(current_thread());
}

void EdenXHCIPort::hotplugLoop()
{
    while (fHotplugRunning) {
        retryPendingTeardowns();

        for (UInt32 p = 0; p < fMaxPorts && p < 64; p++) {
            UInt32 portsc = portRead32(p, XHCI_PORTSC);
            bool connected = (portsc & XHCI_PORTSC_CCS) != 0;

            if (!connected) {
                if (fPortOccupied[p])
                    handleRootPortDisconnect(p, portsc);
                fPortOccupied[p] = false;   /* allow a future replug on this port */
                fPortFailures[p] = 0;
                fPortRetryWait[p] = 0;
                continue;
            }
            if (fPortOccupied[p]) continue;
            if (rootPortHasPendingTeardown(p)) continue;
            if (fPortRetryWait[p]) {
                fPortRetryWait[p]--;
                continue;
            }

            if (!fPortFailures[p])
                XHCI_Log("hotplug: Port %u connected, portsc=%08x speed=%u",
                        p, portsc, XHCI_PORTSC_SPEED(portsc));
            attemptPort(p);
        }

        /* Wait on each hub's USB status-change interrupt endpoint.  The
         * bounded wait only lets this single thread also notice root-port
         * changes and service other hubs; idle hub ports are never polled
         * with GET_PORT_STATUS. */
        bool anyHub = false;
        for (UInt32 slot = 1; slot < 64 && fHotplugRunning; slot++) {
            if (!fHubs[slot].valid)
                continue;
            anyHub = true;
            serviceHubOnce(slot, 100);
        }
        if (!anyHub)
            IOSleep(500);
    }
}

bool EdenXHCIPort::rootPortHasPendingTeardown(UInt32 port0based)
{
    for (UInt32 s = 1; s < 64; s++) {
        if (fSlotTeardownPending[s] && fSlotRootPort[s] == (UInt8)port0based)
            return true;
    }
    return false;
}

bool EdenXHCIPort::routeIsUnderHubPort(UInt32 slotRoute, UInt32 hubRoute, UInt8 port1based)
{
    int nib = 0;
    while (nib < 5 && ((hubRoute >> (nib * 4)) & 0xF) != 0)
        nib++;
    if (nib >= 5)
        return false;
    UInt32 shift = (UInt32)(nib + 1) * 4U;
    UInt32 mask = (shift >= 20U) ? 0xFFFFFU : ((1U << shift) - 1U);
    UInt32 childPrefix = hubRoute | ((UInt32)(port1based & 0xF) << (nib * 4));
    return (slotRoute & mask) == (childPrefix & mask);
}

bool EdenXHCIPort::anyPendingTeardownUnderHubPort(UInt32 rootPort0based,
                                                  UInt32 hubRouteString,
                                                  UInt8 port1based)
{
    for (UInt32 s = 1; s < 64; s++) {
        if (!fSlotTeardownPending[s])
            continue;
        if (fSlotRootPort[s] != (UInt8)rootPort0based)
            continue;
        if (routeIsUnderHubPort(fSlotRouteString[s], hubRouteString, port1based))
            return true;
    }
    return false;
}

bool EdenXHCIPort::retryPendingTeardowns()
{
    bool any = false;
    for (UInt32 slot = 1; slot < 64 && fHotplugRunning; slot++) {
        if (!fSlotTeardownPending[slot])
            continue;
        if (fSlotTeardownRetryWait[slot]) {
            fSlotTeardownRetryWait[slot]--;
            continue;
        }
        any = true;
        if (tearDownSlot(slot)) {
            XHCI_Log("hotplug: pending teardown slot=%u complete", slot);
        }
    }
    return any;
}

bool EdenXHCIPort::attemptPort(UInt32 port0based)
{
    UInt32 p = port0based;
    UInt8 failures = fPortFailures[p];
    if (failures)
        gXHCIQuietThread = current_thread();
    fPortOccupied[p] = true;
    bool ok = resetAndEnumeratePort(p);
    gXHCIQuietThread = THREAD_NULL;

    if (ok) {
        if (failures)
            XHCI_Log("Port %u: enumerated after %u failed attempts", p, failures);
        fPortFailures[p] = 0;
        return true;
    }
    fPortFailures[p] = failures + 1;
    if (fPortFailures[p] >= kMaxPortAttempts) {
        XHCI_Log("Port %u: giving up after %u attempts, replug the device to retry",
                p, fPortFailures[p]);
        return false;
    }
    fPortRetryWait[p] = (UInt8)((1U << failures) - 1);
    fPortOccupied[p] = false;
    return false;
}

bool EdenXHCIPort::registerHub(UInt32 slotId, UInt32 rootPort0based, UInt32 routeString,
                               UInt8 numPorts, bool superSpeed, UInt8 intrEp,
                               UInt16 intrMaxPkt, UInt8 intrInterval, UInt8 depth)
{
    if (slotId == 0 || slotId >= 64)
        return false;
    clearHub(slotId);
    if (intrEp == 0) {
        XHCI_Log("hub slot=%u: no status-change endpoint, hotplug monitoring unavailable",
                 slotId);
        return true;
    }
    HubController &h = fHubs[slotId];
    h.slotId = slotId;
    h.rootPort = (UInt8)rootPort0based;
    h.routeString = routeString;
    h.numPorts = numPorts;
    h.superSpeed = superSpeed;
    h.intrEp = intrEp;
    h.intrMaxPkt = intrMaxPkt ? intrMaxPkt : 8;
    h.intrInterval = intrInterval;
    h.depth = depth;
    h.parentHubSlot = fSlotParentHub[slotId];
    h.parentPort = fSlotParentPort[slotId];
    UInt32 cap = h.intrMaxPkt > 8 ? h.intrMaxPkt : 8;
    h.statusBuf = IOBufferMemoryDescriptor::withCapacity(cap, kIODirectionIn);
    if (!h.statusBuf) {
        XHCI_Log("hub slot=%u: failed to allocate status-change buffer", slotId);
        bzero(&h, sizeof(h));
        return false;
    }
    h.valid = true;
    XHCI_Log("hub slot=%u: status-change endpoint armed ep=%u dci=%u maxpkt=%u "
             "rootPort=%u route=%05x parent=%u:%u depth=%u",
             slotId, intrEp, (UInt32)intrEp * 2U + 1U, h.intrMaxPkt, h.rootPort,
             h.routeString, h.parentHubSlot, h.parentPort, h.depth);
    return true;
}

void EdenXHCIPort::clearHub(UInt32 slotId)
{
    if (slotId == 0 || slotId >= 64)
        return;
    HubController &h = fHubs[slotId];
    if (h.statusBuf) {
        h.statusBuf->release();
        h.statusBuf = NULL;
    }
    bzero(&h, sizeof(h));
}

bool EdenXHCIPort::serviceHubOnce(UInt32 hubSlotId, UInt32 waitMs)
{
    if (hubSlotId == 0 || hubSlotId >= 64 || !fHubs[hubSlotId].valid)
        return false;
    HubController &h = fHubs[hubSlotId];
    if (!h.valid || !h.statusBuf || h.intrEp == 0)
        return false;

    /* Advance bounded enumeration retries whose backing teardown (if any) has
     * finished; no GET_PORT_STATUS is issued for an idle port. */
    serviceHubRetries(hubSlotId);
    if (!fHubs[hubSlotId].valid || !h.statusBuf)
        return false;

    UInt32 statusLen = h.intrMaxPkt ? h.intrMaxPkt : 8;
    UInt32 done = 0;
    IOReturn r = interruptTransfer(hubSlotId, h.intrEp, h.statusBuf, statusLen, waitMs, &done);
    if (r != kIOReturnSuccess) {
        if (r != kIOUSBTransactionTimeout && r != kIOReturnAborted &&
            r != kIOReturnNoDevice && r != kIOReturnNotReady)
            XHCI_Log("hub slot=%u: status-change transfer failed status=0x%x", hubSlotId, r);
        return false;
    }
    if (done == 0)
        return false;

    const UInt8 *bm = (const UInt8 *)h.statusBuf->getBytesNoCopy();
    if (!bm)
        return false;
    UInt64 bitmap = 0;
    for (UInt32 i = 0; i < done && i < 8; i++)
        bitmap |= ((UInt64)bm[i]) << (8U * i);
    if (bitmap == 0)
        return false;

    XHCI_Log("hub slot=%u: port change bitmap=%02llx", hubSlotId,
             (unsigned long long)bitmap);
    bool progress = false;
    UInt8 numPorts = h.numPorts;
    bool superSpeed = h.superSpeed;
    if (bitmap & 1ULL) {
        if (handleHubLocalStatusChange(hubSlotId))
            progress = true;
    }
    for (UInt8 port = 1; port <= numPorts; port++) {
        if (!(bitmap & (1ULL << port)))
            continue;
        if (handleHubPortChange(hubSlotId, port, superSpeed))
            progress = true;
    }
    return progress;
}

bool EdenXHCIPort::handleHubLocalStatusChange(UInt32 hubSlotId)
{
    if (hubSlotId == 0 || hubSlotId >= 64 || !fHubs[hubSlotId].valid)
        return false;
    UInt32 status = 0;
    if (!hubGetHubStatus(hubSlotId, &status))
        return false;
    UInt32 change = (status >> 16) & 0xFFFFU;
    if (change & (1U << USB_HUB_FEAT_C_HUB_LOCAL_POWER))
        hubClearHubFeature(hubSlotId, USB_HUB_FEAT_C_HUB_LOCAL_POWER);
    if (change & (1U << USB_HUB_FEAT_C_HUB_OVER_CURRENT))
        hubClearHubFeature(hubSlotId, USB_HUB_FEAT_C_HUB_OVER_CURRENT);
    XHCI_Log("hub slot=%u: hub-local status=%08x change=%04x cleared",
             hubSlotId, status, (unsigned)change);
    return true;
}

void EdenXHCIPort::scheduleHubPortRetry(UInt32 hubSlotId, UInt8 port1based)
{
    if (hubSlotId == 0 || hubSlotId >= 64 || !fHubs[hubSlotId].valid)
        return;
    HubController &h = fHubs[hubSlotId];
    if (port1based < 1 || port1based > h.numPorts)
        return;
    HubPortState &ps = h.ports[port1based];
    if (ps.failures < 255)
        ps.failures++;
    if (ps.failures >= kMaxPortAttempts) {
        XHCI_Log("Hub slot=%u port=%u: giving up after %u attempts, replug the device to retry",
                 hubSlotId, port1based, ps.failures);
        ps.retryPending = false;
        ps.retryWait = 0;
    } else {
        ps.retryPending = true;
        ps.retryWait = (UInt8)((1U << (ps.failures - 1)) - 1);
    }
}

void EdenXHCIPort::clearHubPortRetry(UInt32 hubSlotId, UInt8 port1based)
{
    if (hubSlotId == 0 || hubSlotId >= 64)
        return;
    HubController &h = fHubs[hubSlotId];
    if (port1based < 1 || port1based > 32)
        return;
    h.ports[port1based].failures = 0;
    h.ports[port1based].retryWait = 0;
    h.ports[port1based].retryPending = false;
}

bool EdenXHCIPort::serviceHubRetries(UInt32 hubSlotId)
{
    if (hubSlotId == 0 || hubSlotId >= 64 || !fHubs[hubSlotId].valid)
        return false;
    HubController &h = fHubs[hubSlotId];
    bool progress = false;
    for (UInt8 port = 1; port <= h.numPorts; port++) {
        HubPortState &ps = h.ports[port];
        if (!ps.retryPending)
            continue;
        if (ps.retryWait > 0) {
            ps.retryWait--;
            continue;
        }
        UInt32 rootPort = h.rootPort;
        UInt32 route = h.routeString;
        bool superSpeed = h.superSpeed;
        UInt8 depth = h.depth;
        if (anyPendingTeardownUnderHubPort(rootPort, route, port))
            continue;

        UInt32 status = 0;
        if (!hubGetPortStatus(hubSlotId, port, &status))
            continue;
        if (!(status & USB_PORTSTATUS_CONNECTION)) {
            clearHubPortChanges(hubSlotId, port, superSpeed, status);
            clearHubPortRetry(hubSlotId, port);
            progress = true;
            continue;
        }
        bool hasChild = false;
        for (UInt32 s = 1; s < 64; s++) {
            if (fSlotParentHub[s] == (UInt8)hubSlotId && fSlotParentPort[s] == port) {
                hasChild = true;
                break;
            }
        }
        if (hasChild) {
            clearHubPortChanges(hubSlotId, port, superSpeed, status);
            clearHubPortRetry(hubSlotId, port);
            progress = true;
            continue;
        }
        UInt8 failedBefore = ps.failures;
        XHCI_Log("Hub slot=%u port=%u: retrying enumeration (%u failed attempt(s))",
                 hubSlotId, port, failedBefore);
        bool ok = enumerateHubPort(hubSlotId, rootPort, route, port, superSpeed, depth);
        if (ok) {
            if (failedBefore)
                XHCI_Log("Hub slot=%u port=%u: enumerated after %u failed attempts",
                         hubSlotId, port, failedBefore);
            clearHubPortRetry(hubSlotId, port);
            progress = true;
        } else {
            scheduleHubPortRetry(hubSlotId, port);
            clearHubPortChanges(hubSlotId, port, superSpeed, status);
        }
    }
    return progress;
}

bool EdenXHCIPort::handleHubPortChange(UInt32 hubSlotId, UInt8 port1based, bool superSpeed)
{
    if (hubSlotId == 0 || hubSlotId >= 64 || !fHubs[hubSlotId].valid)
        return false;
    UInt32 rootPort = fHubs[hubSlotId].rootPort;
    UInt32 route = fHubs[hubSlotId].routeString;
    UInt8 depth = fHubs[hubSlotId].depth;

    UInt32 status = 0;
    if (!hubGetPortStatus(hubSlotId, port1based, &status))
        return false;
    bool connected = (status & USB_PORTSTATUS_CONNECTION) != 0;
    bool connChange = (status & USB_PORTCHANGE_C_CONNECTION) != 0;

    bool hasDirectChild = false;
    for (UInt32 s = 1; s < 64; s++) {
        if (fSlotParentHub[s] == (UInt8)hubSlotId && fSlotParentPort[s] == port1based) {
            hasDirectChild = true;
            break;
        }
    }

    if (connected) {
        if (hasDirectChild && !connChange) {
            /* Already enumerated and no replacement was signalled; just
             * acknowledge the port change. */
            clearHubPortChanges(hubSlotId, port1based, superSpeed, status);
            return true;
        }
        if (connChange) {
            /* C_PORT_CONNECTION while connected means the old device is gone
             * (fast replug between status reads): tear down everything under
             * this port before enumerating whatever is attached now. */
            UInt32 targets[64];
            int nTargets = 0;
            for (UInt32 s = 1; s < 64; s++) {
                if (slotIsUnderHubPort(s, hubSlotId, port1based))
                    targets[nTargets++] = s;
            }
            for (int i = 0; i < nTargets; i++) {
                UInt32 s = targets[i];
                if (tearDownSlot(s))
                    XHCI_Log("hotplug: Hub slot=%u port=%u removed slot=%u", hubSlotId,
                             port1based, s);
                else
                    XHCI_Log("hotplug: Hub slot=%u port=%u slot=%u teardown incomplete, deferring retry",
                             hubSlotId, port1based, s);
            }
            hasDirectChild = false;
            for (UInt32 s = 1; s < 64; s++) {
                if (fSlotParentHub[s] == (UInt8)hubSlotId && fSlotParentPort[s] == port1based) {
                    hasDirectChild = true;
                    break;
                }
            }
        }
        if (hasDirectChild) {
            clearHubPortChanges(hubSlotId, port1based, superSpeed, status);
            return true;
        }
        if (anyPendingTeardownUnderHubPort(rootPort, route, port1based)) {
            /* Do not hand a new device the route while the previous occupant is
             * still only marked going-away; retry enumeration once it drains. */
            HubPortState &ps = fHubs[hubSlotId].ports[port1based];
            ps.retryPending = true;
            ps.retryWait = 0;
            clearHubPortChanges(hubSlotId, port1based, superSpeed, status);
            return true;
        }
        XHCI_Log("hotplug: Hub slot=%u port=%u connected, status=%08x",
                 hubSlotId, port1based, status);
        bool ok = enumerateHubPort(hubSlotId, rootPort, route, port1based, superSpeed, depth);
        if (ok) {
            clearHubPortRetry(hubSlotId, port1based);
        } else {
            scheduleHubPortRetry(hubSlotId, port1based);
            clearHubPortChanges(hubSlotId, port1based, superSpeed, status);
        }
        return true;
    }

    XHCI_Log("hotplug: Hub slot=%u port=%u disconnected, status=%08x",
             hubSlotId, port1based, status);
    clearHubPortRetry(hubSlotId, port1based);
    UInt32 targets[64];
    int nTargets = 0;
    for (UInt32 s = 1; s < 64; s++) {
        if (slotIsUnderHubPort(s, hubSlotId, port1based))
            targets[nTargets++] = s;
    }
    for (int i = 0; i < nTargets; i++) {
        UInt32 s = targets[i];
        if (tearDownSlot(s))
            XHCI_Log("hotplug: Hub slot=%u port=%u removed slot=%u", hubSlotId, port1based, s);
        else
            XHCI_Log("hotplug: Hub slot=%u port=%u slot=%u teardown incomplete, deferring retry",
                     hubSlotId, port1based, s);
    }
    clearHubPortChanges(hubSlotId, port1based, superSpeed, status);
    return true;
}

bool EdenXHCIPort::slotIsUnderHubPort(UInt32 slot, UInt32 hubSlotId, UInt8 port1based)
{
    if (slot == 0 || slot >= 64)
        return false;
    UInt32 cur = slot;
    for (int guard = 0; guard < 8; guard++) {
        if (cur == 0 || cur >= 64)
            return false;
        UInt32 parent = fSlotParentHub[cur];
        UInt8 port = fSlotParentPort[cur];
        if (parent == 0)
            return false;
        if (parent == hubSlotId && port == port1based)
            return true;
        cur = parent;
    }
    return false;
}

void EdenXHCIPort::clearHubPortChanges(UInt32 hubSlotId, UInt8 port1based, bool superSpeed,
                                       UInt32 changeBits)
{
    UInt32 ch = changeBits >> 16;
    if (ch == 0)
        return;
    if (ch & (1U << 0))
        hubClearPortFeature(hubSlotId, port1based, USB_HUB_FEAT_C_PORT_CONNECTION);
    if (ch & (1U << 1))
        hubClearPortFeature(hubSlotId, port1based, USB_HUB_FEAT_C_PORT_ENABLE);
    if (ch & (1U << 2))
        hubClearPortFeature(hubSlotId, port1based, USB_HUB_FEAT_C_PORT_SUSPEND);
    if (ch & (1U << 3))
        hubClearPortFeature(hubSlotId, port1based, USB_HUB_FEAT_C_PORT_OVER_CURRENT);
    if (ch & (1U << 4))
        hubClearPortFeature(hubSlotId, port1based, USB_HUB_FEAT_C_PORT_RESET);
    if (superSpeed && (ch & (1U << 5)))
        hubClearPortFeature(hubSlotId, port1based, USB_HUB_FEAT_C_BH_PORT_RESET);
    if (superSpeed && (ch & (1U << 6)))
        hubClearPortFeature(hubSlotId, port1based, USB_HUB_FEAT_C_PORT_LINK_STATE);
    if (superSpeed && (ch & (1U << 7)))
        hubClearPortFeature(hubSlotId, port1based, USB_HUB_FEAT_C_PORT_CONFIG_ERROR);
}

bool EdenXHCIPort::tearDownSlot(UInt32 slot)
{
    /* 1. Mark the slot going away first: no new transfer may start while we
     * tear it down. Then invalidate its generation token, terminate any
     * disk/IOUSBDevice nub, and drop fMSC[]/fDiskNubs[] entries before the
     * slot can be reused. */
    markSlotGoingAway(slot);
    releaseSlotNubs(slot);

    /* 2. Abort every in-flight transfer on the slot: control (EP0) plus every
     * bulk/interrupt IN and OUT endpoint. abortEndpoint() is a no-op for idle
     * endpoints and cancels an armed interrupt-IN TD. */
    bool allQuiesced = true;
    for (UInt32 dci = 1; dci < 32; dci++) {
        if (abortEndpoint(slot, dci) != kIOReturnSuccess)
            allQuiesced = false;
    }

    /* 3. Wait until no transfer is active. */
    if (allQuiesced && anyTransfersActive(slot))
        allQuiesced = false;
    if (!allQuiesced) {
        /* Detach the live parent link now so the port is not blocked by a
         * half-torn-down slot, but keep root port/route recorded and retry
         * the teardown from the hotplug loop once the transfer drains. */
        fSlotParentHub[slot] = 0;
        fSlotParentPort[slot] = 0;
        clearHub(slot);
        fSlotTeardownPending[slot] = true;
        fSlotTeardownRetryWait[slot] = kTeardownRetryPolls;
        XHCI_Log("hotplug: slot=%u teardown incomplete, parent detached, will retry", slot);
        return false;
    }

    bool disabled = disableSlot(slot);
    freeSlotResources(slot, disabled);
    return true;
}

void EdenXHCIPort::handleRootPortDisconnect(UInt32 port0based, UInt32 portsc)
{
    XHCI_Log("hotplug: Port %u disconnected, portsc=%08x", port0based, portsc);

    for (int slot = 1; slot < 64; slot++) {
        /* Match the slot by its recorded root port rather than scanning
         * interrupt endpoints, so slots that carry only bulk endpoints (e.g.
         * a mass-storage disk) are torn down too.  This also includes hubs
         * and every device behind them on the same root port. */
        if (fSlotRootPort[slot] != (UInt8)port0based)
            continue;

        if (tearDownSlot((UInt32)slot))
            XHCI_Log("hotplug: Port %u removed slot=%u", port0based, slot);
        else
            XHCI_Log("hotplug: Port %u slot=%u teardown incomplete, deferring to reset",
                     port0based, slot);
    }
}

bool EdenXHCIPort::resetAndEnumeratePort(UInt32 port0based)
{
    UInt32 portsc = portRead32(port0based, XHCI_PORTSC);
    UInt32 preservedSpeed = 0;
    bool enabled = false;
    XHCI_PORT_LOG("entry", port0based);

    if ((portsc & XHCI_PORTSC_PED) &&
        (fPortMajorRev[port0based] == 3 || XHCI_PORTSC_SPEED(portsc) == 4)) {
        /*
         * A SuperSpeed root port can already be connected and enabled after
         * controller start/reset. On real Intel xHCI (observed 8086:31a8),
         * forcing either Hot Reset or Warm Reset in that state tears down
         * the trained link: PORTSC moves from ...1203 (CCS|PED|PP, speed=4)
         * to ...0280 and never comes back during our boot window. Preserve
         * the enabled SS link and go straight to slot enumeration.
         */
        XHCI_Log("Port %u: SuperSpeed link already enabled, skipping reset (portsc=%08x)",
                port0based, portsc);
        enabled = true;
        preservedSpeed = XHCI_PORTSC_SPEED(portsc);
        if (portsc & XHCI_PORTSC_RW1CS) {
            portWrite32(port0based, XHCI_PORTSC, (portsc & ~XHCI_PORTSC_PR) & ~XHCI_PORTSC_PED);
            portsc = portRead32(port0based, XHCI_PORTSC);
        }
        XHCI_PORT_LOG("after SS change clear", port0based);
        goto enumerate;
    }

    /* Clear any leftover RW1C change bits (CSC/PEC/WRC/OCC/PRC/PLC/CEC) from
     * before we ever touched this port, observed on real hardware:
     * portsc already had CSC+PRC set at the very first read, before we
     * issued our own reset. Writing PR while stale change bits are still
     * set doesn't itself break anything per spec, but it means our post-
     * reset "did this complete" read can't tell a stale PRC from a fresh
     * one, and risks racing/misreading transitional PLS values. Clear
     * first, then issue the reset as a clean, separate write. */
    if (portsc & XHCI_PORTSC_RW1CS) {
        XHCI_Log("Port %u: clearing stale change bits before reset, portsc=%08x",
                port0based, portsc);
        /* portsc & ~XHCI_PORTSC_PR, NOT portsc & XHCI_PORTSC_RW1CS: writing
         * only the RW1C bits back would zero every other field on this
         * register, including PP (Port Power, bit9), which actually
         * powers the port off. Writing the value back almost as-read
         * (RW1C bits set to 1 clear themselves; everything else, PP
         * included, is preserved because we're writing it back exactly
         * as it read) while explicitly zeroing PR so we don't re-trigger
         * a reset is the correct "clear change bits, change nothing else"
         * write. Same fix applies to the post-reset clear below. */
        portWrite32(port0based, XHCI_PORTSC, (portsc & ~XHCI_PORTSC_PR) & ~XHCI_PORTSC_PED);
        portsc = portRead32(port0based, XHCI_PORTSC);
        XHCI_PORT_LOG("after stale clear", port0based);
    }

    portWrite32(port0based, XHCI_PORTSC, ((portsc & ~XHCI_PORTSC_RW1CS) & ~XHCI_PORTSC_PED) | XHCI_PORTSC_PR);
    XHCI_PORT_LOG("after PR write", port0based);
    XHCI_Log("Port %u: checkpoint right after PR write: USBCMD=%08x USBSTS=%08x",
            port0based, opRead32(XHCI_USBCMD), opRead32(XHCI_USBSTS));

    for (int i = 0; i < 1000; i++) {
        portsc = portRead32(port0based, XHCI_PORTSC);
        if (portsc & XHCI_PORTSC_PED) { enabled = true; break; }
        IOSleep(2);
    }
    XHCI_Log("Port %u: checkpoint after enable-poll (enabled=%d): USBCMD=%08x USBSTS=%08x",
            port0based, enabled, opRead32(XHCI_USBCMD), opRead32(XHCI_USBSTS));
    XHCI_PORT_LOG("after enable poll", port0based);
    /* Clear change bits (RW1C), preserving PP and everything else. PED must
     * also be forced to 0 here: it reads back 1 (the port we just enabled),
     * but per spec writing a 1 to PED disables the port rather than being a
     * no-op/preserve like every other non-RW1C field, so writing portsc back
     * verbatim silently disables the port we just spent this whole function
     * enabling. */
    portWrite32(port0based, XHCI_PORTSC, (portsc & ~XHCI_PORTSC_PR) & ~XHCI_PORTSC_PED);
    XHCI_PORT_LOG("after post-reset clear", port0based);

    if (!enabled && fPortMajorRev[port0based] == 3) {
        /* SuperSpeed ports in certain link states (notably after a fresh
         * HCRST with a device already attached) don't respond to a Hot
         * Reset (PR) the same way USB2 ports do and need a Warm Reset
         * (WPR) to actually retrain the link; PORTSC.CAS ("Cold Attach
         * Status") is the spec's hint that this is required, but trying
         * it as a fallback whenever a SS port's Hot Reset didn't take is
         * cheap and matches what real USB3 host stacks do unconditionally
         * for SS ports anyway. */
        XHCI_Log("Port %u: Hot Reset didn't enable a SuperSpeed port, trying Warm Reset", port0based);
        portsc = portRead32(port0based, XHCI_PORTSC);
        portWrite32(port0based, XHCI_PORTSC, (portsc & ~XHCI_PORTSC_RW1CS) | XHCI_PORTSC_WPR);
        for (int i = 0; i < 1000; i++) {
            portsc = portRead32(port0based, XHCI_PORTSC);
            if (portsc & XHCI_PORTSC_PED) { enabled = true; break; }
            IOSleep(2);
        }
        XHCI_Log("Port %u: checkpoint after Warm Reset (enabled=%d): portsc=%08x",
                port0based, enabled, portsc);
        portWrite32(port0based, XHCI_PORTSC, (portsc & ~XHCI_PORTSC_PR) & ~XHCI_PORTSC_PED);
        XHCI_PORT_LOG("after warm clear", port0based);
    }

    if (!enabled) {
        XHCI_Log("Port %u reset: never became enabled, portsc=%08x", port0based, portsc);
        return false;
    }

enumerate:
    XHCI_PORT_LOG("pre-enumerate", port0based);
    UInt32 livePortsc = portRead32(port0based, XHCI_PORTSC);
    if (!(livePortsc & XHCI_PORTSC_CCS) || !(livePortsc & XHCI_PORTSC_PED)) {
        XHCI_Log("Port %u: not connected/enabled before enumeration, skipping (portsc=%08x)",
                port0based, livePortsc);
        return false;
    }
    UInt32 speed = preservedSpeed ? preservedSpeed : XHCI_PORTSC_SPEED(livePortsc);
    XHCI_Log("Port %u enabled, speed=%u", port0based, speed);

    if (speed == 0) {
        /* Invalid/undefined Port Speed ID (observed on real hardware: some
         * ports reported speed=1 on connect then speed=0 once enabled).
         * Issuing Enable Slot on a bogus port times out and, worse,
         * appears to leave stale state on the command/event ring that
         * then poisons enumeration of the next (real, correctly-speed-
         * reporting) port. Skip rather than risk that.
         */
        XHCI_Log("Port %u: invalid speed, skipping enumeration", port0based);
        return false;
    }

    IOSleep(20);
    return tryEnumerateMassStorage(port0based, speed);
}

bool EdenXHCIPort::enableSlot(UInt32 *outSlotId)
{
    UInt8 cc = 0;
    UInt32 slot = 0;
    if (!doCommand(0, 0, TRB_SET_TYPE(TRB_TYPE_ENABLE_SLOT), &cc, &slot)) return false;
    if (cc != TRB_CC_SUCCESS) {
        XHCI_Log("Enable Slot failed cc=%u", cc);
        return false;
    }
    if (slot == 0 || slot >= kMaxSlotIds) {
        XHCI_Log("Enable Slot returned unusable slot=%u", slot);
        doCommand(0, 0, TRB_SET_TYPE(TRB_TYPE_DISABLE_SLOT) | TRB_SET_SLOT(slot), &cc, NULL, 1000);
        return false;
    }
    *outSlotId = slot;
    return true;
}

bool EdenXHCIPort::disableSlot(UInt32 slotId)
{
    UInt8 cc = 0;

    if (slotId == 0 || slotId >= 64) return false;

    if (!doCommand(0, 0, TRB_SET_TYPE(TRB_TYPE_DISABLE_SLOT) | TRB_SET_SLOT(slotId),
                   &cc, NULL, 1000)) {
        XHCI_Log("Disable Slot timed out slot=%u", slotId);
        return false;
    }
    if (cc != TRB_CC_SUCCESS) {
        XHCI_Log("Disable Slot failed slot=%u cc=%u", slotId, cc);
        return false;
    }

    fDCBAA[slotId] = 0;
    return true;
}

void EdenXHCIPort::retainOrphanedDmaBuffer(UInt32 slotId, IOBufferMemoryDescriptor *mem)
{
    if (!mem)
        return;
    mem->retain();
    OrphanedDmaNode *node = (OrphanedDmaNode *)IOMalloc(sizeof(OrphanedDmaNode));
    if (!node) {
        XHCI_Log("retainOrphanedDmaBuffer: IOMalloc failed, keeping buffer retained for slot=%u",
                 slotId);
        return;
    }
    node->mem = mem;
    if (fEventLock) IOLockLock(fEventLock);
    if (slotId > 0 && slotId < 64) {
        node->next = fSlots[slotId].orphanedDma;
        fSlots[slotId].orphanedDma = node;
    } else {
        node->next = fControllerOrphanedDma;
        fControllerOrphanedDma = node;
    }
    if (fEventLock) IOLockUnlock(fEventLock);
}

void EdenXHCIPort::releaseOrphanedDmaBuffers(UInt32 slotId)
{
    if (slotId == 0 || slotId >= 64)
        return;
    OrphanedDmaNode *list = NULL;
    if (fEventLock) IOLockLock(fEventLock);
    list = fSlots[slotId].orphanedDma;
    fSlots[slotId].orphanedDma = NULL;
    if (fEventLock) IOLockUnlock(fEventLock);
    while (list) {
        OrphanedDmaNode *next = list->next;
        if (list->mem)
            list->mem->release();
        IOFree(list, sizeof(OrphanedDmaNode));
        list = next;
    }
}

void EdenXHCIPort::migrateSlotOrphanedDmaToController(UInt32 slotId)
{
    if (slotId == 0 || slotId >= 64)
        return;
    if (fEventLock) IOLockLock(fEventLock);
    OrphanedDmaNode *head = fSlots[slotId].orphanedDma;
    if (head) {
        OrphanedDmaNode *tail = head;
        while (tail->next)
            tail = tail->next;
        tail->next = fControllerOrphanedDma;
        fControllerOrphanedDma = head;
        fSlots[slotId].orphanedDma = NULL;
    }
    if (fEventLock) IOLockUnlock(fEventLock);
}

void EdenXHCIPort::releaseAllOrphanedDmaBuffers()
{
    for (UInt32 slot = 1; slot < 64; slot++)
        releaseOrphanedDmaBuffers(slot);
    OrphanedDmaNode *list = NULL;
    if (fEventLock) IOLockLock(fEventLock);
    list = fControllerOrphanedDma;
    fControllerOrphanedDma = NULL;
    if (fEventLock) IOLockUnlock(fEventLock);
    while (list) {
        OrphanedDmaNode *next = list->next;
        if (list->mem)
            list->mem->release();
        IOFree(list, sizeof(OrphanedDmaNode));
        list = next;
    }
}

void EdenXHCIPort::freeSlotResources(UInt32 slotId, bool slotDisabled)
{
    if (slotId == 0 || slotId >= 64) return;

    releaseSlotNubs(slotId);
    clearHub(slotId);
    if (fEventWaitLock) {
        IOLockLock(fEventWaitLock);
        fSlotToken[slotId] = 0;
        fSlotTeardownPending[slotId] = false;
        fSlotTeardownRetryWait[slotId] = 0;
        IOLockUnlock(fEventWaitLock);
    }

    if (fUSBBus) fUSBBus->slotReleased(slotId);
    SlotResources &sr = fSlots[slotId];
    for (int ep = 0; ep < 16; ep++) {
        InterruptInEndpoint &intr = fIntrIn[slotId][ep];
        intr.valid = false;
        intr.tdOutstanding = false;
        if (intr.ringMem) {
            /* When Disable Slot is unconfirmed the controller may still walk
             * this endpoint's ring; keep it alive until reset. */
            if (!slotDisabled)
                retainOrphanedDmaBuffer(slotId, intr.ringMem);
            intr.ringMem->release();
            intr.ringMem = NULL;
            intr.ring = NULL;
        }
        if (intr.reportMem) {
            if (!slotDisabled)
                retainOrphanedDmaBuffer(slotId, intr.reportMem);
            intr.reportMem->release();
            intr.reportMem = NULL;
            intr.reportVirt = NULL;
            intr.reportPhys = 0;
            intr.reportCap = 0;
        }
    }
    if (slotDisabled)
        releaseOrphanedDmaBuffers(slotId);

    /* Clear the DCBAA entry BEFORE releasing or detaching the device context,
     * so the controller can never follow a stale pointer into freed memory. */
    fDCBAA[slotId] = 0;

    if (slotDisabled) {
        if (sr.deviceCtxMem) { sr.deviceCtxMem->release(); sr.deviceCtxMem = NULL; }
        if (sr.inputCtxMem)  { sr.inputCtxMem->release();  sr.inputCtxMem = NULL; }
        if (sr.ep0RingMem)  { sr.ep0RingMem->release();  sr.ep0RingMem = NULL; sr.ep0Ring = NULL; }
        if (sr.bulkInRingMem) {
            sr.bulkInRingMem->release();
            sr.bulkInRingMem = NULL;
            sr.bulkInRing = NULL;
        }
        if (sr.bulkOutRingMem) {
            sr.bulkOutRingMem->release();
            sr.bulkOutRingMem = NULL;
            sr.bulkOutRing = NULL;
        }
    } else {
        /* Disable Slot was not confirmed: the controller may still reference
         * the device context and rings. Keep them alive until controller
         * reset, exactly like the orphaned DMA buffers. */
        if (sr.deviceCtxMem) {
            retainOrphanedDmaBuffer(slotId, sr.deviceCtxMem);
            sr.deviceCtxMem->release();
            sr.deviceCtxMem = NULL;
        }
        if (sr.inputCtxMem) {
            retainOrphanedDmaBuffer(slotId, sr.inputCtxMem);
            sr.inputCtxMem->release();
            sr.inputCtxMem = NULL;
        }
        if (sr.ep0RingMem) {
            retainOrphanedDmaBuffer(slotId, sr.ep0RingMem);
            sr.ep0RingMem->release();
            sr.ep0RingMem = NULL;
            sr.ep0Ring = NULL;
        }
        if (sr.bulkInRingMem) {
            retainOrphanedDmaBuffer(slotId, sr.bulkInRingMem);
            sr.bulkInRingMem->release();
            sr.bulkInRingMem = NULL;
            sr.bulkInRing = NULL;
        }
        if (sr.bulkOutRingMem) {
            retainOrphanedDmaBuffer(slotId, sr.bulkOutRingMem);
            sr.bulkOutRingMem->release();
            sr.bulkOutRingMem = NULL;
            sr.bulkOutRing = NULL;
        }
        migrateSlotOrphanedDmaToController(slotId);
    }

    /* The slot no longer maps to its root port or topology parent.
     * fSlotGoingAway stays set until addressDevice() re-arms the slot:
     * leaving it set closes the window where a racing/new transfer could pass
     * the check after the rings have been released and touch a freed
     * descriptor. */
    fSlotRootPort[slotId] = 0xFF;
    fSlotParentHub[slotId] = 0;
    fSlotParentPort[slotId] = 0;
    fSlotRouteString[slotId] = 0;
}

/* Bring up the default control endpoint and assign the device address. The
 * BSR probe path is tempting, but real Intel 31a8 hardware completes the
 * BSR Address Device command and then reports USB Transaction Error for
 * every EP0 transfer in that pre-address state. Use the speed-derived EP0
 * max packet size directly; for the boot devices we care about this is
 * deterministic for HS/SS, and full-speed starts safely at 8 bytes. */
bool EdenXHCIPort::addressDevice(UInt32 slotId, UInt32 port0based, UInt32 routeString,
                                  UInt32 speed, UInt16 &maxPacket0,
                                  UInt32 parentHubSlot, UInt32 parentPortNum)
{
    SlotResources &sr = fSlots[slotId];
    UInt64 mask = 0xFFFFFFFFFFFFFFFFULL;
    fSlotRootPort[slotId] = (UInt8)port0based;
    fSlotRouteString[slotId] = routeString;
    /* A re-addressed slot is freshly usable again, with a new generation
     * token so objects from any previous occupant of this slot number can
     * never reach the new device. */
    if (fEventWaitLock) {
        IOLockLock(fEventWaitLock);
        fSlotGoingAway[slotId] = false;
        fSlotTeardownPending[slotId] = false;
        fSlotTeardownRetryWait[slotId] = 0;
        fSlotTokenCounter++;
        if (fSlotTokenCounter == 0) fSlotTokenCounter = 1;
        fSlotToken[slotId] = fSlotTokenCounter;
        IOLockUnlock(fEventWaitLock);
    }

    sr.deviceCtxMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        sizeof(XHCIDeviceContext), mask);
    sr.inputCtxMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        sizeof(XHCIInputContext), mask);
    if (!sr.deviceCtxMem || !sr.inputCtxMem) return false;
    bzero((void*)sr.deviceCtxMem->getBytesNoCopy(), sizeof(XHCIDeviceContext));
    bzero((void*)sr.inputCtxMem->getBytesNoCopy(), sizeof(XHCIInputContext));
    XHCI_DMA_LOG("deviceCtx", sr.deviceCtxMem);
    XHCI_DMA_LOG("inputCtx", sr.inputCtxMem);

    if (!allocRing(&sr.ep0RingMem, &sr.ep0Ring, kRingTRBs)) return false;
    XHCI_DMA_LOG("ep0Ring", sr.ep0RingMem);
    sr.ep0Enqueue = 0;
    sr.ep0Cycle = 1;
    {
        UInt64 base = sr.ep0RingMem->getPhysicalAddress();
        sr.ep0Ring[kRingTRBs - 1].param = base;
        sr.ep0Ring[kRingTRBs - 1].control = TRB_SET_TYPE(TRB_TYPE_LINK) | TRB_TC | TRB_CYCLE;
    }

    fDCBAA[slotId] = sr.deviceCtxMem->getPhysicalAddress();
    XHCI_Log("DCBAA[%u]=%016llx DCBAAP=%016llx",
            slotId,
            (unsigned long long)fDCBAA[slotId],
            (unsigned long long)opRead64(XHCI_DCBAAP));

    /* Speed -> default max packet size for EP0 until the device descriptor
     * gives us the real value. We currently address before descriptor probe
     * because several real controllers reject the BSR pre-address path; use
     * 64 for full-speed so common keyboards with a 64-byte EP0 don't fault
     * the first GET_DESCRIPTOR after Address Device. */
    UInt16 defaultMaxPkt = 8;
    switch (speed) {
        case 1: defaultMaxPkt = 64;  break; /* full speed */
        case 2: defaultMaxPkt = 8;   break; /* low speed */
        case 3: defaultMaxPkt = 64;  break; /* high speed */
        case 4: defaultMaxPkt = 512; break; /* super speed */
        default: defaultMaxPkt = 8;  break;
    }

    if (!sendAddressDeviceCommand(slotId, port0based, routeString, speed, defaultMaxPkt, false,
                                  parentHubSlot, parentPortNum))
        return false;

    IOSleep(10);
    maxPacket0 = defaultMaxPkt;
    return true;
}

bool EdenXHCIPort::sendAddressDeviceCommand(UInt32 slotId, UInt32 port0based, UInt32 routeString,
                                             UInt32 speed, UInt16 maxPkt, bool bsr,
                                             UInt32 parentHubSlot, UInt32 parentPortNum)
{
    SlotResources &sr = fSlots[slotId];
    XHCIInputContext *ic = (XHCIInputContext *)sr.inputCtxMem->getBytesNoCopy();
    bzero(ic, sizeof(*ic));
    ic->control.dropFlags = 0;
    ic->control.addFlags = (1U << 0) /* slot ctx */ | (1U << 1) /* EP0 ctx */;

    ic->slot.dword0 = (routeString & 0xFFFFFU) |
                      (speed << SLOT_CTX_SPEED_SHIFT) |
                      (1U << SLOT_CTX_ENTRIES_SHIFT);
    ic->slot.dword1 = ((port0based + 1) << SLOT_CTX_ROOTPORT_SHIFT);
    /* Parent Hub Slot ID / Parent Port Number exist solely to let the xHC
     * pick the right Transaction Translator for split transactions to a
     * Low-/Full-Speed device connected through a High-Speed hub; they must
     * be 0 for anything else (root-attached, or a High-/SuperSpeed device,
     * or a device behind a SuperSpeed hub - SS hubs have no TT at all,
     * their downstream ports are SuperSpeed-only). The caller is
     * responsible for only passing nonzero parentHubSlot/parentPortNum in
     * the one case that actually needs it; setting them to a bogus TT
     * reference (a SuperSpeed hub's slot ID isn't a valid TT) has been
     * observed to wedge the real controller's command ring entirely -
     * every doCommand() after that Address Device timed out, including
     * ones for completely unrelated root ports. */
    ic->slot.dword2 = ((parentHubSlot & 0xFFU) << SLOT_CTX_PARENT_SLOT_SHIFT) |
                      ((parentPortNum & 0xFFU) << SLOT_CTX_PARENT_PORT_SHIFT);
    ic->slot.dword3 = 0;

    ic->ep[0].dword0 = 0;
    ic->ep[0].dword1 = EP_CTX_CERR(3) | (EP_TYPE_CONTROL << EP_CTX_TYPE_SHIFT) |
                       ((UInt32)maxPkt << EP_CTX_MAXPKT_SHIFT);
    ic->ep[0].trDequeuePtr = sr.ep0RingMem->getPhysicalAddress() | 1 /* DCS */;
    ic->ep[0].avgTrbLen_maxEsitLo = 8;

    UInt8 cc = 0;
    UInt32 slotOut = 0;
    UInt32 control = TRB_SET_TYPE(TRB_TYPE_ADDRESS_DEVICE) | TRB_SET_SLOT(slotId);
    if (bsr) control |= TRB_ADDR_DEV_BSR;
    bool ok = doCommand(sr.inputCtxMem->getPhysicalAddress(), 0, control, &cc, &slotOut, 1000);
    if (!ok || cc != TRB_CC_SUCCESS) {
        XHCI_Log("Address Device (bsr=%d) failed slot=%u port=%u route=%x cc=%u",
                bsr, slotId, port0based, routeString, cc);
        return false;
    }
    return true;
}

bool EdenXHCIPort::controlTransfer(UInt32 slotId, const USBSetupPacket &setup,
                                    void *buf, UInt16 len, bool in, UInt16 *done,
                                    UInt32 timeoutMs, IOReturn *outStatus)
{
    return controlTransferInternal(slotId, 0, false, setup, buf, len, in, done,
                                   timeoutMs, outStatus);
}

bool EdenXHCIPort::controlTransferOwned(UInt32 slotId, UInt64 ownerToken,
                                        const USBSetupPacket &setup, void *buf,
                                        UInt16 len, bool in, UInt16 *done,
                                        UInt32 timeoutMs, IOReturn *outStatus)
{
    return controlTransferInternal(slotId, ownerToken, true, setup, buf, len, in, done,
                                   timeoutMs, outStatus);
}

bool EdenXHCIPort::controlTransferInternal(UInt32 slotId, UInt64 ownerToken,
                                           bool requireOwner, const USBSetupPacket &setup,
                                           void *buf, UInt16 len, bool in, UInt16 *done,
                                           UInt32 timeoutMs, IOReturn *outStatus)
{
    if (done) *done = 0;
    if (outStatus) *outStatus = kIOReturnError;
    if (timeoutMs == 0) timeoutMs = 1000;
    if (slotId == 0 || slotId >= 64) return false;

    IOBufferMemoryDescriptor *xferMem = NULL;
    if (len > 0) {
        UInt64 mask = 0xFFFFFFFFFFFFFFFFULL;
        xferMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut, len, mask);
        if (!xferMem) {
            if (outStatus) *outStatus = kIOReturnNoMemory;
            return false;
        }
        if (!in) bcopy(buf, xferMem->getBytesNoCopy(), len);
        else bzero(xferMem->getBytesNoCopy(), len);
    }

    /* Only one EP0 user per slot may touch the ring or own fXferActive[slot][1].
     * Recovery acquires this lock only inside its CLEAR_FEATURE call, so it
     * can never deadlock with an enclosing bulk/interrupt transfer. */
    EdenEp0LockGuard ep0Guard(fEp0Locks[slotId]);
    if (fEventWaitLock) {
        IOLockLock(fEventWaitLock);
        bool allowed = slotAllowedLocked(slotId, ownerToken, requireOwner);
        bool hasRing = allowed && fSlots[slotId].ep0RingMem != NULL;
        if (!allowed || !hasRing) {
            IOLockUnlock(fEventWaitLock);
            if (xferMem) xferMem->release();
            if (!allowed && outStatus) *outStatus = kIOReturnNoDevice;
            return false;
        }
        fAbortRequested[slotId][1] = false;
        fXferActive[slotId][1] = true;
        IOLockUnlock(fEventWaitLock);
    } else if (requireOwner) {
        if (xferMem) xferMem->release();
        if (outStatus) *outStatus = kIOReturnNoDevice;
        return false;
    } else if (!fSlots[slotId].ep0RingMem) {
        if (xferMem) xferMem->release();
        return false;
    }
    SlotResources &sr = fSlots[slotId];

    clearTransferEvents(slotId, 1);

    /* Setup stage: 8 bytes of the setup packet go directly in TRB.param (IDT). */
    UInt64 ep0Base = sr.ep0RingMem->getPhysicalAddress();
    UInt64 setupTRBPhys = ep0Base + (UInt64)sr.ep0Enqueue * sizeof(XHCITRB);
    UInt64 setupParam;
    bcopy(&setup, &setupParam, sizeof(setupParam));
    UInt32 trt = (len == 0) ? TRB_SETUP_TRT_NO_DATA : (in ? TRB_SETUP_TRT_IN_DATA : TRB_SETUP_TRT_OUT_DATA);
    pushTRB(sr.ep0Ring, sr.ep0Enqueue, sr.ep0Cycle, kRingTRBs,
           setupParam, 8, TRB_SET_TYPE(TRB_TYPE_SETUP_STAGE) | TRB_IDT | (trt << TRB_SETUP_TRT_SHIFT));

    UInt64 dataTRBPhys = 0;
    if (len > 0) {
        dataTRBPhys = ep0Base + (UInt64)sr.ep0Enqueue * sizeof(XHCITRB);
        pushTRB(sr.ep0Ring, sr.ep0Enqueue, sr.ep0Cycle, kRingTRBs,
               xferMem->getPhysicalAddress(), len,
               TRB_SET_TYPE(TRB_TYPE_DATA_STAGE) | (in ? TRB_DIR_IN | TRB_ISP : 0));
    }

    /* Status stage direction is opposite of data direction (or IN if no data). */
    UInt32 statusDir = (len > 0 && !in) ? TRB_DIR_IN : (len > 0 ? 0 : TRB_DIR_IN);
    UInt64 statusTRBPhys = ep0Base + (UInt64)sr.ep0Enqueue * sizeof(XHCITRB);
    pushTRB(sr.ep0Ring, sr.ep0Enqueue, sr.ep0Cycle, kRingTRBs,
           0, 0, TRB_SET_TYPE(TRB_TYPE_STATUS_STAGE) | statusDir | TRB_IOC);

    ringDoorbell(slotId, XHCI_DB_TARGET_CONTROL_EP0);

    UInt8 cc = 0;
    bool ok;
    bool aborted = false;
    bool sawDataShort = false;
    UInt32 dataShortRes = 0;
    for (;;) {
        UInt64 eventTRB = 0;
        UInt32 evStatus = 0;
        ok = waitTransferEvent(slotId, 1, &cc, timeoutMs, &eventTRB, &evStatus, &aborted);
        if (!ok)
            break;
        if (eventTRB != setupTRBPhys && eventTRB != statusTRBPhys &&
            (!dataTRBPhys || eventTRB != dataTRBPhys))
            continue;
        if (dataTRBPhys && eventTRB == dataTRBPhys && cc == TRB_CC_SHORT_PACKET) {
            sawDataShort = true;
            dataShortRes = evStatus & 0xFFFFFFU;
            continue;
        }
        if (eventTRB == statusTRBPhys)
            break;
        if ((eventTRB == setupTRBPhys || (dataTRBPhys && eventTRB == dataTRBPhys)) &&
            cc != TRB_CC_SUCCESS && cc != TRB_CC_SHORT_PACKET)
            break;
    }
    UInt32 residual = sawDataShort ? dataShortRes : 0;
    UInt16 actual = residual <= len ? (UInt16)(len - residual) : 0;
    if (ok && (cc == TRB_CC_SUCCESS || cc == TRB_CC_SHORT_PACKET) &&
        in && buf && actual > 0 && xferMem)
        bcopy(xferMem->getBytesNoCopy(), buf, actual);

    if (!ok || (cc != TRB_CC_SUCCESS && cc != TRB_CC_SHORT_PACKET)) {
        XferEvent lastEv = fLastXferEvent[slotId][1];
        if (!ok) {
            /* Cancel the in-flight TD on EP0 before freeing xferMem, and
             * inspect events generated before Stop Endpoint took effect so
             * completed or partial data is preserved. */
            XferEvent stopEvents[16];
            UInt32 stopEvCount = 0;
            bool cancelConfirmed =
                stopAndDequeueEndpoint(slotId, 1, sr.ep0RingMem, sr.ep0Enqueue, sr.ep0Cycle,
                                       stopEvents, 16, &stopEvCount);

            bool completedBeforeStop = false;
            UInt16 partialBytes = 0;
            for (UInt32 e = 0; e < stopEvCount; e++) {
                const XferEvent &ev = stopEvents[e];
                UInt32 res = ev.status & 0xFFFFFFU;
                if (dataTRBPhys && ev.param == dataTRBPhys && ev.cc == TRB_CC_SHORT_PACKET) {
                    sawDataShort = true;
                    dataShortRes = res;
                } else if (ev.param == statusTRBPhys &&
                           (ev.cc == TRB_CC_SUCCESS || ev.cc == TRB_CC_SHORT_PACKET)) {
                    completedBeforeStop = true;
                } else if (dataTRBPhys && ev.param == dataTRBPhys && ev.cc == TRB_CC_STOPPED) {
                    partialBytes = (res <= len) ? (UInt16)(len - res) : 0;
                } else if (ev.cc == TRB_CC_STOPPED_SHORT_PACKET) {
                    partialBytes = (res <= len) ? (UInt16)res : len;
                }
            }

            if (completedBeforeStop) {
                UInt16 doneBytes = sawDataShort
                                       ? ((dataShortRes <= len) ? (UInt16)(len - dataShortRes) : 0)
                                       : len;
                if (in && buf && doneBytes > 0 && xferMem)
                    bcopy(xferMem->getBytesNoCopy(), buf, doneBytes);
                if (fEventWaitLock) {
                    IOLockLock(fEventWaitLock);
                    fXferActive[slotId][1] = false;
                    fAbortRequested[slotId][1] = false;
                    IOLockWakeup(fEventWaitLock, &fEventWaitChannel, false);
                    IOLockUnlock(fEventWaitLock);
                }
                if (xferMem) xferMem->release();
                if (done) *done = doneBytes;
                if (outStatus) *outStatus = kIOReturnSuccess;
                return true;
            }

            UInt16 gotPartial = partialBytes;
            if (gotPartial == 0 && sawDataShort)
                gotPartial = (dataShortRes <= len) ? (UInt16)(len - dataShortRes) : 0;
            if (in && buf && gotPartial > 0 && xferMem)
                bcopy(xferMem->getBytesNoCopy(), buf, gotPartial);
            if (!cancelConfirmed && xferMem) {
                XHCI_Log("control transfer: cancel unconfirmed slot=%u, retaining DMA buffer",
                         slotId);
                retainOrphanedDmaBuffer(slotId, xferMem);
            }
            if (done) *done = gotPartial;
            if (outStatus) *outStatus = aborted ? kIOReturnAborted : kIOUSBTransactionTimeout;
        } else {
            XHCI_Log("control transfer failed slot=%u req=%u type=%02x value=%04x index=%04x "
                    "len=%u in=%d cc=%u ok=%d aborted=%d ep0Enq=%u cycle=%u "
                    "ev[param=%016llx status=%08x control=%08x] "
                    "trb[setup=%016llx data=%016llx status=%016llx] ERDP=%016llx",
                    slotId, setup.bRequest, setup.bmRequestType, setup.wValue,
                    setup.wIndex, len, in, cc, ok, aborted, sr.ep0Enqueue, sr.ep0Cycle,
                    (unsigned long long)lastEv.param, lastEv.status, lastEv.control,
                    (unsigned long long)setupTRBPhys,
                    (unsigned long long)dataTRBPhys,
                    (unsigned long long)statusTRBPhys,
                    (unsigned long long)rtRead64(XHCI_RT_IR0 + XHCI_IR_ERDP));
            UInt8 rcc = 0;
            doCommand(0, 0, TRB_SET_TYPE(TRB_TYPE_RESET_EP) | TRB_SET_SLOT(slotId) | TRB_SET_EP(1),
                      &rcc, NULL, 1000);
            doCommand((ep0Base + (UInt64)sr.ep0Enqueue * sizeof(XHCITRB)) | (sr.ep0Cycle ? 1ULL : 0ULL), 0,
                      TRB_SET_TYPE(TRB_TYPE_SET_TR_DEQ) | TRB_SET_SLOT(slotId) | TRB_SET_EP(1),
                      &rcc, NULL, 1000);
            if (outStatus) *outStatus = (cc == TRB_CC_STALL) ? kIOUSBPipeStalled : kIOReturnIOError;
        }
        if (fEventWaitLock) {
            IOLockLock(fEventWaitLock);
            fXferActive[slotId][1] = false;
            fAbortRequested[slotId][1] = false;
            IOLockWakeup(fEventWaitLock, &fEventWaitChannel, false);
            IOLockUnlock(fEventWaitLock);
        }
        if (xferMem) xferMem->release();
        return false;
    }
    if (fEventWaitLock) {
        IOLockLock(fEventWaitLock);
        fXferActive[slotId][1] = false;
        fAbortRequested[slotId][1] = false;
        IOLockWakeup(fEventWaitLock, &fEventWaitChannel, false);
        IOLockUnlock(fEventWaitLock);
    }
    if (xferMem) xferMem->release();
    if (done) *done = actual;
    if (outStatus) *outStatus = kIOReturnSuccess;
    return true;
}

bool EdenXHCIPort::readDescriptor(UInt32 slotId, const USBSetupPacket &setup, void *buf, UInt16 len)
{
    UInt16 done = 0;
    if (!controlTransfer(slotId, setup, buf, len, true, &done)) return false;
    if (done != len || ((const UInt8 *)buf)[1] != (UInt8)(setup.wValue >> 8)) {
        XHCI_Log("slot %u: bad descriptor type=%u, got %u of %u bytes",
                slotId, setup.wValue >> 8, done, len);
        return false;
    }
    return true;
}

bool EdenXHCIPort::evaluateEP0MaxPacket(UInt32 slotId, UInt16 maxPkt)
{
    SlotResources &sr = fSlots[slotId];
    XHCIInputContext *ic = (XHCIInputContext *)sr.inputCtxMem->getBytesNoCopy();
    bzero(ic, sizeof(*ic));
    ic->control.addFlags = (1U << 1);
    ic->ep[0].dword1 = EP_CTX_CERR(3) | (EP_TYPE_CONTROL << EP_CTX_TYPE_SHIFT) |
                       ((UInt32)maxPkt << EP_CTX_MAXPKT_SHIFT);
    UInt8 cc = 0;
    bool ok = doCommand(sr.inputCtxMem->getPhysicalAddress(), 0,
                        TRB_SET_TYPE(TRB_TYPE_EVALUATE_CONTEXT) | TRB_SET_SLOT(slotId),
                        &cc, NULL, 1000);
    XHCI_Log("slot %u: ep0 max packet %u, Evaluate Context cc=%u", slotId, maxPkt, cc);
    return ok && cc == TRB_CC_SUCCESS;
}

bool EdenXHCIPort::getStringDescriptor(UInt32 slotId, UInt8 index, char *outBuf, UInt32 maxLen)
{
    if (!outBuf || maxLen == 0) return false;
    outBuf[0] = 0;
    if (index == 0) return false;

    UInt8 raw[128];
    bzero(raw, sizeof(raw));
    USBSetupPacket req = { 0x80, USB_REQ_GET_DESCRIPTOR,
                           (UInt16)((3U /* STRING */ << 8) | index),
                           0x0409 /* en-US */, sizeof(raw) };
    if (!controlTransfer(slotId, req, raw, sizeof(raw), true) || raw[0] < 2)
        return false;

    UInt32 chars = (raw[0] - 2) / 2;
    if (chars >= maxLen) chars = maxLen - 1;
    for (UInt32 i = 0; i < chars; i++) {
        UInt8 lo = raw[2 + i * 2];
        outBuf[i] = (lo >= 0x20 && lo < 0x7f) ? (char)lo : '?';
    }
    outBuf[chars] = 0;
    return chars > 0;
}

bool EdenXHCIPort::configureBulkEndpoints(UInt32 slotId, UInt8 inEp, UInt16 inMaxPkt,
                                           UInt8 outEp, UInt16 outMaxPkt)
{
    return configureBulkEndpointsInternal(slotId, 0, false, inEp, inMaxPkt, outEp, outMaxPkt);
}

bool EdenXHCIPort::configureBulkEndpointsOwned(UInt32 slotId, UInt64 ownerToken,
                                               UInt8 inEp, UInt16 inMaxPkt,
                                               UInt8 outEp, UInt16 outMaxPkt)
{
    return configureBulkEndpointsInternal(slotId, ownerToken, true, inEp, inMaxPkt,
                                          outEp, outMaxPkt);
}

bool EdenXHCIPort::configureBulkEndpointsInternal(UInt32 slotId, UInt64 ownerToken,
                                                  bool requireOwner, UInt8 inEp,
                                                  UInt16 inMaxPkt, UInt8 outEp,
                                                  UInt16 outMaxPkt)
{
    if (slotId == 0 || slotId >= 64) return false;
    if (inEp == 0 && outEp == 0) return false;
    EdenEp0LockGuard ep0Guard(fEp0Locks[slotId]);
    if (fEventWaitLock) {
        IOLockLock(fEventWaitLock);
        if (!slotAllowedLocked(slotId, ownerToken, requireOwner) ||
            !fSlots[slotId].inputCtxMem || !fSlots[slotId].deviceCtxMem) {
            IOLockUnlock(fEventWaitLock);
            return false;
        }
        fAbortRequested[slotId][1] = false;
        fXferActive[slotId][1] = true;
        IOLockUnlock(fEventWaitLock);
    } else if (requireOwner || !fSlots[slotId].inputCtxMem) {
        return false;
    }

    SlotResources &sr = fSlots[slotId];
    XHCIInputContext *ic = (XHCIInputContext *)sr.inputCtxMem->getBytesNoCopy();
    bzero(ic, sizeof(*ic));

    /* Copy current slot context forward, preserving existing context entries. */
    XHCIDeviceContext *dc = (XHCIDeviceContext *)sr.deviceCtxMem->getBytesNoCopy();
    ic->slot = dc->slot;

    UInt32 maxDCI = (dc->slot.dword0 >> SLOT_CTX_ENTRIES_SHIFT) & 0x1FU;
    UInt32 addFlags = (1U << 0); /* slot context */

    /* DCI = endpoint number * 2 + (dir_in ? 1 : 0); index into ep[] is DCI - 1. */
    if (inEp != 0) {
        UInt32 inDCI = (UInt32)inEp * 2U + 1U;
        if (inDCI > maxDCI) maxDCI = inDCI;
        addFlags |= (1U << inDCI);

        if (sr.bulkInRingMem) {
            sr.bulkInRingMem->release();
            sr.bulkInRingMem = NULL;
            sr.bulkInRing = NULL;
        }
        if (!allocRing(&sr.bulkInRingMem, &sr.bulkInRing, kRingTRBs)) { finishTransfer(slotId, 1); return false; }
        sr.bulkInEnqueue = 0; sr.bulkInCycle = 1;
        sr.bulkInRing[kRingTRBs - 1].param = sr.bulkInRingMem->getPhysicalAddress();
        sr.bulkInRing[kRingTRBs - 1].control = TRB_SET_TYPE(TRB_TYPE_LINK) | TRB_TC | TRB_CYCLE;

        ic->ep[inDCI - 1].dword1 = EP_CTX_CERR(3) | (EP_TYPE_BULK_IN << EP_CTX_TYPE_SHIFT) |
                                   ((UInt32)inMaxPkt << EP_CTX_MAXPKT_SHIFT);
        ic->ep[inDCI - 1].trDequeuePtr = sr.bulkInRingMem->getPhysicalAddress() | 1;
        ic->ep[inDCI - 1].avgTrbLen_maxEsitLo = inMaxPkt;
    }

    if (outEp != 0) {
        UInt32 outDCI = (UInt32)outEp * 2U;
        if (outDCI > maxDCI) maxDCI = outDCI;
        addFlags |= (1U << outDCI);

        if (sr.bulkOutRingMem) {
            sr.bulkOutRingMem->release();
            sr.bulkOutRingMem = NULL;
            sr.bulkOutRing = NULL;
        }
        if (!allocRing(&sr.bulkOutRingMem, &sr.bulkOutRing, kRingTRBs)) { finishTransfer(slotId, 1); return false; }
        sr.bulkOutEnqueue = 0; sr.bulkOutCycle = 1;
        sr.bulkOutRing[kRingTRBs - 1].param = sr.bulkOutRingMem->getPhysicalAddress();
        sr.bulkOutRing[kRingTRBs - 1].control = TRB_SET_TYPE(TRB_TYPE_LINK) | TRB_TC | TRB_CYCLE;

        ic->ep[outDCI - 1].dword1 = EP_CTX_CERR(3) | (EP_TYPE_BULK_OUT << EP_CTX_TYPE_SHIFT) |
                                    ((UInt32)outMaxPkt << EP_CTX_MAXPKT_SHIFT);
        ic->ep[outDCI - 1].trDequeuePtr = sr.bulkOutRingMem->getPhysicalAddress() | 1;
        ic->ep[outDCI - 1].avgTrbLen_maxEsitLo = outMaxPkt;
    }

    ic->control.addFlags = addFlags;
    ic->slot.dword0 = (ic->slot.dword0 & ~((UInt32)0x1F << SLOT_CTX_ENTRIES_SHIFT)) |
                      (maxDCI << SLOT_CTX_ENTRIES_SHIFT);

    UInt8 cc = 0;
    UInt32 slotOut = 0;
    bool ok = doCommand(sr.inputCtxMem->getPhysicalAddress(), 0,
                        TRB_SET_TYPE(TRB_TYPE_CONFIGURE_EP) | TRB_SET_SLOT(slotId),
                        &cc, &slotOut, 1000);
    if (!ok || cc != TRB_CC_SUCCESS) {
        XHCI_Log("Configure Endpoint failed slot=%u cc=%u", slotId, cc);
        finishTransfer(slotId, 1);
        return false;
    }
    finishTransfer(slotId, 1);
    return true;
}

bool EdenXHCIPort::configureInterruptInEndpoint(UInt32 slotId, UInt8 epNum,
                                                 UInt16 maxPkt, UInt8 interval)
{
    return configureInterruptInEndpointInternal(slotId, 0, false, epNum, maxPkt, interval);
}

bool EdenXHCIPort::configureInterruptInEndpointOwned(UInt32 slotId, UInt64 ownerToken,
                                                     UInt8 epNum, UInt16 maxPkt,
                                                     UInt8 interval)
{
    return configureInterruptInEndpointInternal(slotId, ownerToken, true, epNum,
                                                maxPkt, interval);
}

bool EdenXHCIPort::configureInterruptInEndpointInternal(UInt32 slotId, UInt64 ownerToken,
                                                        bool requireOwner, UInt8 epNum,
                                                        UInt16 maxPkt, UInt8 interval)
{
    if (slotId == 0 || slotId >= 64 || epNum == 0 || epNum >= 16) return false;
    EdenEp0LockGuard ep0Guard(fEp0Locks[slotId]);
    if (fEventWaitLock) {
        IOLockLock(fEventWaitLock);
        if (!slotAllowedLocked(slotId, ownerToken, requireOwner) ||
            !fSlots[slotId].inputCtxMem || !fSlots[slotId].deviceCtxMem) {
            IOLockUnlock(fEventWaitLock);
            return false;
        }
        fAbortRequested[slotId][1] = false;
        fXferActive[slotId][1] = true;
        IOLockUnlock(fEventWaitLock);
    } else if (requireOwner || !fSlots[slotId].inputCtxMem) {
        return false;
    }
    SlotResources &sr = fSlots[slotId];
    XHCIInputContext *ic = (XHCIInputContext *)sr.inputCtxMem->getBytesNoCopy();
    bzero(ic, sizeof(*ic));

    UInt32 inDCI = epNum * 2 + 1;
    ic->control.addFlags = (1U << 0) /* slot */ | (1U << inDCI);

    XHCIDeviceContext *dc = (XHCIDeviceContext *)sr.deviceCtxMem->getBytesNoCopy();
    ic->slot = dc->slot;
    InterruptInEndpoint &intr = fIntrIn[slotId][epNum & 0x0fU];
    if (intr.ringMem) intr.ringMem->release();
    if (intr.reportMem) intr.reportMem->release();
    bzero(&intr, sizeof(intr));
    if (!allocRing(&intr.ringMem, &intr.ring, kRingTRBs)) { finishTransfer(slotId, 1); return false; }
    intr.cycle = 1;
    intr.ring[kRingTRBs - 1].param = intr.ringMem->getPhysicalAddress();
    intr.ring[kRingTRBs - 1].control = TRB_SET_TYPE(TRB_TYPE_LINK) | TRB_TC | TRB_CYCLE;
    UInt32 entries = (dc->slot.dword0 >> SLOT_CTX_ENTRIES_SHIFT) & 0x1FU;
    if (entries < inDCI) entries = inDCI;

    ic->slot.dword0 = (ic->slot.dword0 & ~((UInt32)0x1F << SLOT_CTX_ENTRIES_SHIFT)) |
                      (entries << SLOT_CTX_ENTRIES_SHIFT);

    /* EP Context dword0 bits 23:16 = Interval (2^Interval * 125us per xHCI Table 6-12).
     * LS/FS (speed 1 or 2): USB bInterval is in ms (1..255) -> fls(bInterval * 8) - 1, clamped 3..10.
     * HS/SS (speed >= 3): USB bInterval is 1..16 -> bInterval - 1, clamped 0..15. */
    UInt32 slotSpeed = (dc->slot.dword0 >> SLOT_CTX_SPEED_SHIFT) & 0xFU;
    UInt32 xhciInterval = 6; /* safe 8ms default */
    if (slotSpeed == 1 || slotSpeed == 2) {
        UInt32 uf = (interval ? (UInt32)interval : 1U) * 8U;
        UInt32 exp = 0;
        while ((1U << (exp + 1)) <= uf && exp < 10) exp++;
        if (exp < 3) exp = 3;
        if (exp > 10) exp = 10;
        xhciInterval = exp;
    } else {
        UInt32 exp = interval ? (UInt32)(interval - 1) : 0U;
        if (exp > 15) exp = 15;
        xhciInterval = exp;
    }
    ic->ep[inDCI - 1].dword0 = (xhciInterval << 16);
    ic->ep[inDCI - 1].dword1 = EP_CTX_CERR(3) | (EP_TYPE_INTERRUPT_IN << EP_CTX_TYPE_SHIFT) |
                               ((UInt32)maxPkt << EP_CTX_MAXPKT_SHIFT);
    ic->ep[inDCI - 1].trDequeuePtr = intr.ringMem->getPhysicalAddress() | 1;
    ic->ep[inDCI - 1].avgTrbLen_maxEsitLo = ((UInt32)maxPkt << 16) | maxPkt;

    UInt8 cc = 0; UInt32 slotOut = 0;
    bool ok = doCommand(sr.inputCtxMem->getPhysicalAddress(), 0,
                        TRB_SET_TYPE(TRB_TYPE_CONFIGURE_EP) | TRB_SET_SLOT(slotId),
                        &cc, &slotOut, 1000);
    if (!ok || cc != TRB_CC_SUCCESS) {
        XHCI_Log("Configure interrupt EP failed slot=%u cc=%u", slotId, cc);
        finishTransfer(slotId, 1);
        return false;
    }

    UInt32 reportLen = maxPkt ? maxPkt : 8;
    if (reportLen < 8) reportLen = 8;
    intr.reportMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        reportLen, 0xFFFFFFFFFFFFFFFFULL);
    if (!intr.reportMem) {
        finishTransfer(slotId, 1);
        return false;
    }
    bzero(intr.reportMem->getBytesNoCopy(), reportLen);
    intr.valid = true;
    intr.slotId = slotId;
    intr.rootPort = fSlotRootPort[slotId];
    intr.intrEp = epNum & 0x0fU;
    intr.intrMaxPkt = maxPkt ? maxPkt : 8;
    intr.reportVirt = (volatile UInt8 *)intr.reportMem->getBytesNoCopy();
    intr.reportPhys = intr.reportMem->getPhysicalAddress();
    intr.reportCap = reportLen;
    finishTransfer(slotId, 1);
    return true;
}

/* A Normal TRB's Transfer Length is only a 17-bit field in TRB.status
 * (bits 22-31 there are TD Size / Interrupter Target, not length) so any
 * single TRB is capped at 0x1FFFF bytes, and anything above ~64KB risks
 * hardware-specific quirks. Chain multiple TRBs for larger buffers: all but
 * the last get TRB_CH (chain), only the last gets TRB_IOC, and the xHC
 * reports one Transfer Event for the whole chained TD (matching the single
 * waitTransferEvent() call below). Without this, a large HFS pagein read
 * silently overflowed the length field and corrupted the whole transfer
 * (observed as garbage CSW signature bytes - literal code bytes from
 * unrelated memory - and a kernel panic soon after). */
#define kMaxTRBTransferBytes 0x10000U

bool EdenXHCIPort::cancelInterruptInEndpoint(UInt32 slotId, UInt8 epNum,
                                             XferEvent *outEvents, UInt32 maxEvents,
                                             UInt32 *outEventCount)
{
    if (outEventCount) *outEventCount = 0;
    if (slotId >= 64 || epNum == 0 || epNum >= 16)
        return true;
    InterruptInEndpoint &intr = fIntrIn[slotId][epNum];
    if (!intr.tdOutstanding)
        return true;
    UInt32 dci = (UInt32)epNum * 2U + 1U;
    bool stopped = true;
    if (intr.ringMem) {
        stopped = stopAndDequeueEndpoint(slotId, dci, intr.ringMem, intr.enqueue, intr.cycle,
                                         outEvents, maxEvents, outEventCount);
    }
    intr.tdOutstanding = false;
    intr.tdReqLen = 0;
    intr.tdTrbCount = 0;
    intr.tdLastTrbPhys = 0;
    if (!stopped && intr.reportMem) {
        /* Stop/Dequeue was not confirmed by the controller: keep the DMA
         * buffer alive until Disable Slot or controller reset, and detach it
         * from the endpoint so a later transfer allocates a fresh buffer. */
        XHCI_Log("cancelInterruptInEndpoint: cancel unconfirmed slot=%u ep=%u, retaining DMA buffer",
                 slotId, epNum);
        retainOrphanedDmaBuffer(slotId, intr.reportMem);
        intr.reportMem->release();
        intr.reportMem = NULL;
        intr.reportVirt = NULL;
        intr.reportPhys = 0;
        intr.reportCap = 0;
    }
    return stopped;
}

void EdenXHCIPort::closeInterruptInEndpoint(UInt32 slotId, UInt8 epNum)
{
    if (slotId >= 64 || epNum == 0 || epNum >= 16)
        return;
    UInt32 dci = (UInt32)epNum * 2U + 1U;
    abortEndpoint(slotId, dci);
    cancelInterruptInEndpoint(slotId, epNum);
}

void EdenXHCIPort::closeInterruptInEndpointOwned(UInt32 slotId, UInt64 ownerToken, UInt8 epNum)
{
    if (slotId == 0 || slotId >= 64 || epNum == 0 || epNum >= 16)
        return;
    if (!slotOwned(slotId, ownerToken))
        return;
    UInt32 dci = (UInt32)epNum * 2U + 1U;
    abortEndpointOwned(slotId, ownerToken, dci);
    if (!slotOwned(slotId, ownerToken))
        return;
    bool claimed = false;
    if (fEventWaitLock) {
        IOLockLock(fEventWaitLock);
        if (slotAllowedLocked(slotId, ownerToken, true) && !fXferActive[slotId][dci]) {
            fAbortRequested[slotId][dci] = false;
            fXferActive[slotId][dci] = true;
            claimed = true;
        }
        IOLockUnlock(fEventWaitLock);
    }
    if (claimed) {
        cancelInterruptInEndpoint(slotId, epNum);
        finishTransfer(slotId, dci);
    }
}

IOReturn EdenXHCIPort::interruptTransfer(UInt32 slotId, UInt8 epNum,
                                          IOMemoryDescriptor *buffer,
                                          UInt32 len, UInt32 timeoutMs,
                                          UInt32 *bytesDoneOut)
{
    return interruptTransferInternal(slotId, 0, false, epNum, buffer, len, timeoutMs,
                                     bytesDoneOut);
}

IOReturn EdenXHCIPort::interruptTransferOwned(UInt32 slotId, UInt64 ownerToken, UInt8 epNum,
                                              IOMemoryDescriptor *buffer, UInt32 len,
                                              UInt32 timeoutMs, UInt32 *bytesDoneOut)
{
    return interruptTransferInternal(slotId, ownerToken, true, epNum, buffer, len, timeoutMs,
                                     bytesDoneOut);
}

IOReturn EdenXHCIPort::interruptTransferInternal(UInt32 slotId, UInt64 ownerToken,
                                                 bool requireOwner, UInt8 epNum,
                                                 IOMemoryDescriptor *buffer,
                                                 UInt32 len, UInt32 timeoutMs,
                                                 UInt32 *bytesDoneOut)
{
    if (bytesDoneOut) *bytesDoneOut = 0;
    if (slotId == 0 || slotId >= 64 || epNum >= 16 || !buffer)
        return kIOReturnBadArgument;

    InterruptInEndpoint &intr = fIntrIn[slotId][epNum];
    UInt32 dci = epNum * 2 + 1;
    UInt32 reqLen = len ? len : (intr.intrMaxPkt ? (UInt32)intr.intrMaxPkt : 8U);
    UInt32 allocLen = reqLen < 8 ? 8 : reqLen;

    if (fEventWaitLock) {
        IOLockLock(fEventWaitLock);
        if (!slotAllowedLocked(slotId, ownerToken, requireOwner)) {
            IOLockUnlock(fEventWaitLock);
            return kIOReturnNoDevice;
        }
        if (!intr.valid || !intr.ringMem || !intr.ring) {
            IOLockUnlock(fEventWaitLock);
            return kIOReturnNotReady;
        }
        fAbortRequested[slotId][dci] = false;
        fXferActive[slotId][dci] = true;
        IOLockUnlock(fEventWaitLock);
    } else if (requireOwner) {
        return kIOReturnNoDevice;
    } else if (!intr.valid || !intr.ringMem || !intr.ring) {
        return kIOReturnNotReady;
    }

    /* If an armed TD exists for a different request length, cancel it before
     * replacing the endpoint's DMA buffer and arming a new TD. */
    if (intr.tdOutstanding && intr.tdReqLen != reqLen) {
        cancelInterruptInEndpoint(slotId, epNum);
    }

    if (!intr.tdOutstanding) {
        if (!intr.reportMem || intr.reportCap < allocLen) {
            IOBufferMemoryDescriptor *newMem =
                IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
                    kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
                    allocLen, 0xFFFFFFFFFFFFFFFFULL);
            if (!newMem) {
                if (fEventWaitLock) {
                    IOLockLock(fEventWaitLock);
                    fXferActive[slotId][dci] = false;
                    fAbortRequested[slotId][dci] = false;
                    IOLockWakeup(fEventWaitLock, &fEventWaitChannel, false);
                    IOLockUnlock(fEventWaitLock);
                }
                return kIOReturnNoMemory;
            }
            if (intr.reportMem)
                intr.reportMem->release();
            intr.reportMem = newMem;
            intr.reportVirt = (volatile UInt8 *)newMem->getBytesNoCopy();
            intr.reportPhys = newMem->getPhysicalAddress();
            intr.reportCap = allocLen;
        }

        bzero((void *)intr.reportVirt, allocLen);

        clearTransferEvents(slotId, dci);

        intr.tdTrbCount = 0;
        intr.tdLastTrbPhys = 0;
        intr.tdReqLen = reqLen;

        UInt64 ringBase = intr.ringMem->getPhysicalAddress();
        UInt32 remaining = reqLen;
        UInt32 offset = 0;
        do {
            UInt32 chunk = remaining;
            if (chunk > kMaxTRBTransferBytes) chunk = kMaxTRBTransferBytes;
            /* xHCI §4.11.7.1: a single TRB data buffer must not cross a 64KB boundary. */
            UInt32 boundaryRem = 0x10000U - (UInt32)((intr.reportPhys + offset) & 0xFFFFU);
            if (chunk > boundaryRem) chunk = boundaryRem;
            bool isLast = (offset + chunk >= reqLen);
            UInt64 trbPhys = ringBase + (UInt64)intr.enqueue * sizeof(XHCITRB);
            if (intr.tdTrbCount < 64) {
                intr.tdTrbs[intr.tdTrbCount].phys = trbPhys;
                intr.tdTrbs[intr.tdTrbCount].off = offset;
                intr.tdTrbs[intr.tdTrbCount].len = chunk;
                intr.tdTrbCount++;
            }
            intr.tdLastTrbPhys = trbPhys;
            UInt32 flags = TRB_SET_TYPE(TRB_TYPE_NORMAL) | TRB_ISP |
                           (isLast ? TRB_IOC : TRB_CH);
            pushTRB(intr.ring, intr.enqueue, intr.cycle, kRingTRBs,
                    intr.reportPhys + offset, chunk, flags);
            offset += chunk;
            remaining -= chunk;
        } while (remaining > 0);

        ringDoorbell(slotId, dci);
        intr.tdOutstanding = true;
        if (!intr.loggedPollArm) {
            XHCI_Log("intr-in: armed slot=%u dci=%u ep=%u len=%u report=%016llx",
                    slotId, dci, epNum, reqLen, (unsigned long long)intr.reportPhys);
            intr.loggedPollArm = true;
        }
    }

    UInt8 cc = 0;
    UInt64 eventTRB = 0;
    UInt32 evStatus = 0;
    bool ok = false;
    bool aborted = false;
    bool sawShort = false;
    UInt64 shortTRB = 0;
    UInt32 shortRes = 0;
    for (;;) {
        ok = waitTransferEvent(slotId, dci, &cc, timeoutMs, &eventTRB, &evStatus, &aborted);
        if (!ok)
            break;
        /* Ignore stale Transfer Events from an older TD (such as the trailing
         * second event on the last TRB of a previous chained TD). */
        bool matchesCurrentTD = (eventTRB == intr.tdLastTrbPhys);
        for (UInt32 i = 0; !matchesCurrentTD && i < intr.tdTrbCount; i++) {
            if (intr.tdTrbs[i].phys == eventTRB)
                matchesCurrentTD = true;
        }
        if (!matchesCurrentTD)
            continue;
        if (cc == TRB_CC_SHORT_PACKET) {
            sawShort = true;
            shortTRB = eventTRB;
            shortRes = evStatus & 0xFFFFFFU;
            /* Complete immediately on a Short Packet event on any TRB of the
             * current TD (QEMU hcd-xhci.c xhci_xfer_report sends one event). */
            break;
        }
        if (eventTRB == intr.tdLastTrbPhys)
            break;
        if (cc != TRB_CC_SUCCESS)
            break;
    }
    if (!ok) {
        if (aborted) {
            /* Explicit abort: capture any events produced before Stop EP took
             * effect so completed or partial reports are preserved. */
            UInt32 tdTrbCount = intr.tdTrbCount;
            UInt64 tdLastTrbPhys = intr.tdLastTrbPhys;
            TRBInfo tdTrbs[64];
            if (tdTrbCount > 0)
                bcopy(intr.tdTrbs, tdTrbs, tdTrbCount * sizeof(TRBInfo));
            XferEvent stopEvents[16];
            UInt32 stopEvCount = 0;
            cancelInterruptInEndpoint(slotId, epNum, stopEvents, 16, &stopEvCount);

            UInt32 actual = 0;
            bool completed = evaluateNormalStopEvents(tdTrbs, tdTrbCount, tdLastTrbPhys, reqLen,
                                                      stopEvents, stopEvCount,
                                                      sawShort, shortTRB, shortRes, &actual);
            if (actual > 0 && intr.reportVirt)
                buffer->writeBytes(0, (const void *)intr.reportVirt, actual);
            if (bytesDoneOut)
                *bytesDoneOut = actual;

            if (fEventWaitLock) {
                IOLockLock(fEventWaitLock);
                fXferActive[slotId][dci] = false;
                fAbortRequested[slotId][dci] = false;
                IOLockWakeup(fEventWaitLock, &fEventWaitChannel, false);
                IOLockUnlock(fEventWaitLock);
            }
            return completed ? kIOReturnSuccess : kIOReturnAborted;
        }
        /* On an idle timeout, keep intr.tdOutstanding = true and intr.reportMem
         * queued so the next read collects the event without losing packets
         * mid-transfer. */
        if (fEventWaitLock) {
            IOLockLock(fEventWaitLock);
            fXferActive[slotId][dci] = false;
            fAbortRequested[slotId][dci] = false;
            IOLockWakeup(fEventWaitLock, &fEventWaitChannel, false);
            IOLockUnlock(fEventWaitLock);
        }
        return kIOUSBTransactionTimeout;
    }

    UInt32 tdTrbCount = intr.tdTrbCount;
    TRBInfo tdTrbs[64];
    if (tdTrbCount > 0)
        bcopy(intr.tdTrbs, tdTrbs, tdTrbCount * sizeof(TRBInfo));
    intr.tdOutstanding = false;
    intr.tdReqLen = 0;
    intr.tdTrbCount = 0;
    intr.tdLastTrbPhys = 0;

    if (!intr.valid || !intr.reportMem) {
        finishTransfer(slotId, dci);
        return kIOReturnNotReady;
    }

    if (!intr.loggedFirstCompletion) {
        XHCI_Log("intr-in: first completion slot=%u ep=%u cc=%u report=%02x %02x %02x %02x %02x %02x %02x %02x",
                slotId, epNum, cc, intr.reportVirt[0], intr.reportVirt[1], intr.reportVirt[2], intr.reportVirt[3],
                intr.reportVirt[4], intr.reportVirt[5], intr.reportVirt[6], intr.reportVirt[7]);
        intr.loggedFirstCompletion = true;
    }
    if (cc != TRB_CC_SUCCESS && cc != TRB_CC_SHORT_PACKET) {
        IOReturn err = (cc == TRB_CC_STALL) ? kIOUSBPipeStalled : kIOReturnIOError;
        if (cc == TRB_CC_STALL)
            recoverHaltedEndpointInternal(slotId, ownerToken, requireOwner, epNum, true);
        finishTransfer(slotId, dci);
        return err;
    }

    UInt32 actual = reqLen;
    if (sawShort || cc == TRB_CC_SHORT_PACKET) {
        UInt64 useTRB = sawShort ? shortTRB : eventTRB;
        UInt32 useRes = sawShort ? shortRes : (evStatus & 0xFFFFFFU);
        bool matched = false;
        for (UInt32 i = 0; i < tdTrbCount; i++) {
            if (tdTrbs[i].phys == useTRB) {
                UInt32 gotInTrb = (useRes <= tdTrbs[i].len)
                                      ? (tdTrbs[i].len - useRes)
                                      : 0;
                actual = tdTrbs[i].off + gotInTrb;
                matched = true;
                break;
            }
        }
        if (!matched) {
            UInt32 res = evStatus & 0xFFFFFFU;
            actual = (res <= reqLen) ? (reqLen - res) : 0;
        }
    } else {
        UInt32 res = evStatus & 0xFFFFFFU;
        actual = (res <= reqLen) ? (reqLen - res) : 0;
    }
    if (actual > reqLen)
        actual = reqLen;
    if (actual > 0)
        buffer->writeBytes(0, (const void *)intr.reportVirt, actual);
    if (bytesDoneOut)
        *bytesDoneOut = actual;
    finishTransfer(slotId, dci);
    return kIOReturnSuccess;
}

bool EdenXHCIPort::bulkTransfer(UInt32 slotId, UInt8 epNum, bool in,
                                 IOBufferMemoryDescriptor *xferMem, UInt32 len, UInt32 timeoutMs,
                                 UInt32 *bytesDoneOut, IOReturn *outStatus)
{
    return bulkTransferInternal(slotId, 0, false, epNum, in, xferMem, len, timeoutMs,
                                bytesDoneOut, outStatus);
}

bool EdenXHCIPort::bulkTransferOwned(UInt32 slotId, UInt64 ownerToken, UInt8 epNum, bool in,
                                     IOBufferMemoryDescriptor *xferMem, UInt32 len,
                                     UInt32 timeoutMs, UInt32 *bytesDoneOut,
                                     IOReturn *outStatus)
{
    return bulkTransferInternal(slotId, ownerToken, true, epNum, in, xferMem, len, timeoutMs,
                                bytesDoneOut, outStatus);
}

bool EdenXHCIPort::bulkTransferInternal(UInt32 slotId, UInt64 ownerToken, bool requireOwner,
                                        UInt8 epNum, bool in, IOBufferMemoryDescriptor *xferMem,
                                        UInt32 len, UInt32 timeoutMs,
                                        UInt32 *bytesDoneOut, IOReturn *outStatus)
{
    if (bytesDoneOut) *bytesDoneOut = 0;
    if (outStatus) *outStatus = kIOReturnError;
    if (slotId == 0 || slotId >= 64) {
        if (outStatus) *outStatus = kIOReturnNoDevice;
        return false;
    }
    SlotResources &sr = fSlots[slotId];
    UInt32 &enqueue = in ? sr.bulkInEnqueue : sr.bulkOutEnqueue;
    UInt8 &cycle = in ? sr.bulkInCycle : sr.bulkOutCycle;
    UInt32 dci = in ? (epNum * 2 + 1) : (epNum * 2);
    IOBufferMemoryDescriptor *ringMem;
    volatile XHCITRB *ring;

    /* Refuse a going-away slot before touching any ring/DMA descriptor:
     * handleRootPortDisconnect() may already have freed the rings after
     * waiting out the last active transfer. */
    if (fEventWaitLock) {
        IOLockLock(fEventWaitLock);
        if (!slotAllowedLocked(slotId, ownerToken, requireOwner)) {
            IOLockUnlock(fEventWaitLock);
            if (outStatus) *outStatus = kIOReturnNoDevice;
            return false;
        }
        ringMem = in ? sr.bulkInRingMem : sr.bulkOutRingMem;
        ring = in ? sr.bulkInRing : sr.bulkOutRing;
        if (!ringMem || !ring || !xferMem) {
            IOLockUnlock(fEventWaitLock);
            return false;
        }
        fAbortRequested[slotId][dci] = false;
        fXferActive[slotId][dci] = true;
        IOLockUnlock(fEventWaitLock);
    } else {
        if (requireOwner) {
            if (outStatus) *outStatus = kIOReturnNoDevice;
            return false;
        }
        ringMem = in ? sr.bulkInRingMem : sr.bulkOutRingMem;
        ring = in ? sr.bulkInRing : sr.bulkOutRing;
        if (!ringMem || !ring || !xferMem) return false;
    }
    UInt64 ringBase = ringMem->getPhysicalAddress();
    UInt64 base = xferMem->getPhysicalAddress();

    clearTransferEvents(slotId, dci);

    TRBInfo trbs[64];
    UInt32 trbCount = 0;
    UInt64 lastTRBPhys = 0;

    UInt32 remaining = len ? len : 0;
    UInt32 offset = 0;
    do {
        UInt32 chunk = remaining;
        if (chunk > kMaxTRBTransferBytes) chunk = kMaxTRBTransferBytes;
        /* xHCI §4.11.7.1: a single TRB data buffer must not cross a 64KB boundary. */
        UInt32 boundaryRem = 0x10000U - (UInt32)((base + offset) & 0xFFFFU);
        if (chunk > boundaryRem) chunk = boundaryRem;
        bool isLast = (offset + chunk >= len);
        UInt64 trbPhys = ringBase + (UInt64)enqueue * sizeof(XHCITRB);
        if (trbCount < 64) {
            trbs[trbCount].phys = trbPhys;
            trbs[trbCount].off = offset;
            trbs[trbCount].len = chunk;
            trbCount++;
        }
        lastTRBPhys = trbPhys;
        UInt32 flags = TRB_SET_TYPE(TRB_TYPE_NORMAL) | (isLast ? TRB_IOC : TRB_CH);
        if (in) flags |= TRB_ISP;
        pushTRB(ring, enqueue, cycle, kRingTRBs, base + offset, chunk, flags);
        offset += chunk;
        remaining -= chunk;
    } while (remaining > 0);
    ringDoorbell(slotId, dci);

    UInt8 cc = 0;
    UInt64 eventTRB = 0;
    UInt32 evStatus = 0;
    bool ok = false;
    bool aborted = false;
    bool sawShort = false;
    UInt64 shortTRB = 0;
    UInt32 shortRes = 0;
    for (;;) {
        ok = waitTransferEvent(slotId, dci, &cc, timeoutMs, &eventTRB, &evStatus, &aborted);
        if (!ok)
            break;
        /* Ignore stale Transfer Events from an older TD (such as the trailing
         * second event on the last TRB of a previous chained TD). */
        bool matchesCurrentTD = (eventTRB == lastTRBPhys);
        for (UInt32 i = 0; !matchesCurrentTD && i < trbCount; i++) {
            if (trbs[i].phys == eventTRB)
                matchesCurrentTD = true;
        }
        if (!matchesCurrentTD)
            continue;
        if (cc == TRB_CC_SHORT_PACKET) {
            sawShort = true;
            shortTRB = eventTRB;
            shortRes = evStatus & 0xFFFFFFU;
            /* Complete immediately on a Short Packet event on any TRB of the
             * current TD (QEMU hcd-xhci.c xhci_xfer_report sends one event). */
            break;
        }
        if (eventTRB == lastTRBPhys)
            break;
        if (cc != TRB_CC_SUCCESS)
            break;
    }
    if (!ok) {
        XferEvent stopEvents[16];
        UInt32 stopEvCount = 0;
        bool inspectedStop = false;
        bool cancelConfirmed = false;
        if (aborted) {
            /* Cancel the pending TD on the xHCI ring before the caller frees
             * its DMA bounce buffer (xHCI §4.6.9 + §4.6.10). */
            cancelConfirmed = stopAndDequeueEndpoint(slotId, dci, ringMem, enqueue, cycle,
                                                     stopEvents, 16, &stopEvCount);
            inspectedStop = true;
        } else {
            /* Dump the endpoint context so we can tell "endpoint Halted after a
             * prior transfer" (state 2) from "Running but nothing completed"
             * (state 1) from "Stopped" (state 3), plus what TR dequeue pointer
             * the controller thinks it's at vs the physical TRB we just pushed. */
            XHCIDeviceContext *dc = (XHCIDeviceContext *)sr.deviceCtxMem->getBytesNoCopy();
            UInt32 epd0 = dc->ep[dci - 1].dword0;
            if ((epd0 & 0x7) == 2) {
                XHCI_Log("bulk transfer timed out slot=%u ep=%u dci=%u in=%d len=%u "
                        "epState=%u epType=%u ctrlrDeq=%016llx ringBase=%016llx enq=%u USBSTS=%08x",
                        slotId, epNum, dci, in, len,
                        (unsigned)(epd0 & 0x7),
                        (unsigned)((dc->ep[dci - 1].dword1 >> EP_CTX_TYPE_SHIFT) & 0x7),
                        (unsigned long long)dc->ep[dci - 1].trDequeuePtr,
                        (unsigned long long)ringBase, enqueue, opRead32(XHCI_USBSTS));
                /* Halted: un-wedge it so the caller's BOT retry can proceed */
                cancelConfirmed = recoverHaltedEndpointInternal(slotId, ownerToken, requireOwner,
                                                                epNum, in);
            } else {
                /* Cancel the pending TD on the xHCI ring before the caller frees
                 * its DMA bounce buffer (xHCI §4.6.9 + §4.6.10). */
                cancelConfirmed = stopAndDequeueEndpoint(slotId, dci, ringMem, enqueue, cycle,
                                                         stopEvents, 16, &stopEvCount);
                inspectedStop = true;
            }
        }
        if (inspectedStop) {
            UInt32 actual = 0;
            bool completed = evaluateNormalStopEvents(trbs, trbCount, lastTRBPhys, len,
                                                      stopEvents, stopEvCount,
                                                      sawShort, shortTRB, shortRes, &actual);
            if (bytesDoneOut) *bytesDoneOut = actual;
            if (completed) {
                if (fEventWaitLock) {
                    IOLockLock(fEventWaitLock);
                    fXferActive[slotId][dci] = false;
                    fAbortRequested[slotId][dci] = false;
                    IOLockWakeup(fEventWaitLock, &fEventWaitChannel, false);
                    IOLockUnlock(fEventWaitLock);
                }
                if (outStatus) *outStatus = kIOReturnSuccess;
                return true;
            }
        }
        if (!cancelConfirmed && xferMem) {
            XHCI_Log("bulk transfer: cancel unconfirmed slot=%u dci=%u, retaining DMA buffer",
                     slotId, dci);
            retainOrphanedDmaBuffer(slotId, xferMem);
        }
        if (outStatus) *outStatus = aborted ? kIOReturnAborted : kIOUSBTransactionTimeout;
        if (fEventWaitLock) {
            IOLockLock(fEventWaitLock);
            fXferActive[slotId][dci] = false;
            fAbortRequested[slotId][dci] = false;
            IOLockWakeup(fEventWaitLock, &fEventWaitChannel, false);
            IOLockUnlock(fEventWaitLock);
        }
        return false;
    }
    if (cc != TRB_CC_SUCCESS && cc != TRB_CC_SHORT_PACKET) {
        XHCI_Log("bulk transfer failed slot=%u ep=%u in=%d len=%u cc=%u", slotId, epNum, in, len, cc);
        /* Keep fXferActive set across STALL recovery: recoverHaltedEndpoint
         * issues Reset Endpoint / ClearFeature / Set TR Dequeue using this
         * slot's rings and device context, which teardown must not free. */
        if (cc == TRB_CC_STALL)
            recoverHaltedEndpointInternal(slotId, ownerToken, requireOwner, epNum, in);
        finishTransfer(slotId, dci);
        if (outStatus) *outStatus = (cc == TRB_CC_STALL) ? kIOUSBPipeStalled : kIOReturnIOError;
        return false;
    }

    UInt32 actual = len;
    if (sawShort || cc == TRB_CC_SHORT_PACKET) {
        UInt64 useTRB = sawShort ? shortTRB : eventTRB;
        UInt32 useRes = sawShort ? shortRes : (evStatus & 0xFFFFFFU);
        bool matched = false;
        for (UInt32 i = 0; i < trbCount; i++) {
            if (trbs[i].phys == useTRB) {
                UInt32 gotInTrb = (useRes <= trbs[i].len) ? (trbs[i].len - useRes) : 0;
                actual = trbs[i].off + gotInTrb;
                matched = true;
                break;
            }
        }
        if (!matched) {
            UInt32 res = evStatus & 0xFFFFFFU;
            actual = (res <= len) ? (len - res) : 0;
        }
    } else {
        UInt32 res = evStatus & 0xFFFFFFU;
        actual = (res <= len) ? (len - res) : 0;
    }
    if (bytesDoneOut) *bytesDoneOut = actual;
    if (outStatus) *outStatus = kIOReturnSuccess;
    finishTransfer(slotId, dci);
    return true;
}

bool EdenXHCIPort::stopAndDequeueEndpoint(UInt32 slotId, UInt32 dci,
                                          IOBufferMemoryDescriptor *ringMem,
                                          UInt32 enqueue, UInt8 cycle,
                                          XferEvent *outEvents, UInt32 maxEvents,
                                          UInt32 *outEventCount)
{
    if (outEventCount) *outEventCount = 0;
    if (slotId >= 64 || dci == 0 || dci >= 32 || !ringMem)
        return false;

    /* xHCI §4.6.9: Stop Endpoint halts ring processing and prevents the xHC
     * from touching any queued TD's DMA buffer once the Command Completion
     * Event arrives. */
    bool stopConfirmed = false;
    UInt8 cc = 0;
    bool ok = doCommand(0, 0,
                        TRB_SET_TYPE(TRB_TYPE_STOP_EP) | TRB_SET_SLOT(slotId) | TRB_SET_EP(dci),
                        &cc, NULL, 1000);
    if (ok && cc == TRB_CC_SUCCESS) {
        stopConfirmed = true;
    } else {
        if (!ok || cc != TRB_CC_CONTEXT_STATE_ERR) {
            XHCI_Log("stopAndDequeueEndpoint: Stop EP slot=%u dci=%u ok=%d cc=%u",
                     slotId, dci, ok, cc);
        }
        /* If the endpoint halted concurrently (Context State Error on Stop EP),
         * Reset Endpoint moves it from Halted -> Stopped so Set TR Dequeue Pointer
         * is accepted. If already Stopped (state 3), Stop is already satisfied. */
        SlotResources &sr = fSlots[slotId];
        if (sr.deviceCtxMem) {
            XHCIDeviceContext *dc = (XHCIDeviceContext *)sr.deviceCtxMem->getBytesNoCopy();
            UInt32 epState = dc->ep[dci - 1].dword0 & 0x7U;
            if (epState == 2U) {
                UInt8 rcc = 0;
                bool rok = doCommand(0, 0,
                                     TRB_SET_TYPE(TRB_TYPE_RESET_EP) | TRB_SET_SLOT(slotId) | TRB_SET_EP(dci),
                                     &rcc, NULL, 1000);
                if (rok && rcc == TRB_CC_SUCCESS)
                    stopConfirmed = true;
            } else if (ok && cc == TRB_CC_CONTEXT_STATE_ERR && epState == 3U) {
                stopConfirmed = true;
            }
        }
    }

    /* Capture all Transfer Events posted before Stop Endpoint took effect
     * (including completed TDs or TRB_CC_STOPPED* partial progress) before
     * advancing the TR Dequeue Pointer. */
    UInt32 evCount = drainTransferEvents(slotId, dci, outEvents, maxEvents);
    if (outEventCount) *outEventCount = evCount;

    /* xHCI §4.6.10: Advance the TR Dequeue Pointer past the cancelled TD to
     * our current enqueue pointer (with matching DCS cycle bit). */
    UInt64 newDeq = (ringMem->getPhysicalAddress() + (UInt64)enqueue * sizeof(XHCITRB)) |
                    (cycle ? 1ULL : 0ULL);
    UInt8 dcc = 0;
    bool dok = doCommand(newDeq, 0,
                         TRB_SET_TYPE(TRB_TYPE_SET_TR_DEQ) | TRB_SET_SLOT(slotId) | TRB_SET_EP(dci),
                         &dcc, NULL, 1000);
    if (!dok || dcc != TRB_CC_SUCCESS) {
        XHCI_Log("stopAndDequeueEndpoint: Set TR Deq slot=%u dci=%u ok=%d cc=%u",
                 slotId, dci, dok, dcc);
    }

    serviceEventRing();
    clearTransferEvents(slotId, dci);
    return stopConfirmed && dok && (dcc == TRB_CC_SUCCESS);
}

bool EdenXHCIPort::recoverHaltedEndpoint(UInt32 slotId, UInt8 epNum, bool in)
{
    return recoverHaltedEndpointInternal(slotId, 0, false, epNum, in);
}

bool EdenXHCIPort::recoverHaltedEndpointOwned(UInt32 slotId, UInt64 ownerToken,
                                              UInt8 epNum, bool in)
{
    return recoverHaltedEndpointInternal(slotId, ownerToken, true, epNum, in);
}

bool EdenXHCIPort::recoverHaltedEndpointInternal(UInt32 slotId, UInt64 ownerToken,
                                                 bool requireOwner, UInt8 epNum, bool in)
{
    UInt32 dci = (epNum == 0) ? 1U : (in ? (epNum * 2 + 1) : (epNum * 2));
    if (slotId == 0 || slotId >= kMaxSlotIds || dci == 0 || dci >= 32)
        return false;

    /* EP0 recovery itself (Reset EP + Set TR Deq on DCI 1) owns the slot's
     * EP0 lock. Recovery of another endpoint takes the lock only inside its
     * CLEAR_FEATURE transfer below, so a recovery launched from inside an
     * active bulk/interrupt transfer never re-enters the lock it holds. */
    EdenEp0LockGuard ep0Guard((epNum == 0) ? fEp0Locks[slotId] : NULL);

    /* Claim the endpoint active for the whole recovery sequence unless an
     * enclosing transfer (bulk/interrupt) already holds it. This prevents
     * teardown from freeing the ring/device context underneath a standalone
     * recovery, such as a ClearPipeStall or CSW-retry path. */
    bool claimedHere = false;
    if (fEventWaitLock) {
        IOLockLock(fEventWaitLock);
        if (!slotAllowedLocked(slotId, ownerToken, requireOwner) ||
            !fSlots[slotId].ep0RingMem || !fSlots[slotId].deviceCtxMem) {
            IOLockUnlock(fEventWaitLock);
            return false;
        }
        if (!fXferActive[slotId][dci]) {
            fAbortRequested[slotId][dci] = false;
            fXferActive[slotId][dci] = true;
            claimedHere = true;
        }
        IOLockUnlock(fEventWaitLock);
    } else if (requireOwner) {
        return false;
    }

    bool result = false;
    bool allowed = true;
    if (fEventWaitLock) {
        IOLockLock(fEventWaitLock);
        allowed = slotAllowedLocked(slotId, ownerToken, requireOwner);
        IOLockUnlock(fEventWaitLock);
    }

    if (allowed) {
        UInt8 cc = 0;
        UInt32 slotOut = 0;
        bool ok = doCommand(0, 0,
                            TRB_SET_TYPE(TRB_TYPE_RESET_EP) | TRB_SET_SLOT(slotId) | TRB_SET_EP(dci),
                            &cc, &slotOut, 1000);
        XHCI_Log("recover halted EP slot=%u dci=%u: Reset EP ok=%d cc=%u", slotId, dci, ok, cc);
        if (ok) {
            bool resetConfirmed = (cc == TRB_CC_SUCCESS);
            if (!resetConfirmed && cc == TRB_CC_CONTEXT_STATE_ERR && fSlots[slotId].deviceCtxMem) {
                XHCIDeviceContext *dc = (XHCIDeviceContext *)fSlots[slotId].deviceCtxMem->getBytesNoCopy();
                if ((dc->ep[dci - 1].dword0 & 0x7U) == 3U)
                    resetConfirmed = true;
            }
            /* Once the slot is going away or its token is stale, stop issuing
             * more commands and let teardown reclaim the slot. */
            if (fEventWaitLock) {
                IOLockLock(fEventWaitLock);
                allowed = slotAllowedLocked(slotId, ownerToken, requireOwner);
                IOLockUnlock(fEventWaitLock);
            }
            if (allowed) {
                if (epNum != 0) {
                    /* CLEAR_FEATURE(ENDPOINT_HALT) clears the device-side halt too. */
                    USBSetupPacket clr = { 0x02, 1 /* CLEAR_FEATURE */, 0,
                                           (UInt16)((epNum & USB_EP_ADDR_MASK) |
                                                    (in ? USB_EP_DIR_IN : 0)), 0 };
                    bool cok = controlTransferInternal(slotId, ownerToken, requireOwner,
                                                       clr, NULL, 0, false, NULL, 1000, NULL);
                    XHCI_Log("recover halted EP slot=%u dci=%u: ClearFeature ok=%d", slotId, dci, cok);
                }
                if (fEventWaitLock) {
                    IOLockLock(fEventWaitLock);
                    allowed = slotAllowedLocked(slotId, ownerToken, requireOwner);
                    IOLockUnlock(fEventWaitLock);
                }
                if (allowed) {
                    /* Advance TR Dequeue Pointer past the halted TRB per xHCI §4.6.8. */
                    bool deqConfirmed = false;
                    SlotResources &sr = fSlots[slotId];
                    IOBufferMemoryDescriptor *rm = NULL;
                    UInt32 enq = 0;
                    UInt8 cyc = 1;
                    if (epNum == 0) {
                        rm = sr.ep0RingMem;
                        enq = sr.ep0Enqueue;
                        cyc = sr.ep0Cycle;
                    } else if (in && epNum < 16 && fIntrIn[slotId][epNum].valid &&
                               fIntrIn[slotId][epNum].ringMem) {
                        rm = fIntrIn[slotId][epNum].ringMem;
                        enq = fIntrIn[slotId][epNum].enqueue;
                        cyc = fIntrIn[slotId][epNum].cycle;
                    } else {
                        rm = in ? sr.bulkInRingMem : sr.bulkOutRingMem;
                        enq = in ? sr.bulkInEnqueue : sr.bulkOutEnqueue;
                        cyc = in ? sr.bulkInCycle   : sr.bulkOutCycle;
                    }
                    if (rm) {
                        UInt64 newDeq = (rm->getPhysicalAddress() +
                                         (UInt64)enq * sizeof(XHCITRB)) | (cyc ? 1ULL : 0ULL);
                        UInt8 dcc = 0; UInt32 ds = 0;
                        bool dok = doCommand(newDeq, 0,
                                             TRB_SET_TYPE(TRB_TYPE_SET_TR_DEQ) |
                                             TRB_SET_SLOT(slotId) | TRB_SET_EP(dci),
                                             &dcc, &ds, 1000);
                        XHCI_Log("recover halted EP slot=%u dci=%u: SetTRDeq ok=%d cc=%u",
                                 slotId, dci, dok, dcc);
                        deqConfirmed = dok && (dcc == TRB_CC_SUCCESS);
                    }
                    if (resetConfirmed && deqConfirmed)
                        ringDoorbell(slotId, dci);
                    result = resetConfirmed && deqConfirmed;
                }
            }
        }
    }

    if (claimedHere)
        finishTransfer(slotId, dci);
    return result;
}

bool EdenXHCIPort::markSlotAsHub(UInt32 slotId, UInt8 numPorts, bool multiTT,
                                  UInt8 intrEp, UInt16 intrMaxPkt, UInt8 intrInterval)
{
    if (slotId == 0 || slotId >= 64)
        return false;
    EdenEp0LockGuard ep0Guard(fEp0Locks[slotId]);
    if (fEventWaitLock) {
        IOLockLock(fEventWaitLock);
        if (!slotAllowedLocked(slotId, 0, false) || !fSlots[slotId].inputCtxMem ||
            !fSlots[slotId].deviceCtxMem) {
            IOLockUnlock(fEventWaitLock);
            return false;
        }
        fAbortRequested[slotId][1] = false;
        fXferActive[slotId][1] = true;
        IOLockUnlock(fEventWaitLock);
    } else if (!fSlots[slotId].inputCtxMem || !fSlots[slotId].deviceCtxMem) {
        return false;
    }

    SlotResources &sr = fSlots[slotId];
    XHCIInputContext *ic = (XHCIInputContext *)sr.inputCtxMem->getBytesNoCopy();
    XHCIDeviceContext *dc = (XHCIDeviceContext *)sr.deviceCtxMem->getBytesNoCopy();
    bzero(ic, sizeof(*ic));

    ic->control.addFlags = (1U << 0); /* slot context always updated */
    ic->slot = dc->slot;
    ic->slot.dword0 |= SLOT_CTX_HUB_BIT;
    if (multiTT) ic->slot.dword0 |= SLOT_CTX_MTT_BIT;
    ic->slot.dword1 = (ic->slot.dword1 & ~((UInt32)0xFFU << SLOT_CTX_NUMPORTS_SHIFT)) |
                      ((UInt32)numPorts << SLOT_CTX_NUMPORTS_SHIFT);

    /* Configure the hub's own interrupt (status change) endpoint alongside
     * the Hub bit.  Real xHCI silicon has been observed to refuse to forward
     * any traffic to a hub's downstream ports unless this endpoint is actually
     * configured; the same endpoint is also used to receive the USB-defined
     * port status-change bitmap. */
    if (intrEp != 0 && intrEp < 16) {
        InterruptInEndpoint &intr = fIntrIn[slotId][intrEp & 0x0fU];
        if (intr.ringMem) {
            intr.ringMem->release();
            intr.ringMem = NULL;
        }
        if (intr.reportMem) {
            intr.reportMem->release();
            intr.reportMem = NULL;
        }
        bzero(&intr, sizeof(intr));
        if (!allocRing(&intr.ringMem, &intr.ring, kRingTRBs)) {
            finishTransfer(slotId, 1);
            return false;
        }
        intr.enqueue = 0;
        intr.cycle = 1;
        intr.ring[kRingTRBs - 1].param = intr.ringMem->getPhysicalAddress();
        intr.ring[kRingTRBs - 1].control = TRB_SET_TYPE(TRB_TYPE_LINK) | TRB_TC | TRB_CYCLE;

        UInt32 intrDCI = intrEp * 2 + 1;
        ic->control.addFlags |= (1U << intrDCI);
        UInt16 maxPkt = intrMaxPkt ? intrMaxPkt : 8;

        /* Same bInterval -> xHCI Interval conversion as
         * configureInterruptInEndpointInternal(). */
        UInt32 slotSpeed = (dc->slot.dword0 >> SLOT_CTX_SPEED_SHIFT) & 0xFU;
        UInt32 xhciInterval = 6;
        if (slotSpeed == 1 || slotSpeed == 2) {
            UInt32 uf = (intrInterval ? (UInt32)intrInterval : 1U) * 8U;
            UInt32 exp = 0;
            while ((1U << (exp + 1)) <= uf && exp < 10) exp++;
            if (exp < 3) exp = 3;
            if (exp > 10) exp = 10;
            xhciInterval = exp;
        } else {
            UInt32 exp = intrInterval ? (UInt32)(intrInterval - 1) : 0U;
            if (exp > 15) exp = 15;
            xhciInterval = exp;
        }
        ic->ep[intrDCI - 1].dword0 = (xhciInterval << 16);
        ic->ep[intrDCI - 1].dword1 = EP_CTX_CERR(3) |
                                     (EP_TYPE_INTERRUPT_IN << EP_CTX_TYPE_SHIFT) |
                                     ((UInt32)maxPkt << EP_CTX_MAXPKT_SHIFT);
        ic->ep[intrDCI - 1].trDequeuePtr = intr.ringMem->getPhysicalAddress() | 1;
        ic->ep[intrDCI - 1].avgTrbLen_maxEsitLo = ((UInt32)maxPkt << 16) | maxPkt;

        UInt32 maxDCI = (ic->slot.dword0 >> SLOT_CTX_ENTRIES_SHIFT) & 0x1F;
        if (intrDCI > maxDCI) {
            ic->slot.dword0 = (ic->slot.dword0 & ~((UInt32)0x1F << SLOT_CTX_ENTRIES_SHIFT)) |
                              (intrDCI << SLOT_CTX_ENTRIES_SHIFT);
        }

        UInt32 reportLen = maxPkt < 8 ? 8 : maxPkt;
        intr.reportMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut, reportLen,
            0xFFFFFFFFFFFFFFFFULL);
        if (!intr.reportMem) {
            finishTransfer(slotId, 1);
            return false;
        }
        bzero(intr.reportMem->getBytesNoCopy(), reportLen);
        intr.valid = true;
        intr.slotId = slotId;
        intr.rootPort = fSlotRootPort[slotId];
        intr.intrEp = intrEp & 0x0fU;
        intr.intrMaxPkt = maxPkt;
        intr.reportVirt = (volatile UInt8 *)intr.reportMem->getBytesNoCopy();
        intr.reportPhys = intr.reportMem->getPhysicalAddress();
        intr.reportCap = reportLen;
    }

    UInt8 cc = 0;
    UInt32 slotOut = 0;
    bool ok = doCommand(sr.inputCtxMem->getPhysicalAddress(), 0,
                        TRB_SET_TYPE(TRB_TYPE_CONFIGURE_EP) | TRB_SET_SLOT(slotId),
                        &cc, &slotOut, 1000);
    if (!ok || cc != TRB_CC_SUCCESS) {
        XHCI_Log("markSlotAsHub failed slot=%u cc=%u", slotId, cc);
        finishTransfer(slotId, 1);
        return false;
    }
    finishTransfer(slotId, 1);
    return true;
}

bool EdenXHCIPort::hubGetDescriptor(UInt32 slotId, bool superSpeed, void *buf, UInt16 len)
{
    USBSetupPacket setup = { USB_HUB_REQTYPE_GET_HUB_DESC, USB_REQ_GET_DESCRIPTOR,
        (UInt16)((superSpeed ? USB_DESC_HUB_SS : USB_DESC_HUB) << 8), 0, len };
    return controlTransfer(slotId, setup, buf, len, true);
}

/* USB 3.x SET_HUB_DEPTH (SS-hub-only class request, wValue = tier depth from
 * the root hub, 0-based). Real SuperSpeed hub silicon has been observed to
 * refuse to route any traffic - including Address Device for a downstream
 * device - to its ports until this is sent, even at depth 0 (root-attached).
 * Must run after SET_CONFIGURATION and before powering/enumerating ports. */
bool EdenXHCIPort::hubSetDepth(UInt32 slotId, UInt16 depth)
{
    USBSetupPacket setup = { USB_HUB_REQTYPE_SET_HUB_DEPTH, USB_REQ_SET_HUB_DEPTH,
        depth, 0, 0 };
    return controlTransfer(slotId, setup, NULL, 0, false);
}

bool EdenXHCIPort::hubSetPortFeature(UInt32 slotId, UInt8 port1based, UInt16 feature)
{
    USBSetupPacket setup = { USB_HUB_REQTYPE_SET_PORT_FEAT, 3 /* SET_FEATURE */,
        feature, port1based, 0 };
    return controlTransfer(slotId, setup, NULL, 0, false);
}

bool EdenXHCIPort::hubClearPortFeature(UInt32 slotId, UInt8 port1based, UInt16 feature)
{
    USBSetupPacket setup = { USB_HUB_REQTYPE_CLEAR_PORT_FEAT, 1 /* CLEAR_FEATURE */,
        feature, port1based, 0 };
    return controlTransfer(slotId, setup, NULL, 0, false);
}

bool EdenXHCIPort::hubGetPortStatus(UInt32 slotId, UInt8 port1based, UInt32 *outStatus)
{
    USBSetupPacket setup = { USB_HUB_REQTYPE_GET_PORT_STATUS, 0 /* GET_STATUS */,
        0, port1based, 4 };
    UInt32 status = 0;
    if (!controlTransfer(slotId, setup, &status, 4, true)) return false;
    if (outStatus) *outStatus = status;
    return true;
}

bool EdenXHCIPort::hubGetHubStatus(UInt32 slotId, UInt32 *outStatus)
{
    USBSetupPacket setup = { USB_HUB_REQTYPE_GET_HUB_STATUS, 0 /* GET_STATUS */,
        0, 0, 4 };
    UInt32 status = 0;
    if (!controlTransfer(slotId, setup, &status, 4, true)) return false;
    if (outStatus) *outStatus = status;
    return true;
}

bool EdenXHCIPort::hubClearHubFeature(UInt32 slotId, UInt16 feature)
{
    USBSetupPacket setup = { USB_HUB_REQTYPE_CLEAR_HUB_FEAT, 1 /* CLEAR_FEATURE */,
        feature, 0, 0 };
    return controlTransfer(slotId, setup, NULL, 0, false);
}

bool EdenXHCIPort::enumerateHubPort(UInt32 hubSlotId, UInt32 rootPort0based, UInt32 hubRouteString,
                                     UInt8 port1based, bool superSpeedHub, int depth)
{
    if (depth >= 4) {
        XHCI_Log("Hub slot=%u port=%u: depth limit reached (%d), skipping", hubSlotId, port1based, depth);
        return false;
    }

    hubSetPortFeature(hubSlotId, port1based, USB_HUB_FEAT_PORT_POWER);
    IOSleep(20);

    UInt32 status = 0;
    bool connected = false;
    for (int i = 0; i < 10; i++) {
        if (!hubGetPortStatus(hubSlotId, port1based, &status)) break;
        if (status & USB_PORTSTATUS_CONNECTION) { connected = true; break; }
        IOSleep(25);
    }
    if (!connected) {
        XHCI_Log("Hub slot=%u port=%u: no connection, status=%08x", hubSlotId, port1based, status);
        return false;
    }
    XHCI_Log("Hub slot=%u port=%u: device connected, status=%08x", hubSlotId, port1based, status);

    /* Unlike a root xHCI port (which the host controller itself resets and
     * trains before we ever see it), a hub does NOT reset the downstream
     * device for us: link training to U0 only brings the *link* up, leaving
     * a SuperSpeed device in Powered state. It stays there - unable to ACK a
     * SET_ADDRESS - until the hub drives a real port reset that moves it to
     * Default. So always issue PORT_RESET here; skipping it (even when the
     * port already reads Enabled+U0) is exactly why Address Device came back
     * cc=4. Both the SuperSpeed C_RESET and C_BH_RESET (warm reset) change
     * bits count as completion. */
    clearHubPortChanges(hubSlotId, port1based, superSpeedHub, status);
    if (!hubSetPortFeature(hubSlotId, port1based, USB_HUB_FEAT_PORT_RESET)) return false;

    bool resetDone = false;
    for (int i = 0; i < 25; i++) {
        if (!hubGetPortStatus(hubSlotId, port1based, &status)) break;
        if (status & (USB_PORTCHANGE_C_RESET | USB_PORTCHANGE_C_BH_RESET)) { resetDone = true; break; }
        IOSleep(10);
    }
    clearHubPortChanges(hubSlotId, port1based, superSpeedHub, status);
    if (!resetDone || !(status & USB_PORTSTATUS_CONNECTION)) {
        XHCI_Log("Hub slot=%u port=%u: reset never completed, status=%08x", hubSlotId, port1based, status);
        return false;
    }

    /* USB TRSTRCY: after reset completes the device needs a recovery window
     * before it will accept SET_ADDRESS. QEMU tolerates zero delay, real
     * silicon does not - skipping it is the second half of the cc=4 bug.
     * Start generous (50ms) to confirm; tune down once it enumerates. */
    IOSleep(50);

    UInt32 speed;
    if (superSpeedHub) {
        speed = 4;
    } else if (status & USB_PORTSTATUS_HIGH_SPEED) {
        speed = 3;
    } else if (status & USB_PORTSTATUS_LOW_SPEED) {
        speed = 2;
    } else {
        speed = 1; /* full speed */
    }
    XHCI_Log("Hub slot=%u port=%u: reset complete, speed=%u status=%08x", hubSlotId, port1based, speed, status);

    /* Route String nibbles are assigned tier-by-tier, least-significant
     * first (tier 1 = directly downstream of the root port). hubRouteString
     * is whatever route got the parent hub itself addressed (0 if the hub
     * sits directly on a root port); OR in this port's own nibble at the
     * next free tier. */
    UInt32 routeString = 0;
    for (int nib = 0; nib < 5; nib++) {
        if (((hubRouteString >> (nib * 4)) & 0xF) == 0) {
            routeString = hubRouteString | ((UInt32)(port1based & 0xF) << (nib * 4));
            break;
        }
    }

    UInt32 slotId = 0;
    if (!enableSlot(&slotId)) return false;
    XHCI_Log("Hub slot=%u port=%u: slot %u enabled, route=%05x", hubSlotId, port1based, slotId, routeString);
    fSlotParentHub[slotId] = (UInt8)hubSlotId;
    fSlotParentPort[slotId] = port1based;

    UInt16 maxPkt0 = 8;
    /* TT routing only applies to a Low-/Full-Speed device whose immediate
     * parent is a High-Speed hub; a SuperSpeed hub's downstream ports are
     * SuperSpeed-only (non-SS devices attach via its USB2 companion hub
     * instead), so there's never a TT to reference there. */
    bool needsTT = !superSpeedHub && (speed == 1 || speed == 2);
    UInt32 ttHubSlot = needsTT ? hubSlotId : 0;
    UInt32 ttPortNum = needsTT ? port1based : 0;
    if (!addressDevice(slotId, rootPort0based, routeString, speed, maxPkt0, ttHubSlot, ttPortNum)) {
        bool disabled = disableSlot(slotId);
        freeSlotResources(slotId, disabled);
        return false;
    }

    if (!enumerateSlotDevice(slotId, rootPort0based, routeString, speed, depth + 1)) {
        bool disabled = disableSlot(slotId);
        freeSlotResources(slotId, disabled);
        return false;
    }
    return true;
}

/* Given an addressed slot, decide whether it's a hub (recurse into its
 * downstream ports) or a candidate mass storage device (search for a
 * bulk-only MSC interface and, if found, publish a disk nub). */
bool EdenXHCIPort::enumerateSlotDevice(UInt32 slotId, UInt32 rootPort0based, UInt32 routeString,
                                        UInt32 speed, int depth)
{
    USBDeviceDescriptor devDesc;
    bzero(&devDesc, sizeof(devDesc));
    USBSetupPacket getDevDesc8 = { 0x80, USB_REQ_GET_DESCRIPTOR,
                                   (UInt16)(USB_DESC_DEVICE << 8), 0, 8 };
    if (!readDescriptor(slotId, getDevDesc8, &devDesc, 8)) return false;
    UInt8 mps0 = devDesc.bMaxPacketSize0;
    if (speed == 1 && mps0 != 64) {
        if (mps0 != 8 && mps0 != 16 && mps0 != 32) return false;
        if (!evaluateEP0MaxPacket(slotId, mps0)) return false;
    }
    USBSetupPacket getDevDesc = { 0x80, USB_REQ_GET_DESCRIPTOR,
                                  (UInt16)(USB_DESC_DEVICE << 8), 0, sizeof(devDesc) };
    if (!readDescriptor(slotId, getDevDesc, &devDesc, sizeof(devDesc))) return false;
    char mfgStr[64], prodStr[64];
    mfgStr[0] = 0; prodStr[0] = 0;
    if (devDesc.iManufacturer) getStringDescriptor(slotId, devDesc.iManufacturer, mfgStr, sizeof(mfgStr));
    if (devDesc.iProduct)      getStringDescriptor(slotId, devDesc.iProduct, prodStr, sizeof(prodStr));
    XHCI_Log("slot %u (route=%05x): device class=%02x subclass=%02x proto=%02x vid=%04x pid=%04x cfgs=%u mfg='%s' prod='%s'",
            slotId, routeString, devDesc.bDeviceClass, devDesc.bDeviceSubClass,
            devDesc.bDeviceProtocol, devDesc.idVendor, devDesc.idProduct, devDesc.bNumConfigurations,
            mfgStr, prodStr);

    if (devDesc.bNumConfigurations == 0) return false;

    /* Read config descriptor header first to learn wTotalLength, then re-read full blob. */
    USBConfigDescriptor cfgHdr;
    bzero(&cfgHdr, sizeof(cfgHdr));
    USBSetupPacket getCfgHdr = { 0x80, USB_REQ_GET_DESCRIPTOR,
                                (UInt16)(USB_DESC_CONFIGURATION << 8), 0, sizeof(cfgHdr) };
    if (!readDescriptor(slotId, getCfgHdr, &cfgHdr, sizeof(cfgHdr))) return false;

    UInt16 totalLen = cfgHdr.wTotalLength;
    if (totalLen < sizeof(cfgHdr) || totalLen > 512) return false;

    uint8_t *cfgBuf = (uint8_t *)IOMalloc(totalLen);
    if (!cfgBuf) return false;
    USBSetupPacket getCfgFull = { 0x80, USB_REQ_GET_DESCRIPTOR,
                                 (UInt16)(USB_DESC_CONFIGURATION << 8), 0, totalLen };
    if (!readDescriptor(slotId, getCfgFull, cfgBuf, totalLen)) { IOFree(cfgBuf, totalLen); return false; }
    UInt8 cfgValue = cfgHdr.bConfigurationValue;

    /* While we still have the config blob: a hub's interrupt IN (status
     * change) endpoint. Real xHCI silicon has been observed to require this
     * endpoint actually be configured (not just the slot context's Hub bit)
     * before it will forward traffic to the hub's downstream ports at all -
     * without it, Address Device for any device behind the hub fails with
     * cc=4 (USB Transaction Error) even though the hub's own control
     * transfers all work fine. This is the same endpoint used for the USB
     * status-change bitmap. */
    UInt8 hubIntrEp = 0;
    UInt16 hubIntrMaxPkt = 0;
    UInt8 hubIntrInterval = 0;
    {
        UInt32 off = 0;
        bool inHubIface = false;
        while (off + 2 <= totalLen) {
            UInt8 len = cfgBuf[off];
            UInt8 type = cfgBuf[off + 1];
            if (len < 2 || off + len > totalLen) break;
            if (type == 4 && len >= sizeof(USBInterfaceDescriptor)) {
                USBInterfaceDescriptor *ifd = (USBInterfaceDescriptor *)(cfgBuf + off);
                inHubIface = (ifd->bInterfaceClass == USB_DEV_CLASS_HUB);
            } else if (type == 5 && inHubIface && len >= sizeof(USBEndpointDescriptor)) {
                USBEndpointDescriptor *epd = (USBEndpointDescriptor *)(cfgBuf + off);
                if ((epd->bmAttributes & USB_EP_TYPE_MASK) == 3 /* interrupt */ &&
                    (epd->bEndpointAddress & USB_EP_DIR_IN) && !hubIntrEp) {
                    hubIntrEp = epd->bEndpointAddress & USB_EP_ADDR_MASK;
                    hubIntrMaxPkt = epd->wMaxPacketSize;
                    hubIntrInterval = epd->bInterval;
                }
            }
            off += len;
        }
    }
    IOFree(cfgBuf, totalLen);

    USBSetupPacket setCfg = { 0x00, USB_REQ_SET_CONFIGURATION, cfgValue, 0, 0 };
    if (!controlTransfer(slotId, setCfg, NULL, 0, false)) return false;

    if (devDesc.bDeviceClass == USB_DEV_CLASS_HUB) {
        if (depth >= 4) {
            XHCI_Log("slot %u: hub nesting too deep (depth=%d), not descending further", slotId, depth);
            return false;
        }
        bool superSpeedHub = (devDesc.bDeviceProtocol == USB_HUB_PROTO_SUPERSPEED);
        if (superSpeedHub && !hubSetDepth(slotId, (UInt16)depth)) {
            XHCI_Log("slot %u: SET_HUB_DEPTH(%d) failed", slotId, depth);
            return false;
        }
        UInt8 hubDescBuf[16];
        bzero(hubDescBuf, sizeof(hubDescBuf));
        if (!hubGetDescriptor(slotId, superSpeedHub, hubDescBuf, sizeof(hubDescBuf))) {
            XHCI_Log("slot %u: hub descriptor read failed", slotId);
            return false;
        }
        UInt8 numPorts = hubDescBuf[2];
        UInt32 powerGoodMs = ((UInt32)hubDescBuf[5]) * 2;
        if (powerGoodMs < 100) powerGoodMs = 100;
        if (powerGoodMs > 1000) powerGoodMs = 1000;
        XHCI_Log("slot %u: %s hub, %u downstream ports, intrEp=%u(%u), powerGood=%ums",
                slotId, superSpeedHub ? "SuperSpeed" : "USB2", numPorts,
                hubIntrEp, hubIntrMaxPkt, powerGoodMs);
        if (numPorts == 0 || numPorts > 32) return false;

        bool multiTT = (!superSpeedHub && devDesc.bDeviceProtocol == 2);
        if (!markSlotAsHub(slotId, numPorts, multiTT, hubIntrEp, hubIntrMaxPkt, hubIntrInterval))
            return false;
        if (!registerHub(slotId, rootPort0based, routeString, numPorts, superSpeedHub,
                         hubIntrEp, hubIntrMaxPkt, hubIntrInterval, (UInt8)depth))
            return false;

        for (UInt8 p = 1; p <= numPorts; p++)
            hubSetPortFeature(slotId, p, USB_HUB_FEAT_PORT_POWER);
        IOSleep(powerGoodMs);

        for (UInt8 p = 1; p <= numPorts; p++) {
            UInt32 portStatus = 0;
            bool statusOk = hubGetPortStatus(slotId, p, &portStatus);
            bool ok = enumerateHubPort(slotId, rootPort0based, routeString, p, superSpeedHub,
                                       depth);
            if (!ok && statusOk && (portStatus & USB_PORTSTATUS_CONNECTION))
                scheduleHubPortRetry(slotId, p);
        }
        /* A working hub is valuable even when empty or when its only child
         * failed to enumerate: keep its slot and status-change endpoint
         * registered so later connections and bounded retries are observed. */
        return true;
    }

    /* Not a hub: walk descriptors for a Mass Storage / SCSI / Bulk-Only
     * interface + its bulk endpoints. Re-fetch the config blob since we
     * freed it above before deciding whether to take the hub path. */
    cfgBuf = (uint8_t *)IOMalloc(totalLen);
    if (!cfgBuf) return false;
    if (!readDescriptor(slotId, getCfgFull, cfgBuf, totalLen)) { IOFree(cfgBuf, totalLen); return false; }

    bool foundMSC = false;
    UInt8 bulkInEp = 0, bulkOutEp = 0;
    UInt16 bulkInMaxPkt = 0, bulkOutMaxPkt = 0;

    UInt32 off = 0;
    bool inMSCInterface = false;
    while (off + 2 <= totalLen) {
        UInt8 len = cfgBuf[off];
        UInt8 type = cfgBuf[off + 1];
        if (len < 2 || off + len > totalLen) break;

        if (type == 4 /* interface */ && len >= sizeof(USBInterfaceDescriptor)) {
            USBInterfaceDescriptor *ifd = (USBInterfaceDescriptor *)(cfgBuf + off);
            inMSCInterface = (ifd->bInterfaceClass == USB_IF_CLASS_MASS_STORAGE &&
                              ifd->bInterfaceSubClass == USB_IF_SUBCLASS_SCSI &&
                              ifd->bInterfaceProtocol == USB_IF_PROTOCOL_BULK_ONLY);
            if (inMSCInterface) foundMSC = true;
        } else if (type == 5 /* endpoint */ && len >= sizeof(USBEndpointDescriptor)) {
            USBEndpointDescriptor *epd = (USBEndpointDescriptor *)(cfgBuf + off);
            if (inMSCInterface && (epd->bmAttributes & USB_EP_TYPE_MASK) == USB_EP_TYPE_BULK) {
                if (epd->bEndpointAddress & USB_EP_DIR_IN) {
                    bulkInEp = epd->bEndpointAddress & USB_EP_ADDR_MASK;
                    bulkInMaxPkt = epd->wMaxPacketSize;
                } else {
                    bulkOutEp = epd->bEndpointAddress & USB_EP_ADDR_MASK;
                    bulkOutMaxPkt = epd->wMaxPacketSize;
                }
            }
        }
        off += len;
    }
    IOFree(cfgBuf, totalLen);

    if (!foundMSC || !bulkInEp || !bulkOutEp) {
        XHCI_Log("slot %u: no bulk-only mass storage interface found; publishing generic USB device", slotId);

        /* Not one of our hand-special-cased device types - hand it to the
         * generic IOUSBController/IOUSBDevice/IOUSBInterface stack instead
         * of dropping it, so IOKit personality matching (IOUSBCompositeDriver
         * etc) gets a chance at it. */
        if (!fUSBBus) return false;

        UInt64 devToken = currentSlotToken(slotId);
        if (devToken == 0) return false;
        IOUSBDevice *dev = fUSBBus->CreateAndConfigureDevice(slotId, (UInt8)speed, devDesc.bMaxPacketSize0);
        if (!dev) {
            XHCI_Log("slot %u: generic IOUSBDevice creation failed", slotId);
            return false;
        }
        dev->SetControllerToken(devToken);
        if (!dev->attach(this)) {
            dev->release();
            return false;
        }
        if (!dev->start(this)) {
            dev->detach(this);
            dev->release();
            return false;
        }
        if (fEventWaitLock) IOLockLock(fEventWaitLock);
        fUSBDevices[slotId] = dev;
        if (fEventWaitLock) IOLockUnlock(fEventWaitLock);
        /* Do NOT call dev->SetConfiguration() here: IOUSBCompositeDriver
         * (matched below via registerService()) does exactly that as its
         * entire job - "the driver itself essentially just calls
         * SetConfiguration()" per its own header comment. Calling it
         * ourselves too meant every generic USB device got configured
         * twice, independently, by two different callers, each publishing
         * its own IOUSBInterface nub for the same physical interface -
         * observed as every USB HID device (keyboard, mouse) starting
         * twice and producing doubled/stuck-feeling input. */
        dev->registerService();

        return true;
    }
    XHCI_Log("slot %u: MSC interface found, bulkIn=ep%u(%u) bulkOut=ep%u(%u)",
            slotId, bulkInEp, bulkInMaxPkt, bulkOutEp, bulkOutMaxPkt);

    if (!configureBulkEndpoints(slotId, bulkInEp, bulkInMaxPkt, bulkOutEp, bulkOutMaxPkt))
        return false;

    /* Record + publish nub; EdenXHCIMassStorageDisk fills capacity via SCSI INQUIRY/READ CAPACITY. */
    int idx = -1;
    for (int i = 0; i < 16; i++) if (!fMSC[i].valid) { idx = i; break; }
    if (idx < 0) return false;

    UInt64 mscToken = currentSlotToken(slotId);
    if (mscToken == 0) return false;
    MSCDevice &m = fMSC[idx];
    bzero(&m, sizeof(m));
    m.valid = true;
    m.slotId = slotId;
    m.token = mscToken;
    m.portNum = (UInt8)rootPort0based;
    m.bulkInEp = bulkInEp;
    m.bulkOutEp = bulkOutEp;
    m.bulkMaxPacket = bulkInMaxPkt;

    EdenXHCIMassStorageDisk *disk = new EdenXHCIMassStorageDisk;
    if (!disk) {
        m.valid = false;
        return false;
    }
    if (!disk->initWithPort(this, idx) || !disk->attach(this)) {
        disk->release();
        m.valid = false;
        m.token = 0;
        return false;
    }
    fDiskNubs[idx] = disk;
    if (!disk->start(this)) {
        XHCI_Log("slot %u: nub start() failed", slotId);
        disk->detach(this);
        disk->release();
        fDiskNubs[idx] = NULL;
        m.valid = false;
        m.token = 0;
        return false;
    }
    disk->registerService();
    return true;
}

/* Full enumeration: Enable Slot -> Address -> GET_DESCRIPTOR -> hub or MSC */
bool EdenXHCIPort::tryEnumerateMassStorage(UInt32 port0based, UInt32 speed)
{
    if (speed == 0) {
        speed = XHCI_PORTSC_SPEED(portRead32(port0based, XHCI_PORTSC));
    }

    UInt32 slotId = 0;
    if (!enableSlot(&slotId)) return false;
    XHCI_Log("Port %u: slot %u enabled", port0based, slotId);
    fSlotParentHub[slotId] = 0;
    fSlotParentPort[slotId] = 0;

    UInt16 maxPkt0 = 8;
    if (!addressDevice(slotId, port0based, 0, speed, maxPkt0)) {
        bool disabled = disableSlot(slotId);
        freeSlotResources(slotId, disabled);
        return false;
    }

    if (!enumerateSlotDevice(slotId, port0based, 0, speed, 0)) {
        bool disabled = disableSlot(slotId);
        freeSlotResources(slotId, disabled);
        return false;
    }
    return true;
}

IOReturn EdenXHCIPort::botTransfer(UInt32 mscIndex, UInt64 ownerToken,
                                    const void *cbwCB, UInt8 cbwLen,
                                    UInt32 dataLen, bool dataIn,
                                    IOMemoryDescriptor *buffer, UInt64 bufOff)
{
    if (mscIndex >= 16 || ownerToken == 0)
        return kIOReturnNoDevice;
    if (fBotLock) IOLockLock(fBotLock);

    UInt32 slotId = 0;
    UInt8 bulkInEp = 0, bulkOutEp = 0;
    bool entryValid = false;
    if (fEventWaitLock) IOLockLock(fEventWaitLock);
    if (fMSC[mscIndex].valid && fMSC[mscIndex].token == ownerToken) {
        UInt32 s = fMSC[mscIndex].slotId;
        if (s > 0 && s < 64 && fSlotToken[s] == ownerToken && !fSlotGoingAway[s]) {
            slotId = s;
            bulkInEp = fMSC[mscIndex].bulkInEp;
            bulkOutEp = fMSC[mscIndex].bulkOutEp;
            entryValid = true;
        }
    }
    if (fEventWaitLock) IOLockUnlock(fEventWaitLock);
    if (!entryValid) {
        if (fBotLock) IOLockUnlock(fBotLock);
        return kIOReturnNoDevice;
    }

    /* BOT is a multi-phase transaction sharing one CBW/data/CSW stream:
     * concurrent callers (pagein vs HFS writes) must not interleave phases
     * or the device stalls the next CBW and the endpoint halts for good. */
    static UInt32 tag = 1;
    UInt64 mask = 0xFFFFFFFFFFFFFFFFULL;
    IOReturn result = kIOReturnIOError;
    bool statusOk = false;
    bool ok = false;

    IOBufferMemoryDescriptor *cbwMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut, sizeof(USBBOTCommandBlockWrapper), mask);
    if (!cbwMem) {
        if (fBotLock) IOLockUnlock(fBotLock);
        return kIOReturnNoMemory;
    }
    USBBOTCommandBlockWrapper *cbw = (USBBOTCommandBlockWrapper *)cbwMem->getBytesNoCopy();
    bzero(cbw, sizeof(*cbw));
    UInt32 thisTag = tag++;
    cbw->dCBWSignature = BOT_CBW_SIGNATURE;
    cbw->dCBWTag = thisTag;
    cbw->dCBWDataTransferLength = dataLen;
    cbw->bmCBWFlags = dataIn ? 0x80 : 0x00;
    cbw->bCBWLUN = 0;
    cbw->bCBWCBLength = cbwLen;
    bcopy(cbwCB, cbw->CBWCB, cbwLen);

    IOReturn status = kIOReturnError;
    ok = bulkTransferOwned(slotId, ownerToken, bulkOutEp, false, cbwMem,
                           sizeof(*cbw), 2000, NULL, &status);
    if (!ok && status == kIOReturnNoDevice)
        result = kIOReturnNoDevice;

    if (ok && dataLen > 0) {
        IOBufferMemoryDescriptor *xferMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut, dataLen, mask);
        if (!xferMem) {
            cbwMem->release();
            if (fBotLock) IOLockUnlock(fBotLock);
            return kIOReturnNoMemory;
        }
        if (!dataIn && buffer) buffer->readBytes(bufOff, xferMem->getBytesNoCopy(), dataLen);

        status = kIOReturnError;
        ok = bulkTransferOwned(slotId, ownerToken, dataIn ? bulkInEp : bulkOutEp, dataIn,
                               xferMem, dataLen, 5000, NULL, &status);

        if (ok && dataIn && buffer) buffer->writeBytes(bufOff, xferMem->getBytesNoCopy(), dataLen);
        if (!ok && status == kIOReturnNoDevice)
            result = kIOReturnNoDevice;
        xferMem->release();
    }

    if (ok) {
        IOBufferMemoryDescriptor *cswMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut, sizeof(USBBOTCommandStatusWrapper), mask);
        if (cswMem) {
            for (int cswTry = 0; cswTry < 2; cswTry++) {
                bzero(cswMem->getBytesNoCopy(), sizeof(USBBOTCommandStatusWrapper));
                IOReturn cswStatus = kIOReturnError;
                bool cswOk = bulkTransferOwned(slotId, ownerToken, bulkInEp, true,
                                               cswMem, sizeof(USBBOTCommandStatusWrapper),
                                               2000, NULL, &cswStatus);
                if (cswOk) {
                    USBBOTCommandStatusWrapper *csw = (USBBOTCommandStatusWrapper *)cswMem->getBytesNoCopy();
                    statusOk = (csw->dCSWSignature == BOT_CSW_SIGNATURE &&
                                csw->dCSWTag == thisTag &&
                                csw->bCSWStatus == 0);
                    if (!statusOk)
                        XHCI_Log("BOT CSW sig=%08x tag=%08x (want %08x) status=%u",
                                 csw->dCSWSignature, csw->dCSWTag, thisTag, csw->bCSWStatus);
                    break;
                }
                /* A stale slot/generation must never touch a replacement
                 * device; propagate NoDevice without recovery/retry. */
                if (cswStatus == kIOReturnNoDevice || !slotOwned(slotId, ownerToken)) {
                    result = kIOReturnNoDevice;
                    break;
                }
                /* BOT §6.7.2: if CSW stalls once, clear halt and retry CSW read. */
                if (cswTry == 0) {
                    bool recovered = recoverHaltedEndpointOwned(slotId, ownerToken, bulkInEp, true);
                    if (!recovered && !slotOwned(slotId, ownerToken)) {
                        result = kIOReturnNoDevice;
                        break;
                    }
                }
            }
            cswMem->release();
        }
    }

    cbwMem->release();
    if (fBotLock) IOLockUnlock(fBotLock);
    if (statusOk) return kIOReturnSuccess;
    return (result == kIOReturnNoDevice) ? kIOReturnNoDevice : kIOReturnIOError;
}
