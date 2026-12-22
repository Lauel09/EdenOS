/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C177: libsystem_c breadth 4 survey.
 *
 * Fork-per-case differential survey over the families C155/C168/C171 left:
 * iconv, stateful mbrtowc/wcrtomb, stdio buffering/locking,
 * open_memstream/fmemopen, printf positional %n$, scanf scansets,
 * strftime/strptime TZ edges, glob GLOB_* flags, wordexp WRDE_*,
 * realpath edges, syslog masks, err/warn formats and dbm.
 * Without arguments it prints c177.<case>=<value> lines for the libc it is
 * linked against (the macOS host golden).  With "--check <golden>" it
 * compares one by one:
 *   C177-DIFF <case> host=<golden> guest=<value>
 *   C177-CHECK PASS|FAIL n=<golden lines> matched=<n> diffs=<n> skipped=<n>
 */
#include <dirent.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <iconv.h>
#include <limits.h>
#include <locale.h>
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
#include <syslog.h>

/*
 * dbm(3): the macOS 26 SDK no longer ships dbm.h, but libSystem and
 * libsystem_c still export the classic BSD API (db/hash/FreeBSD/ndbm.c).
 */
typedef struct { char *dptr; int dsize; } datum;
typedef struct __db DBM;
#define DBM_INSERT  0
#define DBM_REPLACE 1
extern DBM *dbm_open(const char *, int, mode_t);
extern void dbm_close(DBM *);
extern int dbm_store(DBM *, datum, datum, int);
extern datum dbm_fetch(DBM *, datum);
extern int dbm_delete(DBM *, datum);
extern datum dbm_firstkey(DBM *);
extern datum dbm_nextkey(DBM *);
extern int dbm_error(DBM *);
extern int dbm_clearerr(DBM *);
extern int dbm_dirfno(DBM *);

#define MAXCASES 512
#define MAXRES 8192

struct c177_case {
	const char *name;
	void (*fn)(int);
	int arg;
};

static struct c177_case c177_cases[MAXCASES];
static int c177_ncases;
static char c177_res[MAXRES];
static size_t c177_resn;
static char c177_wd[PATH_MAX];

static void
r(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

static void
r(const char *fmt, ...)
{
	va_list ap;
	int n;

	if (c177_resn >= sizeof(c177_res) - 1)
		return;
	va_start(ap, fmt);
	n = vsnprintf(c177_res + c177_resn, sizeof(c177_res) - c177_resn, fmt, ap);
	va_end(ap);
	if (n > 0)
		c177_resn += (size_t)n < sizeof(c177_res) - c177_resn
		    ? (size_t)n : sizeof(c177_res) - c177_resn - 1;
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

/* length-aware escape for buffers holding NUL bytes */
static const char *
escb(const void *p, size_t n)
{
	static char bufs[4][4096];
	static int slot;
	char *out = bufs[slot = (slot + 1) & 3];
	const unsigned char *s = p;
	size_t i, o = 0;

	if (!p)
		return "(null)";
	for (i = 0; i < n && o < 4096 - 8; i++) {
		unsigned char c = s[i];

		if (c == '\\' || c == '=')
			out[o++] = '\\', out[o++] = (char)c;
		else if (c == '\n')
			out[o++] = '\\', out[o++] = 'n';
		else if (c == '\t')
			out[o++] = '\\', out[o++] = 't';
		else if (c < 0x20 || c >= 0x7f)
			o += (size_t)snprintf(out + o, 4096 - o, "\\x%02x", c);
		else
			out[o++] = (char)c;
	}
	out[o] = 0;
	return out;
}

static void
add(const char *name, void (*fn)(int), int arg)
{
	if (c177_ncases >= MAXCASES)
		return;
	c177_cases[c177_ncases].name = name;
	c177_cases[c177_ncases].fn = fn;
	c177_cases[c177_ncases].arg = arg;
	c177_ncases++;
}

static void
addf(const char *prefix, int idx, void (*fn)(int))
{
	char name[64];

	snprintf(name, sizeof(name), "%s.%d", prefix, idx);
	add(strdup(name), fn, idx);
}

/* ---------------- shared helpers ---------------- */

static char c177_dir[PATH_MAX];
static char c177_cwd[PATH_MAX];

static const char *
mkcase(void)
{
	snprintf(c177_dir, sizeof(c177_dir), "%s/cXXXXXX", c177_wd);
	if (!mkdtemp(c177_dir))
		return NULL;
	if (chdir(c177_dir) != 0)
		return NULL;
	if (!getcwd(c177_cwd, sizeof(c177_cwd)))
		return NULL;
	return c177_dir;
}

static void
rmrf(const char *path)
{
	DIR *d = opendir(path);
	struct dirent *e;

	if (d) {
		while ((e = readdir(d)) != NULL) {
			char p[PATH_MAX];
			struct stat st;

			if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0)
				continue;
			snprintf(p, sizeof(p), "%s/%s", path, e->d_name);
			if (lstat(p, &st) == 0 && S_ISDIR(st.st_mode))
				rmrf(p);
			else
				unlink(p);
		}
		closedir(d);
	}
	rmdir(path);
}

static void
touch(const char *name)
{
	FILE *f = fopen(name, "w");

	if (f)
		fclose(f);
}

/* strip the case directory prefix from an absolute path */
static const char *
rel(const char *p)
{
	static char bufs[4][PATH_MAX];
	static int slot;
	char *out = bufs[slot = (slot + 1) & 3];
	size_t n = strlen(c177_cwd);

	if (p && strncmp(p, c177_cwd, n) == 0)
		snprintf(out, sizeof(bufs[0]), "@%s", p + n);
	else
		snprintf(out, sizeof(bufs[0]), "%s", p ? p : "(null)");
	return out;
}

/* ---------------- iconv ---------------- */

static const struct icase {
	const char *to, *from, *in;
	size_t inlen;
} icases[] = {
	{ "ISO-8859-1", "UTF-8", "h\xc3\xa9", 3 },
	{ "UTF-8", "ISO-8859-1", "h\xe9", 2 },
	{ "US-ASCII", "UTF-8", "\xc3\xa9", 2 },
	{ "US-ASCII//IGNORE", "UTF-8", "a\xc3\xa9z", 4 },
	{ "US-ASCII//TRANSLIT", "UTF-8", "\xc3\xa9", 2 },
	{ "UTF-16LE", "UTF-8", "A\xc3\xa9", 3 },
	{ "UTF-8", "UTF-16LE", "A\x00\xe9\x00", 4 },
	{ "UTF-16", "UTF-8", "A", 1 },
	{ "UTF-8", "UTF-32LE", "A\x00\x00\x00\xe9\x00\x00\x00", 8 },
	{ "EUC-JP", "UTF-8", "\xe3\x81\x82", 3 },
	{ "NO-SUCH-ENC", "UTF-8", "a", 1 },
	{ "UTF-8", "UTF-8", "abc", 3 },
};

static void
case_iconv(int i)
{
	const struct icase *c = &icases[i];
	char out[64], *ip, *op;
	size_t il, ol, ret;
	int e, cl;

	memset(out, 0, sizeof out);
	ip = (char *)c->in;
	il = c->inlen;
	op = out;
	ol = sizeof out - 1;
	errno = 0;
	iconv_t cd = iconv_open(c->to, c->from);

	if (cd == (iconv_t)-1) {
		r("open_errno=%d", errno);
		return;
	}
	ret = iconv(cd, &ip, &il, &op, &ol);
	e = errno;
	r("ret=%lld il=%zu out=", (long long)(ssize_t)ret, il);
	r("%s errno=%d oleft=%zu", escb(out, (size_t)(op - out)), e, ol);
	if (i == 11) {
		op = out;
		ol = sizeof out - 1;
		errno = 0;
		ret = iconv(cd, NULL, NULL, &op, &ol);
		r(" reset=%lld errno=%d", (long long)(ssize_t)ret, errno);
	}
	errno = 0;
	cl = iconv_close(cd);
	r(" close=%d errno=%d", cl, errno);
}

/* ---------------- stateful mbrtowc / wcrtomb ---------------- */

static void
wp(const wchar_t *w, size_t n)
{
	size_t i;

	r(" wc=");
	for (i = 0; i < n; i++)
		r("%lx,", (unsigned long)w[i]);
}

static void
case_mbstate(int i)
{
	mbstate_t st;
	wchar_t wc, wa[8];
	char buf[16];
	size_t n;
	const char *src;
	int e;

	memset(&st, 0, sizeof st);
	memset(buf, 0, sizeof buf);
	wc = 0xdead;
	switch (i) {
	case 0:
		errno = 0;
		n = mbrtowc(&wc, "\xc3\xa9", 2, &st);
		r("ret=%lld wc=%lx errno=%d", (long long)(ssize_t)n, (unsigned long)wc, errno);
		break;
	case 1:
		n = mbrtowc(&wc, "\xc3", 1, &st);
		r("a=%lld", (long long)(ssize_t)n);
		n = mbrtowc(&wc, "\xa9", 1, &st);
		r(" b=%lld wc=%lx", (long long)(ssize_t)n, (unsigned long)wc);
		break;
	case 2:
		errno = 0;
		n = mbrtowc(&wc, "\xff", 1, &st);
		r("ret=%lld wc=%lx errno=%d", (long long)(ssize_t)n, (unsigned long)wc, errno);
		break;
	case 3:
		errno = 0;
		n = mbrtowc(&wc, "\xc0\xaf", 2, &st);
		r("ret=%lld errno=%d", (long long)(ssize_t)n, errno);
		break;
	case 4:
		n = mbrtowc(&wc, "\xc3", 1, &st);
		r("ret=%lld", (long long)(ssize_t)n);
		break;
	case 5:
		n = mbrtowc(&wc, "\0", 1, &st);
		r("ret=%lld wc=%lx", (long long)(ssize_t)n, (unsigned long)wc);
		break;
	case 6:
		n = mbrlen("\xc3\xa9", 2, &st);
		r("ret=%lld", (long long)(ssize_t)n);
		break;
	case 7:
		src = "a\xc3\xa9";
		n = mbsrtowcs(wa, &src, 8, &st);
		r("ret=%lld src=%s", (long long)(ssize_t)n, src ? rel(src) : "(null)");
		wp(wa, n);
		break;
	case 8:
		src = "a\xc3\xa9";
		memset(wa, 0, sizeof wa);
		n = mbsrtowcs(wa, &src, 2, &st);
		r("ret=%lld off=%ld", (long long)(ssize_t)n, (long)(src - "a\xc3\xa9"));
		wp(wa, 2);
		break;
	case 9:
		src = "a\xff";
		memset(wa, 0, sizeof wa);
		errno = 0;
		n = mbsrtowcs(wa, &src, 8, &st);
		r("ret=%lld off=%ld errno=%d", (long long)(ssize_t)n,
		    src ? (long)(src - "a\xff") : -1L, errno);
		break;
	case 10:
		n = wcrtomb(buf, 0x00e9, &st);
		r("ret=%lld buf=", (long long)(ssize_t)n);
		r("%s", escb(buf, n == (size_t)-1 ? 0 : n));
		break;
	case 11:
		n = wcrtomb(buf, 0, &st);
		r("ret=%lld buf=", (long long)(ssize_t)n);
		r("%s", escb(buf, n == (size_t)-1 ? 0 : n));
		break;
	case 12:
		src = "abc";
		n = mbsrtowcs(wa, &src, 3, &st);
		r("ret=%lld end=%d", (long long)(ssize_t)n, src == NULL);
		break;
	default:
		e = 0;
		(void)e;
		r("nocase");
	}
}

/* ---------------- stdio buffering and locking ---------------- */

static void
case_stdio(int i)
{
	char b[32];
	FILE *f = NULL;
	int a, c, d, x, y;
	size_t n;

	memset(b, 'Q', sizeof b);
	switch (i) {
	case 0:
		f = fmemopen(b, sizeof b, "w");
		a = setvbuf(f, NULL, _IONBF, 0);
		c = setvbuf(f, NULL, _IOLBF, 0);
		d = setvbuf(f, NULL, _IOFBF, 0);
		r("nbf=%d lbf=%d fbf=%d", a, c, d);
		break;
	case 1:
		f = fmemopen(b, sizeof b, "w");
		fputc('x', f);
		errno = 0;
		a = setvbuf(f, NULL, _IONBF, 0);
		r("after_io=%d errno=%d", a, errno);
		break;
	case 2:
		f = fmemopen(b, sizeof b, "w");
		fwrite("abc", 1, 3, f);
		r("tell=%ld", ftell(f));
		fflush(f);
		r(" flushed=%ld buf=%s", ftell(f), esc(b));
		break;
	case 3:
		f = fmemopen(b, sizeof b, "w");
		fputc('z', f);
		fflush(f);
		r("buf=%s tell=%ld", esc(b), ftell(f));
		break;
	case 4:
		f = fmemopen("abc", 3, "r");
		x = fgetc(f);
		a = ungetc('Z', f);
		c = ungetc('Y', f);
		y = fgetc(f);
		r("x=%c u1=%c u2=%c y=%c", x, a < 0 ? '?' : a, c < 0 ? '?' : c, y);
		break;
	case 5:
		f = fmemopen("a", 1, "r");
		r("ungetc_eof=%d", ungetc(EOF, f));
		break;
	case 6:
		f = fmemopen("ab", 2, "r");
		n = fread(b, 1, 4, f);
		r("n=%zu feof=%d ferror=%d", n, feof(f), ferror(f));
		break;
	case 7:
		f = fmemopen(b, sizeof b, "w");
		flockfile(f);
		a = ftrylockfile(f);
		if (a == 0)
			funlockfile(f);
		funlockfile(f);
		r("ftry=%d", a);
		break;
	case 8:
		f = fmemopen(b, sizeof b, "w+");
		putc_unlocked('h', f);
		putc_unlocked('i', f);
		rewind(f);
		a = getc_unlocked(f);
		c = getc_unlocked(f);
		d = getc_unlocked(f);
		r("a=%c b=%c eof=%d", a, c, d);
		break;
	case 9:
		f = fmemopen(b, sizeof b, "w");
		a = fwide(f, 0);
		c = fwide(f, 1);
		d = fwide(f, 0);
		r("query=%d set1=%d query2=%d", a, c, d);
		break;
	case 10:
		f = fmemopen(b, sizeof b, "w+");
		fputs("xyz", f);
		fpos_t pos;
		a = fgetpos(f, &pos);
		rewind(f);
		fgetc(f);
		c = fsetpos(f, &pos);
		d = fgetc(f);
		r("getpos=%d setpos=%d at=%d eof=%d", a, c, d, d == EOF);
		break;
	case 11:
		f = fmemopen("a", 1, "r");
		while (fgetc(f) != EOF)
			;
		a = feof(f);
		clearerr(f);
		c = feof(f);
		d = ferror(f);
		r("feof=%d clear=%d ferror=%d", a, c, d);
		break;
	default:
		r("nocase");
	}
	if (f)
		fclose(f);
}

/* ---------------- memstreams ---------------- */

static void
case_memstream(int i)
{
	char *buf = NULL;
	size_t sz = 0;
	wchar_t *wbuf = NULL;
	size_t wsz = 0;
	char b[32];
	FILE *f = NULL;
	size_t n;

	switch (i) {
	case 0:
		f = open_memstream(&buf, &sz);
		fputs("abc", f);
		fflush(f);
		r("buf=%s sz=%zu tell=%ld nul=%d", escb(buf, sz), sz, ftell(f),
		    buf[sz] == 0);
		break;
	case 1:
		f = open_memstream(&buf, &sz);
		fputs("abc", f);
		fflush(f);
		fseek(f, 1, SEEK_SET);
		fwrite("XY", 1, 2, f);
		fflush(f);
		r("buf=%s sz=%zu tell=%ld", escb(buf, sz), sz, ftell(f));
		break;
	case 2:
		f = open_memstream(&buf, &sz);
		fputs("abc", f);
		fseek(f, 0, SEEK_END);
		fputc('Z', f);
		r("close=%d", fclose(f));
		f = NULL;
		r(" buf=%s sz=%zu", escb(buf, sz), sz);
		break;
	case 3:
		f = open_memstream(&buf, &sz);
		fseek(f, 5, SEEK_SET);
		fputc('Q', f);
		fflush(f);
		r("buf=%s sz=%zu tell=%ld", escb(buf, sz), sz, ftell(f));
		break;
	case 4:
		f = open_memstream(&buf, &sz);
		r("n=%d", fprintf(f, "%d-%s-%.2f", 7, "x", 2.5));
		fflush(f);
		r(" buf=%s sz=%zu", escb(buf, sz), sz);
		break;
	case 5:
		f = open_memstream(&buf, &sz);
		n = fwrite("a\0b", 1, 3, f);
		fflush(f);
		r("n=%zu buf=%s sz=%zu nul=%d", n, escb(buf, sz), sz, buf[sz] == 0);
		break;
	case 6:
		f = open_memstream(&buf, &sz);
		r("initial_null=%d", buf == NULL);
		fputs("q", f);
		fflush(f);
		r(" after=%s sz=%zu", escb(buf, sz), sz);
		break;
	case 7:
		f = open_memstream(&buf, &sz);
		fwrite("hello", 1, 5, f);
		r("close=%d", fclose(f));
		f = NULL;
		r(" buf=%s sz=%zu", escb(buf, sz), sz);
		break;
	case 8:
		f = open_wmemstream(&wbuf, &wsz);
		fputws(L"a\xe9", f);
		fflush(f);
		r("wsz=%zu tell=%ld cp=", wsz, ftell(f));
		for (n = 0; n < wsz; n++)
			r("%lx,", (unsigned long)wbuf[n]);
		break;
	case 9:
		f = open_wmemstream(&wbuf, &wsz);
		fwprintf(f, L"%lc%ls", L'\u4e2d', L"xy");
		fflush(f);
		r("wsz=%zu cp=", wsz);
		for (n = 0; n < wsz; n++)
			r("%lx,", (unsigned long)wbuf[n]);
		break;
	case 10:
		f = fmemopen("hello", 5, "r");
		n = fread(b, 1, 8, f);
		r("n=%zu b=%s eof=%d next=%d", n, escb(b, n), feof(f), fgetc(f));
		break;
	case 11:
		memset(b, 'Q', sizeof b);
		f = fmemopen(b, 8, "w");
		fputs("abc", f);
		fflush(f);
		r("buf=%s tell=%ld", escb(b, 8), ftell(f));
		break;
	case 12:
		memset(b, 'Q', sizeof b);
		f = fmemopen(b, 4, "w");
		fwrite("abcd", 1, 4, f);
		fflush(f);
		r("buf=%s tell=%ld", escb(b, 5), ftell(f));
		break;
	case 13:
		memcpy(b, "hi\0XX", 6);
		f = fmemopen(b, 6, "a");
		r("tell0=%ld", ftell(f));
		fputs("jk", f);
		fflush(f);
		r(" buf=%s tell=%ld", escb(b, 6), ftell(f));
		break;
	case 14:
		memcpy(b, "hello", 5);
		f = fmemopen(b, 5, "r+");
		fwrite("XY", 1, 2, f);
		fflush(f);
		r("buf=%s tell=%ld", escb(b, 6), ftell(f));
		break;
	case 15:
		memset(b, 0, sizeof b);
		f = fmemopen(b, 8, "w+");
		fputs("xyz", f);
		rewind(f);
		n = fread(b, 1, 8, f);
		r("n=%zu b=%s", n, escb(b, n));
		break;
	case 16:
		errno = 0;
		f = fmemopen(NULL, 8, "w");
		r("nullbuf=%s errno=%d", f ? "stream" : "NULL", errno);
		break;
	default:
		r("nocase");
	}
	if (f)
		fclose(f);
	free(buf);
	free(wbuf);
}

/* ---------------- printf positional ---------------- */

static void
case_printf_pos(int i)
{
	char b[128];
	int n, cnt;

	cnt = -1;
	switch (i) {
	case 0: n = snprintf(b, sizeof b, "%2$d %1$d", 10, 20); break;
	case 1: n = snprintf(b, sizeof b, "%1$d %1$d", 5); break;
	case 2: n = snprintf(b, sizeof b, "%1$*2$d", 42, 6); break;
	case 3: n = snprintf(b, sizeof b, "%2$s-%1$s", "a", "b"); break;
	case 4: n = snprintf(b, sizeof b, "%1$.*2$f", 3.14159, 2); break;
	case 5: n = snprintf(b, sizeof b, "%3$c%2$c%1$c", 'c', 'b', 'a'); break;
	case 6: {
		char p1[32], p2[32], tmp[128];
		int m;

		n = snprintf(tmp, sizeof tmp, "%1$p %1$p", (void *)b);
		m = sscanf(tmp, "%31s %31s", p1, p2);
		r("n=%d fields=%d same=%d len=%zu", n, m,
		    strcmp(p1, p2) == 0, strlen(p1));
		return;
	}
	case 7: n = snprintf(b, sizeof b, "%1$hhd %1$hd", 300); break;
	case 8: n = snprintf(b, sizeof b, "%2$d%%%1$d", 1, 2); break;
	case 9:
		n = snprintf(b, sizeof b, "abc%1$n", &cnt);
		r("cnt=%d ", cnt);
		break;
	case 10: n = snprintf(b, sizeof b, "%1$-8.3s|", "abcdef"); break;
	default: r("nocase"); return;
	}
	r("n=%d out=%s", n, esc(b));
}

/* ---------------- scanf scansets ---------------- */

static void
case_scanf(int i)
{
	char s[32], t[32];
	int d, n, ret;

	d = -1;
	strcpy(s, "(init)");
	strcpy(t, "(init)");
	switch (i) {
	case 0: ret = sscanf("abc123", "%[a-z]%d", s, &d); break;
	case 1: ret = sscanf("abc", "%[^0-9]", s); break;
	case 2: ret = sscanf("a]b", "%[]a]", s); break;
	case 3: ret = sscanf("a-c", "%[a-c]", s); break;
	case 4: ret = sscanf("xyz", "%[a-c]", s); break;
	case 5: ret = sscanf("abcdef", "%3[a-f]", s); break;
	case 6: ret = sscanf("abc,def", "%[^,],%s", s, t); break;
	case 7: n = -1; ret = sscanf("abc", "%*[a-c]%n", &n); r("n=%d ", n); break;
	case 8: n = -1; ret = sscanf("ab", "%[a-z]%n", s, &n); break;
	case 9: {
		wchar_t w[8];
		memset(w, 0, sizeof w);
		ret = sscanf("abc", "%l[abc]", w);
		r("ret=%d w=", ret);
		for (n = 0; n < 8 && w[n]; n++)
			r("%lx,", (unsigned long)w[n]);
		return;
	}
	case 10: {
		FILE *f = fmemopen("12,ab", 5, "r");
		ret = fscanf(f, "%d,%[a-z]", &d, s);
		fclose(f);
		break;
	}
	case 11: ret = sscanf("ab]c", "%[^]]", s); break;
	case 12: ret = sscanf("x y", "%3c", s); s[3] = 0; break;
	case 13: ret = sscanf(" 42", "%d%%", &d); break;
	default: r("nocase"); return;
	}
	r("ret=%d s=%s t=%s d=%d", ret, esc(s), esc(t), d);
}

/* ---------------- strftime / strptime / TZ ---------------- */

static const char *const tznames[] = {
	"UTC0", "EST5EDT", "<+0530>-5:30", "GMT0BST,M3.5.0/1,M10.5.0", "PST8PDT",
};

static void
tzsetstr(const char *tz)
{
	setenv("TZ", tz, 1);
	tzset();
}

static void
tmprint(const struct tm *t)
{
	r(" %04d-%02d-%02d %02d:%02d:%02d wd=%d yd=%d isdst=%d off=%ld",
	    t->tm_year + 1900, t->tm_mon + 1, t->tm_mday, t->tm_hour,
	    t->tm_min, t->tm_sec, t->tm_wday, t->tm_yday, t->tm_isdst,
	    (long)t->tm_gmtoff);
}

static void
case_tz(int i)
{
	char out[256];

	if (i < 10) {
		const char *tz = tznames[i / 2];
		time_t when = (i % 2) ? (time_t)1700000000 : (time_t)1710000000;
		struct tm *t;

		tzsetstr(tz);
		t = localtime(&when);
		r("tz=%s when=%lld", tz, (long long)when);
		tmprint(t);
	} else if (i < 16) {
		struct tm t;
		static const char *const fmts[] = {
			"%Y-%m-%d %H:%M:%S",
			"%Z %z %s",
			"%c %x %X",
			"%j %U %W %e %k %l %P %p",
			"%a %A %b %B %h",
			"%+ %E %O %G %g %V %u",
		};
		size_t n;

		tzsetstr("EST5EDT");
		memset(&t, 0, sizeof t);
		t.tm_year = 124; t.tm_mon = 0; t.tm_mday = 15;
		t.tm_hour = 12; t.tm_min = 34; t.tm_sec = 56;
		t.tm_wday = 1; t.tm_yday = 14; t.tm_isdst = 0;
		n = strftime(out, sizeof out, fmts[i - 10], &t);
		r("fmt=%s n=%zu out=%s", esc(fmts[i - 10]), n, esc(out));
	} else if (i < 21) {
		static const struct { const char *in, *fmt; } pt[] = {
			{ "2024-01-15 12:34:56 +0530", "%Y-%m-%d %H:%M:%S %z" },
			{ "Mon Jan 15 12:34:56 EST 2024", "%a %b %d %H:%M:%S %Z %Y" },
			{ "2024-015", "%Y-%j" },
			{ "15/01/2024 12:34 PM", "%d/%m/%Y %I:%M %p" },
			{ "garbage", "%Y-%m-%d" },
		};
		struct tm t;
		char *end;

		tzsetstr("EST5EDT");
		memset(&t, 0, sizeof t);
		end = strptime(pt[i - 16].in, pt[i - 16].fmt, &t);
		r("in=%s fmt=%s end=%s", esc(pt[i - 16].in), esc(pt[i - 16].fmt),
		    end ? "ok" : "NULL");
		if (end)
			r(" used=%ld", (long)(end - pt[i - 16].in));
		tmprint(&t);
	} else {
		struct tm t;
		int isdst = (i - 21) % 3 - 1;
		int spring = (i - 21) < 3;
		time_t tt;

		tzsetstr("EST5EDT");
		memset(&t, 0, sizeof t);
		t.tm_year = 124;
		t.tm_mon = spring ? 2 : 10;
		t.tm_mday = spring ? 10 : 3;
		t.tm_hour = spring ? 2 : 1;
		t.tm_min = 30;
		t.tm_isdst = isdst;
		tt = mktime(&t);
		r("isdst_in=%d epoch=%lld", isdst, (long long)tt);
		tmprint(&t);
	}
}

/* ---------------- glob ---------------- */

static void
case_glob(int i)
{
	glob_t g;
	int ret, j;
	char pat[64];

	if (!mkcase()) {
		r("mkcase failed");
		return;
	}
	touch("a");
	touch("b.txt");
	touch("c d");
	touch(".hidden");
	touch("[ab]");
	mkdir("sub", 0755);
	touch("sub/x");
	mkdir("home", 0755);
	touch("home/f1");
	symlink("a", "link");
	memset(&g, 0, sizeof g);
	switch (i) {
	case 0: ret = glob("*", 0, NULL, &g); break;
	case 1: ret = glob("a*", 0, NULL, &g); break;
	case 2: ret = glob("nomatch*", 0, NULL, &g); break;
	case 3: ret = glob("nomatch*", GLOB_NOCHECK, NULL, &g); break;
	case 4: ret = glob(".*", 0, NULL, &g); break;
	case 5: ret = glob("*", GLOB_MARK, NULL, &g); break;
	case 6: ret = glob("*/", 0, NULL, &g); break;
	case 7: ret = glob("a*", GLOB_NOSORT, NULL, &g); break;
	case 8:
		glob("a*", 0, NULL, &g);
		ret = glob("*", GLOB_APPEND, NULL, &g);
		break;
	case 9:
		g.gl_offs = 2;
		ret = glob("a*", GLOB_DOOFFS, NULL, &g);
		break;
	case 10: ret = glob("\\[ab\\]", 0, NULL, &g); break;
	case 11: ret = glob("\\[ab\\]", GLOB_NOESCAPE, NULL, &g); break;
	case 12: {
		char home[PATH_MAX];
		snprintf(home, sizeof home, "%s/home", c177_cwd);
		setenv("HOME", home, 1);
		ret = glob("~/*", GLOB_TILDE, NULL, &g);
		break;
	}
	case 13: {
		char home[PATH_MAX];
		snprintf(home, sizeof home, "%s/home", c177_cwd);
		setenv("HOME", home, 1);
		ret = glob("~", GLOB_TILDE, NULL, &g);
		break;
	}
	case 14:
#ifdef GLOB_BRACE
		ret = glob("{a,b.txt}", GLOB_BRACE, NULL, &g);
#else
		ret = 99;
#endif
		break;
	case 15: ret = glob("[", 0, NULL, &g); break;
	default: r("nocase"); return;
	}
	r("ret=%d pathc=%zu", ret, g.gl_pathc);
	for (j = 0; j < (int)g.gl_pathc; j++)
		r(" [%d]=%s", j, g.gl_pathv[j] ? rel(g.gl_pathv[j]) : "(null)");
	globfree(&g);
}

/* ---------------- trailing slash / symlink resolution ---------------- */

static void
stype(const struct stat *st)
{
	if (S_ISDIR(st->st_mode))
		r(" type=dir");
	else if (S_ISLNK(st->st_mode))
		r(" type=lnk");
	else if (S_ISREG(st->st_mode))
		r(" type=reg");
	else
		r(" type=%o", st->st_mode & S_IFMT);
}

static void
case_nameslash(int i)
{
	struct stat st;
	glob_t g;
	int ret, j;

	if (!mkcase()) {
		r("mkcase failed");
		return;
	}
	mkdir("sd", 0755);
	touch("sf");
	symlink("sf", "lf");
	symlink("sd", "ld");
	symlink("nope", "lb");
	memset(&st, 0, sizeof st);
	errno = 0;
	switch (i) {
	case 0: ret = lstat("ld/", &st); break;
	case 1: ret = lstat("lb/", &st); break;
	case 2: ret = lstat("sf/", &st); break;
	case 3: ret = chdir("lf/"); break;
	case 4: {
		memset(&g, 0, sizeof g);
		ret = glob("*/", 0, NULL, &g);
		r("ret=%d n=%zu", ret, g.gl_pathc);
		for (j = 0; j < (int)g.gl_pathc; j++)
			r(" [%d]=%s", j, rel(g.gl_pathv[j]));
		globfree(&g);
		return;
	}
	case 5: {
		memset(&g, 0, sizeof g);
		ret = glob("lf/", 0, NULL, &g);
		r("ret=%d n=%zu", ret, g.gl_pathc);
		globfree(&g);
		return;
	}
	case 6: ret = lstat("ld/x", &st); break;
	case 7: ret = mkdir("sf/x", 0755); break;
	default: r("nocase"); return;
	}
	r("ret=%d errno=%d", ret, errno);
	if (ret == 0 && S_ISDIR(st.st_mode))
		r(" type=dir");
	else if (ret == 0)
		stype(&st);
}

/* ---------------- wordexp ---------------- */

static void
wordprint(const wordexp_t *w)
{
	size_t j;

	r(" count=%zu offs=%zu", w->we_wordc, w->we_offs);
	for (j = 0; j < w->we_wordc + w->we_offs; j++)
		r(" [%zu]=%s", j, w->we_wordv[j] ? esc(w->we_wordv[j]) : "(null)");
	r(" end=%d", w->we_wordv[w->we_wordc + w->we_offs] == NULL);
}

static void
case_wordexp(int i)
{
	wordexp_t w;
	int ret;

	memset(&w, 0, sizeof w);
	if (i == 7)
		w.we_offs = 2;
	ret = -1;
	switch (i) {
	case 0: ret = wordexp("a b  c", &w, 0); break;
	case 1: ret = wordexp("$C177A", &w, 0); break;
	case 2: ret = wordexp("'$C177A'", &w, 0); break;
	case 3: ret = wordexp("\"$C177A\"", &w, 0); break;
	case 4: ret = wordexp("$C177B", &w, 0); break;
	case 5: ret = wordexp("$C177_UNSET", &w, 0); break;
	case 6: ret = wordexp("$C177_UNSET", &w, WRDE_UNDEF); break;
	case 7: ret = wordexp("a b", &w, WRDE_DOOFFS); break;
	case 8:
		wordexp("x y", &w, 0);
		ret = wordexp("z", &w, WRDE_APPEND);
		break;
	case 9: ret = wordexp("`echo hi`", &w, WRDE_NOCMD); break;
	case 10: ret = wordexp("~/sub", &w, 0); break;
	case 11: ret = wordexp("a\\ b", &w, 0); break;
	case 12:
		wordexp("a b", &w, 0);
		ret = wordexp("c", &w, WRDE_REUSE);
		break;
	case 13: ret = wordexp("$C177A$C177A", &w, 0); break;
	default: r("nocase"); return;
	}
	r("ret=%d", ret);
	if (ret == 0)
		wordprint(&w);
	if (ret == 0 || ret == WRDE_APPEND)
		wordfree(&w);
}

/* ---------------- realpath ---------------- */

static void
case_realpath(int i)
{
	char *res = NULL;
	int e;

	if (!mkcase()) {
		r("mkcase failed");
		return;
	}
	touch("a");
	mkdir("sub", 0755);
	touch("sub/x");
	symlink("a", "link");
	symlink("nope", "broken");
	errno = 0;
	switch (i) {
	case 0: res = realpath("a", NULL); break;
	case 1: res = realpath("./sub/../a", NULL); break;
	case 2: res = realpath("link", NULL); break;
	case 3: res = realpath("broken", NULL); break;
	case 4: res = realpath("", NULL); break;
	case 5: res = realpath(".", NULL); break;
	case 6: res = realpath("sub//x", NULL); break;
	case 7: {
		char buf[PATH_MAX];
		res = realpath("sub/x", buf);
		break;
	}
	case 8: res = realpath("sub/", NULL); break;
	case 9: res = realpath("no/such/deep/path", NULL); break;
	default: r("nocase"); return;
	}
	e = errno;
	r("res=%s errno=%d", res ? rel(res) : "(null)", e);
	if (i != 7)
		free(res);
}

/* ---------------- syslog ---------------- */

static void
case_syslog(int i)
{
	int old, cur;

	switch (i) {
	case 0:
		old = setlogmask(LOG_UPTO(LOG_WARNING));
		cur = setlogmask(0);
		r("old=%d cur=%d want=%d", old, cur, LOG_UPTO(LOG_WARNING));
		break;
	case 1:
		setlogmask(LOG_MASK(LOG_ERR));
		cur = setlogmask(0);
		r("mask=%d cur=%d", LOG_MASK(LOG_ERR), cur);
		break;
	case 2:
		openlog("c177", LOG_PID | LOG_NDELAY, LOG_USER);
		closelog();
		r("mask=%d", setlogmask(LOG_UPTO(LOG_DEBUG)));
		break;
	default:
		r("nocase");
	}
}

/* ---------------- err / warn ---------------- */

static void
case_err(int i)
{
	errno = 0;
	switch (i) {
	case 0: warn("warn %d", 1); break;
	case 1: warnx("warnx %s", "x"); break;
	case 2: errno = EACCES; warn("e"); break;
	case 3: errno = ENOENT; warn("%s", "f"); break;
	case 4: errx(3, "errx %d", 7); break;
	case 5: errno = EINVAL; err(4, "err %s", "v"); break;
	case 6: warn("zero"); break;
	case 7: warnx(""); break;
	case 8: warnx("%s=%d", "a", 2); break;
	case 9: errno = ERANGE; warnx("wx"); break;
	case 10: errx(1, "multi\nline"); break;
	default: r("nocase"); break;
	}
}

/* ---------------- dbm ---------------- */

static void
case_dbm(int i)
{
	char path[PATH_MAX];
	DBM *db;
	datum k, v, got;
	int ret;

	snprintf(path, sizeof path, "%s/db%d", c177_wd, i);
	k.dptr = "k1"; k.dsize = 2;
	v.dptr = "v1"; v.dsize = 2;
	errno = 0;
	switch (i) {
	case 0:
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		ret = dbm_store(db, k, v, DBM_INSERT);
		got = dbm_fetch(db, k);
		r("store=%d got=%.*s", ret, got.dsize, got.dptr ? got.dptr : "");
		dbm_close(db);
		break;
	case 1:
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		got = dbm_fetch(db, k);
		r("dptr=%d dsize=%d", got.dptr != NULL, got.dsize);
		dbm_close(db);
		break;
	case 2:
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		dbm_store(db, k, v, DBM_INSERT);
		ret = dbm_store(db, k, v, DBM_INSERT);
		r("dup_insert=%d", ret);
		dbm_close(db);
		break;
	case 3:
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		dbm_store(db, k, v, DBM_INSERT);
		v.dptr = "v2";
		ret = dbm_store(db, k, v, DBM_REPLACE);
		got = dbm_fetch(db, k);
		r("replace=%d got=%.*s", ret, got.dsize, got.dptr ? got.dptr : "");
		dbm_close(db);
		break;
	case 4:
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		dbm_store(db, k, v, DBM_INSERT);
		ret = dbm_delete(db, k);
		got = dbm_fetch(db, k);
		r("del=%d dptr=%d", ret, got.dptr != NULL);
		dbm_close(db);
		break;
	case 5:
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		ret = dbm_delete(db, k);
		r("del_missing=%d", ret);
		dbm_close(db);
		break;
	case 6:
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		dbm_store(db, k, v, DBM_INSERT);
		dbm_close(db);
		db = dbm_open(path, O_RDONLY, 0);
		got = dbm_fetch(db, k);
		r("ro=%.*s", got.dsize, got.dptr ? got.dptr : "");
		dbm_close(db);
		break;
	case 7: {
		char keys[8][16];
		int nk = 0, j, m;
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		for (j = 0; j < 5; j++) {
			char *kp = strdup("xxxx");
			snprintf(kp, 5, "k%d", j);
			k.dptr = kp; k.dsize = 2;
			v.dptr = kp; v.dsize = 2;
			dbm_store(db, k, v, DBM_INSERT);
		}
		k = dbm_firstkey(db);
		m = 0;
		while (k.dptr != NULL && m < 8) {
			snprintf(keys[nk], sizeof keys[0], "%.*s", k.dsize, k.dptr);
			nk++;
			k = dbm_nextkey(db);
			m++;
		}
		for (j = 1; j < nk; j++) {
			char t[16];
			int h = j;
			strcpy(t, keys[j]);
			while (h > 0 && strcmp(keys[h - 1], t) > 0) {
				strcpy(keys[h], keys[h - 1]);
				h--;
			}
			strcpy(keys[h], t);
		}
		r("nkeys=%d", nk);
		for (j = 0; j < nk; j++)
			r(" %s", keys[j]);
		dbm_close(db);
		break;
	}
	case 8:
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		k.dptr = "ek"; k.dsize = 2;
		v.dptr = ""; v.dsize = 0;
		ret = dbm_store(db, k, v, DBM_INSERT);
		got = dbm_fetch(db, k);
		r("store=%d dptr=%d dsize=%d", ret, got.dptr != NULL, got.dsize);
		dbm_close(db);
		break;
	case 9:
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		r("dirfno=%d err=%d clear=%d", dbm_dirfno(db) >= 0,
		    dbm_error(db), dbm_clearerr(db));
		dbm_close(db);
		break;
	case 10:
		db = dbm_open(path, O_RDONLY, 0);
		r("open=%s errno=%d", db ? "ok" : "NULL", errno);
		if (db)
			dbm_close(db);
		break;
	default:
		r("nocase");
	}
}

/* ---------------- main ---------------- */

static int
run_case(const struct c177_case *c, char *out, size_t cap)
{
	int fds[2], st;
	pid_t p;
	size_t n = 0;
	ssize_t k;

	fflush(NULL);
	if (pipe(fds) != 0)
		return -1;
	p = fork();
	if (p < 0)
		return -1;
	if (p == 0) {
		close(fds[0]);
		dup2(fds[1], 1);
		dup2(fds[1], 2);
		close(fds[1]);
		alarm(5);
		c177_resn = 0;
		c177_res[0] = 0;
		errno = 0;
		c->fn(c->arg);
		(void)!write(1, c177_res, strlen(c177_res));
		_exit(0);
	}
	close(fds[1]);
	while (n < cap - 1 && (k = read(fds[0], out + n, cap - 1 - n)) > 0)
		n += (size_t)k;
	out[n] = 0;
	close(fds[0]);
	waitpid(p, &st, 0);
	if (WIFSIGNALED(st)) {
		snprintf(out, cap, "CRASH sig=%d", WTERMSIG(st));
	} else {
		char *q;

		/* the golden format is one line per case: escape newlines */
		for (q = out; *q; q++) {
			if (*q != '\n')
				continue;
			if (n + 1 < cap - 1) {
				memmove(q + 2, q + 1, strlen(q + 1) + 1);
				*q++ = '\\';
				*q = 'n';
				n++;
			} else {
				*q = '?';
			}
		}
		if (n == 0)
			snprintf(out, cap, "EMPTY");
		else if (WIFEXITED(st) && WEXITSTATUS(st) != 0 && n < cap - 16)
			snprintf(out + n, cap - n, " exit=%d", WEXITSTATUS(st));
	}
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
	setenv("C177A", "v v", 1);
	setenv("C177B", "", 1);
	unsetenv("C177_UNSET");
	setenv("HOME", "/c177home", 1);
	snprintf(c177_wd, sizeof(c177_wd), "/tmp/c177.XXXXXX");
	if (!mkdtemp(c177_wd)) {
		fprintf(stderr, "C177: cannot create work dir\n");
		return 2;
	}

	for (i = 0; i < (int)(sizeof icases / sizeof icases[0]); i++)
		addf("iconv", i, case_iconv);
	for (i = 0; i < 13; i++)
		addf("mbstate", i, case_mbstate);
	for (i = 0; i < 12; i++)
		addf("stdio", i, case_stdio);
	for (i = 0; i < 17; i++)
		addf("memstream", i, case_memstream);
	for (i = 0; i < 11; i++)
		addf("printf_pos", i, case_printf_pos);
	for (i = 0; i < 14; i++)
		addf("scanf", i, case_scanf);
	for (i = 0; i < 27; i++)
		addf("tz", i, case_tz);
	for (i = 0; i < 16; i++)
		addf("glob", i, case_glob);
	for (i = 0; i < 8; i++)
		addf("nameslash", i, case_nameslash);
	for (i = 0; i < 14; i++)
		addf("wordexp", i, case_wordexp);
	for (i = 0; i < 10; i++)
		addf("realpath", i, case_realpath);
	for (i = 0; i < 3; i++)
		addf("syslog", i, case_syslog);
	for (i = 0; i < 11; i++)
		addf("err", i, case_err);
	for (i = 0; i < 11; i++)
		addf("dbm", i, case_dbm);

	if (!check) {
		for (i = 0; i < c177_ncases; i++) {
			char out[MAXRES];

			run_case(&c177_cases[i], out, sizeof out);
			printf("c177.%s=%s\n", c177_cases[i].name, out);
		}
		rmrf(c177_wd);
		return 0;
	}

	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C177: cannot open golden %s\n", argv[2]);
			rmrf(c177_wd);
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
			for (j = 0; j < c177_ncases; j++) {
				char key[128];

				snprintf(key, sizeof key, "c177.%s", c177_cases[j].name);
				if (strcmp(key, line) != 0)
					continue;
				found = 1;
				if (strncmp(host, "CRASH", 5) == 0) {
					skipped++;
					break;
				}
				run_case(&c177_cases[j], out, sizeof out);
				if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C177-DIFF %s host=%s guest=%s\n",
					    c177_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C177-DIFF %s host=%s guest=(missing)\n", line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C177-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c177_wd);
	return diffs == 0 ? 0 : 1;
}
