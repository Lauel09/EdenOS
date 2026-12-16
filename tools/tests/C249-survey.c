/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C249: libsystem_c breadth 18.  Extends C239 with fresh corners in
 * stdio, string, wchar, locale, glob, time, scanf, ndbm and regex.  The
 * C239 corpus is included unchanged (C249-build.sh generates a copy with
 * its main renamed) and its families are registered first, so this binary
 * covers C239 plus the new families below.  Usage as C230: no args prints
 * c249.<case>=<value> lines for the libc it is linked against;
 * "--check <golden>" compares them.
 */
#include "C239-survey-inc.c"

/* ---------------- shared helpers ---------------- */

static const char *
x249_wesc(const wchar_t *w, size_t n)
{
	static char b[1024];
	size_t o = 0, j;

	for (j = 0; j < n && w[j] && o < sizeof b - 16; j++) {
		unsigned long c = (unsigned long)w[j];

		if (c >= 0x20 && c < 0x7f)
			b[o++] = (char)c;
		else
			o += (size_t)snprintf(b + o, sizeof b - o, "\\u%04lx",
			    c);
	}
	b[o] = 0;
	return b;
}

static int
x249_vasprintf(char **p, const char *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vasprintf(p, fmt, ap);
	va_end(ap);
	return rc;
}

static int
x249_vsprintf(char *b, const char *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vsprintf(b, fmt, ap);
	va_end(ap);
	return rc;
}

static int
x249_vdprintf(int fd, const char *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vdprintf(fd, fmt, ap);
	va_end(ap);
	return rc;
}

static int
x249_vsscanf(const char *s, const char *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vsscanf(s, fmt, ap);
	va_end(ap);
	return rc;
}

static int
x249_vfscanf(FILE *f, const char *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vfscanf(f, fmt, ap);
	va_end(ap);
	return rc;
}

static int
x249_vswprintf(wchar_t *w, size_t n, const wchar_t *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vswprintf(w, n, fmt, ap);
	va_end(ap);
	return rc;
}

/* ---------------- stdio 13 ---------------- */

static void
x249_stdio13(int i)
{
	FILE *f;
	char *p = NULL;
	char b[128];
	int fd, rc, x, y;
	size_t n;

	if (!mkcase()) { r("mkcase failed"); return; }
	switch (i) {
	case 0:
		rc = asprintf(&p, "%s-%d", "abc", 42);
		r("rc=%d p=%s", rc, esc(p));
		free(p);
		return;
	case 1:
		rc = asprintf(&p, "%s", "");
		r("rc=%d p=%s nul=%d", rc, esc(p), p && p[0] == 0);
		free(p);
		return;
	case 2:
		rc = x249_vasprintf(&p, "%05d|%s", 7, "xy");
		r("rc=%d p=%s", rc, esc(p));
		free(p);
		return;
	case 3:
		memset(b, 0, sizeof b);
		rc = x249_vsprintf(b, "%d-%s", 9, "z");
		r("rc=%d b=%s", rc, esc(b));
		return;
	case 4:
		fd = open("vp", O_RDWR | O_CREAT | O_TRUNC, 0644);
		if (fd < 0) { r("open failed"); return; }
		rc = x249_vdprintf(fd, "%d-%s", 9, "z");
		lseek(fd, 0, SEEK_SET);
		n = (size_t)read(fd, b, sizeof b - 1);
		b[n] = 0;
		close(fd);
		r("rc=%d b=%s", rc, escb(b, n));
		return;
	case 5: {
		struct stat sb;

		f = fopen("sb", "w");
		if (!f) { r("open failed"); return; }
		setbuf(f, NULL);
		fwrite("abc", 1, 3, f);
		r("stat=%d size=%lld", stat("sb", &sb), (long long)sb.st_size);
		fclose(f);
		return;
	}
	case 6:
		f = fopen("sv", "w");
		if (!f) { r("open failed"); return; }
		rc = setvbuf(f, NULL, _IONBF, 0);
		fwrite("abcd", 1, 4, f);
		r("rc=%d tell=%ld", rc, ftell(f));
		fclose(f);
		return;
	case 7:
		f = fopen("unl", "w+");
		if (!f) { r("open failed"); return; }
		putc_unlocked('a', f);
		putc_unlocked('b', f);
		putc_unlocked('c', f);
		rewind(f);
		memset(b, 0, sizeof b);
		b[0] = (char)getc_unlocked(f);
		b[1] = (char)getc_unlocked(f);
		b[2] = (char)getc_unlocked(f);
		x = getc_unlocked(f);
		r("b=%s eof=%d", b, x == EOF && feof(f) != 0);
		fclose(f);
		return;
	case 8:
		f = fopen("gw", "w+");
		if (!f) { r("open failed"); return; }
		rc = putw(0x11223344, f);
		x = putw(-2, f);
		rewind(f);
		r("put=%d,%d", rc, x);
		r(" got=%08x", (unsigned)getw(f));
		r(" got2=%d", getw(f));
		errno = 0;
		y = getw(f);
		r(" eof=%d feof=%d errno=%d", y, feof(f) != 0, errno);
		fclose(f);
		return;
	case 9: {
		int st;

		f = popen("printf hi; exit 7", "r");
		if (!f) { r("popen failed"); return; }
		rc = fgetc(f);
		st = pclose(f);
		r("c=%d exited=%d code=%d", rc, WIFEXITED(st) != 0,
		    WEXITSTATUS(st));
		return;
	}
	case 10: {
		int st;

		f = popen("exit 3", "r");
		if (!f) { r("popen failed"); return; }
		rc = fgetc(f);
		st = pclose(f);
		r("c=%d eof=%d code=%d", rc, rc == EOF, WEXITSTATUS(st));
		return;
	}
	default:
		f = fopen("fb", "w");
		if (!f) { r("open failed"); return; }
		rc = setvbuf(f, b, _IOFBF, 8);
		fwrite("xyz", 1, 3, f);
		r("rc=%d tell=%ld", rc, ftell(f));
		fflush(f);
		r(" flushed=%ld", ftell(f));
		fclose(f);
		f = fopen("fb", "r");
		memset(b, 0, sizeof b);
		n = fread(b, 1, 3, f);
		r(" read=%s", escb(b, n));
		fclose(f);
		return;
	}
}

/* ---------------- string 6 ---------------- */

static void
x249_string6(int i)
{
	char b[64], c[64];
	int v[12], j;

	switch (i) {
	case 0:
		r("e=%s i=%s g=%s z=%s", esc(strerror(ENOENT)),
		    esc(strerror(EINVAL)), esc(strerror(ERANGE)),
		    esc(strerror(0)));
		return;
	case 1:
		r("u=%s", esc(strerror(9999)));
		return;
	case 2: {
		char m[16];

		strmode(S_IFREG | 04755, m);
		r("suid=%s", escb(m, 11));
		strmode(S_IFDIR | 02770, m);
		r(" sgid=%s", escb(m, 11));
		strmode(S_IFREG | 01644, m);
		r(" sticky=%s", escb(m, 11));
		return;
	}
	case 3:
		r("eq=%d ne=%d n0=%d", memcmp("abc", "abc", 3),
		    memcmp("abc", "abd", 3) < 0, memcmp("abc", "abd", 0));
		return;
	case 4:
		v[0] = ffs(0);
		v[1] = ffs(1);
		v[2] = ffs((int)0x80000000);
		v[3] = ffsl(0);
		v[4] = ffsl(1L << 40);
		v[5] = (int)ffsll(1LL << 60);
		v[6] = fls(0);
		v[7] = fls(1);
		v[8] = fls((int)0x80000000);
		v[9] = flsl(1L << 40);
		v[10] = (int)flsll(1LL << 60);
		v[11] = ffs(-1);
		for (j = 0; j < 12; j++)
			r("%s%d", j ? "," : "", v[j]);
		return;
	case 5:
		memset(b, 'Q', sizeof b);
		memset(b, 0, 5);
		memcpy(c, "0123456789", 10);
		bcopy("abcdef", c + 2, 4);
		r("z=%d,%d c=%s", b[0], b[5] == 'Q', escb(c, 10));
		return;
	case 6:
		memcpy(b, "abcdefgh", 9);
		memset(c, 'Q', sizeof c);
		swab(b, c, 6);
		r("s=%s", escb(c, 6));
		return;
	case 7:
		memcpy(b, "abcdef", 7);
		bcopy(b, b + 1, 4);
		r("ov=%s", escb(b, 7));
		return;
	case 8:
		memcpy(b, "abcdefgh", 9);
		memset(c, 'Q', sizeof c);
		swab(b, c, 8);
		r("s8=%s tail=%c", escb(c, 8), c[8]);
		memset(c, 'Q', sizeof c);
		swab(b, c, 2);
		r(" s2=%s next=%c", escb(c, 2), c[2]);
		return;
	case 9: {
		const char *s = "";

		r("idx=%d ridx=%d nul=%d", index(s, 'x') == NULL,
		    rindex(s, 'x') == NULL, index(s, 0) == s);
		return;
	}
	default: {
		char m1[16], m2[16], m3[16];

		strmode(S_IFREG | 0755, m1);
		strmode(S_IFDIR | 0700, m2);
		strmode(S_IFLNK | 0777, m3);
		r("r=%s d=%s l=%s", escb(m1, 11), escb(m2, 11), escb(m3, 11));
		return;
	}
	}
}

/* ---------------- wchar 7 ---------------- */

static void
x249_wchar7(int i)
{
	wchar_t w[32], w2[32];
	char mb[16];
	mbstate_t st;
	int rc, d = -1, k;

	switch (i) {
	case 0: {
		size_t n;

		wmemset(w, L'Q', 16);
		n = wcslcpy(w, L"hello", 8);
		r("cp=%zu s=%s", n, x249_wesc(w, 16));
		wmemset(w, L'Q', 16);
		wcscpy(w, L"abc");
		n = wcslcat(w, L"defgh", 8);
		r(" cat=%zu s=%s", n, x249_wesc(w, 8));
		return;
	}
	case 1: {
		wchar_t *end = NULL;
		long long ll;
		unsigned long ul;
		intmax_t im;
		long double ld;

		errno = 0;
		ll = wcstoll(L"-1234567890123", &end, 10);
		r("ll=%lld end=%d e=%d", ll,
		    (int)(end - L"-1234567890123"), errno);
		errno = 0;
		ul = wcstoul(L"ff", &end, 16);
		r(" ul=%lu e=%d", ul, errno);
		errno = 0;
		im = wcstoimax(L"0x7f", &end, 0);
		r(" im=%lld e=%d", (long long)im, errno);
		errno = 0;
		ld = wcstold(L"1.5e2", &end);
		r(" ld=%.4Lf e=%d", ld, errno);
		return;
	}
	case 2: {
		wctype_t up = wctype("upper"), lo = wctype("lower");
		wctype_t no = wctype("nosuch");
		wctrans_t tl = wctrans("tolower"), tu = wctrans("toupper");
		wctrans_t tn = wctrans("nosuch");

		r("up=%d,%d,%d lo=%d,%d no=%d", up != 0,
		    iswctype(L'A', up) != 0, iswctype(L'a', up) != 0,
		    lo != 0, iswctype(L'a', lo) != 0, no);
		r(" tl=%d,%lc tu=%d,%lc tn=%d", tl != 0,
		    (wint_t)towctrans(L'A', tl), tu != 0,
		    (wint_t)towctrans(L'a', tu), tn);
		return;
	}
	case 3:
		rc = (int)putwchar(L'A');
		fflush(stdout);
		r("rc=%d", rc);
		return;
	case 4:
		wmemset(w, 0, 32);
		rc = x249_vswprintf(w, 32, L"wide %d %ls", 7, L"xy");
		r("rc=%d s=%s", rc, x249_wesc(w, 32));
		return;
	case 5: {
		FILE *f = fmemopen((void *)"12 wide", 7, "r");

		if (!f) { r("open failed"); return; }
		rc = fwide(f, 1);
		wmemset(w, 0, 8);
		k = fwscanf(f, L"%d %ls", &d, w);
		r("wide=%d k=%d d=%d w=%s", rc > 0, k, d, x249_wesc(w, 8));
		fclose(f);
		return;
	}
	case 6: {
		wchar_t a[8] = L"abcabc";
		wchar_t bb[8] = L"abcabd";

		wmemcpy(w, a, 7);
		wmemmove(w + 1, w, 5);
		r("mv=%s", x249_wesc(w, 6));
		r(" ch=%d cmp=%d set=%s",
		    (int)(wmemchr(a, L'b', 6) - a), wmemcmp(a, bb, 6) < 0,
		    x249_wesc(wmemset(w2, L'z', 4), 4));
		return;
	}
	case 7:
		memset(&st, 0, sizeof st);
		r("init=%d", mbsinit(&st) != 0);
		rc = (int)mbrtowc(w, "A", 1, &st);
		r(" A=%d w=%d st=%d", rc, (int)w[0], mbsinit(&st) != 0);
		memset(&st, 0, sizeof st);
		errno = 0;
		rc = (int)mbrtowc(w, "\xc3\xa9", 2, &st);
		r(" utf8=%d errno=%d", rc, errno);
		memset(&st, 0, sizeof st);
		r(" len=%zu", mbrlen("B", 1, &st));
		return;
	case 8:
		memset(&st, 0, sizeof st);
		rc = (int)wcrtomb(mb, L'A', &st);
		r("A=%d,%s", rc, escb(mb, rc > 0 ? (size_t)rc : 0));
		r(" mb=%d", mbtowc(w, "Z", 1));
		r(" wct=%d", wctomb(mb, L'Z'));
		r(" bl=%d", mblen("Q", 1));
		return;
	case 9: {
		int cc = wcscoll(L"abc", L"abd");
		size_t n = wcsxfrm(w, L"hello", 32);

		r("coll=%d xfrm=%zu s=%s", cc < 0, n, x249_wesc(w, n));
		return;
	}
	default: {
		wchar_t *end = NULL;
		double dd = wcstod(L"2.5x", &end);

		r("d=%.1f end=%lc", dd, (wint_t)*end);
		return;
	}
	}
}

/* ---------------- locale 13 ---------------- */

static void
x249_locale13(int i)
{
	locale_t l = newlocale(LC_ALL_MASK, "C", NULL);
	locale_t d, o;
	struct tm tm;
	char b[128];
	char *end;

	if (!l) { r("newlocale failed"); return; }
	memset(&tm, 0, sizeof tm);
	tm.tm_year = 120;
	tm.tm_mon = 0;
	tm.tm_mday = 2;
	tm.tm_hour = 3;
	tm.tm_min = 4;
	tm.tm_sec = 5;
	tm.tm_wday = 4;
	tm.tm_yday = 1;
	switch (i) {
	case 0:
		r("t=%zu %s", strftime_l(b, sizeof b, "%Y-%m-%d %H:%M:%S %a",
		    &tm, l), esc(b));
		return;
	case 1: {
		wchar_t w[64];

		r("t=%zu %s", wcsftime_l(w, 64, L"%a %b %d", &tm, l),
		    x249_wesc(w, 64));
		return;
	}
	case 2:
		r("coll=%d", strcoll_l("abc", "abd", l) < 0);
		r(" xfrm=%zu %s", strxfrm_l(b, "hello", sizeof b, l), esc(b));
		return;
	case 3:
		r("radix=%s,%s thou=%s", esc(nl_langinfo(RADIXCHAR)),
		    esc(nl_langinfo_l(RADIXCHAR, l)),
		    esc(nl_langinfo_l(THOUSEP, l)));
		return;
	case 4:
		d = duplocale(l);
		r("dup=%d", d != NULL);
		if (d)
			freelocale(d);
		return;
	case 5:
		o = uselocale(l);
		r("set=%d old_global=%d", o != NULL, o == LC_GLOBAL_LOCALE);
		o = uselocale(LC_GLOBAL_LOCALE);
		r(" back=%d", o != NULL);
		return;
	case 6:
		r("q=%s", esc(querylocale(LC_ALL_MASK, l)));
		return;
	case 7:
		snprintf_l(b, sizeof b, l, "%d %s", 7, "xy");
		r("s=%s", esc(b));
		return;
	case 8: {
		int d2 = -1;
		char s2[16] = "";
		int rc = sscanf_l("42 zz", l, "%d %s", &d2, s2);

		r("rc=%d d=%d s=%s", rc, d2, s2);
		return;
	}
	case 9:
		errno = 0;
		r("d=%.1f sl=%ld", strtod_l("1.5x", &end, l),
		    strtol_l("0x1f", &end, 0, l));
		return;
	default: {
		struct lconv *lc = localeconv_l(l);

		r("dp=%s ts=%s g=%d", esc(lc->decimal_point),
		    esc(lc->thousands_sep),
		    lc->grouping ? (int)lc->grouping[0] : -1);
		return;
	}
	}
}

/* ---------------- glob 12 ---------------- */

static int x249_g_opendir, x249_g_readdir, x249_g_stat, x249_g_lstat;
static int x249_g_closedir;

static void *
x249_gl_opendir(const char *p)
{
	x249_g_opendir++;
	return opendir(p);
}

static struct dirent *
x249_gl_readdir(void *d)
{
	x249_g_readdir++;
	return readdir((DIR *)d);
}

static void
x249_gl_closedir(void *d)
{
	x249_g_closedir++;
	closedir((DIR *)d);
}

static int
x249_gl_stat(const char *p, struct stat *sb)
{
	x249_g_stat++;
	return stat(p, sb);
}

static int
x249_gl_lstat(const char *p, struct stat *sb)
{
	x249_g_lstat++;
	return lstat(p, sb);
}

static void
x249_gprint(const char *tag, int rc, glob_t *g)
{
	size_t j;

	r("%s rc=%d n=%zu", tag, rc, g->gl_pathc);
	for (j = 0; j < g->gl_pathc && j < 8; j++)
		r(" [%zu]=%s", j, rel(g->gl_pathv[j]));
}

static void
x249_glob12(int i)
{
	glob_t g;
	int rc;

	if (!mkcase()) { r("mkcase failed"); return; }
	touch("a.c");
	touch("b.c");
	touch("d.txt");
	touch("x1");
	touch("xa");
	if (mkdir("sub", 0755) == 0)
		touch("sub/s.c");
	memset(&g, 0, sizeof g);
	switch (i) {
	case 0:
		rc = glob("*.c", 0, NULL, &g);
		x249_gprint("c", rc, &g);
		globfree(&g);
		return;
	case 1:
		rc = glob("{a,b}.c", GLOB_BRACE, NULL, &g);
		x249_gprint("brace", rc, &g);
		globfree(&g);
		return;
	case 2:
		rc = glob("nomatch", 0, NULL, &g);
		r("plain=%d", rc);
		rc = glob("nomatch", GLOB_NOMAGIC, NULL, &g);
		x249_gprint(" magic", rc, &g);
		globfree(&g);
		return;
	case 3:
		rc = glob("nomatch", GLOB_NOCHECK, NULL, &g);
		x249_gprint("check", rc, &g);
		globfree(&g);
		return;
	case 4:
		rc = glob("*", GLOB_MARK, NULL, &g);
		x249_gprint("mark", rc, &g);
		globfree(&g);
		return;
	case 5:
		rc = glob("*.c", 0, NULL, &g);
		r("first=%d", rc);
		rc = glob("d.*", GLOB_APPEND, NULL, &g);
		x249_gprint("append", rc, &g);
		globfree(&g);
		return;
	case 6:
		g.gl_offs = 2;
		rc = glob("*.c", GLOB_DOOFFS, NULL, &g);
		r("dooffs rc=%d n=%zu z=%d,%d [0]=%s [1]=%s [2]=%s", rc,
		    g.gl_pathc, g.gl_pathv[0] == NULL, g.gl_pathv[1] == NULL,
		    rel(g.gl_pathv[2]), rel(g.gl_pathv[3]),
		    rel(g.gl_pathv[4]));
		globfree(&g);
		return;
	case 7:
		g.gl_opendir = x249_gl_opendir;
		g.gl_readdir = x249_gl_readdir;
		g.gl_closedir = x249_gl_closedir;
		g.gl_stat = x249_gl_stat;
		g.gl_lstat = x249_gl_lstat;
		rc = glob("*", GLOB_ALTDIRFUNC, NULL, &g);
		x249_gprint("alt", rc, &g);
		r(" cb=%d,%d,%d,%d,%d", x249_g_opendir, x249_g_readdir,
		    x249_g_closedir, x249_g_stat, x249_g_lstat);
		globfree(&g);
		return;
	case 8:
		rc = glob("nodir/*", GLOB_ERR, NULL, &g);
		r("err rc=%d n=%zu", rc, g.gl_pathc);
		globfree(&g);
		return;
	case 9:
		rc = glob("./*.c", 0, NULL, &g);
		x249_gprint("dot", rc, &g);
		globfree(&g);
		return;
	case 10:
		rc = glob("x[[:digit:]]", 0, NULL, &g);
		x249_gprint("cls", rc, &g);
		globfree(&g);
		return;
	default:
		rc = glob("x[!a]", 0, NULL, &g);
		x249_gprint("neg", rc, &g);
		globfree(&g);
		return;
	}
}

/* ---------------- time 6 ---------------- */

static void
x249_time6(int i)
{
	struct tm tm, out;
	time_t t;
	char b[160];
	struct timespec ts, res;
	int rc;

	switch (i) {
	case 0:
		t = -1;
		gmtime_r(&t, &out);
		r("m1=%04d-%02d-%02d %02d:%02d:%02d", out.tm_year + 1900,
		    out.tm_mon + 1, out.tm_mday, out.tm_hour, out.tm_min,
		    out.tm_sec);
		t = 0;
		gmtime_r(&t, &out);
		r(" z=%04d-%02d-%02d %02d:%02d:%02d wd=%d yd=%d",
		    out.tm_year + 1900, out.tm_mon + 1, out.tm_mday,
		    out.tm_hour, out.tm_min, out.tm_sec, out.tm_wday,
		    out.tm_yday);
		return;
	case 1:
		t = 0;
		localtime_r(&t, &out);
		r("l=%zu", strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S %Z %z",
		    &out));
		r(" %s", esc(b));
		return;
	case 2:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 100;
		tm.tm_mon = 13;
		tm.tm_mday = 32;
		tm.tm_hour = 25;
		tm.tm_min = 61;
		tm.tm_sec = 61;
		t = mktime(&tm);
		r("t=%lld norm=%04d-%02d-%02d %02d:%02d:%02d",
		    (long long)t, tm.tm_year + 1900, tm.tm_mon + 1,
		    tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
		return;
	case 3:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 69;
		tm.tm_mon = 11;
		tm.tm_mday = 31;
		tm.tm_hour = 23;
		tm.tm_min = 59;
		tm.tm_sec = 59;
		r("tg=%lld", (long long)timegm(&tm));
		return;
	case 4: {
		time_t u;
		struct tm t2;

		memset(&tm, 0, sizeof tm);
		tm.tm_year = 121;
		tm.tm_mon = 5;
		tm.tm_mday = 15;
		tm.tm_hour = 12;
		t2 = tm;
		t = timelocal(&tm);
		u = mktime(&t2);
		r("tl=%lld mk=%lld eq=%d", (long long)t, (long long)u,
		    t == u);
		return;
	}
	case 5:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 120;
		tm.tm_mon = 0;
		tm.tm_mday = 2;
		tm.tm_hour = 3;
		tm.tm_min = 4;
		tm.tm_sec = 5;
		tm.tm_wday = 4;
		tm.tm_yday = 1;
		r("a=%s", esc(asctime(&tm)));
		t = 1609556645;
		r(" c=%s", esc(ctime_r(&t, b)));
		return;
	case 6:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 121;
		tm.tm_mon = 11;
		tm.tm_mday = 31;
		tm.tm_hour = 23;
		tm.tm_min = 59;
		tm.tm_sec = 59;
		tm.tm_wday = 5;
		tm.tm_yday = 364;
		r("y=%zu", strftime(b, sizeof b, "%Y %j %U %W %s %G-%V",
		    &tm));
		r(" %s", b);
		return;
	case 7: {
		char *e;

		memset(&tm, 0, sizeof tm);
		e = strptime("2021-06-15 12:34:56", "%Y-%m-%d %H:%M:%S", &tm);
		r("left=%s y=%d m=%d d=%d %d:%d:%d wd=%d", esc(e),
		    tm.tm_year, tm.tm_mon, tm.tm_mday, tm.tm_hour,
		    tm.tm_min, tm.tm_sec, tm.tm_wday);
		memset(&tm, 0, sizeof tm);
		e = strptime("2021 100", "%Y %j", &tm);
		r(" j=%d mon=%d day=%d e=%s", tm.tm_yday, tm.tm_mon,
		    tm.tm_mday, esc(e));
		return;
	}
	case 8:
		r("d=%.0f %.0f %.0f", difftime(2147483648LL, 0),
		    difftime(0, 5), difftime(5, 5));
		return;
	case 9:
		rc = clock_getres(CLOCK_MONOTONIC, &res);
		r("res=%d ok=%d", rc, rc == 0 && res.tv_sec >= 0 &&
		    res.tv_nsec >= 0 && res.tv_nsec < 1000000000L);
		ts.tv_sec = 0;
		ts.tv_nsec = 1000000;
		r(" sleep=%d", nanosleep(&ts, NULL));
		{
			struct timespec now;

			clock_gettime(CLOCK_REALTIME, &now);
			r(" rt=%d", now.tv_sec > 1000000000LL);
		}
		return;
	default:
		tzset();
		r("tz name=%s,%s daylight=%d west=%d", esc(tzname[0]),
		    esc(tzname[1]), daylight, (int)timezone);
		return;
	}
}

/* ---------------- scanf 7 ---------------- */

static void
x249_scanf7(int i)
{
	char s[64], s2[64];
	wchar_t w[16], wc;
	double d;
	long double ld;
	int a = 0, b = 0, c = 0, n = -1, rc;
	unsigned u = 0;
	char *mp = NULL;
	FILE *f;

	switch (i) {
	case 0:
		rc = sscanf("hello world", "%ms", &mp);
		r("rc=%d p=%s", rc, esc(mp));
		free(mp);
		return;
	case 1:
		d = 0;
		rc = sscanf("0x1.8p1", "%la", &d);
		r("rc=%d d=%.17g", rc, d);
		return;
	case 2:
		ld = 0;
		rc = sscanf("1.25", "%Lf", &ld);
		r("rc=%d ld=%.3Lf", rc, ld);
		return;
	case 3:
		rc = sscanf("0x10 17 ff 42", "%i %o %x %u", &a, &b, &c, &u);
		r("rc=%d a=%d b=%d c=%d u=%u", rc, a, b, c, u);
		return;
	case 4:
		wc = 0;
		wmemset(w, 0, 16);
		rc = sscanf("Z wide", "%lc %ls", &wc, w);
		r("rc=%d c=%s", rc, x249_wesc(&wc, 1));
		r(" w=%s", x249_wesc(w, 16));
		return;
	case 5:
		a = -1;
		rc = sscanf("abc", "%d", &a);
		r("rc=%d a=%d", rc, a);
		rc = sscanf("", "%d", &a);
		r(" empty=%d", rc);
		a = b = -1;
		rc = sscanf("1 x", "%d %d", &a, &b);
		r(" mid=%d a=%d b=%d", rc, a, b);
		return;
	case 6:
		a = b = -1;
		rc = sscanf("123456", "%2d%*3d%2d", &a, &b);
		r("rc=%d a=%d b=%d", rc, a, b);
		return;
	case 7:
		memset(s, 0, sizeof s);
		memset(s2, 0, sizeof s2);
		rc = sscanf("abc123", "%[a-c]%[0-9]", s, s2);
		r("rc=%d s=%s s2=%s", rc, s, s2);
		memset(s, 0, sizeof s);
		rc = sscanf("ab]cd", "%[^]]", s);
		r(" br=%d s=%s", rc, s);
		return;
	case 8:
		rc = x249_vsscanf("7 nine", "%d %s", &a, s);
		r("rc=%d a=%d s=%s", rc, a, s);
		return;
	case 9:
		f = fmemopen((void *)"11 abc", 6, "r");
		if (!f) { r("open failed"); return; }
		rc = x249_vfscanf(f, "%d %s", &a, s);
		r("rc=%d a=%d s=%s", rc, a, s);
		fclose(f);
		return;
	default:
		f = fmemopen((void *)"7 Z", 3, "r");
		if (!f) { r("open failed"); return; }
		rc = fscanf(f, "%d %c%n", &a, s, &n);
		r("rc=%d a=%d c=%s n=%d", rc, a, escb(s, 1), n);
		fclose(f);
		return;
	}
}

/* ---------------- ndbm 2 ---------------- */

static void
x249_ndbm2(int i)
{
	DBM *d;
	datum k, got;
	char keys[8][16], gotk[8][16], *sorted[8];
	char v1[64], v2[64];
	int j, m;

	if (!mkcase()) { r("mkcase failed"); return; }
	switch (i) {
	case 0: {
		struct stat sb;

		d = dbm_open("t0", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		r("dir=%d fstat=%d", dbm_dirfno(d) >= 0,
		    fstat(dbm_dirfno(d), &sb) == 0);
		dbm_close(d);
		return;
	}
	case 1:
		d = dbm_open("t1", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("a"), x239_k("1"), DBM_INSERT);
		r("err=%d clear=%d", dbm_error(d), dbm_clearerr(d));
		dbm_close(d);
		return;
	case 2:
		d = dbm_open("t2", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("k"), x239_k("v1"), DBM_INSERT);
		dbm_close(d);
		d = dbm_open("t2", O_RDWR, 0644);
		if (!d) { r("reopen=NULL errno=%d", errno); return; }
		got = dbm_fetch(d, x239_k("k"));
		snprintf(v1, sizeof v1, "%s", x239_datum(got));
		r("got=%s size=%d", v1, got.dptr ? got.dsize : -1);
		dbm_close(d);
		return;
	case 3:
		d = dbm_open("t3", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("k"), x239_k("s"), DBM_INSERT);
		dbm_store(d, x239_k("k"), x239_k("a-much-longer-value"),
		    DBM_REPLACE);
		got = dbm_fetch(d, x239_k("k"));
		snprintf(v1, sizeof v1, "%s", x239_datum(got));
		r("got=%s size=%d", v1, got.dptr ? got.dsize : -1);
		dbm_close(d);
		return;
	case 4:
		d = dbm_open("t4", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("k"), x239_k("v"), DBM_INSERT);
		dbm_delete(d, x239_k("k"));
		got = dbm_fetch(d, x239_k("k"));
		r("null=%d size=%d", got.dptr == NULL, got.dsize);
		dbm_close(d);
		return;
	case 5:
		d = dbm_open("t5", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("a"), x239_k("1"), DBM_INSERT);
		dbm_store(d, x239_k("ab"), x239_k("2"), DBM_INSERT);
		got = dbm_fetch(d, x239_k("a"));
		snprintf(v1, sizeof v1, "%s", x239_datum(got));
		got = dbm_fetch(d, x239_k("ab"));
		snprintf(v2, sizeof v2, "%s", x239_datum(got));
		r("a=%s ab=%s", v1, v2);
		dbm_close(d);
		return;
	case 6:
		d = dbm_open("t6", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		for (j = 0; j < 6; j++) {
			snprintf(keys[j], sizeof keys[j], "k%d", j);
			dbm_store(d, x239_k(keys[j]), x239_k("v"),
			    DBM_INSERT);
		}
		dbm_delete(d, x239_k("k2"));
		dbm_store(d, x239_k("k4"), x239_k("v2"), DBM_REPLACE);
		m = 0;
		for (k = dbm_firstkey(d); k.dptr != NULL; k = dbm_nextkey(d)) {
			int jj = k.dsize < 15 ? k.dsize : 15;

			if (m >= 8)
				continue;
			memcpy(gotk[m], k.dptr, (size_t)jj);
			gotk[m][jj] = 0;
			sorted[m] = gotk[m];
			m++;
		}
		qsort(sorted, (size_t)m, sizeof sorted[0], x239_cmpstr);
		r("n=%d", m);
		for (j = 0; j < m; j++)
			r(" %s", sorted[j]);
		dbm_close(d);
		return;
	default:
		d = dbm_open("t7", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		for (j = 0; j < 100; j++) {
			snprintf(keys[0], sizeof keys[0], "key%03d", j);
			dbm_store(d, x239_k(keys[0]), x239_k("v"),
			    DBM_INSERT);
		}
		m = 0;
		for (k = dbm_firstkey(d); k.dptr != NULL; k = dbm_nextkey(d))
			m++;
		r("all=%d", m);
		for (j = 0; j < 100; j += 2) {
			snprintf(keys[0], sizeof keys[0], "key%03d", j);
			dbm_delete(d, x239_k(keys[0]));
		}
		m = 0;
		for (k = dbm_firstkey(d); k.dptr != NULL; k = dbm_nextkey(d))
			m++;
		got = dbm_fetch(d, x239_k("key099"));
		snprintf(v1, sizeof v1, "%s", x239_datum(got));
		r(" half=%d k099=%s", m, v1);
		dbm_close(d);
		return;
	}
}

/* ---------------- regex 13 ---------------- */

static void
x249_regex13(int i)
{
	regex_t re;
	regmatch_t m[4];
	char b[160];
	int rc, x;

	memset(&re, 0, sizeof re);
	memset(m, 0, sizeof m);
	switch (i) {
	case 0:
		rc = regcomp(&re, "a{2,3}", REG_EXTENDED);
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
		rc = regcomp(&re, "\\(a\\)\\(b\\)\\2\\1", 0);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "abba", 1, m, 0);
		r(" abba=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		x = regexec(&re, "abab", 1, m, 0);
		r(" abab=%d", x);
		regfree(&re);
		return;
	case 2:
		rc = regcomp(&re, "^b$", REG_NEWLINE);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "a\nb\nc", 1, m, 0);
		r(" nl=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		rc = regcomp(&re, "a.c", REG_NEWLINE);
		r(" comp2=%d", rc);
		x = regexec(&re, "a\nc", 1, m, 0);
		r(" dot=%d", x);
		x = regexec(&re, "abc", 1, m, 0);
		r(" dot2=%d", x);
		regfree(&re);
		return;
	case 3:
		rc = regcomp(&re, "ABC", REG_ICASE);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "xxabcxx", 1, m, 0);
		r(" m=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 4:
		rc = regcomp(&re, "^a", 0);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "ab", 1, m, 0);
		r(" bol=%d", x);
		x = regexec(&re, "ab", 1, m, REG_NOTBOL);
		r(" notbol=%d", x);
		regfree(&re);
		return;
	case 5:
		rc = regcomp(&re, "b$", 0);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "ab", 1, m, 0);
		r(" eol=%d", x);
		x = regexec(&re, "ab", 1, m, REG_NOTEOL);
		r(" noteol=%d", x);
		regfree(&re);
		return;
	case 6: {
		static const char buf[] = "xxab\0cd";

		rc = regcomp(&re, "cd", 0);
		r("comp=%d", rc);
		if (rc)
			return;
		m[0].rm_so = 4;
		m[0].rm_eo = 7;
		x = regexec(&re, buf, 1, m, REG_STARTEND);
		r(" se=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		m[0].rm_so = 0;
		m[0].rm_eo = 4;
		x = regexec(&re, buf, 1, m, REG_STARTEND);
		r(" pre=%d", x);
		regfree(&re);
		return;
	}
	case 7:
		rc = regcomp(&re, "abc", REG_NOSUB);
		r("comp=%d", rc);
		if (rc)
			return;
		r(" ns=%d nomatch=%d", regexec(&re, "xxabc", 0, NULL, 0),
		    regexec(&re, "xx", 0, NULL, 0));
		regfree(&re);
		return;
	case 8:
		rc = regcomp(&re, "[[:digit:]]+", REG_EXTENDED);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "ab123cd", 1, m, 0);
		r(" d=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		rc = regcomp(&re, "[^a-c]", 0);
		r(" comp2=%d", rc);
		x = regexec(&re, "abcz", 1, m, 0);
		r(" neg=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 9:
		rc = regcomp(&re, "[[:<:]]cat[[:>:]]", 0);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "a cat.", 1, m, 0);
		r(" w=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		x = regexec(&re, "scatter", 1, m, 0);
		r(" scat=%d", x);
		regfree(&re);
		return;
	case 10:
		rc = regcomp(&re, "\\(", 0);
		r("comp=%d", rc);
		if (rc) {
			memset(b, 0, sizeof b);
			regerror(rc, &re, b, sizeof b);
			r(" msg=%d %s", b[0] != 0, esc(b));
		}
		return;
	case 11:
		rc = regcomp(&re, "", 0);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "abc", 1, m, 0);
		r(" m=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	default:
		rc = regcomp(&re, "^(foo|bar)$", REG_EXTENDED);
		r("comp=%d", rc);
		if (rc)
			return;
		x = regexec(&re, "bar", 1, m, 0);
		r(" bar=%d %d-%d", x, (int)m[0].rm_so, (int)m[0].rm_eo);
		x = regexec(&re, "baz", 1, m, 0);
		r(" baz=%d", x);
		regfree(&re);
		return;
	}
}

/* ---------------- registration ---------------- */

static void
c249_register(void)
{
	int i;

	c239_register();
	for (i = 0; i < 12; i++)
		addf("stdio13", i, x249_stdio13);
	for (i = 0; i < 11; i++)
		addf("string6", i, x249_string6);
	for (i = 0; i < 11; i++)
		addf("wchar7", i, x249_wchar7);
	for (i = 0; i < 11; i++)
		addf("locale13", i, x249_locale13);
	for (i = 0; i < 11; i++)
		addf("glob12", i, x249_glob12);
	for (i = 0; i < 11; i++)
		addf("time6", i, x249_time6);
	for (i = 0; i < 11; i++)
		addf("scanf7", i, x249_scanf7);
	for (i = 0; i < 8; i++)
		addf("ndbm2", i, x249_ndbm2);
	for (i = 0; i < 13; i++)
		addf("regex13", i, x249_regex13);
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
		fprintf(stderr, "C249: cannot create work dir\n");
		return 2;
	}
	c249_register();

	if (!check) {
		const char *only = getenv("C249_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c249.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C249: cannot open golden %s\n", argv[2]);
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

				snprintf(key, sizeof key, "c249.%s",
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
					printf("C249-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C249-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C249-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C249-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
