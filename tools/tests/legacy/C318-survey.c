/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C318: libsystem_c breadth 29.  Extends C313 with fresh corners in the
 * remaining libsystem_c families: regex matrices, glob flags, iconv
 * open/convert/close, scanf conversions, memory streams, getline edges,
 * setjmp/sigsetjmp semantics, collation and width, PRNG shapes,
 * div/ldiv/lldiv/imaxdiv, qsort_r, atexit ordering, tempnam/mkdtemp,
 * strerror_r and fdopen/freopen.  The C313 corpus is included unchanged
 * (C318-build.sh generates a copy with its main renamed) and its families
 * are registered first.  Usage as C230: no args prints c318.<case>=<value>
 * lines for the libc it is linked against; "--check <golden>" compares them.
 */
#include <dlfcn.h>
#include <getopt.h>
#include <langinfo.h>
#include <libgen.h>
#include <monetary.h>
#include <pthread.h>
#include <search.h>
#include <spawn.h>
#include <wordexp.h>
#include <xlocale.h>
#include <setjmp.h>
#include <regex.h>
#include <glob.h>
#include <iconv.h>
#include <inttypes.h>

static int x318_cmp_str(const void *, const void *);

#include "C313-survey-inc.c"

/* ---------------- shared helpers ---------------- */

static int
x318_cmp_int(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return x < y ? -1 : x > y ? 1 : 0;
}

static int
x318_cmp_str(const void *a, const void *b)
{
	const char *const *p = a, *const *q = b;

	return strcmp(*p, *q);
}

static void
x318_mkfile(const char *name, const char *content)
{
	FILE *f = fopen(name, "w");

	if (f) {
		fputs(content, f);
		fclose(f);
	}
}

/* ---------------- regex2 ---------------- */

static void
x318_re_exec(const char *tag, regex_t *re, const char *s, size_t nm, int flags)
{
	regmatch_t m[8];
	size_t k;
	int rc;

	for (k = 0; k < 8; k++)
		m[k].rm_so = m[k].rm_eo = -1;
	rc = regexec(re, s, nm, m, flags);
	r("%s rc=%d", tag, rc);
	if (rc == 0)
		for (k = 0; k < nm; k++)
			r(" %d:%d", (int)m[k].rm_so, (int)m[k].rm_eo);
	r(" ");
}

static void
x318_regex2(int i)
{
	regex_t re;

	switch (i) {
	case 0:
		r("comp=%d ", regcomp(&re, "a\\{2,3\\}b", 0));
		x318_re_exec("a", &re, "xaaab", 1, 0);
		x318_re_exec("b", &re, "xb", 1, 0);
		x318_re_exec("c", &re, "aab", 1, 0);
		regfree(&re);
		return;
	case 1:
		r("comp=%d ", regcomp(&re, "(foo)(bar)", REG_EXTENDED));
		x318_re_exec("a", &re, "xxfoobar", 3, 0);
		regfree(&re);
		r("comp=%d ", regcomp(&re, "^(foo|bar)+$", REG_EXTENDED));
		x318_re_exec("b", &re, "foobarfoo", 1, 0);
		x318_re_exec("c", &re, "foo!", 1, 0);
		regfree(&re);
		return;
	case 2: {
		static const struct { const char *pat; int flags; } t[] = {
			{ "*a", REG_EXTENDED },
			{ "a{3,2}", REG_EXTENDED },
			{ "(", REG_EXTENDED },
			{ "[z-a]", 0 },
			{ "a\\", 0 },
			{ "\\1", REG_EXTENDED },
			{ "[[:foo:]]", 0 },
		};
		int k;

		for (k = 0; k < 7; k++) {
			char buf[128];
			int rc;

			memset(&re, 0, sizeof re);
			memset(buf, 0, sizeof buf);
			rc = regcomp(&re, t[k].pat, t[k].flags);
			r("%d:[%s] rc=%d ", k, esc(t[k].pat), rc);
			if (rc == 0)
				regfree(&re);
			else {
				regerror(rc, &re, buf, sizeof buf);
				r("msg=[%s] ", buf);
			}
		}
		return;
	}
	case 3:
		regcomp(&re, ".", REG_NEWLINE);
		x318_re_exec("dot", &re, "a\nb", 1, 0);
		x318_re_exec("dot2", &re, "\nb", 1, 0);
		regfree(&re);
		regcomp(&re, "^b", REG_NEWLINE);
		x318_re_exec("caret", &re, "a\nb", 1, 0);
		regfree(&re);
		regcomp(&re, "^b", 0);
		x318_re_exec("caret0", &re, "a\nb", 1, 0);
		regfree(&re);
		regcomp(&re, "a$", REG_NEWLINE);
		x318_re_exec("dollar", &re, "a\nb", 1, 0);
		regfree(&re);
		return;
	case 4:
		regcomp(&re, "^abc$", 0);
		x318_re_exec("plain", &re, "abc", 1, 0);
		x318_re_exec("nb", &re, "abc", 1, REG_NOTBOL);
		x318_re_exec("ne", &re, "abc", 1, REG_NOTEOL);
		x318_re_exec("both", &re, "abc", 1, REG_NOTBOL | REG_NOTEOL);
		regfree(&re);
		regcomp(&re, "abc$", 0);
		x318_re_exec("ne2", &re, "abc", 1, REG_NOTEOL);
		regfree(&re);
		return;
	case 5: {
		regmatch_t pm[2];
		char bin[8] = { 'a', 0, 'b', 'b', 'b', 'z', 0, 0 };
		int rc;

		regcomp(&re, "b+", 0);
		pm[0].rm_so = 2; pm[0].rm_eo = 7;
		pm[1].rm_so = pm[1].rm_eo = -1;
		rc = regexec(&re, "xaabbbz", 2, pm, REG_STARTEND);
		r("a rc=%d %d:%d grp=%d ", rc, (int)pm[0].rm_so,
		    (int)pm[0].rm_eo, (int)pm[1].rm_so);
		pm[0].rm_so = 0; pm[0].rm_eo = 3;
		rc = regexec(&re, "xaabbbz", 2, pm, REG_STARTEND);
		r("b rc=%d ", rc);
		pm[0].rm_so = 2; pm[0].rm_eo = 5;
		rc = regexec(&re, bin, 2, pm, REG_STARTEND);
		r("c rc=%d %d:%d", rc, (int)pm[0].rm_so, (int)pm[0].rm_eo);
		regfree(&re);
		return;
	}
	case 6: {
		regmatch_t m[3];
		int rc, k;

		regcomp(&re, "(a)(b)", 0);
		for (k = 0; k < 3; k++)
			m[k].rm_so = m[k].rm_eo = -9;
		rc = regexec(&re, "ab", 2, m, 0);
		r("a rc=%d ", rc);
		for (k = 0; k < 3; k++)
			r("%d:%d ", (int)m[k].rm_so, (int)m[k].rm_eo);
		regfree(&re);
		regcomp(&re, "(a)(b)", REG_NOSUB);
		for (k = 0; k < 3; k++)
			m[k].rm_so = m[k].rm_eo = -8;
		rc = regexec(&re, "ab", 3, m, 0);
		r("b rc=%d ", rc);
		for (k = 0; k < 3; k++)
			r("%d:%d ", (int)m[k].rm_so, (int)m[k].rm_eo);
		regfree(&re);
		return;
	}
	}
}

/* ---------------- glob2 ---------------- */

static void
x318_glob_show(const char *tag, glob_t *g, int dosort)
{
	size_t k, n = g->gl_pathc;
	char *v[64];

	if (n > 64)
		n = 64;
	for (k = 0; k < n; k++)
		v[k] = g->gl_pathv[k];
	if (dosort)
		qsort(v, n, sizeof v[0], x318_cmp_str);
	r("%s c=%d [", tag, (int)g->gl_pathc);
	for (k = 0; k < n; k++)
		r("%s%s", k ? "," : "", v[k]);
	r("] ");
}

static void
x318_glob2(int i)
{
	glob_t g;

	if (!mkcase())
		return;
	memset(&g, 0, sizeof g);
	switch (i) {
	case 0:
		x318_mkfile("f.txt", "x");
		mkdir("d", 0755);
		r("a rc=%d ", glob("f*", GLOB_MARK, NULL, &g));
		x318_glob_show("a", &g, 0);
		globfree(&g);
		memset(&g, 0, sizeof g);
		r("b rc=%d ", glob("d*", GLOB_MARK, NULL, &g));
		x318_glob_show("b", &g, 0);
		globfree(&g);
		return;
	case 1:
		x318_mkfile("b", "");
		x318_mkfile("a", "");
		x318_mkfile("c", "");
		r("a rc=%d ", glob("*", 0, NULL, &g));
		x318_glob_show("a", &g, 0);
		globfree(&g);
		memset(&g, 0, sizeof g);
		r("b rc=%d ", glob("*", GLOB_NOSORT, NULL, &g));
		x318_glob_show("b", &g, 1);
		globfree(&g);
		return;
	case 2:
		x318_mkfile("a.txt", "");
		r("a rc=%d ", glob("no*such", 0, NULL, &g));
		r("a c=%d ", (int)g.gl_pathc);
		globfree(&g);
		memset(&g, 0, sizeof g);
		r("b rc=%d ", glob("no*such", GLOB_NOCHECK, NULL, &g));
		x318_glob_show("b", &g, 0);
		globfree(&g);
		memset(&g, 0, sizeof g);
		r("c rc=%d ", glob("a*", GLOB_NOCHECK, NULL, &g));
		x318_glob_show("c", &g, 0);
		globfree(&g);
		return;
	case 3:
		x318_mkfile("a.t", "");
		x318_mkfile("b.m", "");
		r("a rc=%d ", glob("*.t", 0, NULL, &g));
		r("b rc=%d ", glob("*.m", GLOB_APPEND, NULL, &g));
		x318_glob_show("ab", &g, 1);
		globfree(&g);
		return;
	case 4:
		x318_mkfile("one", "");
		g.gl_offs = 2;
		r("a rc=%d ", glob("one", GLOB_DOOFFS, NULL, &g));
		r("b offs=%d c=%d ", (int)g.gl_offs, (int)g.gl_pathc);
		r("c p0=%d p1=%d p2=[%s]", g.gl_pathv[0] == NULL,
		    g.gl_pathv[1] == NULL, g.gl_pathv[2]);
		globfree(&g);
		return;
	case 5:
		x318_mkfile("a", "");
		x318_mkfile("b1", "");
		x318_mkfile("b2", "");
		r("a rc=%d ", glob("{a,b{1,2}}", GLOB_BRACE, NULL, &g));
		x318_glob_show("a", &g, 0);
		globfree(&g);
		return;
	case 6:
		r("a rc=%d ", glob("plain", 0, NULL, &g));
		r("a c=%d ", (int)g.gl_pathc);
		globfree(&g);
		memset(&g, 0, sizeof g);
		r("b rc=%d ", glob("plain", GLOB_NOMAGIC, NULL, &g));
		x318_glob_show("b", &g, 0);
		globfree(&g);
		memset(&g, 0, sizeof g);
		x318_mkfile("p1", "");
		r("c rc=%d ", glob("p*", GLOB_NOMAGIC, NULL, &g));
		x318_glob_show("c", &g, 0);
		globfree(&g);
		return;
	}
}

/* ---------------- iconv2 ---------------- */

static void
x318_iconv2(int i)
{
	iconv_t cd;
	char inb[64], outb[128];
	char *in, *out;
	size_t inl, outl, rc, produced;

	switch (i) {
	case 0:
		memcpy(inb, "caf\xe9\xff", 5);
		in = inb; inl = 5;
		out = outb; outl = sizeof outb;
		cd = iconv_open("UTF-8", "ISO-8859-1");
		r("open=%d ", cd != (iconv_t)-1);
		if (cd == (iconv_t)-1)
			return;
		errno = 0;
		rc = iconv(cd, &in, &inl, &out, &outl);
		produced = sizeof outb - outl;
		r("rc=%d err=%d inl=%d out=[%s] ", (int)rc,
		    rc == (size_t)-1 ? errno : 0, (int)inl,
		    escb(outb, produced));
		r("close=%d", iconv_close(cd));
		return;
	case 1:
		memcpy(inb, "caf\xc3\xa9", 5);
		in = inb; inl = 5;
		out = outb; outl = 2;
		cd = iconv_open("ISO-8859-1", "UTF-8");
		errno = 0;
		rc = iconv(cd, &in, &inl, &out, &outl);
		produced = 2 - outl;
		r("rc=%d err=%d inl=%d prod=%d out=[%s] ", (int)rc,
		    rc == (size_t)-1 ? errno : 0, (int)inl, (int)produced,
		    escb(outb, produced));
		iconv_close(cd);
		return;
	case 2:
		memcpy(inb, "a\xff" "b", 3);
		in = inb; inl = 3;
		out = outb; outl = sizeof outb;
		cd = iconv_open("UTF-8", "UTF-8");
		errno = 0;
		rc = iconv(cd, &in, &inl, &out, &outl);
		produced = sizeof outb - outl;
		r("rc=%d err=%d inl=%d out=[%s] ", (int)rc,
		    rc == (size_t)-1 ? errno : 0, (int)inl,
		    escb(outb, produced));
		iconv_close(cd);
		return;
	case 3:
		memcpy(inb, "a\xc3", 2);
		in = inb; inl = 2;
		out = outb; outl = sizeof outb;
		cd = iconv_open("UTF-8", "UTF-8");
		errno = 0;
		rc = iconv(cd, &in, &inl, &out, &outl);
		produced = sizeof outb - outl;
		r("rc=%d err=%d inl=%d out=[%s] ", (int)rc,
		    rc == (size_t)-1 ? errno : 0, (int)inl,
		    escb(outb, produced));
		iconv_close(cd);
		return;
	case 4:
		memcpy(inb, "\xff\xfe" "a" "\0", 4);
		in = inb; inl = 4;
		out = outb; outl = sizeof outb;
		cd = iconv_open("UTF-8", "UTF-16");
		errno = 0;
		rc = iconv(cd, &in, &inl, &out, &outl);
		produced = sizeof outb - outl;
		r("a rc=%d err=%d inl=%d out=[%s] ", (int)rc,
		    rc == (size_t)-1 ? errno : 0, (int)inl,
		    escb(outb, produced));
		memcpy(inb, "b\0", 2);
		in = inb; inl = 2;
		out = outb; outl = sizeof outb;
		errno = 0;
		rc = iconv(cd, &in, &inl, &out, &outl);
		produced = sizeof outb - outl;
		r("b rc=%d err=%d out=[%s] ", (int)rc,
		    rc == (size_t)-1 ? errno : 0, escb(outb, produced));
		out = outb; outl = sizeof outb;
		errno = 0;
		rc = iconv(cd, NULL, NULL, &out, &outl);
		r("c rc=%d err=%d ", (int)rc, rc == (size_t)-1 ? errno : 0);
		out = outb; outl = sizeof outb;
		rc = iconv(cd, NULL, NULL, &out, &outl);
		r("d rc=%d ", (int)rc);
		iconv_close(cd);
		return;
	case 5:
		errno = 0;
		cd = iconv_open("NO-SUCH", "UTF-8");
		r("a cd=%d err=%d ", cd == (iconv_t)-1, errno);
		errno = 0;
		cd = iconv_open("UTF-8", "NO-SUCH");
		r("b cd=%d err=%d ", cd == (iconv_t)-1, errno);
		errno = 0;
		cd = iconv_open("UTF-8", "UTF-8");
		r("c cd=%d err=%d ", cd != (iconv_t)-1, errno);
		if (cd != (iconv_t)-1)
			iconv_close(cd);
		return;
	case 6:
		memcpy(inb, "x\xf0\x9f\x98\x80y", 6);
		in = inb; inl = 6;
		out = outb; outl = sizeof outb;
		cd = iconv_open("UTF-16LE", "UTF-8");
		errno = 0;
		rc = iconv(cd, &in, &inl, &out, &outl);
		produced = sizeof outb - outl;
		r("rc=%d err=%d inl=%d out=[%s] ", (int)rc,
		    rc == (size_t)-1 ? errno : 0, (int)inl,
		    escb(outb, produced));
		iconv_close(cd);
		return;
	}
}

/* ---------------- scanf2 ---------------- */

static void
x318_scanf2(int i)
{
	switch (i) {
	case 0: {
		int d = 0, iv = 0, o = 0, x = 0, w1 = 0, w2 = 0;
		unsigned u = 0;
		int rc = sscanf("42 0x1f 077 0xff 4294967295",
		    "%d %i %o %x %u", &d, &iv, &o, &x, &u);

		r("a rc=%d d=%d i=%d o=%d x=%d u=%u ", rc, d, iv, o, x, u);
		rc = sscanf("12345", "%3d%2d", &w1, &w2);
		r("b rc=%d w1=%d w2=%d", rc, w1, w2);
		return;
	}
	case 1: {
		float f = 0;
		double e = 0, g = 0, a = 0;
		int rc = sscanf("1.5 2.5e2 0.125 0x1.8p1",
		    "%f %le %lg %la", &f, &e, &g, &a);

		r("rc=%d f=%a e=%a g=%a a=%a", rc, (double)f, e, g, a);
		return;
	}
	case 2: {
		char s1[16] = "", s2[16] = "-", s3[16] = "-", s4[16] = "";
		int rc = sscanf("abc12 xyz", "%[a-z] %[^0-9] %s", s1, s2, s3);

		r("a rc=%d s1=[%s] s2=[%s] s3=[%s] ", rc, s1, s2, s3);
		rc = sscanf("12abc", "%*[0-9]%[a-z]", s2);
		r("b rc=%d s2=[%s] ", rc, s2);
		rc = sscanf("123", "%[a-z]", s3);
		r("c rc=%d s3=[%s] ", rc, s3);
		rc = sscanf("a]b", "%[]a]", s4);
		r("d rc=%d s4=[%s]", rc, s4);
		return;
	}
	case 3: {
		char a = '?', b = '?', c3[4] = "???";
		int rc = sscanf("abcd", "%c%c %3c", &a, &b, c3);

		r("rc=%d a=%d b=%d c=[%s]", rc, a, b, c3);
		return;
	}
	case 4: {
		int a = 0, b = 0, na = -1, nb = -1, n2 = -1;
		int rc = sscanf("12 34", "%d%n %d%n", &a, &na, &b, &nb);

		r("a rc=%d a=%d na=%d b=%d nb=%d ", rc, a, na, b, nb);
		rc = sscanf("7 8", "%*d%n", &n2);
		r("b rc=%d n=%d", rc, n2);
		return;
	}
	case 5: {
		signed char hh = 0;
		short h = 0;
		long l = 0;
		long long ll = 0;
		intmax_t j = 0;
		size_t z = 0;
		int rc = sscanf("127 -32768 2147483647 -9223372036854775808 "
		    "123456789012345 42", "%hhd %hd %ld %lld %jd %zu",
		    &hh, &h, &l, &ll, &j, &z);

		r("rc=%d hh=%d h=%d l=%ld ll=%lld j=%jd z=%zu",
		    rc, hh, h, l, ll, j, z);
		return;
	}
	case 6: {
		int a = -1, b = -1, rc;

		rc = sscanf("1 x", "%d %d", &a, &b);
		r("a rc=%d a=%d b=%d ", rc, a, b);
		a = -1; b = -1;
		rc = sscanf("1;2", "%d,%d", &a, &b);
		r("b rc=%d a=%d b=%d ", rc, a, b);
		rc = sscanf("", "%d", &a);
		r("c rc=%d ", rc);
		rc = sscanf("  ", "%d", &a);
		r("d rc=%d", rc);
		return;
	}
	}
}

/* ---------------- memstream2 ---------------- */

static void
x318_memstream2(int i)
{
	switch (i) {
	case 0: {
		char buf[] = "hello\nworld";
		char b[64];
		size_t k;
		FILE *f = fmemopen(buf, 11, "r");

		r("a f=%d ", f != NULL);
		if (!f)
			return;
		memset(b, 0, sizeof b);
		r("b line=[%s] ", fgets(b, sizeof b, f) ? esc(b) : "-");
		r("c pos=%ld ", ftell(f));
		memset(b, 0, sizeof b);
		k = fread(b, 1, sizeof b, f);
		r("d n=%zu [%s] eof=%d", k, escb(b, k), feof(f) != 0);
		fclose(f);
		return;
	}
	case 1: {
		char buf[8];
		FILE *f;
		size_t k;

		memset(buf, 'Z', sizeof buf);
		f = fmemopen(buf, 5, "w");
		r("a f=%d ", f != NULL);
		if (!f)
			return;
		k = fwrite("abc", 1, 3, f);
		r("b k=%zu pos=%ld ", k, ftell(f));
		fflush(f);
		r("c buf=[%s] ", escb(buf, 5));
		k = fwrite("de", 1, 2, f);
		r("d k=%zu pos=%ld ", k, ftell(f));
		k = fwrite("f", 1, 1, f);
		r("e k=%zu err=%d", k, ferror(f) != 0);
		fclose(f);
		return;
	}
	case 2: {
		char buf[8] = "ab";
		FILE *f;

		memset(buf + 2, 'Q', 6);
		f = fmemopen(buf, 8, "a");
		r("a f=%d pos=%ld ", f != NULL, f ? ftell(f) : -1);
		if (!f)
			return;
		fwrite("cd", 1, 2, f);
		fflush(f);
		r("b pos=%ld buf=[%s]", ftell(f), escb(buf, 8));
		fclose(f);
		return;
	}
	case 3: {
		char *bp = NULL;
		size_t sz = 0;
		FILE *f = open_memstream(&bp, &sz);

		r("a f=%d ", f != NULL);
		if (!f)
			return;
		fputs("one", f);
		fflush(f);
		r("b sz=%zu buf=[%s] ", sz, escb(bp, sz));
		fputs("two", f);
		fclose(f);
		r("c sz=%zu buf=[%s]", sz, escb(bp, sz));
		free(bp);
		return;
	}
	case 4: {
		char *bp = NULL;
		size_t sz = 0;
		FILE *f = open_memstream(&bp, &sz);

		fputs("abcd", f);
		fseek(f, 1, SEEK_SET);
		fputs("XY", f);
		fclose(f);
		r("sz=%zu buf=[%s]", sz, escb(bp, sz));
		free(bp);
		return;
	}
	case 5: {
		char b[8];
		FILE *f = fmemopen(NULL, 64, "w");

		r("a f=%d ", f != NULL);
		if (!f)
			return;
		fputs("abc", f);
		r("b pos=%ld ", ftell(f));
		fflush(f);
		r("c pos=%ld err=%d ", ftell(f), ferror(f) != 0);
		r("d n=%zu ", fread(b, 1, 4, f));
		r("e err=%d eof=%d", ferror(f) != 0, feof(f) != 0);
		fclose(f);
		return;
	}
	case 6: {
		char buf[6] = { 'a', 'b', 0, 'c', 'd', 'e' };
		char b[8];
		FILE *f = fmemopen(buf, 6, "r");
		size_t k;

		k = fread(b, 1, 6, f);
		r("a n=%zu [%s] ", k, escb(b, k));
		r("b end=%d ", fseek(f, 0, SEEK_END));
		r("c pos=%ld ", ftell(f));
		r("d n=%zu eof=%d", fread(b, 1, 1, f), feof(f) != 0);
		fclose(f);
		return;
	}
	}
}

/* ---------------- getline2 ---------------- */

static void
x318_getline2(int i)
{
	char path[64];
	FILE *f;

	switch (i) {
	case 0:
	case 5: {
		char *p = NULL;
		size_t cap = 0;
		ssize_t k;
		int idx = 0;

		snprintf(path, sizeof path, "gl%d.txt", i);
		x318_mkfile(path, "a\n\nbc\nlast");
		f = fopen(path, "r");
		if (!f)
			return;
		if (i == 0)
			while ((k = getline(&p, &cap, f)) != -1)
				r("%d n=%zd [%s] ", idx++, k, esc(p));
		else
			while (1) {
				size_t len = 0;
				const char *ln = fgetln(f, &len);

				if (!ln)
					break;
				r("%d n=%zu [%s] ", idx++, len, escb(ln, len));
			}
		r("end eof=%d err=%d", feof(f) != 0, ferror(f) != 0);
		free(p);
		fclose(f);
		return;
	}
	case 1: {
		char *p = NULL;
		size_t cap = 0;
		char big[128];
		ssize_t k;

		memset(big, 'x', 100);
		big[100] = '\n';
		big[101] = 0;
		x318_mkfile("gl1.txt", big);
		f = fopen("gl1.txt", "r");
		k = getline(&p, &cap, f);
		r("k=%zd cap=%d p=%d last=%c", k, cap > 0, p != NULL,
		    p && k > 0 ? p[k - 2] : '?');
		free(p);
		fclose(f);
		return;
	}
	case 2:
	case 3: {
		char *p = NULL;
		size_t cap = 0;
		ssize_t k;
		int idx = 0;

		x318_mkfile("gl23.txt", i == 2 ? "a:b:c\n" : "abc");
		f = fopen("gl23.txt", "r");
		while ((k = getdelim(&p, &cap, ':', f)) != -1)
			r("%d n=%zd [%s] ", idx++, k, esc(p));
		r("end eof=%d", feof(f) != 0);
		free(p);
		fclose(f);
		return;
	}
	case 4: {
		char *p = NULL;
		size_t cap = 0;
		ssize_t k;

		x318_mkfile("gl4.txt", "");
		f = fopen("gl4.txt", "r");
		errno = 0;
		k = getline(&p, &cap, f);
		r("k=%zd eof=%d err=%d", k, feof(f) != 0, ferror(f) != 0);
		free(p);
		fclose(f);
		return;
	}
	case 6: {
		char *p = NULL;
		size_t cap = 0;
		ssize_t k;
		FILE *g;

		x318_mkfile("gl6.txt", "x");
		g = fopen("gl6.txt", "w");
		fwrite("a\0b\n", 1, 4, g);
		fclose(g);
		f = fopen("gl6.txt", "r");
		k = getline(&p, &cap, f);
		r("k=%zd [%s]", k, k > 0 ? escb(p, (size_t)k) : "-");
		free(p);
		fclose(f);
		return;
	}
	}
}

/* ---------------- jmp1 ---------------- */

static sigjmp_buf x318_jb;
static void
x318_usr1(int s)
{
	(void)s;
	siglongjmp(x318_jb, 9);
}

static void
x318_jmp1(int i)
{
	jmp_buf jb;
	volatile int v;
	int rc;

	switch (i) {
	case 0:
		v = 0;
		if ((rc = setjmp(jb)) == 0) {
			v = 7;
			longjmp(jb, 1);
		}
		r("rc=%d v=%d", rc, v);
		return;
	case 1:
		if ((rc = setjmp(jb)) == 0)
			longjmp(jb, 0);
		r("zero=%d ", rc);
		if ((rc = _setjmp(jb)) == 0)
			_longjmp(jb, 5);
		r("und=%d", rc);
		return;
	case 2:
	case 3: {
		struct sigaction sa, old;
		sigset_t cur;

		memset(&sa, 0, sizeof sa);
		sa.sa_handler = x318_usr1;
		sigemptyset(&sa.sa_mask);
		sigaction(SIGUSR1, &sa, &old);
		rc = sigsetjmp(x318_jb, i == 2);
		if (rc == 0)
			raise(SIGUSR1);
		sigprocmask(SIG_SETMASK, NULL, &cur);
		r("rc=%d blocked=%d ", rc, sigismember(&cur, SIGUSR1));
		{
			sigset_t un;

			sigemptyset(&un);
			sigaddset(&un, SIGUSR1);
			sigprocmask(SIG_UNBLOCK, &un, NULL);
		}
		sigaction(SIGUSR1, &old, NULL);
		return;
	}
	case 4: {
		jmp_buf outer, inner;
		volatile int stage = 0;

		if (setjmp(outer) == 0) {
			if (setjmp(inner) == 0) {
				stage = 1;
				longjmp(outer, 3);
			} else {
				stage = 2;
			}
		}
		r("stage=%d", stage);
		return;
	}
	case 5:
		if ((rc = setjmp(jb)) == 0)
			longjmp(jb, -7);
		r("neg=%d ", rc);
		if ((rc = setjmp(jb)) == 0)
			longjmp(jb, 0);
		r("zero=%d", rc);
		return;
	case 6: {
		volatile int n = 0;

		if (setjmp(jb) < 3) {
			n++;
			longjmp(jb, n);
		}
		r("n=%d", n);
		return;
	}
	}
}

/* ---------------- coll2 ---------------- */

static void
x318_coll2(int i)
{
	switch (i) {
	case 0: {
		static const char *pairs[][2] = {
			{ "a", "b" }, { "A", "a" }, { "", "a" },
			{ "\xc3\xa9", "z" }, { "z", "\xc3\xa9" },
			{ "abc", "abc" },
		};
		int k;

		for (k = 0; k < 6; k++) {
			int c = strcoll(pairs[k][0], pairs[k][1]);

			r("%s|%s=%d ", esc(pairs[k][0]), esc(pairs[k][1]),
			    c < 0 ? -1 : c > 0 ? 1 : 0);
		}
		return;
	}
	case 1:
		r("a=%zu b=%zu", strxfrm(NULL, "hello", 0),
		    strxfrm(NULL, "", 0));
		return;
	case 2: {
		char d[2] = { 'Q', 'Q' };

		r("a=%zu ", strxfrm(d, "hello", sizeof d));
		r("b=%zu", strxfrm(d, "hi", sizeof d));
		return;
	}
	case 3: {
		char x[32], y[32];

		r("kx=%zu ky=%zu x=[%s] y=[%s] ", strxfrm(x, "abc", sizeof x),
		    strxfrm(y, "abd", sizeof y), esc(x), esc(y));
		r("cmp=%d coll=%d",
		    strcmp(x, y) < 0 ? -1 : strcmp(x, y) > 0 ? 1 : 0,
		    strcoll("abc", "abd") < 0 ? -1 : 1);
		return;
	}
	case 4: {
		static const wchar_t w[] = { L'A', 0x01, 0, 0x0301, 0x4E00,
			0x1F600, (wchar_t)-1 };
		int k;

		for (k = 0; k < 7; k++)
			r("%d:%d ", (int)w[k], wcwidth(w[k]));
		return;
	}
	case 5:
		r("a=%d b=%d c=%d d=%d e=%d", wcswidth(L"abc", 3),
		    wcswidth(L"a\u4E00b", 3), wcswidth(L"a\x01b", 3),
		    wcswidth(L"", 0), wcswidth(L"ab", 5));
		return;
	case 6: {
		locale_t loc = newlocale(LC_ALL_MASK, "C", NULL);
		char x[16];
		int c;

		r("loc=%d ", loc != NULL);
		if (!loc)
			return;
		c = strcoll_l("a", "B", loc);
		r("coll=%d ", c < 0 ? -1 : c > 0 ? 1 : 0);
		r("xf=%zu [%s]", strxfrm_l(x, "abc", sizeof x, loc), esc(x));
		freelocale(loc);
		return;
	}
	}
}

/* ---------------- rand1 ---------------- */

static void
x318_rand1(int i)
{
	int k;

	switch (i) {
	case 0:
		srandom(1234);
		for (k = 0; k < 5; k++)
			r("%ld ", (long)random());
		return;
	case 1:
		srandom(1);
		for (k = 0; k < 10; k++)
			r("%ld ", (long)random() % 100);
		return;
	case 2:
		srandom(0);
		for (k = 0; k < 3; k++)
			r("%ld ", (long)random());
		return;
	case 3: {
		static char state[64];

		r("init=%d ", initstate(42, state, sizeof state) != NULL);
		for (k = 0; k < 3; k++)
			r("%ld ", (long)random());
		return;
	}
	case 4: {
		int ok = 1, one = 1;

		for (k = 0; k < 16; k++)
			if (arc4random_uniform(10) >= 10)
				ok = 0;
		one = arc4random_uniform(1) == 0;
		r("ok=%d one=%d", ok, one);
		return;
	}
	case 5: {
		unsigned char b[16];
		int nz = 0;

		memset(b, 0, sizeof b);
		arc4random_buf(b, sizeof b);
		for (k = 0; k < 16; k++)
			nz |= b[k];
		r("len=%zu nonzero=%d", sizeof b, nz != 0);
		return;
	}
	case 6:
		srand(5);
		for (k = 0; k < 5; k++)
			r("%d ", rand());
		return;
	}
}

/* ---------------- div1 ---------------- */

static void
x318_div1(int i)
{
	switch (i) {
	case 0: {
		static const int v[][2] = { { 7, 3 }, { -7, 3 }, { 7, -3 },
			{ -7, -3 } };
		int k;

		for (k = 0; k < 4; k++) {
			div_t d = div(v[k][0], v[k][1]);

			r("%d,%d:%d,%d ", v[k][0], v[k][1], d.quot, d.rem);
		}
		r("sz=%zu", sizeof(div_t));
		return;
	}
	case 1: {
		div_t d = div(INT_MIN, 2);

		r("a %d,%d ", d.quot, d.rem);
		d = div(INT_MIN, -2);
		r("b %d,%d ", d.quot, d.rem);
		d = div(INT_MAX, -1);
		r("c %d,%d", d.quot, d.rem);
		return;
	}
	case 2: {
		ldiv_t d = ldiv(LONG_MIN, 2);

		r("a %ld,%ld ", (long)d.quot, (long)d.rem);
		d = ldiv(100, 7);
		r("b %ld,%ld", (long)d.quot, (long)d.rem);
		return;
	}
	case 3: {
		lldiv_t d = lldiv(LLONG_MIN, 3);

		r("a %lld,%lld ", d.quot, d.rem);
		d = lldiv(-100, 7);
		r("b %lld,%lld", d.quot, d.rem);
		return;
	}
	case 4: {
		imaxdiv_t d = imaxdiv(INTMAX_MIN, 2);

		r("a %jd,%jd ", d.quot, d.rem);
		d = imaxdiv(123456789012345, 1000);
		r("b %jd,%jd", d.quot, d.rem);
		return;
	}
	case 5: {
		static const long v[][2] = { { 9, 4 }, { -9, 4 }, { 9, -4 },
			{ -9, -4 }, { 0, 5 }, { 1, 1 } };
		int k, ok = 1;

		for (k = 0; k < 6; k++) {
			ldiv_t d = ldiv(v[k][0], v[k][1]);

			if (d.quot * v[k][1] + d.rem != v[k][0])
				ok = 0;
		}
		r("ok=%d n=%d", ok, k);
		return;
	}
	case 6: {
		static const long v[][2] = { { -7, 3 }, { 7, -3 }, { -7, -3 },
			{ 7, 3 } };
		int k;

		for (k = 0; k < 4; k++) {
			ldiv_t d = ldiv(v[k][0], v[k][1]);

			r("%ld,%ld:%ld,%ld ", v[k][0], v[k][1],
			    (long)d.quot, (long)d.rem);
		}
		return;
	}
	}
}

/* ---------------- qsort2 ---------------- */

struct x318_key {
	int k1;
	int k2;
};

struct x318_qctx {
	int mul;
	int which;
	int calls;
};

static int
x318_qcmp_r(void *ctx, const void *a, const void *b)
{
	const int x = *(const int *)a, y = *(const int *)b;
	struct x318_qctx *c = ctx;

	c->calls++;
	return (x < y ? -1 : x > y ? 1 : 0) * c->mul;
}

static int
x318_qcmp_key(void *ctx, const void *a, const void *b)
{
	const struct x318_key *p = a, *q = b;
	struct x318_qctx *c = ctx;
	int x = c->which == 1 ? p->k1 : p->k2;
	int y = c->which == 1 ? q->k1 : q->k2;

	return x < y ? -1 : x > y ? 1 : 0;
}

static int
x318_qcmp_nocase(void *ctx, const void *a, const void *b)
{
	(void)ctx;
	return strcasecmp(*(const char *const *)a, *(const char *const *)b);
}

static int
x318_qcmp_tab(void *ctx, const void *a, const void *b)
{
	const int *tab = ctx;
	int x = tab[*(const int *)a], y = tab[*(const int *)b];

	return x < y ? -1 : x > y ? 1 : 0;
}

static void
x318_qsort2(int i)
{
	struct x318_qctx c;

	switch (i) {
	case 0: {
		int a[] = { 3, 1, 2 };

		c.mul = -1; c.which = 0; c.calls = 0;
		qsort_r(a, 3, sizeof a[0], &c, x318_qcmp_r);
		r("[%d,%d,%d]", a[0], a[1], a[2]);
		return;
	}
	case 1: {
		struct x318_key a[] = { { 3, 30 }, { 1, 10 }, { 2, 20 } };

		c.mul = 1; c.which = 2; c.calls = 0;
		qsort_r(a, 3, sizeof a[0], &c, x318_qcmp_key);
		r("[%d,%d,%d]", a[0].k2, a[1].k2, a[2].k2);
		return;
	}
	case 2: {
		int a[] = { 9, 8 };

		c.mul = 1; c.which = 0; c.calls = 0;
		qsort_r(a, 0, sizeof a[0], &c, x318_qcmp_r);
		r("a calls=%d ", c.calls);
		qsort_r(a, 1, sizeof a[0], &c, x318_qcmp_r);
		r("b calls=%d a=[%d,%d]", c.calls, a[0], a[1]);
		return;
	}
	case 3: {
		const char *a[] = { "b", "A", "c", "D" };

		qsort_r(a, 4, sizeof a[0], NULL, x318_qcmp_nocase);
		r("[%s,%s,%s,%s]", a[0], a[1], a[2], a[3]);
		return;
	}
	case 4: {
		int a[1000], b[1000];
		unsigned s = 1;
		int k, eq = 1;
		long long sum = 0;

		for (k = 0; k < 1000; k++) {
			s = s * 1103515245u + 12345u;
			a[k] = (int)(s >> 16);
			b[k] = a[k];
		}
		c.mul = 1; c.which = 0; c.calls = 0;
		qsort(a, 1000, sizeof a[0], x318_cmp_int);
		qsort_r(b, 1000, sizeof b[0], &c, x318_qcmp_r);
		for (k = 0; k < 1000; k++) {
			if (a[k] != b[k])
				eq = 0;
			sum += a[k];
		}
		r("eq=%d sum=%lld calls>0=%d", eq, sum, c.calls > 0);
		return;
	}
	case 5: {
		int a[] = { 5, 5, 5 };
		int k, all = 1;

		c.mul = 1; c.which = 0; c.calls = 0;
		qsort_r(a, 3, sizeof a[0], &c, x318_qcmp_r);
		for (k = 0; k < 3; k++)
			if (a[k] != 5)
				all = 0;
		r("all=%d n=%d", all, 3);
		return;
	}
	case 6: {
		int idx[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
		int tab[8] = { 40, 10, 70, 20, 60, 30, 80, 50 };
		int k;

		qsort_r(idx, 8, sizeof idx[0], tab, x318_qcmp_tab);
		for (k = 0; k < 8; k++)
			r("%d ", idx[k]);
		return;
	}
	}
}

/* ---------------- atexit1 ---------------- */

static void
x318_wr(const char *s)
{
	(void)!write(1, s, strlen(s));
}

static void
x318_ex_digit(void)
{
	x318_wr("1");
}

static void
x318_ex_digit2(void)
{
	x318_wr("2");
}

static void
x318_ex_digit3(void)
{
	x318_wr("3");
}

static void
x318_ex_a(void)
{
	x318_wr("a");
}

static void
x318_ex_b(void)
{
	x318_wr("b");
}

static void
x318_ex_c(void)
{
	x318_wr("c");
}

static void
x318_oe(int status, void *arg)
{
	char st[4];

	snprintf(st, sizeof st, "%d", status);
	x318_wr((const char *)arg);
	x318_wr(st);
}

static void
x318_ex_count(void)
{
	char st[4];
	static int n;

	snprintf(st, sizeof st, "%d", n++);
	x318_wr("z");
	x318_wr(st);
}

static void
x318_atexit1(int i)
{
	switch (i) {
	case 0:
		atexit(x318_ex_digit);
		atexit(x318_ex_digit2);
		atexit(x318_ex_digit3);
		exit(0);
	case 1: {
		void *sym = dlsym(RTLD_DEFAULT, "on_exit");

		r("sym=%d ", sym != NULL);
		if (sym) {
			int (*oe)(void (*)(int, void *), void *) =
			    (int (*)(void (*)(int, void *), void *))sym;

			oe(x318_oe, "a");
			oe(x318_oe, "b");
			exit(3);
		}
		return;
	}
	case 2:
		atexit(x318_ex_a);
		atexit(x318_ex_b);
		atexit(x318_ex_c);
		exit(0);
	case 3:
		atexit(x318_ex_a);
		x318_wr("before");
		_exit(0);
	case 4:
		atexit(x318_ex_a);
		exit(7);
	case 5:
		atexit(x318_ex_digit);
		atexit(x318_ex_digit2);
		atexit(x318_ex_digit3);
		atexit(x318_ex_a);
		atexit(x318_ex_b);
		atexit(x318_ex_c);
		atexit(x318_ex_digit);
		atexit(x318_ex_digit2);
		exit(0);
	case 6:
		atexit(x318_ex_count);
		atexit(x318_ex_count);
		atexit(x318_ex_count);
		exit(0);
	}
}

/* ---------------- tmpnam2 ---------------- */

static void
x318_tmpnam2(int i)
{
	switch (i) {
	case 0: {
		char *p, *q;

		if (!mkcase())
			return;
		p = tempnam(c183_cwd, "pre");
		r("a p=%d prefix=%d exists=%d ", p != NULL,
		    p && strncmp(p, c183_cwd, strlen(c183_cwd)) == 0,
		    p && access(p, F_OK) == 0);
		if (p) {
			FILE *f = fopen(p, "w");

			if (f)
				fclose(f);
		}
		q = tempnam(c183_cwd, "pre");
		r("b diff=%d", p && q && strcmp(p, q) != 0);
		free(p);
		free(q);
		return;
	}
	case 1: {
		char dir[PATH_MAX];
		char *p;

		if (!mkcase())
			return;
		snprintf(dir, sizeof dir, "%s/", c183_cwd);
		p = tempnam(dir, "abcdefgh");
		r("a p=%d prefix=%d dslash=%d ", p != NULL,
		    p && strncmp(p, c183_cwd, strlen(c183_cwd)) == 0,
		    p && strstr(p, "//") != NULL);
		free(p);
		return;
	}
	case 2: {
		char t[] = "dXXXXXX";
		char t0[] = "dXXXXXX";
		char *p;
		struct stat sb;

		if (!mkcase())
			return;
		p = mkdtemp(t);
		r("p=%d exists=%d isdir=%d mode=%o changed=%d", p == t,
		    stat(t, &sb) == 0, S_ISDIR(sb.st_mode),
		    (unsigned)(sb.st_mode & 0777), strcmp(t, t0) != 0);
		return;
	}
	case 3: {
		char a[] = "abc";
		char b[] = "abXXXXX";
		char *p;

		if (!mkcase())
			return;
		errno = 0;
		p = mkdtemp(a);
		r("a p=%d err=%d ", p == NULL, errno);
		errno = 0;
		p = mkdtemp(b);
		r("b p=%d err=%d", p == NULL, errno);
		return;
	}
	case 4: {
		char t1[] = "aXXXXXX";
		char t2[] = "bXXXXXX";
		char o1[] = "aXXXXXX";
		char o2[] = "bXXXXXX";
		char *p, *q;

		if (!mkcase())
			return;
		p = mkdtemp(t1);
		q = mkdtemp(t2);
		r("a p=%d q=%d diff=%d ", p != NULL, q != NULL,
		    p && q && strcmp(p, q) != 0);
		r("b c1=%d c2=%d", strcmp(t1, o1) != 0, strcmp(t2, o2) != 0);
		return;
	}
	case 5: {
		char *v[5];
		int k, j, distinct = 0;

		if (!mkcase())
			return;
		for (k = 0; k < 5; k++)
			v[k] = tempnam(c183_cwd, "u");
		for (k = 0; k < 5; k++) {
			int dup = 0;

			for (j = 0; j < k; j++)
				if (v[j] && v[k] && strcmp(v[j], v[k]) == 0)
					dup = 1;
			if (!dup)
				distinct++;
		}
		r("distinct=%d all=%d", distinct,
		    v[0] && v[1] && v[2] && v[3] && v[4]);
		for (k = 0; k < 5; k++)
			free(v[k]);
		return;
	}
	case 6: {
		char t[] = "eXXXXXX";
		char t2[] = "eXXXXXX.suf";
		char *p, *q;
		int fd, e1, e2;

		if (!mkcase())
			return;
		p = mkdtemp(t);
		fd = open("f", O_CREAT | O_WRONLY, 0644);
		close(fd);
		errno = 0;
		e1 = rmdir(t);
		e2 = errno;
		r("a p=%d rm=%d err=%d ", p != NULL, e1, e2);
		unlink("f");
		rmdir(t);
		errno = 0;
		q = mkdtemp(t2);
		r("b q=%d err=%d", q == NULL, errno);
		return;
	}
	}
}

/* ---------------- strerror2 ---------------- */

static void
x318_strerror2(int i)
{
	char buf[256];
	int rc;

	switch (i) {
	case 0:
		memset(buf, 0, sizeof buf);
		rc = strerror_r(EPERM, buf, sizeof buf);
		r("rc=%d [%s]", rc, buf);
		return;
	case 1:
		memset(buf, 0, sizeof buf);
		rc = strerror_r(12345, buf, sizeof buf);
		r("rc=%d [%s]", rc, buf);
		return;
	case 2:
		memset(buf, 'Q', sizeof buf);
		errno = 0;
		rc = strerror_r(ENOENT, buf, 1);
		r("a rc=%d err=%d nul=%d ", rc, errno, buf[0] == 0);
		memset(buf, 'Q', sizeof buf);
		errno = 0;
		rc = strerror_r(ENOENT, buf, 4);
		r("b rc=%d err=%d nul=%d", rc, errno, buf[3] == 0);
		return;
	case 3:
		memset(buf, 'Q', sizeof buf);
		errno = 0;
		rc = strerror_r(ENOENT, buf, 0);
		r("rc=%d err=%d first=%c", rc, errno, buf[0]);
		return;
	case 4: {
		const char *e = strerror(ENOENT);

		memset(buf, 0, sizeof buf);
		rc = strerror_r(ENOENT, buf, sizeof buf);
		r("rc=%d same=%d [%s]", rc, e && strcmp(e, buf) == 0, buf);
		return;
	}
	case 5: {
		int k;

		for (k = 1; k <= 12; k++) {
			memset(buf, 0, sizeof buf);
			rc = strerror_r(k, buf, sizeof buf);
			r("%d/%d:[%s] ", k, rc, buf);
		}
		return;
	}
	case 6:
		memset(buf, 0, sizeof buf);
		rc = strerror_r(-5, buf, sizeof buf);
		r("a rc=%d [%s] ", rc, buf);
		memset(buf, 0, sizeof buf);
		rc = strerror_r(0, buf, sizeof buf);
		r("b rc=%d [%s]", rc, buf);
		return;
	}
}

/* ---------------- stdiofd2 ---------------- */

static void
x318_stdiofd2(int i)
{
	char path[64];
	FILE *f;
	int fd;

	if (!mkcase())
		return;
	switch (i) {
	case 0:
		fd = open("f0", O_RDWR | O_CREAT, 0644);
		f = fdopen(fd, "r+");
		r("a f=%d ", f != NULL);
		fclose(f);
		errno = 0;
		r("b closed=%d err=%d", fcntl(fd, F_GETFL) < 0, errno);
		return;
	case 1:
		snprintf(path, sizeof path, "f1");
		fd = open(path, O_RDWR | O_CREAT, 0644);
		errno = 0;
		f = fdopen(fd, "z");
		r("a f=%d err=%d ", f == NULL, errno);
		errno = 0;
		f = fdopen(fd, "");
		r("b f=%d err=%d", f == NULL, errno);
		close(fd);
		return;
	case 2:
		x318_mkfile("f2", "abc");
		fd = open("f2", O_WRONLY);
		f = fdopen(fd, "a");
		r("a f=%d pos=%ld ", f != NULL, f ? ftell(f) : -1);
		fputs("de", f);
		fflush(f);
		r("b pos=%ld ", ftell(f));
		fclose(f);
		f = fopen("f2", "r");
		{
			char b[16] = "";

			fgets(b, sizeof b, f);
			r("c [%s]", b);
		}
		fclose(f);
		return;
	case 3: {
		int fd1, fd2;

		x318_mkfile("a3", "");
		f = fopen("a3", "w");
		fd1 = fileno(f);
		f = freopen("b3", "w", f);
		fd2 = f ? fileno(f) : -1;
		r("a f=%d same=%d ", f != NULL, fd1 == fd2);
		if (f) {
			fputs("x", f);
			fclose(f);
		}
		f = fopen("b3", "r");
		{
			char b[8] = "";

			fgets(b, sizeof b, f);
			r("b [%s]", b);
		}
		fclose(f);
		return;
	}
	case 4:
		x318_mkfile("a4", "orig");
		f = fopen("a4", "r");
		f = freopen(NULL, "w", f);
		r("a f=%d ", f != NULL);
		if (f) {
			errno = 0;
			r("b put=%d err=%d ferr=%d ", fputs("zz", f), errno,
			    ferror(f) != 0);
			fclose(f);
		}
		f = fopen("a4", "r");
		{
			char b[8] = "";

			fgets(b, sizeof b, f);
			r("c [%s]", b);
		}
		fclose(f);
		return;
	case 5:
		x318_mkfile("f5", "abc");
		fd = open("f5", O_RDONLY);
		f = fdopen(fd, "w");
		r("a f=%d ", f != NULL);
		if (!f) {
			close(fd);
			return;
		}
		errno = 0;
		r("b put=%d err=%d ferr=%d", fputc('x', f), errno,
		    ferror(f) != 0);
		fclose(f);
		return;
	case 6:
		fd = open("f6", O_RDWR | O_CREAT | O_TRUNC, 0644);
		f = fdopen(fd, "r+");
		fputs("hello", f);
		r("a pos=%ld ", ftell(f));
		fseek(f, 0, SEEK_SET);
		{
			char b[16] = "";

			fgets(b, sizeof b, f);
			r("b [%s] pos=%ld", b, ftell(f));
		}
		fclose(f);
		return;
	}
}

/* ---------------- registration ---------------- */

static void
c318_register(void)
{
	int i, before;

	c313_register();
	before = c183_ncases;
	for (i = 0; i < 7; i++)
		addf("re318", i, x318_regex2);
	for (i = 0; i < 7; i++)
		addf("glob318", i, x318_glob2);
	for (i = 0; i < 7; i++)
		addf("iconv318", i, x318_iconv2);
	for (i = 0; i < 7; i++)
		addf("scanf318", i, x318_scanf2);
	for (i = 0; i < 7; i++)
		addf("memstr318", i, x318_memstream2);
	for (i = 0; i < 7; i++)
		addf("getline318", i, x318_getline2);
	for (i = 0; i < 7; i++)
		addf("jmp318", i, x318_jmp1);
	for (i = 0; i < 7; i++)
		addf("coll318", i, x318_coll2);
	for (i = 0; i < 7; i++)
		addf("rand318", i, x318_rand1);
	for (i = 0; i < 7; i++)
		addf("div318", i, x318_div1);
	for (i = 0; i < 7; i++)
		addf("qsort318", i, x318_qsort2);
	for (i = 0; i < 7; i++)
		addf("atexit318", i, x318_atexit1);
	for (i = 0; i < 7; i++)
		addf("tmpnam318", i, x318_tmpnam2);
	for (i = 0; i < 7; i++)
		addf("strerror318", i, x318_strerror2);
	for (i = 0; i < 7; i++)
		addf("fdopen318", i, x318_stdiofd2);
	if (c183_ncases != before + 105) {
		fprintf(stderr, "C318: case table overflow (%d + 105 != %d)\n",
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

	if (argc >= 2 && argv[1][0] == '-' && argv[1][1] == '-' && !check)
		return c313_unused_main(argc, argv);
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
	snprintf(c183_wd, sizeof(c183_wd), "/tmp/c318.XXXXXX");
	if (!mkdtemp(c183_wd)) {
		fprintf(stderr, "C318: cannot create work dir\n");
		return 2;
	}
	c318_register();

	if (!check) {
		const char *only = getenv("C318_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c318.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C318: cannot open golden %s\n",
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

				snprintf(key, sizeof key, "c318.%s",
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
					printf("C318-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C318-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C318-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C318-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
