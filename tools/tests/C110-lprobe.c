/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C110 locale probe: _l variant functions must honour their locale_t argument
 * independently of the global locale. With the global locale switched to
 * UTF-8, a "C" locale object must still behave like "C"; global-locale
 * functions (printf grouping, strfmon, mbrtowc, nl_langinfo) follow UTF-8.
 */
#include "C110-probe.h"

#include <errno.h>
#include <langinfo.h>
#include <locale.h>
#include <monetary.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <xlocale.h>

int
main(int argc, char **argv)
{
	locale_t locC;
	char buf[128];
	const char *p;
	int i;

	setlocale(LC_ALL, "C");
	unsetenv("LANG");
	unsetenv("LC_ALL");
	locC = newlocale(LC_ALL_MASK, "C", NULL);
	line("loc.obj.C", "ok=%d", locC != NULL);
	if (!locC)
		return c110_finish(argc, argv, "C110-L");

	/* global UTF-8 CTYPE: the _l functions below must ignore it */
	p = setlocale(LC_CTYPE, "UTF-8");
	line("loc.global.utf8", "[%s] [%s]", p ? p : "null",
	    setlocale(LC_CTYPE, NULL));
	line("global.iswalpha", "%d", iswalpha(L'\u00e9') != 0);
	line("global.mbrtowc", "%zd", mbrtowc(&(wchar_t){0}, "\xc3\xa9", 2,
	    &(mbstate_t){0}));
	line("global.mbstowcs", "%zu", mbstowcs(&(wchar_t){0}, "\xc3\xa9", 1));
	line("global.codeset", "%s", nl_langinfo(CODESET));
	line("global.wcwidth", "%d", wcwidth(L'\u00e9'));
	line("global.wctomb.x", "%d", wctomb(buf, L'\u00e9'));
	line_hex("global.wctomb", buf, 2);

	/* the same functions through a "C" locale object */
	line("l.iswalpha", "%d", iswalpha_l(L'\u00e9', locC) != 0);
	line("l.iswdigit", "%d", iswdigit_l(L'5', locC) != 0);
	line("l.iswspace", "%d", iswspace_l(L'\t', locC) != 0);
	line("l.iswpunct", "%d", iswpunct_l(L'!', locC) != 0);
	line("l.towupper", "%x", (unsigned)towupper_l(L'\u00e9', locC));
	line("l.wcwidth", "%d", wcwidth_l(L'\u00e9', locC));
	line("l.isalpha", "%d", isalpha_l('a', locC) != 0);
	line("l.isdigit", "%d", isdigit_l('5', locC) != 0);
	line("l.toupper", "%c", toupper_l('a', locC));
	line("l.strcoll", "%d", strcoll_l("a", "b", locC) < 0);
	line("l.strxfrm", "%zu", strxfrm_l(buf, "abc", sizeof buf, locC));
	line("l.strtod", "%.2f", strtod_l("1.5", NULL, locC));
	line("l.strtol", "%ld", strtol_l("42", NULL, 10, locC));
	line("l.strcasecmp", "%d", strcasecmp_l("ABC", "abc", locC) == 0);
	line("l.codeset", "%s", nl_langinfo_l(CODESET, locC));
	line("l.radix", "%s", nl_langinfo_l(RADIXCHAR, locC));
	line("l.crncystr", "%s", nl_langinfo_l(CRNCYSTR, locC));
	line("l.dtfmt", "%s", nl_langinfo_l(D_T_FMT, locC));
	{
		ssize_t r;

		errno = 0;
		r = strfmon_l(buf, sizeof buf, locC, "%n", 1234.56);
		line("l.strfmon", "r=%zd errno=%d [%s]", r, errno, buf);
	}
	line("l.mbrtowc", "%zd", mbrtowc_l(&(wchar_t){0}, "\xc3\xa9", 2,
	    &(mbstate_t){0}, locC));
	line("l.mbstowcs", "%zu", mbstowcs_l(&(wchar_t){0}, "\xc3\xa9", 1, locC));

	/* back to the C global locale: values must return to the C ones */
	p = setlocale(LC_CTYPE, "C");
	line("loc.global.c", "[%s]", p ? p : "null");
	snprintf(buf, sizeof buf, "%'d", 1234567);
	line("c.printf.group", "[%s]", buf);
	line("c.remote.code", "%s", nl_langinfo(CODESET));
	for (i = 0; i < 1; i++) {
		line("c.iswalpha", "%d", iswalpha(L'\u00e9') != 0);
		line("c.mbrtowc", "%zd", mbrtowc(&(wchar_t){0}, "\xc3\xa9", 2,
		    &(mbstate_t){0}));
	}

	freelocale(locC);
	return c110_finish(argc, argv, "C110-L");
}
