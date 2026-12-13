/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room BOMStore (Apple Bill of Materials) container reader for EdenOS CoreUI.
 * Reference: Docs/specs/coreui-car.md §1.
 */

#include "bom.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BOM_MAGIC "BOMStore"
#define BOM_HEADER_SIZE 32u
#define BOM_TREE_MAGIC "tree"
#define BOM_TREE_HEADER_SIZE 21u
#define BOM_NODE_HEADER_SIZE 12u
#define BOM_MAX_TREE_DEPTH 64u
#define BOM_MAX_FILE_SIZE (512u * 1024u * 1024u)

typedef struct {
    uint32_t offset;
    uint32_t length;
} bom_block_entry_t;

typedef struct {
    uint32_t block_id;
    const char *name;
    uint8_t name_len;
} bom_var_entry_t;

struct bom_store {
    const uint8_t *data;
    uint8_t *owned_data;
    size_t size;

    uint32_t version;
    uint32_t block_count;
    uint32_t index_offset;
    uint32_t index_length;
    uint32_t vars_offset;
    uint32_t vars_length;

    uint32_t index_count;
    bom_block_entry_t *blocks;

    uint32_t var_count;
    bom_var_entry_t *vars;
};

static inline uint16_t read_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static inline uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static bool range_in_bounds(size_t total, size_t offset, size_t length) {
    return offset <= total && length <= total - offset;
}

static bom_status_t parse_bom_store(bom_store_t *s) {
    if (s->size < BOM_HEADER_SIZE) {
        return BOM_ERR_TRUNCATED;
    }
    if (memcmp(s->data, BOM_MAGIC, 8) != 0) {
        return BOM_ERR_BAD_MAGIC;
    }

    s->version = read_be32(s->data + 8);
    if (s->version != 1u) {
        return BOM_ERR_UNSUPPORTED_VERSION;
    }

    s->block_count = read_be32(s->data + 12);
    s->index_offset = read_be32(s->data + 16);
    s->index_length = read_be32(s->data + 20);
    s->vars_offset = read_be32(s->data + 24);
    s->vars_length = read_be32(s->data + 28);

    if (s->index_length < 4u ||
        !range_in_bounds(s->size, s->index_offset, s->index_length)) {
        return BOM_ERR_OUT_OF_BOUNDS;
    }
    if (s->vars_length < 4u ||
        !range_in_bounds(s->size, s->vars_offset, s->vars_length)) {
        return BOM_ERR_OUT_OF_BOUNDS;
    }

    /* Parse block index table. */
    const uint8_t *idx_ptr = s->data + s->index_offset;
    uint32_t idx_count = read_be32(idx_ptr);
    size_t idx_bytes_needed = 4u + (size_t)idx_count * 8u;
    if (idx_count > (s->index_length - 4u) / 8u ||
        idx_bytes_needed > s->index_length) {
        return BOM_ERR_OUT_OF_BOUNDS;
    }

    s->blocks = (bom_block_entry_t *)calloc(idx_count ? idx_count : 1u,
                                            sizeof(bom_block_entry_t));
    if (!s->blocks) {
        return BOM_ERR_NO_MEM;
    }
    s->index_count = idx_count;
    for (uint32_t i = 0; i < idx_count; i++) {
        const uint8_t *e = idx_ptr + 4u + (size_t)i * 8u;
        s->blocks[i].offset = read_be32(e);
        s->blocks[i].length = read_be32(e + 4);
    }

    /* Parse variables table. */
    const uint8_t *vars_ptr = s->data + s->vars_offset;
    uint32_t var_count = read_be32(vars_ptr);
    if (var_count > (s->vars_length - 4u) / 5u) {
        return BOM_ERR_OUT_OF_BOUNDS;
    }

    s->vars = (bom_var_entry_t *)calloc(var_count ? var_count : 1u,
                                        sizeof(bom_var_entry_t));
    if (!s->vars) {
        return BOM_ERR_NO_MEM;
    }
    s->var_count = var_count;

    size_t pos = 4u;
    for (uint32_t i = 0; i < var_count; i++) {
        if (pos + 5u > s->vars_length) {
            return BOM_ERR_TRUNCATED;
        }
        uint32_t bid = read_be32(vars_ptr + pos);
        uint8_t nlen = vars_ptr[pos + 4u];
        pos += 5u;
        if (pos + (size_t)nlen > s->vars_length) {
            return BOM_ERR_TRUNCATED;
        }
        s->vars[i].block_id = bid;
        s->vars[i].name = (const char *)(vars_ptr + pos);
        s->vars[i].name_len = nlen;
        pos += (size_t)nlen;
    }

    return BOM_OK;
}

bom_status_t bom_store_open_memory(const uint8_t *buf, size_t size,
                                   bom_store_t **out_store) {
    if (!buf || !out_store) {
        return BOM_ERR_INVALID_ARG;
    }
    *out_store = NULL;

    bom_store_t *s = (bom_store_t *)calloc(1, sizeof(bom_store_t));
    if (!s) {
        return BOM_ERR_NO_MEM;
    }
    s->data = buf;
    s->size = size;

    bom_status_t st = parse_bom_store(s);
    if (st != BOM_OK) {
        bom_store_close(s);
        return st;
    }

    *out_store = s;
    return BOM_OK;
}

bom_status_t bom_store_open_file(const char *path, bom_store_t **out_store) {
    if (!path || !out_store) {
        return BOM_ERR_INVALID_ARG;
    }
    *out_store = NULL;

    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return BOM_ERR_NOT_FOUND;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return BOM_ERR_TRUNCATED;
    }
    long fsize = ftell(fp);
    if (fsize < 0 || (size_t)fsize > BOM_MAX_FILE_SIZE) {
        fclose(fp);
        return BOM_ERR_OUT_OF_BOUNDS;
    }
    if (fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return BOM_ERR_TRUNCATED;
    }

    size_t size = (size_t)fsize;
    uint8_t *buf = (uint8_t *)malloc(size ? size : 1u);
    if (!buf) {
        fclose(fp);
        return BOM_ERR_NO_MEM;
    }
    if (size > 0 && fread(buf, 1, size, fp) != size) {
        free(buf);
        fclose(fp);
        return BOM_ERR_TRUNCATED;
    }
    fclose(fp);

    bom_store_t *s = (bom_store_t *)calloc(1, sizeof(bom_store_t));
    if (!s) {
        free(buf);
        return BOM_ERR_NO_MEM;
    }
    s->data = buf;
    s->owned_data = buf;
    s->size = size;

    bom_status_t st = parse_bom_store(s);
    if (st != BOM_OK) {
        bom_store_close(s);
        return st;
    }

    *out_store = s;
    return BOM_OK;
}

void bom_store_close(bom_store_t *store) {
    if (!store) {
        return;
    }
    free(store->blocks);
    free(store->vars);
    free(store->owned_data);
    free(store);
}

uint32_t bom_store_index_count(const bom_store_t *store) {
    return store ? store->index_count : 0u;
}

uint32_t bom_store_block_count(const bom_store_t *store) {
    return store ? store->block_count : 0u;
}

uint32_t bom_store_var_count(const bom_store_t *store) {
    return store ? store->var_count : 0u;
}

bom_status_t bom_store_get_block(const bom_store_t *store, uint32_t block_id,
                                 bom_slice_t *out_slice) {
    if (!store || !out_slice) {
        return BOM_ERR_INVALID_ARG;
    }
    if (block_id == 0u || block_id >= store->index_count) {
        return BOM_ERR_OUT_OF_BOUNDS;
    }
    bom_block_entry_t e = store->blocks[block_id];
    if (e.offset == 0xffffffffu && e.length == 0xffffffffu) {
        return BOM_ERR_NOT_FOUND;
    }
    if (e.offset == 0u && e.length == 0u) {
        out_slice->data = store->data;
        out_slice->length = 0u;
        return BOM_OK;
    }
    if (!range_in_bounds(store->size, e.offset, e.length)) {
        return BOM_ERR_OUT_OF_BOUNDS;
    }
    out_slice->data = store->data + e.offset;
    out_slice->length = e.length;
    return BOM_OK;
}

bom_status_t bom_store_find_var(const bom_store_t *store, const char *name,
                                uint32_t *out_block_id) {
    if (!store || !name || !out_block_id) {
        return BOM_ERR_INVALID_ARG;
    }
    size_t nlen = strlen(name);
    if (nlen > 255u) {
        return BOM_ERR_NOT_FOUND;
    }
    for (uint32_t i = 0; i < store->var_count; i++) {
        if (store->vars[i].name_len == (uint8_t)nlen &&
            memcmp(store->vars[i].name, name, nlen) == 0) {
            *out_block_id = store->vars[i].block_id;
            return BOM_OK;
        }
    }
    return BOM_ERR_NOT_FOUND;
}

bom_status_t bom_store_get_var_block(const bom_store_t *store, const char *name,
                                     bom_slice_t *out_slice) {
    uint32_t bid = 0u;
    bom_status_t st = bom_store_find_var(store, name, &bid);
    if (st != BOM_OK) {
        return st;
    }
    return bom_store_get_block(store, bid, out_slice);
}

bom_status_t bom_tree_open(const bom_store_t *store, const char *var_name,
                           bom_tree_header_t *out_hdr) {
    if (!store || !var_name || !out_hdr) {
        return BOM_ERR_INVALID_ARG;
    }
    bom_slice_t blk;
    bom_status_t st = bom_store_get_var_block(store, var_name, &blk);
    if (st != BOM_OK) {
        return st;
    }
    if (blk.length < BOM_TREE_HEADER_SIZE) {
        return BOM_ERR_TRUNCATED;
    }
    if (memcmp(blk.data, BOM_TREE_MAGIC, 4) != 0) {
        return BOM_ERR_BAD_MAGIC;
    }

    out_hdr->version = read_be32(blk.data + 4);
    if (out_hdr->version != 1u) {
        return BOM_ERR_UNSUPPORTED_VERSION;
    }
    out_hdr->root_block_id = read_be32(blk.data + 8);
    out_hdr->node_size = read_be32(blk.data + 12);
    out_hdr->entry_count = read_be32(blk.data + 16);
    out_hdr->flags = blk.data[20];
    return BOM_OK;
}

bom_status_t bom_tree_walk(const bom_store_t *store,
                           const bom_tree_header_t *tree,
                           bom_tree_visit_fn visitor, void *ctx) {
    if (!store || !tree || !visitor) {
        return BOM_ERR_INVALID_ARG;
    }
    if (tree->entry_count == 0u) {
        return BOM_OK;
    }

    /* Bitset for visited node block IDs to prevent infinite loops/cycles. */
    size_t visited_bytes = ((size_t)store->index_count + 7u) / 8u;
    uint8_t *visited = (uint8_t *)calloc(visited_bytes ? visited_bytes : 1u, 1u);
    if (!visited) {
        return BOM_ERR_NO_MEM;
    }

    /* Descend from root to the leftmost leaf node. */
    uint32_t cur_id = tree->root_block_id;
    uint32_t depth = 0u;
    bom_slice_t node_blk;
    uint16_t is_leaf = 0u;
    uint16_t count = 0u;
    uint32_t fwd_id = 0u;

    for (;;) {
        if (depth++ >= BOM_MAX_TREE_DEPTH) {
            free(visited);
            return BOM_ERR_CYCLE;
        }
        if (cur_id == 0u || cur_id >= store->index_count) {
            free(visited);
            return BOM_ERR_OUT_OF_BOUNDS;
        }
        if (visited[cur_id >> 3] & (uint8_t)(1u << (cur_id & 7u))) {
            free(visited);
            return BOM_ERR_CYCLE;
        }
        visited[cur_id >> 3] |= (uint8_t)(1u << (cur_id & 7u));

        bom_status_t st = bom_store_get_block(store, cur_id, &node_blk);
        if (st != BOM_OK) {
            free(visited);
            return st;
        }
        if (node_blk.length < BOM_NODE_HEADER_SIZE) {
            free(visited);
            return BOM_ERR_CORRUPT_TREE;
        }

        is_leaf = read_be16(node_blk.data);
        count = read_be16(node_blk.data + 2);
        fwd_id = read_be32(node_blk.data + 4);
        /* backward_id at offset 8 is unused for forward scan */

        size_t need = BOM_NODE_HEADER_SIZE + (size_t)count * 8u;
        if (need > node_blk.length) {
            free(visited);
            return BOM_ERR_CORRUPT_TREE;
        }

        if (is_leaf == 1u) {
            break;
        }
        if (is_leaf != 0u || count == 0u) {
            free(visited);
            return BOM_ERR_CORRUPT_TREE;
        }

        /* Branch node: first entry's value_id (offset 12) is the leftmost child. */
        cur_id = read_be32(node_blk.data + BOM_NODE_HEADER_SIZE);
    }

    /* Walk the linked list of leaf nodes via fwd_id. */
    for (;;) {
        for (uint16_t i = 0; i < count; i++) {
            const uint8_t *pair =
                node_blk.data + BOM_NODE_HEADER_SIZE + (size_t)i * 8u;
            uint32_t val_id = read_be32(pair);
            uint32_t key_id = read_be32(pair + 4);

            bom_slice_t key_blk, val_blk;
            bom_status_t st = bom_store_get_block(store, key_id, &key_blk);
            if (st != BOM_OK) {
                free(visited);
                return st;
            }
            st = bom_store_get_block(store, val_id, &val_blk);
            if (st != BOM_OK) {
                free(visited);
                return st;
            }

            if (visitor(key_blk.data, key_blk.length, val_blk.data,
                        val_blk.length, ctx) != 0) {
                free(visited);
                return BOM_OK;
            }
        }

        if (fwd_id == 0u) {
            break;
        }
        if (fwd_id >= store->index_count) {
            free(visited);
            return BOM_ERR_OUT_OF_BOUNDS;
        }
        if (visited[fwd_id >> 3] & (uint8_t)(1u << (fwd_id & 7u))) {
            free(visited);
            return BOM_ERR_CYCLE;
        }
        visited[fwd_id >> 3] |= (uint8_t)(1u << (fwd_id & 7u));

        bom_status_t st = bom_store_get_block(store, fwd_id, &node_blk);
        if (st != BOM_OK) {
            free(visited);
            return st;
        }
        if (node_blk.length < BOM_NODE_HEADER_SIZE) {
            free(visited);
            return BOM_ERR_CORRUPT_TREE;
        }
        is_leaf = read_be16(node_blk.data);
        count = read_be16(node_blk.data + 2);
        fwd_id = read_be32(node_blk.data + 4);
        if (is_leaf != 1u ||
            BOM_NODE_HEADER_SIZE + (size_t)count * 8u > node_blk.length) {
            free(visited);
            return BOM_ERR_CORRUPT_TREE;
        }
    }

    free(visited);
    return BOM_OK;
}
