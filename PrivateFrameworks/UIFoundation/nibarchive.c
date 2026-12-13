/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room NIBArchive codec (decoder, encoder, bundle component selector,
 * and object-graph validator) for EdenOS UIFoundation.
 * Reference: Docs/specs/nib-archive.md.
 */

#include "nibarchive.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define NIB_MAGIC "NIBArchive"
#define NIB_HEADER_SIZE 50u
#define NIB_MAX_FILE_SIZE (128u * 1024u * 1024u)

static inline uint16_t rd_le16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint64_t rd_le64(const uint8_t *p) {
    return (uint64_t)rd_le32(p) | ((uint64_t)rd_le32(p + 4) << 32);
}

static inline void wr_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

static inline void wr_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

static inline void wr_le64(uint8_t *p, uint64_t v) {
    wr_le32(p, (uint32_t)(v & 0xffffffffu));
    wr_le32(p + 4, (uint32_t)(v >> 32));
}

/*
 * Decode NIBArchive VInt32 (Docs/specs/nib-archive.md §1.2):
 * 7 data bits/byte in little-endian order; bit 7 is SET on the final byte.
 */
static bool read_vint32(const uint8_t *buf, size_t limit, size_t *pos,
                        uint32_t *out) {
    uint32_t acc = 0u;
    unsigned shift = 0u;
    for (int i = 0; i < 5; i++) {
        if (*pos >= limit) return false;
        uint8_t b = buf[(*pos)++];
        uint32_t chunk = (uint32_t)(b & 0x7fu);
        if (i == 4 && chunk > 0x0fu) return false; /* overflow 32-bit */
        acc |= (chunk << shift);
        if ((b & 0x80u) != 0u) {
            *out = acc;
            return true;
        }
        shift += 7u;
    }
    return false;
}

/* =========================================================================
 * Bundle Component Selector (Docs/specs/nib-archive.md §2)
 * ========================================================================= */

nib_status_t nib_select_component_path(const char *nib_path, char *out_path,
                                       size_t out_cap) {
    if (!nib_path || !out_path || out_cap == 0u) return NIB_ERR_INVALID_ARG;

    struct stat st;
    if (stat(nib_path, &st) != 0) {
        return NIB_ERR_IO;
    }
    if (!S_ISDIR(st.st_mode)) {
        if (strlen(nib_path) + 1u > out_cap) return NIB_ERR_INVALID_ARG;
        snprintf(out_path, out_cap, "%s", nib_path);
        return NIB_OK;
    }

    static const char *const k_candidates[] = {
        "keyedobjects-150000.nib",
        "keyedobjects-140000.nib",
        "keyedobjects-130000.nib",
        "keyedobjects-120000.nib",
        "keyedobjects-110000.nib",
        "keyedobjects-101500.nib",
        "keyedobjects-101300.nib",
        "keyedobjects.nib"
    };

    for (size_t i = 0; i < sizeof(k_candidates) / sizeof(k_candidates[0]); i++) {
        char cand[1024];
        int n = snprintf(cand, sizeof(cand), "%s/%s", nib_path, k_candidates[i]);
        if (n < 0 || (size_t)n >= sizeof(cand)) continue;
        struct stat cst;
        if (stat(cand, &cst) == 0 && S_ISREG(cst.st_mode)) {
            if ((size_t)n + 1u > out_cap) return NIB_ERR_INVALID_ARG;
            snprintf(out_path, out_cap, "%s", cand);
            return NIB_OK;
        }
    }
    return NIB_ERR_NOT_FOUND;
}

/* =========================================================================
 * Decoder
 * ========================================================================= */

struct nib_archive {
    const uint8_t *data;
    uint8_t *owned_data;
    size_t size;

    uint32_t format_version;
    uint32_t coder_version;
    bool has_lne_trailer;

    uint32_t object_count;
    nib_object_t *objects;

    uint32_t key_count;
    char **keys;
    uint32_t *key_lens;

    uint32_t value_count;
    nib_value_t *values;

    uint32_t class_count;
    nib_class_t *classes;
    uint32_t *fallback_pool;
    char **class_names;
};

static nib_status_t parse_archive(nib_archive_t *a) {
    if (a->size < NIB_HEADER_SIZE) return NIB_ERR_TRUNCATED;
    if (memcmp(a->data, NIB_MAGIC, 10) != 0) return NIB_ERR_BAD_MAGIC;

    a->format_version = rd_le32(a->data + 10);
    a->coder_version = rd_le32(a->data + 14);
    if (a->format_version != 1u) return NIB_ERR_UNSUPPORTED_VERSION;

    uint32_t obj_cnt = rd_le32(a->data + 18);
    uint32_t obj_off = rd_le32(a->data + 22);
    uint32_t key_cnt = rd_le32(a->data + 26);
    uint32_t key_off = rd_le32(a->data + 30);
    uint32_t val_cnt = rd_le32(a->data + 34);
    uint32_t val_off = rd_le32(a->data + 38);
    uint32_t cls_cnt = rd_le32(a->data + 42);
    uint32_t cls_off = rd_le32(a->data + 46);

    if (obj_off < NIB_HEADER_SIZE || obj_off > key_off || key_off > val_off ||
        val_off > cls_off || cls_off > a->size) {
        return NIB_ERR_OUT_OF_BOUNDS;
    }

    /* 1. Objects table */
    a->object_count = obj_cnt;
    if (obj_cnt > 0u) {
        a->objects = (nib_object_t *)calloc(obj_cnt, sizeof(*a->objects));
        if (!a->objects) return NIB_ERR_NO_MEM;
    }
    size_t pos = obj_off;
    for (uint32_t i = 0; i < obj_cnt; i++) {
        if (!read_vint32(a->data, key_off, &pos, &a->objects[i].class_index) ||
            !read_vint32(a->data, key_off, &pos, &a->objects[i].first_value) ||
            !read_vint32(a->data, key_off, &pos, &a->objects[i].value_count)) {
            return NIB_ERR_CORRUPT;
        }
    }
    if (pos != key_off) return NIB_ERR_CORRUPT;

    /* 2. Key-name table */
    a->key_count = key_cnt;
    if (key_cnt > 0u) {
        a->keys = (char **)calloc(key_cnt, sizeof(char *));
        a->key_lens = (uint32_t *)calloc(key_cnt, sizeof(uint32_t));
        if (!a->keys || !a->key_lens) return NIB_ERR_NO_MEM;
    }
    pos = key_off;
    for (uint32_t i = 0; i < key_cnt; i++) {
        uint32_t klen = 0u;
        if (!read_vint32(a->data, val_off, &pos, &klen) ||
            klen > val_off - pos) {
            return NIB_ERR_CORRUPT;
        }
        char *s = (char *)malloc((size_t)klen + 1u);
        if (!s) return NIB_ERR_NO_MEM;
        if (klen > 0u) memcpy(s, a->data + pos, klen);
        s[klen] = '\0';
        a->keys[i] = s;
        a->key_lens[i] = klen;
        pos += klen;
    }
    if (pos != val_off) return NIB_ERR_CORRUPT;

    /* 3. Coder-value table */
    a->value_count = val_cnt;
    if (val_cnt > 0u) {
        a->values = (nib_value_t *)calloc(val_cnt, sizeof(*a->values));
        if (!a->values) return NIB_ERR_NO_MEM;
    }
    pos = val_off;
    for (uint32_t i = 0; i < val_cnt; i++) {
        uint32_t kref = 0u;
        if (!read_vint32(a->data, cls_off, &pos, &kref) || kref >= key_cnt ||
            pos >= cls_off) {
            return NIB_ERR_CORRUPT;
        }
        uint8_t tcode = a->data[pos++];
        nib_value_t *v = &a->values[i];
        v->key_index = kref;
        v->key = a->keys[kref];
        v->key_len = a->key_lens[kref];
        v->type = (nib_val_type_t)tcode;

        switch (tcode) {
        case NIB_VAL_INT8:
            if (cls_off - pos < 1u) return NIB_ERR_CORRUPT;
            v->v.i64 = (int8_t)a->data[pos];
            pos += 1u;
            break;
        case NIB_VAL_INT16:
            if (cls_off - pos < 2u) return NIB_ERR_CORRUPT;
            v->v.i64 = (int16_t)rd_le16(a->data + pos);
            pos += 2u;
            break;
        case NIB_VAL_INT32:
            if (cls_off - pos < 4u) return NIB_ERR_CORRUPT;
            v->v.i64 = (int32_t)rd_le32(a->data + pos);
            pos += 4u;
            break;
        case NIB_VAL_INT64:
            if (cls_off - pos < 8u) return NIB_ERR_CORRUPT;
            v->v.i64 = (int64_t)rd_le64(a->data + pos);
            pos += 8u;
            break;
        case NIB_VAL_FALSE:
            v->v.b = false;
            break;
        case NIB_VAL_TRUE:
            v->v.b = true;
            break;
        case NIB_VAL_FLOAT: {
            if (cls_off - pos < 4u) return NIB_ERR_CORRUPT;
            uint32_t u = rd_le32(a->data + pos);
            memcpy(&v->v.f32, &u, sizeof(float));
            pos += 4u;
            break;
        }
        case NIB_VAL_DOUBLE: {
            if (cls_off - pos < 8u) return NIB_ERR_CORRUPT;
            uint64_t u = rd_le64(a->data + pos);
            memcpy(&v->v.f64, &u, sizeof(double));
            pos += 8u;
            break;
        }
        case NIB_VAL_BYTES: {
            uint32_t blen = 0u;
            if (!read_vint32(a->data, cls_off, &pos, &blen) ||
                blen > cls_off - pos) {
                return NIB_ERR_CORRUPT;
            }
            v->v.bytes.ptr = a->data + pos;
            v->v.bytes.len = blen;
            pos += blen;
            break;
        }
        case NIB_VAL_NIL:
            break;
        case NIB_VAL_OBJECT_REF:
            if (cls_off - pos < 4u) return NIB_ERR_CORRUPT;
            v->v.obj_ref = rd_le32(a->data + pos);
            pos += 4u;
            break;
        default:
            return NIB_ERR_CORRUPT;
        }
    }
    if (pos != cls_off) return NIB_ERR_CORRUPT;

    /* 4. Class-name table (two-pass to allocate exact fallback pool) */
    a->class_count = cls_cnt;
    if (cls_cnt > 0u) {
        a->classes = (nib_class_t *)calloc(cls_cnt, sizeof(*a->classes));
        a->class_names = (char **)calloc(cls_cnt, sizeof(char *));
        if (!a->classes || !a->class_names) return NIB_ERR_NO_MEM;
    }

    size_t total_fb = 0u;
    size_t scan = cls_off;
    for (uint32_t i = 0; i < cls_cnt; i++) {
        uint32_t nlen = 0u, fb_cnt = 0u;
        if (!read_vint32(a->data, a->size, &scan, &nlen) ||
            !read_vint32(a->data, a->size, &scan, &fb_cnt)) {
            return NIB_ERR_CORRUPT;
        }
        if (nlen == 0u || fb_cnt > (a->size - scan) / 4u) {
            return NIB_ERR_CORRUPT;
        }
        scan += (size_t)fb_cnt * 4u;
        if (nlen > a->size - scan) return NIB_ERR_CORRUPT;
        scan += nlen;
        total_fb += fb_cnt;
    }

    if (scan == a->size - 4u &&
        memcmp(a->data + scan, "LNE\0", 4) == 0) {
        a->has_lne_trailer = true;
    } else if (scan != a->size) {
        return NIB_ERR_CORRUPT;
    }

    if (total_fb > 0u) {
        a->fallback_pool = (uint32_t *)malloc(total_fb * sizeof(uint32_t));
        if (!a->fallback_pool) return NIB_ERR_NO_MEM;
    }

    pos = cls_off;
    size_t fb_off = 0u;
    for (uint32_t i = 0; i < cls_cnt; i++) {
        uint32_t nlen = 0u, fb_cnt = 0u;
        read_vint32(a->data, a->size, &pos, &nlen);
        read_vint32(a->data, a->size, &pos, &fb_cnt);
        a->classes[i].fallback_count = fb_cnt;
        a->classes[i].fallbacks = fb_cnt ? (a->fallback_pool + fb_off) : NULL;
        for (uint32_t f = 0; f < fb_cnt; f++) {
            a->fallback_pool[fb_off++] = rd_le32(a->data + pos);
            pos += 4u;
        }
        uint32_t str_len = (nlen > 0u && a->data[pos + nlen - 1u] == 0u)
                               ? (nlen - 1u)
                               : nlen;
        char *cname = (char *)malloc((size_t)str_len + 1u);
        if (!cname) return NIB_ERR_NO_MEM;
        if (str_len > 0u) memcpy(cname, a->data + pos, str_len);
        cname[str_len] = '\0';
        a->class_names[i] = cname;
        a->classes[i].name = cname;
        a->classes[i].name_len = str_len;
        pos += nlen;
    }

    return nib_archive_validate(a);
}

nib_status_t nib_archive_validate(const nib_archive_t *arch) {
    if (!arch) return NIB_ERR_INVALID_ARG;
    for (uint32_t i = 0; i < arch->object_count; i++) {
        const nib_object_t *o = &arch->objects[i];
        if (o->class_index >= arch->class_count) return NIB_ERR_OUT_OF_BOUNDS;
        if (o->first_value > arch->value_count ||
            o->value_count > arch->value_count - o->first_value) {
            return NIB_ERR_OUT_OF_BOUNDS;
        }
    }
    for (uint32_t i = 0; i < arch->value_count; i++) {
        const nib_value_t *v = &arch->values[i];
        if (v->key_index >= arch->key_count) return NIB_ERR_OUT_OF_BOUNDS;
        if (v->type == NIB_VAL_OBJECT_REF && v->v.obj_ref >= arch->object_count) {
            return NIB_ERR_OUT_OF_BOUNDS;
        }
    }
    for (uint32_t i = 0; i < arch->class_count; i++) {
        const nib_class_t *c = &arch->classes[i];
        for (uint32_t f = 0; f < c->fallback_count; f++) {
            if (c->fallbacks[f] >= arch->class_count) {
                return NIB_ERR_OUT_OF_BOUNDS;
            }
        }
    }
    return NIB_OK;
}

nib_status_t nib_archive_open_memory(const uint8_t *buf, size_t size,
                                     nib_archive_t **out_arch) {
    if (!buf || !out_arch) return NIB_ERR_INVALID_ARG;
    *out_arch = NULL;

    nib_archive_t *a = (nib_archive_t *)calloc(1, sizeof(*a));
    if (!a) return NIB_ERR_NO_MEM;
    a->data = buf;
    a->size = size;

    nib_status_t st = parse_archive(a);
    if (st != NIB_OK) {
        nib_archive_close(a);
        return st;
    }
    *out_arch = a;
    return NIB_OK;
}

nib_status_t nib_archive_open_file(const char *path, nib_archive_t **out_arch) {
    if (!path || !out_arch) return NIB_ERR_INVALID_ARG;
    *out_arch = NULL;

    char resolved[1024];
    nib_status_t st = nib_select_component_path(path, resolved, sizeof(resolved));
    if (st != NIB_OK) return st;

    FILE *fp = fopen(resolved, "rb");
    if (!fp) return NIB_ERR_IO;
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NIB_ERR_IO;
    }
    long fsize = ftell(fp);
    if (fsize < 0 || (size_t)fsize > NIB_MAX_FILE_SIZE) {
        fclose(fp);
        return NIB_ERR_OUT_OF_BOUNDS;
    }
    if (fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return NIB_ERR_IO;
    }

    size_t sz = (size_t)fsize;
    uint8_t *buf = (uint8_t *)malloc(sz ? sz : 1u);
    if (!buf) {
        fclose(fp);
        return NIB_ERR_NO_MEM;
    }
    if (sz > 0u && fread(buf, 1, sz, fp) != sz) {
        free(buf);
        fclose(fp);
        return NIB_ERR_IO;
    }
    fclose(fp);

    nib_archive_t *a = (nib_archive_t *)calloc(1, sizeof(*a));
    if (!a) {
        free(buf);
        return NIB_ERR_NO_MEM;
    }
    a->data = buf;
    a->owned_data = buf;
    a->size = sz;

    st = parse_archive(a);
    if (st != NIB_OK) {
        nib_archive_close(a);
        return st;
    }
    *out_arch = a;
    return NIB_OK;
}

void nib_archive_close(nib_archive_t *arch) {
    if (!arch) return;
    free(arch->objects);
    if (arch->keys) {
        for (uint32_t i = 0; i < arch->key_count; i++) free(arch->keys[i]);
        free(arch->keys);
    }
    free(arch->key_lens);
    free(arch->values);
    if (arch->class_names) {
        for (uint32_t i = 0; i < arch->class_count; i++) free(arch->class_names[i]);
        free(arch->class_names);
    }
    free(arch->classes);
    free(arch->fallback_pool);
    free(arch->owned_data);
    free(arch);
}

uint32_t nib_archive_format_version(const nib_archive_t *a) { return a ? a->format_version : 0u; }
uint32_t nib_archive_coder_version(const nib_archive_t *a)  { return a ? a->coder_version : 0u; }
bool nib_archive_has_lne_trailer(const nib_archive_t *a)    { return a ? a->has_lne_trailer : false; }
uint32_t nib_archive_object_count(const nib_archive_t *a)   { return a ? a->object_count : 0u; }
uint32_t nib_archive_key_count(const nib_archive_t *a)      { return a ? a->key_count : 0u; }
uint32_t nib_archive_value_count(const nib_archive_t *a)    { return a ? a->value_count : 0u; }
uint32_t nib_archive_class_count(const nib_archive_t *a)    { return a ? a->class_count : 0u; }

const nib_object_t *nib_archive_object_at(const nib_archive_t *a, uint32_t idx) {
    return (a && idx < a->object_count) ? &a->objects[idx] : NULL;
}

const nib_class_t *nib_archive_class_at(const nib_archive_t *a, uint32_t idx) {
    return (a && idx < a->class_count) ? &a->classes[idx] : NULL;
}

const nib_value_t *nib_archive_value_at(const nib_archive_t *a, uint32_t idx) {
    return (a && idx < a->value_count) ? &a->values[idx] : NULL;
}

const nib_value_t *nib_archive_object_get(const nib_archive_t *a,
                                          uint32_t obj_index, const char *key) {
    if (!a || !key || obj_index >= a->object_count) return NULL;
    const nib_object_t *o = &a->objects[obj_index];
    for (uint32_t i = 0; i < o->value_count; i++) {
        const nib_value_t *v = &a->values[o->first_value + i];
        if (strcmp(v->key, key) == 0) return v;
    }
    return NULL;
}

/* =========================================================================
 * Encoder (UINibEncoder-compatible 1:1 binary serializer)
 * ========================================================================= */

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
} byte_buf_t;

static bool bb_reserve(byte_buf_t *b, size_t add) {
    if (b->len + add <= b->cap) return true;
    size_t ncap = b->cap ? b->cap * 2u : 256u;
    while (ncap < b->len + add) ncap *= 2u;
    uint8_t *nd = (uint8_t *)realloc(b->data, ncap);
    if (!nd) return false;
    b->data = nd;
    b->cap = ncap;
    return true;
}

static bool bb_append(byte_buf_t *b, const void *src, size_t n) {
    if (!bb_reserve(b, n)) return false;
    if (n > 0u) memcpy(b->data + b->len, src, n);
    b->len += n;
    return true;
}

static bool bb_put_u8(byte_buf_t *b, uint8_t v) {
    return bb_append(b, &v, 1u);
}

static bool bb_put_vint32(byte_buf_t *b, uint32_t v) {
    uint8_t tmp[5];
    size_t n = 0u;
    do {
        uint8_t byte = (uint8_t)(v & 0x7fu);
        v >>= 7;
        if (v == 0u) byte |= 0x80u;
        tmp[n++] = byte;
    } while (v != 0u);
    return bb_append(b, tmp, n);
}

typedef struct {
    char *name;
    uint32_t *fallbacks;
    uint32_t fallback_count;
} w_class_t;

typedef struct {
    uint32_t key_index;
    nib_val_type_t type;
    int64_t i64;
    float f32;
    double f64;
    uint8_t *bytes;
    uint32_t bytes_len;
    uint32_t obj_ref;
} w_value_t;

struct nib_writer {
    w_class_t *classes;
    uint32_t class_count, class_cap;

    char **keys;
    uint32_t key_count, key_cap;

    nib_object_t *objects;
    uint32_t object_count, object_cap;

    w_value_t *values;
    uint32_t value_count, value_cap;

    bool emit_lne;
};

nib_writer_t *nib_writer_create(void) {
    return (nib_writer_t *)calloc(1, sizeof(nib_writer_t));
}

void nib_writer_destroy(nib_writer_t *w) {
    if (!w) return;
    for (uint32_t i = 0; i < w->class_count; i++) {
        free(w->classes[i].name);
        free(w->classes[i].fallbacks);
    }
    free(w->classes);
    for (uint32_t i = 0; i < w->key_count; i++) free(w->keys[i]);
    free(w->keys);
    free(w->objects);
    for (uint32_t i = 0; i < w->value_count; i++) free(w->values[i].bytes);
    free(w->values);
    free(w);
}

static bool intern_key(nib_writer_t *w, const char *key, uint32_t *out_idx) {
    for (uint32_t i = 0; i < w->key_count; i++) {
        if (strcmp(w->keys[i], key) == 0) {
            *out_idx = i;
            return true;
        }
    }
    if (w->key_count == w->key_cap) {
        uint32_t ncap = w->key_cap ? w->key_cap * 2u : 32u;
        char **nk = (char **)realloc(w->keys, (size_t)ncap * sizeof(char *));
        if (!nk) return false;
        w->keys = nk;
        w->key_cap = ncap;
    }
    size_t n = strlen(key);
    char *copy = (char *)malloc(n + 1u);
    if (!copy) return false;
    memcpy(copy, key, n + 1u);
    *out_idx = w->key_count;
    w->keys[w->key_count++] = copy;
    return true;
}

nib_status_t nib_writer_add_class(nib_writer_t *w, const char *name,
                                  const uint32_t *fallbacks,
                                  uint32_t fallback_count,
                                  uint32_t *out_class_index) {
    if (!w || !name || !name[0] || !out_class_index) return NIB_ERR_INVALID_ARG;
    if (fallback_count > 0u && !fallbacks) return NIB_ERR_INVALID_ARG;

    if (w->class_count == w->class_cap) {
        uint32_t ncap = w->class_cap ? w->class_cap * 2u : 16u;
        w_class_t *nc = (w_class_t *)realloc(w->classes, (size_t)ncap * sizeof(*nc));
        if (!nc) return NIB_ERR_NO_MEM;
        w->classes = nc;
        w->class_cap = ncap;
    }
    size_t n = strlen(name);
    char *ncopy = (char *)malloc(n + 1u);
    if (!ncopy) return NIB_ERR_NO_MEM;
    memcpy(ncopy, name, n + 1u);

    uint32_t *fb = NULL;
    if (fallback_count > 0u) {
        fb = (uint32_t *)malloc((size_t)fallback_count * sizeof(uint32_t));
        if (!fb) {
            free(ncopy);
            return NIB_ERR_NO_MEM;
        }
        memcpy(fb, fallbacks, (size_t)fallback_count * sizeof(uint32_t));
    }

    uint32_t idx = w->class_count++;
    w->classes[idx].name = ncopy;
    w->classes[idx].fallbacks = fb;
    w->classes[idx].fallback_count = fallback_count;
    *out_class_index = idx;
    return NIB_OK;
}

nib_status_t nib_writer_begin_object(nib_writer_t *w, uint32_t class_index,
                                     uint32_t *out_obj_index) {
    if (!w || class_index >= w->class_count) return NIB_ERR_INVALID_ARG;
    if (w->object_count == w->object_cap) {
        uint32_t ncap = w->object_cap ? w->object_cap * 2u : 16u;
        nib_object_t *no = (nib_object_t *)realloc(w->objects, (size_t)ncap * sizeof(*no));
        if (!no) return NIB_ERR_NO_MEM;
        w->objects = no;
        w->object_cap = ncap;
    }
    uint32_t idx = w->object_count++;
    w->objects[idx].class_index = class_index;
    w->objects[idx].first_value = w->value_count;
    w->objects[idx].value_count = 0u;
    if (out_obj_index) *out_obj_index = idx;
    return NIB_OK;
}

static w_value_t *append_value(nib_writer_t *w, const char *key,
                               nib_val_type_t type) {
    if (!w || !key || w->object_count == 0u) return NULL;
    uint32_t kidx = 0u;
    if (!intern_key(w, key, &kidx)) return NULL;
    if (w->value_count == w->value_cap) {
        uint32_t ncap = w->value_cap ? w->value_cap * 2u : 32u;
        w_value_t *nv = (w_value_t *)realloc(w->values, (size_t)ncap * sizeof(*nv));
        if (!nv) return NULL;
        w->values = nv;
        w->value_cap = ncap;
    }
    w_value_t *v = &w->values[w->value_count++];
    memset(v, 0, sizeof(*v));
    v->key_index = kidx;
    v->type = type;
    w->objects[w->object_count - 1u].value_count++;
    return v;
}

nib_status_t nib_writer_put_int(nib_writer_t *w, const char *key, int64_t val) {
    /* Exact Apple UINibEncoder narrowing (Docs/specs/nib-archive.md §1.5) */
    nib_val_type_t t;
    if (val >= 0 && val <= 127)            t = NIB_VAL_INT8;
    else if (val >= 128 && val <= 32767)   t = NIB_VAL_INT16;
    else if (val >= 32768 && val <= 2147483647LL) t = NIB_VAL_INT32;
    else                                   t = NIB_VAL_INT64;

    w_value_t *v = append_value(w, key, t);
    if (!v) return NIB_ERR_NO_MEM;
    v->i64 = val;
    return NIB_OK;
}

nib_status_t nib_writer_put_bool(nib_writer_t *w, const char *key, bool val) {
    w_value_t *v = append_value(w, key, val ? NIB_VAL_TRUE : NIB_VAL_FALSE);
    return v ? NIB_OK : NIB_ERR_NO_MEM;
}

nib_status_t nib_writer_put_float(nib_writer_t *w, const char *key, float val) {
    w_value_t *v = append_value(w, key, NIB_VAL_FLOAT);
    if (!v) return NIB_ERR_NO_MEM;
    v->f32 = val;
    return NIB_OK;
}

nib_status_t nib_writer_put_double(nib_writer_t *w, const char *key, double val) {
    w_value_t *v = append_value(w, key, NIB_VAL_DOUBLE);
    if (!v) return NIB_ERR_NO_MEM;
    v->f64 = val;
    return NIB_OK;
}

nib_status_t nib_writer_put_bytes(nib_writer_t *w, const char *key,
                                  const uint8_t *data, uint32_t len) {
    if (len > 0u && !data) return NIB_ERR_INVALID_ARG;
    uint8_t *copy = NULL;
    if (len > 0u) {
        copy = (uint8_t *)malloc(len);
        if (!copy) return NIB_ERR_NO_MEM;
        memcpy(copy, data, len);
    }
    w_value_t *v = append_value(w, key, NIB_VAL_BYTES);
    if (!v) {
        free(copy);
        return NIB_ERR_NO_MEM;
    }
    v->bytes = copy;
    v->bytes_len = len;
    return NIB_OK;
}

nib_status_t nib_writer_put_nil(nib_writer_t *w, const char *key) {
    return append_value(w, key, NIB_VAL_NIL) ? NIB_OK : NIB_ERR_NO_MEM;
}

nib_status_t nib_writer_put_ref(nib_writer_t *w, const char *key,
                                uint32_t obj_index) {
    w_value_t *v = append_value(w, key, NIB_VAL_OBJECT_REF);
    if (!v) return NIB_ERR_NO_MEM;
    v->obj_ref = obj_index;
    return NIB_OK;
}

void nib_writer_set_lne_trailer(nib_writer_t *w, bool emit_lne) {
    if (w) w->emit_lne = emit_lne;
}

nib_status_t nib_writer_finish(nib_writer_t *w, uint8_t **out_buf,
                               size_t *out_len) {
    if (!w || !out_buf || !out_len) return NIB_ERR_INVALID_ARG;
    *out_buf = NULL;
    *out_len = 0u;

    byte_buf_t out = {NULL, 0u, 0u};
    uint8_t hdr[NIB_HEADER_SIZE];
    memset(hdr, 0, sizeof(hdr));
    if (!bb_append(&out, hdr, sizeof(hdr))) return NIB_ERR_NO_MEM;

    /* 1. Objects table */
    uint32_t obj_off = (uint32_t)out.len;
    for (uint32_t i = 0; i < w->object_count; i++) {
        if (!bb_put_vint32(&out, w->objects[i].class_index) ||
            !bb_put_vint32(&out, w->objects[i].first_value) ||
            !bb_put_vint32(&out, w->objects[i].value_count)) {
            free(out.data);
            return NIB_ERR_NO_MEM;
        }
    }

    /* 2. Key-name table */
    uint32_t key_off = (uint32_t)out.len;
    for (uint32_t i = 0; i < w->key_count; i++) {
        uint32_t klen = (uint32_t)strlen(w->keys[i]);
        if (!bb_put_vint32(&out, klen) || !bb_append(&out, w->keys[i], klen)) {
            free(out.data);
            return NIB_ERR_NO_MEM;
        }
    }

    /* 3. Coder-value table */
    uint32_t val_off = (uint32_t)out.len;
    for (uint32_t i = 0; i < w->value_count; i++) {
        const w_value_t *v = &w->values[i];
        if (!bb_put_vint32(&out, v->key_index) ||
            !bb_put_u8(&out, (uint8_t)v->type)) {
            free(out.data);
            return NIB_ERR_NO_MEM;
        }
        uint8_t tmp[8];
        bool ok = true;
        switch (v->type) {
        case NIB_VAL_INT8:
            ok = bb_put_u8(&out, (uint8_t)(int8_t)v->i64);
            break;
        case NIB_VAL_INT16:
            wr_le16(tmp, (uint16_t)(int16_t)v->i64);
            ok = bb_append(&out, tmp, 2u);
            break;
        case NIB_VAL_INT32:
            wr_le32(tmp, (uint32_t)(int32_t)v->i64);
            ok = bb_append(&out, tmp, 4u);
            break;
        case NIB_VAL_INT64:
            wr_le64(tmp, (uint64_t)v->i64);
            ok = bb_append(&out, tmp, 8u);
            break;
        case NIB_VAL_FALSE:
        case NIB_VAL_TRUE:
        case NIB_VAL_NIL:
            break;
        case NIB_VAL_FLOAT: {
            uint32_t u = 0u;
            memcpy(&u, &v->f32, sizeof(u));
            wr_le32(tmp, u);
            ok = bb_append(&out, tmp, 4u);
            break;
        }
        case NIB_VAL_DOUBLE: {
            uint64_t u = 0u;
            memcpy(&u, &v->f64, sizeof(u));
            wr_le64(tmp, u);
            ok = bb_append(&out, tmp, 8u);
            break;
        }
        case NIB_VAL_BYTES:
            ok = bb_put_vint32(&out, v->bytes_len) &&
                 bb_append(&out, v->bytes, v->bytes_len);
            break;
        case NIB_VAL_OBJECT_REF:
            wr_le32(tmp, v->obj_ref);
            ok = bb_append(&out, tmp, 4u);
            break;
        }
        if (!ok) {
            free(out.data);
            return NIB_ERR_NO_MEM;
        }
    }

    /* 4. Class-name table */
    uint32_t cls_off = (uint32_t)out.len;
    for (uint32_t i = 0; i < w->class_count; i++) {
        uint32_t nlen = (uint32_t)strlen(w->classes[i].name) + 1u; /* include NUL */
        if (!bb_put_vint32(&out, nlen) ||
            !bb_put_vint32(&out, w->classes[i].fallback_count)) {
            free(out.data);
            return NIB_ERR_NO_MEM;
        }
        for (uint32_t f = 0; f < w->classes[i].fallback_count; f++) {
            uint8_t tmp[4];
            wr_le32(tmp, w->classes[i].fallbacks[f]);
            if (!bb_append(&out, tmp, 4u)) {
                free(out.data);
                return NIB_ERR_NO_MEM;
            }
        }
        if (!bb_append(&out, w->classes[i].name, nlen)) {
            free(out.data);
            return NIB_ERR_NO_MEM;
        }
    }

    if (w->emit_lne) {
        static const uint8_t lne[4] = {'L', 'N', 'E', 0x00};
        if (!bb_append(&out, lne, 4u)) {
            free(out.data);
            return NIB_ERR_NO_MEM;
        }
    }

    /* Patch 50-byte header */
    memcpy(out.data, NIB_MAGIC, 10);
    wr_le32(out.data + 10, 1u);  /* formatVersion */
    wr_le32(out.data + 14, 10u); /* coderVersion */
    wr_le32(out.data + 18, w->object_count);
    wr_le32(out.data + 22, obj_off);
    wr_le32(out.data + 26, w->key_count);
    wr_le32(out.data + 30, key_off);
    wr_le32(out.data + 34, w->value_count);
    wr_le32(out.data + 38, val_off);
    wr_le32(out.data + 42, w->class_count);
    wr_le32(out.data + 46, cls_off);

    *out_buf = out.data;
    *out_len = out.len;
    return NIB_OK;
}
