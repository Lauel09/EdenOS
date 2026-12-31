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

    fHardware.ctx = this;
    fHardware.config_read = &EdenUSBController::configRead;
    fHardware.config_write = &EdenUSBController::configWrite;
    fHardware.bar_map = &EdenUSBController::barMap;
    fHardware.irq_set = &EdenUSBController::irqSet;

    IOLockLock(gStackLock);
    eden_usb_stack_init();
    fController = eden_usb_controller_attach(&fHardware);
    IOLockUnlock(gStackLock);

    if (fController == NULL) {
        IOLog("IOUSBFamily: xHCI attach failed\n");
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
        releaseResources();
        fProvider->close(this);
    }
    IOService::stop(provider);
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
 * The handler runs on this controller's own work loop. MSI or MSI-X is used
 * when the device offers it, otherwise the (possibly shared) INTx line, which
 * IOKit keeps masked until the handler has returned.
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
        OSSafeReleaseNULL(self->fWorkLoop);
        self->fHandler = NULL;
        return 0;
    }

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
    if (chosen < 0 || self->fInterruptSource != NULL)
        return 1;

    self->fHandler = handler;
    self->fHandlerArg = arg;
    self->fWorkLoop = IOWorkLoop::workLoop();
    if (self->fWorkLoop != NULL)
        self->fInterruptSource = IOInterruptEventSource::interruptEventSource(
            self, &EdenUSBController::interruptOccurred, self->fProvider, chosen);
    if (self->fInterruptSource == NULL ||
        self->fWorkLoop->addEventSource(self->fInterruptSource) != kIOReturnSuccess) {
        OSSafeReleaseNULL(self->fInterruptSource);
        OSSafeReleaseNULL(self->fWorkLoop);
        self->fHandler = NULL;
        return 1;
    }
    self->fInterruptSource->enable();
    IOLog("IOUSBFamily: xHCI interrupt index %d (%s)\n", chosen,
        message ? "MSI/MSI-X" : "INTx");
    return 0;
}
