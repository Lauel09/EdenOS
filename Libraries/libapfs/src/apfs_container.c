/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * APFS Container (NXSB) formatter, checkpoint ring discovery/mount,
 * volume (APSB) creation, and two-barrier crash-consistent COW commit engine.
 */

#include "apfs_internal.h"

/* =========================================================================
 * Helper: Write Initial Empty Free Queue B-Tree Root (Ephemeral)
 * ========================================================================= */

static void init_empty_fq_root(uint8_t *blk, uint32_t bs, uint64_t oid, uint64_t xid) {
    apfs_memset(blk, 0, bs);
    apfs_wr_le64(blk + 8,  oid);
    apfs_wr_le64(blk + 16, xid);
    apfs_wr_le32(blk + 24, APFS_OBJ_EPHEMERAL | APFS_OBJECT_TYPE_BTREE);
    apfs_wr_le32(blk + 28, APFS_OBJECT_TYPE_SPACEMAN_FREE_QUEUE);

    uint16_t nflags = APFS_BTNODE_ROOT | APFS_BTNODE_LEAF | APFS_BTNODE_FIXED_KV_SIZE;
    uint32_t val_end = bs - (uint32_t)sizeof(btree_info_t);
    uint32_t avail = val_end - (uint32_t)sizeof(btree_node_phys_t);
    uint32_t toc_len = ((avail / (4U + 16U + 8U)) * 4U + 63U) & ~63U;
    uint32_t free_len = avail - toc_len;

    apfs_wr_le16(blk + 32, nflags);
    apfs_wr_le16(blk + 34, 0);
    apfs_wr_le32(blk + 36, 0);
    apfs_wr_le16(blk + 40, 0);
    apfs_wr_le16(blk + 42, (uint16_t)toc_len);
    apfs_wr_le16(blk + 44, 0);
    apfs_wr_le16(blk + 46, (uint16_t)free_len);
    apfs_wr_le16(blk + 48, 0xFFFFU);
    apfs_wr_le16(blk + 50, 0);
    apfs_wr_le16(blk + 52, 0xFFFFU);
    apfs_wr_le16(blk + 54, 0);

    uint8_t *bi = blk + val_end;
    apfs_wr_le32(bi + 0,  APFS_BTREE_EPHEMERAL | APFS_BTREE_ALLOW_GHOSTS | APFS_BTREE_SEQUENTIAL_INSERT);
    apfs_wr_le32(bi + 4,  bs);
    apfs_wr_le32(bi + 8,  16); /* spaceman_free_queue_key_t */
    apfs_wr_le32(bi + 12, 8);  /* spaceman_free_queue_val_t (uint64_t count) */
    apfs_wr_le32(bi + 16, 0);
    apfs_wr_le32(bi + 20, 0);
    apfs_wr_le64(bi + 24, 0);
    apfs_wr_le64(bi + 32, 1);
}

typedef struct {
    uint64_t paddr;
    uint64_t count;
} fq_run_t;

static uint64_t build_fq_runs(apfs_container_t *nx, fq_run_t *runs, uint32_t max_runs, uint32_t *out_nruns) {
    *out_nruns = 0;
    size_t n = nx->sm.pending_count;
    if (n == 0) return 0;

    /* Collect pending frees into runs[], sort by paddr (insertion sort), coalesce adjacent */
    uint32_t cnt = 0;
    for (size_t i = 0; i < n && cnt < max_runs; i++) {
        uint64_t pa  = nx->sm.pending_frees[i].paddr;
        uint64_t len = nx->sm.pending_frees[i].count;
        if (pa == 0 || len == 0) continue;
        if (pa >= nx->sm.ip_base && pa < nx->sm.ip_base + nx->sm.ip_block_count) continue;
        uint32_t pos = cnt;
        while (pos > 0 && runs[pos - 1].paddr > pa) {
            runs[pos] = runs[pos - 1];
            pos--;
        }
        runs[pos].paddr = pa;
        runs[pos].count = len;
        cnt++;
    }
    uint32_t out = 0;
    uint64_t total_blks = 0;
    for (uint32_t i = 0; i < cnt; i++) {
        if (out > 0 && runs[out - 1].paddr + runs[out - 1].count >= runs[i].paddr) {
            uint64_t end_prev = runs[out - 1].paddr + runs[out - 1].count;
            uint64_t end_cur  = runs[i].paddr + runs[i].count;
            if (end_cur > end_prev) {
                total_blks += (end_cur - end_prev);
                runs[out - 1].count = end_cur - runs[out - 1].paddr;
            }
        } else {
            runs[out++] = runs[i];
            total_blks += runs[i].count;
        }
    }
    *out_nruns = out;
    return total_blks;
}

static void init_fq_root_with_runs(uint8_t *blk, uint32_t bs, uint64_t oid, uint64_t xid,
                                   const fq_run_t *runs, uint32_t nruns) {
    init_empty_fq_root(blk, bs, oid, xid);
    if (nruns == 0) return;

    uint32_t val_end = bs - (uint32_t)sizeof(btree_info_t);
    uint32_t avail   = val_end - (uint32_t)sizeof(btree_node_phys_t);
    uint32_t toc_len = ((avail / (4U + 16U + 8U)) * 4U + 63U) & ~63U;
    uint32_t max_entries = (avail - toc_len) / 24U;
    if (toc_len / 4U < max_entries) max_entries = toc_len / 4U;
    if (nruns > max_entries) nruns = max_entries;

    uint32_t toc_base = (uint32_t)sizeof(btree_node_phys_t);
    uint32_t key_base = toc_base + toc_len;
    uint32_t k_off = 0;
    uint32_t v_off = 0;

    for (uint32_t i = 0; i < nruns; i++) {
        apfs_wr_le64(blk + key_base + k_off + 0, xid);
        apfs_wr_le64(blk + key_base + k_off + 8, runs[i].paddr);
        uint16_t rec_voff;
        if (runs[i].count == 1ULL) {
            rec_voff = 0xFFFFU;
        } else {
            v_off += 8U;
            apfs_wr_le64(blk + (val_end - v_off), runs[i].count);
            rec_voff = (uint16_t)v_off;
        }
        apfs_wr_le16(blk + toc_base + i * 4U + 0, (uint16_t)k_off);
        apfs_wr_le16(blk + toc_base + i * 4U + 2, rec_voff);
        k_off += 16U;
    }
    uint32_t free_len = (val_end - key_base) - k_off - v_off;
    apfs_wr_le32(blk + 36, nruns);
    apfs_wr_le16(blk + 44, (uint16_t)k_off);
    apfs_wr_le16(blk + 46, (uint16_t)free_len);

    uint8_t *bi = blk + val_end;
    apfs_wr_le32(bi + 16, 16U);
    apfs_wr_le32(bi + 20, v_off > 0 ? 8U : 0U);
    apfs_wr_le64(bi + 24, nruns);
}

static void init_empty_reaper(uint8_t *blk, uint32_t bs, uint64_t oid, uint64_t xid) {
    apfs_memset(blk, 0, bs);
    apfs_wr_le64(blk + 8,  oid);
    apfs_wr_le64(blk + 16, xid);
    apfs_wr_le32(blk + 24, APFS_OBJ_EPHEMERAL | APFS_OBJECT_TYPE_NX_REAPER);
    apfs_wr_le32(blk + 28, 0);
    apfs_wr_le64(blk + 32, 1); /* nr_next_reap_id */
    apfs_wr_le32(blk + 64, 1); /* NRB_FLAG_READY = 0x1 */
}

static inline void raw_bm_set(uint8_t *bm, uint32_t bit) {
    bm[bit >> 3] |= (uint8_t)(1U << (bit & 7U));
}

/* =========================================================================
 * Format a Clean APFS Container (Compatible with Real macOS fsck_apfs -n)
 * ========================================================================= */

int apfs_format_container(const apfs_ops_t *ops,
                          const apfs_format_container_opts_t *opts) {
    if (!ops || !ops->read || !ops->write || !ops->alloc || !ops->free || !opts) {
        return APFS_ERR_INVAL;
    }

    uint32_t bs = opts->block_size ? opts->block_size : APFS_DEFAULT_BLOCK_SIZE;
    if (bs < 4096U || bs > 65536U || (bs & (bs - 1U)) != 0) return APFS_ERR_INVAL;
    uint64_t bcnt = opts->block_count;
    if (bcnt < 256ULL) return APFS_ERR_NOSPC;
    uint64_t part_off = opts->part_offset;

    uint32_t blocks_per_chunk = bs * 8U; /* 32768 blocks = 128 MiB per 4 KiB chunk */
    uint32_t chunks_per_cib   = (bs - (uint32_t)sizeof(chunk_info_block_t)) / (uint32_t)sizeof(chunk_info_t);
    uint32_t cibs_per_cab     = (bs - (uint32_t)sizeof(cib_addr_block_t)) / 8U;
    uint64_t chunk_count      = (bcnt + blocks_per_chunk - 1ULL) / blocks_per_chunk;
    uint32_t cib_count        = (uint32_t)((chunk_count + chunks_per_cib - 1ULL) / chunks_per_cib);
    if (chunk_count > 64 || cib_count > 8) return APFS_ERR_RANGE;

    /* Layout:
     *   0                    : NXSB backup copy
     *   1 .. 1+xp_desc-1     : Checkpoint Descriptor Area (xp_desc_blocks = 16)
     *   17 .. 17+xp_data-1   : Checkpoint Data Area (xp_data_blocks = 64)
     *   81                   : IP bitmap ring (ip_bm_block_count = 16 blocks)
     *   97 .. 97+ip_blks-1   : Internal Pool (ip_block_count = 64 blocks: holds CIBs & chunk bitmaps)
     *   161                  : Container omap_phys_t
     *   162                  : Container OMAP B-tree root
     */
    const uint64_t xp_desc_base   = 1ULL;
    const uint32_t xp_desc_blocks = 16U;
    const uint64_t xp_data_base   = xp_desc_base + xp_desc_blocks; /* 17 */
    const uint32_t xp_data_blocks = 64U;
    const uint64_t ip_bm_base     = xp_data_base + xp_data_blocks; /* 81 */
    const uint32_t ip_bm_blocks   = 16U;
    const uint64_t ip_base        = ip_bm_base + ip_bm_blocks;     /* 97 */
    const uint64_t ip_block_count = 3ULL * (chunk_count + (uint64_t)cib_count);
    const uint64_t nx_omap_pa     = ip_base + ip_block_count;
    const uint64_t nx_omap_root   = nx_omap_pa + 1ULL;
    const uint64_t first_free_blk = nx_omap_root + 1ULL;

    if (first_free_blk + 16ULL > bcnt) return APFS_ERR_NOSPC;

    uint8_t *blk = (uint8_t *)apfs_zalloc(ops, bs);
    if (!blk) return APFS_ERR_NOMEM;

    const uint64_t init_xid     = 1ULL;
    const uint64_t sm_oid       = 1024ULL;
    const uint64_t reaper_oid   = 1025ULL;
    const uint64_t fq_ip_oid    = 1026ULL;
    const uint64_t fq_main_oid  = 1027ULL;
    const uint64_t next_oid     = 1028ULL;

    int rc = APFS_OK;

    /* Zero descriptor & data rings + IP bitmap ring */
    for (uint64_t p = xp_desc_base; p < first_free_blk; p++) {
        rc = apfs_write_raw_block(ops, part_off, bs, p, blk);
        if (rc != APFS_OK) goto out;
    }

    /* 1. Write chunk bitmaps & CIBs into Internal Pool [ip_base ..) */
    uint8_t *ip_bm = (uint8_t *)apfs_zalloc(ops, bs);
    if (!ip_bm) { rc = APFS_ERR_NOMEM; goto out; }

    uint64_t ip_cursor = 0;
    uint64_t bm_paddrs[64];
    uint32_t chunk_free[64];
    uint64_t total_free = 0;

    for (uint64_t c = 0; c < chunk_count; c++) {
        uint64_t c_start = c * (uint64_t)blocks_per_chunk;
        uint32_t c_blks  = (uint32_t)((c_start + blocks_per_chunk <= bcnt)
                                      ? blocks_per_chunk : (bcnt - c_start));
        uint32_t used = 0;
        apfs_memset(blk, 0, bs);
        if (c == 0) {
            /* Mark [0 .. first_free_blk) allocated */
            for (uint64_t b = 0; b < first_free_blk && b < c_blks; b++) {
                raw_bm_set(blk, (uint32_t)b);
                used++;
            }
        }
        uint64_t bm_pa = ip_base + ip_cursor;
        raw_bm_set(ip_bm, (uint32_t)ip_cursor);
        ip_cursor++;

        rc = apfs_write_raw_block(ops, part_off, bs, bm_pa, blk);
        if (rc != APFS_OK) { apfs_free(ops, ip_bm); goto out; }
        bm_paddrs[c]  = bm_pa;
        chunk_free[c] = c_blks - used;
        total_free   += chunk_free[c];
    }

    uint64_t cib_paddrs[8];
    uint64_t c_pos = 0;
    for (uint32_t ci = 0; ci < cib_count; ci++) {
        uint64_t cib_pa = ip_base + ip_cursor;
        raw_bm_set(ip_bm, (uint32_t)ip_cursor);
        ip_cursor++;
        cib_paddrs[ci] = cib_pa;

        uint32_t cnt = (uint32_t)((chunk_count - c_pos > chunks_per_cib)
                                  ? chunks_per_cib : (chunk_count - c_pos));
        apfs_memset(blk, 0, bs);
        apfs_wr_le64(blk + 8,  cib_pa);
        apfs_wr_le64(blk + 16, init_xid);
        apfs_wr_le32(blk + 24, APFS_OBJ_PHYSICAL | APFS_OBJECT_TYPE_SPACEMAN_CIB);
        apfs_wr_le32(blk + 28, 0);
        apfs_wr_le32(blk + 32, ci);
        apfs_wr_le32(blk + 36, cnt);
        for (uint32_t j = 0; j < cnt; j++) {
            size_t off = 40U + (size_t)j * sizeof(chunk_info_t);
            uint64_t c_start = c_pos * (uint64_t)blocks_per_chunk;
            uint32_t c_blks  = (uint32_t)((c_start + blocks_per_chunk <= bcnt)
                                          ? blocks_per_chunk : (bcnt - c_start));
            apfs_wr_le64(blk + off + 0,  init_xid);
            apfs_wr_le64(blk + off + 8,  c_start);
            apfs_wr_le32(blk + off + 16, c_blks);
            apfs_wr_le32(blk + off + 20, chunk_free[c_pos]);
            apfs_wr_le64(blk + off + 24, bm_paddrs[c_pos]);
            c_pos++;
        }
        rc = apfs_write_obj_block(ops, part_off, bs, cib_pa, blk);
        if (rc != APFS_OK) { apfs_free(ops, ip_bm); goto out; }
    }

    /* Write IP bitmap block 0 */
    rc = apfs_write_raw_block(ops, part_off, bs, ip_bm_base, ip_bm);
    apfs_free(ops, ip_bm);
    if (rc != APFS_OK) goto out;

    /* 2. Write ephemeral checkpoint data objects into xp_data[0..3]:
     *    slot 0: spaceman_phys_t
     *    slot 1: nx_reaper_phys_t
     *    slot 2: fq_ip B-tree root
     *    slot 3: fq_main B-tree root
     */
    const uint64_t sm_pa      = xp_data_base + 0ULL;
    const uint64_t reaper_pa  = xp_data_base + 1ULL;
    const uint64_t fq_ip_pa   = xp_data_base + 2ULL;
    const uint64_t fq_main_pa = xp_data_base + 3ULL;

    /* spaceman_phys_t */
    apfs_memset(blk, 0, bs);
    apfs_wr_le64(blk + 8,  sm_oid);
    apfs_wr_le64(blk + 16, init_xid);
    apfs_wr_le32(blk + 24, APFS_OBJ_EPHEMERAL | APFS_OBJECT_TYPE_SPACEMAN);
    apfs_wr_le32(blk + 28, 0);
    apfs_wr_le32(blk + 32, bs);
    apfs_wr_le32(blk + 36, blocks_per_chunk);
    apfs_wr_le32(blk + 40, chunks_per_cib);
    apfs_wr_le32(blk + 44, cibs_per_cab);

    /* sm_dev[0] @ 48 */
    uint32_t sm_struct_sz = (uint32_t)sizeof(spaceman_phys_t); /* 2520 */
    uint32_t xid_off      = sm_struct_sz;                      /* 2520 (1 * 8 bytes) */
    uint32_t bm_off       = xid_off + 8U;                      /* 2528 (1 * 2 bytes, 8B-aligned) */
    uint32_t fn_off       = bm_off + 8U;                       /* 2536 (ip_bm_blocks * 2 bytes) */
    uint32_t cib_addr_off = (fn_off + ip_bm_blocks * 2U + 7U) & ~7U; /* 2568 */

    apfs_wr_le64(blk + 48 + 0,  bcnt);
    apfs_wr_le64(blk + 48 + 8,  chunk_count);
    apfs_wr_le32(blk + 48 + 16, cib_count);
    apfs_wr_le32(blk + 48 + 20, 0); /* cab_count */
    apfs_wr_le64(blk + 48 + 24, total_free);
    apfs_wr_le32(blk + 48 + 32, cib_addr_off);

    apfs_wr_le32(blk + 144, APFS_SM_FLAG_VERSIONED);
    apfs_wr_le32(blk + 148, 16U); /* ip_bm_tx_multiplier */
    apfs_wr_le64(blk + 152, ip_block_count);
    apfs_wr_le32(blk + 160, 1U);  /* ip_bm_size_in_blocks */
    apfs_wr_le32(blk + 164, ip_bm_blocks);
    apfs_wr_le64(blk + 168, ip_bm_base);
    apfs_wr_le64(blk + 176, ip_base);

    /* sm_fq[0] (IP) @ 200, sm_fq[1] (MAIN) @ 240 */
    apfs_wr_le64(blk + 200 + 8,  fq_ip_oid);
    apfs_wr_le16(blk + 200 + 24, 16);
    apfs_wr_le64(blk + 240 + 8,  fq_main_oid);
    apfs_wr_le16(blk + 240 + 24, 16);

    apfs_wr_le16(blk + 320, 1); /* ip_bm_free_head (slot 0 is active) */
    apfs_wr_le16(blk + 322, (uint16_t)(ip_bm_blocks - 1U)); /* ip_bm_free_tail */
    apfs_wr_le32(blk + 324, xid_off);
    apfs_wr_le32(blk + 328, bm_off);
    apfs_wr_le32(blk + 332, fn_off);
    apfs_wr_le32(blk + 336, 1U); /* sm_version */
    apfs_wr_le32(blk + 340, sm_struct_sz);

    /* Initialize ip_bm_xid[0] = init_xid, ip_bm_free_next ring */
    apfs_wr_le64(blk + xid_off, init_xid);
    apfs_wr_le16(blk + bm_off, 0);
    for (uint32_t i = 0; i < ip_bm_blocks; i++) {
        uint16_t nxt = (i == 0 || i + 1 == ip_bm_blocks) ? 0xFFFFU : (uint16_t)(i + 1U);
        apfs_wr_le16(blk + fn_off + i * 2U, nxt);
    }
    for (uint32_t i = 0; i < cib_count; i++) {
        apfs_wr_le64(blk + cib_addr_off + i * 8U, cib_paddrs[i]);
    }
    rc = apfs_write_obj_block(ops, part_off, bs, sm_pa, blk);
    if (rc != APFS_OK) goto out;

    /* nx_reaper_phys_t */
    init_empty_reaper(blk, bs, reaper_oid, init_xid);
    rc = apfs_write_obj_block(ops, part_off, bs, reaper_pa, blk);
    if (rc != APFS_OK) goto out;

    /* fq_ip & fq_main empty B-tree roots */
    init_empty_fq_root(blk, bs, fq_ip_oid, init_xid);
    rc = apfs_write_obj_block(ops, part_off, bs, fq_ip_pa, blk);
    if (rc != APFS_OK) goto out;

    init_empty_fq_root(blk, bs, fq_main_oid, init_xid);
    rc = apfs_write_obj_block(ops, part_off, bs, fq_main_pa, blk);
    if (rc != APFS_OK) goto out;

    /* 3. Write Container OMAP B-tree root & omap_phys_t */
    apfs_container_t dummy_nx;
    apfs_memset(&dummy_nx, 0, sizeof(dummy_nx));
    dummy_nx.block_size = bs;
    apfs_btree_init_empty_root(&dummy_nx, nx_omap_root, init_xid,
                               APFS_OBJ_PHYSICAL, APFS_OBJECT_TYPE_OMAP,
                               APFS_BTREE_PHYSICAL | APFS_BTREE_SEQUENTIAL_INSERT,
                               sizeof(omap_key_t), sizeof(omap_val_t), blk);
    rc = apfs_write_obj_block(ops, part_off, bs, nx_omap_root, blk);
    if (rc != APFS_OK) goto out;

    apfs_memset(blk, 0, bs);
    apfs_wr_le64(blk + 8,  nx_omap_pa);
    apfs_wr_le64(blk + 16, init_xid);
    apfs_wr_le32(blk + 24, APFS_OBJ_PHYSICAL | APFS_OBJECT_TYPE_OMAP);
    apfs_wr_le32(blk + 28, 0);
    apfs_wr_le32(blk + 32, APFS_OMAP_MANUALLY_MANAGED);
    apfs_wr_le32(blk + 40, APFS_OBJ_PHYSICAL | APFS_OBJECT_TYPE_BTREE);
    apfs_wr_le32(blk + 44, APFS_OBJ_PHYSICAL | APFS_OBJECT_TYPE_BTREE);
    apfs_wr_le64(blk + 48, nx_omap_root);
    rc = apfs_write_obj_block(ops, part_off, bs, nx_omap_pa, blk);
    if (rc != APFS_OK) goto out;

    /* Barrier 1 before writing checkpoint descriptor */
    if (ops->flush) {
        if (ops->flush(ops->user_ctx) != 0) { rc = APFS_ERR_IO; goto out; }
    }

    /* 4. Write checkpoint_map_phys_t at xp_desc_base + 0 */
    apfs_memset(blk, 0, bs);
    apfs_wr_le64(blk + 8,  xp_desc_base);
    apfs_wr_le64(blk + 16, init_xid);
    apfs_wr_le32(blk + 24, APFS_OBJ_PHYSICAL | APFS_OBJECT_TYPE_CHECKPOINT_MAP);
    apfs_wr_le32(blk + 28, 0);
    apfs_wr_le32(blk + 32, APFS_CHECKPOINT_MAP_LAST);
    apfs_wr_le32(blk + 36, 4U); /* 4 mappings */

    struct { uint32_t type; uint32_t sub; uint64_t oid; uint64_t pa; } maps[4] = {
        { APFS_OBJ_EPHEMERAL | APFS_OBJECT_TYPE_SPACEMAN, 0, sm_oid, sm_pa },
        { APFS_OBJ_EPHEMERAL | APFS_OBJECT_TYPE_NX_REAPER, 0, reaper_oid, reaper_pa },
        { APFS_OBJ_EPHEMERAL | APFS_OBJECT_TYPE_BTREE, APFS_OBJECT_TYPE_SPACEMAN_FREE_QUEUE, fq_ip_oid, fq_ip_pa },
        { APFS_OBJ_EPHEMERAL | APFS_OBJECT_TYPE_BTREE, APFS_OBJECT_TYPE_SPACEMAN_FREE_QUEUE, fq_main_oid, fq_main_pa }
    };
    for (int i = 0; i < 4; i++) {
        size_t off = 40U + (size_t)i * sizeof(checkpoint_mapping_t);
        apfs_wr_le32(blk + off + 0,  maps[i].type);
        apfs_wr_le32(blk + off + 4,  maps[i].sub);
        apfs_wr_le32(blk + off + 8,  bs);
        apfs_wr_le32(blk + off + 12, 0);
        apfs_wr_le64(blk + off + 16, 0);
        apfs_wr_le64(blk + off + 24, maps[i].oid);
        apfs_wr_le64(blk + off + 32, maps[i].pa);
    }
    rc = apfs_write_obj_block(ops, part_off, bs, xp_desc_base, blk);
    if (rc != APFS_OK) goto out;

    /* 5. Write NXSB at xp_desc_base + 1 AND block 0 */
    apfs_memset(blk, 0, bs);
    apfs_wr_le64(blk + 8,  APFS_NX_OID_SUPERBLOCK);
    apfs_wr_le64(blk + 16, init_xid);
    apfs_wr_le32(blk + 24, APFS_OBJ_EPHEMERAL | APFS_OBJECT_TYPE_NX_SUPERBLOCK);
    apfs_wr_le32(blk + 28, 0);
    apfs_wr_le32(blk + 32, APFS_NX_MAGIC);
    apfs_wr_le32(blk + 36, bs);
    apfs_wr_le64(blk + 40, bcnt);
    apfs_wr_le64(blk + 48, 0);
    apfs_wr_le64(blk + 56, 0);
    apfs_wr_le64(blk + 64, APFS_NX_INCOMPAT_VERSION2);
    apfs_uuid_t nx_uuid;
    apfs_gen_uuid(ops, nx_uuid, bcnt);
    apfs_memcpy(blk + 72, nx_uuid, 16);
    apfs_wr_le64(blk + 88,  next_oid);
    apfs_wr_le64(blk + 96,  init_xid + 1ULL);
    apfs_wr_le32(blk + 104, xp_desc_blocks);
    apfs_wr_le32(blk + 108, xp_data_blocks);
    apfs_wr_le64(blk + 112, xp_desc_base);
    apfs_wr_le64(blk + 120, xp_data_base);
    apfs_wr_le32(blk + 128, 2U); /* xp_desc_next */
    apfs_wr_le32(blk + 132, 4U); /* xp_data_next */
    apfs_wr_le32(blk + 136, 0U); /* xp_desc_index */
    apfs_wr_le32(blk + 140, 2U); /* xp_desc_len (cpm + nxsb) */
    apfs_wr_le32(blk + 144, 0U); /* xp_data_index */
    apfs_wr_le32(blk + 148, 4U); /* xp_data_len */
    apfs_wr_le64(blk + 152, sm_oid);
    apfs_wr_le64(blk + 160, nx_omap_pa);
    apfs_wr_le64(blk + 168, reaper_oid);
    apfs_wr_le32(blk + 180, APFS_NX_MAX_FILE_SYSTEMS);
    /* nx_ephemeral_info[0] @ 1312: version=1, structs_per_fs=4, min_blk_count=1 */
    apfs_wr_le64(blk + 1312, 0x0000000100040001ULL);

    rc = apfs_write_obj_block(ops, part_off, bs, xp_desc_base + 1ULL, blk);
    if (rc != APFS_OK) goto out;
    rc = apfs_write_obj_block(ops, part_off, bs, 0ULL, blk);
    if (rc != APFS_OK) goto out;

    /* Barrier 2 */
    if (ops->flush) {
        if (ops->flush(ops->user_ctx) != 0) { rc = APFS_ERR_IO; goto out; }
    }

out:
    apfs_free(ops, blk);
    return rc;
}

/* =========================================================================
 * Open Container: Scan Checkpoint Descriptor Ring for Highest Valid XID
 * ========================================================================= */

static bool find_ephemeral_in_cpm(const apfs_ops_t *ops, uint64_t part_off,
                                  uint32_t bs, uint64_t xp_desc_base,
                                  uint32_t xp_desc_blocks, uint32_t desc_idx,
                                  uint32_t desc_len, uint64_t want_xid,
                                  uint64_t sm_oid, uint64_t reaper_oid,
                                  uint64_t *out_sm_pa, uint64_t *out_reaper_pa,
                                  uint64_t *out_fq_ip_pa, uint64_t *out_fq_main_pa) {
    uint8_t *cpm = (uint8_t *)apfs_zalloc(ops, bs);
    if (!cpm) return false;

    uint64_t sm_pa = 0, rp_pa = 0, fqi_pa = 0, fqm_pa = 0;
    bool saw_last = false;

    for (uint32_t i = 0; i + 1U < desc_len && i < xp_desc_blocks; i++) {
        uint32_t slot = (desc_idx + i) % xp_desc_blocks;
        if (apfs_read_obj_block(ops, part_off, bs, xp_desc_base + slot, cpm) != APFS_OK) {
            apfs_free(ops, cpm);
            return false;
        }
        uint32_t otype = apfs_rd_le32(cpm + 24) & APFS_OBJECT_TYPE_MASK;
        uint64_t cxid  = apfs_rd_le64(cpm + 16);
        if (otype != APFS_OBJECT_TYPE_CHECKPOINT_MAP || cxid != want_xid) {
            apfs_free(ops, cpm);
            return false;
        }
        uint32_t cflags = apfs_rd_le32(cpm + 32);
        uint32_t ccnt   = apfs_rd_le32(cpm + 36);
        if (40U + ccnt * sizeof(checkpoint_mapping_t) > bs) {
            apfs_free(ops, cpm);
            return false;
        }
        for (uint32_t j = 0; j < ccnt; j++) {
            size_t off = 40U + (size_t)j * sizeof(checkpoint_mapping_t);
            uint32_t msub = apfs_rd_le32(cpm + off + 4);
            uint64_t moid = apfs_rd_le64(cpm + off + 24);
            uint64_t mpa  = apfs_rd_le64(cpm + off + 32);
            if (moid == sm_oid) sm_pa = mpa;
            else if (moid == reaper_oid) rp_pa = mpa;
            else if (msub == APFS_OBJECT_TYPE_SPACEMAN_FREE_QUEUE) {
                if (fqi_pa == 0) fqi_pa = mpa;
                else if (fqm_pa == 0) fqm_pa = mpa;
            }
        }
        if (cflags & APFS_CHECKPOINT_MAP_LAST) {
            saw_last = true;
            break;
        }
    }

    apfs_free(ops, cpm);
    if (!saw_last || sm_pa == 0) return false;
    if (out_sm_pa)      *out_sm_pa      = sm_pa;
    if (out_reaper_pa)  *out_reaper_pa  = rp_pa;
    if (out_fq_ip_pa)   *out_fq_ip_pa   = fqi_pa;
    if (out_fq_main_pa) *out_fq_main_pa = fqm_pa;
    return true;
}

int apfs_container_open(const apfs_ops_t *ops,
                        uint64_t part_offset,
                        bool read_only,
                        apfs_container_t **out_nx) {
    if (!ops || !ops->read || !ops->alloc || !ops->free || !out_nx) {
        return APFS_ERR_INVAL;
    }
    *out_nx = NULL;

    /* Probe block 0 to get block_size */
    uint8_t *hdr = (uint8_t *)apfs_zalloc(ops, APFS_DEFAULT_BLOCK_SIZE);
    if (!hdr) return APFS_ERR_NOMEM;

    int rc = apfs_read_raw_block(ops, part_offset, APFS_DEFAULT_BLOCK_SIZE, 0, hdr);
    if (rc != APFS_OK) { apfs_free(ops, hdr); return rc; }

    if (apfs_rd_le32(hdr + 32) != APFS_NX_MAGIC) {
        apfs_free(ops, hdr);
        return APFS_ERR_CORRUPT;
    }
    uint32_t bs = apfs_rd_le32(hdr + 36);
    apfs_free(ops, hdr);
    if (bs < 4096U || bs > 65536U || (bs & (bs - 1U)) != 0) {
        return APFS_ERR_CORRUPT;
    }

    apfs_container_t *nx = (apfs_container_t *)apfs_zalloc(ops, sizeof(apfs_container_t));
    if (!nx) return APFS_ERR_NOMEM;
    nx->ops         = *ops;
    nx->part_offset = part_offset;
    nx->block_size  = bs;
    nx->read_only   = read_only;
    nx->nxsb_blk    = (uint8_t *)apfs_zalloc(ops, bs);
    if (!nx->nxsb_blk) { apfs_free(ops, nx); return APFS_ERR_NOMEM; }

    /* Read block 0 with mandatory Fletcher-64 verification */
    rc = apfs_read_obj_block(ops, part_offset, bs, 0, nx->nxsb_blk);
    if (rc != APFS_OK) { apfs_container_close(nx); return rc; }

    uint64_t best_xid    = 0;
    uint64_t best_sm_pa  = 0;
    uint64_t best_rp_pa  = 0;
    uint64_t best_fqi_pa = 0;
    uint64_t best_fqm_pa = 0;
    bool     have_best   = false;

    uint32_t desc_blks = apfs_rd_le32(nx->nxsb_blk + 104);
    uint64_t desc_base = apfs_rd_le64(nx->nxsb_blk + 112);

    /* Validate block 0 as fallback candidate */
    {
        uint64_t x0   = apfs_rd_le64(nx->nxsb_blk + 16);
        uint32_t di   = apfs_rd_le32(nx->nxsb_blk + 136);
        uint32_t dl   = apfs_rd_le32(nx->nxsb_blk + 140);
        uint64_t smid = apfs_rd_le64(nx->nxsb_blk + 152);
        uint64_t rpid = apfs_rd_le64(nx->nxsb_blk + 168);
        if ((desc_blks & 0x80000000U) == 0 && desc_blks > 0 && desc_blks <= 4096U &&
            find_ephemeral_in_cpm(ops, part_offset, bs, desc_base, desc_blks,
                                  di, dl, x0, smid, rpid,
                                  &best_sm_pa, &best_rp_pa, &best_fqi_pa, &best_fqm_pa)) {
            best_xid  = x0;
            have_best = true;
        }
    }

    /* Scan entire checkpoint descriptor ring for highest valid XID */
    if ((desc_blks & 0x80000000U) == 0 && desc_blks > 0 && desc_blks <= 4096U && desc_base > 0) {
        uint8_t *cand = (uint8_t *)apfs_zalloc(ops, bs);
        if (!cand) { apfs_container_close(nx); return APFS_ERR_NOMEM; }

        for (uint32_t i = 0; i < desc_blks; i++) {
            if (apfs_read_obj_block(ops, part_offset, bs, desc_base + i, cand) != APFS_OK) {
                continue;
            }
            if (apfs_rd_le32(cand + 32) != APFS_NX_MAGIC) continue;
            uint32_t otype = apfs_rd_le32(cand + 24) & APFS_OBJECT_TYPE_MASK;
            if (otype != APFS_OBJECT_TYPE_NX_SUPERBLOCK) continue;

            uint64_t cxid = apfs_rd_le64(cand + 16);
            if (have_best && cxid <= best_xid) continue;

            uint32_t di   = apfs_rd_le32(cand + 136);
            uint32_t dl   = apfs_rd_le32(cand + 140);
            uint64_t smid = apfs_rd_le64(cand + 152);
            uint64_t rpid = apfs_rd_le64(cand + 168);
            uint64_t sm_pa = 0, rp_pa = 0, fqi_pa = 0, fqm_pa = 0;

            if (find_ephemeral_in_cpm(ops, part_offset, bs, desc_base, desc_blks,
                                      di, dl, cxid, smid, rpid,
                                      &sm_pa, &rp_pa, &fqi_pa, &fqm_pa)) {
                /* Also verify spaceman block itself passes checksum */
                uint8_t *sm_chk = (uint8_t *)apfs_zalloc(ops, bs);
                if (sm_chk) {
                    bool sm_ok = (apfs_read_obj_block(ops, part_offset, bs, sm_pa, sm_chk) == APFS_OK);
                    apfs_free(ops, sm_chk);
                    if (sm_ok) {
                        best_xid    = cxid;
                        best_sm_pa  = sm_pa;
                        best_rp_pa  = rp_pa;
                        best_fqi_pa = fqi_pa;
                        best_fqm_pa = fqm_pa;
                        have_best   = true;
                        apfs_memcpy(nx->nxsb_blk, cand, bs);
                    }
                }
            }
        }
        apfs_free(ops, cand);
    }

    if (!have_best) {
        apfs_container_close(nx);
        return APFS_ERR_CORRUPT;
    }

    /* Parse winning NXSB */
    nx->xid              = apfs_rd_le64(nx->nxsb_blk + 16);
    nx->block_count      = apfs_rd_le64(nx->nxsb_blk + 40);
    apfs_memcpy(nx->uuid, nx->nxsb_blk + 72, 16);
    nx->next_oid         = apfs_rd_le64(nx->nxsb_blk + 88);
    nx->next_xid         = apfs_rd_le64(nx->nxsb_blk + 96);
    if (nx->next_xid <= nx->xid) nx->next_xid = nx->xid + 1ULL;
    nx->xp_desc_blocks   = apfs_rd_le32(nx->nxsb_blk + 104);
    nx->xp_data_blocks   = apfs_rd_le32(nx->nxsb_blk + 108);
    nx->xp_desc_base     = apfs_rd_le64(nx->nxsb_blk + 112);
    nx->xp_data_base     = apfs_rd_le64(nx->nxsb_blk + 120);
    nx->xp_desc_next     = apfs_rd_le32(nx->nxsb_blk + 128);
    nx->xp_data_next     = apfs_rd_le32(nx->nxsb_blk + 132);
    nx->xp_desc_index    = apfs_rd_le32(nx->nxsb_blk + 136);
    nx->xp_desc_len      = apfs_rd_le32(nx->nxsb_blk + 140);
    nx->xp_data_index    = apfs_rd_le32(nx->nxsb_blk + 144);
    nx->xp_data_len      = apfs_rd_le32(nx->nxsb_blk + 148);
    nx->spaceman_oid     = apfs_rd_le64(nx->nxsb_blk + 152);
    nx->omap_paddr       = apfs_rd_le64(nx->nxsb_blk + 160);
    nx->reaper_oid       = apfs_rd_le64(nx->nxsb_blk + 168);
    nx->reaper_paddr     = best_rp_pa;
    nx->max_file_systems = apfs_rd_le32(nx->nxsb_blk + 180);
    for (uint32_t i = 0; i < APFS_NX_MAX_FILE_SYSTEMS; i++) {
        nx->fs_oid[i] = apfs_rd_le64(nx->nxsb_blk + 184 + (size_t)i * 8U);
    }

    /* Read container OMAP header */
    uint8_t *om = (uint8_t *)apfs_zalloc(ops, bs);
    if (!om) { apfs_container_close(nx); return APFS_ERR_NOMEM; }
    rc = apfs_read_obj_block(ops, part_offset, bs, nx->omap_paddr, om);
    if (rc != APFS_OK) { apfs_free(ops, om); apfs_container_close(nx); return rc; }
    nx->omap_tree_paddr = apfs_rd_le64(om + 48);
    apfs_free(ops, om);

    /* Load Space Manager */
    rc = apfs_sm_load(nx, best_sm_pa);
    if (rc != APFS_OK) { apfs_container_close(nx); return rc; }
    nx->sm.fq_ip_paddr   = best_fqi_pa;
    nx->sm.fq_main_paddr = best_fqm_pa;

    *out_nx = nx;
    return APFS_OK;
}

void apfs_container_close(apfs_container_t *nx) {
    if (!nx) return;
    apfs_ops_t ops = nx->ops;
    apfs_sm_free(nx);
    if (nx->nxsb_blk) apfs_free(&ops, nx->nxsb_blk);
    apfs_free(&ops, nx);
}

int apfs_container_get_info(const apfs_container_t *nx,
                            apfs_container_info_t *out_info) {
    if (!nx || !out_info) return APFS_ERR_INVAL;
    apfs_memset(out_info, 0, sizeof(*out_info));
    out_info->block_size  = nx->block_size;
    out_info->block_count = nx->block_count;
    out_info->free_blocks = nx->sm.free_blocks;
    out_info->xid         = nx->xid;
    out_info->next_xid    = nx->next_xid;
    out_info->max_volumes = nx->max_file_systems;
    apfs_memcpy(out_info->uuid, nx->uuid, 16);
    uint32_t vc = 0;
    for (uint32_t i = 0; i < APFS_NX_MAX_FILE_SYSTEMS; i++) {
        if (nx->fs_oid[i] != 0) vc++;
    }
    out_info->volume_count = vc;
    return APFS_OK;
}

/* =========================================================================
 * Two-Barrier Crash-Consistent COW Commit Engine
 * ========================================================================= */

int apfs_container_commit(apfs_container_t *nx) {
    if (!nx) return APFS_ERR_INVAL;
    if (nx->read_only) return APFS_ERR_ROFS;

    uint32_t bs     = nx->block_size;
    uint64_t tx_xid = nx->next_xid;
    int rc = APFS_OK;

    /* 1. Write COW container OMAP header */
    uint64_t new_omap_pa = nx->omap_paddr;
    rc = apfs_omap_write_header(nx, nx->omap_paddr, nx->omap_tree_paddr, &new_omap_pa);
    if (rc != APFS_OK) return rc;
    nx->omap_paddr = new_omap_pa;

    /* 2. Coalesce pending frees into fq_main so on-disk spaceman accounts for every block */
    fq_run_t fq_runs[140];
    uint32_t n_fq_runs = 0;
    uint64_t fq_main_blks = build_fq_runs(nx, fq_runs, 140U, &n_fq_runs);
    if (nx->sm.raw_sm_blk) {
        apfs_wr_le64(nx->sm.raw_sm_blk + 240 + 0,  fq_main_blks);
        apfs_wr_le64(nx->sm.raw_sm_blk + 240 + 16, fq_main_blks ? tx_xid : 0ULL);
    }

    /* Prepare Space Manager + ephemeral objects in xp_data ring */
    uint32_t data_idx = nx->xp_data_next % nx->xp_data_blocks;
    uint64_t new_sm_pa = 0;
    nx->xp_data_next = data_idx;
    rc = apfs_sm_commit_prepare(nx, tx_xid, &new_sm_pa);
    if (rc != APFS_OK) return rc;

    uint8_t *blk = (uint8_t *)apfs_zalloc(&nx->ops, bs);
    if (!blk) return APFS_ERR_NOMEM;

    uint32_t slot_rp  = (data_idx + 1U) % nx->xp_data_blocks;
    uint32_t slot_fqi = (data_idx + 2U) % nx->xp_data_blocks;
    uint32_t slot_fqm = (data_idx + 3U) % nx->xp_data_blocks;
    uint64_t new_rp_pa  = nx->xp_data_base + slot_rp;
    uint64_t new_fqi_pa = nx->xp_data_base + slot_fqi;
    uint64_t new_fqm_pa = nx->xp_data_base + slot_fqm;

    init_empty_reaper(blk, bs, nx->reaper_oid, tx_xid);
    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, bs, new_rp_pa, blk);
    if (rc != APFS_OK) { apfs_free(&nx->ops, blk); return rc; }

    init_empty_fq_root(blk, bs, nx->sm.fq_ip_oid, tx_xid);
    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, bs, new_fqi_pa, blk);
    if (rc != APFS_OK) { apfs_free(&nx->ops, blk); return rc; }

    init_fq_root_with_runs(blk, bs, nx->sm.fq_main_oid, tx_xid, fq_runs, n_fq_runs);
    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, bs, new_fqm_pa, blk);
    if (rc != APFS_OK) { apfs_free(&nx->ops, blk); return rc; }

    /* 3. BARRIER 1: flush all data, B-tree, OMAP, CIB, bitmap, and xp_data blocks */
    if (nx->ops.flush) {
        if (nx->ops.flush(nx->ops.user_ctx) != 0) {
            apfs_free(&nx->ops, blk);
            return APFS_ERR_IO;
        }
    }

    /* 4. Write new checkpoint_map_phys_t + new nx_superblock_t to next xp_desc ring slots */
    uint32_t desc_idx  = nx->xp_desc_next % nx->xp_desc_blocks;
    uint32_t nxsb_slot = (desc_idx + 1U) % nx->xp_desc_blocks;
    uint32_t next_desc = (desc_idx + 2U) % nx->xp_desc_blocks;
    uint32_t next_data = (data_idx + 4U) % nx->xp_data_blocks;

    apfs_memset(blk, 0, bs);
    apfs_wr_le64(blk + 8,  nx->xp_desc_base + desc_idx);
    apfs_wr_le64(blk + 16, tx_xid);
    apfs_wr_le32(blk + 24, APFS_OBJ_PHYSICAL | APFS_OBJECT_TYPE_CHECKPOINT_MAP);
    apfs_wr_le32(blk + 28, 0);
    apfs_wr_le32(blk + 32, APFS_CHECKPOINT_MAP_LAST);
    apfs_wr_le32(blk + 36, 4U);

    struct { uint32_t type; uint32_t sub; uint64_t oid; uint64_t pa; } maps[4] = {
        { APFS_OBJ_EPHEMERAL | APFS_OBJECT_TYPE_SPACEMAN, 0, nx->spaceman_oid, new_sm_pa },
        { APFS_OBJ_EPHEMERAL | APFS_OBJECT_TYPE_NX_REAPER, 0, nx->reaper_oid, new_rp_pa },
        { APFS_OBJ_EPHEMERAL | APFS_OBJECT_TYPE_BTREE, APFS_OBJECT_TYPE_SPACEMAN_FREE_QUEUE, nx->sm.fq_ip_oid, new_fqi_pa },
        { APFS_OBJ_EPHEMERAL | APFS_OBJECT_TYPE_BTREE, APFS_OBJECT_TYPE_SPACEMAN_FREE_QUEUE, nx->sm.fq_main_oid, new_fqm_pa }
    };
    for (int i = 0; i < 4; i++) {
        size_t off = 40U + (size_t)i * sizeof(checkpoint_mapping_t);
        apfs_wr_le32(blk + off + 0,  maps[i].type);
        apfs_wr_le32(blk + off + 4,  maps[i].sub);
        apfs_wr_le32(blk + off + 8,  bs);
        apfs_wr_le32(blk + off + 12, 0);
        apfs_wr_le64(blk + off + 16, 0);
        apfs_wr_le64(blk + off + 24, maps[i].oid);
        apfs_wr_le64(blk + off + 32, maps[i].pa);
    }
    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, bs, nx->xp_desc_base + desc_idx, blk);
    apfs_free(&nx->ops, blk);
    if (rc != APFS_OK) return rc;

    /* Update NXSB image */
    apfs_wr_le64(nx->nxsb_blk + 8,   APFS_NX_OID_SUPERBLOCK);
    apfs_wr_le64(nx->nxsb_blk + 16,  tx_xid);
    apfs_wr_le64(nx->nxsb_blk + 88,  nx->next_oid);
    apfs_wr_le64(nx->nxsb_blk + 96,  tx_xid + 1ULL);
    apfs_wr_le32(nx->nxsb_blk + 128, next_desc);
    apfs_wr_le32(nx->nxsb_blk + 132, next_data);
    apfs_wr_le32(nx->nxsb_blk + 136, desc_idx);
    apfs_wr_le32(nx->nxsb_blk + 140, 2U);
    apfs_wr_le32(nx->nxsb_blk + 144, data_idx);
    apfs_wr_le32(nx->nxsb_blk + 148, 4U);
    apfs_wr_le64(nx->nxsb_blk + 160, nx->omap_paddr);
    for (uint32_t i = 0; i < APFS_NX_MAX_FILE_SYSTEMS; i++) {
        apfs_wr_le64(nx->nxsb_blk + 184 + (size_t)i * 8U, nx->fs_oid[i]);
    }

    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, bs,
                              nx->xp_desc_base + nxsb_slot, nx->nxsb_blk);
    if (rc != APFS_OK) return rc;

    /* 5. BARRIER 2: new checkpoint is now atomically durable */
    if (nx->ops.flush) {
        if (nx->ops.flush(nx->ops.user_ctx) != 0) return APFS_ERR_IO;
    }

    /* Update in-memory container state & advance deferred free queue */
    nx->xid            = tx_xid;
    nx->next_xid       = tx_xid + 1ULL;
    nx->xp_desc_index  = desc_idx;
    nx->xp_desc_len    = 2U;
    nx->xp_desc_next   = next_desc;
    nx->xp_data_index  = data_idx;
    nx->xp_data_len    = 4U;
    nx->xp_data_next   = next_data;
    nx->reaper_paddr   = new_rp_pa;
    nx->sm.fq_ip_paddr   = new_fqi_pa;
    nx->sm.fq_main_paddr = new_fqm_pa;
    nx->dirty          = false;

    /* Only now drain blocks freed in transactions <= tx_xid - 1 (leaving tx_xid's freed
     * blocks untouched until the NEXT commit, or draining tx_xid safely for future tx) */
    (void)apfs_sm_drain_free_queue(nx, tx_xid);
    return APFS_OK;
}

/* =========================================================================
 * Format a New APFS Volume (APSB) Inside Container
 * ========================================================================= */

int apfs_format_volume(apfs_container_t *nx,
                       const apfs_format_volume_opts_t *opts,
                       uint32_t *out_vol_index) {
    if (!nx || !opts) return APFS_ERR_INVAL;
    if (nx->read_only) return APFS_ERR_ROFS;

    uint32_t slot = APFS_NX_MAX_FILE_SYSTEMS;
    for (uint32_t i = 0; i < nx->max_file_systems && i < APFS_NX_MAX_FILE_SYSTEMS; i++) {
        if (nx->fs_oid[i] == 0) { slot = i; break; }
    }
    if (slot == APFS_NX_MAX_FILE_SYSTEMS) return APFS_ERR_NOSPC;

    uint32_t bs     = nx->block_size;
    uint64_t tx_xid = nx->next_xid;
    uint64_t now    = apfs_now_ns(&nx->ops);

    uint64_t vol_omap_root_pa = 0, vol_omap_pa = 0;
    uint64_t cat_root_pa = 0, extref_pa = 0, snapmeta_pa = 0, apsb_pa = 0;
    int rc = APFS_OK;

    if ((rc = apfs_sm_alloc_block(nx, &vol_omap_root_pa)) != APFS_OK ||
        (rc = apfs_sm_alloc_block(nx, &vol_omap_pa))      != APFS_OK ||
        (rc = apfs_sm_alloc_block(nx, &cat_root_pa))      != APFS_OK ||
        (rc = apfs_sm_alloc_block(nx, &extref_pa))        != APFS_OK ||
        (rc = apfs_sm_alloc_block(nx, &snapmeta_pa))      != APFS_OK ||
        (rc = apfs_sm_alloc_block(nx, &apsb_pa))          != APFS_OK) {
        return rc;
    }

    uint64_t vol_oid      = nx->next_oid++;
    uint64_t cat_root_oid = nx->next_oid++;

    uint8_t *blk = (uint8_t *)apfs_zalloc(&nx->ops, bs);
    if (!blk) return APFS_ERR_NOMEM;

    /* 1. Volume OMAP B-tree root (initially empty; map cat_root_oid -> cat_root_pa) */
    apfs_btree_init_empty_root(nx, vol_omap_root_pa, tx_xid,
                               APFS_OBJ_PHYSICAL, APFS_OBJECT_TYPE_OMAP,
                               APFS_BTREE_PHYSICAL, sizeof(omap_key_t), sizeof(omap_val_t), blk);
    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, bs, vol_omap_root_pa, blk);
    if (rc != APFS_OK) goto out;

    /* 2. Empty catalog root B-tree node (virtual) */
    apfs_btree_init_empty_root(nx, cat_root_oid, tx_xid,
                               APFS_OBJ_VIRTUAL, APFS_OBJECT_TYPE_FSTREE,
                               APFS_BTREE_KV_NONALIGNED, 0, 0, blk);
    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, bs, cat_root_pa, blk);
    if (rc != APFS_OK) goto out;

    /* Register cat_root_oid -> cat_root_pa in volume OMAP */
    rc = apfs_omap_set(nx, &vol_omap_root_pa, cat_root_oid, tx_xid, cat_root_pa, 0, 0);
    if (rc != APFS_OK) goto out;

    /* 3. Volume omap_phys_t */
    apfs_memset(blk, 0, bs);
    apfs_wr_le64(blk + 8,  vol_omap_pa);
    apfs_wr_le64(blk + 16, tx_xid);
    apfs_wr_le32(blk + 24, APFS_OBJ_PHYSICAL | APFS_OBJECT_TYPE_OMAP);
    apfs_wr_le32(blk + 28, 0);
    apfs_wr_le32(blk + 32, 0);
    apfs_wr_le32(blk + 40, APFS_OBJ_PHYSICAL | APFS_OBJECT_TYPE_BTREE);
    apfs_wr_le32(blk + 44, APFS_OBJ_PHYSICAL | APFS_OBJECT_TYPE_BTREE);
    apfs_wr_le64(blk + 48, vol_omap_root_pa);
    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, bs, vol_omap_pa, blk);
    if (rc != APFS_OK) goto out;

    /* 4. Empty extentref_tree (physical) */
    apfs_btree_init_empty_root(nx, extref_pa, tx_xid,
                               APFS_OBJ_PHYSICAL, APFS_OBJECT_TYPE_BLOCKREFTREE,
                               APFS_BTREE_PHYSICAL | APFS_BTREE_KV_NONALIGNED, 0, 0, blk);
    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, bs, extref_pa, blk);
    if (rc != APFS_OK) goto out;

    /* 5. Empty snap_meta_tree (physical) */
    apfs_btree_init_empty_root(nx, snapmeta_pa, tx_xid,
                               APFS_OBJ_PHYSICAL, APFS_OBJECT_TYPE_SNAPMETATREE,
                               APFS_BTREE_PHYSICAL | APFS_BTREE_KV_NONALIGNED, 0, 0, blk);
    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, bs, snapmeta_pa, blk);
    if (rc != APFS_OK) goto out;

    /* 6. APSB Volume Superblock */
    apfs_memset(blk, 0, bs);
    apfs_wr_le64(blk + 8,  vol_oid);
    apfs_wr_le64(blk + 16, tx_xid);
    apfs_wr_le32(blk + 24, APFS_OBJ_VIRTUAL | APFS_OBJECT_TYPE_FS);
    apfs_wr_le32(blk + 28, 0);
    apfs_wr_le32(blk + 32, APFS_VOL_MAGIC);
    apfs_wr_le32(blk + 36, slot);
    apfs_wr_le64(blk + 40, APFS_FEATURE_HARDLINK_MAP_RECORDS);
    apfs_wr_le64(blk + 48, 0);
    uint64_t incompat = opts->case_sensitive
        ? APFS_INCOMPAT_NORMALIZATION_INSENSITIVE
        : APFS_INCOMPAT_CASE_INSENSITIVE;
    apfs_wr_le64(blk + 56, incompat);
    apfs_wr_le64(blk + 64, now);
    apfs_wr_le64(blk + 88, 5ULL); /* apfs_fs_alloc_count */

    /* apfs_meta_crypto @ 96: major_version=1, minor_version=0 */
    apfs_wr_le16(blk + 96, 1);

    apfs_wr_le32(blk + 116, APFS_OBJ_VIRTUAL  | APFS_OBJECT_TYPE_BTREE);
    apfs_wr_le32(blk + 120, APFS_OBJ_PHYSICAL | APFS_OBJECT_TYPE_BTREE);
    apfs_wr_le32(blk + 124, APFS_OBJ_PHYSICAL | APFS_OBJECT_TYPE_BTREE);
    apfs_wr_le64(blk + 128, vol_omap_pa);
    apfs_wr_le64(blk + 136, cat_root_oid);
    apfs_wr_le64(blk + 144, extref_pa);
    apfs_wr_le64(blk + 152, snapmeta_pa);
    apfs_wr_le64(blk + 176, APFS_MIN_USER_INO_NUM); /* apfs_next_obj_id */
    apfs_wr_le64(blk + 192, 0ULL); /* apfs_num_directories (root dir not counted) */
    apfs_wr_le64(blk + 224, 0ULL); /* apfs_total_blocks_alloced */

    apfs_uuid_t vol_uuid;
    apfs_gen_uuid(&nx->ops, vol_uuid, vol_oid);
    apfs_memcpy(blk + 240, vol_uuid, 16);
    apfs_wr_le64(blk + 256, now);
    apfs_wr_le64(blk + 264, APFS_FS_UNENCRYPTED);

    /* apfs_formatted_by @ 272 */
    const char *fmt_id = "EdenOS libapfs 1.0";
    apfs_memcpy(blk + 272, fmt_id, apfs_strlen(fmt_id));
    apfs_wr_le64(blk + 272 + 32, now);
    apfs_wr_le64(blk + 272 + 40, tx_xid);

    /* apfs_volname @ 704 */
    const char *vname = (opts->name && opts->name[0]) ? opts->name : "Untitled";
    size_t vlen = apfs_strlen(vname);
    if (vlen >= APFS_VOLNAME_LEN) vlen = APFS_VOLNAME_LEN - 1;
    apfs_memcpy(blk + 704, vname, vlen);
    blk[704 + vlen] = '\0';

    apfs_wr_le32(blk + 960, 3U); /* apfs_next_doc_id */
    apfs_wr_le16(blk + 964, opts->role);

    rc = apfs_write_obj_block(&nx->ops, nx->part_offset, bs, apsb_pa, blk);
    if (rc != APFS_OK) goto out;

    /* Map vol_oid -> apsb_pa in container OMAP */
    rc = apfs_omap_set(nx, &nx->omap_tree_paddr, vol_oid, tx_xid, apsb_pa, 0, 0);
    if (rc != APFS_OK) goto out;

    nx->fs_oid[slot] = vol_oid;
    nx->dirty = true;

    /* Commit container so volume can be opened and populated with root directory inode */
    rc = apfs_container_commit(nx);
    if (rc != APFS_OK) goto out;

    /* Open volume and insert root directory inode (APFS_ROOT_DIR_INO_NUM = 2) */
    apfs_volume_t *vol = NULL;
    rc = apfs_volume_open(nx, slot, false, &vol);
    if (rc != APFS_OK) goto out;

    /* Build root directory inode record (with INO_EXT_TYPE_NAME = "root") */
    uint8_t k[8];
    apfs_wr_le64(k, ((uint64_t)APFS_TYPE_INODE << APFS_OBJ_TYPE_SHIFT) | APFS_ROOT_DIR_INO_NUM);

    uint8_t v[128];
    apfs_memset(v, 0, sizeof(v));
    apfs_wr_le64(v + 0,  APFS_ROOT_DIR_PARENT);
    apfs_wr_le64(v + 8,  APFS_ROOT_DIR_INO_NUM);
    apfs_wr_le64(v + 16, now);
    apfs_wr_le64(v + 24, now);
    apfs_wr_le64(v + 32, now);
    apfs_wr_le64(v + 40, now);
    apfs_wr_le64(v + 48, 0x8000ULL); /* INODE_NO_RSRCFORK */
    apfs_wr_le32(v + 56, 0); /* nchildren = 0 */
    apfs_wr_le16(v + 80, (uint16_t)(APFS_S_IFDIR | 0755U));

    /* xfields: 1 xfield (INO_EXT_TYPE_NAME = "root\0", 5 bytes padded to 8) */
    apfs_wr_le16(v + 92, 1); /* xf_num_exts */
    apfs_wr_le16(v + 94, 8); /* xf_used_data */
    v[96] = APFS_INO_EXT_TYPE_NAME;
    v[97] = APFS_XF_DO_NOT_COPY;
    apfs_wr_le16(v + 98, 5);
    apfs_memcpy(v + 100, "root", 5);

    apfs_btree_ctx_t cat_bt;
    apfs_cat_make_ctx(vol, &cat_bt);
    rc = apfs_btree_upsert(&cat_bt, k, 8, v, 108, true);
    if (rc == APFS_OK) {
        vol->dirty = true;
        rc = apfs_volume_commit(vol);
    }
    apfs_volume_close(vol);

    if (rc == APFS_OK && out_vol_index) *out_vol_index = slot;

out:
    apfs_free(&nx->ops, blk);
    return rc;
}
