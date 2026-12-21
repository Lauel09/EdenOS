/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * mount_exfat - Clean-room read/write exFAT FUSE filesystem driver for EdenOS.
 * Built atop Libraries/libfuse (libfuse.dylib / EdenFUSE.kext).
 * Supports:
 *   - 64-bit file offsets & sizes (> 4 GiB) with exFAT ValidDataLength semantics
 *   - Full UTF-16LE <-> UTF-8 filenames (BMP + surrogate pairs)
 *   - Create, read, write, truncate, mkdir, rmdir, unlink, rename, utimens
 *   - FAT chain + Allocation Bitmap management & entry-set checksums
 *   - Volume label (0x83) and AppleDouble (._*) extended attribute sidecars
 */

#define _DARWIN_C_SOURCE
#define FUSE_USE_VERSION 26

#include <fuse/fuse.h>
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
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#ifndef ENOATTR
#define ENOATTR ENODATA
#endif

/* =========================================================================
 * Little-Endian / Big-Endian Helpers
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
static inline void wr_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
}
static inline void wr_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}
static inline void wr_le64(uint8_t *p, uint64_t v) {
    wr_le32(p, (uint32_t)(v & 0xFFFFFFFFULL));
    wr_le32(p + 4, (uint32_t)(v >> 32));
}

static inline uint16_t rd_be16(const uint8_t *p) {
    return ((uint16_t)p[0] << 8) | (uint16_t)p[1];
}
static inline uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static inline void wr_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFF);
}
static inline void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)((v >> 16) & 0xFF);
    p[2] = (uint8_t)((v >> 8) & 0xFF);
    p[3] = (uint8_t)(v & 0xFF);
}

/* =========================================================================
 * UTF-8 <-> UTF-16LE Conversion & exFAT Checksums/Hashes
 * ========================================================================= */

static size_t utf16le_to_utf8(const uint8_t *src, size_t nchars, char *dst, size_t dst_sz) {
    size_t out = 0;
    for (size_t i = 0; i < nchars; i++) {
        uint32_t cp = rd_le16(src + i * 2);
        if (cp == 0) break;
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < nchars) {
            uint32_t lo = rd_le16(src + (i + 1) * 2);
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                i++;
            }
        }
        if (cp < 0x80) {
            if (out + 1 >= dst_sz) break;
            dst[out++] = (char)cp;
        } else if (cp < 0x800) {
            if (out + 2 >= dst_sz) break;
            dst[out++] = (char)(0xC0 | (cp >> 6));
            dst[out++] = (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            if (out + 3 >= dst_sz) break;
            dst[out++] = (char)(0xE0 | (cp >> 12));
            dst[out++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            dst[out++] = (char)(0x80 | (cp & 0x3F));
        } else {
            if (out + 4 >= dst_sz) break;
            dst[out++] = (char)(0xF0 | (cp >> 18));
            dst[out++] = (char)(0x80 | ((cp >> 12) & 0x3F));
            dst[out++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            dst[out++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    if (dst_sz > 0) dst[out] = '\0';
    return out;
}

static size_t utf8_to_utf16(const char *src, uint16_t *dst, size_t max_units) {
    size_t out = 0;
    const uint8_t *p = (const uint8_t *)src;
    while (*p && out < max_units) {
        uint32_t cp = 0;
        if (*p < 0x80) {
            cp = *p++;
        } else if ((*p & 0xE0) == 0xC0 && p[1]) {
            cp = ((uint32_t)(p[0] & 0x1F) << 6) | (p[1] & 0x3F);
            p += 2;
        } else if ((*p & 0xF0) == 0xE0 && p[1] && p[2]) {
            cp = ((uint32_t)(p[0] & 0x0F) << 12) |
                 ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
            p += 3;
        } else if ((*p & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) {
            cp = ((uint32_t)(p[0] & 0x07) << 18) |
                 ((uint32_t)(p[1] & 0x3F) << 12) |
                 ((uint32_t)(p[2] & 0x3F) << 6) | (p[3] & 0x3F);
            p += 4;
        } else {
            cp = '?';
            p++;
        }
        if (cp <= 0xFFFF) {
            dst[out++] = (uint16_t)cp;
        } else if (out + 2 <= max_units) {
            cp -= 0x10000;
            dst[out++] = (uint16_t)(0xD800 | (cp >> 10));
            dst[out++] = (uint16_t)(0xDC00 | (cp & 0x3FF));
        } else {
            break;
        }
    }
    return out;
}

static uint16_t exfat_upcase_unit(uint16_t u) {
    if (u >= 'a' && u <= 'z') return (uint16_t)(u - 32);
    return u;
}

static uint16_t exfat_name_hash(const uint16_t *units, size_t n) {
    uint16_t hash = 0;
    for (size_t i = 0; i < n; i++) {
        uint16_t u = exfat_upcase_unit(units[i]);
        uint8_t b0 = (uint8_t)(u & 0xFF);
        uint8_t b1 = (uint8_t)(u >> 8);
        hash = (uint16_t)(((hash & 1) ? 0x8000 : 0) + (hash >> 1) + b0);
        hash = (uint16_t)(((hash & 1) ? 0x8000 : 0) + (hash >> 1) + b1);
    }
    return hash;
}

static uint16_t exfat_entry_set_checksum(const uint8_t *entries, size_t count) {
    uint16_t sum = 0;
    size_t total_bytes = count * 32;
    for (size_t i = 0; i < total_bytes; i++) {
        if (i == 2 || i == 3) continue;
        sum = (uint16_t)(((sum & 1) ? 0x8000 : 0) + (sum >> 1) + entries[i]);
    }
    return sum;
}

static bool exfat_names_equal(const char *a, const char *b) {
    uint16_t ua[260], ub[260];
    size_t na = utf8_to_utf16(a, ua, 255);
    size_t nb = utf8_to_utf16(b, ub, 255);
    if (na != nb) return false;
    for (size_t i = 0; i < na; i++) {
        if (exfat_upcase_unit(ua[i]) != exfat_upcase_unit(ub[i])) return false;
    }
    return true;
}

/* DOS timestamp conversion */
static time_t dos_to_unix_time(uint32_t dt) {
    if (dt == 0) return 0;
    struct tm tm;
    memset(&tm, 0, sizeof(tm));
    tm.tm_sec  = (int)((dt & 0x1F) * 2);
    tm.tm_min  = (int)((dt >> 5) & 0x3F);
    tm.tm_hour = (int)((dt >> 11) & 0x1F);
    tm.tm_mday = (int)((dt >> 16) & 0x1F);
    tm.tm_mon  = (int)(((dt >> 21) & 0x0F) - 1);
    tm.tm_year = (int)(((dt >> 25) & 0x7F) + 80);
    tm.tm_isdst = -1;
    time_t t = mktime(&tm);
    return (t < 0) ? 0 : t;
}

static uint32_t unix_to_dos_time(time_t t) {
    struct tm tm;
    if (!gmtime_r(&t, &tm)) return 0;
    int yr = tm.tm_year - 80;
    if (yr < 0) yr = 0;
    if (yr > 127) yr = 127;
    return ((uint32_t)yr << 25) |
           ((uint32_t)(tm.tm_mon + 1) << 21) |
           ((uint32_t)tm.tm_mday << 16) |
           ((uint32_t)tm.tm_hour << 11) |
           ((uint32_t)tm.tm_min << 5) |
           ((uint32_t)(tm.tm_sec / 2));
}

/* =========================================================================
 * exFAT Volume State
 * ========================================================================= */

#define EXFAT_EOC         0xFFFFFFFFU
#define EXFAT_BAD_CLUSTER 0xFFFFFFF7U
#define EXFAT_ATTR_DIR    0x0010U
#define EXFAT_ATTR_ARCH   0x0020U
#define EXFAT_FLAG_ALLOC  0x01U
#define EXFAT_FLAG_NOFAT  0x03U

typedef struct {
    int fd;
    bool read_only;
    uint64_t part_offset;
    uint64_t volume_length;
    uint32_t fat_offset;
    uint32_t fat_length;
    uint32_t cluster_heap_offset;
    uint32_t cluster_count;
    uint32_t root_cluster;
    uint32_t serial;
    uint32_t bps;
    uint32_t spc;
    uint32_t bpc;
    uint8_t  num_fats;
    char     volume_label[64];

    /* Allocation bitmap */
    uint32_t bitmap_cluster;
    uint64_t bitmap_len;
    uint8_t *bitmap;
    uint32_t free_clusters;

    pthread_mutex_t lock;
} exfat_vol_t;

static exfat_vol_t g_vol;

/* Descriptor of a resolved directory entry */
typedef struct {
    bool     is_root;
    uint32_t parent_cluster;
    bool     parent_nofat;
    uint64_t parent_size;

    uint32_t entry_index;    /* index of 0x85 primary entry inside parent dir */
    uint8_t  secondary_count;
    uint16_t attr;
    uint8_t  stream_flags;
    uint32_t first_cluster;
    uint64_t valid_data_len;
    uint64_t data_len;
    time_t   ctime;
    time_t   mtime;
    time_t   atime;
    char     name[260];
} exfat_node_t;

/* Low-level I/O */
static int dev_pread_all(uint64_t off, void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = pread(g_vol.fd, p + done, len - done, (off_t)(off + done));
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return -EIO;
        }
        done += (size_t)n;
    }
    return 0;
}

static int dev_pwrite_all(uint64_t off, const void *buf, size_t len) {
    if (g_vol.read_only) return -EROFS;
    const uint8_t *p = (const uint8_t *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = pwrite(g_vol.fd, p + done, len - done, (off_t)(off + done));
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return -EIO;
        }
        done += (size_t)n;
    }
    return 0;
}

static inline uint64_t cluster_offset(uint32_t c) {
    return g_vol.part_offset +
           (uint64_t)g_vol.cluster_heap_offset * g_vol.bps +
           (uint64_t)(c - 2) * g_vol.bpc;
}

static inline bool cluster_valid(uint32_t c) {
    return c >= 2 && c < g_vol.cluster_count + 2;
}

/* FAT read/write */
static uint32_t fat_get(uint32_t c) {
    if (!cluster_valid(c)) return EXFAT_EOC;
    uint64_t off = g_vol.part_offset + (uint64_t)g_vol.fat_offset * g_vol.bps + (uint64_t)c * 4;
    uint8_t buf[4];
    if (dev_pread_all(off, buf, 4) != 0) return EXFAT_EOC;
    return rd_le32(buf);
}

static int fat_set(uint32_t c, uint32_t val) {
    if (!cluster_valid(c)) return -EINVAL;
    uint8_t buf[4];
    wr_le32(buf, val);
    for (uint8_t f = 0; f < g_vol.num_fats; f++) {
        uint64_t off = g_vol.part_offset +
                       (uint64_t)(g_vol.fat_offset + f * g_vol.fat_length) * g_vol.bps +
                       (uint64_t)c * 4;
        int rc = dev_pwrite_all(off, buf, 4);
        if (rc != 0) return rc;
    }
    return 0;
}

static uint32_t next_cluster(uint32_t c, bool nofat) {
    if (!cluster_valid(c)) return EXFAT_EOC;
    if (nofat) {
        return (c + 1 < g_vol.cluster_count + 2) ? (c + 1) : EXFAT_EOC;
    }
    uint32_t nx = fat_get(c);
    if (!cluster_valid(nx)) return EXFAT_EOC;
    return nx;
}

/* Bitmap helpers */
static int bitmap_sync_byte(uint32_t c) {
    if (!g_vol.bitmap || !cluster_valid(g_vol.bitmap_cluster)) return 0;
    uint32_t bit = c - 2;
    uint64_t byte_off = bit / 8;
    if (byte_off >= g_vol.bitmap_len) return 0;
    uint64_t disk_off = cluster_offset(g_vol.bitmap_cluster) + byte_off;
    return dev_pwrite_all(disk_off, &g_vol.bitmap[byte_off], 1);
}

static uint32_t alloc_cluster(bool zero_fill) {
    if (g_vol.read_only || !g_vol.bitmap) return 0;
    for (uint32_t i = 0; i < g_vol.cluster_count; i++) {
        uint32_t byte_idx = i / 8;
        uint8_t mask = (uint8_t)(1U << (i % 8));
        if (byte_idx >= g_vol.bitmap_len) break;
        if ((g_vol.bitmap[byte_idx] & mask) == 0) {
            uint32_t c = i + 2;
            g_vol.bitmap[byte_idx] |= mask;
            if (g_vol.free_clusters > 0) g_vol.free_clusters--;
            if (bitmap_sync_byte(c) != 0) return 0;
            if (fat_set(c, EXFAT_EOC) != 0) return 0;
            if (zero_fill) {
                uint8_t *z = (uint8_t *)calloc(1, g_vol.bpc);
                if (z) {
                    (void)dev_pwrite_all(cluster_offset(c), z, g_vol.bpc);
                    free(z);
                }
            }
            return c;
        }
    }
    return 0;
}

static void free_cluster(uint32_t c) {
    if (g_vol.read_only || !g_vol.bitmap || !cluster_valid(c)) return;
    uint32_t i = c - 2;
    uint32_t byte_idx = i / 8;
    uint8_t mask = (uint8_t)(1U << (i % 8));
    if (byte_idx < g_vol.bitmap_len && (g_vol.bitmap[byte_idx] & mask)) {
        g_vol.bitmap[byte_idx] &= (uint8_t)~mask;
        g_vol.free_clusters++;
        (void)bitmap_sync_byte(c);
    }
    (void)fat_set(c, 0);
}

static void free_chain(uint32_t first, uint64_t size, bool nofat) {
    if (!cluster_valid(first)) return;
    if (nofat) {
        uint64_t nclust = (size + g_vol.bpc - 1) / g_vol.bpc;
        for (uint64_t i = 0; i < nclust; i++) {
            free_cluster(first + (uint32_t)i);
        }
        return;
    }
    uint32_t c = first;
    uint32_t guard = 0;
    while (cluster_valid(c) && guard++ < g_vol.cluster_count) {
        uint32_t nx = fat_get(c);
        free_cluster(c);
        if (!cluster_valid(nx)) break;
        c = nx;
    }
}

/* Convert a NoFatChain file to an explicit FAT chain before extending/truncating */
static int materialize_fat_chain(uint32_t first, uint64_t alloc_bytes) {
    if (!cluster_valid(first)) return 0;
    uint64_t nclust = (alloc_bytes + g_vol.bpc - 1) / g_vol.bpc;
    if (nclust == 0) nclust = 1;
    for (uint64_t i = 0; i < nclust; i++) {
        uint32_t c = first + (uint32_t)i;
        uint32_t val = (i + 1 < nclust) ? (c + 1) : EXFAT_EOC;
        int rc = fat_set(c, val);
        if (rc != 0) return rc;
    }
    return 0;
}

/* Resolve nth cluster in a chain; returns 0 if beyond chain */
static uint32_t chain_nth_cluster(uint32_t first, bool nofat, uint64_t idx, uint64_t max_bytes) {
    if (!cluster_valid(first)) return 0;
    if (nofat) {
        uint64_t max_c = (max_bytes + g_vol.bpc - 1) / g_vol.bpc;
        if (max_bytes > 0 && idx >= max_c) return 0;
        uint32_t c = first + (uint32_t)idx;
        return cluster_valid(c) ? c : 0;
    }
    uint32_t c = first;
    for (uint64_t i = 0; i < idx; i++) {
        c = next_cluster(c, false);
        if (!cluster_valid(c)) return 0;
    }
    return c;
}

/* =========================================================================
 * Directory Reading & Writing
 * ========================================================================= */

static int dir_read_slot(uint32_t dir_cluster, bool dir_nofat, uint64_t dir_size,
                         uint32_t slot_idx, uint8_t out[32]) {
    uint64_t byte_off = (uint64_t)slot_idx * 32;
    if (dir_size > 0 && byte_off + 32 > dir_size) return -ENOENT;
    uint64_t cidx = byte_off / g_vol.bpc;
    uint32_t coff = (uint32_t)(byte_off % g_vol.bpc);
    uint32_t c = chain_nth_cluster(dir_cluster, dir_nofat, cidx, dir_size);
    if (!cluster_valid(c)) return -ENOENT;
    return dev_pread_all(cluster_offset(c) + coff, out, 32);
}

static int dir_write_slot(uint32_t dir_cluster, bool dir_nofat, uint64_t dir_size,
                          uint32_t slot_idx, const uint8_t in[32]) {
    uint64_t byte_off = (uint64_t)slot_idx * 32;
    uint64_t cidx = byte_off / g_vol.bpc;
    uint32_t coff = (uint32_t)(byte_off % g_vol.bpc);
    uint32_t c = chain_nth_cluster(dir_cluster, dir_nofat, cidx, dir_size);
    if (!cluster_valid(c)) return -ENOSPC;
    return dev_pwrite_all(cluster_offset(c) + coff, in, 32);
}

static uint32_t dir_total_slots(uint32_t dir_cluster, bool dir_nofat, uint64_t dir_size) {
    if (dir_size > 0) return (uint32_t)(dir_size / 32);
    uint32_t count = 0;
    uint32_t c = dir_cluster;
    uint32_t guard = 0;
    while (cluster_valid(c) && guard++ < g_vol.cluster_count) {
        count++;
        if (dir_nofat) break;
        c = next_cluster(c, false);
    }
    return (uint32_t)(((uint64_t)count * g_vol.bpc) / 32);
}

/* Extend a directory chain by one cluster */
static int dir_extend(uint32_t dir_cluster, bool *dir_nofat, uint64_t *dir_size) {
    if (*dir_nofat && *dir_size > 0) {
        int rc = materialize_fat_chain(dir_cluster, *dir_size);
        if (rc != 0) return rc;
        *dir_nofat = false;
    }
    uint32_t c = dir_cluster;
    uint32_t guard = 0;
    while (guard++ < g_vol.cluster_count) {
        uint32_t nx = fat_get(c);
        if (!cluster_valid(nx)) break;
        c = nx;
    }
    uint32_t nc = alloc_cluster(true);
    if (!nc) return -ENOSPC;
    int rc = fat_set(c, nc);
    if (rc != 0) { free_cluster(nc); return rc; }
    if (*dir_size > 0) *dir_size += g_vol.bpc;
    return 0;
}

typedef bool (*dir_iter_cb)(const exfat_node_t *node, void *ctx);

static void dir_iterate(uint32_t dir_cluster, bool dir_nofat, uint64_t dir_size,
                        dir_iter_cb cb, void *ctx) {
    uint32_t total = dir_total_slots(dir_cluster, dir_nofat, dir_size);
    uint8_t slot[32];
    for (uint32_t i = 0; i < total; ) {
        if (dir_read_slot(dir_cluster, dir_nofat, dir_size, i, slot) != 0) break;
        uint8_t etype = slot[0];
        if (etype == 0x00) break; /* end of directory */
        if (etype == 0x85) {
            uint8_t sec = slot[1];
            if (sec >= 2 && i + sec < total) {
                uint8_t stream[32];
                if (dir_read_slot(dir_cluster, dir_nofat, dir_size, i + 1, stream) == 0 &&
                    stream[0] == 0xC0) {
                    exfat_node_t node;
                    memset(&node, 0, sizeof(node));
                    node.parent_cluster = dir_cluster;
                    node.parent_nofat = dir_nofat;
                    node.parent_size = dir_size;
                    node.entry_index = i;
                    node.secondary_count = sec;
                    node.attr = rd_le16(slot + 4);
                    node.ctime = dos_to_unix_time(rd_le32(slot + 8));
                    node.mtime = dos_to_unix_time(rd_le32(slot + 12));
                    node.atime = dos_to_unix_time(rd_le32(slot + 16));
                    node.stream_flags = stream[1];
                    uint8_t namelen = stream[3];
                    node.valid_data_len = rd_le64(stream + 8);
                    node.first_cluster = rd_le32(stream + 20);
                    node.data_len = rd_le64(stream + 24);

                    uint8_t name_u16[256 * 2];
                    size_t copied = 0;
                    for (uint8_t k = 2; k <= sec; k++) {
                        uint8_t ne[32];
                        if (dir_read_slot(dir_cluster, dir_nofat, dir_size, i + k, ne) != 0) break;
                        if (ne[0] != 0xC1) continue;
                        size_t take = 15;
                        if (copied + take > namelen) take = (namelen > copied) ? (namelen - copied) : 0;
                        if (take > 0) {
                            memcpy(name_u16 + copied * 2, ne + 2, take * 2);
                            copied += take;
                        }
                    }
                    utf16le_to_utf8(name_u16, copied, node.name, sizeof(node.name));
                    if (node.name[0] != '\0') {
                        if (!cb(&node, ctx)) return;
                    }
                    i += (uint32_t)sec + 1;
                    continue;
                }
            }
        }
        i++;
    }
}

typedef struct {
    const char *target;
    bool found;
    exfat_node_t out;
} lookup_ctx_t;

static bool lookup_cb(const exfat_node_t *node, void *ctx) {
    lookup_ctx_t *lc = (lookup_ctx_t *)ctx;
    if (exfat_names_equal(node->name, lc->target)) {
        lc->out = *node;
        lc->found = true;
        return false;
    }
    return true;
}

static int resolve_path(const char *path, exfat_node_t *out) {
    memset(out, 0, sizeof(*out));
    out->is_root = true;
    out->attr = EXFAT_ATTR_DIR;
    out->first_cluster = g_vol.root_cluster;
    out->stream_flags = EXFAT_FLAG_ALLOC;

    if (!path || strcmp(path, "/") == 0) return 0;

    char copy[PATH_MAX];
    snprintf(copy, sizeof(copy), "%s", path);
    char *p = copy;
    while (*p == '/') p++;

    while (*p) {
        if ((out->attr & EXFAT_ATTR_DIR) == 0) return -ENOTDIR;
        char *slash = strchr(p, '/');
        if (slash) *slash = '\0';

        lookup_ctx_t lc;
        memset(&lc, 0, sizeof(lc));
        lc.target = p;
        bool dir_nofat = !out->is_root && ((out->stream_flags & 0x02) != 0);
        uint64_t dir_sz = out->is_root ? 0 : out->data_len;
        dir_iterate(out->first_cluster, dir_nofat, dir_sz, lookup_cb, &lc);
        if (!lc.found) return -ENOENT;
        *out = lc.out;

        if (!slash) break;
        p = slash + 1;
        while (*p == '/') p++;
    }
    return 0;
}

static int split_parent_name(const char *path, exfat_node_t *parent, char *name_out, size_t name_sz) {
    if (!path || path[0] != '/' || strcmp(path, "/") == 0) return -EINVAL;
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') tmp[--len] = '\0';
    char *slash = strrchr(tmp, '/');
    if (!slash || slash[1] == '\0') return -EINVAL;
    snprintf(name_out, name_sz, "%s", slash + 1);
    if (slash == tmp) {
        return resolve_path("/", parent);
    }
    *slash = '\0';
    return resolve_path(tmp, parent);
}

/* Update primary (0x85) and stream (0xC0) entries on disk and recompute set checksum */
static int sync_node_entry(const exfat_node_t *node) {
    if (node->is_root) return 0;
    size_t nentries = (size_t)node->secondary_count + 1;
    uint8_t *buf = (uint8_t *)malloc(nentries * 32);
    if (!buf) return -ENOMEM;

    for (size_t i = 0; i < nentries; i++) {
        int rc = dir_read_slot(node->parent_cluster, node->parent_nofat, node->parent_size,
                               node->entry_index + (uint32_t)i, buf + i * 32);
        if (rc != 0) { free(buf); return rc; }
    }

    wr_le16(buf + 4, node->attr);
    wr_le32(buf + 8, unix_to_dos_time(node->ctime));
    wr_le32(buf + 12, unix_to_dos_time(node->mtime));
    wr_le32(buf + 16, unix_to_dos_time(node->atime));

    buf[32 + 1] = node->stream_flags;
    wr_le64(buf + 32 + 8, node->valid_data_len);
    wr_le32(buf + 32 + 20, node->first_cluster);
    wr_le64(buf + 32 + 24, node->data_len);

    uint16_t csum = exfat_entry_set_checksum(buf, nentries);
    wr_le16(buf + 2, csum);

    int rc = dir_write_slot(node->parent_cluster, node->parent_nofat, node->parent_size,
                            node->entry_index, buf);
    if (rc == 0) {
        rc = dir_write_slot(node->parent_cluster, node->parent_nofat, node->parent_size,
                            node->entry_index + 1, buf + 32);
    }
    free(buf);
    return rc;
}

/* Create a new entry set (0x85 + 0xC0 + N*0xC1) in parent directory */
static int dir_add_entry(exfat_node_t *parent, const char *name,
                         uint16_t attr, uint32_t first_cluster,
                         uint8_t stream_flags, uint64_t valid_len, uint64_t data_len,
                         exfat_node_t *out_node) {
    uint16_t u16[256];
    size_t ulen = utf8_to_utf16(name, u16, 255);
    if (ulen == 0 || ulen > 255) return -ENAMETOOLONG;

    size_t name_entries = (ulen + 14) / 15;
    size_t nentries = 2 + name_entries;
    uint8_t *buf = (uint8_t *)calloc(nentries, 32);
    if (!buf) return -ENOMEM;

    time_t now = time(NULL);
    uint32_t dos_now = unix_to_dos_time(now);

    /* 0x85 File entry */
    buf[0] = 0x85;
    buf[1] = (uint8_t)(nentries - 1);
    wr_le16(buf + 4, attr);
    wr_le32(buf + 8, dos_now);
    wr_le32(buf + 12, dos_now);
    wr_le32(buf + 16, dos_now);

    /* 0xC0 Stream Extension */
    buf[32 + 0] = 0xC0;
    buf[32 + 1] = stream_flags;
    buf[32 + 3] = (uint8_t)ulen;
    wr_le16(buf + 32 + 4, exfat_name_hash(u16, ulen));
    wr_le64(buf + 32 + 8, valid_len);
    wr_le32(buf + 32 + 20, first_cluster);
    wr_le64(buf + 32 + 24, data_len);

    /* 0xC1 File Name entries */
    for (size_t k = 0; k < name_entries; k++) {
        uint8_t *ne = buf + (2 + k) * 32;
        ne[0] = 0xC1;
        ne[1] = 0x00;
        for (size_t j = 0; j < 15; j++) {
            size_t idx = k * 15 + j;
            uint16_t ch = (idx < ulen) ? u16[idx] : 0;
            wr_le16(ne + 2 + j * 2, ch);
        }
    }

    uint16_t csum = exfat_entry_set_checksum(buf, nentries);
    wr_le16(buf + 2, csum);

    bool dir_nofat = !parent->is_root && ((parent->stream_flags & 0x02) != 0);
    uint64_t dir_sz = parent->is_root ? 0 : parent->data_len;

    /* Find contiguous free slots */
    uint32_t total = dir_total_slots(parent->first_cluster, dir_nofat, dir_sz);
    uint32_t run_start = 0, run_len = 0;
    bool found_space = false;
    for (uint32_t i = 0; i < total; i++) {
        uint8_t sl[32];
        if (dir_read_slot(parent->first_cluster, dir_nofat, dir_sz, i, sl) != 0) break;
        if (sl[0] == 0x00 || (sl[0] & 0x80) == 0) {
            if (run_len == 0) run_start = i;
            run_len++;
            if (run_len >= nentries) { found_space = true; break; }
            if (sl[0] == 0x00) {
                /* Remainder of cluster chain after 0x00 is all free */
                if (run_start + nentries <= total) { found_space = true; break; }
            }
        } else {
            run_len = 0;
        }
    }

    if (!found_space) {
        int rc = dir_extend(parent->first_cluster, &dir_nofat, &dir_sz);
        if (rc != 0) { free(buf); return rc; }
        if (!parent->is_root) {
            parent->stream_flags = dir_nofat ? EXFAT_FLAG_NOFAT : EXFAT_FLAG_ALLOC;
            parent->data_len = dir_sz;
            parent->valid_data_len = dir_sz;
            (void)sync_node_entry(parent);
        }
        run_start = total;
    }

    for (size_t i = 0; i < nentries; i++) {
        int rc = dir_write_slot(parent->first_cluster, dir_nofat, dir_sz,
                                run_start + (uint32_t)i, buf + i * 32);
        if (rc != 0) { free(buf); return rc; }
    }
    free(buf);

    if (out_node) {
        memset(out_node, 0, sizeof(*out_node));
        out_node->parent_cluster = parent->first_cluster;
        out_node->parent_nofat = dir_nofat;
        out_node->parent_size = dir_sz;
        out_node->entry_index = run_start;
        out_node->secondary_count = (uint8_t)(nentries - 1);
        out_node->attr = attr;
        out_node->stream_flags = stream_flags;
        out_node->first_cluster = first_cluster;
        out_node->valid_data_len = valid_len;
        out_node->data_len = data_len;
        out_node->ctime = out_node->mtime = out_node->atime = now;
        snprintf(out_node->name, sizeof(out_node->name), "%s", name);
    }
    return 0;
}

static int dir_mark_deleted(const exfat_node_t *node) {
    size_t nentries = (size_t)node->secondary_count + 1;
    for (size_t i = 0; i < nentries; i++) {
        uint8_t sl[32];
        int rc = dir_read_slot(node->parent_cluster, node->parent_nofat, node->parent_size,
                               node->entry_index + (uint32_t)i, sl);
        if (rc != 0) return rc;
        sl[0] &= 0x7F; /* clear InUse bit */
        rc = dir_write_slot(node->parent_cluster, node->parent_nofat, node->parent_size,
                            node->entry_index + (uint32_t)i, sl);
        if (rc != 0) return rc;
    }
    return 0;
}

/* =========================================================================
 * File Data Read / Write / Truncate (64-bit offsets & > 4 GiB support)
 * ========================================================================= */

static ssize_t node_read_data(const exfat_node_t *node, char *buf, size_t size, uint64_t offset) {
    if (offset >= node->data_len) return 0;
    if (offset + size > node->data_len) size = (size_t)(node->data_len - offset);
    if (size == 0) return 0;

    bool nofat = (node->stream_flags & 0x02) != 0;
    size_t done = 0;
    while (done < size) {
        uint64_t pos = offset + done;
        uint64_t cidx = pos / g_vol.bpc;
        uint32_t coff = (uint32_t)(pos % g_vol.bpc);
        size_t chunk = g_vol.bpc - coff;
        if (chunk > size - done) chunk = size - done;

        if (pos >= node->valid_data_len || !cluster_valid(node->first_cluster)) {
            /* exFAT ValidDataLength semantics: unread tail is zero-filled */
            memset(buf + done, 0, chunk);
            done += chunk;
            continue;
        }
        if (pos + chunk > node->valid_data_len) {
            chunk = (size_t)(node->valid_data_len - pos);
        }

        uint32_t c = chain_nth_cluster(node->first_cluster, nofat, cidx, node->data_len);
        if (!cluster_valid(c)) {
            memset(buf + done, 0, chunk);
        } else {
            int rc = dev_pread_all(cluster_offset(c) + coff, buf + done, chunk);
            if (rc != 0) return rc;
        }
        done += chunk;
    }
    return (ssize_t)done;
}

static int node_ensure_clusters(exfat_node_t *node, uint64_t needed_bytes) {
    if (needed_bytes == 0) return 0;
    uint64_t needed_clusters = (needed_bytes + g_vol.bpc - 1) / g_vol.bpc;
    if (needed_clusters > g_vol.cluster_count) return -ENOSPC;

    if (!cluster_valid(node->first_cluster)) {
        uint32_t c = alloc_cluster(true);
        if (!c) return -ENOSPC;
        node->first_cluster = c;
        node->stream_flags = EXFAT_FLAG_ALLOC;
    }

    if ((node->stream_flags & 0x02) != 0) {
        uint64_t cur_bytes = node->valid_data_len > 0 ? node->valid_data_len : node->data_len;
        if (cur_bytes == 0) cur_bytes = g_vol.bpc;
        int rc = materialize_fat_chain(node->first_cluster, cur_bytes);
        if (rc != 0) return rc;
        node->stream_flags = EXFAT_FLAG_ALLOC;
    }

    uint32_t c = node->first_cluster;
    uint64_t have = 1;
    while (have < needed_clusters) {
        uint32_t nx = fat_get(c);
        if (cluster_valid(nx)) {
            c = nx;
            have++;
        } else {
            uint32_t nc = alloc_cluster(true);
            if (!nc) return -ENOSPC;
            int rc = fat_set(c, nc);
            if (rc != 0) { free_cluster(nc); return rc; }
            c = nc;
            have++;
        }
    }
    return 0;
}

static ssize_t node_write_data(exfat_node_t *node, const char *buf, size_t size, uint64_t offset) {
    if (g_vol.read_only) return -EROFS;
    if (size == 0) return 0;

    uint64_t end_off = offset + size;
    int rc = node_ensure_clusters(node, end_off);
    if (rc != 0) return rc;

    size_t done = 0;
    while (done < size) {
        uint64_t pos = offset + done;
        uint64_t cidx = pos / g_vol.bpc;
        uint32_t coff = (uint32_t)(pos % g_vol.bpc);
        size_t chunk = g_vol.bpc - coff;
        if (chunk > size - done) chunk = size - done;

        uint32_t c = chain_nth_cluster(node->first_cluster, false, cidx, end_off);
        if (!cluster_valid(c)) return -ENOSPC;
        rc = dev_pwrite_all(cluster_offset(c) + coff, buf + done, chunk);
        if (rc != 0) return rc;
        done += chunk;
    }

    if (end_off > node->valid_data_len) node->valid_data_len = end_off;
    if (end_off > node->data_len) node->data_len = end_off;
    node->mtime = time(NULL);
    rc = sync_node_entry(node);
    if (rc != 0) return rc;
    return (ssize_t)done;
}

static int node_truncate_data(exfat_node_t *node, uint64_t new_size) {
    if (g_vol.read_only) return -EROFS;
    if (new_size == node->data_len) return 0;

    if (new_size < node->data_len) {
        if (new_size == 0) {
            free_chain(node->first_cluster, node->data_len, (node->stream_flags & 0x02) != 0);
            node->first_cluster = 0;
            node->stream_flags = EXFAT_FLAG_ALLOC;
        } else if (cluster_valid(node->first_cluster)) {
            if ((node->stream_flags & 0x02) != 0) {
                (void)materialize_fat_chain(node->first_cluster, node->data_len);
                node->stream_flags = EXFAT_FLAG_ALLOC;
            }
            uint64_t keep = (new_size + g_vol.bpc - 1) / g_vol.bpc;
            uint32_t c = node->first_cluster;
            for (uint64_t i = 1; i < keep && cluster_valid(c); i++) {
                c = fat_get(c);
            }
            if (cluster_valid(c)) {
                uint32_t tail = fat_get(c);
                (void)fat_set(c, EXFAT_EOC);
                if (cluster_valid(tail)) free_chain(tail, 0, false);
            }
        }
        node->data_len = new_size;
        if (node->valid_data_len > new_size) node->valid_data_len = new_size;
    } else {
        /* Growing: per exFAT spec, DataLength can exceed ValidDataLength (up to 64-bit).
         * Allocate clusters if within volume capacity; otherwise keep sparse tail beyond ValidDataLength. */
        uint64_t needed_clusters = (new_size + g_vol.bpc - 1) / g_vol.bpc;
        if (needed_clusters <= g_vol.free_clusters) {
            int rc = node_ensure_clusters(node, new_size);
            if (rc == 0) node->valid_data_len = new_size;
        }
        node->data_len = new_size;
    }

    node->mtime = time(NULL);
    return sync_node_entry(node);
}

/* =========================================================================
 * AppleDouble (._*) Sidecar Extended Attributes (RFC 1740 + Apple ATTR)
 * ========================================================================= */

#define AD_MAGIC         0x00051607U
#define AD_VERSION       0x00020000U
#define AD_ENTRY_FINFO   9U
#define AD_ENTRY_RFORK   2U
#define AD_ATTR_MAGIC    0x41545452U /* 'ATTR' */

typedef struct {
    char    *name;
    uint8_t *val;
    size_t   len;
} ad_xattr_t;

static void ad_path_for(const char *path, char *out, size_t out_sz) {
    const char *slash = strrchr(path, '/');
    if (!slash) {
        snprintf(out, out_sz, "/._%s", path);
    } else if (slash == path) {
        snprintf(out, out_sz, "/._%s", slash + 1);
    } else {
        size_t dir_len = (size_t)(slash - path);
        snprintf(out, out_sz, "%.*s/._%s", (int)dir_len, path, slash + 1);
    }
}

static bool is_appledouble_path(const char *path) {
    const char *slash = strrchr(path, '/');
    const char *base = slash ? slash + 1 : path;
    return strncmp(base, "._", 2) == 0;
}

static void ad_free_list(ad_xattr_t *list, size_t count) {
    for (size_t i = 0; i < count; i++) {
        free(list[i].name);
        free(list[i].val);
    }
    free(list);
}

static int ad_load_xattrs(const char *path, ad_xattr_t **out_list, size_t *out_count) {
    *out_list = NULL;
    *out_count = 0;
    char adp[PATH_MAX];
    ad_path_for(path, adp, sizeof(adp));

    exfat_node_t adnode;
    if (resolve_path(adp, &adnode) != 0) return 0;
    if (adnode.data_len < 64 || adnode.data_len > 1024 * 1024) return 0;

    uint8_t *buf = (uint8_t *)malloc((size_t)adnode.data_len);
    if (!buf) return -ENOMEM;
    ssize_t n = node_read_data(&adnode, (char *)buf, (size_t)adnode.data_len, 0);
    if (n < 64) { free(buf); return 0; }
    size_t blen = (size_t)n;

    if (rd_be32(buf) != AD_MAGIC || rd_be32(buf + 4) != AD_VERSION) {
        free(buf);
        return 0;
    }
    uint16_t nent = rd_be16(buf + 24);
    uint32_t finfo_off = 0, finfo_len = 0;
    for (uint16_t i = 0; i < nent && 26 + (size_t)(i + 1) * 12 <= blen; i++) {
        const uint8_t *e = buf + 26 + i * 12;
        if (rd_be32(e) == AD_ENTRY_FINFO) {
            finfo_off = rd_be32(e + 4);
            finfo_len = rd_be32(e + 8);
            break;
        }
    }
    if (finfo_off == 0 || finfo_len < 68 || finfo_off + finfo_len > blen) {
        free(buf);
        return 0;
    }

    /* Apple ATTR header begins 32 bytes into FinderInfo entry (after 32B FinderInfo) */
    uint32_t attr_off = finfo_off + 32;
    if (attr_off + 36 > blen || rd_be32(buf + attr_off) != AD_ATTR_MAGIC) {
        free(buf);
        return 0;
    }
    uint16_t num_attrs = rd_be16(buf + attr_off + 34);
    if (num_attrs == 0) { free(buf); return 0; }

    ad_xattr_t *list = (ad_xattr_t *)calloc(num_attrs, sizeof(ad_xattr_t));
    if (!list) { free(buf); return -ENOMEM; }

    size_t pos = attr_off + 36;
    size_t cnt = 0;
    for (uint16_t i = 0; i < num_attrs; i++) {
        if (pos + 11 > blen) break;
        uint32_t voff = rd_be32(buf + pos);
        uint32_t vlen = rd_be32(buf + pos + 4);
        /* uint16_t flags = rd_be16(buf + pos + 8); */
        uint8_t nlen = buf[pos + 10];
        if (pos + 11 + nlen > blen || voff + vlen > blen) break;

        list[cnt].name = (char *)calloc(1, (size_t)nlen + 1);
        memcpy(list[cnt].name, buf + pos + 11, nlen);
        list[cnt].val = (uint8_t *)malloc(vlen > 0 ? vlen : 1);
        if (vlen > 0) memcpy(list[cnt].val, buf + voff, vlen);
        list[cnt].len = vlen;
        cnt++;

        pos += 11 + nlen;
        pos = (pos + 3) & ~(size_t)3; /* 4-byte align */
    }
    free(buf);
    *out_list = list;
    *out_count = cnt;
    return 0;
}

static int ad_save_xattrs(const char *path, const ad_xattr_t *list, size_t count) {
    char adp[PATH_MAX];
    ad_path_for(path, adp, sizeof(adp));

    if (count == 0) {
        exfat_node_t adnode;
        if (resolve_path(adp, &adnode) == 0) {
            free_chain(adnode.first_cluster, adnode.data_len, (adnode.stream_flags & 0x02) != 0);
            (void)dir_mark_deleted(&adnode);
        }
        return 0;
    }

    /* Layout:
     * 0..25:   AppleDouble header (26 bytes)
     * 26..49:  2 entry descriptors (24 bytes): FinderInfo (id=9) + ResourceFork (id=2)
     * 50..81:  FinderInfo (32 bytes, zeroed)
     * 82..117: Apple ATTR header (36 bytes)
     * 118..:   ATTR entry headers (4-byte aligned each)
     * data..:  ATTR values
     */
    size_t hdr_entries_sz = 0;
    size_t data_sz = 0;
    for (size_t i = 0; i < count; i++) {
        size_t nlen = strlen(list[i].name) + 1; /* include NUL per AppleDouble spec */
        if (nlen > 255) return -ENAMETOOLONG;
        size_t esz = (11 + nlen + 3) & ~(size_t)3;
        hdr_entries_sz += esz;
        data_sz += list[i].len;
    }

    uint32_t finfo_off = 50;
    uint32_t attr_off = finfo_off + 32;
    uint32_t data_start = attr_off + 36 + (uint32_t)hdr_entries_sz;
    uint32_t total_sz = data_start + (uint32_t)data_sz;
    uint32_t finfo_len = total_sz - finfo_off;

    uint8_t *buf = (uint8_t *)calloc(1, total_sz);
    if (!buf) return -ENOMEM;

    wr_be32(buf + 0, AD_MAGIC);
    wr_be32(buf + 4, AD_VERSION);
    memcpy(buf + 8, "Mac OS X        ", 16);
    wr_be16(buf + 24, 2);

    /* Entry 0: FinderInfo + ATTR */
    wr_be32(buf + 26, AD_ENTRY_FINFO);
    wr_be32(buf + 30, finfo_off);
    wr_be32(buf + 34, finfo_len);
    /* Entry 1: empty ResourceFork */
    wr_be32(buf + 38, AD_ENTRY_RFORK);
    wr_be32(buf + 42, total_sz);
    wr_be32(buf + 46, 0);

    /* ATTR header */
    wr_be32(buf + attr_off + 0, AD_ATTR_MAGIC);
    wr_be32(buf + attr_off + 8, total_sz);
    wr_be32(buf + attr_off + 12, data_start);
    wr_be32(buf + attr_off + 16, (uint32_t)data_sz);
    wr_be16(buf + attr_off + 34, (uint16_t)count);

    size_t epos = attr_off + 36;
    uint32_t dpos = data_start;
    for (size_t i = 0; i < count; i++) {
        uint8_t nlen = (uint8_t)(strlen(list[i].name) + 1);
        wr_be32(buf + epos + 0, dpos);
        wr_be32(buf + epos + 4, (uint32_t)list[i].len);
        wr_be16(buf + epos + 8, 0);
        buf[epos + 10] = nlen;
        memcpy(buf + epos + 11, list[i].name, nlen);
        if (list[i].len > 0) memcpy(buf + dpos, list[i].val, list[i].len);
        dpos += (uint32_t)list[i].len;
        epos += (11 + nlen + 3) & ~(size_t)3;
    }

    exfat_node_t adnode;
    int rc = resolve_path(adp, &adnode);
    if (rc != 0) {
        exfat_node_t parent;
        char bname[260];
        rc = split_parent_name(adp, &parent, bname, sizeof(bname));
        if (rc != 0) { free(buf); return rc; }
        rc = dir_add_entry(&parent, bname, EXFAT_ATTR_ARCH | 0x02, 0, EXFAT_FLAG_ALLOC, 0, 0, &adnode);
        if (rc != 0) { free(buf); return rc; }
    } else {
        (void)node_truncate_data(&adnode, 0);
    }

    ssize_t w = node_write_data(&adnode, (const char *)buf, total_sz, 0);
    free(buf);
    return (w < 0) ? (int)w : 0;
}

/* =========================================================================
 * FUSE Operations
 * ========================================================================= */

static void fill_stat_from_node(const exfat_node_t *node, struct stat *st) {
    memset(st, 0, sizeof(*st));
    st->st_uid = getuid();
    st->st_gid = getgid();
    if (node->is_root || (node->attr & EXFAT_ATTR_DIR)) {
        st->st_mode = S_IFDIR | (g_vol.read_only ? 0555 : 0755);
        st->st_nlink = 2;
        st->st_size = node->is_root ? (off_t)g_vol.bpc : (off_t)node->data_len;
    } else {
        st->st_mode = S_IFREG | (g_vol.read_only ? 0444 : 0644);
        st->st_nlink = 1;
        st->st_size = (off_t)node->data_len;
    }
    st->st_ino = node->is_root ? 2 : ((ino_t)node->parent_cluster << 16) | (node->entry_index + 1);
    st->st_blksize = (blksize_t)g_vol.bpc;
    st->st_blocks = (blkcnt_t)((st->st_size + 511) / 512);
    st->st_ctime = node->ctime;
    st->st_mtime = node->mtime;
    st->st_atime = node->atime;
}

static int exfat_getattr(const char *path, struct stat *st) {
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t node;
    int rc = resolve_path(path, &node);
    if (rc == 0) fill_stat_from_node(&node, st);
    pthread_mutex_unlock(&g_vol.lock);
    return rc;
}

typedef struct {
    void *buf;
    fuse_fill_dir_t filler;
} readdir_ctx_t;

static bool readdir_cb(const exfat_node_t *node, void *ctx) {
    readdir_ctx_t *rc = (readdir_ctx_t *)ctx;
    struct stat st;
    fill_stat_from_node(node, &st);
    rc->filler(rc->buf, node->name, &st, 0);
    return true;
}

static int exfat_readdir(const char *path, void *buf, fuse_fill_dir_t filler,
                         off_t offset, struct fuse_file_info *fi) {
    (void)offset; (void)fi;
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t dir;
    int rc = resolve_path(path, &dir);
    if (rc == 0 && (dir.attr & EXFAT_ATTR_DIR) == 0) rc = -ENOTDIR;
    if (rc == 0) {
        filler(buf, ".", NULL, 0);
        filler(buf, "..", NULL, 0);
        readdir_ctx_t rctx = { buf, filler };
        bool nofat = !dir.is_root && ((dir.stream_flags & 0x02) != 0);
        uint64_t dsz = dir.is_root ? 0 : dir.data_len;
        dir_iterate(dir.first_cluster, nofat, dsz, readdir_cb, &rctx);
    }
    pthread_mutex_unlock(&g_vol.lock);
    return rc;
}

static int exfat_open(const char *path, struct fuse_file_info *fi) {
    if (g_vol.read_only && (fi->flags & (O_WRONLY | O_RDWR | O_TRUNC | O_CREAT))) {
        return -EROFS;
    }
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t node;
    int rc = resolve_path(path, &node);
    if (rc == 0 && (node.attr & EXFAT_ATTR_DIR)) rc = -EISDIR;
    pthread_mutex_unlock(&g_vol.lock);
    return rc;
}

static int exfat_create(const char *path, mode_t mode, struct fuse_file_info *fi) {
    (void)mode; (void)fi;
    if (g_vol.read_only) return -EROFS;
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t existing;
    if (resolve_path(path, &existing) == 0) {
        pthread_mutex_unlock(&g_vol.lock);
        return -EEXIST;
    }
    exfat_node_t parent;
    char name[260];
    int rc = split_parent_name(path, &parent, name, sizeof(name));
    if (rc == 0) {
        rc = dir_add_entry(&parent, name, EXFAT_ATTR_ARCH, 0, EXFAT_FLAG_ALLOC, 0, 0, NULL);
    }
    pthread_mutex_unlock(&g_vol.lock);
    return rc;
}

static int exfat_read(const char *path, char *buf, size_t size, off_t offset,
                      struct fuse_file_info *fi) {
    (void)fi;
    if (offset < 0) return -EINVAL;
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t node;
    int rc = resolve_path(path, &node);
    ssize_t n = rc;
    if (rc == 0) {
        if (node.attr & EXFAT_ATTR_DIR) n = -EISDIR;
        else n = node_read_data(&node, buf, size, (uint64_t)offset);
    }
    pthread_mutex_unlock(&g_vol.lock);
    return (int)n;
}

static int exfat_write(const char *path, const char *buf, size_t size, off_t offset,
                       struct fuse_file_info *fi) {
    (void)fi;
    if (g_vol.read_only) return -EROFS;
    if (offset < 0) return -EINVAL;
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t node;
    int rc = resolve_path(path, &node);
    ssize_t n = rc;
    if (rc == 0) {
        if (node.attr & EXFAT_ATTR_DIR) n = -EISDIR;
        else n = node_write_data(&node, buf, size, (uint64_t)offset);
    }
    pthread_mutex_unlock(&g_vol.lock);
    return (int)n;
}

static int exfat_truncate(const char *path, off_t size) {
    if (g_vol.read_only) return -EROFS;
    if (size < 0) return -EINVAL;
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t node;
    int rc = resolve_path(path, &node);
    if (rc == 0) {
        if (node.attr & EXFAT_ATTR_DIR) rc = -EISDIR;
        else rc = node_truncate_data(&node, (uint64_t)size);
    }
    pthread_mutex_unlock(&g_vol.lock);
    return rc;
}

static int exfat_ftruncate(const char *path, off_t size, struct fuse_file_info *fi) {
    (void)fi;
    return exfat_truncate(path, size);
}

static int exfat_mkdir(const char *path, mode_t mode) {
    (void)mode;
    if (g_vol.read_only) return -EROFS;
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t existing;
    if (resolve_path(path, &existing) == 0) {
        pthread_mutex_unlock(&g_vol.lock);
        return -EEXIST;
    }
    exfat_node_t parent;
    char name[260];
    int rc = split_parent_name(path, &parent, name, sizeof(name));
    if (rc == 0) {
        uint32_t c = alloc_cluster(true);
        if (!c) {
            rc = -ENOSPC;
        } else {
            rc = dir_add_entry(&parent, name, EXFAT_ATTR_DIR, c, EXFAT_FLAG_ALLOC,
                               g_vol.bpc, g_vol.bpc, NULL);
            if (rc != 0) free_cluster(c);
        }
    }
    pthread_mutex_unlock(&g_vol.lock);
    return rc;
}

static int exfat_unlink(const char *path) {
    if (g_vol.read_only) return -EROFS;
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t node;
    int rc = resolve_path(path, &node);
    if (rc == 0) {
        if (node.attr & EXFAT_ATTR_DIR) {
            rc = -EISDIR;
        } else {
            free_chain(node.first_cluster, node.data_len, (node.stream_flags & 0x02) != 0);
            rc = dir_mark_deleted(&node);
            /* Also remove AppleDouble sidecar if present */
            if (rc == 0 && !is_appledouble_path(path)) {
                char adp[PATH_MAX];
                ad_path_for(path, adp, sizeof(adp));
                exfat_node_t adnode;
                if (resolve_path(adp, &adnode) == 0) {
                    free_chain(adnode.first_cluster, adnode.data_len, (adnode.stream_flags & 0x02) != 0);
                    (void)dir_mark_deleted(&adnode);
                }
            }
        }
    }
    pthread_mutex_unlock(&g_vol.lock);
    return rc;
}

static bool nonempty_cb(const exfat_node_t *node, void *ctx) {
    (void)node;
    *(bool *)ctx = true;
    return false;
}

static int exfat_rmdir(const char *path) {
    if (g_vol.read_only) return -EROFS;
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t node;
    int rc = resolve_path(path, &node);
    if (rc == 0) {
        if (node.is_root) rc = -EBUSY;
        else if ((node.attr & EXFAT_ATTR_DIR) == 0) rc = -ENOTDIR;
        else {
            bool nonempty = false;
            dir_iterate(node.first_cluster, (node.stream_flags & 0x02) != 0, node.data_len,
                        nonempty_cb, &nonempty);
            if (nonempty) {
                rc = -ENOTEMPTY;
            } else {
                free_chain(node.first_cluster, node.data_len, (node.stream_flags & 0x02) != 0);
                rc = dir_mark_deleted(&node);
            }
        }
    }
    pthread_mutex_unlock(&g_vol.lock);
    return rc;
}

static int exfat_rename_one(const char *from, const char *to) {
    exfat_node_t src;
    int rc = resolve_path(from, &src);
    if (rc != 0) return rc;
    if (src.is_root) return -EBUSY;

    /* Remove existing destination if present */
    exfat_node_t dst;
    if (resolve_path(to, &dst) == 0) {
        if (dst.attr & EXFAT_ATTR_DIR) {
            bool nonempty = false;
            dir_iterate(dst.first_cluster, (dst.stream_flags & 0x02) != 0, dst.data_len,
                        nonempty_cb, &nonempty);
            if (nonempty) return -ENOTEMPTY;
        }
        free_chain(dst.first_cluster, dst.data_len, (dst.stream_flags & 0x02) != 0);
        (void)dir_mark_deleted(&dst);
    }

    exfat_node_t new_parent;
    char new_name[260];
    rc = split_parent_name(to, &new_parent, new_name, sizeof(new_name));
    if (rc != 0) return rc;

    rc = dir_add_entry(&new_parent, new_name, src.attr, src.first_cluster,
                       src.stream_flags, src.valid_data_len, src.data_len, NULL);
    if (rc != 0) return rc;
    return dir_mark_deleted(&src);
}

static int exfat_rename(const char *from, const char *to) {
    if (g_vol.read_only) return -EROFS;
    pthread_mutex_lock(&g_vol.lock);
    int rc = exfat_rename_one(from, to);
    if (rc == 0 && !is_appledouble_path(from) && !is_appledouble_path(to)) {
        char ad_from[PATH_MAX], ad_to[PATH_MAX];
        ad_path_for(from, ad_from, sizeof(ad_from));
        ad_path_for(to, ad_to, sizeof(ad_to));
        exfat_node_t adnode;
        if (resolve_path(ad_from, &adnode) == 0) {
            (void)exfat_rename_one(ad_from, ad_to);
        }
    }
    pthread_mutex_unlock(&g_vol.lock);
    return rc;
}

static int exfat_utimens(const char *path, const struct timespec tv[2]) {
    if (g_vol.read_only) return -EROFS;
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t node;
    int rc = resolve_path(path, &node);
    if (rc == 0 && !node.is_root) {
        if (tv) {
            node.atime = tv[0].tv_sec;
            node.mtime = tv[1].tv_sec;
        } else {
            node.atime = node.mtime = time(NULL);
        }
        rc = sync_node_entry(&node);
    }
    pthread_mutex_unlock(&g_vol.lock);
    return rc;
}

static int exfat_statfs(const char *path, struct statvfs *stv) {
    (void)path;
    pthread_mutex_lock(&g_vol.lock);
    memset(stv, 0, sizeof(*stv));
    stv->f_bsize = g_vol.bpc;
    stv->f_frsize = g_vol.bpc;
    stv->f_blocks = g_vol.cluster_count;
    stv->f_bfree = g_vol.free_clusters;
    stv->f_bavail = g_vol.free_clusters;
    stv->f_namemax = 255;
    stv->f_fsid = g_vol.serial;
    pthread_mutex_unlock(&g_vol.lock);
    return 0;
}

static int exfat_setxattr(const char *path, const char *name, const char *value,
                          size_t size, int flags) {
    if (g_vol.read_only) return -EROFS;
    if (is_appledouble_path(path)) return -ENOTSUP;
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t node;
    int rc = resolve_path(path, &node);
    if (rc != 0) { pthread_mutex_unlock(&g_vol.lock); return rc; }

    ad_xattr_t *list = NULL;
    size_t count = 0;
    rc = ad_load_xattrs(path, &list, &count);
    if (rc != 0) { pthread_mutex_unlock(&g_vol.lock); return rc; }

    size_t idx = count;
    for (size_t i = 0; i < count; i++) {
        if (strcmp(list[i].name, name) == 0) { idx = i; break; }
    }
    if (idx < count) {
        if (flags & 0x1 /* XATTR_CREATE */) {
            ad_free_list(list, count);
            pthread_mutex_unlock(&g_vol.lock);
            return -EEXIST;
        }
        free(list[idx].val);
        list[idx].val = (uint8_t *)malloc(size > 0 ? size : 1);
        if (size > 0) memcpy(list[idx].val, value, size);
        list[idx].len = size;
    } else {
        if (flags & 0x2 /* XATTR_REPLACE */) {
            ad_free_list(list, count);
            pthread_mutex_unlock(&g_vol.lock);
            return -ENOATTR;
        }
        ad_xattr_t *nl = (ad_xattr_t *)realloc(list, (count + 1) * sizeof(ad_xattr_t));
        if (!nl) {
            ad_free_list(list, count);
            pthread_mutex_unlock(&g_vol.lock);
            return -ENOMEM;
        }
        list = nl;
        list[count].name = strdup(name);
        list[count].val = (uint8_t *)malloc(size > 0 ? size : 1);
        if (size > 0) memcpy(list[count].val, value, size);
        list[count].len = size;
        count++;
    }

    rc = ad_save_xattrs(path, list, count);
    ad_free_list(list, count);
    pthread_mutex_unlock(&g_vol.lock);
    return rc;
}

static int exfat_getxattr(const char *path, const char *name, char *value, size_t size) {
    if (is_appledouble_path(path)) return -ENOATTR;
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t node;
    int rc = resolve_path(path, &node);
    if (rc != 0) { pthread_mutex_unlock(&g_vol.lock); return rc; }

    ad_xattr_t *list = NULL;
    size_t count = 0;
    rc = ad_load_xattrs(path, &list, &count);
    if (rc != 0) { pthread_mutex_unlock(&g_vol.lock); return rc; }

    int ret = -ENOATTR;
    for (size_t i = 0; i < count; i++) {
        if (strcmp(list[i].name, name) == 0) {
            if (size == 0) {
                ret = (int)list[i].len;
            } else if (size < list[i].len) {
                ret = -ERANGE;
            } else {
                if (list[i].len > 0) memcpy(value, list[i].val, list[i].len);
                ret = (int)list[i].len;
            }
            break;
        }
    }
    ad_free_list(list, count);
    pthread_mutex_unlock(&g_vol.lock);
    return ret;
}

static int exfat_listxattr(const char *path, char *out, size_t size) {
    if (is_appledouble_path(path)) return 0;
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t node;
    int rc = resolve_path(path, &node);
    if (rc != 0) { pthread_mutex_unlock(&g_vol.lock); return rc; }

    ad_xattr_t *list = NULL;
    size_t count = 0;
    rc = ad_load_xattrs(path, &list, &count);
    if (rc != 0) { pthread_mutex_unlock(&g_vol.lock); return rc; }

    size_t needed = 0;
    for (size_t i = 0; i < count; i++) needed += strlen(list[i].name) + 1;

    int ret;
    if (size == 0) {
        ret = (int)needed;
    } else if (size < needed) {
        ret = -ERANGE;
    } else {
        size_t pos = 0;
        for (size_t i = 0; i < count; i++) {
            size_t l = strlen(list[i].name) + 1;
            memcpy(out + pos, list[i].name, l);
            pos += l;
        }
        ret = (int)needed;
    }
    ad_free_list(list, count);
    pthread_mutex_unlock(&g_vol.lock);
    return ret;
}

static int exfat_removexattr(const char *path, const char *name) {
    if (g_vol.read_only) return -EROFS;
    if (is_appledouble_path(path)) return -ENOATTR;
    pthread_mutex_lock(&g_vol.lock);
    exfat_node_t node;
    int rc = resolve_path(path, &node);
    if (rc != 0) { pthread_mutex_unlock(&g_vol.lock); return rc; }

    ad_xattr_t *list = NULL;
    size_t count = 0;
    rc = ad_load_xattrs(path, &list, &count);
    if (rc != 0) { pthread_mutex_unlock(&g_vol.lock); return rc; }

    size_t idx = count;
    for (size_t i = 0; i < count; i++) {
        if (strcmp(list[i].name, name) == 0) { idx = i; break; }
    }
    if (idx == count) {
        ad_free_list(list, count);
        pthread_mutex_unlock(&g_vol.lock);
        return -ENOATTR;
    }
    free(list[idx].name);
    free(list[idx].val);
    if (idx + 1 < count) {
        memmove(&list[idx], &list[idx + 1], (count - idx - 1) * sizeof(ad_xattr_t));
    }
    count--;
    rc = ad_save_xattrs(path, list, count);
    ad_free_list(list, count);
    pthread_mutex_unlock(&g_vol.lock);
    return rc;
}

/* =========================================================================
 * Volume Mounting / Superblock Parsing
 * ========================================================================= */

static int exfat_open_volume(const char *dev_path, uint64_t forced_offset, bool read_only) {
    memset(&g_vol, 0, sizeof(g_vol));
    pthread_mutex_init(&g_vol.lock, NULL);
    g_vol.read_only = read_only;
    g_vol.part_offset = forced_offset;

    g_vol.fd = open(dev_path, read_only ? O_RDONLY : O_RDWR);
    if (g_vol.fd < 0 && !read_only && (errno == EROFS || errno == EACCES)) {
        g_vol.read_only = true;
        g_vol.fd = open(dev_path, O_RDONLY);
    }
    if (g_vol.fd < 0) {
        fprintf(stderr, "mount_exfat: open(%s) failed: %s\n", dev_path, strerror(errno));
        return -1;
    }

    uint8_t bs[512];
    if (dev_pread_all(g_vol.part_offset, bs, sizeof(bs)) != 0) {
        fprintf(stderr, "mount_exfat: failed reading boot sector\n");
        return -1;
    }

    /* Auto-detect MBR exFAT partition if whole disk image passed without -o offset */
    if (forced_offset == 0 && memcmp(bs + 3, "EXFAT   ", 8) != 0 &&
        bs[510] == 0x55 && bs[511] == 0xAA) {
        for (int p = 0; p < 4; p++) {
            uint8_t ptype = bs[446 + p * 16 + 4];
            uint32_t lba = rd_le32(bs + 446 + p * 16 + 8);
            if ((ptype == 0x07 || ptype == 0x0B || ptype == 0x0C) && lba > 0) {
                uint8_t pbs[512];
                if (dev_pread_all((uint64_t)lba * 512, pbs, sizeof(pbs)) == 0 &&
                    memcmp(pbs + 3, "EXFAT   ", 8) == 0) {
                    g_vol.part_offset = (uint64_t)lba * 512;
                    memcpy(bs, pbs, sizeof(bs));
                    break;
                }
            }
        }
    }

    if (memcmp(bs + 3, "EXFAT   ", 8) != 0) {
        fprintf(stderr, "mount_exfat: invalid exFAT signature on %s\n", dev_path);
        return -1;
    }

    uint8_t bps_shift = bs[108];
    uint8_t spc_shift = bs[109];
    if (bps_shift < 9 || bps_shift > 12 || bps_shift + spc_shift > 25) {
        fprintf(stderr, "mount_exfat: invalid sector/cluster shift (%u/%u)\n", bps_shift, spc_shift);
        return -1;
    }

    g_vol.volume_length       = rd_le64(bs + 72);
    g_vol.fat_offset          = rd_le32(bs + 80);
    g_vol.fat_length          = rd_le32(bs + 84);
    g_vol.cluster_heap_offset = rd_le32(bs + 88);
    g_vol.cluster_count       = rd_le32(bs + 92);
    g_vol.root_cluster        = rd_le32(bs + 96);
    g_vol.serial              = rd_le32(bs + 100);
    g_vol.bps                 = 1U << bps_shift;
    g_vol.spc                 = 1U << spc_shift;
    g_vol.bpc                 = g_vol.bps * g_vol.spc;
    g_vol.num_fats            = bs[110] ? bs[110] : 1;

    if (!cluster_valid(g_vol.root_cluster)) {
        fprintf(stderr, "mount_exfat: invalid root cluster %u\n", g_vol.root_cluster);
        return -1;
    }

    /* Scan root directory for Allocation Bitmap (0x81) and Volume Label (0x83) */
    uint32_t total = dir_total_slots(g_vol.root_cluster, false, 0);
    for (uint32_t i = 0; i < total; i++) {
        uint8_t sl[32];
        if (dir_read_slot(g_vol.root_cluster, false, 0, i, sl) != 0) break;
        if (sl[0] == 0x00) break;
        if (sl[0] == 0x81) {
            g_vol.bitmap_cluster = rd_le32(sl + 20);
            g_vol.bitmap_len     = rd_le64(sl + 24);
        } else if (sl[0] == 0x83) {
            uint8_t clen = sl[1];
            if (clen > 11) clen = 11;
            utf16le_to_utf8(sl + 2, clen, g_vol.volume_label, sizeof(g_vol.volume_label));
        }
    }

    if (cluster_valid(g_vol.bitmap_cluster) && g_vol.bitmap_len > 0 &&
        g_vol.bitmap_len <= 64ULL * 1024 * 1024) {
        g_vol.bitmap = (uint8_t *)malloc((size_t)g_vol.bitmap_len);
        if (g_vol.bitmap) {
            if (dev_pread_all(cluster_offset(g_vol.bitmap_cluster), g_vol.bitmap,
                              (size_t)g_vol.bitmap_len) == 0) {
                uint32_t used = 0;
                for (uint32_t i = 0; i < g_vol.cluster_count; i++) {
                    if ((i / 8) < g_vol.bitmap_len && (g_vol.bitmap[i / 8] & (1U << (i % 8)))) {
                        used++;
                    }
                }
                g_vol.free_clusters = (g_vol.cluster_count > used) ? (g_vol.cluster_count - used) : 0;
            }
        }
    }
    return 0;
}

static void exfat_destroy(void *userdata) {
    (void)userdata;
    if (g_vol.fd >= 0) {
        fsync(g_vol.fd);
        close(g_vol.fd);
        g_vol.fd = -1;
    }
    free(g_vol.bitmap);
    g_vol.bitmap = NULL;
}

static struct fuse_operations exfat_ops = {
    .getattr     = exfat_getattr,
    .readdir     = exfat_readdir,
    .open        = exfat_open,
    .create      = exfat_create,
    .read        = exfat_read,
    .write       = exfat_write,
    .truncate    = exfat_truncate,
    .ftruncate   = exfat_ftruncate,
    .mkdir       = exfat_mkdir,
    .unlink      = exfat_unlink,
    .rmdir       = exfat_rmdir,
    .rename      = exfat_rename,
    .utimens     = exfat_utimens,
    .statfs      = exfat_statfs,
    .setxattr    = exfat_setxattr,
    .getxattr    = exfat_getxattr,
    .listxattr   = exfat_listxattr,
    .removexattr = exfat_removexattr,
    .destroy     = exfat_destroy,
};

int main(int argc, char *argv[]) {
    bool read_only = false;
    bool foreground = false;
    uint64_t part_offset = 0;
    const char *device = NULL;
    const char *mountpoint = NULL;
    char fsname_opt[PATH_MAX + 32] = "";

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-f") == 0) {
            foreground = true;
        } else if (strcmp(argv[i], "-r") == 0) {
            read_only = true;
        } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            const char *opt = argv[++i];
            if (strstr(opt, "rdonly") || strcmp(opt, "ro") == 0 || strstr(opt, ",ro")) {
                read_only = true;
            }
            const char *offp = strstr(opt, "offset=");
            if (offp) {
                part_offset = strtoull(offp + 7, NULL, 0);
            }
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
        fprintf(stderr, "usage: mount_exfat [-f] [-r] [-o options] <device|image> <mountpoint>\n");
        return 2;
    }

    if (exfat_open_volume(device, part_offset, read_only) != 0) {
        return 1;
    }

    char *fuse_argv[16];
    int fuse_argc = 0;
    fuse_argv[fuse_argc++] = argv[0];
    if (foreground) fuse_argv[fuse_argc++] = "-f";
    fuse_argv[fuse_argc++] = "-s"; /* single-threaded safe FUSE loop */
    if (read_only) {
        fuse_argv[fuse_argc++] = "-o";
        fuse_argv[fuse_argc++] = "ro";
    }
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

    return fuse_main(fuse_argc, fuse_argv, &exfat_ops, NULL);
}
