/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 EdenOS Project
 *
 * macOS CFPreferences domain normalization, 9-tier search precedence,
 * lock-free shared-memory generation table, and crash-safe atomic store.
 */

#ifndef EDEN_CFPREFSD_STORE_H
#define EDEN_CFPREFSD_STORE_H

#include "bplist.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CFPREFS_SHMEM_SLOTS 4096u
#define CFPREFS_SHMEM_BYTES (CFPREFS_SHMEM_SLOTS * sizeof(uint32_t))

#define CFPREFS_ANY_APP       "kCFPreferencesAnyApplication"
#define CFPREFS_GLOBAL_DOMAIN ".GlobalPreferences"
#define CFPREFS_NS_GLOBAL     "NSGlobalDomain"

typedef enum {
	CFPREFS_USER_CURRENT = 0,
	CFPREFS_USER_ANY     = 1,
} cfprefs_user_scope_t;

typedef enum {
	CFPREFS_HOST_ANY     = 0,
	CFPREFS_HOST_CURRENT = 1,
} cfprefs_host_scope_t;

typedef struct {
	const char *root_prefix;   /* "" on real OS, or temp root dir in tests */
	const char *home_dir;      /* e.g. "/Users/solus" */
	const char *username;      /* e.g. "solus" */
	const char *host_uuid;     /* Hardware UUID for ByHost plists */
	const char *container_id;  /* Optional sandbox container bundle ID */
} cfprefs_env_t;

typedef struct {
	_Atomic uint32_t *slots;
	int fd;
	char path[512];
	uint32_t next_slot;
} cfprefs_shmem_t;

typedef struct cfprefs_cached_domain cfprefs_cached_domain_t;

typedef struct {
	cfprefs_env_t env;
	cfprefs_shmem_t shmem;
	pthread_rwlock_t lock;
	cfprefs_cached_domain_t *domains;
	size_t domain_count;
	size_t domain_cap;
} cfprefs_store_t;

/* Domain & path resolution */
int cfprefs_normalize_domain(const char *raw_domain, char *out, size_t out_sz);
int cfprefs_resolve_path(const cfprefs_env_t *env,
                         const char *domain,
                         cfprefs_user_scope_t user_scope,
                         cfprefs_host_scope_t host_scope,
                         bool managed,
                         char *out_path,
                         size_t out_sz);

/* Shared-memory generation table */
int cfprefs_shmem_init(cfprefs_shmem_t *sh, const char *backing_path);
void cfprefs_shmem_destroy(cfprefs_shmem_t *sh);
uint32_t cfprefs_shmem_read(const cfprefs_shmem_t *sh, uint32_t slot);
uint32_t cfprefs_shmem_bump(cfprefs_shmem_t *sh, uint32_t slot);

/* Store lifecycle & operations */
int cfprefs_store_init(cfprefs_store_t *store,
                       const cfprefs_env_t *env,
                       const char *shmem_path);
void cfprefs_store_destroy(cfprefs_store_t *store);

/* Fetch full domain dictionary + shmem slot + current generation */
int cfprefs_store_get_domain(cfprefs_store_t *store,
                             const char *domain,
                             cfprefs_user_scope_t user_scope,
                             cfprefs_host_scope_t host_scope,
                             bp_node_t **out_dict,
                             uint32_t *out_slot,
                             uint32_t *out_gen);

/* Apply key-value updates and/or key deletions atomically to disk + bump shmem */
int cfprefs_store_apply_delta(cfprefs_store_t *store,
                              const char *domain,
                              cfprefs_user_scope_t user_scope,
                              cfprefs_host_scope_t host_scope,
                              const bp_node_t *updates_dict,
                              const char *const *delete_keys,
                              size_t delete_count,
                              uint32_t *out_slot,
                              uint32_t *out_gen);

/* Resolve a key across the full 9-tier macOS search hierarchy */
int cfprefs_store_copy_app_value(cfprefs_store_t *store,
                                 const char *app_domain,
                                 const char *key,
                                 bp_node_t **out_val,
                                 int *out_tier);

/* Flush / verify disk sync and return current domain generation */
int cfprefs_store_sync(cfprefs_store_t *store,
                       const char *domain,
                       cfprefs_user_scope_t user_scope,
                       cfprefs_host_scope_t host_scope,
                       uint32_t *out_gen);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_CFPREFSD_STORE_H */
