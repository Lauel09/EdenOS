/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * HID interfaces run by FreeBSD's usbhid, as the IOKit side sees them. Like
 * device handles, these outlive the device.
 */
#ifndef EDEN_USB_HID_H
#define EDEN_USB_HID_H

#include <stddef.h>
#include <stdint.h>

#include "eden_hid_input.h"

#ifdef __cplusplus
extern "C" {
#endif

struct eden_usb_hid;

struct eden_usb_hid_info {
    void *controller;           /* ctx of the controller's eden_usb_hw */
    uint16_t vendor;
    uint16_t product;
    uint16_t version;
    uint32_t location_id;
    int kinds;                  /* EDEN_HID_ bits */
    const uint8_t *descriptor;  /* report descriptor, valid with the handle */
    uint16_t descriptor_length;
    const char *name;
    const char *serial;
};

/*
 * Implemented by the IOKit side. "added" returns its nub. "input" and "sink"
 * calls come from one thread per interface, without locks held; "removed"
 * follows the last of them.
 */
void *eden_usb_hid_added(struct eden_usb_hid *hid,
    const struct eden_usb_hid_info *info);
void eden_usb_hid_sink(void *nub, struct eden_hid_sink *sink);
void eden_usb_hid_input(void *nub, const uint8_t *report, size_t length);
void eden_usb_hid_removed(void *nub);

void eden_usb_hid_retain(struct eden_usb_hid *hid);
void eden_usb_hid_release(struct eden_usb_hid *hid);
/* Asks for an LED state (EDEN_HID_LED_ bits); does not wait. */
void eden_usb_hid_set_leds(struct eden_usb_hid *hid, unsigned leds);
/* "type" is 1 input, 2 output, 3 feature. An EDEN_USB_ code. */
int eden_usb_hid_get_report(struct eden_usb_hid *hid, uint8_t type, uint8_t id,
    void *data, uint16_t length);
int eden_usb_hid_set_report(struct eden_usb_hid *hid, uint8_t type, uint8_t id,
    const void *data, uint16_t length);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_USB_HID_H */
