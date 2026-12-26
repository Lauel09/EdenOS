/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Pure-C Spaces table, membership and wire routines (P1-LIVE-80 slice 2h).
 * Values follow the host-measured window-server Spaces behaviour. */
#ifndef SL_SPACE_WIRE_H
#define SL_SPACE_WIRE_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../cfprefsd/bplist.h"
#include "SLWireCheck.h"

#define SL_SPACE_MAX 64
#define SL_SPACE_MEM_MAX 512
#define SL_SPACE_NAME_MAX 130
#define SL_SPACE_OWNER_MAX 32
#define SL_SPACE_FULLSCREEN 4

#define SL_SPACE_ERR_BAD_ARGS SL_WIRE_ERR_BAD_ARGS
#define SL_SPACE_ERR_BAD_TYPE SL_WIRE_ERR_BAD_TYPE
#define SL_SPACE_ERR_FAILURE SL_WIRE_ERR_FAILURE
#define SL_SPACE_ERR_UNKNOWN 1010
#define SL_SPACE_ERR_ILLEGAL_ARG 1001

#define SL_SPACE_DISPLAY_UUID "07230EFA-7A8D-4E37-845C-19CC8737EEF5"

typedef struct sl_space {
    int used;
    uint64_t id;
    uint32_t type;
    char name[SL_SPACE_NAME_MAX];
    uint8_t *values;
    uint32_t vlen;
    float alpha;
    int shown;
    uint32_t owners[SL_SPACE_OWNER_MAX];
    int nown;
    uint32_t creator;
    uint8_t *shape;
    uint32_t shape_len;
} sl_space_t;

typedef struct sl_space_mem {
    int used;
    uint32_t wid;
    uint64_t sid;
} sl_space_mem_t;

typedef struct sl_space_registry {
    sl_space_t spaces[SL_SPACE_MAX];
    sl_space_mem_t mem[SL_SPACE_MEM_MAX];
    uint64_t next_space;
    int ready;
    int fs_seen;
} sl_space_registry_t;

typedef int (*sl_space_window_exists_fn)(void *ctx, uint32_t wid);

static inline uint32_t sl_space_rd32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

static inline void sl_space_wr32(uint8_t *p, uint32_t v) {
    memcpy(p, &v, 4);
}

static inline uint64_t sl_space_rd64(const uint8_t *p) {
    uint64_t v;
    memcpy(&v, p, 8);
    return v;
}

static inline void sl_space_wr64(uint8_t *p, uint64_t v) {
    memcpy(p, &v, 8);
}

static inline const uint8_t *sl_space_display_uuid(void) {
    static const uint8_t uuid[16] = {0x07, 0x23, 0x0e, 0xfa, 0x7a, 0x8d, 0x4e, 0x37,
                                     0x84, 0x5c, 0x19, 0xcc, 0x87, 0x37, 0xee, 0xf5};
    return uuid;
}

static inline void sl_space_init(sl_space_registry_t *reg) {
    if (reg->ready)
        return;
    memset(reg, 0, sizeof(*reg));
    reg->ready = 1;
    reg->next_space = 2;
    reg->spaces[0].used = 1;
    reg->spaces[0].id = 1;
    reg->spaces[0].type = 0;
    reg->spaces[0].alpha = 1.0f;
    reg->spaces[0].shown = 1;
}

static inline int sl_space_find(sl_space_registry_t *reg, uint64_t id) {
    sl_space_init(reg);
    for (int i = 0; i < SL_SPACE_MAX; i++)
        if (reg->spaces[i].used && reg->spaces[i].id == id)
            return i;
    return -1;
}

static inline int sl_space_create(sl_space_registry_t *reg, uint32_t type, uint32_t creator,
                                  uint64_t *out_id) {
    sl_space_init(reg);
    for (int i = 0; i < SL_SPACE_MAX; i++) {
        if (reg->spaces[i].used)
            continue;
        sl_space_t *s = &reg->spaces[i];
        memset(s, 0, sizeof(*s));
        s->used = 1;
        s->creator = creator;
        s->id = reg->next_space++;
        s->type = type;
        s->alpha = 1.0f;
        if (type == SL_SPACE_FULLSCREEN)
            reg->fs_seen = 1;
        if (out_id != NULL)
            *out_id = s->id;
        return 0;
    }
    return SL_SPACE_ERR_FAILURE;
}

static inline int sl_space_destroy(sl_space_registry_t *reg, uint64_t id) {
    int i = sl_space_find(reg, id);
    if (i < 0 || id == 1)
        return SL_SPACE_ERR_ILLEGAL_ARG;
    for (int k = 0; k < SL_SPACE_MEM_MAX; k++)
        if (reg->mem[k].used && reg->mem[k].sid == id)
            reg->mem[k].used = 0;
    free(reg->spaces[i].values);
    free(reg->spaces[i].shape);
    memset(&reg->spaces[i], 0, sizeof(reg->spaces[i]));
    return 0;
}

static inline int sl_space_set_name(sl_space_registry_t *reg, uint64_t id, const uint8_t *name,
                                    uint32_t n) {
    int i = sl_space_find(reg, id);
    if (i < 0)
        return 0;
    size_t k = n < sizeof(reg->spaces[i].name) - 1 ? n : sizeof(reg->spaces[i].name) - 1;
    memcpy(reg->spaces[i].name, name, k);
    reg->spaces[i].name[k] = '\0';
    reg->spaces[i].name[strnlen(reg->spaces[i].name, k)] = '\0';
    return 0;
}

static inline uint64_t sl_space_with_name(sl_space_registry_t *reg, const char *name) {
    sl_space_init(reg);
    for (int i = 0; i < SL_SPACE_MAX; i++)
        if (reg->spaces[i].used && reg->spaces[i].name[0] && strcmp(reg->spaces[i].name, name) == 0)
            return reg->spaces[i].id;
    return 0;
}

static inline uint32_t sl_space_get_type(sl_space_registry_t *reg, uint64_t id) {
    int i = sl_space_find(reg, id);
    return i >= 0 ? reg->spaces[i].type : 0;
}

static inline int sl_space_set_values(sl_space_registry_t *reg, uint64_t id, const uint8_t *data,
                                      uint32_t len) {
    int i = sl_space_find(reg, id);
    if (i < 0)
        return 0;
    sl_space_t *s = &reg->spaces[i];
    free(s->values);
    s->values = NULL;
    s->vlen = 0;
    if (len != 0) {
        if (data == NULL)
            return SL_SPACE_ERR_FAILURE;
        s->values = (uint8_t *)malloc(len);
        if (s->values == NULL)
            return SL_SPACE_ERR_FAILURE;
        memcpy(s->values, data, len);
        s->vlen = len;
    }
    return 0;
}

static inline bp_node_t *sl_space_dict4(uint64_t id, uint32_t type) {
    bp_node_t *d = bp_new_dict();
    if (d == NULL)
        return NULL;
    if (bp_dict_set(d, "id64", bp_new_int((int64_t)id)) != 0 ||
        bp_dict_set(d, "ManagedSpaceID", bp_new_int((int64_t)id)) != 0 ||
        bp_dict_set(d, "type", bp_new_int((int64_t)type)) != 0 ||
        bp_dict_set(d, "uuid", bp_new_cstr("")) != 0) {
        bp_free(d);
        return NULL;
    }
    return d;
}

static inline int sl_space_copy_values(sl_space_registry_t *reg, uint64_t id, uint8_t **out,
                                       uint32_t *out_len) {
    int i = sl_space_find(reg, id);
    if (i < 0) {
        if (out != NULL)
            *out = NULL;
        if (out_len != NULL)
            *out_len = 0;
        return SL_SPACE_ERR_UNKNOWN;
    }
    sl_space_t *s = &reg->spaces[i];
    if (s->values != NULL && s->vlen != 0) {
        uint8_t *copy = (uint8_t *)malloc(s->vlen);
        if (copy == NULL)
            return SL_SPACE_ERR_FAILURE;
        memcpy(copy, s->values, s->vlen);
        if (out != NULL)
            *out = copy;
        else
            free(copy);
        if (out_len != NULL)
            *out_len = s->vlen;
        return 0;
    }
    bp_node_t *d = sl_space_dict4(s->id, s->type);
    if (d == NULL)
        return SL_SPACE_ERR_FAILURE;
    uint8_t *buf = NULL;
    size_t len = 0;
    int rc = bp_encode(d, &buf, &len);
    bp_free(d);
    if (rc != 0 || buf == NULL || len > UINT32_MAX) {
        free(buf);
        return SL_SPACE_ERR_FAILURE;
    }
    if (out != NULL)
        *out = buf;
    else
        free(buf);
    if (out_len != NULL)
        *out_len = (uint32_t)len;
    return 0;
}

static inline int sl_space_remove_values_for_keys(sl_space_registry_t *reg, uint64_t id,
                                                  const uint8_t *plist, uint32_t plen) {
    int i = sl_space_find(reg, id);
    if (i < 0)
        return 0;
    sl_space_t *s = &reg->spaces[i];
    if (s->values == NULL || s->vlen == 0)
        return 0;
    bp_node_t *keys = NULL;
    bp_node_t *dict = NULL;
    if (plist == NULL || plen == 0 || bp_decode(plist, plen, &keys) != 0 || keys == NULL ||
        keys->type != BP_ARRAY || bp_decode(s->values, s->vlen, &dict) != 0 || dict == NULL ||
        dict->type != BP_DICT) {
        bp_free(keys);
        bp_free(dict);
        return 0;
    }
    for (size_t k = 0; k < keys->u.arr.count; k++) {
        const bp_node_t *kn = keys->u.arr.items[k];
        if (kn == NULL || kn->type != BP_STRING)
            continue;
        char key[SL_SPACE_NAME_MAX];
        size_t n = kn->u.str.len < sizeof(key) - 1 ? kn->u.str.len : sizeof(key) - 1;
        memcpy(key, kn->u.str.utf8, n);
        key[n] = '\0';
        (void)bp_dict_remove(dict, key);
    }
    uint8_t *nb = NULL;
    size_t nl = 0;
    if (bp_encode(dict, &nb, &nl) == 0 && nb != NULL && nl <= UINT32_MAX) {
        free(s->values);
        s->values = nb;
        s->vlen = (uint32_t)nl;
    } else {
        free(nb);
    }
    bp_free(keys);
    bp_free(dict);
    return 0;
}

static inline int sl_space_copy_managed_display_spaces(sl_space_registry_t *reg, uint8_t **out,
                                                       uint32_t *out_len) {
    sl_space_init(reg);
    bp_node_t *spaces = bp_new_array();
    bp_node_t *root = bp_new_array();
    bp_node_t *disp = bp_new_dict();
    bp_node_t *shown_dict = NULL;
    bp_node_t *first_dict = NULL;
    if (spaces == NULL || root == NULL || disp == NULL) {
        bp_free(spaces);
        bp_free(root);
        bp_free(disp);
        return SL_SPACE_ERR_FAILURE;
    }
    for (int i = 0; i < SL_SPACE_MAX; i++) {
        sl_space_t *s = &reg->spaces[i];
        if (!s->used || (s->type != 0 && s->type != SL_SPACE_FULLSCREEN))
            continue;
        bp_node_t *d = sl_space_dict4(s->id, s->type);
        if (d == NULL || bp_array_push(spaces, d) != 0) {
            bp_free(d);
            bp_free(spaces);
            bp_free(root);
            bp_free(disp);
            return SL_SPACE_ERR_FAILURE;
        }
        if (first_dict == NULL)
            first_dict = d;
        if (s->shown && shown_dict == NULL)
            shown_dict = d;
    }
    bp_node_t *cur_src = shown_dict != NULL ? shown_dict : first_dict;
    bp_node_t *cur = cur_src != NULL ? bp_clone(cur_src) : bp_clone(spaces);
    bp_node_t *disp_id = bp_new_cstr(SL_SPACE_DISPLAY_UUID);
    if (cur == NULL || disp_id == NULL) {
        bp_free(cur);
        bp_free(disp_id);
        bp_free(spaces);
        bp_free(disp);
        bp_free(root);
        return SL_SPACE_ERR_FAILURE;
    }
    if (bp_dict_set(disp, "Current Space", cur) != 0) {
        bp_free(cur);
        bp_free(disp_id);
        bp_free(spaces);
        bp_free(disp);
        bp_free(root);
        return SL_SPACE_ERR_FAILURE;
    }
    if (bp_dict_set(disp, "Spaces", spaces) != 0) {
        bp_free(disp_id);
        bp_free(spaces);
        bp_free(disp);
        bp_free(root);
        return SL_SPACE_ERR_FAILURE;
    }
    if (bp_dict_set(disp, "Display Identifier", disp_id) != 0) {
        bp_free(disp_id);
        bp_free(disp);
        bp_free(root);
        return SL_SPACE_ERR_FAILURE;
    }
    if (bp_array_push(root, disp) != 0) {
        bp_free(disp);
        bp_free(root);
        return SL_SPACE_ERR_FAILURE;
    }
    uint8_t *buf = NULL;
    size_t len = 0;
    int rc = bp_encode(root, &buf, &len);
    bp_free(root);
    if (rc != 0 || buf == NULL || len > 0x4000u || len > UINT32_MAX) {
        free(buf);
        return SL_SPACE_ERR_FAILURE;
    }
    if (out != NULL)
        *out = buf;
    else
        free(buf);
    if (out_len != NULL)
        *out_len = (uint32_t)len;
    return 0;
}

/* CopySessionSpaceState record: one 20-byte record for the default space. */
static inline void sl_space_session_state_record(uint8_t rec[0x14], uint64_t seed,
                                                 uint32_t *count) {
    memset(rec, 0, 0x14);
    uint64_t cur = 1, sd = seed;
    uint32_t disp = 1;
    memcpy(rec, &cur, 8);
    memcpy(rec + 8, &disp, 4);
    (void)sd;
    if (count != NULL)
        *count = 1;
}

static inline int sl_space_copy_owners(sl_space_registry_t *reg, uint64_t id, uint8_t *out,
                                       uint32_t max_bytes, uint32_t *out_len) {
    int i = sl_space_find(reg, id);
    uint32_t n = 0;
    if (i >= 0) {
        n = (uint32_t)reg->spaces[i].nown;
        if ((size_t)n * 4u > max_bytes)
            n = max_bytes / 4u;
        for (uint32_t k = 0; k < n; k++)
            sl_space_wr32(out + 4 * k, reg->spaces[i].owners[k]);
    }
    if (out_len != NULL)
        *out_len = n * 4u;
    return 0;
}

static inline int sl_space_set_owners(sl_space_registry_t *reg, uint64_t id, const uint8_t *ids,
                                      uint32_t count) {
    int i = sl_space_find(reg, id);
    if (i < 0)
        return 0;
    if (count > SL_SPACE_OWNER_MAX)
        count = SL_SPACE_OWNER_MAX;
    for (uint32_t k = 0; k < count; k++)
        reg->spaces[i].owners[k] = sl_space_rd32(ids + 4 * k);
    reg->spaces[i].nown = (int)count;
    return 0;
}

static inline int sl_space_remove_owner(sl_space_registry_t *reg, uint64_t id, uint32_t owner) {
    int i = sl_space_find(reg, id);
    if (i < 0)
        return 0;
    int k2 = 0;
    for (int k = 0; k < reg->spaces[i].nown; k++)
        if (reg->spaces[i].owners[k] != owner)
            reg->spaces[i].owners[k2++] = reg->spaces[i].owners[k];
    reg->spaces[i].nown = k2;
    return 0;
}

static inline int sl_space_set_shape(sl_space_registry_t *reg, uint64_t id, const uint8_t *shape,
                                     uint32_t len) {
    int i = sl_space_find(reg, id);
    if (i < 0)
        return 0;
    sl_space_t *s = &reg->spaces[i];
    free(s->shape);
    s->shape = NULL;
    s->shape_len = 0;
    if (len != 0 && shape != NULL) {
        s->shape = (uint8_t *)malloc(len);
        if (s->shape == NULL)
            return SL_SPACE_ERR_FAILURE;
        memcpy(s->shape, shape, len);
        s->shape_len = len;
    }
    return 0;
}

static inline int sl_space_copy_shape(sl_space_registry_t *reg, uint64_t id, int managed,
                                      int32_t width, int32_t height, uint8_t *out,
                                      uint32_t max_bytes, uint32_t *out_len) {
    int i = sl_space_find(reg, id);
    if (i < 0)
        return SL_SPACE_ERR_UNKNOWN;
    uint32_t n = 0;
    if (managed) {
        if (max_bytes >= 36u) {
            static const uint32_t head[8] = {0x80000000u, 2u, 0u, 4u, 0u, 0u, 0u, 2u};
            memcpy(out, head, sizeof(head));
            sl_space_wr32(out + 20, (uint32_t)width);
            sl_space_wr32(out + 24, (uint32_t)height);
            sl_space_wr32(out + 32, 0x7fffffffu);
            n = 36u;
        }
    } else if (reg->spaces[i].shape_len != 0 && reg->spaces[i].shape_len <= max_bytes) {
        memcpy(out, reg->spaces[i].shape, reg->spaces[i].shape_len);
        n = reg->spaces[i].shape_len;
    }
    if (out_len != NULL)
        *out_len = n;
    return 0;
}

static inline int sl_space_get_absolute_level(sl_space_registry_t *reg, uint64_t id) {
    return sl_space_find(reg, id) < 0 ? SL_SPACE_ERR_UNKNOWN : 0;
}

static inline void sl_space_get_transform(sl_space_registry_t *reg, uint64_t id,
                                          uint8_t out[0x40]) {
    sl_space_init(reg);
    (void)id;
    memset(out, 0, 0x40);
    sl_space_wr32(out + 0x18, 0u);
    sl_space_wr32(out + 0x1c, 1u);
    float one = 1.0f;
    memcpy(out + 0x24, &one, 4);
    memcpy(out + 0x30, &one, 4);
    out[0x3c] = 1;
}

static inline int sl_space_set_alpha(sl_space_registry_t *reg, uint64_t id, float alpha) {
    int i = sl_space_find(reg, id);
    if (i < 0)
        return 0;
    if (alpha != alpha)
        alpha = 1.0f;
    if (alpha < 0.0f)
        alpha = 0.0f;
    if (alpha > 1.0f)
        alpha = 1.0f;
    reg->spaces[i].alpha = alpha;
    return 0;
}

static inline int sl_space_get_alpha(sl_space_registry_t *reg, uint64_t id, float *out) {
    int i = sl_space_find(reg, id);
    if (i < 0)
        return SL_SPACE_ERR_UNKNOWN;
    if (out != NULL)
        *out = reg->spaces[i].alpha;
    return 0;
}

static inline int sl_space_copy_ids(sl_space_registry_t *reg, uint32_t mask, uint64_t *out,
                                    uint32_t max_count, uint32_t *out_count) {
    sl_space_init(reg);
    uint32_t n = 0;
    for (int i = 0; i < SL_SPACE_MAX; i++) {
        sl_space_t *s = &reg->spaces[i];
        if (!s->used || (mask & 4u) == 0)
            continue;
        if (!((s->shown && (mask & 1u)) || (!s->shown && (mask & 2u))))
            continue;
        if (out != NULL && n < max_count)
            out[n] = s->id;
        n++;
    }
    if (out_count != NULL)
        *out_count = n;
    return 0;
}

static inline int sl_space_is_menubar_visible(sl_space_registry_t *reg, uint64_t id) {
    return sl_space_find(reg, id) >= 0 ? 1 : 0;
}

static inline int sl_space_display_set_current(sl_space_registry_t *reg, const uint8_t uuid[16],
                                               uint64_t id) {
    sl_space_init(reg);
    int k = sl_space_find(reg, id);
    if (k >= 0 && memcmp(uuid, sl_space_display_uuid(), 16) == 0 && reg->spaces[k].type == 0) {
        for (int i = 0; i < SL_SPACE_MAX; i++) {
            if (reg->spaces[i].used && reg->spaces[i].type == 0)
                reg->spaces[i].shown = 0;
            if (reg->spaces[i].used && reg->spaces[i].type == SL_SPACE_FULLSCREEN)
                reg->spaces[i].shown = 0;
        }
        reg->spaces[k].shown = 1;
    } else if (k >= 0 && reg->spaces[k].type == SL_SPACE_FULLSCREEN) {
        for (int i = 0; i < SL_SPACE_MAX; i++)
            if (reg->spaces[i].used && reg->spaces[i].type == SL_SPACE_FULLSCREEN)
                reg->spaces[i].shown = 0;
        reg->spaces[k].shown = 1;
    }
    return 0;
}

static inline uint32_t sl_space_active_space(sl_space_registry_t *reg) {
    sl_space_init(reg);
    uint32_t cur = 0;
    for (int i = 0; i < SL_SPACE_MAX; i++)
        if (reg->spaces[i].used && reg->spaces[i].type == SL_SPACE_FULLSCREEN &&
            reg->spaces[i].shown)
            cur = (uint32_t)reg->spaces[i].id;
    return cur;
}

static inline int sl_space_display_allows_window(sl_space_registry_t *reg, const uint8_t uuid[16],
                                                 uint64_t sid) {
    if (memcmp(uuid, sl_space_display_uuid(), 16) != 0)
        return SL_SPACE_ERR_FAILURE;
    int k = sl_space_find(reg, sid);
    return (k >= 0 && reg->spaces[k].shown) ? 1 : 0;
}

static inline void sl_space_revealed_menubar_bounds(sl_space_registry_t *reg, uint64_t id,
                                                    int32_t width, double out[4]) {
    int k = sl_space_find(reg, id);
    if (k >= 0 && reg->spaces[k].type == 0) {
        out[0] = 0.0;
        out[1] = 0.0;
        out[2] = (double)width;
        out[3] = 24.0;
    } else {
        double inf = 1.0 / 0.0;
        out[0] = inf;
        out[1] = inf;
        out[2] = 0.0;
        out[3] = 0.0;
    }
}

static inline void sl_space_get_menubar(sl_space_registry_t *reg, int32_t width, double bounds[4],
                                        float *alpha, uint8_t *hidden, uint32_t *flags,
                                        float *extra) {
    sl_space_init(reg);
    int shown = 0;
    for (int i = 0; i < SL_SPACE_MAX; i++)
        if (reg->spaces[i].used && reg->spaces[i].type == 0 && reg->spaces[i].shown)
            shown = 1;
    if (shown) {
        bounds[0] = 0.0;
        bounds[1] = 0.0;
        bounds[2] = (double)width;
        bounds[3] = 24.0;
    } else {
        double inf = 1.0 / 0.0;
        bounds[0] = inf;
        bounds[1] = inf;
        bounds[2] = 0.0;
        bounds[3] = 0.0;
    }
    *alpha = 1.0f;
    *hidden = 0;
    *flags = 0;
    *extra = -1.0f;
}

static inline void sl_space_hide_show_list(sl_space_registry_t *reg, const uint8_t *ids,
                                           uint32_t count, int shown) {
    sl_space_init(reg);
    for (uint32_t k = 0; k < count; k++) {
        int i = sl_space_find(reg, sl_space_rd64(ids + 8 * k));
        if (i >= 0)
            reg->spaces[i].shown = shown ? 1 : 0;
    }
}

static inline uint64_t sl_space_of_window(sl_space_registry_t *reg, uint32_t wid) {
    sl_space_init(reg);
    for (int i = 0; i < SL_SPACE_MEM_MAX; i++)
        if (reg->mem[i].used && reg->mem[i].wid == wid && sl_space_find(reg, reg->mem[i].sid) >= 0)
            return reg->mem[i].sid;
    return 1;
}

static inline int sl_space_mem_slot(sl_space_registry_t *reg, uint32_t wid, uint64_t sid) {
    for (int i = 0; i < SL_SPACE_MEM_MAX; i++)
        if (reg->mem[i].used && reg->mem[i].wid == wid && reg->mem[i].sid == sid)
            return i;
    return -1;
}

static inline void sl_space_mem_add(sl_space_registry_t *reg, uint32_t wid, uint64_t sid) {
    if (sl_space_mem_slot(reg, wid, sid) >= 0)
        return;
    for (int i = 0; i < SL_SPACE_MEM_MAX; i++)
        if (!reg->mem[i].used) {
            reg->mem[i].used = 1;
            reg->mem[i].wid = wid;
            reg->mem[i].sid = sid;
            return;
        }
}

static inline void sl_space_mem_remove_all(sl_space_registry_t *reg, uint32_t wid) {
    for (int i = 0; i < SL_SPACE_MEM_MAX; i++)
        if (reg->mem[i].used && reg->mem[i].wid == wid)
            reg->mem[i].used = 0;
}

/* AddWindowsToSpaces/RemoveWindowsFromSpaces: every window id is paired with
 * every space id. */
static inline void sl_space_add_remove_pairs(sl_space_registry_t *reg, int add,
                                             const uint8_t *win_ids, uint32_t nwin,
                                             const uint8_t *space_ids, uint32_t nspace, void *ctx,
                                             sl_space_window_exists_fn exists) {
    sl_space_init(reg);
    for (uint32_t a = 0; a < nwin; a++) {
        uint32_t wid = sl_space_rd32(win_ids + 4 * a);
        if (!exists(ctx, wid))
            continue;
        for (uint32_t b = 0; b < nspace; b++) {
            uint64_t sid = sl_space_rd64(space_ids + 8 * b);
            if (sl_space_find(reg, sid) < 0)
                continue;
            int hit = sl_space_mem_slot(reg, wid, sid);
            if (add) {
                if (hit < 0)
                    sl_space_mem_add(reg, wid, sid);
            } else if (hit >= 0) {
                reg->mem[hit].used = 0;
            }
        }
    }
}

/* MoveWindowsToManagedSpace (30374) and SpaceAddWindowsAndRemoveFromSpaces (30432). */
static inline void sl_space_move_windows(sl_space_registry_t *reg, uint64_t sid,
                                         const uint8_t *win_ids, uint32_t nwin, void *ctx,
                                         sl_space_window_exists_fn exists) {
    if (sl_space_find(reg, sid) < 0)
        return;
    for (uint32_t a = 0; a < nwin; a++) {
        uint32_t wid = sl_space_rd32(win_ids + 4 * a);
        if (!exists(ctx, wid))
            continue;
        sl_space_mem_remove_all(reg, wid);
        sl_space_mem_add(reg, wid, sid);
    }
}

static inline void sl_space_owner_cleanup(sl_space_registry_t *reg, uint32_t owner) {
    if (!reg->ready)
        return;
    for (int i = 1; i < SL_SPACE_MAX; i++) {
        if (!reg->spaces[i].used || reg->spaces[i].creator != owner)
            continue;
        uint64_t sid = reg->spaces[i].id;
        for (int k = 0; k < SL_SPACE_MEM_MAX; k++)
            if (reg->mem[k].used && reg->mem[k].sid == sid)
                reg->mem[k].used = 0;
        free(reg->spaces[i].values);
        free(reg->spaces[i].shape);
        memset(&reg->spaces[i], 0, sizeof(reg->spaces[i]));
    }
}

/* ---- Request validation helpers ---- */

static inline int sl_space_ool_shape(const uint8_t *msg, uint32_t bits, uint32_t msg_size,
                                     uint32_t want_size, uint32_t *out_size) {
    if (sl_wire_is_complex(bits) == 0 || msg_size != want_size || sl_space_rd32(msg + 0x18) != 1u)
        return SL_SPACE_ERR_BAD_ARGS;
    if (msg[0x27] != 1)
        return SL_SPACE_ERR_BAD_TYPE;
    if (out_size != NULL)
        *out_size = sl_space_rd32(msg + 0x28);
    return 0;
}

static inline int sl_space_create_parse(const uint8_t *msg, uint32_t bits, uint32_t msg_size,
                                        uint32_t *out_type, uint32_t *out_ool_size) {
    uint32_t osz = 0;
    int err = sl_space_ool_shape(msg, bits, msg_size, 0x3cu, &osz);
    if (err != 0)
        return err;
    if (sl_space_rd32(msg + 0x38) != osz)
        return SL_SPACE_ERR_BAD_TYPE;
    if (out_type != NULL)
        *out_type = sl_space_rd32(msg + 0x34);
    if (out_ool_size != NULL)
        *out_ool_size = osz;
    return 0;
}

static inline int sl_space_set_name_parse(const uint8_t *msg, uint32_t bits, uint32_t msg_size,
                                          uint64_t *out_id, const uint8_t **out_name,
                                          uint32_t *out_len) {
    if (sl_wire_is_complex(bits) || msg_size < 0x30u || msg_size > 0x430u)
        return SL_SPACE_ERR_BAD_ARGS;
    uint32_t n = sl_space_rd32(msg + 0x2c);
    if (n > 0x400u || msg_size != ((n + 3u) & ~3u) + 0x30u)
        return SL_SPACE_ERR_BAD_ARGS;
    if (out_id != NULL)
        *out_id = sl_space_rd64(msg + 0x20);
    if (out_name != NULL)
        *out_name = msg + 0x30;
    if (out_len != NULL)
        *out_len = n;
    return 0;
}

static inline int sl_space_wire_id_ool_parse(const uint8_t *msg, uint32_t bits, uint32_t msg_size,
                                             uint32_t want_size, uint32_t id_off, uint32_t size_off,
                                             uint64_t *out_id, uint32_t *out_ool_size) {
    uint32_t osz = 0;
    int err = sl_space_ool_shape(msg, bits, msg_size, want_size, &osz);
    if (err != 0)
        return err;
    if (sl_space_rd32(msg + size_off) != osz)
        return SL_SPACE_ERR_BAD_TYPE;
    if (out_id != NULL)
        *out_id = sl_space_rd64(msg + id_off);
    if (out_ool_size != NULL)
        *out_ool_size = osz;
    return 0;
}

static inline int sl_space_with_name_parse(const uint8_t *msg, uint32_t bits, uint32_t msg_size,
                                           const uint8_t *ool, uint32_t ool_size,
                                           char out_name[SL_SPACE_NAME_MAX]) {
    uint32_t osz = 0;
    int err = sl_space_ool_shape(msg, bits, msg_size, 0x38u, &osz);
    if (err != 0)
        return err;
    if (ool_size != osz)
        return SL_SPACE_ERR_BAD_ARGS;
    if (sl_space_rd32(msg + 0x34) != osz)
        return SL_SPACE_ERR_BAD_TYPE;
    if (osz == 0 || ool == NULL)
        return SL_SPACE_ERR_FAILURE;
    bp_node_t *node = NULL;
    if (bp_decode(ool, osz, &node) != 0 || node == NULL || node->type != BP_STRING) {
        bp_free(node);
        return SL_SPACE_ERR_FAILURE;
    }
    size_t n = node->u.str.len < SL_SPACE_NAME_MAX - 1 ? node->u.str.len : SL_SPACE_NAME_MAX - 1;
    memcpy(out_name, node->u.str.utf8, n);
    out_name[n] = '\0';
    bp_free(node);
    return 0;
}

static inline int sl_space_set_owners_parse(const uint8_t *msg, uint32_t bits, uint32_t msg_size,
                                            uint64_t *out_id, uint32_t *out_count,
                                            uint32_t *out_ool_size) {
    uint32_t osz = 0;
    int err = sl_space_ool_shape(msg, bits, msg_size, 0x40u, &osz);
    if (err != 0)
        return err;
    if (osz / 4u != sl_space_rd32(msg + 0x3c))
        return SL_SPACE_ERR_BAD_TYPE;
    if (out_id != NULL)
        *out_id = sl_space_rd64(msg + 0x34);
    if (out_count != NULL)
        *out_count = osz / 4u;
    if (out_ool_size != NULL)
        *out_ool_size = osz;
    return 0;
}

static inline int sl_space_pair_ool_parse(const uint8_t *msg, uint32_t bits, uint32_t msg_size,
                                          uint32_t *out_s1, uint32_t *out_s2) {
    if (sl_wire_is_complex(bits) == 0 || msg_size != 0x4cu || sl_space_rd32(msg + 0x18) != 2u)
        return SL_SPACE_ERR_BAD_ARGS;
    if (msg[0x27] != 1 || msg[0x37] != 1)
        return SL_SPACE_ERR_BAD_TYPE;
    uint32_t s1 = sl_space_rd32(msg + 0x28);
    uint32_t s2 = sl_space_rd32(msg + 0x38);
    if (sl_space_rd32(msg + 0x44) != s1 / 4u || sl_space_rd32(msg + 0x48) != s2 / 8u)
        return SL_SPACE_ERR_BAD_TYPE;
    if (out_s1 != NULL)
        *out_s1 = s1;
    if (out_s2 != NULL)
        *out_s2 = s2;
    return 0;
}

static inline int sl_space_show_parse(const uint8_t *msg, uint32_t bits, uint32_t msg_size,
                                      uint32_t *out_count, uint32_t *out_ool_size) {
    uint32_t osz = 0;
    int err = sl_space_ool_shape(msg, bits, msg_size, 0x38u, &osz);
    if (err != 0)
        return err;
    if (osz / 8u != sl_space_rd32(msg + 0x34))
        return SL_SPACE_ERR_BAD_TYPE;
    if (out_count != NULL)
        *out_count = osz / 8u;
    if (out_ool_size != NULL)
        *out_ool_size = osz;
    return 0;
}

static inline int sl_space_will_switch_parse(const uint8_t *msg, uint32_t bits, uint32_t msg_size,
                                             uint32_t *out_count) {
    if (sl_wire_is_complex(bits) == 0 || msg_size != 0x38u || sl_space_rd32(msg + 0x18) != 1u)
        return SL_SPACE_ERR_BAD_ARGS;
    if (msg[0x27] != 1 || sl_space_rd32(msg + 0x34) != sl_space_rd32(msg + 0x28) / 8u)
        return SL_SPACE_ERR_BAD_TYPE;
    if (out_count != NULL)
        *out_count = sl_space_rd32(msg + 0x34);
    return 0;
}

static inline int sl_space_move_display_index_parse(const uint8_t *msg, uint32_t bits,
                                                    uint32_t msg_size, uint64_t *out_id,
                                                    uint32_t *out_len) {
    if (sl_wire_is_complex(bits) || msg_size < 0x34u)
        return SL_SPACE_ERR_BAD_ARGS;
    uint32_t n = sl_space_rd32(msg + 0x2c);
    if (n > 0x80u || msg_size != ((n + 3u) & ~3u) + 0x34u)
        return SL_SPACE_ERR_BAD_ARGS;
    if (n == 0)
        return SL_SPACE_ERR_FAILURE;
    if (out_id != NULL)
        *out_id = sl_space_rd64(msg + 0x20);
    if (out_len != NULL)
        *out_len = n;
    return 0;
}

static inline int sl_space_move_windows_parse(const uint8_t *msg, uint32_t bits, uint32_t msg_size,
                                              uint64_t *out_id, uint32_t *out_count) {
    if (sl_wire_is_complex(bits) == 0 || msg_size != 0x40u || sl_space_rd32(msg + 0x18) != 1u)
        return SL_SPACE_ERR_BAD_ARGS;
    if (msg[0x27] != 1)
        return SL_SPACE_ERR_BAD_TYPE;
    uint32_t sz = sl_space_rd32(msg + 0x28);
    if (sl_space_rd32(msg + 0x34) != sz / 4u)
        return SL_SPACE_ERR_BAD_TYPE;
    if (out_id != NULL)
        *out_id = sl_space_rd64(msg + 0x38);
    if (out_count != NULL)
        *out_count = sz / 4u;
    return 0;
}

static inline int sl_space_add_windows_one_parse(const uint8_t *msg, uint32_t bits,
                                                 uint32_t msg_size, uint64_t *out_id,
                                                 uint32_t *out_count) {
    if (sl_wire_is_complex(bits) || msg_size < 0x30u)
        return SL_SPACE_ERR_BAD_ARGS;
    uint32_t n = sl_space_rd32(msg + 0x28);
    if (n > 0x400u || msg_size != n * 4u + 0x30u)
        return SL_SPACE_ERR_BAD_ARGS;
    if (out_id != NULL)
        *out_id = sl_space_rd64(msg + 0x20);
    if (out_count != NULL)
        *out_count = n;
    return 0;
}

static inline void sl_space_fill_u64_reply(uint8_t body[20], int32_t ret, uint64_t value) {
    memset(body, 0, 20);
    sl_wire_body_header(body, ret);
    memcpy(body + 12, &value, 8);
}

#endif /* SL_SPACE_WIRE_H */
