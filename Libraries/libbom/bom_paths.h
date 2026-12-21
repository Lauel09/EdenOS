/* SPDX-License-Identifier: MPL-2.0 */
/*
 * bom_paths.h -- Apple BOMStore Paths / BomInfo / Size64 / HLIndex
 * read/write helpers and POSIX cksum CRC-32 over in-tree xcbuild/libbom.
 */

#ifndef _BOM_PATHS_H
#define _BOM_PATHS_H

#include <bom/bom.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum bom_path_type {
    BOM_PATH_TYPE_FILE      = 1,
    BOM_PATH_TYPE_DIRECTORY = 2,
    BOM_PATH_TYPE_LINK      = 3,
    BOM_PATH_TYPE_DEVICE    = 4,
};

struct bom_path_entry {
    uint32_t    id;
    uint32_t    parent_id;
    const char *path;
    uint8_t     type;
    uint16_t    architecture;
    uint16_t    mode;
    uint32_t    uid;
    uint32_t    gid;
    uint32_t    mtime;
    uint64_t    size;
    uint32_t    checksum;
    uint32_t    dev_type;
    const char *link_target;
    bool        is_hardlink;
};

struct bom_create_opts {
    bool     override_uid;
    uint32_t uid;
    bool     override_gid;
    uint32_t gid;
    bool     simplified; /* -s: skip checksum computation */
};

typedef int (*bom_path_entry_cb)(const struct bom_path_entry *entry, void *user);

/* POSIX cksum CRC-32 (polynomial 0x04C11DB7, appends length octets LSB-first). */
uint32_t bom_cksum_crc32(const void *data, size_t len);
int      bom_cksum_file(const char *path, uint32_t *out_crc, uint64_t *out_size);

/* Iterate all paths in a loaded BOMStore ("Paths" + "Size64" + "HLIndex"). */
int bom_paths_iterate(struct bom_context *ctx, bom_path_entry_cb cb, void *user);

/* Create an Apple-compatible BOMStore from a directory tree or filelist. */
int bom_create_from_dir(const char *root_dir, const char *out_bom_path,
                        const struct bom_create_opts *opts);
int bom_create_from_filelist(const char *filelist_path, const char *out_bom_path,
                             const struct bom_create_opts *opts);

#ifdef __cplusplus
}
#endif

#endif /* _BOM_PATHS_H */
