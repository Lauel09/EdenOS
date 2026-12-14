/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C109 numeric parsing/formatting probe: strtod/strtof/strtold hex floats,
 * subnormals, ERANGE, endptr; strtol family bases and overflow; printf %a
 * and positional/width/precision edges; sscanf numeric conversions.
 */
#include "C109-probe.h"

#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
#include <wchar.h>

static void
fmtline(const char *name, const char *fmt, ...)
{
	char buf[512];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	line_str(name, buf);
}

static void
pd(const char *name, const char *s)
{
	char *end = NULL;
	double v;

	errno = 0;
	v = strtod(s, &end);
	line(name, "v=%a errno=%d end=%ld", v, errno, (long)(end - s));
}

static void
pf(const char *name, const char *s)
{
	char *end = NULL;
	float v;

	errno = 0;
	v = strtof(s, &end);
	line(name, "v=%a errno=%d end=%ld", (double)v, errno, (long)(end - s));
}

static void
pld(const char *name, const char *s)
{
	char *end = NULL;
	long double v;

	errno = 0;
	v = strtold(s, &end);
	line(name, "v=%La errno=%d end=%ld", v, errno, (long)(end - s));
}

static void
pl(const char *name, const char *s, int base)
{
	char *end = NULL;
	long v;

	errno = 0;
	v = strtol(s, &end, base);
	line(name, "v=%ld errno=%d end=%ld", v, errno, (long)(end - s));
}

static void
pul(const char *name, const char *s, int base)
{
	char *end = NULL;
	unsigned long v;

	errno = 0;
	v = strtoul(s, &end, base);
	line(name, "v=%lu errno=%d end=%ld", v, errno, (long)(end - s));
}

static void
pll(const char *name, const char *s, int base)
{
	char *end = NULL;
	long long v;

	errno = 0;
	v = strtoll(s, &end, base);
	line(name, "v=%lld errno=%d end=%ld", v, errno, (long)(end - s));
}

static void
pull(const char *name, const char *s, int base)
{
	char *end = NULL;
	unsigned long long v;

	errno = 0;
	v = strtoull(s, &end, base);
	line(name, "v=%llu errno=%d end=%ld", v, errno, (long)(end - s));
}

static void
pe(const char *name, const char *s)
{
	char *end = NULL;
	double v;

	errno = 0;
	v = strtod(s, &end);
	line(name, "v=%a val=%d errno=%d", v, v == 0 ? 0 : (isinf(v) ? (v < 0 ? -2 : 2) :
	    (isnan(v) ? 3 : (fpclassify(v) == FP_SUBNORMAL ? 4 : 1))), errno);
}

int
main(int argc, char **argv)
{
	static const char *const dbl[] = {
		"0x1.8p1", "0x1p-1074", "0x1p-1075", "0x1.fffffffffffffp1023",
		"0x1p+1024", "1e-400", "-1e400", "1e400", "infinity", "-INF",
		"nan", "nan(42)", "  +12.5xyz", "", ".5", "5.", "0x", "0x.",
		"1e", "1e+", "  ", "2.2250738585072011e-308", "4.9406564584124654e-324",
		"1.7976931348623157e308", "-0", "+0.0e0", "0x0.fffffffffffff8p-1022",
	};
	static const char *const flt[] = {
		"0x1p-149", "0x1p-150", "1e-50", "3.4028235e38", "3.5e38",
		"0x1.fffffep127", "1.17549435e-38", "0x1p-126",
	};
	static const char *const ldb[] = {
		"0x1.8p1", "0x1p-1074", "1e-400", "1e400",
	};
	static const struct { const char *s; int base; } lng[] = {
		{"123", 10}, {"  -0x10", 0}, {"010", 0}, {"0b101", 0}, {"zz", 36},
		{"9223372036854775807", 10}, {"9223372036854775808", 10},
		{"-9223372036854775808", 10}, {"-9223372036854775809", 10},
		{"0x8000000000000000", 16}, {"1010", 2}, {"777", 8}, {"abc", 10},
		{"+", 10}, {"-", 10}, {"  +42", 10}, {"0xg", 16},
	};
	static const struct { const char *s; int base; } ulng[] = {
		{"-1", 10}, {"18446744073709551615", 10}, {"18446744073709551616", 10},
		{"0xffffffffffffffff", 0}, {"0x10000000000000000", 16}, {"-0", 10},
	};
	static const struct { double v; const char *fmt; } pr[] = {
		{1.0, "%a"}, {0.1, "%a"}, {1.5, "%a"}, {-0.0, "%a"}, {0.0, "%a"},
		{DBL_MIN, "%a"}, {DBL_MAX, "%a"}, {5e-324, "%a"}, {INFINITY, "%a"},
		{-INFINITY, "%a"}, {NAN, "%a"}, {1.5, "%.0a"}, {1.5, "%.3a"},
		{1.5, "%10a"}, {1.5, "%-10a|"}, {1.5, "%+a"}, {1.5, "% a"},
		{1.5, "%010a"}, {1.5, "%#a"}, {1.5, "%#.0a"}, {1.5, "%.20a"},
		{0.1, "%g"}, {0.0001, "%g"}, {123456789.0, "%g"}, {1e-5, "%g"},
		{1e-5, "%e"}, {123456789.0, "%e"}, {0.5, "%.0f"}, {1.5, "%.0f"},
		{2.5, "%.0f"}, {0.125, "%.2f"}, {1e300, "%f"}, {1.0, "%#g"},
		{100000.0, "%.0g"}, {1.0, "%*d"}, {1.0, "%-*d|"},
	};
	static const struct { const char *in; const char *fmt; } sc[] = {
		{"  -42x", "%d"}, {"0x1f", "%i"}, {"017", "%i"}, {"0xff", "%x"},
		{"777", "%o"}, {"-1", "%u"}, {"1.5e3", "%f"}, {"0x1p3", "%f"},
		{"nan", "%lf"}, {"inf", "%lf"}, {"12345", "%3d"}, {"7 8", "%*d %d"},
		{"abc123", "%[a-z]"}, {"abc123", "%[^0-9]"}, {"a5", "a%d"},
		{"b5", "a%d"}, {"5", "%d %d"}, {"  12  ", "%d%n"}, {"1,2", "%d,%d"},
		{"0x10", "%2x"}, {"-0.5", "%lf"}, {"1e", "%lf"}, {"  0x1.8p1", "%lf"},
	};
	char buf[128];
	size_t i;
	int n;

	for (i = 0; i < sizeof dbl / sizeof dbl[0]; i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "d.%zu", i);
		pd(nm, dbl[i]);
	}
	for (i = 0; i < sizeof flt / sizeof flt[0]; i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "f.%zu", i);
		pf(nm, flt[i]);
	}
	for (i = 0; i < sizeof ldb / sizeof ldb[0]; i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "ld.%zu", i);
		pld(nm, ldb[i]);
	}
	for (i = 0; i < sizeof lng / sizeof lng[0]; i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "l.%zu", i);
		pl(nm, lng[i].s, lng[i].base);
		snprintf(nm, sizeof nm, "ll.%zu", i);
		pll(nm, lng[i].s, lng[i].base);
	}
	for (i = 0; i < sizeof ulng / sizeof ulng[0]; i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "u.%zu", i);
		pul(nm, ulng[i].s, ulng[i].base);
		snprintf(nm, sizeof nm, "ull.%zu", i);
		pull(nm, ulng[i].s, ulng[i].base);
	}
	for (i = 0; i < sizeof pr / sizeof pr[0]; i++) {
		char nm[32];

		snprintf(nm, sizeof nm, "p.%zu", i);
		if (strchr(pr[i].fmt, '*') != NULL)
			fmtline(nm, pr[i].fmt, (int)pr[i].v, 5);
		else
			fmtline(nm, pr[i].fmt, pr[i].v);
	}
	for (i = 0; i < sizeof sc / sizeof sc[0]; i++) {
		char nm[32];
		int r, pos = -1;
		long lv = 0;
		double dv = 0;
		float fv = 0;
		char sv[64] = "";

		if (strstr(sc[i].fmt, "%d") && strchr(sc[i].fmt, '%') != strrchr(sc[i].fmt, '%'))
			r = sscanf(sc[i].in, sc[i].fmt, &n, &lv, &pos);
		else if (strstr(sc[i].fmt, "%d") && strstr(sc[i].fmt, "%n"))
			r = sscanf(sc[i].in, sc[i].fmt, &n, &pos);
		else if (strstr(sc[i].fmt, "%lf"))
			r = sscanf(sc[i].in, sc[i].fmt, &dv);
		else if (strstr(sc[i].fmt, "%f"))
			r = sscanf(sc[i].in, sc[i].fmt, &fv);
		else if (strstr(sc[i].fmt, "%[") )
			r = sscanf(sc[i].in, sc[i].fmt, sv);
		else
			r = sscanf(sc[i].in, sc[i].fmt, &n);
		snprintf(nm, sizeof nm, "s.%zu", i);
		line(nm, "r=%d n=%d lv=%ld pos=%d d=%a f=%a s=%s", r, n, lv, pos, dv, (double)fv, sv);
	}

	n = snprintf(buf, 5, "%a", 1.5);
	line("trunc.a", "n=%d s=%s", n, buf);
	n = snprintf(buf, sizeof buf, "%2$a %1$g", 1.5, 0.25);
	fmtline("pos.a", "%s", buf);
	n = snprintf(buf, sizeof buf, "%1$*2$d|%1$d", 7, 4);
	fmtline("pos.star", "%s", buf);
	fmtline("misc.hhd", "%hhd %hd %jd %td %zd", 300, 70000, (intmax_t)-5,
	    (ptrdiff_t)9, (ssize_t)11);
	fmtline("misc.huge", "%200.150f", 1.0);

	/* wave 2: printf flags/precision/positional edges */
	fmtline("w2.o0", "%#o", 0);
	fmtline("w2.x0", "%#x", 0);
	fmtline("w2.sp", "% d", 5);
	fmtline("w2.pu", "%+u", 5u);
	fmtline("w2.hhd", "%hhd", 128);
	fmtline("w2.hd", "%hd", 32768);
	fmtline("w2.hhu", "%hhu", -1);
	fmtline("w2.p05s", "%05.2s", "abc");
	fmtline("w2.p3d", "%.3d", 7);
	fmtline("w2.hx0", "%#.0x", 0);
	fmtline("w2.ho0", "%#.0o", 0);
	fmtline("w2.plus", "%+ d", 5);
	fmtline("w2.lj", "%-+05d|", 42);
	fmtline("w2.s05", "% 05d", 42);
	fmtline("w2.star", "%*.*f", 10, 3, 3.14159);
	fmtline("w2.pos", "%2$d %1$d %2$d", 7, 8);
	fmtline("w2.posf", "%1$*2$.*3$f", 1.2345, 8, 2);
	fmtline("w2.c", "%1$c", 'A');
	fmtline("w2.a0", "%.0a", 0.0);
	fmtline("w2.ah", "%#a", 0.0);
	fmtline("w2.a010", "%010.3a", -1.5);
	fmtline("w2.aL", "%La", 1.5L);
	n = snprintf(buf, 5, "%d", 1234);
	fmtline("w2.exact", "n=%d s=%s", n, buf);
	n = snprintf(buf, 4, "%d", 1234);
	fmtline("w2.short", "n=%d s=%s", n, buf);

	/* wave 2: strtod/strtol edges */
	pd("w2.d.nan0", "nan()");
	pd("w2.d.nanx", "nan(abc)");
	pd("w2.d.nanhex", "NAN(0x10)");
	pd("w2.d.infi", "infi");
	pd("w2.d.in", "in");
	pd("w2.d.1e", "1e");
	pd("w2.d.0x1p", "0x1p");
	pd("w2.d.0x1.8p", "0x1.8p");
	pd("w2.d.0X1P2", "0X1P+2");
	pd("w2.d.negz", "-0x0p-1");
	pd("w2.d.hugeexp", "0x1p99999");
	pd("w2.d.denormdec", "0.000000000000000000000000000000000000000000001e-10");
	pf("w2.f.mid1", "0x1.000001p0");
	pf("w2.f.mid2", "0x1.000003p0");
	pf("w2.f.int", "16777217");
	pf("w2.f.max", "0x1.fffffffp127");
	pld("w2.ld.max", "0x1.fffffffffffffp1023");
	pl("w2.l.0x", "0x", 0);
	pl("w2.l.m", "  -", 10);
	pll("w2.ll.08", "08", 0);
	pull("w2.ull.neg", "-1", 10);
	pull("w2.ull.0x", "0x", 0);

	/* wave 2: scanf edges */
	{
		char ca = 0, cb = 0;
		int k = 0, pos = -1, r;
		unsigned u = 0;
		void *vp = NULL;
		double dd = 0;
		char ws[16] = "";
		wchar_t wc = 0;

		r = sscanf("ab", "%c%c", &ca, &cb);
		line("w2.s.cc", "r=%d a=%c b=%c", r, ca, cb);
		r = sscanf("abc", "%2c", &ca);
		line("w2.s.2c", "r=%d a=%c", r, ca);
		r = sscanf("]", "%[^]]", ws);
		line("w2.s.br", "r=%d s=%s", r, ws);
		r = sscanf("]", "%[]]", ws);
		line("w2.s.br2", "r=%d s=%s", r, ws);
		r = sscanf("0x1234", "%p", &vp);
		line("w2.s.p", "r=%d p=%p", r, vp);
		r = sscanf("0", "%i", &k);
		line("w2.s.i0", "r=%d k=%d", r, k);
		r = sscanf("12 x", "%d %n %d", &k, &pos, &u);
		line("w2.s.nmid", "r=%d k=%d pos=%d u=%u", r, k, pos, u);
		r = sscanf("", "%d", &k);
		line("w2.s.eof", "r=%d", r);
		r = sscanf("x", "%d", &k);
		line("w2.s.bad", "r=%d", r);
		r = sscanf("0x1.8p1", "%a", &dd);
		line("w2.s.a", "r=%d d=%a", r, dd);
		r = sscanf("12345", "%3d%n", &k, &pos);
		line("w2.s.w3n", "r=%d k=%d pos=%d", r, k, pos);
		r = swscanf(L"42", L"%d", &k);
		line("w2.s.sw", "r=%d k=%d", r, k);
		r = swscanf(L"A", L"%lc", &wc);
		line("w2.s.wlc", "r=%d wc=%x", r, (unsigned)wc);
	}
	(void)n;
	return c109_finish(argc, argv, "C109-N");
}
