/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C102 differential probe 2: libsystem_c locale/multibyte edge cases.
 * Runs in the C locale and in the built-in C.UTF-8 locale (no locale
 * files are needed on either side): setlocale names, mbrtowc/wcrtomb
 * state machine (partial, invalid, overlong, surrogate sequences),
 * mbsrtowcs/wcsrtombs, mbsnrtowcs/wcsnrtombs, legacy mbtowc/mblen,
 * btowc/wctob, isw*, wcwidth, nl_langinfo, localeconv, strcoll.
 *   C102-lprobe                    emit all check lines
 *   C102-lprobe --check <golden> [variants]
 */
#include "C102-probe.h"

#include <langinfo.h>
#include <limits.h>
#include <locale.h>
#include <stdint.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>

static void
hexstr(const char *name, const char *p, size_t n)
{
	char nm[64];

	snprintf(nm, sizeof nm, "%s", name);
	line_hex(nm, p, n);
}

static void
mbr_section(void)
{
	mbstate_t st;
	wchar_t wc;
	size_t r;
	char buf[8];

	memset(&st, 0, sizeof st);
	wc = 0;
	r = mbrtowc(&wc, "A", 1, &st);
	line("mb.A", "%zu:%x:%d", r, (unsigned)wc, mbsinit(&st));
	wc = 0;
	errno = 0;
	r = mbrtowc(&wc, "\x80", 1, &st);
	line("mb.80", "%zd:%d:%d", (ssize_t)r, errno, mbsinit(&st));
	wc = 0;
	r = mbrtowc(&wc, "", 1, &st);
	line("mb.nul", "%zu:%x", r, (unsigned)wc);
	r = mbrtowc(&wc, NULL, 0, &st);
	line("mb.reset", "%zu:%d", r, mbsinit(&st));
	r = mbrtowc(&wc, "A", 0, &st);
	line("mb.n0", "%zd", (ssize_t)r);
	r = mbrlen("A", 1, &st);
	line("mb.len", "%zu", r);
	r = mbrlen("\xc3", 1, &st);
	line("mb.len.part", "%zd", (ssize_t)r);

	/* UTF-8 multi-byte, fed byte by byte through the state */
	memset(&st, 0, sizeof st);
	r = mbrtowc(&wc, "\xc3", 1, &st);
	line("mb.part1", "%zd:%d", (ssize_t)r, mbsinit(&st));
	r = mbrtowc(&wc, "\xa9", 1, &st);
	line("mb.part2", "%zu:%x:%d", r, (unsigned)wc, mbsinit(&st));

	{
		static const char *seq[] = {
			"\xc3\xa9", "\xe4\xb8\xad", "\xf0\x9f\x98\x80",
			"\xc0\x80", "\xed\xa0\x80", "\xf8\x88\x80\x80\x80",
			"\xf4\x90\x80\x80", "\xe4\xb8", "\xff",
		};
		size_t i;

		for (i = 0; i < sizeof seq / sizeof seq[0]; i++) {
			char nm[32];

			memset(&st, 0, sizeof st);
			wc = 0;
			errno = 0;
			r = mbrtowc(&wc, seq[i], strlen(seq[i]) + 1, &st);
			snprintf(nm, sizeof nm, "mb.seq%zu", i);
			line(nm, "%zd:%x:%d", (ssize_t)r, (unsigned)wc, errno);
		}
	}

	/* wcrtomb */
	memset(&st, 0, sizeof st);
	r = wcrtomb(buf, L'A', &st);
	line("wc.A", "%zu:%d", r, buf[0]);
	memset(&st, 0, sizeof st);
	errno = 0;
	r = wcrtomb(buf, 0x100, &st);
	line("wc.100", "%zd:%d", (ssize_t)r, errno);
	memset(&st, 0, sizeof st);
	r = wcrtomb(buf, L'\0', &st);
	line("wc.nul", "%zu:%d", r, buf[0]);
	memset(buf, 0, sizeof buf);
	memset(&st, 0, sizeof st);
	errno = 0;
	r = wcrtomb(buf, 0xe9, &st);
	line("wc.e9", "%zd:%d", (ssize_t)r, errno);
	hexstr("wc.e9.hex", buf, r == (size_t)-1 ? 0 : r);
	memset(buf, 0, sizeof buf);
	memset(&st, 0, sizeof st);
	errno = 0;
	r = wcrtomb(buf, 0x1f600, &st);
	line("wc.emoji", "%zd:%d", (ssize_t)r, errno);
	hexstr("wc.emoji.hex", buf, r == (size_t)-1 ? 0 : r);
	memset(&st, 0, sizeof st);
	errno = 0;
	r = wcrtomb(buf, 0x110000, &st);
	line("wc.big", "%zd:%d", (ssize_t)r, errno);
	memset(&st, 0, sizeof st);
	errno = 0;
	r = wcrtomb(buf, 0xd800, &st);
	line("wc.surr", "%zd:%d", (ssize_t)r, errno);

	/* legacy interfaces */
	line("lg.mbtowc", "%d", mbtowc(&wc, "A", 1));
	line("lg.mbtowc.nul", "%d", mbtowc(&wc, "", 1));
	line("lg.mbtowc.reset", "%d", mbtowc(NULL, NULL, 0));
	line("lg.mblen", "%d", mblen("AB", 2));
	line("lg.mblen.nul", "%d", mblen("", 1));
	{
		wchar_t w = 0;
		int k = mbtowc(&w, "\xc3\xa9", 2);

		line("lg.mbtowc.e9", "%d:%x", k, (unsigned)w);
	}
	line("lg.wctomb", "%d", wctomb(buf, L'A'));
	line("lg.wctomb.e9", "%d", wctomb(buf, 0xe9));

	/* conversions */
	{
		wchar_t ws[16];
		char bs[16];
		size_t k;

		errno = 0;
		k = mbstowcs(ws, "h\xc3\xa9llo", 16);
		line("cv.mbstowcs", "%zd:%d", (ssize_t)k, errno);
		k = mbstowcs(ws, "a\x80", 16);
		line("cv.mbstowcs.bad", "%zd:%d", (ssize_t)k, errno);
		k = wcstombs(bs, L"h\xe9llo", sizeof bs);
		line("cv.wcstombs", "%zd:%d", (ssize_t)k, errno);
		k = wcstombs(bs, L"a\x100", sizeof bs);
		line("cv.wcstombs.bad", "%zd:%d", (ssize_t)k, errno);
	}

	/* btowc / wctob */
	line("bt.A", "%x", (unsigned)btowc('A'));
	line("bt.80", "%x", (unsigned)btowc(0x80));
	line("wt.A", "%x", (unsigned)wctob(L'A'));
	line("wt.e9", "%x", (unsigned)wctob(0xe9));

	/* MB_CUR_MAX */
	line("curmax", "%d", (int)MB_CUR_MAX);
}

static void
mbsrtowcs_section(void)
{
	mbstate_t st;
	wchar_t ws[16];
	char bs[16];
	const char *src;
	wchar_t *wsrc;
	size_t r;

	memset(&st, 0, sizeof st);
	src = "a\xc3\xa9" "b";
	r = mbsrtowcs(ws, &src, 16, &st);
	line("ms.basic", "%zu:%td:%d", r, src ? src - "a\xc3\xa9" "b" : -1,
	    mbsinit(&st));

	memset(&st, 0, sizeof st);
	src = "ab\x80z";
	r = mbsrtowcs(ws, &src, 16, &st);
	line("ms.bad", "%zu:%d:%d", r, src ? *src : -1, errno);

	memset(&st, 0, sizeof st);
	src = "abcdef";
	r = mbsrtowcs(ws, &src, 3, &st);
	line("ms.part", "%zu:%d", r, src ? *src : -1);

	memset(&st, 0, sizeof st);
	wsrc = L"a\xe9z";
	r = wcsrtombs(bs, (const wchar_t **)&wsrc, sizeof bs, &st);
	line("ws.basic", "%zu:%x", r, (unsigned)(wsrc ? *wsrc : 0));

	memset(&st, 0, sizeof st);
	wsrc = L"ab\x100z";
	errno = 0;
	r = wcsrtombs(bs, (const wchar_t **)&wsrc, sizeof bs, &st);
	line("ws.bad", "%zd:%x:%d", (ssize_t)r, (unsigned)(wsrc ? *wsrc : 0), errno);

	/* BSD extensions */
	memset(&st, 0, sizeof st);
	src = "abcdef";
	r = mbsnrtowcs(ws, &src, 4, 16, &st);
	line("mn.basic", "%zu:%d:%x", r, src ? *src : -1, (unsigned)ws[3]);

	memset(&st, 0, sizeof st);
	wsrc = L"abcd";
	r = wcsnrtombs(bs, (const wchar_t **)&wsrc, 3, sizeof bs, &st);
	line("wn.basic", "%zu:%x:%d", r, (unsigned)(wsrc ? *wsrc : 0), bs[3]);
}

static void
ctype_section(void)
{
	static const unsigned wc[] = {
	    'A', 'z', '0', ' ', '!', '\t', 0x7f, 0x80, 0xa0, 0xad, 0xe9,
	    0xdf, 0x100, 0x301, 0x34f, 0x370, 0x378, 0x5d0, 0x660, 0x903,
	    0xe01, 0x1680, 0x200b, 0x200c, 0x200d, 0x2010, 0x2013, 0x2028,
	    0x2029, 0x231a, 0x25b6, 0x2603, 0x2e80, 0x3000, 0x3001, 0x3042,
	    0x4e2d, 0xac00, 0xf900, 0xfe30, 0xff01, 0xffe0, 0xfffd, 0x1f1e6,
	    0x1f600, 0x1d7d8, 0x20000, 0xe000, 0x10ffff
	};
	size_t i;

	for (i = 0; i < sizeof wc / sizeof wc[0]; i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "ct.%zu", i);
		line(nm, "%x:%d%d%d%d%d%d%d%d%d%d:%d:%d", wc[i],
		    iswalpha((wint_t)wc[i]) != 0, iswdigit((wint_t)wc[i]) != 0,
		    iswspace((wint_t)wc[i]) != 0, iswprint((wint_t)wc[i]) != 0,
		    iswupper((wint_t)wc[i]) != 0, iswlower((wint_t)wc[i]) != 0,
		    iswpunct((wint_t)wc[i]) != 0, iswgraph((wint_t)wc[i]) != 0,
		    iswxdigit((wint_t)wc[i]) != 0, iswblank((wint_t)wc[i]) != 0,
		    wcwidth((wchar_t)wc[i]),
		    wcswidth((const wchar_t[]){ wc[i], 0 }, 1));
	}
}

static void
locale_section(void)
{
	line("lc.init", "%s", setlocale(LC_ALL, NULL));
	line("lc.C", "%s", setlocale(LC_ALL, "C"));
	line("lc.POSIX", "%s", setlocale(LC_ALL, "POSIX"));
	line("lc.bad", "%s", setlocale(LC_ALL, "no_SUCH_locale.UTF-8") ? "ok" : "null");
	line("lc.bad.ctype", "%s", setlocale(LC_CTYPE, "no_SUCH_locale.UTF-8") ? "ok" : "null");
	setlocale(LC_ALL, "C");
	line("lc.codeset.C", "%s", nl_langinfo(CODESET));
	line("lc.ctype.C", "%s", setlocale(LC_CTYPE, NULL));
	line("lc.utf8", "%s", setlocale(LC_CTYPE, "C.UTF-8"));
	line("lc.codeset.U", "%s", nl_langinfo(CODESET));
	line("lc.all.after.ctype", "%s", setlocale(LC_NUMERIC, NULL));

	/* "" consults the environment; clear it first */
	unsetenv("LC_ALL");
	unsetenv("LC_CTYPE");
	unsetenv("LANG");
	unsetenv("LANGUAGE");
	setlocale(LC_ALL, "C");
	line("lc.empty", "%s", setlocale(LC_ALL, ""));

	setlocale(LC_ALL, "C");
	{
		struct lconv *lc = localeconv();

		line("lcv.C", "%s|%s|%s|%s|%s|%s|%s", lc->decimal_point,
		    lc->thousands_sep, lc->grouping, lc->int_curr_symbol,
		    lc->currency_symbol, lc->mon_decimal_point, lc->negative_sign);
		line("lch.C", "%s|%d|%d|%d", lc->positive_sign, lc->frac_digits,
		    lc->p_cs_precedes, lc->n_sep_by_space);
		line("strcoll.C", "%d", strcoll("abc", "abd"));
		line("strcoll.C2", "%d", strcoll("Z", "a"));
		{
			char xf[64];
			size_t k = strxfrm(xf, "abc", sizeof xf);

			line("strxfrm.C", "%zu:%d", k, xf[0] == 'a' && xf[1] == 'b' && xf[2] == 'c');
		}
	}

	setlocale(LC_ALL, "C.UTF-8");
	{
		struct lconv *lc = localeconv();

		line("lcv.U", "%s|%s|%s", lc->decimal_point, lc->thousands_sep,
		    lc->mon_decimal_point);
		line("strcoll.U", "%d", strcoll("abc", "abd"));
		line("strcoll.U2", "%d", strcoll("Z", "a"));
		line("strcoll.U3", "%d", strcoll("\xe9", "f"));
	}
	line("lc.back", "%s", setlocale(LC_ALL, "C"));
}

int
main(int argc, char **argv)
{
	locale_section();
	mbr_section();
	mbsrtowcs_section();
	ctype_section();

	strcpy(c102_pre, "u8.");
	/* LC_CTYPE only: the image ships no locale files for the other
	 * categories, so LC_ALL would fail and roll LC_CTYPE back to C. */
	setlocale(LC_CTYPE, "C.UTF-8");
	mbr_section();
	mbsrtowcs_section();
	ctype_section();
	c102_pre[0] = 0;

	return c102_finish(argc, argv, "C102-L");
}
