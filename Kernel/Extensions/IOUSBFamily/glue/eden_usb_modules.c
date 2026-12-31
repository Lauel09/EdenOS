/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Driver registration (in place of FreeBSD linker sets) and controller entry
 * points. Controller calls must be serialised by the caller.
 */

#include "eden_usb_global.h"
#include "eden_usb_stack.h"

extern struct module_data eden_mod_usbus_xhci;
extern struct module_data eden_mod_uhub_usbus;
extern struct module_data eden_mod_uhub_uhub;
extern struct module_data eden_mod_xhci_pci;
extern struct module_data eden_mod_usbhid_uhub;
extern struct module_data eden_mod_hidbus_usbhid;
extern struct module_data eden_mod_umass_uhub;
void eden_sysinit_usb_quirk_init(void);
void eden_usb_dev_init(void);

static device_t eden_usb_root;

void
eden_usb_stack_init(void)
{
	if (eden_usb_root != NULL)
		return;
	eden_usb_sync_init();
	eden_usb_dev_init();
	eden_sysinit_usb_quirk_init();
	module_register(&eden_mod_usbus_xhci);
	module_register(&eden_mod_uhub_usbus);
	module_register(&eden_mod_uhub_uhub);
	module_register(&eden_mod_xhci_pci);
	module_register(&eden_mod_usbhid_uhub);
	module_register(&eden_mod_hidbus_usbhid);
	module_register(&eden_mod_umass_uhub);
	eden_usb_root = device_add_child(NULL, "pci", DEVICE_UNIT_ANY);
}

void *
eden_usb_controller_attach(struct eden_usb_hw *hw)
{
	device_t dev;

	dev = device_add_child(eden_usb_root, NULL, DEVICE_UNIT_ANY);
	if (dev == NULL)
		return (NULL);
	dev->dev_aux = hw;
	eden_usb_pci_power_up(hw);
	if (device_probe_and_attach(dev) != 0) {
		device_delete_child(eden_usb_root, dev);
		return (NULL);
	}
	return (dev);
}

int
eden_usb_controller_detach(void *controller)
{
	return (device_delete_child(eden_usb_root, controller));
}
