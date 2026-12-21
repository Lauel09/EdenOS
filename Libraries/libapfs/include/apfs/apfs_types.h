/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Clean-room Apple File System (APFS) on-disk structures, constants, and
 * unaligned-safe little-endian helpers per Apple File System Reference (2020-06-22).
 */

#ifndef LIBAPFS_APFS_TYPES_H
#define LIBAPFS_APFS_TYPES_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Unaligned-Safe Little-Endian & Big-Endian Helpers
 * ========================================================================= */

static inline uint16_t apfs_rd_le16(const void *ptr) {
    const uint8_t *p = (const uint8_t *)ptr;
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline uint32_t apfs_rd_le32(const void *ptr) {
    const uint8_t *p = (const uint8_t *)ptr;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint64_t apfs_rd_le64(const void *ptr) {
    const uint8_t *p = (const uint8_t *)ptr;
    return (uint64_t)apfs_rd_le32(p) | ((uint64_t)apfs_rd_le32(p + 4) << 32);
}

static inline uint32_t apfs_rd_be32(const void *ptr) {
    const uint8_t *p = (const uint8_t *)ptr;
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static inline void apfs_wr_le16(void *ptr, uint16_t v) {
    uint8_t *p = (uint8_t *)ptr;
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
}

static inline void apfs_wr_le32(void *ptr, uint32_t v) {
    uint8_t *p = (uint8_t *)ptr;
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static inline void apfs_wr_le64(void *ptr, uint64_t v) {
    uint8_t *p = (uint8_t *)ptr;
    apfs_wr_le32(p, (uint32_t)(v & 0xFFFFFFFFULL));
    apfs_wr_le32(p + 4, (uint32_t)(v >> 32));
}

/* =========================================================================
 * Core Scalar Types & Constants
 * ========================================================================= */

typedef uint64_t apfs_oid_t;
typedef uint64_t apfs_xid_t;
typedef int64_t  apfs_paddr_t;
typedef uint8_t  apfs_uuid_t[16];

#define APFS_MAX_CKSUM_SIZE              8U
#define APFS_DEFAULT_BLOCK_SIZE          4096U
#define APFS_BTREE_MAX_DEPTH             16U
#define APFS_NX_MAX_FILE_SYSTEMS         100U
#define APFS_NX_EPH_INFO_COUNT           4U
#define APFS_NX_NUM_COUNTERS             32U
#define APFS_MODIFIED_NAMELEN            32U
#define APFS_MAX_HIST                    8U
#define APFS_VOLNAME_LEN                 256U

/* Magic values */
#define APFS_NX_MAGIC                    0x4253584EU /* 'NXSB' */
#define APFS_VOL_MAGIC                   0x42535041U /* 'APSB' */

/* Object type masks & storage flags */
#define APFS_OBJECT_TYPE_MASK            0x0000FFFFU
#define APFS_OBJECT_TYPE_FLAGS_MASK      0xFFFF0000U
#define APFS_OBJ_VIRTUAL                 0x00000000U
#define APFS_OBJ_EPHEMERAL               0x80000000U
#define APFS_OBJ_PHYSICAL                0x40000000U
#define APFS_OBJ_NOHEADER                0x20000000U
#define APFS_OBJ_ENCRYPTED               0x10000000U
#define APFS_OBJ_NONPERSISTENT           0x08000000U

/* Object types */
#define APFS_OBJECT_TYPE_NX_SUPERBLOCK        0x00000001U
#define APFS_OBJECT_TYPE_BTREE                0x00000002U
#define APFS_OBJECT_TYPE_BTREE_NODE           0x00000003U
#define APFS_OBJECT_TYPE_SPACEMAN             0x00000005U
#define APFS_OBJECT_TYPE_SPACEMAN_CAB         0x00000006U
#define APFS_OBJECT_TYPE_SPACEMAN_CIB         0x00000007U
#define APFS_OBJECT_TYPE_SPACEMAN_BITMAP      0x00000008U
#define APFS_OBJECT_TYPE_SPACEMAN_FREE_QUEUE  0x00000009U
#define APFS_OBJECT_TYPE_EXTENT_LIST_TREE     0x0000000AU
#define APFS_OBJECT_TYPE_OMAP                 0x0000000BU
#define APFS_OBJECT_TYPE_CHECKPOINT_MAP       0x0000000CU
#define APFS_OBJECT_TYPE_FS                   0x0000000DU
#define APFS_OBJECT_TYPE_FSTREE               0x0000000EU
#define APFS_OBJECT_TYPE_BLOCKREFTREE         0x0000000FU
#define APFS_OBJECT_TYPE_SNAPMETATREE         0x00000010U
#define APFS_OBJECT_TYPE_NX_REAPER            0x00000011U
#define APFS_OBJECT_TYPE_OMAP_SNAPSHOT        0x00000013U
#define APFS_OBJECT_TYPE_INVALID              0x00000000U

/* NX superblock constants */
#define APFS_NX_OID_SUPERBLOCK                1ULL
#define APFS_NX_INCOMPAT_VERSION2             0x0000000000000002ULL
#define APFS_NX_FEATURE_DEFRAG                0x0000000000000001ULL
#define APFS_NX_FEATURE_LCFD                  0x0000000000000002ULL
#define APFS_CHECKPOINT_MAP_LAST              0x00000001U

/* OMAP flags */
#define APFS_OMAP_MANUALLY_MANAGED            0x00000001U
#define APFS_OMAP_VAL_DELETED                 0x00000001U
#define APFS_OMAP_VAL_SAVED                   0x00000002U
#define APFS_OMAP_VAL_NOHEADER                0x00000004U
#define APFS_OMAP_VAL_ENCRYPTED               0x00000008U

/* B-Tree flags */
#define APFS_BTNODE_ROOT                      0x0001U
#define APFS_BTNODE_LEAF                      0x0002U
#define APFS_BTNODE_FIXED_KV_SIZE             0x0004U
#define APFS_BTNODE_HASHED                    0x0008U
#define APFS_BTNODE_NOHEADER                  0x0010U

#define APFS_BTREE_UINT64_KEYS                0x00000001U
#define APFS_BTREE_SEQUENTIAL_INSERT          0x00000002U
#define APFS_BTREE_ALLOW_GHOSTS               0x00000004U
#define APFS_BTREE_EPHEMERAL                  0x00000008U
#define APFS_BTREE_PHYSICAL                   0x00000010U
#define APFS_BTREE_NONPERSISTENT              0x00000020U
#define APFS_BTREE_KV_NONALIGNED              0x00000040U
#define APFS_BTREE_HASHED                     0x00000080U
#define APFS_BTREE_NOHEADER                   0x00000100U

/* Spaceman constants */
#define APFS_SD_MAIN                          0U
#define APFS_SD_TIER2                         1U
#define APFS_SD_COUNT                         2U
#define APFS_SFQ_IP                           0U
#define APFS_SFQ_MAIN                         1U
#define APFS_SFQ_TIER2                        2U
#define APFS_SFQ_COUNT                        3U
#define APFS_SM_DATAZONE_ALLOCZONE_COUNT      8U
#define APFS_SM_ALLOCZONE_NUM_PREVIOUS_BOUNDARIES 7U
#define APFS_SM_FLAG_VERSIONED                0x00000001U
#define APFS_SM_ALLOCZONE_INVALID_END_BOUNDARY 0ULL
#define APFS_CI_COUNT_MASK                    0x000FFFFFU

/* Volume (APSB) flags & features */
#define APFS_FS_UNENCRYPTED                   0x0000000000000001ULL
#define APFS_FS_ONEKEY                        0x0000000000000008ULL
#define APFS_FS_SPILLEDOVER                   0x0000000000000010ULL
#define APFS_FS_RUN_SPILLOVER_CLEANER         0x0000000000000020ULL
#define APFS_FS_ALWAYS_CHECK_EXTENTREF        0x0000000000000040ULL

#define APFS_FEATURE_DEFRAG_PRERELEASE        0x0000000000000001ULL
#define APFS_FEATURE_HARDLINK_MAP_RECORDS     0x0000000000000002ULL
#define APFS_FEATURE_DEFRAG                   0x0000000000000004ULL

#define APFS_INCOMPAT_CASE_INSENSITIVE        0x0000000000000001ULL
#define APFS_INCOMPAT_DATALESS_SNAPS          0x0000000000000002ULL
#define APFS_INCOMPAT_ENC_ROLLED              0x0000000000000004ULL
#define APFS_INCOMPAT_NORMALIZATION_INSENSITIVE 0x0000000000000008ULL

/* Volume roles */
#define APFS_VOL_ROLE_NONE                    0x0000U
#define APFS_VOL_ROLE_SYSTEM                  0x0001U
#define APFS_VOL_ROLE_USER                    0x0002U
#define APFS_VOL_ROLE_RECOVERY                0x0004U
#define APFS_VOL_ROLE_VM                      0x0008U
#define APFS_VOL_ROLE_PREBOOT                 0x0010U
#define APFS_VOL_ROLE_DATA                    0x0040U

/* Catalog key/type constants */
#define APFS_OBJ_ID_MASK                      0x0FFFFFFFFFFFFFFFULL
#define APFS_OBJ_TYPE_MASK                    0xF000000000000000ULL
#define APFS_OBJ_TYPE_SHIFT                   60U

#define APFS_TYPE_ANY                         0U
#define APFS_TYPE_SNAP_METADATA               1U
#define APFS_TYPE_EXTENT                      2U
#define APFS_TYPE_INODE                       3U
#define APFS_TYPE_XATTR                       4U
#define APFS_TYPE_SIBLING_LINK                5U
#define APFS_TYPE_DSTREAM_ID                  6U
#define APFS_TYPE_CRYPTO_STATE                7U
#define APFS_TYPE_FILE_EXTENT                 8U
#define APFS_TYPE_DIR_REC                     9U
#define APFS_TYPE_DIR_STATS                   10U
#define APFS_TYPE_SNAP_NAME                   11U
#define APFS_TYPE_SIBLING_MAP                 12U

/* Reserved inode numbers */
#define APFS_INVALID_INO_NUM                  0ULL
#define APFS_ROOT_DIR_PARENT                  1ULL
#define APFS_ROOT_DIR_INO_NUM                 2ULL
#define APFS_PRIV_DIR_INO_NUM                 3ULL
#define APFS_SNAP_DIR_INO_NUM                 6ULL
#define APFS_MIN_USER_INO_NUM                 16ULL

/* Inode extended field types */
#define APFS_INO_EXT_TYPE_SNAP_XID            1U
#define APFS_INO_EXT_TYPE_DELTA_TREE_OID      2U
#define APFS_INO_EXT_TYPE_DOCUMENT_ID         3U
#define APFS_INO_EXT_TYPE_NAME                4U
#define APFS_INO_EXT_TYPE_PREV_FSIZE          5U
#define APFS_INO_EXT_TYPE_RESERVED_6          6U
#define APFS_INO_EXT_TYPE_FINDER_INFO         7U
#define APFS_INO_EXT_TYPE_DSTREAM             8U
#define APFS_INO_EXT_TYPE_DIR_STATS_KEY       10U
#define APFS_INO_EXT_TYPE_FS_UUID             11U
#define APFS_INO_EXT_TYPE_SPARSE_BYTES        13U
#define APFS_INO_EXT_TYPE_RDEV                14U

/* Xfield flags */
#define APFS_XF_DATA_DEPENDENT                0x01U
#define APFS_XF_DO_NOT_COPY                   0x02U
#define APFS_XF_RESERVED_4                    0x04U
#define APFS_XF_CHILDREN_INHERIT              0x08U
#define APFS_XF_USER_FIELD                    0x10U
#define APFS_XF_SYSTEM_FIELD                  0x20U

/* Xattr flags */
#define APFS_XATTR_DATA_STREAM                0x0001U
#define APFS_XATTR_DATA_EMBEDDED              0x0002U
#define APFS_XATTR_FILE_SYSTEM_OWNED          0x0004U
#define APFS_XATTR_RESERVED_8                 0x0008U

/* Directory entry name_len_and_hash masks & DREC types */
#define APFS_J_DREC_LEN_MASK                  0x000003FFU
#define APFS_J_DREC_HASH_MASK                 0xFFFFFC00U
#define APFS_J_DREC_HASH_SHIFT                10U
#define APFS_DREC_TYPE_MASK                   0x000FU

/* File extent masks */
#define APFS_J_FILE_EXTENT_LEN_MASK           0x00FFFFFFFFFFFFFFULL
#define APFS_J_FILE_EXTENT_FLAG_MASK          0xFF00000000000000ULL
#define APFS_J_FILE_EXTENT_FLAG_SHIFT         56U

/* Physical extent ref masks */
#define APFS_PEXT_LEN_MASK                    0x0FFFFFFFFFFFFFFFULL
#define APFS_PEXT_KIND_MASK                   0xF000000000000000ULL
#define APFS_PEXT_KIND_SHIFT                  60U
#define APFS_EXTENT_KIND_ANY                  0U
#define APFS_EXTENT_KIND_NEW                  1U
#define APFS_EXTENT_KIND_UPDATE               2U
#define APFS_EXTENT_KIND_DEAD                 3U

/* POSIX file mode bits (freestanding-safe) */
#define APFS_S_IFMT                           0170000U
#define APFS_S_IFIFO                          0010000U
#define APFS_S_IFCHR                          0020000U
#define APFS_S_IFDIR                          0040000U
#define APFS_S_IFBLK                          0060000U
#define APFS_S_IFREG                          0100000U
#define APFS_S_IFLNK                          0120000U
#define APFS_S_IFSOCK                         0140000U

#define APFS_DT_UNKNOWN                       0U
#define APFS_DT_FIFO                          1U
#define APFS_DT_CHR                           2U
#define APFS_DT_DIR                           4U
#define APFS_DT_BLK                           6U
#define APFS_DT_REG                           8U
#define APFS_DT_LNK                           10U
#define APFS_DT_SOCK                          12U

/* decmpfs constants */
#define APFS_DECMPFS_MAGIC                    0x636D7066U /* 'fpmc' */
#define APFS_DECMPFS_TYPE_ZLIB_ATTR           3U
#define APFS_DECMPFS_TYPE_ZLIB_RSRC           4U
#define APFS_DECMPFS_TYPE_LZVN_ATTR           7U
#define APFS_DECMPFS_TYPE_LZVN_RSRC           8U
#define APFS_DECMPFS_TYPE_LZFSE_ATTR          11U
#define APFS_DECMPFS_TYPE_LZFSE_RSRC          12U

/* =========================================================================
 * On-Disk APFS Structures (packed, little-endian)
 * ========================================================================= */

#define APFS_PACKED __attribute__((packed))

typedef struct APFS_PACKED {
    uint8_t  o_cksum[APFS_MAX_CKSUM_SIZE];
    uint64_t o_oid;
    uint64_t o_xid;
    uint32_t o_type;
    uint32_t o_subtype;
} obj_phys_t;
_Static_assert(sizeof(obj_phys_t) == 32, "obj_phys_t size");
_Static_assert(offsetof(obj_phys_t, o_oid) == 8, "obj_phys_t.o_oid");
_Static_assert(offsetof(obj_phys_t, o_xid) == 16, "obj_phys_t.o_xid");
_Static_assert(offsetof(obj_phys_t, o_type) == 24, "obj_phys_t.o_type");
_Static_assert(offsetof(obj_phys_t, o_subtype) == 28, "obj_phys_t.o_subtype");

typedef struct APFS_PACKED {
    int64_t  pr_start_paddr;
    uint64_t pr_block_count;
} prange_t;
_Static_assert(sizeof(prange_t) == 16, "prange_t size");

typedef struct APFS_PACKED {
    obj_phys_t nx_o;
    uint32_t   nx_magic;
    uint32_t   nx_block_size;
    uint64_t   nx_block_count;
    uint64_t   nx_features;
    uint64_t   nx_readonly_compatible_features;
    uint64_t   nx_incompatible_features;
    apfs_uuid_t nx_uuid;
    uint64_t   nx_next_oid;
    uint64_t   nx_next_xid;
    uint32_t   nx_xp_desc_blocks;
    uint32_t   nx_xp_data_blocks;
    int64_t    nx_xp_desc_base;
    int64_t    nx_xp_data_base;
    uint32_t   nx_xp_desc_next;
    uint32_t   nx_xp_data_next;
    uint32_t   nx_xp_desc_index;
    uint32_t   nx_xp_desc_len;
    uint32_t   nx_xp_data_index;
    uint32_t   nx_xp_data_len;
    uint64_t   nx_spaceman_oid;
    uint64_t   nx_omap_oid;
    uint64_t   nx_reaper_oid;
    uint32_t   nx_test_type;
    uint32_t   nx_max_file_systems;
    uint64_t   nx_fs_oid[APFS_NX_MAX_FILE_SYSTEMS];
    uint64_t   nx_counters[APFS_NX_NUM_COUNTERS];
    prange_t   nx_blocked_out_prange;
    uint64_t   nx_evict_mapping_tree_oid;
    uint64_t   nx_flags;
    int64_t    nx_efi_jumpstart;
    apfs_uuid_t nx_fusion_uuid;
    prange_t   nx_keylocker;
    uint64_t   nx_ephemeral_info[APFS_NX_EPH_INFO_COUNT];
    uint64_t   nx_test_oid;
    uint64_t   nx_fusion_mt_oid;
    uint64_t   nx_fusion_wbc_oid;
    prange_t   nx_fusion_wbc;
} nx_superblock_t;
_Static_assert(sizeof(nx_superblock_t) == 1384, "nx_superblock_t size");
_Static_assert(offsetof(nx_superblock_t, nx_magic) == 32, "nx_magic offset");
_Static_assert(offsetof(nx_superblock_t, nx_next_oid) == 88, "nx_next_oid offset");
_Static_assert(offsetof(nx_superblock_t, nx_xp_desc_blocks) == 104, "nx_xp_desc_blocks offset");
_Static_assert(offsetof(nx_superblock_t, nx_spaceman_oid) == 152, "nx_spaceman_oid offset");
_Static_assert(offsetof(nx_superblock_t, nx_omap_oid) == 160, "nx_omap_oid offset");
_Static_assert(offsetof(nx_superblock_t, nx_fs_oid) == 184, "nx_fs_oid offset");

typedef struct APFS_PACKED {
    uint32_t cpm_type;
    uint32_t cpm_subtype;
    uint32_t cpm_size;
    uint32_t cpm_pad;
    uint64_t cpm_fs_oid;
    uint64_t cpm_oid;
    uint64_t cpm_paddr;
} checkpoint_mapping_t;
_Static_assert(sizeof(checkpoint_mapping_t) == 40, "checkpoint_mapping_t size");
_Static_assert(offsetof(checkpoint_mapping_t, cpm_oid) == 24, "cpm_oid offset");
_Static_assert(offsetof(checkpoint_mapping_t, cpm_paddr) == 32, "cpm_paddr offset");

typedef struct APFS_PACKED {
    obj_phys_t cpm_o;
    uint32_t   cpm_flags;
    uint32_t   cpm_count;
} checkpoint_map_phys_t;
_Static_assert(sizeof(checkpoint_map_phys_t) == 40, "checkpoint_map_phys_t size");
_Static_assert(offsetof(checkpoint_map_phys_t, cpm_count) == 36, "cpm_count offset");

typedef struct APFS_PACKED {
    obj_phys_t om_o;
    uint32_t   om_flags;
    uint32_t   om_snap_count;
    uint32_t   om_tree_type;
    uint32_t   om_snapshot_tree_type;
    uint64_t   om_tree_oid;
    uint64_t   om_snapshot_tree_oid;
    uint64_t   om_most_recent_snap;
    uint64_t   om_pending_revert_min;
    uint64_t   om_pending_revert_max;
} omap_phys_t;
_Static_assert(sizeof(omap_phys_t) == 88, "omap_phys_t size");
_Static_assert(offsetof(omap_phys_t, om_tree_oid) == 48, "om_tree_oid offset");

typedef struct APFS_PACKED {
    uint64_t ok_oid;
    uint64_t ok_xid;
} omap_key_t;
_Static_assert(sizeof(omap_key_t) == 16, "omap_key_t size");

typedef struct APFS_PACKED {
    uint32_t ov_flags;
    uint32_t ov_size;
    uint64_t ov_paddr;
} omap_val_t;
_Static_assert(sizeof(omap_val_t) == 16, "omap_val_t size");
_Static_assert(offsetof(omap_val_t, ov_paddr) == 8, "ov_paddr offset");

typedef struct APFS_PACKED {
    uint16_t off;
    uint16_t len;
} nloc_t;
_Static_assert(sizeof(nloc_t) == 4, "nloc_t size");

typedef struct APFS_PACKED {
    nloc_t k;
    nloc_t v;
} kvloc_t;
_Static_assert(sizeof(kvloc_t) == 8, "kvloc_t size");

typedef struct APFS_PACKED {
    uint16_t k;
    uint16_t v;
} kvoff_t;
_Static_assert(sizeof(kvoff_t) == 4, "kvoff_t size");

typedef struct APFS_PACKED {
    obj_phys_t btn_o;
    uint16_t   btn_flags;
    uint16_t   btn_level;
    uint32_t   btn_nkeys;
    nloc_t     btn_table_space;
    nloc_t     btn_free_space;
    nloc_t     btn_key_free_list;
    nloc_t     btn_val_free_list;
} btree_node_phys_t;
_Static_assert(sizeof(btree_node_phys_t) == 56, "btree_node_phys_t size");
_Static_assert(offsetof(btree_node_phys_t, btn_nkeys) == 36, "btn_nkeys offset");
_Static_assert(offsetof(btree_node_phys_t, btn_table_space) == 40, "btn_table_space offset");

typedef struct APFS_PACKED {
    uint32_t bt_flags;
    uint32_t bt_node_size;
    uint32_t bt_key_size;
    uint32_t bt_val_size;
} btree_info_fixed_t;
_Static_assert(sizeof(btree_info_fixed_t) == 16, "btree_info_fixed_t size");

typedef struct APFS_PACKED {
    btree_info_fixed_t bt_fixed;
    uint32_t           bt_longest_key;
    uint32_t           bt_longest_val;
    uint64_t           bt_key_count;
    uint64_t           bt_node_count;
} btree_info_t;
_Static_assert(sizeof(btree_info_t) == 40, "btree_info_t size");
_Static_assert(offsetof(btree_info_t, bt_key_count) == 24, "bt_key_count offset");

/* Space Manager structures */
typedef struct APFS_PACKED {
    uint64_t sm_block_count;
    uint64_t sm_chunk_count;
    uint32_t sm_cib_count;
    uint32_t sm_cab_count;
    uint64_t sm_free_count;
    uint32_t sm_addr_offset;
    uint32_t sm_reserved;
    uint64_t sm_reserved2;
} spaceman_device_t;
_Static_assert(sizeof(spaceman_device_t) == 48, "spaceman_device_t size");
_Static_assert(offsetof(spaceman_device_t, sm_addr_offset) == 32, "sm_addr_offset offset");

typedef struct APFS_PACKED {
    uint64_t sfq_count;
    uint64_t sfq_tree_oid;
    uint64_t sfq_oldest_xid;
    uint16_t sfq_tree_node_limit;
    uint16_t sfq_pad16;
    uint32_t sfq_pad32;
    uint64_t sfq_reserved;
} spaceman_free_queue_t;
_Static_assert(sizeof(spaceman_free_queue_t) == 40, "spaceman_free_queue_t size");

typedef struct APFS_PACKED {
    uint64_t sfqk_xid;
    int64_t  sfqk_paddr;
} spaceman_free_queue_key_t;
_Static_assert(sizeof(spaceman_free_queue_key_t) == 16, "spaceman_free_queue_key_t size");

typedef struct APFS_PACKED {
    uint64_t saz_zone_start;
    uint64_t saz_zone_end;
} spaceman_allocation_zone_boundaries_t;
_Static_assert(sizeof(spaceman_allocation_zone_boundaries_t) == 16, "saz_boundaries size");

typedef struct APFS_PACKED {
    spaceman_allocation_zone_boundaries_t saz_current_boundaries;
    spaceman_allocation_zone_boundaries_t saz_previous_boundaries[APFS_SM_ALLOCZONE_NUM_PREVIOUS_BOUNDARIES];
    uint16_t saz_zone_id;
    uint16_t saz_previous_boundary_index;
    uint32_t saz_reserved;
} spaceman_allocation_zone_info_phys_t;
_Static_assert(sizeof(spaceman_allocation_zone_info_phys_t) == 136, "saz_info size");

typedef struct APFS_PACKED {
    spaceman_allocation_zone_info_phys_t sdz_allocation_zones[APFS_SD_COUNT][APFS_SM_DATAZONE_ALLOCZONE_COUNT];
} spaceman_datazone_info_phys_t;
_Static_assert(sizeof(spaceman_datazone_info_phys_t) == 2176, "sdz_info size");

typedef struct APFS_PACKED {
    obj_phys_t                    sm_o;
    uint32_t                      sm_block_size;
    uint32_t                      sm_blocks_per_chunk;
    uint32_t                      sm_chunks_per_cib;
    uint32_t                      sm_cibs_per_cab;
    spaceman_device_t             sm_dev[APFS_SD_COUNT];
    uint32_t                      sm_flags;
    uint32_t                      sm_ip_bm_tx_multiplier;
    uint64_t                      sm_ip_block_count;
    uint32_t                      sm_ip_bm_size_in_blocks;
    uint32_t                      sm_ip_bm_block_count;
    int64_t                       sm_ip_bm_base;
    int64_t                       sm_ip_base;
    uint64_t                      sm_fs_reserve_block_count;
    uint64_t                      sm_fs_reserve_alloc_count;
    spaceman_free_queue_t         sm_fq[APFS_SFQ_COUNT];
    uint16_t                      sm_ip_bm_free_head;
    uint16_t                      sm_ip_bm_free_tail;
    uint32_t                      sm_ip_bm_xid_offset;
    uint32_t                      sm_ip_bitmap_offset;
    uint32_t                      sm_ip_bm_free_next_offset;
    uint32_t                      sm_version;
    uint32_t                      sm_struct_size;
    spaceman_datazone_info_phys_t sm_datazone;
} spaceman_phys_t;
_Static_assert(offsetof(spaceman_phys_t, sm_dev) == 48, "sm_dev offset");
_Static_assert(offsetof(spaceman_phys_t, sm_flags) == 144, "sm_flags offset");
_Static_assert(offsetof(spaceman_phys_t, sm_fq) == 200, "sm_fq offset");
_Static_assert(offsetof(spaceman_phys_t, sm_datazone) == 344, "sm_datazone offset");
_Static_assert(sizeof(spaceman_phys_t) == 2520, "spaceman_phys_t size");

typedef struct APFS_PACKED {
    uint64_t ci_xid;
    uint64_t ci_addr;
    uint32_t ci_block_count;
    uint32_t ci_free_count;
    int64_t  ci_bitmap_addr;
} chunk_info_t;
_Static_assert(sizeof(chunk_info_t) == 32, "chunk_info_t size");

typedef struct APFS_PACKED {
    obj_phys_t cib_o;
    uint32_t   cib_index;
    uint32_t   cib_chunk_info_count;
} chunk_info_block_t;
_Static_assert(sizeof(chunk_info_block_t) == 40, "chunk_info_block_t size");

typedef struct APFS_PACKED {
    obj_phys_t cab_o;
    uint32_t   cab_index;
    uint32_t   cab_cib_count;
} cib_addr_block_t;
_Static_assert(sizeof(cib_addr_block_t) == 40, "cib_addr_block_t size");

/* NX Reaper */
typedef struct APFS_PACKED {
    obj_phys_t nr_o;
    uint64_t   nr_next_reap_id;
    uint64_t   nr_completed_id;
    uint64_t   nr_head;
    uint64_t   nr_tail;
    uint32_t   nr_flags;
    uint32_t   nr_rlcount;
    uint32_t   nr_type;
    uint32_t   nr_size;
    uint64_t   nr_fs_oid;
    uint64_t   nr_oid;
    uint64_t   nr_xid;
    uint32_t   nr_nrle_flags;
    uint32_t   nr_state_buffer_size;
} nx_reaper_phys_t;
_Static_assert(sizeof(nx_reaper_phys_t) == 112, "nx_reaper_phys_t size");

/* Volume Superblock (APSB) */
typedef struct APFS_PACKED {
    uint8_t  id[APFS_MODIFIED_NAMELEN];
    uint64_t timestamp;
    uint64_t last_xid;
} apfs_modified_by_t;
_Static_assert(sizeof(apfs_modified_by_t) == 48, "apfs_modified_by_t size");

typedef struct APFS_PACKED {
    uint16_t major_version;
    uint16_t minor_version;
    uint32_t cpflags;
    uint32_t persistent_class;
    uint32_t key_os_version;
    uint16_t key_revision;
    uint16_t unused;
} wrapped_meta_crypto_state_t;
_Static_assert(sizeof(wrapped_meta_crypto_state_t) == 20, "wrapped_meta_crypto_state_t size");

typedef struct APFS_PACKED {
    obj_phys_t                  apfs_o;
    uint32_t                    apfs_magic;
    uint32_t                    apfs_fs_index;
    uint64_t                    apfs_features;
    uint64_t                    apfs_readonly_compatible_features;
    uint64_t                    apfs_incompatible_features;
    uint64_t                    apfs_unmount_time;
    uint64_t                    apfs_fs_reserve_block_count;
    uint64_t                    apfs_fs_quota_block_count;
    uint64_t                    apfs_fs_alloc_count;
    wrapped_meta_crypto_state_t apfs_meta_crypto;
    uint32_t                    apfs_root_tree_type;
    uint32_t                    apfs_extentref_tree_type;
    uint32_t                    apfs_snap_meta_tree_type;
    uint64_t                    apfs_omap_oid;
    uint64_t                    apfs_root_tree_oid;
    uint64_t                    apfs_extentref_tree_oid;
    uint64_t                    apfs_snap_meta_tree_oid;
    uint64_t                    apfs_revert_to_xid;
    uint64_t                    apfs_revert_to_sblock_oid;
    uint64_t                    apfs_next_obj_id;
    uint64_t                    apfs_num_files;
    uint64_t                    apfs_num_directories;
    uint64_t                    apfs_num_symlinks;
    uint64_t                    apfs_num_other_fsobjects;
    uint64_t                    apfs_num_snapshots;
    uint64_t                    apfs_total_blocks_alloced;
    uint64_t                    apfs_total_blocks_freed;
    apfs_uuid_t                 apfs_vol_uuid;
    uint64_t                    apfs_last_mod_time;
    uint64_t                    apfs_fs_flags;
    apfs_modified_by_t          apfs_formatted_by;
    apfs_modified_by_t          apfs_modified_by[APFS_MAX_HIST];
    uint8_t                     apfs_volname[APFS_VOLNAME_LEN];
    uint32_t                    apfs_next_doc_id;
    uint16_t                    apfs_role;
    uint16_t                    apfs_reserved;
    uint64_t                    apfs_root_to_xid;
    uint64_t                    apfs_er_state_oid;
    uint64_t                    apfs_cloneinfo_id_epoch;
} apfs_superblock_t;
_Static_assert(sizeof(apfs_superblock_t) == 992, "apfs_superblock_t size");
_Static_assert(offsetof(apfs_superblock_t, apfs_omap_oid) == 128, "apfs_omap_oid offset");
_Static_assert(offsetof(apfs_superblock_t, apfs_root_tree_oid) == 136, "apfs_root_tree_oid offset");
_Static_assert(offsetof(apfs_superblock_t, apfs_extentref_tree_oid) == 144, "apfs_extentref_tree_oid offset");
_Static_assert(offsetof(apfs_superblock_t, apfs_snap_meta_tree_oid) == 152, "apfs_snap_meta_tree_oid offset");
_Static_assert(offsetof(apfs_superblock_t, apfs_volname) == 704, "apfs_volname offset");

/* Catalog (j_*) records */
typedef struct APFS_PACKED {
    uint64_t obj_id_and_type;
} j_key_t;
_Static_assert(sizeof(j_key_t) == 8, "j_key_t size");

typedef struct APFS_PACKED {
    j_key_t hdr;
} j_inode_key_t;
_Static_assert(sizeof(j_inode_key_t) == 8, "j_inode_key_t size");

typedef struct APFS_PACKED {
    uint64_t parent_id;
    uint64_t private_id;
    uint64_t create_time;
    uint64_t mod_time;
    uint64_t change_time;
    uint64_t access_time;
    uint64_t internal_flags;
    union {
        int32_t nchildren;
        int32_t nlink;
    };
    uint32_t default_protection_class;
    uint32_t write_generation_counter;
    uint32_t bsd_flags;
    uint32_t owner;
    uint32_t group;
    uint16_t mode;
    uint16_t pad1;
    uint64_t uncompressed_size;
} j_inode_val_t;
_Static_assert(sizeof(j_inode_val_t) == 92, "j_inode_val_t size");
_Static_assert(offsetof(j_inode_val_t, mode) == 80, "j_inode_val_t.mode offset");
_Static_assert(offsetof(j_inode_val_t, uncompressed_size) == 84, "j_inode_val_t.uncompressed_size offset");

typedef struct APFS_PACKED {
    uint16_t xf_num_exts;
    uint16_t xf_used_data;
} xf_blob_t;
_Static_assert(sizeof(xf_blob_t) == 4, "xf_blob_t size");

typedef struct APFS_PACKED {
    uint8_t  x_type;
    uint8_t  x_flags;
    uint16_t x_size;
} x_field_t;
_Static_assert(sizeof(x_field_t) == 4, "x_field_t size");

typedef struct APFS_PACKED {
    uint64_t size;
    uint64_t alloced_size;
    uint64_t default_crypto_id;
    uint64_t total_bytes_written;
    uint64_t total_bytes_read;
} j_dstream_t;
_Static_assert(sizeof(j_dstream_t) == 40, "j_dstream_t size");

typedef struct APFS_PACKED {
    j_key_t hdr;
} j_dstream_id_key_t;
_Static_assert(sizeof(j_dstream_id_key_t) == 8, "j_dstream_id_key_t size");

typedef struct APFS_PACKED {
    uint32_t refcnt;
} j_dstream_id_val_t;
_Static_assert(sizeof(j_dstream_id_val_t) == 4, "j_dstream_id_val_t size");

typedef struct APFS_PACKED {
    j_key_t  hdr;
    uint64_t logical_addr;
} j_file_extent_key_t;
_Static_assert(sizeof(j_file_extent_key_t) == 16, "j_file_extent_key_t size");

typedef struct APFS_PACKED {
    uint64_t len_and_flags;
    uint64_t phys_block_num;
    uint64_t crypto_id;
} j_file_extent_val_t;
_Static_assert(sizeof(j_file_extent_val_t) == 24, "j_file_extent_val_t size");
_Static_assert(offsetof(j_file_extent_val_t, phys_block_num) == 8, "phys_block_num offset");

typedef struct APFS_PACKED {
    j_key_t  hdr;
    uint16_t name_len;
} j_drec_key_t;
_Static_assert(sizeof(j_drec_key_t) == 10, "j_drec_key_t size");

typedef struct APFS_PACKED {
    j_key_t  hdr;
    uint32_t name_len_and_hash;
} j_drec_hashed_key_t;
_Static_assert(sizeof(j_drec_hashed_key_t) == 12, "j_drec_hashed_key_t size");
_Static_assert(offsetof(j_drec_hashed_key_t, name_len_and_hash) == 8, "name_len_and_hash offset");

typedef struct APFS_PACKED {
    uint64_t file_id;
    uint64_t date_added;
    uint16_t flags;
} j_drec_val_t;
_Static_assert(sizeof(j_drec_val_t) == 18, "j_drec_val_t size");

typedef struct APFS_PACKED {
    j_key_t  hdr;
    uint16_t name_len;
} j_xattr_key_t;
_Static_assert(sizeof(j_xattr_key_t) == 10, "j_xattr_key_t size");

typedef struct APFS_PACKED {
    uint16_t flags;
    uint16_t xdata_len;
} j_xattr_val_t;
_Static_assert(sizeof(j_xattr_val_t) == 4, "j_xattr_val_t size");

typedef struct APFS_PACKED {
    uint64_t    xattr_obj_id;
    j_dstream_t dstream;
} j_xattr_dstream_t;
_Static_assert(sizeof(j_xattr_dstream_t) == 48, "j_xattr_dstream_t size");

typedef struct APFS_PACKED {
    j_key_t  hdr;
    uint64_t sibling_id;
} j_sibling_key_t;
_Static_assert(sizeof(j_sibling_key_t) == 16, "j_sibling_key_t size");

typedef struct APFS_PACKED {
    uint64_t parent_id;
    uint16_t name_len;
} j_sibling_val_t;
_Static_assert(sizeof(j_sibling_val_t) == 10, "j_sibling_val_t size");

typedef struct APFS_PACKED {
    j_key_t hdr;
} j_sibling_map_key_t;
_Static_assert(sizeof(j_sibling_map_key_t) == 8, "j_sibling_map_key_t size");

typedef struct APFS_PACKED {
    uint64_t file_id;
} j_sibling_map_val_t;
_Static_assert(sizeof(j_sibling_map_val_t) == 8, "j_sibling_map_val_t size");

/* Physical Extent Reference Tree */
typedef struct APFS_PACKED {
    j_key_t hdr;
} j_phys_ext_key_t;
_Static_assert(sizeof(j_phys_ext_key_t) == 8, "j_phys_ext_key_t size");

typedef struct APFS_PACKED {
    uint64_t len_and_kind;
    uint64_t owning_obj_id;
    int32_t  refcnt;
} j_phys_ext_val_t;
_Static_assert(sizeof(j_phys_ext_val_t) == 20, "j_phys_ext_val_t size");
_Static_assert(offsetof(j_phys_ext_val_t, refcnt) == 16, "j_phys_ext_val_t.refcnt offset");

/* Snapshot Metadata Tree */
typedef struct APFS_PACKED {
    j_key_t hdr;
} j_snap_metadata_key_t;
_Static_assert(sizeof(j_snap_metadata_key_t) == 8, "j_snap_metadata_key_t size");

typedef struct APFS_PACKED {
    uint64_t extentref_tree_oid;
    uint64_t sblock_oid;
    uint64_t create_time;
    uint64_t change_time;
    uint64_t inum;
    uint32_t extentref_tree_type;
    uint32_t flags;
    uint16_t name_len;
} j_snap_metadata_val_t;
_Static_assert(sizeof(j_snap_metadata_val_t) == 50, "j_snap_metadata_val_t size");
_Static_assert(offsetof(j_snap_metadata_val_t, name_len) == 48, "j_snap_metadata_val_t.name_len offset");

typedef struct APFS_PACKED {
    j_key_t  hdr;
    uint16_t name_len;
} j_snap_name_key_t;
_Static_assert(sizeof(j_snap_name_key_t) == 10, "j_snap_name_key_t size");

typedef struct APFS_PACKED {
    uint64_t snap_xid;
} j_snap_name_val_t;
_Static_assert(sizeof(j_snap_name_val_t) == 8, "j_snap_name_val_t size");

#ifdef __cplusplus
}
#endif

#endif /* LIBAPFS_APFS_TYPES_H */
