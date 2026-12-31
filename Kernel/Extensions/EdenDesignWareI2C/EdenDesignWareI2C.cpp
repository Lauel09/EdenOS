/*
 * Synopsys DesignWare I2C controller, EdenOS attachment
 * PCI attachment from OpenBSD dwiic_pci.c, ACPI from dwiic_acpi.c
 *
 * Copyright (c) 2015-2017 joshua stein <jcs@openbsd.org>
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/IOLib.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <IOKit/pwr_mgt/RootDomain.h>
#include <pexpert/pexpert.h>

#include "EdenDesignWareI2C.h"
#include "EdenDesignWareI2CData.h"
#include "EdenDesignWareI2CTransfer.h"
#include "lpssreg.h"

#define super EdenI2CController
OSDefineMetaClassAndStructors(EdenDesignWareI2C, EdenI2CController);

static EdenDesignWareI2C *
controllerOf(struct dwiic_softc *sc)
{
    return (EdenDesignWareI2C *)sc->sc_os;
}

extern "C" uint32_t
eden_dwiic_reg_read(struct dwiic_softc *sc, int offset)
{
    return controllerOf(sc)->regRead(offset);
}

extern "C" void
eden_dwiic_reg_write(struct dwiic_softc *sc, int offset, uint32_t value)
{
    controllerOf(sc)->regWrite(offset, value);
}

extern "C" void
eden_dwiic_delay_us(unsigned int us)
{
    if (us >= 1000) {
        IOSleep(us / 1000);
    } else {
        IODelay(us);
    }
}

extern "C" void
eden_dwiic_intr_lock(struct dwiic_softc *sc)
{
    IOLockLock(controllerOf(sc)->intrLock());
}

extern "C" void
eden_dwiic_intr_unlock(struct dwiic_softc *sc)
{
    IOLockUnlock(controllerOf(sc)->intrLock());
}

extern "C" int
eden_dwiic_sleep(struct dwiic_softc *sc, const volatile void *chan, unsigned int ms)
{
    AbsoluteTime deadline;

    clock_interval_to_deadline(ms, kMillisecondScale, &deadline);
    return IOLockSleepDeadline(controllerOf(sc)->intrLock(), (void *)(uintptr_t)chan, deadline,
                               THREAD_UNINT) != THREAD_AWAKENED;
}

extern "C" void
eden_dwiic_wakeup(struct dwiic_softc *sc, const volatile void *chan)
{
    IOLockWakeup(controllerOf(sc)->intrLock(), (void *)(uintptr_t)chan, false);
}

extern "C" void
eden_dwiic_log(const char *format, ...)
{
    va_list ap;

    va_start(ap, format);
    IOLogv(format, ap);
    va_end(ap);
}

bool
EdenDesignWareI2C::start(IOService *provider)
{
    if (!super::start(provider)) {
        return false;
    }
    fIntrLock = IOLockAlloc();
    if (fIntrLock == NULL) {
        super::stop(provider);
        return false;
    }
    fSoftc.sc_os = this;
    strlcpy(fSoftc.sc_name, "EdenDesignWareI2C", sizeof(fSoftc.sc_name));

    IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, provider);
    if (!(pci != NULL ? attachPCI(pci) : attachACPI(provider))) {
        super::stop(provider);
        return false;
    }

    setTimings(fData);
    if (dwiic_init(&fSoftc) != 0) {
        IOLog("%s: %s failed initializing\n", fSoftc.sc_name, provider->getName());
        super::stop(provider);
        return false;
    }

    /* leave the controller disabled */
    dwiic_write(&fSoftc, DW_IC_INTR_MASK, 0);
    dwiic_enable(&fSoftc, 0);
    dwiic_read(&fSoftc, DW_IC_CLR_INTR);

    attachInterrupt(provider);
    IOLog("%s: %s fifo %d/%d, ss %u/%u fs %u/%u hold %u, %s\n", fSoftc.sc_name, provider->getName(),
          fSoftc.tx_fifo_depth, fSoftc.rx_fifo_depth, fSoftc.ss_hcnt, fSoftc.ss_lcnt, fSoftc.fs_hcnt,
          fSoftc.fs_lcnt, fSoftc.sda_hold_time, fSoftc.sc_poll ? "polling" : "interrupt");

    static IOPMPowerState states[] = {
        { kIOPMPowerStateVersion1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
        { kIOPMPowerStateVersion1, kIOPMPowerOn | kIOPMDeviceUsable, kIOPMPowerOn, kIOPMPowerOn,
          0, 0, 0, 0, 0, 0, 0, 0 },
    };
    PMinit();
    provider->joinPMtree(this);
    registerPowerDriver(this, states, 2);
    makeUsable();

    OSArray *devices = fData != NULL ? OSDynamicCast(OSArray, fData->getObject(kEdenDWIICDevicesKey))
                                     : NULL;
    UInt32 count = publishDevices(devices);
    if (count != 0) {
        IOLog("%s: %u device(s) on the bus\n", fSoftc.sc_name, count);
    }
    return true;
}

bool
EdenDesignWareI2C::attachPCI(IOPCIDevice *pci)
{
    uint8_t pm = 0;

    fPCI = pci;
    /* power state D0 */
    if (pci->findPCICapability(kIOPCIPowerManagementCapability, &pm) != 0 && pm != 0) {
        UInt16 csr = pci->configRead16(pm + 4);
        if ((csr & 0x3) != 0) {
            pci->configWrite16(pm + 4, csr & ~0x3);
            IOSleep(10);
        }
    }
    pci->setMemoryEnable(true);

    fMap = pci->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0);
    if (fMap == NULL || fMap->getLength() < LPSS_REG_OFF + LPSS_REG_SIZE) {
        IOLog("%s: can't map mem space\n", fSoftc.sc_name);
        return false;
    }
    fRegs = (volatile UInt8 *)fMap->getVirtualAddress();

    uint32_t type = (regRead(LPSS_CAPS) & LPSS_CAPS_TYPE_MASK) >> LPSS_CAPS_TYPE_SHIFT;
    if (type != LPSS_CAPS_TYPE_I2C) {
        IOLog("%s: type %u not supported\n", fSoftc.sc_name, type);
        return false;
    }
    /* un-reset */
    regWrite(LPSS_RESETS, (LPSS_RESETS_FUNC | LPSS_RESETS_IDMA));

    char key[32];
    snprintf(key, sizeof(key), kEdenDWIICPCIKeyFormat, pci->getBusNumber(), pci->getDeviceNumber(),
             pci->getFunctionNumber());
    IOService *resources = IOService::getResourceService();
    fData = resources != NULL ? OSDynamicCast(OSDictionary, resources->getProperty(key)) : NULL;
    if (fData != NULL) {
        fData->retain();
    }
    return true;
}

bool
EdenDesignWareI2C::attachACPI(IOService *nub)
{
    fMap = nub->mapDeviceMemoryWithIndex(0);
    if (fMap == NULL || fMap->getLength() <= DW_IC_COMP_TYPE) {
        IOLog("%s: can't map registers\n", fSoftc.sc_name);
        return false;
    }
    fRegs = (volatile UInt8 *)fMap->getVirtualAddress();

    fData = OSDynamicCast(OSDictionary, nub->getProperty(kEdenDWIICDataKey));
    if (fData == NULL) {
        return false;
    }
    fData->retain();

    /* Broadwell may need this for initial power up (after _PS0) */
    OSString *hid = OSDynamicCast(OSString, fData->getObject(kEdenDWIICHIDKey));
    if (hid != NULL && (hid->isEqualTo("INT3432") || hid->isEqualTo("INT3433")) &&
        fMap->getLength() > 0x800) {
        regWrite(0x800, 1);
    }
    return true;
}

/* SSCN and FMCN values from ACPI; anything left zero keeps the hardware default */
void
EdenDesignWareI2C::setTimings(OSDictionary *data)
{
    if (data == NULL) {
        return;
    }
    OSData *ss = OSDynamicCast(OSData, data->getObject(kEdenDWIICStandardKey));
    OSData *fs = OSDynamicCast(OSData, data->getObject(kEdenDWIICFastKey));
    if (ss != NULL && ss->getLength() >= 3 * sizeof(UInt32)) {
        const UInt32 *v = (const UInt32 *)ss->getBytesNoCopy();
        fSoftc.ss_hcnt = (uint16_t)v[0];
        fSoftc.ss_lcnt = (uint16_t)v[1];
    }
    if (fs != NULL && fs->getLength() >= 3 * sizeof(UInt32)) {
        const UInt32 *v = (const UInt32 *)fs->getBytesNoCopy();
        fSoftc.fs_hcnt = (uint16_t)v[0];
        fSoftc.fs_lcnt = (uint16_t)v[1];
        fSoftc.sda_hold_time = v[2];
    }
}

/* Interrupt driven when the provider has an interrupt, polled otherwise */
void
EdenDesignWareI2C::attachInterrupt(IOService *provider)
{
    UInt32 forcePoll = 0;

    fSoftc.sc_poll = 1;
    PE_parse_boot_argn("eden_dwiic_poll", &forcePoll, sizeof(forcePoll));
    if (forcePoll != 0) {
        return;
    }
    fIntrLoop = IOWorkLoop::workLoop();
    if (fIntrLoop == NULL) {
        return;
    }
    /* a work loop of its own: a transfer may block the clients' work loop */
    fInterrupt = IOFilterInterruptEventSource::filterInterruptEventSource(
        this,
        OSMemberFunctionCast(IOInterruptEventSource::Action, this, &EdenDesignWareI2C::interruptAction),
        OSMemberFunctionCast(IOFilterInterruptEventSource::Filter, this, &EdenDesignWareI2C::interruptFilter),
        provider, 0);
    if (fInterrupt == NULL || fIntrLoop->addEventSource(fInterrupt) != kIOReturnSuccess) {
        OSSafeReleaseNULL(fInterrupt);
        return;
    }
    fInterrupt->enable();
    fSoftc.sc_poll = 0;
}

bool
EdenDesignWareI2C::interruptFilter(IOFilterInterruptEventSource *)
{
    uint32_t stat = regRead(DW_IC_INTR_STAT);

    return stat != 0 && stat != 0xffffffffu;
}

void
EdenDesignWareI2C::interruptAction(IOInterruptEventSource *, int)
{
    IOLockLock(fIntrLock);
    dwiic_intr(&fSoftc);
    IOLockUnlock(fIntrLock);
}

IOReturn
EdenDesignWareI2C::execute(i2c_op_t op, UInt8 addr, const UInt8 *cmd, size_t cmdlen, UInt8 *buf,
                           size_t len)
{
    enum eden_dwiic_result result;
    IOReturn ret;

    if (fAsleep) {
        return kIOReturnNotReady;
    }
    if (I2C_OP_READ_P(op)) {
        result = eden_dwiic_transfer(&fSoftc, addr, cmd, (uint32_t)cmdlen, buf, (uint32_t)len);
    } else if (cmdlen == 0 || len == 0) {
        result = eden_dwiic_transfer(&fSoftc, addr, cmdlen != 0 ? cmd : buf,
                                     (uint32_t)(cmdlen != 0 ? cmdlen : len), NULL, 0);
    } else {
        return kIOReturnUnsupported;
    }
    switch (result) {
    case EDEN_DWIIC_OK:
        return kIOReturnSuccess;
    case EDEN_DWIIC_NO_DEVICE:
        /* a declared device that is not fitted: not worth a line */
        return kIOReturnNotResponding;
    case EDEN_DWIIC_ABORTED:
        ret = kIOReturnIOError;
        break;
    case EDEN_DWIIC_TOO_LONG:
        ret = kIOReturnNoSpace;
        break;
    default:
        ret = kIOReturnTimeout;
        break;
    }
    /* a polled device can fail many times a second */
    if (fFailures < 16) {
        fFailures++;
        IOLog("%s: 0x%02x failed (0x%x), abort source 0x%x\n", fSoftc.sc_name, addr, ret,
              fSoftc.sc_i2c_xfer.abort_source);
    }
    return ret;
}

/* The block loses its state with its power: set it up again as start() did. */
void
EdenDesignWareI2C::resume(void)
{
    if (fPCI != NULL) {
        uint8_t pm = 0;
        if (fPCI->findPCICapability(kIOPCIPowerManagementCapability, &pm) != 0 && pm != 0) {
            UInt16 csr = fPCI->configRead16(pm + 4);
            if ((csr & 0x3) != 0) {
                fPCI->configWrite16(pm + 4, csr & ~0x3);
                IOSleep(10);
            }
        }
        fPCI->setMemoryEnable(true);
        regWrite(LPSS_RESETS, (LPSS_RESETS_FUNC | LPSS_RESETS_IDMA));
    }
    if (dwiic_init(&fSoftc) != 0) {
        IOLog("%s: failed to resume\n", fSoftc.sc_name);
        return;
    }
    dwiic_write(&fSoftc, DW_IC_INTR_MASK, 0);
    dwiic_enable(&fSoftc, 0);
    dwiic_read(&fSoftc, DW_IC_CLR_INTR);
    fAsleep = false;
}

IOReturn
EdenDesignWareI2C::setPowerState(unsigned long state, IOService *)
{
    /* the bus lock keeps a transfer from running across the change */
    lockBus();
    if (state == 0 && !fAsleep) {
        fAsleep = true;
        dwiic_write(&fSoftc, DW_IC_INTR_MASK, 0);
        dwiic_enable(&fSoftc, 0);
    } else if (state != 0 && fAsleep) {
        resume();
    }
    unlockBus();
    return IOPMAckImplied;
}

void
EdenDesignWareI2C::stop(IOService *provider)
{
    PMstop();
    if (fInterrupt != NULL) {
        fInterrupt->disable();
        fIntrLoop->removeEventSource(fInterrupt);
        OSSafeReleaseNULL(fInterrupt);
    }
    if (fRegs != NULL) {
        dwiic_write(&fSoftc, DW_IC_INTR_MASK, 0);
        dwiic_enable(&fSoftc, 0);
    }
    super::stop(provider);
}

void
EdenDesignWareI2C::free(void)
{
    OSSafeReleaseNULL(fInterrupt);
    OSSafeReleaseNULL(fIntrLoop);
    OSSafeReleaseNULL(fMap);
    OSSafeReleaseNULL(fData);
    if (fIntrLock != NULL) {
        IOLockFree(fIntrLock);
        fIntrLock = NULL;
    }
    super::free();
}
