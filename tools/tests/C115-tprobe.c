/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C115 time/regex probe: timespec_get (bad base leaves the timespec
 * untouched and returns 0), time2posix/posix2time values,
 * clock_gettime_nsec_np shapes, and the plain (non-_l) length-limited
 * and wide regex family: regncomp/regnexec, regwcomp/regwexec,
 * regwncomp/regwnexec with match offsets and limited-length nomatch.
 * regwnexec_l stays unpinned (host link undefined, per C114).
 */
#include "C115-probe.h"

#include <errno.h>
#include <regex.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>

extern time_t time2posix(time_t);
extern time_t posix2time(time_t);

int
main(int argc, char **argv)
{
	struct timespec ts;
	int r;
	size_t i;

	/* timespec_get */
	memset(&ts, 0, sizeof ts);
	r = timespec_get(&ts, TIME_UTC);
	line("t.timespec_get.utc", "%d/%d/%lld", r, ts.tv_sec > 0,
	    (long long)(ts.tv_nsec >= 0 && ts.tv_nsec < 1000000000L));
	ts.tv_sec = 77;
	ts.tv_nsec = 88;
	errno = 0;
	r = timespec_get(&ts, 999);
	line("t.timespec_get.badbase", "%d/%d/%lld/%ld", r, errno,
	    (long long)ts.tv_sec, (long)ts.tv_nsec);
	ts.tv_sec = 77;
	ts.tv_nsec = 88;
	r = timespec_get(&ts, 0);
	line("t.timespec_get.base0", "%d/%lld/%ld", r,
	    (long long)ts.tv_sec, (long)ts.tv_nsec);

	/* time2posix/posix2time table (host: identity on these values) */
	{
		static const long long vals[] = {
			0, 86400, -86400, 1000000000LL, 2000000000LL,
			4102444800LL, -2208988800LL,
		};

		for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
			line_n("t.time2posix.%zu", (int)i, "%lld",
			    (long long)time2posix((time_t)vals[i]));
			line_n("t.posix2time.%zu", (int)i, "%lld",
			    (long long)posix2time((time_t)vals[i]));
		}
	}

	/* clock_gettime_nsec_np shapes (absolute values differ) */
	{
		uint64_t real = clock_gettime_nsec_np(CLOCK_REALTIME);
		uint64_t mono = clock_gettime_nsec_np(CLOCK_MONOTONIC);

		line("t.nsec_np.rt", "%d", real > 0);
		line("t.nsec_np.mono_lt_rt", "%d/%d", mono > 0, mono < real);
	}

	/* regncomp/regnexec */
	{
		regex_t re;
		regmatch_t m[3];
		char ebuf[128];

		r = regncomp(&re, "a(b+)cXYZ", 6, REG_EXTENDED);
		line("r.regncomp", "%d", r);
		if (r == 0) {
			int er = regnexec(&re, "zzabbcXYZ", 9, 3, m, 0);

			line("r.regnexec", "%d/%d,%d/%d,%d/%d,%d", er,
			    (int)m[0].rm_so, (int)m[0].rm_eo,
			    (int)m[1].rm_so, (int)m[1].rm_eo,
			    (int)m[2].rm_so, (int)m[2].rm_eo);
			er = regnexec(&re, "zzabbc", 3, 3, m, 0);
			line("r.regnexec_short", "%d", er);
			er = regnexec(&re, "zzabbc", 6, 3, m, 0);
			line("r.regnexec_full", "%d/%d,%d", er,
			    (int)m[0].rm_so, (int)m[0].rm_eo);
			regfree(&re);
		}
		r = regncomp(&re, "a(b+", 4, REG_EXTENDED);
		line("r.regncomp_unbal_rc", "%d", r);
		if (r != 0) {
			regerror(r, &re, ebuf, sizeof ebuf);
			line_str("r.regncomp_unbal_text", ebuf);
		}
		r = regncomp(&re, "a(b+)c", 6, REG_NEWLINE);
		line("r.regncomp_newline", "%d", r);
		if (r == 0)
			regfree(&re);
	}

	/* regwcomp/regwexec */
	{
		regex_t re;
		regmatch_t m[2];

		r = regwcomp(&re, L"a(b+)c", REG_EXTENDED);
		line("r.regwcomp", "%d", r);
		if (r == 0) {
			int er = regwexec(&re, L"zzabbc", 2, m, 0);

			line("r.regwexec", "%d/%d,%d/%d,%d", er,
			    (int)m[0].rm_so, (int)m[0].rm_eo,
			    (int)m[1].rm_so, (int)m[1].rm_eo);
			er = regwexec(&re, L"zzabbc", 2, m, REG_NOSUB);
			line("r.regwexec_nosub", "%d", er);
			er = regwexec(&re, L"zz", 2, m, 0);
			line("r.regwexec_nomatch", "%d", er);
			regfree(&re);
		}
	}

	/* regwncomp/regwnexec */
	{
		regex_t re;
		regmatch_t m[2];

		r = regwncomp(&re, L"a(b+)cXYZ", 6, REG_EXTENDED);
		line("r.regwncomp", "%d", r);
		if (r == 0) {
			int er = regwnexec(&re, L"zzabbcXYZ", 9, 2, m, 0);

			line("r.regwnexec", "%d/%d,%d/%d,%d", er,
			    (int)m[0].rm_so, (int)m[0].rm_eo,
			    (int)m[1].rm_so, (int)m[1].rm_eo);
			er = regwnexec(&re, L"zzabbc", 3, 2, m, 0);
			line("r.regwnexec_short", "%d", er);
			regfree(&re);
		}
		r = regwncomp(&re, L"a(b+", 4, REG_EXTENDED);
		line("r.regwncomp_unbal_rc", "%d", r);
		if (r == 0)
			regfree(&re);
	}

	return c115_finish(argc, argv, "C115-T");
}
