/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C112 wide probe: the remaining locale_t (_l) wide/multibyte functions
 * not covered by C110-lprobe (wcrtomb_l, wctomb_l, mbtowc_l, mbrlen_l,
 * mblen_l, btowc_l, wctob_l, mbsrtowcs_l, wcsrtombs_l, mbsnrtowcs_l,
 * wcsnrtombs_l, mbsinit_l, wcswidth_l, iswctype_l, wctrans_l/towctrans_l,
 * nextwctype_l, wcsto*_l, strtoq_l/strtouq_l, fwprintf_l, fgetws_l,
 * fputws_l, fgetwc_l, fputwc_l), each checked through a "C" locale object
 * while the global LC_CTYPE is UTF-8, plus wcscasecmp/wcsnlen/wcpcpy/
 * wcpncpy/wcsdup. Darwin's C locale is single-byte with identity mapping
 * for 0..255 (wcwidth of U+00E9 is -1 there), which these checks pin.
 */
#include "C112-probe.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <xlocale.h>

static void
hexbytes(const char *name, const unsigned char *b, size_t n)
{
	char tmp[64];
	size_t i;

	for (i = 0; i < n && i < 20; i++)
		snprintf(tmp + 2 * i, 3, "%02x", b[i]);
	tmp[2 * (n < 20 ? n : 20)] = 0;
	line(name, "%s", tmp);
}

int
main(int argc, char **argv)
{
	locale_t locC;
	char ob[32];
	wchar_t ws[16], ow;
	mbstate_t st;
	size_t r;
	const char *p;
	int i;

	setlocale(LC_ALL, "C");
	unsetenv("LANG");
	unsetenv("LC_ALL");
	locC = newlocale(LC_ALL_MASK, "C", NULL);
	line("loc.obj.C", "ok=%d", locC != NULL);
	if (!locC)
		return c112_finish(argc, argv, "C112-W");

	/* global UTF-8: _l functions below must still follow locC */
	p = setlocale(LC_CTYPE, "UTF-8");
	line("loc.global.utf8", "[%s]", p ? p : "null");

	memset(&st, 0, sizeof st);
	errno = 0;
	r = wcrtomb_l(ob, L'a', &st, locC);
	line("l.wcrtomb.a", "r=%zu byte=%02x errno=%d init=%d",
	    r, (unsigned char)ob[0], errno, mbsinit_l(&st, locC));
	memset(&st, 0, sizeof st);
	errno = 0;
	r = wcrtomb_l(ob, L'\u00e9', &st, locC);
	line("l.wcrtomb.e9", "r=%zu byte=%02x errno=%d",
	    r, (unsigned char)ob[0], errno);
	memset(&st, 0, sizeof st);
	errno = 0;
	r = wcrtomb_l(ob, (wchar_t)-1, &st, locC);
	line("l.wcrtomb.neg1", "r=%zd errno=%d", (ssize_t)r, errno);
	memset(&st, 0, sizeof st);
	errno = 0;
	r = wcrtomb_l(ob, 0x1f600, &st, locC);
	line("l.wcrtomb.emoji", "r=%zd errno=%d", (ssize_t)r, errno);
	r = wcrtomb_l(NULL, L'a', &st, locC);
	line("l.wcrtomb.nulls", "r=%zu", r);

	errno = 0;
	i = wctomb_l(ob, L'\u00e9', locC);
	line("l.wctomb.e9", "r=%d byte=%02x errno=%d", i,
	    (unsigned char)ob[0], errno);
	errno = 0;
	i = wctomb_l(ob, (wchar_t)-1, locC);
	line("l.wctomb.neg1", "r=%d errno=%d", i, errno);
	i = wctomb_l(ob, 0x1f600, locC);
	line("l.wctomb.emoji", "r=%d", i);
	i = wctomb_l(ob, L'a', locC);
	line("l.wctomb.a", "r=%d byte=%02x", i, (unsigned char)ob[0]);

	memset(&st, 0, sizeof st);
	ow = 0;
	r = mbrtowc_l(&ow, "\xe9\xff", 2, &st, locC);
	line("l.mbrtowc.e9", "r=%zu wc=%lx", r, (unsigned long)ow);
	memset(&st, 0, sizeof st);
	r = mbrtowc_l(&ow, "\xc3\xa9", 2, &st, locC);
	line("l.mbrtowc.utf8bytes", "r=%zu wc=%lx", r, (unsigned long)ow);
	memset(&st, 0, sizeof st);
	r = mbrtowc_l(&ow, "\xc3", 1, &st, locC);
	line("l.mbrtowc.partial", "r=%zd wc=%lx", (ssize_t)r,
	    (unsigned long)ow);
	memset(&st, 0, sizeof st);
	r = mbrtowc_l(NULL, "a", 1, &st, locC);
	line("l.mbrtowc.nullwc", "r=%zu", r);

	ow = 0;
	i = mbtowc_l(&ow, "\xe9", 1, locC);
	line("l.mbtowc.e9", "r=%d wc=%lx", i, (unsigned long)ow);
	ow = 0;
	i = mbtowc_l(&ow, "\xc3\xa9", 2, locC);
	line("l.mbtowc.utf8bytes", "r=%d wc=%lx", i, (unsigned long)ow);
	i = mbtowc_l(&ow, "", 0, locC);
	line("l.mbtowc.empty", "r=%d", i);

	memset(&st, 0, sizeof st);
	line("l.mbrlen.e9", "r=%zd init=%d",
	    (ssize_t)mbrlen_l("\xe9", 1, &st, locC), mbsinit_l(&st, locC));
	memset(&st, 0, sizeof st);
	line("l.mbrlen.utf8bytes", "r=%zd",
	    (ssize_t)mbrlen_l("\xc3\xa9", 2, &st, locC));
	line("l.mblen.e9", "r=%d", mblen_l("\xe9", 1, locC));
	line("l.mblen.a", "r=%d", mblen_l("a", 1, locC));
	line("l.mblen.empty", "r=%d", mblen_l("", 0, locC));

	line("l.btowc.80", "%lx", (unsigned long)btowc_l(0x80, locC));
	line("l.btowc.ff", "%lx", (unsigned long)btowc_l(0xff, locC));
	line("l.btowc.00", "%lx", (unsigned long)btowc_l(0, locC));
	line("l.btowc.eof", "%lx", (unsigned long)btowc_l(EOF, locC));
	line("l.wctob.e9", "%d", wctob_l(L'\u00e9', locC));
	line("l.wctob.100", "%d", wctob_l(0x100, locC));
	line("l.wctob.emoji", "%d", wctob_l(0x1f600, locC));
	line("l.wctob.00", "%d", wctob_l(0, locC));
	line("l.wctob.neg1", "%d", wctob_l((wchar_t)-1, locC));

	line("l.wcswidth.a_e9", "%d", wcswidth_l(L"a\u00e9", 2, locC));
	line("l.wcswidth.abc", "%d", wcswidth_l(L"abc", 3, locC));
	line("l.wcswidth.emoji", "%d", wcswidth_l(L"\U0001f600", 1, locC));

	{
		const char *src = "a\xe9z";
		const char *sp;
		memset(ws, 0, sizeof ws);
		sp = src;
		memset(&st, 0, sizeof st);
		r = mbsrtowcs_l(ws, &sp, 4, &st, locC);
		line("l.mbsrtowcs.full", "r=%zu spnull=%d ws=%lx,%lx,%lx,%lx",
		    r, sp == NULL, (unsigned long)ws[0],
		    (unsigned long)ws[1], (unsigned long)ws[2],
		    (unsigned long)ws[3]);
		memset(ws, 0, sizeof ws);
		sp = src;
		memset(&st, 0, sizeof st);
		r = mbsrtowcs_l(ws, &sp, 2, &st, locC);
		line("l.mbsrtowcs.n2", "r=%zu spoff=%ld ws1=%lx",
		    r, (long)(sp - src), (unsigned long)ws[1]);
	}
	{
		wchar_t wsrc[] = { L'a', L'\u00e9', L'z', 0 };
		const wchar_t *wsp;
		memset(ob, 0, sizeof ob);
		wsp = wsrc;
		memset(&st, 0, sizeof st);
		r = wcsrtombs_l(ob, &wsp, 4, &st, locC);
		line("l.wcsrtombs.full", "r=%zu spnull=%d", r,
		    wsp == NULL);
		hexbytes("l.wcsrtombs.bytes", (unsigned char *)ob, 3);
		memset(ob, 0, sizeof ob);
		ob[1] = 0x7e;
		wsp = wsrc;
		memset(&st, 0, sizeof st);
		r = wcsrtombs_l(ob, &wsp, 2, &st, locC);
		line("l.wcsrtombs.n2", "r=%zu byte1=%02x",
		    r, (unsigned char)ob[1]);
	}
	{
		const char *src4 = "a\xe9z", *sp4;
		const wchar_t *wsp4;
		wchar_t wsrc4[] = { L'a', L'\u00e9', L'z', 0 };
		memset(ws, 0, sizeof ws);
		sp4 = src4;
		memset(&st, 0, sizeof st);
		r = mbsnrtowcs_l(ws, &sp4, 2, 2, &st, locC);
		line("l.mbsnrtowcs.byt2", "r=%zu spoff=%ld ws=%lx,%lx",
		    r, (long)(sp4 - src4), (unsigned long)ws[0],
		    (unsigned long)ws[1]);
		memset(ob, 0, sizeof ob);
		wsp4 = wsrc4;
		memset(&st, 0, sizeof st);
		r = wcsnrtombs_l(ob, &wsp4, 4, 2, &st, locC);
		line("l.wcsnrtombs.byt4n2", "r=%zu spoff=%ld", r,
		    (long)(wsp4 - wsrc4));
		hexbytes("l.wcsnrtombs.bytes", (unsigned char *)ob, 2);
		memset(ob, 0, sizeof ob);
		wsp4 = wsrc4;
		memset(&st, 0, sizeof st);
		r = wcsnrtombs_l(ob, &wsp4, 4, 3, &st, locC);
		line("l.wcsnrtombs.byt3", "r=%zu spoff=%ld", r,
		    (long)(wsp4 - wsrc4));
	}

	{
		wctype_t wt = wctype_l("alpha", locC);
		wctype_t wn = wctype_l("nosuchclass", locC);
		line("l.iswctype.alpha_e9", "%d", iswctype_l(L'\u00e9', wt, locC));
		line("l.iswctype.alpha_a", "%d", iswctype_l(L'a', wt, locC));
		line("l.iswctype.nulltype", "%d", iswctype_l(L'a', (wctype_t)0, locC));
		line("l.iswctype.unknown_class", "%d",
		    iswctype_l(L'a', wn, locC));
		{
			wint_t prev = 0, nx, first3[3] = { 0, 0, 0 };
			int cnt = 0;
			for (i = 0; i < 500; i++) {
				nx = nextwctype_l(prev, wt, locC);
				if (nx == (wint_t)-1)
					break;
				if (cnt < 3)
					first3[cnt] = nx;
				cnt++;
				prev = nx;
				if (prev > 0x200)
					break;
			}
			line("l.nextwctype.alpha", "cnt=%d first=%lx,%lx,%lx last=%lx",
			    cnt, (unsigned long)first3[0],
			    (unsigned long)first3[1],
			    (unsigned long)first3[2], (unsigned long)prev);
		}
	}
	{
		wctrans_t tr = wctrans_l("upper", locC);
		wctrans_t tb = wctrans_l("nosuchclass", locC);
		line("l.wctrans.upper_nonnull", "%d", tr != 0);
		line("l.towctrans.upper_a", "%lx",
		    (unsigned long)towctrans_l(L'a', tr, locC));
		line("l.wctrans.unknown", "%d", tb);
		line("l.towctrans.unknown_a", "%lx",
		    (unsigned long)towctrans_l(L'a', tb, locC));
		line("l.towlower.e9upper", "%lx",
		    (unsigned long)towlower_l(L'\u00c9', locC));
		line("l.towupper.e9", "%lx",
		    (unsigned long)towupper_l(L'\u00e9', locC));
	}

	{
		wchar_t *ep = NULL;
		char *cep = NULL;
		long long v;
		unsigned long long uv;
		errno = 0;
		v = wcstoimax_l(L"  -42xyz", &ep, 10, locC);
		line("l.wcstoimax", "v=%lld ep=%ld errno=%d", v,
		    (long)(ep - L"  -42xyz"), errno);
		errno = 0;
		v = wcstoimax_l(L"9999999999999999999999", &ep, 10, locC);
		line("l.wcstoimax.ovf", "v=%lld errno=%d", v, errno);
		uv = wcstoumax_l(L"18446744073709551615", &ep, 10, locC);
		line("l.wcstoumax.max", "%llu", uv);
		errno = 0;
		uv = wcstoumax_l(L"-1", &ep, 10, locC);
		line("l.wcstoumax.neg1", "%llu errno=%d", uv, errno);
		line("l.wcstof", "%.9g", (double)wcstof_l(L"1.5", &ep, locC));
		line("l.wcstold", "%.17Lg", wcstold_l(L"1.5", &ep, locC));
		line("l.wcstod.hex", "%.17g ep=%ld",
		    wcstod_l(L"0x1p4", &ep, locC), (long)(ep - L"0x1p4"));
		line("l.strtoimax", "%lld",
		    (long long)strtoimax_l("-42", &cep, 10, locC));
		line("l.strtoumax", "%llu",
		    (unsigned long long)strtoumax_l("127", &cep, 10, locC));
		line("l.strtoq", "%lld",
		    (long long)strtoq_l("63", &cep, 10, locC));
		line("l.strtouq", "%llu",
		    (unsigned long long)strtouq_l("63", &cep, 10, locC));
		line("l.strtoimax.base0", "%lld ep=%ld",
		    (long long)strtoimax_l("0x2a", &cep, 0, locC),
		    (long)(cep - "0x2a"));
	}

	{
		wchar_t *wbuf = NULL;
		size_t wlen = 0;
		FILE *wf = open_wmemstream(&wbuf, &wlen);
		int fw = fwprintf_l(wf, locC, L"a%lc\u00e9", L'Z');
		fclose(wf);
		line("l.fwprintf", "r=%d len=%zu w0=%lx w1=%lx w2=%lx",
		    fw, wlen, (unsigned long)wbuf[0],
		    (unsigned long)wbuf[1], (unsigned long)wbuf[2]);
		free(wbuf);
	}
	{
		char mb[64];
		FILE *mf;
		memset(mb, 0, sizeof mb);
		mf = fmemopen(mb, sizeof mb, "w");
		i = fputws_l(L"a\u00e9\n", mf, locC);
		fflush(mf);
		line("l.fputws", "r=%d", i);
		hexbytes("l.fputws.bytes", (unsigned char *)mb, 3);
		fclose(mf);
	}
	{
		char fb[5] = { 'x', (char)0xe9, 'y', '\n', 'Z' };
		FILE *fr = fmemopen(fb, 5, "r");
		wchar_t wb[32];
		wchar_t *gr;
		memset(wb, 0, sizeof wb);
		gr = fgetws_l(wb, 32, fr, locC);
		line("l.fgetws", "null=%d w=%lx,%lx,%lx,%lx", gr == NULL,
		    (unsigned long)wb[0], (unsigned long)wb[1],
		    (unsigned long)wb[2], (unsigned long)wb[3]);
		fclose(fr);
	}
	{
		char fb[5] = { 'x', (char)0xe9, 'y', '\n', 'Z' };
		FILE *fr = fmemopen(fb, 5, "r");
		wint_t gw = fgetwc_l(fr, locC);
		line("l.fgetwc", "%lx", (unsigned long)gw);
		fclose(fr);
	}
	{
		wchar_t *wb2 = NULL;
		size_t wl2 = 0;
		FILE *wf = open_wmemstream(&wb2, &wl2);
		int pw = fputwc_l(L'\u00e9', wf, locC);
		fclose(wf);
		line("l.fputwc", "r=%d len=%zu w=%lx", pw, wl2,
		    wb2 ? (unsigned long)wb2[0] : 0ul);
		free(wb2);
	}
	{
		/* global UTF-8 contrasts for the same inputs */
		memset(&st, 0, sizeof st);
		r = wcrtomb(ob, L'\u00e9', &st);
		line("g.wcrtomb.e9", "r=%zu bytes=%02x%02x", r,
		    (unsigned char)ob[0], (unsigned char)ob[1]);
		line("g.btowc.e9", "%lx", (unsigned long)btowc(0xe9));
		line("g.wctob.e9", "%d", wctob(L'\u00e9'));
		line("g.wcswidth.a_e9", "%d", wcswidth(L"a\u00e9", 2));
		line("g.towupper.e9", "%lx", (unsigned long)towupper(L'\u00e9'));
		line("g.towupper.ext_a_macron", "%lx",
		    (unsigned long)towupper(0x101));
		line("g.towlower.ext_A_macron", "%lx",
		    (unsigned long)towlower(0x100));
		line("g.toupper.byte_e9", "%x", toupper(0xe9));
		line("g.tolower.byte_c9", "%x", tolower(0xc9));
		line("g.toupper.byte_ff", "%x", toupper(0xff));
	}

	/* remaining wide string functions without _l */
	line("wcscasecmp.eq", "%d", wcscasecmp(L"AbC", L"aBc") == 0);
	line("wcscasecmp.lt", "%d", wcscasecmp(L"abc", L"abd") < 0);
	line("wcscasecmp.e9", "%d", wcscasecmp(L"\u00e9", L"\u00c9"));
	line("wcsnlen.a", "%zu", wcsnlen(L"abc", 2));
	line("wcsnlen.full", "%zu", wcsnlen(L"abc", 10));
	{
		wchar_t dst[16];
		wchar_t *end;
		memset(dst, 0, sizeof dst);
		end = wcpcpy(dst, L"hi");
		line("wcpcpy.end_off", "%ld", (long)(end - dst));
		line("wcpcpy.str", "%d", wcscmp(dst, L"hi") == 0);
		memset(dst, 0, sizeof dst);
		end = wcpncpy(dst, L"hi", 5);
		line("wcpncpy.end_off", "%ld", (long)(end - dst));
		line("wcpncpy.pad1", "%lx", (unsigned long)dst[1]);
		line("wcpncpy.pad_last", "%lx", (unsigned long)dst[4]);
	}
	{
		wchar_t *d = wcsdup(L"dup\u00e9");
		line("wcsdup.val", "%d", d && wcscmp(d, L"dup\u00e9") == 0);
		free(d);
	}

	freelocale(locC);
	return c112_finish(argc, argv, "C112-W");
}
