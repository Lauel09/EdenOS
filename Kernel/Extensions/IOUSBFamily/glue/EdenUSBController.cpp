/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <libkern/OSAtomic.h>

#include "EdenUSBController.h"

OSDefineMetaClassAndStructors(EdenUSBController, IOService);

/* The FreeBSD device tree is shared: one attach or detach at a time. */
static IOLock *gStackLock;

static IOLock *
stackLock(void)
{
    if (gStackLock == NULL) {
        IOLock *lock = IOLockAlloc();

        if (lock != NULL && !OSCompareAndSwapPtr(NULL, lock, &gStackLock))
            IOLockFree(lock);
    }
    return gStackLock;
}

bool
EdenUSBController::start(IOService *provider)
{
    if (!IOService::start(provider))
        return false;

    fProvider = OSDynamicCast(IOPCIDevice, provider);
    if (fProvider == NULL || !fProvider->open(this) || stackLock() == NULL) {
        IOService::stop(provider);
        return false;
    }
    fProvider->setMemoryEnable(true);
    fProvider->setBusMasterEnable(true);

    /* Devices are published below the bus, from the explore thread. */
    fBus = OSTypeAlloc(IOUSBControllerV2);
    if (fBus == NULL || !fBus->init() || !fBus->attach(this) || !fBus->start(this)) {
        OSSafeReleaseNULL(fBus);
        fProvider->close(this);
        IOService::stop(provider);
        return false;
    }

    fHardware.ctx = this;
    fHardware.config_read = &EdenUSBController::configRead;
    fHardware.config_write = &EdenUSBController::configWrite;
    fHardware.bar_map = &EdenUSBController::barMap;
    fHardware.phys_map = &EdenUSBController::physMap;
    fHardware.bridge_window = &EdenUSBController::bridgeWindow;
    fHardware.irq_set = &EdenUSBController::irqSet;

    IOLockLock(gStackLock);
    eden_usb_stack_init();
    fController = eden_usb_controller_attach(&fHardware);
    IOLockUnlock(gStackLock);

    if (fController == NULL) {
        IOLog("IOUSBFamily: xHCI attach failed\n");
        fBus->terminate();
        OSSafeReleaseNULL(fBus);
        releaseResources();
        fProvider->close(this);
        IOService::stop(provider);
        return false;
    }
    registerService();
    return true;
}

void
EdenUSBController::stop(IOService *provider)
{
    if (fController != NULL) {
        IOLockLock(gStackLock);
        int error = eden_usb_controller_detach(fController);
        IOLockUnlock(gStackLock);
        if (error != 0) {
            /* The driver still uses the registers: keep them mapped. */
            IOLog("IOUSBFamily: xHCI detach failed (%d)\n", error);
            IOService::stop(provider);
            return;
        }
        fController = NULL;
        if (fBus != NULL) {
            fBus->terminate();
            OSSafeReleaseNULL(fBus);
        }
        releaseResources();
        fProvider->close(this);
    }
    IOService::stop(provider);
}

void
EdenUSBController::free()
{
    OSSafeReleaseNULL(fBus);
    IOService::free();
}

void
EdenUSBController::releaseResources(void)
{
    (void)irqSet(this, NULL, NULL);
    fProvider->setBusMasterEnable(false);
    for (int i = 0; i < kMaxBars; i++)
        OSSafeReleaseNULL(fMaps[i]);
}

uint32_t
EdenUSBController::configRead(void *ctx, int reg, int width)
{
    IOPCIDevice *pci = static_cast<EdenUSBController *>(ctx)->fProvider;

    if (width == 1)
        return pci->configRead8((UInt8)reg);
    if (width == 2)
        return pci->configRead16((UInt8)reg);
    return pci->configRead32((UInt8)reg);
}

void
EdenUSBController::configWrite(void *ctx, int reg, uint32_t val, int width)
{
    IOPCIDevice *pci = static_cast<EdenUSBController *>(ctx)->fProvider;

    if (width == 1)
        pci->configWrite8((UInt8)reg, (UInt8)val);
    else if (width == 2)
        pci->configWrite16((UInt8)reg, (UInt16)val);
    else
        pci->configWrite32((UInt8)reg, val);
}

int
EdenUSBController::barMap(void *ctx, int reg, volatile uint8_t **base, size_t *size)
{
    EdenUSBController *self = static_cast<EdenUSBController *>(ctx);

    for (int i = 0; i < kMaxBars; i++) {
        if (self->fMaps[i] != NULL)
            continue;
        IOMemoryMap *map = self->fProvider->mapDeviceMemoryWithRegister((UInt8)reg);
        if (map == NULL)
            return 1;
        self->fMaps[i] = map;
        *base = reinterpret_cast<volatile uint8_t *>(map->getVirtualAddress());
        *size = (size_t)map->getLength();
        return 0;
    }
    return 1;
}

int
EdenUSBController::physMap(void *ctx, uint64_t pa, size_t size, volatile uint8_t **base)
{
    EdenUSBController *self = static_cast<EdenUSBController *>(ctx);

    for (int i = 0; i < kMaxBars; i++) {
        if (self->fMaps[i] != NULL)
            continue;
        IOMemoryDescriptor *desc = IOMemoryDescriptor::withPhysicalAddress(
            (IOPhysicalAddress)pa, (IOByteCount)size,
            kIODirectionNone | kIOMemoryMapperNone);
        if (desc == NULL)
            return 1;
        IOMemoryMap *map = desc->map(kIOMapAnywhere | kIOMapInhibitCache);
        desc->release();
        if (map == NULL)
            return 1;
        self->fMaps[i] = map;
        *base = reinterpret_cast<volatile uint8_t *>(map->getVirtualAddress());
        return 0;
    }
    return 1;
}

int
EdenUSBController::bridgeWindow(void *ctx, uint64_t *base, uint64_t *size)
{
    IORegistryEntry *entry = static_cast<EdenUSBController *>(ctx)->fProvider;

    for (int depth = 0; entry != NULL && depth < 8; depth++) {
        OSNumber *b = OSDynamicCast(OSNumber, entry->getProperty("ravyn-pci-mmio32-base"));
        OSNumber *s = OSDynamicCast(OSNumber, entry->getProperty("ravyn-pci-mmio32-size"));

        if (b != NULL && s != NULL && b->unsigned64BitValue() != 0) {
            *base = b->unsigned64BitValue();
            *size = s->unsigned64BitValue();
            return 0;
        }
        entry = entry->getParentEntry(gIOServicePlane);
    }
    return 1;
}

void
EdenUSBController::interruptOccurred(OSObject *owner, IOInterruptEventSource *source, int count)
{
    EdenUSBController *self = static_cast<EdenUSBController *>(owner);

    (void)source;
    (void)count;
    if (self->fHandler != NULL)
        self->fHandler(self->fHandlerArg);
}

/*
 * Polling, where the platform has no interrupt controller for the device
 * (arm64 delivers no shared peripheral interrupts to drivers yet): every
 * 1 ms for 20 ms after the last doorbell write, every 8 ms when idle. With an
 * interrupt, the same timer checks every 500 ms until the first one arrived
 * and takes over when it never does.
 */
void
EdenUSBController::pollTimer(OSObject *owner, IOTimerEventSource *source)
{
    EdenUSBController *self = static_cast<EdenUSBController *>(owner);
    uint32_t doorbells;
    uint64_t now;

    if (!self->fHardware.polled) {
        if (self->fHandler == NULL || self->fHardware.delivered)
            return;
        if (!eden_usb_irq_lost(&self->fHardware)) {
            source->setTimeoutMS(500);
            return;
        }
        IOLog("IOUSBFamily: the xHCI interrupt never arrives, polling\n");
        self->fInterruptSource->disable();
        self->fHardware.polled = 1;
    }
    if (self->fHandler != NULL)
        self->fHandler(self->fHandlerArg);
    clock_get_uptime(&now);
    doorbells = __atomic_load_n(&self->fHardware.doorbells, __ATOMIC_RELAXED);
    if (doorbells != self->fSeenDoorbells) {
        self->fSeenDoorbells = doorbells;
        clock_interval_to_deadline(20, kMillisecondScale, &self->fBusyUntil);
    }
    source->setTimeoutMS(now < self->fBusyUntil ? 1 : 8);
}

/*
 * The handler runs on this controller's own work loop. MSI or MSI-X is used
 * when the device offers it, otherwise the (possibly shared) INTx line, which
 * IOKit keeps masked until the handler has returned; with neither, or with
 * one that never fires, a timer.
 */
int
EdenUSBController::irqSet(void *ctx, void (*handler)(void *), void *arg)
{
    EdenUSBController *self = static_cast<EdenUSBController *>(ctx);

    if (handler == NULL) {
        if (self->fInterruptSource != NULL) {
            self->fInterruptSource->disable();
            /* Waits for a running handler. */
            self->fWorkLoop->removeEventSource(self->fInterruptSource);
            OSSafeReleaseNULL(self->fInterruptSource);
        }
        if (self->fPollSource != NULL) {
            self->fPollSource->cancelTimeout();
            self->fWorkLoop->removeEventSource(self->fPollSource);
            OSSafeReleaseNULL(self->fPollSource);
        }
        OSSafeReleaseNULL(self->fWorkLoop);
        self->fHandler = NULL;
        return 0;
    }

    if (self->fWorkLoop != NULL)
        return 1;
    self->fWorkLoop = IOWorkLoop::workLoop();
    if (self->fWorkLoop == NULL) {
        IOLog("IOUSBFamily: no work loop for the xHCI interrupt\n");
        return 1;
    }
    self->fHandler = handler;
    self->fHandlerArg = arg;

    self->fPollSource = IOTimerEventSource::timerEventSource(self, &EdenUSBController::pollTimer);
    if (self->fPollSource != NULL &&
        self->fWorkLoop->addEventSource(self->fPollSource) != kIOReturnSuccess)
        OSSafeReleaseNULL(self->fPollSource);

    int chosen = -1;
    bool message = false;
    for (int index = 0; index < 8; index++) {
        int type = 0;

        if (self->fProvider->getInterruptType(index, &type) != kIOReturnSuccess)
            continue;
        if ((type & kIOInterruptTypePCIMessaged) != 0) {
            chosen = index;
            message = true;
            break;
        }
        if (chosen < 0)
            chosen = index;
    }
    if (chosen >= 0) {
        self->fInterruptSource = IOInterruptEventSource::interruptEventSource(
            self, &EdenUSBController::interruptOccurred, self->fProvider, chosen);
        if (self->fInterruptSource != NULL &&
            self->fWorkLoop->addEventSource(self->fInterruptSource) == kIOReturnSuccess) {
            self->fInterruptSource->enable();
            IOLog("IOUSBFamily: xHCI interrupt index %d (%s)\n", chosen,
                message ? "MSI/MSI-X" : "INTx");
            if (self->fPollSource != NULL)
                self->fPollSource->setTimeoutMS(500);
            return 0;
        }
        OSSafeReleaseNULL(self->fInterruptSource);
    }

    if (self->fPollSource == NULL) {
        OSSafeReleaseNULL(self->fWorkLoop);
        self->fHandler = NULL;
        return 1;
    }
    self->fHardware.polled = 1;
    self->fPollSource->setTimeoutMS(1);
    IOLog("IOUSBFamily: no xHCI interrupt on this platform, polling\n");
    return 0;
}
