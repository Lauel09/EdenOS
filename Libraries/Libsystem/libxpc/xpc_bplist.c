/* SPDX-License-Identifier: MPL-2.0 */
/*
 * bplist00 decoding for xpc_create_from_plist.
 *
 * Layout: "bplist00" header, object table, offset table, 32-byte trailer
 * (offset size, object ref size, object count, top object, offset table
 * offset; all big-endian). Objects are typed by a marker byte; counts and
 * lengths of 0xf are followed by an inline int object.
 *
 * Type mapping and failure behavior follow the host libxpc: UID, set and
 * ordset objects fail the whole plist, dates become nanoseconds since
 * 1970, 1/2/4-byte ints zero-extend while 8-byte ints are signed and
 * 16-byte ints keep their low 8 bytes, strings stop at an embedded NUL.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "xpc/xpc.h"
#include "xpc_internal.h"

#define BP_TRAILER_SIZE	32
/* Host probe C162: the host parses 10000 nested containers and fails at
 * 20000; the cap is a stack-safety limit, deeper than any real plist. */
#define BP_MAX_DEPTH	10000
/* 2001-01-01T00:00:00Z in seconds since 1970 */
#define BP_EPOCH_OFFSET	978307200.0
#define BP_NSEC_PER_SEC	1000000000.0

struct bp_reader {
	const uint8_t *buf;
	size_t		table_off;
	size_t		off_size;
	size_t		ref_size;
	uint64_t	num_objects;
};

static uint64_t
bp_be(const uint8_t *p, size_t n)
{
	uint64_t v = 0;

	for (size_t i = 0; i < n; i++)
		v = (v << 8) | p[i];
	return v;
}

static bool
bp_offset(struct bp_reader *r, uint64_t ref, size_t *off)
{
	if (ref >= r->num_objects)
		return false;
	uint64_t o = bp_be(r->buf + r->table_off + ref * r->off_size,
	    r->off_size);
	if (o < 8 || o >= r->table_off)
		return false;
	*off = (size_t)o;
	return true;
}

/*
 * Count or length of a container/data/string object starting at p (after
 * the marker). 0xf means an inline int object follows. Returns the number
 * of bytes consumed after the marker in *skip.
 */
static bool
bp_count(struct bp_reader *r, const uint8_t *p, uint64_t low, uint64_t *count,
    size_t *skip)
{
	size_t end = r->table_off;

	if (low != 0xf) {
		*count = low;
		*skip = 0;
		return true;
	}
	if ((size_t)(r->buf + end - p) < 2)
		return false;
	if ((p[0] & 0xf0) != 0x10)
		return false;
	size_t n = (size_t)1 << (p[0] & 0xf);
	if (n > 8 || (size_t)(r->buf + end - p) < 1 + n)
		return false;
	*count = bp_be(p + 1, n);
	*skip = 1 + n;
	return true;
}

static bool
bp_remaining(struct bp_reader *r, const uint8_t *p, uint64_t need)
{
	return need <= (uint64_t)(r->buf + r->table_off - p);
}

static xpc_object_t
bp_object(struct bp_reader *r, uint64_t ref, int depth);

static xpc_object_t
bp_array(struct bp_reader *r, uint64_t count, const uint8_t *p, int depth)
{
	if (count > (uint64_t)(r->buf + r->table_off - p) / r->ref_size)
		return NULL;
	xpc_object_t array = xpc_array_create(NULL, 0);

	for (uint64_t i = 0; i < count; i++) {
		xpc_object_t v = bp_object(r,
		    bp_be(p + i * r->ref_size, r->ref_size), depth + 1);
		if (v == NULL) {
			xpc_release(array);
			return NULL;
		}
		xpc_array_append_value(array, v);
		xpc_release(v);
	}
	return array;
}

static xpc_object_t
bp_dict(struct bp_reader *r, uint64_t count, const uint8_t *p, int depth)
{
	if (count > (uint64_t)(r->buf + r->table_off - p) / (2 * r->ref_size))
		return NULL;
	xpc_object_t dict = xpc_dictionary_create(NULL, NULL, 0);
	const uint8_t *keys = p;
	const uint8_t *vals = p + count * r->ref_size;

	for (uint64_t i = 0; i < count; i++) {
		xpc_object_t key = bp_object(r,
		    bp_be(keys + i * r->ref_size, r->ref_size), depth + 1);
		if (key == NULL || xpc_get_type(key) != XPC_TYPE_STRING) {
			if (key != NULL)
				xpc_release(key);
			xpc_release(dict);
			return NULL;
		}
		const char *ks = xpc_string_get_string_ptr(key);
		xpc_object_t v = bp_object(r,
		    bp_be(vals + i * r->ref_size, r->ref_size), depth + 1);
		if (v == NULL) {
			xpc_release(key);
			xpc_release(dict);
			return NULL;
		}
		/* Host probe C162: a repeated key keeps the last value. */
		xpc_dictionary_set_value(dict, ks, v);
		xpc_release(key);
		xpc_release(v);
	}
	return dict;
}

/* UTF-16BE to UTF-8; unpaired surrogates fail like the host */
static xpc_object_t
bp_utf16_string(const uint8_t *p, uint64_t nchars)
{
	char *s = malloc((size_t)nchars * 3 + 1);
	if (s == NULL)
		return NULL;
	char *o = s;

	/* Host probe C162: leading UTF-16 BOM units are stripped; a leading
	 * byte-swapped BOM (U+FFFE) is rejected. */
	uint64_t i = 0;
	while (i < nchars &&
	    (((uint32_t)p[2 * i] << 8) | p[2 * i + 1]) == 0xfeff)
		i++;
	if (i < nchars &&
	    (((uint32_t)p[2 * i] << 8) | p[2 * i + 1]) == 0xfffe)
		goto bad;

	for (; i < nchars; i++) {
		uint32_t c = ((uint32_t)p[2 * i] << 8) | p[2 * i + 1];
		if (c >= 0xd800 && c <= 0xdbff) {
			if (i + 1 >= nchars)
				goto bad;
			uint32_t c2 = ((uint32_t)p[2 * i + 2] << 8) |
			    p[2 * i + 3];
			if (c2 < 0xdc00 || c2 > 0xdfff)
				goto bad;
			i++;
			uint32_t cp = 0x10000 + ((c - 0xd800) << 10) +
			    (c2 - 0xdc00);
			*o++ = (char)(0xf0 | (cp >> 18));
			*o++ = (char)(0x80 | ((cp >> 12) & 0x3f));
			*o++ = (char)(0x80 | ((cp >> 6) & 0x3f));
			*o++ = (char)(0x80 | (cp & 0x3f));
		} else if (c >= 0xdc00 && c <= 0xdfff) {
			goto bad;
		} else if (c < 0x80) {
			*o++ = (char)c;
		} else if (c < 0x800) {
			*o++ = (char)(0xc0 | (c >> 6));
			*o++ = (char)(0x80 | (c & 0x3f));
		} else {
			*o++ = (char)(0xe0 | (c >> 12));
			*o++ = (char)(0x80 | ((c >> 6) & 0x3f));
			*o++ = (char)(0x80 | (c & 0x3f));
		}
	}
	*o = 0;
	xpc_object_t obj = xpc_string_create(s);
	free(s);
	return obj;
bad:
	free(s);
	return NULL;
}

static xpc_object_t
bp_object(struct bp_reader *r, uint64_t ref, int depth)
{
	size_t off;

	if (depth > BP_MAX_DEPTH || !bp_offset(r, ref, &off))
		return NULL;
	const uint8_t *p = r->buf + off;
	if (p >= r->buf + r->table_off)
		return NULL;
	uint8_t marker = *p++;
	uint8_t hi = marker >> 4;
	uint8_t lo = marker & 0xf;
	uint64_t count;
	size_t skip;

	switch (hi) {
	case 0x0:
		if (marker == 0x00)
			return xpc_null_create();
		if (marker == 0x08)
			return xpc_bool_create(false);
		if (marker == 0x09)
			return xpc_bool_create(true);
		return NULL;
	case 0x1: {
		size_t n = (size_t)1 << lo;
		if (lo > 4 || !bp_remaining(r, p, n))
			return NULL;
		/* short ints zero-extend, 8- and 16-byte ones keep the low 8 */
		uint64_t v = n >= 8 ? bp_be(p + n - 8, 8) : bp_be(p, n);
		return xpc_int64_create((int64_t)v);
	}
	case 0x2: {
		if (lo == 2) {
			if (!bp_remaining(r, p, 4))
				return NULL;
			uint32_t bits = (uint32_t)bp_be(p, 4);
			float f;
			memcpy(&f, &bits, sizeof(f));
			return xpc_double_create(f);
		}
		if (lo == 3) {
			if (!bp_remaining(r, p, 8))
				return NULL;
			uint64_t bits = bp_be(p, 8);
			double d;
			memcpy(&d, &bits, sizeof(d));
			return xpc_double_create(d);
		}
		return NULL;
	}
	case 0x3: {
		if (marker != 0x33 || !bp_remaining(r, p, 8))
			return NULL;
		uint64_t bits = bp_be(p, 8);
		double secs;
		memcpy(&secs, &bits, sizeof(secs));
		return xpc_date_create((int64_t)((secs + BP_EPOCH_OFFSET) *
		    BP_NSEC_PER_SEC));
	}
	case 0x4:
	case 0x5:
	case 0x6: {
		if (!bp_count(r, p, lo, &count, &skip))
			return NULL;
		p += skip;
		if (hi == 0x6) {
			if (count > UINT64_MAX / 2 ||
			    !bp_remaining(r, p, count * 2))
				return NULL;
			return bp_utf16_string(p, count);
		}
		if (!bp_remaining(r, p, count))
			return NULL;
		if (hi == 0x4)
			return xpc_data_create(p, (size_t)count);
		char *s = malloc((size_t)count + 1);
		if (s == NULL)
			return NULL;
		memcpy(s, p, (size_t)count);
		s[count] = 0;
		xpc_object_t obj = xpc_string_create(s);
		free(s);
		return obj;
	}
	case 0x8:
		/* UID objects have no xpc representation */
		return NULL;
	case 0xa:
		if (!bp_count(r, p, lo, &count, &skip))
			return NULL;
		return bp_array(r, count, p + skip, depth);
	case 0xd:
		if (!bp_count(r, p, lo, &count, &skip))
			return NULL;
		return bp_dict(r, count, p + skip, depth);
	default:
		/* set, ordset and the reserved markers */
		return NULL;
	}
}

xpc_object_t
xpc_create_from_bplist(const uint8_t *buf, size_t length)
{
	if (length < 8 + BP_TRAILER_SIZE + 1)
		return NULL;
	const uint8_t *t = buf + length - BP_TRAILER_SIZE;
	size_t off_size = t[6];
	size_t ref_size = t[7];
	uint64_t num = bp_be(t + 8, 8);
	uint64_t top = bp_be(t + 16, 8);
	uint64_t table = bp_be(t + 24, 8);

	if (off_size < 1 || off_size > 8 || ref_size < 1 || ref_size > 8)
		return NULL;
	if (num == 0 || top >= num)
		return NULL;
	if (table < 8 || table > length - BP_TRAILER_SIZE)
		return NULL;
	if (num > (length - BP_TRAILER_SIZE - table) / off_size)
		return NULL;

	struct bp_reader r = {
		.buf = buf,
		.table_off = (size_t)table,
		.off_size = off_size,
		.ref_size = ref_size,
		.num_objects = num,
	};
	return bp_object(&r, top, 0);
}
