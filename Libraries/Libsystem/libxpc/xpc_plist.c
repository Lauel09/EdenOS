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
xp_skip_trivia(struct xp_cur *c)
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
		} else if (xp_starts(c, "<?")) {
			c->p += 2;
			while (c->p < c->end && !xp_starts(c, "?>"))
				c->p++;
			if (!xp_starts(c, "?>"))
				return false;
			c->p += 2;
		} else if (xp_starts(c, "<!DOCTYPE")) {
			int brk = 0;
			c->p += 9;
			while (c->p < c->end) {
				if (*c->p == '[')
					brk++;
				else if (*c->p == ']' && brk > 0)
					brk--;
				else if (*c->p == '>' && brk == 0) {
					c->p++;
					break;
				}
				c->p++;
			}
		} else {
			return true;
		}
	}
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
				} else if (elen >= 2 && p[1] == '#') {
					char num[16];
					size_t nlen = elen - 1 < sizeof(num) - 1 ? elen - 1 : sizeof(num) - 1;
					memcpy(num, p + 2, nlen);
					num[nlen] = '\0';
					unsigned long cp = (num[0] == 'x' || num[0] == 'X')
					    ? strtoul(num + 1, NULL, 16)
					    : strtoul(num, NULL, 10);
					if (cp > 0 && cp < 0x80) {
						out[len++] = (char)cp;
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
xp_read_tag_body(struct xp_cur *c, const char *tag, char **out_str, size_t *out_len)
{
	char close_tag[32];
	size_t clen = (size_t)snprintf(close_tag, sizeof(close_tag), "</%s>", tag);
	const char *start = c->p;

	while (c->p < c->end) {
		if (xp_starts(c, "<![CDATA[")) {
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

static xpc_object_t
xp_decode_b64(const char *s, size_t slen)
{
	uint8_t *buf = malloc((slen / 4) * 3 + 4);
	size_t out = 0;
	uint32_t acc = 0;
	int bits = 0;

	if (buf == NULL)
		return NULL;
	for (size_t i = 0; i < slen; i++) {
		unsigned char ch = (unsigned char)s[i];
		if (ch <= ' ' || ch == '=')
			continue;
		int v = xp_b64_val(ch);
		if (v < 0) {
			free(buf);
			return NULL;
		}
		acc = (acc << 6) | (uint32_t)v;
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			buf[out++] = (uint8_t)((acc >> bits) & 0xff);
		}
	}
	xpc_object_t obj = xpc_data_create(buf, out);
	free(buf);
	return obj;
}

static xpc_object_t xp_parse_value(struct xp_cur *c);

static bool
xp_read_open_tag(struct xp_cur *c, char *name, size_t ncap, bool *self_close)
{
	if (!xp_skip_trivia(c) || c->p >= c->end || *c->p != '<')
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
	while (c->p < c->end) {
		char ch = *c->p++;
		if (in_q) {
			if (ch == qc)
				in_q = false;
		} else if (ch == '"' || ch == '\'') {
			in_q = true;
			qc = ch;
		} else if (ch == '/' && c->p < c->end && *c->p == '>') {
			c->p++;
			*self_close = true;
			return true;
		} else if (ch == '>') {
			return true;
		}
	}
	return false;
}

static xpc_object_t
xp_parse_value(struct xp_cur *c)
{
	char tag[32];
	bool self_close = false;

	if (c->depth > 64)
		return NULL;
	if (!xp_read_open_tag(c, tag, sizeof(tag), &self_close))
		return NULL;

	if (strcmp(tag, "true") == 0) {
		if (!self_close && !xp_starts(c, "</true>"))
			return NULL;
		if (!self_close)
			c->p += 7;
		return xpc_bool_create(true);
	}
	if (strcmp(tag, "false") == 0) {
		if (!self_close && !xp_starts(c, "</false>"))
			return NULL;
		if (!self_close)
			c->p += 8;
		return xpc_bool_create(false);
	}
	if (strcmp(tag, "string") == 0) {
		if (self_close)
			return xpc_string_create("");
		char *s = NULL;
		if (!xp_read_tag_body(c, "string", &s, NULL))
			return NULL;
		xpc_object_t obj = xpc_string_create(s);
		free(s);
		return obj;
	}
	if (strcmp(tag, "integer") == 0) {
		if (self_close)
			return NULL;
		char *s = NULL;
		if (!xp_read_tag_body(c, "integer", &s, NULL))
			return NULL;
		char *ep = NULL;
		errno = 0;
		long long v = strtoll(s, &ep, 0);
		xpc_object_t obj = (ep != s && *ep == '\0' && errno == 0) ? xpc_int64_create((int64_t)v) : NULL;
		free(s);
		return obj;
	}
	if (strcmp(tag, "real") == 0) {
		if (self_close)
			return NULL;
		char *s = NULL;
		if (!xp_read_tag_body(c, "real", &s, NULL))
			return NULL;
		char *ep = NULL;
		double d = strtod(s, &ep);
		xpc_object_t obj = (ep != s && *ep == '\0') ? xpc_double_create(d) : NULL;
		free(s);
		return obj;
	}
	if (strcmp(tag, "data") == 0) {
		if (self_close)
			return xpc_data_create("", 0);
		char *s = NULL;
		size_t slen = 0;
		if (!xp_read_tag_body(c, "data", &s, &slen))
			return NULL;
		xpc_object_t obj = xp_decode_b64(s, slen);
		free(s);
		return obj;
	}
	if (strcmp(tag, "date") == 0) {
		if (self_close)
			return NULL;
		char *s = NULL;
		if (!xp_read_tag_body(c, "date", &s, NULL))
			return NULL;
		struct tm tm;
		memset(&tm, 0, sizeof(tm));
		int y = 0, mo = 0, d = 0, h = 0, mi = 0, se = 0;
		xpc_object_t obj = NULL;
		if (sscanf(s, "%d-%d-%dT%d:%d:%dZ", &y, &mo, &d, &h, &mi, &se) == 6) {
			tm.tm_year = y - 1900;
			tm.tm_mon = mo - 1;
			tm.tm_mday = d;
			tm.tm_hour = h;
			tm.tm_min = mi;
			tm.tm_sec = se;
			time_t t = timegm(&tm);
			obj = xpc_date_create((int64_t)t * 1000000000LL);
		}
		free(s);
		return obj;
	}
	if (strcmp(tag, "array") == 0) {
		xpc_object_t arr = xpc_array_create(NULL, 0);
		if (arr == NULL || self_close)
			return arr;
		c->depth++;
		for (;;) {
			if (!xp_skip_trivia(c)) {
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
			if (!xp_skip_trivia(c)) {
				c->depth--;
				xpc_release(dict);
				return NULL;
			}
			if (xp_starts(c, "</dict>")) {
				c->p += 7;
				c->depth--;
				return dict;
			}
			if (!xp_read_open_tag(c, ktag, sizeof(ktag), &kself) || strcmp(ktag, "key") != 0) {
				c->depth--;
				xpc_release(dict);
				return NULL;
			}
			char *key = NULL;
			if (kself) {
				key = calloc(1, 1);
			} else if (!xp_read_tag_body(c, "key", &key, NULL)) {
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

xpc_object_t
xpc_create_from_plist(uint8_t *buf, size_t length)
{
	struct xp_cur c;
	char tag[32];
	bool self_close = false;

	if (buf == NULL || length == 0)
		return NULL;
	if (length >= 8 && memcmp(buf, "bplist00", 8) == 0) {
		EDEN_UNIMPL_LOG("libxpc", xpc_create_from_plist_bplist00);
		return NULL;
	}
	c.p = (const char *)buf;
	c.end = (const char *)buf + length;
	c.depth = 0;
	if ((size_t)(c.end - c.p) >= 3 && (unsigned char)c.p[0] == 0xef &&
	    (unsigned char)c.p[1] == 0xbb && (unsigned char)c.p[2] == 0xbf)
		c.p += 3;
	if (!xp_read_open_tag(&c, tag, sizeof(tag), &self_close) || strcmp(tag, "plist") != 0)
		return NULL;
	if (self_close)
		return NULL;
	xpc_object_t root = xp_parse_value(&c);
	if (root == NULL)
		return NULL;
	if (!xp_skip_trivia(&c) || !xp_starts(&c, "</plist>")) {
		xpc_release(root);
		return NULL;
	}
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
