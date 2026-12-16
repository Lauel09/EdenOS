/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C278: libsystem_c breadth 23.  Extends C271 with fresh corners in the
 * remaining libsystem_c families.  The C271 corpus is included unchanged
 * (C278-build.sh generates a copy with its main renamed) and its families
 * are registered first.  Usage as C230: no args prints
 * c278.<case>=<value> lines for the libc it is linked against;
 * "--check <golden>" compares them.
 */
#include <dlfcn.h>
#include <monetary.h>
#include "C271-survey-inc.c"

/* ---------------- printf matrix ---------------- */

static void
x278_printf15(int i)
{
	char b[256];
	int c, n1 = -1;
	short n2 = -1;
	long n3 = -1;
	signed char n4 = -1;

	switch (i) {
	case 0:
		c = snprintf(b, sizeof b, "%1$d|%2$s|%1$x", 42, "hi");
		r("rc=%d b=%s", c, b);
		return;
	case 1:
		c = snprintf(b, sizeof b, "%hhd %hhu %hd %hu", (signed char)200,
		    (unsigned char)200, (short)-40000, (unsigned short)40000);
		r("rc=%d b=%s", c, b);
		return;
	case 2: {
		intmax_t im = INTMAX_MIN;
		uintmax_t um = UINTMAX_MAX;
		ptrdiff_t pd = -5;
		size_t z = 12345;

		c = snprintf(b, sizeof b, "%jd %ju %td %tx %zx", im, um, pd, z, z);
		r("rc=%d b=%s", c, b);
		return;
	}
	case 3: {
		long double ld = 1.25L;

		c = snprintf(b, sizeof b, "%Lf|%Le|%Lg|%.3Lf", ld, ld, ld, ld);
		r("rc=%d b=%s", c, b);
		return;
	}
	case 4:
		c = snprintf(b, sizeof b, "%a|%A|%a|%a", 1.0, 1.0, 0x1.8p3, 0.1);
		r("rc=%d b=%s", c, b);
		return;
	case 5:
		c = snprintf(b, sizeof b, "%g|%G|%#g|%g|%g", 0.0001, 1e-5,
		    123456789.0, 1e300, 1.5);
		r("rc=%d b=%s", c, b);
		return;
	case 6:
		c = snprintf(b, sizeof b, "%*d|%.*s|%-*d", -5, 42, 3, "abcdef",
		    4, 7);
		r("rc=%d b=%s", c, b);
		return;
	case 7:
		c = snprintf(b, sizeof b, "%#o|%#x|%#X|%#.0o|%#.0x|%#5.3o", 0,
		    255, 255, 0, 0, 8);
		r("rc=%d b=%s", c, b);
		return;
	case 8:
		c = snprintf(b, sizeof b, "%+d|% d|%u|%+.2f|% .2f", 5, 5, 5u,
		    2.5, 2.5);
		r("rc=%d b=%s", c, b);
		return;
	case 9:
		c = snprintf(b, sizeof b, "%c|%5c|%-3c|", 0, 'A', 'B');
		r("rc=%d b=%s", c, escb(b, c > 0 ? (size_t)c : 0));
		return;
	case 10: {
		wchar_t wout[32];
		char mb[64];
		size_t k;

		c = swprintf(wout, 32, L"%ls|%lc|%5ls", L"ab", (wint_t)L'Z',
		    L"cd");
		k = wcstombs(mb, wout, sizeof mb);
		r("rc=%d mb=%s n=%zu", c, k == (size_t)-1 ? "EILSEQ" :
		    escb(mb, k), k);
		return;
	}
	case 11:
		c = snprintf(b, sizeof b, "ab%ncd", &n1);
		r("rc=%d n=%d", c, n1);
		c = snprintf(b, sizeof b, "xy%hhn", &n4);
		r(" hh=%d", n4);
		c = snprintf(b, sizeof b, "pq%hn", &n2);
		r(" h=%d", n2);
		c = snprintf(b, sizeof b, "rs%ln", &n3);
		r(" l=%ld", n3);
		return;
	case 12:
		c = snprintf(b, sizeof b, "%10.3s|%-10.3s|%010d|%08.3f|%+08.2f|% 08.2f",
		    "abcdef", "abcdef", 42, 3.14159, -2.5, 2.5);
		r("rc=%d b=%s", c, b);
		return;
	default:
		c = snprintf(b, sizeof b, "%.0f %.0f %.0f %.0f|%#.0f|%.1f|%.2e",
		    0.5, 1.5, 2.5, 3.5, 1.0, 0.25, 12345.678);
		r("rc=%d b=%s", c, b);
		return;
	}
}

/* ---------------- scanf matrix ---------------- */

static void
x278_scanf12(int i)
{
	int a, b, rc, n;
	char s[32], c3[8];
	unsigned x, y;
	long long ll;
	intmax_t im;
	size_t z;
	wchar_t wc[4], ws[8];

	switch (i) {
	case 0:
		a = b = rc = 0;
		rc = sscanf("0x1f 077 99", "%i %i %i", &a, &b, &n);
		r("rc=%d v=%d,%d,%d", rc, a, b, n);
		return;
	case 1: {
		double d = 0;

		rc = sscanf("0x1.8p1", "%la", &d);
		r("rc=%d v=%.17g", rc, d);
		return;
	}
	case 2: {
		char w[8] = "";

		memset(c3, 0, sizeof c3);
		rc = sscanf("abcdef", "%3s %2c", w, c3);
		r("rc=%d s=%s c=%s", rc, esc(w), escb(c3, 2));
		return;
	}
	case 3:
		memset(s, 0, sizeof s);
		rc = sscanf("]]x", "%[^]]", s);
		r("a rc=%d s=%s", rc, esc(s));
		memset(s, 0, sizeof s);
		rc = sscanf("a]b", "%[]a]", s);
		r(" b rc=%d s=%s", rc, esc(s));
		return;
	case 4:
		ll = 0; im = 0; z = 0;
		rc = sscanf("-123456789012 9999999999999999999 42",
		    "%lld %jd %zu", &ll, &im, &z);
		r("rc=%d ll=%lld im=%jd z=%zu", rc, ll, im, z);
		return;
	case 5:
		wc[0] = wc[1] = 0;
		ws[0] = 0;
		rc = sscanf("A BC", "%lc %ls", wc, ws);
		r("rc=%d wc=%x ws=%x,%x", rc, (unsigned)wc[0],
		    (unsigned)ws[0], (unsigned)ws[1]);
		return;
	case 6:
		a = -7; b = -8;
		rc = sscanf("12x", "%d%d", &a, &b);
		r("rc=%d a=%d b=%d", rc, a, b);
		return;
	case 7:
		a = 0;
		rc = sscanf("  42  ", " %d ", &a);
		r("rc=%d a=%d", rc, a);
		return;
	case 8: {
		void *p = NULL;

		rc = sscanf("0x1234", "%p", &p);
		r("rc=%d p=%p", rc, p);
		return;
	}
	case 9:
		x = y = 0;
		rc = sscanf("-ff 0x10", "%x %x", &x, &y);
		r("rc=%d v=%x,%x", rc, x, y);
		return;
	case 10: {
		double d = 0;
		float f = 0;
		long double ld = 0;

		rc = sscanf("1.5 2.25 3.125", "%lf %f %Lf", &d, &f, &ld);
		r("rc=%d d=%.17g f=%.9g ld=%Lg", rc, d, (double)f, ld);
		return;
	}
	case 11:
		memset(c3, 0, sizeof c3);
		rc = sscanf("abcdef", "%3c", c3);
		r("rc=%d c=%s", rc, escb(c3, 3));
		return;
	case 12:
		n = -1;
		a = 0;
		rc = sscanf("77 88", "%*d%n", &n);
		r("sup rc=%d n=%d", rc, n);
		return;
	default:
		a = -9;
		rc = sscanf("", "%d", &a);
		r("empty rc=%d a=%d", rc, a);
		rc = sscanf("abc", "%d", &a);
		r(" fail rc=%d", rc);
		return;
	}
}

/* ---------------- stdlib conversions, sort/search ---------------- */

static int
x278_icmp(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return x < y ? -1 : x > y ? 1 : 0;
}

static int
x278_icmp_r(void *arg, const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return (x < y ? -1 : x > y ? 1 : 0) * *(const int *)arg;
}

static void
x278_stdout_ints(const char *tag, const int *v, int n)
{
	int j;

	r("%s=", tag);
	for (j = 0; j < n; j++)
		r("%d%s", v[j], j + 1 < n ? "," : "");
}

static void
x278_stdlib20(int i)
{
	char *e;

	switch (i) {
	case 0: {
		const char *s1 = "0x10", *s2 = "  -42z", *s3 = "10102";
		const char *s4 = "zz";

		errno = 0;
		r("a=%ld,%d,%d", strtol(s1, &e, 0), (int)(e - s1), errno);
		errno = 0;
		r(" b=%ld,%d,%d", strtol(s2, &e, 10), (int)(e - s2), errno);
		errno = 0;
		r(" c=%ld,%d", strtol(s3, &e, 2), (int)(e - s3));
		errno = 0;
		r(" d=%ld,%d", strtol(s4, &e, 36), (int)(e - s4));
		return;
	}
	case 1:
		errno = 0;
		r("max=%ld e=%d", strtol("9223372036854775808", &e, 10),
		    errno);
		errno = 0;
		r(" min=%ld e=%d", strtol("-9223372036854775809", &e, 10),
		    errno);
		errno = 0;
		r(" ul=%lu e=%d", strtoul("-1", &e, 10), errno);
		errno = 0;
		r(" ov=%lu e=%d", strtoul("18446744073709551616", &e, 10),
		    errno);
		return;
	case 2:
		errno = 0;
		r("ll=%lld e=%d", strtoll("-9223372036854775809", &e, 10),
		    errno);
		errno = 0;
		r(" ull=%llu e=%d", strtoull("18446744073709551616", &e, 10),
		    errno);
		errno = 0;
		r(" im=%jd e=%d", strtoimax("9223372036854775808", &e, 10),
		    errno);
		errno = 0;
		r(" um=%ju e=%d", strtoumax("18446744073709551616", &e, 10),
		    errno);
		return;
	case 3: {
		static const char *const v[] = { "1.5e3", "0x1.8p1", "inf",
		    "-infinity", "nan", "1e-400", "1e400" };
		int j;

		for (j = 0; j < 7; j++) {
			double d;

			errno = 0;
			d = strtod(v[j], &e);
			r("%d:%.17g/%d%s", j, d, errno,
			    j + 1 < 7 ? " " : "");
		}
		r(" nan=%d", isnan(strtod("nan(123)", NULL)) != 0);
		return;
	}
	case 4:
		errno = 0;
		r("f=%.9g e=%d", (double)strtof("1.00000001", &e), errno);
		errno = 0;
		r(" ld=%.21Lg e=%d", strtold("1.0000000000000000001", &e),
		    errno);
		return;
	case 5: {
		static const int keys[] = { 1, 3, 5, 7, 9 };
		int key = 5, miss = 4;
		int *p;

		p = bsearch(&key, keys, 5, sizeof keys[0], x278_icmp);
		r("hit=%d", p ? *p : -1);
		p = bsearch(&miss, keys, 5, sizeof keys[0], x278_icmp);
		r(" miss=%d", p ? *p : -1);
		p = bsearch(&key, keys, 0, sizeof keys[0], x278_icmp);
		r(" empty=%d", p ? *p : -1);
		return;
	}
	case 6: {
		int v[] = { 3, 1, 2, 1, 3, 2, 0 };

		qsort(v, 7, sizeof v[0], x278_icmp);
		x278_stdout_ints("q", v, 7);
		return;
	}
	case 7: {
		int v[] = { 3, 1, 2, 1, 3, 2, 0 };
		int rev = -1;

		qsort_r(v, 7, sizeof v[0], &rev, x278_icmp_r);
		x278_stdout_ints("qr", v, 7);
		return;
	}
	case 8: {
		char *tab[4] = { "aa", "bb", "cc", NULL };
		char *p;
		size_t n = 3;
		char *key = "bb", *newk = "dd";

		p = lsearch(key, tab, &n, sizeof tab[0], (int (*)(const void *, const void *))strcmp);
		r("find=%s n=%zu", p ? p : "(null)", n);
		p = lsearch(newk, tab, &n, sizeof tab[0], (int (*)(const void *, const void *))strcmp);
		r(" add=%s n=%zu", p ? p : "(null)", n);
		p = lfind("zz", tab, &n, sizeof tab[0], (int (*)(const void *, const void *))strcmp);
		r(" miss=%s n=%zu", p ? p : "(null)", n);
		return;
	}
	case 9: {
		int v1[] = { 4, 2, 9, 1, 7 };
		int v2[] = { 4, 2, 9, 1, 7 };

		mergesort(v1, 5, sizeof v1[0], x278_icmp);
		heapsort(v2, 5, sizeof v2[0], x278_icmp);
		x278_stdout_ints("m", v1, 5);
		x278_stdout_ints(" h", v2, 5);
		return;
	}
	case 10: {
		div_t d = div(-7, 2);
		ldiv_t l = ldiv(-7L, 2L);
		lldiv_t ll = lldiv(-7LL, 2LL);
		imaxdiv_t im = imaxdiv(-7, 2);

		r("d=%d,%d l=%ld,%ld ll=%lld,%lld im=%jd,%jd", d.quot,
		    d.rem, l.quot, l.rem, ll.quot, ll.rem, im.quot, im.rem);
		return;
	}
	case 11:
		r("a=%d l=%ld ll=%lld im=%jd", abs(INT_MIN), labs(LONG_MIN),
		    llabs(LLONG_MIN), imaxabs(INTMAX_MIN));
		return;
	case 12:
		r("i=%d l=%ld ll=%lld f=%.1f", atoi("  -123abc"),
		    atol("+456"), atoll("789xyz"), atof("3.5e2"));
		return;
	case 13: {
		char t[] = "/tmp/c278t.XXXXXX";
		char d[] = "/tmp/c278d.XXXXXX";
		char m[] = "/tmp/c278m.XXXXXX";
		char *mp;
		int fd, xl;

		fd = mkstemp(t);
		xl = 0;
		if (fd >= 0) {
			close(fd);
			xl = access(t, F_OK) == 0;
			unlink(t);
			r("t fd=%d ok=%d", fd >= 0, xl);
		} else
			r("t fd=%d", fd);
		mp = mkdtemp(d);
		r(" d=%d", mp != NULL && access(d, F_OK) == 0);
		if (mp)
			rmdir(d);
		mp = mktemp(m);
		r(" m=%d left=%d", mp == m, strchr(m, 'X') == NULL);
		return;
	}
	default: {
		char p[PATH_MAX], exp[PATH_MAX], *rp;
		char d[PATH_MAX];

		mkdir("e278", 0755);
		mkdir("e278/a", 0755);
		mkdir("e278/a/b", 0755);
		if (!getcwd(d, sizeof d)) { r("cwd failed"); return; }
		snprintf(exp, sizeof exp, "%s/e278/a/b", d);
		rp = realpath("e278/../e278/a/./b", p);
		r("rp=%d eq=%d", rp != NULL, rp && strcmp(p, exp) == 0);
		errno = 0;
		rp = realpath("nope", p);
		r(" miss=%d e=%d", rp != NULL, errno);
		rp = realpath(NULL, NULL);
		r(" null=%d", rp != NULL && strcmp(rp, d) == 0);
		free(rp);
		return;
	}
	}
}

/* ---------------- environment, getopt ---------------- */

static void
x278_env9(int i)
{
	switch (i) {
	case 0: {
		char *av[] = { "prog", "-a", "-b", "-c", "val", "rest", NULL };
		int ac = 6, o;

		optind = 1;
		opterr = 0;
		while ((o = getopt(ac, av, "abc:")) != -1)
			r("%c[%s]@%d ", o, optarg ? optarg : "-", optind);
		r("end=%d rest=%s", optind, av[optind] ? av[optind] : "(null)");
		return;
	}
	case 1: {
		char *av[] = { "prog", "-a", NULL };
		int o;

		optind = 1;
		opterr = 0;
		o = getopt(2, av, "a:");
		r("o=%c optopt=%c optarg=%s", o, optopt,
		    optarg ? optarg : "(null)");
		optind = 1;
		o = getopt(2, av, ":a:");
		r(" colon=%c", o);
		return;
	}
	case 2: {
		char *av[] = { "prog", "-z", NULL };
		int o;

		optind = 1;
		opterr = 0;
		o = getopt(2, av, "a");
		r("o=%c optopt=%c", o, optopt);
		return;
	}
	case 3: {
		char *av[] = { "prog", "-a", "--", "-b", NULL };
		int o;

		optind = 1;
		while ((o = getopt(4, av, "a")) != -1)
			r("%c@%d ", o, optind);
		r("end=%d rest=%s", optind, av[optind]);
		return;
	}
	case 4: {
		static struct option lo[] = {
			{ "alpha", required_argument, NULL, 'a' },
			{ "beta", optional_argument, NULL, 'b' },
			{ "gamma", no_argument, NULL, 'g' },
			{ NULL, 0, NULL, 0 }
		};
		char *av[] = { "prog", "--alpha=1", "--beta", "--gamma", "x",
		    "--al=2", "--be=3", NULL };
		int ac = 7, o;

		optind = 1;
		opterr = 0;
		while ((o = getopt_long(ac, av, "a:b::g", lo, NULL)) != -1)
			r("%c[%s]@%d ", o, optarg ? optarg : "-", optind);
		r("end=%d rest=%s", optind, av[optind] ? av[optind] : "(null)");
		return;
	}
	case 5: {
		static struct option lo[] = {
			{ "alpha", required_argument, NULL, 'a' },
			{ "gamma", no_argument, NULL, 'g' },
			{ NULL, 0, NULL, 0 }
		};
		char *av[] = { "prog", "-alpha", "7", "-gamma", "-z", NULL };
		int ac = 5, o;

		optind = 1;
		opterr = 0;
		while ((o = getopt_long_only(ac, av, "a:g", lo, NULL)) != -1)
			r("%c[%s]@%d ", o, optarg ? optarg : "-", optind);
		r("end=%d o=%d", optind, o);
		return;
	}
	case 6: {
		char *keys[] = { "a", "b", NULL };
		char buf[] = "a,b=c,d,=";
		char *p = buf, *val;
		int o;

		while ((o = getsubopt(&p, keys, &val)) != -1)
			r("%d[%s] ", o, val ? val : "(null)");
		r("o=%d sub=%s", o, suboptarg ? suboptarg : "(null)");
		return;
	}
	case 7:
		errno = 0;
		r("empty=%d e=%d", setenv("", "x", 1), errno);
		errno = 0;
		r(" eq=%d e=%d", setenv("A=B", "x", 1), errno);
		setenv("X278", "one", 1);
		setenv("X278", "two", 0);
		r(" keep=%s", getenv("X278"));
		setenv("X278", "two", 1);
		r(" over=%s", getenv("X278"));
		return;
	case 8: {
		char v[] = "P278=1";

		r("put=%d v=%s", putenv(v), getenv("P278"));
		v[0] = 'P';
		r(" unset=%d", unsetenv("P278"));
		r(" gone=%s", getenv("P278") ? getenv("P278") : "(null)");
		r(" missing=%d", unsetenv("P278"));
		return;
	}
	case 9:
		r("empty=%s nope=%s", getenv("") ? "set" : "(null)",
		    getenv("NOPE_X278") ? "set" : "(null)");
		setenv("E278", "", 1);
		r(" val=[%s]", getenv("E278"));
		return;
	case 10: {
		char d[PATH_MAX], sm[1], *gc;

		if (!getcwd(d, sizeof d)) { r("cwd failed"); return; }
		errno = 0;
		gc = getcwd(sm, 1);
		r("small=%d e=%d", gc != NULL, errno);
		gc = getcwd(NULL, 0);
		r(" alloc=%d eq=%d", gc != NULL, gc && strcmp(gc, d) == 0);
		free(gc);
		return;
	}
	case 11: {
		char d[PATH_MAX], b[PATH_MAX];

		mkdir("d278x", 0755);
		r(" mk=%d", chdir("d278x"));
		if (getcwd(b, sizeof b)) {
			size_t n = strlen(b);
			r(" base=%s", n > 5 ? b + n - 5 : b);
		}
		chdir("..");
		errno = 0;
		r(" miss=%d e=%d", chdir("no-such-dir"), errno);
		if (!getcwd(d, sizeof d)) r(" cwd failed");
		return;
	}
	case 12: {
		const char *pn = getprogname();

		r("prog=%s uid=%d", pn ? pn : "(null)", issetugid());
		setprogname("zz278");
		r(" set=%s", getprogname());
		return;
	}
	default: {
		char *av[] = { "prog", "-a", "foo", "-b", NULL };
		int o;

		optind = 1;
		opterr = 0;
		o = getopt(4, av, "ab");
		r("o1=%c ind=%d", o, optind);
		o = getopt(4, av, "ab");
		r(" o2=%d ind=%d rest=%s", o, optind, av[optind]);
		setenv("POSIXLY_CORRECT", "1", 1);
		optind = 1;
		o = getopt(4, av, "ab");
		r(" posix=%c ind=%d", o, optind);
		unsetenv("POSIXLY_CORRECT");
		return;
	}
	}
}

/* ---------------- wchar conversion state ---------------- */

static void
x278_wchar12(int i)
{
	mbstate_t st;
	wchar_t wc = 0, ws[8];
	char mb[32];
	const char *src;
	wchar_t *wsrc;
	size_t k, n;
	FILE *f;
	wchar_t *we;
	char mem[8];

	switch (i) {
	case 0:
		memset(&st, 0, sizeof st);
		errno = 0;
		k = mbrtowc(&wc, "\xe3", 1, &st);
		r("rc=%zd e=%d inited=%d", (ssize_t)k, errno,
		    mbsinit(&st) != 0);
		errno = 0;
		wc = 0;
		k = mbrtowc(&wc, "A", 1, &st);
		r(" next=%zd wc=%x e=%d", (ssize_t)k, (unsigned)wc, errno);
		return;
	case 1:
		memset(&st, 0, sizeof st);
		k = mbrtowc(&wc, "", 0, &st);
		r("rc=%zd init=%d", (ssize_t)k, mbsinit(&st) != 0);
		k = mbrtowc(NULL, NULL, 0, &st);
		r(" null=%zd", (ssize_t)k);
		return;
	case 2:
		memset(&st, 0, sizeof st);
		k = mbrlen("A", 1, &st);
		r("a=%zd", (ssize_t)k);
		k = mbrlen("", 0, &st);
		r(" z=%zd", (ssize_t)k);
		errno = 0;
		k = mbrlen("\xff", 1, &st);
		r(" bad=%zd e=%d", (ssize_t)k, errno);
		return;
	case 3:
		memset(&st, 0, sizeof st);
		k = wcrtomb(mb, L'\0', &st);
		r("nul=%zd b=%d init=%d", (ssize_t)k, (unsigned char)mb[0],
		    mbsinit(&st) != 0);
		k = wcrtomb(mb, (wchar_t)0x7f, &st);
		r(" del=%zd c=%x", (ssize_t)k, (unsigned char)mb[0]);
		errno = 0;
		k = wcrtomb(mb, (wchar_t)0x80, &st);
		r(" hi=%zd e=%d", (ssize_t)k, errno);
		return;
	case 4:
		k = (size_t)mbtowc(&wc, "A", 1);
		r("mt=%zd wc=%x", (ssize_t)k, (unsigned)wc);
		k = (size_t)mbtowc(NULL, NULL, 0);
		r(" rst=%zd", (ssize_t)k);
		k = (size_t)wctomb(mb, L'B');
		r(" wt=%zd c=%x", (ssize_t)k, (unsigned char)mb[0]);
		errno = 0;
		k = (size_t)wctomb(mb, (wchar_t)0x100);
		r(" whi=%zd e=%d", (ssize_t)k, errno);
		return;
	case 5:
		memset(&st, 0, sizeof st);
		src = "AB";
		k = mbsrtowcs(NULL, &src, 0, &st);
		r("len=%zu left=%s", k, src);
		st = (mbstate_t){ 0 };
		src = "AB";
		k = mbsrtowcs(ws, &src, 8, &st);
		r(" got=%zu left=%s w=%x,%x", k, src ? src : "(null)",
		    (unsigned)ws[0], (unsigned)ws[1]);
		return;
	case 6: {
		wchar_t one[2];

		memset(&st, 0, sizeof st);
		src = "AB";
		k = mbsrtowcs(one, &src, 1, &st);
		r("short=%zu left=%s w=%x", k, src ? src : "(null)",
		    (unsigned)one[0]);
		return;
	}
	case 7:
		memset(&st, 0, sizeof st);
		wsrc = L"AB";
		k = wcsrtombs(NULL, (const wchar_t **)&wsrc, 0, &st);
		r("len=%zu left=%x", k, (unsigned)*wsrc);
		memset(&st, 0, sizeof st);
		wsrc = L"AB";
		k = wcsrtombs(mb, (const wchar_t **)&wsrc, sizeof mb, &st);
		r(" got=%zu left=%x mb=%s", k,
		    wsrc ? (unsigned)*wsrc : 0, escb(mb, k));
		return;
	case 8: {
		mbstate_t s2;

		memset(&st, 0, sizeof st);
		k = mbrtowc(&wc, "\xe3", 1, &st);
		s2 = st;
		r("bad=%zd eq=%d", (ssize_t)k, memcmp(&st, &s2, sizeof s2) == 0);
		return;
	}
	case 9:
		r("bt=%x,%x wb=%x,%x", (unsigned)btowc('A'),
		    (unsigned)btowc(EOF), (unsigned)wctob(L'A'),
		    (unsigned)wctob(WEOF));
		r(" hi=%x,%x", (unsigned)btowc(0x80), (unsigned)wctob(0x80));
		return;
	case 10:
		r("w0=%d wa=%d wc=%d wd=%d wh=%d", wcwidth(L'\0'),
		    wcwidth(L'a'), wcwidth((wchar_t)0x1f), wcwidth(L'\x7f'),
		    wcwidth((wchar_t)0x80));
		r(" sw=%d swc=%d", wcswidth(L"ab", 2),
		    wcswidth(L"a\x1f", 2));
		return;
	case 11:
		memset(mem, 0, sizeof mem);
		f = fmemopen(mem, sizeof mem, "w+");
		if (!f) { r("open failed"); return; }
		r("init=%d", fwide(f, 0));
		fputc('a', f);
		r(" byte=%d", fwide(f, 0));
		r(" force=%d", fwide(f, 1));
		fclose(f);
		return;
	case 12:
		memset(mem, 0, sizeof mem);
		memcpy(mem, "ab", 2);
		f = fmemopen(mem, sizeof mem, "r+");
		if (!f) { r("open failed"); return; }
		r("g=%x", (unsigned)getwc(f));
		r(" u=%x", (unsigned)ungetwc(L'Z', f));
		r(" g2=%x", (unsigned)getwc(f));
		r(" p=%x", (unsigned)putwc(L'Q', f));
		r(" tell=%ld", ftell(f));
		fclose(f);
		return;
	default: {
		wchar_t w[8] = { 0 };

		n = swprintf(w, 4, L"%ls", L"abcdef");
		r("trunc=%zd", (ssize_t)n);
		we = NULL;
		r(" hex=%ld", wcstol(L"0x10", &we, 0));
		r(" end=%x", (unsigned)*we);
		errno = 0;
		r(" ovf=%ld e=%d", wcstol(L"99999999999999999999999", &we, 10),
		    errno);
		return;
	}
	}
}

/* ---------------- locale and collation ---------------- */

static void
x278_locale18(int i)
{
	locale_t loc, loc2, old;
	char b[128], bb[32];
	size_t n;
	struct tm tm;
	const char *sv;
	struct lconv *lc;

	switch (i) {
	case 0:
		sv = setlocale(LC_ALL, NULL);
		r("all=%s", sv);
		sv = setlocale(LC_NUMERIC, NULL);
		r(" num=%s", sv);
		return;
	case 1:
		r("abc-abc=%d abc-ab=%d a-ab=%d empty=%d", strcoll("abc", "abd") < 0,
		    strcoll("abc", "ab") > 0, strcoll("a", "ab") < 0,
		    strcoll("", "a") < 0);
		r(" ZZ-zz=%d", strcoll("ZZ", "zz") < 0);
		return;
	case 2:
		n = strxfrm(NULL, "hello", 0);
		r("need=%zu", n);
		memset(bb, 0, sizeof bb);
		n = strxfrm(bb, "hello", sizeof bb);
		r(" got=%zu eq=%d cmp=%d", n, strcmp(bb, "hello") == 0,
		    strcmp(bb, "hellp") < 0);
		return;
	case 3:
		lc = localeconv();
		r("dp=[%s] ts=[%s] grp0=%d", esc(lc->decimal_point),
		    esc(lc->thousands_sep), lc->grouping[0]);
		r(" cur=[%s] cs=[%s]", esc(lc->int_curr_symbol),
		    esc(lc->currency_symbol));
		r(" mdp=[%s] mts=[%s]", esc(lc->mon_decimal_point),
		    esc(lc->mon_thousands_sep));
		r(" ps=[%s] ns=[%s]", esc(lc->positive_sign),
		    esc(lc->negative_sign));
		r(" ifd=%d fd=%d pc=%d ps=%d nc=%d ns=%d pss=%d nss=%d",
		    lc->int_frac_digits, lc->frac_digits, lc->p_cs_precedes,
		    lc->p_sep_by_space, lc->n_cs_precedes, lc->n_sep_by_space,
		    lc->p_sign_posn, lc->n_sign_posn);
		return;
	case 4:
		r("cs=%s", esc(nl_langinfo(CODESET)));
		r(" am=[%s] pm=[%s]", esc(nl_langinfo(AM_STR)),
		    esc(nl_langinfo(PM_STR)));
		r(" dtf=[%s]", esc(nl_langinfo(D_T_FMT)));
		r(" tf=[%s] df=[%s]", esc(nl_langinfo(T_FMT)),
		    esc(nl_langinfo(D_FMT)));
		r(" radix=[%s] sep=[%s]", esc(nl_langinfo(RADIXCHAR)),
		    esc(nl_langinfo(THOUSEP)));
		r(" yes=[%s] no=[%s]", esc(nl_langinfo(YESEXPR)),
		    esc(nl_langinfo(NOEXPR)));
		return;
	case 5:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		r("loc=%d", loc != NULL);
		r(" q=%s", querylocale(LC_ALL_MASK, loc));
		r(" qnum=%s", querylocale(LC_NUMERIC_MASK, loc));
		freelocale(loc);
		return;
	case 6:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		loc2 = duplocale(loc);
		old = uselocale(loc2);
		r("outer=%d", old == LC_GLOBAL_LOCALE);
		{
			locale_t o2 = uselocale(loc);

			r(" inner=%d", o2 == loc2);
		}
		r(" back=%d", uselocale(old) == loc);
		freelocale(loc2);
		freelocale(loc);
		return;
	case 7:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		old = uselocale(loc);
		r("set=%d", old == LC_GLOBAL_LOCALE);
		r(" g=%d", uselocale(LC_GLOBAL_LOCALE) == loc);
		freelocale(loc);
		return;
	case 8:
		loc = newlocale(LC_CTYPE_MASK, "C", NULL);
		r("A=%d a=%d hi=%d sp=%d", isupper_l('A', loc) != 0,
		    isupper_l('a', loc) != 0, isalpha_l((char)0x80, loc) != 0,
		    isspace_l(' ', loc) != 0);
		r(" dg=%d xd=%d", isdigit_l('7', loc) != 0,
		    isxdigit_l('g', loc) != 0);
		freelocale(loc);
		return;
	case 9:
		n = strfmon(b, sizeof b, "%n|%i|%10.2n", -1234.5, 99.9, 1234.5);
		r("n=%zu b=%s", n, b);
		return;
	case 10: {
		time_t t;

		loc = newlocale(LC_ALL_MASK, "C", NULL);
		snprintf_l(b, sizeof b, loc, "%.2f|%5d", 1.5, 42);
		r("sn=%s", b);
		memset(&tm, 0, sizeof tm);
		tm.tm_year = 100; tm.tm_mon = 0; tm.tm_mday = 2;
		t = timegm(&tm);
		gmtime_r(&t, &tm);
		strftime_l(b, sizeof b, "%Y-%m-%d %j", &tm, loc);
		r(" tf=%s", b);
		freelocale(loc);
		return;
	}
	case 11:
		r("mb=%d mblen=%d", (int)MB_CUR_MAX, mblen("", 0));
		r(" mblen1=%d", mblen("ab", 2));
		return;
	case 12:
		sv = setlocale(LC_ALL, "NOPE");
		r("bad=%s", sv ? sv : "(null)");
		sv = setlocale(LC_ALL, NULL);
		r(" now=%s", sv);
		return;
	default:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		lc = localeconv_l(loc);
		r("dp=[%s] ifd=%d", esc(lc->decimal_point), lc->int_frac_digits);
		r(" code=%s", esc(nl_langinfo_l(CODESET, loc)));
		r(" am=[%s]", esc(nl_langinfo_l(AM_STR, loc)));
		freelocale(loc);
		return;
	}
}

/* ---------------- glob edges ---------------- */

static void
x278_gsetup(void)
{
	mkcase();
	mkdir("dir", 0755);
	mkdir("dir/sub", 0755);
	mkdir(".hid", 0755);
	x261_touch("aaa");
	x261_touch("aab");
	x261_touch("b1");
	x261_touch("b2");
	x261_touch("7");
	x261_touch("a*b");
	x261_touch("axb");
	x261_touch("dir/x");
	x261_touch("dir/sub/y");
	symlink("dir", "lnk");
}

static void
x278_gprint(const char *tag, glob_t *g)
{
	size_t j;

	r("%s[%zu]", tag, g->gl_pathc);
	for (j = 0; j < g->gl_pathc; j++)
		r(" %s", g->gl_pathv[j] ? g->gl_pathv[j] : "(null)");
}

static int
x278_scmp(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

/* NOSORT order is filesystem-dependent: pin the set, sorted. */
static void
x278_gsorted(const char *tag, glob_t *g)
{
	char *v[64];
	size_t j, k = g->gl_pathc < 64 ? g->gl_pathc : 64;

	for (j = 0; j < k; j++)
		v[j] = g->gl_pathv[j];
	qsort(v, k, sizeof v[0], x278_scmp);
	r("%s[%zu]", tag, g->gl_pathc);
	for (j = 0; j < k; j++)
		r(" %s", v[j]);
}

static void
x278_glob18(int i)
{
	glob_t g;
	int rc;

	x278_gsetup();
	memset(&g, 0, sizeof g);
	switch (i) {
	case 0:
		rc = glob("*", 0, NULL, &g);
		r("rc=%d mag=%d", rc, (g.gl_flags & GLOB_MAGCHAR) != 0);
		globfree(&g);
		rc = glob("aaa", 0, NULL, &g);
		r(" lit rc=%d mag=%d", rc, (g.gl_flags & GLOB_MAGCHAR) != 0);
		return;
	case 1:
		rc = glob("{a*,b{1,2}}", GLOB_BRACE, NULL, &g);
		r("rc=%d", rc);
		x278_gprint(" b", &g);
		globfree(&g);
		return;
	case 2:
		rc = glob("nomatch*", GLOB_NOMAGIC, NULL, &g);
		r("rc=%d", rc);
		x278_gprint(" nm", &g);
		globfree(&g);
		rc = glob("b*", GLOB_NOMAGIC, NULL, &g);
		r(" hit rc=%d", rc);
		x278_gprint(" h", &g);
		return;
	case 3:
		rc = glob("a\\*b", GLOB_NOCHECK, NULL, &g);
		r("rc=%d", rc);
		x278_gprint(" nc", &g);
		globfree(&g);
		return;
	case 4:
		rc = glob("a\\*b", GLOB_QUOTE, NULL, &g);
		r("q rc=%d", rc);
		x278_gprint(" q", &g);
		return;
	case 5:
		setenv("HOME", "/c183home", 1);
		rc = glob("~/x", GLOB_TILDE, NULL, &g);
		r("rc=%d n=%d", rc, rc == 0 ? (int)g.gl_pathc : -1);
		if (rc == 0)
			x278_gprint(" t", &g);
		return;
	case 6:
		rc = glob("b1", 0, NULL, &g);
		r("a=%d", rc);
		rc = glob("b2", GLOB_APPEND, NULL, &g);
		r(" b=%d", rc);
		x278_gprint(" app", &g);
		return;
	case 7:
		rc = glob("a\\*b", GLOB_NOESCAPE, NULL, &g);
		r("ne rc=%d", rc);
		x278_gprint(" n", &g);
		globfree(&g);
		rc = glob("a\\*b", 0, NULL, &g);
		r(" esc rc=%d", rc);
		x278_gprint(" e", &g);
		return;
	case 8:
		rc = glob("*[[:digit:]]", 0, NULL, &g);
		r("rc=%d", rc);
		x278_gprint(" d", &g);
		return;
	case 9:
		rc = glob("dir/", 0, NULL, &g);
		r("a rc=%d", rc);
		x278_gprint(" a", &g);
		globfree(&g);
		rc = glob("dir/*/", 0, NULL, &g);
		r(" b rc=%d", rc);
		x278_gprint(" b", &g);
		globfree(&g);
		rc = glob("aaa/", 0, NULL, &g);
		r(" c rc=%d", rc);
		return;
	case 10:
		rc = glob("*", GLOB_MARK, NULL, &g);
		r("rc=%d", rc);
		x278_gprint(" m", &g);
		return;
	case 11:
		rc = glob("b?", GLOB_NOSORT, NULL, &g);
		r("rc=%d", rc);
		x278_gsorted(" ns", &g);
		return;
	case 12:
		rc = glob("", 0, NULL, &g);
		r("empty rc=%d", rc);
		globfree(&g);
		rc = glob(".", 0, NULL, &g);
		r(" dot rc=%d", rc);
		x278_gprint(" d", &g);
		return;
	default:
		rc = glob("literal", GLOB_NOCHECK, NULL, &g);
		r("rc=%d", rc);
		x278_gprint(" l", &g);
		return;
	}
}

/* ---------------- time formatting ---------------- */

static void
x278_tmfill(struct tm *tm, int y, int mo, int d, int h, int mi, int s)
{
	memset(tm, 0, sizeof *tm);
	tm->tm_year = y - 1900;
	tm->tm_mon = mo;
	tm->tm_mday = d;
	tm->tm_hour = h;
	tm->tm_min = mi;
	tm->tm_sec = s;
}

static void
x278_time12(int i)
{
	struct tm tm;
	char b[128];
	time_t t;
	struct timespec ts;
	const char *end;

	switch (i) {
	case 0:
		x278_tmfill(&tm, 2000, 0, 1, 0, 0, 0);
		mktime(&tm);
		strftime(b, sizeof b, "%j|%U|%W|%V|%G", &tm);
		r("%s ", b);
		x278_tmfill(&tm, 2000, 11, 31, 0, 0, 0);
		mktime(&tm);
		strftime(b, sizeof b, "%j|%U|%W|%V|%G", &tm);
		r("%s", b);
		return;
	case 1: {
		static const int ymd[][3] = { { 2021, 0, 1 }, { 2015, 11, 31 },
		    { 2020, 11, 31 }, { 2016, 0, 1 } };
		int j;

		for (j = 0; j < 4; j++) {
			x278_tmfill(&tm, ymd[j][0], ymd[j][1], ymd[j][2],
			    12, 0, 0);
			mktime(&tm);
			strftime(b, sizeof b, "%V/%G/%g/%U/%W/%w/%u", &tm);
			r("%d:%s ", j, b);
		}
		return;
	}
	case 2:
		x278_tmfill(&tm, 2024, 1, 29, 13, 5, 9);
		strftime(b, sizeof b, "%a|%A|%b|%B|%p|%r|%c|%x|%X", &tm);
		r("%s", b);
		return;
	case 3:
		setenv("TZ", "UTC0", 1);
		tzset();
		x278_tmfill(&tm, 2024, 6, 4, 5, 6, 7);
		t = mktime(&tm);
		localtime_r(&t, &tm);
		strftime(b, sizeof b, "%Z|%z|%s", &tm);
		r("utc=%s", b);
		setenv("TZ", "EST5EDT", 1);
		tzset();
		x278_tmfill(&tm, 2024, 0, 15, 12, 0, 0);
		tm.tm_isdst = -1;
		t = mktime(&tm);
		localtime_r(&t, &tm);
		strftime(b, sizeof b, "%Z|%z|%H", &tm);
		r(" est=%s", b);
		x278_tmfill(&tm, 2024, 6, 15, 12, 0, 0);
		tm.tm_isdst = -1;
		t = mktime(&tm);
		localtime_r(&t, &tm);
		strftime(b, sizeof b, "%Z|%z|%H", &tm);
		r(" edt=%s", b);
		setenv("TZ", "UTC0", 1);
		tzset();
		return;
	case 4:
		t = (time_t)-1;
		gmtime_r(&t, &tm);
		strftime(b, sizeof b, "%s|%Y-%m-%d %H:%M:%S", &tm);
		r("m1=%s", b);
		t = 0;
		gmtime_r(&t, &tm);
		strftime(b, sizeof b, "%s|%Y", &tm);
		r(" z=%s", b);
		return;
	case 5:
		memset(&tm, 0, sizeof tm);
		end = strptime("2024-123", "%Y-%j", &tm);
		r("a y=%d j=%d end=%d", tm.tm_year + 1900, tm.tm_yday,
		    end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("2024 10 3", "%Y %U %w", &tm);
		r(" b y=%d d=%d mo=%d end=%d", tm.tm_year + 1900,
		    tm.tm_mday, tm.tm_mon, end ? (int)strlen(end) : -1);
		return;
	case 6:
		memset(&tm, 0, sizeof tm);
		end = strptime("2020-W53-5", "%G-W%V-%u", &tm);
		r("g y=%d mo=%d d=%d end=%d", tm.tm_year + 1900, tm.tm_mon,
		    tm.tm_mday, end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("+0530", "%z", &tm);
		r(" z off=%ld end=%d", (long)tm.tm_gmtoff,
		    end ? (int)strlen(end) : -1);
		return;
	case 7:
		memset(&tm, 0, sizeof tm);
		end = strptime("2024-02-30", "%Y-%m-%d", &tm);
		r("y=%d mo=%d d=%d end=%d", tm.tm_year + 1900, tm.tm_mon,
		    tm.tm_mday, end ? (int)strlen(end) : -1);
		return;
	case 8:
		x278_tmfill(&tm, 2024, 12, 0, -1, -1, -1);
		t = mktime(&tm);
		r("t=%lld y=%d mo=%d d=%d h=%d", (long long)t,
		    tm.tm_year + 1900, tm.tm_mon, tm.tm_mday, tm.tm_hour);
		return;
	case 9:
		x278_tmfill(&tm, 2024, 0, 1, 0, 0, 0);
		t = timegm(&tm);
		r("gm=%lld ", (long long)t);
		x278_tmfill(&tm, 2024, 0, 1, 0, 0, 0);
		r("mk=%lld", (long long)mktime(&tm));
		return;
	case 10:
		t = (time_t)-2208988800LL;
		gmtime_r(&t, &tm);
		r("1900=%d ", tm.tm_year + 1900);
		t = 0;
		localtime_r(&t, &tm);
		r(" epoch y=%d mo=%d d=%d h=%d", tm.tm_year + 1900,
		    tm.tm_mon, tm.tm_mday, tm.tm_hour);
		return;
	case 11:
		r("d=%g,%g", difftime(10, 3), difftime(3, 10));
		memset(&ts, 0, sizeof ts);
		r(" ts=%d", timespec_get(&ts, TIME_UTC));
		r(" ns=%d", ts.tv_nsec >= 0 && ts.tv_nsec < 1000000000);
		r(" clk=%d", clock_gettime(CLOCK_MONOTONIC, &ts));
		r(" mono=%d", ts.tv_sec >= 0 && ts.tv_nsec >= 0);
		return;
	default:
		t = (time_t)-1;
		ctime_r(&t, b);
		r("pre=%s ", esc(b));
		t = (time_t)2147483647;
		ctime_r(&t, b);
		r(" 2038=%s", esc(b));
		x278_tmfill(&tm, 1970, 0, 1, 0, 0, 0);
		asctime_r(&tm, b);
		r(" asc=%s", esc(b));
		return;
	}
}

/* ---------------- ndbm edges ---------------- */

static void
x278_ndbm7(int i)
{
	char path[32];
	DBM *db;
	datum k, v, got;
	struct stat sb;
	char kb[512], vb[8192];
	int x;

	snprintf(path, sizeof path, "n.db");
	if (!mkcase()) { r("no case dir"); return; }
	db = dbm_open(path, O_CREAT | O_RDWR, 0644);
	if (!db) { r("open failed"); return; }
	k.dptr = "k1"; k.dsize = 2;
	switch (i) {
	case 0:
		v.dptr = "val1"; v.dsize = 4;
		x = dbm_store(db, k, v, DBM_INSERT);
		got = dbm_fetch(db, k);
		r("st=%d got=%s size=%d", x,
		    got.dptr ? escb(got.dptr, got.dsize) : "(null)",
		    got.dsize);
		break;
	case 1:
		v.dptr = "a"; v.dsize = 1;
		dbm_store(db, k, v, DBM_INSERT);
		v.dptr = "longer-value"; v.dsize = 12;
		r("rep=%d", dbm_store(db, k, v, DBM_REPLACE));
		got = dbm_fetch(db, k);
		r(" got=%s size=%d",
		    got.dptr ? escb(got.dptr, got.dsize) : "(null)",
		    got.dsize);
		break;
	case 2:
		v.dptr = ""; v.dsize = 0;
		r("st=%d", dbm_store(db, k, v, DBM_INSERT));
		got = dbm_fetch(db, k);
		r(" dptr=%d size=%d", got.dptr != NULL, got.dsize);
		break;
	case 3:
		v.dptr = "x"; v.dsize = 1;
		dbm_store(db, k, v, DBM_INSERT);
		r("del=%d", dbm_delete(db, k));
		got = dbm_fetch(db, k);
		r(" after=%d", got.dptr != NULL);
		r(" twice=%d", dbm_delete(db, k));
		break;
	case 4: {
		int j, sum = 0, n = 0;

		for (j = 0; j < 3; j++) {
			char kk[2] = { (char)('a' + j), 0 };

			k.dptr = kk; k.dsize = 1;
			v.dptr = "v"; v.dsize = 1;
			dbm_store(db, k, v, DBM_INSERT);
		}
		for (k = dbm_firstkey(db); k.dptr;
		    k = dbm_nextkey(db)) {
			n++;
			sum += k.dptr[0];
		}
		r("n=%d sum=%d", n, sum);
		break;
	}
	case 5:
		v.dptr = "x"; v.dsize = 1;
		dbm_store(db, k, v, DBM_INSERT);
		x = dbm_dirfno(db);
		r("fd=%d fstat=%d size=%d", x >= 0,
		    fstat(x, &sb) == 0, (int)(sb.st_size > 0));
		break;
	case 6:
		v.dptr = "persist"; v.dsize = 7;
		dbm_store(db, k, v, DBM_INSERT);
		dbm_close(db);
		db = dbm_open(path, O_RDWR, 0);
		got = dbm_fetch(db, k);
		r("re=%d got=%s", db != NULL,
		    got.dptr ? escb(got.dptr, got.dsize) : "(null)");
		break;
	case 7:
		k.dptr = "a\0b"; k.dsize = 3;
		v.dptr = "v\0w"; v.dsize = 3;
		dbm_store(db, k, v, DBM_INSERT);
		got = dbm_fetch(db, k);
		r("got=%s size=%d",
		    got.dptr ? escb(got.dptr, got.dsize) : "(null)",
		    got.dsize);
		break;
	case 8:
		memset(kb, 'K', sizeof kb);
		memset(vb, 'V', sizeof vb);
		k.dptr = kb; k.dsize = 500;
		v.dptr = vb; v.dsize = 8000;
		r("st=%d", dbm_store(db, k, v, DBM_INSERT));
		got = dbm_fetch(db, k);
		r(" size=%d first=%c last=%c", got.dsize,
		    got.dptr ? got.dptr[0] : '?',
		    got.dptr ? got.dptr[got.dsize - 1] : '?');
		break;
	default:
		v.dptr = "x"; v.dsize = 1;
		dbm_store(db, k, v, DBM_INSERT);
		dbm_close(db);
		db = dbm_open(path, O_RDONLY, 0);
		r("st=%d", dbm_store(db, k, v, DBM_REPLACE));
		r(" err=%d", dbm_error(db));
		break;
	}
	dbm_close(db);
}

/* ---------------- regex edges ---------------- */

static void
x278_regex18(int i)
{
	regex_t re;
	regmatch_t m[8];
	char err[128], text[16];
	int rc, j;

	switch (i) {
	case 0:
		rc = regcomp(&re, "a{2,3}", REG_EXTENDED);
		rc = regexec(&re, "xaab", 1, m, 0);
		r("rc=%d so=%d eo=%d", rc, (int)m[0].rm_so,
		    (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 1:
		regcomp(&re, "\\(ab\\)\\1", 0);
		r("same=%d", regexec(&re, "abab", 0, NULL, 0));
		r(" diff=%d", regexec(&re, "abac", 0, NULL, 0));
		regfree(&re);
		return;
	case 2:
		regcomp(&re, "[[:<:]]cat[[:>:]]", 0);
		r("hit=%d", regexec(&re, "a cat.", 0, NULL, 0));
		r(" miss=%d", regexec(&re, "cats", 0, NULL, 0));
		regfree(&re);
		return;
	case 3:
		regcomp(&re, "ab.", 0);
		memset(text, 0, sizeof text);
		memcpy(text, "xxab\0cd", 7);
		m[0].rm_so = 2;
		m[0].rm_eo = 6;
		rc = regexec(&re, text, 1, m, REG_STARTEND);
		r("rc=%d so=%d eo=%d", rc, (int)m[0].rm_so,
		    (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 4:
		regcomp(&re, "^b", 0);
		r("plain=%d", regexec(&re, "ab", 0, NULL, 0));
		r(" nb=%d", regexec(&re, "ab", 0, NULL, REG_NOTBOL));
		regfree(&re);
		return;
	case 5:
		regcomp(&re, "a$", 0);
		r("plain=%d", regexec(&re, "ab", 0, NULL, 0));
		r(" ne=%d", regexec(&re, "ab", 0, NULL, REG_NOTEOL));
		regfree(&re);
		return;
	case 6:
		regcomp(&re, "b", REG_EXTENDED);
		r("zero=%d", regexec(&re, "abc", 0, NULL, 0));
		m[0].rm_so = m[0].rm_eo = -9;
		r(" n1=%d", regexec(&re, "abc", 1, m, 0));
		r(" so=%d eo=%d", (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 7:
		regcomp(&re, ".", 0);
		r("dot=%d", regexec(&re, "a\nb", 0, NULL, 0));
		regfree(&re);
		regcomp(&re, "^b", 0);
		r(" nl=%d", regexec(&re, "a\nb", 0, NULL, REG_NEWLINE));
		regfree(&re);
		regcomp(&re, "[^a]", 0);
		m[0].rm_so = m[0].rm_eo = 0;
		rc = regexec(&re, "\n", 1, m, REG_NEWLINE);
		r(" cls=%d so=%d", rc, (int)m[0].rm_so);
		regfree(&re);
		return;
	case 8:
		rc = regcomp(&re, "\\(a", 0);
		memset(err, 0, sizeof err);
		regerror(rc, &re, err, sizeof err);
		r("rc=%d eparen=%d err=%s", rc, rc == REG_EPAREN, esc(err));
		return;
	case 9:
		regcomp(&re, "a", 0);
		r("first=%d", regexec(&re, "a", 0, NULL, 0));
		regfree(&re);
		rc = regcomp(&re, "b+", REG_EXTENDED);
		r(" reuse=%d hit=%d", rc, regexec(&re, "ab", 0, NULL, 0));
		regfree(&re);
		return;
	case 10:
		regcomp(&re, "", 0);
		m[0].rm_so = m[0].rm_eo = -1;
		rc = regexec(&re, "abc", 1, m, 0);
		r("rc=%d so=%d eo=%d", rc, (int)m[0].rm_so,
		    (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 11:
		regcomp(&re, "(a|ab)", REG_EXTENDED);
		rc = regexec(&re, "ab", 2, m, 0);
		r("rc=%d g0=%d-%d g1=%d-%d", rc, (int)m[0].rm_so,
		    (int)m[0].rm_eo, (int)m[1].rm_so, (int)m[1].rm_eo);
		regfree(&re);
		return;
	case 12:
		regcomp(&re, "(a(b)(c(d)))", REG_EXTENDED);
		rc = regexec(&re, "abcd", 8, m, 0);
		r("rc=%d", rc);
		for (j = 0; j < 5; j++)
			r(" %d:%d-%d", j, (int)m[j].rm_so,
			    (int)m[j].rm_eo);
		regfree(&re);
		return;
	default:
		regcomp(&re, "[a-z]+", REG_ICASE);
		rc = regexec(&re, "AbC", 1, m, 0);
		if (rc == 0)
			r("rc=%d so=%d eo=%d", rc, (int)m[0].rm_so,
			    (int)m[0].rm_eo);
		else
			r("rc=%d", rc);
		regfree(&re);
		return;
	}
}

/* ---------------- more RTLD_DEFAULT symbol groups ---------------- */

static void
x278_sym4(int i)
{
	static const char *const g0[] = { "getc_unlocked", "putc_unlocked",
	    "getchar_unlocked", "putchar_unlocked", "flockfile",
	    "funlockfile", "ftrylockfile", "fgetln" };
	static const char *const g1[] = { "fgetwc", "fputwc", "getwc", "putwc",
	    "ungetwc", "fgetws", "fputws", "fwide" };
	static const char *const g2[] = { "asprintf", "vasprintf", "dprintf",
	    "vdprintf", "printf_l", "snprintf_l", "vfprintf_l", "vprintf_l" };
	static const char *const g3[] = { "mkstemp", "mkdtemp", "mktemp",
	    "realpath", "getsubopt", "setenv", "unsetenv", "putenv" };
	static const char *const g4[] = { "strftime_l", "strptime", "timegm",
	    "timelocal", "difftime", "clock_gettime", "timespec_get",
	    "tzset" };
	static const char *const g5[] = { "strlcpy", "strlcat", "strnstr",
	    "memmem", "strcasestr", "timingsafe_bcmp", "strmode", "ffsl" };
	static const char *const g6[] = { "qsort_r", "lsearch", "lfind",
	    "insque", "remque", "mergesort", "heapsort", "radixsort" };
	static const char *const g7[] = { "glob", "globfree", "fnmatch",
	    "wordexp", "wordfree", "basename", "dirname", "gmatch" };
	static const char *const g8[] = { "regcomp", "regexec", "regerror",
	    "regfree", "re_comp", "re_exec" };
	static const char *const g9[] = { "posix_spawn", "posix_spawnp",
	    "posix_spawn_file_actions_init",
	    "posix_spawn_file_actions_addopen",
	    "posix_spawn_file_actions_addclose",
	    "posix_spawn_file_actions_adddup2", "posix_spawnattr_init",
	    "posix_spawnattr_setflags" };
	static const char *const g10[] = { "getenv", "setenv", "unsetenv",
	    "putenv", "getopt", "getopt_long", "getopt_long_only",
	    "getsubopt" };
	static const char *const g11[] = { "tmpnam", "tmpfile", "tempnam",
	    "mkstemp", "system", "popen", "pclose", "fork", "vfork" };
	const char *const *v;
	int n;

	switch (i) {
	case 0: v = g0; n = 8; break;
	case 1: v = g1; n = 8; break;
	case 2: v = g2; n = 8; break;
	case 3: v = g3; n = 8; break;
	case 4: v = g4; n = 8; break;
	case 5: v = g5; n = 8; break;
	case 6: v = g6; n = 8; break;
	case 7: v = g7; n = 8; break;
	case 8: v = g8; n = 6; break;
	case 9: v = g9; n = 8; break;
	case 10: v = g10; n = 8; break;
	default: v = g11; n = 9; break;
	}
	x265_symset(v, n);
}

/* ---------------- exec/spawn-adjacent wrappers ---------------- */

static void
x278_spawn6(int i)
{
	char *av[5];
	char *envp[3];
	char buf[64];
	int rc = 0, st = 0, fd[2], k;
	pid_t pid = -1;
	FILE *f;
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	sigset_t sd;

	switch (i) {
	case 0:
		av[0] = "/bin/sh"; av[1] = "-c"; av[2] = "exit 7"; av[3] = NULL;
		rc = posix_spawn(&pid, "/bin/sh", NULL, NULL, av, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("rc=%d ex=%d sig=%d", rc,
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1,
		    WIFSIGNALED(st) ? WTERMSIG(st) : 0);
		return;
	case 1:
		setenv("PATH", "/bin:/usr/bin", 1);
		av[0] = "sh"; av[1] = "-c"; av[2] = "exit 5"; av[3] = NULL;
		rc = posix_spawnp(&pid, "sh", NULL, NULL, av, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("rc=%d ex=%d", rc, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	case 2:
		pipe(fd);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
		posix_spawn_file_actions_addclose(&fa, fd[0]);
		posix_spawn_file_actions_addclose(&fa, fd[1]);
		av[0] = "/bin/sh"; av[1] = "-c"; av[2] = "echo hi"; av[3] = NULL;
		rc = posix_spawn(&pid, "/bin/sh", &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		close(fd[1]);
		memset(buf, 0, sizeof buf);
		k = (int)read(fd[0], buf, sizeof buf - 1);
		close(fd[0]);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("rc=%d n=%d b=%s ex=%d", rc, k, esc(buf),
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	case 3:
		signal(SIGUSR1, SIG_IGN);
		sigemptyset(&sd);
		sigaddset(&sd, SIGUSR1);
		posix_spawnattr_init(&at);
		posix_spawnattr_setsigdefault(&at, &sd);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGDEF);
		av[0] = "/bin/sh"; av[1] = "-c";
		av[2] = "kill -USR1 $$; echo alive"; av[3] = NULL;
		rc = posix_spawn(&pid, "/bin/sh", NULL, &at, av, environ);
		posix_spawnattr_destroy(&at);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("rc=%d sig=%d ex=%d", rc,
		    WIFSIGNALED(st) ? WTERMSIG(st) : 0,
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	case 4:
		envp[0] = "FOO=bar"; envp[1] = "PATH=/bin:/usr/bin"; envp[2] = NULL;
		av[0] = "/bin/sh"; av[1] = "-c"; av[2] = "echo $FOO"; av[3] = NULL;
		pipe(fd);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
		posix_spawn_file_actions_addclose(&fa, fd[0]);
		posix_spawn_file_actions_addclose(&fa, fd[1]);
		rc = posix_spawn(&pid, "/bin/sh", &fa, NULL, av, envp);
		posix_spawn_file_actions_destroy(&fa);
		close(fd[1]);
		memset(buf, 0, sizeof buf);
		k = (int)read(fd[0], buf, sizeof buf - 1);
		close(fd[0]);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("rc=%d b=%s", rc, esc(buf));
		return;
	case 5:
		av[0] = "nope278"; av[1] = NULL;
		rc = posix_spawn(&pid, "nope278", NULL, NULL, av, environ);
		r("rc=%d enoent=%d", rc, rc == ENOENT);
		return;
	case 6:
		st = system("exit 3");
		r("ex=%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	case 7:
		f = popen("echo hi", "r");
		if (!f) { r("popen failed"); return; }
		memset(buf, 0, sizeof buf);
		fgets(buf, sizeof buf, f);
		st = pclose(f);
		r("b=%s ex=%d", esc(buf), WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	case 8:
		f = popen("cat", "w");
		if (!f) { r("popen failed"); return; }
		k = fputs("abc", f);
		st = pclose(f);
		r("put=%d ex=%d", k >= 0, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	default:
		pipe(fd);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
		posix_spawn_file_actions_addclose(&fa, fd[0]);
		posix_spawn_file_actions_addclose(&fa, fd[1]);
		av[0] = "/bin/sh"; av[1] = "-c"; av[2] = "printf xyz"; av[3] = NULL;
		rc = posix_spawn(&pid, "/bin/sh", &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		close(fd[1]);
		memset(buf, 0, sizeof buf);
		k = (int)read(fd[0], buf, sizeof buf - 1);
		close(fd[0]);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("rc=%d b=%s", rc, esc(buf));
		return;
	}
}

/* ---------------- registration ---------------- */

static void
c278_register(void)
{
	int i;

	c271_register();
	for (i = 0; i < 14; i++)
		addf("printf15", i, x278_printf15);
	for (i = 0; i < 14; i++)
		addf("scanf12", i, x278_scanf12);
	for (i = 0; i < 14; i++)
		addf("stdlib20", i, x278_stdlib20);
	for (i = 0; i < 14; i++)
		addf("env9", i, x278_env9);
	for (i = 0; i < 14; i++)
		addf("wchar12", i, x278_wchar12);
	for (i = 0; i < 14; i++)
		addf("locale18", i, x278_locale18);
	for (i = 0; i < 14; i++)
		addf("glob18", i, x278_glob18);
	for (i = 0; i < 13; i++)
		addf("time12", i, x278_time12);
	for (i = 0; i < 10; i++)
		addf("ndbm7", i, x278_ndbm7);
	for (i = 0; i < 14; i++)
		addf("regex18", i, x278_regex18);
	for (i = 0; i < 12; i++)
		addf("sym4", i, x278_sym4);
	for (i = 0; i < 10; i++)
		addf("spawn6", i, x278_spawn6);
}

/* ---------------- main ---------------- */

/* Cases whose host value depends on the clock of the run. */
static int
c278_clock_case(const char *name)
{
	static const char *const names[] = {
		"time3.4", "time5.10", "time6.9", "time9.7", "time9.8",
		"time12.11"
	};
	size_t j;

	for (j = 0; j < sizeof names / sizeof names[0]; j++)
		if (strcmp(name, names[j]) == 0)
			return 1;
	return 0;
}

static int
c278_clock_off(long long *rt, long long *mono)
{
	struct timespec ts;

	*rt = -1;
	*mono = -1;
	if (clock_gettime(CLOCK_REALTIME, &ts) == 0)
		*rt = (long long)ts.tv_sec;
	if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
		*mono = (long long)ts.tv_sec;
	return *rt < 1600000000 || *mono < 0;
}

int
main(int argc, char **argv)
{
	int i, check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, diffs = 0, skipped = 0;
	long long clk_rt = -1, clk_mono = -1;
	int clk_off;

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
		fprintf(stderr, "C278: cannot create work dir\n");
		return 2;
	}
	c278_register();

	if (!check) {
		const char *only = getenv("C278_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c278.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C278: cannot open golden %s\n", argv[2]);
			rmrf(c183_wd);
			return 2;
		}
		clk_off = c278_clock_off(&clk_rt, &clk_mono);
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

				snprintf(key, sizeof key, "c278.%s",
				    c183_cases[j].name);
				if (strcmp(key, line) != 0)
					continue;
				found = 1;
				if (strncmp(host, "CRASH", 5) == 0) {
					skipped++;
					break;
				}
				if (clk_off &&
				    c278_clock_case(c183_cases[j].name)) {
					skipped++;
					printf("C278-SKIP %s host=%s guest=SKIP clock=%lld mono=%lld\n",
					    c183_cases[j].name, host, clk_rt,
					    clk_mono);
					break;
				}
				run_case(&c183_cases[j], out, sizeof out);
				if (strncmp(out, "SKIP", 4) == 0) {
					skipped++;
					printf("C278-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C278-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C278-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C278-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
