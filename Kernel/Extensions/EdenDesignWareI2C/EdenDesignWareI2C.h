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

#ifndef EDEN_DESIGNWARE_I2C_H
#define EDEN_DESIGNWARE_I2C_H

#include <IOKit/IOFilterInterruptEventSource.h>

#include "EdenI2CController.h"
#include "dwiicvar.h"

class IOPCIDevice;

class EdenDesignWareI2C : public EdenI2CController {
    OSDeclareDefaultStructors(EdenDesignWareI2C);

public:
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void stop(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;
    virtual IOReturn setPowerState(unsigned long state, IOService *device) APPLE_KEXT_OVERRIDE;

    /* used by the eden_dwiic_* functions that dwiic.c calls */
    uint32_t regRead(int offset) const { return *(volatile uint32_t *)(fRegs + offset); }
    void regWrite(int offset, uint32_t value) { *(volatile uint32_t *)(fRegs + offset) = value; }
    IOLock *intrLock(void) const { return fIntrLock; }

protected:
    virtual IOReturn execute(i2c_op_t op, UInt8 addr, const UInt8 *cmd, size_t cmdlen, UInt8 *buf,
                             size_t len) APPLE_KEXT_OVERRIDE;

private:
    bool attachPCI(IOPCIDevice *pci);
    bool attachACPI(IOService *nub);
    void setTimings(OSDictionary *data);
    void attachInterrupt(IOService *provider);
    void resume(void);
    bool interruptFilter(IOFilterInterruptEventSource *source);
    void interruptAction(IOInterruptEventSource *source, int count);

    struct dwiic_softc fSoftc;
    IOMemoryMap *fMap;
    volatile UInt8 *fRegs;
    IOLock *fIntrLock;
    IOWorkLoop *fIntrLoop;
    IOFilterInterruptEventSource *fInterrupt;
    OSDictionary *fData;
    IOPCIDevice *fPCI;
    UInt32 fFailures;
    bool fAsleep;
};

#endif
