/* SPDX-License-Identifier: MPL-2.0 */
/*
 * IOAudioFamily.cpp -- Clean-room MPL-2.0 IOAudioDevice & IOAudioEngine
 * implementation with BSD /dev/edenaudio0 character device interface
 * and os_log diagnostics.
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#include "IOAudioDevice.h"
#include "IOAudioEngine.h"

#include <IOKit/IOLib.h>
#include <libkern/OSAtomic.h>
#include <os/log.h>

extern "C" {
#include <sys/conf.h>
#include <sys/errno.h>
#include <sys/systm.h>
#include <sys/uio.h>
#include <miscfs/devfs/devfs.h>
}

#ifndef UID_ROOT
#define UID_ROOT 0
#endif
#ifndef GID_WHEEL
#define GID_WHEEL 0
#endif

static os_log_t gAudioLog = NULL;
static IOAudioEngine *gPrimaryEngine = NULL;

static os_log_t audioLog(void)
{
    if (!gAudioLog) {
        gAudioLog = os_log_create("com.edenos.audio", "IOAudioFamily");
    }
    return gAudioLog ? gAudioLog : OS_LOG_DEFAULT;
}

/* ---- BSD cdevsw trampoline for /dev/edenaudio0 ---- */

static int audio_cdev_open(dev_t dev, int flags, int devtype, struct proc *p)
{
    (void)dev; (void)devtype; (void)p;
    IOAudioEngine *eng = gPrimaryEngine;
    if (!eng) return ENXIO;
    return eng->handleDevOpen(flags);
}

static int audio_cdev_close(dev_t dev, int flags, int devtype, struct proc *p)
{
    (void)dev; (void)devtype; (void)p;
    IOAudioEngine *eng = gPrimaryEngine;
    if (!eng) return 0;
    return eng->handleDevClose(flags);
}

static int audio_cdev_read(dev_t dev, struct uio *uio, int ioflag)
{
    (void)dev;
    IOAudioEngine *eng = gPrimaryEngine;
    if (!eng) return ENXIO;
    return eng->handleDevRead(uio, ioflag);
}

static int audio_cdev_write(dev_t dev, struct uio *uio, int ioflag)
{
    (void)dev;
    IOAudioEngine *eng = gPrimaryEngine;
    if (!eng) return ENXIO;
    return eng->handleDevWrite(uio, ioflag);
}

static int audio_cdev_ioctl(dev_t dev, u_long cmd, caddr_t data, int fflag, struct proc *p)
{
    (void)dev; (void)p;
    IOAudioEngine *eng = gPrimaryEngine;
    if (!eng) return ENXIO;
    return eng->handleDevIoctl(cmd, data, fflag);
}

static struct cdevsw gAudioCdevsw = {
    audio_cdev_open,
    audio_cdev_close,
    audio_cdev_read,
    audio_cdev_write,
    audio_cdev_ioctl,
    eno_stop,
    eno_reset,
    0,
    eno_select,
    eno_mmap,
    eno_strat,
    eno_getc,
    eno_putc,
    D_TTY
};

/* ========================================================================
 * IOAudioEngine
 * ======================================================================== */

OSDefineMetaClassAndAbstractStructors(IOAudioEngine, IOService);

bool IOAudioEngine::init(OSDictionary *properties)
{
    if (!IOService::init(properties))
        return false;

    fAudioDevice   = NULL;
    fEngineLock    = IOLockAlloc();
    fDevMajor      = -1;
    fDevNode       = NULL;
    fSampleRate    = 48000;
    fChannels      = 2;
    fBitsPerSample = 16;
    fBufferBytes   = 65536;
    fPeriodBytes   = 4096;
    fCapabilities  = EDEN_AUDIO_CAP_PLAYBACK | EDEN_AUDIO_CAP_CAPTURE;
    fRunningDirs   = 0;
    fDevRegistered = false;

    if (!fEngineLock)
        return false;

    return true;
}

void IOAudioEngine::free(void)
{
    unregisterAudioDevNode();
    if (fEngineLock) {
        IOLockFree(fEngineLock);
        fEngineLock = NULL;
    }
    IOService::free();
}

bool IOAudioEngine::initHardware(IOService *provider)
{
    (void)provider;
    return true;
}

bool IOAudioEngine::start(IOService *provider)
{
    if (!IOService::start(provider))
        return false;

    fAudioDevice = OSDynamicCast(IOAudioDevice, provider);
    if (!initHardware(provider)) {
        os_log_error(audioLog(), "IOAudioEngine::initHardware failed");
        IOLog("IOAudioFamily: IOAudioEngine::initHardware failed\n");
        return false;
    }

    setProperty("IOAudioSampleRate", fSampleRate, 32);
    setProperty("IOAudioChannels", fChannels, 32);
    setProperty("IOAudioBitsPerSample", fBitsPerSample, 32);

    if (!registerAudioDevNode()) {
        os_log_error(audioLog(), "IOAudioEngine: failed to register /dev/%s", EDEN_AUDIO_DEV_NAME);
        IOLog("IOAudioFamily: failed to register /dev/%s\n", EDEN_AUDIO_DEV_NAME);
        return false;
    }

    registerService();
    os_log(audioLog(), "IOAudioEngine started: /dev/%s (%u Hz, %u ch, %u-bit)",
           EDEN_AUDIO_DEV_NAME, fSampleRate, fChannels, fBitsPerSample);
    IOLog("IOAudioFamily: /dev/%s ready (%u Hz, %u ch, %u-bit, buf=%u)\n",
          EDEN_AUDIO_DEV_NAME, fSampleRate, fChannels, fBitsPerSample, fBufferBytes);
    return true;
}

void IOAudioEngine::stop(IOService *provider)
{
    if (fRunningDirs != 0) {
        performAudioEngineStop(fRunningDirs);
        fRunningDirs = 0;
    }
    unregisterAudioDevNode();
    IOService::stop(provider);
}

bool IOAudioEngine::registerAudioDevNode(void)
{
    if (fDevRegistered)
        return true;
    if (gPrimaryEngine != NULL && gPrimaryEngine != this)
        return true;

    fDevMajor = cdevsw_add(-1, &gAudioCdevsw);
    if (fDevMajor < 0)
        return false;

    fDevNode = devfs_make_node(makedev(fDevMajor, 0), DEVFS_CHAR,
                               UID_ROOT, GID_WHEEL, 0666, EDEN_AUDIO_DEV_NAME);
    if (!fDevNode) {
        cdevsw_remove(fDevMajor, &gAudioCdevsw);
        fDevMajor = -1;
        return false;
    }

    gPrimaryEngine = this;
    fDevRegistered = true;
    return true;
}

void IOAudioEngine::unregisterAudioDevNode(void)
{
    if (!fDevRegistered)
        return;
    if (gPrimaryEngine == this)
        gPrimaryEngine = NULL;
    if (fDevNode) {
        devfs_remove(fDevNode);
        fDevNode = NULL;
    }
    if (fDevMajor >= 0) {
        cdevsw_remove(fDevMajor, &gAudioCdevsw);
        fDevMajor = -1;
    }
    fDevRegistered = false;
}

void IOAudioEngine::setDescription(const char *desc)
{
    if (desc)
        setProperty("IOAudioEngineDescription", desc);
}

void IOAudioEngine::setSampleRate(uint32_t rate)
{
    fSampleRate = rate;
    setProperty("IOAudioSampleRate", rate, 32);
}

void IOAudioEngine::setFormatParams(uint32_t rate, uint32_t channels, uint32_t bits,
                                    uint32_t bufferBytes, uint32_t periodBytes, uint32_t caps)
{
    fSampleRate    = rate;
    fChannels      = channels;
    fBitsPerSample = bits;
    fBufferBytes   = bufferBytes;
    fPeriodBytes   = periodBytes;
    fCapabilities  = caps;
}

IOReturn IOAudioEngine::performFormatChange(uint32_t sampleRate, uint32_t channels, uint32_t bitsPerSample)
{
    if (channels != 2 || bitsPerSample != 16)
        return kIOReturnUnsupported;
    if (sampleRate != 44100 && sampleRate != 48000 && sampleRate != 96000)
        return kIOReturnUnsupported;
    fSampleRate    = sampleRate;
    fChannels      = channels;
    fBitsPerSample = bitsPerSample;
    return kIOReturnSuccess;
}

IOReturn IOAudioEngine::getHardwareInfo(eden_audio_info_t *outInfo)
{
    if (!outInfo)
        return kIOReturnBadArgument;
    bzero(outInfo, sizeof(*outInfo));
    if (fAudioDevice) {
        strlcpy(outInfo->name, fAudioDevice->getDeviceName(), sizeof(outInfo->name));
        strlcpy(outInfo->manufacturer, fAudioDevice->getManufacturerName(), sizeof(outInfo->manufacturer));
    } else {
        strlcpy(outInfo->name, "EdenOS Audio", sizeof(outInfo->name));
        strlcpy(outInfo->manufacturer, "EdenOS", sizeof(outInfo->manufacturer));
    }
    outInfo->sample_rate     = fSampleRate;
    outInfo->channels        = fChannels;
    outInfo->bits_per_sample = fBitsPerSample;
    outInfo->buffer_bytes    = fBufferBytes;
    outInfo->period_bytes    = fPeriodBytes;
    outInfo->capabilities    = fCapabilities;
    outInfo->active_dirs     = fRunningDirs;
    return kIOReturnSuccess;
}

IOReturn IOAudioEngine::resetEngine(void)
{
    if (fRunningDirs != 0) {
        performAudioEngineStop(fRunningDirs);
        fRunningDirs = 0;
    }
    return kIOReturnSuccess;
}

int IOAudioEngine::handleDevOpen(int flags)
{
    (void)flags;
    return 0;
}

int IOAudioEngine::handleDevClose(int flags)
{
    (void)flags;
    return 0;
}

int IOAudioEngine::handleDevWrite(struct uio *uio, int ioflag)
{
    (void)ioflag;
    if (!uio)
        return EINVAL;

    uint8_t kbuf[4096];
    while (uio_resid(uio) > 0) {
        user_ssize_t resid = uio_resid(uio);
        size_t chunk = (resid > (user_ssize_t)sizeof(kbuf)) ? sizeof(kbuf) : (size_t)resid;
        int err = uiomove((caddr_t)kbuf, (int)chunk, uio);
        if (err != 0)
            return err;

        size_t written = 0;
        IOReturn kr = writePlaybackPCM(kbuf, chunk, &written);
        if (kr != kIOReturnSuccess)
            return EIO;
    }
    return 0;
}

int IOAudioEngine::handleDevRead(struct uio *uio, int ioflag)
{
    (void)ioflag;
    if (!uio)
        return EINVAL;

    uint8_t kbuf[4096];
    while (uio_resid(uio) > 0) {
        user_ssize_t resid = uio_resid(uio);
        size_t chunk = (resid > (user_ssize_t)sizeof(kbuf)) ? sizeof(kbuf) : (size_t)resid;
        size_t got = 0;
        IOReturn kr = readCapturePCM(kbuf, chunk, &got);
        if (kr != kIOReturnSuccess)
            return EIO;
        if (got == 0)
            break;
        int err = uiomove((caddr_t)kbuf, (int)got, uio);
        if (err != 0)
            return err;
        if (got < chunk)
            break;
    }
    return 0;
}

int IOAudioEngine::handleDevIoctl(unsigned long cmd, caddr_t data, int fflag)
{
    (void)fflag;
    IOReturn kr = kIOReturnSuccess;

    switch (cmd) {
        case EDEN_AUDIO_IOC_GET_INFO: {
            eden_audio_info_t *info = (eden_audio_info_t *)data;
            kr = getHardwareInfo(info);
            return (kr == kIOReturnSuccess) ? 0 : EIO;
        }
        case EDEN_AUDIO_IOC_GET_STATUS: {
            eden_audio_status_t *st = (eden_audio_status_t *)data;
            kr = getHardwareStatus(st);
            return (kr == kIOReturnSuccess) ? 0 : EIO;
        }
        case EDEN_AUDIO_IOC_SET_FORMAT: {
            eden_audio_format_t *fmt = (eden_audio_format_t *)data;
            IOLockLock(fEngineLock);
            kr = performFormatChange(fmt->sample_rate, fmt->channels, fmt->bits_per_sample);
            if (kr == kIOReturnSuccess) {
                fmt->sample_rate     = fSampleRate;
                fmt->channels        = fChannels;
                fmt->bits_per_sample = fBitsPerSample;
            }
            IOLockUnlock(fEngineLock);
            return (kr == kIOReturnSuccess) ? 0 : EINVAL;
        }
        case EDEN_AUDIO_IOC_START: {
            uint32_t dirs = *(const uint32_t *)data;
            if (dirs == 0) dirs = EDEN_AUDIO_DIR_PLAYBACK;
            IOLockLock(fEngineLock);
            kr = performAudioEngineStart(dirs);
            if (kr == kIOReturnSuccess)
                fRunningDirs |= dirs;
            IOLockUnlock(fEngineLock);
            return (kr == kIOReturnSuccess) ? 0 : EIO;
        }
        case EDEN_AUDIO_IOC_STOP: {
            uint32_t dirs = *(const uint32_t *)data;
            if (dirs == 0) dirs = EDEN_AUDIO_DIR_PLAYBACK | EDEN_AUDIO_DIR_CAPTURE;
            IOLockLock(fEngineLock);
            kr = performAudioEngineStop(dirs);
            fRunningDirs &= ~dirs;
            IOLockUnlock(fEngineLock);
            return (kr == kIOReturnSuccess) ? 0 : EIO;
        }
        case EDEN_AUDIO_IOC_RESET: {
            IOLockLock(fEngineLock);
            kr = resetEngine();
            IOLockUnlock(fEngineLock);
            return (kr == kIOReturnSuccess) ? 0 : EIO;
        }
        default:
            return ENOTTY;
    }
}

/* ========================================================================
 * IOAudioDevice
 * ======================================================================== */

OSDefineMetaClassAndStructors(IOAudioDevice, IOService);

bool IOAudioDevice::init(OSDictionary *properties)
{
    if (!IOService::init(properties))
        return false;

    fWorkLoop     = NULL;
    fAudioEngines = OSArray::withCapacity(2);
    strlcpy(fDeviceName, "EdenOS Audio Device", sizeof(fDeviceName));
    strlcpy(fManufacturerName, "EdenOS", sizeof(fManufacturerName));
    return (fAudioEngines != NULL);
}

void IOAudioDevice::free(void)
{
    if (fAudioEngines) {
        fAudioEngines->release();
        fAudioEngines = NULL;
    }
    if (fWorkLoop) {
        fWorkLoop->release();
        fWorkLoop = NULL;
    }
    IOService::free();
}

IOWorkLoop *IOAudioDevice::getWorkLoop(void) const
{
    return fWorkLoop;
}

void IOAudioDevice::setDeviceName(const char *name)
{
    if (name) {
        strlcpy(fDeviceName, name, sizeof(fDeviceName));
        setProperty("IOAudioDeviceName", name);
    }
}

void IOAudioDevice::setManufacturerName(const char *name)
{
    if (name) {
        strlcpy(fManufacturerName, name, sizeof(fManufacturerName));
        setProperty("IOAudioDeviceManufacturerName", name);
    }
}

bool IOAudioDevice::initHardware(IOService *provider)
{
    (void)provider;
    return true;
}

bool IOAudioDevice::start(IOService *provider)
{
    if (!IOService::start(provider))
        return false;

    fWorkLoop = IOWorkLoop::workLoop();
    if (!fWorkLoop)
        return false;

    if (!initHardware(provider)) {
        os_log_error(audioLog(), "IOAudioDevice::initHardware failed");
        IOLog("IOAudioFamily: IOAudioDevice::initHardware failed\n");
        return false;
    }

    registerService();
    os_log(audioLog(), "IOAudioDevice started: %s (%s)", fDeviceName, fManufacturerName);
    return true;
}

void IOAudioDevice::stop(IOService *provider)
{
    deactivateAllAudioEngines();
    IOService::stop(provider);
}

IOReturn IOAudioDevice::activateAudioEngine(IOAudioEngine *audioEngine)
{
    if (!audioEngine)
        return kIOReturnBadArgument;

    if (!audioEngine->attach(this))
        return kIOReturnError;

    if (!audioEngine->start(this)) {
        audioEngine->detach(this);
        return kIOReturnError;
    }

    if (fAudioEngines)
        fAudioEngines->setObject(audioEngine);
    return kIOReturnSuccess;
}

void IOAudioDevice::deactivateAllAudioEngines(void)
{
    if (!fAudioEngines)
        return;

    unsigned int count = fAudioEngines->getCount();
    for (unsigned int i = 0; i < count; i++) {
        IOAudioEngine *eng = OSDynamicCast(IOAudioEngine, fAudioEngines->getObject(i));
        if (eng) {
            eng->stop(this);
            eng->detach(this);
        }
    }
    fAudioEngines->flushCollection();
}
