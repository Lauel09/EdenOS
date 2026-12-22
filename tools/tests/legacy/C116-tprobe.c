/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C116 tprobe: regwncomp_l (limited wide pattern), vfscanf_l from a
 * tmpfile, ftime shapes. regwnexec_l is host-link-undefined (SDK .tbd
 * exports no such symbol) and deliberately not referenced here.
 */
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <regex.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/timeb.h>
#include <wchar.h>
#include <xlocale.h>

#include "C116-probe.h"

/* In SDK .tbd (arm64) but not declared in xlocale/_regex.h; modelled
 * on regncomp_l's signature. Host links and runs it (see C116 doc). */
extern int regwncomp_l(regex_t *, const wchar_t *, size_t, int, locale_t);

static int
wrap_vfscanf_l(FILE *f, locale_t loc, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vfscanf_l(f, loc, fmt, ap);
	va_end(ap);
	return r;
}

static void
test_regwncomp_l(void)
{
	regex_t re;
	regmatch_t m[2];
	locale_t loc = duplocale((locale_t)0);
	int er, x;

	er = regwncomp_l(&re, L"ab+c", 3, REG_EXTENDED, loc);
	line("r.regwncomp_l", "%d", er);
	if (er == 0) {
		x = regwnexec(&re, L"zzabbcXYZ", 9, 2, m, 0);
		line("r.regwncomp_l.exec", "%d/%lld,%lld", x,
		    (long long)m[0].rm_so, (long long)m[0].rm_eo);
		x = regwnexec(&re, L"zzabbc", 3, 2, m, 0);
		line("r.regwncomp_l.exec_short", "%d", x);
		regfree(&re);
	}
	/* length-limited: pattern is just "ab" */
	er = regwncomp_l(&re, L"ab[", 2, REG_EXTENDED, loc);
	line("r.regwncomp_l_limited", "%d", er);
	if (er == 0) {
		x = regwnexec(&re, L"zzab", 4, 1, m, 0);
		line("r.regwncomp_l_limited.exec", "%d/%lld,%lld", x,
		    (long long)m[0].rm_so, (long long)m[0].rm_eo);
		regfree(&re);
	}
	er = regwncomp_l(&re, L"ab[", 3, REG_EXTENDED, loc);
	line("r.regwncomp_l_bad", "%d", er);
	if (er == 0)
		regfree(&re);
	er = regwncomp_l(&re, L"a{2,1}", 6, REG_EXTENDED, loc);
	line("r.regwncomp_l_bad2", "%d", er);
	if (er == 0)
		regfree(&re);
	freelocale(loc);
}

static void
test_vfscanf_l(void)
{
	FILE *f = tmpfile();
	locale_t loc = duplocale((locale_t)0);
	int a = 0, b = 0, r;
	char s[32] = { 0 }, t[32] = { 0 };
	double d = 0;

	if (!f) {
		line("s.tmpfile", "null");
		freelocale(loc);
		return;
	}
	fputs("12 abc 3.5 -7tail", f);
	rewind(f);
	r = wrap_vfscanf_l(f, loc, "%d %s %lf", &a, s, &d);
	line("s.vfscanf_l", "%d/%d/%s/%.1f", r, a, s, d);
	r = wrap_vfscanf_l(f, loc, "%d%s", &b, t);
	line("s.vfscanf_l2", "%d/%d/%s", r, b, t);
	r = wrap_vfscanf_l(f, loc, "%d", &b);
	line("s.vfscanf_l_eof", "%d", r);
	fclose(f);
	/* %i bases and literal mismatch */
	f = tmpfile();
	fputs("0x1f 010 xyz", f);
	rewind(f);
	a = b = 0;
	r = wrap_vfscanf_l(f, loc, "%i %i %d", &a, &b, &b);
	line("s.vfscanf_l_i", "%d/%d/%d/%d", r, a, b, b);
	fclose(f);
	freelocale(loc);
}

static void
test_ftime(void)
{
	struct timeb tb;
	int i;

	memset(&tb, 0, sizeof(tb));
	ftime(&tb);
	line("time.ftime_shape", "%d/%d/%d/%d",
	    tb.time > 0, tb.millitm >= 0 && tb.millitm < 1000,
	    tb.timezone >= -720 && tb.timezone <= 840,
	    tb.dstflag == 0 || tb.dstflag == 1);
	/* second call still sane */
	for (i = 0; i < 3; i++)
		ftime(&tb);
	line("time.ftime_shape2", "%d/%d", tb.time > 0,
	    tb.millitm >= 0 && tb.millitm < 1000);
}

int
main(int argc, char **argv)
{
	test_regwncomp_l();
	test_vfscanf_l();
	test_ftime();
	return c116_finish(argc, argv, "C116TP");
}
