/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenIntelHDA.cpp -- Clean-room Intel HD Audio PCIe driver for EdenOS
 * (arm64 and x86_64 QEMU `-device intel-hda -device hda-duplex`).
 *
 * Subclasses IOAudioDevice + IOAudioEngine from IOAudioFamily.kext.
 * Features (P8-MEDIA-1):
 *   - PCIe BAR0 MMIO mapping + bus mastering
 *   - CORB/RIRB codec command transport (with Immediate Command fallback)
 *   - Full GET_CONN_LIST widget graph traversal (Pin -> Mix/Sel -> DAC/ADC)
 *     with automatic SET_CONN_SEL & intermediate amp unmuting
 *   - Lock-clean stream start/stop (no 30ms IRQ-off spin; sleepable fStreamLock)
 *   - 256-frame period BDL DMA rings (16/24/32-bit PCM) inside 64 KiB
 *     ARM64-page-aligned DMA allocations for zero-copy EDEN_AUDIO_IOC_MAP_RING
 *   - LPIB backpressure & xrun accounting
 *   - ISR mach_absolute_time() timestamps & kqueue period wakeups
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <libkern/OSByteOrder.h>
#include <os/log.h>

extern "C" uint64_t mach_absolute_time(void);

#include "IOAudioDevice.h"
#include "IOAudioEngine.h"
#include "EdenIntelHDA_regs.h"
#include "freebsd_hda/freebsd_hda_codec.h"

#define HDA_MAX_BDL_ENTRIES   16U
#define HDA_PERIOD_FRAMES     256U
#define HDA_RING_ALLOC_BYTES  65536U /* 64 KiB: 4 x 16 KiB ARM64 pages */
#define HDA_CORB_ENTRIES      256U
#define HDA_RIRB_ENTRIES      256U
#define HDA_PLAY_STREAM_TAG   1U
#define HDA_CAP_STREAM_TAG    2U

#define HDA_MAX_WIDGETS       FREEBSD_HDA_MAX_WIDGETS
#define HDA_MAX_CONNS         FREEBSD_HDA_MAX_CONNS

static os_log_t gHdaLog = NULL;

static os_log_t hdaLog(void)
{
    if (!gHdaLog) {
        gHdaLog = os_log_create("com.edenos.audio", "EdenIntelHDA");
    }
    return gHdaLog ? gHdaLog : OS_LOG_DEFAULT;
}

class EdenIntelHDADevice;

/* ========================================================================
 * EdenIntelHDAEngine : IOAudioEngine
 * ======================================================================== */

class EdenIntelHDAEngine : public IOAudioEngine {
    OSDeclareDefaultStructors(EdenIntelHDAEngine);

private:
    EdenIntelHDADevice *fHdaDev;

public:
    bool initWithDevice(EdenIntelHDADevice *dev);
    virtual bool initHardware(IOService *provider) override;
    virtual IOReturn performAudioEngineStart(uint32_t dirs) override;
    virtual IOReturn performAudioEngineStop(uint32_t dirs) override;
    virtual IOReturn performFormatChange(uint32_t sampleRate, uint32_t channels, uint32_t bitsPerSample) override;
    virtual IOReturn performFormatChangeEx(uint32_t sampleRate, uint32_t channels,
                                           uint32_t bitsPerSample, uint32_t sampleFormat) override;
    virtual IOReturn getHardwareInfo(eden_audio_info_t *outInfo) override;
    virtual IOReturn getHardwareStatus(eden_audio_status_t *outStatus) override;
    virtual IOReturn writePlaybackPCM(const void *data, size_t bytes, size_t *bytesWritten) override;
    virtual IOReturn readCapturePCM(void *data, size_t bytes, size_t *bytesRead) override;
    virtual IOMemoryDescriptor *getRingMemoryDescriptor(uint32_t dir,
                                                        uint32_t *outRingBytes,
                                                        uint32_t *outPeriodBytes) override;
    virtual IOReturn commitRingIO(uint32_t dir, uint32_t bytes, eden_audio_commit_t *outCommit) override;
    virtual IOReturn resetEngine(void) override;
};

/* ========================================================================
 * EdenIntelHDADevice : IOAudioDevice
 * ======================================================================== */

class EdenIntelHDADevice : public IOAudioDevice {
    OSDeclareDefaultStructors(EdenIntelHDADevice);

private:
    IOPCIDevice              *fPci;
    IOMemoryMap              *fBar0Map;
    volatile uint8_t         *fMmio;
    IOInterruptEventSource   *fIrqSource;
    IOTimerEventSource       *fPollTimer;
    bool                      fPollingMode;
    IOSimpleLock             *fHwLock;
    IOLock                   *fMmioLock;
    IOLock                   *fRingLock;
    IOLock                   *fStreamLock;
    EdenIntelHDAEngine       *fEngine;

    uint16_t                  fVendorId;
    uint16_t                  fDeviceId;
    uint32_t                  fCtrlQuirks;
    bool                      fPendingJackPoll;
    uint8_t                   fNumIss;
    uint8_t                   fNumOss;
    uint8_t                   fPlaySdIdx;
    uint8_t                   fCapSdIdx;

    /* CORB / RIRB */
    IOBufferMemoryDescriptor *fCorbMem;
    IOBufferMemoryDescriptor *fRirbMem;
    volatile uint32_t        *fCorb;
    volatile uint64_t        *fRirb;
    uint16_t                  fCorbEntries;
    uint16_t                  fRirbEntries;
    uint16_t                  fCorbWp;
    uint16_t                  fRirbRp;
    bool                      fUseCorb;

    /* Codec topology & widget graph */
    uint8_t                   fCodecAddr;
    uint32_t                  fCodecVendorId;
    uint8_t                   fAfgNid;
    uint32_t                  fAfgOutAmpCap;
    uint32_t                  fAfgInAmpCap;
    uint8_t                   fDacNid;
    uint8_t                   fSecDacNid;
    uint8_t                   fAdcNid;
    uint8_t                   fOutPinNid;
    uint8_t                   fSecOutPinNid;
    uint8_t                   fInPinNid;
    freebsd_hda_widget_t      fWidgets[HDA_MAX_WIDGETS];
    uint32_t                  fWidgetCount;
    freebsd_hda_route_t       fCodecRoute;

    /* Dynamic period/ring geometry (256-frame periods inside 64 KiB DMA alloc) */
    uint32_t                  fBdlEntries;
    uint32_t                  fPeriodBytes;
    uint32_t                  fRingBytes;

    /* Playback DMA ring */
    IOBufferMemoryDescriptor *fPlayRingMem;
    IOBufferMemoryDescriptor *fPlayBdlMem;
    uint8_t                  *fPlayRing;
    hda_bdl_entry_t          *fPlayBdl;
    uint32_t                  fPlayWritePos;
    uint32_t                  fPlayLastLpib;
    uint32_t                  fPlayBufferedBytes;
    uint64_t                  fPlayTotalBytes;
    uint64_t                  fPlayWrittenBytes;
    uint64_t                  fPlayIrqCount;
    uint64_t                  fPlayLastPeriodIdx;
    uint64_t                  fPlayTimestampMach;
    uint32_t                  fPlayXrunCount;
    bool                      fPlayRunning;

    /* Capture DMA ring */
    IOBufferMemoryDescriptor *fCapRingMem;
    IOBufferMemoryDescriptor *fCapBdlMem;
    uint8_t                  *fCapRing;
    hda_bdl_entry_t          *fCapBdl;
    uint32_t                  fCapReadPos;
    uint32_t                  fCapLastLpib;
    uint32_t                  fCapBufferedBytes;
    uint64_t                  fCapTotalBytes;
    uint64_t                  fCapIrqCount;
    uint64_t                  fCapLastPeriodIdx;
    uint64_t                  fCapTimestampMach;
    uint32_t                  fCapXrunCount;
    bool                      fCapRunning;

    uint32_t                  fSampleRate;
    uint32_t                  fChannels;
    uint32_t                  fBitsPerSample;

    /* MMIO helpers */
    inline uint8_t  rd8(uint32_t off) const  { return *(volatile uint8_t *)(fMmio + off); }
    inline uint16_t rd16(uint32_t off) const { return OSReadLittleInt16(fMmio, off); }
    inline uint32_t rd32(uint32_t off) const { return OSReadLittleInt32(fMmio, off); }
    inline void     wr8(uint32_t off, uint8_t v)   { *(volatile uint8_t *)(fMmio + off) = v; OSSynchronizeIO(); }
    inline void     wr16(uint32_t off, uint16_t v) { OSWriteLittleInt16(fMmio, off, v); OSSynchronizeIO(); }
    inline void     wr32(uint32_t off, uint32_t v) { OSWriteLittleInt32(fMmio, off, v); OSSynchronizeIO(); }

    uint32_t                  frameBytes(void) const;
    void                      recomputeGeometry(void);
    void                      populateBdl(void);

    IOMemoryMap              *mapBar0(IOPCIDevice *pci);
    IOBufferMemoryDescriptor *allocDma(size_t bytes);
    bool                      resetController(void);
    bool                      setupCorbRirb(void);
    bool                      sendVerb(uint32_t verb, uint32_t *respOut);
    static int                codecVerbBridge(void *ctx, uint32_t verb, uint32_t *respOut);
    void                      setNodePowerD0(uint8_t nid, uint32_t maxWaitMs);
    void                      unmuteWidgetAmp(uint8_t nid, uint32_t wcap, bool isOutput, uint8_t index);
    uint8_t                   readConnList(uint8_t nid, uint8_t *outConns, uint8_t maxConns);
    const freebsd_hda_widget_t *findWidget(uint8_t nid) const;
    bool                      findWidgetPath(uint8_t startNid, uint8_t targetType, uint8_t targetNid,
                                             uint8_t *pathOut, uint32_t maxDepth, uint32_t *lenOut);
    void                      configureWidgetPath(const uint8_t *path, uint32_t len, bool isOutput);
    void                      configureOutputPin(const freebsd_hda_widget_t *pin, uint8_t *dacOut, uint16_t fmt);
    bool                      probeCodecAtAddress(uint8_t cad);
    bool                      probeAndConfigCodec(void);
    bool                      allocStreams(void);
    void                      programStreamPrepare(uint8_t sdIdx, uint8_t tag,
                                                   IOBufferMemoryDescriptor *bdlMem, uint16_t fmt);
    void                      applyLpibLocked(bool hasPlay, uint32_t playLpib,
                                              bool hasCap, uint32_t capLpib);
    void                      refreshLpib(bool blocking);

    static void interruptOccurred(OSObject *owner, IOInterruptEventSource *sender, int count);
    static void pollTimerFired(OSObject *owner, IOTimerEventSource *sender);
    void        handleInterrupt(void);

public:
    virtual bool init(OSDictionary *properties = NULL) override;
    virtual void free(void) override;
    virtual bool initHardware(IOService *provider) override;
    virtual void stop(IOService *provider) override;

    IOReturn startStreams(uint32_t dirs);
    IOReturn stopStreams(uint32_t dirs);
    IOReturn setFormat(uint32_t rate, uint32_t channels, uint32_t bits, uint32_t sampleFormat);
    IOReturn fillInfo(eden_audio_info_t *out);
    IOReturn fillStatus(eden_audio_status_t *out);
    IOReturn writePlayback(const void *data, size_t bytes, size_t *written);
    IOReturn readCapture(void *data, size_t bytes, size_t *got);
    IOMemoryDescriptor *getRingDescriptor(uint32_t dir,
                                          uint32_t *outRingBytes, uint32_t *outPeriodBytes);
    IOReturn commitRing(uint32_t dir, uint32_t bytes, eden_audio_commit_t *outCommit);
    IOReturn resetStreams(void);

    uint32_t currentRingBytes(void) const   { return fRingBytes; }
    uint32_t currentPeriodBytes(void) const { return fPeriodBytes; }
};

/* ========================================================================
 * EdenIntelHDAEngine Implementation
 * ======================================================================== */

OSDefineMetaClassAndStructors(EdenIntelHDAEngine, IOAudioEngine);

bool EdenIntelHDAEngine::initWithDevice(EdenIntelHDADevice *dev)
{
    if (!IOAudioEngine::init(NULL))
        return false;
    fHdaDev = dev;
    return true;
}

bool EdenIntelHDAEngine::initHardware(IOService *provider)
{
    (void)provider;
    setDescription("Intel HD Audio Duplex Engine");
    uint32_t ringBytes = fHdaDev ? fHdaDev->currentRingBytes() : (HDA_MAX_BDL_ENTRIES * HDA_PERIOD_FRAMES * 4U);
    uint32_t perBytes  = fHdaDev ? fHdaDev->currentPeriodBytes() : (HDA_PERIOD_FRAMES * 4U);
    setFormatParams(48000, 2, 16, ringBytes, perBytes,
                    EDEN_AUDIO_CAP_PLAYBACK | EDEN_AUDIO_CAP_CAPTURE |
                    EDEN_AUDIO_CAP_MMAP | EDEN_AUDIO_CAP_KQUEUE |
                    EDEN_AUDIO_CAP_PCM24 | EDEN_AUDIO_CAP_HDA);
    return true;
}

IOReturn EdenIntelHDAEngine::performAudioEngineStart(uint32_t dirs)
{
    return fHdaDev ? fHdaDev->startStreams(dirs) : kIOReturnNotReady;
}

IOReturn EdenIntelHDAEngine::performAudioEngineStop(uint32_t dirs)
{
    return fHdaDev ? fHdaDev->stopStreams(dirs) : kIOReturnNotReady;
}

IOReturn EdenIntelHDAEngine::performFormatChange(uint32_t sampleRate, uint32_t channels, uint32_t bitsPerSample)
{
    return performFormatChangeEx(sampleRate, channels, bitsPerSample, EDEN_AUDIO_FMT_PCM_INT);
}

IOReturn EdenIntelHDAEngine::performFormatChangeEx(uint32_t sampleRate, uint32_t channels,
                                                   uint32_t bitsPerSample, uint32_t sampleFormat)
{
    if (sampleFormat != EDEN_AUDIO_FMT_PCM_INT)
        return kIOReturnUnsupported;
    if (!fHdaDev)
        return kIOReturnNotReady;

    IOReturn kr = IOAudioEngine::performFormatChangeEx(sampleRate, channels, bitsPerSample, sampleFormat);
    if (kr != kIOReturnSuccess)
        return kr;

    kr = fHdaDev->setFormat(sampleRate, channels, bitsPerSample, sampleFormat);
    if (kr == kIOReturnSuccess) {
        setFormatParams(sampleRate, channels, bitsPerSample,
                        fHdaDev->currentRingBytes(), fHdaDev->currentPeriodBytes(),
                        EDEN_AUDIO_CAP_PLAYBACK | EDEN_AUDIO_CAP_CAPTURE |
                        EDEN_AUDIO_CAP_MMAP | EDEN_AUDIO_CAP_KQUEUE |
                        EDEN_AUDIO_CAP_PCM24 | EDEN_AUDIO_CAP_HDA);
    }
    return kr;
}

IOReturn EdenIntelHDAEngine::getHardwareInfo(eden_audio_info_t *outInfo)
{
    IOReturn kr = IOAudioEngine::getHardwareInfo(outInfo);
    if (kr != kIOReturnSuccess)
        return kr;
    return fHdaDev ? fHdaDev->fillInfo(outInfo) : kIOReturnSuccess;
}

IOReturn EdenIntelHDAEngine::getHardwareStatus(eden_audio_status_t *outStatus)
{
    return fHdaDev ? fHdaDev->fillStatus(outStatus) : kIOReturnNotReady;
}

IOReturn EdenIntelHDAEngine::writePlaybackPCM(const void *data, size_t bytes, size_t *bytesWritten)
{
    return fHdaDev ? fHdaDev->writePlayback(data, bytes, bytesWritten) : kIOReturnNotReady;
}

IOReturn EdenIntelHDAEngine::readCapturePCM(void *data, size_t bytes, size_t *bytesRead)
{
    return fHdaDev ? fHdaDev->readCapture(data, bytes, bytesRead) : kIOReturnNotReady;
}

IOMemoryDescriptor *EdenIntelHDAEngine::getRingMemoryDescriptor(uint32_t dir,
                                                                uint32_t *outRingBytes,
                                                                uint32_t *outPeriodBytes)
{
    return fHdaDev ? fHdaDev->getRingDescriptor(dir, outRingBytes, outPeriodBytes)
                   : NULL;
}

IOReturn EdenIntelHDAEngine::commitRingIO(uint32_t dir, uint32_t bytes, eden_audio_commit_t *outCommit)
{
    return fHdaDev ? fHdaDev->commitRing(dir, bytes, outCommit) : kIOReturnNotReady;
}

IOReturn EdenIntelHDAEngine::resetEngine(void)
{
    IOAudioEngine::resetEngine();
    return fHdaDev ? fHdaDev->resetStreams() : kIOReturnSuccess;
}

/* ========================================================================
 * EdenIntelHDADevice Implementation
 * ======================================================================== */

OSDefineMetaClassAndStructors(EdenIntelHDADevice, IOAudioDevice);

bool EdenIntelHDADevice::init(OSDictionary *properties)
{
    if (!IOAudioDevice::init(properties))
        return false;

    fPci               = NULL;
    fBar0Map           = NULL;
    fMmio              = NULL;
    fIrqSource         = NULL;
    fPollTimer         = NULL;
    fPollingMode       = false;
    fHwLock            = IOSimpleLockAlloc();
    fMmioLock          = IOLockAlloc();
    fRingLock          = IOLockAlloc();
    fStreamLock        = IOLockAlloc();
    fEngine            = NULL;
    fVendorId          = 0;
    fDeviceId          = 0;
    fCtrlQuirks        = 0;
    fPendingJackPoll   = false;
    fNumIss            = 0;
    fNumOss            = 0;
    fPlaySdIdx         = 0;
    fCapSdIdx          = 0;
    fCorbMem           = NULL;
    fRirbMem           = NULL;
    fCorb              = NULL;
    fRirb              = NULL;
    fCorbEntries       = HDA_CORB_ENTRIES;
    fRirbEntries       = HDA_RIRB_ENTRIES;
    fCorbWp            = 0;
    fRirbRp            = 0;
    fUseCorb           = false;
    fCodecAddr         = 0;
    fCodecVendorId     = 0;
    fAfgNid            = 1;
    fAfgOutAmpCap      = 0;
    fAfgInAmpCap       = 0;
    fDacNid            = 0;
    fSecDacNid         = 0;
    fAdcNid            = 0;
    fOutPinNid         = 0;
    fSecOutPinNid      = 0;
    fInPinNid          = 0;
    fWidgetCount       = 0;
    bzero(fWidgets, sizeof(fWidgets));
    bzero(&fCodecRoute, sizeof(fCodecRoute));

    fSampleRate        = 48000;
    fChannels          = 2;
    fBitsPerSample     = 16;
    recomputeGeometry();

    fPlayRingMem       = NULL;
    fPlayBdlMem        = NULL;
    fPlayRing          = NULL;
    fPlayBdl           = NULL;
    fPlayWritePos      = 0;
    fPlayLastLpib      = 0;
    fPlayBufferedBytes = 0;
    fPlayTotalBytes    = 0;
    fPlayWrittenBytes  = 0;
    fPlayIrqCount      = 0;
    fPlayLastPeriodIdx = 0;
    fPlayTimestampMach = 0;
    fPlayXrunCount     = 0;
    fPlayRunning       = false;

    fCapRingMem        = NULL;
    fCapBdlMem         = NULL;
    fCapRing           = NULL;
    fCapBdl            = NULL;
    fCapReadPos        = 0;
    fCapLastLpib       = 0;
    fCapBufferedBytes  = 0;
    fCapTotalBytes     = 0;
    fCapIrqCount       = 0;
    fCapLastPeriodIdx  = 0;
    fCapTimestampMach  = 0;
    fCapXrunCount      = 0;
    fCapRunning        = false;

    return (fHwLock != NULL && fMmioLock != NULL && fRingLock != NULL && fStreamLock != NULL);
}

void EdenIntelHDADevice::free(void)
{
    if (fPollTimer) {
        fPollTimer->cancelTimeout();
        if (fWorkLoop)
            fWorkLoop->removeEventSource(fPollTimer);
        fPollTimer->release();
        fPollTimer = NULL;
    }
    if (fIrqSource) {
        if (fWorkLoop)
            fWorkLoop->removeEventSource(fIrqSource);
        fIrqSource->release();
        fIrqSource = NULL;
    }
    if (fPlayRingMem) { fPlayRingMem->release(); fPlayRingMem = NULL; }
    if (fPlayBdlMem)  { fPlayBdlMem->release();  fPlayBdlMem  = NULL; }
    if (fCapRingMem)  { fCapRingMem->release();  fCapRingMem  = NULL; }
    if (fCapBdlMem)   { fCapBdlMem->release();   fCapBdlMem   = NULL; }
    if (fCorbMem)     { fCorbMem->release();     fCorbMem     = NULL; }
    if (fRirbMem)     { fRirbMem->release();     fRirbMem     = NULL; }
    if (fBar0Map)     { fBar0Map->release();     fBar0Map     = NULL; }
    if (fStreamLock)  { IOLockFree(fStreamLock); fStreamLock  = NULL; }
    if (fRingLock)    { IOLockFree(fRingLock);   fRingLock    = NULL; }
    if (fMmioLock)    { IOLockFree(fMmioLock);   fMmioLock    = NULL; }
    if (fHwLock)      { IOSimpleLockFree(fHwLock); fHwLock    = NULL; }
    fEngine = NULL;
    IOAudioDevice::free();
}

uint32_t EdenIntelHDADevice::frameBytes(void) const
{
    /* Intel HDA 1.0a §4.5.2: 24-bit PCM is transported in 32-bit containers */
    uint32_t containerBytes = (fBitsPerSample <= 16U) ? 2U : 4U;
    uint32_t ch = (fChannels > 0) ? fChannels : 2U;
    return ch * containerBytes;
}

void EdenIntelHDADevice::recomputeGeometry(void)
{
    uint32_t fb = frameBytes();
    uint32_t period = HDA_PERIOD_FRAMES * fb;
    if (period == 0)
        period = 1024U;
    uint32_t entries = HDA_MAX_BDL_ENTRIES;
    while (entries > 2U && (entries * period) > HDA_RING_ALLOC_BYTES) {
        entries >>= 1;
    }
    if (entries * period > HDA_RING_ALLOC_BYTES) {
        entries = HDA_RING_ALLOC_BYTES / period;
        if (entries < 2U)
            entries = 2U;
    }
    fBdlEntries  = entries;
    fPeriodBytes = period;
    fRingBytes   = entries * period;
}

void EdenIntelHDADevice::populateBdl(void)
{
    if (!fPlayRingMem || !fPlayBdl || !fCapRingMem || !fCapBdl)
        return;

    IOPhysicalAddress playBase = fPlayRingMem->getPhysicalAddress();
    IOPhysicalAddress capBase  = fCapRingMem->getPhysicalAddress();

    for (uint32_t i = 0; i < fBdlEntries; i++) {
        fPlayBdl[i].addr   = OSSwapHostToLittleInt64((uint64_t)playBase + (uint64_t)i * fPeriodBytes);
        fPlayBdl[i].length = OSSwapHostToLittleInt32(fPeriodBytes);
        fPlayBdl[i].ioc    = OSSwapHostToLittleInt32(1U);

        fCapBdl[i].addr    = OSSwapHostToLittleInt64((uint64_t)capBase + (uint64_t)i * fPeriodBytes);
        fCapBdl[i].length  = OSSwapHostToLittleInt32(fPeriodBytes);
        fCapBdl[i].ioc     = OSSwapHostToLittleInt32(1U);
    }
    OSSynchronizeIO();
}

IOMemoryMap *EdenIntelHDADevice::mapBar0(IOPCIDevice *pci)
{
    UInt8 reg = kIOPCIConfigBaseAddress0;
    IOMemoryMap *map = pci->mapDeviceMemoryWithRegister(reg, 0);
    if (map)
        return map;

    UInt32 lo = pci->configRead32(reg);
    if (lo & 1)
        return NULL;

    UInt32 hi = 0, loMask = 0, hiMask = 0;
    UInt64 addr = 0, barSize = 0;
    bool is64 = (((lo >> 1) & 3) == 2);
    if (is64) {
        hi = pci->configRead32(reg + 4);
        pci->configWrite32(reg, 0xffffffffU);
        pci->configWrite32(reg + 4, 0xffffffffU);
        loMask = pci->configRead32(reg);
        hiMask = pci->configRead32(reg + 4);
        pci->configWrite32(reg, lo);
        pci->configWrite32(reg + 4, hi);
        addr = ((UInt64)hi << 32) | (lo & ~0xfULL);
        UInt64 mask64 = ((UInt64)hiMask << 32) | (loMask & ~0xfULL);
        barSize = mask64 ? (~mask64 + 1ULL) : 0;
    } else {
        pci->configWrite32(reg, 0xffffffffU);
        loMask = pci->configRead32(reg);
        pci->configWrite32(reg, lo);
        addr = lo & ~0xfULL;
        UInt32 mask32 = loMask & ~0xfU;
        barSize = mask32 ? (UInt64)(~mask32 + 1U) : 0;
    }

    if (addr == 0 || barSize == 0 || barSize > 0x1000000ULL) {
        IOLog("EdenIntelHDA: BAR0 unusable addr=0x%llx size=0x%llx\n",
              (unsigned long long)addr, (unsigned long long)barSize);
        return NULL;
    }

    IODeviceMemory *mem = IODeviceMemory::withRange(
        (IOPhysicalAddress)addr, (IOPhysicalLength)barSize);
    if (!mem)
        return NULL;
    map = mem->map();
    mem->release();
    return map;
}

IOBufferMemoryDescriptor *EdenIntelHDADevice::allocDma(size_t bytes)
{
    IOBufferMemoryDescriptor *desc = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
        kernel_task,
        kIOMemoryPhysicallyContiguous | kIODirectionInOut,
        bytes, 0x00000000FFFFF000ULL);
    if (!desc) {
        desc = IOBufferMemoryDescriptor::inTaskWithPhysicalMask(
            kernel_task,
            kIOMemoryPhysicallyContiguous | kIODirectionInOut,
            bytes, 0xFFFFFFFFFFFFF000ULL);
    }
    if (desc) {
        bzero(desc->getBytesNoCopy(), bytes);
    }
    return desc;
}

bool EdenIntelHDADevice::resetController(void)
{
    bool isCavs = (fPci != NULL && (fCtrlQuirks & HDAC_QUIRK_CAVS_CGCTL) != 0U);
    UInt32 savedCgctl = 0;
    if (isCavs) {
        /*
         * FreeBSD hdac.c Intel cAVS PCH quirk: disable MISCBDCGE during
         * controller reset so CRST exit and codec STATESTS enumeration
         * complete reliably, then restore after link settle.
         */
        savedCgctl = fPci->configRead32(HDA_PCI_REG_CGCTL);
        if (savedCgctl != 0xFFFFFFFFU && (savedCgctl & HDA_PCI_CGCTL_MISCBDCGE) != 0U) {
            fPci->configWrite32(HDA_PCI_REG_CGCTL, savedCgctl & ~HDA_PCI_CGCTL_MISCBDCGE);
        }
    }

    wr8(HDA_REG_CORBCTL, 0);
    wr8(HDA_REG_RIRBCTL, 0);
    wr16(HDA_REG_STATESTS, 0x7FFFU);

    wr32(HDA_REG_GCTL, rd32(HDA_REG_GCTL) & ~HDA_GCTL_CRST);
    for (int i = 0; i < 1000; i++) {
        if ((rd32(HDA_REG_GCTL) & HDA_GCTL_CRST) == 0)
            break;
        IODelay(100);
    }

    wr32(HDA_REG_GCTL, HDA_GCTL_CRST | HDA_GCTL_UNSOL);
    bool awake = false;
    for (int i = 0; i < 1000; i++) {
        if (rd32(HDA_REG_GCTL) & HDA_GCTL_CRST) {
            awake = true;
            break;
        }
        IODelay(100);
    }
    if (!awake) {
        if (isCavs && savedCgctl != 0xFFFFFFFFU)
            fPci->configWrite32(HDA_PCI_REG_CGCTL, savedCgctl);
        IOLog("EdenIntelHDA: controller failed to leave reset\n");
        return false;
    }

    /*
     * Intel HDA 1.0a §4.3: wait at least 521 us (25 frames) after CRST=1
     * before sampling STATESTS so all codecs (analog + HDMI) finish
     * asserting their state-change bits.
     */
    IODelay(1000);
    for (int i = 0; i < 200; i++) {
        if (rd16(HDA_REG_STATESTS) != 0)
            break;
        IODelay(100);
    }
    if (rd16(HDA_REG_STATESTS) != 0) {
        IODelay(1000);
    }

    if (isCavs && savedCgctl != 0xFFFFFFFFU && (savedCgctl & HDA_PCI_CGCTL_MISCBDCGE) != 0U) {
        fPci->configWrite32(HDA_PCI_REG_CGCTL, savedCgctl);
    }

    uint16_t gcap = rd16(HDA_REG_GCAP);
    fNumIss = (uint8_t)((gcap >> 8) & 0x0FU);
    fNumOss = (uint8_t)((gcap >> 12) & 0x0FU);
    fCapSdIdx  = 0;
    fPlaySdIdx = fNumIss;

    uint16_t ssts = rd16(HDA_REG_STATESTS);
    os_log(hdaLog(), "HDA reset OK: GCAP=0x%04x ISS=%u OSS=%u STATESTS=0x%04x",
           gcap, fNumIss, fNumOss, ssts);
    IOLog("EdenIntelHDA: GCAP=0x%04x (ISS=%u, OSS=%u) STATESTS=0x%04x\n",
          gcap, fNumIss, fNumOss, ssts);

    if (fNumOss == 0) {
        IOLog("EdenIntelHDA: no output streams reported\n");
        return false;
    }
    return true;
}

bool EdenIntelHDADevice::setupCorbRirb(void)
{
    fCorbMem = allocDma(4096);
    fRirbMem = allocDma(4096);
    if (!fCorbMem || !fRirbMem)
        return false;

    fCorb = (volatile uint32_t *)fCorbMem->getBytesNoCopy();
    fRirb = (volatile uint64_t *)fRirbMem->getBytesNoCopy();

    IOPhysicalAddress corbPhys = fCorbMem->getPhysicalAddress();
    IOPhysicalAddress rirbPhys = fRirbMem->getPhysicalAddress();

    wr8(HDA_REG_CORBCTL, 0);
    wr8(HDA_REG_RIRBCTL, 0);
    for (int i = 0; i < 100; i++) {
        if ((rd8(HDA_REG_CORBCTL) & HDA_CORBCTL_RUN) == 0 &&
            (rd8(HDA_REG_RIRBCTL) & HDA_RIRBCTL_DMAEN) == 0)
            break;
        IODelay(10);
    }

    uint8_t corbSizeCode = 0x02U;
    uint16_t corbEntries = HDA_CORB_ENTRIES;
    if (!hda_select_ring_size(rd8(HDA_REG_CORBSIZE), &corbSizeCode, &corbEntries)) {
        corbSizeCode = 0x02U;
        corbEntries  = HDA_CORB_ENTRIES;
    }
    fCorbEntries = corbEntries;
    wr8(HDA_REG_CORBSIZE, corbSizeCode);
    wr32(HDA_REG_CORBLBASE, (uint32_t)(corbPhys & 0xFFFFFFFFULL));
    wr32(HDA_REG_CORBUBASE, (uint32_t)(corbPhys >> 32));
    wr16(HDA_REG_CORBWP, 0);
    wr16(HDA_REG_CORBRP, HDA_CORBRP_RST);
    for (int i = 0; i < 100; i++) {
        if (rd16(HDA_REG_CORBRP) & HDA_CORBRP_RST) break;
        IODelay(10);
    }
    wr16(HDA_REG_CORBRP, 0);
    for (int i = 0; i < 100; i++) {
        if ((rd16(HDA_REG_CORBRP) & HDA_CORBRP_RST) == 0) break;
        IODelay(10);
    }
    wr8(HDA_REG_CORBSTS, HDA_CORBSTS_CMEI);
    fCorbWp = 0;

    uint8_t rirbSizeCode = 0x02U;
    uint16_t rirbEntries = HDA_RIRB_ENTRIES;
    if (!hda_select_ring_size(rd8(HDA_REG_RIRBSIZE), &rirbSizeCode, &rirbEntries)) {
        rirbSizeCode = 0x02U;
        rirbEntries  = HDA_RIRB_ENTRIES;
    }
    fRirbEntries = rirbEntries;
    wr8(HDA_REG_RIRBSIZE, rirbSizeCode);
    wr32(HDA_REG_RIRBLBASE, (uint32_t)(rirbPhys & 0xFFFFFFFFULL));
    wr32(HDA_REG_RIRBUBASE, (uint32_t)(rirbPhys >> 32));
    wr16(HDA_REG_RIRBWP, HDA_RIRBWP_RST);
    wr16(HDA_REG_RINTCNT, 1);
    wr8(HDA_REG_RIRBSTS, HDA_RIRBSTS_RINTFL | HDA_RIRBSTS_RIRBOIS);
    fRirbRp = 0;

    wr8(HDA_REG_CORBCTL, HDA_CORBCTL_RUN);
    wr8(HDA_REG_RIRBCTL, HDA_RIRBCTL_DMAEN | HDA_RIRBCTL_INTCTL);
    IODelay(100);

    fUseCorb = true;
    return true;
}

bool EdenIntelHDADevice::sendVerb(uint32_t verb, uint32_t *respOut)
{
    if (fUseCorb && fCorbEntries > 0 && fRirbEntries > 0) {
        uint16_t nextWp = (uint16_t)((fCorbWp + 1U) % fCorbEntries);
        fCorb[nextWp] = OSSwapHostToLittleInt32(verb);
        OSSynchronizeIO();
        fCorbWp = nextWp;
        wr16(HDA_REG_CORBWP, fCorbWp);

        for (int i = 0; i < 2000; i++) {
            uint16_t rirbWp = (uint16_t)((rd16(HDA_REG_RIRBWP) & 0xFFU) % fRirbEntries);
            while (rirbWp != fRirbRp) {
                fRirbRp = (uint16_t)((fRirbRp + 1U) % fRirbEntries);
                uint64_t entry = OSSwapLittleToHostInt64(fRirb[fRirbRp]);
                wr8(HDA_REG_RIRBSTS, HDA_RIRBSTS_RINTFL);
                if (hda_rirb_is_unsolicited(entry)) {
                    if (freebsd_hda_unsol_is_hp_event(&fCodecRoute, fCodecAddr, entry)) {
                        __atomic_store_n(&fPendingJackPoll, true, __ATOMIC_RELEASE);
                    }
                    continue;
                }
                if (respOut)
                    *respOut = (uint32_t)(entry & 0xFFFFFFFFULL);
                return true;
            }
            IODelay(20);
        }
    }

    for (int i = 0; i < 500; i++) {
        if ((rd16(HDA_REG_ICS) & HDA_ICS_ICB) == 0)
            break;
        IODelay(10);
    }
    wr16(HDA_REG_ICS, HDA_ICS_IRV);
    wr32(HDA_REG_ICW, verb);
    wr16(HDA_REG_ICS, HDA_ICS_ICB);
    for (int i = 0; i < 1000; i++) {
        uint16_t ics = rd16(HDA_REG_ICS);
        if ((ics & HDA_ICS_ICB) == 0 && (ics & HDA_ICS_IRV)) {
            if (respOut)
                *respOut = rd32(HDA_REG_IRR);
            wr16(HDA_REG_ICS, HDA_ICS_IRV);
            return true;
        }
        IODelay(10);
    }
    return false;
}

int EdenIntelHDADevice::codecVerbBridge(void *ctx, uint32_t verb, uint32_t *respOut)
{
    EdenIntelHDADevice *self = static_cast<EdenIntelHDADevice *>(ctx);
    return (self && self->sendVerb(verb, respOut)) ? 1 : 0;
}

void EdenIntelHDADevice::setNodePowerD0(uint8_t nid, uint32_t maxWaitMs)
{
    sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_SET_POWER_STATE, 0x00U), NULL);
    if (maxWaitMs == 0)
        return;
    for (uint32_t i = 0; i < maxWaitMs; i++) {
        uint32_t pwr = 0;
        if (sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_GET_POWER_STATE, 0x00U), &pwr) &&
            hda_power_state_is_d0(pwr)) {
            return;
        }
        IODelay(1000);
    }
}

void EdenIntelHDADevice::unmuteWidgetAmp(uint8_t nid, uint32_t wcap, bool isOutput, uint8_t index)
{
    uint32_t ampCap = isOutput ? fAfgOutAmpCap : fAfgInAmpCap;
    if ((wcap & HDA_WCAP_AMP_OVR) != 0U) {
        uint32_t param = isOutput ? HDA_PARAM_OUT_AMP_CAP : HDA_PARAM_IN_AMP_CAP;
        uint32_t wAmpCap = 0;
        if (sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_GET_PARAM, param), &wAmpCap))
            ampCap = wAmpCap;
    }
    uint16_t payload = hda_amp_unmute_payload(ampCap, isOutput ? 1 : 0, index);
    sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_SET_AMP_GAIN_MUTE, payload), NULL);
}

uint8_t EdenIntelHDADevice::readConnList(uint8_t nid, uint8_t *outConns, uint8_t maxConns)
{
    uint32_t clenResp = 0;
    if (!sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_GET_PARAM, HDA_PARAM_CONN_LIST_LEN), &clenResp))
        return 0;

    bool longForm = (clenResp & 0x80U) != 0;
    uint32_t len = clenResp & 0x7FU;
    if (len == 0)
        return 0;

    uint8_t count = 0;
    uint8_t prevNid = 0;
    uint32_t step = longForm ? 2U : 4U;

    for (uint32_t idx = 0; idx < len && count < maxConns; idx += step) {
        uint32_t entryWord = 0;
        if (!sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_GET_CONN_LIST, idx), &entryWord))
            break;

        for (uint32_t s = 0; s < step && (idx + s) < len && count < maxConns; s++) {
            uint32_t raw = longForm ? ((entryWord >> (s * 16U)) & 0xFFFFU)
                                    : ((entryWord >> (s * 8U)) & 0xFFU);
            bool isRange = longForm ? ((raw & 0x8000U) != 0) : ((raw & 0x80U) != 0);
            uint8_t val = (uint8_t)(longForm ? (raw & 0x7FFFU) : (raw & 0x7FU));
            if (val == 0)
                continue;

            if (isRange && prevNid != 0 && val > prevNid) {
                for (uint8_t r = (uint8_t)(prevNid + 1U); r <= val && count < maxConns; r++) {
                    outConns[count++] = r;
                }
            } else {
                outConns[count++] = val;
            }
            prevNid = val;
        }
    }
    return count;
}

const freebsd_hda_widget_t *EdenIntelHDADevice::findWidget(uint8_t nid) const
{
    for (uint32_t i = 0; i < fWidgetCount; i++) {
        if (fWidgets[i].nid == nid)
            return &fWidgets[i];
    }
    return NULL;
}

bool EdenIntelHDADevice::findWidgetPath(uint8_t startNid, uint8_t targetType, uint8_t targetNid,
                                        uint8_t *pathOut, uint32_t maxDepth, uint32_t *lenOut)
{
    if (startNid == 0 || maxDepth < 2 || !pathOut || !lenOut)
        return false;

    /* Bounded BFS over fWidgets (max 64 nodes) */
    uint8_t queue[HDA_MAX_WIDGETS];
    uint8_t parent[HDA_MAX_WIDGETS];
    bool visited[HDA_MAX_WIDGETS];
    bzero(visited, sizeof(visited));

    auto indexOf = [&](uint8_t nid) -> int {
        for (uint32_t i = 0; i < fWidgetCount; i++) {
            if (fWidgets[i].nid == nid)
                return (int)i;
        }
        return -1;
    };

    int startIdx = indexOf(startNid);
    if (startIdx < 0)
        return false;

    uint32_t qHead = 0, qTail = 0;
    queue[qTail++] = (uint8_t)startIdx;
    parent[startIdx] = 0xFF;
    visited[startIdx] = true;

    int foundIdx = -1;
    while (qHead < qTail) {
        int curIdx = queue[qHead++];
        const freebsd_hda_widget_t *cur = &fWidgets[curIdx];

        if (curIdx != startIdx) {
            bool match = (targetNid != 0) ? (cur->nid == targetNid) : (cur->wtype == targetType);
            if (match) {
                foundIdx = curIdx;
                break;
            }
        }

        for (uint8_t c = 0; c < cur->conn_count; c++) {
            int nxtIdx = indexOf(cur->conns[c]);
            if (nxtIdx >= 0 && !visited[nxtIdx] && qTail < HDA_MAX_WIDGETS) {
                visited[nxtIdx] = true;
                parent[nxtIdx] = (uint8_t)curIdx;
                queue[qTail++] = (uint8_t)nxtIdx;
            }
        }
    }

    if (foundIdx < 0)
        return false;

    /* Reconstruct path from startNid -> ... -> foundIdx */
    uint8_t rev[HDA_MAX_WIDGETS];
    uint32_t revLen = 0;
    int walk = foundIdx;
    while (walk != 0xFF && revLen < HDA_MAX_WIDGETS) {
        rev[revLen++] = fWidgets[walk].nid;
        if (walk == startIdx)
            break;
        walk = (parent[walk] == 0xFF) ? 0xFF : (int)parent[walk];
    }

    if (revLen > maxDepth)
        return false;

    for (uint32_t i = 0; i < revLen; i++) {
        pathOut[i] = rev[revLen - 1U - i];
    }
    *lenOut = revLen;
    return true;
}

void EdenIntelHDADevice::configureWidgetPath(const uint8_t *path, uint32_t len, bool isOutput)
{
    (void)isOutput;
    for (uint32_t i = 0; i < len; i++) {
        uint8_t nid = path[i];
        const freebsd_hda_widget_t *w = findWidget(nid);
        if (!w)
            continue;

        if (w->wcap & HDA_WCAP_POWER)
            setNodePowerD0(nid, 10);
        else
            setNodePowerD0(nid, 0);

        uint8_t connIdx = 0;
        if (i + 1 < len && w->conn_count > 0) {
            uint8_t nextNid = path[i + 1];
            for (uint8_t c = 0; c < w->conn_count; c++) {
                if (w->conns[c] == nextNid) {
                    connIdx = c;
                    if (w->conn_count > 1) {
                        sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_SET_CONN_SEL, c), NULL);
                    }
                    break;
                }
            }
        }

        /* Unmute intermediate MIX / SEL widgets using their amp caps & exact input index */
        if (w->wtype == HDA_WIDGET_AUDIO_MIX || w->wtype == HDA_WIDGET_AUDIO_SEL) {
            if (w->wcap & HDA_WCAP_OUT_AMP)
                unmuteWidgetAmp(nid, w->wcap, true, 0);
            if (w->wcap & HDA_WCAP_IN_AMP)
                unmuteWidgetAmp(nid, w->wcap, false, connIdx);
        }
    }
}

void EdenIntelHDADevice::configureOutputPin(const freebsd_hda_widget_t *pin, uint8_t *dacOut, uint16_t fmt)
{
    if (!pin)
        return;

    uint8_t outPath[16];
    uint32_t outPathLen = 0;
    uint8_t dacNid = 0;
    if (findWidgetPath(pin->nid, HDA_WIDGET_AUDIO_OUT, 0, outPath, 16, &outPathLen)) {
        dacNid = outPath[outPathLen - 1U];
        configureWidgetPath(outPath, outPathLen, true);
        IOLog("EdenIntelHDA: output widget graph depth=%u (Pin=%u -> DAC=%u)\n",
              outPathLen, pin->nid, dacNid);
    } else if (dacOut && *dacOut != 0) {
        dacNid = *dacOut;
    }

    if (dacOut && dacNid != 0)
        *dacOut = dacNid;

    if (dacNid != 0) {
        const freebsd_hda_widget_t *dac = findWidget(dacNid);
        sendVerb(hda_make_verb(fCodecAddr, dacNid, HDA_VERB_SET_CHANNEL_STREAMID,
                               (HDA_PLAY_STREAM_TAG << 4) | 0x0U), NULL);
        sendVerb(hda_make_verb(fCodecAddr, dacNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);
        if (!dac || (dac->wcap & HDA_WCAP_OUT_AMP) != 0U)
            unmuteWidgetAmp(dacNid, dac ? dac->wcap : 0U, true, 0);
    }

    uint8_t pinCtrl = freebsd_hda_pin_output_ctrl(pin->cfg_default, pin->pin_cap);
    sendVerb(HDA_CMD_SET_PIN_WIDGET_CTRL(fCodecAddr, pin->nid, pinCtrl), NULL);
    if ((pin->wcap & HDA_WCAP_OUT_AMP) != 0U)
        unmuteWidgetAmp(pin->nid, pin->wcap, true, 0);
    if (freebsd_hda_pin_needs_eapd(pin->pin_cap, fCodecRoute.quirks))
        sendVerb(HDA_CMD_SET_EAPD_BTL_ENABLE(fCodecAddr, pin->nid,
                                             HDA_CMD_SET_EAPD_BTL_ENABLE_EAPD), NULL);
}

bool EdenIntelHDADevice::probeCodecAtAddress(uint8_t cad)
{
    fCodecAddr     = cad;
    fCodecVendorId = 0;
    fAfgNid        = 1;
    fAfgOutAmpCap  = 0;
    fAfgInAmpCap   = 0;
    fDacNid        = 0;
    fSecDacNid     = 0;
    fAdcNid        = 0;
    fOutPinNid     = 0;
    fSecOutPinNid  = 0;
    fInPinNid      = 0;
    fWidgetCount   = 0;
    bzero(fWidgets, sizeof(fWidgets));
    bzero(&fCodecRoute, sizeof(fCodecRoute));

    uint32_t vid = 0;
    if (!sendVerb(hda_make_verb(fCodecAddr, 0, HDA_VERB_GET_PARAM, HDA_PARAM_VENDOR_ID), &vid))
        return false;
    fCodecVendorId = vid;

    uint32_t rootNodes = 0;
    sendVerb(hda_make_verb(fCodecAddr, 0, HDA_VERB_GET_PARAM, HDA_PARAM_SUB_NODE_COUNT), &rootNodes);
    uint8_t fgStart = (uint8_t)((rootNodes >> 16) & 0xFFU);
    uint8_t fgCount = (uint8_t)(rootNodes & 0xFFU);
    fAfgNid = (fgCount > 0) ? fgStart : 1;

    for (uint8_t i = 0; i < fgCount; i++) {
        uint8_t nid = (uint8_t)(fgStart + i);
        uint32_t fgt = 0;
        if (sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_GET_PARAM, HDA_PARAM_FUNC_GROUP_TYPE), &fgt)) {
            if ((fgt & 0xFFU) == 0x01U) {
                fAfgNid = nid;
                break;
            }
        }
    }

    /* Power up AFG to D0 and wait for PS-Act == D0 (up to 50 ms on real codecs) */
    setNodePowerD0(fAfgNid, 50);

    sendVerb(hda_make_verb(fCodecAddr, fAfgNid, HDA_VERB_GET_PARAM, HDA_PARAM_OUT_AMP_CAP), &fAfgOutAmpCap);
    sendVerb(hda_make_verb(fCodecAddr, fAfgNid, HDA_VERB_GET_PARAM, HDA_PARAM_IN_AMP_CAP), &fAfgInAmpCap);

    uint32_t afgNodes = 0;
    sendVerb(hda_make_verb(fCodecAddr, fAfgNid, HDA_VERB_GET_PARAM, HDA_PARAM_SUB_NODE_COUNT), &afgNodes);
    uint8_t wStart = (uint8_t)((afgNodes >> 16) & 0xFFU);
    uint8_t wCount = (uint8_t)(afgNodes & 0xFFU);

    for (uint8_t i = 0; i < wCount && fWidgetCount < HDA_MAX_WIDGETS; i++) {
        uint8_t nid = (uint8_t)(wStart + i);
        uint32_t wcap = 0;
        if (!sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_GET_PARAM, HDA_PARAM_AUDIO_WIDGET_CAP), &wcap))
            continue;
        uint8_t wtype = (uint8_t)((wcap >> 20) & 0x0FU);
        setNodePowerD0(nid, (wcap & HDA_WCAP_POWER) ? 10 : 0);

        freebsd_hda_widget_t *wn = &fWidgets[fWidgetCount++];
        wn->nid         = nid;
        wn->wtype       = wtype;
        wn->wcap        = wcap;
        wn->pin_cap     = 0;
        wn->cfg_default = 0;
        if (wcap & HDA_WCAP_CONN_LIST) {
            wn->conn_count = readConnList(nid, wn->conns, HDA_MAX_CONNS);
        } else {
            wn->conn_count = 0;
        }

        if (wtype == HDA_WIDGET_AUDIO_OUT && fDacNid == 0) {
            fDacNid = nid;
        } else if (wtype == HDA_WIDGET_AUDIO_IN && fAdcNid == 0) {
            fAdcNid = nid;
        } else if (wtype == HDA_WIDGET_PIN_COMPLEX) {
            uint32_t cfg = 0;
            uint32_t pcap = 0;
            sendVerb(HDA_CMD_GET_CONFIGURATION_DEFAULT(fCodecAddr, nid), &cfg);
            sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_GET_PARAM, HDA_PARAM_PIN_CAP), &pcap);
            wn->cfg_default = cfg;
            wn->pin_cap     = pcap;
        }
    }

    /* Parse pin associations & quirks via ported FreeBSD hdaa_audio_as_parse() */
    if (freebsd_hda_audio_as_parse(fWidgets, fWidgetCount, fCodecVendorId, &fCodecRoute)) {
        fOutPinNid    = fCodecRoute.out_pin_nid;
        fSecOutPinNid = fCodecRoute.hp_pin_nid;
        fInPinNid     = fCodecRoute.in_pin_nid;
    }
    return true;
}

bool EdenIntelHDADevice::probeAndConfigCodec(void)
{
    uint16_t ssts = rd16(HDA_REG_STATESTS);
    uint8_t firstResponding = 0xFFU;
    bool foundAnalog = false;

    for (uint8_t c = 0; c < 15; c++) {
        if ((ssts & (1U << c)) == 0U)
            continue;
        if (!probeCodecAtAddress(c))
            continue;
        if (firstResponding == 0xFFU)
            firstResponding = c;
        if (fOutPinNid != 0) {
            foundAnalog = true;
            break;
        }
    }

    if (!foundAnalog) {
        uint8_t fallback = (firstResponding != 0xFFU) ? firstResponding : 0;
        if (!probeCodecAtAddress(fallback)) {
            IOLog("EdenIntelHDA: codec %u did not respond to VENDOR_ID\n", fallback);
            return false;
        }
    }

    /* Apply ported FreeBSD hdaa_patch_direct() codec quirks (e.g. ALC256 COEF 0x20:0x46) */
    int patched = freebsd_hda_patch_direct(fCodecAddr, fCodecVendorId, 0U,
                                           &EdenIntelHDADevice::codecVerbBridge, this);
    if (patched > 0) {
        IOLog("EdenIntelHDA: applied FreeBSD direct codec quirk (vid=0x%08x)\n", fCodecVendorId);
    }

    uint16_t fmt = hda_encode_format(fSampleRate, fChannels, fBitsPerSample);

    const freebsd_hda_widget_t *primPin = (fOutPinNid != 0) ? findWidget(fOutPinNid) : NULL;
    if (primPin) {
        configureOutputPin(primPin, &fDacNid, fmt);
    } else if (fDacNid != 0) {
        const freebsd_hda_widget_t *dac = findWidget(fDacNid);
        sendVerb(hda_make_verb(fCodecAddr, fDacNid, HDA_VERB_SET_CHANNEL_STREAMID,
                               (HDA_PLAY_STREAM_TAG << 4) | 0x0U), NULL);
        sendVerb(hda_make_verb(fCodecAddr, fDacNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);
        if (!dac || (dac->wcap & HDA_WCAP_OUT_AMP) != 0U)
            unmuteWidgetAmp(fDacNid, dac ? dac->wcap : 0U, true, 0);
    }

    /* Also configure secondary output pin (e.g. ALC256 Headphone alongside Speaker) */
    const freebsd_hda_widget_t *secPin = (fSecOutPinNid != 0) ? findWidget(fSecOutPinNid) : NULL;
    if (secPin) {
        configureOutputPin(secPin, &fSecDacNid, fmt);
    }

    /* FreeBSD hdaa.c jack-sense init & initial speaker/headphone redirection */
    if (freebsd_hda_jack_sense_init(fCodecAddr, &fCodecRoute,
                                    &EdenIntelHDADevice::codecVerbBridge, this) > 0) {
        IOLog("EdenIntelHDA: jack-sense enabled on HP pin=%u (plugged=%u)\n",
              fCodecRoute.hp_pin_nid, fCodecRoute.hp_plugged);
    }

    /* Traverse GET_CONN_LIST graph for input path (ADC -> ... -> InPin) */
    uint8_t inPath[16];
    uint32_t inPathLen = 0;
    if (fAdcNid != 0 && fInPinNid != 0 &&
        findWidgetPath(fAdcNid, HDA_WIDGET_PIN_COMPLEX, fInPinNid, inPath, 16, &inPathLen)) {
        configureWidgetPath(inPath, inPathLen, false);
        IOLog("EdenIntelHDA: input widget graph depth=%u (ADC=%u -> Pin=%u)\n",
              inPathLen, fAdcNid, fInPinNid);
    }

    if (fAdcNid != 0) {
        const freebsd_hda_widget_t *adc = findWidget(fAdcNid);
        sendVerb(hda_make_verb(fCodecAddr, fAdcNid, HDA_VERB_SET_CHANNEL_STREAMID,
                               (HDA_CAP_STREAM_TAG << 4) | 0x0U), NULL);
        sendVerb(hda_make_verb(fCodecAddr, fAdcNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);
        if (!adc || (adc->wcap & HDA_WCAP_IN_AMP) != 0U)
            unmuteWidgetAmp(fAdcNid, adc ? adc->wcap : 0U, false, 0);
    }
    if (fInPinNid != 0) {
        const freebsd_hda_widget_t *inPin = findWidget(fInPinNid);
        uint8_t inCtrl = inPin ? freebsd_hda_pin_input_ctrl(inPin->cfg_default, inPin->pin_cap)
                               : HDA_CMD_SET_PIN_WIDGET_CTRL_IN_ENABLE;
        sendVerb(HDA_CMD_SET_PIN_WIDGET_CTRL(fCodecAddr, fInPinNid, inCtrl), NULL);
    }

    os_log(hdaLog(), "HDA codec cad=%u vid=0x%08x AFG=%u widgets=%u DAC=%u/%u OutPin=%u/%u ADC=%u InPin=%u",
           fCodecAddr, fCodecVendorId, fAfgNid, fWidgetCount, fDacNid, fSecDacNid,
           fOutPinNid, fSecOutPinNid, fAdcNid, fInPinNid);
    IOLog("EdenIntelHDA: codec cad=%u vid=0x%08x AFG=%u widgets=%u DAC=%u/%u OutPin=%u/%u ADC=%u InPin=%u\n",
          fCodecAddr, fCodecVendorId, fAfgNid, fWidgetCount, fDacNid, fSecDacNid,
          fOutPinNid, fSecOutPinNid, fAdcNid, fInPinNid);
    return true;
}

bool EdenIntelHDADevice::allocStreams(void)
{
    fPlayRingMem = allocDma(HDA_RING_ALLOC_BYTES);
    fPlayBdlMem  = allocDma(4096);
    fCapRingMem  = allocDma(HDA_RING_ALLOC_BYTES);
    fCapBdlMem   = allocDma(4096);
    if (!fPlayRingMem || !fPlayBdlMem || !fCapRingMem || !fCapBdlMem)
        return false;

    fPlayRing = (uint8_t *)fPlayRingMem->getBytesNoCopy();
    fPlayBdl  = (hda_bdl_entry_t *)fPlayBdlMem->getBytesNoCopy();
    fCapRing  = (uint8_t *)fCapRingMem->getBytesNoCopy();
    fCapBdl   = (hda_bdl_entry_t *)fCapBdlMem->getBytesNoCopy();

    populateBdl();
    return true;
}

/*
 * Called with fStreamLock held and interrupts ENABLED (never under fHwLock).
 * Performs stream halt, SRST toggle, and BDL/CBL/LVI/FMT setup without
 * blocking interrupts, then returns ready for the atomic RUN bit write.
 */
void EdenIntelHDADevice::programStreamPrepare(uint8_t sdIdx, uint8_t tag,
                                              IOBufferMemoryDescriptor *bdlMem, uint16_t fmt)
{
    (void)tag;
    uint32_t base = HDA_SD_BASE(sdIdx);

    /* Halt stream with IRQs enabled */
    wr32(base + HDA_SD_CTL, 0);
    for (int i = 0; i < 200; i++) {
        if ((rd32(base + HDA_SD_CTL) & HDA_SD_CTL_RUN) == 0)
            break;
        IODelay(20);
    }

    /* Stream reset pulse with IRQs enabled */
    wr32(base + HDA_SD_CTL, HDA_SD_CTL_SRST);
    for (int i = 0; i < 200; i++) {
        if (rd32(base + HDA_SD_CTL) & HDA_SD_CTL_SRST)
            break;
        IODelay(20);
    }
    wr32(base + HDA_SD_CTL, 0);
    for (int i = 0; i < 200; i++) {
        if ((rd32(base + HDA_SD_CTL) & HDA_SD_CTL_SRST) == 0)
            break;
        IODelay(20);
    }

    wr8(base + HDA_SD_STS, HDA_SD_STS_CLEAR);

    IOPhysicalAddress bdlPhys = bdlMem->getPhysicalAddress();
    wr32(base + HDA_SD_CBL, fRingBytes);
    wr16(base + HDA_SD_LVI, (uint16_t)(fBdlEntries - 1U));
    wr16(base + HDA_SD_FMT, fmt);
    wr32(base + HDA_SD_BDPL, (uint32_t)(bdlPhys & 0xFFFFFFFFULL));
    wr32(base + HDA_SD_BDPU, (uint32_t)(bdlPhys >> 32));
}

/*
 * Pure memory-only LPIB state fold; MUST be called with fHwLock held.
 * Never performs MMIO so fHwLock hold time stays O(1) nanoseconds.
 */
void EdenIntelHDADevice::applyLpibLocked(bool hasPlay, uint32_t playLpib,
                                         bool hasCap, uint32_t capLpib)
{
    if (fRingBytes == 0)
        return;

    if (hasPlay && fPlayRunning && playLpib < fRingBytes) {
        uint32_t delta = (playLpib >= fPlayLastLpib)
            ? (playLpib - fPlayLastLpib)
            : ((fRingBytes - fPlayLastLpib) + playLpib);
        fPlayTotalBytes += delta;
        fPlayLastLpib = playLpib;
        if (delta > 0) {
            if (delta > fPlayBufferedBytes) {
                fPlayXrunCount++;
                fPlayBufferedBytes = 0;
            } else {
                fPlayBufferedBytes -= delta;
            }
        }
    }
    if (hasCap && fCapRunning && fNumIss > 0 && capLpib < fRingBytes) {
        uint32_t delta = (capLpib >= fCapLastLpib)
            ? (capLpib - fCapLastLpib)
            : ((fRingBytes - fCapLastLpib) + capLpib);
        fCapTotalBytes += delta;
        fCapLastLpib = capLpib;
        if (delta > 0) {
            fCapBufferedBytes += delta;
            if (fCapBufferedBytes > fRingBytes) {
                fCapXrunCount++;
                fCapBufferedBytes = fRingBytes;
                fCapReadPos = capLpib;
            }
        }
    }
}

/*
 * Samples SD_LPIB via MMIO under sleepable fMmioLock (interrupts ENABLED),
 * then folds results into RAM state under leaf fHwLock. Non-blocking callers
 * (status ioctls / ring I/O) use IOLockTryLock so concurrent threads never
 * stall behind a QEMU BQL MMIO exit.
 */
void EdenIntelHDADevice::refreshLpib(bool blocking)
{
    if (!fMmio || fRingBytes == 0)
        return;

    if (!__atomic_load_n(&fPlayRunning, __ATOMIC_ACQUIRE) &&
        !__atomic_load_n(&fCapRunning, __ATOMIC_ACQUIRE))
        return;

    if (blocking) {
        IOLockLock(fMmioLock);
    } else if (!IOLockTryLock(fMmioLock)) {
        return;
    }

    bool hasPlay = __atomic_load_n(&fPlayRunning, __ATOMIC_ACQUIRE);
    bool hasCap  = (__atomic_load_n(&fCapRunning, __ATOMIC_ACQUIRE) && fNumIss > 0);
    uint32_t playLpib = hasPlay ? rd32(HDA_SD_BASE(fPlaySdIdx) + HDA_SD_LPIB) : 0;
    uint32_t capLpib  = hasCap  ? rd32(HDA_SD_BASE(fCapSdIdx) + HDA_SD_LPIB)  : 0;

    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    applyLpibLocked(hasPlay, playLpib, hasCap, capLpib);
    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);

    IOLockUnlock(fMmioLock);
}

void EdenIntelHDADevice::interruptOccurred(OSObject *owner, IOInterruptEventSource *sender, int count)
{
    (void)sender; (void)count;
    EdenIntelHDADevice *self = OSDynamicCast(EdenIntelHDADevice, owner);
    if (self)
        self->handleInterrupt();
}

void EdenIntelHDADevice::pollTimerFired(OSObject *owner, IOTimerEventSource *sender)
{
    EdenIntelHDADevice *self = OSDynamicCast(EdenIntelHDADevice, owner);
    if (!self)
        return;
    self->handleInterrupt();
    if (__atomic_load_n(&self->fPlayRunning, __ATOMIC_ACQUIRE) ||
        __atomic_load_n(&self->fCapRunning, __ATOMIC_ACQUIRE)) {
        sender->setTimeoutMS(5);
    }
}

void EdenIntelHDADevice::handleInterrupt(void)
{
    if (!fMmio)
        return;

    uint64_t now = mach_absolute_time();
    uint32_t wokenDirs = 0;
    bool playBcis = false, playErr = false;
    bool capBcis  = false, capErr  = false;
    bool hasPlay  = false, hasCap  = false;
    uint32_t playLpib = 0, capLpib = 0;

    /*
     * Both IOInterruptEventSource (no-filter) and IOTimerEventSource run on
     * fWorkLoop with interrupts ENABLED. Perform all BAR0 MMIO under sleepable
     * fMmioLock so QEMU BQL exits never stall a spinlock.
     */
    IOLockLock(fMmioLock);

    bool playRun = __atomic_load_n(&fPlayRunning, __ATOMIC_ACQUIRE);
    bool capRun  = (__atomic_load_n(&fCapRunning, __ATOMIC_ACQUIRE) && fNumIss > 0);
    uint32_t intsts = rd32(HDA_REG_INTSTS);

    if ((intsts & (1U << fPlaySdIdx)) || (fPollingMode && playRun)) {
        uint32_t base = HDA_SD_BASE(fPlaySdIdx);
        uint8_t sts = rd8(base + HDA_SD_STS);
        if (sts & HDA_SD_STS_CLEAR) {
            wr8(base + HDA_SD_STS, sts & HDA_SD_STS_CLEAR);
            if (sts & HDA_SD_STS_BCIS)
                playBcis = true;
            if (sts & (HDA_SD_STS_FIFOE | HDA_SD_STS_DESE))
                playErr = true;
        }
    }
    if (fNumIss > 0 && ((intsts & (1U << fCapSdIdx)) || (fPollingMode && capRun))) {
        uint32_t base = HDA_SD_BASE(fCapSdIdx);
        uint8_t sts = rd8(base + HDA_SD_STS);
        if (sts & HDA_SD_STS_CLEAR) {
            wr8(base + HDA_SD_STS, sts & HDA_SD_STS_CLEAR);
            if (sts & HDA_SD_STS_BCIS)
                capBcis = true;
            if (sts & (HDA_SD_STS_FIFOE | HDA_SD_STS_DESE))
                capErr = true;
        }
    }
    bool hpUnsol = __atomic_exchange_n(&fPendingJackPoll, false, __ATOMIC_ACQ_REL);
    if (intsts & (1U << 30)) {
        uint8_t rsts = rd8(HDA_REG_RIRBSTS);
        if (rsts & HDA_RIRBSTS_RINTFL)
            wr8(HDA_REG_RIRBSTS, HDA_RIRBSTS_RINTFL);
        if (fUseCorb && fRirb != NULL && fRirbEntries > 0) {
            uint16_t rirbWp = (uint16_t)((rd16(HDA_REG_RIRBWP) & 0xFFU) % fRirbEntries);
            while (rirbWp != fRirbRp) {
                fRirbRp = (uint16_t)((fRirbRp + 1U) % fRirbEntries);
                uint64_t entry = OSSwapLittleToHostInt64(fRirb[fRirbRp]);
                if (freebsd_hda_unsol_is_hp_event(&fCodecRoute, fCodecAddr, entry)) {
                    hpUnsol = true;
                }
            }
        }
    }
    if (hpUnsol) {
        /* Safe: holding sleepable fMmioLock only (zero MMIO under fHwLock) */
        freebsd_hda_jack_sense_poll(fCodecAddr, &fCodecRoute,
                                    &EdenIntelHDADevice::codecVerbBridge, this);
    }

    if (playRun) {
        playLpib = rd32(HDA_SD_BASE(fPlaySdIdx) + HDA_SD_LPIB);
        hasPlay = true;
    }
    if (capRun) {
        capLpib = rd32(HDA_SD_BASE(fCapSdIdx) + HDA_SD_LPIB);
        hasCap = true;
    }

    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    if (playBcis) {
        fPlayIrqCount++;
        fPlayTimestampMach = now;
        wokenDirs |= EDEN_AUDIO_DIR_PLAYBACK;
    }
    if (playErr)
        fPlayXrunCount++;
    if (capBcis) {
        fCapIrqCount++;
        fCapTimestampMach = now;
        wokenDirs |= EDEN_AUDIO_DIR_CAPTURE;
    }
    if (capErr)
        fCapXrunCount++;

    applyLpibLocked(hasPlay, playLpib, hasCap, capLpib);

    if (fPollingMode && fPeriodBytes > 0) {
        if (fPlayRunning) {
            uint64_t pIdx = fPlayTotalBytes / fPeriodBytes;
            if (pIdx > fPlayLastPeriodIdx) {
                fPlayLastPeriodIdx = pIdx;
                if (!(wokenDirs & EDEN_AUDIO_DIR_PLAYBACK)) {
                    fPlayIrqCount++;
                    fPlayTimestampMach = now;
                    wokenDirs |= EDEN_AUDIO_DIR_PLAYBACK;
                }
            }
        }
        if (fCapRunning) {
            uint64_t cIdx = fCapTotalBytes / fPeriodBytes;
            if (cIdx > fCapLastPeriodIdx) {
                fCapLastPeriodIdx = cIdx;
                if (!(wokenDirs & EDEN_AUDIO_DIR_CAPTURE)) {
                    fCapIrqCount++;
                    fCapTimestampMach = now;
                    wokenDirs |= EDEN_AUDIO_DIR_CAPTURE;
                }
            }
        }
    }
    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);

    IOLockUnlock(fMmioLock);

    if (wokenDirs != 0 && fEngine != NULL) {
        fEngine->notifyPeriodWakeup(wokenDirs, now);
    }
}

bool EdenIntelHDADevice::initHardware(IOService *provider)
{
    fPci = OSDynamicCast(IOPCIDevice, provider);
    if (!fPci) {
        IOLog("EdenIntelHDA: provider is not IOPCIDevice\n");
        return false;
    }

    fVendorId = fPci->configRead16(kIOPCIConfigVendorID);
    fDeviceId = fPci->configRead16(kIOPCIConfigDeviceID);
    fPci->setMemoryEnable(true);
    fPci->setBusMasterEnable(true);

    const freebsd_hda_ctrl_t *ctrl = freebsd_hda_find_ctrl(fVendorId, fDeviceId);
    if (ctrl != NULL) {
        fCtrlQuirks = ctrl->quirks;
        IOLog("EdenIntelHDA: matched FreeBSD controller %s (quirks=0x%x)\n",
              ctrl->desc, fCtrlQuirks);
    } else if (fVendorId == HDA_PCI_VENDOR_INTEL) {
        fCtrlQuirks = HDAC_QUIRK_TCSEL_ZERO | HDAC_QUIRK_SNOOP_ENABLE;
    } else {
        fCtrlQuirks = 0U;
    }

    /*
     * Apply FreeBSD hdac.c PCI config quirks: force Traffic Class 0
     * (TCSEL[2:0] = 0) and clear PCIe DEVC No-Snoop so CORB/RIRB/BDL DMA
     * remains cache-coherent with CPU memory.
     */
    if ((fCtrlQuirks & HDAC_QUIRK_TCSEL_ZERO) != 0U) {
        UInt8 tcsel = fPci->configRead8(HDA_PCI_REG_TCSEL);
        if ((tcsel & HDA_PCI_TCSEL_MASK) != 0U) {
            fPci->configWrite8(HDA_PCI_REG_TCSEL, (UInt8)(tcsel & ~HDA_PCI_TCSEL_MASK));
        }
    }
    if ((fCtrlQuirks & HDAC_QUIRK_SNOOP_ENABLE) != 0U) {
        UInt16 devc = fPci->configRead16(HDA_PCI_REG_DEVC);
        if (devc != 0xFFFFU && (devc & HDA_PCI_DEVC_NSNPEN) != 0U) {
            fPci->configWrite16(HDA_PCI_REG_DEVC, (UInt16)(devc & ~HDA_PCI_DEVC_NSNPEN));
        }
    }

    fBar0Map = mapBar0(fPci);
    if (!fBar0Map) {
        IOLog("EdenIntelHDA: failed to map BAR0 (pci %04x:%04x)\n", fVendorId, fDeviceId);
        return false;
    }
    fMmio = (volatile uint8_t *)fBar0Map->getVirtualAddress();

    setDeviceName("EdenOS Intel HDA");
    setManufacturerName("EdenOS");

    if (!resetController())
        return false;

    if (!setupCorbRirb()) {
        IOLog("EdenIntelHDA: CORB/RIRB setup failed, using Immediate Command fallback\n");
        fUseCorb = false;
    }

    if (!probeAndConfigCodec()) {
        IOLog("EdenIntelHDA: codec init warning (continuing with DMA stream setup)\n");
    }

    if (!allocStreams()) {
        IOLog("EdenIntelHDA: DMA stream allocation failed\n");
        return false;
    }

    int irqType = 0;
    bool irqWired = false;
    if (fPci->getInterruptType(0, &irqType) == kIOReturnSuccess) {
        fIrqSource = IOInterruptEventSource::interruptEventSource(
            this, &EdenIntelHDADevice::interruptOccurred, fPci, 0);
        if (fIrqSource && fWorkLoop) {
            if (fWorkLoop->addEventSource(fIrqSource) == kIOReturnSuccess) {
                fIrqSource->enable();
                irqWired = true;
            } else {
                fIrqSource->release();
                fIrqSource = NULL;
            }
        }
    }
    if (!irqWired && fWorkLoop) {
        fPollTimer = IOTimerEventSource::timerEventSource(
            this, &EdenIntelHDADevice::pollTimerFired);
        if (fPollTimer && fWorkLoop->addEventSource(fPollTimer) == kIOReturnSuccess) {
            fPollingMode = true;
            IOLog("EdenIntelHDA: no PCI IRQ route; using 5ms IOTimerEventSource polling\n");
        } else if (fPollTimer) {
            fPollTimer->release();
            fPollTimer = NULL;
        }
    }

    uint32_t intMask = HDA_INTCTL_GIE | HDA_INTCTL_CIE | (1U << fPlaySdIdx);
    if (fNumIss > 0)
        intMask |= (1U << fCapSdIdx);
    wr32(HDA_REG_INTCTL, intMask);

    EdenIntelHDAEngine *engine = new EdenIntelHDAEngine;
    if (!engine || !engine->initWithDevice(this)) {
        if (engine) engine->release();
        return false;
    }

    fEngine = engine;
    IOReturn kr = activateAudioEngine(engine);
    engine->release();
    if (kr != kIOReturnSuccess) {
        fEngine = NULL;
        IOLog("EdenIntelHDA: activateAudioEngine failed (0x%x)\n", kr);
        return false;
    }

    os_log(hdaLog(), "EdenIntelHDA ready: pci=%04x:%04x codec=0x%08x playSD=%u capSD=%u period=%uB ring=%uB",
           fVendorId, fDeviceId, fCodecVendorId, fPlaySdIdx, fCapSdIdx, fPeriodBytes, fRingBytes);
    IOLog("EdenIntelHDA: ready pci=%04x:%04x codec=0x%08x playSD=%u capSD=%u period=%uB ring=%uB\n",
          fVendorId, fDeviceId, fCodecVendorId, fPlaySdIdx, fCapSdIdx, fPeriodBytes, fRingBytes);
    return true;
}

void EdenIntelHDADevice::stop(IOService *provider)
{
    fEngine = NULL;
    stopStreams(EDEN_AUDIO_DIR_PLAYBACK | EDEN_AUDIO_DIR_CAPTURE);
    if (fMmio) {
        IOLockLock(fMmioLock);
        wr32(HDA_REG_INTCTL, 0);
        wr8(HDA_REG_CORBCTL, 0);
        wr8(HDA_REG_RIRBCTL, 0);
        IOLockUnlock(fMmioLock);
    }
    if (fPollTimer)
        fPollTimer->cancelTimeout();
    if (fIrqSource)
        fIrqSource->disable();
    IOAudioDevice::stop(provider);
}

IOReturn EdenIntelHDADevice::startStreams(uint32_t dirs)
{
    IOLockLock(fStreamLock);
    IOLockLock(fMmioLock);

    uint16_t fmt = hda_encode_format(fSampleRate, fChannels, fBitsPerSample);

    if ((dirs & EDEN_AUDIO_DIR_PLAYBACK) && !fPlayRunning) {
        if (fDacNid != 0)
            sendVerb(hda_make_verb(fCodecAddr, fDacNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);
        if (fSecDacNid != 0 && fSecDacNid != fDacNid)
            sendVerb(hda_make_verb(fCodecAddr, fSecDacNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);

        /* Prepare stream & write SD_CTL with IRQs ENABLED (never under fHwLock) */
        populateBdl();
        programStreamPrepare(fPlaySdIdx, HDA_PLAY_STREAM_TAG, fPlayBdlMem, fmt);

        uint32_t base = HDA_SD_BASE(fPlaySdIdx);
        uint32_t ctl  = ((uint32_t)HDA_PLAY_STREAM_TAG << HDA_SD_CTL_STRM_SHIFT) |
                        HDA_SD_CTL_IOCE | HDA_SD_CTL_FEIE | HDA_SD_CTL_DEIE | HDA_SD_CTL_RUN;

        wr32(base + HDA_SD_CTL, ctl);

        IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
        fPlayLastLpib = 0;
        fPlayLastPeriodIdx = (fPeriodBytes > 0) ? (fPlayTotalBytes / fPeriodBytes) : 0;
        __atomic_store_n(&fPlayRunning, true, __ATOMIC_RELEASE);
        IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);

        os_log(hdaLog(), "EdenIntelHDA: playback DMA started (SD%u fmt=0x%04x period=%uB)",
               fPlaySdIdx, fmt, fPeriodBytes);
    }

    if ((dirs & EDEN_AUDIO_DIR_CAPTURE) && fNumIss > 0 && !fCapRunning) {
        if (fAdcNid != 0)
            sendVerb(hda_make_verb(fCodecAddr, fAdcNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);

        populateBdl();
        programStreamPrepare(fCapSdIdx, HDA_CAP_STREAM_TAG, fCapBdlMem, fmt);

        uint32_t base = HDA_SD_BASE(fCapSdIdx);
        uint32_t ctl  = ((uint32_t)HDA_CAP_STREAM_TAG << HDA_SD_CTL_STRM_SHIFT) |
                        HDA_SD_CTL_IOCE | HDA_SD_CTL_FEIE | HDA_SD_CTL_DEIE | HDA_SD_CTL_RUN;

        wr32(base + HDA_SD_CTL, ctl);

        IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
        fCapLastLpib = 0;
        fCapLastPeriodIdx = (fPeriodBytes > 0) ? (fCapTotalBytes / fPeriodBytes) : 0;
        fCapBufferedBytes = 0;
        __atomic_store_n(&fCapRunning, true, __ATOMIC_RELEASE);
        IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);

        os_log(hdaLog(), "EdenIntelHDA: capture DMA started (SD%u fmt=0x%04x period=%uB)",
               fCapSdIdx, fmt, fPeriodBytes);
    }

    bool anyRunning = (__atomic_load_n(&fPlayRunning, __ATOMIC_ACQUIRE) ||
                       __atomic_load_n(&fCapRunning, __ATOMIC_ACQUIRE));
    IOLockUnlock(fMmioLock);

    if (fPollingMode && fPollTimer && anyRunning) {
        fPollTimer->setTimeoutMS(5);
    }

    IOLockUnlock(fStreamLock);
    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::stopStreams(uint32_t dirs)
{
    IOLockLock(fStreamLock);
    IOLockLock(fMmioLock);

    bool playRun = __atomic_load_n(&fPlayRunning, __ATOMIC_ACQUIRE);
    bool capRun  = (__atomic_load_n(&fCapRunning, __ATOMIC_ACQUIRE) && fNumIss > 0);
    uint32_t playLpib = (playRun && fMmio) ? rd32(HDA_SD_BASE(fPlaySdIdx) + HDA_SD_LPIB) : 0;
    uint32_t capLpib  = (capRun  && fMmio) ? rd32(HDA_SD_BASE(fCapSdIdx) + HDA_SD_LPIB)  : 0;

    bool stopPlay = ((dirs & EDEN_AUDIO_DIR_PLAYBACK) && playRun);
    bool stopCap  = ((dirs & EDEN_AUDIO_DIR_CAPTURE) && capRun);

    if (stopPlay && fMmio) {
        uint32_t base = HDA_SD_BASE(fPlaySdIdx);
        wr32(base + HDA_SD_CTL, rd32(base + HDA_SD_CTL) & ~HDA_SD_CTL_RUN);
        wr8(base + HDA_SD_STS, HDA_SD_STS_CLEAR);
    }
    if (stopCap && fMmio) {
        uint32_t base = HDA_SD_BASE(fCapSdIdx);
        wr32(base + HDA_SD_CTL, rd32(base + HDA_SD_CTL) & ~HDA_SD_CTL_RUN);
        wr8(base + HDA_SD_STS, HDA_SD_STS_CLEAR);
    }

    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    applyLpibLocked(playRun && fMmio != NULL, playLpib, capRun && fMmio != NULL, capLpib);
    if (stopPlay)
        __atomic_store_n(&fPlayRunning, false, __ATOMIC_RELEASE);
    if (stopCap)
        __atomic_store_n(&fCapRunning, false, __ATOMIC_RELEASE);
    uint64_t playTotal = fPlayTotalBytes;
    uint64_t playIrqs  = fPlayIrqCount;
    uint32_t playXruns = fPlayXrunCount;
    bool anyRunning = (fPlayRunning || fCapRunning);
    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);

    IOLockUnlock(fMmioLock);

    if (fPollingMode && fPollTimer && !anyRunning) {
        fPollTimer->cancelTimeout();
    }

    os_log(hdaLog(), "EdenIntelHDA: streams stopped (dirs=0x%x playTotal=%llu irqs=%llu xruns=%u)",
           dirs, (unsigned long long)playTotal, (unsigned long long)playIrqs, playXruns);

    IOLockUnlock(fStreamLock);
    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::setFormat(uint32_t rate, uint32_t channels, uint32_t bits, uint32_t sampleFormat)
{
    if (sampleFormat != EDEN_AUDIO_FMT_PCM_INT)
        return kIOReturnUnsupported;
    if (bits != 16U && bits != 24U && bits != 32U)
        return kIOReturnBadArgument;

    IOLockLock(fStreamLock);
    IOLockLock(fMmioLock);
    fSampleRate    = rate;
    fChannels      = channels;
    fBitsPerSample = bits;
    recomputeGeometry();
    populateBdl();

    uint16_t fmt = hda_encode_format(rate, channels, bits);
    if (fDacNid != 0)
        sendVerb(hda_make_verb(fCodecAddr, fDacNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);
    if (fSecDacNid != 0 && fSecDacNid != fDacNid)
        sendVerb(hda_make_verb(fCodecAddr, fSecDacNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);
    if (fAdcNid != 0)
        sendVerb(hda_make_verb(fCodecAddr, fAdcNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);

    IOLockUnlock(fMmioLock);
    IOLockUnlock(fStreamLock);
    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::fillInfo(eden_audio_info_t *out)
{
    if (!out)
        return kIOReturnBadArgument;
    out->pci_vendor_id   = fVendorId;
    out->pci_device_id   = fDeviceId;
    out->codec_vendor_id = fCodecVendorId;
    out->buffer_bytes    = fRingBytes;
    out->period_bytes    = fPeriodBytes;
    out->active_dirs     = (__atomic_load_n(&fPlayRunning, __ATOMIC_ACQUIRE) ? EDEN_AUDIO_DIR_PLAYBACK : 0U) |
                           (__atomic_load_n(&fCapRunning, __ATOMIC_ACQUIRE)  ? EDEN_AUDIO_DIR_CAPTURE  : 0U);
    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::fillStatus(eden_audio_status_t *out)
{
    if (!out)
        return kIOReturnBadArgument;

    uint32_t fb = frameBytes();
    if (fb == 0) fb = 4U;

    /* Sample hardware LPIB outside fHwLock (non-blocking try-lock on fMmioLock) */
    refreshLpib(false);

    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    out->play_lpib           = fPlayLastLpib;
    out->play_write_pos      = fPlayWritePos;
    out->play_total_bytes    = fPlayTotalBytes;
    out->play_written_bytes  = fPlayWrittenBytes;
    out->play_irq_count      = fPlayIrqCount;
    out->cap_lpib            = fCapLastLpib;
    out->cap_read_pos        = fCapReadPos;
    out->cap_total_bytes     = fCapTotalBytes;
    out->cap_irq_count       = fCapIrqCount;
    out->running_dirs        = (fPlayRunning ? EDEN_AUDIO_DIR_PLAYBACK : 0U) |
                               (fCapRunning  ? EDEN_AUDIO_DIR_CAPTURE  : 0U);
    out->sample_format       = EDEN_AUDIO_FMT_PCM_INT;
    out->play_timestamp_mach = fPlayTimestampMach;
    out->cap_timestamp_mach  = fCapTimestampMach;
    out->play_frame_pos      = fPlayTotalBytes / fb;
    out->cap_frame_pos       = fCapTotalBytes / fb;
    out->play_xrun_count     = fPlayXrunCount;
    out->cap_xrun_count      = fCapXrunCount;
    out->period_seq          = fEngine ? fEngine->getPeriodSeq() : 0;
    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);
    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::writePlayback(const void *data, size_t bytes, size_t *written)
{
    if (!fPlayRing || !data || fRingBytes == 0)
        return kIOReturnBadArgument;

    const uint8_t *src = (const uint8_t *)data;
    size_t rem = bytes;
    size_t totalWritten = 0;
    int spinBudgetMs = 50;

    while (rem > 0) {
        refreshLpib(false);

        IOLockLock(fRingLock);
        IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
        uint32_t ringBytes = fRingBytes;
        /* LPIB backpressure: never overwrite unplayed DMA frames while running */
        uint32_t freeBytes = ringBytes;
        if (fPlayRunning) {
            freeBytes = (fPlayBufferedBytes < ringBytes) ? (ringBytes - fPlayBufferedBytes) : 0U;
        }
        uint32_t writePos = fPlayWritePos;
        IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);

        if (freeBytes == 0) {
            IOLockUnlock(fRingLock);
            if (spinBudgetMs <= 0)
                break;
            IOSleep(1);
            spinBudgetMs--;
            continue;
        }

        size_t toCopy = (rem < (size_t)freeBytes) ? rem : (size_t)freeBytes;
        size_t copied = 0;
        while (copied < toCopy) {
            uint32_t contig = ringBytes - writePos;
            size_t chunk = ((toCopy - copied) < (size_t)contig) ? (toCopy - copied) : (size_t)contig;
            bcopy(src, fPlayRing + writePos, chunk);
            writePos = (writePos + (uint32_t)chunk) % ringBytes;
            src += chunk;
            copied += chunk;
        }
        OSSynchronizeIO();

        istate = IOSimpleLockLockDisableInterrupt(fHwLock);
        fPlayWritePos = writePos;
        fPlayWrittenBytes += copied;
        if (fPlayBufferedBytes + (uint32_t)copied <= ringBytes)
            fPlayBufferedBytes += (uint32_t)copied;
        else
            fPlayBufferedBytes = ringBytes;
        IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);
        IOLockUnlock(fRingLock);

        rem -= copied;
        totalWritten += copied;
    }

    if (written)
        *written = totalWritten;
    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::readCapture(void *data, size_t bytes, size_t *got)
{
    if (!fCapRing || !data || fRingBytes == 0)
        return kIOReturnBadArgument;

    uint8_t *dst = (uint8_t *)data;
    size_t rem = bytes;
    refreshLpib(false);

    IOLockLock(fRingLock);
    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    uint32_t ringBytes = fRingBytes;
    uint32_t readPos = fCapReadPos;
    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);

    while (rem > 0) {
        uint32_t avail = ringBytes - readPos;
        size_t chunk = (rem < (size_t)avail) ? rem : (size_t)avail;
        bcopy(fCapRing + readPos, dst, chunk);
        readPos = (readPos + (uint32_t)chunk) % ringBytes;
        dst += chunk;
        rem -= chunk;
    }

    istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    fCapReadPos = readPos;
    if (fCapBufferedBytes >= (uint32_t)bytes)
        fCapBufferedBytes -= (uint32_t)bytes;
    else
        fCapBufferedBytes = 0;
    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);
    IOLockUnlock(fRingLock);

    if (got)
        *got = bytes;
    return kIOReturnSuccess;
}

IOMemoryDescriptor *EdenIntelHDADevice::getRingDescriptor(uint32_t dir,
                                                          uint32_t *outRingBytes,
                                                          uint32_t *outPeriodBytes)
{
    IOBufferMemoryDescriptor *mem = (dir == EDEN_AUDIO_DIR_CAPTURE) ? fCapRingMem : fPlayRingMem;
    if (!mem)
        return NULL;

    if (outRingBytes)   *outRingBytes   = fRingBytes;
    if (outPeriodBytes) *outPeriodBytes = fPeriodBytes;
    return mem;
}

IOReturn EdenIntelHDADevice::commitRing(uint32_t dir, uint32_t bytes, eden_audio_commit_t *outCommit)
{
    if (fRingBytes == 0)
        return kIOReturnNotReady;

    refreshLpib(false);

    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    if (dir == EDEN_AUDIO_DIR_PLAYBACK) {
        fPlayWritePos = (fPlayWritePos + bytes) % fRingBytes;
        fPlayWrittenBytes += bytes;
        if (fPlayBufferedBytes + bytes <= fRingBytes)
            fPlayBufferedBytes += bytes;
        else
            fPlayBufferedBytes = fRingBytes;
        if (outCommit) {
            outCommit->hw_pos         = fPlayLastLpib;
            outCommit->sw_pos         = fPlayWritePos;
            outCommit->timestamp_mach = fPlayTimestampMach;
            outCommit->period_seq     = fEngine ? fEngine->getPeriodSeq() : 0;
        }
    } else if (dir == EDEN_AUDIO_DIR_CAPTURE) {
        fCapReadPos = (fCapReadPos + bytes) % fRingBytes;
        if (fCapBufferedBytes >= bytes)
            fCapBufferedBytes -= bytes;
        else
            fCapBufferedBytes = 0;
        if (outCommit) {
            outCommit->hw_pos         = fCapLastLpib;
            outCommit->sw_pos         = fCapReadPos;
            outCommit->timestamp_mach = fCapTimestampMach;
            outCommit->period_seq     = fEngine ? fEngine->getPeriodSeq() : 0;
        }
    }
    OSSynchronizeIO();
    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);
    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::resetStreams(void)
{
    stopStreams(EDEN_AUDIO_DIR_PLAYBACK | EDEN_AUDIO_DIR_CAPTURE);
    IOLockLock(fRingLock);
    if (fPlayRing) bzero(fPlayRing, HDA_RING_ALLOC_BYTES);
    if (fCapRing)  bzero(fCapRing, HDA_RING_ALLOC_BYTES);
    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    fPlayWritePos      = 0;
    fPlayLastLpib      = 0;
    fPlayBufferedBytes = 0;
    fPlayXrunCount     = 0;
    fPlayTimestampMach = 0;
    fCapReadPos        = 0;
    fCapLastLpib       = 0;
    fCapBufferedBytes  = 0;
    fCapXrunCount      = 0;
    fCapTimestampMach  = 0;
    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);
    IOLockUnlock(fRingLock);
    return kIOReturnSuccess;
}
