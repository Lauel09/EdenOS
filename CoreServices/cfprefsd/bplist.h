/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 EdenOS Project
 *
 * Clean-room Apple bplist00 binary property list codec.
 * Zero external framework dependencies (pure C11 + libSystem).
 */

#ifndef EDEN_CFPREFSD_BPLIST_H
#define EDEN_CFPREFSD_BPLIST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
	BP_NULL = 0,
	BP_BOOL,
	BP_INT,
	BP_REAL,
	BP_DATE,   /* Seconds since 2001-01-01 00:00:00 UTC (CF absolute time) */
	BP_DATA,
	BP_STRING, /* Always stored as UTF-8 in memory; UTF-16BE on wire if non-ASCII */
	BP_UID,
	BP_ARRAY,
	BP_DICT,
} bp_type_t;

typedef struct bp_node bp_node_t;

typedef struct {
	bp_node_t *key;
	bp_node_t *val;
} bp_kv_t;

struct bp_node {
	bp_type_t type;
	union {
		bool b;
		int64_t i;
		double r;
		uint64_t uid;
		struct {
			uint8_t *bytes;
			size_t len;
		} data;
		struct {
			char *utf8;
			size_t len;
		} str;
		struct {
			bp_node_t **items;
			size_t count;
			size_t cap;
		} arr;
		struct {
			bp_kv_t *entries;
			size_t count;
			size_t cap;
		} dict;
	} u;
};

/* Constructors */
bp_node_t *bp_new_null(void);
bp_node_t *bp_new_bool(bool v);
bp_node_t *bp_new_int(int64_t v);
bp_node_t *bp_new_real(double v);
bp_node_t *bp_new_date(double cf_abs_time);
bp_node_t *bp_new_uid(uint64_t uid);
bp_node_t *bp_new_data(const uint8_t *bytes, size_t len);
bp_node_t *bp_new_string(const char *utf8, size_t len);
bp_node_t *bp_new_cstr(const char *utf8);
bp_node_t *bp_new_array(void);
bp_node_t *bp_new_dict(void);

/* Ownership & cloning */
void bp_free(bp_node_t *node);
bp_node_t *bp_clone(const bp_node_t *node);
bool bp_equal(const bp_node_t *a, const bp_node_t *b);

/* Container mutators (take ownership of child nodes on success) */
int bp_array_push(bp_node_t *arr, bp_node_t *item);
int bp_dict_set(bp_node_t *dict, const char *key, bp_node_t *val);
int bp_dict_remove(bp_node_t *dict, const char *key);
const bp_node_t *bp_dict_get(const bp_node_t *dict, const char *key);

/* bplist00 encode / decode (returns 0 on success, negative errno on error) */
int bp_encode(const bp_node_t *root, uint8_t **out_buf, size_t *out_len);
int bp_decode(const uint8_t *buf, size_t len, bp_node_t **out_root);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_CFPREFSD_BPLIST_H */
