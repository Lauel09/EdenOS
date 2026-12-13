/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * EdenOS Clean-Room LaunchServices — Uniform Type Identifier (UTI) DAG & Codec.
 */

#ifndef EDEN_LSD_UTI_H
#define EDEN_LSD_UTI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LS_UTI_MAX_LEN        256
#define LS_UTI_MAX_PARENTS    8
#define LS_UTI_MAX_TAGS       16

typedef enum {
    LS_TAG_CLASS_FILENAME_EXTENSION = 0,
    LS_TAG_CLASS_MIME_TYPE          = 1,
    LS_TAG_CLASS_NSPBOARD_TYPE      = 2,
    LS_TAG_CLASS_OS_TYPE            = 3,
} ls_tag_class_t;

typedef enum {
    LS_UTI_DECL_BUILTIN  = 0,
    LS_UTI_DECL_EXPORTED = 1,
    LS_UTI_DECL_IMPORTED = 2,
} ls_uti_decl_kind_t;

typedef struct {
    const char *identifier;
    const char *description;
    const char *const *conforms_to;
    size_t conforms_to_count;
    const char *const *extensions;
    size_t extension_count;
    const char *const *mime_types;
    size_t mime_type_count;
    ls_uti_decl_kind_t decl_kind;
} ls_uti_spec_t;

typedef struct ls_uti_registry ls_uti_registry_t;

/* Lifecycle */
ls_uti_registry_t *ls_uti_registry_create(void);
void ls_uti_registry_destroy(ls_uti_registry_t *reg);

/* Seed standard Apple core UTI hierarchy (public.item, public.data, etc.) */
int ls_uti_registry_seed_builtins(ls_uti_registry_t *reg);

/* Register an exported or imported UTI declaration (merges/upgrades existing) */
int ls_uti_register(ls_uti_registry_t *reg, const ls_uti_spec_t *spec);

/* Total registered static UTIs */
size_t ls_uti_count(const ls_uti_registry_t *reg);

/* Equality (ASCII case-insensitive, matching UTTypeEqual) */
bool ls_uti_equal(const char *uti_a, const char *uti_b);

/* Dynamic UTI predicate ("dyn." prefix, case-insensitive) */
bool ls_uti_is_dynamic(const char *uti);

/* Declared (non-dynamic and present in registry) */
bool ls_uti_is_declared(const ls_uti_registry_t *reg, const char *uti);

/* Cycle-safe conformance check (matching UTTypeConformsTo) */
bool ls_uti_conforms_to(const ls_uti_registry_t *reg,
                        const char *uti,
                        const char *conforms_to_uti);

/*
 * Shortest DAG distance from `uti` to `ancestor` (0 if equal, >0 if ancestor,
 * -1 if not conforming). Used by LaunchServices handler specificity ranking.
 */
int ls_uti_conformance_distance(const ls_uti_registry_t *reg,
                                const char *uti,
                                const char *ancestor);

/*
 * Tag -> Preferred UTI (matching UTTypeCreatePreferredIdentifierForTag).
 * If no declared UTI matches, synthesizes a dynamic UTI ("dyn.a...").
 * Returns 0 on success, -1 on invalid arguments or buffer too small.
 */
int ls_uti_preferred_for_tag(const ls_uti_registry_t *reg,
                             ls_tag_class_t tag_class,
                             const char *tag,
                             const char *conforming_to_uti,
                             char *out_uti,
                             size_t out_cap);

/*
 * UTI -> Preferred Tag (matching UTTypeCopyPreferredTagWithClass).
 * Supports both declared UTIs and dynamic UTIs ("dyn.a...").
 * Returns 0 if found, 1 if no tag for that class, -1 on error.
 */
int ls_uti_preferred_tag(const ls_uti_registry_t *reg,
                         const char *uti,
                         ls_tag_class_t tag_class,
                         char *out_tag,
                         size_t out_cap);

/*
 * Dynamic UTI encoder / decoder (Apple base32 alphabet without i, j, l, o).
 */
int ls_uti_encode_dynamic(ls_tag_class_t tag_class,
                          const char *tag,
                          const char *conforming_to_uti,
                          char *out_uti,
                          size_t out_cap);

int ls_uti_decode_dynamic(const char *dyn_uti,
                          ls_tag_class_t *out_tag_class,
                          char *out_tag,
                          size_t out_tag_cap,
                          char *out_conforms_to,
                          size_t out_conforms_cap);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_LSD_UTI_H */
