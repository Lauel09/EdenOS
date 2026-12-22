/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C285: libsystem_c breadth 24.  Extends C278 with fresh corners in the
 * remaining libsystem_c families.  The C278 corpus is included unchanged
 * (C285-build.sh generates a copy with its main renamed) and its families
 * are registered first.  Usage as C230: no args prints c285.<case>=<value>
 * lines for the libc it is linked against; "--check <golden>" compares them.
 */
#include <dlfcn.h>
#include <monetary.h>
#include "C278-survey-inc.c"


static const char *
x285_base(const char *p)
{
	const char *q = strrchr(p, '/');

	return q ? q + 1 : p;
}

/* ---------------- printf matrix ---------------- */

static void
x285_printf16(int i)
{
	char b[512];
	int c, n1;
	char z;

	switch (i) {
	case 0:
		c = snprintf(b, sizeof b, "%2$*1$d|%1$*2$d", 5, 42);
		r("rc=%d b=%s", c, b);
		return;
	case 1:
		c = snprintf(b, sizeof b, "%#.3g|%#.0g|%#g|%.10g|%#.2g", 1.0,
		    0.0, 100.0, 1e-5, 99.0);
		r("rc=%d b=%s", c, b);
		return;
	case 2:
		c = snprintf(b, sizeof b, "%a|%a|%.0a|%#a|%.3a", DBL_MIN,
		    5e-324, 1.5, 1.0, 0.1);
		r("rc=%d b=%s", c, b);
		c = snprintf(b, sizeof b, "%La", 1.25L);
		r(" ld=%s", b);
		return;
	case 3:
		c = snprintf(NULL, 0, "%d", 12345);
		z = 'Z';
		n1 = snprintf(&z, 0, "abc");
		r("null=%d n0=%d z=%c", c, n1, z);
		c = snprintf(b, sizeof b, "[%.*s][%*d][%.*d]", -3, "abcdef", -4,
		    7, 0, 0);
		r(" b=%s", b);
		return;
	case 4:
		c = snprintf(b, sizeof b, "%s|%.3s|%.0s|%10s", NULL, NULL, NULL,
		    NULL);
		r("rc=%d b=%s", c, esc(b));
		return;
	case 5:
		c = snprintf(b, sizeof b, "%hhd|%hhu|%hd|%hu|%jd|%ju|%llx",
		    (signed char)130, (unsigned char)130, (short)40000,
		    (unsigned short)40000, INTMAX_MIN, UINTMAX_MAX, LLONG_MIN);
		r("rc=%d b=%s", c, b);
		c = snprintf(b, sizeof b, "[%#o][%#.0o][%#x][%+ d][% 05d][%-05d]",
		    0, 0, 0, 5, 5, 5);
		r(" b=%s", b);
		return;
	case 6:
		c = snprintf(b, sizeof b, "%lc|%ls|%lc", (wint_t)L'Z', L"ab",
		    (wint_t)0);
		r("rc=%d b=%s n=%zu", c, escb(b, c > 0 ? (size_t)c : 0),
		    c > 0 ? strlen(b) : 0);
		errno = 0;
		c = snprintf(b, sizeof b, "%lc", (wint_t)0x100);
		r(" hi rc=%d e=%d", c, errno);
		c = snprintf(b, sizeof b, "%C|%S", L'Y', L"cd");
		r(" C rc=%d b=%s", c, b);
		return;
	default:
		c = snprintf(b, sizeof b, "%.1f %.1f %.1f %.1f|%.0e|%.3g|%.17g",
		    0.25, 0.35, 2.5, 0.5, 9.5, 0.0009999, 0.1);
		r("rc=%d b=%s", c, b);
		c = snprintf(b, sizeof b, "%.2f %.2f %.0f|%.2e",
		    1.005, 2.675, 0.5, 9.999);
		r(" b=%s", b);
		return;
	}
}

/* ---------------- scanf matrix ---------------- */

static void
x285_scanf13(int i)
{
	int a, b, n, rc;
	unsigned u, x, o;
	double d1, d2, d3, d4;
	char s1[16], s2[16], c1, c2;
	wchar_t wc;
	wchar_t ws[8];

	switch (i) {
	case 0:
		a = b = n = -1;
		rc = sscanf("0x 08 -0x10", "%i %i %i", &a, &b, &n);
		r("rc=%d v=%d,%d,%d", rc, a, b, n);
		return;
	case 1:
		u = 0; a = 0; x = 0; o = 0;
		rc = sscanf("-1 +5 -0x10 08", "%u %d %x %o", &u, &a, &x, &o);
		r("rc=%d v=%u,%d,%x,%o", rc, u, a, x, o);
		return;
	case 2:
		d1 = d2 = d3 = d4 = 0;
		rc = sscanf("nan inf -INFINITY 0x1p-2", "%lf %lf %lf %lf",
		    &d1, &d2, &d3, &d4);
		r("rc=%d nan=%d inf=%d ninf=%d hex=%.17g", rc,
		    isnan(d1) != 0, isinf(d2) > 0, isinf(d3) < 0, d4);
		errno = 0;
		d1 = 0;
		rc = sscanf("1e400", "%lf", &d1);
		r(" big rc=%d inf=%d", rc, isinf(d1) != 0);
		return;
	case 3:
		memset(s1, 0, sizeof s1);
		memset(s2, 0, sizeof s2);
		rc = sscanf("abcdef", "%3[a-f]", s1);
		r("a rc=%d s=%s", rc, s1);
		rc = sscanf("]]]x", "%[]]", s2);
		r(" b rc=%d s=%s", rc, s2);
		memset(s2, 0, sizeof s2);
		rc = sscanf("ab]cd", "%[^]]", s2);
		r(" c rc=%d s=%s", rc, s2);
		s2[0] = '#';
		rc = sscanf("ABC", "%[a-z]", s2);
		r(" d rc=%d s=%s", rc, s2);
		return;
	case 4: {
		int n1 = -1, n2 = -1;
		short h = -1;
		long l = -1;
		signed char sc = -1;

		a = b = 0;
		rc = sscanf("12 34", "%d%n %d%n", &a, &n1, &b, &n2);
		r("rc=%d n1=%d n2=%d", rc, n1, n2);
		n1 = -1;
		rc = sscanf("abc", "%d%n", &a, &n1);
		r(" fail rc=%d n=%d", rc, n1);
		rc = sscanf("77", "%d%hhn", &a, &sc);
		r(" hh rc=%d sc=%d", rc, sc);
		rc = sscanf("88", "%d%hn", &a, &h);
		r(" h rc=%d h=%d", rc, h);
		rc = sscanf("99", "%d%ln", &a, &l);
		r(" l rc=%d l=%ld", rc, l);
		return;
	}
	case 5:
		c1 = c2 = 0;
		rc = sscanf("  x y", "%c %c", &c1, &c2);
		r("rc=%d c=%d,%d", rc, c1, c2);
		memset(s1, 0, sizeof s1);
		rc = sscanf("   ab", "%s", s1);
		r(" skip rc=%d s=%s", rc, s1);
		memset(s1, 0, sizeof s1);
		rc = sscanf("ab", "  %s", s1);
		r(" zero rc=%d s=%s", rc, s1);
		memset(s1, 0, sizeof s1);
		rc = sscanf("a b", "%1s", s1);
		r(" w rc=%d s=%s", rc, s1);
		return;
	case 6:
		wc = 0;
		memset(ws, 0, sizeof ws);
		rc = sscanf("A B", "%lc %ls", &wc, ws);
		r("rc=%d wc=%x ws=%x,%x", rc, (unsigned)wc, (unsigned)ws[0],
		    (unsigned)ws[1]);
		wc = 0;
		errno = 0;
		rc = sscanf("\xc3\xa9", "%lc", &wc);
		r(" hi rc=%d e=%d wc=%x", rc, errno, (unsigned)wc);
		return;
	default:
		a = -9;
		b = -8;
		rc = sscanf("", "%d", &a);
		r("empty=%d a=%d", rc, a);
		rc = sscanf("abc", "%d", &a);
		r(" fail=%d", rc);
		rc = sscanf("12x", "%d%d", &a, &b);
		r(" part=%d a=%d b=%d", rc, a, b);
		rc = sscanf("12 34", "%*d %d", &b);
		r(" sup=%d b=%d", rc, b);
		return;
	}
}

/* ---------------- stdlib conversions, sort/search ---------------- */

static void
x285_stdlib21(int i)
{
	char *e;

	switch (i) {
	case 0: {
		static const char *const v[] = { "0x1f", "0X10", "0b101",
		    "   +0x10", "-0x10", "0x", "08" };
		int j;

		for (j = 0; j < 7; j++) {
			long x;

			errno = 0;
			x = strtol(v[j], &e, 0);
			r("%d:%ld/%d/%d ", j, x, (int)(e - v[j]), errno);
		}
		errno = 0;
		r(" b2=%ld/%d", strtol("10102", &e, 2), (int)(e - "10102"));
		return;
	}
	case 1:
		errno = 0;
		r("b1=%ld e=%d end=%d", strtol("10", &e, 1), errno,
		    (int)(e - "10"));
		errno = 0;
		r(" b37=%ld e=%d end=%d", strtol("10", &e, 37), errno,
		    (int)(e - "10"));
		errno = 0;
		r(" empty=%ld end=%d", strtol("", &e, 10), (int)(e - ""));
		errno = 0;
		r(" sp=%ld end=%d", strtol("   ", &e, 10), (int)(e - "   "));
		errno = 0;
		r(" sign=%ld end=%d", strtol("+", &e, 10), (int)(e - "+"));
		errno = 0;
		r(" dd=%ld end=%d", strtol("--5", &e, 10),
		    (int)(e - "--5"));
		return;
	case 2: {
		static const char *const v[] = { "0x1p-2", "1e", ".5", "5.",
		    "infx", "nan()", "  +1.5", "1e-320", "0x.8p1", "-" };
		int j;

		for (j = 0; j < 10; j++) {
			double d;

			errno = 0;
			d = strtod(v[j], &e);
			r("%d:", j);
			if (isnan(d))
				r("nan");
			else
				r("%.17g", d);
			r("/%d/%d ", errno, (int)(e - v[j]));
		}
		return;
	}
	case 3: {
		static const char *const v[] = { "10", "0", "abc", "", "21",
		    "-5", "5x", "20" };
		int j;
		const char *er;

		for (j = 0; j < 8; j++) {
			long long x;

			er = NULL;
			errno = 0;
			x = strtonum(v[j], 0, 20, &er);
			r("%d:%lld/%s ", j, x, er ? er : "-");
		}
		return;
	}
	case 4: {
		int j;

		srandom(42);
		for (j = 0; j < 5; j++)
			r("%d ", (int)random());
		srandom(42);
		for (j = 0; j < 5; j++)
			r(" b%d", (int)random());
		srand(1);
		for (j = 0; j < 3; j++)
			r(" r%d", rand());
		r(" u1=%u", arc4random_uniform(1));
		return;
	}
	case 5: {
		unsigned short s[3];
		unsigned short *old;
		unsigned short p[7] = { 1, 2, 3, 4, 5, 6, 7 };
		long l;
		long m;
		double d;

		srand48(42);
		l = lrand48();
		m = mrand48();
		d = drand48();
		r("l=%ld m=%ld d=%.10f", l, m, d);
		srand48(7);
		s[0] = 0x1234; s[1] = 0x5678; s[2] = 0x9abc;
		old = seed48(s);
		r(" old0=%x old2=%x", old[0], old[2]);
		d = drand48();
		r(" d2=%.10f", d);
		lcong48(p);
		r(" lc=%.10f", drand48());
		return;
	}
	case 6: {
		int one[1] = { 5 };
		int eq[5] = { 2, 2, 2, 2, 2 };
		int key = 5;
		int *p;
		int j;

		qsort(one, 0, sizeof one[0], x278_icmp);
		r("z=%d ", one[0]);
		qsort(one, 1, sizeof one[0], x278_icmp);
		r(" o=%d ", one[0]);
		qsort(eq, 5, sizeof eq[0], x278_icmp);
		for (j = 0; j < 5; j++)
			r("%d", eq[j]);
		p = bsearch(&key, one, 1, sizeof one[0], x278_icmp);
		r(" hit=%d", p ? *p : -1);
		key = 4;
		p = bsearch(&key, one, 1, sizeof one[0], x278_icmp);
		r(" miss=%d", p ? *p : -1);
		key = 2;
		p = bsearch(&key, eq, 5, sizeof eq[0], x278_icmp);
		r(" dup=%d", p ? *p : -1);
		return;
	}
	default: {
		int dec, sign;
		char tmp[64];
		char *q;
		char gbuf[32];

		q = ecvt(1234.5, 6, &dec, &sign);
		snprintf(tmp, sizeof tmp, "%s", q);
		r("ec=%s,%d,%d", tmp, dec, sign);
		q = fcvt(-0.00012345, 4, &dec, &sign);
		snprintf(tmp, sizeof tmp, "%s", q);
		r(" fc=%s,%d,%d", tmp, dec, sign);
		r(" gc=%s", gcvt(3.14159, 4, gbuf));
		r(" a64=%ld", a64l(".abc"));
		r(" l64=%s", l64a(123456));
		return;
	}
	}
}

/* ---------------- environment, getopt ---------------- */

static struct option x285_lo[] = {
	{ "alpha", required_argument, NULL, 'a' },
	{ "alpine", no_argument, NULL, 'p' },
	{ "beta", optional_argument, NULL, 'b' },
	{ "gamma", no_argument, NULL, 'g' },
	{ NULL, 0, NULL, 0 }
};

static void
x285_env10(int i)
{
	switch (i) {
	case 0: {
		char *av[] = { "prog", "-a", "x", "-b", NULL };
		int o;

		optind = 1;
		opterr = 0;
		while ((o = getopt(4, av, "-ab")) != -1)
			r("%d[%s]@%d ", o,
			    o == 1 ? (optarg ? optarg : "-") : "-", optind);
		return;
	}
	case 1: {
		char *av[] = { "prog", "x", "-a", NULL };
		int o;

		optind = 1;
		opterr = 0;
		o = getopt(3, av, "+a");
		r("plus=%d ind=%d", o, optind);
		optind = 1;
		o = getopt(3, av, "a");
		r(" plain=%d ind=%d", o, optind);
		setenv("POSIXLY_CORRECT", "1", 1);
		optind = 1;
		o = getopt(3, av, "a");
		r(" posix=%d ind=%d", o, optind);
		unsetenv("POSIXLY_CORRECT");
		return;
	}
	case 2: {
		char *av[] = { "prog", "-a", NULL };
		char *av2[] = { "prog", "-z", NULL };
		int o;

		optind = 1;
		opterr = 0;
		o = getopt(2, av, ":a:");
		r("miss=%d optopt=%c", o, optopt);
		optind = 1;
		o = getopt(2, av2, ":a:");
		r(" unk=%d optopt=%c", o, optopt);
		return;
	}
	case 3: {
		char *av[] = { "prog", "--alpha=1", "--alpine", "--be=2",
		    "--gamma", "--", "-x", NULL };
		int ac = 7, o, li = -1;

		optind = 1;
		opterr = 0;
		while ((o = getopt_long(ac, av, "a:b::g", x285_lo,
		    &li)) != -1)
			r("%c[%s]@%d li=%d ", o, optarg ? optarg : "-",
			    optind, li);
		r("end=%d rest=%s", optind,
		    av[optind] ? av[optind] : "(null)");
		{
			char *av2[] = { "prog", "--al=3", NULL };
			static int fl;
			static struct option lo2[] = {
				{ "flag", no_argument, &fl, 7 },
				{ NULL, 0, NULL, 0 }
			};

			optind = 1;
			o = getopt_long(2, av2, "a:", x285_lo, &li);
			r(" amb=%c li=%d", o, li);
			fl = -1;
			optind = 1;
			o = getopt_long(2, (char *[]){ "prog", "--flag",
			    NULL }, "", lo2, &li);
			r(" flag=%d fl=%d li=%d", o, fl, li);
		}
		return;
	}
	case 4: {
		char *av[] = { "prog", "--beta", "3", NULL };
		int o, li = -1;

		optind = 1;
		opterr = 0;
		o = getopt_long(3, av, "", x285_lo, &li);
		r("o=%c arg=%s ind=%d", o, optarg ? optarg : "(null)",
		    optind);
		o = getopt_long(3, av, "", x285_lo, &li);
		r(" next=%d ind=%d rest=%s", o, optind,
		    av[optind] ? av[optind] : "(null)");
		{
			char *av2[] = { "prog", "--beta=3", NULL };

			optind = 1;
			o = getopt_long(2, av2, "", x285_lo, &li);
			r(" eq=%c arg=%s", o,
			    optarg ? optarg : "(null)");
		}
		return;
	}
	case 5: {
		char *av[] = { "prog", "-alpha", "7", "-g", "-z", NULL };
		char *av2[] = { "prog", "-a", "9", NULL };
		int o, li = -1;

		optind = 1;
		opterr = 0;
		while ((o = getopt_long_only(5, av, "a:g", x285_lo,
		    &li)) != -1)
			r("%c[%s]@%d ", o, optarg ? optarg : "-", optind);
		r("end=%d o=%d", optind, o);
		optind = 1;
		o = getopt_long_only(3, av2, "a:", x285_lo, &li);
		r(" short=%c arg=%s", o, optarg ? optarg : "-");
		return;
	}
	case 6:
		errno = 0;
		r("eq=%d e=%d", setenv("A=B", "x", 1), errno);
		errno = 0;
		r(" empty=%d e=%d", setenv("", "x", 1), errno);
		errno = 0;
		r(" unsetempty=%d e=%d", unsetenv(""), errno);
		setenv("E285", "v", 1);
		r(" kee=%d", setenv("E285", "w", 0));
		r(" val=%s", getenv("E285"));
		{
			char pv[] = "P285=z";
			char pv2[] = "P285";

			putenv(pv);
			r(" put=%s", getenv("P285"));
			putenv(pv2);
			r(" removed=%s",
			    getenv("P285") ? getenv("P285") : "(null)");
		}
		return;
	default:
		setenv("HOME", "/h", 1);
		setenv("HOMEX", "/x", 1);
		r("exact=%s", getenv("HOME"));
		r(" prefix=%s", getenv("HOM") ? getenv("HOM") : "(null)");
		r(" eq=%s", getenv("HOME=/") ? getenv("HOME=/") : "(null)");
		setenv("EMPTY", "", 1);
		r(" empty=%s", getenv("EMPTY") ? getenv("EMPTY") : "(null)");
		r(" prog=%s", getprogname() ? getprogname() : "(null)");
		setprogname("zz285");
		r(" set=%s", getprogname());
		return;
	}
}

/* ---------------- tmpfile, temp names ---------------- */

static void
x285_tmpfile9(int i)
{
	char t[L_tmpnam ? L_tmpnam : 1024];
	struct stat sb;

	switch (i) {
	case 0: {
		FILE *f = tmpfile();
		char b[16];

		if (!f) { r("open failed e=%d", errno); return; }
		r("fd=%d fstat=%d nlink=%d", fileno(f) >= 0,
		    fstat(fileno(f), &sb) == 0, (int)sb.st_nlink);
		r(" write=%d", fputs("hello", f) >= 0);
		r(" seek=%d", fseek(f, 0, SEEK_SET));
		memset(b, 0, sizeof b);
		r(" read=%s", fgets(b, sizeof b, f) ? b : "(eof)");
		r(" eof=%d", feof(f) != 0);
		r(" close=%d", fclose(f));
		return;
	}
	case 1: {
		char *p;

		setenv("TMPDIR", "/tmp", 1);
		memset(t, 0, sizeof t);
		p = tmpnam(t);
		r("same=%d exists=%d", p == t, p && access(p, F_OK) == 0);
		r(" vartmp=%d", p && strncmp(p, "/var/tmp/", 9) == 0);
		r(" len=%d", p && strlen(p) > 9);
		return;
	}
	case 2: {
		char a[1024], b[1024];
		char *p;

		setenv("TMPDIR", "/tmp", 1);
		p = tmpnam(NULL);
		snprintf(a, sizeof a, "%s", p ? p : "(null)");
		p = tmpnam(NULL);
		snprintf(b, sizeof b, "%s", p ? p : "(null)");
		r("diff=%d varta=%d vartb=%d", strcmp(a, b) != 0,
		    strncmp(a, "/var/tmp/", 9) == 0,
		    strncmp(b, "/var/tmp/", 9) == 0);
		return;
	}
	case 3: {
		char *p;
		const char *base;

		setenv("TMPDIR", "/tmp", 1);
		p = tempnam("/nonexistent-dir", "pfx");
		if (access("/var/tmp", W_OK) != 0)
			r("SKIP no /var/tmp");
		else
			r("fb=%d ", p && strncmp(p, "/var/tmp/", 9) == 0);
		free(p);
		mkdir("tdir", 0755);
		p = tempnam("tdir", "pfx");
		base = p ? x285_base(p) : "";
		r("dir=%d exists=%d pfx=%d", p &&
		    strncmp(p, "tdir/", 5) == 0, p && access(p, F_OK) != 0,
		    strncmp(base, "pfx", 3) == 0);
		free(p);
		p = tempnam(NULL, "abcdefghij");
		r(" trunc=%d", p &&
		    strncmp(x285_base(p), "abcdefghij", 10) == 0);
		free(p);
		return;
	}
	case 4: {
		int fd;
		char bad[] = "noX";
		char three[] = "aXXX";

		strcpy(t, "mk.XXXXXX");
		fd = mkstemp(t);
		r("fd=%d x=%d", fd >= 0, strstr(t, "XXXXXX") == NULL);
		if (fd >= 0) {
			r(" mode=%o nlink=%d", (unsigned)
			    (fstat(fd, &sb) == 0 ? sb.st_mode & 07777 : 0),
			    (int)sb.st_nlink);
			close(fd);
		}
		errno = 0;
		fd = mkstemp(bad);
		r(" bad=%d e=%d len=%zu pre=%d", fd >= 0, errno,
		    strlen(bad), strncmp(bad, "no", 2) == 0);
		if (fd >= 0)
			close(fd);
		errno = 0;
		fd = mkstemp(three);
		r(" three=%d e=%d len=%zu pre=%d", fd >= 0, errno,
		    strlen(three), strncmp(three, "a", 1) == 0);
		if (fd >= 0)
			close(fd);
		return;
	}
	case 5: {
		int fd;
		char sfx[] = "sfx.XXXXXX.txt";
		char clo[] = "clo.XXXXXX";
		char no[] = "/nonexistent-dir/x.XXXXXX";

		fd = mkstemps(sfx, 4);
		r("fd=%d suffix=%d", fd >= 0,
		    strcmp(sfx + strlen(sfx) - 4, ".txt") == 0);
		if (fd >= 0)
			close(fd);
		fd = mkostemp(clo, O_CLOEXEC);
		r(" clo=%d cloexec=%d", fd >= 0, fd >= 0 &&
		    (fcntl(fd, F_GETFD) & FD_CLOEXEC) != 0);
		if (fd >= 0)
			close(fd);
		errno = 0;
		fd = mkstemp(no);
		r(" enoent=%d e=%d", fd, errno);
		return;
	}
	case 6: {
		char d[] = "dt.XXXXXX";
		char bad[] = "nodir/dt.XXXXXX";
		char *p;

		p = mkdtemp(d);
		r("p=%d x=%d", p != NULL, strstr(d, "XXXXXX") == NULL);
		if (p) {
			r(" mode=%o", (unsigned)
			    (stat(d, &sb) == 0 ? sb.st_mode & 07777 : 0));
			rmdir(d);
		}
		errno = 0;
		p = mkdtemp(bad);
		r(" bad=%d e=%d", p != NULL, errno);
		return;
	}
	default: {
		char mytmp[PATH_MAX];
		char *p;

		if (!getcwd(mytmp, sizeof mytmp))
			return;
		snprintf(mytmp + strlen(mytmp),
		    sizeof mytmp - strlen(mytmp), "/mytmp");
		mkdir(mytmp, 0755);
		setenv("TMPDIR", mytmp, 1);
		memset(t, 0, sizeof t);
		p = tmpnam(t);
		r("nam=%d", p && strncmp(p, mytmp, strlen(mytmp)) == 0);
		p = tempnam(NULL, "zz");
		r(" tn=%d", p && strncmp(p, mytmp, strlen(mytmp)) == 0);
		free(p);
		unsetenv("TMPDIR");
		return;
	}
	}
}

/* ---------------- wchar conversion state ---------------- */

static void
x285_wchar13(int i)
{
	mbstate_t st;
	wchar_t wc;
	wchar_t ws[8];
	char mb[32];
	size_t k;
	const char *src;

	switch (i) {
	case 0:
		memset(&st, 0, sizeof st);
		wc = 0x1234;
		errno = 0;
		k = mbrtowc(&wc, "A", 0, &st);
		r("n0=%zd e=%d wc=%x init=%d", (ssize_t)k, errno,
		    (unsigned)wc, mbsinit(&st) != 0);
		errno = 0;
		k = mbrtowc(&wc, "", 0, &st);
		r(" z=%zd e=%d wc=%x", (ssize_t)k, errno, (unsigned)wc);
		return;
	case 1:
		memset(&st, 0, sizeof st);
		wc = 0;
		errno = 0;
		k = mbrtowc(&wc, "\xc3\xa9", 1, &st);
		r("one=%zd e=%d wc=%x init=%d", (ssize_t)k, errno,
		    (unsigned)wc, mbsinit(&st) != 0);
		errno = 0;
		k = mbrtowc(&wc, "\xc3\xa9", 2, &st);
		r(" two=%zd e=%d", (ssize_t)k, errno);
		return;
	case 2:
		memset(&st, 0, sizeof st);
		memset(mb, 0, sizeof mb);
		errno = 0;
		k = wcrtomb(mb, (wchar_t)0x7fffffff, &st);
		r("max=%zd e=%d", (ssize_t)k, errno);
		errno = 0;
		k = wcrtomb(mb, (wchar_t)0xd800, &st);
		r(" sur=%zd e=%d", (ssize_t)k, errno);
		k = wcrtomb(NULL, L'A', &st);
		r(" null=%zd init=%d", (ssize_t)k, mbsinit(&st) != 0);
		k = wcrtomb(mb, L'A', &st);
		r(" a=%zd c=%x", (ssize_t)k, (unsigned char)mb[0]);
		errno = 0;
		k = wcrtomb(mb, (wchar_t)0xff, &st);
		r(" hi=%zd e=%d", (ssize_t)k, errno);
		return;
	case 3: {
		const char *s2 = "abcdef";
		const wchar_t *w2 = L"abcdef";
		mbstate_t st2;

		memset(&st, 0, sizeof st);
		src = "abcdef";
		k = mbsnrtowcs(ws, &src, 3, 8, &st);
		r("m=%zu left=%s w=%x,%x,%x", k, src ? src : "(null)",
		    (unsigned)ws[0], (unsigned)ws[1], (unsigned)ws[2]);
		memset(&st2, 0, sizeof st2);
		k = mbsnrtowcs(NULL, &s2, 4, 0, &st2);
		r(" q=%zu left=%s", k, s2 ? s2 : "(null)");
		memset(&st, 0, sizeof st);
		k = wcsnrtombs(mb, &w2, 3, sizeof mb, &st);
		r(" w=%zu left=%x mb=%s", k, (unsigned)*w2, mb);
		return;
	}
	case 4:
		r("m=%zu", mbstowcs(NULL, "abc", 0));
		r(" w=%zu", wcstombs(NULL, L"abc", 0));
		r(" bad=%zu", mbstowcs(NULL, "\xff", 0));
		errno = 0;
		r(" part=%zu e=%d", mbstowcs(NULL, "a\xff", 0), errno);
		{
			wchar_t wi[4] = { 0x41, 0x100, 0, 0 };

			r(" whi=%zu", wcstombs(NULL, wi, 0));
		}
		return;
	case 5: {
		time_t t = 86400;
		struct tm tm;
		wchar_t wb[64];
		char out[128];

		setenv("TZ", "UTC0", 1);
		tzset();
		gmtime_r(&t, &tm);
		k = wcsftime(wb, 64, L"%a|%A|%b|%B|%Y-%m-%d %H:%M:%S|%Z",
		    &tm);
		wcstombs(out, wb, sizeof out);
		r("k=%zu b=%s", k, out);
		wb[0] = 0x1234;
		k = wcsftime(wb, 2, L"%Y", &tm);
		r(" small=%zu first=%x", k, (unsigned)wb[0]);
		return;
	}
	case 6: {
		FILE *f;
		wchar_t *buf = NULL;
		size_t sz = 0;

		f = open_wmemstream(&buf, &sz);
		if (!f) { r("open failed"); return; }
		r("init=%d", fwide(f, 0));
		r(" put=%d", fputws(L"ab", f) >= 0);
		r(" wc=%d", fwide(f, 0));
		r(" putwc=%d", fputwc(L'c', f));
		fclose(f);
		r(" sz=%zu b=%x,%x,%x", sz, (unsigned)buf[0],
		    (unsigned)buf[1], (unsigned)buf[2]);
		free(buf);
		return;
	}
	default: {
		wchar_t a[8] = L"abcdef";
		wchar_t d[8];
		wchar_t xf[32];
		wchar_t *dup;

		wmemmove(a + 2, a, 4);
		r("mv=%ls", a);
		wcscpy(d, L"xy");
		dup = wcsdup(L"zz");
		r(" dup=%d", dup != NULL);
		free(dup);
		r(" pcpy=%d", (int)(wcpcpy(d, L"ab") - d));
		r(" pncpy=%d", (int)(wcpncpy(d, L"wxyz", 2) - d));
		r(" coll=%d", wcscoll(L"ab", L"ac") < 0);
		r(" xfrm=%zu", wcsxfrm(xf, L"hello", 32));
		r(" memchr=%d", wmemchr(L"abc", L'b', 3) != NULL);
		return;
	}
	}
}

/* ---------------- locale and collation ---------------- */

static void
x285_locale19(int i)
{
	locale_t loc;
	struct lconv *lc;
	char b[128];
	ssize_t n;

	switch (i) {
	case 0:
		errno = 0;
		loc = newlocale(0, "C", NULL);
		r("zero=%d e=%d", loc != NULL, errno);
		if (loc) {
			r(" name=%s", querylocale(LC_ALL_MASK, loc));
			freelocale(loc);
		}
		errno = 0;
		loc = newlocale(LC_ALL_MASK, "", NULL);
		r(" empty=%d e=%d", loc != NULL, errno);
		if (loc)
			freelocale(loc);
		errno = 0;
		loc = newlocale(LC_ALL_MASK, "xx_YY.NOPE", NULL);
		r(" bad=%d e=%d", loc != NULL, errno);
		if (loc)
			freelocale(loc);
		return;
	case 1: {
		locale_t prev, d, p2;

		loc = newlocale(LC_ALL_MASK, "C", NULL);
		prev = uselocale(loc);
		r("prev=%d", prev == LC_GLOBAL_LOCALE);
		r(" query=%d", uselocale(NULL) == loc);
		d = duplocale(loc);
		r(" dup=%d", d != NULL);
		p2 = uselocale(d);
		r(" p2=%d", p2 == loc);
		uselocale(p2);
		freelocale(d);
		r(" global=%d", uselocale(LC_GLOBAL_LOCALE) == loc);
		freelocale(loc);
		return;
	}
	case 2:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		r("all=%s", querylocale(LC_ALL_MASK, loc));
		r(" ctype=%s num=%s time=%s", querylocale(LC_CTYPE_MASK, loc),
		    querylocale(LC_NUMERIC_MASK, loc),
		    querylocale(LC_TIME_MASK, loc));
		r(" money=%s coll=%s msg=%s mon=%s",
		    querylocale(LC_MONETARY_MASK, loc),
		    querylocale(LC_COLLATE_MASK, loc),
		    querylocale(LC_MESSAGES_MASK, loc),
		    querylocale(LC_MONETARY_MASK, loc));
		errno = 0;
		{
			const char *q = querylocale(0, loc);

			r(" zero=%s e=%d", q ? q : "(null)", errno);
		}
		freelocale(loc);
		return;
	case 3: {
		static const nl_item items[] = { ERA, ERA_D_T_FMT, ERA_T_FMT,
		    ERA_D_FMT, ALT_DIGITS, T_FMT_AMPM, D_MD_ORDER, ABDAY_1,
		    DAY_1, MON_1, ABMON_1, PM_STR, THOUSEP, RADIXCHAR,
		    CRNCYSTR };
		int j;

		for (j = 0; j < (int)(sizeof items / sizeof items[0]); j++)
			r("%d:[%s] ", j, esc(nl_langinfo(items[j])));
		return;
	}
	case 4:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		uselocale(loc);
		lc = localeconv();
		r("dp=%s ts=%s", esc(lc->decimal_point),
		    esc(lc->thousands_sep));
		r(" grouping0=%d gstr=%s frac=%d", lc->grouping[0],
		    esc(lc->grouping), lc->frac_digits);
		uselocale(LC_GLOBAL_LOCALE);
		lc = localeconv();
		r(" gdp=%s", esc(lc->decimal_point));
		freelocale(loc);
		return;
	case 5:
		n = strfmon(b, sizeof b, "%n", 1234.5);
		r("n=%zd[%s]", n, b);
		n = strfmon(b, sizeof b, "%i", 1234.5);
		r(" i=%zd[%s]", n, b);
		n = strfmon(b, sizeof b, "%+n", 1234.5);
		r(" +[%s]", b);
		n = strfmon(b, sizeof b, "%(n", -1234.5);
		r(" ([%s]", b);
		n = strfmon(b, sizeof b, "%-10n", 12.5);
		r(" -[%s]", b);
		n = strfmon(b, sizeof b, "%#n", 12.5);
		r(" #[%s]", b);
		n = strfmon(b, sizeof b, "%.0n", 12.5);
		r(" .0[%s]", b);
		errno = 0;
		n = strfmon(b, 2, "%n", 1234.5);
		r(" small=%zd e=%d", n, errno);
		return;
	case 6:
		r("a=%d A=%d sp=%d eof=%d", isalpha('a') != 0,
		    isalpha('A') != 0, isspace(' ') != 0, isalpha(EOF) != 0);
		r(" hi=%d,%d,%d", isprint((unsigned char)0x80) != 0,
		    isalpha((unsigned char)0xa0) != 0,
		    isspace((unsigned char)0xa0) != 0);
		r(" tab=%d nl=%d", isspace('\t') != 0, isspace('\n') != 0);
		r(" up=%x lo=%x upf=%x", (unsigned)toupper(0xa0),
		    (unsigned)tolower(0xa0), (unsigned)toupper(EOF));
		r(" upz=%x loz=%x", (unsigned)toupper('z'),
		    (unsigned)tolower('Z'));
		return;
	default: {
		static const int cats[] = { LC_CTYPE, LC_NUMERIC, LC_TIME,
		    LC_COLLATE, LC_MONETARY, LC_MESSAGES };
		int j;

		setlocale(LC_ALL, "C");
		for (j = 0; j < 6; j++)
			r("%s ", setlocale(cats[j], NULL));
		r(" mb=%d mblen=%d", (int)MB_CUR_MAX, mblen("ab", 2));
		r(" c=%s", setlocale(LC_ALL, "C"));
		return;
	}
	}
}

/* ---------------- glob and fnmatch edges ---------------- */

static void
x285_glob20(int i)
{
	glob_t g;

	memset(&g, 0, sizeof g);
	switch (i) {
	case 0:
		if (!mkcase()) { r("no case dir"); return; }
		x261_touch("a.c");
		x261_touch(".hidden");
		mkdir("d", 0755);
		r("a=%d", fnmatch("*.c", "a.c", 0) == 0);
		r(" b=%d", fnmatch("*", "a/b", FNM_PATHNAME) == 0);
		r(" c=%d", fnmatch("a/*", "a/b/c", FNM_PATHNAME) == 0);
		r(" d=%d", fnmatch("*", ".x", 0) == 0);
		r(" e=%d", fnmatch("*", ".x", FNM_PERIOD) == 0);
		r(" f=%d", fnmatch("[!a]", "b", 0) == 0);
		r(" g=%d", fnmatch("a\\*", "a*", 0) == 0);
		r(" h=%d", fnmatch("a\\*", "a*", FNM_NOESCAPE) == 0);
		r(" i=%d", fnmatch("", "", 0) == 0);
		r(" j=%d", fnmatch("*", "", 0) == 0);
		r(" nm=%d", FNM_NOMATCH);
		return;
	case 1:
		r("a=%d", fnmatch("[[:alpha:]]", "a", 0) == 0);
		r(" b=%d", fnmatch("[[:upper:]]", "a", 0) == 0);
		r(" c=%d", fnmatch("[[:alpha:]]", "\xe9", 0) == 0);
		r(" br=%d", fnmatch("[a-c]", "b", 0) == 0);
		r(" neg=%d", fnmatch("[^a]", "a", 0) == 0);
		r(" cf=%d", fnmatch("ABC", "abc",
#ifdef FNM_CASEFOLD
		    FNM_CASEFOLD
#else
		    0
#endif
		    ) == 0);
		r(" pn=%d", fnmatch("*", "a/.b", FNM_PATHNAME) == 0);
		return;
	case 2:
		r("a=%d", fnmatch("a\\", "a\\", 0) == 0);
		r(" b=%d", fnmatch("a\\", "a", 0) == 0);
		r(" c=%d", fnmatch("[]]", "]", 0) == 0);
		r(" d=%d", fnmatch("[]", "", 0) == 0);
		r(" e=%d", fnmatch("[!]", "a", 0) == 0);
		r(" f=%d", fnmatch("[a-]", "-", 0) == 0);
		r(" g=%d", fnmatch("[[:nope:]]", "a", 0) == 0);
		r(" h=%d", fnmatch("[[:nope:]]", "[", 0) == 0);
		r(" i=%d", fnmatch("?", "", 0) == 0);
		return;
	case 3:
		if (!mkcase()) { r("no case dir"); return; }
		x261_touch("z1");
		x261_touch("z2");
		g.gl_offs = 2;
		r("rc=%d", glob("z*", GLOB_DOOFFS, NULL, &g));
		r(" n=%zu offs=%zu", g.gl_pathc, g.gl_offs);
		r(" v0=%d v1=%d v2=%s v3=%s", g.gl_pathv[0] == NULL,
		    g.gl_pathv[1] == NULL, g.gl_pathv[2],
		    g.gl_pathv[3]);
		globfree(&g);
		return;
	case 4:
		if (!mkcase()) { r("no case dir"); return; }
		mkdir("dd", 0755);
		symlink("dd", "lnk");
		r("a rc=%d", glob("nomatch", GLOB_NOCHECK | GLOB_MARK, NULL,
		    &g));
		r(" a=%s", g.gl_pathv[0]);
		globfree(&g);
		r(" b rc=%d", glob("dd", GLOB_MARK, NULL, &g));
		r(" b=%s", g.gl_pathv[0]);
		globfree(&g);
		r(" c rc=%d", glob("lnk", GLOB_MARK, NULL, &g));
		r(" c=%s", g.gl_pathv[0]);
		globfree(&g);
		r(" d rc=%d", glob("~nouser285/x", GLOB_TILDE | GLOB_NOCHECK,
		    NULL, &g));
		r(" d=%s", g.gl_pathv[0]);
		globfree(&g);
		return;
	case 5:
		if (!mkcase()) { r("no case dir"); return; }
		x261_touch("a");
		x261_touch("b");
		x261_touch("c");
		x261_touch("{a,b}");
		r("a rc=%d", glob("{{a,b},c}", GLOB_BRACE, NULL, &g));
		{
			size_t j;

			r(" a[%zu]", g.gl_pathc);
			for (j = 0; j < g.gl_pathc; j++)
				r(" %s", g.gl_pathv[j]);
		}
		globfree(&g);
		r(" b rc=%d", glob("{a", GLOB_BRACE, NULL, &g));
		globfree(&g);
		r(" c rc=%d", glob("\\{a,b\\}", GLOB_BRACE, NULL, &g));
		{
			size_t j;

			r(" c[%zu]", g.gl_pathc);
			for (j = 0; j < g.gl_pathc; j++)
				r(" %s", g.gl_pathv[j]);
		}
		globfree(&g);
		return;
	case 6: {
		wordexp_t w;
		int rc;

		rc = wordexp("", &w, 0);
		r("empty rc=%d n=%zu", rc, rc == 0 ? w.we_wordc : 0);
		if (rc == 0)
			wordfree(&w);
		rc = wordexp("a b  c", &w, 0);
		r(" split rc=%d n=%zu", rc, rc == 0 ? w.we_wordc : 0);
		if (rc == 0) {
			size_t j;

			for (j = 0; j < w.we_wordc; j++)
				r(" [%s]", w.we_wordv[j]);
			wordfree(&w);
		}
		rc = wordexp("\"a b\" 'c d'", &w, 0);
		r(" quote rc=%d n=%zu", rc, rc == 0 ? w.we_wordc : 0);
		if (rc == 0) {
			size_t j;

			for (j = 0; j < w.we_wordc; j++)
				r(" [%s]", w.we_wordv[j]);
			wordfree(&w);
		}
		unsetenv("UNSET_X285");
		rc = wordexp("$UNSET_X285", &w, WRDE_UNDEF);
		r(" undef rc=%d", rc);
		if (rc == 0)
			wordfree(&w);
		rc = wordexp("$(echo hi)", &w, WRDE_NOCMD);
		r(" cmd rc=%d", rc);
		if (rc == 0)
			wordfree(&w);
		rc = wordexp("x`echo hi`", &w, WRDE_NOCMD);
		r(" tick rc=%d", rc);
		if (rc == 0)
			wordfree(&w);
		return;
	}
	default:
		if (!mkcase()) { r("no case dir"); return; }
		mkdir("sd", 0755);
		x261_touch("sd/f");
		symlink("sd", "slnk");
		x261_touch(".hid");
		r("a rc=%d", glob("slnk/", 0, NULL, &g));
		if (g.gl_pathc)
			r(" a=%s", g.gl_pathv[0]);
		globfree(&g);
		r(" b rc=%d", glob(".*", 0, NULL, &g));
		{
			size_t j;
			char *v[16];
			size_t k = g.gl_pathc < 16 ? g.gl_pathc : 16;

			for (j = 0; j < k; j++)
				v[j] = g.gl_pathv[j];
			qsort(v, k, sizeof v[0], x278_scmp);
			r(" b[%zu]", g.gl_pathc);
			for (j = 0; j < k; j++)
				r(" %s", v[j]);
		}
		globfree(&g);
		r(" c rc=%d", glob("slnk", GLOB_NOSORT, NULL, &g));
		r(" c=%s", g.gl_pathv[0]);
		r(" d rc=%d", glob("*.hid", GLOB_APPEND, NULL, &g));
		r(" d n=%zu", g.gl_pathc);
		globfree(&g);
		return;
	}
}

/* ---------------- time formatting ---------------- */

static void
x285_time14(int i)
{
	struct tm tm;
	char b[256];
	time_t t;
	const char *end;
	int j;

	switch (i) {
	case 0:
		x278_tmfill(&tm, 2024, 1, 29, 13, 5, 9);
		strftime(b, sizeof b, "%C|%e|%k|%l|%P|%r|%R|%T|%D|%F|%h|%n|%t|%%",
		    &tm);
		r("%s", esc(b));
		return;
	case 1:
		x278_tmfill(&tm, 2024, 1, 29, 13, 5, 9);
		strftime(b, sizeof b,
		    "%Ec|%EC|%Ex|%EX|%Ey|%EY|%Od|%Oe|%OH|%Om|%OS|%Ou|%Ow|%Oy|%Q|%",
		    &tm);
		r("%s", esc(b));
		return;
	case 2:
		setenv("TZ", "UTC0", 1);
		tzset();
		x278_tmfill(&tm, 2024, 1, 29, 13, 5, 9);
		t = mktime(&tm);
		localtime_r(&t, &tm);
		strftime(b, sizeof b, "%s|%z|%Z", &tm);
		r("utc=%s", b);
		setenv("TZ", "EST5EDT", 1);
		tzset();
		x278_tmfill(&tm, 2024, 0, 15, 12, 0, 0);
		tm.tm_isdst = -1;
		t = mktime(&tm);
		localtime_r(&t, &tm);
		strftime(b, sizeof b, "%s|%z|%Z", &tm);
		r(" est=%s", b);
		setenv("TZ", "XXX-3", 1);
		tzset();
		x278_tmfill(&tm, 2024, 5, 1, 12, 0, 0);
		tm.tm_isdst = -1;
		t = mktime(&tm);
		localtime_r(&t, &tm);
		strftime(b, sizeof b, "%z|%Z", &tm);
		r(" xxx=%s", b);
		setenv("TZ", "UTC0", 1);
		tzset();
		return;
	case 3:
		memset(&tm, 0, sizeof tm);
		end = strptime("24-02-29 13:05:09", "%y-%m-%d %H:%M:%S", &tm);
		r("a y=%d mo=%d d=%d h=%d mi=%d s=%d end=%d",
		    tm.tm_year + 1900, tm.tm_mon, tm.tm_mday, tm.tm_hour,
		    tm.tm_min, tm.tm_sec, end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("2024 2 29 1:05 PM", "%Y %m %d %I:%M %p", &tm);
		r(" b h=%d end=%d", tm.tm_hour,
		    end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("1:05 pm", "%l:%M %P", &tm);
		r(" c h=%d end=%d", tm.tm_hour,
		    end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("a\tb", "a%nb", &tm);
		r(" d end=%d", end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("2024/01/01", "%Y-%m-%d", &tm);
		r(" e null=%d", end == NULL);
		return;
	case 4:
		memset(&tm, 0, sizeof tm);
		end = strptime("2024", "%Y", &tm);
		r("a y=%d mo=%d d=%d end=%d", tm.tm_year + 1900, tm.tm_mon,
		    tm.tm_mday, end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("2024-123", "%Y-%j", &tm);
		r(" b yday=%d mday=%d mo=%d end=%d", tm.tm_yday,
		    tm.tm_mday, tm.tm_mon, end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("2024 5 3", "%Y %U %w", &tm);
		r(" c mday=%d mo=%d wday=%d end=%d", tm.tm_mday, tm.tm_mon,
		    tm.tm_wday, end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("2024 5 3", "%Y %W %w", &tm);
		r(" d mday=%d end=%d", tm.tm_mday,
		    end ? (int)strlen(end) : -1);
		return;
	case 5:
		setenv("TZ", "EST5EDT", 1);
		tzset();
		x278_tmfill(&tm, 2024, 2, 10, 2, 30, 0);
		tm.tm_isdst = -1;
		t = mktime(&tm);
		r("gap t=%lld h=%d d=%d isdst=%d", (long long)t, tm.tm_hour,
		    tm.tm_mday, tm.tm_isdst);
		x278_tmfill(&tm, 2024, 10, 3, 1, 30, 0);
		tm.tm_isdst = -1;
		t = mktime(&tm);
		r(" fold t=%lld isdst=%d", (long long)t, tm.tm_isdst);
		x278_tmfill(&tm, 2024, 10, 3, 1, 30, 0);
		tm.tm_isdst = 0;
		t = mktime(&tm);
		r(" std t=%lld isdst=%d", (long long)t, tm.tm_isdst);
		x278_tmfill(&tm, 2024, 10, 3, 1, 30, 0);
		tm.tm_isdst = 1;
		t = mktime(&tm);
		r(" dst t=%lld isdst=%d", (long long)t, tm.tm_isdst);
		setenv("TZ", "UTC0", 1);
		tzset();
		return;
	case 6: {
		static const long long ts[] = { 0, 86400, -86400,
		    2147483647LL, 2147483648LL, 4102444800LL,
		    253402300799LL };
		int k;

		setenv("TZ", "UTC0", 1);
		tzset();
		for (k = 0; k < 7; k++) {
			t = (time_t)ts[k];
			gmtime_r(&t, &tm);
			r("%d:%04d-%02d-%02d %02d:%02d:%02d w=%d y=%d ",
			    k, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
			    tm.tm_hour, tm.tm_min, tm.tm_sec, tm.tm_wday,
			    tm.tm_yday);
		}
		return;
	}
	default:
		setenv("TZ", "EST5EDT", 1);
		tzset();
		r("tz=%ld day=%d name=%s,%s", (long)timezone, daylight,
		    tzname[0], tzname[1]);
		setenv("TZ", "UTC0", 1);
		tzset();
		r(" utc=%ld day=%d name=%s", (long)timezone, daylight,
		    tzname[0]);
		setenv("TZ", "XXX-3", 1);
		tzset();
		r(" xxx=%ld name=%s", (long)timezone, tzname[0]);
		for (j = 0; j < 1; j++)
			;
		return;
	}
}

/* ---------------- ndbm edges ---------------- */

static void
x285_ndbm9(int i)
{
	char path[32];
	DBM *db;
	datum k, v, got;
	int x;

	snprintf(path, sizeof path, "n.db");
	if (!mkcase()) { r("no case dir"); return; }
	db = dbm_open(path, O_CREAT | O_RDWR, 0644);
	if (!db) { r("open failed"); return; }
	k.dptr = "k1"; k.dsize = 2;
	switch (i) {
	case 0:
		k = dbm_firstkey(db);
		r("first=%d", k.dptr != NULL);
		k = dbm_nextkey(db);
		r(" next=%d", k.dptr != NULL);
		break;
	case 1:
		v.dptr = "one"; v.dsize = 3;
		r("a=%d", dbm_store(db, k, v, DBM_INSERT));
		v.dptr = "two"; v.dsize = 3;
		r(" b=%d", dbm_store(db, k, v, DBM_INSERT));
		got = dbm_fetch(db, k);
		r(" got=%s", got.dptr ? escb(got.dptr, got.dsize) : "(null)");
		break;
	case 2:
		k.dptr = "none"; k.dsize = 4;
		got = dbm_fetch(db, k);
		r("dptr=%d size=%d err=%d", got.dptr != NULL, got.dsize,
		    dbm_error(db));
		break;
	case 3:
		k.dptr = "none"; k.dsize = 4;
		errno = 0;
		x = dbm_delete(db, k);
		r("x=%d e=%d", x, errno);
		break;
	case 4: {
		v.dptr = "x"; v.dsize = 1;
		dbm_store(db, k, v, DBM_INSERT);
		dbm_close(db);
		db = dbm_open(path, O_RDONLY, 0);
		r("re=%d", db != NULL);
		errno = 0;
		x = dbm_store(db, k, v, DBM_REPLACE);
		r(" st=%d e=%d", x, errno);
		r(" err=%d", dbm_error(db));
		dbm_clearerr(db);
		r(" clear=%d", dbm_error(db));
		got = dbm_fetch(db, k);
		r(" fetch=%s", got.dptr ? escb(got.dptr, got.dsize) :
		    "(null)");
		break;
	}
	case 5: {
		int p = -1, d;
		struct stat sb;
		int (*pagfn)(DBM *);
		void *sym;

		sym = dlsym(RTLD_DEFAULT, "dbm_pagfno");
		*(void **)(&pagfn) = sym;
		r("sym=%d", pagfn != NULL);
		if (pagfn)
			p = pagfn(db);
		d = dbm_dirfno(db);
		r(" p=%d d=%d", p >= 0, d >= 0);
		r(" pstat=%d dstat=%d", p >= 0 && fstat(p, &sb) == 0,
		    fstat(d, &sb) == 0);
		r(" same=%d", p == d);
		break;
	}
	case 6:
		k.dptr = ""; k.dsize = 0;
		v.dptr = ""; v.dsize = 0;
		r("st=%d", dbm_store(db, k, v, DBM_INSERT));
		got = dbm_fetch(db, k);
		r(" got=%d size=%d", got.dptr != NULL, got.dsize);
		k.dptr = "z";
		r(" st2=%d", dbm_store(db, k, v, DBM_INSERT));
		got = dbm_fetch(db, k);
		r(" got2=%d size=%d", got.dptr != NULL, got.dsize);
		break;
	default: {
		int j, n = 0, sum = 0;

		for (j = 0; j < 3; j++) {
			char kk[2] = { (char)('a' + j), 0 };
			char vv[2] = { (char)('1' + j), 0 };

			k.dptr = kk; k.dsize = 1;
			v.dptr = vv; v.dsize = 1;
			dbm_store(db, k, v, DBM_INSERT);
		}
		k.dptr = "b"; k.dsize = 1;
		dbm_delete(db, k);
		for (k = dbm_firstkey(db); k.dptr; k = dbm_nextkey(db)) {
			n++;
			sum += k.dptr[0];
		}
		r("n=%d sum=%d", n, sum);
		break;
	}
	}
	dbm_close(db);
}

/* ---------------- regex edges ---------------- */

static void
x285_regex20(int i)
{
	regex_t re;
	regmatch_t m[6];
	char err[128];
	char text[16];
	int rc, j;

	memset(&re, 0, sizeof re);
	switch (i) {
	case 0:
#ifdef REG_ENHANCED
		rc = regcomp(&re, "[[:alpha:]]+", REG_ENHANCED);
		r("a rc=%d hit=%d", rc,
		    rc == 0 ? regexec(&re, "abc", 0, NULL, 0) : -9);
		if (rc == 0)
			regfree(&re);
		rc = regcomp(&re, "\\d+", REG_ENHANCED);
		r(" d rc=%d hit=%d", rc,
		    rc == 0 ? regexec(&re, "123", 0, NULL, 0) : -9);
		if (rc == 0)
			regfree(&re);
#else
		r("no REG_ENHANCED");
#endif
		return;
	case 1:
		rc = regcomp(&re, "a.b", REG_NOSPEC);
		r("rc=%d dot=%d x=%d", rc, regexec(&re, "a.b", 0, NULL, 0),
		    regexec(&re, "axb", 0, NULL, 0));
		regfree(&re);
		return;
	case 2: {
		char pat[] = "abcXXX";

		re.re_endp = pat + 3;
		rc = regcomp(&re, pat, REG_PEND);
		r("rc=%d hit=%d miss=%d", rc, regexec(&re, "abc", 0, NULL,
		    0), regexec(&re, "XXX", 0, NULL, 0));
		regfree(&re);
		return;
	}
	case 3:
		regcomp(&re, "a.", 0);
		memset(text, 0, sizeof text);
		memcpy(text, "xxa\0byy", 8);
		memset(m, 0, sizeof m);
		m[0].rm_so = 2;
		m[0].rm_eo = 7;
		rc = regexec(&re, text, 1, m, REG_STARTEND);
		r("rc=%d so=%d eo=%d", rc, (int)m[0].rm_so,
		    (int)m[0].rm_eo);
		m[0].rm_so = 3;
		m[0].rm_eo = 7;
		rc = regexec(&re, text, 1, m, REG_STARTEND | REG_NOTBOL);
		r(" nb=%d so=%d eo=%d", rc, (int)m[0].rm_so,
		    (int)m[0].rm_eo);
		regfree(&re);
		return;
	case 4:
		regcomp(&re, "\\(a*\\)\\1", 0);
		r("a=%d", regexec(&re, "aaaa", 0, NULL, 0));
		r(" b=%d", regexec(&re, "aaa", 0, NULL, 0));
		regfree(&re);
		regcomp(&re, "(a)?\\1b", REG_EXTENDED);
		r(" c=%d", regexec(&re, "b", 0, NULL, 0));
		regfree(&re);
		return;
	case 5: {
		static const struct {
			const char *pat;
			int flags;
		} e[] = {
			{ "a{", REG_EXTENDED }, { "\\", 0 }, { "*a", 0 },
			{ "[a", 0 }, { "\\(a\\)\\2", 0 },
			{ "a{2,1}", REG_EXTENDED }, { "(a", REG_EXTENDED },
			{ "[z-a]", 0 }
		};

		for (j = 0; j < 8; j++) {
			memset(&re, 0, sizeof re);
			memset(err, 0, sizeof err);
			rc = regcomp(&re, e[j].pat, e[j].flags);
			regerror(rc, &re, err, sizeof err);
			r("%d:%d:%s ", j, rc, esc(err));
			if (rc == 0)
				regfree(&re);
		}
		return;
	}
	case 6:
		regcomp(&re, "(a)(b)?", REG_EXTENDED);
		for (j = 0; j < 5; j++)
			m[j].rm_so = m[j].rm_eo = -9;
		rc = regexec(&re, "a", 5, m, 0);
		r("rc=%d", rc);
		for (j = 0; j < 5; j++)
			r(" %d:%d-%d", j, (int)m[j].rm_so,
			    (int)m[j].rm_eo);
		r(" null=%d", regexec(&re, "ab", 0, NULL, 0));
		m[0].rm_so = m[0].rm_eo = -9;
		rc = regexec(&re, "ab", 1, m, 0);
		r(" one=%d %d-%d", rc, (int)m[0].rm_so, (int)m[0].rm_eo);
		regfree(&re);
		return;
	default: {
		char *(*comp)(const char *);
		int (*exe)(const char *);
		char *msg;

		*(void **)(&comp) = dlsym(RTLD_DEFAULT, "re_comp");
		*(void **)(&exe) = dlsym(RTLD_DEFAULT, "re_exec");
		r("sym=%d,%d", comp != NULL, exe != NULL);
		if (!comp || !exe)
			return;
		msg = comp("a+b");
		r(" msg=%d", msg == NULL);
		r(" hit=%d", exe("aaab"));
		r(" miss=%d", exe("xyz"));
		msg = comp("*bad");
		r(" bad=%d txt=%s", msg != NULL, msg ? esc(msg) : "-");
		msg = comp(NULL);
		r(" null=%d", msg == NULL ? -1 : 1);
		return;
	}
	}
}

/* ---------------- more RTLD_DEFAULT symbol groups ---------------- */

static void
x285_sym5(int i)
{
	static const char *const g0[] = { "ecvt", "fcvt", "gcvt", "a64l",
	    "l64a", "strtonum", "getbsize", "fmtcheck" };
	static const char *const g1[] = { "random", "srandom", "initstate",
	    "setstate", "arc4random", "arc4random_uniform", "arc4random_buf",
	    "drand48" };
	static const char *const g2[] = { "lrand48", "mrand48", "srand48",
	    "seed48", "lcong48", "rand", "srand", "random_r" };
	static const char *const g3[] = { "getopt", "getopt_long",
	    "getopt_long_only", "getopt_internal", "getprogname",
	    "setprogname", "issetugid", "getbsize" };
	static const char *const g4[] = { "tmpfile", "tmpnam", "tempnam",
	    "mkstemp", "mkstemps", "mkostemp", "mkdtemp", "mktemp" };
	static const char *const g5[] = { "getusershell", "setusershell",
	    "endusershell", "cuserid", "ttyslot", "getpass",
	    "getdomainname", "gethostname" };
	static const char *const g6[] = { "timelocal", "timeoff", "timegm",
	    "strptime", "strftime_l", "wcsftime", "clock_getres",
	    "nanosleep" };
	static const char *const g7[] = { "fparseln", "strtofflags",
	    "fflagstostr", "sys_signame", "sys_siglist", "sys_errlist",
	    "sethostname", "gettimeofday" };
	static const char *const g8[] = { "regcomp", "regexec", "regerror",
	    "regfree", "re_comp", "re_exec", "glob", "globfree" };
	static const char *const g9[] = { "fnmatch", "wordexp", "wordfree",
	    "basename", "dirname", "gmatch", "fts_open", "nftw" };
	static const char *const g10[] = { "posix_spawn", "posix_spawnp",
	    "posix_spawn_file_actions_addchdir_np",
	    "posix_spawn_file_actions_addinherit_np",
	    "posix_spawnattr_setbinpref_np",
	    "posix_spawnattr_set_persona_np", "execvP", "fexecve" };
	static const char *const g11[] = { "sigset", "sigblock",
	    "siginterrupt", "psignal", "strsignal", "sys_sigabbrev",
	    "getdate", "setjmp" };
	const char *const *v;
	int n;

	switch (i) {
	case 0: v = g0; n = 8; break;
	case 1: v = g1; n = 8; break;
	case 2: v = g2; n = 8; break;
	case 3: v = g3; n = 8; break;
	case 4: v = g4; n = 8; break;
	case 5: v = g5; n = 8; break;
	default: v = g6; n = 8; break;
	}
	r("a ");
	x265_symset(v, n);
	r(" b ");
	switch (i) {
	case 0: v = g7; break;
	case 1: v = g8; break;
	case 2: v = g9; break;
	case 3: v = g10; break;
	case 4: v = g11; break;
	case 5: v = g2; break;
	default: v = g11; break;
	}
	x265_symset(v, 8);
}

/* ---------------- exec/spawn-adjacent wrappers ---------------- */

static void
x285_spawn7(int i)
{
	char *av[5];
	char buf[128];
	int rc = 0, st = 0, fd[2], k;
	pid_t pid = -1;
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	sigset_t sd;

	switch (i) {
	case 0: {
		int f = open("in.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);

		if (f >= 0) {
			(void)!write(f, "xyz\n", 4);
			close(f);
		}
		pipe(fd);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addopen(&fa, 0, "in.txt",
		    O_RDONLY, 0);
		posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
		posix_spawn_file_actions_addclose(&fa, fd[0]);
		posix_spawn_file_actions_addclose(&fa, fd[1]);
		av[0] = "/bin/cat"; av[1] = NULL;
		rc = posix_spawn(&pid, "/bin/cat", &fa, NULL, av, environ);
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
	}
	case 1: {
		int (*fn)(posix_spawn_file_actions_t *, const char *);
		void *sym;

		sym = dlsym(RTLD_DEFAULT,
		    "posix_spawn_file_actions_addchdir_np");
		*(void **)(&fn) = sym;
		r("sym=%d", fn != NULL);
		if (!fn)
			return;
		mkdir("sub", 0755);
		pipe(fd);
		posix_spawn_file_actions_init(&fa);
		rc = fn(&fa, "sub");
		r(" chdir=%d", rc);
		posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
		posix_spawn_file_actions_addclose(&fa, fd[0]);
		posix_spawn_file_actions_addclose(&fa, fd[1]);
		av[0] = "/bin/pwd"; av[1] = NULL;
		rc = posix_spawn(&pid, "/bin/pwd", &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		close(fd[1]);
		memset(buf, 0, sizeof buf);
		k = (int)read(fd[0], buf, sizeof buf - 1);
		close(fd[0]);
		if (rc == 0)
			waitpid(pid, &st, 0);
		buf[strcspn(buf, "\n")] = 0;
		r(" rc=%d b=%s", rc, x285_base(buf));
		return;
	}
	case 2: {
		short flags = 0;

		posix_spawnattr_init(&at);
		posix_spawnattr_setpgroup(&at, 0);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
		r("get=%d", posix_spawnattr_getflags(&at, &flags));
		r(" set=%d", (flags & POSIX_SPAWN_SETPGROUP) != 0);
		pipe(fd);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
		posix_spawn_file_actions_addclose(&fa, fd[0]);
		posix_spawn_file_actions_addclose(&fa, fd[1]);
		av[0] = "/bin/sh"; av[1] = "-c";
		av[2] = "ps -o pgid= -p $$ | tr -d ' '"; av[3] = NULL;
		rc = posix_spawn(&pid, "/bin/sh", &fa, &at, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&at);
		close(fd[1]);
		memset(buf, 0, sizeof buf);
		k = (int)read(fd[0], buf, sizeof buf - 1);
		close(fd[0]);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r(" rc=%d same=%d", rc,
		    atoi(buf) == (int)pid);
		return;
	}
	case 3:
		sigemptyset(&sd);
		sigaddset(&sd, SIGUSR1);
		posix_spawnattr_init(&at);
		posix_spawnattr_setsigmask(&at, &sd);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK);
		pipe(fd);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
		posix_spawn_file_actions_addclose(&fa, fd[0]);
		posix_spawn_file_actions_addclose(&fa, fd[1]);
		av[0] = "/bin/sh"; av[1] = "-c";
		av[2] = "kill -USR1 $$; echo alive"; av[3] = NULL;
		rc = posix_spawn(&pid, "/bin/sh", &fa, &at, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&at);
		close(fd[1]);
		memset(buf, 0, sizeof buf);
		k = (int)read(fd[0], buf, sizeof buf - 1);
		close(fd[0]);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("rc=%d sig=%d ex=%d b=%s", rc,
		    WIFSIGNALED(st) ? WTERMSIG(st) : 0,
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1, esc(buf));
		return;
	case 4:
		av[0] = "/bin/true"; av[1] = NULL;
		posix_spawn_file_actions_init(&fa);
		r("dup2=%d", posix_spawn_file_actions_adddup2(&fa, 999, 1));
		r(" close=%d", posix_spawn_file_actions_addclose(&fa, 999));
		rc = posix_spawn(&pid, "/bin/true", &fa, NULL, av, environ);
		r(" spawn=%d", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawn_file_actions_init(&fa);
		r(" open=%d", posix_spawn_file_actions_addopen(&fa, 0,
		    "/nonexistent/file", O_RDONLY, 0));
		rc = posix_spawn(&pid, "/bin/true", &fa, NULL, av, environ);
		r(" spawn2=%d", rc);
		posix_spawn_file_actions_destroy(&fa);
		return;
	case 5:
		setenv("PATH", "/bin:/usr/bin", 1);
		av[0] = "sh"; av[1] = "-c"; av[2] = "exit 5"; av[3] = NULL;
		rc = posix_spawnp(&pid, "sh", NULL, NULL, av, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r("p rc=%d ex=%d", rc, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		rc = posix_spawn(&pid, "sh", NULL, NULL, av, environ);
		r(" plain=%d", rc);
		rc = posix_spawn(&pid, "/bin/sh", NULL, NULL, av, environ);
		if (rc == 0)
			waitpid(pid, &st, 0);
		r(" abs=%d", rc);
		return;
	default: {
		int f;

		f = open("noexec.sh", O_WRONLY | O_CREAT | O_TRUNC, 0755);
		if (f >= 0) {
			(void)!write(f, "echo hi\n", 8);
			close(f);
		}
		av[0] = "noexec.sh"; av[1] = NULL;
		rc = posix_spawn(&pid, "noexec.sh", NULL, NULL, av,
		    environ);
		r("noexec=%d", rc);
		if (rc == 0)
			waitpid(pid, &st, 0);
		f = open("notexec", O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (f >= 0)
			close(f);
		rc = posix_spawn(&pid, "notexec", NULL, NULL, av, environ);
		r(" eacces=%d", rc);
		pipe(fd);
		pid = fork();
		if (pid == 0) {
			close(fd[0]);
			dup2(fd[1], 2);
			close(fd[1]);
			execl("/nonexistent-xyz", "x", (char *)NULL);
			dprintf(2, "e=%d", errno);
			_exit(9);
		}
		close(fd[1]);
		memset(buf, 0, sizeof buf);
		k = (int)read(fd[0], buf, sizeof buf - 1);
		close(fd[0]);
		waitpid(pid, &st, 0);
		r(" execl=%s ex=%d", esc(buf),
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	}
	}
}

/* ---------------- registration ---------------- */

static void
c285_register(void)
{
	int i, before;

	/* C230's MAXCASES is 4096 and the C278 corpus already uses 4006:
	   exactly 90 new cases fit without touching the shared table. */
	c278_register();
	before = c183_ncases;
	for (i = 0; i < 7; i++)
		addf("printf16", i, x285_printf16);
	for (i = 0; i < 7; i++)
		addf("scanf13", i, x285_scanf13);
	for (i = 0; i < 7; i++)
		addf("stdlib21", i, x285_stdlib21);
	for (i = 0; i < 7; i++)
		addf("env10", i, x285_env10);
	for (i = 0; i < 7; i++)
		addf("tmpfile9", i, x285_tmpfile9);
	for (i = 0; i < 7; i++)
		addf("wchar13", i, x285_wchar13);
	for (i = 0; i < 7; i++)
		addf("locale19", i, x285_locale19);
	for (i = 0; i < 7; i++)
		addf("glob20", i, x285_glob20);
	for (i = 0; i < 7; i++)
		addf("time14", i, x285_time14);
	for (i = 0; i < 7; i++)
		addf("ndbm9", i, x285_ndbm9);
	for (i = 0; i < 7; i++)
		addf("regex20", i, x285_regex20);
	for (i = 0; i < 6; i++)
		addf("sym5", i, x285_sym5);
	for (i = 0; i < 7; i++)
		addf("spawn7", i, x285_spawn7);
	if (c183_ncases != before + 90) {
		fprintf(stderr, "C285: case table overflow (%d + 90 != %d)\n",
		    before, c183_ncases);
		exit(2);
	}
}

/* ---------------- main ---------------- */

/* Cases whose host value depends on the clock of the run. */
static int
c285_clock_case(const char *name)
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
c285_clock_off(long long *rt, long long *mono)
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
		fprintf(stderr, "C285: cannot create work dir\n");
		return 2;
	}
	c285_register();

	if (!check) {
		const char *only = getenv("C285_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c285.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}
	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C285: cannot open golden %s\n", argv[2]);
			rmrf(c183_wd);
			return 2;
		}
		clk_off = c285_clock_off(&clk_rt, &clk_mono);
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

				snprintf(key, sizeof key, "c285.%s",
				    c183_cases[j].name);
				if (strcmp(key, line) != 0)
					continue;
				found = 1;
				if (strncmp(host, "CRASH", 5) == 0) {
					skipped++;
					break;
				}
				if (clk_off &&
				    c285_clock_case(c183_cases[j].name)) {
					skipped++;
					printf("C285-SKIP %s host=%s guest=SKIP clock=%lld mono=%lld\n",
					    c183_cases[j].name, host, clk_rt,
					    clk_mono);
					break;
				}
				run_case(&c183_cases[j], out, sizeof out);
				if (strncmp(out, "SKIP", 4) == 0) {
					skipped++;
					printf("C285-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C285-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C285-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C285-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
