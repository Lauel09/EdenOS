/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Shared machinery for the C155 differential probe: emit named check
 * lines, or compare them against the committed macOS host golden.
 * Host golden = two identical host runs; the guest must match it.
 */
#ifndef C155_PROBE_H
#define C155_PROBE_H

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define C155_MAXKV 2048
struct c155_kv { char name[160]; char val[2048]; };
static struct c155_kv c155_emitted[C155_MAXKV];
static int c155_nemitted;

static void
vline(const char *name, const char *fmt, va_list ap)
{
	char tmp[2048];

	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	if (c155_nemitted < C155_MAXKV) {
		snprintf(c155_emitted[c155_nemitted].name,
		    sizeof(c155_emitted[c155_nemitted].name), "c155.%s", name);
		snprintf(c155_emitted[c155_nemitted].val,
		    sizeof(c155_emitted[c155_nemitted].val), "%s", tmp);
		c155_nemitted++;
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

/* Print up to 64 bytes as hex, always with the full length. */
static void
line_hex(const char *name, const void *p, size_t n)
{
	const unsigned char *b = p;
	char tmp[3 * 64 + 1];
	size_t i, cap = n < 64 ? n : 64;
	int off = 0;

	for (i = 0; i < cap; i++)
		off += snprintf(tmp + off, sizeof(tmp) - (size_t)off, "%02x", b[i]);
	tmp[off] = 0;
	line(name, "%zu:%s", n, tmp);
}

/* Print wide priorities as decimal values, capped. */
static void
line_whex(const char *name, const wchar_t *w, size_t n)
{
	char tmp[2048];
	size_t i, cap = n < 48 ? n : 48;
	int off = 0;

	for (i = 0; i < cap; i++)
		off += snprintf(tmp + off, sizeof(tmp) - (size_t)off,
		    i ? ",%d" : "%d", (int)w[i]);
	tmp[off] = 0;
	line(name, "%zu:%s", n, tmp);
}

/* Escape newlines and non-ASCII so a value always stays on one golden line. */
static const char *
esc(const char *s)
{
	static char out[1024];
	size_t o = 0;

	if (!s)
		return "null";
	for (; *s && o < sizeof out - 8; s++) {
		unsigned char c = (unsigned char)*s;

		if (c == '\n')
			out[o++] = '\\', out[o++] = 'n';
		else if (c == '\t')
			out[o++] = '\\', out[o++] = 't';
		else if (c == '\\')
			out[o++] = '\\', out[o++] = '\\';
		else if (c < 0x20 || c >= 0x7f)
			o += (size_t)snprintf(out + o, sizeof out - o, "\\x%02x", c);
		else
			out[o++] = (char)c;
	}
	out[o] = 0;
	return out;
}

/* Run after the probe emitted all lines: print them, or check a golden. */
static int
c155_finish(int argc, char **argv, const char *tag)
{
	int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, diffs = 0, i;

	if (!check) {
		for (i = 0; i < c155_nemitted; i++)
			printf("%s=%s\n", c155_emitted[i].name,
			    c155_emitted[i].val);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char buf[2048];

		if (!f) {
			fprintf(stderr, "%s: cannot open golden %s\n", tag, argv[2]);
			return 2;
		}
		while (fgets(buf, sizeof(buf), f)) {
			char *eq;
			int found = 0;

			buf[strcspn(buf, "\r\n")] = 0;
			if (buf[0] == 0 || buf[0] == '#')
				continue;
			eq = strchr(buf, '=');
			if (!eq)
				continue;
			*eq = 0;
			n++;
			for (i = 0; i < c155_nemitted; i++) {
				if (strcmp(c155_emitted[i].name, buf) != 0)
					continue;
				found = 1;
				if (strcmp(c155_emitted[i].val, eq + 1) == 0)
					matched++;
				else {
					diffs++;
					if (diffs <= 40)
						printf("%s-DIFF %s host=%s guest=%s\n",
						    tag, buf, eq + 1,
						    c155_emitted[i].val);
				}
				break;
			}
			if (!found) {
				diffs++;
				if (diffs <= 40)
					printf("%s-DIFF %s host=%s guest=(missing)\n",
					    tag, buf, eq + 1);
			}
		}
		fclose(f);
	}
	printf("%s-CHECK %s n=%d matched=%d diffs=%d\n",
	    tag, diffs == 0 ? "PASS" : "FAIL", n, matched, diffs);
	return diffs == 0 ? 0 : 1;
}

#endif
