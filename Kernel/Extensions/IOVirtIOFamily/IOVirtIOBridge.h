/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * C bridge between the FreeBSD compatibility layer and the thin IOKit layer.
 * Only basic integer types and opaque handles cross this boundary.
 */
#ifndef _IOVIRTIO_BRIDGE_H
#define _IOVIRTIO_BRIDGE_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*eden_io_intr_cb)(void *arg);
typedef int (*eden_io_intr_filter)(void *arg);

/* Logging, panic and time. */
void eden_io_puts(const char *s);
void eden_io_panic(const char *s) __attribute__((noreturn));
void eden_io_delay_us(uint32_t us);
void eden_io_sleep_ms(uint32_t ms);
uint64_t eden_io_now_ms(void);

/* Ordinary kernel memory. */
void *eden_io_alloc(size_t size, int zero);
void eden_io_free_mem(void *ptr, size_t size);

/* IOLock / sleep helpers. */
void *eden_io_lock_alloc(void);
void eden_io_lock_free(void *lock);
void eden_io_lock_lock(void *lock);
void eden_io_lock_unlock(void *lock);
void *eden_io_global_lock(void);
int eden_io_lock_sleep_ms(void *lock, void *chan, uint64_t timeout_ms);
void eden_io_lock_wakeup(void *lock, void *chan);

/* PCI config space and BAR mapping; pci is an IOPCIDevice *. */
uint8_t eden_io_pci_read8(void *pci, uint32_t off);
uint16_t eden_io_pci_read16(void *pci, uint32_t off);
uint32_t eden_io_pci_read32(void *pci, uint32_t off);
void eden_io_pci_write8(void *pci, uint32_t off, uint8_t val);
void eden_io_pci_write16(void *pci, uint32_t off, uint16_t val);
void eden_io_pci_write32(void *pci, uint32_t off, uint32_t val);
void eden_io_pci_enable(void *pci);
int eden_io_pci_msix_table_bar(void *pci);
void *eden_io_barmap_create(void *pci, int bar, uint8_t **out_base,
    uint64_t *out_len, uint64_t *out_paddr);
void eden_io_barmap_destroy(void *map);

/* Shared memory capability scan: return 1 if found. */
int eden_io_pci_shm_lookup(void *pci, uint8_t shmid, uint64_t *out_phys,
    uint64_t *out_len);

/* MMIO helpers. */
uint8_t eden_io_mmio_read1(volatile const void *p);
uint16_t eden_io_mmio_read2(volatile const void *p);
uint32_t eden_io_mmio_read4(volatile const void *p);
void eden_io_mmio_write1(volatile void *p, uint8_t v);
void eden_io_mmio_write2(volatile void *p, uint16_t v);
void eden_io_mmio_write4(volatile void *p, uint32_t v);
void eden_io_barrier(void);

struct eden_io_seg {
	uint64_t addr;
	uint64_t len;
};

/* Physically contiguous DMA memory. */
void *eden_io_dma_alloc(size_t size, size_t alignment, uint64_t *out_paddr,
    void **out_vaddr, size_t *out_len);
void eden_io_dma_free(void *handle);
int eden_io_va_segments(const void *vaddr, size_t len,
    struct eden_io_seg *segs, int maxsegs, int *out_segs);
int eden_io_mem_segments(void *mem, uint64_t offset, size_t len,
    struct eden_io_seg *segs, int maxsegs, int *out_segs);

/* Interrupt source backed by an IOKit work loop. */
void *eden_io_intr_create(void *pci, eden_io_intr_filter filter,
    eden_io_intr_cb handler, void *arg, int *out_msix);
void eden_io_intr_destroy(void *intr);
void eden_io_intr_enable(void *intr, int enable);

/* Block device helpers implemented in IOVirtIOBlock. */
void eden_block_disk_registered(void *disk);

#ifdef __cplusplus
}
#endif
#endif
