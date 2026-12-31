/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * What one PCI host controller offers the FreeBSD bus calls. The IOKit
 * controller class fills it in and attaches it to the FreeBSD PCI device_t.
 */
#ifndef EDEN_USB_HW_H
#define EDEN_USB_HW_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct eden_usb_hw {
	void   *ctx;
	uint32_t (*config_read)(void *ctx, int reg, int width);
	void	(*config_write)(void *ctx, int reg, uint32_t val, int width);
	/* Maps the memory BAR at config offset "reg"; 0 on success. */
	int	(*bar_map)(void *ctx, int reg, volatile uint8_t **base,
		    size_t *size);
	/*
	 * Calls handler(arg) on a thread that may block for every interrupt
	 * (MSI when the device has it, otherwise the shared line). NULL
	 * handler removes it and waits for a running call. 0 on success.
	 */
	int	(*irq_set)(void *ctx, void (*handler)(void *), void *arg);
};

#ifdef __cplusplus
}
#endif

#endif /* EDEN_USB_HW_H */
