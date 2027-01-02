/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 EdenOS Project
 *
 * macOS CFPreferences domain store: 9-tier search precedence, atomic
 * bplist00 persistence, and lock-free shared-memory generation table.
 */

#include "store.h"

#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

struct cfprefs_cached_domain {
    char path[1024];
    uint32_t shmem_slot;
    bp_node_t *dict;
    struct timespec mtime;
    bool loaded;
};

/* ---------------- Domain & Path Resolution ---------------- */

int cfprefs_normalize_domain(const char *raw_domain, char *out, size_t out_sz) {
    if (!raw_domain || !out || out_sz < 2)
        return -EINVAL;
    if (raw_domain[0] == '\0')
        return -EINVAL;

    const char *d = raw_domain;
    if (strcmp(d, CFPREFS_ANY_APP) == 0 || strcmp(d, CFPREFS_NS_GLOBAL) == 0) {
        d = CFPREFS_GLOBAL_DOMAIN;
    }

    /* Reject path traversal or directory separators in domain identifiers */
    size_t len = strlen(d);
    if (len >= out_sz)
        return -ENAMETOOLONG;
    if (strstr(d, "..") != NULL || strchr(d, '/') != NULL || strchr(d, '\\') != NULL) {
        return -EINVAL;
    }

    /* Strip trailing ".plist" if a caller passed it explicitly */
    if (len > 6 && strcmp(d + len - 6, ".plist") == 0) {
        len -= 6;
    }
    if (len == 0)
        return -EINVAL;

    memcpy(out, d, len);
    out[len] = '\0';
    return 0;
}

int cfprefs_resolve_path(const cfprefs_env_t *env, const char *domain,
                         cfprefs_user_scope_t user_scope, cfprefs_host_scope_t host_scope,
                         bool managed, char *out_path, size_t out_sz) {
    if (!env || !domain || !out_path || out_sz == 0)
        return -EINVAL;

    char norm[256];
    int rc = cfprefs_normalize_domain(domain, norm, sizeof(norm));
    if (rc != 0)
        return rc;

    const char *root = env->root_prefix ? env->root_prefix : "";
    const char *home = env->home_dir ? env->home_dir : "";
    const char *user = env->username ? env->username : "";
    const char *uuid = env->host_uuid ? env->host_uuid : "";

    int n = 0;
    if (managed) {
        if (user_scope == CFPREFS_USER_CURRENT && user[0] != '\0') {
            n = snprintf(out_path, out_sz, "%s/Library/Managed Preferences/%s/%s.plist", root, user,
                         norm);
        } else {
            n = snprintf(out_path, out_sz, "%s/Library/Managed Preferences/%s.plist", root, norm);
        }
    } else if (user_scope == CFPREFS_USER_CURRENT) {
        if (home[0] == '\0')
            return -EINVAL;
        char base[768];
        if (env->container_id && env->container_id[0] != '\0') {
            if (strstr(env->container_id, "..") || strchr(env->container_id, '/')) {
                return -EINVAL;
            }
            int bn =
                snprintf(base, sizeof(base), "%s%s/Library/Containers/%s/Data/Library/Preferences",
                         root, home, env->container_id);
            if (bn < 0 || (size_t)bn >= sizeof(base))
                return -ENAMETOOLONG;
        } else {
            int bn = snprintf(base, sizeof(base), "%s%s/Library/Preferences", root, home);
            if (bn < 0 || (size_t)bn >= sizeof(base))
                return -ENAMETOOLONG;
        }
        if (host_scope == CFPREFS_HOST_CURRENT) {
            if (uuid[0] == '\0')
                return -EINVAL;
            n = snprintf(out_path, out_sz, "%s/ByHost/%s.%s.plist", base, norm, uuid);
        } else {
            n = snprintf(out_path, out_sz, "%s/%s.plist", base, norm);
        }
    } else {
        if (host_scope == CFPREFS_HOST_CURRENT) {
            if (uuid[0] == '\0')
                return -EINVAL;
            n = snprintf(out_path, out_sz, "%s/Library/Preferences/ByHost/%s.%s.plist", root, norm,
                         uuid);
        } else {
            n = snprintf(out_path, out_sz, "%s/Library/Preferences/%s.plist", root, norm);
        }
    }

    if (n < 0 || (size_t)n >= out_sz)
        return -ENAMETOOLONG;
    return 0;
}

/* ---------------- Lock-Free Shared Memory Table ---------------- */

static bool path_is_within(const char *path, const char *root) {
    if (!root || root[0] == '\0' || !path)
        return false;
    size_t rlen = strlen(root);
    while (rlen > 1 && root[rlen - 1] == '/')
        rlen--;
    if (strncmp(path, root, rlen) != 0)
        return false;
    return path[rlen] == '\0' || path[rlen] == '/';
}

static int mkdir_p_owned(const char *path, mode_t mode, const char *owner_root, bool has_owner,
                         uid_t owner_uid, gid_t owner_gid) {
    char tmp[1024];
    size_t len = strlen(path);
    if (len == 0 || len >= sizeof(tmp))
        return -ENAMETOOLONG;
    memcpy(tmp, path, len + 1);
    bool is_root_proc = (geteuid() == 0);
    size_t root_len = owner_root ? strlen(owner_root) : 0;
    while (root_len > 1 && owner_root[root_len - 1] == '/')
        root_len--;

    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            bool owned = has_owner && path_is_within(tmp, owner_root);
            bool is_home = owned && (strlen(tmp) == root_len);
            mode_t m = owned ? (is_home ? 0750 : mode) : 0755;
            if (mkdir(tmp, m) == 0) {
                (void)chmod(tmp, m);
                if (owned && is_root_proc) {
                    if (chown(tmp, owner_uid, owner_gid) != 0) {
                        return -errno;
                    }
                }
            } else if (errno != EEXIST) {
                return -errno;
            }
            *p = '/';
        }
    }
    bool owned = has_owner && path_is_within(tmp, owner_root);
    bool is_home = owned && (strlen(tmp) == root_len);
    mode_t m = owned ? (is_home ? 0750 : mode) : 0755;
    if (mkdir(tmp, m) == 0) {
        (void)chmod(tmp, m);
        if (owned && is_root_proc) {
            if (chown(tmp, owner_uid, owner_gid) != 0) {
                return -errno;
            }
        }
    } else if (errno != EEXIST) {
        return -errno;
    }
    return 0;
}

static int mkdir_p(const char *path, mode_t mode) {
    return mkdir_p_owned(path, mode, NULL, false, 0, 0);
}

int cfprefs_shmem_init(cfprefs_shmem_t *sh, const char *backing_path) {
    if (!sh)
        return -EINVAL;
    memset(sh, 0, sizeof(*sh));
    sh->fd = -1;
    sh->next_slot = 1; /* Slot 0 is daemon-wide epoch */

    void *mem = MAP_FAILED;
    if (backing_path && backing_path[0] != '\0') {
        char dirbuf[512];
        snprintf(dirbuf, sizeof(dirbuf), "%s", backing_path);
        char *d = dirname(dirbuf);
        (void)mkdir_p(d, 0755);

        int fd = open(backing_path, O_RDWR | O_CREAT, 0644);
        if (fd < 0)
            return -errno;
        if (ftruncate(fd, (off_t)CFPREFS_SHMEM_BYTES) != 0) {
            int e = errno;
            close(fd);
            return -e;
        }
        mem = mmap(NULL, CFPREFS_SHMEM_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (mem == MAP_FAILED) {
            int e = errno;
            close(fd);
            return -e;
        }
        sh->fd = fd;
        snprintf(sh->path, sizeof(sh->path), "%s", backing_path);
    } else {
        mem =
            mmap(NULL, CFPREFS_SHMEM_BYTES, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (mem == MAP_FAILED)
            return -errno;
    }

    sh->slots = (_Atomic uint32_t *)mem;
    atomic_fetch_add_explicit(&sh->slots[0], 1u, memory_order_release);
    return 0;
}

void cfprefs_shmem_destroy(cfprefs_shmem_t *sh) {
    if (!sh)
        return;
    if (sh->slots) {
        munmap((void *)sh->slots, CFPREFS_SHMEM_BYTES);
        sh->slots = NULL;
    }
    if (sh->fd >= 0) {
        close(sh->fd);
        sh->fd = -1;
    }
}

uint32_t cfprefs_shmem_read(const cfprefs_shmem_t *sh, uint32_t slot) {
    if (!sh || !sh->slots || slot >= CFPREFS_SHMEM_SLOTS)
        return 0;
    return atomic_load_explicit(&sh->slots[slot], memory_order_acquire);
}

uint32_t cfprefs_shmem_bump(cfprefs_shmem_t *sh, uint32_t slot) {
    if (!sh || !sh->slots || slot >= CFPREFS_SHMEM_SLOTS)
        return 0;
    atomic_fetch_add_explicit(&sh->slots[0], 1u, memory_order_release);
    return atomic_fetch_add_explicit(&sh->slots[slot], 1u, memory_order_acq_rel) + 1u;
}

/* ---------------- Atomic File I/O ---------------- */

static int read_plist_file(const char *path, bp_node_t **out_dict, struct timespec *out_mt) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        if (errno == ENOENT) {
            *out_dict = bp_new_dict();
            if (out_mt) {
                out_mt->tv_sec = 0;
                out_mt->tv_nsec = 0;
            }
            return *out_dict ? 0 : -ENOMEM;
        }
        return -errno;
    }

    struct stat st;
    if (fstat(fd, &st) != 0) {
        int e = errno;
        close(fd);
        return -e;
    }
    if (out_mt)
        *out_mt = st.st_mtimespec;

    if (st.st_size == 0) {
        close(fd);
        *out_dict = bp_new_dict();
        return *out_dict ? 0 : -ENOMEM;
    }
    if (st.st_size < 0 || st.st_size > (off_t)(64 * 1024 * 1024)) {
        close(fd);
        return -EFBIG;
    }

    size_t sz = (size_t)st.st_size;
    uint8_t *buf = malloc(sz);
    if (!buf) {
        close(fd);
        return -ENOMEM;
    }

    size_t got = 0;
    while (got < sz) {
        ssize_t r = read(fd, buf + got, sz - got);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            int e = errno;
            free(buf);
            close(fd);
            return -e;
        }
        if (r == 0)
            break;
        got += (size_t)r;
    }
    close(fd);

    bp_node_t *root = NULL;
    int rc = bp_decode(buf, got, &root);
    free(buf);
    if (rc != 0)
        return rc;
    if (root->type != BP_DICT) {
        bp_free(root);
        return -EINVAL;
    }
    *out_dict = root;
    return 0;
}

static int write_plist_atomic(const char *path, const bp_node_t *dict, mode_t file_mode,
                              mode_t dir_mode, const char *owner_root, bool has_owner,
                              uid_t owner_uid, gid_t owner_gid, struct timespec *out_mt) {
    uint8_t *encoded = NULL;
    size_t enc_len = 0;
    int rc = bp_encode(dict, &encoded, &enc_len);
    if (rc != 0)
        return rc;

    char dir_copy[1024];
    snprintf(dir_copy, sizeof(dir_copy), "%s", path);
    char *dir = dirname(dir_copy);
    rc = mkdir_p_owned(dir, dir_mode, owner_root, has_owner, owner_uid, owner_gid);
    if (rc != 0) {
        free(encoded);
        return rc;
    }

    char tmpl[1024];
    int tn = snprintf(tmpl, sizeof(tmpl), "%s/.cfprefsd.XXXXXX", dir);
    if (tn < 0 || (size_t)tn >= sizeof(tmpl)) {
        free(encoded);
        return -ENAMETOOLONG;
    }

    int fd = mkstemp(tmpl);
    if (fd < 0) {
        int e = errno;
        free(encoded);
        return -e;
    }

    size_t off = 0;
    while (off < enc_len) {
        ssize_t w = write(fd, encoded + off, enc_len - off);
        if (w < 0) {
            if (errno == EINTR)
                continue;
            rc = -errno;
            close(fd);
            unlink(tmpl);
            free(encoded);
            return rc;
        }
        off += (size_t)w;
    }
    free(encoded);

    if (fchmod(fd, file_mode) != 0) {
        rc = -errno;
        close(fd);
        unlink(tmpl);
        return rc;
    }
    if (has_owner && geteuid() == 0 && fchown(fd, owner_uid, owner_gid) != 0) {
        rc = -errno;
        close(fd);
        unlink(tmpl);
        return rc;
    }
    if (fsync(fd) != 0) {
        rc = -errno;
        close(fd);
        unlink(tmpl);
        return rc;
    }
    struct stat st;
    if (fstat(fd, &st) == 0 && out_mt)
        *out_mt = st.st_mtimespec;
    if (close(fd) != 0) {
        rc = -errno;
        unlink(tmpl);
        return rc;
    }

    if (rename(tmpl, path) != 0) {
        rc = -errno;
        unlink(tmpl);
        return rc;
    }

    int dfd = open(dir, O_RDONLY | O_DIRECTORY);
    if (dfd >= 0) {
        (void)fsync(dfd);
        close(dfd);
    }
    return 0;
}

/* ---------------- Store Implementation ---------------- */

static uint32_t hash_slot(const char *path) {
    uint32_t h = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)path; *p; p++) {
        h ^= *p;
        h *= 16777619u;
    }
    return 1u + (h % (CFPREFS_SHMEM_SLOTS - 1u));
}

static cfprefs_cached_domain_t *find_or_create_domain_locked(cfprefs_store_t *s, const char *path) {
    for (size_t i = 0; i < s->domain_count; i++) {
        if (strcmp(s->domains[i].path, path) == 0) {
            return &s->domains[i];
        }
    }
    if (s->domain_count == s->domain_cap) {
        size_t ncap = s->domain_cap ? s->domain_cap * 2 : 16;
        cfprefs_cached_domain_t *nd = realloc(s->domains, ncap * sizeof(*nd));
        if (!nd)
            return NULL;
        s->domains = nd;
        s->domain_cap = ncap;
    }
    cfprefs_cached_domain_t *d = &s->domains[s->domain_count++];
    memset(d, 0, sizeof(*d));
    snprintf(d->path, sizeof(d->path), "%s", path);
    if (s->shmem.next_slot < CFPREFS_SHMEM_SLOTS) {
        d->shmem_slot = s->shmem.next_slot++;
    } else {
        d->shmem_slot = hash_slot(path);
    }
    return d;
}

static int ensure_loaded_locked(cfprefs_cached_domain_t *d) {
    struct stat st;
    if (d->loaded) {
        if (stat(d->path, &st) == 0) {
            if (st.st_mtimespec.tv_sec == d->mtime.tv_sec &&
                st.st_mtimespec.tv_nsec == d->mtime.tv_nsec) {
                return 0;
            }
        } else if (errno == ENOENT && d->mtime.tv_sec == 0 && d->mtime.tv_nsec == 0) {
            return 0;
        }
    }
    bp_node_t *fresh = NULL;
    struct timespec mt = {0, 0};
    int rc = read_plist_file(d->path, &fresh, &mt);
    if (rc != 0)
        return rc;
    bp_free(d->dict);
    d->dict = fresh;
    d->mtime = mt;
    d->loaded = true;
    return 0;
}

int cfprefs_store_init(cfprefs_store_t *store, const cfprefs_env_t *env, const char *shmem_path) {
    if (!store || !env)
        return -EINVAL;
    memset(store, 0, sizeof(*store));
    store->env = *env;
    if (pthread_rwlock_init(&store->lock, NULL) != 0)
        return -errno;
    int rc = cfprefs_shmem_init(&store->shmem, shmem_path);
    if (rc != 0) {
        pthread_rwlock_destroy(&store->lock);
        return rc;
    }
    return 0;
}

void cfprefs_store_destroy(cfprefs_store_t *store) {
    if (!store)
        return;
    pthread_rwlock_wrlock(&store->lock);
    for (size_t i = 0; i < store->domain_count; i++) {
        bp_free(store->domains[i].dict);
    }
    free(store->domains);
    store->domains = NULL;
    store->domain_count = 0;
    store->domain_cap = 0;
    pthread_rwlock_unlock(&store->lock);
    pthread_rwlock_destroy(&store->lock);
    cfprefs_shmem_destroy(&store->shmem);
}

int cfprefs_store_get_domain(cfprefs_store_t *store, const char *domain,
                             cfprefs_user_scope_t user_scope, cfprefs_host_scope_t host_scope,
                             bp_node_t **out_dict, uint32_t *out_slot, uint32_t *out_gen) {
    if (!store || !domain || !out_dict)
        return -EINVAL;
    char path[1024];
    int rc = cfprefs_resolve_path(&store->env, domain, user_scope, host_scope, false, path,
                                  sizeof(path));
    if (rc != 0)
        return rc;

    pthread_rwlock_wrlock(&store->lock);
    cfprefs_cached_domain_t *d = find_or_create_domain_locked(store, path);
    if (!d) {
        pthread_rwlock_unlock(&store->lock);
        return -ENOMEM;
    }
    rc = ensure_loaded_locked(d);
    if (rc == 0) {
        *out_dict = bp_clone(d->dict);
        if (!*out_dict)
            rc = -ENOMEM;
        if (out_slot)
            *out_slot = d->shmem_slot;
        if (out_gen)
            *out_gen = cfprefs_shmem_read(&store->shmem, d->shmem_slot);
    }
    pthread_rwlock_unlock(&store->lock);
    return rc;
}

int cfprefs_store_apply_delta(cfprefs_store_t *store, const char *domain,
                              cfprefs_user_scope_t user_scope, cfprefs_host_scope_t host_scope,
                              const bp_node_t *updates_dict, const char *const *delete_keys,
                              size_t delete_count, uint32_t *out_slot, uint32_t *out_gen) {
    if (!store || !domain)
        return -EINVAL;
    if (updates_dict && updates_dict->type != BP_DICT)
        return -EINVAL;

    char path[1024];
    int rc = cfprefs_resolve_path(&store->env, domain, user_scope, host_scope, false, path,
                                  sizeof(path));
    if (rc != 0)
        return rc;

    pthread_rwlock_wrlock(&store->lock);
    cfprefs_cached_domain_t *d = find_or_create_domain_locked(store, path);
    if (!d) {
        pthread_rwlock_unlock(&store->lock);
        return -ENOMEM;
    }
    rc = ensure_loaded_locked(d);
    if (rc != 0) {
        pthread_rwlock_unlock(&store->lock);
        return rc;
    }

    bp_node_t *next = bp_clone(d->dict);
    if (!next) {
        pthread_rwlock_unlock(&store->lock);
        return -ENOMEM;
    }

    for (size_t i = 0; i < delete_count; i++) {
        if (delete_keys && delete_keys[i]) {
            (void)bp_dict_remove(next, delete_keys[i]);
        }
    }
    if (updates_dict) {
        for (size_t i = 0; i < updates_dict->u.dict.count; i++) {
            const bp_node_t *k = updates_dict->u.dict.entries[i].key;
            const bp_node_t *v = updates_dict->u.dict.entries[i].val;
            if (!k || k->type != BP_STRING)
                continue;
            if (!v || v->type == BP_NULL) {
                (void)bp_dict_remove(next, k->u.str.utf8);
            } else {
                bp_node_t *vc = bp_clone(v);
                if (!vc || bp_dict_set(next, k->u.str.utf8, vc) != 0) {
                    bp_free(vc);
                    bp_free(next);
                    pthread_rwlock_unlock(&store->lock);
                    return -ENOMEM;
                }
            }
        }
    }

    bool is_user = (user_scope == CFPREFS_USER_CURRENT);
    mode_t fmode = is_user ? 0600 : 0644;
    mode_t dmode = is_user ? 0700 : 0755;
    char owner_root[1024];
    owner_root[0] = '\0';
    if (is_user && store->env.home_dir && store->env.home_dir[0] != '\0') {
        const char *root = store->env.root_prefix ? store->env.root_prefix : "";
        snprintf(owner_root, sizeof(owner_root), "%s%s", root, store->env.home_dir);
    }
    bool apply_owner = is_user && store->env.has_owner && owner_root[0] != '\0';
    struct timespec new_mt = {0, 0};
    rc = write_plist_atomic(path, next, fmode, dmode, apply_owner ? owner_root : NULL, apply_owner,
                            store->env.owner_uid, store->env.owner_gid, &new_mt);
    if (rc != 0) {
        bp_free(next);
        pthread_rwlock_unlock(&store->lock);
        return rc;
    }

    bp_free(d->dict);
    d->dict = next;
    d->mtime = new_mt;
    d->loaded = true;

    uint32_t gen = cfprefs_shmem_bump(&store->shmem, d->shmem_slot);
    if (out_slot)
        *out_slot = d->shmem_slot;
    if (out_gen)
        *out_gen = gen;

    pthread_rwlock_unlock(&store->lock);
    return 0;
}

int cfprefs_store_copy_app_value(cfprefs_store_t *store, const char *app_domain, const char *key,
                                 bp_node_t **out_val, int *out_tier) {
    if (!store || !app_domain || !key || !out_val)
        return -EINVAL;
    *out_val = NULL;
    if (out_tier)
        *out_tier = -1;

    struct {
        const char *dom;
        cfprefs_user_scope_t u;
        cfprefs_host_scope_t h;
        bool managed;
    } tiers[9] = {
        {app_domain, CFPREFS_USER_CURRENT, CFPREFS_HOST_ANY, true},
        {app_domain, CFPREFS_USER_ANY, CFPREFS_HOST_ANY, true},
        {app_domain, CFPREFS_USER_CURRENT, CFPREFS_HOST_CURRENT, false},
        {app_domain, CFPREFS_USER_CURRENT, CFPREFS_HOST_ANY, false},
        {CFPREFS_GLOBAL_DOMAIN, CFPREFS_USER_CURRENT, CFPREFS_HOST_CURRENT, false},
        {CFPREFS_GLOBAL_DOMAIN, CFPREFS_USER_CURRENT, CFPREFS_HOST_ANY, false},
        {app_domain, CFPREFS_USER_ANY, CFPREFS_HOST_CURRENT, false},
        {app_domain, CFPREFS_USER_ANY, CFPREFS_HOST_ANY, false},
        {CFPREFS_GLOBAL_DOMAIN, CFPREFS_USER_ANY, CFPREFS_HOST_ANY, false},
    };

    pthread_rwlock_wrlock(&store->lock);
    for (int t = 0; t < 9; t++) {
        char path[1024];
        int rc = cfprefs_resolve_path(&store->env, tiers[t].dom, tiers[t].u, tiers[t].h,
                                      tiers[t].managed, path, sizeof(path));
        if (rc != 0)
            continue;

        cfprefs_cached_domain_t *d = find_or_create_domain_locked(store, path);
        if (!d)
            continue;
        if (ensure_loaded_locked(d) != 0 || !d->dict)
            continue;

        const bp_node_t *v = bp_dict_get(d->dict, key);
        if (v) {
            *out_val = bp_clone(v);
            if (out_tier)
                *out_tier = t + 1;
            pthread_rwlock_unlock(&store->lock);
            return *out_val ? 0 : -ENOMEM;
        }
    }
    pthread_rwlock_unlock(&store->lock);
    return -ENOENT;
}

int cfprefs_store_sync(cfprefs_store_t *store, const char *domain, cfprefs_user_scope_t user_scope,
                       cfprefs_host_scope_t host_scope, uint32_t *out_gen) {
    if (!store || !domain)
        return -EINVAL;
    char path[1024];
    int rc = cfprefs_resolve_path(&store->env, domain, user_scope, host_scope, false, path,
                                  sizeof(path));
    if (rc != 0)
        return rc;

    pthread_rwlock_wrlock(&store->lock);
    cfprefs_cached_domain_t *d = find_or_create_domain_locked(store, path);
    if (!d) {
        pthread_rwlock_unlock(&store->lock);
        return -ENOMEM;
    }
    /* ensure_loaded_locked already checks stat()/mtime when d->loaded is true;
     * avoid forcing full disk read + plist decode when mtime is unchanged. */
    rc = ensure_loaded_locked(d);
    if (rc == 0 && out_gen) {
        *out_gen = cfprefs_shmem_read(&store->shmem, d->shmem_slot);
    }
    pthread_rwlock_unlock(&store->lock);
    return rc;
}
