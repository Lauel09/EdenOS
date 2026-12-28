// Copyright (c) 2026 The PureDarwin Project, SPDX-License-Identifier: MPL-2.0 OR BSD-2-Clause
#ifndef PD_DESIGNWARE_I2C_H
#define PD_DESIGNWARE_I2C_H

#include <stdbool.h>
#include <stdint.h>

#define PD_DW_I2C_COMP_TYPE_VALUE 0x44570140u

/* Intel LPSS private register block (BAR0 + 0x200), per Linux drivers/mfd/intel-lpss.c */
#define PD_LPSS_PRIV_OFFSET          0x200u
#define PD_LPSS_PRIV_RESETS          (PD_LPSS_PRIV_OFFSET + 0x04u)
#define PD_LPSS_PRIV_RESETS_FUNC     0x03u
#define PD_LPSS_PRIV_RESETS_IDMA     0x04u
#define PD_LPSS_PRIV_CLOCK_GATE      (PD_LPSS_PRIV_OFFSET + 0x38u)
#define PD_LPSS_ICL_CLK_HZ           133000000u

/* Intel Ice Lake-LP Serial IO I2C PCI IDs (vendor 0x8086), per Linux intel-lpss-pci.c */
static inline bool
pd_dw_i2c_is_icl_lpss_pci(uint16_t vendor_id, uint16_t device_id)
{
    if (vendor_id != 0x8086u) {
        return false;
    }
    switch (device_id) {
    case 0x34e8u: /* I2C0 */
    case 0x34e9u: /* I2C1 */
    case 0x34eau: /* I2C2 */
    case 0x34ebu: /* I2C3 */
    case 0x34c5u: /* I2C4 */
    case 0x34c6u: /* I2C5 */
        return true;
    default:
        return false;
    }
}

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

    IOMemoryDescriptor *fBarDesc;
    IOMemoryMap *fMap;
    volatile UInt8 *fRegs;
    UInt32 fTxDepth;
    UInt32 fRxDepth;
};
#endif /* __cplusplus */

#endif
