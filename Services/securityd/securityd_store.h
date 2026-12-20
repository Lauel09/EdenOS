// SPDX-License-Identifier: MPL-2.0
#ifndef EDEN_SECURITYD_STORE_H
#define EDEN_SECURITYD_STORE_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int64_t row_id;
    uint8_t *data;
    size_t len;
} SecuritydItemBlob;

/* Initialize or open an encrypted SQLite3 keychain database at `path`.
 * If `password` is NULL, uses the FREEDOM default per-user session passphrase.
 * Returns 0 on success, -1 on I/O or SQLite error, -2 on wrong password. */
int securityd_store_create(const char *path, const char *password, size_t password_len);
int securityd_store_verify_password(const char *path, const char *password, size_t password_len);
int securityd_store_unlock(const char *path, const char *password, size_t password_len);
void securityd_store_lock(const char *path);

/* Load all decrypted item blobs from `path`. Caller frees via securityd_store_free_items(). */
int securityd_store_load_all(const char *path, SecuritydItemBlob **items_out, size_t *count_out);
void securityd_store_free_items(SecuritydItemBlob *items, size_t count);

/* Atomic per-item CRUD (concurrent multi-process safe via SQLite WAL + BEGIN IMMEDIATE). */
int securityd_store_add_item(const char *path, const uint8_t *data, size_t len, int64_t *row_id_out);
int securityd_store_update_item(const char *path, int64_t row_id, const uint8_t *data, size_t len);
int securityd_store_delete_item(const char *path, int64_t row_id);

/* Atomic full-store replacement (for legacy batch migration). */
int securityd_store_replace_all(const char *path, const uint8_t *const *datas, const size_t *lens, size_t count);

#ifdef __cplusplus
}
#endif

#endif
