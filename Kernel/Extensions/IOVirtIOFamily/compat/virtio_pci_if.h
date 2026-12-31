/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Hand-maintained replacement for the FreeBSD-generated virtio_pci_if.h.
 */
#ifndef _VIRTIO_PCI_IF_H_
#define _VIRTIO_PCI_IF_H_
#include "IOVirtIOCompat.h"

struct virtqueue;
struct vtpci_interrupt;

static inline uint8_t
eden_virtio_pci_read_isr(device_t dev)
{
	uint8_t (*fn)(device_t) =
	    (uint8_t (*)(device_t))eden_dev_method(dev, "virtio_pci_read_isr");
	return (fn != 0 ? fn(dev) : 0);
}
#define VIRTIO_PCI_READ_ISR(dev) eden_virtio_pci_read_isr((dev))

static inline uint16_t
eden_virtio_pci_get_vq_size(device_t dev, int idx)
{
	uint16_t (*fn)(device_t, int) =
	    (uint16_t (*)(device_t, int))
	    eden_dev_method(dev, "virtio_pci_get_vq_size");
	return (fn != 0 ? fn(dev, idx) : 0);
}
#define VIRTIO_PCI_GET_VQ_SIZE(dev, idx) eden_virtio_pci_get_vq_size((dev), (idx))

static inline bus_size_t
eden_virtio_pci_get_vq_notify_off(device_t dev, int idx)
{
	bus_size_t (*fn)(device_t, int) =
	    (bus_size_t (*)(device_t, int))
	    eden_dev_method(dev, "virtio_pci_get_vq_notify_off");
	return (fn != 0 ? fn(dev, idx) : 0);
}
#define VIRTIO_PCI_GET_VQ_NOTIFY_OFF(dev, idx) \
	eden_virtio_pci_get_vq_notify_off((dev), (idx))

static inline void
eden_virtio_pci_set_vq(device_t dev, struct virtqueue *vq)
{
	void (*fn)(device_t, struct virtqueue *) =
	    (void (*)(device_t, struct virtqueue *))
	    eden_dev_method(dev, "virtio_pci_set_vq");
	if (fn != 0)
		fn(dev, vq);
}
#define VIRTIO_PCI_SET_VQ(dev, vq) eden_virtio_pci_set_vq((dev), (vq))

static inline void
eden_virtio_pci_disable_vq(device_t dev, int idx)
{
	void (*fn)(device_t, int) =
	    (void (*)(device_t, int))
	    eden_dev_method(dev, "virtio_pci_disable_vq");
	if (fn != 0)
		fn(dev, idx);
}
#define VIRTIO_PCI_DISABLE_VQ(dev, idx) eden_virtio_pci_disable_vq((dev), (idx))

static inline int
eden_virtio_pci_register_cfg_msix(device_t dev, struct vtpci_interrupt *intr)
{
	int (*fn)(device_t, struct vtpci_interrupt *) =
	    (int (*)(device_t, struct vtpci_interrupt *))
	    eden_dev_method(dev, "virtio_pci_register_cfg_msix");
	return (fn != 0 ? fn(dev, intr) : ENXIO);
}
#define VIRTIO_PCI_REGISTER_CFG_MSIX(dev, intr) \
	eden_virtio_pci_register_cfg_msix((dev), (intr))

static inline int
eden_virtio_pci_register_vq_msix(device_t dev, int idx,
    struct vtpci_interrupt *intr)
{
	int (*fn)(device_t, int, struct vtpci_interrupt *) =
	    (int (*)(device_t, int, struct vtpci_interrupt *))
	    eden_dev_method(dev, "virtio_pci_register_vq_msix");
	return (fn != 0 ? fn(dev, idx, intr) : ENXIO);
}
#define VIRTIO_PCI_REGISTER_VQ_MSIX(dev, idx, intr) \
	eden_virtio_pci_register_vq_msix((dev), (idx), (intr))
#endif
