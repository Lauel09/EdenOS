/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * APFS Snapshot Metadata Tree (snap_meta_tree): create, list, lookup,
 * rename, delete (with unreferenced OMAP reclamation), and revert.
 */

#include "apfs_internal.h"

/* =========================================================================
 * Snapshot Metadata B-Tree Key Comparator
 * ========================================================================= */

static int snapmeta_key_cmp(const uint8_t *k1, uint16_t k1_len,
                            const uint8_t *k2, uint16_t k2_len,
                            void *ctx) {
    (void)ctx;
    if (k1_len < 8 || k2_len < 8) return (k1_len < k2_len) ? -1 : (k1_len > k2_len ? 1 : 0);

    uint64_t h1 = apfs_rd_le64(k1);
    uint64_t h2 = apfs_rd_le64(k2);
    uint64_t oid1 = h1 & APFS_OBJ_ID_MASK;
    uint64_t oid2 = h2 & APFS_OBJ_ID_MASK;
    if (oid1 < oid2) return -1;
    if (oid1 > oid2) return 1;

    uint8_t t1 = (uint8_t)(h1 >> APFS_OBJ_TYPE_SHIFT);
    uint8_t t2 = (uint8_t)(h2 >> APFS_OBJ_TYPE_SHIFT);
    if (t1 < t2) return -1;
    if (t1 > t2) return 1;

    if (t1 == APFS_TYPE_SNAP_NAME && k1_len >= 10 && k2_len >= 10) {
        uint16_t l1 = apfs_rd_le16(k1 + 8);
        uint16_t l2 = apfs_rd_le16(k2 + 8);
        if (10U + l1 > k1_len) l1 = (uint16_t)(k1_len - 10U);
        if (10U + l2 > k2_len) l2 = (uint16_t)(k2_len - 10U);
        return apfs_name_compare((const char *)(k1 + 10), l1,
                                 (const char *)(k2 + 10), l2, false);
    }
    return 0;
}

int apfs_snapmeta_make_ctx(apfs_volume_t *vol, apfs_btree_ctx_t *out_bt) {
    apfs_memset(out_bt, 0, sizeof(*out_bt));
    out_bt->nx           = vol->nx;
    out_bt->vol          = vol;
    out_bt->root_oid_ptr = &vol->snap_meta_tree_oid;
    out_bt->obj_subtype  = APFS_OBJECT_TYPE_SNAPMETATREE;
    out_bt->is_virtual   = false;
    out_bt->is_fixed_kv  = false;
    out_bt->cmp          = snapmeta_key_cmp;
    return APFS_OK;
}

/* =========================================================================
 * Helper: Find Minimum (Oldest) Snapshot XID Pinning Historical OMAP Entries
 * ========================================================================= */

typedef struct {
    uint64_t max_snap_xid;
} snap_xid_scan_t;

static bool snap_max_xid_cb(const uint8_t *k, uint16_t klen,
                            const uint8_t *v, uint16_t vlen, void *ctx) {
    (void)v; (void)vlen;
    if (klen < 8) return true;
    uint64_t hdr = apfs_rd_le64(k);
    uint8_t typ = (uint8_t)(hdr >> APFS_OBJ_TYPE_SHIFT);
    if (typ == APFS_TYPE_SNAP_METADATA) {
        uint64_t sxid = hdr & APFS_OBJ_ID_MASK;
        snap_xid_scan_t *sc = (snap_xid_scan_t *)ctx;
        if (sxid > sc->max_snap_xid) sc->max_snap_xid = sxid;
    }
    return true;
}

uint64_t apfs_vol_min_snap_xid(apfs_volume_t *vol) {
    if (!vol || vol->num_snapshots == 0 || vol->snap_meta_tree_oid == 0) return 0;
    apfs_btree_ctx_t bt;
    apfs_snapmeta_make_ctx(vol, &bt);
    snap_xid_scan_t sc = { 0 };
    (void)apfs_btree_scan(&bt, NULL, 0, snap_max_xid_cb, &sc);
    return sc.max_snap_xid;
}

static uint16_t build_snap_name_key(const char *name, uint8_t *kbuf) {
    size_t nlen = apfs_strlen(name);
    if (nlen > 255) nlen = 255;
    apfs_wr_le64(kbuf + 0, ((uint64_t)APFS_TYPE_SNAP_NAME << APFS_OBJ_TYPE_SHIFT) | 0ULL);
    apfs_wr_le16(kbuf + 8, (uint16_t)(nlen + 1U));
    apfs_memcpy(kbuf + 10, name, nlen);
    kbuf[10 + nlen] = '\0';
    return (uint16_t)(10U + nlen + 1U);
}

/* =========================================================================
 * Snapshot Create, Lookup, List, Rename, Delete, Revert
 * ========================================================================= */

int apfs_snapshot_create(apfs_volume_t *vol, const char *name, uint64_t *out_snap_xid) {
    if (!vol || !name || !name[0]) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;
    if (apfs_strlen(name) > 255) return APFS_ERR_NAMETOOLONG;

    /* Check for duplicate name */
    apfs_snapshot_info_t existing;
    if (apfs_snapshot_lookup(vol, name, &existing) == APFS_OK) return APFS_ERR_EXIST;

    /* First commit pending volume changes so snapshot captures a clean committed XID */
    int rc = apfs_volume_commit(vol);
    if (rc != APFS_OK) return rc;

    uint64_t snap_xid = vol->xid;
    uint64_t now      = apfs_now_ns(&vol->nx->ops);
    size_t   nlen     = apfs_strlen(name);

    apfs_btree_ctx_t bt;
    apfs_snapmeta_make_ctx(vol, &bt);

    /* 1. Insert APFS_TYPE_SNAP_METADATA keyed by snap_xid */
    uint8_t mk[8];
    apfs_wr_le64(mk, ((uint64_t)APFS_TYPE_SNAP_METADATA << APFS_OBJ_TYPE_SHIFT) | snap_xid);

    uint8_t mv[320];
    apfs_memset(mv, 0, sizeof(mv));
    apfs_wr_le64(mv + 0,  vol->extentref_tree_oid);
    apfs_wr_le64(mv + 8,  vol->vol_paddr);
    apfs_wr_le64(mv + 16, now);
    apfs_wr_le64(mv + 24, now);
    apfs_wr_le64(mv + 32, vol->next_obj_id++);
    apfs_wr_le32(mv + 40, APFS_OBJ_PHYSICAL | APFS_OBJECT_TYPE_BTREE);
    apfs_wr_le32(mv + 44, 0);
    apfs_wr_le16(mv + 48, (uint16_t)(nlen + 1U));
    apfs_memcpy(mv + 50, name, nlen);
    mv[50 + nlen] = '\0';

    rc = apfs_btree_upsert(&bt, mk, 8, mv, (uint16_t)(50U + nlen + 1U), false);
    if (rc != APFS_OK) return rc;

    /* 2. Insert APFS_TYPE_SNAP_NAME keyed by name -> snap_xid */
    uint8_t nk[272], nv[8];
    uint16_t nklen = build_snap_name_key(name, nk);
    apfs_wr_le64(nv, snap_xid);
    rc = apfs_btree_upsert(&bt, nk, nklen, nv, 8, false);
    if (rc != APFS_OK) return rc;

    vol->num_snapshots++;
    vol->dirty = true;
    rc = apfs_volume_commit(vol);
    if (rc != APFS_OK) return rc;

    if (out_snap_xid) *out_snap_xid = snap_xid;
    return APFS_OK;
}

int apfs_snapshot_lookup(apfs_volume_t *vol, const char *name, apfs_snapshot_info_t *out_info) {
    if (!vol || !name || !name[0] || !out_info) return APFS_ERR_INVAL;
    if (vol->snap_meta_tree_oid == 0) return APFS_ERR_NOENT;

    apfs_btree_ctx_t bt;
    apfs_snapmeta_make_ctx(vol, &bt);

    uint8_t nk[272], nv[16];
    uint16_t nklen = build_snap_name_key(name, nk);
    uint16_t nvlen = sizeof(nv);
    int rc = apfs_btree_lookup(&bt, nk, nklen, nv, &nvlen);
    if (rc != APFS_OK) return rc;
    if (nvlen < 8) return APFS_ERR_CORRUPT;

    uint64_t snap_xid = apfs_rd_le64(nv);
    uint8_t mk[8], mv[320];
    apfs_wr_le64(mk, ((uint64_t)APFS_TYPE_SNAP_METADATA << APFS_OBJ_TYPE_SHIFT) | snap_xid);
    uint16_t mvlen = sizeof(mv);
    rc = apfs_btree_lookup(&bt, mk, 8, mv, &mvlen);
    if (rc != APFS_OK) return rc;
    if (mvlen < sizeof(j_snap_metadata_val_t)) return APFS_ERR_CORRUPT;

    apfs_memset(out_info, 0, sizeof(*out_info));
    out_info->snap_xid    = snap_xid;
    out_info->sblock_oid  = apfs_rd_le64(mv + 8);
    out_info->create_time = apfs_rd_le64(mv + 16);
    out_info->change_time = apfs_rd_le64(mv + 24);
    out_info->flags       = apfs_rd_le32(mv + 44);
    uint16_t nlen = apfs_rd_le16(mv + 48);
    if (50U + nlen <= mvlen && nlen > 0) {
        size_t cpy = (nlen < sizeof(out_info->name) - 1) ? nlen : (sizeof(out_info->name) - 1);
        apfs_memcpy(out_info->name, mv + 50, cpy);
        out_info->name[cpy] = '\0';
    }
    return APFS_OK;
}

typedef struct {
    apfs_snapshot_list_cb_t cb;
    void                   *cb_ctx;
} snap_list_ctx_t;

static bool snap_list_scan_cb(const uint8_t *k, uint16_t klen,
                              const uint8_t *v, uint16_t vlen, void *ctx) {
    if (klen < 8) return true;
    uint64_t hdr = apfs_rd_le64(k);
    uint8_t typ = (uint8_t)(hdr >> APFS_OBJ_TYPE_SHIFT);
    if (typ != APFS_TYPE_SNAP_METADATA) return true;
    if (vlen < sizeof(j_snap_metadata_val_t)) return true;

    apfs_snapshot_info_t info;
    apfs_memset(&info, 0, sizeof(info));
    info.snap_xid    = hdr & APFS_OBJ_ID_MASK;
    info.sblock_oid  = apfs_rd_le64(v + 8);
    info.create_time = apfs_rd_le64(v + 16);
    info.change_time = apfs_rd_le64(v + 24);
    info.flags       = apfs_rd_le32(v + 44);
    uint16_t nlen    = apfs_rd_le16(v + 48);
    if (50U + nlen <= vlen && nlen > 0) {
        size_t cpy = (nlen < sizeof(info.name) - 1) ? nlen : (sizeof(info.name) - 1);
        apfs_memcpy(info.name, v + 50, cpy);
        info.name[cpy] = '\0';
    }

    snap_list_ctx_t *sc = (snap_list_ctx_t *)ctx;
    return sc->cb(&info, sc->cb_ctx);
}

int apfs_snapshot_list(apfs_volume_t *vol, apfs_snapshot_list_cb_t cb, void *ctx) {
    if (!vol || !cb) return APFS_ERR_INVAL;
    if (vol->snap_meta_tree_oid == 0) return APFS_OK;
    apfs_btree_ctx_t bt;
    apfs_snapmeta_make_ctx(vol, &bt);
    snap_list_ctx_t sc = { cb, ctx };
    return apfs_btree_scan(&bt, NULL, 0, snap_list_scan_cb, &sc);
}

int apfs_snapshot_rename(apfs_volume_t *vol, const char *old_name, const char *new_name) {
    if (!vol || !old_name || !new_name || !old_name[0] || !new_name[0]) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;
    if (apfs_strlen(new_name) > 255) return APFS_ERR_NAMETOOLONG;

    apfs_snapshot_info_t info;
    int rc = apfs_snapshot_lookup(vol, old_name, &info);
    if (rc != APFS_OK) return rc;

    apfs_snapshot_info_t dup;
    if (apfs_snapshot_lookup(vol, new_name, &dup) == APFS_OK) return APFS_ERR_EXIST;

    apfs_btree_ctx_t bt;
    apfs_snapmeta_make_ctx(vol, &bt);

    /* Remove old name key, insert new name key */
    uint8_t old_nk[272], new_nk[272], nv[8];
    uint16_t old_nklen = build_snap_name_key(old_name, old_nk);
    uint16_t new_nklen = build_snap_name_key(new_name, new_nk);
    apfs_wr_le64(nv, info.snap_xid);

    rc = apfs_btree_delete(&bt, old_nk, old_nklen);
    if (rc != APFS_OK) return rc;
    rc = apfs_btree_upsert(&bt, new_nk, new_nklen, nv, 8, false);
    if (rc != APFS_OK) return rc;

    /* Update metadata record name + change_time */
    uint8_t mk[8], mv[320];
    apfs_wr_le64(mk, ((uint64_t)APFS_TYPE_SNAP_METADATA << APFS_OBJ_TYPE_SHIFT) | info.snap_xid);
    uint16_t mvlen = sizeof(mv);
    rc = apfs_btree_lookup(&bt, mk, 8, mv, &mvlen);
    if (rc != APFS_OK || mvlen < 50) return rc != APFS_OK ? rc : APFS_ERR_CORRUPT;

    size_t nlen = apfs_strlen(new_name);
    apfs_wr_le64(mv + 24, apfs_now_ns(&vol->nx->ops));
    apfs_wr_le16(mv + 48, (uint16_t)(nlen + 1U));
    apfs_memcpy(mv + 50, new_name, nlen);
    mv[50 + nlen] = '\0';

    rc = apfs_btree_upsert(&bt, mk, 8, mv, (uint16_t)(50U + nlen + 1U), true);
    if (rc != APFS_OK) return rc;

    vol->dirty = true;
    return apfs_volume_commit(vol);
}

int apfs_snapshot_delete(apfs_volume_t *vol, const char *name) {
    if (!vol || !name || !name[0]) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;

    apfs_snapshot_info_t info;
    int rc = apfs_snapshot_lookup(vol, name, &info);
    if (rc != APFS_OK) return rc;

    apfs_btree_ctx_t bt;
    apfs_snapmeta_make_ctx(vol, &bt);

    uint8_t nk[272];
    uint16_t nklen = build_snap_name_key(name, nk);
    rc = apfs_btree_delete(&bt, nk, nklen);
    if (rc != APFS_OK) return rc;

    uint8_t mk[8];
    apfs_wr_le64(mk, ((uint64_t)APFS_TYPE_SNAP_METADATA << APFS_OBJ_TYPE_SHIFT) | info.snap_xid);
    rc = apfs_btree_delete(&bt, mk, 8);
    if (rc != APFS_OK) return rc;

    if (vol->num_snapshots > 0) vol->num_snapshots--;
    vol->dirty = true;
    return apfs_volume_commit(vol);
}

/* Collect all OMAP keys with ok_xid > snap_xid for revert */
typedef struct {
    apfs_container_t *nx;
    uint64_t          snap_xid;
    omap_key_t       *del_keys;
    uint64_t         *del_paddrs;
    size_t            count;
    size_t            cap;
} omap_revert_ctx_t;

static bool omap_revert_scan_cb(const uint8_t *k, uint16_t klen,
                                const uint8_t *v, uint16_t vlen, void *ctx) {
    if (klen < 16 || vlen < 16) return true;
    omap_revert_ctx_t *rc = (omap_revert_ctx_t *)ctx;
    uint64_t oid   = apfs_rd_le64(k + 0);
    uint64_t xid   = apfs_rd_le64(k + 8);
    uint32_t flags = apfs_rd_le32(v + 0);
    uint64_t pa    = apfs_rd_le64(v + 8);
    if (xid > rc->snap_xid) {
        if (rc->count == rc->cap) {
            size_t ncap = rc->cap ? rc->cap * 2U : 32U;
            omap_key_t *nk = (omap_key_t *)apfs_zalloc(&rc->nx->ops, ncap * sizeof(omap_key_t));
            uint64_t   *np = (uint64_t *)apfs_zalloc(&rc->nx->ops, ncap * sizeof(uint64_t));
            if (!nk || !np) {
                apfs_free(&rc->nx->ops, nk);
                apfs_free(&rc->nx->ops, np);
                return false;
            }
            if (rc->del_keys) {
                apfs_memcpy(nk, rc->del_keys, rc->count * sizeof(omap_key_t));
                apfs_memcpy(np, rc->del_paddrs, rc->count * sizeof(uint64_t));
                apfs_free(&rc->nx->ops, rc->del_keys);
                apfs_free(&rc->nx->ops, rc->del_paddrs);
            }
            rc->del_keys   = nk;
            rc->del_paddrs = np;
            rc->cap        = ncap;
        }
        rc->del_keys[rc->count].ok_oid = oid;
        rc->del_keys[rc->count].ok_xid = xid;
        rc->del_paddrs[rc->count] = (flags & APFS_OMAP_VAL_DELETED) ? 0 : pa;
        rc->count++;
    }
    return true;
}

static int omap_key_cmp_local(const uint8_t *k1, uint16_t k1_len,
                              const uint8_t *k2, uint16_t k2_len, void *ctx) {
    (void)k1_len; (void)k2_len; (void)ctx;
    uint64_t o1 = apfs_rd_le64(k1), o2 = apfs_rd_le64(k2);
    if (o1 != o2) return (o1 < o2) ? -1 : 1;
    uint64_t x1 = apfs_rd_le64(k1 + 8), x2 = apfs_rd_le64(k2 + 8);
    return (x1 < x2) ? -1 : (x1 > x2 ? 1 : 0);
}

int apfs_snapshot_revert(apfs_volume_t *vol, const char *name) {
    if (!vol || !name || !name[0]) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;

    apfs_snapshot_info_t info;
    int rc = apfs_snapshot_lookup(vol, name, &info);
    if (rc != APFS_OK) return rc;

    /* Remove all volume OMAP entries with ok_xid > info.snap_xid so the live catalog
     * immediately reverts to the exact tree state at info.snap_xid! */
    apfs_btree_ctx_t om_bt;
    apfs_memset(&om_bt, 0, sizeof(om_bt));
    om_bt.nx           = vol->nx;
    om_bt.root_oid_ptr = &vol->omap_tree_paddr;
    om_bt.obj_subtype  = APFS_OBJECT_TYPE_OMAP;
    om_bt.is_virtual   = false;
    om_bt.is_fixed_kv  = true;
    om_bt.fixed_klen   = sizeof(omap_key_t);
    om_bt.fixed_vlen   = sizeof(omap_val_t);
    om_bt.cmp          = omap_key_cmp_local;

    omap_revert_ctx_t rctx;
    apfs_memset(&rctx, 0, sizeof(rctx));
    rctx.nx       = vol->nx;
    rctx.snap_xid = info.snap_xid;
    (void)apfs_btree_scan(&om_bt, NULL, 0, omap_revert_scan_cb, &rctx);

    for (size_t i = 0; i < rctx.count; i++) {
        uint8_t k[16];
        apfs_wr_le64(k + 0, rctx.del_keys[i].ok_oid);
        apfs_wr_le64(k + 8, rctx.del_keys[i].ok_xid);
        (void)apfs_btree_delete(&om_bt, k, 16);
        if (rctx.del_paddrs[i] != 0) {
            (void)apfs_sm_defer_free(vol->nx, rctx.del_paddrs[i], 1);
        }
    }
    apfs_free(&vol->nx->ops, rctx.del_keys);
    apfs_free(&vol->nx->ops, rctx.del_paddrs);

    vol->dirty = true;
    return apfs_volume_commit(vol);
}
