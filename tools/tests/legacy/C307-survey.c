/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C307: libsystem_c breadth 27.  Extends C301 with fresh corners in the
 * remaining libsystem_c families.  The C301 corpus is included unchanged
 * (C307-build.sh generates a copy with its main renamed) and its families
 * are registered first.  Usage as C230: no args prints c307.<case>=<value>
 * lines for the libc it is linked against; "--check <golden>" compares them.
 */
#include <dlfcn.h>
#include <monetary.h>
#include <pthread.h>
#include <search.h>
#include <spawn.h>
#include "C301-survey-inc.c"

/* ---------------- C307 families ---------------- */

/* ---------------- printf19 ---------------- */

static void
x307_printf19(int i)
{
	char b[512];
	int c;

	switch (i) {
	case 0:
		c = snprintf(b, sizeof b, "%2$*1$d", 5, 42);
		r("a rc=%d b=[%s] ", c, b);
		c = snprintf(b, sizeof b, "%1$*2$d", 42, 5);
		r("b rc=%d b=[%s] ", c, b);
		c = snprintf(b, sizeof b, "%3$s-%1$d-%2$c", 7, 'x', "ab");
		r("c rc=%d b=[%s] ", c, b);
		c = snprintf(b, sizeof b, "%1$d %1$d %2$s", 9, "z");
		r("d rc=%d b=[%s]", c, b);
		return;
	case 1: {
		int n1 = -1, n2 = -1;
		signed char n3 = -1;
		short n4 = -1;
		long n5 = -1;
		long long n6 = -1;
		intmax_t n7 = -1;
		size_t n8 = 0;
		ptrdiff_t n9 = -1;

		c = snprintf(b, sizeof b, "ab%ncd%n", &n1, &n2);
		r("a rc=%d n1=%d n2=%d ", c, n1, n2);
		c = snprintf(b, sizeof b, "12%hhn34%hn56%ln78%lln90%jn12%zn34%tn",
		    &n3, &n4, &n5, &n6, &n7, &n8, &n9);
		r("b rc=%d n=%d,%d,%ld,%lld,%jd,%zu,%td", c, (int)n3,
		    (int)n4, n5, n6, n7, n8, n9);
		return;
	}
	case 2:
		c = snprintf(b, sizeof b, "[%s][%10s][%.2s][%.0s]", (char *)NULL,
		    (char *)NULL, (char *)NULL, (char *)NULL);
		r("a rc=%d b=%s ", c, b);
		c = snprintf(b, sizeof b, "[%p][%p]", (void *)NULL, (void *)NULL);
		r("b rc=%d b=%s ", c, b);
		c = snprintf(b, sizeof b, "%5.3s|%-5.3s|", "abcdef", "abcdef");
		r("c rc=%d b=[%s]", c, b);
		return;
	case 3:
		c = snprintf(b, sizeof b, "[%200.3s]", "abcdef");
		r("a rc=%d len=%zu tail=[%s] ", c, strlen(b), b + 196);
		c = snprintf(b, sizeof b, "[%*d][%*d]", -6, 42, 6, -42);
		r("b rc=%d b=%s ", c, b);
		c = snprintf(b, sizeof b, "[%.*d][%.*s]", -1, 7, -1, "ab");
		r("c rc=%d b=%s ", c, b);
		c = snprintf(b, sizeof b,
		    "[%0-5d][%05.2d][%+.5d][% .5d][%#.5o][%#08x]", 42, 3, 3, 3,
		    8, 0x2a);
		r("d rc=%d b=%s", c, b);
		return;
	case 4:
		c = snprintf(b, sizeof b, "%.0f|%.0f|%.0f|%.0f|%.1f|%.1f", 0.5,
		    1.5, 2.5, -0.5, 0.25, 0.35);
		r("a rc=%d b=%s ", c, b);
		c = snprintf(b, sizeof b, "%.2f|%.20f|%.3g|%.3g", 2.675, 0.1,
		    999.5, 0.0009995);
		r("b rc=%d b=%s ", c, b);
		c = snprintf(b, sizeof b, "%e|%g|%g", (double)DBL_MAX,
		    (double)DBL_MAX, (double)DBL_MIN);
		r("c rc=%d b=%s", c, b);
		return;
	case 5:
		c = snprintf(b, sizeof b, "%a|%#a|%a|%a|%a", 0.0, 1.0, -0.0,
		    (double)DBL_TRUE_MIN, (double)DBL_MAX);
		r("a rc=%d b=%s ", c, b);
		c = snprintf(b, sizeof b, "%.0a|%.2a|%.2La|%La", 1.5, 0.1,
		    1.25L, 2.0L);
		r("b rc=%d b=%s", c, b);
		return;
	default:
		memset(b, 'Q', sizeof b);
		c = snprintf(b, sizeof b, "[%3c][%-3c]", 0, 'A');
		r("a rc=%d len=%zu b1=%d b4=%d ", c, strlen(b), b[1], b[4]);
		c = snprintf(b, sizeof b, "[%lc][%3lc]", (wint_t)L'Z',
		    (wint_t)L'y');
		r("b rc=%d b=%s", c, b);
		return;
	}
}

/* ---------------- scanf16 ---------------- */

static void
x307_scanf16(int i)
{
	char a[16], a2[16], s1[16];
	int rc;

	switch (i) {
	case 0: {
		char s2[16] = {0};
		int v = -1, nn = -1;

		rc = sscanf("abcdef", "%3[a-f]%n", s2, &nn);
		r("a rc=%d s=%s n=%d ", rc, s2, nn);
		rc = sscanf("abc]def", "%[^]]", s2);
		r("b rc=%d s=%s ", rc, s2);
		rc = sscanf("12 34", "%d %n%d", &v, &nn, &v);
		r("c rc=%d v=%d n=%d", rc, v, nn);
		return;
	}
	case 1:
		memset(a, 0, sizeof a);
		rc = sscanf("abcD ef", "%[a-z]", a);
		r("a rc=%d a=%s ", rc, a);
		memset(a, 0, sizeof a);
		memset(a2, 0, sizeof a2);
		rc = sscanf("abcD ef", "%[^ ]%*[ ]%[^ ]", a, a2);
		r("b rc=%d a=%s b=%s ", rc, a, a2);
		memset(a, 0, sizeof a);
		rc = sscanf("]x-", "%[]x-]", a);
		r("c rc=%d a=%s ", rc, a);
		a[0] = '?';
		rc = sscanf("ABC", "%[a-z]", a);
		r("d rc=%d a0=%d", rc, a[0]);
		return;
	case 2: {
		int d = 0, i2 = 0, o = 0, x = 0;
		unsigned u = 0;

		rc = sscanf("0x1f 010 42", "%i %i %i", &d, &i2, &o);
		r("a rc=%d v=%d,%d,%d ", rc, d, i2, o);
		rc = sscanf("17 010 -1", "%x %o %u", &x, &o, &u);
		r("b rc=%d x=%d o=%d u=%u ", rc, x, o, u);
		rc = sscanf("0xg", "%x", &x);
		r("c rc=%d x=%d ", rc, x);
		rc = sscanf("123456", "%3d%2d", &d, &i2);
		r("d rc=%d d=%d i=%d", rc, d, i2);
		return;
	}
	case 3: {
		double d1 = 0, d2 = 0;
		float f1 = 0;
		long double ld = 0;

		rc = sscanf("1.5e3 -0.25", "%lf %lf", &d1, &d2);
		r("a rc=%d d=%g,%g ", rc, d1, d2);
		rc = sscanf("0x1p3", "%la", &d1);
		r("b rc=%d d=%a ", rc, d1);
		rc = sscanf("inf -nan", "%f %lf", &f1, &d2);
		r("c rc=%d f=%f d=%f ", rc, f1, d2);
		rc = sscanf("2.5", "%Lf", &ld);
		r("d rc=%d ld=%Lf", rc, ld);
		return;
	}
	case 4: {
		int a3 = 0, nn = -1;

		rc = sscanf("a=1", "a=%d", &a3);
		r("a rc=%d a=%d ", rc, a3);
		rc = sscanf("a=1", "b=%d", &a3);
		r("b rc=%d ", rc);
		rc = sscanf("", "%d", &a3);
		r("c rc=%d ", rc);
		rc = sscanf("  ", "%d", &a3);
		r("d rc=%d ", rc);
		rc = sscanf("1 ", "%d %d", &a3, &a3);
		r("e rc=%d ", rc);
		rc = sscanf("abc", "%d%n", &a3, &nn);
		r("f rc=%d n=%d", rc, nn);
		return;
	}
	case 5: {
		int n1 = -1, n2 = -1, v = 0;

		rc = sscanf("abc 12", "%*3c%n %d%n", &n1, &v, &n2);
		r("a rc=%d n1=%d v=%d n2=%d ", rc, n1, v, n2);
		rc = sscanf("12 34", "%2d%n%*[ ]%n", &v, &n1, &n2);
		r("b rc=%d v=%d n1=%d n2=%d", rc, v, n1, n2);
		return;
	}
	default: {
		char c1[4] = {0};

		rc = sscanf(" x", "%c", c1);
		r("a rc=%d c=%d ", rc, c1[0]);
		memset(s1, 0, sizeof s1);
		rc = sscanf("hello world", "%5s", s1);
		r("b rc=%d s=%s ", rc, s1);
		rc = sscanf("", "%c", c1);
		r("c rc=%d ", rc);
		rc = sscanf("ab", "%c%c%c", &c1[0], &c1[1], &c1[2]);
		r("d rc=%d", rc);
		return;
	}
	}
}

/* ---------------- stdio19 ---------------- */

struct x307_cookie {
	int reads, seeks, closes;
};

static int
x307_funread_err(void *c, char *buf, int n)
{
	struct x307_cookie *k = c;

	k->reads++;
	if (n <= 0)
		return 0;
	buf[0] = 'x';
	if (n > 1)
		buf[1] = 'y';
	return n > 1 ? 2 : 1;
}

static fpos_t
x307_funseek_err(void *c, fpos_t off, int whence)
{
	struct x307_cookie *k = c;

	(void)off;
	(void)whence;
	k->seeks++;
	return -1;
}

static int
x307_funclose_cnt(void *c)
{
	struct x307_cookie *k = c;

	k->closes++;
	return 0;
}

static void
x307_stdio19(int i)
{
	FILE *f;
	char buf[16], rd[8];
	size_t k;

	switch (i) {
	case 0:
		memset(buf, 'Z', sizeof buf);
		f = fmemopen(buf, 8, "w");
		r("open=%d ", f != NULL);
		if (!f)
			return;
		fputs("abcd", f);
		r("flush=%d ", fflush(f));
		r("tell=%ld ", ftell(f));
		fclose(f);
		r("after=%d,%d,%d,%d,%d", buf[0], buf[1], buf[2], buf[3],
		    buf[4]);
		return;
	case 1:
		memset(buf, 0, sizeof buf);
		memcpy(buf, "abc", 3);
		f = fmemopen(buf, sizeof buf, "a");
		r("open=%d pos=%ld ", f != NULL, f ? ftell(f) : -1L);
		if (!f)
			return;
		fputs("XY", f);
		fflush(f);
		r("tell=%ld buf=[%s] ", ftell(f), buf);
		fseek(f, 0, SEEK_SET);
		fputs("Z", f);
		fflush(f);
		r("buf2=[%s]", buf);
		fclose(f);
		return;
	case 2:
		memcpy(buf, "abcd", 4);
		f = fmemopen(buf, 4, "r");
		r("open=%d ", f != NULL);
		if (!f)
			return;
		memset(rd, 0, sizeof rd);
		k = fread(rd, 1, 8, f);
		r("rd=%zu [%s] eof=%d ", k, rd, feof(f));
		r("wr=%zu ", fwrite("x", 1, 1, f));
		r("err=%d ", ferror(f));
		r("seek=%d", fseek(f, 10, SEEK_SET));
		fclose(f);
		return;
	case 3: {
		struct x307_cookie m = {0, 0, 0};

		f = funopen(&m, x307_funread_err, NULL, x307_funseek_err,
		    x307_funclose_cnt);
		r("open=%d ", f != NULL);
		if (!f)
			return;
		memset(rd, 0, sizeof rd);
		r("rd=%zu [%s] ", fread(rd, 1, 4, f), rd);
		r("seek=%d ", fseek(f, 0, SEEK_SET));
		r("wr=%zu ", fwrite("x", 1, 1, f));
		r("flush=%d ", fflush(f));
		fclose(f);
		r("calls r=%d s=%d c=%d", m.reads, m.seeks, m.closes);
		return;
	}
	case 4: {
		fpos_t p;

		f = tmpfile();
		r("open=%d ", f != NULL);
		if (!f)
			return;
		fputs("0123456789", f);
		r("gp=%d ", fgetpos(f, &p));
		fputs("AB", f);
		r("tell=%ld ", ftell(f));
		r("sp=%d ", fsetpos(f, &p));
		r("tell2=%ld ", ftell(f));
		fseeko(f, 100, SEEK_END);
		fputs("Z", f);
		r("end=%lld ", (long long)ftello(f));
		r("sp2=%d ", fseeko(f, 103, SEEK_SET));
		r("ch=%d", fgetc(f));
		fclose(f);
		return;
	}
	case 5:
		f = tmpfile();
		r("open=%d ", f != NULL);
		if (!f)
			return;
		r("a=%d ", setvbuf(f, NULL, _IONBF, 0));
		fputs("x", f);
		r("b=%d ", setvbuf(f, NULL, _IOLBF, 0));
		r("wide0=%d wide1=%d ", fwide(f, 0), fwide(f, 1));
		fclose(f);
		f = tmpfile();
		r("wideA=%d wideB=%d ", fwide(f, 1), fwide(f, -1));
		fclose(f);
		return;
	default:
		f = fmemopen("abc\n", 4, "r");
		r("u1=%c u2=%c ", ungetc('Z', f), ungetc('Y', f));
		memset(rd, 0, sizeof rd);
		r("g=%s ", fgets(rd, sizeof rd, f));
		r("u3=%d ", ungetc(EOF, f));
		rd[0] = '?';
		r("h=%s h0=%d ", fgets(rd, 1, f), rd[0]);
		fclose(f);
		f = fmemopen("a\0b", 3, "r");
		memset(rd, 0, sizeof rd);
		(void)fgets(rd, sizeof rd, f);
		r("nul=%d,%d,%d", rd[0], rd[1], rd[2]);
		fclose(f);
		return;
	}
}

/* ---------------- stdlib24 ---------------- */

static int
x307_cmp_desc(void *ctx, const void *a, const void *b)
{
	const int *ka = a, *kb = b;
	int dir = *(const int *)ctx;

	return dir * (*ka - *kb);
}

static int
x307_cmp_int(const void *a, const void *b)
{
	const int *ka = a, *kb = b;

	return (*ka > *kb) - (*ka < *kb);
}

static void
x307_stdlib24(int i)
{
	char *e;
	const char *s;

	switch (i) {
	case 0: {
		long v;

		s = "  0x1fZ";
		v = strtol(s, &e, 0);
		r("a v=%ld off=%d ", v, (int)(e - s));
		s = "0b101";
		v = strtol(s, &e, 0);
		r("b v=%ld off=%d ", v, (int)(e - s));
		s = "010";
		v = strtol(s, &e, 0);
		r("c v=%ld off=%d ", v, (int)(e - s));
		s = "-0x10";
		v = strtol(s, &e, 0);
		r("d v=%ld off=%d ", v, (int)(e - s));
		s = "+-2";
		v = strtol(s, &e, 0);
		r("e v=%ld off=%d ", v, (int)(e - s));
		errno = 0;
		s = "9223372036854775808";
		v = strtol(s, &e, 10);
		r("f v=%ld er=%d ", v, errno == ERANGE);
		s = "-9223372036854775808";
		v = strtol(s, &e, 10);
		r("g v=%ld off=%d ", v, (int)(e - s));
		s = "zZ";
		v = strtol(s, &e, 36);
		r("h v=%ld off=%d", v, (int)(e - s));
		return;
	}
	case 1: {
		unsigned long v;
		unsigned long long w;

		s = "-1";
		v = strtoul(s, &e, 10);
		r("a v=%lu er=%d off=%d ", v, errno == ERANGE, (int)(e - s));
		errno = 0;
		s = "18446744073709551616";
		v = strtoul(s, &e, 10);
		r("b v=%lu er=%d ", v, errno == ERANGE);
		s = "0X1f";
		v = strtoul(s, &e, 16);
		r("c v=%lu off=%d ", v, (int)(e - s));
		s = "  +12x";
		v = strtoul(s, &e, 10);
		r("d v=%lu off=%d ", v, (int)(e - s));
		errno = 0;
		s = "18446744073709551615";
		w = strtoull(s, &e, 10);
		r("e w=%llu er=%d ", w, errno == ERANGE);
		s = " -1";
		w = strtoull(s, &e, 10);
		r("f w=%llu", w);
		return;
	}
	case 2: {
		double d;
		float f;
		long double ld;

		s = "0x1.8p1";
		d = strtod(s, &e);
		r("a d=%a off=%d ", d, (int)(e - s));
		s = "0x1p-1074";
		d = strtod(s, &e);
		r("b d=%a ", d);
		errno = 0;
		s = "1e400";
		d = strtod(s, &e);
		r("c d=%g er=%d ", d, errno == ERANGE);
		errno = 0;
		s = "1e-400";
		d = strtod(s, &e);
		r("d d=%a er=%d ", d, errno == ERANGE);
		s = "inf";
		d = strtod(s, &e);
		r("e d=%f ", d);
		s = "-infinity";
		d = strtod(s, &e);
		r("f d=%f ", d);
		s = "nan(123)";
		d = strtod(s, &e);
		r("g nan=%d off=%d ", d != d, (int)(e - s));
		s = "  .5x";
		d = strtod(s, &e);
		r("h d=%g off=%d ", d, (int)(e - s));
		s = ".";
		d = strtod(s, &e);
		r("i d=%g off=%d ", d, (int)(e - s));
		s = "1.5";
		f = strtof(s, &e);
		ld = strtold("2.5", &e);
		r("j f=%g ld=%Lg", f, ld);
		return;
	}
	case 3: {
		int a[6] = {5, 1, 4, 2, 6, 3};
		int key, ctx = -1;
		int *p;

		qsort_r(a, 6, sizeof a[0], &ctx, x307_cmp_desc);
		r("a %d%d%d%d%d%d ", a[0], a[1], a[2], a[3], a[4], a[5]);
		qsort(a, 6, sizeof a[0], x307_cmp_int);
		r("b %d%d%d%d%d%d ", a[0], a[1], a[2], a[3], a[4], a[5]);
		key = 4;
		p = bsearch(&key, a, 6, sizeof a[0], x307_cmp_int);
		r("c found=%d ", p ? *p : -1);
		key = 9;
		p = bsearch(&key, a, 6, sizeof a[0], x307_cmp_int);
		r("d found=%d ", p ? *p : -1);
		p = bsearch(&key, a, 0, sizeof a[0], x307_cmp_int);
		r("e found=%d ", p ? *p : -1);
		key = 4;
		p = lfind(&key, a, (size_t[]){6}, sizeof a[0], x307_cmp_int);
		r("f lfind=%d ", p ? *p : -1);
		key = 9;
		p = lfind(&key, a, (size_t[]){6}, sizeof a[0], x307_cmp_int);
		r("g lfind=%d ", p ? *p : -1);
		return;
	}
	case 4: {
		div_t d = div(-7, 3);
		ldiv_t l;
		lldiv_t ll;

		r("a %d/%d ", d.quot, d.rem);
		d = div(7, -3);
		r("b %d/%d ", d.quot, d.rem);
		l = ldiv(-7L, 3L);
		r("c %ld/%ld ", l.quot, l.rem);
		ll = lldiv(7LL, -3LL);
		r("d %lld/%lld ", ll.quot, ll.rem);
		return;
	}
	case 5: {
		char *base = strdup("a=1,b,c=2,=x");
		char *opts = base;
		char *value = NULL;
		char *const tokens[] = {"a", "b", NULL};
		int rc, n;

		for (n = 0; n < 5; n++) {
			rc = getsubopt(&opts, tokens, &value);
			r("[%d:%s]", rc, value ? value : "-");
		}
		free(base);
		return;
	}
	default: {
		const unsigned char *in[6] = {
			(const unsigned char *)"pear",
			(const unsigned char *)"apple",
			(const unsigned char *)"zoo",
			(const unsigned char *)"",
			(const unsigned char *)"banana",
			(const unsigned char *)"apple2",
		};
		int k;

		r("a rc=%d ", radixsort(in, 6, NULL, '\0'));
		for (k = 0; k < 6; k++)
			r("%s,", in[k]);
		return;
	}
	}
}

/* ---------------- wchar16 ---------------- */

static void
x307_wchar16(int i)
{
	wchar_t wc;
	mbstate_t st;
	char buf[8];
	int k;

	switch (i) {
	case 0:
		memset(&st, 0, sizeof st);
		wc = 0xdead;
		k = (int)mbrtowc(&wc, "A", 1, &st);
		r("a k=%d wc=%x init=%d ", k, (unsigned)wc,
		    mbsinit(&st) != 0);
		k = (int)mbrtowc(&wc, "", 1, &st);
		r("b k=%d ", k);
		memset(&st, 0, sizeof st);
		errno = 0;
		k = (int)mbrtowc(&wc, "\xc3", 1, &st);
		r("c k=%d err=%d ", k, errno == EILSEQ);
		memset(&st, 0, sizeof st);
		k = (int)mbrtowc(&wc, "abc", 0, &st);
		r("d k=%d ", k);
		k = (int)mbrtowc(&wc, "Z", 1, NULL);
		r("e k=%d wc=%c", k, (char)wc);
		return;
	case 1: {
		wchar_t w[8];
		const char *s, *base;
		size_t n;

		memset(&st, 0, sizeof st);
		memset(w, 0, sizeof w);
		s = "abc";
		n = mbsrtowcs(w, &s, 8, &st);
		r("a n=%zu s=%d w=%ls ", n, s == NULL, w);
		s = "abc";
		n = mbsrtowcs(NULL, &s, 0, NULL);
		r("b n=%zu s=[%s] ", n, s);
		memset(&st, 0, sizeof st);
		base = s = "ab\xc3z";
		errno = 0;
		n = mbsrtowcs(w, &s, 8, &st);
		r("c n=%d err=%d off=%d", (int)n, errno == EILSEQ,
		    (int)(s ? s - base : -1));
		return;
	}
	case 2: {
		const wchar_t *ws, *wbase;
		size_t n;

		memset(&st, 0, sizeof st);
		memset(buf, 0, sizeof buf);
		ws = L"abc";
		n = wcsrtombs(buf, &ws, sizeof buf, &st);
		r("a n=%zu ws=%d out=%s ", n, ws == NULL, buf);
		ws = L"abc";
		n = wcsrtombs(NULL, &ws, 0, NULL);
		r("b n=%zu ws=[%ls] ", n, ws);
		memset(&st, 0, sizeof st);
		ws = L"abc";
		n = wcsrtombs(buf, &ws, 2, &st);
		r("c n=%zu ws=%lc out=%c%c ", n, ws ? *ws : L'-', buf[0],
		    buf[1]);
		memset(&st, 0, sizeof st);
		wbase = ws = L"a\x100" L"b";
		errno = 0;
		n = wcsrtombs(buf, &ws, sizeof buf, &st);
		r("d n=%d err=%d off=%d", (int)n, errno == EILSEQ,
		    (int)(ws - wbase));
		return;
	}
	case 3: {
		size_t n;

		memset(&st, 0, sizeof st);
		n = mbrlen("abc", 3, &st);
		r("a n=%zu init=%d ", n, mbsinit(&st) != 0);
		n = mbrlen("abc", 0, &st);
		r("b n=%d ", (int)n);
		memset(&st, 0, sizeof st);
		errno = 0;
		n = mbrlen("\xc3", 1, &st);
		r("c n=%d err=%d", (int)n, errno == EILSEQ);
		return;
	}
	case 4:
		r("a %d %d %d %d ", btowc(0), btowc('A'), btowc(0x80),
		    btowc(EOF) == WEOF);
		r("b %d %d %d", wctob(L'A'), wctob(WEOF) == EOF,
		    wctob(0x100) == EOF);
		return;
	case 5: {
		size_t n;

		memset(&st, 0, sizeof st);
		n = wcrtomb(NULL, L'x', NULL);
		r("a n=%zu ", n);
		n = wcrtomb(buf, L'\0', &st);
		r("b n=%zu b0=%d ", n, buf[0]);
		errno = 0;
		n = wcrtomb(buf, 0x100, &st);
		r("c n=%d err=%d ", (int)n, errno == EILSEQ);
		memset(&st, 0, sizeof st);
		n = wcrtomb(buf, L'A', &st);
		r("d n=%zu b0=%c init=%d", n, buf[0], mbsinit(&st) != 0);
		return;
	}
	default:
		wc = 0;
		r("a reset=%d ", mbtowc(NULL, NULL, 0));
		k = mbtowc(&wc, "A", 1);
		r("b k=%d wc=%c ", k, (char)wc);
		k = mbtowc(&wc, "", 1);
		r("c k=%d ", k);
		k = mbtowc(&wc, "", 0);
		r("d k=%d ", k);
		r("e reset=%d ", wctomb(NULL, 0));
		k = wctomb(buf, L'A');
		r("f k=%d b0=%c ", k, buf[0]);
		k = wctomb(buf, 0x100);
		r("g k=%d", k);
		return;
	}
}

/* ---------------- locale22 ---------------- */

static void
x307_locale22(int i)
{
	char b[128];

	switch (i) {
	case 0: {
		locale_t loc, dup, old;

		loc = newlocale(LC_ALL_MASK, "C", NULL);
		r("a %d ", loc != NULL);
		if (!loc)
			return;
		dup = duplocale(loc);
		r("b %d ", dup != NULL);
		if (!dup) {
			freelocale(loc);
			return;
		}
		old = uselocale(dup);
		r("c oldglobal=%d ", old == LC_GLOBAL_LOCALE);
		r("d q=[%s] ", querylocale(LC_ALL_MASK, dup));
		r("e qnum=[%s] ", querylocale(LC_NUMERIC_MASK, dup));
		old = uselocale(LC_GLOBAL_LOCALE);
		r("f back=%d ", old == dup);
		freelocale(dup);
		freelocale(loc);
		return;
	}
	case 1: {
		locale_t en, old;
		struct lconv *lc;

		setlocale(LC_ALL, "C");
		en = newlocale(LC_ALL_MASK, "en_US.UTF-8", NULL);
		r("a c=[%s] ", esc(localeconv()->decimal_point));
		if (!en) {
			r("SKIP no en_US.UTF-8");
			return;
		}
		old = uselocale(en);
		lc = localeconv();
		r("b pt=[%s] ts=[%s] grp=%d ", esc(lc->decimal_point),
		    esc(lc->thousands_sep),
		    (int)(unsigned char)lc->grouping[0]);
		r("c cs=[%s] ics=[%s] fd=%d ", esc(lc->currency_symbol),
		    esc(lc->int_curr_symbol), (int)lc->frac_digits);
		uselocale(old);
		freelocale(en);
		r("d back=[%s]", esc(localeconv()->decimal_point));
		return;
	}
	case 2:
		setlocale(LC_ALL, "C");
		r("a cs=[%s] rad=[%s] thu=[%s] ", esc(nl_langinfo(CODESET)),
		    esc(nl_langinfo(RADIXCHAR)), esc(nl_langinfo(THOUSEP)));
		r("b yes=[%s] no=[%s] ", esc(nl_langinfo(YESEXPR)),
		    esc(nl_langinfo(NOEXPR)));
		r("c dt=[%s] d=[%s] t=[%s] ", esc(nl_langinfo(D_T_FMT)),
		    esc(nl_langinfo(D_FMT)), esc(nl_langinfo(T_FMT)));
		r("d am=[%s] pm=[%s] ampm=[%s] ", esc(nl_langinfo(AM_STR)),
		    esc(nl_langinfo(PM_STR)), esc(nl_langinfo(T_FMT_AMPM)));
		r("e day1=[%s] abday1=[%s] mon1=[%s] ",
		    esc(nl_langinfo(DAY_1)), esc(nl_langinfo(ABDAY_1)),
		    esc(nl_langinfo(MON_1)));
		r("f cursep=[%s] radix=[%s]",
		    esc(nl_langinfo(CRNCYSTR)),
		    esc(nl_langinfo(RADIXCHAR)));
		return;
	case 3: {
		ssize_t n;

		setlocale(LC_ALL, "C");
		n = strfmon(b, sizeof b, "%n", 1234.5);
		r("a n=%zd [%s] ", n, b);
		n = strfmon(b, sizeof b, "%i", 1234.5);
		r("b n=%zd [%s] ", n, b);
		n = strfmon(b, sizeof b, "%10.2n", 1234.5);
		r("c n=%zd [%s] ", n, b);
		n = strfmon(b, sizeof b, "%=*#10.2n", 1234.5);
		r("d n=%zd [%s] ", n, b);
		n = strfmon(b, sizeof b, "%(n", -1234.5);
		r("e n=%zd [%s] ", n, b);
		n = strfmon(b, sizeof b, "%+n", 1234.5);
		r("f n=%zd [%s] ", n, b);
		n = strfmon(b, sizeof b, "%!n", 1234.5);
		r("g n=%zd [%s] ", n, b);
		n = strfmon(b, sizeof b, "%^n", 1234.5);
		r("h n=%zd [%s]", n, b);
		return;
	}
	case 4: {
		char x[16];
		size_t n;
		int k;

		setlocale(LC_ALL, "C");
		k = strcoll("a", "B");
		r("a %d ", k < 0 ? -1 : k > 0);
		k = strcoll("B", "b");
		r("b %d ", k < 0 ? -1 : k > 0);
		memset(x, 'Q', sizeof x);
		n = strxfrm(x, "abc", sizeof x);
		r("c n=%zu [%s] ", n, x);
		memset(x, 'Q', sizeof x);
		n = strxfrm(x, "abc", 2);
		r("d n=%zu x0=%d x1=%d ", n, x[0], x[1]);
		n = strxfrm(NULL, "abc", 0);
		r("e n=%zu ", n);
		k = wcscoll(L"a", L"B");
		r("f %d", k < 0 ? -1 : k > 0);
		return;
	}
	case 5: {
		char *p;

		p = setlocale(LC_ALL, NULL);
		snprintf(b, sizeof b, "%s", p ? p : "-");
		r("a [%s] ", b);
		p = setlocale(LC_ALL, "C");
		r("b [%s] ", p ? p : "-");
		p = setlocale(LC_NUMERIC, "no_SUCH_locale_xyz");
		r("c %d ", p == NULL);
		p = setlocale(LC_NUMERIC, NULL);
		r("d [%s] ", p ? p : "-");
		p = setlocale(LC_MESSAGES, "C");
		r("e [%s] ", p ? p : "-");
		p = setlocale(LC_TIME, "C");
		r("f [%s]", p ? p : "-");
		return;
	}
	default: {
		struct lconv *lc = localeconv();

		setlocale(LC_ALL, "C");
		lc = localeconv();
		r("a dp=[%s] ts=[%s] grp=%d ", esc(lc->decimal_point),
		    esc(lc->thousands_sep),
		    (int)(unsigned char)lc->grouping[0]);
		r("b cs=[%s] ics=[%s] ", esc(lc->currency_symbol),
		    esc(lc->int_curr_symbol));
		r("c mdp=[%s] mts=[%s] ", esc(lc->mon_decimal_point),
		    esc(lc->mon_thousands_sep));
		r("d ps=[%s] ns=[%s] ", esc(lc->positive_sign),
		    esc(lc->negative_sign));
		r("e fd=%d ifd=%d pcp=%d ncp=%d ", (int)lc->frac_digits,
		    (int)lc->int_frac_digits, (int)lc->p_cs_precedes,
		    (int)lc->n_cs_precedes);
		r("f pss=%d nss=%d psp=%d nsp=%d", (int)lc->p_sep_by_space,
		    (int)lc->n_sep_by_space, (int)lc->p_sign_posn,
		    (int)lc->n_sign_posn);
		return;
	}
	}
}

/* ---------------- glob23 ---------------- */

static void
x307_mkfile(const char *p)
{
	FILE *f = fopen(p, "w");

	if (f)
		fclose(f);
}

static void
x307_join(glob_t *g, char *b, size_t cap)
{
	size_t k, o = 0;

	b[0] = 0;
	for (k = 0; k < g->gl_pathc && o + 2 < cap; k++)
		o += (size_t)snprintf(b + o, cap - o, "%s,",
		    g->gl_pathv[k]);
}

static void
x307_glob23(int i)
{
	glob_t g;
	char b[512];

	if (!mkcase())
		return;
	x307_mkfile("aa");
	x307_mkfile("ab");
	x307_mkfile("b");
	x307_mkfile(".hidden");
	x307_mkfile("a*");
	mkdir("dir1", 0755);
	x307_mkfile("dir1/x");
	mkdir("dir2", 0755);
	symlink("dir1", "lnkdir");
	memset(&g, 0, sizeof g);
	switch (i) {
	case 0: {
		int rc = glob("*", 0, NULL, &g);

		x307_join(&g, b, sizeof b);
		r("a rc0=%d n=%zu [%s] ", rc == 0, g.gl_pathc, b);
		globfree(&g);
		rc = glob(".*", 0, NULL, &g);
		x307_join(&g, b, sizeof b);
		r("b rc0=%d n=%zu [%s]", rc == 0, g.gl_pathc, b);
		globfree(&g);
		return;
	}
	case 1: {
		int rc = glob("*", GLOB_NOSORT, NULL, &g);
		size_t k;

		for (k = 0; k + 1 < g.gl_pathc; k++) {
			size_t m;
			for (m = k + 1; m < g.gl_pathc; m++)
				if (strcmp(g.gl_pathv[k], g.gl_pathv[m]) > 0) {
					char *t = g.gl_pathv[k];
					g.gl_pathv[k] = g.gl_pathv[m];
					g.gl_pathv[m] = t;
				}
		}
		x307_join(&g, b, sizeof b);
		r("a rc0=%d n=%zu [%s] ", rc == 0, g.gl_pathc, b);
		globfree(&g);
		rc = glob("nomatch*", GLOB_NOSORT, NULL, &g);
		r("b nomatch=%d ", rc == GLOB_NOMATCH);
		globfree(&g);
		return;
	}
	case 2: {
		int rc = glob("zzz*", GLOB_NOCHECK, NULL, &g);

		x307_join(&g, b, sizeof b);
		r("a rc0=%d n=%zu [%s] ", rc == 0, g.gl_pathc, b);
		globfree(&g);
		rc = glob("a*", GLOB_NOCHECK, NULL, &g);
		x307_join(&g, b, sizeof b);
		r("b rc0=%d n=%zu [%s] ", rc == 0, g.gl_pathc, b);
		globfree(&g);
		rc = glob("d*", GLOB_NOCHECK | GLOB_MARK, NULL, &g);
		x307_join(&g, b, sizeof b);
		r("c rc0=%d n=%zu [%s]", rc == 0, g.gl_pathc, b);
		globfree(&g);
		return;
	}
	case 3: {
		int rc = glob("a*", 0, NULL, &g);

		rc = glob("b", GLOB_APPEND, NULL, &g);
		x307_join(&g, b, sizeof b);
		r("a rc0=%d n=%zu [%s] ", rc == 0, g.gl_pathc, b);
		globfree(&g);
		rc = glob("zzz*", GLOB_APPEND, NULL, &g);
		r("b nomatch=%d n=%zu", rc == GLOB_NOMATCH, g.gl_pathc);
		globfree(&g);
		return;
	}
	case 4: {
		int rc = glob("d*", GLOB_MARK, NULL, &g);

		x307_join(&g, b, sizeof b);
		r("a rc0=%d [%s] ", rc == 0, b);
		globfree(&g);
		rc = glob("*", GLOB_MARK, NULL, &g);
		x307_join(&g, b, sizeof b);
		r("b rc0=%d [%s] ", rc == 0, b);
		globfree(&g);
		rc = glob("lnk*", GLOB_MARK, NULL, &g);
		x307_join(&g, b, sizeof b);
		r("c rc0=%d [%s]", rc == 0, b);
		globfree(&g);
		return;
	}
	case 5: {
		int rc = glob("{a*,b}", GLOB_BRACE, NULL, &g);

		x307_join(&g, b, sizeof b);
		r("a rc0=%d n=%zu [%s] ", rc == 0, g.gl_pathc, b);
		globfree(&g);
		rc = glob("{a{b,},x}*", GLOB_BRACE, NULL, &g);
		x307_join(&g, b, sizeof b);
		r("b rc0=%d n=%zu [%s] ", rc == 0, g.gl_pathc, b);
		globfree(&g);
		rc = glob("{zzz,q*}", GLOB_BRACE, NULL, &g);
		x307_join(&g, b, sizeof b);
		r("c rc0=%d nomatch=%d n=%zu [%s] ", rc == 0,
		    rc == GLOB_NOMATCH, g.gl_pathc, b);
		globfree(&g);
		rc = glob("{a*,b}", 0, NULL, &g);
		r("d nomatch=%d", rc == GLOB_NOMATCH);
		globfree(&g);
		return;
	}
	default: {
		int rc;

		rc = glob("a\\*", 0, NULL, &g);
		x307_join(&g, b, sizeof b);
		r("a rc0=%d [%s] ", rc == 0, b);
		globfree(&g);
		rc = glob("a\\*", GLOB_NOESCAPE, NULL, &g);
		r("b nomatch=%d ", rc == GLOB_NOMATCH);
		globfree(&g);
		setenv("HOME", c183_wd, 1);
		rc = glob("~", GLOB_TILDE, NULL, &g);
		r("c rc0=%d n=%zu prefix=%d ", rc == 0, g.gl_pathc,
		    rc == 0 && strncmp(g.gl_pathv[0], c183_wd,
		    strlen(c183_wd)) == 0);
		globfree(&g);
		rc = glob("~/nodir*", GLOB_TILDE, NULL, &g);
		r("d nomatch=%d ", rc == GLOB_NOMATCH);
		globfree(&g);
		setenv("HOME", "/c183home", 1);
		rc = glob("~", GLOB_TILDE, NULL, &g);
		r("e nomatch=%d n=%zu", rc == GLOB_NOMATCH, g.gl_pathc);
		globfree(&g);
		return;
	}
	}
}

/* ---------------- time17 ---------------- */

static void
x307_tz(const char *tz)
{
	setenv("TZ", tz, 1);
	tzset();
}

static void
x307_time17(int i)
{
	struct tm tm;
	char b[256];
	size_t n;

	switch (i) {
	case 0:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 2020 - 1900;
		tm.tm_mon = 5;
		tm.tm_mday = 15;
		tm.tm_hour = 12;
		tm.tm_isdst = 0;
		x307_tz("UTC0");
		n = strftime(b, sizeof b, "%z|%Z|%z", &tm);
		r("a n=%zu [%s] ", n, b);
		x307_tz("EST5EDT");
		n = strftime(b, sizeof b, "%z|%Z", &tm);
		r("b n=%zu [%s] ", n, b);
		tm.tm_isdst = 1;
		n = strftime(b, sizeof b, "%z|%Z", &tm);
		r("c n=%zu [%s] ", n, b);
		tm.tm_isdst = -1;
		n = strftime(b, sizeof b, "%z|%Z", &tm);
		r("d n=%zu [%s]", n, b);
		x307_tz("UTC0");
		return;
	case 1:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 2021 - 1900;
		tm.tm_mon = 0;
		tm.tm_mday = 5;
		tm.tm_hour = 7;
		tm.tm_min = 8;
		tm.tm_sec = 9;
		tm.tm_wday = 2;
		tm.tm_yday = 4;
		n = strftime(b, sizeof b, "%C|%e|%k|%l|%P|%p|%r", &tm);
		r("a n=%zu [%s] ", n, b);
		n = strftime(b, sizeof b, "%R|%T|%D|%F|%h|%n|%t|%%", &tm);
		r("b n=%zu [%s] ", n, b);
		n = strftime(b, sizeof b, "%s", &tm);
		r("c n=%zu [%s]", n, b);
		return;
	case 2:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 2021 - 1900;
		tm.tm_mon = 0;
		tm.tm_mday = 1;
		n = strftime(b, sizeof b, "%j|%U|%W|%V|%G|%g|%u|%w", &tm);
		r("a n=%zu [%s] ", n, b);
		tm.tm_mday = 3;
		n = strftime(b, sizeof b, "%j|%U|%W|%V|%G|%g|%u|%w", &tm);
		r("b n=%zu [%s] ", n, b);
		tm.tm_year = 2020 - 1900;
		tm.tm_mon = 11;
		tm.tm_mday = 31;
		n = strftime(b, sizeof b, "%j|%U|%W|%V|%G|%g|%u|%w", &tm);
		r("c n=%zu [%s]", n, b);
		return;
	case 3:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 2021 - 1900;
		tm.tm_mon = 1;
		tm.tm_mday = 3;
		tm.tm_hour = 4;
		memset(b, 'Q', sizeof b);
		n = strftime(b, 0, "%Y-%m-%d", &tm);
		r("a n=%zu ", n);
		n = strftime(b, 1, "%Y-%m-%d", &tm);
		r("b n=%zu ", n);
		n = strftime(b, 5, "%Y-%m-%d", &tm);
		r("c n=%zu ", n);
		n = strftime(b, 11, "%Y-%m-%d", &tm);
		r("d n=%zu [%s] ", n, b);
		n = strftime(b, 12, "%Y-%m-%d", &tm);
		r("e n=%zu [%s]", n, b);
		return;
	case 4: {
		char *p;
		const char *base = "2021-02-03 04:05:06 rest";

		memset(&tm, 0, sizeof tm);
		p = strptime(base, "%Y-%m-%d %H:%M:%S", &tm);
		r("a p=%d y=%d mo=%d d=%d h=%d mi=%d s=%d ", p != NULL,
		    tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
		    tm.tm_min, tm.tm_sec);
		r("b rest=[%s] ", p ? p : "-");
		memset(&tm, 0, sizeof tm);
		p = strptime("2021-02", "%Y-%m-%d", &tm);
		r("c p=%d ", p != NULL);
		memset(&tm, 0, sizeof tm);
		p = strptime("123 +0530 UTC", "%j %z %Z", &tm);
		r("d p=%d j=%d gmtoff=%ld zone=[%s] ", p != NULL,
		    tm.tm_yday, (long)tm.tm_gmtoff, tm.tm_zone ? tm.tm_zone :
		    "-");
		memset(&tm, 0, sizeof tm);
		p = strptime("1577836800", "%s", &tm);
		r("e p=%d y=%d ", p != NULL, tm.tm_year + 1900);
		return;
	}
	case 5: {
		time_t t;
		struct tm tmv;

		x307_tz("UTC0");
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 2020 - 1900;
		tm.tm_mday = 1;
		tm.tm_isdst = -1;
		t = mktime(&tm);
		r("a t=%lld ", (long long)t);
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 2020 - 1900;
		tm.tm_mon = 13;
		tm.tm_mday = 32;
		tm.tm_hour = 25;
		tm.tm_isdst = -1;
		t = mktime(&tm);
		r("b t=%lld mo=%d d=%d h=%d yday=%d ", (long long)t,
		    tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_yday);
		x307_tz("EST5EDT");
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 2020 - 1900;
		tm.tm_mon = 6;
		tm.tm_mday = 1;
		tm.tm_hour = 12;
		tm.tm_isdst = -1;
		t = mktime(&tm);
		r("c t=%lld dst=%d ", (long long)t, tm.tm_isdst);
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 2020 - 1900;
		tm.tm_mon = 0;
		tm.tm_mday = 1;
		tm.tm_isdst = 1;
		t = timegm(&tm);
		r("d t=%lld ", (long long)t);
		x307_tz("UTC0");
		tmv = *localtime(&t);
		r("e y=%d d=%d h=%d", tmv.tm_year + 1900, tmv.tm_mday,
		    tmv.tm_hour);
		return;
	}
	default: {
		time_t t = 1577836800;
		struct tm *tp;
		char buf[64];

		x307_tz("UTC0");
		tp = gmtime(&t);
		r("a y=%d mo=%d d=%d h=%d mi=%d s=%d wd=%d yd=%d dst=%d ",
		    tp->tm_year + 1900, tp->tm_mon + 1, tp->tm_mday,
		    tp->tm_hour, tp->tm_min, tp->tm_sec, tp->tm_wday,
		    tp->tm_yday, tp->tm_isdst);
		x307_tz("EST5EDT");
		tp = localtime(&t);
		r("b y=%d mo=%d d=%d h=%d zone=[%s] off=%ld ",
		    tp->tm_year + 1900, tp->tm_mon + 1, tp->tm_mday,
		    tp->tm_hour, tp->tm_zone ? tp->tm_zone : "-",
		    (long)tp->tm_gmtoff);
		x307_tz("UTC0");
		snprintf(buf, sizeof buf, "%s", ctime(&t));
		r("c [%s] ", buf);
		memset(&tm, 0, sizeof tm);
		snprintf(buf, sizeof buf, "%s", asctime(&tm));
		r("d [%s] ", buf);
		t = -1;
		tp = gmtime(&t);
		r("e y=%d mo=%d d=%d h=%d mi=%d s=%d ", tp->tm_year + 1900,
		    tp->tm_mon + 1, tp->tm_mday, tp->tm_hour, tp->tm_min,
		    tp->tm_sec);
		t = 0x7fffffff;
		tp = gmtime(&t);
		r("f y=%d", tp->tm_year + 1900);
		return;
	}
	}
}

/* ---------------- ndbm13 ---------------- */

static datum
x307_dt(const char *s)
{
	datum d;

	d.dptr = (char *)(uintptr_t)s;
	d.dsize = (int)strlen(s);
	return d;
}

static void
x307_ndbm13(int i)
{
	DBM *d;
	datum k, v, got;

	if (!mkcase())
		return;
	switch (i) {
	case 0:
		d = dbm_open("t0", O_RDWR | O_CREAT, 0644);
		r("open=%d ", d != NULL);
		if (!d)
			return;
		k = x307_dt("alpha");
		v = x307_dt("one");
		r("store=%d ", dbm_store(d, k, v, DBM_INSERT));
		got = dbm_fetch(d, k);
		r("fetch=%d [%.*s] ", got.dptr != NULL, got.dsize,
		    got.dptr ? got.dptr : "");
		dbm_close(d);
		r("db=%d dir=%d pag=%d", access("t0.db", F_OK) == 0,
		    access("t0.dir", F_OK) == 0,
		    access("t0.pag", F_OK) == 0);
		return;
	case 1:
		d = dbm_open("t1", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=0");
			return;
		}
		k = x307_dt("k");
		r("a=%d ", dbm_store(d, k, x307_dt("v1"), DBM_INSERT));
		r("b=%d ", dbm_store(d, k, x307_dt("v2"), DBM_INSERT));
		got = dbm_fetch(d, k);
		r("f1=[%.*s] ", got.dsize, got.dptr ? got.dptr : "");
		r("c=%d ", dbm_store(d, k, x307_dt("v2"), DBM_REPLACE));
		got = dbm_fetch(d, k);
		r("f2=[%.*s]", got.dsize, got.dptr ? got.dptr : "");
		dbm_close(d);
		return;
	case 2:
		d = dbm_open("t2", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=0");
			return;
		}
		dbm_store(d, x307_dt("a"), x307_dt("1"), DBM_INSERT);
		dbm_store(d, x307_dt("b"), x307_dt("2"), DBM_INSERT);
		r("a=%d ", dbm_delete(d, x307_dt("a")));
		got = dbm_fetch(d, x307_dt("a"));
		r("f=%d ", got.dptr != NULL);
		r("b=%d ", dbm_delete(d, x307_dt("zz")));
		r("err=%d", dbm_error(d));
		dbm_close(d);
		return;
	case 3: {
		char kb[4] = {'a', 0, 'b', 'c'};
		char vb[6] = {'x', 0, 'y', 0, 'z', '!'};
		datum kk, vv;

		d = dbm_open("t3", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=0");
			return;
		}
		kk.dptr = kb;
		kk.dsize = 3;
		vv.dptr = vb;
		vv.dsize = 6;
		r("a=%d ", dbm_store(d, kk, vv, DBM_INSERT));
		got = dbm_fetch(d, kk);
		r("b size=%d eq=%d ", got.dsize, got.dptr != NULL &&
		    got.dsize == 6 && memcmp(got.dptr, vb, 6) == 0);
		got = dbm_fetch(d, x307_dt("a"));
		r("c short=%d ", got.dptr != NULL);
		r("d=%d ", dbm_delete(d, kk));
		dbm_close(d);
		return;
	}
	case 4: {
		datum key;
		char names[8][32];
		int n = 0, j, m;

		d = dbm_open("t4", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=0");
			return;
		}
		dbm_store(d, x307_dt("a"), x307_dt("1"), DBM_INSERT);
		dbm_store(d, x307_dt("b"), x307_dt("2"), DBM_INSERT);
		dbm_store(d, x307_dt("c"), x307_dt("3"), DBM_INSERT);
		for (key = dbm_firstkey(d); key.dptr && n < 8;
		    key = dbm_nextkey(d)) {
			snprintf(names[n], sizeof names[n], "%.*s", key.dsize,
			    key.dptr);
			n++;
		}
		for (j = 0; j + 1 < n; j++)
			for (m = j + 1; m < n; m++)
				if (strcmp(names[j], names[m]) > 0) {
					char t[32];
					memcpy(t, names[j], sizeof t);
					memcpy(names[j], names[m], sizeof t);
					memcpy(names[m], t, sizeof t);
				}
		r("n=%d [", n);
		for (j = 0; j < n; j++)
			r("%s,", names[j]);
		r("]");
		dbm_close(d);
		return;
	}
	case 5:
		d = dbm_open("t5", O_RDWR | O_CREAT, 0644);
		if (!d) {
			r("open=0");
			return;
		}
		dbm_store(d, x307_dt("p"), x307_dt("q"), DBM_INSERT);
		dbm_close(d);
		d = dbm_open("t5", O_RDONLY, 0);
		r("open=%d ", d != NULL);
		if (!d)
			return;
		got = dbm_fetch(d, x307_dt("p"));
		r("f=[%.*s] ", got.dsize, got.dptr ? got.dptr : "");
		r("store=%d ", dbm_store(d, x307_dt("r"), x307_dt("s"),
		    DBM_INSERT));
		dbm_close(d);
		return;
	default: {
		char kb[200], *vb;
		int j, ok;

		memset(kb, 'k', sizeof kb);
		vb = malloc(4000);
		for (j = 0; j < 4000; j++)
			vb[j] = (char)('A' + j % 26);
		datum kk, vv;

		kk.dptr = kb;
		kk.dsize = sizeof kb;
		vv.dptr = vb;
		vv.dsize = 4000;
		d = dbm_open("t6", O_RDWR | O_CREAT, 0644);
		if (!d) {
			free(vb);
			r("open=0");
			return;
		}
		r("a=%d ", dbm_store(d, kk, vv, DBM_INSERT));
		got = dbm_fetch(d, kk);
		ok = got.dptr != NULL && got.dsize == 4000 &&
		    memcmp(got.dptr, vb, 4000) == 0;
		r("b=%d ", ok);
		dbm_close(d);
		free(vb);
		return;
	}
	}
}

/* ---------------- regex24 ---------------- */

static void
x307_regex24(int i)
{
	regex_t re;
	regmatch_t pm[6];
	char eb[128];
	int e, k;
	const char *pat;

	switch (i) {
	case 0:
		pat = "[z-a]";
		e = regcomp(&re, pat, 0);
		r("a %d ", e != 0);
		if (e) {
			r("msglen=%d ", regerror(e, &re, eb, sizeof eb) > 0);
		}
		pat = "a{";
		e = regcomp(&re, pat, REG_EXTENDED);
		r("b %d ", e != 0);
		pat = "*a";
		e = regcomp(&re, pat, REG_EXTENDED);
		r("c %d ", e != 0);
		pat = "\\";
		e = regcomp(&re, pat, 0);
		r("d %d ", e != 0);
		pat = "(";
		e = regcomp(&re, pat, 0);
		r("e %d ", e != 0);
		pat = "[abc";
		e = regcomp(&re, pat, 0);
		r("f %d ", e != 0);
		pat = "a{2,1}";
		e = regcomp(&re, pat, REG_EXTENDED);
		r("g %d ", e != 0);
		r("h need=%d", (int)regerror(e, &re, NULL, 0));
		return;
	case 1:
		regcomp(&re, "^cd", REG_NEWLINE);
		k = regexec(&re, "ab\ncd", 0, NULL, 0);
		r("a %d ", k == 0);
		regfree(&re);
		regcomp(&re, "^cd", 0);
		k = regexec(&re, "ab\ncd", 0, NULL, 0);
		r("b %d ", k != 0);
		regfree(&re);
		regcomp(&re, "[^a]", REG_NEWLINE);
		k = regexec(&re, "\n", 0, NULL, 0);
		r("c %d ", k != 0);
		regfree(&re);
		regcomp(&re, "[^a]", 0);
		k = regexec(&re, "\n", 0, NULL, 0);
		r("d %d ", k == 0);
		regfree(&re);
		regcomp(&re, "b$", REG_NEWLINE);
		k = regexec(&re, "ab\ncd", 0, NULL, 0);
		r("e %d ", k == 0);
		regfree(&re);
		regcomp(&re, "^b", 0);
		k = regexec(&re, "ab", 0, NULL, REG_NOTBOL);
		r("f %d ", k != 0);
		regfree(&re);
		regcomp(&re, "b$", 0);
		k = regexec(&re, "ab", 0, NULL, REG_NOTEOL);
		r("g %d", k != 0);
		regfree(&re);
		return;
	case 2:
		regcomp(&re, "(a(b)c)(d*)", REG_EXTENDED);
		memset(pm, 0, sizeof pm);
		k = regexec(&re, "abcd", 5, pm, 0);
		r("a k=%d [%d-%d][%d-%d][%d-%d][%d-%d][%d-%d] ", k,
		    (int)pm[0].rm_so, (int)pm[0].rm_eo, (int)pm[1].rm_so,
		    (int)pm[1].rm_eo, (int)pm[2].rm_so, (int)pm[2].rm_eo,
		    (int)pm[3].rm_so, (int)pm[3].rm_eo, (int)pm[4].rm_so,
		    (int)pm[4].rm_eo);
		k = regexec(&re, "abcd", 0, NULL, 0);
		r("b k=%d ", k);
		k = regexec(&re, "abcd", 2, pm, 0);
		r("c k=%d [%d-%d][%d-%d]", k, (int)pm[0].rm_so,
		    (int)pm[0].rm_eo, (int)pm[1].rm_so, (int)pm[1].rm_eo);
		regfree(&re);
		return;
	case 3:
		regcomp(&re, "\\(ab\\)\\1", 0);
		k = regexec(&re, "abab", 0, NULL, 0);
		r("a %d ", k == 0);
		k = regexec(&re, "ab", 0, NULL, 0);
		r("b %d ", k != 0);
		regfree(&re);
		regcomp(&re, "\\(a*\\)b\\1", 0);
		k = regexec(&re, "aaba", 2, pm, 0);
		r("c %d [%d-%d]", k == 0, (int)pm[0].rm_so,
		    (int)pm[0].rm_eo);
		regfree(&re);
		return;
	case 4: {
		char s[] = "xxabcyy";

		regcomp(&re, "abc", REG_EXTENDED);
		pm[0].rm_so = 2;
		pm[0].rm_eo = 5;
		k = regexec(&re, s, 1, pm, REG_STARTEND);
		r("a k=%d [%d-%d] ", k, (int)pm[0].rm_so, (int)pm[0].rm_eo);
		regfree(&re);
		regcomp(&re, "b", REG_EXTENDED);
		pm[0].rm_so = 2;
		pm[0].rm_eo = 5;
		k = regexec(&re, s, 1, pm, REG_STARTEND);
		r("b k=%d [%d-%d] ", k, (int)pm[0].rm_so, (int)pm[0].rm_eo);
		regfree(&re);
		regcomp(&re, "^abc", REG_EXTENDED);
		pm[0].rm_so = 2;
		pm[0].rm_eo = 5;
		k = regexec(&re, s, 1, pm, REG_STARTEND);
		r("c k=%d ", k);
		regfree(&re);
		return;
	}
	case 5:
		regcomp(&re, "a*", REG_ICASE);
		k = regexec(&re, "AAA", 1, pm, 0);
		r("a k=%d [%d-%d] ", k, (int)pm[0].rm_so, (int)pm[0].rm_eo);
		regfree(&re);
		regcomp(&re, "x*", 0);
		k = regexec(&re, "abc", 1, pm, 0);
		r("b k=%d [%d-%d] ", k, (int)pm[0].rm_so, (int)pm[0].rm_eo);
		regfree(&re);
		regcomp(&re, "b*", 0);
		k = regexec(&re, "abc", 1, pm, 0);
		r("c k=%d [%d-%d] ", k, (int)pm[0].rm_so, (int)pm[0].rm_eo);
		regfree(&re);
		regcomp(&re, "[[:alpha:]]+", 0);
		k = regexec(&re, "12ab34", 1, pm, 0);
		r("d k=%d [%d-%d] ", k, (int)pm[0].rm_so, (int)pm[0].rm_eo);
		regfree(&re);
		regcomp(&re, "\\<b\\>", 0);
		k = regexec(&re, "a b c", 1, pm, 0);
		r("e k=%d [%d-%d]", k, (int)pm[0].rm_so, (int)pm[0].rm_eo);
		regfree(&re);
		return;
	default: {
		char s[] = "x\xc3y";
		size_t need;

		regcomp(&re, ".", 0);
		k = regexec(&re, s + 1, 1, pm, 0);
		r("a k=%d [%d-%d] ", k, (int)pm[0].rm_so, (int)pm[0].rm_eo);
		need = regerror(0, &re, NULL, 0);
		r("b need=%d ", need > 0);
		need = regerror(0, &re, eb, sizeof eb);
		r("c n=%d ", need > 0);
		regfree(&re);
		regcomp(&re, "\xc3", 0);
		k = regexec(&re, s, 1, pm, 0);
		r("d k=%d [%d-%d] ", k, (int)pm[0].rm_so, (int)pm[0].rm_eo);
		regfree(&re);
		regcomp(&re, "A", REG_NOSUB);
		pm[0].rm_so = 77;
		k = regexec(&re, "A", 1, pm, 0);
		r("e k=%d so=%d", k, (int)pm[0].rm_so);
		regfree(&re);
		return;
	}
	}
}

/* ---------------- sym8 ---------------- */

static int
x307_sym_nonnull(const char *name)
{
	return dlsym(RTLD_DEFAULT, name) != NULL;
}

static void
x307_sym8(int i)
{
	switch (i) {
	case 0: {
		size_t (*len)(const char *) = (size_t (*)(const char *))
		    dlsym(RTLD_DEFAULT, "strlen");

		r("a %d %d %d %d ", x307_sym_nonnull("memcpy"),
		    x307_sym_nonnull("printf"), x307_sym_nonnull("malloc"),
		    x307_sym_nonnull("qsort"));
		r("b len=%zu", len ? len("abcd") : 0);
		return;
	}
	case 1:
		r("a %d %d %d %d ", x307_sym_nonnull("sin"),
		    x307_sym_nonnull("pow"), x307_sym_nonnull("sqrt"),
		    x307_sym_nonnull("nextafter"));
		r("b %d %d", x307_sym_nonnull("nan"), x307_sym_nonnull("fmod"));
		return;
	case 2:
		r("a %d %d %d ", x307_sym_nonnull("pthread_create"),
		    x307_sym_nonnull("pthread_mutex_init"),
		    x307_sym_nonnull("pthread_self"));
		r("b same=%d", dlsym(RTLD_DEFAULT, "pthread_self") ==
		    (void *)(uintptr_t)(void (*)(void))pthread_self);
		return;
	case 3:
		r("a %d %d %d ", x307_sym_nonnull("arc4random"),
		    x307_sym_nonnull("getentropy"),
		    x307_sym_nonnull("open"));
		r("b %d %d", x307_sym_nonnull("fork"),
		    x307_sym_nonnull("execve"));
		return;
	case 4:
		r("a util %d %d ", x307_sym_nonnull("forkpty"),
		    x307_sym_nonnull("openpty"));
		r("b iconv %d %d", x307_sym_nonnull("iconv_open"),
		    x307_sym_nonnull("iconv"));
		return;
	case 5: {
		void *p;
		void *h;

		r("a err=%d ", dlerror() == NULL);
		p = dlsym(RTLD_DEFAULT, "no_such_symbol_xyz");
		r("b null=%d err=%d ", p == NULL, dlerror() != NULL);
		r("c cleared=%d ", dlerror() == NULL);
		h = dlopen(NULL, RTLD_LAZY);
		r("d open=%d ", h != NULL);
		r("e printf=%d ", h && dlsym(h, "printf") != NULL);
		if (h)
			dlclose(h);
		h = dlopen("/no/such/file.dylib", RTLD_LAZY);
		r("f open=%d err=%d", h == NULL, dlerror() != NULL);
		return;
	}
	default: {
		void *a = dlsym(RTLD_DEFAULT, "strlen");
		void *b = dlsym(RTLD_NEXT, "strlen");
		void *c = dlsym(RTLD_SELF, "strlen");

		r("a next=%d ", b != NULL);
		r("b same=%d ", a == b);
		r("c self=%d", c != NULL);
		return;
	}
	}
}

/* ---------------- spawn10 ---------------- */

static int
x307_readfile(const char *p, char *b, size_t cap)
{
	FILE *f = fopen(p, "r");
	size_t n;

	if (!f)
		return -1;
	n = fread(b, 1, cap - 1, f);
	b[n] = 0;
	fclose(f);
	return (int)n;
}

static void
x307_spawn10(int i)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	char *argv[4];
	char b[128];
	pid_t pid;
	int st, rc;

	switch (i) {
	case 0:
		unlink("c0.txt");
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addopen(&fa, 1, "c0.txt",
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		argv[0] = (char *)self_path;
		argv[1] = "--c307-echo";
		argv[2] = "hello";
		argv[3] = NULL;
		st = 0;
		rc = posix_spawn(&pid, self_path, &fa, NULL, argv, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		posix_spawn_file_actions_destroy(&fa);
		r("a rc=%d exited=%d code=%d ", rc, WIFEXITED(st),
		    WEXITSTATUS(st));
		r("b file=[%s]", x307_readfile("c0.txt", b, sizeof b) >= 0 ?
		    b : "-");
		return;
	case 1:
		unlink("c1.txt");
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addopen(&fa, 5, "c1.txt",
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		posix_spawn_file_actions_adddup2(&fa, 5, 1);
		posix_spawn_file_actions_addclose(&fa, 5);
		posix_spawn_file_actions_addclose(&fa, 0);
		argv[0] = (char *)self_path;
		argv[1] = "--c307-readstdin";
		argv[2] = NULL;
		st = 0;
		rc = posix_spawn(&pid, self_path, &fa, NULL, argv, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		posix_spawn_file_actions_destroy(&fa);
		r("a rc=%d code=%d ", rc, WEXITSTATUS(st));
		r("b file=[%s]", x307_readfile("c1.txt", b, sizeof b) >= 0 ?
		    b : "-");
		return;
	case 2:
		unlink("c2.txt");
		umask(022);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addopen(&fa, 1, "c2.txt",
		    O_WRONLY | O_CREAT | O_APPEND, 0666);
		posix_spawn_file_actions_addopen(&fa, 0, "/dev/null",
		    O_RDONLY, 0);
		argv[0] = (char *)self_path;
		argv[1] = "--c307-echo";
		argv[2] = "mode";
		argv[3] = NULL;
		st = 0;
		rc = posix_spawn(&pid, self_path, &fa, NULL, argv, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		posix_spawn_file_actions_destroy(&fa);
		{
			struct stat sb;

			stat("c2.txt", &sb);
			r("a mode=%o ", (unsigned)(sb.st_mode & 0777));
		}
		r("b file=[%s]", x307_readfile("c2.txt", b, sizeof b) >= 0 ?
		    b : "-");
		return;
	case 3:
		posix_spawnattr_init(&at);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGDEF |
		    POSIX_SPAWN_SETSIGMASK);
		{
			sigset_t def, mask;

			sigemptyset(&def);
			sigaddset(&def, SIGTERM);
			posix_spawnattr_setsigdefault(&at, &def);
			sigemptyset(&mask);
			sigaddset(&mask, SIGUSR1);
			posix_spawnattr_setsigmask(&at, &mask);
		}
		argv[0] = (char *)self_path;
		argv[1] = "--c307-sigstate";
		argv[2] = NULL;
		st = 0;
		rc = posix_spawn(&pid, self_path, NULL, &at, argv, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		posix_spawnattr_destroy(&at);
		r("a rc=%d term=%d sig=%d ", rc, WIFSIGNALED(st),
		    WIFSIGNALED(st) ? WTERMSIG(st) : 0);
		return;
	case 4: {
		int fd1, fd2;
		char nb[16];

		unlink("c4a.txt");
		unlink("c4b.txt");
		fd1 = open("c4a.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
		fd2 = open("c4b.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
		snprintf(nb, sizeof nb, "%d", fd2);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fd1, 1);
		posix_spawnattr_init(&at);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_CLOEXEC_DEFAULT |
		    POSIX_SPAWN_SETPGROUP);
		posix_spawnattr_setpgroup(&at, 0);
		argv[0] = (char *)self_path;
		argv[1] = "--c307-fdstate";
		argv[2] = nb;
		argv[3] = NULL;
		st = 0;
		rc = posix_spawn(&pid, self_path, &fa, &at, argv, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("a rc=%d code=%d ", rc, WEXITSTATUS(st));
		x307_readfile("c4a.txt", b, sizeof b);
		r("b file=[%s] ", b);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
		st = 0;
		rc = posix_spawn(&pid, self_path, &fa, &at, argv, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("c rc=%d code=%d ", rc, WEXITSTATUS(st));
		x307_readfile("c4a.txt", b, sizeof b);
		r("d file=[%s]", b);
		posix_spawnattr_destroy(&at);
		posix_spawn_file_actions_destroy(&fa);
		close(fd1);
		close(fd2);
		return;
	}
	case 5:
		unlink("c5.txt");
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addopen(&fa, 1, "c5.txt",
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		argv[0] = (char *)"echo";
		argv[1] = (char *)"hi";
		argv[2] = NULL;
		st = 0;
		setenv("PATH", "/bin:/usr/bin", 1);
		rc = posix_spawnp(&pid, "echo", &fa, NULL, argv, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		posix_spawn_file_actions_destroy(&fa);
		r("a rc=%d code=%d ", rc, WEXITSTATUS(st));
		x307_readfile("c5.txt", b, sizeof b);
		r("b file=[%s] ", b);
		rc = posix_spawnp(&pid, "no_such_prog_xyz", NULL, NULL,
		    argv, environ);
		r("b enoent=%d ", rc == ENOENT);
		rc = posix_spawn(&pid, "/no/such/prog", NULL, NULL, argv,
		    environ);
		r("c enoent=%d", rc == ENOENT);
		return;
	default: {
		char *env1[] = {"C307V=abc", NULL};
		char *env2[] = {NULL};
		int fd;

		unlink("c6.txt");
		fd = open("c6.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fd, 1);
		mkdir("sub", 0755);
		posix_spawn_file_actions_addchdir_np(&fa, "sub");
		argv[0] = (char *)self_path;
		argv[1] = "--c307-envstate";
		argv[2] = NULL;
		st = 0;
		rc = posix_spawn(&pid, self_path, &fa, NULL, argv, env1);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("a rc=%d code=%d ", rc, WEXITSTATUS(st));
		x307_readfile("c6.txt", b, sizeof b);
		r("b file=[%s] ", b);
		close(fd);
		unlink("c6.txt");
		fd = open("c6.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fd, 1);
		st = 0;
		rc = posix_spawn(&pid, self_path, &fa, NULL, argv, env2);
		if (rc == 0)
			waitpid(pid, &st, 0);
		x307_readfile("c6.txt", b, sizeof b);
		r("c rc=%d file=[%s]", rc, b);
		close(fd);
		posix_spawn_file_actions_destroy(&fa);
		return;
	}
	}
}

/* ---------------- env13 ---------------- */

static void
x307_env13(int i)
{
	switch (i) {
	case 0:
		unsetenv("C307A");
		r("a %d ", setenv("C307A", "1", 0));
		r("b [%s] ", getenv("C307A"));
		r("c %d ", setenv("C307A", "2", 0));
		r("d [%s] ", getenv("C307A"));
		r("e %d ", setenv("C307A", "3", 1));
		r("f [%s] ", getenv("C307A"));
		r("g %d ", unsetenv("C307A"));
		r("h %d ", getenv("C307A") != NULL);
		r("i %d", unsetenv("C307A"));
		return;
	case 1:
		errno = 0;
		r("a %d e=%d ", setenv("", "x", 1), errno == EINVAL);
		errno = 0;
		r("b %d e=%d ", setenv("A=B", "x", 1), errno == EINVAL);
		errno = 0;
		r("c %d e=%d", unsetenv(""), errno == EINVAL);
		return;
	case 2: {
		char pv[] = "C307B=hello";
		char pv2[] = "C307B=bye";

		r("a %d [%s] ", putenv(pv), getenv("C307B"));
		pv[6] = 'H';
		r("b [%s] ", getenv("C307B"));
		r("c %d [%s] ", putenv(pv2), getenv("C307B"));
		unsetenv("C307B");
		r("d %d", getenv("C307B") != NULL);
		return;
	}
	case 3:
		setenv("C307C", "", 1);
		r("a [%s] len=%zu ", getenv("C307C"),
		    strlen(getenv("C307C")));
		r("b %d ", getenv("C307_UNSET_XYZ") == NULL);
		unsetenv("C307C");
		r("c %d", getenv("C307C") != NULL);
		return;
	case 4: {
		char *av[] = {"prog", "-a", "-b", "arg", "--", "-c", NULL};
		int ac = 6, k;

		optind = 1;
		optreset = 1;
		while ((k = getopt(ac, av, "ab")) != -1)
			r("[%c:%d]", k, optind);
		r(" ind=%d ", optind);
		r("arg=[%s] ", av[optind] ? av[optind] : "-");
		optind = 1;
		optreset = 1;
		{
			char *av2[] = {"p", "-c", NULL};
			k = getopt(2, av2, "c:");
			r("m1=%c ", k);
			optind = 1;
			optreset = 1;
			k = getopt(2, av2, ":c:");
			r("m2=%c ", k);
			r("optopt=%c ", optopt);
		}
		{
			char *av3[] = {"p", "-z", NULL};
			optind = 1;
			optreset = 1;
			k = getopt(2, av3, "a");
			r("u=%c ", k);
			r("optopt=%c", optopt);
		}
		return;
	}
	case 5: {
		struct option lo[] = {
			{"alpha", no_argument, NULL, 'a'},
			{"beta", required_argument, NULL, 'b'},
			{"gamma", optional_argument, NULL, 'g'},
			{0, 0, 0, 0},
		};
		char *av[] = {"p", "--alpha", "--beta=2", "--gamma=x", "--gam",
		    "-a", "--unknown", NULL};
		int ac = 7, k, idx;

		optind = 1;
		optreset = 1;
		while ((idx = -1, k = getopt_long(ac, av, "a", lo,
		    &idx)) != -1)
			r("[%c:%d:%s]", k, idx,
			    optarg ? optarg : "-");
		r(" ind=%d", optind);
		return;
	}
	default: {
		char *av[] = {"p", "-a", "file", NULL};
		int k;

		optind = 1;
		optreset = 1;
		k = getopt(3, av, "a");
		r("a %d ind=%d ", k, optind);
		optind = 1;
		optreset = 1;
		k = getopt(3, av, "-a");
		r("b %d arg=[%s] ind=%d ", k, optarg ? optarg : "-", optind);
		k = getopt(3, av, "-a");
		r("c %d ind=%d ", k, optind);
		k = getopt(3, av, "-a");
		r("d %d ind=%d", k, optind);
		return;
	}
	}
}

/* ---------------- tmpfile12 ---------------- */

static int
x307_dircount(const char *p)
{
	DIR *d = opendir(p);
	struct dirent *e;
	int n = 0;

	if (!d)
		return -1;
	while ((e = readdir(d)) != NULL)
		if (strcmp(e->d_name, ".") && strcmp(e->d_name, ".."))
			n++;
	closedir(d);
	return n;
}

static void
x307_tmpfile12(int i)
{
	struct stat sb;
	int fd;

	if (!mkcase())
		return;
	switch (i) {
	case 0: {
		char t1[] = "mk0XXXXXX", t2[] = "mk0XXXXXX";

		fd = mkstemp(t1);
		r("a fd=%d exists=%d ", fd >= 0, access(t1, F_OK) == 0);
		fstat(fd, &sb);
		r("b mode=%o nlink=%d ", (unsigned)(sb.st_mode & 0777),
		    (int)sb.st_nlink);
		int fd2 = mkstemp(t2);

		r("c diff=%d ", strcmp(t1, t2) != 0);
		close(fd);
		close(fd2);
		return;
	}
	case 1: {
		char t1[] = "mtXXXXXX", t2[] = "mtXXXXXX", bad[] = "noX";
		char *p;

		p = mktemp(t1);
		r("a same=%d exists=%d len=%zu ", p == t1,
		    access(t1, F_OK) == 0, strlen(t1));
		mktemp(t2);
		r("b diff=%d ", strcmp(t1, t2) != 0);
		errno = 0;
		p = mktemp(bad);
		r("c p=%d err=%d", p == bad, errno);
		return;
	}
	case 2: {
		char t1[] = "msXXXXXX.txt", bad[] = "msXXXXXX";

		fd = mkstemps(t1, 4);
		r("a fd=%d suffix=[%s] ", fd >= 0,
		    t1 + strlen(t1) - 4);
		close(fd);
		errno = 0;
		fd = mkstemps(bad, 6);
		r("b fd=%d err=%d", fd < 0, errno);
		return;
	}
	case 3: {
		char d1[] = "mdXXXXXX", bad[] = "nodir";
		char *p;

		p = mkdtemp(d1);
		stat(d1, &sb);
		r("a p=%d dir=%d mode=%o ", p == d1, S_ISDIR(sb.st_mode),
		    (unsigned)(sb.st_mode & 0777));
		errno = 0;
		p = mkdtemp(bad);
		r("b p=%d err=%d", p == NULL, errno);
		return;
	}
	case 4: {
		char t1[] = "moXXXXXX";

		fd = mkostemp(t1, O_CLOEXEC);
		r("a fd=%d cloexec=%d ", fd >= 0,
		    (fcntl(fd, F_GETFD) & FD_CLOEXEC) != 0);
		close(fd);
		return;
	}
	case 5: {
		FILE *f;
		struct stat sb;
		int before, after;

		before = x307_dircount(".");
		f = tmpfile();
		r("a open=%d ", f != NULL);
		if (!f)
			return;
		fstat(fileno(f), &sb);
		r("b nlink=%d ", (int)sb.st_nlink);
		fclose(f);
		after = x307_dircount(".");
		r("c before=%d after=%d", before, after);
		return;
	}
	default: {
		char *p;
		char tb[L_tmpnam];
		char *t;

		p = tempnam(c183_wd, "pfx");
		r("a prefix=%d dirmatch=%d ", p && strncmp(p, "pfx", 3) == 0,
		    p && strncmp(p, c183_wd, strlen(c183_wd)) == 0);
		free(p);
		t = tmpnam(tb);
		r("b same=%d abs=%d tmp=%d", t == tb, t && t[0] == '/',
		    t && strstr(t, "tmp") != NULL);
		return;
	}
	}
}

/* ---------------- syslog9 ---------------- */

static void
x307_syslog9(int i)
{
	int old, cur;

	switch (i) {
	case 0:
		old = setlogmask(LOG_UPTO(LOG_ERR));
		r("a %d ", old != 0);
		old = setlogmask(LOG_MASK(LOG_INFO));
		r("b %d ", old == LOG_UPTO(LOG_ERR));
		cur = setlogmask(0);
		r("c %d ", cur == LOG_MASK(LOG_INFO));
		old = setlogmask(LOG_UPTO(LOG_DEBUG));
		r("d %d ", old == LOG_MASK(LOG_INFO));
		r("e %x %x %x", LOG_MASK(LOG_EMERG), LOG_MASK(LOG_DEBUG),
		    LOG_UPTO(LOG_INFO));
		return;
	case 1:
		openlog("C307", LOG_PID, LOG_USER);
		r("a %d ", setlogmask(LOG_UPTO(LOG_WARNING)) != 0);
		syslog(LOG_ERR, "c307 test %d", 1);
		syslog(LOG_DEBUG, "c307 filtered %d", 2);
		closelog();
		openlog(NULL, 0, 0);
		closelog();
		r("b done=1");
		return;
	case 2:
		openlog("C307", LOG_PID | LOG_NDELAY, LOG_USER);
		errno = ENOENT;
		syslog(LOG_ERR, "err %m");
		errno = EINVAL;
		syslog(LOG_ERR, "err %m %d", 7);
		closelog();
		r("a done=1");
		return;
	case 3: {
		int pr;

		openlog("C307", LOG_PID, LOG_USER);
		for (pr = LOG_EMERG; pr <= LOG_DEBUG; pr++)
			syslog(pr, "pri %d", pr);
		closelog();
		r("a done=1");
		return;
	}
	case 4:
		setlogmask(LOG_UPTO(LOG_EMERG));
		cur = setlogmask(0);
		r("a %d ", cur == 1);
		setlogmask(LOG_UPTO(LOG_DEBUG));
		cur = setlogmask(0);
		r("b %x", cur);
		return;
	case 5:
		openlog("C307", LOG_PID | LOG_CONS | LOG_NDELAY | LOG_NOWAIT,
		    LOG_DAEMON);
		syslog(LOG_NOTICE, "opt %s", "test");
		closelog();
		r("a done=1");
		return;
	default:
		openlog("C307", LOG_PID, LOG_USER);
		setlogmask(LOG_UPTO(LOG_INFO));
		syslog(LOG_INFO, "%s", "");
		syslog(LOG_INFO, "%s", "x");
		syslog(LOG_WARNING, "%d%s%d", 1, "y", 2);
		closelog();
		r("a done=1");
		return;
	}
}

/* ---------------- err4 ---------------- */

static FILE *x307_errf;

static void
x307_err_exitfn(int code)
{
	fprintf(x307_errf, " exitfn=%d", code);
	fflush(x307_errf);
	_exit(0);
}

static void
x307_err_child(int which, const char *path)
{
	FILE *f = fopen(path, "w");

	if (!f)
		_exit(98);
	x307_errf = f;
	err_set_file(f);
	if (which == 6)
		err_set_exit(x307_err_exitfn);
	switch (which) {
	case 0:
		errno = ENOENT;
		err(1, "fmt %d", 7);
	case 1:
		errno = 0;
		warn("zero %d", 3);
		break;
	case 2:
		errx(2, "ex %d", 9);
	case 3:
		errno = EINVAL;
		warnx("wx %d", 4);
		break;
	case 4:
		errc(3, ENOENT, "ec %s", "s");
	case 5:
		warnc(EINVAL, "wc %d", 6);
		break;
	case 6:
		errno = ENOENT;
		err(1, "boom %d", 5);
	}
	fflush(f);
	_exit(0);
}

static void
x307_err4(int i)
{
	char b[512];
	char path[64];
	pid_t p;
	int st;

	if (!mkcase())
		return;
	snprintf(path, sizeof path, "err%d.txt", i);
	p = fork();
	if (p == 0)
		x307_err_child(i, path);
	waitpid(p, &st, 0);
	b[0] = 0;
	x307_readfile(path, b, sizeof b);
	r("a status=%d ", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	r("b [%s]", b);
}

/* ---------------- fts11 ---------------- */

struct x307_ftlines {
	char line[80][160];
	int n;
};

static int
x307_ftcmp(const void *a, const void *b)
{
	return strcmp(a, b);
}

static char
x307_fttype(int info)
{
	switch (info) {
	case FTS_D: return 'D';
	case FTS_DP: return 'P';
	case FTS_F: return 'F';
	case FTS_SL: return 'S';
	case FTS_SLNONE: return 'N';
	case FTS_DC: return 'C';
	case FTS_DNR: return 'R';
	case FTS_ERR: return 'E';
	case FTS_NS: return 'X';
	default: return '?';
	}
}

static void
x307_ftadd(struct x307_ftlines *fl, int level, int type, const char *path)
{
	if (fl->n >= 80)
		return;
	snprintf(fl->line[fl->n], sizeof fl->line[0], "%d:%c:%s", level,
	    x307_fttype(type), path);
	fl->n++;
}

static void
x307_ftprint(struct x307_ftlines *fl)
{
	int j;

	qsort(fl->line, (size_t)fl->n, sizeof fl->line[0], x307_ftcmp);
	for (j = 0; j < fl->n; j++)
		r("[%s]", fl->line[j]);
}

static int
x307_ftrev(const FTSENT **a, const FTSENT **b)
{
	return -strcmp((*a)->fts_name, (*b)->fts_name);
}

static void
x307_fts11(int i)
{
	FTS *ft;
	FTSENT *e;
	struct x307_ftlines fl;
	char *paths[] = {".", NULL};
	char *onep[] = {"sl", NULL};

	if (!mkcase())
		return;
	x307_mkfile("a");
	x307_mkfile("b");
	mkdir("d", 0755);
	x307_mkfile("d/e");
	symlink("a", "sl");
	symlink("d", "dl");
	symlink(".", "loop");
	mkdir("d1", 0755);
	mkdir("d1/d2", 0755);
	x307_mkfile("d1/d2/f");
	memset(&fl, 0, sizeof fl);
	switch (i) {
	case 0:
		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
		while ((e = fts_read(ft)) != NULL)
			x307_ftadd(&fl, e->fts_level, e->fts_info, e->fts_path);
		fts_close(ft);
		x307_ftprint(&fl);
		return;
	case 1:
		ft = fts_open(paths, FTS_LOGICAL | FTS_NOCHDIR, NULL);
		while ((e = fts_read(ft)) != NULL)
			x307_ftadd(&fl, e->fts_level, e->fts_info, e->fts_path);
		fts_close(ft);
		x307_ftprint(&fl);
		return;
	case 2:
		ft = fts_open(onep, FTS_PHYSICAL | FTS_COMFOLLOW, NULL);
		while ((e = fts_read(ft)) != NULL)
			x307_ftadd(&fl, e->fts_level, e->fts_info,
			    e->fts_name);
		fts_close(ft);
		x307_ftprint(&fl);
		return;
	case 3:
		ft = fts_open(paths, FTS_PHYSICAL, NULL);
		while ((e = fts_read(ft)) != NULL)
			x307_ftadd(&fl, e->fts_level, e->fts_info,
			    e->fts_name);
		fts_close(ft);
		x307_ftprint(&fl);
		return;
	case 4:
		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
		e = fts_read(ft);
		x307_ftadd(&fl, e->fts_level, e->fts_info, e->fts_name);
		{
			FTSENT *ch = fts_children(ft, 0);
			for (; ch; ch = ch->fts_link)
				x307_ftadd(&fl, ch->fts_level, ch->fts_info,
				    ch->fts_name);
		}
		fts_close(ft);
		x307_ftprint(&fl);
		return;
	case 5:
		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, x307_ftrev);
		while ((e = fts_read(ft)) != NULL)
			x307_ftadd(&fl, e->fts_level, e->fts_info, e->fts_path);
		fts_close(ft);
		for (int j = 0; j < fl.n; j++)
			r("[%s]", fl.line[j]);
		return;
	default: {
		int skipped = 0, followed = 0;

		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
		while ((e = fts_read(ft)) != NULL) {
			if (e->fts_level == 1 && e->fts_info == FTS_D &&
			    strcmp(e->fts_name, "d") == 0) {
				fts_set(ft, e, FTS_SKIP);
				skipped++;
			}
			if (e->fts_level == 1 && e->fts_info == FTS_SL &&
			    strcmp(e->fts_name, "sl") == 0) {
				fts_set(ft, e, FTS_FOLLOW);
				followed++;
			}
			x307_ftadd(&fl, e->fts_level, e->fts_info,
			    e->fts_path);
		}
		fts_close(ft);
		r("a skip=%d follow=%d ", skipped, followed);
		x307_ftprint(&fl);
		onep[0] = "no_such_path_xyz";
		ft = fts_open(onep, FTS_PHYSICAL, NULL);
		e = ft ? fts_read(ft) : NULL;
		r("b info=%c errno=%d ", e ? x307_fttype(e->fts_info) : '-',
		    e ? e->fts_errno : 0);
		e = ft ? fts_read(ft) : NULL;
		r("c e=%d", e == NULL);
		if (ft)
			fts_close(ft);
		return;
	}
	}
}

/* ---------------- registration ---------------- */

static void
c307_register(void)
{
	int i, before;

	c301_register();
	before = c183_ncases;
	for (i = 0; i < 7; i++)
		addf("printf19", i, x307_printf19);
	for (i = 0; i < 7; i++)
		addf("scanf16", i, x307_scanf16);
	for (i = 0; i < 7; i++)
		addf("stdio19", i, x307_stdio19);
	for (i = 0; i < 7; i++)
		addf("stdlib24", i, x307_stdlib24);
	for (i = 0; i < 7; i++)
		addf("wchar16", i, x307_wchar16);
	for (i = 0; i < 7; i++)
		addf("locale22", i, x307_locale22);
	for (i = 0; i < 7; i++)
		addf("glob23", i, x307_glob23);
	for (i = 0; i < 7; i++)
		addf("time17", i, x307_time17);
	for (i = 0; i < 7; i++)
		addf("ndbm13", i, x307_ndbm13);
	for (i = 0; i < 7; i++)
		addf("regex24", i, x307_regex24);
	for (i = 0; i < 7; i++)
		addf("sym8", i, x307_sym8);
	for (i = 0; i < 7; i++)
		addf("spawn10", i, x307_spawn10);
	for (i = 0; i < 7; i++)
		addf("env13", i, x307_env13);
	for (i = 0; i < 7; i++)
		addf("tmpfile12", i, x307_tmpfile12);
	for (i = 0; i < 7; i++)
		addf("syslog9", i, x307_syslog9);
	for (i = 0; i < 7; i++)
		addf("err4", i, x307_err4);
	for (i = 0; i < 7; i++)
		addf("fts11", i, x307_fts11);
	if (c183_ncases != before + 119) {
		fprintf(stderr, "C307: case table overflow (%d + 119 != %d)\n",
		    before, c183_ncases);
		exit(2);
	}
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
	if (argc >= 2 && strcmp(argv[1], "--c292-sig") == 0) {
		sigset_t cur;

		sigprocmask(SIG_SETMASK, NULL, &cur);
		printf("blocked=%d\n", sigismember(&cur, SIGTERM));
		fflush(stdout);
		raise(SIGTERM);
		printf("after\n");
		_exit(0);
	}
	if (argc >= 3 && strcmp(argv[1], "--c301-exit") == 0)
		_exit(atoi(argv[2]));
	if (argc >= 3 && strcmp(argv[1], "--c307-echo") == 0) {
		printf("%s", argv[2]);
		fflush(stdout);
		_exit(0);
	}
	if (argc >= 2 && strcmp(argv[1], "--c307-readstdin") == 0) {
		char cb[8];
		ssize_t cn = read(0, cb, sizeof cb);

		printf("rd=%zd err=%d", cn, cn < 0 ? errno : 0);
		fflush(stdout);
		_exit(0);
	}
	if (argc >= 2 && strcmp(argv[1], "--c307-sigstate") == 0) {
		sigset_t cur;
		struct sigaction sa;

		sigprocmask(SIG_SETMASK, NULL, &cur);
		sigaction(SIGTERM, NULL, &sa);
		printf("blocked=%d dfl=%d ",
		    sigismember(&cur, SIGUSR1), sa.sa_handler == SIG_DFL);
		fflush(stdout);
		raise(SIGTERM);
		_exit(0);
	}
	if (argc >= 3 && strcmp(argv[1], "--c307-fdstate") == 0) {
		int fd = atoi(argv[2]);
		int fl = fcntl(fd, F_GETFD);

		printf("fd=%d errno=%d pgrp=%d", fl, fl < 0 ? errno : 0,
		    getpgrp() == getpid());
		fflush(stdout);
		_exit(0);
	}
	if (argc >= 2 && strcmp(argv[1], "--c307-envstate") == 0) {
		char cwd[PATH_MAX];
		const char *v = getenv("C307V");
		const char *base = "";
		const char *q;

		if (getcwd(cwd, sizeof cwd))
			for (q = cwd; *q; q++)
				if (*q == '/')
					base = q + 1;
		printf("v=%s insub=%d", v ? v : "-",
		    strcmp(base, "sub") == 0);
		fflush(stdout);
		_exit(0);
	}
	if (argc >= 2 && strcmp(argv[1], "--c301-sig") == 0) {
		signal(SIGTERM, SIG_DFL);
		raise(SIGTERM);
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
		fprintf(stderr, "C301: cannot create work dir\n");
		return 2;
	}
	c307_register();

	if (!check) {
		const char *only = getenv("C307_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c307.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C301: cannot open golden %s\n",
			    argv[2]);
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

				snprintf(key, sizeof key, "c307.%s",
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
					printf("C307-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C307-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C307-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C307-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
