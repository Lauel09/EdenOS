/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Internal freestanding definitions for EdenOS libapfs core.
 */

#ifndef APFS_INTERNAL_H
#define APFS_INTERNAL_H

#include <apfs/apfs.h>

/* Freestanding memory & string helpers (zero libc dependency) */
void  *apfs_memcpy(void *dst, const void *src, size_t n);
void  *apfs_memmove(void *dst, const void *src, size_t n);
void  *apfs_memset(void *dst, int c, size_t n);
int    apfs_memcmp(const void *a, const void *b, size_t n);
size_t apfs_strlen(const char *s);
int    apfs_strcmp(const char *a, const char *b);
int    apfs_strncmp(const char *a, const char *b, size_t n);

/* Allocation helpers through apfs_ops_t */
static inline void *apfs_zalloc(const apfs_ops_t *ops, size_t sz) {
    void *p = ops->alloc(ops->user_ctx, sz ? sz : 1);
    if (p) apfs_memset(p, 0, sz ? sz : 1);
    return p;
}

static inline void apfs_free(const apfs_ops_t *ops, void *p) {
    if (p) ops->free(ops->user_ctx, p);
}

static inline uint64_t apfs_now_ns(const apfs_ops_t *ops) {
    if (ops && ops->now_ns) return ops->now_ns(ops->user_ctx);
    return 1700000000000000000ULL;
}

static inline void apfs_gen_uuid(const apfs_ops_t *ops, apfs_uuid_t out, uint64_t salt) {
    if (ops && ops->random_bytes) {
        ops->random_bytes(ops->user_ctx, out, 16);
    } else {
        uint64_t s = apfs_now_ns(ops) ^ (salt * 0x9E3779B97F4A7C15ULL);
        for (size_t i = 0; i < 16; i++) {
            s ^= s >> 12;
            s ^= s << 25;
            s ^= s >> 27;
            out[i] = (uint8_t)((s * 0x2545F4914F6CDD1DULL) >> 56);
        }
    }
    /* RFC 4122 version 4 variant 1 */
    out[6] = (uint8_t)((out[6] & 0x0FU) | 0x40U);
    out[8] = (uint8_t)((out[8] & 0x3FU) | 0x80U);
}

/* =========================================================================
 * Deferred Free Queue Entry (in-memory pending frees per transaction)
 * ========================================================================= */

typedef struct apfs_pending_free {
    uint64_t xid;
    uint64_t paddr;
    uint64_t count;
} apfs_pending_free_t;

/* =========================================================================
 * Space Manager In-Memory State
 * ========================================================================= */

typedef struct apfs_chunk_state {
    uint64_t xid;
    uint64_t start_block;
    uint32_t block_count;
    uint32_t free_count;
    uint64_t bitmap_paddr;
    uint8_t *bitmap; /* block_size bytes if loaded/dirty */
    bool     dirty;
} apfs_chunk_state_t;

typedef struct apfs_spaceman_state {
    uint64_t sm_oid;
    uint64_t sm_paddr;
    uint32_t block_size;
    uint32_t blocks_per_chunk;
    uint32_t chunks_per_cib;
    uint32_t cibs_per_cab;

    uint64_t total_blocks;
    uint64_t free_blocks;
    uint32_t chunk_count;
    uint32_t cib_count;
    uint64_t cib_paddrs[64]; /* up to 64 CIBs (~1 TiB at 128 MiB/chunk * 126 chunks/CIB) */

    /* Internal pool (bitmap storage) */
    uint64_t ip_base;
    uint64_t ip_block_count;
    uint64_t ip_bm_base;
    uint32_t ip_bm_size_in_blocks;
    uint32_t ip_bm_block_count;
    uint16_t ip_bm_free_head;
    uint16_t ip_bm_free_tail;
    uint32_t ip_bm_xid_offset;
    uint32_t ip_bitmap_offset;
    uint32_t ip_bm_free_next_offset;

    /* Free queue metadata */
    uint64_t fq_ip_oid;
    uint64_t fq_main_oid;
    uint64_t fq_main_paddr;
    uint64_t fq_ip_paddr;

    apfs_chunk_state_t *chunks;
    uint32_t            chunks_cap;

    /* Pending frees deferred until after commit barrier 2 */
    apfs_pending_free_t *pending_frees;
    size_t               pending_count;
    size_t               pending_cap;

    /* Raw spaceman block image for preserving unknown fields */
    uint8_t *raw_sm_blk;
    bool     dirty;
} apfs_spaceman_state_t;

/* =========================================================================
 * Container & Volume Internal Structures
 * ========================================================================= */

struct apfs_container {
    apfs_ops_t ops;
    uint64_t   part_offset;
    uint32_t   block_size;
    uint64_t   block_count;
    bool       read_only;

    /* Active NX superblock state */
    uint64_t    xid;
    uint64_t    next_oid;
    uint64_t    next_xid;
    uint64_t    xp_desc_base;
    uint32_t    xp_desc_blocks;
    uint32_t    xp_desc_next;
    uint32_t    xp_desc_index;
    uint32_t    xp_desc_len;
    uint64_t    xp_data_base;
    uint32_t    xp_data_blocks;
    uint32_t    xp_data_next;
    uint32_t    xp_data_index;
    uint32_t    xp_data_len;

    uint64_t    spaceman_oid;
    uint64_t    omap_paddr;       /* physical address of container omap_phys_t */
    uint64_t    omap_tree_paddr;  /* physical address of container OMAP B-tree root */
    uint64_t    reaper_oid;
    uint64_t    reaper_paddr;
    uint32_t    max_file_systems;
    uint64_t    fs_oid[APFS_NX_MAX_FILE_SYSTEMS];
    apfs_uuid_t uuid;

    uint8_t    *nxsb_blk;         /* raw block_size buffer of current NXSB */
    bool        dirty;

    apfs_spaceman_state_t sm;
};

struct apfs_volume {
    apfs_container_t *nx;
    uint32_t          fs_index;
    uint64_t          vol_oid;
    uint64_t          vol_paddr;
    uint64_t          xid;
    uint64_t          snap_xid; /* 0 for live volume, >0 for read-only snapshot view */
    bool              read_only;
    bool              case_insensitive;

    uint64_t          omap_paddr;
    uint64_t          omap_tree_paddr;
    uint64_t          root_tree_oid;       /* virtual OID */
    uint64_t          extentref_tree_oid;  /* physical paddr */
    uint64_t          snap_meta_tree_oid;  /* physical paddr */
    uint64_t          next_obj_id;
    uint64_t          num_files;
    uint64_t          num_directories;
    uint64_t          num_symlinks;
    uint64_t          num_other_fsobjects;
    uint64_t          num_snapshots;
    uint64_t          alloc_blocks;
    uint64_t          total_blocks_alloced;
    uint64_t          total_blocks_freed;
    uint64_t          features;
    uint64_t          ro_compat_features;
    uint64_t          incompat_features;
    uint64_t          fs_flags;
    uint16_t          role;
    apfs_uuid_t       uuid;
    char              name[APFS_VOLNAME_LEN];

    uint8_t          *apsb_blk;
    bool              dirty;
};

/* =========================================================================
 * Raw Block I/O with Mandatory Fletcher-64 Verification / Stamping
 * ========================================================================= */

int apfs_read_raw_block(const apfs_ops_t *ops, uint64_t part_offset,
                        uint32_t block_size, uint64_t paddr, uint8_t *buf);
int apfs_write_raw_block(const apfs_ops_t *ops, uint64_t part_offset,
                         uint32_t block_size, uint64_t paddr, const uint8_t *buf);
int apfs_read_obj_block(const apfs_ops_t *ops, uint64_t part_offset,
                        uint32_t block_size, uint64_t paddr, uint8_t *buf);
int apfs_write_obj_block(const apfs_ops_t *ops, uint64_t part_offset,
                         uint32_t block_size, uint64_t paddr, uint8_t *buf);

/* =========================================================================
 * Space Manager Internal API
 * ========================================================================= */

int  apfs_sm_load(apfs_container_t *nx, uint64_t sm_paddr);
void apfs_sm_free(apfs_container_t *nx);
int  apfs_sm_alloc_blocks(apfs_container_t *nx, uint32_t count, uint64_t *out_paddr);
int  apfs_sm_alloc_block(apfs_container_t *nx, uint64_t *out_paddr);
int  apfs_sm_defer_free(apfs_container_t *nx, uint64_t paddr, uint64_t count);
int  apfs_sm_commit_prepare(apfs_container_t *nx, uint64_t tx_xid, uint64_t *out_sm_paddr);
int  apfs_sm_drain_free_queue(apfs_container_t *nx, uint64_t committed_xid);
bool apfs_sm_is_block_allocated(apfs_container_t *nx, uint64_t paddr);
int  apfs_sm_mark_block_used(apfs_container_t *nx, uint64_t paddr, bool used);

/* =========================================================================
 * Generic Iterative B-Tree Engine (Zero Recursion, Max Depth 16)
 * ========================================================================= */

typedef int (*apfs_btree_cmp_fn)(const uint8_t *k1, uint16_t k1_len,
                                 const uint8_t *k2, uint16_t k2_len,
                                 void *cmp_ctx);

typedef bool (*apfs_btree_scan_cb)(const uint8_t *k, uint16_t klen,
                                   const uint8_t *v, uint16_t vlen,
                                   void *cb_ctx);

typedef struct apfs_btree_ctx {
    apfs_container_t *nx;
    apfs_volume_t    *vol;          /* NULL for container-level physical trees */
    uint64_t         *root_oid_ptr; /* pointer to root paddr (physical) or root oid (virtual) */
    uint64_t          omap_tree_paddr; /* non-zero if tree nodes are virtual (catalog) */
    uint64_t          max_xid;      /* snapshot XID for virtual lookup, 0 = latest */
    uint32_t          obj_subtype;  /* APFS_OBJECT_TYPE_OMAP / FSTREE / BLOCKREFTREE / SNAPMETATREE */
    bool              is_virtual;   /* true for catalog, false for OMAP/extentref/snapmeta */
    bool              is_fixed_kv;  /* true for OMAP/freeq, false for catalog/extentref/snapmeta */
    uint16_t          fixed_klen;
    uint16_t          fixed_vlen;
    apfs_btree_cmp_fn cmp;
    void             *cmp_ctx;
} apfs_btree_ctx_t;

int apfs_btree_init_empty_root(apfs_container_t *nx, uint64_t oid, uint64_t xid,
                               uint32_t storage_flags, uint32_t subtype,
                               uint32_t bt_flags, uint32_t fixed_klen, uint32_t fixed_vlen,
                               uint8_t *blk);

int apfs_btree_lookup(const apfs_btree_ctx_t *bt,
                      const uint8_t *key, uint16_t klen,
                      uint8_t *val_out, uint16_t *vlen_inout);

/* Scan all entries >= start_key (if non-NULL) in key order until cb returns false */
int apfs_btree_scan(const apfs_btree_ctx_t *bt,
                    const uint8_t *start_key, uint16_t start_klen,
                    apfs_btree_scan_cb cb, void *cb_ctx);

/* Insert or replace key/value with full COW path-copying and iterative split */
int apfs_btree_upsert(apfs_btree_ctx_t *bt,
                      const uint8_t *key, uint16_t klen,
                      const uint8_t *val, uint16_t vlen,
                      bool allow_replace);

/* Delete exact key with COW path-copying */
int apfs_btree_delete(apfs_btree_ctx_t *bt,
                      const uint8_t *key, uint16_t klen);

/* =========================================================================
 * OMAP Internal API
 * ========================================================================= */

int apfs_omap_lookup(apfs_container_t *nx, uint64_t omap_tree_paddr,
                     uint64_t target_oid, uint64_t max_xid,
                     uint64_t *out_paddr, uint32_t *out_flags);

int apfs_omap_set(apfs_container_t *nx, uint64_t *omap_tree_paddr,
                  uint64_t oid, uint64_t xid, uint64_t paddr, uint32_t flags,
                  uint64_t min_snap_xid);

int apfs_omap_delete(apfs_container_t *nx, uint64_t *omap_tree_paddr,
                     uint64_t oid, uint64_t xid, uint64_t min_snap_xid);

int apfs_omap_write_header(apfs_container_t *nx, uint64_t old_omap_paddr,
                           uint64_t new_tree_paddr, uint64_t *out_omap_paddr);

/* =========================================================================
 * Catalog & ExtentRef Helpers shared with Snapshot & decmpfs
 * ========================================================================= */

int apfs_cat_make_ctx(apfs_volume_t *vol, apfs_btree_ctx_t *out_bt);
int apfs_extref_make_ctx(apfs_volume_t *vol, apfs_btree_ctx_t *out_bt);
int apfs_snapmeta_make_ctx(apfs_volume_t *vol, apfs_btree_ctx_t *out_bt);

int apfs_extref_add(apfs_volume_t *vol, uint64_t phys_block, uint64_t block_count,
                    uint64_t owning_obj_id, int32_t delta);
int apfs_extref_get(apfs_volume_t *vol, uint64_t phys_block,
                    uint64_t *out_block_count, int32_t *out_refcnt);

int apfs_read_xattr_internal(apfs_volume_t *vol, uint64_t ino, const char *name,
                             uint8_t **out_data, size_t *out_len);

uint64_t apfs_vol_min_snap_xid(apfs_volume_t *vol);
int      apfs_vol_sync_apsb(apfs_volume_t *vol);

#endif /* APFS_INTERNAL_H */
