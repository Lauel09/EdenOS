/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * mount_apfs - Clean-room read-only APFS FUSE filesystem driver for EdenOS.
 * Built atop Libraries/libfuse (libfuse.dylib / EdenFUSE.kext) and upstream
 * Apple contrib/lzfse (BSD-3-Clause) + zlib for transparent com.apple.decmpfs
 * decompression (zlib, LZVN, LZFSE).
 *
 * Parses:
 *   - GPT APFS container partition auto-detection (and -o offset=<bytes>)
 *   - NXSB container superblock + checkpoint descriptor scan
 *   - Container & Volume omap B-trees
 *   - APSB volume superblock (volume name, UUID, catalog root tree)
 *   - Catalog B-tree: inodes, directory records, file extents, symlinks, xattrs
 *   - Transparent com.apple.decmpfs decompression (types 3, 4, 7, 8, 11, 12)
 */

#define _DARWIN_C_SOURCE
#define FUSE_USE_VERSION 26

#include <fuse/fuse.h>
#include <lzfse.h>
#include <lzvn_decode_base.h>
#include <zlib.h>

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <unistd.h>

#ifndef ENOATTR
#define ENOATTR ENODATA
#endif

/* =========================================================================
 * Little-Endian & Big-Endian Helpers
 * ========================================================================= */

static inline uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static inline uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint64_t rd_le64(const uint8_t *p) {
    return (uint64_t)rd_le32(p) | ((uint64_t)rd_le32(p + 4) << 32);
}
static inline uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

/* =========================================================================
 * APFS Constants
 * ========================================================================= */

#define APFS_NX_MAGIC             0x4253584EU /* 'NXSB' */
#define APFS_VOL_MAGIC            0x42535041U /* 'APSB' */

#define BTNODE_ROOT               0x0001U
#define BTNODE_LEAF               0x0002U
#define BTNODE_FIXED_KV_SIZE      0x0004U

#define OBJ_ID_MASK               0x0FFFFFFFFFFFFFFFULL
#define OBJ_TYPE_SHIFT            60

#define APFS_TYPE_INODE           3U
#define APFS_TYPE_XATTR           4U
#define APFS_TYPE_FILE_EXTENT     8U
#define APFS_TYPE_DIR_REC         9U

#define APFS_ROOT_DIR_INO         2ULL

#define INO_EXT_TYPE_NAME         4U
#define INO_EXT_TYPE_DSTREAM      8U

#define XATTR_DATA_STREAM         0x0001U
#define XATTR_DATA_EMBEDDED       0x0002U

#define DECMPFS_MAGIC             0x636D7066U /* 'fpmc' */
#define DECMPFS_TYPE_ZLIB_ATTR    3U
#define DECMPFS_TYPE_ZLIB_RSRC    4U
#define DECMPFS_TYPE_LZVN_ATTR    7U
#define DECMPFS_TYPE_LZVN_RSRC    8U
#define DECMPFS_TYPE_LZFSE_ATTR   11U
#define DECMPFS_TYPE_LZFSE_RSRC   12U

/* =========================================================================
 * APFS Container & Volume State
 * ========================================================================= */

typedef struct {
    int      fd;
    uint64_t part_offset;
    uint32_t block_size;
    uint64_t block_count;
    uint64_t nx_xid;
    uint64_t nx_omap_tree_paddr;

    uint64_t vol_omap_tree_paddr;
    uint64_t cat_root_oid;
    uint64_t vol_xid;
    char     vol_name[256];

    pthread_mutex_t lock;
} apfs_ctx_t;

static apfs_ctx_t g_apfs;

typedef struct {
    uint64_t ino;
    uint64_t parent_id;
    uint64_t private_id;
    uint64_t create_ns;
    uint64_t mod_ns;
    uint64_t change_ns;
    uint64_t access_ns;
    uint32_t nlink;
    uint32_t bsd_flags;
    uint32_t uid;
    uint32_t gid;
    uint16_t mode;
    uint64_t size;
    uint64_t uncompressed_size;
    bool     has_dstream;
} apfs_inode_t;

typedef struct {
    uint64_t logical_addr;
    uint64_t length;
    uint64_t phys_block;
} apfs_extent_t;

static int apfs_pread_all(uint64_t off, void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = pread(g_apfs.fd, p + done, len - done, (off_t)(off + done));
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return -EIO;
        }
        done += (size_t)n;
    }
    return 0;
}

static int apfs_read_block(uint64_t paddr, uint8_t *buf) {
    return apfs_pread_all(g_apfs.part_offset + paddr * g_apfs.block_size, buf, g_apfs.block_size);
}

/* =========================================================================
 * B-Tree Helpers (OMAP & Catalog)
 * ========================================================================= */

static bool btree_get_kv(const uint8_t *blk, uint32_t bs, uint32_t idx,
                         const uint8_t **kptr, uint16_t *klen,
                         const uint8_t **vptr, uint16_t *vlen) {
    uint16_t flags = rd_le16(blk + 32);
    uint32_t nkeys = rd_le32(blk + 36);
    if (idx >= nkeys) return false;

    uint16_t toc_off = rd_le16(blk + 40);
    uint16_t toc_len = rd_le16(blk + 42);
    uint32_t toc_base = 56U + toc_off;
    uint32_t key_base = toc_base + toc_len;
    uint32_t val_end  = (flags & BTNODE_ROOT) ? (bs - 40U) : bs;
    if (key_base > val_end || val_end > bs) return false;

    if (flags & BTNODE_FIXED_KV_SIZE) {
        uint32_t eoff = toc_base + idx * 4U;
        if (eoff + 4U > key_base) return false;
        uint16_t ko = rd_le16(blk + eoff);
        uint16_t vo = rd_le16(blk + eoff + 2);
        if (key_base + ko > val_end || vo > val_end) return false;
        *kptr = blk + key_base + ko;
        *klen = 0; /* fixed size determined by caller */
        *vptr = blk + (val_end - vo);
        *vlen = 0;
        return true;
    } else {
        uint32_t eoff = toc_base + idx * 8U;
        if (eoff + 8U > key_base) return false;
        uint16_t ko = rd_le16(blk + eoff);
        uint16_t kl = rd_le16(blk + eoff + 2);
        uint16_t vo = rd_le16(blk + eoff + 4);
        uint16_t vl = rd_le16(blk + eoff + 6);
        if (key_base + ko + kl > val_end || vo > val_end || (val_end - vo) + vl > bs) return false;
        *kptr = blk + key_base + ko;
        *klen = kl;
        *vptr = blk + (val_end - vo);
        *vlen = vl;
        return true;
    }
}

/* Lookup virtual OID in an OMAP B-tree */
static bool apfs_omap_lookup(uint64_t omap_tree_paddr, uint64_t target_oid,
                             uint64_t max_xid, uint64_t *out_paddr) {
    uint32_t bs = g_apfs.block_size;
    uint8_t *blk = (uint8_t *)malloc(bs);
    if (!blk) return false;

    uint64_t cur = omap_tree_paddr;
    bool found = false;

    for (int depth = 0; depth < 16; depth++) {
        if (apfs_read_block(cur, blk) != 0) break;
        uint16_t flags = rd_le16(blk + 32);
        uint32_t nkeys = rd_le32(blk + 36);
        if (nkeys == 0) break;

        if (flags & BTNODE_LEAF) {
            uint64_t best_xid = 0;
            bool have = false;
            for (uint32_t i = 0; i < nkeys; i++) {
                const uint8_t *kp, *vp;
                uint16_t kl, vl;
                if (!btree_get_kv(blk, bs, i, &kp, &kl, &vp, &vl)) continue;
                uint64_t k_oid = rd_le64(kp);
                uint64_t k_xid = rd_le64(kp + 8);
                if (k_oid == target_oid && (max_xid == 0 || k_xid <= max_xid)) {
                    if (!have || k_xid >= best_xid) {
                        best_xid = k_xid;
                        *out_paddr = rd_le64(vp + 8);
                        have = true;
                    }
                }
            }
            found = have;
            break;
        } else {
            /* Internal node: pick rightmost key <= (target_oid, max_xid) */
            int chosen = -1;
            for (uint32_t i = 0; i < nkeys; i++) {
                const uint8_t *kp, *vp;
                uint16_t kl, vl;
                if (!btree_get_kv(blk, bs, i, &kp, &kl, &vp, &vl)) continue;
                uint64_t k_oid = rd_le64(kp);
                uint64_t k_xid = rd_le64(kp + 8);
                if (k_oid < target_oid || (k_oid == target_oid && (max_xid == 0 || k_xid <= max_xid))) {
                    chosen = (int)i;
                } else {
                    break;
                }
            }
            if (chosen < 0) break;
            const uint8_t *kp, *vp;
            uint16_t kl, vl;
            if (!btree_get_kv(blk, bs, (uint32_t)chosen, &kp, &kl, &vp, &vl)) break;
            cur = rd_le64(vp);
        }
    }

    free(blk);
    return found;
}

/* Catalog B-tree traversal callback for all records matching target_oid (and optional type) */
typedef bool (*cat_iter_cb)(uint64_t oid, uint8_t type,
                            const uint8_t *kptr, uint16_t klen,
                            const uint8_t *vptr, uint16_t vlen, void *ctx);

static void cat_traverse_node(uint64_t node_oid, uint64_t target_oid,
                              uint8_t filter_type, cat_iter_cb cb, void *ctx, int depth) {
    if (depth > 16) return;
    uint64_t paddr = 0;
    if (!apfs_omap_lookup(g_apfs.vol_omap_tree_paddr, node_oid, g_apfs.vol_xid, &paddr)) {
        /* Fallback: treat node_oid as physical if not in omap */
        paddr = node_oid;
    }

    uint32_t bs = g_apfs.block_size;
    uint8_t *blk = (uint8_t *)malloc(bs);
    if (!blk) return;
    if (apfs_read_block(paddr, blk) != 0) { free(blk); return; }

    uint16_t flags = rd_le16(blk + 32);
    uint32_t nkeys = rd_le32(blk + 36);

    if (flags & BTNODE_LEAF) {
        for (uint32_t i = 0; i < nkeys; i++) {
            const uint8_t *kp, *vp;
            uint16_t kl, vl;
            if (!btree_get_kv(blk, bs, i, &kp, &kl, &vp, &vl)) continue;
            if (kl < 8) continue;
            uint64_t id_type = rd_le64(kp);
            uint64_t oid = id_type & OBJ_ID_MASK;
            uint8_t type = (uint8_t)(id_type >> OBJ_TYPE_SHIFT);
            if (oid < target_oid) continue;
            if (oid > target_oid) break;
            if (filter_type != 0 && type != filter_type) continue;
            if (!cb(oid, type, kp, kl, vp, vl, ctx)) break;
        }
    } else {
        /* Internal node: visit any child whose key range could contain target_oid */
        for (uint32_t i = 0; i < nkeys; i++) {
            const uint8_t *kp, *vp;
            uint16_t kl, vl;
            if (!btree_get_kv(blk, bs, i, &kp, &kl, &vp, &vl)) continue;
            if (kl < 8 || vl < 8) continue;
            uint64_t cur_oid = rd_le64(kp) & OBJ_ID_MASK;
            if (cur_oid > target_oid) break;

            bool visit = true;
            if (i + 1 < nkeys) {
                const uint8_t *nkp, *nvp;
                uint16_t nkl, nvl;
                if (btree_get_kv(blk, bs, i + 1, &nkp, &nkl, &nvp, &nvl) && nkl >= 8) {
                    uint64_t next_oid = rd_le64(nkp) & OBJ_ID_MASK;
                    if (next_oid < target_oid) visit = false;
                }
            }
            if (visit) {
                uint64_t child_oid = rd_le64(vp);
                cat_traverse_node(child_oid, target_oid, filter_type, cb, ctx, depth + 1);
            }
        }
    }

    free(blk);
}

/* =========================================================================
 * Inode, Extent, Directory & Xattr Readers
 * ========================================================================= */

typedef struct {
    bool found;
    apfs_inode_t ino;
} inode_lookup_ctx_t;

static bool inode_cb(uint64_t oid, uint8_t type,
                     const uint8_t *kp, uint16_t kl,
                     const uint8_t *vp, uint16_t vl, void *ctx) {
    (void)type; (void)kp; (void)kl;
    if (vl < 92) return true;
    inode_lookup_ctx_t *ic = (inode_lookup_ctx_t *)ctx;
    ic->found = true;
    ic->ino.ino               = oid;
    ic->ino.parent_id         = rd_le64(vp + 0);
    ic->ino.private_id        = rd_le64(vp + 8);
    ic->ino.create_ns         = rd_le64(vp + 16);
    ic->ino.mod_ns            = rd_le64(vp + 24);
    ic->ino.change_ns         = rd_le64(vp + 32);
    ic->ino.access_ns         = rd_le64(vp + 40);
    ic->ino.nlink             = rd_le32(vp + 56);
    ic->ino.bsd_flags         = rd_le32(vp + 68);
    ic->ino.uid               = rd_le32(vp + 72);
    ic->ino.gid               = rd_le32(vp + 76);
    ic->ino.mode              = rd_le16(vp + 80);
    ic->ino.uncompressed_size = rd_le64(vp + 84);
    ic->ino.size              = ic->ino.uncompressed_size;
    ic->ino.has_dstream       = false;

    /* Parse xfields starting at offset 92 */
    if (vl >= 96) {
        uint16_t num_exts = rd_le16(vp + 92);
        size_t hdr_pos = 96;
        size_t data_pos = 96 + (size_t)num_exts * 4;
        data_pos = (data_pos + 7) & ~(size_t)7;
        for (uint16_t i = 0; i < num_exts; i++) {
            if (hdr_pos + 4 > vl) break;
            uint8_t xtype = vp[hdr_pos];
            uint16_t xsize = rd_le16(vp + hdr_pos + 2);
            hdr_pos += 4;
            if (data_pos + xsize > vl) break;
            if (xtype == INO_EXT_TYPE_DSTREAM && xsize >= 8) {
                ic->ino.size = rd_le64(vp + data_pos);
                ic->ino.has_dstream = true;
            }
            data_pos += (xsize + 7U) & ~7U;
        }
    }
    return false;
}

static bool apfs_get_inode(uint64_t ino_id, apfs_inode_t *out) {
    inode_lookup_ctx_t ic;
    memset(&ic, 0, sizeof(ic));
    cat_traverse_node(g_apfs.cat_root_oid, ino_id, APFS_TYPE_INODE, inode_cb, &ic, 0);
    if (ic.found) *out = ic.ino;
    return ic.found;
}

/* Read data stream extents for private_id (used by both regular files & xattr dstreams) */
typedef struct {
    apfs_extent_t *exts;
    size_t count;
    size_t cap;
} extent_list_t;

static bool extent_cb(uint64_t oid, uint8_t type,
                      const uint8_t *kp, uint16_t kl,
                      const uint8_t *vp, uint16_t vl, void *ctx) {
    (void)oid; (void)type;
    if (kl < 16 || vl < 24) return true;
    extent_list_t *el = (extent_list_t *)ctx;
    if (el->count == el->cap) {
        size_t ncap = el->cap ? el->cap * 2 : 8;
        apfs_extent_t *ne = (apfs_extent_t *)realloc(el->exts, ncap * sizeof(apfs_extent_t));
        if (!ne) return false;
        el->exts = ne;
        el->cap = ncap;
    }
    el->exts[el->count].logical_addr = rd_le64(kp + 8);
    el->exts[el->count].length       = rd_le64(vp + 0) & 0x00FFFFFFFFFFFFFFULL;
    el->exts[el->count].phys_block   = rd_le64(vp + 8);
    el->count++;
    return true;
}

static ssize_t apfs_read_dstream(uint64_t private_id, uint64_t dstream_size,
                                 uint8_t *buf, size_t size, uint64_t offset) {
    if (offset >= dstream_size) return 0;
    if (offset + size > dstream_size) size = (size_t)(dstream_size - offset);
    if (size == 0) return 0;

    extent_list_t el = { NULL, 0, 0 };
    cat_traverse_node(g_apfs.cat_root_oid, private_id, APFS_TYPE_FILE_EXTENT, extent_cb, &el, 0);

    memset(buf, 0, size);
    for (size_t i = 0; i < el.count; i++) {
        uint64_t e_start = el.exts[i].logical_addr;
        uint64_t e_end   = e_start + el.exts[i].length;
        uint64_t r_start = offset;
        uint64_t r_end   = offset + size;
        if (e_end <= r_start || e_start >= r_end) continue;

        uint64_t ov_start = (e_start > r_start) ? e_start : r_start;
        uint64_t ov_end   = (e_end < r_end) ? e_end : r_end;
        size_t ov_len     = (size_t)(ov_end - ov_start);

        if (el.exts[i].phys_block != 0) {
            uint64_t disk_off = g_apfs.part_offset +
                                el.exts[i].phys_block * g_apfs.block_size +
                                (ov_start - e_start);
            int rc = apfs_pread_all(disk_off, buf + (ov_start - offset), ov_len);
            if (rc != 0) { free(el.exts); return rc; }
        }
    }
    free(el.exts);
    return (ssize_t)size;
}

/* Xattr lookup */
typedef struct {
    const char *want_name;
    bool        found;
    uint8_t    *data;
    size_t      len;
} xattr_lookup_ctx_t;

static bool xattr_lookup_cb(uint64_t oid, uint8_t type,
                            const uint8_t *kp, uint16_t kl,
                            const uint8_t *vp, uint16_t vl, void *ctx) {
    (void)oid; (void)type;
    if (kl < 10 || vl < 4) return true;
    xattr_lookup_ctx_t *xc = (xattr_lookup_ctx_t *)ctx;

    uint16_t nlen = rd_le16(kp + 8);
    if (10U + nlen > kl) return true;
    char name[512];
    size_t cpy = (nlen < sizeof(name) - 1) ? nlen : sizeof(name) - 1;
    memcpy(name, kp + 10, cpy);
    name[cpy] = '\0';
    if (strcmp(name, xc->want_name) != 0) return true;

    uint16_t xflags = rd_le16(vp + 0);
    uint16_t xlen   = rd_le16(vp + 2);
    if (xflags & XATTR_DATA_EMBEDDED) {
        if (4U + xlen > vl) return false;
        xc->data = (uint8_t *)malloc(xlen > 0 ? xlen : 1);
        if (!xc->data) return false;
        if (xlen > 0) memcpy(xc->data, vp + 4, xlen);
        xc->len = xlen;
        xc->found = true;
    } else if (xflags & XATTR_DATA_STREAM) {
        if (vl < 4 + 16) return false;
        uint64_t xobj_id = rd_le64(vp + 4);
        uint64_t dsz     = rd_le64(vp + 12);
        if (dsz > 64ULL * 1024 * 1024) return false;
        xc->data = (uint8_t *)malloc(dsz > 0 ? (size_t)dsz : 1);
        if (!xc->data) return false;
        ssize_t n = apfs_read_dstream(xobj_id, dsz, xc->data, (size_t)dsz, 0);
        if (n < 0) { free(xc->data); xc->data = NULL; return false; }
        xc->len = (size_t)n;
        xc->found = true;
    }
    return false;
}

static bool apfs_read_xattr_alloc(uint64_t ino_id, const char *name,
                                  uint8_t **out_data, size_t *out_len) {
    xattr_lookup_ctx_t xc;
    memset(&xc, 0, sizeof(xc));
    xc.want_name = name;
    cat_traverse_node(g_apfs.cat_root_oid, ino_id, APFS_TYPE_XATTR, xattr_lookup_cb, &xc, 0);
    if (!xc.found) return false;
    *out_data = xc.data;
    *out_len = xc.len;
    return true;
}

/* =========================================================================
 * Transparent com.apple.decmpfs Decompression (zlib + LZVN + LZFSE)
 * ========================================================================= */

static bool decmpfs_decompress_rsrc_chunks(uint32_t ctype, const uint8_t *rsrc, size_t rlen,
                                           uint8_t *out, uint64_t out_sz) {
    /* Try direct single-buffer LZFSE decode first if magic is 'bvx2' / 'bvx1' / 'bvx-' / 'bvxn' */
    if (ctype == DECMPFS_TYPE_LZFSE_RSRC && rlen >= 4 &&
        (memcmp(rsrc, "bvx", 3) == 0)) {
        size_t got = lzfse_decode_buffer(out, (size_t)out_sz, rsrc, rlen, NULL);
        if (got == (size_t)out_sz) return true;
    }

    /* Check standard Apple Resource Fork header (offset 0 = data_off, 4 = map_off, 8 = data_len) */
    const uint8_t *tbl = rsrc;
    size_t tbl_len = rlen;
    if (rlen >= 260) {
        uint32_t data_off = rd_be32(rsrc + 0);
        uint32_t data_len = rd_be32(rsrc + 8);
        if (data_off == 256 && data_off + data_len <= rlen && data_len >= 8) {
            /* Inside resource data: first 4 bytes are big-endian resource length */
            uint32_t rdata_len = rd_be32(rsrc + data_off);
            if (rdata_len + 4 <= data_len) {
                tbl = rsrc + data_off + 4;
                tbl_len = rdata_len;
            }
        }
    }

    if (ctype == DECMPFS_TYPE_ZLIB_RSRC) {
        /* Zlib resource fork: u32 LE num_blocks, then pairs of (u32 offset, u32 size) */
        if (tbl_len < 4) return false;
        uint32_t nblocks = rd_le32(tbl);
        if (nblocks == 0 || 4ULL + (uint64_t)nblocks * 8 > tbl_len) return false;
        size_t pos = 0;
        for (uint32_t i = 0; i < nblocks && pos < out_sz; i++) {
            uint32_t boff = rd_le32(tbl + 4 + i * 8);
            uint32_t bsz  = rd_le32(tbl + 8 + i * 8);
            if ((uint64_t)boff + bsz > tbl_len || bsz == 0) return false;
            const uint8_t *chunk = tbl + boff;
            size_t avail = (size_t)(out_sz - pos);
            if (chunk[0] == 0xFF) {
                size_t raw_len = bsz - 1;
                if (raw_len > avail) raw_len = avail;
                memcpy(out + pos, chunk + 1, raw_len);
                pos += raw_len;
            } else {
                uLongf dlen = (uLongf)avail;
                if (uncompress(out + pos, &dlen, chunk, bsz) != Z_OK) return false;
                pos += dlen;
            }
        }
        return pos == out_sz;
    }

    /* LZVN (type 8) / LZFSE (type 12) resource fork: table of u32 LE offsets [off0, off1, ..., end] */
    if (tbl_len < 8) return false;
    uint32_t first_off = rd_le32(tbl);
    if (first_off < 8 || (first_off % 4) != 0 || first_off > tbl_len) return false;
    uint32_t nblocks = (first_off / 4) - 1;
    size_t pos = 0;
    for (uint32_t i = 0; i < nblocks && pos < out_sz; i++) {
        uint32_t boff = rd_le32(tbl + i * 4);
        uint32_t bend = rd_le32(tbl + (i + 1) * 4);
        if (bend < boff || bend > tbl_len) return false;
        size_t bsz = bend - boff;
        const uint8_t *chunk = tbl + boff;
        size_t avail = (size_t)(out_sz - pos);
        if (bsz == 0) continue;

        if (ctype == DECMPFS_TYPE_LZVN_RSRC) {
            if (chunk[0] == 0x06) {
                size_t raw_len = bsz - 1;
                if (raw_len > avail) raw_len = avail;
                memcpy(out + pos, chunk + 1, raw_len);
                pos += raw_len;
            } else {
                lzvn_decoder_state st;
                memset(&st, 0, sizeof(st));
                st.src = chunk;
                st.src_end = chunk + bsz;
                st.dst = out + pos;
                st.dst_begin = out + pos;
                st.dst_end = out + pos + avail;
                lzvn_decode(&st);
                pos += (size_t)(st.dst - (out + pos));
            }
        } else {
            if (chunk[0] == 0xFF) {
                size_t raw_len = bsz - 1;
                if (raw_len > avail) raw_len = avail;
                memcpy(out + pos, chunk + 1, raw_len);
                pos += raw_len;
            } else {
                size_t got = lzfse_decode_buffer(out + pos, avail, chunk, bsz, NULL);
                if (got == 0) return false;
                pos += got;
            }
        }
    }
    return pos == out_sz;
}

static bool apfs_decmpfs_info(uint64_t ino_id, uint32_t *out_type, uint64_t *out_uncomp_size) {
    uint8_t *xd = NULL;
    size_t xlen = 0;
    if (!apfs_read_xattr_alloc(ino_id, "com.apple.decmpfs", &xd, &xlen)) return false;
    bool ok = false;
    if (xlen >= 16 && rd_le32(xd) == DECMPFS_MAGIC) {
        if (out_type) *out_type = rd_le32(xd + 4);
        if (out_uncomp_size) *out_uncomp_size = rd_le64(xd + 8);
        ok = true;
    }
    free(xd);
    return ok;
}

static bool apfs_decmpfs_read_all(uint64_t ino_id, uint8_t **out_buf, size_t *out_len) {
    uint8_t *xd = NULL;
    size_t xlen = 0;
    if (!apfs_read_xattr_alloc(ino_id, "com.apple.decmpfs", &xd, &xlen)) return false;
    if (xlen < 16 || rd_le32(xd) != DECMPFS_MAGIC) { free(xd); return false; }

    uint32_t ctype = rd_le32(xd + 4);
    uint64_t usz   = rd_le64(xd + 8);
    if (usz > 128ULL * 1024 * 1024) { free(xd); return false; }

    uint8_t *out = (uint8_t *)malloc(usz > 0 ? (size_t)usz : 1);
    if (!out) { free(xd); return false; }

    bool ok = false;
    if (usz == 0) {
        ok = true;
    } else if (ctype == DECMPFS_TYPE_ZLIB_ATTR) {
        if (xlen > 16) {
            if (xd[16] == 0xFF) {
                size_t raw = xlen - 17;
                if (raw >= usz) { memcpy(out, xd + 17, (size_t)usz); ok = true; }
            } else {
                uLongf dlen = (uLongf)usz;
                if (uncompress(out, &dlen, xd + 16, (uLong)(xlen - 16)) == Z_OK && dlen == usz) {
                    ok = true;
                }
            }
        }
    } else if (ctype == DECMPFS_TYPE_LZVN_ATTR) {
        if (xlen > 16) {
            if (xd[16] == 0x06) {
                size_t raw = xlen - 17;
                if (raw >= usz) { memcpy(out, xd + 17, (size_t)usz); ok = true; }
            } else {
                lzvn_decoder_state st;
                memset(&st, 0, sizeof(st));
                st.src = xd + 16;
                st.src_end = xd + xlen;
                st.dst = out;
                st.dst_begin = out;
                st.dst_end = out + usz;
                lzvn_decode(&st);
                if ((size_t)(st.dst - out) == usz) ok = true;
            }
        }
    } else if (ctype == DECMPFS_TYPE_LZFSE_ATTR) {
        if (xlen > 16) {
            if (xd[16] == 0xFF) {
                size_t raw = xlen - 17;
                if (raw >= usz) { memcpy(out, xd + 17, (size_t)usz); ok = true; }
            } else {
                size_t got = lzfse_decode_buffer(out, (size_t)usz, xd + 16, xlen - 16, NULL);
                if (got == (size_t)usz) ok = true;
            }
        }
    } else if (ctype == DECMPFS_TYPE_ZLIB_RSRC ||
               ctype == DECMPFS_TYPE_LZVN_RSRC ||
               ctype == DECMPFS_TYPE_LZFSE_RSRC) {
        uint8_t *rsrc = NULL;
        size_t rlen = 0;
        if (apfs_read_xattr_alloc(ino_id, "com.apple.ResourceFork", &rsrc, &rlen)) {
            ok = decmpfs_decompress_rsrc_chunks(ctype, rsrc, rlen, out, usz);
            free(rsrc);
        }
    }

    free(xd);
    if (!ok) { free(out); return false; }
    *out_buf = out;
    *out_len = (size_t)usz;
    return true;
}

/* =========================================================================
 * Directory Record Parsing & Path Resolution
 * ========================================================================= */

static bool extract_drec_name(const uint8_t *kp, uint16_t kl, char *out, size_t out_sz) {
    if (kl < 10) return false;
    /* Standard APFS hashed drec key: 8B obj_id_and_type + 4B name_len_and_hash + name */
    if (kl >= 12) {
        uint32_t lh = rd_le32(kp + 8);
        uint32_t nlen = lh & 0x3FFU;
        if (nlen > 0 && 12U + nlen == kl) {
            size_t cpy = (nlen < out_sz - 1) ? nlen : out_sz - 1;
            memcpy(out, kp + 12, cpy);
            out[cpy] = '\0';
            /* Trim trailing NUL if included in nlen */
            if (cpy > 0 && out[cpy - 1] == '\0') out[cpy - 1] = '\0';
            return out[0] != '\0';
        }
    }
    /* Unhashed drec key: 8B obj_id_and_type + 2B name_len + name */
    uint16_t nlen16 = rd_le16(kp + 8);
    if (nlen16 > 0 && 10U + nlen16 == kl) {
        size_t cpy = (nlen16 < out_sz - 1) ? nlen16 : out_sz - 1;
        memcpy(out, kp + 10, cpy);
        out[cpy] = '\0';
        if (cpy > 0 && out[cpy - 1] == '\0') out[cpy - 1] = '\0';
        return out[0] != '\0';
    }
    return false;
}

typedef struct {
    const char *want_name;
    bool found;
    uint64_t child_ino;
} drec_lookup_ctx_t;

static bool drec_lookup_cb(uint64_t oid, uint8_t type,
                           const uint8_t *kp, uint16_t kl,
                           const uint8_t *vp, uint16_t vl, void *ctx) {
    (void)oid; (void)type;
    if (vl < 18) return true;
    drec_lookup_ctx_t *dc = (drec_lookup_ctx_t *)ctx;
    char name[512];
    if (!extract_drec_name(kp, kl, name, sizeof(name))) return true;
    if (strcmp(name, dc->want_name) == 0) {
        dc->child_ino = rd_le64(vp);
        dc->found = true;
        return false;
    }
    return true;
}

static int apfs_resolve_path(const char *path, apfs_inode_t *out) {
    uint64_t cur_ino = APFS_ROOT_DIR_INO;
    if (!apfs_get_inode(cur_ino, out)) return -EIO;
    if (!path || strcmp(path, "/") == 0) return 0;

    char copy[PATH_MAX];
    snprintf(copy, sizeof(copy), "%s", path);
    char *p = copy;
    while (*p == '/') p++;

    while (*p) {
        if (!S_ISDIR(out->mode)) return -ENOTDIR;
        char *slash = strchr(p, '/');
        if (slash) *slash = '\0';

        drec_lookup_ctx_t dc = { p, false, 0 };
        cat_traverse_node(g_apfs.cat_root_oid, cur_ino, APFS_TYPE_DIR_REC, drec_lookup_cb, &dc, 0);
        if (!dc.found) return -ENOENT;
        cur_ino = dc.child_ino;
        if (!apfs_get_inode(cur_ino, out)) return -ENOENT;

        if (!slash) break;
        p = slash + 1;
        while (*p == '/') p++;
    }
    return 0;
}

/* =========================================================================
 * FUSE Operations (Read-Only)
 * ========================================================================= */

static void fill_stat_from_apfs_inode(const apfs_inode_t *ino, struct stat *st) {
    memset(st, 0, sizeof(*st));
    st->st_ino = (ino_t)ino->ino;
    st->st_mode = ino->mode ? ino->mode : (S_IFREG | 0444);
    st->st_nlink = ino->nlink ? ino->nlink : (S_ISDIR(st->st_mode) ? 2 : 1);
    st->st_uid = ino->uid;
    st->st_gid = ino->gid;
    st->st_blksize = (blksize_t)g_apfs.block_size;

    uint64_t fsize = ino->size;
    if (S_ISREG(st->st_mode)) {
        uint64_t usz = 0;
        if (apfs_decmpfs_info(ino->ino, NULL, &usz)) {
            fsize = usz;
        }
    } else if (S_ISLNK(st->st_mode)) {
        uint8_t *t = NULL;
        size_t tlen = 0;
        if (apfs_read_xattr_alloc(ino->ino, "com.apple.fs.symlink", &t, &tlen)) {
            fsize = (tlen > 0 && t[tlen - 1] == '\0') ? (tlen - 1) : tlen;
            free(t);
        }
    }
    st->st_size = (off_t)fsize;
    st->st_blocks = (blkcnt_t)((fsize + 511) / 512);
    st->st_atime = (time_t)(ino->access_ns / 1000000000ULL);
    st->st_mtime = (time_t)(ino->mod_ns / 1000000000ULL);
    st->st_ctime = (time_t)(ino->change_ns / 1000000000ULL);
}

static int apfs_getattr(const char *path, struct stat *st) {
    pthread_mutex_lock(&g_apfs.lock);
    apfs_inode_t ino;
    int rc = apfs_resolve_path(path, &ino);
    if (rc == 0) fill_stat_from_apfs_inode(&ino, st);
    pthread_mutex_unlock(&g_apfs.lock);
    return rc;
}

typedef struct {
    void *buf;
    fuse_fill_dir_t filler;
} apfs_readdir_ctx_t;

static bool apfs_readdir_cb(uint64_t oid, uint8_t type,
                            const uint8_t *kp, uint16_t kl,
                            const uint8_t *vp, uint16_t vl, void *ctx) {
    (void)oid; (void)type;
    if (vl < 18) return true;
    apfs_readdir_ctx_t *rc = (apfs_readdir_ctx_t *)ctx;
    char name[512];
    if (!extract_drec_name(kp, kl, name, sizeof(name))) return true;

    uint64_t child_ino = rd_le64(vp);
    struct stat st;
    apfs_inode_t ino;
    if (apfs_get_inode(child_ino, &ino)) {
        fill_stat_from_apfs_inode(&ino, &st);
        rc->filler(rc->buf, name, &st, 0);
    } else {
        rc->filler(rc->buf, name, NULL, 0);
    }
    return true;
}

static int apfs_readdir(const char *path, void *buf, fuse_fill_dir_t filler,
                        off_t offset, struct fuse_file_info *fi) {
    (void)offset; (void)fi;
    pthread_mutex_lock(&g_apfs.lock);
    apfs_inode_t ino;
    int rc = apfs_resolve_path(path, &ino);
    if (rc == 0 && !S_ISDIR(ino.mode)) rc = -ENOTDIR;
    if (rc == 0) {
        filler(buf, ".", NULL, 0);
        filler(buf, "..", NULL, 0);
        apfs_readdir_ctx_t rctx = { buf, filler };
        cat_traverse_node(g_apfs.cat_root_oid, ino.ino, APFS_TYPE_DIR_REC, apfs_readdir_cb, &rctx, 0);
    }
    pthread_mutex_unlock(&g_apfs.lock);
    return rc;
}

static int apfs_readlink(const char *path, char *buf, size_t size) {
    if (size == 0) return -EINVAL;
    pthread_mutex_lock(&g_apfs.lock);
    apfs_inode_t ino;
    int rc = apfs_resolve_path(path, &ino);
    if (rc == 0 && !S_ISLNK(ino.mode)) rc = -EINVAL;
    if (rc == 0) {
        uint8_t *t = NULL;
        size_t tlen = 0;
        if (apfs_read_xattr_alloc(ino.ino, "com.apple.fs.symlink", &t, &tlen)) {
            if (tlen > 0 && t[tlen - 1] == '\0') tlen--;
            size_t cpy = (tlen < size - 1) ? tlen : size - 1;
            memcpy(buf, t, cpy);
            buf[cpy] = '\0';
            free(t);
        } else if (ino.size > 0) {
            size_t to_read = (ino.size < size - 1) ? (size_t)ino.size : size - 1;
            ssize_t n = apfs_read_dstream(ino.private_id, ino.size, (uint8_t *)buf, to_read, 0);
            if (n < 0) rc = (int)n;
            else buf[n] = '\0';
        } else {
            buf[0] = '\0';
        }
    }
    pthread_mutex_unlock(&g_apfs.lock);
    return rc;
}

static int apfs_open(const char *path, struct fuse_file_info *fi) {
    if (fi->flags & (O_WRONLY | O_RDWR | O_CREAT | O_TRUNC)) return -EROFS;
    pthread_mutex_lock(&g_apfs.lock);
    apfs_inode_t ino;
    int rc = apfs_resolve_path(path, &ino);
    if (rc == 0 && S_ISDIR(ino.mode)) rc = -EISDIR;
    pthread_mutex_unlock(&g_apfs.lock);
    return rc;
}

static int apfs_read(const char *path, char *buf, size_t size, off_t offset,
                     struct fuse_file_info *fi) {
    (void)fi;
    if (offset < 0) return -EINVAL;
    pthread_mutex_lock(&g_apfs.lock);
    apfs_inode_t ino;
    int rc = apfs_resolve_path(path, &ino);
    if (rc != 0) { pthread_mutex_unlock(&g_apfs.lock); return rc; }
    if (S_ISDIR(ino.mode)) { pthread_mutex_unlock(&g_apfs.lock); return -EISDIR; }

    /* Check transparent decmpfs decompression first */
    uint8_t *dec = NULL;
    size_t declen = 0;
    if (apfs_decmpfs_read_all(ino.ino, &dec, &declen)) {
        ssize_t ret = 0;
        if ((uint64_t)offset < declen) {
            size_t avail = declen - (size_t)offset;
            if (avail > size) avail = size;
            memcpy(buf, dec + offset, avail);
            ret = (ssize_t)avail;
        }
        free(dec);
        pthread_mutex_unlock(&g_apfs.lock);
        return (int)ret;
    }

    ssize_t n = apfs_read_dstream(ino.private_id, ino.size, (uint8_t *)buf, size, (uint64_t)offset);
    pthread_mutex_unlock(&g_apfs.lock);
    return (int)n;
}

static int apfs_getxattr(const char *path, const char *name, char *value, size_t size) {
    pthread_mutex_lock(&g_apfs.lock);
    apfs_inode_t ino;
    int rc = apfs_resolve_path(path, &ino);
    if (rc != 0) { pthread_mutex_unlock(&g_apfs.lock); return rc; }

    uint8_t *xd = NULL;
    size_t xlen = 0;
    if (!apfs_read_xattr_alloc(ino.ino, name, &xd, &xlen)) {
        pthread_mutex_unlock(&g_apfs.lock);
        return -ENOATTR;
    }
    int ret;
    if (size == 0) {
        ret = (int)xlen;
    } else if (size < xlen) {
        ret = -ERANGE;
    } else {
        if (xlen > 0) memcpy(value, xd, xlen);
        ret = (int)xlen;
    }
    free(xd);
    pthread_mutex_unlock(&g_apfs.lock);
    return ret;
}

typedef struct {
    char  *out;
    size_t cap;
    size_t pos;
    bool   overflow;
} xattr_list_ctx_t;

static bool xattr_list_cb(uint64_t oid, uint8_t type,
                          const uint8_t *kp, uint16_t kl,
                          const uint8_t *vp, uint16_t vl, void *ctx) {
    (void)oid; (void)type; (void)vp; (void)vl;
    if (kl < 10) return true;
    xattr_list_ctx_t *lc = (xattr_list_ctx_t *)ctx;
    uint16_t nlen = rd_le16(kp + 8);
    if (10U + nlen > kl || nlen == 0) return true;
    char name[512];
    size_t cpy = (nlen < sizeof(name) - 1) ? nlen : sizeof(name) - 1;
    memcpy(name, kp + 10, cpy);
    name[cpy] = '\0';
    size_t need = strlen(name) + 1;
    if (lc->cap > 0) {
        if (lc->pos + need > lc->cap) { lc->overflow = true; return false; }
        memcpy(lc->out + lc->pos, name, need);
    }
    lc->pos += need;
    return true;
}

static int apfs_listxattr(const char *path, char *out, size_t size) {
    pthread_mutex_lock(&g_apfs.lock);
    apfs_inode_t ino;
    int rc = apfs_resolve_path(path, &ino);
    if (rc != 0) { pthread_mutex_unlock(&g_apfs.lock); return rc; }

    xattr_list_ctx_t lc = { out, size, 0, false };
    cat_traverse_node(g_apfs.cat_root_oid, ino.ino, APFS_TYPE_XATTR, xattr_list_cb, &lc, 0);
    pthread_mutex_unlock(&g_apfs.lock);
    return lc.overflow ? -ERANGE : (int)lc.pos;
}

static int apfs_statfs(const char *path, struct statvfs *stv) {
    (void)path;
    pthread_mutex_lock(&g_apfs.lock);
    memset(stv, 0, sizeof(*stv));
    stv->f_bsize = g_apfs.block_size;
    stv->f_frsize = g_apfs.block_size;
    stv->f_blocks = g_apfs.block_count;
    stv->f_bfree = 0;
    stv->f_bavail = 0;
    stv->f_namemax = 255;
    pthread_mutex_unlock(&g_apfs.lock);
    return 0;
}

static void apfs_destroy(void *userdata) {
    (void)userdata;
    if (g_apfs.fd >= 0) {
        close(g_apfs.fd);
        g_apfs.fd = -1;
    }
}

/* =========================================================================
 * Container & Volume Initialization
 * ========================================================================= */

static int apfs_open_volume(const char *dev_path, uint64_t forced_offset, uint32_t vol_index) {
    memset(&g_apfs, 0, sizeof(g_apfs));
    pthread_mutex_init(&g_apfs.lock, NULL);
    g_apfs.part_offset = forced_offset;
    g_apfs.fd = open(dev_path, O_RDONLY);
    if (g_apfs.fd < 0) {
        fprintf(stderr, "mount_apfs: open(%s) failed: %s\n", dev_path, strerror(errno));
        return -1;
    }

    uint8_t hdr[4096];
    if (apfs_pread_all(g_apfs.part_offset, hdr, sizeof(hdr)) != 0) {
        fprintf(stderr, "mount_apfs: failed reading header\n");
        return -1;
    }

    /* Auto-detect GPT APFS partition if NXSB is not directly at offset 0 */
    if (forced_offset == 0 && rd_le32(hdr + 32) != APFS_NX_MAGIC) {
        if (memcmp(hdr + 512, "EFI PART", 8) == 0) {
            uint64_t ent_lba  = rd_le64(hdr + 512 + 72);
            uint32_t num_ents = rd_le32(hdr + 512 + 80);
            uint32_t ent_sz   = rd_le32(hdr + 512 + 84);
            static const uint8_t apfs_guid[16] = {
                0xEF, 0x57, 0x34, 0x7C, 0x00, 0x00, 0xAA, 0x11,
                0xAA, 0x11, 0x00, 0x30, 0x65, 0x43, 0xEC, 0xAC
            };
            if (ent_sz >= 128 && num_ents <= 256) {
                uint8_t pe[128];
                for (uint32_t i = 0; i < num_ents; i++) {
                    if (apfs_pread_all(ent_lba * 512ULL + (uint64_t)i * ent_sz, pe, 128) != 0) break;
                    if (memcmp(pe, apfs_guid, 16) == 0) {
                        uint64_t first_lba = rd_le64(pe + 32);
                        g_apfs.part_offset = first_lba * 512ULL;
                        if (apfs_pread_all(g_apfs.part_offset, hdr, sizeof(hdr)) == 0) break;
                    }
                }
            }
        }
    }

    if (rd_le32(hdr + 32) != APFS_NX_MAGIC) {
        fprintf(stderr, "mount_apfs: NXSB superblock not found on %s\n", dev_path);
        return -1;
    }

    uint32_t bs = rd_le32(hdr + 36);
    if (bs < 4096 || bs > 65536 || (bs & (bs - 1)) != 0) {
        fprintf(stderr, "mount_apfs: invalid block size %u\n", bs);
        return -1;
    }
    g_apfs.block_size = bs;

    /* Read full NXSB block & scan checkpoint descriptor area for latest XID */
    uint8_t *nxsb = (uint8_t *)malloc(bs);
    if (!nxsb) return -1;
    if (apfs_read_block(0, nxsb) != 0) { free(nxsb); return -1; }

    uint64_t best_xid = rd_le64(nxsb + 16);
    uint32_t desc_blocks = rd_le32(nxsb + 104);
    uint64_t desc_base   = rd_le64(nxsb + 112);
    if ((desc_blocks & 0x80000000U) == 0 && desc_blocks > 0 && desc_blocks <= 4096 && desc_base > 0) {
        uint8_t *tmp = (uint8_t *)malloc(bs);
        if (tmp) {
            for (uint32_t i = 0; i < desc_blocks; i++) {
                if (apfs_read_block(desc_base + i, tmp) == 0 &&
                    rd_le32(tmp + 32) == APFS_NX_MAGIC) {
                    uint64_t xid = rd_le64(tmp + 16);
                    if (xid > best_xid) {
                        best_xid = xid;
                        memcpy(nxsb, tmp, bs);
                    }
                }
            }
            free(tmp);
        }
    }

    g_apfs.nx_xid      = rd_le64(nxsb + 16);
    g_apfs.block_count = rd_le64(nxsb + 40);
    uint64_t nx_omap_paddr = rd_le64(nxsb + 160);
    uint64_t vol_oid = (vol_index < 100) ? rd_le64(nxsb + 184 + (size_t)vol_index * 8) : 0;
    free(nxsb);

    if (nx_omap_paddr == 0 || vol_oid == 0) {
        fprintf(stderr, "mount_apfs: missing container omap or volume %u\n", vol_index);
        return -1;
    }

    /* Read container omap_phys_t */
    uint8_t *omap_blk = (uint8_t *)malloc(bs);
    if (!omap_blk || apfs_read_block(nx_omap_paddr, omap_blk) != 0) {
        free(omap_blk);
        fprintf(stderr, "mount_apfs: failed reading container omap\n");
        return -1;
    }
    g_apfs.nx_omap_tree_paddr = rd_le64(omap_blk + 48);
    free(omap_blk);

    /* Resolve APSB volume superblock physical block */
    uint64_t apsb_paddr = 0;
    if (!apfs_omap_lookup(g_apfs.nx_omap_tree_paddr, vol_oid, g_apfs.nx_xid, &apsb_paddr)) {
        fprintf(stderr, "mount_apfs: failed resolving volume oid %llu\n", (unsigned long long)vol_oid);
        return -1;
    }

    uint8_t *apsb = (uint8_t *)malloc(bs);
    if (!apsb || apfs_read_block(apsb_paddr, apsb) != 0 || rd_le32(apsb + 32) != APFS_VOL_MAGIC) {
        free(apsb);
        fprintf(stderr, "mount_apfs: invalid APSB superblock at block %llu\n", (unsigned long long)apsb_paddr);
        return -1;
    }

    g_apfs.vol_xid       = rd_le64(apsb + 16);
    uint64_t vol_omap_pa = rd_le64(apsb + 128);
    g_apfs.cat_root_oid  = rd_le64(apsb + 136);
    if (bs >= 960) {
        memcpy(g_apfs.vol_name, apsb + 704, 255);
        g_apfs.vol_name[255] = '\0';
    }
    free(apsb);

    uint8_t *vomap = (uint8_t *)malloc(bs);
    if (!vomap || apfs_read_block(vol_omap_pa, vomap) != 0) {
        free(vomap);
        fprintf(stderr, "mount_apfs: failed reading volume omap\n");
        return -1;
    }
    g_apfs.vol_omap_tree_paddr = rd_le64(vomap + 48);
    free(vomap);
    return 0;
}

static struct fuse_operations apfs_ops = {
    .getattr   = apfs_getattr,
    .readdir   = apfs_readdir,
    .readlink  = apfs_readlink,
    .open      = apfs_open,
    .read      = apfs_read,
    .getxattr  = apfs_getxattr,
    .listxattr = apfs_listxattr,
    .statfs    = apfs_statfs,
    .destroy   = apfs_destroy,
};

int main(int argc, char *argv[]) {
    bool foreground = false;
    uint64_t part_offset = 0;
    uint32_t vol_index = 0;
    const char *device = NULL;
    const char *mountpoint = NULL;
    char fsname_opt[PATH_MAX + 32] = "";

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-f") == 0) {
            foreground = true;
        } else if (strcmp(argv[i], "-r") == 0) {
            /* always read-only */
        } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            const char *opt = argv[++i];
            const char *offp = strstr(opt, "offset=");
            if (offp) part_offset = strtoull(offp + 7, NULL, 0);
            const char *volp = strstr(opt, "vol=");
            if (volp) vol_index = (uint32_t)strtoul(volp + 4, NULL, 0);
            const char *fsp = strstr(opt, "fsname=");
            if (fsp) {
                snprintf(fsname_opt, sizeof(fsname_opt), "%s", fsp);
                char *comma = strchr(fsname_opt, ',');
                if (comma) *comma = '\0';
            }
        } else if (argv[i][0] == '-') {
            continue;
        } else if (!device) {
            device = argv[i];
        } else if (!mountpoint) {
            mountpoint = argv[i];
        }
    }

    if (!device || !mountpoint) {
        fprintf(stderr, "usage: mount_apfs [-f] [-o offset=N,vol=N,fsname=...] <device|image> <mountpoint>\n");
        return 2;
    }

    if (apfs_open_volume(device, part_offset, vol_index) != 0) {
        return 1;
    }

    char *fuse_argv[16];
    int fuse_argc = 0;
    fuse_argv[fuse_argc++] = argv[0];
    if (foreground) fuse_argv[fuse_argc++] = "-f";
    fuse_argv[fuse_argc++] = "-s";
    fuse_argv[fuse_argc++] = "-o";
    fuse_argv[fuse_argc++] = "ro";
    char fsname_buf[PATH_MAX + 32];
    if (fsname_opt[0]) {
        snprintf(fsname_buf, sizeof(fsname_buf), "%s", fsname_opt);
    } else {
        snprintf(fsname_buf, sizeof(fsname_buf), "fsname=%s", device);
    }
    fuse_argv[fuse_argc++] = "-o";
    fuse_argv[fuse_argc++] = fsname_buf;
    fuse_argv[fuse_argc++] = (char *)mountpoint;
    fuse_argv[fuse_argc] = NULL;

    return fuse_main(fuse_argc, fuse_argv, &apfs_ops, NULL);
}
