/* SPDX-License-Identifier: MPL-2.0 */
/*
 * PKPayloadStreamer.m -- Zero-OOM streaming pbzx+xz / raw xz / gzip / bzip2 / raw CPIO
 * payload extractor & lister directly feeding libarchive.2.dylib via archive_read_open2().
 *
 * Uses <= 64 KiB streaming I/O buffers (< 32 MiB peak RSS) and preserves hardlinks,
 * symlinks, modes, chflags, ownership (when root), and extended attributes (XATTR_NOFOLLOW).
 */

#import "PKPayloadStreamer.h"

#include <archive.h>
#include <archive_entry.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <lzma.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <zlib.h>

#define PK_IO_BUF_SIZE 65536U /* <= 64 KiB streaming buffer */

static const uint8_t k_xz_magic[6] = { 0xFD, '7', 'z', 'X', 'Z', 0x00 };

static uint64_t rd_be64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++)
        v = (v << 8) | p[i];
    return v;
}

static ssize_t read_full(int fd, uint8_t *buf, size_t n) {
    size_t got = 0;
    while (got < n) {
        ssize_t r = read(fd, buf + got, n - got);
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (r == 0) break;
        got += (size_t)r;
    }
    return (ssize_t)got;
}

enum pk_stream_mode {
    PK_MODE_UNINIT = 0,
    PK_MODE_PBZX,
    PK_MODE_PASSTHROUGH,
};

enum pk_chunk_type {
    PK_CHUNK_NONE = 0,
    PK_CHUNK_XZ,
    PK_CHUNK_GZIP,
    PK_CHUNK_RAW,
};

typedef struct pk_pbzx_ctx {
    int                 in_fd;
    enum pk_stream_mode mode;
    uint8_t            *inbuf;
    uint8_t            *outbuf;
    uint8_t             peek_hdr[12];
    size_t              peek_len;
    bool                eof;

    /* PBZX state */
    uint64_t            pbzx_flags;
    bool                chunk_active;
    enum pk_chunk_type  chunk_type;
    uint64_t            chunk_rem;
    lzma_stream         xz;
    bool                xz_open;
    z_stream            zs;
    bool                zs_open;
} pk_pbzx_ctx_t;

static int pk_stream_open_cb(struct archive *a, void *client_data) {
    (void)a;
    pk_pbzx_ctx_t *st = (pk_pbzx_ctx_t *)client_data;
    st->inbuf = (uint8_t *)malloc(PK_IO_BUF_SIZE);
    st->outbuf = (uint8_t *)malloc(PK_IO_BUF_SIZE);
    if (!st->inbuf || !st->outbuf) return ARCHIVE_FATAL;

    ssize_t hgot = read_full(st->in_fd, st->peek_hdr, sizeof(st->peek_hdr));
    if (hgot < 0) return ARCHIVE_FATAL;
    if (hgot == 0) {
        st->mode = PK_MODE_PASSTHROUGH;
        st->eof = true;
        return ARCHIVE_OK;
    }
    if (hgot == 12 && memcmp(st->peek_hdr, "pbzx", 4) == 0) {
        st->mode = PK_MODE_PBZX;
        st->pbzx_flags = rd_be64(st->peek_hdr + 4);
        st->chunk_active = false;
    } else {
        st->mode = PK_MODE_PASSTHROUGH;
        st->peek_len = (size_t)hgot;
    }
    return ARCHIVE_OK;
}

static void pk_chunk_close(pk_pbzx_ctx_t *st) {
    if (st->xz_open) {
        lzma_end(&st->xz);
        st->xz_open = false;
    }
    if (st->zs_open) {
        inflateEnd(&st->zs);
        st->zs_open = false;
    }
    /* Drain any leftover bytes in the current chunk */
    while (st->chunk_rem > 0) {
        size_t want = (st->chunk_rem > PK_IO_BUF_SIZE) ? PK_IO_BUF_SIZE : (size_t)st->chunk_rem;
        ssize_t got = read_full(st->in_fd, st->inbuf, want);
        if (got <= 0) break;
        st->chunk_rem -= (uint64_t)got;
    }
    st->chunk_active = false;
    st->chunk_type = PK_CHUNK_NONE;
}

static la_ssize_t pk_stream_read_cb(struct archive *a, void *client_data, const void **buffer) {
    pk_pbzx_ctx_t *st = (pk_pbzx_ctx_t *)client_data;
    if (st->eof) return 0;

    if (st->mode == PK_MODE_PASSTHROUGH) {
        if (st->peek_len > 0) {
            memcpy(st->outbuf, st->peek_hdr, st->peek_len);
            size_t n = st->peek_len;
            st->peek_len = 0;
            *buffer = st->outbuf;
            return (la_ssize_t)n;
        }
        for (;;) {
            ssize_t r = read(st->in_fd, st->outbuf, PK_IO_BUF_SIZE);
            if (r < 0) {
                if (errno == EINTR) continue;
                archive_set_error(a, errno, "read error on payload");
                return -1;
            }
            if (r == 0) st->eof = true;
            *buffer = st->outbuf;
            return (la_ssize_t)r;
        }
    }

    /* PK_MODE_PBZX */
    for (;;) {
        if (!st->chunk_active) {
            if (!(st->pbzx_flags & (1ULL << 24))) {
                st->eof = true;
                return 0;
            }
            uint8_t chdr[16];
            ssize_t cgot = read_full(st->in_fd, chdr, sizeof(chdr));
            if (cgot == 0) {
                st->eof = true;
                return 0;
            }
            if (cgot != 16) {
                archive_set_error(a, EIO, "truncated pbzx chunk header");
                return -1;
            }
            st->pbzx_flags = rd_be64(chdr + 0);
            uint64_t comp_len = rd_be64(chdr + 8);
            if (comp_len == 0) continue;

            uint8_t peek[6];
            size_t peek_n = (comp_len < sizeof(peek)) ? (size_t)comp_len : sizeof(peek);
            if (read_full(st->in_fd, peek, peek_n) != (ssize_t)peek_n) {
                archive_set_error(a, EIO, "truncated pbzx chunk payload");
                return -1;
            }
            st->chunk_rem = comp_len - peek_n;

            if (peek_n == 6 && memcmp(peek, k_xz_magic, 6) == 0) {
                st->xz = (lzma_stream)LZMA_STREAM_INIT;
                if (lzma_stream_decoder(&st->xz, UINT64_MAX, LZMA_CONCATENATED) != LZMA_OK) {
                    archive_set_error(a, ENOMEM, "lzma_stream_decoder init failed");
                    return -1;
                }
                st->xz_open = true;
                st->chunk_type = PK_CHUNK_XZ;
                memcpy(st->inbuf, peek, peek_n);
                st->xz.next_in = st->inbuf;
                st->xz.avail_in = peek_n;
                st->chunk_active = true;
            } else if (peek_n >= 2 && peek[0] == 0x1F && peek[1] == 0x8B) {
                memset(&st->zs, 0, sizeof(st->zs));
                if (inflateInit2(&st->zs, 15 + 32) != Z_OK) {
                    archive_set_error(a, ENOMEM, "zlib inflateInit2 failed");
                    return -1;
                }
                st->zs_open = true;
                st->chunk_type = PK_CHUNK_GZIP;
                memcpy(st->inbuf, peek, peek_n);
                st->zs.next_in = st->inbuf;
                st->zs.avail_in = (uInt)peek_n;
                st->chunk_active = true;
            } else {
                st->chunk_type = PK_CHUNK_RAW;
                st->chunk_active = (st->chunk_rem > 0);
                memcpy(st->outbuf, peek, peek_n);
                *buffer = st->outbuf;
                return (la_ssize_t)peek_n;
            }
        }

        if (st->chunk_type == PK_CHUNK_RAW) {
            size_t want = (st->chunk_rem > PK_IO_BUF_SIZE) ? PK_IO_BUF_SIZE : (size_t)st->chunk_rem;
            ssize_t got = read_full(st->in_fd, st->outbuf, want);
            if (got <= 0) {
                archive_set_error(a, EIO, "truncated raw pbzx chunk");
                return -1;
            }
            st->chunk_rem -= (uint64_t)got;
            if (st->chunk_rem == 0) st->chunk_active = false;
            *buffer = st->outbuf;
            return (la_ssize_t)got;
        }

        if (st->chunk_type == PK_CHUNK_XZ) {
            if (st->xz.avail_in == 0 && st->chunk_rem > 0) {
                size_t want = (st->chunk_rem > PK_IO_BUF_SIZE) ? PK_IO_BUF_SIZE : (size_t)st->chunk_rem;
                ssize_t got = read_full(st->in_fd, st->inbuf, want);
                if (got <= 0) {
                    archive_set_error(a, EIO, "truncated xz pbzx chunk");
                    return -1;
                }
                st->chunk_rem -= (uint64_t)got;
                st->xz.next_in = st->inbuf;
                st->xz.avail_in = (size_t)got;
            }
            lzma_action action = (st->chunk_rem == 0 && st->xz.avail_in == 0) ? LZMA_FINISH : LZMA_RUN;
            st->xz.next_out = st->outbuf;
            st->xz.avail_out = PK_IO_BUF_SIZE;
            lzma_ret lr = lzma_code(&st->xz, action);
            size_t prod = PK_IO_BUF_SIZE - st->xz.avail_out;
            if (lr == LZMA_STREAM_END) {
                pk_chunk_close(st);
            } else if (lr != LZMA_OK) {
                archive_set_error(a, EIO, "lzma_code error (%d)", (int)lr);
                pk_chunk_close(st);
                return -1;
            }
            if (prod > 0) {
                *buffer = st->outbuf;
                return (la_ssize_t)prod;
            }
            continue;
        }

        if (st->chunk_type == PK_CHUNK_GZIP) {
            if (st->zs.avail_in == 0 && st->chunk_rem > 0) {
                size_t want = (st->chunk_rem > PK_IO_BUF_SIZE) ? PK_IO_BUF_SIZE : (size_t)st->chunk_rem;
                ssize_t got = read_full(st->in_fd, st->inbuf, want);
                if (got <= 0) {
                    archive_set_error(a, EIO, "truncated gzip pbzx chunk");
                    return -1;
                }
                st->chunk_rem -= (uint64_t)got;
                st->zs.next_in = st->inbuf;
                st->zs.avail_in = (uInt)got;
            }
            st->zs.next_out = st->outbuf;
            st->zs.avail_out = PK_IO_BUF_SIZE;
            int zr = inflate(&st->zs, Z_NO_FLUSH);
            size_t prod = PK_IO_BUF_SIZE - st->zs.avail_out;
            if (zr == Z_STREAM_END || (st->chunk_rem == 0 && st->zs.avail_in == 0 && prod == 0)) {
                pk_chunk_close(st);
            } else if (zr != Z_OK && zr != Z_BUF_ERROR) {
                archive_set_error(a, EIO, "zlib inflate error (%d)", zr);
                pk_chunk_close(st);
                return -1;
            }
            if (prod > 0) {
                *buffer = st->outbuf;
                return (la_ssize_t)prod;
            }
            continue;
        }
    }
}

static int pk_stream_close_cb(struct archive *a, void *client_data) {
    (void)a;
    pk_pbzx_ctx_t *st = (pk_pbzx_ctx_t *)client_data;
    if (st->xz_open) {
        lzma_end(&st->xz);
        st->xz_open = false;
    }
    if (st->zs_open) {
        inflateEnd(&st->zs);
        st->zs_open = false;
    }
    free(st->inbuf);
    free(st->outbuf);
    st->inbuf = NULL;
    st->outbuf = NULL;
    return ARCHIVE_OK;
}

static int mkdir_p_c(const char *path, mode_t mode) {
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') tmp[--len] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, mode) != 0 && errno != EEXIST) return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, mode) != 0 && errno != EEXIST) return -1;
    return 0;
}

int pk_payload_extract_fd(int in_fd, const char *dest_dir, char *errbuf, size_t errlen) {
    if (in_fd < 0 || !dest_dir || !dest_dir[0]) {
        if (errbuf && errlen) snprintf(errbuf, errlen, "invalid arguments");
        return -1;
    }
    if (mkdir_p_c(dest_dir, 0755) != 0) {
        if (errbuf && errlen) snprintf(errbuf, errlen, "cannot create dest dir %s: %s", dest_dir, strerror(errno));
        return -1;
    }

    struct archive *a = archive_read_new();
    struct archive *ext = archive_write_disk_new();
    if (!a || !ext) {
        if (a) archive_read_free(a);
        if (ext) archive_write_free(ext);
        if (errbuf && errlen) snprintf(errbuf, errlen, "libarchive allocation failed");
        return -1;
    }

    archive_read_support_format_cpio(a);
    archive_read_support_filter_all(a);

    int flags = ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_PERM |
                ARCHIVE_EXTRACT_FFLAGS | ARCHIVE_EXTRACT_XATTR |
                ARCHIVE_EXTRACT_SECURE_NODOTDOT | ARCHIVE_EXTRACT_SECURE_SYMLINKS;
    if (geteuid() == 0) {
        flags |= ARCHIVE_EXTRACT_OWNER;
    }
    archive_write_disk_set_options(ext, flags);
    archive_write_disk_set_standard_lookup(ext);

    pk_pbzx_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.in_fd = in_fd;

    if (archive_read_open2(a, &ctx, pk_stream_open_cb, pk_stream_read_cb, NULL, pk_stream_close_cb) != ARCHIVE_OK) {
        if (errbuf && errlen) snprintf(errbuf, errlen, "archive_read_open2: %s", archive_error_string(a) ?: "unknown");
        archive_read_free(a);
        archive_write_free(ext);
        return -1;
    }

    char saved_cwd[PATH_MAX];
    if (!getcwd(saved_cwd, sizeof(saved_cwd))) strcpy(saved_cwd, "/");
    if (chdir(dest_dir) != 0) {
        if (errbuf && errlen) snprintf(errbuf, errlen, "chdir %s: %s", dest_dir, strerror(errno));
        archive_read_close(a);
        archive_read_free(a);
        archive_write_free(ext);
        return -1;
    }

    int rc = 0;
    struct archive_entry *entry = NULL;
    for (;;) {
        int r = archive_read_next_header(a, &entry);
        if (r == ARCHIVE_EOF) break;
        if (r < ARCHIVE_OK) {
            if (errbuf && errlen) snprintf(errbuf, errlen, "read header: %s", archive_error_string(a) ?: "unknown");
            rc = -1;
            break;
        }
        r = archive_write_header(ext, entry);
        if (r < ARCHIVE_OK) {
            if (errbuf && errlen) snprintf(errbuf, errlen, "write header (%s): %s",
                archive_entry_pathname(entry) ?: "?", archive_error_string(ext) ?: "unknown");
            rc = -1;
            break;
        }
        if (archive_entry_size(entry) > 0) {
            const void *buff = NULL;
            size_t size = 0;
            la_int64_t offset = 0;
            for (;;) {
                r = archive_read_data_block(a, &buff, &size, &offset);
                if (r == ARCHIVE_EOF) break;
                if (r < ARCHIVE_OK) {
                    if (errbuf && errlen) snprintf(errbuf, errlen, "read data: %s", archive_error_string(a) ?: "unknown");
                    rc = -1;
                    break;
                }
                r = archive_write_data_block(ext, buff, size, offset);
                if (r < ARCHIVE_OK) {
                    if (errbuf && errlen) snprintf(errbuf, errlen, "write data: %s", archive_error_string(ext) ?: "unknown");
                    rc = -1;
                    break;
                }
            }
            if (rc != 0) break;
        }
        r = archive_write_finish_entry(ext);
        if (r < ARCHIVE_OK) {
            if (errbuf && errlen) snprintf(errbuf, errlen, "finish entry: %s", archive_error_string(ext) ?: "unknown");
            rc = -1;
            break;
        }
        /* Apply any xattrs attached to entry with XATTR_NOFOLLOW */
        const char *epath = archive_entry_pathname(entry);
        if (epath && archive_entry_xattr_reset(entry) > 0) {
            const char *xname = NULL;
            const void *xval = NULL;
            size_t xlen = 0;
            while (archive_entry_xattr_next(entry, &xname, &xval, &xlen) == ARCHIVE_OK) {
                if (xname) {
                    (void)setxattr(epath, xname, xval, xlen, 0, XATTR_NOFOLLOW);
                }
            }
        }
    }

    (void)chdir(saved_cwd);
    archive_read_close(a);
    archive_read_free(a);
    archive_write_close(ext);
    archive_write_free(ext);
    return rc;
}

int pk_payload_extract_file(const char *payload_path, const char *dest_dir, char *errbuf, size_t errlen) {
    int fd = open(payload_path, O_RDONLY);
    if (fd < 0) {
        if (errbuf && errlen) snprintf(errbuf, errlen, "open %s: %s", payload_path, strerror(errno));
        return -1;
    }
    int rc = pk_payload_extract_fd(fd, dest_dir, errbuf, errlen);
    close(fd);
    return rc;
}

int pk_payload_list_fd(int in_fd, pk_payload_entry_cb cb, void *user, char *errbuf, size_t errlen) {
    if (in_fd < 0 || !cb) {
        if (errbuf && errlen) snprintf(errbuf, errlen, "invalid arguments");
        return -1;
    }
    struct archive *a = archive_read_new();
    if (!a) return -1;
    archive_read_support_format_cpio(a);
    archive_read_support_filter_all(a);

    pk_pbzx_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.in_fd = in_fd;

    if (archive_read_open2(a, &ctx, pk_stream_open_cb, pk_stream_read_cb, NULL, pk_stream_close_cb) != ARCHIVE_OK) {
        if (errbuf && errlen) snprintf(errbuf, errlen, "archive_read_open2: %s", archive_error_string(a) ?: "unknown");
        archive_read_free(a);
        return -1;
    }

    int rc = 0;
    struct archive_entry *entry = NULL;
    for (;;) {
        int r = archive_read_next_header(a, &entry);
        if (r == ARCHIVE_EOF) break;
        if (r < ARCHIVE_OK) {
            if (errbuf && errlen) snprintf(errbuf, errlen, "read header: %s", archive_error_string(a) ?: "unknown");
            rc = -1;
            break;
        }
        const char *p = archive_entry_pathname(entry);
        if (p) {
            if (cb(p, (uint32_t)archive_entry_mode(entry), (uint64_t)archive_entry_size(entry), user) != 0) {
                break;
            }
        }
        archive_read_data_skip(a);
    }

    archive_read_close(a);
    archive_read_free(a);
    return rc;
}

int pk_payload_list_file(const char *payload_path, pk_payload_entry_cb cb, void *user, char *errbuf, size_t errlen) {
    int fd = open(payload_path, O_RDONLY);
    if (fd < 0) {
        if (errbuf && errlen) snprintf(errbuf, errlen, "open %s: %s", payload_path, strerror(errno));
        return -1;
    }
    int rc = pk_payload_list_fd(fd, cb, user, errbuf, errlen);
    close(fd);
    return rc;
}

static int objc_list_cb(const char *path, uint32_t mode, uint64_t size, void *user) {
    (void)mode;
    (void)size;
    NSMutableArray *arr = (__bridge NSMutableArray *)user;
    if (path) {
        NSString *s = [NSString stringWithUTF8String:path];
        if (s) [arr addObject:s];
    }
    return 0;
}

@implementation PKPayloadStreamer

+ (BOOL)extractPayloadAtPath:(NSString *)payloadPath
                 toDirectory:(NSString *)destDir
                       error:(NSError **)error {
    char errbuf[256] = {0};
    int rc = pk_payload_extract_file(payloadPath.fileSystemRepresentation,
                                     destDir.fileSystemRepresentation,
                                     errbuf, sizeof(errbuf));
    if (rc != 0) {
        if (error) {
            *error = [NSError errorWithDomain:@"com.apple.PackageKit.Payload"
                                         code:rc
                                     userInfo:@{ NSLocalizedDescriptionKey: [NSString stringWithUTF8String:errbuf] ?: @"Payload extraction failed" }];
        }
        return NO;
    }
    return YES;
}

+ (BOOL)extractPayloadFromFD:(int)fd
                 toDirectory:(NSString *)destDir
                       error:(NSError **)error {
    char errbuf[256] = {0};
    int rc = pk_payload_extract_fd(fd, destDir.fileSystemRepresentation, errbuf, sizeof(errbuf));
    if (rc != 0) {
        if (error) {
            *error = [NSError errorWithDomain:@"com.apple.PackageKit.Payload"
                                         code:rc
                                     userInfo:@{ NSLocalizedDescriptionKey: [NSString stringWithUTF8String:errbuf] ?: @"Payload extraction failed" }];
        }
        return NO;
    }
    return YES;
}

+ (nullable NSArray *)listPayloadFilesAtPath:(NSString *)payloadPath
                                                   error:(NSError **)error {
    NSMutableArray *files = [NSMutableArray array];
    char errbuf[256] = {0};
    int rc = pk_payload_list_file(payloadPath.fileSystemRepresentation,
                                  objc_list_cb, (__bridge void *)files,
                                  errbuf, sizeof(errbuf));
    if (rc != 0) {
        if (error) {
            *error = [NSError errorWithDomain:@"com.apple.PackageKit.Payload"
                                         code:rc
                                     userInfo:@{ NSLocalizedDescriptionKey: [NSString stringWithUTF8String:errbuf] ?: @"Payload listing failed" }];
        }
        return nil;
    }
    return files;
}

@end
