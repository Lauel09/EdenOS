/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room BOMStore (Apple Bill of Materials) container reader for EdenOS CoreUI.
 * Reference: Docs/specs/coreui-car.md §1.
 */

#ifndef EDEN_COREUI_BOM_H
#define EDEN_COREUI_BOM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BOM_OK = 0,
    BOM_ERR_INVALID_ARG = -1,
    BOM_ERR_TRUNCATED = -2,
    BOM_ERR_BAD_MAGIC = -3,
    BOM_ERR_UNSUPPORTED_VERSION = -4,
    BOM_ERR_OUT_OF_BOUNDS = -5,
    BOM_ERR_NOT_FOUND = -6,
    BOM_ERR_CORRUPT_TREE = -7,
    BOM_ERR_CYCLE = -8,
    BOM_ERR_NO_MEM = -9
} bom_status_t;

typedef struct bom_store bom_store_t;

typedef struct {
    const uint8_t *data;
    uint32_t length;
} bom_slice_t;

typedef struct {
    uint32_t version;
    uint32_t root_block_id;
    uint32_t node_size;
    uint32_t entry_count;
    uint8_t flags;
} bom_tree_header_t;

/* Callback for bom_tree_walk. Return non-zero to stop walking early. */
typedef int (*bom_tree_visit_fn)(const uint8_t *key, uint32_t key_len,
                                 const uint8_t *val, uint32_t val_len,
                                 void *ctx);

/*
 * Open a BOMStore over an in-memory buffer.
 * The caller owns `buf` and must keep it valid until bom_store_close().
 */
bom_status_t bom_store_open_memory(const uint8_t *buf, size_t size,
                                   bom_store_t **out_store);

/*
 * Open a BOMStore by reading a file into memory (owned by the store).
 */
bom_status_t bom_store_open_file(const char *path, bom_store_t **out_store);

void bom_store_close(bom_store_t *store);

/* Return number of entries in the block index table. */
uint32_t bom_store_index_count(const bom_store_t *store);

/* Return declared number of blocks from the BOMStore header. */
uint32_t bom_store_block_count(const bom_store_t *store);

/* Return number of named variables in the variables table. */
uint32_t bom_store_var_count(const bom_store_t *store);

/* Retrieve a raw block slice by block ID. */
bom_status_t bom_store_get_block(const bom_store_t *store, uint32_t block_id,
                                 bom_slice_t *out_slice);

/* Look up a named variable (e.g. "CARHEADER", "RENDITIONS") -> block ID. */
bom_status_t bom_store_find_var(const bom_store_t *store, const char *name,
                                uint32_t *out_block_id);

/* Convenience: look up a named variable and return its block slice. */
bom_status_t bom_store_get_var_block(const bom_store_t *store, const char *name,
                                     bom_slice_t *out_slice);

/* Parse a B+ tree header from a named variable (must begin with "tree"). */
bom_status_t bom_tree_open(const bom_store_t *store, const char *var_name,
                           bom_tree_header_t *out_hdr);

/*
 * Walk all leaf (key, value) entries of a BOM B+ tree in order.
 * Protects against loops/cycles and out-of-bounds block IDs.
 */
bom_status_t bom_tree_walk(const bom_store_t *store,
                           const bom_tree_header_t *tree,
                           bom_tree_visit_fn visitor, void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREUI_BOM_H */
