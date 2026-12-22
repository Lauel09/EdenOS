/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C292: libsystem_c breadth 25.  Extends C285 with fresh corners in the
 * remaining libsystem_c families.  The C285 corpus is included unchanged
 * (C292-build.sh generates a copy with its main renamed) and its families
 * are registered first.  Usage as C230: no args prints c292.<case>=<value>
 * lines for the libc it is linked against; "--check <golden>" compares them.
 */
#include <dlfcn.h>
#include <monetary.h>
#include "C285-survey-inc.c"

/* ---------------- printf matrix ---------------- */

static void
x292_printf17(int i)
{
	char b[512];
	int c, n = -1;
	short hn = -1;
	signed char hhn = -1;

	switch (i) {
	case 0:
		c = snprintf(b, sizeof b, "%2$s|%1$d|%3$*4$d|%4$-*3$d", 7, "x",
		    5, 3);
		r("rc=%d b=%s", c, b);
		return;
	case 1:
		c = snprintf(b, sizeof b, "%2$d%1$n%3$s", &n, 42, "!");
		r("rc=%d b=%s n=%d", c, b, n);
		c = snprintf(b, sizeof b, "%1$hhn%2$hn", &hhn, &hn);
		r(" rc=%d b=%s hhn=%d hn=%d", c, b, hhn, hn);
		return;
	case 2:
		c = snprintf(b, sizeof b, "[%*.*f][%*d][%-*s][%.*f]", 8, 2,
		    3.14159, -4, 7, 6, "ab", -1, 2.5);
		r("rc=%d b=%s", c, b);
		return;
	case 3:
		c = snprintf(b, sizeof b, "%Lf|%.3Le|%Lg|%#.0Lf", 1.5L,
		    12345.678L, 0.0001L, 2.0L);
		r("rc=%d b=%s", c, b);
		return;
	case 4:
		c = snprintf(b, sizeof b, "%.2a|%.0a|%#.0a|%.13a|%a|%A",
		    1.0, 1.5, 2.0, 0.1, -0.0, (double)INFINITY);
		r("rc=%d b=%s", c, b);
		return;
	case 5:
		c = snprintf(b, sizeof b, "[%5c][%-5c][%3lc][%-3lc]", 'A', 'B',
		    (wint_t)L'Z', (wint_t)0x7a);
		r("rc=%d b=%s", c, b);
		c = snprintf(b, sizeof b, "%c%c", 0, 'x');
		r(" nul rc=%d b1=%d", c, b[1]);
		return;
	default:
		c = snprintf(b, sizeof b, "%2$.3s|%1$10.2s", "abcdef", "xy");
		r("rc=%d b=%s", c, b);
		c = snprintf(b, sizeof b, "%.*s|%*s", 3, "truncate", 4, "");
		r(" rc=%d b=%s", c, b);
		return;
	}
}

/* ---------------- scanf matrix ---------------- */

static void
x292_scanf14(int i)
{
	int a = 0, b = 0, c = 0, rc, n1 = -1, n2 = -1;
	unsigned int u = 0;
	signed char hh = 0;
	short h = 0;
	long l = 0;
	size_t z = 0;
	ptrdiff_t t = 0;
	char s1[16] = "";

	switch (i) {
	case 0:
		rc = sscanf("10 20", "%2$d %1$d", &a, &b);
		r("rc=%d a=%d b=%d", rc, a, b);
		return;
	case 1:
		rc = sscanf("bcd", "%[a-c]", s1);
		r("a rc=%d s=%s", rc, s1);
		rc = sscanf("x]y", "%[^]]", s1);
		r(" b rc=%d s=%s", rc, s1);
		rc = sscanf("]ab", "%[]ab]", s1);
		r(" c rc=%d s=%s", rc, s1);
		rc = sscanf("1-2x", "%[0-9-]", s1);
		r(" d rc=%d s=%s", rc, s1);
		rc = sscanf("ab", "%[^0-9]", s1);
		r(" e rc=%d s=%s", rc, s1);
		return;
	case 2:
		rc = sscanf("0x1f 010 -0X10", "%i %i %i", &a, &b, &c);
		r("i rc=%d %d %d %d", rc, a, b, c);
		rc = sscanf("777", "%o", &u);
		r(" o rc=%d %u", rc, u);
		rc = sscanf("-ff", "%x", &u);
		r(" x rc=%d %u", rc, u);
		rc = sscanf("-1", "%u", &u);
		r(" u rc=%d %u", rc, u);
		return;
	case 3:
		rc = sscanf("-129 70000 -5 12 7", "%hhd %hd %ld %zu %td",
		    &hh, &h, &l, &z, &t);
		r("rc=%d hh=%d h=%d l=%ld z=%zu t=%td", rc, hh, h, l, z, t);
		return;
	case 4: {
		wchar_t wc = 0, ws[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };

		rc = sscanf("A bc", "%lc %ls", &wc, ws);
		r("rc=%d wc=%x ws=%x,%x", rc, (unsigned)wc,
		    (unsigned)ws[0], (unsigned)ws[1]);
		wc = 0;
		ws[0] = 0;
		rc = swscanf(L"Z pl", L"%lc %l[ab]", &wc, ws);
		r(" sw rc=%d wc=%x ws=%x", rc, (unsigned)wc,
		    (unsigned)ws[0]);
		return;
	}
	case 5:
		rc = sscanf("12 abc", "%*d%n%*s%n", &n1, &n2);
		r("rc=%d n1=%d n2=%d", rc, n1, n2);
		return;
	case 6:
		rc = sscanf("x5", "x%d", &a);
		r("a rc=%d a=%d", rc, a);
		rc = sscanf("", "%d", &a);
		r(" b rc=%d", rc);
		rc = sscanf(" 5", " %d", &a);
		r(" c rc=%d a=%d", rc, a);
		rc = sscanf("5x", "%d%%", &a);
		r(" d rc=%d a=%d", rc, a);
		rc = sscanf("5%", "%d%%", &a);
		r(" e rc=%d a=%d", rc, a);
		rc = sscanf("a b", "a b%d", &a);
		r(" f rc=%d", rc);
		return;
	default: {
		float f = 0;
		double d = 0, hx = 0;
		long double ld = 0;

		rc = sscanf("1.5 2.25 3.125 0x1.8p1", "%f %lf %Lf %la",
		    &f, &d, &ld, &hx);
		r("rc=%d f=%.9g d=%.17g ld=%.9Lg hx=%.17g", rc, (double)f,
		    d, ld, hx);
		rc = sscanf("inf nan", "%lf %lf", &d, &hx);
		r(" b rc=%d inf=%d nan=%d", rc, isinf(d), isnan(hx));
		return;
	}
	}
}

/* ---------------- stdlib conversions, sort and search ---------------- */

static int
x292_cmpi(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return x < y ? -1 : x > y ? 1 : 0;
}

static int x292_r_calls;

static int
x292_cmp_r(void *th, const void *a, const void *b)
{
	int m = *(const int *)th;
	int x = *(const int *)a, y = *(const int *)b;

	x292_r_calls++;
	return (x < y ? -1 : x > y) * m;
}

static void
x292_stdlib22(int i)
{
	char *e;
	int j;

	switch (i) {
	case 0: {
		int v[8] = { 5, 1, 4, 2, 7, 0, 3, 6 };
		int m = -1;

		x292_r_calls = 0;
		qsort_r(v, 8, sizeof v[0], &m, x292_cmp_r);
		for (j = 0; j < 8; j++)
			r("%d", v[j]);
		r(" calls=%d", x292_r_calls > 0);
		return;
	}
	case 1: {
		int one[1] = { 10 };
		int eq[5] = { 2, 2, 2, 2, 2 };
		int key = 9;
		int *p;

		p = bsearch(&key, one, 1, sizeof one[0], x292_cmpi);
		r("lo=%d ", p ? *p : -1);
		key = 11;
		p = bsearch(&key, one, 1, sizeof one[0], x292_cmpi);
		r(" hi=%d ", p ? *p : -1);
		key = 10;
		p = bsearch(&key, one, 1, sizeof one[0], x292_cmpi);
		r(" eq=%d ", p ? *p : -1);
		key = 2;
		p = bsearch(&key, eq, 5, sizeof eq[0], x292_cmpi);
		r(" dup=%d ", p ? *p : -1);
		p = bsearch(&key, one, 0, sizeof one[0], x292_cmpi);
		r(" zero=%d", p == NULL);
		return;
	}
	case 2: {
		static const char *const v[] = { "nan(123)", "-nan",
		    "infinity", "-INF", "0x1.fffffffffffffp1023", "0x1p-1074",
		    "1e309", "1e-400", "0x1p-1080", "  +.5e1x" };
		double d;

		for (j = 0; j < 10; j++) {
			errno = 0;
			d = strtod(v[j], &e);
			r("%d:", j);
			if (isnan(d))
				r("nan/%d", signbit(d) != 0);
			else
				r("%.17g", d);
			r("/%d/%d ", errno, (int)(e - v[j]));
		}
		return;
	}
	case 3: {
		static const char *const v[] = {
		    "9223372036854775807", "9223372036854775808",
		    "-9223372036854775808", "-9223372036854775809",
		    "0xffffffffffffffff", "  -0x10" };
		long long ll;
		unsigned long long ull;

		for (j = 0; j < 6; j++) {
			errno = 0;
			ll = strtoll(v[j], &e, 0);
			r("%d:%lld/%d/%d ", j, ll, errno, (int)(e - v[j]));
		}
		errno = 0;
		ull = strtoull("-1", &e, 10);
		r(" u=%llu/%d", ull, errno);
		return;
	}
	case 4: {
		intmax_t im;
		uintmax_t um;

		errno = 0;
		im = strtoimax("0x7fffffffffffffff", &e, 16);
		r("im=%jd/%d ", im, errno);
		errno = 0;
		um = strtoumax("18446744073709551616", &e, 10);
		r(" um=%ju/%d ", um, errno);
		r(" atoi=%d atol=%ld atoll=%lld", atoi("  -12x"),
		    atol("999999999999"), atoll("-42"));
		r(" atof=%d", atof("1e500") > 1e308);
		return;
	}
	case 5: {
		char buf[PATH_MAX];
		char *p;

		errno = 0;
		p = realpath("/etc/../etc/./passwd", buf);
		r("a=%s e=%d", p ? p : "(null)", errno);
		errno = 0;
		p = realpath("/", buf);
		r(" b=%s e=%d", p ? p : "(null)", errno);
		errno = 0;
		p = realpath("/nonexistent-c292", NULL);
		r(" c null=%d e=%d", p == NULL, errno);
		free(p);
		errno = 0;
		p = realpath("/etc/passwd/..", buf);
		r(" d null=%d e=%d", p == NULL, errno);
		return;
	}
	default: {
		int v[9] = { 4, 1, 8, 2, 7, 0, 5, 3, 6 };

		mergesort(v, 9, sizeof v[0], x292_cmpi);
		for (j = 0; j < 9; j++)
			r("%d", v[j]);
		heapsort(v, 9, sizeof v[0], x292_cmpi);
		r(" h=");
		for (j = 0; j < 9; j++)
			r("%d", v[j]);
		return;
	}
	}
}

/* ---------------- environment, getopt ---------------- */

static struct option x292_lo[] = {
	{ "alpha", required_argument, NULL, 'a' },
	{ "alpine", no_argument, NULL, 'p' },
	{ "beta", optional_argument, NULL, 'b' },
	{ "gamma", no_argument, NULL, 'g' },
	{ NULL, 0, NULL, 0 }
};

static void
x292_env11(int i)
{
	int c;

	switch (i) {
	case 0: {
		char *av[] = { "p", "--alpha=1", "--alpine", "--beta",
		    "--beta=2", "--gamma", "x", "-a", "3", NULL };
		int ac = 9;

		optind = 1;
		opterr = 0;
		while ((c = getopt_long(ac, av, "a:b::g", x292_lo,
		    NULL)) != -1)
			r("%c:%s:%d ", c, optarg ? optarg : "-", optind);
		r("end=%d", optind);
		return;
	}
	case 1: {
		char *av[] = { "p", "--al", "--alp", "--alph", "--alpi",
		    "--b", NULL };
		int ac = 6;

		optind = 1;
		opterr = 0;
		while ((c = getopt_long(ac, av, "a:b::g", x292_lo,
		    NULL)) != -1)
			r("%c:%d:%d ", c, optopt, optind);
		r("end=%d", optind);
		return;
	}
	case 2: {
		char *av[] = { "p", "--beta", "--beta=42", "-b42", "-b", NULL };
		int ac = 5;

		optind = 1;
		opterr = 0;
		while ((c = getopt_long(ac, av, "b::", x292_lo, NULL)) != -1)
			r("%c:%s:%d ", c, optarg ? optarg : "-", optind);
		return;
	}
	case 3: {
		char *av[] = { "p", "-x", "-a", NULL };
		int ac = 3;

		optind = 1;
		opterr = 0;
		while ((c = getopt_long(ac, av, ":a:", NULL, NULL)) != -1)
			r("%c:o=%c:a=%s:i=%d ", c, optopt,
			    optarg ? optarg : "-", optind);
		optind = 1;
		while ((c = getopt_long(ac, av, "a:", NULL, NULL)) != -1)
			r("b%c:o=%c ", c, optopt);
		return;
	}
	case 4: {
		char *av[] = { "p", "-a", "1", "-b", NULL };
		int ac = 4;

		optind = 1;
		c = getopt(ac, av, "a:b:");
		r("1:%c:%s:%d ", c, optarg ? optarg : "-", optind);
		optind = 0;
		c = getopt(ac, av, "a:b:");
		r("0:%d:%d", c, optind);
		return;
	}
	case 5: {
		char *tok = strdup("a=1,b,c=2,d=");
		char *s = tok;
		char *val;
		char *const opts[] = { "a", "b", "c", "d", NULL };
		int k;

		while ((k = getsubopt(&s, opts, &val)) != -1)
			r("%d:%s ", k, val ? val : "(null)");
		free(tok);
		return;
	}
	default:
		errno = 0;
		r("s0=%d ", setenv("C292A", "one", 1));
		r("g1=%s ", getenv("C292A"));
		r("s1=%d ", setenv("C292A", "two", 0));
		r("g2=%s ", getenv("C292A"));
		r("u0=%d ", unsetenv("C292A"));
		r("u1=%d ", unsetenv("C292A"));
		r("g3=%s ", getenv("C292A") ? getenv("C292A") : "(null)");
		errno = 0;
		r("bad=%d e=%d ", setenv("A=B", "x", 1), errno);
		r("empty=%d", getenv("") != NULL);
		return;
	}
}

/* ---------------- tmp files ---------------- */

static void
x292_tmpfile10(int i)
{
	char t[PATH_MAX];
	char b[128];
	struct stat st;
	FILE *f;
	char *p;
	int fd, n;

	switch (i) {
	case 0:
		snprintf(t, sizeof t, "%s/c292a.XXXXXX", c183_wd);
		errno = 0;
		fd = mkstemp(t);
		n = (int)strlen(t);
		r("fd=%d e=%d n=%d pre=%d x=%d ", fd >= 0, errno,
		    n == (int)(strlen(c183_wd) + 13),
		    strncmp(t, c183_wd, strlen(c183_wd)) == 0,
		    strcmp(t + n - 6, "XXXXXX") != 0);
		if (fd >= 0) {
			fstat(fd, &st);
			r("reg=%d size=%lld mode=%o ", S_ISREG(st.st_mode),
			    (long long)st.st_size, st.st_mode & 07777);
			r("wr=%d ", (int)write(fd, "abc", 3));
			close(fd);
			fd = open(t, O_RDONLY);
			memset(b, 0, sizeof b);
			r("rd=%d b=%s", (int)read(fd, b, sizeof b), b);
			close(fd);
			unlink(t);
		}
		return;
	case 1:
		snprintf(t, sizeof t, "%s/c292b.XXXXXX.txt", c183_wd);
		fd = mkstemps(t, 4);
		r("fd=%d suf=%d ", fd >= 0,
		    strcmp(t + strlen(t) - 4, ".txt") == 0);
		if (fd >= 0) {
			close(fd);
			unlink(t);
		}
		snprintf(t, sizeof t, "%s/c292d.XXXXXX", c183_wd);
		p = mkdtemp(t);
		r(" dir=%d st=%d ", p != NULL && strcmp(p, t) == 0,
		    p && stat(t, &st) == 0 && S_ISDIR(st.st_mode));
		rmdir(t);
		return;
	case 2:
		snprintf(t, sizeof t, "%s/c292m.XXXXXX", c183_wd);
		p = mktemp(t);
		r("p=%d pre=%d x=%d ex=%d ", p != NULL,
		    strncmp(t, c183_wd, strlen(c183_wd)) == 0,
		    strcmp(t + strlen(t) - 6, "XXXXXX") != 0,
		    access(t, F_OK) == 0);
		t[0] = 'a'; t[1] = 'b'; t[2] = 0;
		p = mktemp(t);
		r("short=[%s] len=%zu", p ? p : "(null)", p ? strlen(p) : 0);
		return;
	case 3:
		setenv("TMPDIR", c183_wd, 1);
		f = tmpfile();
		r("f=%d ", f != NULL);
		if (f) {
			fd = fileno(f);
			fstat(fd, &st);
			r("fd=%d reg=%d ", fd >= 0, S_ISREG(st.st_mode));
			r("w=%zu ", fwrite("xyz", 1, 3, f));
			fflush(f);
			rewind(f);
			memset(b, 0, sizeof b);
			r("rd=%zu b=%s eof=%d", fread(b, 1, sizeof b, f), b,
			    feof(f) != 0);
			fclose(f);
		}
		return;
	case 4: {
		char big[L_tmpnam];

		setenv("TMPDIR", c183_wd, 1);
		if (access("/var/tmp", W_OK) != 0) {
			r("SKIP no /var/tmp");
			return;
		}
		memset(big, 0, sizeof big);
		p = tmpnam(big);
		r("same=%d abs=%d len=%d base=%d ", p == big,
		    p != NULL && p[0] == '/', p ? (int)strlen(p) : -1,
		    p && strncmp(strrchr(p, '/') + 1, "tmp.", 4) == 0);
		p = tmpnam(NULL);
		r("null=%d abs=%d", p != NULL, p && p[0] == '/');
		return;
	}
	case 5: {
		char t2[PATH_MAX];
		char *q;

		setenv("TMPDIR", c183_wd, 1);
		p = tempnam(c183_wd, "pfx");
		q = p ? strrchr(p, '/') : NULL;
		r("a pre=%d base=%d ex=%d ", p != NULL &&
		    strncmp(p, c183_wd, strlen(c183_wd)) == 0,
		    q && strncmp(q + 1, "pfx", 3) == 0,
		    p && access(p, F_OK) != 0);
		free(p);
		snprintf(t2, sizeof t2, "%s/nodir-c292", c183_wd);
		p = tempnam(t2, "q");
		q = p ? strrchr(p, '/') : NULL;
		r("b tmp=%d pre=%d ex=%d", p != NULL &&
		    (strncmp(p, c183_wd, strlen(c183_wd)) == 0 ||
		     strncmp(p, "/var/tmp/", 9) == 0 ||
		     strncmp(p, "/tmp/", 5) == 0),
		    q && q[1] == 'q', p && access(p, F_OK) != 0);
		free(p);
		return;
	}
	default: {
		char t1[PATH_MAX];
		char t2[PATH_MAX];

		snprintf(t, sizeof t, "%s/short", c183_wd);
		errno = 0;
		fd = mkstemp(t);
		r("a fd=%d e=%d ", fd == -1, errno);
		if (fd >= 0) {
			close(fd);
			unlink(t);
		}
		snprintf(t, sizeof t, "%s/nox", c183_wd);
		errno = 0;
		p = mkdtemp(t);
		r("b p=%d e=%d ", p != NULL, errno);
		snprintf(t1, sizeof t1, "%s/u1.XXXXXX", c183_wd);
		snprintf(t2, sizeof t2, "%s/u2.XXXXXX", c183_wd);
		fd = mkstemp(t1);
		if (fd >= 0)
			close(fd);
		fd = mkstemp(t2);
		if (fd >= 0)
			close(fd);
		r("uniq=%d both=%d", strcmp(t1, t2) != 0,
		    access(t1, F_OK) == 0 && access(t2, F_OK) == 0);
		unlink(t1);
		unlink(t2);
		return;
	}
	}
}

/* ---------------- multibyte state ---------------- */

static void
x292_wchar14(int i)
{
	mbstate_t st;
	wchar_t wc;
	wchar_t w[8];
	char b[64];
	const char *s;
	size_t n;

	switch (i) {
	case 0:
		memset(&st, 0, sizeof st);
		r("init=%d ", mbsinit(&st));
		wc = 0;
		n = mbrtowc(&wc, "abc", 3, &st);
		r("a=%zu/%x/%d ", n, (unsigned)wc, mbsinit(&st));
		errno = 0;
		n = mbrtowc(&wc, "\xc3", 1, &st);
		r("hi=%zu e=%d", n, errno);
		return;
	case 1:
		memset(&st, 0, sizeof st);
		wc = 0x111;
		n = mbrtowc(&wc, "", 1, &st);
		r("nul=%zu/%x/%d ", n, (unsigned)wc, mbsinit(&st));
		r(" len=%zu mblen=%d", mbrlen("", 1, &st), mblen("", 0));
		return;
	case 2:
		memset(&st, 0, sizeof st);
		n = wcrtomb(b, L'A', &st);
		r("A=%zu/%x ", n, (unsigned char)b[0]);
		n = wcrtomb(b, L'\0', &st);
		r(" z=%zu/%d ", n, (int)b[0]);
		errno = 0;
		n = wcrtomb(b, (wchar_t)0x100, &st);
		r(" hi=%zu e=%d", n, errno);
		return;
	case 3: {
		const char *cs = "abc";
		const wchar_t *ws = L"xyz";

		memset(w, 0x5a, sizeof w);
		n = mbsrtowcs(w, &cs, 6, NULL);
		r("n=%zu s=%d w=%x,%x,%x ", n, cs ? (int)strlen(cs) : -1,
		    (unsigned)w[0], (unsigned)w[1], (unsigned)w[2]);
		cs = "abc";
		n = mbsrtowcs(NULL, &cs, 0, NULL);
		r(" null=%zu ", n);
		memset(b, 0, sizeof b);
		n = wcsrtombs(b, &ws, sizeof b, NULL);
		r(" out=%zu ws=%d b=%s", n, ws ? (int)wcslen(ws) : -1, b);
		return;
	}
	case 4: {
		const char *u = setlocale(LC_CTYPE, "en_US.UTF-8");

		if (!u) {
			r("SKIP no en_US.UTF-8");
			return;
		}
		memset(&st, 0, sizeof st);
		n = mbrtowc(&wc, "\xc3\xa9", 1, &st);
		r("p1=%zu st=%d ", n, mbsinit(&st));
		n = mbrtowc(&wc, "\xa9", 1, &st);
		r("p2=%zu wc=%x st=%d ", n, (unsigned)wc, mbsinit(&st));
		s = "\xc3\xa9z";
		n = mbsnrtowcs(w, &s, 2, 8, NULL);
		r(" lim=%zu s=%d w=%x ", n, s ? (int)strlen(s) : -1,
		    n > 0 ? (unsigned)w[0] : 0);
		setlocale(LC_CTYPE, "C");
		return;
	}
	case 5: {
		const wchar_t *ws = L"0x1f";
		const wchar_t *we;
		long double ld;
		long long ll;

		r("l=%ld/%d ", wcstol(ws, (wchar_t **)&we, 0),
		    (int)(we - ws));
		ws = L"1.5x";
		ld = wcstod(ws, (wchar_t **)&we);
		r(" d=%.1Lf/%d ", ld, (int)(we - ws));
		ws = L"9223372036854775808";
		errno = 0;
		ll = wcstoll(ws, (wchar_t **)&we, 10);
		r(" ovf=%lld/%d/%d", ll, errno, (int)(we - ws));
		return;
	}
	default: {
		wchar_t wb[64];
		FILE *f = fmemopen(b, sizeof b, "w+");

		n = swprintf(wb, 64, L"%ls|%.2ls|%lc|%5lc", L"abc", L"xyz",
		    (wint_t)L'Q', (wint_t)L'R');
		r("a=%zu/%ls ", n, wb);
		n = swprintf(wb, 8, L"%d%s", 123, L"456789");
		r(" trunc=%zu ", n);
		if (f) {
			r("wide=%d ", fwide(f, 1));
			r(" again=%d ", fwide(f, -1));
			fclose(f);
		}
		return;
	}
	}
}

/* ---------------- locale and collation ---------------- */

static void
x292_locale20(int i)
{
	struct lconv *lc;
	locale_t loc, d;
	char b[256];
	char *e;
	size_t n;
	int j;

	switch (i) {
	case 0:
		lc = localeconv();
		r("dp=%s ts=%s g0=%d ", esc(lc->decimal_point),
		    esc(lc->thousands_sep), (int)lc->grouping[0]);
		r("mdp=%s mts=%s mg0=%d ", esc(lc->mon_decimal_point),
		    esc(lc->mon_thousands_sep), (int)lc->mon_grouping[0]);
		r("ics=%s cs=%s ps=%s ns=%s ", esc(lc->int_curr_symbol),
		    esc(lc->currency_symbol), esc(lc->positive_sign),
		    esc(lc->negative_sign));
		r("ifd=%d fd=%d ipcs=%d ips=%d inpcs=%d inps=%d ",
		    lc->int_frac_digits, lc->frac_digits, lc->int_p_cs_precedes,
		    lc->int_p_sep_by_space, lc->int_n_cs_precedes,
		    lc->int_n_sep_by_space);
		r("pcs=%d pss=%d ncs=%d nss=%d psn=%d nsn=%d",
		    lc->p_cs_precedes, lc->p_sep_by_space, lc->n_cs_precedes,
		    lc->n_sep_by_space, lc->p_sign_posn, lc->n_sign_posn);
		return;
	case 1: {
		static const int items[] = {
			CODESET, D_T_FMT, D_FMT, T_FMT, T_FMT_AMPM, AM_STR,
			PM_STR, DAY_1, DAY_7, ABDAY_1, MON_1, MON_12, ABMON_1,
			RADIXCHAR, THOUSEP, CRNCYSTR, YESEXPR, NOEXPR, ERA,
			ERA_D_T_FMT, ALT_DIGITS
		};

		for (j = 0; j < (int)(sizeof items / sizeof items[0]); j++)
			r("%d:%s ", j, esc(nl_langinfo((nl_item)items[j])));
		return;
	}
	case 2:
		r("all=%s ", setlocale(LC_ALL, NULL));
		r("c=%s ", setlocale(LC_ALL, "C"));
		r("posix=%s ", setlocale(LC_ALL, "POSIX"));
		r("bad=%d ", setlocale(LC_ALL, "xx_YY.NOPE") != NULL);
		setenv("LANG", "C", 1);
		r("empty=%s ", setlocale(LC_ALL, ""));
		setlocale(LC_ALL, "C");
		unsetenv("LANG");
		return;
	case 3:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		r("loc=%d ", loc != NULL);
		if (!loc)
			return;
		r("q=%s ", querylocale(LC_CTYPE_MASK, loc));
		r("old=%d ", uselocale(loc) == LC_GLOBAL_LOCALE);
		r("cur=%d ", uselocale(NULL) == loc);
		r("global=%d ", uselocale(LC_GLOBAL_LOCALE) == loc);
		freelocale(loc);
		return;
	case 4:
		d = duplocale(LC_GLOBAL_LOCALE);
		r("dup=%d q=%s ", d != NULL,
		    d ? querylocale(LC_CTYPE_MASK, d) : "-");
		if (d)
			freelocale(d);
		errno = 0;
		r("bad=%d e=%d ", newlocale(0, "C", NULL) == NULL, errno);
		loc = newlocale(LC_CTYPE_MASK, "C", NULL);
		d = newlocale(LC_TIME_MASK, "C", loc);
		r("comb=%d qc=%s qt=%s ", d != NULL,
		    d ? querylocale(LC_CTYPE_MASK, d) : "-",
		    d ? querylocale(LC_TIME_MASK, d) : "-");
		if (d)
			freelocale(d);
		return;
	case 5: {
		char x1[32], x2[32];
		wchar_t wx[32];

		r("ab=%d ba=%d aa=%d ", strcoll("a", "b") < 0,
		    strcoll("b", "a") > 0, strcoll("a", "a") == 0);
		strxfrm(x1, "abc", sizeof x1);
		strxfrm(x2, "abd", sizeof x2);
		r(" xf=%d eq=%d ", strcmp(x1, x2) < 0, strcmp(x1, x1) == 0);
		r(" wc=%d ", wcscoll(L"a", L"b") < 0);
		n = wcsxfrm(wx, L"a", 32);
		r(" wxf=%zu/%d", n, wcscmp(wx, L"a") == 0);
		return;
	}
	default: {
		char mb[64];
		ssize_t sn;

		loc = newlocale(LC_ALL_MASK, "C", NULL);
		if (!loc) {
			r("no locale");
			return;
		}
		r("is=%d %d ", isalpha_l('a', loc) != 0,
		    isdigit_l('a', loc) != 0);
		r("to=%d ", tolower_l('A', loc));
		r("sd=%.1f ", strtod_l("1.5x", &e, loc));
		r("sl=%ld ", strtol_l("0x10", &e, 0, loc));
		r("nl=%s ", esc(nl_langinfo_l(RADIXCHAR, loc)));
		sn = strfmon_l(mb, sizeof mb, loc, "%n", 12.5);
		r(" fmn=%d/%s ", (int)sn, esc(mb));
		sn = strfmon_l(mb, sizeof mb, loc, "%i", -3.0);
		r(" fmi=%d/%s", (int)sn, esc(mb));
		freelocale(loc);
		return;
	}
	}
}

/* ---------------- glob ---------------- */

static void
x292_mkfile(const char *p, const char *data)
{
	FILE *f = fopen(p, "w");

	if (f) {
		fputs(data, f);
		fclose(f);
	}
}

static void
x292_globtree(void)
{
	rmrf("g292");
	mkdir("g292", 0755);
	mkdir("g292/a", 0755);
	mkdir("g292/a/b", 0755);
	mkdir("g292/a/c", 0755);
	mkdir("g292/br", 0755);
	mkdir("g292/ghome", 0755);
	x292_mkfile("g292/f1", "1");
	x292_mkfile("g292/f2", "2");
	x292_mkfile("g292/x y", "3");
	x292_mkfile("g292/a/.h", "4");
	x292_mkfile("g292/br/x", "5");
	x292_mkfile("g292/ghome/f", "6");
	x292_mkfile("g292/a*b", "7");
	symlink("a", "g292/sl");
	symlink("nope", "g292/dang");
}

static int x292_glob_errs;

static int
x292_glob_err(const char *p, int e)
{
	(void)p;
	(void)e;
	x292_glob_errs++;
	return 0;
}

static void
x292_glob21(int i)
{
	glob_t g;
	int rc, j;

	x292_globtree();
	switch (i) {
	case 0:
		rc = glob("g292/{f1,f2}", GLOB_BRACE, NULL, &g);
		r("a rc=%d n=%zu ", rc, g.gl_pathc);
		for (j = 0; j < (int)g.gl_pathc; j++)
			r("%s,", g.gl_pathv[j]);
		globfree(&g);
		rc = glob("g292/{a,br}/{b,x}", GLOB_BRACE, NULL, &g);
		r(" b rc=%d n=%zu ", rc, g.gl_pathc);
		for (j = 0; j < (int)g.gl_pathc; j++)
			r("%s,", g.gl_pathv[j]);
		globfree(&g);
		rc = glob("g292/\\{f1,f2\\}", GLOB_BRACE, NULL, &g);
		r(" c rc=%d n=%zu", rc, g.gl_pathc);
		globfree(&g);
		return;
	case 1:
		setenv("HOME", "g292/ghome", 1);
		rc = glob("~", 0, NULL, &g);
		r("a rc=%d n=%zu ", rc, g.gl_pathc);
		globfree(&g);
		rc = glob("~/f", GLOB_TILDE, NULL, &g);
		r(" b rc=%d n=%zu v=%s ", rc, g.gl_pathc,
		    rc == 0 ? g.gl_pathv[0] : "-");
		globfree(&g);
		setenv("HOME", "g292/nohome", 1);
		rc = glob("~/f", GLOB_TILDE, NULL, &g);
		r(" c rc=%d n=%zu ", rc, g.gl_pathc);
		globfree(&g);
		rc = glob("~/nomatch*", GLOB_TILDE, NULL, &g);
		r(" d rc=%d n=%zu", rc, g.gl_pathc);
		globfree(&g);
		setenv("HOME", "/c183home", 1);
		return;
	case 2:
		rc = glob("g292/nope*", GLOB_NOCHECK, NULL, &g);
		r("a rc=%d n=%zu v=%s ", rc, g.gl_pathc,
		    rc == 0 ? g.gl_pathv[0] : "-");
		globfree(&g);
		rc = glob("g292/f1", GLOB_NOCHECK, NULL, &g);
		r(" b rc=%d n=%zu v=%s ", rc, g.gl_pathc,
		    rc == 0 ? g.gl_pathv[0] : "-");
		globfree(&g);
		rc = glob("g292/nope", GLOB_NOMAGIC, NULL, &g);
		r(" c rc=%d n=%zu v=%s ", rc, g.gl_pathc,
		    rc == 0 ? g.gl_pathv[0] : "-");
		globfree(&g);
		rc = glob("g292/nope*", GLOB_NOMAGIC, NULL, &g);
		r(" d rc=%d n=%zu", rc, g.gl_pathc);
		globfree(&g);
		return;
	case 3:
		memset(&g, 0, sizeof g);
		g.gl_offs = 2;
		rc = glob("g292/f1", GLOB_DOOFFS, NULL, &g);
		r("a rc=%d n=%zu p0=%d p2=%s ", rc, g.gl_pathc,
		    g.gl_pathv[0] == NULL, g.gl_pathv[2] ? g.gl_pathv[2] : "-");
		rc = glob("g292/f2", GLOB_DOOFFS | GLOB_APPEND, NULL, &g);
		r(" b rc=%d n=%zu p2=%s p3=%s p4=%d", rc, g.gl_pathc,
		    g.gl_pathv[2] ? g.gl_pathv[2] : "-",
		    g.gl_pathv[3] ? g.gl_pathv[3] : "-",
		    g.gl_pathv[4] == NULL);
		globfree(&g);
		return;
	case 4:
		rc = glob("g292/*", GLOB_MARK, NULL, &g);
		r("rc=%d n=%zu ", rc, g.gl_pathc);
		for (j = 0; j < (int)g.gl_pathc; j++)
			r("%s,", g.gl_pathv[j]);
		globfree(&g);
		return;
	case 5:
		rc = glob("g292/a\\*b", 0, NULL, &g);
		r("a rc=%d n=%zu v=%s ", rc, g.gl_pathc,
		    rc == 0 ? g.gl_pathv[0] : "-");
		globfree(&g);
		rc = glob("g292/a\\*b", GLOB_NOESCAPE, NULL, &g);
		r(" b rc=%d n=%zu", rc, g.gl_pathc);
		globfree(&g);
		return;
	default:
		if (geteuid() == 0) {
			r("SKIP euid=0");
			return;
		}
		rc = glob("g292/nomatch*", 0, NULL, &g);
		r("a rc=%d n=%zu ", rc, g.gl_pathc);
		globfree(&g);
		memset(&g, 0, sizeof g);
		globfree(&g);
		r("b ok ");
		mkdir("g292/noread", 0);
		chmod("g292/noread", 0);
		x292_glob_errs = 0;
		rc = glob("g292/noread/*", GLOB_ERR, x292_glob_err, &g);
		r(" c rc=%d n=%zu errs=%d ", rc, g.gl_pathc,
		    x292_glob_errs);
		globfree(&g);
		rc = glob("g292/noread/*", GLOB_ERR, NULL, &g);
		r(" d rc=%d n=%zu", rc, g.gl_pathc);
		globfree(&g);
		chmod("g292/noread", 0755);
		return;
	}
}

/* ---------------- time formatting with zones ---------------- */

static void
x292_time15(int i)
{
	struct tm tm;
	char b[256];
	time_t t;
	const char *end;
	int j;

	switch (i) {
	case 0: {
		static const char *const zones[] = {
			"UTC0", "GMT0", "EST5EDT", "XXX-3:30", "YYY+5",
			"AAA4BBB,M3.2.0/1:00,M11.1.0/2:00"
		};

		for (j = 0; j < 6; j++) {
			setenv("TZ", zones[j], 1);
			tzset();
			x278_tmfill(&tm, 2024, 0, 15, 12, 0, 0);
			tm.tm_isdst = -1;
			t = mktime(&tm);
			strftime(b, sizeof b, "%z|%Z|%s|%H", &tm);
			r("%d:%s ", j, b);
		}
		setenv("TZ", "UTC0", 1);
		tzset();
		return;
	}
	case 1: {
		static const long long ts[] = { 1420070400LL, 1451606400LL,
		    1546214400LL, 1609459200LL, 1735603200LL };

		setenv("TZ", "UTC0", 1);
		tzset();
		for (j = 0; j < 5; j++) {
			t = (time_t)ts[j];
			gmtime_r(&t, &tm);
			strftime(b, sizeof b,
			    "%Y-%m-%d %U|%W|%V|%G|%g|%j|%u|%w", &tm);
			r("%d:%s ", j, b);
		}
		return;
	}
	case 2:
		setenv("TZ", "UTC0", 1);
		tzset();
		memset(&tm, 0, sizeof tm);
		end = strptime("+0530", "%z", &tm);
		r("a off=%ld end=%d ", (long)tm.tm_gmtoff,
		    end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("-07:00", "%z", &tm);
		r(" b off=%ld end=%d ", (long)tm.tm_gmtoff,
		    end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("UTC", "%Z", &tm);
		r(" c end=%d ", end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("86400", "%s", &tm);
		r(" d end=%d y=%d mo=%d d=%d h=%d ", end ? (int)strlen(end) : -1,
		    tm.tm_year + 1900, tm.tm_mon, tm.tm_mday, tm.tm_hour);
		return;
	case 3:
		memset(&tm, 0, sizeof tm);
		end = strptime("2024-02-29 13:05:09", "%F %T", &tm);
		r("a %d-%d-%d %d:%d:%d end=%d ", tm.tm_year + 1900, tm.tm_mon,
		    tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec,
		    end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("02/29/24 01:05:09 PM", "%D %r", &tm);
		r(" b %d-%d-%d %d:%d:%d end=%d ", tm.tm_year + 1900,
		    tm.tm_mon, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec,
		    end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("1:05 pm", "%l:%M %P", &tm);
		r(" c h=%d end=%d ", tm.tm_hour,
		    end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("13", "%k", &tm);
		r(" d h=%d end=%d", tm.tm_hour,
		    end ? (int)strlen(end) : -1);
		return;
	case 4:
		setenv("TZ", "UTC0", 1);
		tzset();
		x278_tmfill(&tm, 2024, 0, 1, 0, 0, 0);
		tm.tm_mon = 13;
		tm.tm_mday = 0;
		tm.tm_hour = -1;
		tm.tm_isdst = -1;
		t = mktime(&tm);
		r("a t=%lld y=%d mo=%d d=%d h=%d ", (long long)t,
		    tm.tm_year + 1900, tm.tm_mon, tm.tm_mday, tm.tm_hour);
		setenv("TZ", "EST5EDT", 1);
		tzset();
		for (j = 0; j < 3; j++) {
			x278_tmfill(&tm, 2024, 6, 1, 12, 0, 0);
			tm.tm_isdst = j - 1;
			t = mktime(&tm);
			r("b%d=%lld/%d ", j, (long long)t, tm.tm_isdst);
		}
		setenv("TZ", "UTC0", 1);
		tzset();
		return;
	case 5:
		x278_tmfill(&tm, 1969, 11, 31, 23, 59, 59);
		t = timegm(&tm);
		r("a=%lld ", (long long)t);
		x278_tmfill(&tm, 2100, 1, 29, 0, 0, 0);
		t = timegm(&tm);
		r(" b=%lld d=%d mo=%d ", (long long)t, tm.tm_mday, tm.tm_mon);
		t = (time_t)253402300799LL;
		gmtime_r(&t, &tm);
		r(" c=%d-%d-%d %d:%d:%d", tm.tm_year + 1900, tm.tm_mon + 1,
		    tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
		return;
	default:
		x278_tmfill(&tm, 2024, 0, 15, 12, 0, 0);
		r("a=%zu ", strftime(b, 1, "%Y", &tm));
		j = (int)strftime(b, sizeof b,
		    "%C|%y|%e|%k|%l|%P|%p|%r|%R|%T|%D|%F|%h|%n|%t|%+", &tm);
		r(" b=%d/%s ", j, esc(b));
		t = (time_t)-1;
		gmtime_r(&t, &tm);
		r(" c=%s ", esc(asctime_r(&tm, b)));
		r(" d=%s ", esc(ctime_r(&t, b)));
		r(" e=%.0f", difftime((time_t)100, (time_t)40));
		return;
	}
}

/* ---------------- ndbm edges ---------------- */

static unsigned
x292_sum(const void *p, size_t n)
{
	const unsigned char *q = p;
	unsigned s = 0;
	size_t j;

	for (j = 0; j < n; j++)
		s = s * 33 + q[j];
	return s;
}

static int
x292_cmpstr(const void *a, const void *b)
{
	return strcmp((const char *)a, (const char *)b);
}

static void
x292_ndbm11(int i)
{
	char path[PATH_MAX], f1[PATH_MAX];
	DBM *db;
	datum k, v, f;
	int rc, j;

	snprintf(path, sizeof path, "%s/nd292_%d", c183_wd, i);
	snprintf(f1, sizeof f1, "%s.db", path);
	unlink(f1);
	unlink(path);
	db = dbm_open(path, O_RDWR | O_CREAT, 0644);
	if (!db) {
		r("no dbm");
		return;
	}
	switch (i) {
	case 0:
		k.dptr = "a"; k.dsize = 1;
		v.dptr = "1"; v.dsize = 1;
		rc = dbm_store(db, k, v, DBM_REPLACE);
		r("st=%d err=%d ", rc, dbm_error(db));
		r("clr=%d ", dbm_clearerr(db));
		r("dir=%d ", dbm_dirfno(db) >= 0);
		dbm_close(db);
		db = dbm_open(path, O_RDONLY, 0);
		r(" ro=%d ", db != NULL);
		if (db) {
			f = dbm_fetch(db, k);
			r("f=%d n=%d", f.dptr != NULL,
			    f.dptr ? f.dsize : -1);
		}
		break;
	case 1: {
		datum k2;

		k.dptr = ""; k.dsize = 0;
		v.dptr = "z"; v.dsize = 1;
		rc = dbm_store(db, k, v, DBM_REPLACE);
		r("st=%d ", rc);
		f = dbm_fetch(db, k);
		r("f=%d n=%d ", f.dptr != NULL, f.dptr ? f.dsize : -1);
		if (f.dptr)
			r("v=%s ", f.dptr);
		k2 = dbm_firstkey(db);
		r("first=%d n=%d ", k2.dptr != NULL,
		    k2.dptr ? k2.dsize : -1);
		rc = dbm_delete(db, k);
		r("del=%d ", rc);
		f = dbm_fetch(db, k);
		r("after=%d", f.dptr != NULL);
		break;
	}
	case 2:
		k.dptr = "nul"; k.dsize = 3;
		v.dptr = "a\0b\0c"; v.dsize = 5;
		rc = dbm_store(db, k, v, DBM_REPLACE);
		f = dbm_fetch(db, k);
		r("st=%d n=%d same=%d v=%s", rc, f.dsize,
		    f.dptr && f.dsize == 5 &&
		    memcmp(f.dptr, "a\0b\0c", 5) == 0,
		    f.dptr ? escb(f.dptr, (size_t)f.dsize) : "-");
		break;
	case 3:
		k.dptr = "k"; k.dsize = 1;
		v.dptr = "one"; v.dsize = 3;
		r("a=%d ", dbm_store(db, k, v, DBM_INSERT));
		v.dptr = "two";
		r(" b=%d ", dbm_store(db, k, v, DBM_INSERT));
		f = dbm_fetch(db, k);
		r(" f1=%s ", f.dptr ? f.dptr : "-");
		r(" c=%d ", dbm_store(db, k, v, DBM_REPLACE));
		f = dbm_fetch(db, k);
		r(" f2=%s", f.dptr ? f.dptr : "-");
		break;
	case 4:
		k.dptr = "ro"; k.dsize = 2;
		v.dptr = "1"; v.dsize = 1;
		dbm_store(db, k, v, DBM_REPLACE);
		dbm_close(db);
		db = dbm_open(path, O_RDONLY, 0);
		r("open=%d ", db != NULL);
		if (db) {
			v.dptr = "2";
			r("st=%d ", dbm_store(db, k, v, DBM_REPLACE));
			r(" del=%d ", dbm_delete(db, k));
			f = dbm_fetch(db, k);
			r("f=%d v=%s", f.dptr != NULL,
			    f.dptr ? f.dptr : "-");
		}
		break;
	case 5: {
		char keys[8][16];
		char kb[16];
		int n = 0;

		for (j = 1; j <= 5; j++) {
			snprintf(kb, sizeof kb, "k%d", j);
			k.dptr = kb;
			k.dsize = (int)strlen(kb);
			v.dptr = "v"; v.dsize = 1;
			dbm_store(db, k, v, DBM_REPLACE);
		}
		k.dptr = "k3"; k.dsize = 2;
		dbm_delete(db, k);
		memset(keys, 0, sizeof keys);
		for (f = dbm_firstkey(db); f.dptr && n < 8;
		    f = dbm_nextkey(db)) {
			memcpy(keys[n], f.dptr,
			    f.dsize < 15 ? (size_t)f.dsize : 15);
			n++;
		}
		qsort(keys, (size_t)n, sizeof keys[0], x292_cmpstr);
		r("n=%d ", n);
		for (j = 0; j < n; j++)
			r("%s,", keys[j]);
		break;
	}
	default: {
		static char bigv[30000];
		static char bigk[300];
		int s;

		memset(bigk, 'k', sizeof bigk);
		memset(bigv, 'v', sizeof bigv);
		bigv[123] = 0;
		k.dptr = bigk; k.dsize = sizeof bigk;
		v.dptr = bigv; v.dsize = sizeof bigv;
		rc = dbm_store(db, k, v, DBM_REPLACE);
		f = dbm_fetch(db, k);
		s = f.dptr ? (int)x292_sum(f.dptr, (size_t)f.dsize) : -1;
		r("st=%d n=%d sum=%d ", rc, f.dsize, s);
		k.dptr = "missing"; k.dsize = 7;
		f = dbm_fetch(db, k);
		r("miss=%d n=%d", f.dptr != NULL, f.dsize);
		break;
	}
	}
	if (db)
		dbm_close(db);
}

/* ---------------- regex corners ---------------- */

static void
x292_regex22(int i)
{
	regex_t re;
	regmatch_t m[6];
	int rc, j;
	unsigned char b[64];
	size_t n, n2;

	switch (i) {
	case 0:
		regcomp(&re, "(a|ab)(c|bcd)", REG_EXTENDED);
		rc = regexec(&re, "abcd", 6, m, 0);
		r("rc=%d ", rc);
		for (j = 0; j < 3; j++)
			r("%d:%d-%d ", j, (int)m[j].rm_so,
			    (int)m[j].rm_eo);
		regfree(&re);
		regcomp(&re, "a.*b|ab", REG_EXTENDED);
		memset(m, 0, sizeof m);
		rc = regexec(&re, "axxb", 1, m, 0);
		r(" long=%d %d-%d", rc, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 1:
		regcomp(&re, "a.b", REG_NEWLINE);
		r("dot=%d ", regexec(&re, "a\nb", 0, NULL, 0) == 0);
		regfree(&re);
		regcomp(&re, "a[^x]b", REG_NEWLINE);
		r(" cls=%d ", regexec(&re, "a\nb", 0, NULL, 0) == 0);
		regfree(&re);
		regcomp(&re, "^b", REG_NEWLINE);
		r(" bol=%d ", regexec(&re, "a\nb", 0, NULL, 0) == 0);
		r(" notbol=%d ",
		    regexec(&re, "a\nb", 0, NULL, REG_NOTBOL) == 0);
		regfree(&re);
		regcomp(&re, "a$", REG_NEWLINE);
		r(" eol=%d ", regexec(&re, "a\nb", 0, NULL, 0) == 0);
		r(" noteol=%d ",
		    regexec(&re, "a\nb", 0, NULL, REG_NOTEOL) == 0);
		regfree(&re);
		return;
	case 2:
		regcomp(&re, "cd", 0);
		m[0].rm_so = 0;
		m[0].rm_eo = 5;
		rc = regexec(&re, "ab\0cd", 1, m, REG_STARTEND);
		r("a rc=%d %d-%d ", rc, (int)m[0].rm_so,
		    (int)m[0].rm_eo);
		regfree(&re);
		regcomp(&re, "b", 0);
		m[0].rm_so = 0;
		m[0].rm_eo = 1;
		rc = regexec(&re, "ab\0cd", 1, m, REG_STARTEND);
		r(" b rc=%d ", rc);
		regfree(&re);
		return;
	case 3:
		regcomp(&re, "\\(a*\\)\\1", 0);
		rc = regexec(&re, "aaaa", 3, m, 0);
		r("rc=%d 0=%d-%d 1=%d-%d ", rc, (int)m[0].rm_so,
		    (int)m[0].rm_eo, (int)m[1].rm_so, (int)m[1].rm_eo);
		regfree(&re);
		{ regex_t rb;
		  rc = regcomp(&rb, "\\(a\\)\\2", 0);
		  r(" bad=%d ", rc); }
		{ regex_t rb;
		  rc = regcomp(&rb, "a\\{2,1\\}", 0);
		  r(" range=%d ", rc); }
		{ regex_t rb;
		  rc = regcomp(&rb, "a\\{1", 0);
		  r(" open=%d ", rc); }
		{ regex_t rb;
		  rc = regcomp(&rb, "\\", 0);
		  r(" esc=%d", rc); }
		return;
	case 4: {
		static const char *const pat[] = {
			"[[:alpha:]]+", "[^[:digit:]]+", "[]a]+", "[a-]+",
			"[--0]+", "[[.a.]]", "[[=a=]]"
		};
		static const char *const txt[] = {
			"ab12", "ab12", "]a]b", "a-b", "-.0", "a", "a"
		};

		for (j = 0; j < 7; j++) {
			m[0].rm_so = m[0].rm_eo = -9;
			rc = regcomp(&re, pat[j], 0);
			if (rc != 0) {
				r("%d:comp%d ", j, rc);
				continue;
			}
			rc = regexec(&re, txt[j], 1, m, 0);
			r("%d:rc%d:%d-%d ", j, rc, (int)m[0].rm_so,
			    (int)m[0].rm_eo);
			regfree(&re);
		}
		return;
	}
	case 5:
		memset(m, 0, sizeof m);
		regcomp(&re, "[a-z]+", REG_ICASE);
		rc = regexec(&re, "ABC", 1, m, 0);
		r("a rc=%d", rc);
		if (rc == 0)
			r(" %d-%d", (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		memset(m, 0, sizeof m);
		regcomp(&re, "\\(ab\\)\\1", REG_ICASE);
		rc = regexec(&re, "aBAb", 2, m, 0);
		r(" b rc=%d", rc);
		if (rc == 0)
			r(" %d-%d g=%d-%d", (int)m[0].rm_so,
			    (int)m[0].rm_eo, (int)m[1].rm_so,
			    (int)m[1].rm_eo);
		regfree(&re);
		return;
	case 6:
		memset(m, 0, sizeof m);
		regcomp(&re, "\\(a\\)\\(b\\)", REG_EXTENDED);
		rc = regexec(&re, "ab", 1, m, 0);
		r("n1=%d", rc);
		if (rc == 0)
			r(" %d-%d", (int)m[0].rm_so, (int)m[0].rm_eo);
		memset(m, 0, sizeof m);
		rc = regexec(&re, "ab", 3, m, 0);
		r(" n3=%d", rc);
		if (rc == 0)
			r(" 2=%d-%d", (int)m[2].rm_so, (int)m[2].rm_eo);
		rc = regexec(&re, "ab", 0, NULL, 0);
		r(" n0=%d ", rc);
		regfree(&re);
		regcomp(&re, "b", REG_NOSUB);
		m[0].rm_so = -9;
		rc = regexec(&re, "ab", 3, m, 0);
		r(" nosub=%d m0=%d ", rc, (int)m[0].rm_so);
		regfree(&re);
		regcomp(&re, "^$", 0);
		r(" empty=%d ", regexec(&re, "", 0, NULL, 0) == 0);
		r(" nonempty=%d", regexec(&re, "x", 0, NULL, 0) == 0);
		regfree(&re);
		return;
	default: {
		regex_t rb;

		rc = regcomp(&rb, "a\\{2,1\\}", 0);
		n = regerror(rc, &rb, NULL, 0);
		memset(b, 'Z', sizeof b);
		n2 = regerror(rc, &rb, (char *)b, 4);
		r("n=%zu n2=%zu len=%zu z=%d ", n, n2, strlen((char *)b),
		    b[3] == 0);
		n2 = regerror(rc, &rb, (char *)b, 1);
		r(" one=%zu len=%zu", n2, strlen((char *)b));
		return;
	}
	}
}

/* ---------------- RTLD_DEFAULT symbol groups ---------------- */

static void
x292_sym6(int i)
{
	static const char *const groups[][10] = {
		{ "qsort_r", "mergesort", "heapsort", "radixsort",
		  "sradixsort", NULL },
		{ "fts_open", "fts_read", "fts_children", "fts_set",
		  "fts_close", NULL },
		{ "glob", "globfree", "fnmatch", NULL },
		{ "wordexp", "wordfree", NULL },
		{ "err", "errx", "warn", "warnx", "verr", "verrx", "vwarn",
		  "vwarnx", NULL },
		{ "syslog", "vsyslog", "openlog", "closelog", "setlogmask",
		  NULL },
		{ "getopt_long", "getopt_long_only", "getsubopt", NULL },
		{ "posix_spawn", "posix_spawnp",
		  "posix_spawn_file_actions_addchdir_np",
		  "posix_spawn_file_actions_addfchdir_np", NULL },
		{ "dbm_open", "dbm_fetch", "dbm_store", "dbm_firstkey",
		  "dbm_nextkey", "dbm_close", "dbm_error", "dbm_clearerr",
		  NULL },
		{ "mkstemp", "mkstemps", "mkdtemp", "mktemp", "tmpfile",
		  "tmpnam", "tempnam", NULL },
		{ "mbrtowc", "wcrtomb", "mbsrtowcs", "wcsrtombs",
		  "mbsnrtowcs", "wcsnrtombs", NULL },
		{ "strptime", "strftime", "strptime_l", "strftime_l", NULL },
		{ "regcomp", "regexec", "regerror", "regfree", NULL },
		{ "setlocale", "localeconv", "newlocale", "uselocale",
		  "querylocale", "duplocale", "freelocale", "nl_langinfo",
		  NULL }
	};
	int g, k;

	for (g = i * 2; g < i * 2 + 2; g++) {
		r("%d:", g);
		for (k = 0; groups[g][k]; k++)
			r("%s=%d ", groups[g][k],
			    dlsym(RTLD_DEFAULT, groups[g][k]) != NULL);
	}
}

/* ---------------- spawn and exec wrappers ---------------- */

static int
x292_readfd(int fd, char *b, size_t cap)
{
	ssize_t n;
	size_t got = 0;

	while (got < cap - 1 &&
	    (n = read(fd, b + got, cap - 1 - got)) > 0)
		got += (size_t)n;
	b[got] = 0;
	return (int)got;
}

static void
x292_spawn8(int i)
{
	char *av[6];
	char buf[256];
	int rc = 0, st = 0, fd[2], k;
	pid_t pid = -1;
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;

	switch (i) {
	case 0:
		setenv("PATH", "/bin:/usr/bin", 1);
		av[0] = "echo"; av[1] = "hello"; av[2] = NULL;
		pipe(fd);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
		posix_spawn_file_actions_addclose(&fa, fd[0]);
		posix_spawn_file_actions_addclose(&fa, fd[1]);
		rc = posix_spawnp(&pid, "echo", &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		close(fd[1]);
		k = x292_readfd(fd[0], buf, sizeof buf);
		close(fd[0]);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("rc=%d n=%d b=%s ex=%d", rc, k, esc(buf),
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	case 1: {
		sigset_t mask;

		sigemptyset(&mask);
		sigaddset(&mask, SIGTERM);
		posix_spawnattr_init(&at);
		posix_spawnattr_setsigmask(&at, &mask);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK);
		av[0] = (char *)self_path;
		av[1] = "--c292-sig";
		av[2] = NULL;
		pipe(fd);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
		posix_spawn_file_actions_addclose(&fa, fd[0]);
		posix_spawn_file_actions_addclose(&fa, fd[1]);
		rc = posix_spawn(&pid, self_path, &fa, &at, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&at);
		close(fd[1]);
		k = x292_readfd(fd[0], buf, sizeof buf);
		close(fd[0]);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("blk rc=%d n=%d b=%s ex=%d sig=%d ", rc, k, esc(buf),
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1,
		    WIFSIGNALED(st) ? WTERMSIG(st) : -1);
		posix_spawnattr_init(&at);
		posix_spawnattr_setflags(&at, 0);
		pipe(fd);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
		posix_spawn_file_actions_addclose(&fa, fd[0]);
		posix_spawn_file_actions_addclose(&fa, fd[1]);
		st = 0;
		rc = posix_spawn(&pid, self_path, &fa, &at, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&at);
		close(fd[1]);
		k = x292_readfd(fd[0], buf, sizeof buf);
		close(fd[0]);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("def rc=%d n=%d b=%s sig=%d", rc, k, esc(buf),
		    WIFSIGNALED(st) ? WTERMSIG(st) : -1);
		return;
	}
	case 2: {
		struct stat sb;
		int f;

		unlink("sp2.txt");
		umask(0);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addopen(&fa, 1, "sp2.txt",
		    O_WRONLY | O_CREAT | O_TRUNC, 0640);
		posix_spawn_file_actions_addclose(&fa, 2);
		av[0] = "/bin/sh"; av[1] = "-c";
		av[2] = "echo out; echo err >&2; echo after";
		av[3] = NULL;
		rc = posix_spawn(&pid, "/bin/sh", &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		if (rc == 0)
			waitpid(pid, &st, 0);
		f = open("sp2.txt", O_RDONLY);
		memset(buf, 0, sizeof buf);
		k = f >= 0 ? (int)read(f, buf, sizeof buf - 1) : -1;
		if (f >= 0)
			close(f);
		r("rc=%d ex=%d n=%d b=%s ", rc,
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1, k, esc(buf));
		r("mode=%o", stat("sp2.txt", &sb) == 0 ?
		    sb.st_mode & 0777 : 0);
		unlink("sp2.txt");
		return;
	}
	case 3: {
		int (*ach)(posix_spawn_file_actions_t *, const char *);
		int (*afch)(posix_spawn_file_actions_t *, int);
		void *sym;
		int dfd;
		char *q;

		mkdir("spdir", 0755);
		sym = dlsym(RTLD_DEFAULT,
		    "posix_spawn_file_actions_addchdir_np");
		*(void **)(&ach) = sym;
		sym = dlsym(RTLD_DEFAULT,
		    "posix_spawn_file_actions_addfchdir_np");
		*(void **)(&afch) = sym;
		r("sym=%d,%d ", ach != NULL, afch != NULL);
		av[0] = "/bin/pwd"; av[1] = NULL;
		pipe(fd);
		if (ach) {
			posix_spawn_file_actions_init(&fa);
			ach(&fa, "spdir");
			posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
			posix_spawn_file_actions_addclose(&fa, fd[0]);
			posix_spawn_file_actions_addclose(&fa, fd[1]);
			rc = posix_spawn(&pid, "/bin/pwd", &fa, NULL, av,
			    environ);
			posix_spawn_file_actions_destroy(&fa);
			close(fd[1]);
			k = x292_readfd(fd[0], buf, sizeof buf);
			close(fd[0]);
			if (rc == 0)
				waitpid(pid, &st, 0);
			q = strrchr(buf, '/');
			if (q)
				memmove(buf, q + 1, strlen(q + 1) + 1);
			r(" chdir=%d,%s ", rc, esc(buf));
		} else {
			close(fd[0]);
			close(fd[1]);
		}
		if (afch) {
			pipe(fd);
			dfd = open("spdir", O_RDONLY);
			posix_spawn_file_actions_init(&fa);
			afch(&fa, dfd);
			posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
			posix_spawn_file_actions_addclose(&fa, fd[0]);
			posix_spawn_file_actions_addclose(&fa, fd[1]);
			posix_spawn_file_actions_addclose(&fa, dfd);
			rc = posix_spawn(&pid, "/bin/pwd", &fa, NULL, av,
			    environ);
			posix_spawn_file_actions_destroy(&fa);
			close(fd[1]);
			close(dfd);
			k = x292_readfd(fd[0], buf, sizeof buf);
			close(fd[0]);
			if (rc == 0)
				waitpid(pid, &st, 0);
			q = strrchr(buf, '/');
			if (q)
				memmove(buf, q + 1, strlen(q + 1) + 1);
			r(" fchdir=%d,%s", rc, esc(buf));
		}
		rmdir("spdir");
		return;
	}
	case 4:
		av[0] = "/nonexistent-c292"; av[1] = NULL;
		rc = posix_spawn(&pid, "/nonexistent-c292", NULL, NULL, av,
		    environ);
		r("a rc=%d ", rc);
		setenv("PATH", "/nonexistent", 1);
		rc = posix_spawnp(&pid, "c292nope", NULL, NULL, av, environ);
		r(" b rc=%d", rc);
		return;
	case 5: {
		FILE *pf;
		char line[64];
		int f;

		st = system("exit 3");
		r("a st=%d ex=%d ", st != -1,
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		st = system("kill -TERM $$");
		r(" b sig=%d ", WIFSIGNALED(st) ? WTERMSIG(st) : -1);
		r(" c null=%d ", system(NULL) != 0);
		pf = popen("echo hi", "r");
		memset(line, 0, sizeof line);
		if (pf)
			fgets(line, sizeof line, pf);
		st = pclose(pf);
		r(" d line=%s st=%d ", esc(line),
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		pf = popen("cat > sp5.txt", "w");
		if (pf)
			fputs("data\n", pf);
		st = pclose(pf);
		f = open("sp5.txt", O_RDONLY);
		memset(buf, 0, sizeof buf);
		k = f >= 0 ? (int)read(f, buf, sizeof buf - 1) : -1;
		if (f >= 0)
			close(f);
		r(" e n=%d b=%s st=%d", k, esc(buf),
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		unlink("sp5.txt");
		return;
	}
	case 6:
		pipe(fd);
		fflush(NULL);
		pid = fork();
		if (pid == 0) {
			close(fd[0]);
			dup2(fd[1], 2);
			close(fd[1]);
			execl("/nonexistent-c292", "x", (char *)NULL);
			fprintf(stderr, "e=%d\n", errno);
			_exit(77);
		}
		close(fd[1]);
		k = x292_readfd(fd[0], buf, sizeof buf);
		close(fd[0]);
		waitpid(pid, &st, 0);
		r("n=%d b=%s ex=%d", k, esc(buf),
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	default:
		posix_spawnattr_init(&at);
		posix_spawnattr_setpgroup(&at, 0);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
		av[0] = "/bin/sleep"; av[1] = "5"; av[2] = NULL;
		rc = posix_spawn(&pid, "/bin/sleep", NULL, &at, av, environ);
		posix_spawnattr_destroy(&at);
		r("rc=%d ", rc);
		if (rc == 0) {
			int tries, pg = -1;

			for (tries = 0; tries < 200; tries++) {
				pg = (int)getpgid(pid);
				if (pg == (int)pid)
					break;
				usleep(10000);
			}
			r("pg=%d ", pg == (int)pid);
			kill(pid, SIGKILL);
			waitpid(pid, &st, 0);
			r("sig=%d", WIFSIGNALED(st) ? WTERMSIG(st) : -1);
		}
		return;
	}
}

/* ---------------- syslog API ---------------- */

static void
x292_vlog(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsyslog(LOG_INFO, fmt, ap);
	va_end(ap);
}

static void
x292_syslog1(int i)
{
	int m, m2, m3, m4;

	switch (i) {
	case 0:
		openlog("c292", LOG_PID | LOG_NDELAY, LOG_USER);
		m = setlogmask(0);
		m2 = setlogmask(LOG_MASK(LOG_ERR));
		m3 = setlogmask(LOG_UPTO(LOG_WARNING));
		m4 = setlogmask(0);
		r("m=%x %x %x %x ", m, m2, m3, m4);
		setlogmask(m);
		closelog();
		return;
	case 1:
		r("pri=%d %d %d ", LOG_PRI(LOG_MAKEPRI(LOG_USER, LOG_ERR)),
		    LOG_MAKEPRI(LOG_LOCAL0, LOG_DEBUG),
		    LOG_UPTO(LOG_NOTICE));
		r(" mask=%d %d", LOG_MASK(LOG_DEBUG), LOG_MASK(0));
		return;
	default:
		openlog(NULL, 0, LOG_USER);
		setlogmask(LOG_MASK(LOG_EMERG));
		syslog(LOG_INFO, "%s %d", "dropped", 42);
		x292_vlog("%s", "dropped");
		closelog();
		r("ok");
		return;
	}
}

/* ---------------- err/verr ---------------- */

static void
x292_err1(int i)
{
	int fd[2], st = 0;
	pid_t pid;
	char buf[256];
	ssize_t n;

	if (pipe(fd) != 0)
		return;
	fflush(NULL);
	pid = fork();
	if (pid == 0) {
		close(fd[0]);
		dup2(fd[1], 2);
		close(fd[1]);
		setprogname("c292");
		switch (i) {
		case 0:
			errno = ENOENT;
			warn("msg %d", 1);
			break;
		case 1:
			warnx("plain %d", 42);
			break;
		case 2:
			errno = EACCES;
			err(3, "boom");
			break;
		case 3:
			errx(4, "x %s", "y");
			break;
		default:
			errc(5, EINVAL, "e %d", 7);
			break;
		}
		_exit(99);
	}
	close(fd[1]);
	memset(buf, 0, sizeof buf);
	n = 0;
	while (n < (ssize_t)sizeof buf - 1) {
		ssize_t k = read(fd[0], buf + n, sizeof buf - 1 - n);

		if (k <= 0)
			break;
		n += k;
	}
	close(fd[0]);
	waitpid(pid, &st, 0);
	r("n=%d b=%s ex=%d sig=%d", (int)n, esc(buf),
	    WIFEXITED(st) ? WEXITSTATUS(st) : -1,
	    WIFSIGNALED(st) ? WTERMSIG(st) : -1);
}

/* ---------------- fts ---------------- */

static void
x292_ftstree(void)
{
	FILE *f;

	rmrf("f292");
	mkdir("f292", 0755);
	mkdir("f292/sub", 0755);
	mkdir("f292/sub/deep", 0755);
	f = fopen("f292/a", "w");
	if (f)
		fclose(f);
	f = fopen("f292/sub/b", "w");
	if (f)
		fclose(f);
	f = fopen("f292/sub/deep/c", "w");
	if (f)
		fclose(f);
	symlink("a", "f292/sl");
	symlink("nope", "f292/dang");
	symlink("..", "f292/sub/loop");
}

static char
x292_ftsc(int info)
{
	switch (info) {
	case FTS_D: return 'D';
	case FTS_DC: return 'C';
	case FTS_DEFAULT: return 'd';
	case FTS_DNR: return 'N';
	case FTS_DOT: return '.';
	case FTS_DP: return 'P';
	case FTS_ERR: return 'E';
	case FTS_F: return 'F';
	case FTS_INIT: return 'I';
	case FTS_NS: return 'S';
	case FTS_NSOK: return 'K';
	case FTS_SL: return 'L';
	case FTS_SLNONE: return 'Y';
	default: return '?';
	}
}

static int
x292_fts_cmp(const FTSENT **a, const FTSENT **b)
{
	return strcmp((*a)->fts_name, (*b)->fts_name);
}

static void
x292_fts2(int i)
{
	char *paths[] = { "f292", NULL };
	FTS *fts;
	FTSENT *e;
	int k;

	x292_ftstree();
	switch (i) {
	case 0:
	case 1:
	case 2: {
		int flags = i == 0 ? FTS_PHYSICAL :
		    i == 1 ? FTS_LOGICAL : FTS_PHYSICAL | FTS_NOSTAT;

		fts = fts_open(paths, flags, x292_fts_cmp);
		if (!fts) {
			r("no fts");
			return;
		}
		k = 0;
		while ((e = fts_read(fts)) != NULL && k < 40) {
			r("%s:%c:%d ", e->fts_name, x292_ftsc(e->fts_info),
			    e->fts_level);
			k++;
		}
		fts_close(fts);
		return;
	}
	case 3:
		fts = fts_open(paths, FTS_PHYSICAL, x292_fts_cmp);
		if (!fts) {
			r("no fts");
			return;
		}
		e = fts_read(fts);
		r("root=%s ", e ? e->fts_name : "-");
		for (e = fts_children(fts, 0); e; e = e->fts_link)
			r("%s,", e->fts_name);
		e = fts_read(fts);
		while (e && strcmp(e->fts_name, "sub") != 0)
			e = fts_read(fts);
		r(" set=%d ", e ? fts_set(fts, e, FTS_SKIP) : -1);
		while ((e = fts_read(fts)) != NULL)
			r("after:%s ", e->fts_name);
		fts_close(fts);
		return;
	case 4:
		fts = fts_open((char *const[]){ "f292/sub", NULL },
		    FTS_PHYSICAL | FTS_SEEDOT, x292_fts_cmp);
		if (!fts) {
			r("no fts");
			return;
		}
		k = 0;
		while ((e = fts_read(fts)) != NULL && k < 20) {
			r("%s:%c ", e->fts_name, x292_ftsc(e->fts_info));
			k++;
		}
		fts_close(fts);
		return;
	default:
		fts = fts_open((char *const[]){ "f292/nope", NULL },
		    FTS_PHYSICAL, NULL);
		errno = 0;
		e = fts ? fts_read(fts) : NULL;
		r("a e=%d info=%d ", errno, e ? e->fts_info : -1);
		e = fts ? fts_read(fts) : NULL;
		r(" b e=%d info=%d ", errno, e ? e->fts_info : -1);
		if (fts)
			fts_close(fts);
		fts = fts_open((char *const[]){ "f292/a", NULL },
		    FTS_PHYSICAL, NULL);
		r(" c open=%d ", fts != NULL);
		if (fts) {
			e = fts_read(fts);
			r(" read=%c ", e ? x292_ftsc(e->fts_info) : 'N');
			fts_close(fts);
		}
		return;
	}
}

/* ---------------- registration ---------------- */

static void
c292_register(void)
{
	int i, before;

	c285_register();
	before = c183_ncases;
	for (i = 0; i < 7; i++)
		addf("printf17", i, x292_printf17);
	for (i = 0; i < 7; i++)
		addf("scanf14", i, x292_scanf14);
	for (i = 0; i < 7; i++)
		addf("stdlib22", i, x292_stdlib22);
	for (i = 0; i < 7; i++)
		addf("env11", i, x292_env11);
	for (i = 0; i < 7; i++)
		addf("tmpfile10", i, x292_tmpfile10);
	for (i = 0; i < 7; i++)
		addf("wchar14", i, x292_wchar14);
	for (i = 0; i < 7; i++)
		addf("locale20", i, x292_locale20);
	for (i = 0; i < 7; i++)
		addf("glob21", i, x292_glob21);
	for (i = 0; i < 7; i++)
		addf("time15", i, x292_time15);
	for (i = 0; i < 7; i++)
		addf("ndbm11", i, x292_ndbm11);
	for (i = 0; i < 7; i++)
		addf("regex22", i, x292_regex22);
	for (i = 0; i < 7; i++)
		addf("sym6", i, x292_sym6);
	for (i = 0; i < 7; i++)
		addf("spawn8", i, x292_spawn8);
	for (i = 0; i < 3; i++)
		addf("syslog1", i, x292_syslog1);
	for (i = 0; i < 5; i++)
		addf("err1", i, x292_err1);
	for (i = 0; i < 6; i++)
		addf("fts292", i, x292_fts2);
	if (c183_ncases != before + 105) {
		fprintf(stderr, "C292: case table overflow (%d + 105 != %d)\n",
		    before, c183_ncases);
		exit(2);
	}
}

/* ---------------- main ---------------- */

/* Cases whose host value depends on the clock of the run. */
static int
c292_clock_case(const char *name)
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
c292_clock_off(long long *rt, long long *mono)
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
	if (argc >= 2 && strcmp(argv[1], "--c292-sig") == 0) {
		sigset_t cur;

		sigprocmask(SIG_SETMASK, NULL, &cur);
		printf("blocked=%d\n", sigismember(&cur, SIGTERM));
		fflush(stdout);
		raise(SIGTERM);
		printf("after\n");
		_exit(0);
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
		fprintf(stderr, "C292: cannot create work dir\n");
		return 2;
	}
	c292_register();

	if (!check) {
		const char *only = getenv("C292_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c292.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C292: cannot open golden %s\n", argv[2]);
			rmrf(c183_wd);
			return 2;
		}
		clk_off = c292_clock_off(&clk_rt, &clk_mono);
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

				snprintf(key, sizeof key, "c292.%s",
				    c183_cases[j].name);
				if (strcmp(key, line) != 0)
					continue;
				found = 1;
				if (strncmp(host, "CRASH", 5) == 0) {
					skipped++;
					break;
				}
				if (clk_off &&
				    c292_clock_case(c183_cases[j].name)) {
					skipped++;
					printf("C292-SKIP %s host=%s guest=SKIP clock=%lld mono=%lld\n",
					    c183_cases[j].name, host, clk_rt,
					    clk_mono);
					break;
				}
				run_case(&c183_cases[j], out, sizeof out);
				if (strncmp(out, "SKIP", 4) == 0) {
					skipped++;
					printf("C292-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C292-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C292-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C292-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
