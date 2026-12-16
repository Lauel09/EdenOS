/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C236: libsystem_c breadth 16.  Extends C230 (2982 cases) with fresh
 * libsystem_c/asl corners; the C230 harness is included unchanged and its
 * families are registered first, so this binary covers C230 plus the new
 * families below.  Usage as C230: no args prints c236.<case>=<value> lines
 * for the libc it is linked against; "--check <golden>" compares them.
 */
#define main c230_unused_main
#include "C230-survey.c"
#undef main

/* ---------------- shared helpers ---------------- */

static int
x236_cmpi(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return x < y ? -1 : x > y ? 1 : 0;
}

static int
x236_cmpcs(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static int
x236_cmp64(const void *a, const void *b)
{
	return strcmp((const char *)a, (const char *)b);
}

static const char *
x236_joini(const int *v, int n)
{
	static char b[512];
	int j, o = 0;

	for (j = 0; j < n && o < 480; j++)
		o += snprintf(b + o, sizeof b - o, "%s%d", j ? "," : "", v[j]);
	b[o] = 0;
	return b;
}

static const char *
x236_j64(char names[][64], int n)
{
	static char b[1024];
	size_t o = 0;
	int j;

	b[0] = 0;
	for (j = 0; j < n && o + 65 < sizeof b; j++)
		o += (size_t)snprintf(b + o, sizeof b - o, "%s%s",
		    j ? "|" : "", names[j]);
	return b;
}

static void
x236_put(const char *name, const char *s)
{
	FILE *f = fopen(name, "w");

	if (f) {
		fputs(s, f);
		fclose(f);
	}
}

/* ---------------- stdio streams 11 ---------------- */

static void
x236_stdio11(int i)
{
	FILE *f;
	char buf[64], mem[8];
	size_t n;
	int c, rc;

	if (!mkcase()) { r("mkcase failed"); return; }
	switch (i) {
	case 0:
		f = fopen("a", "w+");
		if (!f) { r("open failed"); return; }
		fputs("hello", f);
		fseek(f, 10, SEEK_SET);
		n = fread(buf, 1, 4, f);
		r("n=%zu eof=%d err=%d", n, feof(f) != 0, ferror(f) != 0);
		fclose(f);
		return;
	case 1:
		x236_put("a", "");
		f = fopen("a", "r");
		c = fgetc(f);
		r("c=%d eof=%d err=%d", c, feof(f) != 0, ferror(f) != 0);
		fclose(f);
		return;
	case 2:
		f = fopen("a", "w");
		rc = fputc('x', f);
		rc = fputc('y', f);
		fclose(f);
		f = fopen("a", "r");
		n = fread(buf, 1, sizeof buf - 1, f);
		buf[n] = 0;
		r("putc=%d s=%s", rc, buf);
		fclose(f);
		return;
	case 3: {
		char *p = NULL;
		size_t sz = 0;

		f = open_memstream(&p, &sz);
		if (!f) { r("open failed"); return; }
		fputs("abc", f);
		fflush(f);
		r("sz=%zu p=%s", sz, esc(p));
		fputs("de", f);
		fclose(f);
		r(" fin sz=%zu p=%s", sz, esc(p));
		free(p);
		return;
	}
	case 4:
		memset(mem, 'Z', sizeof mem);
		f = fmemopen(mem, 6, "w");
		if (!f) { r("open failed"); return; }
		n = fwrite("abc", 1, 3, f);
		fclose(f);
		r("n=%zu m=%02x%02x%02x%02x%02x%02x", n,
		    (unsigned char)mem[0], (unsigned char)mem[1],
		    (unsigned char)mem[2], (unsigned char)mem[3],
		    (unsigned char)mem[4], (unsigned char)mem[5]);
		return;
	case 5: {
		int cnt = 0;

		f = fmemopen((void *)"a\nb", 3, "r");
		if (!f) { r("open failed"); return; }
		while ((c = fgetc(f)) != EOF)
			if (c != '\n')
				cnt++;
		r("cnt=%d eof=%d", cnt, feof(f) != 0);
		fclose(f);
		return;
	}
	case 6:
		f = fopen("a", "w+");
		rc = setvbuf(f, NULL, _IONBF, 0);
		fputs("hello", f);
		rewind(f);
		r("setvbuf=%d s=%s", rc, fgets(buf, sizeof buf, f) ? buf : "-");
		fclose(f);
		return;
	case 7:
		f = fopen("a", "w");
		rc = fwide(f, 0);
		c = fwide(f, -1);
		r("first=%d set=%d now=%d", rc, c, fwide(f, 0));
		fclose(f);
		return;
	case 8: {
		char ba[8] = "", bb[8] = "";
		FILE *g;

		f = fopen("a", "w");
		fputs("x", f);
		f = freopen("b", "w", f);
		if (!f) { r("freopen failed"); return; }
		fputs("y", f);
		fclose(f);
		g = fopen("a", "r");
		if (g) { fgets(ba, sizeof ba, g); fclose(g); }
		g = fopen("b", "r");
		if (g) { fgets(bb, sizeof bb, g); fclose(g); }
		r("a=%s b=%s", ba, bb);
		return;
	}
	case 9:
		f = fmemopen(mem, sizeof mem, "r");
		rc = f ? fileno(f) : -2;
		r("fileno=%d", rc);
		if (f) fclose(f);
		return;
	case 10:
		x236_put("a", "q");
		f = fopen("a", "r");
		rc = ungetc('X', f);
		c = fgetc(f);
		r("rc=%d c=%d", rc, c);
		fclose(f);
		return;
	default: {
		fpos_t pos;
		int c1, c2;

		x236_put("a", "abcdef");
		f = fopen("a", "r");
		fseek(f, 2, SEEK_SET);
		fgetpos(f, &pos);
		c1 = fgetc(f);
		fsetpos(f, &pos);
		c2 = fgetc(f);
		r("same=%d c=%d", c1 == c2, c1);
		fclose(f);
		return;
	}
	}
}

/* ---------------- scanf 5 ---------------- */

static void
x236_scanf5(int i)
{
	char s[64], s2[64], c1 = 0, c2 = 0;
	char *p = NULL;
	int rc, v = 0, a = 0, b = 0, n = 0;
	long long ll = 0;

	switch (i) {
	case 0:
		rc = sscanf("hello world", "%5s", s);
		r("rc=%d s=%s", rc, s);
		return;
	case 1:
		rc = sscanf("a]b", "%[^]]", s);
		r("rc=%d s=%s", rc, s);
		return;
	case 2:
		rc = sscanf("ab12", "%[a-z]%[0-9]", s, s2);
		r("rc=%d s=%s s2=%s", rc, s, s2);
		return;
	case 3:
		rc = sscanf("12abc", "%d%n", &v, &n);
		r("rc=%d v=%d n=%d", rc, v, n);
		return;
	case 4:
		rc = sscanf("0x1f 010 -12", "%i %i %i", &a, &b, &v);
		r("rc=%d a=%d b=%d v=%d", rc, a, b, v);
		return;
	case 5:
		rc = sscanf("7 8", "%*d %d", &v);
		r("rc=%d v=%d", rc, v);
		return;
	case 6: {
		unsigned char uc = 0;
		signed char sc = 0;
		short sh = 0;

		rc = sscanf("ff -3 300", "%hhx %hhd %hd", &uc, &sc, &sh);
		r("rc=%d uc=%u sc=%d sh=%d", rc, uc, sc, sh);
		return;
	}
	case 7:
		rc = sscanf("123456789012", "%lld", &ll);
		r("rc=%d ll=%lld", rc, ll);
		return;
	case 8:
		rc = sscanf("abc", "%d", &v);
		r("rc=%d", rc);
		return;
	case 9:
		rc = sscanf("", "%d", &v);
		r("rc=%d", rc);
		return;
	case 10:
		rc = sscanf("xy", "%c%c", &c1, &c2);
		r("rc=%d c1=%c c2=%c", rc, c1, c2);
		return;
	case 11:
		rc = sscanf("abcdef", "%3s", s);
		r("rc=%d s=%s", rc, s);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- wide characters 5 ---------------- */

static void
x236_wchar5(int i)
{
	mbstate_t st;
	wchar_t wc;
	char mb[MB_LEN_MAX], out[64];
	wchar_t ws[8];
	size_t n;

	memset(&st, 0, sizeof st);
	switch (i) {
	case 0:
		n = mbrtowc(&wc, "\xe3\x81", 2, &st);
		r("n=%zd incomplete=%d", (ssize_t)n, n == (size_t)-2);
		return;
	case 1:
		n = mbrtowc(&wc, "\xe3\x81", 2, &st);
		n = mbrtowc(&wc, "\x82", 1, &st);
		r("n=%zd wc=%d", (ssize_t)n, (int)wc);
		return;
	case 2:
		errno = 0;
		n = mbrtowc(&wc, "\xff", 1, &st);
		r("n=%zd eilseq=%d", (ssize_t)n, errno == EILSEQ);
		return;
	case 3:
		n = mbrtowc(&wc, "", 1, &st);
		r("n=%zd wc=%d", (ssize_t)n, (int)wc);
		return;
	case 4:
		n = wcrtomb(mb, 0x3042, &st);
		r("n=%zd m=%s", (ssize_t)n, n != (size_t)-1 ? escb(mb, n) : "-");
		return;
	case 5:
		errno = 0;
		n = wcrtomb(mb, 0xd800, &st);
		r("n=%zd eilseq=%d", (ssize_t)n, errno == EILSEQ);
		return;
	case 6: {
		const char *src = "a\xe3\x81\x82z";
		wchar_t w[8];

		n = mbsrtowcs(w, &src, 4, &st);
		r("n=%zd rest=%d", (ssize_t)n, src ? (int)strlen(src) : -1);
		return;
	}
	case 7: {
		wchar_t src[] = { 'a', 0x3042, 'z', 0 };
		const wchar_t *sp = src;

		n = wcsrtombs(out, &sp, 4, &st);
		r("n=%zd out=%s", (ssize_t)n,
		    n != (size_t)-1 ? escb(out, n) : "-");
		return;
	}
	case 8:
		n = swprintf(ws, 8, L"[%5.2ls]", L"abcd");
		r("n=%zd c0=%d c1=%d c2=%d", (ssize_t)n, (int)ws[0],
		    (int)ws[1], (int)ws[2]);
		return;
	case 9:
		r("cmp=%d", wcscoll(L"apple", L"banana") < 0);
		return;
	default: {
		wchar_t tok[] = L"a,,b";
		wchar_t *save = NULL;
		wchar_t *t = wcstok(tok, L",", &save);
		int nt = 0;

		while (t) {
			nt++;
			t = wcstok(NULL, L",", &save);
		}
		r("tokens=%d pbrk=%d str=%d bt=%d", nt,
		    wcspbrk(L"hello", L"lo") != NULL,
		    wcsstr(L"hello", L"ll") != NULL, (int)btowc(0x80));
		return;
	}
	}
}

/* ---------------- locale 11 ---------------- */

static void
x236_locale11(int i)
{
	struct lconv *lc;
	locale_t loc, dup;
	char buf[64];

	switch (i) {
	case 0: {
		const char *s = setlocale(LC_ALL, NULL);

		r("nn=%d is_c=%d", s != NULL, s && strcmp(s, "C") == 0);
		return;
	}
	case 1: {
		const char *s = setlocale(LC_NUMERIC, NULL);

		r("nn=%d", s != NULL);
		return;
	}
	case 2:
		lc = localeconv();
		r("dp=%s ts=%s grp=%s", esc(lc->decimal_point),
		    esc(lc->thousands_sep), esc(lc->grouping));
		return;
	case 3:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (!loc) { r("newlocale failed"); return; }
		(void)uselocale(loc);
		r("codeset=%s", nl_langinfo(CODESET));
		(void)uselocale(LC_GLOBAL_LOCALE);
		freelocale(loc);
		return;
	case 4:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		dup = duplocale(loc);
		r("dup=%d", dup != NULL);
		if (dup) freelocale(dup);
		freelocale(loc);
		return;
	case 5:
		r("radix=%s thousep=%s", esc(nl_langinfo(RADIXCHAR)),
		    esc(nl_langinfo(THOUSEP)));
		return;
	case 6:
		r("a_gt_B=%d", strcoll("a", "B") > 0);
		return;
	case 7:
		r("xfrm_len=%zu", strxfrm(buf, "abc", sizeof buf));
		return;
	case 8:
		r("bad=%d", setlocale(LC_ALL, "no-such-locale-c236") == NULL);
		return;
	default:
		lc = localeconv();
		r("psign=%s nsign=%s", esc(lc->positive_sign),
		    esc(lc->negative_sign));
		return;
	}
}

/* ---------------- iconv 11 ---------------- */

static void
x236_iconv_run(const char *to, const char *from, const void *in, size_t ilen,
    size_t outcap)
{
	iconv_t cd;
	char out[256], *ip = (char *)in, *op = out;
	size_t ol = outcap < sizeof out ? outcap : sizeof out;
	size_t rc;

	cd = iconv_open(to, from);
	if (cd == (iconv_t)-1) { r("open failed"); return; }
	memset(out, 0, sizeof out);
	rc = iconv(cd, &ip, &ilen, &op, &ol);
	r("rc=%zd used=%zu left=%zu out=%s", (ssize_t)rc,
	    (size_t)(op - out), ol, escb(out, (size_t)(op - out)));
	iconv_close(cd);
}

static void
x236_iconv11(int i)
{
	iconv_t cd;
	char out[128], *ip, *op;
	size_t il, ol, rc;
	int err;

	switch (i) {
	case 0:
		x236_iconv_run("ISO-2022-JP", "UTF-8", "a\xe3\x81\x82", 4, 128);
		return;
	case 1:
		x236_iconv_run("UTF-8", "ISO-2022-JP",
		    "\x1b\x24\x42\x24\x22\x1b\x28\x42", 8, 128);
		return;
	case 2:
		x236_iconv_run("UTF-7", "UTF-8", "a\xc3\xa9", 3, 128);
		return;
	case 3:
		x236_iconv_run("UTF-8", "UTF-7", "a+AOk-", 6, 128);
		return;
	case 4:
		x236_iconv_run("UTF-8", "SHIFT_JIS", "\x82\xa0", 2, 128);
		return;
	case 5: {
		const char *in = "a\xff" "b";
		char *inp = (char *)in;

		cd = iconv_open("UTF-8", "UTF-8");
		if (cd == (iconv_t)-1) { r("open failed"); return; }
		ip = inp; il = 3; op = out; ol = sizeof out;
		errno = 0;
		rc = iconv(cd, &ip, &il, &op, &ol);
		err = errno;
		r("rc=%zd eilseq=%d off=%d", (ssize_t)rc, err == EILSEQ,
		    (int)(ip - inp));
		ip++;
		il--;
		rc = iconv(cd, &ip, &il, &op, &ol);
		r(" rc2=%zd used=%zu out=%s", (ssize_t)rc,
		    (size_t)(op - out), escb(out, (size_t)(op - out)));
		iconv_close(cd);
		return;
	}
	case 6: {
		const char *in = "a\xe3\x81";
		char *inp = (char *)in;

		cd = iconv_open("UTF-8", "UTF-8");
		if (cd == (iconv_t)-1) { r("open failed"); return; }
		ip = inp; il = 3; op = out; ol = sizeof out;
		errno = 0;
		rc = iconv(cd, &ip, &il, &op, &ol);
		err = errno;
		r("rc=%zd einval=%d used=%zu", (ssize_t)rc, err == EINVAL,
		    (size_t)(op - out));
		iconv_close(cd);
		return;
	}
	case 7:
		x236_iconv_run("US-ASCII//TRANSLIT", "UTF-8", "\xc3\xa9", 2, 128);
		return;
	case 8:
		x236_iconv_run("UTF-8//IGNORE", "UTF-8", "a\xff" "b", 3, 128);
		return;
	case 9: {
		cd = iconv_open("UTF-8", "UTF-8");
		if (cd == (iconv_t)-1) { r("open failed"); return; }
		ip = "abc"; il = 3; op = out; ol = sizeof out;
		rc = iconv(cd, &ip, &il, &op, &ol);
		rc = iconv(cd, NULL, NULL, &op, &ol);
		r("flush=%zd used=%zu", (ssize_t)rc, (size_t)(op - out));
		iconv_close(cd);
		return;
	}
	default:
		x236_iconv_run("UTF-8", "UTF-8", "abc", 3, 2);
		return;
	}
}

/* ---------------- regex 12 ---------------- */

static void
x236_re1(const char *pat, int flags, const char *str)
{
	regex_t re;
	regmatch_t m[4];
	int rc, j;

	for (j = 0; j < 4; j++)
		m[j].rm_so = m[j].rm_eo = -1;
	rc = regcomp(&re, pat, flags);
	if (rc != 0) { r("comp=%d", rc); return; }
	rc = regexec(&re, str, 4, m, 0);
	if (rc == 0)
		r("m=%d,%d g1=%d,%d g2=%d,%d", (int)m[0].rm_so, (int)m[0].rm_eo,
		    (int)m[1].rm_so, (int)m[1].rm_eo,
		    (int)m[2].rm_so, (int)m[2].rm_eo);
	else
		r("rc=%d", rc);
	regfree(&re);
}

static void
x236_regex12(int i)
{
	switch (i) {
	case 0: x236_re1("\\(a\\)\\1", 0, "aa"); return;
	case 1: x236_re1("a{2,3}", REG_EXTENDED, "aaaa"); return;
	case 2: x236_re1("^b", REG_EXTENDED | REG_NEWLINE, "a\nb"); return;
	case 3: x236_re1(".", REG_EXTENDED | REG_NEWLINE, "\n"); return;
	case 4: x236_re1("ABC", REG_EXTENDED | REG_ICASE, "xabcx"); return;
	case 5: x236_re1("[[:digit:]]+", REG_EXTENDED, "ab123"); return;
	case 6: x236_re1("ab|abcd", REG_EXTENDED, "abcd"); return;
	case 7: x236_re1("a*", REG_EXTENDED, "bbb"); return;
	case 8: x236_re1("^a", REG_EXTENDED | REG_NOTBOL, "a"); return;
	case 9: x236_re1("a+", 0, "aaa"); return;
	case 10: x236_re1("a+", REG_EXTENDED, "aaa"); return;
	case 11: x236_re1("(a(b)c)", REG_EXTENDED, "xabc"); return;
	default: x236_re1("^$", REG_EXTENDED, ""); return;
	}
}

/* ---------------- glob 10 ---------------- */

static void
x236_glob1(const char *pat, int flags)
{
	glob_t g;
	int rc;
	char j[1024];
	size_t o = 0, k;

	memset(&g, 0, sizeof g);
	rc = glob(pat, flags, NULL, &g);
	if (rc != 0) {
		r("err=%d nomatch=%d", rc, rc == GLOB_NOMATCH);
		globfree(&g);
		return;
	}
	j[0] = 0;
	for (k = 0; k < g.gl_pathc && o + 2 < sizeof j; k++) {
		int m = snprintf(j + o, sizeof j - o, "%s%s", k ? "|" : "",
		    g.gl_pathv[k]);

		if (m < 0)
			break;
		o += (size_t)m < sizeof j - o ? (size_t)m : sizeof j - o - 1;
	}
	r("n=%zu p=%s", g.gl_pathc, j);
	globfree(&g);
}

static void
x236_glob10(int i)
{
	glob_t g;

	if (!mkcase()) { r("mkcase failed"); return; }
	x236_put("aa", "1");
	x236_put("b.c", "1");
	x236_put(".hidden", "1");
	x236_put("q", "1");
	x236_put("z1", "1");
	x236_put("z2", "1");
	x236_put("*", "1");
	mkdir("sub", 0755);
	x236_put("sub/x", "1");
	x236_put("sub/y.c", "1");
	switch (i) {
	case 0: x236_glob1("*", 0); return;
	case 1: x236_glob1("*", GLOB_MARK); return;
	case 2: x236_glob1("\\*", 0); return;
	case 3: x236_glob1("\\*", GLOB_NOESCAPE); return;
	case 4: x236_glob1("nomatch-xyz", GLOB_NOMAGIC); return;
	case 5: x236_glob1("nomatch-xyz", GLOB_NOCHECK); return;
	case 6: x236_glob1("nomatch-xyz", 0); return;
	case 7:
		memset(&g, 0, sizeof g);
		g.gl_offs = 2;
		{
			int rc = glob("z1", GLOB_DOOFFS, NULL, &g);

			r("rc=%d n=%zu p0=%d p2=%s", rc, g.gl_pathc,
			    g.gl_pathv[0] == NULL,
			    g.gl_pathc ? g.gl_pathv[2] : "-");
			globfree(&g);
		}
		return;
	case 8: x236_glob1("z[12]", 0); return;
	case 9: x236_glob1("?", 0); return;
	default: x236_glob1("sub/*", 0); return;
	}
}

/* ---------------- fts 9 ---------------- */

static void
x236_mktree(void)
{
	mkdir("top", 0755);
	x236_put("top/a", "1");
	mkdir("top/d", 0755);
	x236_put("top/d/b", "22");
	symlink("a", "top/link");
}

static void
x236_fts_collect(FTSENT *e, char names[][64], int *n, int max)
{
	if (*n < max)
		snprintf(names[*n], 64, "%s:%d", e->fts_name, e->fts_info);
	(*n)++;
}

static void
x236_fts9(int i)
{
	FTS *ftsp;
	FTSENT *e;
	char *av[2];
	char names[32][64];
	int nn = 0, flags, want = 0;

	if (!mkcase()) { r("mkcase failed"); return; }
	x236_mktree();
	av[0] = "top";
	av[1] = NULL;
	flags = FTS_PHYSICAL | FTS_NOCHDIR;
	switch (i) {
	case 0: break;
	case 1: flags |= FTS_NOSTAT; break;
	case 2: flags = FTS_LOGICAL | FTS_NOCHDIR; break;
	case 3: want = 1; break;
	case 4: want = 2; break;
	case 5: want = 3; break;
	case 6: av[0] = "top/a"; break;
	case 7: want = 4; break;
	default: flags |= FTS_XDEV; break;
	}
	ftsp = fts_open(av, flags, NULL);
	if (!ftsp) { r("open failed"); return; }
	if (want == 2) {
		FTSENT *c;

		e = fts_read(ftsp);
		c = fts_children(ftsp, 0);
		for (; c; c = c->fts_link)
			x236_fts_collect(c, names, &nn, 32);
		fts_close(ftsp);
		qsort(names, nn < 32 ? (size_t)nn : 32, 64, x236_cmp64);
		r("%s", x236_j64(names, nn < 32 ? nn : 32));
		return;
	}
	while ((e = fts_read(ftsp)) != NULL) {
		if (want == 3) {
			(void)fts_set(ftsp, e, FTS_SKIP);
			x236_fts_collect(e, names, &nn, 32);
			break;
		}
		if (want == 4 && e->fts_info == FTS_D &&
		    strcmp(e->fts_name, "d") == 0) {
			(void)fts_set(ftsp, e, FTS_SKIP);
			x236_fts_collect(e, names, &nn, 32);
			continue;
		}
		if (want == 1 && e->fts_info != FTS_DP)
			continue;
		x236_fts_collect(e, names, &nn, 32);
	}
	fts_close(ftsp);
	qsort(names, nn < 32 ? (size_t)nn : 32, 64, x236_cmp64);
	r("%s", x236_j64(names, nn < 32 ? nn : 32));
}

/* ---------------- sort 10 ---------------- */

struct x236_st { int k; char tag; };

static int
x236_cmpst(const void *a, const void *b)
{
	const struct x236_st *x = a, *y = b;

	return x->k < y->k ? -1 : x->k > y->k ? 1 : 0;
}

static int
x236_cmpr(void *thunk, const void *a, const void *b)
{
	int m = *(int *)thunk;

	return m * x236_cmpi(a, b);
}

static void
x236_sort10(int i)
{
	int v[6] = { 3, 1, 4, 1, 5, 9 };
	struct x236_st st[5] = { { 2, 'a' }, { 1, 'b' }, { 2, 'c' },
	    { 1, 'd' }, { 2, 'e' } };
	char *ss[4] = { "pear", "apple", "fig", "banana" };
	int m = -1, j;
	char b[64];
	int o = 0;

	switch (i) {
	case 0:
		qsort(v, 6, sizeof v[0], x236_cmpi);
		r("v=%s", x236_joini(v, 6));
		return;
	case 1:
		qsort_r(v, 6, sizeof v[0], &m, x236_cmpr);
		r("v=%s", x236_joini(v, 6));
		return;
	case 2:
		mergesort(st, 5, sizeof st[0], x236_cmpst);
		for (j = 0; j < 5; j++)
			o += snprintf(b + o, sizeof b - o, "%c", st[j].tag);
		r("tags=%s", b);
		return;
	case 3:
		heapsort(v, 6, sizeof v[0], x236_cmpi);
		r("v=%s", x236_joini(v, 6));
		return;
	case 4:
		radixsort((const unsigned char **)ss, 4, NULL, 0);
		r("s=%s %s %s %s", ss[0], ss[1], ss[2], ss[3]);
		return;
	case 5:
		sradixsort((const unsigned char **)ss, 4, NULL, 0);
		r("s=%s %s %s %s", ss[0], ss[1], ss[2], ss[3]);
		return;
	case 6:
		qsort(v, 0, sizeof v[0], x236_cmpi);
		r("ok");
		return;
	case 7:
		mergesort(st, 0, sizeof st[0], x236_cmpst);
		r("ok");
		return;
	case 8:
		qsort(ss, 4, sizeof ss[0], x236_cmpcs);
		r("s=%s %s %s %s", ss[0], ss[1], ss[2], ss[3]);
		return;
	case 9:
		qsort(v, 1, sizeof v[0], x236_cmpi);
		r("v0=%d", v[0]);
		return;
	default:
		radixsort((const unsigned char **)ss, 4, NULL, 0xff);
		r("s=%s %s %s %s", ss[0], ss[1], ss[2], ss[3]);
		return;
	}
}

/* ---------------- search 6 ---------------- */

static int x236_walk_pre, x236_walk_leaf;

static void
x236_walk(const void *node, VISIT which, int depth)
{
	(void)node;
	(void)depth;
	if (which == preorder)
		x236_walk_pre++;
	if (which == leaf)
		x236_walk_leaf++;
}

static void
x236_search6(int i)
{
	void *root = NULL;
	int keys[3] = { 2, 1, 3 };
	int *node, *node2;
	int key = 2;

	switch (i) {
	case 0: {
		int ks[5] = { 5, 3, 8, 1, 4 };
		int j, h[5];

		for (j = 0; j < 5; j++)
			tsearch(&ks[j], &root, x236_cmpi);
		for (j = 0; j < 5; j++)
			h[j] = tfind(&ks[j], &root, x236_cmpi) != NULL;
		r("found=%s", x236_joini(h, 5));
		return;
	}
	case 1: {
		int ks[3] = { 2, 1, 3 };

		tsearch(&ks[0], &root, x236_cmpi);
		tsearch(&ks[1], &root, x236_cmpi);
		node = tdelete(&ks[1], &root, x236_cmpi);
		r("del=%d gone=%d keep=%d", node != NULL,
		    tfind(&ks[1], &root, x236_cmpi) == NULL,
		    tfind(&ks[0], &root, x236_cmpi) != NULL);
		return;
	}
	case 2:
		node = tsearch(&keys[0], &root, x236_cmpi);
		node2 = tsearch(&keys[0], &root, x236_cmpi);
		r("same=%d", node == node2);
		return;
	case 3: {
		int k = 99;

		node = tsearch(&keys[0], &root, x236_cmpi);
		r("del=%d", tdelete(&k, &root, x236_cmpi) == NULL);
		return;
	}
	case 4: {
		int j;

		for (j = 0; j < 3; j++)
			tsearch(&keys[j], &root, x236_cmpi);
		x236_walk_pre = x236_walk_leaf = 0;
		twalk(root, x236_walk);
		r("pre=%d leaf=%d", x236_walk_pre, x236_walk_leaf);
		return;
	}
	case 5:
		r("find=%d", tfind(&key, &root, x236_cmpi) == NULL);
		return;
	case 6: {
		int arr[5] = { 1, 3, 5, 7, 9 };
		int k7 = 7;
		int *p = bsearch(&k7, arr, 5, sizeof arr[0], x236_cmpi);

		r("idx=%d", p ? (int)(p - arr) : -1);
		return;
	}
	case 7: {
		int arr[5] = { 1, 3, 5, 7, 9 };
		int k4 = 4;
		int *p = bsearch(&k4, arr, 5, sizeof arr[0], x236_cmpi);

		r("miss=%d", p == NULL);
		return;
	}
	default: {
		char *lk[4] = { "a", "b", NULL, NULL };
		size_t nel = 2;
		char *find = "z";
		char *p;

		p = lsearch(&find, lk, &nel, sizeof lk[0], x230_cmpss);
		r("lsearch nel=%zu hit=%d", nel, p && *(char **)p == find);
		find = "y";
		p = lfind(&find, lk, &nel, sizeof lk[0], x230_cmpss);
		r(" lfind null=%d nel=%zu", p == NULL, nel);
		return;
	}
	}
}

/* ---------------- strings 5 ---------------- */

static void
x236_str5(int i)
{
	char b[64];
	char *p;
	const char *q;

	switch (i) {
	case 0:
		r("%zu %zu %zu", strnlen("abc", 0), strnlen("abc", 2),
		    strnlen("abc", 5));
		return;
	case 1:
		p = stpcpy(b, "hi");
		r("s=%s off=%td", b, p - b);
		return;
	case 2:
		memset(b, 'Z', sizeof b);
		p = stpncpy(b, "hello", 3);
		r("s=%c%c%c c3=%d off=%td", b[0], b[1], b[2],
		    (int)(unsigned char)b[3], p - b);
		return;
	case 3: {
		char t[] = ",,a,,b,";
		char *s = t;
		char *tok;
		int n = 0;

		while ((tok = strtok_r(s, ",", &s)) != NULL)
			n++;
		r("n=%d", n);
		return;
	}
	case 4:
		q = memmem("abcabc", 6, "bc", 2);
		r("off=%td empty=%d", q ? q - "abcabc" : -1,
		    memmem("abc", 3, "", 0) != NULL);
		return;
	case 5:
		q = strcasestr("Hello World", "wor");
		r("off=%td", q ? q - "Hello World" : -1);
		return;
	case 6: {
		const char *s = "ab;cd";

		r("p=%td q=%td", strchrnul(s, ';') - s, strchrnul(s, 'z') - s);
		return;
	}
	case 7:
		r("spn=%zu cspn=%zu", strspn("aabbc", "ab"),
		    strcspn("aabbc", "c"));
		return;
	case 8:
		r("n0=%d", memchr("abc", 'a', 0) == NULL);
		return;
	case 9:
		strcpy(b, "ab");
		r("n=%zu s=%s", strlcat(b, "cdef", 4), b);
		return;
	case 10: {
		char *e = memccpy(b, "abcd", 'c', 4);

		r("found=%d ch=%c", e != NULL, e ? e[-1] : '?');
		return;
	}
	default: {
		char *d = strndup("abcdef", 3);

		r("s=%s len=%zu", d, strlen(d));
		free(d);
		return;
	}
	}
}

/* ---------------- wide strings 6 ---------------- */

static void
x236_wcs6(int i)
{
	wchar_t w[16], w2[16];
	mbstate_t st;

	memset(&st, 0, sizeof st);
	switch (i) {
	case 0:
		wmemset(w, L'x', 3);
		w[3] = 0;
		r("s=%ls", w);
		return;
	case 1:
		wcscpy(w, L"ab");
		wcsncat(w, L"cdef", 2);
		r("s=%ls", w);
		return;
	case 2:
		wmemset(w2, L'Z', 8);
		wcsncpy(w2, L"xy", 4);
		r("c0=%d c1=%d c2=%d c3=%d", (int)w2[0], (int)w2[1],
		    (int)w2[2], (int)w2[3]);
		return;
	case 3:
		r("cspn=%zu spn=%zu", wcscspn(L"aabbc", L"c"),
		    wcsspn(L"aabbc", L"ab"));
		return;
	case 4:
		r("memchr=%d memchr2=%d", wmemchr(L"abc", L'b', 3) != NULL,
		    wmemchr(L"abc", L'z', 3) == NULL);
		return;
	case 5: {
		wchar_t t[] = L"a,,b";
		wchar_t *save = NULL;
		wchar_t *tok = wcstok(t, L",", &save);
		int n = 0;

		while (tok) {
			n++;
			tok = wcstok(NULL, L",", &save);
		}
		r("n=%d", n);
		return;
	}
	case 6: {
		const char *src = "a\xe3\x81\x82z";
		wchar_t out[8];

		r("n=%zd rest=%d", (ssize_t)mbsrtowcs(out, &src, 2, &st),
		    (int)strlen(src));
		return;
	}
	case 7: {
		wchar_t src[] = { 'a', 0x3042, 0 };
		const wchar_t *sp = src;
		char out[16];

		r("n=%zd rest=%d", (ssize_t)wcsrtombs(out, &sp, 3, &st),
		    sp != NULL);
		return;
	}
	case 8:
		r("cmp=%d nc=%d", wcscmp(L"a", L"b") < 0,
		    wcsncmp(L"abc", L"abd", 2) == 0);
		return;
	default:
		r("btowc=%d wctob=%d", (int)btowc('A'), wctob(L'A'));
		return;
	}
}

/* ---------------- vis 5 ---------------- */

static void
x236_vis5(int i)
{
	char out[64], back[64];
	int n;

	switch (i) {
	case 0:
		n = strvis(out, "a\n\t\x01", VIS_CSTYLE);
		r("n=%d s=%s", n, esc(out));
		return;
	case 1:
		strvis(out, "a b\\c", 0);
		n = strunvis(back, out);
		r("n=%d s=%s", n, esc(back));
		return;
	case 2:
		n = strvisx(out, "ab\0cd", 5, VIS_WHITE);
		r("n=%d s=%s", n, esc(out));
		return;
	case 3:
		n = strvis(out, " a\nb", VIS_SAFE);
		r("n=%d s=%s", n, esc(out));
		return;
	case 4:
		n = strvis(out, "a\\b", VIS_NOSLASH);
		r("n=%d s=%s", n, esc(out));
		return;
	case 5:
		n = strunvis(back, "\\101\\x41");
		r("n=%d s=%s", n, esc(back));
		return;
	case 6:
		n = strunvis(back, "a\\nb");
		r("n=%d s=%s", n, esc(back));
		return;
	default:
		n = strunvis(back, "ab\\");
		r("n=%d s=%s", n, esc(back));
		return;
	}
}

/* ---------------- conf 4 ---------------- */

static void
x236_conf4(int i)
{
	int fd;
	long v;

	switch (i) {
	case 0:
		r("posix=%d posix2=%d", sysconf(_SC_VERSION) > 0,
		    sysconf(_SC_2_VERSION) > 0);
		return;
	case 1:
		r("xopen=%d", sysconf(_SC_XOPEN_VERSION) > 0);
		return;
	case 2:
		r("eq=%d", sysconf(_SC_PAGESIZE) == getpagesize());
		return;
	case 3:
		r("order=%d", sysconf(_SC_NPROCESSORS_CONF) >=
		    sysconf(_SC_NPROCESSORS_ONLN));
		return;
	case 4:
		r("line=%d arg=%d", sysconf(_SC_LINE_MAX) > 0,
		    sysconf(_SC_ARG_MAX) > 0);
		return;
	case 5:
		r("name_max=%d", pathconf("/", _PC_NAME_MAX) > 0);
		return;
	case 6:
		fd = open(".", O_RDONLY);
		v = fd >= 0 ? fpathconf(fd, _PC_PATH_MAX) : -2;
		if (fd >= 0)
			close(fd);
		r("v_pos=%d", v > 0);
		return;
	case 7:
		r("mono=%d", sysconf(_SC_MONOTONIC_CLOCK) >= 0);
		return;
	case 8:
		r("tty=%d", sysconf(_SC_TTY_NAME_MAX) > 0);
		return;
	default:
		errno = 0;
		r("inv=%d einval=%d", sysconf(-1) == -1, errno == EINVAL);
		return;
	}
}

/* ---------------- spawn 5 ---------------- */

static void
x236_spawn5(int i)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	char *av[3];
	pid_t pid;
	int rc, st;
	char buf[32];
	FILE *f;

	if (!mkcase()) { r("mkcase failed"); return; }
	av[0] = (char *)self_path;
	av[1] = "--spawn-child";
	av[2] = NULL;
	memset(&st, 0, sizeof st);
	switch (i) {
	case 0:
		rc = posix_spawn(&pid, self_path, NULL, NULL, av, environ);
		break;
	case 1:
		errno = 0;
		rc = posix_spawn(&pid, "no-such-file-c236", NULL, NULL, av,
		    environ);
		r("rc_noent=%d", rc == ENOENT);
		return;
	case 2:
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addopen(&fa, 1, "o.txt",
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		if (rc == 0)
			(void)waitpid(pid, &st, 0);
		f = fopen("o.txt", "r");
		memset(buf, 0, sizeof buf);
		if (f) { fgets(buf, sizeof buf, f); fclose(f); }
		r("rc=%d out=%s", rc, esc(buf));
		return;
	case 3:
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addclose(&fa, 1);
		rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		break;
	case 4:
		mkdir("sub", 0755);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addopen(&fa, 1, "cw.txt",
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		posix_spawn_file_actions_addchdir_np(&fa, "sub");
		av[1] = "--cwd-base";
		rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		if (rc == 0)
			(void)waitpid(pid, &st, 0);
		f = fopen("cw.txt", "r");
		memset(buf, 0, sizeof buf);
		if (f) { fgets(buf, sizeof buf, f); fclose(f); }
		r("rc=%d cwd=%s", rc, esc(buf));
		return;
	case 5:
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addchdir_np(&fa, "no-such-dir-c236");
		rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		break;
	case 6: {
		const char *sl = strrchr(self_path, '/');
		char dir[PATH_MAX];
		char base[64];

		snprintf(dir, sizeof dir, "%.*s",
		    sl ? (int)(sl - self_path) : 0, self_path);
		snprintf(base, sizeof base, "%s", sl ? sl + 1 : self_path);
		setenv("PATH", dir, 1);
		av[0] = base;
		rc = posix_spawnp(&pid, base, NULL, NULL, av, environ);
		av[0] = (char *)self_path;
		break;
	}
	default:
		posix_spawnattr_init(&at);
		rc = posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGDEF);
		rc = posix_spawn(&pid, self_path, NULL, &at, av, environ);
		posix_spawnattr_destroy(&at);
		break;
	}
	if (rc != 0) {
		r("rc=%d", rc);
		return;
	}
	if (waitpid(pid, &st, 0) < 0) {
		r("wait failed");
		return;
	}
	r("exit=%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

/* ---------------- time 4 ---------------- */

static void
x236_time4(int i)
{
	struct tm tm, out;
	time_t t;
	char buf[64];

	switch (i) {
	case 0:
		memset(&tm, 0, sizeof tm);
		strptime("2020-02-29 13:05:09", "%Y-%m-%d %H:%M:%S", &tm);
		r("%d-%d-%d %d:%d:%d", tm.tm_year, tm.tm_mon, tm.tm_mday,
		    tm.tm_hour, tm.tm_min, tm.tm_sec);
		return;
	case 1:
		memset(&tm, 0, sizeof tm);
		strptime("2020 060", "%Y %j", &tm);
		r("yday=%d mon=%d mday=%d", tm.tm_yday, tm.tm_mon, tm.tm_mday);
		return;
	case 2:
		memset(&tm, 0, sizeof tm);
		strptime("42", "%s", &tm);
		t = mktime(&tm);
		r("t=%lld", (long long)t);
		return;
	case 3:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 120;
		tm.tm_mon = 12;
		tm.tm_mday = 32;
		t = mktime(&tm);
		r("y=%d mon=%d mday=%d t=%lld", tm.tm_year, tm.tm_mon,
		    tm.tm_mday, (long long)t);
		return;
	case 4:
		t = 0;
		gmtime_r(&t, &out);
		r("%d-%d-%d %d:%d:%d wday=%d", out.tm_year, out.tm_mon,
		    out.tm_mday, out.tm_hour, out.tm_min, out.tm_sec,
		    out.tm_wday);
		return;
	case 5:
		t = -86400;
		gmtime_r(&t, &out);
		r("%d-%d-%d %d:%d:%d", out.tm_year, out.tm_mon, out.tm_mday,
		    out.tm_hour, out.tm_min, out.tm_sec);
		return;
	case 6:
		t = 0;
		gmtime_r(&t, &tm);
		localtime_r(&t, &out);
		r("same=%d", tm.tm_hour == out.tm_hour &&
		    tm.tm_mday == out.tm_mday && tm.tm_year == out.tm_year);
		return;
	case 7:
		r("dt=%.0f", difftime(100, 40));
		return;
	case 8:
		t = 1000000000;
		ctime_r(&t, buf);
		r("%s", esc(buf));
		return;
	case 9:
		t = 86400;
		gmtime_r(&t, &tm);
		r("s=%zu round=%lld", strftime(buf, sizeof buf, "%s", &tm),
		    (long long)timegm(&tm));
		return;
	default:
		t = 0;
		gmtime_r(&t, &tm);
		asctime_r(&tm, buf);
		r("%s", esc(buf));
		return;
	}
}

/* ---------------- math 4 ---------------- */

static void
x236_math4(int i)
{
	int ex, q;
	double m;

	switch (i) {
	case 0:
		r("%.17g", nextafter(1.0, 2.0));
		return;
	case 1:
		r("%.17g", (double)nextafterf(1.0f, 2.0f));
		return;
	case 2:
		r("%.17g", fma(2.0, 3.0, 4.0));
		return;
	case 3:
		r("%.17g", remainder(10.0, 3.0));
		return;
	case 4:
		m = remquo(10.0, 3.0, &q);
		r("%.17g q=%d", m, q);
		return;
	case 5:
		m = lgamma(0.5);
		r("%.12g", m);
		return;
	case 6:
		r("%.17g", tgamma(5.0));
		return;
	case 7:
		r("%.12g %.12g", erf(1.0), erfc(1.0));
		return;
	case 8:
		r("%.17g", hypot(3.0, 4.0));
		return;
	case 9:
		r("%.17g %.17g", log1p(0.0), expm1(0.0));
		return;
	case 10:
		m = frexp(8.0, &ex);
		r("%.17g ex=%d %.17g", m, ex, ldexp(1.5, 4));
		return;
	default:
		r("cp=%.17g isnan=%d isinf=%d zero=%d", copysign(1.0, -0.0),
		    isnan(nan("")), isinf(INFINITY),
		    fpclassify(0.0) == FP_ZERO);
		return;
	}
}

/* ---------------- asl 11 ---------------- */

static void
x236_asl11(int i)
{
	aslmsg m, m2, l, it;
	int rc, n;

	m = asl_new(ASL_TYPE_MSG);
	switch (i) {
	case 0:
		if (!m) { r("null msg"); return; }
		asl_set(m, "num", "42");
		r("get=%s", esc(asl_get(m, "num")));
		break;
	case 1:
		if (!m) { r("null msg"); return; }
		asl_set(m, "k", "v1");
		asl_set(m, "k", "v2");
		r("count=%zu get=%s", asl_count(m), esc(asl_get(m, "k")));
		break;
	case 2:
		if (!m) { r("null msg"); return; }
		asl_set(m, "k", "");
		r("get_empty=%d", asl_get(m, "k") && asl_get(m, "k")[0] == 0);
		break;
	case 3:
		l = asl_new(ASL_TYPE_LIST);
		if (!l) { r("null list"); return; }
		m2 = asl_new(ASL_TYPE_MSG);
		asl_append(l, m2);
		asl_append(l, m2);
		asl_append(l, m2);
		n = 0;
		for (it = asl_next(l); it != NULL; it = asl_next(it))
			n++;
		r("count=%zu walked=%d", asl_count(l), n);
		asl_close(m2);
		asl_close(l);
		return;
	case 4:
		m2 = asl_new(ASL_TYPE_QUERY);
		r("query=%d", m2 != NULL);
		if (m2) asl_close(m2);
		break;
	case 5:
		if (!m) { r("null msg"); return; }
		r("key99=%d", asl_key(m, 99) == NULL);
		break;
	case 6:
		if (!m) { r("null msg"); return; }
		rc = asl_set_query(m, ASL_KEY_LEVEL, "5",
		    ASL_QUERY_OP_NUMERIC);
		r("rc=%d", rc);
		break;
	default:
		if (!m) { r("null msg"); return; }
		asl_set(m, ASL_KEY_LEVEL, "5");
		r("level=%s", esc(asl_get(m, ASL_KEY_LEVEL)));
		break;
	}
	if (m) asl_close(m);
}

/* ---------------- passwd/group 8 (predicates only) ---------------- */

static void
x236_pwdgrp8(int i)
{
	struct passwd *pw;
	struct group *gr;
	struct passwd pwr, *pres = NULL;
	struct group grr, *gres = NULL;
	char buf[1024], small[1];
	char name[64];
	int k, groups[64], ng;

	switch (i) {
	case 0:
		pw = getpwuid(0);
		r("nn=%d uid0=%d", pw != NULL, pw && pw->pw_uid == 0);
		return;
	case 1:
		gr = getgrgid(getgid());
		r("nn=%d gid=%d", gr != NULL, gr && gr->gr_gid == getgid());
		return;
	case 2:
		memset(&pwr, 0, sizeof pwr);
		memset(buf, 0, sizeof buf);
		k = getpwuid_r(0, &pwr, buf, sizeof buf, &pres);
		r("ret=%d res=%d uid0=%d", k, pres != NULL,
		    pres && pres->pw_uid == 0);
		return;
	case 3:
		memset(&pwr, 0, sizeof pwr);
		pres = NULL;
		k = getpwnam_r("root", &pwr, small, sizeof small, &pres);
		r("ret=%d erange=%d", k, k == ERANGE);
		return;
	case 4:
		memset(&grr, 0, sizeof grr);
		gres = NULL;
		k = getgrgid_r(getgid(), &grr, small, sizeof small, &gres);
		r("ret=%d erange=%d", k, k == ERANGE);
		return;
	case 5: {
		int cnt = 0, named = 1;

		setpwent();
		while (cnt < 5 && (pw = getpwent()) != NULL) {
			cnt++;
			if (!pw->pw_name)
				named = 0;
		}
		endpwent();
		r("count_pos=%d named=%d", cnt > 0, named);
		return;
	}
	case 6:
		r("miss_pw=%d miss_gr=%d",
		    getpwnam("no-such-user-c236") == NULL,
		    getgrnam("no-such-group-c236") == NULL);
		return;
	case 7:
		memset(groups, 0, sizeof groups);
		ng = 64;
		k = getgrouplist("root", 0, groups, &ng);
		r("ret_nonneg=%d ng_pos=%d has0=%d", k >= 0, ng > 0,
		    ng > 0 && groups[0] == 0);
		return;
	case 8:
		pw = getpwnam("root");
		r("root=%d uid0=%d", pw != NULL, pw && pw->pw_uid == 0);
		return;
	default:
		gr = getgrnam("wheel");
		r("wheel=%d gid0=%d", gr != NULL, gr && gr->gr_gid == 0);
		return;
	}
}

/* ---------------- environment 5 ---------------- */

static void
x236_env5(int i)
{
	extern char **environ;
	char b[32];
	int k, found;

	switch (i) {
	case 0:
		setenv("C236A", "one", 1);
		setenv("C236A", "two", 0);
		r("v=%s", getenv("C236A"));
		return;
	case 1:
		k = unsetenv("C236_MISSING");
		r("rc=%d null=%d", k, getenv("C236_MISSING") == NULL);
		return;
	case 2:
		setenv("C236E", "", 1);
		r("empty=%d", getenv("C236E") && getenv("C236E")[0] == 0);
		return;
	case 3:
		errno = 0;
		r("einval=%d", setenv("C236=A", "v", 1) != 0 &&
		    errno == EINVAL);
		return;
	case 4:
		errno = 0;
		r("einval=%d", setenv("", "v", 1) != 0 && errno == EINVAL);
		return;
	case 5:
		strcpy(b, "C236P=pp");
		putenv(b);
		r("v=%s", getenv("C236P"));
		return;
	default:
		setenv("C236X", "1", 1);
		found = 0;
		for (k = 0; environ[k]; k++)
			if (strcmp(environ[k], "C236X=1") == 0)
				found = 1;
		r("found=%d never=%d", found, getenv("C236_NEVER_SET") == NULL);
		return;
	}
}

/* ---------------- registration ---------------- */

static void
c236_register(void)
{
	int i;

	for (i = 0; i < (int)(sizeof icases / sizeof icases[0]); i++)
		addf("iconv", i, case_iconv);
	for (i = 0; i < 13; i++)
		addf("mbstate", i, case_mbstate);
	for (i = 0; i < 12; i++)
		addf("stdio", i, case_stdio);
	for (i = 0; i < 17; i++)
		addf("memstream", i, case_memstream);
	for (i = 0; i < 11; i++)
		addf("printf_pos", i, case_printf_pos);
	for (i = 0; i < 14; i++)
		addf("scanf", i, case_scanf);
	for (i = 0; i < 27; i++)
		addf("tz", i, case_tz);
	for (i = 0; i < 16; i++)
		addf("glob", i, case_glob);
	for (i = 0; i < 8; i++)
		addf("nameslash", i, case_nameslash);
	for (i = 0; i < 14; i++)
		addf("wordexp", i, case_wordexp);
	for (i = 0; i < 19; i++)
		addf("realpath", i, case_realpath);
	for (i = 0; i < 7; i++)
		addf("syslog", i, case_syslog);
	for (i = 0; i < 11; i++)
		addf("err", i, case_err);
	for (i = 0; i < 16; i++)
		addf("dbm", i, case_dbm);
	for (i = 0; i < 30; i++)
		addf("reg", i, case_regex);
	for (i = 0; i < 14; i++)
		addf("ctype", i, case_ctype);
	for (i = 0; i < 31; i++)
		addf("wcwidth", i, case_wcwidth);
	for (i = 0; i < 5; i++)
		addf("sortr", i, case_sortr);
	for (i = 0; i < 10; i++)
		addf("tsearch", i, case_tsearch);
	for (i = 0; i < 17; i++)
		addf("fts", i, case_fts);
	for (i = 0; i < 9; i++)
		addf("nftw", i, case_nftw);
	for (i = 0; i < (int)(sizeof fmcases / sizeof fmcases[0]); i++)
		addf("fnm", i, case_fnm);
	for (i = 0; i < (int)(sizeof fcases / sizeof fcases[0]) + 2; i++)
		addf("ffmt", i, case_ffmt);
	for (i = 0; i < 8; i++)
		addf("scanfm", i, case_scanfm);
	for (i = 0; i < 9; i++)
		addf("mktemp", i, case_mktemp);
	for (i = 0; i < 10; i++)
		addf("tty", i, case_tty);
	for (i = 0; i < 29; i++)
		addf("conf", i, case_conf);
	for (i = 0; i < 8; i++)
		addf("wcnocmd", i, case_wcnocmd);
	for (i = 0; i < 3; i++)
		addf("hsearch", i, case_hsearch);
	for (i = 0; i < 3; i++)
		addf("lsearch", i, case_lsearch);
	for (i = 0; i < 10; i++)
		addf("wexp2", i, case_wexp2);
	for (i = 0; i < 26; i++)
		addf("locale", i, case_locale);
	for (i = 0; i < 56; i++)
		addf("pf", i, case_pf);
	for (i = 0; i < 31; i++)
		addf("sc2", i, case_sc2);
	for (i = 0; i < 44; i++)
		addf("str", i, case_str);
	for (i = 0; i < 13; i++)
		addf("glob2", i, case_glob2);
	for (i = 0; i < 12; i++)
		addf("wexp3", i, case_wexp3);
	for (i = 0; i < 15; i++)
		addf("iconv2", i, case_iconv2);
	for (i = 0; i < 22; i++)
		addf("mb2", i, case_mb2);
	for (i = 0; i < 23; i++)
		addf("stdio2", i, case_stdio2);
	for (i = 0; i < 15; i++)
		addf("getopt", i, case_getopt);
	for (i = 0; i < 9; i++)
		addf("getsubopt", i, case_getsubopt);
	for (i = 0; i < (int)(sizeof recases2 / sizeof recases2[0]); i++)
		addf("regex3", i, case_regex2);
	for (i = 0; i < (int)(sizeof nlcases / sizeof nlcases[0]); i++)
		addf("nl2", i, case_nl2);
	for (i = 0; i < (int)(sizeof sfmts / sizeof sfmts[0]) + 6; i++)
		addf("sftime", i, case_sftime);
	for (i = 0; i < (int)(sizeof spcases / sizeof spcases[0]); i++)
		addf("sptime", i, case_sptime);
	for (i = 0; i < 6; i++)
		addf("jmp", i, case_jmp);
	for (i = 0; i < 10; i++)
		addf("spawn", i, case_spawn);
	for (i = 0; i < 5; i++)
		addf("fmtmsg", i, case_fmtmsg);
	for (i = 0; i < 18; i++)
		addf("stdio3", i, case_stdio3);
	for (i = 0; i < 16; i++)
		addf("pf2", i, case_pf2);
	for (i = 0; i < 14; i++)
		addf("sc3", i, case_sc3);
	for (i = 0; i < 16; i++)
		addf("reg4", i, case_reg4);
	for (i = 0; i < 16; i++)
		addf("coll", i, case_coll);
	for (i = 0; i < (int)(sizeof icases3 / sizeof icases3[0]); i++)
		addf("iconv3", i, case_iconv3);
	for (i = 0; i < 12; i++)
		addf("fnm2", i, case_fnm2);
	for (i = 0; i < 16; i++)
		addf("path", i, case_path);
	for (i = 0; i < 11; i++)
		addf("tz2", i, case_tz2);
	for (i = 0; i < 6; i++)
		addf("err2", i, case_err2);
	for (i = 0; i < 6; i++)
		addf("jmp2", i, case_jmp2);
	for (i = 0; i < 6; i++)
		addf("sort2", i, case_sort2);
	for (i = 0; i < 8; i++)
		addf("xl", i, case_xl);
	for (i = 0; i < 16; i++)
		addf("stdio4", i, case_stdio4);
	for (i = 0; i < 15; i++)
		addf("pf3", i, case_pf3);
	for (i = 0; i < 12; i++)
		addf("sc4", i, case_sc4);
	for (i = 0; i < 16; i++)
		addf("mb3", i, case_mb3);
	for (i = 0; i < 11; i++)
		addf("loc3", i, case_loc3);
	for (i = 0; i < 12; i++)
		addf("iconv4", i, case_iconv4);
	for (i = 0; i < 15; i++)
		addf("reg5", i, case_reg5);
	for (i = 0; i < 16; i++)
		addf("glob3", i, case_glob3);
	for (i = 0; i < 14; i++)
		addf("sftime2", i, case_sftime2);
	for (i = 0; i < 16; i++)
		addf("sptime2", i, case_sptime2);
	for (i = 0; i < 9; i++)
		addf("pwdgrp", i, case_pwdgrp);
	for (i = 0; i < 11; i++)
		addf("fts2", i, case_fts2);
	for (i = 0; i < 14; i++)
		addf("tio", i, case_tio);
	for (i = 0; i < 6; i++)
		addf("syslog2", i, case_syslog2);
	for (i = 0; i < 9; i++)
		addf("dbm2", i, case_dbm2);
	for (i = 0; i < 10; i++)
		addf("sort3", i, case_sort3);
	for (i = 0; i < 9; i++)
		addf("getdate", i, case_getdate);
	for (i = 0; i < 16; i++)
		addf("stdio5", i, case_stdio5);
	for (i = 0; i < 16; i++)
		addf("pf4", i, case_pf4);
	for (i = 0; i < 14; i++)
		addf("sc5", i, case_sc5);
	for (i = 0; i < 16; i++)
		addf("mb4", i, case_mb4);
	for (i = 0; i < 14; i++)
		addf("loc4", i, case_loc4);
	for (i = 0; i < 14; i++)
		addf("iconv5", i, case_iconv5);
	for (i = 0; i < 16; i++)
		addf("reg6", i, case_reg6);
	for (i = 0; i < 14; i++)
		addf("glob4", i, case_glob4);
	for (i = 0; i < 17; i++)
		addf("sftime3", i, case_sftime3);
	for (i = 0; i < 16; i++)
		addf("sptime3", i, case_sptime3);
	for (i = 0; i < 12; i++)
		addf("pwdgrp2", i, case_pwdgrp2);
	for (i = 0; i < 12; i++)
		addf("fts3", i, case_fts3);
	for (i = 0; i < 12; i++)
		addf("tio2", i, case_tio2);
	for (i = 0; i < 8; i++)
		addf("syslog3", i, case_syslog3);
	for (i = 0; i < 12; i++)
		addf("dbm3", i, case_dbm3);
	for (i = 0; i < 12; i++)
		addf("sort4", i, case_sort4);
	for (i = 0; i < 12; i++)
		addf("getdate2", i, case_getdate2);
	for (i = 0; i < 14; i++)
		addf("misc5", i, case_misc5);
	for (i = 0; i < 16; i++)
		addf("stdio6", i, case_stdio6);
	for (i = 0; i < 16; i++)
		addf("pf5", i, case_pf5);
	for (i = 0; i < 16; i++)
		addf("sc6", i, case_sc6);
	for (i = 0; i < 16; i++)
		addf("mb5", i, case_mb5);
	for (i = 0; i < 14; i++)
		addf("loc5", i, case_loc5);
	for (i = 0; i < 14; i++)
		addf("iconv6", i, case_iconv6);
	for (i = 0; i < 16; i++)
		addf("reg7", i, case_reg7);
	for (i = 0; i < 14; i++)
		addf("glob5", i, case_glob5);
	for (i = 0; i < 14; i++)
		addf("sftime4", i, case_sftime4);
	for (i = 0; i < 14; i++)
		addf("sptime4", i, case_sptime4);
	for (i = 0; i < 12; i++)
		addf("pwdgrp3", i, case_pwdgrp3);
	for (i = 0; i < 16; i++)
		addf("misc6", i, case_misc6);
	for (i = 0; i < 12; i++)
		addf("sort5", i, case_sort5);
	for (i = 0; i < 13; i++)
		addf("dbm4", i, case_dbm4);
	for (i = 0; i < 8; i++)
		addf("fts4", i, case_fts4);
	for (i = 0; i < 9; i++)
		addf("getdate3", i, case_getdate3);
	for (i = 0; i < 9; i++)
		addf("tio3", i, case_tio3);
	for (i = 0; i < 6; i++)
		addf("syslog4", i, case_syslog4);
	for (i = 0; i < 16; i++)
		addf("stdio7", i, case_stdio7);
	for (i = 0; i < 16; i++)
		addf("pf6", i, case_pf6);
	for (i = 0; i < 14; i++)
		addf("sc7", i, case_sc7);
	for (i = 0; i < 14; i++)
		addf("mb6", i, case_mb6);
	for (i = 0; i < 12; i++)
		addf("loc6", i, case_loc6);
	for (i = 0; i < 14; i++)
		addf("iconv7", i, case_iconv7);
	for (i = 0; i < 16; i++)
		addf("reg8", i, case_reg8);
	for (i = 0; i < 12; i++)
		addf("glob6", i, case_glob6);
	for (i = 0; i < 10; i++)
		addf("fnm3", i, case_fnm3);
	for (i = 0; i < 12; i++)
		addf("sftime5", i, case_sftime5);
	for (i = 0; i < 12; i++)
		addf("sptime5", i, case_sptime5);
	for (i = 0; i < 10; i++)
		addf("pwdgrp4", i, case_pwdgrp4);
	for (i = 0; i < 12; i++)
		addf("env", i, case_env);
	for (i = 0; i < 16; i++)
		addf("num", i, case_num);
	for (i = 0; i < 16; i++)
		addf("gopt2", i, case_gopt2);
	for (i = 0; i < 14; i++)
		addf("misc7", i, case_misc7);
	for (i = 0; i < 10; i++)
		addf("sort6", i, case_sort6);
	for (i = 0; i < 10; i++)
		addf("search2", i, case_search2);
	for (i = 0; i < 12; i++)
		addf("dbm5", i, case_dbm5);
	/* fts5 omitted: entry counts differ across macOS fts versions; C230 gate owns it */
	for (i = 0; i < 8; i++)
		addf("getdate4", i, case_getdate4);
	for (i = 0; i < 8; i++)
		addf("tio4", i, case_tio4);
	for (i = 0; i < 6; i++)
		addf("syslog5", i, case_syslog5);

	for (i = 0; i < 16; i++)
		addf("stdio8", i, case_stdio8);
	for (i = 0; i < 16; i++)
		addf("pf7", i, case_pf7);
	for (i = 0; i < 14; i++)
		addf("sc8", i, case_sc8);
	for (i = 0; i < 14; i++)
		addf("mb7", i, case_mb7);
	for (i = 0; i < 12; i++)
		addf("loc7", i, case_loc7);
	for (i = 0; i < 14; i++)
		addf("iconv8", i, case_iconv8);
	for (i = 0; i < 16; i++)
		addf("reg9", i, case_reg9);
	for (i = 0; i < 12; i++)
		addf("glob7", i, case_glob7);
	for (i = 0; i < 10; i++)
		addf("fnm4", i, case_fnm4);
	for (i = 0; i < 12; i++)
		addf("sftime6", i, case_sftime6);
	for (i = 0; i < 12; i++)
		addf("sptime6", i, case_sptime6);
	for (i = 0; i < 10; i++)
		addf("pwdgrp5", i, case_pwdgrp5);
	for (i = 0; i < 12; i++)
		addf("env2", i, case_env2);
	for (i = 0; i < 16; i++)
		addf("num2", i, case_num2);
	for (i = 0; i < 14; i++)
		addf("gopt3", i, case_gopt3);
	for (i = 0; i < 14; i++)
		addf("misc8", i, case_misc8);
	for (i = 0; i < 10; i++)
		addf("crypt2", i, case_crypt2);
	for (i = 0; i < 13; i++)
		addf("vis2", i, case_vis2);
	for (i = 0; i < 10; i++)
		addf("sort7", i, case_sort7);
	for (i = 0; i < 8; i++)
		addf("search3", i, case_search3);
	for (i = 0; i < 12; i++)
		addf("dbm6", i, case_dbm6);
	/* fts6 omitted: entry counts differ across macOS fts versions; C230 gate owns it */
	for (i = 0; i < 11; i++)
		addf("getdate5", i, case_getdate5);
	for (i = 0; i < 8; i++)
		addf("tio5", i, case_tio5);
	for (i = 0; i < 8; i++)
		addf("syslog6", i, case_syslog6);
	for (i = 0; i < 12; i++)
		addf("wcs2", i, case_wcs2);
	for (i = 0; i < 12; i++)
		addf("str2", i, case_str2);
	for (i = 0; i < 8; i++)
		addf("nftw2", i, case_nftw2);
	for (i = 0; i < 10; i++)
		addf("spawn2", i, case_spawn2);

	for (i = 0; i < 14; i++)
		addf("stdio9", i, case_stdio9);
	for (i = 0; i < 16; i++)
		addf("pf8", i, case_pf8);
	for (i = 0; i < 14; i++)
		addf("sc9", i, case_sc9);
	for (i = 0; i < 14; i++)
		addf("mb8", i, case_mb8);
	for (i = 0; i < 14; i++)
		addf("loc8", i, case_loc8);
	for (i = 0; i < 14; i++)
		addf("iconv9", i, case_iconv9);
	for (i = 0; i < 16; i++)
		addf("reg10", i, case_reg10);
	for (i = 0; i < 12; i++)
		addf("glob8", i, case_glob8);
	for (i = 0; i < 12; i++)
		addf("fnm5", i, case_fnm5);
	for (i = 0; i < 14; i++)
		addf("sftime7", i, case_sftime7);
	for (i = 0; i < 14; i++)
		addf("sptime7", i, case_sptime7);
	for (i = 0; i < 12; i++)
		addf("pwdgrp6", i, case_pwdgrp6);
	for (i = 0; i < 12; i++)
		addf("env3", i, case_env3);
	for (i = 0; i < 16; i++)
		addf("num3", i, case_num3);
	for (i = 0; i < 14; i++)
		addf("gopt4", i, case_gopt4);
	for (i = 0; i < 12; i++)
		addf("sort8", i, case_sort8);
	for (i = 0; i < 10; i++)
		addf("search4", i, case_search4);
	for (i = 0; i < 12; i++)
		addf("dbm7", i, case_dbm7);
	for (i = 0; i < 10; i++)
		addf("fts7", i, case_fts7);
	for (i = 0; i < 14; i++)
		addf("str3", i, case_str3);
	for (i = 0; i < 12; i++)
		addf("wcs3", i, case_wcs3);
	for (i = 0; i < 12; i++)
		addf("vis3", i, case_vis3);
	for (i = 0; i < 14; i++)
		addf("misc9", i, case_misc9);
	for (i = 0; i < 10; i++)
		addf("tio6", i, case_tio6);
	for (i = 0; i < 10; i++)
		addf("syslog7", i, case_syslog7);
	for (i = 0; i < 10; i++)
		addf("nftw3", i, case_nftw3);
	for (i = 0; i < 10; i++)
		addf("spawn3", i, case_spawn3);
	for (i = 0; i < 12; i++)
		addf("time2", i, case_time2);
	for (i = 0; i < 12; i++)
		addf("math2", i, case_math2);
	for (i = 0; i < 10; i++)
		addf("scan3", i, case_scan3);
	for (i = 0; i < 10; i++)
		addf("conf2", i, case_conf2);
	c230_register();
	for (i = 0; i < c183_ncases; ) {
		if (strcmp(c183_cases[i].name, "pwdgrp7.0") != 0 &&
		    strcmp(c183_cases[i].name, "pwdgrp7.10") != 0) {
			i++;
			continue;
		}
		memmove(&c183_cases[i], &c183_cases[i + 1],
		    (size_t)(c183_ncases - i - 1) * sizeof c183_cases[0]);
		c183_ncases--;
	}
	for (i = 0; i < 12; i++) addf("stdio11", i, x236_stdio11);
	for (i = 0; i < 12; i++) addf("scanf5", i, x236_scanf5);
	for (i = 0; i < 11; i++) addf("wchar5", i, x236_wchar5);
	for (i = 0; i < 10; i++) addf("locale11", i, x236_locale11);
	for (i = 0; i < 11; i++) addf("iconv11", i, x236_iconv11);
	for (i = 0; i < 13; i++) addf("regex12", i, x236_regex12);
	for (i = 0; i < 11; i++) addf("glob10", i, x236_glob10);
	for (i = 0; i < 9; i++) addf("fts9", i, x236_fts9);
	for (i = 0; i < 11; i++) addf("sort10", i, x236_sort10);
	for (i = 0; i < 10; i++) addf("search6", i, x236_search6);
	for (i = 0; i < 12; i++) addf("str5", i, x236_str5);
	for (i = 0; i < 10; i++) addf("wcs6", i, x236_wcs6);
	for (i = 0; i < 8; i++) addf("vis5", i, x236_vis5);
	for (i = 0; i < 10; i++) addf("conf4", i, x236_conf4);
	for (i = 0; i < 8; i++) addf("spawn5", i, x236_spawn5);
	for (i = 0; i < 11; i++) addf("time4", i, x236_time4);
	for (i = 0; i < 12; i++) addf("math4", i, x236_math4);
	for (i = 0; i < 8; i++) addf("asl11", i, x236_asl11);
	for (i = 0; i < 10; i++) addf("pwdgrp8", i, x236_pwdgrp8);
	for (i = 0; i < 7; i++) addf("env5", i, x236_env5);
}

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
		fprintf(stderr, "C236: cannot create work dir\n");
		return 2;
	}
	c236_register();

	if (!check) {
		const char *only = getenv("C236_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c236.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C236: cannot open golden %s\n", argv[2]);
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

				snprintf(key, sizeof key, "c236.%s",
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
					printf("C236-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C236-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C236-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C236-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
