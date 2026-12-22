/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Shared machinery for the C142 differential probes: emit named check
 * lines, or compare them against the committed macOS host golden.
 * Host golden = two identical host runs; the guest must match it.
 */
#ifndef C142_PROBE_H
#define C142_PROBE_H

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define C142_MAXKV 4096
struct c142_kv { char name[160]; char val[640]; };
static struct c142_kv c142_emitted[C142_MAXKV];
static struct c142_kv c142_variants[C142_MAXKV];
static int c142_nemitted, c142_nvariants;

static void
vline(const char *name, const char *fmt, va_list ap)
{
	char tmp[640];

	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	if (c142_nemitted < C142_MAXKV) {
		snprintf(c142_emitted[c142_nemitted].name,
		    sizeof(c142_emitted[c142_nemitted].name), "c142.%s", name);
		snprintf(c142_emitted[c142_nemitted].val,
		    sizeof(c142_emitted[c142_nemitted].val), "%s", tmp);
		c142_nemitted++;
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

/* FNV-1a 64 bit over a byte range, for whole-table signatures. */
static unsigned long long
fnv64(const void *p, size_t n)
{
	const unsigned char *b = p;
	unsigned long long h = 1469598103934665603ULL;
	size_t i;

	for (i = 0; i < n; i++)
		h = (h ^ b[i]) * 1099511628211ULL;
	return h;
}

static unsigned long long
fnv64_str(unsigned long long h, const char *s)
{
	for (; *s; s++)
		h = (h ^ (unsigned char)*s) * 1099511628211ULL;
	return h;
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
		if (!eq || c142_nvariants >= C142_MAXKV)
			continue;
		*eq = 0;
		snprintf(c142_variants[c142_nvariants].name,
		    sizeof(c142_variants[c142_nvariants].name), "%s", buf);
		snprintf(c142_variants[c142_nvariants].val,
		    sizeof(c142_variants[c142_nvariants].val), "%s", eq + 1);
		c142_nvariants++;
	}
	fclose(f);
}

/* Run after the probe emitted all lines: print them, or check a golden. */
static int
c142_finish(int argc, char **argv, const char *tag)
{
	int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, nvar = 0, diffs = 0, i;

	if (!check) {
		for (i = 0; i < c142_nemitted; i++)
			printf("%s=%s\n", c142_emitted[i].name, c142_emitted[i].val);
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
			for (i = 0; i < c142_nemitted; i++) {
				if (strcmp(c142_emitted[i].name, buf) != 0)
					continue;
				found = 1;
				if (strcmp(c142_emitted[i].val, eq + 1) == 0)
					matched++;
				else {
					for (j = 0; j < c142_nvariants; j++) {
						if (strcmp(c142_variants[j].name, buf) == 0 &&
						    strcmp(c142_variants[j].val, c142_emitted[i].val) == 0) {
							nvar++;
							break;
						}
					}
					if (j == c142_nvariants) {
						diffs++;
						printf("%s-DIFF %s host=%s guest=%s\n",
						    tag, buf, eq + 1, c142_emitted[i].val);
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
