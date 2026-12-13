/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Clean-room NIBArchive codec (decoder, encoder, bundle component selector,
 * and object-graph validator) for EdenOS UIFoundation.
 * Reference: Docs/specs/nib-archive.md.
 */

#ifndef EDEN_UIFOUNDATION_NIBARCHIVE_H
#define EDEN_UIFOUNDATION_NIBARCHIVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    NIB_OK = 0,
    NIB_ERR_INVALID_ARG = -1,
    NIB_ERR_IO = -2,
    NIB_ERR_TRUNCATED = -3,
    NIB_ERR_BAD_MAGIC = -4,
    NIB_ERR_UNSUPPORTED_VERSION = -5,
    NIB_ERR_CORRUPT = -6,
    NIB_ERR_OUT_OF_BOUNDS = -7,
    NIB_ERR_NOT_FOUND = -8,
    NIB_ERR_NO_MEM = -9
} nib_status_t;

/* Coder value type codes (Docs/specs/nib-archive.md §1.5) */
typedef enum {
    NIB_VAL_INT8 = 0,
    NIB_VAL_INT16 = 1,
    NIB_VAL_INT32 = 2,
    NIB_VAL_INT64 = 3,
    NIB_VAL_FALSE = 4,
    NIB_VAL_TRUE = 5,
    NIB_VAL_FLOAT = 6,
    NIB_VAL_DOUBLE = 7,
    NIB_VAL_BYTES = 8,
    NIB_VAL_NIL = 9,
    NIB_VAL_OBJECT_REF = 10
} nib_val_type_t;

typedef struct {
    uint32_t key_index;
    const char *key;
    uint32_t key_len;
    nib_val_type_t type;
    union {
        int64_t i64;
        bool b;
        float f32;
        double f64;
        struct {
            const uint8_t *ptr;
            uint32_t len;
        } bytes;
        uint32_t obj_ref;
    } v;
} nib_value_t;

typedef struct {
    uint32_t class_index;
    uint32_t first_value;
    uint32_t value_count;
} nib_object_t;

typedef struct {
    const char *name;
    uint32_t name_len; /* excluding trailing NUL */
    uint32_t fallback_count;
    const uint32_t *fallbacks;
} nib_class_t;

typedef struct nib_archive nib_archive_t;

/*
 * Resolve a flat `.nib` file or `.nib` directory bundle to the exact component
 * file path following macOS AppKit selection rules (highest accepted
 * keyedobjects-{150000..101300}.nib, then keyedobjects.nib).
 */
nib_status_t nib_select_component_path(const char *nib_path, char *out_path,
                                       size_t out_cap);

/* Open and validate a NIBArchive from memory (caller retains buffer ownership). */
nib_status_t nib_archive_open_memory(const uint8_t *buf, size_t size,
                                     nib_archive_t **out_arch);

/* Open a NIBArchive from a flat file or `.nib` bundle directory. */
nib_status_t nib_archive_open_file(const char *path, nib_archive_t **out_arch);

void nib_archive_close(nib_archive_t *arch);

uint32_t nib_archive_format_version(const nib_archive_t *arch);
uint32_t nib_archive_coder_version(const nib_archive_t *arch);
bool nib_archive_has_lne_trailer(const nib_archive_t *arch);

uint32_t nib_archive_object_count(const nib_archive_t *arch);
uint32_t nib_archive_key_count(const nib_archive_t *arch);
uint32_t nib_archive_value_count(const nib_archive_t *arch);
uint32_t nib_archive_class_count(const nib_archive_t *arch);

const nib_object_t *nib_archive_object_at(const nib_archive_t *arch,
                                          uint32_t index);
const nib_class_t *nib_archive_class_at(const nib_archive_t *arch,
                                        uint32_t index);
const nib_value_t *nib_archive_value_at(const nib_archive_t *arch,
                                        uint32_t index);

/* Look up a keyed value on object `obj_index`. Returns NULL if absent. */
const nib_value_t *nib_archive_object_get(const nib_archive_t *arch,
                                          uint32_t obj_index, const char *key);

/*
 * Verify full object-graph integrity: all class indices, value ranges, key
 * indices, object references, and fallback class indices are in bounds.
 */
nib_status_t nib_archive_validate(const nib_archive_t *arch);

/* =========================================================================
 * NIBArchive Encoder (UINibEncoder-compatible 1:1 binary serializer)
 * ========================================================================= */

typedef struct nib_writer nib_writer_t;

nib_writer_t *nib_writer_create(void);
void nib_writer_destroy(nib_writer_t *w);

/* Intern a class name (with optional fallback class indices) -> class_index. */
nib_status_t nib_writer_add_class(nib_writer_t *w, const char *name,
                                  const uint32_t *fallbacks,
                                  uint32_t fallback_count,
                                  uint32_t *out_class_index);

/*
 * Begin a new object (index 0 is the root object).
 * Values added via nib_writer_put_* attach to the most recently begun object.
 */
nib_status_t nib_writer_begin_object(nib_writer_t *w, uint32_t class_index,
                                     uint32_t *out_obj_index);

/* Add values to the current object (matching Apple UINibEncoder narrowing). */
nib_status_t nib_writer_put_int(nib_writer_t *w, const char *key, int64_t val);
nib_status_t nib_writer_put_bool(nib_writer_t *w, const char *key, bool val);
nib_status_t nib_writer_put_float(nib_writer_t *w, const char *key, float val);
nib_status_t nib_writer_put_double(nib_writer_t *w, const char *key, double val);
nib_status_t nib_writer_put_bytes(nib_writer_t *w, const char *key,
                                  const uint8_t *data, uint32_t len);
nib_status_t nib_writer_put_nil(nib_writer_t *w, const char *key);
nib_status_t nib_writer_put_ref(nib_writer_t *w, const char *key,
                                uint32_t obj_index);

/* Optionally emit the 4-byte "LNE\0" trailer (section 1.7). */
void nib_writer_set_lne_trailer(nib_writer_t *w, bool emit_lne);

/* Serialize the complete NIBArchive into a newly allocated buffer (caller frees). */
nib_status_t nib_writer_finish(nib_writer_t *w, uint8_t **out_buf,
                               size_t *out_len);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_UIFOUNDATION_NIBARCHIVE_H */
