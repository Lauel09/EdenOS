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

/*
 * A high speed device on the first port: a HID boot keyboard, a bulk-only SCSI
 * disk (BOT 1.0, SBC-3) or a vendor device whose interrupt pipe stays silent.
 */
enum { SIM_KEYBOARD, SIM_DISK, SIM_VENDOR };
#define SIM_DISK_BLOCKS 256
void sim_xhci_plug(int kind);
/* A hub on the first port, and a device on the hub's first port. */
void sim_xhci_plug_hub(void);
void sim_xhci_hub_plug(int kind);
void sim_xhci_hub_unplug(void);
/* Takes whatever is on the first port away. */
void sim_xhci_unplug(void);
/*
 * Before an attach, on an empty port: 64 byte contexts (HCCPARAMS1.CSZ), a
 * BIOS that owns the controller, a port that starts with power.
 */
void sim_xhci_platform(int ctx64, int bios, int powered);
int sim_xhci_bios_released(void);
/* Puts the empty port's link in SS.Inactive; only a warm reset leaves it. */
void sim_xhci_wedge(void);
int sim_xhci_warm_resets(void);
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
