/* SPDX-License-Identifier: MPL-2.0 */
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
/*
 * p1_hw1_i2c_hid_test.c -- Host ASan/UBSan unit test for the HID-over-I2C
 * touchpad stack (P1-HW-1, Ticket #3).
 *
 * Runs the production C code: EdenDesignWareI2C/dwiic.c over a simulated
 * register block, and EdenI2C + EdenI2CHID (ihidev.c, hid.c, hidms.c,
 * eden_hidptr.c) over a simulated HID device.
 */

#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define _I2C_PRIVATE
#define EDEN_IHIDEV_HOST
#define EXT "../../../../Kernel/Extensions/"

#include "../../../../Kernel/Extensions/EdenI2C/eden_i2c_os.h"
#include "../../../../Kernel/Extensions/EdenDesignWareI2C/EdenDesignWareI2CTransfer.h"
#include "../../../../Kernel/Extensions/EdenDesignWareI2C/dwiic.c"
#undef DPRINTF

static void *host_alloc(size_t n) {
    return calloc(1, n ? n : 1);
}
static void host_free(void *p) {
    free(p);
}
static void quiet(const char *format, ...) {
    (void)format;
}

#define printf quiet
#include "../../../../Kernel/Extensions/EdenI2C/i2c_exec.c"
#include "../../../../Kernel/Extensions/EdenI2CHID/hid.c"
#undef DPRINTF
#include "../../../../Kernel/Extensions/EdenI2CHID/hidms.c"
#undef DPRINTF
#include "../../../../Kernel/Extensions/EdenI2CHID/ihidev.c"
#include "../../../../Kernel/Extensions/EdenI2CHID/eden_hidptr.c"
#undef printf
#undef malloc
#undef free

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

static void test_transfer_arguments(void) {
    uint8_t tx[4] = {1, 2, 3, 4};
    uint8_t rx[4] = {0};

    CHECK(eden_i2c_args_ok(0x00u, tx, 2, NULL, 0), "7-bit addr 0x00 valid");
    CHECK(eden_i2c_args_ok(0x15u, tx, 2, NULL, 0), "7-bit addr 0x15 valid");
    CHECK(eden_i2c_args_ok(0x7fu, tx, 2, NULL, 0), "7-bit addr 0x7f valid");
    CHECK(!eden_i2c_args_ok(0x80u, tx, 2, NULL, 0), "addr 0x80 rejected");
    CHECK(!eden_i2c_args_ok(0x3ffu, tx, 2, NULL, 0), "10-bit addr rejected");
    CHECK(!eden_i2c_args_ok(UINT32_MAX, tx, 2, NULL, 0), "UINT32_MAX addr rejected");
    CHECK(eden_i2c_args_ok(0x15u, NULL, 0, rx, 2), "read-only valid");
    CHECK(eden_i2c_args_ok(0x15u, tx, 2, rx, 4), "write+read valid");
    CHECK(!eden_i2c_args_ok(0x15u, NULL, 0, NULL, 0), "empty transfer rejected");
    CHECK(!eden_i2c_args_ok(0x15u, NULL, 2, NULL, 0), "NULL command rejected");
    CHECK(!eden_i2c_args_ok(0x15u, NULL, 0, NULL, 2), "NULL buffer rejected");
    CHECK(!eden_i2c_args_ok(0x15u, tx, SIZE_MAX, rx, 1), "huge command rejected");
    CHECK(!eden_i2c_args_ok(0x15u, tx, 1, rx, SIZE_MAX), "huge read rejected");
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

    /* a HID descriptor read, as ihidev makes it */
    sim_setup(&sc, 32, poll);
    put_le16(tx, 0, 0x0020u);
    CHECK(eden_dwiic_transfer(&sc, 0x2c, tx, 2, rx, sizeof(struct i2c_hid_desc)) == EDEN_DWIIC_OK &&
              memcmp(rx, g_sim.slave_tx, sizeof(struct i2c_hid_desc)) == 0,
          "30-byte HID descriptor read");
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

/*
 * A HID over I2C device behind an i2c_controller, so that the requests go
 * through iic_exec as they do in the kernel.
 */
#define REG_DESC 0x20u
#define REG_RDESC 0x21u
#define REG_COMMAND 0x22u
#define REG_DATA 0x23u

static const uint8_t kMouseRdesc[] = {
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, 0x01, 0x09, 0x01, 0xA1, 0x00, 0x05, 0x09,
    0x19, 0x01, 0x29, 0x03, 0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x05, 0x81, 0x01, 0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38,
    0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x03, 0x81, 0x06, 0xC0, 0xC0};

/* one finger touch screen: tip switch, 16 bit X 0..4095 and Y 0..2047 */
static const uint8_t kTouchRdesc[] = {0x05, 0x0D, 0x09, 0x04, 0xA1, 0x01, 0x85, 0x04, 0x09, 0x22,
                                      0xA1, 0x02, 0x09, 0x42, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01,
                                      0x95, 0x01, 0x81, 0x02, 0x75, 0x07, 0x81, 0x03, 0x05, 0x01,
                                      0x26, 0xFF, 0x0F, 0x75, 0x10, 0x95, 0x01, 0x09, 0x30, 0x81,
                                      0x02, 0x26, 0xFF, 0x07, 0x09, 0x31, 0x81, 0x02, 0xC0, 0xC0};

struct fake {
    struct i2c_controller tag;
    uint8_t desc[30];
    uint8_t rdesc[IHIDEV_MAX_DESCRIPTOR];
    uint8_t input[64]; /* the next packet, handed out once */
    int input_len;
    uint8_t reply[64]; /* GET_REPORT answer */
    int reply_len;
    uint8_t written[64]; /* last SET_REPORT or GET_REPORT command */
    size_t written_len;
    int absent, fail_rdesc, fail_reset, fail_input, never_reset;
    int powered, resets, pending_reset, get_reports, depth, violations;
};

static struct fake g_dev;
static unsigned long g_slept;
static int g_live, g_allocs, g_fail_alloc;
static size_t g_live_bytes;

void *eden_ihid_alloc(size_t n) {
    if (++g_allocs == g_fail_alloc) {
        return NULL;
    }
    g_live++;
    g_live_bytes += n;
    return host_alloc(n);
}

void eden_ihid_free(void *p, size_t n) {
    g_live--;
    g_live_bytes -= n;
    host_free(p);
}

void eden_ihid_sleep(unsigned int ms) {
    g_slept += ms;
}
void eden_ihid_log(const char *format, ...) {
    (void)format;
}

static int fake_acquire(void *cookie, int flags) {
    struct fake *d = (struct fake *)cookie;
    (void)flags;
    d->violations += d->depth++ != 0;
    return 0;
}

static void fake_release(void *cookie, int flags) {
    struct fake *d = (struct fake *)cookie;
    (void)flags;
    d->violations += --d->depth != 0;
}

static void fake_answer(uint8_t *buf, size_t len, const uint8_t *data, size_t n) {
    memset(buf, 0, len);
    memcpy(buf, data, n < len ? n : len);
}

static int fake_exec(void *cookie, i2c_op_t op, i2c_addr_t addr, const void *vcmd, size_t cmdlen,
                     void *vbuf, size_t len, int flags) {
    struct fake *d = (struct fake *)cookie;
    const uint8_t *cmd = (const uint8_t *)vcmd;
    uint8_t *buf = (uint8_t *)vbuf;
    (void)flags;

    d->violations += d->depth != 1 || !eden_i2c_args_ok(addr, vcmd, cmdlen, vbuf, len);
    if (d->absent || addr != 0x2c) {
        return 1;
    }
    if (cmdlen == 0) { /* input register */
        if (d->pending_reset) {
            fake_answer(buf, len, (const uint8_t *)"", 0);
            if (d->never_reset) {
                memset(buf, 0xff, len);
            } else {
                d->pending_reset = 0;
            }
            return 0;
        }
        if (d->fail_input) {
            return 1;
        }
        fake_answer(buf, len, d->input, (size_t)d->input_len);
        d->input_len = 0;
        return 0;
    }
    unsigned reg = cmd[0] | (unsigned)cmd[1] << 8;
    if (reg == REG_DESC && cmdlen == 2) {
        fake_answer(buf, len, d->desc, sizeof(d->desc));
    } else if (reg == REG_RDESC && cmdlen == 2) {
        if (d->fail_rdesc) {
            return 1;
        }
        fake_answer(buf, len, d->rdesc, sizeof(d->rdesc));
    } else if (reg == REG_COMMAND && cmdlen >= 4) {
        if (cmd[3] == 0x08) {
            d->powered = cmd[2] == 0;
        } else if (cmd[3] == 0x01) {
            if (d->fail_reset) {
                return 1;
            }
            d->resets++;
            d->pending_reset = 1;
        } else {
            memcpy(d->written, cmd, cmdlen < sizeof(d->written) ? cmdlen : sizeof(d->written));
            d->written_len = cmdlen;
            if (cmd[3] == 0x02) {
                d->get_reports++;
                fake_answer(buf, len, d->reply, (size_t)d->reply_len);
            }
        }
    } else {
        d->violations++;
    }
    (void)op;
    return 0;
}

struct report_log {
    int calls, releases, id;
    unsigned raw_len, len;
    uint8_t data[64];
};

static struct report_log g_log;
static struct eden_hidptr g_ptr;
static struct eden_ptr_event g_event;
static int g_events;

static void on_input(void *cookie, const u_char *raw, u_int raw_len, int id, u_char *data,
                     u_int len) {
    struct report_log *log = (struct report_log *)cookie;
    log->calls++;
    log->releases += raw == NULL;
    log->id = id;
    log->raw_len = raw_len;
    log->len = len;
    memcpy(log->data, data, len < sizeof(log->data) ? len : sizeof(log->data));
    g_events += eden_hidptr_input(&g_ptr, id, data, len, &g_event);
}

static void fake_setup(struct ihidev_softc *sc, const uint8_t *rdesc, size_t rdesc_len) {
    memset(&g_dev, 0, sizeof(g_dev));
    memset(&g_log, 0, sizeof(g_log));
    memset(&g_ptr, 0, sizeof(g_ptr));
    g_events = 0;
    g_slept = 0;
    g_allocs = 0;
    g_fail_alloc = 0;
    g_dev.tag.ic_cookie = &g_dev;
    g_dev.tag.ic_acquire_bus = fake_acquire;
    g_dev.tag.ic_release_bus = fake_release;
    g_dev.tag.ic_exec = fake_exec;
    put_le16(g_dev.desc, 0, 30);
    put_le16(g_dev.desc, 2, 0x0100);
    put_le16(g_dev.desc, 4, (uint16_t)rdesc_len);
    put_le16(g_dev.desc, 6, REG_RDESC);
    put_le16(g_dev.desc, 8, 0x24);
    put_le16(g_dev.desc, 10, 16);
    put_le16(g_dev.desc, 16, REG_COMMAND);
    put_le16(g_dev.desc, 18, REG_DATA);
    put_le16(g_dev.desc, 20, 0x04f3);
    put_le16(g_dev.desc, 22, 0x311c);
    memcpy(g_dev.rdesc, rdesc, rdesc_len);
    memset(sc, 0, sizeof(*sc));
    strcpy(sc->sc_name, "ihidev");
    sc->sc_tag = &g_dev.tag;
    sc->sc_addr = 0x2c;
    sc->sc_hid_desc_addr = REG_DESC;
    sc->sc_cookie = &g_log;
    sc->sc_input = on_input;
}

static void finish(struct ihidev_softc *sc) {
    ihidev_detach(sc);
    ihidev_free(sc);
}

/* attach must refuse, keep no memory and leave no bus held */
static int refused(struct ihidev_softc *sc) {
    int r = ihidev_attach(sc) != 0 && g_live == 0 && g_live_bytes == 0 && g_dev.depth == 0 &&
            g_dev.violations == 0;
    if (!r) {
        finish(sc);
    }
    return r;
}

static void test_hid_attach(void) {
    struct ihidev_softc sc;

    fake_setup(&sc, kMouseRdesc, sizeof(kMouseRdesc));
    CHECK(ihidev_attach(&sc) == 0, "mouse-mode touchpad attaches");
    CHECK(g_dev.powered && g_dev.resets == 1, "powered on and reset");
    CHECK(sc.sc_reportlen == (int)sizeof(kMouseRdesc) &&
              memcmp(sc.sc_report, kMouseRdesc, sizeof(kMouseRdesc)) == 0,
          "report descriptor read");
    CHECK(sc.sc_nrepid == 2 && sc.sc_repsizes[1] == 4 && sc.sc_isize == 16, "report sizes");
    finish(&sc);
    CHECK(!g_dev.powered && g_live == 0 && g_live_bytes == 0 && g_dev.violations == 0,
          "detach powers off and frees everything");

    fake_setup(&sc, kMouseRdesc, sizeof(kMouseRdesc));
    g_dev.absent = 1;
    CHECK(refused(&sc) && g_slept == 0, "absent device: refused at once");

    static const struct {
        int off;
        uint16_t value;
        const char *what;
    } bad[] = {
        {0, 0, "wHIDDescLength 0"},         {0, 29, "wHIDDescLength 29"},
        {0, 31, "wHIDDescLength 31"},       {0, 0xffff, "wHIDDescLength 0xffff"},
        {2, 0x0200, "bcdVersion 2.0"},      {4, 0, "report descriptor length 0"},
        {4, 4097, "descriptor 4097"},       {4, 0xffff, "descriptor 65535"},
        {10, 0, "wMaxInputLength 0"},       {10, 1, "wMaxInputLength 1"},
        {10, 4097, "wMaxInputLength 4097"}, {10, 0xffff, "wMaxInputLength 65535"},
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        fake_setup(&sc, kMouseRdesc, sizeof(kMouseRdesc));
        put_le16(g_dev.desc, (size_t)bad[i].off, bad[i].value);
        CHECK(refused(&sc) && g_dev.resets == 0 && !g_dev.powered, bad[i].what);
    }

    fake_setup(&sc, kMouseRdesc, sizeof(kMouseRdesc));
    put_le16(g_dev.desc, 4, IHIDEV_MAX_DESCRIPTOR);
    CHECK(ihidev_attach(&sc) == 0, "4096 byte report descriptor accepted");
    finish(&sc);

    fake_setup(&sc, kMouseRdesc, sizeof(kMouseRdesc));
    g_dev.never_reset = 1;
    CHECK(refused(&sc), "reset that never completes is refused");
    CHECK(g_slept >= 5000 && g_slept <= 5200, "reset wait ends after five seconds");

    fake_setup(&sc, kMouseRdesc, sizeof(kMouseRdesc));
    g_dev.fail_reset = 1;
    CHECK(refused(&sc) && !g_dev.powered, "failed reset command powers off");

    fake_setup(&sc, kMouseRdesc, sizeof(kMouseRdesc));
    g_dev.fail_rdesc = 1;
    CHECK(refused(&sc) && !g_dev.powered, "report descriptor read failure powers off");

    int leak_free = 1, failures = 0;
    for (int n = 1; n < 32; n++) {
        fake_setup(&sc, kMouseRdesc, sizeof(kMouseRdesc));
        g_fail_alloc = n;
        if (ihidev_attach(&sc) != 0) {
            failures++;
        }
        finish(&sc);
        leak_free = leak_free && g_live == 0 && g_live_bytes == 0;
    }
    CHECK(leak_free && failures > 0, "every allocation failure is survived without a leak");
}

static void test_hid_report_descriptors(void) {
    struct ihidev_softc sc;
    int clean = 1;

    /* cut off after every byte */
    for (size_t n = 1; n < sizeof(kMouseRdesc); n++) {
        fake_setup(&sc, kMouseRdesc, n);
        if (ihidev_attach(&sc) == 0) {
            eden_hidptr_setup(&g_ptr, sc.sc_name, sc.sc_report, sc.sc_reportlen, sc.sc_nrepid);
            finish(&sc);
        }
        clean = clean && g_live == 0;
    }
    CHECK(clean, "short report descriptors are safe");

    static const uint8_t huge[] = {0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x09, 0x30, 0x77, 0xFF, 0xFF,
                                   0xFF, 0xFF, 0x97, 0xFF, 0xFF, 0xFF, 0xFF, 0x81, 0x06, 0xC0};
    fake_setup(&sc, huge, sizeof(huge));
    CHECK(refused(&sc), "report longer than memory rejected");
    CHECK(hid_report_size(huge, sizeof(huge), hid_input, 0) == -1, "report size does not wrap");

    static const uint8_t wide_id[] = {0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x86, 0x2C, 0x01,
                                      0x09, 0x30, 0x75, 0x08, 0x95, 0x01, 0x81, 0x06, 0xC0};
    fake_setup(&sc, wide_id, sizeof(wide_id));
    CHECK(refused(&sc), "report ID 300 rejected");

    static const uint8_t nothing[] = {0x00, 0x00, 0x00, 0x00};
    fake_setup(&sc, nothing, sizeof(nothing));
    CHECK(refused(&sc), "descriptor without items rejected");

    /* random and mutated descriptors, then a report into whatever came out */
    uint32_t seed = 1;
    uint8_t rdesc[sizeof(kTouchRdesc) > sizeof(kMouseRdesc) ? sizeof(kTouchRdesc)
                                                            : sizeof(kMouseRdesc)];
    for (int round = 0; round < 6000; round++) {
        const uint8_t *from = (round & 1) ? kTouchRdesc : kMouseRdesc;
        size_t n = (round & 1) ? sizeof(kTouchRdesc) : sizeof(kMouseRdesc);
        memcpy(rdesc, from, n);
        int flips = (round % 3 == 2) ? (int)n : 1 + round % 4;
        for (int f = 0; f < flips; f++) {
            seed = seed * 1103515245u + 12345u;
            rdesc[(seed >> 16) % n] = (uint8_t)(seed >> 3);
        }
        fake_setup(&sc, rdesc, n);
        if (ihidev_attach(&sc) == 0) {
            eden_hidptr_setup(&g_ptr, sc.sc_name, sc.sc_report, sc.sc_reportlen, sc.sc_nrepid);
            for (int id = 0; id < sc.sc_nrepid; id++) {
                uint8_t *data = (uint8_t *)host_alloc(1 + (size_t)(round % 7));
                memset(data, 0x80, 1 + (size_t)(round % 7));
                eden_hidptr_input(&g_ptr, id, data, 1 + (u_int)(round % 7), &g_event);
                host_free(data);
            }
            finish(&sc);
        }
        clean = clean && g_live == 0 && g_dev.depth == 0;
    }
    CHECK(clean, "mutated descriptors and reports are safe");
}

static void packet(const uint8_t *bytes, int n, int claimed) {
    memset(g_dev.input, 0, sizeof(g_dev.input));
    put_le16(g_dev.input, 0, (uint16_t)claimed);
    memcpy(g_dev.input + 2, bytes, (size_t)n);
    g_dev.input_len = n + 2;
}

static void test_hid_input(void) {
    struct ihidev_softc sc;

    fake_setup(&sc, kMouseRdesc, sizeof(kMouseRdesc));
    CHECK(ihidev_attach(&sc) == 0, "attach");
    CHECK(eden_hidptr_setup(&g_ptr, sc.sc_name, sc.sc_report, sc.sc_reportlen, sc.sc_nrepid) == 1 &&
              g_ptr.reportid[0] == 1 && !eden_hidptr_absolute(&g_ptr),
          "one relative pointer report");

    const uint8_t move[] = {0x01, 0x01, 0x0A, 0xFB, 0xFF}; /* left, x +10, y -5, wheel -1 */
    packet(move, 5, 7);
    CHECK(ihidev_intr(&sc) == 1, "input read");
    CHECK(g_log.calls == 1 && g_log.id == 1 && g_log.raw_len == 5 && g_log.len == 4,
          "raw report keeps its ID, data does not");
    CHECK(g_events == 1 && !g_event.absolute && g_event.dx == 10 && g_event.dy == -5 &&
              g_event.scroll_v == -1 && g_event.scroll_h == 0 && g_event.buttons == 1,
          "relative motion, wheel and left button");
    CHECK(sc.sc_fastpoll, "moving device is polled fast");

    const uint8_t right[] = {0x01, 0x02, 0, 0, 0}, middle[] = {0x01, 0x04, 0, 0, 0};
    packet(right, 5, 7);
    ihidev_intr(&sc);
    CHECK(g_event.buttons == 2, "right button");
    packet(middle, 5, 7);
    ihidev_intr(&sc);
    CHECK(g_event.buttons == 4, "middle button");

    static const int empty[] = {0, 1, 2};
    for (size_t i = 0; i < 3; i++) {
        packet(move, 0, empty[i]);
        int calls = g_log.calls;
        CHECK(ihidev_intr(&sc) == 0 && g_log.calls == calls, "length without a report ignored");
    }

    packet(move, 5, 17);
    int calls = g_log.calls;
    CHECK(ihidev_intr(&sc) == 0 && g_log.calls == calls, "length past the buffer ignored");
    packet(move, 5, 16);
    CHECK(ihidev_intr(&sc) == 1 && g_log.len == 4 && g_log.raw_len == 14,
          "long length clamped to the declared report");
    packet(move, 2, 4);
    CHECK(ihidev_intr(&sc) == 1 && g_log.len == 4 && g_log.data[1] == 0 && g_log.data[3] == 0,
          "short report padded with zeros");
    packet(move, 1, 3);
    CHECK(ihidev_intr(&sc) == 1 && g_log.raw_len == 1 && g_log.data[0] == 0,
          "ID alone gives a zero report");
    const uint8_t unknown[] = {0x09, 1, 1, 1, 1};
    packet(unknown, 5, 7);
    calls = g_log.calls;
    CHECK(ihidev_intr(&sc) == 0 && g_log.calls == calls, "unknown report ID dropped");
    packet(move, 5, 7);
    g_dev.fail_input = 1;
    CHECK(ihidev_intr(&sc) == 0 && g_log.calls == calls, "failed read delivers nothing");
    g_dev.fail_input = 0;

    /* interrupt mode: silence is silence */
    packet(move, 5, 7);
    ihidev_intr(&sc);
    ihidev_intr(&sc);
    CHECK(g_log.releases == 0, "no release without polling");
    sc.sc_poll = 1;
    packet(move, 5, 7);
    ihidev_intr(&sc);
    ihidev_intr(&sc);
    ihidev_intr(&sc);
    CHECK(g_log.releases == 1 && !sc.sc_fastpoll, "polled silence releases once, then slows");

    CHECK(ihidev_suspend(&sc) == 0 && !g_dev.powered, "suspend powers off");
    packet(move, 5, 7);
    calls = g_log.calls;
    CHECK(ihidev_intr(&sc) == 0 && g_log.calls == calls, "nothing is read while suspended");
    CHECK(ihidev_resume(&sc) == 0 && g_dev.powered && ihidev_intr(&sc) == 1, "resume");
    finish(&sc);
    CHECK(g_dev.violations == 0, "bus held once around each request");
}

static void test_touch_screen(void) {
    struct ihidev_softc sc;

    fake_setup(&sc, kTouchRdesc, sizeof(kTouchRdesc));
    CHECK(ihidev_attach(&sc) == 0, "touch screen attaches");
    CHECK(eden_hidptr_setup(&g_ptr, sc.sc_name, sc.sc_report, sc.sc_reportlen, sc.sc_nrepid) == 1 &&
              eden_hidptr_absolute(&g_ptr),
          "absolute pointer");
    sc.sc_poll = 1;

    const uint8_t down[] = {0x04, 0x01, 0xFF, 0x0F, 0x00, 0x00};
    packet(down, 6, 8);
    ihidev_intr(&sc);
    CHECK(g_event.absolute && g_event.x == EDEN_HIDPTR_ABS_MAX && g_event.y == 0 &&
              g_event.buttons == 1,
          "position scaled to the logical range, tip is the button");
    ihidev_intr(&sc);
    CHECK(g_log.releases == 1 && g_event.buttons == 0 && g_event.x == EDEN_HIDPTR_ABS_MAX,
          "finger up releases without moving");

    const uint8_t outside[] = {0x04, 0x01, 0xFF, 0xFF, 0xFF, 0xFF};
    packet(outside, 6, 8);
    ihidev_intr(&sc);
    CHECK(g_event.x >= 0 && g_event.x <= EDEN_HIDPTR_ABS_MAX && g_event.y >= 0 &&
              g_event.y <= EDEN_HIDPTR_ABS_MAX,
          "values outside the logical range are clamped");
    finish(&sc);

    uint8_t flat[sizeof(kTouchRdesc)];
    memcpy(flat, kTouchRdesc, sizeof(flat));
    for (size_t i = 0; i + 2 < sizeof(flat); i++) {
        if (flat[i] == 0x26) {
            flat[i + 1] = flat[i + 2] = 0;
        }
    }
    fake_setup(&sc, flat, sizeof(flat));
    CHECK(ihidev_attach(&sc) == 0 && eden_hidptr_setup(&g_ptr, sc.sc_name, sc.sc_report,
                                                       sc.sc_reportlen, sc.sc_nrepid) == 0,
          "empty logical range: no pointer");
    finish(&sc);
}

static void test_hid_get_set_report(void) {
    struct ihidev_softc sc;
    uint8_t buf[40];
    u_int len;

    fake_setup(&sc, kMouseRdesc, sizeof(kMouseRdesc));
    CHECK(ihidev_attach(&sc) == 0, "attach");

    const uint8_t reply[] = {6, 0, 3, 0xAA, 0xBB, 0xCC};
    memcpy(g_dev.reply, reply, sizeof(reply));
    g_dev.reply_len = sizeof(reply);
    memset(buf, 0x11, sizeof(buf));
    len = 8;
    CHECK(ihidev_get_report(&sc, I2C_HID_REPORT_TYPE_FEATURE, 3, buf, &len) == 0 && len == 3 &&
              buf[0] == 0xAA && buf[2] == 0xCC && buf[3] == 0 && buf[8] == 0x11,
          "short answer: its bytes, the rest zero, nothing past the buffer");
    CHECK(g_dev.written_len == 6 && g_dev.written[2] == 0x33 && g_dev.written[3] == 0x02 &&
              g_dev.written[4] == REG_DATA,
          "GET_REPORT command");
    len = 2;
    CHECK(ihidev_get_report(&sc, I2C_HID_REPORT_TYPE_FEATURE, 3, buf, &len) == 0 && len == 2,
          "long answer truncated");
    len = 8;
    CHECK(ihidev_get_report(&sc, I2C_HID_REPORT_TYPE_FEATURE, 4, buf, &len) != 0,
          "answer for another report rejected");
    g_dev.reply[0] = g_dev.reply[1] = 0;
    CHECK(ihidev_get_report(&sc, I2C_HID_REPORT_TYPE_FEATURE, 3, buf, &len) != 0,
          "empty answer rejected");
    g_dev.reply[0] = g_dev.reply[1] = 0xff;
    CHECK(ihidev_get_report(&sc, I2C_HID_REPORT_TYPE_FEATURE, 3, buf, &len) == 0 && len <= 8,
          "answer claiming 65535 bytes is bounded");

    memset(g_dev.reply, 0, sizeof(g_dev.reply));
    g_dev.reply[0] = 4;
    g_dev.reply[2] = 0x5A;
    len = 8;
    CHECK(ihidev_get_report(&sc, I2C_HID_REPORT_TYPE_FEATURE, 0, buf, &len) == 0 && len == 2 &&
              buf[0] == 0x5A,
          "report without an ID starts after the length");

    len = 0;
    CHECK(ihidev_get_report(&sc, 3, 3, buf, &len) != 0, "no room rejected");
    len = IHIDEV_MAX_REPORT + 1;
    CHECK(ihidev_get_report(&sc, 3, 3, buf, &len) != 0, "oversized read rejected");
    len = 8;
    CHECK(ihidev_get_report(&sc, 3, 256, buf, &len) != 0, "ID 256 rejected");

    const uint8_t out[] = {0x10, 0x20};
    CHECK(ihidev_set_report(&sc, I2C_HID_REPORT_TYPE_FEATURE, 3, out, 2) == 0, "SET_REPORT");
    static const uint8_t wire[] = {REG_COMMAND, 0, 0x33, 0x03, REG_DATA, 0, 5, 0, 3, 0x10, 0x20};
    CHECK(g_dev.written_len == sizeof(wire) && memcmp(g_dev.written, wire, sizeof(wire)) == 0,
          "SET_REPORT bytes");
    CHECK(ihidev_set_report(&sc, I2C_HID_REPORT_TYPE_OUTPUT, 0x1c, out, 2) == 0 &&
              g_dev.written[2] == 0x2f && g_dev.written[4] == 0x1c && g_dev.written_len == 12,
          "report ID 15 and above takes a third byte");
    CHECK(ihidev_set_report(&sc, I2C_HID_REPORT_TYPE_FEATURE, 0, out, 2) == 0 &&
              g_dev.written_len == 10 && g_dev.written[6] == 4 && g_dev.written[8] == 0x10,
          "report without an ID sends none");
    CHECK(ihidev_set_report(&sc, 3, 3, out, IHIDEV_MAX_REPORT + 1) != 0,
          "oversized write rejected");

    g_dev.reply_len = 0;
    put_le16(g_dev.desc, 20, 0);
    sc.sc_quirks = IHIDEV_QUIRK_RETRY_GET_REPORT;
    g_dev.get_reports = 0;
    len = 8;
    CHECK(ihidev_get_report(&sc, I2C_HID_REPORT_TYPE_FEATURE, 3, buf, &len) != 0 &&
              g_dev.get_reports == 5,
          "quirky device is asked five times, then given up on");
    finish(&sc);
    CHECK(g_live == 0 && g_live_bytes == 0 && g_dev.violations == 0, "no leak, bus released");
}

int main(void) {
    test_transfer_arguments();
    test_designware_init();
    for (int poll = 1; poll >= 0; poll--) {
        test_designware_transfers(poll);
        test_designware_errors(poll);
    }
    test_pci_match_list();
    test_hid_attach();
    test_hid_report_descriptors();
    test_hid_input();
    test_touch_screen();
    test_hid_get_set_report();

    if (g_failures != 0) {
        fprintf(stderr, "FAIL: p1_hw1_i2c_hid_test (%d failure(s))\n", g_failures);
        return 1;
    }
    printf("PASS: p1_hw1_i2c_hid_test (%d checks, 0 failures)\n", g_checks);
    return 0;
}
