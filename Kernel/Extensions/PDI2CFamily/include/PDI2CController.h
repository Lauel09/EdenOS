// Copyright (c) 2026 TheNightmanCodeth, SPDX-License-Identifier: MIT
#ifndef PD_I2C_CONTROLLER_H
#define PD_I2C_CONTROLLER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// transfer() options
enum {
    kPDI2CTransferQuiet = 1u << 0, // a failure is expected (probing, polling)
};

// Pure validation/timeout helpers shared with host unit tests.
static inline bool
pd_i2c_addr_valid(uint32_t raw_addr)
{
    return raw_addr <= 0x7fu;
}

static inline bool
pd_i2c_transfer_args_valid(uint8_t addr, const void *tx, uint32_t tx_len, void *rx, uint32_t rx_len)
{
    if (!pd_i2c_addr_valid(addr)) {
        return false;
    }
    if (tx_len == 0u && rx_len == 0u) {
        return false;
    }
    if (tx_len > 0u && tx == NULL) {
        return false;
    }
    if (rx_len > 0u && rx == NULL) {
        return false;
    }
    if (tx_len > UINT32_MAX - rx_len) {
        return false;
    }
    return true;
}

static inline uint32_t
pd_i2c_transfer_timeout_us(uint32_t tx_len, uint32_t rx_len)
{
    uint32_t max_len = tx_len > rx_len ? tx_len : rx_len;
    if (max_len > (UINT32_MAX - 10000u) / 50u) {
        return UINT32_MAX;
    }
    return 10000u + 50u * max_len;
}

#ifdef __cplusplus
#include "libkern/c++/OSMetaClass.h"
#include <IOKit/IOService.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOLocks.h>

class PDI2CDevice;

// An I2C host controller driver subclasses this, implements transferLocked(),
// and calls publishDevices() with its device-tree node once the bus works. PDI2CDevice nubs are
// created by client drivers which match on compat (hid-over-i2c, ...)
class PDI2CController : public IOService {
    OSDeclareAbstractStructors(PDI2CController);

public:
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;
    virtual IOWorkLoop *getWorkLoop(void) const APPLE_KEXT_OVERRIDE;

    // write tx, then read rx after a repeated START. either may be empty. addr is 7-bit
    IOReturn transfer(UInt8 addr, const UInt8 *tx, UInt32 txLen, UInt8 *rx, UInt32 rxLen,
                      IOOptionBits options = 0);

protected:
    // one transfer called with the bus lock held. timeoutUs bounds each phase
    virtual IOReturn transferLocked(UInt8 addr, const UInt8 *tx, UInt32 txLen, UInt8 *rx,
                                    UInt32 rxLen, UInt32 timeoutUs, IOOptionBits options) = 0;

    // a nub for every child of node that has a reg
    UInt32 publishDevices(IORegistryEntry *node);

private:
    IOWorkLoop *fWorkLoop;
    IOLock *fBusLock;
};

// the properties of some device on an I2C bus and a way to talk to it
class PDI2CDevice : public IOService {
    OSDeclareDefaultStructors(PDI2CDevice);

public:
    static PDI2CDevice *withNode(IORegistryEntry *node, UInt8 addr);

    virtual bool compareName(OSString *name, OSString **matched = NULL) const APPLE_KEXT_OVERRIDE;

    UInt8 address(void) const { return fAddr; }
    IOReturn transfer(const UInt8 *tx, UInt32 txLen, UInt8 *rx, UInt32 rxLen,
                      IOOptionBits options = 0);

private:
    UInt8 fAddr;
};

#endif /* __cplusplus */
#endif
