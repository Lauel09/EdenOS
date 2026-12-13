/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 EdenOS Project
 *
 * Clean-room Apple bplist00 binary property list encoder & decoder.
 */

#include "bplist.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define BPLIST_MAGIC      "bplist00"
#define BPLIST_MAGIC_LEN  8u
#define BPLIST_TRAILER_SZ 32u
#define BPLIST_MAX_DEPTH  64u
#define BPLIST_MAX_OBJS   (1u << 22) /* 4M objects safety ceiling */

/* Big-endian read/write helpers */
static uint64_t read_be_uint(const uint8_t *p, size_t n) {
	uint64_t v = 0;
	for (size_t i = 0; i < n; i++) {
		v = (v << 8) | p[i];
	}
	return v;
}

static void write_be_uint(uint8_t *p, uint64_t v, size_t n) {
	for (size_t i = n; i > 0; i--) {
		p[i - 1] = (uint8_t)(v & 0xFFu);
		v >>= 8;
	}
}

static size_t min_bytes_for_uint(uint64_t v) {
	if (v <= 0xFFu) return 1;
	if (v <= 0xFFFFu) return 2;
	if (v <= 0xFFFFFFFFu) return 4;
	return 8;
}

/* Constructors */
static bp_node_t *bp_alloc(bp_type_t type) {
	bp_node_t *n = calloc(1, sizeof(*n));
	if (n) n->type = type;
	return n;
}

bp_node_t *bp_new_null(void) { return bp_alloc(BP_NULL); }

bp_node_t *bp_new_bool(bool v) {
	bp_node_t *n = bp_alloc(BP_BOOL);
	if (n) n->u.b = v;
	return n;
}

bp_node_t *bp_new_int(int64_t v) {
	bp_node_t *n = bp_alloc(BP_INT);
	if (n) n->u.i = v;
	return n;
}

bp_node_t *bp_new_real(double v) {
	bp_node_t *n = bp_alloc(BP_REAL);
	if (n) n->u.r = v;
	return n;
}

bp_node_t *bp_new_date(double cf_abs_time) {
	bp_node_t *n = bp_alloc(BP_DATE);
	if (n) n->u.r = cf_abs_time;
	return n;
}

bp_node_t *bp_new_uid(uint64_t uid) {
	bp_node_t *n = bp_alloc(BP_UID);
	if (n) n->u.uid = uid;
	return n;
}

bp_node_t *bp_new_data(const uint8_t *bytes, size_t len) {
	bp_node_t *n = bp_alloc(BP_DATA);
	if (!n) return NULL;
	if (len > 0) {
		n->u.data.bytes = malloc(len);
		if (!n->u.data.bytes) {
			free(n);
			return NULL;
		}
		memcpy(n->u.data.bytes, bytes, len);
	}
	n->u.data.len = len;
	return n;
}

bp_node_t *bp_new_string(const char *utf8, size_t len) {
	bp_node_t *n = bp_alloc(BP_STRING);
	if (!n) return NULL;
	n->u.str.utf8 = malloc(len + 1);
	if (!n->u.str.utf8) {
		free(n);
		return NULL;
	}
	if (len > 0 && utf8) memcpy(n->u.str.utf8, utf8, len);
	n->u.str.utf8[len] = '\0';
	n->u.str.len = len;
	return n;
}

bp_node_t *bp_new_cstr(const char *utf8) {
	return bp_new_string(utf8 ? utf8 : "", utf8 ? strlen(utf8) : 0);
}

bp_node_t *bp_new_array(void) { return bp_alloc(BP_ARRAY); }
bp_node_t *bp_new_dict(void) { return bp_alloc(BP_DICT); }

void bp_free(bp_node_t *node) {
	if (!node) return;
	switch (node->type) {
	case BP_DATA:
		free(node->u.data.bytes);
		break;
	case BP_STRING:
		free(node->u.str.utf8);
		break;
	case BP_ARRAY:
		for (size_t i = 0; i < node->u.arr.count; i++) {
			bp_free(node->u.arr.items[i]);
		}
		free(node->u.arr.items);
		break;
	case BP_DICT:
		for (size_t i = 0; i < node->u.dict.count; i++) {
			bp_free(node->u.dict.entries[i].key);
			bp_free(node->u.dict.entries[i].val);
		}
		free(node->u.dict.entries);
		break;
	default:
		break;
	}
	free(node);
}

bp_node_t *bp_clone(const bp_node_t *node) {
	if (!node) return NULL;
	switch (node->type) {
	case BP_NULL:   return bp_new_null();
	case BP_BOOL:   return bp_new_bool(node->u.b);
	case BP_INT:    return bp_new_int(node->u.i);
	case BP_REAL:   return bp_new_real(node->u.r);
	case BP_DATE:   return bp_new_date(node->u.r);
	case BP_UID:    return bp_new_uid(node->u.uid);
	case BP_DATA:   return bp_new_data(node->u.data.bytes, node->u.data.len);
	case BP_STRING: return bp_new_string(node->u.str.utf8, node->u.str.len);
	case BP_ARRAY: {
		bp_node_t *a = bp_new_array();
		if (!a) return NULL;
		for (size_t i = 0; i < node->u.arr.count; i++) {
			bp_node_t *c = bp_clone(node->u.arr.items[i]);
			if (!c || bp_array_push(a, c) != 0) {
				bp_free(c);
				bp_free(a);
				return NULL;
			}
		}
		return a;
	}
	case BP_DICT: {
		bp_node_t *d = bp_new_dict();
		if (!d) return NULL;
		for (size_t i = 0; i < node->u.dict.count; i++) {
			const bp_node_t *k = node->u.dict.entries[i].key;
			if (!k || k->type != BP_STRING) {
				bp_free(d);
				return NULL;
			}
			bp_node_t *vc = bp_clone(node->u.dict.entries[i].val);
			if (!vc || bp_dict_set(d, k->u.str.utf8, vc) != 0) {
				bp_free(vc);
				bp_free(d);
				return NULL;
			}
		}
		return d;
	}
	}
	return NULL;
}

bool bp_equal(const bp_node_t *a, const bp_node_t *b) {
	if (a == b) return true;
	if (!a || !b || a->type != b->type) return false;
	switch (a->type) {
	case BP_NULL: return true;
	case BP_BOOL: return a->u.b == b->u.b;
	case BP_INT:  return a->u.i == b->u.i;
	case BP_UID:  return a->u.uid == b->u.uid;
	case BP_REAL:
	case BP_DATE:
		if (isnan(a->u.r) && isnan(b->u.r)) return true;
		return a->u.r == b->u.r;
	case BP_DATA:
		if (a->u.data.len != b->u.data.len) return false;
		return a->u.data.len == 0 ||
		       memcmp(a->u.data.bytes, b->u.data.bytes, a->u.data.len) == 0;
	case BP_STRING:
		return a->u.str.len == b->u.str.len &&
		       memcmp(a->u.str.utf8, b->u.str.utf8, a->u.str.len) == 0;
	case BP_ARRAY:
		if (a->u.arr.count != b->u.arr.count) return false;
		for (size_t i = 0; i < a->u.arr.count; i++) {
			if (!bp_equal(a->u.arr.items[i], b->u.arr.items[i])) return false;
		}
		return true;
	case BP_DICT:
		if (a->u.dict.count != b->u.dict.count) return false;
		for (size_t i = 0; i < a->u.dict.count; i++) {
			const bp_node_t *k = a->u.dict.entries[i].key;
			if (!k || k->type != BP_STRING) return false;
			const bp_node_t *bv = bp_dict_get(b, k->u.str.utf8);
			if (!bv || !bp_equal(a->u.dict.entries[i].val, bv)) return false;
		}
		return true;
	}
	return false;
}

int bp_array_push(bp_node_t *arr, bp_node_t *item) {
	if (!arr || arr->type != BP_ARRAY || !item) return -EINVAL;
	if (arr->u.arr.count == arr->u.arr.cap) {
		size_t ncap = arr->u.arr.cap ? arr->u.arr.cap * 2 : 8;
		bp_node_t **ni = realloc(arr->u.arr.items, ncap * sizeof(*ni));
		if (!ni) return -ENOMEM;
		arr->u.arr.items = ni;
		arr->u.arr.cap = ncap;
	}
	arr->u.arr.items[arr->u.arr.count++] = item;
	return 0;
}

int bp_dict_set(bp_node_t *dict, const char *key, bp_node_t *val) {
	if (!dict || dict->type != BP_DICT || !key || !val) return -EINVAL;
	size_t klen = strlen(key);
	for (size_t i = 0; i < dict->u.dict.count; i++) {
		bp_node_t *ek = dict->u.dict.entries[i].key;
		if (ek && ek->type == BP_STRING && ek->u.str.len == klen &&
		    memcmp(ek->u.str.utf8, key, klen) == 0) {
			bp_free(dict->u.dict.entries[i].val);
			dict->u.dict.entries[i].val = val;
			return 0;
		}
	}
	if (dict->u.dict.count == dict->u.dict.cap) {
		size_t ncap = dict->u.dict.cap ? dict->u.dict.cap * 2 : 8;
		bp_kv_t *ne = realloc(dict->u.dict.entries, ncap * sizeof(*ne));
		if (!ne) return -ENOMEM;
		dict->u.dict.entries = ne;
		dict->u.dict.cap = ncap;
	}
	bp_node_t *kn = bp_new_string(key, klen);
	if (!kn) return -ENOMEM;
	dict->u.dict.entries[dict->u.dict.count].key = kn;
	dict->u.dict.entries[dict->u.dict.count].val = val;
	dict->u.dict.count++;
	return 0;
}

int bp_dict_remove(bp_node_t *dict, const char *key) {
	if (!dict || dict->type != BP_DICT || !key) return -EINVAL;
	size_t klen = strlen(key);
	for (size_t i = 0; i < dict->u.dict.count; i++) {
		bp_node_t *ek = dict->u.dict.entries[i].key;
		if (ek && ek->type == BP_STRING && ek->u.str.len == klen &&
		    memcmp(ek->u.str.utf8, key, klen) == 0) {
			bp_free(dict->u.dict.entries[i].key);
			bp_free(dict->u.dict.entries[i].val);
			size_t tail = dict->u.dict.count - i - 1;
			if (tail > 0) {
				memmove(&dict->u.dict.entries[i],
				        &dict->u.dict.entries[i + 1],
				        tail * sizeof(bp_kv_t));
			}
			dict->u.dict.count--;
			return 0;
		}
	}
	return -ENOENT;
}

const bp_node_t *bp_dict_get(const bp_node_t *dict, const char *key) {
	if (!dict || dict->type != BP_DICT || !key) return NULL;
	size_t klen = strlen(key);
	for (size_t i = 0; i < dict->u.dict.count; i++) {
		const bp_node_t *ek = dict->u.dict.entries[i].key;
		if (ek && ek->type == BP_STRING && ek->u.str.len == klen &&
		    memcmp(ek->u.str.utf8, key, klen) == 0) {
			return dict->u.dict.entries[i].val;
		}
	}
	return NULL;
}

/* UTF-8 <-> UTF-16BE helpers */
static bool is_pure_ascii(const char *s, size_t len) {
	for (size_t i = 0; i < len; i++) {
		if ((unsigned char)s[i] >= 0x80u) return false;
	}
	return true;
}

static int utf8_to_utf16be(const char *utf8, size_t len,
                           uint8_t **out_bytes, size_t *out_units) {
	size_t cap = (len + 1) * 2;
	uint8_t *buf = malloc(cap);
	if (!buf) return -ENOMEM;
	size_t pos = 0;
	size_t i = 0;
	while (i < len) {
		uint32_t cp = 0;
		uint8_t c = (uint8_t)utf8[i];
		if (c < 0x80u) {
			cp = c;
			i += 1;
		} else if ((c & 0xE0u) == 0xC0u && i + 1 < len) {
			cp = ((uint32_t)(c & 0x1Fu) << 6) | ((uint8_t)utf8[i + 1] & 0x3Fu);
			i += 2;
		} else if ((c & 0xF0u) == 0xE0u && i + 2 < len) {
			cp = ((uint32_t)(c & 0x0Fu) << 12) |
			     ((uint32_t)((uint8_t)utf8[i + 1] & 0x3Fu) << 6) |
			     ((uint8_t)utf8[i + 2] & 0x3Fu);
			i += 3;
		} else if ((c & 0xF8u) == 0xF0u && i + 3 < len) {
			cp = ((uint32_t)(c & 0x07u) << 18) |
			     ((uint32_t)((uint8_t)utf8[i + 1] & 0x3Fu) << 12) |
			     ((uint32_t)((uint8_t)utf8[i + 2] & 0x3Fu) << 6) |
			     ((uint8_t)utf8[i + 3] & 0x3Fu);
			i += 4;
		} else {
			cp = 0xFFFDu;
			i += 1;
		}

		if (pos + 4 > cap) {
			cap *= 2;
			uint8_t *nb = realloc(buf, cap);
			if (!nb) {
				free(buf);
				return -ENOMEM;
			}
			buf = nb;
		}
		if (cp <= 0xFFFFu) {
			buf[pos++] = (uint8_t)(cp >> 8);
			buf[pos++] = (uint8_t)(cp & 0xFFu);
		} else if (cp <= 0x10FFFFu) {
			cp -= 0x10000u;
			uint16_t hi = (uint16_t)(0xD800u | (cp >> 10));
			uint16_t lo = (uint16_t)(0xDC00u | (cp & 0x3FFu));
			buf[pos++] = (uint8_t)(hi >> 8);
			buf[pos++] = (uint8_t)(hi & 0xFFu);
			buf[pos++] = (uint8_t)(lo >> 8);
			buf[pos++] = (uint8_t)(lo & 0xFFu);
		}
	}
	*out_bytes = buf;
	*out_units = pos / 2;
	return 0;
}

static int utf16be_to_utf8(const uint8_t *src, size_t units,
                           char **out_utf8, size_t *out_len) {
	if (units > SIZE_MAX / 4) return -EOVERFLOW;
	size_t cap = units * 3 + 1;
	char *dst = malloc(cap);
	if (!dst) return -ENOMEM;
	size_t pos = 0;
	for (size_t i = 0; i < units; i++) {
		uint16_t u = (uint16_t)(((uint16_t)src[2 * i] << 8) | src[2 * i + 1]);
		uint32_t cp = u;
		if (u >= 0xD800u && u <= 0xDBFFu && i + 1 < units) {
			uint16_t lo = (uint16_t)(((uint16_t)src[2 * (i + 1)] << 8) |
			                         src[2 * (i + 1) + 1]);
			if (lo >= 0xDC00u && lo <= 0xDFFFu) {
				cp = 0x10000u + (((uint32_t)(u - 0xD800u) << 10) |
				                 (uint32_t)(lo - 0xDC00u));
				i++;
			}
		}
		if (pos + 4 >= cap) {
			cap = cap * 2 + 8;
			char *nd = realloc(dst, cap);
			if (!nd) {
				free(dst);
				return -ENOMEM;
			}
			dst = nd;
		}
		if (cp < 0x80u) {
			dst[pos++] = (char)cp;
		} else if (cp < 0x800u) {
			dst[pos++] = (char)(0xC0u | (cp >> 6));
			dst[pos++] = (char)(0x80u | (cp & 0x3Fu));
		} else if (cp < 0x10000u) {
			dst[pos++] = (char)(0xE0u | (cp >> 12));
			dst[pos++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
			dst[pos++] = (char)(0x80u | (cp & 0x3Fu));
		} else {
			dst[pos++] = (char)(0xF0u | (cp >> 18));
			dst[pos++] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
			dst[pos++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
			dst[pos++] = (char)(0x80u | (cp & 0x3Fu));
		}
	}
	dst[pos] = '\0';
	*out_utf8 = dst;
	*out_len = pos;
	return 0;
}

/* ---------------- Encoder ---------------- */

typedef struct {
	uint8_t *buf;
	size_t len;
	size_t cap;
} bytebuf_t;

static int bb_reserve(bytebuf_t *bb, size_t extra) {
	if (extra > SIZE_MAX - bb->len) return -EOVERFLOW;
	size_t need = bb->len + extra;
	if (need <= bb->cap) return 0;
	size_t ncap = bb->cap ? bb->cap : 256;
	while (ncap < need) {
		if (ncap > SIZE_MAX / 2) return -ENOMEM;
		ncap *= 2;
	}
	uint8_t *nb = realloc(bb->buf, ncap);
	if (!nb) return -ENOMEM;
	bb->buf = nb;
	bb->cap = ncap;
	return 0;
}

static int bb_append(bytebuf_t *bb, const void *data, size_t len) {
	int rc = bb_reserve(bb, len);
	if (rc != 0) return rc;
	if (len > 0) memcpy(bb->buf + bb->len, data, len);
	bb->len += len;
	return 0;
}

static int bb_push_byte(bytebuf_t *bb, uint8_t b) {
	return bb_append(bb, &b, 1);
}

static int bb_push_be(bytebuf_t *bb, uint64_t v, size_t n) {
	uint8_t tmp[8];
	write_be_uint(tmp, v, n);
	return bb_append(bb, tmp, n);
}

static int bb_push_marker_len(bytebuf_t *bb, uint8_t hi_nibble, uint64_t len) {
	if (len < 15u) {
		return bb_push_byte(bb, (uint8_t)((hi_nibble << 4) | (len & 0x0Fu)));
	}
	int rc = bb_push_byte(bb, (uint8_t)((hi_nibble << 4) | 0x0Fu));
	if (rc != 0) return rc;
	size_t nbytes = min_bytes_for_uint(len);
	uint8_t exp = (nbytes == 1) ? 0 : (nbytes == 2) ? 1 : (nbytes == 4) ? 2 : 3;
	rc = bb_push_byte(bb, (uint8_t)(0x10u | exp));
	if (rc != 0) return rc;
	return bb_push_be(bb, len, nbytes);
}

typedef struct {
	const bp_node_t **nodes;
	size_t count;
	size_t cap;
} enc_table_t;

static int enc_find_scalar(const enc_table_t *t, const bp_node_t *node, size_t *out_idx) {
	if (node->type == BP_ARRAY || node->type == BP_DICT) return 0;
	for (size_t i = 0; i < t->count; i++) {
		if (bp_equal(t->nodes[i], node)) {
			*out_idx = i;
			return 1;
		}
	}
	return 0;
}

static int enc_collect(enc_table_t *t, const bp_node_t *node, unsigned depth, size_t *out_idx) {
	if (!node) return -EINVAL;
	if (depth > BPLIST_MAX_DEPTH) return -ELOOP;
	if (enc_find_scalar(t, node, out_idx)) return 0;

	if (t->count >= BPLIST_MAX_OBJS) return -E2BIG;
	if (t->count == t->cap) {
		size_t ncap = t->cap ? t->cap * 2 : 32;
		const bp_node_t **nn = realloc(t->nodes, ncap * sizeof(*nn));
		if (!nn) return -ENOMEM;
		t->nodes = nn;
		t->cap = ncap;
	}
	size_t my_idx = t->count++;
	t->nodes[my_idx] = node;
	if (out_idx) *out_idx = my_idx;

	if (node->type == BP_ARRAY) {
		for (size_t i = 0; i < node->u.arr.count; i++) {
			size_t unused = 0;
			int rc = enc_collect(t, node->u.arr.items[i], depth + 1, &unused);
			if (rc != 0) return rc;
		}
	} else if (node->type == BP_DICT) {
		for (size_t i = 0; i < node->u.dict.count; i++) {
			size_t unused = 0;
			int rc = enc_collect(t, node->u.dict.entries[i].key, depth + 1, &unused);
			if (rc != 0) return rc;
		}
		for (size_t i = 0; i < node->u.dict.count; i++) {
			size_t unused = 0;
			int rc = enc_collect(t, node->u.dict.entries[i].val, depth + 1, &unused);
			if (rc != 0) return rc;
		}
	}
	return 0;
}

static size_t enc_lookup_ref(const enc_table_t *t, const bp_node_t *node) {
	if (node->type == BP_ARRAY || node->type == BP_DICT) {
		for (size_t i = 0; i < t->count; i++) {
			if (t->nodes[i] == node) return i;
		}
	} else {
		for (size_t i = 0; i < t->count; i++) {
			if (bp_equal(t->nodes[i], node)) return i;
		}
	}
	return 0;
}

int bp_encode(const bp_node_t *root, uint8_t **out_buf, size_t *out_len) {
	if (!root || !out_buf || !out_len) return -EINVAL;
	*out_buf = NULL;
	*out_len = 0;

	enc_table_t tbl = {0};
	size_t root_idx = 0;
	int rc = enc_collect(&tbl, root, 0, &root_idx);
	if (rc != 0) {
		free(tbl.nodes);
		return rc;
	}

	size_t ref_size = min_bytes_for_uint(tbl.count);
	uint64_t *offsets = calloc(tbl.count, sizeof(uint64_t));
	if (!offsets) {
		free(tbl.nodes);
		return -ENOMEM;
	}

	bytebuf_t bb = {0};
	rc = bb_append(&bb, BPLIST_MAGIC, BPLIST_MAGIC_LEN);
	if (rc != 0) goto fail;

	for (size_t i = 0; i < tbl.count; i++) {
		const bp_node_t *n = tbl.nodes[i];
		offsets[i] = bb.len;
		switch (n->type) {
		case BP_NULL:
			rc = bb_push_byte(&bb, 0x00);
			break;
		case BP_BOOL:
			rc = bb_push_byte(&bb, n->u.b ? 0x09 : 0x08);
			break;
		case BP_INT: {
			/* Apple bplist00: negative int64 always uses 8-byte (0x13) signed BE */
			if (n->u.i < 0) {
				rc = bb_push_byte(&bb, 0x13);
				if (rc == 0) rc = bb_push_be(&bb, (uint64_t)n->u.i, 8);
			} else {
				uint64_t uv = (uint64_t)n->u.i;
				size_t nb = min_bytes_for_uint(uv);
				uint8_t exp = (nb == 1) ? 0 : (nb == 2) ? 1 : (nb == 4) ? 2 : 3;
				rc = bb_push_byte(&bb, (uint8_t)(0x10u | exp));
				if (rc == 0) rc = bb_push_be(&bb, uv, nb);
			}
			break;
		}
		case BP_REAL: {
			uint64_t bits = 0;
			memcpy(&bits, &n->u.r, sizeof(bits));
			rc = bb_push_byte(&bb, 0x23);
			if (rc == 0) rc = bb_push_be(&bb, bits, 8);
			break;
		}
		case BP_DATE: {
			uint64_t bits = 0;
			memcpy(&bits, &n->u.r, sizeof(bits));
			rc = bb_push_byte(&bb, 0x33);
			if (rc == 0) rc = bb_push_be(&bb, bits, 8);
			break;
		}
		case BP_DATA:
			rc = bb_push_marker_len(&bb, 0x4, n->u.data.len);
			if (rc == 0) rc = bb_append(&bb, n->u.data.bytes, n->u.data.len);
			break;
		case BP_STRING:
			if (is_pure_ascii(n->u.str.utf8, n->u.str.len)) {
				rc = bb_push_marker_len(&bb, 0x5, n->u.str.len);
				if (rc == 0) rc = bb_append(&bb, n->u.str.utf8, n->u.str.len);
			} else {
				uint8_t *u16 = NULL;
				size_t units = 0;
				rc = utf8_to_utf16be(n->u.str.utf8, n->u.str.len, &u16, &units);
				if (rc == 0) {
					rc = bb_push_marker_len(&bb, 0x6, units);
					if (rc == 0) rc = bb_append(&bb, u16, units * 2);
					free(u16);
				}
			}
			break;
		case BP_UID: {
			size_t nb = min_bytes_for_uint(n->u.uid);
			rc = bb_push_byte(&bb, (uint8_t)(0x80u | (nb - 1)));
			if (rc == 0) rc = bb_push_be(&bb, n->u.uid, nb);
			break;
		}
		case BP_ARRAY:
			rc = bb_push_marker_len(&bb, 0xA, n->u.arr.count);
			for (size_t j = 0; rc == 0 && j < n->u.arr.count; j++) {
				rc = bb_push_be(&bb, enc_lookup_ref(&tbl, n->u.arr.items[j]), ref_size);
			}
			break;
		case BP_DICT:
			rc = bb_push_marker_len(&bb, 0xD, n->u.dict.count);
			for (size_t j = 0; rc == 0 && j < n->u.dict.count; j++) {
				rc = bb_push_be(&bb, enc_lookup_ref(&tbl, n->u.dict.entries[j].key), ref_size);
			}
			for (size_t j = 0; rc == 0 && j < n->u.dict.count; j++) {
				rc = bb_push_be(&bb, enc_lookup_ref(&tbl, n->u.dict.entries[j].val), ref_size);
			}
			break;
		}
		if (rc != 0) goto fail;
	}

	uint64_t offset_table_off = bb.len;
	size_t off_size = min_bytes_for_uint(offset_table_off);
	for (size_t i = 0; i < tbl.count; i++) {
		rc = bb_push_be(&bb, offsets[i], off_size);
		if (rc != 0) goto fail;
	}

	uint8_t trailer[BPLIST_TRAILER_SZ];
	memset(trailer, 0, sizeof(trailer));
	trailer[6] = (uint8_t)off_size;
	trailer[7] = (uint8_t)ref_size;
	write_be_uint(trailer + 8, tbl.count, 8);
	write_be_uint(trailer + 16, root_idx, 8);
	write_be_uint(trailer + 24, offset_table_off, 8);
	rc = bb_append(&bb, trailer, sizeof(trailer));
	if (rc != 0) goto fail;

	free(offsets);
	free(tbl.nodes);
	*out_buf = bb.buf;
	*out_len = bb.len;
	return 0;

fail:
	free(bb.buf);
	free(offsets);
	free(tbl.nodes);
	return rc;
}

/* ---------------- Decoder ---------------- */

typedef struct {
	const uint8_t *buf;
	size_t len;
	uint64_t num_objs;
	uint64_t off_table_off;
	uint8_t off_size;
	uint8_t ref_size;
	uint8_t *visiting; /* Cycle guard bitmap */
} dec_ctx_t;

static int dec_read_obj_offset(const dec_ctx_t *ctx, uint64_t idx, uint64_t *out_off) {
	if (idx >= ctx->num_objs) return -EINVAL;
	uint64_t pos = ctx->off_table_off + idx * ctx->off_size;
	if (pos + ctx->off_size > ctx->len - BPLIST_TRAILER_SZ) return -EINVAL;
	uint64_t off = read_be_uint(ctx->buf + pos, ctx->off_size);
	if (off < BPLIST_MAGIC_LEN || off >= ctx->off_table_off) return -EINVAL;
	*out_off = off;
	return 0;
}

static int dec_read_len(const dec_ctx_t *ctx, uint8_t lo, uint64_t *pos, uint64_t *out_len) {
	if (lo < 0x0Fu) {
		*out_len = lo;
		return 0;
	}
	if (*pos >= ctx->off_table_off) return -EINVAL;
	uint8_t marker = ctx->buf[(*pos)++];
	if ((marker & 0xF0u) != 0x10u) return -EINVAL;
	uint8_t exp = marker & 0x0Fu;
	if (exp > 3u) return -EINVAL;
	size_t nbytes = (size_t)1u << exp;
	if (*pos + nbytes > ctx->off_table_off) return -EINVAL;
	*out_len = read_be_uint(ctx->buf + *pos, nbytes);
	*pos += nbytes;
	return 0;
}

static int dec_object(dec_ctx_t *ctx, uint64_t idx, unsigned depth, bp_node_t **out_node) {
	if (depth > BPLIST_MAX_DEPTH) return -ELOOP;
	if (idx >= ctx->num_objs) return -EINVAL;
	if (ctx->visiting[idx]) return -ELOOP;

	uint64_t pos = 0;
	int rc = dec_read_obj_offset(ctx, idx, &pos);
	if (rc != 0) return rc;

	ctx->visiting[idx] = 1;
	uint8_t marker = ctx->buf[pos++];
	uint8_t hi = (marker >> 4) & 0x0Fu;
	uint8_t lo = marker & 0x0Fu;
	bp_node_t *node = NULL;

	switch (hi) {
	case 0x0:
		if (lo == 0x00) node = bp_new_null();
		else if (lo == 0x08) node = bp_new_bool(false);
		else if (lo == 0x09) node = bp_new_bool(true);
		else { rc = -EINVAL; goto done; }
		if (!node) rc = -ENOMEM;
		break;

	case 0x1: {
		if (lo > 4u) { rc = -EINVAL; goto done; }
		size_t nbytes = (size_t)1u << lo;
		if (pos + nbytes > ctx->off_table_off) { rc = -EINVAL; goto done; }
		int64_t val = 0;
		if (nbytes == 16) {
			/* Signed 128-bit integer: accept when upper 64 bits sign-extend low 64 */
			uint64_t hi64 = read_be_uint(ctx->buf + pos, 8);
			uint64_t lo64 = read_be_uint(ctx->buf + pos + 8, 8);
			if (!((hi64 == 0 && (lo64 >> 63) == 0) ||
			      (hi64 == UINT64_MAX && (lo64 >> 63) == 1))) {
				rc = -ERANGE;
				goto done;
			}
			val = (int64_t)lo64;
		} else {
			uint64_t raw = read_be_uint(ctx->buf + pos, nbytes);
			/* Apple bplist00: 1/2/4-byte ints are unsigned; 8-byte is signed int64 */
			val = (int64_t)raw;
		}
		node = bp_new_int(val);
		if (!node) rc = -ENOMEM;
		break;
	}

	case 0x2: {
		if (lo == 2u) {
			if (pos + 4 > ctx->off_table_off) { rc = -EINVAL; goto done; }
			uint32_t bits = (uint32_t)read_be_uint(ctx->buf + pos, 4);
			float fv = 0.0f;
			memcpy(&fv, &bits, sizeof(fv));
			node = bp_new_real((double)fv);
		} else if (lo == 3u) {
			if (pos + 8 > ctx->off_table_off) { rc = -EINVAL; goto done; }
			uint64_t bits = read_be_uint(ctx->buf + pos, 8);
			double dv = 0.0;
			memcpy(&dv, &bits, sizeof(dv));
			node = bp_new_real(dv);
		} else {
			rc = -EINVAL;
			goto done;
		}
		if (!node) rc = -ENOMEM;
		break;
	}

	case 0x3: {
		if (lo != 3u || pos + 8 > ctx->off_table_off) { rc = -EINVAL; goto done; }
		uint64_t bits = read_be_uint(ctx->buf + pos, 8);
		double dv = 0.0;
		memcpy(&dv, &bits, sizeof(dv));
		node = bp_new_date(dv);
		if (!node) rc = -ENOMEM;
		break;
	}

	case 0x4: {
		uint64_t dlen = 0;
		rc = dec_read_len(ctx, lo, &pos, &dlen);
		if (rc != 0 || dlen > ctx->off_table_off - pos) { rc = -EINVAL; goto done; }
		node = bp_new_data(ctx->buf + pos, (size_t)dlen);
		if (!node) rc = -ENOMEM;
		break;
	}

	case 0x5: {
		uint64_t slen = 0;
		rc = dec_read_len(ctx, lo, &pos, &slen);
		if (rc != 0 || slen > ctx->off_table_off - pos) { rc = -EINVAL; goto done; }
		node = bp_new_string((const char *)(ctx->buf + pos), (size_t)slen);
		if (!node) rc = -ENOMEM;
		break;
	}

	case 0x6: {
		uint64_t units = 0;
		rc = dec_read_len(ctx, lo, &pos, &units);
		if (rc != 0 || units > (ctx->off_table_off - pos) / 2) { rc = -EINVAL; goto done; }
		char *utf8 = NULL;
		size_t ulen = 0;
		rc = utf16be_to_utf8(ctx->buf + pos, (size_t)units, &utf8, &ulen);
		if (rc != 0) goto done;
		node = bp_new_string(utf8, ulen);
		free(utf8);
		if (!node) rc = -ENOMEM;
		break;
	}

	case 0x8: {
		size_t nbytes = (size_t)lo + 1u;
		if (nbytes > 8u || pos + nbytes > ctx->off_table_off) { rc = -EINVAL; goto done; }
		node = bp_new_uid(read_be_uint(ctx->buf + pos, nbytes));
		if (!node) rc = -ENOMEM;
		break;
	}

	case 0xA:
	case 0xC: {
		uint64_t cnt = 0;
		rc = dec_read_len(ctx, lo, &pos, &cnt);
		if (rc != 0 || cnt > (ctx->off_table_off - pos) / ctx->ref_size) {
			rc = -EINVAL;
			goto done;
		}
		node = bp_new_array();
		if (!node) { rc = -ENOMEM; goto done; }
		for (uint64_t i = 0; i < cnt; i++) {
			uint64_t ref = read_be_uint(ctx->buf + pos + i * ctx->ref_size, ctx->ref_size);
			bp_node_t *child = NULL;
			rc = dec_object(ctx, ref, depth + 1, &child);
			if (rc != 0 || bp_array_push(node, child) != 0) {
				bp_free(child);
				bp_free(node);
				node = NULL;
				if (rc == 0) rc = -ENOMEM;
				goto done;
			}
		}
		break;
	}

	case 0xD: {
		uint64_t cnt = 0;
		rc = dec_read_len(ctx, lo, &pos, &cnt);
		if (rc != 0 || cnt > (ctx->off_table_off - pos) / (2u * ctx->ref_size)) {
			rc = -EINVAL;
			goto done;
		}
		node = bp_new_dict();
		if (!node) { rc = -ENOMEM; goto done; }
		uint64_t vals_pos = pos + cnt * ctx->ref_size;
		for (uint64_t i = 0; i < cnt; i++) {
			uint64_t kref = read_be_uint(ctx->buf + pos + i * ctx->ref_size, ctx->ref_size);
			uint64_t vref = read_be_uint(ctx->buf + vals_pos + i * ctx->ref_size, ctx->ref_size);
			bp_node_t *k = NULL, *v = NULL;
			rc = dec_object(ctx, kref, depth + 1, &k);
			if (rc == 0) rc = dec_object(ctx, vref, depth + 1, &v);
			if (rc != 0 || !k || k->type != BP_STRING) {
				bp_free(k);
				bp_free(v);
				bp_free(node);
				node = NULL;
				if (rc == 0) rc = -EINVAL;
				goto done;
			}
			rc = bp_dict_set(node, k->u.str.utf8, v);
			bp_free(k);
			if (rc != 0) {
				bp_free(v);
				bp_free(node);
				node = NULL;
				goto done;
			}
		}
		break;
	}

	default:
		rc = -EINVAL;
		goto done;
	}

done:
	ctx->visiting[idx] = 0;
	if (rc == 0) *out_node = node;
	return rc;
}

int bp_decode(const uint8_t *buf, size_t len, bp_node_t **out_root) {
	if (!buf || !out_root) return -EINVAL;
	*out_root = NULL;
	if (len < BPLIST_MAGIC_LEN + BPLIST_TRAILER_SZ) return -EINVAL;
	if (memcmp(buf, BPLIST_MAGIC, BPLIST_MAGIC_LEN) != 0) return -EINVAL;

	const uint8_t *tr = buf + (len - BPLIST_TRAILER_SZ);
	uint8_t off_size = tr[6];
	uint8_t ref_size = tr[7];
	uint64_t num_objs = read_be_uint(tr + 8, 8);
	uint64_t top_obj = read_be_uint(tr + 16, 8);
	uint64_t off_table_off = read_be_uint(tr + 24, 8);

	if ((off_size != 1 && off_size != 2 && off_size != 4 && off_size != 8) ||
	    (ref_size != 1 && ref_size != 2 && ref_size != 4 && ref_size != 8)) {
		return -EINVAL;
	}
	if (num_objs == 0 || num_objs > BPLIST_MAX_OBJS || top_obj >= num_objs) {
		return -EINVAL;
	}
	if (off_table_off < BPLIST_MAGIC_LEN || off_table_off > len - BPLIST_TRAILER_SZ) {
		return -EINVAL;
	}
	uint64_t avail = (len - BPLIST_TRAILER_SZ) - off_table_off;
	if (num_objs > avail / off_size) return -EINVAL;

	dec_ctx_t ctx = {
		.buf = buf,
		.len = len,
		.num_objs = num_objs,
		.off_table_off = off_table_off,
		.off_size = off_size,
		.ref_size = ref_size,
		.visiting = calloc((size_t)num_objs, 1),
	};
	if (!ctx.visiting) return -ENOMEM;

	int rc = dec_object(&ctx, top_obj, 0, out_root);
	free(ctx.visiting);
	return rc;
}
