/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* One write-then-read transfer through dwiic.c, with its outcome. */
#ifndef EDEN_DWIIC_TRANSFER_H
#define EDEN_DWIIC_TRANSFER_H

#include "dwiicvar.h"

enum eden_dwiic_result {
    EDEN_DWIIC_OK,
    EDEN_DWIIC_NO_DEVICE,   /* address not acknowledged */
    EDEN_DWIIC_ABORTED,     /* any other transmit abort */
    EDEN_DWIIC_TOO_LONG,    /* write before a read exceeds the FIFO */
    EDEN_DWIIC_TIMEOUT,
};

static inline enum eden_dwiic_result
eden_dwiic_transfer(struct dwiic_softc *sc, uint16_t addr, const uint8_t *tx,
    uint32_t tx_len, uint8_t *rx, uint32_t rx_len)
{
    int failed;

    if (rx_len != 0 && tx_len > (uint32_t)sc->tx_fifo_depth)
        return EDEN_DWIIC_TOO_LONG;
    if (rx_len != 0)
        failed = dwiic_i2c_exec(sc, I2C_OP_READ_WITH_STOP, addr, tx, tx_len,
            rx, rx_len, 0);
    else
        /* a plain write goes through the data path, which refills the FIFO */
        failed = dwiic_i2c_exec(sc, I2C_OP_WRITE_WITH_STOP, addr, NULL, 0,
            (void *)(uintptr_t)tx, tx_len, 0);

    if (!failed)
        return EDEN_DWIIC_OK;
    if (sc->sc_i2c_xfer.abort_source & (1u << ABRT_7B_ADDR_NOACK))
        return EDEN_DWIIC_NO_DEVICE;
    if (sc->sc_i2c_xfer.abort_source != 0)
        return EDEN_DWIIC_ABORTED;
    return EDEN_DWIIC_TIMEOUT;
}

#endif
