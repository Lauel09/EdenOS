/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C105 probe 2: time (tzset/strftime/strptime/mktime DST), getopt/getsubopt,
 * random family. Prints named checks; --check compares with the host golden.
 */
#include "C105-probe.h"

#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void
show_tm(const char *name, const struct tm *tm)
{
	line(name, "y=%d m=%d d=%d H=%d M=%d S=%d wd=%d yd=%d isdst=%d gmtoff=%ld",
	    tm->tm_year, tm->tm_mon, tm->tm_mday, tm->tm_hour, tm->tm_min,
	    tm->tm_sec, tm->tm_wday, tm->tm_yday, tm->tm_isdst, tm->tm_gmtoff);
}

static void
probe_tzset(void)
{
	setenv("TZ", "UTC0", 1);
	tzset();
	line("tz.utc.timezone", "%ld", timezone);
	line("tz.utc.daylight", "%d", daylight);
	line_str("tz.utc.name0", tzname[0]);
	line_str("tz.utc.name1", tzname[1]);
	setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
	tzset();
	line("tz.est.timezone", "%ld", timezone);
	line("tz.est.daylight", "%d", daylight);
	line_str("tz.est.name0", tzname[0]);
	line_str("tz.est.name1", tzname[1]);
	setenv("TZ", "UTC0", 1);
	tzset();
}

static void
probe_strftime(void)
{
	struct tm tm;
	char buf[512];
	static const char *fmts[] = {
		"%Y-%m-%d %H:%M:%S", "%a %A %b %B %p", "%j %U %W %V %G %g",
		"%z %Z %s", "%c", "%x", "%X", "%D", "%F", "%T", "%R", "%r",
		"%e %k %l %C %y", "%5d|%-5d|%05d|%_5d", "%^B|%#p", "%n%%",
	};
	int i;

	memset(&tm, 0, sizeof tm);
	tm.tm_year = 2024 - 1900;
	tm.tm_mon = 1;
	tm.tm_mday = 29;
	tm.tm_hour = 13;
	tm.tm_min = 14;
	tm.tm_sec = 15;
	tm.tm_wday = 4;
	tm.tm_yday = 59;
	tm.tm_isdst = 0;
	setenv("TZ", "UTC0", 1);
	tzset();
	for (i = 0; i < (int)(sizeof fmts / sizeof fmts[0]); i++) {
		char nm[64];
		size_t n;

		buf[0] = 0;
		n = strftime(buf, sizeof buf, fmts[i], &tm);
		snprintf(nm, sizeof nm, "strftime.%d.n", i);
		line(nm, "%zu", n);
		snprintf(nm, sizeof nm, "strftime.%d.v", i);
		line_str(nm, buf);
	}
	setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
	tzset();
	{
		struct tm w = tm, s = tm;

		w.tm_mon = 0; w.tm_yday = 14; w.tm_wday = 1; w.tm_isdst = 0;
		s.tm_mon = 6; s.tm_yday = 196; s.tm_wday = 1; s.tm_isdst = 1;
		strftime(buf, sizeof buf, "%z %Z", &w);
		line_str("strftime.winter", buf);
		strftime(buf, sizeof buf, "%z %Z", &s);
		line_str("strftime.summer", buf);
	}
	setenv("TZ", "UTC0", 1);
	tzset();
}

static void
probe_strptime(void)
{
	struct tm tm;
	char *end;
	const char *s;

	memset(&tm, 0x5a, sizeof tm);
	end = strptime("2024-03-10 02:30:00", "%Y-%m-%d %H:%M:%S", &tm);
	line("strptime.basic.end", "%d", end ? (int)(end - "2024-03-10 02:30:00") : -1);
	show_tm("strptime.basic.tm", &tm);

	memset(&tm, 0, sizeof tm);
	s = "Thu Feb 29 13:14:15 2024";
	end = strptime(s, "%a %b %e %H:%M:%S %Y", &tm);
	line("strptime.ctime.end", "%d", end ? (int)(end - s) : -1);
	show_tm("strptime.ctime.tm", &tm);

	memset(&tm, 0, sizeof tm);
	s = "1700000000";
	end = strptime(s, "%s", &tm);
	line("strptime.epoch.end", "%d", end ? (int)(end - s) : -1);
	show_tm("strptime.epoch.tm", &tm);

	memset(&tm, 0, sizeof tm);
	s = "+0530";
	end = strptime(s, "%z", &tm);
	line("strptime.zone.end", "%d", end ? (int)(end - s) : -1);
	line("strptime.zone.gmtoff", "%ld", tm.tm_gmtoff);
	line("strptime.zone.isdst", "%d", tm.tm_isdst);

	memset(&tm, 0, sizeof tm);
	s = "12x";
	end = strptime(s, "%d", &tm);
	line("strptime.partial", "end=%d d=%d", end ? (int)(end - s) : -1, tm.tm_mday);

	memset(&tm, 0, sizeof tm);
	s = "abc";
	end = strptime(s, "%d", &tm);
	line("strptime.fail", "end=%d", end == NULL ? -1 : (int)(end - s));

	memset(&tm, 0, sizeof tm);
	s = " 7";
	end = strptime(s, "%d", &tm);
	line("strptime.space", "end=%d d=%d", end ? (int)(end - s) : -1, tm.tm_mday);
}

static void
probe_mktime(void)
{
	struct tm tm;
	time_t t;

	setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
	tzset();
	memset(&tm, 0, sizeof tm);
	tm.tm_year = 124; tm.tm_mon = 0; tm.tm_mday = 15; tm.tm_hour = 12;
	tm.tm_isdst = -1;
	t = mktime(&tm);
	line("mktime.winter", "%lld", (long long)t);
	show_tm("mktime.winter.tm", &tm);

	memset(&tm, 0, sizeof tm);
	tm.tm_year = 124; tm.tm_mon = 6; tm.tm_mday = 15; tm.tm_hour = 12;
	tm.tm_isdst = -1;
	t = mktime(&tm);
	line("mktime.summer", "%lld", (long long)t);
	show_tm("mktime.summer.tm", &tm);

	memset(&tm, 0, sizeof tm);
	tm.tm_year = 124; tm.tm_mon = 2; tm.tm_mday = 10; tm.tm_hour = 2;
	tm.tm_min = 30; tm.tm_isdst = 0;
	t = mktime(&tm);
	line("mktime.gap", "%lld", (long long)t);
	show_tm("mktime.gap.tm", &tm);

	memset(&tm, 0, sizeof tm);
	tm.tm_year = 124; tm.tm_mon = 10; tm.tm_mday = 3; tm.tm_hour = 1;
	tm.tm_min = 30; tm.tm_isdst = 0;
	t = mktime(&tm);
	line("mktime.over0", "%lld", (long long)t);
	memset(&tm, 0, sizeof tm);
	tm.tm_year = 124; tm.tm_mon = 10; tm.tm_mday = 3; tm.tm_hour = 1;
	tm.tm_min = 30; tm.tm_isdst = 1;
	t = mktime(&tm);
	line("mktime.over1", "%lld", (long long)t);

	memset(&tm, 0, sizeof tm);
	tm.tm_year = 124; tm.tm_mon = 0; tm.tm_mday = 15; tm.tm_hour = 12;
	tm.tm_isdst = 1;
	t = mktime(&tm);
	line("mktime.badisdst", "%lld", (long long)t);
	show_tm("mktime.badisdst.tm", &tm);

	memset(&tm, 0, sizeof tm);
	tm.tm_year = 124; tm.tm_mon = 1; tm.tm_mday = 29; tm.tm_hour = 13;
	tm.tm_min = 14; tm.tm_sec = 15;
	t = timegm(&tm);
	line("timegm", "%lld", (long long)t);
	show_tm("timegm.tm", &tm);

	setenv("TZ", "UTC0", 1);
	tzset();
	memset(&tm, 0, sizeof tm);
	gmtime_r(&t, &tm);
	show_tm("gmtime_r", &tm);
	memset(&tm, 0, sizeof tm);
	localtime_r(&t, &tm);
	show_tm("localtime_r", &tm);
	line("difftime", "%a", difftime((time_t)100, (time_t)40));
	setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
	tzset();
	memset(&tm, 0, sizeof tm);
	localtime_r(&t, &tm);
	show_tm("localtime_r.est", &tm);
	setenv("TZ", "UTC0", 1);
	tzset();
}

static void
run_getopt(const char *label, int argc, char **argv, const char *optstr)
{
	int c, i;
	int n = 0;

	optind = 1;
	opterr = 0;
#ifdef optreset
	optreset = 1;
#endif
	while ((c = getopt(argc, argv, optstr)) != -1) {
		char nm[64];

		snprintf(nm, sizeof nm, "getopt.%s.%d.c", label, n);
		line(nm, "%c", c);
		snprintf(nm, sizeof nm, "getopt.%s.%d.arg", label, n);
		line_str(nm, optarg ? optarg : "(null)");
		snprintf(nm, sizeof nm, "getopt.%s.%d.ind", label, n);
		line(nm, "%d", optind);
		n++;
	}
	{
		char nm[64];

		snprintf(nm, sizeof nm, "getopt.%s.end", label);
		line(nm, "n=%d ind=%d optopt=%d", n, optind, optopt);
	}
	for (i = optind; i < argc; i++) {
		char nm[64];

		snprintf(nm, sizeof nm, "getopt.%s.rest.%d", label, i);
		line(nm, "%s", argv[i]);
	}
}

static void
probe_getopt(void)
{
	{
		char *av[] = { (char *)"p", (char *)"-a", (char *)"-b", (char *)"bee",
		    (char *)"-cfoo", (char *)"x", (char *)"-d", NULL };
		run_getopt("basic", 7, av, "ab:c::d");
	}
	{
		char *av[] = { (char *)"p", (char *)"-b", NULL };
		run_getopt("missing", 2, av, "ab:");
	}
	{
		char *av[] = { (char *)"p", (char *)"-b", NULL };
		run_getopt("missingcolon", 2, av, ":ab:");
	}
	{
		char *av[] = { (char *)"p", (char *)"-z", (char *)"-a", NULL };
		run_getopt("illegal", 3, av, "ab:");
	}
	{
		char *av[] = { (char *)"p", (char *)"x", (char *)"-a", (char *)"y", NULL };
		run_getopt("permute", 4, av, "a");
	}
	{
		char *av[] = { (char *)"p", (char *)"-a", (char *)"--", (char *)"-b", NULL };
		run_getopt("dashdash", 4, av, "ab:");
	}
	{
		char *av[] = { (char *)"p", (char *)"-", (char *)"-a", NULL };
		run_getopt("dash", 3, av, "a");
	}
	{
		char *av[] = { (char *)"p", (char *)"-c", (char *)"foo", (char *)"-cbar", NULL };
		run_getopt("optarg", 4, av, "c::");
	}
	setenv("POSIXLY_CORRECT", "1", 1);
	{
		char *av[] = { (char *)"p", (char *)"x", (char *)"-a", NULL };
		run_getopt("posix", 3, av, "a");
	}
	unsetenv("POSIXLY_CORRECT");
}

static void
probe_getsubopt(void)
{
	char buf[] = "alpha,beta=1,gamma=,delta,unk=xy";
	char *opts[] = { (char *)"alpha", (char *)"beta", (char *)"delta", NULL };
	char *p = buf, *tok, *value;
	int n = 0;

	while ((tok = strsep(&p, ",")) != NULL) {
		char nm[64];
		int k = getsubopt(&tok, opts, &value);

		snprintf(nm, sizeof nm, "getsubopt.%d.k", n);
		line(nm, "%d", k);
		snprintf(nm, sizeof nm, "getsubopt.%d.v", n);
		line_str(nm, value ? value : "(null)");
		snprintf(nm, sizeof nm, "getsubopt.%d.tok", n);
		line_str(nm, tok ? tok : "(null)");
		n++;
	}
}

static void
probe_random(void)
{
	unsigned short seed[3] = { 0x1111, 0x2222, 0x3333 };
	unsigned short st[3] = { 1, 2, 3 };
	unsigned short *old;
	int i;
	char state[128];

	srand48(0x1234);
	for (i = 0; i < 4; i++)
		line_n("drand48.l%d", i, "%ld", lrand48());
	for (i = 0; i < 2; i++)
		line_n("drand48.m%d", i, "%ld", mrand48());
	for (i = 0; i < 2; i++)
		line_n("drand48.d%d", i, "%a", drand48());

	srand48(7);
	old = seed48(seed);
	line("seed48.old", "%u %u %u", old[0], old[1], old[2]);
	line("seed48.new", "%ld", lrand48());
	lcong48(seed);
	line("lcong48", "%ld", lrand48());

	for (i = 0; i < 3; i++)
		line_n("nrand48.%d", i, "%ld", nrand48(st));
	for (i = 0; i < 2; i++)
		line_n("jrand48.%d", i, "%ld", jrand48(st));
	for (i = 0; i < 2; i++)
		line_n("mrand48.%d", i, "%ld", mrand48());
	for (i = 0; i < 2; i++)
		line_n("erand48.%d", i, "%a", erand48(st));

	srand(1);
	for (i = 0; i < 5; i++)
		line_n("rand.%d", i, "%d", rand());
	srandom(1);
	for (i = 0; i < 5; i++)
		line_n("random.%d", i, "%ld", random());

	{
		unsigned int rs = 1;

		for (i = 0; i < 4; i++)
			line_n("rand_r.%d", i, "%d", rand_r(&rs));
	}

	srandom(42);
	initstate(42, state, sizeof state);
	for (i = 0; i < 3; i++)
		line_n("initstate.%d", i, "%ld", random());
	{
		unsigned long a = arc4random(), b = arc4random();
		int inrange = 1, distinct = 0;
		unsigned seen[10] = { 0 };
		unsigned char buf[16];

		line("arc4.random.ne", "%d", a != b);
		for (i = 0; i < 100; i++) {
			unsigned v = arc4random_uniform(10);

			if (v >= 10)
				inrange = 0;
			else if (!seen[v]) {
				seen[v] = 1;
				distinct++;
			}
		}
		line("arc4.uniform.inrange", "%d", inrange);
		line("arc4.uniform.distinct", "%d", distinct > 1);
		line("arc4.uniform.one", "%u", arc4random_uniform(1));
		memset(buf, 0, sizeof buf);
		arc4random_buf(buf, sizeof buf);
		line("arc4.buf.nonzero", "%d", memcmp(buf, (unsigned char[16]){ 0 }, 16) != 0);
	}
}

int
main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	probe_tzset();
	probe_strftime();
	probe_strptime();
	probe_mktime();
	probe_getopt();
	probe_getsubopt();
	probe_random();
	return c105_finish(argc, argv, "C105-B");
}
