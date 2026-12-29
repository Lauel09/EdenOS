/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * intel_gem_exec.c - Pure-C Intel Gen11 GGTT allocator, 64-bit PTE programmer,
 * GEM buffer manager, RCS0 ring/Execlist submission engine (for Mesa ANV),
 * HWSP fence polling, and GEN6_GDRST hang recovery (`GPU-4`).
 */

#include "intel_gem_exec.h"

#include <string.h>

#define RESET_POLL_ITERS 500u
#define RESET_POLL_USEC 20u
#define HANG_STUCK_THRESHOLD 3u

static uint32_t exec_read32(intel_gem_exec_t *exec, uint32_t off) {
    if (exec == NULL || exec->dev == NULL || exec->dev->mmio.read32 == NULL)
        return INTEL_MMIO_INVALID_READ32;
    return exec->dev->mmio.read32(exec->dev->mmio_ctx, off);
}

static void exec_write32(intel_gem_exec_t *exec, uint32_t off, uint32_t val) {
    if (exec == NULL || exec->dev == NULL || exec->dev->mmio.write32 == NULL)
        return;
    exec->dev->mmio.write32(exec->dev->mmio_ctx, off, val);
}

static void exec_write64(intel_gem_exec_t *exec, uint32_t off, uint64_t val) {
    if (exec == NULL || exec->dev == NULL)
        return;
    if (exec->dev->mmio.write64 != NULL) {
        exec->dev->mmio.write64(exec->dev->mmio_ctx, off, val);
    } else if (exec->dev->mmio.write32 != NULL) {
        exec->dev->mmio.write32(exec->dev->mmio_ctx, off, (uint32_t)(val & 0xFFFFFFFFULL));
        exec->dev->mmio.write32(exec->dev->mmio_ctx, off + 4u, (uint32_t)(val >> 32));
    }
}

static void exec_udelay(intel_gem_exec_t *exec, uint32_t usec) {
    if (exec != NULL && exec->dev != NULL && exec->dev->mmio.udelay != NULL)
        exec->dev->mmio.udelay(exec->dev->mmio_ctx, usec);
}

static int bitmap_test(const intel_gem_exec_t *exec, uint32_t page) {
    return (exec->ggtt_bitmap[page >> 6] & (1ULL << (page & 63u))) != 0ULL;
}

static void bitmap_set(intel_gem_exec_t *exec, uint32_t page) {
    exec->ggtt_bitmap[page >> 6] |= (1ULL << (page & 63u));
}

static void bitmap_clear(intel_gem_exec_t *exec, uint32_t page) {
    exec->ggtt_bitmap[page >> 6] &= ~(1ULL << (page & 63u));
}

static void write_ggtt_pte(intel_gem_exec_t *exec, uint32_t abs_page, uint64_t pte) {
    uint32_t off = GEN11_GGTT_MMIO_OFFSET + (abs_page * 8u);
    exec_write64(exec, off, pte);
}

static void ring_emit(intel_gem_exec_t *exec, uint32_t dw) {
    exec->ring_dwords[exec->ring_tail_dw] = dw;
    exec->ring_tail_dw = (exec->ring_tail_dw + 1u) % INTEL_RCS0_RING_DWORDS;
}

static void program_rcs0_registers(intel_gem_exec_t *exec) {
    uint32_t ring_ctl =
        (((INTEL_RCS0_RING_BYTES - 4096u) & RING_CTL_SIZE_MASK) | RING_CTL_ENABLE);

    exec_write32(exec, RCS0_RING_HWS_PGA, exec->hwsp_ggtt_addr);
    exec_write32(exec, RCS0_RING_HEAD, 0u);
    exec_write32(exec, RCS0_RING_TAIL, 0u);
    exec_write32(exec, RCS0_RING_START, exec->ring_ggtt_addr);
    exec_write32(exec, RCS0_RING_CTL, ring_ctl);
    /* Enable Gen11 Execlist submission mode */
    exec_write32(exec, RCS0_RING_MODE_GEN7,
                 (GFX_RUN_LIST_ENABLE << 16) | GFX_RUN_LIST_ENABLE);
}

int intel_gem_exec_init(intel_gem_exec_t *exec, intel_icl_dev_t *dev, uint64_t ggtt_base,
                        uint32_t ggtt_pages, uint32_t *hwsp_cpu) {
    uint32_t start_pg;
    uint64_t addr;
    int rc;

    if (exec == NULL || dev == NULL || !dev->initialized)
        return EDEN_GPU_ERR_INVAL;
    if (!dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;
    if ((ggtt_base & (GEN11_GGTT_PAGE_SIZE - 1u)) != 0u)
        return EDEN_GPU_ERR_INVAL;
    if (ggtt_pages < 16u || ggtt_pages > INTEL_GGTT_MAX_PAGES)
        return EDEN_GPU_ERR_INVAL;

    memset(exec, 0, sizeof(*exec));
    exec->dev = dev;
    exec->ggtt_base = ggtt_base;
    exec->ggtt_total_pages = ggtt_pages;
    exec->hwsp_cpu = hwsp_cpu;
    exec->next_handle = 1u;

    if (hwsp_cpu != NULL)
        memset(hwsp_cpu, 0, INTEL_HWSP_DWORDS * sizeof(uint32_t));

    /* Reserve 3 contiguous GGTT pages: [0]=HWSP, [1]=RCS0 Ring, [2]=Default LRCA */
    rc = intel_ggtt_alloc_map(exec, 1u, ggtt_base, &start_pg, &addr);
    if (rc != EDEN_GPU_OK)
        return rc;
    exec->hwsp_ggtt_addr = (uint32_t)addr;

    rc = intel_ggtt_alloc_map(exec, 1u, ggtt_base + 4096ULL, &start_pg, &addr);
    if (rc != EDEN_GPU_OK)
        return rc;
    exec->ring_ggtt_addr = (uint32_t)addr;

    rc = intel_ggtt_alloc_map(exec, 1u, ggtt_base + 8192ULL, &start_pg, &addr);
    if (rc != EDEN_GPU_OK)
        return rc;
    exec->lrca_ggtt_addr = (uint32_t)addr;

    rc = intel_icl_forcewake_get(dev);
    if (rc != EDEN_GPU_OK)
        return rc;
    program_rcs0_registers(exec);
    (void)intel_icl_forcewake_put(dev);

    exec->initialized = 1;
    return EDEN_GPU_OK;
}

int intel_ggtt_alloc_map(intel_gem_exec_t *exec, uint32_t num_pages, uint64_t phys_base,
                         uint32_t *out_start_page, uint64_t *out_ggtt_addr) {
    uint32_t run = 0u;
    uint32_t start = 0u;
    uint32_t i;
    uint32_t base_abs_page;

    if (exec == NULL || exec->dev == NULL || num_pages == 0u || out_start_page == NULL ||
        out_ggtt_addr == NULL) {
        return EDEN_GPU_ERR_INVAL;
    }
    if (!exec->dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;
    if (num_pages > exec->ggtt_total_pages)
        return EDEN_GPU_ERR_NOSPC;
    if ((phys_base & (GEN11_GGTT_PAGE_SIZE - 1u)) != 0u)
        return EDEN_GPU_ERR_INVAL;

    for (i = 0; i < exec->ggtt_total_pages; i++) {
        if (!bitmap_test(exec, i)) {
            if (run == 0u)
                start = i;
            run++;
            if (run == num_pages)
                break;
        } else {
            run = 0u;
        }
    }
    if (run < num_pages)
        return EDEN_GPU_ERR_NOSPC;

    base_abs_page = (uint32_t)(exec->ggtt_base >> GEN11_GGTT_PAGE_SHIFT);
    for (i = 0; i < num_pages; i++) {
        uint64_t phys = phys_base + ((uint64_t)i << GEN11_GGTT_PAGE_SHIFT);
        uint64_t pte =
            (phys & GEN11_GGTT_PTE_ADDR_MASK) | GEN11_GGTT_PTE_PRESENT | GEN11_GGTT_PTE_CACHE_LLC;
        bitmap_set(exec, start + i);
        write_ggtt_pte(exec, base_abs_page + start + i, pte);
    }

    exec->ggtt_used_pages += num_pages;
    *out_start_page = start;
    *out_ggtt_addr = exec->ggtt_base + ((uint64_t)start << GEN11_GGTT_PAGE_SHIFT);
    return EDEN_GPU_OK;
}

int intel_ggtt_unmap_free(intel_gem_exec_t *exec, uint32_t start_page, uint32_t num_pages) {
    uint32_t i;
    uint32_t base_abs_page;

    if (exec == NULL || exec->dev == NULL || num_pages == 0u)
        return EDEN_GPU_ERR_INVAL;
    if (start_page >= exec->ggtt_total_pages || num_pages > exec->ggtt_total_pages - start_page)
        return EDEN_GPU_ERR_INVAL;

    base_abs_page = (uint32_t)(exec->ggtt_base >> GEN11_GGTT_PAGE_SHIFT);
    for (i = 0; i < num_pages; i++) {
        if (bitmap_test(exec, start_page + i)) {
            bitmap_clear(exec, start_page + i);
            if (exec->ggtt_used_pages > 0u)
                exec->ggtt_used_pages--;
            write_ggtt_pte(exec, base_abs_page + start_page + i, 0ULL);
        }
    }
    return EDEN_GPU_OK;
}

int intel_gem_bo_alloc(intel_gem_exec_t *exec, uint64_t size, uint32_t flags, uint64_t phys_base,
                       uint32_t *out_handle, uint64_t *out_ggtt_addr) {
    uint64_t aligned_size;
    uint32_t num_pages;
    uint32_t start_page;
    uint64_t ggtt_addr;
    uint32_t slot = INTEL_MAX_GEM_BOS;
    uint32_t i;
    int rc;

    if (exec == NULL || !exec->initialized || out_handle == NULL || out_ggtt_addr == NULL)
        return EDEN_GPU_ERR_INVAL;
    if (size == 0u || size > EDEN_GPU_MAX_BO_SIZE)
        return EDEN_GPU_ERR_INVAL;

    aligned_size = (size + (GEN11_GGTT_PAGE_SIZE - 1u)) & ~(uint64_t)(GEN11_GGTT_PAGE_SIZE - 1u);
    if (aligned_size == 0u || (aligned_size >> GEN11_GGTT_PAGE_SHIFT) > exec->ggtt_total_pages)
        return EDEN_GPU_ERR_NOSPC;
    num_pages = (uint32_t)(aligned_size >> GEN11_GGTT_PAGE_SHIFT);

    for (i = 0; i < INTEL_MAX_GEM_BOS; i++) {
        if (!exec->bos[i].in_use) {
            slot = i;
            break;
        }
    }
    if (slot == INTEL_MAX_GEM_BOS)
        return EDEN_GPU_ERR_NOSPC;

    rc = intel_ggtt_alloc_map(exec, num_pages, phys_base, &start_page, &ggtt_addr);
    if (rc != EDEN_GPU_OK)
        return rc;

    exec->bos[slot].in_use = 1;
    exec->bos[slot].handle = exec->next_handle++;
    if (exec->next_handle == 0u)
        exec->next_handle = 1u;
    exec->bos[slot].flags = flags;
    exec->bos[slot].ggtt_start_page = start_page;
    exec->bos[slot].num_pages = num_pages;
    exec->bos[slot].size = aligned_size;
    exec->bos[slot].ggtt_addr = ggtt_addr;
    exec->bos[slot].phys_addr = phys_base;

    *out_handle = exec->bos[slot].handle;
    *out_ggtt_addr = ggtt_addr;
    return EDEN_GPU_OK;
}

int intel_gem_bo_free(intel_gem_exec_t *exec, uint32_t handle) {
    uint32_t i;

    if (exec == NULL || !exec->initialized || handle == 0u)
        return EDEN_GPU_ERR_INVAL;

    for (i = 0; i < INTEL_MAX_GEM_BOS; i++) {
        if (exec->bos[i].in_use && exec->bos[i].handle == handle) {
            (void)intel_ggtt_unmap_free(exec, exec->bos[i].ggtt_start_page,
                                        exec->bos[i].num_pages);
            memset(&exec->bos[i], 0, sizeof(exec->bos[i]));
            return EDEN_GPU_OK;
        }
    }
    return EDEN_GPU_ERR_NOENT;
}

const intel_gem_bo_t *intel_gem_bo_lookup(const intel_gem_exec_t *exec, uint32_t handle) {
    uint32_t i;

    if (exec == NULL || !exec->initialized || handle == 0u)
        return NULL;
    for (i = 0; i < INTEL_MAX_GEM_BOS; i++) {
        if (exec->bos[i].in_use && exec->bos[i].handle == handle)
            return &exec->bos[i];
    }
    return NULL;
}

/*
 * Emit a Mesa ANV Vulkan batch buffer onto RCS0 and trigger Gen11 Execlist
 * submission via ELSQ0_LO/HI + EL_CTRL_LOAD.
 */
int intel_gem_submit_batch(intel_gem_exec_t *exec, uint32_t ctx_id, uint64_t batch_ggtt_va,
                           uint32_t batch_len, uint64_t fence_seqno) {
    uint32_t hwsp_seq_addr;
    uint32_t el_desc_lo;
    uint32_t el_desc_hi;
    int rc;

    if (exec == NULL || !exec->initialized || exec->dev == NULL)
        return EDEN_GPU_ERR_INVAL;
    if (!exec->dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;
    if (batch_ggtt_va == 0u || (batch_ggtt_va & 7ULL) != 0ULL)
        return EDEN_GPU_ERR_INVAL;
    if (batch_len == 0u || (batch_len & 3u) != 0u || batch_len > EDEN_GPU_MAX_BO_SIZE)
        return EDEN_GPU_ERR_INVAL;
    if (fence_seqno == 0u || fence_seqno <= exec->last_submitted_seqno)
        return EDEN_GPU_ERR_INVAL;

    rc = intel_icl_forcewake_get(exec->dev);
    if (rc != EDEN_GPU_OK)
        return rc;

    /* 1. Arbitration checkpoint + MI_BATCH_BUFFER_START (64-bit address, 3 dwords) */
    ring_emit(exec, MI_ARB_CHECK);
    ring_emit(exec, MI_BATCH_BUFFER_START | MI_BATCH_NON_SECURE_I965 | 1u);
    ring_emit(exec, (uint32_t)(batch_ggtt_va & 0xFFFFFFFFULL));
    ring_emit(exec, (uint32_t)(batch_ggtt_va >> 32));

    /* 2. PIPE_CONTROL with CS stall + RT/DC flush + 64-bit seqno write to HWSP (6 dwords) */
    hwsp_seq_addr = exec->hwsp_ggtt_addr + INTEL_HWSP_SEQNO_BYTE_OFFSET;
    ring_emit(exec, GFX_OP_PIPE_CONTROL);
    ring_emit(exec, PIPE_CONTROL_CS_STALL | PIPE_CONTROL_RENDER_TARGET_CACHE_FLUSH |
                        PIPE_CONTROL_DC_FLUSH_ENABLE | PIPE_CONTROL_QW_WRITE |
                        PIPE_CONTROL_GLOBAL_GTT_IVB);
    ring_emit(exec, hwsp_seq_addr);
    ring_emit(exec, 0u);
    ring_emit(exec, (uint32_t)(fence_seqno & 0xFFFFFFFFULL));
    ring_emit(exec, (uint32_t)(fence_seqno >> 32));

    /* 3. User interrupt + qword alignment NOOP (2 dwords -> total 12 dwords = 6 qwords) */
    ring_emit(exec, MI_USER_INTERRUPT);
    ring_emit(exec, MI_NOOP);

    /* 4. Update RCS0_RING_TAIL */
    exec_write32(exec, RCS0_RING_TAIL, exec->ring_tail_dw * 4u);

    /* 5. Submit Gen11 Execlist descriptor via ELSQ0_LO/HI + EL_CTRL_LOAD */
    el_desc_lo = (exec->lrca_ggtt_addr & 0xFFFFF000u) | 0x19u; /* valid | 64-bit | privilege */
    el_desc_hi = ctx_id;
    exec_write32(exec, RCS0_RING_EXECLIST_SQ_LO, el_desc_lo);
    exec_write32(exec, RCS0_RING_EXECLIST_SQ_HI, el_desc_hi);
    exec_write32(exec, RCS0_RING_EXECLIST_CONTROL, EL_CTRL_LOAD);

    (void)intel_icl_forcewake_put(exec->dev);

    exec->last_submitted_seqno = fence_seqno;
    exec->submit_count++;
    return EDEN_GPU_OK;
}

int intel_gem_poll_fence(intel_gem_exec_t *exec, uint64_t *out_completed_seqno) {
    uint64_t hw_seqno;
    uint32_t head;

    if (exec == NULL || !exec->initialized || out_completed_seqno == NULL)
        return EDEN_GPU_ERR_INVAL;
    if (!exec->dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;

    head = exec_read32(exec, RCS0_RING_HEAD);
    if (head == INTEL_MMIO_INVALID_READ32) {
        exec->dev->mmio_healthy = 0;
        return EDEN_GPU_ERR_IO;
    }
    exec->ring_head_dw = (head / 4u) % INTEL_RCS0_RING_DWORDS;

    if (exec->hwsp_cpu != NULL) {
        uint32_t lo = exec->hwsp_cpu[INTEL_HWSP_SEQNO_DWORD];
        uint32_t hi = exec->hwsp_cpu[INTEL_HWSP_SEQNO_DWORD + 1u];
        hw_seqno = (uint64_t)lo | ((uint64_t)hi << 32);
        if (hw_seqno > exec->last_completed_seqno)
            exec->last_completed_seqno = hw_seqno;
    }

    *out_completed_seqno = exec->last_completed_seqno;
    return EDEN_GPU_OK;
}

int intel_gem_check_hang(intel_gem_exec_t *exec, int *out_hung, uint32_t *out_acthd) {
    uint32_t acthd;
    uint32_t head;
    uint32_t tail;

    if (exec == NULL || !exec->initialized || out_hung == NULL)
        return EDEN_GPU_ERR_INVAL;
    if (!exec->dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;

    acthd = exec_read32(exec, RCS0_ACTHD);
    head = exec_read32(exec, RCS0_RING_HEAD);
    tail = exec_read32(exec, RCS0_RING_TAIL);
    if (acthd == INTEL_MMIO_INVALID_READ32 || head == INTEL_MMIO_INVALID_READ32 ||
        tail == INTEL_MMIO_INVALID_READ32) {
        exec->dev->mmio_healthy = 0;
        return EDEN_GPU_ERR_IO;
    }

    if (out_acthd != NULL)
        *out_acthd = acthd;

    /* Engine is busy only if ring head != tail or fence pending */
    if (head == tail && exec->last_completed_seqno >= exec->last_submitted_seqno) {
        exec->stuck_polls = 0u;
        exec->last_acthd = acthd;
        *out_hung = 0;
        return EDEN_GPU_OK;
    }

    if (acthd == exec->last_acthd) {
        exec->stuck_polls++;
    } else {
        exec->last_acthd = acthd;
        exec->stuck_polls = 0u;
    }

    *out_hung = (exec->stuck_polls >= HANG_STUCK_THRESHOLD) ? 1 : 0;
    return EDEN_GPU_OK;
}

int intel_gem_reset_engine(intel_gem_exec_t *exec, int full_reset) {
    uint32_t domain;
    uint32_t iter;
    uint32_t val;
    int rc;

    if (exec == NULL || !exec->initialized || exec->dev == NULL)
        return EDEN_GPU_ERR_INVAL;
    if (!exec->dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;

    rc = intel_icl_forcewake_get(exec->dev);
    if (rc != EDEN_GPU_OK)
        return rc;

    /* Request ring stop before asserting GEN6_GDRST */
    exec_write32(exec, RCS0_RING_MI_MODE,
                 (RING_MI_MODE_STOP_RING << RING_MI_MODE_MASK_SHIFT) | RING_MI_MODE_STOP_RING);

    domain = full_reset ? GEN6_GRDOM_FULL : GEN6_GRDOM_RENDER;
    exec_write32(exec, GEN6_GDRST, domain);

    for (iter = 0; iter < RESET_POLL_ITERS; iter++) {
        val = exec_read32(exec, GEN6_GDRST);
        if (val == INTEL_MMIO_INVALID_READ32) {
            exec->dev->mmio_healthy = 0;
            (void)intel_icl_forcewake_put(exec->dev);
            return EDEN_GPU_ERR_IO;
        }
        if ((val & domain) == 0u)
            break;
        exec_udelay(exec, RESET_POLL_USEC);
    }

    if (iter == RESET_POLL_ITERS) {
        (void)intel_icl_forcewake_put(exec->dev);
        return EDEN_GPU_ERR_TIMEDOUT;
    }

    /* Reinitialize ring state and clear STOP_RING */
    exec->ring_tail_dw = 0u;
    exec->ring_head_dw = 0u;
    exec->stuck_polls = 0u;
    exec_write32(exec, RCS0_RING_MI_MODE, (RING_MI_MODE_STOP_RING << RING_MI_MODE_MASK_SHIFT));
    program_rcs0_registers(exec);

    /* Advance completed seqno past aborted submissions so waiters unblock */
    if (exec->last_submitted_seqno > exec->last_completed_seqno) {
        exec->last_completed_seqno = exec->last_submitted_seqno;
        if (exec->hwsp_cpu != NULL) {
            exec->hwsp_cpu[INTEL_HWSP_SEQNO_DWORD] =
                (uint32_t)(exec->last_completed_seqno & 0xFFFFFFFFULL);
            exec->hwsp_cpu[INTEL_HWSP_SEQNO_DWORD + 1u] =
                (uint32_t)(exec->last_completed_seqno >> 32);
        }
    }

    exec->reset_count++;
    (void)intel_icl_forcewake_put(exec->dev);
    return EDEN_GPU_OK;
}
