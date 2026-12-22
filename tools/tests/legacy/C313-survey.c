/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C313: libsystem_c breadth 28.  Extends C307 with fresh corners in the
 * remaining libsystem_c families.  The C307 corpus is included unchanged
 * (C313-build.sh generates a copy with its main renamed) and its families
 * are registered first.  Usage as C230: no args prints c313.<case>=<value>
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
#include "C307-survey-inc.c"

/* ---------------- qsort1 ---------------- */

static int
x313_cmp_int(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return x < y ? -1 : x > y ? 1 : 0;
}

struct x313_ctx {
	int mul;
};

static int
x313_cmp_r(void *ctx, const void *a, const void *b)
{
	const int x = *(const int *)a, y = *(const int *)b;
	struct x313_ctx *c = ctx;

	return (x < y ? -1 : x > y ? 1 : 0) * c->mul;
}

struct x313_pair {
	int k;
	int seq;
};

static int
x313_cmp_pair(const void *a, const void *b)
{
	const struct x313_pair *p = a, *q = b;

	return p->k < q->k ? -1 : p->k > q->k ? 1 : 0;
}

static void
x313_print_ints(const int *a, int n)
{
	int i;

	r("n=%d [", n);
	for (i = 0; i < n; i++)
		r("%s%d", i ? "," : "", a[i]);
	r("] ");
}

static void
x313_qsort1(int i)
{
	switch (i) {
	case 0: {
		int a[] = {42, -7, 13, 0, 99, -100, 5, 77};

		qsort(a, 8, sizeof a[0], x313_cmp_int);
		x313_print_ints(a, 8);
		return;
	}
	case 1: {
		int a[] = {7, 3};

		qsort(a, 0, sizeof a[0], x313_cmp_int);
		r("a %d %d ", a[0], a[1]);
		qsort(a, 1, sizeof a[0], x313_cmp_int);
		r("b %d %d ", a[0], a[1]);
		qsort(a, 2, sizeof a[0], x313_cmp_int);
		x313_print_ints(a, 2);
		return;
	}
	case 2: {
		int a[] = {3, 1, 4, 1, 5, 9, 2, 6};
		struct x313_ctx c;

		c.mul = -1;
		qsort_r(a, 8, sizeof a[0], &c, x313_cmp_r);
		x313_print_ints(a, 8);
		c.mul = 1;
		qsort_r(a, 8, sizeof a[0], &c, x313_cmp_r);
		x313_print_ints(a, 8);
		return;
	}
	case 3: {
		int a[] = {10, 20, 30, 40, 50};
		int *p;

		p = bsearch(&a[0], a, 5, sizeof a[0], x313_cmp_int);
		r("a %d ", p ? *p : -1);
		p = bsearch(&a[2], a, 5, sizeof a[0], x313_cmp_int);
		r("b %d ", p ? *p : -1);
		p = bsearch(&a[4], a, 5, sizeof a[0], x313_cmp_int);
		r("c %d ", p ? *p : -1);
		{
			int k = 25;

			p = bsearch(&k, a, 5, sizeof a[0], x313_cmp_int);
			r("d %d ", p != NULL);
			k = 5;
			p = bsearch(&k, a, 5, sizeof a[0], x313_cmp_int);
			r("e %d ", p != NULL);
			k = 55;
			p = bsearch(&k, a, 5, sizeof a[0], x313_cmp_int);
			r("f %d ", p != NULL);
		}
		p = bsearch(&a[0], a, 0, sizeof a[0], x313_cmp_int);
		r("g %d", p != NULL);
		return;
	}
	case 4: {
		struct x313_pair p[] = {{1, 0}, {0, 1}, {1, 2}, {0, 3},
		    {2, 4}, {1, 5}};
		int j;

		mergesort(p, 6, sizeof p[0], x313_cmp_pair);
		for (j = 0; j < 6; j++)
			r("%d:%d ", p[j].k, p[j].seq);
		return;
	}
	case 5: {
		int m[20], h[20], j;

		for (j = 0; j < 20; j++) {
			m[j] = 20 - j;
			h[j] = 20 - j;
		}
		mergesort(m, 20, sizeof m[0], x313_cmp_int);
		x313_print_ints(m, 20);
		heapsort(h, 20, sizeof h[0], x313_cmp_int);
		x313_print_ints(h, 20);
		return;
	}
	default: {
		int a[] = {5, -3, 9, 0, 8, -2, 7, 1};
		int s[] = {1, 2, 3, 4, 5};
		int v[] = {5, 4, 3, 2, 1};
		int j;

		for (j = 0; j < 8; j++)
			a[j] = a[j] * 1000;
		qsort(a, 8, sizeof a[0], x313_cmp_int);
		x313_print_ints(a, 8);
		qsort(s, 5, sizeof s[0], x313_cmp_int);
		x313_print_ints(s, 5);
		qsort(v, 5, sizeof v[0], x313_cmp_int);
		x313_print_ints(v, 5);
		return;
	}
	}
}

/* ---------------- strtol1 ---------------- */

static void
x313_long(const char *s, int base)
{
	char *e = NULL;
	long v;
	int err;

	errno = 0;
	v = strtol(s, &e, base);
	err = errno;
	r("v=%ld e=%d err=%d ", v, e ? (int)(e - s) : -1, err);
}

static void
x313_ulong(const char *s, int base)
{
	char *e = NULL;
	unsigned long v;
	int err;

	errno = 0;
	v = strtoul(s, &e, base);
	err = errno;
	r("v=%lu e=%d err=%d ", v, e ? (int)(e - s) : -1, err);
}

static void
x313_llong(const char *s, int base)
{
	char *e = NULL;
	long long v;
	int err;

	errno = 0;
	v = strtoll(s, &e, base);
	err = errno;
	r("v=%lld e=%d err=%d ", v, e ? (int)(e - s) : -1, err);
}

static void
x313_ullong(const char *s, int base)
{
	char *e = NULL;
	unsigned long long v;
	int err;

	errno = 0;
	v = strtoull(s, &e, base);
	err = errno;
	r("v=%llu e=%d err=%d ", v, e ? (int)(e - s) : -1, err);
}

static void
x313_strtol1(int i)
{
	switch (i) {
	case 0:
		x313_long("0x1f", 0);
		x313_long("077", 0);
		x313_long("0b11", 0);
		x313_long("  +42xyz", 0);
		return;
	case 1:
		x313_long("9223372036854775808", 10);
		x313_long("-9223372036854775809", 10);
		x313_ulong("18446744073709551616", 10);
		x313_ulong("-1", 10);
		return;
	case 2:
		x313_long("", 10);
		x313_long("   ", 10);
		x313_long("+", 10);
		x313_long("-", 10);
		x313_long("0x", 16);
		x313_long("z", 36);
		return;
	case 3:
		x313_long(" \t\n\v\f\r42", 10);
		x313_long("-0x10", 0);
		x313_long("+-1", 10);
		x313_long("  -  1", 10);
		return;
	case 4:
		x313_llong("9223372036854775807", 10);
		x313_llong("-9223372036854775808", 10);
		x313_ullong("18446744073709551615", 10);
		x313_ullong("18446744073709551616", 10);
		return;
	case 5:
		x313_long("1012", 2);
		x313_long("129", 8);
		x313_long("0x1g", 16);
		x313_long("0XfFz", 16);
		x313_long("Zz", 36);
		x313_long("1_000", 0);
		return;
	default:
		x313_long("  0", 10);
		x313_long("-000012", 8);
		x313_long("+0x7f", 16);
		x313_long("7fffffff", 16);
		x313_long("-2147483648", 10);
		x313_long("2147483648", 10);
		return;
	}
}

/* ---------------- strtod1 ---------------- */

static void
x313_double(const char *s)
{
	char *e = NULL;
	double v;
	int err;

	errno = 0;
	v = strtod(s, &e);
	err = errno;
	r("v=%a e=%d err=%d ", v, e ? (int)(e - s) : -1, err);
}

static void
x313_float(const char *s)
{
	char *e = NULL;
	float v;
	int err;

	errno = 0;
	v = strtof(s, &e);
	err = errno;
	r("v=%a e=%d err=%d ", (double)v, e ? (int)(e - s) : -1, err);
}

static void
x313_ldouble(const char *s)
{
	char *e = NULL;
	long double v;
	int err;

	errno = 0;
	v = strtold(s, &e);
	err = errno;
	r("v=%La e=%d err=%d ", v, e ? (int)(e - s) : -1, err);
}

static void
x313_strtod1(int i)
{
	switch (i) {
	case 0:
		x313_double("1.5e3");
		x313_double("  -0.25");
		x313_double(".5");
		x313_double("5.");
		return;
	case 1:
		x313_double("0x1p4");
		x313_double("0x1.8p1");
		x313_double("0X.8p-2");
		x313_double("0x1p");
		return;
	case 2:
		x313_double("inf");
		x313_double("INFINITY");
		x313_double("-infinity");
		x313_double("nan");
		x313_double("nan(123)");
		return;
	case 3:
		x313_double("1e400");
		x313_double("-1e400");
		x313_double("1e-400");
		x313_double("1e-320");
		return;
	case 4:
		x313_float("0.1");
		x313_float("1e-50");
		x313_float("3.4028235e38");
		x313_ldouble("0.1");
		x313_ldouble("1e4000");
		return;
	case 5:
		x313_double("");
		x313_double("  ");
		x313_double("+");
		x313_double("-");
		x313_double("  .");
		return;
	default:
		x313_double("1.5abc");
		x313_double("0x1.8p2zz");
		x313_double("1,5");
		x313_double("1e");
		return;
	}
}

/* ---------------- mbwc1 ---------------- */

static void
x313_mbwc1(int i)
{
	switch (i) {
	case 0: {
		mbstate_t st;
		wchar_t wc = 0;
		size_t n;

		memset(&st, 0, sizeof st);
		n = mbrtowc(&wc, "A", 1, &st);
		r("a n=%zu wc=%d st=%d ", n, (int)wc, (int)mbsinit(&st));
		memset(&st, 0, sizeof st);
		n = mbrtowc(&wc, "", 1, &st);
		r("b n=%zu wc=%d ", n, (int)wc);
		memset(&st, 0, sizeof st);
		n = mbrtowc(&wc, "\0", 1, &st);
		r("c n=%zu wc=%d ", n, (int)wc);
		return;
	}
	case 1: {
		mbstate_t st;
		size_t n;

		memset(&st, 0, sizeof st);
		n = mbrtowc(NULL, "AB", 2, &st);
		r("a n=%zu ", n);
		n = mbrlen("A", 1, &st);
		r("b n=%zu ", n);
		memset(&st, 0, sizeof st);
		n = mbrlen("", 1, &st);
		r("c n=%zu ", n);
		r("d mb=%d ", mblen("A", 1));
		r("e mb=%d ", mblen(NULL, 0));
		return;
	}
	case 2: {
		mbstate_t st;
		char b[16] = {0};
		size_t n;

		memset(&st, 0, sizeof st);
		n = wcrtomb(b, L'A', &st);
		r("a n=%zu b=%d ", n, b[0]);
		memset(&st, 0, sizeof st);
		n = wcrtomb(b, L'\0', &st);
		r("b n=%zu b=%d ", n, b[0]);
		memset(&st, 0, sizeof st);
		n = wctomb(b, L'Z');
		r("c n=%zu b=%d ", n, b[0]);
		return;
	}
	case 3: {
		wchar_t w[16];
		char b[32];
		size_t n;

		n = mbstowcs(w, "abc", 16);
		r("a n=%zu w=[%d,%d,%d,%d] ", n, w[0], w[1], w[2], w[3]);
		n = wcstombs(b, L"xyz", sizeof b);
		r("b n=%zu b=[%s] ", n, b);
		n = mbstowcs(NULL, "hello", 0);
		r("c n=%zu ", n);
		n = wcstombs(NULL, L"world", 0);
		r("d n=%zu", n);
		return;
	}
	case 4: {
		mbstate_t st;
		const char *src = "ab";
		const char *orig = src;
		wchar_t w[8];
		char b[8];
		size_t n;

		memset(&st, 0, sizeof st);
		n = mbsrtowcs(w, &src, 8, &st);
		r("a n=%zu src=%d w=%d,%d ", n, src ? (int)(src - orig) : -1, w[0], w[1]);
		{
			const wchar_t *wsrc = L"cd";

			memset(&st, 0, sizeof st);
			n = wcsrtombs(b, &wsrc, sizeof b, &st);
			r("b n=%zu b=[%s] ", n, b);
		}
		return;
	}
	case 5: {
		char b[32];
		size_t n;

		r("a %d ", strcoll("abc", "abd"));
		r("b %d ", strcoll("abd", "abc"));
		r("c %d ", strcoll("abc", "abc"));
		n = strxfrm(b, "abc", sizeof b);
		r("d n=%zu ", n);
		r("e %d ", wcscoll(L"abc", L"abd"));
		n = wcsxfrm((wchar_t *)b, L"abc", 8);
		r("f n=%zu", n);
		return;
	}
	default:
		r("a %d ", wcwidth(L'A'));
		r("b %d ", wcwidth(L'\t'));
		r("c %d ", wcwidth(L'\x01'));
		r("d %d ", wcswidth(L"abc", 3));
		r("e %d ", wcswidth(L"a\tb", 3));
		r("f %d ", iswprint(L'A') != 0);
		r("g %d ", iswalpha(L'1') != 0);
		return;
	}
}

/* ---------------- fnmatch1 ---------------- */

static void
x313_fn(const char *pat, const char *str, int flags)
{
	int rc = fnmatch(pat, str, flags);

	r("[%s|%s|%x]=%d ", pat, str, flags, rc);
}

static void
x313_fnmatch1(int i)
{
	switch (i) {
	case 0:
		x313_fn("*", "abc", 0);
		x313_fn("a*c", "abc", 0);
		x313_fn("a?c", "abc", 0);
		x313_fn("a?c", "ac", 0);
		x313_fn("[a-c]x", "bx", 0);
		x313_fn("[!a-c]x", "bx", 0);
		return;
	case 1:
		x313_fn("*", "a/b", FNM_PATHNAME);
		x313_fn("a/*", "a/b", FNM_PATHNAME);
		x313_fn("a/?", "a/b", FNM_PATHNAME);
		x313_fn("a/?", "a/", FNM_PATHNAME);
		x313_fn("*b", "a/b", FNM_PATHNAME);
		return;
	case 2:
		x313_fn("a\\*b", "a*b", 0);
		x313_fn("a\\*b", "a*b", FNM_NOESCAPE);
		x313_fn("a\\*b", "a\\*b", FNM_NOESCAPE);
		x313_fn("\\", "\\", 0);
		return;
	case 3:
		x313_fn("*", ".abc", FNM_PERIOD);
		x313_fn(".*", ".abc", FNM_PERIOD);
		x313_fn("a/*", "a/.b", FNM_PERIOD | FNM_PATHNAME);
		x313_fn("?abc", ".abc", FNM_PERIOD);
		x313_fn("*", "abc", FNM_PERIOD);
		return;
	case 4:
		x313_fn("ABC", "abc", FNM_CASEFOLD);
		x313_fn("[A-C]x", "bx", FNM_CASEFOLD);
		x313_fn("[[:digit:]]", "7", 0);
		x313_fn("[[:digit:]]", "x", 0);
		x313_fn("[[:alpha:]][[:alnum:]]", "A9", 0);
		return;
	case 5:
		x313_fn("[", "[", 0);
		x313_fn("[]a]", "]", 0);
		x313_fn("[]a]", "a", 0);
		x313_fn("[!]]", "x", 0);
		x313_fn("[a-]", "-", 0);
		x313_fn("[\\]]", "]", 0);
		return;
	default:
		x313_fn("", "", 0);
		x313_fn("", "a", 0);
		x313_fn("**", "a/b", FNM_PATHNAME);
		x313_fn("a/**/b", "a/b", FNM_PATHNAME);
		x313_fn("abc/", "abc", 0);
		return;
	}
}

/* ---------------- wordexp1 ---------------- */

static void
x313_we(const char *s, int flags)
{
	wordexp_t w;
	int rc;
	size_t j;

	memset(&w, 0, sizeof w);
	rc = wordexp(s, &w, flags);
	r("[%s|%x] rc=%d n=%zu", s, flags, rc, rc == 0 ? w.we_wordc : 0);
	if (rc == 0) {
		for (j = 0; j < w.we_wordc; j++)
			r(" w%zu=[%s]", j, w.we_wordv[j]);
		wordfree(&w);
	}
	r(" ");
}

static void
x313_wordexp1(int i)
{
	if (!mkcase())
		return;
	switch (i) {
	case 0:
		x313_we("a b  c", 0);
		x313_we("  lead trail  ", 0);
		return;
	case 1:
		x313_we("'a b' \"c d\"", 0);
		x313_we("a\\ b", 0);
		return;
	case 2:
		setenv("C313V", "xyz", 1);
		x313_we("$C313V", 0);
		x313_we("${C313V}tail", 0);
		x313_we("$C313_UNSET_Z", 0);
		return;
	case 3:
		x313_we("`echo hi`", WRDE_NOCMD);
		x313_we("$(echo hi)", WRDE_NOCMD);
		x313_we("a|b", 0);
		return;
	case 4:
		x313_we("", 0);
		x313_we("   ", 0);
		return;
	case 5:
		x307_mkfile("w1.txt");
		x307_mkfile("w2.txt");
		x313_we("w*.txt", 0);
		x313_we("w*.txt", WRDE_NOCMD);
		return;
	default:
		x313_we("a'b", 0);
		x313_we("\"a", 0);
		x313_we("${", 0);
		return;
	}
}

/* ---------------- getopt1 ---------------- */

static void
x313_go(int ac, char *const av[], const char *optstr)
{
	char got[256] = "";
	int k, n = 0;

	optind = 1;
	optreset = 1;
	opterr = 0;
	optopt = 0;
	while ((k = getopt(ac, av, optstr)) != -1)
		n += snprintf(got + n, sizeof got - (size_t)n, "%c,%d:%s;", k,
		    optind, optarg ? optarg : "-");
	r("rc=[%s] ind=%d optopt=%d argv=[", got, optind, optopt);
	for (k = 0; k < ac; k++)
		r("%s%s", k ? "," : "", av[k] ? av[k] : "(null)");
	r("] ");
}

static void
x313_gl(int ac, char *const av[], const char *optstr,
    const struct option *lo)
{
	char got[256] = "";
	int k, n = 0;

	optind = 1;
	optreset = 1;
	opterr = 0;
	optopt = 0;
	while ((k = getopt_long(ac, av, optstr, lo, NULL)) != -1)
		n += snprintf(got + n, sizeof got - (size_t)n, "%c,%d:%s;", k,
		    optind, optarg ? optarg : "-");
	r("rc=[%s] ind=%d optopt=%d ", got, optind, optopt);
	while (optind < ac)
		r("rest=[%s] ", av[optind++]);
}

static void
x313_getopt1(int i)
{
	switch (i) {
	case 0: {
		char *av[] = {"p", "-a", "-b", "val", "-cfoo", "-c", "bar",
		    NULL};

		x313_go(7, av, "ab:c::");
		return;
	}
	case 1: {
		char *av[] = {"p", "-z", "-b", NULL};

		x313_go(3, av, "ab:");
		return;
	}
	case 2: {
		char *av[] = {"p", "-z", "-b", NULL};

		x313_go(3, av, ":ab:");
		return;
	}
	case 3: {
		char *av[] = {"p", "-a", "x", "-b", NULL};

		x313_go(4, av, "ab:");
		return;
	}
	case 4: {
		char *av[] = {"p", "--", "-a", NULL};

		x313_go(3, av, "a");
		return;
	}
	case 5: {
		char *av[] = {"p", "--verbose", "--file=x", "--output",
		    "y", NULL};
		struct option lo[] = {
			{"verbose", no_argument, NULL, 'v'},
			{"file", required_argument, NULL, 'f'},
			{"output", optional_argument, NULL, 'o'},
			{NULL, 0, NULL, 0}
		};

		x313_gl(5, av, "vf:o::", lo);
		return;
	}
	default: {
		char *av[] = {"p", "--verb", "--v", "--fi", "x", NULL};
		struct option lo[] = {
			{"verbose", no_argument, NULL, 'v'},
			{"version", no_argument, NULL, 'V'},
			{"file", required_argument, NULL, 'f'},
			{NULL, 0, NULL, 0}
		};

		x313_gl(5, av, "vVf:", lo);
		return;
	}
	}
}

/* ---------------- tsearch1 ---------------- */

static int x313_tseen[16];
static int x313_tnseen;
static int x313_tvals[16];
static void *x313_tnodes[16];
static int x313_tnnodes;

static void
x313_twalk_action(const void *node, VISIT v, int depth)
{
	int j;

	(void)depth;
	if (v != preorder)
		return;
	for (j = 0; j < x313_tnnodes; j++)
		if ((const void *)node == x313_tnodes[j] &&
		    x313_tnseen < 16)
			x313_tseen[x313_tnseen++] = x313_tvals[j];
}

static void
x313_tadd(void **rootp, int *key)
{
	void *node = tsearch(key, rootp, x313_cmp_int);

	if (node && x313_tnnodes < 16) {
		x313_tnodes[x313_tnnodes] = node;
		x313_tvals[x313_tnnodes] = *key;
		x313_tnnodes++;
	}
}

static void
x313_tdump(void)
{
	int j;

	qsort(x313_tseen, (size_t)x313_tnseen, sizeof x313_tseen[0],
	    x313_cmp_int);
	r("seen=[");
	for (j = 0; j < x313_tnseen; j++)
		r("%s%d", j ? "," : "", x313_tseen[j]);
	r("] ");
	x313_tnseen = 0;
}

static void
x313_tsearch1(int i)
{
	void *root = NULL;
	int j;

	switch (i) {
	case 0: {
		int ins[] = {5, 3, 8, 3, 5};
		int found = 0;

		for (j = 0; j < 5; j++)
			if (tsearch(&ins[j], &root, x313_cmp_int) != NULL)
				found++;
		r("a found=%d ", found);
		r("b %d ", tfind(&ins[1], &root, x313_cmp_int) != NULL);
		{
			int k = 99;

			r("c %d", tfind(&k, &root, x313_cmp_int) != NULL);
		}
		return;
	}
	case 1: {
		int ins[] = {4, 2, 6, 1, 3, 5, 7};

		for (j = 0; j < 7; j++)
			x313_tadd(&root, &ins[j]);
		twalk(root, x313_twalk_action);
		x313_tdump();
		return;
	}
	case 2: {
		int ins[] = {4, 2, 6, 1, 3};

		for (j = 0; j < 5; j++)
			x313_tadd(&root, &ins[j]);
		r("a %d ", tdelete(&ins[0], &root, x313_cmp_int) != NULL);
		r("b %d ", tfind(&ins[0], &root, x313_cmp_int) == NULL);
		r("c %d ", tdelete(&ins[1], &root, x313_cmp_int) != NULL);
		{
			int k = 42;

			r("d %d ", tdelete(&k, &root, x313_cmp_int) == NULL);
		}
		for (j = 0; j < 5; j++)
			r("%d ", tfind(&ins[j], &root, x313_cmp_int) != NULL);
		return;
	}
	case 3: {
		int ins[10];

		for (j = 0; j < 10; j++)
			ins[j] = j;
		for (j = 0; j < 10; j++)
			x313_tadd(&root, &ins[j]);
		r("a %d ", tfind(&ins[9], &root, x313_cmp_int) != NULL);
		twalk(root, x313_twalk_action);
		x313_tdump();
		return;
	}
	case 4: {
		ENTRY e, *ep;

		r("a %d ", hcreate(8) != 0);
		e.key = "k1"; e.data = (void *)"v1";
		ep = hsearch(e, ENTER);
		r("b %d ", ep && strcmp(ep->data, "v1") == 0);
		e.key = "k2"; e.data = (void *)"v2";
		ep = hsearch(e, ENTER);
		r("c %d ", ep && strcmp(ep->data, "v2") == 0);
		e.key = "k1"; e.data = NULL;
		ep = hsearch(e, FIND);
		r("d %d ", ep && strcmp(ep->data, "v1") == 0);
		e.key = "nope";
		ep = hsearch(e, FIND);
		r("e %d", ep == NULL);
		return;
	}
	case 5: {
		ENTRY e, *ep;

		r("a %d ", hcreate(1) != 0);
		errno = 0;
		r("b %d e=%d ", hcreate(4) == 0, errno == EINVAL);
		e.key = "a"; e.data = (void *)"1";
		ep = hsearch(e, ENTER);
		r("c %d ", ep != NULL);
		e.key = "b"; e.data = (void *)"2";
		ep = hsearch(e, ENTER);
		r("d %d", ep != NULL);
		return;
	}
	default: {
		ENTRY e, *ep;

		hcreate(4);
		e.key = "dup"; e.data = (void *)"old";
		ep = hsearch(e, ENTER);
		r("a %d ", ep && strcmp(ep->data, "old") == 0);
		e.key = "dup"; e.data = (void *)"new";
		ep = hsearch(e, ENTER);
		r("b %d ", ep && strcmp(ep->data, "old") == 0);
		e.key = "dup"; e.data = NULL;
		ep = hsearch(e, FIND);
		r("c %d", ep && strcmp(ep->data, "old") == 0);
		return;
	}
	}
}

/* ---------------- rand48 ---------------- */

static void
x313_rand48(int i)
{
	switch (i) {
	case 0: {
		double a, b, c;

		srand48(1);
		a = drand48(); b = drand48(); c = drand48();
		r("%a %a %a ", a, b, c);
		return;
	}
	case 1: {
		long a, b, c;

		srand48(0);
		a = lrand48(); b = mrand48(); c = lrand48();
		r("%ld %ld %ld ", a, b, c);
		return;
	}
	case 2: {
		unsigned short s[3] = {1, 2, 3};
		unsigned short *old;
		long v;

		srand48(42);
		old = seed48(s);
		r("old=%u,%u,%u ", old[0], old[1], old[2]);
		v = lrand48();
		r("v=%ld ", v);
		old = seed48(s);
		r("again=%u,%u,%u", old[0], old[1], old[2]);
		return;
	}
	case 3: {
		unsigned short p[7] = {0x1234, 0xabcd, 0x330e, 1, 2, 3, 4};
		long a, b;

		lcong48(p);
		a = lrand48(); b = lrand48();
		r("%ld %ld", a, b);
		return;
	}
	case 4: {
		long a;

		a = lrand48();
		r("a=%ld ", a);
		srand48(0);
		r("b=%ld", lrand48());
		return;
	}
	case 5: {
		unsigned short x1[3] = {0x1234, 0xabcd, 0x330e};
		unsigned short x2[3] = {0x1234, 0xabcd, 0x330e};
		unsigned short x3[3] = {0x1234, 0xabcd, 0x330e};
		long a, b, c;
		double d;

		a = nrand48(x1);
		b = jrand48(x2);
		c = mrand48();
		d = erand48(x3);
		r("c=%ld ", c);
		r("a=%ld x=%u,%u,%u ", a, x1[0], x1[1], x1[2]);
		r("b=%ld x=%u,%u,%u ", b, x2[0], x2[1], x2[2]);
		r("d=%a x=%u,%u,%u", d, x3[0], x3[1], x3[2]);
		return;
	}
	default: {
		unsigned short x[3] = {0, 0, 1};
		double a, b;

		a = erand48(x);
		b = erand48(x);
		r("%a %a x=%u,%u,%u", a, b, x[0], x[1], x[2]);
		return;
	}
	}
}

/* ---------------- crypt1 ---------------- */

static void
x313_cr(const char *pw, const char *salt)
{
	char *c;
	char b[256];

	errno = 0;
	c = crypt(pw, salt);
	if (c)
		snprintf(b, sizeof b, "%s", c);
	else
		snprintf(b, sizeof b, "NULL");
	r("[%s|%s]=[%s] ", pw, salt, b);
}

static void
x313_crypt1(int i)
{
	switch (i) {
	case 0:
		x313_cr("password", "ab");
		x313_cr("password", "xy");
		return;
	case 1:
		x313_cr("", "aa");
		x313_cr("a", "aa");
		x313_cr("abcdefgh", "aa");
		x313_cr("abcdefghi", "aa");
		return;
	case 2:
		x313_cr("secret", "a.");
		x313_cr("secret", ".a");
		x313_cr("secret", "zz");
		return;
	case 3:
		x313_cr("pw", "$1$sal$");
		return;
	case 4:
		x313_cr("pw", "$5$sal$");
		return;
	case 5:
		x313_cr("pw", "$6$sal$");
		return;
	default: {
		char blk[64];
		int j;

		memset(blk, 0, sizeof blk);
		for (j = 0; j < 8; j++)
			blk[j] = (char)(j * 17 + 3);
		errno = 0;
		encrypt(blk, 0);
		r("err=%d ", errno);
		for (j = 0; j < 8; j++)
			r("%02x", (unsigned char)blk[j]);
		return;
	}
	}
}

/* ---------------- path1 ---------------- */

static void
x313_bn(const char *s)
{
	char b[PATH_MAX];
	char *p;

	snprintf(b, sizeof b, "%s", s);
	p = basename(b);
	r("[%s]=[%s] ", s, p ? p : "-");
}

static void
x313_dn(const char *s)
{
	char b[PATH_MAX];
	char *p;

	snprintf(b, sizeof b, "%s", s);
	p = dirname(b);
	r("[%s]=[%s] ", s, p ? p : "-");
}

static void
x313_path1(int i)
{
	switch (i) {
	case 0:
		x313_bn("/usr/lib");
		x313_bn("/usr/");
		x313_bn("usr");
		return;
	case 1:
		x313_bn("//");
		x313_bn("/");
		x313_bn("");
		return;
	case 2:
		x313_bn("a/b//");
		x313_bn("//a//b//");
		x313_bn("foo/.");
		return;
	case 3:
		x313_dn("/usr/lib");
		x313_dn("/usr/");
		x313_dn("usr");
		return;
	case 4:
		x313_dn("//foo");
		x313_dn("//");
		x313_dn("/");
		return;
	case 5:
		x313_dn("a/b/");
		x313_dn("a//b");
		x313_dn("");
		return;
	default:
		x313_bn("/usr/..");
		x313_bn("...");
		x313_dn("/usr/..");
		x313_dn("a");
		return;
	}
}

/* ---------------- fts12 ---------------- */

static void
x313_fttree(void)
{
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
}

static void
x313_fts12(int i)
{
	FTS *ft;
	FTSENT *e;
	struct x307_ftlines fl;
	char *paths[] = {".", NULL};
	char *onep[] = {"sl", NULL};

	if (!mkcase())
		return;
	x313_fttree();
	memset(&fl, 0, sizeof fl);
	switch (i) {
	case 0:
		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR | FTS_NOSTAT,
		    NULL);
		while ((e = fts_read(ft)) != NULL)
			x307_ftadd(&fl, e->fts_level, e->fts_info, e->fts_name);
		fts_close(ft);
		x307_ftprint(&fl);
		return;
	case 1:
		ft = fts_open(onep, FTS_PHYSICAL | FTS_COMFOLLOW, NULL);
		while ((e = fts_read(ft)) != NULL)
			x307_ftadd(&fl, e->fts_level, e->fts_info, e->fts_name);
		fts_close(ft);
		x307_ftprint(&fl);
		return;
	case 2: {
		int s1 = -1, s2 = -1;

		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
		while ((e = fts_read(ft)) != NULL) {
			if (e->fts_level == 1 && e->fts_info == FTS_F &&
			    strcmp(e->fts_name, "a") == 0)
				s1 = fts_set(ft, e, FTS_SKIP);
			if (e->fts_level == 1 && e->fts_info == FTS_SL)
				s2 = fts_set(ft, e, FTS_SKIP);
		}
		fts_close(ft);
		r("a s1=%d s2=%d ", s1, s2);
		return;
	}
	case 3:
		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
		while ((e = fts_read(ft)) != NULL) {
			if (e->fts_level != 1 || e->fts_info != FTS_D ||
			    strcmp(e->fts_name, "d1") != 0)
				continue;
			{
				FTSENT *ch = fts_children(ft, FTS_NAMEONLY);

				for (; ch; ch = ch->fts_link)
					x307_ftadd(&fl, ch->fts_level,
					    ch->fts_info, ch->fts_name);
			}
		}
		fts_close(ft);
		x307_ftprint(&fl);
		return;
	case 4:
		ft = fts_open(paths, FTS_LOGICAL | FTS_NOCHDIR, NULL);
		while ((e = fts_read(ft)) != NULL)
			x307_ftadd(&fl, e->fts_level, e->fts_info, e->fts_name);
		fts_close(ft);
		x307_ftprint(&fl);
		return;
	case 5: {
		char *dangp[] = {"dang", NULL};
		FTS *f2;
		FTSENT *e2;

		symlink("nonexistent_xyz", "dang");
		f2 = fts_open(dangp, FTS_PHYSICAL, NULL);
		while ((e2 = fts_read(f2)) != NULL)
			x307_ftadd(&fl, e2->fts_level, e2->fts_info,
			    e2->fts_name);
		fts_close(f2);
		x307_ftprint(&fl);
		memset(&fl, 0, sizeof fl);
		f2 = fts_open(dangp, FTS_LOGICAL, NULL);
		while ((e2 = fts_read(f2)) != NULL)
			x307_ftadd(&fl, e2->fts_level, e2->fts_info,
			    e2->fts_name);
		fts_close(f2);
		x307_ftprint(&fl);
		return;
	}
	default: {
		int seen = 0;

		if (geteuid() == 0) {
			r("SKIP root");
			return;
		}
		chmod("d", 0);
		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
		while ((e = fts_read(ft)) != NULL) {
			if (e->fts_info == FTS_DNR) {
				seen++;
				r("a level=%d errno=%d ", e->fts_level,
				    e->fts_errno);
			}
		}
		fts_close(ft);
		chmod("d", 0755);
		r("b seen=%d", seen);
		return;
	}
	}
}

/* ---------------- wstdio1 ---------------- */

static void
x313_wout(wchar_t *w, size_t len)
{
	char b[512];
	size_t n;

	n = wcstombs(b, w, sizeof b - 1);
	if (n == (size_t)-1)
		n = 0;
	b[n] = 0;
	r("len=%zu [%s] ", len, b);
}

static void
x313_wstdio1(int i)
{
	wchar_t *wbuf = NULL;
	size_t wlen = 0;
	FILE *f;
	wchar_t wb[64];
	int n;

	switch (i) {
	case 0:
		f = open_wmemstream(&wbuf, &wlen);
		r("a fwide=%d ", fwide(f, 0));
		r("b fwide=%d ", fwide(f, 1));
		r("c fwide=%d ", fwide(f, -1));
		fwprintf(f, L"hi %d", 7);
		fclose(f);
		x313_wout(wbuf, wlen);
		free(wbuf);
		return;
	case 1:
		f = open_wmemstream(&wbuf, &wlen);
		fwprintf(f, L"%d %ls %lc", 42, L"wide", L'Z');
		fclose(f);
		x313_wout(wbuf, wlen);
		free(wbuf);
		return;
	case 2:
		f = open_wmemstream(&wbuf, &wlen);
		fputws(L"putws", f);
		fputws(L"-more", f);
		fclose(f);
		x313_wout(wbuf, wlen);
		free(wbuf);
		return;
	case 3: {
		char in[] = "12 word";
		wchar_t ws[16] = {0};
		int v = -1;

		f = fmemopen(in, sizeof in - 1, "r");
		r("a fwide=%d ", fwide(f, 1));
		n = fwscanf(f, L"%d %ls", &v, ws);
		r("b n=%d v=%d ws=[%ls] ", n, v, ws);
		fclose(f);
		return;
	}
	case 4: {
		wchar_t b[16];

		memset(b, 'Q', sizeof b);
		n = swprintf(b, 16, L"%d-%ls", 5, L"x");
		r("a n=%d [%ls] ", n, b);
		memset(b, 'Q', sizeof b);
		n = swprintf(b, 6, L"%ls", L"abcde");
		r("b n=%d [%ls] ", n, b);
		memset(b, 'Q', sizeof b);
		n = swprintf(b, 5, L"%ls", L"abcde");
		r("c n=%d [%ls] ", n, b);
		n = swprintf(b, 0, L"%d", 1);
		r("d n=%d", n);
		return;
	}
	case 5:
		f = open_wmemstream(&wbuf, &wlen);
		fputws(L"line1\nline2\n", f);
		rewind(f);
		memset(wb, 0, sizeof wb);
		r("a %ls ", fgetws(wb, 64, f) ? wb : L"-");
		memset(wb, 0, sizeof wb);
		r("b %ls ", fgetws(wb, 64, f) ? wb : L"-");
		r("c %d", fgetws(wb, 64, f) == NULL);
		fclose(f);
		free(wbuf);
		return;
	default: {
		char b[16] = {0};

		f = fmemopen(b, sizeof b, "r+");
		r("a %d ", fwide(f, 0));
		r("b %d ", fwide(f, -1));
		r("c %d ", fwide(f, 1));
		fclose(f);
		return;
	}
	}
}

/* ---------------- printf20 ---------------- */

static void
x313_printf20(int i)
{
	char b[512];
	int c;

	switch (i) {
	case 0:
		c = snprintf(b, sizeof b, "%2$f %1$d", 7, 1.25);
		r("a rc=%d [%s] ", c, b);
		c = snprintf(b, sizeof b, "%1$.*2$f", 3.14159, 2);
		r("b rc=%d [%s] ", c, b);
		c = snprintf(b, sizeof b, "%3$s %1$s %2$s", "a", "b", "c");
		r("c rc=%d [%s] ", c, b);
		c = snprintf(b, sizeof b, "%1$c%1$c", 'x');
		r("d rc=%d [%s]", c, b);
		return;
	case 1:
		c = snprintf(b, sizeof b, "%a|%a|%a", (double)DBL_TRUE_MIN,
		    (double)DBL_MAX, 1.5);
		r("a rc=%d [%s] ", c, b);
		c = snprintf(b, sizeof b, "%#.0a|%.2a|%.0a", 1.0, 1.0, 1.5);
		r("b rc=%d [%s]", c, b);
		return;
	case 2:
		c = snprintf(b, sizeof b, "%.0e|%#.0e|%.0g|%#g", 0.0, 0.0,
		    1.0, 100000.0);
		r("a rc=%d [%s] ", c, b);
		c = snprintf(b, sizeof b, "%.0g|%.0g|%g|%g", 100000.0,
		    0.0001, 0.0001, 100000.0);
		r("b rc=%d [%s]", c, b);
		return;
	case 3:
		c = snprintf(b, sizeof b, "%.17g|%.17g|%.17g", 0.1, 1.0 / 3.0,
		    (double)DBL_EPSILON);
		r("a rc=%d [%s]", c, b);
		return;
	case 4:
		c = snprintf(b, sizeof b, "%Lf|%Le|%Lg", 1.5L, 2.5L, 3.5L);
		r("a rc=%d [%s] ", c, b);
		c = snprintf(b, sizeof b, "%.3Lf|%La", 1.0L / 3.0L, 1.5L);
		r("b rc=%d [%s]", c, b);
		return;
	case 5:
		c = snprintf(b, sizeof b, "%-*.*f|%*.*f", 10, 2, 3.14159, -8,
		    1, 2.5);
		r("a rc=%d [%s] ", c, b);
		c = snprintf(b, sizeof b, "[%*d][%.*s]", 0, 5, 0, "abc");
		r("b rc=%d [%s]", c, b);
		return;
	default:
		c = snprintf(b, sizeof b, "%ls|%lc|%5.2ls", L"AB", L'Z',
		    L"ABCDE");
		r("a rc=%d [%s] ", c, b);
		c = snprintf(b, sizeof b, "%d%ls%d", 1, L"x", 2);
		r("b rc=%d [%s]", c, b);
		return;
	}
}

/* ---------------- locale23 ---------------- */

static void
x313_locale23(int i)
{
	switch (i) {
	case 0: {
		char *p;

		p = setlocale(LC_ALL, NULL);
		r("a [%s] ", p ? p : "-");
		p = setlocale(LC_ALL, "C");
		r("b [%s] ", p ? p : "-");
		p = setlocale(LC_ALL, "no_such_locale_xyz");
		r("c %d ", p == NULL);
		p = setlocale(LC_ALL, "POSIX");
		r("d [%s] ", p ? p : "-");
		setlocale(LC_ALL, "C");
		return;
	}
	case 1: {
		struct lconv *lc = localeconv();

		r("a [%s] [%s] [%s] ", lc->decimal_point, lc->thousands_sep,
		    lc->grouping);
		r("b [%s] [%s] ", lc->currency_symbol, lc->int_curr_symbol);
		r("c %d %d", lc->frac_digits, lc->p_cs_precedes);
		return;
	}
	case 2: {
		locale_t l1, l2, old;

		l1 = newlocale(LC_ALL_MASK, "C", NULL);
		r("a %d ", l1 != NULL);
		l2 = duplocale(l1);
		r("b %d ", l2 != NULL);
		old = uselocale(l2);
		r("c %d ", old != 0);
		r("d [%s] ", querylocale(LC_CTYPE_MASK, uselocale(NULL)));
		uselocale(old);
		r("e [%s] ", querylocale(LC_CTYPE_MASK, l1));
		freelocale(l2);
		freelocale(l1);
		return;
	}
	case 3: {
		locale_t l = newlocale(LC_ALL_MASK, "C", NULL);

		r("a [%s] ", nl_langinfo(RADIXCHAR));
		r("b [%s] ", nl_langinfo(THOUSEP));
		r("c [%s] ", nl_langinfo(CODESET));
		r("d [%s] ", nl_langinfo(D_T_FMT));
		r("e [%s] ", querylocale(LC_ALL_MASK, l));
		freelocale(l);
		return;
	}
	case 4: {
		int c;

		for (c = 0x20; c < 0x7f; c++)
			if (isalpha(c) != 0)
				r("%c", c);
		r(" ");
		for (c = 0x20; c < 0x7f; c++)
			if (isdigit(c) != 0)
				r("%c", c);
		r(" ");
		r("a %d %d %d %d ", isalpha(0x80) != 0, isupper('a') != 0,
		    tolower('A'), toupper('z'));
		return;
	}
	case 5:
		r("a %d ", strcoll("a", "A") < 0);
		r("b %d ", strcoll("A", "a") < 0);
		r("c %d", wcscoll(L"a", L"A") < 0);
		return;
	default: {
		struct tm tm;
		char b[64];

		memset(&tm, 0, sizeof tm);
		tm.tm_year = 121;
		tm.tm_mon = 0;
		tm.tm_mday = 3;
		strftime(b, sizeof b, "%a|%A|%b|%B", &tm);
		r("a [%s] ", b);
		r("b [%s] ", nl_langinfo(AM_STR));
		r("c [%s]", nl_langinfo(PM_STR));
		return;
	}
	}
}

/* ---------------- time18 ---------------- */

static void
x313_time18(int i)
{
	struct tm tm;
	char b[256];
	size_t n;
	time_t t;

	x307_tz("UTC0");
	switch (i) {
	case 0:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 2020 - 1900;
		tm.tm_mon = 5;
		tm.tm_mday = 15;
		tm.tm_hour = 12;
		tm.tm_isdst = -1;
		t = mktime(&tm);
		r("a t=%ld wday=%d yday=%d ", (long)t, tm.tm_wday, tm.tm_yday);
		tm.tm_isdst = 0;
		t = mktime(&tm);
		r("b t=%ld ", (long)t);
		tm.tm_isdst = 1;
		t = mktime(&tm);
		r("c t=%ld", (long)t);
		return;
	case 1:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 120;
		tm.tm_mon = 5;
		tm.tm_mday = 15;
		tm.tm_hour = 12;
		tm.tm_sec = 61;
		tm.tm_min = -1;
		t = mktime(&tm);
		r("a t=%ld sec=%d min=%d hour=%d mday=%d mon=%d ", (long)t,
		    tm.tm_sec, tm.tm_min, tm.tm_hour, tm.tm_mday, tm.tm_mon);
		tm.tm_mon = 12;
		tm.tm_mday = 0;
		t = mktime(&tm);
		r("b t=%ld y=%d mon=%d mday=%d", (long)t, tm.tm_year + 1900,
		    tm.tm_mon, tm.tm_mday);
		return;
	case 2:
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 124;
		tm.tm_mon = 1;
		tm.tm_mday = 29;
		tm.tm_hour = 23;
		tm.tm_min = 59;
		tm.tm_sec = 58;
		tm.tm_wday = 4;
		tm.tm_yday = 59;
		tm.tm_isdst = 0;
		n = strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S %j %U %W %s %z %Z",
		    &tm);
		r("a n=%zu [%s]", n, b);
		return;
	case 3: {
		char *p;

		memset(&tm, 0, sizeof tm);
		p = strptime("2024-02-29 12:34:56", "%Y-%m-%d %H:%M:%S", &tm);
		r("a p=%d y=%d mo=%d d=%d h=%d mi=%d s=%d ", p != NULL,
		    tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
		    tm.tm_hour, tm.tm_min, tm.tm_sec);
		t = mktime(&tm);
		r("b t=%ld wday=%d", (long)t, tm.tm_wday);
		return;
	}
	case 4: {
		char *p;

		memset(&tm, 0, sizeof tm);
		tm.tm_year = 100;
		tm.tm_mday = 15;
		p = strptime("12:34", "%H:%M", &tm);
		r("a p=%d h=%d mi=%d y=%d d=%d", p != NULL, tm.tm_hour,
		    tm.tm_min, tm.tm_year, tm.tm_mday);
		return;
	}
	case 5: {
		char *p;

		memset(&tm, 0, sizeof tm);
		p = strptime("1577836800", "%s", &tm);
		r("a p=%d y=%d ", p != NULL, tm.tm_year + 1900);
		t = timegm(&tm);
		r("b t=%ld ", (long)t);
		memset(&tm, 0, sizeof tm);
		p = strptime("2020-01-01 +0530", "%Y-%m-%d %z", &tm);
		r("c p=%d off=%ld", p != NULL, (long)tm.tm_gmtoff);
		return;
	}
	default: {
		struct tm tmv;

		t = -86400;
		localtime_r(&t, &tmv);
		n = strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &tmv);
		r("a n=%zu [%s] ", n, b);
		gmtime_r(&t, &tmv);
		n = strftime(b, sizeof b, "%Y-%m-%d", &tmv);
		r("b n=%zu [%s]", n, b);
		return;
	}
	}
}

/* ---------------- spawn11 ---------------- */

static void
x313_spawn11(int i)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	char *argv[4];
	sigset_t set;
	short fl;
	pid_t pg;
	pid_t pid;
	int st, rc;

	switch (i) {
	case 0:
		posix_spawnattr_init(&at);
		r("a %d %d ", posix_spawnattr_getflags(&at, &fl) == 0,
		    fl == 0);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK |
		    POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);
		posix_spawnattr_getflags(&at, &fl);
		r("b %x ", fl);
		posix_spawnattr_getpgroup(&at, &pg);
		r("c %d ", pg == 0);
		sigemptyset(&set);
		sigaddset(&set, SIGUSR1);
		posix_spawnattr_setsigmask(&at, &set);
		sigemptyset(&set);
		posix_spawnattr_getsigmask(&at, &set);
		r("d %d ", sigismember(&set, SIGUSR1));
		sigemptyset(&set);
		sigaddset(&set, SIGTERM);
		posix_spawnattr_setsigdefault(&at, &set);
		sigemptyset(&set);
		posix_spawnattr_getsigdefault(&at, &set);
		r("e %d", sigismember(&set, SIGTERM));
		posix_spawnattr_destroy(&at);
		return;
	case 1:
		posix_spawnattr_init(&at);
		posix_spawnattr_setpgroup(&at, 1234);
		posix_spawnattr_getpgroup(&at, &pg);
		r("a %d ", pg == 1234);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
		posix_spawnattr_getflags(&at, &fl);
		r("b %x", fl);
		posix_spawnattr_destroy(&at);
		return;
	case 2: {
		int fd;

		mkdir("sub", 0755);
		mkdir("sub2", 0755);
		fd = open("sub2", O_RDONLY);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addchdir_np(&fa, "sub");
		argv[0] = (char *)self_path;
		argv[1] = "--c313-cwd";
		argv[2] = NULL;
		rc = posix_spawn(&pid, self_path, &fa, NULL, argv, environ);
		st = 0;
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("a rc=%d code=%d ", rc, WEXITSTATUS(st));
		posix_spawn_file_actions_destroy(&fa);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addfchdir_np(&fa, fd);
		rc = posix_spawn(&pid, self_path, &fa, NULL, argv, environ);
		st = 0;
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("b rc=%d code=%d", rc, WEXITSTATUS(st));
		posix_spawn_file_actions_destroy(&fa);
		close(fd);
		return;
	}
	case 3:
		posix_spawnattr_init(&at);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK);
		sigemptyset(&set);
		sigaddset(&set, SIGTERM);
		posix_spawnattr_setsigmask(&at, &set);
		argv[0] = (char *)self_path;
		argv[1] = "--c313-sig";
		argv[2] = "15";
		argv[3] = NULL;
		st = 0;
		rc = posix_spawn(&pid, self_path, NULL, &at, argv, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("a rc=%d term=%d sig=%d ", rc, WIFSIGNALED(st),
		    WIFSIGNALED(st) ? WTERMSIG(st) : 0);
		posix_spawnattr_destroy(&at);
		return;
	case 4: {
		struct sigaction sa, got;

		memset(&sa, 0, sizeof sa);
		sa.sa_handler = SIG_IGN;
		sigaction(SIGTERM, &sa, NULL);
		posix_spawnattr_init(&at);
		argv[0] = (char *)self_path;
		argv[1] = "--c313-sig";
		argv[2] = "15";
		argv[3] = NULL;
		st = 0;
		rc = posix_spawn(&pid, self_path, NULL, &at, argv, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("a rc=%d ", rc);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGDEF);
		sigemptyset(&set);
		sigaddset(&set, SIGTERM);
		posix_spawnattr_setsigdefault(&at, &set);
		st = 0;
		rc = posix_spawn(&pid, self_path, NULL, &at, argv, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("b rc=%d term=%d ", rc, WIFSIGNALED(st));
		posix_spawnattr_destroy(&at);
		sigaction(SIGTERM, NULL, &got);
		r("c parent_ign=%d", got.sa_handler == SIG_IGN);
		return;
	}
	case 5: {
		char exp[32];

		posix_spawnattr_init(&at);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
		posix_spawnattr_setpgroup(&at, 0);
		argv[0] = (char *)self_path;
		argv[1] = "--c313-pgrp";
		argv[2] = "self";
		argv[3] = NULL;
		rc = posix_spawn(&pid, self_path, NULL, &at, argv, environ);
		st = 0;
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("a rc=%d code=%d ", rc, WEXITSTATUS(st));
		snprintf(exp, sizeof exp, "%d", (int)getpgrp());
		posix_spawnattr_setpgroup(&at, getpgrp());
		argv[2] = exp;
		rc = posix_spawn(&pid, self_path, NULL, &at, argv, environ);
		st = 0;
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("b rc=%d code=%d", rc, WEXITSTATUS(st));
		posix_spawnattr_destroy(&at);
		return;
	}
	default: {
		argv[0] = (char *)self_path;
		argv[1] = "--c313-echo";
		argv[2] = "x";
		argv[3] = NULL;
		rc = posix_spawn(&pid, "/no/such/prog", NULL, NULL, argv,
		    environ);
		r("a rc=%d ", rc == ENOENT);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addchdir_np(&fa, "no_such_dir_xyz");
		rc = posix_spawn(&pid, self_path, &fa, NULL, argv, environ);
		r("b rc=%d", rc == ENOENT);
		posix_spawn_file_actions_destroy(&fa);
		return;
	}
	}
}

/* ---------------- env14 ---------------- */

static void
x313_env14(int i)
{
	switch (i) {
	case 0:
		unsetenv("C313A");
		r("a %d ", setenv("C313A", "one", 0));
		r("b [%s] ", getenv("C313A"));
		r("c %d ", setenv("C313A", "two", 0));
		r("d [%s] ", getenv("C313A"));
		r("e %d ", setenv("C313A", "three", 1));
		r("f [%s]", getenv("C313A"));
		return;
	case 1:
		errno = 0;
		r("a %d e=%d ", setenv("A=B", "x", 1), errno == EINVAL);
		errno = 0;
		r("b %d e=%d ", setenv("", "x", 1), errno == EINVAL);
		errno = 0;
		r("c %d e=%d", unsetenv(""), errno == EINVAL);
		return;
	case 2:
		r("a %d ", unsetenv("C313_UNSET_XYZ"));
		r("b %d ", getenv("C313_UNSET_XYZ") == NULL);
		r("c %d", unsetenv("C313_UNSET_XYZ"));
		return;
	case 3: {
		char pv[] = "C313B=hello";

		r("a %d [%s] ", putenv(pv), getenv("C313B"));
		pv[6] = 'H';
		r("b [%s] ", getenv("C313B"));
		unsetenv("C313B");
		r("c %d", getenv("C313B") != NULL);
		return;
	}
	case 4: {
		char pv[] = "C313C=pv";
		char pv2[] = "C313C=pv2";

		putenv(pv);
		setenv("C313C", "sv", 1);
		r("a [%s] ", getenv("C313C"));
		putenv(pv2);
		r("b [%s] ", getenv("C313C"));
		unsetenv("C313C");
		r("c %d", getenv("C313C") != NULL);
		return;
	}
	case 5: {
		char **e;
		int n = 0, idx = -1;

		setenv("C313D", "1", 1);
		for (e = environ; *e; e++, n++)
			if (strncmp(*e, "C313D=", 6) == 0)
				idx = n;
		r("a idx>=0=%d ", idx >= 0);
		r("b n=%d ", n > idx);
		unsetenv("C313D");
		return;
	}
	default:
		setenv("C313E", "", 1);
		r("a len=%zu ", strlen(getenv("C313E")));
		setenv("C313E", "x", 1);
		r("b [%s] ", getenv("C313E"));
		unsetenv("C313E");
		r("c %d", getenv("C313E") != NULL);
		return;
	}
}

/* ---------------- tmpfile13 ---------------- */

static void
x313_tmpfile13(int i)
{
	struct stat sb;
	int fd;

	if (!mkcase())
		return;
	switch (i) {
	case 0: {
		char t1[] = "tk0XXXXXX", t2[] = "tk0XXXXXX";

		fd = mkstemp(t1);
		r("a fd=%d exists=%d ", fd >= 0, access(t1, F_OK) == 0);
		fstat(fd, &sb);
		r("b mode=%o nlink=%d len=%zu ", (unsigned)(sb.st_mode & 0777),
		    (int)sb.st_nlink, strlen(t1));
		{
			int fd2 = mkstemp(t2);

			r("c diff=%d ", strcmp(t1, t2) != 0);
			close(fd2);
		}
		close(fd);
		return;
	}
	case 1: {
		char t1[] = "tk1XXXXXX.txt";
		char t2[] = "tk1XXXXXX.txt";

		errno = 0;
		fd = mkstemp(t1);
		r("a fd=%d err=%d ", fd >= 0, errno);
		if (fd >= 0)
			close(fd);
		fd = mkstemps(t2, 4);
		r("b fd=%d suffix=[%s]", fd >= 0, t2 + strlen(t2) - 4);
		close(fd);
		return;
	}
	case 2: {
		char t1[] = "tk2XXXXX";
		char t2[] = "tk2XXXXX";

		errno = 0;
		fd = mkstemp(t1);
		r("a fd=%d err=%d ", fd < 0, errno);
		r("b same=%d", strcmp(t1, t2) == 0);
		return;
	}
	case 3: {
		char d1[] = "tdXXXXXX";
		char bad[] = "nodir";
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
		FILE *f = tmpfile();
		char b[8] = {0};

		r("a open=%d ", f != NULL);
		if (!f)
			return;
		fstat(fileno(f), &sb);
		r("b nlink=%d reg=%d ", (int)sb.st_nlink, S_ISREG(sb.st_mode));
		fputs("hey", f);
		fflush(f);
		rewind(f);
		r("c rd=[%s] ", fgets(b, sizeof b, f) ? b : "-");
		r("d eof=%d", feof(f) != 0);
		fclose(f);
		return;
	}
	case 5: {
		char t[] = "tk5XXXXXX";

		fd = mkstemp(t);
		unlink(t);
		fstat(fd, &sb);
		r("a nlink=%d ", (int)sb.st_nlink);
		r("b wr=%d ", write(fd, "abc", 3) == 3);
		lseek(fd, 0, SEEK_SET);
		{
			char b[4] = {0};

			r("c rd=%zd ", read(fd, b, 3));
			r("d [%s]", b);
		}
		close(fd);
		return;
	}
	default: {
		char t2[] = "no_such_dir_xyz/tkXXXXXX";

		if (geteuid() == 0) {
			r("SKIP root");
			return;
		}
		errno = 0;
		fd = mkstemp(t2);
		r("a fd=%d err=%d ", fd < 0, errno);
		mkdir("ro", 0500);
		{
			char t3[] = "ro/tkXXXXXX";

			errno = 0;
			fd = mkstemp(t3);
			r("b fd=%d err=%d", fd < 0, errno);
		}
		chmod("ro", 0755);
		return;
	}
	}
}

/* ---------------- getsubopt1 ---------------- */

static void
x313_so(char *tok, char *const opts[])
{
	char *p = tok, *val = NULL;
	int k;

	val = (char *)0x1;
	while ((k = getsubopt(&p, opts, &val)) != -1)
		r("%d:%s;", k, val ? val : "-");
	r("last=%d:%s ", k, val ? val : "-");
}

static void
x313_getsubopt1(int i)
{
	static char *const opt3[] = {"a", "b", "c", NULL};
	static char *const opt2[] = {"a", "b", NULL};
	static char *const optc[] = {"c", NULL};

	switch (i) {
	case 0: {
		char t[] = "a,b=1,c";

		x313_so(t, opt3);
		return;
	}
	case 1: {
		char t[] = "=x";

		x313_so(t, opt2);
		return;
	}
	case 2: {
		char t[] = "zz";

		x313_so(t, opt2);
		return;
	}
	case 3: {
		char t[] = "b=1=2";

		x313_so(t, opt2);
		return;
	}
	case 4: {
		char t[] = "b=";

		x313_so(t, opt2);
		return;
	}
	case 5: {
		char t[] = "a,,b";

		x313_so(t, opt2);
		return;
	}
	default: {
		char t[] = "c=x";

		x313_so(t, optc);
		return;
	}
	}
}

/* ---------------- syslog10 ---------------- */

static void
x313_syslog10(int i)
{
	int old, cur;

	switch (i) {
	case 0:
		r("a %x %x %x ", LOG_EMERG, LOG_ALERT, LOG_DEBUG);
		r("b %x %x %x %x", LOG_KERN, LOG_USER, LOG_DAEMON,
		    LOG_LOCAL7);
		return;
	case 1:
		r("a %x %x ", LOG_MASK(LOG_ERR), LOG_UPTO(LOG_WARNING));
		r("b %x %x", LOG_UPTO(LOG_EMERG), LOG_UPTO(LOG_DEBUG));
		return;
	case 2:
		old = setlogmask(LOG_UPTO(LOG_WARNING));
		r("a %d ", old != 0);
		cur = setlogmask(0);
		r("b %d ", cur == LOG_UPTO(LOG_WARNING));
		r("c %d", setlogmask(LOG_MASK(LOG_INFO)) ==
		    LOG_UPTO(LOG_WARNING));
		return;
	case 3:
		setlogmask(LOG_UPTO(LOG_ERR));
		r("a %d ", setlogmask(0) == LOG_UPTO(LOG_ERR));
		r("b %d", setlogmask(LOG_MASK(LOG_DEBUG)) ==
		    LOG_UPTO(LOG_ERR));
		return;
	case 4:
		r("a %x %x %x %x ", LOG_PID, LOG_CONS, LOG_NDELAY,
		    LOG_NOWAIT);
		r("b %x %x", LOG_PERROR, LOG_AUTH);
		return;
	case 5:
		setlogmask(0);
		r("a %d ", setlogmask(0) == 0xffffffff);
		setlogmask(1);
		r("b %x", setlogmask(0));
		return;
	default:
		openlog("C313", LOG_PID, LOG_USER);
		syslog(LOG_INFO, "c313 %d", 1);
		closelog();
		openlog(NULL, 0, 0);
		closelog();
		r("a done=1");
		return;
	}
}

/* ---------------- err5 ---------------- */

static void
x313_vwarn_helper(int eno, const char *fmt, ...)
{
	va_list ap;

	errno = eno;
	va_start(ap, fmt);
	vwarn(fmt, ap);
	va_end(ap);
}

static void
x313_err_child(int which, const char *path)
{
	FILE *f = fopen(path, "w");

	if (!f)
		_exit(98);
	err_set_file(f);
	switch (which) {
	case 0:
		errno = ENOENT;
		warn("w %d", 1);
		break;
	case 1:
		warnx("wx %d", 2);
		break;
	case 2:
		errno = EINVAL;
		err(3, "e %s", "x");
	case 3:
		errx(4, "ex %d", 5);
	case 4:
		errno = 0;
		warn("nl\n");
		break;
	case 5:
		x313_vwarn_helper(ENOENT, "vw %d", 6);
		break;
	case 6:
		errno = ENOENT;
		err(7, "last %d", 8);
	}
	fflush(f);
	_exit(0);
}

static void
x313_err5(int i)
{
	char b[512];
	char path[64];
	pid_t p;
	int st;

	if (!mkcase())
		return;
	snprintf(path, sizeof path, "e5-%d.txt", i);
	p = fork();
	if (p == 0)
		x313_err_child(i, path);
	waitpid(p, &st, 0);
	b[0] = 0;
	x307_readfile(path, b, sizeof b);
	r("a status=%d ", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	r("b [%s]", b);
}

/* ---------------- registration ---------------- */

static void
c313_register(void)
{
	int i, before;

	c307_register();
	before = c183_ncases;
	for (i = 0; i < 7; i++)
		addf("qsort1", i, x313_qsort1);
	for (i = 0; i < 7; i++)
		addf("strtol1", i, x313_strtol1);
	for (i = 0; i < 7; i++)
		addf("strtod1", i, x313_strtod1);
	for (i = 0; i < 7; i++)
		addf("mbwc1", i, x313_mbwc1);
	for (i = 0; i < 7; i++)
		addf("fnmatch1", i, x313_fnmatch1);
	for (i = 0; i < 7; i++)
		addf("wordexp1", i, x313_wordexp1);
	for (i = 0; i < 7; i++)
		addf("getopt1", i, x313_getopt1);
	for (i = 0; i < 7; i++)
		addf("tsearch1", i, x313_tsearch1);
	for (i = 0; i < 7; i++)
		addf("rand48", i, x313_rand48);
	for (i = 0; i < 7; i++)
		addf("crypt1", i, x313_crypt1);
	for (i = 0; i < 7; i++)
		addf("path1", i, x313_path1);
	for (i = 0; i < 7; i++)
		addf("fts12", i, x313_fts12);
	for (i = 0; i < 7; i++)
		addf("wstdio1", i, x313_wstdio1);
	for (i = 0; i < 7; i++)
		addf("printf20", i, x313_printf20);
	for (i = 0; i < 7; i++)
		addf("locale23", i, x313_locale23);
	for (i = 0; i < 7; i++)
		addf("time18", i, x313_time18);
	for (i = 0; i < 7; i++)
		addf("spawn11", i, x313_spawn11);
	for (i = 0; i < 7; i++)
		addf("env14", i, x313_env14);
	for (i = 0; i < 7; i++)
		addf("tmpfile13", i, x313_tmpfile13);
	for (i = 0; i < 7; i++)
		addf("getsubopt1", i, x313_getsubopt1);
	for (i = 0; i < 7; i++)
		addf("syslog10", i, x313_syslog10);
	for (i = 0; i < 7; i++)
		addf("err5", i, x313_err5);
	if (c183_ncases != before + 154) {
		fprintf(stderr, "C313: case table overflow (%d + 154 != %d)\n",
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
	if (argc >= 3 && strcmp(argv[1], "--c313-echo") == 0) {
		printf("%s", argv[2]);
		fflush(stdout);
		_exit(0);
	}
	if (argc >= 2 && strcmp(argv[1], "--c313-cwd") == 0) {
		char cwd[PATH_MAX];
		const char *base = cwd;
		const char *q;

		if (getcwd(cwd, sizeof cwd)) {
			for (q = cwd; *q; q++)
				if (*q == '/')
					base = q + 1;
			printf("%s", base);
		}
		fflush(stdout);
		_exit(0);
	}
	if (argc >= 3 && strcmp(argv[1], "--c313-sig") == 0) {
		int sig = atoi(argv[2]);
		sigset_t cur;
		struct sigaction sa;

		sigprocmask(SIG_SETMASK, NULL, &cur);
		sigaction(sig, NULL, &sa);
		printf("blocked=%d dfl=%d ign=%d ", sigismember(&cur, sig),
		    sa.sa_handler == SIG_DFL, sa.sa_handler == SIG_IGN);
		fflush(stdout);
		raise(sig);
		printf("after");
		fflush(stdout);
		_exit(0);
	}
	if (argc >= 3 && strcmp(argv[1], "--c313-pgrp") == 0) {
		int leader = getpgrp() == getpid();
		int eq;

		if (strcmp(argv[2], "self") == 0)
			eq = leader;
		else
			eq = getpgrp() == (pid_t)atoi(argv[2]);
		printf("leader=%d eq=%d", leader, eq);
		fflush(stdout);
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
		fprintf(stderr, "C313: cannot create work dir\n");
		return 2;
	}
	c313_register();

	if (!check) {
		const char *only = getenv("C313_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c313.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C313: cannot open golden %s\n",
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

				snprintf(key, sizeof key, "c313.%s",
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
					printf("C313-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C313-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C313-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C313-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
