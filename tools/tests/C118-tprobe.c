/* SPDX-License-Identifier: MPL-2.0 */
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <locale.h>
#include <string.h>
#include <time.h>
#include <xlocale.h>
#include "C118-probe.h"

static void
tm_line(const char *name, struct tm *t)
{
	line(name, "%d/%d/%d/%d/%d/%d/%d/%d/%d", t->tm_year + 1900,
	    t->tm_mon + 1, t->tm_mday, t->tm_hour, t->tm_min, t->tm_sec,
	    t->tm_wday, t->tm_yday, t->tm_isdst);
}

int
main(int argc, char **argv)
{
	struct tm tmv;
	char buf[128];
	time_t t;
	size_t n;
	locale_t cloc;

	setenv("TZ", "UTC0", 1);
	tzset();
	line("tzset.utc0", "%s/%ld/%d", tzname[0] ? tzname[0] : "null",
	    (long)timezone, daylight);
	line("tzset.utc0_second", "%d", tzname[1] != NULL);

	t = 0;
	gmtime_r(&t, &tmv);
	tm_line("gmtime_r.epoch", &tmv);
	line_str("asctime_r.epoch", asctime_r(&tmv, buf));
	localtime_r(&t, &tmv);
	tm_line("localtime_r.epoch_utc0", &tmv);
	line("localtime_r.epoch_zone", "%s/%ld",
	    tmv.tm_zone ? tmv.tm_zone : "null", (long)tmv.tm_gmtoff);

	t = -1;
	gmtime_r(&t, &tmv);
	tm_line("gmtime_r.neg1", &tmv);

	t = 1700000000;
	gmtime_r(&t, &tmv);
	tm_line("gmtime_r.1700000000", &tmv);
	line_str("ctime_r.1700000000_utc0", ctime_r(&t, buf));
	localtime_r(&t, &tmv);
	tm_line("localtime_r.1700000000_utc0", &tmv);

	/* asctime_r on an explicit broken-down value (no TZ involved) */
	memset(&tmv, 0, sizeof(tmv));
	tmv.tm_year = 124;
	tmv.tm_mon = 1;
	tmv.tm_mday = 29;
	tmv.tm_hour = 12;
	tmv.tm_min = 34;
	tmv.tm_sec = 56;
	tmv.tm_wday = 4;
	tmv.tm_yday = 59;
	line_str("asctime_r.leapday", asctime_r(&tmv, buf));

	/* mktime / timegm under UTC0 */
	memset(&tmv, 0, sizeof(tmv));
	tmv.tm_year = 124;
	tmv.tm_mon = 0;
	tmv.tm_mday = 15;
	tmv.tm_hour = 12;
	tmv.tm_isdst = -1;
	t = mktime(&tmv);
	line("mktime.utc0_isdstm1", "%lld", (long long)t);
	tm_line("mktime.utc0_isdstm1.tm", &tmv);
	line("mktime.utc0_zone", "%s", tmv.tm_zone ? tmv.tm_zone : "null");
	memset(&tmv, 0, sizeof(tmv));
	tmv.tm_year = 124;
	tmv.tm_mon = 0;
	tmv.tm_mday = 15;
	tmv.tm_hour = 12;
	tmv.tm_isdst = 1;
	t = mktime(&tmv);
	line("mktime.utc0_isdst1", "%lld/%d", (long long)t, tmv.tm_isdst);
	memset(&tmv, 0, sizeof(tmv));
	tmv.tm_year = 124;
	tmv.tm_mon = 0;
	tmv.tm_mday = 15;
	tmv.tm_hour = 12;
	tmv.tm_isdst = -1;
	t = timegm(&tmv);
	line("timegm.same", "%lld", (long long)t);

	line("difftime.pos", "%f", difftime(1700000100, 1700000000));
	line("difftime.neg", "%f", difftime(1700000000, 1700000100));

	/* strftime_l with an explicit C locale, and plain strftime */
	cloc = newlocale(LC_ALL_MASK, "C", NULL);
	t = 1700000000;
	gmtime_r(&t, &tmv);
	memset(buf, 0, sizeof(buf));
	n = strftime_l(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S %Z %z", &tmv,
	    cloc);
	line("strftime_l.c", "%zu", n);
	line_str("strftime_l.c.str", buf);
	memset(buf, 0, sizeof(buf));
	n = strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S %Z %z", &tmv);
	line("strftime.plain", "%zu", n);
	line_str("strftime.plain.str", buf);
	memset(buf, 0x41, sizeof(buf));
	n = strftime_l(buf, 5, "%Y-%m-%d", &tmv, cloc);
	line("strftime_l.trunc5", "%zu", n);
	line_hex("strftime_l.trunc5.bytes", buf, 8);
	memset(buf, 0x41, sizeof(buf));
	n = strftime(buf, 0, "%Y", &tmv);
	line("strftime.zero", "%zu", n);
	line_hex("strftime.zero.bytes", buf, 4);

	/* clock_gettime shapes (values themselves are host-clock owned) */
	{
		struct timespec ts;
		int r = clock_gettime(CLOCK_REALTIME, &ts);
		line("clock_gettime.realtime_shape", "%d",
		    r == 0 && ts.tv_sec > 0 && ts.tv_nsec >= 0 &&
		    ts.tv_nsec < 1000000000);
		r = clock_gettime(CLOCK_MONOTONIC, &ts);
		line("clock_gettime.monotonic_shape", "%d",
		    r == 0 && ts.tv_sec >= 0 && ts.tv_nsec >= 0 &&
		    ts.tv_nsec < 1000000000);
	}

	return c118_finish(argc, argv, "C118TP");
}
