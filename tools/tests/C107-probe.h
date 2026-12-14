/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Shared machinery for the C107 differential probes: emit named check
 * lines, or compare them against the committed macOS host golden.
 * Host golden = two identical host runs; the guest must match it.
 */
#ifndef C107_PROBE_H
#define C107_PROBE_H

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define C107_MAXKV 4096
struct c107_kv { char name[160]; char val[640]; };
static struct c107_kv c107_emitted[C107_MAXKV];
static struct c107_kv c107_variants[C107_MAXKV];
static int c107_nemitted, c107_nvariants;

static void
vline(const char *name, const char *fmt, va_list ap)
{
	char tmp[640];

	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	if (c107_nemitted < C107_MAXKV) {
		snprintf(c107_emitted[c107_nemitted].name,
		    sizeof(c107_emitted[c107_nemitted].name), "c107.%s", name);
		snprintf(c107_emitted[c107_nemitted].val,
		    sizeof(c107_emitted[c107_nemitted].val), "%s", tmp);
		c107_nemitted++;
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
		if (!eq || c107_nvariants >= C107_MAXKV)
			continue;
		*eq = 0;
		snprintf(c107_variants[c107_nvariants].name,
		    sizeof(c107_variants[c107_nvariants].name), "%s", buf);
		snprintf(c107_variants[c107_nvariants].val,
		    sizeof(c107_variants[c107_nvariants].val), "%s", eq + 1);
		c107_nvariants++;
	}
	fclose(f);
}

/* Run after the probe emitted all lines: print them, or check a golden. */
static int
c107_finish(int argc, char **argv, const char *tag)
{
	int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, nvar = 0, diffs = 0, i;

	if (!check) {
		for (i = 0; i < c107_nemitted; i++)
			printf("%s=%s\n", c107_emitted[i].name, c107_emitted[i].val);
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
			for (i = 0; i < c107_nemitted; i++) {
				if (strcmp(c107_emitted[i].name, buf) != 0)
					continue;
				found = 1;
				if (strcmp(c107_emitted[i].val, eq + 1) == 0)
					matched++;
				else {
					for (j = 0; j < c107_nvariants; j++) {
						if (strcmp(c107_variants[j].name, buf) == 0 &&
						    strcmp(c107_variants[j].val, c107_emitted[i].val) == 0) {
							nvar++;
							break;
						}
					}
					if (j == c107_nvariants) {
						diffs++;
						printf("%s-DIFF %s host=%s guest=%s\n",
						    tag, buf, eq + 1, c107_emitted[i].val);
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
