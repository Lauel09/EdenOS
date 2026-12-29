/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenDisplayVBlank.h -- Shared present-vblank page written by SkyLightServer
 * and read by CoreVideo CVDisplayLink and QuartzCore CADisplayLink.
 *
 * The writer publishes with an odd/even sequence lock; readers retry until
 * both sequence reads match an even value, so they never see a mix of two
 * updates.
 */
#ifndef EDEN_DISPLAY_VBLANK_H
#define EDEN_DISPLAY_VBLANK_H

#include <stdatomic.h>
#include <stdint.h>

#define EDEN_DISPLAY_VBLANK_PATH "/tmp/.eden_display_vblank"
#define EDEN_DISPLAY_VBLANK_MAGIC 0x45445642564C4E4BULL /* "EDVBVLNK" */
#define EDEN_DISPLAY_VBLANK_PAGE_SIZE 4096ULL
#define EDEN_DISPLAY_VBLANK_DEFAULT_REFRESH_NS 16666667ULL
#define EDEN_DISPLAY_VBLANK_MIN_REFRESH_NS 1000000ULL
#define EDEN_DISPLAY_VBLANK_MAX_REFRESH_NS 100000000ULL

typedef struct eden_vblank_page {
    _Atomic uint64_t magic;
    _Atomic uint64_t seq; /* odd while the writer updates, even when stable */
    _Atomic uint64_t host_time;
    _Atomic uint64_t refresh_ns;
} eden_vblank_page_t;

typedef struct eden_vblank_sample {
    uint64_t host_time;
    uint64_t refresh_ns;
    uint64_t seq;
} eden_vblank_sample_t;

static inline int eden_vblank_refresh_valid(uint64_t refresh_ns) {
    return refresh_ns >= EDEN_DISPLAY_VBLANK_MIN_REFRESH_NS &&
           refresh_ns <= EDEN_DISPLAY_VBLANK_MAX_REFRESH_NS;
}

static inline int eden_vblank_page_valid(const eden_vblank_page_t *page) {
    return page != 0 &&
           atomic_load_explicit(&page->magic, memory_order_acquire) ==
               EDEN_DISPLAY_VBLANK_MAGIC;
}

static inline void eden_vblank_page_init(eden_vblank_page_t *page, uint64_t refresh_ns) {
    if (page == 0)
        return;
    uint64_t seq = atomic_load_explicit(&page->seq, memory_order_relaxed);
    if (seq & 1ULL)
        seq++;
    atomic_store_explicit(&page->seq, seq + 1ULL, memory_order_relaxed);
    atomic_thread_fence(memory_order_release);
    atomic_store_explicit(&page->host_time, 0ULL, memory_order_relaxed);
    atomic_store_explicit(&page->refresh_ns, refresh_ns, memory_order_relaxed);
    atomic_store_explicit(&page->magic, EDEN_DISPLAY_VBLANK_MAGIC, memory_order_relaxed);
    atomic_store_explicit(&page->seq, seq + 2ULL, memory_order_release);
}

static inline void eden_vblank_page_publish(eden_vblank_page_t *page, uint64_t host_time,
                                            uint64_t refresh_ns) {
    if (page == 0)
        return;
    uint64_t seq = atomic_load_explicit(&page->seq, memory_order_relaxed);
    if (seq & 1ULL)
        seq++;
    atomic_store_explicit(&page->seq, seq + 1ULL, memory_order_relaxed);
    atomic_thread_fence(memory_order_release);
    atomic_store_explicit(&page->host_time, host_time, memory_order_relaxed);
    atomic_store_explicit(&page->refresh_ns, refresh_ns, memory_order_relaxed);
    atomic_store_explicit(&page->seq, seq + 2ULL, memory_order_release);
}

static inline int eden_vblank_page_read(const eden_vblank_page_t *page,
                                        eden_vblank_sample_t *out) {
    if (page == 0 || out == 0 || !eden_vblank_page_valid(page))
        return 0;
    for (int attempt = 0; attempt < 128; attempt++) {
        uint64_t seq1 = atomic_load_explicit(&page->seq, memory_order_acquire);
        if (seq1 & 1ULL)
            continue;
        uint64_t host_time = atomic_load_explicit(&page->host_time, memory_order_relaxed);
        uint64_t refresh_ns = atomic_load_explicit(&page->refresh_ns, memory_order_relaxed);
        atomic_thread_fence(memory_order_acquire);
        uint64_t seq2 = atomic_load_explicit(&page->seq, memory_order_acquire);
        if (seq1 == seq2) {
            out->host_time = host_time;
            out->refresh_ns = refresh_ns;
            out->seq = seq1;
            return 1;
        }
    }
    return 0;
}

#endif /* EDEN_DISPLAY_VBLANK_H */
