/* SPDX-License-Identifier: MPL-2.0 */
/*
 * IOAudioDevice.h -- Base audio device class for EdenOS IOAudioFamily.
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#ifndef _EDEN_IOAUDIO_DEVICE_H_
#define _EDEN_IOAUDIO_DEVICE_H_

#include <IOKit/IOService.h>
#include <IOKit/IOWorkLoop.h>
#include "IOAudioEngine.h"

class IOAudioDevice : public IOService {
    OSDeclareDefaultStructors(IOAudioDevice);

protected:
    IOWorkLoop *fWorkLoop;
    OSArray    *fAudioEngines;
    char        fDeviceName[64];
    char        fManufacturerName[64];

public:
    virtual bool init(OSDictionary *properties = NULL) override;
    virtual void free(void) override;
    virtual bool start(IOService *provider) override;
    virtual void stop(IOService *provider) override;

    virtual bool initHardware(IOService *provider);
    virtual IOWorkLoop *getWorkLoop(void) const override;

    virtual IOReturn activateAudioEngine(IOAudioEngine *audioEngine);
    virtual void deactivateAllAudioEngines(void);

    void setDeviceName(const char *name);
    void setManufacturerName(const char *name);
    const char *getDeviceName(void) const { return fDeviceName; }
    const char *getManufacturerName(void) const { return fManufacturerName; }
};

#endif /* _EDEN_IOAUDIO_DEVICE_H_ */
