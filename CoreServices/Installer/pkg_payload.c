/* SPDX-License-Identifier: MPL-2.0 */
/*
 * pkg_payload.c — macOS .pkg Payload extractor & atomic file installer.
 *
 * Upstream-first: dynamically loads EdenOS sysroot /usr/lib/libz.1.dylib and
 * /usr/lib/liblzma.5.dylib via dlopen() to decompress gzip/zlib and pbzx/XZ
 * payloads without duplicating codec implementations or polluting otool -L.
 */

#include "pkg_payload.h"

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* -------------------------------------------------------------------------- */
/* Minimal ABI-compatible structs for sysroot libz.1.dylib & liblzma.5.dylib  */
/* -------------------------------------------------------------------------- */

typedef struct {
    const uint8_t *next_in;
    unsigned int avail_in;
    unsigned long total_in;
    uint8_t *next_out;
    unsigned int avail_out;
    unsigned long total_out;
    const char *msg;
    void *state;
    void *zalloc;
    void *zfree;
    void *opaque;
    int data_type;
    unsigned long adler;
    unsigned long reserved;
} z_stream_compat_t;

typedef int (*fn_inflateInit2_)(z_stream_compat_t *, int, const char *, int);
typedef int (*fn_inflate)(z_stream_compat_t *, int);
typedef int (*fn_inflateEnd)(z_stream_compat_t *);

#define Z_OK_C         0
#define Z_STREAM_END_C 1
#define Z_NO_FLUSH_C   0

typedef struct {
    const uint8_t *next_in;
    size_t avail_in;
    uint64_t total_in;
    uint8_t *next_out;
    size_t avail_out;
    uint64_t total_out;
    void *allocator;
    void *internal;
    void *reserved_ptr1;
    void *reserved_ptr2;
    void *reserved_ptr3;
    void *reserved_ptr4;
    uint64_t seek_pos;
    uint64_t reserved_int2;
    size_t reserved_int3;
    size_t reserved_int4;
    int reserved_enum1;
    int reserved_enum2;
} lzma_stream_compat_t;

typedef int (*fn_lzma_stream_decoder)(lzma_stream_compat_t *, uint64_t, uint32_t);
typedef int (*fn_lzma_code)(lzma_stream_compat_t *, int);
typedef void (*fn_lzma_end)(lzma_stream_compat_t *);

#define LZMA_OK_C         0
#define LZMA_STREAM_END_C 1
#define LZMA_RUN_C        0
#define LZMA_FINISH_C     3
#define LZMA_CONCATENATED_C 0x08U

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
} byte_buf_t;

static int buf_reserve(byte_buf_t *b, size_t need) {
    if (b->len + need <= b->cap) return 0;
    size_t ncap = b->cap ? b->cap : 65536;
    while (ncap < b->len + need) {
        if (ncap > (size_t)1024 * 1024 * 512) return -1;
        ncap *= 2;
    }
    uint8_t *p = (uint8_t *)realloc(b->data, ncap);
    if (!p) return -1;
    b->data = p;
    b->cap = ncap;
    return 0;
}

static int buf_append(byte_buf_t *b, const uint8_t *src, size_t n) {
    if (n == 0) return 0;
    if (buf_reserve(b, n) != 0) return -1;
    memcpy(b->data + b->len, src, n);
    b->len += n;
    return 0;
}

static int inflate_gzip_or_zlib(const uint8_t *in, size_t in_len, byte_buf_t *out,
                                char *err_buf, size_t err_size) {
    static void *z_handle = NULL;
    static fn_inflateInit2_ p_init2 = NULL;
    static fn_inflate p_inflate = NULL;
    static fn_inflateEnd p_end = NULL;

    if (!z_handle) {
        z_handle = dlopen("/usr/lib/libz.1.dylib", RTLD_LAZY);
        if (z_handle) {
            p_init2 = (fn_inflateInit2_)dlsym(z_handle, "inflateInit2_");
            p_inflate = (fn_inflate)dlsym(z_handle, "inflate");
            p_end = (fn_inflateEnd)dlsym(z_handle, "inflateEnd");
        }
    }
    if (!p_init2 || !p_inflate || !p_end) {
        if (err_buf) snprintf(err_buf, err_size, "Failed to load /usr/lib/libz.1.dylib");
        return -1;
    }

    z_stream_compat_t zs;
    memset(&zs, 0, sizeof(zs));
    if (p_init2(&zs, 15 + 32, "1.2.11", (int)sizeof(zs)) != Z_OK_C) {
        if (err_buf) snprintf(err_buf, err_size, "zlib inflateInit2 failed");
        return -1;
    }

    size_t in_off = 0;
    uint8_t chunk[65536];
    int rc = 0;
    for (;;) {
        if (zs.avail_in == 0 && in_off < in_len) {
            size_t rem = in_len - in_off;
            unsigned int take = (rem > 0x40000000U) ? 0x40000000U : (unsigned int)rem;
            zs.next_in = in + in_off;
            zs.avail_in = take;
            in_off += take;
        }
        zs.next_out = chunk;
        zs.avail_out = sizeof(chunk);
        int zrc = p_inflate(&zs, Z_NO_FLUSH_C);
        size_t produced = sizeof(chunk) - zs.avail_out;
        if (produced > 0) {
            if (buf_append(out, chunk, produced) != 0) {
                rc = -1;
                break;
            }
        }
        if (zrc == Z_STREAM_END_C) {
            /* Handle concatenated gzip members if any remain */
            if (zs.avail_in > 0 || in_off < in_len) {
                const uint8_t *rem_ptr = zs.next_in;
                size_t rem_len = zs.avail_in + (in_len - in_off);
                if (rem_len >= 2 && rem_ptr && rem_ptr[0] == 0x1F && rem_ptr[1] == 0x8B) {
                    p_end(&zs);
                    memset(&zs, 0, sizeof(zs));
                    if (p_init2(&zs, 15 + 32, "1.2.11", (int)sizeof(zs)) != Z_OK_C) {
                        rc = -1;
                        break;
                    }
                    in_off = (size_t)(rem_ptr - in);
                    continue;
                }
            }
            break;
        }
        if (zrc != Z_OK_C) {
            if (err_buf) snprintf(err_buf, err_size, "zlib inflate error (%d)", zrc);
            rc = -1;
            break;
        }
    }
    p_end(&zs);
    return rc;
}

static int decompress_xz(const uint8_t *in, size_t in_len, byte_buf_t *out,
                         char *err_buf, size_t err_size) {
    static void *lz_handle = NULL;
    static fn_lzma_stream_decoder p_dec = NULL;
    static fn_lzma_code p_code = NULL;
    static fn_lzma_end p_end = NULL;

    if (!lz_handle) {
        lz_handle = dlopen("/usr/lib/liblzma.5.dylib", RTLD_LAZY);
        if (lz_handle) {
            p_dec = (fn_lzma_stream_decoder)dlsym(lz_handle, "lzma_stream_decoder");
            p_code = (fn_lzma_code)dlsym(lz_handle, "lzma_code");
            p_end = (fn_lzma_end)dlsym(lz_handle, "lzma_end");
        }
    }
    if (!p_dec || !p_code || !p_end) {
        if (err_buf) snprintf(err_buf, err_size, "Failed to load /usr/lib/liblzma.5.dylib");
        return -1;
    }

    lzma_stream_compat_t strm;
    memset(&strm, 0, sizeof(strm));
    int lrc = p_dec(&strm, UINT64_MAX, LZMA_CONCATENATED_C);
    if (lrc != LZMA_OK_C) {
        if (err_buf) snprintf(err_buf, err_size, "lzma_stream_decoder failed (%d)", lrc);
        return -1;
    }

    strm.next_in = in;
    strm.avail_in = in_len;
    uint8_t chunk[65536];
    int rc = 0;
    for (;;) {
        strm.next_out = chunk;
        strm.avail_out = sizeof(chunk);
        lrc = p_code(&strm, strm.avail_in == 0 ? LZMA_FINISH_C : LZMA_RUN_C);
        size_t produced = sizeof(chunk) - strm.avail_out;
        if (produced > 0) {
            if (buf_append(out, chunk, produced) != 0) {
                rc = -1;
                break;
            }
        }
        if (lrc == LZMA_STREAM_END_C) break;
        if (lrc != LZMA_OK_C) {
            if (err_buf) snprintf(err_buf, err_size, "lzma_code error (%d)", lrc);
            rc = -1;
            break;
        }
    }
    p_end(&strm);
    return rc;
}

static uint64_t read_be64(const uint8_t *p) {
    return ((uint64_t)p[0] << 56) | ((uint64_t)p[1] << 48) |
           ((uint64_t)p[2] << 40) | ((uint64_t)p[3] << 32) |
           ((uint64_t)p[4] << 24) | ((uint64_t)p[5] << 16) |
           ((uint64_t)p[6] << 8)  | ((uint64_t)p[7]);
}

static int decode_payload_stream(const uint8_t *raw, size_t raw_len, byte_buf_t *out,
                                 char *err_buf, size_t err_size) {
    if (raw_len >= 12 && memcmp(raw, "pbzx", 4) == 0) {
        /* pbzx container: 4-byte magic, 8-byte flags, then (uint64 uncomp_len, uint64 comp_len, data) */
        size_t off = 12;
        while (off + 16 <= raw_len) {
            uint64_t uncomp_len = read_be64(raw + off);
            uint64_t comp_len = read_be64(raw + off + 8);
            off += 16;
            if (comp_len == 0 && uncomp_len == 0) break;
            if (comp_len > raw_len - off) {
                if (err_buf) snprintf(err_buf, err_size, "Truncated pbzx chunk");
                return -1;
            }
            const uint8_t *part = raw + off;
            off += (size_t)comp_len;

            if (comp_len == uncomp_len) {
                if (buf_append(out, part, (size_t)comp_len) != 0) return -1;
            } else if (comp_len >= 6 &&
                       part[0] == 0xFD && part[1] == 0x37 && part[2] == 0x7A &&
                       part[3] == 0x58 && part[4] == 0x5A && part[5] == 0x00) {
                if (decompress_xz(part, (size_t)comp_len, out, err_buf, err_size) != 0) {
                    return -1;
                }
            } else if (comp_len >= 2 && part[0] == 0x1F && part[1] == 0x8B) {
                if (inflate_gzip_or_zlib(part, (size_t)comp_len, out, err_buf, err_size) != 0) {
                    return -1;
                }
            } else {
                if (buf_append(out, part, (size_t)comp_len) != 0) return -1;
            }
        }
        return 0;
    }

    if (raw_len >= 2 && raw[0] == 0x1F && raw[1] == 0x8B) {
        return inflate_gzip_or_zlib(raw, raw_len, out, err_buf, err_size);
    }

    if (raw_len >= 6 &&
        raw[0] == 0xFD && raw[1] == 0x37 && raw[2] == 0x7A &&
        raw[3] == 0x58 && raw[4] == 0x5A && raw[5] == 0x00) {
        return decompress_xz(raw, raw_len, out, err_buf, err_size);
    }

    return buf_append(out, raw, raw_len);
}

/* -------------------------------------------------------------------------- */
/* Filesystem helpers                                                         */
/* -------------------------------------------------------------------------- */

int pkg_remove_tree(const char *path) {
    if (!path || !path[0]) return 0;
    struct stat st;
    if (lstat(path, &st) != 0) {
        return (errno == ENOENT) ? 0 : -1;
    }
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(path);
        if (d) {
            struct dirent *ent;
            while ((ent = readdir(d)) != NULL) {
                if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
                char child[4096];
                snprintf(child, sizeof(child), "%s/%s", path, ent->d_name);
                pkg_remove_tree(child);
            }
            closedir(d);
        }
        return rmdir(path);
    }
    return unlink(path);
}

int pkg_mkdir_p(const char *path, uint32_t mode) {
    if (!path || !path[0]) return -1;
    char tmp[4096];
    size_t len = strlen(path);
    if (len >= sizeof(tmp)) return -1;
    memcpy(tmp, path, len + 1);

    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
                return -1;
            }
            *p = '/';
        }
    }
    if (mkdir(tmp, (mode_t)(mode ? mode : 0755)) != 0 && errno != EEXIST) {
        return -1;
    }
    return 0;
}

static int ensure_parent_dir(const char *filepath) {
    const char *slash = strrchr(filepath, '/');
    if (!slash || slash == filepath) return 0;
    char parent[4096];
    size_t plen = (size_t)(slash - filepath);
    if (plen >= sizeof(parent)) return -1;
    memcpy(parent, filepath, plen);
    parent[plen] = '\0';
    return pkg_mkdir_p(parent, 0755);
}

uint64_t pkg_tree_bytes(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return 0;
    if (S_ISLNK(st.st_mode)) return (uint64_t)(st.st_size > 0 ? st.st_size : 1);
    if (S_ISREG(st.st_mode)) return (uint64_t)st.st_size;
    if (S_ISDIR(st.st_mode)) {
        uint64_t total = 0;
        DIR *d = opendir(path);
        if (!d) return 0;
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
            char child[4096];
            snprintf(child, sizeof(child), "%s/%s", path, ent->d_name);
            total += pkg_tree_bytes(child);
        }
        closedir(d);
        return total;
    }
    return 0;
}

/* -------------------------------------------------------------------------- */
/* CPIO parser & extractor (POSIX odc 070707 + SVR4 newc/crc 070701/070702)   */
/* -------------------------------------------------------------------------- */

static uint64_t parse_octal(const char *s, size_t n) {
    uint64_t v = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] >= '0' && s[i] <= '7') {
            v = (v << 3) | (uint64_t)(s[i] - '0');
        }
    }
    return v;
}

static uint64_t parse_hex(const char *s, size_t n) {
    uint64_t v = 0;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        uint64_t d = 0;
        if (c >= '0' && c <= '9') d = (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (uint64_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = (uint64_t)(c - 'A' + 10);
        v = (v << 4) | d;
    }
    return v;
}

static bool sanitize_cpio_relpath(const char *raw, char *out, size_t out_size) {
    while (*raw == '.' && raw[1] == '/') raw += 2;
    while (*raw == '/') raw++;
    if (raw[0] == '\0' || strcmp(raw, ".") == 0) {
        out[0] = '\0';
        return true;
    }
    /* Reject path traversal */
    const char *p = raw;
    while (*p) {
        if (p[0] == '.' && p[1] == '.' && (p[2] == '/' || p[2] == '\0')) {
            return false;
        }
        const char *next = strchr(p, '/');
        if (!next) break;
        p = next + 1;
    }
    if (strlen(raw) >= out_size) return false;
    strcpy(out, raw);
    return true;
}

static int extract_cpio_buffer(const uint8_t *buf, size_t len,
                               const char *dest_dir,
                               size_t *out_count,
                               char *err_buf, size_t err_size) {
    if (pkg_mkdir_p(dest_dir, 0755) != 0) {
        if (err_buf) snprintf(err_buf, err_size, "Cannot create extraction directory %s", dest_dir);
        return -1;
    }

    size_t off = 0;
    size_t count = 0;
    while (off + 6 <= len) {
        bool is_odc = (memcmp(buf + off, "070707", 6) == 0);
        bool is_newc = (memcmp(buf + off, "070701", 6) == 0 || memcmp(buf + off, "070702", 6) == 0);
        if (!is_odc && !is_newc) {
            if (count > 0) break;
            if (err_buf) snprintf(err_buf, err_size, "Unrecognized CPIO header magic at offset %zu", off);
            return -1;
        }

        uint32_t mode = 0;
        uint64_t namesize = 0;
        uint64_t filesize = 0;
        size_t hdr_len = 0;
        size_t pad = 0;

        if (is_odc) {
            hdr_len = 76;
            if (off + hdr_len > len) break;
            const char *h = (const char *)(buf + off);
            mode = (uint32_t)parse_octal(h + 18, 6);
            namesize = parse_octal(h + 59, 6);
            filesize = parse_octal(h + 65, 11);
        } else {
            hdr_len = 110;
            if (off + hdr_len > len) break;
            const char *h = (const char *)(buf + off);
            mode = (uint32_t)parse_hex(h + 14, 8);
            filesize = parse_hex(h + 54, 8);
            namesize = parse_hex(h + 94, 8);
        }

        off += hdr_len;
        if (namesize == 0 || off + namesize > len) {
            if (err_buf) snprintf(err_buf, err_size, "Truncated CPIO entry name");
            return -1;
        }

        char name_buf[4096];
        size_t copy_n = (namesize < sizeof(name_buf)) ? (size_t)namesize : (sizeof(name_buf) - 1);
        memcpy(name_buf, buf + off, copy_n);
        name_buf[copy_n] = '\0';
        off += (size_t)namesize;

        if (is_newc) {
            pad = (4 - ((hdr_len + (size_t)namesize) & 3)) & 3;
            off += pad;
        }

        if (strcmp(name_buf, "TRAILER!!!") == 0) {
            break;
        }

        if (off + filesize > len) {
            if (err_buf) snprintf(err_buf, err_size, "Truncated CPIO data for %s", name_buf);
            return -1;
        }
        const uint8_t *fdata = buf + off;
        off += (size_t)filesize;
        if (is_newc) {
            pad = (4 - ((size_t)filesize & 3)) & 3;
            off += pad;
        }

        char rel[4096];
        if (!sanitize_cpio_relpath(name_buf, rel, sizeof(rel))) {
            continue;
        }
        if (rel[0] == '\0') {
            continue;
        }

        char dst[4096];
        snprintf(dst, sizeof(dst), "%s/%s", dest_dir, rel);

        uint32_t ftype = mode & S_IFMT;
        uint32_t perms = mode & 07777;

        if (ftype == S_IFDIR) {
            if (pkg_mkdir_p(dst, perms ? perms : 0755) != 0) {
                if (err_buf) snprintf(err_buf, err_size, "mkdir failed for %s", dst);
                return -1;
            }
            if (perms) chmod(dst, (mode_t)perms);
        } else if (ftype == S_IFLNK) {
            if (ensure_parent_dir(dst) != 0) return -1;
            char target[4096];
            size_t tlen = (filesize < sizeof(target) - 1) ? (size_t)filesize : (sizeof(target) - 1);
            memcpy(target, fdata, tlen);
            target[tlen] = '\0';
            unlink(dst);
            if (symlink(target, dst) != 0) {
                if (err_buf) snprintf(err_buf, err_size, "symlink failed for %s: %s", dst, strerror(errno));
                return -1;
            }
            count++;
        } else if (ftype == S_IFREG || ftype == 0) {
            if (ensure_parent_dir(dst) != 0) return -1;
            unlink(dst);
            int fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, (mode_t)(perms ? perms : 0644));
            if (fd < 0) {
                if (err_buf) snprintf(err_buf, err_size, "open failed for %s: %s", dst, strerror(errno));
                return -1;
            }
            size_t woff = 0;
            while (woff < (size_t)filesize) {
                ssize_t w = write(fd, fdata + woff, (size_t)filesize - woff);
                if (w < 0) {
                    if (errno == EINTR) continue;
                    close(fd);
                    if (err_buf) snprintf(err_buf, err_size, "write failed for %s: %s", dst, strerror(errno));
                    return -1;
                }
                woff += (size_t)w;
            }
            fchmod(fd, (mode_t)(perms ? perms : 0644));
            close(fd);
            count++;
        }
    }

    if (out_count) *out_count = count;
    return 0;
}

int pkg_extract_payload(const char *payload_path,
                        const char *dest_dir,
                        size_t *out_entry_count,
                        char *err_buf,
                        size_t err_size) {
    int fd = open(payload_path, O_RDONLY);
    if (fd < 0) {
        if (err_buf) snprintf(err_buf, err_size, "Cannot open Payload %s: %s", payload_path, strerror(errno));
        return -1;
    }
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < 0) {
        close(fd);
        if (err_buf) snprintf(err_buf, err_size, "Cannot stat Payload %s", payload_path);
        return -1;
    }
    size_t raw_len = (size_t)st.st_size;
    uint8_t *raw = (uint8_t *)malloc(raw_len ? raw_len : 1);
    if (!raw) {
        close(fd);
        if (err_buf) snprintf(err_buf, err_size, "Out of memory reading Payload");
        return -1;
    }
    size_t roff = 0;
    while (roff < raw_len) {
        ssize_t r = read(fd, raw + roff, raw_len - roff);
        if (r < 0) {
            if (errno == EINTR) continue;
            free(raw);
            close(fd);
            if (err_buf) snprintf(err_buf, err_size, "Read error on Payload: %s", strerror(errno));
            return -1;
        }
        if (r == 0) break;
        roff += (size_t)r;
    }
    close(fd);

    byte_buf_t cpio_buf = {0};
    int rc = decode_payload_stream(raw, roff, &cpio_buf, err_buf, err_size);
    free(raw);
    if (rc != 0) {
        free(cpio_buf.data);
        return -1;
    }

    rc = extract_cpio_buffer(cpio_buf.data, cpio_buf.len, dest_dir, out_entry_count, err_buf, err_size);
    free(cpio_buf.data);
    return rc;
}

/* -------------------------------------------------------------------------- */
/* Atomic payload installation into target filesystem                         */
/* -------------------------------------------------------------------------- */

typedef struct {
    uint64_t copied;
    uint64_t total;
    int last_pct;
    size_t files;
    pkg_progress_fn progress_cb;
    pkg_app_found_fn app_cb;
    void *ctx;
} install_ctx_t;

static void report_install_progress(install_ctx_t *ic, bool force) {
    if (!ic || !ic->progress_cb) return;
    int pct = 100;
    if (ic->total > 0) {
        pct = (int)((ic->copied * 100ULL) / ic->total);
        if (pct > 100) pct = 100;
    }
    if (force || pct != ic->last_pct) {
        ic->last_pct = pct;
        ic->progress_cb(ic->copied, ic->total, ic->ctx);
    }
}

static bool has_app_suffix(const char *name) {
    size_t len = strlen(name);
    return (len > 4 && strcasecmp(name + len - 4, ".app") == 0);
}

static int copy_file_atomic(const char *src, const char *dst, mode_t mode, install_ctx_t *ic) {
    int in_fd = open(src, O_RDONLY);
    if (in_fd < 0) return -1;

    char tmp_dst[4096];
    const char *slash = strrchr(dst, '/');
    if (slash) {
        size_t dlen = (size_t)(slash - dst);
        snprintf(tmp_dst, sizeof(tmp_dst), "%.*s/.Installer.%s.%d",
                 (int)dlen, dst, slash + 1, (int)getpid());
    } else {
        snprintf(tmp_dst, sizeof(tmp_dst), ".Installer.%s.%d", dst, (int)getpid());
    }

    unlink(tmp_dst);
    int out_fd = open(tmp_dst, O_WRONLY | O_CREAT | O_TRUNC, mode ? mode : 0644);
    if (out_fd < 0) {
        close(in_fd);
        return -1;
    }

    uint8_t buf[65536];
    int rc = 0;
    for (;;) {
        ssize_t r = read(in_fd, buf, sizeof(buf));
        if (r < 0) {
            if (errno == EINTR) continue;
            rc = -1;
            break;
        }
        if (r == 0) break;
        size_t off = 0;
        while (off < (size_t)r) {
            ssize_t w = write(out_fd, buf + off, (size_t)r - off);
            if (w < 0) {
                if (errno == EINTR) continue;
                rc = -1;
                break;
            }
            off += (size_t)w;
        }
        if (rc != 0) break;
        ic->copied += (uint64_t)r;
        report_install_progress(ic, false);
    }
    fchmod(out_fd, mode ? mode : 0644);
    close(out_fd);
    close(in_fd);

    if (rc != 0) {
        unlink(tmp_dst);
        return -1;
    }
    if (rename(tmp_dst, dst) != 0) {
        unlink(tmp_dst);
        return -1;
    }
    ic->files++;
    return 0;
}

static int copy_symlink_atomic(const char *src, const char *dst, install_ctx_t *ic) {
    char linkbuf[4096];
    ssize_t n = readlink(src, linkbuf, sizeof(linkbuf) - 1);
    if (n < 0) return -1;
    linkbuf[n] = '\0';

    char tmp_dst[4096];
    const char *slash = strrchr(dst, '/');
    if (slash) {
        size_t dlen = (size_t)(slash - dst);
        snprintf(tmp_dst, sizeof(tmp_dst), "%.*s/.Installer.lnk.%d",
                 (int)dlen, dst, (int)getpid());
    } else {
        snprintf(tmp_dst, sizeof(tmp_dst), ".Installer.lnk.%d", (int)getpid());
    }

    unlink(tmp_dst);
    if (symlink(linkbuf, tmp_dst) != 0) return -1;
    if (rename(tmp_dst, dst) != 0) {
        unlink(tmp_dst);
        return -1;
    }
    ic->copied += (uint64_t)(n > 0 ? n : 1);
    ic->files++;
    report_install_progress(ic, false);
    return 0;
}

static int copy_tree_raw(const char *src, const char *dst, install_ctx_t *ic) {
    struct stat st;
    if (lstat(src, &st) != 0) return -1;

    if (S_ISLNK(st.st_mode)) {
        return copy_symlink_atomic(src, dst, ic);
    }
    if (S_ISREG(st.st_mode)) {
        return copy_file_atomic(src, dst, st.st_mode & 07777, ic);
    }
    if (S_ISDIR(st.st_mode)) {
        mode_t dmode = st.st_mode & 07777;
        if (pkg_mkdir_p(dst, dmode ? dmode : 0755) != 0) return -1;
        DIR *d = opendir(src);
        if (!d) return -1;
        struct dirent *ent;
        int rc = 0;
        while ((ent = readdir(d)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
            char sc[4096], dc[4096];
            snprintf(sc, sizeof(sc), "%s/%s", src, ent->d_name);
            snprintf(dc, sizeof(dc), "%s/%s", dst, ent->d_name);
            if (copy_tree_raw(sc, dc, ic) != 0) {
                rc = -1;
                break;
            }
        }
        closedir(d);
        if (rc == 0 && dmode) chmod(dst, dmode);
        return rc;
    }
    return 0;
}

static int atomic_swap_bundle(const char *src_app, const char *dst_app, install_ctx_t *ic,
                              char *err_buf, size_t err_size) {
    const char *slash = strrchr(dst_app, '/');
    const char *base = slash ? slash + 1 : dst_app;
    char parent[4096];
    if (slash && slash > dst_app) {
        size_t plen = (size_t)(slash - dst_app);
        if (plen >= sizeof(parent)) return -1;
        memcpy(parent, dst_app, plen);
        parent[plen] = '\0';
        if (pkg_mkdir_p(parent, 0755) != 0) return -1;
    } else {
        strcpy(parent, "/");
    }

    char stage[4096], backup[4096];
    snprintf(stage, sizeof(stage), "%s/.Installer.%s.stage.%d", parent, base, (int)getpid());
    snprintf(backup, sizeof(backup), "%s/.Installer.%s.prev.%d", parent, base, (int)getpid());
    pkg_remove_tree(stage);
    pkg_remove_tree(backup);

    if (copy_tree_raw(src_app, stage, ic) != 0) {
        pkg_remove_tree(stage);
        if (err_buf) snprintf(err_buf, err_size, "Failed staging bundle %s", base);
        return -1;
    }

    bool had_old = (access(dst_app, F_OK) == 0);
    if (had_old && rename(dst_app, backup) != 0) {
        pkg_remove_tree(stage);
        if (err_buf) snprintf(err_buf, err_size, "Failed moving previous %s aside", dst_app);
        return -1;
    }
    if (rename(stage, dst_app) != 0) {
        int saved = errno;
        if (had_old) rename(backup, dst_app);
        pkg_remove_tree(stage);
        if (err_buf) snprintf(err_buf, err_size, "Atomic rename failed for %s: %s", dst_app, strerror(saved));
        return -1;
    }
    if (had_old) pkg_remove_tree(backup);
    if (ic->app_cb) ic->app_cb(dst_app, ic->ctx);
    return 0;
}

static int install_dir_recursive(const char *src_dir, const char *dst_dir, install_ctx_t *ic,
                                 char *err_buf, size_t err_size) {
    if (pkg_mkdir_p(dst_dir, 0755) != 0) {
        if (err_buf) snprintf(err_buf, err_size, "Cannot create target directory %s", dst_dir);
        return -1;
    }
    DIR *d = opendir(src_dir);
    if (!d) {
        if (err_buf) snprintf(err_buf, err_size, "Cannot open staged payload directory %s", src_dir);
        return -1;
    }
    struct dirent *ent;
    int rc = 0;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        char sc[4096], dc[4096];
        snprintf(sc, sizeof(sc), "%s/%s", src_dir, ent->d_name);
        if (strcmp(dst_dir, "/") == 0) {
            snprintf(dc, sizeof(dc), "/%s", ent->d_name);
        } else {
            snprintf(dc, sizeof(dc), "%s/%s", dst_dir, ent->d_name);
        }

        struct stat st;
        if (lstat(sc, &st) != 0) {
            rc = -1;
            break;
        }
        if (S_ISDIR(st.st_mode)) {
            if (has_app_suffix(ent->d_name)) {
                if (atomic_swap_bundle(sc, dc, ic, err_buf, err_size) != 0) {
                    rc = -1;
                    break;
                }
            } else {
                if (install_dir_recursive(sc, dc, ic, err_buf, err_size) != 0) {
                    rc = -1;
                    break;
                }
            }
        } else if (S_ISLNK(st.st_mode)) {
            if (copy_symlink_atomic(sc, dc, ic) != 0) {
                if (err_buf) snprintf(err_buf, err_size, "Failed installing symlink %s", dc);
                rc = -1;
                break;
            }
        } else if (S_ISREG(st.st_mode)) {
            if (copy_file_atomic(sc, dc, st.st_mode & 07777, ic) != 0) {
                if (err_buf) snprintf(err_buf, err_size, "Failed installing file %s", dc);
                rc = -1;
                break;
            }
        }
    }
    closedir(d);
    return rc;
}

int pkg_atomic_install_tree(const char *src_root,
                            const char *dst_root,
                            size_t *out_file_count,
                            pkg_progress_fn progress_cb,
                            pkg_app_found_fn app_cb,
                            void *ctx,
                            char *err_buf,
                            size_t err_size) {
    install_ctx_t ic;
    memset(&ic, 0, sizeof(ic));
    ic.total = pkg_tree_bytes(src_root);
    if (ic.total == 0) ic.total = 1;
    ic.last_pct = -1;
    ic.progress_cb = progress_cb;
    ic.app_cb = app_cb;
    ic.ctx = ctx;

    report_install_progress(&ic, true);
    int rc = install_dir_recursive(src_root, dst_root, &ic, err_buf, err_size);
    if (rc == 0) {
        ic.copied = ic.total;
        report_install_progress(&ic, true);
        if (out_file_count) *out_file_count = ic.files;
    }
    return rc;
}
