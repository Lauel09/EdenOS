/* SPDX-License-Identifier: MPL-2.0 */
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "xpc/xpc.h"
#include "xpc/launchd.h"
#include "xpc_internal.h"
#include "../eden_unimpl.h"

void *xpc_create_from_plist_with_string_cache(const void *buf, size_t length,
    uint64_t flags, void *cache);

struct xp_cur {
	const char *p;
	const char *end;
	int depth;
};

static void
xp_skip_ws(struct xp_cur *c)
{
	while (c->p < c->end && ((unsigned char)*c->p <= ' '))
		c->p++;
}

static bool
xp_starts(const struct xp_cur *c, const char *s)
{
	size_t n = strlen(s);
	return (size_t)(c->end - c->p) >= n && memcmp(c->p, s, n) == 0;
}

static bool
xp_skip_trivia(struct xp_cur *c, bool allow_pi)
{
	for (;;) {
		xp_skip_ws(c);
		if (xp_starts(c, "<!--")) {
			c->p += 4;
			while (c->p < c->end && !xp_starts(c, "-->"))
				c->p++;
			if (!xp_starts(c, "-->"))
				return false;
			c->p += 3;
		} else if (allow_pi && xp_starts(c, "<?")) {
			c->p += 2;
			while (c->p < c->end && !xp_starts(c, "?>"))
				c->p++;
			if (!xp_starts(c, "?>"))
				return false;
			c->p += 2;
		} else if (xp_starts(c, "<!DOCTYPE")) {
			c->p += 9;
			while (c->p < c->end) {
				if (*c->p++ == '>')
					break;
			}
		} else {
			return true;
		}
	}
}

/*
 * Encodes one code point; matches the host's encoder, which handles up to
 * 0x1FFFFF (4-byte form) and appends nothing above that.
 */
static size_t
xp_utf8_encode(uint32_t cp, char *out)
{
	if (cp < 0x80) {
		out[0] = (char)cp;
		return 1;
	}
	if (cp < 0x800) {
		out[0] = (char)(0xc0 | (cp >> 6));
		out[1] = (char)(0x80 | (cp & 0x3f));
		return 2;
	}
	if (cp < 0x10000) {
		out[0] = (char)(0xe0 | (cp >> 12));
		out[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
		out[2] = (char)(0x80 | (cp & 0x3f));
		return 3;
	}
	if (cp <= 0x1fffff) {
		out[0] = (char)(0xf0 | (cp >> 18));
		out[1] = (char)(0x80 | ((cp >> 12) & 0x3f));
		out[2] = (char)(0x80 | ((cp >> 6) & 0x3f));
		out[3] = (char)(0x80 | (cp & 0x3f));
		return 4;
	}
	return 0;
}

/*
 * Numeric character reference, matching the host decoder: digits are their
 * value, hex letters map to 0-5 (A-F -> c-'A', an Apple quirk the host
 * probe pins), anything else contributes 0.
 */
static uint32_t
xp_numeric_ref(const char *s, const char *e, bool hex)
{
	uint32_t v = 0;

	for (const char *q = s; q < e; q++) {
		unsigned d = 0;
		if (*q >= '0' && *q <= '9') {
			d = (unsigned)(*q - '0');
		} else if (hex) {
			char u = (char)toupper((unsigned char)*q);
			if (u >= 'A' && u <= 'F')
				d = (unsigned)(u - 'A');
		}
		v = v * (hex ? 16 : 10) + d;
	}
	return v;
}

static char *
xp_decode_text(const char *start, const char *end, size_t *out_len)
{
	size_t cap = (size_t)(end - start) + 1;
	char *out = malloc(cap);
	size_t len = 0;

	if (out == NULL)
		return NULL;
	const char *p = start;
	while (p < end) {
		if ((size_t)(end - p) >= 9 && memcmp(p, "<![CDATA[", 9) == 0) {
			p += 9;
			while ((size_t)(end - p) >= 3 && memcmp(p, "]]>", 3) != 0)
				out[len++] = *p++;
			if ((size_t)(end - p) >= 3)
				p += 3;
			continue;
		}
		if (*p == '&') {
			const char *semi = NULL;
			for (const char *q = p + 1; q < end; q++) {
				if (*q == ';') {
					semi = q;
					break;
				}
			}
			if (semi != NULL) {
				size_t elen = (size_t)(semi - (p + 1));
				if (elen == 3 && memcmp(p + 1, "amp", 3) == 0) {
					out[len++] = '&'; p = semi + 1; continue;
				} else if (elen == 2 && memcmp(p + 1, "lt", 2) == 0) {
					out[len++] = '<'; p = semi + 1; continue;
				} else if (elen == 2 && memcmp(p + 1, "gt", 2) == 0) {
					out[len++] = '>'; p = semi + 1; continue;
				} else if (elen == 4 && memcmp(p + 1, "quot", 4) == 0) {
					out[len++] = '"'; p = semi + 1; continue;
				} else if (elen == 4 && memcmp(p + 1, "apos", 4) == 0) {
					out[len++] = '\''; p = semi + 1; continue;
				} else if (elen >= 1 && p[1] == '#') {
					bool hex = elen >= 2 && (p[2] == 'x' || p[2] == 'X');
					const char *ds = p + (hex ? 3 : 2);
					if (ds < semi) {
						uint32_t cp = xp_numeric_ref(ds, semi, hex);
						len += xp_utf8_encode(cp, out + len);
						p = semi + 1;
						continue;
					}
				}
			}
		}
		out[len++] = *p++;
	}
	out[len] = '\0';
	if (out_len != NULL)
		*out_len = len;
	return out;
}

static bool
xp_read_tag_body(struct xp_cur *c, const char *tag, bool cdata, char **out_str,
    size_t *out_len)
{
	char close_tag[32];
	size_t clen = (size_t)snprintf(close_tag, sizeof(close_tag), "</%s>", tag);
	const char *start = c->p;

	while (c->p < c->end) {
		if (cdata && xp_starts(c, "<![CDATA[")) {
			c->p += 9;
			while (c->p < c->end && !xp_starts(c, "]]>"))
				c->p++;
			if (!xp_starts(c, "]]>"))
				return false;
			c->p += 3;
			continue;
		}
		if (xp_starts(c, close_tag)) {
			*out_str = xp_decode_text(start, c->p, out_len);
			c->p += clen;
			return *out_str != NULL;
		}
		if (*c->p == '<')
			return false;
		c->p++;
	}
	return false;
}

static int
xp_b64_val(unsigned char ch)
{
	if (ch >= 'A' && ch <= 'Z') return ch - 'A';
	if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
	if (ch >= '0' && ch <= '9') return ch - '0' + 52;
	if (ch == '+') return 62;
	if (ch == '/') return 63;
	return -1;
}

/*
 * Base64 as the host decoder does it: whitespace is skipped, '=' pads a
 * quad, only complete quads produce bytes (a trailing partial quad is
 * dropped), and a non-base64 character fails the whole <data>.
 */
static xpc_object_t
xp_decode_b64(const char *s, size_t slen)
{
	uint8_t *buf = malloc((slen / 4) * 3 + 4);
	size_t out = 0;
	unsigned quad[4];
	int nq = 0, pad = 0, total_pad = 0;

	if (buf == NULL)
		return NULL;
	for (size_t i = 0; i < slen; i++) {
		unsigned char ch = (unsigned char)s[i];
		if (ch <= ' ')
			continue;
		if (ch == '=') {
			quad[nq++] = 0;
			pad++;
			total_pad++;
		} else {
			int v = xp_b64_val(ch);
			if (v < 0) {
				free(buf);
				return NULL;
			}
			quad[nq++] = (unsigned)v;
		}
		if (nq == 4) {
			unsigned v = (quad[0] << 18) | (quad[1] << 12) |
			    (quad[2] << 6) | quad[3];
			buf[out++] = (uint8_t)(v >> 16);
			if (pad < 2)
				buf[out++] = (uint8_t)(v >> 8);
			if (pad < 1)
				buf[out++] = (uint8_t)v;
			nq = 0;
			pad = 0;
		}
	}
	/* Host probe C260: more than two padding characters yields empty
	 * data. */
	if (total_pad > 2)
		out = 0;
	xpc_object_t obj = xpc_data_create(buf, out);
	free(buf);
	return obj;
}

static int
xp_two_digits(const char **pp, int *out)
{
	const char *p = *pp;
	int v = 0, n = 0;

	while (n < 2 && *p >= '0' && *p <= '9') {
		v = v * 10 + (*p - '0');
		p++;
		n++;
	}
	if (n == 0)
		return 0;
	*pp = p;
	*out = v;
	return 1;
}

/*
 * Days since 1970-01-01 of the proleptic Gregorian date (mathematically
 * normalized, so day 0 or Feb 30 roll like the host's CF calendar does).
 */
static int64_t
xp_days_from_civil(int64_t y, unsigned m, unsigned d)
{
	y -= m <= 2;
	int64_t era = (y >= 0 ? y : y - 399) / 400;
	unsigned yoe = (unsigned)(y - era * 400);
	unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + (int64_t)doe - 719468;
}

/*
 * <date> as the host parses it: optional '-' and up to 4 year digits, then
 * 1-2 digit fields; range checks on month (1-12), day (0-31), hour (0-23),
 * minute (0-59), second (0-60); anything after the 'Z' is ignored; a value
 * that does not fit in int64 nanoseconds becomes the epoch date.
 */
static xpc_object_t
xp_parse_date(const char *s)
{
	const char *p = s;
	int year = 0, month, day, hour, minute, second;
	int nd = 0;
	bool neg = false;

	if (*p == '-') {
		neg = true;
		p++;
	}
	while (*p >= '0' && *p <= '9' && nd < 4) {
		year = year * 10 + (*p - '0');
		p++;
		nd++;
	}
	if (nd == 0 || *p++ != '-')
		return NULL;
	if (!xp_two_digits(&p, &month) || *p++ != '-')
		return NULL;
	if (!xp_two_digits(&p, &day) || *p++ != 'T')
		return NULL;
	if (!xp_two_digits(&p, &hour) || *p++ != ':')
		return NULL;
	if (!xp_two_digits(&p, &minute) || *p++ != ':')
		return NULL;
	if (!xp_two_digits(&p, &second) || *p != 'Z')
		return NULL;
	if (neg)
		year = -year;
	if (month < 1 || month > 12)
		return NULL;
	if (day < 0 || day > 31)
		return NULL;
	if (hour < 0 || hour > 23)
		return NULL;
	if (minute < 0 || minute > 59)
		return NULL;
	if (second < 0 || second > 60)
		return NULL;

	int64_t days = xp_days_from_civil(year, (unsigned)month, 1) + day - 1;
	int64_t t = days * 86400 + hour * 3600 + minute * 60 + second;
	if (t < -9223372036LL || t > 9223372036LL)
		return xpc_date_create(0);
	return xpc_date_create(t * 1000000000LL);
}

static xpc_object_t xp_parse_value(struct xp_cur *c);

static bool
xp_read_open_tag(struct xp_cur *c, char *name, size_t ncap, bool *self_close,
    bool *had_attr)
{
	if (!xp_skip_trivia(c, false) || c->p >= c->end || *c->p != '<')
		return false;
	c->p++;
	if (c->p >= c->end || *c->p == '/')
		return false;
	size_t n = 0;
	while (c->p < c->end && *c->p != '>' && *c->p != '/' && (unsigned char)*c->p > ' ') {
		if (n + 1 >= ncap)
			return false;
		name[n++] = *c->p++;
	}
	name[n] = '\0';
	if (n == 0)
		return false;
	bool in_q = false;
	char qc = 0;
	*self_close = false;
	*had_attr = false;
	while (c->p < c->end) {
		char ch = *c->p++;
		if (in_q) {
			if (ch == qc)
				in_q = false;
			continue;
		}
		if (ch == '"' || ch == '\'') {
			in_q = true;
			qc = ch;
			continue;
		}
		if (ch == '/' && c->p < c->end && *c->p == '>') {
			c->p++;
			*self_close = true;
			return true;
		}
		if (ch == '>')
			return true;
		if (ch > ' ')
			*had_attr = true;
	}
	return false;
}

static xpc_object_t
xp_parse_value(struct xp_cur *c)
{
	char tag[32];
	bool self_close = false;
	bool had_attr = false;

	/* Host probe C162: 4096 nested containers parse, 4500 do not. */
	if (c->depth > 4096)
		return NULL;
	if (!xp_read_open_tag(c, tag, sizeof(tag), &self_close, &had_attr))
		return NULL;
	/* Host probe C260: attributes are rejected on scalar tags, accepted on
	 * <plist>, <array> and <dict>. */
	if (had_attr && (strcmp(tag, "true") == 0 || strcmp(tag, "false") == 0 ||
	    strcmp(tag, "string") == 0 || strcmp(tag, "integer") == 0 ||
	    strcmp(tag, "real") == 0 || strcmp(tag, "data") == 0 ||
	    strcmp(tag, "date") == 0))
		return NULL;

	if (strcmp(tag, "true") == 0) {
		/* The host accepts only the self-closing form. */
		if (!self_close)
			return NULL;
		return xpc_bool_create(true);
	}
	if (strcmp(tag, "false") == 0) {
		if (!self_close)
			return NULL;
		return xpc_bool_create(false);
	}
	if (strcmp(tag, "string") == 0) {
		if (self_close)
			return xpc_string_create("");
		char *s = NULL;
		if (!xp_read_tag_body(c, "string", true, &s, NULL))
			return NULL;
		xpc_object_t obj = xpc_string_create(s);
		free(s);
		return obj;
	}
	if (strcmp(tag, "integer") == 0) {
		if (self_close)
			return NULL;
		char *s = NULL;
		if (!xp_read_tag_body(c, "integer", true, &s, NULL))
			return NULL;
		/* The host uses a plain base-10 scan: "0x1f" -> 0, "4x" -> 4,
		 * overflow saturates, and no characters at all -> 0. */
		xpc_object_t obj = xpc_int64_create((int64_t)strtoll(s, NULL, 10));
		free(s);
		return obj;
	}
	if (strcmp(tag, "real") == 0) {
		if (self_close)
			return NULL;
		char *s = NULL;
		if (!xp_read_tag_body(c, "real", true, &s, NULL))
			return NULL;
		xpc_object_t obj = xpc_double_create(strtod(s, NULL));
		free(s);
		return obj;
	}
	if (strcmp(tag, "data") == 0) {
		/* The host rejects the self-closing form; empty <data></data>
		 * is an empty data object. */
		if (self_close)
			return NULL;
		char *s = NULL;
		size_t slen = 0;
		if (!xp_read_tag_body(c, "data", true, &s, &slen))
			return NULL;
		xpc_object_t obj = xp_decode_b64(s, slen);
		free(s);
		return obj;
	}
	if (strcmp(tag, "date") == 0) {
		if (self_close)
			return NULL;
		char *s = NULL;
		if (!xp_read_tag_body(c, "date", true, &s, NULL))
			return NULL;
		xpc_object_t obj = xp_parse_date(s);
		free(s);
		return obj;
	}
	if (strcmp(tag, "array") == 0) {
		xpc_object_t arr = xpc_array_create(NULL, 0);
		if (arr == NULL || self_close)
			return arr;
		c->depth++;
		for (;;) {
			if (!xp_skip_trivia(c, false)) {
				c->depth--;
				xpc_release(arr);
				return NULL;
			}
			if (xp_starts(c, "</array>")) {
				c->p += 8;
				c->depth--;
				return arr;
			}
			xpc_object_t item = xp_parse_value(c);
			if (item == NULL) {
				c->depth--;
				xpc_release(arr);
				return NULL;
			}
			xpc_array_append_value(arr, item);
			xpc_release(item);
		}
	}
	if (strcmp(tag, "dict") == 0) {
		xpc_object_t dict = xpc_dictionary_create(NULL, NULL, 0);
		if (dict == NULL || self_close)
			return dict;
		c->depth++;
		for (;;) {
			char ktag[32];
			bool kself = false;
			bool kattr = false;
			if (!xp_skip_trivia(c, false)) {
				c->depth--;
				xpc_release(dict);
				return NULL;
			}
			if (xp_starts(c, "</dict>")) {
				c->p += 7;
				c->depth--;
				return dict;
			}
			if (!xp_read_open_tag(c, ktag, sizeof(ktag), &kself,
			    &kattr) || strcmp(ktag, "key") != 0 || kself) {
				c->depth--;
				xpc_release(dict);
				return NULL;
			}
			char *key = NULL;
			if (!xp_read_tag_body(c, "key", false, &key, NULL)) {
				c->depth--;
				xpc_release(dict);
				return NULL;
			}
			xpc_object_t val = xp_parse_value(c);
			if (key == NULL || val == NULL) {
				free(key);
				if (val != NULL)
					xpc_release(val);
				c->depth--;
				xpc_release(dict);
				return NULL;
			}
			xpc_dictionary_set_value(dict, key, val);
			free(key);
			xpc_release(val);
		}
	}
	return NULL;
}

/*
 * UTF-16 XML plists: the host accepts a BOM-marked UTF-16LE/BE document.
 * Surrogate pairs become one 4-byte sequence; an unpaired surrogate is
 * replaced with U+FFFD (not host-pinned).
 */
static char *
xp_utf16_to_utf8(const uint8_t *buf, size_t length, size_t *out_len)
{
	bool le = buf[0] == 0xff;
	size_t n = (length - 2) / 2;
	char *out = malloc(length * 2 + 1);
	size_t o = 0;

	if (out == NULL)
		return NULL;
	for (size_t i = 0; i < n; i++) {
		const uint8_t *q = buf + 2 + 2 * i;
		uint16_t u = le ? (uint16_t)(q[0] | (q[1] << 8))
		    : (uint16_t)((q[0] << 8) | q[1]);
		uint32_t cp = u;
		if (u >= 0xd800 && u <= 0xdbff && i + 1 < n) {
			const uint8_t *r = q + 2;
			uint16_t u2 = le ? (uint16_t)(r[0] | (r[1] << 8))
			    : (uint16_t)((r[0] << 8) | r[1]);
			if (u2 >= 0xdc00 && u2 <= 0xdfff) {
				cp = 0x10000 + ((uint32_t)(u - 0xd800) << 10) +
				    (u2 - 0xdc00);
				i++;
			} else {
				cp = 0xfffd;
			}
		} else if (u >= 0xd800 && u <= 0xdfff) {
			cp = 0xfffd;
		}
		o += xp_utf8_encode(cp, out + o);
	}
	out[o] = '\0';
	*out_len = o;
	return out;
}

xpc_object_t
xpc_create_from_plist(uint8_t *buf, size_t length)
{
	struct xp_cur c;
	char tag[32];
	bool self_close = false;
	char *utf8 = NULL;

	if (buf == NULL || length == 0)
		return NULL;
	/* The host checks only the "bplist0" version prefix: bplist01..0X
	 * parse, bplist10 and later do not (host probe C162). */
	if (length >= 8 && memcmp(buf, "bplist0", 7) == 0)
		return xpc_create_from_bplist(buf, length);
	if (length >= 2 && ((buf[0] == 0xff && buf[1] == 0xfe) ||
	    (buf[0] == 0xfe && buf[1] == 0xff))) {
		size_t n = 0;
		utf8 = xp_utf16_to_utf8(buf, length, &n);
		if (utf8 == NULL)
			return NULL;
		buf = (uint8_t *)utf8;
		length = n;
	}
	c.p = (const char *)buf;
	c.end = (const char *)buf + length;
	c.depth = 0;
	if (!xp_skip_trivia(&c, true)) {
		free(utf8);
		return NULL;
	}
	if ((size_t)(c.end - c.p) >= 3 && (unsigned char)c.p[0] == 0xef &&
	    (unsigned char)c.p[1] == 0xbb && (unsigned char)c.p[2] == 0xbf)
		c.p += 3;
	bool attr = false;
	if (!xp_read_open_tag(&c, tag, sizeof(tag), &self_close, &attr) ||
	    strcmp(tag, "plist") != 0) {
		free(utf8);
		return NULL;
	}
	if (self_close) {
		free(utf8);
		return NULL;
	}
	/* Host probe C162: values are parsed until </plist> and the last one
	 * wins (<true/><false/> -> false); bytes after </plist> are ignored
	 * (trailing junk, NUL, whitespace, comment or PI are accepted). */
	xpc_object_t root = NULL;
	for (;;) {
		if (!xp_skip_trivia(&c, false)) {
			free(utf8);
			if (root != NULL)
				xpc_release(root);
			return NULL;
		}
		if (xp_starts(&c, "</plist>")) {
			c.p += 8;
			break;
		}
		xpc_object_t v = xp_parse_value(&c);
		if (v == NULL) {
			free(utf8);
			if (root != NULL)
				xpc_release(root);
			return NULL;
		}
		if (root != NULL)
			xpc_release(root);
		root = v;
	}
	free(utf8);
	return root;
}

void *
xpc_create_from_plist_with_string_cache(const void *buf, size_t length,
    uint64_t flags, void *cache)
{
	(void)flags;
	(void)cache;
	return xpc_create_from_plist((uint8_t *)(uintptr_t)buf, length);
}
