/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Shared machinery for the C118 differential probes: emit named check
 * lines, or compare them against the committed macOS host golden.
 * Host golden = two identical host runs; the guest must match it.
 */
#ifndef C118_PROBE_H
#define C118_PROBE_H

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define C118_MAXKV 4096
struct c118_kv { char name[160]; char val[640]; };
static struct c118_kv c118_emitted[C118_MAXKV];
static struct c118_kv c118_variants[C118_MAXKV];
static int c118_nemitted, c118_nvariants;

static void
vline(const char *name, const char *fmt, va_list ap)
{
	char tmp[640];

	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	if (c118_nemitted < C118_MAXKV) {
		snprintf(c118_emitted[c118_nemitted].name,
		    sizeof(c118_emitted[c118_nemitted].name), "c118.%s", name);
		snprintf(c118_emitted[c118_nemitted].val,
		    sizeof(c118_emitted[c118_nemitted].val), "%s", tmp);
		c118_nemitted++;
	}
}

static void
line(const char *name, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vline(name, fmt, ap);
	va_end(ap);
}

/* Like line(), with the check name built from an integer index. */
static void
line_n(const char *namefmt, int idx, const char *fmt, ...)
{
	char name[160];
	va_list ap;

	snprintf(name, sizeof name, namefmt, idx);
	va_start(ap, fmt);
	vline(name, fmt, ap);
	va_end(ap);
}

/* Like line(), with the check name built from a string label. */
static void
line_l(const char *namefmt, const char *label, const char *fmt, ...)
{
	char name[160];
	va_list ap;

	snprintf(name, sizeof name, namefmt, label);
	va_start(ap, fmt);
	vline(name, fmt, ap);
	va_end(ap);
}

/* Like line(), with the check name built from a label and an index. */
static void
line_s(const char *namefmt, const char *label, int idx, const char *fmt, ...)
{
	char name[160];
	va_list ap;

	snprintf(name, sizeof name, namefmt, label, idx);
	va_start(ap, fmt);
	vline(name, fmt, ap);
	va_end(ap);
}

/* Print up to 48 bytes as hex, always with the full length. */
static void
line_hex(const char *name, const void *p, size_t n)
{
	const unsigned char *b = p;
	char tmp[3 * 48 + 1];
	size_t i, cap = n < 48 ? n : 48;
	int off = 0;

	for (i = 0; i < cap; i++)
		off += snprintf(tmp + off, sizeof(tmp) - (size_t)off, "%02x", b[i]);
	tmp[off] = 0;
	line(name, "%zu:%s", n, tmp);
}

/* Like line_hex(), with the check name built from an integer index. */
static void
line_hex_n(const char *namefmt, int idx, const void *p, size_t n)
{
	char name[160];

	snprintf(name, sizeof name, namefmt, idx);
	line_hex(name, p, n);
}

/* Escape newlines so a value always stays on one golden line. */
static const char *
esc(const char *s)
{
	static char out[1024];
	size_t o = 0;

	if (!s)
		return "null";
	for (; *s && o < sizeof out - 3; s++) {
		if (*s == '\n')
			out[o++] = '\\', out[o++] = 'n';
		else
			out[o++] = *s;
	}
	out[o] = 0;
	return out;
}

/* Quote a string so embedded spaces/NULs stay visible and unambiguous. */
static void
line_str(const char *name, const char *s)
{
	char tmp[400];
	size_t i, o = 0;

	tmp[o++] = '"';
	for (i = 0; s[i] && o < sizeof(tmp) - 6; i++) {
		unsigned char c = (unsigned char)s[i];

		if (c == '"' || c == '\\')
			tmp[o++] = '\\', tmp[o++] = (char)c;
		else if (c >= 0x20 && c < 0x7f)
			tmp[o++] = (char)c;
		else
			o += (size_t)snprintf(tmp + o, sizeof(tmp) - o, "\\x%02x", c);
	}
	tmp[o++] = '"';
	tmp[o] = 0;
	line(name, "%s", tmp);
}

static void
load_variants(const char *path)
{
	FILE *f = path ? fopen(path, "r") : NULL;
	char buf[1024];

	if (!f)
		return;
	while (fgets(buf, sizeof(buf), f)) {
		char *tab, *eq;
		buf[strcspn(buf, "\r\n")] = 0;
		if (buf[0] == '#' || buf[0] == 0)
			continue;
		tab = strchr(buf, '\t');
		if (tab)
			*tab = 0;
		eq = strchr(buf, '=');
		if (!eq || c118_nvariants >= C118_MAXKV)
			continue;
		*eq = 0;
		snprintf(c118_variants[c118_nvariants].name,
		    sizeof(c118_variants[c118_nvariants].name), "%s", buf);
		snprintf(c118_variants[c118_nvariants].val,
		    sizeof(c118_variants[c118_nvariants].val), "%s", eq + 1);
		c118_nvariants++;
	}
	fclose(f);
}

/* Run after the probe emitted all lines: print them, or check a golden. */
static int
c118_finish(int argc, char **argv, const char *tag)
{
	int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, nvar = 0, diffs = 0, i;

	if (!check) {
		for (i = 0; i < c118_nemitted; i++)
			printf("%s=%s\n", c118_emitted[i].name, c118_emitted[i].val);
		return 0;
	}
	load_variants(argc >= 4 ? argv[3] : NULL);
	{
		FILE *f = fopen(argv[2], "r");
		char buf[1024];

		if (!f) {
			fprintf(stderr, "%s: cannot open golden %s\n", tag, argv[2]);
			return 2;
		}
		while (fgets(buf, sizeof(buf), f)) {
			char *eq;
			int j, found = 0;

			buf[strcspn(buf, "\r\n")] = 0;
			if (buf[0] == 0 || buf[0] == '#')
				continue;
			eq = strchr(buf, '=');
			if (!eq)
				continue;
			*eq = 0;
			n++;
			for (i = 0; i < c118_nemitted; i++) {
				if (strcmp(c118_emitted[i].name, buf) != 0)
					continue;
				found = 1;
				if (strcmp(c118_emitted[i].val, eq + 1) == 0)
					matched++;
				else {
					for (j = 0; j < c118_nvariants; j++) {
						if (strcmp(c118_variants[j].name, buf) == 0 &&
						    strcmp(c118_variants[j].val, c118_emitted[i].val) == 0) {
							nvar++;
							break;
						}
					}
					if (j == c118_nvariants) {
						diffs++;
						printf("%s-DIFF %s host=%s guest=%s\n",
						    tag, buf, eq + 1, c118_emitted[i].val);
					}
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("%s-DIFF %s host=%s guest=(missing)\n",
				    tag, buf, eq + 1);
			}
		}
		fclose(f);
	}
	printf("%s-CHECK %s n=%d matched=%d variants=%d diffs=%d\n",
	    tag, diffs == 0 ? "PASS" : "FAIL", n, matched, nvar, diffs);
	return diffs == 0 ? 0 : 1;
}

#endif
