// Copyright (c) 2026 The PureDarwin Project, SPDX-License-Identifier: MPL-2.0 OR BSD-2-Clause
#ifndef PD_DESIGNWARE_I2C_H
#define PD_DESIGNWARE_I2C_H

#include <stdbool.h>
#include <stdint.h>

#define PD_DW_I2C_COMP_TYPE_VALUE 0x44570140u

static inline void
pd_dw_i2c_fifo_depth(uint32_t comp_param1, uint32_t *tx_depth, uint32_t *rx_depth)
{
    uint32_t tx = ((comp_param1 >> 16) & 0xffu) + 1u;
    uint32_t rx = ((comp_param1 >> 8) & 0xffu) + 1u;

    if (comp_param1 == 0u || tx < 2u || rx < 2u) {
        tx = 16u;
        rx = 16u;
    }
    *tx_depth = tx;
    *rx_depth = rx;
}

static inline bool
pd_dw_i2c_can_queue_cmd(uint32_t queued, uint32_t tx_len, uint32_t got, uint32_t tx_flr,
                        uint32_t tx_depth, uint32_t rx_depth)
{
    if (tx_flr >= tx_depth) {
        return false;
    }
    return queued < tx_len || (queued - tx_len - got) < rx_depth;
}

#ifdef __cplusplus
#include "PDI2CController.h"

// A Synopsys DesignWare I2C master, as AMD (AMDI0010) and Intel LPSS ship it, polled
class PDDesignWareI2C : public PDI2CController {
    OSDeclareDefaultStructors(PDDesignWareI2C);

public:
    virtual bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
    virtual void free(void) APPLE_KEXT_OVERRIDE;

protected:
    virtual IOReturn transferLocked(UInt8 addr, const UInt8 *tx, UInt32 txLen, UInt8 *rx,
                                    UInt32 rxLen, UInt32 timeoutUs, IOOptionBits options) APPLE_KEXT_OVERRIDE;

private:
    UInt32 rd(UInt32 off) const { return *(volatile UInt32 *)(fRegs + off); }
    void wr(UInt32 off, UInt32 v) { *(volatile UInt32 *)(fRegs + off) = v; }
    bool setEnabled(bool on);
    void setupTiming(UInt32 hz);

    IOMemoryMap *fMap;
    volatile UInt8 *fRegs;
    UInt32 fTxDepth;
    UInt32 fRxDepth;
};
#endif /* __cplusplus */

#endif
