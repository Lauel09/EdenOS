/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Pure-C session, application registration and connection property wire
 * helpers (P1-LIVE-80 slice 2f). */
#ifndef SL_SESSION_WIRE_H
#define SL_SESSION_WIRE_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SL_APP_NAME_MAX 64
#define SL_CONN_PROP_SLOTS 128
#define SL_CONN_PROP_KEY_MAX 130

typedef struct sl_app_registration {
    uint32_t psn_hi;
    uint32_t psn_lo;
    uint32_t session_id;
    uint32_t app_type;
    uint32_t pid;
    char name[SL_APP_NAME_MAX];
} sl_app_registration_t;

static inline uint32_t sl_sess_rd32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static inline void sl_sess_wr32(uint8_t *p, uint32_t v) {
    memcpy(p, &v, sizeof(v));
}

/* CreateApplication (30283): returns 0 on success, -304 for malformed shape
 * and -50 for a rejected or duplicate application record. */
static inline int sl_app_create_validate(const uint8_t *msg, uint32_t size, uint32_t bits,
                                         sl_app_registration_t *out) {
    if ((bits & 0x80000000u) != 0 || size < 0x4cu || size > 0xccu)
        return -304;
    uint32_t n = sl_sess_rd32(msg + 0x3c);
    uint32_t pad = (n + 3u) & ~3u;
    if (n > 0x80u || size != pad + 0x4cu)
        return -304;
    uint32_t sid = sl_sess_rd32(msg + 0x28);
    uint32_t pid = sl_sess_rd32(msg + 0x34);
    uint32_t type = sl_sess_rd32(msg + 0x30);
    uint8_t flag = msg[0x40 + pad];
    if (type < 1u || type > 4u || n == 0 || msg[0x40] == 0 || (pid < 2u && flag != 1))
        return -50;
    if (sid == 0)
        return -50;
    if (out != NULL) {
        memset(out, 0, sizeof(*out));
        out->psn_hi = sl_sess_rd32(msg + 0x20);
        out->psn_lo = sl_sess_rd32(msg + 0x24);
        out->session_id = sid;
        out->app_type = type;
        out->pid = pid;
        size_t copy = n < (SL_APP_NAME_MAX - 1) ? n : (SL_APP_NAME_MAX - 1);
        memcpy(out->name, msg + 0x40, copy);
        out->name[copy] = '\0';
    }
    return 0;
}

typedef struct sl_conn_prop_entry {
    int used;
    uint32_t cid;
    char key[SL_CONN_PROP_KEY_MAX];
    uint8_t *data;
    uint32_t len;
} sl_conn_prop_entry_t;

typedef struct sl_conn_props {
    sl_conn_prop_entry_t slots[SL_CONN_PROP_SLOTS];
} sl_conn_props_t;

static inline void sl_conn_props_init(sl_conn_props_t *props) {
    memset(props, 0, sizeof(*props));
}

static inline void sl_conn_props_clear(sl_conn_props_t *props) {
    for (int i = 0; i < SL_CONN_PROP_SLOTS; i++) {
        free(props->slots[i].data);
        props->slots[i].data = NULL;
        props->slots[i].used = 0;
    }
}

/* GetConnectionProperty (30182): returns 0 for a well-formed request, else
 * -304. The reply header is 0x38 bytes; the caller fills the OOL descriptor
 * and sends the data bytes returned in *data. */
static inline int sl_conn_prop_get(const sl_conn_props_t *props, const uint8_t *msg, uint32_t size,
                                   uint32_t bits, uint8_t reply[0x38], const uint8_t **data,
                                   uint32_t *data_len) {
    if ((bits & 0x80000000u) != 0 || size < 0x2cu || size > 0xacu)
        return -304;
    uint32_t n = sl_sess_rd32(msg + 0x28);
    uint32_t pad = (n + 3u) & ~3u;
    if (n > 0x80u || size != pad + 0x2cu)
        return -304;
    char key[SL_CONN_PROP_KEY_MAX];
    memcpy(key, msg + 0x2c, n);
    key[n] = '\0';
    key[strnlen(key, n)] = '\0';
    uint32_t cid = sl_sess_rd32(msg + 0x20);
    const uint8_t *found = NULL;
    uint32_t found_len = 0;
    for (int i = 0; i < SL_CONN_PROP_SLOTS; i++) {
        const sl_conn_prop_entry_t *e = &props->slots[i];
        if (e->used && e->cid == cid && strcmp(e->key, key) == 0) {
            found = e->data;
            found_len = e->len;
            break;
        }
    }
    memset(reply, 0, 0x38);
    sl_sess_wr32(reply + 0x18, 1u);
    reply[0x24] = 1;
    reply[0x25] = 1;
    reply[0x27] = 1;
    sl_sess_wr32(reply + 0x28, found_len);
    reply[0x2c] = 0;
    reply[0x2d] = 1;
    sl_sess_wr32(reply + 0x34, found_len);
    if (data != NULL)
        *data = found;
    if (data_len != NULL)
        *data_len = found_len;
    return 0;
}

/* SetConnectionProperty (30181): ool points at the received out-of-line bytes
 * of length ool_size. Returns 0, -304, -300 or 1000. */
static inline int sl_conn_prop_set(sl_conn_props_t *props, const uint8_t *msg, uint32_t size,
                                   uint32_t bits, const uint8_t *ool, uint32_t ool_size) {
    if ((bits & 0x80000000u) == 0 || size < 0x44u || size > 0xc4u || sl_sess_rd32(msg + 0x18) != 1u)
        return -304;
    if (msg[0x27] != 1)
        return -300;
    uint32_t osz = sl_sess_rd32(msg + 0x28);
    uint32_t n = sl_sess_rd32(msg + 0x3c);
    uint32_t pad = (n + 3u) & ~3u;
    if (n > 0x80u || size != pad + 0x44u)
        return -304;
    if (ool_size != osz)
        return -304;
    if (sl_sess_rd32(msg + 0x40 + pad) != osz)
        return -300;
    char key[SL_CONN_PROP_KEY_MAX];
    memcpy(key, msg + 0x40, n);
    key[n] = '\0';
    key[strnlen(key, n)] = '\0';
    uint32_t cid = sl_sess_rd32(msg + 0x34);
    int slot = -1;
    for (int i = 0; i < SL_CONN_PROP_SLOTS; i++) {
        if (props->slots[i].used && props->slots[i].cid == cid &&
            strcmp(props->slots[i].key, key) == 0) {
            free(props->slots[i].data);
            props->slots[i].data = NULL;
            slot = i;
            break;
        }
    }
    for (int i = 0; i < SL_CONN_PROP_SLOTS && slot < 0; i++) {
        if (!props->slots[i].used)
            slot = i;
    }
    if (slot < 0)
        return 1000;
    uint8_t *copy = NULL;
    if (osz != 0) {
        if (ool == NULL)
            return 1000;
        copy = (uint8_t *)malloc(osz);
        if (copy == NULL)
            return 1000;
        memcpy(copy, ool, osz);
    }
    props->slots[slot].used = 1;
    props->slots[slot].cid = cid;
    snprintf(props->slots[slot].key, sizeof(props->slots[slot].key), "%s", key);
    props->slots[slot].data = copy;
    props->slots[slot].len = osz;
    return 0;
}

#endif /* SL_SESSION_WIRE_H */
