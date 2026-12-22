/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C114 printf/scanf _l probe: the *_l format family (snprintf_l,
 * sprintf_l, asprintf_l/vasprintf_l, fprintf_l/vfprintf_l, dprintf_l/
 * vdprintf_l, swprintf_l/vswprintf_l, sscanf_l/vsscanf_l, swscanf_l,
 * fwscanf_l/vfwscanf_l), the plain variadic scanf wrappers (vsscanf,
 * vfscanf, vswscanf, vfwscanf), and the wide FILE _l accessors
 * (getwc_l/fgetwc_l/ungetwc_l/fgetwln_l/fputwc_l/putwc_l/fputws_l).
 * All under a "C" locale object.
 */
#include "C114-probe.h"

#include <errno.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <xlocale.h>

static locale_t cloc;

static int
v_vsscanf_l(const char *s, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vsscanf_l(s, cloc, fmt, ap);
	va_end(ap);
	return r;
}

static int
v_vsscanf(const char *s, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vsscanf(s, fmt, ap);
	va_end(ap);
	return r;
}

static int
v_vswscanf(const wchar_t *s, const wchar_t *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vswscanf(s, fmt, ap);
	va_end(ap);
	return r;
}

static int
v_vasprintf_l(char **out, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vasprintf_l(out, cloc, fmt, ap);
	va_end(ap);
	return r;
}

static int
v_vsnprintf_l(char *buf, size_t n, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vsnprintf_l(buf, n, cloc, fmt, ap);
	va_end(ap);
	return r;
}

static int
v_vdprintf_l(int fd, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vdprintf_l(fd, cloc, fmt, ap);
	va_end(ap);
	return r;
}

static int
v_vfprintf_l(FILE *f, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vfprintf_l(f, cloc, fmt, ap);
	va_end(ap);
	return r;
}

static int
v_vfwprintf_l(FILE *f, const wchar_t *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vfwprintf_l(f, cloc, fmt, ap);
	va_end(ap);
	return r;
}

static int
v_vswprintf_l(wchar_t *buf, size_t n, const wchar_t *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vswprintf_l(buf, n, cloc, fmt, ap);
	va_end(ap);
	return r;
}

static int
v_vfscanf(FILE *f, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vfscanf(f, fmt, ap);
	va_end(ap);
	return r;
}

static int
v_vfwscanf_l(FILE *f, const wchar_t *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vfwscanf_l(f, cloc, fmt, ap);
	va_end(ap);
	return r;
}

static int
v_vfwscanf(FILE *f, const wchar_t *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vfwscanf(f, fmt, ap);
	va_end(ap);
	return r;
}

static int
do_sscanf_l(const char *s, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vsscanf_l(s, cloc, fmt, ap);
	va_end(ap);
	return r;
}

static void
scan_cases(const char *pfx, int (*scan)(const char *, const char *, ...))
{
	int i, n;
	char w[16];
	double d;

	i = 0; w[0] = 0; d = 0;
	line_l("%s.basic", pfx, "%d", scan("123 abc 2.5", "%d %15s %lf", &i, w, &d));
	line_l("%s.basic.vals", pfx, "%d/%s/%.2f", i, w, d);
	line_l("%s.empty", pfx, "%d", scan("", "%d", &i));
	line_l("%s.nomatch", pfx, "%d", scan("x", "%d", &i));
	i = 0; n = -1;
	line_l("%s.nconv", pfx, "%d", scan("12x%done", "%d%n", &i, &n));
	line_l("%s.nconv.vals", pfx, "%d/%d", i, n);
	line_l("%s.partial", pfx, "%d", scan("7 zz", "%d %15s %lf", &i, w, &d));
	line_l("%s.partial.vals", pfx, "%d/%s", i, w);
}

int
main(int argc, char **argv)
{
	char buf[128];
	wchar_t wb[128];
	int r, i;
	char w[16];
	double d;

	cloc = newlocale(LC_ALL_MASK, "C", NULL);

	/* snprintf_l / vsnprintf_l / sprintf_l */
	memset(buf, 'X', sizeof buf);
	r = snprintf_l(buf, sizeof buf, cloc, "%d|%s|%.2f|%x", 42, "hi", 1.5, 255);
	line("p.snprintf_l", "%d/%s", r, buf);
	memset(buf, 'X', sizeof buf);
	r = snprintf_l(buf, 5, cloc, "abcdefgh");
	line("p.snprintf_l.trunc", "%d/%.4s/%d", r, buf, buf[4]);
	r = v_vsnprintf_l(buf, sizeof buf, "v=%05d", 7);
	line("p.vsnprintf_l", "%d/%s", r, buf);
	r = sprintf_l(buf, cloc, "%05d|%c|%%", 7, 'q');
	line("p.sprintf_l", "%d/%s", r, buf);
	r = snprintf_l(buf, sizeof buf, cloc, "%a|%g|%e", 1.0, 0.00001234, 12345.678);
	line("p.snprintf_l.float", "%d/%s", r, buf);

	/* asprintf_l / vasprintf_l */
	{
		char *s = NULL;
		r = asprintf_l(&s, cloc, "x=%d|%s", 9, "y");
		line("p.asprintf_l", "%d/%s", r, s ? s : "null");
		free(s);
		s = NULL;
		r = v_vasprintf_l(&s, "A=%d", 11);
		line("p.vasprintf_l", "%d/%s", r, s ? s : "null");
		free(s);
	}

	/* dprintf_l / vdprintf_l to a tmpfile */
	{
		FILE *f = tmpfile();
		char rb[32];

		memset(rb, 0, sizeof rb);
		r = dprintf_l(fileno(f), cloc, "d=%d", 5);
		line("p.dprintf_l.rc", "%d", r);
		r = v_vdprintf_l(fileno(f), "|%s", "z");
		line("p.vdprintf_l.rc", "%d", r);
		if (pread(fileno(f), rb, sizeof(rb) - 1, 0) >= 0)
			line_str("p.dprintf_l.content", rb);
		fclose(f);
	}

	/* fprintf_l / vfprintf_l to fmemopen */
	{
		char fb[128];

		memset(fb, 0, sizeof fb);
		FILE *f = fmemopen(fb, sizeof fb, "w");
		r = fprintf_l(f, cloc, "F=%d|%.2f", 3, 1.5);
		line("p.fprintf_l", "%d", r);
		r = v_vfprintf_l(f, "|%x", 255);
		line("p.vfprintf_l", "%d/%s", r, fb);
		fclose(f);
		line_str("p.fprintf_l.content", fb);
	}

	/* swprintf_l / vswprintf_l */
	r = swprintf_l(wb, 128, cloc, L"%d-%ls-%.1f", 42, L"hi", 2.5);
	line("p.swprintf_l", "%d/%ls", r, wb);
	r = v_vswprintf_l(wb, 128, L"v=%05d", 7);
	line("p.vswprintf_l", "%d/%ls", r, wb);
	r = swprintf_l(wb, 3, cloc, L"abcdef");
	line("p.swprintf_l.trunc", "%d", r);

	/* scanf _l (char) */
	scan_cases("s.sscanf_l", do_sscanf_l);
	line("s.vsscanf_l", "%d", v_vsscanf_l("7 zz", "%d %15s", &i, w));
	line("s.vsscanf_l.vals", "%d/%s", i, w);
	line("s.vsscanf", "%d", v_vsscanf("5 hi 1.25", "%d %15s %lf", &i, w, &d));
	line("s.vsscanf.vals", "%d/%s/%.2f", i, w, d);
	line("s.vsscanf.empty", "%d", v_vsscanf("", "%d", &i));

	/* scanf wide */
	{
		wchar_t ws[32];

		i = 0; d = 0;
		r = swscanf_l(L"123 abc 2.5", cloc, L"%d %31ls %lf", &i, ws, &d);
		line("s.swscanf_l", "%d/%d/%ls/%.1f", r, i, ws, d);
		r = swscanf_l(L"", cloc, L"%d", &i);
		line("s.swscanf_l.empty", "%d", r);
		r = swscanf_l(L"x", cloc, L"%d", &i);
		line("s.swscanf_l.nomatch", "%d", r);
		r = v_vswscanf(L"9 zz", L"%d %31ls", &i, ws);
		line("s.vswscanf", "%d/%d/%ls", r, i, ws);
	}

	/* FILE scanf (char + wide, _l and plain variadic) */
	{
		FILE *f = tmpfile();

		fputs("31 plain 1.5", f);
		rewind(f);
		r = v_vfscanf(f, "%d %15s %lf", &i, w, &d);
		line("s.vfscanf", "%d/%d/%s/%.1f", r, i, w, d);
		rewind(f);
		r = fscanf_l(f, cloc, "%d %15s %lf", &i, w, &d);
		line("s.fscanf_l", "%d/%d/%s/%.1f", r, i, w, d);
		fclose(f);
	}
	{
		FILE *f = tmpfile();
		wchar_t ws[32];

		fputws(L"77 wide", f);
		rewind(f);
		r = fwscanf_l(f, cloc, L"%d %31ls", &i, ws);
		line("s.fwscanf_l", "%d/%d/%ls", r, i, ws);
		rewind(f);
		r = v_vfwscanf_l(f, L"%d %31ls", &i, ws);
		line("s.vfwscanf_l", "%d/%d/%ls", r, i, ws);
		rewind(f);
		r = v_vfwscanf(f, L"%d %31ls", &i, ws);
		line("s.vfwscanf", "%d/%d/%ls", r, i, ws);
		fclose(f);
	}

	/* wide FILE accessors _l */
	{
		FILE *f = tmpfile();
		wchar_t ws[32];
		wint_t c1, c2;
		size_t ln;
		wchar_t *lp;

		r = fputws_l(L"ab cd\nrest", f, cloc);
		line("w.fputws_l", "%d", r);
		r = v_vfwprintf_l(f, L"|%d", 4);
		line("w.vfwprintf_l", "%d", r);
		rewind(f);
		c1 = getwc_l(f, cloc);
		c2 = fgetwc_l(f, cloc);
		line("w.getwc_l", "%d/%d", (int)c1, (int)c2);
		r = ungetwc_l(L'Q', f, cloc);
		line("w.ungetwc_l", "%d/%d", r, (int)fgetwc_l(f, cloc));
		ln = 0;
		lp = fgetwln_l(f, &ln, cloc);
		line("w.fgetwln_l.len", "%zu", ln);
		if (lp != NULL)
			line("w.fgetwln_l.first", "%lc/%lc", (wint_t)lp[0], (wint_t)lp[1]);
		r = fgetws_l(ws, 32, f, cloc) != NULL;
		line("w.fgetws_l", "%d/%d", r, (int)ws[0]);
		r = fputwc_l(L'Z', f, cloc);
		line("w.fputwc_l", "%d", r);
		r = putwc_l(L'Y', f, cloc);
		line("w.putwc_l", "%d", r);
		fclose(f);
	}

	return c114_finish(argc, argv, "C114-F");
}
