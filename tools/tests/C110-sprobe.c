/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C110 stdio/string probe: getline/getdelim growth, delimiters, embedded
 * NULs, EOF and error edges; strtok_r/strsep tokenization; bounded string
 * copies; strerror/strsignal text.
 */
#include "C110-probe.h"

#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void
gl(const char *name, FILE *f, char delim)
{
	char *buf = NULL;
	size_t n = 0;
	int i;

	for (i = 0; i < 8; i++) {
		ssize_t r;

		errno = 0;
		r = delim ? getdelim(&buf, &n, delim, f) : getline(&buf, &n, f);
		if (r < 0) {
			line_n(name, i, "i=%d r=%zd errno=%d eof=%d err=%d cap=%zu",
			    i, r, errno, feof(f) != 0, ferror(f) != 0, n);
			break;
		}
		line_hex_n(name, i, buf, (size_t)r);
	}
	free(buf);
}

static void
gl_pre(const char *name, char *buf, size_t n, const char *data, char delim)
{
	FILE *f = fmemopen((void *)data, strlen(data), "r");
	ssize_t r;
	char nm[80];

	if (!f) {
		line(name, "fmemopen=null");
		return;
	}
	errno = 0;
	r = delim ? getdelim(&buf, &n, delim, f) : getline(&buf, &n, f);
	snprintf(nm, sizeof nm, "%s.r", name);
	line(nm, "r=%zd errno=%d cap=%zu", r, errno, n);
	if (r > 0) {
		snprintf(nm, sizeof nm, "%s.hex", name);
		line_hex(nm, buf, (size_t)r);
	}
	free(buf);
	fclose(f);
}

int
main(int argc, char **argv)
{
	char *tok, *save, *s, *p;
	char buf[16];
	size_t n;
	int i;

	setlocale(LC_ALL, "C");
	unsetenv("LANG");
	unsetenv("LC_ALL");

	/* getline over a stream with and without a trailing newline */
	{
		static const char data[] = "a\nbb\nccc";
		FILE *f = fmemopen((void *)data, sizeof data - 1, "r");

		gl("getline.mixed.%d", f, 0);
		fclose(f);
	}
	/* getdelim with an unusual delimiter and repeated delimiters */
	{
		static const char data[] = "::x:yz";
		FILE *f = fmemopen((void *)data, sizeof data - 1, "r");

		gl("getdelim.colon.%d", f, ':');
		fclose(f);
	}
	/* embedded NUL bytes count toward the return value */
	{
		static const char data[] = "a\0b\nc\0";
		FILE *f = fmemopen((void *)data, sizeof data - 1, "r");

		gl("getline.nul.%d", f, 0);
		fclose(f);
	}
	/* empty stream */
	{
		FILE *f = fmemopen((void *)"", 1, "r");

		if (!f)
			line("getline.empty", "fmemopen=null");
		else {
			gl("getline.empty.%d", f, 0);
			fclose(f);
		}
	}
	/* preallocated small buffer must grow */
	gl_pre("getline.grow", NULL, 0, "0123456789abcdef\n", 0);
	gl_pre("getline.presized", malloc(4), 4, "0123456789abcdef\n", 0);
	/* n == 0 with a non-NULL buffer is EINVAL on Darwin */
	gl_pre("getline.n0", malloc(1), 0, "x\n", 0);
	/* read from a write-only stream: the read fails */
	{
		char *mbuf = NULL;
		size_t msize = 0;
		FILE *f = open_memstream(&mbuf, &msize);
		char *b = NULL;
		size_t nn = 0;
		ssize_t r;

		errno = 0;
		r = getline(&b, &nn, f);
		line("getline.wronly", "r=%zd errno=%d err=%d", r, errno,
		    ferror(f) != 0);
		free(b);
		fclose(f);
		free(mbuf);
	}

	/* strtok_r */
	s = strdup("  a,,b;c ");
	for (i = 0; (tok = strtok_r(i == 0 ? s : NULL, " ,;", &save)); i++)
		line_n("strtok_r.%d", i, "%s", tok);
	line("strtok_r.end", "next=%d", strtok_r(NULL, " ,;", &save) != NULL);
	free(s);
	/* strsep: empty fields are returned */
	s = strdup("a,,b,");
	for (i = 0; (tok = strsep(&s, ",")); i++)
		line_n("strsep.%d", i, "%s", tok);
	line("strsep.end", "p=%d", s == NULL);
	free(s);
	s = strdup("");
	tok = strsep(&s, ",");
	line("strsep.empty", "tok=%s next=%d", tok ? tok : "null", s == NULL);
	free(s);

	/* bounded string helpers */
	n = strnlen("abc", 5);
	line("strnlen.short", "%zu", n);
	n = strnlen("abcdef", 3);
	line("strnlen.long", "%zu", n);
	{
		char dst[8];

		memset(dst, 'Z', sizeof dst);
		p = stpncpy(dst, "ab", 5);
		line("stpncpy", "off=%ld tail=%02x%02x%02x %s", (long)(p - dst),
		    (unsigned char)dst[2], (unsigned char)dst[3],
		    (unsigned char)dst[4], dst);
	}
	p = strndup("abcdef", 3);
	line("strndup", "%s", p);
	free(p);
	{
		char dst[8];

		memset(dst, 'Z', sizeof dst);
		p = memccpy(dst, "abcdef", 'd', 6);
		line("memccpy.hit", "off=%ld c=%c", p ? (long)(p - dst) : -1L,
		    p ? p[-1] : '?');
		p = memccpy(dst, "abcdef", 'z', 6);
		line("memccpy.miss", "null=%d", p == NULL);
	}
	line("strlcpy.size0", "%zu", strlcpy(buf, "abc", 0));
	line("strlcpy.size1", "%zu s=%s", strlcpy(buf, "abc", 1), buf);
	line("strlcpy.trunc", "%zu s=%s", strlcpy(buf, "abcdefgh", 5), buf);
	strcpy(buf, "ab");
	line("strlcat.trunc", "%zu s=%s", strlcat(buf, "cdefgh", 5), buf);
	strcpy(buf, "ab");
	line("strlcat.size0", "%zu s=%s", strlcat(buf, "c", 0), buf);
	{
		char mode[16];

		strmode(0755, mode);
		line("strmode.0755", "%s", mode);
		strmode(0100644, mode);
		line("strmode.file", "%s", mode);
		strmode(0120777, mode);
		line("strmode.sock", "%s", mode);
		strmode(0, mode);
		line("strmode.0", "%s", mode);
	}

	/* error and signal text is part of the observable interface */
	for (i = 0; i < 6; i++) {
		static const int errs[] = { 0, 1, 2, 22, 34, 86 };

		line_n("strerror.%d", errs[i], "%s", strerror(errs[i]));
	}
	for (i = 0; i < 5; i++) {
		static const int sigs[] = { 1, 2, 11, 15, 31 };

		line_n("strsignal.%d", sigs[i], "%s", strsignal(sigs[i]));
	}
	line("strerror.unknown", "%s", strerror(4096));
	line("strsignal.unknown", "%s", strsignal(4096));

	return c110_finish(argc, argv, "C110-S");
}
