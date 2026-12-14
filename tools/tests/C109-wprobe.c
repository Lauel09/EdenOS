/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C109 wide-char probe: mbrtowc/wcrtomb partial sequences and shift state,
 * mbsrtowcs/wcsrtombs buffers, wcsftime conversions, wcstod, and locale
 * category/newlocale/nl_langinfo behavior.
 */
#include "C109-probe.h"

#include <langinfo.h>
#include <locale.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>
#include <xlocale.h>

static void
mbsplit(const char *name, const char *s)
{
	mbstate_t st;
	wchar_t wc;
	size_t r;
	size_t i, n = strlen(s);

	memset(&st, 0, sizeof st);
	for (i = 0; i < n; i++) {
		char nm[64];

		wc = 0xdead;
		errno = 0;
		r = mbrtowc(&wc, s + i, 1, &st);
		snprintf(nm, sizeof nm, "%s.%zu", name, i);
		if (r == (size_t)-1 || r == (size_t)-2)
			line(nm, "r=%ld errno=%d init=%d", (long)r, errno,
			    mbsinit(&st) != 0);
		else
			line(nm, "r=%ld wc=%x errno=%d init=%d", (long)r,
			    (unsigned)wc, errno, mbsinit(&st) != 0);
	}
}

static void
mbone(const char *name, const char *s)
{
	mbstate_t st;
	wchar_t wc = 0xdead;
	size_t r;

	memset(&st, 0, sizeof st);
	errno = 0;
	r = mbrtowc(&wc, s, strlen(s), &st);
	line(name, "r=%ld wc=%x errno=%d init=%d", (long)r, (unsigned)wc,
	    errno, mbsinit(&st) != 0);
}

static void
wcrt(const char *name, wchar_t wc)
{
	mbstate_t st;
	char buf[16];
	size_t r;

	memset(&st, 0, sizeof st);
	memset(buf, 0, sizeof buf);
	errno = 0;
	r = wcrtomb(buf, wc, &st);
	line(name, "r=%ld errno=%d init=%d", (long)r, errno,
	    mbsinit(&st) != 0);
	if (r != (size_t)-1) {
		char nm[64];

		snprintf(nm, sizeof nm, "%s.b", name);
		line_hex(nm, buf, r);
	}
}

static void
wcsftime_check(const char *name, const wchar_t *fmt, const struct tm *tm,
    size_t sz)
{
	wchar_t wbuf[256];
	char mb[1024];
	size_t r;

	wmemset(wbuf, L'#', sizeof wbuf / sizeof wbuf[0]);
	errno = 0;
	r = wcsftime(wbuf, sz, fmt, tm);
	line(name, "r=%zu errno=%d", r, errno);
	if (r > 0) {
		char nm[64];

		wbuf[r] = 0;
		snprintf(nm, sizeof nm, "%s.s", name);
		if (wcstombs(mb, wbuf, sizeof mb) != (size_t)-1)
			line_str(nm, mb);
	}
}

int
main(int argc, char **argv)
{
	static const char *const seqs[] = {
		"\xc3\xa9", "\xe2\x82\xac", "\xf0\x9f\x98\x80", "\xe6\x97\xa5",
	};
	static const char *const bad[] = {
		"\x80", "\xc0\xaf", "\xed\xa0\x80", "\xf5\x80\x80\x80",
		"\xf0\x9f\x98" "A", "\xe2\x82" "A",
	};
	static const wchar_t wcr[] = {
		L'A', 0, 0x00e9, 0x20ac, 0x1f600, 0xd800, 0x110000, 0x10ffff,
	};
	static const wchar_t *const fmt[] = {
		L"%Y-%m-%d", L"%H:%M:%S", L"%a %A", L"%b %B", L"%p %P",
		L"%j", L"%U %W", L"%c", L"%x", L"%X", L"%Z %z", L"%C %y",
		L"%e %k %l", L"%G %g %V %u", L"%n%t", L"%%", L"plain",
		L"%s", L"%D %T %R %r", L"%F",
	};
	static const nl_item items[] = {
		CODESET, D_T_FMT, D_FMT, T_FMT, T_FMT_AMPM, AM_STR, PM_STR,
		DAY_1, MON_1, RADIXCHAR, THOUSEP, CRNCYSTR, ABDAY_1,
	};
	struct tm tm;
	locale_t loc, dup;
	char *p;
	size_t i;
	mbstate_t st;
	wchar_t wbuf[16];
	const char *src;
	char mb[32];
	int cat;

	setenv("TZ", "UTC0", 1);
	tzset();
	p = setlocale(LC_CTYPE, "UTF-8");
	line_str("loc.utf8", p ? p : "null");
	memset(&tm, 0, sizeof tm);
	tm.tm_year = 124;
	tm.tm_mon = 1;
	tm.tm_mday = 29;
	tm.tm_hour = 13;
	tm.tm_min = 5;
	tm.tm_sec = 9;
	tm.tm_wday = 4;
	tm.tm_yday = 59;
	tm.tm_isdst = 0;

	for (i = 0; i < sizeof seqs / sizeof seqs[0]; i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "mb.seq.%zu", i);
		mbsplit(nm, seqs[i]);
		snprintf(nm, sizeof nm, "mb.one.%zu", i);
		mbone(nm, seqs[i]);
	}
	for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "mb.bad.%zu", i);
		mbsplit(nm, bad[i]);
	}
	memset(&st, 0, sizeof st);
	line("mb.n0", "r=%ld", (long)mbrtowc(wbuf, "A", 0, &st));
	line("mb.empty", "r=%ld", (long)mbrtowc(wbuf, "", 1, &st));
	line("mb.null.st", "r=%ld", (long)mbrtowc(wbuf, "A", 1, NULL));
	mbsplit("mb.carry", "\xe2\x82\xac");

	for (i = 0; i < sizeof wcr / sizeof wcr[0]; i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "wcr.%zu", i);
		wcrt(nm, wcr[i]);
	}

	/* mbsrtowcs: full, then a dst that fills mid-sequence */
	memset(&st, 0, sizeof st);
	src = "a\xc3\xa9\xe2\x82\xac";
	{
		const char *s0 = src;

		memset(wbuf, 0, sizeof wbuf);
		i = mbsrtowcs(wbuf, &src, 8, &st);
		line("mbs.full", "r=%zu src=%ld w0=%x w1=%x w2=%x", i,
		    src ? (long)(src - s0) : -1L, (unsigned)wbuf[0],
		    (unsigned)wbuf[1], (unsigned)wbuf[2]);
	}
	memset(&st, 0, sizeof st);
	src = "a\xc3\xa9\xe2\x82\xac";
	{
		const char *s0 = src;

		memset(wbuf, 0, sizeof wbuf);
		i = mbsrtowcs(wbuf, &src, 2, &st);
		line("mbs.part", "r=%zu src=%ld w0=%x w1=%x init=%d", i,
		    src ? (long)(src - s0) : -1L, (unsigned)wbuf[0],
		    (unsigned)wbuf[1], mbsinit(&st) != 0);
	}

	/* wcsrtombs: full, then a dst too small for the next char */
	{
		const wchar_t *wsrc = L"a\xe9\u20ac";
		const wchar_t *ws0 = wsrc;

		memset(&st, 0, sizeof st);
		memset(mb, 0, sizeof mb);
		i = wcsrtombs(mb, &wsrc, sizeof mb, &st);
		line("wcs.full", "r=%zu src=%ld mb=%02x%02x%02x%02x%02x%02x",
		    i, wsrc ? (long)(wsrc - ws0) : -1L, (unsigned char)mb[0],
		    (unsigned char)mb[1], (unsigned char)mb[2],
		    (unsigned char)mb[3], (unsigned char)mb[4],
		    (unsigned char)mb[5]);
		wsrc = ws0;
		memset(&st, 0, sizeof st);
		memset(mb, 0, sizeof mb);
		i = wcsrtombs(mb, &wsrc, 4, &st);
		line("wcs.part", "r=%zu src=%ld mb=%02x%02x%02x%02x init=%d",
		    i, wsrc ? (long)(wsrc - ws0) : -1L, (unsigned char)mb[0],
		    (unsigned char)mb[1], (unsigned char)mb[2],
		    (unsigned char)mb[3], mbsinit(&st) != 0);
	}

	/* wcstod family */
	{
		static const wchar_t *const wd[] = {
			L"0x1.8p1", L"1e400", L"  12.5x", L"nan", L"",
			L"0x1p-1074",
		};

		for (i = 0; i < sizeof wd / sizeof wd[0]; i++) {
			wchar_t *end = NULL;
			double v;

			errno = 0;
			v = wcstod(wd[i], &end);
			line_n("wcstod.%zu", (int)i, "v=%a errno=%d end=%ld", v,
			    errno, (long)(end - wd[i]));
		}
	}

	for (i = 0; i < sizeof fmt / sizeof fmt[0]; i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "wcsftime.%zu", i);
		wcsftime_check(nm, fmt[i], &tm, 256);
	}
	wcsftime_check("wcsftime.small", L"%Y-%m-%d", &tm, 3);
	wcsftime_check("wcsftime.zero", L"%Y", &tm, 0);

	/* locale */
	p = setlocale(LC_ALL, "C");
	p = setlocale(LC_ALL, NULL);
	line_str("loc.init", p ? p : "null");
	p = setlocale(LC_ALL, "C");
	line_str("loc.set.C", p ? p : "null");
	p = setlocale(LC_ALL, "POSIX");
	line_str("loc.set.POSIX", p ? p : "null");
	errno = 0;
	p = setlocale(LC_ALL, "xx_YY");
	line("loc.set.bad", "ret=%d errno=%d", p != NULL, errno);
	{
		static const int cats[] = { LC_CTYPE, LC_NUMERIC, LC_TIME,
			LC_COLLATE, LC_MONETARY, LC_MESSAGES };

		for (i = 0; i < sizeof cats / sizeof cats[0]; i++) {
			char nm[32];

			snprintf(nm, sizeof nm, "loc.cat.%d", cats[i]);
			p = setlocale(cats[i], NULL);
			line(nm, "q=%s set=%s", p ? p : "null",
			    setlocale(cats[i], "C") ? "ok" : "null");
		}
	}
	unsetenv("LC_ALL");
	setenv("LANG", "C", 1);
	p = setlocale(LC_ALL, "");
	line_str("loc.env.C", p ? p : "null");
	setenv("LANG", "POSIX", 1);
	p = setlocale(LC_ALL, "");
	line_str("loc.env.POSIX", p ? p : "null");
	setlocale(LC_ALL, "C");

	for (i = 0; i < sizeof items / sizeof items[0]; i++) {
		char nm[32];
		const char *s = nl_langinfo(items[i]);

		snprintf(nm, sizeof nm, "nl.%d", (int)items[i]);
		line_str(nm, s ? s : "null");
	}

	line("coll.cmp", "%d", strcoll("abc", "abd") < 0);
	{
		char xf[32];

		i = strxfrm(xf, "abc", sizeof xf);
		line("coll.xfrm", "n=%zu s=%s same=%d", i, xf,
		    strcoll(xf, "abc") == 0);
	}

	loc = newlocale(LC_ALL_MASK, "C", NULL);
	line("nl.new", "ok=%d", loc != NULL);
	if (loc) {
		locale_t old = uselocale(loc);

		line("nl.use", "old=%d", old == LC_GLOBAL_LOCALE);
		line_str("nl.query", querylocale(LC_CTYPE_MASK, loc));
		line_str("nl.query.num", querylocale(LC_NUMERIC_MASK, loc));
		line("nl.conv", "dp=%s", localeconv()->decimal_point);
		dup = duplocale(loc);
		line("nl.dup", "ok=%d same=%d", dup != NULL, dup == loc);
		if (dup)
			freelocale(dup);
		uselocale(LC_GLOBAL_LOCALE);
		freelocale(loc);
	}

	/* per-category: LC_CTYPE governs multibyte conversion */
	setlocale(LC_ALL, "C");
	{
		mbstate_t st2;
		wchar_t wc = 0;

		memset(&st2, 0, sizeof st2);
		errno = 0;
		i = mbrtowc(&wc, "\xc3\xa9", 2, &st2);
		line("loc.ctype.c", "r=%ld errno=%d", (long)i, errno);
		line("loc.ctype.isw", "alpha=%d digit=%d", iswalpha(L'\u00e9') != 0,
		    iswdigit(L'5') != 0);
	}

	/* wave 2: NULL arguments and internal state */
	{
		mbstate_t st2;
		wchar_t wc = 0;
		size_t r;

		memset(&st2, 0, sizeof st2);
		r = mbrtowc(NULL, "\xc3\xa9", 2, &st2);
		line("w2.mb.nullwc", "r=%ld", (long)r);
		r = mbrtowc(&wc, "\xe2", 1, NULL);
		line("w2.mb.nullst.1", "r=%ld", (long)r);
		r = mbrtowc(&wc, "\x82", 1, NULL);
		line("w2.mb.nullst.2", "r=%ld", (long)r);
		r = mbrtowc(&wc, "\xac", 1, NULL);
		line("w2.mb.nullst.3", "r=%ld wc=%x", (long)r, (unsigned)wc);
		memset(&st2, 0, sizeof st2);
		r = mbrlen("\xe2\x82\xac", 3, &st2);
		line("w2.mbrlen", "r=%ld", (long)r);
	}
	{
		mbstate_t st2;
		char b[16];
		size_t r;

		memset(&st2, 0, sizeof st2);
		memset(b, 0, sizeof b);
		r = wcrtomb(NULL, L'X', &st2);
		line("w2.wcr.null", "r=%ld init=%d", (long)r, mbsinit(&st2) != 0);
		memset(b, 0, sizeof b);
		r = wcrtomb(b, L'A', NULL);
		line("w2.wcr.nullst", "r=%ld b=%02x", (long)r, (unsigned char)b[0]);
		line("w2.wctob", "%d %d %d %d", wctob(L'A'), wctob(L'\u00e9'),
		    btowc(0x41), btowc(0xc3));
	}
	{
		const char *src2 = "a\xc3\xa9\xe2\x82\xac";
		const wchar_t *wsrc2 = L"a\xe9\u20ac";
		size_t r;

		memset(&st, 0, sizeof st);
		r = mbsrtowcs(NULL, &src2, 0, &st);
		line("w2.mbs.len", "r=%zu src=%ld", r,
		    (long)(src2 - "a\xc3\xa9\xe2\x82\xac"));
		memset(&st, 0, sizeof st);
		r = wcsrtombs(NULL, &wsrc2, 0, &st);
		line("w2.wcs.len", "r=%zu src=%ld", r,
		    (long)(wsrc2 - L"a\xe9\u20ac"));
	}
	{
		static const wchar_t *const wfmt[] = { L"%E", L"%O", L"%Ec",
		    L"%Od", L"%", L"%q", L"%Ey", L"%OS" };

		for (i = 0; i < sizeof wfmt / sizeof wfmt[0]; i++) {
			char nm[32];

			snprintf(nm, sizeof nm, "w2.wcsftime.%zu", i);
			wcsftime_check(nm, wfmt[i], &tm, 256);
		}
	}
	{
		static const wchar_t *const wd2[] = { L"0x1p-1074", L"1e",
		    L"infinity", L"nan(2)" };

		for (i = 0; i < sizeof wd2 / sizeof wd2[0]; i++) {
			wchar_t *end = NULL;
			double v;

			errno = 0;
			v = wcstod(wd2[i], &end);
			line_n("w2.wcstod.%zu", (int)i, "v=%a errno=%d end=%ld", v,
			    errno, (long)(end - wd2[i]));
		}
	}
	/* wave 2: setlocale categories */
	{
		char longname[300];

		memset(longname, 'a', sizeof longname - 1);
		longname[sizeof longname - 1] = 0;
		p = setlocale(LC_CTYPE, "a/b");
		line("w2.loc.slash", "ret=%d", p != NULL);
		p = setlocale(LC_ALL, ".");
		line("w2.loc.dot", "ret=%d", p != NULL);
		p = setlocale(LC_ALL, "C/UTF-8");
		line_str("w2.loc.path", p ? p : "null");
		errno = 0;
		p = setlocale(LC_ALL, longname);
		line("w2.loc.long", "ret=%d errno=%d", p != NULL, errno);
		p = setlocale(LC_CTYPE, "UTF-8");
		line_str("w2.loc.utf8.ret", p ? p : "null");
		p = setlocale(LC_ALL, NULL);
		line_str("w2.loc.all.after", p ? p : "null");
		p = setlocale(LC_ALL, "C");
		line_str("w2.loc.back", p ? p : "null");
		errno = 0;
		loc = newlocale(LC_CTYPE_MASK, "bogus", (locale_t)0);
		line("w2.nl.bad", "ok=%d errno=%d", loc != NULL, errno);
		if (loc)
			freelocale(loc);
	}

	(void)cat;
	(void)mb;
	return c109_finish(argc, argv, "C109-W");
}
