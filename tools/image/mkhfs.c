/* SPDX-License-Identifier: MPL-2.0
 * mkhfs.c — Native C11 HFS+/HFSX & MBR (0xAF Apple_HFS) image builder/verifier.
 *
 * Byte-for-byte identical output to tools/image/hfs.py, using streaming I/O
 * (~10 MiB RAM instead of ~1.3 GiB in Python) and zero subprocesses.
 *
 * Build (macOS):
 *   clang -O3 -std=c11 -Wall -Wextra -framework CoreFoundation -o mkhfs mkhfs.c
 *
 * Subcommands:
 *   mkhfs build -o OUT [--root DIR] [--label NAME] [--partition mbr|none]
 *               [--size BYTES] [--free-mb N] [--hfsplus] [--force-fragments N]
 *   mkhfs verify IMAGE [--slice N]
 *   mkhfs wrap-mbr RAW_HFS -o OUT
 */

#define _DARWIN_C_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif

/* -------------------------------------------------------------------------- */
/* Constants (matching tools/image/hfs.py verbatim)                           */
/* -------------------------------------------------------------------------- */

#define SECTOR_SIZE                512u
#define DEFAULT_BLOCK_SIZE         4096u
#define CATALOG_NODE_SIZE          8192u
#define ATTR_NODE_SIZE             8192u
#define EXTENTS_NODE_SIZE          4096u

#define K_HFSPLUS_SIGWORD          0x482Bu
#define K_HFSX_SIGWORD             0x4858u
#define K_HFSPLUS_VERSION          0x0004u
#define K_HFSX_VERSION             0x0005u
#define K_HFSPLUS_MOUNT_VERSION    0x31302E30u

#define K_HFS_VOLUME_UNMOUNTED_MASK 0x00000100u
#define K_HFS_UNUSED_NODE_FIX_MASK  0x80000000u
#define DEFAULT_HFS_TIMESTAMP       0xDC000000u

#define K_HFS_ROOT_PARENT_ID       1u
#define K_HFS_ROOT_FOLDER_ID       2u
#define K_HFS_FIRST_USER_CNID      16u

#define K_HFSPLUS_FOLDER_RECORD        1
#define K_HFSPLUS_FILE_RECORD          2
#define K_HFSPLUS_FOLDER_THREAD_RECORD 3
#define K_HFSPLUS_FILE_THREAD_RECORD   4

#define K_HFS_THREAD_EXISTS_MASK       0x0002u
#define K_HFS_HAS_FOLDER_COUNT_MASK    0x0010u

#define K_SYMLINK_FILE_TYPE        0x736C6E6Bu /* 'slnk' */
#define K_SYMLINK_CREATOR          0x72686170u /* 'rhap' */

#define HFS_S_IFMT                 0170000u
#define HFS_S_IFDIR                0040000u
#define HFS_S_IFREG                0100000u
#define HFS_S_IFLNK                0120000u

#define K_BT_LEAF_NODE             (-1)
#define K_BT_INDEX_NODE            0
#define K_BT_HEADER_NODE           1
#define K_BT_MAP_NODE              2

#define K_BT_BIG_KEYS_MASK              0x00000002u
#define K_BT_VARIABLE_INDEX_KEYS_MASK   0x00000004u

#define K_HFS_CASE_FOLDING         0xCFu
#define K_HFS_BINARY_COMPARE       0xBCu

#define K_HFSPLUS_EXTENT_KEY_MAX_LEN  10u
#define K_HFSPLUS_CATALOG_KEY_MIN_LEN 6u
#define K_HFSPLUS_CATALOG_KEY_MAX_LEN 516u
#define K_HFSPLUS_ATTR_KEY_MAX_LEN    266u
#define K_BTREE_HEADER_USER_BYTES     128u

#define MBR_SIGNATURE              0xAA55u
#define MBR_TYPE_APPLE_HFS         0xAFu
#define MBR_PART_START_LBA         2048u

#define FRAGMENT_PARTS             10u
#define FRAGMENT_GAP_BLOCKS        1u

#define IO_BUF_SIZE                (1024u * 1024u)

/* -------------------------------------------------------------------------- */
/* Endian helpers                                                             */
/* -------------------------------------------------------------------------- */

static inline void put_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)(v & 0xFF);
}
static inline void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)(v & 0xFF);
}
static inline void put_be64(uint8_t *p, uint64_t v) {
    put_be32(p, (uint32_t)(v >> 32));
    put_be32(p + 4, (uint32_t)(v & 0xFFFFFFFFu));
}
static inline void put_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)(v >> 8);
}
static inline void put_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF); p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);  p[3] = (uint8_t)(v >> 24);
}
static inline uint16_t get_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static inline uint32_t get_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}
static inline uint16_t get_le16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static inline uint32_t get_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void die_msg(const char *msg) {
    fprintf(stderr, "hfs: %s\n", msg);
    exit(1);
}

static void *xmalloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) die_msg("out of memory");
    return p;
}
static void *xcalloc(size_t n, size_t sz) {
    void *p = calloc(n ? n : 1, sz ? sz : 1);
    if (!p) die_msg("out of memory");
    return p;
}
static void *xrealloc(void *ptr, size_t n) {
    void *p = realloc(ptr, n ? n : 1);
    if (!p) die_msg("out of memory");
    return p;
}
static char *xstrdup(const char *s) {
    size_t len = strlen(s);
    char *p = xmalloc(len + 1);
    memcpy(p, s, len + 1);
    return p;
}

/* -------------------------------------------------------------------------- */
/* HFS+ UTF-16BE NFD encoding & case folding                                  */
/* -------------------------------------------------------------------------- */

static inline bool is_apple_nfd_excluded(uint32_t cp) {
    return (cp >= 0x2000u && cp <= 0x2FFFu) ||
           (cp >= 0xF900u && cp <= 0xFAFFu) ||
           (cp >= 0x2F800u && cp <= 0x2FAFFu);
}

static inline uint16_t casefold_unit(uint16_t u) {
    if (u >= 0x0041u && u <= 0x005Au) return (uint16_t)(u + 0x20u);
    if ((u >= 0x00C0u && u <= 0x00D6u) || (u >= 0x00D8u && u <= 0x00DEu))
        return (uint16_t)(u + 0x20u);
    return u;
}

/* Decode one UTF-8 codepoint; returns bytes consumed (0 on end/invalid). */
static size_t utf8_next(const char *s, size_t len, uint32_t *out_cp) {
    if (len == 0) return 0;
    uint8_t c0 = (uint8_t)s[0];
    if (c0 < 0x80u) { *out_cp = c0; return 1; }
    if ((c0 & 0xE0u) == 0xC0u && len >= 2) {
        *out_cp = ((uint32_t)(c0 & 0x1Fu) << 6) | ((uint8_t)s[1] & 0x3Fu);
        return 2;
    }
    if ((c0 & 0xF0u) == 0xE0u && len >= 3) {
        *out_cp = ((uint32_t)(c0 & 0x0Fu) << 12) |
                  ((uint32_t)((uint8_t)s[1] & 0x3Fu) << 6) |
                  ((uint8_t)s[2] & 0x3Fu);
        return 3;
    }
    if ((c0 & 0xF8u) == 0xF0u && len >= 4) {
        *out_cp = ((uint32_t)(c0 & 0x07u) << 18) |
                  ((uint32_t)((uint8_t)s[1] & 0x3Fu) << 12) |
                  ((uint32_t)((uint8_t)s[2] & 0x3Fu) << 6) |
                  ((uint8_t)s[3] & 0x3Fu);
        return 4;
    }
    *out_cp = 0xFFFDu;
    return 1;
}

/* Encode POSIX name into HFS+ decomposed UTF-16 code units (max 255). */
static uint16_t encode_hfs_unistr255(const char *name, uint16_t out[255]) {
    size_t len = strlen(name);
    if (len == 0) return 0;

    /* Fast path: pure ASCII (99.99% of filenames in a Darwin sysroot) */
    bool ascii = true;
    for (size_t i = 0; i < len; i++) {
        if ((uint8_t)name[i] >= 0x80u) { ascii = false; break; }
    }
    if (ascii) {
        if (len > 255) {
            fprintf(stderr, "hfs: HFS+ filename exceeds 255 UTF-16 units: '%s'\n", name);
            exit(1);
        }
        for (size_t i = 0; i < len; i++) {
            out[i] = (name[i] == ':') ? (uint16_t)'/' : (uint16_t)(uint8_t)name[i];
        }
        return (uint16_t)len;
    }

    /* Non-ASCII path: per-codepoint Apple NFD exclusion matching hfs.py */
    uint16_t count = 0;
    size_t pos = 0;
    while (pos < len) {
        uint32_t cp = 0;
        size_t adv = utf8_next(name + pos, len - pos, &cp);
        if (cp == ':') cp = '/';
        if (cp < 0x80u) {
            if (count >= 255) goto too_long;
            out[count++] = (uint16_t)cp;
        } else if (is_apple_nfd_excluded(cp)) {
            if (cp <= 0xFFFFu) {
                if (count >= 255) goto too_long;
                out[count++] = (uint16_t)cp;
            } else {
                if (count + 2 > 255) goto too_long;
                uint32_t v = cp - 0x10000u;
                out[count++] = (uint16_t)(0xD800u | (v >> 10));
                out[count++] = (uint16_t)(0xDC00u | (v & 0x3FFu));
            }
        } else {
#ifdef __APPLE__
            UniChar ubuf[2];
            CFIndex ulen = 0;
            if (cp <= 0xFFFFu) {
                ubuf[0] = (UniChar)cp; ulen = 1;
            } else {
                uint32_t v = cp - 0x10000u;
                ubuf[0] = (UniChar)(0xD800u | (v >> 10));
                ubuf[1] = (UniChar)(0xDC00u | (v & 0x3FFu));
                ulen = 2;
            }
            CFMutableStringRef s = CFStringCreateMutable(kCFAllocatorDefault, 0);
            CFStringAppendCharacters(s, ubuf, ulen);
            CFStringNormalize(s, kCFStringNormalizationFormD);
            CFIndex n = CFStringGetLength(s);
            if ((size_t)count + (size_t)n > 255) {
                CFRelease(s);
                goto too_long;
            }
            CFStringGetCharacters(s, CFRangeMake(0, n), (UniChar *)(out + count));
            count = (uint16_t)(count + n);
            CFRelease(s);
#else
            if (cp <= 0xFFFFu) {
                if (count >= 255) goto too_long;
                out[count++] = (uint16_t)cp;
            } else {
                if (count + 2 > 255) goto too_long;
                uint32_t v = cp - 0x10000u;
                out[count++] = (uint16_t)(0xD800u | (v >> 10));
                out[count++] = (uint16_t)(0xDC00u | (v & 0x3FFu));
            }
#endif
        }
        pos += adv;
    }
    return count;

too_long:
    fprintf(stderr, "hfs: HFS+ filename exceeds 255 UTF-16 units: '%s'\n", name);
    exit(1);
}

/* -------------------------------------------------------------------------- */
/* Staged tree structures                                                     */
/* -------------------------------------------------------------------------- */

typedef struct {
    uint32_t start_block;
    uint32_t block_count;
} Extent;

typedef struct StagedEntry {
    char *host_path;       /* NULL for root or symlinks */
    char *name;
    bool is_dir;
    bool is_symlink;
    uint16_t mode;
    uint32_t uid;
    uint32_t gid;
    uint64_t logical_size;
    uint8_t *inline_data;  /* symlink target bytes only (tiny) */
    uint32_t cnid;
    uint32_t parent_cnid;
    uint32_t valence;
    uint32_t folder_count;
    uint32_t block_count;
    Extent *extents;
    size_t extent_count;
    uint16_t unistr_len;
    uint16_t unistr[255];
} StagedEntry;

typedef struct {
    StagedEntry **items;
    size_t len;
    size_t cap;
} EntryVec;

static void evec_push(EntryVec *v, StagedEntry *e) {
    if (v->len == v->cap) {
        v->cap = v->cap ? v->cap * 2 : 256;
        v->items = xrealloc(v->items, v->cap * sizeof(StagedEntry *));
    }
    v->items[v->len++] = e;
}

static int cmp_cstr(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

typedef struct {
    char *rel;
    uint32_t uid;
    uint32_t gid;
} OwnerOverride;

static OwnerOverride *g_owner_map = NULL;
static size_t g_owner_count = 0;
static const char *g_owner_root = NULL;

static void load_owners_file(const char *path) {
    FILE *fp = fopen(path, "r");
    if (!fp) die_msg("cannot read --owners-file");
    char line[PATH_MAX + 64];
    while (fgets(line, sizeof(line), fp)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\r' || *p == '\0') continue;
        char *end = NULL;
        unsigned long uid = strtoul(p, &end, 10);
        if (end == p) die_msg("invalid owners line");
        p = end;
        while (*p == ' ' || *p == '\t') p++;
        unsigned long gid = strtoul(p, &end, 10);
        if (end == p) die_msg("invalid owners line");
        p = end;
        while (*p == ' ' || *p == '\t') p++;
        size_t n = strlen(p);
        while (n > 0 && (p[n-1] == '\n' || p[n-1] == '\r')) p[--n] = '\0';
        while (*p == '/') p++;
        if (!*p) die_msg("invalid owners line path");
        g_owner_map = xrealloc(g_owner_map, (g_owner_count + 1) * sizeof(*g_owner_map));
        g_owner_map[g_owner_count].rel = xstrdup(p);
        g_owner_map[g_owner_count].uid = (uint32_t)uid;
        g_owner_map[g_owner_count].gid = (uint32_t)gid;
        g_owner_count++;
    }
    fclose(fp);
}

static void owner_override_for(const char *rel, uint32_t *uid, uint32_t *gid) {
    if (!rel || !g_owner_count) return;
    for (size_t i = 0; i < g_owner_count; i++) {
        if (strcmp(g_owner_map[i].rel, rel) == 0) {
            *uid = g_owner_map[i].uid;
            *gid = g_owner_map[i].gid;
            return;
        }
    }
}

static void walk_dir(const char *host_dir, StagedEntry *parent,
                     EntryVec *all_entries, uint32_t *next_cnid,
                     uint32_t uid, uint32_t gid) {
    DIR *dp = opendir(host_dir);
    if (!dp) {
        fprintf(stderr, "hfs: [Errno %d] %s: '%s'\n", errno, strerror(errno), host_dir);
        exit(1);
    }
    char **names = NULL;
    size_t nlen = 0, ncap = 0;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        if (nlen == ncap) {
            ncap = ncap ? ncap * 2 : 32;
            names = xrealloc(names, ncap * sizeof(char *));
        }
        names[nlen++] = xstrdup(de->d_name);
    }
    closedir(dp);

    if (nlen > 1)
        qsort(names, nlen, sizeof(char *), cmp_cstr);

    size_t dir_len = strlen(host_dir);
    for (size_t i = 0; i < nlen; i++) {
        const char *name = names[i];
        size_t nl = strlen(name);
        char *child_path = xmalloc(dir_len + 1 + nl + 1);
        memcpy(child_path, host_dir, dir_len);
        child_path[dir_len] = '/';
        memcpy(child_path + dir_len + 1, name, nl + 1);

        uint32_t entry_uid = uid;
        uint32_t entry_gid = gid;
        if (g_owner_root) {
            size_t rl = strlen(g_owner_root);
            if (strncmp(child_path, g_owner_root, rl) == 0) {
                const char *rel = child_path + rl;
                while (*rel == '/') rel++;
                owner_override_for(rel, &entry_uid, &entry_gid);
            }
        }

        struct stat st;
        if (lstat(child_path, &st) != 0) {
            fprintf(stderr, "hfs: [Errno %d] %s: '%s'\n", errno, strerror(errno), child_path);
            exit(1);
        }
        mode_t ftype = st.st_mode & S_IFMT;
        uint16_t imode = (uint16_t)(st.st_mode & 07777u);

        if (ftype == S_IFDIR) {
            StagedEntry *e = xcalloc(1, sizeof(StagedEntry));
            e->name = names[i];
            e->is_dir = true;
            e->mode = imode ? imode : 0755u;
            e->uid = entry_uid;
            e->gid = entry_gid;
            e->cnid = (*next_cnid)++;
            e->parent_cnid = parent->cnid;
            parent->valence++;
            parent->folder_count++;
            evec_push(all_entries, e);
            walk_dir(child_path, e, all_entries, next_cnid, uid, gid);
            free(child_path);
        } else if (ftype == S_IFLNK) {
            char linkbuf[PATH_MAX + 1];
            ssize_t r = readlink(child_path, linkbuf, sizeof(linkbuf) - 1);
            if (r < 0) {
                fprintf(stderr, "hfs: [Errno %d] %s: '%s'\n", errno, strerror(errno), child_path);
                exit(1);
            }
            StagedEntry *e = xcalloc(1, sizeof(StagedEntry));
            e->name = names[i];
            e->is_symlink = true;
            e->mode = imode;
            e->uid = entry_uid;
            e->gid = entry_gid;
            e->logical_size = (uint64_t)r;
            e->inline_data = xmalloc((size_t)r);
            memcpy(e->inline_data, linkbuf, (size_t)r);
            e->cnid = (*next_cnid)++;
            e->parent_cnid = parent->cnid;
            parent->valence++;
            evec_push(all_entries, e);
            free(child_path);
        } else if (ftype == S_IFREG) {
            if (access(child_path, R_OK) != 0) {
                fprintf(stderr, "hfs: [Errno %d] %s: '%s'\n", errno, strerror(errno), child_path);
                exit(1);
            }
            StagedEntry *e = xcalloc(1, sizeof(StagedEntry));
            e->host_path = child_path;
            e->name = names[i];
            e->mode = imode;
            e->uid = entry_uid;
            e->gid = entry_gid;
            e->logical_size = (uint64_t)st.st_size;
            e->cnid = (*next_cnid)++;
            e->parent_cnid = parent->cnid;
            parent->valence++;
            evec_push(all_entries, e);
        } else {
            /* Ignore FIFOs, sockets, device nodes */
            free(names[i]);
            free(child_path);
        }
    }
    free(names);
}

/* -------------------------------------------------------------------------- */
/* Packing helpers (exact binary layout from hfs.py)                          */
/* -------------------------------------------------------------------------- */

static void pack_bsd_info(uint8_t out[16], uint32_t uid, uint32_t gid, uint16_t file_mode) {
    put_be32(out + 0, uid);
    put_be32(out + 4, gid);
    out[8] = 0; /* adminFlags */
    out[9] = 0; /* ownerFlags */
    put_be16(out + 10, file_mode);
    put_be32(out + 12, 1u); /* special */
}

static void pack_fork_data(uint8_t out[80], uint64_t logical_size,
                           uint32_t clump_size, uint32_t total_blocks,
                           const Extent *extents, size_t extent_count) {
    memset(out, 0, 80);
    put_be64(out + 0, logical_size);
    put_be32(out + 8, clump_size);
    put_be32(out + 12, total_blocks);
    size_t n = extent_count < 8 ? extent_count : 8;
    for (size_t i = 0; i < n; i++) {
        put_be32(out + 16 + i * 8, extents[i].start_block);
        put_be32(out + 16 + i * 8 + 4, extents[i].block_count);
    }
}

static void pack_catalog_folder(uint8_t out[88], const StagedEntry *e,
                                uint32_t timestamp, bool case_sensitive) {
    memset(out, 0, 88);
    put_be16(out + 0, (uint16_t)K_HFSPLUS_FOLDER_RECORD);
    put_be16(out + 2, case_sensitive ? K_HFS_HAS_FOLDER_COUNT_MASK : 0u);
    put_be32(out + 4, e->valence);
    put_be32(out + 8, e->cnid);
    put_be32(out + 12, timestamp);
    put_be32(out + 16, timestamp);
    put_be32(out + 20, timestamp);
    put_be32(out + 24, timestamp);
    put_be32(out + 28, 0u); /* backupDate */
    pack_bsd_info(out + 32, e->uid, e->gid, (uint16_t)((e->mode & 07777u) | HFS_S_IFDIR));
    /* userInfo (16), finderInfo (16), textEncoding (4) already 0 */
    put_be32(out + 84, case_sensitive ? e->folder_count : 0u);
}

static void pack_catalog_file(uint8_t out[248], const StagedEntry *e, uint32_t timestamp) {
    memset(out, 0, 248);
    put_be16(out + 0, (uint16_t)K_HFSPLUS_FILE_RECORD);
    put_be16(out + 2, K_HFS_THREAD_EXISTS_MASK);
    put_be32(out + 4, 0u);
    put_be32(out + 8, e->cnid);
    put_be32(out + 12, timestamp);
    put_be32(out + 16, timestamp);
    put_be32(out + 20, timestamp);
    put_be32(out + 24, timestamp);
    put_be32(out + 28, 0u);
    uint16_t fmode = e->is_symlink
        ? (uint16_t)((e->mode & 07777u) | HFS_S_IFLNK)
        : (uint16_t)((e->mode & 07777u) | HFS_S_IFREG);
    pack_bsd_info(out + 32, e->uid, e->gid, fmode);
    if (e->is_symlink) {
        put_be32(out + 48, K_SYMLINK_FILE_TYPE);
        put_be32(out + 52, K_SYMLINK_CREATOR);
    }
    uint32_t total_blocks = 0;
    for (size_t i = 0; i < e->extent_count; i++) total_blocks += e->extents[i].block_count;
    pack_fork_data(out + 88, e->logical_size, 0u, total_blocks, e->extents, e->extent_count);
    /* rsrcFork at out+168..247 is already 0 */
}

/* -------------------------------------------------------------------------- */
/* B-tree builder (generic for catalog, extents-overflow, and attributes)     */
/* -------------------------------------------------------------------------- */

typedef struct {
    uint8_t *key;
    uint32_t key_len;
    uint8_t *val;
    uint32_t val_len;
    /* Sort metadata for catalog items */
    uint32_t sort_parent;
    uint16_t sort_ulen;
    const uint16_t *sort_units;
    const StagedEntry *entry;
    bool is_thread;
} BTItem;

static bool g_sort_case_sensitive = true;

static int cmp_cat_item(const void *pa, const void *pb) {
    const BTItem *a = (const BTItem *)pa;
    const BTItem *b = (const BTItem *)pb;
    if (a->sort_parent != b->sort_parent)
        return (a->sort_parent < b->sort_parent) ? -1 : 1;
    uint16_t min_len = a->sort_ulen < b->sort_ulen ? a->sort_ulen : b->sort_ulen;
    for (uint16_t i = 0; i < min_len; i++) {
        uint16_t ua = a->sort_units[i];
        uint16_t ub = b->sort_units[i];
        if (!g_sort_case_sensitive) {
            ua = casefold_unit(ua);
            ub = casefold_unit(ub);
        }
        if (ua != ub) return (ua < ub) ? -1 : 1;
    }
    if (a->sort_ulen != b->sort_ulen)
        return (a->sort_ulen < b->sort_ulen) ? -1 : 1;
    return 0;
}

static int cmp_raw_key(const void *pa, const void *pb) {
    const BTItem *a = (const BTItem *)pa;
    const BTItem *b = (const BTItem *)pb;
    uint32_t m = a->key_len < b->key_len ? a->key_len : b->key_len;
    int c = memcmp(a->key, b->key, m);
    if (c != 0) return c;
    if (a->key_len != b->key_len) return a->key_len < b->key_len ? -1 : 1;
    return 0;
}

static void mark_bitmap_bits(uint8_t *bmp, uint32_t start_bit, uint32_t count) {
    for (uint32_t b = start_bit; b < start_bit + count; b++) {
        bmp[b >> 3] |= (uint8_t)(1u << (7u - (b & 7u)));
    }
}

typedef struct {
    const uint8_t *data;
    uint32_t len;
} Slice;

static void pack_btree_node(uint8_t *buf, int8_t kind, uint8_t height,
                            const Slice *recs, uint16_t num_records,
                            uint32_t node_size, uint32_t flink, uint32_t blink) {
    memset(buf, 0, node_size);
    put_be32(buf + 0, flink);
    put_be32(buf + 4, blink);
    buf[8] = (uint8_t)kind;
    buf[9] = height;
    put_be16(buf + 10, num_records);
    put_be16(buf + 12, 0u);

    uint32_t offset = 14u;
    put_be16(buf + node_size - 2u, (uint16_t)offset);
    for (uint16_t i = 0; i < num_records; i++) {
        uint32_t rlen = recs[i].len;
        memcpy(buf + offset, recs[i].data, rlen);
        offset += rlen;
        if (offset & 1u) { buf[offset++] = 0; }
        put_be16(buf + node_size - 2u * (uint32_t)(i + 2u), (uint16_t)offset);
    }
    uint32_t table_start = node_size - 2u * ((uint32_t)num_records + 1u);
    if (offset > table_start) die_msg("B-tree node overflow");
}

typedef struct {
    uint32_t start;
    uint32_t count;
} GroupSpan;

typedef struct {
    const uint8_t *first_key;
    uint32_t first_key_len;
    uint32_t child_node;
} IndexEntry;

static uint8_t *build_btree(const BTItem *leaf_items, size_t n_leaves,
                            uint32_t node_size, uint16_t max_key_length,
                            uint8_t key_compare_type, uint32_t attributes,
                            uint32_t clump_size, uint32_t min_total_nodes,
                            size_t *out_bytes) {
    uint16_t tree_depth = 0;
    uint32_t root_node = 0, first_leaf = 0, last_leaf = 0;
    uint32_t leaf_records = (uint32_t)n_leaves;
    uint32_t total_nodes = 0;
    uint8_t *internal_buf = NULL;
    uint32_t n_internal = 0;

    if (n_leaves == 0) {
        total_nodes = min_total_nodes > 2u ? min_total_nodes : 2u;
    } else {
        if (leaf_items == NULL)
            die_msg("missing leaf items");
        /* 1. Group leaf items into leaf nodes */
        GroupSpan *lgroups = NULL;
        size_t n_lg = 0, cap_lg = 0;
        uint32_t g_start = 0, g_cnt = 0;
        uint32_t cur_bytes = 14u + 2u;
        for (size_t i = 0; i < n_leaves; i++) {
            uint32_t rlen = leaf_items[i].key_len + leaf_items[i].val_len;
            if (rlen & 1u) rlen++;
            uint32_t needed = rlen + 2u;
            if (g_cnt > 0 && cur_bytes + needed > node_size) {
                if (n_lg == cap_lg) {
                    cap_lg = cap_lg ? cap_lg * 2 : 64;
                    lgroups = xrealloc(lgroups, cap_lg * sizeof(GroupSpan));
                }
                lgroups[n_lg++] = (GroupSpan){g_start, g_cnt};
                g_start = (uint32_t)i;
                g_cnt = 0;
                cur_bytes = 14u + 2u;
            }
            g_cnt++;
            cur_bytes += needed;
        }
        if (g_cnt > 0) {
            if (n_lg == cap_lg) {
                cap_lg = cap_lg ? cap_lg * 2 : 64;
                lgroups = xrealloc(lgroups, cap_lg * sizeof(GroupSpan));
            }
            lgroups[n_lg++] = (GroupSpan){g_start, g_cnt};
        }

        /* Pre-compute how many internal nodes across all levels */
        /* Build leaf nodes into a growing buffer */
        uint32_t cap_nodes = (uint32_t)(n_lg * 2 + 16);
        internal_buf = xcalloc(cap_nodes, node_size);
        n_internal = (uint32_t)n_lg;
        first_leaf = 1u;
        last_leaf = (uint32_t)n_lg;

        uint8_t *rec_scratch = xmalloc(node_size);
        for (size_t gi = 0; gi < n_lg; gi++) {
            uint32_t node_num = (uint32_t)(gi + 1u);
            uint32_t flink = (gi + 1 < n_lg) ? (node_num + 1u) : 0u;
            uint32_t blink = (gi > 0) ? (node_num - 1u) : 0u;
            uint8_t *nbuf = internal_buf + gi * node_size;
            put_be32(nbuf + 0, flink);
            put_be32(nbuf + 4, blink);
            nbuf[8] = (uint8_t)K_BT_LEAF_NODE;
            nbuf[9] = 1u;
            put_be16(nbuf + 10, (uint16_t)lgroups[gi].count);
            put_be16(nbuf + 12, 0u);
            uint32_t off = 14u;
            put_be16(nbuf + node_size - 2u, (uint16_t)off);
            for (uint32_t j = 0; j < lgroups[gi].count; j++) {
                const BTItem *it = &leaf_items[lgroups[gi].start + j];
                memcpy(nbuf + off, it->key, it->key_len);
                off += it->key_len;
                memcpy(nbuf + off, it->val, it->val_len);
                off += it->val_len;
                if (off & 1u) nbuf[off++] = 0;
                put_be16(nbuf + node_size - 2u * (j + 2u), (uint16_t)off);
            }
        }
        free(rec_scratch);

        /* Build index levels */
        size_t n_cur = n_lg;
        IndexEntry *cur_lvl = xmalloc(n_cur * sizeof(IndexEntry));
        for (size_t gi = 0; gi < n_lg; gi++) {
            const BTItem *first = &leaf_items[lgroups[gi].start];
            cur_lvl[gi] = (IndexEntry){first->key, first->key_len, (uint32_t)(gi + 1u)};
        }
        free(lgroups);

        uint8_t height = 1;
        while (n_cur > 1) {
            height++;
            GroupSpan *igroups = NULL;
            size_t n_ig = 0, cap_ig = 0;
            uint32_t ig_start = 0, ig_cnt = 0;
            uint32_t ibytes = 14u + 2u;
            for (size_t i = 0; i < n_cur; i++) {
                uint32_t rlen = cur_lvl[i].first_key_len + 4u;
                if (rlen & 1u) rlen++;
                uint32_t needed = rlen + 2u;
                if (ig_cnt > 0 && ibytes + needed > node_size) {
                    if (n_ig == cap_ig) {
                        cap_ig = cap_ig ? cap_ig * 2 : 16;
                        igroups = xrealloc(igroups, cap_ig * sizeof(GroupSpan));
                    }
                    igroups[n_ig++] = (GroupSpan){ig_start, ig_cnt};
                    ig_start = (uint32_t)i;
                    ig_cnt = 0;
                    ibytes = 14u + 2u;
                }
                ig_cnt++;
                ibytes += needed;
            }
            if (ig_cnt > 0) {
                if (n_ig == cap_ig) {
                    cap_ig = cap_ig ? cap_ig * 2 : 16;
                    igroups = xrealloc(igroups, cap_ig * sizeof(GroupSpan));
                }
                igroups[n_ig++] = (GroupSpan){ig_start, ig_cnt};
            }

            while (n_internal + n_ig > cap_nodes) {
                cap_nodes *= 2;
                internal_buf = xrealloc(internal_buf, (size_t)cap_nodes * node_size);
            }
            uint32_t base_node_num = 1u + n_internal;
            IndexEntry *next_lvl = xmalloc(n_ig * sizeof(IndexEntry));

            for (size_t gi = 0; gi < n_ig; gi++) {
                uint32_t node_num = base_node_num + (uint32_t)gi;
                uint32_t flink = (gi + 1 < n_ig) ? (node_num + 1u) : 0u;
                uint32_t blink = (gi > 0) ? (node_num - 1u) : 0u;
                uint8_t *nbuf = internal_buf + (size_t)(n_internal + gi) * node_size;
                memset(nbuf, 0, node_size);
                put_be32(nbuf + 0, flink);
                put_be32(nbuf + 4, blink);
                nbuf[8] = (uint8_t)K_BT_INDEX_NODE;
                nbuf[9] = height;
                put_be16(nbuf + 10, (uint16_t)igroups[gi].count);
                put_be16(nbuf + 12, 0u);
                uint32_t off = 14u;
                put_be16(nbuf + node_size - 2u, (uint16_t)off);
                for (uint32_t j = 0; j < igroups[gi].count; j++) {
                    const IndexEntry *ie = &cur_lvl[igroups[gi].start + j];
                    memcpy(nbuf + off, ie->first_key, ie->first_key_len);
                    off += ie->first_key_len;
                    put_be32(nbuf + off, ie->child_node);
                    off += 4u;
                    if (off & 1u) nbuf[off++] = 0;
                    put_be16(nbuf + node_size - 2u * (j + 2u), (uint16_t)off);
                }
                next_lvl[gi] = (IndexEntry){
                    cur_lvl[igroups[gi].start].first_key,
                    cur_lvl[igroups[gi].start].first_key_len,
                    node_num
                };
            }
            n_internal += (uint32_t)n_ig;
            free(igroups);
            free(cur_lvl);
            cur_lvl = next_lvl;
            n_cur = n_ig;
        }
        tree_depth = height;
        root_node = cur_lvl[0].child_node;
        free(cur_lvl);

        uint32_t want = 1u + n_internal + 8u;
        total_nodes = want > min_total_nodes ? want : min_total_nodes;
    }

    uint32_t header_map_bytes = node_size - 14u - 106u - K_BTREE_HEADER_USER_BYTES - 8u;
    uint32_t header_map_bits = header_map_bytes * 8u;
    uint32_t map_node_bytes = node_size - 14u - 4u - 2u;
    uint32_t map_node_bits = map_node_bytes * 8u;

    uint32_t map_nodes_count = 0;
    if (total_nodes > header_map_bits) {
        map_nodes_count = (total_nodes - header_map_bits + map_node_bits - 1u) / map_node_bits;
    }
    uint32_t used_nodes = 1u + n_internal + map_nodes_count;
    if (used_nodes > total_nodes) {
        total_nodes = used_nodes + 8u;
        if (total_nodes > header_map_bits) {
            map_nodes_count = (total_nodes - header_map_bits + map_node_bits - 1u) / map_node_bits;
            used_nodes = 1u + n_internal + map_nodes_count;
        }
    }
    uint32_t free_nodes = total_nodes - used_nodes;

    uint8_t bt_hdr[106];
    memset(bt_hdr, 0, sizeof(bt_hdr));
    put_be16(bt_hdr + 0, tree_depth);
    put_be32(bt_hdr + 2, root_node);
    put_be32(bt_hdr + 6, leaf_records);
    put_be32(bt_hdr + 10, first_leaf);
    put_be32(bt_hdr + 14, last_leaf);
    put_be16(bt_hdr + 18, (uint16_t)node_size);
    put_be16(bt_hdr + 20, max_key_length);
    put_be32(bt_hdr + 22, total_nodes);
    put_be32(bt_hdr + 26, free_nodes);
    put_be16(bt_hdr + 30, 0u);
    put_be32(bt_hdr + 32, clump_size);
    bt_hdr[36] = 0u;
    bt_hdr[37] = key_compare_type;
    put_be32(bt_hdr + 38, attributes);

    size_t full_map_bytes = header_map_bytes + (size_t)map_nodes_count * map_node_bytes;
    uint8_t *node_bitmap = xcalloc(1, full_map_bytes);
    mark_bitmap_bits(node_bitmap, 0u, used_nodes);

    uint32_t first_map_node_num = map_nodes_count > 0 ? (1u + n_internal) : 0u;
    uint8_t user_bytes[K_BTREE_HEADER_USER_BYTES];
    memset(user_bytes, 0, sizeof(user_bytes));

    size_t total_bytes = (size_t)total_nodes * node_size;
    uint8_t *out = xcalloc(1, total_bytes);

    Slice hrecs[3] = {
        {bt_hdr, 106u},
        {user_bytes, K_BTREE_HEADER_USER_BYTES},
        {node_bitmap, header_map_bytes}
    };
    pack_btree_node(out, K_BT_HEADER_NODE, 0u, hrecs, 3u, node_size, first_map_node_num, 0u);

    if (n_internal > 0) {
        memcpy(out + node_size, internal_buf, (size_t)n_internal * node_size);
    }
    for (uint32_t i = 0; i < map_nodes_count; i++) {
        uint32_t this_num = first_map_node_num + i;
        uint32_t next_map = (i + 1u < map_nodes_count) ? (this_num + 1u) : 0u;
        Slice mrec = {node_bitmap + header_map_bytes + (size_t)i * map_node_bytes, map_node_bytes};
        pack_btree_node(out + (size_t)this_num * node_size, K_BT_MAP_NODE, 0u,
                        &mrec, 1u, node_size, next_map, 0u);
    }

    free(node_bitmap);
    free(internal_buf);
    *out_bytes = total_bytes;
    return out;
}

/* -------------------------------------------------------------------------- */
/* Fragmentation helper                                                       */
/* -------------------------------------------------------------------------- */

static size_t fragment_part_sizes(uint32_t block_count, int min_blocks, uint32_t out[FRAGMENT_PARTS]) {
    if (min_blocks > 0 && block_count >= (uint32_t)(min_blocks > (int)FRAGMENT_PARTS ? min_blocks : (int)FRAGMENT_PARTS)) {
        uint32_t base = block_count / FRAGMENT_PARTS;
        uint32_t rem = block_count % FRAGMENT_PARTS;
        for (uint32_t i = 0; i < FRAGMENT_PARTS; i++) {
            out[i] = base + (i < rem ? 1u : 0u);
        }
        return FRAGMENT_PARTS;
    }
    out[0] = block_count;
    return 1;
}

/* -------------------------------------------------------------------------- */
/* Buffered writer                                                            */
/* -------------------------------------------------------------------------- */

typedef struct {
    int fd;
    uint8_t *buf;
    size_t pos;
    uint64_t written;
} BufWriter;

static void bw_init(BufWriter *w, int fd) {
    w->fd = fd;
    w->buf = xmalloc(IO_BUF_SIZE);
    w->pos = 0;
    w->written = 0;
}

static void bw_flush(BufWriter *w) {
    size_t off = 0;
    while (off < w->pos) {
        ssize_t n = write(w->fd, w->buf + off, w->pos - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            fprintf(stderr, "hfs: write failed: %s\n", strerror(errno));
            exit(1);
        }
        off += (size_t)n;
    }
    w->pos = 0;
}

static void bw_write(BufWriter *w, const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    w->written += len;
    while (len > 0) {
        if (w->pos == 0 && len >= IO_BUF_SIZE) {
            ssize_t n = write(w->fd, p, len);
            if (n < 0) {
                if (errno == EINTR) continue;
                fprintf(stderr, "hfs: write failed: %s\n", strerror(errno));
                exit(1);
            }
            p += (size_t)n;
            len -= (size_t)n;
            continue;
        }
        size_t avail = IO_BUF_SIZE - w->pos;
        size_t chunk = len < avail ? len : avail;
        memcpy(w->buf + w->pos, p, chunk);
        w->pos += chunk;
        p += chunk;
        len -= chunk;
        if (w->pos == IO_BUF_SIZE) bw_flush(w);
    }
}

static void bw_write_zeros(BufWriter *w, uint64_t count) {
    static uint8_t zeros[65536];
    while (count > 0) {
        size_t chunk = count > sizeof(zeros) ? sizeof(zeros) : (size_t)count;
        bw_write(w, zeros, chunk);
        count -= chunk;
    }
}

static void bw_close(BufWriter *w) {
    bw_flush(w);
    free(w->buf);
    if (close(w->fd) != 0) {
        fprintf(stderr, "hfs: close failed: %s\n", strerror(errno));
        exit(1);
    }
}

static void build_mbr_sector(uint8_t mbr[SECTOR_SIZE], uint32_t part_start_lba, uint32_t part_sectors) {
    memset(mbr, 0, SECTOR_SIZE);
    uint8_t *e = mbr + 446;
    e[0] = 0x80u; /* bootable */
    e[1] = 0xFEu; e[2] = 0xFFu; e[3] = 0xFFu;
    e[4] = MBR_TYPE_APPLE_HFS;
    e[5] = 0xFEu; e[6] = 0xFFu; e[7] = 0xFFu;
    put_le32(e + 8, part_start_lba);
    put_le32(e + 12, part_sectors);
    put_le16(mbr + 510, MBR_SIGNATURE);
}

/* -------------------------------------------------------------------------- */
/* Ensure parent dirs for output (matches hfs.py)                             */
/* -------------------------------------------------------------------------- */

static void mkdir_parents(const char *path) {
    char *copy = xstrdup(path);
    for (char *p = copy + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(copy, 0755);
            *p = '/';
        }
    }
    free(copy);
}

/* -------------------------------------------------------------------------- */
/* Subcommand: build                                                          */
/* -------------------------------------------------------------------------- */

static int cmd_build(int argc, char **argv) {
    const char *out_path = NULL;
    const char *root_dir = NULL;
    const char *label = "ravynOS";
    const char *partition = "mbr";
    bool has_size = false;
    int64_t size_arg = 0;
    int64_t free_mb = 16;
    bool case_sensitive = true;
    int force_fragments = 0;
    const char *owners_file = NULL;

    for (int i = 0; i < argc; i++) {
        if ((strcmp(argv[i], "-o") == 0 || strcmp(argv[i], "--output") == 0) && i + 1 < argc) {
            out_path = argv[++i];
        } else if (strcmp(argv[i], "--root") == 0 && i + 1 < argc) {
            root_dir = argv[++i];
        } else if (strcmp(argv[i], "--label") == 0 && i + 1 < argc) {
            label = argv[++i];
        } else if (strcmp(argv[i], "--partition") == 0 && i + 1 < argc) {
            partition = argv[++i];
        } else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) {
            has_size = true;
            size_arg = strtoll(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--free-mb") == 0 && i + 1 < argc) {
            free_mb = strtoll(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--hfsplus") == 0) {
            case_sensitive = false;
        } else if (strcmp(argv[i], "--force-fragments") == 0 && i + 1 < argc) {
            force_fragments = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--owners-file") == 0 && i + 1 < argc) {
            owners_file = argv[++i];
        } else {
            fprintf(stderr, "hfs: unknown or incomplete option: %s\n", argv[i]);
            return 2;
        }
    }
    if (!out_path) die_msg("missing -o/--output");
    bool use_mbr = false;
    if (strcmp(partition, "mbr") == 0) use_mbr = true;
    else if (strcmp(partition, "none") != 0) die_msg("unsupported partition mode");

    const uint32_t block_size = DEFAULT_BLOCK_SIZE;
    int64_t vol_size_fixed = -1;
    if (has_size) {
        if (use_mbr) {
            int64_t overhead = (int64_t)MBR_PART_START_LBA * SECTOR_SIZE;
            if (size_arg <= overhead + (int64_t)block_size * 16)
                die_msg("image size too small for MBR + HFS+ volume");
            vol_size_fixed = size_arg - overhead;
        } else {
            vol_size_fixed = size_arg < 0 ? 0 : size_arg;
        }
    }

    /* 1. Collect staging tree (metadata only, streaming files later!) */
    EntryVec all = {0};
    StagedEntry *root = xcalloc(1, sizeof(StagedEntry));
    root->name = xstrdup(label);
    root->is_dir = true;
    root->mode = 0755u;
    root->cnid = K_HFS_ROOT_FOLDER_ID;
    root->parent_cnid = K_HFS_ROOT_PARENT_ID;
    evec_push(&all, root);

    uint32_t next_cnid = K_HFS_FIRST_USER_CNID;
    if (root_dir) {
        struct stat st_root;
        if (lstat(root_dir, &st_root) != 0 || !S_ISDIR(st_root.st_mode)) {
            fprintf(stderr, "hfs: staging root is not a directory: %s\n", root_dir);
            exit(1);
        }
        uint16_t rm = (uint16_t)(st_root.st_mode & 07777u);
        root->mode = rm ? rm : 0755u;
        g_owner_root = root_dir;
        if (owners_file) load_owners_file(owners_file);
        walk_dir(root_dir, root, &all, &next_cnid, 0u, 0u);
        g_owner_root = NULL;
    }

    /* Pre-encode UTF-16BE NFD names and count files/dirs/data blocks */
    uint32_t file_count = 0, dir_count = 0;
    uint64_t data_blocks_total = 0;
    uint64_t overflow_est = 0;
    for (size_t i = 0; i < all.len; i++) {
        StagedEntry *e = all.items[i];
        e->unistr_len = encode_hfs_unistr255(e->name, e->unistr);
        if (e->is_dir) {
            dir_count++;
        } else {
            file_count++;
            e->block_count = (uint32_t)((e->logical_size + block_size - 1u) / block_size);
            uint32_t parts[FRAGMENT_PARTS];
            size_t nparts = fragment_part_sizes(e->block_count, force_fragments, parts);
            data_blocks_total += e->block_count + (uint64_t)FRAGMENT_GAP_BLOCKS * (nparts - 1u);
            if (nparts > 8) overflow_est += (nparts - 8 + 7) / 8;
        }
    }

    /* 2. Build catalog items once, sort once! We'll patch file extents in-place after block assignment! */
    size_t n_cat = all.len * 2;
    BTItem *cat_items = xcalloc(n_cat, sizeof(BTItem));
    uint8_t *cat_arena = xmalloc(all.len * (520 + 256 + 12 + 520));
    uint8_t *ap = cat_arena;

    size_t ci = 0;
    for (size_t i = 0; i < all.len; i++) {
        StagedEntry *e = all.items[i];
        uint32_t klen = K_HFSPLUS_CATALOG_KEY_MIN_LEN + 2u * e->unistr_len;
        uint8_t *kb = ap; ap += 2u + klen;
        put_be16(kb + 0, (uint16_t)klen);
        put_be32(kb + 2, e->parent_cnid);
        put_be16(kb + 6, e->unistr_len);
        for (uint16_t u = 0; u < e->unistr_len; u++) put_be16(kb + 8 + u * 2u, e->unistr[u]);

        uint8_t *vb = ap;
        uint32_t vlen = e->is_dir ? 88u : 248u;
        ap += vlen;
        if (e->is_dir) pack_catalog_folder(vb, e, DEFAULT_HFS_TIMESTAMP, case_sensitive);
        else           pack_catalog_file(vb, e, DEFAULT_HFS_TIMESTAMP);

        cat_items[ci++] = (BTItem){kb, 2u + klen, vb, vlen, e->parent_cnid, e->unistr_len, e->unistr, e, false};

        /* Thread record */
        uint8_t *tk = ap; ap += 8u;
        put_be16(tk + 0, (uint16_t)K_HFSPLUS_CATALOG_KEY_MIN_LEN);
        put_be32(tk + 2, e->cnid);
        put_be16(tk + 6, 0u);

        uint32_t tvlen = 10u + 2u * e->unistr_len;
        uint8_t *tv = ap; ap += tvlen;
        put_be16(tv + 0, (uint16_t)(e->is_dir ? K_HFSPLUS_FOLDER_THREAD_RECORD : K_HFSPLUS_FILE_THREAD_RECORD));
        put_be16(tv + 2, 0u);
        put_be32(tv + 4, e->parent_cnid);
        put_be16(tv + 8, e->unistr_len);
        for (uint16_t u = 0; u < e->unistr_len; u++) put_be16(tv + 10 + u * 2u, e->unistr[u]);

        cat_items[ci++] = (BTItem){tk, 8u, tv, tvlen, e->cnid, 0u, NULL, e, true};
    }

    g_sort_case_sensitive = case_sensitive;
    qsort(cat_items, n_cat, sizeof(BTItem), cmp_cat_item);

    /* Check duplicate catalog keys */
    for (size_t i = 1; i < n_cat; i++) {
        if (cmp_cat_item(&cat_items[i - 1], &cat_items[i]) == 0)
            die_msg("duplicate catalog key");
    }

    /* Preliminary catalog B-tree to measure exact catalog_blocks */
    size_t prelim_cat_bytes = 0;
    uint8_t *prelim_cat = build_btree(
        cat_items, n_cat, CATALOG_NODE_SIZE, K_HFSPLUS_CATALOG_KEY_MAX_LEN,
        case_sensitive ? K_HFS_BINARY_COMPARE : K_HFS_CASE_FOLDING,
        K_BT_BIG_KEYS_MASK | K_BT_VARIABLE_INDEX_KEYS_MASK,
        CATALOG_NODE_SIZE * 8u, 8u, &prelim_cat_bytes);
    uint32_t catalog_blocks = (uint32_t)(prelim_cat_bytes / block_size);
    uint32_t prelim_nodes = (uint32_t)(prelim_cat_bytes / CATALOG_NODE_SIZE);
    free(prelim_cat);

    uint64_t extents_leaf_bytes = overflow_est * 76u;
    uint64_t extents_nodes_est = 1u + ((extents_leaf_bytes + EXTENTS_NODE_SIZE - 16u) / (EXTENTS_NODE_SIZE - 16u) > 1u
        ? (extents_leaf_bytes + EXTENTS_NODE_SIZE - 16u) / (EXTENTS_NODE_SIZE - 16u) : 1u) + 8u + 2u;
    uint32_t extents_blocks = (uint32_t)((extents_nodes_est * EXTENTS_NODE_SIZE + block_size - 1u) / block_size);
    if (extents_blocks < 8u) extents_blocks = 8u;
    uint32_t attr_blocks = 8u;

    uint64_t free_headroom_bytes = free_mb > 0 ? (uint64_t)free_mb * 1024u * 1024u : 0u;
    uint32_t headroom_blocks = (uint32_t)((free_headroom_bytes + block_size - 1u) / block_size);
    uint32_t bits_per_block = block_size * 8u;
    uint32_t total_blocks = 0, bitmap_blocks = 0;

    if (vol_size_fixed >= 0) {
        uint64_t aligned = ((uint64_t)vol_size_fixed + block_size - 1u) / block_size * block_size;
        total_blocks = (uint32_t)(aligned / block_size);
        bitmap_blocks = (total_blocks + bits_per_block - 1u) / bits_per_block;
    } else {
        uint64_t base_blocks = 2u + extents_blocks + attr_blocks + catalog_blocks +
                               data_blocks_total + (headroom_blocks > 16u ? headroom_blocks : 16u);
        bitmap_blocks = (uint32_t)((base_blocks + bits_per_block - 1u) / bits_per_block);
        total_blocks = (uint32_t)(base_blocks + bitmap_blocks);
        bitmap_blocks = (total_blocks + bits_per_block - 1u) / bits_per_block;
    }

    /* 3. Assign allocation blocks */
    uint32_t next_block = 1u;
    uint32_t alloc_start = next_block; next_block += bitmap_blocks;
    uint32_t ext_start   = next_block; next_block += extents_blocks;
    uint32_t attr_start  = next_block; next_block += attr_blocks;
    uint32_t cat_start   = next_block; next_block += catalog_blocks;

    for (size_t i = 0; i < all.len; i++) {
        StagedEntry *e = all.items[i];
        if (e->is_dir) continue;
        uint32_t parts[FRAGMENT_PARTS];
        size_t nparts = fragment_part_sizes(e->block_count, force_fragments, parts);
        if (e->block_count > 0) {
            e->extents = xcalloc(nparts, sizeof(Extent));
            for (size_t p = 0; p < nparts; p++) {
                if (parts[p] > 0) {
                    e->extents[e->extent_count++] = (Extent){next_block, parts[p]};
                    next_block += parts[p];
                }
                if (p + 1 < nparts) next_block += FRAGMENT_GAP_BLOCKS;
            }
        }
    }

    if (next_block >= total_blocks) {
        if (vol_size_fixed >= 0) {
            fprintf(stderr, "hfs: staged content requires %llu bytes, exceeding fixed size %lld\n",
                    (unsigned long long)(next_block + 1u) * block_size, (long long)vol_size_fixed);
            exit(1);
        }
        total_blocks = next_block + (headroom_blocks > 16u ? headroom_blocks : 16u) + 1u;
    }

    /* 4. Patch finalized extents into already-sorted catalog file records */
    for (size_t i = 0; i < n_cat; i++) {
        if (!cat_items[i].is_thread && !cat_items[i].entry->is_dir) {
            pack_catalog_file(cat_items[i].val, cat_items[i].entry, DEFAULT_HFS_TIMESTAMP);
        }
    }

    size_t cat_bytes_len = 0;
    uint8_t *cat_bytes = build_btree(
        cat_items, n_cat, CATALOG_NODE_SIZE, K_HFSPLUS_CATALOG_KEY_MAX_LEN,
        case_sensitive ? K_HFS_BINARY_COMPARE : K_HFS_CASE_FOLDING,
        K_BT_BIG_KEYS_MASK | K_BT_VARIABLE_INDEX_KEYS_MASK,
        catalog_blocks * block_size, prelim_nodes, &cat_bytes_len);

    /* Extents overflow B-tree */
    BTItem *ov_items = NULL;
    size_t n_ov = 0, cap_ov = 0;
    for (size_t i = 0; i < all.len; i++) {
        StagedEntry *e = all.items[i];
        if (e->is_dir || e->extent_count <= 8) continue;
        for (size_t cs = 8; cs < e->extent_count; cs += 8) {
            uint32_t fabn = 0;
            for (size_t j = 0; j < cs; j++) fabn += e->extents[j].block_count;
            uint8_t *ek = xcalloc(1, 12);
            put_be16(ek + 0, 10u);
            ek[2] = 0u; ek[3] = 0u;
            put_be32(ek + 4, e->cnid);
            put_be32(ek + 8, fabn);
            uint8_t *ev = xcalloc(1, 64);
            size_t cnt = e->extent_count - cs;
            if (cnt > 8) cnt = 8;
            for (size_t j = 0; j < cnt; j++) {
                put_be32(ev + j * 8, e->extents[cs + j].start_block);
                put_be32(ev + j * 8 + 4, e->extents[cs + j].block_count);
            }
            if (n_ov == cap_ov) {
                cap_ov = cap_ov ? cap_ov * 2 : 16;
                ov_items = xrealloc(ov_items, cap_ov * sizeof(BTItem));
            }
            ov_items[n_ov++] = (BTItem){ek, 12u, ev, 64u, 0, 0, NULL, NULL, false};
        }
    }
    if (n_ov > 1) qsort(ov_items, n_ov, sizeof(BTItem), cmp_raw_key);

    size_t ext_bytes_len = 0;
    uint8_t *ext_bytes = build_btree(
        ov_items, n_ov, EXTENTS_NODE_SIZE, K_HFSPLUS_EXTENT_KEY_MAX_LEN, 0u,
        K_BT_BIG_KEYS_MASK, extents_blocks * block_size,
        (extents_blocks * block_size) / EXTENTS_NODE_SIZE, &ext_bytes_len);

    size_t attr_bytes_len = 0;
    uint8_t *attr_bytes = build_btree(
        NULL, 0, ATTR_NODE_SIZE, K_HFSPLUS_ATTR_KEY_MAX_LEN, 0u,
        K_BT_BIG_KEYS_MASK | K_BT_VARIABLE_INDEX_KEYS_MASK,
        attr_blocks * block_size, (attr_blocks * block_size) / ATTR_NODE_SIZE, &attr_bytes_len);

    /* Allocation bitmap */
    size_t bmp_len = (size_t)bitmap_blocks * block_size;
    uint8_t *bmp = xcalloc(1, bmp_len);
    mark_bitmap_bits(bmp, 0u, 1u);
    mark_bitmap_bits(bmp, alloc_start, bitmap_blocks);
    mark_bitmap_bits(bmp, ext_start, extents_blocks);
    mark_bitmap_bits(bmp, attr_start, attr_blocks);
    mark_bitmap_bits(bmp, cat_start, catalog_blocks);
    uint32_t used_blocks = 1u + bitmap_blocks + extents_blocks + attr_blocks + catalog_blocks + 1u;
    for (size_t i = 0; i < all.len; i++) {
        StagedEntry *e = all.items[i];
        if (e->is_dir) continue;
        for (size_t j = 0; j < e->extent_count; j++) {
            mark_bitmap_bits(bmp, e->extents[j].start_block, e->extents[j].block_count);
            used_blocks += e->extents[j].block_count;
        }
    }
    mark_bitmap_bits(bmp, total_blocks - 1u, 1u);
    uint32_t free_blocks = total_blocks - used_blocks;

    uint32_t max_cnid = 2u;
    for (size_t i = 0; i < all.len; i++) {
        if (all.items[i]->cnid > max_cnid) max_cnid = all.items[i]->cnid;
    }
    uint32_t vh_next_cnid = max_cnid + 1u;
    if (vh_next_cnid < K_HFS_FIRST_USER_CNID) vh_next_cnid = K_HFS_FIRST_USER_CNID;

    /* VolumeHeader (512 bytes) */
    uint8_t vh[512];
    memset(vh, 0, sizeof(vh));
    put_be16(vh + 0, case_sensitive ? K_HFSX_SIGWORD : K_HFSPLUS_SIGWORD);
    put_be16(vh + 2, case_sensitive ? K_HFSX_VERSION : K_HFSPLUS_VERSION);
    put_be32(vh + 4, K_HFS_VOLUME_UNMOUNTED_MASK | K_HFS_UNUSED_NODE_FIX_MASK);
    put_be32(vh + 8, K_HFSPLUS_MOUNT_VERSION);
    put_be32(vh + 12, 0u);
    put_be32(vh + 16, DEFAULT_HFS_TIMESTAMP);
    put_be32(vh + 20, DEFAULT_HFS_TIMESTAMP);
    put_be32(vh + 24, 0u);
    put_be32(vh + 28, DEFAULT_HFS_TIMESTAMP);
    put_be32(vh + 32, file_count);
    put_be32(vh + 36, dir_count - 1u);
    put_be32(vh + 40, block_size);
    put_be32(vh + 44, total_blocks);
    put_be32(vh + 48, free_blocks);
    put_be32(vh + 52, next_block);
    put_be32(vh + 56, block_size * 4u);
    put_be32(vh + 60, block_size * 4u);
    put_be32(vh + 64, vh_next_cnid);
    put_be32(vh + 68, 1u);
    put_be64(vh + 72, 1u);
    memcpy(vh + 80 + 24, "RAVYNOS1", 8);

    Extent e_alloc = {alloc_start, bitmap_blocks};
    Extent e_ext   = {ext_start, extents_blocks};
    Extent e_cat   = {cat_start, catalog_blocks};
    Extent e_attr  = {attr_start, attr_blocks};
    pack_fork_data(vh + 112, (uint64_t)bitmap_blocks * block_size, bitmap_blocks * block_size, bitmap_blocks, &e_alloc, 1);
    pack_fork_data(vh + 192, (uint64_t)extents_blocks * block_size, extents_blocks * block_size, extents_blocks, &e_ext, 1);
    pack_fork_data(vh + 272, (uint64_t)catalog_blocks * block_size, catalog_blocks * block_size, catalog_blocks, &e_cat, 1);
    pack_fork_data(vh + 352, (uint64_t)attr_blocks * block_size, attr_blocks * block_size, attr_blocks, &e_attr, 1);
    /* startupFile at vh+432..511 is 0 */

    /* 5. Stream entire image sequentially to disk! */
    mkdir_parents(out_path);
    int out_fd = open(out_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out_fd < 0) {
        fprintf(stderr, "hfs: [Errno %d] %s: '%s'\n", errno, strerror(errno), out_path);
        exit(1);
    }
    BufWriter bw;
    bw_init(&bw, out_fd);

    uint64_t vol_bytes = (uint64_t)total_blocks * block_size;
    uint32_t part_sectors = (uint32_t)(vol_bytes / SECTOR_SIZE);

    if (use_mbr) {
        uint8_t mbr[SECTOR_SIZE];
        build_mbr_sector(mbr, MBR_PART_START_LBA, part_sectors);
        bw_write(&bw, mbr, SECTOR_SIZE);
        bw_write_zeros(&bw, (uint64_t)(MBR_PART_START_LBA - 1u) * SECTOR_SIZE);
    }

    /* Block 0: 1024B boot area + 512B VH + 2560B zero */
    bw_write_zeros(&bw, 1024u);
    bw_write(&bw, vh, 512u);
    bw_write_zeros(&bw, block_size - 1536u);

    /* Metadata files in exact block order */
    bw_write(&bw, bmp, bmp_len);
    bw_write(&bw, ext_bytes, ext_bytes_len);
    bw_write(&bw, attr_bytes, attr_bytes_len);
    bw_write(&bw, cat_bytes, cat_bytes_len);

    /* Stream regular files and symlinks directly into their extents */
    uint8_t *copy_buf = xmalloc(256u * 1024u);
    uint32_t cur_block = cat_start + catalog_blocks;
    for (size_t i = 0; i < all.len; i++) {
        StagedEntry *e = all.items[i];
        if (e->is_dir || e->extent_count == 0) continue;
        if (e->is_symlink) {
            uint64_t pos = 0;
            for (size_t j = 0; j < e->extent_count; j++) {
                if (e->extents[j].start_block > cur_block) {
                    bw_write_zeros(&bw, (uint64_t)(e->extents[j].start_block - cur_block) * block_size);
                    cur_block = e->extents[j].start_block;
                }
                uint64_t nbytes = (uint64_t)e->extents[j].block_count * block_size;
                uint64_t rem = e->logical_size > pos ? e->logical_size - pos : 0;
                uint64_t take = rem < nbytes ? rem : nbytes;
                if (take > 0) bw_write(&bw, e->inline_data + pos, (size_t)take);
                if (nbytes > take) bw_write_zeros(&bw, nbytes - take);
                pos += take;
                cur_block += e->extents[j].block_count;
            }
        } else {
            int fd = open(e->host_path, O_RDONLY);
            if (fd < 0) {
                fprintf(stderr, "hfs: [Errno %d] %s: '%s'\n", errno, strerror(errno), e->host_path);
                exit(1);
            }
            uint64_t pos = 0;
            for (size_t j = 0; j < e->extent_count; j++) {
                if (e->extents[j].start_block > cur_block) {
                    bw_write_zeros(&bw, (uint64_t)(e->extents[j].start_block - cur_block) * block_size);
                    cur_block = e->extents[j].start_block;
                }
                uint64_t nbytes = (uint64_t)e->extents[j].block_count * block_size;
                uint64_t rem = e->logical_size > pos ? e->logical_size - pos : 0;
                uint64_t want = rem < nbytes ? rem : nbytes;
                uint64_t got = 0;
                while (got < want) {
                    size_t chunk = (want - got) > (256u * 1024u) ? (256u * 1024u) : (size_t)(want - got);
                    ssize_t r = read(fd, copy_buf, chunk);
                    if (r < 0) {
                        if (errno == EINTR) continue;
                        fprintf(stderr, "hfs: read failed on '%s': %s\n", e->host_path, strerror(errno));
                        exit(1);
                    }
                    if (r == 0) {
                        fprintf(stderr, "hfs: unexpected EOF reading '%s' (got %llu of %llu bytes)\n",
                                e->host_path, (unsigned long long)(pos + got), (unsigned long long)e->logical_size);
                        exit(1);
                    }
                    bw_write(&bw, copy_buf, (size_t)r);
                    got += (uint64_t)r;
                }
                if (nbytes > got) bw_write_zeros(&bw, nbytes - got);
                pos += got;
                cur_block += e->extents[j].block_count;
            }
            close(fd);
        }
    }
    free(copy_buf);

    /* Free space up to Alternate VH (at vol_bytes - 1024): sparse seek avoids writing 64+ MiB of zeros */
    uint64_t written_vol = (uint64_t)cur_block * block_size;
    uint64_t alt_off = vol_bytes - 1024u;
    if (alt_off > written_vol) {
        bw_flush(&bw);
        uint64_t skip = alt_off - written_vol;
        if (lseek(bw.fd, (off_t)skip, SEEK_CUR) < 0) {
            bw_write_zeros(&bw, skip);
        } else {
            bw.written += skip;
        }
    }
    bw_write(&bw, vh, 512u);
    bw_write_zeros(&bw, 512u);

    uint64_t total_img_bytes = bw.written;
    bw_close(&bw);

    printf("hfs: wrote %s (%llu bytes, partition=%s, sectors=%u)\n",
           out_path, (unsigned long long)total_img_bytes, partition, part_sectors);

    /* Clean up */
    free(bmp); free(ext_bytes); free(attr_bytes); free(cat_bytes);
    free(cat_items); free(cat_arena);
    for (size_t i = 0; i < n_ov; i++) { free(ov_items[i].key); free(ov_items[i].val); }
    free(ov_items);
    for (size_t i = 0; i < all.len; i++) {
        free(all.items[i]->host_path);
        free(all.items[i]->name);
        free(all.items[i]->inline_data);
        free(all.items[i]->extents);
        free(all.items[i]);
    }
    free(all.items);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Subcommand: wrap-mbr (wrap a bare HFS+ volume with 1 MiB MBR 0xAF header)  */
/* -------------------------------------------------------------------------- */

static int cmd_wrap_mbr(int argc, char **argv) {
    const char *in_path = NULL;
    const char *out_path = NULL;
    for (int i = 0; i < argc; i++) {
        if ((strcmp(argv[i], "-o") == 0 || strcmp(argv[i], "--output") == 0) && i + 1 < argc) {
            out_path = argv[++i];
        } else if (!in_path) {
            in_path = argv[i];
        } else {
            die_msg("usage: mkhfs wrap-mbr <raw.hfs> -o <out.hfs.img>");
        }
    }
    if (!in_path || !out_path) die_msg("usage: mkhfs wrap-mbr <raw.hfs> -o <out.hfs.img>");

    struct stat st;
    if (stat(in_path, &st) != 0) die_msg("cannot stat input HFS volume");
    if (st.st_size < 16 * SECTOR_SIZE || (st.st_size % SECTOR_SIZE) != 0)
        die_msg("input HFS volume size must be a multiple of 512B");

    uint32_t part_sectors = (uint32_t)((uint64_t)st.st_size / SECTOR_SIZE);
    int in_fd = open(in_path, O_RDONLY);
    if (in_fd < 0) die_msg("cannot open input HFS volume");
    mkdir_parents(out_path);
    int out_fd = open(out_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out_fd < 0) die_msg("cannot open output image");

    BufWriter bw;
    bw_init(&bw, out_fd);
    uint8_t mbr[SECTOR_SIZE];
    build_mbr_sector(mbr, MBR_PART_START_LBA, part_sectors);
    bw_write(&bw, mbr, SECTOR_SIZE);
    bw_write_zeros(&bw, (uint64_t)(MBR_PART_START_LBA - 1u) * SECTOR_SIZE);

    uint8_t *buf = xmalloc(IO_BUF_SIZE);
    for (;;) {
        ssize_t r = read(in_fd, buf, IO_BUF_SIZE);
        if (r < 0) { if (errno == EINTR) continue; die_msg("read failed"); }
        if (r == 0) break;
        bw_write(&bw, buf, (size_t)r);
    }
    free(buf);
    close(in_fd);
    uint64_t total_bytes = bw.written;
    bw_close(&bw);

    printf("hfs: wrote %s (%llu bytes, partition=mbr, sectors=%u)\n",
           out_path, (unsigned long long)total_bytes, part_sectors);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Subcommand: verify (fast structural verification matching hfs.py verify)   */
/* -------------------------------------------------------------------------- */

static int cmd_verify(int argc, char **argv) {
    const char *img_path = NULL;
    bool has_slice = false;
    int slice_index = 0;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--slice") == 0 && i + 1 < argc) {
            has_slice = true;
            slice_index = atoi(argv[++i]);
        } else if (!img_path) {
            img_path = argv[i];
        } else {
            die_msg("usage: mkhfs verify <image> [--slice N]");
        }
    }
    if (!img_path) die_msg("usage: mkhfs verify <image> [--slice N]");

    int fd = open(img_path, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "hfs: [Errno %d] %s: '%s'\n", errno, strerror(errno), img_path);
        return 1;
    }
    struct stat st;
    if (fstat(fd, &st) != 0) die_msg("fstat failed");
    uint64_t fsize = (uint64_t)st.st_size;
    if (fsize < 16u * SECTOR_SIZE || (fsize % SECTOR_SIZE) != 0)
        die_msg("image size is too small or not a multiple of 512B");

    uint8_t head[2048];
    if (pread(fd, head, sizeof(head), 0) != sizeof(head)) die_msg("short read");

    uint64_t part_off = 0, part_size = fsize;
    bool has_mbr = false;
    uint16_t probe_sig = get_be16(head + 1024);

    if (has_slice) {
        if (probe_sig == K_HFSPLUS_SIGWORD || probe_sig == K_HFSX_SIGWORD)
            die_msg("slice_index given for a bare HFS+/HFSX volume");
        if (get_le16(head + 510) != MBR_SIGNATURE)
            die_msg("no valid 0xAA55 MBR on the multi-partition disk");
        if (slice_index < 0 || slice_index > 3) die_msg("slice_index must be in 0..3");
        const uint8_t *e = head + 446 + slice_index * 16;
        if (e[0] & 0x7Fu) die_msg("corrupt MBR bootid");
        if (e[4] != MBR_TYPE_APPLE_HFS) die_msg("expected MBR partition type 0xAF");
        uint32_t rel = get_le32(e + 8), num = get_le32(e + 12);
        if (rel == 0 || num == 0) die_msg("empty MBR partition");
        part_off = (uint64_t)rel * SECTOR_SIZE;
        part_size = (uint64_t)num * SECTOR_SIZE;
        if (part_off + part_size > fsize) die_msg("MBR partition extends past end of image");
        has_mbr = true;
    } else if (probe_sig != K_HFSPLUS_SIGWORD && probe_sig != K_HFSX_SIGWORD) {
        if (get_le16(head + 510) != MBR_SIGNATURE)
            die_msg("neither bare HFS+/HFSX nor valid 0xAA55 MBR");
        const uint8_t *e = head + 446;
        if (e[0] & 0x7Fu) die_msg("corrupt MBR bootid");
        if (e[4] != MBR_TYPE_APPLE_HFS) die_msg("expected MBR partition type 0xAF");
        uint32_t rel = get_le32(e + 8), num = get_le32(e + 12);
        if (rel == 0 || num == 0) die_msg("empty MBR partition");
        part_off = (uint64_t)rel * SECTOR_SIZE;
        part_size = (uint64_t)num * SECTOR_SIZE;
        if (part_off + part_size > fsize) die_msg("MBR partition extends past end of image");
        has_mbr = true;
    }

    uint8_t vh[512], alt_vh[512];
    if (pread(fd, vh, 512, (off_t)(part_off + 1024u)) != 512) die_msg("short read VH");
    if (pread(fd, alt_vh, 512, (off_t)(part_off + part_size - 1024u)) != 512) die_msg("short read AltVH");
    if (memcmp(vh, alt_vh, 512) != 0) die_msg("primary and alternate HFSPlusVolumeHeader differ");

    uint16_t sig = get_be16(vh + 0);
    uint16_t ver = get_be16(vh + 2);
    uint32_t attrs = get_be32(vh + 4);
    uint32_t jib = get_be32(vh + 12);
    uint32_t file_count = get_be32(vh + 32);
    uint32_t folder_count = get_be32(vh + 36);
    uint32_t block_size = get_be32(vh + 40);
    uint32_t total_blocks = get_be32(vh + 44);
    uint32_t free_blocks = get_be32(vh + 48);

    bool case_sensitive = false;
    if (sig == K_HFSX_SIGWORD) {
        if (ver != K_HFSX_VERSION) die_msg("invalid HFSX version");
        case_sensitive = true;
    } else if (sig == K_HFSPLUS_SIGWORD) {
        if (ver != K_HFSPLUS_VERSION) die_msg("invalid HFS+ version");
    } else {
        die_msg("unknown HFS signature");
    }
    if (jib == 0 && (attrs & K_HFS_VOLUME_UNMOUNTED_MASK) == 0)
        die_msg("non-journaled volume lacks kHFSVolumeUnmountedMask");
    if (block_size < 512u || (block_size & (block_size - 1u)) != 0)
        die_msg("invalid blockSize");
    if ((uint64_t)total_blocks * block_size != part_size)
        die_msg("totalBlocks * blockSize != partition byte size");

    /* Verify allocation bitmap free count */
    uint32_t alloc_sb = get_be32(vh + 112 + 16);
    uint32_t alloc_bc = get_be32(vh + 112 + 20);
    size_t bmp_bytes = (size_t)alloc_bc * block_size;
    if (bmp_bytes < ((uint64_t)total_blocks + 7u) / 8u)
        die_msg("allocation bitmap smaller than totalBlocks");
    uint8_t *bmp = xmalloc(bmp_bytes);
    if (pread(fd, bmp, bmp_bytes, (off_t)(part_off + (uint64_t)alloc_sb * block_size)) != (ssize_t)bmp_bytes)
        die_msg("short read allocation bitmap");
    uint32_t used_bits = 0;
    uint32_t full_bytes = total_blocks / 8u;
    for (uint32_t i = 0; i < full_bytes; i++) used_bits += (uint32_t)__builtin_popcount(bmp[i]);
    for (uint32_t b = full_bytes * 8u; b < total_blocks; b++) {
        if (bmp[b >> 3] & (1u << (7u - (b & 7u)))) used_bits++;
    }
    free(bmp);
    if (total_blocks - used_bits != free_blocks) die_msg("freeBlocks != bitmap free");

    /* Verify catalog B-tree header + leaf chain */
    uint32_t cat_sb = get_be32(vh + 272 + 16);
    uint32_t cat_bc = get_be32(vh + 272 + 20);
    size_t cat_len = (size_t)cat_bc * block_size;
    uint8_t *cat = xmalloc(cat_len);
    if (pread(fd, cat, cat_len, (off_t)(part_off + (uint64_t)cat_sb * block_size)) != (ssize_t)cat_len)
        die_msg("short read catalog");
    if ((int8_t)cat[8] != K_BT_HEADER_NODE || cat[9] != 0u || get_be16(cat + 10) != 3u)
        die_msg("invalid catalog B-tree header node descriptor");

    uint16_t tree_depth = get_be16(cat + 14);
    uint32_t root_node  = get_be32(cat + 16);
    uint32_t leaf_recs  = get_be32(cat + 20);
    uint32_t first_leaf = get_be32(cat + 24);
    uint32_t last_leaf  = get_be32(cat + 28);
    uint16_t node_size  = get_be16(cat + 32);
    uint32_t total_nodes = get_be32(cat + 36);
    uint8_t  key_cmp    = cat[14 + 37];
    if (cat_len != (size_t)total_nodes * node_size) die_msg("catalog fork size != totalNodes * nodeSize");
    if (case_sensitive && key_cmp != K_HFS_BINARY_COMPARE) die_msg("HFSX catalog must use kHFSBinaryCompare");

    /* Walk leftmost index chain to first_leaf */
    if (node_size < 16u) die_msg("invalid catalog nodeSize");
    uint32_t cur = root_node;
    for (int h = tree_depth; h > 1; h--) {
        if (cur >= total_nodes) die_msg("index node out of range");
        const uint8_t *n = cat + (size_t)cur * node_size;
        if ((int8_t)n[8] != K_BT_INDEX_NODE || n[9] != (uint8_t)h) die_msg("bad index node");
        uint16_t r0 = get_be16(n + node_size - 2u);
        if ((uint32_t)r0 + 2u > node_size) die_msg("corrupt index record offset");
        uint16_t klen = get_be16(n + r0);
        if ((uint32_t)r0 + 2u + (uint32_t)klen + 4u > node_size) die_msg("corrupt index key length");
        cur = get_be32(n + r0 + 2u + klen);
    }
    if (cur != first_leaf) die_msg("leftmost index walk mismatch");

    /* Walk leaf chain */
    uint32_t ln = first_leaf, prev = 0, seen = 0, total_recs = 0;
    while (ln != 0) {
        if (ln >= total_nodes || ++seen > total_nodes) die_msg("corrupt leaf chain");
        const uint8_t *n = cat + (size_t)ln * node_size;
        uint32_t fl = get_be32(n + 0), bl = get_be32(n + 4);
        if ((int8_t)n[8] != K_BT_LEAF_NODE || n[9] != 1u || bl != prev)
            die_msg("corrupt leaf link/header");
        total_recs += get_be16(n + 10);
        prev = ln;
        ln = fl;
    }
    if (prev != last_leaf) die_msg("leaf chain end mismatch");
    if (total_recs != leaf_recs) die_msg("leafRecords header mismatch");

    free(cat);
    close(fd);

    uint32_t entries = folder_count + 1u + file_count;
    printf("VERIFY OK: hfs(%s, mbr=%s, depth=%u, folders=%u, files=%u, entries=%u)\n",
           case_sensitive ? "HFSX" : "HFS+",
           has_mbr ? "True" : "False",
           tree_depth, folder_count, file_count, entries);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: mkhfs <build|verify|wrap-mbr> ...\n");
        return 2;
    }
    if (strcmp(argv[1], "build") == 0)    return cmd_build(argc - 2, argv + 2);
    if (strcmp(argv[1], "verify") == 0)   return cmd_verify(argc - 2, argv + 2);
    if (strcmp(argv[1], "wrap-mbr") == 0) return cmd_wrap_mbr(argc - 2, argv + 2);
    fprintf(stderr, "hfs: unknown subcommand '%s'\n", argv[1]);
    return 2;
}
