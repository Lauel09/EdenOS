/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Shared machinery for the C102 differential probes: emit named check
 * lines, or compare them against the committed macOS host golden.
 * Host golden = two identical host runs; the guest must match it.
 */
#ifndef C102_PROBE_H
#define C102_PROBE_H

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXKV 4096
struct kv { char name[160]; char val[640]; };
static struct kv emitted[MAXKV];
static struct kv variants[MAXKV];
static int nemitted, nvariants;
/* Optional prefix inserted after "c102." (e.g. "u8." for a UTF-8 pass). */
static char c102_pre[16];

static void
line(const char *name, const char *fmt, ...)
{
	char tmp[640];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	if (nemitted < MAXKV) {
		snprintf(emitted[nemitted].name, sizeof(emitted[nemitted].name),
		    "c102.%s%s", c102_pre, name);
		snprintf(emitted[nemitted].val, sizeof(emitted[nemitted].val),
		    "%s", tmp);
		nemitted++;
	}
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

static void
load_variants(const char *path)
{
	FILE *f = fopen(path, "r");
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
		if (!eq || nvariants >= MAXKV)
			continue;
		*eq = 0;
		snprintf(variants[nvariants].name, sizeof(variants[nvariants].name),
		    "%s", buf);
		snprintf(variants[nvariants].val, sizeof(variants[nvariants].val),
		    "%s", eq + 1);
		nvariants++;
	}
	fclose(f);
}

/* Run after the probe emitted all lines: print them, or check a golden. */
static int
c102_finish(int argc, char **argv, const char *tag)
{
	int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, nvar = 0, diffs = 0, i;

	if (!check) {
		for (i = 0; i < nemitted; i++)
			printf("%s=%s\n", emitted[i].name, emitted[i].val);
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
			for (i = 0; i < nemitted; i++) {
				if (strcmp(emitted[i].name, buf) != 0)
					continue;
				found = 1;
				if (strcmp(emitted[i].val, eq + 1) == 0)
					matched++;
				else {
					for (j = 0; j < nvariants; j++) {
						if (strcmp(variants[j].name, buf) == 0 &&
						    strcmp(variants[j].val, emitted[i].val) == 0) {
							nvar++;
							break;
						}
					}
					if (j == nvariants) {
						diffs++;
						printf("%s-DIFF %s host=%s guest=%s\n",
						    tag, buf, eq + 1, emitted[i].val);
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
