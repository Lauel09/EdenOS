/*
 * C55: differential probe for libsystem_c behavior and export parity.
 *
 * Deterministic and < 2 s: no timestamps, addresses, PIDs or random values;
 * nondeterministic generators are checked for range/stability properties
 * only, seeded generators print their exact sequence.
 *
 * Golden host output: tools/tests/C55-probe.host.txt (macOS arm64).
 * Gate: tools/tests/C55-gate (guest) diffs guest output against the golden.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <fts.h>
#include <ftw.h>
#include <glob.h>
#include <limits.h>
#include <locale.h>
#include <sys/wait.h>
#include <math.h>
#include <sys/stat.h>
#include <regex.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wchar.h>
#include <wordexp.h>

static void
sec(const char *s)
{
	printf("[%s]\n", s);
}

static void
hexline(const char *tag, const void *p, size_t n)
{
	const unsigned char *b = p;

	printf("%s=", tag);
	for (size_t i = 0; i < n; i++)
		printf("%02x", b[i]);
	printf("\n");
}

/* ---------------------------------------------------------------- stdio */

static char bufname[] = "/tmp/c55bufXXXXXX";

static void
probe_stdio_buffering(void)
{
	char ondisk[64];
	int fd = mkstemp(bufname);

	sec("stdio-buffering");
	FILE *w = fdopen(fd, "w");
	FILE *r = fopen(bufname, "r");

	setvbuf(w, NULL, _IOFBF, 128);
	fputs("abc", w);
	memset(ondisk, 0, sizeof(ondisk));
	size_t n = fread(ondisk, 1, sizeof(ondisk) - 1, r);
	printf("full.ondisk.before.flush=%zu\n", n);
	fflush(w);
	fseek(r, 0, SEEK_SET);
	n = fread(ondisk, 1, sizeof(ondisk) - 1, r);
	printf("full.ondisk.after.flush=%zu:", n);
	fwrite(ondisk, 1, n, stdout);
	printf("\n");

	setvbuf(w, NULL, _IOLBF, 128);
	fputs("d", w);
	fflush(r), fseek(r, 0, SEEK_SET);
	n = fread(ondisk, 1, sizeof(ondisk) - 1, r);
	printf("line.ondisk.no.newline=%zu\n", n);
	fputs("e\n", w);
	fflush(r), fseek(r, 0, SEEK_SET);
	n = fread(ondisk, 1, sizeof(ondisk) - 1, r);
	printf("line.ondisk.after.newline=%zu:", n);
	fwrite(ondisk, 1, n, stdout);
	printf("\n");

	setvbuf(w, NULL, _IONBF, 0);
	fputs("f", w);
	fflush(r), fseek(r, 0, SEEK_SET);
	n = fread(ondisk, 1, sizeof(ondisk) - 1, r);
	printf("unbuffered.ondisk=%zu\n", n);

	fclose(w);
	fclose(r);
	unlink(bufname);
}

static void
probe_stdio_eof(void)
{
	int c;

	sec("stdio-eof");
	FILE *f = tmpfile();
	fputs("x", f);
	rewind(f);
	printf("fgetc=%d\n", fgetc(f));
	printf("eof.at.end=%d feof=%d ferror=%d\n", fgetc(f), !!feof(f),
	    !!ferror(f));
	printf("ungetc.eof=%d\n", ungetc(EOF, f));
	clearerr(f);
	fseek(f, 0, SEEK_SET);
	fgetc(f);
	printf("ungetc.x=%d\n", ungetc('x', f));
	printf("ungetc.y=%d\n", ungetc('y', f));
	printf("readback=%c%c\n", fgetc(f), fgetc(f));
	printf("ungetc.again=%d\n", ungetc('z', f));

	char shortbuf[4];
	fseek(f, 0, SEEK_END);
	printf("fread.at.eof=%zu feof=%d ferror=%d\n",
	    fread(shortbuf, 1, sizeof(shortbuf), f), !!feof(f), !!ferror(f));
	fclose(f);

	f = tmpfile();
	fputs("hello", f);
	rewind(f);
	char line[8];
	printf("fgets=%s", fgets(line, sizeof(line), f) ? line : "(null)");
	printf("fgets.eof=%s\n", fgets(line, sizeof(line), f) ? line : "(null)");
	fclose(f);

	f = fopen(bufname, "w");
	printf("fgetc.writeonly=%d ferror=%d\n", fgetc(f), !!ferror(f));
	printf("fputs.readonly=%d ferror=%d\n", fputs("x", f), !!ferror(f));
	fclose(f);
	unlink(bufname);
}

static void
probe_getline(void)
{
	char *line = NULL;
	size_t cap = 0;
	ssize_t n;

	sec("getline");
	FILE *f = tmpfile();
	fwrite("ab\0cd\nnext", 1, 11, f);
	rewind(f);
	n = getline(&line, &cap, f);
	printf("embedded.ret=%zd strlen=%zu\n", n, strlen(line));
	hexline("embedded.bytes", line, (size_t)n);
	n = getline(&line, &cap, f);
	printf("second.ret=%zd\n", n);
	n = getline(&line, &cap, f);
	printf("eof.ret=%zd feof=%d\n", n, !!feof(f));
	fclose(f);
	free(line);

	line = NULL, cap = 0;
	f = tmpfile();
	fputs("one:two::", f);
	rewind(f);
	n = getdelim(&line, &cap, ':', f);
	printf("delim.ret=%zd\n", n);
	n = getdelim(&line, &cap, ':', f);
	printf("delim2.ret=%zd\n", n);
	n = getdelim(&line, &cap, ':', f);
	printf("delim3.ret=%zd\n", n);
	fclose(f);
	free(line);

	f = tmpfile();
	fputs("first\nsecond", f);
	rewind(f);
	size_t len = 0;
	const char *ln = fgetln(f, &len);
	printf("fgetln.len=%zu has.nul=%d\n", len,
	    memchr(ln, '\0', len) != NULL);
	ln = fgetln(f, &len);
	printf("fgetln2.len=%zu last=%d\n", len, (unsigned char)ln[len - 1]);
	printf("fgetln.eof.null=%d\n", fgetln(f, &len) == NULL);
	fclose(f);
}

static void
probe_memstream(void)
{
	char *buf = NULL;
	size_t sz = 0;

	sec("memstream");
	FILE *m = open_memstream(&buf, &sz);
	fputs("hello", m);
	printf("memstream.size.before.fflush=%zu\n", sz);
	fflush(m);
	printf("memstream.after.fflush=%zu:", sz);
	fwrite(buf, 1, sz, stdout);
	printf("\n");
	fseek(m, 2, SEEK_SET);
	fputs("XY", m);
	fclose(m);
	printf("memstream.final=%zu:", sz);
	hexline("memstream.bytes", buf, sz);
	free(buf);

	buf = NULL, sz = 0;
	m = open_memstream(&buf, &sz);
	fwrite("a\0b", 1, 3, m);
	fclose(m);
	printf("memstream.nul.size=%zu\n", sz);
	hexline("memstream.nul", buf, sz);
	free(buf);

	char fb[12] = "0123456789";
	m = fmemopen(fb, sizeof(fb), "r");
	printf("fmemopen.read=%c ftell=%ld\n", fgetc(m), ftell(m));
	printf("fmemopen.seek.end=%d\n", fseek(m, 0, SEEK_END));
	printf("fmemopen.eof.after.seek=%d\n", fgetc(m));
	fclose(m);

	memset(fb, 'Z', sizeof(fb));
	m = fmemopen(fb, sizeof(fb), "w");
	fputs("AB", m);
	fflush(m);
	hexline("fmemopen.w.after.fflush", fb, sizeof(fb));
	fclose(m);
	hexline("fmemopen.w.after.close", fb, sizeof(fb));

	memset(fb, 0, sizeof(fb));
	strcpy(fb, "abc");
	m = fmemopen(fb, sizeof(fb), "a");
	fputs("DE", m);
	fclose(m);
	hexline("fmemopen.a", fb, sizeof(fb));
}

/* --------------------------------------------------------------- printf */

static void
probe_printf(void)
{
	char b[256];
	int n = -1;
	int r;

	sec("printf");
	r = snprintf(NULL, 0, "%d-%s", 123, "abcd");
	printf("snprintf.null=%d\n", r);
	r = snprintf(b, 5, "%s", "abcdef");
	printf("snprintf.trunc=%d buf=%s\n", r, b);
	{
		pid_t p = fork();
		if (p == 0) {
			int cn = -1;
			int cr = snprintf(b, sizeof(b), "%1$d %2$d%n", 11, 22, &cn);
			printf("positional.child=%d n=%d\n", cr, cn);
			_exit(0);
		}
		int st = 0;
		waitpid(p, &st, 0);
		printf("positional.child.status=%d\n", WIFSIGNALED(st) ?
		    WTERMSIG(st) : WEXITSTATUS(st));
	}
	errno = 0;
	r = snprintf(b, sizeof(b), "%1$d %d", 5, 6);
	printf("positional.mixed=%d errno=%d\n", r, errno);
	r = snprintf(b, sizeof(b), "%*.*d", 6, 3, 42);
	printf("star=%d buf=[%s]\n", r, b);
	r = snprintf(b, sizeof(b), "%#o %#x %#X", 8, 255, 255);
	printf("alt=%d buf=[%s]\n", r, b);
	r = snprintf(b, sizeof(b), "%a %A", 1.5, -0.25);
	printf("hexfloat=%d buf=[%s]\n", r, b);
	r = snprintf(b, sizeof(b), "%La", 1.25L);
	printf("longdouble=%d buf=[%s]\n", r, b);
	r = snprintf(b, sizeof(b), "%.0f %.0f %.0f", 0.5, 1.5, 2.5);
	printf("round.half=%d buf=[%s]\n", r, b);
	r = snprintf(b, sizeof(b), "%e %g %g", 12345.678, 0.0001, 123456789.0);
	printf("float=%d buf=[%s]\n", r, b);
	r = snprintf(b, sizeof(b), "%.3s|%10.3s|%-10.3s", "abcdef", "xy", "z");
	printf("str.width=%d buf=[%s]\n", r, b);
	r = snprintf(b, sizeof(b), "%c%c", 0, 'A');
	printf("nul.char=%d len=%zu\n", r, strlen(b));
	hexline("nul.char.bytes", b, 2);
	errno = 0;
	r = snprintf(b, sizeof(b), "%lc", (wint_t)0xe9);
	printf("wide.invalid=%d errno=%d\n", r, errno);
	errno = ENOENT;
	r = snprintf(b, sizeof(b), "%m");
	printf("percent.m=%d buf=[%s]\n", r, b);
	r = snprintf(b, sizeof(b), "%hhd %hd %ld %lld %jd %zd %td", 300, 70000,
	    -5L, -6LL, (intmax_t)-7, (ssize_t)-8, (ptrdiff_t)-9);
	printf("lengths=%d buf=[%s]\n", r, b);
	r = snprintf(b, sizeof(b), "100%%");
	printf("percent=%d buf=[%s]\n", r, b);
	r = snprintf(b, sizeof(b), "%");
	printf("lone.percent=%d\n", r);

	char *ap = NULL;
	r = asprintf(&ap, "%s=%d", "asprintf", 7);
	printf("asprintf=%d buf=[%s]\n", r, ap ? ap : "(null)");
	free(ap);

	FILE *f = tmpfile();
	r = dprintf(fileno(f), "dprintf-%d", 9);
	rewind(f);
	printf("dprintf=%d read=[%s]\n", r, fgets(b, sizeof(b), f) ? b : "");
	fclose(f);

	{
		pid_t p = fork();
		if (p == 0) {
			int cn = -1;
			int cr = snprintf(b, sizeof(b), "%n", &cn);
			printf("n.only.child=%d n=%d\n", cr, cn);
			_exit(0);
		}
		int st = 0;
		waitpid(p, &st, 0);
		printf("n.only.status=%d\n", WIFSIGNALED(st) ?
		    WTERMSIG(st) : WEXITSTATUS(st));
	}
}

/* ---------------------------------------------------------------- scanf */

static void
probe_scanf(void)
{
	char s[32];
	int a = -1, b = -1, n = -1, r;
	double d = 0;
	float fl = 0;

	sec("scanf");
	r = sscanf("42 abc", "%d %s", &a, s);
	printf("two=%d a=%d s=%s\n", r, a, s);
	r = sscanf("0x1f", "%x", &a);
	printf("hex=%d a=%d\n", r, a);
	r = sscanf("1.5e3", "%lf", &d);
	printf("double=%d d=%g\n", r, d);
	r = sscanf("-2.5", "%f", &fl);
	printf("float=%d f=%g\n", r, fl);
	r = sscanf("abc", "%d", &a);
	printf("nomatch=%d\n", r);
	r = sscanf("", "%d", &a);
	printf("empty=%d\n", r);
	r = sscanf("  12", "%d", &a);
	printf("leading.space=%d a=%d\n", r, a);
	r = sscanf("12abc", "%dabc", &a);
	printf("trailing.literal=%d a=%d\n", r, a);
	r = sscanf("hello-world", "%[a-z]-%[a-z]", s, s + 16);
	printf("scanset=%d s=%s\n", r, s);
	r = sscanf("a,b", "%[^,],%s", s, s + 16);
	printf("negset=%d s=%s\n", r, s);
	r = sscanf("abcdef", "%3s", s);
	printf("width=%d s=%s\n", r, s);
	r = sscanf("12 34", "%2$d %1$d", &b, &a);
	printf("positional=%d a=%d b=%d\n", r, a, b);
	r = sscanf("123456", "%d%n", &a, &n);
	printf("percent.n=%d a=%d n=%d\n", r, a, n);
	r = sscanf("nan inf", "%lf %lf", &d, &d);
	printf("nan=%d isnan=%d\n", r, isnan(d));
	r = sscanf("0x10", "%i", &a);
	printf("i.base=%d a=%d\n", r, a);
}

/* --------------------------------------------------------------- string */

static void
probe_string(void)
{
	char b[32], c[32];

	sec("string");
	memset(b, 'X', sizeof(b));
	printf("strlcpy=%zu b=%s\n", strlcpy(b, "hello", 4), b);
	strcpy(b, "abc");
	printf("strlcat=%zu b=%s\n", strlcat(b, "defgh", 6), b);
	printf("strlcat.ret=%zu\n", strlcat(b, "defgh", 6));
	printf("strnlen=%zu\n", strnlen("abcdef", 3));
	strcpy(b, "a,,b");
	char *p = b;
	printf("strsep1=[%s]", strsep(&p, ","));
	printf("strsep2=[%s]", strsep(&p, ","));
	printf("strsep3=[%s]\n", strsep(&p, ","));
	strcpy(b, "  a b");
	char *save = NULL;
	printf("strtok=[%s]", strtok_r(b, " ", &save));
	printf("strtok2=[%s]", strtok_r(NULL, " ", &save));
	printf("strtok3=%p\n", (void *)strtok_r(NULL, " ", &save));
	printf("strstr.empty=%s\n", strstr("abc", ""));
	printf("memchr.n0=%p\n", memchr("abc", 'a', 0));
	strcpy(b, "0123456789");
	memmove(b + 2, b, 5);
	printf("memmove.fwd=%s\n", b);
	strcpy(b, "0123456789");
	memmove(b, b + 2, 5);
	printf("memmove.back=%s\n", b);
	printf("memcmp.n0=%d\n", memcmp("a", "b", 0));
	strcpy(b, "dup");
	char *d = strdup(b);
	printf("strdup=%s same=%d\n", d, d != b);
	free(d);
	d = strndup("abcdef", 3);
	printf("strndup=%s\n", d);
	free(d);
	printf("stpcpy=%s\n", stpcpy(b, "xy") - 2 == b ? "ok" : "bad");
	printf("strcasecmp=%d\n", strcasecmp("AbC", "aBc"));
	strcpy(c, "abc");
	printf("stpncpy.len=%zu\n", (size_t)(stpncpy(c, "xy", 5) - c));
	printf("strerror.0=[%s]\n", strerror(0));
	printf("strerror.2=[%s]\n", strerror(ENOENT));
	printf("strerror.9999=[%s]\n", strerror(9999));
	errno = 0;
	char eb[8];
	int er = strerror_r(ENOENT, eb, sizeof(eb));
	printf("strerror_r.small=%d buf=[%.*s]\n", er, (int)sizeof(eb), eb);
	er = strerror_r(ENOENT, eb, 2);
	printf("strerror_r.tiny=%d\n", er);
	er = strerror_r(9999, eb, sizeof(eb));
	printf("strerror_r.unknown=%d\n", er);
}

static void
probe_perror(void)
{
	char tmp[] = "/tmp/c55errXXXXXX";
	int fd = mkstemp(tmp);
	FILE *cap = fdopen(fd, "w+");
	int saved = dup(2);

	sec("perror");
	dup2(fileno(cap), 2);
	errno = ENOENT;
	perror("tag");
	errno = 0;
	perror(NULL);
	fflush(stderr);
	dup2(saved, 2);
	close(saved);
	rewind(cap);
	char b[256];
	size_t n = fread(b, 1, sizeof(b), cap);
	hexline("perror.bytes", b, n);
	fclose(cap);
	unlink(tmp);
}

/* ---------------------------------------------------------------- stdlib */

static int
cmp_int(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return (x > y) - (x < y);
}

struct pair {
	int key;
	int idx;
};

static int
cmp_pair(const void *a, const void *b)
{
	const struct pair *x = a, *y = b;

	return (x->key > y->key) - (x->key < y->key);
}

static int
cmp_pair_r(void *thunk, const void *a, const void *b)
{
	const struct pair *x = a, *y = b;
	int bias = *(int *)thunk;

	return (x->key + bias > y->key + bias) - (x->key + bias < y->key + bias);
}

static void
probe_stdlib(void)
{
	char *end = NULL;
	long v;

	sec("stdlib");
	errno = 0;
	v = strtol("  -0x1f zzz", &end, 0);
	printf("strtol.base0=%ld end=[%s] errno=%d\n", v, end, errno);
	errno = 0;
	v = strtol("999999999999999999999", &end, 10);
	printf("strtol.erange=%ld max=%d errno=%d\n", v, v == LONG_MAX, errno);
	errno = 0;
	unsigned long u = strtoul("-1", &end, 10);
	printf("strtoul.neg=%lu errno=%d\n", u, errno);
	errno = 0;
	double d = strtod("1e999", &end);
	printf("strtod.huge=%d errno=%d\n", isinf(d), errno);
	errno = 0;
	d = strtod("0x1.8p3", &end);
	printf("strtod.hex=%g errno=%d\n", d, errno);
	errno = 0;
	float f = strtof("1e999", &end);
	printf("strtof.huge=%d errno=%d\n", isinf(f), errno);
	errno = 0;
	long double ld = strtold("1.5", &end);
	printf("strtold=%Lg errno=%d\n", ld, errno);
	errno = 0;
	long long ll = strtoll("-9223372036854775809", &end, 10);
	printf("strtoll.erange=%d errno=%d\n", ll == LLONG_MIN, errno);
	printf("atoi.hex=%d\n", atoi("0x10"));
	printf("atof=%g\n", atof(" 2.5e1"));
	errno = 0;
	printf("strtonum=%lld errno=%d\n",
	    strtonum("42", 0, 100, NULL), errno);
	const char *se = NULL;
	errno = 0;
	printf("strtonum.small=%lld errno=%d err=[%s]\n",
	    strtonum("-1", 0, 100, &se), errno, se ? se : "");
	errno = 0;
	printf("strtonum.big=%lld errno=%d\n",
	    strtonum("101", 0, 100, &se), errno);

	int arr[] = { 5, 1, 4, 2, 3, 3, 1 };
	qsort(arr, 7, sizeof(int), cmp_int);
	printf("qsort=");
	for (int i = 0; i < 7; i++)
		printf("%d", arr[i]);
	printf("\n");

	struct pair ps[] = { { 2, 0 }, { 1, 1 }, { 2, 2 }, { 1, 3 }, { 2, 4 } };
	mergesort(ps, 5, sizeof(ps[0]), cmp_pair);
	printf("mergesort.stable=");
	for (int i = 0; i < 5; i++)
		printf("%d:%d,", ps[i].key, ps[i].idx);
	printf("\n");
	int bias = 0;
	qsort_r(ps, 5, sizeof(ps[0]), &bias, cmp_pair_r);
	printf("qsort_r=");
	for (int i = 0; i < 5; i++)
		printf("%d,", ps[i].key);
	printf("\n");

	const unsigned char *keys[] = {
		(const unsigned char *)"pear",
		(const unsigned char *)"apple",
		(const unsigned char *)"fig",
		(const unsigned char *)"banana",
		(const unsigned char *)"apple",
	};
	unsigned char table[256];
	for (int i = 0; i < 256; i++)
		table[i] = (unsigned char)i;
	radixsort(keys, 5, table, 255);
	printf("radixsort=");
	for (int i = 0; i < 5; i++)
		printf("%s,", keys[i]);
	printf("\n");

	div_t dv = div(7, 2);
	printf("div=%d,%d\n", dv.quot, dv.rem);
	ldiv_t ldv = ldiv(-7L, 2L);
	printf("ldiv=%ld,%ld\n", ldv.quot, ldv.rem);
	printf("abs=%d labs=%ld llabs=%lld\n", abs(-3), labs(-4L), llabs(-5LL));
}

static void
probe_random(void)
{
	unsigned short xs[3] = { 1, 2, 3 };

	sec("random");
	srandom(42);
	printf("random=%ld,%ld,%ld\n", random(), random(), random());
	srand(42);
	printf("rand=%d,%d,%d\n", rand(), rand(), rand());
	srand48(42);
	printf("drand48=%.12g\n", drand48());
	printf("lrand48=%ld\n", lrand48());
	printf("mrand48=%ld\n", mrand48());
	printf("nrand48=%ld\n", nrand48(xs));
	printf("jrand48=%ld\n", jrand48(xs));
	printf("erand48=%.12g\n", erand48(xs));
	printf("seed=%u,%u,%u\n", xs[0], xs[1], xs[2]);
	printf("uniform.1=%u\n", arc4random_uniform(1));
	unsigned int r = arc4random();
	printf("arc4.nonzero=%d\n", r != 0);
	printf("uniform.range=%d\n", arc4random_uniform(10) < 10);
}

/* --------------------------------------------------------------- regex/glob */

static void
probe_regex(void)
{
	regex_t re;
	regmatch_t m[4];
	char b[64];

	sec("regex");
	int r = regcomp(&re, "^(a+)(b*)$", REG_EXTENDED);
	printf("regcomp=%d\n", r);
	r = regexec(&re, "aaabb", 4, m, 0);
	printf("regexec=%d", r);
	if (r == 0)
		for (int i = 0; i < 4; i++)
			printf(" %d:%d-%d", i, (int)m[i].rm_so, (int)m[i].rm_eo);
	printf("\n");
	r = regexec(&re, "xaa", 4, m, 0);
	printf("nomatch=%d is.nomatch=%d\n", r, r == REG_NOMATCH);
	regfree(&re);

	r = regcomp(&re, "a\\(b\\)c", 0);
	printf("bre.comp=%d\n", r);
	r = regexec(&re, "zabc", 2, m, 0);
	printf("bre.exec=%d g1=%d-%d\n", r, (int)m[1].rm_so, (int)m[1].rm_eo);
	regfree(&re);

	r = regcomp(&re, "hello", REG_ICASE | REG_NOSUB);
	printf("icase.comp=%d exec=%d\n", r, regexec(&re, "HeLLo", 0, NULL, 0));
	regfree(&re);

	errno = 0;
	r = regcomp(&re, "(", REG_EXTENDED);
	printf("bad.comp=%d nonzero=%d\n", r, r != 0);
	if (r) {
		size_t n = regerror(r, &re, b, sizeof(b));
		printf("regerror.len=%zu\n", n);
	}

	r = regcomp(&re, "x{2,3}", REG_EXTENDED);
	r = regexec(&re, "xx", 1, m, 0);
	printf("interval=%d\n", r);
	regfree(&re);
}

static void
probe_glob(void)
{
	char dir[] = "/tmp/c55globXXXXXX";
	char old[PATH_MAX];

	sec("glob");
	mkdtemp(dir);
	getcwd(old, sizeof(old));
	if (chdir(dir) != 0) {
		printf("chdir.fail=%d\n", errno);
		return;
	}
	for (int i = 0; i < 3; i++) {
		char name[8];
		snprintf(name, sizeof(name), "f%d.txt", i);
		FILE *f = fopen(name, "w");
		fclose(f);
	}
	FILE *f = fopen("g.dat", "w");
	fclose(f);
	f = fopen(".hidden", "w");
	fclose(f);

	glob_t g;
	int r = glob("*.txt", 0, NULL, &g);
	printf("glob.txt=%d count=%zu", r, g.gl_pathc);
	for (size_t i = 0; i < g.gl_pathc; i++)
		printf(" %s", g.gl_pathv[i]);
	printf("\n");
	globfree(&g);

	r = glob("*.nomatch", 0, NULL, &g);
	printf("glob.nomatch=%d is.nomatch=%d\n", r, r == GLOB_NOMATCH);
	globfree(&g);

	r = glob("*.nomatch", GLOB_NOCHECK, NULL, &g);
	printf("glob.nocheck=%d count=%zu first=%s\n", r, g.gl_pathc,
	    g.gl_pathv[0]);
	globfree(&g);

	r = glob("f0.*", GLOB_MARK, NULL, &g);
	printf("glob.mark=%d first=%s\n", r, g.gl_pathv[0]);
	globfree(&g);

	r = glob("*", GLOB_NOSORT, NULL, &g);
	printf("glob.star.count=%zu\n", g.gl_pathc);
	globfree(&g);

	printf("fnmatch.star=%d\n", fnmatch("*.txt", "a.txt", 0));
	printf("fnmatch.q=%d\n", fnmatch("a?c", "abc", 0));
	printf("fnmatch.class=%d\n", fnmatch("[a-c]x", "bx", 0));
	printf("fnmatch.path=%d\n", fnmatch("*", "a/b", FNM_PATHNAME));
	printf("fnmatch.period=%d\n", fnmatch("*", ".a", FNM_PERIOD));
	printf("fnmatch.case=%d\n", fnmatch("ab", "AB", FNM_CASEFOLD));
	printf("fnmatch.nomatch=%d\n", fnmatch("abc", "abd", 0));

	chdir(old);
}

static char *fts_names[64];
static int fts_count;
static int fts_infos[64];

static int
ftw_cb(const char *path, const struct stat *st, int type)
{
	(void)st;
	if (fts_count < 64) {
		fts_names[fts_count] = strdup(path);
		fts_infos[fts_count] = type;
		fts_count++;
	}
	return 0;
}

static int
nftw_cb(const char *path, const struct stat *st, int type, struct FTW *ftw)
{
	(void)st;
	(void)ftw;
	if (fts_count < 64) {
		fts_names[fts_count] = strdup(path);
		fts_infos[fts_count] = type;
		fts_count++;
	}
	return 0;
}

static int
cmp_str(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static void
dump_walk(const char *tag)
{
	char *sorted[64];

	memcpy(sorted, fts_names, sizeof(char *) * (size_t)fts_count);
	qsort(sorted, (size_t)fts_count, sizeof(char *), cmp_str);
	printf("%s.count=%d\n", tag, fts_count);
	for (int i = 0; i < fts_count; i++) {
		int idx = 0;
		while (fts_names[idx] != sorted[i])
			idx++;
		printf("%s.%s=%d\n", tag, sorted[i], fts_infos[idx]);
		free(sorted[i]);
		fts_names[idx] = NULL;
	}
	fts_count = 0;
}

static void
probe_walk(void)
{
	char dir[] = "/tmp/c55walkXXXXXX";
	char old[PATH_MAX];

	sec("walk");
	mkdtemp(dir);
	getcwd(old, sizeof(old));
	chdir(dir);
	mkdir("d1", 0755);
	mkdir("d2", 0755);
	FILE *f = fopen("f0", "w");
	fclose(f);
	f = fopen("d1/f1", "w");
	fclose(f);
	f = fopen("d2/f2", "w");
	fclose(f);

	ftw(".", ftw_cb, 8);
	dump_walk("ftw");
	nftw(".", nftw_cb, 8, FTW_PHYS);
	dump_walk("nftw");

	char *paths[] = { ".", NULL };
	FTS *ts = fts_open(paths, FTS_NOCHDIR | FTS_PHYSICAL, NULL);
	FTSENT *e;
	while ((e = fts_read(ts)) != NULL) {
		if (fts_count < 64) {
			fts_names[fts_count] = strdup(e->fts_path);
			fts_infos[fts_count] = e->fts_info;
			fts_count++;
		}
	}
	fts_close(ts);
	dump_walk("fts");

	chdir(old);
}

/* --------------------------------------------------------------- wordexp */

static void
probe_wordexp(void)
{
	wordexp_t we;
	int r;

	sec("wordexp");
	setenv("C55VAR", "xyz", 1);
	setenv("HOME", "/c55home", 1);
	setenv("IFS", " \t\n", 1);
	r = wordexp("a b c", &we, 0);
	printf("simple=%d count=%zu", r, we.we_wordc);
	for (size_t i = 0; i < we.we_wordc; i++)
		printf(" [%s]", we.we_wordv[i]);
	printf("\n");
	wordfree(&we);

	r = wordexp("\"$C55VAR\" q", &we, 0);
	printf("quoted=%d count=%zu", r, we.we_wordc);
	for (size_t i = 0; i < we.we_wordc; i++)
		printf(" [%s]", we.we_wordv[i]);
	printf("\n");
	wordfree(&we);

	r = wordexp("$C55VAR q", &we, 0);
	printf("var=%d count=%zu first=[%s]\n", r, we.we_wordc,
	    we.we_wordc ? we.we_wordv[0] : "");
	wordfree(&we);

	r = wordexp("~/x", &we, 0);
	printf("tilde=%d first=[%s]\n", r, we.we_wordc ? we.we_wordv[0] : "");
	wordfree(&we);

	r = wordexp("$(echo hi)", &we, WRDE_NOCMD);
	printf("cmdsub.blocked=%d is.cmdsub=%d\n", r, r == WRDE_CMDSUB);

	r = wordexp("'unterminated", &we, 0);
	printf("syntax=%d nonzero=%d\n", r, r != 0);

	r = wordexp("", &we, 0);
	printf("empty=%d count=%zu\n", r, we.we_wordc);
	wordfree(&we);

	r = wordexp("a\\ b", &we, 0);
	printf("escaped=%d count=%zu first=[%s]\n", r, we.we_wordc,
	    we.we_wordc ? we.we_wordv[0] : "");
	wordfree(&we);
}

/* --------------------------------------------------------------- exports */

static void
probe_exports(void)
{
	/* C names: dlsym adds the Mach-O leading underscore. */
	static const char *names[] = {
		"_collate_lookup",
		"_libc_fork_parent",
		"_libc_fork_prepare",
		"libc_set_introspection_hooks",
		"open_with_subsystem",
		"stat_with_subsystem",
		"strtoencf16",
		"strtoencf32",
		"strtoencf64",
		"strtoencf64x",
		"_subsystem_init",
		"thread_stack_async_pcs",
		"_os_debug_log_error_offset",
		"_os_debug_log_redirect_func",
		"__xlocale_C_collate",
	};

	sec("exports");
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		printf("%s=%d\n", names[i],
		    dlsym(RTLD_DEFAULT, names[i]) != NULL);
}

int
main(void)
{
	setlocale(LC_ALL, "C");
	setprogname("C55probe");
	setvbuf(stdout, NULL, _IONBF, 0);
	probe_stdio_buffering();
	probe_stdio_eof();
	probe_getline();
	probe_memstream();
	probe_printf();
	probe_scanf();
	probe_string();
	probe_perror();
	probe_stdlib();
	probe_random();
	probe_regex();
	probe_glob();
	probe_walk();
	probe_wordexp();
	probe_exports();
	printf("C55-DONE\n");
	return 0;
}
