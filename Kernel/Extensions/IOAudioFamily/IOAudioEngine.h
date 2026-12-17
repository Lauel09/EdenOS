/* SPDX-License-Identifier: MPL-2.0 */
/*
 * IOAudioEngine.h -- Base audio engine class for EdenOS IOAudioFamily.
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#ifndef _EDEN_IOAUDIO_ENGINE_H_
#define _EDEN_IOAUDIO_ENGINE_H_

#include <IOKit/IOService.h>
#include <IOKit/IOLocks.h>
#include "IOAudioTypes.h"

class IOAudioDevice;

class IOAudioEngine : public IOService {
    OSDeclareAbstractStructors(IOAudioEngine);

protected:
    IOAudioDevice *fAudioDevice;
    IOLock        *fEngineLock;
    int            fDevMajor;
    void          *fDevNode;
    uint32_t       fSampleRate;
    uint32_t       fChannels;
    uint32_t       fBitsPerSample;
    uint32_t       fBufferBytes;
    uint32_t       fPeriodBytes;
    uint32_t       fCapabilities;
    uint32_t       fRunningDirs;
    bool           fDevRegistered;

public:
    virtual bool init(OSDictionary *properties = NULL) override;
    virtual void free(void) override;
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;

    virtual bool initHardware(IOService *provider);
    virtual IOReturn performAudioEngineStart(uint32_t dirs) = 0;
    virtual IOReturn performAudioEngineStop(uint32_t dirs) = 0;
    virtual IOReturn performFormatChange(uint32_t sampleRate, uint32_t channels, uint32_t bitsPerSample);
    virtual IOReturn getHardwareInfo(eden_audio_info_t *outInfo);
    virtual IOReturn getHardwareStatus(eden_audio_status_t *outStatus) = 0;
    virtual IOReturn writePlaybackPCM(const void *data, size_t bytes, size_t *bytesWritten) = 0;
    virtual IOReturn readCapturePCM(void *data, size_t bytes, size_t *bytesRead) = 0;
    virtual IOReturn resetEngine(void);

    bool registerAudioDevNode(void);
    void unregisterAudioDevNode(void);

    void setDescription(const char *desc);
    void setSampleRate(uint32_t rate);
    void setFormatParams(uint32_t rate, uint32_t channels, uint32_t bits,
                         uint32_t bufferBytes, uint32_t periodBytes, uint32_t caps);

    int handleDevOpen(int flags);
    int handleDevClose(int flags);
    int handleDevWrite(struct uio *uio, int ioflag);
    int handleDevRead(struct uio *uio, int ioflag);
    int handleDevIoctl(unsigned long cmd, caddr_t data, int fflag);
};

#endif /* _EDEN_IOAUDIO_ENGINE_H_ */
