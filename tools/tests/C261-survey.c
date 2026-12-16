/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C261: libsystem_c breadth 20.  Extends C256 with fresh corners in
 * stdio, string, wchar, locale, glob, time, scanf, ndbm and regex, and
 * pins libSystem symbol presence for the functions the earlier lanes
 * found missing from the arm64 sysroot.  The C256 corpus is included
 * unchanged (C261-build.sh generates a copy with its main renamed) and
 * its families are registered first.  Usage as C230: no args prints
 * c261.<case>=<value> lines for the libc it is linked against;
 * "--check <golden>" compares them.
 */
#include <dlfcn.h>
#include <monetary.h>
#include "C256-survey-inc.c"

/* ---------------- shared helpers ---------------- */

static void
x261_tm(struct tm *t, int y, int mo, int d, int h, int mi, int s)
{
	memset(t, 0, sizeof *t);
	t->tm_year = y - 1900;
	t->tm_mon = mo - 1;
	t->tm_mday = d;
	t->tm_hour = h;
	t->tm_min = mi;
	t->tm_sec = s;
	t->tm_isdst = -1;
}

static int
x261_vfp(FILE *f, const char *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vfprintf(f, fmt, ap);
	va_end(ap);
	return rc;
}

static void
x261_touch(const char *name)
{
	FILE *f = fopen(name, "w");

	if (f)
		fclose(f);
}

static int
x261_has(glob_t *g, const char *name)
{
	size_t j;

	for (j = 0; j < g->gl_pathc; j++)
		if (strcmp(g->gl_pathv[j], name) == 0)
			return 1;
	return 0;
}

/* ---------------- stdio 15 ---------------- */

static void
x261_stdio15(int i)
{
	FILE *f;
	char b[64], buf[32], *mp = NULL, *p;
	size_t len = 0, n;
	int x, y, rc, a, c;

	switch (i) {
	case 0:
		f = fmemopen((void *)"abc", 3, "r");
		if (!f) { r("open failed"); return; }
		memset(b, 0, sizeof b);
		n = fread(b, 2, 3, f);
		r("n=%zu b=%s eof=%d err=%d", n, escb(b, 6),
		    feof(f) != 0, ferror(f) != 0);
		fclose(f);
		return;
	case 1:
		f = fmemopen((void *)"abc", 3, "r");
		if (!f) { r("open failed"); return; }
		x = fgetc(f);
		y = ungetc('X', f);
		rc = fseek(f, 0, SEEK_SET);
		r("x=%c u=%c seek=%d next=%c", x, y, rc, fgetc(f));
		fclose(f);
		return;
	case 2:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		fputs("0123456789", f);
		rewind(f);
		fgetc(f); fgetc(f); fgetc(f); fgetc(f);
		{
			fpos_t pos;

			if (fgetpos(f, &pos) != 0) { r("getpos failed"); fclose(f); return; }
			while (fgetc(f) != EOF)
				;
			rc = fsetpos(f, &pos);
			r("rc=%d next=%c", rc, fgetc(f));
		}
		fclose(f);
		return;
	case 3:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		fputs("0123456789", f);
		rc = fseek(f, -3, SEEK_END);
		x = (int)ftell(f);
		y = fgetc(f);
		a = fseek(f, 2, SEEK_CUR);
		c = (int)ftell(f);
		r("seek=%d tell=%d c=%c cur=%d tell2=%d", rc, x, y, a, c);
		fclose(f);
		return;
	case 4:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		rc = setvbuf(f, NULL, _IONBF, 0);
		fputs("abc", f);
		r("rc=%d tell=%d", rc, (int)ftell(f));
		fclose(f);
		return;
	case 5:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		fputc('a', f);
		rc = setvbuf(f, NULL, _IOFBF, 0);
		r("late=%d", rc != 0);
		fclose(f);
		return;
	case 6:
		if (!mkcase()) { r("mkcase failed"); return; }
		f = fopen("fr", "w");
		if (!f) { r("open failed"); return; }
		fputs("one", f);
		fclose(f);
		f = fopen("fr", "r");
		if (!f) { r("open2 failed"); return; }
		x = fgetc(f);
		f = freopen("fr", "a", f);
		rc = f ? 0 : -1;
		if (f) {
			fputs("two", f);
			fclose(f);
		}
		f = fopen("fr", "r");
		if (!f) { r("open3 failed"); return; }
		memset(b, 0, sizeof b);
		p = fgets(b, sizeof b, f);
		fclose(f);
		r("x=%c reopen=%d all=%s", x, rc, p ? esc(b) : "-");
		return;
	case 7:
		rc = snprintf(b, sizeof b, "%.3s|%8.2s|%-8.3s|%.0s|%*.*s",
		    "abcdef", "xy", "ghij", "kl", 6, 2, "mn");
		r("rc=%d b=%s", rc, esc(b));
		return;
	case 8:
		rc = snprintf(b, sizeof b, "%#o %#x %#X %+d % d %05d %-5d| %#.0x %#.0o %5.3d",
		    8, 255, 255, 5, 5, 42, 42, 0, 0, 7);
		r("rc=%d b=%s", rc, esc(b));
		return;
	case 9:
		f = fmemopen((void *)"12 34", 5, "r");
		if (!f) { r("open failed"); return; }
		a = -1; c = -1;
		rc = fscanf(f, "%d%n %d%n", &x, &a, &y, &c);
		r("rc=%d x=%d y=%d n1=%d n2=%d eof=%d", rc, x, y, a, c,
		    feof(f) != 0);
		fclose(f);
		return;
	case 10:
		f = open_memstream(&mp, &len);
		if (!f) { r("open failed"); return; }
		rc = x261_vfp(f, "%d/%s/%c/%%/%ld", 7, "s", 'z', 1234567890123L);
		fflush(f);
		r("rc=%d len=%zu b=%s", rc, len, esc(mp));
		fclose(f);
		free(mp);
		return;
	case 11:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		fwrite("a\0bc\n", 1, 5, f);
		rewind(f);
		memset(b, 'Q', sizeof b);
		p = fgets(b, sizeof b, f);
		r("p=%d b=%s nul=%d", p != NULL, escb(b, 5), b[1] == 0);
		fclose(f);
		return;
	default:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		fputs("line1\nline2", f);
		rewind(f);
		memset(buf, 0, sizeof buf);
		n = fread(buf, 1, 4, f);
		x = fgetc(f);
		y = fgetc(f);
		r("n=%zu b=%s x=%c y=%c", n, escb(buf, 4), x, y);
		fclose(f);
		return;
	}
}

/* ---------------- string 8 ---------------- */

static void
x261_string8(int i)
{
	char b[32], c[32];
	char *p, *q, *sv, *d;
	int j;

	switch (i) {
	case 0:
		memset(b, 'Q', sizeof b);
		p = stpcpy(b, "hello");
		r("ret=%d b=%s tail=%d", (int)(p - b), esc(b), b[6] == 'Q');
		return;
	case 1:
		p = strcasestr("AbCdEf", "cde");
		r("f=%d", p ? (int)(p - "AbCdEf") : -1);
		r(" nf=%d", strcasestr("abc", "xyz") == NULL);
		p = strcasestr("abc", "");
		r(" empty=%d", p ? (int)(p - "abc") : -1);
		return;
	case 2:
		r("n0=%zu n2=%zu n9=%zu", strnlen("abc", 0),
		    strnlen("abc", 2), strnlen("abc", 9));
		return;
	case 3:
		strcpy(b, "abcdef");
		memmove(b + 2, b, 4);
		r("fwd=%s", esc(b));
		strcpy(b, "abcdef");
		memmove(b, b + 2, 4);
		r(" back=%s", esc(b));
		return;
	case 4:
		strcpy(b, "a,,b,");
		p = b;
		j = 0;
		while ((q = strsep(&p, ",")) != NULL && j < 6) {
			r("%s<%s>", j ? " " : "", esc(q));
			j++;
		}
		r(" n=%d rest=%d", j, p == NULL);
		return;
	case 5:
		strcpy(b, ",;a,,b");
		p = strtok(b, ",;");
		r("1=%s", esc(p));
		j = 0;
		while ((p = strtok(NULL, ",;")) != NULL) {
			r(" %s", esc(p));
			j++;
		}
		r(" n=%d end=%d", j, strtok(NULL, ",;") == NULL);
		strcpy(c, "");
		r(" empty=%d", strtok(c, ",") == NULL);
		return;
	case 6:
		memset(b, 'Q', 8);
		j = (int)strlcpy(b, "abcdef", 4);
		r("cp=%d b=%s tail=%d", j, esc(b), b[4] == 'Q');
		j = (int)strlcat(b, "XY", 6);
		r(" cat=%d b=%s", j, esc(b));
		j = (int)strlcat(b, "zzz", 6);
		r(" trunc=%d b=%s", j, esc(b));
		return;
	case 7:
		r("lt=%d eq=%d gt=%d", strcoll("abc", "abd") < 0,
		    strcoll("a", "a") == 0, strcoll("b", "a") > 0);
		memset(b, 0, sizeof b);
		j = (int)strxfrm(b, "hello", sizeof b);
		r(" xf=%d b=%s", j, esc(b));
		r(" need=%zu", strxfrm(NULL, "hello", 0));
		return;
	case 8: {
		unsigned char u[2] = { 0x80, 0 };
		unsigned char v[2] = { 0x7f, 0 };

		r("high=%d zero=%d low=%d", memcmp(u, v, 2) > 0,
		    memcmp(u, v, 0), memcmp(v, u, 2) < 0);
		return;
	}
	case 9:
		p = strchr("abc", 0);
		q = strrchr("abc", 0);
		r("chr=%d rchr=%d both=%d", (int)(p - "abc"),
		    (int)(q - "abc"), p == q);
		r(" miss=%d", strchr("abc", 'z') == NULL);
		return;
	case 10:
		d = strdup("");
		p = strndup("abcdef", 3);
		q = strndup("ab", 9);
		r("e=<%s> n3=<%s> n9=<%s>", esc(d), esc(p), esc(q));
		free(d);
		free(p);
		free(q);
		return;
	default:
		sv = NULL;
		strcpy(b, "a,b;c");
		p = strtok_r(b, ",", &sv);
		r("1=%s", esc(p));
		p = strtok_r(NULL, ";", &sv);
		r(" 2=%s", esc(p));
		p = strtok_r(NULL, ";", &sv);
		r(" 3=%s", esc(p));
		r(" end=%d", strtok_r(NULL, ";", &sv) == NULL);
		return;
	}
}

/* ---------------- wchar 9 ---------------- */

static void
x261_wchar9(int i)
{
	wchar_t w[32], *wp, *ws = NULL;
	wchar_t *wend, *wend2;
	char mb[32];
	mbstate_t st;
	struct tm tm;
	FILE *f;
	size_t n, len = 0;
	int rc, j;

	switch (i) {
	case 0:
		r("eq=%d lt=%d n2=%d", wcscasecmp(L"AbC", L"abc") == 0,
		    wcscasecmp(L"a", L"B") < 0,
		    wcsncasecmp(L"ABc", L"abd", 2) == 0);
		return;
	case 1:
		wp = wcsdup(L"abc");
		if (!wp) { r("dup failed"); return; }
		ws = wmemchr(wp, L'b', 3);
		r("dup=%s pos=%d", x249_wesc(wp, 8),
		    ws ? (int)(ws - wp) : -1);
		r(" nf=%d n0=%d", wmemchr(wp, L'z', 3) == NULL,
		    wmemchr(wp, L'a', 0) == NULL);
		wcscpy(w, L"abcdef");
		wmemmove(w + 2, w, 4);
		r(" mv=%s", x249_wesc(w, 8));
		free(wp);
		return;
	case 2: {
		long l;
		unsigned long u;

		l = wcstol(L"  -0x1fZ", &wend, 0);
		u = wcstoul(L"777", &wend2, 8);
		r("l=%ld end=%s u=%lu", l, x249_wesc(wend, 4), u);
		errno = 0;
		l = wcstol(L"999999999999999999999", &wend, 10);
		r(" ov=%d errno=%d", l == LONG_MAX, errno);
		return;
	}
	case 3: {
		double d;
		float fl;

		d = wcstod(L" 1.5e2x", &wend);
		fl = wcstof(L"-0.25", &wend2);
		r("d=%.2f end=%s f=%.2f", d, x249_wesc(wend, 4),
		    (double)fl);
		return;
	}
	case 4:
		memset(&st, 0, sizeof st);
		r("init=%d", mbsinit(&st) != 0);
		n = wcrtomb(mb, L'A', &st);
		r(" A=%d %s init=%d", (int)n, escb(mb, 1),
		    mbsinit(&st) != 0);
		errno = 0;
		n = wcrtomb(mb, (wchar_t)0xe9, &st);
		r(" e9=%d errno=%d", (int)n, errno);
		n = mbrlen("a", 1, &st);
		r(" len=%d", (int)n);
		n = mbrlen("\xc3\xa9", 1, &st);
		r(" partial=%d", (int)n);
		return;
	case 5:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		j = fwide(f, 0);
		rc = fwide(f, 1);
		n = (size_t)fwide(f, -1);
		r("q=%d set=%d keep=%d", j, rc > 0, (int)n > 0);
		fclose(f);
		return;
	case 6:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		rc = fputws(L"ab\ncd", f) >= 0;
		rewind(f);
		wmemset(w, 0, 8);
		wp = fgetws(w, 8, f);
		r("put=%d 1=%s", rc, wp ? x249_wesc(w, 8) : "-");
		wmemset(w, 0, 8);
		wp = fgetws(w, 8, f);
		r(" 2=%s eof=%d", wp ? x249_wesc(w, 8) : "-", feof(f) != 0);
		fclose(f);
		return;
	case 7:
		rc = swprintf(w, 6, L"%ls-%d", L"abcdef", 42);
		r("trunc=%d", rc);
		rc = swprintf(w, 32, L"%lc|%ls|%5d", L'Z', L"ab", 7);
		r(" ok=%d w=%s", rc, x249_wesc(w, 32));
		return;
	case 8: {
		wchar_t *wb = NULL;

		f = open_wmemstream(&wb, &len);
		if (!f) { r("open failed"); return; }
		errno = 0;
		rc = fputws(L"a\xe9b", f);
		j = errno;
		r("rc=%d errno=%d", rc, j);
		fflush(f);
		r(" mid n=%zu s=%s", len, x249_wesc(wb, 8));
		rc = fputws(L"cd", f);
		fclose(f);
		r(" rc2=%d fin n=%zu s=%s", rc, len, x249_wesc(wb, 8));
		free(wb);
		return;
	}
	case 9:
		x261_tm(&tm, 2024, 2, 29, 12, 34, 56);
		tm.tm_wday = 4;
		tm.tm_yday = 59;
		wmemset(w, 0, 32);
		n = wcsftime(w, 32, L"%Y-%m-%d %H:%M:%S %a", &tm);
		r("n=%zu s=%s", n, x249_wesc(w, 32));
		n = wcsftime(w, 2, L"%Y", &tm);
		r(" small=%zu", n);
		return;
	case 10:
		r("lt=%d eq=%d", wcscoll(L"abc", L"abd") < 0,
		    wcscoll(L"a", L"a") == 0);
		wmemset(w, 0, 32);
		n = wcsxfrm(w, L"hello", 32);
		r(" xf=%zu s=%s", n, x249_wesc(w, 32));
		return;
	default:
		r("cmp=%d eq=%d", wcscmp(L"a", L"b") < 0,
		    wcsncmp(L"abc", L"abd", 2) == 0);
		wp = wcschr(L"abc", 0);
		r(" nul=%d", wp ? (int)(wp - L"abc") : -1);
		wp = wcsrchr(L"abc", L'b');
		r(" rc=%d", wp ? (int)(wp - L"abc") : -1);
		return;
	}
}

/* ---------------- locale 15 ---------------- */

static void
x261_locale15(int i)
{
	char b[64], cb[32];
	const char *p;
	struct lconv *lc;
	struct tm tm;
	locale_t loc, dup, old;
	wchar_t *wend;
	char *end;
	size_t n;
	ssize_t sn;
	int j, m;

	switch (i) {
	case 0:
		unsetenv("LC_CTYPE");
		unsetenv("LC_ALL");
		unsetenv("LANG");
		p = setlocale(LC_ALL, NULL);
		r("all=%s", esc(p));
		r(" ctype=%s", esc(setlocale(LC_CTYPE, "")));
		return;
	case 1:
		p = setlocale(LC_ALL, "xx_YY.invalid");
		r("bad=%d unchanged=%s", p == NULL,
		    esc(setlocale(LC_ALL, NULL)));
		return;
	case 2:
		loc = newlocale(LC_CTYPE_MASK, "C", NULL);
		if (loc == (locale_t)0) { r("new failed"); return; }
		old = uselocale(loc);
		strlcpy(cb, nl_langinfo(CODESET), sizeof cb);
		uselocale(old);
		freelocale(loc);
		r("old=%d cs=%s", old != (locale_t)0, esc(cb));
		return;
	case 3:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (loc == (locale_t)0) { r("new failed"); return; }
		dup = duplocale(loc);
		old = uselocale(dup);
		r("dup=%d same=%d", dup != (locale_t)0,
		    uselocale((locale_t)0) == dup);
		uselocale(old);
		freelocale(dup);
		freelocale(loc);
		return;
	case 4:
		r("cs=%s d=%s t=%s dt=%s", esc(nl_langinfo(CODESET)),
		    esc(nl_langinfo(D_FMT)), esc(nl_langinfo(T_FMT)),
		    esc(nl_langinfo(D_T_FMT)));
		r(" am=%s pm=%s d1=%s m1=%s rad=%s", esc(nl_langinfo(AM_STR)),
		    esc(nl_langinfo(PM_STR)), esc(nl_langinfo(DAY_1)),
		    esc(nl_langinfo(MON_1)), esc(nl_langinfo(RADIXCHAR)));
		return;
	case 5:
		lc = localeconv();
		r("dp=%s ts=%s grp=%d", esc(lc->decimal_point),
		    esc(lc->thousands_sep),
		    lc->grouping ? (int)lc->grouping[0] : -1);
		r(" cs=%s ics=%s fd=%d ifd=%d", esc(lc->currency_symbol),
		    esc(lc->int_curr_symbol), lc->frac_digits,
		    lc->int_frac_digits);
		return;
	case 6:
		sn = strfmon(b, sizeof b, "%n", 1234.56);
		r("n=%zd %s", sn, esc(b));
		sn = strfmon(b, sizeof b, "%.2n", -1234.5);
		r(" neg=%zd %s", sn, esc(b));
		return;
	case 7: {
		double d;
		float fl;
		long double ld;
		char *end2;

		d = strtod("  -1.25e2xyz", &end);
		r("d=%.3f end=%s", d, esc(end));
		d = strtod("0x1.8p1", &end);
		r(" hex=%.3f end=%s", d, esc(end));
		fl = strtof("1.5", &end2);
		ld = strtold("2.25", &end2);
		r(" f=%.2f ld=%.2Lf", (double)fl, ld);
		return;
	}
	case 8: {
		long l;

		l = strtol("  +42x", &end, 10);
		r("l=%ld end=%s", l, esc(end));
		l = strtol("z", &end, 36);
		r(" b36=%ld", l);
		errno = 0;
		l = strtol("9223372036854775808", &end, 10);
		r(" ov=%d errno=%d", l == LONG_MAX, errno);
		l = strtol("101", &end, 2);
		r(" b2=%ld end=%d", l, (int)(end - "101"));
		return;
	}
	case 9:
		m = 0;
		for (j = 0x80; j <= 0xff; j++)
			if (isalpha(j) || isdigit(j) || isprint(j) ||
			    isspace(j))
				m++;
		r("high=%d lo=%d up=%d", m, tolower(0x80), toupper(0xe9));
		return;
	case 10: {
		wchar_t wc = 0;
		int rc;

		r("mb=%d ascii=%d e9=%d empty=%d", mblen(NULL, 0),
		    mblen("a", 1), mblen("\xc3\xa9", 2), mblen("", 1));
		rc = mbtowc(&wc, "a", 1);
		r(" mt=%d wc=%d", rc, (int)wc);
		r(" mt2=%d", mbtowc(&wc, "\xc3\xa9", 2));
		return;
	}
	case 11:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (loc == (locale_t)0) { r("new failed"); return; }
		x261_tm(&tm, 2024, 3, 9, 11, 22, 33);
		mktime(&tm);
		n = strftime_l(b, sizeof b, "%Y-%m-%d %H:%M %Z", &tm, loc);
		freelocale(loc);
		r("n=%zu %s", n, esc(b));
		return;
	default: {
		double d = wcstod(L"0x1.8p1", &wend);

		r("hex=%.3f end=%s", d, x249_wesc(wend, 4));
		return;
	}
	}
}

/* ---------------- glob 14 ---------------- */

static void
x261_glob14(int i)
{
	glob_t g, g2;
	int rc, rc2;
	size_t j;

	if (!mkcase()) { r("mkcase failed"); return; }
	switch (i) {
	case 0:
		x261_touch("a.c");
		x261_touch("b.c");
		x261_touch("c.h");
		rc = glob("*.c", 0, NULL, &g);
		r("rc=%d n=%zu", rc, g.gl_pathc);
		for (j = 0; rc == 0 && j < g.gl_pathc; j++)
			r(" [%s]", g.gl_pathv[j]);
		if (rc == 0)
			globfree(&g);
		return;
	case 1:
		x261_touch("aa");
		x261_touch("ab");
		x261_touch("b");
		rc = glob("a?", 0, NULL, &g);
		r("rc=%d n=%zu aa=%d ab=%d b=%d", rc, g.gl_pathc,
		    x261_has(&g, "aa"), x261_has(&g, "ab"),
		    x261_has(&g, "b"));
		if (rc == 0)
			globfree(&g);
		return;
	case 2:
		x261_touch("a1");
		x261_touch("b2");
		x261_touch("c3");
		rc = glob("*[[:digit:]]", 0, NULL, &g);
		r("rc=%d n=%zu", rc, g.gl_pathc);
		if (rc == 0)
			globfree(&g);
		rc = glob("[!a]*", 0, NULL, &g);
		r(" neg=%d n=%zu a=%d b=%d", rc, g.gl_pathc,
		    x261_has(&g, "a1"), x261_has(&g, "b2"));
		if (rc == 0)
			globfree(&g);
		return;
	case 3:
		x261_touch("p");
		x261_touch("q");
		x261_touch("s");
		rc = glob("*", 0, NULL, &g);
		rc2 = glob("*", GLOB_NOSORT, NULL, &g2);
		r("rc=%d,%d n=%zu,%zu p=%d q=%d s=%d", rc, rc2,
		    g.gl_pathc, g2.gl_pathc, x261_has(&g2, "p"),
		    x261_has(&g2, "q"), x261_has(&g2, "s"));
		if (rc == 0)
			globfree(&g);
		if (rc2 == 0)
			globfree(&g2);
		return;
	case 4:
		if (mkdir("d", 0755) != 0) { r("mkdir failed"); return; }
		x261_touch("f");
		rc = glob("*", GLOB_MARK, NULL, &g);
		r("rc=%d n=%zu d=%d f=%d", rc, g.gl_pathc,
		    x261_has(&g, "d/"), x261_has(&g, "f"));
		if (rc == 0)
			globfree(&g);
		return;
	case 5:
		rc = glob("zzz", GLOB_NOCHECK, NULL, &g);
		r("rc=%d n=%zu [%s]", rc, g.gl_pathc,
		    rc == 0 ? g.gl_pathv[0] : "-");
		if (rc == 0)
			globfree(&g);
		return;
	case 6:
		x261_touch("a1");
		x261_touch("a2");
		x261_touch("b1");
		rc = glob("a*", 0, NULL, &g);
		rc2 = glob("b*", GLOB_APPEND, NULL, &g);
		r("rc=%d,%d n=%zu a1=%d a2=%d b1=%d", rc, rc2,
		    g.gl_pathc, x261_has(&g, "a1"), x261_has(&g, "a2"),
		    x261_has(&g, "b1"));
		if (rc == 0)
			globfree(&g);
		return;
	case 7:
		x261_touch("x1");
		x261_touch("x2");
		memset(&g, 0, sizeof g);
		g.gl_offs = 2;
		rc = glob("x*", GLOB_DOOFFS, NULL, &g);
		r("rc=%d n=%zu p0=%d p1=%d p2=%s", rc, g.gl_pathc,
		    g.gl_pathv[0] == NULL, g.gl_pathv[1] == NULL,
		    g.gl_pathv[2] ? g.gl_pathv[2] : "-");
		if (rc == 0)
			globfree(&g);
		return;
	case 8:
		x261_touch("x");
		x261_touch("y.z");
		rc = glob("*", 0, NULL, &g);
		rc2 = glob("**", 0, NULL, &g2);
		r("rc=%d,%d n=%zu,%zu x=%d,%d y=%d,%d", rc, rc2,
		    g.gl_pathc, g2.gl_pathc, x261_has(&g, "x"),
		    x261_has(&g2, "x"), x261_has(&g, "y.z"),
		    x261_has(&g2, "y.z"));
		if (rc == 0)
			globfree(&g);
		if (rc2 == 0)
			globfree(&g2);
		return;
	case 9:
		if (mkdir("d", 0755) != 0) { r("mkdir failed"); return; }
		x261_touch("f");
		rc = glob("d/", 0, NULL, &g);
		r("dir=%d n=%zu [%s]", rc, g.gl_pathc,
		    rc == 0 ? g.gl_pathv[0] : "-");
		if (rc == 0)
			globfree(&g);
		rc = glob("f/", 0, NULL, &g);
		r(" file=%d nomatch=%d", rc, rc == GLOB_NOMATCH);
		if (rc == 0)
			globfree(&g);
		return;
	case 10:
		x261_touch("a");
		rc = glob("./*", 0, NULL, &g);
		r("rc=%d n=%zu [%s]", rc, g.gl_pathc,
		    rc == 0 ? g.gl_pathv[0] : "-");
		if (rc == 0)
			globfree(&g);
		return;
	case 11:
		x261_touch("a*b");
		rc = glob("a\\*b", 0, NULL, &g);
		r("esc=%d n=%zu", rc, g.gl_pathc);
		if (rc == 0)
			globfree(&g);
		rc = glob("a\\*b", GLOB_NOESCAPE, NULL, &g);
		r(" raw=%d nomatch=%d", rc, rc == GLOB_NOMATCH);
		if (rc == 0)
			globfree(&g);
		return;
	default:
		x261_touch("a.c");
		x261_touch("b.c");
		rc = glob("{a,b}.c", GLOB_BRACE, NULL, &g);
		r("rc=%d n=%zu a=%d b=%d", rc, g.gl_pathc,
		    x261_has(&g, "a.c"), x261_has(&g, "b.c"));
		if (rc == 0)
			globfree(&g);
		return;
	}
}

/* ---------------- time 8 ---------------- */

static void
x261_time8(int i)
{
	char b[256];
	struct tm tm, tm2, g, l;
	struct timespec m1, m2, ts;
	time_t t, tv[3];
	size_t n;
	int j;
	char *p;

	switch (i) {
	case 0:
		x261_tm(&tm, 2024, 2, 29, 12, 34, 56);
		t = mktime(&tm);
		n = strftime(b, sizeof b,
		    "%a|%A|%b|%B|%d|%e|%H|%I|%j|%m|%M|%p|%S|%y|%Y|%Z|%%",
		    &tm);
		r("t=%lld n=%zu %s", (long long)t, n, esc(b));
		return;
	case 1:
		x261_tm(&tm, 2021, 1, 3, 0, 0, 0);
		mktime(&tm);
		n = strftime(b, sizeof b, "%U|%W|%V|%G|%g|%u|%w", &tm);
		r("n=%zu %s", n, esc(b));
		return;
	case 2:
		x261_tm(&tm, 2024, 1, 1, 0, 0, 0);
		mktime(&tm);
		r("one=%zu zero=%zu four=%zu",
		    strftime(b, 1, "%Y", &tm),
		    strftime(b, 0, "%Y", &tm),
		    strftime(b, 4, "%Y", &tm));
		return;
	case 3:
		memset(&tm2, 0, sizeof tm2);
		p = strptime("2024-03-09 11:22:33 tail", "%Y-%m-%d %H:%M:%S",
		    &tm2);
		r("y=%d m=%d d=%d H=%d M=%d S=%d rest=%s",
		    tm2.tm_year + 1900, tm2.tm_mon + 1, tm2.tm_mday,
		    tm2.tm_hour, tm2.tm_min, tm2.tm_sec, esc(p));
		memset(&tm2, 0, sizeof tm2);
		p = strptime("060", "%j", &tm2);
		r(" yday=%d rest=%d", tm2.tm_yday, p && *p == 0);
		return;
	case 4:
		x261_tm(&tm, 2024, 1, 15, 0, 0, 0);
		tm.tm_mon = 13;
		tm.tm_mday = 0;
		tm.tm_hour = -1;
		t = mktime(&tm);
		r("t=%lld y=%d m=%d d=%d h=%d", (long long)t,
		    tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
		    tm.tm_hour);
		return;
	case 5:
		x261_tm(&tm, 2020, 6, 15, 12, 0, 0);
		tm2 = tm;
		r("eq=%d t=%lld", (long long)timegm(&tm) ==
		    (long long)mktime(&tm2), (long long)timegm(&tm));
		return;
	case 6:
		tv[0] = 0;
		tv[1] = 951782400;
		tv[2] = 2147483647;
		for (j = 0; j < 3; j++) {
			gmtime_r(&tv[j], &g);
			localtime_r(&tv[j], &l);
			r("%s%lld %d-%02d-%02d %02d:%02d:%02d wd=%d yd=%d same=%d",
			    j ? " " : "", (long long)tv[j],
			    g.tm_year + 1900, g.tm_mon + 1, g.tm_mday,
			    g.tm_hour, g.tm_min, g.tm_sec, g.tm_wday,
			    g.tm_yday,
			    l.tm_year == g.tm_year && l.tm_mon == g.tm_mon &&
			    l.tm_mday == g.tm_mday && l.tm_hour == g.tm_hour);
		}
		return;
	case 7: {
		time_t now = time(NULL);
		int base = timespec_get(&ts, TIME_UTC);

		r("base=%d sane=%d unk=%d", base == TIME_UTC,
		    ts.tv_sec >= now - 5 && ts.tv_sec <= now + 5,
		    timespec_get(&ts, 9999));
		return;
	}
	case 8:
		r("neg=%.1f", difftime(100, 250));
		clock_gettime(CLOCK_MONOTONIC, &m1);
		clock_gettime(CLOCK_MONOTONIC, &m2);
		r(" mono=%d", m2.tv_sec > m1.tv_sec ||
		    (m2.tv_sec == m1.tv_sec && m2.tv_nsec >= m1.tv_nsec));
		return;
	case 9:
		x261_tm(&tm, 1900, 1, 1, 0, 0, 0);
		mktime(&tm);
		asctime_r(&tm, b);
		r("old=%s", esc(b));
		x261_tm(&tm, 2100, 12, 31, 23, 59, 59);
		mktime(&tm);
		asctime_r(&tm, b);
		r(" new=%s", esc(b));
		return;
	case 10:
		if (access("/var/db/timezone/zoneinfo/America/New_York",
		    R_OK) != 0) {
			r("SKIP no tzdata");
			return;
		}
		x261_tm(&tm, 1969, 12, 31, 23, 59, 59);
		errno = 0;
		r("neg=%lld errno=%d", (long long)timegm(&tm), errno);
		x261_tm(&tm, 1970, 1, 1, 0, 0, 0);
		r(" zero=%lld", (long long)mktime(&tm));
		return;
	case 11:
		t = 1700000000;
		localtime_r(&t, &l);
		gmtime_r(&t, &g);
		r("same=%d h=%d %d", l.tm_year == g.tm_year &&
		    l.tm_mon == g.tm_mon && l.tm_mday == g.tm_mday &&
		    l.tm_hour == g.tm_hour, l.tm_hour, g.tm_hour);
		return;
	default:
		memset(&tm2, 0, sizeof tm2);
		p = strptime("03:04:05 PM +0000", "%I:%M:%S %p %z", &tm2);
		r("h=%d m=%d s=%d off=%ld rest=%d", tm2.tm_hour,
		    tm2.tm_min, tm2.tm_sec, (long)tm2.tm_gmtoff,
		    p && *p == 0);
		return;
	}
}

/* ---------------- scanf 9 ---------------- */

static void
x261_scanf9(int i)
{
	signed char sc = 0;
	short sh = 0;
	int a = 0, c = 0, used = -1, rc;
	long l = 0;
	long long ll = 0;
	intmax_t im = 0;
	size_t sz = 0;
	ptrdiff_t pd = 0;
	double d1 = 0, d2 = 0;
	float fl = 0;
	long double ld = 0;
	unsigned u1 = 0, u2 = 0, hx1 = 0, hx2 = 0;
	char s1[16] = "", s2[16] = "", s3[16] = "", c3[8];
	char *p1 = NULL, *p2 = NULL;
	void *pv = (void *)0x1234, *q = NULL;
	char pb[32];

	switch (i) {
	case 0:
		rc = sscanf("12 34 56 78 90 11 22 33",
		    "%hhd %hd %d %ld %lld %jd %zd %td", &sc, &sh, &a, &l,
		    &ll, &im, &sz, &pd);
		r("rc=%d c=%d sh=%d a=%d l=%ld ll=%lld im=%lld sz=%zu pd=%td",
		    rc, sc, sh, a, l, ll, (long long)im, sz, pd);
		return;
	case 1:
		rc = sscanf("1.5 2.25e1 -3.5 4.75", "%lf %le %f %Lf", &d1,
		    &d2, &fl, &ld);
		r("rc=%d d1=%.2f d2=%.2f f=%.2f ld=%.2Lf", rc, d1, d2,
		    (double)fl, ld);
		return;
	case 2:
		rc = sscanf("abc,]def", "%[^,],%[]]%[a-z]", s1, s2, s3);
		r("rc=%d a=%s b=%s c=%s", rc, esc(s1), esc(s2), esc(s3));
		return;
	case 3: {
		int v1 = 0, v2 = 0;

		a = -1;
		c = -1;
		rc = sscanf("10 20 30", "%*d %d%n %d%n", &v1, &a, &v2, &c);
		r("rc=%d v=%d,%d n1=%d n2=%d", rc, v1, v2, a, c);
		return;
	}
	case 4:
		rc = sscanf("", "%d", &a);
		r("empty=%d ws=%d junk=%d", rc, sscanf("   ", " %d", &a),
		    sscanf("abc", "%d", &a));
		return;
	case 5:
		memset(c3, 'Q', sizeof c3);
		rc = sscanf("abcdef", "%3c", c3);
		r("rc=%d c=%s nul=%d", rc, escb(c3, 3), c3[3] == 'Q');
		rc = sscanf("xy", "%c", c3);
		r(" one=%d c=%c", rc, c3[0]);
		return;
	case 6:
		rc = sscanf("aXb", "ab%d", &a);
		r("lit=%d num=%d eof=%d", rc, sscanf("abc", "ab%d", &a),
		    sscanf("ab", "ab%d", &a));
		return;
	case 7:
		rc = sscanf("010 0x10 10", "%i %i %i", &a, &c, &used);
		r("rc=%d i=%d,%d,%d", rc, a, c, used);
		rc = sscanf("4294967295 -1", "%u %u", &u1, &u2);
		r(" u=%d %u,%u", rc, u1, u2);
		rc = sscanf("-1 ff", "%x %x", &hx1, &hx2);
		r(" x=%d %u,%u", rc, hx1, hx2);
		return;
	case 8:
		snprintf(pb, sizeof pb, "%p", pv);
		rc = sscanf(pb, "%p", &q);
		r("s=%s rc=%d eq=%d", esc(pb), rc, q == pv);
		return;
	case 9:
		rc = sscanf("\t 7\n\n8", "  %d  %d", &a, &c);
		r("rc=%d a=%d b=%d", rc, a, c);
		return;
	case 10:
		rc = sscanf("123abc", "%d%n", &a, &used);
		r("rc=%d x=%d n=%d", rc, a, used);
		return;
	case 11:
		rc = sscanf("hello,world", "%m[^,],%ms", &p1, &p2);
		r("rc=%d p1=%s p2=%s", rc, esc(p1), esc(p2));
		free(p1);
		free(p2);
		return;
	default:
		a = 0;
		c = 0;
		rc = sscanf("12345", "%3d%d", &a, &c);
		r("rc=%d a=%d b=%d", rc, a, c);
		return;
	}
}

/* ---------------- ndbm 4 ---------------- */

static void
x261_ndbm4(int i)
{
	DBM *d;
	datum k, got;
	char big[512], bigv[3000], kbuf[16];
	int rc, j, sum;

	if (!mkcase()) { r("mkcase failed"); return; }
	switch (i) {
	case 0:
		d = dbm_open("t0", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		rc = dbm_store(d, x239_k("k"), x239_k("v"),
		    DBM_REPLACE);
		got = dbm_fetch(d, x239_k("k"));
		r("rc=%d got=%s", rc, x239_datum(got));
		dbm_close(d);
		return;
	case 1:
		d = dbm_open("t1", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("k"), x239_k("v1"), DBM_INSERT);
		dbm_close(d);
		d = dbm_open("t1", O_RDWR, 0644);
		if (!d) { r("reopen=NULL errno=%d", errno); return; }
		got = dbm_fetch(d, x239_k("k"));
		r("got=%s", x239_datum(got));
		dbm_close(d);
		return;
	case 2:
		d = dbm_open("t2", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		r("err=%d clear=%d err2=%d", dbm_error(d),
		    dbm_clearerr(d), dbm_error(d));
		dbm_close(d);
		return;
	case 3: {
		struct stat sb;

		d = dbm_open("t3", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		rc = fstat(dbm_dirfno(d), &sb);
		r("fd=%d rc=%d reg=%d", dbm_dirfno(d) >= 0, rc,
		    S_ISREG(sb.st_mode));
		dbm_close(d);
		return;
	}
	case 4:
		d = dbm_open("t4", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		memset(big, 'K', sizeof big);
		memset(bigv, 'V', sizeof bigv);
		big[sizeof big - 1] = 0;
		bigv[sizeof bigv - 1] = 0;
		rc = dbm_store(d, x239_kd(big, sizeof big - 1),
		    x239_kd(bigv, sizeof bigv - 1), DBM_INSERT);
		got = dbm_fetch(d, x239_kd(big, sizeof big - 1));
		sum = 0;
		if (got.dptr)
			for (j = 0; j < got.dsize; j++)
				sum += (unsigned char)got.dptr[j];
		r("rc=%d size=%d sum=%d", rc, got.dsize, sum);
		dbm_close(d);
		return;
	case 5:
		d = dbm_open("t5", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		for (j = 0; j < 20; j++) {
			snprintf(kbuf, sizeof kbuf, "key%02d", j);
			dbm_store(d, x239_k(kbuf), x239_k("v"), DBM_INSERT);
		}
		sum = 0;
		j = 0;
		for (k = dbm_firstkey(d); k.dptr != NULL;
		    k = dbm_nextkey(d)) {
			sum += k.dsize;
			j++;
		}
		r("n=%d sum=%d", j, sum);
		dbm_close(d);
		return;
	case 6:
		d = dbm_open("t6", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("a"), x239_k("1"), DBM_INSERT);
		dbm_store(d, x239_k("b"), x239_k("2"), DBM_INSERT);
		dbm_delete(d, x239_k("a"));
		dbm_delete(d, x239_k("b"));
		k = dbm_firstkey(d);
		r("first=%d", k.dptr == NULL);
		dbm_close(d);
		return;
	case 7:
		d = dbm_open("t7", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("k"), x239_k("long-value-here"),
		    DBM_INSERT);
		dbm_store(d, x239_k("k"), x239_k("x"), DBM_REPLACE);
		got = dbm_fetch(d, x239_k("k"));
		r("short=%s", x239_datum(got));
		dbm_store(d, x239_k("k"), x239_k("a-much-longer-value"),
		    DBM_REPLACE);
		got = dbm_fetch(d, x239_k("k"));
		r(" long=%s", x239_datum(got));
		dbm_close(d);
		return;
	case 8:
		d = dbm_open("t8", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		rc = dbm_store(d, x239_k("z"), x239_kd("", 0),
		    DBM_INSERT);
		got = dbm_fetch(d, x239_k("z"));
		r("rc=%d null=%d size=%d", rc, got.dptr == NULL,
		    got.dsize);
		dbm_close(d);
		return;
	default:
		d = dbm_open("t9", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		got = dbm_fetch(d, x239_k("nope"));
		r("missing=%d", got.dptr == NULL);
		dbm_close(d);
		return;
	}
}

/* ---------------- regex 15 ---------------- */

static void
x261_regex15(int i)
{
	regex_t re;
	regmatch_t m[5];
	char b[64];
	char text[] = "a1b2c3";
	size_t n;
	int rc, rc2, x, y, j, pos, cnt;

	switch (i) {
	case 0:
		m[0].rm_so = 123;
		m[0].rm_eo = 456;
		rc = regcomp(&re, "b+", REG_EXTENDED | REG_NOSUB);
		x = regexec(&re, "abbc", 2, m, 0);
		r("comp=%d exec=%d untouched=%d", rc, x,
		    m[0].rm_so == 123);
		regfree(&re);
		return;
	case 1:
		rc = regcomp(&re, "^ab$", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		x = regexec(&re, "ab", 0, NULL, 0);
		y = regexec(&re, "ab", 0, NULL, REG_NOTBOL);
		rc2 = regexec(&re, "ab", 0, NULL, REG_NOTEOL);
		r("plain=%d notbol=%d noteol=%d", x, y, rc2);
		regfree(&re);
		return;
	case 2:
		rc = regcomp(&re, "\\(ab\\)\\1", 0);
		if (rc) { r("comp=%d", rc); return; }
		x = regexec(&re, "xababy", 3, m, 0);
		r("m=%d 0=%d-%d 1=%d-%d", x, (int)m[0].rm_so,
		    (int)m[0].rm_eo, (int)m[1].rm_so, (int)m[1].rm_eo);
		regfree(&re);
		return;
	case 3:
		rc = regcomp(&re, "^[[:alpha:]]+[[:digit:]]+[[:space:]]*$",
		    REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		x = regexec(&re, "abc12 \t", 0, NULL, 0);
		y = regexec(&re, "abc 12", 0, NULL, 0);
		r("hit=%d miss=%d", x, y);
		regfree(&re);
		return;
	case 4:
		rc = regcomp(&re, "[[.a.]]", REG_EXTENDED);
		r("coll comp=%d", rc);
		if (rc == 0) {
			x = regexec(&re, "a", 0, NULL, 0);
			r(" exec=%d", x);
			regfree(&re);
		}
		rc = regcomp(&re, "[[=a=]]", REG_EXTENDED);
		r(" eqv comp=%d", rc);
		if (rc == 0) {
			x = regexec(&re, "a", 0, NULL, 0);
			r(" exec=%d", x);
			regfree(&re);
		}
		return;
	case 5:
		rc = regcomp(&re, "", REG_EXTENDED);
		m[0].rm_so = -1;
		m[0].rm_eo = -1;
		x = regexec(&re, "abc", 1, m, 0);
		r("comp=%d m=%d %d-%d", rc, x, (int)m[0].rm_so,
		    (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 6:
		rc = regcomp(&re, "ab|a", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		regexec(&re, "ab", 1, m, 0);
		r("1=%d-%d", (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		rc = regcomp(&re, "a|ab", REG_EXTENDED);
		if (rc) { r(" comp2=%d", rc); return; }
		regexec(&re, "ab", 1, m, 0);
		r(" 2=%d-%d", (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 7: {
		static char nulbuf[4] = { 'a', 0, 'b', 0 };

		rc = regcomp(&re, "b", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		m[0].rm_so = 0;
		m[0].rm_eo = 3;
		x = regexec(&re, nulbuf, 1, m, REG_STARTEND);
		r("m=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	}
	case 8:
		rc = regcomp(&re, "(a(b)(c))", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		x = regexec(&re, "zabc", 5, m, 0);
		r("m=%d", x);
		for (j = 0; j < 4; j++)
			r(" %d=%d-%d", j, (int)m[j].rm_so,
			    (int)m[j].rm_eo);
		regfree(&re);
		return;
	case 9:
		rc = regcomp(&re, "[a-z]+", REG_EXTENDED | REG_ICASE);
		if (rc) { r("comp=%d", rc); return; }
		regexec(&re, "ABC", 1, m, 0);
		r("m=%d-%d", (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 10:
		rc = regcomp(&re, "(", REG_EXTENDED);
		n = regerror(rc, &re, b, sizeof b);
		r("bad=%d n=%zu msg=%s", rc, n, esc(b));
		r(" need=%zu", regerror(rc, &re, NULL, 0));
		return;
	case 11:
		rc = regcomp(&re, "[0-9]", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		pos = 0;
		cnt = 0;
		while (pos < 6) {
			m[0].rm_so = pos;
			m[0].rm_eo = 6;
			if (regexec(&re, text, 1, m, REG_STARTEND) != 0)
				break;
			r("%s%d-%d", cnt ? " " : "", (int)m[0].rm_so,
			    (int)m[0].rm_eo);
			cnt++;
			pos = (int)m[0].rm_eo;
		}
		regfree(&re);
		return;
	default:
		rc = regcomp(&re, "^b", 0);
		if (rc) { r("comp=%d", rc); return; }
		x = regexec(&re, "a\nb", 0, NULL, 0);
		regfree(&re);
		rc = regcomp(&re, "^b", REG_NEWLINE);
		y = regexec(&re, "a\nb", 0, NULL, 0);
		regfree(&re);
		rc = regcomp(&re, "a.b", 0);
		rc2 = regexec(&re, "a\nb", 0, NULL, 0);
		regfree(&re);
		r("plain=%d newline=%d dot=%d", x, y, rc2);
		return;
	}
}

/* ---------------- symbol presence 1 ---------------- */

static void
x261_sym1(int i)
{
	static const char *const g0[] = { "bcmp", "bzero",
	    "memset_pattern4", "memset_pattern8", "memset_pattern16" };
	static const char *const g1[] = { "memmove", "memrchr", "strnlen",
	    "strlcpy", "stpcpy", "strcasestr" };
	static const char *const g2[] = { "wcscasecmp", "wcsncasecmp",
	    "wmemchr", "wmemmove", "open_wmemstream" };
	static const char *const g3[] = { "dbm_error", "dbm_clearerr",
	    "dbm_dirfno", "dbm_pagfno" };
	static const char *const g4[] = { "strfmon", "timespec_get",
	    "timegm", "asctime_r" };
	static const char *const g5[] = { "fwide", "fputws", "fgetws",
	    "swprintf", "mbrlen" };
	static const char *const g6[] = { "nl_langinfo", "duplocale",
	    "uselocale", "querylocale", "localeconv_l" };
	static const char *const g7[] = { "regerror", "regfree", "regcomp",
	    "regexec" };
	static const char *const g8[] = { "arc4random", "getentropy",
	    "issetugid", "_NSGetExecutablePath" };
	const char *const *v;
	int n, j, mask = 0, present = 0;

	switch (i) {
	case 0: v = g0; n = 5; break;
	case 1: v = g1; n = 6; break;
	case 2: v = g2; n = 5; break;
	case 3: v = g3; n = 4; break;
	case 4: v = g4; n = 4; break;
	case 5: v = g5; n = 5; break;
	case 6: v = g6; n = 5; break;
	case 7: v = g7; n = 4; break;
	default: v = g8; n = 4; break;
	}
	for (j = 0; j < n; j++) {
		if (dlsym(RTLD_DEFAULT, v[j]) != NULL) {
			mask |= 1 << j;
			present++;
		}
	}
	r("present=%d mask=%x", present, mask);
}

/* ---------------- registration ---------------- */

static void
c261_register(void)
{
	int i;

	c256_register();
	for (i = 0; i < 12; i++)
		addf("stdio15", i, x261_stdio15);
	for (i = 0; i < 12; i++)
		addf("string8", i, x261_string8);
	for (i = 0; i < 12; i++)
		addf("wchar9", i, x261_wchar9);
	for (i = 0; i < 13; i++)
		addf("locale15", i, x261_locale15);
	for (i = 0; i < 13; i++)
		addf("glob14", i, x261_glob14);
	for (i = 0; i < 13; i++)
		addf("time8", i, x261_time8);
	for (i = 0; i < 13; i++)
		addf("scanf9", i, x261_scanf9);
	for (i = 0; i < 10; i++)
		addf("ndbm4", i, x261_ndbm4);
	for (i = 0; i < 13; i++)
		addf("regex15", i, x261_regex15);
	for (i = 0; i < 9; i++)
		addf("sym1", i, x261_sym1);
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
		fprintf(stderr, "C261: cannot create work dir\n");
		return 2;
	}
	c261_register();

	if (!check) {
		const char *only = getenv("C261_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c261.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C261: cannot open golden %s\n", argv[2]);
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

				snprintf(key, sizeof key, "c261.%s",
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
					printf("C261-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C261-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C261-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C261-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
