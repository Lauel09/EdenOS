/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C265: libsystem_c breadth 21.  Extends C261 with fresh corners in
 * stdio, string, wchar, locale, glob, time, scanf, ndbm and regex, plus a
 * second symbol-presence family.  The C261 corpus is included unchanged
 * (C265-build.sh generates a copy with its main renamed) and its families
 * are registered first.  Usage as C230: no args prints c265.<case>=<value>
 * lines for the libc it is linked against; "--check <golden>" compares.
 */
#include <dlfcn.h>
#include <monetary.h>
#include "C261-survey-inc.c"

/* ---------------- shared helpers ---------------- */

static int
x265_vdp(int fd, const char *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vdprintf(fd, fmt, ap);
	va_end(ap);
	return rc;
}

static int
x265_vss(const char *s, const char *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vsscanf(s, fmt, ap);
	va_end(ap);
	return rc;
}

static int x265_gerrcalls;

static int
x265_gerr0(const char *path, int e)
{
	x265_gerrcalls++;
	return 0;
}

static int
x265_gerr1(const char *path, int e)
{
	x265_gerrcalls++;
	return 1;
}

static void
x265_gsetup(void)
{
	x261_touch("a");
	x261_touch("b");
	x261_touch("ab");
	x261_touch(".hidden");
	x261_touch("*");
	x261_touch("]");
	mkdir("dir1", 0755);
	x261_touch("dir1/x");
}

static void
x265_symset(const char *const *v, int n)
{
	unsigned mask = 0;
	int j, present = 0;

	for (j = 0; j < n; j++)
		if (dlsym(RTLD_DEFAULT, v[j]) != NULL) {
			mask |= 1U << j;
			present++;
		}
	r("present=%d mask=%x", present, mask);
}

/* ---------------- stdio 16 ---------------- */

static void
x265_stdio16(int i)
{
	FILE *f;
	char b[64], mem[8];
	char *p;
	size_t n, len = 0;
	int x, y, rc, a, c;
	struct stat sb;

	switch (i) {
	case 0:
		f = fmemopen((void *)"abcde", 5, "r");
		if (!f) { r("open failed"); return; }
		memset(b, 0, sizeof b);
		n = fread(b, 4, 2, f);
		r("n=%zu eof=%d err=%d", n, feof(f) != 0, ferror(f) != 0);
		fclose(f);
		return;
	case 1:
		memset(mem, 'Z', sizeof mem);
		f = fmemopen(mem, 5, "w");
		if (!f) { r("open failed"); return; }
		n = fwrite("abcdef", 1, 6, f);
		rc = ferror(f) != 0;
		r("n=%zu tell=%ld err=%d", n, ftell(f), rc);
		fclose(f);
		r(" buf=%s", escb(mem, sizeof mem));
		return;
	case 2: {
		char vbuf[64];

		memset(vbuf, 'Q', sizeof vbuf);
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		rc = setvbuf(f, vbuf, _IOFBF, sizeof vbuf);
		fputs("hello", f);
		r("set=%d pre=%d tell=%ld", rc, (unsigned char)vbuf[0],
		    ftell(f));
		fflush(f);
		r(" post=%d tell=%ld", (unsigned char)vbuf[0], ftell(f));
		fclose(f);
		return;
	}
	case 3:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		fputs("abc", f);
		rewind(f);
		rc = fseek(f, 5, SEEK_SET);
		x = fgetc(f);
		y = fputc('X', f);
		fflush(f);
		fstat(fileno(f), &sb);
		r("seek=%d c=%d put=%d size=%lld", rc, x, y,
		    (long long)sb.st_size);
		fclose(f);
		return;
	case 4:
		f = fmemopen((void *)"xy", 2, "r");
		if (!f) { r("open failed"); return; }
		x = fgetc(f);
		a = ungetc('1', f);
		c = ungetc('2', f);
		y = fgetc(f);
		r("first=%c u1=%c u2=%c back=%c", x, a, c, y);
		r(" next=%c,%c", fgetc(f), fgetc(f));
		fclose(f);
		return;
	case 5:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		for (a = 0; a < 5; a++)
			putc_unlocked('a' + a, f);
		rewind(f);
		a = 0;
		while ((x = getc_unlocked(f)) != EOF)
			a = a * 10 + (x - 'a');
		r("v=%d eof=%d", a, feof(f) != 0);
		fclose(f);
		return;
	case 6:
		rc = snprintf(b, sizeof b, "%a %a %a %a", 1.0, 0.1, -0.0,
		    1.5);
		r("rc=%d b=%s", rc, esc(b));
		return;
	case 7:
		rc = snprintf(b, sizeof b, "%'d|%'d|%'f", 1234567, -42,
		    1234.5);
		r("rc=%d b=%s", rc, esc(b));
		return;
	case 8:
		a = c = x = 0;
		rc = sscanf("0x10 010 10", "%i %i %i", &a, &c, &x);
		r("rc=%d i=%d,%d,%d", rc, a, c, x);
		return;
	case 9:
		a = open("dp", O_RDWR | O_CREAT | O_TRUNC, 0644);
		if (a < 0) { r("open failed"); return; }
		rc = x265_vdp(a, "%s=%d", "k", 42);
		lseek(a, 0, SEEK_SET);
		memset(b, 0, 8);
		n = read(a, b, 7);
		r("rc=%d n=%zu b=%s", rc, n, esc(b));
		close(a);
		return;
	case 10:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		fputs("ab\ncd", f);
		rewind(f);
		p = fgetln(f, &len);
		r("1 n=%zu s=%s", len, p ? escb(p, len) : "-");
		p = fgetln(f, &len);
		r(" 2 n=%zu s=%s eof=%d", len, p ? escb(p, len) : "-",
		    feof(f) != 0);
		fclose(f);
		return;
	case 11:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		fputc('a', f);
		rewind(f);
		x = fwide(f, 0);
		y = fwide(f, 1);
		r("query=%d setwide=%d back=%d", x, y, fgetc(f));
		fclose(f);
		return;
	default: {
		signed char sc = -5;
		short sh = -300;
		long l = -70000;
		long long ll = -9000000000LL;
		intmax_t im = INTMAX_MIN;
		size_t z = 12;
		ptrdiff_t td = -9;

		rc = snprintf(b, sizeof b, "%hhd %hd %ld %lld %jd %zu %td",
		    sc, sh, l, ll, im, z, td);
		r("rc=%d b=%s", rc, esc(b));
		return;
	}
	}
}

/* ---------------- string 9 ---------------- */

static void
x265_string9(int i)
{
	char b[64];
	char nn[3] = { 'a', 'b', 'c' };
	const char *p, *q;
	char *cp;
	int j;

	switch (i) {
	case 0:
		p = memmem("abcabc", 6, "cab", 3);
		q = memmem("abc", 3, "", 0);
		r("hit=%d empty=%d long=%d", p ? (int)(p - "abcabc") : -1,
		    q ? (int)(q - "abc") : -1,
		    memmem("ab", 2, "abc", 3) == NULL);
		return;
	case 1:
		r("n0=%zu n2=%zu n3=%zu n9=%zu", strnlen("abc", 0),
		    strnlen("abc", 2), strnlen(nn, 3), strnlen("abc", 9));
		return;
	case 2: {
		char eb[128];

		memset(eb, 0, sizeof eb);
		j = strerror_r(2, eb, sizeof eb);
		r("enoent rc=%d b=%s", j, esc(eb));
		memset(eb, 0, sizeof eb);
		j = strerror_r(4095, eb, sizeof eb);
		r(" unk rc=%d b=%s", j, esc(eb));
		memset(eb, 'Q', sizeof eb);
		j = strerror_r(2, eb, 1);
		r(" tiny rc=%d b0=%d", j, (unsigned char)eb[0]);
		return;
	}
	case 3: {
		char mb[16], all[96];

		strmode(S_IFREG | 0644, mb);
		strlcpy(all, mb, sizeof all);
		strmode(S_IFDIR | 0755, mb);
		strlcat(all, mb, sizeof all);
		strmode(S_IFLNK | 0777, mb);
		strlcat(all, mb, sizeof all);
		strmode(S_IFREG | 04755, mb);
		strlcat(all, mb, sizeof all);
		strmode(S_IFREG | 02755, mb);
		strlcat(all, mb, sizeof all);
		strmode(S_IFREG | 01777, mb);
		strlcat(all, mb, sizeof all);
		strmode(S_IFSOCK | 0600, mb);
		strlcat(all, mb, sizeof all);
		r("m=%s", esc(all));
		return;
	}
	case 4:
		r("int=%s kill=%s unk=%s", esc(strsignal(SIGINT)),
		    esc(strsignal(SIGKILL)), esc(strsignal(12345)));
		return;
	case 5:
		p = strnstr("abcabc", "cab", 4);
		q = strnstr("abcabc", "cab", 5);
		r("n4=%d n5=%d empty=%d", p ? (int)(p - "abcabc") : -1,
		    q ? (int)(q - "abcabc") : -1,
		    strnstr("abc", "", 3) ? (int)(strnstr("abc", "", 3) -
		    "abc") : -1);
		return;
	case 6:
		p = memchr("ab\0c", 0, 4);
		q = memchr("ab\0c", 0, 2);
		cp = memchr("ab\0c", 'c', 4);
		r("n4=%d n2=%d c=%d", p ? (int)(p - "ab\0c") : -1,
		    q ? (int)(q - "ab\0c") : -1, cp ? (int)(cp - "ab\0c") : -1);
		return;
	case 7:
		r("sp=%zu sp0=%zu spnone=%zu", strspn("aabbc", "ab"),
		    strspn("abc", ""), strspn("abc", "x"));
		r(" cs=%zu cs0=%zu csnone=%zu", strcspn("abc", "bc"),
		    strcspn("abc", ""), strcspn("abc", "xyz"));
		return;
	case 8:
		memset(b, 'Q', sizeof b);
		cp = stpncpy(b, "ab", 5);
		r("pad ret=%d b=%s tail=%d", (int)(cp - b), escb(b, 6),
		    b[5] == 'Q');
		memset(b, 'Q', sizeof b);
		cp = stpncpy(b, "abcdef", 3);
		r(" full ret=%d b=%s next=%c", (int)(cp - b), escb(b, 3),
		    b[3]);
		return;
	case 9:
		memset(b, 'Q', sizeof b);
		j = (int)strlcpy(b, "abc", 0);
		r("cp0=%d b0=%d", j, (unsigned char)b[0]);
		j = (int)strlcat(b, "xy", 0);
		r(" cat0=%d b0=%d", j, (unsigned char)b[0]);
		b[0] = 0;
		j = (int)strlcat(b, "xy", 1);
		r(" cat1=%d b0=%d", j, (unsigned char)b[0]);
		return;
	case 10:
		strcpy(b, ",,a,b");
		cp = b;
		j = 0;
		while ((p = strsep(&cp, ",")) != NULL && j < 5) {
			r("%s<%s>", j ? " " : "", esc(p));
			j++;
		}
		r(" n=%d rest=%d", j, cp == NULL);
		return;
	case 11:
		r("eq=%d ne=%d n0=%d", timingsafe_bcmp("abc", "abc", 3),
		    timingsafe_bcmp("abc", "abd", 3) != 0,
		    timingsafe_bcmp("abc", "xyz", 0) != 0);
		return;
	default: {
		const char *hi = "\xc3\x84" "BC";

		p = strcasestr(hi, "bc");
		r("match=%d nc=%d", p ? (int)(p - hi) : -1,
		    strncasecmp(hi, "\xc3\xa4" "bc", 4) == 0);
		return;
	}
	}
}

/* ---------------- wchar 10 ---------------- */

static void
x265_wchar10(int i)
{
	wchar_t w[32], *wp;
	wchar_t wc;
	char mb[32], b[64];
	mbstate_t st;
	struct tm tm;
	FILE *f;
	size_t n, k;
	long l;
	unsigned long u;
	long long ll;
	int rc, j;

	switch (i) {
	case 0:
		memset(&st, 0, sizeof st);
		wc = 0;
		k = mbrtowc(&wc, "A", 1, &st);
		r("A=%d wc=%x init=%d", (int)k, (unsigned)wc,
		    mbsinit(&st) != 0);
		memset(&st, 0, sizeof st);
		k = mbrtowc(&wc, "\xc3\xa9", 1, &st);
		r(" half=%d init=%d", (int)k, mbsinit(&st) != 0);
		k = mbrtowc(&wc, "\xa9", 1, &st);
		r(" full=%d wc=%x init=%d", (int)k, (unsigned)wc,
		    mbsinit(&st) != 0);
		return;
	case 1:
		memset(&st, 0, sizeof st);
		n = wcrtomb(mb, L'A', &st);
		r("A=%d %s", (int)n, escb(mb, 1));
		errno = 0;
		n = wcrtomb(mb, (wchar_t)0x110000, &st);
		r(" big=%d errno=%d", (int)n, errno);
		n = wcrtomb(mb, (wchar_t)0, &st);
		r(" nul=%d b0=%d", (int)n, mb[0]);
		return;
	case 2: {
		wchar_t *we, *we2;

		l = wcstol(L"  -101", &we, 2);
		errno = 0;
		u = wcstoul(L"-1", &we2, 10);
		r("l=%ld end=%s u=%lu errno=%d", l, x249_wesc(we, 4), u,
		    errno);
		errno = 0;
		ll = wcstoll(L"9223372036854775808", &we, 10);
		r(" ll=%lld ov=%d errno=%d", ll, ll == LLONG_MAX, errno);
		return;
	}
	case 3:
		wmemset(w, 0, 32);
		rc = swprintf(w, 8, L"%d", 5);
		r("n0=%d", rc);
		rc = swprintf(w, 4, L"%s", L"abcdef");
		r(" trunc=%d", rc);
		rc = swprintf(w, 32, L"%ls|%lc|%5d", L"ab", L'Z', 7);
		r(" ok=%d w=%s", rc, x249_wesc(w, 32));
		return;
	case 4:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		rc = fputws(L"x", f);
		j = fwide(f, 0);
		k = (size_t)fwide(f, -1);
		n = (size_t)fgetc(f);
		r("put=%d q=%d keep=%d byte=%d", rc >= 0, j > 0, (int)k > 0,
		    (int)n == EOF ? -1 : (int)n);
		rewind(f);
		wmemset(w, 0, 8);
		wp = fgetws(w, 8, f);
		r(" rd=%s", wp ? x249_wesc(w, 8) : "-");
		fclose(f);
		return;
	case 5: {
		wchar_t a[8], c[8];
		wchar_t *rp;

		wmemset(a, L'a', 8);
		wmemset(c, L'a', 8);
		r("eq=%d", wmemcmp(a, c, 8));
		c[3] = L'b';
		r(" gt=%d lt=%d n3=%d", wmemcmp(c, a, 8) > 0,
		    wmemcmp(a, c, 8) < 0, wmemcmp(a, c, 3));
		rp = wmemset(a, L'Z', 4);
		r(" ret=%d a=%s", rp == a, x249_wesc(a, 8));
		return;
	}
	case 6: {
		const wchar_t *hay = L"abc";

		wp = wcsstr(L"abcabc", L"cab");
		r("hit=%d", wp ? (int)(wp - L"abcabc") : -1);
		r(" empty=%d miss=%d", wcsstr(hay, L"") == hay,
		    wcsstr(L"ab", L"abc") == NULL);
		wp = wcspbrk(L"abc", L"cb");
		r(" pbrk=%d none=%d", wp ? (int)(wp - L"abc") : -1,
		    wcspbrk(L"abc", L"z") == NULL);
		return;
	}
	case 7:
		r("A=%d comb=%d ctl=%d cjk=%d nul=%d", wcwidth(L'A'),
		    wcwidth((wchar_t)0x301), wcwidth((wchar_t)0x1f),
		    wcwidth((wchar_t)0x4e00), wcwidth(0));
		r(" sw=%d", wcswidth(L"A\x301", 2));
		return;
	case 8:
		r("A=%d eof=%d hi=%d", wctob(L'A'), wctob(WEOF),
		    wctob((wchar_t)0xe9));
		r(" bt=%d bteof=%d", (int)btowc('A'), (int)btowc(EOF));
		return;
	case 9: {
		const char *src = "abc";
		wchar_t dst[4];

		memset(dst, 0, sizeof dst);
		k = mbsrtowcs(dst, &src, 2, NULL);
		r("n=%zu src=%s d=%s", k, src ? src : "(null)",
		    x249_wesc(dst, 4));
		k = mbsrtowcs(dst, &src, 4, NULL);
		r(" rest=%zu src=%d d=%s", k, src == NULL,
		    x249_wesc(dst, 4));
		return;
	}
	case 10: {
		wchar_t wb[128];

		x261_tm(&tm, 2024, 2, 29, 12, 34, 56);
		tm.tm_wday = 4;
		tm.tm_yday = 59;
		wmemset(wb, 0, 128);
		n = wcsftime(wb, 128, L"%c|%x|%X", &tm);
		r("n=%zu s=%s", n, x249_wesc(wb, 128));
		n = wcsftime(wb, 1, L"%Y", &tm);
		r(" tiny=%zu", n);
		return;
	}
	case 11: {
		static const wchar_t src[] = { 'a', 0, 'b', '\n', 'c', 0 };

		f = tmpfile();
		if (!f) { r("open failed"); return; }
		fwrite(src, sizeof(wchar_t), 5, f);
		rewind(f);
		wmemset(w, L'Q', 8);
		wp = fgetws(w, 8, f);
		r("1=%d n=%zu", wp != NULL,
		    wp ? wcscspn(w, L"\n") : (size_t)-1);
		for (j = 0; j < 5; j++)
			r("%s%x", j ? "," : " codes=", (unsigned)w[j]);
		fclose(f);
		return;
	}
	default:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		rc = fwprintf(f, L"%ls|%lc|%d|%5.2f", L"ab", L'Z', 42, 1.5);
		fflush(f);
		rewind(f);
		memset(b, 0, sizeof b);
		n = fread(b, 1, sizeof b - 1, f);
		r("rc=%d n=%zu b=%s", rc, n, esc(b));
		fclose(f);
		return;
	}
}

/* ---------------- locale 16 ---------------- */

static void
x265_locale16(int i)
{
	char b[64], mb[8];
	const char *p, *q;
	struct lconv *lc;
	locale_t loc, dup, old, prev;
	wchar_t wb[8];
	size_t n;
	int j, a, d, s, u;

	switch (i) {
	case 0:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (!loc) { r("new=NULL errno=%d", errno); return; }
		r("ctype=%s", querylocale(LC_CTYPE_MASK, loc));
		r(" time=%s coll=%s", querylocale(LC_TIME_MASK, loc),
		    querylocale(LC_COLLATE_MASK, loc));
		freelocale(loc);
		return;
	case 1:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (!loc) { r("new=NULL errno=%d", errno); return; }
		old = uselocale(loc);
		prev = uselocale(LC_GLOBAL_LOCALE);
		r("old_global=%d prev=%d cur=%d", old == LC_GLOBAL_LOCALE,
		    prev == loc, uselocale((locale_t)0) == LC_GLOBAL_LOCALE);
		uselocale(old);
		freelocale(loc);
		return;
	case 2:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (!loc) { r("new=NULL errno=%d", errno); return; }
		dup = duplocale(loc);
		r("codeset=%s radix=%s", nl_langinfo_l(CODESET, dup),
		    nl_langinfo_l(RADIXCHAR, dup));
		freelocale(dup);
		freelocale(loc);
		return;
	case 3:
		r("codeset=%s", nl_langinfo(CODESET));
		r(" radix=<%s> thou=<%s>", nl_langinfo(RADIXCHAR),
		    nl_langinfo(THOUSEP));
		r(" dt=<%s> yes=<%s> no=<%s>", nl_langinfo(D_T_FMT),
		    nl_langinfo(YESEXPR), nl_langinfo(NOEXPR));
		r(" ccy=<%s> am=<%s> pm=<%s>", nl_langinfo(CRNCYSTR),
		    nl_langinfo(AM_STR), nl_langinfo(PM_STR));
		return;
	case 4:
		lc = localeconv();
		r("dp=<%s> ts=<%s> grp=%zu g0=%d", lc->decimal_point,
		    lc->thousands_sep, strlen(lc->grouping),
		    (int)lc->grouping[0]);
		r(" frac=%d pprec=%d nprec=%d pcs=%d ncs=%d psign=%d nsign=%d",
		    lc->frac_digits, lc->p_cs_precedes, lc->n_cs_precedes,
		    lc->p_sep_by_space, lc->n_sep_by_space,
		    lc->p_sign_posn, lc->n_sign_posn);
		r(" intfrac=%d intp=%d intn=%d", lc->int_frac_digits,
		    lc->int_p_cs_precedes, lc->int_n_cs_precedes);
		return;
	case 5:
		p = setlocale(LC_ALL, NULL);
		r("all=%s", p ? p : "(null)");
		q = setlocale(LC_TIME, NULL);
		r(" time=%s", q ? q : "(null)");
		q = setlocale(LC_TIME, "C");
		r(" set=%s", q ? q : "(null)");
		return;
	case 6: {
		ssize_t sn;

		memset(b, 0, sizeof b);
		sn = strfmon(b, sizeof b, "%n|%i|%.2n|%10.1n", 1234.5, -3.0,
		    99.999, 0.5);
		r("n=%ld b=%s", (long)sn, esc(b));
		return;
	}
	case 7:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (!loc) { r("new=NULL errno=%d", errno); return; }
		memset(b, 0, sizeof b);
		n = strxfrm_l(b, "hello", sizeof b, loc);
		r("lt=%d xf=%zu b=%s", strcoll_l("abc", "abd", loc) < 0, n,
		    esc(b));
		freelocale(loc);
		return;
	case 8:
		memset(wb, 0, sizeof wb);
		errno = 0;
		n = mbstowcs(wb, "\xff\xfe", 8);
		r("n=%zu errno=%d w0=%x", n, errno, (unsigned)wb[0]);
		return;
	case 9:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (!loc) { r("new=NULL errno=%d", errno); return; }
		r("alpha=%d upper=%d hi=%d low=%d",
		    isalpha_l('a', loc) != 0, isupper_l('A', loc) != 0,
		    isalpha_l((unsigned char)0xe9, loc) != 0,
		    tolower_l('A', loc));
		freelocale(loc);
		return;
	case 10:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (!loc) { r("new=NULL errno=%d", errno); return; }
		lc = localeconv_l(loc);
		r("codeset=%s dp=%s", nl_langinfo_l(CODESET, loc),
		    lc->decimal_point);
		freelocale(loc);
		return;
	case 11:
		p = setlocale(LC_CTYPE, "C");
		q = setlocale(LC_NUMERIC, "C");
		r("ct=%s num=%s", p ? p : "-", q ? q : "-");
		r(" query=%s", setlocale(LC_CTYPE, NULL));
		return;
	case 12:
		errno = 0;
		loc = newlocale(LC_ALL_MASK, "xx_YY", NULL);
		r("bad=%d errno=%d", loc == NULL, errno);
		return;
	default:
		a = d = s = u = 0;
		for (j = 0x80; j < 0x100; j++) {
			a += isalpha(j) != 0;
			d += isdigit(j) != 0;
			s += isspace(j) != 0;
			u += isupper(j) != 0;
		}
		r("alpha=%d digit=%d space=%d upper=%d", a, d, s, u);
		memset(mb, 0, sizeof mb);
		r(" mbtowc=%d", mbtowc(wb, "\xc3\xa9", 2));
		return;
	}
}

/* ---------------- glob 15 ---------------- */

static void
x265_glob15(int i)
{
	glob_t g;
	char b[256];
	int rc, j;
	size_t o;

	if (!mkcase()) { r("mkcase failed"); return; }
	x265_gsetup();
	switch (i) {
	case 0:
		memset(&g, 0, sizeof g);
		rc = glob("*", GLOB_MARK, NULL, &g);
		if (rc) { r("rc=%d", rc); return; }
		o = 0;
		for (j = 0; j < (int)g.gl_pathc && o < sizeof b - 32; j++)
			o += (size_t)snprintf(b + o, sizeof b - o, "%s%s",
			    j ? "|" : "", g.gl_pathv[j]);
		r("rc=%d n=%zu p=%s", rc, g.gl_pathc, esc(b));
		globfree(&g);
		return;
	case 1:
		memset(&g, 0, sizeof g);
		rc = glob("*", GLOB_NOSORT, NULL, &g);
		if (rc) { r("rc=%d", rc); return; }
		r("rc=%d n=%zu a=%d b=%d ab=%d dir=%d star=%d br=%d", rc,
		    g.gl_pathc, x261_has(&g, "a"), x261_has(&g, "b"),
		    x261_has(&g, "ab"), x261_has(&g, "dir1"),
		    x261_has(&g, "*"), x261_has(&g, "]"));
		globfree(&g);
		return;
	case 2:
		memset(&g, 0, sizeof g);
		rc = glob("{a,b}{,c}", GLOB_BRACE, NULL, &g);
		if (rc) { r("rc=%d", rc); return; }
		o = 0;
		for (j = 0; j < (int)g.gl_pathc && o < sizeof b - 32; j++)
			o += (size_t)snprintf(b + o, sizeof b - o, "%s%s",
			    j ? "|" : "", g.gl_pathv[j]);
		r("rc=%d n=%zu p=%s", rc, g.gl_pathc, esc(b));
		globfree(&g);
		return;
	case 3:
		memset(&g, 0, sizeof g);
		rc = glob("~", GLOB_TILDE, NULL, &g);
		r("home rc=%d n=%zu p=%s", rc, g.gl_pathc,
		    g.gl_pathc ? g.gl_pathv[0] : "-");
		globfree(&g);
		memset(&g, 0, sizeof g);
		rc = glob("~/zz*", GLOB_TILDE, NULL, &g);
		r(" sub rc=%d n=%zu", rc, g.gl_pathc);
		if (rc == 0)
			globfree(&g);
		return;
	case 4:
		memset(&g, 0, sizeof g);
		rc = glob("zzz*", GLOB_NOCHECK, NULL, &g);
		r("rc=%d n=%zu p=%s", rc, g.gl_pathc,
		    g.gl_pathc ? g.gl_pathv[0] : "-");
		globfree(&g);
		memset(&g, 0, sizeof g);
		rc = glob("a*", GLOB_NOCHECK, NULL, &g);
		r(" hit rc=%d n=%zu", rc, g.gl_pathc);
		globfree(&g);
		return;
	case 5:
		memset(&g, 0, sizeof g);
		g.gl_offs = 3;
		rc = glob("a", GLOB_DOOFFS, NULL, &g);
		r("rc=%d n=%zu z=%d,%d,%d p=%s", rc, g.gl_pathc,
		    g.gl_pathv[0] == NULL, g.gl_pathv[1] == NULL,
		    g.gl_pathv[2] == NULL, g.gl_pathv[3]);
		globfree(&g);
		return;
	case 6:
		memset(&g, 0, sizeof g);
		rc = glob("a", 0, NULL, &g);
		j = glob("b", GLOB_APPEND, NULL, &g);
		r("rc=%d,%d n=%zu p0=%s p1=%s", rc, j, g.gl_pathc,
		    g.gl_pathv[0], g.gl_pathv[1]);
		globfree(&g);
		return;
	case 7:
		if (symlink("loop", "loop") != 0) { r("symlink failed"); return; }
		memset(&g, 0, sizeof g);
		x265_gerrcalls = 0;
		rc = glob("loop/*", 0, x265_gerr0, &g);
		r("loop rc=%d calls=%d", rc, x265_gerrcalls);
		if (rc == 0)
			globfree(&g);
		memset(&g, 0, sizeof g);
		x265_gerrcalls = 0;
		rc = glob("loop/*", GLOB_ERR, x265_gerr1, &g);
		r(" err rc=%d calls=%d abort=%d", rc, x265_gerrcalls,
		    rc == GLOB_ABORTED);
		if (rc == 0)
			globfree(&g);
		return;
	case 8:
		memset(&g, 0, sizeof g);
		rc = glob("a/", 0, NULL, &g);
		r("file rc=%d", rc);
		if (rc == 0)
			globfree(&g);
		memset(&g, 0, sizeof g);
		rc = glob("dir1/", 0, NULL, &g);
		r(" dir rc=%d n=%zu p=%s", rc, g.gl_pathc,
		    g.gl_pathc ? g.gl_pathv[0] : "-");
		if (rc == 0)
			globfree(&g);
		return;
	case 9:
		memset(&g, 0, sizeof g);
		rc = glob("\\a", 0, NULL, &g);
		r("esc rc=%d n=%zu", rc, g.gl_pathc);
		if (rc == 0)
			globfree(&g);
		memset(&g, 0, sizeof g);
		rc = glob("\\a", GLOB_NOESCAPE, NULL, &g);
		r(" noesc rc=%d n=%zu", rc, g.gl_pathc);
		if (rc == 0)
			globfree(&g);
		return;
	case 10:
		memset(&g, 0, sizeof g);
		rc = glob("[]a]", 0, NULL, &g);
		r("br rc=%d n=%zu has_a=%d has_br=%d", rc, g.gl_pathc,
		    rc == 0 ? x261_has(&g, "a") : -1,
		    rc == 0 ? x261_has(&g, "]") : -1);
		if (rc == 0)
			globfree(&g);
		memset(&g, 0, sizeof g);
		rc = glob("[!a]", 0, NULL, &g);
		r(" neg rc=%d n=%zu", rc, g.gl_pathc);
		if (rc == 0)
			globfree(&g);
		return;
	case 11:
		memset(&g, 0, sizeof g);
		rc = glob("", 0, NULL, &g);
		r("empty rc=%d n=%zu", rc, g.gl_pathc);
		if (rc == 0)
			globfree(&g);
		return;
	case 12:
		memset(&g, 0, sizeof g);
		rc = glob("nope*", 0, NULL, &g);
		r("rc=%d n=%zu nomatch=%d", rc, g.gl_pathc,
		    rc == GLOB_NOMATCH);
		return;
	default:
		memset(&g, 0, sizeof g);
		rc = glob("dir1", GLOB_MARK, NULL, &g);
		r("mark rc=%d p=%s", rc, g.gl_pathc ? g.gl_pathv[0] : "-");
		if (rc == 0)
			globfree(&g);
		return;
	}
}

/* ---------------- time 9 ---------------- */

static void
x265_time9(int i)
{
	struct tm tm, tm2, out;
	struct timespec ts, a, c, real1, real2;
	time_t t, t2;
	char b[128];
	const char *p;
	size_t n;
	int j, rc;

	switch (i) {
	case 0:
		x261_tm(&tm, 2024, 2, 29, 12, 0, 0);
		memset(b, 0, sizeof b);
		n = strftime(b, sizeof b, "%s", &tm);
		r("n=%zu b=%s", n, esc(b));
		return;
	case 1:
		memset(&tm, 0, sizeof tm);
		p = strptime("1700000000", "%s", &tm);
		r("rest=<%s> y=%d mo=%d d=%d h=%d mi=%d s=%d",
		    p ? p : "-", tm.tm_year + 1900, tm.tm_mon + 1,
		    tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
		return;
	case 2:
		setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
		tzset();
		x261_tm(&tm, 2024, 3, 10, 2, 30, 0);
		t = mktime(&tm);
		r("gap t=%lld norm=%04d-%02d-%02d %02d:%02d isdst=%d",
		    (long long)t, tm.tm_year + 1900, tm.tm_mon + 1,
		    tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_isdst);
		setenv("TZ", "UTC0", 1);
		tzset();
		return;
	case 3:
		setenv("TZ", "EST5EDT,M3.2.0,M11.1.0", 1);
		tzset();
		x261_tm(&tm, 2024, 11, 3, 1, 30, 0);
		t = mktime(&tm);
		r("amb t=%lld isdst=%d", (long long)t, tm.tm_isdst);
		x261_tm(&tm2, 2024, 11, 3, 1, 30, 0);
		tm2.tm_isdst = 0;
		t2 = mktime(&tm2);
		r(" std t=%lld isdst=%d", (long long)t2, tm2.tm_isdst);
		setenv("TZ", "UTC0", 1);
		tzset();
		return;
	case 4: {
		static const time_t v[] = { 0, -1, 2147483647LL,
		    2147483648LL, 253402300799LL };

		for (j = 0; j < 5; j++) {
			struct tm *tp = gmtime(&v[j]);

			if (!tp) { r("%s%lld=nil", j ? " " : "",
			    (long long)v[j]); continue; }
			r("%s%lld=%04d-%02d-%02d %02d:%02d:%02d wd=%d yd=%d",
			    j ? " " : "", (long long)v[j], tp->tm_year + 1900,
			    tp->tm_mon + 1, tp->tm_mday, tp->tm_hour,
			    tp->tm_min, tp->tm_sec, tp->tm_wday, tp->tm_yday);
		}
		return;
	}
	case 5:
		x261_tm(&tm, 2024, 2, 29, 0, 0, 0);
		t = timegm(&tm);
		x261_tm(&tm, 1969, 12, 31, 23, 59, 59);
		t2 = timegm(&tm);
		r("leap=%lld pre=%lld", (long long)t, (long long)t2);
		return;
	case 6: {
		static const struct { int y, mo, d; } wd[] = {
			{ 2016, 1, 1 }, { 2017, 1, 1 },
			{ 2021, 1, 1 }, { 2022, 1, 1 }
		};

		for (j = 0; j < 4; j++) {
			x261_tm(&tm, wd[j].y, wd[j].mo, wd[j].d, 0, 0, 0);
			mktime(&tm);
			memset(b, 0, sizeof b);
			strftime(b, sizeof b, "%U|%W|%V|%G|%u|%j", &tm);
			r("%s%s", j ? " " : "", esc(b));
		}
		return;
	}
	case 7:
		memset(&ts, 0, sizeof ts);
		rc = timespec_get(&ts, TIME_UTC);
		r("rc=%d sane=%d", rc, ts.tv_sec > 1600000000 &&
		    ts.tv_nsec >= 0 && ts.tv_nsec < 1000000000);
		return;
	case 8:
		clock_gettime(CLOCK_MONOTONIC, &a);
		clock_gettime(CLOCK_MONOTONIC, &c);
		clock_gettime(CLOCK_REALTIME, &real1);
		clock_gettime(CLOCK_REALTIME, &real2);
		r("mono=%d real=%d res=%ld",
		    c.tv_sec > a.tv_sec || (c.tv_sec == a.tv_sec &&
		    c.tv_nsec >= a.tv_nsec), real1.tv_sec > 1600000000,
		    clock_getres(CLOCK_MONOTONIC, &ts) == 0 ?
		    ts.tv_nsec : -1L);
		return;
	case 9:
		t = -86400;
		p = ctime_r(&t, b);
		r("p=%d b=%s", p != NULL, esc(b));
		return;
	case 10:
		x261_tm(&tm, 2024, 1, 32, 25, 61, 61);
		t = mktime(&tm);
		localtime_r(&t, &out);
		r("t=%lld norm=%04d-%02d-%02d %02d:%02d:%02d",
		    (long long)t, out.tm_year + 1900, out.tm_mon + 1,
		    out.tm_mday, out.tm_hour, out.tm_min, out.tm_sec);
		return;
	case 11:
		x261_tm(&tm, 2024, 6, 1, 12, 0, 0);
		t = mktime(&tm);
		localtime_r(&t, &tm);
		memset(b, 0, sizeof b);
		strftime(b, sizeof b, "%z|%Z", &tm);
		setenv("TZ", "EST5", 1);
		tzset();
		x261_tm(&tm2, 2024, 6, 1, 12, 0, 0);
		t = mktime(&tm2);
		localtime_r(&t, &tm2);
		strftime(b + strlen(b) + 1, sizeof b - strlen(b) - 1, "%z|%Z",
		    &tm2);
		r("utc=<%s> est=<%s>", esc(b), esc(b + strlen(b) + 1));
		setenv("TZ", "UTC0", 1);
		tzset();
		return;
	case 12:
		memset(&tm, 0, sizeof tm);
		p = strptime("2024-01-02 03:04:05 +0530",
		    "%Y-%m-%d %H:%M:%S %z", &tm);
		r("rest=<%s> y=%d mo=%d d=%d h=%d mi=%d s=%d off=%ld",
		    p ? p : "-", tm.tm_year + 1900, tm.tm_mon + 1,
		    tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec,
		    (long)tm.tm_gmtoff);
		return;
	default:
		x261_tm(&tm, 2024, 1, 1, 0, 0, 0);
		memset(b, 'Q', sizeof b);
		n = strftime(b, 5, "%Y-%m-%d", &tm);
		r("small=%zu b0=%d", n, (unsigned char)b[0]);
		memset(b, 'Q', sizeof b);
		n = strftime(b, 11, "%Y-%m-%d", &tm);
		r(" exact=%zu b=%s", n, esc(b));
		return;
	}
}

/* ---------------- scanf 10 ---------------- */

static void
x265_scanf10(int i)
{
	char s1[16], s2[16], s3[16], s4[8], s5[8];
	char *mp;
	long double ld = 0, ld2 = 0;
	double d = 0, e = 0;
	wchar_t wc = 0, ws[8];
	int rc, a = -1, c = -1, q = 0, n1 = -1, n2 = -1, v = 0;
	unsigned u1 = 0, u2 = 0, u3 = 0;
	void *pv = NULL;

	switch (i) {
	case 0: {
		signed char sc = 0;
		short sh = 0;
		long l = 0;
		long long ll = 0;
		intmax_t im = 0;
		size_t z = 0;
		ptrdiff_t td = 0;

		rc = sscanf("-5 -300 -70000 -9000000000 "
		    "-9223372036854775808 12 -9",
		    "%hhd %hd %ld %lld %jd %zu %td",
		    &sc, &sh, &l, &ll, &im, &z, &td);
		r("rc=%d %d %d %ld %lld %jd %zu %td", rc, sc, sh, l, ll,
		    im, z, td);
		return;
	}
	case 1:
		rc = sscanf("1.25 2.5e3", "%Lf %Lf", &ld, &ld2);
		r("rc=%d a=%.2Lf b=%.2Lf", rc, ld, ld2);
		return;
	case 2:
		rc = sscanf("0x1.8p1 -0x1p-2", "%la %la", &d, &e);
		r("rc=%d d=%.3f e=%.3f", rc, d, e);
		return;
	case 3:
		memset(ws, 0, sizeof ws);
		rc = sscanf("Q hello", "%lc %ls", &wc, ws);
		r("rc=%d wc=%x ws=%s", rc, (unsigned)wc, x249_wesc(ws, 8));
		return;
	case 4:
		rc = sscanf("12 34", "%d%n %*d%n", &v, &n1, &n2);
		r("rc=%d v=%d n1=%d n2=%d", rc, v, n1, n2);
		return;
	case 5:
		memset(s1, 0, sizeof s1);
		memset(s2, 0, sizeof s2);
		rc = sscanf("a]b c", "%[]a] %[^c]", s1, s2);
		r("rc=%d s1=%s s2=%s", rc, esc(s1), esc(s2));
		return;
	case 6:
		memset(s3, 0, sizeof s3);
		rc = sscanf("ab]cd", "%[^]]", s3);
		r("rc=%d s=%s", rc, esc(s3));
		return;
	case 7:
		rc = sscanf("12x34", "%d-%d", &a, &c);
		r("rc=%d a=%d c=%d", rc, a, c);
		rc = sscanf("12x34", "%dx%d", &a, &c);
		r(" ok rc=%d a=%d c=%d", rc, a, c);
		return;
	case 8:
		rc = sscanf("", "%d", &q);
		r("rc=%d q=%d", rc, q);
		rc = sscanf("   ", "%d", &q);
		r(" ws rc=%d", rc);
		return;
	case 9:
		rc = sscanf("0x1234", "%p", &pv);
		r("rc=%d p=%lx", rc, (unsigned long)pv);
		return;
	case 10:
		rc = sscanf("0x1f 077 -8", "%x %o %x", &u1, &u2, &u3);
		r("rc=%d x=%u o=%u neg=%x", rc, u1, u2, u3);
		return;
	case 11:
		memset(s4, 0, sizeof s4);
		memset(s5, 0, sizeof s5);
		rc = sscanf("abcdef", "%3s%2c", s4, s5);
		r("rc=%d s4=%s c=%02x%02x", rc, s4,
		    (unsigned char)s5[0], (unsigned char)s5[1]);
		return;
	case 12:
		mp = NULL;
		rc = sscanf("hello42", "%m[a-z]%d", &mp, &v);
		r("rc=%d p=%s v=%d", rc, mp ? esc(mp) : "-", v);
		free(mp);
		mp = NULL;
		rc = sscanf("xyz", "%ms", &mp);
		r(" s rc=%d p=%s", rc, mp ? esc(mp) : "-");
		free(mp);
		return;
	default: {
		int v1 = 0, v2 = 0;

		rc = x265_vss("7:8", "%d:%d", &v1, &v2);
		r("rc=%d v=%d,%d", rc, v1, v2);
		return;
	}
	}
}

/* ---------------- ndbm 5 ---------------- */

static void
x265_ndbm5(int i)
{
	DBM *d;
	datum k, got;
	char bigk[512];
	static char bigv[8000];
	char kb[16];
	int rc, rc2, j, sum;

	if (!mkcase()) { r("mkcase failed"); return; }
	switch (i) {
	case 0:
		d = dbm_open("t0", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		rc = dbm_store(d, x239_k("k"), x239_k("v"), DBM_REPLACE);
		got = dbm_fetch(d, x239_k("k"));
		r("rc=%d got=%s", rc, x239_datum(got));
		dbm_close(d);
		return;
	case 1:
		d = dbm_open("t1", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("a"), x239_k("1"), DBM_INSERT);
		dbm_store(d, x239_k("b"), x239_k("2"), DBM_INSERT);
		dbm_delete(d, x239_k("a"));
		got = dbm_fetch(d, x239_k("a"));
		k = dbm_firstkey(d);
		r("fetch=%d first=%s", got.dptr == NULL, x239_datum(k));
		dbm_close(d);
		return;
	case 2:
		d = dbm_open("t2", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		errno = 0;
		rc = dbm_store(d, x239_kd("", 0), x239_k("v"), DBM_INSERT);
		r("rc=%d errno=%d", rc, errno);
		got = dbm_fetch(d, x239_kd("", 0));
		r(" got=%d", got.dptr != NULL);
		dbm_close(d);
		return;
	case 3:
		d = dbm_open("t3", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		errno = 0;
		got = dbm_fetch(d, x239_k("nope"));
		r("null=%d errno=%d", got.dptr == NULL, errno);
		dbm_close(d);
		return;
	case 4:
		d = dbm_open("t4", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		for (j = 0; j < 10; j++) {
			snprintf(kb, sizeof kb, "key%d", j);
			dbm_store(d, x239_k(kb), x239_k("v"), DBM_INSERT);
		}
		dbm_delete(d, x239_k("key3"));
		dbm_delete(d, x239_k("key7"));
		dbm_store(d, x239_k("key5"), x239_k("w"), DBM_REPLACE);
		sum = 0;
		j = 0;
		for (k = dbm_firstkey(d); k.dptr != NULL;
		    k = dbm_nextkey(d)) {
			sum += k.dptr[k.dsize - 1] - '0';
			j++;
		}
		r("n=%d sum=%d", j, sum);
		dbm_close(d);
		return;
	case 5:
		d = dbm_open("t5", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		memset(bigv, 'V', sizeof bigv);
		rc = dbm_store(d, x239_k("big"), x239_kd(bigv, sizeof bigv),
		    DBM_INSERT);
		got = dbm_fetch(d, x239_k("big"));
		r("rc=%d size=%d ok=%d", rc, got.dsize,
		    got.dptr && got.dptr[0] == 'V' &&
		    got.dptr[got.dsize - 1] == 'V');
		dbm_close(d);
		return;
	case 6:
		d = dbm_open("t6", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		memset(bigk, 'K', sizeof bigk);
		rc = dbm_store(d, x239_kd(bigk, 500), x239_k("v"),
		    DBM_INSERT);
		got = dbm_fetch(d, x239_kd(bigk, 500));
		r("rc=%d got=%s", rc, x239_datum(got));
		dbm_close(d);
		return;
	case 7:
		d = dbm_open("t7", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("k"), x239_k("v"), DBM_INSERT);
		dbm_close(d);
		d = dbm_open("t7", O_RDONLY, 0);
		if (!d) { r("reopen=NULL errno=%d", errno); return; }
		errno = 0;
		rc = dbm_store(d, x239_k("k2"), x239_k("v"), DBM_INSERT);
		r("rc=%d errno=%d", rc, errno);
		got = dbm_fetch(d, x239_k("k"));
		r(" got=%s", x239_datum(got));
		dbm_close(d);
		return;
	case 8:
		d = dbm_open("t8", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		errno = 0;
		rc = dbm_delete(d, x239_k("nope"));
		r("rc=%d errno=%d", rc, errno);
		dbm_close(d);
		return;
	default:
		d = dbm_open("t9", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		rc = dbm_store(d, x239_k("k"), x239_k("v1"), DBM_INSERT);
		rc2 = dbm_store(d, x239_k("k"), x239_k("v2"), DBM_INSERT);
		got = dbm_fetch(d, x239_k("k"));
		r("rc=%d,%d got=%s", rc, rc2, x239_datum(got));
		dbm_close(d);
		return;
	}
}

/* ---------------- regex 16 ---------------- */

static void
x265_regex16(int i)
{
	regex_t re;
	regmatch_t m[5];
	char b[64];
	size_t n;
	int rc, rc2, x, y, z, so0, eo0, so1, eo1, so2, eo2;

	switch (i) {
	case 0:
		rc = regcomp(&re, "a{3,1}", REG_EXTENDED);
		r("br=%d", rc);
		rc = regcomp(&re, "(a", REG_EXTENDED);
		r(" paren=%d", rc);
		rc = regcomp(&re, "a\\", REG_EXTENDED);
		r(" esc=%d", rc);
		rc = regcomp(&re, "(a)\\2", 0);
		r(" sub=%d", rc);
		rc = regcomp(&re, "*a", REG_EXTENDED);
		r(" star=%d", rc);
		return;
	case 1:
		rc = regcomp(&re, "b+", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		memset(m, 0, sizeof m);
		m[0].rm_so = 1;
		m[0].rm_eo = 4;
		x = regexec(&re, "abbc", 1, m, REG_STARTEND);
		r("m=%d so=%d eo=%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		m[0].rm_so = 3;
		m[0].rm_eo = 4;
		y = regexec(&re, "abbc", 1, m, REG_STARTEND);
		r(" miss=%d", y);
		regfree(&re);
		return;
	case 2:
		rc = regcomp(&re, "a.b", REG_EXTENDED | REG_NEWLINE);
		if (rc) { r("comp=%d", rc); return; }
		x = regexec(&re, "a\nb", 0, NULL, 0);
		y = regexec(&re, "axb", 0, NULL, 0);
		regfree(&re);
		rc = regcomp(&re, "[^x]+$", REG_EXTENDED | REG_NEWLINE);
		memset(m, 0, sizeof m);
		z = regexec(&re, "ab\ncd", 1, m, 0);
		r("dot=%d,%d line=%d eo=%d", x, y, z, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 3:
		rc = regcomp(&re, "^b", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		memset(m, 0, sizeof m);
		m[0].rm_so = 1;
		m[0].rm_eo = 4;
		x = regexec(&re, "abbc", 1, m, REG_STARTEND);
		memset(m, 0, sizeof m);
		m[0].rm_so = 1;
		m[0].rm_eo = 4;
		y = regexec(&re, "abbc", 1, m, REG_STARTEND | REG_NOTBOL);
		r("bol=%d notbol=%d", x, y);
		regfree(&re);
		return;
	case 4:
		rc = regcomp(&re, "", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		memset(m, 0, sizeof m);
		x = regexec(&re, "abc", 1, m, 0);
		r("comp=%d first=%d,%d,%d", rc, x, (int)m[0].rm_so,
		    (int)m[0].rm_eo);
		y = regexec(&re, "", 1, m, 0);
		r(" empty=%d,%d", y, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 5:
		rc = regcomp(&re, "(a)(b)?", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		memset(m, -1, sizeof m);
		x = regexec(&re, "a", 5, m, 0);
		r("x=%d 0=%d-%d 1=%d-%d 2=%d-%d 3=%d", x, (int)m[0].rm_so,
		    (int)m[0].rm_eo, (int)m[1].rm_so, (int)m[1].rm_eo,
		    (int)m[2].rm_so, (int)m[2].rm_eo, (int)m[3].rm_so);
		regfree(&re);
		return;
	case 6:
		rc = regcomp(&re, "[a-c]+", REG_EXTENDED | REG_ICASE);
		if (rc) { r("comp=%d", rc); return; }
		memset(m, 0, sizeof m);
		x = regexec(&re, "xAbCz", 1, m, 0);
		r("x=%d so=%d eo=%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 7:
		rc = regcomp(&re, "a|ab|abc", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		memset(m, 0, sizeof m);
		x = regexec(&re, "abcd", 1, m, 0);
		r("x=%d eo=%d", x, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 8:
		rc = regcomp(&re, "\\(\\(a\\)b\\)\\2\\1", 0);
		if (rc) { r("comp=%d", rc); return; }
		memset(m, 0, sizeof m);
		x = regexec(&re, "xabaabz", 3, m, 0);
		r("m=%d 1=%d-%d 2=%d-%d", x, (int)m[1].rm_so,
		    (int)m[1].rm_eo, (int)m[2].rm_so, (int)m[2].rm_eo);
		regfree(&re);
		return;
	case 9:
		rc = regcomp(&re, "(", REG_EXTENDED);
		memset(b, 'Q', sizeof b);
		n = regerror(rc, &re, b, sizeof b);
		r("full=%zu b=%s", n, esc(b));
		memset(b, 'Q', sizeof b);
		n = regerror(rc, &re, b, 1);
		r(" one=%zu b0=%d", n, (unsigned char)b[0]);
		n = regerror(rc, &re, NULL, 0);
		r(" null=%zu", n);
		return;
	case 10:
		rc = regcomp(&re, "a\\.b", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		x = regexec(&re, "a.b", 0, NULL, 0);
		y = regexec(&re, "axb", 0, NULL, 0);
		regfree(&re);
		rc = regcomp(&re, "a{", 0);
		if (rc) { r("dot=%d,%d brace comp=%d", x, y, rc); return; }
		z = regexec(&re, "a{", 0, NULL, 0);
		r("dot=%d,%d brace=%d", x, y, z);
		regfree(&re);
		return;
	case 11:
		rc = regcomp(&re, "[]-]+", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		x = regexec(&re, "a]-b", 0, NULL, 0);
		regfree(&re);
		rc = regcomp(&re, "[^]a]", REG_EXTENDED);
		if (rc) { r("set=%d neg comp=%d", x, rc); return; }
		y = regexec(&re, "b", 0, NULL, 0);
		z = regexec(&re, "]", 0, NULL, 0);
		r("set=%d neg=%d,%d", x, y, z);
		regfree(&re);
		return;
	case 12:
		rc = regcomp(&re, "(a)(b)(c)", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		memset(m, -1, sizeof m);
		x = regexec(&re, "abc", 2, m, 0);
		r("x=%d 0=%d-%d 1=%d-%d 2=%d", x, (int)m[0].rm_so,
		    (int)m[0].rm_eo, (int)m[1].rm_so, (int)m[1].rm_eo,
		    (int)m[2].rm_so);
		regfree(&re);
		return;
	default:
		rc = regcomp(&re, "b", REG_EXTENDED | REG_NOSUB);
		if (rc) { r("comp=%d", rc); return; }
		memset(m, 0, sizeof m);
		m[0].rm_so = 0;
		m[0].rm_eo = 1;
		x = regexec(&re, "abc", 1, m, REG_STARTEND);
		y = regexec(&re, "abc", 0, NULL, 0);
		rc2 = regexec(&re, "abc", 1, m, REG_STARTEND | REG_NOTBOL);
		r("sub=%d,%d,%d", x, y, rc2);
		regfree(&re);
		return;
	}
	(void)so0; (void)eo0; (void)so1; (void)eo1; (void)so2; (void)eo2;
}

/* ---------------- sym 2 ---------------- */

static void
x265_sym2(int i)
{
	static const char *const g0[] = { "fgetln", "fpurge", "funopen",
	    "fmemopen", "open_memstream", "fwide", "fputws", "fgetws" };
	static const char *const g1[] = { "mempcpy", "strchrnul", "strndup",
	    "strnlen", "stpncpy", "strnstr", "memmem", "strcasestr" };
	static const char *const g2[] = { "reallocf", "malloc_size",
	    "malloc_good_size", "malloc_usable_size", "arc4random_uniform",
	    "arc4random_buf", "getentropy", "issetugid" };
	static const char *const g3[] = { "fparseln", "strmode", "strsignal",
	    "setprogname", "getprogname", "setproctitle", "strtofflags" };
	static const char *const g4[] = { "timegm", "timelocal", "difftime",
	    "timespec_get", "clock_gettime", "asctime_r", "ctime_r",
	    "strptime" };
	static const char *const g5[] = { "wcslcpy", "wcslcat", "wcsnlen",
	    "wcwidth", "wcswidth", "wcstok", "wcsdup", "wcsftime" };
	static const char *const g6[] = { "querylocale", "localeconv_l",
	    "nl_langinfo_l", "duplocale", "freelocale", "uselocale",
	    "newlocale", "strfmon_l" };
	static const char *const g7[] = { "iconv_open", "iconv",
	    "iconv_close", "iconvctl" };
	static const char *const g8[] = { "dbm_open", "dbm_close",
	    "dbm_store", "dbm_fetch", "dbm_delete", "dbm_firstkey",
	    "dbm_nextkey", "dbm_error", "dbm_clearerr", "dbm_dirfno",
	    "dbm_pagfno" };
	static const char *const g9[] = { "asprintf", "vasprintf", "dprintf",
	    "vdprintf", "fgetwln", "getline", "getdelim", "open_wmemstream" };
	static const char *const g10[] = { "mergesort", "heapsort",
	    "radixsort", "sradixsort", "qsort_r", "tsearch", "tdelete",
	    "twalk", "tfind" };
	static const char *const g11[] = { "fts_open", "fts_read",
	    "fts_close", "fts_children", "nftw", "ftw", "fts_set" };
	static const char *const g12[] = { "strcasecmp_l", "strncasecmp_l",
	    "strcoll_l", "strxfrm_l", "strtod_l", "strtol_l" };
	const char *const *v;
	int n;

	switch (i) {
	case 0: v = g0; n = 8; break;
	case 1: v = g1; n = 8; break;
	case 2: v = g2; n = 8; break;
	case 3: v = g3; n = 7; break;
	case 4: v = g4; n = 8; break;
	case 5: v = g5; n = 8; break;
	case 6: v = g6; n = 8; break;
	case 7: v = g7; n = 4; break;
	case 8: v = g8; n = 11; break;
	case 9: v = g9; n = 8; break;
	case 10: v = g10; n = 9; break;
	case 11: v = g11; n = 7; break;
	default: v = g12; n = 6; break;
	}
	x265_symset(v, n);
}

/* ---------------- registration ---------------- */

static void
c265_register(void)
{
	int i;

	c261_register();
	for (i = 0; i < 13; i++)
		addf("stdio16", i, x265_stdio16);
	for (i = 0; i < 13; i++)
		addf("string9", i, x265_string9);
	for (i = 0; i < 13; i++)
		addf("wchar10", i, x265_wchar10);
	for (i = 0; i < 14; i++)
		addf("locale16", i, x265_locale16);
	for (i = 0; i < 14; i++)
		addf("glob15", i, x265_glob15);
	for (i = 0; i < 14; i++)
		addf("time9", i, x265_time9);
	for (i = 0; i < 14; i++)
		addf("scanf10", i, x265_scanf10);
	for (i = 0; i < 10; i++)
		addf("ndbm5", i, x265_ndbm5);
	for (i = 0; i < 14; i++)
		addf("regex16", i, x265_regex16);
	for (i = 0; i < 13; i++)
		addf("sym2", i, x265_sym2);
}

/* ---------------- main ---------------- */

int
main(int argc, char **argv)
{
	int i, check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, diffs = 0, skipped = 0;

	if (argc >= 2 && strcmp(argv[1], "--spawn-child") == 0) {
		char c = 'x';
		ssize_t k = write(1, &c, 1);

		_exit(k < 0 && errno == EBADF ? 3 : k < 0 ? 4 : 0);
	}
	if (argc >= 2 && strcmp(argv[1], "--cwd-base") == 0) {
		char cwd[PATH_MAX];
		const char *base = cwd;
		const char *q;

		if (getcwd(cwd, sizeof cwd)) {
			for (q = cwd; *q; q++)
				if (*q == '/')
					base = q + 1;
			(void)!write(1, base, strlen(base));
			(void)!write(1, "\n", 1);
		}
		_exit(0);
	}
	self_path = argv[0];
	setlocale(LC_ALL, "C");
	unsetenv("LANG");
	unsetenv("LC_ALL");
	setenv("TZ", "UTC0", 1);
	tzset();
	setenv("HOME", "/c183home", 1);
	{ struct passwd *pw; struct group *gr;
	  setpwent(); pw = getpwent(); (void)pw; endpwent();
	  setgrent(); gr = getgrent(); (void)gr; endgrent(); }
	snprintf(c183_wd, sizeof(c183_wd), "/tmp/c183.XXXXXX");
	if (!mkdtemp(c183_wd)) {
		fprintf(stderr, "C265: cannot create work dir\n");
		return 2;
	}
	c265_register();

	if (!check) {
		const char *only = getenv("C265_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c265.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C265: cannot open golden %s\n", argv[2]);
			rmrf(c183_wd);
			return 2;
		}
		while (fgets(line, sizeof line, f)) {
			char *eq = strchr(line, '=');
			const char *host;
			char out[MAXRES];
			int j, found = 0;

			line[strcspn(line, "\r\n")] = 0;
			if (line[0] == '#' || !eq)
				continue;
			*eq = 0;
			host = eq + 1;
			n++;
			for (j = 0; j < c183_ncases; j++) {
				char key[128];

				snprintf(key, sizeof key, "c265.%s",
				    c183_cases[j].name);
				if (strcmp(key, line) != 0)
					continue;
				found = 1;
				if (strncmp(host, "CRASH", 5) == 0) {
					skipped++;
					break;
				}
				run_case(&c183_cases[j], out, sizeof out);
				if (strncmp(out, "SKIP", 4) == 0) {
					skipped++;
					printf("C265-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C265-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C265-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C265-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
