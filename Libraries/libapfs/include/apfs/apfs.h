/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Public freestanding C11 API for EdenOS libapfs core library.
 * Zero libc/POSIX/C++ runtime assumptions; all I/O and allocation go through apfs_ops_t.
 */

#ifndef LIBAPFS_APFS_H
#define LIBAPFS_APFS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>
#include <apfs/apfs_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Error Codes (0 = success, negative = error)
 * ========================================================================= */

typedef enum {
    APFS_OK              =   0,
    APFS_ERR_IO          =  -1,
    APFS_ERR_NOMEM       =  -2,
    APFS_ERR_INVAL       =  -3,
    APFS_ERR_NOENT       =  -4,
    APFS_ERR_EXIST       =  -5,
    APFS_ERR_NOSPC       =  -6,
    APFS_ERR_NOTDIR      =  -7,
    APFS_ERR_ISDIR       =  -8,
    APFS_ERR_NOTEMPTY    =  -9,
    APFS_ERR_CKSUM       = -10,
    APFS_ERR_CORRUPT     = -11,
    APFS_ERR_ROFS        = -12,
    APFS_ERR_RANGE       = -13,
    APFS_ERR_BUSY        = -14,
    APFS_ERR_NOTSUP      = -15,
    APFS_ERR_NAMETOOLONG = -16,
    APFS_ERR_DEPTH       = -17
} apfs_err_t;

/* =========================================================================
 * Caller-Provided Platform Operations Vtable (Kernel or Userspace)
 * ========================================================================= */

typedef struct apfs_ops {
    void *user_ctx;

    /* Block device byte-offset I/O (returns 0 on success, negative on error) */
    int  (*read)(void *ctx, uint64_t byte_off, void *buf, size_t len);
    int  (*write)(void *ctx, uint64_t byte_off, const void *buf, size_t len);
    int  (*flush)(void *ctx);

    /* Memory allocation */
    void *(*alloc)(void *ctx, size_t size);
    void  (*free)(void *ctx, void *ptr);

    /* Optional wall-clock nanoseconds since Unix epoch */
    uint64_t (*now_ns)(void *ctx);

    /* Optional random bytes (for UUID generation) */
    void (*random_bytes)(void *ctx, void *buf, size_t len);

    /* Optional diagnostic logger */
    void (*log)(void *ctx, int level, const char *msg);

    /* Optional decmpfs decompression hooks (bound to in-tree zlib & contrib/lzfse) */
    int (*inflate)(void *ctx, uint8_t *dst, size_t dst_cap,
                   const uint8_t *src, size_t src_len, size_t *out_len);
    int (*lzvn_decode)(void *ctx, uint8_t *dst, size_t dst_cap,
                       const uint8_t *src, size_t src_len, size_t *out_len);
    int (*lzfse_decode)(void *ctx, uint8_t *dst, size_t dst_cap,
                        const uint8_t *src, size_t src_len, size_t *out_len);
} apfs_ops_t;

/* =========================================================================
 * Opaque Handles & Public Info Structs
 * ========================================================================= */

typedef struct apfs_container apfs_container_t;
typedef struct apfs_volume    apfs_volume_t;

typedef struct apfs_container_info {
    uint32_t    block_size;
    uint64_t    block_count;
    uint64_t    free_blocks;
    uint64_t    xid;
    uint64_t    next_xid;
    uint32_t    max_volumes;
    uint32_t    volume_count;
    apfs_uuid_t uuid;
} apfs_container_info_t;

typedef struct apfs_volume_info {
    uint32_t    fs_index;
    uint64_t    vol_oid;
    uint64_t    xid;
    uint64_t    snap_xid; /* 0 if live volume, >0 if mounted snapshot */
    uint64_t    num_files;
    uint64_t    num_directories;
    uint64_t    num_symlinks;
    uint64_t    num_snapshots;
    uint64_t    alloc_blocks;
    uint64_t    features;
    uint64_t    incompatible_features;
    uint64_t    fs_flags;
    uint16_t    role;
    apfs_uuid_t uuid;
    char        name[APFS_VOLNAME_LEN];
} apfs_volume_info_t;

typedef struct apfs_stat {
    uint64_t ino;
    uint64_t parent_id;
    uint64_t private_id;
    uint64_t size;
    uint64_t alloced_size;
    uint64_t create_time_ns;
    uint64_t mod_time_ns;
    uint64_t change_time_ns;
    uint64_t access_time_ns;
    uint32_t nlink;
    uint32_t uid;
    uint32_t gid;
    uint32_t bsd_flags;
    uint16_t mode;
    bool     is_compressed;
} apfs_stat_t;

typedef struct apfs_dirent {
    uint64_t ino;
    uint64_t date_added;
    uint8_t  type; /* APFS_DT_* */
    char     name[256];
} apfs_dirent_t;

typedef struct apfs_snapshot_info {
    uint64_t snap_xid;
    uint64_t create_time;
    uint64_t change_time;
    uint64_t sblock_oid;
    uint32_t flags;
    char     name[256];
} apfs_snapshot_info_t;

/* Format options */
typedef struct apfs_format_container_opts {
    uint32_t block_size;   /* 0 -> default 4096 */
    uint64_t block_count;  /* total blocks in container */
    uint64_t part_offset;  /* byte offset of container on device */
} apfs_format_container_opts_t;

typedef struct apfs_format_volume_opts {
    const char *name;
    bool        case_sensitive; /* false = macOS default case-insensitive */
    uint16_t    role;           /* APFS_VOL_ROLE_* */
} apfs_format_volume_opts_t;

/* Setattr mask */
#define APFS_SETATTR_MODE   (1U << 0)
#define APFS_SETATTR_UID    (1U << 1)
#define APFS_SETATTR_GID    (1U << 2)
#define APFS_SETATTR_MTIME  (1U << 3)
#define APFS_SETATTR_ATIME  (1U << 4)
#define APFS_SETATTR_CTIME  (1U << 5)
#define APFS_SETATTR_FLAGS  (1U << 6)

typedef struct apfs_setattr_req {
    uint32_t mask;
    uint16_t mode;
    uint32_t uid;
    uint32_t gid;
    uint32_t bsd_flags;
    uint64_t mtime_ns;
    uint64_t atime_ns;
    uint64_t ctime_ns;
} apfs_setattr_req_t;

/* Verifier / fsck report */
typedef struct apfs_fsck_report {
    uint32_t errors;
    uint32_t warnings;
    uint32_t repaired;
    uint64_t checked_blocks;
    uint64_t checked_inodes;
    uint64_t checked_extents;
    uint64_t checked_snapshots;
    bool     nxsb_ok;
    bool     spaceman_ok;
    bool     omap_ok;
    bool     catalog_ok;
    bool     extentref_ok;
    bool     snapshots_ok;
} apfs_fsck_report_t;

/* =========================================================================
 * 1. Checksum & UTF-8 / CRC32C Utilities
 * ========================================================================= */

uint64_t apfs_fletcher64_compute(const uint8_t *blk, size_t block_size);
bool     apfs_fletcher64_verify(const uint8_t *blk, size_t block_size);
void     apfs_fletcher64_stamp(uint8_t *blk, size_t block_size);

uint32_t apfs_crc32c(uint32_t init_crc, const uint8_t *data, size_t len);
uint32_t apfs_hash_filename(const char *name, size_t name_len, bool case_insensitive);
int      apfs_name_compare(const char *a, size_t a_len,
                           const char *b, size_t b_len,
                           bool case_insensitive);

/* =========================================================================
 * 2. Container & Checkpoint Ring API
 * ========================================================================= */

int apfs_format_container(const apfs_ops_t *ops,
                          const apfs_format_container_opts_t *opts);

int apfs_container_open(const apfs_ops_t *ops,
                        uint64_t part_offset,
                        bool read_only,
                        apfs_container_t **out_nx);

void apfs_container_close(apfs_container_t *nx);

int apfs_container_get_info(const apfs_container_t *nx,
                            apfs_container_info_t *out_info);

int apfs_container_commit(apfs_container_t *nx);

/* =========================================================================
 * 3. Volume API
 * ========================================================================= */

int apfs_format_volume(apfs_container_t *nx,
                       const apfs_format_volume_opts_t *opts,
                       uint32_t *out_vol_index);

int apfs_volume_open(apfs_container_t *nx,
                     uint32_t vol_index,
                     bool read_only,
                     apfs_volume_t **out_vol);

int apfs_volume_open_snapshot(apfs_container_t *nx,
                              uint32_t vol_index,
                              const char *snap_name,
                              apfs_volume_t **out_vol);

void apfs_volume_close(apfs_volume_t *vol);

int apfs_volume_get_info(const apfs_volume_t *vol,
                         apfs_volume_info_t *out_info);

int apfs_volume_commit(apfs_volume_t *vol);

/* =========================================================================
 * 4. Catalog & POSIX File/Dir/Xattr/Hardlink Operations
 * ========================================================================= */

int apfs_stat_inode(apfs_volume_t *vol, uint64_t ino, apfs_stat_t *out_st);
int apfs_lookup(apfs_volume_t *vol, uint64_t dir_ino, const char *name, uint64_t *out_ino);
int apfs_resolve_path(apfs_volume_t *vol, const char *path, uint64_t *out_ino);

typedef bool (*apfs_readdir_cb_t)(const apfs_dirent_t *ent, void *ctx);
int apfs_readdir(apfs_volume_t *vol, uint64_t dir_ino, apfs_readdir_cb_t cb, void *ctx);

int apfs_create_file(apfs_volume_t *vol, uint64_t dir_ino, const char *name,
                     uint16_t mode, uint32_t uid, uint32_t gid, uint64_t *out_ino);
int apfs_mkdir(apfs_volume_t *vol, uint64_t dir_ino, const char *name,
               uint16_t mode, uint32_t uid, uint32_t gid, uint64_t *out_ino);
int apfs_symlink(apfs_volume_t *vol, uint64_t dir_ino, const char *name,
                 const char *target, uint32_t uid, uint32_t gid, uint64_t *out_ino);
int apfs_readlink(apfs_volume_t *vol, uint64_t ino, char *buf, size_t buf_cap, size_t *out_len);
int apfs_link(apfs_volume_t *vol, uint64_t target_ino, uint64_t dir_ino, const char *name);
int apfs_unlink(apfs_volume_t *vol, uint64_t dir_ino, const char *name);
int apfs_rmdir(apfs_volume_t *vol, uint64_t dir_ino, const char *name);
int apfs_rename(apfs_volume_t *vol, uint64_t old_dir_ino, const char *old_name,
                uint64_t new_dir_ino, const char *new_name);
int apfs_setattr(apfs_volume_t *vol, uint64_t ino, const apfs_setattr_req_t *req);

int apfs_read_file(apfs_volume_t *vol, uint64_t ino, uint64_t offset,
                   void *buf, size_t len, size_t *out_read);
int apfs_write_file(apfs_volume_t *vol, uint64_t ino, uint64_t offset,
                    const void *buf, size_t len, size_t *out_written);
int apfs_truncate_file(apfs_volume_t *vol, uint64_t ino, uint64_t new_size);

int apfs_getxattr(apfs_volume_t *vol, uint64_t ino, const char *name,
                  void *buf, size_t buf_cap, size_t *out_len);
int apfs_setxattr(apfs_volume_t *vol, uint64_t ino, const char *name,
                  const void *data, size_t len);
int apfs_removexattr(apfs_volume_t *vol, uint64_t ino, const char *name);
typedef bool (*apfs_listxattr_cb_t)(const char *name, void *ctx);
int apfs_listxattr(apfs_volume_t *vol, uint64_t ino, apfs_listxattr_cb_t cb, void *ctx);

/* =========================================================================
 * 5. COW Clonefile & Snapshot Operations
 * ========================================================================= */

int apfs_clonefile(apfs_volume_t *vol, uint64_t src_ino,
                   uint64_t dst_dir_ino, const char *dst_name,
                   uint64_t *out_dst_ino);

int apfs_snapshot_create(apfs_volume_t *vol, const char *name, uint64_t *out_snap_xid);
int apfs_snapshot_lookup(apfs_volume_t *vol, const char *name, apfs_snapshot_info_t *out_info);
typedef bool (*apfs_snapshot_list_cb_t)(const apfs_snapshot_info_t *info, void *ctx);
int apfs_snapshot_list(apfs_volume_t *vol, apfs_snapshot_list_cb_t cb, void *ctx);
int apfs_snapshot_rename(apfs_volume_t *vol, const char *old_name, const char *new_name);
int apfs_snapshot_delete(apfs_volume_t *vol, const char *name);
int apfs_snapshot_revert(apfs_volume_t *vol, const char *name);

/* =========================================================================
 * 6. Transparent com.apple.decmpfs Decompression
 * ========================================================================= */

bool apfs_decmpfs_is_compressed(apfs_volume_t *vol, uint64_t ino, uint64_t *out_uncomp_size);
int  apfs_decmpfs_read(apfs_volume_t *vol, uint64_t ino, uint64_t offset,
                       void *buf, size_t len, size_t *out_read);

/* =========================================================================
 * 7. Multi-Pass Integrity Verifier & Repair API (for fsck_apfs)
 * ========================================================================= */

int apfs_fsck_verify(const apfs_ops_t *ops, uint64_t part_offset,
                     apfs_fsck_report_t *out_report);

int apfs_fsck_repair(const apfs_ops_t *ops, uint64_t part_offset,
                     apfs_fsck_report_t *out_report);

#ifdef __cplusplus
}
#endif

#endif /* LIBAPFS_APFS_H */
