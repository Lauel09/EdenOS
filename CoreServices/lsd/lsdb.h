/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * EdenOS Clean-Room LaunchServices — Application, Document-Role & URL Database.
 */

#ifndef EDEN_LSD_LSDB_H
#define EDEN_LSD_LSDB_H

#include "uti.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LS_MAX_BUNDLE_ID   256
#define LS_MAX_PATH        1024
#define LS_MAX_VERSION     64
#define LS_MAX_SCHEME      64

/* Bitmask matching macOS LSRolesMask */
typedef enum {
    LS_ROLE_NONE   = 0x00000001u,
    LS_ROLE_VIEWER = 0x00000002u,
    LS_ROLE_EDITOR = 0x00000004u,
    LS_ROLE_SHELL  = 0x00000008u,
    LS_ROLE_ALL    = 0xFFFFFFFFu,
} ls_roles_mask_t;

/* Precedence matching macOS LSHandlerRank */
typedef enum {
    LS_RANK_NONE      = 0,
    LS_RANK_ALTERNATE = 1,
    LS_RANK_DEFAULT   = 2,
    LS_RANK_OWNER     = 3,
} ls_handler_rank_t;

typedef struct {
    const char *const *utis;
    size_t uti_count;
    ls_roles_mask_t role;
    ls_handler_rank_t rank;
} ls_doc_type_spec_t;

typedef struct {
    const char *const *schemes;
    size_t scheme_count;
    ls_handler_rank_t rank;
} ls_url_type_spec_t;

typedef struct {
    const char *bundle_id;
    const char *path;
    const char *executable;
    const char *version;        /* CFBundleVersion (e.g. "15.2.1") */
    const char *short_version;  /* CFBundleShortVersionString */
    bool is_ui_element;
    bool is_background_only;
    const ls_doc_type_spec_t *doc_types;
    size_t doc_type_count;
    const ls_url_type_spec_t *url_types;
    size_t url_type_count;
    const ls_uti_spec_t *exported_utis;
    size_t exported_uti_count;
    const ls_uti_spec_t *imported_utis;
    size_t imported_uti_count;
} ls_bundle_spec_t;

typedef struct {
    char bundle_id[LS_MAX_BUNDLE_ID];
    char path[LS_MAX_PATH];
    char executable[LS_MAX_BUNDLE_ID];
    char version[LS_MAX_VERSION];
    char short_version[LS_MAX_VERSION];
    bool is_ui_element;
    bool is_background_only;
} ls_bundle_info_t;

typedef struct ls_db ls_db_t;

/* Lifecycle */
ls_db_t *ls_db_create(void);
void ls_db_destroy(ls_db_t *db);

/* Access underlying UTI registry (read-only queries should hold no external lock) */
const ls_uti_registry_t *ls_db_uti_registry(const ls_db_t *db);

/* Monotonic database generation counter (incremented on every mutation) */
uint64_t ls_db_generation(const ls_db_t *db);
size_t ls_db_bundle_count(const ls_db_t *db);

/* Bundle registration / removal (thread-safe) */
int ls_db_register_bundle(ls_db_t *db, const ls_bundle_spec_t *spec);
int ls_db_unregister_bundle(ls_db_t *db, const char *path);

/* Bundle lookup */
int ls_db_find_bundle_by_id(const ls_db_t *db,
                            const char *bundle_id,
                            ls_bundle_info_t *out_info);
int ls_db_find_bundle_by_path(const ls_db_t *db,
                              const char *path,
                              ls_bundle_info_t *out_info);

/* User preference overrides (LSHandlers) */
int ls_db_set_user_uti_handler(ls_db_t *db,
                               const char *uti,
                               ls_roles_mask_t role,
                               const char *bundle_id);
int ls_db_set_user_url_handler(ls_db_t *db,
                               const char *scheme,
                               const char *bundle_id);

/*
 * Handler resolution (matching LSCopyDefaultRoleHandlerForContentType /
 * LSCopyAllRoleHandlersForContentType / LSCopyDefaultHandlerForURLScheme).
 * Returns 0 on match, 1 if no handler found, -1 on error.
 */
int ls_db_copy_default_handler_for_uti(const ls_db_t *db,
                                       const char *uti,
                                       ls_roles_mask_t roles,
                                       char *out_bundle_id,
                                       size_t out_cap);

size_t ls_db_copy_all_handlers_for_uti(const ls_db_t *db,
                                       const char *uti,
                                       ls_roles_mask_t roles,
                                       char (*out_ids)[LS_MAX_BUNDLE_ID],
                                       size_t max_ids);

int ls_db_copy_default_handler_for_url_scheme(const ls_db_t *db,
                                              const char *scheme,
                                              char *out_bundle_id,
                                              size_t out_cap);

size_t ls_db_copy_all_handlers_for_url_scheme(const ls_db_t *db,
                                              const char *scheme,
                                              char (*out_ids)[LS_MAX_BUNDLE_ID],
                                              size_t max_ids);

/* Convenience: resolve handler directly from a filename/extension or URL */
int ls_db_copy_default_handler_for_filename(const ls_db_t *db,
                                            const char *filename,
                                            ls_roles_mask_t roles,
                                            char *out_bundle_id,
                                            size_t out_cap);

int ls_db_copy_default_handler_for_url(const ls_db_t *db,
                                       const char *url,
                                       char *out_bundle_id,
                                       size_t out_cap);

/* Compare dotted version strings (e.g. "15.10.2" vs "15.2.9") -> -1, 0, +1 */
int ls_version_compare(const char *a, const char *b);

/* Atomic binary snapshot persistence (LSDB v1 + CRC32) */
int ls_db_save_snapshot(const ls_db_t *db, const char *filepath);
int ls_db_load_snapshot(ls_db_t *db, const char *filepath);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_LSD_LSDB_H */
