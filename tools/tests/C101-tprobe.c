/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C101 differential probe 5: libsystem_c time group (gmtime_r/localtime_r,
 * strftime, strptime, mktime/timegm, asctime_r/ctime_r, difftime) with
 * TZ pinned to UTC so the lines do not depend on the host timezone.
 *   C101-tprobe                     emit all check lines
 *   C101-tprobe --check <golden> [variants]
 */
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define MAXKV 2048
struct kv { char name[160]; char val[640]; };
static struct kv emitted[MAXKV];
static struct kv variants[MAXKV];
static int nemitted, nvariants;

static void
line(const char *name, const char *fmt, ...)
{
	char tmp[640];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	if (nemitted < MAXKV) {
		snprintf(emitted[nemitted].name, sizeof(emitted[nemitted].name),
		    "c101t.%s", name);
		snprintf(emitted[nemitted].val, sizeof(emitted[nemitted].val),
		    "%s", tmp);
		nemitted++;
	}
}

static void
load_variants(const char *path)
{
	FILE *f = fopen(path, "r");
	char buf[1024];

	if (!f)
		return;
	while (fgets(buf, sizeof(buf), f)) {
		char *tab, *eq;
		buf[strcspn(buf, "\r\n")] = 0;
		if (buf[0] == '#' || buf[0] == 0)
			continue;
		tab = strchr(buf, '\t');
		if (tab)
			*tab = 0;
		eq = strchr(buf, '=');
		if (!eq || nvariants >= MAXKV)
			continue;
		*eq = 0;
		snprintf(variants[nvariants].name, sizeof(variants[nvariants].name),
		    "%s", buf);
		snprintf(variants[nvariants].val, sizeof(variants[nvariants].val),
		    "%s", eq + 1);
		nvariants++;
	}
	fclose(f);
}

static void
tm_dump(const char *tag, const struct tm *tm)
{
	line(tag, "y=%d mo=%d d=%d h=%d mi=%d s=%d wd=%d yd=%d isdst=%d gmtoff=%ld zone=%s",
	    tm->tm_year, tm->tm_mon, tm->tm_mday, tm->tm_hour, tm->tm_min,
	    tm->tm_sec, tm->tm_wday, tm->tm_yday, tm->tm_isdst, tm->tm_gmtoff,
	    tm->tm_zone ? tm->tm_zone : "-");
}

static void
strf(const char *tag, const struct tm *tm, const char *fmt)
{
	char buf[256];
	size_t n;

	memset(buf, 'Z', sizeof buf);
	n = strftime(buf, sizeof buf, fmt, tm);
	line(tag, "%zu:%s", n, buf);
}

static void
conv_section(void)
{
	struct tm tm;
	time_t t;

	memset(&tm, 0, sizeof tm);
	t = 0;
	gmtime_r(&t, &tm);
	tm_dump("gmtime.0", &tm);

	memset(&tm, 0, sizeof tm);
	t = 1234567890;
	gmtime_r(&t, &tm);
	tm_dump("gmtime.1234567890", &tm);

	memset(&tm, 0, sizeof tm);
	t = -1;
	gmtime_r(&t, &tm);
	tm_dump("gmtime.-1", &tm);

	memset(&tm, 0, sizeof tm);
	t = 1234567890;
	localtime_r(&t, &tm);
	tm_dump("localtime.utc", &tm);
}

static void
strftime_section(void)
{
	struct tm tm;
	time_t t = 1234567890;

	memset(&tm, 0, sizeof tm);
	gmtime_r(&t, &tm);
	strf("strf.dt", &tm, "%Y-%m-%d %H:%M:%S");
	strf("strf.zone", &tm, "%Z|%z");
	strf("strf.names", &tm, "%a|%A|%b|%B");
	strf("strf.num", &tm, "%j|%U|%W|%u|%w|%C|%y|%e");
	strf("strf.epoch", &tm, "%s");
	{
		char buf[64];
		size_t n = strftime(buf, sizeof buf, "%%|%n|%t", &tm);
		size_t i;

		for (i = 0; i < n && i < sizeof buf; i++) {
			if (buf[i] == '\n')
				buf[i] = 'N';
			else if (buf[i] == '\t')
				buf[i] = 'T';
		}
		line("strf.pct", "%zu:%.*s", n, (int)(n < sizeof buf ? n : sizeof buf), buf);
	}
	strf("strf.empty", &tm, "");
	strf("strf.unknown", &tm, "%Q");

	{
		char small[8];
		size_t n;

		memset(small, 'Z', sizeof small);
		n = strftime(small, 4, "%Y-%m-%d", &tm);
		line("strf.trunc", "%zu:%d", n, n == 0 ? 0 : (int)strlen(small));
		n = strftime(NULL, 0, "%Y", &tm);
		line("strf.null", "%zu", n);
	}
}

static void
parse_section(void)
{
	struct tm tm;
	char *end;
	time_t t;

	memset(&tm, 0, sizeof tm);
	end = strptime("2024-03-07 12:34:56", "%Y-%m-%d %H:%M:%S", &tm);
	line("strp.full.end", "%d", end != NULL && *end == 0);
	tm_dump("strp.full", &tm);

	memset(&tm, 0, sizeof tm);
	end = strptime("Mar 07 2024", "%b %d %Y", &tm);
	line("strp.mon.end", "%d", end != NULL && *end == 0);
	tm_dump("strp.mon", &tm);

	memset(&tm, 0, sizeof tm);
	end = strptime("12:34", "%H:%M", &tm);
	line("strp.part", "%d:%d:%d", end != NULL, tm.tm_hour, tm.tm_min);

	memset(&tm, 0, sizeof tm);
	end = strptime("xx", "%H", &tm);
	line("strp.bad", "%d", end == NULL);

	tm.tm_year = 124;
	tm.tm_mon = 2;
	tm.tm_mday = 7;
	tm.tm_hour = 12;
	tm.tm_min = 34;
	tm.tm_sec = 56;
	tm.tm_isdst = 0;
	errno = 0;
	t = mktime(&tm);
	line("mktime.utc", "%lld:%d", (long long)t, errno);
	errno = 0;
	t = timegm(&tm);
	line("timegm", "%lld", (long long)t);

	tm.tm_year = 70;
	tm.tm_mon = 0;
	tm.tm_mday = 1;
	tm.tm_hour = 0;
	tm.tm_min = 0;
	tm.tm_sec = 0;
	line("timegm.0", "%lld", (long long)timegm(&tm));
	line("mktime.0", "%lld", (long long)mktime(&tm));
}

static void
ascii_section(void)
{
	struct tm tm;
	char buf[64];
	time_t t = 1234567890;

	memset(&tm, 0, sizeof tm);
	gmtime_r(&t, &tm);
	memset(buf, 'Z', sizeof buf);
	line("asctime.ret", "%td", asctime_r(&tm, buf) - buf);
	buf[strcspn(buf, "\n")] = 0;
	line("asctime", "%s", buf);

	memset(buf, 'Z', sizeof buf);
	line("ctime.ret", "%td", ctime_r(&t, buf) - buf);
	buf[strcspn(buf, "\n")] = 0;
	line("ctime", "%s", buf);

	line("difftime.pos", "%.0f", difftime(t, 0));
	line("difftime.neg", "%.0f", difftime(0, t));
}

int
main(int argc, char **argv)
{
	int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, nvar = 0, diffs = 0, i;

	if (check)
		load_variants(argc >= 4 ? argv[3] : NULL);
	setenv("TZ", "UTC", 1);
	tzset();
	conv_section();
	strftime_section();
	parse_section();
	ascii_section();

	if (!check) {
		for (i = 0; i < nemitted; i++)
			printf("%s=%s\n", emitted[i].name, emitted[i].val);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char buf[1024];

		if (!f) {
			fprintf(stderr, "C101: cannot open golden %s\n", argv[2]);
			return 2;
		}
		while (fgets(buf, sizeof(buf), f)) {
			char *eq;
			int j, found = 0;

			buf[strcspn(buf, "\r\n")] = 0;
			if (buf[0] == 0 || buf[0] == '#')
				continue;
			eq = strchr(buf, '=');
			if (!eq)
				continue;
			*eq = 0;
			n++;
			for (i = 0; i < nemitted; i++) {
				if (strcmp(emitted[i].name, buf) != 0)
					continue;
				found = 1;
				if (strcmp(emitted[i].val, eq + 1) == 0)
					matched++;
				else {
					for (j = 0; j < nvariants; j++) {
						if (strcmp(variants[j].name, buf) == 0 &&
						    strcmp(variants[j].val, emitted[i].val) == 0) {
							nvar++;
							break;
						}
					}
					if (j == nvariants) {
						diffs++;
						printf("C101-DIFF %s host=%s guest=%s\n",
						    buf, eq + 1, emitted[i].val);
					}
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C101-DIFF %s host=%s guest=(missing)\n",
				    buf, eq + 1);
			}
		}
		fclose(f);
	}
	printf("C101-CHECK %s n=%d matched=%d variants=%d diffs=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, nvar, diffs);
	return diffs == 0 ? 0 : 1;
}
