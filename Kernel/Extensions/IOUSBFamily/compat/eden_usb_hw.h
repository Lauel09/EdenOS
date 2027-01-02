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
	/* Filled in by the platform. */
	void   *ctx;
	uint32_t (*config_read)(void *ctx, int reg, int width);
	void	(*config_write)(void *ctx, int reg, uint32_t val, int width);
	/*
	 * Maps the memory BAR at config offset "reg" through the platform's
	 * own device resources; non-zero when it has none for that BAR.
	 */
	int	(*bar_map)(void *ctx, int reg, volatile uint8_t **base,
		    size_t *size);
	/* Maps device registers at a physical address; 0 on success. */
	int	(*phys_map)(void *ctx, uint64_t pa, size_t size,
		    volatile uint8_t **base);
	/*
	 * The host bridge's memory window below 4 GiB, for a BAR the firmware
	 * left unassigned; non-zero when the bridge publishes none.
	 */
	int	(*bridge_window)(void *ctx, uint64_t *base, uint64_t *size);
	/*
	 * Calls handler(arg) on a thread that may block for every interrupt
	 * (MSI when the device has it, otherwise the shared line), or
	 * periodically after setting "polled" when the platform cannot deliver
	 * this device's interrupts. NULL handler removes it and waits for a
	 * running call. 0 on success.
	 */
	int	(*irq_set)(void *ctx, void (*handler)(void *), void *arg);
	int	polled;

	/* Kept by the glue (zero before attach). */
	volatile uint8_t *regs;
	uint32_t door_off;
	/* Doorbell writes so far: a poller speeds up after each. */
	uint32_t doorbells;
	void	(*handler)(void *);
	void   *handler_arg;
	/* Whether an interrupt ever arrived, and checks that found one due. */
	int	delivered;
	int	missed;
};

/*
 * For a platform whose irq_set() registered an interrupt, called now and then
 * on the handler's thread until "delivered" is set: non-zero when the
 * controller twice had an interrupt pending and none ever arrived (broken MSI
 * or INTx routing). The platform then polls instead.
 */
int eden_usb_irq_lost(struct eden_usb_hw *hw);

/* Puts the function in D0; firmware or a previous owner may leave it in D3. */
void eden_usb_pci_power_up(struct eden_usb_hw *hw);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_USB_HW_H */
