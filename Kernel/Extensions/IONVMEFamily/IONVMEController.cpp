// Copyright (c) 2026 The PureDarwin Project, SPDX-License-Identifier: MPL-2.0 OR BSD-2-Clause
#include "IONVMEController.h"
#include "IONVMEDisk.h"

#include <IOKit/IOLib.h>
#include <IOKit/storage/IOStorage.h>
#include <libkern/OSByteOrder.h>
#include <pexpert/pexpert.h>

#define super IOService
OSDefineMetaClassAndStructors(IONVMEController, IOService);

enum {
    NVME_REG_CAP    = 0x0000,
    NVME_REG_VS     = 0x0008,
    NVME_REG_INTMS  = 0x000c,
    NVME_REG_INTMC  = 0x0010,
    NVME_REG_CC     = 0x0014,
    NVME_REG_CSTS   = 0x001c,
    NVME_REG_AQA    = 0x0024,
    NVME_REG_ASQ    = 0x0028,
    NVME_REG_ACQ    = 0x0030,
    NVME_REG_DB     = 0x1000,
};

enum {
    NVME_CC_EN           = 1u << 0,
    NVME_CC_SHN_NONE     = 0u << 14,
    NVME_CC_SHN_NORMAL   = 1u << 14,
    NVME_CC_SHN_MASK     = 3u << 14,
    NVME_CSTS_RDY        = 1u << 0,
    NVME_CSTS_CFS        = 1u << 1,
    NVME_CSTS_SHST_MASK  = 3u << 2,
    NVME_CSTS_SHST_CMPLT = 2u << 2,

    NVME_ADMIN_DELETE_IOSQ   = 0x00,
    NVME_ADMIN_CREATE_IOSQ   = 0x01,
    NVME_ADMIN_DELETE_IOCQ   = 0x04,
    NVME_ADMIN_CREATE_IOCQ   = 0x05,
    NVME_ADMIN_IDENTIFY      = 0x06,
    NVME_ADMIN_SET_FEATURES  = 0x09,

    NVME_FEAT_NUM_QUEUES     = 0x07,

    NVME_IO_FLUSH            = 0x00,
    NVME_IO_WRITE            = 0x01,
    NVME_IO_READ             = 0x02,
    NVME_IO_DSM              = 0x09,
    NVME_DSM_ATTR_DEALLOCATE = 1u << 2,

    NVME_ONCS_DSM            = 1u << 2,
    NVME_SC_SUCCESS          = 0,
};

static bool gNVMEDebug;

static inline void
nvmeDMABarrier(void)
{
#if defined(__aarch64__)
    asm volatile("dsb sy" ::: "memory");
#else
    __sync_synchronize();
#endif
}

static inline void
nvmeReadBarrier(void)
{
#if defined(__aarch64__)
    asm volatile("dmb ishld" ::: "memory");
#else
    __sync_synchronize();
#endif
}

static void
NVMELog(const char *fmt, ...)
{
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf) - 1, fmt, args);
    va_end(args);
    IOLog("IONVMEFamily: %s\n", buf);
}

static void
NVMEDebug(const char *fmt, ...)
{
    if (!gNVMEDebug) return;

    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf) - 1, fmt, args);
    va_end(args);
    IOLog("IONVMEFamily: %s\n", buf);
}

static bool
readMemoryBAR(IOPCIDevice *pci, UInt8 reg, UInt64 *outBase, UInt64 *outSize)
{
    if (!pci || !outBase || !outSize) return false;

    UInt16 savedCmd = pci->configRead16(kIOPCIConfigCommand);
    UInt32 savedLo = pci->configRead32(reg);
    UInt32 savedHi = 0;

    if (savedLo & 1) return false;
    bool is64 = ((savedLo & 0x6) == 0x4);
    if (is64) {
        if (reg > kIOPCIConfigBaseAddress4) return false;
        savedHi = pci->configRead32(reg + 4);
    }

    pci->configWrite16(kIOPCIConfigCommand, savedCmd & ~(UInt16)0x3);
    pci->configWrite32(reg, 0xffffffffU);
    if (is64) pci->configWrite32(reg + 4, 0xffffffffU);

    UInt32 maskLo = pci->configRead32(reg);
    UInt32 maskHi = is64 ? pci->configRead32(reg + 4) : 0xffffffffU;

    pci->configWrite32(reg, savedLo);
    if (is64) pci->configWrite32(reg + 4, savedHi);
    pci->configWrite16(kIOPCIConfigCommand, savedCmd);

    UInt64 base = savedLo & ~0x0fULL;
    UInt64 sizeMask = maskLo & ~0x0fULL;
    if (is64) {
        base |= (UInt64)savedHi << 32;
        sizeMask |= (UInt64)maskHi << 32;
    }
    if (!base || !sizeMask) return false;

    UInt64 size = (~sizeMask) + 1;
    if (!is64) size &= 0xffffffffULL;
    if (size < 0x4000) size = 0x4000;
    if (size > 0x1000000ULL) return false;

    *outBase = base;
    *outSize = size;
    return true;
}

static bool
mapBARFromAssignedAddresses(IOPCIDevice *pci, UInt8 reg,
                            IOMemoryDescriptor **outDesc,
                            IOMemoryMap **outMap)
{
    OSData *assigned;
    const UInt8 *bytes;
    UInt32 len;

    if (!pci || !outDesc || !outMap) return false;
    assigned = OSDynamicCast(OSData, pci->copyProperty(kNVMEAssignedAddrKey));
    if (!assigned) return false;

    bytes = (const UInt8 *)assigned->getBytesNoCopy();
    len = (UInt32)assigned->getLength();
    for (UInt32 off = 0; off + sizeof(IOPCIPhysicalAddress) <= len;
         off += sizeof(IOPCIPhysicalAddress)) {
        const IOPCIPhysicalAddress *a = (const IOPCIPhysicalAddress *)(bytes + off);
        if (a->physHi.s.registerNum != reg || a->physHi.s.space == 1)
            continue;

        UInt64 base = ((UInt64)a->physMid << 32) | a->physLo;
        UInt64 size = ((UInt64)a->lengthHi << 32) | a->lengthLo;
        if (!base || !size) continue;
        if (size < 0x4000) size = 0x4000;

        IOMemoryDescriptor *desc = IOMemoryDescriptor::withPhysicalAddress(
            (IOPhysicalAddress)base, (IOByteCount)size,
            kIODirectionNone | kIOMemoryMapperNone);
        if (!desc) continue;

        IOMemoryMap *map = desc->map(kIOMapAnywhere);
        if (!map) {
            desc->release();
            continue;
        }

        *outDesc = desc;
        *outMap = map;
        assigned->release();
        return true;
    }

    assigned->release();
    return false;
}

IOService *
IONVMEController::probe(IOService *provider, SInt32 *score)
{
    IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, provider);
    if (!pci) return NULL;

    UInt32 classCode = pci->configRead32(kIOPCIConfigRevisionID) >> 8;
    NVMELog("probe vendor=%04x device=%04x class=%06x",
            pci->configRead16(kIOPCIConfigVendorID),
            pci->configRead16(kIOPCIConfigDeviceID), classCode);

    if ((classCode & 0xffff00) != 0x010800)
        return NULL;

    if (score) *score = 4500;
    return super::probe(provider, score);
}

bool
IONVMEController::start(IOService *provider)
{
    PE_parse_boot_argn("nvme_debug", &gNVMEDebug, sizeof(gNVMEDebug));
    if (!super::start(provider)) return false;

    fProvider = OSDynamicCast(IOPCIDevice, provider);
    if (!fProvider) return false;
    fProvider->retain();
    if (!fProvider->open(this)) {
        fProvider->release();
        fProvider = NULL;
        return false;
    }
    fProviderOpen = true;
    fProvider->setMemoryEnable(true);
    fProvider->setBusMasterEnable(true);

    fAdminQueueDepth = kAdminQueueDepth;
    fIOQueueDepth = kMaxIOQueueDepth;
    fNamespaceID = 1;
    fBlockSize = 512;
    fBlockCount = 0;
    fMaxTransferBytes = kMaxTransferCap;
    fPageSizeMin = kPageSize;
    fAdminNextCID = 1;
    fTimeoutMs = 5000;
    fInterruptIndex = -1;

    fAdminLock  = IOLockAlloc();
    fIOLock     = IOLockAlloc();
    fBounceLock = IOLockAlloc();
    fDSMLock    = IOLockAlloc();
    if (!fAdminLock || !fIOLock || !fBounceLock || !fDSMLock) {
        stop(provider);
        return false;
    }

    if (!mapRegisters() || !allocQueues() || !resetController() ||
        !enableController() || !identifyController() ||
        !identifyNamespace(fNamespaceID) || !setNumberOfQueues(1, 1)) {
        NVMELog("controller bring-up failed");
        stop(provider);
        return false;
    }

    if (!setupInterrupt()) {
        NVMELog("no PCI interrupt route, starting async completion thread");
        fPollThreadRunning = true;
        if (kernel_thread_start(pollThreadEntry, this, &fPollThread) != KERN_SUCCESS) {
            fPollThreadRunning = false;
            fPollThread = NULL;
            NVMELog("failed to start completion thread, falling back to sync poll");
        }
    }

    if (!createIOQueues()) {
        NVMELog("I/O queue creation failed");
        stop(provider);
        return false;
    }

    if (fUseInterrupts && !fUseMSI) {
        regWrite32(NVME_REG_INTMC, 0xffffffffU);
        nvmeDMABarrier();
    }

    IONVMEDisk *disk = new IONVMEDisk();
    if (!disk || !disk->initWithController(this) || !disk->attach(this) ||
        !disk->start(this)) {
        NVMELog("disk nub creation failed");
        if (disk) disk->release();
        stop(provider);
        return false;
    }

    fDisk = disk;
    disk->registerService();
    registerService();

    NVMELog("published nvme0 nsid=%u blocks=%llu (%llu MB) blockSize=%u maxXfer=%u qdepth=%u slots=%u%s%s%s model='%s' serial='%s'",
            fNamespaceID, fBlockCount, (fBlockCount * fBlockSize) >> 20,
            fBlockSize, fMaxTransferBytes, fIOQueueDepth, fNumSlots,
            fSupportsDSM ? " dsm" : "",
            fVolatileWriteCache ? " vwc" : "",
            fUseInterrupts ? (fUseMSI ? " msi-interrupt" : " intx-interrupt")
                           : (fPollThreadRunning ? " async-polled" : " sync-polled"),
            fModel, fSerial);
    return true;
}

void
IONVMEController::stop(IOService *provider)
{
    if (fDisk) {
        fDisk->terminate();
        fDisk->release();
        fDisk = NULL;
    }

    if (fIOLock) {
        IOLockLock(fIOLock);
        fStopping = true;
        IOLockWakeup(fIOLock, &fInFlightCount, false);
        IOLockWakeup(fIOLock, &fSlots, false);
        while (fPollThreadRunning)
            IOLockSleep(fIOLock, &fInFlightCount, THREAD_UNINT);
        IOLockUnlock(fIOLock);
    }
    if (fPollThread) {
        thread_deallocate(fPollThread);
        fPollThread = NULL;
    }

    if (fInterruptSource) {
        fInterruptSource->disable();
        if (fWorkLoop)
            fWorkLoop->removeEventSource(fInterruptSource);
        fInterruptSource->release();
        fInterruptSource = NULL;
    }
    if (fWorkLoop) {
        fWorkLoop->release();
        fWorkLoop = NULL;
    }
    fUseInterrupts = false;

    if (fRegs) {
        shutdownController();
    }
    if (fRegMap) {
        fRegMap->release();
        fRegMap = NULL;
        fRegs = NULL;
    }
    if (fRegDesc) {
        fRegDesc->release();
        fRegDesc = NULL;
    }

    freeQueues();

    if (fDSMLock)    { IOLockFree(fDSMLock);    fDSMLock = NULL; }
    if (fBounceLock) { IOLockFree(fBounceLock); fBounceLock = NULL; }
    if (fIOLock)     { IOLockFree(fIOLock);     fIOLock = NULL; }
    if (fAdminLock)  { IOLockFree(fAdminLock);  fAdminLock = NULL; }

    if (fProvider) {
        if (fProviderOpen) {
            fProvider->close(this);
            fProviderOpen = false;
        }
        fProvider->release();
        fProvider = NULL;
    }
    super::stop(provider);
}

void
IONVMEController::free()
{
    fProvider = NULL;
    fRegMap = NULL;
    fRegDesc = NULL;
    fRegs = NULL;
    fWorkLoop = NULL;
    fInterruptSource = NULL;
    fPollThread = NULL;
    fAdminLock = NULL;
    fIOLock = NULL;
    fBounceLock = NULL;
    fDSMLock = NULL;
    fDisk = NULL;
    fAdminSQMem = fAdminCQMem = fIOSQMem = fIOCQMem = NULL;
    fAdminDMAMem = fBounceMem = fDSMMem = NULL;
    super::free();
}

bool
IONVMEController::mapRegisters(void)
{
    IODeviceMemory *range = fProvider->getDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0);
    if (range && range->getLength())
        fRegMap = range->map(kIOMapAnywhere);

    if (!fRegMap)
        mapBARFromAssignedAddresses(fProvider, kIOPCIConfigBaseAddress0, &fRegDesc, &fRegMap);

    if (!fRegMap) {
        UInt64 base = 0, size = 0;
        if (readMemoryBAR(fProvider, kIOPCIConfigBaseAddress0, &base, &size)) {
            fRegDesc = IOMemoryDescriptor::withPhysicalAddress(
                (IOPhysicalAddress)base, (IOByteCount)size,
                kIODirectionNone | kIOMemoryMapperNone);
            if (fRegDesc)
                fRegMap = fRegDesc->map(kIOMapAnywhere);
        }
    }

    if (!fRegMap) {
        NVMELog("failed to map BAR0");
        return false;
    }

    fRegs = (volatile UInt8 *)fRegMap->getVirtualAddress();
    UInt64 cap = regRead64(NVME_REG_CAP);
    UInt32 vs  = regRead32(NVME_REG_VS);
    if (cap == 0 || cap == ~0ULL) {
        NVMELog("invalid CAP=%016llx", cap);
        return false;
    }

    UInt32 mqes   = (UInt32)(cap & 0xffffU) + 1;
    UInt32 to500  = (UInt32)((cap >> 24) & 0xffU);
    UInt32 dstrd  = (UInt32)((cap >> 32) & 0xfU);
    UInt32 mpsmin = (UInt32)((cap >> 48) & 0xfU);

    fDoorbellStride = 4U << dstrd;
    fPageSizeMin = 1U << (12U + mpsmin);
    fTimeoutMs = (to500 > 0) ? (to500 * 500U) : 5000U;
    if (fTimeoutMs < 5000U) fTimeoutMs = 5000U;

    fAdminQueueDepth = kAdminQueueDepth;
    fIOQueueDepth = (mqes < kMaxIOQueueDepth) ? mqes : kMaxIOQueueDepth;
    if (fIOQueueDepth < 2) {
        NVMELog("unsupported MQES=%u", mqes);
        return false;
    }
    fNumSlots = fIOQueueDepth - 1;
    if (fNumSlots > kMaxIOSlots)
        fNumSlots = kMaxIOSlots;

    NVMELog("CAP=%016llx VS=%u.%u.%u MQES=%u DSTRD=%u TO=%ums MPSMIN=%u",
            cap, (vs >> 16) & 0xffffU, (vs >> 8) & 0xffU, vs & 0xffU,
            mqes, fDoorbellStride, fTimeoutMs, fPageSizeMin);
    return true;
}

bool
IONVMEController::allocQueues(void)
{
    UInt64 mask = 0xfffffffffffff000ULL;
    UInt32 adminSQBytes = fAdminQueueDepth * sizeof(NVMeCommand);
    UInt32 adminCQBytes = fAdminQueueDepth * sizeof(NVMeCompletion);
    UInt32 ioSQBytes    = fIOQueueDepth * sizeof(NVMeCommand);
    UInt32 ioCQBytes    = fIOQueueDepth * sizeof(NVMeCompletion);
    if (adminSQBytes < kPageSize) adminSQBytes = kPageSize;
    if (adminCQBytes < kPageSize) adminCQBytes = kPageSize;
    if (ioSQBytes < kPageSize)    ioSQBytes = kPageSize;
    if (ioCQBytes < kPageSize)    ioCQBytes = kPageSize;

    fAdminSQMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        adminSQBytes, mask);
    fAdminCQMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        adminCQBytes, mask);
    fIOSQMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        ioSQBytes, mask);
    fIOCQMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        ioCQBytes, mask);
    fAdminDMAMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        kPageSize, mask);
    fBounceMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        kBounceBytes, mask);
    fDSMMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        kPageSize, mask);

    if (!fAdminSQMem || !fAdminCQMem || !fIOSQMem || !fIOCQMem ||
        !fAdminDMAMem || !fBounceMem || !fDSMMem) {
        freeQueues();
        return false;
    }

    fAdminSQ      = (volatile NVMeCommand *)fAdminSQMem->getBytesNoCopy();
    fAdminCQ      = (volatile NVMeCompletion *)fAdminCQMem->getBytesNoCopy();
    fIOSQ         = (volatile NVMeCommand *)fIOSQMem->getBytesNoCopy();
    fIOCQ         = (volatile NVMeCompletion *)fIOCQMem->getBytesNoCopy();
    fAdminDMABuf  = fAdminDMAMem->getBytesNoCopy();
    fAdminDMAPhys = fAdminDMAMem->getPhysicalAddress();
    fBounceBuf    = fBounceMem->getBytesNoCopy();
    fBouncePhys   = fBounceMem->getPhysicalAddress();
    fDSMBuf       = (NVMeDSMRange *)fDSMMem->getBytesNoCopy();
    fDSMPhys      = fDSMMem->getPhysicalAddress();

    bzero((void *)fAdminSQ, adminSQBytes);
    bzero((void *)fAdminCQ, adminCQBytes);
    bzero((void *)fIOSQ, ioSQBytes);
    bzero((void *)fIOCQ, ioCQBytes);
    bzero(fAdminDMABuf, kPageSize);
    bzero(fBounceBuf, kBounceBytes);
    bzero(fDSMBuf, kPageSize);

    bzero(fSlots, sizeof(fSlots));
    for (UInt32 i = 0; i < fNumSlots; i++) {
        fSlots[i].prpMem = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task, kIOMemoryPhysicallyContiguous | kIODirectionInOut,
            kPageSize, mask);
        if (!fSlots[i].prpMem) {
            freeQueues();
            return false;
        }
        fSlots[i].prpVirt = (UInt64 *)fSlots[i].prpMem->getBytesNoCopy();
        fSlots[i].prpPhys = fSlots[i].prpMem->getPhysicalAddress();
        bzero(fSlots[i].prpVirt, kPageSize);
    }

    fAdminSQTail = 0;
    fAdminCQHead = 0;
    fIOSQTail = 0;
    fIOCQHead = 0;
    fAdminCQPhase = true;
    fIOCQPhase = true;
    fNextSlotHint = 0;
    fInFlightCount = 0;
    fBarrierWaiters = 0;
    return true;
}

void
IONVMEController::freeQueues(void)
{
    for (UInt32 i = 0; i < kMaxIOSlots; i++) {
        if (fSlots[i].prpMem) {
            fSlots[i].prpMem->release();
            fSlots[i].prpMem = NULL;
        }
        fSlots[i].prpVirt = NULL;
        fSlots[i].prpPhys = 0;
    }
    if (fAdminSQMem)  { fAdminSQMem->release();  fAdminSQMem = NULL; }
    if (fAdminCQMem)  { fAdminCQMem->release();  fAdminCQMem = NULL; }
    if (fIOSQMem)     { fIOSQMem->release();     fIOSQMem = NULL; }
    if (fIOCQMem)     { fIOCQMem->release();     fIOCQMem = NULL; }
    if (fAdminDMAMem) { fAdminDMAMem->release(); fAdminDMAMem = NULL; }
    if (fBounceMem)   { fBounceMem->release();   fBounceMem = NULL; }
    if (fDSMMem)      { fDSMMem->release();      fDSMMem = NULL; }
    fAdminSQ = NULL; fAdminCQ = NULL; fIOSQ = NULL; fIOCQ = NULL;
    fAdminDMABuf = NULL; fAdminDMAPhys = 0;
    fBounceBuf = NULL;   fBouncePhys = 0;
    fDSMBuf = NULL;      fDSMPhys = 0;
}

bool
IONVMEController::resetController(void)
{
    regWrite32(NVME_REG_INTMS, 0xffffffffU);
    UInt32 cc = regRead32(NVME_REG_CC);
    if (cc & NVME_CC_EN) {
        regWrite32(NVME_REG_CC, cc & ~NVME_CC_EN);
        nvmeDMABarrier();
        for (UInt32 i = 0; i < fTimeoutMs; i++) {
            if ((regRead32(NVME_REG_CSTS) & NVME_CSTS_RDY) == 0)
                break;
            IOSleep(1);
        }
    }
    return (regRead32(NVME_REG_CSTS) & NVME_CSTS_RDY) == 0;
}

bool
IONVMEController::enableController(void)
{
    UInt32 aqa = (fAdminQueueDepth - 1) | ((fAdminQueueDepth - 1) << 16);
    regWrite32(NVME_REG_AQA, aqa);
    regWrite64(NVME_REG_ASQ, fAdminSQMem->getPhysicalAddress());
    regWrite64(NVME_REG_ACQ, fAdminCQMem->getPhysicalAddress());
    nvmeDMABarrier();

    // CSS=0 (NVM), MPS=0 (4KB), AMS=0 (RR), IOSQES=6 (64B), IOCQES=4 (16B), EN=1
    UInt32 cc = (6U << 16) | (4U << 20) | NVME_CC_EN;
    regWrite32(NVME_REG_CC, cc);
    nvmeDMABarrier();

    for (UInt32 i = 0; i < fTimeoutMs; i++) {
        UInt32 csts = regRead32(NVME_REG_CSTS);
        if (csts & NVME_CSTS_CFS) {
            NVMELog("controller fatal status during enable CSTS=%08x", csts);
            return false;
        }
        if (csts & NVME_CSTS_RDY)
            return true;
        IOSleep(1);
    }
    NVMELog("timeout waiting for CSTS.RDY=1");
    return false;
}

void
IONVMEController::shutdownController(void)
{
    UInt32 cc = regRead32(NVME_REG_CC);
    if (cc & NVME_CC_EN) {
        cc = (cc & ~NVME_CC_SHN_MASK) | NVME_CC_SHN_NORMAL;
        regWrite32(NVME_REG_CC, cc);
        nvmeDMABarrier();
        for (UInt32 i = 0; i < 1000; i++) {
            if ((regRead32(NVME_REG_CSTS) & NVME_CSTS_SHST_MASK) == NVME_CSTS_SHST_CMPLT)
                break;
            IOSleep(1);
        }
        regWrite32(NVME_REG_CC, cc & ~NVME_CC_EN);
        nvmeDMABarrier();
    }
}

bool
IONVMEController::identifyController(void)
{
    NVMeCommand cmd;
    bzero(&cmd, sizeof(cmd));
    bzero(fAdminDMABuf, kPageSize);
    cmd.opc   = NVME_ADMIN_IDENTIFY;
    cmd.prp1  = OSSwapHostToLittleInt64(fAdminDMAPhys);
    cmd.cdw10 = OSSwapHostToLittleInt32(1); // CNS = Identify Controller
    if (submitAdmin(&cmd, 2000) != kIOReturnSuccess)
        return false;

    const UInt8 *id = (const UInt8 *)fAdminDMABuf;
    trimCopy(fSerial, sizeof(fSerial), id + 4, 20);
    trimCopy(fModel, sizeof(fModel), id + 24, 40);
    trimCopy(fFirmware, sizeof(fFirmware), id + 64, 8);

    UInt8 mdts = id[77];
    UInt16 oncs = 0;
    bcopy(id + 520, &oncs, sizeof(oncs));
    oncs = OSSwapLittleToHostInt16(oncs);
    UInt8 vwc = id[525];

    fSupportsDSM = (oncs & NVME_ONCS_DSM) != 0;
    fVolatileWriteCache = (vwc & 1) != 0;

    if (mdts > 0 && mdts < 20) {
        UInt64 mdtsBytes = (UInt64)fPageSizeMin << mdts;
        if (mdtsBytes < fMaxTransferBytes)
            fMaxTransferBytes = (UInt32)mdtsBytes;
    }
    if (fMaxTransferBytes < kPageSize)
        fMaxTransferBytes = kPageSize;

    NVMELog("identify ctrl serial='%s' model='%s' fw='%s' mdts=%u oncs=0x%04x vwc=%u",
            fSerial, fModel, fFirmware, mdts, oncs, (unsigned)fVolatileWriteCache);
    return true;
}

bool
IONVMEController::identifyNamespace(UInt32 nsid)
{
    NVMeCommand cmd;
    bzero(&cmd, sizeof(cmd));
    bzero(fAdminDMABuf, kPageSize);
    cmd.opc   = NVME_ADMIN_IDENTIFY;
    cmd.nsid  = OSSwapHostToLittleInt32(nsid);
    cmd.prp1  = OSSwapHostToLittleInt64(fAdminDMAPhys);
    cmd.cdw10 = 0; // CNS = Identify Namespace
    if (submitAdmin(&cmd, 2000) != kIOReturnSuccess)
        return false;

    const UInt8 *id = (const UInt8 *)fAdminDMABuf;
    UInt64 nsze = 0, ncap = 0;
    bcopy(id + 0, &nsze, sizeof(nsze));
    bcopy(id + 8, &ncap, sizeof(ncap));
    nsze = OSSwapLittleToHostInt64(nsze);
    ncap = OSSwapLittleToHostInt64(ncap);

    UInt8 flbas = id[26] & 0x0f;
    const UInt8 *lbaf = id + 128 + flbas * 4;
    UInt8 lbads = lbaf[2];
    if (lbads < 9 || lbads > 16 || nsze == 0) {
        NVMELog("invalid namespace identify nsid=%u nsze=%llu flbas=%u lbads=%u",
                nsid, nsze, flbas, lbads);
        return false;
    }

    fNamespaceID = nsid;
    fBlockCount  = nsze;
    fBlockSize   = 1U << lbads;

    UInt64 maxNLBBytes = 65536ULL * fBlockSize;
    if (fMaxTransferBytes > maxNLBBytes)
        fMaxTransferBytes = (UInt32)maxNLBBytes;

    NVMELog("identify ns=%u nsze=%llu ncap=%llu blockSize=%u",
            nsid, nsze, ncap, fBlockSize);
    return true;
}

bool
IONVMEController::setNumberOfQueues(UInt16 sqCount, UInt16 cqCount)
{
    if (sqCount == 0) sqCount = 1;
    if (cqCount == 0) cqCount = 1;

    NVMeCommand cmd;
    bzero(&cmd, sizeof(cmd));
    cmd.opc   = NVME_ADMIN_SET_FEATURES;
    cmd.cdw10 = OSSwapHostToLittleInt32(NVME_FEAT_NUM_QUEUES);
    cmd.cdw11 = OSSwapHostToLittleInt32(((UInt32)(cqCount - 1) << 16) | (UInt32)(sqCount - 1));

    UInt32 result = 0;
    IOReturn ret = submitAdmin(&cmd, 2000, &result);
    if (ret != kIOReturnSuccess) {
        NVMELog("Set Features (Number of Queues) failed ret=0x%x", ret);
        return false;
    }
    UInt32 allocSQ = (result & 0xffffU) + 1;
    UInt32 allocCQ = ((result >> 16) & 0xffffU) + 1;
    NVMELog("Set Features queues allocated: sq=%u cq=%u", allocSQ, allocCQ);
    return true;
}

bool
IONVMEController::setupInterrupt(void)
{
    int chosenIdx = -1;
    bool chosenMSI = false;

    for (int idx = 0; idx < 8; idx++) {
        int type = 0;
        if (fProvider->getInterruptType(idx, &type) != kIOReturnSuccess)
            continue;
        if (type & kIOInterruptTypePCIMessaged) {
            chosenIdx = idx;
            chosenMSI = true;
            break;
        }
        if (chosenIdx < 0) {
            chosenIdx = idx;
            chosenMSI = false;
        }
    }
    if (chosenIdx < 0)
        return false;

    fWorkLoop = IOWorkLoop::workLoop();
    if (!fWorkLoop)
        return false;

    fInterruptSource = IOInterruptEventSource::interruptEventSource(
        this,
        OSMemberFunctionCast(IOInterruptEventAction, this, &IONVMEController::interruptOccurred),
        fProvider,
        chosenIdx);
    if (!fInterruptSource ||
        fWorkLoop->addEventSource(fInterruptSource) != kIOReturnSuccess) {
        if (fInterruptSource) {
            fInterruptSource->release();
            fInterruptSource = NULL;
        }
        fWorkLoop->release();
        fWorkLoop = NULL;
        return false;
    }

    fInterruptIndex = chosenIdx;
    fUseMSI = chosenMSI;
    fUseInterrupts = true;
    fInterruptSource->enable();
    NVMELog("registered PCI interrupt index=%d (%s)", chosenIdx, chosenMSI ? "MSI/MSI-X" : "INTx");
    return true;
}

bool
IONVMEController::createIOQueues(void)
{
    NVMeCommand cmd;

    bzero(&cmd, sizeof(cmd));
    cmd.opc   = NVME_ADMIN_CREATE_IOCQ;
    cmd.prp1  = OSSwapHostToLittleInt64(fIOCQMem->getPhysicalAddress());
    cmd.cdw10 = OSSwapHostToLittleInt32(1U | ((fIOQueueDepth - 1) << 16));
    // PC=1 (physically contiguous), IEN=1 if interrupts enabled, IV=0
    cmd.cdw11 = OSSwapHostToLittleInt32(1U | (fUseInterrupts ? (1U << 1) : 0U));
    if (submitAdmin(&cmd, 2000) != kIOReturnSuccess)
        return false;

    bzero(&cmd, sizeof(cmd));
    cmd.opc   = NVME_ADMIN_CREATE_IOSQ;
    cmd.prp1  = OSSwapHostToLittleInt64(fIOSQMem->getPhysicalAddress());
    cmd.cdw10 = OSSwapHostToLittleInt32(1U | ((fIOQueueDepth - 1) << 16));
    cmd.cdw11 = OSSwapHostToLittleInt32(1U | (1U << 16)); // PC=1, CQID=1
    if (submitAdmin(&cmd, 2000) != kIOReturnSuccess)
        return false;

    return true;
}

IOReturn
IONVMEController::submitAdmin(NVMeCommand *cmd, UInt32 timeoutMs, UInt32 *resultOut)
{
    IOLockLock(fAdminLock);
    UInt16 cid = fAdminNextCID++;
    if (fAdminNextCID == 0) fAdminNextCID = 1;
    cmd->cid = OSSwapHostToLittleInt16(cid);

    bcopy(cmd, (void *)&fAdminSQ[fAdminSQTail], sizeof(*cmd));
    nvmeDMABarrier();
    fAdminSQTail = (UInt16)((fAdminSQTail + 1) % fAdminQueueDepth);
    ringAdminSQDoorbell();

    UInt32 loops = timeoutMs * 20; // 50us per iteration
    for (UInt32 i = 0; i < loops; i++) {
        volatile NVMeCompletion *cqe = &fAdminCQ[fAdminCQHead];
        UInt16 statusField = OSSwapLittleToHostInt16(cqe->status);
        bool phase = (statusField & 1) != 0;
        if (phase == fAdminCQPhase) {
            nvmeReadBarrier();
            UInt16 status = (statusField >> 1) & 0x7fff;
            UInt16 gotCID = OSSwapLittleToHostInt16(cqe->cid);
            UInt32 res    = OSSwapLittleToHostInt32(cqe->result);
            if (resultOut) *resultOut = res;

            fAdminCQHead = (UInt16)((fAdminCQHead + 1) % fAdminQueueDepth);
            if (fAdminCQHead == 0) fAdminCQPhase = !fAdminCQPhase;
            ringAdminCQDoorbell();

            IOLockUnlock(fAdminLock);
            if (gotCID != cid)
                NVMELog("admin completion cid mismatch got=%u want=%u", gotCID, cid);
            if (status == NVME_SC_SUCCESS)
                return kIOReturnSuccess;
            NVMELog("admin opcode=0x%x status=0x%x", cmd->opc, status);
            return kIOReturnError;
        }
        delay_for_interval(50, kMicrosecondScale);
    }

    IOLockUnlock(fAdminLock);
    NVMELog("admin opcode=0x%x timed out", cmd->opc);
    return kIOReturnTimeout;
}

void
IONVMEController::interruptOccurred(IOInterruptEventSource *, int)
{
    drainCompletions();
}

void
IONVMEController::pollThreadEntry(void *param, wait_result_t)
{
    IONVMEController *self = (IONVMEController *)param;
    self->pollLoop();
    thread_terminate(current_thread());
}

void
IONVMEController::pollLoop(void)
{
    CompletedAsync batch[kCompleteBatch];
    IOLockLock(fIOLock);
    while (!fStopping) {
        if (fInFlightCount == 0) {
            IOLockSleep(fIOLock, &fInFlightCount, THREAD_UNINT);
            continue;
        }
        if (hasIOCompletionLocked()) {
            UInt32 doneCount = 0;
            drainCompletionsLocked(batch, kCompleteBatch, &doneCount);
            if (doneCount > 0) {
                IOLockUnlock(fIOLock);
                finishAsyncList(batch, doneCount);
                IOLockLock(fIOLock);
            }
        } else {
            IOLockUnlock(fIOLock);
            delay_for_interval(15, kMicrosecondScale);
            IOLockLock(fIOLock);
        }
    }
    fPollThreadRunning = false;
    IOLockWakeup(fIOLock, &fInFlightCount, false);
    IOLockUnlock(fIOLock);
}

bool
IONVMEController::hasIOCompletionLocked(void) const
{
    if (!fIOCQ) return false;
    UInt16 statusField = OSSwapLittleToHostInt16(fIOCQ[fIOCQHead].status);
    bool phase = (statusField & 1) != 0;
    return phase == fIOCQPhase;
}

void
IONVMEController::drainCompletionsLocked(CompletedAsync *batch, UInt32 maxBatch, UInt32 *outCount)
{
    UInt32 count = 0;
    bool consumed = false;
    bool freedAnySlot = false;

    while (count < maxBatch && hasIOCompletionLocked()) {
        volatile NVMeCompletion *cqe = &fIOCQ[fIOCQHead];
        UInt16 statusField = OSSwapLittleToHostInt16(cqe->status);
        nvmeReadBarrier();
        UInt16 cid = OSSwapLittleToHostInt16(cqe->cid);
        UInt16 sc  = (statusField >> 1) & 0x7fff;

        fIOCQHead = (UInt16)((fIOCQHead + 1) % fIOQueueDepth);
        if (fIOCQHead == 0) fIOCQPhase = !fIOCQPhase;
        consumed = true;

        IOReturn ret = (sc == NVME_SC_SUCCESS) ? kIOReturnSuccess : kIOReturnIOError;
        if (sc != NVME_SC_SUCCESS)
            NVMELog("io completion error cid=%u status=0x%x", cid, sc);

        if (cid >= 1 && cid <= fNumSlots) {
            IOSlot *slot = &fSlots[cid - 1];
            if (slot->inUse) {
                if (fInFlightCount > 0)
                    fInFlightCount--;
                if (slot->async) {
                    batch[count].buffer     = slot->buffer;
                    batch[count].completion = slot->completion;
                    batch[count].status     = ret;
                    batch[count].byteCount  = (ret == kIOReturnSuccess) ? slot->byteCount : 0;
                    count++;
                    slot->buffer = NULL;
                    slot->inUse  = false;
                    freedAnySlot = true;
                } else {
                    slot->status = ret;
                    slot->done   = true;
                    IOLockWakeup(fIOLock, slot, false);
                }
            }
        } else {
            NVMELog("unexpected io completion cid=%u", cid);
        }
    }

    if (consumed) {
        ringIOCQDoorbell();
    }
    if (freedAnySlot) {
        IOLockWakeup(fIOLock, &fSlots, false);
    }
    if (fInFlightCount == 0 && fBarrierWaiters > 0) {
        IOLockWakeup(fIOLock, &fInFlightCount, false);
    }

    *outCount = count;
}

void
IONVMEController::drainCompletions(void)
{
    CompletedAsync batch[kCompleteBatch];
    for (;;) {
        UInt32 doneCount = 0;
        IOLockLock(fIOLock);
        bool hadAny = hasIOCompletionLocked();
        if (hadAny)
            drainCompletionsLocked(batch, kCompleteBatch, &doneCount);
        bool more = hasIOCompletionLocked();
        IOLockUnlock(fIOLock);

        if (doneCount > 0)
            finishAsyncList(batch, doneCount);
        if (!more)
            break;
    }
}

void
IONVMEController::finishAsyncList(CompletedAsync *batch, UInt32 count)
{
    for (UInt32 i = 0; i < count; i++) {
        if (batch[i].buffer)
            batch[i].buffer->complete();
        IOStorage::complete(&batch[i].completion, batch[i].status, batch[i].byteCount);
    }
}

int
IONVMEController::allocSlotLocked(void)
{
    for (UInt32 n = 0; n < fNumSlots; n++) {
        UInt32 idx = (fNextSlotHint + n) % fNumSlots;
        if (!fSlots[idx].inUse) {
            fSlots[idx].inUse     = true;
            fSlots[idx].async     = false;
            fSlots[idx].done      = false;
            fSlots[idx].status    = kIOReturnIOError;
            fSlots[idx].byteCount = 0;
            fSlots[idx].buffer    = NULL;
            fNextSlotHint = (idx + 1) % fNumSlots;
            return (int)idx;
        }
    }
    return -1;
}

bool
IONVMEController::buildPRP(IOMemoryDescriptor *buffer, UInt64 bufferOffset, UInt64 length,
                           IOSlot *slot, UInt64 *outPRP1, UInt64 *outPRP2)
{
    if (!buffer || !slot || length == 0 || length > fMaxTransferBytes)
        return false;

    UInt64 rem = length;
    UInt64 off = bufferOffset;
    UInt32 pageCount = 0;
    UInt64 prp1 = 0;
    UInt64 prp2Temp = 0;

    while (rem > 0) {
        IOByteCount segLen = 0;
        addr64_t segPhys = buffer->getPhysicalSegment((IOByteCount)off, &segLen, kIOMemoryMapperNone);
        if (segPhys == 0 || segLen == 0)
            return false;

        UInt64 take = ((UInt64)segLen < rem) ? (UInt64)segLen : rem;

        if (pageCount == 0) {
            if ((segPhys & 3ULL) != 0)
                return false; // NVMe requires DWORD-aligned PRP1
            UInt64 pageOff = segPhys & (kPageSize - 1ULL);
            UInt64 firstChunk = kPageSize - pageOff;
            if (take < rem && take < firstChunk)
                return false; // mid-page break before page boundary

            prp1 = (UInt64)segPhys;
            pageCount = 1;

            UInt64 step = (take < firstChunk) ? take : firstChunk;
            segPhys += step;
            take    -= step;
            rem     -= step;
            off     += step;
        }

        while (take > 0) {
            if ((segPhys & (kPageSize - 1ULL)) != 0)
                return false; // PRP2 / PRP-list entries must be 4KB-aligned
            if (take < rem && take < kPageSize)
                return false; // non-final segment does not end on 4KB boundary
            if (pageCount >= 1 + kPRPsPerPage)
                return false; // exceeds single 4KB PRP list

            if (pageCount == 1) {
                prp2Temp = (UInt64)segPhys;
                slot->prpVirt[0] = OSSwapHostToLittleInt64((UInt64)segPhys);
            } else {
                slot->prpVirt[pageCount - 1] = OSSwapHostToLittleInt64((UInt64)segPhys);
            }
            pageCount++;

            UInt64 step = (take < kPageSize) ? take : kPageSize;
            segPhys += step;
            take    -= step;
            rem     -= step;
            off     += step;
        }
    }

    *outPRP1 = prp1;
    if (pageCount == 1) {
        *outPRP2 = 0;
    } else if (pageCount == 2) {
        *outPRP2 = prp2Temp;
    } else {
        *outPRP2 = (UInt64)slot->prpPhys;
    }
    return true;
}

void
IONVMEController::buildContiguousPRP(IOPhysicalAddress phys, UInt64 length,
                                     IOSlot *slot, UInt64 *outPRP1, UInt64 *outPRP2)
{
    *outPRP1 = (UInt64)phys;
    if (length <= kPageSize) {
        *outPRP2 = 0;
        return;
    }
    UInt32 pages = (UInt32)((length + kPageSize - 1) / kPageSize);
    if (pages == 2) {
        *outPRP2 = (UInt64)phys + kPageSize;
        return;
    }
    for (UInt32 i = 1; i < pages; i++) {
        slot->prpVirt[i - 1] = OSSwapHostToLittleInt64((UInt64)phys + (UInt64)i * kPageSize);
    }
    *outPRP2 = (UInt64)slot->prpPhys;
}

IOReturn
IONVMEController::submitIOSync(NVMeCommand *cmd, UInt32 timeoutMs)
{
    IOLockLock(fIOLock);
    int slotIdx = -1;
    while (!fStopping) {
        slotIdx = allocSlotLocked();
        if (slotIdx >= 0)
            break;
        IOLockSleep(fIOLock, &fSlots, THREAD_UNINT);
    }
    if (fStopping || slotIdx < 0) {
        IOLockUnlock(fIOLock);
        return kIOReturnNoDevice;
    }

    IOSlot *slot = &fSlots[slotIdx];
    slot->async = false;
    slot->done  = false;

    cmd->cid = OSSwapHostToLittleInt16((UInt16)(slotIdx + 1));
    bcopy(cmd, (void *)&fIOSQ[fIOSQTail], sizeof(*cmd));
    nvmeDMABarrier();
    fIOSQTail = (UInt16)((fIOSQTail + 1) % fIOQueueDepth);
    fInFlightCount++;
    if (!fUseInterrupts && fPollThreadRunning && fInFlightCount == 1)
        IOLockWakeup(fIOLock, &fInFlightCount, false);
    ringIOSQDoorbell();

    IOReturn ret = kIOReturnTimeout;
    if (fUseInterrupts || fPollThreadRunning) {
        AbsoluteTime deadline;
        clock_interval_to_deadline(timeoutMs, kMillisecondScale, &deadline);
        while (!slot->done && !fStopping) {
            int wr = IOLockSleepDeadline(fIOLock, slot, deadline, THREAD_UNINT);
            if (wr == THREAD_TIMED_OUT && !slot->done) {
                // One last check in case an interrupt raced with timeout
                CompletedAsync dummy[kCompleteBatch];
                UInt32 dc = 0;
                drainCompletionsLocked(dummy, kCompleteBatch, &dc);
                if (dc > 0) {
                    IOLockUnlock(fIOLock);
                    finishAsyncList(dummy, dc);
                    IOLockLock(fIOLock);
                }
                if (!slot->done)
                    break;
            }
        }
        ret = slot->done ? slot->status : (fStopping ? kIOReturnNoDevice : kIOReturnTimeout);
    } else {
        // Synchronous poll fallback (only if neither interrupts nor poll thread started)
        UInt32 loops = timeoutMs * 20;
        for (UInt32 i = 0; i < loops && !slot->done && !fStopping; i++) {
            if (hasIOCompletionLocked()) {
                CompletedAsync batch[kCompleteBatch];
                UInt32 dc = 0;
                drainCompletionsLocked(batch, kCompleteBatch, &dc);
                if (dc > 0) {
                    IOLockUnlock(fIOLock);
                    finishAsyncList(batch, dc);
                    IOLockLock(fIOLock);
                }
            } else {
                IOLockUnlock(fIOLock);
                delay_for_interval(50, kMicrosecondScale);
                IOLockLock(fIOLock);
            }
        }
        ret = slot->done ? slot->status : kIOReturnTimeout;
    }

    if (slot->done) {
        slot->inUse = false;
        IOLockWakeup(fIOLock, &fSlots, false);
    } else {
        NVMELog("sync io opcode=0x%x cid=%u timed out", cmd->opc, (unsigned)(slotIdx + 1));
    }
    IOLockUnlock(fIOLock);
    return ret;
}

IOReturn
IONVMEController::readWriteBounce(bool write, UInt64 block, UInt64 nblks,
                                  IOMemoryDescriptor *buffer)
{
    IOLockLock(fBounceLock);
    UInt32 blocksPerChunk = kBounceBytes / fBlockSize;
    if (blocksPerChunk == 0) blocksPerChunk = 1;
    if (blocksPerChunk > 65536) blocksPerChunk = 65536;

    UInt64 done = 0;
    IOReturn ret = kIOReturnSuccess;

    while (done < nblks) {
        UInt32 cur = (UInt32)((nblks - done) > blocksPerChunk ? blocksPerChunk : (nblks - done));
        UInt32 bytes = cur * fBlockSize;

        if (write) {
            IOByteCount got = buffer->readBytes((IOByteCount)(done * fBlockSize), fBounceBuf, bytes);
            if (got != bytes) {
                ret = kIOReturnIOError;
                break;
            }
        }

        // Acquire a temporary PRP list from a free slot for bounce submission
        IOLockLock(fIOLock);
        int slotIdx = -1;
        while (!fStopping) {
            if (fBarrierWaiters == 0) {
                slotIdx = allocSlotLocked();
                if (slotIdx >= 0) break;
            }
            IOLockSleep(fIOLock, &fSlots, THREAD_UNINT);
        }
        if (fStopping || slotIdx < 0) {
            IOLockUnlock(fIOLock);
            ret = kIOReturnNoDevice;
            break;
        }

        IOSlot *slot = &fSlots[slotIdx];
        UInt64 prp1 = 0, prp2 = 0;
        buildContiguousPRP(fBouncePhys, bytes, slot, &prp1, &prp2);

        NVMeCommand cmd;
        bzero(&cmd, sizeof(cmd));
        cmd.opc   = write ? NVME_IO_WRITE : NVME_IO_READ;
        cmd.cid   = OSSwapHostToLittleInt16((UInt16)(slotIdx + 1));
        cmd.nsid  = OSSwapHostToLittleInt32(fNamespaceID);
        cmd.prp1  = OSSwapHostToLittleInt64(prp1);
        cmd.prp2  = OSSwapHostToLittleInt64(prp2);
        UInt64 lba = block + done;
        cmd.cdw10 = OSSwapHostToLittleInt32((UInt32)(lba & 0xffffffffU));
        cmd.cdw11 = OSSwapHostToLittleInt32((UInt32)(lba >> 32));
        cmd.cdw12 = OSSwapHostToLittleInt32(cur - 1);

        slot->async = false;
        slot->done  = false;
        bcopy(&cmd, (void *)&fIOSQ[fIOSQTail], sizeof(cmd));
        nvmeDMABarrier();
        fIOSQTail = (UInt16)((fIOSQTail + 1) % fIOQueueDepth);
        fInFlightCount++;
        if (!fUseInterrupts && fPollThreadRunning && fInFlightCount == 1)
            IOLockWakeup(fIOLock, &fInFlightCount, false);
        ringIOSQDoorbell();

        if (fUseInterrupts || fPollThreadRunning) {
            AbsoluteTime deadline;
            clock_interval_to_deadline(10000, kMillisecondScale, &deadline);
            while (!slot->done && !fStopping) {
                int wr = IOLockSleepDeadline(fIOLock, slot, deadline, THREAD_UNINT);
                if (wr == THREAD_TIMED_OUT && !slot->done)
                    break;
            }
            ret = slot->done ? slot->status : kIOReturnTimeout;
        } else {
            for (UInt32 i = 0; i < 200000 && !slot->done && !fStopping; i++) {
                if (hasIOCompletionLocked()) {
                    CompletedAsync batch[kCompleteBatch];
                    UInt32 dc = 0;
                    drainCompletionsLocked(batch, kCompleteBatch, &dc);
                    if (dc > 0) {
                        IOLockUnlock(fIOLock);
                        finishAsyncList(batch, dc);
                        IOLockLock(fIOLock);
                    }
                } else {
                    IOLockUnlock(fIOLock);
                    delay_for_interval(50, kMicrosecondScale);
                    IOLockLock(fIOLock);
                }
            }
            ret = slot->done ? slot->status : kIOReturnTimeout;
        }

        if (slot->done) {
            slot->inUse = false;
            IOLockWakeup(fIOLock, &fSlots, false);
        }
        IOLockUnlock(fIOLock);

        if (ret != kIOReturnSuccess)
            break;

        if (!write) {
            IOByteCount put = buffer->writeBytes((IOByteCount)(done * fBlockSize), fBounceBuf, bytes);
            if (put != bytes) {
                ret = kIOReturnIOError;
                break;
            }
        }
        done += cur;
    }

    IOLockUnlock(fBounceLock);
    return ret;
}

IOReturn
IONVMEController::asyncReadWrite(bool write, UInt64 block, UInt64 nblks,
                                 IOMemoryDescriptor *buffer,
                                 IOStorageCompletion *completion)
{
    if (!buffer || nblks == 0 || fBlockSize == 0)
        return kIOReturnBadArgument;
    if (block >= fBlockCount || nblks > (fBlockCount - block))
        return kIOReturnBadArgument;

    const UInt64 length = nblks * fBlockSize;

    // Fast path: zero-copy multi-page PRP1/PRP2 + PRP-list async scatter-gather DMA.
    if ((fUseInterrupts || fPollThreadRunning) &&
        length <= fMaxTransferBytes && nblks <= 65536ULL) {
        IOLockLock(fIOLock);
        int slotIdx = -1;
        while (!fStopping) {
            if (fBarrierWaiters == 0) {
                slotIdx = allocSlotLocked();
                if (slotIdx >= 0)
                    break;
            }
            IOLockSleep(fIOLock, &fSlots, THREAD_UNINT);
        }
        if (fStopping || slotIdx < 0) {
            IOLockUnlock(fIOLock);
            return kIOReturnNoDevice;
        }
        IOLockUnlock(fIOLock);

        IOSlot *slot = &fSlots[slotIdx];
        UInt64 prp1 = 0, prp2 = 0;
        if (buildPRP(buffer, 0, length, slot, &prp1, &prp2)) {
            NVMeCommand cmd;
            bzero(&cmd, sizeof(cmd));
            cmd.opc   = write ? NVME_IO_WRITE : NVME_IO_READ;
            cmd.cid   = OSSwapHostToLittleInt16((UInt16)(slotIdx + 1));
            cmd.nsid  = OSSwapHostToLittleInt32(fNamespaceID);
            cmd.prp1  = OSSwapHostToLittleInt64(prp1);
            cmd.prp2  = OSSwapHostToLittleInt64(prp2);
            cmd.cdw10 = OSSwapHostToLittleInt32((UInt32)(block & 0xffffffffU));
            cmd.cdw11 = OSSwapHostToLittleInt32((UInt32)(block >> 32));
            cmd.cdw12 = OSSwapHostToLittleInt32((UInt32)(nblks - 1));

            IOLockLock(fIOLock);
            if (fStopping) {
                slot->inUse = false;
                IOLockWakeup(fIOLock, &fSlots, false);
                IOLockUnlock(fIOLock);
                return kIOReturnNoDevice;
            }
            slot->async      = true;
            slot->buffer     = buffer;
            slot->completion = *completion;
            slot->byteCount  = length;

            bcopy(&cmd, (void *)&fIOSQ[fIOSQTail], sizeof(cmd));
            nvmeDMABarrier();
            fIOSQTail = (UInt16)((fIOSQTail + 1) % fIOQueueDepth);
            fInFlightCount++;
            if (!fUseInterrupts && fInFlightCount == 1)
                IOLockWakeup(fIOLock, &fInFlightCount, false);
            ringIOSQDoorbell();
            IOLockUnlock(fIOLock);
            return kIOReturnSuccess;
        }

        // Unaligned or >513-page descriptor: release slot and fall through to bounce path.
        IOLockLock(fIOLock);
        slot->inUse = false;
        IOLockWakeup(fIOLock, &fSlots, false);
        IOLockUnlock(fIOLock);
    }

    // Bounce / split fallback for unaligned or oversized transfers.
    IOReturn ret = readWriteBounce(write, block, nblks, buffer);
    buffer->complete();
    IOStorage::complete(completion, ret, ret == kIOReturnSuccess ? length : 0);
    return kIOReturnSuccess;
}

IOReturn
IONVMEController::flush(void)
{
    if (!fRegs || fStopping)
        return kIOReturnNoDevice;

    // Drain all prior in-flight writes before submitting NVME_IO_FLUSH so F_FULLFSYNC
    // guarantees durability of every completed write.
    IOLockLock(fIOLock);
    fBarrierWaiters++;
    while (fInFlightCount > 0 && !fStopping) {
        if (fUseInterrupts || fPollThreadRunning) {
            IOLockSleep(fIOLock, &fInFlightCount, THREAD_UNINT);
        } else {
            CompletedAsync batch[kCompleteBatch];
            UInt32 dc = 0;
            drainCompletionsLocked(batch, kCompleteBatch, &dc);
            IOLockUnlock(fIOLock);
            if (dc > 0) finishAsyncList(batch, dc);
            else delay_for_interval(50, kMicrosecondScale);
            IOLockLock(fIOLock);
        }
    }
    bool stopping = fStopping;
    IOLockUnlock(fIOLock);

    IOReturn ret = kIOReturnNoDevice;
    if (!stopping) {
        NVMeCommand cmd;
        bzero(&cmd, sizeof(cmd));
        cmd.opc  = NVME_IO_FLUSH;
        cmd.nsid = OSSwapHostToLittleInt32(fNamespaceID);
        ret = submitIOSync(&cmd, 10000);
    }

    IOLockLock(fIOLock);
    fBarrierWaiters--;
    if (fBarrierWaiters == 0)
        IOLockWakeup(fIOLock, &fSlots, false);
    IOLockUnlock(fIOLock);
    return ret;
}

IOReturn
IONVMEController::unmap(const IOBlockStorageDeviceExtent *extents, UInt32 extentsCount)
{
    if (!fSupportsDSM)
        return kIOReturnUnsupported;
    if (!fRegs || fStopping)
        return kIOReturnNoDevice;
    if (!extents || extentsCount == 0)
        return kIOReturnSuccess;

    IOLockLock(fDSMLock);
    IOReturn ret = kIOReturnSuccess;
    UInt32 batchCount = 0;

    for (UInt32 i = 0; i < extentsCount && ret == kIOReturnSuccess; i++) {
        UInt64 slba = extents[i].blockStart;
        UInt64 rem  = extents[i].blockCount;
        if (slba >= fBlockCount || rem > (fBlockCount - slba)) {
            ret = kIOReturnBadArgument;
            break;
        }
        while (rem > 0 && ret == kIOReturnSuccess) {
            UInt32 nlb = (rem > 0xffffffffULL) ? 0xffffffffU : (UInt32)rem;
            fDSMBuf[batchCount].contextAttr = 0;
            fDSMBuf[batchCount].nlb         = OSSwapHostToLittleInt32(nlb);
            fDSMBuf[batchCount].slba        = OSSwapHostToLittleInt64(slba);
            batchCount++;
            slba += nlb;
            rem  -= nlb;

            if (batchCount == kMaxDSMRanges) {
                NVMeCommand cmd;
                bzero(&cmd, sizeof(cmd));
                cmd.opc   = NVME_IO_DSM;
                cmd.nsid  = OSSwapHostToLittleInt32(fNamespaceID);
                cmd.prp1  = OSSwapHostToLittleInt64(fDSMPhys);
                cmd.cdw10 = OSSwapHostToLittleInt32(batchCount - 1);
                cmd.cdw11 = OSSwapHostToLittleInt32(NVME_DSM_ATTR_DEALLOCATE);
                ret = submitIOSync(&cmd, 10000);
                batchCount = 0;
            }
        }
    }

    if (ret == kIOReturnSuccess && batchCount > 0) {
        NVMeCommand cmd;
        bzero(&cmd, sizeof(cmd));
        cmd.opc   = NVME_IO_DSM;
        cmd.nsid  = OSSwapHostToLittleInt32(fNamespaceID);
        cmd.prp1  = OSSwapHostToLittleInt64(fDSMPhys);
        cmd.cdw10 = OSSwapHostToLittleInt32(batchCount - 1);
        cmd.cdw11 = OSSwapHostToLittleInt32(NVME_DSM_ATTR_DEALLOCATE);
        ret = submitIOSync(&cmd, 10000);
    }

    IOLockUnlock(fDSMLock);
    return ret;
}

UInt32 IONVMEController::regRead32(UInt32 offset) const
{
    return *(volatile UInt32 *)(fRegs + offset);
}

UInt64 IONVMEController::regRead64(UInt32 offset) const
{
    UInt64 lo = regRead32(offset);
    UInt64 hi = regRead32(offset + 4);
    return lo | (hi << 32);
}

void IONVMEController::regWrite32(UInt32 offset, UInt32 value) const
{
    *(volatile UInt32 *)(fRegs + offset) = value;
}

void IONVMEController::regWrite64(UInt32 offset, UInt64 value) const
{
    regWrite32(offset, (UInt32)(value & 0xffffffffU));
    regWrite32(offset + 4, (UInt32)(value >> 32));
}

void IONVMEController::ringAdminSQDoorbell(void)
{
    regWrite32(NVME_REG_DB, fAdminSQTail);
}

void IONVMEController::ringAdminCQDoorbell(void)
{
    regWrite32(NVME_REG_DB + fDoorbellStride, fAdminCQHead);
}

void IONVMEController::ringIOSQDoorbell(void)
{
    regWrite32(NVME_REG_DB + (2U * fDoorbellStride), fIOSQTail);
}

void IONVMEController::ringIOCQDoorbell(void)
{
    regWrite32(NVME_REG_DB + (3U * fDoorbellStride), fIOCQHead);
}

void
IONVMEController::trimCopy(char *dst, size_t dstLen, const UInt8 *src, size_t srcLen)
{
    if (!dst || dstLen == 0) return;
    size_t n = srcLen;
    if (n >= dstLen) n = dstLen - 1;
    bcopy(src, dst, n);
    dst[n] = '\0';
    while (n > 0 && dst[n - 1] == ' ') {
        dst[n - 1] = '\0';
        n--;
    }
}
