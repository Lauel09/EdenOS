/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * EdenOS Clean-Room LaunchServices — Uniform Type Identifier (UTI) DAG & Codec.
 */

#include "uti.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Portable ASCII Case-Insensitive Helpers
 * ========================================================================= */

static int ascii_tolower(int c) {
    return (c >= 'A' && c <= 'Z') ? (c + ('a' - 'A')) : c;
}

static int ls_strcasecmp(const char *a, const char *b) {
    if (!a && !b) return 0;
    if (!a) return -1;
    if (!b) return 1;
    while (*a && *b) {
        int ca = ascii_tolower((unsigned char)*a);
        int cb = ascii_tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return ascii_tolower((unsigned char)*a) - ascii_tolower((unsigned char)*b);
}

static int ls_strncasecmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int ca = ascii_tolower((unsigned char)a[i]);
        int cb = ascii_tolower((unsigned char)b[i]);
        if (ca != cb || ca == 0) return ca - cb;
    }
    return 0;
}

static char *ls_strdup(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s);
    char *copy = (char *)malloc(len + 1u);
    if (!copy) return NULL;
    memcpy(copy, s, len + 1u);
    return copy;
}

/* =========================================================================
 * Apple Dynamic UTI Base32 Codec
 * Alphabet omits 'i', 'j', 'l', 'o' (32 characters: 5 bits/symbol).
 * ========================================================================= */

static const char kDynAlphabet[33] = "abcdefghkmnpqrstuvwxyz0123456789";

static int dyn_b32_val(char ch) {
    int c = ascii_tolower((unsigned char)ch);
    for (int i = 0; i < 32; i++) {
        if (kDynAlphabet[i] == c) return i;
    }
    return -1;
}

static int dyn_b32_encode(const uint8_t *in, size_t in_len, char *out, size_t out_cap) {
    size_t out_pos = 0;
    uint32_t bitbuf = 0;
    int bits = 0;

    for (size_t i = 0; i < in_len; i++) {
        bitbuf = (bitbuf << 8) | in[i];
        bits += 8;
        while (bits >= 5) {
            bits -= 5;
            if (out_pos + 1u >= out_cap) return -1;
            out[out_pos++] = kDynAlphabet[(bitbuf >> bits) & 0x1Fu];
        }
    }
    if (bits > 0) {
        if (out_pos + 1u >= out_cap) return -1;
        out[out_pos++] = kDynAlphabet[(bitbuf << (5 - bits)) & 0x1Fu];
    }
    if (out_pos >= out_cap) return -1;
    out[out_pos] = '\0';
    return 0;
}

static int dyn_b32_decode(const char *in, uint8_t *out, size_t out_cap, size_t *out_len) {
    size_t pos = 0;
    uint32_t bitbuf = 0;
    int bits = 0;

    for (const char *p = in; *p; p++) {
        int v = dyn_b32_val(*p);
        if (v < 0) return -1;
        bitbuf = (bitbuf << 5) | (uint32_t)v;
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            if (pos >= out_cap) return -1;
            out[pos++] = (uint8_t)((bitbuf >> bits) & 0xFFu);
        }
    }
    if (out_len) *out_len = pos;
    return 0;
}

bool ls_uti_equal(const char *uti_a, const char *uti_b) {
    if (!uti_a || !uti_b) return false;
    return ls_strcasecmp(uti_a, uti_b) == 0;
}

bool ls_uti_is_dynamic(const char *uti) {
    if (!uti) return false;
    return ls_strncasecmp(uti, "dyn.", 4u) == 0;
}

/* Apple dynamic UTI tag-class key numbers:
 *   0 = conforming parent UTI
 *   1 = public.filename-extension
 *   2 = com.apple.ostype
 *   3 = public.mime-type
 *   4 = com.apple.nspboard-type
 */
static int tag_class_to_apple_key(ls_tag_class_t cls) {
    switch (cls) {
        case LS_TAG_CLASS_FILENAME_EXTENSION: return 1;
        case LS_TAG_CLASS_OS_TYPE:            return 2;
        case LS_TAG_CLASS_MIME_TYPE:          return 3;
        case LS_TAG_CLASS_NSPBOARD_TYPE:      return 4;
    }
    return -1;
}

static int apple_key_to_tag_class(int key, ls_tag_class_t *out) {
    switch (key) {
        case 1: *out = LS_TAG_CLASS_FILENAME_EXTENSION; return 0;
        case 2: *out = LS_TAG_CLASS_OS_TYPE;            return 0;
        case 3: *out = LS_TAG_CLASS_MIME_TYPE;          return 0;
        case 4: *out = LS_TAG_CLASS_NSPBOARD_TYPE;      return 0;
        default: return -1;
    }
}

int ls_uti_encode_dynamic(ls_tag_class_t tag_class,
                          const char *tag,
                          const char *conforming_to_uti,
                          char *out_uti,
                          size_t out_cap) {
    if (!tag || !*tag || !out_uti || out_cap < 8u) return -1;
    int key = tag_class_to_apple_key(tag_class);
    if (key < 0) return -1;

    /* Strip leading dot for filename extensions */
    if (tag_class == LS_TAG_CLASS_FILENAME_EXTENSION && tag[0] == '.') {
        tag++;
        if (!*tag) return -1;
    }

    char payload[512];
    int n = 0;
    if (conforming_to_uti && *conforming_to_uti) {
        n = snprintf(payload, sizeof(payload), "0=%s:%d=%s",
                     conforming_to_uti, key, tag);
    } else {
        n = snprintf(payload, sizeof(payload), "%d=%s", key, tag);
    }
    if (n <= 0 || (size_t)n >= sizeof(payload)) return -1;

    if (out_cap <= 5u) return -1;
    memcpy(out_uti, "dyn.a", 5u);
    if (dyn_b32_encode((const uint8_t *)payload, (size_t)n,
                       out_uti + 5u, out_cap - 5u) != 0) {
        return -1;
    }
    return 0;
}

int ls_uti_decode_dynamic(const char *dyn_uti,
                          ls_tag_class_t *out_tag_class,
                          char *out_tag,
                          size_t out_tag_cap,
                          char *out_conforms_to,
                          size_t out_conforms_cap) {
    if (!dyn_uti || ls_strncasecmp(dyn_uti, "dyn.a", 5u) != 0) return -1;
    if (out_conforms_to && out_conforms_cap > 0u) out_conforms_to[0] = '\0';

    uint8_t raw[512];
    size_t raw_len = 0;
    if (dyn_b32_decode(dyn_uti + 5u, raw, sizeof(raw) - 1u, &raw_len) != 0 || raw_len < 3u) {
        return -1;
    }
    raw[raw_len] = '\0';

    /* Parse colon-separated "<key>=<val>" pairs (e.g. "0=public.text:1=foo" or "1=png") */
    bool found_tag = false;
    const char *p = (const char *)raw;
    while (*p) {
        const char *next = strchr(p, ':');
        size_t seg_len = next ? (size_t)(next - p) : strlen(p);
        if (seg_len >= 3u && isdigit((unsigned char)p[0]) && p[1] == '=') {
            int key = p[0] - '0';
            const char *val = p + 2;
            size_t vlen = seg_len - 2u;
            if (key == 0) {
                if (out_conforms_to && out_conforms_cap > 0u && vlen + 1u <= out_conforms_cap) {
                    memcpy(out_conforms_to, val, vlen);
                    out_conforms_to[vlen] = '\0';
                }
            } else {
                ls_tag_class_t cls;
                if (apple_key_to_tag_class(key, &cls) == 0) {
                    if (out_tag_class) *out_tag_class = cls;
                    if (out_tag) {
                        if (vlen + 1u > out_tag_cap) return -1;
                        memcpy(out_tag, val, vlen);
                        out_tag[vlen] = '\0';
                    }
                    found_tag = true;
                }
            }
        }
        if (!next) break;
        p = next + 1;
    }
    return found_tag ? 0 : -1;
}

/* =========================================================================
 * UTI Registry Data Structures
 * ========================================================================= */

typedef struct {
    char *identifier;
    char *description;
    char *parents[LS_UTI_MAX_PARENTS];
    size_t parent_count;
    char *extensions[LS_UTI_MAX_TAGS];
    size_t extension_count;
    char *mime_types[LS_UTI_MAX_TAGS];
    size_t mime_type_count;
    ls_uti_decl_kind_t decl_kind;
} ls_uti_node_t;

struct ls_uti_registry {
    ls_uti_node_t *nodes;
    size_t count;
    size_t cap;
};

static void uti_node_free(ls_uti_node_t *n) {
    free(n->identifier);
    free(n->description);
    for (size_t i = 0; i < n->parent_count; i++) free(n->parents[i]);
    for (size_t i = 0; i < n->extension_count; i++) free(n->extensions[i]);
    for (size_t i = 0; i < n->mime_type_count; i++) free(n->mime_types[i]);
}

ls_uti_registry_t *ls_uti_registry_create(void) {
    ls_uti_registry_t *reg = (ls_uti_registry_t *)calloc(1u, sizeof(*reg));
    return reg;
}

void ls_uti_registry_destroy(ls_uti_registry_t *reg) {
    if (!reg) return;
    for (size_t i = 0; i < reg->count; i++) {
        uti_node_free(&reg->nodes[i]);
    }
    free(reg->nodes);
    free(reg);
}

size_t ls_uti_count(const ls_uti_registry_t *reg) {
    return reg ? reg->count : 0u;
}

static ls_uti_node_t *find_node_mut(ls_uti_registry_t *reg, const char *uti) {
    if (!reg || !uti) return NULL;
    for (size_t i = 0; i < reg->count; i++) {
        if (ls_strcasecmp(reg->nodes[i].identifier, uti) == 0) {
            return &reg->nodes[i];
        }
    }
    return NULL;
}

static int find_node_index(const ls_uti_registry_t *reg, const char *uti) {
    if (!reg || !uti) return -1;
    for (size_t i = 0; i < reg->count; i++) {
        if (ls_strcasecmp(reg->nodes[i].identifier, uti) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static void add_unique_str(char **arr, size_t *count, size_t max_items, const char *val) {
    if (!val || !*val || *count >= max_items) return;
    for (size_t i = 0; i < *count; i++) {
        if (ls_strcasecmp(arr[i], val) == 0) return;
    }
    char *dup = ls_strdup(val);
    if (dup) arr[(*count)++] = dup;
}

int ls_uti_register(ls_uti_registry_t *reg, const ls_uti_spec_t *spec) {
    if (!reg || !spec || !spec->identifier || !*spec->identifier) return -1;
    if (strlen(spec->identifier) >= LS_UTI_MAX_LEN) return -1;

    ls_uti_node_t *node = find_node_mut(reg, spec->identifier);
    if (!node) {
        if (reg->count == reg->cap) {
            size_t new_cap = reg->cap ? reg->cap * 2u : 64u;
            ls_uti_node_t *grown = (ls_uti_node_t *)realloc(reg->nodes, new_cap * sizeof(*grown));
            if (!grown) return -1;
            reg->nodes = grown;
            reg->cap = new_cap;
        }
        node = &reg->nodes[reg->count++];
        memset(node, 0, sizeof(*node));
        node->identifier = ls_strdup(spec->identifier);
        if (!node->identifier) {
            reg->count--;
            return -1;
        }
        node->decl_kind = spec->decl_kind;
    } else {
        /* Exported or built-in beats imported declaration metadata */
        if (spec->decl_kind == LS_UTI_DECL_EXPORTED && node->decl_kind == LS_UTI_DECL_IMPORTED) {
            node->decl_kind = LS_UTI_DECL_EXPORTED;
        }
    }

    if (spec->description && !node->description) {
        node->description = ls_strdup(spec->description);
    }

    for (size_t i = 0; i < spec->conforms_to_count; i++) {
        if (spec->conforms_to[i] && ls_strcasecmp(spec->conforms_to[i], spec->identifier) != 0) {
            add_unique_str(node->parents, &node->parent_count, LS_UTI_MAX_PARENTS,
                           spec->conforms_to[i]);
        }
    }
    for (size_t i = 0; i < spec->extension_count; i++) {
        const char *ext = spec->extensions[i];
        if (ext && ext[0] == '.') ext++;
        add_unique_str(node->extensions, &node->extension_count, LS_UTI_MAX_TAGS, ext);
    }
    for (size_t i = 0; i < spec->mime_type_count; i++) {
        add_unique_str(node->mime_types, &node->mime_type_count, LS_UTI_MAX_TAGS,
                       spec->mime_types[i]);
    }
    return 0;
}

bool ls_uti_is_declared(const ls_uti_registry_t *reg, const char *uti) {
    if (!reg || !uti || ls_uti_is_dynamic(uti)) return false;
    return find_node_index(reg, uti) >= 0;
}

/* =========================================================================
 * Cycle-Safe BFS Conformance Distance
 * ========================================================================= */

int ls_uti_conformance_distance(const ls_uti_registry_t *reg,
                                const char *uti,
                                const char *ancestor) {
    if (!uti || !ancestor || !*uti || !*ancestor) return -1;
    if (ls_uti_equal(uti, ancestor)) return 0;
    if (!reg) return -1;

    /* Handle dynamic UTIs by resolving their embedded parent or default public.data */
    if (ls_uti_is_dynamic(uti)) {
        char parent[LS_UTI_MAX_LEN];
        ls_tag_class_t cls = LS_TAG_CLASS_FILENAME_EXTENSION;
        if (ls_uti_decode_dynamic(uti, &cls, NULL, 0u, parent, sizeof(parent)) == 0 &&
            parent[0] != '\0') {
            int d = ls_uti_conformance_distance(reg, parent, ancestor);
            return (d >= 0) ? (d + 1) : -1;
        }
        /* Default conformance for dynamic extension/MIME UTIs is public.data */
        int d = ls_uti_conformance_distance(reg, "public.data", ancestor);
        return (d >= 0) ? (d + 1) : -1;
    }

    int start_idx = find_node_index(reg, uti);
    if (start_idx < 0) return -1;

    size_t n = reg->count;
    bool *visited = (bool *)calloc(n, sizeof(bool));
    int *queue = (int *)malloc(n * sizeof(int));
    int *dist = (int *)malloc(n * sizeof(int));
    if (!visited || !queue || !dist) {
        free(visited);
        free(queue);
        free(dist);
        return -1;
    }

    size_t head = 0, tail = 0;
    visited[start_idx] = true;
    queue[tail] = start_idx;
    dist[tail] = 0;
    tail++;

    int result = -1;
    while (head < tail) {
        int cur = queue[head];
        int cur_dist = dist[head];
        head++;

        const ls_uti_node_t *node = &reg->nodes[cur];
        for (size_t p = 0; p < node->parent_count; p++) {
            const char *pname = node->parents[p];
            if (ls_uti_equal(pname, ancestor)) {
                result = cur_dist + 1;
                goto done;
            }
            int pidx = find_node_index(reg, pname);
            if (pidx >= 0 && !visited[pidx]) {
                visited[pidx] = true;
                queue[tail] = pidx;
                dist[tail] = cur_dist + 1;
                tail++;
            }
        }
    }

done:
    free(visited);
    free(queue);
    free(dist);
    return result;
}

bool ls_uti_conforms_to(const ls_uti_registry_t *reg,
                        const char *uti,
                        const char *conforms_to_uti) {
    return ls_uti_conformance_distance(reg, uti, conforms_to_uti) >= 0;
}

/* =========================================================================
 * Tag <-> UTI Resolution
 * ========================================================================= */

static bool node_has_tag(const ls_uti_node_t *node, ls_tag_class_t cls, const char *tag) {
    if (cls == LS_TAG_CLASS_FILENAME_EXTENSION) {
        for (size_t i = 0; i < node->extension_count; i++) {
            if (ls_strcasecmp(node->extensions[i], tag) == 0) return true;
        }
    } else if (cls == LS_TAG_CLASS_MIME_TYPE) {
        for (size_t i = 0; i < node->mime_type_count; i++) {
            if (ls_strcasecmp(node->mime_types[i], tag) == 0) return true;
        }
    }
    return false;
}

int ls_uti_preferred_for_tag(const ls_uti_registry_t *reg,
                             ls_tag_class_t tag_class,
                             const char *tag,
                             const char *conforming_to_uti,
                             char *out_uti,
                             size_t out_cap) {
    if (!reg || !tag || !*tag || !out_uti || out_cap == 0u) return -1;

    if (tag_class == LS_TAG_CLASS_FILENAME_EXTENSION && tag[0] == '.') {
        tag++;
        if (!*tag) return -1;
    }

    const ls_uti_node_t *best = NULL;
    int best_score = -1;

    for (size_t i = 0; i < reg->count; i++) {
        const ls_uti_node_t *node = &reg->nodes[i];
        if (!node_has_tag(node, tag_class, tag)) continue;
        if (conforming_to_uti && *conforming_to_uti &&
            !ls_uti_conforms_to(reg, node->identifier, conforming_to_uti)) {
            continue;
        }

        /* Precedence: builtin/exported > imported; primary tag index 0 > secondary */
        int score = (node->decl_kind == LS_UTI_DECL_IMPORTED) ? 10 : 100;
        if (tag_class == LS_TAG_CLASS_FILENAME_EXTENSION && node->extension_count > 0u &&
            ls_strcasecmp(node->extensions[0], tag) == 0) {
            score += 20;
        } else if (tag_class == LS_TAG_CLASS_MIME_TYPE && node->mime_type_count > 0u &&
                   ls_strcasecmp(node->mime_types[0], tag) == 0) {
            score += 20;
        }

        if (score > best_score) {
            best_score = score;
            best = node;
        }
    }

    if (best) {
        size_t len = strlen(best->identifier);
        if (len + 1u > out_cap) return -1;
        memcpy(out_uti, best->identifier, len + 1u);
        return 0;
    }

    /* No declared UTI matched -> synthesize dynamic UTI */
    return ls_uti_encode_dynamic(tag_class, tag, conforming_to_uti, out_uti, out_cap);
}

int ls_uti_preferred_tag(const ls_uti_registry_t *reg,
                         const char *uti,
                         ls_tag_class_t tag_class,
                         char *out_tag,
                         size_t out_cap) {
    if (!reg || !uti || !*uti || !out_tag || out_cap == 0u) return -1;

    if (ls_uti_is_dynamic(uti)) {
        ls_tag_class_t cls = LS_TAG_CLASS_FILENAME_EXTENSION;
        char decoded[LS_UTI_MAX_LEN];
        if (ls_uti_decode_dynamic(uti, &cls, decoded, sizeof(decoded), NULL, 0u) == 0 &&
            cls == tag_class) {
            size_t len = strlen(decoded);
            if (len + 1u > out_cap) return -1;
            memcpy(out_tag, decoded, len + 1u);
            return 0;
        }
        return 1;
    }

    int idx = find_node_index(reg, uti);
    if (idx < 0) return 1;
    const ls_uti_node_t *node = &reg->nodes[idx];

    const char *found = NULL;
    if (tag_class == LS_TAG_CLASS_FILENAME_EXTENSION && node->extension_count > 0u) {
        found = node->extensions[0];
    } else if (tag_class == LS_TAG_CLASS_MIME_TYPE && node->mime_type_count > 0u) {
        found = node->mime_types[0];
    }

    if (!found) return 1;
    size_t len = strlen(found);
    if (len + 1u > out_cap) return -1;
    memcpy(out_tag, found, len + 1u);
    return 0;
}

/* =========================================================================
 * Built-in Apple Core UTI Hierarchy
 * ========================================================================= */

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

static int add_builtin(ls_uti_registry_t *reg,
                       const char *id,
                       const char *const *parents, size_t np,
                       const char *const *exts, size_t ne,
                       const char *const *mimes, size_t nm) {
    ls_uti_spec_t s;
    memset(&s, 0, sizeof(s));
    s.identifier = id;
    s.conforms_to = parents;
    s.conforms_to_count = np;
    s.extensions = exts;
    s.extension_count = ne;
    s.mime_types = mimes;
    s.mime_type_count = nm;
    s.decl_kind = LS_UTI_DECL_BUILTIN;
    return ls_uti_register(reg, &s);
}

int ls_uti_registry_seed_builtins(ls_uti_registry_t *reg) {
    if (!reg) return -1;

    /* Root abstract types */
    static const char *const p_item[] = {"public.item"};
    static const char *const p_data[] = {"public.data"};
    static const char *const p_data_content[] = {"public.data", "public.content"};
    static const char *const p_composite[] = {"public.data", "public.composite-content"};
    static const char *const p_text[] = {"public.text"};
    static const char *const p_plain[] = {"public.plain-text"};
    static const char *const p_source[] = {"public.source-code"};
    static const char *const p_script[] = {"public.script"};
    static const char *const p_image[] = {"public.image"};
    static const char *const p_av[] = {"public.audiovisual-content"};
    static const char *const p_movie[] = {"public.movie"};
    static const char *const p_audio[] = {"public.audio"};
    static const char *const p_dir[] = {"public.directory"};
    static const char *const p_pkg[] = {"public.directory", "com.apple.package"};
    static const char *const p_bundle[] = {"com.apple.bundle"};
    static const char *const p_app_bundle[] = {"com.apple.application", "com.apple.bundle", "com.apple.package"};
    static const char *const p_archive[] = {"public.archive"};
    static const char *const p_xml[] = {"public.xml"};

    int rc = 0;
    rc |= add_builtin(reg, "public.item", NULL, 0, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.content", NULL, 0, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.composite-content", (const char *const[]){"public.content"}, 1, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.data", p_item, 1, NULL, 0,
                      (const char *const[]){"application/octet-stream"}, 1);
    rc |= add_builtin(reg, "public.executable", p_item, 1, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.directory", p_item, 1, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.folder", p_dir, 1, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "com.apple.package", p_dir, 1, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "com.apple.bundle", p_dir, 1,
                      (const char *const[]){"bundle"}, 1, NULL, 0);
    rc |= add_builtin(reg, "com.apple.application", p_item, 1, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "com.apple.application-bundle", p_app_bundle, ARRAY_LEN(p_app_bundle),
                      (const char *const[]){"app"}, 1, NULL, 0);
    rc |= add_builtin(reg, "com.apple.mach-o-binary",
                      (const char *const[]){"public.data", "public.executable"}, 2, NULL, 0, NULL, 0);

    /* Text & markup */
    rc |= add_builtin(reg, "public.text", p_data_content, ARRAY_LEN(p_data_content), NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.plain-text", p_text, 1,
                      (const char *const[]){"txt", "text"}, 2,
                      (const char *const[]){"text/plain"}, 1);
    rc |= add_builtin(reg, "public.utf8-plain-text", p_plain, 1, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.utf16-plain-text", p_plain, 1, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.rtf", p_text, 1,
                      (const char *const[]){"rtf"}, 1,
                      (const char *const[]){"text/rtf", "application/rtf"}, 2);
    rc |= add_builtin(reg, "public.html", p_text, 1,
                      (const char *const[]){"html", "htm"}, 2,
                      (const char *const[]){"text/html"}, 1);
    rc |= add_builtin(reg, "public.xml", p_text, 1,
                      (const char *const[]){"xml"}, 1,
                      (const char *const[]){"text/xml", "application/xml"}, 2);
    rc |= add_builtin(reg, "public.json", p_text, 1,
                      (const char *const[]){"json"}, 1,
                      (const char *const[]){"application/json"}, 1);
    rc |= add_builtin(reg, "com.apple.property-list", p_data, 1,
                      (const char *const[]){"plist"}, 1, NULL, 0);
    rc |= add_builtin(reg, "com.apple.xml-property-list",
                      (const char *const[]){"public.xml", "com.apple.property-list"}, 2,
                      NULL, 0, NULL, 0);

    /* Source code & scripts */
    rc |= add_builtin(reg, "public.source-code", p_plain, 1, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.c-source", p_source, 1,
                      (const char *const[]){"c"}, 1, NULL, 0);
    rc |= add_builtin(reg, "public.c-header", p_source, 1,
                      (const char *const[]){"h"}, 1, NULL, 0);
    rc |= add_builtin(reg, "public.c-plus-plus-source", p_source, 1,
                      (const char *const[]){"cpp", "cc", "cxx", "c++"}, 4, NULL, 0);
    rc |= add_builtin(reg, "public.c-plus-plus-header", p_source, 1,
                      (const char *const[]){"hpp", "hh", "hxx"}, 3, NULL, 0);
    rc |= add_builtin(reg, "public.objective-c-source", p_source, 1,
                      (const char *const[]){"m"}, 1, NULL, 0);
    rc |= add_builtin(reg, "public.swift-source", p_source, 1,
                      (const char *const[]){"swift"}, 1, NULL, 0);
    rc |= add_builtin(reg, "public.script", p_source, 1, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.shell-script", p_script, 1,
                      (const char *const[]){"sh", "command"}, 2,
                      (const char *const[]){"text/x-shellscript"}, 1);
    rc |= add_builtin(reg, "public.python-script", p_script, 1,
                      (const char *const[]){"py"}, 1,
                      (const char *const[]){"text/x-python-script"}, 1);
    rc |= add_builtin(reg, "com.netscape.javascript-source", p_source, 1,
                      (const char *const[]){"js", "mjs"}, 2,
                      (const char *const[]){"text/javascript", "application/javascript"}, 2);

    /* Images */
    rc |= add_builtin(reg, "public.image", p_data_content, ARRAY_LEN(p_data_content), NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.png", p_image, 1,
                      (const char *const[]){"png"}, 1,
                      (const char *const[]){"image/png"}, 1);
    rc |= add_builtin(reg, "public.jpeg", p_image, 1,
                      (const char *const[]){"jpeg", "jpg"}, 2,
                      (const char *const[]){"image/jpeg"}, 1);
    rc |= add_builtin(reg, "public.tiff", p_image, 1,
                      (const char *const[]){"tiff", "tif"}, 2,
                      (const char *const[]){"image/tiff"}, 1);
    rc |= add_builtin(reg, "com.compuserve.gif", p_image, 1,
                      (const char *const[]){"gif"}, 1,
                      (const char *const[]){"image/gif"}, 1);
    rc |= add_builtin(reg, "org.webmproject.webp", p_image, 1,
                      (const char *const[]){"webp"}, 1,
                      (const char *const[]){"image/webp"}, 1);
    rc |= add_builtin(reg, "public.heic", p_image, 1,
                      (const char *const[]){"heic"}, 1,
                      (const char *const[]){"image/heic"}, 1);
    rc |= add_builtin(reg, "public.svg-image",
                      (const char *const[]){"public.image", "public.xml"}, 2,
                      (const char *const[]){"svg"}, 1,
                      (const char *const[]){"image/svg+xml"}, 1);
    rc |= add_builtin(reg, "com.apple.icns", p_image, 1,
                      (const char *const[]){"icns"}, 1, NULL, 0);

    /* Documents & archives */
    rc |= add_builtin(reg, "com.adobe.pdf", p_composite, ARRAY_LEN(p_composite),
                      (const char *const[]){"pdf"}, 1,
                      (const char *const[]){"application/pdf"}, 1);
    rc |= add_builtin(reg, "public.archive", p_data, 1, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.zip-archive", p_archive, 1,
                      (const char *const[]){"zip"}, 1,
                      (const char *const[]){"application/zip"}, 1);
    rc |= add_builtin(reg, "org.gnu.gnu-zip-archive", p_archive, 1,
                      (const char *const[]){"gz", "gzip"}, 2,
                      (const char *const[]){"application/gzip"}, 1);
    rc |= add_builtin(reg, "public.tar-archive", p_archive, 1,
                      (const char *const[]){"tar"}, 1,
                      (const char *const[]){"application/x-tar"}, 1);
    rc |= add_builtin(reg, "com.apple.disk-image-udif",
                      (const char *const[]){"public.data"}, 1,
                      (const char *const[]){"dmg"}, 1, NULL, 0);

    /* Audio & Video */
    rc |= add_builtin(reg, "public.audiovisual-content", p_data_content, ARRAY_LEN(p_data_content), NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.movie", p_av, 1, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.mpeg-4", p_movie, 1,
                      (const char *const[]){"mp4", "m4v"}, 2,
                      (const char *const[]){"video/mp4"}, 1);
    rc |= add_builtin(reg, "com.apple.quicktime-movie", p_movie, 1,
                      (const char *const[]){"mov", "qt"}, 2,
                      (const char *const[]){"video/quicktime"}, 1);
    rc |= add_builtin(reg, "public.audio", p_av, 1, NULL, 0, NULL, 0);
    rc |= add_builtin(reg, "public.mp3", p_audio, 1,
                      (const char *const[]){"mp3"}, 1,
                      (const char *const[]){"audio/mpeg"}, 1);
    rc |= add_builtin(reg, "com.microsoft.waveform-audio", p_audio, 1,
                      (const char *const[]){"wav"}, 1,
                      (const char *const[]){"audio/wav"}, 1);

    /* Suppress unused-variable warning if any helper array isn't referenced */
    (void)p_pkg;
    (void)p_bundle;
    (void)p_xml;

    return rc;
}
