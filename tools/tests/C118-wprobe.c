/* SPDX-License-Identifier: MPL-2.0 */
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <locale.h>
#include <rune.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <xlocale.h>
#include "C118-probe.h"

static int
vsw_(const wchar_t *s, locale_t loc, const wchar_t *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vswscanf_l(s, loc, fmt, ap);
	va_end(ap);
	return r;
}

static int
vfw_(FILE *fp, locale_t loc, const wchar_t *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vfwscanf_l(fp, loc, fmt, ap);
	va_end(ap);
	return r;
}

static int
vwpr_(locale_t loc, const wchar_t *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vwprintf_l(loc, fmt, ap);
	va_end(ap);
	return r;
}

static int
vwsc_(locale_t loc, const wchar_t *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vwscanf_l(loc, fmt, ap);
	va_end(ap);
	return r;
}

/* Run fn with fd 1 sent to /dev/null, restoring stdout afterwards. */
static int
to_devnull(int (*fn)(void *), void *arg)
{
	int saved, dn, r;

	fflush(stdout);
	saved = dup(1);
	dn = open("/dev/null", O_WRONLY);
	if (saved < 0 || dn < 0)
		return -999;
	dup2(dn, 1);
	r = fn(arg);
	fflush(stdout);
	dup2(saved, 1);
	close(saved);
	close(dn);
	return r;
}

struct prarg { locale_t loc; int n; };
static int
do_wprintf_l(void *a)
{
	struct prarg *p = a;
	return wprintf_l(p->loc, L"hi %d", p->n);
}
static int
do_vwprintf_l(void *a)
{
	struct prarg *p = a;
	return vwpr_(p->loc, L"v%ls%d", L"q", p->n);
}

int
main(int argc, char **argv)
{
	locale_t loc;
	int r, d;
	wchar_t sb[32];
	wint_t ch;
	struct prarg pa;

	line("runetype.invalid_initial", "%ld", (long)_INVALID_RUNE);

	loc = newlocale(LC_ALL_MASK, "C", NULL);
	line("locale.new.nonnull", "%d", loc != NULL);
	if (!loc)
		return c118_finish(argc, argv, "C118WP");

	/* swscanf_l / vswscanf_l from a wide string */
	memset(sb, 0, sizeof(sb));
	d = 0;
	ch = 0;
	errno = 0;
	r = swscanf_l(L"42 abc x", loc, L"%d %ls %lc", &d, sb, &ch);
	line("swscanf_l.basic", "%d/%d/%d", r, d, (int)ch);
	line("swscanf_l.basic.s", "%ls", sb);
	r = swscanf_l(L"", loc, L"%d", &d);
	line("swscanf_l.empty", "%d", r);
	r = swscanf_l(L"abc", loc, L"%d", &d);
	line("swscanf_l.nomatch", "%d", r);
	r = swscanf_l(L"12x", loc, L"%d%lc", &d, &ch);
	line("swscanf_l.adj", "%d/%d/%d", r, d, (int)ch);
	memset(sb, 0, sizeof(sb));
	r = vsw_(L"9 zz q", loc, L"%d %ls %lc", &d, sb, &ch);
	line("vswscanf_l.basic", "%d/%d/%d", r, d, (int)ch);
	line("vswscanf_l.basic.s", "%ls", sb);

	/* fwscanf_l / vfwscanf_l on a memory stream (C locale bytes) */
	{
		FILE *f = fmemopen("7 z\n", 4, "r");
		memset(sb, 0, sizeof(sb));
		r = fwscanf_l(f, loc, L"%d %ls", &d, sb);
		line("fwscanf_l.basic", "%d/%d", r, d);
		line("fwscanf_l.basic.s", "%ls", sb);
		fclose(f);
		f = fmemopen("8 y", 3, "r");
		memset(sb, 0, sizeof(sb));
		r = vfw_(f, loc, L"%d %ls", &d, sb);
		line("vfwscanf_l.basic", "%d/%d", r, d);
		line("vfwscanf_l.basic.s", "%ls", sb);
		fclose(f);
	}

	/* wprintf_l / vwprintf_l return values (fd1 to /dev/null) */
	pa.loc = loc;
	pa.n = 5;
	r = to_devnull(do_wprintf_l, &pa);
	line("wprintf_l.ret", "%d", r);
	pa.n = 3;
	r = to_devnull(do_vwprintf_l, &pa);
	line("vwprintf_l.ret", "%d", r);

	/* wscanf_l / vwscanf_l at EOF (stdin is /dev/null in harness) */
	r = wscanf_l(loc, L"%d", &d);
	line("wscanf_l.eof", "%d/%d", r, feof(stdin) ? 1 : 0);
	clearerr(stdin);
	r = vwsc_(loc, L"%d", &d);
	line("vwscanf_l.eof", "%d/%d", r, feof(stdin) ? 1 : 0);
	clearerr(stdin);

	/* deprecated rune helpers: offsets into the haystack */
	{
		const char *hay = "abcb";
		const char *p1 = mbrune(hay, 'b');
		const char *p2 = mbrune(hay, 'z');
		const char *p3 = mbrune(hay, 0);
		const char *p4 = mbrrune(hay, 'b');
		const char *p5 = mbrrune(hay, 'z');
		line("mbrune.first_b", "%ld", p1 ? (long)(p1 - hay) : -1L);
		line("mbrune.miss", "%d", p2 != NULL);
		line("mbrune.nul", "%ld", p3 ? (long)(p3 - hay) : -1L);
		line("mbrrune.last_b", "%ld", p4 ? (long)(p4 - hay) : -1L);
		line("mbrrune.miss", "%d", p5 != NULL);
	}
	{
		const char *hay = "abc";
		const char *p1 = mbmb(hay, "bc");
		const char *p2 = mbmb(hay, "z");
		const char *p3 = mbmb(hay, "");
		line("mbmb.bc", "%ld", p1 ? (long)(p1 - hay) : -1L);
		line("mbmb.miss", "%d", p2 != NULL);
		line("mbmb.empty", "%ld", p3 ? (long)(p3 - hay) : -1L);
	}

	/* setrunelocale C/POSIX success (bogus/NULL crash the host) */
	errno = 0;
	r = setrunelocale("C");
	line("setrunelocale.C", "%d/%d", r, errno);
	line_str("setrunelocale.C.enc", _CurrentRuneLocale->__encoding);
	errno = 0;
	r = setrunelocale("POSIX");
	line("setrunelocale.POSIX", "%d/%d", r, errno);
	line_str("setrunelocale.POSIX.enc", _CurrentRuneLocale->__encoding);

	/* setinvalidrune drives the fgetrune invalid result */
	setinvalidrune(42);
	line("setinvalidrune.42", "%ld", (long)_INVALID_RUNE);
	{
		char bad = (char)0x80;
		FILE *f = fmemopen(&bad, 1, "r");
		r = (int)fgetrune(f);
		line("fgetrune.after42", "%d", r);
		fclose(f);
	}
	setinvalidrune(0xfffd);
	line("setinvalidrune.restore", "%ld", (long)_INVALID_RUNE);

	return c118_finish(argc, argv, "C118WP");
}
