/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C102 differential probe 1: libsystem_c stdio edge cases
 * (getline/getdelim, wide streams: fwide orientation, fgetws/fputws,
 * fwprintf/fwscanf, fgetwc/ungetwc, fputwc, open_wmemstream, mixing
 * byte and wide I/O).  Same source runs on the macOS host and in the
 * ravynOS guest; every line is deterministic (no pointers, pids, times
 * or locale-dependent text).
 *   C102-probe                     emit all check lines
 *   C102-probe --check <golden> [variants]
 * Guest output must equal the committed host golden. <2s.
 */
#include "C102-probe.h"

#include <limits.h>
#include <stdint.h>
#include <unistd.h>
#include <wchar.h>

/* ---------------- getline / getdelim ---------------- */

static void
getline_section(void)
{
	char data[] = "aa\nbbb\n\nccccc";
	char *buf = NULL;
	size_t n = 0;
	ssize_t r;
	int i;
	FILE *f = fmemopen(data, sizeof data - 1, "r");

	line("gl.open", "%d", f != NULL);
	if (f) {
		for (i = 0; i < 6; i++) {
			errno = 0;
			char nm[32];

			r = getline(&buf, &n, f);
			snprintf(nm, sizeof nm, "gl.r%d", i);
			line(nm, "%zd:%d", r, errno);
			if (r > 0) {
				snprintf(nm, sizeof nm, "gl.hex%d", i);
				line_hex(nm, buf, (size_t)r);
			}
			snprintf(nm, sizeof nm, "gl.n%d", i);
			line(nm, "%d", n >= (size_t)(r > 0 ? r : 0) + 1);
		}
		free(buf);
		fclose(f);
	}
}

static void
getdelim_section(void)
{
	char data[] = "a\0b:c::d:";
	char *buf = NULL;
	size_t n = 0;
	ssize_t r;
	int i;
	FILE *f = fmemopen(data, sizeof data - 1, "r");

	line("gd.open", "%d", f != NULL);
	if (f) {
		for (i = 0; i < 5; i++) {
			char nm[32];

			r = getdelim(&buf, &n, ':', f);
			snprintf(nm, sizeof nm, "gd.r%d", i);
			line(nm, "%zd", r);
			if (r > 0) {
				snprintf(nm, sizeof nm, "gd.hex%d", i);
				line_hex(nm, buf, (size_t)r);
			}
		}
		free(buf);
		fclose(f);
	}

	/* provided buffer, big enough: the pointer must not move */
	{
		char mine[16];
		char *bp = mine;
		size_t bn = sizeof mine;

		f = fmemopen((void *)"xy\n", 3, "r");
		r = getline(&bp, &bn, f);
		line("gl.pre", "%zd:%d:%d", r, bp == mine, bn);
		fclose(f);

		/* too small: reallocates */
		{
			bp = malloc(2);
			bn = 2;
			f = fmemopen((void *)"abcdef\n", 7, "r");
			r = getline(&bp, &bn, f);
			/* the returned pointer may equal the old one (realloc
			 * in place): what matters is the grown capacity */
			line("gl.small", "%zd:%d", r, bn >= 8);
			free(bp);
			fclose(f);
		}
	}

	/* n == 0 with a non-NULL buffer, immediate EOF */
	{
		char *bp = NULL;
		size_t bn = 0;

		f = fmemopen((void *)"", 0, "r");
		line("gl.eof.open", "%d", f != NULL);
		if (f) {
			errno = 0;
			r = getline(&bp, &bn, f);
			line("gl.eof", "%zd:%d", r, errno);
			free(bp);
			fclose(f);
		}
	}
}

/* ---------------- wide stream orientation ---------------- */

static void
fwide_section(void)
{
	FILE *f = fmemopen((void *)"ab", 2, "r");

	line("fw.fresh", "%d", fwide(f, 0));
	line("fw.to_byte", "%d", fwide(f, -1));
	line("fw.stay_byte", "%d", fwide(f, 1));
	line("fw.byte_after", "%d", fwide(f, 0));
	fclose(f);

	f = fmemopen((void *)"ab", 2, "r");
	line("fw.to_wide", "%d", fwide(f, 1));
	line("fw.stay_wide", "%d", fwide(f, -1));
	line("fw.wide_after", "%d", fwide(f, 0));
	fclose(f);

	f = fmemopen((void *)"ab", 2, "r");
	line("fw.getc", "%d", fgetc(f));
	line("fw.after_getc", "%d", fwide(f, 0));
	fclose(f);

	f = fmemopen((void *)"ab", 2, "r");
	line("fw.getwc", "%d", (int)fgetwc(f));
	line("fw.after_getwc", "%d", fwide(f, 0));
	fclose(f);

	/* changing orientation after I/O is refused, not an error */
	f = fmemopen((void *)"ab", 2, "r");
	fgetc(f);
	errno = 0;
	line("fw.change", "%d:%d", fwide(f, 1), errno);
	fclose(f);
}

/* ---------------- wide I/O ---------------- */

/* Wide string as space-separated codepoints (keeps the golden line-based). */
static void
line_wstr(const char *name, const wchar_t *s)
{
	char tmp[640];
	int off = 0;

	for (; *s && off < 600; s++)
		off += snprintf(tmp + off, sizeof tmp - (size_t)off, "%x ",
		    (unsigned)*s);
	line(name, "%s", tmp);
}

static void
wide_section(void)
{
	wchar_t *wbuf = NULL;
	size_t wn = 0, i;
	FILE *f = open_wmemstream(&wbuf, &wn);
	wchar_t wcs[16];
	wchar_t wout[64];
	int d = 0;

	line("ws.open", "%d", f != NULL);
	line("ws.putws", "%d", fputws(L"hi\n", f));
	line("ws.putwc", "%d", (int)fputwc(L'\xe9', f));
	line("ws.putwc_nl", "%d", (int)fputwc(L'\n', f));
	line("ws.fwprintf", "%d",
	    fwprintf(f, L"%d|%5s|%lc|%.2ls|%x|%03d", 42, "ab", L'Z', L"wxyz", 255, 7));
	line("ws.fputws", "%d", fputws(L"end", f));
	line("ws.flush", "%d", fflush(f));
	line("ws.len", "%zu", wn);
	for (i = 0; i < wn && i < 16; i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "ws.wc%zu", i);
		line(nm, "%x", (unsigned)wbuf[i]);
	}
	fclose(f);
	free(wbuf);

	/* read side: fgetws over a byte stream made wide */
	f = fmemopen((void *)"one\ntwo\nthree", 13, "r");
	fwide(f, 1);
	wcs[0] = 0;
	line("fr.getws", "%d", fgetws(wcs, 16, f) != NULL);
	line_wstr("fr.getws.str", wcs);
	wcs[0] = 0;
	line("fr.getws2", "%d", fgetws(wcs, 16, f) != NULL);
	line_wstr("fr.getws2.str", wcs);
	wcs[0] = 0;
	line("fr.getws3", "%d", fgetws(wcs, 16, f) != NULL);
	line_wstr("fr.getws3.str", wcs);
	line("fr.getws_eof", "%d", fgetws(wcs, 16, f) != NULL);
	fclose(f);

	/* fgetws size edge cases */
	f = fmemopen((void *)"abc\n", 4, "r");
	fwide(f, 1);
	wcs[0] = L'X';
	wcs[1] = L'Y';
	line("fr.size1", "%d:%x", fgetws(wcs, 1, f) != NULL, (unsigned)wcs[0]);
	wcs[0] = L'X';
	line("fr.size2", "%d:%x:%x", fgetws(wcs, 2, f) != NULL,
	    (unsigned)wcs[0], (unsigned)wcs[1]);
	fclose(f);

	/* fwscanf from a byte stream */
	f = fmemopen((void *)"12 abc", 6, "r");
	fwide(f, 1);
	wout[0] = 0;
	line("fs.scanf", "%d:%d:%ls", fwscanf(f, L"%d %ls", &d, wout), d, wout);
	fclose(f);

	/* ungetwc pushback */
	f = fmemopen((void *)"xy", 2, "r");
	fwide(f, 1);
	{
		wint_t a = fgetwc(f), b;

		line("uw.first", "%x", (unsigned)a);
		line("uw.back", "%x", (unsigned)ungetwc(a, f));
		b = fgetwc(f);
		line("uw.again", "%x", (unsigned)b);
		line("uw.eof", "%x", (unsigned)fgetwc(f));
		line("uw.back_eof", "%x", (unsigned)ungetwc(WEOF, f));
	}
	fclose(f);

	/* two pushbacks in a row */
	f = fmemopen((void *)"z", 1, "r");
	fwide(f, 1);
	{
		wint_t a = fgetwc(f);

		line("uw2.b1", "%x", (unsigned)ungetwc(a, f));
		line("uw2.b2", "%x", (unsigned)ungetwc(a, f));
		line("uw2.g1", "%x", (unsigned)fgetwc(f));
		line("uw2.g2", "%x", (unsigned)fgetwc(f));
	}
	fclose(f);

	/* mixing byte I/O into a wide stream fails */
	{
	char wq[4] = "q";

	f = fmemopen(wq, 1, "w");
	fwide(f, 1);
	errno = 0;
	line("mix.putc", "%d:%d", fputc('a', f), errno);
	errno = 0;
	line("mix.puts", "%d:%d", fputs("b", f), errno);
	fclose(f);
	}

	/* mixing wide I/O into a byte stream fails */
	{
	char wq[4] = "q";

	f = fmemopen(wq, 1, "w");
	fwide(f, -1);
	errno = 0;
	line("mix.putwc", "%d:%d", (int)fputwc(L'a', f), errno);
	fclose(f);
	}
}

int
main(int argc, char **argv)
{
	getline_section();
	getdelim_section();
	fwide_section();
	wide_section();
	return c102_finish(argc, argv, "C102");
}
