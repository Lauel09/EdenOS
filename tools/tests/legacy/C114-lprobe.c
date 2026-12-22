/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C114 locale _l probe: byte/wide ctype _l, case _l, digittoint_l,
 * rune predicates _l, ato*_l and strto*_l/wcsto*_l variants not in
 * C110/C112, strncasecmp_l/wcscasecmp_l/wcsncasecmp_l, strcasestr_l,
 * wcscoll_l/wcsxfrm_l. A "C" locale object is used while LC_CTYPE is
 * globally UTF-8, so every _l result must follow the locale_t argument
 * (C locale: single-byte identity case, ASCII-only classification).
 */
#include "C114-probe.h"

#include <ctype.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <wchar.h>
#include <wctype.h>
#include <xlocale.h>

static locale_t cloc;

static int sgn(int v) { return (v > 0) - (v < 0); }

int
main(int argc, char **argv)
{
	static const int bc[] = { 'A', 'a', 'Z', 'z', '3', ' ', '\t', '!', 1, 0x7f, 0xe9, -1, 0 };
	static const int wc[] = { 0x41, 0xe9, 0x4e2d, 0x20, 0x3001, 0x61, 0x33, -1 };
	size_t i;

	cloc = newlocale(LC_ALL_MASK, "C", NULL);
	line("cloc.nonnull", "%d", cloc != NULL);
	setlocale(LC_CTYPE, "UTF-8");

	/* byte ctype _l over both locales' characteristic inputs */
	for (i = 0; i < sizeof(bc) / sizeof(bc[0]); i++) {
		int c = bc[i];
		line_n("b.alnum.%d", c, "%d/%d", isalnum(c), isalnum_l(c, cloc));
		line_n("b.alpha.%d", c, "%d/%d", isalpha(c), isalpha_l(c, cloc));
		line_n("b.blank.%d", c, "%d/%d", isblank(c), isblank_l(c, cloc));
		line_n("b.cntrl.%d", c, "%d/%d", iscntrl(c), iscntrl_l(c, cloc));
		line_n("b.digit.%d", c, "%d/%d", isdigit(c), isdigit_l(c, cloc));
		line_n("b.graph.%d", c, "%d/%d", isgraph(c), isgraph_l(c, cloc));
		line_n("b.hex.%d", c, "%d/%d", ishexnumber(c), ishexnumber_l(c, cloc));
		line_n("b.lower.%d", c, "%d/%d", islower(c), islower_l(c, cloc));
		line_n("b.number.%d", c, "%d/%d", isnumber(c), isnumber_l(c, cloc));
		line_n("b.print.%d", c, "%d/%d", isprint(c), isprint_l(c, cloc));
		line_n("b.punct.%d", c, "%d/%d", ispunct(c), ispunct_l(c, cloc));
		line_n("b.space.%d", c, "%d/%d", isspace(c), isspace_l(c, cloc));
		line_n("b.upper.%d", c, "%d/%d", isupper(c), isupper_l(c, cloc));
		line_n("b.xdigit.%d", c, "%d/%d", isxdigit(c), isxdigit_l(c, cloc));
		line_n("b.rune.%d", c, "%d/%d", isrune(c), isrune_l(c, cloc));
		line_n("b.case.%d", c, "%d,%d/%d,%d", c == -1 ? -1 : tolower(c),
		    c == -1 ? -1 : toupper(c), c == -1 ? -1 : tolower_l(c, cloc),
		    c == -1 ? -1 : toupper_l(c, cloc));
		line_n("b.digittoint.%d", c, "%d", c == -1 ? -999 : digittoint_l(c, cloc));
	}
	line("b.digittoint.A", "%d", digittoint_l('A', cloc));
	line("b.digittoint.f", "%d", digittoint_l('f', cloc));
	line("b.digittoint.z", "%d", digittoint_l('z', cloc));

	/* rune-special predicates _l (C locale) */
	for (i = 0; i < sizeof(bc) / sizeof(bc[0]); i++) {
		int c = bc[i];
		line_n("r.ideogram.%d", c, "%d", c == -1 ? -999 : isideogram_l(c, cloc));
		line_n("r.phonogram.%d", c, "%d", c == -1 ? -999 : isphonogram_l(c, cloc));
		line_n("r.special.%d", c, "%d", c == -1 ? -999 : isspecial_l(c, cloc));
	}
	line("r.ideogram.zh", "%d", isideogram_l(0x4e2d, cloc));
	line("r.phonogram.kana", "%d", isphonogram_l(0x3042, cloc));

	/* wide ctype _l */
	for (i = 0; i < sizeof(wc) / sizeof(wc[0]); i++) {
		int c = wc[i];
		line_n("w.alnum.%d", c, "%d/%d", iswalnum(c), iswalnum_l(c, cloc));
		line_n("w.alpha.%d", c, "%d/%d", iswalpha(c), iswalpha_l(c, cloc));
		line_n("w.blank.%d", c, "%d/%d", iswblank(c), iswblank_l(c, cloc));
		line_n("w.cntrl.%d", c, "%d/%d", iswcntrl(c), iswcntrl_l(c, cloc));
		line_n("w.digit.%d", c, "%d/%d", iswdigit(c), iswdigit_l(c, cloc));
		line_n("w.graph.%d", c, "%d/%d", iswgraph(c), iswgraph_l(c, cloc));
		line_n("w.hex.%d", c, "%d/%d", iswhexnumber(c), iswhexnumber_l(c, cloc));
		line_n("w.lower.%d", c, "%d/%d", iswlower(c), iswlower_l(c, cloc));
		line_n("w.number.%d", c, "%d/%d", iswnumber(c), iswnumber_l(c, cloc));
		line_n("w.print.%d", c, "%d/%d", iswprint(c), iswprint_l(c, cloc));
		line_n("w.punct.%d", c, "%d/%d", iswpunct(c), iswpunct_l(c, cloc));
		line_n("w.space.%d", c, "%d/%d", iswspace(c), iswspace_l(c, cloc));
		line_n("w.upper.%d", c, "%d/%d", iswupper(c), iswupper_l(c, cloc));
		line_n("w.xdigit.%d", c, "%d/%d", iswxdigit(c), iswxdigit_l(c, cloc));
		line_n("w.rune.%d", c, "%d/%d", iswrune(c), iswrune_l(c, cloc));
		line_n("w.case.%d", c, "%d,%d/%d,%d", c == -1 ? -1 : towlower(c),
		    c == -1 ? -1 : towupper(c), c == -1 ? -1 : towlower_l(c, cloc),
		    c == -1 ? -1 : towupper_l(c, cloc));
		line_n("w.ideogram.%d", c, "%d/%d", iswideogram(c), iswideogram_l(c, cloc));
		line_n("w.phonogram.%d", c, "%d/%d", iswphonogram(c), iswphonogram_l(c, cloc));
		line_n("w.special.%d", c, "%d/%d", iswspecial(c), iswspecial_l(c, cloc));
	}

	/* ato*_l / atof_l */
	line("a.atof", "%.4f", atof_l("2.5", cloc));
	line("a.atof.neg", "%.4f", atof_l("-0.25x", cloc));
	line("a.atof.bad", "%.4f", atof_l("xyz", cloc));
	line("a.atoi", "%d", atoi_l("-42x", cloc));
	line("a.atoi.ws", "%d", atoi_l("  17", cloc));
	line("a.atoi.bad", "%d", atoi_l("", cloc));
	line("a.atol.big", "%ld", atol_l("1234567890123", cloc));
	line("a.atoll.max", "%lld", atoll_l("9223372036854775807", cloc));
	line("a.atoll.over", "%lld", atoll_l("9223372036854775808", cloc));

	/* strto*_l remaining variants, endptr offsets */
	{
		char *ep = NULL;
		line("s.strtof", "%.4f/off%ld", strtof_l("1.5x", &ep, cloc),
		    ep ? (long)(ep - "1.5x") : -1L);
		ep = NULL;
		line("s.strtold", "%.4Lf/off%ld", strtold_l("2.25x", &ep, cloc),
		    ep ? (long)(ep - "2.25x") : -1L);
		ep = NULL;
		line("s.strtoll", "%lld/off%ld", strtoll_l("ff", &ep, 16, cloc),
		    ep ? (long)(ep - "ff") : -1L);
		ep = NULL;
		line("s.strtoul", "%lu/off%ld", strtoul_l("-1", &ep, 0, cloc),
		    ep ? (long)(ep - "-1") : -1L);
		ep = NULL;
		line("s.strtoull", "%llu/off%ld", strtoull_l("10", &ep, 10, cloc),
		    ep ? (long)(ep - "10") : -1L);
		ep = NULL;
		line("s.strtoll.bad", "%lld/off%ld", strtoll_l("zz", &ep, 10, cloc),
		    ep ? (long)(ep - "zz") : -1L);
	}

	/* wcsto*_l remaining variants */
	{
		wchar_t *ep = NULL;
		line("s.wcstol", "%ld/off%ld", wcstol_l(L"ff", &ep, 16, cloc),
		    ep ? (long)(ep - L"ff") : -1L);
		line("s.wcstoll", "%lld", wcstoll_l(L"-9", NULL, 10, cloc));
		line("s.wcstoul", "%lu", wcstoul_l(L"10", NULL, 10, cloc));
		line("s.wcstoull", "%llu", wcstoull_l(L"10", NULL, 10, cloc));
		line("s.wcstoull.bad", "%llu", wcstoull_l(L"zz", NULL, 10, cloc));
	}

	/* case-insensitive compare _l: exact equality, sign otherwise */
	line("c.strncasecmp.eq", "%d", strncasecmp_l("AbC", "aBc", 3, cloc));
	line("c.strncasecmp.lt", "%d", sgn(strncasecmp_l("AbC", "aBd", 3, cloc)));
	line("c.strncasecmp.n0", "%d", strncasecmp_l("AbC", "aBc", 0, cloc));
	line("c.wcscasecmp.eq", "%d", wcscasecmp_l(L"AbC", L"aBc", cloc));
	line("c.wcscasecmp.lt", "%d", sgn(wcscasecmp_l(L"AbC", L"aBd", cloc)));
	line("c.wcsncasecmp.eq", "%d", wcsncasecmp_l(L"AbC", L"aBd", 2, cloc));
	line("c.wcsncasecmp.lt", "%d", sgn(wcsncasecmp_l(L"AbC", L"aBd", 3, cloc)));

	/* strcasestr_l */
	{
		const char *hay = "xxHelloxx";
		char *p = strcasestr_l(hay, "hell", cloc);
		line("c.strcasestr.hit", "%ld", p ? (long)(p - hay) : -1L);
		p = strcasestr_l(hay, "HELLOXX", cloc);
		line("c.strcasestr.tail", "%ld", p ? (long)(p - hay) : -1L);
		p = strcasestr_l(hay, "zzz", cloc);
		line("c.strcasestr.miss", "%ld", p ? (long)(p - hay) : -1L);
		p = strcasestr_l(hay, "", cloc);
		line("c.strcasestr.empty", "%ld", p ? (long)(p - hay) : -1L);
	}

	/* wide collation _l under C locale (byte order) */
	line("c.wcscoll.eq", "%d", wcscoll_l(L"abc", L"abc", cloc));
	line("c.wcscoll.lt", "%d", sgn(wcscoll_l(L"abc", L"abd", cloc)));
	line("c.wcscoll.gt", "%d", sgn(wcscoll_l(L"abd", L"abc", cloc)));
	{
		wchar_t xf[64];
		size_t n = wcsxfrm_l(xf, L"Abc", 64, cloc);
		line("c.wcsxfrm.len", "%zu", n);
		line("c.wcsxfrm.eq", "%d", wcscmp(xf, L"Abc") == 0);
		n = wcsxfrm_l(xf, L"Abc", 2, cloc);
		line("c.wcsxfrm.trunc", "%zu/%d", n, xf[2]);
	}

	return c114_finish(argc, argv, "C114-L");
}
