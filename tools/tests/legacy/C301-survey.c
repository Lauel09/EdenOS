/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C301: libsystem_c breadth 26.  Extends C292 with fresh corners in the
 * remaining libsystem_c families.  The C292 corpus is included unchanged
 * (C301-build.sh generates a copy with its main renamed) and its families
 * are registered first.  Usage as C230: no args prints c301.<case>=<value>
 * lines for the libc it is linked against; "--check <golden>" compares them.
 */
#include <dlfcn.h>
#include <monetary.h>
#include <search.h>
#include <spawn.h>
#include "C292-survey-inc.c"

/* ---------------- printf matrix ---------------- */

static void
x301_printf18(int i)
{
	char b[512];
	int c;

	switch (i) {
	case 0:
		c = snprintf(b, sizeof b, "%hhd|%hd|%hhu|%hu|%qd|%jd|%td|%zd",
		    (int)(signed char)-1, (int)(short)30000,
		    (int)(unsigned char)255, (int)(unsigned short)60000,
		    1234567890123LL, (intmax_t)-5, (ptrdiff_t)-7,
		    (size_t)9);
		r("rc=%d b=%s", c, b);
		return;
	case 1:
		c = snprintf(b, sizeof b,
		    "%#o|%#x|%#X|%#.0o|%#.0x|%+d|% d|%+.0d|% .0d|%05.2d|%+05d|% 05d",
		    0, 0, 0, 0, 0, 5, 5, 0, 0, 3, 3, 3);
		r("rc=%d b=%s", c, b);
		return;
	case 2:
		c = snprintf(b, sizeof b,
		    "[%10.0s][%-10.0s][%.0s][%10s][%.2s][%*.*s][%-*.*s]",
		    "abc", "abc", "abc", "abc", "abc", 6, 2, "xyz", -6, 3,
		    "xyz");
		r("rc=%d b=%s", c, b);
		return;
	case 3: {
		char cc[8];

		memset(cc, 'Z', sizeof cc);
		c = snprintf(cc, sizeof cc, "%c%c", 0, 'x');
		r("a rc=%d b0=%d b1=%d b2=%d ", c, cc[0], cc[1], cc[2]);
		c = snprintf(b, sizeof b, "[%3c][%-3c][%3lc][%-3lc]", 'A', 'B',
		    (wint_t)L'Z', (wint_t)L'y');
		r(" b rc=%d b=%s", c, b);
		return;
	}
	case 4:
		c = snprintf(b, sizeof b, "[%f][%10f][%-10f][%+f][% f][%F]",
		    (double)INFINITY, (double)-INFINITY, (double)NAN,
		    (double)INFINITY, (double)NAN, (double)NAN);
		r("a rc=%d b=%s ", c, b);
		c = snprintf(b, sizeof b, "%e|%g|%.0e|%#g|%G", -0.0, -0.0, 0.0,
		    0.0, (double)-INFINITY);
		r(" b rc=%d b=%s", c, b);
		return;
	case 5:
		c = snprintf(b, sizeof b, "%.0a|%.1a|%#.0a|%.2a|%a", 1.5, 1.5,
		    1.0, 0.1, (double)DBL_MIN);
		r("a rc=%d b=%s ", c, b);
		c = snprintf(b, sizeof b, "%La|%#La", 1.25L, 2.0L);
		r(" b rc=%d b=%s", c, b);
		return;
	default:
		memset(b, 'Q', sizeof b);
		c = snprintf(b, 5, "%s", "abcdef");
		r("a rc=%d b=%s q=%d ", c, b, b[5] == 'Q');
		c = snprintf(NULL, 0, "%d", -12345);
		r(" b rc=%d ", c);
		memset(b, 'Q', sizeof b);
		c = snprintf(b, 0, "xyz");
		r(" c rc=%d untouched=%d ", c, b[0] == 'Q');
		c = snprintf(b, 1, "xyz");
		r(" d rc=%d empty=%d", c, b[0] == 0);
		return;
	}
}

/* ---------------- scanf matrix ---------------- */

static void
x301_scanf15(int i)
{
	char buf[8], s1[16];

	switch (i) {
	case 0:
		memset(buf, 0, sizeof buf);
		r("a rc=%d b=%d,%d,%d,%d ", sscanf("abc", "%3c", buf),
		    buf[0], buf[1], buf[2], buf[3]);
		r(" b rc=%d c=%d ", sscanf(" x", "%1c", buf), buf[0]);
		r(" c rc=%d", sscanf("", "%c", buf));
		return;
	case 1: {
		int a = 0, b = 0, n1 = -1, n2 = -1, rc;

		rc = sscanf("12 34", "%d%n %d%n", &a, &n1, &b, &n2);
		r("a rc=%d a=%d b=%d n1=%d n2=%d ", rc, a, b, n1, n2);
		n1 = -1;
		rc = sscanf("abc", "%*3c%n", &n1);
		r(" b rc=%d n=%d", rc, n1);
		return;
	}
	case 2: {
		int a = 0, b = 0, c = 0, rc;

		rc = sscanf("10 20 30", "%3$d %1$d", &a, &b, &c);
		r("a rc=%d a=%d b=%d c=%d ", rc, a, b, c);
		a = b = -1;
		rc = sscanf("7 8", "%1$d %1$d", &a);
		r(" b rc=%d a=%d b=%d", rc, a, b);
		return;
	}
	case 3: {
		signed char hh = 0;
		short h = 0;
		unsigned u = 0;
		unsigned long long ull = 0;
		long long ll = 0;
		int rc;

		rc = sscanf("200 -40000 -1", "%hhd %hd %u", &hh, &h, &u);
		r("a rc=%d hh=%d h=%d u=%u ", rc, hh, h, u);
		rc = sscanf("ffffffffffffffff -9223372036854775809",
		    "%llx %lld", &ull, &ll);
		r(" b rc=%d ull=%llx ll=%lld", rc, ull, ll);
		return;
	}
	case 4: {
		double d1 = 0, d2 = 0, d3 = 0, d4 = 0;
		long double ld = 0;
		int rc;

		rc = sscanf("1e .5 5. 0x1p3", "%lf %lf %lf %lf", &d1, &d2,
		    &d3, &d4);
		r("a rc=%d %.17g %.17g %.17g %.17g ", rc, d1, d2, d3, d4);
		rc = sscanf("1.5", "%Lf", &ld);
		r(" b rc=%d %.9Lg ", rc, ld);
		rc = sscanf("nan(0x1)", "%lf", &d1);
		r(" c rc=%d isnan=%d", rc, isnan(d1));
		return;
	}
	case 5:
		memset(s1, 'Q', sizeof s1);
		s1[15] = 0;
		r("a rc=%d s=[%s] ", sscanf("ABC", "%[a-z]", s1), s1);
		r(" b rc=%d s=%s ", sscanf("xyzabc", "%[^abc]", s1), s1);
		r(" c rc=%d s=%s ", sscanf("a-b", "%[a-]", s1), s1);
		r(" d rc=%d s=%s ", sscanf("]x", "%[]]", s1), s1);
		r(" e rc=%d s=%s ", sscanf("abcdef", "%3[a-c]", s1), s1);
		r(" f rc=%d s=%s", sscanf("ab]x", "%[^]]", s1), s1);
		return;
	default: {
		int a = -1, rc;

		rc = sscanf("abc", "%d", &a);
		r("a rc=%d a=%d ", rc, a);
		a = -1;
		rc = sscanf("12abc", "%d%*s", &a);
		r(" b rc=%d a=%d ", rc, a);
		rc = sscanf("5%", "%d%%", &a);
		r(" c rc=%d a=%d ", rc, a);
		rc = sscanf("5x", "%d%%", &a);
		r(" d rc=%d a=%d ", rc, a);
		a = -1;
		rc = sscanf("  7", " %d", &a);
		r(" e rc=%d a=%d", rc, a);
		return;
	}
	}
}

/* ---------------- stdio streams ---------------- */

static int x301_funread(void *c, char *buf, int n);
static int x301_funwrite(void *c, const char *buf, int n);
static fpos_t x301_funseek(void *c, fpos_t off, int whence);
static int x301_funclose(void *c);

struct x301_mem {
	char d[64];
	int len;
	int pos;
	int reads;
	int writes;
	int seeks;
	int closes;
};

static int
x301_funread(void *c, char *buf, int n)
{
	struct x301_mem *m = c;

	m->reads++;
	if (m->pos >= m->len)
		return 0;
	if (n > m->len - m->pos)
		n = m->len - m->pos;
	memcpy(buf, m->d + m->pos, (size_t)n);
	m->pos += n;
	return n;
}

static int
x301_funwrite(void *c, const char *buf, int n)
{
	struct x301_mem *m = c;

	m->writes++;
	if (m->pos + n > (int)sizeof m->d)
		n = (int)sizeof m->d - m->pos;
	memcpy(m->d + m->pos, buf, (size_t)n);
	m->pos += n;
	if (m->pos > m->len)
		m->len = m->pos;
	return n;
}

static fpos_t
x301_funseek(void *c, fpos_t off, int whence)
{
	struct x301_mem *m = c;
	int p = (int)off;

	m->seeks++;
	if (whence == SEEK_CUR)
		p += m->pos;
	else if (whence == SEEK_END)
		p += m->len;
	if (p < 0)
		p = 0;
	if (p > (int)sizeof m->d)
		p = (int)sizeof m->d;
	m->pos = p;
	return (fpos_t)p;
}

static int
x301_funclose(void *c)
{
	struct x301_mem *m = c;

	m->closes++;
	return 0;
}

static void
x301_stdio18(int i)
{
	switch (i) {
	case 0: {
		char mb[32], rb[16];
		FILE *f;
		char *p;

		memset(mb, 0, sizeof mb);
		f = fmemopen(mb, sizeof mb, "w+");
		r("open=%d ", f != NULL);
		if (!f)
			return;
		r("wr=%zu tell=%ld ", fwrite("hello", 1, 5, f),
		    ftell(f));
		fflush(f);
		r(" visible=[%s] ", mb);
		rewind(f);
		memset(rb, 0, sizeof rb);
		p = fgets(rb, 8, f);
		r(" rd=%s tell=%ld ", p ? p : "-", ftell(f));
		fseek(f, 0, SEEK_END);
		r(" end=%ld ", ftell(f));
		fclose(f);
		r(" after=[%s]", mb);
		return;
	}
	case 1: {
		char *p = NULL;
		size_t sz = 0;
		FILE *f = open_memstream(&p, &sz);

		r("open=%d ", f != NULL);
		if (!f)
			return;
		fputs("abc", f);
		r(" before=%d/%zu ", p != NULL, sz);
		fflush(f);
		r(" after=%d/%zu ", p != NULL, sz);
		fseek(f, 1, SEEK_SET);
		fputs("Z", f);
		fclose(f);
		r(" out=%s n=%zu", p ? p : "-", sz);
		free(p);
		return;
	}
	case 2: {
		struct x301_mem m;
		FILE *f;
		char g[8];

		memset(&m, 0, sizeof m);
		memcpy(m.d, "0123456789", 10);
		m.len = 10;
		f = funopen(&m, x301_funread, x301_funwrite, x301_funseek,
		    x301_funclose);
		r("open=%d ", f != NULL);
		if (!f)
			return;
		memset(g, 0, sizeof g);
		r("rd=%zu [%s] ", fread(g, 1, 4, f), g);
		r(" seek=%d ", fseek(f, 6, SEEK_SET));
		memset(g, 0, sizeof g);
		r(" rd2=%zu [%s] ", fread(g, 1, 3, f), g);
		fclose(f);
		r(" calls r=%d w=%d s=%d c=%d pos=%d", m.reads, m.writes,
		    m.seeks, m.closes, m.pos);
		return;
	}
	case 3: {
		FILE *f = tmpfile();
		FILE *f2 = tmpfile();
		char *line = NULL;
		size_t cap = 0;
		ssize_t n;

		r("open=%d/%d ", f != NULL, f2 != NULL);
		if (!f || !f2) {
			if (f)
				fclose(f);
			if (f2)
				fclose(f2);
			return;
		}
		fputs("a\nbb\nccc", f);
		rewind(f);
		while ((n = getline(&line, &cap, f)) != -1)
			r("[%zd:%s]", n, line);
		free(line);
		line = NULL;
		cap = 0;
		fwrite("x\0y", 1, 3, f2);
		rewind(f2);
		n = getdelim(&line, &cap, 0, f2);
		r(" n=%zd len=%zu first=%c ", n, strlen(line), line[0]);
		free(line);
		line = NULL;
		cap = 0;
		n = getdelim(&line, &cap, 'z', f2);
		r(" rest=%zd [%s]", n, n > 0 ? line : "-");
		free(line);
		fclose(f);
		fclose(f2);
		return;
	}
	case 4: {
		FILE *f = tmpfile();

		r("open=%d ", f != NULL);
		if (!f)
			return;
		r("a=%d ", setvbuf(f, NULL, _IONBF, 0));
		fputs("x", f);
		r(" tell=%ld ", ftell(f));
		r(" b=%d ", setvbuf(f, NULL, _IOLBF, 0));
		fputs("y", f);
		r(" c=%d ", setvbuf(f, NULL, _IOFBF, 0));
		r(" d=%d ", fflush(NULL));
		fclose(f);
		return;
	}
	case 5: {
		FILE *f = fmemopen((void *)"abc", 3, "r");

		r("a=%d ", ungetc(EOF, f));
		r(" b=%d ", ungetc('z', f));
		r(" c=%d ", ungetc('y', f));
		r(" d=%d ", fgetc(f));
		r(" e=%d ", fgetc(f));
		r(" f=%d ", fgetc(f));
		r(" g=%d", fgetc(f));
		fclose(f);
		return;
	}
	default: {
		int fd;
		FILE *f;
		char tb[8];

		fd = open("s301.txt", O_RDWR | O_CREAT | O_TRUNC, 0644);
		(void)!write(fd, "abc", 3);
		lseek(fd, 0, SEEK_SET);
		f = fdopen(fd, "r");
		memset(tb, 0, sizeof tb);
		r("a=%d/%zu/[%s] ", f != NULL, f ? fread(tb, 1, 2, f) : 0,
		    tb);
		if (f)
			fclose(f);
		fd = open("s301.txt", O_RDONLY);
		f = fdopen(fd, "w");
		r(" b=%d ", f != NULL);
		if (f) {
			r(" wr=%d ferr=%d ", (int)fwrite("Z", 1, 1, f),
			    ferror(f));
			clearerr(f);
			r(" clr=%d ", ferror(f));
			fclose(f);
		}
		unlink("s301.txt");
		return;
	}
	}
}

/* ---------------- stdlib conversions, sort and search ---------------- */

static int
x301_cmpi(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return x < y ? -1 : x > y ? 1 : 0;
}

static int
x301_cmpstr(const void *a, const void *b)
{
	return strcmp((const char *)a, (const char *)b);
}

static int x301_tcount;

static void
x301_tcount_cb(const void *p, VISIT order, int level)
{
	(void)p;
	(void)level;
	if (order == preorder || order == leaf)
		x301_tcount++;
}

static void
x301_stdlib23(int i)
{
	char *e;
	int j;

	switch (i) {
	case 0: {
		static const struct { const char *s; int base; } v[] = {
			{ "z", 36 }, { "Z", 36 }, { "102", 2 }, { "08", 0 },
			{ "0x", 0 }, { "0x10", 16 }, { "0x10", 8 },
			{ "   +12x", 0 }, { "-0", 0 }, { "", 10 }, { "+", 10 },
			{ "  ", 10 }
		};
		const char *q;
		long l;

		for (j = 0; j < (int)(sizeof v / sizeof v[0]); j++) {
			errno = 0;
			l = strtol(v[j].s, &e, v[j].base);
			r("%d:%ld/%d/%d ", j, l, errno,
			    (int)(e - v[j].s));
		}
		q = "10";
		errno = 0;
		l = strtol(q, &e, 1);
		r(" b1=%ld e=%d end=%d ", l, errno, (int)(e - q));
		errno = 0;
		l = strtol(q, &e, 37);
		r(" b37=%ld e=%d end=%d", l, errno, (int)(e - q));
		return;
	}
	case 1: {
		static const char *const v[] = { "0x", "0x.", "1e", "1e+",
		    ".e1", "  ", "nan()", "infi", "1.5e-3x", "0x1p-2",
		    "1e9999", "-1e-9999", "0.0000000000000000001" };
		double d;

		for (j = 0; j < (int)(sizeof v / sizeof v[0]); j++) {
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
	case 2: {
		const char *s;
		long double ld;
		float f;

		s = "1.234567890123456789e-3x";
		errno = 0;
		ld = strtold(s, &e);
		r("a=%.21Lg/%d/%d ", ld, errno, (int)(e - s));
		s = "1e4000";
		errno = 0;
		ld = strtold(s, &e);
		r(" b=%.3Lg/%d ", ld, errno);
		s = "0x1.fffffep127";
		errno = 0;
		f = strtof(s, &e);
		r(" c=%.9g/%d ", (double)f, errno);
		s = "1e39";
		errno = 0;
		f = strtof(s, &e);
		r(" d=%.3g/%d", (double)f, errno);
		return;
	}
	case 3: {
		static const char *const v[] = { "", "0", "1", "/", "z",
		    "zzzzzz", "ABCDEF" };

		for (j = 0; j < (int)(sizeof v / sizeof v[0]); j++)
			r("%d:%ld ", j, a64l(v[j]));
		r(" l0=[%s] ", esc(l64a(0)));
		r(" l1=[%s] ", esc(l64a(1)));
		r(" l63=[%s] ", esc(l64a(63)));
		r(" l64=[%s] ", esc(l64a(64)));
		r(" lneg=[%s]", esc(l64a(-1)));
		return;
	}
	case 4: {
		div_t d = div(-7, 2);
		ldiv_t ld2 = ldiv(-7L, 2L);
		lldiv_t lld = lldiv(-7LL, 2LL);
		imaxdiv_t im = imaxdiv(-7, 2);

		r("%d/%d %ld/%ld %lld/%lld %jd/%jd ", d.quot, d.rem,
		    ld2.quot, ld2.rem, lld.quot, lld.rem, im.quot, im.rem);
		r(" abs=%d/%ld/%lld", abs(-3), labs(-3L), llabs(-3LL));
		return;
	}
	case 5: {
		int arr[8] = { 1, 3, 5 };
		size_t n = 3;
		int key = 3;
		int *p;
		ENTRY e, *ep;
		char *hk;

		p = lfind(&key, arr, &n, sizeof arr[0], x301_cmpi);
		r("a=%d n=%zu ", p ? *p : -1, n);
		key = 4;
		p = lsearch(&key, arr, &n, sizeof arr[0], x301_cmpi);
		r(" b=%d n=%zu last=%d ", p ? *p : -1, n, arr[n - 1]);
		key = 9;
		p = lfind(&key, arr, &n, sizeof arr[0], x301_cmpi);
		r(" c=%d ", p == NULL);
		r(" hc=%d ", hcreate(10));
		hk = strdup("k");
		e.key = hk;
		e.data = (void *)(long)1;
		ep = hsearch(e, ENTER);
		r(" ent=%d ", ep != NULL && ep->data == e.data);
		e.data = (void *)(long)2;
		ep = hsearch(e, ENTER);
		r(" dup=%d ", ep != NULL && ep->data == (void *)(long)2);
		e.key = "missing";
		ep = hsearch(e, FIND);
		r(" miss=%d", ep == NULL);
		hdestroy();
		return;
	}
	default: {
		void *root = NULL;
		static const char *const keys[] = { "m", "c", "x", "a", "z" };

		for (j = 0; j < 5; j++)
			r("%d ", tsearch(keys[j], &root, x301_cmpstr) != NULL);
		r("find=%d ", tfind("x", &root, x301_cmpstr) != NULL);
		r(" miss=%d ", tfind("q", &root, x301_cmpstr) == NULL);
		r(" del=%d ", tdelete("c", &root, x301_cmpstr) != NULL);
		x301_tcount = 0;
		twalk(root, x301_tcount_cb);
		r(" n=%d", x301_tcount);
		return;
	}
	}
}

/* ---------------- environment, getopt ---------------- */

static struct option x301_lo[] = {
	{ "alpha", required_argument, NULL, 'a' },
	{ "alpine", no_argument, NULL, 'p' },
	{ "beta", optional_argument, NULL, 'b' },
	{ "gamma", no_argument, NULL, 'g' },
	{ NULL, 0, NULL, 0 }
};

static void
x301_env12(int i)
{
	int c;

	switch (i) {
	case 0: {
		char *av[] = { "p", "-a", "1", "x", "-b", "--", "-c", NULL };
		int ac = 7;

		optind = 1;
		opterr = 0;
		while ((c = getopt(ac, av, "a:b:")) != -1)
			r("%c:%s:%d ", c, optarg ? optarg : "-", optind);
		r("end=%d rest=%s", optind, av[optind]);
		return;
	}
	case 1: {
		char *av[] = { "p", "x", "-a", "1", NULL };
		int ac = 4;

		optind = 1;
		opterr = 0;
		while ((c = getopt(ac, av, "+a:")) != -1)
			r("a%c:%s:%d ", c, optarg ? optarg : "-", optind);
		r(" end=%d ", optind);
		optind = 1;
		while ((c = getopt(ac, av, "-a:")) != -1)
			r(" b%c:%s:%d ", c, optarg ? optarg : "-", optind);
		r(" end2=%d", optind);
		return;
	}
	case 2: {
		char *av[] = { "p", "--al", "--alpha=", "--beta=", "--beta",
		    "2", "--gamma=3", NULL };
		int ac = 7;

		optind = 1;
		opterr = 0;
		while ((c = getopt_long(ac, av, "a:b::g", x301_lo,
		    NULL)) != -1)
			r("%c:%s:%d ", c, optarg ? optarg : "-", optind);
		r("end=%d", optind);
		return;
	}
	case 3: {
		char *av[] = { "p", "-alpha", "-a", "1", "--beta=2", "-gamma",
		    NULL };
		int ac = 6;

		optind = 1;
		opterr = 0;
		while ((c = getopt_long_only(ac, av, "a:b::g", x301_lo,
		    NULL)) != -1)
			r("%c:%s:%d ", c, optarg ? optarg : "-", optind);
		r("end=%d", optind);
		return;
	}
	case 4: {
		char *av[] = { "p", "-a", "1", "-x", NULL };
		char *av2[] = { "p", "-a", NULL };
		int ac = 4;

		optind = 1;
		opterr = 0;
		c = getopt(ac, av, "a:");
		r("a=%c:%s:%d ", c, optarg ? optarg : "-", optind);
		c = getopt(ac, av, "a:");
		r(" b=%c:o=%c:%d ", c, optopt, optind);
		optind = 0;
		c = getopt(ac, av, "a:");
		r(" c0=%c:%s:%d ", c, optarg ? optarg : "-", optind);
		optind = 1;
		c = getopt(2, av2, ":a:");
		r(" d=%c:o=%c:%d", c, optopt, optind);
		return;
	}
	case 5: {
		char *tok = strdup("a,a=,=x,b=1=2,,unknown=v");
		char *s = tok;
		char *val;
		char *const opts[] = { "a", "b", NULL };
		int k, j = 0;

		while ((k = getsubopt(&s, opts, &val)) != -1 && j++ < 10)
			r("%d:%s:[%s] ", k, val ? val : "-", s);
		r("end=[%s] k=%d", s ? s : "(null)", k);
		free(tok);
		return;
	}
	default: {
		static char pb[] = "C301P=xyz";

		r("s0=%d ", setenv("C301A", "one", 1));
		r(" g0=%s ", getenv("C301A") ? getenv("C301A") : "(null)");
		r(" s1=%d ", setenv("C301A", "two", 0));
		r(" g1=%s ", getenv("C301A") ? getenv("C301A") : "(null)");
		r(" s2=%d ", setenv("C301A", "two", 1));
		r(" g2=%s ", getenv("C301A") ? getenv("C301A") : "(null)");
		r(" p0=%d ", putenv(pb));
		r(" g3=%s ", getenv("C301P") ? getenv("C301P") : "(null)");
		pb[6] = 'Q';
		r(" g4=%s ", getenv("C301P") ? getenv("C301P") : "(null)");
		r(" u0=%d ", unsetenv("C301A"));
		r(" u1=%d ", unsetenv("C301A"));
		r(" g5=%s ", getenv("C301A") ? getenv("C301A") : "(null)");
		errno = 0;
		r(" bad=%d e=%d ", unsetenv("A=B"), errno);
		r(" empty=%d eq=%d", getenv("") != NULL,
		    getenv("C301P=Q") != NULL);
		return;
	}
	}
}

/* ---------------- tmp files ---------------- */

static void
x301_tmpfile11(int i)
{
	char t[PATH_MAX], t2[PATH_MAX];
	struct stat st;
	FILE *f;
	char *p;
	int fd, fl, fdfl;

	switch (i) {
	case 0:
		snprintf(t, sizeof t, "%s/noXXXXXX", c183_wd);
		errno = 0;
		fd = mkstemp(t);
		r("a fd=%d e=%d ", fd == -1, errno);
		snprintf(t, sizeof t, "%s/mid.XXXXXX.txt", c183_wd);
		errno = 0;
		fd = mkstemps(t, 4);
		r(" b fd=%d e=%d suf=%d ", fd >= 0, errno,
		    strcmp(t + strlen(t) - 4, ".txt") == 0);
		if (fd >= 0) {
			close(fd);
			unlink(t);
		}
		snprintf(t, sizeof t, "%s/x.XXXXXX", c183_wd);
		errno = 0;
		fd = mkstemps(t, 9);
		r(" c fd=%d e=%d", fd == -1, errno);
		return;
	case 1: {
		mode_t old = umask(0);

		snprintf(t, sizeof t, "%s/m1.XXXXXX", c183_wd);
		fd = mkstemp(t);
		fstat(fd, &st);
		r("a mode=%o ", st.st_mode & 07777);
		close(fd);
		unlink(t);
		snprintf(t2, sizeof t2, "%s/d1.XXXXXX", c183_wd);
		p = mkdtemp(t2);
		stat(t2, &st);
		r(" b mode=%o ", st.st_mode & 07777);
		rmdir(t2);
		umask(old);
		return;
	}
	case 2:
		if (geteuid() == 0) {
			r("SKIP euid=0");
			return;
		}
		mkdir("ro301", 0500);
		snprintf(t, sizeof t, "ro301/x.XXXXXX");
		errno = 0;
		fd = mkstemp(t);
		r("fd=%d e=%d", fd == -1, errno);
		chmod("ro301", 0700);
		rmdir("ro301");
		return;
	case 3:
		snprintf(t, sizeof t, "%s/fl.XXXXXX", c183_wd);
		fd = mkstemp(t);
		fl = fcntl(fd, F_GETFL);
		fdfl = fcntl(fd, F_GETFD);
		r("acc=%d cloexec=%d ", (fl & O_ACCMODE) == O_RDWR,
		    (fdfl & FD_CLOEXEC) != 0);
		close(fd);
		unlink(t);
		return;
	case 4: {
		DIR *d;
		struct dirent *e;
		int n = 0;

		mkdir("t4d", 0755);
		setenv("TMPDIR", "t4d", 1);
		f = tmpfile();
		r("f=%d ", f != NULL);
		if (f) {
			fd = fileno(f);
			fdfl = fcntl(fd, F_GETFD);
			fstat(fd, &st);
			r(" cloexec=%d mode=%o ", (fdfl & FD_CLOEXEC) != 0,
			    st.st_mode & 07777);
		}
		d = opendir("t4d");
		while (d && (e = readdir(d)) != NULL)
			if (strcmp(e->d_name, ".") && strcmp(e->d_name, ".."))
				n++;
		if (d)
			closedir(d);
		r(" entries=%d ", n);
		if (f)
			fclose(f);
		rmdir("t4d");
		return;
	}
	case 5: {
		char a[L_tmpnam], b2[L_tmpnam];
		char *q, *q2;

		setenv("TMPDIR", c183_wd, 1);
		p = tmpnam(a);
		r("a same=%d abs=%d ", p == a, p != NULL && p[0] == '/');
		q = tmpnam(b2);
		r(" b diff=%d base=%d ", strcmp(a, b2) != 0,
		    q && strncmp(strrchr(q, '/') + 1, "tmp.", 4) == 0);
		q = tmpnam(NULL);
		q2 = tmpnam(NULL);
		r(" c same=%d exists=%d", q == q2, q && access(q, F_OK) == 0);
		return;
	}
	default: {
		const char *dir;
		const char *base;

		setenv("TMPDIR", c183_wd, 1);
		p = tempnam(NULL, "abcdefgh");
		dir = p ? p : "";
		base = p ? strrchr(p, '/') : NULL;
		r("a pre5=%d inwd=%d ex=%d ", base != NULL &&
		    strncmp(base + 1, "abcdefgh", 8) == 0,
		    p && (strncmp(p, c183_wd, strlen(c183_wd)) == 0 ||
			strncmp(p, "/var/tmp/", 9) == 0),
		    p && access(p, F_OK) != 0);
		free(p);
		setenv("TMPDIR", "/nonexistent-c301", 1);
		p = tempnam("/nonexistent-c301", "cd");
		r(" b fallback=%d pre=%d ex=%d", p != NULL &&
		    (strncmp(p, "/tmp/", 5) == 0 ||
		     strncmp(p, "/var/tmp/", 9) == 0 ||
		     strncmp(p, "/nonexistent-c301", 18) == 0),
		    p && strncmp(strrchr(p, '/') + 1, "cd", 2) == 0,
		    p && access(p, F_OK) != 0);
		free(p);
		p = tempnam("", "ef");
		r(" c pre=%d", p != NULL &&
		    strncmp(strrchr(p, '/') + 1, "ef", 2) == 0);
		free(p);
		(void)dir;
		return;
	}
	}
}

/* ---------------- multibyte state ---------------- */

static void
x301_wchar15(int i)
{
	mbstate_t st;
	wchar_t wc;
	wchar_t w[8];
	char b[64];
	const char *s;
	const char *base;
	size_t n;

	switch (i) {
	case 0:
		memset(&st, 0, sizeof st);
		errno = 0;
		n = mbrtowc(&wc, "\xc3", 1, &st);
		r("c1=%zu/%d/%d ", n, mbsinit(&st), errno);
		n = mbrtowc(&wc, "\xa9", 1, &st);
		r(" c2=%zu/%d/%d ", n, mbsinit(&st), errno);
		if (setlocale(LC_CTYPE, "en_US.UTF-8") == NULL) {
			r(" SKIP utf8");
			return;
		}
		memset(&st, 0, sizeof st);
		n = mbrtowc(&wc, "\xc3", 1, &st);
		r(" u1=%zu/%d ", n, mbsinit(&st));
		n = mbrtowc(&wc, "\xa9", 1, &st);
		r(" u2=%zu/%x/%d", n, (unsigned)wc, mbsinit(&st));
		setlocale(LC_CTYPE, "C");
		return;
	case 1:
		memset(&st, 0, sizeof st);
		n = wcrtomb(b, L'A', &st);
		r("a=%zu/%x/%d ", n, (unsigned char)b[0], mbsinit(&st));
		n = wcrtomb(b, L'\0', &st);
		r(" b=%zu/%d/%d ", n, (int)b[0], mbsinit(&st));
		errno = 0;
		n = wcrtomb(b, (wchar_t)0x110000, &st);
		r(" c=%zu/%d/%d", n, errno, mbsinit(&st));
		return;
	case 2:
		s = "abc";
		n = mbsrtowcs(NULL, &s, 0, NULL);
		r("a=%zu s=%d ", n, s ? (int)strlen(s) : -1);
		s = "abcd";
		n = mbsrtowcs(w, &s, 2, NULL);
		r(" b=%zu rem=%s ", n, s);
		base = "ab\xffz";
		s = base;
		errno = 0;
		n = mbsrtowcs(w, &s, 4, NULL);
		r(" c=%zu off=%d e=%d", n, s ? (int)(s - base) : -1,
		    errno);
		return;
	case 3: {
		const wchar_t *ws = L"abc";

		n = wcsrtombs(NULL, &ws, 0, NULL);
		r("a=%zu ws=%d ", n, ws ? (int)wcslen(ws) : -1);
		ws = L"abcd";
		n = wcsrtombs(b, &ws, 2, NULL);
		r(" b=%zu rem=%ls ", n, ws);
		errno = 0;
		ws = L"a\xff" L"b";
		n = wcsrtombs(b, &ws, sizeof b, NULL);
		r(" c=%zu e=%d", n, errno);
		return;
	}
	case 4:
		s = "abcdef";
		n = mbsnrtowcs(w, &s, 3, 8, NULL);
		r("a=%zu rem=%s ", n, s);
		{
			const wchar_t *ws = L"abcdef";

			n = wcsnrtombs(b, &ws, 3, sizeof b, NULL);
			r(" b=%zu rem=%ls", n, ws);
		}
		return;
	case 5:
		r("a=%d %d %d ", btowc('A'), btowc(0x80), btowc(EOF));
		r(" b=%d %d %d ", wctob(L'A'), wctob((wint_t)0x100),
		    wctob(WEOF));
		r(" c=%d ", mblen("abc", 3));
		r(" d=%d ", mblen("", 1));
		errno = 0;
		r(" e=%d/%d", mblen("\xff", 1), errno);
		mbtowc(&wc, "\xc3\xa9", 2);
		r(" f=%d", (int)wc);
		return;
	default: {
		wchar_t wb[16];

		n = swprintf(wb, 16, L"%d|%ls|%.2ls|%lc", 123, L"abc",
		    L"xyz", (wint_t)L'Q');
		r("a=%zu/%ls ", n, wb);
		n = swprintf(wb, 8, L"%d%s", 123456789, L"6789");
		r(" b=%zu/%ls", n, wb);
		return;
	}
	}
}

/* ---------------- locale and collation ---------------- */

static void
x301_locale21(int i)
{
	struct lconv *lc;
	locale_t loc, d, loc2;
	char b[256];

	switch (i) {
	case 0: {
		static const nl_item items[] = { CODESET, RADIXCHAR,
		    THOUSEP, CRNCYSTR, D_T_FMT, D_FMT, T_FMT, T_FMT_AMPM,
		    AM_STR, PM_STR, YESEXPR, NOEXPR, ABDAY_1, DAY_1,
		    ABMON_1, MON_1, ERA, ALT_DIGITS };
		int j;

		for (j = 0; j < (int)(sizeof items / sizeof items[0]); j++)
			r("%d:[%s] ", j,
			    esc(nl_langinfo(items[j])));
		return;
	}
	case 1:
		if (setlocale(LC_ALL, "en_US.UTF-8") == NULL) {
			r("SKIP no en_US.UTF-8");
			return;
		}
		r("name=%s ", setlocale(LC_CTYPE, NULL));
		r(" code=%s ", esc(nl_langinfo(CODESET)));
		r(" radix=[%s] ", esc(nl_langinfo(RADIXCHAR)));
		r(" alpha=%d/%d ", isalpha((unsigned char)0xc3) != 0,
		    isalpha((unsigned char)0xa9) != 0);
		{
			wchar_t wc = 0;
			size_t n = mbstowcs(&wc, "\xc3\xa9", 1);

			r(" mb=%zu/%x ", n, (unsigned)wc);
			r(" width=%d", wcwidth(wc));
		}
		setlocale(LC_ALL, "C");
		return;
	case 2: {
		static const char *const pairs[][2] = {
			{ "a", "A" }, { "A", "a" }, { "a", "b" },
			{ "\xc3\xa4", "a" }, { "", "" }
		};
		char x1[32], x2[32];
		int j;

		for (j = 0; j < 5; j++) {
			int c = strcoll(pairs[j][0], pairs[j][1]);

			r("%d:%d ", j, c < 0 ? -1 : c > 0 ? 1 : 0);
		}
		strxfrm(x1, "a", sizeof x1);
		strxfrm(x2, "A", sizeof x2);
		r(" xa=%zu/%zu eq=%d ", strlen(x1), strlen(x2),
		    strcmp(x1, x2) == 0);
		r(" wc=%d", wcscoll(L"a", L"b"));
		return;
	}
	case 3:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		r("a=%d ", loc != NULL);
		if (!loc)
			return;
		r("q=%s %s %s ", querylocale(LC_CTYPE_MASK, loc),
		    querylocale(LC_TIME_MASK, loc),
		    querylocale(LC_MONETARY_MASK, loc));
		d = duplocale(loc);
		r(" b=%d q=%s ", d != NULL,
		    d ? querylocale(LC_COLLATE_MASK, d) : "-");
		freelocale(d);
		freelocale(loc);
		errno = 0;
		r(" c=%d e=%d ", newlocale(LC_ALL_MASK, "xx_YY", NULL) == NULL,
		    errno);
		errno = 0;
		r(" d=%d e=%d", newlocale(0, "C", NULL) == NULL, errno);
		return;
	case 4:
		loc = newlocale(LC_CTYPE_MASK, "C", NULL);
		loc2 = newlocale(LC_CTYPE_MASK, "C", NULL);
		r("a=%d ", uselocale(loc) == LC_GLOBAL_LOCALE);
		r(" b=%d ", uselocale(loc2) == loc);
		r(" c=%d ", uselocale(NULL) == loc2);
		r(" d=%d ", uselocale(LC_GLOBAL_LOCALE) == loc2);
		r(" e=%d ", uselocale(NULL) == LC_GLOBAL_LOCALE);
		r(" lower=%d/%d", tolower_l('A', loc2),
		    toupper_l('a', loc2));
		freelocale(loc);
		freelocale(loc2);
		return;
	case 5:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		lc = localeconv_l(loc);
		r("a dp=[%s] ts=[%s] ", esc(lc->decimal_point),
		    esc(lc->thousands_sep));
		r(" b cs=[%s] ics=[%s] ", esc(lc->currency_symbol),
		    esc(lc->int_curr_symbol));
		freelocale(loc);
		if (setlocale(LC_MONETARY, "en_US.UTF-8") == NULL) {
			r(" SKIP no en_US.UTF-8");
			return;
		}
		lc = localeconv();
		r(" c cs=[%s] ics=[%s] ", esc(lc->currency_symbol),
		    esc(lc->int_curr_symbol));
		r(" d fd=%d pcs=%d pss=%d", lc->frac_digits,
		    lc->p_cs_precedes, lc->p_sep_by_space);
		setlocale(LC_MONETARY, "C");
		return;
	default: {
		int n;

		n = (int)strfmon(b, sizeof b, "%n", 12.5);
		r("a=%d/%s ", n, esc(b));
		n = (int)strfmon(b, sizeof b, "%12.2n", -3.456);
		r(" b=%d/%s ", n, esc(b));
		n = (int)strfmon(b, sizeof b, "%-8.0n", 5.0);
		r(" c=%d/%s ", n, esc(b));
		n = (int)strfmon(b, sizeof b, "%i", 12.5);
		r(" d=%d/%s ", n, esc(b));
		n = (int)strfmon(b, sizeof b, "%+n", 7.0);
		r(" e=%d/%s", n, esc(b));
		return;
	}
	}
}

/* ---------------- glob ---------------- */

static void
x301_mkfile(const char *p, const char *data)
{
	FILE *f = fopen(p, "w");

	if (f) {
		fputs(data, f);
		fclose(f);
	}
}

static void
x301_globtree(void)
{
	rmrf("g301");
	mkdir("g301", 0755);
	mkdir("g301/a", 0755);
	mkdir("g301/a/b", 0755);
	mkdir("g301/a/c", 0755);
	mkdir("g301/br", 0755);
	mkdir("g301/gh", 0755);
	x301_mkfile("g301/f1", "1");
	x301_mkfile("g301/f2", "2");
	x301_mkfile("g301/x y", "3");
	x301_mkfile("g301/a/.h", "4");
	x301_mkfile("g301/br/x", "5");
	x301_mkfile("g301/gh/f", "6");
	x301_mkfile("g301/a*b", "7");
	symlink("a", "g301/sl");
	symlink("nope", "g301/dang");
}

static int x301_gerrs;

static int
x301_gerr(const char *p, int e)
{
	(void)p;
	(void)e;
	x301_gerrs++;
	return 0;
}

static int
x301_gerr_abort(const char *p, int e)
{
	(void)p;
	(void)e;
	x301_gerrs++;
	return 1;
}

static const char *
x301_gn(const char *p)
{
	return strncmp(p, "g301/", 5) == 0 ? p + 5 : p;
}

static void
x301_glist(glob_t *g)
{
	int j;

	for (j = 0; j < (int)g->gl_pathc; j++)
		r("%s,", x301_gn(g->gl_pathv[j]));
}

static void
x301_glob22(int i)
{
	glob_t g;
	int rc;

	x301_globtree();
	switch (i) {
	case 0:
		rc = glob("g301/{f1,f2}", GLOB_BRACE, NULL, &g);
		r("a rc=%d n=%zu ", rc, g.gl_pathc);
		x301_glist(&g);
		globfree(&g);
		rc = glob("g301/{a,{br,x}}/x", GLOB_BRACE, NULL, &g);
		r(" b rc=%d n=%zu ", rc, g.gl_pathc);
		x301_glist(&g);
		globfree(&g);
		rc = glob("g301/{f1}", GLOB_BRACE, NULL, &g);
		r(" c rc=%d n=%zu ", rc, g.gl_pathc);
		x301_glist(&g);
		globfree(&g);
		rc = glob("g301/{}", GLOB_BRACE, NULL, &g);
		r(" d rc=%d n=%zu", rc, g.gl_pathc);
		globfree(&g);
		return;
	case 1:
		rc = glob("g301/nope/*", GLOB_NOCHECK, NULL, &g);
		r("a rc=%d n=%zu ", rc, g.gl_pathc);
		x301_glist(&g);
		globfree(&g);
		rc = glob("g301/nope", GLOB_NOCHECK, NULL, &g);
		r(" b rc=%d n=%zu ", rc, g.gl_pathc);
		x301_glist(&g);
		globfree(&g);
		rc = glob("g301/nope*", GLOB_NOMAGIC, NULL, &g);
		r(" c rc=%d n=%zu ", rc, g.gl_pathc);
		x301_glist(&g);
		globfree(&g);
		rc = glob("g301/nope", GLOB_NOMAGIC, NULL, &g);
		r(" d rc=%d n=%zu", rc, g.gl_pathc);
		globfree(&g);
		return;
	case 2:
		setenv("HOME", "g301/gh", 1);
		rc = glob("~", GLOB_TILDE, NULL, &g);
		r("a rc=%d n=%zu ", rc, g.gl_pathc);
		x301_glist(&g);
		globfree(&g);
		rc = glob("~/f", GLOB_TILDE, NULL, &g);
		r(" b rc=%d n=%zu ", rc, g.gl_pathc);
		x301_glist(&g);
		globfree(&g);
		rc = glob("~nosuchuser301", GLOB_TILDE, NULL, &g);
		r(" c rc=%d n=%zu ", rc, g.gl_pathc);
		x301_glist(&g);
		globfree(&g);
		rc = glob("~nosuchuser301/x", GLOB_TILDE, NULL, &g);
		r(" d rc=%d n=%zu", rc, g.gl_pathc);
		globfree(&g);
		setenv("HOME", "/c183home", 1);
		return;
	case 3:
		rc = glob("g301/sl", GLOB_MARK, NULL, &g);
		r("a rc=%d v=%s ", rc, rc == 0 ? g.gl_pathv[0] : "-");
		globfree(&g);
		rc = glob("g301/f1", GLOB_MARK, NULL, &g);
		r(" b rc=%d v=%s ", rc, rc == 0 ? g.gl_pathv[0] : "-");
		globfree(&g);
		rc = glob("g301/a", GLOB_MARK, NULL, &g);
		r(" c rc=%d v=%s", rc, rc == 0 ? g.gl_pathv[0] : "-");
		globfree(&g);
		return;
	case 4:
		rc = glob("g301/a\\*b", GLOB_QUOTE, NULL, &g);
		r("a rc=%d n=%zu ", rc, g.gl_pathc);
		x301_glist(&g);
		globfree(&g);
		rc = glob("g301/a\\*b", GLOB_QUOTE | GLOB_NOESCAPE, NULL, &g);
		r(" b rc=%d n=%zu ", rc, g.gl_pathc);
		globfree(&g);
		rc = glob("g301/f\\1", GLOB_QUOTE, NULL, &g);
		r(" c rc=%d n=%zu ", rc, g.gl_pathc);
		x301_glist(&g);
		globfree(&g);
		return;
	case 5:
		memset(&g, 0, sizeof g);
		rc = glob("g301/nomatch*", GLOB_APPEND, NULL, &g);
		r("a rc=%d n=%zu ", rc, g.gl_pathc);
		rc = glob("g301/f1", GLOB_APPEND, NULL, &g);
		r(" b rc=%d n=%zu ", rc, g.gl_pathc);
		x301_glist(&g);
		globfree(&g);
		return;
	default:
		if (geteuid() == 0) {
			r("SKIP euid=0");
			return;
		}
		mkdir("g301/noread", 0755);
		x301_mkfile("g301/noread/z", "z");
		chmod("g301/noread", 0);
		x301_gerrs = 0;
		rc = glob("g301/noread/*", GLOB_ERR, x301_gerr_abort, &g);
		r("a rc=%d errs=%d n=%zu ", rc, x301_gerrs, g.gl_pathc);
		globfree(&g);
		x301_gerrs = 0;
		rc = glob("g301/noread/*", 0, x301_gerr_abort, &g);
		r(" b rc=%d errs=%d n=%zu", rc, x301_gerrs, g.gl_pathc);
		globfree(&g);
		chmod("g301/noread", 0755);
		return;
	}
}

/* ---------------- time formatting with zones ---------------- */

static void
x301_time16(int i)
{
	struct tm tm;
	char b[256];
	time_t t;
	const char *end;
	int j;

	switch (i) {
	case 0: {
		static const char *const zones[] = { "XXX-3:30",
		    "YYY+5:30", "ZZZ-0:0:30", "WWW+05:30:30" };

		for (j = 0; j < 4; j++) {
			setenv("TZ", zones[j], 1);
			tzset();
			x278_tmfill(&tm, 2024, 0, 15, 12, 0, 0);
			tm.tm_isdst = -1;
			t = mktime(&tm);
			strftime(b, sizeof b, "%z|%Z|%H:%M", &tm);
			r("%d:%s/%lld ", j, b, (long long)tm.tm_gmtoff);
		}
		setenv("TZ", "UTC0", 1);
		tzset();
		return;
	}
	case 1:
		x278_tmfill(&tm, 2024, 0, 5, 13, 4, 5);
		j = (int)strftime(b, sizeof b,
		    "%Ec|%EC|%Ex|%EX|%Ey|%EY|%Od|%Oe|%OH|%Om|%OS|%Ou|%OU|%OV|%Ow|%OW|%Oy|%Ez",
		    &tm);
		r("%d/%s", j, esc(b));
		return;
	case 2: {
		static const long long ts[] = { 1451606400LL, 1483228800LL,
		    1514764800LL, 1546300800LL, 1577836800LL,
		    1609459200LL, 1640995200LL };

		for (j = 0; j < 7; j++) {
			t = (time_t)ts[j];
			gmtime_r(&t, &tm);
			strftime(b, sizeof b, "%Y-%m-%d|%U|%W|%V|%G|%g|%j|%u",
			    &tm);
			r("%d:%s ", j, b);
		}
		return;
	}
	case 3:
		memset(&tm, 0, sizeof tm);
		end = strptime("2024 13:05:09 Jan 05", "%Y %H:%M:%S %b %d",
		    &tm);
		r("a %d-%d-%d %d:%d:%d end=%d ", tm.tm_year + 1900,
		    tm.tm_mon, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec,
		    end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("GMT", "%Z", &tm);
		r(" b end=%d ", end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("2:30 pm", "%l:%M %p", &tm);
		r(" c h=%d end=%d ", tm.tm_hour, end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("123", "%j", &tm);
		r(" d yday=%d end=%d ", tm.tm_yday,
		    end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("2024-W01-1", "%G-W%V-%u", &tm);
		r(" e y=%d m=%d d=%d end=%d ", tm.tm_year + 1900, tm.tm_mon,
		    tm.tm_mday, end ? (int)strlen(end) : -1);
		memset(&tm, 0, sizeof tm);
		end = strptime("x", "%d", &tm);
		r(" f end=%d", end == NULL);
		return;
	case 4:
		setenv("TZ", "EST5EDT", 1);
		tzset();
		x278_tmfill(&tm, 2024, 2, 10, 2, 30, 0);
		tm.tm_isdst = -1;
		t = mktime(&tm);
		r("a gap=%lld h=%d isdst=%d ", (long long)t, tm.tm_hour,
		    tm.tm_isdst);
		x278_tmfill(&tm, 2024, 2, 10, 2, 30, 0);
		tm.tm_isdst = 0;
		t = mktime(&tm);
		r(" b0=%lld h=%d ", (long long)t, tm.tm_hour);
		x278_tmfill(&tm, 2024, 2, 10, 2, 30, 0);
		tm.tm_isdst = 1;
		t = mktime(&tm);
		r(" b1=%lld h=%d ", (long long)t, tm.tm_hour);
		x278_tmfill(&tm, 2024, 10, 3, 1, 30, 0);
		tm.tm_isdst = -1;
		t = mktime(&tm);
		r(" fold=%lld h=%d isdst=%d", (long long)t, tm.tm_hour,
		    tm.tm_isdst);
		setenv("TZ", "UTC0", 1);
		tzset();
		return;
	case 5: {
		static const long long ts[] = { -1LL, -2208988800LL,
		    2147483647LL, 2147483648LL, 4102444800LL,
		    253402300799LL, 253402300800LL };

		for (j = 0; j < 7; j++) {
			t = (time_t)ts[j];
			if (gmtime_r(&t, &tm))
				r("%d:%d-%02d-%02d %02d:%02d:%02d ",
				    j, tm.tm_year + 1900, tm.tm_mon + 1,
				    tm.tm_mday, tm.tm_hour, tm.tm_min,
				    tm.tm_sec);
			else
				r("%d:null ", j);
		}
		memset(&tm, 0, sizeof tm);
		tm.tm_year = -1900;
		tm.tm_mon = 12;
		tm.tm_mday = 0;
		tm.tm_hour = 25;
		tm.tm_min = 61;
		tm.tm_sec = 61;
		r(" asc=%s", esc(asctime_r(&tm, b)));
		return;
	}
	default: {
		memset(&tm, 0, sizeof tm);
		x278_tmfill(&tm, 1969, 11, 31, 23, 59, 59);
		r("a=%lld ", (long long)timegm(&tm));
		x278_tmfill(&tm, 1900, 0, 1, 0, 0, 0);
		r(" b=%lld ", (long long)timegm(&tm));
		x278_tmfill(&tm, 2024, 0, 1, 0, 0, 0);
		tm.tm_isdst = 0;
		r(" c=%lld ", (long long)timelocal(&tm));
		r(" d=%.1f %.1f ", difftime(100, 40),
		    difftime(0, 100));
		x278_tmfill(&tm, 10000, 0, 1, 0, 0, 0);
		errno = 0;
		t = timegm(&tm);
		r(" e=%lld e=%d", (long long)t, errno);
		return;
	}
	}
}

/* ---------------- ndbm edges ---------------- */

static void
x301_ndbm12(int i)
{
	char path[PATH_MAX];
	DBM *db, *db2;
	datum k, v, f, f2;

	snprintf(path, sizeof path, "%s/nd301", c183_wd);
	switch (i) {
	case 0:
		rmrf(path);
		db = dbm_open(path, O_RDWR | O_CREAT, 0600);
		r("open=%d ", db != NULL);
		if (!db)
			return;
		k.dptr = "";
		k.dsize = 0;
		v.dptr = "";
		v.dsize = 0;
		r(" store0=%d ", dbm_store(db, k, v, DBM_INSERT));
		f = dbm_fetch(db, k);
		r(" fetch=%d n=%d", f.dptr != NULL, f.dsize);
		dbm_close(db);
		return;
	case 1:
		rmrf(path);
		db = dbm_open(path, O_RDWR | O_CREAT, 0600);
		k.dptr = "k";
		k.dsize = 1;
		v.dptr = "one";
		v.dsize = 3;
		r("a=%d ", dbm_store(db, k, v, DBM_INSERT));
		v.dptr = "two";
		r(" b=%d ", dbm_store(db, k, v, DBM_INSERT));
		f = dbm_fetch(db, k);
		r(" f=[%.*s] n=%d ", f.dsize, f.dptr ? f.dptr : "", f.dsize);
		r(" c=%d ", dbm_store(db, k, v, DBM_REPLACE));
		f = dbm_fetch(db, k);
		r(" f2=[%.*s]", f.dsize, f.dptr ? f.dptr : "");
		dbm_close(db);
		return;
	case 2:
		rmrf(path);
		db = dbm_open(path, O_RDWR | O_CREAT, 0600);
		r("open=%d ", db != NULL);
		if (!db)
			return;
		k.dptr = "nokey";
		k.dsize = 5;
		errno = 0;
		f = dbm_fetch(db, k);
		r("ptr=%d n=%d e=%d", f.dptr != NULL, f.dsize, errno);
		dbm_close(db);
		return;
	case 3: {
		static const char *const keys[] = { "a", "b", "c", "d" };
		char seen[8][8];
		int n, j;
		char *sorted[8];

		rmrf(path);
		db = dbm_open(path, O_RDWR | O_CREAT, 0600);
		for (j = 0; j < 4; j++) {
			k.dptr = (char *)keys[j];
			k.dsize = 1;
			v.dptr = (char *)keys[j];
			v.dsize = 1;
			dbm_store(db, k, v, DBM_INSERT);
		}
		n = 0;
		k = dbm_firstkey(db);
		while (k.dptr && n < 8) {
			memcpy(seen[n], k.dptr, k.dsize < 7 ? (size_t)k.dsize : 7);
			seen[n][k.dsize < 7 ? k.dsize : 7] = 0;
			n++;
			k = dbm_nextkey(db);
		}
		for (j = 0; j < n; j++)
			sorted[j] = seen[j];
		qsort(sorted, (size_t)n, sizeof sorted[0], x301_cmpstr);
		r("a n=%d [", n);
		for (j = 0; j < n; j++)
			r("%s,", sorted[j]);
		r("] ");
		k.dptr = "b";
		k.dsize = 1;
		r(" del=%d ", dbm_delete(db, k));
		n = 0;
		k = dbm_firstkey(db);
		while (k.dptr && n < 8) {
			memcpy(seen[n], k.dptr, k.dsize < 7 ? (size_t)k.dsize : 7);
			seen[n][k.dsize < 7 ? k.dsize : 7] = 0;
			n++;
			k = dbm_nextkey(db);
		}
		for (j = 0; j < n; j++)
			sorted[j] = seen[j];
		qsort(sorted, (size_t)n, sizeof sorted[0], x301_cmpstr);
		r(" b n=%d [", n);
		for (j = 0; j < n; j++)
			r("%s,", sorted[j]);
		r("]");
		dbm_close(db);
		return;
	}
	case 4:
		db = dbm_open(path, O_RDONLY, 0);
		r("open=%d ", db != NULL);
		if (!db)
			return;
		k.dptr = "new";
		k.dsize = 3;
		v.dptr = "v";
		v.dsize = 1;
		errno = 0;
		r(" store=%d e=%d ", dbm_store(db, k, v, DBM_INSERT), errno);
		r(" err=%d ", dbm_error(db));
		dbm_clearerr(db);
		r(" clr=%d ", dbm_error(db));
		k.dptr = "a";
		k.dsize = 1;
		f = dbm_fetch(db, k);
		r(" fetch=%d", f.dptr != NULL);
		dbm_close(db);
		return;
	case 5: {
		int dfd;
		struct stat st;

		db = dbm_open(path, O_RDONLY, 0);
		if (!db) {
			r("open=0");
			return;
		}
		dfd = dbm_dirfno(db);
		r("a=%d ", dfd >= 0);
		fstat(dfd, &st);
		r(" reg=%d mode=%o", S_ISREG(st.st_mode),
		    st.st_mode & 0777);
		dbm_close(db);
		return;
	}
	default:
		db = dbm_open(path, O_RDONLY, 0);
		db2 = dbm_open(path, O_RDONLY, 0);
		r("open=%d,%d ", db != NULL, db2 != NULL);
		if (!db || !db2)
			return;
		k.dptr = "a";
		k.dsize = 1;
		f = dbm_fetch(db, k);
		f2 = dbm_fetch(db2, k);
		r(" a=%d b=%d same=%d", f.dptr != NULL, f2.dptr != NULL,
		    f.dsize == f2.dsize && f.dptr && f2.dptr &&
		    memcmp(f.dptr, f2.dptr, (size_t)f.dsize) == 0);
		dbm_close(db);
		dbm_close(db2);
		return;
	}
}

/* ---------------- regex corners ---------------- */

static void
x301_regex23(int i)
{
	regex_t re;
	regmatch_t pm[4];
	char eb[128];
	int rc, j;

	switch (i) {
	case 0:
		rc = regcomp(&re, "^b", REG_NEWLINE | REG_EXTENDED);
		rc = regexec(&re, "a\nb", 1, pm, 0);
		r("a rc=%d so=%d eo=%d ", rc,
		    rc == 0 ? (int)pm[0].rm_so : -1,
		    rc == 0 ? (int)pm[0].rm_eo : -1);
		regfree(&re);
		regcomp(&re, "a.b", REG_NEWLINE | REG_EXTENDED);
		rc = regexec(&re, "a\nb", 1, pm, 0);
		r(" b rc=%d ", rc);
		regfree(&re);
		regcomp(&re, "[^x]+", REG_NEWLINE | REG_EXTENDED);
		rc = regexec(&re, "ab\ncd", 1, pm, 0);
		r(" c rc=%d eo=%d", rc, rc == 0 ? (int)pm[0].rm_eo : -1);
		regfree(&re);
		return;
	case 1:
		regcomp(&re, "^ab", REG_EXTENDED);
		r("a rc=%d ", regexec(&re, "ab", 0, NULL, 0));
		r(" b rc=%d ", regexec(&re, "ab", 0, NULL, REG_NOTBOL));
		regfree(&re);
		regcomp(&re, "ab$", REG_EXTENDED);
		r(" c rc=%d ", regexec(&re, "ab", 0, NULL, 0));
		r(" d rc=%d ", regexec(&re, "ab", 0, NULL, REG_NOTEOL));
		regfree(&re);
		regcomp(&re, "b", REG_EXTENDED);
		pm[0].rm_so = 2;
		pm[0].rm_eo = 5;
		rc = regexec(&re, "xxabyy", 0, NULL, REG_STARTEND);
		r(" e rc=%d", rc);
		regfree(&re);
		return;
	case 2: {
		static const char *const pat[] = { "[[:alpha:]]+",
		    "[[:digit:]]+", "[[.a.]]", "[[=a=]]", "[a-]", "[]a]",
		    "[^]a]", "[[:alpha:]-]+" };
		static const char *const sub[] = { "aZ9", "aZ9", "a", "b",
		    "a-", "]", "b", "a-b" };

		for (j = 0; j < 8; j++) {
			rc = regcomp(&re, pat[j], REG_EXTENDED);
			if (rc != 0) {
				r("%d:ce=%d ", j, rc);
				continue;
			}
			rc = regexec(&re, sub[j], 1, pm, 0);
			r("%d:m=%d/%d ", j, rc,
			    rc == 0 ? (int)pm[0].rm_eo : -1);
			regfree(&re);
		}
		return;
	}
	case 3:
		rc = regcomp(&re, "(a)\\1", REG_EXTENDED);
		r("a rc=%d ", rc);
		if (rc == 0) {
			rc = regexec(&re, "aa", 1, pm, 0);
			r(" m=%d so=%d eo=%d ", rc,
			    rc == 0 ? (int)pm[0].rm_so : -1,
			    rc == 0 ? (int)pm[0].rm_eo : -1);
			regfree(&re);
		}
		rc = regcomp(&re, "\\(a\\)\\1", 0);
		r(" b rc=%d ", rc);
		if (rc == 0) {
			rc = regexec(&re, "aa", 1, pm, 0);
			r(" m=%d eo=%d ", rc,
			    rc == 0 ? (int)pm[0].rm_eo : -1);
			regfree(&re);
		}
		return;
	case 4:
		rc = regcomp(&re, "a{2,1}", REG_EXTENDED);
		r("a rc=%d ", rc);
		r(" len=%zu ", regerror(rc, &re, NULL, 0));
		memset(eb, 'Q', sizeof eb);
		r(" one=%zu ", regerror(rc, &re, eb, 1));
		r(" b0=%d ", eb[0] != 0);
		r(" full=%zu ", regerror(rc, &re, eb, sizeof eb));
		r(" msg=%s", esc(eb));
		regfree(&re);
		return;
	case 5:
		regcomp(&re, "(a)(b)?", REG_EXTENDED);
		r("a rc=%d ", regexec(&re, "a", 0, NULL, 0));
		r(" b rc=%d ", regexec(&re, "a", 0, pm, 0));
		r(" c rc=%d so=%d eo=%d", regexec(&re, "ab", 1, pm, 0),
		    (int)pm[0].rm_so, (int)pm[0].rm_eo);
		regfree(&re);
		return;
	default:
		rc = regcomp(&re, "", REG_EXTENDED);
		r("a rc=%d ", rc);
		if (rc == 0) {
			rc = regexec(&re, "", 1, pm, 0);
			r(" m=%d/%d/%d ", rc, (int)pm[0].rm_so,
			    (int)pm[0].rm_eo);
			rc = regexec(&re, "x", 1, pm, 0);
			r(" m2=%d/%d/%d ", rc, (int)pm[0].rm_so,
			    (int)pm[0].rm_eo);
			regfree(&re);
		}
		r(" b=%d ", regcomp(&re, "", 0));
		regfree(&re);
		r(" c=%d ", regcomp(&re, "(", REG_EXTENDED));
		regfree(&re);
		r(" d=%d ", regcomp(&re, "a)", 0));
		regfree(&re);
		r(" e=%d ", regcomp(&re, "[z-a]", 0));
		regfree(&re);
		r(" f=%d", regcomp(&re, "*", 0));
		regfree(&re);
		return;
	}
}

/* ---------------- RTLD_DEFAULT symbol groups ---------------- */

static void
x301_syml(const char *const *names, int n)
{
	int j;

	for (j = 0; j < n; j++)
		r("%s=%d ", names[j],
		    dlsym(RTLD_DEFAULT, names[j]) != NULL);
}

static void
x301_sym7(int i)
{
	static const char *const g0[] = { "fmemopen", "open_memstream",
	    "open_wmemstream", "getline", "getdelim", "fgetln", "funopen",
	    "fgetwln", "fwide", "setlinebuf", "dprintf", "vdprintf" };
	static const char *const g1[] = { "arc4random", "arc4random_uniform",
	    "arc4random_buf", "realpath", "setproctitle", "mergesort",
	    "heapsort", "qsort_r", "mkostemp", "mkstemps", "mkdtemp",
	    "a64l", "l64a" };
	static const char *const g2[] = { "memmem", "memrchr", "strchrnul",
	    "strnstr", "strcasestr", "strsep", "stpcpy", "strlcpy",
	    "strlcat", "strmode", "strsignal", "timingsafe_bcmp" };
	static const char *const g3[] = { "wcsdup", "wcsnlen", "wcpcpy",
	    "wcpncpy", "wcscasecmp", "wcsncasecmp", "wcwidth", "wcswidth",
	    "wmemchr", "wcsftime", "open_wmemstream", "fgetwln" };
	static const char *const g4[] = { "timelocal", "timegm", "strptime",
	    "strftime_l", "clock_gettime", "timespec_get", "getdate",
	    "glob", "globfree", "wordexp" };
	static const char *const g5[] = { "dbm_open", "dbm_fetch",
	    "dbm_pagfno", "dbm_dirfno", "dbm_error", "regcomp", "regexec",
	    "regerror", "regfree", "fnmatch" };
	static const char *const g6[] = { "posix_spawn", "posix_spawnp",
	    "posix_spawn_file_actions_addopen",
	    "posix_spawn_file_actions_adddup2", "posix_spawnattr_setflags",
	    "err", "errc", "verr", "warnc", "syslog", "vsyslog", "fts_open",
	    "fts_read", "fts_children", "fts_set", "hcreate", "hsearch",
	    "lsearch", "twalk", "getsubopt", "getopt_long",
	    "getopt_long_only" };

	switch (i) {
	case 0: x301_syml(g0, 12); return;
	case 1: x301_syml(g1, 13); return;
	case 2: x301_syml(g2, 12); return;
	case 3: x301_syml(g3, 12); return;
	case 4: x301_syml(g4, 10); return;
	case 5: x301_syml(g5, 10); return;
	default: x301_syml(g6, 22); return;
	}
}

/* ---------------- spawn and exec wrappers ---------------- */

static int
x301_readfile(const char *p)
{
	FILE *f = fopen(p, "r");
	char b[64];
	size_t n;

	memset(b, 0, sizeof b);
	if (!f)
		return -1;
	n = fread(b, 1, sizeof b - 1, f);
	fclose(f);
	r("[%s]", b);
	return (int)n;
}

static void
x301_spawn9(int i)
{
	pid_t pid;
	int st = 0, rc;
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;

	switch (i) {
	case 0: {
		char *av[] = { "/bin/sh", "-c", "printf hi", NULL };
		char *ev[] = { NULL };

		unlink("sp301.txt");
		posix_spawn_file_actions_init(&fa);
		r("i=%d ", posix_spawn_file_actions_addopen(&fa, 1,
		    "sp301.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644));
		rc = posix_spawn(&pid, "/bin/sh", &fa, NULL, av, ev);
		r(" spawn=%d ", rc);
		posix_spawn_file_actions_destroy(&fa);
		if (rc == 0) {
			waitpid(pid, &st, 0);
			r(" st=%d ", WEXITSTATUS(st));
		}
		x301_readfile("sp301.txt");
		unlink("sp301.txt");
		return;
	}
	case 1: {
		int p[2];
		char b[16];
		ssize_t n;
		char *av[] = { "/bin/sh", "-c", "printf abc", NULL };
		char *ev[] = { NULL };

		memset(b, 0, sizeof b);
		pipe(p);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, p[1], 1);
		posix_spawn_file_actions_addclose(&fa, p[1]);
		rc = posix_spawn(&pid, "/bin/sh", &fa, NULL, av, ev);
		posix_spawn_file_actions_destroy(&fa);
		close(p[1]);
		n = read(p[0], b, sizeof b - 1);
		close(p[0]);
		r("rc=%d n=%zd [%s] ", rc, n, b);
		waitpid(pid, &st, 0);
		r(" st=%d", WEXITSTATUS(st));
		return;
	}
	case 2:
		posix_spawnattr_init(&at);
		r("a=%d ", posix_spawnattr_setflags(&at,
		    POSIX_SPAWN_SETPGROUP));
		r(" b=%d ", posix_spawnattr_setpgroup(&at, 0));
		r(" c=%d ", posix_spawnattr_setflags(&at, 0x4000));
		r(" d=%d", posix_spawnattr_destroy(&at));
		return;
	case 3: {
		char *av[] = { "/bin/sh", NULL };
		char *ev[] = { NULL };
		char *av2[] = { "mycmd301", NULL };
		char *ev2[] = { "PATH=pb301:/usr/bin:/bin", NULL };
		FILE *f = fopen("pb301/mycmd301", "w");

		if (f) {
			fputs("#!/bin/sh\nprintf p\n", f);
			fclose(f);
			chmod("pb301/mycmd301", 0755);
		}
		rc = posix_spawn(&pid, "/nonexistent-c301", NULL, NULL, av,
		    ev);
		r("a=%d ", rc);
		rc = posix_spawn(&pid, "pb301/mycmd301", NULL, NULL, av, ev);
		r(" b=%d ", rc);
		rc = posix_spawnp(&pid, "mycmd301", NULL, NULL, av2, ev2);
		r(" c=%d ", rc);
		if (rc == 0) {
			waitpid(pid, &st, 0);
			r(" st=%d ", WEXITSTATUS(st));
		}
		ev2[0] = "PATH=/usr/bin:/bin";
		rc = posix_spawnp(&pid, "mycmd301", NULL, NULL, av2, ev2);
		r(" d=%d", rc);
		return;
	}
	case 4: {
		char *av[] = { "sh", "-c",
		    "printf '%s|%s' \"$0\" \"$FOO\"", "custom", NULL };
		char *ev[] = { "FOO=bar", NULL };

		unlink("sp301.txt");
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addopen(&fa, 1, "sp301.txt",
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		rc = posix_spawn(&pid, "/bin/sh", &fa, NULL, av, ev);
		posix_spawn_file_actions_destroy(&fa);
		r("rc=%d ", rc);
		if (rc == 0)
			waitpid(pid, &st, 0);
		x301_readfile("sp301.txt");
		unlink("sp301.txt");
		return;
	}
	case 5: {
		char *av1[] = { (char *)self_path, "--c301-exit", "7", NULL };
		char *av2[] = { (char *)self_path, "--c301-sig", NULL };
		char *ev[] = { NULL };

		rc = posix_spawn(&pid, self_path, NULL, NULL, av1, ev);
		r("a rc=%d ", rc);
		if (rc == 0) {
			waitpid(pid, &st, 0);
			r(" ex=%d code=%d ", WIFEXITED(st),
			    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		}
		rc = posix_spawn(&pid, self_path, NULL, NULL, av2, ev);
		r(" b rc=%d ", rc);
		if (rc == 0) {
			waitpid(pid, &st, 0);
			r(" sig=%d term=%d", WIFSIGNALED(st),
			    WIFSIGNALED(st) ? WTERMSIG(st) : -1);
		}
		return;
	}
	default: {
		FILE *pf = popen("printf xy", "r");
		char b[8];
		int s4;

		memset(b, 0, sizeof b);
		r("a=%d ", system(NULL) != 0);
		r(" b=%d ", system("exit 3"));
		s4 = system("exit 4");
		r(" c=%d ", WEXITSTATUS(s4));
		r(" d=%d ", pf != NULL);
		if (pf) {
			r(" rd=%zu [%s] ", fread(b, 1, sizeof b - 1, pf), b);
			r(" cl=%d", pclose(pf));
		}
		return;
	}
	}
}

/* ---------------- syslog masks and macros ---------------- */

static void
x301_vlog(int pri, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsyslog(pri, fmt, ap);
	va_end(ap);
}

static void
x301_syslog8(int i)
{
	switch (i) {
	case 0:
		r("a=%x ", setlogmask(LOG_UPTO(LOG_WARNING)));
		r(" b=%x ", setlogmask(LOG_MASK(LOG_ERR)));
		r(" c=%x ", setlogmask(0));
		r(" d=%x ", setlogmask(LOG_UPTO(LOG_DEBUG)));
		setlogmask(LOG_UPTO(LOG_ERR));
		return;
	case 1:
		openlog("c301", LOG_PID, LOG_USER);
		syslog(LOG_INFO, "x %d", 1);
		closelog();
		openlog(NULL, LOG_NDELAY, 0);
		syslog(LOG_DEBUG, "y");
		closelog();
		r("ok");
		return;
	case 2:
		errno = ENOENT;
		openlog(NULL, LOG_NDELAY, LOG_USER);
		syslog(LOG_ERR, "%m");
		closelog();
		r("ok");
		return;
	case 3:
		openlog("c301", 0, LOG_USER);
		x301_vlog(LOG_INFO, "v %s %d", "s", 2);
		closelog();
		r("ok");
		return;
	case 4:
		openlog(NULL, 0, LOG_LOCAL0);
		setlogmask(LOG_UPTO(LOG_DEBUG));
		syslog(LOG_DEBUG, "quiet %s", "x");
		closelog();
		r("ok");
		return;
	case 5:
		r("a=%x %x %x ", LOG_MASK(LOG_EMERG), LOG_MASK(LOG_ERR),
		    LOG_UPTO(LOG_ERR));
		r(" b=%x %x %x", LOG_MASK(LOG_DEBUG), LOG_UPTO(LOG_DEBUG),
		    LOG_UPTO(LOG_INFO));
		return;
	default:
		syslog(LOG_INFO, "before openlog");
		openlog("c301", 0, LOG_USER);
		closelog();
		syslog(LOG_INFO, "after closelog");
		closelog();
		r("ok");
		return;
	}
}

/* ---------------- err and warn ---------------- */

static char x301_cap[2048];

static int
x301_capture(void (*fn)(void))
{
	int fds[2], st;
	pid_t p;
	ssize_t n, k;

	x301_cap[0] = 0;
	fflush(NULL);
	if (pipe(fds) != 0)
		return -1;
	p = fork();
	if (p == 0) {
		dup2(fds[1], 2);
		close(fds[0]);
		close(fds[1]);
		fn();
		_exit(97);
	}
	close(fds[1]);
	n = 0;
	while ((k = read(fds[0], x301_cap + n,
	    sizeof x301_cap - 1 - (size_t)n)) > 0)
		n += k;
	x301_cap[n < 0 ? 0 : n] = 0;
	close(fds[0]);
	waitpid(p, &st, 0);
	return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}

static void x301_err_exit(void) { errx(3, "ex %d", 1); }
static void x301_err_warn(void)
{
	errno = ENOENT;
	warnx("wx %d", 2);
	warn("w %d", 2);
}

static void x301_err_code(void) { errc(4, ENOENT, "ec %s", "s"); }

static void
x301_err_zero(void)
{
	errno = 0;
	err(0, "z %d", 9);
}

static void
x301_err_file(void)
{
	FILE *f = fopen("e301.txt", "w");

	err_set_file(f);
	errx(6, "tofile");
}

static void
x301_err_prog(void)
{
	setprogname("zz");
	warnx("pn");
}

static void
x301_err_e0(void)
{
	errno = 0;
	warn("e0");
	warnc(ENOENT, "wc");
}

static void
x301_err3(int i)
{
	int st;

	switch (i) {
	case 0:
		st = x301_capture(x301_err_exit);
		r("st=%d out=%s", st, esc(x301_cap));
		return;
	case 1:
		st = x301_capture(x301_err_warn);
		r("st=%d out=%s", st, esc(x301_cap));
		return;
	case 2:
		st = x301_capture(x301_err_code);
		r("st=%d out=%s", st, esc(x301_cap));
		return;
	case 3:
		st = x301_capture(x301_err_zero);
		r("st=%d out=%s", st, esc(x301_cap));
		return;
	case 4:
		st = x301_capture(x301_err_file);
		r("st=%d ", st);
		{
			FILE *f = fopen("e301.txt", "r");
			char b[128];

			memset(b, 0, sizeof b);
			if (f) {
				fread(b, 1, sizeof b - 1, f);
				fclose(f);
			}
			unlink("e301.txt");
			r("file=%s", esc(b));
		}
		return;
	case 5:
		st = x301_capture(x301_err_prog);
		r("st=%d out=%s cur=%s", st, esc(x301_cap), getprogname());
		return;
	default:
		st = x301_capture(x301_err_e0);
		r("st=%d out=%s", st, esc(x301_cap));
		return;
	}
}

/* ---------------- fts ---------------- */

static void
x301_ftstree(void)
{
	rmrf("t301");
	mkdir("t301", 0755);
	mkdir("t301/a", 0755);
	mkdir("t301/a/b", 0755);
	mkdir("t301/c", 0755);
	x301_mkfile("t301/f1", "1");
	x301_mkfile("t301/a/x", "x");
	x301_mkfile("t301/a/b/y", "y");
	symlink("a", "t301/sl");
	symlink("nope", "t301/dang");
}

static int
x301_ftscmp(const FTSENT **a, const FTSENT **b)
{
	return strcmp((*a)->fts_name, (*b)->fts_name);
}

static char
x301_ftstype(int info)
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
	case FTS_NS: return 'n';
	case FTS_NSOK: return 'o';
	case FTS_SL: return 'S';
	case FTS_SLNONE: return 'L';
	case FTS_W: return 'W';
	default: return '?';
	}
}

static void
x301_fts10(int i)
{
	char *paths[] = { "t301", NULL };
	char *bad[] = { "no-such-c301", NULL };
	FTS *ft;
	FTSENT *e;
	int n;

	x301_ftstree();
	switch (i) {
	case 0:
		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, x301_ftscmp);
		r("open=%d ", ft != NULL);
		if (!ft)
			return;
		while ((e = fts_read(ft)) != NULL) {
			if (e->fts_info == FTS_DP)
				continue;
			r("%c%d:%s ", x301_ftstype(e->fts_info),
			    e->fts_level, e->fts_name);
		}
		r(" errno=%d ", errno);
		r(" close=%d", fts_close(ft));
		return;
	case 1:
		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, x301_ftscmp);
		while ((e = fts_read(ft)) != NULL)
			if (strcmp(e->fts_name, "sl") == 0 ||
			    strcmp(e->fts_name, "dang") == 0)
				r("p:%s=%c ", e->fts_name,
				    x301_ftstype(e->fts_info));
		fts_close(ft);
		ft = fts_open(paths, FTS_LOGICAL | FTS_NOCHDIR, x301_ftscmp);
		while ((e = fts_read(ft)) != NULL)
			if (strcmp(e->fts_name, "sl") == 0 ||
			    strcmp(e->fts_name, "dang") == 0)
				r(" l:%s=%c", e->fts_name,
				    x301_ftstype(e->fts_info));
		fts_close(ft);
		return;
	case 2:
		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR |
		    FTS_NOSTAT, x301_ftscmp);
		r("open=%d ", ft != NULL);
		while ((e = fts_read(ft)) != NULL)
			if (e->fts_info != FTS_DP)
				r("%c:%s ", x301_ftstype(e->fts_info),
				    e->fts_name);
		fts_close(ft);
		return;
	case 3:
		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR |
		    FTS_SEEDOT, x301_ftscmp);
		n = 0;
		while ((e = fts_read(ft)) != NULL)
			if (e->fts_info == FTS_DOT) {
				r("%s ", e->fts_name);
				n++;
			}
		r(" n=%d", n);
		fts_close(ft);
		return;
	case 4:
		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, x301_ftscmp);
		n = 0;
		while ((e = fts_read(ft)) != NULL) {
			if (e->fts_info == FTS_D &&
			    strcmp(e->fts_name, "a") == 0)
				r("skip=%d ", fts_set(ft, e, FTS_SKIP));
			if (strcmp(e->fts_name, "x") == 0 ||
			    strcmp(e->fts_name, "b") == 0)
				n++;
		}
		r("below=%d", n);
		fts_close(ft);
		return;
	case 5:
		ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, x301_ftscmp);
		e = fts_read(ft);
		r("root=%s ", e ? e->fts_name : "-");
		e = fts_read(ft);
		if (e) {
			FTSENT *ch = fts_children(ft, 0);
			int cnt = 0;

			for (; ch; ch = ch->fts_link, cnt++)
				r("%c:%s ", x301_ftstype(ch->fts_info),
				    ch->fts_name);
			r(" n=%d", cnt);
			e->fts_number = 42;
			r(" num=%ld", e->fts_number);
		}
		fts_close(ft);
		return;
	default:
		errno = 0;
		ft = fts_open(bad, FTS_PHYSICAL, NULL);
		r("a open=%d ", ft != NULL);
		if (ft) {
			e = fts_read(ft);
			r(" rd=%d errno=%d ", e == NULL, errno);
			r(" err=%d ", fts_close(ft));
		}
		errno = 0;
		ft = fts_open(paths, FTS_PHYSICAL, NULL);
		r(" b open=%d errno=%d", ft != NULL, errno);
		if (ft) {
			e = fts_read(ft);
			r(" root=%s", e ? e->fts_name : "-");
			fts_close(ft);
		}
		return;
	}
}

/* ---------------- registration ---------------- */

static void
c301_register(void)
{
	int i, before;

	c292_register();
	before = c183_ncases;
	for (i = 0; i < 7; i++)
		addf("printf18", i, x301_printf18);
	for (i = 0; i < 7; i++)
		addf("scanf15", i, x301_scanf15);
	for (i = 0; i < 7; i++)
		addf("stdio18", i, x301_stdio18);
	for (i = 0; i < 7; i++)
		addf("stdlib23", i, x301_stdlib23);
	for (i = 0; i < 7; i++)
		addf("env12", i, x301_env12);
	for (i = 0; i < 7; i++)
		addf("tmpfile11", i, x301_tmpfile11);
	for (i = 0; i < 7; i++)
		addf("wchar15", i, x301_wchar15);
	for (i = 0; i < 7; i++)
		addf("locale21", i, x301_locale21);
	for (i = 0; i < 7; i++)
		addf("glob22", i, x301_glob22);
	for (i = 0; i < 7; i++)
		addf("time16", i, x301_time16);
	for (i = 0; i < 7; i++)
		addf("ndbm12", i, x301_ndbm12);
	for (i = 0; i < 7; i++)
		addf("regex23", i, x301_regex23);
	for (i = 0; i < 7; i++)
		addf("sym7", i, x301_sym7);
	for (i = 0; i < 7; i++)
		addf("spawn9", i, x301_spawn9);
	for (i = 0; i < 7; i++)
		addf("syslog8", i, x301_syslog8);
	for (i = 0; i < 7; i++)
		addf("err3", i, x301_err3);
	for (i = 0; i < 7; i++)
		addf("fts10", i, x301_fts10);
	if (c183_ncases != before + 119) {
		fprintf(stderr, "C301: case table overflow (%d + 119 != %d)\n",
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
	c301_register();

	if (!check) {
		const char *only = getenv("C301_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c301.%s=%s\n", c183_cases[i].name, out);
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

				snprintf(key, sizeof key, "c301.%s",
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
					printf("C301-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C301-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C301-DIFF %s host=%s guest=(missing)\n",
				    line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C301-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
