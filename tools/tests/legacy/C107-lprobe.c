/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C107 probe 3: locale category queries/setlocale/localeconv/nl_langinfo and
 * wide-character edges (wcwidth/wcswidth/wcrtomb/mbrtowc/mbsrtowcs).
 */
#include "C107-probe.h"

#include <langinfo.h>
#include <limits.h>
#include <locale.h>
#include <wchar.h>

static void
lc_str(const char *name, const char *s)
{
	char nm[64];

	snprintf(nm, sizeof nm, "%s", name);
	line_str(nm, s ? s : "(null)");
}

static void
probe_locale(void)
{
	static const struct { const char *name; int cat; } cats[] = {
		{ "collate", LC_COLLATE }, { "ctype", LC_CTYPE },
		{ "monetary", LC_MONETARY }, { "numeric", LC_NUMERIC },
		{ "time", LC_TIME }, { "messages", LC_MESSAGES },
	};
	static const struct { const char *name; nl_item item; } nls[] = {
		{ "codeset", CODESET }, { "d_t_fmt", D_T_FMT }, { "d_fmt", D_FMT },
		{ "t_fmt", T_FMT }, { "t_fmt_ampm", T_FMT_AMPM },
		{ "am_str", AM_STR }, { "pm_str", PM_STR },
		{ "radixchar", RADIXCHAR }, { "thousep", THOUSEP },
		{ "yesexpr", YESEXPR }, { "noexpr", NOEXPR },
		{ "abday_1", ABDAY_1 }, { "abday_2", ABDAY_2 }, { "abday_7", ABDAY_7 },
		{ "day_1", DAY_1 }, { "day_7", DAY_7 },
		{ "abmon_1", ABMON_1 }, { "abmon_12", ABMON_12 },
		{ "mon_1", MON_1 }, { "mon_12", MON_12 },
		{ "era", ERA }, { "era_d_t_fmt", ERA_D_T_FMT },
		{ "era_d_fmt", ERA_D_FMT }, { "era_t_fmt", ERA_T_FMT },
		{ "alt_digits", ALT_DIGITS },
	};
	struct lconv *lc;
	char nm[64];
	size_t i;

	lc_str("loc.initial", setlocale(LC_ALL, NULL));
	lc_str("loc.c", setlocale(LC_ALL, "C"));
	for (i = 0; i < sizeof cats / sizeof cats[0]; i++) {
		snprintf(nm, sizeof nm, "loc.cat.%s", cats[i].name);
		lc_str(nm, setlocale(cats[i].cat, NULL));
	}
	lc_str("loc.ctype.c", setlocale(LC_CTYPE, "C"));
	lc_str("loc.ctype.posix", setlocale(LC_CTYPE, "POSIX"));
	line("loc.bad.null", "%d", setlocale(LC_CTYPE, "no_SUCH_locale") == NULL);
	lc_str("loc.after.bad", setlocale(LC_CTYPE, NULL));
	unsetenv("LC_ALL");
	unsetenv("LC_COLLATE");
	unsetenv("LC_CTYPE");
	unsetenv("LC_MONETARY");
	unsetenv("LC_NUMERIC");
	unsetenv("LC_TIME");
	unsetenv("LC_MESSAGES");
	unsetenv("LANG");
	setenv("LC_ALL", "C", 1);
	lc_str("loc.env.lc_all", setlocale(LC_ALL, ""));
	unsetenv("LC_ALL");
	setenv("LANG", "C", 1);
	lc_str("loc.env.lang", setlocale(LC_ALL, ""));
	unsetenv("LANG");
	lc_str("loc.env.none", setlocale(LC_ALL, ""));
	lc_str("loc.back", setlocale(LC_ALL, "C"));

	lc = localeconv();
	line_str("lcv.decimal_point", lc->decimal_point);
	line_str("lcv.thousands_sep", lc->thousands_sep);
	line_str("lcv.grouping", lc->grouping);
	line_str("lcv.int_curr_symbol", lc->int_curr_symbol);
	line_str("lcv.currency_symbol", lc->currency_symbol);
	line_str("lcv.mon_decimal_point", lc->mon_decimal_point);
	line_str("lcv.mon_thousands_sep", lc->mon_thousands_sep);
	line_str("lcv.mon_grouping", lc->mon_grouping);
	line_str("lcv.positive_sign", lc->positive_sign);
	line_str("lcv.negative_sign", lc->negative_sign);
	line("lcv.int_frac_digits", "%d", lc->int_frac_digits);
	line("lcv.frac_digits", "%d", lc->frac_digits);
	line("lcv.p_cs_precedes", "%d", lc->p_cs_precedes);
	line("lcv.p_sep_by_space", "%d", lc->p_sep_by_space);
	line("lcv.n_cs_precedes", "%d", lc->n_cs_precedes);
	line("lcv.n_sep_by_space", "%d", lc->n_sep_by_space);
	line("lcv.p_sign_posn", "%d", lc->p_sign_posn);
	line("lcv.n_sign_posn", "%d", lc->n_sign_posn);
	for (i = 0; i < sizeof nls / sizeof nls[0]; i++) {
		snprintf(nm, sizeof nm, "nl.%s", nls[i].name);
		lc_str(nm, nl_langinfo(nls[i].item));
	}
}

static void
wcx(const char *name, long wc)
{
	line(name, "%d", wcwidth((wchar_t)wc));
}

static void
probe_wide(void)
{
	mbstate_t st;
	char buf[16], nm[64];
	wchar_t w;
	size_t n, i;
	static const long cps[] = {
		0x00, 0x1f, 0x7e, 0x7f, 0x80, 0x9f, 0xa0, 0xad, 0x300, 0x301,
		0x34f, 0x1100, 0x1160, 0x200b, 0x200d, 0x2028, 0x231a, 0x4e00,
		0xfe0f, 0xfeff, 0xfffd, 0x1f1e6, 0x1f600, 0x10ffff, 0x110000,
		0xd800, (long)(wchar_t)-1,
	};

	lc_str("wide.c.name", setlocale(LC_CTYPE, "C"));
	wcx("wide.c.ascii", 'A');
	wcx("wide.c.e9", 0xe9);
	wcx("wide.c.cjk", 0x4e2d);
	lc_str("wide.u.name", setlocale(LC_CTYPE, "C.UTF-8") ? "utf8" : "none");
	for (i = 0; i < sizeof cps / sizeof cps[0]; i++) {
		snprintf(nm, sizeof nm, "wide.u.%04lx", cps[i] & 0xffffff);
		wcx(nm, cps[i]);
	}
	line("wsw.abc", "%d", wcswidth(L"abc", 3));
	line("wsw.mixed", "%d", wcswidth(L"a\u4e2d b", 4));
	line("wsw.comb", "%d", wcswidth(L"a\u0301", 2));
	line("wsw.nl", "%d", wcswidth(L"a\nb", 3));
	line("wsw.empty", "%d", wcswidth(L"", 5));
	line("wsw.n0", "%d", wcswidth(L"abc", 0));
	line("wsw.trunc", "%d", wcswidth(L"a\u4e2d", 1));
	line("wsw.invalid", "%d", wcswidth(L"a\U0010ffff", 2));

	memset(&st, 0, sizeof st);
	{
		static const long wcs[] = { 'A', 0, 0x7f, 0x80, 0x7ff, 0x800,
		    0xd800, 0x10ffff, 0x110000, -1 };

		for (i = 0; i < sizeof wcs / sizeof wcs[0]; i++) {
			errno = 0;
			n = wcrtomb(buf, (wchar_t)wcs[i], &st);
			snprintf(nm, sizeof nm, "wcrtomb.%zu", i);
			if (n == (size_t)-1)
				line(nm, "n=-1 errno=%d", errno);
			else {
				char hx[40];
				size_t k, o = 0;

				for (k = 0; k < n && o < sizeof hx - 3; k++)
					o += (size_t)snprintf(hx + o, sizeof hx - o, "%02x",
					    (unsigned char)buf[k]);
				hx[o] = 0;
				line(nm, "n=%zu %s", n, hx);
			}
		}
	}
	errno = 0;
	line("wcrtomb.null", "%zu", wcrtomb(NULL, L'A', &st));
	line("wcrtomb.null.errno", "%d", errno);
	line("wcrtomb.nullst", "%zu", wcrtomb(buf, L'A', NULL));

	memset(&st, 0, sizeof st);
	{
		static const char *seqs[] = { "A", "\xc3\xa9", "\xe4\xb8\xad",
		    "\xf0\x9f\x98\x80", "\xff", "\0", "" };
		static const size_t lens[] = { 1, 2, 3, 4, 1, 1, 1 };

		for (i = 0; i < sizeof seqs / sizeof seqs[0]; i++) {
			memset(&st, 0, sizeof st);
			errno = 0;
			w = 0xdead;
			n = mbrtowc(&w, seqs[i], lens[i], &st);
			snprintf(nm, sizeof nm, "mbrtowc.%zu", i);
			if (n == (size_t)-1)
				line(nm, "n=-1 errno=%d w=%x", errno, (unsigned)w);
			else
				line(nm, "n=%d w=%x", (int)n, (unsigned)w);
		}
	}
	memset(&st, 0, sizeof st);
	n = mbrtowc(&w, "\xe4\xb8", 2, &st);
	line("mbrtowc.inc.1", "n=%d w=%x", (int)n, (unsigned)w);
	n = mbrtowc(&w, "\xad", 1, &st);
	line("mbrtowc.inc.2", "n=%d w=%x", (int)n, (unsigned)w);
	memset(&st, 0, sizeof st);
	line("mbrtowc.n0", "%d", (int)mbrtowc(&w, "A", 0, &st));
	memset(&st, 0, sizeof st);
	line("mbrlen.A", "%d", (int)mbrlen("A", 1, &st));
	line("mbrlen.inc", "%d", (int)mbrlen("\xe4\xb8", 2, &st));
	errno = 0;
	line("mbrlen.bad", "%d errno=%d", (int)mbrlen("\xff", 1, &st), errno);

	{
		const char *src = "a\xc3\xa9z";
		wchar_t dst[8];

		n = mbstowcs(dst, src, sizeof dst / sizeof dst[0]);
		line("mbstowcs", "n=%d w=%x,%x,%x", (int)n, (unsigned)dst[0],
		    (unsigned)dst[1], (unsigned)dst[2]);
		n = mbstowcs(NULL, src, 0);
		line("mbstowcs.len", "%d", (int)n);
		n = mbstowcs(dst, src, 2);
		line("mbstowcs.part", "n=%d w=%x,%x", (int)n, (unsigned)dst[0],
		    (unsigned)dst[1]);
	}
	{
		wchar_t src[4] = { 'a', 0xe9, 'z', 0 };
		char dst[8];

		memset(dst, 'Q', sizeof dst);
		n = wcstombs(dst, src, sizeof dst);
		line("wcstombs", "n=%d %02x%02x%02x%02x", (int)n,
		    (unsigned char)dst[0], (unsigned char)dst[1],
		    (unsigned char)dst[2], (unsigned char)dst[3]);
		n = wcstombs(NULL, src, 0);
		line("wcstombs.len", "%d", (int)n);
	}
	wctomb(NULL, L'A');
	{
		char c[8];

		memset(c, 0, sizeof c);
		line("wctomb.A", "%d", wctomb(c, L'A'));
		line("wctomb.cjk", "%d", wctomb(c, L'\u4e2d'));
		memset(&st, 0, sizeof st);
		line("mbtowc.A", "%d", mbtowc(&w, "A", 1));
	}
	line("wcscoll", "%d", wcscoll(L"abc", L"abd") < 0);
	{
		wchar_t xf[16];

		n = wcsxfrm(xf, L"abc", 16);
		line("wcsxfrm", "n=%d w=%x,%x,%x", (int)n, (unsigned)xf[0],
		    (unsigned)xf[1], (unsigned)xf[2]);
	}
	setlocale(LC_ALL, "C");
}

int
main(int argc, char **argv)
{
	probe_locale();
	probe_wide();
	return c107_finish(argc, argv, "C107-L");
}
