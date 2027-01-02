/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * The I2C bus: a controller driver subclasses EdenI2CController and
 * implements execute().  Clients reach it through the OpenBSD i2c_tag_t
 * (iic_acquire_bus, iic_exec, iic_release_bus) of their EdenI2CDevice nub.
 */
#ifndef EDEN_I2C_CONTROLLER_H
#define EDEN_I2C_CONTROLLER_H

#include <IOKit/IOLocks.h>
#include <IOKit/IOService.h>
#include <IOKit/IOWorkLoop.h>

#include "i2cvar.h"

class EdenI2CController : public IOService {
    OSDeclareAbstractStructors(EdenI2CController);

public:
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;
    virtual IOWorkLoop *getWorkLoop(void) const APPLE_KEXT_OVERRIDE;

    i2c_tag_t tag(void) { return &fTag; }

protected:
    /* One transfer, with the bus held.  cmd is written, then buf is read or
     * written according to op.  Arguments are checked already. */
    virtual IOReturn execute(i2c_op_t op, UInt8 addr, const UInt8 *cmd, size_t cmdlen,
                             UInt8 *buf, size_t len) = 0;

    void lockBus(void) { IOLockLock(fBusLock); }
    void unlockBus(void) { IOLockUnlock(fBusLock); }

    /* A nub for each dictionary that has a "reg"; returns how many. */
    UInt32 publishDevices(OSArray *devices);

private:
    static int acquireBus(void *cookie, int flags);
    static void releaseBus(void *cookie, int flags);
    static int exec(void *cookie, i2c_op_t op, i2c_addr_t addr, const void *cmd, size_t cmdlen,
                    void *buf, size_t len, int flags);

    struct i2c_controller fTag;
    IOWorkLoop *fWorkLoop;
    IOLock *fBusLock;
};

/* The properties of a device on the bus and the way to reach it */
class EdenI2CDevice : public IOService {
    OSDeclareDefaultStructors(EdenI2CDevice);

public:
    static EdenI2CDevice *withProperties(OSDictionary *properties, UInt8 address);

    virtual bool compareName(OSString *name, OSString **matched = NULL) const APPLE_KEXT_OVERRIDE;

    UInt8 address(void) const { return fAddress; }
    i2c_tag_t tag(void) const;

private:
    UInt8 fAddress;
};

#endif
