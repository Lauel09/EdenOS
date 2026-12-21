/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Reusable multi-pass APFS integrity verifier (apfs_fsck_verify) and repair
 * hook (apfs_fsck_repair) for libapfs and future /sbin/fsck_apfs (P8-APFS-2).
 */

#include "apfs_internal.h"

/* =========================================================================
 * Pass Helpers: Catalog, ExtentRef, and Snapshot Consistency Checks
 * ========================================================================= */

typedef struct {
    apfs_volume_t      *vol;
    apfs_fsck_report_t *rep;
    bool                has_root_inode;
} fsck_cat_ctx_t;

static bool fsck_cat_cb(const uint8_t *k, uint16_t klen,
                        const uint8_t *v, uint16_t vlen, void *ctx) {
    fsck_cat_ctx_t *fc = (fsck_cat_ctx_t *)ctx;
    if (klen < 8) {
        fc->rep->errors++;
        return true;
    }
    uint64_t hdr = apfs_rd_le64(k);
    uint64_t oid = hdr & APFS_OBJ_ID_MASK;
    uint8_t  typ = (uint8_t)(hdr >> APFS_OBJ_TYPE_SHIFT);

    switch (typ) {
        case APFS_TYPE_INODE:
            fc->rep->checked_inodes++;
            if (vlen < 92) {
                fc->rep->errors++;
            } else if (oid == APFS_ROOT_DIR_INO_NUM) {
                fc->has_root_inode = true;
            }
            break;
        case APFS_TYPE_FILE_EXTENT:
            fc->rep->checked_extents++;
            if (klen < 16 || vlen < 24) {
                fc->rep->errors++;
            } else {
                uint64_t elen = apfs_rd_le64(v + 0) & APFS_J_FILE_EXTENT_LEN_MASK;
                uint64_t pa   = apfs_rd_le64(v + 8);
                uint32_t bs   = fc->vol->nx->block_size;
                if (elen == 0 || (elen % bs) != 0) {
                    fc->rep->errors++;
                } else if (pa != 0) {
                    uint64_t nblks = elen / bs;
                    if (pa + nblks > fc->vol->nx->block_count) {
                        fc->rep->errors++;
                    } else {
                        /* Verify physical blocks are marked allocated in spaceman bitmap */
                        for (uint64_t b = 0; b < nblks; b++) {
                            if (!apfs_sm_is_block_allocated(fc->vol->nx, pa + b)) {
                                fc->rep->errors++;
                                fc->rep->spaceman_ok = false;
                                break;
                            }
                        }
                    }
                }
            }
            break;
        case APFS_TYPE_DIR_REC:
            if (klen < 10 || vlen < 18) fc->rep->errors++;
            break;
        case APFS_TYPE_XATTR:
            if (klen < 10 || vlen < 4) fc->rep->errors++;
            break;
        default:
            break;
    }
    return true;
}

typedef struct {
    apfs_volume_t      *vol;
    apfs_fsck_report_t *rep;
} fsck_extref_ctx_t;

static bool fsck_extref_cb(const uint8_t *k, uint16_t klen,
                           const uint8_t *v, uint16_t vlen, void *ctx) {
    fsck_extref_ctx_t *ec = (fsck_extref_ctx_t *)ctx;
    if (klen < 8 || vlen < sizeof(j_phys_ext_val_t)) {
        ec->rep->errors++;
        return true;
    }
    uint64_t pa     = apfs_rd_le64(k) & APFS_OBJ_ID_MASK;
    uint64_t nblks  = apfs_rd_le64(v + 0) & APFS_PEXT_LEN_MASK;
    int32_t  refcnt = (int32_t)apfs_rd_le32(v + 16);
    if (refcnt <= 0 || nblks == 0 || pa + nblks > ec->vol->nx->block_count) {
        ec->rep->errors++;
        return true;
    }
    if (!apfs_sm_is_block_allocated(ec->vol->nx, pa)) {
        ec->rep->errors++;
        ec->rep->spaceman_ok = false;
    }
    return true;
}

typedef struct {
    apfs_fsck_report_t *rep;
    uint64_t            meta_count;
} fsck_snap_ctx_t;

static bool fsck_snap_cb(const uint8_t *k, uint16_t klen,
                         const uint8_t *v, uint16_t vlen, void *ctx) {
    fsck_snap_ctx_t *sc = (fsck_snap_ctx_t *)ctx;
    if (klen < 8) { sc->rep->errors++; return true; }
    uint8_t typ = (uint8_t)(apfs_rd_le64(k) >> APFS_OBJ_TYPE_SHIFT);
    if (typ == APFS_TYPE_SNAP_METADATA) {
        if (vlen < sizeof(j_snap_metadata_val_t)) sc->rep->errors++;
        else { sc->meta_count++; sc->rep->checked_snapshots++; }
    } else if (typ == APFS_TYPE_SNAP_NAME) {
        if (klen < 10 || vlen < 8) sc->rep->errors++;
    }
    return true;
}

/* =========================================================================
 * Multi-Pass Integrity Verifier
 * ========================================================================= */

int apfs_fsck_verify(const apfs_ops_t *ops, uint64_t part_offset,
                     apfs_fsck_report_t *out_report) {
    if (!ops || !out_report) return APFS_ERR_INVAL;
    apfs_memset(out_report, 0, sizeof(*out_report));

    /* Pass 1: Container NXSB & Checkpoint Ring discovery + Fletcher-64 */
    apfs_container_t *nx = NULL;
    int rc = apfs_container_open(ops, part_offset, true, &nx);
    if (rc != APFS_OK) {
        out_report->errors++;
        return rc;
    }
    out_report->nxsb_ok = true;
    out_report->checked_blocks++;

    /* Pass 2: Space Manager bitmap vs free_count consistency */
    out_report->spaceman_ok = true;
    uint64_t sum_free = 0;
    for (uint32_t ci = 0; ci < nx->sm.chunk_count; ci++) {
        apfs_chunk_state_t *cs = &nx->sm.chunks[ci];
        if (cs->block_count == 0 || cs->free_count > cs->block_count) {
            out_report->errors++;
            out_report->spaceman_ok = false;
            continue;
        }
        uint32_t counted_used = 0;
        for (uint32_t b = 0; b < cs->block_count; b++) {
            if (apfs_sm_is_block_allocated(nx, cs->start_block + b)) counted_used++;
        }
        uint32_t counted_free = cs->block_count - counted_used;
        if (counted_free != cs->free_count) {
            out_report->errors++;
            out_report->spaceman_ok = false;
        }
        sum_free += cs->free_count;
        out_report->checked_blocks++;
    }
    if (sum_free != nx->sm.free_blocks) {
        out_report->errors++;
        out_report->spaceman_ok = false;
    }

    /* Pass 3..6: Per-volume OMAP, Catalog, ExtentRef, and SnapMeta verification */
    out_report->omap_ok      = true;
    out_report->catalog_ok   = true;
    out_report->extentref_ok = true;
    out_report->snapshots_ok = true;

    for (uint32_t vi = 0; vi < APFS_NX_MAX_FILE_SYSTEMS; vi++) {
        if (nx->fs_oid[vi] == 0) continue;

        apfs_volume_t *vol = NULL;
        rc = apfs_volume_open(nx, vi, true, &vol);
        if (rc != APFS_OK) {
            out_report->errors++;
            out_report->omap_ok = false;
            continue;
        }
        out_report->checked_blocks++;

        /* Verify catalog B-tree */
        uint32_t err_before = out_report->errors;
        apfs_btree_ctx_t cat_bt;
        apfs_cat_make_ctx(vol, &cat_bt);
        fsck_cat_ctx_t fcat = { vol, out_report, false };
        rc = apfs_btree_scan(&cat_bt, NULL, 0, fsck_cat_cb, &fcat);
        if (rc != APFS_OK || !fcat.has_root_inode) {
            out_report->errors++;
            out_report->catalog_ok = false;
        } else if (out_report->errors > err_before) {
            out_report->catalog_ok = false;
        }

        /* Verify extentref_tree */
        if (vol->extentref_tree_oid != 0) {
            err_before = out_report->errors;
            apfs_btree_ctx_t ext_bt;
            apfs_extref_make_ctx(vol, &ext_bt);
            fsck_extref_ctx_t fext = { vol, out_report };
            rc = apfs_btree_scan(&ext_bt, NULL, 0, fsck_extref_cb, &fext);
            if (rc != APFS_OK || out_report->errors > err_before) {
                if (rc != APFS_OK) out_report->errors++;
                out_report->extentref_ok = false;
            }
        }

        /* Verify snap_meta_tree */
        if (vol->snap_meta_tree_oid != 0) {
            err_before = out_report->errors;
            apfs_btree_ctx_t sm_bt;
            apfs_snapmeta_make_ctx(vol, &sm_bt);
            fsck_snap_ctx_t fsnap = { out_report, 0 };
            rc = apfs_btree_scan(&sm_bt, NULL, 0, fsck_snap_cb, &fsnap);
            if (rc != APFS_OK || out_report->errors > err_before) {
                if (rc != APFS_OK) out_report->errors++;
                out_report->snapshots_ok = false;
            }
        }

        apfs_volume_close(vol);
    }

    apfs_container_close(nx);
    return (out_report->errors == 0) ? APFS_OK : APFS_ERR_CORRUPT;
}

int apfs_fsck_repair(const apfs_ops_t *ops, uint64_t part_offset,
                     apfs_fsck_report_t *out_report) {
    if (!ops || !out_report) return APFS_ERR_INVAL;
    int rc = apfs_fsck_verify(ops, part_offset, out_report);
    if (rc == APFS_OK) return APFS_OK;

    /* Repairable pass: reconcile spaceman free counts if container opens cleanly */
    apfs_container_t *nx = NULL;
    if (apfs_container_open(ops, part_offset, false, &nx) == APFS_OK) {
        bool changed = false;
        uint64_t total_free = 0;
        for (uint32_t ci = 0; ci < nx->sm.chunk_count; ci++) {
            apfs_chunk_state_t *cs = &nx->sm.chunks[ci];
            uint32_t used = 0;
            for (uint32_t b = 0; b < cs->block_count; b++) {
                if (apfs_sm_is_block_allocated(nx, cs->start_block + b)) used++;
            }
            uint32_t actual_free = cs->block_count - used;
            if (cs->free_count != actual_free) {
                cs->free_count = actual_free;
                cs->dirty = true;
                changed = true;
                out_report->repaired++;
            }
            total_free += actual_free;
        }
        if (nx->sm.free_blocks != total_free) {
            nx->sm.free_blocks = total_free;
            nx->sm.dirty = true;
            changed = true;
            out_report->repaired++;
        }
        if (changed) {
            (void)apfs_container_commit(nx);
        }
        apfs_container_close(nx);
    }

    return apfs_fsck_verify(ops, part_offset, out_report);
}
