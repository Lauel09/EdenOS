/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Thread-safe multi-pasteboard store with lazy promise providers,
 * changeCount ownership semantics, and on-the-fly UTI/Unicode translation
 * for EdenOS /usr/libexec/pboard.
 */

#include "store.h"
#include "uti_translate.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PB_DEFAULT_MAX_FLAVOR_BYTES (64u * 1024u * 1024u)
#define PB_DEFAULT_MAX_TOTAL_BYTES  (256u * 1024u * 1024u)

typedef struct {
    char *uti;
    uint32_t flags;
    bool promise_dead;
    uint8_t *data;
    size_t data_len;
} pb_flavor_t;

typedef struct {
    uint64_t item_id;
    pb_flavor_t *flavors;
    uint32_t flavor_count;
    uint32_t flavor_cap;
} pb_item_t;

typedef struct {
    char *name;
    bool is_unique;
    uint64_t change_count;
    uint64_t owner_peer_id;
    char *drop_destination;
    pb_item_t *items;
    uint32_t item_count;
    uint32_t item_cap;
} pb_board_t;

struct pb_store {
    pthread_mutex_t mu;
    pb_board_t *boards;
    uint32_t board_count;
    uint32_t board_cap;
    uint64_t next_unique_id;

    size_t total_bytes;
    size_t max_flavor_bytes;
    size_t max_total_bytes;

    pb_promise_resolver_fn promise_resolver;
    void *promise_ctx;
};

static char *dup_str(const char *s) {
    size_t n = strlen(s);
    char *d = (char *)malloc(n + 1u);
    if (d) memcpy(d, s, n + 1u);
    return d;
}

static void free_flavor(pb_store_t *store, pb_flavor_t *f) {
    if (f->data) {
        if (store->total_bytes >= f->data_len) {
            store->total_bytes -= f->data_len;
        } else {
            store->total_bytes = 0u;
        }
        free(f->data);
    }
    free(f->uti);
    memset(f, 0, sizeof(*f));
}

static void free_item(pb_store_t *store, pb_item_t *it) {
    for (uint32_t i = 0; i < it->flavor_count; i++) {
        free_flavor(store, &it->flavors[i]);
    }
    free(it->flavors);
    memset(it, 0, sizeof(*it));
}

static void clear_board_items(pb_store_t *store, pb_board_t *b) {
    for (uint32_t i = 0; i < b->item_count; i++) {
        free_item(store, &b->items[i]);
    }
    free(b->items);
    b->items = NULL;
    b->item_count = 0u;
    b->item_cap = 0u;
    free(b->drop_destination);
    b->drop_destination = NULL;
}

static inline uint64_t canonical_item_id(uint64_t item_id) {
    return (item_id == 0u) ? 1u : item_id;
}

static void free_board(pb_store_t *store, pb_board_t *b) {
    clear_board_items(store, b);
    free(b->name);
    memset(b, 0, sizeof(*b));
}

static pb_board_t *find_board_locked(pb_store_t *store, const char *raw_name) {
    const char *canon = pb_canonical_pboard_name(raw_name);
    if (!canon) return NULL;
    for (uint32_t i = 0; i < store->board_count; i++) {
        if (strcmp(store->boards[i].name, canon) == 0) {
            return &store->boards[i];
        }
    }
    return NULL;
}

static pb_board_t *get_or_create_board_locked(pb_store_t *store,
                                              const char *raw_name,
                                              bool is_unique,
                                              uint64_t owner_peer_id) {
    pb_board_t *existing = find_board_locked(store, raw_name);
    if (existing) return existing;

    if (store->board_count == store->board_cap) {
        uint32_t ncap = store->board_cap ? store->board_cap * 2u : 8u;
        pb_board_t *nb = (pb_board_t *)realloc(store->boards, (size_t)ncap * sizeof(*nb));
        if (!nb) return NULL;
        store->boards = nb;
        store->board_cap = ncap;
    }

    const char *canon = pb_canonical_pboard_name(raw_name);
    char *name_copy = dup_str(canon);
    if (!name_copy) return NULL;

    pb_board_t *b = &store->boards[store->board_count++];
    memset(b, 0, sizeof(*b));
    b->name = name_copy;
    b->is_unique = is_unique;
    b->change_count = 1u;
    b->owner_peer_id = owner_peer_id;
    return b;
}

static pb_item_t *find_item_locked(pb_board_t *b, uint64_t item_id) {
    for (uint32_t i = 0; i < b->item_count; i++) {
        if (b->items[i].item_id == item_id) {
            return &b->items[i];
        }
    }
    return NULL;
}

static pb_flavor_t *find_flavor_locked(pb_item_t *it, const char *canon_uti) {
    for (uint32_t i = 0; i < it->flavor_count; i++) {
        if (strcmp(it->flavors[i].uti, canon_uti) == 0) {
            return &it->flavors[i];
        }
    }
    return NULL;
}

static bool flavor_visible_to(const pb_board_t *b, const pb_flavor_t *f,
                              uint64_t peer_id) {
    if ((f->flags & PB_FLAVOR_SENDER_ONLY) != 0u && peer_id != b->owner_peer_id) {
        return false;
    }
    return true;
}

/* Find a translatable Unicode text source flavor on `it` visible to `peer_id`. */
static pb_flavor_t *find_text_source_locked(const pb_board_t *b, pb_item_t *it,
                                            uint64_t peer_id) {
    /* Prefer UTF-8 first, then UTF-16 native, then UTF-16 external */
    static const char *const k_order[] = {
        "public.utf8-plain-text",
        "public.utf16-plain-text",
        "public.utf16-external-plain-text"
    };
    for (size_t k = 0; k < 3u; k++) {
        pb_flavor_t *f = find_flavor_locked(it, k_order[k]);
        if (f && flavor_visible_to(b, f, peer_id)) {
            return f;
        }
    }
    return NULL;
}

pb_store_t *pb_store_create(const pb_store_config_t *cfg) {
    pb_store_t *s = (pb_store_t *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    if (pthread_mutex_init(&s->mu, NULL) != 0) {
        free(s);
        return NULL;
    }
    s->max_flavor_bytes =
        (cfg && cfg->max_flavor_bytes > 0u) ? cfg->max_flavor_bytes
                                            : PB_DEFAULT_MAX_FLAVOR_BYTES;
    s->max_total_bytes =
        (cfg && cfg->max_total_bytes > 0u) ? cfg->max_total_bytes
                                           : PB_DEFAULT_MAX_TOTAL_BYTES;
    if (cfg) {
        s->promise_resolver = cfg->promise_resolver;
        s->promise_ctx = cfg->promise_ctx;
    }
    s->next_unique_id = 1u;

    /* Pre-create standard macOS pasteboards */
    static const char *const k_builtin[] = {
        "com.apple.pasteboard.clipboard",
        "com.apple.pasteboard.find",
        "com.apple.pasteboard.drag",
        "com.apple.pasteboard.font",
        "com.apple.pasteboard.ruler"
    };
    for (size_t i = 0; i < sizeof(k_builtin) / sizeof(k_builtin[0]); i++) {
        (void)get_or_create_board_locked(s, k_builtin[i], false, 0u);
    }
    return s;
}

void pb_store_destroy(pb_store_t *store) {
    if (!store) return;
    pthread_mutex_lock(&store->mu);
    for (uint32_t i = 0; i < store->board_count; i++) {
        free_board(store, &store->boards[i]);
    }
    free(store->boards);
    pthread_mutex_unlock(&store->mu);
    pthread_mutex_destroy(&store->mu);
    free(store);
}

pb_status_t pb_store_open(pb_store_t *store, const char *name, uint64_t peer_id,
                          char *out_name, size_t out_name_cap,
                          uint64_t *out_change_count) {
    if (!store) return PB_ERR_INVALID_ARG;
    pthread_mutex_lock(&store->mu);

    pb_board_t *b = NULL;
    if (!name || name[0] == '\0') {
        char uniq[96];
        snprintf(uniq, sizeof(uniq), "com.apple.pasteboard.unique.%llu",
                 (unsigned long long)store->next_unique_id++);
        b = get_or_create_board_locked(store, uniq, true, peer_id);
    } else {
        b = get_or_create_board_locked(store, name, false, 0u);
    }

    if (!b) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NO_MEM;
    }
    if (out_name && out_name_cap > 0u) {
        snprintf(out_name, out_name_cap, "%s", b->name);
    }
    if (out_change_count) {
        *out_change_count = b->change_count;
    }
    pthread_mutex_unlock(&store->mu);
    return PB_OK;
}

pb_status_t pb_store_release_unique(pb_store_t *store, const char *name,
                                    uint64_t peer_id) {
    if (!store || !name) return PB_ERR_INVALID_ARG;
    pthread_mutex_lock(&store->mu);
    const char *canon = pb_canonical_pboard_name(name);
    for (uint32_t i = 0; i < store->board_count; i++) {
        if (strcmp(store->boards[i].name, canon) == 0) {
            if (!store->boards[i].is_unique) {
                pthread_mutex_unlock(&store->mu);
                return PB_ERR_INVALID_ARG;
            }
            if (store->boards[i].owner_peer_id != 0u &&
                store->boards[i].owner_peer_id != peer_id) {
                pthread_mutex_unlock(&store->mu);
                return PB_ERR_NOT_OWNER;
            }
            free_board(store, &store->boards[i]);
            if (i + 1u < store->board_count) {
                store->boards[i] = store->boards[store->board_count - 1u];
            }
            store->board_count--;
            pthread_mutex_unlock(&store->mu);
            return PB_OK;
        }
    }
    pthread_mutex_unlock(&store->mu);
    return PB_ERR_NOT_FOUND;
}

pb_status_t pb_store_sync(pb_store_t *store, const char *name, uint64_t peer_id,
                          uint64_t client_known_gen,
                          uint64_t *out_change_count,
                          uint32_t *out_sync_flags) {
    if (!store || !name) return PB_ERR_INVALID_ARG;
    pthread_mutex_lock(&store->mu);
    pb_board_t *b = find_board_locked(store, name);
    if (!b) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NOT_FOUND;
    }
    uint32_t flags = 0u;
    if (b->change_count != client_known_gen) {
        flags |= PB_SYNC_MODIFIED;
    }
    if (peer_id != 0u && b->owner_peer_id == peer_id) {
        flags |= PB_SYNC_CLIENT_IS_OWNER;
    }
    if (out_change_count) *out_change_count = b->change_count;
    if (out_sync_flags) *out_sync_flags = flags;
    pthread_mutex_unlock(&store->mu);
    return PB_OK;
}

pb_status_t pb_store_clear(pb_store_t *store, const char *name,
                           uint64_t peer_id, uint64_t *out_change_count) {
    if (!store || !name || peer_id == 0u) return PB_ERR_INVALID_ARG;
    pthread_mutex_lock(&store->mu);
    pb_board_t *b = get_or_create_board_locked(store, name, false, peer_id);
    if (!b) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NO_MEM;
    }
    clear_board_items(store, b);
    b->owner_peer_id = peer_id;
    b->change_count++;
    if (out_change_count) *out_change_count = b->change_count;
    pthread_mutex_unlock(&store->mu);
    return PB_OK;
}

pb_status_t pb_store_put_flavor(pb_store_t *store, const char *name,
                                uint64_t peer_id, uint64_t item_id,
                                const char *uti, const uint8_t *data,
                                size_t data_len, uint32_t flags) {
    if (!store || !name || !uti || uti[0] == '\0' || peer_id == 0u) {
        return PB_ERR_INVALID_ARG;
    }
    item_id = canonical_item_id(item_id);
    bool is_promised = (flags & PB_FLAVOR_PROMISED) != 0u;
    if (!is_promised && data_len > 0u && !data) {
        return PB_ERR_INVALID_ARG;
    }

    pthread_mutex_lock(&store->mu);
    pb_board_t *b = find_board_locked(store, name);
    if (!b) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NOT_FOUND;
    }
    if (b->owner_peer_id != peer_id) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NOT_OWNER;
    }
    if (!is_promised) {
        if (data_len > store->max_flavor_bytes ||
            data_len > store->max_total_bytes ||
            store->total_bytes > store->max_total_bytes - data_len) {
            pthread_mutex_unlock(&store->mu);
            return PB_ERR_QUOTA_EXCEEDED;
        }
    }

    pb_item_t *it = find_item_locked(b, item_id);
    if (!it) {
        if (b->item_count == b->item_cap) {
            uint32_t ncap = b->item_cap ? b->item_cap * 2u : 4u;
            pb_item_t *ni = (pb_item_t *)realloc(b->items, (size_t)ncap * sizeof(*ni));
            if (!ni) {
                pthread_mutex_unlock(&store->mu);
                return PB_ERR_NO_MEM;
            }
            b->items = ni;
            b->item_cap = ncap;
        }
        it = &b->items[b->item_count++];
        memset(it, 0, sizeof(*it));
        it->item_id = item_id;
    }

    const char *canon_uti = pb_canonical_uti(uti);
    if (find_flavor_locked(it, canon_uti) != NULL) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_DUPLICATE_FLAVOR;
    }

    if (it->flavor_count == it->flavor_cap) {
        uint32_t ncap = it->flavor_cap ? it->flavor_cap * 2u : 4u;
        pb_flavor_t *nf = (pb_flavor_t *)realloc(it->flavors, (size_t)ncap * sizeof(*nf));
        if (!nf) {
            pthread_mutex_unlock(&store->mu);
            return PB_ERR_NO_MEM;
        }
        it->flavors = nf;
        it->flavor_cap = ncap;
    }

    char *uti_copy = dup_str(canon_uti);
    if (!uti_copy) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NO_MEM;
    }

    uint8_t *buf = NULL;
    size_t stored_len = 0u;
    if (!is_promised && data_len > 0u) {
        buf = (uint8_t *)malloc(data_len);
        if (!buf) {
            free(uti_copy);
            pthread_mutex_unlock(&store->mu);
            return PB_ERR_NO_MEM;
        }
        memcpy(buf, data, data_len);
        stored_len = data_len;
        store->total_bytes += stored_len;
    }

    pb_flavor_t *f = &it->flavors[it->flavor_count++];
    memset(f, 0, sizeof(*f));
    f->uti = uti_copy;
    f->flags = flags;
    f->data = buf;
    f->data_len = stored_len;

    pthread_mutex_unlock(&store->mu);
    return PB_OK;
}

pb_status_t pb_store_get_item_count(pb_store_t *store, const char *name,
                                    uint32_t *out_count) {
    if (!store || !name || !out_count) return PB_ERR_INVALID_ARG;
    pthread_mutex_lock(&store->mu);
    pb_board_t *b = find_board_locked(store, name);
    if (!b) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NOT_FOUND;
    }
    *out_count = b->item_count;
    pthread_mutex_unlock(&store->mu);
    return PB_OK;
}

pb_status_t pb_store_get_item_id(pb_store_t *store, const char *name,
                                 uint32_t index, uint64_t *out_item_id) {
    if (!store || !name || !out_item_id) return PB_ERR_INVALID_ARG;
    pthread_mutex_lock(&store->mu);
    pb_board_t *b = find_board_locked(store, name);
    if (!b || index >= b->item_count) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NOT_FOUND;
    }
    *out_item_id = b->items[index].item_id;
    pthread_mutex_unlock(&store->mu);
    return PB_OK;
}

pb_status_t pb_store_copy_flavors(pb_store_t *store, const char *name,
                                  uint64_t peer_id, uint64_t item_id,
                                  char ***out_utis, uint32_t *out_count) {
    if (!store || !name || !out_utis || !out_count) return PB_ERR_INVALID_ARG;
    item_id = canonical_item_id(item_id);
    *out_utis = NULL;
    *out_count = 0u;

    pthread_mutex_lock(&store->mu);
    pb_board_t *b = find_board_locked(store, name);
    if (!b) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NOT_FOUND;
    }
    pb_item_t *it = find_item_locked(b, item_id);
    if (!it) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NOT_FOUND;
    }

    char **list = (char **)calloc(it->flavor_count ? it->flavor_count : 1u,
                                  sizeof(char *));
    if (!list) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NO_MEM;
    }

    uint32_t n = 0u;
    for (uint32_t i = 0; i < it->flavor_count; i++) {
        pb_flavor_t *f = &it->flavors[i];
        if (!flavor_visible_to(b, f, peer_id)) continue;
        if ((f->flags & PB_FLAVOR_REQUEST_ONLY) != 0u) continue;
        list[n] = dup_str(f->uti);
        if (!list[n]) {
            pb_store_free_string_list(list, n);
            pthread_mutex_unlock(&store->mu);
            return PB_ERR_NO_MEM;
        }
        n++;
    }

    *out_utis = list;
    *out_count = n;
    pthread_mutex_unlock(&store->mu);
    return PB_OK;
}

void pb_store_free_string_list(char **list, uint32_t count) {
    if (!list) return;
    for (uint32_t i = 0; i < count; i++) {
        free(list[i]);
    }
    free(list);
}

pb_status_t pb_store_get_flavor_flags(pb_store_t *store, const char *name,
                                      uint64_t peer_id, uint64_t item_id,
                                      const char *uti, uint32_t *out_flags) {
    if (!store || !name || !uti || !out_flags) return PB_ERR_INVALID_ARG;
    item_id = canonical_item_id(item_id);
    pthread_mutex_lock(&store->mu);
    pb_board_t *b = find_board_locked(store, name);
    if (!b) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NOT_FOUND;
    }
    pb_item_t *it = find_item_locked(b, item_id);
    if (!it) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NOT_FOUND;
    }

    const char *canon = pb_canonical_uti(uti);
    pb_flavor_t *f = find_flavor_locked(it, canon);
    if (f && flavor_visible_to(b, f, peer_id)) {
        *out_flags = f->flags;
        pthread_mutex_unlock(&store->mu);
        return PB_OK;
    }
    if (pb_is_unicode_text_uti(canon)) {
        pb_flavor_t *src = find_text_source_locked(b, it, peer_id);
        if (src) {
            *out_flags = src->flags | PB_FLAVOR_SYSTEM_TRANSLATED;
            pthread_mutex_unlock(&store->mu);
            return PB_OK;
        }
    }
    pthread_mutex_unlock(&store->mu);
    return PB_ERR_NOT_FOUND;
}

/*
 * Materialize a promised flavor by invoking the resolver OUTSIDE the mutex.
 * On success, caches the bytes if the board's change_count did not change.
 */
static pb_status_t resolve_promise_unlocked(pb_store_t *store,
                                            const char *canon_pb,
                                            uint64_t expected_gen,
                                            uint64_t owner_peer_id,
                                            uint64_t item_id,
                                            const char *src_uti) {
    if (!store->promise_resolver) {
        return PB_ERR_PROMISE_FAILED;
    }
    uint8_t *promised_data = NULL;
    size_t promised_len = 0u;
    pb_status_t pst = store->promise_resolver(canon_pb, item_id, src_uti,
                                              owner_peer_id, &promised_data,
                                              &promised_len,
                                              store->promise_ctx);
    if (pst != PB_OK) {
        free(promised_data);
        return PB_ERR_PROMISE_FAILED;
    }

    pthread_mutex_lock(&store->mu);
    pb_board_t *b = find_board_locked(store, canon_pb);
    if (!b || b->change_count != expected_gen) {
        pthread_mutex_unlock(&store->mu);
        free(promised_data);
        return PB_ERR_STALE_GENERATION;
    }
    if (promised_len > store->max_flavor_bytes ||
        promised_len > store->max_total_bytes ||
        store->total_bytes > store->max_total_bytes - promised_len) {
        pthread_mutex_unlock(&store->mu);
        free(promised_data);
        return PB_ERR_QUOTA_EXCEEDED;
    }

    pb_item_t *it = find_item_locked(b, item_id);
    pb_flavor_t *f = it ? find_flavor_locked(it, src_uti) : NULL;
    if (!f) {
        pthread_mutex_unlock(&store->mu);
        free(promised_data);
        return PB_ERR_NOT_FOUND;
    }
    if ((f->flags & PB_FLAVOR_PROMISED) != 0u) {
        f->data = promised_data;
        f->data_len = promised_len;
        f->flags &= ~PB_FLAVOR_PROMISED;
        store->total_bytes += promised_len;
    } else {
        /* Another thread already materialized it while we were unlocked */
        free(promised_data);
    }
    pthread_mutex_unlock(&store->mu);
    return PB_OK;
}

pb_status_t pb_store_get_flavor_data(pb_store_t *store, const char *name,
                                     uint64_t peer_id, uint64_t item_id,
                                     const char *uti, uint8_t **out_data,
                                     size_t *out_len, uint32_t *out_flags) {
    if (!store || !name || !uti || !out_data || !out_len) {
        return PB_ERR_INVALID_ARG;
    }
    item_id = canonical_item_id(item_id);
    *out_data = NULL;
    *out_len = 0u;
    if (out_flags) *out_flags = 0u;

    const char *req_canon = pb_canonical_uti(uti);
    const char *pb_canon = pb_canonical_pboard_name(name);

    for (int attempt = 0; attempt < 2; attempt++) {
        pthread_mutex_lock(&store->mu);
        pb_board_t *b = find_board_locked(store, pb_canon);
        if (!b) {
            pthread_mutex_unlock(&store->mu);
            return PB_ERR_NOT_FOUND;
        }
        pb_item_t *it = find_item_locked(b, item_id);
        if (!it) {
            pthread_mutex_unlock(&store->mu);
            return PB_ERR_NOT_FOUND;
        }

        bool translated = false;
        pb_flavor_t *f = find_flavor_locked(it, req_canon);
        if (!f || !flavor_visible_to(b, f, peer_id)) {
            f = NULL;
            if (pb_is_unicode_text_uti(req_canon)) {
                f = find_text_source_locked(b, it, peer_id);
                if (f) translated = true;
            }
        }
        if (!f) {
            pthread_mutex_unlock(&store->mu);
            return PB_ERR_NOT_FOUND;
        }

        if ((f->flags & PB_FLAVOR_PROMISED) != 0u) {
            if (f->promise_dead || attempt > 0) {
                pthread_mutex_unlock(&store->mu);
                return PB_ERR_PROMISE_FAILED;
            }
            uint64_t gen = b->change_count;
            uint64_t owner = b->owner_peer_id;
            char *src_uti_copy = dup_str(f->uti);
            char *pb_copy = dup_str(b->name);
            pthread_mutex_unlock(&store->mu);

            if (!src_uti_copy || !pb_copy) {
                free(src_uti_copy);
                free(pb_copy);
                return PB_ERR_NO_MEM;
            }
            pb_status_t rst = resolve_promise_unlocked(store, pb_copy, gen,
                                                       owner, item_id,
                                                       src_uti_copy);
            free(src_uti_copy);
            free(pb_copy);
            if (rst != PB_OK) {
                return rst;
            }
            /* Re-loop to read the now-materialized data */
            continue;
        }

        uint32_t rflags = f->flags | (translated ? PB_FLAVOR_SYSTEM_TRANSLATED : 0u);
        if (translated) {
            uint8_t *tbuf = NULL;
            size_t tlen = 0u;
            bool ok = pb_transcode_unicode_text(f->uti, f->data, f->data_len,
                                                req_canon, &tbuf, &tlen);
            pthread_mutex_unlock(&store->mu);
            if (!ok) return PB_ERR_NO_MEM;
            *out_data = tbuf;
            *out_len = tlen;
            if (out_flags) *out_flags = rflags;
            return PB_OK;
        }

        uint8_t *copy = (uint8_t *)malloc(f->data_len ? f->data_len : 1u);
        if (!copy) {
            pthread_mutex_unlock(&store->mu);
            return PB_ERR_NO_MEM;
        }
        if (f->data_len > 0u && f->data) {
            memcpy(copy, f->data, f->data_len);
        }
        *out_data = copy;
        *out_len = f->data_len;
        if (out_flags) *out_flags = rflags;
        pthread_mutex_unlock(&store->mu);
        return PB_OK;
    }

    return PB_ERR_PROMISE_FAILED;
}

void pb_store_peer_disconnected(pb_store_t *store, uint64_t peer_id) {
    if (!store || peer_id == 0u) return;
    pthread_mutex_lock(&store->mu);
    uint32_t i = 0u;
    while (i < store->board_count) {
        pb_board_t *b = &store->boards[i];
        if (b->owner_peer_id == peer_id) {
            if (b->is_unique) {
                free_board(store, b);
                if (i + 1u < store->board_count) {
                    store->boards[i] = store->boards[store->board_count - 1u];
                }
                store->board_count--;
                continue;
            }
            for (uint32_t it = 0; it < b->item_count; it++) {
                for (uint32_t fl = 0; fl < b->items[it].flavor_count; fl++) {
                    if ((b->items[it].flavors[fl].flags & PB_FLAVOR_PROMISED) != 0u) {
                        b->items[it].flavors[fl].promise_dead = true;
                    }
                }
            }
            b->owner_peer_id = 0u;
        }
        i++;
    }
    pthread_mutex_unlock(&store->mu);
}

size_t pb_store_total_bytes(pb_store_t *store) {
    if (!store) return 0u;
    pthread_mutex_lock(&store->mu);
    size_t t = store->total_bytes;
    pthread_mutex_unlock(&store->mu);
    return t;
}

pb_status_t pb_store_set_drop_destination(pb_store_t *store, const char *name,
                                          const char *url_str) {
    if (!store || !name) return PB_ERR_INVALID_ARG;
    pthread_mutex_lock(&store->mu);
    pb_board_t *b = find_board_locked(store, name);
    if (!b) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NOT_FOUND;
    }
    char *copy = (url_str && url_str[0] != '\0') ? dup_str(url_str) : NULL;
    if (url_str && url_str[0] != '\0' && !copy) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NO_MEM;
    }
    free(b->drop_destination);
    b->drop_destination = copy;
    pthread_mutex_unlock(&store->mu);
    return PB_OK;
}

pb_status_t pb_store_get_drop_destination(pb_store_t *store, const char *name,
                                          char *out_url, size_t out_cap) {
    if (!store || !name || !out_url || out_cap == 0u) return PB_ERR_INVALID_ARG;
    out_url[0] = '\0';
    pthread_mutex_lock(&store->mu);
    pb_board_t *b = find_board_locked(store, name);
    if (!b || !b->drop_destination) {
        pthread_mutex_unlock(&store->mu);
        return PB_ERR_NOT_FOUND;
    }
    snprintf(out_url, out_cap, "%s", b->drop_destination);
    pthread_mutex_unlock(&store->mu);
    return PB_OK;
}
