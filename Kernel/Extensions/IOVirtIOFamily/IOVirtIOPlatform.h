/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#ifndef _IOVIRTIO_PLATFORM_H
#define _IOVIRTIO_PLATFORM_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*eden_intr_cb)(void *arg);

/* Logging and time. */
void eden_vio_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void eden_vio_panic(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void eden_vio_delay_us(uint32_t us);
void eden_vio_sleep_ms(uint32_t ms);
uint64_t eden_vio_uptime_ns(void);

/* Ordinary kernel memory (non-DMA). */
void *eden_vio_malloc(size_t size, int zero);
void eden_vio_free(void *ptr);

/* PCI config space and BAR mapping; pci is an IOPCIDevice *. */
uint8_t  eden_pci_read8(void *pci, uint32_t off);
uint16_t eden_pci_read16(void *pci, uint32_t off);
uint32_t eden_pci_read32(void *pci, uint32_t off);
void eden_pci_write8(void *pci, uint32_t off, uint8_t val);
void eden_pci_write16(void *pci, uint32_t off, uint16_t val);
void eden_pci_write32(void *pci, uint32_t off, uint32_t val);
int eden_pci_find_cap(void *pci, uint8_t cap_id, int *out_off);
int eden_pci_find_next_cap(void *pci, uint8_t cap_id, int start, int *out_off);
int eden_pci_msix_table_bar(void *pci);
void eden_pci_enable_busmaster(void *pci);
void *eden_pci_bar_map(void *pci, int bar, uint64_t *base, uint64_t *size);
void eden_pci_bar_unmap(void *handle);
uint8_t *eden_pci_bar_base(void *handle);

/* MMIO helpers (volatile little-endian access + barriers). */
uint8_t  eden_mmio_read1(volatile const void *p);
uint16_t eden_mmio_read2(volatile const void *p);
uint32_t eden_mmio_read4(volatile const void *p);
void eden_mmio_write1(volatile void *p, uint8_t v);
void eden_mmio_write2(volatile void *p, uint16_t v);
void eden_mmio_write4(volatile void *p, uint32_t v);
void eden_io_barrier(void);

/* Physically contiguous DMA memory. */
void *eden_dma_alloc(uint32_t size, uint32_t align, uint64_t *out_paddr, void **out_vaddr);
void eden_dma_free(void *handle);
int eden_dma_lookup(void *vaddr, uint64_t *out_paddr, size_t *out_len);

/* Locks and sleep/wakeup. */
void *eden_lock_alloc(void);
void eden_lock_free(void *lock);
void eden_lock_lock(void *lock);
void eden_lock_unlock(void *lock);
int eden_lock_sleep(void *lock, void *chan, uint64_t timeout_ms);
void eden_wakeup(void *chan);

/* PCI interrupt source (INTx / MSI-X) with polling fallback. */
void *eden_intr_create(void *pci, eden_intr_cb cb, void *arg,
                       int *out_index, int *out_msix);
void eden_intr_destroy(void *intr);
void eden_intr_enable(void *intr, int enable);

/* Called by platform helpers that need a 64-bit physical address check. */
uint64_t eden_vio_kernel_vtop(void *vaddr);

#ifdef __cplusplus
}
#endif
#endif
