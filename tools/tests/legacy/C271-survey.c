/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C271: libsystem_c breadth 22.  Extends C265 with fresh corners in
 * stdio, string/memory, wchar, locale, glob, time, scanf, ndbm and regex,
 * plus a third symbol-presence family.  The C265 corpus is included
 * unchanged (C271-build.sh generates a copy with its main renamed) and its
 * families are registered first.  Usage as C230: no args prints
 * c271.<case>=<value> lines for the libc it is linked against;
 * "--check <golden>" compares them.
 */
#include <dlfcn.h>
#include <monetary.h>
#include "C265-survey-inc.c"

/* ---------------- shared helpers ---------------- */

static int
x271_vfs(FILE *f, const char *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vfscanf(f, fmt, ap);
	va_end(ap);
	return rc;
}

static int
x271_vsw(wchar_t *out, size_t n, const wchar_t *fmt, ...)
{
	va_list ap;
	int rc;

	va_start(ap, fmt);
	rc = vswprintf(out, n, fmt, ap);
	va_end(ap);
	return rc;
}

/* funopen cookie over a fixed byte string */
struct x271_fcookie {
	const char *data;
	size_t len, pos;
};

static int x271_fcloses;

static int
x271_freadfn(void *cookie, char *buf, int n)
{
	struct x271_fcookie *c = cookie;
	size_t left = c->len - c->pos;
	size_t k = (size_t)n < left ? (size_t)n : left;

	memcpy(buf, c->data + c->pos, k);
	c->pos += k;
	return (int)k;
}

static fpos_t
x271_fseekfn(void *cookie, fpos_t off, int whence)
{
	struct x271_fcookie *c = cookie;

	switch (whence) {
	case SEEK_SET:
		break;
	case SEEK_CUR:
		off += (fpos_t)c->pos;
		break;
	case SEEK_END:
		off += (fpos_t)c->len;
		break;
	default:
		return (fpos_t)-1;
	}
	if (off < 0 || (size_t)off > c->len)
		return (fpos_t)-1;
	c->pos = (size_t)off;
	return off;
}

static int
x271_fclosefn(void *cookie)
{
	(void)cookie;
	x271_fcloses++;
	return 0;
}

/* ---------------- stdio 17 ---------------- */

static void
x271_stdio17(int i)
{
	FILE *f;
	char b[64], c1 = 0, c2 = 0;
	size_t q;
	ssize_t got;
	int x, y, rc, a, c;

	switch (i) {
	case 0: {
		static struct x271_fcookie ck = { "hello\nworld", 11, 0 };
		char line[8];

		x271_fcloses = 0;
		f = funopen(&ck, x271_freadfn, NULL, x271_fseekfn,
		    x271_fclosefn);
		if (!f) { r("funopen failed"); return; }
		memset(line, 0, sizeof line);
		fgets(line, 6, f);
		r("line=%s pos=%ld", esc(line), ftell(f));
		x = (int)fseek(f, 6, SEEK_SET);
		y = fgetc(f);
		rc = fclose(f);
		r(" seek=%d c=%c close=%d n=%d", x, y, rc, x271_fcloses);
		return;
	}
	case 1:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		x = ungetc('a', f);
		fputc('b', f);
		rewind(f);
		y = fgetc(f);
		a = ungetc('c', f);
		c = fgetc(f);
		r("u0=%d first=%c u1=%d back=%c", x, y, a, c);
		fclose(f);
		return;
	case 2:
		f = fmemopen((void *)"a", 1, "r");
		if (!f) { r("open failed"); return; }
		x = fgetc(f);
		y = fgetc(f);
		r("read=%c eof=%d", x, y == EOF ? feof(f) != 0 : -1);
		a = ungetc('b', f);
		r(" u=%c eof2=%d next=%c", a, feof(f) != 0, fgetc(f));
		fclose(f);
		return;
	case 3:
		rc = snprintf(NULL, 0, "%d", 12345);
		x = snprintf(NULL, 0, "");
		r("rc=%d empty=%d", rc, x);
		return;
	case 4:
		f = fmemopen((void *)"ab", 2, "r");
		if (!f) { r("open failed"); return; }
		rc = (int)fread(b, 0, 5, f);
		x = feof(f) != 0;
		y = (int)fread(b, 5, 0, f);
		r("n0=%d eof=%d n2=%d", rc, x, y);
		fclose(f);
		return;
	case 5:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		fputs("ab", f);
		q = fwrite("xyz", 0, 3, f);
		x = (int)ftell(f);
		y = (int)fwrite("xyz", 3, 0, f);
		r("n=%zu tell=%d n2=%d tell2=%ld", q, x, y, ftell(f));
		fclose(f);
		return;
	case 6:
		f = fopen("ro", "w");
		if (!f) { r("open failed"); return; }
		fputs("x", f);
		fclose(f);
		f = fopen("ro", "r");
		errno = 0;
		rc = fputs("y", f);
		r("rc=%d err=%d", rc, ferror(f) != 0);
		fclose(f);
		return;
	case 7:
		f = fopen("rw", "w");
		fputs("abc", f);
		fclose(f);
		f = fopen("rw", "r");
		y = fputc('X', f);
		x = ferror(f) != 0;
		clearerr(f);
		a = ferror(f) != 0;
		fgetc(f);
		rewind(f);
		c = fgetc(f);
		r("put=%d err=%d clear=%d rewind=%c", y, x, a, c);
		fclose(f);
		return;
	case 8: {
		char *mp = NULL;
		size_t sz = 0;

		f = open_memstream(&mp, &sz);
		if (!f) { r("open failed"); return; }
		fputs("abc", f);
		fflush(f);
		r("1 tell=%ld size=%zu b=%s", ftell(f), sz, escb(mp, sz));
		fseek(f, 1, SEEK_SET);
		fputc('Z', f);
		fputc('Y', f);
		fflush(f);
		r(" 2 tell=%ld size=%zu b=%s", ftell(f), sz, escb(mp, sz));
		fseek(f, 5, SEEK_SET);
		fputc('Q', f);
		fflush(f);
		r(" 3 tell=%ld size=%zu b=%s", ftell(f), sz, escb(mp, sz));
		fclose(f);
		r(" 4 size=%zu b=%s", sz, escb(mp, sz));
		free(mp);
		return;
	}
	case 9: {
		char lb[64], rb[8];
		struct stat sb;
		long tl;

		memset(lb, 'Q', sizeof lb);
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		setvbuf(f, lb, _IOLBF, sizeof lb);
		fputs("abc", f);
		fstat(fileno(f), &sb);
		r("pre tell=%ld size=%lld", ftell(f), (long long)sb.st_size);
		fputc('\n', f);
		fstat(fileno(f), &sb);
		tl = (long)ftell(f);
		rewind(f);
		memset(rb, 0, sizeof rb);
		q = fread(rb, 1, sizeof rb - 1, f);
		r(" nl tell=%ld size=%lld rd=%zu b=%s", tl,
		    (long long)sb.st_size, q, esc(rb));
		fclose(f);
		return;
	}
	case 10:
		rc = sscanf("a%b", "a%%b");
		x = sscanf("xy", "%c%c", &c1, &c2);
		y = sscanf("a%", "a%%");
		r("pct=%d c=%d,%c%c lit=%d", rc, x, c1, c2, y);
		return;
	case 11:
		f = fmemopen((void *)"12 34", 5, "r");
		if (!f) { r("open failed"); return; }
		a = c = 0;
		rc = x271_vfs(f, "%d %d", &a, &c);
		r("rc=%d v=%d,%d", rc, a, c);
		fclose(f);
		return;
	case 12: {
		char *line = NULL;
		size_t cap = 0;

		f = tmpfile();
		if (!f) { r("open failed"); return; }
		fputs("\nabc", f);
		rewind(f);
		got = getdelim(&line, &cap, '\n', f);
		r("1 n=%ld s=%s", (long)got,
		    got >= 0 ? escb(line, (size_t)got) : "-");
		got = getdelim(&line, &cap, '\n', f);
		r(" 2 n=%ld s=%s", (long)got,
		    got >= 0 ? escb(line, (size_t)got) : "-");
		free(line);
		fclose(f);
		return;
	}
	default: {
		char out[16];

		memset(out, 'Q', sizeof out);
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		setbuf(f, NULL);
		fputs("abcdef", f);
		q = fwrite("gh", 1, 2, f);
		r("n=%zu tell=%ld", q, ftell(f));
		fclose(f);
		return;
	}
	}
}

/* ---------------- string 10 ---------------- */

static void
x271_string10(int i)
{
	char b[64];
	unsigned char d[8];
	const char *p, *q;
	char *cp;
	int k;

	switch (i) {
	case 0:
		memset(d, 'Q', sizeof d);
		p = memccpy(d, "abcd", 'c', 4);
		r("hit=%d d=%s", p ? (int)(p - (const char *)d) : -1,
		    escb(d, 5));
		memset(d, 'Q', sizeof d);
		p = memccpy(d, "abcd", 'z', 4);
		r(" miss=%d d=%s", p != NULL, escb(d, 5));
		return;
	case 1: {
		char mv[8] = "abcd";

		p = memmove(mv, mv, 5);
		r("same=%d b=%s", p == mv, esc(mv));
		memmove(mv + 1, mv, 4);
		r(" fwd=%s", escb(mv, 6));
		memmove(mv, mv + 2, 4);
		r(" back=%s", escb(mv, 6));
		return;
	}
	case 2:
		p = strcpy(b, "ab");
		q = strcat(b, "cd");
		r("eq=%d,%d b=%s", p == b, q == b, b);
		return;
	case 3:
		p = strcasestr("abc", "");
		q = strcasestr("abc", "Z");
		r("empty=%d miss=%d", p ? (int)(p - "abc") : -1, q == NULL);
		return;
	case 4: {
		char tk[16] = ",,a,,b";
		char *tp;

		tp = strtok(tk, ",");
		r("t1=%s", tp ? tp : "-");
		tp = strtok(NULL, ",");
		r(" t2=%s", tp ? tp : "-");
		tp = strtok(NULL, ",");
		r(" t3=%d", tp == NULL);
		tp = strtok(NULL, ",");
		r(" t4=%d", tp == NULL);
		return;
	}
	case 5:
		p = strpbrk("abc", "");
		q = strpbrk("abc", "zz");
		r("empty=%d none=%d first=%d", p == NULL, q == NULL,
		    (int)(strpbrk("abc", "cb") - "abc"));
		p = strrchr("abca", 'a');
		q = strrchr("abc", 'z');
		r(" last=%d miss=%d", (int)(p - "abca"), q == NULL);
		return;
	case 6: {
		char *d1, *d2, *d3;

		d1 = strdup("");
		d2 = strndup("abc", 0);
		d3 = strndup("abc", 9);
		r("dup=<%s> nd0=<%s> nd9=%s", esc(d1), esc(d2), d3);
		free(d1);
		free(d2);
		free(d3);
		return;
	}
	case 7:
		r("a_A=%d A_a=%d empty=%d", strcoll("a", "A") > 0,
		    strcoll("A", "a") < 0, strcoll("", "a") < 0);
		return;
	case 8: {
		char src[8] = "abcdefg";
		char dst[8];

		memset(dst, 'Q', sizeof dst);
		swab(src, dst, 4);
		r("n4=%s", escb(dst, 5));
		memset(dst, 'Q', sizeof dst);
		swab(src, dst, 5);
		r(" n5=%s", escb(dst, 5));
		return;
	}
	case 9:
		p = strchrnul("abc", 'z');
		q = strchrnul("abc", 'b');
		r("miss=%d hit=%d", (int)(p - "abc"), (int)(q - "abc"));
		return;
	case 10:
		r("zero=%s neg=%s", esc(strerror(0)), esc(strerror(-5)));
		return;
	case 11: {
		const char *hi1 = "\xc3\x84" "b";
		const char *hi2 = "\xc3\xa4" "B";

		r("n0=%d n1=%d hi=%d", strncasecmp("ABC", "abc", 0),
		    strncasecmp("A", "a", 1), strncasecmp(hi1, hi2, 3));
		return;
	}
	default: {
		char sp[16] = ",a,,b,";
		char *spp = sp;
		const char *tok;

		k = 0;
		while ((tok = strsep(&spp, ",")) != NULL && k < 8) {
			r("%s<%s>", k ? " " : "", esc(tok));
			k++;
		}
		r(" n=%d rest=%d", k, spp == NULL);
		return;
	}
	}
	(void)cp;
	(void)b;
}

/* ---------------- wchar 11 ---------------- */

static void
x271_wchar11(int i)
{
	wchar_t w[32], *wp;
	wchar_t wc;
	char mb[32];
	mbstate_t st;
	struct tm tm;
	FILE *f;
	size_t n, k;
	int rc, j, a;

	switch (i) {
	case 0:
		wcscpy(w, L"ab");
		wp = wcscat(w, L"cd");
		r("eq=%d w=%s", wp == w, x249_wesc(w, 8));
		return;
	case 1:
		wcscpy(w, L"ab");
		wp = wcsncat(w, L"cdef", 2);
		r("eq=%d w=%s", wp == w, x249_wesc(w, 8));
		wp = wcsncat(w, L"xyz", 0);
		r(" n0=%s", x249_wesc(w, 8));
		return;
	case 2:
		wp = wcsrchr(L"abca", L'a');
		r("last=%d", (int)(wp - L"abca"));
		wp = wcschr(L"abc", L'z');
		r(" miss=%d", wp == NULL);
		r(" nul=%d", (int)(wcschr(L"abc", 0) - L"abc"));
		return;
	case 3: {
		static const wchar_t ws2[] = L"abca";

		wp = wmemchr(ws2, L'a', 0);
		r("n0=%d", wp == NULL);
		wp = wmemchr(ws2, L'c', 4);
		r(" hit=%d miss=%d", (int)(wp - ws2),
		    wmemchr(ws2, L'z', 4) == NULL);
		return;
	}
	case 4:
		memset(&st, 0, sizeof st);
		n = mbrtowc(&wc, "\xc3", 1, &st);
		k = mbrtowc(&wc, NULL, 0, &st);
		r("half=%d reset=%d init=%d", (int)n, (int)k,
		    mbsinit(&st) != 0);
		return;
	case 5:
		memset(&st, 0, sizeof st);
		n = mbrlen("\xc3", 1, &st);
		k = mbrlen(NULL, 0, &st);
		j = (int)mbrlen("A", 1, NULL);
		r("half=%d reset=%d plain=%d", (int)n, (int)k, j);
		return;
	case 6: {
		wchar_t *we;
		double dd;

		errno = 0;
		dd = wcstod(L"1e999", &we);
		r("ovf=%d errno=%d", isinf(dd) != 0, errno);
		dd = wcstod(L"  -1.5xyz", &we);
		r(" val=%.2f end=%s", dd, x249_wesc(we, 4));
		return;
	}
	case 7: {
		wchar_t *we;
		long v1, v2, v3, v4;

		v1 = wcstol(L"0x1f", &we, 0);
		v2 = wcstol(L"0x1f", &we, 16);
		v3 = wcstol(L"101", &we, 2);
		v4 = wcstol(L"z", &we, 36);
		r("%ld %ld %ld %ld", v1, v2, v3, v4);
		return;
	}
	case 8:
		n = wcstombs(NULL, L"ab", 0);
		k = mbstowcs(NULL, "abc", 0);
		r("wc=%zu mb=%zu", n, k);
		return;
	case 9: {
		wchar_t *wbuf = NULL;
		size_t wlen = 0;
		FILE *wf = open_wmemstream(&wbuf, &wlen);

		if (!wf) { r("open failed"); return; }
		fputws(L"ab", wf);
		fflush(wf);
		r("1 len=%zu b=%s", wlen, wbuf ? x249_wesc(wbuf, 8) : "-");
		fputwc(L'X', wf);
		fclose(wf);
		r(" 2 len=%zu b=%s", wlen, wbuf ? x249_wesc(wbuf, 8) : "-");
		free(wbuf);
		return;
	}
	case 10:
		memset(w, 0, sizeof w);
		j = a = 0;
		rc = swscanf(L"12 abc", L"%d %ls", &j, w);
		r("rc=%d j=%d w=%s", rc, j, x249_wesc(w, 8));
		rc = swscanf(L"7:8", L"%d:%d", &j, &a);
		r(" two=%d %d,%d", rc, j, a);
		return;
	case 11:
		f = tmpfile();
		if (!f) { r("open failed"); return; }
		rc = fputws(L"x", f);
		j = (int)fgetc(f);
		r("put=%d get=%d err=%d", rc >= 0, j, ferror(f) != 0);
		fclose(f);
		return;
	default:
		memset(w, 0, sizeof w);
		rc = x271_vsw(w, 32, L"%d|%ls|%lc", 7, L"ab", L'Z');
		r("rc=%d w=%s", rc, x249_wesc(w, 16));
		return;
	}
	(void)tm;
	(void)mb;
	(void)wc;
}

/* ---------------- locale 17 ---------------- */

static void
x271_locale17(int i)
{
	char mb[8];
	const char *p;
	struct lconv *lc;
	locale_t loc, mod, dup, old;
	wchar_t wc;
	double dd;
	long lv;
	char *ep = NULL;
	int j, a, cg = 0, cp = 0, cc = 0, cx = 0, cb = 0, cu = 0;

	switch (i) {
	case 0:
		r("tfmt=<%s> dfmt=<%s> ampm=<%s>", esc(nl_langinfo(T_FMT)),
		    esc(nl_langinfo(D_FMT)), esc(nl_langinfo(T_FMT_AMPM)));
		r(" era=<%s> alt=<%s>", esc(nl_langinfo(ERA)),
		    esc(nl_langinfo(ALT_DIGITS)));
		return;
	case 1: {
		static const char *const ev[] = { "LC_CTYPE", "LC_NUMERIC",
		    "LC_TIME", "LC_COLLATE", "LC_MONETARY", "LC_MESSAGES" };

		for (j = 0; j < 6; j++)
			unsetenv(ev[j]);
		p = setlocale(LC_ALL, "");
		r("all=%s", p ? p : "(null)");
		setlocale(LC_ALL, "C");
		return;
	}
	case 2:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (!loc) { r("new=NULL errno=%d", errno); return; }
		mod = newlocale(LC_TIME_MASK, "C", loc);
		r("mod=%d base=%s time=%s", mod && mod != loc,
		    querylocale(LC_CTYPE_MASK, loc),
		    mod ? querylocale(LC_TIME_MASK, mod) : "-");
		if (mod)
			freelocale(mod);
		freelocale(loc);
		return;
	case 3:
		loc = duplocale(LC_GLOBAL_LOCALE);
		r("dup=%d ctype=%s", loc != NULL && loc != LC_GLOBAL_LOCALE,
		    loc ? querylocale(LC_CTYPE_MASK, loc) : "-");
		if (loc)
			freelocale(loc);
		return;
	case 4:
		for (j = 0x80; j < 0x100; j++) {
			cg += isgraph(j) != 0;
			cp += isprint(j) != 0;
			cc += iscntrl(j) != 0;
			cx += isxdigit(j) != 0;
			cb += isblank(j) != 0;
			cu += ispunct(j) != 0;
		}
		r("graph=%d print=%d cntrl=%d xdigit=%d blank=%d punct=%d",
		    cg, cp, cc, cx, cb, cu);
		return;
	case 5:
		r("up_eof=%d lo_eof=%d up=%d lo=%d hi_up=%d hi_lo=%d",
		    toupper(EOF), tolower(EOF), toupper('a'), tolower('A'),
		    toupper(0xe9), tolower(0xe9));
		return;
	case 6:
		r("ascii=%d,%d blank=%d,%d,%d xd=%d,%d", isascii(0x80) != 0,
		    isascii('A') != 0, isblank(' ') != 0, isblank('\t') != 0,
		    isblank('x') != 0, isxdigit('g') != 0, isxdigit('F') != 0);
		return;
	case 7:
		lc = localeconv();
		r("cs=<%s> ics=<%s> md=<%s> ns=<%s> ps=<%s>",
		    esc(lc->currency_symbol), esc(lc->int_curr_symbol),
		    esc(lc->mon_decimal_point), esc(lc->negative_sign),
		    esc(lc->positive_sign));
		return;
	case 8:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (!loc) { r("new=NULL errno=%d", errno); return; }
		j = strcoll_l("\xff", "a", loc);
		a = strcoll_l("a", "A", loc);
		r("hi=%d aA=%d", j > 0, a > 0);
		freelocale(loc);
		return;
	case 9:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (!loc) { r("new=NULL errno=%d", errno); return; }
		dup = duplocale(loc);
		old = uselocale(dup);
		r("q=%s cur=%d", querylocale(LC_CTYPE_MASK, loc),
		    uselocale((locale_t)0) == dup);
		uselocale(old);
		freelocale(dup);
		freelocale(loc);
		return;
	case 10:
		r("null=%d one=%d zero=%d", mblen(NULL, 0), mblen("A", 1),
		    mblen("", 1));
		return;
	case 11:
		wc = 0;
		j = mbtowc(&wc, "\xc3\xa9", 2);
		r("n=%d wc=%x", j, (unsigned)wc);
		return;
	case 12:
		memset(mb, 0, sizeof mb);
		j = wctomb(NULL, 0);
		a = wctomb(mb, L'A');
		r("null=%d A=%d b0=%d", j, a, (unsigned char)mb[0]);
		a = wctomb(mb, 0);
		r(" nul=%d b0=%d", a, (unsigned char)mb[0]);
		return;
	default:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (!loc) { r("new=NULL errno=%d", errno); return; }
		dd = strtod_l("0x1.8p3xyz", &ep, loc);
		lv = strtol_l("0x1f", &ep, 0, loc);
		r("d=%.1f l=%ld", dd, lv);
		freelocale(loc);
		return;
	}
}

/* ---------------- glob 16 ---------------- */

static void
x271_glist(glob_t *g)
{
	char lb[256];
	size_t o = 0;
	int j;

	for (j = 0; j < (int)g->gl_pathc && o < sizeof lb - 32; j++)
		o += (size_t)snprintf(lb + o, sizeof lb - o, "%s%s",
		    j ? "|" : "", g->gl_pathv[j]);
	r("n=%zu p=%s", g->gl_pathc, esc(lb));
}

static void
x271_glob16(int i)
{
	glob_t g;
	int rc, rc2;

	if (!mkcase()) { r("mkcase failed"); return; }
	x265_gsetup();
	mkdir("dir2", 0755);
	mkdir("dir1/sd", 0755);
	switch (i) {
	case 0:
		memset(&g, 0, sizeof g);
		rc = glob("zzz", GLOB_NOMAGIC, NULL, &g);
		r("lit rc=%d ", rc);
		if (rc == 0) {
			x271_glist(&g);
			globfree(&g);
		}
		memset(&g, 0, sizeof g);
		rc = glob("zzz*", GLOB_NOMAGIC, NULL, &g);
		r(" mag rc=%d nomatch=%d", rc, rc == GLOB_NOMATCH);
		return;
	case 1:
		memset(&g, 0, sizeof g);
		rc = glob(".*", 0, NULL, &g);
		r("rc=%d ", rc);
		if (rc == 0) {
			x271_glist(&g);
			globfree(&g);
		}
		return;
	case 2:
		memset(&g, 0, sizeof g);
		rc = glob("*/", 0, NULL, &g);
		r("rc=%d ", rc);
		if (rc == 0) {
			x271_glist(&g);
			globfree(&g);
		}
		return;
	case 3:
		memset(&g, 0, sizeof g);
		rc = glob("a/b", 0, NULL, &g);
		r("file rc=%d nomatch=%d", rc, rc == GLOB_NOMATCH);
		memset(&g, 0, sizeof g);
		rc = glob("dir1/x/y", 0, NULL, &g);
		r(" deep rc=%d nomatch=%d", rc, rc == GLOB_NOMATCH);
		return;
	case 4:
		memset(&g, 0, sizeof g);
		rc = glob("[a-c]", 0, NULL, &g);
		r("rc=%d ", rc);
		if (rc == 0) {
			x271_glist(&g);
			globfree(&g);
		}
		return;
	case 5:
		memset(&g, 0, sizeof g);
		rc = glob("[!a-c]*", 0, NULL, &g);
		r("rc=%d ", rc);
		if (rc == 0) {
			x271_glist(&g);
			globfree(&g);
		}
		return;
	case 6:
		memset(&g, 0, sizeof g);
		rc = glob("{a}", GLOB_BRACE, NULL, &g);
		r("one rc=%d ", rc);
		if (rc == 0) {
			x271_glist(&g);
			globfree(&g);
		}
		memset(&g, 0, sizeof g);
		rc = glob("{zz}", GLOB_BRACE, NULL, &g);
		r(" miss rc=%d nomatch=%d", rc, rc == GLOB_NOMATCH);
		return;
	case 7:
		memset(&g, 0, sizeof g);
		rc = glob("{a,{b,ab}}", GLOB_BRACE, NULL, &g);
		r("rc=%d ", rc);
		if (rc == 0) {
			x271_glist(&g);
			globfree(&g);
		}
		return;
	case 8:
		memset(&g, 0, sizeof g);
		g.gl_offs = 2;
		rc = glob("a", GLOB_DOOFFS, NULL, &g);
		rc2 = glob("b", GLOB_DOOFFS | GLOB_APPEND, NULL, &g);
		r("rc=%d,%d n=%zu o=%d,%d p2=%s p3=%s", rc, rc2,
		    g.gl_pathc, g.gl_pathv[0] == NULL,
		    g.gl_pathv[1] == NULL, g.gl_pathv[2], g.gl_pathv[3]);
		globfree(&g);
		return;
	case 9:
		memset(&g, 0, sizeof g);
		rc = glob("~nosuchuser", GLOB_TILDE, NULL, &g);
		r("rc=%d nomatch=%d n=%zu", rc, rc == GLOB_NOMATCH,
		    rc == 0 ? g.gl_pathc : 0);
		if (rc == 0)
			globfree(&g);
		return;
	case 10:
		memset(&g, 0, sizeof g);
		rc = glob("zzz", GLOB_NOCHECK | GLOB_MARK, NULL, &g);
		r("rc=%d n=%zu p=%s", rc, g.gl_pathc,
		    g.gl_pathc ? g.gl_pathv[0] : "-");
		if (rc == 0)
			globfree(&g);
		return;
	case 11:
		memset(&g, 0, sizeof g);
		rc = glob("a?", 0, NULL, &g);
		r("rc=%d ", rc);
		if (rc == 0) {
			x271_glist(&g);
			globfree(&g);
		}
		memset(&g, 0, sizeof g);
		rc = glob("?b", 0, NULL, &g);
		r(" two rc=%d ", rc);
		if (rc == 0) {
			x271_glist(&g);
			globfree(&g);
		}
		return;
	case 12:
		memset(&g, 0, sizeof g);
		rc = glob("dir1/*", GLOB_MARK, NULL, &g);
		r("rc=%d ", rc);
		if (rc == 0) {
			x271_glist(&g);
			globfree(&g);
		}
		return;
	default:
		memset(&g, 0, sizeof g);
		rc = glob("*/x", 0, NULL, &g);
		r("rc=%d ", rc);
		if (rc == 0) {
			x271_glist(&g);
			globfree(&g);
		}
		return;
	}
}

/* ---------------- time 10 ---------------- */

static void
x271_time10(int i)
{
	struct tm tm, tm2, out;
	struct timespec ts;
	time_t t, t2;
	char b[128];
	const char *p;
	size_t n;
	int rc;

	switch (i) {
	case 0:
		x261_tm(&tm, 2024, 3, 5, 14, 7, 9);
		mktime(&tm);
		n = strftime(b, sizeof b, "%Ey|%OH|%OS", &tm);
		r("n=%zu b=%s", n, esc(b));
		return;
	case 1:
		t = 0;
		gmtime_r(&t, &tm);
		n = strftime(b, sizeof b, "%z|%Z", &tm);
		r("n=%zu b=%s", n, esc(b));
		return;
	case 2:
		memset(&tm, 0, sizeof tm);
		p = strptime("060", "%j", &tm);
		r("rest=<%s> yday=%d mon=%d mday=%d", p ? p : "-",
		    tm.tm_yday, tm.tm_mon, tm.tm_mday);
		return;
	case 3:
		memset(&tm, 0, sizeof tm);
		p = strptime("2024 09", "%Y %U", &tm);
		r("rest=<%s> y=%d yday=%d wday=%d", p ? p : "-",
		    tm.tm_year + 1900, tm.tm_yday, tm.tm_wday);
		return;
	case 4:
		memset(&tm, 0, sizeof tm);
		p = strptime("UTC", "%Z", &tm);
		r("rest=<%s> isdst=%d off=%ld", p ? p : "-", tm.tm_isdst,
		    (long)tm.tm_gmtoff);
		return;
	case 5:
		memset(&tm, 0, sizeof tm);
		p = strptime("2024-xx", "%Y-%m", &tm);
		r("bad=%d", p == NULL);
		p = strptime("2024-01-xx", "%Y-%m-%d", &tm);
		r(" part=%d y=%d", p == NULL, tm.tm_year + 1900);
		return;
	case 6:
		t = 1234567890;
		rc = gmtime_r(&t, &tm) == &tm;
		{
			int rc2 = localtime_r(&t, &tm2) == &tm2;

			r("g=%d l=%d", rc, rc2);
		}
		return;
	case 7:
		setenv("TZ", "UTC0", 1);
		tzset();
		t = 0;
		r("ctime=%s", esc(ctime(&t)));
		return;
	case 8:
		x261_tm(&tm, 99, 1, 1, 0, 0, 0);
		mktime(&tm);
		strftime(b, sizeof b, "%C|%y", &tm);
		r("y99=%s", esc(b));
		x261_tm(&tm, 2000, 1, 1, 0, 0, 0);
		mktime(&tm);
		strftime(b, sizeof b, "%C|%y", &tm);
		r(" y2000=%s", esc(b));
		return;
	case 9:
		ts.tv_sec = 0;
		ts.tv_nsec = -1;
		rc = nanosleep(&ts, NULL);
		r("neg=%d errno=%d", rc, errno);
		errno = 0;
		ts.tv_sec = 0;
		ts.tv_nsec = 1000000000L;
		rc = nanosleep(&ts, NULL);
		r(" big=%d errno=%d", rc, errno);
		return;
	case 10:
		memset(&ts, 0, sizeof ts);
		rc = clock_getres(CLOCK_REALTIME, &ts);
		r("rc=%d range=%d", rc, ts.tv_sec == 0 && ts.tv_nsec > 0 &&
		    ts.tv_nsec < 1000000000L);
		memset(&ts, 0, sizeof ts);
		rc = clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
		r(" cpu=%d sane=%d", rc, ts.tv_sec >= 0 && ts.tv_nsec >= 0);
		return;
	case 11:
		setenv("TZ", "UTC0", 1);
		tzset();
		x261_tm(&tm, 1969, 12, 31, 23, 59, 59);
		t = mktime(&tm);
		x261_tm(&tm, 1969, 12, 31, 23, 59, 58);
		t2 = mktime(&tm);
		r("t=%lld t2=%lld", (long long)t, (long long)t2);
		return;
	case 12:
		x261_tm(&tm, 2016, 12, 31, 23, 59, 60);
		t = timegm(&tm);
		x261_tm(&tm, 2017, 1, 1, 0, 0, 0);
		t2 = timegm(&tm);
		r("t=%lld next=%lld", (long long)t, (long long)t2);
		return;
	default:
		setenv("TZ", "EST5", 1);
		tzset();
		t = 1700000000;
		localtime_r(&t, &tm);
		n = strftime(b, sizeof b, "%s", &tm);
		r("n=%zu b=%s", n, esc(b));
		setenv("TZ", "UTC0", 1);
		tzset();
		return;
	}
	(void)out;
}

/* ---------------- scanf 11 ---------------- */

static void
x271_scanf11(int i)
{
	char s1[16];
	wchar_t ws[8];
	double d = 0, e = 0;
	int rc, a, c, v, n1;
	void *pv;

	switch (i) {
	case 0:
		rc = sscanf("a%b", "a%%b");
		a = sscanf("%", "%%");
		r("pct=%d lit=%d", rc, a);
		return;
	case 1: {
		double g = 0;

		rc = sscanf("1.5 2e2 -0.25", "%lf %le %lg", &d, &e, &g);
		r("rc=%d %.2f %.2f %.2f", rc, d, e, g);
		return;
	}
	case 2:
		v = a = -1;
		rc = sscanf("0xzz", "%i%n", &v, &a);
		r("rc=%d v=%d n=%d", rc, v, a);
		rc = sscanf("0x10", "%i%n", &v, &a);
		r(" hex rc=%d v=%d n=%d", rc, v, a);
		return;
	case 3:
		memset(s1, 0, sizeof s1);
		rc = sscanf("  ab  cd", "%s", s1);
		r("rc=%d s=%s", rc, s1);
		return;
	case 4:
		memset(s1, 0, sizeof s1);
		rc = sscanf("abcdef", "%3[a-c]", s1);
		r("rc=%d s=%s", rc, s1);
		rc = sscanf("xyz", "%[a-c]", s1);
		r(" miss rc=%d", rc);
		return;
	case 5: {
		char cc = 0;

		rc = sscanf("", "%c", &cc);
		r("empty=%d c=%d", rc, cc);
		rc = sscanf("a", "%c", &cc);
		r(" one=%d c=%c", rc, cc);
		return;
	}
	case 6:
		n1 = -1;
		rc = sscanf("abc", "%n", &n1);
		r("rc=%d n=%d", rc, n1);
		return;
	case 7:
		a = c = 0;
		rc = sscanf("12 ", "%d %d", &a, &c);
		r("trail=%d %d,%d", rc, a, c);
		rc = sscanf("12 x", "%d %d", &a, &c);
		r(" tail=%d %d,%d", rc, a, c);
		return;
	case 8:
		rc = sscanf("inf nan", "%lf %lf", &d, &e);
		r("rc=%d a=%d b=%d", rc, isinf(d) != 0, isnan(e) != 0);
		return;
	case 9:
		pv = (void *)1;
		rc = sscanf("0x0", "%p", &pv);
		r("rc=%d null=%d", rc, pv == NULL);
		return;
	case 10: {
		char *mp = NULL;

		rc = sscanf("abcdef", "%3ms", &mp);
		r("rc=%d p=%s", rc, mp ? esc(mp) : "-");
		free(mp);
		return;
	}
	case 11:
		memset(ws, 0, sizeof ws);
		rc = sscanf("abcd", "%3lc", ws);
		r("rc=%d w=%x,%x,%x", rc, (unsigned)ws[0], (unsigned)ws[1],
		    (unsigned)ws[2]);
		return;
	case 12:
		v = 0;
		rc = sscanf(" \t\n 7", "  %d", &v);
		r("rc=%d v=%d", rc, v);
		return;
	default: {
		FILE *f = fmemopen((void *)"5:6", 3, "r");
		int v1 = 0, v2 = 0;

		if (!f) { r("open failed"); return; }
		rc = x271_vfs(f, "%d:%d", &v1, &v2);
		r("rc=%d v=%d,%d", rc, v1, v2);
		fclose(f);
		return;
	}
	}
}

/* ---------------- ndbm 6 ---------------- */

static void
x271_ndbm6(int i)
{
	DBM *d;
	datum k, got;
	static char bigv[20000];
	char bigk[1000], kb[16];
	int rc, j, sum;

	if (!mkcase()) { r("mkcase failed"); return; }
	switch (i) {
	case 0:
		d = dbm_open("t0", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		k = dbm_firstkey(d);
		r("first=%d", k.dptr == NULL);
		k = dbm_nextkey(d);
		r(" next=%d", k.dptr == NULL);
		dbm_close(d);
		return;
	case 1:
		d = dbm_open("t1", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("k"), x239_k("v"), DBM_INSERT);
		k = dbm_firstkey(d);
		r("first=%s", x239_datum(k));
		k = dbm_nextkey(d);
		r(" next=%d", k.dptr == NULL);
		dbm_close(d);
		return;
	case 2:
		d = dbm_open("t2", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		rc = dbm_store(d, x239_k("k"), x239_k("v"), DBM_INSERT);
		rc = dbm_store(d, x239_k("k"), x239_k("vvvv"), DBM_REPLACE);
		got = dbm_fetch(d, x239_k("k"));
		r("rc=%d size=%d got=%s", rc, got.dsize, x239_datum(got));
		dbm_close(d);
		return;
	case 3:
		d = dbm_open("t3", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		errno = 0;
		rc = dbm_delete(d, x239_k("nope"));
		r("rc=%d errno=%d", rc, errno);
		rc = dbm_delete(d, x239_k("nope"));
		r(" again=%d", rc);
		dbm_close(d);
		return;
	case 4:
		d = dbm_open("t4", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		for (j = 0; j < 3; j++) {
			snprintf(kb, sizeof kb, "k%d", j);
			dbm_store(d, x239_k(kb), x239_k("v"), DBM_INSERT);
		}
		dbm_close(d);
		d = dbm_open("t4", O_RDONLY, 0);
		if (!d) { r("reopen=NULL errno=%d", errno); return; }
		sum = 0;
		j = 0;
		for (k = dbm_firstkey(d); k.dptr != NULL; k = dbm_nextkey(d)) {
			sum += k.dptr[k.dsize - 1] - '0';
			j++;
		}
		r("n=%d sum=%d", j, sum);
		dbm_close(d);
		return;
	case 5: {
		struct stat sb;
		int fd;

		d = dbm_open("t5", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("k"), x239_k("v"), DBM_INSERT);
		fd = dbm_dirfno(d);
		rc = fd >= 0 && fstat(fd, &sb) == 0;
		r("ok=%d stat=%d reg=%d", fd >= 0, rc,
		    rc && S_ISREG(sb.st_mode));
		dbm_close(d);
		return;
	}
	case 6:
		d = dbm_open("t6", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		memset(bigv, 'W', sizeof bigv);
		rc = dbm_store(d, x239_k("big"), x239_kd(bigv, sizeof bigv),
		    DBM_INSERT);
		got = dbm_fetch(d, x239_k("big"));
		r("rc=%d size=%d ok=%d", rc, got.dsize, got.dptr &&
		    got.dptr[0] == 'W' && got.dptr[got.dsize - 1] == 'W');
		dbm_close(d);
		return;
	case 7:
		d = dbm_open("t7", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		memset(bigk, 'J', sizeof bigk);
		rc = dbm_store(d, x239_kd(bigk, sizeof bigk), x239_k("v"),
		    DBM_INSERT);
		got = dbm_fetch(d, x239_kd(bigk, sizeof bigk));
		r("rc=%d got=%s", rc, x239_datum(got));
		dbm_close(d);
		return;
	case 8:
		d = dbm_open("t8", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("abc"), x239_k("v"), DBM_INSERT);
		got = dbm_fetch(d, x239_k("abcd"));
		r("long=%d", got.dptr == NULL);
		got = dbm_fetch(d, x239_k("ab"));
		r(" short=%d", got.dptr == NULL);
		dbm_close(d);
		return;
	default:
		d = dbm_open("t9", O_RDWR | O_CREAT, 0644);
		if (!d) { r("open=NULL errno=%d", errno); return; }
		dbm_store(d, x239_k("k"), x239_k("v"), DBM_INSERT);
		dbm_close(d);
		d = dbm_open("t9", O_RDONLY, 0);
		if (!d) { r("reopen=NULL errno=%d", errno); return; }
		errno = 0;
		rc = dbm_store(d, x239_k("k"), x239_k("w"), DBM_REPLACE);
		r("rc=%d errno=%d", rc, errno);
		got = dbm_fetch(d, x239_k("k"));
		r(" got=%s", x239_datum(got));
		dbm_close(d);
		return;
	}
}

/* ---------------- regex 17 ---------------- */

static void
x271_regex17(int i)
{
	regex_t re;
	regmatch_t m[5];
	int rc, x, y;

	switch (i) {
	case 0:
		rc = regcomp(&re, "*a^b$c", 0);
		if (rc) { r("comp=%d", rc); return; }
		x = regexec(&re, "*a^b$c", 0, NULL, 0);
		y = regexec(&re, "a^b", 0, NULL, 0);
		r("m=%d miss=%d", x, y);
		regfree(&re);
		return;
	case 1:
		rc = regcomp(&re, "a\\{2,3\\}", 0);
		if (rc) { r("comp=%d", rc); return; }
		r("m2=%d m3=%d m4=%d", regexec(&re, "aa", 0, NULL, 0),
		    regexec(&re, "aaa", 0, NULL, 0),
		    regexec(&re, "aaaa", 0, NULL, 0));
		regfree(&re);
		return;
	case 2:
		rc = regcomp(&re, "\\(a\\(b\\)\\)\\2\\1", 0);
		if (rc) { r("comp=%d", rc); return; }
		r("m=%d miss=%d", regexec(&re, "abbab", 0, NULL, 0),
		    regexec(&re, "abab", 0, NULL, 0));
		regfree(&re);
		return;
	case 3: {
		char pat[8] = "^ab$X";

		memset(&re, 0, sizeof re);
		re.re_endp = pat + 4;
		rc = regcomp(&re, pat, REG_PEND);
		if (rc) { r("comp=%d", rc); return; }
		r("ab=%d abc=%d", regexec(&re, "ab", 0, NULL, 0),
		    regexec(&re, "abc", 0, NULL, 0));
		regfree(&re);
		return;
	}
	case 4: {
		static const struct { const char *pat, *str; } cls[] = {
			{ "[[:blank:]]", "\t" }, { "[[:cntrl:]]", "\001" },
			{ "[[:punct:]]", "!" }, { "[[:xdigit:]]", "f" },
			{ "[[:print:]]", " " }, { "[[:graph:]]", "~" },
		};
		int mask = 0;

		for (x = 0; x < 6; x++) {
			if (regcomp(&re, cls[x].pat, REG_EXTENDED) != 0)
				continue;
			if (regexec(&re, cls[x].str, 0, NULL, 0) == 0)
				mask |= 1 << x;
			regfree(&re);
		}
		r("mask=%x", mask);
		return;
	}
	case 5:
		rc = regcomp(&re, "[[.a.]]", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		x = regexec(&re, "a", 0, NULL, 0);
		regfree(&re);
		rc = regcomp(&re, "[[=a=]]", REG_EXTENDED);
		y = regexec(&re, "a", 0, NULL, 0);
		r("coll=%d eq=%d", x, y);
		regfree(&re);
		return;
	case 6:
		rc = regcomp(&re, "[^a]", REG_EXTENDED | REG_NEWLINE);
		if (rc) { r("comp=%d", rc); return; }
		x = regexec(&re, "\n", 0, NULL, 0);
		y = regexec(&re, "b", 0, NULL, 0);
		regfree(&re);
		rc = regcomp(&re, "^b", REG_EXTENDED | REG_NEWLINE);
		r("neg=%d,%d line=%d", x, y, regexec(&re, "a\nb", 0, NULL, 0));
		regfree(&re);
		return;
	case 7:
		rc = regcomp(&re, "(|a)", REG_EXTENDED);
		r("comp=%d", rc);
		if (rc == 0) {
			memset(m, -1, sizeof m);
			x = regexec(&re, "b", 2, m, 0);
			r(" 0=%d-%d 1=%d-%d", (int)m[0].rm_so,
			    (int)m[0].rm_eo, (int)m[1].rm_so, (int)m[1].rm_eo);
			regfree(&re);
		}
		rc = regcomp(&re, "(a|)", REG_EXTENDED);
		r(" alt comp=%d", rc);
		if (rc == 0) {
			memset(m, -1, sizeof m);
			x = regexec(&re, "b", 2, m, 0);
			r("  x=%d 1=%d-%d", x, (int)m[1].rm_so,
			    (int)m[1].rm_eo);
			regfree(&re);
		}
		return;
	case 8:
		rc = regcomp(&re, "b$", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		x = regexec(&re, "ab", 0, NULL, 0);
		y = regexec(&re, "ab", 0, NULL, REG_NOTEOL);
		regfree(&re);
		rc = regcomp(&re, "b$", REG_EXTENDED | REG_NEWLINE);
		r("eol=%d noteol=%d nl=%d", x, y,
		    regexec(&re, "ab\n", 0, NULL, 0));
		regfree(&re);
		return;
	case 9:
		rc = regcomp(&re, "(a)\\1{2}", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		r("m=%d miss=%d", regexec(&re, "aaa", 0, NULL, 0),
		    regexec(&re, "aa", 0, NULL, 0));
		regfree(&re);
		return;
	case 10:
		rc = regcomp(&re, "b", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		memset(m, 0, sizeof m);
		m[0].rm_so = 2;
		m[0].rm_eo = 2;
		x = regexec(&re, "abc", 1, m, REG_STARTEND);
		r("empty=%d", x);
		memset(m, 0, sizeof m);
		m[0].rm_so = 1;
		m[0].rm_eo = 3;
		x = regexec(&re, "abc", 1, m, REG_STARTEND);
		r(" win=%d so=%d eo=%d", x, (int)m[0].rm_so,
		    (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 11:
		rc = regcomp(&re, "(a)\\1", REG_EXTENDED | REG_ICASE);
		if (rc) { r("comp=%d", rc); return; }
		r("m=%d miss=%d", regexec(&re, "aA", 0, NULL, 0),
		    regexec(&re, "ab", 0, NULL, 0));
		regfree(&re);
		return;
	case 12:
		rc = regcomp(&re, "[[:alpha:][:digit:]]+", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		x = regexec(&re, "a1Z", 0, NULL, 0);
		y = regexec(&re, "-", 0, NULL, 0);
		r("m=%d miss=%d", x, y);
		regfree(&re);
		return;
	default:
		rc = regcomp(&re, "(a|ab)(c|bcd)", REG_EXTENDED);
		if (rc) { r("comp=%d", rc); return; }
		memset(m, -1, sizeof m);
		x = regexec(&re, "abcd", 3, m, 0);
		r("x=%d 0=%d-%d 1=%d-%d 2=%d-%d", x, (int)m[0].rm_so,
		    (int)m[0].rm_eo, (int)m[1].rm_so, (int)m[1].rm_eo,
		    (int)m[2].rm_so, (int)m[2].rm_eo);
		regfree(&re);
		return;
	}
}

/* ---------------- sym 3 ---------------- */

static void
x271_sym3(int i)
{
	static const char *const g0[] = { "fdopen", "fileno", "fseeko",
	    "ftello", "flockfile", "funlockfile", "ftrylockfile", "setbuffer" };
	static const char *const g1[] = { "getw", "putw", "getc_unlocked",
	    "putc_unlocked", "fgetln", "fpurge", "setlinebuf", "__sflush" };
	static const char *const g2[] = { "memccpy", "swab", "strtok_r",
	    "strsep", "strcoll", "strxfrm", "strsignal", "strcasecmp" };
	static const char *const g3[] = { "wcscoll", "wcsxfrm", "wmemchr",
	    "wmemcmp", "wmemmove", "wcpncpy", "wcpcpy", "wcsnlen" };
	static const char *const g4[] = { "mbrlen", "mbrtowc", "wcrtomb",
	    "mbsrtowcs", "wcsrtombs", "mbstowcs", "wcstombs", "mbtowc" };
	static const char *const g5[] = { "clock_getres", "nanosleep",
	    "strftime_l", "wcsftime_l", "localtime_r", "gmtime_r",
	    "time2posix", "posix2time" };
	static const char *const g6[] = { "dbm_firstkey", "dbm_nextkey",
	    "dbm_error", "dbm_clearerr", "dbm_dirfno", "dbm_pagfno" };
	static const char *const g7[] = { "random", "srandom", "initstate",
	    "setstate", "drand48", "lrand48", "mrand48", "srand48" };
	static const char *const g8[] = { "qsort", "bsearch", "lsearch",
	    "lfind", "insque", "remque", "mergesort", "heapsort" };
	static const char *const g9[] = { "basename", "dirname", "fnmatch",
	    "glob", "globfree", "wordexp", "wordfree", "realpath" };
	static const char *const g10[] = { "setenv", "unsetenv", "getenv",
	    "putenv", "issetugid", "sysconf", "pathconf", "confstr" };
	static const char *const g11[] = { "signal", "sigaction", "raise",
	    "psignal", "strsignal", "siginterrupt", "sigblock", "sigmask" };
	static const char *const g12[] = { "printf", "fprintf", "sprintf",
	    "snprintf", "vprintf", "vfprintf", "vsprintf", "vsnprintf" };
	const char *const *v;
	int n;

	switch (i) {
	case 0: v = g0; n = 8; break;
	case 1: v = g1; n = 8; break;
	case 2: v = g2; n = 8; break;
	case 3: v = g3; n = 8; break;
	case 4: v = g4; n = 8; break;
	case 5: v = g5; n = 8; break;
	case 6: v = g6; n = 6; break;
	case 7: v = g7; n = 8; break;
	case 8: v = g8; n = 8; break;
	case 9: v = g9; n = 8; break;
	case 10: v = g10; n = 8; break;
	case 11: v = g11; n = 8; break;
	default: v = g12; n = 8; break;
	}
	x265_symset(v, n);
}

/* ---------------- registration ---------------- */

static void
c271_register(void)
{
	int i;

	c265_register();
	for (i = 0; i < 13; i++)
		addf("stdio17", i, x271_stdio17);
	for (i = 0; i < 13; i++)
		addf("string10", i, x271_string10);
	for (i = 0; i < 13; i++)
		addf("wchar11", i, x271_wchar11);
	for (i = 0; i < 14; i++)
		addf("locale17", i, x271_locale17);
	for (i = 0; i < 14; i++)
		addf("glob16", i, x271_glob16);
	for (i = 0; i < 14; i++)
		addf("time10", i, x271_time10);
	for (i = 0; i < 14; i++)
		addf("scanf11", i, x271_scanf11);
	for (i = 0; i < 10; i++)
		addf("ndbm6", i, x271_ndbm6);
	for (i = 0; i < 14; i++)
		addf("regex17", i, x271_regex17);
	for (i = 0; i < 13; i++)
		addf("sym3", i, x271_sym3);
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
		fprintf(stderr, "C271: cannot create work dir\n");
		return 2;
	}
	c271_register();

	if (!check) {
		const char *only = getenv("C271_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c271.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C271: cannot open golden %s\n", argv[2]);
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

				snprintf(key, sizeof key, "c271.%s",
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
					printf("C271-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C271-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C271-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C271-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
