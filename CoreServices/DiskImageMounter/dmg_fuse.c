/* SPDX-License-Identifier: MPL-2.0 */
/*
 * dmg_fuse.c — On-demand UDIF (.dmg) random-access block reader & live FUSE
 * filesystem server (HFS+/HFSX + APFS) for EdenOS DiskImageMounter.
 *
 * Supports UDIF koly + XML blkx/mish chunks:
 *   - ZERO / IGNORE (0x00000000, 0x00000002)
 *   - RAW / UDRO    (0x00000001)
 *   - ZLIB / UDZO   (0x80000005) via libz.1.dylib
 *   - BZIP2 / UDBZ  (0x80000006) via libbz2.1.0.dylib
 *   - LZFSE / ULFO  (0x80000007) via upstream contrib/lzfse (liblzfse.a)
 *
 * Mounts HFS+/HFSX or APFS partitions directly at /Volumes/<Name> over
 * EdenFUSE (Libraries/libfuse) with zero temp-directory extraction.
 */

#define _DARWIN_C_SOURCE
#define FUSE_USE_VERSION 26

#include "dmg_fuse.h"

#include <fuse/fuse.h>
#include <lzfse.h>
#include <lzvn_decode_base.h>
#include <zlib.h>

#include <ctype.h>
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
#include <unistd.h>

/* Standard libbz2 ABI prototype (linked via /usr/lib/libbz2.1.0.dylib) */
extern int BZ2_bzBuffToBuffDecompress(char *dest, unsigned int *destLen,
                                      char *source, unsigned int sourceLen,
                                      int small, int verbosity);

#ifndef ENOATTR
#define ENOATTR ENODATA
#endif

/* =========================================================================
 * Endian Helpers
 * ========================================================================= */

static inline uint16_t rd_be16(const uint8_t *p) {
    return ((uint16_t)p[0] << 8) | (uint16_t)p[1];
}
static inline uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static inline uint64_t rd_be64(const uint8_t *p) {
    return ((uint64_t)rd_be32(p) << 32) | (uint64_t)rd_be32(p + 4);
}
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

/* =========================================================================
 * Base64 Decoder (for XML plist <data> mish blocks)
 * ========================================================================= */

static int b64_val(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static uint8_t *base64_decode(const char *in, size_t in_len, size_t *out_len) {
    uint8_t *out = (uint8_t *)malloc((in_len * 3) / 4 + 4);
    if (!out) return NULL;
    size_t o = 0;
    uint32_t acc = 0;
    int bits = 0;
    for (size_t i = 0; i < in_len; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == '=') break;
        int v = b64_val(c);
        if (v < 0) continue;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out[o++] = (uint8_t)((acc >> bits) & 0xFF);
        }
    }
    *out_len = o;
    return out;
}

/* =========================================================================
 * UDIF Random-Access Block Stream (koly + blkx/mish + 4-slot chunk cache)
 * ========================================================================= */

#define UDIF_CHUNK_ZERO    0x00000000U
#define UDIF_CHUNK_RAW     0x00000001U
#define UDIF_CHUNK_IGNORE  0x00000002U
#define UDIF_CHUNK_ZLIB    0x80000005U
#define UDIF_CHUNK_BZIP2   0x80000006U
#define UDIF_CHUNK_LZFSE   0x80000007U
#define UDIF_CHUNK_COMMENT 0x7FFFFFFEU
#define UDIF_CHUNK_LAST    0xFFFFFFFFU

typedef struct {
    uint32_t type;
    uint64_t sector_num;
    uint64_t sector_count;
    uint64_t comp_offset;
    uint64_t comp_length;
} udif_chunk_t;

#define CACHE_SLOTS 4

typedef struct {
    size_t   chunk_idx;
    uint8_t *data;
    size_t   len;
    uint64_t age;
    bool     valid;
} chunk_cache_slot_t;

typedef struct {
    int           fd;
    bool          is_udif;
    uint64_t      data_fork_offset;
    uint64_t      part_offset;   /* extra byte offset within partition (e.g. GPT) */
    uint64_t      total_bytes;
    udif_chunk_t *chunks;
    size_t        num_chunks;
    char          comp_kind[32];

    chunk_cache_slot_t cache[CACHE_SLOTS];
    uint64_t      cache_tick;
    pthread_mutex_t lock;
} udif_stream_t;

static int pread_exact(int fd, uint64_t off, void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = pread(fd, p + done, len - done, (off_t)(off + done));
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return -EIO;
        }
        done += (size_t)n;
    }
    return 0;
}

static void udif_close(udif_stream_t *s) {
    if (!s) return;
    if (s->fd >= 0) close(s->fd);
    s->fd = -1;
    free(s->chunks);
    s->chunks = NULL;
    for (int i = 0; i < CACHE_SLOTS; i++) {
        free(s->cache[i].data);
        s->cache[i].data = NULL;
        s->cache[i].valid = false;
    }
}

static int udif_load_chunk(udif_stream_t *s, size_t idx, const uint8_t **out_data, size_t *out_len) {
    for (int i = 0; i < CACHE_SLOTS; i++) {
        if (s->cache[i].valid && s->cache[i].chunk_idx == idx) {
            s->cache[i].age = ++s->cache_tick;
            *out_data = s->cache[i].data;
            *out_len = s->cache[i].len;
            return 0;
        }
    }

    const udif_chunk_t *c = &s->chunks[idx];
    uint64_t uncomp_u64 = c->sector_count * 512ULL;
    if (uncomp_u64 == 0 || uncomp_u64 > 64ULL * 1024 * 1024) return -EIO;
    size_t uncomp_len = (size_t)uncomp_u64;

    uint8_t *dst = (uint8_t *)malloc(uncomp_len);
    if (!dst) return -ENOMEM;

    if (c->type == UDIF_CHUNK_ZERO || c->type == UDIF_CHUNK_IGNORE) {
        memset(dst, 0, uncomp_len);
    } else if (c->type == UDIF_CHUNK_RAW) {
        size_t to_read = (c->comp_length < uncomp_len) ? (size_t)c->comp_length : uncomp_len;
        if (to_read < uncomp_len) memset(dst + to_read, 0, uncomp_len - to_read);
        if (to_read > 0 && pread_exact(s->fd, s->data_fork_offset + c->comp_offset, dst, to_read) != 0) {
            free(dst);
            return -EIO;
        }
    } else {
        if (c->comp_length == 0 || c->comp_length > 64ULL * 1024 * 1024) {
            free(dst);
            return -EIO;
        }
        uint8_t *comp = (uint8_t *)malloc((size_t)c->comp_length);
        if (!comp) { free(dst); return -ENOMEM; }
        if (pread_exact(s->fd, s->data_fork_offset + c->comp_offset, comp, (size_t)c->comp_length) != 0) {
            free(comp);
            free(dst);
            return -EIO;
        }

        int ok = 0;
        if (c->type == UDIF_CHUNK_ZLIB) {
            uLongf dl = (uLongf)uncomp_len;
            if (uncompress(dst, &dl, comp, (uLong)c->comp_length) == Z_OK) ok = 1;
        } else if (c->type == UDIF_CHUNK_BZIP2) {
            unsigned int dl = (unsigned int)uncomp_len;
            if (BZ2_bzBuffToBuffDecompress((char *)dst, &dl, (char *)comp,
                                           (unsigned int)c->comp_length, 0, 0) == 0) ok = 1;
        } else if (c->type == UDIF_CHUNK_LZFSE) {
            size_t got = lzfse_decode_buffer(dst, uncomp_len, comp, (size_t)c->comp_length, NULL);
            if (got > 0) ok = 1;
        }
        free(comp);
        if (!ok) {
            free(dst);
            return -EIO;
        }
    }

    int victim = 0;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < CACHE_SLOTS; i++) {
        if (!s->cache[i].valid) { victim = i; break; }
        if (s->cache[i].age < oldest) { oldest = s->cache[i].age; victim = i; }
    }
    free(s->cache[victim].data);
    s->cache[victim].data = dst;
    s->cache[victim].len = uncomp_len;
    s->cache[victim].chunk_idx = idx;
    s->cache[victim].age = ++s->cache_tick;
    s->cache[victim].valid = true;

    *out_data = dst;
    *out_len = uncomp_len;
    return 0;
}

static int udif_read(udif_stream_t *s, uint64_t off, void *buf, size_t len) {
    if (len == 0) return 0;
    uint64_t abs_off = s->part_offset + off;
    if (!s->is_udif) {
        return pread_exact(s->fd, abs_off, buf, len);
    }

    uint8_t *out = (uint8_t *)buf;
    size_t done = 0;
    while (done < len) {
        uint64_t pos = abs_off + done;
        uint64_t sector = pos / 512ULL;

        /* Find chunk covering sector */
        size_t found = s->num_chunks;
        for (size_t i = 0; i < s->num_chunks; i++) {
            uint64_t s0 = s->chunks[i].sector_num;
            uint64_t s1 = s0 + s->chunks[i].sector_count;
            if (sector >= s0 && sector < s1) { found = i; break; }
        }
        if (found == s->num_chunks) {
            /* Unmapped region -> zero fill */
            size_t step = 512 - (size_t)(pos % 512ULL);
            if (step > len - done) step = len - done;
            memset(out + done, 0, step);
            done += step;
            continue;
        }

        const udif_chunk_t *c = &s->chunks[found];
        uint64_t c_start = c->sector_num * 512ULL;
        uint64_t c_end   = (c->sector_num + c->sector_count) * 512ULL;
        size_t avail = (size_t)(c_end - pos);
        if (avail > len - done) avail = len - done;

        if (c->type == UDIF_CHUNK_ZERO || c->type == UDIF_CHUNK_IGNORE) {
            memset(out + done, 0, avail);
        } else if (c->type == UDIF_CHUNK_RAW) {
            uint64_t file_off = s->data_fork_offset + c->comp_offset + (pos - c_start);
            int rc = pread_exact(s->fd, file_off, out + done, avail);
            if (rc != 0) return rc;
        } else {
            const uint8_t *cdata = NULL;
            size_t clen = 0;
            int rc = udif_load_chunk(s, found, &cdata, &clen);
            if (rc != 0) return rc;
            size_t in_off = (size_t)(pos - c_start);
            if (in_off + avail > clen) return -EIO;
            memcpy(out + done, cdata + in_off, avail);
        }
        done += avail;
    }
    return 0;
}

static bool parse_mish_chunks(const uint8_t *mish, size_t mlen,
                              uint64_t *out_total_bytes,
                              udif_chunk_t **out_chunks, size_t *out_count,
                              char *comp_kind, size_t comp_sz) {
    if (mlen < 204 || memcmp(mish, "mish", 4) != 0) return false;
    uint32_t nchunks = rd_be32(mish + 200);
    if (nchunks == 0 || 204ULL + (uint64_t)nchunks * 40ULL > mlen) return false;

    udif_chunk_t *arr = (udif_chunk_t *)calloc(nchunks, sizeof(udif_chunk_t));
    if (!arr) return false;

    size_t cnt = 0;
    uint64_t max_sector = 0;
    snprintf(comp_kind, comp_sz, "UDRO");

    for (uint32_t i = 0; i < nchunks; i++) {
        const uint8_t *e = mish + 204 + (size_t)i * 40;
        uint32_t etype = rd_be32(e + 0);
        if (etype == UDIF_CHUNK_LAST) break;
        if (etype == UDIF_CHUNK_COMMENT) continue;
        arr[cnt].type         = etype;
        arr[cnt].sector_num   = rd_be64(e + 8);
        arr[cnt].sector_count = rd_be64(e + 16);
        arr[cnt].comp_offset  = rd_be64(e + 24);
        arr[cnt].comp_length  = rd_be64(e + 32);
        if (etype == UDIF_CHUNK_ZLIB) snprintf(comp_kind, comp_sz, "UDZO");
        else if (etype == UDIF_CHUNK_BZIP2) snprintf(comp_kind, comp_sz, "UDBZ");
        else if (etype == UDIF_CHUNK_LZFSE) snprintf(comp_kind, comp_sz, "ULFO");
        if (arr[cnt].sector_num + arr[cnt].sector_count > max_sector) {
            max_sector = arr[cnt].sector_num + arr[cnt].sector_count;
        }
        cnt++;
    }
    if (cnt == 0) { free(arr); return false; }
    *out_chunks = arr;
    *out_count = cnt;
    *out_total_bytes = max_sector * 512ULL;
    return true;
}

static int udif_open(const char *path, udif_stream_t *s, dmg_fs_type_t *out_fs) {
    memset(s, 0, sizeof(*s));
    pthread_mutex_init(&s->lock, NULL);
    s->fd = open(path, O_RDONLY);
    if (s->fd < 0) return -errno;

    struct stat st;
    if (fstat(s->fd, &st) != 0 || st.st_size < 512) {
        udif_close(s);
        return -EINVAL;
    }

    uint8_t koly[512];
    if (pread_exact(s->fd, (uint64_t)st.st_size - 512ULL, koly, 512) == 0 &&
        memcmp(koly, "koly", 4) == 0) {
        uint64_t df_off  = rd_be64(koly + 24);
        uint64_t xml_off = rd_be64(koly + 216);
        uint64_t xml_len = rd_be64(koly + 224);

        if (xml_len > 0 && xml_len <= 16ULL * 1024 * 1024 &&
            xml_off + xml_len <= (uint64_t)st.st_size) {
            char *xml = (char *)malloc((size_t)xml_len + 1);
            if (xml && pread_exact(s->fd, xml_off, xml, (size_t)xml_len) == 0) {
                xml[xml_len] = '\0';
                /* Walk <data>...</data> elements inside <key>blkx</key> */
                const char *blkx = strstr(xml, "<key>blkx</key>");
                const char *cur = blkx ? blkx : xml;
                bool picked = false;

                while ((cur = strstr(cur, "<data>")) != NULL) {
                    const char *end = strstr(cur + 6, "</data>");
                    if (!end) break;
                    size_t mlen = 0;
                    uint8_t *mish = base64_decode(cur + 6, (size_t)(end - (cur + 6)), &mlen);
                    cur = end + 7;
                    if (!mish) continue;

                    udif_chunk_t *chunks = NULL;
                    size_t nchunks = 0;
                    uint64_t tbytes = 0;
                    char ckind[32] = "";
                    if (parse_mish_chunks(mish, mlen, &tbytes, &chunks, &nchunks, ckind, sizeof(ckind))) {
                        /* Test-read first 4096 bytes of this partition for HFS+ or APFS */
                        udif_stream_t test;
                        memset(&test, 0, sizeof(test));
                        test.fd = s->fd;
                        test.is_udif = true;
                        test.data_fork_offset = df_off;
                        test.total_bytes = tbytes;
                        test.chunks = chunks;
                        test.num_chunks = nchunks;
                        uint8_t probe[4096];
                        memset(probe, 0, sizeof(probe));
                        if (udif_read(&test, 0, probe, sizeof(probe)) == 0) {
                            dmg_fs_type_t fst = DMG_FS_UNKNOWN;
                            if ((probe[1024] == 'H' && (probe[1025] == '+' || probe[1025] == 'X'))) {
                                fst = DMG_FS_HFSPLUS;
                            } else if (rd_le32(probe + 32) == 0x4253584EU) {
                                fst = DMG_FS_APFS;
                            }
                            for (int k = 0; k < CACHE_SLOTS; k++) free(test.cache[k].data);
                            if (fst != DMG_FS_UNKNOWN) {
                                s->is_udif = true;
                                s->data_fork_offset = df_off;
                                s->total_bytes = tbytes;
                                s->chunks = chunks;
                                s->num_chunks = nchunks;
                                snprintf(s->comp_kind, sizeof(s->comp_kind), "%s", ckind);
                                *out_fs = fst;
                                picked = true;
                                free(mish);
                                break;
                            }
                        } else {
                            for (int k = 0; k < CACHE_SLOTS; k++) free(test.cache[k].data);
                        }
                        free(chunks);
                    }
                    free(mish);
                }
                free(xml);
                if (picked) return 0;
            } else {
                free(xml);
            }
        }
    }

    /* Fallback: bare raw HFS+ or APFS image */
    s->is_udif = false;
    s->total_bytes = (uint64_t)st.st_size;
    snprintf(s->comp_kind, sizeof(s->comp_kind), "RAW");
    uint8_t probe[4096];
    memset(probe, 0, sizeof(probe));
    if (udif_read(s, 0, probe, sizeof(probe)) == 0) {
        if (probe[1024] == 'H' && (probe[1025] == '+' || probe[1025] == 'X')) {
            *out_fs = DMG_FS_HFSPLUS;
            return 0;
        }
        if (rd_le32(probe + 32) == 0x4253584EU) {
            *out_fs = DMG_FS_APFS;
            return 0;
        }
    }
    udif_close(s);
    return -EINVAL;
}

/* =========================================================================
 * Live HFS+/HFSX Reader atop udif_stream_t (Zero Temp-Dir Extraction)
 * ========================================================================= */

typedef struct {
    uint32_t start_block;
    uint32_t block_count;
} hfs_ext_t;

typedef struct {
    uint64_t  logical_size;
    uint32_t  total_blocks;
    hfs_ext_t extents[8];
} hfs_fork_t;

typedef struct {
    uint32_t block_size;
    uint32_t total_blocks;
    hfs_fork_t catalog_fork;
    uint16_t cat_node_size;
    uint32_t cat_first_leaf;
    char     vol_name[256];
} hfs_vol_t;

typedef struct {
    uint32_t cnid;
    uint32_t parent_cnid;
    bool     is_dir;
    uint16_t mode;
    uint32_t uid;
    uint32_t gid;
    uint32_t mtime;
    hfs_fork_t data_fork;
    char     name[256];
} hfs_item_t;

static udif_stream_t g_stream;
static dmg_fs_type_t g_fs_type = DMG_FS_UNKNOWN;
static hfs_vol_t     g_hfs;

static void parse_hfs_fork(const uint8_t *p, hfs_fork_t *f) {
    f->logical_size = rd_be64(p + 0);
    f->total_blocks = rd_be32(p + 12);
    for (int i = 0; i < 8; i++) {
        f->extents[i].start_block = rd_be32(p + 16 + i * 8);
        f->extents[i].block_count = rd_be32(p + 20 + i * 8);
    }
}

static int hfs_read_fork(const hfs_fork_t *f, uint64_t off, uint8_t *buf, size_t len) {
    if (off >= f->logical_size) return 0;
    if (off + len > f->logical_size) len = (size_t)(f->logical_size - off);
    size_t done = 0;
    uint64_t bs = g_hfs.block_size;
    while (done < len) {
        uint64_t pos = off + done;
        uint64_t blk = pos / bs;
        uint64_t boff = pos % bs;
        uint64_t acc = 0;
        bool found = false;
        for (int i = 0; i < 8; i++) {
            if (f->extents[i].block_count == 0) break;
            if (blk < acc + f->extents[i].block_count) {
                uint64_t pblk = (uint64_t)f->extents[i].start_block + (blk - acc);
                size_t chunk = (size_t)(bs - boff);
                if (chunk > len - done) chunk = len - done;
                int rc = udif_read(&g_stream, pblk * bs + boff, buf + done, chunk);
                if (rc != 0) return rc;
                done += chunk;
                found = true;
                break;
            }
            acc += f->extents[i].block_count;
        }
        if (!found) {
            memset(buf + done, 0, len - done);
            done = len;
        }
    }
    return (int)done;
}

static void hfs_utf16be_to_utf8(const uint8_t *src, size_t nchars, char *dst, size_t dst_sz) {
    size_t o = 0;
    for (size_t i = 0; i < nchars; i++) {
        uint16_t cp = rd_be16(src + i * 2);
        if (cp == 0) break;
        if (cp < 0x80) {
            if (o + 1 >= dst_sz) break;
            dst[o++] = (char)cp;
        } else if (cp < 0x800) {
            if (o + 2 >= dst_sz) break;
            dst[o++] = (char)(0xC0 | (cp >> 6));
            dst[o++] = (char)(0x80 | (cp & 0x3F));
        } else {
            if (o + 3 >= dst_sz) break;
            dst[o++] = (char)(0xE0 | (cp >> 12));
            dst[o++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            dst[o++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    if (dst_sz > 0) dst[o] = '\0';
}

typedef bool (*hfs_cat_cb)(const hfs_item_t *item, void *ctx);

static void hfs_scan_catalog(uint32_t want_parent, hfs_cat_cb cb, void *ctx) {
    uint16_t nsz = g_hfs.cat_node_size;
    if (nsz < 512 || nsz > 32768) return;
    uint8_t *node = (uint8_t *)malloc(nsz);
    if (!node) return;

    uint32_t cur = g_hfs.cat_first_leaf;
    uint32_t guard = 0;
    while (cur != 0 && guard++ < 65536) {
        if (hfs_read_fork(&g_hfs.catalog_fork, (uint64_t)cur * nsz, node, nsz) != (int)nsz) break;
        uint32_t flink = rd_be32(node + 0);
        int8_t kind = (int8_t)node[8];
        uint16_t nrecs = rd_be16(node + 10);
        if (kind != -1) { cur = flink; continue; }

        for (uint16_t r = 0; r < nrecs; r++) {
            uint16_t roff = rd_be16(node + nsz - (r + 1) * 2);
            if (roff + 8 > nsz) continue;
            uint16_t klen = rd_be16(node + roff);
            if (klen < 6 || roff + 2 + klen > nsz) continue;
            uint32_t parent_id = rd_be32(node + roff + 2);
            if (want_parent != 0 && parent_id != want_parent) continue;

            uint16_t nlen = rd_be16(node + roff + 6);
            if (6 + (size_t)nlen * 2 > klen) continue;

            size_t doff = roff + 2 + klen;
            if (doff & 1) doff++;
            if (doff + 88 > nsz) continue;

            uint16_t rtype = rd_be16(node + doff);
            if (rtype != 1 && rtype != 2) continue; /* 1=folder, 2=file */

            hfs_item_t item;
            memset(&item, 0, sizeof(item));
            item.parent_cnid = parent_id;
            item.is_dir = (rtype == 1);
            item.cnid = rd_be32(node + doff + 8);
            uint32_t hfs_mtime = rd_be32(node + doff + 16);
            item.mtime = (hfs_mtime > 2082844800U) ? (hfs_mtime - 2082844800U) : 0;
            item.uid  = rd_be32(node + doff + 32);
            item.gid  = rd_be32(node + doff + 36);
            item.mode = rd_be16(node + doff + 42);
            if (item.mode == 0) {
                item.mode = item.is_dir ? (S_IFDIR | 0555) : (S_IFREG | 0444);
            }
            if (rtype == 2 && doff + 168 <= nsz) {
                parse_hfs_fork(node + doff + 88, &item.data_fork);
            }
            hfs_utf16be_to_utf8(node + roff + 8, nlen, item.name, sizeof(item.name));
            if (item.name[0] != '\0') {
                if (!cb(&item, ctx)) { free(node); return; }
            }
        }
        cur = flink;
    }
    free(node);
}

static bool hfs_root_name_cb(const hfs_item_t *item, void *ctx) {
    (void)ctx;
    if (item->cnid == 2 && item->name[0]) {
        snprintf(g_hfs.vol_name, sizeof(g_hfs.vol_name), "%s", item->name);
        return false;
    }
    return true;
}

static int hfs_init_from_stream(void) {
    memset(&g_hfs, 0, sizeof(g_hfs));
    uint8_t vh[512];
    if (udif_read(&g_stream, 1024, vh, 512) != 0) return -EIO;
    if (vh[0] != 'H' || (vh[1] != '+' && vh[1] != 'X')) return -EINVAL;

    g_hfs.block_size   = rd_be32(vh + 40);
    g_hfs.total_blocks = rd_be32(vh + 44);
    if (g_hfs.block_size < 512 || g_hfs.block_size > 65536) return -EINVAL;

    parse_hfs_fork(vh + 272, &g_hfs.catalog_fork);

    uint8_t hdr[256];
    if (hfs_read_fork(&g_hfs.catalog_fork, 0, hdr, sizeof(hdr)) < 48) return -EIO;
    g_hfs.cat_first_leaf = rd_be32(hdr + 24);
    g_hfs.cat_node_size  = rd_be16(hdr + 32);

    hfs_scan_catalog(1, hfs_root_name_cb, NULL);
    return 0;
}

typedef struct {
    const char *want;
    bool found;
    hfs_item_t out;
} hfs_lookup_ctx_t;

static bool hfs_lookup_cb(const hfs_item_t *item, void *ctx) {
    hfs_lookup_ctx_t *lc = (hfs_lookup_ctx_t *)ctx;
    if (strcmp(item->name, lc->want) == 0) {
        lc->out = *item;
        lc->found = true;
        return false;
    }
    return true;
}

static int hfs_resolve(const char *path, hfs_item_t *out) {
    memset(out, 0, sizeof(*out));
    out->cnid = 2;
    out->is_dir = true;
    out->mode = S_IFDIR | 0555;
    if (!path || strcmp(path, "/") == 0) return 0;

    char copy[PATH_MAX];
    snprintf(copy, sizeof(copy), "%s", path);
    char *p = copy;
    while (*p == '/') p++;

    while (*p) {
        if (!out->is_dir) return -ENOTDIR;
        char *slash = strchr(p, '/');
        if (slash) *slash = '\0';
        hfs_lookup_ctx_t lc;
        memset(&lc, 0, sizeof(lc));
        lc.want = p;
        hfs_scan_catalog(out->cnid, hfs_lookup_cb, &lc);
        if (!lc.found) return -ENOENT;
        *out = lc.out;
        if (!slash) break;
        p = slash + 1;
        while (*p == '/') p++;
    }
    return 0;
}

/* =========================================================================
 * Live APFS Reader atop udif_stream_t (Zero Temp-Dir Extraction)
 * ========================================================================= */

typedef struct {
    uint32_t block_size;
    uint64_t block_count;
    uint64_t nx_xid;
    uint64_t nx_omap_tree_pa;
    uint64_t vol_omap_tree_pa;
    uint64_t cat_root_oid;
    uint64_t vol_xid;
    char     vol_name[256];
} dmg_apfs_t;

static dmg_apfs_t g_dapfs;

static bool dmg_btree_kv(const uint8_t *blk, uint32_t bs, uint32_t idx,
                         const uint8_t **kp, uint16_t *kl,
                         const uint8_t **vp, uint16_t *vl) {
    uint16_t flags = rd_le16(blk + 32);
    uint32_t nkeys = rd_le32(blk + 36);
    if (idx >= nkeys) return false;
    uint32_t toc_base = 56U + rd_le16(blk + 40);
    uint32_t key_base = toc_base + rd_le16(blk + 42);
    uint32_t val_end  = (flags & 1U) ? (bs - 40U) : bs;
    if (key_base > val_end || val_end > bs) return false;

    if (flags & 4U) {
        uint32_t eoff = toc_base + idx * 4U;
        if (eoff + 4U > key_base) return false;
        *kp = blk + key_base + rd_le16(blk + eoff);
        *kl = 0;
        *vp = blk + (val_end - rd_le16(blk + eoff + 2));
        *vl = 0;
        return true;
    }
    uint32_t eoff = toc_base + idx * 8U;
    if (eoff + 8U > key_base) return false;
    uint16_t ko = rd_le16(blk + eoff), kln = rd_le16(blk + eoff + 2);
    uint16_t vo = rd_le16(blk + eoff + 4), vln = rd_le16(blk + eoff + 6);
    if (key_base + ko + kln > val_end || vo > val_end || (val_end - vo) + vln > bs) return false;
    *kp = blk + key_base + ko; *kl = kln;
    *vp = blk + (val_end - vo); *vl = vln;
    return true;
}

static bool dmg_apfs_omap_lookup(uint64_t tree_pa, uint64_t oid, uint64_t max_xid, uint64_t *out_pa) {
    uint32_t bs = g_dapfs.block_size;
    uint8_t *blk = (uint8_t *)malloc(bs);
    if (!blk) return false;
    uint64_t cur = tree_pa;
    bool found = false;
    for (int d = 0; d < 16; d++) {
        if (udif_read(&g_stream, cur * bs, blk, bs) != 0) break;
        uint16_t flags = rd_le16(blk + 32);
        uint32_t nkeys = rd_le32(blk + 36);
        if (nkeys == 0) break;
        if (flags & 2U) {
            uint64_t bx = 0; bool have = false;
            for (uint32_t i = 0; i < nkeys; i++) {
                const uint8_t *kp, *vp; uint16_t kl, vl;
                if (!dmg_btree_kv(blk, bs, i, &kp, &kl, &vp, &vl)) continue;
                uint64_t ko = rd_le64(kp), kx = rd_le64(kp + 8);
                if (ko == oid && (max_xid == 0 || kx <= max_xid) && (!have || kx >= bx)) {
                    bx = kx; *out_pa = rd_le64(vp + 8); have = true;
                }
            }
            found = have;
            break;
        } else {
            int ch = -1;
            for (uint32_t i = 0; i < nkeys; i++) {
                const uint8_t *kp, *vp; uint16_t kl, vl;
                if (!dmg_btree_kv(blk, bs, i, &kp, &kl, &vp, &vl)) continue;
                uint64_t ko = rd_le64(kp), kx = rd_le64(kp + 8);
                if (ko < oid || (ko == oid && (max_xid == 0 || kx <= max_xid))) ch = (int)i;
                else break;
            }
            if (ch < 0) break;
            const uint8_t *kp, *vp; uint16_t kl, vl;
            if (!dmg_btree_kv(blk, bs, (uint32_t)ch, &kp, &kl, &vp, &vl)) break;
            cur = rd_le64(vp);
        }
    }
    free(blk);
    return found;
}

static int dmg_apfs_init_from_stream(void) {
    memset(&g_dapfs, 0, sizeof(g_dapfs));
    uint8_t hdr[4096];
    if (udif_read(&g_stream, 0, hdr, sizeof(hdr)) != 0 || rd_le32(hdr + 32) != 0x4253584EU) {
        return -EINVAL;
    }
    uint32_t bs = rd_le32(hdr + 36);
    if (bs < 4096 || bs > 65536) return -EINVAL;
    g_dapfs.block_size  = bs;
    g_dapfs.nx_xid      = rd_le64(hdr + 16);
    g_dapfs.block_count = rd_le64(hdr + 40);
    uint64_t nx_omap_pa = rd_le64(hdr + 160);
    uint64_t vol_oid    = rd_le64(hdr + 184);
    if (!nx_omap_pa || !vol_oid) return -EINVAL;

    uint8_t *blk = (uint8_t *)malloc(bs);
    if (!blk) return -ENOMEM;
    if (udif_read(&g_stream, nx_omap_pa * bs, blk, bs) != 0) { free(blk); return -EIO; }
    g_dapfs.nx_omap_tree_pa = rd_le64(blk + 48);

    uint64_t apsb_pa = 0;
    if (!dmg_apfs_omap_lookup(g_dapfs.nx_omap_tree_pa, vol_oid, g_dapfs.nx_xid, &apsb_pa)) {
        free(blk); return -EIO;
    }
    if (udif_read(&g_stream, apsb_pa * bs, blk, bs) != 0 || rd_le32(blk + 32) != 0x42535041U) {
        free(blk); return -EIO;
    }
    g_dapfs.vol_xid      = rd_le64(blk + 16);
    uint64_t vomap_pa    = rd_le64(blk + 128);
    g_dapfs.cat_root_oid = rd_le64(blk + 136);
    if (bs >= 960) {
        memcpy(g_dapfs.vol_name, blk + 704, 255);
        g_dapfs.vol_name[255] = '\0';
    }
    if (udif_read(&g_stream, vomap_pa * bs, blk, bs) != 0) { free(blk); return -EIO; }
    g_dapfs.vol_omap_tree_pa = rd_le64(blk + 48);
    free(blk);
    return 0;
}

typedef bool (*dmg_cat_cb)(uint64_t oid, uint8_t type,
                           const uint8_t *kp, uint16_t kl,
                           const uint8_t *vp, uint16_t vl, void *ctx);

static void dmg_apfs_cat_walk(uint64_t node_oid, uint64_t target_oid,
                              uint8_t filter_type, dmg_cat_cb cb, void *ctx, int depth) {
    if (depth > 16) return;
    uint64_t pa = 0;
    if (!dmg_apfs_omap_lookup(g_dapfs.vol_omap_tree_pa, node_oid, g_dapfs.vol_xid, &pa)) pa = node_oid;
    uint32_t bs = g_dapfs.block_size;
    uint8_t *blk = (uint8_t *)malloc(bs);
    if (!blk) return;
    if (udif_read(&g_stream, pa * bs, blk, bs) != 0) { free(blk); return; }
    uint16_t flags = rd_le16(blk + 32);
    uint32_t nkeys = rd_le32(blk + 36);
    if (flags & 2U) {
        for (uint32_t i = 0; i < nkeys; i++) {
            const uint8_t *kp, *vp; uint16_t kl, vl;
            if (!dmg_btree_kv(blk, bs, i, &kp, &kl, &vp, &vl) || kl < 8) continue;
            uint64_t idt = rd_le64(kp);
            uint64_t oid = idt & 0x0FFFFFFFFFFFFFFFULL;
            uint8_t tp = (uint8_t)(idt >> 60);
            if (oid < target_oid) continue;
            if (oid > target_oid) break;
            if (filter_type && tp != filter_type) continue;
            if (!cb(oid, tp, kp, kl, vp, vl, ctx)) break;
        }
    } else {
        for (uint32_t i = 0; i < nkeys; i++) {
            const uint8_t *kp, *vp; uint16_t kl, vl;
            if (!dmg_btree_kv(blk, bs, i, &kp, &kl, &vp, &vl) || kl < 8 || vl < 8) continue;
            if ((rd_le64(kp) & 0x0FFFFFFFFFFFFFFFULL) > target_oid) break;
            bool visit = true;
            if (i + 1 < nkeys) {
                const uint8_t *nkp, *nvp; uint16_t nkl, nvl;
                if (dmg_btree_kv(blk, bs, i + 1, &nkp, &nkl, &nvp, &nvl) && nkl >= 8 &&
                    (rd_le64(nkp) & 0x0FFFFFFFFFFFFFFFULL) < target_oid) visit = false;
            }
            if (visit) dmg_apfs_cat_walk(rd_le64(vp), target_oid, filter_type, cb, ctx, depth + 1);
        }
    }
    free(blk);
}

typedef struct {
    uint64_t ino, priv_id, size;
    uint16_t mode;
    uint32_t uid, gid;
    uint64_t mtime_ns;
    bool found;
} dapfs_ino_t;

static bool dapfs_ino_cb(uint64_t oid, uint8_t tp, const uint8_t *kp, uint16_t kl,
                         const uint8_t *vp, uint16_t vl, void *ctx) {
    (void)tp; (void)kp; (void)kl;
    if (vl < 92) return true;
    dapfs_ino_t *o = (dapfs_ino_t *)ctx;
    o->found = true; o->ino = oid;
    o->priv_id = rd_le64(vp + 8);
    o->mtime_ns = rd_le64(vp + 24);
    o->uid = rd_le32(vp + 72); o->gid = rd_le32(vp + 76);
    o->mode = rd_le16(vp + 80);
    o->size = rd_le64(vp + 84);
    if (vl >= 96) {
        uint16_t nx = rd_le16(vp + 92);
        size_t hp = 96, dp = (96 + (size_t)nx * 4 + 7) & ~(size_t)7;
        for (uint16_t i = 0; i < nx && hp + 4 <= vl; i++) {
            uint8_t xt = vp[hp]; uint16_t xs = rd_le16(vp + hp + 2);
            hp += 4;
            if (dp + xs > vl) break;
            if (xt == 8 && xs >= 8) o->size = rd_le64(vp + dp);
            dp += (xs + 7U) & ~7U;
        }
    }
    return false;
}

static bool dapfs_drec_name(const uint8_t *kp, uint16_t kl, char *out, size_t sz) {
    if (kl >= 12) {
        uint32_t nl = rd_le32(kp + 8) & 0x3FFU;
        if (nl > 0 && 12U + nl == kl) {
            size_t c = (nl < sz - 1) ? nl : sz - 1;
            memcpy(out, kp + 12, c); out[c] = '\0';
            if (c > 0 && out[c - 1] == '\0') out[c - 1] = '\0';
            return out[0] != '\0';
        }
    }
    if (kl >= 10) {
        uint16_t nl = rd_le16(kp + 8);
        if (nl > 0 && 10U + nl == kl) {
            size_t c = (nl < sz - 1) ? nl : sz - 1;
            memcpy(out, kp + 10, c); out[c] = '\0';
            if (c > 0 && out[c - 1] == '\0') out[c - 1] = '\0';
            return out[0] != '\0';
        }
    }
    return false;
}

typedef struct { const char *want; bool found; uint64_t child; } dapfs_lk_t;
static bool dapfs_lk_cb(uint64_t oid, uint8_t tp, const uint8_t *kp, uint16_t kl,
                        const uint8_t *vp, uint16_t vl, void *ctx) {
    (void)oid; (void)tp;
    if (vl < 18) return true;
    dapfs_lk_t *l = (dapfs_lk_t *)ctx;
    char nm[256];
    if (dapfs_drec_name(kp, kl, nm, sizeof(nm)) && strcmp(nm, l->want) == 0) {
        l->child = rd_le64(vp); l->found = true; return false;
    }
    return true;
}

static int dapfs_resolve(const char *path, dapfs_ino_t *out) {
    memset(out, 0, sizeof(*out));
    dmg_apfs_cat_walk(g_dapfs.cat_root_oid, 2, 3, dapfs_ino_cb, out, 0);
    if (!out->found) return -EIO;
    if (!path || strcmp(path, "/") == 0) return 0;
    char copy[PATH_MAX];
    snprintf(copy, sizeof(copy), "%s", path);
    char *p = copy;
    while (*p == '/') p++;
    while (*p) {
        if (!S_ISDIR(out->mode)) return -ENOTDIR;
        char *sl = strchr(p, '/'); if (sl) *sl = '\0';
        dapfs_lk_t lk = { p, false, 0 };
        dmg_apfs_cat_walk(g_dapfs.cat_root_oid, out->ino, 9, dapfs_lk_cb, &lk, 0);
        if (!lk.found) return -ENOENT;
        memset(out, 0, sizeof(*out));
        dmg_apfs_cat_walk(g_dapfs.cat_root_oid, lk.child, 3, dapfs_ino_cb, out, 0);
        if (!out->found) return -ENOENT;
        if (!sl) break;
        p = sl + 1; while (*p == '/') p++;
    }
    return 0;
}

typedef struct { uint8_t *buf; size_t size; uint64_t off; int rc; } dapfs_rd_t;
static bool dapfs_ext_cb(uint64_t oid, uint8_t tp, const uint8_t *kp, uint16_t kl,
                         const uint8_t *vp, uint16_t vl, void *ctx) {
    (void)oid; (void)tp;
    if (kl < 16 || vl < 24) return true;
    dapfs_rd_t *r = (dapfs_rd_t *)ctx;
    uint64_t es = rd_le64(kp + 8);
    uint64_t el = rd_le64(vp + 0) & 0x00FFFFFFFFFFFFFFULL;
    uint64_t pb = rd_le64(vp + 8);
    uint64_t ee = es + el, rs = r->off, re = r->off + r->size;
    if (ee <= rs || es >= re) return true;
    uint64_t os = (es > rs) ? es : rs;
    uint64_t oe = (ee < re) ? ee : re;
    if (pb != 0) {
        int rc = udif_read(&g_stream, pb * g_dapfs.block_size + (os - es),
                           r->buf + (os - rs), (size_t)(oe - os));
        if (rc != 0) { r->rc = rc; return false; }
    }
    return true;
}

/* =========================================================================
 * Unified FUSE Callbacks (dispatches HFS+ or APFS live over udif_stream_t)
 * ========================================================================= */

static int dmg_getattr(const char *path, struct stat *st) {
    memset(st, 0, sizeof(*st));
    pthread_mutex_lock(&g_stream.lock);
    int rc = -ENOENT;
    if (g_fs_type == DMG_FS_HFSPLUS) {
        hfs_item_t it;
        rc = hfs_resolve(path, &it);
        if (rc == 0) {
            st->st_ino = it.cnid;
            st->st_mode = it.mode;
            st->st_nlink = it.is_dir ? 2 : 1;
            st->st_uid = it.uid;
            st->st_gid = it.gid;
            st->st_size = it.is_dir ? (off_t)g_hfs.block_size : (off_t)it.data_fork.logical_size;
            st->st_blksize = (blksize_t)g_hfs.block_size;
            st->st_blocks = (blkcnt_t)((st->st_size + 511) / 512);
            st->st_mtime = st->st_atime = st->st_ctime = (time_t)it.mtime;
        }
    } else if (g_fs_type == DMG_FS_APFS) {
        dapfs_ino_t ino;
        rc = dapfs_resolve(path, &ino);
        if (rc == 0) {
            st->st_ino = (ino_t)ino.ino;
            st->st_mode = ino.mode ? ino.mode : (S_IFREG | 0444);
            st->st_nlink = S_ISDIR(st->st_mode) ? 2 : 1;
            st->st_uid = ino.uid;
            st->st_gid = ino.gid;
            st->st_size = (off_t)ino.size;
            st->st_blksize = (blksize_t)g_dapfs.block_size;
            st->st_blocks = (blkcnt_t)((st->st_size + 511) / 512);
            st->st_mtime = st->st_atime = st->st_ctime = (time_t)(ino.mtime_ns / 1000000000ULL);
        }
    }
    pthread_mutex_unlock(&g_stream.lock);
    return rc;
}

typedef struct { void *buf; fuse_fill_dir_t filler; } dmg_rd_dir_t;

static bool dmg_hfs_dir_cb(const hfs_item_t *it, void *ctx) {
    dmg_rd_dir_t *d = (dmg_rd_dir_t *)ctx;
    struct stat st;
    memset(&st, 0, sizeof(st));
    st.st_ino = it->cnid;
    st.st_mode = it->mode;
    st.st_size = it->is_dir ? (off_t)g_hfs.block_size : (off_t)it->data_fork.logical_size;
    d->filler(d->buf, it->name, &st, 0);
    return true;
}

static bool dmg_apfs_dir_cb(uint64_t oid, uint8_t tp, const uint8_t *kp, uint16_t kl,
                            const uint8_t *vp, uint16_t vl, void *ctx) {
    (void)oid; (void)tp;
    if (vl < 18) return true;
    dmg_rd_dir_t *d = (dmg_rd_dir_t *)ctx;
    char nm[256];
    if (dapfs_drec_name(kp, kl, nm, sizeof(nm))) {
        d->filler(d->buf, nm, NULL, 0);
    }
    return true;
}

static int dmg_readdir(const char *path, void *buf, fuse_fill_dir_t filler,
                       off_t offset, struct fuse_file_info *fi) {
    (void)offset; (void)fi;
    pthread_mutex_lock(&g_stream.lock);
    int rc = -ENOENT;
    if (g_fs_type == DMG_FS_HFSPLUS) {
        hfs_item_t it;
        rc = hfs_resolve(path, &it);
        if (rc == 0 && !it.is_dir) rc = -ENOTDIR;
        if (rc == 0) {
            filler(buf, ".", NULL, 0);
            filler(buf, "..", NULL, 0);
            dmg_rd_dir_t d = { buf, filler };
            hfs_scan_catalog(it.cnid, dmg_hfs_dir_cb, &d);
        }
    } else if (g_fs_type == DMG_FS_APFS) {
        dapfs_ino_t ino;
        rc = dapfs_resolve(path, &ino);
        if (rc == 0 && !S_ISDIR(ino.mode)) rc = -ENOTDIR;
        if (rc == 0) {
            filler(buf, ".", NULL, 0);
            filler(buf, "..", NULL, 0);
            dmg_rd_dir_t d = { buf, filler };
            dmg_apfs_cat_walk(g_dapfs.cat_root_oid, ino.ino, 9, dmg_apfs_dir_cb, &d, 0);
        }
    }
    pthread_mutex_unlock(&g_stream.lock);
    return rc;
}

static int dmg_readlink(const char *path, char *buf, size_t size) {
    if (size == 0) return -EINVAL;
    pthread_mutex_lock(&g_stream.lock);
    int rc = -EINVAL;
    if (g_fs_type == DMG_FS_HFSPLUS) {
        hfs_item_t it;
        rc = hfs_resolve(path, &it);
        if (rc == 0 && !S_ISLNK(it.mode)) rc = -EINVAL;
        if (rc == 0) {
            size_t to_rd = (it.data_fork.logical_size < size - 1) ? (size_t)it.data_fork.logical_size : size - 1;
            int n = hfs_read_fork(&it.data_fork, 0, (uint8_t *)buf, to_rd);
            if (n < 0) rc = n;
            else { buf[n] = '\0'; rc = 0; }
        }
    }
    pthread_mutex_unlock(&g_stream.lock);
    return rc;
}

static int dmg_open(const char *path, struct fuse_file_info *fi) {
    if (fi->flags & (O_WRONLY | O_RDWR | O_CREAT | O_TRUNC)) return -EROFS;
    struct stat st;
    int rc = dmg_getattr(path, &st);
    if (rc == 0 && S_ISDIR(st.st_mode)) return -EISDIR;
    return rc;
}

static int dmg_read(const char *path, char *buf, size_t size, off_t offset,
                    struct fuse_file_info *fi) {
    (void)fi;
    if (offset < 0) return -EINVAL;
    pthread_mutex_lock(&g_stream.lock);
    int ret = -ENOENT;
    if (g_fs_type == DMG_FS_HFSPLUS) {
        hfs_item_t it;
        int rc = hfs_resolve(path, &it);
        if (rc != 0) ret = rc;
        else if (it.is_dir) ret = -EISDIR;
        else ret = hfs_read_fork(&it.data_fork, (uint64_t)offset, (uint8_t *)buf, size);
    } else if (g_fs_type == DMG_FS_APFS) {
        dapfs_ino_t ino;
        int rc = dapfs_resolve(path, &ino);
        if (rc != 0) ret = rc;
        else if (S_ISDIR(ino.mode)) ret = -EISDIR;
        else if ((uint64_t)offset >= ino.size) ret = 0;
        else {
            size_t want = size;
            if ((uint64_t)offset + want > ino.size) want = (size_t)(ino.size - (uint64_t)offset);
            memset(buf, 0, want);
            dapfs_rd_t r = { (uint8_t *)buf, want, (uint64_t)offset, 0 };
            dmg_apfs_cat_walk(g_dapfs.cat_root_oid, ino.priv_id, 8, dapfs_ext_cb, &r, 0);
            ret = (r.rc == 0) ? (int)want : r.rc;
        }
    }
    pthread_mutex_unlock(&g_stream.lock);
    return ret;
}

static int dmg_statfs(const char *path, struct statvfs *stv) {
    (void)path;
    memset(stv, 0, sizeof(*stv));
    stv->f_bsize = (g_fs_type == DMG_FS_APFS) ? g_dapfs.block_size : g_hfs.block_size;
    stv->f_frsize = stv->f_bsize;
    stv->f_blocks = (g_fs_type == DMG_FS_APFS) ? g_dapfs.block_count : g_hfs.total_blocks;
    stv->f_namemax = 255;
    return 0;
}

static void dmg_destroy(void *userdata) {
    (void)userdata;
    udif_close(&g_stream);
}

static struct fuse_operations g_dmg_ops = {
    .getattr  = dmg_getattr,
    .readdir  = dmg_readdir,
    .readlink = dmg_readlink,
    .open     = dmg_open,
    .read     = dmg_read,
    .statfs   = dmg_statfs,
    .destroy  = dmg_destroy,
};

/* =========================================================================
 * Public Entry Points
 * ========================================================================= */

int dmg_probe_image(const char *path, dmg_probe_info_t *out_info) {
    if (!path || !out_info) return -1;
    memset(out_info, 0, sizeof(*out_info));

    dmg_fs_type_t fst = DMG_FS_UNKNOWN;
    if (udif_open(path, &g_stream, &fst) != 0) return -1;
    g_fs_type = fst;
    out_info->is_udif = g_stream.is_udif;
    out_info->fs_type = fst;
    snprintf(out_info->compression, sizeof(out_info->compression), "%s", g_stream.comp_kind);

    if (fst == DMG_FS_HFSPLUS) {
        if (hfs_init_from_stream() == 0 && g_hfs.vol_name[0]) {
            snprintf(out_info->volume_name, sizeof(out_info->volume_name), "%s", g_hfs.vol_name);
        }
    } else if (fst == DMG_FS_APFS) {
        if (dmg_apfs_init_from_stream() == 0 && g_dapfs.vol_name[0]) {
            snprintf(out_info->volume_name, sizeof(out_info->volume_name), "%s", g_dapfs.vol_name);
        }
    }
    udif_close(&g_stream);
    g_fs_type = DMG_FS_UNKNOWN;
    return 0;
}

int dmg_fuse_serve(const char *path, const char *mountpoint, bool foreground) {
    dmg_fs_type_t fst = DMG_FS_UNKNOWN;
    if (udif_open(path, &g_stream, &fst) != 0) {
        fprintf(stderr, "DiskImageMounter: unable to open UDIF/raw image %s\n", path);
        return 1;
    }
    g_fs_type = fst;
    int rc = (fst == DMG_FS_HFSPLUS) ? hfs_init_from_stream() : dmg_apfs_init_from_stream();
    if (rc != 0) {
        fprintf(stderr, "DiskImageMounter: failed to initialize filesystem on %s (rc=%d)\n", path, rc);
        udif_close(&g_stream);
        return 1;
    }

    char fsname_buf[PATH_MAX + 32];
    snprintf(fsname_buf, sizeof(fsname_buf), "fsname=%s", path);

    char *fuse_argv[12];
    int fuse_argc = 0;
    fuse_argv[fuse_argc++] = (char *)"DiskImageMounter";
    if (foreground) fuse_argv[fuse_argc++] = (char *)"-f";
    fuse_argv[fuse_argc++] = (char *)"-s";
    fuse_argv[fuse_argc++] = (char *)"-o";
    fuse_argv[fuse_argc++] = (char *)"ro";
    fuse_argv[fuse_argc++] = (char *)"-o";
    fuse_argv[fuse_argc++] = fsname_buf;
    fuse_argv[fuse_argc++] = (char *)mountpoint;
    fuse_argv[fuse_argc] = NULL;

    return fuse_main(fuse_argc, fuse_argv, &g_dmg_ops, NULL);
}
