/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C230 extension 1: fresh libsystem_c corners appended to C230-survey.c.
 * Families here are not pinned by C216/C223.
 */
#include <asl.h>
#include <fenv.h>
#include <fnmatch.h>

/* ---------------- stdio streams 10 ---------------- */

static void
x230_stdio10(int i)
{
	char buf[128];
	FILE *f;
	size_t n;
	int c, fd, rc;

	if (!mkcase()) { r("mkcase failed"); return; }
	switch (i) {
	case 0:
		touch("e0");
		errno = 0;
		f = fopen("e0", "x");
		r("f=%d errno_ee=%d", f != NULL, f == NULL && errno == EEXIST);
		if (f) fclose(f);
		return;
	case 1:
		errno = 0;
		f = fopen("n1", "wx");
		r("f=%d exists=%d", f != NULL, access("n1", F_OK) == 0);
		if (f) fclose(f);
		return;
	case 2:
		f = fopen("a2", "a+");
		if (!f) { r("open failed"); return; }
		fputs("abc", f);
		rewind(f);
		n = fread(buf, 1, sizeof buf - 1, f);
		buf[n] = 0;
		r("n=%zu s=%s", n, esc(buf));
		fclose(f);
		return;
	case 3:
		f = fopen("t3", "w");
		if (!f) { r("open failed"); return; }
		fputs("hello", f);
		f = freopen("t3", "w", f);
		if (f) { fputs("x", f); fclose(f); }
		f = fopen("t3", "r");
		n = f ? fread(buf, 1, sizeof buf - 1, f) : 0;
		buf[n] = 0;
		r("n=%zu s=%s", n, esc(buf));
		if (f) fclose(f);
		return;
	case 4:
		fd = open("fd4", O_RDWR | O_CREAT | O_TRUNC, 0644);
		if (fd < 0) { r("open failed"); return; }
		f = fdopen(fd, "r+");
		if (!f) { r("fdopen failed"); close(fd); return; }
		fputs("hi", f);
		fflush(f);
		r("pos=%ld", ftell(f));
		fseek(f, 0, SEEK_SET);
		n = fread(buf, 1, 8, f);
		buf[n] = 0;
		r(" n=%zu s=%s", n, esc(buf));
		fclose(f);
		return;
	case 5:
		f = fopen("vb5", "w+");
		if (!f) { r("open failed"); return; }
		rc = setvbuf(f, NULL, _IONBF, 0);
		fputs("abc", f);
		r("set=%d tell=%ld", rc, ftell(f));
		fclose(f);
		return;
	case 6:
		f = fopen("p6", "w");
		if (f) { fputs("abc", f); fclose(f); }
		f = fopen("p6", "r");
		if (!f) { r("open failed"); return; }
		n = fread(buf, 1, 10, f);
		r("n=%zu eof=%d err=%d", n, feof(f) != 0, ferror(f) != 0);
		fclose(f);
		return;
	case 7:
		f = fopen("u7", "w+");
		if (!f) { r("open failed"); return; }
		fputs("abc", f);
		rewind(f);
		c = fgetc(f);
		ungetc('z', f);
		ungetc('y', f);
		r("c=%c back=%c%c", c, fgetc(f), fgetc(f));
		fclose(f);
		return;
	case 8:
		f = fopen("u8", "w+");
		if (!f) { r("open failed"); return; }
		errno = 0;
		c = ungetc(EOF, f);
		r("c_eof=%d errno=%d", c == EOF, errno);
		fclose(f);
		return;
	case 9: {
		fpos_t pos;

		f = fopen("p9", "w+");
		if (!f) { r("open failed"); return; }
		fputs("abcdef", f);
		fgetpos(f, &pos);
		fputs("XY", f);
		fsetpos(f, &pos);
		c = fgetc(f);
		r("c=%c tell=%ld", c, ftell(f));
		fclose(f);
		return;
	}
	case 10:
		f = tmpfile();
		if (!f) { r("tmpfile failed"); return; }
		fputs("tmp", f);
		rewind(f);
		n = fread(buf, 1, 8, f);
		buf[n] = 0;
		r("n=%zu s=%s", n, esc(buf));
		fclose(f);
		return;
	case 11:
		f = fopen("s11", "w+");
		if (!f) { r("open failed"); return; }
		fputs("0123456789", f);
		fseeko(f, -3, SEEK_END);
		r("tell=%lld c=%c", (long long)ftello(f), fgetc(f));
		fclose(f);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- printf corners 9 ---------------- */

static void
x230_pf9(int i)
{
	char buf[256], nul[16];
	int n, pos;

	switch (i) {
	case 0:
		n = snprintf(buf, sizeof buf, "%#o|%#x|%#X", 0, 0, 0);
		r("n=%d s=%s", n, escb(buf, n > 0 ? (size_t)n : 0));
		return;
	case 1:
		n = snprintf(buf, sizeof buf, "% d|%+d|% d", 42, 42, -42);
		r("n=%d s=%s", n, escb(buf, n > 0 ? (size_t)n : 0));
		return;
	case 2:
		n = snprintf(buf, sizeof buf, "%05.2f|%-5d|", 3.14159, 7);
		r("n=%d s=%s", n, escb(buf, n > 0 ? (size_t)n : 0));
		return;
	case 3:
		n = snprintf(buf, sizeof buf, "%.0d|%.0x|", 0, 0);
		r("n=%d s=%s", n, escb(buf, n > 0 ? (size_t)n : 0));
		return;
	case 4:
		n = snprintf(buf, sizeof buf, "%hhd|%hd|%hhu", 130, 70000, -1);
		r("n=%d s=%s", n, escb(buf, n > 0 ? (size_t)n : 0));
		return;
	case 5:
		n = snprintf(buf, sizeof buf, "%jd|%zu|%td", (intmax_t)INTMAX_MIN,
		    (size_t)SIZE_MAX, (ptrdiff_t)-3);
		r("n=%d s=%s", n, escb(buf, n > 0 ? (size_t)n : 0));
		return;
	case 6: {
		void *p = NULL;

		n = snprintf(buf, sizeof buf, "%p", p);
		r("n=%d s=%s", n, escb(buf, n > 0 ? (size_t)n : 0));
		return;
	}
	case 7:
		n = snprintf(buf, sizeof buf, "%.3s|%.0s|", "abcdef", "xyz");
		r("n=%d s=%s", n, escb(buf, n > 0 ? (size_t)n : 0));
		return;
	case 8:
		n = snprintf(buf, sizeof buf, "%*d|%*s|", -5, 42, 4, "ab");
		r("n=%d s=%s", n, escb(buf, n > 0 ? (size_t)n : 0));
		return;
	case 9:
		n = snprintf(buf, sizeof buf, "%.*f", -1, 2.5);
		r("n=%d s=%s", n, escb(buf, n > 0 ? (size_t)n : 0));
		return;
	case 10:
		memset(nul, 'Q', sizeof nul);
		n = snprintf(nul, sizeof nul, "a%cb", 0);
		r("n=%d s=%s", n, escb(nul, (size_t)n + 1));
		return;
	case 11:
		n = snprintf(buf, sizeof buf, "%ls|%lc|", L"ab", (wint_t)L'Z');
		r("n=%d s=%s", n, escb(buf, n > 0 ? (size_t)n : 0));
		return;
	case 12:
		pos = -1;
		n = snprintf(buf, sizeof buf, "abc%nX", &pos);
		r("n=%d pos=%d s=%s", n, pos, escb(buf, n > 0 ? (size_t)n : 0));
		return;
	case 13:
		n = snprintf(buf, sizeof buf, "%#.3g|%.17g|%o|%u", 1.0, 0.1,
		    UINT_MAX, UINT_MAX);
		r("n=%d s=%s", n, escb(buf, n > 0 ? (size_t)n : 0));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- string conversions 10 ---------------- */

static void
x230_sc10(int i)
{
	char *end;
	long l;
	unsigned long ul;
	long long ll;
	unsigned long long ull;
	double d;
	float fl;
	intmax_t im;
	uintmax_t um;

	switch (i) {
	case 0:
		l = strtol("1011", NULL, 2);
		r("v=%ld", l);
		return;
	case 1:
		l = strtol("z", NULL, 36);
		r("v=%ld", l);
		return;
	case 2:
		errno = 0;
		l = strtol("99999999999999999999999", &end, 10);
		r("v=%ld er=%d end=%s", l, errno == ERANGE, esc(end));
		return;
	case 3:
		ul = strtoul("-1", NULL, 10);
		r("v=%lu", ul);
		return;
	case 4:
		errno = 0;
		ll = strtoll("-9223372036854775809", NULL, 10);
		r("ll=%lld er=%d", ll, errno == ERANGE);
		ull = strtoull("18446744073709551615", NULL, 10);
		r(" ull=%llu", ull);
		return;
	case 5:
		d = strtod("0x1p4", NULL);
		r("v=%g", d);
		return;
	case 6:
		d = strtod("inf", NULL);
		fl = strtof("nan", NULL);
		r("inf=%d nan=%d", isinf(d) != 0, isnan(fl) != 0);
		return;
	case 7:
		errno = 0;
		d = strtod("1e999", NULL);
		r("inf=%d er=%d", isinf(d) != 0, errno == ERANGE);
		return;
	case 8:
		fl = strtof("1.5", NULL);
		r("v=%.9g", (double)fl);
		return;
	case 9:
		im = strtoimax("-12", NULL, 10);
		um = strtoumax("12", NULL, 10);
		r("im=%lld um=%llu", (long long)im, (unsigned long long)um);
		return;
	case 10:
		(void)strtol("  12abc", &end, 10);
		r("off=%ld", (long)(end - "  12abc"));
		return;
	case 11:
		r("atoi=%d atol=%ld", atoi("abc"), atol("  -5x"));
		return;
	case 12:
		errno = 0;
		d = strtod("1e-400", NULL);
		r("v=%g er=%d zero=%d", d, errno == ERANGE, d == 0.0);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- multibyte 9 ---------------- */

static void
x230_mb9(int i)
{
	mbstate_t st;
	wchar_t wc;
	char buf[16];
	size_t n;
	int k;

	memset(&st, 0, sizeof st);
	memset(buf, 0, sizeof buf);
	switch (i) {
	case 0:
		r("a=%d reset=%d", mblen("a", MB_CUR_MAX), mblen(NULL, 0));
		return;
	case 1:
		r("reset=%d", mbtowc(NULL, NULL, 0));
		return;
	case 2:
		r("reset=%d", wctomb(NULL, 0));
		return;
	case 3:
		n = mbstowcs(NULL, "abc", 0);
		r("n=%zu", n);
		return;
	case 4:
		n = wcstombs(buf, L"abc", sizeof buf);
		r("n=%zu s=%s", n, esc(buf));
		return;
	case 5:
		r("init=%d", mbsinit(&st) != 0);
		return;
	case 6:
		n = mbrtowc(&wc, "\xc3", 1, &st);
		r("a=%lld init=%d", (long long)(ssize_t)n, mbsinit(&st) != 0);
		return;
	case 7:
		n = mbrlen("a", 1, NULL);
		r("n=%lld", (long long)(ssize_t)n);
		return;
	case 8:
		n = mbrtowc(&wc, "\xc3", 1, &st);
		errno = 0;
		k = mbrtowc(&wc, "a", 1, &st);
		r("a=%lld b=%d er=%d", (long long)(ssize_t)n, k, errno == EILSEQ);
		return;
	case 9:
		errno = 0;
		n = wcrtomb(buf, (wchar_t)0xd800, &st);
		r("ret=%lld er=%d", (long long)(ssize_t)n, errno == EILSEQ);
		return;
	case 10:
		r("b0=%d beof=%d", btowc(0) == 0, btowc(EOF) == WEOF);
		return;
	case 11:
		r("weof=%d a=%d", wctob(WEOF) == EOF, wctob(L'A') == 'A');
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- locale 9 ---------------- */

static void
x230_loc9(int i)
{
	struct lconv *lc;
	const char *p;
	locale_t nl, dup;

	switch (i) {
	case 0:
		p = setlocale(LC_ALL, "C");
		r("p=%d s=%s", p != NULL, esc(p));
		return;
	case 1:
		(void)setlocale(LC_ALL, "C");
		lc = localeconv();
		r("dp=%s ts=%s gr=%s", esc(lc->decimal_point),
		    esc(lc->thousands_sep), esc(lc->grouping));
		return;
	case 2:
		(void)setlocale(LC_ALL, "C");
		r("codeset=%s", esc(nl_langinfo(CODESET)));
		return;
	case 3:
		(void)setlocale(LC_ALL, "C");
		r("radix=%s thou=%s", esc(nl_langinfo(RADIXCHAR)),
		    esc(nl_langinfo(THOUSEP)));
		return;
	case 4:
		(void)setlocale(LC_ALL, "C");
		r("dtfmt_nonempty=%d", nl_langinfo(D_T_FMT)[0] != 0);
		return;
	case 5:
		(void)setlocale(LC_ALL, "C");
		r("mbmax=%d", MB_CUR_MAX == 1);
		return;
	case 6:
		(void)setlocale(LC_ALL, "C");
		p = setlocale(LC_ALL, NULL);
		r("p=%d s=%s", p != NULL, esc(p));
		return;
	case 7:
		p = setlocale(LC_ALL, "no-such-locale-c230");
		r("null=%d", p == NULL);
		return;
	case 8:
		p = setlocale(LC_NUMERIC, "C");
		r("p=%d", p != NULL);
		(void)setlocale(LC_ALL, "C");
		return;
	case 9:
		nl = newlocale(LC_ALL_MASK, "C", (locale_t)0);
		dup = nl ? duplocale(nl) : (locale_t)0;
		r("nl=%d dup=%d", nl != (locale_t)0, dup != (locale_t)0);
		if (dup) freelocale(dup);
		if (nl) freelocale(nl);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- iconv 10 ---------------- */

static void
x230_iconv10(int i)
{
	const char *to = "UTF-8", *from = "UTF-8", *in = "abc";
	char out[32], *ip, *op;
	size_t il = 3, ol, ret;
	iconv_t cd;
	int e;

	memset(out, 0, sizeof out);
	op = out;
	ol = sizeof out - 1;
	switch (i) {
	case 0:
		il = 3;
		ol = 2;
		break;
	case 1:
		in = "\xff";
		il = 1;
		break;
	case 2:
		in = "\xc3";
		il = 1;
		break;
	case 3:
		to = "UTF-16LE";
		in = "hi";
		il = 2;
		break;
	case 4:
		to = "US-ASCII//IGNORE";
		in = "a\xffz";
		il = 3;
		break;
	case 5:
		to = "US-ASCII//TRANSLIT";
		from = "ISO-8859-1";
		in = "\xe9";
		il = 1;
		break;
	case 6:
		from = "UTF-16LE";
		in = "A\x00\xe9\x00";
		il = 4;
		break;
	case 7:
		to = "UTF-16";
		in = "A";
		il = 1;
		break;
	case 8:
		in = "";
		il = 0;
		break;
	case 9:
		to = "NO-SUCH-ENC";
		break;
	default: r("nocase"); return;
	}
	errno = 0;
	cd = iconv_open(to, from);
	if (cd == (iconv_t)-1) {
		r("open_fail er=%d einval=%d", errno, errno == EINVAL);
		return;
	}
	ip = (char *)in;
	ret = iconv(cd, &ip, &il, &op, &ol);
	e = errno;
	r("ret=%lld er=%d il=%zu out=", (long long)(ssize_t)ret, e, il);
	r("%s", escb(out, (size_t)(op - out)));
	if (i == 0) {
		op = out;
		ol = sizeof out - 1;
		errno = 0;
		ret = iconv(cd, NULL, NULL, &op, &ol);
		r(" reset=%lld er=%d", (long long)(ssize_t)ret, errno);
	}
	iconv_close(cd);
}

/* ---------------- regex 11 ---------------- */

static void
x230_reg11(int i)
{
	regex_t re;
	regmatch_t m[4];
	char eb[64];
	const char *pat = "", *str = "";
	int flags = 0, rc, k;

	memset(m, 0, sizeof m);
	eb[0] = 0;
	switch (i) {
	case 0: pat = "HELLO"; str = "hello"; flags = REG_ICASE; break;
	case 1: pat = "^b$"; str = "a\nb\nc"; flags = REG_NEWLINE; break;
	case 2: pat = "^abc"; str = "abc"; flags = REG_NOTBOL; break;
	case 3: pat = "abc$"; str = "abc"; flags = REG_NOTEOL; break;
	case 4: pat = "\\(ab\\)\\1"; str = "abab"; break;
	case 5: pat = "a|ab"; str = "ab"; break;
	case 6: pat = "a\\{2,3\\}"; str = "aaaa"; break;
	case 7: pat = "[[:<:]]cat[[:>:]]"; str = "a cat b"; break;
	case 8: pat = "a+"; str = "aaab"; flags = REG_EXTENDED; break;
	case 9:
		rc = regcomp(&re, "abc", REG_EXTENDED);
		k = regerror(REG_NOMATCH, &re, eb, sizeof eb);
		r("rc=%d errn=%d nonempty=%d", rc, k, eb[0] != 0);
		regfree(&re);
		return;
	case 10: pat = "abc"; str = "abc"; break;
	case 11:
		pat = "abc"; str = "xxabcxx"; flags = REG_STARTEND;
		m[0].rm_so = 2; m[0].rm_eo = 7;
		break;
	case 12: pat = ""; str = "abc"; break;
	case 13: pat = "."; str = "\n"; flags = REG_NEWLINE; break;
	default: r("nocase"); return;
	}
	rc = regcomp(&re, pat, flags);
	if (rc != 0) {
		(void)regerror(rc, &re, eb, sizeof eb);
		r("comp_fail rc=%d err=%s", rc, esc(eb));
		return;
	}
	k = regexec(&re, str, i == 10 ? 0 : 4, i == 10 ? NULL : m, 0);
	if (k != 0) {
		(void)regerror(k, &re, eb, sizeof eb);
		r("exec=%d nomatch=%d err=%s", k, k == REG_NOMATCH, esc(eb));
		regfree(&re);
		return;
	}
	r("exec=0 so=%ld eo=%ld", (long)m[0].rm_so, (long)m[0].rm_eo);
	if (i == 4)
		r(" sub=%ld,%ld", (long)m[1].rm_so, (long)m[1].rm_eo);
	regfree(&re);
}

/* ---------------- glob 9 ---------------- */

static const char *
x230_globs(glob_t *g)
{
	static char b[1024];
	size_t o = 0, j;

	for (j = 0; j < g->gl_pathc && o < 900; j++)
		o += (size_t)snprintf(b + o, sizeof b - o, "%s%s",
		    j ? " " : "", esc(g->gl_pathv[j]));
	b[o] = 0;
	return b;
}

static void
x230_glob9(int i)
{
	glob_t g;
	int rc;

	if (!mkcase()) { r("mkcase failed"); return; }
	touch("a1"); touch("a2"); touch("b1"); touch("esc*"); touch(".hid");
	mkdir("dir", 0755); touch("dir/x");
	memset(&g, 0, sizeof g);
	switch (i) {
	case 0:
		rc = glob("a*", 0, NULL, &g);
		r("rc=%d n=%zu s=%s", rc, g.gl_pathc, x230_globs(&g));
		break;
	case 1:
		rc = glob("a*", 0, NULL, &g);
		rc = glob("b*", GLOB_APPEND, NULL, &g);
		r("rc=%d n=%zu s=%s", rc, g.gl_pathc, x230_globs(&g));
		break;
	case 2:
		g.gl_offs = 2;
		rc = glob("a*", GLOB_DOOFFS, NULL, &g);
		r("rc=%d n=%zu p0null=%d p1null=%d s=%s", rc, g.gl_pathc,
		    g.gl_pathv[0] == NULL, g.gl_pathv[1] == NULL, x230_globs(&g));
		break;
	case 3:
		rc = glob("{a1,b1}", GLOB_BRACE, NULL, &g);
		r("rc=%d n=%zu s=%s", rc, g.gl_pathc, x230_globs(&g));
		break;
	case 4:
		rc = glob("zzz*", 0, NULL, &g);
		r("rc=%d nomatch=%d", rc, rc == GLOB_NOMATCH);
		break;
	case 5:
		rc = glob("d*", GLOB_MARK, NULL, &g);
		r("rc=%d s=%s", rc, x230_globs(&g));
		break;
	case 6:
		rc = glob("a[12]", 0, NULL, &g);
		r("rc=%d n=%zu s=%s", rc, g.gl_pathc, x230_globs(&g));
		break;
	case 7:
		rc = glob("", 0, NULL, &g);
		r("rc=%d nomatch=%d", rc, rc == GLOB_NOMATCH);
		break;
	case 8:
		rc = glob("~", GLOB_TILDE, NULL, &g);
		r("rc=%d n=%zu s=%s", rc, g.gl_pathc, x230_globs(&g));
		break;
	case 9:
		rc = glob("a*", 0, NULL, &g);
		globfree(&g);
		r("rc=%d freed", rc);
		break;
	default: r("nocase"); return;
	}
	globfree(&g);
}

/* ---------------- fnmatch 6 ---------------- */

static void
x230_fnm6(int i)
{
	const char *pat, *s;
	int flags = 0, rc;

	switch (i) {
	case 0: pat = "a/b"; s = "a/b/c"; flags = FNM_LEADING_DIR; break;
	case 1: pat = "ABC"; s = "abc"; flags = FNM_CASEFOLD; break;
	case 2: pat = ".*"; s = ".x"; break;
	case 3: pat = ".*"; s = ".x"; flags = FNM_PERIOD; break;
	case 4: pat = "a\\b"; s = "a\\b"; flags = FNM_NOESCAPE; break;
	case 5: pat = "[!a]"; s = "b"; break;
	case 6: pat = "a*b"; s = "a/b"; break;
	case 7: pat = "a?b"; s = "a/b"; flags = FNM_PATHNAME; break;
	case 8: pat = ""; s = ""; break;
	case 9: pat = "a\\*"; s = "a*"; break;
	default: r("nocase"); return;
	}
	rc = fnmatch(pat, s, flags);
	r("rc=%d match=%d", rc, rc == 0);
}
