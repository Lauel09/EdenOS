/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C101 differential probe 4: libsystem_c wide-character/multibyte group
 * (mbrtowc/wcrtomb/mbsrtowcs/wcsrtombs, wcs* strings, wmem*, wcwidth,
 * isw* and tow*, swprintf, wcstol).  C locale pinned so the lines
 * are deterministic.
 *   C101-wprobe                     emit all check lines
 *   C101-wprobe --check <golden> [variants]
 */
#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>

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
		    "c101w.%s", name);
		snprintf(emitted[nemitted].val, sizeof(emitted[nemitted].val),
		    "%s", tmp);
		nemitted++;
	}
}

static void
line_whex(const char *name, const wchar_t *ws, size_t n)
{
	char tmp[12 * 48 + 1];
	size_t i, cap = n < 48 ? n : 48;
	int off = 0;

	for (i = 0; i < cap; i++)
		off += snprintf(tmp + off, sizeof(tmp) - (size_t)off, "%x.",
		    (unsigned)ws[i]);
	tmp[off] = 0;
	line(name, "%zu:%s", n, tmp);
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

/* ---------------- multibyte conversions ---------------- */

static void
mbs_section(void)
{
	mbstate_t st;
	wchar_t wc;
	size_t r;
	char mb[16];
	wchar_t ws[16];
	const char *src;
	const wchar_t *wsrc;

	line("locale.ctype", "%s", setlocale(LC_CTYPE, "C") ? "C" : "?");

	memset(&st, 0, sizeof st);
	wc = 0;
	r = mbrtowc(&wc, "A", 1, &st);
	line("mbr.ascii", "%zu:%x:%d", r, (unsigned)wc, mbsinit(&st) != 0);

	memset(&st, 0, sizeof st);
	r = mbrtowc(&wc, "", 1, &st);
	line("mbr.empty", "%zu:%d", r, mbsinit(&st) != 0);

	memset(&st, 0, sizeof st);
	r = mbrtowc(&wc, NULL, 0, &st);
	line("mbr.null", "%zu", r);

	memset(&st, 0, sizeof st);
	errno = 0;
	r = mbrtowc(&wc, "\xc3\xa9", 2, &st);
	line("mbr.high", "%zu:%d:%d", r, r == (size_t)-1 ? errno : 0,
	    mbsinit(&st) != 0);

	memset(&st, 0, sizeof st);
	wc = 0;
	r = wcrtomb(mb, L'A', &st);
	line("wct.ascii", "%zu:%02x", r, (unsigned char)mb[0]);

	memset(&st, 0, sizeof st);
	r = wcrtomb(mb, L'\0', &st);
	line("wct.nul", "%zu:%02x", r, (unsigned char)mb[0]);

	memset(&st, 0, sizeof st);
	errno = 0;
	r = wcrtomb(mb, (wchar_t)0x100, &st);
	line("wct.high", "%zu:%d", r, r == (size_t)-1 ? errno : 0);

	errno = 0;
	r = mbstowcs(ws, "abc", 4);
	line("mbstowcs.3", "%zu:%x.%x.%x", r, (unsigned)ws[0], (unsigned)ws[1],
	    (unsigned)ws[2]);
	r = mbstowcs(NULL, "abcd", 0);
	line("mbstowcs.len", "%zu", r);

	errno = 0;
	r = wcstombs(mb, L"abc", 4);
	line("wcstombs.3", "%zu:%02x%02x%02x", r, (unsigned char)mb[0],
	    (unsigned char)mb[1], (unsigned char)mb[2]);
	r = wcstombs(NULL, L"abcd", 0);
	line("wcstombs.len", "%zu", r);

	memset(ws, 0, sizeof ws);
	src = "ab";
	memset(&st, 0, sizeof st);
	r = mbsrtowcs(ws, &src, 4, &st);
	line("mbsrtowcs", "%zu:%x.%x:%d", r, (unsigned)ws[0], (unsigned)ws[1],
	    src == NULL);

	memset(mb, 0, sizeof mb);
	wsrc = L"cd";
	memset(&st, 0, sizeof st);
	r = wcsrtombs(mb, &wsrc, 4, &st);
	line("wcsrtombs", "%zu:%02x%02x:%d", r, (unsigned char)mb[0],
	    (unsigned char)mb[1], wsrc == NULL);
}

/* ---------------- wide strings ---------------- */

static void
wcs_section(void)
{
	wchar_t d[32];
	wchar_t *p;

	line("wcslen", "%zu", wcslen(L"hello"));
	line("wcschr", "%td", wcschr(L"hello", L'l') - L"hello");
	line("wcschr.miss", "%d", wcschr(L"hello", L'z') == NULL);
	line("wcschr.nul", "%td", wcschr(L"hello", L'\0') - L"hello");
	line("wcsrchr", "%td", wcsrchr(L"hello", L'l') - L"hello");
	line("wcsstr", "%td", wcsstr(L"hello world", L"wor") - L"hello world");
	line("wcsstr.miss", "%d", wcsstr(L"hello", L"xyz") == NULL);
	line("wcsstr.empty", "%d", wcsstr(L"hello", L"") == L"hello");
	line("wcspbrk", "%td", wcspbrk(L"hello", L"ol") - L"hello");
	line("wcspbrk.miss", "%d", wcspbrk(L"hello", L"xy") == NULL);
	line("wcsspn", "%zu", wcsspn(L"aabbc", L"ab"));
	line("wcscspn", "%zu", wcscspn(L"aabbc", L"c"));
	line("wcscmp.eq", "%d", wcscmp(L"abc", L"abc"));
	line("wcscmp.lt", "%d", wcscmp(L"abc", L"abd") < 0);
	line("wcsncmp.cut", "%d", wcsncmp(L"abX", L"abY", 2));
	line("wcsncmp.full", "%d", wcsncmp(L"abX", L"abY", 3) < 0);

	memset(d, L'Z', sizeof d);
	p = wcscpy(d, L"abc");
	line("wcscpy.ret", "%td", p - d);
	line_whex("wcscpy.dst", d, 4);

	memset(d, L'Z', sizeof d);
	p = wcsncpy(d, L"abc", 6);
	line("wcsncpy.pad.ret", "%td", p - d);
	line_whex("wcsncpy.pad.dst", d, 6);

	memset(d, L'Z', sizeof d);
	p = wcsncpy(d, L"abcdef", 3);
	line("wcsncpy.trunc.ret", "%td", p - d);
	line_whex("wcsncpy.trunc.dst", d, 4);

	memset(d, L'Z', sizeof d);
	d[0] = 0;
	wcscat(d, L"xy");
	line_whex("wcscat.dst", d, 4);

	memset(d, L'Z', sizeof d);
	d[0] = 0;
	wcsncat(d, L"abcdef", 3);
	line_whex("wcsncat.dst", d, 6);

	memset(d, L'Z', sizeof d);
	line("wcslcpy.ret", "%zu", wcslcpy(d, L"abc", 6));
	line_whex("wcslcpy.dst", d, 6);

	memset(d, L'Z', sizeof d);
	wcscpy(d, L"ab");
	line("wcslcat.ret", "%zu", wcslcat(d, L"cde", 6));
	line_whex("wcslcat.dst", d, 6);

	memcpy(d, L",a,,b,", sizeof(L",a,,b,"));
	{
		wchar_t *save = NULL, *tok;
		int k = 0;

		for (tok = wcstok(d, L",", &save); tok; tok = wcstok(NULL, L",", &save)) {
			char nm[32];

			snprintf(nm, sizeof nm, "wcstok.tok%d", k);
			line(nm, "%d:%ls", k, tok);
			k++;
		}
		line("wcstok.count", "%d", k);
	}

	{
		wchar_t *end;
		long l;

		errno = 0;
		l = wcstol(L"  -42xyz", &end, 10);
		line("wcstol", "%ld:%ls:%d", l, end, errno);
		errno = 0;
		l = wcstol(L"0x1f", &end, 0);
		line("wcstol.hex", "%ld:%d:%d", l, (int)*end, errno);
	}
}

/* ---------------- wmem ---------------- */

static void
wmem_section(void)
{
	wchar_t d[16];
	const wchar_t *p;

	line("wmemcmp.eq", "%d", wmemcmp(L"abc", L"abc", 3));
	line("wmemcmp.lt", "%d", wmemcmp(L"abc", L"abd", 3) < 0);
	line("wmemcmp.cut", "%d", wmemcmp(L"abX", L"abY", 2));

	p = wmemchr(L"hello", L'l', 5);
	line("wmemchr", "%td", p - L"hello");
	line("wmemchr.miss", "%d", wmemchr(L"hello", L'z', 5) == NULL);

	memset(d, 0, sizeof d);
	wmemcpy(d, L"abcd", 4);
	line_whex("wmemcpy.dst", d, 5);

	memset(d, 0, sizeof d);
	wmemcpy(d, L"abcde", 5);
	wmemmove(d + 1, d, 4);
	line_whex("wmemmove.dst", d, 6);

	memset(d, L'Z', sizeof d);
	wmemset(d, L'x', 3);
	line_whex("wmemset.dst", d, 5);
}

/* ---------------- wcwidth / wctype ---------------- */

static void
ctype_section(void)
{
	line("wcwidth.A", "%d", wcwidth(L'A'));
	line("wcwidth.space", "%d", wcwidth(L' '));
	line("wcwidth.ctl", "%d", wcwidth((wchar_t)0x01));
	line("wcwidth.del", "%d", wcwidth((wchar_t)0x7f));
	line("wcswidth", "%d", wcswidth(L"abc", 3));
	line("wcswidth.ctl", "%d", wcswidth(L"ab\x01", 3));
	line("wcswidth.n", "%d", wcswidth(L"abc", 2));

	line("iswalpha.A", "%d", iswalpha(L'A') != 0);
	line("iswalpha.1", "%d", iswalpha(L'1') != 0);
	line("iswdigit.5", "%d", iswdigit(L'5') != 0);
	line("iswspace.sp", "%d", iswspace(L' ') != 0);
	line("iswprint.ctl", "%d", iswprint((wchar_t)0x01) != 0);
	line("iswalpha.high", "%d", iswalpha((wchar_t)0xe9) != 0);
	line("towupper.a", "%x", (unsigned)towupper(L'a'));
	line("towlower.A", "%x", (unsigned)towlower(L'A'));
	line("towupper.high", "%x", (unsigned)towupper((wchar_t)0xe9));
}

/* ---------------- swprintf ---------------- */

static void
printf_section(void)
{
	wchar_t d[64];
	int r;

	memset(d, L'Z', sizeof d);
	r = swprintf(d, 64, L"%d-%ls-%lc", 42, L"xy", L'z');
	line("swprintf.ret", "%d", r);
	line_whex("swprintf.dst", d, 8);

	memset(d, L'Z', sizeof d);
	r = swprintf(d, 4, L"%ls", L"abcdef");
	line("swprintf.trunc.ret", "%d", r);
	line_whex("swprintf.trunc.dst", d, 5);
}

int
main(int argc, char **argv)
{
	int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, nvar = 0, diffs = 0, i;

	if (check)
		load_variants(argc >= 4 ? argv[3] : NULL);
	mbs_section();
	wcs_section();
	wmem_section();
	ctype_section();
	printf_section();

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
