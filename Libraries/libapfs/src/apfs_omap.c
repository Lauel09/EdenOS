/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * APFS Object Map (OMAP) B-tree operations supporting container and volume
 * virtual OID -> physical address translation with snapshot XID filtering.
 */

#include "apfs_internal.h"

static int omap_key_cmp(const uint8_t *k1, uint16_t k1_len,
                        const uint8_t *k2, uint16_t k2_len,
                        void *ctx) {
    (void)k1_len; (void)k2_len; (void)ctx;
    uint64_t oid1 = apfs_rd_le64(k1);
    uint64_t oid2 = apfs_rd_le64(k2);
    if (oid1 < oid2) return -1;
    if (oid1 > oid2) return 1;
    uint64_t xid1 = apfs_rd_le64(k1 + 8);
    uint64_t xid2 = apfs_rd_le64(k2 + 8);
    if (xid1 < xid2) return -1;
    if (xid1 > xid2) return 1;
    return 0;
}

static void omap_make_bt(apfs_container_t *nx, uint64_t *tree_paddr_ptr,
                         apfs_btree_ctx_t *bt) {
    apfs_memset(bt, 0, sizeof(*bt));
    bt->nx           = nx;
    bt->vol          = NULL;
    bt->root_oid_ptr = tree_paddr_ptr;
    bt->obj_subtype  = APFS_OBJECT_TYPE_OMAP;
    bt->is_virtual   = false;
    bt->is_fixed_kv  = true;
    bt->fixed_klen   = sizeof(omap_key_t);
    bt->fixed_vlen   = sizeof(omap_val_t);
    bt->cmp          = omap_key_cmp;
}

typedef struct {
    uint64_t target_oid;
    uint64_t max_xid;
    bool     found;
    uint64_t best_xid;
    uint64_t best_paddr;
    uint32_t best_flags;
} omap_scan_ctx_t;

static bool omap_lookup_scan_cb(const uint8_t *k, uint16_t klen,
                                const uint8_t *v, uint16_t vlen,
                                void *ctx) {
    if (klen < sizeof(omap_key_t) || vlen < sizeof(omap_val_t)) return false;
    omap_scan_ctx_t *sc = (omap_scan_ctx_t *)ctx;
    uint64_t oid = apfs_rd_le64(k);
    uint64_t xid = apfs_rd_le64(k + 8);
    if (oid < sc->target_oid) return true;
    if (oid > sc->target_oid) return false;
    if (sc->max_xid != 0 && xid > sc->max_xid) return false;

    if (!sc->found || xid >= sc->best_xid) {
        sc->found      = true;
        sc->best_xid   = xid;
        sc->best_flags = apfs_rd_le32(v);
        sc->best_paddr = apfs_rd_le64(v + 8);
    }
    return true;
}

int apfs_omap_lookup(apfs_container_t *nx, uint64_t omap_tree_paddr,
                     uint64_t target_oid, uint64_t max_xid,
                     uint64_t *out_paddr, uint32_t *out_flags) {
    if (!nx || omap_tree_paddr == 0) return APFS_ERR_INVAL;

    uint64_t root_copy = omap_tree_paddr;
    apfs_btree_ctx_t bt;
    omap_make_bt(nx, &root_copy, &bt);

    uint8_t start_key[16];
    apfs_wr_le64(start_key,     target_oid);
    apfs_wr_le64(start_key + 8, 0);

    omap_scan_ctx_t sc;
    apfs_memset(&sc, 0, sizeof(sc));
    sc.target_oid = target_oid;
    sc.max_xid    = max_xid;

    int rc = apfs_btree_scan(&bt, start_key, 16, omap_lookup_scan_cb, &sc);
    if (rc != APFS_OK) return rc;
    if (!sc.found) return APFS_ERR_NOENT;
    if (out_flags) *out_flags = sc.best_flags;
    if (sc.best_flags & APFS_OMAP_VAL_DELETED) return APFS_ERR_NOENT;
    if (out_paddr) *out_paddr = sc.best_paddr;
    return APFS_OK;
}

int apfs_omap_set(apfs_container_t *nx, uint64_t *omap_tree_paddr,
                  uint64_t oid, uint64_t xid, uint64_t paddr, uint32_t flags,
                  uint64_t min_snap_xid) {
    if (!nx || !omap_tree_paddr || *omap_tree_paddr == 0) return APFS_ERR_INVAL;

    /* Find existing latest entry for this OID so we can free/replace if not pinned by snapshot */
    apfs_btree_ctx_t bt;
    omap_make_bt(nx, omap_tree_paddr, &bt);

    uint8_t start_key[16];
    apfs_wr_le64(start_key,     oid);
    apfs_wr_le64(start_key + 8, 0);

    omap_scan_ctx_t sc;
    apfs_memset(&sc, 0, sizeof(sc));
    sc.target_oid = oid;
    sc.max_xid    = 0;
    (void)apfs_btree_scan(&bt, start_key, 16, omap_lookup_scan_cb, &sc);

    if (sc.found) {
        bool pinned_by_snap = (min_snap_xid != 0 && sc.best_xid <= min_snap_xid);
        if (!pinned_by_snap) {
            if (sc.best_paddr != 0 && sc.best_paddr != paddr && !(sc.best_flags & APFS_OMAP_VAL_DELETED)) {
                (void)apfs_sm_defer_free(nx, sc.best_paddr, 1);
            }
            if (sc.best_xid != xid) {
                uint8_t old_k[16];
                apfs_wr_le64(old_k,     oid);
                apfs_wr_le64(old_k + 8, sc.best_xid);
                (void)apfs_btree_delete(&bt, old_k, 16);
            }
        }
    }

    uint8_t k[16], v[16];
    apfs_wr_le64(k,     oid);
    apfs_wr_le64(k + 8, xid);
    apfs_wr_le32(v,     flags);
    apfs_wr_le32(v + 4, nx->block_size);
    apfs_wr_le64(v + 8, paddr);

    return apfs_btree_upsert(&bt, k, 16, v, 16, true);
}

int apfs_omap_delete(apfs_container_t *nx, uint64_t *omap_tree_paddr,
                     uint64_t oid, uint64_t xid, uint64_t min_snap_xid) {
    if (!nx || !omap_tree_paddr || *omap_tree_paddr == 0) return APFS_ERR_INVAL;

    apfs_btree_ctx_t bt;
    omap_make_bt(nx, omap_tree_paddr, &bt);

    uint8_t start_key[16];
    apfs_wr_le64(start_key,     oid);
    apfs_wr_le64(start_key + 8, 0);

    omap_scan_ctx_t sc;
    apfs_memset(&sc, 0, sizeof(sc));
    sc.target_oid = oid;
    sc.max_xid    = 0;
    (void)apfs_btree_scan(&bt, start_key, 16, omap_lookup_scan_cb, &sc);
    if (!sc.found) return APFS_OK;

    bool pinned_by_snap = (min_snap_xid != 0 && sc.best_xid <= min_snap_xid);
    if (pinned_by_snap) {
        /* Insert tombstone for current xid while keeping snapshot's older mapping */
        uint8_t k[16], v[16];
        apfs_wr_le64(k,     oid);
        apfs_wr_le64(k + 8, xid);
        apfs_wr_le32(v,     APFS_OMAP_VAL_DELETED);
        apfs_wr_le32(v + 4, 0);
        apfs_wr_le64(v + 8, 0);
        return apfs_btree_upsert(&bt, k, 16, v, 16, true);
    } else {
        if (sc.best_paddr != 0 && !(sc.best_flags & APFS_OMAP_VAL_DELETED)) {
            (void)apfs_sm_defer_free(nx, sc.best_paddr, 1);
        }
        uint8_t old_k[16];
        apfs_wr_le64(old_k,     oid);
        apfs_wr_le64(old_k + 8, sc.best_xid);
        return apfs_btree_delete(&bt, old_k, 16);
    }
}

int apfs_omap_write_header(apfs_container_t *nx, uint64_t old_omap_paddr,
                           uint64_t new_tree_paddr, uint64_t *out_omap_paddr) {
    uint8_t *blk = (uint8_t *)apfs_zalloc(&nx->ops, nx->block_size);
    if (!blk) return APFS_ERR_NOMEM;

    int rc = apfs_read_obj_block(&nx->ops, nx->part_offset, nx->block_size, old_omap_paddr, blk);
    if (rc != APFS_OK) { apfs_free(&nx->ops, blk); return rc; }

    uint64_t new_paddr = 0;
    rc = apfs_sm_alloc_block(nx, &new_paddr);
    if (rc != APFS_OK) { apfs_free(&nx->ops, blk); return rc; }

    apfs_wr_le64(blk + 8,  new_paddr);
    apfs_wr_le64(blk + 16, nx->next_xid);
    apfs_wr_le64(blk + 48, new_tree_paddr);

    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, nx->block_size, new_paddr, blk);
    apfs_free(&nx->ops, blk);
    if (rc != APFS_OK) return rc;

    (void)apfs_sm_defer_free(nx, old_omap_paddr, 1);
    *out_omap_paddr = new_paddr;
    return APFS_OK;
}
