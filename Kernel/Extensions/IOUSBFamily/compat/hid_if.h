/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 *
 * The methods of FreeBSD's dev/hid/hid_if.m, dispatched by name through the
 * device's method table (in place of the makeobjops output).
 */
#ifndef EDEN_HID_IF_H
#define EDEN_HID_IF_H

#include <dev/hid/hid.h>

static inline void
HID_INTR_SETUP(device_t dev, device_t child, hid_intr_t *intr, void *context, struct hid_rdesc_info *rdesc)
{
	((void (*)(device_t, device_t, hid_intr_t *, void *, struct hid_rdesc_info *))device_get_method(dev,
	    "hid_intr_setup"))(dev, child, intr, context, rdesc);
}

static inline void
HID_INTR_UNSETUP(device_t dev, device_t child)
{
	((void (*)(device_t, device_t))device_get_method(dev,
	    "hid_intr_unsetup"))(dev, child);
}

static inline int
HID_INTR_START(device_t dev, device_t child)
{
	return ((int (*)(device_t, device_t))device_get_method(dev,
	    "hid_intr_start"))(dev, child);
}

static inline int
HID_INTR_STOP(device_t dev, device_t child)
{
	return ((int (*)(device_t, device_t))device_get_method(dev,
	    "hid_intr_stop"))(dev, child);
}

static inline void
HID_INTR_POLL(device_t dev, device_t child)
{
	((void (*)(device_t, device_t))device_get_method(dev,
	    "hid_intr_poll"))(dev, child);
}

static inline int
HID_GET_RDESC(device_t dev, device_t child, void *data, hid_size_t len)
{
	return ((int (*)(device_t, device_t, void *, hid_size_t))device_get_method(dev,
	    "hid_get_rdesc"))(dev, child, data, len);
}

static inline int
HID_READ(device_t dev, device_t child, void *data, hid_size_t maxlen, hid_size_t *actlen)
{
	return ((int (*)(device_t, device_t, void *, hid_size_t, hid_size_t *))device_get_method(dev,
	    "hid_read"))(dev, child, data, maxlen, actlen);
}

static inline int
HID_WRITE(device_t dev, device_t child, const void *data, hid_size_t len)
{
	return ((int (*)(device_t, device_t, const void *, hid_size_t))device_get_method(dev,
	    "hid_write"))(dev, child, data, len);
}

static inline int
HID_GET_REPORT(device_t dev, device_t child, void *data, hid_size_t maxlen, hid_size_t *actlen, uint8_t type, uint8_t id)
{
	return ((int (*)(device_t, device_t, void *, hid_size_t, hid_size_t *, uint8_t, uint8_t))device_get_method(dev,
	    "hid_get_report"))(dev, child, data, maxlen, actlen, type, id);
}

static inline int
HID_SET_REPORT(device_t dev, device_t child, const void *data, hid_size_t len, uint8_t type, uint8_t id)
{
	return ((int (*)(device_t, device_t, const void *, hid_size_t, uint8_t, uint8_t))device_get_method(dev,
	    "hid_set_report"))(dev, child, data, len, type, id);
}

static inline int
HID_SET_IDLE(device_t dev, device_t child, uint16_t duration, uint8_t id)
{
	return ((int (*)(device_t, device_t, uint16_t, uint8_t))device_get_method(dev,
	    "hid_set_idle"))(dev, child, duration, id);
}

static inline int
HID_SET_PROTOCOL(device_t dev, device_t child, uint16_t protocol)
{
	return ((int (*)(device_t, device_t, uint16_t))device_get_method(dev,
	    "hid_set_protocol"))(dev, child, protocol);
}

static inline int
HID_IOCTL(device_t dev, device_t child, unsigned long cmd, uintptr_t data)
{
	return ((int (*)(device_t, device_t, unsigned long, uintptr_t))device_get_method(dev,
	    "hid_ioctl"))(dev, child, cmd, data);
}

#endif /* EDEN_HID_IF_H */
