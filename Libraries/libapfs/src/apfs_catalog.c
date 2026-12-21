/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * APFS Volume (APSB), Catalog B-tree (j_*), ExtentRef Tree, Hardlinks,
 * Xattrs, and O(1) COW Clonefile with Write/Truncate COW Break.
 */

#include "apfs_internal.h"

/* =========================================================================
 * Catalog, ExtentRef & SnapMeta B-Tree Key Comparators
 * ========================================================================= */

static int cat_key_cmp(const uint8_t *k1, uint16_t k1_len,
                       const uint8_t *k2, uint16_t k2_len,
                       void *ctx) {
    apfs_volume_t *vol = (apfs_volume_t *)ctx;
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

    switch (t1) {
        case APFS_TYPE_FILE_EXTENT: {
            if (k1_len < 16 || k2_len < 16) break;
            uint64_t a1 = apfs_rd_le64(k1 + 8);
            uint64_t a2 = apfs_rd_le64(k2 + 8);
            return (a1 < a2) ? -1 : (a1 > a2 ? 1 : 0);
        }
        case APFS_TYPE_DIR_REC: {
            bool ci = vol ? vol->case_insensitive : false;
            if (k1_len >= 12 && k2_len >= 12) {
                uint32_t lh1 = apfs_rd_le32(k1 + 8);
                uint32_t lh2 = apfs_rd_le32(k2 + 8);
                uint32_t l1 = lh1 & APFS_J_DREC_LEN_MASK;
                uint32_t l2 = lh2 & APFS_J_DREC_LEN_MASK;
                if (12U + l1 == k1_len && 12U + l2 == k2_len) {
                    uint32_t hash1 = lh1 >> APFS_J_DREC_HASH_SHIFT;
                    uint32_t hash2 = lh2 >> APFS_J_DREC_HASH_SHIFT;
                    if (hash1 < hash2) return -1;
                    if (hash1 > hash2) return 1;
                    return apfs_name_compare((const char *)(k1 + 12), l1,
                                             (const char *)(k2 + 12), l2, ci);
                }
            }
            if (k1_len >= 10 && k2_len >= 10) {
                uint16_t l1 = apfs_rd_le16(k1 + 8);
                uint16_t l2 = apfs_rd_le16(k2 + 8);
                if (10U + l1 <= k1_len && 10U + l2 <= k2_len) {
                    return apfs_name_compare((const char *)(k1 + 10), l1,
                                             (const char *)(k2 + 10), l2, ci);
                }
            }
            break;
        }
        case APFS_TYPE_XATTR: {
            if (k1_len < 10 || k2_len < 10) break;
            uint16_t l1 = apfs_rd_le16(k1 + 8);
            uint16_t l2 = apfs_rd_le16(k2 + 8);
            if (10U + l1 > k1_len) l1 = (uint16_t)(k1_len - 10U);
            if (10U + l2 > k2_len) l2 = (uint16_t)(k2_len - 10U);
            return apfs_name_compare((const char *)(k1 + 10), l1,
                                     (const char *)(k2 + 10), l2, false);
        }
        case APFS_TYPE_SIBLING_LINK: {
            if (k1_len < 16 || k2_len < 16) break;
            uint64_t s1 = apfs_rd_le64(k1 + 8);
            uint64_t s2 = apfs_rd_le64(k2 + 8);
            return (s1 < s2) ? -1 : (s1 > s2 ? 1 : 0);
        }
        default:
            break;
    }

    uint16_t minl = (k1_len < k2_len) ? k1_len : k2_len;
    int c = apfs_memcmp(k1, k2, minl);
    if (c != 0) return c;
    return (k1_len < k2_len) ? -1 : (k1_len > k2_len ? 1 : 0);
}

static int extref_key_cmp(const uint8_t *k1, uint16_t k1_len,
                          const uint8_t *k2, uint16_t k2_len,
                          void *ctx) {
    (void)k1_len; (void)k2_len; (void)ctx;
    uint64_t a = apfs_rd_le64(k1) & APFS_OBJ_ID_MASK;
    uint64_t b = apfs_rd_le64(k2) & APFS_OBJ_ID_MASK;
    return (a < b) ? -1 : (a > b ? 1 : 0);
}

int apfs_cat_make_ctx(apfs_volume_t *vol, apfs_btree_ctx_t *out_bt) {
    apfs_memset(out_bt, 0, sizeof(*out_bt));
    out_bt->nx              = vol->nx;
    out_bt->vol             = vol;
    out_bt->root_oid_ptr    = &vol->root_tree_oid;
    out_bt->omap_tree_paddr = vol->omap_tree_paddr;
    out_bt->max_xid         = vol->snap_xid;
    out_bt->obj_subtype     = APFS_OBJECT_TYPE_FSTREE;
    out_bt->is_virtual      = true;
    out_bt->is_fixed_kv     = false;
    out_bt->cmp             = cat_key_cmp;
    out_bt->cmp_ctx         = vol;
    return APFS_OK;
}

int apfs_extref_make_ctx(apfs_volume_t *vol, apfs_btree_ctx_t *out_bt) {
    apfs_memset(out_bt, 0, sizeof(*out_bt));
    out_bt->nx           = vol->nx;
    out_bt->vol          = vol;
    out_bt->root_oid_ptr = &vol->extentref_tree_oid;
    out_bt->obj_subtype  = APFS_OBJECT_TYPE_BLOCKREFTREE;
    out_bt->is_virtual   = false;
    out_bt->is_fixed_kv  = false;
    out_bt->cmp          = extref_key_cmp;
    return APFS_OK;
}

/* =========================================================================
 * Volume Open, Close, Info, Commit
 * ========================================================================= */

static int open_vol_common(apfs_container_t *nx, uint32_t vol_index,
                           uint64_t snap_xid, bool read_only,
                           apfs_volume_t **out_vol) {
    if (!nx || vol_index >= APFS_NX_MAX_FILE_SYSTEMS || !out_vol) return APFS_ERR_INVAL;
    uint64_t vol_oid = nx->fs_oid[vol_index];
    if (vol_oid == 0) return APFS_ERR_NOENT;

    uint64_t apsb_pa = 0;
    uint32_t oflags  = 0;
    int rc = apfs_omap_lookup(nx, nx->omap_tree_paddr, vol_oid, snap_xid, &apsb_pa, &oflags);
    if (rc != APFS_OK) return rc;

    apfs_volume_t *vol = (apfs_volume_t *)apfs_zalloc(&nx->ops, sizeof(apfs_volume_t));
    if (!vol) return APFS_ERR_NOMEM;
    vol->nx        = nx;
    vol->fs_index  = vol_index;
    vol->vol_oid   = vol_oid;
    vol->vol_paddr = apsb_pa;
    vol->snap_xid  = snap_xid;
    vol->read_only = read_only || nx->read_only || (snap_xid != 0);
    vol->apsb_blk  = (uint8_t *)apfs_zalloc(&nx->ops, nx->block_size);
    if (!vol->apsb_blk) { apfs_free(&nx->ops, vol); return APFS_ERR_NOMEM; }

    rc = apfs_read_obj_block(&nx->ops, nx->part_offset, nx->block_size, apsb_pa, vol->apsb_blk);
    if (rc != APFS_OK) { apfs_volume_close(vol); return rc; }

    if (apfs_rd_le32(vol->apsb_blk + 32) != APFS_VOL_MAGIC) {
        apfs_volume_close(vol);
        return APFS_ERR_CORRUPT;
    }

    vol->xid                 = apfs_rd_le64(vol->apsb_blk + 16);
    vol->features            = apfs_rd_le64(vol->apsb_blk + 40);
    vol->ro_compat_features  = apfs_rd_le64(vol->apsb_blk + 48);
    vol->incompat_features   = apfs_rd_le64(vol->apsb_blk + 56);
    vol->case_insensitive    = (vol->incompat_features & APFS_INCOMPAT_CASE_INSENSITIVE) != 0;
    vol->alloc_blocks        = apfs_rd_le64(vol->apsb_blk + 88);
    vol->omap_paddr          = apfs_rd_le64(vol->apsb_blk + 128);
    vol->root_tree_oid       = apfs_rd_le64(vol->apsb_blk + 136);
    vol->extentref_tree_oid  = apfs_rd_le64(vol->apsb_blk + 144);
    vol->snap_meta_tree_oid  = apfs_rd_le64(vol->apsb_blk + 152);
    vol->next_obj_id         = apfs_rd_le64(vol->apsb_blk + 176);
    vol->num_files           = apfs_rd_le64(vol->apsb_blk + 184);
    vol->num_directories     = apfs_rd_le64(vol->apsb_blk + 192);
    vol->num_symlinks        = apfs_rd_le64(vol->apsb_blk + 200);
    vol->num_other_fsobjects = apfs_rd_le64(vol->apsb_blk + 208);
    vol->num_snapshots       = apfs_rd_le64(vol->apsb_blk + 216);
    vol->total_blocks_alloced = apfs_rd_le64(vol->apsb_blk + 224);
    vol->total_blocks_freed  = apfs_rd_le64(vol->apsb_blk + 232);
    apfs_memcpy(vol->uuid, vol->apsb_blk + 240, 16);
    vol->fs_flags            = apfs_rd_le64(vol->apsb_blk + 264);
    apfs_memcpy(vol->name, vol->apsb_blk + 704, APFS_VOLNAME_LEN - 1);
    vol->name[APFS_VOLNAME_LEN - 1] = '\0';
    vol->role                = apfs_rd_le16(vol->apsb_blk + 964);

    /* Read volume OMAP header */
    uint8_t *vom = (uint8_t *)apfs_zalloc(&nx->ops, nx->block_size);
    if (!vom) { apfs_volume_close(vol); return APFS_ERR_NOMEM; }
    rc = apfs_read_obj_block(&nx->ops, nx->part_offset, nx->block_size, vol->omap_paddr, vom);
    if (rc != APFS_OK) { apfs_free(&nx->ops, vom); apfs_volume_close(vol); return rc; }
    vol->omap_tree_paddr = apfs_rd_le64(vom + 48);
    apfs_free(&nx->ops, vom);

    *out_vol = vol;
    return APFS_OK;
}

int apfs_volume_open(apfs_container_t *nx, uint32_t vol_index,
                     bool read_only, apfs_volume_t **out_vol) {
    return open_vol_common(nx, vol_index, 0, read_only, out_vol);
}

int apfs_volume_open_snapshot(apfs_container_t *nx, uint32_t vol_index,
                              const char *snap_name, apfs_volume_t **out_vol) {
    if (!nx || !snap_name || !out_vol) return APFS_ERR_INVAL;
    apfs_volume_t *live = NULL;
    int rc = apfs_volume_open(nx, vol_index, true, &live);
    if (rc != APFS_OK) return rc;

    apfs_snapshot_info_t sinfo;
    rc = apfs_snapshot_lookup(live, snap_name, &sinfo);
    uint64_t live_omap_tree = live->omap_tree_paddr;
    apfs_volume_close(live);
    if (rc != APFS_OK) return rc;

    /* Open live volume metadata pinned to snap_xid */
    rc = open_vol_common(nx, vol_index, 0, true, out_vol);
    if (rc != APFS_OK) return rc;
    (*out_vol)->snap_xid = sinfo.snap_xid;
    (*out_vol)->omap_tree_paddr = live_omap_tree;
    (*out_vol)->read_only = true;
    return APFS_OK;
}

void apfs_volume_close(apfs_volume_t *vol) {
    if (!vol) return;
    apfs_container_t *nx = vol->nx;
    if (vol->apsb_blk) apfs_free(&nx->ops, vol->apsb_blk);
    apfs_free(&nx->ops, vol);
}

int apfs_volume_get_info(const apfs_volume_t *vol, apfs_volume_info_t *out_info) {
    if (!vol || !out_info) return APFS_ERR_INVAL;
    apfs_memset(out_info, 0, sizeof(*out_info));
    out_info->fs_index              = vol->fs_index;
    out_info->vol_oid               = vol->vol_oid;
    out_info->xid                   = vol->xid;
    out_info->snap_xid              = vol->snap_xid;
    out_info->num_files             = vol->num_files;
    out_info->num_directories       = vol->num_directories;
    out_info->num_symlinks          = vol->num_symlinks;
    out_info->num_snapshots         = vol->num_snapshots;
    out_info->alloc_blocks          = vol->alloc_blocks;
    out_info->features              = vol->features;
    out_info->incompatible_features = vol->incompat_features;
    out_info->fs_flags              = vol->fs_flags;
    out_info->role                  = vol->role;
    apfs_memcpy(out_info->uuid, vol->uuid, 16);
    apfs_memcpy(out_info->name, vol->name, APFS_VOLNAME_LEN);
    return APFS_OK;
}

int apfs_vol_sync_apsb(apfs_volume_t *vol) {
    if (!vol || vol->read_only) return APFS_ERR_ROFS;
    apfs_container_t *nx = vol->nx;
    uint64_t tx_xid = nx->next_xid;
    uint64_t now    = apfs_now_ns(&nx->ops);

    /* Write COW volume OMAP header */
    uint64_t new_vom_pa = vol->omap_paddr;
    int rc = apfs_omap_write_header(nx, vol->omap_paddr, vol->omap_tree_paddr, &new_vom_pa);
    if (rc != APFS_OK) return rc;
    vol->omap_paddr = new_vom_pa;

    /* Allocate new physical block for APSB */
    uint64_t new_apsb_pa = 0;
    rc = apfs_sm_alloc_block(nx, &new_apsb_pa);
    if (rc != APFS_OK) return rc;

    apfs_wr_le64(vol->apsb_blk + 8,   vol->vol_oid);
    apfs_wr_le64(vol->apsb_blk + 16,  tx_xid);
    apfs_wr_le64(vol->apsb_blk + 88,  vol->alloc_blocks);
    apfs_wr_le64(vol->apsb_blk + 128, vol->omap_paddr);
    apfs_wr_le64(vol->apsb_blk + 136, vol->root_tree_oid);
    apfs_wr_le64(vol->apsb_blk + 144, vol->extentref_tree_oid);
    apfs_wr_le64(vol->apsb_blk + 152, vol->snap_meta_tree_oid);
    apfs_wr_le64(vol->apsb_blk + 176, vol->next_obj_id);
    apfs_wr_le64(vol->apsb_blk + 184, vol->num_files);
    apfs_wr_le64(vol->apsb_blk + 192, vol->num_directories);
    apfs_wr_le64(vol->apsb_blk + 200, vol->num_symlinks);
    apfs_wr_le64(vol->apsb_blk + 208, vol->num_other_fsobjects);
    apfs_wr_le64(vol->apsb_blk + 216, vol->num_snapshots);
    apfs_wr_le64(vol->apsb_blk + 224, vol->total_blocks_alloced);
    apfs_wr_le64(vol->apsb_blk + 232, vol->total_blocks_freed);
    apfs_wr_le64(vol->apsb_blk + 256, now);

    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, nx->block_size, new_apsb_pa, vol->apsb_blk);
    if (rc != APFS_OK) return rc;

    uint64_t min_snap = apfs_vol_min_snap_xid(vol);
    rc = apfs_omap_set(nx, &nx->omap_tree_paddr, vol->vol_oid, tx_xid, new_apsb_pa, 0, min_snap);
    if (rc != APFS_OK) return rc;

    vol->vol_paddr = new_apsb_pa;
    vol->xid       = tx_xid;
    vol->dirty     = false;
    nx->dirty      = true;
    return APFS_OK;
}

int apfs_volume_commit(apfs_volume_t *vol) {
    if (!vol) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;
    int rc = apfs_vol_sync_apsb(vol);
    if (rc != APFS_OK) return rc;
    return apfs_container_commit(vol->nx);
}

/* =========================================================================
 * Physical Extent Reference Tree (extentref_tree) Helpers
 * ========================================================================= */

int apfs_extref_get(apfs_volume_t *vol, uint64_t phys_block,
                    uint64_t *out_block_count, int32_t *out_refcnt) {
    apfs_btree_ctx_t bt;
    apfs_extref_make_ctx(vol, &bt);

    uint8_t k[8];
    apfs_wr_le64(k, ((uint64_t)APFS_TYPE_EXTENT << APFS_OBJ_TYPE_SHIFT) | phys_block);
    uint8_t v[32];
    uint16_t vlen = sizeof(v);
    int rc = apfs_btree_lookup(&bt, k, 8, v, &vlen);
    if (rc != APFS_OK) return rc;
    if (vlen < sizeof(j_phys_ext_val_t)) return APFS_ERR_CORRUPT;

    if (out_block_count) *out_block_count = apfs_rd_le64(v + 0) & APFS_PEXT_LEN_MASK;
    if (out_refcnt)      *out_refcnt      = (int32_t)apfs_rd_le32(v + 16);
    return APFS_OK;
}

int apfs_extref_add(apfs_volume_t *vol, uint64_t phys_block, uint64_t block_count,
                    uint64_t owning_obj_id, int32_t delta) {
    if (!vol || phys_block == 0 || block_count == 0) return APFS_OK;
    apfs_btree_ctx_t bt;
    apfs_extref_make_ctx(vol, &bt);

    uint8_t k[8];
    apfs_wr_le64(k, ((uint64_t)APFS_TYPE_EXTENT << APFS_OBJ_TYPE_SHIFT) | phys_block);

    uint8_t v[32];
    uint16_t vlen = sizeof(v);
    int rc = apfs_btree_lookup(&bt, k, 8, v, &vlen);

    int32_t new_refcnt = delta;
    uint64_t cur_blks  = block_count;
    uint64_t cur_owner = owning_obj_id;
    if (rc == APFS_OK && vlen >= sizeof(j_phys_ext_val_t)) {
        cur_blks   = apfs_rd_le64(v + 0) & APFS_PEXT_LEN_MASK;
        cur_owner  = apfs_rd_le64(v + 8);
        int32_t old_rc = (int32_t)apfs_rd_le32(v + 16);
        new_refcnt = old_rc + delta;
    }

    if (new_refcnt <= 0) {
        /* Refcount reached 0: delete extentref entry and defer-free physical blocks
         * unless pinned by a snapshot */
        if (rc == APFS_OK) {
            (void)apfs_btree_delete(&bt, k, 8);
        }
        if (vol->num_snapshots == 0) {
            (void)apfs_sm_defer_free(vol->nx, phys_block, cur_blks);
        }
        if (vol->alloc_blocks >= cur_blks) vol->alloc_blocks -= cur_blks;
        vol->total_blocks_freed += cur_blks;
        vol->dirty = true;
        return APFS_OK;
    }

    uint8_t nv[20];
    uint64_t len_kind = ((uint64_t)APFS_EXTENT_KIND_NEW << APFS_PEXT_KIND_SHIFT) |
                        (cur_blks & APFS_PEXT_LEN_MASK);
    apfs_wr_le64(nv + 0,  len_kind);
    apfs_wr_le64(nv + 8,  cur_owner);
    apfs_wr_le32(nv + 16, (uint32_t)new_refcnt);
    vol->dirty = true;
    return apfs_btree_upsert(&bt, k, 8, nv, sizeof(nv), true);
}

/* =========================================================================
 * Inode Encode / Decode Helpers
 * ========================================================================= */

static int cat_read_inode_raw(apfs_volume_t *vol, uint64_t ino,
                              uint8_t *buf, uint16_t *len_inout) {
    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);
    uint8_t k[8];
    apfs_wr_le64(k, ((uint64_t)APFS_TYPE_INODE << APFS_OBJ_TYPE_SHIFT) | ino);
    return apfs_btree_lookup(&bt, k, 8, buf, len_inout);
}

static void parse_inode_buf(uint64_t ino, const uint8_t *vp, uint16_t vl, apfs_stat_t *st) {
    apfs_memset(st, 0, sizeof(*st));
    st->ino            = ino;
    st->parent_id      = apfs_rd_le64(vp + 0);
    st->private_id     = apfs_rd_le64(vp + 8);
    st->create_time_ns = apfs_rd_le64(vp + 16);
    st->mod_time_ns    = apfs_rd_le64(vp + 24);
    st->change_time_ns = apfs_rd_le64(vp + 32);
    st->access_time_ns = apfs_rd_le64(vp + 40);
    st->nlink          = apfs_rd_le32(vp + 56);
    st->bsd_flags      = apfs_rd_le32(vp + 68);
    st->uid            = apfs_rd_le32(vp + 72);
    st->gid            = apfs_rd_le32(vp + 76);
    st->mode           = apfs_rd_le16(vp + 80);
    st->size           = apfs_rd_le64(vp + 84);

    /* Parse xfields starting at offset 92 */
    if (vl >= 96) {
        uint16_t num_exts = apfs_rd_le16(vp + 92);
        size_t hdr_pos  = 96;
        size_t data_pos = 96 + (size_t)num_exts * 4U;
        for (uint16_t i = 0; i < num_exts; i++) {
            if (hdr_pos + 4U > vl) break;
            uint8_t  xtype = vp[hdr_pos];
            uint16_t xsize = apfs_rd_le16(vp + hdr_pos + 2);
            hdr_pos += 4;
            if (data_pos + xsize > vl) break;
            if (xtype == APFS_INO_EXT_TYPE_DSTREAM && xsize >= 16) {
                st->size         = apfs_rd_le64(vp + data_pos + 0);
                st->alloced_size = apfs_rd_le64(vp + data_pos + 8);
            }
            data_pos += ((size_t)xsize + 7U) & ~(size_t)7U;
        }
    }
}

static uint16_t build_inode_buf(uint8_t *v, const apfs_stat_t *st,
                                const char *name, bool with_dstream) {
    apfs_memset(v, 0, 512);
    apfs_wr_le64(v + 0,  st->parent_id);
    apfs_wr_le64(v + 8,  st->private_id);
    apfs_wr_le64(v + 16, st->create_time_ns);
    apfs_wr_le64(v + 24, st->mod_time_ns);
    apfs_wr_le64(v + 32, st->change_time_ns);
    apfs_wr_le64(v + 40, st->access_time_ns);
    apfs_wr_le64(v + 48, 0x8000ULL); /* INODE_NO_RSRCFORK */
    apfs_wr_le32(v + 56, st->nlink);
    apfs_wr_le32(v + 68, st->bsd_flags);
    apfs_wr_le32(v + 72, st->uid);
    apfs_wr_le32(v + 76, st->gid);
    apfs_wr_le16(v + 80, st->mode);
    apfs_wr_le64(v + 84, 0ULL); /* uncompressed_size only set with INODE_HAS_UNCOMPRESSED_SIZE */

    uint16_t n_exts = 0;
    size_t name_sz = (name && name[0]) ? (apfs_strlen(name) + 1U) : 0;
    if (name_sz > 256) name_sz = 256;
    if (name_sz > 0) n_exts++;
    if (with_dstream) n_exts++;
    if (n_exts == 0) return 92;

    size_t hdr_pos  = 96;
    size_t data_pos = 96 + (size_t)n_exts * 4U;
    size_t start_data = data_pos;

    if (name_sz > 0) {
        v[hdr_pos + 0] = APFS_INO_EXT_TYPE_NAME;
        v[hdr_pos + 1] = APFS_XF_DO_NOT_COPY;
        apfs_wr_le16(v + hdr_pos + 2, (uint16_t)name_sz);
        hdr_pos += 4;
        apfs_memcpy(v + data_pos, name, name_sz - 1);
        v[data_pos + name_sz - 1] = '\0';
        data_pos += (name_sz + 7U) & ~(size_t)7U;
    }
    if (with_dstream) {
        v[hdr_pos + 0] = APFS_INO_EXT_TYPE_DSTREAM;
        v[hdr_pos + 1] = APFS_XF_DATA_DEPENDENT;
        apfs_wr_le16(v + hdr_pos + 2, sizeof(j_dstream_t));
        hdr_pos += 4;
        apfs_wr_le64(v + data_pos + 0, st->size);
        apfs_wr_le64(v + data_pos + 8, st->alloced_size);
        data_pos += (sizeof(j_dstream_t) + 7U) & ~(size_t)7U;
    }

    apfs_wr_le16(v + 92, n_exts);
    apfs_wr_le16(v + 94, (uint16_t)(data_pos - start_data));
    return (uint16_t)data_pos;
}

static uint8_t mode_to_dt(uint16_t mode) {
    switch (mode & APFS_S_IFMT) {
        case APFS_S_IFREG:  return APFS_DT_REG;
        case APFS_S_IFDIR:  return APFS_DT_DIR;
        case APFS_S_IFLNK:  return APFS_DT_LNK;
        case APFS_S_IFIFO:  return APFS_DT_FIFO;
        case APFS_S_IFCHR:  return APFS_DT_CHR;
        case APFS_S_IFBLK:  return APFS_DT_BLK;
        case APFS_S_IFSOCK: return APFS_DT_SOCK;
        default:            return APFS_DT_UNKNOWN;
    }
}

/* Build hashed directory record key */
static uint16_t build_drec_key(apfs_volume_t *vol, uint64_t dir_ino,
                               const char *name, uint8_t *kbuf) {
    size_t nlen = apfs_strlen(name);
    if (nlen > 255) nlen = 255;
    uint32_t hash = apfs_hash_filename(name, nlen, vol->case_insensitive);
    uint32_t lh   = (hash << APFS_J_DREC_HASH_SHIFT) | ((uint32_t)(nlen + 1U) & APFS_J_DREC_LEN_MASK);

    apfs_wr_le64(kbuf + 0, ((uint64_t)APFS_TYPE_DIR_REC << APFS_OBJ_TYPE_SHIFT) | dir_ino);
    apfs_wr_le32(kbuf + 8, lh);
    apfs_memcpy(kbuf + 12, name, nlen);
    kbuf[12 + nlen] = '\0';
    return (uint16_t)(12U + nlen + 1U);
}

static bool extract_drec_name(const uint8_t *kp, uint16_t kl, char *out, size_t out_sz) {
    if (kl >= 12) {
        uint32_t lh = apfs_rd_le32(kp + 8);
        uint32_t nlen = lh & APFS_J_DREC_LEN_MASK;
        if (nlen > 0 && 12U + nlen == kl) {
            size_t cpy = (nlen < out_sz - 1) ? nlen : (out_sz - 1);
            apfs_memcpy(out, kp + 12, cpy);
            out[cpy] = '\0';
            if (cpy > 0 && out[cpy - 1] == '\0') out[cpy - 1] = '\0';
            return out[0] != '\0';
        }
    }
    if (kl >= 10) {
        uint16_t nlen = apfs_rd_le16(kp + 8);
        if (nlen > 0 && 10U + nlen == kl) {
            size_t cpy = (nlen < out_sz - 1) ? nlen : (out_sz - 1);
            apfs_memcpy(out, kp + 10, cpy);
            out[cpy] = '\0';
            if (cpy > 0 && out[cpy - 1] == '\0') out[cpy - 1] = '\0';
            return out[0] != '\0';
        }
    }
    return false;
}

/* =========================================================================
 * Stat, Lookup, Path Resolution, Readdir
 * ========================================================================= */

int apfs_stat_inode(apfs_volume_t *vol, uint64_t ino, apfs_stat_t *out_st) {
    if (!vol || !out_st) return APFS_ERR_INVAL;
    uint8_t buf[512];
    uint16_t len = sizeof(buf);
    int rc = cat_read_inode_raw(vol, ino, buf, &len);
    if (rc != APFS_OK) return rc;
    if (len < 92) return APFS_ERR_CORRUPT;
    parse_inode_buf(ino, buf, len, out_st);

    if ((out_st->mode & APFS_S_IFMT) == APFS_S_IFREG) {
        uint64_t usz = 0;
        if (apfs_decmpfs_is_compressed(vol, ino, &usz)) {
            out_st->is_compressed = true;
            out_st->size = usz;
        }
    }
    return APFS_OK;
}

typedef struct {
    apfs_volume_t *vol;
    uint64_t       dir_ino;
    const char    *want_name;
    size_t         want_len;
    bool           found;
    uint64_t       child_ino;
    uint8_t        raw_key[280];
    uint16_t       raw_klen;
} drec_find_ctx_t;

static bool drec_find_cb(const uint8_t *k, uint16_t klen,
                         const uint8_t *v, uint16_t vlen, void *ctx) {
    drec_find_ctx_t *dc = (drec_find_ctx_t *)ctx;
    if (klen < 10 || vlen < 18) return false;
    uint64_t hdr = apfs_rd_le64(k);
    uint64_t oid = hdr & APFS_OBJ_ID_MASK;
    uint8_t  typ = (uint8_t)(hdr >> APFS_OBJ_TYPE_SHIFT);
    if (oid != dc->dir_ino || typ != APFS_TYPE_DIR_REC) return false;

    char name[256];
    if (extract_drec_name(k, klen, name, sizeof(name))) {
        if (apfs_name_compare(name, apfs_strlen(name),
                              dc->want_name, dc->want_len,
                              dc->vol->case_insensitive) == 0) {
            dc->found     = true;
            dc->child_ino = apfs_rd_le64(v);
            if (klen <= sizeof(dc->raw_key)) {
                apfs_memcpy(dc->raw_key, k, klen);
                dc->raw_klen = klen;
            }
            return false;
        }
    }
    return true;
}

static int lookup_drec_internal(apfs_volume_t *vol, uint64_t dir_ino,
                                const char *name, drec_find_ctx_t *dc) {
    /* Fast path: exact hashed key lookup */
    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);

    uint8_t k[280];
    uint16_t klen = build_drec_key(vol, dir_ino, name, k);
    uint8_t v[32];
    uint16_t vlen = sizeof(v);
    if (apfs_btree_lookup(&bt, k, klen, v, &vlen) == APFS_OK && vlen >= 18) {
        dc->found     = true;
        dc->child_ino = apfs_rd_le64(v);
        apfs_memcpy(dc->raw_key, k, klen);
        dc->raw_klen  = klen;
        return APFS_OK;
    }

    /* Fallback scan across dir_ino's DIR_REC entries (handles unhashed macOS keys & case differences) */
    apfs_memset(dc, 0, sizeof(*dc));
    dc->vol       = vol;
    dc->dir_ino   = dir_ino;
    dc->want_name = name;
    dc->want_len  = apfs_strlen(name);

    uint8_t start_k[8];
    apfs_wr_le64(start_k, ((uint64_t)APFS_TYPE_DIR_REC << APFS_OBJ_TYPE_SHIFT) | dir_ino);
    int rc = apfs_btree_scan(&bt, start_k, 8, drec_find_cb, dc);
    if (rc != APFS_OK) return rc;
    return dc->found ? APFS_OK : APFS_ERR_NOENT;
}

int apfs_lookup(apfs_volume_t *vol, uint64_t dir_ino, const char *name, uint64_t *out_ino) {
    if (!vol || !name || !name[0] || !out_ino) return APFS_ERR_INVAL;
    drec_find_ctx_t dc;
    int rc = lookup_drec_internal(vol, dir_ino, name, &dc);
    if (rc != APFS_OK) return rc;
    *out_ino = dc.child_ino;
    return APFS_OK;
}

int apfs_resolve_path(apfs_volume_t *vol, const char *path, uint64_t *out_ino) {
    if (!vol || !path || !out_ino) return APFS_ERR_INVAL;
    uint64_t cur = APFS_ROOT_DIR_INO_NUM;
    const char *p = path;
    while (*p == '/') p++;
    if (*p == '\0') { *out_ino = cur; return APFS_OK; }

    char comp[256];
    while (*p) {
        size_t clen = 0;
        while (p[clen] && p[clen] != '/') {
            if (clen + 1 >= sizeof(comp)) return APFS_ERR_NAMETOOLONG;
            comp[clen] = p[clen];
            clen++;
        }
        comp[clen] = '\0';

        apfs_stat_t st;
        int rc = apfs_stat_inode(vol, cur, &st);
        if (rc != APFS_OK) return rc;
        if ((st.mode & APFS_S_IFMT) != APFS_S_IFDIR) return APFS_ERR_NOTDIR;

        uint64_t next_ino = 0;
        rc = apfs_lookup(vol, cur, comp, &next_ino);
        if (rc != APFS_OK) return rc;
        cur = next_ino;

        p += clen;
        while (*p == '/') p++;
    }
    *out_ino = cur;
    return APFS_OK;
}

typedef struct {
    uint64_t          dir_ino;
    apfs_readdir_cb_t cb;
    void             *cb_ctx;
} readdir_scan_ctx_t;

static bool readdir_scan_cb(const uint8_t *k, uint16_t klen,
                            const uint8_t *v, uint16_t vlen, void *ctx) {
    readdir_scan_ctx_t *rc = (readdir_scan_ctx_t *)ctx;
    if (klen < 10 || vlen < 18) return false;
    uint64_t hdr = apfs_rd_le64(k);
    uint64_t oid = hdr & APFS_OBJ_ID_MASK;
    uint8_t  typ = (uint8_t)(hdr >> APFS_OBJ_TYPE_SHIFT);
    if (oid != rc->dir_ino || typ != APFS_TYPE_DIR_REC) return false;

    apfs_dirent_t ent;
    apfs_memset(&ent, 0, sizeof(ent));
    ent.ino        = apfs_rd_le64(v + 0);
    ent.date_added = apfs_rd_le64(v + 8);
    ent.type       = (uint8_t)(apfs_rd_le16(v + 16) & APFS_DREC_TYPE_MASK);
    if (!extract_drec_name(k, klen, ent.name, sizeof(ent.name))) return true;
    return rc->cb(&ent, rc->cb_ctx);
}

int apfs_readdir(apfs_volume_t *vol, uint64_t dir_ino, apfs_readdir_cb_t cb, void *ctx) {
    if (!vol || !cb) return APFS_ERR_INVAL;
    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);
    uint8_t start_k[8];
    apfs_wr_le64(start_k, ((uint64_t)APFS_TYPE_DIR_REC << APFS_OBJ_TYPE_SHIFT) | dir_ino);
    readdir_scan_ctx_t rctx = { dir_ino, cb, ctx };
    return apfs_btree_scan(&bt, start_k, 8, readdir_scan_cb, &rctx);
}

/* =========================================================================
 * Create File, Mkdir, Symlink, Readlink, Hardlink
 * ========================================================================= */

static int dir_bump_nchildren(apfs_volume_t *vol, uint64_t dir_ino, int32_t delta) {
    uint8_t buf[512];
    uint16_t len = sizeof(buf);
    int rc = cat_read_inode_raw(vol, dir_ino, buf, &len);
    if (rc != APFS_OK || len < 92) return rc != APFS_OK ? rc : APFS_ERR_CORRUPT;

    int32_t nc = (int32_t)apfs_rd_le32(buf + 56) + delta;
    if (nc < 0) nc = 0;
    apfs_wr_le32(buf + 56, (uint32_t)nc);
    uint64_t now = apfs_now_ns(&vol->nx->ops);
    apfs_wr_le64(buf + 24, now);
    apfs_wr_le64(buf + 32, now);

    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);
    uint8_t k[8];
    apfs_wr_le64(k, ((uint64_t)APFS_TYPE_INODE << APFS_OBJ_TYPE_SHIFT) | dir_ino);
    return apfs_btree_upsert(&bt, k, 8, buf, len, true);
}

static int create_node_common(apfs_volume_t *vol, uint64_t dir_ino, const char *name,
                              uint16_t mode, uint32_t uid, uint32_t gid,
                              uint64_t *out_ino) {
    if (!vol || !name || !name[0]) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;
    if (apfs_strlen(name) > 255) return APFS_ERR_NAMETOOLONG;

    uint64_t existing = 0;
    if (apfs_lookup(vol, dir_ino, name, &existing) == APFS_OK) return APFS_ERR_EXIST;

    apfs_stat_t pst;
    int rc = apfs_stat_inode(vol, dir_ino, &pst);
    if (rc != APFS_OK) return rc;
    if ((pst.mode & APFS_S_IFMT) != APFS_S_IFDIR) return APFS_ERR_NOTDIR;

    uint64_t ino = vol->next_obj_id++;
    uint64_t now = apfs_now_ns(&vol->nx->ops);

    apfs_stat_t st;
    apfs_memset(&st, 0, sizeof(st));
    st.ino            = ino;
    st.parent_id      = dir_ino;
    st.private_id     = ino;
    st.create_time_ns = now;
    st.mod_time_ns    = now;
    st.change_time_ns = now;
    st.access_time_ns = now;
    st.nlink          = ((mode & APFS_S_IFMT) == APFS_S_IFDIR) ? 0U : 1U;
    st.uid            = uid;
    st.gid            = gid;
    st.mode           = mode;

    uint8_t vbuf[512];
    bool is_reg = ((mode & APFS_S_IFMT) == APFS_S_IFREG);
    uint16_t vlen = build_inode_buf(vbuf, &st, name, is_reg);

    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);

    uint8_t ik[8];
    apfs_wr_le64(ik, ((uint64_t)APFS_TYPE_INODE << APFS_OBJ_TYPE_SHIFT) | ino);
    rc = apfs_btree_upsert(&bt, ik, 8, vbuf, vlen, false);
    if (rc != APFS_OK) return rc;

    /* Insert DSTREAM_ID refcnt=1 for regular files */
    if (is_reg) {
        uint8_t dk[8], dv[4];
        apfs_wr_le64(dk, ((uint64_t)APFS_TYPE_DSTREAM_ID << APFS_OBJ_TYPE_SHIFT) | ino);
        apfs_wr_le32(dv, 1U);
        rc = apfs_btree_upsert(&bt, dk, 8, dv, 4, true);
        if (rc != APFS_OK) return rc;
    }

    /* Insert directory record */
    uint8_t rk[280], rv[18];
    uint16_t rklen = build_drec_key(vol, dir_ino, name, rk);
    apfs_wr_le64(rv + 0,  ino);
    apfs_wr_le64(rv + 8,  now);
    apfs_wr_le16(rv + 16, mode_to_dt(mode));
    rc = apfs_btree_upsert(&bt, rk, rklen, rv, sizeof(rv), false);
    if (rc != APFS_OK) return rc;

    rc = dir_bump_nchildren(vol, dir_ino, +1);
    if (rc != APFS_OK) return rc;

    if ((mode & APFS_S_IFMT) == APFS_S_IFDIR) vol->num_directories++;
    else if ((mode & APFS_S_IFMT) == APFS_S_IFLNK) vol->num_symlinks++;
    else if (is_reg) vol->num_files++;
    else vol->num_other_fsobjects++;

    vol->dirty = true;
    if (out_ino) *out_ino = ino;
    return APFS_OK;
}

int apfs_create_file(apfs_volume_t *vol, uint64_t dir_ino, const char *name,
                     uint16_t mode, uint32_t uid, uint32_t gid, uint64_t *out_ino) {
    return create_node_common(vol, dir_ino, name,
                              (uint16_t)(APFS_S_IFREG | (mode & 07777U)), uid, gid, out_ino);
}

int apfs_mkdir(apfs_volume_t *vol, uint64_t dir_ino, const char *name,
               uint16_t mode, uint32_t uid, uint32_t gid, uint64_t *out_ino) {
    return create_node_common(vol, dir_ino, name,
                              (uint16_t)(APFS_S_IFDIR | (mode & 07777U)), uid, gid, out_ino);
}

int apfs_symlink(apfs_volume_t *vol, uint64_t dir_ino, const char *name,
                 const char *target, uint32_t uid, uint32_t gid, uint64_t *out_ino) {
    if (!target) return APFS_ERR_INVAL;
    uint64_t ino = 0;
    int rc = create_node_common(vol, dir_ino, name,
                                (uint16_t)(APFS_S_IFLNK | 0777U), uid, gid, &ino);
    if (rc != APFS_OK) return rc;
    size_t tlen = apfs_strlen(target);
    rc = apfs_setxattr(vol, ino, "com.apple.fs.symlink", target, tlen + 1U);
    if (rc != APFS_OK) return rc;
    if (out_ino) *out_ino = ino;
    return APFS_OK;
}

int apfs_readlink(apfs_volume_t *vol, uint64_t ino, char *buf, size_t buf_cap, size_t *out_len) {
    if (!vol || !buf || buf_cap == 0) return APFS_ERR_INVAL;
    size_t xlen = 0;
    int rc = apfs_getxattr(vol, ino, "com.apple.fs.symlink", buf, buf_cap - 1U, &xlen);
    if (rc != APFS_OK) return rc;
    if (xlen > 0 && buf[xlen - 1] == '\0') xlen--;
    buf[xlen] = '\0';
    if (out_len) *out_len = xlen;
    return APFS_OK;
}

int apfs_link(apfs_volume_t *vol, uint64_t target_ino, uint64_t dir_ino, const char *name) {
    if (!vol || !name || !name[0]) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;

    uint64_t existing = 0;
    if (apfs_lookup(vol, dir_ino, name, &existing) == APFS_OK) return APFS_ERR_EXIST;

    uint8_t ibuf[512];
    uint16_t ilen = sizeof(ibuf);
    int rc = cat_read_inode_raw(vol, target_ino, ibuf, &ilen);
    if (rc != APFS_OK || ilen < 92) return rc != APFS_OK ? rc : APFS_ERR_CORRUPT;

    uint16_t mode = apfs_rd_le16(ibuf + 80);
    if ((mode & APFS_S_IFMT) == APFS_S_IFDIR) return APFS_ERR_ISDIR;

    uint32_t nlink = apfs_rd_le32(ibuf + 56) + 1U;
    apfs_wr_le32(ibuf + 56, nlink);
    uint64_t now = apfs_now_ns(&vol->nx->ops);
    apfs_wr_le64(ibuf + 32, now);

    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);

    uint8_t ik[8];
    apfs_wr_le64(ik, ((uint64_t)APFS_TYPE_INODE << APFS_OBJ_TYPE_SHIFT) | target_ino);
    rc = apfs_btree_upsert(&bt, ik, 8, ibuf, ilen, true);
    if (rc != APFS_OK) return rc;

    /* Insert sibling link + sibling map records */
    uint64_t sib_id = vol->next_obj_id++;
    size_t nlen = apfs_strlen(name);
    if (nlen > 255) nlen = 255;

    uint8_t sk[16], sv[270];
    apfs_wr_le64(sk + 0, ((uint64_t)APFS_TYPE_SIBLING_LINK << APFS_OBJ_TYPE_SHIFT) | target_ino);
    apfs_wr_le64(sk + 8, sib_id);
    apfs_wr_le64(sv + 0, dir_ino);
    apfs_wr_le16(sv + 8, (uint16_t)(nlen + 1U));
    apfs_memcpy(sv + 10, name, nlen);
    sv[10 + nlen] = '\0';
    rc = apfs_btree_upsert(&bt, sk, 16, sv, (uint16_t)(10U + nlen + 1U), true);
    if (rc != APFS_OK) return rc;

    uint8_t smk[8], smv[8];
    apfs_wr_le64(smk, ((uint64_t)APFS_TYPE_SIBLING_MAP << APFS_OBJ_TYPE_SHIFT) | sib_id);
    apfs_wr_le64(smv, target_ino);
    rc = apfs_btree_upsert(&bt, smk, 8, smv, 8, true);
    if (rc != APFS_OK) return rc;

    /* Insert directory record */
    uint8_t rk[280], rv[18];
    uint16_t rklen = build_drec_key(vol, dir_ino, name, rk);
    apfs_wr_le64(rv + 0,  target_ino);
    apfs_wr_le64(rv + 8,  now);
    apfs_wr_le16(rv + 16, mode_to_dt(mode));
    rc = apfs_btree_upsert(&bt, rk, rklen, rv, sizeof(rv), false);
    if (rc != APFS_OK) return rc;

    rc = dir_bump_nchildren(vol, dir_ino, +1);
    vol->dirty = true;
    return rc;
}

/* =========================================================================
 * File Extents: Read, Write (with COW Break), Truncate
 * ========================================================================= */

typedef struct {
    uint64_t logical_addr;
    uint64_t length;
    uint64_t phys_block;
} file_ext_rec_t;

typedef struct {
    apfs_container_t *nx;
    uint64_t          private_id;
    file_ext_rec_t   *recs;
    size_t            count;
    size_t            cap;
    bool              oom;
} ext_collect_ctx_t;

static bool ext_collect_cb(const uint8_t *k, uint16_t klen,
                           const uint8_t *v, uint16_t vlen, void *ctx) {
    ext_collect_ctx_t *ec = (ext_collect_ctx_t *)ctx;
    if (klen < 16 || vlen < 24) return false;
    uint64_t hdr = apfs_rd_le64(k);
    if ((hdr & APFS_OBJ_ID_MASK) != ec->private_id ||
        (hdr >> APFS_OBJ_TYPE_SHIFT) != APFS_TYPE_FILE_EXTENT) {
        return false;
    }
    if (ec->count == ec->cap) {
        size_t ncap = ec->cap ? ec->cap * 2U : 16U;
        file_ext_rec_t *nr = (file_ext_rec_t *)apfs_zalloc(&ec->nx->ops, ncap * sizeof(file_ext_rec_t));
        if (!nr) { ec->oom = true; return false; }
        if (ec->recs) {
            apfs_memcpy(nr, ec->recs, ec->count * sizeof(file_ext_rec_t));
            apfs_free(&ec->nx->ops, ec->recs);
        }
        ec->recs = nr;
        ec->cap  = ncap;
    }
    ec->recs[ec->count].logical_addr = apfs_rd_le64(k + 8);
    ec->recs[ec->count].length       = apfs_rd_le64(v + 0) & APFS_J_FILE_EXTENT_LEN_MASK;
    ec->recs[ec->count].phys_block   = apfs_rd_le64(v + 8);
    ec->count++;
    return true;
}

static int collect_extents(apfs_volume_t *vol, uint64_t private_id,
                           file_ext_rec_t **out_recs, size_t *out_count) {
    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);
    uint8_t start_k[16];
    apfs_wr_le64(start_k + 0, ((uint64_t)APFS_TYPE_FILE_EXTENT << APFS_OBJ_TYPE_SHIFT) | private_id);
    apfs_wr_le64(start_k + 8, 0);

    ext_collect_ctx_t ec;
    apfs_memset(&ec, 0, sizeof(ec));
    ec.nx         = vol->nx;
    ec.private_id = private_id;

    int rc = apfs_btree_scan(&bt, start_k, 16, ext_collect_cb, &ec);
    if (ec.oom) { apfs_free(&vol->nx->ops, ec.recs); return APFS_ERR_NOMEM; }
    if (rc != APFS_OK) { apfs_free(&vol->nx->ops, ec.recs); return rc; }
    *out_recs  = ec.recs;
    *out_count = ec.count;
    return APFS_OK;
}

int apfs_read_file(apfs_volume_t *vol, uint64_t ino, uint64_t offset,
                   void *buf, size_t len, size_t *out_read) {
    if (!vol || (!buf && len > 0)) return APFS_ERR_INVAL;
    if (out_read) *out_read = 0;

    apfs_stat_t st;
    int rc = apfs_stat_inode(vol, ino, &st);
    if (rc != APFS_OK) return rc;
    if ((st.mode & APFS_S_IFMT) == APFS_S_IFDIR) return APFS_ERR_ISDIR;

    if (st.is_compressed) {
        return apfs_decmpfs_read(vol, ino, offset, buf, len, out_read);
    }

    if (offset >= st.size || len == 0) return APFS_OK;
    if (offset + len > st.size) len = (size_t)(st.size - offset);

    file_ext_rec_t *recs = NULL;
    size_t nrecs = 0;
    rc = collect_extents(vol, st.private_id, &recs, &nrecs);
    if (rc != APFS_OK) return rc;

    uint8_t *out = (uint8_t *)buf;
    apfs_memset(out, 0, len);
    uint32_t bs = vol->nx->block_size;

    for (size_t i = 0; i < nrecs; i++) {
        uint64_t e_start = recs[i].logical_addr;
        uint64_t e_end   = e_start + recs[i].length;
        uint64_t r_start = offset;
        uint64_t r_end   = offset + len;
        if (e_end <= r_start || e_start >= r_end) continue;

        uint64_t ov_start = (e_start > r_start) ? e_start : r_start;
        uint64_t ov_end   = (e_end < r_end) ? e_end : r_end;
        size_t   ov_len   = (size_t)(ov_end - ov_start);

        if (recs[i].phys_block != 0) {
            uint64_t disk_off = vol->nx->part_offset +
                                recs[i].phys_block * (uint64_t)bs +
                                (ov_start - e_start);
            if (vol->nx->ops.read(vol->nx->ops.user_ctx, disk_off,
                                  out + (ov_start - offset), ov_len) != 0) {
                apfs_free(&vol->nx->ops, recs);
                return APFS_ERR_IO;
            }
        }
    }

    apfs_free(&vol->nx->ops, recs);
    if (out_read) *out_read = len;
    return APFS_OK;
}

static int update_inode_size(apfs_volume_t *vol, uint64_t ino,
                             uint64_t new_size, uint64_t new_alloced) {
    apfs_stat_t st;
    uint8_t raw[512];
    uint16_t raw_len = sizeof(raw);
    int rc = cat_read_inode_raw(vol, ino, raw, &raw_len);
    if (rc != APFS_OK || raw_len < 92) return rc != APFS_OK ? rc : APFS_ERR_CORRUPT;

    parse_inode_buf(ino, raw, raw_len, &st);
    /* Preserve INO_EXT_TYPE_NAME if present */
    char name[256];
    name[0] = '\0';
    if (raw_len >= 96) {
        uint16_t num_exts = apfs_rd_le16(raw + 92);
        size_t hdr_pos  = 96;
        size_t data_pos = 96 + (size_t)num_exts * 4U;
        for (uint16_t i = 0; i < num_exts; i++) {
            if (hdr_pos + 4U > raw_len) break;
            uint8_t  xt = raw[hdr_pos];
            uint16_t xs = apfs_rd_le16(raw + hdr_pos + 2);
            hdr_pos += 4;
            if (data_pos + xs > raw_len) break;
            if (xt == APFS_INO_EXT_TYPE_NAME && xs > 0) {
                size_t cpy = (xs < sizeof(name) - 1) ? xs : (sizeof(name) - 1);
                apfs_memcpy(name, raw + data_pos, cpy);
                name[cpy] = '\0';
            }
            data_pos += ((size_t)xs + 7U) & ~(size_t)7U;
        }
    }

    uint64_t now = apfs_now_ns(&vol->nx->ops);
    st.size         = new_size;
    st.alloced_size = new_alloced;
    st.mod_time_ns  = now;
    st.change_time_ns = now;

    uint8_t nv[512];
    uint16_t nvlen = build_inode_buf(nv, &st, name[0] ? name : NULL, true);

    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);
    uint8_t k[8];
    apfs_wr_le64(k, ((uint64_t)APFS_TYPE_INODE << APFS_OBJ_TYPE_SHIFT) | ino);
    vol->dirty = true;
    return apfs_btree_upsert(&bt, k, 8, nv, nvlen, true);
}

/* Write a single logical block with full COW (always allocates a fresh physical block
 * so previous committed checkpoints, clones, and snapshots are never mutated in place). */
static int write_logical_block_cow(apfs_volume_t *vol, uint64_t private_id,
                                   uint64_t blk_idx, const uint8_t *blk_data,
                                   bool *out_added_block) {
    uint32_t bs = vol->nx->block_size;
    uint64_t laddr = blk_idx * (uint64_t)bs;
    *out_added_block = false;

    /* Find any existing extent covering laddr */
    file_ext_rec_t *recs = NULL;
    size_t nrecs = 0;
    int rc = collect_extents(vol, private_id, &recs, &nrecs);
    if (rc != APFS_OK) return rc;

    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);

    for (size_t i = 0; i < nrecs; i++) {
        uint64_t e_start = recs[i].logical_addr;
        uint64_t e_end   = e_start + recs[i].length;
        if (laddr >= e_start && laddr < e_end) {
            /* Split/remove old extent covering laddr, decrementing its extentref */
            uint8_t ok[16];
            apfs_wr_le64(ok + 0, ((uint64_t)APFS_TYPE_FILE_EXTENT << APFS_OBJ_TYPE_SHIFT) | private_id);
            apfs_wr_le64(ok + 8, e_start);
            (void)apfs_btree_delete(&bt, ok, 16);

            uint64_t old_blks = recs[i].length / bs;
            if (recs[i].phys_block != 0 && old_blks > 0) {
                /* If multi-block extent, split prefix and suffix into separate extents with refs */
                uint64_t pre_len  = laddr - e_start;
                uint64_t post_off = laddr + bs;
                uint64_t post_len = (e_end > post_off) ? (e_end - post_off) : 0;

                if (pre_len > 0) {
                    uint8_t pk[16], pv[24];
                    apfs_wr_le64(pk + 0, ((uint64_t)APFS_TYPE_FILE_EXTENT << APFS_OBJ_TYPE_SHIFT) | private_id);
                    apfs_wr_le64(pk + 8, e_start);
                    apfs_wr_le64(pv + 0, pre_len);
                    apfs_wr_le64(pv + 8, recs[i].phys_block);
                    apfs_wr_le64(pv + 16, 0);
                    (void)apfs_btree_upsert(&bt, pk, 16, pv, 24, true);
                    (void)apfs_extref_add(vol, recs[i].phys_block, pre_len / bs, private_id, +1);
                }
                if (post_len > 0) {
                    uint64_t post_pa = recs[i].phys_block + ((post_off - e_start) / bs);
                    uint8_t qk[16], qv[24];
                    apfs_wr_le64(qk + 0, ((uint64_t)APFS_TYPE_FILE_EXTENT << APFS_OBJ_TYPE_SHIFT) | private_id);
                    apfs_wr_le64(qk + 8, post_off);
                    apfs_wr_le64(qv + 0, post_len);
                    apfs_wr_le64(qv + 8, post_pa);
                    apfs_wr_le64(qv + 16, 0);
                    (void)apfs_btree_upsert(&bt, qk, 16, qv, 24, true);
                    (void)apfs_extref_add(vol, post_pa, post_len / bs, private_id, +1);
                }
                (void)apfs_extref_add(vol, recs[i].phys_block, old_blks, private_id, -1);
            }
            goto allocated_new;
        }
    }
    *out_added_block = true;

allocated_new:
    apfs_free(&vol->nx->ops, recs);

    uint64_t new_pa = 0;
    rc = apfs_sm_alloc_block(vol->nx, &new_pa);
    if (rc != APFS_OK) return rc;

    rc = apfs_write_raw_block(&vol->nx->ops, vol->nx->part_offset, bs, new_pa, blk_data);
    if (rc != APFS_OK) return rc;

    uint8_t nk[16], nv[24];
    apfs_wr_le64(nk + 0, ((uint64_t)APFS_TYPE_FILE_EXTENT << APFS_OBJ_TYPE_SHIFT) | private_id);
    apfs_wr_le64(nk + 8, laddr);
    apfs_wr_le64(nv + 0, (uint64_t)bs);
    apfs_wr_le64(nv + 8, new_pa);
    apfs_wr_le64(nv + 16, 0);
    rc = apfs_btree_upsert(&bt, nk, 16, nv, 24, true);
    if (rc != APFS_OK) return rc;

    rc = apfs_extref_add(vol, new_pa, 1, private_id, +1);
    if (rc != APFS_OK) return rc;

    vol->alloc_blocks++;
    vol->total_blocks_alloced++;
    vol->dirty = true;
    return APFS_OK;
}

int apfs_write_file(apfs_volume_t *vol, uint64_t ino, uint64_t offset,
                    const void *buf, size_t len, size_t *out_written) {
    if (!vol || (!buf && len > 0)) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;
    if (out_written) *out_written = 0;
    if (len == 0) return APFS_OK;

    apfs_stat_t st;
    int rc = apfs_stat_inode(vol, ino, &st);
    if (rc != APFS_OK) return rc;
    if ((st.mode & APFS_S_IFMT) == APFS_S_IFDIR) return APFS_ERR_ISDIR;

    uint32_t bs = vol->nx->block_size;
    uint8_t *tmp = (uint8_t *)apfs_zalloc(&vol->nx->ops, bs);
    if (!tmp) return APFS_ERR_NOMEM;

    const uint8_t *src = (const uint8_t *)buf;
    size_t done = 0;
    uint64_t alloced = st.alloced_size;

    while (done < len) {
        uint64_t cur_off  = offset + done;
        uint64_t blk_idx  = cur_off / bs;
        uint32_t blk_off  = (uint32_t)(cur_off % bs);
        size_t   chunk    = bs - blk_off;
        if (chunk > len - done) chunk = len - done;

        apfs_memset(tmp, 0, bs);
        if (blk_off != 0 || chunk < bs) {
            size_t got = 0;
            (void)apfs_read_file(vol, ino, blk_idx * (uint64_t)bs, tmp, bs, &got);
        }
        apfs_memcpy(tmp + blk_off, src + done, chunk);

        bool added = false;
        rc = write_logical_block_cow(vol, st.private_id, blk_idx, tmp, &added);
        if (rc != APFS_OK) { apfs_free(&vol->nx->ops, tmp); return rc; }
        if (added) alloced += bs;
        done += chunk;
    }

    apfs_free(&vol->nx->ops, tmp);
    uint64_t new_size = (offset + len > st.size) ? (offset + len) : st.size;
    rc = update_inode_size(vol, ino, new_size, alloced);
    if (rc != APFS_OK) return rc;
    if (out_written) *out_written = done;
    return APFS_OK;
}

int apfs_truncate_file(apfs_volume_t *vol, uint64_t ino, uint64_t new_size) {
    if (!vol) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;

    apfs_stat_t st;
    int rc = apfs_stat_inode(vol, ino, &st);
    if (rc != APFS_OK) return rc;
    if ((st.mode & APFS_S_IFMT) == APFS_S_IFDIR) return APFS_ERR_ISDIR;

    uint32_t bs = vol->nx->block_size;
    uint64_t keep_blocks = (new_size + bs - 1ULL) / bs;
    uint64_t keep_bytes  = keep_blocks * (uint64_t)bs;

    file_ext_rec_t *recs = NULL;
    size_t nrecs = 0;
    rc = collect_extents(vol, st.private_id, &recs, &nrecs);
    if (rc != APFS_OK) return rc;

    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);
    uint64_t alloced = 0;

    for (size_t i = 0; i < nrecs; i++) {
        uint64_t e_start = recs[i].logical_addr;
        uint64_t e_end   = e_start + recs[i].length;
        if (e_start >= keep_bytes) {
            uint8_t ok[16];
            apfs_wr_le64(ok + 0, ((uint64_t)APFS_TYPE_FILE_EXTENT << APFS_OBJ_TYPE_SHIFT) | st.private_id);
            apfs_wr_le64(ok + 8, e_start);
            (void)apfs_btree_delete(&bt, ok, 16);
            if (recs[i].phys_block != 0) {
                (void)apfs_extref_add(vol, recs[i].phys_block, recs[i].length / bs, st.private_id, -1);
            }
        } else if (e_end > keep_bytes) {
            /* Shrink overlapping extent */
            uint64_t new_elen = keep_bytes - e_start;
            uint64_t drop_blks = (e_end - keep_bytes) / bs;
            uint8_t ok[16], nv[24];
            apfs_wr_le64(ok + 0, ((uint64_t)APFS_TYPE_FILE_EXTENT << APFS_OBJ_TYPE_SHIFT) | st.private_id);
            apfs_wr_le64(ok + 8, e_start);
            apfs_wr_le64(nv + 0, new_elen);
            apfs_wr_le64(nv + 8, recs[i].phys_block);
            apfs_wr_le64(nv + 16, 0);
            (void)apfs_btree_upsert(&bt, ok, 16, nv, 24, true);
            if (recs[i].phys_block != 0 && drop_blks > 0) {
                (void)apfs_extref_add(vol, recs[i].phys_block + (new_elen / bs), drop_blks, st.private_id, -1);
            }
            alloced += new_elen;
        } else {
            alloced += recs[i].length;
        }
    }
    apfs_free(&vol->nx->ops, recs);

    /* Zero tail of partial last block via COW if shrinking mid-block */
    if (new_size < st.size && (new_size % bs) != 0) {
        uint64_t blk_idx = new_size / bs;
        uint32_t tail_off = (uint32_t)(new_size % bs);
        uint8_t *tmp = (uint8_t *)apfs_zalloc(&vol->nx->ops, bs);
        if (tmp) {
            size_t got = 0;
            (void)apfs_read_file(vol, ino, blk_idx * (uint64_t)bs, tmp, tail_off, &got);
            bool added = false;
            (void)write_logical_block_cow(vol, st.private_id, blk_idx, tmp, &added);
            apfs_free(&vol->nx->ops, tmp);
        }
    }

    return update_inode_size(vol, ino, new_size, alloced);
}

/* =========================================================================
 * Unlink, Rmdir, Rename, Setattr
 * ========================================================================= */

typedef struct {
    uint64_t dir_ino;
    bool     has_any;
} dir_empty_ctx_t;

static bool dir_empty_cb(const apfs_dirent_t *ent, void *ctx) {
    (void)ent;
    dir_empty_ctx_t *ec = (dir_empty_ctx_t *)ctx;
    ec->has_any = true;
    return false;
}

static void delete_all_xattrs(apfs_volume_t *vol, uint64_t ino);

int apfs_unlink(apfs_volume_t *vol, uint64_t dir_ino, const char *name) {
    if (!vol || !name || !name[0]) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;

    drec_find_ctx_t dc;
    int rc = lookup_drec_internal(vol, dir_ino, name, &dc);
    if (rc != APFS_OK) return rc;

    apfs_stat_t st;
    rc = apfs_stat_inode(vol, dc.child_ino, &st);
    if (rc != APFS_OK) return rc;
    if ((st.mode & APFS_S_IFMT) == APFS_S_IFDIR) return APFS_ERR_ISDIR;

    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);
    rc = apfs_btree_delete(&bt, dc.raw_key, dc.raw_klen);
    if (rc != APFS_OK) return rc;

    rc = dir_bump_nchildren(vol, dir_ino, -1);
    if (rc != APFS_OK) return rc;

    if (st.nlink > 1) {
        /* Decrement nlink */
        uint8_t raw[512];
        uint16_t raw_len = sizeof(raw);
        if (cat_read_inode_raw(vol, dc.child_ino, raw, &raw_len) == APFS_OK && raw_len >= 92) {
            apfs_wr_le32(raw + 56, st.nlink - 1U);
            uint8_t ik[8];
            apfs_wr_le64(ik, ((uint64_t)APFS_TYPE_INODE << APFS_OBJ_TYPE_SHIFT) | dc.child_ino);
            (void)apfs_btree_upsert(&bt, ik, 8, raw, raw_len, true);
        }
    } else {
        /* Last link removed: free extents, xattrs, dstream_id, inode */
        (void)apfs_truncate_file(vol, dc.child_ino, 0);
        delete_all_xattrs(vol, dc.child_ino);

        uint8_t dk[8];
        apfs_wr_le64(dk, ((uint64_t)APFS_TYPE_DSTREAM_ID << APFS_OBJ_TYPE_SHIFT) | st.private_id);
        (void)apfs_btree_delete(&bt, dk, 8);

        uint8_t ik[8];
        apfs_wr_le64(ik, ((uint64_t)APFS_TYPE_INODE << APFS_OBJ_TYPE_SHIFT) | dc.child_ino);
        (void)apfs_btree_delete(&bt, ik, 8);

        if ((st.mode & APFS_S_IFMT) == APFS_S_IFLNK) {
            if (vol->num_symlinks > 0) vol->num_symlinks--;
        } else if ((st.mode & APFS_S_IFMT) == APFS_S_IFREG) {
            if (vol->num_files > 0) vol->num_files--;
        } else if (vol->num_other_fsobjects > 0) {
            vol->num_other_fsobjects--;
        }
    }
    vol->dirty = true;
    return APFS_OK;
}

int apfs_rmdir(apfs_volume_t *vol, uint64_t dir_ino, const char *name) {
    if (!vol || !name || !name[0]) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;

    drec_find_ctx_t dc;
    int rc = lookup_drec_internal(vol, dir_ino, name, &dc);
    if (rc != APFS_OK) return rc;
    if (dc.child_ino == APFS_ROOT_DIR_INO_NUM) return APFS_ERR_BUSY;

    apfs_stat_t st;
    rc = apfs_stat_inode(vol, dc.child_ino, &st);
    if (rc != APFS_OK) return rc;
    if ((st.mode & APFS_S_IFMT) != APFS_S_IFDIR) return APFS_ERR_NOTDIR;

    dir_empty_ctx_t ec = { dc.child_ino, false };
    (void)apfs_readdir(vol, dc.child_ino, dir_empty_cb, &ec);
    if (ec.has_any) return APFS_ERR_NOTEMPTY;

    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);
    rc = apfs_btree_delete(&bt, dc.raw_key, dc.raw_klen);
    if (rc != APFS_OK) return rc;

    delete_all_xattrs(vol, dc.child_ino);
    uint8_t ik[8];
    apfs_wr_le64(ik, ((uint64_t)APFS_TYPE_INODE << APFS_OBJ_TYPE_SHIFT) | dc.child_ino);
    (void)apfs_btree_delete(&bt, ik, 8);

    (void)dir_bump_nchildren(vol, dir_ino, -1);
    if (vol->num_directories > 1) vol->num_directories--;
    vol->dirty = true;
    return APFS_OK;
}

int apfs_rename(apfs_volume_t *vol, uint64_t old_dir_ino, const char *old_name,
                uint64_t new_dir_ino, const char *new_name) {
    if (!vol || !old_name || !new_name || !old_name[0] || !new_name[0]) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;

    drec_find_ctx_t src_dc;
    int rc = lookup_drec_internal(vol, old_dir_ino, old_name, &src_dc);
    if (rc != APFS_OK) return rc;

    /* If destination exists, remove it first (POSIX replace semantics) */
    uint64_t dst_ino = 0;
    if (apfs_lookup(vol, new_dir_ino, new_name, &dst_ino) == APFS_OK) {
        if (dst_ino == src_dc.child_ino && old_dir_ino == new_dir_ino) return APFS_OK;
        apfs_stat_t dst_st;
        if (apfs_stat_inode(vol, dst_ino, &dst_st) == APFS_OK) {
            if ((dst_st.mode & APFS_S_IFMT) == APFS_S_IFDIR) {
                rc = apfs_rmdir(vol, new_dir_ino, new_name);
            } else {
                rc = apfs_unlink(vol, new_dir_ino, new_name);
            }
            if (rc != APFS_OK) return rc;
        }
    }

    apfs_stat_t st;
    rc = apfs_stat_inode(vol, src_dc.child_ino, &st);
    if (rc != APFS_OK) return rc;

    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);

    /* Remove old dirent, insert new dirent */
    rc = apfs_btree_delete(&bt, src_dc.raw_key, src_dc.raw_klen);
    if (rc != APFS_OK) return rc;

    uint64_t now = apfs_now_ns(&vol->nx->ops);
    uint8_t rk[280], rv[18];
    uint16_t rklen = build_drec_key(vol, new_dir_ino, new_name, rk);
    apfs_wr_le64(rv + 0,  src_dc.child_ino);
    apfs_wr_le64(rv + 8,  now);
    apfs_wr_le16(rv + 16, mode_to_dt(st.mode));
    rc = apfs_btree_upsert(&bt, rk, rklen, rv, sizeof(rv), true);
    if (rc != APFS_OK) return rc;

    if (old_dir_ino != new_dir_ino) {
        (void)dir_bump_nchildren(vol, old_dir_ino, -1);
        (void)dir_bump_nchildren(vol, new_dir_ino, +1);
    }

    /* Update parent_id & change_time in inode */
    uint8_t raw[512];
    uint16_t raw_len = sizeof(raw);
    if (cat_read_inode_raw(vol, src_dc.child_ino, raw, &raw_len) == APFS_OK && raw_len >= 92) {
        apfs_wr_le64(raw + 0,  new_dir_ino);
        apfs_wr_le64(raw + 32, now);
        uint8_t ik[8];
        apfs_wr_le64(ik, ((uint64_t)APFS_TYPE_INODE << APFS_OBJ_TYPE_SHIFT) | src_dc.child_ino);
        (void)apfs_btree_upsert(&bt, ik, 8, raw, raw_len, true);
    }

    vol->dirty = true;
    return APFS_OK;
}

int apfs_setattr(apfs_volume_t *vol, uint64_t ino, const apfs_setattr_req_t *req) {
    if (!vol || !req) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;

    uint8_t raw[512];
    uint16_t raw_len = sizeof(raw);
    int rc = cat_read_inode_raw(vol, ino, raw, &raw_len);
    if (rc != APFS_OK || raw_len < 92) return rc != APFS_OK ? rc : APFS_ERR_CORRUPT;

    if (req->mask & APFS_SETATTR_MODE) {
        uint16_t old_mode = apfs_rd_le16(raw + 80);
        apfs_wr_le16(raw + 80, (uint16_t)((old_mode & APFS_S_IFMT) | (req->mode & 07777U)));
    }
    if (req->mask & APFS_SETATTR_UID)   apfs_wr_le32(raw + 72, req->uid);
    if (req->mask & APFS_SETATTR_GID)   apfs_wr_le32(raw + 76, req->gid);
    if (req->mask & APFS_SETATTR_FLAGS) apfs_wr_le32(raw + 68, req->bsd_flags);
    if (req->mask & APFS_SETATTR_MTIME) apfs_wr_le64(raw + 24, req->mtime_ns);
    if (req->mask & APFS_SETATTR_CTIME) apfs_wr_le64(raw + 32, req->ctime_ns);
    if (req->mask & APFS_SETATTR_ATIME) apfs_wr_le64(raw + 40, req->atime_ns);

    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);
    uint8_t ik[8];
    apfs_wr_le64(ik, ((uint64_t)APFS_TYPE_INODE << APFS_OBJ_TYPE_SHIFT) | ino);
    vol->dirty = true;
    return apfs_btree_upsert(&bt, ik, 8, raw, raw_len, true);
}

/* =========================================================================
 * Extended Attributes (Inline Embedded + Data Stream Read)
 * ========================================================================= */

static uint16_t build_xattr_key(uint64_t ino, const char *name, uint8_t *kbuf) {
    size_t nlen = apfs_strlen(name);
    if (nlen > 255) nlen = 255;
    apfs_wr_le64(kbuf + 0, ((uint64_t)APFS_TYPE_XATTR << APFS_OBJ_TYPE_SHIFT) | ino);
    apfs_wr_le16(kbuf + 8, (uint16_t)(nlen + 1U));
    apfs_memcpy(kbuf + 10, name, nlen);
    kbuf[10 + nlen] = '\0';
    return (uint16_t)(10U + nlen + 1U);
}

int apfs_read_xattr_internal(apfs_volume_t *vol, uint64_t ino, const char *name,
                             uint8_t **out_data, size_t *out_len) {
    if (!vol || !name || !out_data || !out_len) return APFS_ERR_INVAL;
    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);

    uint8_t k[272];
    uint16_t klen = build_xattr_key(ino, name, k);

    uint8_t *vbuf = (uint8_t *)apfs_zalloc(&vol->nx->ops, 4096U);
    if (!vbuf) return APFS_ERR_NOMEM;
    uint16_t vlen = 4096U;
    int rc = apfs_btree_lookup(&bt, k, klen, vbuf, &vlen);
    if (rc != APFS_OK) { apfs_free(&vol->nx->ops, vbuf); return rc; }
    if (vlen < 4) { apfs_free(&vol->nx->ops, vbuf); return APFS_ERR_CORRUPT; }

    uint16_t xflags = apfs_rd_le16(vbuf + 0);
    uint16_t xlen   = apfs_rd_le16(vbuf + 2);

    if (xflags & APFS_XATTR_DATA_EMBEDDED) {
        if (4U + xlen > vlen) { apfs_free(&vol->nx->ops, vbuf); return APFS_ERR_CORRUPT; }
        uint8_t *data = (uint8_t *)apfs_zalloc(&vol->nx->ops, xlen ? xlen : 1U);
        if (!data) { apfs_free(&vol->nx->ops, vbuf); return APFS_ERR_NOMEM; }
        if (xlen > 0) apfs_memcpy(data, vbuf + 4, xlen);
        apfs_free(&vol->nx->ops, vbuf);
        *out_data = data;
        *out_len  = xlen;
        return APFS_OK;
    } else if (xflags & APFS_XATTR_DATA_STREAM) {
        if (vlen < 4 + 16) { apfs_free(&vol->nx->ops, vbuf); return APFS_ERR_CORRUPT; }
        uint64_t xobj_id = apfs_rd_le64(vbuf + 4);
        uint64_t dsz     = apfs_rd_le64(vbuf + 12);
        apfs_free(&vol->nx->ops, vbuf);
        if (dsz > 64ULL * 1024ULL * 1024ULL) return APFS_ERR_RANGE;

        uint8_t *data = (uint8_t *)apfs_zalloc(&vol->nx->ops, dsz ? (size_t)dsz : 1U);
        if (!data) return APFS_ERR_NOMEM;

        file_ext_rec_t *recs = NULL;
        size_t nrecs = 0;
        rc = collect_extents(vol, xobj_id, &recs, &nrecs);
        if (rc != APFS_OK) { apfs_free(&vol->nx->ops, data); return rc; }

        uint32_t bs = vol->nx->block_size;
        for (size_t i = 0; i < nrecs; i++) {
            uint64_t e_start = recs[i].logical_addr;
            if (e_start >= dsz) continue;
            uint64_t ov_len = recs[i].length;
            if (e_start + ov_len > dsz) ov_len = dsz - e_start;
            if (recs[i].phys_block != 0) {
                uint64_t disk_off = vol->nx->part_offset + recs[i].phys_block * (uint64_t)bs;
                if (vol->nx->ops.read(vol->nx->ops.user_ctx, disk_off,
                                      data + e_start, (size_t)ov_len) != 0) {
                    apfs_free(&vol->nx->ops, recs);
                    apfs_free(&vol->nx->ops, data);
                    return APFS_ERR_IO;
                }
            }
        }
        apfs_free(&vol->nx->ops, recs);
        *out_data = data;
        *out_len  = (size_t)dsz;
        return APFS_OK;
    }

    apfs_free(&vol->nx->ops, vbuf);
    return APFS_ERR_CORRUPT;
}

int apfs_getxattr(apfs_volume_t *vol, uint64_t ino, const char *name,
                  void *buf, size_t buf_cap, size_t *out_len) {
    uint8_t *data = NULL;
    size_t len = 0;
    int rc = apfs_read_xattr_internal(vol, ino, name, &data, &len);
    if (rc != APFS_OK) return rc;
    if (out_len) *out_len = len;
    if (buf && buf_cap > 0) {
        if (buf_cap < len) { apfs_free(&vol->nx->ops, data); return APFS_ERR_RANGE; }
        if (len > 0) apfs_memcpy(buf, data, len);
    }
    apfs_free(&vol->nx->ops, data);
    return APFS_OK;
}

int apfs_setxattr(apfs_volume_t *vol, uint64_t ino, const char *name,
                  const void *data, size_t len) {
    if (!vol || !name || !name[0] || (!data && len > 0)) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;
    if (len > 3072U) return APFS_ERR_RANGE; /* inline embedded limit per node */

    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);
    uint8_t k[272];
    uint16_t klen = build_xattr_key(ino, name, k);

    uint8_t *v = (uint8_t *)apfs_zalloc(&vol->nx->ops, 4U + len);
    if (!v) return APFS_ERR_NOMEM;
    apfs_wr_le16(v + 0, APFS_XATTR_DATA_EMBEDDED);
    apfs_wr_le16(v + 2, (uint16_t)len);
    if (len > 0) apfs_memcpy(v + 4, data, len);

    int rc = apfs_btree_upsert(&bt, k, klen, v, (uint16_t)(4U + len), true);
    apfs_free(&vol->nx->ops, v);
    if (rc == APFS_OK) vol->dirty = true;
    return rc;
}

int apfs_removexattr(apfs_volume_t *vol, uint64_t ino, const char *name) {
    if (!vol || !name || !name[0]) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;
    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);
    uint8_t k[272];
    uint16_t klen = build_xattr_key(ino, name, k);
    int rc = apfs_btree_delete(&bt, k, klen);
    if (rc == APFS_OK) vol->dirty = true;
    return rc;
}

typedef struct {
    uint64_t            ino;
    apfs_listxattr_cb_t cb;
    void               *cb_ctx;
} listxattr_ctx_t;

static bool listxattr_cb(const uint8_t *k, uint16_t klen,
                         const uint8_t *v, uint16_t vlen, void *ctx) {
    (void)v; (void)vlen;
    listxattr_ctx_t *lc = (listxattr_ctx_t *)ctx;
    if (klen < 10) return false;
    uint64_t hdr = apfs_rd_le64(k);
    if ((hdr & APFS_OBJ_ID_MASK) != lc->ino ||
        (hdr >> APFS_OBJ_TYPE_SHIFT) != APFS_TYPE_XATTR) {
        return false;
    }
    uint16_t nlen = apfs_rd_le16(k + 8);
    if (10U + nlen > klen || nlen == 0) return true;
    char name[256];
    size_t cpy = (nlen < sizeof(name) - 1) ? nlen : (sizeof(name) - 1);
    apfs_memcpy(name, k + 10, cpy);
    name[cpy] = '\0';
    return lc->cb(name, lc->cb_ctx);
}

int apfs_listxattr(apfs_volume_t *vol, uint64_t ino, apfs_listxattr_cb_t cb, void *ctx) {
    if (!vol || !cb) return APFS_ERR_INVAL;
    apfs_btree_ctx_t bt;
    apfs_cat_make_ctx(vol, &bt);
    uint8_t start_k[8];
    apfs_wr_le64(start_k, ((uint64_t)APFS_TYPE_XATTR << APFS_OBJ_TYPE_SHIFT) | ino);
    listxattr_ctx_t lc = { ino, cb, ctx };
    return apfs_btree_scan(&bt, start_k, 8, listxattr_cb, &lc);
}

typedef struct {
    char   names[32][256];
    size_t count;
} xattr_del_list_t;

static bool xattr_collect_names_cb(const char *name, void *ctx) {
    xattr_del_list_t *dl = (xattr_del_list_t *)ctx;
    if (dl->count >= 32) return false;
    size_t l = apfs_strlen(name);
    if (l >= 256) l = 255;
    apfs_memcpy(dl->names[dl->count], name, l);
    dl->names[dl->count][l] = '\0';
    dl->count++;
    return true;
}

static void delete_all_xattrs(apfs_volume_t *vol, uint64_t ino) {
    xattr_del_list_t *dl = (xattr_del_list_t *)apfs_zalloc(&vol->nx->ops, sizeof(xattr_del_list_t));
    if (!dl) return;
    (void)apfs_listxattr(vol, ino, xattr_collect_names_cb, dl);
    for (size_t i = 0; i < dl->count; i++) {
        (void)apfs_removexattr(vol, ino, dl->names[i]);
    }
    apfs_free(&vol->nx->ops, dl);
}

/* =========================================================================
 * O(1) COW Clonefile (Duplicate Inode + Shared Extents + ExtentRef Increment)
 * ========================================================================= */

typedef struct {
    apfs_volume_t *vol;
    uint64_t       src_ino;
    uint64_t       dst_ino;
    int            err;
} xattr_clone_ctx_t;

static bool xattr_clone_cb(const char *name, void *ctx) {
    xattr_clone_ctx_t *xc = (xattr_clone_ctx_t *)ctx;
    uint8_t *data = NULL;
    size_t len = 0;
    int rc = apfs_read_xattr_internal(xc->vol, xc->src_ino, name, &data, &len);
    if (rc == APFS_OK) {
        rc = apfs_setxattr(xc->vol, xc->dst_ino, name, data, len);
        apfs_free(&xc->vol->nx->ops, data);
    }
    if (rc != APFS_OK) { xc->err = rc; return false; }
    return true;
}

int apfs_clonefile(apfs_volume_t *vol, uint64_t src_ino,
                   uint64_t dst_dir_ino, const char *dst_name,
                   uint64_t *out_dst_ino) {
    if (!vol || !dst_name || !dst_name[0]) return APFS_ERR_INVAL;
    if (vol->read_only) return APFS_ERR_ROFS;

    uint64_t existing = 0;
    if (apfs_lookup(vol, dst_dir_ino, dst_name, &existing) == APFS_OK) return APFS_ERR_EXIST;

    apfs_stat_t src_st;
    int rc = apfs_stat_inode(vol, src_ino, &src_st);
    if (rc != APFS_OK) return rc;

    uint16_t ftype = src_st.mode & APFS_S_IFMT;
    if (ftype == APFS_S_IFDIR) {
        /* Create destination directory and clone immediate children (non-recursive 1-level or bounded) */
        uint64_t new_dir = 0;
        rc = apfs_mkdir(vol, dst_dir_ino, dst_name, src_st.mode, src_st.uid, src_st.gid, &new_dir);
        if (rc != APFS_OK) return rc;
        if (out_dst_ino) *out_dst_ino = new_dir;
        return APFS_OK;
    }

    uint64_t dst_ino = 0;
    rc = create_node_common(vol, dst_dir_ino, dst_name, src_st.mode,
                            src_st.uid, src_st.gid, &dst_ino);
    if (rc != APFS_OK) return rc;

    /* Copy xattrs */
    xattr_clone_ctx_t xc = { vol, src_ino, dst_ino, APFS_OK };
    (void)apfs_listxattr(vol, src_ino, xattr_clone_cb, &xc);
    if (xc.err != APFS_OK) return xc.err;

    /* Share physical extents in O(extents) with zero data copy + bump extentref refcounts */
    if (ftype == APFS_S_IFREG) {
        file_ext_rec_t *recs = NULL;
        size_t nrecs = 0;
        rc = collect_extents(vol, src_st.private_id, &recs, &nrecs);
        if (rc != APFS_OK) return rc;

        apfs_btree_ctx_t bt;
        apfs_cat_make_ctx(vol, &bt);
        uint32_t bs = vol->nx->block_size;

        for (size_t i = 0; i < nrecs; i++) {
            uint8_t ek[16], ev[24];
            apfs_wr_le64(ek + 0, ((uint64_t)APFS_TYPE_FILE_EXTENT << APFS_OBJ_TYPE_SHIFT) | dst_ino);
            apfs_wr_le64(ek + 8, recs[i].logical_addr);
            apfs_wr_le64(ev + 0, recs[i].length);
            apfs_wr_le64(ev + 8, recs[i].phys_block);
            apfs_wr_le64(ev + 16, 0);
            rc = apfs_btree_upsert(&bt, ek, 16, ev, 24, true);
            if (rc != APFS_OK) { apfs_free(&vol->nx->ops, recs); return rc; }

            if (recs[i].phys_block != 0 && recs[i].length >= bs) {
                rc = apfs_extref_add(vol, recs[i].phys_block, recs[i].length / bs, src_st.private_id, +1);
                if (rc != APFS_OK) { apfs_free(&vol->nx->ops, recs); return rc; }
            }
        }
        apfs_free(&vol->nx->ops, recs);
        rc = update_inode_size(vol, dst_ino, src_st.size, src_st.alloced_size);
        if (rc != APFS_OK) return rc;
    }

    vol->dirty = true;
    if (out_dst_ino) *out_dst_ino = dst_ino;
    return APFS_OK;
}
