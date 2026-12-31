/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#ifndef SIM_XHCI_H
#define SIM_XHCI_H

#include <stdint.h>

#define SIM_XHCI_SIZE 0x3000

void *sim_xhci_start(void);
void sim_xhci_stop(void);

/* A high speed HID boot keyboard on the first port. */
void sim_xhci_plug(void);
void sim_xhci_unplug(void);
/* The next report of its interrupt endpoint. */
void sim_xhci_report(const uint8_t report[8]);
/* The output report last written with SET_REPORT, or -1. */
int sim_xhci_leds(void);

#endif /* SIM_XHCI_H */
