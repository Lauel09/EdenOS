/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Thread-safe multi-pasteboard store with lazy promise providers,
 * changeCount ownership semantics, and on-the-fly UTI/Unicode translation
 * for EdenOS /usr/libexec/pboard.
 */

#ifndef EDEN_PBOARD_STORE_H
#define EDEN_PBOARD_STORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PB_OK = 0,
    PB_ERR_INVALID_ARG = -1,
    PB_ERR_NOT_FOUND = -2,
    PB_ERR_NOT_OWNER = -3,
    PB_ERR_DUPLICATE_FLAVOR = -4,
    PB_ERR_QUOTA_EXCEEDED = -5,
    PB_ERR_PROMISE_FAILED = -6,
    PB_ERR_STALE_GENERATION = -7,
    PB_ERR_NO_MEM = -8
} pb_status_t;

/* Matches Apple CoreServices PasteboardSyncFlags */
enum {
    PB_SYNC_MODIFIED = (1u << 0),
    PB_SYNC_CLIENT_IS_OWNER = (1u << 1)
};

/* Matches Apple CoreServices PasteboardFlavorFlags */
enum {
    PB_FLAVOR_NO_FLAGS = 0u,
    PB_FLAVOR_SENDER_ONLY = (1u << 0),
    PB_FLAVOR_SENDER_TRANSLATED = (1u << 1),
    PB_FLAVOR_NOT_SAVED = (1u << 2),
    PB_FLAVOR_REQUEST_ONLY = (1u << 3),
    PB_FLAVOR_SYSTEM_TRANSLATED = (1u << 8),
    PB_FLAVOR_PROMISED = (1u << 9)
};

/*
 * Lazy promise callback invoked OUTSIDE the store mutex when a peer requests
 * data for a flavor marked PB_FLAVOR_PROMISED.
 * On success, the callback allocates `*out_data` (via malloc) and sets `*out_len`
 * and returns PB_OK. Returning an error fails the promise request cleanly.
 */
typedef pb_status_t (*pb_promise_resolver_fn)(const char *pb_name,
                                              uint64_t item_id,
                                              const char *uti,
                                              uint64_t owner_peer_id,
                                              uint8_t **out_data,
                                              size_t *out_len,
                                              void *ctx);

typedef struct pb_store pb_store_t;

typedef struct {
    size_t max_flavor_bytes; /* 0 = default (64 MiB) */
    size_t max_total_bytes;  /* 0 = default (256 MiB) */
    pb_promise_resolver_fn promise_resolver;
    void *promise_ctx;
} pb_store_config_t;

pb_store_t *pb_store_create(const pb_store_config_t *cfg);
void pb_store_destroy(pb_store_t *store);

/*
 * Open or create a named pasteboard (canonicalizing legacy names like
 * "NSGeneralPboard"). If `name` is NULL or "", allocates a unique pasteboard
 * owned by `peer_id` and writes its name into `out_name`.
 */
pb_status_t pb_store_open(pb_store_t *store, const char *name, uint64_t peer_id,
                          char *out_name, size_t out_name_cap,
                          uint64_t *out_change_count);

/* Release a unique pasteboard created via pb_store_open(NULL/""). */
pb_status_t pb_store_release_unique(pb_store_t *store, const char *name,
                                    uint64_t peer_id);

/*
 * Synchronize client view of a pasteboard.
 * Sets `*out_change_count` and `*out_sync_flags` (PB_SYNC_MODIFIED | PB_SYNC_CLIENT_IS_OWNER).
 */
pb_status_t pb_store_sync(pb_store_t *store, const char *name, uint64_t peer_id,
                          uint64_t client_known_gen,
                          uint64_t *out_change_count,
                          uint32_t *out_sync_flags);

/*
 * Clear all items on a pasteboard, assign ownership to `peer_id`, and
 * increment `change_count`.
 */
pb_status_t pb_store_clear(pb_store_t *store, const char *name,
                           uint64_t peer_id, uint64_t *out_change_count);

/*
 * Add a flavor to `item_id` (creating the item if needed).
 * Caller must be the current owner of the pasteboard.
 * If `flags & PB_FLAVOR_PROMISED`, `data` may be NULL and `data_len` 0.
 */
pb_status_t pb_store_put_flavor(pb_store_t *store, const char *name,
                                uint64_t peer_id, uint64_t item_id,
                                const char *uti, const uint8_t *data,
                                size_t data_len, uint32_t flags);

/* Get number of items on a pasteboard. */
pb_status_t pb_store_get_item_count(pb_store_t *store, const char *name,
                                    uint32_t *out_count);

/* Get item_id at 0-based index `index`. */
pb_status_t pb_store_get_item_id(pb_store_t *store, const char *name,
                                 uint32_t index, uint64_t *out_item_id);

/*
 * Enumerate visible flavor UTIs for `item_id` as seen by `peer_id`.
 * Excludes PB_FLAVOR_REQUEST_ONLY, and excludes PB_FLAVOR_SENDER_ONLY when
 * `peer_id != owner_peer_id`.
 * Caller frees each string and the array via pb_store_free_string_list().
 */
pb_status_t pb_store_copy_flavors(pb_store_t *store, const char *name,
                                  uint64_t peer_id, uint64_t item_id,
                                  char ***out_utis, uint32_t *out_count);

void pb_store_free_string_list(char **list, uint32_t count);

/* Query flavor flags for `uti` (respecting SenderOnly and on-the-fly translation). */
pb_status_t pb_store_get_flavor_flags(pb_store_t *store, const char *name,
                                      uint64_t peer_id, uint64_t item_id,
                                      const char *uti, uint32_t *out_flags);

/*
 * Fetch flavor bytes for `item_id` and `uti`.
 * - Resolves legacy NSPasteboardType aliases.
 * - Triggers lazy promise resolution if PB_FLAVOR_PROMISED is set.
 * - Synthesizes UTF-8 <-> UTF-16LE/BE(BOM) on-the-fly when needed.
 * Caller frees `*out_data`.
 */
pb_status_t pb_store_get_flavor_data(pb_store_t *store, const char *name,
                                     uint64_t peer_id, uint64_t item_id,
                                     const char *uti, uint8_t **out_data,
                                     size_t *out_len, uint32_t *out_flags);

/*
 * Notify the store that `peer_id` has disconnected/crashed.
 * Marks any unfulfilled promises owned by `peer_id` as failed and cleans up
 * any unique pasteboards exclusively owned by `peer_id`.
 */
void pb_store_peer_disconnected(pb_store_t *store, uint64_t peer_id);

/*
 * Store or retrieve the drop destination URL associated with a pasteboard
 * (used by NSFilePromiseReceiver / NSFilePromiseProvider during drop).
 */
pb_status_t pb_store_set_drop_destination(pb_store_t *store, const char *name,
                                          const char *dest_url);
pb_status_t pb_store_get_drop_destination(pb_store_t *store, const char *name,
                                          char *out_buf, size_t out_cap);

/* Current total payload bytes stored across all pasteboards (for diagnostics/tests). */
size_t pb_store_total_bytes(pb_store_t *store);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_PBOARD_STORE_H */
