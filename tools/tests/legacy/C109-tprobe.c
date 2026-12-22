/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C109 time probe: mktime DST gap/overlap normalization, strftime %s/%z/%Z,
 * strptime conversions and mktime round-trips, timegm, boundary epochs.
 */
#include "C109-probe.h"

#include <limits.h>
#include <time.h>

static void
tz(const char *name)
{
	setenv("TZ", name, 1);
	tzset();
}

static void
fmt(const char *name, const char *f, const struct tm *tm)
{
	char buf[256];
	size_t n;

	memset(buf, 0, sizeof buf);
	n = strftime(buf, sizeof buf, f, tm);
	line(name, "n=%zu s=%s", n, buf);
}

static void
mk(const char *name, struct tm t, int isdst)
{
	struct tm w;
	time_t r;
	char buf[128];

	w = t;
	w.tm_isdst = isdst;
	errno = 0;
	r = mktime(&w);
	line(name, "t=%lld errno=%d", (long long)r, errno);
	{
		char nm[64];

		snprintf(nm, sizeof nm, "%s.tm", name);
		line(nm, "%d-%02d-%02dT%02d:%02d:%02d wd=%d yd=%d dst=%d",
		    w.tm_year, w.tm_mon + 1, w.tm_mday, w.tm_hour, w.tm_min,
		    w.tm_sec, w.tm_wday, w.tm_yday, w.tm_isdst);
	}
	if (r != (time_t)-1) {
		struct tm back;
		char nm[64];

		localtime_r(&r, &back);
		strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%S%z|%Z", &back);
		snprintf(nm, sizeof nm, "%s.back", name);
		line(nm, "%s", buf);
	}
}

static struct tm
tmv(int y, int mo, int d, int h, int mi, int s)
{
	struct tm t;

	memset(&t, 0, sizeof t);
	t.tm_year = y - 1900;
	t.tm_mon = mo - 1;
	t.tm_mday = d;
	t.tm_hour = h;
	t.tm_min = mi;
	t.tm_sec = s;
	t.tm_isdst = -1;
	return t;
}

static void
sp(const char *name, const char *s, const char *f)
{
	struct tm t;
	char *end;

	memset(&t, 0, sizeof t);
	t.tm_isdst = -1;
	t.tm_mday = 99;
	t.tm_year = 999;
	end = strptime(s, f, &t);
	line(name, "end=%ld tm=%d-%02d-%02dT%02d:%02d:%02d wd=%d yd=%d dst=%d",
	    end ? (long)(end - s) : -1L, t.tm_year, t.tm_mon + 1, t.tm_mday,
	    t.tm_hour, t.tm_min, t.tm_sec, t.tm_wday, t.tm_yday, t.tm_isdst);
	if (end) {
		struct tm w = t;
		time_t r = mktime(&w);
		char nm[64];

		snprintf(nm, sizeof nm, "%s.mk", name);
		line(nm, "%lld", (long long)r);
	}
}

static void
gt(const char *name, time_t t)
{
	struct tm g, l;
	char gb[64], lb[64];

	memset(&g, 0, sizeof g);
	memset(&l, 0, sizeof l);
	{
		char nm[64];

		snprintf(nm, sizeof nm, "%s.g", name);
		if (gmtime_r(&t, &g) == NULL) {
			line(nm, "null");
		} else {
			strftime(gb, sizeof gb, "%Y-%m-%dT%H:%M:%S", &g);
			line(nm, "%s wd=%d yd=%d", gb, g.tm_wday, g.tm_yday);
		}
		snprintf(nm, sizeof nm, "%s.l", name);
		if (localtime_r(&t, &l) == NULL) {
			line(nm, "null");
		} else {
			strftime(lb, sizeof lb, "%Y-%m-%dT%H:%M:%S%z", &l);
			line(nm, "%s dst=%d", lb, l.tm_isdst);
		}
	}
}

int
main(int argc, char **argv)
{
	static const char *const zones[] = {
		"UTC0", "EST5EDT", "AEST-10AEDT", "IST-5:30", "<+0330>-3:30",
		"PST8PDT",
	};
	size_t i;
	struct tm t;

	for (i = 0; i < sizeof zones / sizeof zones[0]; i++) {
		char nm[40];

		tz(zones[i]);
		t = tmv(2024, 6, 1, 12, 0, 0);
		t.tm_isdst = 0;
		snprintf(nm, sizeof nm, "z.%zu.fmt0", i);
		fmt(nm, "%Z %z", &t);
		t.tm_isdst = 1;
		snprintf(nm, sizeof nm, "z.%zu.fmt1", i);
		fmt(nm, "%Z %z", &t);
		snprintf(nm, sizeof nm, "z.%zu.mk", i);
		mk(nm, tmv(2024, 6, 1, 12, 0, 0), -1);
	}

	tz("EST5EDT");
	mk("gap.neg", tmv(2024, 3, 10, 2, 30, 0), -1);
	mk("gap.0", tmv(2024, 3, 10, 2, 30, 0), 0);
	mk("gap.1", tmv(2024, 3, 10, 2, 30, 0), 1);
	mk("dup.neg", tmv(2024, 11, 3, 1, 30, 0), -1);
	mk("dup.0", tmv(2024, 11, 3, 1, 30, 0), 0);
	mk("dup.1", tmv(2024, 11, 3, 1, 30, 0), 1);
	mk("before", tmv(2024, 3, 10, 1, 59, 59), -1);
	mk("after", tmv(2024, 3, 10, 3, 0, 0), -1);
	mk("leap", tmv(2024, 2, 29, 12, 0, 0), -1);
	mk("sec60", tmv(2024, 6, 1, 12, 0, 60), -1);
	mk("neg.time", tmv(1969, 12, 31, 23, 59, 59), -1);
	mk("y1900", tmv(1900, 1, 1, 0, 0, 0), -1);
	mk("y1970", tmv(1970, 1, 1, 0, 0, 0), -1);
	mk("y2038", tmv(2038, 1, 19, 3, 14, 8), -1);
	mk("y2100", tmv(2100, 3, 1, 0, 0, 0), -1);

	t = tmv(2024, 3, 10, 2, 30, 0);
	t.tm_isdst = -1;
	t.tm_wday = 3;
	t.tm_yday = 200;
	mk("ignore.wd", t, -1);

	tz("AEST-10AEDT");
	mk("s.dup", tmv(2024, 4, 7, 2, 30, 0), -1);
	mk("s.gap", tmv(2024, 10, 6, 2, 30, 0), -1);

	tz("EST5EDT");
	line("tg", "t=%lld", (long long)timegm(&(struct tm){ .tm_year = 124,
	    .tm_mon = 2, .tm_mday = 10, .tm_hour = 2, .tm_min = 30 }));
	gt("gt.0", 0);
	gt("gt.-1", -1);
	gt("gt.max", 2147483647);
	gt("gt.max1", 2147483648LL);
	gt("gt.min", -2147483648LL);
	gt("gt.y9999", 253402300799LL);
	gt("gt.y10000", 253402300800LL);
	gt("gt.y1", -62135596800LL);

	tz("UTC0");
	sp("sp.basic", "2024-03-10 02:30:00", "%Y-%m-%d %H:%M:%S");
	tz("EST5EDT");
	sp("sp.gap", "2024-03-10 02:30:00", "%Y-%m-%d %H:%M:%S");
	sp("sp.z", "2024-06-01 12:00:00 -0400", "%Y-%m-%d %H:%M:%S %z");
	sp("sp.Z", "2024-06-01 12:00:00 EDT", "%Y-%m-%d %H:%M:%S %Z");
	sp("sp.Z.est", "2024-01-01 12:00:00 EST", "%Y-%m-%d %H:%M:%S %Z");
	sp("sp.j", "2024 061", "%Y %j");
	sp("sp.U", "2024 09 4", "%Y %U %w");
	sp("sp.W", "2024 08 4", "%Y %W %w");
	sp("sp.s", "1704067200", "%s");
	sp("sp.p", "2024-06-01 01:05:09 PM", "%Y-%m-%d %I:%M:%S %p");
	sp("sp.part", "2024-06", "%Y-%m");
	sp("sp.fail", "xx", "%Y");
	sp("sp.trail", "2024!", "%Y");

	tz("EST5EDT");
	t = tmv(2024, 1, 1, 0, 0, 0);
	t.tm_isdst = 0;
	fmt("sf.s", "%s", &t);
	t.tm_isdst = 1;
	fmt("sf.s.dst", "%s", &t);
	fmt("sf.misc", "%U %W %V %G %g %u %j %C %y %e %k %l %P", &t);

	/* wave 2 */
	tz("EST5EDT");
	mk("w2.force0", tmv(2024, 6, 1, 12, 0, 0), 0);
	mk("w2.force1", tmv(2024, 1, 1, 12, 0, 0), 1);
	mk("w2.norm", tmv(2024, 13, 40, 25, 61, 61), -1);
	mk("w2.ymax", tmv(INT_MAX, 1, 1, 0, 0, 0), -1);
	line("w2.tg.neg", "t=%lld", (long long)timegm(&(struct tm){
	    .tm_year = 69, .tm_mon = 11, .tm_mday = 31, .tm_hour = 23,
	    .tm_min = 59, .tm_sec = 59 }));
	t = tmv(2024, 1, 1, 0, 0, 0);
	t.tm_isdst = 0;
	fmt("w2.sf.flags", "%_d %-d %0e %10d| %-10d|", &t);
	fmt("w2.sf.ext", "%E %O %q %", &t);
	fmt("w2.sf.plus", "%+", &t);
	sp("w2.sp.zc", "2024-06-01 12:00:00 +05:30", "%Y-%m-%d %H:%M:%S %z");
	sp("w2.sp.zc2", "2024-06-01 12:00:00 -04:30", "%Y-%m-%d %H:%M:%S %z");
	tz("UTC0");
	sp("w2.sp.Zgmt", "2024-06-01 12:00:00 GMT", "%Y-%m-%d %H:%M:%S %Z");
	sp("w2.sp.Cy", "20 24", "%C %y");
	sp("w2.sp.nt", "  \t\n2024", "%n%t %Y");
	sp("w2.sp.j366", "2023 366", "%Y %j");
	sp("w2.sp.Uw", "09 4", "%U %w");
	{
		char out[128];
		struct tm t2;

		memset(&t2, 0, sizeof t2);
		t2.tm_year = 124;
		t2.tm_mon = 5;
		t2.tm_mday = 1;
		t2.tm_hour = 12;
		t2.tm_min = 34;
		t2.tm_sec = 56;
		t2.tm_isdst = -1;
		strftime(out, sizeof out, "%c", &t2);
		sp("w2.sp.c", out, "%c");
		strftime(out, sizeof out, "%x", &t2);
		sp("w2.sp.x", out, "%x");
		strftime(out, sizeof out, "%X", &t2);
		sp("w2.sp.X", out, "%X");
	}
	gt("w2.gt.2p40", 1099511627776LL);
	return c109_finish(argc, argv, "C109-T");
}
