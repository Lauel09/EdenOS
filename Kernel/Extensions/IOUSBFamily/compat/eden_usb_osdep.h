/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * The only interface between the FreeBSD USB sources and the host kernel.
 * The FreeBSD side never sees XNU headers; glue/eden_usb_osdep.cpp implements
 * this with IOKit, the host unit tests implement it with POSIX threads.
 */
#ifndef EDEN_USB_OSDEP_H
#define EDEN_USB_OSDEP_H

#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Memory (zeroed). */
void *eden_os_alloc(size_t size);
void eden_os_free(void *ptr);

/* Non-recursive sleep lock; recursion is counted by the caller. */
void *eden_os_lock_alloc(void);
void eden_os_lock_free(void *lock);
void eden_os_lock(void *lock);
void eden_os_unlock(void *lock);

/*
 * Sleep on "event" with "lock" held. ms == 0 waits without deadline.
 * Returns non-zero when the deadline passed.
 */
int eden_os_sleep(void *lock, void *event, uint32_t ms);
void eden_os_wakeup(void *lock, void *event, int one);

void *eden_os_thread_self(void);
int eden_os_thread_start(void (*fn)(void *), void *arg);
void eden_os_thread_exit(void);

/* One-shot timer calling fn(arg) on a thread that may block. */
void *eden_os_timer_alloc(void (*fn)(void *), void *arg);
void eden_os_timer_arm(void *timer, uint32_t ms);
/* Non-zero when a pending expiry was cancelled. */
int eden_os_timer_cancel(void *timer);
/* Cancels, waits for a running handler to return, then frees. */
void eden_os_timer_free(void *timer);

void eden_os_delay_us(uint32_t us);
void eden_os_sleep_ms(uint32_t ms);
uint64_t eden_os_uptime_ms(void);

void eden_os_log(const char *fmt, va_list ap);
int eden_os_vsnprintf(char *buf, size_t len, const char *fmt, va_list ap);

/*
 * Contiguous, coherent DMA memory. "align" is a power of two, "highaddr" the
 * highest address the device can reach.
 */
void *eden_os_dma_alloc(size_t size, size_t align, uint64_t highaddr,
    void **handle);
void eden_os_dma_free(void *handle);

/* Physical address and contiguous length of a wired kernel address. */
uint64_t eden_os_phys(const void *vaddr, size_t len, size_t *run);
void eden_os_dma_sync(void);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_USB_OSDEP_H */
