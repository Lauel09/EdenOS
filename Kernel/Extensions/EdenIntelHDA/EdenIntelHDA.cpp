/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenIntelHDA.cpp -- Clean-room Intel HD Audio PCIe driver for EdenOS
 * (arm64 and x86_64 QEMU `-device intel-hda -device hda-duplex`).
 *
 * Subclasses IOAudioDevice + IOAudioEngine from IOAudioFamily.kext.
 * Features:
 *   - PCIe BAR0 MMIO mapping + bus mastering
 *   - CORB/RIRB codec command transport (with Immediate Command fallback)
 *   - Automatic AFG / DAC / ADC / Pin Complex discovery & D0 power-on
 *   - Physically contiguous BDL DMA ring buffers for playback (OSS 0) &
 *     capture (ISS 0) with interrupt-driven & LPIB-tracked progression
 *   - os_log + IOLog diagnostics
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <libkern/OSByteOrder.h>
#include <os/log.h>

#include "IOAudioDevice.h"
#include "IOAudioEngine.h"
#include "EdenIntelHDA_regs.h"

#define HDA_BDL_ENTRIES      16U
#define HDA_PERIOD_BYTES     4096U
#define HDA_RING_BYTES       (HDA_BDL_ENTRIES * HDA_PERIOD_BYTES) /* 64 KiB */
#define HDA_CORB_ENTRIES     256U
#define HDA_RIRB_ENTRIES     256U
#define HDA_PLAY_STREAM_TAG  1U
#define HDA_CAP_STREAM_TAG   2U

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
    virtual IOReturn getHardwareInfo(eden_audio_info_t *outInfo) override;
    virtual IOReturn getHardwareStatus(eden_audio_status_t *outStatus) override;
    virtual IOReturn writePlaybackPCM(const void *data, size_t bytes, size_t *bytesWritten) override;
    virtual IOReturn readCapturePCM(void *data, size_t bytes, size_t *bytesRead) override;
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
    IOSimpleLock             *fHwLock;

    uint16_t                  fVendorId;
    uint16_t                  fDeviceId;
    uint8_t                   fNumIss;
    uint8_t                   fNumOss;
    uint8_t                   fPlaySdIdx;
    uint8_t                   fCapSdIdx;

    /* CORB / RIRB */
    IOBufferMemoryDescriptor *fCorbMem;
    IOBufferMemoryDescriptor *fRirbMem;
    volatile uint32_t        *fCorb;
    volatile uint64_t        *fRirb;
    uint16_t                  fCorbWp;
    uint16_t                  fRirbRp;
    bool                      fUseCorb;

    /* Codec topology */
    uint8_t                   fCodecAddr;
    uint32_t                  fCodecVendorId;
    uint8_t                   fAfgNid;
    uint8_t                   fDacNid;
    uint8_t                   fAdcNid;
    uint8_t                   fOutPinNid;
    uint8_t                   fInPinNid;

    /* Playback DMA ring */
    IOBufferMemoryDescriptor *fPlayRingMem;
    IOBufferMemoryDescriptor *fPlayBdlMem;
    uint8_t                  *fPlayRing;
    hda_bdl_entry_t          *fPlayBdl;
    uint32_t                  fPlayWritePos;
    uint32_t                  fPlayLastLpib;
    uint64_t                  fPlayTotalBytes;
    uint64_t                  fPlayWrittenBytes;
    uint64_t                  fPlayIrqCount;
    bool                      fPlayRunning;

    /* Capture DMA ring */
    IOBufferMemoryDescriptor *fCapRingMem;
    IOBufferMemoryDescriptor *fCapBdlMem;
    uint8_t                  *fCapRing;
    hda_bdl_entry_t          *fCapBdl;
    uint32_t                  fCapReadPos;
    uint32_t                  fCapLastLpib;
    uint64_t                  fCapTotalBytes;
    uint64_t                  fCapIrqCount;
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

    IOMemoryMap              *mapBar0(IOPCIDevice *pci);
    IOBufferMemoryDescriptor *allocDma(size_t bytes);
    bool                      resetController(void);
    bool                      setupCorbRirb(void);
    bool                      sendVerb(uint32_t verb, uint32_t *respOut);
    bool                      probeAndConfigCodec(void);
    bool                      allocStreams(void);
    void                      programStream(uint8_t sdIdx, uint8_t tag,
                                            IOBufferMemoryDescriptor *bdlMem, uint16_t fmt);
    void                      updateLpibLocked(void);

    static void interruptOccurred(OSObject *owner, IOInterruptEventSource *sender, int count);
    void        handleInterrupt(void);

public:
    virtual bool init(OSDictionary *properties = NULL) override;
    virtual void free(void) override;
    virtual bool initHardware(IOService *provider) override;
    virtual void stop(IOService *provider) override;

    IOReturn startStreams(uint32_t dirs);
    IOReturn stopStreams(uint32_t dirs);
    IOReturn setFormat(uint32_t rate, uint32_t channels, uint32_t bits);
    IOReturn fillInfo(eden_audio_info_t *out);
    IOReturn fillStatus(eden_audio_status_t *out);
    IOReturn writePlayback(const void *data, size_t bytes, size_t *written);
    IOReturn readCapture(void *data, size_t bytes, size_t *got);
    IOReturn resetStreams(void);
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
    setFormatParams(48000, 2, 16, HDA_RING_BYTES, HDA_PERIOD_BYTES,
                    EDEN_AUDIO_CAP_PLAYBACK | EDEN_AUDIO_CAP_CAPTURE);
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
    IOReturn kr = IOAudioEngine::performFormatChange(sampleRate, channels, bitsPerSample);
    if (kr != kIOReturnSuccess)
        return kr;
    return fHdaDev ? fHdaDev->setFormat(sampleRate, channels, bitsPerSample) : kIOReturnNotReady;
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

    fPci              = NULL;
    fBar0Map          = NULL;
    fMmio             = NULL;
    fIrqSource        = NULL;
    fHwLock           = IOSimpleLockAlloc();
    fVendorId         = 0;
    fDeviceId         = 0;
    fNumIss           = 0;
    fNumOss           = 0;
    fPlaySdIdx        = 0;
    fCapSdIdx         = 0;
    fCorbMem          = NULL;
    fRirbMem          = NULL;
    fCorb             = NULL;
    fRirb             = NULL;
    fCorbWp           = 0;
    fRirbRp           = 0;
    fUseCorb          = false;
    fCodecAddr        = 0;
    fCodecVendorId    = 0;
    fAfgNid           = 1;
    fDacNid           = 0;
    fAdcNid           = 0;
    fOutPinNid        = 0;
    fInPinNid         = 0;
    fPlayRingMem      = NULL;
    fPlayBdlMem       = NULL;
    fPlayRing         = NULL;
    fPlayBdl          = NULL;
    fPlayWritePos     = 0;
    fPlayLastLpib     = 0;
    fPlayTotalBytes   = 0;
    fPlayWrittenBytes = 0;
    fPlayIrqCount     = 0;
    fPlayRunning      = false;
    fCapRingMem       = NULL;
    fCapBdlMem        = NULL;
    fCapRing          = NULL;
    fCapBdl           = NULL;
    fCapReadPos       = 0;
    fCapLastLpib      = 0;
    fCapTotalBytes    = 0;
    fCapIrqCount      = 0;
    fCapRunning       = false;
    fSampleRate       = 48000;
    fChannels         = 2;
    fBitsPerSample    = 16;

    return (fHwLock != NULL);
}

void EdenIntelHDADevice::free(void)
{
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
    if (fHwLock)      { IOSimpleLockFree(fHwLock); fHwLock    = NULL; }
    IOAudioDevice::free();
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
    /* Stop any running CORB/RIRB first */
    wr8(HDA_REG_CORBCTL, 0);
    wr8(HDA_REG_RIRBCTL, 0);

    /* Assert controller reset (CRST = 0) */
    wr32(HDA_REG_GCTL, rd32(HDA_REG_GCTL) & ~HDA_GCTL_CRST);
    for (int i = 0; i < 1000; i++) {
        if ((rd32(HDA_REG_GCTL) & HDA_GCTL_CRST) == 0)
            break;
        IODelay(100);
    }

    /* Deassert reset (CRST = 1) */
    wr32(HDA_REG_GCTL, HDA_GCTL_CRST);
    bool awake = false;
    for (int i = 0; i < 1000; i++) {
        if (rd32(HDA_REG_GCTL) & HDA_GCTL_CRST) {
            awake = true;
            break;
        }
        IODelay(100);
    }
    if (!awake) {
        IOLog("EdenIntelHDA: controller failed to leave reset\n");
        return false;
    }

    /* Wait up to 20ms for codec enumeration in STATESTS */
    for (int i = 0; i < 200; i++) {
        if (rd16(HDA_REG_STATESTS) != 0)
            break;
        IODelay(100);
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

    /* Stop CORB/RIRB */
    wr8(HDA_REG_CORBCTL, 0);
    wr8(HDA_REG_RIRBCTL, 0);
    IODelay(100);

    /* Configure CORB: 256 entries (size code 0x02) */
    wr8(HDA_REG_CORBSIZE, 0x02);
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
    fCorbWp = 0;

    /* Configure RIRB: 256 entries (size code 0x02) */
    wr8(HDA_REG_RIRBSIZE, 0x02);
    wr32(HDA_REG_RIRBLBASE, (uint32_t)(rirbPhys & 0xFFFFFFFFULL));
    wr32(HDA_REG_RIRBUBASE, (uint32_t)(rirbPhys >> 32));
    wr16(HDA_REG_RIRBWP, HDA_RIRBWP_RST);
    wr16(HDA_REG_RINTCNT, 1);
    fRirbRp = 0;

    /* Start CORB and RIRB DMA */
    wr8(HDA_REG_CORBCTL, HDA_CORBCTL_RUN);
    wr8(HDA_REG_RIRBCTL, HDA_RIRBCTL_DMAEN | HDA_RIRBCTL_INTCTL);
    IODelay(100);

    fUseCorb = true;
    return true;
}

bool EdenIntelHDADevice::sendVerb(uint32_t verb, uint32_t *respOut)
{
    if (fUseCorb) {
        uint16_t nextWp = (uint16_t)((fCorbWp + 1U) % HDA_CORB_ENTRIES);
        fCorb[nextWp] = OSSwapHostToLittleInt32(verb);
        OSSynchronizeIO();
        fCorbWp = nextWp;
        wr16(HDA_REG_CORBWP, fCorbWp);

        for (int i = 0; i < 2000; i++) {
            uint16_t rirbWp = rd16(HDA_REG_RIRBWP) & 0xFFU;
            if (rirbWp != fRirbRp) {
                fRirbRp = (uint16_t)((fRirbRp + 1U) % HDA_RIRB_ENTRIES);
                uint64_t entry = OSSwapLittleToHostInt64(fRirb[fRirbRp]);
                wr8(HDA_REG_RIRBSTS, HDA_RIRBSTS_RINTFL);
                if (respOut)
                    *respOut = (uint32_t)(entry & 0xFFFFFFFFULL);
                return true;
            }
            IODelay(20);
        }
    }

    /* Fallback: Immediate Command Interface */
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

bool EdenIntelHDADevice::probeAndConfigCodec(void)
{
    uint16_t ssts = rd16(HDA_REG_STATESTS);
    fCodecAddr = 0;
    for (uint8_t c = 0; c < 15; c++) {
        if (ssts & (1U << c)) {
            fCodecAddr = c;
            break;
        }
    }

    uint32_t vid = 0;
    if (!sendVerb(hda_make_verb(fCodecAddr, 0, HDA_VERB_GET_PARAM, HDA_PARAM_VENDOR_ID), &vid)) {
        IOLog("EdenIntelHDA: codec %u did not respond to VENDOR_ID\n", fCodecAddr);
        return false;
    }
    fCodecVendorId = vid;

    /* Discover root function groups */
    uint32_t rootNodes = 0;
    sendVerb(hda_make_verb(fCodecAddr, 0, HDA_VERB_GET_PARAM, HDA_PARAM_SUB_NODE_COUNT), &rootNodes);
    uint8_t fgStart = (uint8_t)((rootNodes >> 16) & 0xFFU);
    uint8_t fgCount = (uint8_t)(rootNodes & 0xFFU);
    fAfgNid = (fgCount > 0) ? fgStart : 1;

    for (uint8_t i = 0; i < fgCount; i++) {
        uint8_t nid = (uint8_t)(fgStart + i);
        uint32_t fgt = 0;
        if (sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_GET_PARAM, HDA_PARAM_FUNC_GROUP_TYPE), &fgt)) {
            if ((fgt & 0xFFU) == 0x01U) { /* Audio Function Group */
                fAfgNid = nid;
                break;
            }
        }
    }

    /* Power AFG to D0 */
    sendVerb(hda_make_verb(fCodecAddr, fAfgNid, HDA_VERB_SET_POWER_STATE, 0x00), NULL);

    /* Walk AFG widgets */
    uint32_t afgNodes = 0;
    sendVerb(hda_make_verb(fCodecAddr, fAfgNid, HDA_VERB_GET_PARAM, HDA_PARAM_SUB_NODE_COUNT), &afgNodes);
    uint8_t wStart = (uint8_t)((afgNodes >> 16) & 0xFFU);
    uint8_t wCount = (uint8_t)(afgNodes & 0xFFU);

    for (uint8_t i = 0; i < wCount; i++) {
        uint8_t nid = (uint8_t)(wStart + i);
        uint32_t wcap = 0;
        if (!sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_GET_PARAM, HDA_PARAM_AUDIO_WIDGET_CAP), &wcap))
            continue;
        uint8_t wtype = (uint8_t)((wcap >> 20) & 0x0FU);
        sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_SET_POWER_STATE, 0x00), NULL);

        if (wtype == HDA_WIDGET_AUDIO_OUT && fDacNid == 0) {
            fDacNid = nid;
        } else if (wtype == HDA_WIDGET_AUDIO_IN && fAdcNid == 0) {
            fAdcNid = nid;
        } else if (wtype == HDA_WIDGET_PIN_COMPLEX) {
            uint32_t cfg = 0;
            sendVerb(hda_make_verb(fCodecAddr, nid, HDA_VERB_GET_CONFIG_DEFAULT, 0), &cfg);
            uint8_t defDev = (uint8_t)((cfg >> 20) & 0x0FU);
            /* Line-out (0), Speaker (1), HP-out (2) */
            if (defDev <= 2 && fOutPinNid == 0) {
                fOutPinNid = nid;
            } else if ((defDev == 8 || defDev == 10) && fInPinNid == 0) {
                /* Line-in (8), Mic-in (10) */
                fInPinNid = nid;
            }
        }
    }

    uint16_t fmt = hda_encode_format(fSampleRate, fChannels, fBitsPerSample);

    /* Configure DAC + Output Pin */
    if (fDacNid != 0) {
        sendVerb(hda_make_verb(fCodecAddr, fDacNid, HDA_VERB_SET_CHANNEL_STREAMID,
                               (HDA_PLAY_STREAM_TAG << 4) | 0x0U), NULL);
        sendVerb(hda_make_verb(fCodecAddr, fDacNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);
        /* Unmute output amp, L+R, gain 0x7F */
        sendVerb(hda_make_verb(fCodecAddr, fDacNid, HDA_VERB_SET_AMP_GAIN_MUTE, 0xB07FU), NULL);
    }
    if (fOutPinNid != 0) {
        sendVerb(hda_make_verb(fCodecAddr, fOutPinNid, HDA_VERB_SET_PIN_WIDGET_CTRL,
                               HDA_PIN_OUT_EN | HDA_PIN_HP_EN), NULL);
        sendVerb(hda_make_verb(fCodecAddr, fOutPinNid, HDA_VERB_SET_AMP_GAIN_MUTE, 0xB07FU), NULL);
        sendVerb(hda_make_verb(fCodecAddr, fOutPinNid, HDA_VERB_SET_EAPD_BTLENABLE, 0x02U), NULL);
    }

    /* Configure ADC + Input Pin */
    if (fAdcNid != 0) {
        sendVerb(hda_make_verb(fCodecAddr, fAdcNid, HDA_VERB_SET_CHANNEL_STREAMID,
                               (HDA_CAP_STREAM_TAG << 4) | 0x0U), NULL);
        sendVerb(hda_make_verb(fCodecAddr, fAdcNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);
        sendVerb(hda_make_verb(fCodecAddr, fAdcNid, HDA_VERB_SET_AMP_GAIN_MUTE, 0x707FU), NULL);
    }
    if (fInPinNid != 0) {
        sendVerb(hda_make_verb(fCodecAddr, fInPinNid, HDA_VERB_SET_PIN_WIDGET_CTRL,
                               HDA_PIN_IN_EN), NULL);
    }

    os_log(hdaLog(), "HDA codec cad=%u vid=0x%08x AFG=%u DAC=%u OutPin=%u ADC=%u InPin=%u",
           fCodecAddr, fCodecVendorId, fAfgNid, fDacNid, fOutPinNid, fAdcNid, fInPinNid);
    IOLog("EdenIntelHDA: codec cad=%u vid=0x%08x AFG=%u DAC=%u OutPin=%u ADC=%u InPin=%u\n",
          fCodecAddr, fCodecVendorId, fAfgNid, fDacNid, fOutPinNid, fAdcNid, fInPinNid);
    return true;
}

bool EdenIntelHDADevice::allocStreams(void)
{
    fPlayRingMem = allocDma(HDA_RING_BYTES);
    fPlayBdlMem  = allocDma(4096);
    fCapRingMem  = allocDma(HDA_RING_BYTES);
    fCapBdlMem   = allocDma(4096);
    if (!fPlayRingMem || !fPlayBdlMem || !fCapRingMem || !fCapBdlMem)
        return false;

    fPlayRing = (uint8_t *)fPlayRingMem->getBytesNoCopy();
    fPlayBdl  = (hda_bdl_entry_t *)fPlayBdlMem->getBytesNoCopy();
    fCapRing  = (uint8_t *)fCapRingMem->getBytesNoCopy();
    fCapBdl   = (hda_bdl_entry_t *)fCapBdlMem->getBytesNoCopy();

    IOPhysicalAddress playBase = fPlayRingMem->getPhysicalAddress();
    IOPhysicalAddress capBase  = fCapRingMem->getPhysicalAddress();

    for (uint32_t i = 0; i < HDA_BDL_ENTRIES; i++) {
        fPlayBdl[i].addr   = OSSwapHostToLittleInt64((uint64_t)playBase + (uint64_t)i * HDA_PERIOD_BYTES);
        fPlayBdl[i].length = OSSwapHostToLittleInt32(HDA_PERIOD_BYTES);
        fPlayBdl[i].ioc    = OSSwapHostToLittleInt32(1U);

        fCapBdl[i].addr    = OSSwapHostToLittleInt64((uint64_t)capBase + (uint64_t)i * HDA_PERIOD_BYTES);
        fCapBdl[i].length  = OSSwapHostToLittleInt32(HDA_PERIOD_BYTES);
        fCapBdl[i].ioc     = OSSwapHostToLittleInt32(1U);
    }
    OSSynchronizeIO();
    return true;
}

void EdenIntelHDADevice::programStream(uint8_t sdIdx, uint8_t tag,
                                       IOBufferMemoryDescriptor *bdlMem, uint16_t fmt)
{
    uint32_t base = HDA_SD_BASE(sdIdx);

    /* Halt & reset stream */
    wr32(base + HDA_SD_CTL, 0);
    for (int i = 0; i < 200; i++) {
        if ((rd32(base + HDA_SD_CTL) & HDA_SD_CTL_RUN) == 0) break;
        IODelay(50);
    }

    wr32(base + HDA_SD_CTL, HDA_SD_CTL_SRST);
    for (int i = 0; i < 200; i++) {
        if (rd32(base + HDA_SD_CTL) & HDA_SD_CTL_SRST) break;
        IODelay(50);
    }
    wr32(base + HDA_SD_CTL, 0);
    for (int i = 0; i < 200; i++) {
        if ((rd32(base + HDA_SD_CTL) & HDA_SD_CTL_SRST) == 0) break;
        IODelay(50);
    }

    /* Clear status bits */
    wr8(base + HDA_SD_STS, HDA_SD_STS_CLEAR);

    /* Program CBL, LVI, FMT, BDL */
    IOPhysicalAddress bdlPhys = bdlMem->getPhysicalAddress();
    wr32(base + HDA_SD_CBL, HDA_RING_BYTES);
    wr16(base + HDA_SD_LVI, (uint16_t)(HDA_BDL_ENTRIES - 1U));
    wr16(base + HDA_SD_FMT, fmt);
    wr32(base + HDA_SD_BDPL, (uint32_t)(bdlPhys & 0xFFFFFFFFULL));
    wr32(base + HDA_SD_BDPU, (uint32_t)(bdlPhys >> 32));

    /* Set stream tag + IOCE + RUN */
    uint32_t ctl = ((uint32_t)tag << HDA_SD_CTL_STRM_SHIFT) |
                   HDA_SD_CTL_IOCE | HDA_SD_CTL_FEIE | HDA_SD_CTL_DEIE | HDA_SD_CTL_RUN;
    wr32(base + HDA_SD_CTL, ctl);
}

void EdenIntelHDADevice::updateLpibLocked(void)
{
    if (!fMmio)
        return;

    if (fPlayRunning) {
        uint32_t lpib = rd32(HDA_SD_BASE(fPlaySdIdx) + HDA_SD_LPIB);
        if (lpib < HDA_RING_BYTES) {
            uint32_t delta = (lpib >= fPlayLastLpib)
                ? (lpib - fPlayLastLpib)
                : ((HDA_RING_BYTES - fPlayLastLpib) + lpib);
            fPlayTotalBytes += delta;
            fPlayLastLpib = lpib;
        }
    }
    if (fCapRunning && fNumIss > 0) {
        uint32_t lpib = rd32(HDA_SD_BASE(fCapSdIdx) + HDA_SD_LPIB);
        if (lpib < HDA_RING_BYTES) {
            uint32_t delta = (lpib >= fCapLastLpib)
                ? (lpib - fCapLastLpib)
                : ((HDA_RING_BYTES - fCapLastLpib) + lpib);
            fCapTotalBytes += delta;
            fCapLastLpib = lpib;
        }
    }
}

void EdenIntelHDADevice::interruptOccurred(OSObject *owner, IOInterruptEventSource *sender, int count)
{
    (void)sender; (void)count;
    EdenIntelHDADevice *self = OSDynamicCast(EdenIntelHDADevice, owner);
    if (self)
        self->handleInterrupt();
}

void EdenIntelHDADevice::handleInterrupt(void)
{
    if (!fMmio)
        return;

    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    uint32_t intsts = rd32(HDA_REG_INTSTS);

    if (intsts & (1U << fPlaySdIdx)) {
        uint32_t base = HDA_SD_BASE(fPlaySdIdx);
        uint8_t sts = rd8(base + HDA_SD_STS);
        if (sts & HDA_SD_STS_CLEAR) {
            wr8(base + HDA_SD_STS, sts & HDA_SD_STS_CLEAR);
            if (sts & HDA_SD_STS_BCIS)
                fPlayIrqCount++;
        }
    }
    if (fNumIss > 0 && (intsts & (1U << fCapSdIdx))) {
        uint32_t base = HDA_SD_BASE(fCapSdIdx);
        uint8_t sts = rd8(base + HDA_SD_STS);
        if (sts & HDA_SD_STS_CLEAR) {
            wr8(base + HDA_SD_STS, sts & HDA_SD_STS_CLEAR);
            if (sts & HDA_SD_STS_BCIS)
                fCapIrqCount++;
        }
    }
    if (intsts & (1U << 30)) {
        uint8_t rsts = rd8(HDA_REG_RIRBSTS);
        if (rsts & HDA_RIRBSTS_RINTFL)
            wr8(HDA_REG_RIRBSTS, HDA_RIRBSTS_RINTFL);
    }

    updateLpibLocked();
    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);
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

    fIrqSource = IOInterruptEventSource::interruptEventSource(
        this, &EdenIntelHDADevice::interruptOccurred, fPci, 0);
    if (fIrqSource && fWorkLoop) {
        if (fWorkLoop->addEventSource(fIrqSource) == kIOReturnSuccess) {
            fIrqSource->enable();
        }
    }

    /* Enable Global + Controller + Playback/Capture stream interrupts */
    uint32_t intMask = HDA_INTCTL_GIE | HDA_INTCTL_CIE | (1U << fPlaySdIdx);
    if (fNumIss > 0)
        intMask |= (1U << fCapSdIdx);
    wr32(HDA_REG_INTCTL, intMask);

    EdenIntelHDAEngine *engine = new EdenIntelHDAEngine;
    if (!engine || !engine->initWithDevice(this)) {
        if (engine) engine->release();
        return false;
    }

    IOReturn kr = activateAudioEngine(engine);
    engine->release();
    if (kr != kIOReturnSuccess) {
        IOLog("EdenIntelHDA: activateAudioEngine failed (0x%x)\n", kr);
        return false;
    }

    os_log(hdaLog(), "EdenIntelHDA ready: pci=%04x:%04x codec=0x%08x playSD=%u capSD=%u",
           fVendorId, fDeviceId, fCodecVendorId, fPlaySdIdx, fCapSdIdx);
    IOLog("EdenIntelHDA: ready pci=%04x:%04x codec=0x%08x playSD=%u capSD=%u ring=%uB\n",
          fVendorId, fDeviceId, fCodecVendorId, fPlaySdIdx, fCapSdIdx, HDA_RING_BYTES);
    return true;
}

void EdenIntelHDADevice::stop(IOService *provider)
{
    stopStreams(EDEN_AUDIO_DIR_PLAYBACK | EDEN_AUDIO_DIR_CAPTURE);
    if (fMmio) {
        wr32(HDA_REG_INTCTL, 0);
        wr8(HDA_REG_CORBCTL, 0);
        wr8(HDA_REG_RIRBCTL, 0);
    }
    if (fIrqSource)
        fIrqSource->disable();
    IOAudioDevice::stop(provider);
}

IOReturn EdenIntelHDADevice::startStreams(uint32_t dirs)
{
    uint16_t fmt = hda_encode_format(fSampleRate, fChannels, fBitsPerSample);

    if ((dirs & EDEN_AUDIO_DIR_PLAYBACK) && !fPlayRunning) {
        if (fDacNid != 0)
            sendVerb(hda_make_verb(fCodecAddr, fDacNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);
        IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
        fPlayLastLpib = 0;
        programStream(fPlaySdIdx, HDA_PLAY_STREAM_TAG, fPlayBdlMem, fmt);
        fPlayRunning = true;
        IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);
        os_log(hdaLog(), "EdenIntelHDA: playback DMA started (SD%u fmt=0x%04x)", fPlaySdIdx, fmt);
    }

    if ((dirs & EDEN_AUDIO_DIR_CAPTURE) && fNumIss > 0 && !fCapRunning) {
        if (fAdcNid != 0)
            sendVerb(hda_make_verb(fCodecAddr, fAdcNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);
        IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
        fCapLastLpib = 0;
        programStream(fCapSdIdx, HDA_CAP_STREAM_TAG, fCapBdlMem, fmt);
        fCapRunning = true;
        IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);
        os_log(hdaLog(), "EdenIntelHDA: capture DMA started (SD%u fmt=0x%04x)", fCapSdIdx, fmt);
    }

    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::stopStreams(uint32_t dirs)
{
    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    updateLpibLocked();

    if ((dirs & EDEN_AUDIO_DIR_PLAYBACK) && fPlayRunning) {
        uint32_t base = HDA_SD_BASE(fPlaySdIdx);
        wr32(base + HDA_SD_CTL, rd32(base + HDA_SD_CTL) & ~HDA_SD_CTL_RUN);
        wr8(base + HDA_SD_STS, HDA_SD_STS_CLEAR);
        fPlayRunning = false;
    }
    if ((dirs & EDEN_AUDIO_DIR_CAPTURE) && fCapRunning) {
        uint32_t base = HDA_SD_BASE(fCapSdIdx);
        wr32(base + HDA_SD_CTL, rd32(base + HDA_SD_CTL) & ~HDA_SD_CTL_RUN);
        wr8(base + HDA_SD_STS, HDA_SD_STS_CLEAR);
        fCapRunning = false;
    }

    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);
    os_log(hdaLog(), "EdenIntelHDA: streams stopped (dirs=0x%x playTotal=%llu irqs=%llu)",
           dirs, (unsigned long long)fPlayTotalBytes, (unsigned long long)fPlayIrqCount);
    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::setFormat(uint32_t rate, uint32_t channels, uint32_t bits)
{
    fSampleRate    = rate;
    fChannels      = channels;
    fBitsPerSample = bits;
    uint16_t fmt = hda_encode_format(rate, channels, bits);
    if (fDacNid != 0)
        sendVerb(hda_make_verb(fCodecAddr, fDacNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);
    if (fAdcNid != 0)
        sendVerb(hda_make_verb(fCodecAddr, fAdcNid, HDA_VERB_SET_STREAM_FORMAT, fmt), NULL);
    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::fillInfo(eden_audio_info_t *out)
{
    if (!out)
        return kIOReturnBadArgument;
    out->pci_vendor_id   = fVendorId;
    out->pci_device_id   = fDeviceId;
    out->codec_vendor_id = fCodecVendorId;
    out->active_dirs     = (fPlayRunning ? EDEN_AUDIO_DIR_PLAYBACK : 0U) |
                           (fCapRunning  ? EDEN_AUDIO_DIR_CAPTURE  : 0U);
    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::fillStatus(eden_audio_status_t *out)
{
    if (!out)
        return kIOReturnBadArgument;

    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    updateLpibLocked();
    out->play_lpib          = fPlayLastLpib;
    out->play_write_pos     = fPlayWritePos;
    out->play_total_bytes   = fPlayTotalBytes;
    out->play_written_bytes = fPlayWrittenBytes;
    out->play_irq_count     = fPlayIrqCount;
    out->cap_lpib           = fCapLastLpib;
    out->cap_read_pos       = fCapReadPos;
    out->cap_total_bytes    = fCapTotalBytes;
    out->cap_irq_count      = fCapIrqCount;
    out->running_dirs       = (fPlayRunning ? EDEN_AUDIO_DIR_PLAYBACK : 0U) |
                              (fCapRunning  ? EDEN_AUDIO_DIR_CAPTURE  : 0U);
    out->reserved           = 0;
    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);
    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::writePlayback(const void *data, size_t bytes, size_t *written)
{
    if (!fPlayRing || !data)
        return kIOReturnBadArgument;

    const uint8_t *src = (const uint8_t *)data;
    size_t rem = bytes;
    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    while (rem > 0) {
        uint32_t space = HDA_RING_BYTES - fPlayWritePos;
        size_t chunk = (rem < (size_t)space) ? rem : (size_t)space;
        bcopy(src, fPlayRing + fPlayWritePos, chunk);
        fPlayWritePos = (fPlayWritePos + (uint32_t)chunk) % HDA_RING_BYTES;
        fPlayWrittenBytes += chunk;
        src += chunk;
        rem -= chunk;
    }
    OSSynchronizeIO();
    updateLpibLocked();
    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);

    if (written)
        *written = bytes;
    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::readCapture(void *data, size_t bytes, size_t *got)
{
    if (!fCapRing || !data)
        return kIOReturnBadArgument;

    uint8_t *dst = (uint8_t *)data;
    size_t rem = bytes;
    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    updateLpibLocked();
    while (rem > 0) {
        uint32_t avail = HDA_RING_BYTES - fCapReadPos;
        size_t chunk = (rem < (size_t)avail) ? rem : (size_t)avail;
        bcopy(fCapRing + fCapReadPos, dst, chunk);
        fCapReadPos = (fCapReadPos + (uint32_t)chunk) % HDA_RING_BYTES;
        dst += chunk;
        rem -= chunk;
    }
    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);

    if (got)
        *got = bytes;
    return kIOReturnSuccess;
}

IOReturn EdenIntelHDADevice::resetStreams(void)
{
    stopStreams(EDEN_AUDIO_DIR_PLAYBACK | EDEN_AUDIO_DIR_CAPTURE);
    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fHwLock);
    if (fPlayRing) bzero(fPlayRing, HDA_RING_BYTES);
    if (fCapRing)  bzero(fCapRing, HDA_RING_BYTES);
    fPlayWritePos = 0;
    fPlayLastLpib = 0;
    fCapReadPos   = 0;
    fCapLastLpib  = 0;
    IOSimpleLockUnlockEnableInterrupt(fHwLock, istate);
    return kIOReturnSuccess;
}
