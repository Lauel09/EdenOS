/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * intel_gem_exec.h - Pure-C Intel Gen11 GGTT allocator, 64-bit PTE programmer,
 * GEM buffer manager, RCS0 ring/Execlist submission engine (for Mesa ANV),
 * HWSP fence polling, and GEN6_GDRST hang recovery (`GPU-4`).
 */

#ifndef EDEN_INTEL_GEM_EXEC_H
#define EDEN_INTEL_GEM_EXEC_H

#include <stddef.h>
#include <stdint.h>

#include "eden/EdenGPUInterface.h"
#include "intel_icl_core.h"

#ifdef __cplusplus
extern "C" {
#endif

#define INTEL_GGTT_MAX_PAGES 16384u /* 64 MiB default managed GGTT aperture */
#define INTEL_GGTT_BITMAP_WORDS (INTEL_GGTT_MAX_PAGES / 64u)
#define INTEL_RCS0_RING_DWORDS 1024u /* 4 KiB ring buffer */
#define INTEL_RCS0_RING_BYTES (INTEL_RCS0_RING_DWORDS * 4u)
#define INTEL_MAX_GEM_BOS 256u
#define INTEL_HWSP_DWORDS 1024u /* 4 KiB Hardware Status Page */

typedef struct intel_gem_bo {
    int in_use;
    uint32_t handle;
    uint32_t flags;
    uint32_t ggtt_start_page;
    uint32_t num_pages;
    uint64_t size;
    uint64_t ggtt_addr;
    uint64_t phys_addr;
} intel_gem_bo_t;

typedef struct intel_gem_exec {
    int initialized;
    intel_icl_dev_t *dev;

    /* GGTT aperture allocator */
    uint64_t ggtt_base;
    uint32_t ggtt_total_pages;
    uint32_t ggtt_used_pages;
    uint64_t ggtt_bitmap[INTEL_GGTT_BITMAP_WORDS];

    /* Reserved engine buffers in GGTT */
    uint32_t ring_ggtt_addr;
    uint32_t hwsp_ggtt_addr;
    uint32_t lrca_ggtt_addr;

    /* RCS0 command ring state */
    uint32_t ring_dwords[INTEL_RCS0_RING_DWORDS];
    uint32_t ring_tail_dw;
    uint32_t ring_head_dw;

    /* Pointer to 4 KiB HWSP memory (kernel DMA page or test backing array) */
    uint32_t *hwsp_cpu;

    /* GEM BO tracking */
    intel_gem_bo_t bos[INTEL_MAX_GEM_BOS];
    uint32_t next_handle;

    /* Fence & hang/reset telemetry */
    uint64_t last_submitted_seqno;
    uint64_t last_completed_seqno;
    uint32_t submit_count;
    uint32_t reset_count;
    uint32_t last_acthd;
    uint32_t stuck_polls;
} intel_gem_exec_t;

/* Lifecycle */
int intel_gem_exec_init(intel_gem_exec_t *exec, intel_icl_dev_t *dev, uint64_t ggtt_base,
                        uint32_t ggtt_pages, uint32_t *hwsp_cpu);

/* GGTT range allocation & 64-bit Gen11 PTE programming */
int intel_ggtt_alloc_map(intel_gem_exec_t *exec, uint32_t num_pages, uint64_t phys_base,
                         uint32_t *out_start_page, uint64_t *out_ggtt_addr);
int intel_ggtt_unmap_free(intel_gem_exec_t *exec, uint32_t start_page, uint32_t num_pages);

/* GEM buffer object management */
int intel_gem_bo_alloc(intel_gem_exec_t *exec, uint64_t size, uint32_t flags, uint64_t phys_base,
                       uint32_t *out_handle, uint64_t *out_ggtt_addr);
int intel_gem_bo_free(intel_gem_exec_t *exec, uint32_t handle);
const intel_gem_bo_t *intel_gem_bo_lookup(const intel_gem_exec_t *exec, uint32_t handle);

/* RCS0 command submission (MI_BATCH_BUFFER_START + PIPE_CONTROL + ELSQ0) */
int intel_gem_submit_batch(intel_gem_exec_t *exec, uint32_t ctx_id, uint64_t batch_ggtt_va,
                           uint32_t batch_len, uint64_t fence_seqno);

/* Fence polling, hang detection, and GEN6_GDRST reset */
int intel_gem_poll_fence(intel_gem_exec_t *exec, uint64_t *out_completed_seqno);
int intel_gem_check_hang(intel_gem_exec_t *exec, int *out_hung, uint32_t *out_acthd);
int intel_gem_reset_engine(intel_gem_exec_t *exec, int full_reset);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_INTEL_GEM_EXEC_H */
