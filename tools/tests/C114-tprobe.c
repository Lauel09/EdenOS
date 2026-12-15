/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C114 time/regex _l probe: strftime_l (buffers, names, zone fields),
 * strptime_l (numeric, month/weekday names, partial and failing
 * parses), wcsftime_l, and the regex _l constructors regcomp_l,
 * regncomp_l, regwcomp_l with regerror text. TZ is pinned inside the
 * probe; names must come from the "C" locale object even after the
 * global locale is switched to UTF-8. regwnexec_l is declared in the
 * SDK but has no host symbol (link-undefined on macOS 26), so the wide
 * constructors are pinned by return code and error text only.
 */
#include "C114-probe.h"

#include <locale.h>
#include <regex.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>
#include <xlocale.h>

static locale_t cloc;

static void
tm_line(const char *name, const struct tm *t)
{
	line(name, "%d-%d-%d %d:%d:%d wd%d yd%d isdst%d",
	    t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
	    t->tm_hour, t->tm_min, t->tm_sec, t->tm_wday, t->tm_yday,
	    t->tm_isdst);
}

int
main(int argc, char **argv)
{
	struct tm tmv, out;
	char buf[256];
	wchar_t wb[256];
	size_t n;
	char *rp;
	int rc;

	cloc = newlocale(LC_ALL_MASK, "C", NULL);
	setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
	tzset();
	setlocale(LC_ALL, "UTF-8");

	memset(&tmv, 0, sizeof tmv);
	tmv.tm_year = 124; tmv.tm_mon = 0; tmv.tm_mday = 15;
	tmv.tm_hour = 13; tmv.tm_min = 14; tmv.tm_sec = 15;
	tmv.tm_wday = 1; tmv.tm_yday = 14; tmv.tm_isdst = 0;

	n = strftime_l(buf, sizeof buf, "%Y-%m-%d %H:%M:%S %a %b %Z %z",
	    &tmv, cloc);
	line("t.strftime_l", "%zu/%s", n, buf);

	tmv.tm_isdst = 1;
	tmv.tm_mon = 6; tmv.tm_mday = 15; tmv.tm_yday = 196; tmv.tm_wday = 1;
	n = strftime_l(buf, sizeof buf, "%a %b %h %Z %z %p %I", &tmv, cloc);
	line("t.strftime_l.dst", "%zu/%s", n, buf);
	tmv.tm_isdst = 0;

	n = strftime_l(buf, 0, "%Y-%m-%d", &tmv, cloc);
	line("t.strftime_l.sz0", "%zu", n);
	buf[0] = 'X'; buf[1] = 0;
	n = strftime_l(buf, 1, "%Y-%m-%d", &tmv, cloc);
	line("t.strftime_l.sz1", "%zu/%d", n, buf[0]);
	memset(buf, 'X', sizeof buf);
	n = strftime_l(buf, 4, "%Y-%m-%d", &tmv, cloc);
	line("t.strftime_l.sz4", "%zu/%.3s", n, buf);
	n = strftime_l(buf, sizeof buf, "%s", &tmv, cloc);
	line("t.strftime_l.epochfmt", "%zu/%s", n, buf);
	n = strftime_l(buf, sizeof buf, "", &tmv, cloc);
	line("t.strftime_l.empty", "%zu", n);

	/* global strftime under UTF-8 must match the _l C result here */
	n = strftime(buf, sizeof buf, "%Y-%m-%d %a %b", &tmv);
	line("t.strftime.global", "%zu/%s", n, buf);

	n = wcsftime_l(wb, 256, L"%Y %a %b %Z", &tmv, cloc);
	line("t.wcsftime_l", "%zu/%ls", n, wb);

	/* strptime_l numeric */
	memset(&out, 0, sizeof out);
	rp = strptime_l("2024-02-29 23:59:58", "%Y-%m-%d %H:%M:%S", &out, cloc);
	line("t.strptime_l.num.rp", "%ld", rp ? (long)(rp - "2024-02-29 23:59:58") : -1L);
	tm_line("t.strptime_l.num", &out);

	/* month and weekday names */
	memset(&out, 0, sizeof out);
	rp = strptime_l("29 Feb 2024 Thu", "%d %b %Y %a", &out, cloc);
	line("t.strptime_l.names.rp", "%ld", rp ? (long)(rp - "29 Feb 2024 Thu") : -1L);
	tm_line("t.strptime_l.names", &out);
	memset(&out, 0, sizeof out);
	rp = strptime_l("29 February 2024", "%d %B %Y", &out, cloc);
	line("t.strptime_l.longmonth.rp", "%ld", rp ? (long)(rp - "29 February 2024") : -1L);
	line("t.strptime_l.longmonth", "%d/%d/%d", out.tm_year + 1900,
	    out.tm_mon + 1, out.tm_mday);

	/* partial parse: trailing input, rp stops before it */
	memset(&out, 0, sizeof out);
	rp = strptime_l("2024-01-15xyz", "%Y-%m-%d", &out, cloc);
	line("t.strptime_l.partial.rp", "%ld", rp ? (long)(rp - "2024-01-15xyz") : -1L);
	line("t.strptime_l.partial", "%d/%d/%d", out.tm_year + 1900,
	    out.tm_mon + 1, out.tm_mday);

	/* failing parses */
	memset(&out, 0, sizeof out);
	rp = strptime_l("garbage", "%Y-%m-%d", &out, cloc);
	line("t.strptime_l.bad.rpnull", "%d", rp == NULL);
	rp = strptime_l("2024-13-45", "%Y-%m-%d", &out, cloc);
	line("t.strptime_l.range.rpnull", "%d", rp == NULL);
	line("t.strptime_l.range.vals", "%d/%d/%d", out.tm_year + 1900,
	    out.tm_mon + 1, out.tm_mday);
	rp = strptime_l("", "%Y", &out, cloc);
	line("t.strptime_l.empty.rpnull", "%d", rp == NULL);
	rp = strptime_l("2024", "%Q", &out, cloc);
	line("t.strptime_l.badconv.rpnull", "%d", rp == NULL);

	/* %s epoch and %z zone conversions */
	memset(&out, 0, sizeof out);
	rp = strptime_l("1705312455 +0530", "%s %z", &out, cloc);
	line("t.strptime_l.epoch.rp", "%ld", rp ? (long)(rp - "1705312455 +0530") : -1L);
	tm_line("t.strptime_l.epoch", &out);

	/* regex _l constructors */
	{
		regex_t re;
		regmatch_t m[3];
		char ebuf[128];

		rc = regcomp_l(&re, "a(b+)c", REG_EXTENDED, cloc);
		line("x.regcomp_l.rc", "%d", rc);
		if (rc == 0) {
			rc = regexec(&re, "xabbcyy", 3, m, 0);
			line("x.regcomp_l.exec", "%d/%d,%d/%d,%d",
			    rc, (int)m[0].rm_so, (int)m[0].rm_eo,
			    (int)m[1].rm_so, (int)m[1].rm_eo);
			rc = regexec(&re, "xayy", 3, m, 0);
			line("x.regcomp_l.nomatch", "%d", rc);
			regfree(&re);
		}
		rc = regcomp_l(&re, "a(b+", REG_EXTENDED, cloc);
		line("x.regcomp_l.bad.rc", "%d", rc);
		regerror(rc, NULL, ebuf, sizeof ebuf);
		line_str("x.regcomp_l.bad.err", ebuf);
		if (rc == 0)
			regfree(&re);

		rc = regcomp_l(&re, "a\\(b+\\)c", 0, cloc);
		line("x.regcomp_l.bre.rc", "%d", rc);
		if (rc == 0) {
			rc = regexec(&re, "abbc", 3, m, 0);
			if (rc == 0)
				line("x.regcomp_l.bre.exec", "%d/%d,%d/%d,%d",
				    rc, (int)m[0].rm_so, (int)m[0].rm_eo,
				    (int)m[1].rm_so, (int)m[1].rm_eo);
			else
				line("x.regcomp_l.bre.exec", "%d", rc);
			regfree(&re);
		}

		/* regncomp_l: only first 4 bytes are the pattern "a(b+" */
		rc = regncomp_l(&re, "a(b+)c", 4, REG_EXTENDED, cloc);
		line("x.regncomp_l.rc", "%d", rc);
		regerror(rc, NULL, ebuf, sizeof ebuf);
		line_str("x.regncomp_l.err", ebuf);
		if (rc == 0)
			regfree(&re);

		rc = regncomp_l(&re, "a(b+)cXYZ", 6, REG_EXTENDED, cloc);
		line("x.regncomp_l.ok.rc", "%d", rc);
		if (rc == 0) {
			rc = regexec(&re, "abbc!", 3, m, 0);
			line("x.regncomp_l.ok.exec", "%d/%d,%d/%d,%d",
			    rc, (int)m[0].rm_so, (int)m[0].rm_eo,
			    (int)m[1].rm_so, (int)m[1].rm_eo);
			regfree(&re);
		}

		/* regwcomp_l: rc and error text only (no wide exec symbol) */
		rc = regwcomp_l(&re, L"a(b+)c", REG_EXTENDED, cloc);
		line("x.regwcomp_l.rc", "%d", rc);
		if (rc == 0)
			regfree(&re);
		rc = regwcomp_l(&re, L"a(b+", REG_EXTENDED, cloc);
		line("x.regwcomp_l.bad.rc", "%d", rc);
		regerror(rc, NULL, ebuf, sizeof ebuf);
		line_str("x.regwcomp_l.bad.err", ebuf);
		if (rc == 0)
			regfree(&re);

		/* REG_NEWLINE through the _l constructor */
		rc = regcomp_l(&re, "b$", REG_NEWLINE, cloc);
		line("x.regcomp_l.newline.rc", "%d", rc);
		if (rc == 0) {
			rc = regexec(&re, "ab\ncd", 0, NULL, 0);
			line("x.regcomp_l.newline.exec", "%d", rc);
			regfree(&re);
		}
	}

	return c114_finish(argc, argv, "C114-T");
}
