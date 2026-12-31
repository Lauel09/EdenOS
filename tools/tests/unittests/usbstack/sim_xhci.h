/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#ifndef SIM_XHCI_H
#define SIM_XHCI_H

#define SIM_XHCI_SIZE 0x3000

void *sim_xhci_start(void);
void sim_xhci_stop(void);

#endif /* SIM_XHCI_H */
