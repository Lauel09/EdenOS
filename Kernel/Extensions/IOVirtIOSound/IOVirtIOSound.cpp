/* SPDX-License-Identifier: MPL-2.0 */
/*
 * IOVirtIOSound.cpp -- Clean-room VirtIO 1.2 §5.14 (virtio-snd) PCI audio
 * driver for EdenOS (arm64 + amd64) over IOVirtIOFamily + IOAudioFamily.
 *
 * Features:
 *   - Modern VirtIO 1.0/1.2 PCI transport (vendor 0x1AF4, device 0x1059)
 *   - 4 virtqueues: controlq (0), eventq (1), txq (2), rxq (3)
 *   - PCM_INFO stream discovery (playback + capture), SET_PARAMS, PREPARE,
 *     START, STOP, RELEASE
 *   - 256-frame periods (5.33 ms @ 48 kHz) over 64 KiB page-aligned DMA rings
 *   - Zero-copy user-mappable DMA rings, kqueue period wakeups, and
 *     ISR-captured mach_absolute_time() timestamps
 *   - 16-bit, 24-bit, and 32-bit IEEE float PCM format support
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <libkern/OSByteOrder.h>
#include <os/log.h>

extern "C" {
#include <kern/clock.h>
}

#include "IOAudioDevice.h"
#include "IOAudioEngine.h"
#include "IOVirtIOTransport.h"
#include "IOVirtIOSound_proto.h"

#define VSND_RING_ALLOC_BYTES  65536U  /* 64 KiB (4x 16 KiB ARM64 pages, 16x 4 KiB amd64 pages) */
#define VSND_PERIOD_FRAMES     256U    /* 5.33 ms @ 48 kHz */
#define VSND_NUM_PERIODS       16U
#define VSND_MAX_INFLIGHT      4U      /* Keep 4 period buffers queued in txq/rxq */
#define VSND_EVENT_SLOTS       4U
#define VSND_MAX_STREAMS       8U

static os_log_t gVsndLog = NULL;

static os_log_t vsndLog(void)
{
    if (!gVsndLog) {
        gVsndLog = os_log_create("com.edenos.audio", "IOVirtIOSound");
    }
    return gVsndLog ? gVsndLog : OS_LOG_DEFAULT;
}

static uint8_t encodeVirtioRate(uint32_t hz)
{
    switch (hz) {
        case 8000:   return VIRTIO_SND_PCM_RATE_8000;
        case 11025:  return VIRTIO_SND_PCM_RATE_11025;
        case 16000:  return VIRTIO_SND_PCM_RATE_16000;
        case 22050:  return VIRTIO_SND_PCM_RATE_22050;
        case 32000:  return VIRTIO_SND_PCM_RATE_32000;
        case 44100:  return VIRTIO_SND_PCM_RATE_44100;
        case 48000:  return VIRTIO_SND_PCM_RATE_48000;
        case 88200:  return VIRTIO_SND_PCM_RATE_88200;
        case 96000:  return VIRTIO_SND_PCM_RATE_96000;
        case 176400: return VIRTIO_SND_PCM_RATE_176400;
        case 192000: return VIRTIO_SND_PCM_RATE_192000;
        default:     return VIRTIO_SND_PCM_RATE_48000;
    }
}

static uint8_t encodeVirtioFormat(uint32_t bits, uint32_t sampleFmt, uint64_t supportedMask)
{
    if (sampleFmt == EDEN_AUDIO_FMT_FLOAT32 && bits == 32) {
        if (supportedMask & (1ULL << VIRTIO_SND_PCM_FMT_FLOAT))
            return VIRTIO_SND_PCM_FMT_FLOAT;
    }
    if (bits == 32 && sampleFmt == EDEN_AUDIO_FMT_PCM_INT) {
        if (supportedMask & (1ULL << VIRTIO_SND_PCM_FMT_S32))
            return VIRTIO_SND_PCM_FMT_S32;
    }
    if (bits == 24) {
        if (supportedMask & (1ULL << VIRTIO_SND_PCM_FMT_S24))
            return VIRTIO_SND_PCM_FMT_S24;
        if (supportedMask & (1ULL << VIRTIO_SND_PCM_FMT_S24_3))
            return VIRTIO_SND_PCM_FMT_S24_3;
    }
    return VIRTIO_SND_PCM_FMT_S16;
}

static uint32_t bytesPerSampleForFormat(uint8_t vfmt)
{
    switch (vfmt) {
        case VIRTIO_SND_PCM_FMT_S24_3:   return 3U;
        case VIRTIO_SND_PCM_FMT_S24:
        case VIRTIO_SND_PCM_FMT_S32:
        case VIRTIO_SND_PCM_FMT_FLOAT:   return 4U;
        default:                         return 2U;
    }
}

class IOVirtIOSoundDevice;

/* ========================================================================
 * IOVirtIOSoundEngine : IOAudioEngine
 * ======================================================================== */

class IOVirtIOSoundEngine : public IOAudioEngine {
    OSDeclareDefaultStructors(IOVirtIOSoundEngine);

private:
    IOVirtIOSoundDevice *fDev;

public:
    bool initWithDevice(IOVirtIOSoundDevice *dev);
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
    virtual IOReturn resetEngine(void) override;
    virtual IOMemoryDescriptor *getRingMemoryDescriptor(uint32_t dir, uint32_t *outRingBytes,
                                                        uint32_t *outPeriodBytes) override;
    virtual IOReturn commitRingIO(uint32_t dir, uint32_t bytes, eden_audio_commit_t *outCommit) override;
};

/* ========================================================================
 * IOVirtIOSoundDevice : IOAudioDevice
 * ======================================================================== */

struct VirtSndMetaPage {
    struct virtio_snd_pcm_xfer   txXfer[VSND_NUM_PERIODS];
    struct virtio_snd_pcm_status txStatus[VSND_NUM_PERIODS];
    struct virtio_snd_pcm_xfer   rxXfer[VSND_NUM_PERIODS];
    struct virtio_snd_pcm_status rxStatus[VSND_NUM_PERIODS];
    struct virtio_snd_event      events[VSND_EVENT_SLOTS];
};

class IOVirtIOSoundDevice : public IOAudioDevice {
    OSDeclareDefaultStructors(IOVirtIOSoundDevice);

private:
    IOPCIDevice              *fPci;
    IOVirtIOTransport         fTransport;
    IOInterruptEventSource   *fIrqSource;
    IOTimerEventSource       *fPollTimer;
    bool                      fPollingMode;
    IOLock                   *fCtrlLock;
    IOSimpleLock             *fIoLock;
    IOVirtIOSoundEngine      *fEngine;

    VirtQueue                 fControlQ;
    VirtQueue                 fEventQ;
    VirtQueue                 fTxQ;
    VirtQueue                 fRxQ;
    bool                      fQueuesReady;

    uint16_t                  fVendorId;
    uint16_t                  fDeviceId;
    uint32_t                  fNumStreams;
    int                       fPlayStreamId;
    int                       fCapStreamId;
    uint64_t                  fPlayFormatsMask;
    uint64_t                  fPlayRatesMask;
    uint64_t                  fCapFormatsMask;
    uint64_t                  fCapRatesMask;
    uint8_t                   fPlayChanMax;
    uint8_t                   fCapChanMax;

    /* Control DMA buffer (4 KiB) */
    IOBufferMemoryDescriptor *fCtrlMem;
    uint8_t                  *fCtrlBuf;
    IOPhysicalAddress         fCtrlPhys;

    /* Metadata DMA page for xfer/status/events */
    IOBufferMemoryDescriptor *fMetaMem;
    VirtSndMetaPage          *fMeta;
    IOPhysicalAddress         fMetaPhys;

    /* Playback & Capture DMA rings (64 KiB each, 16 KiB page-aligned) */
    IOBufferMemoryDescriptor *fPlayRingMem;
    uint8_t                  *fPlayRing;
    IOPhysicalAddress         fPlayRingPhys;

    IOBufferMemoryDescriptor *fCapRingMem;
    uint8_t                  *fCapRing;
    IOPhysicalAddress         fCapRingPhys;

    /* Active format & ring geometry */
    uint32_t                  fSampleRate;
    uint32_t                  fChannels;
    uint32_t                  fBitsPerSample;
    uint32_t                  fSampleFormat;
    uint8_t                   fVirtioFormat;
    uint32_t                  fPeriodBytes;
    uint32_t                  fRingBytes;
    uint32_t                  fNumPeriods;

    /* Playback runtime state (protected by fIoLock) */
    bool                      fPlayRunning;
    uint32_t                  fPlayHwPos;
    uint32_t                  fPlayWritePos;
    uint32_t                  fPlaySubmitPeriod;
    uint32_t                  fPlayInFlight;
    uint32_t                  fPlayBufferedBytes;
    uint64_t                  fPlayTotalBytes;
    uint64_t                  fPlayWrittenBytes;
    uint64_t                  fPlayFramePos;
    uint64_t                  fPlayIrqCount;
    uint64_t                  fPlayXrunCount;
    uint64_t                  fPlayTimestampMach;

    /* Capture runtime state (protected by fIoLock) */
    bool                      fCapRunning;
    uint32_t                  fCapHwPos;
    uint32_t                  fCapReadPos;
    uint32_t                  fCapSubmitPeriod;
    uint32_t                  fCapInFlight;
    uint32_t                  fCapBufferedBytes;
    uint64_t                  fCapTotalBytes;
    uint64_t                  fCapFramePos;
    uint64_t                  fCapIrqCount;
    uint64_t                  fCapXrunCount;
    uint64_t                  fCapTimestampMach;

    IOBufferMemoryDescriptor *allocDma(size_t bytes);
    bool                      setupInterrupts(void);
    bool                      sendControlCmd(const void *req, uint32_t reqLen,
                                             void *resp, uint32_t respLen);
    bool                      queryStreams(void);
    bool                      configureStream(int streamId);
    bool                      sendStreamCmd(int streamId, uint32_t code);
    void                      postEventBuffers(void);
    void                      submitTxPeriodLocked(void);
    void                      submitTxCommittedLocked(void);
    void                      submitRxPeriodLocked(void);
    void                      recalcRingGeometry(void);

    static void interruptOccurred(OSObject *owner, IOInterruptEventSource *sender, int count);
    static void pollTimerFired(OSObject *owner, IOTimerEventSource *sender);
    void        handleInterrupt(void);

public:
    virtual bool init(OSDictionary *properties = NULL) override;
    virtual void free(void) override;
    virtual IOService *probe(IOService *provider, SInt32 *score) override;
    virtual bool initHardware(IOService *provider) override;
    virtual void stop(IOService *provider) override;

    IOReturn startStreams(uint32_t dirs);
    IOReturn stopStreams(uint32_t dirs);
    IOReturn setFormat(uint32_t rate, uint32_t channels, uint32_t bits, uint32_t sampleFmt);
    IOReturn fillInfo(eden_audio_info_t *out);
    IOReturn fillStatus(eden_audio_status_t *out);
    IOReturn writePlayback(const void *data, size_t bytes, size_t *written);
    IOReturn readCapture(void *data, size_t bytes, size_t *got);
    IOReturn resetStreams(void);
    IOMemoryDescriptor *getRingMem(uint32_t dir, uint32_t *outRingBytes, uint32_t *outPeriodBytes);
    IOReturn commitRing(uint32_t dir, uint32_t bytes, eden_audio_commit_t *outCommit);

    uint32_t getRingBytes(void) const   { return fRingBytes; }
    uint32_t getPeriodBytes(void) const { return fPeriodBytes; }
    uint32_t getCapFlags(void) const;
};

/* ========================================================================
 * IOVirtIOSoundEngine Implementation
 * ======================================================================== */

OSDefineMetaClassAndStructors(IOVirtIOSoundEngine, IOAudioEngine);

bool IOVirtIOSoundEngine::initWithDevice(IOVirtIOSoundDevice *dev)
{
    if (!IOAudioEngine::init(NULL))
        return false;
    fDev = dev;
    return true;
}

bool IOVirtIOSoundEngine::initHardware(IOService *provider)
{
    (void)provider;
    setDescription("VirtIO 1.2 Sound Duplex Engine");
    setFormatParams(48000, 2, 16,
                    fDev ? fDev->getRingBytes() : 16384U,
                    fDev ? fDev->getPeriodBytes() : 1024U,
                    fDev ? fDev->getCapFlags() : (EDEN_AUDIO_CAP_PLAYBACK | EDEN_AUDIO_CAP_VIRTIO));
    return true;
}

IOReturn IOVirtIOSoundEngine::performAudioEngineStart(uint32_t dirs)
{
    return fDev ? fDev->startStreams(dirs) : kIOReturnNotReady;
}

IOReturn IOVirtIOSoundEngine::performAudioEngineStop(uint32_t dirs)
{
    return fDev ? fDev->stopStreams(dirs) : kIOReturnNotReady;
}

IOReturn IOVirtIOSoundEngine::performFormatChange(uint32_t sampleRate, uint32_t channels, uint32_t bitsPerSample)
{
    return performFormatChangeEx(sampleRate, channels, bitsPerSample, EDEN_AUDIO_FMT_PCM_INT);
}

IOReturn IOVirtIOSoundEngine::performFormatChangeEx(uint32_t sampleRate, uint32_t channels,
                                                    uint32_t bitsPerSample, uint32_t sampleFormat)
{
    IOReturn kr = IOAudioEngine::performFormatChangeEx(sampleRate, channels, bitsPerSample, sampleFormat);
    if (kr != kIOReturnSuccess)
        return kr;
    if (!fDev)
        return kIOReturnNotReady;
    kr = fDev->setFormat(sampleRate, channels, bitsPerSample, sampleFormat);
    if (kr == kIOReturnSuccess) {
        fBufferBytes = fDev->getRingBytes();
        fPeriodBytes = fDev->getPeriodBytes();
    }
    return kr;
}

IOReturn IOVirtIOSoundEngine::getHardwareInfo(eden_audio_info_t *outInfo)
{
    IOReturn kr = IOAudioEngine::getHardwareInfo(outInfo);
    if (kr != kIOReturnSuccess)
        return kr;
    return fDev ? fDev->fillInfo(outInfo) : kIOReturnSuccess;
}

IOReturn IOVirtIOSoundEngine::getHardwareStatus(eden_audio_status_t *outStatus)
{
    return fDev ? fDev->fillStatus(outStatus) : kIOReturnNotReady;
}

IOReturn IOVirtIOSoundEngine::writePlaybackPCM(const void *data, size_t bytes, size_t *bytesWritten)
{
    return fDev ? fDev->writePlayback(data, bytes, bytesWritten) : kIOReturnNotReady;
}

IOReturn IOVirtIOSoundEngine::readCapturePCM(void *data, size_t bytes, size_t *bytesRead)
{
    return fDev ? fDev->readCapture(data, bytes, bytesRead) : kIOReturnNotReady;
}

IOReturn IOVirtIOSoundEngine::resetEngine(void)
{
    IOAudioEngine::resetEngine();
    return fDev ? fDev->resetStreams() : kIOReturnSuccess;
}

IOMemoryDescriptor *IOVirtIOSoundEngine::getRingMemoryDescriptor(uint32_t dir, uint32_t *outRingBytes,
                                                                 uint32_t *outPeriodBytes)
{
    return fDev ? fDev->getRingMem(dir, outRingBytes, outPeriodBytes) : NULL;
}

IOReturn IOVirtIOSoundEngine::commitRingIO(uint32_t dir, uint32_t bytes, eden_audio_commit_t *outCommit)
{
    return fDev ? fDev->commitRing(dir, bytes, outCommit) : kIOReturnNotReady;
}

/* ========================================================================
 * IOVirtIOSoundDevice Implementation
 * ======================================================================== */

OSDefineMetaClassAndStructors(IOVirtIOSoundDevice, IOAudioDevice);

bool IOVirtIOSoundDevice::init(OSDictionary *properties)
{
    if (!IOAudioDevice::init(properties))
        return false;

    fPci               = NULL;
    fIrqSource         = NULL;
    fPollTimer         = NULL;
    fPollingMode       = false;
    fCtrlLock          = IOLockAlloc();
    fIoLock            = IOSimpleLockAlloc();
    fEngine            = NULL;
    bzero(&fControlQ, sizeof(fControlQ));
    bzero(&fEventQ, sizeof(fEventQ));
    bzero(&fTxQ, sizeof(fTxQ));
    bzero(&fRxQ, sizeof(fRxQ));
    fQueuesReady       = false;

    fVendorId          = 0;
    fDeviceId          = 0;
    fNumStreams        = 0;
    fPlayStreamId      = -1;
    fCapStreamId       = -1;
    fPlayFormatsMask   = (1ULL << VIRTIO_SND_PCM_FMT_S16);
    fPlayRatesMask     = (1ULL << VIRTIO_SND_PCM_RATE_48000);
    fCapFormatsMask    = (1ULL << VIRTIO_SND_PCM_FMT_S16);
    fCapRatesMask      = (1ULL << VIRTIO_SND_PCM_RATE_48000);
    fPlayChanMax       = 2;
    fCapChanMax        = 2;

    fCtrlMem           = NULL;
    fCtrlBuf           = NULL;
    fCtrlPhys          = 0;
    fMetaMem           = NULL;
    fMeta              = NULL;
    fMetaPhys          = 0;
    fPlayRingMem       = NULL;
    fPlayRing          = NULL;
    fPlayRingPhys      = 0;
    fCapRingMem        = NULL;
    fCapRing           = NULL;
    fCapRingPhys       = 0;

    fSampleRate        = 48000;
    fChannels          = 2;
    fBitsPerSample     = 16;
    fSampleFormat      = EDEN_AUDIO_FMT_PCM_INT;
    fVirtioFormat      = VIRTIO_SND_PCM_FMT_S16;
    fPeriodBytes       = VSND_PERIOD_FRAMES * 4U; /* 1024 B */
    fNumPeriods        = VSND_NUM_PERIODS;        /* 16 */
    fRingBytes         = fPeriodBytes * fNumPeriods; /* 16384 B */

    fPlayRunning       = false;
    fPlayHwPos         = 0;
    fPlayWritePos      = 0;
    fPlaySubmitPeriod  = 0;
    fPlayInFlight      = 0;
    fPlayBufferedBytes = 0;
    fPlayTotalBytes    = 0;
    fPlayWrittenBytes  = 0;
    fPlayFramePos      = 0;
    fPlayIrqCount      = 0;
    fPlayXrunCount     = 0;
    fPlayTimestampMach = 0;

    fCapRunning        = false;
    fCapHwPos          = 0;
    fCapReadPos        = 0;
    fCapSubmitPeriod   = 0;
    fCapInFlight       = 0;
    fCapBufferedBytes  = 0;
    fCapTotalBytes     = 0;
    fCapFramePos       = 0;
    fCapIrqCount       = 0;
    fCapXrunCount      = 0;
    fCapTimestampMach  = 0;

    return (fCtrlLock != NULL && fIoLock != NULL);
}

void IOVirtIOSoundDevice::free(void)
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
    if (fQueuesReady) {
        fTransport.freeQueue(&fRxQ);
        fTransport.freeQueue(&fTxQ);
        fTransport.freeQueue(&fEventQ);
        fTransport.freeQueue(&fControlQ);
        fQueuesReady = false;
    }
    fTransport.detach();
    if (fPlayRingMem) { fPlayRingMem->release(); fPlayRingMem = NULL; }
    if (fCapRingMem)  { fCapRingMem->release();  fCapRingMem  = NULL; }
    if (fMetaMem)     { fMetaMem->release();     fMetaMem     = NULL; }
    if (fCtrlMem)     { fCtrlMem->release();     fCtrlMem     = NULL; }
    if (fIoLock)      { IOSimpleLockFree(fIoLock); fIoLock    = NULL; }
    if (fCtrlLock)    { IOLockFree(fCtrlLock);   fCtrlLock    = NULL; }
    IOAudioDevice::free();
}

IOService *IOVirtIOSoundDevice::probe(IOService *provider, SInt32 *score)
{
    IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, provider);
    if (!pci)
        return NULL;
    uint16_t vendor = pci->configRead16(kIOPCIConfigVendorID);
    uint16_t device = pci->configRead16(kIOPCIConfigDeviceID);
    if (vendor != VIRTIO_PCI_VENDOR_ID || device != VIRTIO_SND_PCI_DEVICE_ID)
        return NULL;
    if (score)
        *score = 6000;
    return this;
}

IOBufferMemoryDescriptor *IOVirtIOSoundDevice::allocDma(size_t bytes)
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

uint32_t IOVirtIOSoundDevice::getCapFlags(void) const
{
    uint32_t caps = EDEN_AUDIO_CAP_MMAP | EDEN_AUDIO_CAP_KQUEUE | EDEN_AUDIO_CAP_VIRTIO;
    if (fPlayStreamId >= 0) caps |= EDEN_AUDIO_CAP_PLAYBACK;
    if (fCapStreamId >= 0)  caps |= EDEN_AUDIO_CAP_CAPTURE;
    if (fPlayFormatsMask & (1ULL << VIRTIO_SND_PCM_FMT_FLOAT))
        caps |= EDEN_AUDIO_CAP_FLOAT32;
    if (fPlayFormatsMask & ((1ULL << VIRTIO_SND_PCM_FMT_S24) | (1ULL << VIRTIO_SND_PCM_FMT_S24_3)))
        caps |= EDEN_AUDIO_CAP_PCM24;
    return caps;
}

void IOVirtIOSoundDevice::recalcRingGeometry(void)
{
    fVirtioFormat = encodeVirtioFormat(fBitsPerSample, fSampleFormat, fPlayFormatsMask);
    uint32_t bps = bytesPerSampleForFormat(fVirtioFormat);
    uint32_t frameBytes = bps * fChannels;
    if (frameBytes == 0) frameBytes = 4U;

    uint32_t perBytes = VSND_PERIOD_FRAMES * frameBytes;
    uint32_t numPer = VSND_NUM_PERIODS;
    while (numPer > 4U && (numPer * perBytes) > VSND_RING_ALLOC_BYTES) {
        numPer >>= 1;
    }
    fPeriodBytes = perBytes;
    fNumPeriods  = numPer;
    fRingBytes   = perBytes * numPer;
}

bool IOVirtIOSoundDevice::sendControlCmd(const void *req, uint32_t reqLen,
                                         void *resp, uint32_t respLen)
{
    if (!fCtrlBuf || reqLen + respLen > 4096U)
        return false;

    IOLockLock(fCtrlLock);
    bcopy(req, fCtrlBuf, reqLen);
    bzero(fCtrlBuf + reqLen, respLen);
    OSSynchronizeIO();

    VirtIOChainEntry chain[2];
    chain[0].addr     = (uint64_t)fCtrlPhys;
    chain[0].len      = reqLen;
    chain[0].write    = false;
    chain[0].indirect = false;

    chain[1].addr     = (uint64_t)fCtrlPhys + reqLen;
    chain[1].len      = respLen;
    chain[1].write    = true;
    chain[1].indirect = false;

    fTransport.addDescChain(&fControlQ, chain, 2);
    fTransport.notify(&fControlQ);
    bool ok = fTransport.pollForCompletion(&fControlQ, 500);
    if (ok && resp && respLen > 0) {
        OSSynchronizeIO();
        bcopy(fCtrlBuf + reqLen, resp, respLen);
    }
    IOLockUnlock(fCtrlLock);
    return ok;
}

bool IOVirtIOSoundDevice::queryStreams(void)
{
    volatile uint8_t *cfg = fTransport.deviceConfig();
    if (!cfg)
        return false;

    uint32_t jacks   = OSReadLittleInt32(cfg, 0);
    uint32_t streams = OSReadLittleInt32(cfg, 4);
    uint32_t chmaps  = OSReadLittleInt32(cfg, 8);
    fNumStreams = streams;

    IOLog("IOVirtIOSound: config jacks=%u streams=%u chmaps=%u\n", jacks, streams, chmaps);
    if (streams == 0)
        return false;

    uint32_t queryCount = (streams > VSND_MAX_STREAMS) ? VSND_MAX_STREAMS : streams;
    struct virtio_snd_query_info q;
    q.hdr.code = OSSwapHostToLittleInt32(VIRTIO_SND_R_PCM_INFO);
    q.start_id = OSSwapHostToLittleInt32(0);
    q.count    = OSSwapHostToLittleInt32(queryCount);
    q.size     = OSSwapHostToLittleInt32((uint32_t)sizeof(struct virtio_snd_pcm_info));

    uint32_t respSize = (uint32_t)(sizeof(struct virtio_snd_hdr) +
                                   queryCount * sizeof(struct virtio_snd_pcm_info));
    uint8_t respBuf[sizeof(struct virtio_snd_hdr) + VSND_MAX_STREAMS * sizeof(struct virtio_snd_pcm_info)];
    bzero(respBuf, sizeof(respBuf));

    if (!sendControlCmd(&q, sizeof(q), respBuf, respSize)) {
        IOLog("IOVirtIOSound: PCM_INFO command failed\n");
        return false;
    }

    struct virtio_snd_hdr *rhdr = (struct virtio_snd_hdr *)respBuf;
    uint32_t status = OSSwapLittleToHostInt32(rhdr->code);
    if (status != VIRTIO_SND_S_OK) {
        IOLog("IOVirtIOSound: PCM_INFO returned status 0x%x\n", status);
        return false;
    }

    const struct virtio_snd_pcm_info *infos =
        (const struct virtio_snd_pcm_info *)(respBuf + sizeof(struct virtio_snd_hdr));

    for (uint32_t i = 0; i < queryCount; i++) {
        uint64_t fmts  = OSSwapLittleToHostInt64(infos[i].formats);
        uint64_t rates = OSSwapLittleToHostInt64(infos[i].rates);
        uint8_t  dir   = infos[i].direction;
        uint8_t  cmin  = infos[i].channels_min;
        uint8_t  cmax  = infos[i].channels_max;
        IOLog("IOVirtIOSound: stream[%u] dir=%u ch=%u..%u fmts=0x%llx rates=0x%llx\n",
              i, dir, cmin, cmax, (unsigned long long)fmts, (unsigned long long)rates);

        if (dir == VIRTIO_SND_D_OUTPUT && fPlayStreamId < 0) {
            fPlayStreamId    = (int)i;
            fPlayFormatsMask = fmts;
            fPlayRatesMask   = rates;
            fPlayChanMax     = cmax ? cmax : 2;
        } else if (dir == VIRTIO_SND_D_INPUT && fCapStreamId < 0) {
            fCapStreamId     = (int)i;
            fCapFormatsMask  = fmts;
            fCapRatesMask    = rates;
            fCapChanMax      = cmax ? cmax : 2;
        }
    }

    return (fPlayStreamId >= 0 || fCapStreamId >= 0);
}

bool IOVirtIOSoundDevice::configureStream(int streamId)
{
    if (streamId < 0)
        return false;

    uint64_t fmtMask = (streamId == fPlayStreamId) ? fPlayFormatsMask : fCapFormatsMask;
    uint8_t vfmt = encodeVirtioFormat(fBitsPerSample, fSampleFormat, fmtMask);
    uint8_t vrate = encodeVirtioRate(fSampleRate);

    struct virtio_snd_pcm_set_params req;
    bzero(&req, sizeof(req));
    req.hdr.hdr.code  = OSSwapHostToLittleInt32(VIRTIO_SND_R_PCM_SET_PARAMS);
    req.hdr.stream_id = OSSwapHostToLittleInt32((uint32_t)streamId);
    req.buffer_bytes  = OSSwapHostToLittleInt32(fRingBytes);
    req.period_bytes  = OSSwapHostToLittleInt32(fPeriodBytes);
    req.features      = 0;
    req.channels      = (uint8_t)fChannels;
    req.format        = vfmt;
    req.rate          = vrate;

    struct virtio_snd_hdr resp;
    bzero(&resp, sizeof(resp));
    if (!sendControlCmd(&req, sizeof(req), &resp, sizeof(resp)))
        return false;
    uint32_t code = OSSwapLittleToHostInt32(resp.code);
    if (code != VIRTIO_SND_S_OK) {
        IOLog("IOVirtIOSound: SET_PARAMS(stream=%d, rate=%u, ch=%u, fmt=%u) failed: 0x%x\n",
              streamId, vrate, fChannels, vfmt, code);
        return false;
    }
    return true;
}

bool IOVirtIOSoundDevice::sendStreamCmd(int streamId, uint32_t code)
{
    if (streamId < 0)
        return false;

    struct virtio_snd_pcm_hdr req;
    req.hdr.code  = OSSwapHostToLittleInt32(code);
    req.stream_id = OSSwapHostToLittleInt32((uint32_t)streamId);

    struct virtio_snd_hdr resp;
    bzero(&resp, sizeof(resp));
    if (!sendControlCmd(&req, sizeof(req), &resp, sizeof(resp)))
        return false;
    return (OSSwapLittleToHostInt32(resp.code) == VIRTIO_SND_S_OK);
}

void IOVirtIOSoundDevice::postEventBuffers(void)
{
    if (!fMeta)
        return;
    for (uint32_t i = 0; i < VSND_EVENT_SLOTS; i++) {
        uint64_t off = (uint64_t)((uintptr_t)&fMeta->events[i] - (uintptr_t)fMeta);
        VirtIOChainEntry e;
        e.addr     = (uint64_t)fMetaPhys + off;
        e.len      = (uint32_t)sizeof(struct virtio_snd_event);
        e.write    = true;
        e.indirect = false;
        if (fTransport.addDescChainFree(&fEventQ, &e, 1) < 0)
            break;
    }
    fTransport.notify(&fEventQ);
}

void IOVirtIOSoundDevice::submitTxPeriodLocked(void)
{
    if (!fPlayRunning || fPlayStreamId < 0 || fPlayInFlight >= VSND_MAX_INFLIGHT)
        return;
    /* Never queue a descriptor whose period has not been committed to the
     * ring yet: QEMU reads the ring asynchronously, so submitting ahead of
     * the writer caused stale/duplicated periods and distorted alert audio. */
    if ((uint64_t)(fPlayInFlight + 1U) * (uint64_t)fPeriodBytes >
        (uint64_t)fPlayBufferedBytes)
        return;

    uint32_t slot = fPlaySubmitPeriod % fNumPeriods;
    uint64_t xferOff   = (uint64_t)((uintptr_t)&fMeta->txXfer[slot]   - (uintptr_t)fMeta);
    uint64_t statusOff = (uint64_t)((uintptr_t)&fMeta->txStatus[slot] - (uintptr_t)fMeta);

    fMeta->txXfer[slot].stream_id     = OSSwapHostToLittleInt32((uint32_t)fPlayStreamId);
    fMeta->txStatus[slot].status      = 0;
    fMeta->txStatus[slot].latency_bytes = 0;

    VirtIOChainEntry chain[3];
    chain[0].addr     = (uint64_t)fMetaPhys + xferOff;
    chain[0].len      = (uint32_t)sizeof(struct virtio_snd_pcm_xfer);
    chain[0].write    = false;
    chain[0].indirect = false;

    chain[1].addr     = (uint64_t)fPlayRingPhys + (uint64_t)slot * fPeriodBytes;
    chain[1].len      = fPeriodBytes;
    chain[1].write    = false;
    chain[1].indirect = false;

    chain[2].addr     = (uint64_t)fMetaPhys + statusOff;
    chain[2].len      = (uint32_t)sizeof(struct virtio_snd_pcm_status);
    chain[2].write    = true;
    chain[2].indirect = false;

    if (fTransport.addDescChainFree(&fTxQ, chain, 3) >= 0) {
        fPlaySubmitPeriod = (fPlaySubmitPeriod + 1U) % fNumPeriods;
        fPlayInFlight++;
    }
}

void IOVirtIOSoundDevice::submitTxCommittedLocked(void)
{
    while (fPlayRunning && fPlayInFlight < VSND_MAX_INFLIGHT &&
           (uint64_t)(fPlayInFlight + 1U) * (uint64_t)fPeriodBytes <=
               (uint64_t)fPlayBufferedBytes) {
        submitTxPeriodLocked();
    }
}

void IOVirtIOSoundDevice::submitRxPeriodLocked(void)
{
    if (!fCapRunning || fCapStreamId < 0 || fCapInFlight >= VSND_MAX_INFLIGHT)
        return;

    uint32_t slot = fCapSubmitPeriod % fNumPeriods;
    uint64_t xferOff   = (uint64_t)((uintptr_t)&fMeta->rxXfer[slot]   - (uintptr_t)fMeta);
    uint64_t statusOff = (uint64_t)((uintptr_t)&fMeta->rxStatus[slot] - (uintptr_t)fMeta);

    fMeta->rxXfer[slot].stream_id       = OSSwapHostToLittleInt32((uint32_t)fCapStreamId);
    fMeta->rxStatus[slot].status        = 0;
    fMeta->rxStatus[slot].latency_bytes = 0;

    VirtIOChainEntry chain[3];
    chain[0].addr     = (uint64_t)fMetaPhys + xferOff;
    chain[0].len      = (uint32_t)sizeof(struct virtio_snd_pcm_xfer);
    chain[0].write    = false;
    chain[0].indirect = false;

    chain[1].addr     = (uint64_t)fCapRingPhys + (uint64_t)slot * fPeriodBytes;
    chain[1].len      = fPeriodBytes;
    chain[1].write    = true;
    chain[1].indirect = false;

    chain[2].addr     = (uint64_t)fMetaPhys + statusOff;
    chain[2].len      = (uint32_t)sizeof(struct virtio_snd_pcm_status);
    chain[2].write    = true;
    chain[2].indirect = false;

    if (fTransport.addDescChainFree(&fRxQ, chain, 3) >= 0) {
        fCapSubmitPeriod = (fCapSubmitPeriod + 1U) % fNumPeriods;
        fCapInFlight++;
    }
}

bool IOVirtIOSoundDevice::setupInterrupts(void)
{
    if (!fPci || !fWorkLoop)
        return false;

    int chosenIdx = -1;
    bool chosenMsix = false;
    for (int idx = 0; idx < 8; idx++) {
        int type = 0;
        if (fPci->getInterruptType(idx, &type) != kIOReturnSuccess)
            continue;
        if (!(type & kIOInterruptTypePCIMessaged)) {
            chosenIdx = idx;
            chosenMsix = false;
            break;
        }
        if (chosenIdx < 0) {
            chosenIdx = idx;
            chosenMsix = true;
        }
    }
    if (chosenIdx >= 0) {
        if (chosenMsix) {
            fTransport.setMsixVectors(&fControlQ, 0, IOVirtIOTransport::kNoVector);
            fTransport.setMsixVectors(&fEventQ,   0, IOVirtIOTransport::kNoVector);
            fTransport.setMsixVectors(&fTxQ,      0, IOVirtIOTransport::kNoVector);
            fTransport.setMsixVectors(&fRxQ,      0, IOVirtIOTransport::kNoVector);
        }

        fIrqSource = IOInterruptEventSource::interruptEventSource(
            this, &IOVirtIOSoundDevice::interruptOccurred, fPci, chosenIdx);
        if (fIrqSource && fWorkLoop->addEventSource(fIrqSource) == kIOReturnSuccess) {
            fTransport.setInterruptsEnabled(&fControlQ, false); /* polled */
            fTransport.setInterruptsEnabled(&fEventQ, true);
            fTransport.setInterruptsEnabled(&fTxQ, true);
            fTransport.setInterruptsEnabled(&fRxQ, true);
            fIrqSource->enable();

            IOLog("IOVirtIOSound: interrupts enabled (idx=%d msix=%d)\n",
                  chosenIdx, chosenMsix ? 1 : 0);
            return true;
        }
        if (fIrqSource) {
            fIrqSource->release();
            fIrqSource = NULL;
        }
    }

    /*
     * Fallback for platforms without PCI INTx/MSI-X routing (e.g. arm64 PDArmPCI):
     * drive virtqueue completion via a 5ms IOTimerEventSource (~1 period @ 48 kHz).
     */
    fPollTimer = IOTimerEventSource::timerEventSource(
        this, &IOVirtIOSoundDevice::pollTimerFired);
    if (!fPollTimer || fWorkLoop->addEventSource(fPollTimer) != kIOReturnSuccess) {
        if (fPollTimer) {
            fPollTimer->release();
            fPollTimer = NULL;
        }
        IOLog("IOVirtIOSound: failed to set up IRQ or poll timer\n");
        return false;
    }

    fPollingMode = true;
    fTransport.setInterruptsEnabled(&fControlQ, false);
    fTransport.setInterruptsEnabled(&fEventQ, false);
    fTransport.setInterruptsEnabled(&fTxQ, false);
    fTransport.setInterruptsEnabled(&fRxQ, false);
    IOLog("IOVirtIOSound: no PCI IRQ route; using 5ms IOTimerEventSource polling\n");
    return true;
}

void IOVirtIOSoundDevice::pollTimerFired(OSObject *owner, IOTimerEventSource *sender)
{
    IOVirtIOSoundDevice *self = OSDynamicCast(IOVirtIOSoundDevice, owner);
    if (!self)
        return;
    self->handleInterrupt();
    if (self->fPlayRunning || self->fCapRunning) {
        sender->setTimeoutMS(5);
    }
}

void IOVirtIOSoundDevice::interruptOccurred(OSObject *owner, IOInterruptEventSource *sender, int count)
{
    (void)sender; (void)count;
    IOVirtIOSoundDevice *self = OSDynamicCast(IOVirtIOSoundDevice, owner);
    if (self)
        self->handleInterrupt();
}

void IOVirtIOSoundDevice::handleInterrupt(void)
{
    uint64_t now = mach_absolute_time();
    (void)fTransport.readIsr();

    uint32_t wokenDirs = 0;
    bool notifyTx = false;
    bool notifyRx = false;
    bool notifyEv = false;

    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fIoLock);

    /* Drain completed playback periods from txq */
    uint16_t id = 0;
    uint32_t len = 0;
    while (fTransport.popUsed(&fTxQ, &id, &len)) {
        fTransport.freeDescChain(&fTxQ, id);
        if (fPlayInFlight > 0)
            fPlayInFlight--;

        uint32_t completedSlot = (fPlayHwPos / fPeriodBytes) % fNumPeriods;
        fPlayHwPos = (fPlayHwPos + fPeriodBytes) % fRingBytes;
        fPlayTotalBytes += fPeriodBytes;
        fPlayFramePos   += VSND_PERIOD_FRAMES;
        fPlayIrqCount++;
        fPlayTimestampMach = now;
        wokenDirs |= EDEN_AUDIO_DIR_PLAYBACK;

        if (fPlayBufferedBytes >= fPeriodBytes) {
            fPlayBufferedBytes -= fPeriodBytes;
        } else {
            if (fPlayBufferedBytes == 0 && fPlayRunning)
                fPlayXrunCount++;
            fPlayBufferedBytes = 0;
        }

        /* Clear consumed period slot so underruns emit silence */
        if (fPlayRing && fPlayBufferedBytes == 0) {
            bzero(fPlayRing + completedSlot * fPeriodBytes, fPeriodBytes);
        }

        if (fPlayRunning) {
            submitTxPeriodLocked();
            notifyTx = true;
        }
    }

    /* Drain completed capture periods from rxq */
    while (fTransport.popUsed(&fRxQ, &id, &len)) {
        fTransport.freeDescChain(&fRxQ, id);
        if (fCapInFlight > 0)
            fCapInFlight--;

        fCapHwPos = (fCapHwPos + fPeriodBytes) % fRingBytes;
        fCapTotalBytes += fPeriodBytes;
        fCapFramePos   += VSND_PERIOD_FRAMES;
        fCapIrqCount++;
        fCapTimestampMach = now;
        wokenDirs |= EDEN_AUDIO_DIR_CAPTURE;

        if (fCapBufferedBytes + fPeriodBytes <= fRingBytes) {
            fCapBufferedBytes += fPeriodBytes;
        } else {
            fCapBufferedBytes = fRingBytes;
            fCapXrunCount++;
        }

        if (fCapRunning) {
            submitRxPeriodLocked();
            notifyRx = true;
        }
    }

    /* Drain and repost eventq buffers */
    while (fTransport.popUsed(&fEventQ, &id, &len)) {
        fTransport.freeDescChain(&fEventQ, id);
        uint64_t off = (uint64_t)((uintptr_t)&fMeta->events[0] - (uintptr_t)fMeta);
        VirtIOChainEntry e;
        e.addr     = (uint64_t)fMetaPhys + off;
        e.len      = (uint32_t)sizeof(struct virtio_snd_event);
        e.write    = true;
        e.indirect = false;
        if (fTransport.addDescChainFree(&fEventQ, &e, 1) >= 0)
            notifyEv = true;
    }

    IOSimpleLockUnlockEnableInterrupt(fIoLock, istate);

    if (notifyTx) fTransport.notify(&fTxQ);
    if (notifyRx) fTransport.notify(&fRxQ);
    if (notifyEv) fTransport.notify(&fEventQ);

    if (wokenDirs != 0 && fEngine) {
        fEngine->notifyPeriodWakeup(wokenDirs, now);
    }
}

bool IOVirtIOSoundDevice::initHardware(IOService *provider)
{
    fPci = OSDynamicCast(IOPCIDevice, provider);
    if (!fPci)
        return false;

    fVendorId = fPci->configRead16(kIOPCIConfigVendorID);
    fDeviceId = fPci->configRead16(kIOPCIConfigDeviceID);

    if (!fTransport.attach(fPci)) {
        IOLog("IOVirtIOSound: IOVirtIOTransport::attach failed\n");
        return false;
    }

    if (!fTransport.negotiateFeatures(0)) {
        IOLog("IOVirtIOSound: feature negotiation failed\n");
        return false;
    }

    if (!fTransport.initQueue(&fControlQ, VIRTIO_SND_VQ_CONTROL, 64) ||
        !fTransport.initQueue(&fEventQ,   VIRTIO_SND_VQ_EVENT,   16) ||
        !fTransport.initQueue(&fTxQ,      VIRTIO_SND_VQ_TX,      64) ||
        !fTransport.initQueue(&fRxQ,      VIRTIO_SND_VQ_RX,      64)) {
        IOLog("IOVirtIOSound: virtqueue initialization failed\n");
        return false;
    }
    fTransport.enableFreeList(&fEventQ);
    fTransport.enableFreeList(&fTxQ);
    fTransport.enableFreeList(&fRxQ);
    fQueuesReady = true;

    fCtrlMem     = allocDma(4096);
    fMetaMem     = allocDma(4096);
    fPlayRingMem = allocDma(VSND_RING_ALLOC_BYTES);
    fCapRingMem  = allocDma(VSND_RING_ALLOC_BYTES);
    if (!fCtrlMem || !fMetaMem || !fPlayRingMem || !fCapRingMem) {
        IOLog("IOVirtIOSound: DMA allocation failed\n");
        return false;
    }

    fCtrlBuf      = (uint8_t *)fCtrlMem->getBytesNoCopy();
    fCtrlPhys     = fCtrlMem->getPhysicalAddress();
    fMeta         = (VirtSndMetaPage *)fMetaMem->getBytesNoCopy();
    fMetaPhys     = fMetaMem->getPhysicalAddress();
    fPlayRing     = (uint8_t *)fPlayRingMem->getBytesNoCopy();
    fPlayRingPhys = fPlayRingMem->getPhysicalAddress();
    fCapRing      = (uint8_t *)fCapRingMem->getBytesNoCopy();
    fCapRingPhys  = fCapRingMem->getPhysicalAddress();

    if (!setupInterrupts()) {
        IOLog("IOVirtIOSound: interrupt setup failed\n");
        return false;
    }

    fTransport.setDriverOk();
    postEventBuffers();

    if (!queryStreams()) {
        IOLog("IOVirtIOSound: no PCM streams discovered\n");
        return false;
    }

    recalcRingGeometry();
    setDeviceName("EdenOS VirtIO Sound");
    setManufacturerName("EdenOS");

    IOVirtIOSoundEngine *engine = new IOVirtIOSoundEngine;
    if (!engine || !engine->initWithDevice(this)) {
        if (engine) engine->release();
        return false;
    }
    fEngine = engine;

    IOReturn kr = activateAudioEngine(engine);
    engine->release();
    if (kr != kIOReturnSuccess) {
        fEngine = NULL;
        IOLog("IOVirtIOSound: activateAudioEngine failed (0x%x)\n", kr);
        return false;
    }

    os_log(vsndLog(), "IOVirtIOSound ready: pci=%04x:%04x play=%d cap=%d ring=%uB per=%uB",
           fVendorId, fDeviceId, fPlayStreamId, fCapStreamId, fRingBytes, fPeriodBytes);
    IOLog("IOVirtIOSound: ready pci=%04x:%04x playStream=%d capStream=%d ring=%uB period=%uB\n",
          fVendorId, fDeviceId, fPlayStreamId, fCapStreamId, fRingBytes, fPeriodBytes);
    return true;
}

void IOVirtIOSoundDevice::stop(IOService *provider)
{
    stopStreams(EDEN_AUDIO_DIR_PLAYBACK | EDEN_AUDIO_DIR_CAPTURE);
    if (fPollTimer)
        fPollTimer->cancelTimeout();
    if (fIrqSource)
        fIrqSource->disable();
    fEngine = NULL;
    IOAudioDevice::stop(provider);
}

IOReturn IOVirtIOSoundDevice::startStreams(uint32_t dirs)
{
    if ((dirs & EDEN_AUDIO_DIR_PLAYBACK) && fPlayStreamId >= 0 && !fPlayRunning) {
        if (!configureStream(fPlayStreamId))
            return kIOReturnError;
        if (!sendStreamCmd(fPlayStreamId, VIRTIO_SND_R_PCM_PREPARE))
            return kIOReturnError;
        if (!sendStreamCmd(fPlayStreamId, VIRTIO_SND_R_PCM_START)) {
            sendStreamCmd(fPlayStreamId, VIRTIO_SND_R_PCM_RELEASE);
            return kIOReturnError;
        }

        IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fIoLock);
        fPlayRunning      = true;
        fPlayHwPos        = 0;
        fPlaySubmitPeriod = 0;
        for (uint32_t i = 0; i < VSND_MAX_INFLIGHT; i++) {
            submitTxPeriodLocked();
        }
        IOSimpleLockUnlockEnableInterrupt(fIoLock, istate);
        fTransport.notify(&fTxQ);
        os_log(vsndLog(), "IOVirtIOSound: playback stream %d started (%u Hz, %u ch, %u-bit)",
               fPlayStreamId, fSampleRate, fChannels, fBitsPerSample);
    }

    if ((dirs & EDEN_AUDIO_DIR_CAPTURE) && fCapStreamId >= 0 && !fCapRunning) {
        if (!configureStream(fCapStreamId))
            return kIOReturnError;
        if (!sendStreamCmd(fCapStreamId, VIRTIO_SND_R_PCM_PREPARE))
            return kIOReturnError;
        if (!sendStreamCmd(fCapStreamId, VIRTIO_SND_R_PCM_START)) {
            sendStreamCmd(fCapStreamId, VIRTIO_SND_R_PCM_RELEASE);
            return kIOReturnError;
        }

        IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fIoLock);
        fCapRunning      = true;
        fCapHwPos        = 0;
        fCapSubmitPeriod = 0;
        for (uint32_t i = 0; i < VSND_MAX_INFLIGHT; i++) {
            submitRxPeriodLocked();
        }
        IOSimpleLockUnlockEnableInterrupt(fIoLock, istate);
        fTransport.notify(&fRxQ);
        os_log(vsndLog(), "IOVirtIOSound: capture stream %d started", fCapStreamId);
    }

    if (fPollingMode && fPollTimer && (fPlayRunning || fCapRunning)) {
        fPollTimer->setTimeoutMS(5);
    }

    return kIOReturnSuccess;
}

IOReturn IOVirtIOSoundDevice::stopStreams(uint32_t dirs)
{
    if ((dirs & EDEN_AUDIO_DIR_PLAYBACK) && fPlayRunning && fPlayStreamId >= 0) {
        IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fIoLock);
        fPlayRunning = false;
        IOSimpleLockUnlockEnableInterrupt(fIoLock, istate);

        sendStreamCmd(fPlayStreamId, VIRTIO_SND_R_PCM_STOP);
        sendStreamCmd(fPlayStreamId, VIRTIO_SND_R_PCM_RELEASE);
    }

    if ((dirs & EDEN_AUDIO_DIR_CAPTURE) && fCapRunning && fCapStreamId >= 0) {
        IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fIoLock);
        fCapRunning = false;
        IOSimpleLockUnlockEnableInterrupt(fIoLock, istate);

        sendStreamCmd(fCapStreamId, VIRTIO_SND_R_PCM_STOP);
        sendStreamCmd(fCapStreamId, VIRTIO_SND_R_PCM_RELEASE);
    }

    if (fPollingMode && fPollTimer && !fPlayRunning && !fCapRunning) {
        fPollTimer->cancelTimeout();
    }

    return kIOReturnSuccess;
}

IOReturn IOVirtIOSoundDevice::setFormat(uint32_t rate, uint32_t channels,
                                        uint32_t bits, uint32_t sampleFmt)
{
    if (fPlayRunning || fCapRunning) {
        stopStreams(EDEN_AUDIO_DIR_PLAYBACK | EDEN_AUDIO_DIR_CAPTURE);
    }
    if (fPlayStreamId >= 0 && channels > fPlayChanMax)
        return kIOReturnUnsupported;

    fSampleRate    = rate;
    fChannels      = channels;
    fBitsPerSample = bits;
    fSampleFormat  = sampleFmt;
    recalcRingGeometry();
    return kIOReturnSuccess;
}

IOReturn IOVirtIOSoundDevice::fillInfo(eden_audio_info_t *out)
{
    if (!out)
        return kIOReturnBadArgument;
    out->pci_vendor_id   = fVendorId;
    out->pci_device_id   = fDeviceId;
    out->codec_vendor_id = 0x1AF41059U;
    out->buffer_bytes    = fRingBytes;
    out->period_bytes    = fPeriodBytes;
    out->capabilities    = getCapFlags();
    out->active_dirs     = (fPlayRunning ? EDEN_AUDIO_DIR_PLAYBACK : 0U) |
                           (fCapRunning  ? EDEN_AUDIO_DIR_CAPTURE  : 0U);
    return kIOReturnSuccess;
}

IOReturn IOVirtIOSoundDevice::fillStatus(eden_audio_status_t *out)
{
    if (!out)
        return kIOReturnBadArgument;

    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fIoLock);
    out->play_lpib           = fPlayHwPos;
    out->play_write_pos      = fPlayWritePos;
    out->play_total_bytes    = fPlayTotalBytes;
    out->play_written_bytes  = fPlayWrittenBytes;
    out->play_irq_count      = fPlayIrqCount;
    out->cap_lpib            = fCapHwPos;
    out->cap_read_pos        = fCapReadPos;
    out->cap_total_bytes     = fCapTotalBytes;
    out->cap_irq_count       = fCapIrqCount;
    out->running_dirs        = (fPlayRunning ? EDEN_AUDIO_DIR_PLAYBACK : 0U) |
                               (fCapRunning  ? EDEN_AUDIO_DIR_CAPTURE  : 0U);
    out->sample_format       = fSampleFormat;
    out->play_timestamp_mach = fPlayTimestampMach;
    out->cap_timestamp_mach  = fCapTimestampMach;
    out->play_frame_pos      = fPlayFramePos;
    out->cap_frame_pos       = fCapFramePos;
    out->play_xrun_count     = fPlayXrunCount;
    out->cap_xrun_count      = fCapXrunCount;
    IOSimpleLockUnlockEnableInterrupt(fIoLock, istate);
    return kIOReturnSuccess;
}

IOReturn IOVirtIOSoundDevice::writePlayback(const void *data, size_t bytes, size_t *written)
{
    if (!fPlayRing || !data)
        return kIOReturnBadArgument;

    const uint8_t *src = (const uint8_t *)data;
    size_t rem = bytes;
    size_t totalDone = 0;

    bool notify_tx = false;
    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fIoLock);
    uint32_t freeSpace = (fRingBytes > fPlayBufferedBytes) ? (fRingBytes - fPlayBufferedBytes) : 0;
    if (fPlayRunning && rem > freeSpace) {
        rem = freeSpace;
        fPlayXrunCount++;
    }
    while (rem > 0) {
        uint32_t contig = fRingBytes - fPlayWritePos;
        size_t chunk = (rem < (size_t)contig) ? rem : (size_t)contig;
        bcopy(src, fPlayRing + fPlayWritePos, chunk);
        fPlayWritePos = (fPlayWritePos + (uint32_t)chunk) % fRingBytes;
        fPlayWrittenBytes += chunk;
        fPlayBufferedBytes += (uint32_t)chunk;
        if (fPlayBufferedBytes > fRingBytes)
            fPlayBufferedBytes = fRingBytes;
        src += chunk;
        rem -= chunk;
        totalDone += chunk;
    }
    OSSynchronizeIO();
    if (fPlayRunning) {
        uint32_t before = fPlayInFlight;
        submitTxCommittedLocked();
        if (fPlayInFlight != before)
            notify_tx = true;
    }
    IOSimpleLockUnlockEnableInterrupt(fIoLock, istate);
    if (notify_tx)
        fTransport.notify(&fTxQ);

    if (written)
        *written = totalDone;
    return kIOReturnSuccess;
}

IOReturn IOVirtIOSoundDevice::readCapture(void *data, size_t bytes, size_t *got)
{
    if (!fCapRing || !data)
        return kIOReturnBadArgument;

    uint8_t *dst = (uint8_t *)data;
    size_t rem = bytes;
    size_t totalDone = 0;

    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fIoLock);
    if (fCapRunning && rem > fCapBufferedBytes) {
        rem = fCapBufferedBytes;
    }
    while (rem > 0) {
        uint32_t contig = fRingBytes - fCapReadPos;
        size_t chunk = (rem < (size_t)contig) ? rem : (size_t)contig;
        bcopy(fCapRing + fCapReadPos, dst, chunk);
        fCapReadPos = (fCapReadPos + (uint32_t)chunk) % fRingBytes;
        if (fCapBufferedBytes >= chunk)
            fCapBufferedBytes -= (uint32_t)chunk;
        else
            fCapBufferedBytes = 0;
        dst += chunk;
        rem -= chunk;
        totalDone += chunk;
    }
    IOSimpleLockUnlockEnableInterrupt(fIoLock, istate);

    if (got)
        *got = totalDone;
    return kIOReturnSuccess;
}

IOReturn IOVirtIOSoundDevice::resetStreams(void)
{
    stopStreams(EDEN_AUDIO_DIR_PLAYBACK | EDEN_AUDIO_DIR_CAPTURE);
    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fIoLock);
    if (fPlayRing) bzero(fPlayRing, VSND_RING_ALLOC_BYTES);
    if (fCapRing)  bzero(fCapRing, VSND_RING_ALLOC_BYTES);
    fPlayHwPos = fPlayWritePos = fPlayBufferedBytes = 0;
    fCapHwPos  = fCapReadPos   = fCapBufferedBytes  = 0;
    IOSimpleLockUnlockEnableInterrupt(fIoLock, istate);
    return kIOReturnSuccess;
}

IOMemoryDescriptor *IOVirtIOSoundDevice::getRingMem(uint32_t dir, uint32_t *outRingBytes,
                                                    uint32_t *outPeriodBytes)
{
    if (outRingBytes)   *outRingBytes   = fRingBytes;
    if (outPeriodBytes) *outPeriodBytes = fPeriodBytes;
    if (dir == EDEN_AUDIO_DIR_CAPTURE)
        return fCapRingMem;
    return fPlayRingMem;
}

IOReturn IOVirtIOSoundDevice::commitRing(uint32_t dir, uint32_t bytes, eden_audio_commit_t *outCommit)
{
    bool notify_tx = false;
    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fIoLock);
    if (dir == EDEN_AUDIO_DIR_CAPTURE) {
        uint32_t consume = (bytes <= fCapBufferedBytes) ? bytes : fCapBufferedBytes;
        fCapReadPos = (fCapReadPos + consume) % fRingBytes;
        fCapBufferedBytes -= consume;
        if (outCommit) {
            outCommit->hw_pos         = fCapHwPos;
            outCommit->sw_pos         = fCapReadPos;
            outCommit->timestamp_mach = fCapTimestampMach;
        }
    } else {
        uint32_t freeSpace = (fRingBytes > fPlayBufferedBytes) ? (fRingBytes - fPlayBufferedBytes) : 0;
        uint32_t accept = bytes;
        if (fPlayRunning && accept > freeSpace) {
            accept = freeSpace;
            fPlayXrunCount++;
        }
        fPlayWritePos = (fPlayWritePos + accept) % fRingBytes;
        fPlayWrittenBytes += accept;
        fPlayBufferedBytes += accept;
        if (fPlayBufferedBytes > fRingBytes)
            fPlayBufferedBytes = fRingBytes;
        OSSynchronizeIO();
        if (outCommit) {
            outCommit->hw_pos         = fPlayHwPos;
            outCommit->sw_pos         = fPlayWritePos;
            outCommit->timestamp_mach = fPlayTimestampMach;
        }
        if (fPlayRunning) {
            uint32_t before = fPlayInFlight;
            submitTxCommittedLocked();
            if (fPlayInFlight != before)
                notify_tx = true;
        }
    }
    IOSimpleLockUnlockEnableInterrupt(fIoLock, istate);
    if (notify_tx)
        fTransport.notify(&fTxQ);
    return kIOReturnSuccess;
}
