/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * EdenOS Clean-Room LaunchServices — Application, Document-Role & URL Database.
 */

#include "lsdb.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* =========================================================================
 * Portable Helpers
 * ========================================================================= */

static int ascii_lower(int c) {
    return (c >= 'A' && c <= 'Z') ? (c + ('a' - 'A')) : c;
}

static int ls_ci_cmp(const char *a, const char *b) {
    if (!a && !b) return 0;
    if (!a) return -1;
    if (!b) return 1;
    while (*a && *b) {
        int ca = ascii_lower((unsigned char)*a);
        int cb = ascii_lower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return ascii_lower((unsigned char)*a) - ascii_lower((unsigned char)*b);
}

static char *ls_dup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *p = (char *)malloc(n + 1u);
    if (p) memcpy(p, s, n + 1u);
    return p;
}

static void copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0u) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1u;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

/* =========================================================================
 * Dotted Version Tuple Comparator
 * ========================================================================= */

int ls_version_compare(const char *a, const char *b) {
    if (!a) a = "";
    if (!b) b = "";
    const char *pa = a;
    const char *pb = b;

    while (*pa || *pb) {
        while (*pa == '.') pa++;
        while (*pb == '.') pb++;
        if (!*pa && !*pb) break;

        unsigned long va = 0, vb = 0;
        while (isdigit((unsigned char)*pa)) {
            va = va * 10ul + (unsigned long)(*pa - '0');
            pa++;
        }
        while (isdigit((unsigned char)*pb)) {
            vb = vb * 10ul + (unsigned long)(*pb - '0');
            pb++;
        }
        if (va < vb) return -1;
        if (va > vb) return 1;

        /* Skip any non-digit suffix up to next dot */
        while (*pa && *pa != '.') pa++;
        while (*pb && *pb != '.') pb++;
    }
    return 0;
}

/* Install-domain precedence matching macOS LaunchServices */
static int path_domain_rank(const char *path) {
    if (!path) return 0;
    if (strncmp(path, "/Applications/", 14u) == 0) return 4;
    if (strncmp(path, "/System/Applications/", 21u) == 0) return 3;
    if (strncmp(path, "/System/Library/CoreServices/", 29u) == 0) return 3;
    if (strstr(path, "/Applications/") != NULL) return 2;
    return 1;
}

/* =========================================================================
 * Internal Database Structures
 * ========================================================================= */

typedef struct {
    char **utis;
    size_t uti_count;
    ls_roles_mask_t role;
    ls_handler_rank_t rank;
} ls_doc_entry_t;

typedef struct {
    char **schemes;
    size_t scheme_count;
    ls_handler_rank_t rank;
} ls_url_entry_t;

typedef struct {
    ls_bundle_info_t info;
    ls_doc_entry_t *docs;
    size_t doc_count;
    ls_url_entry_t *urls;
    size_t url_count;
} ls_bundle_rec_t;

typedef struct {
    char uti[LS_UTI_MAX_LEN];
    ls_roles_mask_t role;
    char bundle_id[LS_MAX_BUNDLE_ID];
} ls_uti_override_t;

typedef struct {
    char scheme[LS_MAX_SCHEME];
    char bundle_id[LS_MAX_BUNDLE_ID];
} ls_url_override_t;

struct ls_db {
    pthread_rwlock_t lock;
    ls_uti_registry_t *uti_reg;
    ls_bundle_rec_t *bundles;
    size_t bundle_count;
    size_t bundle_cap;
    ls_uti_override_t *uti_overrides;
    size_t uti_override_count;
    size_t uti_override_cap;
    ls_url_override_t *url_overrides;
    size_t url_override_count;
    size_t url_override_cap;
    uint64_t generation;
};

static void bundle_rec_free(ls_bundle_rec_t *b) {
    for (size_t i = 0; i < b->doc_count; i++) {
        for (size_t j = 0; j < b->docs[i].uti_count; j++) free(b->docs[i].utis[j]);
        free(b->docs[i].utis);
    }
    free(b->docs);
    for (size_t i = 0; i < b->url_count; i++) {
        for (size_t j = 0; j < b->urls[i].scheme_count; j++) free(b->urls[i].schemes[j]);
        free(b->urls[i].schemes);
    }
    free(b->urls);
}

ls_db_t *ls_db_create(void) {
    ls_db_t *db = (ls_db_t *)calloc(1u, sizeof(*db));
    if (!db) return NULL;
    if (pthread_rwlock_init(&db->lock, NULL) != 0) {
        free(db);
        return NULL;
    }
    db->uti_reg = ls_uti_registry_create();
    if (!db->uti_reg || ls_uti_registry_seed_builtins(db->uti_reg) != 0) {
        ls_uti_registry_destroy(db->uti_reg);
        pthread_rwlock_destroy(&db->lock);
        free(db);
        return NULL;
    }
    db->generation = 1u;
    return db;
}

void ls_db_destroy(ls_db_t *db) {
    if (!db) return;
    for (size_t i = 0; i < db->bundle_count; i++) {
        bundle_rec_free(&db->bundles[i]);
    }
    free(db->bundles);
    free(db->uti_overrides);
    free(db->url_overrides);
    ls_uti_registry_destroy(db->uti_reg);
    pthread_rwlock_destroy(&db->lock);
    free(db);
}

const ls_uti_registry_t *ls_db_uti_registry(const ls_db_t *db) {
    return db ? db->uti_reg : NULL;
}

uint64_t ls_db_generation(const ls_db_t *db) {
    if (!db) return 0u;
    pthread_rwlock_rdlock((pthread_rwlock_t *)&db->lock);
    uint64_t g = db->generation;
    pthread_rwlock_unlock((pthread_rwlock_t *)&db->lock);
    return g;
}

size_t ls_db_bundle_count(const ls_db_t *db) {
    if (!db) return 0u;
    pthread_rwlock_rdlock((pthread_rwlock_t *)&db->lock);
    size_t c = db->bundle_count;
    pthread_rwlock_unlock((pthread_rwlock_t *)&db->lock);
    return c;
}

/* =========================================================================
 * Bundle Registration & Lookup
 * ========================================================================= */

static int populate_bundle_rec(ls_bundle_rec_t *dst, const ls_bundle_spec_t *spec) {
    memset(dst, 0, sizeof(*dst));
    copy_str(dst->info.bundle_id, sizeof(dst->info.bundle_id), spec->bundle_id);
    copy_str(dst->info.path, sizeof(dst->info.path), spec->path);
    copy_str(dst->info.executable, sizeof(dst->info.executable), spec->executable);
    copy_str(dst->info.version, sizeof(dst->info.version), spec->version);
    copy_str(dst->info.short_version, sizeof(dst->info.short_version), spec->short_version);
    dst->info.is_ui_element = spec->is_ui_element;
    dst->info.is_background_only = spec->is_background_only;

    if (spec->doc_type_count > 0u) {
        dst->docs = (ls_doc_entry_t *)calloc(spec->doc_type_count, sizeof(*dst->docs));
        if (!dst->docs) return -1;
        dst->doc_count = spec->doc_type_count;
        for (size_t i = 0; i < spec->doc_type_count; i++) {
            const ls_doc_type_spec_t *ds = &spec->doc_types[i];
            dst->docs[i].role = ds->role;
            dst->docs[i].rank = ds->rank;
            if (ds->uti_count > 0u) {
                dst->docs[i].utis = (char **)calloc(ds->uti_count, sizeof(char *));
                if (!dst->docs[i].utis) {
                    bundle_rec_free(dst);
                    return -1;
                }
                for (size_t j = 0; j < ds->uti_count; j++) {
                    if (ds->utis[j] && *ds->utis[j]) {
                        dst->docs[i].utis[dst->docs[i].uti_count++] = ls_dup(ds->utis[j]);
                    }
                }
            }
        }
    }

    if (spec->url_type_count > 0u) {
        dst->urls = (ls_url_entry_t *)calloc(spec->url_type_count, sizeof(*dst->urls));
        if (!dst->urls) {
            bundle_rec_free(dst);
            return -1;
        }
        dst->url_count = spec->url_type_count;
        for (size_t i = 0; i < spec->url_type_count; i++) {
            const ls_url_type_spec_t *us = &spec->url_types[i];
            dst->urls[i].rank = us->rank;
            if (us->scheme_count > 0u) {
                dst->urls[i].schemes = (char **)calloc(us->scheme_count, sizeof(char *));
                if (!dst->urls[i].schemes) {
                    bundle_rec_free(dst);
                    return -1;
                }
                for (size_t j = 0; j < us->scheme_count; j++) {
                    if (us->schemes[j] && *us->schemes[j]) {
                        dst->urls[i].schemes[dst->urls[i].scheme_count++] = ls_dup(us->schemes[j]);
                    }
                }
            }
        }
    }
    return 0;
}

int ls_db_register_bundle(ls_db_t *db, const ls_bundle_spec_t *spec) {
    if (!db || !spec || !spec->bundle_id || !*spec->bundle_id || !spec->path || !*spec->path) {
        return -1;
    }

    ls_bundle_rec_t rec;
    if (populate_bundle_rec(&rec, spec) != 0) return -1;

    pthread_rwlock_wrlock(&db->lock);

    /* Register exported and imported UTIs */
    for (size_t i = 0; i < spec->exported_uti_count; i++) {
        ls_uti_spec_t u = spec->exported_utis[i];
        u.decl_kind = LS_UTI_DECL_EXPORTED;
        (void)ls_uti_register(db->uti_reg, &u);
    }
    for (size_t i = 0; i < spec->imported_uti_count; i++) {
        ls_uti_spec_t u = spec->imported_utis[i];
        u.decl_kind = LS_UTI_DECL_IMPORTED;
        (void)ls_uti_register(db->uti_reg, &u);
    }

    /* Replace if same path is already registered */
    for (size_t i = 0; i < db->bundle_count; i++) {
        if (strcmp(db->bundles[i].info.path, spec->path) == 0) {
            bundle_rec_free(&db->bundles[i]);
            db->bundles[i] = rec;
            db->generation++;
            pthread_rwlock_unlock(&db->lock);
            return 0;
        }
    }

    if (db->bundle_count == db->bundle_cap) {
        size_t new_cap = db->bundle_cap ? db->bundle_cap * 2u : 32u;
        ls_bundle_rec_t *grown = (ls_bundle_rec_t *)realloc(db->bundles, new_cap * sizeof(*grown));
        if (!grown) {
            pthread_rwlock_unlock(&db->lock);
            bundle_rec_free(&rec);
            return -1;
        }
        db->bundles = grown;
        db->bundle_cap = new_cap;
    }

    db->bundles[db->bundle_count++] = rec;
    db->generation++;
    pthread_rwlock_unlock(&db->lock);
    return 0;
}

int ls_db_unregister_bundle(ls_db_t *db, const char *path) {
    if (!db || !path || !*path) return -1;
    pthread_rwlock_wrlock(&db->lock);
    for (size_t i = 0; i < db->bundle_count; i++) {
        if (strcmp(db->bundles[i].info.path, path) == 0) {
            bundle_rec_free(&db->bundles[i]);
            if (i + 1u < db->bundle_count) {
                memmove(&db->bundles[i], &db->bundles[i + 1u],
                        (db->bundle_count - i - 1u) * sizeof(db->bundles[0]));
            }
            db->bundle_count--;
            db->generation++;
            pthread_rwlock_unlock(&db->lock);
            return 0;
        }
    }
    pthread_rwlock_unlock(&db->lock);
    return 1;
}

int ls_db_find_bundle_by_id(const ls_db_t *db,
                            const char *bundle_id,
                            ls_bundle_info_t *out_info) {
    if (!db || !bundle_id || !*bundle_id || !out_info) return -1;
    pthread_rwlock_rdlock((pthread_rwlock_t *)&db->lock);

    const ls_bundle_rec_t *best = NULL;
    for (size_t i = 0; i < db->bundle_count; i++) {
        const ls_bundle_rec_t *b = &db->bundles[i];
        if (ls_ci_cmp(b->info.bundle_id, bundle_id) != 0) continue;
        if (!best) {
            best = b;
            continue;
        }
        int vc = ls_version_compare(b->info.version, best->info.version);
        if (vc > 0 || (vc == 0 && path_domain_rank(b->info.path) > path_domain_rank(best->info.path))) {
            best = b;
        }
    }

    if (best) {
        *out_info = best->info;
        pthread_rwlock_unlock((pthread_rwlock_t *)&db->lock);
        return 0;
    }
    pthread_rwlock_unlock((pthread_rwlock_t *)&db->lock);
    return 1;
}

int ls_db_find_bundle_by_path(const ls_db_t *db,
                              const char *path,
                              ls_bundle_info_t *out_info) {
    if (!db || !path || !*path || !out_info) return -1;
    pthread_rwlock_rdlock((pthread_rwlock_t *)&db->lock);
    for (size_t i = 0; i < db->bundle_count; i++) {
        if (strcmp(db->bundles[i].info.path, path) == 0) {
            *out_info = db->bundles[i].info;
            pthread_rwlock_unlock((pthread_rwlock_t *)&db->lock);
            return 0;
        }
    }
    pthread_rwlock_unlock((pthread_rwlock_t *)&db->lock);
    return 1;
}

/* =========================================================================
 * User Handler Overrides
 * ========================================================================= */

int ls_db_set_user_uti_handler(ls_db_t *db,
                               const char *uti,
                               ls_roles_mask_t role,
                               const char *bundle_id) {
    if (!db || !uti || !*uti || !bundle_id || !*bundle_id) return -1;
    pthread_rwlock_wrlock(&db->lock);

    for (size_t i = 0; i < db->uti_override_count; i++) {
        if (ls_uti_equal(db->uti_overrides[i].uti, uti) &&
            db->uti_overrides[i].role == role) {
            copy_str(db->uti_overrides[i].bundle_id, sizeof(db->uti_overrides[i].bundle_id), bundle_id);
            db->generation++;
            pthread_rwlock_unlock(&db->lock);
            return 0;
        }
    }

    if (db->uti_override_count == db->uti_override_cap) {
        size_t nc = db->uti_override_cap ? db->uti_override_cap * 2u : 16u;
        ls_uti_override_t *g = (ls_uti_override_t *)realloc(db->uti_overrides, nc * sizeof(*g));
        if (!g) {
            pthread_rwlock_unlock(&db->lock);
            return -1;
        }
        db->uti_overrides = g;
        db->uti_override_cap = nc;
    }

    ls_uti_override_t *ov = &db->uti_overrides[db->uti_override_count++];
    copy_str(ov->uti, sizeof(ov->uti), uti);
    ov->role = role;
    copy_str(ov->bundle_id, sizeof(ov->bundle_id), bundle_id);
    db->generation++;
    pthread_rwlock_unlock(&db->lock);
    return 0;
}

int ls_db_set_user_url_handler(ls_db_t *db,
                               const char *scheme,
                               const char *bundle_id) {
    if (!db || !scheme || !*scheme || !bundle_id || !*bundle_id) return -1;
    pthread_rwlock_wrlock(&db->lock);

    for (size_t i = 0; i < db->url_override_count; i++) {
        if (ls_ci_cmp(db->url_overrides[i].scheme, scheme) == 0) {
            copy_str(db->url_overrides[i].bundle_id, sizeof(db->url_overrides[i].bundle_id), bundle_id);
            db->generation++;
            pthread_rwlock_unlock(&db->lock);
            return 0;
        }
    }

    if (db->url_override_count == db->url_override_cap) {
        size_t nc = db->url_override_cap ? db->url_override_cap * 2u : 16u;
        ls_url_override_t *g = (ls_url_override_t *)realloc(db->url_overrides, nc * sizeof(*g));
        if (!g) {
            pthread_rwlock_unlock(&db->lock);
            return -1;
        }
        db->url_overrides = g;
        db->url_override_cap = nc;
    }

    ls_url_override_t *ov = &db->url_overrides[db->url_override_count++];
    copy_str(ov->scheme, sizeof(ov->scheme), scheme);
    copy_str(ov->bundle_id, sizeof(ov->bundle_id), bundle_id);
    db->generation++;
    pthread_rwlock_unlock(&db->lock);
    return 0;
}

/* =========================================================================
 * Handler Ranking & Resolution
 * ========================================================================= */

typedef struct {
    const ls_bundle_rec_t *bundle;
    bool is_user_override;
    int uti_distance;          /* 0 = exact match, smaller is better */
    ls_handler_rank_t rank;    /* Owner > Default > Alternate */
    int role_weight;           /* Editor(3) > Viewer(2) > Shell(1) */
} ls_candidate_t;

static int role_priority(ls_roles_mask_t role) {
    if (role & LS_ROLE_EDITOR) return 3;
    if (role & LS_ROLE_VIEWER) return 2;
    if (role & LS_ROLE_SHELL)  return 1;
    return 0;
}

static int candidate_cmp(const void *pa, const void *pb) {
    const ls_candidate_t *a = (const ls_candidate_t *)pa;
    const ls_candidate_t *b = (const ls_candidate_t *)pb;

    /* 1. User override wins */
    if (a->is_user_override != b->is_user_override) {
        return a->is_user_override ? -1 : 1;
    }
    /* 2. Shallower UTI distance (direct match beats ancestor) */
    if (a->uti_distance != b->uti_distance) {
        return (a->uti_distance < b->uti_distance) ? -1 : 1;
    }
    /* 3. LSHandlerRank (Owner > Default > Alternate) */
    if (a->rank != b->rank) {
        return (a->rank > b->rank) ? -1 : 1;
    }
    /* 4. Role weight (Editor > Viewer > Shell) */
    if (a->role_weight != b->role_weight) {
        return (a->role_weight > b->role_weight) ? -1 : 1;
    }
    /* 5. Higher CFBundleVersion wins */
    int vc = ls_version_compare(a->bundle->info.version, b->bundle->info.version);
    if (vc != 0) return (vc > 0) ? -1 : 1;
    /* 6. Install domain precedence */
    int da = path_domain_rank(a->bundle->info.path);
    int db = path_domain_rank(b->bundle->info.path);
    if (da != db) return (da > db) ? -1 : 1;
    /* 7. Deterministic tie-breaker on bundle_id */
    return ls_ci_cmp(a->bundle->info.bundle_id, b->bundle->info.bundle_id);
}

static size_t collect_uti_handlers_locked(const ls_db_t *db,
                                          const char *uti,
                                          ls_roles_mask_t roles,
                                          char (*out_ids)[LS_MAX_BUNDLE_ID],
                                          size_t max_ids) {
    if (db->bundle_count == 0u || max_ids == 0u) return 0u;

    /* Check user override bundle ID for this UTI & role */
    const char *override_id = NULL;
    for (size_t i = 0; i < db->uti_override_count; i++) {
        if (ls_uti_equal(db->uti_overrides[i].uti, uti) &&
            (db->uti_overrides[i].role == LS_ROLE_ALL ||
             (db->uti_overrides[i].role & roles) != 0u)) {
            override_id = db->uti_overrides[i].bundle_id;
            break;
        }
    }

    ls_candidate_t *cands = (ls_candidate_t *)calloc(db->bundle_count, sizeof(*cands));
    if (!cands) return 0u;
    size_t cand_count = 0u;

    for (size_t i = 0; i < db->bundle_count; i++) {
        const ls_bundle_rec_t *b = &db->bundles[i];
        bool is_ov = (override_id && ls_ci_cmp(b->info.bundle_id, override_id) == 0);

        int best_dist = -1;
        ls_handler_rank_t best_rank = LS_RANK_NONE;
        int best_role_w = 0;

        for (size_t d = 0; d < b->doc_count; d++) {
            const ls_doc_entry_t *doc = &b->docs[d];
            if (doc->rank == LS_RANK_NONE && !is_ov) continue;
            if ((doc->role & roles) == 0u && !is_ov) continue;

            for (size_t u = 0; u < doc->uti_count; u++) {
                int dist = ls_uti_conformance_distance(db->uti_reg, uti, doc->utis[u]);
                if (dist < 0) continue;
                int rw = role_priority(doc->role & roles);
                if (best_dist < 0 || dist < best_dist ||
                    (dist == best_dist && doc->rank > best_rank) ||
                    (dist == best_dist && doc->rank == best_rank && rw > best_role_w)) {
                    best_dist = dist;
                    best_rank = doc->rank;
                    best_role_w = rw;
                }
            }
        }

        if (best_dist >= 0 || is_ov) {
            ls_candidate_t *c = &cands[cand_count++];
            c->bundle = b;
            c->is_user_override = is_ov;
            c->uti_distance = (best_dist >= 0) ? best_dist : 0;
            c->rank = best_rank;
            c->role_weight = best_role_w;
        }
    }

    qsort(cands, cand_count, sizeof(*cands), candidate_cmp);

    /* Deduplicate bundle_ids while preserving ranked order */
    size_t out_n = 0u;
    for (size_t i = 0; i < cand_count && out_n < max_ids; i++) {
        bool dup = false;
        for (size_t j = 0; j < out_n; j++) {
            if (ls_ci_cmp(out_ids[j], cands[i].bundle->info.bundle_id) == 0) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            copy_str(out_ids[out_n++], LS_MAX_BUNDLE_ID, cands[i].bundle->info.bundle_id);
        }
    }

    free(cands);
    return out_n;
}

int ls_db_copy_default_handler_for_uti(const ls_db_t *db,
                                       const char *uti,
                                       ls_roles_mask_t roles,
                                       char *out_bundle_id,
                                       size_t out_cap) {
    if (!db || !uti || !*uti || !out_bundle_id || out_cap == 0u) return -1;
    char top[1][LS_MAX_BUNDLE_ID];
    pthread_rwlock_rdlock((pthread_rwlock_t *)&db->lock);
    size_t n = collect_uti_handlers_locked(db, uti, roles, top, 1u);
    pthread_rwlock_unlock((pthread_rwlock_t *)&db->lock);
    if (n == 0u) return 1;
    if (strlen(top[0]) + 1u > out_cap) return -1;
    copy_str(out_bundle_id, out_cap, top[0]);
    return 0;
}

size_t ls_db_copy_all_handlers_for_uti(const ls_db_t *db,
                                       const char *uti,
                                       ls_roles_mask_t roles,
                                       char (*out_ids)[LS_MAX_BUNDLE_ID],
                                       size_t max_ids) {
    if (!db || !uti || !*uti || !out_ids || max_ids == 0u) return 0u;
    pthread_rwlock_rdlock((pthread_rwlock_t *)&db->lock);
    size_t n = collect_uti_handlers_locked(db, uti, roles, out_ids, max_ids);
    pthread_rwlock_unlock((pthread_rwlock_t *)&db->lock);
    return n;
}

static size_t collect_url_handlers_locked(const ls_db_t *db,
                                          const char *scheme,
                                          char (*out_ids)[LS_MAX_BUNDLE_ID],
                                          size_t max_ids) {
    if (db->bundle_count == 0u || max_ids == 0u) return 0u;

    const char *override_id = NULL;
    for (size_t i = 0; i < db->url_override_count; i++) {
        if (ls_ci_cmp(db->url_overrides[i].scheme, scheme) == 0) {
            override_id = db->url_overrides[i].bundle_id;
            break;
        }
    }

    ls_candidate_t *cands = (ls_candidate_t *)calloc(db->bundle_count, sizeof(*cands));
    if (!cands) return 0u;
    size_t cand_count = 0u;

    for (size_t i = 0; i < db->bundle_count; i++) {
        const ls_bundle_rec_t *b = &db->bundles[i];
        bool is_ov = (override_id && ls_ci_cmp(b->info.bundle_id, override_id) == 0);
        ls_handler_rank_t best_rank = LS_RANK_NONE;
        bool matched = false;

        for (size_t u = 0; u < b->url_count; u++) {
            const ls_url_entry_t *ue = &b->urls[u];
            if (ue->rank == LS_RANK_NONE && !is_ov) continue;
            for (size_t s = 0; s < ue->scheme_count; s++) {
                if (ls_ci_cmp(ue->schemes[s], scheme) == 0) {
                    if (!matched || ue->rank > best_rank) {
                        matched = true;
                        best_rank = ue->rank;
                    }
                }
            }
        }

        if (matched || is_ov) {
            ls_candidate_t *c = &cands[cand_count++];
            c->bundle = b;
            c->is_user_override = is_ov;
            c->uti_distance = 0;
            c->rank = best_rank;
            c->role_weight = 0;
        }
    }

    qsort(cands, cand_count, sizeof(*cands), candidate_cmp);

    size_t out_n = 0u;
    for (size_t i = 0; i < cand_count && out_n < max_ids; i++) {
        bool dup = false;
        for (size_t j = 0; j < out_n; j++) {
            if (ls_ci_cmp(out_ids[j], cands[i].bundle->info.bundle_id) == 0) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            copy_str(out_ids[out_n++], LS_MAX_BUNDLE_ID, cands[i].bundle->info.bundle_id);
        }
    }

    free(cands);
    return out_n;
}

int ls_db_copy_default_handler_for_url_scheme(const ls_db_t *db,
                                              const char *scheme,
                                              char *out_bundle_id,
                                              size_t out_cap) {
    if (!db || !scheme || !*scheme || !out_bundle_id || out_cap == 0u) return -1;
    char top[1][LS_MAX_BUNDLE_ID];
    pthread_rwlock_rdlock((pthread_rwlock_t *)&db->lock);
    size_t n = collect_url_handlers_locked(db, scheme, top, 1u);
    pthread_rwlock_unlock((pthread_rwlock_t *)&db->lock);
    if (n == 0u) return 1;
    if (strlen(top[0]) + 1u > out_cap) return -1;
    copy_str(out_bundle_id, out_cap, top[0]);
    return 0;
}

size_t ls_db_copy_all_handlers_for_url_scheme(const ls_db_t *db,
                                              const char *scheme,
                                              char (*out_ids)[LS_MAX_BUNDLE_ID],
                                              size_t max_ids) {
    if (!db || !scheme || !*scheme || !out_ids || max_ids == 0u) return 0u;
    pthread_rwlock_rdlock((pthread_rwlock_t *)&db->lock);
    size_t n = collect_url_handlers_locked(db, scheme, out_ids, max_ids);
    pthread_rwlock_unlock((pthread_rwlock_t *)&db->lock);
    return n;
}

int ls_db_copy_default_handler_for_filename(const ls_db_t *db,
                                            const char *filename,
                                            ls_roles_mask_t roles,
                                            char *out_bundle_id,
                                            size_t out_cap) {
    if (!db || !filename || !*filename || !out_bundle_id || out_cap == 0u) return -1;
    const char *slash = strrchr(filename, '/');
    const char *base = slash ? (slash + 1) : filename;
    const char *dot = strrchr(base, '.');
    if (!dot || dot == base || dot[1] == '\0') {
        return ls_db_copy_default_handler_for_uti(db, "public.data", roles, out_bundle_id, out_cap);
    }

    char uti[LS_UTI_MAX_LEN];
    pthread_rwlock_rdlock((pthread_rwlock_t *)&db->lock);
    int rc = ls_uti_preferred_for_tag(db->uti_reg, LS_TAG_CLASS_FILENAME_EXTENSION,
                                      dot + 1, NULL, uti, sizeof(uti));
    pthread_rwlock_unlock((pthread_rwlock_t *)&db->lock);
    if (rc != 0) return -1;

    return ls_db_copy_default_handler_for_uti(db, uti, roles, out_bundle_id, out_cap);
}

int ls_db_copy_default_handler_for_url(const ls_db_t *db,
                                       const char *url,
                                       char *out_bundle_id,
                                       size_t out_cap) {
    if (!db || !url || !*url || !out_bundle_id || out_cap == 0u) return -1;
    const char *colon = strchr(url, ':');
    if (!colon || colon == url) return -1;
    size_t slen = (size_t)(colon - url);
    if (slen >= LS_MAX_SCHEME) return -1;

    char scheme[LS_MAX_SCHEME];
    memcpy(scheme, url, slen);
    scheme[slen] = '\0';
    return ls_db_copy_default_handler_for_url_scheme(db, scheme, out_bundle_id, out_cap);
}

/* =========================================================================
 * Atomic Binary Snapshot Persistence (LSDB v1 + CRC32)
 * ========================================================================= */

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t len) {
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

typedef struct {
    uint8_t *buf;
    size_t len;
    size_t cap;
} ls_wbuf_t;

static int wb_put(ls_wbuf_t *wb, const void *data, size_t n) {
    if (wb->len + n > wb->cap) {
        size_t nc = wb->cap ? wb->cap * 2u : 4096u;
        while (nc < wb->len + n) nc *= 2u;
        uint8_t *g = (uint8_t *)realloc(wb->buf, nc);
        if (!g) return -1;
        wb->buf = g;
        wb->cap = nc;
    }
    memcpy(wb->buf + wb->len, data, n);
    wb->len += n;
    return 0;
}

static int wb_u32(ls_wbuf_t *wb, uint32_t v) {
    uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    return wb_put(wb, b, 4u);
}

static int wb_u64(ls_wbuf_t *wb, uint64_t v) {
    return (wb_u32(wb, (uint32_t)v) == 0 && wb_u32(wb, (uint32_t)(v >> 32)) == 0) ? 0 : -1;
}

static int wb_str(ls_wbuf_t *wb, const char *s) {
    uint32_t len = s ? (uint32_t)strlen(s) : 0u;
    if (wb_u32(wb, len) != 0) return -1;
    return (len > 0u) ? wb_put(wb, s, len) : 0;
}

typedef struct {
    const uint8_t *buf;
    size_t len;
    size_t pos;
} ls_rbuf_t;

static int rb_u32(ls_rbuf_t *rb, uint32_t *out) {
    if (rb->pos + 4u > rb->len) return -1;
    const uint8_t *p = rb->buf + rb->pos;
    *out = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    rb->pos += 4u;
    return 0;
}

static int rb_u64(ls_rbuf_t *rb, uint64_t *out) {
    uint32_t lo = 0, hi = 0;
    if (rb_u32(rb, &lo) != 0 || rb_u32(rb, &hi) != 0) return -1;
    *out = (uint64_t)lo | ((uint64_t)hi << 32);
    return 0;
}

static int rb_str_copy(ls_rbuf_t *rb, char *dst, size_t cap) {
    uint32_t len = 0;
    if (rb_u32(rb, &len) != 0 || rb->pos + len > rb->len || len >= cap) return -1;
    memcpy(dst, rb->buf + rb->pos, len);
    dst[len] = '\0';
    rb->pos += len;
    return 0;
}

static char *rb_str_alloc(ls_rbuf_t *rb) {
    uint32_t len = 0;
    if (rb_u32(rb, &len) != 0 || rb->pos + len > rb->len || len > 4096u) return NULL;
    char *s = (char *)malloc((size_t)len + 1u);
    if (!s) return NULL;
    memcpy(s, rb->buf + rb->pos, len);
    s[len] = '\0';
    rb->pos += len;
    return s;
}

int ls_db_save_snapshot(const ls_db_t *db, const char *filepath) {
    if (!db || !filepath || !*filepath) return -1;

    ls_wbuf_t wb = {0};
    pthread_rwlock_rdlock((pthread_rwlock_t *)&db->lock);

    /* 16-byte header: "LSDB" + version(1) + crc32(placeholder) + payload_len(placeholder) */
    int rc = 0;
    rc |= wb_put(&wb, "LSDB", 4u);
    rc |= wb_u32(&wb, 1u);
    rc |= wb_u32(&wb, 0u);
    rc |= wb_u32(&wb, 0u);

    /* Payload */
    rc |= wb_u64(&wb, db->generation);
    rc |= wb_u32(&wb, (uint32_t)db->bundle_count);
    for (size_t i = 0; i < db->bundle_count && rc == 0; i++) {
        const ls_bundle_rec_t *b = &db->bundles[i];
        rc |= wb_str(&wb, b->info.bundle_id);
        rc |= wb_str(&wb, b->info.path);
        rc |= wb_str(&wb, b->info.executable);
        rc |= wb_str(&wb, b->info.version);
        rc |= wb_str(&wb, b->info.short_version);
        rc |= wb_u32(&wb, (b->info.is_ui_element ? 1u : 0u) | (b->info.is_background_only ? 2u : 0u));

        rc |= wb_u32(&wb, (uint32_t)b->doc_count);
        for (size_t d = 0; d < b->doc_count && rc == 0; d++) {
            rc |= wb_u32(&wb, (uint32_t)b->docs[d].role);
            rc |= wb_u32(&wb, (uint32_t)b->docs[d].rank);
            rc |= wb_u32(&wb, (uint32_t)b->docs[d].uti_count);
            for (size_t u = 0; u < b->docs[d].uti_count && rc == 0; u++) {
                rc |= wb_str(&wb, b->docs[d].utis[u]);
            }
        }
        rc |= wb_u32(&wb, (uint32_t)b->url_count);
        for (size_t u = 0; u < b->url_count && rc == 0; u++) {
            rc |= wb_u32(&wb, (uint32_t)b->urls[u].rank);
            rc |= wb_u32(&wb, (uint32_t)b->urls[u].scheme_count);
            for (size_t s = 0; s < b->urls[u].scheme_count && rc == 0; s++) {
                rc |= wb_str(&wb, b->urls[u].schemes[s]);
            }
        }
    }

    rc |= wb_u32(&wb, (uint32_t)db->uti_override_count);
    for (size_t i = 0; i < db->uti_override_count && rc == 0; i++) {
        rc |= wb_str(&wb, db->uti_overrides[i].uti);
        rc |= wb_u32(&wb, (uint32_t)db->uti_overrides[i].role);
        rc |= wb_str(&wb, db->uti_overrides[i].bundle_id);
    }

    rc |= wb_u32(&wb, (uint32_t)db->url_override_count);
    for (size_t i = 0; i < db->url_override_count && rc == 0; i++) {
        rc |= wb_str(&wb, db->url_overrides[i].scheme);
        rc |= wb_str(&wb, db->url_overrides[i].bundle_id);
    }

    pthread_rwlock_unlock((pthread_rwlock_t *)&db->lock);

    if (rc != 0 || wb.len < 16u) {
        free(wb.buf);
        return -1;
    }

    uint32_t payload_len = (uint32_t)(wb.len - 16u);
    uint32_t crc = crc32_update(0u, wb.buf + 16u, payload_len);
    wb.buf[8]  = (uint8_t)crc;
    wb.buf[9]  = (uint8_t)(crc >> 8);
    wb.buf[10] = (uint8_t)(crc >> 16);
    wb.buf[11] = (uint8_t)(crc >> 24);
    wb.buf[12] = (uint8_t)payload_len;
    wb.buf[13] = (uint8_t)(payload_len >> 8);
    wb.buf[14] = (uint8_t)(payload_len >> 16);
    wb.buf[15] = (uint8_t)(payload_len >> 24);

    char tmp_path[LS_MAX_PATH + 32];
    int tn = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%ld", filepath, (long)getpid());
    if (tn <= 0 || (size_t)tn >= sizeof(tmp_path)) {
        free(wb.buf);
        return -1;
    }

    int fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        free(wb.buf);
        return -1;
    }

    size_t written = 0u;
    while (written < wb.len) {
        ssize_t w = write(fd, wb.buf + written, wb.len - written);
        if (w < 0) {
            if (errno == EINTR) continue;
            close(fd);
            unlink(tmp_path);
            free(wb.buf);
            return -1;
        }
        written += (size_t)w;
    }
    (void)fsync(fd);
    close(fd);
    free(wb.buf);

    if (rename(tmp_path, filepath) != 0) {
        unlink(tmp_path);
        return -1;
    }
    return 0;
}

int ls_db_load_snapshot(ls_db_t *db, const char *filepath) {
    if (!db || !filepath || !*filepath) return -1;
    FILE *fp = fopen(filepath, "rb");
    if (!fp) return -1;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return -1; }
    long sz = ftell(fp);
    if (sz < 16 || sz > 64 * 1024 * 1024) { fclose(fp); return -1; }
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return -1; }

    uint8_t *raw = (uint8_t *)malloc((size_t)sz);
    if (!raw) { fclose(fp); return -1; }
    if (fread(raw, 1u, (size_t)sz, fp) != (size_t)sz) {
        free(raw);
        fclose(fp);
        return -1;
    }
    fclose(fp);

    ls_rbuf_t rb = {raw, (size_t)sz, 0u};
    if (memcmp(raw, "LSDB", 4u) != 0) { free(raw); return -1; }
    rb.pos = 4u;

    uint32_t ver = 0, expected_crc = 0, payload_len = 0;
    if (rb_u32(&rb, &ver) != 0 || ver != 1u ||
        rb_u32(&rb, &expected_crc) != 0 ||
        rb_u32(&rb, &payload_len) != 0 ||
        16u + (size_t)payload_len != (size_t)sz) {
        free(raw);
        return -1;
    }

    uint32_t actual_crc = crc32_update(0u, raw + 16u, payload_len);
    if (actual_crc != expected_crc) {
        free(raw);
        return -1;
    }

    uint64_t gen = 0;
    uint32_t bcount = 0;
    if (rb_u64(&rb, &gen) != 0 || rb_u32(&rb, &bcount) != 0 || bcount > 65536u) {
        free(raw);
        return -1;
    }

    ls_bundle_rec_t *bundles = bcount ? (ls_bundle_rec_t *)calloc(bcount, sizeof(*bundles)) : NULL;
    if (bcount && !bundles) { free(raw); return -1; }

    for (uint32_t i = 0; i < bcount; i++) {
        ls_bundle_rec_t *b = &bundles[i];
        uint32_t flags = 0, dcount = 0, ucount = 0;
        if (rb_str_copy(&rb, b->info.bundle_id, sizeof(b->info.bundle_id)) != 0 ||
            rb_str_copy(&rb, b->info.path, sizeof(b->info.path)) != 0 ||
            rb_str_copy(&rb, b->info.executable, sizeof(b->info.executable)) != 0 ||
            rb_str_copy(&rb, b->info.version, sizeof(b->info.version)) != 0 ||
            rb_str_copy(&rb, b->info.short_version, sizeof(b->info.short_version)) != 0 ||
            rb_u32(&rb, &flags) != 0 ||
            rb_u32(&rb, &dcount) != 0 || dcount > 4096u) {
            goto fail;
        }
        b->info.is_ui_element = (flags & 1u) != 0u;
        b->info.is_background_only = (flags & 2u) != 0u;
        if (dcount > 0u) {
            b->docs = (ls_doc_entry_t *)calloc(dcount, sizeof(*b->docs));
            if (!b->docs) goto fail;
            b->doc_count = dcount;
            for (uint32_t d = 0; d < dcount; d++) {
                uint32_t role = 0, rank = 0, nutis = 0;
                if (rb_u32(&rb, &role) != 0 || rb_u32(&rb, &rank) != 0 ||
                    rb_u32(&rb, &nutis) != 0 || nutis > 1024u) goto fail;
                b->docs[d].role = (ls_roles_mask_t)role;
                b->docs[d].rank = (ls_handler_rank_t)rank;
                if (nutis > 0u) {
                    b->docs[d].utis = (char **)calloc(nutis, sizeof(char *));
                    if (!b->docs[d].utis) goto fail;
                    for (uint32_t u = 0; u < nutis; u++) {
                        b->docs[d].utis[u] = rb_str_alloc(&rb);
                        if (!b->docs[d].utis[u]) goto fail;
                        b->docs[d].uti_count++;
                    }
                }
            }
        }
        if (rb_u32(&rb, &ucount) != 0 || ucount > 1024u) goto fail;
        if (ucount > 0u) {
            b->urls = (ls_url_entry_t *)calloc(ucount, sizeof(*b->urls));
            if (!b->urls) goto fail;
            b->url_count = ucount;
            for (uint32_t u = 0; u < ucount; u++) {
                uint32_t rank = 0, nschemes = 0;
                if (rb_u32(&rb, &rank) != 0 || rb_u32(&rb, &nschemes) != 0 || nschemes > 256u) goto fail;
                b->urls[u].rank = (ls_handler_rank_t)rank;
                if (nschemes > 0u) {
                    b->urls[u].schemes = (char **)calloc(nschemes, sizeof(char *));
                    if (!b->urls[u].schemes) goto fail;
                    for (uint32_t s = 0; s < nschemes; s++) {
                        b->urls[u].schemes[s] = rb_str_alloc(&rb);
                        if (!b->urls[u].schemes[s]) goto fail;
                        b->urls[u].scheme_count++;
                    }
                }
            }
        }
    }

    uint32_t uov_count = 0;
    if (rb_u32(&rb, &uov_count) != 0 || uov_count > 16384u) goto fail;
    ls_uti_override_t *uovs = uov_count ? (ls_uti_override_t *)calloc(uov_count, sizeof(*uovs)) : NULL;
    if (uov_count && !uovs) goto fail;
    for (uint32_t i = 0; i < uov_count; i++) {
        uint32_t role = 0;
        if (rb_str_copy(&rb, uovs[i].uti, sizeof(uovs[i].uti)) != 0 ||
            rb_u32(&rb, &role) != 0 ||
            rb_str_copy(&rb, uovs[i].bundle_id, sizeof(uovs[i].bundle_id)) != 0) {
            free(uovs);
            goto fail;
        }
        uovs[i].role = (ls_roles_mask_t)role;
    }

    uint32_t urlov_count = 0;
    if (rb_u32(&rb, &urlov_count) != 0 || urlov_count > 16384u) { free(uovs); goto fail; }
    ls_url_override_t *urlovs = urlov_count ? (ls_url_override_t *)calloc(urlov_count, sizeof(*urlovs)) : NULL;
    if (urlov_count && !urlovs) { free(uovs); goto fail; }
    for (uint32_t i = 0; i < urlov_count; i++) {
        if (rb_str_copy(&rb, urlovs[i].scheme, sizeof(urlovs[i].scheme)) != 0 ||
            rb_str_copy(&rb, urlovs[i].bundle_id, sizeof(urlovs[i].bundle_id)) != 0) {
            free(uovs);
            free(urlovs);
            goto fail;
        }
    }

    pthread_rwlock_wrlock(&db->lock);
    for (size_t i = 0; i < db->bundle_count; i++) bundle_rec_free(&db->bundles[i]);
    free(db->bundles);
    free(db->uti_overrides);
    free(db->url_overrides);

    db->bundles = bundles;
    db->bundle_count = bcount;
    db->bundle_cap = bcount;
    db->uti_overrides = uovs;
    db->uti_override_count = uov_count;
    db->uti_override_cap = uov_count;
    db->url_overrides = urlovs;
    db->url_override_count = urlov_count;
    db->url_override_cap = urlov_count;
    db->generation = gen;
    pthread_rwlock_unlock(&db->lock);

    free(raw);
    return 0;

fail:
    for (uint32_t i = 0; i < bcount; i++) bundle_rec_free(&bundles[i]);
    free(bundles);
    free(raw);
    return -1;
}
