/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Hand-maintained replacement for the FreeBSD-generated virtio_bus_if.h.
 */
#ifndef _VIRTIO_BUS_IF_H_
#define _VIRTIO_BUS_IF_H_
#include "IOVirtIOCompat.h"

struct vq_alloc_info;

static inline uint64_t
eden_virtio_bus_negotiate_features(device_t dev, uint64_t child_features)
{
	uint64_t (*fn)(device_t, uint64_t) =
	    (uint64_t (*)(device_t, uint64_t))
	    eden_dev_method(dev, "virtio_bus_negotiate_features");
	return (fn != 0 ? fn(dev, child_features) : 0);
}
#define VIRTIO_BUS_NEGOTIATE_FEATURES(dev, cf) \
	eden_virtio_bus_negotiate_features((dev), (cf))

static inline int
eden_virtio_bus_finalize_features(device_t dev)
{
	int (*fn)(device_t) =
	    (int (*)(device_t))eden_dev_method(dev, "virtio_bus_finalize_features");
	return (fn != 0 ? fn(dev) : 0);
}
#define VIRTIO_BUS_FINALIZE_FEATURES(dev) \
	eden_virtio_bus_finalize_features((dev))

static inline bool
eden_virtio_bus_with_feature(device_t dev, uint64_t feature)
{
	bool (*fn)(device_t, uint64_t) =
	    (bool (*)(device_t, uint64_t))
	    eden_dev_method(dev, "virtio_bus_with_feature");
	return (fn != 0 ? fn(dev, feature) : false);
}
#define VIRTIO_BUS_WITH_FEATURE(dev, feature) \
	eden_virtio_bus_with_feature((dev), (feature))

static inline int
eden_virtio_bus_alloc_virtqueues(device_t dev, int nvqs,
    struct vq_alloc_info *info)
{
	int (*fn)(device_t, int, struct vq_alloc_info *) =
	    (int (*)(device_t, int, struct vq_alloc_info *))
	    eden_dev_method(dev, "virtio_bus_alloc_virtqueues");
	return (fn != 0 ? fn(dev, nvqs, info) : ENXIO);
}
#define VIRTIO_BUS_ALLOC_VIRTQUEUES(dev, nvqs, info) \
	eden_virtio_bus_alloc_virtqueues((dev), (nvqs), (info))

static inline int
eden_virtio_bus_setup_intr(device_t dev, enum intr_type type)
{
	int (*fn)(device_t, enum intr_type) =
	    (int (*)(device_t, enum intr_type))
	    eden_dev_method(dev, "virtio_bus_setup_intr");
	return (fn != 0 ? fn(dev, type) : ENXIO);
}
#define VIRTIO_BUS_SETUP_INTR(dev, type) \
	eden_virtio_bus_setup_intr((dev), (type))

static inline void
eden_virtio_bus_stop(device_t dev)
{
	void (*fn)(device_t) =
	    (void (*)(device_t))eden_dev_method(dev, "virtio_bus_stop");
	if (fn != 0)
		fn(dev);
}
#define VIRTIO_BUS_STOP(dev) eden_virtio_bus_stop((dev))

static inline int
eden_virtio_bus_reinit(device_t dev, uint64_t features)
{
	int (*fn)(device_t, uint64_t) =
	    (int (*)(device_t, uint64_t))
	    eden_dev_method(dev, "virtio_bus_reinit");
	return (fn != 0 ? fn(dev, features) : ENXIO);
}
#define VIRTIO_BUS_REINIT(dev, features) \
	eden_virtio_bus_reinit((dev), (features))

static inline void
eden_virtio_bus_reinit_complete(device_t dev)
{
	void (*fn)(device_t) =
	    (void (*)(device_t))eden_dev_method(dev, "virtio_bus_reinit_complete");
	if (fn != 0)
		fn(dev);
}
#define VIRTIO_BUS_REINIT_COMPLETE(dev) \
	eden_virtio_bus_reinit_complete((dev))

static inline void
eden_virtio_bus_notify_vq(device_t dev, uint16_t queue, bus_size_t offset)
{
	void (*fn)(device_t, uint16_t, bus_size_t) =
	    (void (*)(device_t, uint16_t, bus_size_t))
	    eden_dev_method(dev, "virtio_bus_notify_vq");
	if (fn != 0)
		fn(dev, queue, offset);
}
#define VIRTIO_BUS_NOTIFY_VQ(dev, queue, offset) \
	eden_virtio_bus_notify_vq((dev), (queue), (offset))

static inline int
eden_virtio_bus_config_generation(device_t dev)
{
	int (*fn)(device_t) =
	    (int (*)(device_t))eden_dev_method(dev, "virtio_bus_config_generation");
	return (fn != 0 ? fn(dev) : 0);
}
#define VIRTIO_BUS_CONFIG_GENERATION(dev) \
	eden_virtio_bus_config_generation((dev))

static inline void
eden_virtio_bus_read_device_config(device_t dev, bus_size_t offset,
    void *dst, int len)
{
	void (*fn)(device_t, bus_size_t, void *, int) =
	    (void (*)(device_t, bus_size_t, void *, int))
	    eden_dev_method(dev, "virtio_bus_read_device_config");
	if (fn != 0)
		fn(dev, offset, dst, len);
}
#define VIRTIO_BUS_READ_DEVICE_CONFIG(dev, offset, dst, len) \
	eden_virtio_bus_read_device_config((dev), (offset), (dst), (len))

static inline void
eden_virtio_bus_write_device_config(device_t dev, bus_size_t offset,
    const void *src, int len)
{
	void (*fn)(device_t, bus_size_t, const void *, int) =
	    (void (*)(device_t, bus_size_t, const void *, int))
	    eden_dev_method(dev, "virtio_bus_write_device_config");
	if (fn != 0)
		fn(dev, offset, src, len);
}
#define VIRTIO_BUS_WRITE_DEVICE_CONFIG(dev, offset, src, len) \
	eden_virtio_bus_write_device_config((dev), (offset), (src), (len))
#endif
