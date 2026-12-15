/* SPDX-License-Identifier: MPL-2.0 */
/* C149-tprobe: locale/multibyte and time-conversion behavior. */
#include <errno.h>
#include <langinfo.h>
#include <limits.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>
#include "C149-probe.h"

/* Exported by libSystem but not declared in the public SDK headers. */
time_t timegm(struct tm *);
time_t timelocal(struct tm *);

static void
locale_checks(void)
{
	const char *r;
	mbstate_t st;
	wchar_t wc;
	char mb[16];
	size_t n;

	line("loc.C", "%s", esc(setlocale(LC_ALL, "C")));
	r = setlocale(LC_ALL, "en_US.UTF-8");
	line("loc.utf8", "%s", esc(r));
	if (r) {
		line("loc.mbcur", "%d %d", (int)MB_CUR_MAX, (int)MB_LEN_MAX);
		line("loc.codeset", "%s", esc(nl_langinfo(CODESET)));
		line("loc.decpt", "%s", esc(localeconv()->decimal_point));
		memset(&st, 0, sizeof st);
		errno = 0;
		n = mbrtowc(&wc, "\xc3\xa9", 2, &st);
		line("mb.valid", "%zu %d errno=%d", n, (int)wc, errno);
		memset(&st, 0, sizeof st);
		errno = 0;
		n = mbrtowc(&wc, "\xc3", 1, &st);
		line("mb.partial", "%zu errno=%d", n, errno);
		n = mbrtowc(&wc, "\xa9", 1, &st);
		line("mb.continue", "%zu %d", n, (int)wc);
		memset(&st, 0, sizeof st);
		errno = 0;
		n = mbrtowc(&wc, "\xff", 1, &st);
		line("mb.invalid", "%zu errno=%d", n, errno);
		memset(&st, 0, sizeof st);
		n = mbrtowc(&wc, "", 1, &st);
		line("mb.nul", "%zu %d", n, (int)wc);
		memset(&st, 0, sizeof st);
		n = wcrtomb(mb, 0xe9, &st);
		line_hex("wcrtomb", mb, n);
		memset(&st, 0, sizeof st);
		errno = 0;
		n = wcrtomb(mb, 0x110000, &st);
		line("wcrtomb.bad", "%zd errno=%d", (ssize_t)n, errno);
		{
			const char *src = "a\xc3\xa9z";
			wchar_t wd[8];
			const char *sp = src;

			memset(wd, 0, sizeof wd);
			n = mbsrtowcs(wd, &sp, 3, &st);
			line("mbsrtowcs", "%zu %d %d %d off=%td", n, (int)wd[0],
			    (int)wd[1], (int)wd[2], sp - src);
			memset(&st, 0, sizeof st);
			line("mbsrtowcs.null", "%zu", mbsrtowcs(NULL, &sp, 0, &st));
		}
		{
			wchar_t wd[4] = { 'a', 0xe9, 'z', 0 };
			const wchar_t *wp = wd;
			char out[16];

			memset(out, 'X', sizeof out);
			memset(&st, 0, sizeof st);
			n = wcsrtombs(out, &wp, 3, &st);
			line("wcsrtombs", "%zu %d", n, wp ? (int)*wp : -1);
			line_hex("wcsrtombs.hex", out, 4);
		}
		{
			wchar_t wd[4] = { 'a', 0xe9, 'z', 0 };
			const wchar_t *wp = wd;
			char out[16];

			memset(&st, 0, sizeof st);
			n = wcsnrtombs(out, &wp, 2, sizeof out, &st);
			line("wcsnrtombs", "%zu off=%td", n, wp - wd);
		}
		{
			const char *src = "abc";
			wchar_t wd[8];

			n = mbstowcs(wd, src, 8);
			line("mbstowcs", "%zu %d", n, (int)wd[2]);
			n = wcstombs(mb, wd, sizeof mb);
			line("wcstombs", "%zu %s", n, mb);
		}
		line("wcwidth", "%d %d %d %d", wcwidth('a'), wcwidth(0xe9),
		    wcwidth(0x4e2d), wcwidth(0x301));
		line("isw", "%d %d %d %d", iswalpha(0xe9) != 0, iswspace(0x3000) != 0,
		    iswdigit('5') != 0, iswpunct('!') != 0);
		line("tow", "%d %d", (int)towlower('A'), (int)towupper(0xe9));
		/* Exact collation weights are locale-table data (ICU on the
		 * host, FreeBSD tables in the guest): pin the shared order
		 * facts, not the weight values. */
		line("strcoll", "%d %d %d %d",
		    strcoll("apple", "banana") < 0,
		    strcoll("banana", "apple") > 0,
		    strcoll("a", "A") <= 0,
		    strcoll("A", "a") >= 0);
		{
			wchar_t wf[128];
			char out[256];

			memset(wf, 0, sizeof wf);
			memset(out, 0, sizeof out);
			n = wcsftime(wf, 128, L"%A|%B|%c", localtime(&(time_t){ 0 }));
			wcstombs(out, wf, sizeof out);
			line("wcsftime", "%zu %s", n, esc(out));
		}
	} else {
		line("loc.mbcur", "%d", (int)MB_CUR_MAX);
		errno = 0;
		memset(&st, 0, sizeof st);
		n = mbrtowc(&wc, "\xc3\xa9", 2, &st);
		line("mb.c.locale", "%zu errno=%d", n, errno);
	}
	line("loc.posix", "%s", esc(setlocale(LC_ALL, "POSIX")));
	line("loc.bad", "%s", esc(setlocale(LC_ALL, "xx_YY.ISO8859-1")));
	line("loc.restore", "%s", esc(setlocale(LC_ALL, "C")));
	line("loc.mbcur.c", "%d", (int)MB_CUR_MAX);
}

static void
fmt_tm(const char *name, const char *fmt, const struct tm *tm)
{
	char buf[256];
	size_t n;

	memset(buf, 'X', sizeof buf);
	n = strftime(buf, sizeof buf, fmt, tm);
	line(name, "%zu %s", n, esc(buf));
}

static void
time_checks(void)
{
	static const time_t epochs[] = { 0, 1234567890, -86400, 951782400,
	    2147483647, 253402300799 };
	struct tm tm;
	int i;

	setenv("TZ", "UTC", 1);
	tzset();
	for (i = 0; i < (int)(sizeof epochs / sizeof epochs[0]); i++) {
		char as[64], cs[64];

		memset(&tm, 0xAA, sizeof tm);
		localtime_r(&epochs[i], &tm);
		asctime_r(&tm, as);
		ctime_r(&epochs[i], cs);
		line_n("time.loc.%d", i, "%d-%02d-%02d %02d:%02d:%02d wd=%d yd=%d dst=%d",
		    tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
		    tm.tm_min, tm.tm_sec, tm.tm_wday, tm.tm_yday, tm.tm_isdst);
		line_n("time.asctime.%d", i, "%s", esc(as));
		line_n("time.ctime.%d", i, "%s", esc(cs));
		memset(&tm, 0xAA, sizeof tm);
		gmtime_r(&epochs[i], &tm);
		line_n("time.gm.%d", i, "%d-%02d-%02d %02d:%02d:%02d",
		    tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
		    tm.tm_min, tm.tm_sec);
		if (epochs[i] >= 0)
			line_n("time.roundtrip.%d", i, "%d",
			    timegm(&tm) == epochs[i]);
	}
	{
		struct tm t = { 0 };

		t.tm_year = 100;
		t.tm_mon = 0;
		t.tm_mday = 1;
		t.tm_hour = 0;
		t.tm_min = 0;
		t.tm_sec = 0;
		t.tm_isdst = -1;
		line("mktime.utc", "%lld isdst=%d", (long long)mktime(&t), t.tm_isdst);
		t.tm_mday = 32;
		line("mktime.norm", "%lld mday=%d mon=%d", (long long)mktime(&t),
		    t.tm_mday, t.tm_mon);
		line("mktime.neg", "%lld", (long long)mktime(&(struct tm){
		    .tm_year = 69, .tm_mon = 11, .tm_mday = 31, .tm_isdst = -1 }));
	}
	{
		struct tm t = { 0 };

		t.tm_year = 99;
		t.tm_mon = 1;
		t.tm_mday = 29;
		line("mktime.leap", "%lld mday=%d", (long long)mktime(&t), t.tm_mday);
	}
	line("difftime", "%.0f %.0f", difftime(100, 40), difftime(40, 100));
	{
		struct timespec ts;

		memset(&ts, 0xAA, sizeof ts);
		line("timespec_get", "%d big=%d frac=%d", timespec_get(&ts, TIME_UTC),
		    ts.tv_sec > 1600000000, ts.tv_nsec >= 0 && ts.tv_nsec < 1000000000);
	}
	{
		time_t t = 0;

		memset(&tm, 0, sizeof tm);
		gmtime_r(&t, &tm);
		fmt_tm("fmt.date", "%Y-%m-%d", &tm);
		fmt_tm("fmt.time", "%H:%M:%S", &tm);
		fmt_tm("fmt.pct", "%j %U %W %w %u", &tm);
		fmt_tm("fmt.names", "%a %A %b %B", &tm);
		fmt_tm("fmt.pad", "%e|%k|%l|%p|%P", &tm);
		fmt_tm("fmt.epoch", "%s", &tm);
		{
			struct tm late;

			gmtime_r(&(time_t){ 1000000000 }, &late);
			fmt_tm("fmt.epoch2", "%s", &late);
			fmt_tm("fmt.tz", "%Z %z", &late);
		}
		fmt_tm("fmt.short", "%F %T %R %D %r", &tm);
		fmt_tm("fmt.misc", "%% %n %t %C %g %G %V", &tm);
		fmt_tm("fmt.bad", "%Q|%", &tm);
		fmt_tm("fmt.size0", "", &tm);
	}
	{
		struct tm t;
		char *end;

		memset(&t, 0, sizeof t);
		end = strptime("2024-02-29 13:14:15", "%Y-%m-%d %H:%M:%S", &t);
		line("strptime.full", "%td y=%d m=%d d=%d %d:%d:%d wd=%d yd=%d",
		    end ? end - "2024-02-29 13:14:15" : -1, t.tm_year + 1900,
		    t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec,
		    t.tm_wday, t.tm_yday);
		memset(&t, 0, sizeof t);
		end = strptime("60", "%j", &t);
		line("strptime.jday", "%td mon=%d mday=%d yd=%d", end ? end - "60" : -1,
		    t.tm_mon, t.tm_mday, t.tm_yday);
		memset(&t, 0, sizeof t);
		end = strptime("12", "%d", &t);
		line("strptime.partial", "%td mday=%d mon=%d y=%d", end ? end - "12" : -1,
		    t.tm_mday, t.tm_mon, t.tm_year);
		memset(&t, 0, sizeof t);
		end = strptime("+0000", "%z", &t);
		line("strptime.zone", "%td gmtoff=%ld", end ? end - "+0000" : -1,
		    (long)t.tm_gmtoff);
		memset(&t, 0, sizeof t);
		end = strptime("Wed", "%a", &t);
		line("strptime.wday", "%td wday=%d", end ? end - "Wed" : -1, t.tm_wday);
		memset(&t, 0, sizeof t);
		end = strptime("xx", "%Y", &t);
		line("strptime.fail", "%td", end ? end - "xx" : -1);
	}
	{
		struct tm t = { 0 };

		t.tm_year = 100;
		t.tm_mday = 1;
		line("timelocal", "%lld", (long long)timelocal(&t));
	}
}

int
main(int argc, char **argv)
{
	setenv("TZ", "UTC", 1);
	tzset();
	locale_checks();
	time_checks();
	return c149_finish(argc, argv, "C149-tprobe");
}
