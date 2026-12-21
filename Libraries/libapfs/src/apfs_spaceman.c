/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * APFS Space Manager (spaceman_phys_t, CIB, chunk bitmaps, block allocator,
 * and deferred free-queue preserving crash consistency & snapshot blocks).
 */

#include "apfs_internal.h"

/* =========================================================================
 * Bitmap Bit Operations
 * ========================================================================= */

static inline bool bm_test(const uint8_t *bm, uint32_t bit) {
    return (bm[bit >> 3] & (uint8_t)(1U << (bit & 7U))) != 0;
}

static inline void bm_set(uint8_t *bm, uint32_t bit) {
    bm[bit >> 3] |= (uint8_t)(1U << (bit & 7U));
}

static inline void bm_clear(uint8_t *bm, uint32_t bit) {
    bm[bit >> 3] &= (uint8_t)~(1U << (bit & 7U));
}

/* =========================================================================
 * Load Space Manager, CIBs, and Chunk Bitmaps
 * ========================================================================= */

int apfs_sm_load(apfs_container_t *nx, uint64_t sm_paddr) {
    if (!nx || sm_paddr == 0) return APFS_ERR_INVAL;
    uint32_t bs = nx->block_size;

    apfs_spaceman_state_t *sm = &nx->sm;
    apfs_memset(sm, 0, sizeof(*sm));
    sm->sm_oid     = nx->spaceman_oid;
    sm->sm_paddr   = sm_paddr;
    sm->block_size = bs;

    sm->raw_sm_blk = (uint8_t *)apfs_zalloc(&nx->ops, bs);
    if (!sm->raw_sm_blk) return APFS_ERR_NOMEM;

    int rc = apfs_read_obj_block(&nx->ops, nx->part_offset, bs, sm_paddr, sm->raw_sm_blk);
    if (rc != APFS_OK) return rc;

    uint32_t otype = apfs_rd_le32(sm->raw_sm_blk + 24) & APFS_OBJECT_TYPE_MASK;
    if (otype != APFS_OBJECT_TYPE_SPACEMAN) return APFS_ERR_CORRUPT;

    sm->blocks_per_chunk = apfs_rd_le32(sm->raw_sm_blk + 36);
    sm->chunks_per_cib   = apfs_rd_le32(sm->raw_sm_blk + 40);
    sm->cibs_per_cab     = apfs_rd_le32(sm->raw_sm_blk + 44);
    if (sm->blocks_per_chunk == 0 || sm->blocks_per_chunk > bs * 8U) {
        return APFS_ERR_CORRUPT;
    }

    /* Main device (sm_dev[0] at offset 48) */
    const uint8_t *dev0 = sm->raw_sm_blk + 48;
    sm->total_blocks = apfs_rd_le64(dev0 + 0);
    uint64_t chunk_cnt64 = apfs_rd_le64(dev0 + 8);
    sm->cib_count    = apfs_rd_le32(dev0 + 16);
    uint32_t cab_cnt = apfs_rd_le32(dev0 + 20);
    sm->free_blocks  = apfs_rd_le64(dev0 + 24);
    uint32_t addr_off = apfs_rd_le32(dev0 + 32);

    sm->ip_block_count        = apfs_rd_le64(sm->raw_sm_blk + 152);
    sm->ip_bm_size_in_blocks  = apfs_rd_le32(sm->raw_sm_blk + 160);
    sm->ip_bm_block_count     = apfs_rd_le32(sm->raw_sm_blk + 164);
    sm->ip_bm_base            = apfs_rd_le64(sm->raw_sm_blk + 168);
    sm->ip_base               = apfs_rd_le64(sm->raw_sm_blk + 176);

    sm->fq_ip_oid             = apfs_rd_le64(sm->raw_sm_blk + 200 + 8);
    sm->fq_main_oid           = apfs_rd_le64(sm->raw_sm_blk + 240 + 8);

    sm->ip_bm_free_head       = apfs_rd_le16(sm->raw_sm_blk + 320);
    sm->ip_bm_free_tail       = apfs_rd_le16(sm->raw_sm_blk + 322);
    sm->ip_bm_xid_offset      = apfs_rd_le32(sm->raw_sm_blk + 324);
    sm->ip_bitmap_offset      = apfs_rd_le32(sm->raw_sm_blk + 328);
    sm->ip_bm_free_next_offset = apfs_rd_le32(sm->raw_sm_blk + 332);

    if (chunk_cnt64 == 0 || chunk_cnt64 > 4096 || sm->cib_count == 0 || sm->cib_count > 64) {
        return APFS_ERR_CORRUPT;
    }
    if (cab_cnt != 0) {
        /* Read CIB addresses from CABs if cab_cnt > 0 */
        if (addr_off + cab_cnt * 8U > bs) return APFS_ERR_CORRUPT;
        uint8_t *cab_blk = (uint8_t *)apfs_zalloc(&nx->ops, bs);
        if (!cab_blk) return APFS_ERR_NOMEM;
        uint32_t ci_idx = 0;
        for (uint32_t i = 0; i < cab_cnt && ci_idx < 64; i++) {
            uint64_t cab_pa = apfs_rd_le64(sm->raw_sm_blk + addr_off + i * 8U);
            rc = apfs_read_obj_block(&nx->ops, nx->part_offset, bs, cab_pa, cab_blk);
            if (rc != APFS_OK) { apfs_free(&nx->ops, cab_blk); return rc; }
            uint32_t cnt = apfs_rd_le32(cab_blk + 36);
            for (uint32_t j = 0; j < cnt && ci_idx < 64 && 40U + (j + 1U) * 8U <= bs; j++) {
                sm->cib_paddrs[ci_idx++] = apfs_rd_le64(cab_blk + 40U + j * 8U);
            }
        }
        apfs_free(&nx->ops, cab_blk);
        sm->cib_count = ci_idx;
    } else {
        if (addr_off + sm->cib_count * 8U > bs) return APFS_ERR_CORRUPT;
        for (uint32_t i = 0; i < sm->cib_count; i++) {
            sm->cib_paddrs[i] = apfs_rd_le64(sm->raw_sm_blk + addr_off + i * 8U);
        }
    }

    sm->chunk_count = (uint32_t)chunk_cnt64;
    sm->chunks_cap  = sm->chunk_count;
    sm->chunks = (apfs_chunk_state_t *)apfs_zalloc(&nx->ops,
                                                   (size_t)sm->chunk_count * sizeof(apfs_chunk_state_t));
    if (!sm->chunks) return APFS_ERR_NOMEM;

    uint8_t *cib_blk = (uint8_t *)apfs_zalloc(&nx->ops, bs);
    if (!cib_blk) return APFS_ERR_NOMEM;

    uint32_t c_pos = 0;
    for (uint32_t ci = 0; ci < sm->cib_count && c_pos < sm->chunk_count; ci++) {
        if (sm->cib_paddrs[ci] == 0) continue;
        rc = apfs_read_obj_block(&nx->ops, nx->part_offset, bs, sm->cib_paddrs[ci], cib_blk);
        if (rc != APFS_OK) { apfs_free(&nx->ops, cib_blk); return rc; }
        uint32_t cnt = apfs_rd_le32(cib_blk + 36);
        for (uint32_t j = 0; j < cnt && c_pos < sm->chunk_count; j++) {
            size_t off = 40U + (size_t)j * sizeof(chunk_info_t);
            if (off + sizeof(chunk_info_t) > bs) break;
            apfs_chunk_state_t *cs = &sm->chunks[c_pos++];
            cs->xid          = apfs_rd_le64(cib_blk + off + 0);
            cs->start_block  = apfs_rd_le64(cib_blk + off + 8);
            cs->block_count  = apfs_rd_le32(cib_blk + off + 16);
            cs->free_count   = apfs_rd_le32(cib_blk + off + 20);
            cs->bitmap_paddr = apfs_rd_le64(cib_blk + off + 24);
        }
    }
    apfs_free(&nx->ops, cib_blk);
    return APFS_OK;
}

void apfs_sm_free(apfs_container_t *nx) {
    if (!nx) return;
    apfs_spaceman_state_t *sm = &nx->sm;
    if (sm->chunks) {
        for (uint32_t i = 0; i < sm->chunk_count; i++) {
            if (sm->chunks[i].bitmap) apfs_free(&nx->ops, sm->chunks[i].bitmap);
        }
        apfs_free(&nx->ops, sm->chunks);
    }
    if (sm->pending_frees) apfs_free(&nx->ops, sm->pending_frees);
    if (sm->raw_sm_blk)    apfs_free(&nx->ops, sm->raw_sm_blk);
    apfs_memset(sm, 0, sizeof(*sm));
}

static int sm_ensure_chunk_bitmap(apfs_container_t *nx, apfs_chunk_state_t *cs) {
    if (cs->bitmap) return APFS_OK;
    uint32_t bs = nx->block_size;
    cs->bitmap = (uint8_t *)apfs_zalloc(&nx->ops, bs);
    if (!cs->bitmap) return APFS_ERR_NOMEM;
    if (cs->bitmap_paddr != 0) {
        int rc = apfs_read_raw_block(&nx->ops, nx->part_offset, bs, cs->bitmap_paddr, cs->bitmap);
        if (rc != APFS_OK) {
            apfs_free(&nx->ops, cs->bitmap);
            cs->bitmap = NULL;
            return rc;
        }
    }
    return APFS_OK;
}

bool apfs_sm_is_block_allocated(apfs_container_t *nx, uint64_t paddr) {
    apfs_spaceman_state_t *sm = &nx->sm;
    if (sm->blocks_per_chunk == 0) return false;
    uint64_t cidx = paddr / sm->blocks_per_chunk;
    if (cidx >= sm->chunk_count) return false;
    apfs_chunk_state_t *cs = &sm->chunks[cidx];
    uint32_t bit = (uint32_t)(paddr - cs->start_block);
    if (bit >= cs->block_count) return false;
    if (cs->bitmap_paddr == 0 && !cs->bitmap) return false;
    if (sm_ensure_chunk_bitmap(nx, cs) != APFS_OK) return false;
    return bm_test(cs->bitmap, bit);
}

int apfs_sm_mark_block_used(apfs_container_t *nx, uint64_t paddr, bool used) {
    apfs_spaceman_state_t *sm = &nx->sm;
    uint64_t cidx = paddr / sm->blocks_per_chunk;
    if (cidx >= sm->chunk_count) return APFS_ERR_RANGE;
    apfs_chunk_state_t *cs = &sm->chunks[cidx];
    uint32_t bit = (uint32_t)(paddr - cs->start_block);
    if (bit >= cs->block_count) return APFS_ERR_RANGE;
    int rc = sm_ensure_chunk_bitmap(nx, cs);
    if (rc != APFS_OK) return rc;

    bool cur = bm_test(cs->bitmap, bit);
    if (used && !cur) {
        bm_set(cs->bitmap, bit);
        if (cs->free_count > 0) cs->free_count--;
        if (sm->free_blocks > 0) sm->free_blocks--;
        cs->dirty = true;
        sm->dirty = true;
    } else if (!used && cur) {
        bm_clear(cs->bitmap, bit);
        cs->free_count++;
        sm->free_blocks++;
        cs->dirty = true;
        sm->dirty = true;
    }
    return APFS_OK;
}

/* =========================================================================
 * Block Allocation (Contiguous Run Search)
 * ========================================================================= */

int apfs_sm_alloc_blocks(apfs_container_t *nx, uint32_t count, uint64_t *out_paddr) {
    if (!nx || count == 0 || !out_paddr) return APFS_ERR_INVAL;
    if (nx->read_only) return APFS_ERR_ROFS;

    apfs_spaceman_state_t *sm = &nx->sm;
    if (sm->free_blocks < count) return APFS_ERR_NOSPC;

    for (uint32_t ci = 0; ci < sm->chunk_count; ci++) {
        apfs_chunk_state_t *cs = &sm->chunks[ci];
        if (cs->free_count < count) continue;

        int rc = sm_ensure_chunk_bitmap(nx, cs);
        if (rc != APFS_OK) return rc;

        uint32_t run = 0;
        uint32_t start_bit = 0;
        for (uint32_t b = 0; b < cs->block_count; b++) {
            /* Never allocate block 0 or blocks in xp_desc/xp_data/internal pool */
            uint64_t pa = cs->start_block + b;
            if (pa == 0 ||
                (pa >= nx->xp_desc_base && pa < nx->xp_desc_base + nx->xp_desc_blocks) ||
                (pa >= nx->xp_data_base && pa < nx->xp_data_base + nx->xp_data_blocks) ||
                (pa >= sm->ip_bm_base && pa < sm->ip_bm_base + sm->ip_bm_block_count) ||
                (pa >= sm->ip_base && pa < sm->ip_base + sm->ip_block_count)) {
                run = 0;
                continue;
            }
            if (!bm_test(cs->bitmap, b)) {
                if (run == 0) start_bit = b;
                run++;
                if (run == count) {
                    for (uint32_t k = 0; k < count; k++) {
                        bm_set(cs->bitmap, start_bit + k);
                    }
                    cs->free_count -= count;
                    sm->free_blocks -= count;
                    cs->xid = nx->next_xid;
                    cs->dirty = true;
                    sm->dirty = true;
                    *out_paddr = cs->start_block + start_bit;
                    return APFS_OK;
                }
            } else {
                run = 0;
            }
        }
    }
    return APFS_ERR_NOSPC;
}

int apfs_sm_alloc_block(apfs_container_t *nx, uint64_t *out_paddr) {
    return apfs_sm_alloc_blocks(nx, 1, out_paddr);
}

/* =========================================================================
 * Deferred Free Queue (Never Reuse Freed Blocks Before Commit Barrier 2)
 * ========================================================================= */

int apfs_sm_defer_free(apfs_container_t *nx, uint64_t paddr, uint64_t count) {
    if (!nx || paddr == 0 || count == 0) return APFS_OK;
    apfs_spaceman_state_t *sm = &nx->sm;

    if (sm->pending_count == sm->pending_cap) {
        size_t ncap = sm->pending_cap ? sm->pending_cap * 2U : 64U;
        apfs_pending_free_t *np = (apfs_pending_free_t *)apfs_zalloc(
            &nx->ops, ncap * sizeof(apfs_pending_free_t));
        if (!np) return APFS_ERR_NOMEM;
        if (sm->pending_frees) {
            apfs_memcpy(np, sm->pending_frees, sm->pending_count * sizeof(apfs_pending_free_t));
            apfs_free(&nx->ops, sm->pending_frees);
        }
        sm->pending_frees = np;
        sm->pending_cap   = ncap;
    }

    sm->pending_frees[sm->pending_count].xid   = nx->next_xid;
    sm->pending_frees[sm->pending_count].paddr = paddr;
    sm->pending_frees[sm->pending_count].count = count;
    sm->pending_count++;
    sm->dirty = true;
    return APFS_OK;
}

/* Drain pending frees from strictly older committed transactions into chunk bitmaps */
int apfs_sm_drain_free_queue(apfs_container_t *nx, uint64_t committed_xid) {
    if (!nx) return APFS_ERR_INVAL;
    apfs_spaceman_state_t *sm = &nx->sm;
    size_t keep = 0;

    for (size_t i = 0; i < sm->pending_count; i++) {
        apfs_pending_free_t *pf = &sm->pending_frees[i];
        if (pf->xid <= committed_xid) {
            for (uint64_t k = 0; k < pf->count; k++) {
                (void)apfs_sm_mark_block_used(nx, pf->paddr + k, false);
            }
        } else {
            sm->pending_frees[keep++] = *pf;
        }
    }
    sm->pending_count = keep;
    return APFS_OK;
}

/* =========================================================================
 * Prepare Space Manager for Checkpoint Commit
 * ========================================================================= */

int apfs_sm_commit_prepare(apfs_container_t *nx, uint64_t tx_xid, uint64_t *out_sm_paddr) {
    if (!nx || !out_sm_paddr) return APFS_ERR_INVAL;
    apfs_spaceman_state_t *sm = &nx->sm;
    uint32_t bs = nx->block_size;

    uint64_t gen_stride = (uint64_t)sm->chunk_count + (uint64_t)sm->cib_count;
    bool use_gen_ip = (sm->ip_base != 0 && gen_stride > 0 &&
                       sm->ip_block_count >= 3ULL * gen_stride);
    uint64_t gen_base = use_gen_ip ? (sm->ip_base + (tx_xid % 3ULL) * gen_stride) : 0ULL;

    /* 1. Write all dirty chunk bitmaps to fresh COW blocks in the tx_xid % 3 IP generation */
    bool any_cib_dirty = false;
    for (uint32_t ci = 0; ci < sm->chunk_count; ci++) {
        apfs_chunk_state_t *cs = &sm->chunks[ci];
        if (!cs->dirty || !cs->bitmap) continue;

        uint64_t new_bm = 0;
        if (use_gen_ip) {
            new_bm = gen_base + ci;
            if (new_bm == cs->bitmap_paddr) {
                new_bm = sm->ip_base + ((tx_xid + 1ULL) % 3ULL) * gen_stride + ci;
            }
        } else {
            int rc = apfs_sm_alloc_block(nx, &new_bm);
            if (rc != APFS_OK) {
                if (cs->bitmap_paddr == 0) return rc;
                new_bm = cs->bitmap_paddr;
            } else if (cs->bitmap_paddr != 0 &&
                       !(cs->bitmap_paddr >= sm->ip_base &&
                         cs->bitmap_paddr < sm->ip_base + sm->ip_block_count)) {
                (void)apfs_sm_defer_free(nx, cs->bitmap_paddr, 1);
            }
        }
        int rc = apfs_write_raw_block(&nx->ops, nx->part_offset, bs, new_bm, cs->bitmap);
        if (rc != APFS_OK) return rc;
        cs->bitmap_paddr = new_bm;
        cs->xid = tx_xid;
        cs->dirty = false;
        any_cib_dirty = true;
    }

    /* 2. Rewrite CIB blocks if any chunk changed */
    if (any_cib_dirty) {
        uint8_t *cib_blk = (uint8_t *)apfs_zalloc(&nx->ops, bs);
        if (!cib_blk) return APFS_ERR_NOMEM;

        uint32_t c_pos = 0;
        for (uint32_t ci = 0; ci < sm->cib_count && c_pos < sm->chunk_count; ci++) {
            uint32_t cnt = sm->chunk_count - c_pos;
            if (cnt > sm->chunks_per_cib) cnt = sm->chunks_per_cib;

            uint64_t new_cib_pa = 0;
            if (use_gen_ip) {
                new_cib_pa = gen_base + (uint64_t)sm->chunk_count + ci;
                if (new_cib_pa == sm->cib_paddrs[ci]) {
                    new_cib_pa = sm->ip_base + ((tx_xid + 1ULL) % 3ULL) * gen_stride +
                                 (uint64_t)sm->chunk_count + ci;
                }
            } else {
                int rc = apfs_sm_alloc_block(nx, &new_cib_pa);
                if (rc != APFS_OK) new_cib_pa = sm->cib_paddrs[ci];
            }

            apfs_memset(cib_blk, 0, bs);
            apfs_wr_le64(cib_blk + 8,  new_cib_pa);
            apfs_wr_le64(cib_blk + 16, tx_xid);
            apfs_wr_le32(cib_blk + 24, APFS_OBJ_PHYSICAL | APFS_OBJECT_TYPE_SPACEMAN_CIB);
            apfs_wr_le32(cib_blk + 28, 0);
            apfs_wr_le32(cib_blk + 32, ci);
            apfs_wr_le32(cib_blk + 36, cnt);

            for (uint32_t j = 0; j < cnt; j++) {
                apfs_chunk_state_t *cs = &sm->chunks[c_pos++];
                size_t off = 40U + (size_t)j * sizeof(chunk_info_t);
                apfs_wr_le64(cib_blk + off + 0,  cs->xid);
                apfs_wr_le64(cib_blk + off + 8,  cs->start_block);
                apfs_wr_le32(cib_blk + off + 16, cs->block_count);
                apfs_wr_le32(cib_blk + off + 20, cs->free_count);
                apfs_wr_le64(cib_blk + off + 24, cs->bitmap_paddr);
            }

            int rc = apfs_write_obj_block(&nx->ops, nx->part_offset, bs, new_cib_pa, cib_blk);
            if (rc != APFS_OK) { apfs_free(&nx->ops, cib_blk); return rc; }

            if (!use_gen_ip && sm->cib_paddrs[ci] != 0 && sm->cib_paddrs[ci] != new_cib_pa &&
                !(sm->cib_paddrs[ci] >= sm->ip_base &&
                  sm->cib_paddrs[ci] < sm->ip_base + sm->ip_block_count)) {
                (void)apfs_sm_defer_free(nx, sm->cib_paddrs[ci], 1);
            }
            sm->cib_paddrs[ci] = new_cib_pa;
        }
        apfs_free(&nx->ops, cib_blk);

        /* Write fresh IP bitmap into next ring slot reflecting exact active IP blocks */
        if (use_gen_ip && sm->ip_bm_base != 0 && sm->ip_bm_block_count > 1U) {
            uint8_t *ipbm = (uint8_t *)apfs_zalloc(&nx->ops, bs);
            if (!ipbm) return APFS_ERR_NOMEM;
            for (uint32_t ci = 0; ci < sm->chunk_count; ci++) {
                uint64_t pa = sm->chunks[ci].bitmap_paddr;
                if (pa >= sm->ip_base && pa < sm->ip_base + sm->ip_block_count) {
                    bm_set(ipbm, (uint32_t)(pa - sm->ip_base));
                }
            }
            for (uint32_t ci = 0; ci < sm->cib_count; ci++) {
                uint64_t pa = sm->cib_paddrs[ci];
                if (pa >= sm->ip_base && pa < sm->ip_base + sm->ip_block_count) {
                    bm_set(ipbm, (uint32_t)(pa - sm->ip_base));
                }
            }
            uint16_t cur_slot = (uint16_t)(tx_xid % sm->ip_bm_block_count);
            int rc = apfs_write_raw_block(&nx->ops, nx->part_offset, bs,
                                          sm->ip_bm_base + cur_slot, ipbm);
            apfs_free(&nx->ops, ipbm);
            if (rc != APFS_OK) return rc;

            uint16_t head = (uint16_t)((cur_slot + 1U) % sm->ip_bm_block_count);
            uint16_t tail = (uint16_t)((cur_slot + sm->ip_bm_block_count - 1U) % sm->ip_bm_block_count);
            sm->ip_bm_free_head = head;
            sm->ip_bm_free_tail = tail;
            apfs_wr_le16(sm->raw_sm_blk + 320, head);
            apfs_wr_le16(sm->raw_sm_blk + 322, tail);
            if (sm->ip_bm_xid_offset + 8U <= bs) {
                apfs_wr_le64(sm->raw_sm_blk + sm->ip_bm_xid_offset, tx_xid);
            }
            if (sm->ip_bitmap_offset + 2U <= bs) {
                apfs_wr_le16(sm->raw_sm_blk + sm->ip_bitmap_offset, cur_slot);
            }
            if (sm->ip_bm_free_next_offset + sm->ip_bm_block_count * 2U <= bs) {
                for (uint32_t s = 0; s < sm->ip_bm_block_count; s++) {
                    uint16_t nxt;
                    if (s == cur_slot || s == tail) nxt = 0xFFFFU;
                    else nxt = (uint16_t)((s + 1U) % sm->ip_bm_block_count);
                    apfs_wr_le16(sm->raw_sm_blk + sm->ip_bm_free_next_offset + s * 2U, nxt);
                }
            }
        }
    }

    /* 3. Update raw_sm_blk header, free_count, and cib_paddrs */
    apfs_wr_le64(sm->raw_sm_blk + 8,  sm->sm_oid);
    apfs_wr_le64(sm->raw_sm_blk + 16, tx_xid);
    apfs_wr_le32(sm->raw_sm_blk + 24, APFS_OBJ_EPHEMERAL | APFS_OBJECT_TYPE_SPACEMAN);
    apfs_wr_le64(sm->raw_sm_blk + 48 + 24, sm->free_blocks);
    uint32_t addr_off = apfs_rd_le32(sm->raw_sm_blk + 48 + 32);
    for (uint32_t i = 0; i < sm->cib_count; i++) {
        apfs_wr_le64(sm->raw_sm_blk + addr_off + i * 8U, sm->cib_paddrs[i]);
    }

    /* Write updated spaceman into next xp_data slot (caller writes CPM) */
    uint32_t data_slot = nx->xp_data_next;
    uint64_t new_sm_pa = nx->xp_data_base + data_slot;
    int rc = apfs_write_obj_block(&nx->ops, nx->part_offset, bs, new_sm_pa, sm->raw_sm_blk);
    if (rc != APFS_OK) return rc;

    sm->sm_paddr = new_sm_pa;
    sm->dirty = false;
    *out_sm_paddr = new_sm_pa;
    return APFS_OK;
}
