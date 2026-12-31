/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Hand-maintained replacement for the FreeBSD-generated virtio_if.h.
 */
#ifndef _VIRTIO_IF_H_
#define _VIRTIO_IF_H_
#include "IOVirtIOCompat.h"

static inline int
eden_virtio_default_attach_completed(device_t dev)
{
	(void)dev;
	return (0);
}

static inline int
eden_virtio_attach_completed(device_t dev)
{
	int (*fn)(device_t) =
	    (int (*)(device_t))eden_dev_method(dev, "virtio_attach_completed");
	return (fn != 0 ? fn(dev) : 0);
}
#define VIRTIO_ATTACH_COMPLETED(dev) eden_virtio_attach_completed((dev))

static inline int
eden_virtio_config_change(device_t dev)
{
	int (*fn)(device_t) =
	    (int (*)(device_t))eden_dev_method(dev, "virtio_config_change");
	return (fn != 0 ? fn(dev) : 0);
}
#define VIRTIO_CONFIG_CHANGE(dev) eden_virtio_config_change((dev))
#endif
