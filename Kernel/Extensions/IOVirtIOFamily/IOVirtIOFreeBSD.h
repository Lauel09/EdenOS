/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * C API to the ported FreeBSD VirtIO transport used by the C++ wrapper.
 */
#ifndef _IOVIRTIO_FREEBSD_H
#define _IOVIRTIO_FREEBSD_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct virtqueue;
struct sglist;

/* Newbus/device helpers. */
void *eden_vio_pci_attach(void *iopci);
int eden_vio_pci_detach(void *pci_dev);
void *eden_vio_child(void *pci_dev);
void eden_vio_register_driver(const char *busname, void *driver);
int eden_vio_device_features(void *child, uint32_t *lo, uint32_t *hi);
int eden_vio_negotiate(void *child, uint32_t lo, uint32_t hi);
void eden_vio_set_driver_ok(void *child);
int eden_vio_alloc_virtqueues(void *child, int nvqs, void **out_vqs,
    uint16_t *out_sizes);
int eden_vio_register_msix(void *child, uint32_t queue_index,
    uint16_t queue_vector, uint16_t config_vector);
uint8_t eden_vio_read_isr(void *child);
int eden_vio_irq_polling(void *child);
uint16_t eden_vio_max_vq_size(void *child, uint16_t index);
int eden_vio_enqueue_chain(void *vq, const uint64_t *addrs,
    const uint32_t *lens, const uint8_t *writes, unsigned count,
    void *cookie);

/* FreeBSD virtqueue entry points bridged through opaque handles. */
void eden_vio_vq_notify(void *vq);
void *eden_vio_vq_dequeue(void *vq, uint32_t *len);
int eden_vio_vq_nused(void *vq);
int eden_vio_vq_size(void *vq);
int eden_vio_vq_enable_intr(void *vq);
void eden_vio_vq_disable_intr(void *vq);

#define EDEN_M_NOWAIT 0x0001

#ifdef __cplusplus
}
#endif
#endif
