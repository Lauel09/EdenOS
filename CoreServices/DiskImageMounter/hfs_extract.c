/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Minimal, clean read-only HFS+ / HFSX volume extractor (Apple TN1150).
 * Used by DiskImageMounter.app to stage extracted HFS+ disk image partitions
 * under /Volumes/<VolumeName> preserving symlinks and POSIX permissions.
 */

#include "hfs_extract.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define HFSPLUS_SIG_WORD       0x482B /* 'H+' */
#define HFSX_SIG_WORD          0x4858 /* 'HX' */
#define HFS_WRAPPER_SIG_WORD   0x4244 /* 'BD' */

#define HFS_ROOT_FOLDER_ID     2u
#define HFS_EXTENTS_FILE_ID    3u
#define HFS_CATALOG_FILE_ID    4u

#define HFS_REC_FOLDER         1
#define HFS_REC_FILE           2
#define HFS_REC_FOLDER_THREAD  3
#define HFS_REC_FILE_THREAD    4

#define HFS_BT_LEAF_NODE      (-1)
#define HFS_SYMLINK_TYPE       0x736C6E6Bu /* 'slnk' */
#define HFS_SYMLINK_CREATOR    0x72686170u /* 'rhap' */

typedef struct {
    uint32_t start_block;
    uint32_t block_count;
} hfs_extent_t;

typedef struct {
    uint64_t logical_size;
    uint32_t clump_size;
    uint32_t total_blocks;
    hfs_extent_t extents[8];
} hfs_fork_t;

typedef struct {
    int fd;
    uint64_t embed_offset;
    uint32_t block_size;
    hfs_fork_t extents_fork;
    hfs_fork_t catalog_fork;
    uint16_t ext_node_size;
    uint32_t ext_first_leaf;
    bool has_extents_bt;
} hfs_vol_t;

typedef struct {
    uint32_t cnid;
    uint32_t parent_id;
    char *name;
    uint16_t mode;
} hfs_dir_entry_t;

typedef struct {
    uint32_t cnid;
    uint32_t parent_id;
    char *name;
    uint16_t mode;
    bool is_symlink;
    hfs_fork_t data_fork;
} hfs_file_entry_t;

static uint16_t be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint64_t be64(const uint8_t *p) {
    return ((uint64_t)be32(p) << 32) | (uint64_t)be32(p + 4);
}

static int pread_full(int fd, void *buf, size_t len, uint64_t off) {
    uint8_t *dst = (uint8_t *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = pread(fd, dst + done, len - done, (off_t)(off + done));
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        done += (size_t)n;
    }
    return 0;
}

static void parse_fork(const uint8_t *p, hfs_fork_t *f) {
    f->logical_size = be64(p);
    f->clump_size = be32(p + 8);
    f->total_blocks = be32(p + 12);
    for (int i = 0; i < 8; i++) {
        f->extents[i].start_block = be32(p + 16 + i * 8);
        f->extents[i].block_count = be32(p + 20 + i * 8);
    }
}

/* Converts HFS+ UTF-16BE string (char_count code units) to newly allocated UTF-8 string. */
static char *utf16be_to_utf8(const uint8_t *src, uint16_t char_count) {
    size_t cap = (size_t)char_count * 4 + 1;
    char *out = (char *)malloc(cap);
    if (!out) return NULL;
    size_t o = 0;
    for (uint16_t i = 0; i < char_count; i++) {
        uint32_t cp = be16(src + (size_t)i * 2);
        if (cp >= 0xD800 && cp <= 0xDBFF && (uint16_t)(i + 1) < char_count) {
            uint32_t lo = be16(src + (size_t)(i + 1) * 2);
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                i++;
            }
        }
        /* Replace HFS+ ':' (POSIX '/') safely */
        if (cp == '/') cp = ':';
        if (cp < 0x80) {
            out[o++] = (char)cp;
        } else if (cp < 0x800) {
            out[o++] = (char)(0xC0 | (cp >> 6));
            out[o++] = (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out[o++] = (char)(0xE0 | (cp >> 12));
            out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (cp & 0x3F));
        } else {
            out[o++] = (char)(0xF0 | (cp >> 18));
            out[o++] = (char)(0x80 | ((cp >> 12) & 0x3F));
            out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    out[o] = '\0';
    return out;
}

static bool is_safe_component(const char *name) {
    if (!name || name[0] == '\0') return false;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return false;
    if (strchr(name, '/') != NULL) return false;
    return true;
}

static int read_fork_bytes_no_overflow(const hfs_vol_t *v, const hfs_fork_t *fork,
                                       uint64_t offset, void *buf, size_t len) {
    uint8_t *dst = (uint8_t *)buf;
    size_t remaining = len;
    uint64_t cur_off = offset;
    uint64_t block_pos = 0;

    for (int i = 0; i < 8 && remaining > 0; i++) {
        uint32_t sb = fork->extents[i].start_block;
        uint32_t bc = fork->extents[i].block_count;
        if (bc == 0) break;
        uint64_t ext_bytes = (uint64_t)bc * (uint64_t)v->block_size;
        if (cur_off < block_pos + ext_bytes) {
            uint64_t in_ext = cur_off - block_pos;
            size_t avail = (size_t)(ext_bytes - in_ext);
            size_t take = remaining < avail ? remaining : avail;
            uint64_t disk_off = v->embed_offset + (uint64_t)sb * (uint64_t)v->block_size + in_ext;
            if (pread_full(v->fd, dst, take, disk_off) != 0) return -1;
            dst += take;
            cur_off += take;
            remaining -= take;
        }
        block_pos += ext_bytes;
    }
    return remaining == 0 ? 0 : -1;
}

static int lookup_overflow_extents(const hfs_vol_t *v, uint32_t file_id,
                                   uint32_t start_block, hfs_extent_t out_ext[8]) {
    if (!v->has_extents_bt || v->ext_node_size < 512) return -1;
    uint8_t *node = (uint8_t *)malloc(v->ext_node_size);
    if (!node) return -1;

    uint32_t cur = v->ext_first_leaf;
    uint32_t guard = 0;
    int found = -1;

    while (cur != 0 && guard++ < 65536) {
        uint64_t off = (uint64_t)cur * (uint64_t)v->ext_node_size;
        if (read_fork_bytes_no_overflow(v, &v->extents_fork, off, node, v->ext_node_size) != 0) {
            break;
        }
        int8_t kind = (int8_t)node[8];
        uint16_t nrec = be16(node + 10);
        uint32_t flink = be32(node);
        if (kind == HFS_BT_LEAF_NODE) {
            for (uint16_t r = 0; r < nrec; r++) {
                uint16_t rec_off = be16(node + v->ext_node_size - 2 * (r + 1));
                if ((size_t)rec_off + 12 + 64 > v->ext_node_size) continue;
                const uint8_t *kp = node + rec_off;
                uint16_t klen = be16(kp);
                if (klen < 10 || (size_t)rec_off + 2 + klen + 64 > v->ext_node_size) continue;
                uint8_t fork_type = kp[2];
                uint32_t fid = be32(kp + 4);
                uint32_t sb = be32(kp + 8);
                if (fork_type == 0 && fid == file_id && sb == start_block) {
                    const uint8_t *ep = kp + 2 + klen;
                    for (int i = 0; i < 8; i++) {
                        out_ext[i].start_block = be32(ep + i * 8);
                        out_ext[i].block_count = be32(ep + i * 8 + 4);
                    }
                    found = 0;
                    break;
                }
            }
        }
        if (found == 0) break;
        cur = flink;
    }

    free(node);
    return found;
}

static int read_fork_bytes(const hfs_vol_t *v, uint32_t file_id, const hfs_fork_t *fork,
                           uint64_t offset, void *buf, size_t len) {
    uint8_t *dst = (uint8_t *)buf;
    size_t remaining = len;
    uint64_t cur_off = offset;

    hfs_extent_t cur_ext[8];
    memcpy(cur_ext, fork->extents, sizeof(cur_ext));
    uint32_t ext_base_block = 0;

    while (remaining > 0) {
        uint32_t group_blocks = 0;
        for (int i = 0; i < 8 && remaining > 0; i++) {
            uint32_t sb = cur_ext[i].start_block;
            uint32_t bc = cur_ext[i].block_count;
            if (bc == 0) break;
            uint64_t ext_start_byte = (uint64_t)(ext_base_block + group_blocks) * (uint64_t)v->block_size;
            uint64_t ext_bytes = (uint64_t)bc * (uint64_t)v->block_size;
            if (cur_off >= ext_start_byte && cur_off < ext_start_byte + ext_bytes) {
                uint64_t in_ext = cur_off - ext_start_byte;
                size_t avail = (size_t)(ext_bytes - in_ext);
                size_t take = remaining < avail ? remaining : avail;
                uint64_t disk_off = v->embed_offset + (uint64_t)sb * (uint64_t)v->block_size + in_ext;
                if (pread_full(v->fd, dst, take, disk_off) != 0) return -1;
                dst += take;
                cur_off += take;
                remaining -= take;
            }
            group_blocks += bc;
        }
        if (remaining == 0) break;
        if (group_blocks == 0) return -1;
        ext_base_block += group_blocks;
        if (ext_base_block >= fork->total_blocks) return -1;
        if (lookup_overflow_extents(v, file_id, ext_base_block, cur_ext) != 0) return -1;
    }
    return 0;
}

static int hfs_open_volume(const char *image_path, hfs_vol_t *v) {
    memset(v, 0, sizeof(*v));
    v->fd = open(image_path, O_RDONLY);
    if (v->fd < 0) return -1;

    uint8_t hdr[512];
    if (pread_full(v->fd, hdr, sizeof(hdr), 1024) != 0) {
        close(v->fd);
        return -1;
    }

    uint16_t sig = be16(hdr);
    if (sig == HFS_WRAPPER_SIG_WORD) {
        uint32_t al_blk_siz = be32(hdr + 20);
        uint16_t al_blk_st = be16(hdr + 28);
        uint16_t emb_sig = be16(hdr + 124);
        uint16_t emb_start = be16(hdr + 126);
        if (emb_sig != HFSPLUS_SIG_WORD && emb_sig != HFSX_SIG_WORD) {
            close(v->fd);
            return -1;
        }
        v->embed_offset = (uint64_t)al_blk_st * 512ULL + (uint64_t)emb_start * (uint64_t)al_blk_siz;
        if (pread_full(v->fd, hdr, sizeof(hdr), v->embed_offset + 1024) != 0) {
            close(v->fd);
            return -1;
        }
        sig = be16(hdr);
    }

    if (sig != HFSPLUS_SIG_WORD && sig != HFSX_SIG_WORD) {
        close(v->fd);
        return -1;
    }

    v->block_size = be32(hdr + 40);
    if (v->block_size < 512 || v->block_size > (1u << 24)) {
        close(v->fd);
        return -1;
    }

    parse_fork(hdr + 192, &v->extents_fork);
    parse_fork(hdr + 272, &v->catalog_fork);

    /* Probe extents overflow B-tree header if non-empty */
    if (v->extents_fork.logical_size >= 512) {
        uint8_t ebth[64];
        if (read_fork_bytes_no_overflow(v, &v->extents_fork, 0, ebth, sizeof(ebth)) == 0) {
            uint16_t ns = be16(ebth + 14 + 18);
            uint32_t fl = be32(ebth + 14 + 10);
            if (ns >= 512 && ns <= 65535 && fl != 0) {
                v->ext_node_size = ns;
                v->ext_first_leaf = fl;
                v->has_extents_bt = true;
            }
        }
    }

    return 0;
}

static void hfs_close_volume(hfs_vol_t *v) {
    if (v->fd >= 0) {
        close(v->fd);
        v->fd = -1;
    }
}

bool hfs_is_raw_volume(const char *image_path) {
    hfs_vol_t v;
    if (hfs_open_volume(image_path, &v) != 0) return false;
    hfs_close_volume(&v);
    return true;
}

int hfs_read_volume_name(const char *image_path, char *out_name, size_t out_name_size) {
    if (!out_name || out_name_size < 2) return -1;
    out_name[0] = '\0';

    hfs_vol_t v;
    if (hfs_open_volume(image_path, &v) != 0) return -1;

    uint8_t bth[64];
    if (read_fork_bytes(&v, HFS_CATALOG_FILE_ID, &v.catalog_fork, 0, bth, sizeof(bth)) != 0) {
        hfs_close_volume(&v);
        return -1;
    }
    uint16_t node_size = be16(bth + 14 + 18);
    uint32_t cur = be32(bth + 14 + 10);
    if (node_size < 512) {
        hfs_close_volume(&v);
        return -1;
    }

    uint8_t *node = (uint8_t *)malloc(node_size);
    if (!node) {
        hfs_close_volume(&v);
        return -1;
    }

    int rc = -1;
    uint32_t guard = 0;
    while (cur != 0 && guard++ < 65536) {
        uint64_t off = (uint64_t)cur * (uint64_t)node_size;
        if (read_fork_bytes(&v, HFS_CATALOG_FILE_ID, &v.catalog_fork, off, node, node_size) != 0) break;
        int8_t kind = (int8_t)node[8];
        uint16_t nrec = be16(node + 10);
        uint32_t flink = be32(node);
        if (kind == HFS_BT_LEAF_NODE) {
            for (uint16_t r = 0; r < nrec; r++) {
                uint16_t rec_off = be16(node + node_size - 2 * (r + 1));
                if ((size_t)rec_off + 8 > node_size) continue;
                const uint8_t *kp = node + rec_off;
                uint16_t klen = be16(kp);
                uint32_t parent_id = be32(kp + 2);
                uint16_t name_len = be16(kp + 6);
                size_t data_off = (size_t)rec_off + 2 + klen;
                if (data_off + 10 > node_size) continue;
                const uint8_t *dp = node + data_off;
                int16_t rec_type = (int16_t)be16(dp);
                if (rec_type == HFS_REC_FOLDER_THREAD && parent_id == HFS_ROOT_FOLDER_ID && name_len == 0) {
                    uint16_t vlen = be16(dp + 8);
                    if (data_off + 10 + (size_t)vlen * 2 <= node_size) {
                        char *vname = utf16be_to_utf8(dp + 10, vlen);
                        if (vname && vname[0]) {
                            snprintf(out_name, out_name_size, "%s", vname);
                            rc = 0;
                        }
                        free(vname);
                    }
                    break;
                }
            }
        }
        if (rc == 0) break;
        cur = flink;
    }

    free(node);
    hfs_close_volume(&v);
    return rc;
}

static int mkdir_p(const char *path, mode_t mode) {
    char tmp[4096];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(tmp)) return -1;
    memcpy(tmp, path, len + 1);
    for (size_t i = 1; i < len; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
            tmp[i] = '/';
        }
    }
    if (mkdir(tmp, mode) != 0 && errno != EEXIST) return -1;
    return 0;
}

static const hfs_dir_entry_t *find_dir(const hfs_dir_entry_t *dirs, size_t ndirs, uint32_t cnid) {
    for (size_t i = 0; i < ndirs; i++) {
        if (dirs[i].cnid == cnid) return &dirs[i];
    }
    return NULL;
}

static int build_rel_path(const hfs_dir_entry_t *dirs, size_t ndirs,
                          uint32_t parent_id, const char *leaf_name,
                          char *out, size_t out_size) {
    const char *parts[128];
    int depth = 0;
    if (leaf_name && leaf_name[0]) {
        if (!is_safe_component(leaf_name)) return -1;
        parts[depth++] = leaf_name;
    }
    uint32_t cur = parent_id;
    int guard = 0;
    while (cur != HFS_ROOT_FOLDER_ID && cur != 1u && cur != 0u && guard++ < 120) {
        const hfs_dir_entry_t *d = find_dir(dirs, ndirs, cur);
        if (!d || !is_safe_component(d->name)) return -1;
        if (depth >= 128) return -1;
        parts[depth++] = d->name;
        cur = d->parent_id;
    }
    if (cur != HFS_ROOT_FOLDER_ID) return -1;

    size_t pos = 0;
    out[0] = '\0';
    for (int i = depth - 1; i >= 0; i--) {
        size_t n = strlen(parts[i]);
        if (pos + (pos > 0 ? 1 : 0) + n + 1 >= out_size) return -1;
        if (pos > 0) out[pos++] = '/';
        memcpy(out + pos, parts[i], n);
        pos += n;
        out[pos] = '\0';
    }
    return 0;
}

int hfs_extract_volume(const char *image_path,
                       const char *dest_dir,
                       char *err_buf,
                       size_t err_buf_size) {
    hfs_vol_t v;
    if (hfs_open_volume(image_path, &v) != 0) {
        if (err_buf) snprintf(err_buf, err_buf_size, "Not a valid HFS+/HFSX volume: %s", image_path);
        return -1;
    }

    uint8_t bth[64];
    if (read_fork_bytes(&v, HFS_CATALOG_FILE_ID, &v.catalog_fork, 0, bth, sizeof(bth)) != 0) {
        if (err_buf) snprintf(err_buf, err_buf_size, "Failed to read HFS+ catalog header");
        hfs_close_volume(&v);
        return -1;
    }

    uint16_t node_size = be16(bth + 14 + 18);
    uint32_t cur = be32(bth + 14 + 10);
    if (node_size < 512) {
        if (err_buf) snprintf(err_buf, err_buf_size, "Invalid HFS+ catalog node size %u", node_size);
        hfs_close_volume(&v);
        return -1;
    }

    uint8_t *node = (uint8_t *)malloc(node_size);
    if (!node) {
        hfs_close_volume(&v);
        return -1;
    }

    hfs_dir_entry_t *dirs = NULL;
    size_t ndirs = 0, cap_dirs = 0;
    hfs_file_entry_t *files = NULL;
    size_t nfiles = 0, cap_files = 0;

    int rc = 0;
    uint32_t guard = 0;
    while (cur != 0 && guard++ < 65536) {
        uint64_t off = (uint64_t)cur * (uint64_t)node_size;
        if (read_fork_bytes(&v, HFS_CATALOG_FILE_ID, &v.catalog_fork, off, node, node_size) != 0) {
            if (err_buf) snprintf(err_buf, err_buf_size, "Failed reading catalog node %u", cur);
            rc = -1;
            break;
        }
        int8_t kind = (int8_t)node[8];
        uint16_t nrec = be16(node + 10);
        uint32_t flink = be32(node);

        if (kind == HFS_BT_LEAF_NODE) {
            for (uint16_t r = 0; r < nrec; r++) {
                uint16_t rec_off = be16(node + node_size - 2 * (r + 1));
                if ((size_t)rec_off + 8 > node_size) continue;
                const uint8_t *kp = node + rec_off;
                uint16_t klen = be16(kp);
                uint32_t parent_id = be32(kp + 2);
                uint16_t name_len = be16(kp + 6);
                if ((size_t)rec_off + 8 + (size_t)name_len * 2 > node_size) continue;
                size_t data_off = (size_t)rec_off + 2 + klen;
                if (data_off + 2 > node_size) continue;
                const uint8_t *dp = node + data_off;
                int16_t rec_type = (int16_t)be16(dp);

                if (rec_type == HFS_REC_FOLDER && data_off + 88 <= node_size) {
                    char *name = utf16be_to_utf8(kp + 8, name_len);
                    if (!name) continue;
                    /* Skip HFS+ private metadata directories */
                    if (strncmp(name, "\0\0\0\0HFS+ Private Data", 4) == 0 ||
                        strcmp(name, ".HFS+ Private Directory Data\r") == 0) {
                        free(name);
                        continue;
                    }
                    if (ndirs == cap_dirs) {
                        cap_dirs = cap_dirs ? cap_dirs * 2 : 64;
                        dirs = (hfs_dir_entry_t *)realloc(dirs, cap_dirs * sizeof(*dirs));
                    }
                    dirs[ndirs].cnid = be32(dp + 8);
                    dirs[ndirs].parent_id = parent_id;
                    dirs[ndirs].name = name;
                    dirs[ndirs].mode = be16(dp + 42);
                    ndirs++;
                } else if (rec_type == HFS_REC_FILE && data_off + 168 <= node_size) {
                    char *name = utf16be_to_utf8(kp + 8, name_len);
                    if (!name) continue;
                    if (nfiles == cap_files) {
                        cap_files = cap_files ? cap_files * 2 : 128;
                        files = (hfs_file_entry_t *)realloc(files, cap_files * sizeof(*files));
                    }
                    uint16_t fmode = be16(dp + 42);
                    uint32_t fd_type = be32(dp + 48);
                    uint32_t fd_creator = be32(dp + 52);
                    files[nfiles].cnid = be32(dp + 8);
                    files[nfiles].parent_id = parent_id;
                    files[nfiles].name = name;
                    files[nfiles].mode = fmode;
                    files[nfiles].is_symlink = (((fmode & S_IFMT) == S_IFLNK) ||
                        (fd_type == HFS_SYMLINK_TYPE && fd_creator == HFS_SYMLINK_CREATOR));
                    parse_fork(dp + 88, &files[nfiles].data_fork);
                    nfiles++;
                }
            }
        }
        cur = flink;
    }

    if (rc == 0) {
        if (mkdir_p(dest_dir, 0755) != 0) {
            if (err_buf) snprintf(err_buf, err_buf_size, "Cannot create mount dir %s: %s", dest_dir, strerror(errno));
            rc = -1;
        }
    }

    char rel[4096];
    char full[4096];

    /* Pass 1: Create all directories */
    if (rc == 0) {
        for (size_t i = 0; i < ndirs; i++) {
            if (build_rel_path(dirs, ndirs, dirs[i].parent_id, dirs[i].name, rel, sizeof(rel)) != 0) {
                continue;
            }
            snprintf(full, sizeof(full), "%s/%s", dest_dir, rel);
            mode_t m = (dirs[i].mode & 07777);
            if (m == 0) m = 0755;
            if (mkdir_p(full, m) != 0) {
                if (err_buf) snprintf(err_buf, err_buf_size, "mkdir failed for %s", full);
                rc = -1;
                break;
            }
        }
    }

    /* Pass 2: Extract all files and symlinks */
    uint8_t *io_buf = (uint8_t *)malloc(262144);
    if (rc == 0 && io_buf) {
        for (size_t i = 0; i < nfiles; i++) {
            if (build_rel_path(dirs, ndirs, files[i].parent_id, files[i].name, rel, sizeof(rel)) != 0) {
                continue;
            }
            snprintf(full, sizeof(full), "%s/%s", dest_dir, rel);

            /* Ensure parent directory exists */
            char *slash = strrchr(full, '/');
            if (slash) {
                *slash = '\0';
                mkdir_p(full, 0755);
                *slash = '/';
            }

            if (files[i].is_symlink) {
                uint64_t sz = files[i].data_fork.logical_size;
                if (sz > 0 && sz < 4096) {
                    char target[4096];
                    if (read_fork_bytes(&v, files[i].cnid, &files[i].data_fork, 0, target, (size_t)sz) == 0) {
                        target[sz] = '\0';
                        unlink(full);
                        if (symlink(target, full) != 0) {
                            if (err_buf) snprintf(err_buf, err_buf_size, "symlink failed for %s: %s", full, strerror(errno));
                            rc = -1;
                            break;
                        }
                    }
                }
                continue;
            }

            int out_fd = open(full, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (out_fd < 0) {
                if (err_buf) snprintf(err_buf, err_buf_size, "open failed for %s: %s", full, strerror(errno));
                rc = -1;
                break;
            }

            uint64_t rem = files[i].data_fork.logical_size;
            uint64_t foff = 0;
            while (rem > 0) {
                size_t chunk = rem > 262144 ? 262144 : (size_t)rem;
                if (read_fork_bytes(&v, files[i].cnid, &files[i].data_fork, foff, io_buf, chunk) != 0) {
                    if (err_buf) snprintf(err_buf, err_buf_size, "read fork failed for %s", rel);
                    rc = -1;
                    break;
                }
                size_t written = 0;
                while (written < chunk) {
                    ssize_t w = write(out_fd, io_buf + written, chunk - written);
                    if (w < 0) {
                        if (errno == EINTR) continue;
                        rc = -1;
                        break;
                    }
                    written += (size_t)w;
                }
                if (rc != 0) break;
                foff += chunk;
                rem -= chunk;
            }

            mode_t m = (files[i].mode & 07777);
            if (m == 0) m = 0644;
            fchmod(out_fd, m);
            close(out_fd);
            if (rc != 0) break;
        }
    }

    free(io_buf);
    for (size_t i = 0; i < ndirs; i++) free(dirs[i].name);
    free(dirs);
    for (size_t i = 0; i < nfiles; i++) free(files[i].name);
    free(files);
    free(node);
    hfs_close_volume(&v);
    return rc;
}
