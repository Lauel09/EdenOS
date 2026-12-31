/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Entry points of the FreeBSD USB stack for the IOKit side.
 */
#ifndef EDEN_USB_STACK_H
#define EDEN_USB_STACK_H

#include "eden_usb_hw.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Once per kext load, before the first controller. */
void eden_usb_stack_init(void);

/*
 * Runs xhci_pci attach for one controller. Returns its handle, or NULL when
 * the driver refused the device. "hw" must outlive the handle.
 */
void *eden_usb_controller_attach(struct eden_usb_hw *hw);
int eden_usb_controller_detach(void *controller);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_USB_STACK_H */
