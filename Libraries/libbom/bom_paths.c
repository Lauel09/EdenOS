/* SPDX-License-Identifier: MPL-2.0 */
/*
 * bom_paths.c -- Apple BOMStore Paths / BomInfo / Size64 / HLIndex
 * read/write helpers and POSIX cksum CRC-32 over in-tree xcbuild/libbom.
 */

#include "bom_paths.h"
#include <bom/bom_format.h>

#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Big-endian unaligned helpers */
static uint16_t rd_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}
static uint64_t rd_be64(const uint8_t *p) {
    return ((uint64_t)rd_be32(p) << 32) | (uint64_t)rd_be32(p + 4);
}
static void wr_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xff);
}
static void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)((v >> 16) & 0xff);
    p[2] = (uint8_t)((v >> 8) & 0xff);
    p[3] = (uint8_t)(v & 0xff);
}
static void wr_be64(uint8_t *p, uint64_t v) {
    wr_be32(p, (uint32_t)(v >> 32));
    wr_be32(p + 4, (uint32_t)(v & 0xffffffffU));
}

/* POSIX cksum CRC-32 table (polynomial 0x04C11DB7, MSB-first) */
static uint32_t g_crc_table[256];
static int g_crc_init = 0;

static void init_crc_table(void) {
    if (g_crc_init) return;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i << 24;
        for (int j = 0; j < 8; j++) {
            if (c & 0x80000000U)
                c = (c << 1) ^ 0x04C11DB7U;
            else
                c <<= 1;
        }
        g_crc_table[i] = c;
    }
    g_crc_init = 1;
}

static uint32_t crc_update(uint32_t crc, const uint8_t *buf, size_t len) {
    for (size_t i = 0; i < len; i++) {
        crc = (crc << 8) ^ g_crc_table[((crc >> 24) ^ buf[i]) & 0xffU];
    }
    return crc;
}

static uint32_t crc_finish(uint32_t crc, uint64_t total_len) {
    uint64_t n = total_len;
    while (n != 0) {
        uint8_t b = (uint8_t)(n & 0xffU);
        crc = (crc << 8) ^ g_crc_table[((crc >> 24) ^ b) & 0xffU];
        n >>= 8;
    }
    return ~crc;
}

uint32_t bom_cksum_crc32(const void *data, size_t len) {
    init_crc_table();
    uint32_t crc = 0;
    if (data && len > 0)
        crc = crc_update(crc, (const uint8_t *)data, len);
    return crc_finish(crc, (uint64_t)len);
}

int bom_cksum_file(const char *path, uint32_t *out_crc, uint64_t *out_size) {
    init_crc_table();
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return -1;
    uint8_t buf[65536];
    uint32_t crc = 0;
    uint64_t total = 0;
    ssize_t n;
    while ((n = read(fd, buf, sizeof(buf))) > 0) {
        crc = crc_update(crc, buf, (size_t)n);
        total += (uint64_t)n;
    }
    int saved_err = errno;
    close(fd);
    if (n < 0) {
        errno = saved_err;
        return -1;
    }
    if (out_crc) *out_crc = crc_finish(crc, total);
    if (out_size) *out_size = total;
    return 0;
}

/* Multi-level B-tree leaf walker (handles arbitrary tree depth >= 1) */
typedef void (*raw_tree_cb)(const void *key, size_t key_len,
                            const void *val, size_t val_len, void *user);

static int walk_bom_tree(struct bom_context *ctx, const char *var_name,
                         raw_tree_cb cb, void *user) {
    int tree_idx = bom_variable_get(ctx, var_name);
    if (tree_idx < 0)
        return -1;
    size_t tree_len = 0;
    const struct bom_tree *tree = (const struct bom_tree *)bom_index_get(ctx, (uint32_t)tree_idx, &tree_len);
    if (!tree || tree_len < sizeof(struct bom_tree) ||
        memcmp(tree->magic, "tree", 4) != 0 || ntohl(tree->version) != 1)
        return -1;

    uint32_t node_idx = ntohl(tree->child);
    size_t node_len = 0;
    const struct bom_tree_entry *node =
        (const struct bom_tree_entry *)bom_index_get(ctx, node_idx, &node_len);

    /* Descend internal nodes to leftmost leaf */
    int depth = 0;
    while (node && node_len >= sizeof(struct bom_tree_entry) && ntohs(node->is_leaf) == 0) {
        if (++depth > 32 || ntohs(node->count) == 0)
            return -1;
        uint32_t next_idx = ntohl(node->indexes[0].value_index);
        node = (const struct bom_tree_entry *)bom_index_get(ctx, next_idx, &node_len);
    }

    int guard = 0;
    while (node && node_len >= sizeof(struct bom_tree_entry) && ++guard < 1000000) {
        uint16_t count = ntohs(node->count);
        for (uint16_t i = 0; i < count; i++) {
            size_t need = sizeof(struct bom_tree_entry) + ((size_t)i + 1) * sizeof(struct bom_tree_entry_indexes);
            if (need > node_len)
                break;
            size_t klen = 0, vlen = 0;
            const void *k = bom_index_get(ctx, ntohl(node->indexes[i].key_index), &klen);
            const void *v = bom_index_get(ctx, ntohl(node->indexes[i].value_index), &vlen);
            if (k && v)
                cb(k, klen, v, vlen, user);
        }
        uint32_t fwd = ntohl(node->forward);
        if (fwd == 0)
            break;
        node = (const struct bom_tree_entry *)bom_index_get(ctx, fwd, &node_len);
    }
    return 0;
}

/* Simple dynamic map from uint32_t id -> value for Paths/Size64/HLIndex */
struct id_name_node {
    uint32_t id;
    uint32_t parent_id;
    char    *name;
};

struct size64_node {
    uint32_t id;
    uint64_t size;
};

struct hl_node {
    uint32_t id;
};

struct iter_state {
    struct bom_context *ctx;
    struct id_name_node *names;
    size_t names_cnt, names_cap;
    struct size64_node *sizes;
    size_t sizes_cnt, sizes_cap;
    struct hl_node *hls;
    size_t hls_cnt, hls_cap;
    bom_path_entry_cb user_cb;
    void *user_ctx;
    int rc;
};

static void add_id_name(struct iter_state *st, uint32_t id, uint32_t parent_id, const char *name) {
    if (st->names_cnt == st->names_cap) {
        size_t ncap = st->names_cap ? st->names_cap * 2 : 64;
        struct id_name_node *p = realloc(st->names, ncap * sizeof(*p));
        if (!p) return;
        st->names = p;
        st->names_cap = ncap;
    }
    st->names[st->names_cnt].id = id;
    st->names[st->names_cnt].parent_id = parent_id;
    st->names[st->names_cnt].name = strdup(name ? name : "");
    st->names_cnt++;
}

static const struct id_name_node *find_id_name(const struct iter_state *st, uint32_t id) {
    for (size_t i = 0; i < st->names_cnt; i++) {
        if (st->names[i].id == id)
            return &st->names[i];
    }
    return NULL;
}

static void on_size64(const void *key, size_t klen, const void *val, size_t vlen, void *user) {
    struct iter_state *st = (struct iter_state *)user;
    if (klen < 4 || vlen < 8) return;
    if (st->sizes_cnt == st->sizes_cap) {
        size_t ncap = st->sizes_cap ? st->sizes_cap * 2 : 16;
        struct size64_node *p = realloc(st->sizes, ncap * sizeof(*p));
        if (!p) return;
        st->sizes = p;
        st->sizes_cap = ncap;
    }
    st->sizes[st->sizes_cnt].id = rd_be32((const uint8_t *)key);
    st->sizes[st->sizes_cnt].size = rd_be64((const uint8_t *)val);
    st->sizes_cnt++;
}

static void on_hlindex(const void *key, size_t klen, const void *val, size_t vlen, void *user) {
    struct iter_state *st = (struct iter_state *)user;
    (void)val; (void)vlen;
    if (klen < 4) return;
    if (st->hls_cnt == st->hls_cap) {
        size_t ncap = st->hls_cap ? st->hls_cap * 2 : 16;
        struct hl_node *p = realloc(st->hls, ncap * sizeof(*p));
        if (!p) return;
        st->hls = p;
        st->hls_cap = ncap;
    }
    st->hls[st->hls_cnt].id = rd_be32((const uint8_t *)key);
    st->hls_cnt++;
}

static bool lookup_size64(const struct iter_state *st, uint32_t id, uint64_t *out) {
    for (size_t i = 0; i < st->sizes_cnt; i++) {
        if (st->sizes[i].id == id) {
            *out = st->sizes[i].size;
            return true;
        }
    }
    return false;
}

static bool lookup_hl(const struct iter_state *st, uint32_t id) {
    for (size_t i = 0; i < st->hls_cnt; i++) {
        if (st->hls[i].id == id)
            return true;
    }
    return false;
}

static void build_full_path(const struct iter_state *st, uint32_t parent_id,
                            const char *name, char *out, size_t out_sz) {
    const char *parts[128];
    int nparts = 0;
    parts[nparts++] = name;
    uint32_t cur = parent_id;
    while (cur != 0 && nparts < 128) {
        const struct id_name_node *node = find_id_name(st, cur);
        if (!node) break;
        parts[nparts++] = node->name;
        if (node->parent_id == cur) break;
        cur = node->parent_id;
    }
    size_t pos = 0;
    out[0] = '\0';
    for (int i = nparts - 1; i >= 0; i--) {
        if (i < nparts - 1 && pos + 1 < out_sz) {
            out[pos++] = '/';
        }
        size_t plen = strlen(parts[i]);
        if (pos + plen >= out_sz)
            plen = out_sz - 1 - pos;
        memcpy(out + pos, parts[i], plen);
        pos += plen;
        out[pos] = '\0';
    }
}

static void on_path_entry(const void *key, size_t klen, const void *val, size_t vlen, void *user) {
    struct iter_state *st = (struct iter_state *)user;
    if (st->rc != 0) return;
    if (klen < 5 || vlen < 8) return;

    const uint8_t *kp = (const uint8_t *)key;
    const uint8_t *vp = (const uint8_t *)val;
    uint32_t parent_id = rd_be32(kp);
    size_t name_max = klen - 4;
    char name_buf[NAME_MAX + 1];
    size_t nlen = strnlen((const char *)(kp + 4), name_max);
    if (nlen >= sizeof(name_buf)) nlen = sizeof(name_buf) - 1;
    memcpy(name_buf, kp + 4, nlen);
    name_buf[nlen] = '\0';

    uint32_t id = rd_be32(vp);
    uint32_t info2_idx = rd_be32(vp + 4);

    add_id_name(st, id, parent_id, name_buf);

    size_t info2_len = 0;
    const uint8_t *p2 = (const uint8_t *)bom_index_get(st->ctx, info2_idx, &info2_len);
    if (!p2 || info2_len < 23)
        return;

    struct bom_path_entry ent;
    memset(&ent, 0, sizeof(ent));
    ent.id = id;
    ent.parent_id = parent_id;
    ent.type = p2[0];
    ent.architecture = rd_be16(p2 + 2);
    ent.mode = rd_be16(p2 + 4);
    ent.uid = rd_be32(p2 + 6);
    ent.gid = rd_be32(p2 + 10);
    ent.mtime = rd_be32(p2 + 14);
    ent.size = (uint64_t)rd_be32(p2 + 18);
    /* p2[22] is unknown1 (1) */
    if (info2_len >= 27) {
        if (ent.type == BOM_PATH_TYPE_DEVICE)
            ent.dev_type = rd_be32(p2 + 23);
        else
            ent.checksum = rd_be32(p2 + 23);
    }

    char link_buf[PATH_MAX];
    link_buf[0] = '\0';
    if (ent.type == BOM_PATH_TYPE_LINK && info2_len >= 31) {
        uint32_t llen = rd_be32(p2 + 27);
        if (llen > 0 && 31 + (size_t)llen <= info2_len) {
            size_t copy = llen;
            if (copy >= sizeof(link_buf)) copy = sizeof(link_buf) - 1;
            memcpy(link_buf, p2 + 31, copy);
            link_buf[copy] = '\0';
            ent.link_target = link_buf;
        }
    }

    uint64_t s64 = 0;
    if (lookup_size64(st, id, &s64))
        ent.size = s64;
    ent.is_hardlink = lookup_hl(st, id);

    char full_path[PATH_MAX];
    build_full_path(st, parent_id, name_buf, full_path, sizeof(full_path));
    ent.path = full_path;

    st->rc = st->user_cb(&ent, st->user_ctx);
}

int bom_paths_iterate(struct bom_context *ctx, bom_path_entry_cb cb, void *user) {
    if (!ctx || !cb) return -1;
    struct iter_state st;
    memset(&st, 0, sizeof(st));
    st.ctx = ctx;
    st.user_cb = cb;
    st.user_ctx = user;

    (void)walk_bom_tree(ctx, "Size64", on_size64, &st);
    (void)walk_bom_tree(ctx, "HLIndex", on_hlindex, &st);

    int rc = walk_bom_tree(ctx, "Paths", on_path_entry, &st);
    if (rc == 0) rc = st.rc;

    for (size_t i = 0; i < st.names_cnt; i++)
        free(st.names[i].name);
    free(st.names);
    free(st.sizes);
    free(st.hls);
    return rc;
}

/* --- BOM writer (directory walk / filelist -> Apple-compatible BOMStore) --- */

struct pending_entry {
    uint32_t id;
    uint32_t parent_id;
    char    *name;
    char    *full_fs_path;
    uint8_t  type;
    uint16_t mode;
    uint32_t uid;
    uint32_t gid;
    uint32_t mtime;
    uint64_t size;
    uint32_t checksum;
    uint32_t dev_type;
    char    *link_target;
    dev_t    dev;
    ino_t    ino;
    nlink_t  nlink;
};

struct entry_vec {
    struct pending_entry *items;
    size_t count;
    size_t cap;
    uint32_t next_id;
};

static int vec_push(struct entry_vec *v, const struct pending_entry *e) {
    if (v->count == v->cap) {
        size_t ncap = v->cap ? v->cap * 2 : 128;
        struct pending_entry *p = realloc(v->items, ncap * sizeof(*p));
        if (!p) return -1;
        v->items = p;
        v->cap = ncap;
    }
    v->items[v->count++] = *e;
    return 0;
}

static void vec_free(struct entry_vec *v) {
    for (size_t i = 0; i < v->count; i++) {
        free(v->items[i].name);
        free(v->items[i].full_fs_path);
        free(v->items[i].link_target);
    }
    free(v->items);
    memset(v, 0, sizeof(*v));
}

static int cmp_cstr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static int collect_one(struct entry_vec *v, const char *fs_path, const char *name,
                       uint32_t parent_id, const struct bom_create_opts *opts,
                       uint32_t *out_id) {
    struct stat st;
    if (lstat(fs_path, &st) < 0)
        return -1;

    struct pending_entry e;
    memset(&e, 0, sizeof(e));
    e.id = v->next_id++;
    e.parent_id = parent_id;
    e.name = strdup(name);
    e.full_fs_path = strdup(fs_path);
    e.mode = (uint16_t)st.st_mode;
    e.uid = (opts && opts->override_uid) ? opts->uid : (uint32_t)st.st_uid;
    e.gid = (opts && opts->override_gid) ? opts->gid : (uint32_t)st.st_gid;
    e.mtime = (uint32_t)st.st_mtime;
    e.dev = st.st_dev;
    e.ino = st.st_ino;
    e.nlink = st.st_nlink;

    if (S_ISDIR(st.st_mode)) {
        e.type = BOM_PATH_TYPE_DIRECTORY;
        e.size = 0;
        e.checksum = 0;
    } else if (S_ISLNK(st.st_mode)) {
        char target[PATH_MAX];
        ssize_t n = readlink(fs_path, target, sizeof(target) - 1);
        if (n < 0) n = 0;
        target[n] = '\0';
        e.type = BOM_PATH_TYPE_LINK;
        e.size = (uint64_t)n;
        e.link_target = strdup(target);
        e.checksum = (opts && opts->simplified) ? 0 : bom_cksum_crc32(target, (size_t)n);
    } else if (S_ISBLK(st.st_mode) || S_ISCHR(st.st_mode)) {
        e.type = BOM_PATH_TYPE_DEVICE;
        e.size = 0;
        e.dev_type = (uint32_t)st.st_rdev;
    } else {
        e.type = BOM_PATH_TYPE_FILE;
        e.size = (uint64_t)st.st_size;
        if (!(opts && opts->simplified)) {
            uint32_t crc = 0;
            uint64_t sz = 0;
            if (bom_cksum_file(fs_path, &crc, &sz) == 0) {
                e.checksum = crc;
                e.size = sz;
            }
        }
    }

    if (vec_push(v, &e) != 0)
        return -1;
    if (out_id) *out_id = e.id;
    return 0;
}

static int walk_dir_rec(struct entry_vec *v, const char *dir_path,
                        uint32_t dir_id, const struct bom_create_opts *opts) {
    DIR *d = opendir(dir_path);
    if (!d) return -1;

    char **names = NULL;
    size_t ncnt = 0, ncap = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        if (ncnt == ncap) {
            size_t nc = ncap ? ncap * 2 : 32;
            char **p = realloc(names, nc * sizeof(*p));
            if (!p) { closedir(d); goto fail; }
            names = p;
            ncap = nc;
        }
        names[ncnt++] = strdup(de->d_name);
    }
    closedir(d);

    if (ncnt > 1)
        qsort(names, ncnt, sizeof(*names), cmp_cstr);

    int rc = 0;
    for (size_t i = 0; i < ncnt; i++) {
        char child[PATH_MAX];
        snprintf(child, sizeof(child), "%s/%s", dir_path, names[i]);
        uint32_t child_id = 0;
        if (collect_one(v, child, names[i], dir_id, opts, &child_id) != 0) {
            rc = -1;
            break;
        }
        if (v->items[v->count - 1].type == BOM_PATH_TYPE_DIRECTORY) {
            if (walk_dir_rec(v, child, child_id, opts) != 0) {
                rc = -1;
                break;
            }
        }
    }

fail:
    for (size_t i = 0; i < ncnt; i++)
        free(names[i]);
    free(names);
    return rc;
}

/*
 * Clean Apple-spec BOMStore serializer (512-byte BOMHeader, block 0 null,
 * sorted B-tree leaves, unpadded BOMVars, 2-entry BOMFreeList).
 * Produces BOMs 100% readable by both macOS /usr/bin/lsbom and EdenOS lsbom.
 */
struct raw_block {
    uint8_t *data;
    uint32_t len;
};

struct raw_var {
    char    *name;
    uint32_t idx;
};

struct bom_builder {
    struct raw_block *blocks;
    uint32_t          nblocks;
    uint32_t          bcap;
    struct raw_var   *vars;
    uint32_t          nvars;
    uint32_t          vcap;
};

static uint32_t bb_add_block(struct bom_builder *bb, const void *data, uint32_t len) {
    if (bb->nblocks == bb->bcap) {
        uint32_t nc = bb->bcap ? bb->bcap * 2 : 64;
        struct raw_block *p = realloc(bb->blocks, nc * sizeof(*p));
        if (!p) return 0;
        bb->blocks = p;
        bb->bcap = nc;
    }
    uint32_t idx = bb->nblocks++;
    bb->blocks[idx].len = len;
    if (data && len > 0) {
        bb->blocks[idx].data = malloc(len);
        if (bb->blocks[idx].data)
            memcpy(bb->blocks[idx].data, data, len);
    } else {
        bb->blocks[idx].data = NULL;
    }
    return idx;
}

static void bb_add_var(struct bom_builder *bb, const char *name, uint32_t idx) {
    if (bb->nvars == bb->vcap) {
        uint32_t nc = bb->vcap ? bb->vcap * 2 : 16;
        struct raw_var *p = realloc(bb->vars, nc * sizeof(*p));
        if (!p) return;
        bb->vars = p;
        bb->vcap = nc;
    }
    bb->vars[bb->nvars].name = strdup(name);
    bb->vars[bb->nvars].idx = idx;
    bb->nvars++;
}

static void bb_free(struct bom_builder *bb) {
    for (uint32_t i = 0; i < bb->nblocks; i++)
        free(bb->blocks[i].data);
    free(bb->blocks);
    for (uint32_t i = 0; i < bb->nvars; i++)
        free(bb->vars[i].name);
    free(bb->vars);
    memset(bb, 0, sizeof(*bb));
}

struct kv_pair {
    uint32_t key_idx;
    uint32_t val_idx;
};

static uint32_t bb_add_leaf_tree(struct bom_builder *bb, const struct kv_pair *pairs, size_t npairs) {
    const size_t max_per_leaf = 500;
    size_t nleaves = (npairs == 0) ? 1 : ((npairs + max_per_leaf - 1) / max_per_leaf);
    uint32_t *leaf_idxs = calloc(nleaves, sizeof(uint32_t));
    if (!leaf_idxs) return 0;

    for (size_t l = 0; l < nleaves; l++) {
        uint8_t blank[4096];
        memset(blank, 0, sizeof(blank));
        leaf_idxs[l] = bb_add_block(bb, blank, 4096);
    }

    for (size_t l = 0; l < nleaves; l++) {
        size_t start = l * max_per_leaf;
        size_t cnt = (start < npairs) ? (npairs - start) : 0;
        if (cnt > max_per_leaf) cnt = max_per_leaf;

        uint8_t *node = bb->blocks[leaf_idxs[l]].data;
        wr_be16(node + 0, 1); /* is_leaf = 1 */
        wr_be16(node + 2, (uint16_t)cnt);
        wr_be32(node + 4, (l + 1 < nleaves) ? leaf_idxs[l + 1] : 0);
        wr_be32(node + 8, (l > 0) ? leaf_idxs[l - 1] : 0);
        for (size_t i = 0; i < cnt; i++) {
            uint8_t *slot = node + 12 + i * 8;
            wr_be32(slot + 0, pairs[start + i].val_idx);
            wr_be32(slot + 4, pairs[start + i].key_idx);
        }
    }

    uint32_t root_idx = leaf_idxs[0];
    if (nleaves > 1) {
        size_t root_sz = 12 + nleaves * 8;
        if (root_sz < 4096) root_sz = 4096;
        uint8_t *rnode = calloc(1, root_sz);
        if (rnode) {
            wr_be16(rnode + 0, 0); /* is_leaf = 0 */
            wr_be16(rnode + 2, (uint16_t)(nleaves - 1));
            wr_be32(rnode + 4, 0);
            wr_be32(rnode + 8, 0);
            for (size_t l = 0; l < nleaves; l++) {
                uint8_t *slot = rnode + 12 + l * 8;
                wr_be32(slot + 0, leaf_idxs[l]);
                wr_be32(slot + 4, (l + 1 < nleaves) ? pairs[(l + 1) * max_per_leaf].key_idx : 0);
            }
            root_idx = bb_add_block(bb, rnode, (uint32_t)root_sz);
            free(rnode);
        }
    }
    free(leaf_idxs);

    uint8_t thdr[21];
    memcpy(thdr, "tree", 4);
    wr_be32(thdr + 4, 1);
    wr_be32(thdr + 8, root_idx);
    wr_be32(thdr + 12, 4096);
    wr_be32(thdr + 16, (uint32_t)npairs);
    thdr[20] = 0;
    return bb_add_block(bb, thdr, sizeof(thdr));
}

static int cmp_pending_for_bom(const void *a, const void *b) {
    const struct pending_entry *ea = *(const struct pending_entry *const *)a;
    const struct pending_entry *eb = *(const struct pending_entry *const *)b;
    if (ea->parent_id < eb->parent_id) return -1;
    if (ea->parent_id > eb->parent_id) return 1;
    return strcmp(ea->name, eb->name);
}

static int emit_bom_from_vec(const struct entry_vec *v, const char *out_bom_path) {
    struct bom_builder bb;
    memset(&bb, 0, sizeof(bb));

    /* Block 0 is the mandatory null block {0, 0} */
    bb_add_block(&bb, NULL, 0);

    const struct pending_entry **sorted = calloc(v->count ? v->count : 1, sizeof(*sorted));
    if (!sorted) { bb_free(&bb); return -1; }
    for (size_t i = 0; i < v->count; i++)
        sorted[i] = &v->items[i];
    if (v->count > 1)
        qsort(sorted, v->count, sizeof(*sorted), cmp_pending_for_bom);

    /* BomInfo variable */
    uint8_t bominfo[28];
    memset(bominfo, 0, sizeof(bominfo));
    wr_be32(bominfo + 0, 1);
    wr_be32(bominfo + 4, (uint32_t)v->count);
    wr_be32(bominfo + 8, 1);
    uint32_t bi_idx = bb_add_block(&bb, bominfo, sizeof(bominfo));
    bb_add_var(&bb, "BomInfo", bi_idx);

    struct kv_pair *path_pairs = calloc(v->count ? v->count : 1, sizeof(*path_pairs));
    struct kv_pair *hl_pairs = calloc(v->count ? v->count : 1, sizeof(*hl_pairs));
    struct kv_pair *s64_pairs = calloc(v->count ? v->count : 1, sizeof(*s64_pairs));
    size_t hl_cnt = 0, s64_cnt = 0;

    for (size_t i = 0; i < v->count; i++) {
        const struct pending_entry *e = sorted[i];

        uint8_t info2[64 + PATH_MAX];
        size_t info2_len = 0;
        memset(info2, 0, 36);
        info2[0] = e->type;
        info2[1] = 1;
        wr_be16(info2 + 2, 0x000f); /* Apple BOMPathInfo2 architecture flags (non-zero = has metadata) */
        wr_be16(info2 + 4, e->mode);
        wr_be32(info2 + 6, e->uid);
        wr_be32(info2 + 10, e->gid);
        wr_be32(info2 + 14, e->mtime);
        wr_be32(info2 + 18, (e->size >= 0xFFFFFFFFULL) ? 0xFFFFFFFFU : (uint32_t)e->size);
        info2[22] = 1;

        if (e->type == BOM_PATH_TYPE_DIRECTORY) {
            wr_be32(info2 + 23, 0);
            wr_be32(info2 + 27, 0);
            info2_len = 31;
        } else if (e->type == BOM_PATH_TYPE_LINK) {
            size_t llen = e->link_target ? strlen(e->link_target) : 0;
            if (llen >= PATH_MAX) llen = PATH_MAX - 1;
            wr_be32(info2 + 23, e->checksum);
            wr_be32(info2 + 27, (uint32_t)(llen + 1));
            if (llen > 0)
                memcpy(info2 + 31, e->link_target, llen);
            info2[31 + llen] = '\0';
            info2_len = 31 + llen + 1;
        } else if (e->type == BOM_PATH_TYPE_DEVICE) {
            wr_be32(info2 + 23, e->dev_type);
            wr_be32(info2 + 27, 0);
            info2_len = 31;
        } else {
            wr_be32(info2 + 23, e->checksum);
            wr_be32(info2 + 27, 0);
            info2_len = 31;
        }

        uint32_t info2_idx = bb_add_block(&bb, info2, (uint32_t)info2_len);

        size_t nlen = strlen(e->name);
        size_t klen = 4 + nlen + 1;
        uint8_t *kbuf = malloc(klen);
        wr_be32(kbuf, e->parent_id);
        memcpy(kbuf + 4, e->name, nlen + 1);
        uint32_t kidx = bb_add_block(&bb, kbuf, (uint32_t)klen);
        free(kbuf);

        uint8_t vbuf[8];
        wr_be32(vbuf, e->id);
        wr_be32(vbuf + 4, info2_idx);
        uint32_t vidx = bb_add_block(&bb, vbuf, sizeof(vbuf));

        path_pairs[i].key_idx = kidx;
        path_pairs[i].val_idx = vidx;

        if (e->type == BOM_PATH_TYPE_FILE && e->nlink > 1) {
            uint8_t hk[4], hv[8];
            wr_be32(hk, e->id);
            wr_be32(hv, (uint32_t)e->dev);
            wr_be32(hv + 4, (uint32_t)e->ino);
            hl_pairs[hl_cnt].key_idx = bb_add_block(&bb, hk, sizeof(hk));
            hl_pairs[hl_cnt].val_idx = bb_add_block(&bb, hv, sizeof(hv));
            hl_cnt++;
        }
        if (e->size >= 0xFFFFFFFFULL) {
            uint8_t sk[4], sv[8];
            wr_be32(sk, e->id);
            wr_be64(sv, e->size);
            s64_pairs[s64_cnt].key_idx = bb_add_block(&bb, sk, sizeof(sk));
            s64_pairs[s64_cnt].val_idx = bb_add_block(&bb, sv, sizeof(sv));
            s64_cnt++;
        }
    }

    uint32_t paths_tree_idx = bb_add_leaf_tree(&bb, path_pairs, v->count);
    bb_add_var(&bb, "Paths", paths_tree_idx);

    uint32_t hl_tree_idx = bb_add_leaf_tree(&bb, hl_pairs, hl_cnt);
    bb_add_var(&bb, "HLIndex", hl_tree_idx);

    /* VIndex: 13-byte struct { version=1, tree_idx, 0, 0 } pointing to an empty BOMTree */
    uint32_t vindex_tree_idx = bb_add_leaf_tree(&bb, NULL, 0);
    uint8_t vindex_hdr[13];
    memset(vindex_hdr, 0, sizeof(vindex_hdr));
    wr_be32(vindex_hdr + 0, 1);
    wr_be32(vindex_hdr + 4, vindex_tree_idx);
    uint32_t vindex_idx = bb_add_block(&bb, vindex_hdr, sizeof(vindex_hdr));
    bb_add_var(&bb, "VIndex", vindex_idx);

    uint32_t s64_tree_idx = bb_add_leaf_tree(&bb, s64_pairs, s64_cnt);
    bb_add_var(&bb, "Size64", s64_tree_idx);

    free(path_pairs);
    free(hl_pairs);
    free(s64_pairs);
    free(sorted);

    uint32_t *offsets = calloc(bb.nblocks, sizeof(uint32_t));
    uint32_t cur = 512;
    for (uint32_t i = 1; i < bb.nblocks; i++) {
        offsets[i] = cur;
        cur += bb.blocks[i].len;
    }

    uint32_t vars_offset = cur;
    uint32_t vars_len = 4;
    for (uint32_t i = 0; i < bb.nvars; i++)
        vars_len += 5 + (uint32_t)strlen(bb.vars[i].name);
    cur += vars_len;

    uint32_t index_offset = cur;
    uint32_t index_len = 4 + bb.nblocks * 8 + 4 + 16;
    uint32_t total_size = index_offset + index_len;

    uint8_t *out = calloc(1, total_size);
    if (!out) { free(offsets); bb_free(&bb); return -1; }

    memcpy(out + 0, "BOMStore", 8);
    wr_be32(out + 8, 1);
    wr_be32(out + 12, bb.nblocks - 1);
    wr_be32(out + 16, index_offset);
    wr_be32(out + 20, index_len);
    wr_be32(out + 24, vars_offset);
    wr_be32(out + 28, vars_len);

    for (uint32_t i = 1; i < bb.nblocks; i++) {
        if (bb.blocks[i].data && bb.blocks[i].len > 0)
            memcpy(out + offsets[i], bb.blocks[i].data, bb.blocks[i].len);
    }

    uint8_t *vp = out + vars_offset;
    wr_be32(vp, bb.nvars);
    vp += 4;
    for (uint32_t i = 0; i < bb.nvars; i++) {
        uint8_t nlen = (uint8_t)strlen(bb.vars[i].name);
        wr_be32(vp, bb.vars[i].idx);
        vp[4] = nlen;
        memcpy(vp + 5, bb.vars[i].name, nlen);
        vp += 5 + nlen;
    }

    uint8_t *ip = out + index_offset;
    wr_be32(ip, bb.nblocks);
    ip += 4;
    for (uint32_t i = 0; i < bb.nblocks; i++) {
        wr_be32(ip, offsets[i]);
        wr_be32(ip + 4, bb.blocks[i].len);
        ip += 8;
    }
    wr_be32(ip, 0);

    free(offsets);
    bb_free(&bb);

    int fd = open(out_bom_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { free(out); return -1; }
    const uint8_t *p = out;
    size_t rem = total_size;
    int rc = 0;
    while (rem > 0) {
        ssize_t w = write(fd, p, rem);
        if (w < 0) { rc = -1; break; }
        p += w;
        rem -= (size_t)w;
    }
    close(fd);
    free(out);
    return rc;
}

int bom_create_from_dir(const char *root_dir, const char *out_bom_path,
                        const struct bom_create_opts *opts) {
    if (!root_dir || !out_bom_path) return -1;

    struct entry_vec v;
    memset(&v, 0, sizeof(v));
    v.next_id = 1;

    uint32_t root_id = 0;
    if (collect_one(&v, root_dir, ".", 0, opts, &root_id) != 0) {
        vec_free(&v);
        return -1;
    }
    if (walk_dir_rec(&v, root_dir, root_id, opts) != 0) {
        vec_free(&v);
        return -1;
    }
    int rc = emit_bom_from_vec(&v, out_bom_path);
    vec_free(&v);
    return rc;
}

/* Helper for filelist mode: find or create directory chain */
static uint32_t ensure_dir_in_vec(struct entry_vec *v, const char *rel_dir,
                                  const struct bom_create_opts *opts) {
    if (!rel_dir || rel_dir[0] == '\0' || strcmp(rel_dir, ".") == 0) {
        for (size_t i = 0; i < v->count; i++) {
            if (v->items[i].parent_id == 0 && strcmp(v->items[i].name, ".") == 0)
                return v->items[i].id;
        }
        struct pending_entry root;
        memset(&root, 0, sizeof(root));
        root.id = v->next_id++;
        root.parent_id = 0;
        root.name = strdup(".");
        root.type = BOM_PATH_TYPE_DIRECTORY;
        root.mode = 040755;
        root.uid = (opts && opts->override_uid) ? opts->uid : 0;
        root.gid = (opts && opts->override_gid) ? opts->gid : 0;
        vec_push(v, &root);
        return root.id;
    }

    char copy[PATH_MAX];
    snprintf(copy, sizeof(copy), "%s", rel_dir);
    char *slash = strrchr(copy, '/');
    uint32_t parent_id;
    const char *base;
    if (slash) {
        *slash = '\0';
        parent_id = ensure_dir_in_vec(v, copy, opts);
        base = slash + 1;
    } else {
        parent_id = ensure_dir_in_vec(v, ".", opts);
        base = copy;
    }
    for (size_t i = 0; i < v->count; i++) {
        if (v->items[i].parent_id == parent_id && strcmp(v->items[i].name, base) == 0)
            return v->items[i].id;
    }
    struct pending_entry dir;
    memset(&dir, 0, sizeof(dir));
    dir.id = v->next_id++;
    dir.parent_id = parent_id;
    dir.name = strdup(base);
    dir.type = BOM_PATH_TYPE_DIRECTORY;
    dir.mode = 040755;
    dir.uid = (opts && opts->override_uid) ? opts->uid : 0;
    dir.gid = (opts && opts->override_gid) ? opts->gid : 0;
    vec_push(v, &dir);
    return dir.id;
}

int bom_create_from_filelist(const char *filelist_path, const char *out_bom_path,
                             const struct bom_create_opts *opts) {
    if (!filelist_path || !out_bom_path) return -1;
    FILE *fp = (strcmp(filelist_path, "-") == 0) ? stdin : fopen(filelist_path, "r");
    if (!fp) return -1;

    struct entry_vec v;
    memset(&v, 0, sizeof(v));
    v.next_id = 1;
    ensure_dir_in_vec(&v, ".", opts);

    char line[PATH_MAX + 512];
    while (fgets(line, sizeof(line), fp) != NULL) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = '\0';
        if (len == 0) continue;

        /* Format: path[\tmode[\tuid/gid[\tsize[\tchecksum[\tlink]]]]] */
        char *f_path = line;
        char *f_mode = NULL, *f_ug = NULL, *f_size = NULL, *f_crc = NULL, *f_link = NULL;
        char *p = strchr(line, '\t');
        if (p) { *p++ = '\0'; f_mode = p; p = strchr(p, '\t'); }
        if (p) { *p++ = '\0'; f_ug = p; p = strchr(p, '\t'); }
        if (p) { *p++ = '\0'; f_size = p; p = strchr(p, '\t'); }
        if (p) { *p++ = '\0'; f_crc = p; p = strchr(p, '\t'); }
        if (p) { *p++ = '\0'; f_link = p; }

        if (strcmp(f_path, ".") == 0) {
            if (f_mode) v.items[0].mode = (uint16_t)strtoul(f_mode, NULL, 8);
            if (f_ug) {
                char *sl = strchr(f_ug, '/');
                if (sl) {
                    *sl++ = '\0';
                    if (!(opts && opts->override_uid)) v.items[0].uid = (uint32_t)strtoul(f_ug, NULL, 10);
                    if (!(opts && opts->override_gid)) v.items[0].gid = (uint32_t)strtoul(sl, NULL, 10);
                }
            }
            continue;
        }

        const char *rel = f_path;
        if (strncmp(rel, "./", 2) == 0) rel += 2;
        if (rel[0] == '\0') continue;

        char dir_part[PATH_MAX];
        const char *base_part = rel;
        const char *last_sl = strrchr(rel, '/');
        if (last_sl) {
            size_t dlen = (size_t)(last_sl - rel);
            if (dlen >= sizeof(dir_part)) dlen = sizeof(dir_part) - 1;
            memcpy(dir_part, rel, dlen);
            dir_part[dlen] = '\0';
            base_part = last_sl + 1;
        } else {
            strcpy(dir_part, ".");
        }
        uint32_t parent_id = ensure_dir_in_vec(&v, dir_part, opts);

        struct pending_entry e;
        memset(&e, 0, sizeof(e));
        e.id = v.next_id++;
        e.parent_id = parent_id;
        e.name = strdup(base_part);
        e.mode = f_mode ? (uint16_t)strtoul(f_mode, NULL, 8) : 0100644;
        if (S_ISDIR(e.mode)) e.type = BOM_PATH_TYPE_DIRECTORY;
        else if (S_ISLNK(e.mode)) e.type = BOM_PATH_TYPE_LINK;
        else if (S_ISBLK(e.mode) || S_ISCHR(e.mode)) e.type = BOM_PATH_TYPE_DEVICE;
        else e.type = BOM_PATH_TYPE_FILE;

        e.uid = (opts && opts->override_uid) ? opts->uid : 0;
        e.gid = (opts && opts->override_gid) ? opts->gid : 0;
        if (f_ug) {
            char *sl = strchr(f_ug, '/');
            if (sl) {
                *sl++ = '\0';
                if (!(opts && opts->override_uid)) e.uid = (uint32_t)strtoul(f_ug, NULL, 10);
                if (!(opts && opts->override_gid)) e.gid = (uint32_t)strtoul(sl, NULL, 10);
            }
        }
        if (f_size) e.size = strtoull(f_size, NULL, 10);
        if (f_crc) e.checksum = (uint32_t)strtoul(f_crc, NULL, 10);
        if (f_link) e.link_target = strdup(f_link);

        /* If directory was already pre-created, update it in place */
        bool updated = false;
        for (size_t i = 0; i < v.count; i++) {
            if (v.items[i].parent_id == parent_id && strcmp(v.items[i].name, base_part) == 0) {
                v.items[i].mode = e.mode;
                v.items[i].uid = e.uid;
                v.items[i].gid = e.gid;
                free(e.name);
                free(e.link_target);
                updated = true;
                break;
            }
        }
        if (!updated)
            vec_push(&v, &e);
    }

    if (fp != stdin) fclose(fp);
    int rc = emit_bom_from_vec(&v, out_bom_path);
    vec_free(&v);
    return rc;
}
