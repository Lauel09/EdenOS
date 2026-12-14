/* SPDX-License-Identifier: MPL-2.0 */
/*
 * libsystem_featureflags - the _os_feature_enabled_* SPI.
 *
 * ABI: SDK tbd (all versions): install name
 *   /usr/lib/system/libsystem_featureflags.dylib (current 101, 97 in
 *   15.x), exports __os_feature_enabled_impl and
 *   __os_feature_enabled_simple_impl; no header and no data exports.
 *
 * Host-probed semantics (tools/tests/C72-probe.c): a feature is a
 * top-level key of the domain plist under
 * /Library/Preferences/FeatureFlags/Domain/, then
 * /System/Library/FeatureFlags/Domain/.  A dict value is enabled
 * unless its immediate "Enabled" key is <false/>; bare <true/> is
 * enabled, <false/> or any non-dict scalar value is not; an absent
 * or case-mismatched domain/feature, an empty name, or a '/' in the
 * domain is disabled;
 * the simple entry point ignores its status argument.  NULL domain
 * or feature faults with SIGSEGV and no message, like the host.
 * Binary-plist domains are unprobed and logged via EDEN_UNIMPL_LOG.
 */
#define _DARWIN_C_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../eden_unimpl.h"

#define FF_LOCAL "/Library/Preferences/FeatureFlags/Domain/%s.plist"
#define FF_SYSTEM "/System/Library/FeatureFlags/Domain/%s.plist"
#define FF_LOCAL_DIR "/Library/Preferences/FeatureFlags/Domain"
#define FF_SYSTEM_DIR "/System/Library/FeatureFlags/Domain"

/* Host domain names are case-exact even on a case-insensitive volume. */
static int
exact_present(const char *dir, const char *domain)
{
	char *name = malloc(strlen(domain) + 7);
	if (name == NULL)
		return 0;
	sprintf(name, "%s.plist", domain);
	DIR *d = opendir(dir);
	if (d == NULL) {
		free(name);
		return 0;
	}
	int found = 0;
	struct dirent *e;
	while ((e = readdir(d)) != NULL) {
		if (strcmp(e->d_name, name) == 0) {
			found = 1;
			break;
		}
	}
	closedir(d);
	free(name);
	return found;
}

static char *
read_plist(const char *domain, int local)
{
	if (!exact_present(local ? FF_LOCAL_DIR : FF_SYSTEM_DIR, domain))
		return NULL;
	char path[1024];
	int n = snprintf(path, sizeof(path), local ? FF_LOCAL : FF_SYSTEM, domain);
	if (n <= 0 || (size_t)n >= sizeof(path))
		return NULL;
	int fd = open(path, O_RDONLY);
	if (fd < 0)
		return NULL;
	struct stat sb;
	if (fstat(fd, &sb) != 0 || sb.st_size <= 0 || sb.st_size > (1 << 22)) {
		close(fd);
		return NULL;
	}
	char *buf = malloc((size_t)sb.st_size + 1);
	if (buf == NULL) {
		close(fd);
		return NULL;
	}
	ssize_t got = read(fd, buf, (size_t)sb.st_size);
	close(fd);
	if (got <= 0) {
		free(buf);
		return NULL;
	}
	buf[got] = '\0';
	if (got >= 8 && memcmp(buf, "bplist00", 8) == 0) {
		EDEN_UNIMPL_LOG("libsystem_featureflags", binary_plist);
		free(buf);
		return NULL;
	}
	return buf;
}

typedef struct {
	const char *p;
	const char *end;
} cur_t;

enum { TAG_NONE = 0, TAG_OPEN = 1, TAG_SELF = 2, TAG_BAD = -1 };

static void
skip_ws(cur_t *c)
{
	while (c->p < c->end && isspace((unsigned char)*c->p))
		c->p++;
}

static int
starts_with(cur_t *c, const char *lit)
{
	size_t n = strlen(lit);
	return (size_t)(c->end - c->p) >= n && memcmp(c->p, lit, n) == 0;
}

static void
skip_misc(cur_t *c)
{
	for (;;) {
		skip_ws(c);
		if (starts_with(c, "<?")) {
			const char *e = strstr(c->p, "?>");
			if (e == NULL || e + 2 > c->end) {
				c->p = c->end;
				return;
			}
			c->p = e + 2;
		} else if (starts_with(c, "<!--")) {
			const char *e = strstr(c->p, "-->");
			if (e == NULL || e + 3 > c->end) {
				c->p = c->end;
				return;
			}
			c->p = e + 3;
		} else if (starts_with(c, "<!")) {
			const char *e = memchr(c->p, '>', (size_t)(c->end - c->p));
			c->p = e ? e + 1 : c->end;
		} else {
			return;
		}
	}
}

static int
open_tag(cur_t *c, const char *name)
{
	size_t n = strlen(name);
	if ((size_t)(c->end - c->p) < n + 2)
		return TAG_NONE;
	if (c->p[0] != '<' || c->p[1] == '/' || memcmp(c->p + 1, name, n) != 0)
		return TAG_NONE;
	const char *a = c->p + 1 + n;
	if (!(*a == '>' || *a == '/' || isspace((unsigned char)*a)))
		return TAG_NONE;
	const char *gt = memchr(a, '>', (size_t)(c->end - a));
	if (gt == NULL)
		return TAG_BAD;
	int self = gt > a && gt[-1] == '/';
	c->p = gt + 1;
	return self ? TAG_SELF : TAG_OPEN;
}

static int
close_tag(cur_t *c, const char *name)
{
	size_t n = strlen(name);
	if ((size_t)(c->end - c->p) < n + 3)
		return 0;
	if (c->p[0] != '<' || c->p[1] != '/' || memcmp(c->p + 2, name, n) != 0)
		return 0;
	const char *a = c->p + 2 + n;
	while (a < c->end && isspace((unsigned char)*a))
		a++;
	if (a >= c->end || *a != '>')
		return 0;
	c->p = a + 1;
	return 1;
}

/* Decode [s,e) XML-escaped text; returns malloc'd string or NULL. */
static char *
decode_text(const char *s, const char *e)
{
	char *out = malloc((size_t)(e - s) + 1);
	if (out == NULL)
		return NULL;
	char *o = out;
	while (s < e) {
		if (*s != '&') {
			*o++ = *s++;
			continue;
		}
		const char *semi = memchr(s, ';', (size_t)(e - s));
		if (semi == NULL || semi - s > 12 || semi == s + 1) {
			*o++ = *s++;
			continue;
		}
		size_t ln = (size_t)(semi - s - 1);
		const char *ent = s + 1;
		char dec[8];
		int dn = 0;
		if (ln == 3 && memcmp(ent, "amp", 3) == 0)
			dec[dn++] = '&';
		else if (ln == 2 && memcmp(ent, "lt", 2) == 0)
			dec[dn++] = '<';
		else if (ln == 2 && memcmp(ent, "gt", 2) == 0)
			dec[dn++] = '>';
		else if (ln == 4 && memcmp(ent, "quot", 4) == 0)
			dec[dn++] = '"';
		else if (ln == 4 && memcmp(ent, "apos", 4) == 0)
			dec[dn++] = '\'';
		else if (ent[0] == '#') {
			int hex = ln > 1 && (ent[1] == 'x' || ent[1] == 'X');
			const char *d = ent + (hex ? 2 : 1);
			const char *last = ent + ln;
			long v = 0;
			int bad = d >= last;
			for (; d < last; d++) {
				int dg;
				if (*d >= '0' && *d <= '9')
					dg = *d - '0';
				else if (hex && *d >= 'a' && *d <= 'f')
					dg = *d - 'a' + 10;
				else if (hex && *d >= 'A' && *d <= 'F')
					dg = *d - 'A' + 10;
				else {
					bad = 1;
					break;
				}
				v = v * (hex ? 16 : 10) + dg;
				if (v > 0x10FFFF) {
					bad = 1;
					break;
				}
			}
			if (!bad && v > 0) {
				if (v < 0x80) {
					dec[dn++] = (char)v;
				} else if (v < 0x800) {
					dec[dn++] = (char)(0xC0 | (v >> 6));
					dec[dn++] = (char)(0x80 | (v & 0x3F));
				} else if (v < 0x10000) {
					dec[dn++] = (char)(0xE0 | (v >> 12));
					dec[dn++] = (char)(0x80 | ((v >> 6) & 0x3F));
					dec[dn++] = (char)(0x80 | (v & 0x3F));
				} else {
					dec[dn++] = (char)(0xF0 | (v >> 18));
					dec[dn++] = (char)(0x80 | ((v >> 12) & 0x3F));
					dec[dn++] = (char)(0x80 | ((v >> 6) & 0x3F));
					dec[dn++] = (char)(0x80 | (v & 0x3F));
				}
			}
		} else {
			*o++ = *s++;
			continue;
		}
		if (dn == 0) {
			*o++ = *s++;
			continue;
		}
		memcpy(o, dec, (size_t)dn);
		o += dn;
		s = semi + 1;
	}
	*o = '\0';
	return out;
}

/* Cursor is just after <key>; consume text and </key>. */
static char *
read_key(cur_t *c)
{
	const char *close = NULL;
	for (const char *p = c->p; p + 5 <= c->end; p++) {
		if (memcmp(p, "</key", 5) == 0) {
			close = p;
			break;
		}
	}
	if (close == NULL)
		return NULL;
	char *s = decode_text(c->p, close);
	if (s == NULL)
		return NULL;
	const char *gt = memchr(close, '>', (size_t)(c->end - close));
	if (gt == NULL) {
		free(s);
		return NULL;
	}
	c->p = gt + 1;
	return s;
}

static int skip_value(cur_t *c, int depth);

static int
skip_to_close(cur_t *c, const char *name)
{
	char lit[32];
	snprintf(lit, sizeof(lit), "</%s", name);
	for (const char *p = c->p; p < c->end; p++) {
		size_t n = strlen(lit);
		if ((size_t)(c->end - p) >= n && memcmp(p, lit, n) == 0) {
			const char *gt = memchr(p, '>', (size_t)(c->end - p));
			if (gt == NULL)
				return 0;
			c->p = gt + 1;
			return 1;
		}
	}
	return 0;
}

static const char *const scalar_tags[] = {
	"string", "integer", "real", "data", "date", "true", "false",
};

static int
skip_value(cur_t *c, int depth)
{
	if (depth > 32)
		return 0;
	skip_misc(c);
	int t = open_tag(c, "dict");
	if (t == TAG_SELF)
		return 1;
	if (t == TAG_OPEN) {
		for (;;) {
			skip_misc(c);
			if (close_tag(c, "dict"))
				return 1;
			t = open_tag(c, "key");
			if (t == TAG_SELF)
				return 0;
			if (t != TAG_OPEN)
				return 0;
			char *k = read_key(c);
			if (k == NULL)
				return 0;
			free(k);
			if (!skip_value(c, depth + 1))
				return 0;
		}
	}
	if (t == TAG_BAD)
		return 0;
	t = open_tag(c, "array");
	if (t == TAG_SELF)
		return 1;
	if (t == TAG_OPEN) {
		for (;;) {
			skip_misc(c);
			if (close_tag(c, "array"))
				return 1;
			if (!skip_value(c, depth + 1))
				return 0;
		}
	}
	if (t == TAG_BAD)
		return 0;
	for (size_t i = 0; i < sizeof(scalar_tags) / sizeof(scalar_tags[0]); i++) {
		cur_t save = *c;
		t = open_tag(c, scalar_tags[i]);
		if (t == TAG_SELF)
			return 1;
		if (t == TAG_OPEN)
			return skip_to_close(c, scalar_tags[i]);
		if (t == TAG_BAD && c->p > save.p)
			return 0;
		*c = save;
	}
	return 0;
}

/* Scan a feature dict for Enabled; cursor just after its <dict>. */
static int
dict_enabled(cur_t *c)
{
	for (;;) {
		skip_misc(c);
		if (close_tag(c, "dict"))
			return 1;
		int t = open_tag(c, "key");
		if (t != TAG_OPEN)
			return -1;
		char *k = read_key(c);
		if (k == NULL)
			return -1;
		int is_enabled = strcmp(k, "Enabled") == 0;
		free(k);
		skip_misc(c);
		if (is_enabled) {
			cur_t save = *c;
			t = open_tag(c, "false");
			if (t == TAG_SELF || t == TAG_OPEN)
				return 0;
			*c = save;
			return 1;
		}
		if (!skip_value(c, 2))
			return -1;
	}
}

/* 1 enabled, 0 disabled, -1 absent or malformed. */
static int
plist_value(const char *buf, const char *feature)
{
	if (buf == NULL)
		return -1;
	cur_t c = { buf, buf + strlen(buf) };
	skip_misc(&c);
	int t = open_tag(&c, "plist");
	if (t == TAG_SELF)
		return -1;
	if (t != TAG_OPEN)
		return -1;
	skip_misc(&c);
	t = open_tag(&c, "dict");
	if (t == TAG_SELF)
		return -1;
	if (t != TAG_OPEN)
		return -1;
	for (;;) {
		skip_misc(&c);
		if (close_tag(&c, "dict"))
			return -1;
		t = open_tag(&c, "key");
		if (t != TAG_OPEN)
			return -1;
		char *k = read_key(&c);
		if (k == NULL)
			return -1;
		int matched = strcmp(k, feature) == 0;
		free(k);
		skip_misc(&c);
		if (matched) {
			cur_t save = c;
			t = open_tag(&c, "dict");
			if (t == TAG_SELF)
				return 1;
			if (t == TAG_OPEN)
				return dict_enabled(&c);
			if (t == TAG_BAD)
				return -1;
			c = save;
			t = open_tag(&c, "true");
			if (t == TAG_SELF || t == TAG_OPEN)
				return 1;
			if (t == TAG_BAD)
				return -1;
			save = c;
			t = open_tag(&c, "false");
			if (t == TAG_SELF || t == TAG_OPEN)
				return 0;
			if (t == TAG_BAD)
				return -1;
			c = save;
			return skip_value(&c, 1) ? 0 : -1;
		}
		if (!skip_value(&c, 1))
			return -1;
	}
}

static bool
feature_enabled(const char *domain, const char *feature)
{
	volatile char d0 = *(volatile char *)domain;
	volatile char f0 = *(volatile char *)feature;
	(void)d0;
	(void)f0;
	if (strchr(domain, '/') != NULL)
		return false;
	char *local = read_plist(domain, 1);
	int v = plist_value(local, feature);
	free(local);
	if (v >= 0)
		return (bool)v;
	char *system = read_plist(domain, 0);
	v = plist_value(system, feature);
	free(system);
	return v > 0;
}

bool
_os_feature_enabled_impl(const char *domain, const char *feature)
{
	return feature_enabled(domain, feature);
}

bool
_os_feature_enabled_simple_impl(const char *domain, const char *feature, bool status)
{
	(void)status;	/* host probe: status never affects the answer */
	return feature_enabled(domain, feature);
}
