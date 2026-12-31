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
/* A bulk-only SCSI disk (BOT 1.0, SBC-3) on the same port. */
#define SIM_DISK_BLOCKS 256
void sim_xhci_plug_disk(void);
uint8_t *sim_xhci_medium(void);
/* What happens to the next data phase. */
enum { SIM_DISK_GOOD, SIM_DISK_STALL, SIM_DISK_SHORT, SIM_DISK_HANG };
void sim_xhci_disk_fault(int fault);
/* Whether a data phase was reached that will never end. */
int sim_xhci_disk_hung(void);
/* Stalls so far, and endpoint halts the driver cleared. */
void sim_xhci_disk_counts(int *stalls, int *clears);
/* The next report of its interrupt endpoint. */
void sim_xhci_report(const uint8_t report[8]);
/* The output report last written with SET_REPORT, or -1. */
int sim_xhci_leds(void);

#endif /* SIM_XHCI_H */
