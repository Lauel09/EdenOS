/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C171: libsystem_c breadth 3 survey.
 *
 * Fork-per-case differential survey over the families C155/C168 left:
 * printf/scanf numeric and width edges, wordexp/glob flags, getopt edges,
 * fts, tsearch/qsort, regex error paths, sigset.  Without arguments it
 * prints c171.<case>=<value> lines for the libc it is linked against (the
 * macOS host golden).  With "--check <golden>" it compares one by one:
 *   C171-DIFF <case> host=<golden> guest=<value>
 *   C171-CHECK PASS|FAIL n=<golden lines> matched=<n> diffs=<n> skipped=<n>
 */
#include <errno.h>
#include <fcntl.h>
#include <fts.h>
#include <getopt.h>
#include <glob.h>
#include <langinfo.h>
#include <libgen.h>
#include <limits.h>
#include <locale.h>
#include <math.h>
#include <monetary.h>
#include <regex.h>
#include <search.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>
#include <wordexp.h>
#include <xlocale.h>

#define MAXCASES 512
#define MAXRES 2048

struct c171_case {
	const char *name;
	void (*fn)(int);
	int arg;
};

static struct c171_case c171_cases[MAXCASES];
static int c171_ncases;
static char c171_res[MAXRES];
static size_t c171_resn;

static void
r(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

static void
r(const char *fmt, ...)
{
	va_list ap;
	int n;

	if (c171_resn >= sizeof(c171_res) - 1)
		return;
	va_start(ap, fmt);
	n = vsnprintf(c171_res + c171_resn, sizeof(c171_res) - c171_resn, fmt, ap);
	va_end(ap);
	if (n > 0)
		c171_resn += (size_t)n < sizeof(c171_res) - c171_resn
		    ? (size_t)n : sizeof(c171_res) - c171_resn - 1;
}

static const char *
esc(const char *s)
{
	static char bufs[8][1024];
	static int slot;
	char *out = bufs[slot = (slot + 1) & 7];
	size_t o = 0;

	if (!s)
		return "(null)";
	for (; *s && o < 1024 - 8; s++) {
		unsigned char c = (unsigned char)*s;

		if (c == '\\' || c == '=')
			out[o++] = '\\', out[o++] = (char)c;
		else if (c == '\n')
			out[o++] = '\\', out[o++] = 'n';
		else if (c == '\t')
			out[o++] = '\\', out[o++] = 't';
		else if (c < 0x20 || c >= 0x7f)
			o += (size_t)snprintf(out + o, 1024 - o, "\\x%02x", c);
		else
			out[o++] = (char)c;
	}
	out[o] = 0;
	return out;
}

static void
add(const char *name, void (*fn)(int), int arg)
{
	if (c171_ncases >= MAXCASES)
		return;
	c171_cases[c171_ncases].name = name;
	c171_cases[c171_ncases].fn = fn;
	c171_cases[c171_ncases].arg = arg;
	c171_ncases++;
}

static void
addf(const char *prefix, int idx, void (*fn)(int))
{
	char name[64];

	snprintf(name, sizeof(name), "%s.%d", prefix, idx);
	add(strdup(name), fn, idx);
}

/* ---------------- printf ---------------- */

enum { P_INT, P_UINT, P_LONG, P_ULL, P_DBL, P_LDBL, P_STR, P_CHR, P_PTR };

struct pcase {
	const char *fmt;
	int kind;
	long long i;
	unsigned long long u;
	long double d;
	const char *s;
};

static const struct pcase pcases[] = {
	{ "%d", P_INT, 0, 0, 0, 0 },
	{ "%d", P_INT, INT_MIN, 0, 0, 0 },
	{ "%d", P_INT, INT_MAX, 0, 0, 0 },
	{ "%5d|", P_INT, 42, 0, 0, 0 },
	{ "%-5d|", P_INT, 42, 0, 0, 0 },
	{ "%05d", P_INT, -42, 0, 0, 0 },
	{ "%+d", P_INT, 0, 0, 0, 0 },
	{ "% d", P_INT, 7, 0, 0, 0 },
	{ "%#d", P_INT, 7, 0, 0, 0 },
	{ "%.0d", P_INT, 0, 0, 0, 0 },
	{ "%u", P_UINT, 0, 0, 0, 0 },
	{ "%u", P_UINT, 0, UINT_MAX, 0, 0 },
	{ "%o", P_UINT, 0, 8, 0, 0 },
	{ "%#o", P_UINT, 0, 0, 0, 0 },
	{ "%#o", P_UINT, 0, 8, 0, 0 },
	{ "%#.0o", P_UINT, 0, 0, 0, 0 },
	{ "%#.0x", P_UINT, 0, 0, 0, 0 },
	{ "%x", P_UINT, 0, 0xdead, 0, 0 },
	{ "%X", P_UINT, 0, 0xdead, 0, 0 },
	{ "%#X", P_UINT, 0, 0, 0, 0 },
	{ "%hhd", P_INT, 300, 0, 0, 0 },
	{ "%hd", P_INT, 70000, 0, 0, 0 },
	{ "%ld", P_LONG, LONG_MIN, 0, 0, 0 },
	{ "%lld", P_ULL, LLONG_MIN, 0, 0, 0 },
	{ "%zd", P_LONG, -1, 0, 0, 0 },
	{ "%td", P_LONG, -1, 0, 0, 0 },
	{ "%jd", P_ULL, LLONG_MAX, 0, 0, 0 },
	{ "%.0f", P_DBL, 0, 0, 0.5, 0 },
	{ "%.0f", P_DBL, 0, 0, 1.5, 0 },
	{ "%.0f", P_DBL, 0, 0, 2.5, 0 },
	{ "%.1f", P_DBL, 0, 0, -0.0, 0 },
	{ "%.2e", P_DBL, 0, 0, 1.0, 0 },
	{ "%.3g", P_DBL, 0, 0, 123456789.0, 0 },
	{ "%g", P_DBL, 0, 0, 1e-300, 0 },
	{ "%f", P_DBL, 0, 0, 1e300, 0 },
	{ "%a", P_DBL, 0, 0, 1.0, 0 },
	{ "%a", P_DBL, 0, 0, 0.1, 0 },
	{ "%.3a", P_DBL, 0, 0, -2.5, 0 },
	{ "%A", P_DBL, 0, 0, 1.0, 0 },
	{ "%10.2f|", P_DBL, 0, 0, 3.14159, 0 },
	{ "%-10.2e|", P_DBL, 0, 0, 3.14159, 0 },
	{ "%+010.3f", P_DBL, 0, 0, -3.14159, 0 },
	{ "%#.0f", P_DBL, 0, 0, 3.0, 0 },
	{ "%#g", P_DBL, 0, 0, 1.0, 0 },
	{ "%Lf", P_LDBL, 0, 0, 1.25L, 0 },
	{ "%La", P_LDBL, 0, 0, 1.0L, 0 },
	{ "%s", P_STR, 0, 0, 0, "abc" },
	{ "%.3s", P_STR, 0, 0, 0, "abcdef" },
	{ "%10.3s|", P_STR, 0, 0, 0, "abcdef" },
	{ "%-10s|", P_STR, 0, 0, 0, "ab" },
	{ "%c", P_CHR, 'x', 0, 0, 0 },
	{ "%5c|", P_CHR, 'x', 0, 0, 0 },
	{ "%-5c|", P_CHR, 'x', 0, 0, 0 },
	{ "%p", P_PTR, 0, 0x1234, 0, 0 },
	{ "%%", P_INT, 0, 0, 0, 0 },
	{ "%.5d", P_INT, 42, 0, 0, 0 },
	{ "%.0d", P_INT, 0, 0, 0, 0 },
	{ "%.0o", P_UINT, 0, 0, 0, 0 },
	{ "%08.3d", P_INT, 42, 0, 0, 0 },
	{ "%+u", P_UINT, 0, 7, 0, 0 },
	{ "% u", P_UINT, 0, 7, 0, 0 },
	{ "%05s|", P_STR, 0, 0, 0, "ab" },
	{ "%hhd", P_INT, 128, 0, 0, 0 },
	{ "%hhd", P_INT, -129, 0, 0, 0 },
	{ "%hd", P_INT, 32768, 0, 0, 0 },
	{ "%#.0f", P_DBL, 0, 0, 0.0, 0 },
	{ "%#.0e", P_DBL, 0, 0, 1.0, 0 },
	{ "%.0f", P_DBL, 0, 0, 0.5, 0 },
	{ "%.0f", P_DBL, 0, 0, 3.5, 0 },
	{ "%a", P_DBL, 0, 0, 2.2250738585072014e-308 / 2, 0 },
	{ "%e", P_DBL, 0, 0, 2.2250738585072014e-308, 0 },
	{ "%g", P_DBL, 0, 0, 4.9406564584124654e-324, 0 },
	{ "%f", P_DBL, 0, 0, INFINITY, 0 },
	{ "%F", P_DBL, 0, 0, NAN, 0 },
	{ "%e", P_DBL, 0, 0, -INFINITY, 0 },
	{ "%+f", P_DBL, 0, 0, NAN, 0 },
	{ "%f", P_DBL, 0, 0, -0.0, 0 },
	{ "%g", P_DBL, 0, 0, -0.0, 0 },
	{ "%a", P_DBL, 0, 0, -0.0, 0 },
	{ "%.200f", P_DBL, 0, 0, 0.1, 0 },
	{ "%.100e", P_DBL, 0, 0, 1.0, 0 },
	{ "%Lg", P_LDBL, 0, 0, 1.0L / 3, 0 },
	{ "%10.10d", P_INT, 42, 0, 0, 0 },
};

static int
pcall(const struct pcase *p, char *buf, size_t cap)
{
	switch (p->kind) {
	case P_INT: return snprintf(buf, cap, p->fmt, (int)p->i);
	case P_UINT: return snprintf(buf, cap, p->fmt, (unsigned)p->u);
	case P_LONG: return snprintf(buf, cap, p->fmt, (long)p->i);
	case P_ULL: return snprintf(buf, cap, p->fmt, p->i < 0 ? (long long)p->i : (long long)p->u);
	case P_DBL: return snprintf(buf, cap, p->fmt, (double)p->d);
	case P_LDBL: return snprintf(buf, cap, p->fmt, p->d);
	case P_STR: return snprintf(buf, cap, p->fmt, p->s);
	case P_CHR: return snprintf(buf, cap, p->fmt, (int)p->i);
	case P_PTR: return snprintf(buf, cap, p->fmt, (void *)(uintptr_t)p->u);
	}
	return -99;
}

#define NPCASES ((int)(sizeof(pcases) / sizeof(pcases[0])))

static void
case_printf(int i)
{
	char buf[512];
	int rc, e;

	if (i < 0 || i >= NPCASES)
		return;
	errno = 0;
	rc = pcall(&pcases[i], buf, sizeof buf);
	e = errno;
	r("fmt=[%s] out=[%s] rc=%d errno=%d", pcases[i].fmt, esc(buf), rc, e);
}

static void
case_printf_star(int i)
{
	char buf[128];
	int rc, e;

	errno = 0;
	switch (i) {
	case 0: rc = snprintf(buf, sizeof buf, "%*d", 6, 42); break;
	case 1: rc = snprintf(buf, sizeof buf, "%*d", -6, 42); break;
	case 2: rc = snprintf(buf, sizeof buf, "%.*d", 4, 42); break;
	case 3: rc = snprintf(buf, sizeof buf, "%.*d", 0, 0); break;
	case 4: rc = snprintf(buf, sizeof buf, "%*.*s", 8, 2, "abcdef"); break;
	case 5: rc = snprintf(buf, sizeof buf, "%*.*f", 9, 2, 1.5); break;
	default: return;
	}
	e = errno;
	r("i=%d out=[%s] rc=%d errno=%d", i, esc(buf), rc, e);
}

static void
case_printf_pos(int i)
{
	char buf[128];
	int rc, e;

	errno = 0;
	switch (i) {
	case 0: rc = snprintf(buf, sizeof buf, "%2$d %1$d", 11, 22); break;
	case 1: rc = snprintf(buf, sizeof buf, "%1$s-%1$s", "ab"); break;
	case 2: rc = snprintf(buf, sizeof buf, "%1$d-%1$d", 42); break;
	default: return;
	}
	e = errno;
	r("i=%d out=[%s] rc=%d errno=%d", i, esc(buf), rc, e);
}

static void
case_printf_n(int i)
{
	char buf[64];
	int n = -1, rc;

	(void)i;
	rc = snprintf(buf, sizeof buf, "ab%ncd", &n);
	r("out=[%s] rc=%d n=%d", buf, rc, n);
}

static void
case_printf_huge(int i)
{
	char buf[64];
	int rc, e;

	(void)i;
	errno = 0;
	rc = snprintf(buf, sizeof buf, "%2147483647d", 1);
	e = errno;
	r("rc=%d errno=%d", rc, e);
}

static void
case_printf_odd(int i)
{
	char buf[64];
	int rc, e, j;

	buf[0] = 0;
	errno = 0;
	switch (i) {
	case 0: rc = snprintf(buf, sizeof buf, "a%"); break;
	case 1: rc = snprintf(buf, sizeof buf, "a%q"); break;
	case 2: rc = snprintf(buf, sizeof buf, "a%z"); break;
	case 3: rc = snprintf(buf, sizeof buf, "%lc", (wint_t)0xe9); break;
	case 4: rc = snprintf(buf, sizeof buf, "%ls", L"\u00e9"); break;
	case 5: rc = snprintf(buf, sizeof buf, "%5lc|", (wint_t)'x'); break;
	case 6: setlocale(LC_ALL, "en_US.UTF-8"); rc = snprintf(buf, sizeof buf, "%lc", (wint_t)0xe9); break;
	case 7: setlocale(LC_ALL, "en_US.UTF-8"); rc = snprintf(buf, sizeof buf, "%ls", L"\u00e9"); break;
	case 8: rc = snprintf(buf, 4, "%s", "abcdef"); break;
	case 9: rc = snprintf(buf, 0, "%s", "abcdef"); break;
	case 10: rc = snprintf(buf, sizeof buf, "a%cb", 0); break;
	default: return;
	}
	e = errno;
	if (i == 10) {
		r("rc=%d errno=%d bytes=", rc, e);
		for (j = 0; j < rc && j < 8; j++)
			r("%02x", (unsigned char)buf[j]);
		return;
	}
	r("i=%d out=[%s] rc=%d errno=%d", i, esc(buf), rc, e);
}

/* ---------------- scanf ---------------- */

static void
case_scanf(int i)
{
	int a, b, n, rc, e;
	unsigned u;
	char c1, c2, s[32], s2[32];
	double d, d2;
	long double ld;
	float f;
	short sh;
	long long ll;

	a = b = n = -99;
	u = 0;
	c1 = c2 = 0;
	s[0] = s2[0] = 0;
	d = d2 = ld = 0;
	f = 0;
	sh = 0;
	ll = 0;
	errno = 0;
	switch (i) {
	case 0: rc = sscanf("42 -7", "%d %d%n", &a, &b, &n); break;
	case 1: rc = sscanf("12345", "%3d%n", &a, &n); break;
	case 2: rc = sscanf("0x1f 017 12", "%i %i %i", &a, &b, &n); break;
	case 3: rc = sscanf("777 1f", "%o %x", &a, &b); break;
	case 4: rc = sscanf("-1", "%u", &u); break;
	case 5: rc = sscanf("300", "%hhd", &c1); break;
	case 6: rc = sscanf("1.5 -2.25e3", "%lf %f", &d, &f); break;
	case 7: rc = sscanf("0x1.8p1", "%la", &d); break;
	case 8: rc = sscanf("1.25", "%Lf", &ld); break;
	case 9: rc = sscanf("abc123", "%[a-z]%[0-9]", s, s2); break;
	case 10: rc = sscanf("1 2 3", "%*d %d %*d %d", &a, &b); break;
	case 11: rc = sscanf("abc", "%d%n", &a, &n); break;
	case 12: rc = sscanf("  42", " %d", &a); break;
	case 13: rc = sscanf("", "%d", &a); break;
	case 14: rc = sscanf("50%", "%d%%", &a); break;
	case 15: rc = sscanf("abc", "%c%c", &c1, &c2); break;
	case 16: rc = sscanf("xyz", "%1c", &c1); break;
	case 17: rc = sscanf("1.5", "%f", &f); break;
	case 18: rc = sscanf("0 42", "%d%d%n", &a, &b, &n); break;
	case 19: rc = sscanf("  +42xyz", "%d%n", &a, &n); break;
	case 20: rc = sscanf("-", "%d", &a); break;
	case 21: rc = sscanf("0x", "%i", &a); break;
	case 22: rc = sscanf("0x", "%x", &a); break;
	case 23: rc = sscanf("8", "%o", &a); break;
	case 24: rc = sscanf("1e", "%lf", &d); break;
	case 25: rc = sscanf("1e+", "%lf", &d); break;
	case 26: rc = sscanf(".5", "%lf", &d); break;
	case 27: rc = sscanf("1.", "%lf", &d); break;
	case 28: rc = sscanf("nan inf", "%lf %lf", &d, &d2); break;
	case 29: rc = sscanf("0x1p3", "%lf", &d); break;
	case 30: rc = sscanf("1e9999", "%lf", &d); break;
	case 31: rc = sscanf("4294967296", "%u", &u); break;
	case 32: rc = sscanf("abc", "%[^a]", s); break;
	case 33: rc = sscanf("]ab", "%[]a]", s); break;
	case 34: rc = sscanf("abc", "%[a-c]", s); break;
	case 35: rc = sscanf("12", "%d%d", &a, &b); break;
	case 36: rc = sscanf("abcdef", "%3s", s); break;
	case 37: rc = sscanf("128", "%hhd", &c1); break;
	case 38: rc = sscanf("32768", "%hd", &sh); break;
	case 39: rc = sscanf("9223372036854775808", "%lld", &ll); break;
	case 40: rc = sscanf("0x10", "%jd", &ll); break;
	case 41: rc = sscanf(" 42", "%n%d", &n, &a); break;
	case 42: rc = sscanf("1 2 3", "%d %n %d", &a, &n, &b); break;
	case 43: rc = sscanf("abc", "%*s%d", &a); break;
	case 44: rc = sscanf("12abc", "%d%s", &a, s); break;
	default: return;
	}
	e = errno;
	r("i=%d rc=%d a=%d b=%d u=%u c=%d/%d s=%s s2=%s d=%.17g d2=%.17g ld=%.17Lg f=%.9g sh=%d ll=%lld n=%d errno=%d",
	    i, rc, a, b, u, c1, c2, esc(s), esc(s2), d, d2, ld, (double)f, sh, ll, n, e);
}

/* ---------------- wordexp ---------------- */

static void
case_wordexp(int i)
{
	static const struct { const char *s; int flags; } w[] = {
		{ "a b", 0 },
		{ "'a b' \"c d\"", 0 },
		{ "a\\ b", 0 },
		{ "$C171V", 0 },
		{ "$C171V", WRDE_NOCMD },
		{ "${C171V}x", 0 },
		{ "$C171_UNSET", 0 },
		{ "$C171_UNSET", WRDE_UNDEF },
		{ "`echo hi`", WRDE_NOCMD },
		{ "~", 0 },
		{ "", 0 },
		{ "one two", WRDE_NOCMD | WRDE_UNDEF },
	};
	wordexp_t we;
	int rc, j;

	if (i < 0 || i >= (int)(sizeof(w) / sizeof(w[0])))
		return;
	memset(&we, 0, sizeof we);
	errno = 0;
	rc = wordexp(w[i].s, &we, w[i].flags);
	r("s=[%s] flags=%d rc=%d errno=%d n=%zu", esc(w[i].s), w[i].flags, rc, errno,
	    rc == 0 ? we.we_wordc : (size_t)0);
	if (rc == 0) {
		for (j = 0; j < (int)we.we_wordc && j < 8; j++)
			r(" w%d=[%s]", j, esc(we.we_wordv[j]));
		wordfree(&we);
	}
}

/* ---------------- glob ---------------- */

static void
mkfixture(const char *root)
{
	char p[512];

	mkdir(root, 0700);
	snprintf(p, sizeof p, "%s/alpha.txt", root); close(open(p, O_CREAT | O_WRONLY, 0600));
	snprintf(p, sizeof p, "%s/beta.txt", root); close(open(p, O_CREAT | O_WRONLY, 0600));
	snprintf(p, sizeof p, "%s/sub", root); mkdir(p, 0700);
	snprintf(p, sizeof p, "%s/sub/x", root); close(open(p, O_CREAT | O_WRONLY, 0600));
	snprintf(p, sizeof p, "%s/.hidden", root); close(open(p, O_CREAT | O_WRONLY, 0600));
}

static void
case_glob(int i)
{
	static const struct { const char *pat; int flags; } g[] = {
		{ "*.txt", 0 },
		{ "*.txt", GLOB_NOSORT },
		{ "*", 0 },
		{ "*.txt", GLOB_NOESCAPE },
		{ "sub", GLOB_MARK },
		{ "sub/*", 0 },
		{ "nomatch*", 0 },
		{ "nomatch*", GLOB_NOCHECK },
		{ "~", GLOB_TILDE },
		{ "sub/", GLOB_MARK },
	};
	char root[] = "/tmp/C171gXXXXXX", cwd[512];
	glob_t gl;
	int rc, j;

	if (i < 0 || i >= (int)(sizeof(g) / sizeof(g[0])))
		return;
	if (!mkdtemp(root))
		return;
	mkfixture(root);
	if (!getcwd(cwd, sizeof cwd))
		return;
	if (chdir(root) != 0)
		return;
	memset(&gl, 0, sizeof gl);
	errno = 0;
	rc = glob(g[i].pat, g[i].flags, NULL, &gl);
	r("pat=[%s] flags=%d rc=%d errno=%d n=%zu", g[i].pat, g[i].flags, rc, errno, gl.gl_pathc);
	for (j = 0; j < (int)gl.gl_pathc && j < 12; j++)
		r(" p%d=[%s]", j, esc(gl.gl_pathv[j]));
	globfree(&gl);
	if (chdir(cwd) != 0)
		return;
}

/* ---------------- getopt ---------------- */

static void
case_getopt(int i)
{
	char *av[8];
	int ac = 0, c, n = 0;
	int flags[64];

	optind = 1;
	opterr = 0;
	optopt = 0;
	switch (i) {
	case 0:
		av[ac++] = "p"; av[ac++] = "-a"; av[ac++] = "-b"; av[ac++] = "arg"; av[ac++] = "x";
		while ((c = getopt(ac, av, "ab")) != -1) flags[n++] = c;
		break;
	case 1:
		av[ac++] = "p"; av[ac++] = "-z";
		while ((c = getopt(ac, av, "ab")) != -1) flags[n++] = c;
		break;
	case 2:
		av[ac++] = "p"; av[ac++] = "-b";
		while ((c = getopt(ac, av, "ab:")) != -1) flags[n++] = c;
		break;
	case 3:
		av[ac++] = "p"; av[ac++] = "-b";
		while ((c = getopt(ac, av, ":ab:")) != -1) flags[n++] = c;
		break;
	case 4:
		av[ac++] = "p"; av[ac++] = "x"; av[ac++] = "-a"; av[ac++] = "y";
		while ((c = getopt(ac, av, "a")) != -1) flags[n++] = c;
		break;
	case 5:
		av[ac++] = "p"; av[ac++] = "-a"; av[ac++] = "--"; av[ac++] = "-b";
		while ((c = getopt(ac, av, "ab")) != -1) flags[n++] = c;
		break;
	case 6:
		av[ac++] = "p"; av[ac++] = "-a"; av[ac++] = "x";
		while ((c = getopt(ac, av, "+a")) != -1) flags[n++] = c;
		break;
	case 7:
		av[ac++] = "p"; av[ac++] = "x"; av[ac++] = "-a";
		while ((c = getopt(ac, av, "-a")) != -1) flags[n++] = c;
		break;
	case 8: {
		static const char *longav[] = { "p", "--foo=bar", 0 };
		char **lav = (char **)longav;
		static struct option lo[] = { { "foo", required_argument, 0, 'f' }, { 0, 0, 0, 0 } };
		ac = 2;
		av[0] = "p";
		while ((c = getopt_long(ac, lav, "", lo, 0)) != -1) flags[n++] = c;
		break;
	}
	case 9: {
		static const char *longav[] = { "p", "--fo", 0 };
		char **lav = (char **)longav;
		static struct option lo[] = { { "foo", no_argument, 0, 'f' }, { 0, 0, 0, 0 } };
		ac = 2;
		av[0] = "p";
		while ((c = getopt_long(ac, lav, "", lo, 0)) != -1) flags[n++] = c;
		break;
	}
	case 10: {
		static const char *longav[] = { "p", "--f", 0 };
		char **lav = (char **)longav;
		static struct option lo[] = {
			{ "foo", no_argument, 0, 'f' }, { "fum", no_argument, 0, 'u' }, { 0, 0, 0, 0 } };
		ac = 2;
		av[0] = "p";
		while ((c = getopt_long(ac, lav, "ab", lo, 0)) != -1) flags[n++] = c;
		break;
	}
	default:
		return;
	}
	r("i=%d seq=", i);
	for (c = 0; c < n; c++)
		r("%c,", flags[c]);
	r(" optind=%d optarg=%s optopt=%d", optind, esc(optarg), optopt);
}

/* ---------------- fts ---------------- */

static int
fts_cmp(const FTSENT **a, const FTSENT **b)
{
	return strcmp((*a)->fts_name, (*b)->fts_name);
}

static void
case_fts(int i)
{
	char root[] = "/tmp/C171fXXXXXX";
	char *paths[2];
	FTS *fts;
	FTSENT *e;
	int n = 0;

	if (!mkdtemp(root))
		return;
	mkfixture(root);
	{
		char p[512];
		snprintf(p, sizeof p, "%s/link", root);
		symlink("alpha.txt", p);
	}
	if (chdir(root) != 0)
		return;
	paths[0] = ".";
	paths[1] = NULL;
	fts = fts_open(paths, (i & 1 ? FTS_LOGICAL : FTS_PHYSICAL) |
	    FTS_NOCHDIR | FTS_NOSTAT, fts_cmp);
	if (!fts) {
		r("open=NULL errno=%d", errno);
		return;
	}
	while ((e = fts_read(fts)) != NULL && n < 40) {
		r(" %d:%s:%d", e->fts_level, e->fts_name, e->fts_info);
		n++;
	}
	r(" n=%d errno=%d", n, errno);
	fts_close(fts);
}

static void
case_fts_err(int i)
{
	char *paths[2];

	(void)i;
	paths[0] = "/nonexistent-C171";
	paths[1] = NULL;
	errno = 0;
	if (fts_open(paths, FTS_PHYSICAL, NULL) == NULL)
		r("open=NULL errno=%d", errno);
	else
		r("open!=NULL");
}

/* ---------------- tsearch / sort ---------------- */

static void
tw_count(const void *node, VISIT which, int depth)
{
	(void)node;
	(void)depth;
	if (which == postorder || which == leaf)
		r("%d", 1);
}

static int
cmp_key(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return x < y ? -1 : x > y;
}

static void
case_tsearch(int i)
{
	void *tree = NULL, **hit;
	int k, present = 0;

	for (k = 0; k < 64; k++) {
		int key = (k * 37) & 63;

		hit = tsearch(&key, &tree, cmp_key);
	}
	(void)i;
	for (k = 0; k < 64; k++)
		if (tfind(&k, &tree, cmp_key))
			present++;
	{
		int miss = 99;
		hit = tfind(&miss, &tree, cmp_key);
		r("present=%d missing=%d", present, hit == NULL);
	}
	twalk(tree, tw_count);
}

static int
cmp_int(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return x < y ? -1 : x > y;
}

struct stab { int key; int id; };

static int
cmp_stab(const void *a, const void *b)
{
	const struct stab *x = a, *y = b;

	return x->key < y->key ? -1 : x->key > y->key;
}

static void
case_sort(int i)
{
	int a[100], k;
	struct stab s[100];

	for (k = 0; k < 100; k++)
		a[k] = (k * 61) % 100;
	if (i == 0) {
		qsort(a, 100, sizeof a[0], cmp_int);
		r("first=%d last=%d", a[0], a[99]);
		for (k = 1; k < 100; k++)
			if (a[k - 1] > a[k])
				r(" unsorted@%d", k);
	} else if (i == 1) {
		for (k = 0; k < 100; k++) {
			s[k].key = k % 10;
			s[k].id = k;
		}
		mergesort(s, 100, sizeof s[0], cmp_stab);
		r("stable=");
		for (k = 0; k < 100; k++)
			r("%d%s", s[k].id, k == 99 ? "" : ",");
	} else {
		int key = 50;
		int *p;

		qsort(a, 100, sizeof a[0], cmp_int);
		p = bsearch(&key, a, 100, sizeof a[0], cmp_int);
		r("hit=%d idx=%d", p != NULL, p ? (int)(p - a) : -1);
	}
}

/* ---------------- regex ---------------- */

static void
case_regcomp_err(int i)
{
	static const char *pats[] = {
		"(", "[", "*", "a{", "\\", "[z-a]", "a{999999999}",
		"[[:foo:]]", "\\1", "a**", "[a-", "\\",
	};
	int rc;
	char msg[256];
	regex_t re;

	if (i < 0 || i >= (int)(sizeof(pats) / sizeof(pats[0])))
		return;
	memset(&re, 0, sizeof re);
	memset(msg, 0, sizeof msg);
	rc = regcomp(&re, pats[i], i & 1 ? REG_EXTENDED : 0);
	regerror(rc, &re, msg, sizeof msg);
	r("pat=[%s] rc=%d msg=[%s]", esc(pats[i]), rc, esc(msg));
	if (rc == 0)
		regfree(&re);
}

static void
case_regexec(int i)
{
	static const struct { const char *pat; const char *txt; int flags; int ere; } t[] = {
		{ "a+b", "xxaaab", 0, 0 },
		{ "^a+b", "xxaaab", 0, 0 },
		{ "^a+b", "xxaaab", REG_NOTBOL, 0 },
		{ "a+b$", "aaab", 0, 0 },
		{ "a+b$", "aaabx", 0, 0 },
		{ "a.b", "a\nb", 0, 0 },
		{ "a.b", "a\nb", REG_NEWLINE, 0 },
		{ "A", "a", REG_ICASE, 0 },
		{ "\\(a\\)\\(b\\)", "xxab", 0, 0 },
		{ "(a)(b)", "xxab", 0, 1 },
		{ "x*", "abc", 0, 0 },
		{ "[[:digit:]]+", "ab123cd", 0, 0 },
		{ "\\<ab\\>", "x ab y", 0, 0 },
		{ "a{2,3}", "aaaa", 0, 0 },
		{ "a\\{2,3\\}", "aaaa", 0, 0 },
	};
	regex_t re;
	regmatch_t m[4];
	int rc, j;

	if (i < 0 || i >= (int)(sizeof(t) / sizeof(t[0])))
		return;
	memset(&re, 0, sizeof re);
	memset(m, 0xff, sizeof m);
	rc = regcomp(&re, t[i].pat, t[i].ere ? REG_EXTENDED : 0);
	if (rc != 0) {
		r("i=%d regcomp=%d", i, rc);
		return;
	}
	rc = regexec(&re, t[i].txt, 4, m, t[i].flags);
	r("i=%d rc=%d", i, rc);
	for (j = 0; j < 4 && rc == 0; j++)
		r(" m%d=%d,%d", j, (int)m[j].rm_so, (int)m[j].rm_eo);
	regfree(&re);
}

/* ---------------- monetary / locale / wide ---------------- */

static void
case_strfmon(int i)
{
	static const struct { const char *fmt; double v; int loc; } m[] = {
		{ "%.2n", 1234.5678, 0 },
		{ "%.2n", -1234.5678, 0 },
		{ "%n", 0.0, 0 },
		{ "%12.2n|", 1234.5678, 0 },
		{ "%-12.2n|", 1234.5678, 0 },
		{ "%+n", 1234.5678, 0 },
		{ "%(n", -1234.5678, 0 },
		{ "%#n", 1234.5678, 0 },
		{ "%!n", 1234.5678, 0 },
		{ "%.2n", 1234.5678, 1 },
		{ "%n", -5.5, 1 },
		{ "%12.2n|", 1234.5678, 1 },
		{ "%#.2n", 0.0, 1 },
		{ "%(n", -1234.5678, 1 },
	};
	char buf[128];
	ssize_t rc;
	int e;

	if (i < 0 || i >= (int)(sizeof(m) / sizeof(m[0])))
		return;
	setlocale(LC_ALL, m[i].loc ? "en_US.UTF-8" : "C");
	buf[0] = 0;
	errno = 0;
	rc = strfmon(buf, sizeof buf, m[i].fmt, m[i].v);
	e = errno;
	r("i=%d loc=%d fmt=[%s] v=%.3f out=[%s] rc=%zd errno=%d",
	    i, m[i].loc, m[i].fmt, m[i].v, esc(buf), rc, e);
	setlocale(LC_ALL, "C");
}

static void
case_printf_group(int i)
{
	char buf[128];
	int rc;

	setlocale(LC_ALL, i ? "en_US.UTF-8" : "C");
	errno = 0;
	rc = snprintf(buf, sizeof buf, "%'d|%'12.2f|%'u", 1234567, 1234567.891, 9876543u);
	r("i=%d out=[%s] rc=%d errno=%d", i, esc(buf), rc, errno);
	setlocale(LC_ALL, "C");
}

static void
case_wprintf(int i)
{
	wchar_t wb[64];
	int rc, e, j;

	wb[0] = 0;
	errno = 0;
	switch (i) {
	case 0: rc = swprintf(wb, 64, L"%d|%s|%lc", 42, L"ab", (wint_t)'x'); break;
	case 1: rc = swprintf(wb, 64, L"%5.2ls|", L"\u00e9\u00e9\u00e9"); break;
	case 2: setlocale(LC_ALL, "en_US.UTF-8"); rc = swprintf(wb, 64, L"%ls", L"\u00e9"); break;
	case 3: setlocale(LC_ALL, "en_US.UTF-8"); rc = swprintf(wb, 64, L"%5.2ls|", L"\u00e9\u00e9\u00e9"); break;
	case 4: rc = swprintf(wb, 4, L"%ls", L"abcdef"); break;
	case 5: rc = swprintf(wb, 64, L"%a", 1.0); break;
	default: return;
	}
	e = errno;
	r("i=%d rc=%d errno=%d w=", i, rc, e);
	for (j = 0; j < rc && j < 32; j++)
		r("%04x", (unsigned)wb[j]);
}

static void
case_wscanf(int i)
{
	wchar_t ws[16], wc;
	int rc, n, used;
	double d;

	ws[0] = 0;
	wc = 0;
	n = -1;
	used = -1;
	d = 0;
	errno = 0;
	switch (i) {
	case 0: rc = swscanf(L"abc 123", L"%ls %d", ws, &n); break;
	case 1: setlocale(LC_ALL, "en_US.UTF-8"); rc = swscanf(L"\u00e9 x", L"%lc %lc", &wc, &ws[0]); break;
	case 2: rc = swscanf(L"1.5", L"%lf", &d); break;
	case 3: rc = swscanf(L"12ab", L"%2d%n", &n, &used); break;
	default: return;
	}
	r("i=%d rc=%d n=%d used=%d wc=%04x ws0=%04x d=%.17g errno=%d",
	    i, rc, n, used, (unsigned)wc, (unsigned)ws[0], d, errno);
}

/* ---------------- extensions / paths / streams ---------------- */

static void
case_printf_ext(int i)
{
	char buf[128];
	int rc, e;

	buf[0] = 0;
	errno = 0;
	switch (i) {
	case 0: rc = snprintf(buf, sizeof buf, "%C", (wint_t)'x'); break;
	case 1: rc = snprintf(buf, sizeof buf, "%S", L"ab"); break;
	case 2: rc = snprintf(buf, sizeof buf, "%D", 42); break;
	case 3: rc = snprintf(buf, sizeof buf, "%O", 8); break;
	case 4: rc = snprintf(buf, sizeof buf, "%U", 7); break;
	case 5: rc = snprintf(buf, sizeof buf, "%qd", 1234567890123LL); break;
	case 6: rc = snprintf(buf, sizeof buf, "%qd", -1LL); break;
	case 7: rc = snprintf(buf, sizeof buf, "%b", 5); break;
	case 8: rc = snprintf(buf, sizeof buf, "%H", 5); break;
	default: return;
	}
	e = errno;
	r("i=%d out=[%s] rc=%d errno=%d", i, esc(buf), rc, e);
}

static void
case_scanf_ext(int i)
{
	int rc, e;
	long long ll = 0;
	unsigned u = 0;

	errno = 0;
	switch (i) {
	case 0: rc = sscanf("42", "%D", &ll); break;
	case 1: rc = sscanf("8", "%O", &u); break;
	case 2: rc = sscanf("7", "%U", &u); break;
	case 3: rc = sscanf("1234567890123", "%qd", &ll); break;
	default: return;
	}
	e = errno;
	r("i=%d rc=%d ll=%lld u=%u errno=%d", i, rc, ll, u, e);
}

static void
case_path(int i)
{
	char buf[256], tmp[64];
	char *p;
	int e;

	if (chdir("/tmp") != 0)
		return;
	buf[0] = 0;
	errno = 0;
	switch (i) {
	case 0: p = realpath(".", buf); break;
	case 1: p = realpath("", buf); break;
	case 2: p = realpath("/nonexistent-C171/x", buf); break;
	case 3: p = realpath("/", buf); break;
	case 4: p = realpath("//", buf); break;
	case 5: snprintf(tmp, sizeof tmp, "a/b"); p = dirname(tmp); break;
	case 6: strcpy(tmp, "/"); p = dirname(tmp); break;
	case 7: strcpy(tmp, "//"); p = dirname(tmp); break;
	case 8: strcpy(tmp, ""); p = dirname(tmp); break;
	case 9: strcpy(tmp, "a/b/"); p = basename(tmp); break;
	case 10: strcpy(tmp, "/"); p = basename(tmp); break;
	case 11: strcpy(tmp, "//"); p = basename(tmp); break;
	case 12: strcpy(tmp, ""); p = basename(tmp); break;
	default: return;
	}
	e = errno;
	r("i=%d p=[%s] errno=%d", i, esc(p), e);
}

static void
case_stream(int i)
{
	char *bp = NULL;
	size_t sz = 0;
	FILE *f;
	char rd[32];
	int rc = -99;
	long pos;

	switch (i) {
	case 0:
		f = open_memstream(&bp, &sz);
		fputs("ab", f);
		fflush(f);
		pos = ftell(f);
		fputs("cd", f);
		fclose(f);
		r("i=0 sz=%zu bp=[%s] pos=%ld", sz, esc(bp), pos);
		free(bp);
		return;
	case 1:
		bp = strdup("a\0b\0c");
		f = fmemopen(bp, 5, "r");
		rc = (int)fread(rd, 1, 5, f);
		r("i=1 rc=%d b0=%02x b1=%02x b2=%02x b3=%02x b4=%02x", rc,
		    (unsigned char)rd[0], (unsigned char)rd[1], (unsigned char)rd[2],
		    (unsigned char)rd[3], (unsigned char)rd[4]);
		fclose(f);
		free(bp);
		return;
	case 2: {
		char wb[16];
		f = fmemopen(wb, sizeof wb, "w");
		fputs("hi", f);
		fflush(f);
		pos = ftell(f);
		fclose(f);
		r("i=2 pos=%ld wb=[%s]", pos, esc(wb));
		return;
	}
	case 3:
		f = tmpfile();
		fwrite("a\0b", 1, 3, f);
		rewind(f);
		rc = (int)fread(rd, 1, 3, f);
		r("i=3 rc=%d b0=%02x b1=%02x b2=%02x", rc,
		    (unsigned char)rd[0], (unsigned char)rd[1], (unsigned char)rd[2]);
		fclose(f);
		return;
	default:
		return;
	}
}

/* ---------------- regex/glob/wordexp/getopt/sort extras ---------------- */

static void
case_regerror(int i)
{
	static const int codes[] = {
		REG_NOMATCH, REG_BADPAT, REG_ECOLLATE, REG_ECTYPE, REG_EESCAPE,
		REG_ESUBREG, REG_EBRACK, REG_EPAREN, REG_EBRACE, REG_BADBR,
		REG_ERANGE, REG_ESPACE, REG_BADRPT,
	};
	regex_t re;
	char msg[256];

	if (i < 0 || i >= (int)(sizeof(codes) / sizeof(codes[0])))
		return;
	memset(&re, 0, sizeof re);
	regcomp(&re, "a", 0);
	memset(msg, 0, sizeof msg);
	regerror(codes[i], &re, msg, sizeof msg);
	r("code=%d msg=[%s]", codes[i], esc(msg));
	regfree(&re);
}

static void
case_regex2(int i)
{
	regex_t re;
	regmatch_t m[4];
	int rc, j;

	memset(&re, 0, sizeof re);
	memset(m, 0xff, sizeof m);
	switch (i) {
	case 0:
		regcomp(&re, "a+b", REG_EXTENDED);
		m[0].rm_so = 2;
		m[0].rm_eo = 6;
		rc = regexec(&re, "xxaaab", 1, m, REG_STARTEND);
		r("i=0 rc=%d m0=%d,%d", rc, (int)m[0].rm_so, (int)m[0].rm_eo);
		break;
	case 1:
		regcomp(&re, "a+b", REG_EXTENDED | REG_NOSUB);
		rc = regexec(&re, "xxaaab", 0, NULL, 0);
		r("i=1 rc=%d", rc);
		break;
	case 2:
		regcomp(&re, "(a)|(b)", REG_EXTENDED);
		rc = regexec(&re, "b", 4, m, 0);
		r("i=2 rc=%d", rc);
		for (j = 0; j < 4; j++)
			r(" m%d=%d,%d", j, (int)m[j].rm_so, (int)m[j].rm_eo);
		break;
	case 3:
		regcomp(&re, "((a)(b))", REG_EXTENDED);
		rc = regexec(&re, "xab", 4, m, 0);
		r("i=3 rc=%d", rc);
		for (j = 0; j < 4; j++)
			r(" m%d=%d,%d", j, (int)m[j].rm_so, (int)m[j].rm_eo);
		break;
	case 4:
		regcomp(&re, "^b$", REG_EXTENDED | REG_NEWLINE);
		rc = regexec(&re, "a\nb\nc", 0, NULL, 0);
		r("i=4 rc=%d", rc);
		break;
	case 5:
		regcomp(&re, "a{1000}", REG_EXTENDED);
		rc = regcomp(&re, "a{1000}", REG_EXTENDED);
		r("i=5 rc=%d", rc);
		break;
	default:
		return;
	}
	regfree(&re);
}

static void
case_glob2(int i)
{
	char root[] = "/tmp/C171hXXXXXX", cwd[512];
	glob_t gl;
	int rc;

	if (!mkdtemp(root))
		return;
	mkfixture(root);
	if (chdir(root) != 0 || !getcwd(cwd, sizeof cwd))
		return;
	memset(&gl, 0, sizeof gl);
	switch (i) {
	case 0:
		rc = glob("*.txt", 0, NULL, &gl);
		rc = glob("sub", GLOB_APPEND, NULL, &gl);
		r("i=0 rc=%d n=%zu p0=[%s] p2=[%s]", rc, gl.gl_pathc,
		    esc(gl.gl_pathv[0]), gl.gl_pathc > 2 ? esc(gl.gl_pathv[2]) : "-");
		break;
	case 1:
		gl.gl_offs = 2;
		rc = glob("*.txt", GLOB_DOOFFS, NULL, &gl);
		r("i=1 rc=%d n=%zu p0=%p p2=[%s]", rc, gl.gl_pathc,
		    (void *)gl.gl_pathv[0], esc(gl.gl_pathv[2]));
		break;
	case 2:
		rc = glob("nomatch*", GLOB_ERR, NULL, &gl);
		r("i=2 rc=%d n=%zu", rc, gl.gl_pathc);
		break;
	default:
		return;
	}
	globfree(&gl);
	if (chdir(cwd) != 0)
		return;
}

static void
case_wordexp2(int i)
{
	wordexp_t we;
	int rc;

	memset(&we, 0, sizeof we);
	switch (i) {
	case 0:
		rc = wordexp("a b", &we, 0);
		rc = wordexp("c", &we, WRDE_APPEND);
		r("i=0 rc=%d n=%zu w0=[%s] w2=[%s]", rc, we.we_wordc,
		    esc(we.we_wordv[0]), we.we_wordc > 2 ? esc(we.we_wordv[2]) : "-");
		break;
	case 1:
		we.we_offs = 2;
		rc = wordexp("x y", &we, WRDE_DOOFFS);
		r("i=1 rc=%d n=%zu w0=%p w2=[%s]", rc, we.we_wordc,
		    (void *)we.we_wordv[0], esc(we.we_wordv[2]));
		break;
	default:
		return;
	}
	if (rc == 0)
		wordfree(&we);
}

static void
case_getopt2(int i)
{
	char *av[6];
	int ac = 0, c, n = 0, flag = 0;
	int seq[16];
	static struct option lo_opt[] = { { "opt", optional_argument, 0, 'o' }, { 0, 0, 0, 0 } };
	static struct option lo_flag[] = { { "flag", no_argument, 0, 0 }, { 0, 0, 0, 0 } };

	optind = 1;
	opterr = 0;
	memset(seq, 0, sizeof seq);
	switch (i) {
	case 0:
		av[ac++] = "p"; av[ac++] = "--opt"; av[ac++] = "--opt=val";
		while ((c = getopt_long(ac, av, "", lo_opt, 0)) != -1) seq[n++] = c;
		r("i=0 seq=%d,%d optarg=%s optind=%d", seq[0], n > 1 ? seq[1] : -1, esc(optarg), optind);
		break;
	case 1:
		av[ac++] = "p"; av[ac++] = "--flag";
		lo_flag[0].flag = &flag;
		lo_flag[0].val = 700;
		while ((c = getopt_long(ac, av, "", lo_flag, 0)) != -1) seq[n++] = c;
		r("i=1 n=%d seq0=%d flag=%d optind=%d", n, n ? seq[0] : -9, flag, optind);
		break;
	case 2:
		av[ac++] = "p"; av[ac++] = "-a";
		optind = 0;
		while ((c = getopt(ac, av, "a")) != -1) seq[n++] = c;
		r("i=2 n=%d seq0=%d optind=%d", n, n ? seq[0] : -9, optind);
		break;
	case 3:
		av[ac++] = "p"; av[ac++] = "x"; av[ac++] = "-a";
		while ((c = getopt(ac, av, "-a")) != -1) seq[n++] = c;
		r("i=3 n=%d seq0=%d optind=%d", n, n ? seq[0] : -9, optind);
		break;
	default:
		return;
	}
}

static int
cmp_r(void *arg, const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	*(int *)arg += 1;
	return x < y ? -1 : x > y;
}

static void
case_sort2(int i)
{
	int a[64], k, calls = 0, key = 31;
	int *p;

	for (k = 0; k < 64; k++)
		a[k] = (k * 29) % 64;
	switch (i) {
	case 0:
		qsort_r(a, 64, sizeof a[0], &calls, cmp_r);
		for (k = 1; k < 64; k++)
			if (a[k - 1] > a[k])
				r(" unsorted@%d", k);
		r("i=0 first=%d last=%d calls>0=%d", a[0], a[63], calls > 0);
		break;
	case 1:
		p = bsearch(&key, a, 64, sizeof a[0], cmp_int);
		r("i=1 pre-sorted hit=%d", p != NULL);
		break;
	default:
		break;
	}
}

/* ---------------- xlocale API ---------------- */

static void
case_xlocale2(int i)
{
	locale_t loc = (locale_t)0, dup = (locale_t)0, old = (locale_t)0;
	char buf[128];

	switch (i) {
	case 0:
		old = uselocale((locale_t)0);
		r("i=0 cur_is_global=%d", old == LC_GLOBAL_LOCALE);
		break;
	case 1:
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		old = uselocale(loc);
		r("i=1 old_global=%d cur_eq=%d", old == LC_GLOBAL_LOCALE,
		    uselocale((locale_t)0) == loc);
		uselocale(LC_GLOBAL_LOCALE);
		break;
	case 2:
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		dup = duplocale(loc);
		r("i=2 dup_nonnull=%d same=%d", dup != (locale_t)0, dup == loc);
		break;
	case 3: {
		struct lconv *l;

		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		l = localeconv_l(loc);
		r("i=3 dp=%s ts=%s cs=%s", esc(l->decimal_point),
		    esc(l->thousands_sep), esc(l->currency_symbol));
		break;
	}
	case 4:
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		r("i=4 radix=%s", esc(nl_langinfo_l(RADIXCHAR, loc)));
		break;
	case 5: {
		struct tm tm;
		size_t n;

		memset(&tm, 0, sizeof tm);
		tm.tm_year = 101; tm.tm_mon = 8; tm.tm_mday = 9;
		tm.tm_hour = 1; tm.tm_min = 46; tm.tm_sec = 40;
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		n = strftime_l(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tm, loc);
		r("i=5 n=%zu b=%s", n, esc(buf));
		break;
	}
	case 6:
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		r("i=6 alphaA=%d alphaSp=%d lower=%d upper=%d",
		    isalpha_l('A', loc) != 0, isalpha_l(' ', loc) != 0,
		    tolower_l('A', loc), toupper_l('z', loc));
		break;
	case 7:
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		{
			char *end = NULL;
			double d = strtod_l("1.5x", &end, loc);

			r("i=7 d=%.17g end=%c", d, end && *end ? *end : '!');
		}
		break;
	case 8:
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		{
			char *end = NULL;
			long v = strtol_l("123x", &end, 10, loc);

			r("i=8 v=%ld end=%c", v, end && *end ? *end : '!');
		}
		break;
	case 9: {
		wchar_t wb[64];
		struct tm tm;
		size_t n;

		memset(&tm, 0, sizeof tm);
		tm.tm_year = 101; tm.tm_mon = 8; tm.tm_mday = 9;
		wb[0] = 0;
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		n = wcsftime_l(wb, 64, L"%Y-%m-%d", &tm, loc);
		r("i=9 n=%zu w0=%04x w1=%04x", n, (unsigned)wb[0], (unsigned)wb[1]);
		break;
	}
	case 10: {
		struct tm tm;
		char *e;

		memset(&tm, 0, sizeof tm);
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		e = strptime_l("2001-09-08", "%Y-%m-%d", &tm, loc);
		r("i=10 y=%d m=%d d=%d off=%td", tm.tm_year, tm.tm_mon, tm.tm_mday,
		    e ? e - "2001-09-08" : (ptrdiff_t)-1);
		break;
	}
	case 11: {
		char b2[32];
		size_t n;

		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		n = strxfrm_l(b2, "abc", sizeof b2, loc);
		r("i=11 n=%zu b=%s", n, esc(b2));
		break;
	}
	case 12:
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		r("i=12 coll=%d", strcoll_l("a", "b", loc));
		break;
	case 14:
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		dup = newlocale(LC_CTYPE_MASK, "C", loc);
		r("i=14 dup_nonnull=%d ctype_isalpha=%d", dup != (locale_t)0,
		    isalpha_l('\xe9', dup) != 0);
		break;
	case 15: case 16: case 17: case 18: case 19: case 20: {
		static const int masks[] = { LC_COLLATE_MASK, LC_CTYPE_MASK,
		    LC_MONETARY_MASK, LC_NUMERIC_MASK, LC_TIME_MASK,
		    LC_MESSAGES_MASK };
		int m = masks[i - 15];

		errno = 0;
		loc = newlocale(m, "en_US.UTF-8", (locale_t)0);
		r("i=%d nonnull=%d errno=%d q=%s", i, loc != (locale_t)0,
		    loc ? 0 : errno, esc(loc ? querylocale(m, loc) : "(null)"));
		break;
	}
	case 21:
		loc = newlocale(LC_ALL_MASK, "C", (locale_t)0);
		old = uselocale(loc);
		r("i=21 nonnull=%d old_global=%d cur_eq=%d", loc != (locale_t)0,
		    old == LC_GLOBAL_LOCALE, uselocale((locale_t)0) == loc);
		uselocale(LC_GLOBAL_LOCALE);
		break;
	case 22:
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", (locale_t)0);
		if (loc == (locale_t)0)
			r("i=22 loc=null");
		else
			r("i=22 ctype=%s collate=%s time=%s numeric=%s "
			    "monetary=%s messages=%s",
			    esc(querylocale(LC_CTYPE_MASK, loc)),
			    esc(querylocale(LC_COLLATE_MASK, loc)),
			    esc(querylocale(LC_TIME_MASK, loc)),
			    esc(querylocale(LC_NUMERIC_MASK, loc)),
			    esc(querylocale(LC_MONETARY_MASK, loc)),
			    esc(querylocale(LC_MESSAGES_MASK, loc)));
		break;
	default:
		break;
	}
	if (dup != (locale_t)0 && dup != loc)
		freelocale(dup);
	if (loc != (locale_t)0)
		freelocale(loc);
}

/* ---------------- sigset ---------------- */

static void
case_sigset(int i)
{
	sigset_t s, t;
	int k;

	sigemptyset(&s);
	switch (i) {
	case 0:
		r("member0=%d sizeof=%zu", sigismember(&s, SIGINT), sizeof(sigset_t));
		break;
	case 1:
		sigaddset(&s, SIGINT);
		sigaddset(&s, SIGKILL);
		sigaddset(&s, SIGSTOP);
		sigaddset(&s, SIGUSR1);
		r("int=%d kill=%d stop=%d usr1=%d usr2=%d",
		    sigismember(&s, SIGINT), sigismember(&s, SIGKILL),
		    sigismember(&s, SIGSTOP), sigismember(&s, SIGUSR1),
		    sigismember(&s, SIGUSR2));
		break;
	case 2:
		sigfillset(&s);
		r("fillint=%d fillkill=%d fillstop=%d",
		    sigismember(&s, SIGINT), sigismember(&s, SIGKILL),
		    sigismember(&s, SIGSTOP));
		break;
	case 3:
		sigfillset(&s);
		sigdelset(&s, SIGINT);
		sigdelset(&s, SIGKILL);
		r("int=%d kill=%d usr1=%d",
		    sigismember(&s, SIGINT), sigismember(&s, SIGKILL),
		    sigismember(&s, SIGUSR1));
		break;
	case 4:
		sigaddset(&s, SIGINT);
		sigaddset(&s, SIGTERM);
		sigemptyset(&t);
		sigaddset(&t, SIGTERM);
		r("union=%d,%d inter=%d,%d",
		    sigismember(&s, SIGINT), sigismember(&s, SIGTERM),
		    sigismember(&t, SIGINT), sigismember(&t, SIGTERM));
		break;
	case 5:
		sigfillset(&s);
		k = sigismember(&s, 0);
		r("sig0=%d", k);
		break;
	default:
		break;
	}
}

/* ---------------- main ---------------- */

static int
run_case(const struct c171_case *c, char *out, size_t cap)
{
	int fds[2], st;
	pid_t p;
	size_t n = 0;
	ssize_t k;

	if (pipe(fds) != 0)
		return -1;
	p = fork();
	if (p < 0)
		return -1;
	if (p == 0) {
		close(fds[0]);
		dup2(fds[1], 1);
		close(fds[1]);
		alarm(5);
		c171_resn = 0;
		c171_res[0] = 0;
		errno = 0;
		c->fn(c->arg);
		(void)!write(1, c171_res, strlen(c171_res));
		_exit(0);
	}
	close(fds[1]);
	while (n < cap - 1 && (k = read(fds[0], out + n, cap - 1 - n)) > 0)
		n += (size_t)k;
	out[n] = 0;
	close(fds[0]);
	waitpid(p, &st, 0);
	if (WIFSIGNALED(st))
		snprintf(out, cap, "CRASH sig=%d", WTERMSIG(st));
	else if (n == 0)
		snprintf(out, cap, "EMPTY");
	return 0;
}

int
main(int argc, char **argv)
{
	int i, check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	int n = 0, matched = 0, diffs = 0, skipped = 0;

	setlocale(LC_ALL, "C");
	unsetenv("LANG");
	unsetenv("LC_ALL");
	setenv("TZ", "UTC", 1);
	tzset();
	setenv("C171V", "v v", 1);
	unsetenv("C171_UNSET");
	setenv("HOME", "/c171home", 1);

	for (i = 0; i < NPCASES; i++)
		addf("printf", i, case_printf);
	for (i = 0; i < 6; i++)
		addf("printf_star", i, case_printf_star);
	for (i = 0; i < 3; i++)
		addf("printf_pos", i, case_printf_pos);
	add("printf_n", case_printf_n, 0);
	add("printf_huge", case_printf_huge, 0);
	for (i = 0; i < 11; i++)
		addf("printf_odd", i, case_printf_odd);
	for (i = 0; i < 45; i++)
		addf("scanf", i, case_scanf);
	for (i = 0; i < 12; i++)
		addf("wordexp", i, case_wordexp);
	for (i = 0; i < 10; i++)
		addf("glob", i, case_glob);
	for (i = 0; i < 11; i++)
		addf("getopt", i, case_getopt);
	for (i = 0; i < 4; i++)
		addf("fts", i, case_fts);
	add("fts_err", case_fts_err, 0);
	for (i = 0; i < 2; i++)
		addf("tsearch", i, case_tsearch);
	for (i = 0; i < 3; i++)
		addf("sort", i, case_sort);
	for (i = 0; i < 12; i++)
		addf("regcomp_err", i, case_regcomp_err);
	for (i = 0; i < 15; i++)
		addf("regexec", i, case_regexec);
	for (i = 0; i < 14; i++)
		addf("strfmon", i, case_strfmon);
	for (i = 0; i < 2; i++)
		addf("printf_group", i, case_printf_group);
	for (i = 0; i < 6; i++)
		addf("wprintf", i, case_wprintf);
	for (i = 0; i < 4; i++)
		addf("wscanf", i, case_wscanf);
	for (i = 0; i < 9; i++)
		addf("printf_ext", i, case_printf_ext);
	for (i = 0; i < 4; i++)
		addf("scanf_ext", i, case_scanf_ext);
	for (i = 0; i < 13; i++)
		addf("path", i, case_path);
	for (i = 0; i < 4; i++)
		addf("stream", i, case_stream);
	for (i = 0; i < 13; i++)
		addf("regerror", i, case_regerror);
	for (i = 0; i < 6; i++)
		addf("regex2", i, case_regex2);
	for (i = 0; i < 3; i++)
		addf("glob2", i, case_glob2);
	for (i = 0; i < 2; i++)
		addf("wordexp2", i, case_wordexp2);
	for (i = 0; i < 4; i++)
		addf("getopt2", i, case_getopt2);
	for (i = 0; i < 2; i++)
		addf("sort2", i, case_sort2);
	for (i = 0; i < 23; i++)
		if (i != 13)
			addf("xlocale2", i, case_xlocale2);
	for (i = 0; i < 6; i++)
		addf("sigset", i, case_sigset);

	if (!check) {
		for (i = 0; i < c171_ncases; i++) {
			char out[MAXRES];

			run_case(&c171_cases[i], out, sizeof out);
			printf("c171.%s=%s\n", c171_cases[i].name, out);
		}
		return 0;
	}

	{
		FILE *f = fopen(argv[2], "r");
		char line[4096];

		if (!f) {
			fprintf(stderr, "C171: cannot open golden %s\n", argv[2]);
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
			for (j = 0; j < c171_ncases; j++) {
				char key[128];

				snprintf(key, sizeof key, "c171.%s", c171_cases[j].name);
				if (strcmp(key, line) != 0)
					continue;
				found = 1;
				if (strncmp(host, "CRASH", 5) == 0) {
					skipped++;
					break;
				}
				run_case(&c171_cases[j], out, sizeof out);
				if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					if (diffs <= 120)
						printf("C171-DIFF %s host=%s guest=%s\n",
						    c171_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C171-DIFF %s host=%s guest=(missing)\n", line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C171-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	return diffs == 0 ? 0 : 1;
}
