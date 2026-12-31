/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * What the FreeBSD USB sources report about devices.
 */

#include "eden_usb_global.h"

void eden_usb_dev_configured(struct usb_device *);	/* eden_usb_dev.c */

/* Runs on the bus explore thread once a configuration is selected. */
void
eden_usb_event_usb_dev_configured(struct usb_device *udev,
    struct usb_attach_arg *uaa)
{
	printf("IOUSBFamily: %s addr %u port %u speed %u: "
	    "%04x:%04x class %u <%s %s>\n",
	    device_get_nameunit(udev->bus->bdev), udev->device_index,
	    udev->port_no, udev->speed, UGETW(udev->ddesc.idVendor),
	    UGETW(udev->ddesc.idProduct), udev->ddesc.bDeviceClass,
	    udev->manufacturer != NULL ? udev->manufacturer : "?",
	    udev->product != NULL ? udev->product : "?");
	(void)uaa;
	eden_usb_dev_configured(udev);
}
