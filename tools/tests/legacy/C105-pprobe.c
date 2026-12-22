/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C105 probe 3: printf positional/width/flags, scanf edges, wide-char
 * regression after C102's generated tables.
 */
#include "C105-probe.h"

#include <limits.h>
#include <locale.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

static void
pf(const char *name, const char *fmt, ...)
{
	char buf[1024];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	line_str(name, buf);
}

static int
fmt_alloc(char **out, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vasprintf(out, fmt, ap);
	va_end(ap);
	return r;
}

static void
probe_printf(void)
{
	char buf[256];
	char *ap = NULL;
	int n = -1;

	pf("basic", "%d %i %u %o %x %X", -42, -42, 42u, 42u, 255u, 255u);
	pf("flags.pos", "%+d|% d|%05d|%+05d", 42, 42, 42, 42);
	pf("flags.neg", "%+d|% d|%05d|%-05d", -42, -42, -42, -42);
	pf("alt", "%#x|%#o|%#X|%#o", 255u, 8u, 255u, 0u);
	pf("prec", "%.0d|%.0d|%.3d|%.5s|%10.3s", 0, 1, 7, "abcdef", "abcdef");
	pf("star", "%*d|%-*d|%.*f", 8, 42, 8, 42, 2, 3.14159);
	pf("star.neg", "%*d|%.*d", -8, 42, -1, 7);
	pf("pos", "%2$s %1$s", "one", "two");
	pf("pos.width", "%1$*2$d", 42, 8);
	pf("pos.prec", "%2$.*1$f", 2, 3.14159);
	pf("chars", "%c|%c|%%", 'A', 0);
	pf("len", "%hhd|%hd|%ld|%lld|%jd|%zd|%td", (char)300, (short)70000, 5L,
	    6LL, (intmax_t)7, (size_t)8, (ptrdiff_t)-9);
	pf("u.len", "%hhu|%hu|%lu|%llu|%ju|%zu", (unsigned char)300,
	    (unsigned short)70000, 5UL, 6ULL, (uintmax_t)7, (size_t)8);
	pf("float", "%f|%e|%g|%a", 0.1, 1e300, 0.0001, 1.0);
	pf("float2", "%g|%g|%g", 1e-5, 123456789.0, 0.0);
	pf("float.neg0", "%f|%g|%a", -0.0, -0.0, -0.0);
	pf("float.inf", "%f|%e|%g", 1.0 / 0.0, 1.0 / 0.0, 1.0 / 0.0);
	pf("float.ninf", "%f", -1.0 / 0.0);
	pf("float.prec", "%.0f|%.0f|%.1f|%#.0f|%#.0e", 0.5, 1.5, 2.25, 2.0, 2.0);
	line("n.ret", "%d", snprintf(buf, sizeof buf, "abc%nxyz", &n));
	line("n.val", "%d", n);
	line("snprintf.trunc.ret", "%d", snprintf(buf, 4, "abcdef"));
	line_str("snprintf.trunc.v", buf);
	line("snprintf.zero.ret", "%d", snprintf(buf, 0, "abcdef"));
	line("asprintf.ret", "%d", fmt_alloc(&ap, "[%5.2f|%s]", 2.5, "ok"));
	line_str("asprintf.v", ap ? ap : "(null)");
	free(ap);
	{
		int w = 200;

		n = snprintf(buf, sizeof buf, "%*d", w, 7);
		line("width200", "n=%d len=%zu first=%c last=%c", n, strlen(buf), buf[0], buf[strlen(buf) - 1]);
	}
}

static void
probe_scanf(void)
{
	int a = 0, b = 0, c = 0, n = -1, r;
	unsigned x = 0;
	char s[64], t[64];
	double d;

	r = sscanf("42 -17 0x1f", "%d %d %x", &a, &b, &x);
	line("sscanf.mixed", "r=%d %d %d %u", r, a, b, x);
	r = sscanf("a,b", "%[^,],%s", s, t);
	line("sscanf.set", "r=%d s=%s t=%s", r, s, t);
	r = sscanf("  12abc", "%d%n", &a, &n);
	line("sscanf.n", "r=%d a=%d n=%d", r, a, n);
	r = sscanf("12 34", "%d %d %d", &a, &b, &c);
	line("sscanf.short", "r=%d %d %d %d", r, a, b, c);
	r = sscanf("abc", "%d", &a);
	line("sscanf.nomatch", "r=%d", r);
	r = sscanf("", "%d", &a);
	line("sscanf.eof", "r=%d", r);
	r = sscanf("0x10 010 10", "%i %i %i", &a, &b, &c);
	line("sscanf.i", "r=%d %d %d %d", r, a, b, c);
	r = sscanf("3.5e2", "%lf", &d);
	line("sscanf.lf", "r=%d %a", r, d);
	r = sscanf("x=7", "x=%d", &a);
	line("sscanf.lit", "r=%d a=%d", r, a);
	r = sscanf("123456", "%3d", &a);
	line("sscanf.width", "r=%d a=%d", r, a);
	r = sscanf("5 6", "%*d %d", &a);
	line("sscanf.skip", "r=%d a=%d", r, a);
	r = sscanf("abc123XYZ", "%[a-z0-9]", s);
	line("sscanf.range", "r=%d s=%s", r, s);
	r = sscanf("5%", "%d%%", &a);
	line("sscanf.pct", "r=%d a=%d", r, a);
	r = sscanf("hello world", "%s %s", s, t);
	line("sscanf.words", "r=%d %s %s", r, s, t);
	r = sscanf(" a", "%c%d", s, &a);
	line("sscanf.c", "r=%d c=%d a=%d", r, s[0], a);
	r = sscanf("17", "%u", &x);
	line("sscanf.u", "r=%d x=%u", r, x);
}

static void
probe_wide(void)
{
	static const unsigned cps[] = { 0x41, 0xe9, 0x3b1, 0x4e2d, 0x1f600,
	    0xa0, 0xfffd, 0x2028, 0x3000, 0x1f1e6, 0x301, 0x200d, 0x07,
	    0x80, 0xad, 0x600, 0x2065, 0xfeff, 0xe0020 };
	int i;
	char txt[256];
	int off = 0, n;
	wchar_t ws[64];
	mbstate_t st;
	const char *p;

	line("setlocale.utf8", "%d", setlocale(LC_CTYPE, "C.UTF-8") != NULL);
	line("setlocale.utf8alias", "%d", setlocale(LC_CTYPE, "UTF-8") != NULL);
	line("setlocale.enus", "%d", setlocale(LC_CTYPE, "en_US.UTF-8") != NULL);
	line("setlocale.badname", "%d", setlocale(LC_CTYPE, "no_SUCH_locale.UTF-8") == NULL);
	setlocale(LC_CTYPE, "C.UTF-8");
	for (i = 0; i < (int)(sizeof cps / sizeof cps[0]); i++) {
		unsigned cp = cps[i];
		unsigned mask = 0;

		if (iswalpha((wint_t)cp)) mask |= 1;
		if (iswdigit((wint_t)cp)) mask |= 2;
		if (iswupper((wint_t)cp)) mask |= 4;
		if (iswlower((wint_t)cp)) mask |= 8;
		if (iswspace((wint_t)cp)) mask |= 16;
		if (iswpunct((wint_t)cp)) mask |= 32;
		if (iswprint((wint_t)cp)) mask |= 64;
		if (iswblank((wint_t)cp)) mask |= 128;
		if (iswcntrl((wint_t)cp)) mask |= 256;
		if (iswxdigit((wint_t)cp)) mask |= 512;
		line_n("wide.class.%04x", (int)cp, "%u", mask);
		line_n("wide.width.%04x", (int)cp, "%d", wcwidth((wchar_t)cp));
	}

	memset(&st, 0, sizeof st);
	n = (int)mbrtowc(ws, "\xc3\xa9", 2, &st);
	line("mbrtowc.e9", "%d %04x st=%d", n, (unsigned)ws[0], (int)mbsinit(&st));
	memset(&st, 0, sizeof st);
	n = (int)mbrtowc(ws, "\xe4\xb8\xad", 3, &st);
	line("mbrtowc.zh", "%d %04x", n, (unsigned)ws[0]);
	memset(&st, 0, sizeof st);
	errno = 0;
	n = (int)mbrtowc(ws, "\xff", 1, &st);
	line("mbrtowc.bad", "%d errno=%d", n, errno);
	memset(&st, 0, sizeof st);
	n = (int)mbrtowc(ws, "\xe4\xb8", 2, &st);
	line("mbrtowc.part", "%d", n);

	p = "a\xc3\xa9\xe4\xb8\xad\xf0\x9f\x98\x80";
	memset(&st, 0, sizeof st);
	n = (int)mbsrtowcs(ws, &p, 32, &st);
	off = 0;
	{
		char tmp[128] = "";

		for (i = 0; i < n; i++)
			off += snprintf(tmp + off, sizeof tmp - (size_t)off, "%04x,", (unsigned)ws[i]);
		line("mbsrtowcs", "n=%d %s", n, tmp);
	}
	memset(&st, 0, sizeof st);
	n = (int)wcrtomb(txt, L'\u4e2d', &st);
	line("wcrtomb", "%d %02x%02x%02x", n, (unsigned char)txt[0],
	    (unsigned char)txt[1], (unsigned char)txt[2]);
	line("wcslen", "%zu", wcslen(L"h\u00e9llo"));
	line("wcscmp", "%d", wcscmp(L"abc", L"abd"));
	line("wmemcmp", "%d", wmemcmp(L"abcd", L"abce", 4));
	setlocale(LC_CTYPE, "C");
}

int
main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	probe_printf();
	probe_scanf();
	probe_wide();
	return c105_finish(argc, argv, "C105-P");
}
