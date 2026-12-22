/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C102 differential probe 4: libsystem_c time round-trips (TZ=UTC).
 * strftime -> strptime for a battery of formats, with the target tm
 * pre-filled with sentinels so the golden pins exactly which fields
 * each conversion overwrites; strptime edge cases (partial input,
 * trailing text, literal mismatch, %y pivot, %Z/%z, unknown input);
 * gmtime_r/timegm and localtime_r/mktime round-trips.
 *   C102-tprobe                    emit all check lines
 *   C102-tprobe --check <golden> [variants]
 */
#include "C102-probe.h"

#include <stdint.h>
#include <time.h>
#include <unistd.h>

/* Escape control bytes so every value stays on one golden line. */
static void
line_str(const char *name, const char *str)
{
	char tmp[640];
	int off = 0;

	for (; *str && off < 600; str++) {
		unsigned char c = (unsigned char)*str;

		if (c == '\\')
			off += snprintf(tmp + off, sizeof tmp - (size_t)off, "\\\\");
		else if (c == '\n')
			off += snprintf(tmp + off, sizeof tmp - (size_t)off, "\\n");
		else if (c == '\t')
			off += snprintf(tmp + off, sizeof tmp - (size_t)off, "\\t");
		else if (c < 0x20 || c == 0x7f)
			off += snprintf(tmp + off, sizeof tmp - (size_t)off, "\\x%02x", c);
		else
			off += snprintf(tmp + off, sizeof tmp - (size_t)off, "%c", c);
	}
	line(name, "%s", tmp);
}

static void
tm_dump(const char *tag, const struct tm *tm)
{
	line(tag, "y=%d mo=%d d=%d h=%d mi=%d s=%d wd=%d yd=%d dst=%d off=%ld zone=%s",
	    tm->tm_year, tm->tm_mon, tm->tm_mday, tm->tm_hour, tm->tm_min,
	    tm->tm_sec, tm->tm_wday, tm->tm_yday, tm->tm_isdst, tm->tm_gmtoff,
	    tm->tm_zone ? tm->tm_zone : "-");
}

static void
tm_sentinel(struct tm *tm)
{
	memset(tm, 0, sizeof *tm);
	tm->tm_year = 77;
	tm->tm_mon = 6;
	tm->tm_mday = 9;
	tm->tm_hour = 11;
	tm->tm_min = 22;
	tm->tm_sec = 33;
	tm->tm_wday = 5;
	tm->tm_yday = 100;
	tm->tm_isdst = -1;
	tm->tm_gmtoff = 12345;
	tm->tm_zone = "SENT";
}

static void
roundtrip(const char *tag, const char *fmt, int y, int mo, int d, int h, int mi,
    int s)
{
	struct tm tm0, tm1;
	char buf[256], nm[64];
	char *end;

	tm_sentinel(&tm0);
	tm0.tm_year = y;
	tm0.tm_mon = mo;
	tm0.tm_mday = d;
	tm0.tm_hour = h;
	tm0.tm_min = mi;
	tm0.tm_sec = s;
	memset(buf, 'Z', sizeof buf);
	if (strftime(buf, sizeof buf, fmt, &tm0) == 0)
		snprintf(buf, sizeof buf, "(strftime=0)");
	snprintf(nm, sizeof nm, "%s.str", tag);
	line_str(nm, buf);

	tm_sentinel(&tm1);
	end = strptime(buf, fmt, &tm1);
	snprintf(nm, sizeof nm, "%s.end", tag);
	line(nm, "%d:%d", end != NULL, end != NULL ? (int)strlen(end) : -1);
	snprintf(nm, sizeof nm, "%s.tm", tag);
	tm_dump(nm, &tm1);
}

static void
roundtrip_section(void)
{
	roundtrip("rt.iso", "%Y-%m-%d %H:%M:%S", 124, 2, 7, 12, 34, 56);
	roundtrip("rt.isoT", "%Y-%m-%dT%H:%M:%S", 69, 11, 31, 23, 59, 59);
	roundtrip("rt.ctime", "%a %b %e %H:%M:%S %Y", 124, 2, 7, 1, 2, 3);
	roundtrip("rt.httplog", "%d/%b/%Y:%H:%M:%S", 124, 2, 7, 12, 0, 0);
	roundtrip("rt.ampm", "%I:%M:%S %p", 124, 2, 7, 13, 2, 3);
	roundtrip("rt.yday", "%j %Y", 124, 0, 1, 0, 0, 0);
	roundtrip("rt.weekU", "%U %w %Y", 124, 2, 7, 0, 0, 0);
	roundtrip("rt.weekW", "%W %w %Y", 124, 2, 7, 0, 0, 0);
	roundtrip("rt.isoweek", "%G-%V-%u", 124, 2, 7, 0, 0, 0);
	roundtrip("rt.epoch", "%s", 124, 2, 7, 12, 34, 56);
	roundtrip("rt.short", "%F %T", 124, 2, 7, 12, 34, 56);
	roundtrip("rt.us", "%D %r", 124, 2, 7, 13, 2, 3);
	roundtrip("rt.cent", "%C %y", 124, 2, 7, 0, 0, 0);
	roundtrip("rt.plus", "%+", 124, 2, 7, 12, 34, 56);
	roundtrip("rt.ws", "%n%t%Y", 124, 2, 7, 0, 0, 0);
	roundtrip("rt.zone", "%Z %z", 124, 2, 7, 0, 0, 0);
}

static void
parse(const char *tag, const char *str, const char *fmt)
{
	struct tm tm;
	char *end;
	char nm[64];

	tm_sentinel(&tm);
	end = strptime(str, fmt, &tm);
	snprintf(nm, sizeof nm, "%s.end", tag);
	line(nm, "%d:%d", end != NULL, end != NULL ? (int)strlen(end) : -1);
	snprintf(nm, sizeof nm, "%s.tm", tag);
	tm_dump(nm, &tm);
}

static void
strptime_section(void)
{
	parse("sp.trail", "2024-03-07tail", "%Y-%m-%d");
	parse("sp.lit", "2024/03/07", "%Y-%m-%d");
	parse("sp.empty", "", "%Y");
	parse("sp.space", " 2024", " %Y");
	parse("sp.nospace", "2024", " %Y");
	parse("sp.short", "2024-03", "%Y-%m-%d");
	parse("sp.one", "3/7/2024", "%m/%d/%Y");
	parse("sp.e", " 7 2024", "%e %Y");
	parse("sp.y69", "69", "%y");
	parse("sp.y68", "68", "%y");
	parse("sp.y00", "00", "%y");
	parse("sp.pm", "PM", "%p");
	parse("sp.pm2", "01 PM", "%I %p");
	parse("sp.am", "12 AM", "%I %p");
	parse("sp.noon", "12 PM", "%I %p");
	parse("sp.Z.utc", "UTC", "%Z");
	parse("sp.Z.gmt", "GMT", "%Z");
	parse("sp.Z.bad", "XYZ", "%Z");
	parse("sp.z.plus", "+0530", "%z");
	parse("sp.z.minus", "-0800", "%z");
	parse("sp.z.bad", "+05", "%z");
	parse("sp.j", "366", "%j");
	parse("sp.V", "52", "%V");
	parse("sp.mon", "Mar", "%b");
	parse("sp.monfull", "March", "%B");
	parse("sp.monbad", "Marchy", "%b");
	parse("sp.wday", "Thursday", "%A");
	parse("sp.wdaybad", "Thurs", "%A");
	parse("sp.twice", "2024 1999", "%Y %Y");
	parse("sp.pct", "a%b", "a%%b");
	parse("sp.pctbad", "axb", "a%%b");
	parse("sp.case", "2024-03-07", "%Y-%m-%d");
	parse("sp.s", "1700000000", "%s");
}

static void
mktime_section(void)
{
	static const long long ts[] = { 0, 1, -1, 1234567890, -1234567890,
	    2147483648LL, 253402300799LL, -2208988800LL };
	size_t i;

	for (i = 0; i < sizeof ts / sizeof ts[0]; i++) {
		struct tm tm, tm2;
		time_t t = (time_t)ts[i];
		char nm[32];

		memset(&tm, 0, sizeof tm);
		gmtime_r(&t, &tm);
		snprintf(nm, sizeof nm, "mk.gm%zu", i);
		tm_dump(nm, &tm);
		snprintf(nm, sizeof nm, "mk.timegm%zu", i);
		line(nm, "%lld", (long long)timegm(&tm));
		snprintf(nm, sizeof nm, "mk.timegm.again%zu", i);
		line(nm, "%lld", (long long)timegm(&tm));

		memset(&tm2, 0, sizeof tm2);
		localtime_r(&t, &tm2);
		snprintf(nm, sizeof nm, "mk.loc%zu", i);
		tm_dump(nm, &tm2);
		snprintf(nm, sizeof nm, "mk.mktime%zu", i);
		line(nm, "%lld", (long long)mktime(&tm2));
	}

	/* out-of-range fields are normalised by mktime/timegm */
	{
		struct tm tm;

		memset(&tm, 0, sizeof tm);
		tm.tm_year = 124;
		tm.tm_mon = 12;
		tm.tm_mday = 32;
		tm.tm_hour = 25;
		tm.tm_isdst = -1;
		line("mk.norm.timegm", "%lld", (long long)timegm(&tm));
		tm_dump("mk.norm.tm", &tm);

		memset(&tm, 0, sizeof tm);
		tm.tm_year = 124;
		tm.tm_mon = -1;
		tm.tm_mday = 0;
		tm.tm_isdst = -1;
		line("mk.norm2.timegm", "%lld", (long long)timegm(&tm));
		tm_dump("mk.norm2.tm", &tm);
	}

	/* timelocal with TZ=UTC is timegm */
	{
		struct tm tm;

		memset(&tm, 0, sizeof tm);
		tm.tm_year = 100;
		tm.tm_mon = 0;
		tm.tm_mday = 1;
		tm.tm_isdst = -1;
		line("mk.timelocal", "%lld", (long long)timelocal(&tm));
	}
}

int
main(int argc, char **argv)
{
	setenv("TZ", "UTC", 1);
	tzset();
	roundtrip_section();
	strptime_section();
	mktime_section();
	return c102_finish(argc, argv, "C102-T");
}
