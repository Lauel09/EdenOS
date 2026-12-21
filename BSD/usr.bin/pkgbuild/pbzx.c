/* SPDX-License-Identifier: MPL-2.0 */
/*
 * pbzx.c -- Streaming Apple PBZX encoder & decoder (<= 64 KiB streaming I/O buffers).
 *
 * Apple PBZX wire format:
 *   Header (12 bytes):
 *     [0..3]  magic = "pbzx" (0x70 0x62 0x7A 0x78)
 *     [4..11] uint64_t big-endian flags (initial chunk size / more-chunks flag 0x01000000)
 *   Repeated chunks until EOF (or flags bit 24 == 0):
 *     [0..7]  uint64_t big-endian flags / uncompressed chunk length (typically 0x01000000 = 16 MiB)
 *     [8..15] uint64_t big-endian compressed chunk length (comp_len)
 *     [16..16+comp_len-1] payload:
 *       - If starts with XZ magic (FD 37 7A 58 5A 00): XZ stream (decoded via liblzma)
 *       - Else if starts with gzip magic (1F 8B): gzip stream (decoded via zlib)
 *       - Else: raw uncompressed bytes
 */

#include "pbzx.h"

#include <errno.h>
#include <fcntl.h>
#include <lzma.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>

#define PBZX_IO_BUF_SIZE   65536U           /* <= 64 KiB streaming buffer */
#define PBZX_CHUNK_UNCOMP  (16U * 1024U * 1024U) /* 16 MiB = 0x01000000 */

static const uint8_t k_xz_magic[6] = { 0xFD, '7', 'z', 'X', 'Z', 0x00 };

static uint64_t rd_be64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++)
        v = (v << 8) | p[i];
    return v;
}

static void wr_be64(uint8_t *p, uint64_t v) {
    for (int i = 7; i >= 0; i--) {
        p[i] = (uint8_t)(v & 0xffU);
        v >>= 8;
    }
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

static int write_full(int fd, const uint8_t *buf, size_t n) {
    size_t sent = 0;
    while (sent < n) {
        ssize_t w = write(fd, buf + sent, n - sent);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        sent += (size_t)w;
    }
    return 0;
}

/* Stream-decode one XZ chunk of exact length comp_len (with initial prefix already read). */
static int decode_xz_chunk(int in_fd, int out_fd, const uint8_t *prefix, size_t prefix_len,
                           uint64_t comp_len, uint8_t *inbuf, uint8_t *outbuf) {
    lzma_stream strm = LZMA_STREAM_INIT;
    if (lzma_stream_decoder(&strm, UINT64_MAX, LZMA_CONCATENATED) != LZMA_OK)
        return -1;

    uint64_t rem = (comp_len >= prefix_len) ? (comp_len - prefix_len) : 0;
    bool first = true;
    int rc = 0;

    for (;;) {
        if (strm.avail_in == 0) {
            if (first && prefix_len > 0) {
                memcpy(inbuf, prefix, prefix_len);
                strm.next_in = inbuf;
                strm.avail_in = prefix_len;
                first = false;
            } else if (rem > 0) {
                size_t want = (rem > PBZX_IO_BUF_SIZE) ? PBZX_IO_BUF_SIZE : (size_t)rem;
                ssize_t got = read_full(in_fd, inbuf, want);
                if (got <= 0) { rc = -1; break; }
                rem -= (uint64_t)got;
                strm.next_in = inbuf;
                strm.avail_in = (size_t)got;
            }
        }

        lzma_action action = (rem == 0 && strm.avail_in == 0) ? LZMA_FINISH : LZMA_RUN;
        strm.next_out = outbuf;
        strm.avail_out = PBZX_IO_BUF_SIZE;

        lzma_ret lr = lzma_code(&strm, action);
        size_t produced = PBZX_IO_BUF_SIZE - strm.avail_out;
        if (produced > 0) {
            if (write_full(out_fd, outbuf, produced) != 0) { rc = -1; break; }
        }
        if (lr == LZMA_STREAM_END) {
            /* Drain any trailing bytes of the chunk if rem > 0 */
            while (rem > 0) {
                size_t want = (rem > PBZX_IO_BUF_SIZE) ? PBZX_IO_BUF_SIZE : (size_t)rem;
                ssize_t got = read_full(in_fd, inbuf, want);
                if (got <= 0) break;
                rem -= (uint64_t)got;
            }
            break;
        }
        if (lr != LZMA_OK) { rc = -1; break; }
    }

    lzma_end(&strm);
    return rc;
}

/* Stream-decode one gzip chunk of exact length comp_len. */
static int decode_gzip_chunk(int in_fd, int out_fd, const uint8_t *prefix, size_t prefix_len,
                             uint64_t comp_len, uint8_t *inbuf, uint8_t *outbuf) {
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    if (inflateInit2(&zs, 15 + 32) != Z_OK)
        return -1;

    uint64_t rem = (comp_len >= prefix_len) ? (comp_len - prefix_len) : 0;
    bool first = true;
    int rc = 0;

    for (;;) {
        if (zs.avail_in == 0) {
            if (first && prefix_len > 0) {
                memcpy(inbuf, prefix, prefix_len);
                zs.next_in = inbuf;
                zs.avail_in = (uInt)prefix_len;
                first = false;
            } else if (rem > 0) {
                size_t want = (rem > PBZX_IO_BUF_SIZE) ? PBZX_IO_BUF_SIZE : (size_t)rem;
                ssize_t got = read_full(in_fd, inbuf, want);
                if (got <= 0) { rc = -1; break; }
                rem -= (uint64_t)got;
                zs.next_in = inbuf;
                zs.avail_in = (uInt)got;
            } else {
                break;
            }
        }

        zs.next_out = outbuf;
        zs.avail_out = PBZX_IO_BUF_SIZE;
        int zr = inflate(&zs, Z_NO_FLUSH);
        size_t produced = PBZX_IO_BUF_SIZE - zs.avail_out;
        if (produced > 0) {
            if (write_full(out_fd, outbuf, produced) != 0) { rc = -1; break; }
        }
        if (zr == Z_STREAM_END) break;
        if (zr != Z_OK && zr != Z_BUF_ERROR) { rc = -1; break; }
    }

    inflateEnd(&zs);
    return rc;
}

int pbzx_decode_fd(int in_fd, int out_fd) {
    uint8_t *inbuf = malloc(PBZX_IO_BUF_SIZE);
    uint8_t *outbuf = malloc(PBZX_IO_BUF_SIZE);
    if (!inbuf || !outbuf) {
        free(inbuf);
        free(outbuf);
        return -1;
    }

    uint8_t hdr[12];
    ssize_t hgot = read_full(in_fd, hdr, sizeof(hdr));
    if (hgot <= 0) {
        free(inbuf);
        free(outbuf);
        return (hgot == 0) ? 0 : -1;
    }

    int rc = 0;
    if (hgot == 12 && memcmp(hdr, "pbzx", 4) == 0) {
        uint64_t flags = rd_be64(hdr + 4);
        while (flags & (1ULL << 24)) {
            uint8_t chdr[16];
            ssize_t cgot = read_full(in_fd, chdr, sizeof(chdr));
            if (cgot == 0) break;
            if (cgot != 16) { rc = -1; break; }

            flags = rd_be64(chdr + 0);
            uint64_t comp_len = rd_be64(chdr + 8);
            if (comp_len == 0) continue;

            uint8_t peek[6];
            size_t peek_n = (comp_len < sizeof(peek)) ? (size_t)comp_len : sizeof(peek);
            if (read_full(in_fd, peek, peek_n) != (ssize_t)peek_n) { rc = -1; break; }

            if (peek_n == 6 && memcmp(peek, k_xz_magic, 6) == 0) {
                rc = decode_xz_chunk(in_fd, out_fd, peek, peek_n, comp_len, inbuf, outbuf);
            } else if (peek_n >= 2 && peek[0] == 0x1F && peek[1] == 0x8B) {
                rc = decode_gzip_chunk(in_fd, out_fd, peek, peek_n, comp_len, inbuf, outbuf);
            } else {
                /* Uncompressed raw chunk */
                if (write_full(out_fd, peek, peek_n) != 0) { rc = -1; break; }
                uint64_t rem = comp_len - peek_n;
                while (rem > 0) {
                    size_t want = (rem > PBZX_IO_BUF_SIZE) ? PBZX_IO_BUF_SIZE : (size_t)rem;
                    ssize_t got = read_full(in_fd, inbuf, want);
                    if (got <= 0) { rc = -1; break; }
                    if (write_full(out_fd, inbuf, (size_t)got) != 0) { rc = -1; break; }
                    rem -= (uint64_t)got;
                }
            }
            if (rc != 0) break;
        }
    } else if (hgot >= 6 && memcmp(hdr, k_xz_magic, 6) == 0) {
        /* Raw XZ stream */
        lzma_stream strm = LZMA_STREAM_INIT;
        if (lzma_stream_decoder(&strm, UINT64_MAX, LZMA_CONCATENATED) != LZMA_OK) {
            rc = -1;
        } else {
            memcpy(inbuf, hdr, (size_t)hgot);
            strm.next_in = inbuf;
            strm.avail_in = (size_t)hgot;
            bool eof = false;
            for (;;) {
                if (strm.avail_in == 0 && !eof) {
                    ssize_t got = read(in_fd, inbuf, PBZX_IO_BUF_SIZE);
                    if (got < 0) { rc = -1; break; }
                    if (got == 0) eof = true;
                    strm.next_in = inbuf;
                    strm.avail_in = (size_t)got;
                }
                strm.next_out = outbuf;
                strm.avail_out = PBZX_IO_BUF_SIZE;
                lzma_ret lr = lzma_code(&strm, eof ? LZMA_FINISH : LZMA_RUN);
                size_t prod = PBZX_IO_BUF_SIZE - strm.avail_out;
                if (prod > 0 && write_full(out_fd, outbuf, prod) != 0) { rc = -1; break; }
                if (lr == LZMA_STREAM_END) break;
                if (lr != LZMA_OK) { rc = -1; break; }
            }
            lzma_end(&strm);
        }
    } else if (hgot >= 2 && hdr[0] == 0x1F && hdr[1] == 0x8B) {
        /* Raw gzip stream */
        z_stream zs;
        memset(&zs, 0, sizeof(zs));
        if (inflateInit2(&zs, 15 + 32) != Z_OK) {
            rc = -1;
        } else {
            memcpy(inbuf, hdr, (size_t)hgot);
            zs.next_in = inbuf;
            zs.avail_in = (uInt)hgot;
            bool eof = false;
            for (;;) {
                if (zs.avail_in == 0 && !eof) {
                    ssize_t got = read(in_fd, inbuf, PBZX_IO_BUF_SIZE);
                    if (got < 0) { rc = -1; break; }
                    if (got == 0) eof = true;
                    zs.next_in = inbuf;
                    zs.avail_in = (uInt)got;
                }
                zs.next_out = outbuf;
                zs.avail_out = PBZX_IO_BUF_SIZE;
                int zr = inflate(&zs, Z_NO_FLUSH);
                size_t prod = PBZX_IO_BUF_SIZE - zs.avail_out;
                if (prod > 0 && write_full(out_fd, outbuf, prod) != 0) { rc = -1; break; }
                if (zr == Z_STREAM_END || (eof && zs.avail_in == 0)) break;
                if (zr != Z_OK && zr != Z_BUF_ERROR) { rc = -1; break; }
            }
            inflateEnd(&zs);
        }
    } else {
        /* Plain uncompressed stream */
        if (write_full(out_fd, hdr, (size_t)hgot) != 0) {
            rc = -1;
        } else {
            ssize_t got;
            while ((got = read(in_fd, inbuf, PBZX_IO_BUF_SIZE)) > 0) {
                if (write_full(out_fd, inbuf, (size_t)got) != 0) { rc = -1; break; }
            }
            if (got < 0) rc = -1;
        }
    }

    free(inbuf);
    free(outbuf);
    return rc;
}

/*
 * Streaming PBZX+XZ encoder: reads <= 16 MiB chunks from in_fd (in 64 KiB slices),
 * compresses each chunk to a temporary buffer/file via liblzma (CRC64), and writes
 * the 16-byte big-endian (flags, comp_len) header + compressed chunk to out_fd.
 */
int pbzx_encode_fd(int in_fd, int out_fd) {
    uint8_t hdr[12];
    memcpy(hdr, "pbzx", 4);
    wr_be64(hdr + 4, (uint64_t)PBZX_CHUNK_UNCOMP);
    if (write_full(out_fd, hdr, sizeof(hdr)) != 0)
        return -1;

    uint8_t *inbuf = malloc(PBZX_IO_BUF_SIZE);
    uint8_t *outbuf = malloc(PBZX_IO_BUF_SIZE);
    if (!inbuf || !outbuf) {
        free(inbuf);
        free(outbuf);
        return -1;
    }

    int rc = 0;
    bool eof = false;
    while (!eof) {
        /* Use a small unlinked temp file to hold one compressed chunk so RAM stays <= 64 KiB */
        char tmpl[] = "/tmp/pbzx_chunk_XXXXXX";
        int tmpfd = mkstemp(tmpl);
        if (tmpfd < 0) { rc = -1; break; }
        unlink(tmpl);

        lzma_stream strm = LZMA_STREAM_INIT;
        if (lzma_easy_encoder(&strm, 6, LZMA_CHECK_CRC64) != LZMA_OK) {
            close(tmpfd);
            rc = -1;
            break;
        }

        uint64_t chunk_in = 0;
        uint64_t chunk_out = 0;

        while (chunk_in < PBZX_CHUNK_UNCOMP) {
            size_t want = PBZX_IO_BUF_SIZE;
            if (PBZX_CHUNK_UNCOMP - chunk_in < want)
                want = (size_t)(PBZX_CHUNK_UNCOMP - chunk_in);
            ssize_t got = read(in_fd, inbuf, want);
            if (got < 0) {
                if (errno == EINTR) continue;
                rc = -1;
                break;
            }
            if (got == 0) {
                eof = true;
                break;
            }
            chunk_in += (uint64_t)got;
            strm.next_in = inbuf;
            strm.avail_in = (size_t)got;
            while (strm.avail_in > 0) {
                strm.next_out = outbuf;
                strm.avail_out = PBZX_IO_BUF_SIZE;
                lzma_ret lr = lzma_code(&strm, LZMA_RUN);
                if (lr != LZMA_OK) { rc = -1; break; }
                size_t prod = PBZX_IO_BUF_SIZE - strm.avail_out;
                if (prod > 0) {
                    if (write_full(tmpfd, outbuf, prod) != 0) { rc = -1; break; }
                    chunk_out += prod;
                }
            }
            if (rc != 0) break;
        }

        if (rc == 0 && chunk_in > 0) {
            strm.next_in = NULL;
            strm.avail_in = 0;
            for (;;) {
                strm.next_out = outbuf;
                strm.avail_out = PBZX_IO_BUF_SIZE;
                lzma_ret lr = lzma_code(&strm, LZMA_FINISH);
                size_t prod = PBZX_IO_BUF_SIZE - strm.avail_out;
                if (prod > 0) {
                    if (write_full(tmpfd, outbuf, prod) != 0) { rc = -1; break; }
                    chunk_out += prod;
                }
                if (lr == LZMA_STREAM_END) break;
                if (lr != LZMA_OK) { rc = -1; break; }
            }
        }
        lzma_end(&strm);

        if (rc == 0 && chunk_in > 0) {
            uint8_t chdr[16];
            /* Apple sets flags = PBZX_CHUNK_UNCOMP (bit 24 set) if more chunks follow,
               else flags = chunk_in (bit 24 clear if < 16 MiB, or 0x01000000 if exact). */
            uint64_t cflags = eof ? (chunk_in & 0x00FFFFFFULL) : (uint64_t)PBZX_CHUNK_UNCOMP;
            if (cflags == 0) cflags = (uint64_t)PBZX_CHUNK_UNCOMP;
            wr_be64(chdr + 0, cflags);
            wr_be64(chdr + 8, chunk_out);
            if (write_full(out_fd, chdr, sizeof(chdr)) != 0) {
                rc = -1;
            } else {
                lseek(tmpfd, 0, SEEK_SET);
                ssize_t got;
                while ((got = read(tmpfd, outbuf, PBZX_IO_BUF_SIZE)) > 0) {
                    if (write_full(out_fd, outbuf, (size_t)got) != 0) { rc = -1; break; }
                }
                if (got < 0) rc = -1;
            }
        }
        close(tmpfd);
        if (rc != 0) break;
    }

    free(inbuf);
    free(outbuf);
    return rc;
}

int pbzx_encode_file(const char *in_path, const char *out_path) {
    int in_fd = open(in_path, O_RDONLY);
    if (in_fd < 0) return -1;
    int out_fd = open(out_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out_fd < 0) { close(in_fd); return -1; }
    int rc = pbzx_encode_fd(in_fd, out_fd);
    close(in_fd);
    close(out_fd);
    return rc;
}

int pbzx_decode_file(const char *in_path, const char *out_path) {
    int in_fd = open(in_path, O_RDONLY);
    if (in_fd < 0) return -1;
    int out_fd = open(out_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out_fd < 0) { close(in_fd); return -1; }
    int rc = pbzx_decode_fd(in_fd, out_fd);
    close(in_fd);
    close(out_fd);
    return rc;
}
