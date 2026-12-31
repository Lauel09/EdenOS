/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * The least of an xHCI register block that lets the driver attach: capability
 * registers, plus run, stop and reset as the specification defines them (xHCI
 * 1.2, 5.4.1 and 5.4.2). Ports stay empty and there is no command ring.
 */
#include <pthread.h>
#include <stdint.h>
#include <unistd.h>

#include "sim_xhci.h"

#define OPER 0x20
#define USBCMD (OPER / 4)
#define USBSTS (OPER / 4 + 1)

static uint32_t regs[SIM_XHCI_SIZE / 4];
static volatile int running;
static pthread_t thread;

static void *sim_run(void *arg) {
    (void)arg;
    while (__atomic_load_n(&running, __ATOMIC_ACQUIRE)) {
        uint32_t cmd = __atomic_load_n(&regs[USBCMD], __ATOMIC_ACQUIRE);

        if (cmd & 2) { /* HCRST clears itself and leaves the controller halted */
            __atomic_store_n(&regs[USBCMD], 0, __ATOMIC_RELEASE);
            cmd = 0;
        }
        /* HCH mirrors Run/Stop */
        __atomic_store_n(&regs[USBSTS], (cmd & 1) ? 0 : 1, __ATOMIC_RELEASE);
        usleep(50);
    }
    return NULL;
}

void *sim_xhci_start(void) {
    regs[0] = OPER | (0x0100u << 16);     /* CAPLENGTH, HCIVERSION */
    regs[1] = 8 | (1u << 8) | (4u << 24); /* slots, interrupters, ports */
    regs[4] = 1;                          /* HCCPARAMS1: 64-bit addresses */
    regs[5] = 0x2000;                     /* DBOFF */
    regs[6] = 0x1000;                     /* RTSOFF */
    regs[USBSTS] = 1;
    regs[(OPER + 8) / 4] = 1; /* PAGESIZE: 4 KiB */
    running = 1;
    pthread_create(&thread, NULL, sim_run, NULL);
    return regs;
}

void sim_xhci_stop(void) {
    __atomic_store_n(&running, 0, __ATOMIC_RELEASE);
    pthread_join(thread, NULL);
}
