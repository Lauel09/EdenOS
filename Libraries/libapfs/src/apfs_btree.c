/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Generic iterative APFS B-tree engine (zero recursion, APFS_BTREE_MAX_DEPTH = 16).
 * Supports fixed-size and variable-size KV nodes, physical and virtual (OMAP) trees,
 * lookup, range/prefix scan, COW upsert, node split, root growth, and delete.
 */

#include "apfs_internal.h"

/* =========================================================================
 * Node Geometry & Unaligned Accessors
 * ========================================================================= */

typedef struct {
    const uint8_t *k;
    uint16_t       klen;
    const uint8_t *v;
    uint16_t       vlen;
} bt_kv_t;

static inline uint32_t bt_val_end(uint16_t flags, uint32_t bs) {
    return (flags & APFS_BTNODE_ROOT) ? (bs - (uint32_t)sizeof(btree_info_t)) : bs;
}

static bool bt_get_kv(const uint8_t *blk, uint32_t bs,
                      bool is_fixed, uint16_t fixed_klen, uint16_t fixed_vlen,
                      uint32_t idx, bt_kv_t *out) {
    uint16_t flags   = apfs_rd_le16(blk + 32);
    uint32_t nkeys   = apfs_rd_le32(blk + 36);
    if (idx >= nkeys) return false;

    uint16_t toc_off = apfs_rd_le16(blk + 40);
    uint16_t toc_len = apfs_rd_le16(blk + 42);
    uint32_t toc_base = (uint32_t)sizeof(btree_node_phys_t) + toc_off;
    uint32_t key_base = toc_base + toc_len;
    uint32_t val_end  = bt_val_end(flags, bs);
    if (key_base > val_end || val_end > bs) return false;

    bool fixed_node = ((flags & APFS_BTNODE_FIXED_KV_SIZE) != 0) || is_fixed;
    if (fixed_node) {
        uint32_t eoff = toc_base + idx * 4U;
        if (eoff + 4U > key_base) return false;
        uint16_t ko = apfs_rd_le16(blk + eoff);
        uint16_t vo = apfs_rd_le16(blk + eoff + 2);
        uint16_t kl = fixed_klen;
        uint16_t vl = (flags & APFS_BTNODE_LEAF) ? fixed_vlen : 8U;
        if ((uint32_t)key_base + ko + kl > val_end) return false;
        if (vo > val_end || (val_end - vo) + vl > val_end) return false;
        out->k    = blk + key_base + ko;
        out->klen = kl;
        out->v    = blk + (val_end - vo);
        out->vlen = vl;
        return true;
    } else {
        uint32_t eoff = toc_base + idx * 8U;
        if (eoff + 8U > key_base) return false;
        uint16_t ko = apfs_rd_le16(blk + eoff);
        uint16_t kl = apfs_rd_le16(blk + eoff + 2);
        uint16_t vo = apfs_rd_le16(blk + eoff + 4);
        uint16_t vl = apfs_rd_le16(blk + eoff + 6);
        if ((uint32_t)key_base + ko + kl > val_end) return false;
        if (vo > val_end || (val_end - vo) + vl > val_end) return false;
        out->k    = blk + key_base + ko;
        out->klen = kl;
        out->v    = blk + (val_end - vo);
        out->vlen = vl;
        return true;
    }
}

/* Read a B-tree node by physical paddr or virtual OID (via OMAP) */
static int bt_read_node(const apfs_btree_ctx_t *bt, uint64_t node_id,
                        uint64_t *out_paddr, uint8_t *blk) {
    uint64_t paddr = node_id;
    if (bt->is_virtual) {
        uint32_t flags = 0;
        uint64_t omap_pa = bt->vol ? bt->vol->omap_tree_paddr : bt->omap_tree_paddr;
        int rc = apfs_omap_lookup(bt->nx, omap_pa, node_id,
                                  bt->max_xid, &paddr, &flags);
        if (rc != APFS_OK) return rc;
        if (flags & APFS_OMAP_VAL_DELETED) return APFS_ERR_NOENT;
    }
    if (out_paddr) *out_paddr = paddr;
    int rc = apfs_read_obj_block(&bt->nx->ops, bt->nx->part_offset,
                                 bt->nx->block_size, paddr, blk);
    if (rc != APFS_OK) return rc;

    uint32_t otype = apfs_rd_le32(blk + 24) & APFS_OBJECT_TYPE_MASK;
    if (otype != APFS_OBJECT_TYPE_BTREE && otype != APFS_OBJECT_TYPE_BTREE_NODE) {
        return APFS_ERR_CORRUPT;
    }
    return APFS_OK;
}

static uint32_t bt_fixed_toc_len(uint32_t val_end, uint16_t flags,
                                 uint32_t fixed_klen, uint32_t fixed_vlen) {
    uint32_t avail = val_end - (uint32_t)sizeof(btree_node_phys_t);
    uint32_t vsz   = (flags & APFS_BTNODE_LEAF) ? fixed_vlen : 8U;
    uint32_t denom = 4U + fixed_klen + vsz;
    if (denom == 0) denom = 36U;
    uint32_t max_keys = avail / denom;
    uint32_t toc_len  = (max_keys * 4U + 7U) & ~7U;
    if (toc_len < 64U) toc_len = 64U;
    return toc_len;
}

/* Initialize an empty B-tree root block in memory */
int apfs_btree_init_empty_root(apfs_container_t *nx, uint64_t oid, uint64_t xid,
                               uint32_t storage_flags, uint32_t subtype,
                               uint32_t bt_flags, uint32_t fixed_klen, uint32_t fixed_vlen,
                               uint8_t *blk) {
    uint32_t bs = nx->block_size;
    apfs_memset(blk, 0, bs);

    apfs_wr_le64(blk + 8,  oid);
    apfs_wr_le64(blk + 16, xid);
    apfs_wr_le32(blk + 24, storage_flags | APFS_OBJECT_TYPE_BTREE);
    apfs_wr_le32(blk + 28, subtype);

    uint16_t nflags = APFS_BTNODE_ROOT | APFS_BTNODE_LEAF;
    bool is_fixed = (fixed_klen > 0 && fixed_vlen > 0);
    if (is_fixed) nflags |= APFS_BTNODE_FIXED_KV_SIZE;

    uint32_t val_end = bs - (uint32_t)sizeof(btree_info_t);
    uint32_t toc_len = is_fixed
        ? bt_fixed_toc_len(val_end, nflags, fixed_klen, fixed_vlen)
        : 64U;
    uint32_t free_len = val_end - (uint32_t)sizeof(btree_node_phys_t) - toc_len;

    apfs_wr_le16(blk + 32, nflags);
    apfs_wr_le16(blk + 34, 0); /* level 0 */
    apfs_wr_le32(blk + 36, 0); /* nkeys = 0 */
    apfs_wr_le16(blk + 40, 0); /* table_space.off */
    apfs_wr_le16(blk + 42, (uint16_t)toc_len);
    apfs_wr_le16(blk + 44, 0); /* free_space.off */
    apfs_wr_le16(blk + 46, (uint16_t)free_len);
    apfs_wr_le16(blk + 48, 0xFFFFU);
    apfs_wr_le16(blk + 50, 0);
    apfs_wr_le16(blk + 52, 0xFFFFU);
    apfs_wr_le16(blk + 54, 0);

    /* btree_info_t at end of root block */
    uint8_t *bi = blk + val_end;
    apfs_wr_le32(bi + 0,  bt_flags);
    apfs_wr_le32(bi + 4,  bs);
    apfs_wr_le32(bi + 8,  fixed_klen);
    apfs_wr_le32(bi + 12, fixed_vlen);
    apfs_wr_le32(bi + 16, fixed_klen);
    apfs_wr_le32(bi + 20, fixed_vlen);
    apfs_wr_le64(bi + 24, 0); /* key_count */
    apfs_wr_le64(bi + 32, 1); /* node_count */

    return APFS_OK;
}

/* =========================================================================
 * Node Builder (Compacts TOC + Keys + Values cleanly into a fresh block)
 * ========================================================================= */

static bool bt_pack_node(uint8_t *dst, uint32_t bs,
                         uint64_t oid, uint64_t xid,
                         uint32_t obj_type, uint32_t obj_subtype,
                         uint16_t flags, uint16_t level,
                         bool is_fixed, uint16_t fixed_klen, uint16_t fixed_vlen,
                         const bt_kv_t *entries, uint32_t count,
                         const uint8_t *root_info_40) {
    uint32_t val_end = bt_val_end(flags, bs);
    uint32_t entry_sz = is_fixed ? 4U : 8U;
    uint32_t toc_len;
    if (is_fixed) {
        toc_len = bt_fixed_toc_len(val_end, flags, fixed_klen, fixed_vlen);
        if (count * entry_sz > toc_len) return false;
    } else {
        toc_len = count * entry_sz;
        if (toc_len < 64U) toc_len = 64U;
        toc_len = (toc_len + 7U) & ~7U;
    }

    uint32_t total_k = 0;
    uint32_t total_v = 0;
    for (uint32_t i = 0; i < count; i++) {
        total_k += entries[i].klen;
        total_v += entries[i].vlen;
    }

    uint32_t hdr_sz = (uint32_t)sizeof(btree_node_phys_t);
    if (hdr_sz + toc_len + total_k + total_v > val_end) {
        return false; /* Does not fit -> caller must split */
    }

    apfs_memset(dst, 0, bs);
    apfs_wr_le64(dst + 8,  oid);
    apfs_wr_le64(dst + 16, xid);
    apfs_wr_le32(dst + 24, obj_type);
    apfs_wr_le32(dst + 28, obj_subtype);
    apfs_wr_le16(dst + 32, flags);
    apfs_wr_le16(dst + 34, level);
    apfs_wr_le32(dst + 36, count);
    apfs_wr_le16(dst + 40, 0);
    apfs_wr_le16(dst + 42, (uint16_t)toc_len);

    uint32_t toc_base = hdr_sz;
    uint32_t key_base = hdr_sz + toc_len;
    uint32_t k_off = 0;
    uint32_t v_off = 0; /* distance backward from val_end */

    for (uint32_t i = 0; i < count; i++) {
        uint16_t kl = entries[i].klen;
        uint16_t vl = entries[i].vlen;
        apfs_memcpy(dst + key_base + k_off, entries[i].k, kl);
        v_off += vl;
        apfs_memcpy(dst + (val_end - v_off), entries[i].v, vl);

        if (is_fixed) {
            uint32_t eoff = toc_base + i * 4U;
            apfs_wr_le16(dst + eoff,     (uint16_t)k_off);
            apfs_wr_le16(dst + eoff + 2, (uint16_t)v_off);
        } else {
            uint32_t eoff = toc_base + i * 8U;
            apfs_wr_le16(dst + eoff,     (uint16_t)k_off);
            apfs_wr_le16(dst + eoff + 2, kl);
            apfs_wr_le16(dst + eoff + 4, (uint16_t)v_off);
            apfs_wr_le16(dst + eoff + 6, vl);
        }
        k_off += kl;
    }

    uint32_t free_off = k_off;
    uint32_t free_len = (val_end - key_base) - k_off - v_off;
    apfs_wr_le16(dst + 44, (uint16_t)free_off);
    apfs_wr_le16(dst + 46, (uint16_t)free_len);
    apfs_wr_le16(dst + 48, 0xFFFFU);
    apfs_wr_le16(dst + 50, 0);
    apfs_wr_le16(dst + 52, 0xFFFFU);
    apfs_wr_le16(dst + 54, 0);

    if ((flags & APFS_BTNODE_ROOT) && root_info_40) {
        apfs_memcpy(dst + val_end, root_info_40, sizeof(btree_info_t));
    }
    return true;
}

/* Binary search inside a single node:
 * Returns index of first key >= target (lower_bound), or nkeys if all < target.
 * Sets *exact = true if entries[ret] == target. */
static uint32_t bt_search_node(const apfs_btree_ctx_t *bt, const uint8_t *blk,
                               const uint8_t *key, uint16_t klen, bool *exact) {
    uint32_t bs    = bt->nx->block_size;
    uint32_t nkeys = apfs_rd_le32(blk + 36);
    uint32_t lo = 0, hi = nkeys;
    *exact = false;

    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        bt_kv_t kv;
        if (!bt_get_kv(blk, bs, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen, mid, &kv)) {
            return nkeys;
        }
        int c = bt->cmp(kv.k, kv.klen, key, klen, bt->cmp_ctx);
        if (c == 0) {
            *exact = true;
            return mid;
        }
        if (c < 0) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

/* =========================================================================
 * Iterative Lookup (Zero Recursion)
 * ========================================================================= */

int apfs_btree_lookup(const apfs_btree_ctx_t *bt,
                      const uint8_t *key, uint16_t klen,
                      uint8_t *val_out, uint16_t *vlen_inout) {
    if (!bt || !bt->nx || !bt->root_oid_ptr || *bt->root_oid_ptr == 0 || !bt->cmp) {
        return APFS_ERR_INVAL;
    }

    uint32_t bs = bt->nx->block_size;
    uint8_t *blk = (uint8_t *)apfs_zalloc(&bt->nx->ops, bs);
    if (!blk) return APFS_ERR_NOMEM;

    uint64_t cur_id = *bt->root_oid_ptr;
    int rc = APFS_ERR_NOENT;

    for (uint32_t depth = 0; depth < APFS_BTREE_MAX_DEPTH; depth++) {
        rc = bt_read_node(bt, cur_id, NULL, blk);
        if (rc != APFS_OK) break;

        uint16_t flags = apfs_rd_le16(blk + 32);
        uint32_t nkeys = apfs_rd_le32(blk + 36);
        if (nkeys == 0) {
            rc = APFS_ERR_NOENT;
            break;
        }

        bool exact = false;
        uint32_t idx = bt_search_node(bt, blk, key, klen, &exact);

        if (flags & APFS_BTNODE_LEAF) {
            if (!exact) {
                rc = APFS_ERR_NOENT;
            } else {
                bt_kv_t kv;
                if (!bt_get_kv(blk, bs, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen, idx, &kv)) {
                    rc = APFS_ERR_CORRUPT;
                } else {
                    if (val_out && vlen_inout) {
                        if (*vlen_inout < kv.vlen) {
                            *vlen_inout = kv.vlen;
                            rc = APFS_ERR_RANGE;
                        } else {
                            apfs_memcpy(val_out, kv.v, kv.vlen);
                            *vlen_inout = kv.vlen;
                            rc = APFS_OK;
                        }
                    } else {
                        if (vlen_inout) *vlen_inout = kv.vlen;
                        rc = APFS_OK;
                    }
                }
            }
            break;
        } else {
            /* Internal node: pick rightmost key <= target */
            uint32_t child_idx;
            if (exact) {
                child_idx = idx;
            } else if (idx > 0) {
                child_idx = idx - 1;
            } else {
                rc = APFS_ERR_NOENT;
                break;
            }
            bt_kv_t kv;
            if (!bt_get_kv(blk, bs, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen, child_idx, &kv) ||
                kv.vlen < 8) {
                rc = APFS_ERR_CORRUPT;
                break;
            }
            cur_id = apfs_rd_le64(kv.v);
            if (depth + 1 == APFS_BTREE_MAX_DEPTH) {
                rc = APFS_ERR_DEPTH;
            }
        }
    }

    apfs_free(&bt->nx->ops, blk);
    return rc;
}

/* =========================================================================
 * Iterative Range / Prefix Scan (Explicit Stack, Max Depth 16)
 * ========================================================================= */

typedef struct {
    uint64_t node_id;
    uint32_t next_idx;
    uint32_t nkeys;
    uint16_t flags;
    uint8_t *blk;
} bt_scan_frame_t;

int apfs_btree_scan(const apfs_btree_ctx_t *bt,
                    const uint8_t *start_key, uint16_t start_klen,
                    apfs_btree_scan_cb cb, void *cb_ctx) {
    if (!bt || !bt->nx || !bt->root_oid_ptr || *bt->root_oid_ptr == 0 || !cb) {
        return APFS_ERR_INVAL;
    }

    uint32_t bs = bt->nx->block_size;
    bt_scan_frame_t stack[APFS_BTREE_MAX_DEPTH];
    apfs_memset(stack, 0, sizeof(stack));
    int sp = 0;
    int rc = APFS_OK;

    /* Descend to starting leaf */
    uint64_t cur_id = *bt->root_oid_ptr;
    while (sp < (int)APFS_BTREE_MAX_DEPTH) {
        uint8_t *blk = (uint8_t *)apfs_zalloc(&bt->nx->ops, bs);
        if (!blk) { rc = APFS_ERR_NOMEM; goto cleanup; }

        rc = bt_read_node(bt, cur_id, NULL, blk);
        if (rc != APFS_OK) { apfs_free(&bt->nx->ops, blk); goto cleanup; }

        uint16_t flags = apfs_rd_le16(blk + 32);
        uint32_t nkeys = apfs_rd_le32(blk + 36);

        stack[sp].node_id = cur_id;
        stack[sp].flags   = flags;
        stack[sp].nkeys   = nkeys;
        stack[sp].blk     = blk;

        if (nkeys == 0) {
            stack[sp].next_idx = 0;
            sp++;
            break;
        }

        if (flags & APFS_BTNODE_LEAF) {
            if (start_key) {
                bool exact = false;
                stack[sp].next_idx = bt_search_node(bt, blk, start_key, start_klen, &exact);
            } else {
                stack[sp].next_idx = 0;
            }
            sp++;
            break;
        } else {
            uint32_t child_idx = 0;
            if (start_key) {
                bool exact = false;
                uint32_t idx = bt_search_node(bt, blk, start_key, start_klen, &exact);
                if (exact) child_idx = idx;
                else if (idx > 0) child_idx = idx - 1;
                else child_idx = 0;
            }
            stack[sp].next_idx = child_idx + 1;
            bt_kv_t kv;
            if (!bt_get_kv(blk, bs, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen, child_idx, &kv) ||
                kv.vlen < 8) {
                sp++;
                rc = APFS_ERR_CORRUPT;
                goto cleanup;
            }
            cur_id = apfs_rd_le64(kv.v);
            sp++;
        }
    }

    /* Iterative in-order traversal */
    bool keep_going = true;
    while (sp > 0 && keep_going) {
        bt_scan_frame_t *f = &stack[sp - 1];
        if (f->flags & APFS_BTNODE_LEAF) {
            while (f->next_idx < f->nkeys) {
                bt_kv_t kv;
                if (!bt_get_kv(f->blk, bs, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen, f->next_idx, &kv)) {
                    rc = APFS_ERR_CORRUPT;
                    goto cleanup;
                }
                f->next_idx++;
                if (!cb(kv.k, kv.klen, kv.v, kv.vlen, cb_ctx)) {
                    keep_going = false;
                    break;
                }
            }
            apfs_free(&bt->nx->ops, f->blk);
            f->blk = NULL;
            sp--;
        } else {
            if (f->next_idx < f->nkeys) {
                bt_kv_t kv;
                if (!bt_get_kv(f->blk, bs, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen, f->next_idx, &kv) ||
                    kv.vlen < 8) {
                    rc = APFS_ERR_CORRUPT;
                    goto cleanup;
                }
                f->next_idx++;
                uint64_t next_child = apfs_rd_le64(kv.v);

                /* Descend to leftmost leaf of next_child */
                while (sp < (int)APFS_BTREE_MAX_DEPTH) {
                    uint8_t *cblk = (uint8_t *)apfs_zalloc(&bt->nx->ops, bs);
                    if (!cblk) { rc = APFS_ERR_NOMEM; goto cleanup; }
                    rc = bt_read_node(bt, next_child, NULL, cblk);
                    if (rc != APFS_OK) { apfs_free(&bt->nx->ops, cblk); goto cleanup; }
                    uint16_t cflags = apfs_rd_le16(cblk + 32);
                    uint32_t cnkeys = apfs_rd_le32(cblk + 36);
                    stack[sp].node_id = next_child;
                    stack[sp].flags   = cflags;
                    stack[sp].nkeys   = cnkeys;
                    stack[sp].blk     = cblk;
                    if ((cflags & APFS_BTNODE_LEAF) || cnkeys == 0) {
                        stack[sp].next_idx = 0;
                        sp++;
                        break;
                    }
                    stack[sp].next_idx = 1;
                    bt_kv_t ckv;
                    if (!bt_get_kv(cblk, bs, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen, 0, &ckv) ||
                        ckv.vlen < 8) {
                        sp++;
                        rc = APFS_ERR_CORRUPT;
                        goto cleanup;
                    }
                    next_child = apfs_rd_le64(ckv.v);
                    sp++;
                }
            } else {
                apfs_free(&bt->nx->ops, f->blk);
                f->blk = NULL;
                sp--;
            }
        }
    }

cleanup:
    for (int i = 0; i < sp; i++) {
        if (stack[i].blk) apfs_free(&bt->nx->ops, stack[i].blk);
    }
    return rc;
}

/* =========================================================================
 * COW Node Write Helper (Physical or Virtual via Volume OMAP)
 * ========================================================================= */

static int bt_cow_write_node(apfs_btree_ctx_t *bt,
                             uint64_t old_node_id, uint64_t old_paddr,
                             bool is_new_node,
                             uint8_t *new_blk,
                             uint64_t *out_node_id, uint64_t *out_paddr) {
    apfs_container_t *nx = bt->nx;
    uint64_t tx_xid = nx->next_xid;
    uint64_t new_paddr = 0;
    int rc = apfs_sm_alloc_block(nx, &new_paddr);
    if (rc != APFS_OK) return rc;

    uint64_t node_oid;
    if (bt->is_virtual) {
        node_oid = is_new_node ? nx->next_oid++ : old_node_id;
    } else {
        node_oid = new_paddr;
    }

    apfs_wr_le64(new_blk + 8,  node_oid);
    apfs_wr_le64(new_blk + 16, tx_xid);

    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, nx->block_size, new_paddr, new_blk);
    if (rc != APFS_OK) return rc;

    if (bt->is_virtual) {
        uint64_t min_snap = bt->vol ? apfs_vol_min_snap_xid(bt->vol) : 0;
        rc = apfs_omap_set(nx, &bt->vol->omap_tree_paddr, node_oid, tx_xid, new_paddr, 0, min_snap);
        if (rc != APFS_OK) return rc;
        bt->omap_tree_paddr = bt->vol->omap_tree_paddr;
        bt->vol->dirty = true;
    } else if (!is_new_node && old_paddr != 0) {
        /* Physical node: defer free old block until after commit */
        rc = apfs_sm_defer_free(nx, old_paddr, 1);
        if (rc != APFS_OK) return rc;
    }

    if (out_node_id) *out_node_id = node_oid;
    if (out_paddr)   *out_paddr   = new_paddr;
    return APFS_OK;
}

/* =========================================================================
 * Iterative COW Upsert (Insert / Replace + Split + Root Growth)
 * ========================================================================= */

typedef struct {
    uint64_t node_id;
    uint64_t paddr;
    uint32_t child_idx;
    uint8_t *blk;
} bt_path_frame_t;

int apfs_btree_upsert(apfs_btree_ctx_t *bt,
                      const uint8_t *key, uint16_t klen,
                      const uint8_t *val, uint16_t vlen,
                      bool allow_replace) {
    if (!bt || !bt->nx || !bt->root_oid_ptr || *bt->root_oid_ptr == 0 || !bt->cmp) {
        return APFS_ERR_INVAL;
    }
    if (bt->nx->read_only) return APFS_ERR_ROFS;

    apfs_container_t *nx = bt->nx;
    uint32_t bs = nx->block_size;
    uint64_t tx_xid = nx->next_xid;
    uint32_t storage_flags = bt->is_virtual ? APFS_OBJ_VIRTUAL : APFS_OBJ_PHYSICAL;

    bt_path_frame_t path[APFS_BTREE_MAX_DEPTH];
    apfs_memset(path, 0, sizeof(path));
    int depth = 0;
    int rc = APFS_OK;

    /* 1. Descend to leaf, recording full path */
    uint64_t cur_id = *bt->root_oid_ptr;
    while (depth < (int)APFS_BTREE_MAX_DEPTH) {
        uint8_t *blk = (uint8_t *)apfs_zalloc(&nx->ops, bs);
        if (!blk) { rc = APFS_ERR_NOMEM; goto cleanup; }
        uint64_t paddr = 0;
        rc = bt_read_node(bt, cur_id, &paddr, blk);
        if (rc != APFS_OK) { apfs_free(&nx->ops, blk); goto cleanup; }

        path[depth].node_id = cur_id;
        path[depth].paddr   = paddr;
        path[depth].blk     = blk;

        uint16_t flags = apfs_rd_le16(blk + 32);
        if (flags & APFS_BTNODE_LEAF) {
            depth++;
            break;
        }

        uint32_t nkeys = apfs_rd_le32(blk + 36);
        if (nkeys == 0) {
            depth++;
            rc = APFS_ERR_CORRUPT;
            goto cleanup;
        }
        bool exact = false;
        uint32_t idx = bt_search_node(bt, blk, key, klen, &exact);
        uint32_t cidx = exact ? idx : (idx > 0 ? idx - 1 : 0);
        path[depth].child_idx = cidx;

        bt_kv_t kv;
        if (!bt_get_kv(blk, bs, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen, cidx, &kv) ||
            kv.vlen < 8) {
            depth++;
            rc = APFS_ERR_CORRUPT;
            goto cleanup;
        }
        cur_id = apfs_rd_le64(kv.v);
        depth++;
    }
    if (depth == 0) { rc = APFS_ERR_CORRUPT; goto cleanup; }

    /* Save root btree_info_t */
    uint8_t root_info[40];
    apfs_memcpy(root_info, path[0].blk + (bs - 40U), 40U);
    uint64_t total_keys  = apfs_rd_le64(root_info + 24);
    uint64_t total_nodes = apfs_rd_le64(root_info + 32);
    uint32_t longest_k   = apfs_rd_le32(root_info + 16);
    uint32_t longest_v   = apfs_rd_le32(root_info + 20);
    if (klen > longest_k) longest_k = klen;
    if (vlen > longest_v) longest_v = vlen;

    /* 2. Modify leaf, then propagate splits / COW updates bottom-up */
    bool     has_split    = false;
    uint8_t  split_key[512];
    uint16_t split_klen   = 0;
    uint64_t split_r_id   = 0;
    uint64_t updated_c_id = 0;
    bool     replaced_key = false;

    /* Temporary working buffers */
    uint8_t *new_left  = (uint8_t *)apfs_zalloc(&nx->ops, bs);
    uint8_t *new_right = (uint8_t *)apfs_zalloc(&nx->ops, bs);
    bt_kv_t *arr = (bt_kv_t *)apfs_zalloc(&nx->ops, 512U * sizeof(bt_kv_t));
    if (!new_left || !new_right || !arr) {
        apfs_free(&nx->ops, new_left);
        apfs_free(&nx->ops, new_right);
        apfs_free(&nx->ops, arr);
        rc = APFS_ERR_NOMEM;
        goto cleanup;
    }

    uint8_t child_val_buf[8];
    uint8_t split_val_buf[8];
    uint8_t updated_first_key[512];
    uint16_t updated_first_klen = 0;
    bool update_parent_key = false;

    for (int lvl = depth - 1; lvl >= 0; lvl--) {
        uint8_t *blk   = path[lvl].blk;
        uint16_t flags = apfs_rd_le16(blk + 32);
        uint16_t n_lvl = apfs_rd_le16(blk + 34);
        uint32_t nkeys = apfs_rd_le32(blk + 36);
        uint32_t otype = apfs_rd_le32(blk + 24);
        uint32_t osub  = apfs_rd_le32(blk + 28);
        bool is_root   = (lvl == 0);

        if (nkeys + 2U > 512U) {
            rc = APFS_ERR_CORRUPT;
            break;
        }

        uint32_t out_cnt = 0;
        if (lvl == depth - 1) {
            /* Leaf level: insert or replace (key, val) */
            bool exact = false;
            uint32_t pos = bt_search_node(bt, blk, key, klen, &exact);
            if (exact && !allow_replace) {
                rc = APFS_ERR_EXIST;
                break;
            }
            replaced_key = exact;
            for (uint32_t i = 0; i < nkeys; i++) {
                if (i == pos) {
                    arr[out_cnt].k = key; arr[out_cnt].klen = klen;
                    arr[out_cnt].v = val; arr[out_cnt].vlen = vlen;
                    out_cnt++;
                    if (exact) continue; /* skip old entry */
                }
                bt_get_kv(blk, bs, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen, i, &arr[out_cnt]);
                out_cnt++;
            }
            if (pos == nkeys) {
                arr[out_cnt].k = key; arr[out_cnt].klen = klen;
                arr[out_cnt].v = val; arr[out_cnt].vlen = vlen;
                out_cnt++;
            }
            if (!replaced_key) total_keys++;
            if (pos == 0 && !exact && !is_root && klen <= sizeof(updated_first_key)) {
                apfs_memcpy(updated_first_key, key, klen);
                updated_first_klen = klen;
                update_parent_key = true;
            }
        } else {
            /* Internal level: update child pointer at child_idx, and insert split_r if split */
            uint32_t cidx = path[lvl].child_idx;
            apfs_wr_le64(child_val_buf, updated_c_id);
            apfs_wr_le64(split_val_buf, split_r_id);
            bool next_update_parent_key = false;

            for (uint32_t i = 0; i < nkeys; i++) {
                bt_kv_t kv;
                bt_get_kv(blk, bs, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen, i, &kv);
                if (i == cidx) {
                    if (update_parent_key) {
                        kv.k = updated_first_key;
                        kv.klen = updated_first_klen;
                        if (i == 0 && !is_root) next_update_parent_key = true;
                    }
                    kv.v = child_val_buf;
                    kv.vlen = 8;
                    arr[out_cnt++] = kv;
                    if (has_split) {
                        arr[out_cnt].k = split_key;
                        arr[out_cnt].klen = split_klen;
                        arr[out_cnt].v = split_val_buf;
                        arr[out_cnt].vlen = 8;
                        out_cnt++;
                    }
                } else {
                    arr[out_cnt++] = kv;
                }
            }
            update_parent_key = next_update_parent_key;
            has_split = false;
        }

        if (is_root) {
            apfs_wr_le32(root_info + 16, longest_k);
            apfs_wr_le32(root_info + 20, longest_v);
            apfs_wr_le64(root_info + 24, total_keys);
            apfs_wr_le64(root_info + 32, total_nodes);
        }

        /* Try packing all entries into a single node */
        if (bt_pack_node(new_left, bs, path[lvl].node_id, tx_xid, otype, osub,
                         flags, n_lvl, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen,
                         arr, out_cnt, is_root ? root_info : NULL)) {
            uint64_t new_id = 0, new_pa = 0;
            rc = bt_cow_write_node(bt, path[lvl].node_id, path[lvl].paddr, false,
                                   new_left, &new_id, &new_pa);
            if (rc != APFS_OK) break;
            updated_c_id = new_id;
            has_split = false;
            if (is_root) *bt->root_oid_ptr = new_id;
        } else {
            /* Node overflow -> split at midpoint */
            uint32_t mid = out_cnt / 2U;
            if (mid == 0 || mid >= out_cnt) { rc = APFS_ERR_CORRUPT; break; }

            uint16_t child_flags = (uint16_t)(flags & ~APFS_BTNODE_ROOT);
            uint32_t child_otype = storage_flags | APFS_OBJECT_TYPE_BTREE_NODE;

            if (!bt_pack_node(new_left, bs, path[lvl].node_id, tx_xid, child_otype, osub,
                              child_flags, n_lvl, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen,
                              arr, mid, NULL) ||
                !bt_pack_node(new_right, bs, 0, tx_xid, child_otype, osub,
                              child_flags, n_lvl, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen,
                              arr + mid, out_cnt - mid, NULL)) {
                rc = APFS_ERR_RANGE;
                break;
            }

            uint64_t left_id = 0, right_id = 0;
            /* If splitting root, left child becomes a brand-new non-root node if virtual?
             * No: left child keeps old_node_id if non-root, or gets a fresh OID if root splits
             * so root keeps its own OID! */
            bool left_is_new = is_root;
            rc = bt_cow_write_node(bt, is_root ? 0 : path[lvl].node_id,
                                   is_root ? 0 : path[lvl].paddr,
                                   left_is_new, new_left, &left_id, NULL);
            if (rc != APFS_OK) break;
            rc = bt_cow_write_node(bt, 0, 0, true, new_right, &right_id, NULL);
            if (rc != APFS_OK) break;
            total_nodes++;

            if (!is_root) {
                if (arr[mid].klen > sizeof(split_key)) { rc = APFS_ERR_RANGE; break; }
                apfs_memcpy(split_key, arr[mid].k, arr[mid].klen);
                split_klen   = arr[mid].klen;
                split_r_id   = right_id;
                updated_c_id = left_id;
                has_split    = true;
            } else {
                /* Root split: create new root node at n_lvl + 1 */
                if (n_lvl + 1 >= APFS_BTREE_MAX_DEPTH) { rc = APFS_ERR_DEPTH; break; }
                total_nodes++;
                apfs_wr_le32(root_info + 16, longest_k);
                apfs_wr_le32(root_info + 20, longest_v);
                apfs_wr_le64(root_info + 24, total_keys);
                apfs_wr_le64(root_info + 32, total_nodes);

                uint8_t lv_buf[8], rv_buf[8];
                apfs_wr_le64(lv_buf, left_id);
                apfs_wr_le64(rv_buf, right_id);

                bt_kv_t r_ent[2];
                r_ent[0].k = arr[0].k;   r_ent[0].klen = arr[0].klen;
                r_ent[0].v = lv_buf;     r_ent[0].vlen = 8;
                r_ent[1].k = arr[mid].k; r_ent[1].klen = arr[mid].klen;
                r_ent[1].v = rv_buf;     r_ent[1].vlen = 8;

                uint16_t new_rflags = (uint16_t)((flags & ~APFS_BTNODE_LEAF) | APFS_BTNODE_ROOT);
                uint32_t root_otype = storage_flags | APFS_OBJECT_TYPE_BTREE;

                if (!bt_pack_node(new_left, bs, path[0].node_id, tx_xid, root_otype, osub,
                                  new_rflags, (uint16_t)(n_lvl + 1), bt->is_fixed_kv,
                                  bt->fixed_klen, bt->fixed_vlen, r_ent, 2, root_info)) {
                    rc = APFS_ERR_RANGE;
                    break;
                }
                uint64_t new_root_id = 0;
                rc = bt_cow_write_node(bt, path[0].node_id, path[0].paddr, false,
                                       new_left, &new_root_id, NULL);
                if (rc != APFS_OK) break;
                *bt->root_oid_ptr = new_root_id;
            }
        }
    }

    apfs_free(&nx->ops, new_left);
    apfs_free(&nx->ops, new_right);
    apfs_free(&nx->ops, arr);

cleanup:
    for (int i = 0; i < depth; i++) {
        if (path[i].blk) apfs_free(&nx->ops, path[i].blk);
    }
    return rc;
}

/* =========================================================================
 * Iterative COW Delete
 * ========================================================================= */

int apfs_btree_delete(apfs_btree_ctx_t *bt,
                      const uint8_t *key, uint16_t klen) {
    if (!bt || !bt->nx || !bt->root_oid_ptr || *bt->root_oid_ptr == 0 || !bt->cmp) {
        return APFS_ERR_INVAL;
    }
    if (bt->nx->read_only) return APFS_ERR_ROFS;

    apfs_container_t *nx = bt->nx;
    uint32_t bs = nx->block_size;
    uint64_t tx_xid = nx->next_xid;

    bt_path_frame_t path[APFS_BTREE_MAX_DEPTH];
    apfs_memset(path, 0, sizeof(path));
    int depth = 0;
    int rc = APFS_OK;

    uint64_t cur_id = *bt->root_oid_ptr;
    while (depth < (int)APFS_BTREE_MAX_DEPTH) {
        uint8_t *blk = (uint8_t *)apfs_zalloc(&nx->ops, bs);
        if (!blk) { rc = APFS_ERR_NOMEM; goto cleanup; }
        uint64_t paddr = 0;
        rc = bt_read_node(bt, cur_id, &paddr, blk);
        if (rc != APFS_OK) { apfs_free(&nx->ops, blk); goto cleanup; }

        path[depth].node_id = cur_id;
        path[depth].paddr   = paddr;
        path[depth].blk     = blk;

        uint16_t flags = apfs_rd_le16(blk + 32);
        if (flags & APFS_BTNODE_LEAF) {
            depth++;
            break;
        }
        uint32_t nkeys = apfs_rd_le32(blk + 36);
        if (nkeys == 0) { depth++; rc = APFS_ERR_NOENT; goto cleanup; }
        bool exact = false;
        uint32_t idx = bt_search_node(bt, blk, key, klen, &exact);
        uint32_t cidx = exact ? idx : (idx > 0 ? idx - 1 : 0);
        path[depth].child_idx = cidx;

        bt_kv_t kv;
        if (!bt_get_kv(blk, bs, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen, cidx, &kv) ||
            kv.vlen < 8) {
            depth++;
            rc = APFS_ERR_CORRUPT;
            goto cleanup;
        }
        cur_id = apfs_rd_le64(kv.v);
        depth++;
    }
    if (depth == 0) { rc = APFS_ERR_CORRUPT; goto cleanup; }

    /* Verify key exists in leaf */
    uint8_t *leaf = path[depth - 1].blk;
    bool exact = false;
    uint32_t del_pos = bt_search_node(bt, leaf, key, klen, &exact);
    if (!exact) { rc = APFS_ERR_NOENT; goto cleanup; }

    uint8_t root_info[40];
    apfs_memcpy(root_info, path[0].blk + (bs - 40U), 40U);
    uint64_t total_keys  = apfs_rd_le64(root_info + 24);
    uint64_t total_nodes = apfs_rd_le64(root_info + 32);
    if (total_keys > 0) total_keys--;

    uint8_t *new_blk = (uint8_t *)apfs_zalloc(&nx->ops, bs);
    bt_kv_t *arr = (bt_kv_t *)apfs_zalloc(&nx->ops, 512U * sizeof(bt_kv_t));
    if (!new_blk || !arr) {
        apfs_free(&nx->ops, new_blk);
        apfs_free(&nx->ops, arr);
        rc = APFS_ERR_NOMEM;
        goto cleanup;
    }

    bool     child_removed = false;
    uint64_t updated_c_id  = 0;
    uint8_t  child_val_buf[8];
    uint8_t  new_first_key[512];
    uint16_t new_first_klen = 0;
    bool     update_parent_key = false;

    for (int lvl = depth - 1; lvl >= 0; lvl--) {
        uint8_t *blk   = path[lvl].blk;
        uint16_t flags = apfs_rd_le16(blk + 32);
        uint16_t n_lvl = apfs_rd_le16(blk + 34);
        uint32_t nkeys = apfs_rd_le32(blk + 36);
        uint32_t otype = apfs_rd_le32(blk + 24);
        uint32_t osub  = apfs_rd_le32(blk + 28);
        bool is_root   = (lvl == 0);

        uint32_t out_cnt = 0;
        if (lvl == depth - 1) {
            for (uint32_t i = 0; i < nkeys; i++) {
                if (i == del_pos) continue;
                bt_get_kv(blk, bs, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen, i, &arr[out_cnt++]);
            }
            if (out_cnt == 0 && !is_root) {
                /* Free empty non-root leaf */
                if (bt->is_virtual) {
                    uint64_t min_snap = bt->vol ? apfs_vol_min_snap_xid(bt->vol) : 0;
                    apfs_omap_delete(nx, &bt->vol->omap_tree_paddr, path[lvl].node_id, tx_xid, min_snap);
                    bt->omap_tree_paddr = bt->vol->omap_tree_paddr;
                } else {
                    apfs_sm_defer_free(nx, path[lvl].paddr, 1);
                }
                if (total_nodes > 1) total_nodes--;
                child_removed = true;
                continue;
            }
            if (del_pos == 0 && out_cnt > 0 && !is_root && arr[0].klen <= sizeof(new_first_key)) {
                apfs_memcpy(new_first_key, arr[0].k, arr[0].klen);
                new_first_klen = arr[0].klen;
                update_parent_key = true;
            }
        } else {
            uint32_t cidx = path[lvl].child_idx;
            apfs_wr_le64(child_val_buf, updated_c_id);
            bool next_update_parent = false;
            for (uint32_t i = 0; i < nkeys; i++) {
                if (i == cidx && child_removed) continue;
                bt_kv_t kv;
                bt_get_kv(blk, bs, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen, i, &kv);
                if (i == cidx) {
                    if (update_parent_key) {
                        kv.k = new_first_key;
                        kv.klen = new_first_klen;
                        if (out_cnt == 0 && !is_root) next_update_parent = true;
                    }
                    kv.v = child_val_buf;
                    kv.vlen = 8;
                }
                arr[out_cnt++] = kv;
            }
            if (child_removed && cidx == 0 && out_cnt > 0 && !is_root && arr[0].klen <= sizeof(new_first_key)) {
                apfs_memcpy(new_first_key, arr[0].k, arr[0].klen);
                new_first_klen = arr[0].klen;
                next_update_parent = true;
            }
            update_parent_key = next_update_parent;
            child_removed = false;

            if (out_cnt == 0 && !is_root) {
                if (bt->is_virtual) {
                    uint64_t min_snap = bt->vol ? apfs_vol_min_snap_xid(bt->vol) : 0;
                    apfs_omap_delete(nx, &bt->vol->omap_tree_paddr, path[lvl].node_id, tx_xid, min_snap);
                    bt->omap_tree_paddr = bt->vol->omap_tree_paddr;
                } else {
                    apfs_sm_defer_free(nx, path[lvl].paddr, 1);
                }
                if (total_nodes > 1) total_nodes--;
                child_removed = true;
                continue;
            }
            /* If root has 0 children left, convert root back into empty leaf */
            if (is_root && out_cnt == 0) {
                flags |= APFS_BTNODE_LEAF;
                n_lvl = 0;
            }
        }

        if (is_root) {
            apfs_wr_le64(root_info + 24, total_keys);
            apfs_wr_le64(root_info + 32, total_nodes);
        }

        if (!bt_pack_node(new_blk, bs, path[lvl].node_id, tx_xid, otype, osub,
                          flags, n_lvl, bt->is_fixed_kv, bt->fixed_klen, bt->fixed_vlen,
                          arr, out_cnt, is_root ? root_info : NULL)) {
            rc = APFS_ERR_RANGE;
            break;
        }

        uint64_t new_id = 0;
        rc = bt_cow_write_node(bt, path[lvl].node_id, path[lvl].paddr, false,
                               new_blk, &new_id, NULL);
        if (rc != APFS_OK) break;
        updated_c_id = new_id;
        if (is_root) *bt->root_oid_ptr = new_id;
    }

    apfs_free(&nx->ops, new_blk);
    apfs_free(&nx->ops, arr);

cleanup:
    for (int i = 0; i < depth; i++) {
        if (path[i].blk) apfs_free(&nx->ops, path[i].blk);
    }
    return rc;
}
