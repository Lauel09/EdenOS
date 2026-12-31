/* SPDX-License-Identifier: MPL-2.0 */
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
/*
 * p1_hw1_i2c_hid_test.c -- Host ASan/UBSan unit test for the HID-over-I2C
 * touchpad stack (P1-HW-1, Ticket #3).
 *
 * Exercises real production headers and inline protocol/bounds helpers from:
 *   - Kernel/Extensions/PDI2CFamily/include/PDI2CController.h
 *   - Kernel/Extensions/PDI2CHID/PDI2CHIDDevice.h
 * and runs the DesignWare controller code (EdenDesignWareI2C/dwiic.c) over a
 * simulated register block.
 */

#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../Kernel/Extensions/PDI2CFamily/include/PDI2CController.h"
#include "../../../../Kernel/Extensions/PDI2CHID/PDI2CHIDDevice.h"
#include "../../../../Kernel/Extensions/EdenDesignWareI2C/EdenDesignWareI2CTransfer.h"
#include "../../../../Kernel/Extensions/EdenDesignWareI2C/dwiic.c"

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));                      \
            g_failures++;                                                                          \
        }                                                                                          \
    } while (0)

static void put_le16(uint8_t *buf, size_t off, uint16_t val) {
    buf[off] = (uint8_t)(val & 0xffu);
    buf[off + 1] = (uint8_t)((val >> 8) & 0xffu);
}

static void test_i2c_controller_validation(void) {
    uint8_t tx[4] = {1, 2, 3, 4};
    uint8_t rx[4] = {0};

    CHECK(pd_i2c_addr_valid(0x00u), "7-bit addr 0x00 valid");
    CHECK(pd_i2c_addr_valid(0x15u), "7-bit addr 0x15 valid");
    CHECK(pd_i2c_addr_valid(0x7fu), "7-bit addr 0x7f valid");
    CHECK(!pd_i2c_addr_valid(0x80u), "addr 0x80 rejected");
    CHECK(!pd_i2c_addr_valid(0x3ffu), "10-bit addr rejected");
    CHECK(!pd_i2c_addr_valid(UINT32_MAX), "UINT32_MAX addr rejected");

    CHECK(pd_i2c_transfer_args_valid(0x15u, tx, 2, NULL, 0), "write-only valid");
    CHECK(pd_i2c_transfer_args_valid(0x15u, NULL, 0, rx, 2), "read-only valid");
    CHECK(pd_i2c_transfer_args_valid(0x15u, tx, 2, rx, 4), "write+read valid");

    CHECK(!pd_i2c_transfer_args_valid(0x15u, NULL, 0, NULL, 0), "empty transfer rejected");
    CHECK(!pd_i2c_transfer_args_valid(0x80u, tx, 2, NULL, 0), "non-7bit transfer addr rejected");
    CHECK(!pd_i2c_transfer_args_valid(0x15u, NULL, 2, NULL, 0), "NULL tx with txLen>0 rejected");
    CHECK(!pd_i2c_transfer_args_valid(0x15u, NULL, 0, NULL, 2), "NULL rx with rxLen>0 rejected");
    CHECK(!pd_i2c_transfer_args_valid(0x15u, tx, UINT32_MAX, rx, 1),
          "txLen + rxLen uint32 overflow rejected");
    CHECK(!pd_i2c_transfer_args_valid(0x15u, tx, 0x80000000u, rx, 0x80000001u),
          "large txLen + rxLen overflow rejected");

    CHECK(pd_i2c_transfer_timeout_us(0, 0) == 10000u, "base timeout 10000us");
    CHECK(pd_i2c_transfer_timeout_us(2, 30) == 11500u, "timeout uses max(tx, rx)");
    CHECK(pd_i2c_transfer_timeout_us(100, 10) == 15000u, "timeout uses tx when larger");
    CHECK(pd_i2c_transfer_timeout_us(UINT32_MAX, 0) == UINT32_MAX,
          "timeout saturates at UINT32_MAX without UB");
    CHECK(pd_i2c_transfer_timeout_us(0, 0x10000000u) == UINT32_MAX,
          "large rx timeout saturates cleanly");
}

/*
 * A DesignWare master with one slave behind it.  The bus moves one command
 * from the TX FIFO each time a status register is read or time passes.
 */
#define SIM_REGS 0x100
#define SIM_FIFO_MAX 64
#define SIM_DATA_MAX 1024
#define SIM_VERSION 0x3230312Au

struct sim {
    uint32_t reg[SIM_REGS / 4];
    uint16_t tx[SIM_FIFO_MAX];
    uint8_t rx[SIM_FIFO_MAX];
    int tx_count, rx_count, depth;
    uint32_t raw, abort_source;
    int enabled;

    uint16_t slave_addr;
    uint8_t slave_tx[SIM_DATA_MAX]; /* what the slave returns */
    uint8_t slave_rx[SIM_DATA_MAX]; /* what the slave received */
    int tx_pos, rx_pos;
    int starts, restarts, stops, in_transfer, last_was_read;

    int stuck;        /* the bus makes no progress */
    int busy;         /* the bus never goes idle */
    int nack_data_at; /* NACK this written byte, -1 for never */
    int lose_irq;     /* interrupts never arrive */

    int violations; /* FIFO overflow or underflow, or a lock misused */
    int locked, woken, irqs, sleeps;
    const volatile void *sleeping_on;
};

static struct sim g_sim;

static void sim_abort(struct sim *s, uint32_t source) {
    s->raw |= DW_IC_INTR_TX_ABRT | DW_IC_INTR_STOP_DET;
    s->abort_source = source;
    s->tx_count = 0;
    s->in_transfer = 0;
}

static void sim_tick(struct sim *s) {
    if (s->stuck || !s->enabled || s->tx_count == 0) {
        return;
    }
    uint16_t cmd = s->tx[0];
    int is_read = (cmd & DW_IC_DATA_CMD_READ) != 0;
    if (is_read && s->rx_count >= s->depth) {
        return; /* the master holds the clock until there is room */
    }
    memmove(s->tx, s->tx + 1, (size_t)(s->tx_count - 1) * sizeof(s->tx[0]));
    s->tx_count--;

    if (!s->in_transfer) {
        s->starts++;
        s->in_transfer = 1;
        if (s->reg[DW_IC_TAR / 4] != s->slave_addr) {
            sim_abort(s, 1u << ABRT_7B_ADDR_NOACK);
            return;
        }
    } else if (cmd & DW_IC_DATA_CMD_RESTART) {
        s->restarts++;
    } else if (is_read != s->last_was_read) {
        s->violations++; /* direction change without RESTART */
    }
    s->last_was_read = is_read;

    if (is_read) {
        s->rx[s->rx_count++] = s->slave_tx[s->tx_pos++ % SIM_DATA_MAX];
    } else if (s->rx_pos == s->nack_data_at) {
        sim_abort(s, 1u << ABRT_TXDATA_NOACK);
        return;
    } else {
        s->slave_rx[s->rx_pos++ % SIM_DATA_MAX] = (uint8_t)cmd;
    }
    if (cmd & DW_IC_DATA_CMD_STOP) {
        s->stops++;
        s->in_transfer = 0;
        s->raw |= DW_IC_INTR_STOP_DET;
    }
}

static uint32_t sim_raw(struct sim *s) {
    uint32_t raw = s->raw;
    if (s->rx_count > (int)s->reg[DW_IC_RX_TL / 4]) {
        raw |= DW_IC_INTR_RX_FULL;
    }
    if (s->enabled && s->tx_count <= (int)s->reg[DW_IC_TX_TL / 4]) {
        raw |= DW_IC_INTR_TX_EMPTY;
    }
    return raw;
}

uint32_t eden_dwiic_reg_read(struct dwiic_softc *sc, int off) {
    struct sim *s = (struct sim *)sc->sc_os;
    uint32_t v;

    switch (off) {
    case DW_IC_DATA_CMD:
        if (s->rx_count == 0) {
            s->violations++;
            return 0;
        }
        v = s->rx[0];
        memmove(s->rx, s->rx + 1, (size_t)(--s->rx_count));
        return v;
    case DW_IC_TXFLR:
        sim_tick(s);
        return (uint32_t)s->tx_count;
    case DW_IC_RXFLR:
        sim_tick(s);
        return (uint32_t)s->rx_count;
    case DW_IC_RAW_INTR_STAT:
        sim_tick(s);
        return sim_raw(s);
    case DW_IC_INTR_STAT:
        return sim_raw(s) & s->reg[DW_IC_INTR_MASK / 4];
    case DW_IC_TX_ABRT_SOURCE:
        return s->abort_source;
    case DW_IC_CLR_INTR:
        s->raw = 0;
        s->abort_source = 0;
        return 0;
    case DW_IC_CLR_TX_ABRT:
        s->raw &= ~(uint32_t)DW_IC_INTR_TX_ABRT;
        s->abort_source = 0;
        return 0;
    case DW_IC_CLR_STOP_DET:
        s->raw &= ~(uint32_t)DW_IC_INTR_STOP_DET;
        return 0;
    case DW_IC_STATUS:
        return s->busy ? DW_IC_STATUS_ACTIVITY : 0;
    case DW_IC_ENABLE:
    case DW_IC_ENABLE_STATUS:
        return (uint32_t)s->enabled;
    default:
        return s->reg[off / 4];
    }
}

void eden_dwiic_reg_write(struct dwiic_softc *sc, int off, uint32_t val) {
    struct sim *s = (struct sim *)sc->sc_os;

    switch (off) {
    case DW_IC_DATA_CMD:
        if (s->raw & DW_IC_INTR_TX_ABRT) {
            return; /* the TX FIFO stays flushed until the abort is cleared */
        }
        if (!s->enabled || s->tx_count >= s->depth) {
            s->violations++;
            return;
        }
        s->tx[s->tx_count++] = (uint16_t)val;
        return;
    case DW_IC_ENABLE:
        s->enabled = (int)(val & 1);
        if (!s->enabled) {
            s->tx_count = s->rx_count = 0;
            s->in_transfer = 0;
        }
        return;
    default:
        s->reg[off / 4] = val;
        return;
    }
}

void eden_dwiic_delay_us(unsigned int us) {
    (void)us;
    sim_tick(&g_sim);
}

void eden_dwiic_intr_lock(struct dwiic_softc *sc) {
    struct sim *s = (struct sim *)sc->sc_os;
    s->violations += s->locked++ != 0;
}

void eden_dwiic_intr_unlock(struct dwiic_softc *sc) {
    struct sim *s = (struct sim *)sc->sc_os;
    s->violations += --s->locked != 0;
}

void eden_dwiic_wakeup(struct dwiic_softc *sc, const volatile void *chan) {
    struct sim *s = (struct sim *)sc->sc_os;
    if (chan == s->sleeping_on) {
        s->woken = 1;
    }
}

int eden_dwiic_sleep(struct dwiic_softc *sc, const volatile void *chan, unsigned int ms) {
    struct sim *s = (struct sim *)sc->sc_os;
    (void)ms;
    s->violations += s->locked != 1;
    s->sleeps++;
    s->sleeping_on = chan;
    s->woken = 0;
    for (int i = 0; i < 4 * SIM_FIFO_MAX && !s->woken; i++) {
        sim_tick(s);
        if (!s->lose_irq && (sim_raw(s) & s->reg[DW_IC_INTR_MASK / 4])) {
            s->irqs++;
            dwiic_intr(sc);
        }
    }
    return !s->woken;
}

void eden_dwiic_log(const char *format, ...) {
    (void)format; /* failures are expected here */
}

static void sim_setup(struct dwiic_softc *sc, int depth, int poll) {
    struct sim *s = &g_sim;

    memset(s, 0, sizeof(*s));
    memset(sc, 0, sizeof(*sc));
    s->depth = depth;
    s->slave_addr = 0x2c;
    s->nack_data_at = -1;
    for (int i = 0; i < SIM_DATA_MAX; i++) {
        s->slave_tx[i] = (uint8_t)(i * 7 + 3);
    }
    s->reg[DW_IC_COMP_TYPE / 4] = DW_IC_COMP_TYPE_VALUE;
    s->reg[DW_IC_COMP_VERSION / 4] = SIM_VERSION;
    s->reg[DW_IC_COMP_PARAM_1 / 4] = (uint32_t)(depth - 1) << 16 | (uint32_t)(depth - 1) << 8;
    s->reg[DW_IC_SS_SCL_HCNT / 4] = 0x1f0;
    s->reg[DW_IC_SS_SCL_LCNT / 4] = 0x23f;
    s->reg[DW_IC_FS_SCL_HCNT / 4] = 0x72;
    s->reg[DW_IC_FS_SCL_LCNT / 4] = 0xa0;
    s->reg[DW_IC_SDA_HOLD / 4] = 0x1c;
    sc->sc_os = s;
    sc->sc_poll = poll;
    CHECK(dwiic_init(sc) == 0, "dwiic_init accepts a DesignWare block");
}

static void test_designware_init(void) {
    struct dwiic_softc sc;

    sim_setup(&sc, 16, 1);
    CHECK(sc.tx_fifo_depth == 16 && sc.rx_fifo_depth == 16, "FIFO depth from COMP_PARAM_1");
    CHECK(sc.ss_hcnt == 0x1f0 && sc.ss_lcnt == 0x23f && sc.fs_hcnt == 0x72 && sc.fs_lcnt == 0xa0 &&
              sc.sda_hold_time == 0x1c,
          "timings default to what the hardware holds");
    CHECK(g_sim.reg[DW_IC_CON / 4] == (DW_IC_CON_MASTER | DW_IC_CON_SLAVE_DISABLE |
                                       DW_IC_CON_RESTART_EN | DW_IC_CON_SPEED_FAST),
          "configured as fast mode master");

    sim_setup(&sc, 64, 1);
    CHECK(sc.tx_fifo_depth == 32 && sc.rx_fifo_depth == 32, "FIFO depth capped at 32");

    sim_setup(&sc, 16, 1);
    sc.ss_hcnt = 0x210;
    sc.ss_lcnt = 0x280;
    sc.fs_hcnt = 0x80;
    sc.fs_lcnt = 0xb0;
    sc.sda_hold_time = 0x30;
    CHECK(dwiic_init(&sc) == 0, "init with ACPI timings");
    CHECK(g_sim.reg[DW_IC_SS_SCL_HCNT / 4] == 0x210 && g_sim.reg[DW_IC_SS_SCL_LCNT / 4] == 0x280 &&
              g_sim.reg[DW_IC_FS_SCL_HCNT / 4] == 0x80 &&
              g_sim.reg[DW_IC_FS_SCL_LCNT / 4] == 0xb0 && g_sim.reg[DW_IC_SDA_HOLD / 4] == 0x30,
          "SSCN/FMCN values written to the controller");

    g_sim.reg[DW_IC_COMP_VERSION / 4] = DW_IC_SDA_HOLD_MIN_VERS - 1;
    sc.sda_hold_time = 0x44;
    CHECK(dwiic_init(&sc) == 0 && g_sim.reg[DW_IC_SDA_HOLD / 4] == 0x30,
          "old block: SDA hold not written");

    g_sim.reg[DW_IC_COMP_TYPE / 4] = 0x12345678u;
    CHECK(dwiic_init(&sc) != 0, "other component type rejected");
}

static void test_designware_transfers(int poll) {
    struct dwiic_softc sc;
    uint8_t tx[300], rx[300];

    for (int i = 0; i < 300; i++) {
        tx[i] = (uint8_t)(i ^ 0x5a);
    }

    sim_setup(&sc, 16, poll);
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 4, NULL, 0) == EDEN_DWIIC_OK, "write");
    CHECK(g_sim.rx_pos == 4 && memcmp(g_sim.slave_rx, tx, 4) == 0, "slave got the written bytes");
    CHECK(g_sim.starts == 1 && g_sim.stops == 1 && g_sim.restarts == 0, "write: one START, STOP");

    sim_setup(&sc, 16, poll);
    CHECK(eden_dwiic_transfer(&sc, 0x2c, NULL, 0, rx, 6) == EDEN_DWIIC_OK, "read");
    CHECK(memcmp(rx, g_sim.slave_tx, 6) == 0, "read data");
    CHECK(g_sim.tx_pos == 6 && g_sim.stops == 1 && g_sim.restarts == 0, "read: exact length, STOP");

    sim_setup(&sc, 16, poll);
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 2, rx, 30) == EDEN_DWIIC_OK, "combined");
    CHECK(g_sim.rx_pos == 2 && memcmp(g_sim.slave_rx, tx, 2) == 0 &&
              memcmp(rx, g_sim.slave_tx, 30) == 0,
          "combined data");
    CHECK(g_sim.starts == 1 && g_sim.restarts == 1 && g_sim.stops == 1,
          "combined: repeated START, one STOP");

    sim_setup(&sc, 8, poll);
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 200, NULL, 0) == EDEN_DWIIC_OK,
          "write longer than the FIFO");
    CHECK(g_sim.rx_pos == 200 && memcmp(g_sim.slave_rx, tx, 200) == 0 && g_sim.stops == 1,
          "long write data");
    CHECK(g_sim.violations == 0, "long write never overflows");

    sim_setup(&sc, 8, poll);
    memset(rx, 0, sizeof(rx));
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 2, rx, 300) == EDEN_DWIIC_OK,
          "read longer than the FIFO");
    CHECK(memcmp(rx, g_sim.slave_tx, 300) == 0 && g_sim.tx_pos == 300 && g_sim.stops == 1,
          "long read data");
    CHECK(g_sim.violations == 0, "long read never overflows or underflows");
    if (poll) {
        CHECK(g_sim.sleeps == 0 && g_sim.irqs == 0, "polling never sleeps");
    } else {
        CHECK(g_sim.sleeps > 0 && g_sim.irqs > 0, "interrupt mode sleeps and is woken");
    }

    /* a HID descriptor read, as PDI2CHID does it */
    sim_setup(&sc, 32, poll);
    memset(g_sim.slave_tx, 0, PD_I2C_HID_DESC_LENGTH);
    put_le16(g_sim.slave_tx, 0, PD_I2C_HID_DESC_LENGTH);
    put_le16(g_sim.slave_tx, 4, 240u);
    put_le16(tx, 0, 0x0001u);
    pd_i2c_hid_desc_t desc;
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 2, rx, PD_I2C_HID_DESC_LENGTH) == EDEN_DWIIC_OK &&
              pd_i2c_hid_parse_desc(rx, &desc) && desc.rdesc_length == 240u,
          "HID descriptor read and parsed");
}

static void test_designware_errors(int poll) {
    struct dwiic_softc sc;
    uint8_t tx[64] = {1, 2, 3, 4}, rx[64];

    /* nothing answers the address */
    sim_setup(&sc, 16, poll);
    CHECK(eden_dwiic_transfer(&sc, 0x15, tx, 2, NULL, 0) == EDEN_DWIIC_NO_DEVICE, "NACK on write");
    CHECK(!g_sim.enabled && g_sim.reg[DW_IC_INTR_MASK / 4] == 0, "NACK leaves the block disabled");
    CHECK(eden_dwiic_transfer(&sc, 0x15, NULL, 0, rx, 4) == EDEN_DWIIC_NO_DEVICE, "NACK on read");
    CHECK(eden_dwiic_transfer(&sc, 0x15, tx, 2, rx, 30) == EDEN_DWIIC_NO_DEVICE,
          "NACK on combined");
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 2, rx, 4) == EDEN_DWIIC_OK, "next transfer works");

    /* the slave gives up in the middle */
    sim_setup(&sc, 16, poll);
    g_sim.nack_data_at = 3;
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 40, NULL, 0) == EDEN_DWIIC_ABORTED, "data abort");
    CHECK(sc.sc_i2c_xfer.abort_source == 1u << ABRT_TXDATA_NOACK, "abort source kept");
    CHECK(!g_sim.enabled, "abort leaves the block disabled");
    g_sim.nack_data_at = -1;
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 4, NULL, 0) == EDEN_DWIIC_OK, "abort recovery");

    /* clock held for ever */
    sim_setup(&sc, 16, poll);
    g_sim.stuck = 1;
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 2, NULL, 0) == EDEN_DWIIC_TIMEOUT, "write timeout");
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 2, rx, 8) == EDEN_DWIIC_TIMEOUT, "read timeout");
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 40, NULL, 0) == EDEN_DWIIC_TIMEOUT,
          "full FIFO timeout");
    CHECK(!g_sim.enabled && g_sim.tx_count == 0, "timeout resets the FIFOs");
    g_sim.stuck = 0;
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 2, rx, 8) == EDEN_DWIIC_OK, "timeout recovery");

    g_sim.busy = 1;
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 2, NULL, 0) == EDEN_DWIIC_TIMEOUT, "bus never idle");
    g_sim.busy = 0;
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 2, NULL, 0) == EDEN_DWIIC_OK, "bus idle again");

    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 17, rx, 1) == EDEN_DWIIC_TOO_LONG,
          "write before a read longer than the FIFO rejected");

    if (!poll) {
        sim_setup(&sc, 16, poll);
        g_sim.lose_irq = 1;
        CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 2, NULL, 0) == EDEN_DWIIC_TIMEOUT &&
                  g_sim.locked == 0,
              "lost interrupts end the transfer and release the lock");
    }
    CHECK(g_sim.violations == 0, "no FIFO or lock misuse");
}

/* The PCI personality must match the Ice Lake LPSS I2C functions (8086:34xx) */
static void test_pci_match_list(void) {
    char path[1024];
    static char text[16384];
    const char *here = __FILE__;
    const char *cut = strstr(here, "tools/tests/");

    snprintf(path, sizeof(path), "%.*sKernel/Extensions/EdenDesignWareI2C/Info.plist",
             (int)(cut != NULL ? cut - here : 0), here);
    FILE *f = fopen(path, "r");
    CHECK(f != NULL, "Info.plist readable");
    if (f == NULL) {
        return;
    }
    text[fread(text, 1, sizeof(text) - 1, f)] = '\0';
    fclose(f);

    static const char *const icl[] = {"0x34e88086", "0x34e98086", "0x34ea8086",
                                      "0x34eb8086", "0x34c58086", "0x34c68086"};
    for (size_t i = 0; i < sizeof(icl) / sizeof(icl[0]); i++) {
        CHECK(strstr(text, icl[i]) != NULL, "Ice Lake LPSS I2C ID matched");
    }
    CHECK(strstr(text, "0x12348086") == NULL, "other Intel ID not matched");
    CHECK(strstr(text, "0x34e81022") == NULL, "other vendor not matched");
}

static void test_hid_descriptor_parsing(void) {
    uint8_t raw[PD_I2C_HID_DESC_LENGTH];
    pd_i2c_hid_desc_t desc;

    memset(raw, 0, sizeof(raw));
    put_le16(raw, 0, PD_I2C_HID_DESC_LENGTH);
    put_le16(raw, 2, 0x0100u);
    put_le16(raw, 4, 240u);     /* wReportDescLength */
    put_le16(raw, 6, 0x0002u);  /* wReportDescRegister */
    put_le16(raw, 8, 0x0003u);  /* wInputRegister */
    put_le16(raw, 10, 64u);     /* wMaxInputLength */
    put_le16(raw, 16, 0x0005u); /* wCommandRegister */
    put_le16(raw, 18, 0x0006u); /* wDataRegister */
    put_le16(raw, 20, 0x04f3u); /* wVendorID (ELAN) */
    put_le16(raw, 22, 0x311cu); /* wProductID */
    put_le16(raw, 24, 0x0102u); /* wVersionID */

    memset(&desc, 0, sizeof(desc));
    CHECK(pd_i2c_hid_parse_desc(raw, &desc), "valid 30-byte HID descriptor parses");
    CHECK(desc.rdesc_length == 240u, "rdesc_length parsed");
    CHECK(desc.rdesc_register == 0x0002u, "rdesc_register parsed");
    CHECK(desc.max_input == 64u, "max_input parsed");
    CHECK(desc.command_register == 0x0005u, "command_register parsed");
    CHECK(desc.data_register == 0x0006u, "data_register parsed");
    CHECK(desc.vendor_id == 0x04f3u, "vendor_id parsed");
    CHECK(desc.product_id == 0x311cu, "product_id parsed");
    CHECK(desc.version_id == 0x0102u, "version_id parsed");

    /* Exact upper bound accepted */
    put_le16(raw, 4, PD_I2C_HID_MAX_RDESC);
    CHECK(pd_i2c_hid_parse_desc(raw, &desc), "rdesc_length == 4096 accepted");

    /* Oversized report descriptor rejected */
    put_le16(raw, 4, PD_I2C_HID_MAX_RDESC + 1u);
    CHECK(!pd_i2c_hid_parse_desc(raw, &desc), "rdesc_length == 4097 rejected");

    /* Zero report descriptor rejected */
    put_le16(raw, 4, 0u);
    CHECK(!pd_i2c_hid_parse_desc(raw, &desc), "rdesc_length == 0 rejected");

    /* Bad descriptor length rejected */
    put_le16(raw, 4, 240u);
    put_le16(raw, 0, 29u);
    CHECK(!pd_i2c_hid_parse_desc(raw, &desc), "wHIDDescLength == 29 rejected");
    put_le16(raw, 0, 31u);
    CHECK(!pd_i2c_hid_parse_desc(raw, &desc), "wHIDDescLength == 31 rejected");
    put_le16(raw, 0, 0xffffu);
    CHECK(!pd_i2c_hid_parse_desc(raw, &desc), "wHIDDescLength == 0xffff rejected");
}

static void test_hid_input_and_report_bounds(void) {
    uint8_t pkt[64];
    uint8_t cmd[8];
    uint32_t n;

    CHECK(pd_i2c_hid_input_read_len(0u, PD_I2C_HID_MAX_REPORT) == PD_I2C_HID_MAX_REPORT,
          "max_input=0 falls back to buffer cap");
    CHECK(pd_i2c_hid_input_read_len(1u, PD_I2C_HID_MAX_REPORT) == PD_I2C_HID_MAX_REPORT,
          "max_input=1 falls back to buffer cap");
    CHECK(pd_i2c_hid_input_read_len(2u, PD_I2C_HID_MAX_REPORT) == 2u, "max_input=2 preserved");
    CHECK(pd_i2c_hid_input_read_len(64u, PD_I2C_HID_MAX_REPORT) == 64u, "max_input=64 preserved");
    CHECK(pd_i2c_hid_input_read_len(512u, PD_I2C_HID_MAX_REPORT) == PD_I2C_HID_MAX_REPORT,
          "max_input>cap clamped to buffer cap");

    memset(pkt, 0, sizeof(pkt));
    put_le16(pkt, 0, 0u);
    CHECK(pd_i2c_hid_input_payload_len(pkt, sizeof(pkt)) == 0u, "idle length 0 yields 0 payload");
    put_le16(pkt, 0, 2u);
    CHECK(pd_i2c_hid_input_payload_len(pkt, sizeof(pkt)) == 0u, "length 2 yields 0 payload");
    put_le16(pkt, 0, 10u);
    CHECK(pd_i2c_hid_input_payload_len(pkt, sizeof(pkt)) == 8u, "length 10 yields 8-byte payload");
    put_le16(pkt, 0, 300u);
    CHECK(pd_i2c_hid_input_payload_len(pkt, sizeof(pkt)) == 62u,
          "oversized packet length clamped to read window");

    /* Short report ID (< 15): 6-byte command */
    memset(cmd, 0, sizeof(cmd));
    n = pd_i2c_hid_encode_report_cmd(cmd, 0x0005u, 0x0006u, PD_I2C_HID_OP_GET_REPORT, 2u, 3u);
    CHECK(n == 6u, "id < 15 encodes 6-byte command");
    CHECK(cmd[0] == 0x05u && cmd[1] == 0x00u, "cmd_reg LE16");
    CHECK(cmd[2] == 0x33u && cmd[3] == PD_I2C_HID_OP_GET_REPORT,
          "feature type(3) | id(3) + opcode");
    CHECK(cmd[4] == 0x06u && cmd[5] == 0x00u, "data_reg LE16");

    /* Extended report ID (>= 15): 7-byte command */
    memset(cmd, 0, sizeof(cmd));
    n = pd_i2c_hid_encode_report_cmd(cmd, 0x0105u, 0x0206u, PD_I2C_HID_OP_SET_REPORT, 1u, 0x1cu);
    CHECK(n == 7u, "id >= 15 encodes 7-byte command");
    CHECK(cmd[0] == 0x05u && cmd[1] == 0x01u, "cmd_reg LE16 ext");
    CHECK(cmd[2] == 0x2fu && cmd[3] == PD_I2C_HID_OP_SET_REPORT, "output type(2) | 0x0f + opcode");
    CHECK(cmd[4] == 0x1cu, "extended report id byte");
    CHECK(cmd[5] == 0x06u && cmd[6] == 0x02u, "data_reg LE16 ext");

    /* Invalid report type rejected */
    CHECK(pd_i2c_hid_encode_report_cmd(cmd, 0x0005u, 0x0006u, PD_I2C_HID_OP_GET_REPORT, 3u, 1u) ==
              0u,
          "report_type > 2 rejected");

    /* SET_REPORT buffer fit + integer overflow regression (Defect #2) */
    CHECK(pd_i2c_hid_set_report_fits(6u, 24u, PD_I2C_HID_SET_REPORT_BUF), "6+2+24 == 32 fits");
    CHECK(!pd_i2c_hid_set_report_fits(6u, 25u, PD_I2C_HID_SET_REPORT_BUF), "6+2+25 > 32 rejected");
    CHECK(pd_i2c_hid_set_report_fits(7u, 23u, PD_I2C_HID_SET_REPORT_BUF), "7+2+23 == 32 fits");
    CHECK(!pd_i2c_hid_set_report_fits(7u, 24u, PD_I2C_HID_SET_REPORT_BUF), "7+2+24 > 32 rejected");
    CHECK(!pd_i2c_hid_set_report_fits(6u, 0u, PD_I2C_HID_SET_REPORT_BUF), "len=0 rejected");
    CHECK(!pd_i2c_hid_set_report_fits(6u, SIZE_MAX - 5u, PD_I2C_HID_SET_REPORT_BUF),
          "SIZE_MAX-5 wrap-around rejected");
    CHECK(!pd_i2c_hid_set_report_fits(7u, SIZE_MAX, PD_I2C_HID_SET_REPORT_BUF),
          "SIZE_MAX wrap-around rejected");
}

static void test_touchpad_reports(void) {
    /* Default mouse-mode I2C touchpad descriptor (Report ID 1: 3 buttons + rel X/Y + wheel) */
    static const uint8_t kMouseRdesc[] = {0x05, 0x01, /* Usage Page (Generic Desktop) */
                                          0x09, 0x02, /* Usage (Mouse) */
                                          0xA1, 0x01, /* Collection (Application) */
                                          0x85, 0x01, /*   Report ID (1) */
                                          0x09, 0x01, /*   Usage (Pointer) */
                                          0xA1, 0x00, /*   Collection (Physical) */
                                          0x05, 0x09, /*     Usage Page (Button) */
                                          0x19, 0x01, /*     Usage Min (1) */
                                          0x29, 0x03, /*     Usage Max (3) */
                                          0x15, 0x00, /*     Log Min (0) */
                                          0x25, 0x01, /*     Log Max (1) */
                                          0x95, 0x03, /*     Report Count (3) */
                                          0x75, 0x01, /*     Report Size (1) */
                                          0x81, 0x02, /*     Input (Data, Var, Abs) */
                                          0x95, 0x01, /*     Report Count (1) */
                                          0x75, 0x05, /*     Report Size (5) */
                                          0x81, 0x01, /*     Input (Const) */
                                          0x05, 0x01, /*     Usage Page (Generic Desktop) */
                                          0x09, 0x30, /*     Usage (X) */
                                          0x09, 0x31, /*     Usage (Y) */
                                          0x09, 0x38, /*     Usage (Wheel) */
                                          0x15, 0x81, /*     Log Min (-127) */
                                          0x25, 0x7F, /*     Log Max (127) */
                                          0x75, 0x08, /*     Report Size (8) */
                                          0x95, 0x03, /*     Report Count (3) */
                                          0x81, 0x06, /*     Input (Data, Var, Rel) */
                                          0xC0, 0xC0};
    pd_i2c_hid_ptr_layout_t lay;
    pd_i2c_hid_parse_rdesc(kMouseRdesc, sizeof(kMouseRdesc), &lay);
    CHECK(lay.has_mouse && lay.mouse_report_id == 1u, "mouse report ID 1 parsed");
    CHECK(lay.mouse_btn_off == 0u && lay.mouse_btn_cnt == 3u, "mouse buttons offset/count");
    CHECK(lay.mouse_x_off == 8u && lay.mouse_y_off == 16u && lay.mouse_w_off == 24u,
          "mouse X/Y/Wheel offsets");

    const uint8_t rpt[5] = {0x01u, 0x01u, 0x0Au, 0xFBu, 0xFFu}; /* btn1, dx=+10, dy=-5, dz=-1 */
    pd_i2c_hid_ptr_event_t ev = pd_i2c_hid_decode_ptr(&lay, rpt, sizeof(rpt));
    CHECK(ev.valid, "mouse report decoded");
    CHECK(ev.dx == 10 && ev.dy == -5 && ev.dz == -1 && ev.buttons == 1u,
          "mouse dx/dy/dz/buttons match");
}

int main(void) {
    test_i2c_controller_validation();
    test_designware_init();
    for (int poll = 1; poll >= 0; poll--) {
        test_designware_transfers(poll);
        test_designware_errors(poll);
    }
    test_pci_match_list();
    test_hid_descriptor_parsing();
    test_hid_input_and_report_bounds();
    test_touchpad_reports();

    if (g_failures != 0) {
        fprintf(stderr, "FAIL: p1_hw1_i2c_hid_test (%d failure(s))\n", g_failures);
        return 1;
    }
    printf("PASS: p1_hw1_i2c_hid_test (%d checks, 0 failures)\n", g_checks);
    return 0;
}
