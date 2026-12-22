/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C107 probe 2: strftime/strptime breadth under fixed POSIX TZ strings
 * (no zoneinfo files needed), mktime/timegm normalization.
 */
#include "C107-probe.h"

#include <time.h>

static void
set_tz(const char *tz)
{
	setenv("TZ", tz, 1);
	tzset();
}

static void
show_tm(const char *name, const struct tm *tm)
{
	line(name, "Y=%d m=%d d=%d H=%d M=%d S=%d wd=%d yd=%d dst=%d off=%ld",
	    tm->tm_year, tm->tm_mon, tm->tm_mday, tm->tm_hour, tm->tm_min,
	    tm->tm_sec, tm->tm_wday, tm->tm_yday, tm->tm_isdst, tm->tm_gmtoff);
}

static void
sf(const char *name, const char *fmt, const struct tm *tm)
{
	char buf[256], nm[160];
	size_t n;

	memset(buf, 'X', sizeof buf);
	n = strftime(buf, sizeof buf, fmt, tm);
	snprintf(nm, sizeof nm, "%s.n", name);
	line(nm, "%zu", n);
	snprintf(nm, sizeof nm, "%s.s", name);
	line_str(nm, buf);
}

static void
sfe(const char *name, size_t sz, const char *fmt, const struct tm *tm)
{
	char buf[8], nm[160];
	size_t n;

	memset(buf, 'X', sizeof buf);
	n = strftime(buf, sz, fmt, tm);
	snprintf(nm, sizeof nm, "%s.n", name);
	line(nm, "%zu", n);
	snprintf(nm, sizeof nm, "%s.b", name);
	line_hex(nm, buf, sizeof buf);
}

static void
probe_strftime(void)
{
	static const char *fmts[] = {
		"%a", "%A", "%b", "%B", "%c", "%C", "%d", "%D", "%e", "%F",
		"%g", "%G", "%h", "%H", "%I", "%j", "%k", "%l", "%m", "%M",
		"%n", "%p", "%P", "%r", "%R", "%s", "%S", "%t", "%T", "%u",
		"%U", "%V", "%w", "%W", "%x", "%X", "%y", "%Y", "%z", "%Z",
		"%%", "%-d", "%_d", "%0e", "%^a", "%^B", "%#a", "%#p",
		"%Ey", "%OH", "%Q", "%", "%E", "%O", "%10Y", "%.3Y", "%OY",
	};
	struct tm tm;
	char nm[64];
	size_t i;

	set_tz("UTC0");
	memset(&tm, 0, sizeof tm);
	tm.tm_sec = 15;
	tm.tm_min = 14;
	tm.tm_hour = 13;
	tm.tm_mday = 29;
	tm.tm_mon = 1;
	tm.tm_year = 124;
	tm.tm_wday = 4;
	tm.tm_yday = 59;
	tm.tm_isdst = 0;
	tm.tm_gmtoff = 0;
	for (i = 0; i < sizeof fmts / sizeof fmts[0]; i++) {
		snprintf(nm, sizeof nm, "sf.%zu", i);
		sf(nm, fmts[i], &tm);
	}
	sfe("sz.0", 0, "%Y", &tm);
	sfe("sz.1", 1, "%Y", &tm);
	sfe("sz.4", 4, "%Y", &tm);
	sfe("sz.5", 5, "%Y", &tm);
	sfe("sz.empty.0", 0, "", &tm);
	sfe("sz.empty.4", 4, "", &tm);
	{
		struct tm o = tm;

		o.tm_yday = 400;
		sf("range.yday", "%j", &o);
		o = tm;
		o.tm_wday = 9;
		sf("range.wday", "%U %W %u %w", &o);
		o = tm;
		o.tm_mon = 13;
		sf("range.mon", "%m %b %B", &o);
		o = tm;
		o.tm_mday = 0;
		sf("range.mday", "%d %e", &o);
		o = tm;
		o.tm_hour = 25;
		sf("range.hour", "%H %I %p", &o);
		o = tm;
		o.tm_year = -1;
		sf("range.year", "%Y %y %C", &o);
		o = tm;
		o.tm_sec = 60;
		sf("range.sec", "%S %T", &o);
	}
	set_tz("EST5EDT");
	{
		struct tm w = tm, s = tm;

		w.tm_mon = 0;
		w.tm_mday = 15;
		w.tm_yday = 14;
		w.tm_wday = 1;
		w.tm_isdst = 0;
		s.tm_mon = 6;
		s.tm_mday = 15;
		s.tm_yday = 196;
		s.tm_wday = 1;
		s.tm_isdst = 1;
		sf("tz.winter", "%z %Z %s %c", &w);
		sf("tz.summer", "%z %Z %s %c", &s);
		w.tm_isdst = -1;
		sf("tz.dstauto.w", "%z %Z %s", &w);
		s.tm_isdst = -1;
		sf("tz.dstauto.s", "%z %Z %s", &s);
	}
	set_tz("UTC0");
}

static void
sp(const char *name, const char *s, const char *fmt)
{
	struct tm tm;
	char *end;
	int off;

	memset(&tm, 0, sizeof tm);
	tm.tm_year = 111;
	tm.tm_mon = 5;
	tm.tm_mday = 6;
	tm.tm_hour = 7;
	tm.tm_min = 8;
	tm.tm_sec = 9;
	tm.tm_wday = 1;
	tm.tm_yday = 100;
	tm.tm_isdst = -1;
	tm.tm_gmtoff = 1234;
	end = strptime(s, fmt, &tm);
	off = end ? (int)(end - s) : -1;
	line(name, "end=%d", off);
	{
		char nm[160];

		snprintf(nm, sizeof nm, "%s.tm", name);
		show_tm(nm, &tm);
	}
}

static void
probe_strptime(void)
{
	static const struct { const char *s, *f; } cases[] = {
		{ "2024-02-29", "%Y-%m-%d" },
		{ "2024-02-29T13:14:15", "%FT%T" },
		{ "03/10/24", "%D" },
		{ " 5", "%e" },
		{ "5", "%e" },
		{ "060", "%j" },
		{ "09 2024", "%U %Y" },
		{ "09 2024", "%W %Y" },
		{ "09 2024", "%V %G" },
		{ "PM", "%p" },
		{ "01:02:03 PM", "%r" },
		{ "01:02 PM", "%I:%M %p" },
		{ "68", "%y" },
		{ "69", "%y" },
		{ "00", "%y" },
		{ "99", "%y" },
		{ "20", "%C" },
		{ "1700000000", "%s" },
		{ "+0530", "%z" },
		{ "-0800", "%z" },
		{ "Z", "%z" },
		{ "+05", "%z" },
		{ "UTC", "%Z" },
		{ "GMT", "%Z" },
		{ "x%y", "%%" },
		{ " 2024", " %Y" },
		{ " \t2024", " %Y" },
		{ "x2024", "%Y" },
		{ "2024rest", "%Y" },
		{ "abc", "" },
		{ "\n\t2024", "%n%t%Y" },
		{ "Thu Feb 29 13:14:15 2024", "%c" },
		{ "02/29/24 13:14:15", "%x %X" },
		{ "tHu fEb", "%a %b" },
		{ "20245", "%Y" },
		{ "13", "%m" },
		{ "0", "%d" },
		{ "24", "%H" },
		{ "2024-xx", "%Y-%m-%d" },
		{ "12:34:56", "%H:%M:%S" },
		{ "12:34", "%H:%M:%S" },
	};
	struct tm tm;
	time_t t;
	char buf[64], nm[64];
	size_t i;

	set_tz("UTC0");
	for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
		snprintf(nm, sizeof nm, "sp.%zu", i);
		sp(nm, cases[i].s, cases[i].f);
	}
	t = 1700000000;
	gmtime_r(&t, &tm);
	strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tm);
	memset(&tm, 0, sizeof tm);
	line("rt.parse", "%d", strptime(buf, "%Y-%m-%d %H:%M:%S", &tm) != NULL);
	line("rt.t", "%lld", (long long)mktime(&tm));
	line("rt.gm", "%lld", (long long)timegm(&tm));
	{
		struct tm norm;

		memset(&norm, 0, sizeof norm);
		norm.tm_year = 124;
		norm.tm_mon = 2;
		norm.tm_mday = 10;
		norm.tm_hour = 2;
		norm.tm_min = 30;
		norm.tm_isdst = -1;
		set_tz("EST5EDT");
		t = mktime(&norm);
		line("mk.gap.t", "%lld", (long long)t);
		show_tm("mk.gap.tm", &norm);
		norm.tm_isdst = 0;
		norm.tm_hour = 2;
		norm.tm_min = 30;
		t = mktime(&norm);
		line("mk.gap2.t", "%lld", (long long)t);
		show_tm("mk.gap2.tm", &norm);
		norm.tm_isdst = -1;
		norm.tm_mon = 10;
		norm.tm_mday = 3;
		norm.tm_hour = 1;
		norm.tm_min = 30;
		t = mktime(&norm);
		line("mk.overlap.t", "%lld", (long long)t);
		show_tm("mk.overlap.tm", &norm);
		memset(&norm, 0, sizeof norm);
		norm.tm_year = 124;
		norm.tm_mon = 2;
		norm.tm_mday = 10;
		norm.tm_hour = 2;
		norm.tm_min = 30;
		norm.tm_isdst = 1;
		t = mktime(&norm);
		line("mk.gap3.t", "%lld", (long long)t);
		show_tm("mk.gap3.tm", &norm);
		set_tz("AEST-10AEDT,M10.1.0,M4.1.0/3");
		memset(&norm, 0, sizeof norm);
		norm.tm_year = 124;
		norm.tm_mon = 3;
		norm.tm_mday = 7;
		norm.tm_hour = 2;
		norm.tm_min = 30;
		norm.tm_isdst = -1;
		t = mktime(&norm);
		line("mk.south.t", "%lld", (long long)t);
		show_tm("mk.south.tm", &norm);
	}
	{
		struct tm norm;

		memset(&norm, 0, sizeof norm);
		norm.tm_year = 124;
		norm.tm_mon = 0;
		norm.tm_mday = 31;
		norm.tm_hour = 23;
		norm.tm_min = 59;
		norm.tm_sec = 60;
		t = timegm(&norm);
		line("tg.leap.t", "%lld", (long long)t);
		show_tm("tg.leap.tm", &norm);
		norm.tm_year = 124;
		norm.tm_mon = 1;
		norm.tm_mday = 30;
		norm.tm_hour = 0;
		norm.tm_min = 0;
		norm.tm_sec = -1;
		t = timegm(&norm);
		line("tg.neg.t", "%lld", (long long)t);
		show_tm("tg.neg.tm", &norm);
	}
	set_tz("UTC0");
}

int
main(int argc, char **argv)
{
	probe_strftime();
	probe_strptime();
	return c107_finish(argc, argv, "C107-T");
}
