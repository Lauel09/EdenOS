/* SPDX-License-Identifier: MPL-2.0 */
/* Shared ELOG v1/v2 query, IPC, and .logarchive reader/collector for
 * OSLog.framework and /usr/bin/log.
 */

#include "elog_reader.h"
#include <errno.h>
#include <fcntl.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <zstd.h>

#define ELZ2_MAGIC 0x325A4C45u /* "ELZ2" LE */
#define ELZ2_HDR_SIZE 24u

static const char *ctl_socket_path(void) {
    const char *p = getenv("EDEN_LOGD_CTL");
    return (p && *p) ? p : "/var/run/logd.stream.sock";
}

static const char *default_store_dir(void) {
    const char *p = getenv("EDEN_LOGD_DIR");
    return (p && *p) ? p : "/var/db/diagnostics";
}

static int connect_ctl(int timeout_ms) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
#ifdef SO_NOSIGPIPE
    int one = 1;
    (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
    struct timeval tv;
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
    (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, ctl_socket_path(), sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static bool write_all(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = send(fd, p + off, len - off, 0);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        if (n == 0)
            return false;
        off += (size_t)n;
    }
    return true;
}

static ssize_t read_all_exact(int fd, void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = recv(fd, p + off, len - off, 0);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0)
            return (ssize_t)off;
        off += (size_t)n;
    }
    return (ssize_t)off;
}

static uint8_t *read_until_eof(int fd, size_t *out_len, size_t max_bytes) {
    size_t cap = 65536;
    size_t len = 0;
    uint8_t *buf = (uint8_t *)malloc(cap);
    if (!buf)
        return NULL;
    for (;;) {
        if (len + 16384 > cap) {
            if (cap >= max_bytes)
                break;
            size_t ncap = cap * 2;
            if (ncap > max_bytes)
                ncap = max_bytes;
            uint8_t *nb = (uint8_t *)realloc(buf, ncap);
            if (!nb) {
                free(buf);
                return NULL;
            }
            buf = nb;
            cap = ncap;
        }
        ssize_t n = recv(fd, buf + len, cap - len, 0);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (n == 0)
            break;
        len += (size_t)n;
    }
    *out_len = len;
    return buf;
}

static char *dup_slice(const char *p, uint16_t n) {
    char *s = (char *)malloc((size_t)n + 1);
    if (!s)
        return NULL;
    if (n > 0 && p)
        memcpy(s, p, n);
    s[n] = '\0';
    return s;
}

void elog_record_list_init(elog_record_list_t *list) {
    if (!list) return;
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

void elog_record_list_free(elog_record_list_t *list) {
    if (!list) return;
    for (size_t i = 0; i < list->count; i++) {
        free(list->items[i].subsystem);
        free(list->items[i].category);
        free(list->items[i].process);
        free(list->items[i].message);
        free(list->items[i].signpost_name);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->cap = 0;
}

static bool str_eq_slice(const char *needle, const char *hay, uint16_t hay_len) {
    size_t nlen = strlen(needle);
    return nlen == (size_t)hay_len && (nlen == 0 || memcmp(needle, hay, nlen) == 0);
}

static bool slice_contains(const char *hay, uint16_t hay_len, const char *needle) {
    size_t nlen = strlen(needle);
    if (nlen == 0) return true;
    if (nlen > (size_t)hay_len) return false;
    for (size_t i = 0; i + nlen <= (size_t)hay_len; i++) {
        if (memcmp(hay + i, needle, nlen) == 0)
            return true;
    }
    return false;
}

static bool record_matches_filter(const elog_parsed_t *r, const elog_query_filter_t *f) {
    if (!f)
        return true;
    if (f->start_wall_ns > 0 && r->wall_ns < f->start_wall_ns)
        return false;
    if (f->end_wall_ns > 0 && r->wall_ns > f->end_wall_ns)
        return false;
    if (f->level_mask != 0 && ((f->level_mask & (1u << r->level)) == 0))
        return false;
    if (f->source_mask != 0 && ((f->source_mask & (1u << r->source)) == 0))
        return false;
    if (f->has_pid && r->pid != f->pid)
        return false;
    if (f->subsystem && *f->subsystem && !str_eq_slice(f->subsystem, r->subsystem, r->sub_len))
        return false;
    if (f->category && *f->category && !str_eq_slice(f->category, r->category, r->cat_len))
        return false;
    if (f->process && *f->process && !str_eq_slice(f->process, r->process, r->proc_len))
        return false;
    if (f->signpost_name && *f->signpost_name && !str_eq_slice(f->signpost_name, r->signpost_name, r->spname_len))
        return false;
    if (f->message_contains && *f->message_contains && !slice_contains(r->message, r->msg_len, f->message_contains))
        return false;
    return true;
}

static bool record_list_append(elog_record_list_t *list, const elog_parsed_t *r) {
    if (list->count == list->cap) {
        size_t ncap = list->cap ? list->cap * 2 : 256;
        elog_owned_record_t *ni = (elog_owned_record_t *)realloc(list->items, ncap * sizeof(*ni));
        if (!ni)
            return false;
        list->items = ni;
        list->cap = ncap;
    }
    elog_owned_record_t *dst = &list->items[list->count];
    memset(dst, 0, sizeof(*dst));
    dst->version = r->version;
    dst->flags = r->flags;
    dst->source = r->source;
    dst->level = r->level;
    dst->boot_id = r->boot_id;
    dst->seq = r->seq;
    dst->mono_ns = r->mono_ns;
    dst->wall_ns = r->wall_ns;
    dst->pid = r->pid;
    dst->tid = r->tid;
    dst->uid = r->uid;
    dst->activity_id = r->activity_id;
    dst->parent_activity_id = r->parent_activity_id;
    dst->signpost_id = r->signpost_id;
    dst->signpost_type = r->signpost_type;
    dst->signpost_scope = r->signpost_scope;
    dst->dropped_before = r->dropped_before;
    dst->subsystem = dup_slice(r->subsystem, r->sub_len);
    dst->category = dup_slice(r->category, r->cat_len);
    dst->process = dup_slice(r->process, r->proc_len);
    dst->message = dup_slice(r->message, r->msg_len);
    dst->signpost_name = dup_slice(r->signpost_name, r->spname_len);
    list->count++;
    return true;
}

/* Simple open-addressing hash set for deduplicating (boot_id, seq) pairs */
typedef struct {
    uint64_t *keys;
    size_t cap;
} seq_dedup_t;

static void dedup_init(seq_dedup_t *d, size_t cap) {
    d->cap = cap;
    d->keys = (uint64_t *)calloc(cap, sizeof(uint64_t));
}

static void dedup_free(seq_dedup_t *d) {
    free(d->keys);
    d->keys = NULL;
    d->cap = 0;
}

static uint64_t make_seq_key(uint64_t boot_id, uint64_t seq) {
    uint64_t k = (boot_id * 0x9E3779B97F4A7C15ULL) ^ (seq + 1ULL);
    return k == 0 ? 1ULL : k;
}

static bool dedup_insert(seq_dedup_t *d, uint64_t boot_id, uint64_t seq) {
    if (!d->keys || seq == 0)
        return true;
    uint64_t k = make_seq_key(boot_id, seq);
    size_t mask = d->cap - 1;
    size_t idx = (size_t)(k ^ (k >> 33)) & mask;
    for (size_t probe = 0; probe < d->cap; probe++) {
        uint64_t cur = d->keys[idx];
        if (cur == 0) {
            d->keys[idx] = k;
            return true;
        }
        if (cur == k)
            return false;
        idx = (idx + 1) & mask;
    }
    return true;
}

bool elog_ctl_flush(void) {
    int fd = connect_ctl(10000);
    if (fd < 0)
        return false;
    bool ok = write_all(fd, "FLSH", 4);
    if (ok) {
        char ack[8];
        (void)read_all_exact(fd, ack, 3);
    }
    close(fd);
    return ok;
}

bool elog_ctl_config(const char *cmd, char *resp, size_t resp_cap) {
    if (!cmd)
        return false;
    int fd = connect_ctl(10000);
    if (fd < 0)
        return false;
    uint32_t clen = (uint32_t)strlen(cmd);
    uint8_t hdr[8];
    memcpy(hdr, "CONF", 4);
    elog_put_u32_le(hdr + 4, clen);
    bool ok = write_all(fd, hdr, 8) && (clen == 0 || write_all(fd, cmd, clen));
    if (ok && resp && resp_cap > 0) {
        size_t rlen = 0;
        uint8_t *rb = read_until_eof(fd, &rlen, resp_cap - 1);
        if (rb) {
            size_t cpy = rlen < resp_cap - 1 ? rlen : resp_cap - 1;
            memcpy(resp, rb, cpy);
            resp[cpy] = '\0';
            free(rb);
        } else {
            resp[0] = '\0';
        }
    }
    close(fd);
    return ok;
}

int elog_ctl_open_stream(void) {
    int fd = connect_ctl(10000);
    if (fd < 0)
        return -1;
    if (!write_all(fd, "STRM", 4)) {
        close(fd);
        return -1;
    }
    /* Clear receive timeout so live stream can block indefinitely waiting for records */
    struct timeval tv = { 0, 0 };
    (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    return fd;
}

int elog_read_stream_frame(int fd, uint8_t **buf_io, size_t *cap_io, uint32_t *len_out) {
    uint8_t lbuf[4];
    ssize_t n = read_all_exact(fd, lbuf, 4);
    if (n == 0)
        return 0;
    if (n < 4)
        return -1;
    uint32_t flen = elog_get_u32_le(lbuf);
    if (flen == 0 || flen > 65536u)
        return -1;
    if (*cap_io < flen) {
        uint8_t *nb = (uint8_t *)realloc(*buf_io, flen);
        if (!nb)
            return -1;
        *buf_io = nb;
        *cap_io = flen;
    }
    n = read_all_exact(fd, *buf_io, flen);
    if (n != (ssize_t)flen)
        return -1;
    *len_out = flen;
    return 1;
}

bool elog_ctl_read_stats(elog_stats_v2_t *out) {
    if (!out)
        return false;
    memset(out, 0, sizeof(*out));
    int fd = connect_ctl(10000);
    if (fd < 0)
        return false;
    if (!write_all(fd, "STAT", 4)) {
        close(fd);
        return false;
    }
    size_t len = 0;
    uint8_t *buf = read_until_eof(fd, &len, 4096);
    close(fd);
    if (!buf)
        return false;
    if (len < 140 || memcmp(buf, "ELST", 4) != 0) {
        free(buf);
        return false;
    }
    uint32_t ver = elog_get_u32_le(buf + 4);
    out->boot_id        = elog_get_u64_le(buf + 8);
    out->src_kernel     = elog_get_u64_le(buf + 16);
    out->src_os_log     = elog_get_u64_le(buf + 24);
    out->src_signpost   = elog_get_u64_le(buf + 32);
    out->src_syslog     = elog_get_u64_le(buf + 40);
    out->lvl_debug      = elog_get_u64_le(buf + 48);
    out->lvl_info       = elog_get_u64_le(buf + 56);
    out->lvl_default    = elog_get_u64_le(buf + 64);
    out->lvl_error      = elog_get_u64_le(buf + 72);
    out->lvl_fault      = elog_get_u64_le(buf + 80);
    /* buf+88 is ring_bytes */
    out->ring_count     = elog_get_u64_le(buf + 96);
    out->ring_dropped   = elog_get_u64_le(buf + 104);
    out->persist_bytes  = elog_get_u64_le(buf + 112);
    out->persist_written = elog_get_u64_le(buf + 120);
    out->bad_frames     = elog_get_u64_le(buf + 128);
    if (ver >= 2 && len >= 156) {
        out->src_activity   = elog_get_u64_le(buf + 136);
        out->client_dropped = elog_get_u64_le(buf + 144);
    }
    out->total_ingested = out->src_kernel + out->src_os_log + out->src_signpost +
                          out->src_syslog + out->src_activity;
    out->ring_capacity = 65536u;
    free(buf);
    return true;
}

static void ingest_concat_frames(const uint8_t *buf, size_t len, bool length_prefixed,
                                 const elog_query_filter_t *filter,
                                 seq_dedup_t *dedup, elog_record_list_t *out) {
    size_t off = 0;
    while (off < len) {
        const uint8_t *fp = NULL;
        size_t flen = 0;
        if (length_prefixed) {
            if (off + 4 > len)
                break;
            uint32_t l = elog_get_u32_le(buf + off);
            off += 4;
            if (l == 0 || off + l > len)
                break;
            fp = buf + off;
            flen = l;
            off += l;
        } else {
            size_t elen = elog_frame_expected_len(buf + off, len - off);
            if (elen == 0 || off + elen > len)
                break;
            fp = buf + off;
            flen = elen;
            off += elen;
        }
        elog_parsed_t r;
        if (elog_parse_frame(fp, flen, &r, true)) {
            if (record_matches_filter(&r, filter)) {
                if (!dedup || dedup_insert(dedup, r.boot_id, r.seq))
                    (void)record_list_append(out, &r);
            }
        }
    }
}

bool elog_ctl_read_ring(const elog_query_filter_t *filter, elog_record_list_t *out) {
    int fd = connect_ctl(10000);
    if (fd < 0)
        return false;
    if (!write_all(fd, "RING", 4)) {
        close(fd);
        return false;
    }
    size_t len = 0;
    uint8_t *buf = read_until_eof(fd, &len, 32u * 1024u * 1024u);
    close(fd);
    if (!buf)
        return false;
    ingest_concat_frames(buf, len, false, filter, NULL, out);
    free(buf);
    return true;
}

static int cmp_records_asc(const void *a, const void *b) {
    const elog_owned_record_t *ra = (const elog_owned_record_t *)a;
    const elog_owned_record_t *rb = (const elog_owned_record_t *)b;
    if (ra->wall_ns != rb->wall_ns)
        return ra->wall_ns < rb->wall_ns ? -1 : 1;
    if (ra->mono_ns != rb->mono_ns)
        return ra->mono_ns < rb->mono_ns ? -1 : 1;
    if (ra->seq != rb->seq)
        return ra->seq < rb->seq ? -1 : 1;
    return 0;
}

static int cmp_records_desc(const void *a, const void *b) {
    return cmp_records_asc(b, a);
}

static void resolve_seg_path(const char *store_dir, const char *db_path, char *out, size_t outsz) {
    if (db_path[0] == '/') {
        snprintf(out, outsz, "%s", db_path);
    } else {
        snprintf(out, outsz, "%s/%s", store_dir, db_path);
    }
}

static void read_zstd_block(const char *seg_path, uint64_t file_offset,
                            uint32_t comp_len, uint32_t raw_len,
                            const elog_query_filter_t *filter,
                            seq_dedup_t *dedup, elog_record_list_t *out) {
    int fd = open(seg_path, O_RDONLY);
    if (fd < 0)
        return;
    uint8_t hdr[ELZ2_HDR_SIZE];
    if (pread(fd, hdr, sizeof(hdr), (off_t)file_offset) != (ssize_t)sizeof(hdr)) {
        close(fd);
        return;
    }
    uint32_t magic = elog_get_u32_le(hdr);
    uint32_t h_raw = elog_get_u32_le(hdr + 4);
    uint32_t h_comp = elog_get_u32_le(hdr + 8);
    uint32_t h_crc = elog_get_u32_le(hdr + 12);
    if (magic != ELZ2_MAGIC || h_comp != comp_len || h_raw != raw_len ||
        h_comp == 0 || h_raw == 0 || h_raw > 4u * 1024u * 1024u) {
        close(fd);
        return;
    }
    uint8_t *cbuf = (uint8_t *)malloc(h_comp);
    uint8_t *rbuf = (uint8_t *)malloc(h_raw);
    if (!cbuf || !rbuf) {
        free(cbuf);
        free(rbuf);
        close(fd);
        return;
    }
    if (pread(fd, cbuf, h_comp, (off_t)(file_offset + ELZ2_HDR_SIZE)) == (ssize_t)h_comp) {
        if (elog_crc32_c(cbuf, h_comp) == h_crc) {
            size_t dsz = ZSTD_decompress(rbuf, h_raw, cbuf, h_comp);
            if (!ZSTD_isError(dsz) && dsz == h_raw) {
                ingest_concat_frames(rbuf, dsz, true, filter, dedup, out);
            }
        }
    }
    free(cbuf);
    free(rbuf);
    close(fd);
}

bool elog_query_store(const char *store_dir, bool live_store,
                      const elog_query_filter_t *filter,
                      elog_record_list_t *out,
                      char *errbuf, size_t errsz) {
    if (!out)
        return false;
    const char *dir = (store_dir && *store_dir) ? store_dir : default_store_dir();

    if (live_store) {
        (void)elog_ctl_flush();
    }

    seq_dedup_t dedup;
    dedup_init(&dedup, 131072u);

    char db_path[1024];
    snprintf(db_path, sizeof(db_path), "%s/index.sqlite3", dir);

    sqlite3 *db = NULL;
    int rc = sqlite3_open_v2(db_path, &db, SQLITE_OPEN_READONLY, NULL);
    if (rc == SQLITE_OK && db) {
        (void)sqlite3_busy_timeout(db, 1000);

        char sql[1024];
        size_t pos = (size_t)snprintf(sql, sizeof(sql),
            "SELECT s.path, b.file_offset, b.compressed_len, b.raw_len "
            "FROM blocks b JOIN segments s ON s.seg_id = b.seg_id WHERE 1=1");
        if (filter && filter->start_wall_ns > 0)
            pos += (size_t)snprintf(sql + pos, sizeof(sql) - pos, " AND b.ts_last_ns >= ?");
        if (filter && filter->end_wall_ns > 0)
            pos += (size_t)snprintf(sql + pos, sizeof(sql) - pos, " AND b.ts_first_ns <= ?");
        if (filter && filter->level_mask != 0)
            pos += (size_t)snprintf(sql + pos, sizeof(sql) - pos, " AND (b.level_mask & ?) != 0");
        if (filter && filter->source_mask != 0)
            pos += (size_t)snprintf(sql + pos, sizeof(sql) - pos, " AND (b.source_mask & ?) != 0");
        if (filter && filter->has_pid)
            pos += (size_t)snprintf(sql + pos, sizeof(sql) - pos, " AND (b.pid_bloom64 & ?) = ?");
        if (filter && filter->subsystem && *filter->subsystem)
            pos += (size_t)snprintf(sql + pos, sizeof(sql) - pos, " AND (b.subsys_bloom64 & ?) = ?");
        if (filter && filter->category && *filter->category)
            pos += (size_t)snprintf(sql + pos, sizeof(sql) - pos, " AND (b.cat_bloom64 & ?) = ?");
        snprintf(sql + pos, sizeof(sql) - pos, " ORDER BY b.ts_first_ns ASC, b.block_id ASC;");

        sqlite3_stmt *st = NULL;
        if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK) {
            int bi = 1;
            if (filter && filter->start_wall_ns > 0)
                sqlite3_bind_int64(st, bi++, (sqlite3_int64)filter->start_wall_ns);
            if (filter && filter->end_wall_ns > 0)
                sqlite3_bind_int64(st, bi++, (sqlite3_int64)filter->end_wall_ns);
            if (filter && filter->level_mask != 0)
                sqlite3_bind_int(st, bi++, (int)filter->level_mask);
            if (filter && filter->source_mask != 0)
                sqlite3_bind_int(st, bi++, (int)filter->source_mask);
            if (filter && filter->has_pid) {
                uint64_t b = elog_bloom64_u32(filter->pid);
                sqlite3_bind_int64(st, bi++, (sqlite3_int64)b);
                sqlite3_bind_int64(st, bi++, (sqlite3_int64)b);
            }
            if (filter && filter->subsystem && *filter->subsystem) {
                uint64_t b = elog_bloom64_bytes((const uint8_t *)filter->subsystem, strlen(filter->subsystem));
                sqlite3_bind_int64(st, bi++, (sqlite3_int64)b);
                sqlite3_bind_int64(st, bi++, (sqlite3_int64)b);
            }
            if (filter && filter->category && *filter->category) {
                uint64_t b = elog_bloom64_bytes((const uint8_t *)filter->category, strlen(filter->category));
                sqlite3_bind_int64(st, bi++, (sqlite3_int64)b);
                sqlite3_bind_int64(st, bi++, (sqlite3_int64)b);
            }

            while (sqlite3_step(st) == SQLITE_ROW) {
                const char *sp = (const char *)sqlite3_column_text(st, 0);
                uint64_t foff = (uint64_t)sqlite3_column_int64(st, 1);
                uint32_t clen = (uint32_t)sqlite3_column_int(st, 2);
                uint32_t rlen = (uint32_t)sqlite3_column_int(st, 3);
                if (sp && *sp) {
                    char resolved[1024];
                    resolve_seg_path(dir, sp, resolved, sizeof(resolved));
                    read_zstd_block(resolved, foff, clen, rlen, filter, &dedup, out);
                }
            }
            sqlite3_finalize(st);
        }
        sqlite3_close(db);
    } else {
        if (db)
            sqlite3_close(db);
        if (!live_store) {
            if (errbuf && errsz > 0)
                snprintf(errbuf, errsz, "cannot open log archive index: %s", db_path);
            dedup_free(&dedup);
            return false;
        }
    }

    /* Merge live ring buffer entries so unpersisted recent records are always included */
    if (live_store) {
        int fd = connect_ctl(10000);
        if (fd >= 0) {
            if (write_all(fd, "RING", 4)) {
                size_t len = 0;
                uint8_t *buf = read_until_eof(fd, &len, 32u * 1024u * 1024u);
                if (buf) {
                    ingest_concat_frames(buf, len, false, filter, &dedup, out);
                    free(buf);
                }
            }
            close(fd);
        }
    }

    dedup_free(&dedup);

    if (out->count > 1) {
        qsort(out->items, out->count, sizeof(elog_owned_record_t),
              (filter && filter->reverse) ? cmp_records_desc : cmp_records_asc);
    }
    return true;
}

static bool copy_file_bytes(const char *src, const char *dst) {
    int in_fd = open(src, O_RDONLY);
    if (in_fd < 0)
        return false;
    int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out_fd < 0) {
        close(in_fd);
        return false;
    }
    uint8_t buf[65536];
    bool ok = true;
    for (;;) {
        ssize_t n = read(in_fd, buf, sizeof(buf));
        if (n < 0) {
            if (errno == EINTR) continue;
            ok = false;
            break;
        }
        if (n == 0)
            break;
        ssize_t woff = 0;
        while (woff < n) {
            ssize_t w = write(out_fd, buf + woff, (size_t)(n - woff));
            if (w < 0) {
                if (errno == EINTR) continue;
                ok = false;
                break;
            }
            woff += w;
        }
        if (!ok) break;
    }
    close(out_fd);
    close(in_fd);
    return ok;
}

bool elog_collect_archive(const char *store_dir, const char *output_path,
                          uint64_t since_wall_ns,
                          char *errbuf, size_t errsz) {
    if (!output_path || !*output_path) {
        if (errbuf && errsz) snprintf(errbuf, errsz, "missing output path");
        return false;
    }
    const char *dir = (store_dir && *store_dir) ? store_dir : default_store_dir();

    /* Flush live logd blocks first */
    (void)elog_ctl_flush();

    if (mkdir(output_path, 0755) != 0 && errno != EEXIST) {
        if (errbuf && errsz) snprintf(errbuf, errsz, "mkdir %s: %s", output_path, strerror(errno));
        return false;
    }
    char persist_dir[1024], special_dir[1024];
    snprintf(persist_dir, sizeof(persist_dir), "%s/Persist", output_path);
    snprintf(special_dir, sizeof(special_dir), "%s/Special", output_path);
    (void)mkdir(persist_dir, 0755);
    (void)mkdir(special_dir, 0755);

    /* Write Apple-compatible Info.plist */
    char plist_path[1024];
    snprintf(plist_path, sizeof(plist_path), "%s/Info.plist", output_path);
    FILE *pf = fopen(plist_path, "w");
    if (pf) {
        time_t now = time(NULL);
        fprintf(pf,
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
            "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
            "<plist version=\"1.0\">\n"
            "<dict>\n"
            "\t<key>OSLogArchiveVersion</key>\n"
            "\t<integer>4</integer>\n"
            "\t<key>EdenOSLogFormat</key>\n"
            "\t<string>ELOGv2</string>\n"
            "\t<key>CreatedUnixTime</key>\n"
            "\t<integer>%lld</integer>\n"
            "</dict>\n"
            "</plist>\n",
            (long long)now);
        fclose(pf);
    }

    char src_db_path[1024], dst_db_path[1024];
    snprintf(src_db_path, sizeof(src_db_path), "%s/index.sqlite3", dir);
    snprintf(dst_db_path, sizeof(dst_db_path), "%s/index.sqlite3", output_path);

    sqlite3 *src_db = NULL, *dst_db = NULL;
    if (sqlite3_open_v2(src_db_path, &src_db, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        if (errbuf && errsz) snprintf(errbuf, errsz, "cannot open %s", src_db_path);
        if (src_db) sqlite3_close(src_db);
        return false;
    }
    (void)sqlite3_busy_timeout(src_db, 2000);

    if (sqlite3_open_v2(dst_db_path, &dst_db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL) != SQLITE_OK) {
        if (errbuf && errsz) snprintf(errbuf, errsz, "cannot create %s", dst_db_path);
        sqlite3_close(src_db);
        if (dst_db) sqlite3_close(dst_db);
        return false;
    }

    /* Online SQLite backup copies consistent snapshot even while logd writes */
    sqlite3_backup *bk = sqlite3_backup_init(dst_db, "main", src_db, "main");
    if (!bk) {
        if (errbuf && errsz) snprintf(errbuf, errsz, "sqlite3_backup_init failed");
        sqlite3_close(dst_db);
        sqlite3_close(src_db);
        return false;
    }
    (void)sqlite3_backup_step(bk, -1);
    (void)sqlite3_backup_finish(bk);
    sqlite3_close(src_db);

    if (since_wall_ns > 0) {
        sqlite3_stmt *del_b = NULL;
        if (sqlite3_prepare_v2(dst_db, "DELETE FROM blocks WHERE ts_last_ns < ?;", -1, &del_b, NULL) == SQLITE_OK) {
            sqlite3_bind_int64(del_b, 1, (sqlite3_int64)since_wall_ns);
            (void)sqlite3_step(del_b);
            sqlite3_finalize(del_b);
        }
        (void)sqlite3_exec(dst_db,
            "DELETE FROM segments WHERE seg_id NOT IN (SELECT DISTINCT seg_id FROM blocks);",
            NULL, NULL, NULL);
    }

    /* Copy referenced segment files and rewrite paths to relative Persist/ or Special/ */
    sqlite3_stmt *sel = NULL;
    sqlite3_stmt *upd = NULL;
    if (sqlite3_prepare_v2(dst_db, "SELECT seg_id, tier, path FROM segments;", -1, &sel, NULL) == SQLITE_OK &&
        sqlite3_prepare_v2(dst_db, "UPDATE segments SET path = ? WHERE seg_id = ?;", -1, &upd, NULL) == SQLITE_OK) {
        while (sqlite3_step(sel) == SQLITE_ROW) {
            int64_t seg_id = sqlite3_column_int64(sel, 0);
            int tier = sqlite3_column_int(sel, 1);
            const char *spath = (const char *)sqlite3_column_text(sel, 2);
            if (!spath || !*spath) continue;
            const char *base = strrchr(spath, '/');
            base = base ? base + 1 : spath;
            const char *tdir = (tier == 1) ? "Special" : "Persist";
            char rel_path[512];
            char dst_seg[1024];
            snprintf(rel_path, sizeof(rel_path), "%s/%s", tdir, base);
            snprintf(dst_seg, sizeof(dst_seg), "%s/%s", output_path, rel_path);
            if (copy_file_bytes(spath, dst_seg)) {
                sqlite3_reset(upd);
                sqlite3_bind_text(upd, 1, rel_path, -1, SQLITE_TRANSIENT);
                sqlite3_bind_int64(upd, 2, seg_id);
                (void)sqlite3_step(upd);
            }
        }
    }
    if (sel) sqlite3_finalize(sel);
    if (upd) sqlite3_finalize(upd);
    (void)sqlite3_exec(dst_db, "PRAGMA journal_mode=DELETE;", NULL, NULL, NULL);
    sqlite3_close(dst_db);
    return true;
}
