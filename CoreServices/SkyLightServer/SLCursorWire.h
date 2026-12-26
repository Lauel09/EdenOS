/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Pure-C registered cursor wire records (P1-LIVE-80 slice 2d).
 * Request and reply layouts follow the host-measured cursor image routines. */
#ifndef SL_CURSOR_WIRE_H
#define SL_CURSOR_WIRE_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SL_CURSOR_RECORDS 128
#define SL_CURSOR_BITMAPS 0x40
#define SL_CURSOR_NAME_CAP 0x80

typedef struct sl_cursor_bitmap {
    int32_t w;
    int32_t h;
    uint8_t *px;
} sl_cursor_bitmap_t;

typedef struct sl_cursor_record {
    int used;
    uint32_t owner;
    int session;
    char name[SL_CURSOR_NAME_CAP + 1];
    float geometry[4];
    int bitmap_count;
    sl_cursor_bitmap_t bitmaps[SL_CURSOR_BITMAPS];
} sl_cursor_record_t;

typedef struct sl_cursor_registry {
    sl_cursor_record_t records[SL_CURSOR_RECORDS];
    uint32_t next_id;
} sl_cursor_registry_t;

static inline uint32_t sl_cursor_rd32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static inline void sl_cursor_wr32(uint8_t *p, uint32_t v) {
    memcpy(p, &v, sizeof(v));
}

static inline void sl_cursor_record_clear(sl_cursor_record_t *r) {
    for (int i = 0; i < r->bitmap_count; i++)
        free(r->bitmaps[i].px);
    memset(r, 0, sizeof(*r));
}

static inline void sl_cursor_registry_init(sl_cursor_registry_t *reg) {
    memset(reg, 0, sizeof(*reg));
    reg->next_id = 1;
}

static inline void sl_cursor_registry_owner_cleanup(sl_cursor_registry_t *reg, uint32_t owner) {
    for (int i = 0; i < SL_CURSOR_RECORDS; i++)
        if (reg->records[i].used && !reg->records[i].session && reg->records[i].owner == owner)
            sl_cursor_record_clear(&reg->records[i]);
}

static inline sl_cursor_record_t *sl_cursor_registry_find(sl_cursor_registry_t *reg, uint32_t owner,
                                                          const char *name) {
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < SL_CURSOR_RECORDS; i++) {
            sl_cursor_record_t *r = &reg->records[i];
            if (!r->used || strcmp(r->name, name) != 0)
                continue;
            if (pass ? r->session : (!r->session && r->owner == owner))
                return r;
        }
    }
    return NULL;
}

static inline int sl_cursor_name_ok(const uint8_t *msg, uint32_t msg_size, uint32_t at) {
    if (at >= msg_size)
        return 0;
    size_t n = (size_t)(msg_size - at);
    if (n > SL_CURSOR_NAME_CAP)
        n = SL_CURSOR_NAME_CAP;
    return memchr(msg + at, 0, n) != NULL;
}

/* RegisterCursorImages (30293). msg is the inline Mach message, ool/ool_size is
 * its single out-of-line pixel block. Returns 0 or a cursor error code. */
static inline int sl_cursor_register(sl_cursor_registry_t *reg, uint32_t owner, const uint8_t *msg,
                                     uint32_t msg_size, uint32_t bits, const uint8_t *ool,
                                     uint32_t ool_size, uint32_t *out_cursor_id) {
    if (!(bits & 0x80000000u) || msg_size < 0x64u || msg_size > 0x4e4u ||
        sl_cursor_rd32(msg + 0x18) != 1u)
        return -304;
    if (msg[0x27] != 1)
        return -300;
    uint32_t osz = sl_cursor_rd32(msg + 0x28);
    uint32_t nlen = sl_cursor_rd32(msg + 0x38);
    if (nlen > SL_CURSOR_NAME_CAP)
        return -304;
    uint32_t pad = (nlen + 3u) & ~3u;
    if (msg_size - 100u < nlen || msg_size < pad + 100u)
        return -304;
    uint32_t cnt = sl_cursor_rd32(msg + 0x3c + pad + 0x20);
    if (cnt > 0x100u || cnt > (msg_size - pad - 100u) >> 2 || msg_size - pad != cnt * 4u + 100u)
        return -304;
    if ((osz >> 2) != sl_cursor_rd32(msg + 0x3c + pad + 0x24 + cnt * 4u))
        return -300;
    if (!sl_cursor_name_ok(msg, msg_size, 0x3c))
        return -304;
    if (ool_size != osz)
        return -304;
    const uint8_t *b = msg + 0x3c + pad;
    const uint8_t *list = b + 0x24;
    const uint8_t *pix = ool;
    uint32_t npx = osz >> 2;
    uint32_t nb = cnt >> 2;
    if (nb > SL_CURSOR_BITMAPS)
        nb = SL_CURSOR_BITMAPS;
    sl_cursor_record_t tmp;
    memset(&tmp, 0, sizeof(tmp));
    for (uint32_t i = 0; i < nb; i++) {
        int32_t w = (int32_t)sl_cursor_rd32(list + 16u * i);
        int32_t h = (int32_t)sl_cursor_rd32(list + 16u * i + 4u);
        uint32_t off = sl_cursor_rd32(list + 16u * i + 8u);
        if (w < 0 || h < 0 || npx < off ||
            (uint64_t)(npx - off) < (uint64_t)((int64_t)w * (int64_t)h)) {
            sl_cursor_record_clear(&tmp);
            return 1001;
        }
        if (w == 0 || h == 0)
            continue;
        uint64_t bytes64 = (uint64_t)w * (uint64_t)h * 4u;
        if (bytes64 > SIZE_MAX) {
            sl_cursor_record_clear(&tmp);
            return 1001;
        }
        size_t bytes = (size_t)bytes64;
        uint8_t *copy = (uint8_t *)malloc(bytes);
        if (copy == NULL) {
            sl_cursor_record_clear(&tmp);
            return 1000;
        }
        memcpy(copy, pix + (size_t)off * 4u, bytes);
        tmp.bitmaps[tmp.bitmap_count].w = w;
        tmp.bitmaps[tmp.bitmap_count].h = h;
        tmp.bitmaps[tmp.bitmap_count].px = copy;
        tmp.bitmap_count++;
    }
    for (int i = 0; i < 4; i++) {
        uint32_t u = sl_cursor_rd32(b + 8 + 4 * i);
        memcpy(&tmp.geometry[i], &u, 4);
    }
    uint32_t cursor_id = 0;
    if (b[4])
        cursor_id = reg->next_id++;
    const char *name = (const char *)msg + 0x3c;
    if (name[0] != '\0') {
        sl_cursor_record_t *r = sl_cursor_registry_find(reg, owner, name);
        if (r == NULL) {
            for (int i = 0; i < SL_CURSOR_RECORDS; i++) {
                if (!reg->records[i].used) {
                    r = &reg->records[i];
                    break;
                }
            }
        }
        if (r != NULL) {
            if (r->used)
                sl_cursor_record_clear(r);
            *r = tmp;
            r->used = 1;
            r->owner = owner;
            r->session = b[0] != 0;
            strncpy(r->name, name, SL_CURSOR_NAME_CAP);
            r->name[SL_CURSOR_NAME_CAP] = '\0';
            memset(&tmp, 0, sizeof(tmp));
        }
    }
    sl_cursor_record_clear(&tmp);
    if (out_cursor_id != NULL)
        *out_cursor_id = cursor_id;
    return 0;
}

/* GetRegisteredCursorImages (30294) reply: msg_buf carries the inline message
 * (0x54 + 16*n bytes) and ool_buf the concatenated pixels. Returns 0 or an error
 * code. On success the caller sends the two buffers and frees both. */
static inline int sl_cursor_get_reply(sl_cursor_registry_t *reg, uint32_t owner, const uint8_t *req,
                                      uint32_t req_size, uint32_t bits, uint8_t **out_msg,
                                      uint32_t *out_msg_size, uint8_t **out_ool,
                                      uint32_t *out_ool_size) {
    if ((bits & 0x80000000u) || req_size < 0x2cu || req_size > 0xacu)
        return -304;
    uint32_t nlen = sl_cursor_rd32(req + 0x24);
    uint32_t pad = (nlen + 3u) & ~3u;
    if (nlen > SL_CURSOR_NAME_CAP || req_size - 0x2cu < nlen || req_size != pad + 0x2cu)
        return -304;
    if (!sl_cursor_name_ok(req, req_size, 0x28))
        return -304;
    uint32_t maxb = sl_cursor_rd32(req + 0x28 + pad);
    if (maxb > 0x100u)
        maxb = 0x100u;
    if (maxb < 4u)
        return 1001;
    sl_cursor_record_t *r = sl_cursor_registry_find(reg, owner, (const char *)req + 0x28);
    if (r == NULL || r->bitmap_count < 1 || r->bitmap_count > 0x20 ||
        (uint32_t)r->bitmap_count > (maxb >> 2))
        return 1007;
    size_t total = 0;
    for (int i = 0; i < r->bitmap_count; i++)
        total += (size_t)r->bitmaps[i].w * (size_t)r->bitmaps[i].h * 4u;
    if (total > UINT32_MAX)
        return 1000;
    uint32_t rsz = 0x54u + 16u * (uint32_t)r->bitmap_count;
    uint8_t *m = (uint8_t *)calloc(1, rsz);
    uint8_t *pixels = (uint8_t *)malloc(total > 0 ? total : 1);
    if (m == NULL || pixels == NULL) {
        free(m);
        free(pixels);
        return 1000;
    }
    sl_cursor_wr32(m + 0x18, 1u);
    m[0x24] = 1;
    m[0x25] = 1;
    m[0x27] = 1;
    sl_cursor_wr32(m + 0x28, (uint32_t)total);
    m[0x2c] = 0;
    m[0x2d] = 1;
    memcpy(m + 0x34, r->geometry, 16);
    sl_cursor_wr32(m + 0x4c, (uint32_t)r->bitmap_count * 4u);
    uint32_t off = 0;
    for (int i = 0; i < r->bitmap_count; i++) {
        sl_cursor_bitmap_t *b = &r->bitmaps[i];
        uint32_t px_count = (uint32_t)((uint64_t)b->w * (uint64_t)b->h);
        sl_cursor_wr32(m + 0x50 + 16u * i, (uint32_t)b->w);
        sl_cursor_wr32(m + 0x50 + 16u * i + 4u, (uint32_t)b->h);
        sl_cursor_wr32(m + 0x50 + 16u * i + 8u, off);
        sl_cursor_wr32(m + 0x50 + 16u * i + 12u, px_count);
        memcpy(pixels + (size_t)off * 4u, b->px, (size_t)px_count * 4u);
        off += px_count;
    }
    sl_cursor_wr32(m + 0x50 + 16u * r->bitmap_count, (uint32_t)total);
    *out_msg = m;
    *out_msg_size = rsz;
    *out_ool = pixels;
    *out_ool_size = (uint32_t)total;
    return 0;
}

#endif /* SL_CURSOR_WIRE_H */
