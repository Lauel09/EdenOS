/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C110 monetary/wide probe: strfmon/strfmon_l flags, widths and precisions,
 * localeconv in the C locale, nl_langinfo_l, strcoll_l/strxfrm_l, wide
 * printf/scanf conversions, truncation and %n.
 */
#include "C110-probe.h"

#include <errno.h>
#include <langinfo.h>
#include <limits.h>
#include <locale.h>
#include <monetary.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <xlocale.h>

static void
mon(const char *name, const char *fmt, double v)
{
	char buf[128];
	ssize_t r;
	int e;

	memset(buf, 'Z', sizeof buf);
	errno = 0;
	r = strfmon(buf, sizeof buf, fmt, v);
	e = errno;
	buf[sizeof buf - 1] = 0;
	line(name, "r=%zd errno=%d [%s]", r, e, buf);
}

static void
monl(const char *name, locale_t loc, const char *fmt, double v)
{
	char buf[128];
	ssize_t r;
	int e;

	memset(buf, 'Z', sizeof buf);
	errno = 0;
	r = strfmon_l(buf, sizeof buf, loc, fmt, v);
	e = errno;
	buf[sizeof buf - 1] = 0;
	line(name, "r=%zd errno=%d [%s]", r, e, buf);
}

static void
sw(const char *name, const wchar_t *fmt, ...)
{
	wchar_t wbuf[256];
	char buf[512];
	va_list ap;
	int r, i, o = 0;

	for (i = 0; i < 256; i++)
		wbuf[i] = L'Z';
	va_start(ap, fmt);
	errno = 0;
	r = vswprintf(wbuf, 64, fmt, ap);
	va_end(ap);
	for (i = 0; i < 64 && wbuf[i]; i++)
		o += snprintf(buf + o, sizeof buf - (size_t)o, "%lc",
		    (wint_t)wbuf[i]);
	buf[o] = 0;
	line(name, "r=%d errno=%d [%s]", r, errno, buf);
}

static void
sws(const char *name, const wchar_t *input, const wchar_t *fmt, int nargs)
{
	int a = 0, b = 0, c = 0, r, e, i;
	wchar_t ws[32];
	wchar_t wc = 0;

	for (i = 0; i < 32; i++)
		ws[i] = L'Z';
	ws[31] = 0;
	errno = 0;
	if (nargs == 0)
		r = swscanf(input, fmt, &a, &b, &c);
	else if (nargs == 1)
		r = swscanf(input, fmt, &a);
	else if (nargs == 2)
		r = swscanf(input, fmt, &a, ws);
	else
		r = swscanf(input, fmt, &a, &wc);
	e = errno;
	line(name, "r=%d errno=%d a=%d b=%d c=%d ws=%ls wc=%d", r, e, a, b, c,
	    ws, (int)wc);
}

int
main(int argc, char **argv)
{
	struct lconv *lc;
	locale_t loc;
	char xf[64];
	size_t n;
	int i;
	static const int items[] = { CODESET, D_T_FMT, D_FMT, T_FMT, T_FMT_AMPM,
	    AM_STR, PM_STR, RADIXCHAR, THOUSEP, CRNCYSTR, YESEXPR, NOEXPR };

	setlocale(LC_ALL, "C");
	unsetenv("LANG");
	unsetenv("LC_ALL");

	lc = localeconv();
	line("conv.dec", "[%s]", lc->decimal_point);
	line("conv.thou", "[%s] g=[%s]", lc->thousands_sep, lc->grouping);
	line("conv.curr", "[%s] int=[%s]", lc->currency_symbol,
	    lc->int_curr_symbol);
	line("conv.mon", "dp=[%s] ts=[%s] g=[%s]",
	    lc->mon_decimal_point, lc->mon_thousands_sep, lc->mon_grouping);
	line("conv.sign", "[%s] [%s]", lc->positive_sign, lc->negative_sign);
	line("conv.digits", "frac=%d int=%d", lc->frac_digits,
	    lc->int_frac_digits);
	line("conv.pos", "cp=%d sp=%d sign=%d", lc->p_cs_precedes,
	    lc->p_sep_by_space, lc->p_sign_posn);
	line("conv.neg", "cp=%d sp=%d sign=%d", lc->n_cs_precedes,
	    lc->n_sep_by_space, lc->n_sign_posn);

	mon("mon.n", "%n", 1234.56);
	mon("mon.i", "%i", 1234.56);
	mon("mon.neg", "%n", -1234.56);
	mon("mon.paren", "%(n", -1234.56);
	mon("mon.plus", "%+n", 1234.56);
	mon("mon.prec", "%.2n", 1234.5678);
	mon("mon.intprec", "%#5.1n", 1234.5678);
	mon("mon.width", "%15n", 1234.56);
	mon("mon.ljust", "%-15n", 1234.56);
	mon("mon.fill", "%=*15n", 1234.56);
	mon("mon.nogroup", "%^n", 1234.56);
	mon("mon.bang", "%!n", 1234.56);
	mon("mon.minus", "%n", 0.0);
	mon("mon.small", "%n", 0.004);
	mon("mon.huge", "%n", 1e18);
	{
		char small[8];
		ssize_t r;

		errno = 0;
		r = strfmon(small, sizeof small, "%n", 123456789.0);
		line("mon.smallbuf", "r=%zd errno=%d", r, errno);
	}

	loc = newlocale(LC_ALL_MASK, "C", NULL);
	line("mon.newloc", "ok=%d", loc != NULL);
	if (loc) {
		monl("monl.n", loc, "%n", 1234.56);
		for (i = 0; i < (int)(sizeof items / sizeof items[0]); i++) {
			const char *a = nl_langinfo(items[i]);
			const char *b = nl_langinfo_l(items[i], loc);

			line_n("nll.%d", items[i], "same=%d [%s]",
			    a && b && strcmp(a, b) == 0, b ? b : "null");
		}
		line("strcoll_l", "%d", strcoll_l("abc", "abd", loc) < 0);
		n = strxfrm_l(xf, "abc", sizeof xf, loc);
		line("strxfrm_l", "n=%zu s=%s", n, xf);
		freelocale(loc);
	}

	/* wide printf */
	sw("wprintf.basic", L"%d %s %ls %lc %%", 42, "str", L"wide", (wint_t)L'X');
	sw("wprintf.width", L"[%6d] [%-6d] [%06d]", 42, 42, 42);
	sw("wprintf.prec", L"[%.3s] [%.2ls] [%8.3f]", "abcdef", L"wide", 3.14159);
	sw("wprintf.base", L"%#x %#o %+d % d", 255, 8, 5, 5);
	{
		wchar_t wb[8];
		int r, nn = -1;

		r = swprintf(wb, 4, L"abcdef%d%n", 7, &nn);
		line("wprintf.trunc", "r=%d s=%ls n=%d", r, wb, nn);
		r = swprintf(wb, 8, L"ab%ncd", &nn);
		line("wprintf.n", "r=%d s=%ls n=%d", r, wb, nn);
	}

	/* wide scanf */
	sws("wscanf.int", L"  42 abc", L"%d", 1);
	sws("wscanf.ws", L"42 hello", L"%d %ls", 2);
	sws("wscanf.wc", L"42 z", L"%d %lc", 3);
	sws("wscanf.suppress", L"1 2 3", L"%d %*d %d", 2);
	sws("wscanf.short", L"123456 77", L"%3d %d", 2);
	sws("wscanf.mismatch", L"x 5", L"%d %d", 2);
	{
		wchar_t wsb[32];
		int v = 0, nn = -1, r;

		r = swscanf(L"12ab", L"%d%n", &v, &nn);
		line("wscanf.n", "r=%d v=%d n=%d", r, v, nn);
		for (i = 0; i < 32; i++)
			wsb[i] = L'Z';
		wsb[31] = 0;
		r = swscanf(L"abc123", L"%3[a-c]%d", wsb, &v);
		line("wscanf.bracket", "r=%d ws=%ls v=%d", r, wsb, v);
		for (i = 0; i < 32; i++)
			wsb[i] = L'Z';
		wsb[31] = 0;
		r = swscanf(L"xyz7", L"%3[^0-9]%d", wsb, &v);
		line("wscanf.negbracket", "r=%d ws=%ls v=%d", r, wsb, v);
	}

	return c110_finish(argc, argv, "C110-M");
}
