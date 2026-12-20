/* SPDX-License-Identifier: MPL-2.0 */
/*
 * IOAudioEngine.h -- Base audio engine class for EdenOS IOAudioFamily.
 *
 * Supports multi-instance /dev/edenaudio0..N, zero-copy DMA ring mapping,
 * kqueue/select period wakeups, ISR mach_absolute_time() timestamps, and
 * 16/24/32-bit float PCM format negotiation.
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#ifndef _EDEN_IOAUDIO_ENGINE_H_
#define _EDEN_IOAUDIO_ENGINE_H_

#include <IOKit/IOService.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOMemoryDescriptor.h>
#include "IOAudioTypes.h"

extern "C" {
#include <sys/select.h>
}

class IOAudioDevice;

#define EDEN_AUDIO_MAX_USER_MAPS 16U

struct EdenAudioUserMapEntry {
    task_t        task;
    uint64_t      userAddr;
    uint32_t      direction;
    IOMemoryMap  *map;
};

class IOAudioEngine : public IOService {
    OSDeclareAbstractStructors(IOAudioEngine);

protected:
    IOAudioDevice *fAudioDevice;
    IOLock        *fEngineLock;
    int            fDevUnit;
    void          *fDevNode;
    uint32_t       fSampleRate;
    uint32_t       fChannels;
    uint32_t       fBitsPerSample;
    uint32_t       fSampleFormat;
    uint32_t       fBufferBytes;
    uint32_t       fPeriodBytes;
    uint32_t       fCapabilities;
    uint32_t       fRunningDirs;
    bool           fDevRegistered;

    /* kqueue / select period wakeup state */
    struct selinfo fSelInfo;
    IOSimpleLock  *fSelLock;
    uint64_t       fPeriodSeq;
    uint64_t       fSelectSeenSeq;
    uint64_t       fLastWakeupMach;

    /* Per-engine user DMA ring mappings */
    EdenAudioUserMapEntry fUserMaps[EDEN_AUDIO_MAX_USER_MAPS];

public:
    virtual bool init(OSDictionary *properties = NULL) override;
    virtual void free(void) override;
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;

    virtual bool initHardware(IOService *provider);
    virtual IOReturn performAudioEngineStart(uint32_t dirs) = 0;
    virtual IOReturn performAudioEngineStop(uint32_t dirs) = 0;
    virtual IOReturn performFormatChange(uint32_t sampleRate, uint32_t channels, uint32_t bitsPerSample);
    virtual IOReturn performFormatChangeEx(uint32_t sampleRate, uint32_t channels,
                                           uint32_t bitsPerSample, uint32_t sampleFormat);
    virtual IOReturn getHardwareInfo(eden_audio_info_t *outInfo);
    virtual IOReturn getHardwareStatus(eden_audio_status_t *outStatus) = 0;
    virtual IOReturn writePlaybackPCM(const void *data, size_t bytes, size_t *bytesWritten) = 0;
    virtual IOReturn readCapturePCM(void *data, size_t bytes, size_t *bytesRead) = 0;
    virtual IOReturn resetEngine(void);

    /* Zero-copy DMA ring mapping & commit hooks (overridden by subclasses) */
    virtual IOMemoryDescriptor *getRingMemoryDescriptor(uint32_t dir, uint32_t *outRingBytes,
                                                        uint32_t *outPeriodBytes);
    virtual IOReturn commitRingIO(uint32_t dir, uint32_t bytes, eden_audio_commit_t *outCommit);

    /* Called by driver workloop/ISR on each period completion */
    void notifyPeriodWakeup(uint32_t dirs, uint64_t hostTimeMach);
    uint64_t getPeriodSeq(void) const { return fPeriodSeq; }

    bool registerAudioDevNode(void);
    void unregisterAudioDevNode(void);
    int  getDevUnit(void) const { return fDevUnit; }

    void setDescription(const char *desc);
    void setSampleRate(uint32_t rate);
    void setFormatParams(uint32_t rate, uint32_t channels, uint32_t bits,
                         uint32_t bufferBytes, uint32_t periodBytes, uint32_t caps);
    void setSampleFormat(uint32_t sampleFormat);

    int handleDevOpen(int flags);
    int handleDevClose(int flags);
    int handleDevWrite(struct uio *uio, int ioflag);
    int handleDevRead(struct uio *uio, int ioflag);
    int handleDevSelect(int which, void *wql, struct proc *p);
    int handleDevIoctl(unsigned long cmd, caddr_t data, int fflag);

private:
    void releaseTaskMappings(task_t task);
    void releaseAllMappings(void);
};

#endif /* _EDEN_IOAUDIO_ENGINE_H_ */
