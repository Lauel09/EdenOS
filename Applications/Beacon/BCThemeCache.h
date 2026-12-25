/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
#ifndef BC_THEME_CACHE_H
#define BC_THEME_CACHE_H

#include <stdbool.h>
#include <stdint.h>
#include <sys/stat.h>

typedef struct bc_theme_cache {
    bool valid;
    bool cached_dark;
    bool have_stat;
    time_t mtime_sec;
    long mtime_nsec;
    off_t size;
    ino_t ino;
    uint64_t stat_hits;
    uint64_t parse_count;
} bc_theme_cache_t;

static inline void bc_theme_cache_init(bc_theme_cache_t *c) {
    if (!c)
        return;
    c->valid = false;
    c->cached_dark = false;
    c->have_stat = false;
    c->mtime_sec = 0;
    c->mtime_nsec = 0;
    c->size = -1;
    c->ino = 0;
    c->stat_hits = 0;
    c->parse_count = 0;
}

static inline void bc_theme_cache_invalidate(bc_theme_cache_t *c) {
    if (!c)
        return;
    c->valid = false;
    c->have_stat = false;
}

typedef bool (*bc_theme_parse_fn)(const char *plist_path, void *ctx);

/* Resolve dark-mode boolean for plist_path using stat() metadata caching.
 * Repeated calls with unchanged (mtime_sec, mtime_nsec, size, ino) return the
 * cached result with zero parses; any file change triggers a fresh parse. */
static inline bool bc_theme_cache_resolve(bc_theme_cache_t *c, const char *plist_path,
                                          bc_theme_parse_fn parse_fn, void *ctx) {
    struct stat st;
    bool have_stat = (plist_path != NULL && plist_path[0] != '\0' && stat(plist_path, &st) == 0);
    long nsec = 0;
    if (have_stat) {
#if defined(__APPLE__)
        nsec = st.st_mtimespec.tv_nsec;
#elif defined(_POSIX_C_SOURCE) && _POSIX_C_SOURCE >= 200809L
        nsec = st.st_mtim.tv_nsec;
#endif
    }
    if (c && c->valid && c->have_stat && have_stat && st.st_mtime == c->mtime_sec &&
        nsec == c->mtime_nsec && st.st_size == c->size && st.st_ino == c->ino) {
        c->stat_hits++;
        return c->cached_dark;
    }

    bool dark = parse_fn ? parse_fn(plist_path, ctx) : false;
    if (c) {
        c->parse_count++;
        c->cached_dark = dark;
        c->have_stat = have_stat;
        if (have_stat) {
            c->mtime_sec = st.st_mtime;
            c->mtime_nsec = nsec;
            c->size = st.st_size;
            c->ino = st.st_ino;
            c->valid = true;
        } else {
            c->mtime_sec = 0;
            c->mtime_nsec = 0;
            c->size = -1;
            c->ino = 0;
            c->valid = false;
        }
    }
    return dark;
}

#endif /* BC_THEME_CACHE_H */
