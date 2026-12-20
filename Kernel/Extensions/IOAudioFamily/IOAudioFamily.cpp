/* SPDX-License-Identifier: MPL-2.0 */
/*
 * IOAudioFamily.cpp -- Clean-room MPL-2.0 IOAudioDevice & IOAudioEngine
 * implementation with multi-instance BSD /dev/edenaudio0..N + /dev/edenaudioctl,
 * zero-copy DMA ring mapping, kqueue/select period wakeups, ISR timestamps,
 * and 16/24/32-bit float PCM format negotiation.
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#include "IOAudioDevice.h"
#include "IOAudioEngine.h"

#include <IOKit/IOLib.h>
#include <libkern/OSAtomic.h>
#include <os/log.h>

extern "C" {
#include <kern/clock.h>
#include <kern/task.h>
#include <sys/conf.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/select.h>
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

#define EDEN_AUDIO_CTL_MINOR 255

static os_log_t gAudioLog = NULL;

/* Multi-instance engine registry */
static IOLock        *gRegistryLock = NULL;
static IOAudioEngine *gEngines[EDEN_AUDIO_MAX_DEVS];
static int            gAudioMajor   = -1;
static void          *gCtlDevNode   = NULL;
static uint32_t       gEngineCount  = 0;

static os_log_t audioLog(void)
{
    if (!gAudioLog) {
        gAudioLog = os_log_create("com.edenos.audio", "IOAudioFamily");
    }
    return gAudioLog ? gAudioLog : OS_LOG_DEFAULT;
}

static IOAudioEngine *lookupEngine(dev_t dev)
{
    int unit = minor(dev);
    if (unit < 0 || unit >= (int)EDEN_AUDIO_MAX_DEVS)
        return NULL;
    return gEngines[unit];
}

static void fillEnumDevices(eden_audio_enum_t *out)
{
    if (!out)
        return;
    out->count = 0;
    out->unit_mask = 0;
    if (gRegistryLock)
        IOLockLock(gRegistryLock);
    for (uint32_t i = 0; i < EDEN_AUDIO_MAX_DEVS; i++) {
        if (gEngines[i] != NULL) {
            out->count++;
            out->unit_mask |= (1U << i);
        }
    }
    if (gRegistryLock)
        IOLockUnlock(gRegistryLock);
}

/* ---- BSD cdevsw trampoline for /dev/edenaudio0..N & /dev/edenaudioctl ---- */

static int audio_cdev_open(dev_t dev, int flags, int devtype, struct proc *p)
{
    (void)devtype; (void)p;
    if (minor(dev) == EDEN_AUDIO_CTL_MINOR)
        return 0;
    IOAudioEngine *eng = lookupEngine(dev);
    if (!eng) return ENXIO;
    return eng->handleDevOpen(flags);
}

static int audio_cdev_close(dev_t dev, int flags, int devtype, struct proc *p)
{
    (void)devtype; (void)p;
    if (minor(dev) == EDEN_AUDIO_CTL_MINOR)
        return 0;
    IOAudioEngine *eng = lookupEngine(dev);
    if (!eng) return 0;
    return eng->handleDevClose(flags);
}

static int audio_cdev_read(dev_t dev, struct uio *uio, int ioflag)
{
    if (minor(dev) == EDEN_AUDIO_CTL_MINOR)
        return ENODEV;
    IOAudioEngine *eng = lookupEngine(dev);
    if (!eng) return ENXIO;
    return eng->handleDevRead(uio, ioflag);
}

static int audio_cdev_write(dev_t dev, struct uio *uio, int ioflag)
{
    if (minor(dev) == EDEN_AUDIO_CTL_MINOR)
        return ENODEV;
    IOAudioEngine *eng = lookupEngine(dev);
    if (!eng) return ENXIO;
    return eng->handleDevWrite(uio, ioflag);
}

static int audio_cdev_ioctl(dev_t dev, u_long cmd, caddr_t data, int fflag, struct proc *p)
{
    (void)p;
    if (minor(dev) == EDEN_AUDIO_CTL_MINOR) {
        if (cmd == EDEN_AUDIO_IOC_ENUM_DEVICES) {
            fillEnumDevices((eden_audio_enum_t *)data);
            return 0;
        }
        return ENOTTY;
    }
    IOAudioEngine *eng = lookupEngine(dev);
    if (!eng) return ENXIO;
    return eng->handleDevIoctl(cmd, data, fflag);
}

static int audio_cdev_select(dev_t dev, int which, void *wql, struct proc *p)
{
    if (minor(dev) == EDEN_AUDIO_CTL_MINOR)
        return 0;
    IOAudioEngine *eng = lookupEngine(dev);
    if (!eng) return 1;
    return eng->handleDevSelect(which, wql, p);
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
    audio_cdev_select,
    eno_mmap,
    eno_strat,
    eno_getc,
    eno_putc,
    0 /* d_type=0 + cdevsw_setkqueueok => kqueue routes via filt_specattach/d_select */
};

/* ========================================================================
 * IOAudioEngine
 * ======================================================================== */

OSDefineMetaClassAndAbstractStructors(IOAudioEngine, IOService);

bool IOAudioEngine::init(OSDictionary *properties)
{
    if (!IOService::init(properties))
        return false;

    fAudioDevice    = NULL;
    fEngineLock     = IOLockAlloc();
    fSelLock        = IOSimpleLockAlloc();
    fDevUnit        = -1;
    fDevNode        = NULL;
    fSampleRate     = 48000;
    fChannels       = 2;
    fBitsPerSample  = 16;
    fSampleFormat   = EDEN_AUDIO_FMT_PCM_INT;
    fBufferBytes    = 16384;
    fPeriodBytes    = 1024;
    fCapabilities   = EDEN_AUDIO_CAP_PLAYBACK | EDEN_AUDIO_CAP_CAPTURE |
                      EDEN_AUDIO_CAP_KQUEUE;
    fRunningDirs    = 0;
    fDevRegistered  = false;
    bzero(&fSelInfo, sizeof(fSelInfo));
    fPeriodSeq      = 0;
    fSelectSeenSeq  = 0;
    fLastWakeupMach = 0;
    bzero(fUserMaps, sizeof(fUserMaps));

    if (!fEngineLock || !fSelLock)
        return false;

    return true;
}

void IOAudioEngine::free(void)
{
    releaseAllMappings();
    unregisterAudioDevNode();
    if (fSelLock) {
        IOSimpleLockFree(fSelLock);
        fSelLock = NULL;
    }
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
    setProperty("IOAudioSampleFormat", fSampleFormat, 32);

    if (!registerAudioDevNode()) {
        os_log_error(audioLog(), "IOAudioEngine: failed to register /dev/edenaudioN");
        IOLog("IOAudioFamily: failed to register /dev/edenaudioN\n");
        return false;
    }

    registerService();
    os_log(audioLog(), "IOAudioEngine started: /dev/%s%d (%u Hz, %u ch, %u-bit, fmt=%u)",
           EDEN_AUDIO_DEV_PREFIX, fDevUnit, fSampleRate, fChannels, fBitsPerSample, fSampleFormat);
    IOLog("IOAudioFamily: /dev/%s%d ready (%u Hz, %u ch, %u-bit, buf=%u, per=%u, caps=0x%x)\n",
          EDEN_AUDIO_DEV_PREFIX, fDevUnit, fSampleRate, fChannels, fBitsPerSample,
          fBufferBytes, fPeriodBytes, fCapabilities);
    return true;
}

void IOAudioEngine::stop(IOService *provider)
{
    if (fRunningDirs != 0) {
        performAudioEngineStop(fRunningDirs);
        fRunningDirs = 0;
    }
    releaseAllMappings();
    unregisterAudioDevNode();
    IOService::stop(provider);
}

bool IOAudioEngine::registerAudioDevNode(void)
{
    if (fDevRegistered)
        return true;

    if (!gRegistryLock) {
        IOLock *lck = IOLockAlloc();
        if (!lck)
            return false;
        if (!OSCompareAndSwapPtr(NULL, lck, (void * volatile *)&gRegistryLock))
            IOLockFree(lck);
    }

    IOLockLock(gRegistryLock);

    if (gAudioMajor < 0) {
        gAudioMajor = cdevsw_add(-1, &gAudioCdevsw);
        if (gAudioMajor < 0) {
            IOLockUnlock(gRegistryLock);
            return false;
        }
        if (cdevsw_setkqueueok(gAudioMajor, &gAudioCdevsw, 0) != 0) {
            IOLog("IOAudioFamily: cdevsw_setkqueueok failed for major %d\n", gAudioMajor);
        }
        gCtlDevNode = devfs_make_node(makedev(gAudioMajor, EDEN_AUDIO_CTL_MINOR), DEVFS_CHAR,
                                      UID_ROOT, GID_WHEEL, 0666, "%s", EDEN_AUDIO_CTL_NAME);
    }

    int slot = -1;
    for (int i = 0; i < (int)EDEN_AUDIO_MAX_DEVS; i++) {
        if (gEngines[i] == NULL) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        IOLockUnlock(gRegistryLock);
        return false;
    }

    fDevNode = devfs_make_node(makedev(gAudioMajor, slot), DEVFS_CHAR,
                               UID_ROOT, GID_WHEEL, 0666, "%s%d",
                               EDEN_AUDIO_DEV_PREFIX, slot);
    if (!fDevNode) {
        IOLockUnlock(gRegistryLock);
        return false;
    }

    gEngines[slot] = this;
    gEngineCount++;
    fDevUnit = slot;
    fDevRegistered = true;
    setProperty("IOAudioDeviceUnit", (uint64_t)slot, 32);

    IOLockUnlock(gRegistryLock);
    return true;
}

void IOAudioEngine::unregisterAudioDevNode(void)
{
    if (!fDevRegistered)
        return;

    if (gRegistryLock)
        IOLockLock(gRegistryLock);

    if (fDevUnit >= 0 && fDevUnit < (int)EDEN_AUDIO_MAX_DEVS && gEngines[fDevUnit] == this) {
        gEngines[fDevUnit] = NULL;
        if (gEngineCount > 0)
            gEngineCount--;
    }
    if (fDevNode) {
        devfs_remove(fDevNode);
        fDevNode = NULL;
    }
    if (gEngineCount == 0 && gAudioMajor >= 0) {
        if (gCtlDevNode) {
            devfs_remove(gCtlDevNode);
            gCtlDevNode = NULL;
        }
        cdevsw_remove(gAudioMajor, &gAudioCdevsw);
        gAudioMajor = -1;
    }
    fDevUnit = -1;
    fDevRegistered = false;

    if (gRegistryLock)
        IOLockUnlock(gRegistryLock);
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

void IOAudioEngine::setSampleFormat(uint32_t sampleFormat)
{
    fSampleFormat = sampleFormat;
    setProperty("IOAudioSampleFormat", sampleFormat, 32);
}

void IOAudioEngine::setFormatParams(uint32_t rate, uint32_t channels, uint32_t bits,
                                    uint32_t bufferBytes, uint32_t periodBytes, uint32_t caps)
{
    fSampleRate    = rate;
    fChannels      = channels;
    fBitsPerSample = bits;
    fBufferBytes   = bufferBytes;
    fPeriodBytes   = periodBytes;
    fCapabilities  = caps | EDEN_AUDIO_CAP_KQUEUE;
}

static bool isValidSampleRate(uint32_t r)
{
    switch (r) {
        case 8000: case 11025: case 16000: case 22050:
        case 32000: case 44100: case 48000: case 88200:
        case 96000: case 176400: case 192000:
            return true;
        default:
            return false;
    }
}

IOReturn IOAudioEngine::performFormatChange(uint32_t sampleRate, uint32_t channels, uint32_t bitsPerSample)
{
    return performFormatChangeEx(sampleRate, channels, bitsPerSample, EDEN_AUDIO_FMT_PCM_INT);
}

IOReturn IOAudioEngine::performFormatChangeEx(uint32_t sampleRate, uint32_t channels,
                                              uint32_t bitsPerSample, uint32_t sampleFormat)
{
    if (!isValidSampleRate(sampleRate))
        return kIOReturnUnsupported;
    if (channels < 1 || channels > 8)
        return kIOReturnUnsupported;
    if (sampleFormat == EDEN_AUDIO_FMT_FLOAT32) {
        if (bitsPerSample != 32)
            return kIOReturnUnsupported;
    } else if (sampleFormat == EDEN_AUDIO_FMT_PCM_INT) {
        if (bitsPerSample != 16 && bitsPerSample != 24 && bitsPerSample != 32)
            return kIOReturnUnsupported;
    } else {
        return kIOReturnUnsupported;
    }

    fSampleRate    = sampleRate;
    fChannels      = channels;
    fBitsPerSample = bitsPerSample;
    fSampleFormat  = sampleFormat;
    setProperty("IOAudioSampleRate", fSampleRate, 32);
    setProperty("IOAudioChannels", fChannels, 32);
    setProperty("IOAudioBitsPerSample", fBitsPerSample, 32);
    setProperty("IOAudioSampleFormat", fSampleFormat, 32);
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

IOMemoryDescriptor *IOAudioEngine::getRingMemoryDescriptor(uint32_t dir, uint32_t *outRingBytes,
                                                           uint32_t *outPeriodBytes)
{
    (void)dir;
    if (outRingBytes) *outRingBytes = fBufferBytes;
    if (outPeriodBytes) *outPeriodBytes = fPeriodBytes;
    return NULL;
}

IOReturn IOAudioEngine::commitRingIO(uint32_t dir, uint32_t bytes, eden_audio_commit_t *outCommit)
{
    (void)dir; (void)bytes; (void)outCommit;
    return kIOReturnUnsupported;
}

void IOAudioEngine::notifyPeriodWakeup(uint32_t dirs, uint64_t hostTimeMach)
{
    (void)dirs;
    if (hostTimeMach == 0)
        hostTimeMach = mach_absolute_time();

    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fSelLock);
    fPeriodSeq++;
    fLastWakeupMach = hostTimeMach;
    IOSimpleLockUnlockEnableInterrupt(fSelLock, istate);

    /* Safe to call from IOWorkLoop / IOInterruptEventSource context */
    selwakeup(&fSelInfo);
}

void IOAudioEngine::releaseTaskMappings(task_t task)
{
    IOLockLock(fEngineLock);
    for (uint32_t i = 0; i < EDEN_AUDIO_MAX_USER_MAPS; i++) {
        if (fUserMaps[i].map != NULL && fUserMaps[i].task == task) {
            fUserMaps[i].map->release();
            bzero(&fUserMaps[i], sizeof(fUserMaps[i]));
        }
    }
    IOLockUnlock(fEngineLock);
}

void IOAudioEngine::releaseAllMappings(void)
{
    if (!fEngineLock)
        return;
    IOLockLock(fEngineLock);
    for (uint32_t i = 0; i < EDEN_AUDIO_MAX_USER_MAPS; i++) {
        if (fUserMaps[i].map != NULL) {
            fUserMaps[i].map->release();
            bzero(&fUserMaps[i], sizeof(fUserMaps[i]));
        }
    }
    IOLockUnlock(fEngineLock);
}

int IOAudioEngine::handleDevOpen(int flags)
{
    (void)flags;
    return 0;
}

int IOAudioEngine::handleDevClose(int flags)
{
    (void)flags;
    releaseTaskMappings(current_task());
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

int IOAudioEngine::handleDevSelect(int which, void *wql, struct proc *p)
{
    int ready = 0;
    IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fSelLock);
    if (which == FREAD) {
        if (fPeriodSeq > fSelectSeenSeq) {
            ready = 1;
        }
    } else if (which == FWRITE) {
        ready = 1;
    }
    IOSimpleLockUnlockEnableInterrupt(fSelLock, istate);

    if (!ready && which == FREAD) {
        selrecord(p, &fSelInfo, wql);
    }
    return ready;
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
            bzero(st, sizeof(*st));
            kr = getHardwareStatus(st);
            if (kr != kIOReturnSuccess)
                return EIO;
            IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fSelLock);
            st->period_seq = fPeriodSeq;
            fSelectSeenSeq = fPeriodSeq;
            IOSimpleLockUnlockEnableInterrupt(fSelLock, istate);
            st->sample_format = fSampleFormat;
            return 0;
        }
        case EDEN_AUDIO_IOC_GET_STATUS_V1: {
            eden_audio_status_t full;
            bzero(&full, sizeof(full));
            kr = getHardwareStatus(&full);
            if (kr != kIOReturnSuccess)
                return EIO;
            eden_audio_status_v1_t *v1 = (eden_audio_status_v1_t *)data;
            v1->play_lpib          = full.play_lpib;
            v1->play_write_pos     = full.play_write_pos;
            v1->play_total_bytes   = full.play_total_bytes;
            v1->play_written_bytes = full.play_written_bytes;
            v1->play_irq_count     = full.play_irq_count;
            v1->cap_lpib           = full.cap_lpib;
            v1->cap_read_pos       = full.cap_read_pos;
            v1->cap_total_bytes    = full.cap_total_bytes;
            v1->cap_irq_count      = full.cap_irq_count;
            v1->running_dirs       = full.running_dirs;
            v1->reserved           = 0;
            return 0;
        }
        case EDEN_AUDIO_IOC_SET_FORMAT: {
            eden_audio_format_t *fmt = (eden_audio_format_t *)data;
            IOLockLock(fEngineLock);
            kr = performFormatChangeEx(fmt->sample_rate, fmt->channels,
                                       fmt->bits_per_sample, fmt->sample_format);
            if (kr == kIOReturnSuccess) {
                fmt->sample_rate     = fSampleRate;
                fmt->channels        = fChannels;
                fmt->bits_per_sample = fBitsPerSample;
                fmt->sample_format   = fSampleFormat;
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
        case EDEN_AUDIO_IOC_MAP_RING: {
            eden_audio_ring_map_t *req = (eden_audio_ring_map_t *)data;
            uint32_t dir = req->direction ? req->direction : EDEN_AUDIO_DIR_PLAYBACK;
            uint32_t ringBytes = 0, periodBytes = 0;
            IOMemoryDescriptor *desc = getRingMemoryDescriptor(dir, &ringBytes, &periodBytes);
            if (!desc)
                return ENODEV;

            task_t task = current_task();
            IOLockLock(fEngineLock);
            int slot = -1;
            for (uint32_t i = 0; i < EDEN_AUDIO_MAX_USER_MAPS; i++) {
                if (fUserMaps[i].map == NULL) {
                    slot = (int)i;
                    break;
                }
            }
            if (slot < 0) {
                IOLockUnlock(fEngineLock);
                return ENOMEM;
            }

            IOMemoryMap *umap = desc->createMappingInTask(task, 0, kIOMapAnywhere);
            if (!umap) {
                IOLockUnlock(fEngineLock);
                return ENOMEM;
            }
            fUserMaps[slot].task      = task;
            fUserMaps[slot].userAddr  = (uint64_t)umap->getAddress();
            fUserMaps[slot].direction = dir;
            fUserMaps[slot].map       = umap;

            req->user_addr    = fUserMaps[slot].userAddr;
            req->size_bytes   = (uint64_t)umap->getLength();
            req->ring_bytes   = ringBytes ? ringBytes : fBufferBytes;
            req->period_bytes = periodBytes ? periodBytes : fPeriodBytes;
            IOLockUnlock(fEngineLock);
            return 0;
        }
        case EDEN_AUDIO_IOC_UNMAP_RING: {
            eden_audio_ring_map_t *req = (eden_audio_ring_map_t *)data;
            task_t task = current_task();
            IOLockLock(fEngineLock);
            int found = 0;
            for (uint32_t i = 0; i < EDEN_AUDIO_MAX_USER_MAPS; i++) {
                if (fUserMaps[i].map != NULL && fUserMaps[i].task == task &&
                    (req->user_addr == 0 || fUserMaps[i].userAddr == req->user_addr)) {
                    fUserMaps[i].map->release();
                    bzero(&fUserMaps[i], sizeof(fUserMaps[i]));
                    found = 1;
                    if (req->user_addr != 0)
                        break;
                }
            }
            IOLockUnlock(fEngineLock);
            return found ? 0 : EINVAL;
        }
        case EDEN_AUDIO_IOC_COMMIT: {
            eden_audio_commit_t *c = (eden_audio_commit_t *)data;
            kr = commitRingIO(c->direction, c->bytes, c);
            if (kr != kIOReturnSuccess)
                return EIO;
            IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fSelLock);
            c->period_seq = fPeriodSeq;
            fSelectSeenSeq = fPeriodSeq;
            IOSimpleLockUnlockEnableInterrupt(fSelLock, istate);
            return 0;
        }
        case EDEN_AUDIO_IOC_ENUM_DEVICES: {
            fillEnumDevices((eden_audio_enum_t *)data);
            return 0;
        }
        case EDEN_AUDIO_IOC_ACK_PERIOD: {
            uint64_t *seqOut = (uint64_t *)data;
            IOInterruptState istate = IOSimpleLockLockDisableInterrupt(fSelLock);
            *seqOut = fPeriodSeq;
            fSelectSeenSeq = fPeriodSeq;
            IOSimpleLockUnlockEnableInterrupt(fSelLock, istate);
            return 0;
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
