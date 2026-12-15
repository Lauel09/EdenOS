/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C168: libsystem_c breadth 2 survey.
 *
 * Fork-per-case differential probe: every case runs in its own child, so a
 * crash or hang is recorded as a result line instead of killing the probe.
 * Without arguments it prints "c168.<case>=<value>" lines for the libc it is
 * linked against (the macOS host golden).  With "--check <golden>" it runs
 * the same cases and compares them one by one:
 *   C168-DIFF <case> host=<golden> guest=<value>
 *   C168-CHECK PASS|FAIL n=<golden lines> matched=<n> diffs=<n>
 * Cases whose host golden is a CRASH line are not counted.
 */
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <glob.h>
#include <langinfo.h>
#include <limits.h>
#include <locale.h>
#include <monetary.h>
#include <regex.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>
#include <xlocale.h>

#define MAXCASES 1024
#define MAXRES 2048

struct c168_case {
	const char *name;
	void (*fn)();
	int arg;
};

static struct c168_case c168_cases[MAXCASES];
static int c168_ncases;
static char c168_res[MAXRES];
static size_t c168_resn;

static void
r(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

static void
r(const char *fmt, ...)
{
	va_list ap;
	int n;

	if (c168_resn >= sizeof(c168_res) - 1)
		return;
	va_start(ap, fmt);
	n = vsnprintf(c168_res + c168_resn, sizeof(c168_res) - c168_resn, fmt, ap);
	va_end(ap);
	if (n > 0)
		c168_resn += (size_t)n < sizeof(c168_res) - c168_resn
		    ? (size_t)n : sizeof(c168_res) - c168_resn - 1;
}

static void
hex(const char *tag, const void *p, size_t n)
{
	const unsigned char *b = p;
	size_t i;

	r("%s=%zu:", tag, n);
	for (i = 0; i < n && i < 48; i++)
		r("%02x", b[i]);
	r(";");
}

static const char *
esc(const char *s)
{
	static char out[1024];
	size_t o = 0;

	if (!s)
		return "(null)";
	for (; *s && o < sizeof(out) - 8; s++) {
		unsigned char c = (unsigned char)*s;

		if (c == '\\' || c == '=')
			out[o++] = '\\', out[o++] = (char)c;
		else if (c == '\n')
			out[o++] = '\\', out[o++] = 'n';
		else if (c == '\t')
			out[o++] = '\\', out[o++] = 't';
		else if (c < 0x20 || c >= 0x7f)
			o += (size_t)snprintf(out + o, sizeof(out) - o, "\\x%02x", c);
		else
			out[o++] = (char)c;
	}
	out[o] = 0;
	return out;
}

static void
add(const char *name, void (*fn)(), int arg)
{
	if (c168_ncases >= MAXCASES)
		return;
	c168_cases[c168_ncases].name = name;
	c168_cases[c168_ncases].fn = fn;
	c168_cases[c168_ncases].arg = arg;
	c168_ncases++;
}

static void
addf(const char *prefix, int idx, void (*fn)())
{
	char name[64];

	snprintf(name, sizeof(name), "%s.%d", prefix, idx);
	add(strdup(name), fn, idx);
}

/* ---------------- string / error tables ---------------- */

static void
case_strerror(int e)
{
	errno = 0;
	r("s=%s errno=%d", esc(strerror(e)), errno);
}

static void
case_strerror_r(int e)
{
	char b[8];
	int rc;

	memset(b, 'X', sizeof(b));
	rc = strerror_r(e, b, sizeof(b));
	r("rc=%d b=%s", rc, esc(b));
}

static void
case_strsignal(int s)
{
	r("s=%s", esc(strsignal(s)));
}

static void
case_strmode(int m)
{
	char b[16];

	strmode((mode_t)m, b);
	r("m=%s", esc(b));
}

static void
case_strnlen(void)
{
	r("a=%zu b=%zu c=%zu",
	    strnlen("abc", 0), strnlen("abc", 3), strnlen("abc", 9));
}

static void
case_memmem(void)
{
	const char *h = "abababa";

	r("empty=%d mid=%td miss=%td long=%td ov=%td",
	    memmem(h, 7, "", 0) == NULL,
	    (char *)memmem(h, 7, "bab", 3) - h,
	    (ptrdiff_t)(memmem(h, 7, "zz", 2) == NULL ? -1 : 0),
	    (ptrdiff_t)(memmem(h, 3, "ababa", 5) == NULL ? -1 : 0),
	    (char *)memmem("aaab", 4, "aab", 3) - "aaab");
}

static void
case_strnstr(void)
{
	r("hit=%td limit=%td empty=%td miss=%d",
	    strnstr("hello world", "world", 11) - "hello world",
	    (ptrdiff_t)(strnstr("hello world", "world", 5) == NULL ? -1 : 0),
	    (ptrdiff_t)(strnstr("abc", "", 3) == NULL ? -1 : 0),
	    strnstr("abc", "bc", 2) == NULL);
}

static void
case_strsep(int n)
{
	char buf[64];
	char *p, *s = buf;
	int i = 0, hit = -1;

	snprintf(buf, sizeof(buf), n ? "a,,b,c" : ",,,");
	while ((p = strsep(&s, ",")) != NULL) {
		if (i == n && p && *p)
			hit = (int)(p - buf);
		i++;
	}
	r("tokens=%d hit=%d end=%d", i, hit, s == NULL);
}

static void
case_strtok_r(void)
{
	char a[32] = " a b  c ", b[32] = " a b  c ";
	char *save = NULL, *t1, *t2, *t3;

	t1 = strtok_r(a, " ", &save);
	t2 = strtok_r(NULL, " ", &save);
	t3 = strtok_r(NULL, " ", &save);
	r("t=%s,%s,%s next=%d", esc(t1), esc(t2), esc(t3),
	    strtok_r(NULL, " ", &save) == NULL);
	r("rest=%s", esc(a + (t3 - a) + strlen(t3)));
	(void)b;
}

static void
case_strlcpy(int n)
{
	char b[8];
	size_t rc;

	memset(b, 'X', sizeof(b));
	rc = strlcpy(b, n ? "abcdefgh" : "", n ? sizeof(b) : 0);
	if (n)
		r("rc=%zu b=%s", rc, esc(b));
	else
		r("rc=%zu b0=%d", rc, b[0] == 'X');
}

static void
case_strlcat(int n)
{
	char b[8];
	size_t rc;

	strlcpy(b, "abc", sizeof(b));
	if (n)
		rc = strlcat(b, "defgh", 6);
	else
		rc = strlcat(b, "defgh", 0);
	r("rc=%zu b=%s", rc, esc(b));
}

static void
case_stpncpy(void)
{
	char b[8];

	memset(b, 'X', sizeof(b));
	r("ret=%td pad=%d", stpncpy(b, "ab", 5) - b, b[3] == 'X');
}

static void
case_memccpy(void)
{
	char b[8];

	memset(b, 0, sizeof(b));
	r("hit=%td c=%d miss=%d",
	    (char *)memccpy(b, "abc", 'b', 3) - b, b[2],
	    memccpy(b, "abc", 'z', 3) == NULL);
}

/* ---------------- stdio ---------------- */

static void
case_snprintf(int n)
{
	char b[128];
	int rc = 0;

	switch (n) {
	case 0: rc = snprintf(b, sizeof b, "[%#o|%#x|%.0d|%+d|% d]", 8, 0, 0, 5, 5); break;
	case 1: rc = snprintf(b, sizeof b, "[%5s|%-5c|%05d|%.3s]", "ab", 'x', -42, "abcdef"); break;
	case 2: rc = snprintf(b, sizeof b, "[%hhd|%hd|%jd|%zu|%tx]", 300, 70000,
		    (intmax_t)-9, (size_t)1 << 40, (ptrdiff_t)255); break;
	case 3: rc = snprintf(b, sizeof b, "[%a|%.0a|%#.0f|%.0e|%g]", 1.0, 1.5, 2.5, 0.0, 0.0001); break;
	case 4: rc = snprintf(b, sizeof b, "[%10.3f|%-10.3e|%+.2g]", -1.5, 1234.5, 0.0); break;
	case 5: rc = snprintf(b, 0, "abc%n", &rc); r("rc0=%d", rc); return;
	case 6: { int nn = -1; rc = snprintf(b, sizeof b, "abc%n", &nn); r("rc=%d n=%d", rc, nn); return; }
	case 7: errno = ENOENT; rc = snprintf(b, sizeof b, "[%m|%m]"); break;
	case 8: rc = snprintf(b, sizeof b, "[%.*s|%*d|%-*d]", 2, "abcdef", 5, 7, 5, 7); break;
	default: rc = snprintf(b, sizeof b, "[%lc|%ls]", (wint_t)L'Z', L"wide"); break;
	}
	r("rc=%d b=%s", rc, esc(b));
}

static void
case_sscanf(int n)
{
	int a = -1, c = -1, rc = 0;
	char s[32] = "?";
	unsigned u = 0;

	switch (n) {
	case 0: rc = sscanf("12 34", "%d %d", &a, &c); break;
	case 1: rc = sscanf("12x", "%d%n", &a, &c); break;
	case 2: rc = sscanf("abc", "%[a-z]", s); break;
	case 3: rc = sscanf("a,b", "%[^,],%s", s, s + 8); break;
	case 4: rc = sscanf("  42", "%*d%d", &a); break;
	case 5: rc = sscanf("", "%d", &a); break;
	case 6: rc = sscanf("0x10", "%i", &a); break;
	case 7: rc = sscanf("4294967295", "%u", &u); break;
	default: rc = sscanf("123abc", "%3d%s", &a, s); break;
	}
	r("rc=%d a=%d c=%d s=%s u=%u", rc, a, c, esc(s), u);
}

static void
case_fmemopen(int n)
{
	char buf[16];
	FILE *f;

	memset(buf, 'X', sizeof buf);
	switch (n) {
	case 0:
		memcpy(buf, "hello", 5);
		f = fmemopen(buf, 8, "r");
		r("getc=%d tell=%ld eof=%d", fgetc(f), ftell(f), feof(f));
		fclose(f);
		return;
	case 1:
		f = fmemopen(buf, 8, "w");
		r("put=%d tell=%ld", fputc('a', f), ftell(f));
		fflush(f);
		r("flush=%ld x=%d", ftell(f), buf[2] == 0);
		fclose(f);
		return;
	case 2:
		f = fmemopen(buf, 8, "w+");
		fputs("abc", f);
		fseek(f, 1, SEEK_SET);
		r("seek=%d", fputs("Z", f));
		fflush(f);
		r("buf=%s", esc(buf));
		fclose(f);
		return;
	case 3:
		f = fmemopen(buf, 8, "a");
		fputs("ab", f);
		fflush(f);
		r("tell=%ld x=%d", ftell(f), buf[0] == 'X');
		fclose(f);
		return;
	default:
		f = fmemopen(buf, 8, "r+");
		fseek(f, 6, SEEK_SET);
		r("put=%d", fputc('q', f));
		fflush(f);
		r("x=%d q=%d", buf[6] == 'q', buf[7]);
		fclose(f);
		return;
	}
}

static void
case_memstream(int n)
{
	char *p = NULL;
	size_t sz = 99;
	FILE *f = open_memstream(&p, &sz);

	switch (n) {
	case 0: fputs("abc", f); break;
	case 1: fputs("abc", f); fseek(f, 1, SEEK_SET); fputs("Z", f); break;
	case 2: fputc('a', f); fputc(0, f); fputc('b', f); break;
	case 3: fputs("abc", f); fflush(f); fputs("de", f); break;
	default: fputs("abc", f); fclose(f); r("after.close=%s sz=%zu", esc(p), sz); free(p); return;
	}
	fclose(f);
	r("sz=%zu p=%s", sz, esc(p));
	free(p);
}

static void
case_getdelim(void)
{
	FILE *f = tmpfile();
	char *line = NULL;
	size_t cap = 0;
	ssize_t n1, n2, n3;

	fputs("ab\ncd", f);
	rewind(f);
	n1 = getline(&line, &cap, f);
	n2 = getline(&line, &cap, f);
	n3 = getline(&line, &cap, f);
	r("n=%zd,%zd,%zd line=%s cap=%zu", n1, n2, n3, esc(line), cap);
	free(line);
	fclose(f);
}

static void
case_fgetln(void)
{
	FILE *f = tmpfile();
	size_t len = 0;
	char *s;

	fputs("one\ntwo", f);
	rewind(f);
	s = fgetln(f, &len);
	r("a=%zu:%s ", len, esc(s));
	s = fgetln(f, &len);
	r("b=%zu:%s ", len, esc(s));
	s = fgetln(f, &len);
	r("c=%zu eof=%d", len, feof(f));
	fclose(f);
}

static void
case_ungetc(int n)
{
	FILE *f = tmpfile();
	int a = -1, b = -1, c = -1;

	fputs("xy", f);
	rewind(f);
	switch (n) {
	case 0: a = fgetc(f); b = ungetc('Q', f); c = fgetc(f); break;
	case 1: a = ungetc('Q', f); b = fgetc(f); break;
	case 2: a = ungetc(EOF, f); break;
	case 3: a = fgetc(f); b = ungetc('Q', f); c = fseek(f, 1, SEEK_SET); break;
	default: a = fgetc(f); b = ungetc('Q', f); c = ungetc('R', f); r("third=%d", ungetc('S', f)); break;
	}
	r("a=%d b=%d c=%d tell=%ld", a, b, c, ftell(f));
	fclose(f);
}

static void
case_stdio_flags(void)
{
	FILE *f = tmpfile();

	fputs("abc", f);
	rewind(f);
	fgetc(f);
	r("eof0=%d err0=%d", feof(f), ferror(f));
	fgetc(f); fgetc(f);
	fgetc(f);
	r("eof1=%d err1=%d", feof(f), ferror(f));
	clearerr(f);
	r("eof2=%d err2=%d", feof(f), ferror(f));
	r("seek=%d", fseek(f, 0, SEEK_SET));
	fclose(f);
}

static void
case_fread_write(void)
{
	FILE *f = tmpfile();
	char b[8];
	size_t n;

	n = fwrite("abcdef", 1, 6, f);
	r("w=%zu", n);
	fflush(f);
	fseek(f, 0, SEEK_SET);
	memset(b, 'X', sizeof b);
	n = fread(b, 3, 2, f);
	b[6] = 0;
	r("r=%zu b=%s", n, esc(b));
	n = fread(b, 4, 4, f);
	r("short=%zu eof=%d", n, feof(f));
	r("size0=%zu", fread(b, 0, 4, f));
	fclose(f);
}

static void
case_fwide(int n)
{
	FILE *f = tmpfile();

	fputs(n ? "\xc3\xa9" : "ab", f);
	rewind(f);
	r("before=%d", fwide(f, 0));
	switch (n) {
	case 0: r("byte=%d after=%d", fgetc(f), fwide(f, 0)); break;
	case 1: r("wide=%d after=%d", fgetwc(f), fwide(f, 0)); break;
	default: r("set=%d", fwide(f, -1)); break;
	}
	fclose(f);
}

static void
case_fdopen_pipe(void)
{
	int p[2];
	FILE *f;

	pipe(p);
	write(p[1], "hi", 2);
	close(p[1]);
	f = fdopen(p[0], "r");
	r("c=%d c2=%d eof=%d", fgetc(f), fgetc(f), feof(f));
	fclose(f);
}

/* ---------------- fnmatch / glob ---------------- */

static void
case_fnmatch(int n)
{
	const char *s = "abc", *p = "abc";

	switch (n) {
	case 0: r("%d", fnmatch("a*", s, 0)); break;
	case 1: r("%d", fnmatch("A*", s, FNM_CASEFOLD)); break;
	case 2: r("%d", fnmatch("*", "a/b", FNM_PATHNAME)); break;
	case 3: r("%d", fnmatch("*", "a/b", 0)); break;
	case 4: r("%d", fnmatch("[b-c]*", s, 0)); break;
	case 5: r("%d", fnmatch("[!b]*", s, 0)); break;
	case 6: r("%d", fnmatch("[!b]*", s, FNM_PATHNAME)); break;
	case 7: r("%d", fnmatch("\\*", p, 0)); break;
	case 8: r("%d", fnmatch("\\*", "*", 0)); break;
	case 9: r("%d", fnmatch("\\*", "*", FNM_NOESCAPE)); break;
	case 10: r("%d", fnmatch(".*", ".x", FNM_PERIOD)); break;
	case 11: r("%d", fnmatch("?x", ".x", FNM_PERIOD)); break;
	case 12: r("%d", fnmatch("[]]", "]", 0)); break;
	case 13: r("%d", fnmatch("[a-]", "-", 0)); break;
	case 14: r("%d", fnmatch("", "", 0)); break;
	default: r("%d", fnmatch("abc", "abcd", 0)); break;
	}
}

static void
case_glob(int n)
{
	glob_t g;
	char tmpl[] = "/tmp/c168globXXXXXX";
	const char *dir = mkdtemp(tmpl);
	char p1[128], p2[128];
	int rc;

	snprintf(p1, sizeof p1, "%s/b", dir);
	snprintf(p2, sizeof p2, "%s/a", dir);
	close(open(p1, O_CREAT | O_WRONLY, 0644));
	close(open(p2, O_CREAT | O_WRONLY, 0644));
	memset(&g, 0, sizeof g);
	switch (n) {
	case 0: snprintf(p1, sizeof p1, "%s/*", dir);
		rc = glob(p1, 0, NULL, &g);
		r("rc=%d n=%zu e0=%s e1=%s", rc, g.gl_pathc, g.gl_pathv && g.gl_pathv[0] ? basename(g.gl_pathv[0]) : "-", g.gl_pathc > 1 ? basename(g.gl_pathv[1]) : "-");
		break;
	case 1: snprintf(p1, sizeof p1, "%s/zzz", dir);
		rc = glob(p1, 0, NULL, &g);
		r("rc=%d n=%zu", rc, g.gl_pathc);
		globfree(&g);
		memset(&g, 0, sizeof g);
		rc = glob(p1, GLOB_NOCHECK, NULL, &g);
		r("nc=%d n=%zu tail=%s", rc, g.gl_pathc,
		    g.gl_pathc ? strrchr(g.gl_pathv[0], '/') + 1 : "-");
		break;
	case 2: snprintf(p1, sizeof p1, "%s/*", dir);
		rc = glob(p1, GLOB_MARK, NULL, &g);
		r("rc=%d n=%zu slash=%d", rc, g.gl_pathc,
		    g.gl_pathc ? g.gl_pathv[0][strlen(g.gl_pathv[0]) - 1] == '/' : -1);
		break;
	case 3: snprintf(p1, sizeof p1, "%s/{a,b}", dir);
		rc = glob(p1, GLOB_BRACE, NULL, &g);
		r("rc=%d n=%zu", rc, g.gl_pathc);
		break;
	case 4: snprintf(p1, sizeof p1, "%s/{a,b}", dir);
		rc = glob(p1, 0, NULL, &g);
		r("rc=%d n=%zu", rc, g.gl_pathc);
		break;
	case 5: snprintf(p1, sizeof p1, "%s/*", dir);
		rc = glob(p1, GLOB_NOSORT, NULL, &g);
		r("rc=%d n=%zu", rc, g.gl_pathc);
		break;
	default: snprintf(p1, sizeof p1, "%s/.*", dir);
		rc = glob(p1, 0, NULL, &g);
		r("rc=%d n=%zu", rc, g.gl_pathc);
		break;
	}
	globfree(&g);
	unlink(p1);
	unlink(p2);
	rmdir(dir);
}

/* ---------------- regex ---------------- */

static void
case_regcomp_err(int n)
{
	const char *pats[] = { "[", "(", "*a", "a{", "a{2,1}", "\\", "a\\", "[z-a]", "a**", "(a" };
	regex_t re;
	int rc = regcomp(&re, pats[n % 10], REG_EXTENDED);

	if (rc == 0) {
		r("rc=0");
		regfree(&re);
	} else {
		char b[128];

		regerror(rc, &re, b, sizeof b);
		r("rc=%d e=%s", rc, esc(b));
	}
}

static void
case_regexec(int n)
{
	struct { const char *pat, *str; int flags; } t[] = {
		{ "a+b", "xxaaab", 0 },
		{ "^b", "a\nb", 0 },
		{ "^b", "a\nb", REG_NEWLINE },
		{ "b$", "ab\n", 0 },
		{ "b$", "ab\n", REG_NEWLINE },
		{ "(a)(b)?", "za", 0 },
		{ "\\(a\\)b\\1", "ab a", 0 },
		{ "a{2,3}", "aaaa", 0 },
		{ "x*", "abc", 0 },
		{ "a|", "b", 0 },
		{ "b", "abc", REG_NOTBOL },
		{ "^b", "ab", REG_NOTBOL },
		{ "c", "abcd", REG_STARTEND },
		{ "[[:alpha:]]+", "12ab34", 0 },
		{ "(?:a)", "a", 0 },
	};
	regex_t re;
	regmatch_t m[3];
	int rc, eflags = t[n].flags;

	rc = regcomp(&re, t[n].pat, (n == 6 ? 0 : REG_EXTENDED) | (eflags & REG_NEWLINE));
	if (rc) {
		r("comp=%d", rc);
		return;
	}
	if (eflags & REG_STARTEND) {
		m[0].rm_so = 2;
		m[0].rm_eo = 4;
		eflags |= REG_NOSUB & 0;
		m[1].rm_so = m[2].rm_so = -1;
		rc = regexec(&re, t[n].str, 1, m, eflags);
		r("rc=%d m=%d,%d", rc, rc ? -9 : (int)m[0].rm_so, rc ? -9 : (int)m[0].rm_eo);
	} else {
		m[0].rm_so = m[1].rm_so = m[2].rm_so = -2;
		rc = regexec(&re, t[n].str, 3, m, eflags);
		r("rc=%d m=%d,%d %d,%d %d,%d", rc,
		    (int)m[0].rm_so, (int)m[0].rm_eo,
		    (int)m[1].rm_so, (int)m[1].rm_eo,
		    (int)m[2].rm_so, (int)m[2].rm_eo);
	}
	regfree(&re);
}

/* ---------------- time ---------------- */

static void
case_strftime(int n)
{
	static const char *fmts[] = {
		"%a %A %b %B %c %C %d %D %e", "%F %g %G %h %H %I %j %k %l",
		"%m %M %n %p %P %r %R %s %S", "%t %T %u %U %V %w %W %x %X",
		"%y %Y %z %Z %%", "%Z %z", "%s", "%Ec %Ex %EX", "%10d|%-10d|%_d|%0d",
	};
	struct tm tm;
	time_t t = (time_t)1000000000;
	char b[512];

	gmtime_r(&t, &tm);
	if (n >= 8) {
		tzset();
		localtime_r(&t, &tm);
	}
	strftime(b, sizeof b, fmts[n], &tm);
	r("b=%s", esc(b));
}

static void
case_strftime_tz(int n)
{
	static const time_t ts[] = { 0, 1000000000, 1700000000, 1710057600 };
	static const char *const tzs[] = { "UTC",
	    "EST5EDT,M3.2.0,M11.1.0", "EST5EDT,M3.2.0,M11.1.0", "<+0530>-5:30" };
	struct tm tm;
	char b[128];

	setenv("TZ", tzs[n % 4], 1);
	tzset();
	localtime_r(&ts[n % 4], &tm);
	strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S %z %Z %j %U %W %V", &tm);
	r("b=%s", esc(b));
	strftime(b, sizeof b, "%s", &tm);
	r("s=%s", esc(b));
}

static void
case_strftime_size(void)
{
	struct tm tm;
	char b[16];
	size_t rc;
	int i;

	gmtime_r(&(time_t){ 1000000000 }, &tm);
	memset(b, 'X', sizeof b);
	for (i = 0; i <= 4; i++) {
		size_t got = strftime(b, (size_t)i, "%Y", &tm);
		r("%d rc=%zu b0=%c", i, got, b[0]);
	}
	b[0] = 'X';
	rc = strftime(b, 2, "%Y", &tm);
	r("trunc rc=%zu b=%c%c", rc, b[0], b[1]);
}

static void
case_strptime(int n)
{
	static const struct { const char *s, *f; } t[] = {
		{ "2024-02-29 12:34:56", "%Y-%m-%d %H:%M:%S" },
		{ "1700000000", "%s" },
		{ "+0530", "%z" },
		{ "UTC", "%Z" },
		{ "2024 060", "%Y %j" },
		{ "11/24 2024", "%U/%y %Y" },
		{ "2024-01-02x", "%Y-%m-%d" },
		{ "2024-13-01", "%Y-%m-%d" },
		{ "", "%Y" },
		{ "abc", "%Y" },
	};
	struct tm tm;
	char *end;
	int rc;

	memset(&tm, 0, sizeof tm);
	rc = (end = strptime(t[n].s, t[n].f, &tm)) != NULL;
	r("ok=%d off=%td y=%d m=%d d=%d H=%d M=%d S=%d j=%d wd=%d isdst=%d",
	    rc, end ? end - t[n].s : -1, tm.tm_year, tm.tm_mon, tm.tm_mday,
	    tm.tm_hour, tm.tm_min, tm.tm_sec, tm.tm_yday, tm.tm_wday, tm.tm_isdst);
}

static void
case_strptime_raw(void)
{
	struct tm tm;
	unsigned char *b = (unsigned char *)&tm;
	char *e;
	size_t i;

	memset(&tm, 0xAA, sizeof tm);
	e = strptime("2024-02-29", "%Y-%m-%d", &tm);
	r("ok=%d off=%td isdst=%d zone=%d gmtoff=%ld raw=",
	    e != NULL, e ? e - "2024-02-29" : -1, tm.tm_isdst,
	    tm.tm_zone != NULL, tm.tm_gmtoff);
	for (i = 0; i < sizeof tm; i++)
		r("%02x", b[i]);
}

static void
case_time_conv(int n)
{
	struct tm tm;
	time_t t;
	char b[64];

	switch (n) {
	case 0: tm = (struct tm){ .tm_year = 100, .tm_mon = 0, .tm_mday = 1 };
		t = timegm(&tm); r("t=%lld", (long long)t); break;
	case 1: tm = (struct tm){ .tm_year = 124, .tm_mon = 12, .tm_mday = 40, .tm_hour = 25 };
		t = timegm(&tm); r("t=%lld y=%d m=%d d=%d H=%d", (long long)t, tm.tm_year, tm.tm_mon, tm.tm_mday, tm.tm_hour); break;
	case 2: tm = (struct tm){ .tm_year = 100, .tm_mon = 1, .tm_mday = 29 };
		t = mktime(&tm); r("t=%lld yday=%d wday=%d", (long long)t, tm.tm_yday, tm.tm_wday); break;
	case 3: t = (time_t)-1; gmtime_r(&t, &tm); r("y=%d m=%d d=%d", tm.tm_year, tm.tm_mon, tm.tm_mday); break;
	case 4: t = (time_t)0; gmtime_r(&t, &tm); strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &tm); r("b=%s", b); break;
	case 5: t = (time_t)951782400; gmtime_r(&t, &tm); r("y=%d m=%d d=%d", tm.tm_year, tm.tm_mon, tm.tm_mday); break;
	default: r("diff=%.0f", difftime((time_t)100, (time_t)40)); break;
	}
}

static void
case_asctime(int n)
{
	struct tm tm = { .tm_year = 100, .tm_mon = 0, .tm_mday = 2, .tm_hour = 3,
	    .tm_min = 4, .tm_sec = 5, .tm_wday = 0, .tm_yday = 1, .tm_isdst = -1 };
	char b[64];

	if (n == 0)
		snprintf(b, sizeof b, "%s", asctime(&tm));
	else
		snprintf(b, sizeof b, "%s", ctime(&(time_t){ 0 }));
	r("b=%s", esc(b));
}

/* ---------------- locale ---------------- */

static void
case_setlocale(int n)
{
	static const char *names[] = { "C", "POSIX", "C.UTF-8", "en_US.UTF-8",
	    "xx_YY.UTF-8", "UTF-8", "" };
	const char *p = setlocale(n % 8 ? LC_CTYPE : LC_ALL, names[n]);

	r("p=%s", esc(p));
	if (p)
		r("codeset=%s mb=%d", esc(nl_langinfo(CODESET)), MB_CUR_MAX);
	setlocale(LC_ALL, "C");
}

static void
case_localeconv(int n)
{
	struct lconv *l;

	setlocale(LC_ALL, n ? "en_US.UTF-8" : "C");
	l = localeconv();
	r("dp=%s ts=%s gr=%s cs=%s mdp=%s mts=%s mgr=%s ps=%s ns=%s",
	    esc(l->decimal_point), esc(l->thousands_sep), esc(l->grouping),
	    esc(l->currency_symbol), esc(l->mon_decimal_point),
	    esc(l->mon_thousands_sep), esc(l->mon_grouping),
	    esc(l->positive_sign), esc(l->negative_sign));
	r("frac=%d,%d iprec=%d icurr=%d nprec=%d ncurr=%d pcs=%d psep=%d ncs=%d nsep=%d",
	    l->frac_digits, l->int_frac_digits, l->int_p_cs_precedes,
	    l->int_n_cs_precedes, l->n_sign_posn, l->p_sign_posn,
	    l->p_cs_precedes, l->p_sep_by_space, l->n_cs_precedes, l->n_sep_by_space);
	setlocale(LC_ALL, "C");
}

static void
case_nl_langinfo(int n)
{
	static const nl_item items[] = {
		CODESET, D_T_FMT, D_FMT, T_FMT, T_FMT_AMPM, AM_STR, PM_STR,
		DAY_1, DAY_7, ABDAY_1, ABDAY_7, MON_1, MON_12, ABMON_1,
		ABMON_12, RADIXCHAR, THOUSEP, CRNCYSTR, YESEXPR, NOEXPR,
		ERA, ERA_D_T_FMT, ALT_DIGITS,
	};
	char *p;

	setlocale(LC_ALL, n ? "en_US.UTF-8" : "C");
	p = nl_langinfo(items[n % 23]);
	r("i=%d p=%s", (int)items[n % 23], esc(p));
	setlocale(LC_ALL, "C");
}

static void
case_xlocale(int n)
{
	locale_t loc = newlocale(n ? LC_ALL_MASK : LC_ALL_MASK, n ? "en_US.UTF-8" : "C", NULL);
	locale_t dup, old;
	struct lconv *l;
	char b[64];

	if (!loc) {
		r("new=NULL errno=%d", errno);
		return;
	}
	dup = duplocale(loc);
	old = uselocale(loc);
	l = localeconv();
	r("dp=%s cs=%s", esc(l->decimal_point), esc(l->currency_symbol));
	uselocale(old);
	r("nl=%s", esc(nl_langinfo_l(CODESET, loc)));
	strftime_l(b, sizeof b, "%A %p", &(struct tm){ .tm_year = 124, .tm_mon = 0,
	    .tm_mday = 1, .tm_wday = 1 }, loc);
	r("ft=%s", esc(b));
	r("dup=%d", dup != NULL);
	if (dup)
		freelocale(dup);
	freelocale(loc);
	r("after=%d", uselocale((locale_t)0) != NULL);
}

static void
case_mbrtowc(int n)
{
	mbstate_t st;
	wchar_t wc = 0xffff;
	size_t rc;

	memset(&st, 0, sizeof st);
	switch (n) {
	case 0: rc = mbrtowc(&wc, "a", 1, &st); break;
	case 1: rc = mbrtowc(&wc, "\xc3\xa9", 2, &st); break;
	case 2: rc = mbrtowc(&wc, "\xc3", 1, &st); break;
	case 3: rc = mbrtowc(&wc, "\xff", 1, &st); break;
	case 4: rc = mbrtowc(&wc, "", 1, &st); break;
	case 5: rc = mbrtowc(&wc, "\xc0\xaf", 2, &st); break;
	case 6: rc = mbrtowc(&wc, "\xed\xa0\x80", 3, &st); break;
	default: rc = mbrtowc(&wc, "\xf4\x90\x80\x80", 4, &st); break;
	}
	r("rc=%zd wc=%#x errno=%d", (ssize_t)rc, (unsigned)wc, errno);
}

static void
case_wcrtomb(int n)
{
	mbstate_t st;
	char b[8];
	size_t rc;

	memset(&st, 0, sizeof st);
	memset(b, 'X', sizeof b);
	switch (n) {
	case 0: rc = wcrtomb(b, L'a', &st); break;
	case 1: rc = wcrtomb(b, 0x00e9, &st); break;
	case 2: rc = wcrtomb(b, 0x20ac, &st); break;
	case 3: rc = wcrtomb(b, 0xd800, &st); break;
	default: rc = wcrtomb(b, 0x110000, &st); break;
	}
	r("rc=%zd b=%s errno=%d", (ssize_t)rc, esc(b), errno);
}

static void
case_wcwidth_tab(int n)
{
	static const int cps[] = { 0, 1, 0x7f, 0x80, 0xad, 0x300, 0x1100, 0x2e80,
	    0x303f, 0x4e00, 0xac00, 0xfe0f, 0xff01, 0x1f600, 0x200b, 0x488 };
	int cp = cps[n % 16];
	int w = wcwidth((wchar_t)cp);

	r("cp=%#x w=%d iw=%d wd=%d al=%d pr=%d", cp, w,
	    iswprint((wint_t)cp), iswdigit((wint_t)cp),
	    iswalnum((wint_t)cp), iswpunct((wint_t)cp));
}

static void
case_mbsrtowcs(int n)
{
	const char *s = n ? "a\xc3\xa9z" : "";
	mbstate_t st;
	wchar_t w[8];
	size_t rc;

	memset(&st, 0, sizeof st);
	memset(w, 0, sizeof w);
	rc = mbsrtowcs(w, &s, 8, &st);
	r("rc=%zd w=%#x,%#x,%#x rest=%d", (ssize_t)rc, w[0], w[1], w[2], s == NULL);
	r("mb=%d mblen=%d", MB_CUR_MAX, mblen("a", 4));
}

static void
case_ctype_l(void)
{
	locale_t c = newlocale(LC_ALL_MASK, "C", NULL);
	locale_t u = newlocale(LC_ALL_MASK, "en_US.UTF-8", NULL);

	r("c=%d,%d,%d u=%d,%d,%d", isalpha_l('a', c), isdigit_l('a', c),
	    toupper_l('a', c), isalpha_l(0xe9, u), iswalpha_l(0xe9, u),
	    towupper_l(0xe9, u));
	freelocale(c);
	freelocale(u);
}

static void
case_newlocale_mask(int n)
{
	static const int masks[] = { LC_CTYPE_MASK, LC_COLLATE_MASK, LC_TIME_MASK,
	    LC_NUMERIC_MASK, LC_MONETARY_MASK, LC_MESSAGES_MASK, LC_ALL_MASK };
	locale_t l = newlocale(masks[n % 7], "en_US.UTF-8", NULL);

	r("ok=%d errno=%d q=%s", l != NULL, errno,
	    l ? esc(querylocale(masks[n % 7], l)) : "-");
	if (l)
		freelocale(l);
}

static void
case_mbrlen(void)
{
	mbstate_t st;
	size_t rc;

	memset(&st, 0, sizeof st);
	rc = mbrlen("\xc3", 1, &st);
	r("a=%zd", (ssize_t)rc);
	rc = mbrlen("\xa9", 1, &st);
	r("b=%zd", (ssize_t)rc);
	rc = mbrlen("a", 1, NULL);
	r("c=%zd", (ssize_t)rc);
}

static void
case_abi(void)
{
	r("tm=%zu isdst=%zu gmtoff=%zu zone=%zu mbs=%zu lconv=%zu",
	    sizeof(struct tm), offsetof(struct tm, tm_isdst),
	    offsetof(struct tm, tm_gmtoff), offsetof(struct tm, tm_zone),
	    sizeof(mbstate_t), sizeof(struct lconv));
}

/* ---------------- main ---------------- */

static int
run_case(const struct c168_case *c, char *out, size_t cap)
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
		c168_resn = 0;
		c168_res[0] = 0;
		errno = 0;
		c->fn(c->arg);
		(void)!write(1, c168_res, strlen(c168_res));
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
	unsetenv("LC_CTYPE");
	unsetenv("LC_COLLATE");
	unsetenv("LC_TIME");
	setenv("TZ", "UTC", 1);
	tzset();

	for (i = 0; i <= 106; i++)
		addf("strerror", i, case_strerror);
	add("strerror.neg", case_strerror, -1);
	add("strerror.big", case_strerror, 32767);
	add("strerror.1000", case_strerror, 1000);
	add("strerror_r.0", case_strerror_r, 0);
	add("strerror_r.2", case_strerror_r, 2);
	add("strerror_r.100", case_strerror_r, 100);
	for (i = 0; i <= 32; i++)
		addf("strsignal", i, case_strsignal);
	for (i = 0; i < 16; i++)
		addf("strmode", i, case_strmode);
	add("strmode.suid", case_strmode, S_IFREG | 04755);
	add("strmode.sticky", case_strmode, S_IFDIR | 01777);
	add("strnlen", case_strnlen, 0);
	add("memmem", case_memmem, 0);
	add("strnstr", case_strnstr, 0);
	add("strsep.0", case_strsep, 0);
	add("strsep.1", case_strsep, 1);
	add("strtok_r", case_strtok_r, 0);
	add("strlcpy.0", case_strlcpy, 0);
	add("strlcpy.1", case_strlcpy, 1);
	add("strlcat.0", case_strlcat, 0);
	add("strlcat.1", case_strlcat, 1);
	add("stpncpy", case_stpncpy, 0);
	add("memccpy", case_memccpy, 0);

	for (i = 0; i < 10; i++)
		addf("snprintf", i, case_snprintf);
	for (i = 0; i < 8; i++)
		addf("sscanf", i, case_sscanf);
	for (i = 0; i < 4; i++)
		addf("fmemopen", i, case_fmemopen);
	for (i = 0; i < 4; i++)
		addf("memstream", i, case_memstream);
	add("getdelim", case_getdelim, 0);
	add("fgetln", case_fgetln, 0);
	for (i = 0; i < 4; i++)
		addf("ungetc", i, case_ungetc);
	add("stdio_flags", case_stdio_flags, 0);
	add("fread_write", case_fread_write, 0);
	for (i = 0; i < 3; i++)
		addf("fwide", i, case_fwide);
	add("fdopen_pipe", case_fdopen_pipe, 0);

	for (i = 0; i < 15; i++)
		addf("fnmatch", i, case_fnmatch);
	for (i = 0; i < 7; i++)
		addf("glob", i, case_glob);

	for (i = 0; i < 10; i++)
		addf("regcomp", i, case_regcomp_err);
	for (i = 0; i < 15; i++)
		addf("regexec", i, case_regexec);

	for (i = 0; i < 11; i++)
		addf("strftime", i, case_strftime);
	for (i = 0; i < 4; i++)
		addf("strftime_tz", i, case_strftime_tz);
	add("strftime_size", case_strftime_size, 0);
	for (i = 0; i < 10; i++)
		addf("strptime", i, case_strptime);
	add("strptime_raw", case_strptime_raw, 0);
	for (i = 0; i < 7; i++)
		addf("time", i, case_time_conv);
	add("asctime", case_asctime, 0);
	add("ctime", case_asctime, 1);

	for (i = 0; i < 7; i++)
		addf("setlocale", i, case_setlocale);
	add("localeconv.C", case_localeconv, 0);
	add("localeconv.US", case_localeconv, 1);
	for (i = 0; i < 23; i++)
		addf("nl_langinfo", i, case_nl_langinfo);
	for (i = 0; i < 2; i++)
		addf("xlocale", i, case_xlocale);
	for (i = 0; i < 8; i++)
		addf("mbrtowc", i, case_mbrtowc);
	for (i = 0; i < 5; i++)
		addf("wcrtomb", i, case_wcrtomb);
	for (i = 0; i < 16; i++)
		addf("wcwidth", i, case_wcwidth_tab);
	for (i = 0; i < 2; i++)
		addf("mbsrtowcs", i, case_mbsrtowcs);
	for (i = 0; i < 7; i++)
		addf("newlocale_mask", i, case_newlocale_mask);
	add("ctype_l", case_ctype_l, 0);
	add("mbrlen", case_mbrlen, 0);
	add("abi", case_abi, 0);

	if (!check) {
		for (i = 0; i < c168_ncases; i++) {
			char out[MAXRES];

			run_case(&c168_cases[i], out, sizeof out);
			printf("c168.%s=%s\n", c168_cases[i].name, out);
		}
		return 0;
	}

	{
		FILE *f = fopen(argv[2], "r");
		char line[4096];

		if (!f) {
			fprintf(stderr, "C168: cannot open golden %s\n", argv[2]);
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
			for (j = 0; j < c168_ncases; j++) {
				char key[128];

				snprintf(key, sizeof key, "c168.%s", c168_cases[j].name);
				if (strcmp(key, line) != 0)
					continue;
				found = 1;
				if (strncmp(host, "CRASH", 5) == 0) {
					skipped++;
					break;
				}
				run_case(&c168_cases[j], out, sizeof out);
				if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					if (diffs <= 80)
						printf("C168-DIFF %s host=%s guest=%s\n",
						    c168_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				if (diffs <= 80)
					printf("C168-DIFF %s host=%s guest=(missing)\n", line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C168-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	return diffs == 0 ? 0 : 1;
}
