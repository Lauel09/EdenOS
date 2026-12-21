/* SPDX-License-Identifier: MPL-2.0 */
/* Shared ELOG v1/v2 wire, zstd block (.elog2), Bloom64, and policy page definitions. */

#ifndef EDEN_ELOG_WIRE_H
#define EDEN_ELOG_WIRE_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#define ELOG_MAGIC_0 0x45u /* 'E' */
#define ELOG_MAGIC_1 0x4Cu /* 'L' */
#define ELOG_MAGIC_2 0x4Fu /* 'O' */
#define ELOG_MAGIC_3 0x47u /* 'G' */

#define ELOG_VERSION_V1 1u
#define ELOG_VERSION_V2 2u
#define ELOG_HEADER_SIZE_V1 80u
#define ELOG_HEADER_SIZE_V2 94u
#define ELOG_TRAILER_SIZE 4u
#define ELOG_MIN_FRAME_V1 84u
#define ELOG_MIN_FRAME_V2 98u
#define ELOG_MAX_FRAME_SIZE 8192u

#define ELOG_MAX_SUB 255u
#define ELOG_MAX_CAT 255u
#define ELOG_MAX_PROC 255u
#define ELOG_MAX_MSG 4096u
#define ELOG_MAX_SPNAME 255u

#define ELOG_FLAG_DROPPED_BEFORE 0x01u

/* Sources */
#define ELOG_SOURCE_KERNEL   0u
#define ELOG_SOURCE_OS_LOG   1u
#define ELOG_SOURCE_SIGNPOST 2u
#define ELOG_SOURCE_SYSLOG   3u
#define ELOG_SOURCE_ACTIVITY 4u

/* Levels */
#define ELOG_LEVEL_DEBUG   0u
#define ELOG_LEVEL_INFO    1u
#define ELOG_LEVEL_DEFAULT 2u
#define ELOG_LEVEL_ERROR   3u
#define ELOG_LEVEL_FAULT   4u

/* Signpost types (ELOG v2 wire) */
#define ELOG_SP_TYPE_NONE  0u
#define ELOG_SP_TYPE_EVENT 1u
#define ELOG_SP_TYPE_BEGIN 2u
#define ELOG_SP_TYPE_END   3u

/* Signpost scopes */
#define ELOG_SP_SCOPE_NONE    0u
#define ELOG_SP_SCOPE_THREAD  1u
#define ELOG_SP_SCOPE_PROCESS 2u
#define ELOG_SP_SCOPE_SYSTEM  3u

/* Zstd block header on disk (.elog2) */
#define ELOG_ZBLK_MAGIC 0x325A4C45u /* "ELZ2" LE */
#define ELOG_ZBLK_HDR_SIZE 24u
#define ELOG_ZBLK_RAW_CAP (256u * 1024u)

/* Default paths */
#define ELOG_SOCK_PATH        "/var/run/logd.sock"
#define ELOG_STREAM_SOCK_PATH "/var/run/logd.stream.sock"
#define ELOG_SYSLOG_SOCK_PATH "/var/run/syslog"
#define ELOG_POLICY_PATH      "/var/run/logd.policy"
#define ELOG_CONF_PATH        "/etc/eden/log.conf"
#define ELOG_DIAG_DIR         "/var/db/diagnostics"

/* Shared read-only mmap policy page (/var/run/logd.policy) */
#define ELOG_POLICY_MAGIC   0x50474C45u /* "ELGP" */
#define ELOG_POLICY_VERSION 1u
#define ELOG_POLICY_MAX_SUB 64u
#define ELOG_POLICY_INHERIT 0xFFu

typedef struct {
    char subsystem[64];
    uint8_t level;        /* 0..4 or 0xFF=inherit */
    uint8_t persist;      /* 0..4 or 0xFF=inherit */
    uint8_t private_data; /* 0=redact, 1=disclose, 0xFF=inherit */
    uint8_t in_use;       /* 1=active, 0=empty */
} elog_policy_sub_t;

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t generation;
    uint8_t  private_data;    /* 0=redact <private> (default), 1=disclose */
    uint8_t  default_level;   /* 0=debug, 1=info, 2=default */
    uint8_t  default_persist; /* 2=default (Persist), 1=info */
    uint8_t  reserved0;
    uint32_t sub_count;
    uint32_t reserved1[3];
    elog_policy_sub_t subs[ELOG_POLICY_MAX_SUB];
} elog_policy_page_t;

/* Parsed view into an ELOG v1/v2 frame (pointers reference caller's frame buffer) */
typedef struct {
    uint8_t  version;
    uint8_t  flags;
    uint8_t  source;
    uint8_t  level;
    uint64_t boot_id;
    uint64_t seq;
    uint64_t mono_ns;
    uint64_t wall_ns;
    uint32_t pid;
    uint64_t tid;
    uint32_t uid;
    uint64_t activity_id;
    uint64_t parent_activity_id;
    uint64_t signpost_id;
    uint8_t  signpost_type;
    uint8_t  signpost_scope;
    uint16_t dropped_before;
    const char *subsystem;
    uint16_t sub_len;
    const char *category;
    uint16_t cat_len;
    const char *process;
    uint16_t proc_len;
    const char *message;
    uint16_t msg_len;
    const char *signpost_name;
    uint16_t spname_len;
} elog_parsed_t;

static inline uint16_t elog_get_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline uint32_t elog_get_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint64_t elog_get_u64_le(const uint8_t *p) {
    return (uint64_t)elog_get_u32_le(p) | ((uint64_t)elog_get_u32_le(p + 4) << 32);
}

static inline void elog_put_u16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static inline void elog_put_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static inline void elog_put_u64_le(uint8_t *p, uint64_t v) {
    elog_put_u32_le(p, (uint32_t)(v & 0xFFFFFFFFu));
    elog_put_u32_le(p + 4, (uint32_t)(v >> 32));
}

static inline uint32_t elog_crc32_c(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

/* 2-hash 64-bit Bloom filter bitmask for SQLite block pruning */
static inline uint64_t elog_bloom64_bytes(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h1 = 0xCBF29CE484222325ULL;
    uint64_t h2 = 0x9E3779B97F4A7C15ULL;
    for (size_t i = 0; i < len; i++) {
        h1 ^= (uint64_t)p[i];
        h1 *= 0x100000001B3ULL;
        h2 = (h2 ^ (uint64_t)p[i]) * 0xBF58476D1CE4E5B9ULL;
        h2 ^= (h2 >> 31);
    }
    return (1ULL << (h1 & 63u)) | (1ULL << (h2 & 63u));
}

static inline uint64_t elog_bloom64_u32(uint32_t v) {
    uint64_t x = (uint64_t)v * 0x9E3779B97F4A7C15ULL;
    uint64_t y = ((uint64_t)v ^ (x >> 32)) * 0xBF58476D1CE4E5B9ULL;
    return (1ULL << (x & 63u)) | (1ULL << ((y >> 27) & 63u));
}

/* Returns expected total frame length (including CRC32) or 0 if invalid/truncated. */
static inline size_t elog_frame_expected_len(const uint8_t *buf, size_t avail) {
    if (avail < ELOG_MIN_FRAME_V1)
        return 0;
    if (buf[0] != ELOG_MAGIC_0 || buf[1] != ELOG_MAGIC_1 ||
        buf[2] != ELOG_MAGIC_2 || buf[3] != ELOG_MAGIC_3)
        return 0;
    uint8_t ver = buf[4];
    uint16_t sub_len = elog_get_u16_le(buf + 72);
    uint16_t cat_len = elog_get_u16_le(buf + 74);
    uint16_t proc_len = elog_get_u16_le(buf + 76);
    uint16_t msg_len = elog_get_u16_le(buf + 78);
    if (sub_len > ELOG_MAX_SUB || cat_len > ELOG_MAX_CAT ||
        proc_len > ELOG_MAX_PROC || msg_len > ELOG_MAX_MSG)
        return 0;
    size_t total = 0;
    if (ver == ELOG_VERSION_V1) {
        total = ELOG_HEADER_SIZE_V1 + (size_t)sub_len + cat_len + proc_len + msg_len + ELOG_TRAILER_SIZE;
    } else if (ver == ELOG_VERSION_V2) {
        if (avail < ELOG_MIN_FRAME_V2)
            return 0;
        uint16_t spname_len = elog_get_u16_le(buf + 92);
        if (spname_len > ELOG_MAX_SPNAME)
            return 0;
        total = ELOG_HEADER_SIZE_V2 + (size_t)sub_len + cat_len + proc_len + msg_len + spname_len + ELOG_TRAILER_SIZE;
    } else {
        return 0;
    }
    if (total > ELOG_MAX_FRAME_SIZE || total > avail)
        return 0;
    return total;
}

static inline bool elog_parse_frame(const uint8_t *buf, size_t len, elog_parsed_t *out, bool verify_crc) {
    size_t expect = elog_frame_expected_len(buf, len);
    if (expect == 0 || expect != len)
        return false;
    if (verify_crc) {
        uint32_t want = elog_get_u32_le(buf + len - ELOG_TRAILER_SIZE);
        uint32_t got = elog_crc32_c(buf, len - ELOG_TRAILER_SIZE);
        if (want != got)
            return false;
    }
    memset(out, 0, sizeof(*out));
    out->version = buf[4];
    out->flags = buf[5];
    out->source = buf[6];
    out->level = buf[7];
    out->boot_id = elog_get_u64_le(buf + 8);
    out->seq = elog_get_u64_le(buf + 16);
    out->mono_ns = elog_get_u64_le(buf + 24);
    out->wall_ns = elog_get_u64_le(buf + 32);
    out->pid = elog_get_u32_le(buf + 40);
    out->tid = elog_get_u64_le(buf + 44);
    out->uid = elog_get_u32_le(buf + 52);
    out->activity_id = elog_get_u64_le(buf + 56);
    out->signpost_id = elog_get_u64_le(buf + 64);
    out->sub_len = elog_get_u16_le(buf + 72);
    out->cat_len = elog_get_u16_le(buf + 74);
    out->proc_len = elog_get_u16_le(buf + 76);
    out->msg_len = elog_get_u16_le(buf + 78);

    size_t off = ELOG_HEADER_SIZE_V1;
    if (out->version == ELOG_VERSION_V2) {
        out->signpost_type = buf[80];
        out->signpost_scope = buf[81];
        out->dropped_before = elog_get_u16_le(buf + 82);
        out->parent_activity_id = elog_get_u64_le(buf + 84);
        out->spname_len = elog_get_u16_le(buf + 92);
        off = ELOG_HEADER_SIZE_V2;
    }
    out->subsystem = (const char *)(buf + off); off += out->sub_len;
    out->category  = (const char *)(buf + off); off += out->cat_len;
    out->process   = (const char *)(buf + off); off += out->proc_len;
    out->message   = (const char *)(buf + off); off += out->msg_len;
    out->signpost_name = (const char *)(buf + off);
    return true;
}

#endif /* EDEN_ELOG_WIRE_H */
