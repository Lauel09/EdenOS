/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C256: libsystem_c breadth 19.  Extends C249 with fresh corners in
 * stdio, string, wchar, locale, glob, time, scanf, ndbm and regex, and
 * pins the low-level memory routines the arm64 sysroot was said to lack
 * (bcmp, bzero, memset_pattern4/8/16).  The C249 corpus is included
 * unchanged (C256-build.sh generates a copy with its main renamed) and
 * its families are registered first.  Usage as C230: no args prints
 * c256.<case>=<value> lines for the libc it is linked against;
 * "--check <golden>" compares them.
 */
#include <strings.h>
#include "C249-survey-inc.c"

/* ---------------- shared helpers ---------------- */

static int
x256_vsnprintf(char *b, size_t n, const char *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vsnprintf(b, n, fmt, ap);
	va_end(ap);
	return rc;
}

/* ---------------- memops 1 ---------------- */

static void
x256_memops1(int i)
{
	unsigned char a[64], b[64];
	int j, bad;

	switch (i) {
	case 0:
		memcpy(a, "abc", 4);
		memcpy(b, "abd", 4);
		r("eq=%d lt=%d gt=%d n0=%d", bcmp("abc", "abc", 3),
		    bcmp(a, b, 3) < 0, bcmp(b, a, 3) > 0, bcmp(a, b, 0));
		return;
	case 1:
		memset(a, 0x5a, sizeof a);
		bzero(a + 3, 10);
		bad = 0;
		for (j = 0; j < 64; j++) {
			unsigned char want = (j >= 3 && j < 13) ? 0 : 0x5a;

			if (a[j] != want)
				bad++;
		}
		r("bad=%d pre=%02x post=%02x", bad, a[2], a[13]);
		return;
	case 2:
		memset(a, 0xee, sizeof a);
		memset_pattern4(a + 4, "\x11\x22\x33\x44", 16);
		r("4=%s", escb(a + 2, 20));
		return;
	case 3:
		memset(a, 0xee, sizeof a);
		memset_pattern8(a + 8, "\x01\x02\x03\x04\x05\x06\x07\x08",
		    24);
		r("8=%s", escb(a + 6, 28));
		return;
	case 4:
		memset(a, 0xee, sizeof a);
		memset_pattern16(a + 16, "0123456789abcdef", 32);
		r("16=%s", escb(a + 14, 36));
		return;
	default:
		memset(a, 0x77, sizeof a);
		memset_pattern16(a, "0123456789abcdef", 16);
		memset_pattern4(a + 16, "\xaa\xbb\xcc\xdd", 8);
		memset_pattern8(a + 24, "\x10\x20\x30\x40\x50\x60\x70\x80",
		    8);
		r("mix=%s", escb(a, 32));
		return;
	}
}

/* ---------------- stdio 14 ---------------- */

static void
x256_stdio14(int i)
{
	FILE *f;
	char b[64];
	char *buf = NULL;
	size_t len = 0, n;
	int fd, rc, x, y;

	switch (i) {
	case 0:
		memset(b, 'Q', sizeof b);
		rc = snprintf(b, 5, "abcdefgh");
		r("rc=%d b=%s nul=%d", rc, esc(b), b[4] == 0);
		return;
	case 1:
		memset(b, 'Q', sizeof b);
		rc = snprintf(b, 1, "xy");
		x = snprintf(NULL, 0, "%d", 12345);
		y = snprintf(b, 0, "zz");
		r("one=%d b0=%d zero=%d,%d", rc, b[0], x, y);
		return;
	case 2:
		memset(b, 'Q', sizeof b);
		rc = x256_vsnprintf(b, 6, "%s-%d", "abcdef", 42);
		r("rc=%d b=%s nul=%d", rc, esc(b), b[5] == 0);
		return;
	case 3:
		f = fmemopen((void *)"abc\n", 4, "r");
		if (!f) { r("open failed"); return; }
		memset(b, 'Q', sizeof b);
		buf = fgets(b, 1, f);
		r("s1=%d b0=%d b1=%d eof=%d", buf != NULL, b[0], b[1],
		    feof(f) != 0);
		buf = fgets(b, 2, f);
		r(" s2=%d b=%s eof=%d", buf != NULL, esc(b), feof(f) != 0);
		fclose(f);
		return;
	case 4:
		f = fmemopen((void *)"ab", 2, "r");
		if (!f) { r("open failed"); return; }
		x = fgetc(f);
		y = ungetc('Z', f);
		rc = fgetc(f);
		n = (size_t)ungetc(EOF, f);
		r("x=%c u=%c y=%c eofpush=%ld z=%c", x, y, rc, (long)n,
		    fgetc(f));
		fclose(f);
		return;
	case 5:
		f = fopen("wo", "w");
		if (!f) { r("open failed"); return; }
		errno = 0;
		x = fgetc(f);
		r("rd=%d errno=%d", x, errno);
		fclose(f);
		f = fopen("ro", "w");
		if (!f) { r("open failed"); return; }
		fclose(f);
		f = fopen("ro", "r");
		if (!f) { r("open failed"); return; }
		errno = 0;
		x = fputc('a', f);
		r(" wr=%d errno=%d", x, errno);
		fclose(f);
		return;
	case 6:
		fd = open("fd", O_RDWR | O_CREAT | O_TRUNC, 0644);
		if (fd < 0) { r("open failed"); return; }
		if (write(fd, "hi", 2) != 2) { r("write failed"); return; }
		lseek(fd, 0, SEEK_SET);
		f = fdopen(fd, "r");
		if (!f) { r("fdopen failed"); return; }
		x = fgetc(f);
		rc = fclose(f);
		errno = 0;
		y = fcntl(fd, F_GETFD);
		r("c=%c close=%d fd=%d errno=%d", x, rc, y, errno);
		return;
	case 7:
		f = tmpfile();
		if (!f) { r("tmpfile failed"); return; }
		fputs("hello\nworld", f);
		rewind(f);
		memset(b, 0, sizeof b);
		buf = fgets(b, sizeof b, f);
		r("1=%d %s", buf != NULL, esc(b));
		memset(b, 0, sizeof b);
		buf = fgets(b, sizeof b, f);
		r(" 2=%d %s eof=%d", buf != NULL, esc(b), feof(f) != 0);
		r(" fd=%d", fileno(f) >= 0);
		fclose(f);
		return;
	case 8:
		f = open_memstream(&buf, &len);
		if (!f) { r("open failed"); return; }
		fwrite("a\0b", 1, 3, f);
		fflush(f);
		r("mid len=%zu buf=%s", len, escb(buf, len));
		fputs("cd", f);
		fclose(f);
		r(" fin len=%zu buf=%s", len, escb(buf, len));
		free(buf);
		return;
	case 9:
		memcpy(b, "AAAAAAAA", 8);
		f = fmemopen(b, 4, "w");
		if (!f) { r("open failed"); return; }
		n = fwrite("abcdef", 1, 6, f);
		r("n=%zu tell=%ld ferr=%d", n, ftell(f), ferror(f) != 0);
		rc = fflush(f);
		r(" flush=%d", rc);
		fclose(f);
		r(" buf=%s", escb(b, 8));
		return;
	case 10:
		f = fopen("lk", "w+");
		if (!f) { r("open failed"); return; }
		r("t1=%d", ftrylockfile(f));
		flockfile(f);
		r(" t2=%d", ftrylockfile(f));
		funlockfile(f);
		funlockfile(f);
		fputc('x', f);
		r(" t3=%d", ftrylockfile(f));
		funlockfile(f);
		fclose(f);
		return;
	case 11:
		f = fmemopen((void *)"q", 1, "r");
		if (!f) { r("open failed"); return; }
		errno = 0;
		x = fileno(f);
		r("fm=%d errno=%d", x, errno);
		fclose(f);
		f = open_memstream(&buf, &len);
		if (!f) { r("open failed"); return; }
		errno = 0;
		x = fileno(f);
		r(" ms=%d errno=%d", x, errno);
		fclose(f);
		free(buf);
		return;
	default:
		f = fmemopen((void *)"a", 1, "r");
		if (!f) { r("open failed"); return; }
		x = fgetc(f);
		y = fgetc(f);
		clearerr(f);
		rc = fgetc(f);
		r("x=%c eof=%d clr=%d eof2=%d err=%d", x, y, rc,
		    feof(f) != 0, ferror(f) != 0);
		fclose(f);
		return;
	}
}

/* ---------------- string 7 ---------------- */

static void
x256_string7(int i)
{
	char b[32], c[32];
	char *p, *sv;
	int v[8], j;

	switch (i) {
	case 0:
		memset(b, 'Q', sizeof b);
		p = stpncpy(b, "abc", 6);
		r("ret=%d s=%s tail=%d", (int)(p - b), escb(b, 8),
		    b[7] == 'Q');
		return;
	case 1:
		memset(b, 0, sizeof b);
		strcpy(b, "ab");
		p = strncat(b, "cdef", 2);
		r("ret=%s s=%s", esc(p), esc(b));
		strncat(b, "gh", 0);
		r(" n0=%s", esc(b));
		return;
	case 2:
		strcpy(b, "a,,b;c");
		sv = NULL;
		v[0] = 0;
		for (j = 0; j < 8; j++) {
			p = strtok_r(j ? NULL : b, ",;", &sv);
			if (!p)
				break;
			strncpy(c, p, sizeof c - 1);
			c[sizeof c - 1] = 0;
			r("%s[%s]", j ? " " : "", esc(c));
		}
		r(" n=%d", j);
		return;
	case 3: {
		char *cur = b;

		strcpy(b, "a,,b");
		j = 0;
		while ((p = strsep(&cur, ",")) != NULL && j < 6) {
			r("%s<%s>", j ? " " : "", esc(p));
			j++;
		}
		r(" n=%d rest=%d", j, cur == NULL);
		return;
	}
	case 4:
		r("sp=%zu csp=%zu p=%s", strspn("abc123", "abc"),
		    strcspn("abc123", "0123456789"),
		    esc(strpbrk("abc123", "12")));
		r(" e=%zu,%zu,%d", strspn("abc", ""), strcspn("abc", ""),
		    strpbrk("abc", "xyz") == NULL);
		return;
	case 5:
		memset(b, 'Q', sizeof b);
		p = memccpy(b, "abcdef", 'd', 6);
		r("hit=%d b=%s", p ? (int)(p - b) : -1, escb(b, 6));
		memset(b, 'Q', sizeof b);
		p = memccpy(b, "abcdef", 'z', 6);
		r(" miss=%d b=%s", p != NULL, escb(b, 6));
		return;
	case 6:
		memset(b, 0, sizeof b);
		r("xf=%zu", strxfrm(NULL, "hello", 0));
		memset(b, 'Q', 8);
		r(" cp0=%zu b0=%d", strlcpy(b, "abc", 0), b[0]);
		r(" cat0=%zu b0=%d", strlcat(b, "xy", 0), b[0]);
		return;
	case 7:
		r("eq=%d ne=%d z=%d", timingsafe_bcmp("abc", "abc", 3),
		    timingsafe_bcmp("abc", "abd", 3) != 0,
		    timingsafe_bcmp(NULL, NULL, 0));
		return;
	case 8:
		p = memmem("abcabc", 6, "cab", 3);
		r("f=%d", p ? (int)(p - "abcabc") : -1);
		r(" nf=%d", memmem("abc", 3, "zz", 2) == NULL);
		p = memmem("abc", 3, "", 0);
		r(" empty=%d", p ? (int)(p - "abc") : -1);
		return;
	case 9:
		p = strnstr("abcabc", "cab", 6);
		r("f=%d", p ? (int)(p - "abcabc") : -1);
		r(" cut=%d", strnstr("abcabc", "cab", 4) == NULL);
		p = strnstr("abc", "", 3);
		r(" empty=%d", p ? (int)(p - "abc") : -1);
		return;
	default:
		r("s0=%s", esc(strsignal(0)));
		r(" s1=%s", esc(strsignal(1)));
		r(" kill=%s", esc(strsignal(SIGKILL)));
		r(" unk=%s", esc(strsignal(NSIG + 5)));
		return;
	}
}

/* ---------------- wchar 8 ---------------- */

static void
x256_wchar8(int i)
{
	wchar_t w[32], w2[32], *wp, *wsv;
	char mb[32];
	mbstate_t st;
	FILE *f;
	int rc, j;
	size_t n;

	switch (i) {
	case 0:
		wmemset(w, L'Q', 16);
		wp = wcpcpy(w, L"hello");
		r("ret=%d s=%s", (int)(wp - w), x249_wesc(w, 16));
		wmemset(w, L'Q', 16);
		wp = wcpncpy(w, L"ab", 4);
		r(" pad=%d s=%s", (int)(wp - w), x249_wesc(w, 8));
		return;
	case 1: {
		wchar_t *d = wcsdup(L"abc");

		wsv = NULL;
		j = 0;
		for (;;) {
			wp = wcstok(j ? NULL : d, L",", &wsv);
			if (!wp)
				break;
			r("%s[%s]", j ? " " : "", x249_wesc(wp, 8));
			j++;
		}
		r(" n=%d", j);
		free(d);
		return;
	}
	case 2:
		wcscpy(w, L"abcabc");
		wp = wcsstr(w, L"cab");
		r("s=%d", wp ? (int)(wp - w) : -1);
		wp = wcsrchr(w, L'b');
		r(" rc=%d", wp ? (int)(wp - w) : -1);
		wp = wcspbrk(w, L"xyc");
		r(" pb=%d", wp ? (int)(wp - w) : -1);
		r(" nf=%d,%d", wcsstr(w, L"zz") == NULL, wcspbrk(w, L"") == NULL);
		return;
	case 3:
		r("sp=%zu csp=%zu", wcsspn(L"abc123", L"abc"),
		    wcscspn(L"abc123", L"0123456789"));
		r(" e=%zu,%zu", wcsspn(L"abc", L""), wcscspn(L"abc", L""));
		return;
	case 4:
		wmemset(w, L'Q', 16);
		wcsncpy(w, L"ab", 5);
		r("cp=%s", x249_wesc(w, 8));
		wcscpy(w, L"ab");
		wcsncat(w, L"cdef", 2);
		r(" cat=%s", x249_wesc(w, 8));
		return;
	case 5:
		r("w=%d,%d,%d,%d", wcwidth(L'A'), wcwidth(L'\t'),
		    wcwidth(L'\x7f'), wcwidth((wchar_t)0xe9));
		wcscpy(w, L"ab\tc");
		r(" sw=%d", wcswidth(w, 4));
		r(" neg=%d", wcswidth(w, 1));
		return;
	case 6:
		memset(mb, 0, sizeof mb);
		n = wcstombs(mb, L"abc", sizeof mb);
		r("w2m=%zu %s", n, esc(mb));
		n = mbstowcs(w, "xyz", 8);
		r(" m2w=%zu %s", n, x249_wesc(w, 8));
		return;
	case 7: {
		const char *s = "ab";
		wchar_t *ws = w;

		n = mbsrtowcs(w, &s, 8, NULL);
		r("n=%zu left=%d w=%s", n, s ? (int)strlen(s) : -1,
		    x249_wesc(w, 8));
		s = "a\0b";
		n = mbsrtowcs(w2, &s, 8, NULL);
		r(" nul=%zu stop=%d", n, s ? (int)*s : -1);
		s = "xy";
		r(" cnt=%zu", mbsrtowcs(NULL, &s, 0, NULL));
		memset(&st, 0, sizeof st);
		wp = w;
		n = wcsrtombs(mb, (const wchar_t **)&wp, sizeof mb, &st);
		r(" back=%zu %s left=%d", n, esc(mb), wp ? (int)*wp : -1);
		return;
	}
	case 8:
		r("bt=%d,%d,%d", btowc('A'), btowc(EOF),
		    btowc((unsigned char)0x80));
		r(" wt=%d,%d", wctob(L'A'), wctob(WEOF));
		return;
	case 9:
		wmemset(w, 0, 32);
		n = (size_t)swprintf(w, 32, L"ws %d %ls", 7, L"xy");
		r("rc=%zu s=%s", n, x249_wesc(w, 32));
		wmemset(w, 0, 32);
		rc = swprintf(w, 4, L"abcdef");
		r(" trunc=%d s=%s", rc, x249_wesc(w, 4));
		return;
	case 10: {
		wchar_t *wr;

		wmemset(w, 0, 16);
		f = fmemopen((void *)"42 wide", 7, "r");
		if (!f) { r("open failed"); return; }
		wr = fgetws(w, 16, f);
		r("get=%d s=%s eof=%d", wr != NULL, x249_wesc(w, 16),
		    feof(f) != 0);
		fclose(f);
		return;
	}
	default: {
		wchar_t *end = NULL;
		double d;
		long l;

		d = wcstod(L"0x1.8p1", &end);
		l = wcstol(L"0x1f", &end, 0);
		r("d=%.1f l=%ld end=%lc", d, l, (wint_t)*end);
		return;
	}
	}
}

/* ---------------- locale 14 ---------------- */

static void
x256_locale14(int i)
{
	locale_t l, d, o, g;
	struct lconv *lc;
	char b[128];
	int rc;

	switch (i) {
	case 0:
		errno = 0;
		l = newlocale(LC_ALL_MASK, "no_such_locale", NULL);
		r("bad=%d errno=%d", l == NULL, errno);
		if (l)
			freelocale(l);
		g = newlocale(LC_TIME_MASK, "C", NULL);
		l = newlocale(LC_CTYPE_MASK, "C", g);
		r(" comp=%s", esc(l ? querylocale(LC_ALL_MASK, l) : "(null)"));
		if (l)
			freelocale(l);
		return;
	case 1:
		r("q=%s", esc(setlocale(LC_ALL, NULL)));
		r(" set=%s", esc(setlocale(LC_TIME, "C")));
		r(" back=%s", esc(setlocale(LC_ALL, "C")));
		return;
	case 2:
		r("cs=%s", esc(nl_langinfo(CODESET)));
		r(" dt=%s", esc(nl_langinfo(D_T_FMT)));
		r(" am=%s pm=%s", esc(nl_langinfo(AM_STR)),
		    esc(nl_langinfo(PM_STR)));
		r(" tf=%s ampm=%s", esc(nl_langinfo(T_FMT)),
		    esc(nl_langinfo(T_FMT_AMPM)));
		r(" era=%s alt=%s", esc(nl_langinfo(ERA)),
		    esc(nl_langinfo(ALT_DIGITS)));
		r(" day=%s mon=%s", esc(nl_langinfo(DAY_1)),
		    esc(nl_langinfo(MON_1)));
		r(" yes=%s no=%s", esc(nl_langinfo(YESEXPR)),
		    esc(nl_langinfo(NOEXPR)));
		return;
	case 3:
		lc = localeconv();
		r("dp=%s ts=%s gr=%d", esc(lc->decimal_point),
		    esc(lc->thousands_sep),
		    lc->grouping ? (int)lc->grouping[0] : -1);
		r(" cur=%s,%s", esc(lc->int_curr_symbol),
		    esc(lc->currency_symbol));
		r(" mon=%s frac=%d pre=%d sign=%d", esc(lc->mon_decimal_point),
		    (int)lc->frac_digits, (int)lc->p_cs_precedes,
		    (int)lc->n_sign_posn);
		return;
	case 4: {
		locale_t cl = newlocale(LC_ALL_MASK, "C", NULL);
		struct tm tm;

		memset(&tm, 0, sizeof tm);
		tm.tm_year = 121;
		tm.tm_mon = 6;
		tm.tm_mday = 4;
		tm.tm_hour = 5;
		tm.tm_min = 6;
		tm.tm_sec = 7;
		r("t=%zu %s", strftime_l(b, sizeof b, "%Y-%m-%d %H:%M:%S %Z %z",
		    &tm, cl), esc(b));
		if (cl)
			freelocale(cl);
		return;
	}
	case 5: {
		struct tm tm;
		char *e;

		memset(&tm, 0, sizeof tm);
		e = strptime("2022-03-04 05:06:07", "%Y-%m-%d %H:%M:%S", &tm);
		r("left=%s y=%d m=%d d=%d %d:%d:%d", esc(e), tm.tm_year,
		    tm.tm_mon, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
		return;
	}
	case 6: {
		locale_t cl = newlocale(LC_ALL_MASK, "C", NULL);

		r("lo=%d up=%d dig=%d sp=%d", tolower_l('A', cl),
		    toupper_l('a', cl), isdigit_l('7', cl),
		    isspace_l(' ', cl) != 0);
		r(" nlo=%d ndig=%d", tolower_l('1', cl), isdigit_l('x', cl));
		if (cl)
			freelocale(cl);
		return;
	}
	case 7: {
		locale_t cl = newlocale(LC_ALL_MASK, "C", NULL);

		r("col=%d", strcoll_l("abc", "abd", cl) < 0);
		r(" xf=%zu %s", strxfrm_l(b, "hello", sizeof b, cl), esc(b));
		if (cl)
			freelocale(cl);
		return;
	}
	case 8:
		l = newlocale(LC_ALL_MASK, "C", NULL);
		d = newlocale(LC_ALL_MASK, "C", NULL);
		o = uselocale(l);
		r("first=%d", o == LC_GLOBAL_LOCALE);
		o = uselocale(d);
		r(" second=%d", o == l);
		o = uselocale(LC_GLOBAL_LOCALE);
		r(" back=%d", o == d);
		freelocale(l);
		freelocale(d);
		return;
	case 9:
		d = duplocale(LC_GLOBAL_LOCALE);
		r("dup=%d", d != NULL);
		if (d) {
			r(" name=%s", esc(querylocale(LC_ALL_MASK, d)));
			freelocale(d);
		}
		return;
	case 10: {
		locale_t cl = newlocale(LC_ALL_MASK, "C", NULL);

		snprintf_l(b, sizeof b, cl, "%d %'d", 1234567, 1234567);
		r("s=%s", esc(b));
		if (cl)
			freelocale(cl);
		return;
	}
	default:
		errno = 0;
		rc = mbtowc(NULL, "\x80", 1);
		r("mbt=%d errno=%d", rc, errno);
		return;
	}
}

/* ---------------- glob 13 ---------------- */

static void
x256_gprint(const char *tag, int rc, glob_t *g)
{
	size_t j;

	r("%s rc=%d n=%zu", tag, rc, g->gl_pathc);
	for (j = 0; j < g->gl_pathc && j < 8; j++)
		r(" [%zu]=%s", j, rel(g->gl_pathv[j]));
}

static int
x256_cmpstr(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void
x256_glob13(int i)
{
	glob_t g;
	char cwd[PATH_MAX];
	char *sorted[8];
	int rc, j, sorted_ok;
	size_t k;

	if (!mkcase()) { r("mkcase failed"); return; }
	touch("a.c");
	touch("b.c");
	touch("d.txt");
	touch("a*b");
	touch(".hidden");
	if (mkdir("sub", 0755) == 0)
		touch("sub/s.c");
	if (!getcwd(cwd, sizeof cwd)) { r("getcwd failed"); return; }
	memset(&g, 0, sizeof g);
	switch (i) {
	case 0:
		touch("q?");
		rc = glob("q\\?", 0, NULL, &g);
		x256_gprint("esc", rc, &g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		rc = glob("q\\?", GLOB_NOESCAPE, NULL, &g);
		x256_gprint(" noesc", rc, &g);
		globfree(&g);
		return;
	case 1:
		rc = glob("*", GLOB_NOSORT, NULL, &g);
		sorted_ok = 1;
		if (g.gl_pathc <= 8) {
			for (k = 0; k < g.gl_pathc; k++)
				sorted[k] = g.gl_pathv[k];
			qsort(sorted, g.gl_pathc, sizeof sorted[0],
			    x256_cmpstr);
			for (k = 0; k < g.gl_pathc; k++) {
				int found = 0;
				size_t q;

				for (q = 0; q < g.gl_pathc; q++)
					if (strcmp(sorted[k],
					    g.gl_pathv[q]) == 0)
						found = 1;
				if (!found)
					sorted_ok = 0;
			}
		}
		r("nosort rc=%d n=%zu same_set=%d", rc, g.gl_pathc,
		    sorted_ok);
		globfree(&g);
		return;
	case 2:
		rc = glob("{a,{b,d}}.*", GLOB_BRACE, NULL, &g);
		x256_gprint("nested", rc, &g);
		globfree(&g);
		return;
	case 3:
		touch("zz1");
		touch("zz2");
		setenv("HOME", cwd, 1);
		rc = glob("~/zz*", GLOB_TILDE, NULL, &g);
		x256_gprint("tilde", rc, &g);
		globfree(&g);
		return;
	case 4:
		g.gl_offs = 1;
		rc = glob("a.c", GLOB_DOOFFS, NULL, &g);
		r("one=%d", rc);
		rc = glob("b.c", GLOB_DOOFFS | GLOB_APPEND, NULL, &g);
		r(" two=%d", rc);
		rc = glob("d.*", GLOB_DOOFFS | GLOB_APPEND, NULL, &g);
		r(" three=%d n=%zu z=%d", rc, g.gl_pathc, g.gl_pathv[0] == NULL);
		for (k = 0; k < g.gl_pathc + 1; k++)
			r(" [%zu]=%s", k,
			    g.gl_pathv[k] ? rel(g.gl_pathv[k]) : "(null)");
		globfree(&g);
		return;
	case 5:
		rc = glob("nomatch*", GLOB_NOCHECK, NULL, &g);
		x256_gprint("check", rc, &g);
		globfree(&g);
		return;
	case 6:
		if (symlink("sub", "ldir") != 0) { r("symlink failed"); return; }
		touch("lfile");
		if (symlink("a.c", "lfile2") != 0) { r("symlink failed"); return; }
		rc = glob("l*", GLOB_MARK, NULL, &g);
		x256_gprint("mark", rc, &g);
		globfree(&g);
		return;
	case 7:
		rc = glob("sub/", 0, NULL, &g);
		x256_gprint("slash", rc, &g);
		globfree(&g);
		rc = glob("sub/*", 0, NULL, &g);
		x256_gprint(" star", rc, &g);
		globfree(&g);
		return;
	case 8:
		rc = glob("", 0, NULL, &g);
		r("empty rc=%d n=%zu", rc, g.gl_pathc);
		globfree(&g);
		rc = glob("", GLOB_NOCHECK, NULL, &g);
		x256_gprint(" check", rc, &g);
		globfree(&g);
		return;
	case 9:
		rc = glob(".*", 0, NULL, &g);
		x256_gprint("dot", rc, &g);
		globfree(&g);
		return;
	case 10:
		g.gl_offs = 3;
		rc = glob("a.c", GLOB_DOOFFS, NULL, &g);
		r("rc=%d n=%zu", rc, g.gl_pathc);
		for (k = 0; k < g.gl_offs; k++)
			r(" pad%zu=%d", k, g.gl_pathv[k] == NULL);
		r(" p=%s", rel(g.gl_pathv[3]));
		globfree(&g);
		return;
	default:
		touch("x1");
		touch("xa");
		rc = glob("x[!a]", 0, NULL, &g);
		x256_gprint("neg", rc, &g);
		globfree(&g);
		memset(&g, 0, sizeof g);
		rc = glob("x[^a]", 0, NULL, &g);
		x256_gprint(" caret", rc, &g);
		globfree(&g);
		return;
	}
}

/* ---------------- time 7 ---------------- */

static void
x256_tmfill(struct tm *tm)
{
	memset(tm, 0, sizeof *tm);
	tm->tm_year = 121;
	tm->tm_mon = 6;
	tm->tm_mday = 4;
	tm->tm_hour = 5;
	tm->tm_min = 6;
	tm->tm_sec = 7;
	tm->tm_wday = 0;
	tm->tm_yday = 184;
}

static void
x256_time7(int i)
{
	struct tm tm, out;
	time_t t;
	char b[160];
	size_t n;

	switch (i) {
	case 0:
		x256_tmfill(&tm);
		n = strftime(b, sizeof b,
		    "%e|%k|%l|%C|%D|%F|%R|%T|%r|%p|%P|%h|%n|%t|%%", &tm);
		r("n=%zu %s", n, esc(b));
		return;
	case 1:
		x256_tmfill(&tm);
		n = strftime(b, sizeof b, "%c|%x|%X", &tm);
		r("n=%zu %s", n, esc(b));
		return;
	case 2:
		x256_tmfill(&tm);
		memset(b, 'Q', sizeof b);
		r("z0=%zu", strftime(b, 0, "%Y", &tm));
		r(" z1=%zu b1=%d", strftime(b, 1, "%Y", &tm), b[0]);
		r(" z2=%zu b2=%d", strftime(b, 2, "%Y", &tm), b[1]);
		return;
	case 3:
		x256_tmfill(&tm);
		n = strftime(b, sizeof b, "%s|%z|%Z", &tm);
		r("n=%zu %s", n, esc(b));
		return;
	case 4: {
		struct tm t2;

		memset(&t2, 0, sizeof t2);
		t2.tm_year = 121;
		t2.tm_mon = 0;
		t2.tm_mday = 1;
		n = strftime(b, sizeof b, "%G-%V %U %W %j", &t2);
		r("jan1=%zu %s", n, b);
		t2.tm_year = 120;
		t2.tm_mon = 11;
		t2.tm_mday = 31;
		n = strftime(b, sizeof b, "%G-%V %U %W %j", &t2);
		r(" dec31=%zu %s", n, b);
		return;
	}
	case 5: {
		char *e;

		memset(&tm, 0, sizeof tm);
		e = strptime("03 PM 7", "%I %p %e", &tm);
		r("left=%s h=%d pm=%d d=%d", esc(e), tm.tm_hour, tm.tm_isdst,
		    tm.tm_mday);
		memset(&tm, 0, sizeof tm);
		e = strptime("+0530", "%z", &tm);
		r(" z left=%s gmtoff=%ld", esc(e), (long)tm.tm_gmtoff);
		return;
	}
	case 6:
		setenv("TZ", "EST5EDT4,M3.2.0/2,M11.1.0/2", 1);
		tzset();
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 121;
		tm.tm_mon = 0;
		tm.tm_mday = 15;
		tm.tm_hour = 12;
		tm.tm_isdst = -1;
		t = mktime(&tm);
		r("w=%lld isdst=%d off=%ld", (long long)t, tm.tm_isdst,
		    (long)tm.tm_gmtoff);
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 121;
		tm.tm_mon = 6;
		tm.tm_mday = 15;
		tm.tm_hour = 12;
		tm.tm_isdst = -1;
		t = mktime(&tm);
		r(" s=%lld isdst=%d off=%ld", (long long)t, tm.tm_isdst,
		    (long)tm.tm_gmtoff);
		return;
	case 7:
		setenv("TZ", "EST5EDT4,M3.2.0/2,M11.1.0/2", 1);
		tzset();
		t = 1610701200;
		localtime_r(&t, &out);
		strftime(b, sizeof b, "%Z %z", &out);
		r("w=%02d:%02d %s %ld", out.tm_hour, out.tm_min, esc(b),
		    (long)out.tm_gmtoff);
		t = 1626354000;
		localtime_r(&t, &out);
		strftime(b, sizeof b, "%Z %z", &out);
		r(" s=%02d:%02d %s %ld", out.tm_hour, out.tm_min, esc(b),
		    (long)out.tm_gmtoff);
		return;
	case 8: {
		static const time_t ts[] = { 0, 1, -1, 86400, 2147483648LL };
		int j;

		for (j = 0; j < 5; j++) {
			t = timegm(&(struct tm){ 0 });
			(void)t;
			memset(&tm, 0, sizeof tm);
			gmtime_r(&ts[j], &tm);
			r("%s%lld=%lld", j ? "," : "",
			    (long long)ts[j], (long long)timegm(&tm));
		}
		return;
	}
	case 9:
		t = -2208988800LL;
		gmtime_r(&t, &out);
		r("1900=%04d-%02d-%02d wd=%d", out.tm_year + 1900,
		    out.tm_mon + 1, out.tm_mday, out.tm_wday);
		t = 2147483648LL;
		gmtime_r(&t, &out);
		r(" 2038=%04d-%02d-%02d %02d:%02d:%02d", out.tm_year + 1900,
		    out.tm_mon + 1, out.tm_mday, out.tm_hour, out.tm_min,
		    out.tm_sec);
		return;
	case 10:
		x256_tmfill(&tm);
		n = strlen(asctime_r(&tm, b));
		r("asc=%zu %s", n, esc(b));
		t = 1609556645;
		r(" ctime=%s", esc(ctime_r(&t, b)));
		return;
	default: {
		struct timespec t1, t2;

		clock_gettime(CLOCK_MONOTONIC, &t1);
		clock_gettime(CLOCK_MONOTONIC, &t2);
		r("mono=%d", t2.tv_sec > t1.tv_sec ||
		    (t2.tv_sec == t1.tv_sec && t2.tv_nsec >= t1.tv_nsec));
		r(" rt=%d", clock_gettime(CLOCK_REALTIME, &t1) == 0);
		return;
	}
	}
}

/* ---------------- scanf 8 ---------------- */

static void
x256_scanf8(int i)
{
	char s[64], t[64];
	signed char hh = 0;
	unsigned char hhx = 0;
	short h = 0;
	unsigned short hu = 0;
	long long ll = 0;
	size_t zu = 0;
	intmax_t jd = 0;
	int a = 0, b = 0, n = -1, rc;
	unsigned u = 0;
	void *vp = NULL;
	wchar_t wc[8];
	double d = 0;

	switch (i) {
	case 0:
		rc = sscanf("-7 ff 300 400 123456789 55", "%hhd %hhx %hd %hu %jd %zu",
		    &hh, &hhx, &h, &hu, &jd, &zu);
		r("rc=%d hh=%d hhx=%u h=%d hu=%u jd=%lld zu=%zu", rc, hh,
		    hhx, (int)h, hu, (long long)jd, zu);
		return;
	case 1:
		memset(s, 0, sizeof s);
		memset(t, 0, sizeof t);
		rc = sscanf("]ab-", "%[]]%[a-]", s, t);
		r("rc=%d s=%s t=%s", rc, s, t);
		memset(s, 0, sizeof s);
		rc = sscanf("a]b", "%[^]]", s);
		r(" br=%d s=%s", rc, s);
		return;
	case 2:
		memset(s, 0, sizeof s);
		rc = sscanf("abcdef", "%3s", s);
		r("rc=%d s=%s", rc, s);
		return;
	case 3:
		memset(wc, 0, sizeof wc);
		rc = sscanf("a b c", "%3c", (char *)wc);
		r("rc=%d c=%s", rc, escb(wc, 3));
		return;
	case 4:
		a = b = -1;
		rc = sscanf("a", "ab%d", &a);
		r("ab=%d a=%d", rc, a);
		rc = sscanf("5", "%d%", &a);
		r(" pct=%d a=%d", rc, a);
		return;
	case 5:
		rc = sscanf("   ", "%d", &a);
		r("ws=%d", rc);
		rc = sscanf("", "%d", &a);
		r(" empty=%d", rc);
		return;
	case 6:
		a = b = -1;
		rc = sscanf("08 0x1f", "%i %i", &a, &b);
		r("rc=%d a=%d b=%d", rc, a, b);
		return;
	case 7:
		u = 0;
		rc = sscanf("-1", "%u", &u);
		r("rc=%d u=%u", rc, u);
		return;
	case 8:
		rc = sscanf("abc", "%*s%n", &n);
		r("rc=%d n=%d", rc, n);
		rc = sscanf("42x", "%d%n", &a, &n);
		r(" d=%d a=%d n=%d", rc, a, n);
		return;
	case 9:
		rc = sscanf("0x1234", "%p", &vp);
		r("rc=%d p=%d", rc, vp == (void *)0x1234);
		return;
	case 10:
		memset(wc, 0, sizeof wc);
		rc = sscanf("ab", "%l[ab]", wc);
		r("rc=%d w=%s", rc, x249_wesc(wc, 8));
		return;
	default:
		d = 0;
		errno = 0;
		rc = sscanf("1e999", "%lf", &d);
		r("rc=%d inf=%d errno=%d", rc, d == HUGE_VAL, errno);
		return;
	}
}

/* ---------------- ndbm 3 ---------------- */

static void
x256_ndbm3(int i)
{
	DBM *d;
	datum k, got;
	char big[600], bigv[900], kbuf[8];
	int rc, j, m;

	if (!mkcase()) { r("mkcase failed"); return; }
	switch (i) {
	case 0:
		d = dbm_open("t0", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("k"), x239_k("old"), DBM_INSERT);
		rc = dbm_store(d, x239_k("k"), x239_k("new"), DBM_INSERT);
		got = dbm_fetch(d, x239_k("k"));
		r("rc=%d got=%s", rc, x239_datum(got));
		rc = dbm_store(d, x239_k("k"), x239_k("new2"), DBM_REPLACE);
		got = dbm_fetch(d, x239_k("k"));
		r(" rep=%d got=%s", rc, x239_datum(got));
		dbm_close(d);
		return;
	case 1:
		d = dbm_open("t1", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("k"), x239_k("v"), DBM_INSERT);
		errno = 0;
		rc = dbm_delete(d, x239_k("nope"));
		r("rc=%d errno=%d", rc, errno);
		rc = dbm_delete(d, x239_k("k"));
		r(" real=%d", rc);
		dbm_close(d);
		return;
	case 2:
		d = dbm_open("t2", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		got = dbm_fetch(d, x239_k("k"));
		k = dbm_firstkey(d);
		r("fetch=%d first=%d", got.dptr == NULL, k.dptr == NULL);
		dbm_close(d);
		return;
	case 3:
		d = dbm_open("t3", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		for (j = 0; j < 5; j++) {
			snprintf(kbuf, sizeof kbuf, "k%d", j);
			dbm_store(d, x239_k(kbuf), x239_k("v"), DBM_INSERT);
		}
		k = dbm_firstkey(d);
		dbm_delete(d, k);
		m = 0;
		while ((k = dbm_nextkey(d)).dptr != NULL)
			m++;
		r("after=%d", m);
		dbm_close(d);
		return;
	case 4:
		d = dbm_open("t4", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		kbuf[0] = 'a'; kbuf[1] = 0; kbuf[2] = 'b';
		rc = dbm_store(d, x239_kd(kbuf, 3), x239_kd("v\0w", 3),
		    DBM_INSERT);
		got = dbm_fetch(d, x239_kd(kbuf, 3));
		r("rc=%d size=%d v=%s", rc, got.dsize,
		    escb(got.dptr, got.dsize > 0 ? (size_t)got.dsize : 0));
		dbm_close(d);
		return;
	case 5:
		d = dbm_open("t5", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		rc = dbm_store(d, x239_k("z"), x239_kd("", 0), DBM_INSERT);
		got = dbm_fetch(d, x239_k("z"));
		r("rc=%d null=%d size=%d", rc, got.dptr == NULL, got.dsize);
		dbm_close(d);
		return;
	case 6:
		d = dbm_open("t6", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		memset(big, 'K', sizeof big);
		big[sizeof big - 1] = 0;
		memset(bigv, 'V', sizeof bigv);
		bigv[sizeof bigv - 1] = 0;
		rc = dbm_store(d, x239_k(big), x239_k(bigv), DBM_INSERT);
		got = dbm_fetch(d, x239_k(big));
		r("rc=%d size=%d ok=%d", rc, got.dsize,
		    got.dptr && got.dptr[0] == 'V' && got.dsize == 899);
		dbm_close(d);
		return;
	default: {
		struct stat sb1, sb2;

		d = dbm_open("t7", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		fstat(dbm_dirfno(d), &sb1);
		for (j = 0; j < 20; j++) {
			snprintf(kbuf, sizeof kbuf, "k%d", j);
			dbm_store(d, x239_k(kbuf), x239_k("v"), DBM_INSERT);
		}
		fstat(dbm_dirfno(d), &sb2);
		r("grew=%d", sb2.st_size >= sb1.st_size);
		dbm_close(d);
		d = dbm_open("t7", O_RDONLY, 0644);
		if (!d) { r(" reopen=NULL errno=%d", errno); return; }
		errno = 0;
		rc = dbm_store(d, x239_k("k0"), x239_k("x"), DBM_REPLACE);
		r(" ro_store=%d errno=%d", rc, errno);
		got = dbm_fetch(d, x239_k("k19"));
		r(" fetch=%s", x239_datum(got));
		dbm_close(d);
		return;
	}
	}
}

/* ---------------- regex 14 ---------------- */

static void
x256_regex14(int i)
{
	regex_t re;
	regmatch_t m[4];
	char b[160];
	int rc, x;

	memset(&re, 0, sizeof re);
	memset(m, 0, sizeof m);
	switch (i) {
	case 0:
		rc = regcomp(&re, "a\\{2,3\\}", 0);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "aaa", 1, m, 0);
		r(" aaa=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		x = regexec(&re, "a", 1, m, 0);
		r(" a=%d", x);
		regfree(&re);
		return;
	case 1:
		rc = regcomp(&re, "[[=a=]]+", REG_EXTENDED);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "xaaay", 1, m, 0);
		r(" m=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 2:
		rc = regcomp(&re, "[[.a.]]", REG_EXTENDED);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "za", 1, m, 0);
		r(" m=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 3:
		rc = regcomp(&re, "[z-a]", REG_EXTENDED);
		r("comp=%d", rc);
		memset(b, 0, sizeof b);
		regerror(rc, &re, b, sizeof b);
		r(" msg=%s", esc(b));
		return;
	case 4:
		rc = regcomp(&re, "abc\\", REG_EXTENDED);
		r("comp=%d", rc);
		return;
	case 5:
		rc = regcomp(&re, "a{", REG_EXTENDED);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "a{", 1, m, 0);
		r(" m=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 6:
		rc = regcomp(&re, "(a)|(b)", REG_EXTENDED);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "b", 3, m, 0);
		r(" m=%d g1=%d g2=%d-%d", x, (int)m[1].rm_so,
		    (int)m[2].rm_so, (int)m[2].rm_eo);
		regfree(&re);
		return;
	case 7: {
		static const char buf[] = "xxab";

		rc = regcomp(&re, "^ab", 0);
		r("comp=%d", rc);
		if (rc)
			return;
		m[0].rm_so = 2;
		m[0].rm_eo = 4;
		x = regexec(&re, buf, 1, m, REG_STARTEND);
		r(" se=%d", x);
		x = regexec(&re, buf, 1, m, REG_STARTEND | REG_NOTBOL);
		r(" nb=%d", x);
		regfree(&re);
		return;
	}
	case 8:
		rc = regcomp(&re, "[^a]", REG_NEWLINE);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "a\nb", 1, m, 0);
		r(" m=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 9:
		rc = regcomp(&re, "[a-z]+", REG_ICASE | REG_EXTENDED);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "12ABC", 1, m, 0);
		r(" m=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 10:
		rc = regcomp(&re, "\\(", 0);
		r("comp=%d", rc);
		if (!rc)
			return;
		b[0] = 'Q';
		regerror(rc, &re, b, 1);
		r(" one=%d", b[0] == 0);
		return;
	case 11:
		rc = regcomp(&re, "(a|)", REG_EXTENDED);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "", 1, m, 0);
		r(" empty=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		x = regexec(&re, "za", 1, m, 0);
		r(" za=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 12:
		rc = regcomp(&re, "a$b", REG_NEWLINE);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "a\nb", 1, m, 0);
		r(" m=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	default:
		rc = regcomp(&re, "ab", REG_EXTENDED);
		r("comp=%d", rc);
		if (rc)
			return;
		r(" one=%d", regexec(&re, "xaby", 0, NULL, 0) == 0);
		r(" two=%d", regexec(&re, "xx", 0, NULL, 0) != 0);
		regfree(&re);
		rc = regcomp(&re, "cd", REG_EXTENDED);
		r(" again=%d", rc);
		r(" m=%d", regexec(&re, "cd", 0, NULL, 0) == 0);
		regfree(&re);
		return;
	}
}

/* ---------------- registration ---------------- */

static void
c256_register(void)
{
	int i;

	c249_register();
	for (i = 0; i < 6; i++)
		addf("memops1", i, x256_memops1);
	for (i = 0; i < 12; i++)
		addf("stdio14", i, x256_stdio14);
	for (i = 0; i < 11; i++)
		addf("string7", i, x256_string7);
	for (i = 0; i < 11; i++)
		addf("wchar8", i, x256_wchar8);
	for (i = 0; i < 11; i++)
		addf("locale14", i, x256_locale14);
	for (i = 0; i < 11; i++)
		addf("glob13", i, x256_glob13);
	for (i = 0; i < 11; i++)
		addf("time7", i, x256_time7);
	for (i = 0; i < 11; i++)
		addf("scanf8", i, x256_scanf8);
	for (i = 0; i < 8; i++)
		addf("ndbm3", i, x256_ndbm3);
	for (i = 0; i < 13; i++)
		addf("regex14", i, x256_regex14);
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
		fprintf(stderr, "C256: cannot create work dir\n");
		return 2;
	}
	c256_register();

	if (!check) {
		const char *only = getenv("C256_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c256.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C256: cannot open golden %s\n", argv[2]);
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

				snprintf(key, sizeof key, "c256.%s",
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
					printf("C256-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C256-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C256-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C256-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
