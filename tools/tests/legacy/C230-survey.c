/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C230: libsystem_c breadth 14 survey (C216 2325 cases + 388 new).
 *
 * Fork-per-case differential survey: C196's 1006 cases plus the C230
 * families: stdio streams (fmemopen/open_memstream/funopen, wide
 * orientation, ungetc chains, setvbuf), printf/scanf corners (%a,
 * positional, width limits), multibyte conversion state, locale and
 * collation, iconv error edges, regex anchors and limits, glob flags,
 * strftime/strptime breadth, pwd/grp lookups, fts depth and cycles,
 * termios on a pty, syslog masks, dbm edges, sort stability/context and
 * getdate.
 * Without arguments it prints c183.<case>=<value> lines for the libc it is
 * linked against (the macOS host golden).  With "--check <golden>" it
 * compares one by one:
 *   C230-DIFF <case> host=<golden> guest=<value>
 *   C230-CHECK PASS|FAIL n=<golden lines> matched=<n> diffs=<n> skipped=<n>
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
#include <ctype.h>
#include <float.h>
#include <fnmatch.h>
#include <fts.h>
#include <ftw.h>
#include <math.h>
#include <regex.h>
#include <search.h>
#include <termios.h>
#include <util.h>
#include <langinfo.h>
#include <xlocale.h>
#include <libgen.h>
#include <signal.h>
#include <setjmp.h>
#include <spawn.h>
#include <fmtmsg.h>
#include <pwd.h>
#include <grp.h>
#include <sys/ioctl.h>
#include <uuid/uuid.h>
#include <wctype.h>
#include <getopt.h>
#include <monetary.h>
#include <vis.h>
#include <inttypes.h>
#include <sys/random.h>
#include <sys/sysctl.h>
#include <sys/time.h>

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

/* strptime(3): present in libSystem, not declared by the macOS 26 SDK. */
extern char *strptime(const char *, const char *, struct tm *);

#define MAXCASES 4096
#define MAXRES 8192

struct c183_case {
	const char *name;
	void (*fn)(int);
	int arg;
};

static struct c183_case c183_cases[MAXCASES];
static int c183_ncases;
static char c183_res[MAXRES];
static size_t c183_resn;
static char c183_wd[PATH_MAX];
static const char *self_path;

static void
r(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

static void
r(const char *fmt, ...)
{
	va_list ap;
	int n;

	if (c183_resn >= sizeof(c183_res) - 1)
		return;
	va_start(ap, fmt);
	n = vsnprintf(c183_res + c183_resn, sizeof(c183_res) - c183_resn, fmt, ap);
	va_end(ap);
	if (n > 0)
		c183_resn += (size_t)n < sizeof(c183_res) - c183_resn
		    ? (size_t)n : sizeof(c183_res) - c183_resn - 1;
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
	if (c183_ncases >= MAXCASES)
		return;
	c183_cases[c183_ncases].name = name;
	c183_cases[c183_ncases].fn = fn;
	c183_cases[c183_ncases].arg = arg;
	c183_ncases++;
}

static void
addf(const char *prefix, int idx, void (*fn)(int))
{
	char name[64];

	snprintf(name, sizeof(name), "%s.%d", prefix, idx);
	add(strdup(name), fn, idx);
}

/* ---------------- shared helpers ---------------- */

static char c183_dir[PATH_MAX];
static char c183_cwd[PATH_MAX];

static const char *
mkcase(void)
{
	snprintf(c183_dir, sizeof(c183_dir), "%s/cXXXXXX", c183_wd);
	if (!mkdtemp(c183_dir))
		return NULL;
	if (chdir(c183_dir) != 0)
		return NULL;
	if (!getcwd(c183_cwd, sizeof(c183_cwd)))
		return NULL;
	return c183_dir;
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
	size_t n = strlen(c183_cwd);

	if (p && strncmp(p, c183_cwd, n) == 0)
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
		snprintf(home, sizeof home, "%s/home", c183_cwd);
		setenv("HOME", home, 1);
		ret = glob("~/*", GLOB_TILDE, NULL, &g);
		break;
	}
	case 13: {
		char home[PATH_MAX];
		snprintf(home, sizeof home, "%s/home", c183_cwd);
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
	case 1: ret = wordexp("$C230A", &w, 0); break;
	case 2: ret = wordexp("'$C230A'", &w, 0); break;
	case 3: ret = wordexp("\"$C230A\"", &w, 0); break;
	case 4: ret = wordexp("$C230B", &w, 0); break;
	case 5: ret = wordexp("$C230_UNSET", &w, 0); break;
	case 6: ret = wordexp("$C230_UNSET", &w, WRDE_UNDEF); break;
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
	case 13: ret = wordexp("$C230A$C230A", &w, 0); break;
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
	mkdir("d", 0755);
	symlink("a", "link");
	symlink("nope", "broken");
	symlink("l2", "l1");
	symlink("l1", "l2");
	symlink(c183_cwd, "abs");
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
	case 10: res = realpath("//", NULL); break;
	case 11: res = realpath("a/", NULL); break;
	case 12: res = realpath("l1", NULL); break;
	case 13: res = realpath("abs", NULL); break;
	case 14: res = realpath("sub/./x", NULL); break;
	case 15: res = realpath("sub/../sub/x", NULL); break;
	case 16: res = realpath("d/../a", NULL); break;
	case 17: {
		char buf[PATH_MAX];
		res = realpath("a", buf);
		r("same=%d ", res == buf);
		break;
	}
	case 18: {
		char ln[300];
		memset(ln, 'x', sizeof ln - 1);
		ln[sizeof ln - 1] = 0;
		res = realpath(ln, NULL);
		break;
	}
	default: r("nocase"); return;
	}
	e = errno;
	r("res=%s errno=%d", res ? rel(res) : "(null)", e);
	if (i != 7 && i != 17)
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
		openlog("c183", LOG_PID | LOG_NDELAY, LOG_USER);
		closelog();
		r("mask=%d", setlogmask(LOG_UPTO(LOG_DEBUG)));
		break;
	case 3:
		setlogmask(LOG_MASK(LOG_ERR));
		old = setlogmask(0);
		cur = setlogmask(0);
		r("a=%d b=%d", old, cur);
		break;
	case 4:
		r("upto_debug=%d combo=%d", LOG_UPTO(LOG_DEBUG),
		    LOG_MASK(LOG_ERR) | LOG_MASK(LOG_INFO));
		break;
	case 5:
		openlog(NULL, LOG_NDELAY, LOG_DAEMON);
		syslog(LOG_EMERG, "x %d", 1);
		closelog();
		r("alive mask=%d", setlogmask(0));
		break;
	case 6:
		syslog(LOG_DEBUG, "before openlog");
		r("mask=%d", setlogmask(0));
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

	snprintf(path, sizeof path, "%s/db%d", c183_wd, i);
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
	case 11:
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		dbm_store(db, k, v, DBM_INSERT);
		dbm_close(db);
		db = dbm_open(path, O_RDONLY, 0);
		got = dbm_fetch(db, k);
		r("reopen=%.*s", got.dsize, got.dptr ? got.dptr : "(null)");
		dbm_close(db);
		break;
	case 12: {
		char big[2000];
		int j;

		for (j = 0; j < (int)sizeof big; j++)
			big[j] = (char)('A' + j % 26);
		k.dptr = "big"; k.dsize = 3;
		v.dptr = big; v.dsize = sizeof big;
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		ret = dbm_store(db, k, v, DBM_INSERT);
		got = dbm_fetch(db, k);
		r("store=%d dsize=%d first=%c last=%c", ret, got.dsize,
		    got.dptr ? got.dptr[0] : '?',
		    got.dptr ? got.dptr[got.dsize - 1] : '?');
		dbm_close(db);
		break;
	}
	case 13:
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		dbm_store(db, k, v, DBM_INSERT);
		dbm_delete(db, k);
		got = dbm_firstkey(db);
		r("dptr=%d", got.dptr != NULL);
		dbm_close(db);
		break;
	case 14:
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		k.dptr = "new"; k.dsize = 3;
		ret = dbm_store(db, k, v, DBM_REPLACE);
		got = dbm_fetch(db, k);
		r("replace=%d got=%.*s", ret, got.dsize,
		    got.dptr ? got.dptr : "(null)");
		dbm_close(db);
		break;
	case 15:
		db = dbm_open(path, O_CREAT | O_RDWR, 0644);
		k.dptr = ""; k.dsize = 0;
		ret = dbm_store(db, k, v, DBM_INSERT);
		got = dbm_fetch(db, k);
		r("store=%d dptr=%d dsize=%d", ret, got.dptr != NULL,
		    got.dsize);
		dbm_close(db);
		break;
	default:
		r("nocase");
	}
}

/* ---------------- C230 families: regex flags ---------------- */

static void
regshow(const char *pat, int cflags, const char *str, int eflags, int nsub)
{
	regex_t re;
	regmatch_t pm[8];
	char err[256];
	int rc, i;

	memset(&re, 0, sizeof re);
	for (i = 0; i < 8; i++)
		pm[i].rm_so = pm[i].rm_eo = -2;
	rc = regcomp(&re, pat, cflags);
	if (rc != 0) {
		regerror(rc, &re, err, sizeof err);
		r("comp=%d(%s)", rc, esc(err));
		return;
	}
	r("comp=0 nsub=%ld", (long)re.re_nsub);
	rc = regexec(&re, str, (size_t)nsub, pm, eflags);
	if (rc == 0) {
		r(" exec=0");
		for (i = 0; i < nsub; i++)
			r(" m%d=%ld,%ld", i, (long)pm[i].rm_so, (long)pm[i].rm_eo);
	} else {
		regerror(rc, &re, err, sizeof err);
		r(" exec=%d(%s)", rc, esc(err));
	}
	regfree(&re);
}

static void
case_regex(int i)
{
	regex_t re;
	regmatch_t pm[2];
	char buf[16];
	size_t need, n4;

	switch (i) {
	case 0: regshow("a(b|c)+d", REG_EXTENDED, "xxabcbcdyy", 0, 4); break;
	case 1: regshow("a\\(b\\)c", 0, "zabc", 0, 2); break;
	case 2: regshow("HeLLo", REG_ICASE, "hello", 0, 1); break;
	case 3: regshow("a+", REG_EXTENDED | REG_NOSUB, "aaa", 0, 4); break;
	case 4: regshow("^b", REG_EXTENDED, "a\nb", 0, 1); break;
	case 5: regshow("^b", REG_EXTENDED | REG_NEWLINE, "a\nb", 0, 1); break;
	case 6: regshow("a.b", REG_EXTENDED, "a\nb", 0, 1); break;
	case 7: regshow("a.b", REG_EXTENDED | REG_NEWLINE, "a\nb", 0, 1); break;
	case 8: regshow("^b", REG_EXTENDED, "b", REG_NOTBOL, 1); break;
	case 9: regshow("a$", REG_EXTENDED, "a", REG_NOTEOL, 1); break;
	case 10:
		memset(&re, 0, sizeof re);
		regcomp(&re, "b+", REG_EXTENDED);
		pm[0].rm_so = 4;
		pm[0].rm_eo = 7;
		pm[1].rm_so = pm[1].rm_eo = -2;
		r("startend=%d m0=%ld,%ld m1=%ld,%ld",
		    regexec(&re, "xxbbbyy", 1, pm, REG_STARTEND),
		    (long)pm[0].rm_so, (long)pm[0].rm_eo,
		    (long)pm[1].rm_so, (long)pm[1].rm_eo);
		regfree(&re);
		break;
	case 11: regshow("(", REG_EXTENDED, "", 0, 1); break;
	case 12: regshow("[", REG_EXTENDED, "", 0, 1); break;
	case 13: regshow("*", REG_EXTENDED, "", 0, 1); break;
	case 14: regshow("a{1,", REG_EXTENDED, "a{1,", 0, 1); break;
	case 15: regshow("\\", REG_EXTENDED, "\\", 0, 1); break;
	case 16:
		memset(&re, 0, sizeof re);
		regcomp(&re, "a", 0);
		memset(buf, 'x', sizeof buf);
		need = regerror(REG_NOMATCH, &re, NULL, 0);
		n4 = regerror(REG_NOMATCH, &re, buf, 4);
		r("nomatch need=%zu n4=%zu buf=%s", need, n4, esc(buf));
		memset(buf, 'x', sizeof buf);
		need = regerror(REG_BADPAT, &re, NULL, 0);
		n4 = regerror(REG_BADPAT, &re, buf, sizeof buf);
		r(" badpat need=%zu n=%zu buf=%s", need, n4, esc(buf));
		regfree(&re);
		break;
	case 17: regshow("[[:alpha:]]+", REG_EXTENDED, "ab12cd", 0, 2); break;
	case 18: regshow("[]a]+", REG_EXTENDED, "]aab", 0, 1); break;
	case 19: regshow("(a)\\1", REG_EXTENDED, "aa", 0, 2); break;
	case 20: regshow("[^]]+", REG_EXTENDED, "a]b", 0, 1); break;
	case 21: regshow("a[^x]*b", REG_EXTENDED, "a\nb", 0, 1); break;
	case 22: regshow("a[^x]*b", REG_EXTENDED | REG_NEWLINE, "a\nb", 0, 1); break;
	case 23: regshow("", REG_EXTENDED, "abc", 0, 1); break;
	case 24: regshow("(a|ab)(c|bcd)(d*)", REG_EXTENDED, "abcd", 0, 4); break;
	case 25: regshow("[A-Z]+", REG_ICASE, "abc", 0, 1); break;
	case 26: regshow("a|", REG_EXTENDED, "zzz", 0, 1); break;
	case 27: regshow("x{2,3}", REG_EXTENDED, "xxxx", 0, 1); break;
	case 28: regshow("^a$", REG_EXTENDED | REG_NEWLINE, "a\nb", 0, 1); break;
	case 29:
		memset(&re, 0, sizeof re);
		regcomp(&re, "^b", REG_EXTENDED);
		pm[0].rm_so = 1;
		pm[0].rm_eo = 2;
		pm[1].rm_so = pm[1].rm_eo = -2;
		r("snb=%d m0=%ld,%ld", regexec(&re, "ab", 1, pm,
		    REG_STARTEND | REG_NOTBOL), (long)pm[0].rm_so,
		    (long)pm[0].rm_eo);
		regfree(&re);
		break;
	default: r("nocase"); break;
	}
}

/* ---------------- ctype / locale tables ---------------- */

static const char *const ctype_names[] = {
	"upper", "lower", "alpha", "digit", "xdigit", "space",
	"blank", "cntrl", "punct", "print", "graph",
};

static int
ctype_class(int cls, int c)
{
	switch (cls) {
	case 0: return isupper(c) != 0;
	case 1: return islower(c) != 0;
	case 2: return isalpha(c) != 0;
	case 3: return isdigit(c) != 0;
	case 4: return isxdigit(c) != 0;
	case 5: return isspace(c) != 0;
	case 6: return isblank(c) != 0;
	case 7: return iscntrl(c) != 0;
	case 8: return ispunct(c) != 0;
	case 9: return isprint(c) != 0;
	case 10: return isgraph(c) != 0;
	}
	return 0;
}

static void
case_ctype(int i)
{
	unsigned char bits[32];
	int c, j;

	if (i < 11) {
		memset(bits, 0, sizeof bits);
		for (c = 0; c < 256; c++)
			if (ctype_class(i, c))
				bits[c >> 3] |= 1 << (c & 7);
		r("%s=", ctype_names[i]);
		for (j = 0; j < 32; j++)
			r("%02x", bits[j]);
		r(" eof=%d", ctype_class(i, EOF));
	} else if (i == 11) {
		for (c = 0; c < 256; c++)
			r("%02x", tolower(c));
		r(" eof=%d", tolower(EOF));
	} else if (i == 12) {
		for (c = 0; c < 256; c++)
			r("%02x", toupper(c));
		r(" eof=%d", toupper(EOF));
	} else {
		r("all=%s ctype=%s", esc(setlocale(LC_ALL, NULL)),
		    esc(setlocale(LC_CTYPE, NULL)));
		r(" posix=%s", esc(setlocale(LC_ALL, "POSIX")));
		r(" back=%s", esc(setlocale(LC_ALL, "C")));
	}
}

/* ---------------- wcwidth ---------------- */

static void
case_wcwidth(int i)
{
	static const long cps[] = {
		0, 1, 0x7f, 0x80, 0x9f, 0xa0, 0xad, 0x300, 0x301, 0x1100,
		0x115f, 0x1160, 0x200b, 0x200d, 0x2028, 0x3000, 0x4e00,
		0xac00, 0xff01, 0xff61, 0x1f600, 0x1f1e6, 0xe000, 0xd800,
		0x10ffff, 0x110000, -1
	};
	int n = (int)(sizeof cps / sizeof cps[0]);

	if (i < n) {
		r("U+%lx=%d", cps[i] < 0 ? 0xffffffffUL : (unsigned long)cps[i],
		    wcwidth((wchar_t)cps[i]));
	} else if (i == n) {
		r("str=%d", wcswidth(L"abc", 3));
	} else if (i == n + 1) {
		static const wchar_t s[] = { 'a', 0x300, 'b' };
		r("comb=%d", wcswidth(s, 3));
	} else if (i == n + 2) {
		static const wchar_t s[] = { 'a', (wchar_t)-1, 'b' };
		r("inv=%d", wcswidth(s, 3));
	} else {
		r("empty=%d", wcswidth(L"", 0));
	}
}

/* ---------------- qsort_r / tsearch ---------------- */

struct sr_ctx {
	int mul;
};

static int
sr_cmp(void *thunk, const void *a, const void *b)
{
	const struct sr_ctx *c = thunk;
	int x = *(const int *)a, y = *(const int *)b;

	return c->mul * (x > y ? 1 : x < y ? -1 : 0);
}

static int
int_cmp(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return x > y ? 1 : x < y ? -1 : 0;
}

static int
str_cmp(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int
tree_cmp(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return x > y ? 1 : x < y ? -1 : 0;
}

static int
tree_eq(const void *a, const void *b)
{
	(void)a;
	(void)b;
	return 0;
}

static void
case_sortr(int i)
{
	struct sr_ctx ctx;
	int v[8], j;
	static const int init[8] = { 5, 3, 9, 1, 7, 2, 8, 6 };

	switch (i) {
	case 0:
	case 1:
		memcpy(v, init, sizeof v);
		ctx.mul = i == 0 ? 1 : -1;
		qsort_r(v, 8, sizeof v[0], &ctx, sr_cmp);
		for (j = 0; j < 8; j++)
			r("%d ", v[j]);
		break;
	case 2: {
		const char *s[5] = { "pear", "apple", "fig", "banana", "cherry" };
		qsort(s, 5, sizeof s[0], str_cmp);
		for (j = 0; j < 5; j++)
			r("%s ", s[j]);
		break;
	}
	case 3:
		qsort(v, 0, sizeof v[0], int_cmp);
		r("zero");
		break;
	case 4:
		v[0] = 42;
		qsort(v, 1, sizeof v[0], int_cmp);
		r("one=%d", v[0]);
		break;
	default:
		r("nocase");
		break;
	}
}

static void
tree_walk(const void *nodep, VISIT which, int depth)
{
	int k = **(int *const *)nodep;

	r(" %d:%d:%d", (int)which, depth, k);
}

static void
case_tsearch(int i)
{
	void *root = NULL;
	int keys[] = { 5, 3, 8, 1, 4, 9, 7 };
	int j, look;
	int *p;

	switch (i) {
	case 0:
		for (j = 0; j < 7; j++) {
			p = tsearch(&keys[j], &root, tree_cmp);
			if (p != &keys[j])
				r(" dup%d", j);
		}
		r("root=%d", root != NULL);
		twalk(root, tree_walk);
		break;
	case 1:
		for (j = 0; j < 7; j++)
			tsearch(&keys[j], &root, tree_cmp);
		look = 5;
		p = tsearch(&look, &root, tree_cmp);
		r("same=%d", p == &keys[0]);
		break;
	case 2:
		for (j = 0; j < 7; j++)
			tsearch(&keys[j], &root, tree_cmp);
		look = 4;
		r("f4=%d", tfind(&look, &root, tree_cmp) != NULL);
		look = 6;
		r(" f6=%d", tfind(&look, &root, tree_cmp) != NULL);
		break;
	case 3:
		for (j = 0; j < 7; j++)
			tsearch(&keys[j], &root, tree_cmp);
		look = 3;
		r("del=%d root=%d", tdelete(&look, &root, tree_cmp) != NULL,
		    root != NULL);
		twalk(root, tree_walk);
		r(" again=%d", tdelete(&look, &root, tree_cmp) == NULL);
		break;
	case 4:
		for (j = 0; j < 7; j++)
			tsearch(&keys[j], &root, tree_cmp);
		for (j = 0; j < 7; j++) {
			look = keys[j];
			tdelete(&look, &root, tree_cmp);
		}
		r("empty=%d", root == NULL);
		break;
	case 5:
		for (j = 0; j < 3; j++)
			tsearch(&keys[j], &root, tree_cmp);
		look = 5;
		r("del=%d root=%d", tdelete(&look, &root, tree_cmp) != NULL,
		    root != NULL);
		twalk(root, tree_walk);
		for (j = 0; j < 3; j++) {
			look = keys[j];
			r(" f%d=%d", keys[j], tfind(&look, &root, tree_cmp) != NULL);
		}
		break;
	case 6: {
		int a = 1, b = 2;
		int *pa = tsearch(&a, &root, tree_eq);
		int *pb = tsearch(&b, &root, tree_eq);

		r("same=%d n=%d", pa == pb, pa == &a);
		break;
	}
	case 7:
		look = 1;
		r("emptyfind=%d", tfind(&look, &root, tree_cmp) != NULL);
		break;
	case 8:
		tsearch(&keys[0], &root, tree_cmp);
		look = keys[0];
		r("del=%d root=%d", tdelete(&look, &root, tree_cmp) != NULL,
		    root != NULL);
		break;
	case 9: {
		int many[20];

		for (j = 0; j < 20; j++) {
			many[j] = j * 7 % 20;
			tsearch(&many[j], &root, tree_cmp);
		}
		for (j = 0; j < 20; j++) {
			look = many[j];
			if (tdelete(&look, &root, tree_cmp) == NULL)
				r(" miss%d", j);
		}
		r("root=%d", root != NULL);
		for (j = 0; j < 20; j++) {
			look = many[j];
			if (tfind(&look, &root, tree_cmp) != NULL)
				r(" still%d", j);
		}
		break;
	}
	default:
		r("nocase");
		break;
	}
}

/* ---------------- fts ---------------- */

static void
mktree(void)
{
	if (!mkcase())
		return;
	mkdir("top", 0755);
	touch("top/a.txt");
	mkdir("top/d1", 0755);
	touch("top/d1/b.txt");
	mkdir("top/d1/sub", 0755);
	touch("top/d1/sub/c.txt");
	symlink("d1", "top/link");
	symlink("../a.txt", "top/flink");
	symlink("nope", "top/broken");
}

static int
fts_cmp(const FTSENT **a, const FTSENT **b)
{
	return strcmp((*a)->fts_name, (*b)->fts_name);
}

static void
fts_walk(int opts, int skip, int follow, int children)
{
	char *paths[2];
	FTS *fts;
	FTSENT *e;
	int rv;

	paths[0] = "top";
	paths[1] = NULL;
	errno = 0;
	fts = fts_open(paths, opts, fts_cmp);
	if (!fts) {
		r("open=NULL errno=%d", errno);
		return;
	}
	r("open=ok");
	if (children) {
		int n = 0;
		FTSENT *c;

		e = fts_read(fts);
		r(" first=%d", e ? e->fts_info : -1);
		for (c = fts_children(fts, 0); c; c = c->fts_link) {
			r(" c%d=%s:%d", n++, c->fts_name, c->fts_info);
			if (n > 12)
				break;
		}
	} else {
		while ((e = fts_read(fts)) != NULL) {
			r(" [%d]%s lvl=%d", e->fts_info, rel(e->fts_path),
			    e->fts_level);
			if (skip && e->fts_info == FTS_D &&
			    strcmp(e->fts_name, "d1") == 0)
				r(" skip=%d", fts_set(fts, e, FTS_SKIP));
			if (follow && e->fts_info == FTS_SL &&
			    strcmp(e->fts_name, "flink") == 0)
				r(" foll=%d", fts_set(fts, e, FTS_FOLLOW));
		}
	}
	r(" errno=%d", errno);
	rv = fts_close(fts);
	r(" close=%d", rv);
}

static void
mkdeep(void)
{
	char p[512] = "deep";
	int i;

	mkdir(p, 0755);
	for (i = 0; i < 30; i++) {
		char f[512];

		snprintf(f, sizeof f, "%s/f%d", p, i);
		touch(f);
		strncat(p, "/d", sizeof p - strlen(p) - 1);
		mkdir(p, 0755);
	}
}

static void
case_fts(int i)
{
	char *paths[2];

	switch (i) {
	case 0:
		mktree();
		fts_walk(FTS_PHYSICAL, 0, 0, 0);
		break;
	case 1:
		mktree();
		fts_walk(FTS_LOGICAL, 0, 0, 0);
		break;
	case 2:
		mktree();
		fts_walk(FTS_PHYSICAL | FTS_NOSTAT, 0, 0, 0);
		break;
	case 3:
		mktree();
		fts_walk(FTS_PHYSICAL, 1, 0, 0);
		break;
	case 4:
		mktree();
		fts_walk(FTS_PHYSICAL, 0, 1, 0);
		break;
	case 5:
		mktree();
		fts_walk(FTS_PHYSICAL, 0, 0, 1);
		break;
	case 6:
		mkcase();
		paths[0] = "nope";
		paths[1] = NULL;
		errno = 0;
		r("open=%d errno=%d", fts_open(paths, FTS_PHYSICAL, fts_cmp) != NULL,
		    errno);
		break;
	case 7:
		mkcase();
		paths[0] = NULL;
		errno = 0;
		r("empty=%d errno=%d",
		    fts_open(paths, FTS_PHYSICAL, fts_cmp) != NULL, errno);
		break;
	case 8: {
		FTSENT *e;
		FTS *fts;

		mktree();
		paths[0] = "top/broken";
		paths[1] = NULL;
		fts = fts_open(paths, FTS_LOGICAL, fts_cmp);
		if (!fts) {
			r("logopen=NULL errno=%d", errno);
			break;
		}
		while ((e = fts_read(fts)) != NULL)
			r(" [%d]%s", e->fts_info, rel(e->fts_path));
		r(" errno=%d", errno);
		fts_close(fts);
		break;
	}
	case 9:
		mktree();
		fts_walk(FTS_PHYSICAL | FTS_NOCHDIR, 0, 0, 0);
		break;
	case 10:
		mktree();
		fts_walk(FTS_PHYSICAL | FTS_NOSTAT, 0, 0, 1);
		break;
	case 11: {
		FTS *fts;
		FTSENT *e;
		char *paths[2];
		int n = 0, maxlvl = 0;

		mkcase();
		mkdeep();
		paths[0] = "deep";
		paths[1] = NULL;
		fts = fts_open(paths, FTS_PHYSICAL, fts_cmp);
		if (!fts) {
			r("open=NULL errno=%d", errno);
			break;
		}
		while ((e = fts_read(fts)) != NULL) {
			n++;
			if (e->fts_level > maxlvl)
				maxlvl = e->fts_level;
			if (e->fts_level <= 2)
				r(" [%d]%s lvl=%d", e->fts_info, e->fts_name,
				    e->fts_level);
		}
		r(" n=%d max=%d errno=%d", n, maxlvl, errno);
		fts_close(fts);
		break;
	}
	case 12: {
		FTS *fts;
		FTSENT *e;
		char *paths[2];
		int n = 0, nostat = 0;

		mkcase();
		mkdeep();
		paths[0] = "deep";
		paths[1] = NULL;
		fts = fts_open(paths, FTS_PHYSICAL | FTS_NOSTAT, fts_cmp);
		if (!fts) {
			r("open=NULL errno=%d", errno);
			break;
		}
		while ((e = fts_read(fts)) != NULL) {
			n++;
			if (e->fts_statp == NULL || e->fts_statp->st_size == 0)
				nostat++;
		}
		r("n=%d nostat=%d errno=%d", n, nostat, errno);
		fts_close(fts);
		break;
	}
	case 13: {
		FTS *fts;
		FTSENT *e;
		char *paths[3];
		int n = 0;

		mkcase();
		mkdeep();
		paths[0] = "deep";
		paths[1] = "deep/d";
		paths[2] = NULL;
		fts = fts_open(paths, FTS_PHYSICAL, fts_cmp);
		if (!fts) {
			r("open=NULL errno=%d", errno);
			break;
		}
		while ((e = fts_read(fts)) != NULL) {
			n++;
			if (e->fts_level == 0)
				r(" root=%s", e->fts_name);
		}
		r(" n=%d errno=%d", n, errno);
		fts_close(fts);
		break;
	}
	case 14: {
		FTS *fts;
		FTSENT *e, *c;
		char *paths[2];
		int n = 0;

		mkcase();
		mktree();
		paths[0] = "top";
		paths[1] = NULL;
		fts = fts_open(paths, FTS_PHYSICAL | FTS_SEEDOT, fts_cmp);
		if (!fts) {
			r("open=NULL errno=%d", errno);
			break;
		}
		e = fts_read(fts);
		r(" first=%d", e ? e->fts_info : -1);
		for (c = fts_children(fts, 0); c; c = c->fts_link) {
			r(" c%d=%s:%d", n++, c->fts_name, c->fts_info);
			if (n > 8)
				break;
		}
		fts_close(fts);
		break;
	}
	case 15: {
		FTS *fts;
		FTSENT *e;
		char *paths[2];
		int n = 0;

		mkcase();
		mkdir("cyc", 0755);
		touch("cyc/a");
		symlink(".", "cyc/back");
		paths[0] = "cyc";
		paths[1] = NULL;
		fts = fts_open(paths, FTS_LOGICAL, fts_cmp);
		if (!fts) {
			r("open=NULL errno=%d", errno);
			break;
		}
		while ((e = fts_read(fts)) != NULL) {
			r(" [%d]%s", e->fts_info, e->fts_name);
			if (++n > 20)
				break;
		}
		r(" n=%d errno=%d", n, errno);
		fts_close(fts);
		break;
	}
	case 16: {
		FTS *fts;
		FTSENT *e;
		char *paths[2];
		int k;

		mkcase();
		mkdir("rootd", 0755);
		symlink("rootd", "rootlink");
		paths[0] = "rootlink";
		paths[1] = NULL;
		for (k = 0; k < 2; k++) {
			int opts = FTS_PHYSICAL | (k ? FTS_COMFOLLOW : 0);

			fts = fts_open(paths, opts, fts_cmp);
			if (!fts) {
				r("open=NULL errno=%d", errno);
				continue;
			}
			e = fts_read(fts);
			r(" opts=%d first=%d", k, e ? e->fts_info : -1);
			fts_close(fts);
		}
		break;
	}
	default:
		r("nocase");
		break;
	}
}

/* ---------------- nftw ---------------- */

static char nftw_lines[64][256];
static int nftw_nlines;
static const char *nftw_stop;
static int nftw_seen_stop;
static int nftw_after_stop;

static int
nftw_cb(const char *path, const struct stat *st, int type, struct FTW *f)
{
	(void)st;
	if (nftw_seen_stop)
		nftw_after_stop++;
	if (nftw_nlines < 64)
		snprintf(nftw_lines[nftw_nlines++], 256,
		    "%d lvl=%d base=%d %s", type, f->level, f->base, path);
	if (nftw_stop && strstr(path, nftw_stop)) {
		nftw_seen_stop = 1;
		return 7;
	}
	return 0;
}

static void
nftw_run(const char *path, int flags, int nopen, const char *stop)
{
	int j, k, rc;
	char t[256];

	nftw_nlines = 0;
	nftw_stop = stop;
	nftw_seen_stop = 0;
	nftw_after_stop = 0;
	errno = 0;
	rc = nftw(path, nftw_cb, nopen, flags);
	if (stop) {
		r("rc=%d errno=%d stop_seen=%d after_stop=%d",
		    rc, errno, nftw_seen_stop, nftw_after_stop);
		return;
	}
	r("rc=%d errno=%d n=%d", rc, errno, nftw_nlines);
	for (j = 1; j < nftw_nlines; j++) {
		strcpy(t, nftw_lines[j]);
		for (k = j; k > 0 && strcmp(nftw_lines[k - 1], t) > 0; k--)
			strcpy(nftw_lines[k], nftw_lines[k - 1]);
		strcpy(nftw_lines[k], t);
	}
	for (j = 0; j < nftw_nlines; j++)
		r(" |%s", nftw_lines[j]);
}

static void
case_nftw(int i)
{
	mktree();
	switch (i) {
	case 0: nftw_run("top", 0, 10, NULL); break;
	case 1: nftw_run("top", FTW_PHYS, 10, NULL); break;
	case 2: nftw_run("top", FTW_DEPTH, 10, NULL); break;
	case 3: nftw_run("top", FTW_DEPTH | FTW_PHYS, 10, NULL); break;
	case 4: nftw_run("top", FTW_CHDIR | FTW_PHYS, 10, NULL); break;
	case 5: nftw_run("top", FTW_PHYS, 10, "top"); break;
	case 6: nftw_run("nope", FTW_PHYS, 10, NULL); break;
	case 7: nftw_run("top", FTW_PHYS, 1, NULL); break;
	case 8: nftw_run("top", FTW_MOUNT | FTW_PHYS, 10, NULL); break;
	default: r("nocase"); break;
	}
}

/* ---------------- fnmatch ---------------- */

static const struct fmcase {
	const char *pat, *str;
	int flags;
} fmcases[] = {
	{ "*", "a/b", 0 },
	{ "*", "a/b", FNM_PATHNAME },
	{ "?", "/", FNM_PATHNAME },
	{ "?", "/", 0 },
	{ "[a-z]", "q", 0 },
	{ "[!a-z]", "q", 0 },
	{ "[]]", "]", 0 },
	{ "[[:digit:]]", "7", 0 },
	{ "[[:digit:]]", "x", 0 },
	{ "\\*", "*", 0 },
	{ "\\*", "*", FNM_NOESCAPE },
	{ "*", ".foo", 0 },
	{ "*", ".foo", FNM_PERIOD },
	{ "?", ".", FNM_PERIOD },
	{ "a/*", "a/.b", FNM_PATHNAME | FNM_PERIOD },
	{ "AbC", "abc", FNM_CASEFOLD },
	{ "foo", "foo/bar", FNM_LEADING_DIR },
	{ "[", "a", 0 },
	{ "a\\", "a\\", 0 },
	{ "", "", 0 },
	{ "", "a", 0 },
	{ "a*b*c", "aXXbYYc", 0 },
	{ "a**b", "ab", FNM_PATHNAME },
	{ "[^a]", "b", 0 },
	{ "[a-]", "-", 0 },
	{ "a[/]b", "a/b", FNM_PATHNAME },
	{ "a[/]b", "a/b", 0 },
	{ "a[!b]c", "abc", 0 },
	{ "a[!b]c", "axc", 0 },
	{ "\\[ab\\]", "[ab]", 0 },
	{ "\\[ab\\]", "[ab]", FNM_NOESCAPE },
	{ "*/*", "a/b/c", FNM_PATHNAME },
	{ "[[:space:]]", "\t", 0 },
	{ "[[:space:]]", "x", 0 },
	{ "a?c", "a/c", FNM_PATHNAME },
	{ "a/*/b", "a//b", FNM_PATHNAME },
};

static void
case_fnm(int i)
{
	const struct fmcase *c = &fmcases[i];

	r("ret=%d", fnmatch(c->pat, c->str, c->flags));
}

/* ---------------- float printf rounding ---------------- */

static const struct fcase {
	double v;
	const char *fmt;
} fcases[] = {
	{ 0.1, "%.17g" },
	{ 0.1, "%.20g" },
	{ 1.0 / 3.0, "%.17g" },
	{ 0.1 + 0.2, "%.17g" },
	{ 0.5, "%.0f" },
	{ 1.5, "%.0f" },
	{ 2.5, "%.0f" },
	{ 0.25, "%.1f" },
	{ 0.35, "%.1f" },
	{ 1.005, "%.2f" },
	{ 1e23, "%.17g" },
	{ 1e-300, "%.17g" },
	{ 5e-324, "%.17g" },
	{ DBL_MAX, "%.17g" },
	{ DBL_MIN, "%.17g" },
	{ -0.0, "%g" },
	{ -0.0, "%.0f" },
	{ 1.0 / 0.0, "%f" },
	{ -1.0 / 0.0, "%f" },
	{ 0.0 / 0.0, "%f" },
	{ 1.0 / 0.0, "%+f" },
	{ 123456789.0, "%.2f" },
	{ 1e300, "%.0f" },
	{ 0.1, "%a" },
	{ 1.0, "%a" },
	{ 255.5, "%#.0f" },
	{ 0.0001, "%e" },
	{ 1e-5, "%g" },
	{ 1234567.0, "%g" },
	{ 9007199254740993.0, "%.0f" },
	{ 2.2250738585072011e-308, "%.17g" },
};

static void
case_ffmt(int i)
{
	char buf[256];
	double back;

	if (i < (int)(sizeof fcases / sizeof fcases[0])) {
		snprintf(buf, sizeof buf, fcases[i].fmt, fcases[i].v);
		r("%s=%s", fcases[i].fmt, buf);
	} else if (i == (int)(sizeof fcases / sizeof fcases[0])) {
		static const char *const strs[] = {
			"0.1", "1e999", "-1e999", "0x1.8p1", "nan",
			"1.7976931348623157e308", "4.9406564584124654e-324",
			"  +3.5xyz", "1,5",
		};
		int j;

		for (j = 0; j < (int)(sizeof strs / sizeof strs[0]); j++) {
			char *end = NULL;
			errno = 0;
			back = strtod(strs[j], &end);
			snprintf(buf, sizeof buf, "%.17g", back);
			r(" [%d]=%s errno=%d end=%s", j, buf, errno,
			    esc(end ? end : "(null)"));
		}
	} else {
		double d = strtod("0.1", NULL);

		snprintf(buf, sizeof buf, "%.17g", d);
		back = strtod(buf, NULL);
		r("roundtrip=%d", back == d);
		d = strtod("1.005", NULL);
		snprintf(buf, sizeof buf, "%.2f", d);
		r(" f005=%s", buf);
	}
}

/* ---------------- scanf %m ---------------- */

static void
case_scanfm(int i)
{
	char *p = NULL, *q = NULL;
	int ret = -1;

	switch (i) {
	case 0: ret = sscanf("hello world", "%ms", &p); break;
	case 1: ret = sscanf("abc123", "%m[a-z]", &p); break;
	case 2: ret = sscanf("x", "%mc", &p); break;
	case 3: ret = sscanf("k=v", "%m[^=]=%ms", &p, &q); break;
	case 4: ret = sscanf("", "%ms", &p); break;
	case 5: ret = sscanf("12 34", "%ms %ms", &p, &q); break;
	case 6: ret = sscanf("abc", "%m[0-9]", &p); break;
	case 7: ret = sscanf("a b", "%m[a-z]%*[ ]%m[a-z]", &p, &q); break;
	default: r("nocase"); return;
	}
	r("ret=%d p=%s", ret, p ? esc(p) : "(null)");
	if (q)
		r(" q=%s", esc(q));
	free(p);
	free(q);
}

/* ---------------- mkstemp / mkstemps / mkdtemp ---------------- */

static void
case_mktemp(int i)
{
	char t[64], t2[64];
	struct stat st;
	int fd;

	if (!mkcase()) {
		r("mkcase failed");
		return;
	}
	switch (i) {
	case 0:
		strcpy(t, "mkXXXXXX");
		fd = mkstemp(t);
		if (fd < 0 || fstat(fd, &st) != 0) {
			r("fd=%d errno=%d", fd, errno);
			break;
		}
		r("fd=%d len=%zu pre=%d mode=%o reg=%d nlink=%d",
		    fd >= 0, strlen(t), strncmp(t, "mk", 2) == 0,
		    st.st_mode & 07777, S_ISREG(st.st_mode), st.st_nlink);
		close(fd);
		break;
	case 1:
		strcpy(t, "mkXXXXXX");
		strcpy(t2, "mkXXXXXX");
		{
			int f1 = mkstemp(t), f2 = mkstemp(t2);
			r("f1=%d f2=%d diff=%d", f1 >= 0, f2 >= 0,
			    strcmp(t, t2) != 0);
			if (f1 >= 0) close(f1);
			if (f2 >= 0) close(f2);
		}
		break;
	case 2:
		strcpy(t, "preXXXXXX.suf");
		fd = mkstemps(t, 4);
		r("fd=%d suffix=%s", fd >= 0, t + strlen(t) - 4);
		if (fd >= 0) close(fd);
		break;
	case 3:
		strcpy(t, "dtXXXXXX");
		r("dir=%s", mkdtemp(t) ? "ok" : "NULL");
		if (stat(t, &st) == 0)
			r(" mode=%o isdir=%d", st.st_mode & 07777, S_ISDIR(st.st_mode));
		break;
	case 4:
		strcpy(t, "abc");
		fd = mkstemp(t);
		r("fd=%d errno=%d tmpl=%s", fd >= 0, errno, t);
		break;
	case 5:
		strcpy(t, "/no/such/dir/XXXXXX");
		fd = mkstemp(t);
		r("fd=%d errno=%d", fd, errno);
		break;
	case 6: {
		mode_t old = umask(077);

		strcpy(t, "umXXXXXX");
		fd = mkstemp(t);
		if (fd >= 0 && fstat(fd, &st) == 0)
			r("mode=%o", st.st_mode & 07777);
		umask(old);
		if (fd >= 0) close(fd);
		break;
	}
	case 7:
		strcpy(t, "moXXXXXX");
		fd = mkostemp(t, O_CLOEXEC);
		r("fd=%d cloexec=%d", fd >= 0,
		    fd >= 0 ? (fcntl(fd, F_GETFD) & FD_CLOEXEC) != 0 : -1);
		if (fd >= 0) close(fd);
		break;
	case 8:
		strcpy(t, "aoXXXXXX.suf");
		fd = mkostemps(t, 4, O_APPEND);
		r("fd=%d append=%d", fd >= 0,
		    fd >= 0 ? (fcntl(fd, F_GETFL) & O_APPEND) != 0 : -1);
		if (fd >= 0) close(fd);
		break;
	default:
		r("nocase");
		break;
	}
}

/* ---------------- ttyname_r / ptsname ---------------- */

static void
normdev(const char *in, char *out, size_t cap)
{
	size_t o = 0;

	for (; *in && o + 1 < cap; in++) {
		if (*in >= '0' && *in <= '9')
			out[o++] = '#';
		else
			out[o++] = *in;
	}
	out[o] = 0;
}

static void
case_tty(int i)
{
	char buf[256], n1[256], n2[256], n3[256];
	int m = -1, s = -1, tfd, ret;

	switch (i) {
	case 0:
		errno = 0;
		memset(buf, 0, sizeof buf);
		tfd = open("/dev/null", O_RDWR);
		ret = ttyname_r(tfd, buf, sizeof buf);
		r("ret=%d errno=%d name=%s", ret, errno, esc(buf));
		close(tfd);
		errno = 0;
		ret = ttyname_r(99, buf, sizeof buf);
		r(" bad=%d errno=%d", ret, errno);
		break;
	case 1:
		errno = 0;
		tfd = open("/dev/null", O_RDWR);
		r("name=%s errno=%d", ttyname(tfd) ? "ptr" : "NULL", errno);
		close(tfd);
		break;
	case 2:
		errno = 0;
		m = posix_openpt(O_RDWR | O_NOCTTY);
		if (m < 0) {
			r("openpt=%d errno=%d", m, errno);
			break;
		}
		r("openpt=ok grant=%d unlock=%d", grantpt(m), unlockpt(m));
		errno = 0;
		{
			const char *pn = ptsname(m);
			normdev(pn ? pn : "(null)", n1, sizeof n1);
			r(" pts=%s errno=%d", n1, errno);
		}
		memset(buf, 0, sizeof buf);
		errno = 0;
		ret = ptsname_r(m, buf, sizeof buf);
		normdev(buf, n2, sizeof n2);
		r(" pts_r=%d errno=%d name=%s", ret, errno, n2);
		errno = 0;
		ret = ptsname_r(m, buf, 4);
		r(" small=%d errno=%d", ret, errno);
		errno = 0;
		ret = ptsname_r(99, buf, sizeof buf);
		r(" bad=%d errno=%d", ret, errno);
		close(m);
		break;
	case 3:
		m = posix_openpt(O_RDWR | O_NOCTTY);
		if (m < 0) {
			r("openpt=%d errno=%d", m, errno);
			break;
		}
		grantpt(m);
		unlockpt(m);
		s = open(ptsname(m), O_RDWR | O_NOCTTY);
		r("slave=%d isatty=%d", s >= 0, s >= 0 ? isatty(s) : -1);
		if (s >= 0) {
			memset(buf, 0, sizeof buf);
			ret = ttyname_r(s, buf, sizeof buf);
			normdev(buf, n1, sizeof n1);
			r(" tty_r=%d errno=%d name=%s eq=%d", ret, errno, n1,
			    strcmp(buf, ptsname(m)) == 0);
			errno = 0;
			ret = ttyname_r(s, buf, 4);
			r(" small=%d errno=%d", ret, errno);
			close(s);
		}
		close(m);
		break;
	case 4: {
		int sm = -1, ms = -1;

		if (openpty(&ms, &sm, NULL, NULL, NULL) != 0) {
			r("openpty=-1 errno=%d", errno);
			break;
		}
		r("openpty=0 isatty=%d,%d", isatty(ms), isatty(sm));
		ttyname_r(sm, buf, sizeof buf);
		normdev(buf, n2, sizeof n2);
		normdev(ptsname(ms), n3, sizeof n3);
		r(" eq=%d name=%s", strcmp(n2, n3) == 0, n2);
		close(ms);
		close(sm);
		break;
	}
	case 5: {
		int sm = -1, ms = -1;
		struct termios t;

		if (openpty(&ms, &sm, NULL, NULL, NULL) != 0) {
			r("openpty=-1 errno=%d", errno);
			break;
		}
		errno = 0;
		ret = tcgetattr(sm, &t);
		r("get=%d errno=%d echo=%d icanon=%d icrnl=%d isig=%d opost=%d cs8=%d ispeed=%lu ospeed=%lu",
		    ret, errno, (t.c_lflag & ECHO) != 0, (t.c_lflag & ICANON) != 0,
		    (t.c_iflag & ICRNL) != 0, (t.c_lflag & ISIG) != 0,
		    (t.c_oflag & OPOST) != 0, (t.c_cflag & CSIZE) == CS8,
		    (unsigned long)cfgetispeed(&t),
		    (unsigned long)cfgetospeed(&t));
		close(ms);
		close(sm);
		break;
	}
	case 6: {
		int sm = -1, ms = -1;

		if (openpty(&ms, &sm, NULL, NULL, NULL) != 0) {
			r("openpty=-1 errno=%d", errno);
			break;
		}
		errno = 0;
		ret = ttyname_r(ms, buf, sizeof buf);
		normdev(buf, n1, sizeof n1);
		normdev(ptsname(ms), n2, sizeof n2);
		r("ret=%d errno=%d name=%s slave=%s eq=%d", ret, errno, n1, n2,
		    strcmp(n1, n2) == 0);
		close(ms);
		close(sm);
		break;
	}
	case 7:
		errno = 0;
		ret = isatty(-1);
		tfd = open("/dev/null", O_RDWR);
		r("bad=%d errno=%d null=%d", ret, errno, isatty(tfd));
		close(tfd);
		break;
	case 8: {
		int sm = -1, ms = -1;

		if (openpty(&ms, &sm, NULL, NULL, NULL) != 0) {
			r("openpty=-1 errno=%d", errno);
			break;
		}
		memset(buf, 0, sizeof buf);
		errno = 0;
		ret = ptsname_r(sm, buf, sizeof buf);
		r("ret=%d errno=%d name=%s", ret, errno, esc(buf));
		close(ms);
		close(sm);
		break;
	}
	case 9:
		r("null=%s", esc(ctermid(NULL)));
		memset(buf, 0, sizeof buf);
		r("buf=%s same=%d", esc(ctermid(buf)), ctermid(buf) == buf);
		break;
	default:
		r("nocase");
		break;
	}
}

/* ---------------- sysconf / pathconf / confstr ---------------- */

static const struct sccase {
	const char *name;
	int id;
} sccases[] = {
	{ "_SC_ARG_MAX", _SC_ARG_MAX },
	{ "_SC_CLK_TCK", _SC_CLK_TCK },
	{ "_SC_PAGESIZE", _SC_PAGESIZE },
	{ "_SC_TZNAME_MAX", _SC_TZNAME_MAX },
	{ "_SC_VERSION", _SC_VERSION },
	{ "_SC_IOV_MAX", _SC_IOV_MAX },
	{ "_SC_LOGIN_NAME_MAX", _SC_LOGIN_NAME_MAX },
	{ "_SC_HOST_NAME_MAX", _SC_HOST_NAME_MAX },
	{ "_SC_LINE_MAX", _SC_LINE_MAX },
	{ "_SC_NGROUPS_MAX", _SC_NGROUPS_MAX },
	{ "_SC_SYMLOOP_MAX", _SC_SYMLOOP_MAX },
	{ "_SC_MONOTONIC_CLOCK", _SC_MONOTONIC_CLOCK },
	{ "_SC_MQ_OPEN_MAX", _SC_MQ_OPEN_MAX },
	{ "_SC_2_VERSION", _SC_2_VERSION },
	{ "_SC_2_C_BIND", _SC_2_C_BIND },
	{ "_SC_XOPEN_VERSION", _SC_XOPEN_VERSION },
	{ "_SC_RE_DUP_MAX", _SC_RE_DUP_MAX },
	{ "_SC_COLL_WEIGHTS_MAX", _SC_COLL_WEIGHTS_MAX },
	{ "_SC_EXPR_NEST_MAX", _SC_EXPR_NEST_MAX },
	{ "_SC_BC_BASE_MAX", _SC_BC_BASE_MAX },
};

static void
pc_path(const char *path)
{
	static const struct pccase {
		const char *name;
		int id;
	} pcs[] = {
		{ "_PC_LINK_MAX", _PC_LINK_MAX },
		{ "_PC_MAX_CANON", _PC_MAX_CANON },
		{ "_PC_MAX_INPUT", _PC_MAX_INPUT },
		{ "_PC_NAME_MAX", _PC_NAME_MAX },
		{ "_PC_PATH_MAX", _PC_PATH_MAX },
		{ "_PC_PIPE_BUF", _PC_PIPE_BUF },
		{ "_PC_CHOWN_RESTRICTED", _PC_CHOWN_RESTRICTED },
		{ "_PC_NO_TRUNC", _PC_NO_TRUNC },
		{ "_PC_VDISABLE", _PC_VDISABLE },
	};
	int j;

	r("path=%s", path);
	for (j = 0; j < (int)(sizeof pcs / sizeof pcs[0]); j++) {
		long v;

		errno = 0;
		v = pathconf(path, pcs[j].id);
		r(" %s=%ld e=%d", pcs[j].name, v, errno);
	}
}

static void
case_conf(int i)
{
	int pfd[2];

	if (i < (int)(sizeof sccases / sizeof sccases[0])) {
		long v;

		if (sccases[i].id == _SC_TZNAME_MAX &&
		    access("/var/db/timezone/zoneinfo", F_OK) != 0) {
			r("SKIP no /var/db/timezone/zoneinfo");
			return;
		}
		errno = 0;
		v = sysconf(sccases[i].id);
		r("%s=%ld e=%d", sccases[i].name, v, errno);
		return;
	}
	switch (i - (int)(sizeof sccases / sizeof sccases[0])) {
	case 0:
		errno = 0;
		r("bad=%ld e=%d", sysconf((int)99999), errno);
		break;
	case 1:
		pc_path("/");
		break;
	case 2:
		pc_path("/dev/null");
		break;
	case 3:
		pc_path("/tmp");
		break;
	case 4:
		if (pipe(pfd) != 0) {
			r("pipe errno=%d", errno);
			break;
		}
		errno = 0;
		r("pipe pbuf=%ld e=%d", fpathconf(pfd[0], _PC_PIPE_BUF), errno);
		errno = 0;
		r(" pipe canon=%ld e=%d", fpathconf(pfd[0], _PC_MAX_CANON), errno);
		close(pfd[0]);
		close(pfd[1]);
		break;
	case 5:
		errno = 0;
		r("badfd=%ld e=%d", fpathconf(-1, _PC_NAME_MAX), errno);
		break;
	case 6:
		errno = 0;
		r("badid=%ld e=%d", pathconf("/", (int)99999), errno);
		break;
	case 7:
		errno = 0;
		r("cspath=%s e=%d", esc(confstr(_CS_PATH, NULL, 0) ? "(need)" : "(0)"), errno);
		{
			char cb[512];
			size_t n = confstr(_CS_PATH, cb, sizeof cb);

			r(" val=%s n=%zu", esc(cb), n);
		}
		break;
	case 8:
		errno = 0;
		r("badconf=%zu e=%d", confstr((int)99999, NULL, 0), errno);
		break;
	default:
		r("nocase");
		break;
	}
}

/* ---------------- wordexp WRDE_NOCMD ---------------- */

static void
case_wcnocmd(int i)
{
	static const struct wcase {
		const char *s;
		int flags;
	} wcases[] = {
		{ "echo $(date)", WRDE_NOCMD },
		{ "echo `date`", WRDE_NOCMD },
		{ "echo $((1+2))", WRDE_NOCMD },
		{ "a$(echo b)c", WRDE_NOCMD },
		{ "a b", WRDE_NOCMD },
		{ "$C230_UNSET", WRDE_NOCMD | WRDE_UNDEF },
		{ "\"$(date)\"", WRDE_NOCMD },
		{ "x`y`z", WRDE_NOCMD },
	};
	wordexp_t w;
	int ret;

	memset(&w, 0, sizeof w);
	ret = wordexp(wcases[i].s, &w, wcases[i].flags);
	r("ret=%d", ret);
	if (ret == 0)
		wordprint(&w);
	if (ret == 0 || ret == WRDE_APPEND)
		wordfree(&w);
}


/* ---------------- hsearch / lsearch ---------------- */

static void
case_hsearch(int i)
{
	ENTRY e, *p;

	switch (i) {
	case 0:
		r("create=%d", hcreate(8));
		e.key = "k1";
		e.data = "v1";
		p = hsearch(e, ENTER);
		r(" enter=%d", p && strcmp(p->data, "v1") == 0);
		e.key = "k1";
		e.data = "v2";
		p = hsearch(e, ENTER);
		r(" dup=%d", p && strcmp(p->data, "v1") == 0);
		e.key = "k2";
		p = hsearch(e, FIND);
		r(" find2=%d", p != NULL);
		e.key = "k1";
		p = hsearch(e, FIND);
		r(" find1=%d", p && strcmp(p->data, "v1") == 0);
		break;
	case 1:
		r("create=%d", hcreate(8));
		e.key = "x";
		e.data = NULL;
		errno = 0;
		p = hsearch(e, FIND);
		r(" find=%d errno=%d", p != NULL, errno);
		break;
	case 2:
		errno = 0;
		r("create0=%d errno=%d", hcreate(0), errno);
		break;
	default:
		r("nocase");
		break;
	}
}

static void
case_lsearch(int i)
{
	int arr[6] = { 10, 20, 30, 20, 50, 0 };
	size_t n = 5;
	int key = 20, *p;

	switch (i) {
	case 0:
		p = lfind(&key, arr, &n, sizeof arr[0], tree_cmp);
		r("find=%d idx=%d n=%zu", p != NULL, p ? (int)(p - arr) : -1, n);
		break;
	case 1:
		key = 40;
		p = lfind(&key, arr, &n, sizeof arr[0], tree_cmp);
		r("find=%d n=%zu", p != NULL, n);
		break;
	case 2:
		key = 42;
		p = lsearch(&key, arr, &n, sizeof arr[0], tree_cmp);
		r("add=%d n=%zu last=%d", p != NULL, n, arr[n - 1]);
		break;
	default:
		r("nocase");
		break;
	}
}

/* ---------------- wordexp general ---------------- */

static void
case_wexp2(int i)
{
	static const struct w2case {
		const char *s, *ifs;
		int flags, offs;
	} w2[] = {
		{ "a:b", ":", 0, 0 },
		{ "'' x", NULL, 0, 0 },
		{ "a'b", NULL, 0, 0 },
		{ "a\\", NULL, 0, 0 },
		{ "'`x`'", NULL, WRDE_NOCMD, 0 },
		{ "~", NULL, WRDE_NOCMD, 0 },
		{ "${C230A}x", NULL, 0, 0 },
		{ "${C230UNSET:-def}", NULL, 0, 0 },
		{ "", NULL, 0, 0 },
		{ "a b", NULL, WRDE_DOOFFS, 3 },
	};
	wordexp_t w;
	int ret;

	if (i >= (int)(sizeof w2 / sizeof w2[0])) {
		r("nocase");
		return;
	}
	setenv("C230A", "v v", 1);
	if (w2[i].ifs)
		setenv("IFS", w2[i].ifs, 1);
	else
		unsetenv("IFS");
	memset(&w, 0, sizeof w);
	w.we_offs = w2[i].offs;
	ret = wordexp(w2[i].s, &w, w2[i].flags);
	r("ret=%d", ret);
	if (ret == 0)
		wordprint(&w);
	if (ret == 0 || ret == WRDE_APPEND)
		wordfree(&w);
	unsetenv("IFS");
}

/* ---------------- C230: locale ---------------- */

static const char *
or_null(const char *s)
{
	return s ? s : "(null)";
}

static long
szr(size_t n)
{
	return n == (size_t)-1 ? -1 : n == (size_t)-2 ? -2 :
	    n == (size_t)-3 ? -3 : (long)n;
}

static void
case_locale(int i)
{
	static const char *const names[] = { "C", "POSIX", "en_US.UTF-8", "xx_YY.INVALID" };
	struct lconv *lc;
	char *s;

	if (i < (int)(sizeof names / sizeof names[0])) {
		s = setlocale(LC_ALL, names[i]);
		r("set(%s)=%s; ", names[i], esc(or_null(s)));
		setlocale(LC_ALL, "C");
		return;
	}
	lc = localeconv();
	switch (i - 4) {
	case 0:
		r("query=%s", esc(or_null(setlocale(LC_ALL, NULL))));
		break;
	case 1:
		unsetenv("LANG");
		r("empty=%s", esc(or_null(setlocale(LC_ALL, ""))));
		setlocale(LC_ALL, "C");
		break;
	case 2:
		r("badlc=%s", esc(or_null(setlocale((int)99999, "C"))));
		break;
	case 3:
		r("dp=%s ts=%s grp=%s", esc(lc->decimal_point),
		    esc(lc->thousands_sep), esc(lc->grouping));
		break;
	case 4:
		r("ic=%s cs=%s mdp=%s mts=%s mgrp=%s", esc(lc->int_curr_symbol),
		    esc(lc->currency_symbol), esc(lc->mon_decimal_point),
		    esc(lc->mon_thousands_sep), esc(lc->mon_grouping));
		break;
	case 5:
		r("fd=%d ifd=%d pcs=%d pss=%d ncs=%d nss=%d psp=%d nsp=%d",
		    lc->frac_digits, lc->int_frac_digits, lc->p_cs_precedes,
		    lc->p_sep_by_space, lc->n_cs_precedes, lc->n_sep_by_space,
		    lc->p_sign_posn, lc->n_sign_posn);
		break;
	case 6:
		r("ps=%s ns=%s ips=%d ins=%d", esc(lc->positive_sign),
		    esc(lc->negative_sign), lc->int_p_sign_posn,
		    lc->int_n_sign_posn);
		break;
	case 7:
		r("codeset=%s", esc(or_null(nl_langinfo(CODESET))));
		break;
	case 8:
		r("radix=%s thousep=%s crncy=%s", esc(or_null(nl_langinfo(RADIXCHAR))),
		    esc(or_null(nl_langinfo(THOUSEP))), esc(or_null(nl_langinfo(CRNCYSTR))));
		break;
	case 9:
		r("yes=%s no=%s", esc(or_null(nl_langinfo(YESEXPR))),
		    esc(or_null(nl_langinfo(NOEXPR))));
		break;
	case 10:
		r("dtfmt=%s", esc(or_null(nl_langinfo(D_T_FMT))));
		break;
	case 11:
		r("dfmt=%s tfmt=%s", esc(or_null(nl_langinfo(D_FMT))),
		    esc(or_null(nl_langinfo(T_FMT))));
		break;
	case 12:
		r("am=%s pm=%s", esc(or_null(nl_langinfo(AM_STR))),
		    esc(or_null(nl_langinfo(PM_STR))));
		break;
	case 13:
		r("day1=%s abday1=%s mon1=%s abmon1=%s", esc(or_null(nl_langinfo(DAY_1))),
		    esc(or_null(nl_langinfo(ABDAY_1))), esc(or_null(nl_langinfo(MON_1))),
		    esc(or_null(nl_langinfo(ABMON_1))));
		break;
	case 14: {
		locale_t l = newlocale(LC_ALL_MASK, "C", NULL);

		r("new=%d; ", l != NULL);
		if (l)
			freelocale(l);
		break;
	}
	case 15: {
		locale_t l = newlocale(LC_ALL_MASK, "C", NULL);
		locale_t d = l ? duplocale(l) : NULL;
		locale_t old = d ? uselocale(d) : NULL;

		r("dup=%d use=%d dp=%s back=%d; ", d != NULL, old != NULL,
		    esc(localeconv()->decimal_point), d && uselocale(old) != NULL);
		if (d)
			freelocale(d);
		if (l)
			freelocale(l);
		break;
	}
	case 16: {
		locale_t l = newlocale(LC_ALL_MASK, "C", NULL);
		locale_t old = l ? uselocale(l) : NULL;

		r("use=%d back=%d; ", old != NULL, l && uselocale(old) != NULL);
		if (l)
			freelocale(l);
		break;
	}
	case 17: {
		locale_t l = newlocale(LC_ALL_MASK, "xx_YY.INVALID", NULL);

		r("badnew=%d; ", l != NULL);
		if (l)
			freelocale(l);
		break;
	}
	case 18:
		r("coll=%d/%d/%d", strcoll("a", "b") < 0, strcoll("b", "a") > 0,
		    strcoll("x", "x") == 0);
		break;
	case 19: {
		char xf[64];

		r("xfrm n=%zu s=%s", strxfrm(xf, "hello", sizeof xf), esc(xf));
		break;
	}
	case 20: {
		char xf[4] = "???";

		r("xfrm tiny n=%zu s=%s", strxfrm(xf, "hello", sizeof xf), esc(xf));
		break;
	}
	case 21: {
		char *u = setlocale(LC_COLLATE, "en_US.UTF-8");

		if (!u) {
			r("SKIP no en_US.UTF-8");
			break;
		}
		r("u8 coll=%d/%d/%d", strcoll("apple", "banana") < 0,
		    strcoll("a", "a") == 0, strcoll("abc", "abcd") < 0);
		setlocale(LC_COLLATE, "C");
		break;
	}
	default:
		r("nocase");
		break;
	}
}

/* ---------------- C230: printf corners ---------------- */

static void
case_pf(int i)
{
	char pb[256];
	int pn;

#define P(tag, ...) do { \
	errno = 0; \
	pn = snprintf(pb, sizeof pb, __VA_ARGS__); \
	r("%s=[%s] n=%d e=%d; ", tag, \
	    escb(pb, pn < 0 ? 0 : ((size_t)pn < sizeof pb ? (size_t)pn : sizeof pb - 1)), \
	    pn, errno); \
} while (0)

	switch (i) {
	case 0: P("a1", "%a", 1.0); break;
	case 1: P("a05", "%a", 0.5); break;
	case 2: P("a3", "%a", 1.0 / 3.0); break;
	case 3: P("an0", "%a", -0.0); break;
	case 4: P("A", "%A", 1.5); break;
	case 5: P("adbl", "%a", DBL_MIN); break;
	case 6: P("amax", "%a", DBL_MAX); break;
	case 7: P("e0", "%.0e", 12345.678); break;
	case 8: P("e6", "%.6e", 0.1); break;
	case 9: P("e17", "%.17e", 0.1); break;
	case 10: P("E", "%.3E", 1e300); break;
	case 11: P("g0", "%.0g", 0.0001); break;
	case 12: P("g1", "%.1g", 9.99); break;
	case 13: P("g6", "%g", 1e-300); break;
	case 14: P("G", "%.10G", 123456789.0); break;
	case 15: P("f05", "%.0f", 0.5); break;
	case 16: P("f15", "%.0f", 1.5); break;
	case 17: P("f25", "%.0f", 2.5); break;
	case 18: P("f35", "%.0f", 3.5); break;
	case 19: P("fneg", "%.1f", -0.05); break;
	case 20: P("hasho", "%#o", 0); break;
	case 21: P("hashx", "%#x", 0); break;
	case 22: P("hashX", "%#X", 255); break;
	case 23: P("plus", "%+d", 5); break;
	case 24: P("space", "% d", 5); break;
	case 25: P("zeros", "%05d", -42); break;
	case 26: P("left", "[%-5d]", 42); break;
	case 27: P("pluszero", "%+05d", 42); break;
	case 28: P("starn", "%*.*d", -6, 3, 7); break;
	case 29: P("starnegp", "%*.*d", 6, -3, 7); break;
	case 30: P("c0", "%c", 0); break;
	case 31: P("cA", "%3c", 'A'); break;
	case 32: P("sprec", "%.3s", "abcdef"); break;
	case 33: P("sprec0", "%.0s", "abcdef"); break;
	case 34: P("pnull", "%p", (void *)NULL); break;
	case 35: P("hhd", "%hhd", 300); break;
	case 36: P("hd", "%hd", 70000); break;
	case 37: P("ld", "%ld", (long)-1); break;
	case 38: P("lld", "%lld", (long long)-1); break;
	case 39: P("jd", "%jd", (intmax_t)-1); break;
	case 40: P("zd", "%zd", (ssize_t)-1); break;
	case 41: P("td", "%td", (ptrdiff_t)-1); break;
	case 42: P("u", "%u", -1); break;
	case 43: P("x", "%x", -1); break;
	case 44: P("La", "%La", (long double)1.0); break;
	case 45: P("Le", "%.3Le", (long double)1.0 / 3.0); break;
	case 46: P("Lg", "%.10Lg", (long double)1e300); break;
	case 47: P("m0", "%m"); break;
	case 48: {
		int k = -1;

		errno = 0;
		pn = snprintf(pb, sizeof pb, "ab%ncd", &k);
		r("pctn=[%s] n=%d k=%d e=%d; ", esc(pb), pn, k, errno);
		break;
	}
	case 49: {
		errno = 0;
		pn = snprintf(pb, sizeof pb, "%lc", (wint_t)0xe9);
		r("lcHi n=%d e=%d out=[%s]; ", pn, errno,
		    escb(pb, pn < 0 ? 0 : (size_t)pn));
		break;
	}
	case 50: {
		errno = 0;
		pn = snprintf(pb, sizeof pb, "%ls", L"\x00e9");
		r("lsHi n=%d e=%d out=[%s]; ", pn, errno,
		    escb(pb, pn < 0 ? 0 : (size_t)pn));
		break;
	}
	case 51: {
		char tb[5];

		errno = 0;
		pn = snprintf(tb, sizeof tb, "%s", "abcdef");
		r("trunc n=%d e=%d out=[%s]; ", pn, errno, esc(tb));
		break;
	}
	case 52:
		errno = 0;
		pn = snprintf(NULL, 0, "%d", 123456);
		r("nullbuf n=%d e=%d; ", pn, errno);
		break;
	case 53: P("pct", "100%%"); break;
	case 54: P("pctflags", "%05d%%", 42); break;
	case 55: {
		errno = EACCES;
		pn = snprintf(pb, sizeof pb, "%m");
		r("macc=[%s] n=%d e=%d; ", esc(pb), pn, errno);
		break;
	}
	default: r("nocase"); break;
	}
#undef P
}

/* ---------------- C230: scanf corners ---------------- */

static void
case_sc2(int i)
{
	int v = -1, n = -1, k = -1;
	unsigned u = 0;
	double d = -1;
	float f = -1;
	char c1 = '?', c2 = '?';
	char cb[16];
	wchar_t wc = 0, ws[8];

	memset(cb, 0, sizeof cb);
	switch (i) {
	case 0:
		errno = 0;
		n = sscanf("0x10", "%i%n", &v, &k);
		r("i_hex n=%d v=%d k=%d e=%d", n, v, k, errno);
		break;
	case 1:
		n = sscanf("010", "%i", &v);
		r("i_oct n=%d v=%d", n, v);
		break;
	case 2:
		n = sscanf("-1", "%u", &u);
		r("u_neg n=%d v=%u", n, u);
		break;
	case 3:
		n = sscanf("ffffffff", "%x", &u);
		r("x n=%d v=%u", n, u);
		break;
	case 4:
		n = sscanf("777", "%o", &u);
		r("o n=%d v=%u", n, u);
		break;
	case 5:
		n = sscanf("0x1.8p1", "%la", &d);
		r("a n=%d v=%.17g", n, d);
		break;
	case 6:
		n = sscanf("1.25e2", "%lf", &d);
		r("lf n=%d v=%.17g", n, d);
		break;
	case 7:
		n = sscanf("3.5", "%f", &f);
		r("f n=%d v=%.9g", n, f);
		break;
	case 8:
		n = sscanf("xyz", "%c%c", &c1, &c2);
		r("c n=%d a=%c b=%c", n, c1, c2);
		break;
	case 9:
		memset(cb, '?', sizeof cb);
		n = sscanf("abcdef", "%3c", cb);
		r("c3 n=%d b=%.3s", n, cb);
		break;
	case 10:
		n = sscanf("hello world", "%[a-z]", cb);
		r("scan n=%d v=%s", n, cb);
		break;
	case 11:
		n = sscanf("abc123", "%[^0-9]", cb);
		r("scanne n=%d v=%s", n, cb);
		break;
	case 12:
		n = sscanf("]ab", "%[]a]", cb);
		r("scanbr n=%d v=%s", n, cb);
		break;
	case 13:
		n = sscanf("abc", "%*s%n", &k);
		r("supp n=%d k=%d", n, k);
		break;
	case 14:
		n = sscanf("abc", "%d", &v);
		r("fail n=%d v=%d", n, v);
		break;
	case 15:
		n = sscanf("", "%d", &v);
		r("eof n=%d", n);
		break;
	case 16:
		n = sscanf("  42", " %d", &v);
		r("ws n=%d v=%d", n, v);
		break;
	case 17:
		n = sscanf("12345", "%3d%c", &v, &c1);
		r("width n=%d v=%d c=%c", n, v, c1);
		break;
	case 18: {
		long long ll = 0;

		n = sscanf("-9223372036854775808", "%lld", &ll);
		r("lld n=%d v=%lld", n, ll);
		break;
	}
	case 19: {
		short sh = 0;

		n = sscanf("70000", "%hd", &sh);
		r("hd n=%d v=%d", n, sh);
		break;
	}
	case 20: {
		signed char sc = 0;

		n = sscanf("300", "%hhd", &sc);
		r("hhd n=%d v=%d", n, sc);
		break;
	}
	case 21:
		n = sscanf("12abc", "%d", &v);
		r("stop n=%d v=%d", n, v);
		break;
	case 22: {
		void *p = NULL;

		n = sscanf("0x1234", "%p", &p);
		r("p n=%d v=%lu", n, (unsigned long)p);
		break;
	}
	case 23:
		n = sscanf("x", "%%");
		r("pct n=%d", n);
		break;
	case 24:
		n = sscanf("A", "%lc", &wc);
		r("wlc n=%d wc=%lx", n, (unsigned long)wc);
		break;
	case 25:
		memset(ws, 0, sizeof ws);
		n = sscanf("abc", "%ls", ws);
		r("wls n=%d w0=%lx w1=%lx", n, (unsigned long)ws[0],
		    (unsigned long)ws[1]);
		break;
	case 26:
		n = sscanf("abcdef", "%3s%n", cb, &k);
		r("s3 n=%d v=%s k=%d", n, cb, k);
		break;
	case 27:
		n = sscanf("0b101", "%i", &v);
		r("ib n=%d v=%d", n, v);
		break;
	case 28: {
		unsigned long long ull = 0;

		n = sscanf("0xffffffffffffffff", "%llx", &ull);
		r("llx n=%d v=%llx", n, ull);
		break;
	}
	case 29:
		n = sscanf("inf", "%f", &f);
		r("inf n=%d v=%g", n, f);
		break;
	case 30:
		n = sscanf("nan", "%f", &f);
		r("nan n=%d isnan=%d", n, isnan(f));
		break;
	default:
		r("nocase");
		break;
	}
}

/* ---------------- C230: string / search edge cases ---------------- */

static int
si_cmp(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return (x > y) - (x < y);
}

static void
case_str(int i)
{
	char b[32];
	int j;

	switch (i) {
	case 0:
		memset(b, 'x', sizeof b);
		r("lcpy n=%zu b=%s", strlcpy(b, "hello", 4), b);
		break;
	case 1:
		memset(b, 'x', sizeof b);
		b[0] = 0;
		r("lcat n=%zu b=%s", strlcat(b, "hello", 4), b);
		break;
	case 2:
		memset(b, 'x', sizeof b);
		r("lcpy0 n=%zu b0=%02x", strlcpy(b, "hi", 0), (unsigned char)b[0]);
		break;
	case 3: {
		char t[4] = "abc";

		r("lcatfit n=%zu t=%s", strlcat(t, "def", sizeof t), t);
		break;
	}
	case 4: {
		char t[5] = "abcd";

		r("nlen n=%zu", strnlen(t, 5));
		break;
	}
	case 5: {
		char t[3] = "abc";

		r("nlenmax n=%zu", strnlen(t, 3));
		break;
	}
	case 6: {
		char t[8];
		char *e;

		memset(t, 'q', sizeof t);
		e = stpncpy(t, "ab", 5);
		r("stpncpy d=%td bytes=", e - t);
		for (j = 0; j < 5; j++)
			r("%02x", (unsigned char)t[j]);
		break;
	}
	case 7: {
		char t[8] = "abcdef";
		char src[4] = "XYZW";

		r("memccpy p=%d t=%s", memccpy(t, src, 'c', 4) != NULL, t);
		break;
	}
	case 8: {
		char t[8] = "abcdef";
		char src[4] = "XYZW";
		void *p = memccpy(t, src, 'Z', 4);

		r("memccpy2 p=%td t=%s", p ? (char *)p - t : -1, t);
		break;
	}
	case 9: {
		const char *h = "abcabc";
		const char *p = memmem(h, 6, "cab", 3);

		r("memmem p=%td", p ? p - h : -1);
		break;
	}
	case 10: {
		const char *h = "aaaa";
		const char *p = memmem(h, 4, "aa", 2);

		r("memmem2 p=%td", p ? p - h : -1);
		break;
	}
	case 11: {
		char t[] = "a,,b";
		char *s = t, *tok;
		int n = 0;

		while ((tok = strsep(&s, ",")) != NULL && n < 4) {
			r("[%s]", tok);
			n++;
		}
		r(" end=%d", s == NULL);
		break;
	}
	case 12: {
		char t[] = "  a b ";
		char *save = NULL;
		char *tok = strtok_r(t, " ", &save);
		int n = 0;

		while (tok && n < 3) {
			r("[%s]", tok);
			tok = strtok_r(NULL, " ", &save);
			n++;
		}
		break;
	}
	case 13:
		r("case=%d/%d/%d", strcasecmp("AbC", "abc"),
		    strncasecmp("AbCd", "abcX", 3), strcasecmp("a", "B") < 0);
		break;
	case 14: {
		char *p = strdup("dup");

		r("dup=%s", p ? p : "(null)");
		free(p);
		break;
	}
	case 15: {
		char *p = strndup("abcdef", 3);

		r("ndup=%s", p ? p : "(null)");
		free(p);
		break;
	}
	case 16: {
		char t[] = "a,b;c";
		char *p = strpbrk(t, ",;");

		r("pbrk=%td", p - t);
		break;
	}
	case 17: {
		char t[] = "aabbcc";

		r("spn=%zu cspn=%zu", strspn(t, "ab"), strcspn(t, "c"));
		break;
	}
	case 18: {
		char t[] = "aaa";

		r("emptyspn=%zu emptycspn=%zu", strspn(t, ""), strcspn(t, ""));
		break;
	}
	case 19: {
		int keys[] = { 1, 3, 5, 9 };
		int key = 9;
		int *p = bsearch(&key, keys, 4, sizeof keys[0], si_cmp);

		r("bsearch=%td", p ? p - keys : -1);
		break;
	}
	case 20: {
		int keys[] = { 1, 3, 5, 9 };
		int key = 4;

		r("bsearch2=%d", bsearch(&key, keys, 4, sizeof keys[0], si_cmp) != NULL);
		break;
	}
	case 21: {
		int a[] = { 5, 1, 9, 3, 7 };
		int ret = mergesort(a, 5, sizeof a[0], si_cmp);

		r("msort ret=%d", ret);
		for (j = 0; j < 5; j++)
			r(" %d", a[j]);
		break;
	}
	case 22: {
		int a[] = { 5, 1, 9, 3, 7 };
		int ret = heapsort(a, 5, sizeof a[0], si_cmp);

		r("hsort ret=%d", ret);
		for (j = 0; j < 5; j++)
			r(" %d", a[j]);
		break;
	}
	case 23:
		strmode(0755, b);
		r("mode755=%s", b);
		break;
	case 24:
		strmode(0100644, b);
		r("mode644=%s", b);
		break;
	case 25:
		strmode(0040755, b);
		r("modedir=%s", b);
		break;
	case 26:
		strmode(0120777, b);
		r("modelink=%s", b);
		break;
	case 27:
		strmode(0177777, b);
		r("modeall=%s", b);
		break;
	case 28:
		r("sig=%s", esc(strsignal(SIGSEGV)));
		break;
	case 29:
		r("sigbad=%s", esc(strsignal(9999)));
		break;
	case 30:
		r("sigterm=%s", esc(strsignal(SIGTERM)));
		break;
	case 31: {
		char t[32] = "x";
		int e = strerror_r(EPERM, t, sizeof t);

		r("errr ret=%d t=%s", e, esc(t));
		break;
	}
	case 32: {
		char t[32] = "x";
		int e = strerror_r(EPERM, t, 4);

		r("errr tiny ret=%d t=%s", e, esc(t));
		break;
	}
	case 33: {
		char t[32] = "x";
		int e = strerror_r(9999, t, sizeof t);

		r("errr bad ret=%d t=%s", e, esc(t));
		break;
	}
	case 34: {
		char t1[] = "/a/b/";
		char t2[] = "/a/b/";
		char *bn = basename(t1);
		char *dn = dirname(t2);

		r("base=%s dir=%s", esc(bn), esc(dn));
		break;
	}
	case 35: {
		char t1[] = "//";
		char t2[] = "//";
		char *bn = basename(t1);
		char *dn = dirname(t2);

		r("base2=%s dir2=%s", esc(bn), esc(dn));
		break;
	}
	case 36: {
		char t1[] = "";
		char t2[] = "";
		char *bn = basename(t1);
		char *dn = dirname(t2);

		r("base3=%s dir3=%s", esc(bn), esc(dn));
		break;
	}
	case 37: {
		char t1[] = "/";
		char t2[] = "/";
		char *bn = basename(t1);
		char *dn = dirname(t2);

		r("base4=%s dir4=%s", esc(bn), esc(dn));
		break;
	}
	case 38: {
		char t1[] = "a/b/";
		char t2[] = "a/b/";
		char *bn = basename(t1);
		char *dn = dirname(t2);

		r("base5=%s dir5=%s", esc(bn), esc(dn));
		break;
	}
	case 39: {
		errno = 0;
		r("num=%lld e=%d", strtonum("123", 0, 1000, NULL), errno);
		break;
	}
	case 40: {
		const char *why = NULL;
		long long v = strtonum("99999999999999999999", 0, 100, &why);

		r("num2=%lld why=%s", v, why ? why : "(null)");
		break;
	}
	case 41: {
		const char *why = NULL;
		long long v = strtonum("abc", 0, 100, &why);

		r("num3=%lld why=%s", v, why ? why : "(null)");
		break;
	}
	case 42: {
		const char *why = NULL;
		long long v = strtonum("-7", 0, 100, &why);

		r("num4=%lld why=%s", v, why ? why : "(null)");
		break;
	}
	case 43: {
		const char *why = NULL;
		long long v = strtonum("-7", -10, -1, &why);

		r("num5=%lld why=%s", v, why ? why : "(null)");
		break;
	}
	default:
		r("nocase");
		break;
	}
}

/* ---------------- C230: glob extra flags ---------------- */

static void
case_glob2(int i)
{
	glob_t g;
	int rc = 0, j;

	memset(&g, 0, sizeof g);
	if (i <= 12) {
		if (!mkcase())
			return;
		touch("a.txt");
		touch("b.txt");
		touch(".hidden");
		touch("x y.txt");
		touch("[weird]");
		touch("a*");
		mkdir("sub", 0755);
		touch("sub/c.txt");
	}
	switch (i) {
	case 0:
		rc = glob("*.txt", 0, NULL, &g);
		r("txt rc=%d n=%zu", rc, g.gl_pathc);
		for (j = 0; j < (int)g.gl_pathc && j < 4; j++)
			r(" [%s]", rel(g.gl_pathv[j]));
		break;
	case 1:
		rc = glob("nomatch*", GLOB_NOCHECK, NULL, &g);
		r("nocheck rc=%d n=%zu [%s]", rc, g.gl_pathc,
		    g.gl_pathc ? rel(g.gl_pathv[0]) : "");
		break;
	case 2:
		rc = glob("nomatch*", 0, NULL, &g);
		r("nomatch rc=%d n=%zu", rc, g.gl_pathc);
		break;
	case 3:
		rc = glob("s*", GLOB_MARK, NULL, &g);
		r("mark rc=%d n=%zu [%s]", rc, g.gl_pathc,
		    g.gl_pathc ? rel(g.gl_pathv[0]) : "");
		break;
	case 4:
		rc = glob("a*", 0, NULL, &g);
		rc = glob("b*", GLOB_APPEND, NULL, &g);
		r("append rc=%d n=%zu [%s][%s]", rc, g.gl_pathc,
		    g.gl_pathc > 0 ? rel(g.gl_pathv[0]) : "",
		    g.gl_pathc > 1 ? rel(g.gl_pathv[1]) : "");
		break;
	case 5:
		g.gl_offs = 2;
		rc = glob("a.txt", GLOB_DOOFFS, NULL, &g);
		r("dooffs rc=%d n=%zu p0=%d p2=%s", rc, g.gl_pathc,
		    g.gl_pathv[0] == NULL, g.gl_pathv[2] ? rel(g.gl_pathv[2]) : "");
		break;
	case 6:
		rc = glob("a\\*", 0, NULL, &g);
		r("esc rc=%d n=%zu [%s]", rc, g.gl_pathc,
		    g.gl_pathc ? rel(g.gl_pathv[0]) : "");
		break;
	case 7:
		rc = glob("a\\*", GLOB_NOESCAPE, NULL, &g);
		r("noesc rc=%d n=%zu", rc, g.gl_pathc);
		for (j = 0; j < (int)g.gl_pathc && j < 4; j++)
			r(" [%s]", rel(g.gl_pathv[j]));
		break;
	case 8:
		rc = glob("{a,b}.txt", GLOB_BRACE, NULL, &g);
		r("brace rc=%d n=%zu", rc, g.gl_pathc);
		for (j = 0; j < (int)g.gl_pathc && j < 4; j++)
			r(" [%s]", rel(g.gl_pathv[j]));
		break;
	case 9:
		rc = glob("*", GLOB_NOSORT, NULL, &g);
		r("nosort rc=%d n=%zu", rc, g.gl_pathc);
		break;
	case 10:
		rc = glob("~", GLOB_TILDE | GLOB_NOCHECK, NULL, &g);
		r("tilde rc=%d n=%zu [%s]", rc, g.gl_pathc,
		    g.gl_pathc ? g.gl_pathv[0] : "");
		break;
	case 11:
		rc = glob("nomagic", GLOB_NOMAGIC, NULL, &g);
		r("nomagic rc=%d n=%zu [%s]", rc, g.gl_pathc,
		    g.gl_pathc ? rel(g.gl_pathv[0]) : "");
		break;
	case 12:
		rc = glob("*.txt", 0, NULL, &g);
		r("magchar rc=%d mag=%d", rc, (g.gl_flags & GLOB_MAGCHAR) != 0);
		break;
	}
	globfree(&g);
}

/* ---------------- C230: wordexp flags ---------------- */

static void
case_wexp3(int i)
{
	wordexp_t w;
	int rc = -1, rc2 = -1;

	memset(&w, 0, sizeof w);
	setenv("C230V", "one two", 1);
	unsetenv("C230U");
	switch (i) {
	case 0:
		rc = wordexp("$C230V", &w, 0);
		r("v rc=%d n=%zu [%s][%s]", rc, w.we_wordc,
		    w.we_wordc > 0 ? w.we_wordv[0] : "",
		    w.we_wordc > 1 ? w.we_wordv[1] : "");
		break;
	case 1:
		rc = wordexp("$C230U", &w, WRDE_UNDEF);
		r("undef rc=%d n=%zu", rc, w.we_wordc);
		break;
	case 2:
		w.we_offs = 2;
		rc = wordexp("a b", &w, WRDE_DOOFFS);
		r("dooffs rc=%d n=%zu p2=%s", rc, w.we_wordc,
		    rc == 0 && w.we_wordv[2] ? w.we_wordv[2] : "");
		break;
	case 3:
		rc = wordexp("a", &w, 0);
		rc2 = wordexp("b c", &w, WRDE_APPEND);
		r("append rc=%d rc2=%d n=%zu [%s][%s][%s]", rc, rc2, w.we_wordc,
		    w.we_wordc > 0 ? w.we_wordv[0] : "",
		    w.we_wordc > 1 ? w.we_wordv[1] : "",
		    w.we_wordc > 2 ? w.we_wordv[2] : "");
		break;
	case 4:
		rc = wordexp("a", &w, 0);
		rc2 = wordexp("b", &w, WRDE_REUSE);
		r("reuse rc=%d rc2=%d n=%zu [%s]", rc, rc2, w.we_wordc,
		    w.we_wordc > 0 ? w.we_wordv[0] : "");
		break;
	case 5:
		rc = wordexp("'", &w, 0);
		r("syntax rc=%d", rc);
		break;
	case 6:
		rc = wordexp("a|b", &w, 0);
		r("badchar rc=%d", rc);
		break;
	case 7:
		rc = wordexp("$(echo hi)", &w, WRDE_NOCMD);
		r("cmdsub rc=%d", rc);
		break;
	case 8:
		setenv("HOME", "/c190home", 1);
		rc = wordexp("~/x", &w, 0);
		r("tilde rc=%d p=%s", rc, rc == 0 && w.we_wordc > 0 ? w.we_wordv[0] : "");
		break;
	case 9:
		rc = wordexp("${C230V:-def}", &w, 0);
		r("dflt rc=%d n=%zu [%s][%s]", rc, w.we_wordc,
		    w.we_wordc > 0 ? w.we_wordv[0] : "",
		    w.we_wordc > 1 ? w.we_wordv[1] : "");
		break;
	case 10:
		rc = wordexp("a\tb  c", &w, 0);
		r("split rc=%d n=%zu [%s][%s][%s]", rc, w.we_wordc,
		    w.we_wordc > 0 ? w.we_wordv[0] : "",
		    w.we_wordc > 1 ? w.we_wordv[1] : "",
		    w.we_wordc > 2 ? w.we_wordv[2] : "");
		break;
	case 11:
		rc = wordexp("\"a b\" c", &w, 0);
		r("quote rc=%d n=%zu [%s][%s]", rc, w.we_wordc,
		    w.we_wordc > 0 ? w.we_wordv[0] : "",
		    w.we_wordc > 1 ? w.we_wordv[1] : "");
		break;
	}
	if (rc == 0)
		wordfree(&w);
}

/* ---------------- C230: iconv error paths ---------------- */

static void
case_iconv2(int i)
{
	iconv_t cd;
	char out[128], *ip, *op;
	size_t il, ol, ret;
	int e;

	memset(out, 0, sizeof out);
	op = out;
	ol = sizeof out - 1;
	switch (i) {
	case 0: cd = iconv_open("UTF-8", "UTF-8"); ip = (char *)"a\xc3"; il = 2; break;
	case 1: cd = iconv_open("UTF-8", "UTF-8"); ip = (char *)"a\xff"; il = 2; break;
	case 2: cd = iconv_open("UTF-8", "UTF-8"); ip = (char *)"abcd"; il = 4; ol = 2; break;
	case 3: cd = iconv_open("UTF-16", "UTF-8"); ip = (char *)"A"; il = 1; break;
	case 4: cd = iconv_open("UTF-32", "UTF-8"); ip = (char *)"A"; il = 1; break;
	case 5: cd = iconv_open("UCS-2LE", "UTF-8"); ip = (char *)"A\xc3\xa9"; il = 3; break;
	case 6: cd = iconv_open("UCS-2BE", "UTF-8"); ip = (char *)"A\xc3\xa9"; il = 3; break;
	case 7: cd = iconv_open("ISO-2022-JP", "UTF-8"); ip = (char *)"\xe3\x81\x82"; il = 3; break;
	case 8: cd = iconv_open("MACINTOSH", "UTF-8"); ip = (char *)"\xc3\xa9"; il = 2; break;
	case 9: cd = iconv_open("SHIFT_JIS", "UTF-8"); ip = (char *)"\xe3\x81\x82"; il = 3; break;
	case 10: cd = iconv_open("UTF-8", "UTF-16LE"); ip = (char *)"\x00\xd8"; il = 2; break;
	case 11: cd = iconv_open("NO-SUCH", "UTF-8"); ip = (char *)"a"; il = 1; break;
	case 12: cd = iconv_open("UTF-8", "UTF-8"); ip = (char *)"abc"; il = 3; break;
	case 13: cd = iconv_open("UTF-8", "UTF-8"); ip = (char *)"hi"; il = 2; break;
	default: cd = iconv_open("UTF-8", "UTF-8"); ip = (char *)"abc"; il = 3; break;
	}
	if (cd == (iconv_t)-1) {
		r("open_errno=%d", errno);
		return;
	}
	errno = 0;
	ret = iconv(cd, &ip, &il, &op, &ol);
	e = errno;
	r("ret=%lld il=%zu e=%d out=", (long long)(ssize_t)ret, il, e);
	r("%s", escb(out, (size_t)(op - out)));
	if (i == 7) {
		op = out;
		ol = sizeof out - 1;
		errno = 0;
		ret = iconv(cd, NULL, NULL, &op, &ol);
		r(" flush=%lld e=%d out=%s", (long long)(ssize_t)ret, errno,
		    escb(out, (size_t)(op - out)));
	} else if (i == 12) {
		errno = 0;
		ret = iconv(cd, NULL, NULL, NULL, NULL);
		r(" reset=%lld e=%d", (long long)(ssize_t)ret, errno);
	} else if (i == 13) {
		char *q = ip, *rb = out;
		size_t rl = sizeof out - 1;

		errno = 0;
		ret = iconv(cd, &q, &il, &rb, &rl);
		r(" rt=%lld e=%d out=%s", (long long)(ssize_t)ret, errno,
		    escb(out, (size_t)(rb - out)));
	}
	errno = 0;
	e = iconv_close(cd);
	r(" close=%d e=%d", e, errno);
}

/* ---------------- C230: multibyte conversions ---------------- */

static void
case_mb2(int i)
{
	mbstate_t st;
	wchar_t wc;
	char buf[16];
	size_t n;

	memset(&st, 0, sizeof st);
	memset(buf, 0, sizeof buf);
	switch (i) {
	case 0:
		n = mbrtowc(&wc, "A", 1, &st);
		r("A n=%ld wc=%lx init=%d", szr(n), (unsigned long)wc, mbsinit(&st));
		break;
	case 1:
		n = mbrtowc(&wc, "", 1, &st);
		r("nul n=%ld wc=%lx", szr(n), (unsigned long)wc);
		break;
	case 2:
		errno = 0;
		n = mbrtowc(&wc, "\x80", 1, &st);
		r("hi n=%ld e=%d", szr(n), errno);
		break;
	case 3:
		n = mbrtowc(NULL, NULL, 0, &st);
		r("reset n=%ld", szr(n));
		break;
	case 4:
		n = mbrtowc(&wc, "A", 0, &st);
		r("zero n=%ld", szr(n));
		break;
	case 5:
		n = mbrlen("A", 1, &st);
		r("mbrlen n=%ld", szr(n));
		break;
	case 6:
		n = wcrtomb(buf, 'A', &st);
		r("wcrtA n=%ld b=%02x", szr(n), (unsigned char)buf[0]);
		break;
	case 7:
		errno = 0;
		n = wcrtomb(buf, 0x80, &st);
		r("wcrtHi n=%ld e=%d", szr(n), errno);
		break;
	case 8: {
		int k = mbtowc(&wc, "A", 1);

		r("mbtowc k=%d wc=%lx", k, (unsigned long)wc);
		break;
	}
	case 9: {
		int k = mblen("A", 1);

		r("mblen k=%d", k);
		break;
	}
	case 10: {
		int k = wctomb(buf, 'A');

		r("wctomb k=%d b=%02x", k, (unsigned char)buf[0]);
		break;
	}
	case 11:
		r("mbstowcs k=%ld", szr(mbstowcs(NULL, "abc", 0)));
		break;
	case 12: {
		wchar_t ws[8];
		size_t k = mbstowcs(ws, "abc", 8);

		r("mbstowcs2 k=%ld w0=%lx", szr(k), (unsigned long)ws[0]);
		break;
	}
	case 13:
		r("wcstombs k=%ld", szr(wcstombs(NULL, L"abc", 0)));
		break;
	case 14: {
		const char *s = "abc";
		wchar_t ws[8];
		size_t k = mbsrtowcs(ws, &s, 8, &st);

		r("mbsrtowcs k=%ld s=%s", szr(k), s ? s : "(null)");
		break;
	}
	case 15: {
		const wchar_t *ws = L"ab";
		char b2[8];
		size_t k = wcsrtombs(b2, &ws, sizeof b2, &st);

		r("wcsrtombs k=%ld done=%d b=%s", szr(k), ws == NULL, esc(b2));
		break;
	}
	case 16: {
		char *s = setlocale(LC_CTYPE, "en_US.UTF-8");

		if (!s) {
			r("SKIP no en_US.UTF-8");
			break;
		}
		memset(&st, 0, sizeof st);
		n = mbrtowc(&wc, "\xc3\xa9", 2, &st);
		r("u8 n=%ld wc=%lx", szr(n), (unsigned long)wc);
		break;
	}
	case 17: {
		char *s = setlocale(LC_CTYPE, "en_US.UTF-8");

		if (!s) {
			r("SKIP no en_US.UTF-8");
			break;
		}
		memset(&st, 0, sizeof st);
		n = mbrtowc(&wc, "\xc3", 1, &st);
		r("u8p n=%ld init=%d", szr(n), mbsinit(&st));
		n = mbrtowc(&wc, "\xa9", 1, &st);
		r(" u8p2 n=%ld wc=%lx", szr(n), (unsigned long)wc);
		break;
	}
	case 18: {
		char *s = setlocale(LC_CTYPE, "en_US.UTF-8");

		if (!s) {
			r("SKIP no en_US.UTF-8");
			break;
		}
		memset(&st, 0, sizeof st);
		errno = 0;
		n = mbrtowc(&wc, "\xff", 1, &st);
		r("u8bad n=%ld e=%d", szr(n), errno);
		break;
	}
	case 19: {
		char *s = setlocale(LC_CTYPE, "en_US.UTF-8");

		if (!s) {
			r("SKIP no en_US.UTF-8");
			break;
		}
		memset(&st, 0, sizeof st);
		n = wcrtomb(buf, 0x1f600, &st);
		r("u8wc n=%ld out=%s", szr(n), escb(buf, n == (size_t)-1 ? 0 : n));
		break;
	}
	case 20: {
		char *s = setlocale(LC_CTYPE, "en_US.UTF-8");

		if (!s) {
			r("SKIP no en_US.UTF-8");
			break;
		}
		memset(&st, 0, sizeof st);
		{
			const char *p = "a\xc3\xa9";
			wchar_t ws[8];

			n = mbsrtowcs(ws, &p, 8, &st);
			r("u8rt n=%ld w1=%lx", szr(n), (unsigned long)ws[1]);
		}
		break;
	}
	case 21: {
		char *s = setlocale(LC_CTYPE, "en_US.UTF-8");
		wchar_t wsrc[3];

		if (!s) {
			r("SKIP no en_US.UTF-8");
			break;
		}
		wsrc[0] = L'a';
		wsrc[1] = 0xe9;
		wsrc[2] = 0;
		n = wcstombs(buf, wsrc, sizeof buf);
		r("u8ws n=%ld out=%s", szr(n),
		    escb(buf, n == (size_t)-1 ? 0 : n));
		break;
	}
	default:
		r("nocase");
		break;
	}
}

/* ---------------- C230: stdio locking / error paths ---------------- */

static void
case_stdio2(int i)
{
	FILE *f;
	char b[32];
	int k, k2, c1, c2, c3, c4;
	fpos_t pos;

	switch (i) {
	case 0:
		flockfile(stdout);
		k = ftrylockfile(stdout);
		if (k == 0)
			funlockfile(stdout);
		funlockfile(stdout);
		k2 = ftrylockfile(stdout);
		if (k2 == 0)
			funlockfile(stdout);
		r("lock held=%d after=%d", k != 0, k2 != 0);
		break;
	case 1:
		f = tmpfile();
		putc_unlocked('A', f);
		rewind(f);
		k = getc_unlocked(f);
		r("unlocked=%c", k);
		fclose(f);
		break;
	case 2:
		f = fopen("/dev/null", "w");
		errno = 0;
		k = (int)fread(b, 1, 4, f);
		r("read_w k=%d eof=%d ferr=%d e=%d", k, feof(f) != 0, ferror(f) != 0, errno);
		fclose(f);
		break;
	case 3:
		f = fopen("/dev/null", "r");
		errno = 0;
		k = (int)fwrite("x", 1, 1, f);
		r("write_r k=%d ferr=%d e=%d", k, ferror(f) != 0, errno);
		fclose(f);
		break;
	case 4:
		f = tmpfile();
		k = (int)fread(b, 0, 100, f);
		r("fread0 k=%d ferr=%d", k, ferror(f) != 0);
		fclose(f);
		break;
	case 5:
		f = tmpfile();
		fputs("ab", f);
		rewind(f);
		k = ungetc('1', f);
		k2 = ungetc('2', f);
		c1 = getc(f);
		c2 = getc(f);
		c3 = getc(f);
		c4 = getc(f);
		r("ungetc k=%d/%d c=%d,%d,%d,%d", k, k2, c1, c2, c3, c4);
		fclose(f);
		break;
	case 6:
		f = tmpfile();
		fputs("hello", f);
		fflush(f);
		fgetpos(f, &pos);
		getc(f);
		fsetpos(f, &pos);
		r("pos=%c", getc(f));
		fclose(f);
		break;
	case 7: {
		int pfd[2];

		pipe(pfd);
		f = fdopen(pfd[0], "r");
		k = (int)fwrite("x", 1, 1, f);
		r("fdopen_w k=%d ferr=%d", k, ferror(f) != 0);
		fclose(f);
		close(pfd[1]);
		break;
	}
	case 8:
		f = tmpfile();
		setvbuf(f, NULL, _IONBF, 0);
		fputs("x", f);
		fflush(f);
		rewind(f);
		r("unbuf=%c", getc(f));
		fclose(f);
		break;
	case 9:
		f = tmpfile();
		setvbuf(f, NULL, _IOLBF, 0);
		fputs("x", f);
		fflush(f);
		rewind(f);
		r("linebuf=%c", getc(f));
		fclose(f);
		break;
	case 10:
		f = tmpfile();
		errno = 0;
		k = fflush(f);
		r("fflush=%d e=%d", k, errno);
		fclose(f);
		break;
	case 11:
		errno = 0;
		k = fflush(NULL);
		r("fflushall=%d e=%d", k, errno);
		break;
	case 12:
		errno = EACCES;
		perror("C230per");
		r("perror done");
		break;
	case 13:
		f = tmpfile();
		k = fwide(f, 0);
		k2 = fwide(f, -1);
		c1 = fwide(f, 0);
		r("fwide b=%d set=%d q=%d", k, k2, c1);
		fclose(f);
		break;
	case 14:
		f = tmpfile();
		k = fwide(f, 1);
		fputwc(L'A', f);
		fflush(f);
		rewind(f);
		r("fwidew set=%d wc=%lc", k > 0, (wint_t)fgetwc(f));
		fclose(f);
		break;
	case 15:
		f = tmpfile();
		errno = 0;
		k = (int)fputwc((wchar_t)0x80, f);
		r("fputwc=%d e=%d", k, errno);
		fclose(f);
		break;
	case 16: {
		int pfd[2];
		char rb[16];

		memset(rb, 0, sizeof rb);
		pipe(pfd);
		k = dprintf(pfd[1], "%d-%s", 42, "x");
		read(pfd[0], rb, sizeof rb - 1);
		r("dprintf k=%d rb=%s", k, rb);
		close(pfd[0]);
		close(pfd[1]);
		break;
	}
	case 17: {
		char mb[16] = "hello";

		f = fmemopen(mb, sizeof mb, "r");
		k = fgetc(f);
		r("fmem_r k=%c", k);
		fclose(f);
		break;
	}
	case 18: {
		char mb[16];

		memset(mb, 'x', sizeof mb);
		f = fmemopen(mb, 8, "w");
		fputs("abc", f);
		fclose(f);
		r("fmem_w=%s nul=%d", esc(mb), (unsigned char)mb[3]);
		break;
	}
	case 19:
		f = fopen("/dev/null", "w");
		fread(b, 1, 1, f);
		k = ferror(f);
		clearerr(f);
		r("ferr=%d/%d", k != 0, ferror(f) != 0);
		fclose(f);
		break;
	case 20:
		f = tmpfile();
		fputs("ab", f);
		rewind(f);
		getc(f);
		k = feof(f);
		getc(f);
		k2 = feof(f);
		getc(f);
		r("feof %d/%d/%d", k != 0, k2 != 0, feof(f) != 0);
		fclose(f);
		break;
	case 21: {
		FILE *f2;

		f = tmpfile();
		f2 = freopen("/dev/null", "w", f);
		r("freopen=%d", f2 != NULL);
		if (f2)
			fclose(f2);
		break;
	}
	case 22:
		f = tmpfile();
		r("fileno=%d", fileno(f) >= 0);
		fclose(f);
		break;
	default:
		r("nocase");
		break;
	}
}

/* ---------------- C230: getopt / getsubopt ---------------- */

static void
go_run(char *const src[], const char *ostr, int maxsteps)
{
	char *av[8];
	int ac = 0, c = -1, k = 0;

	while (src[ac] != NULL && ac < 7) {
		av[ac] = src[ac];
		ac++;
	}
	av[ac] = NULL;
	optind = 1;
	opterr = 0;
	while (k < maxsteps && (c = getopt(ac, av, ostr)) != -1) {
		r("%d:c=%d", k, c);
		if (optarg != NULL)
			r(" arg=%s", esc(optarg));
		if (c == '?')
			r(" optopt=%d", optopt);
		k++;
	}
	r(" end=%d optind=%d", c, optind);
	if (optind < ac)
		r(" rest=%s", esc(av[optind]));
}

static void
case_getopt(int i)
{
	switch (i) {
	case 0: {
		char *a[] = { "prog", "-a", "-b", "val", NULL };
		go_run(a, "ab:", 6);
		break;
	}
	case 1: {
		char *a[] = { "prog", "-x", NULL };
		go_run(a, "ab:", 6);
		break;
	}
	case 2: {
		char *a[] = { "prog", "-b", NULL };
		go_run(a, "ab:", 6);
		break;
	}
	case 3: {
		char *a[] = { "prog", "-b", NULL };
		go_run(a, ":ab:", 6);
		break;
	}
	case 4: {
		char *a[] = { "prog", "foo", "-a", NULL };
		go_run(a, "+a", 6);
		break;
	}
	case 5: {
		char *a[] = { "prog", "foo", "-a", NULL };
		go_run(a, "-a", 6);
		break;
	}
	case 6: {
		char *a[] = { "prog", "-a", "--", "-b", NULL };
		go_run(a, "ab:", 6);
		break;
	}
	case 7: {
		char *a[] = { "prog", "-a", "foo", "-b", NULL };
		go_run(a, "ab:", 6);
		break;
	}
	case 8: {
		char *a[] = { "prog", "-ab", "val", NULL };
		go_run(a, "ab:", 6);
		break;
	}
	case 9: {
		char *a[] = { "prog", "-xval", NULL };
		go_run(a, "a", 6);
		break;
	}
	case 10: {
		char *a[] = { "prog", "-a", "-a", NULL };
		go_run(a, "a", 6);
		break;
	}
	case 11: {
		char *a[] = { "prog", "-", NULL };
		go_run(a, "a", 6);
		break;
	}
	case 12: {
		char *a[] = { "prog", "-a", NULL };
		go_run(a, "", 6);
		break;
	}
	case 13: {
		char *a[] = { "prog", "--", "-a", NULL };
		go_run(a, "a", 6);
		break;
	}
	case 14: {
		char *a[] = { "prog", "-a", "-x", "-a", NULL };
		go_run(a, ":a", 6);
		break;
	}
	default:
		r("nocase");
		break;
	}
}

static void
gs_run(const char *token, char *const toks[])
{
	char *orig = strdup(token);
	char *copy = orig;
	char *val = NULL;
	int c;

	errno = 0;
	c = getsubopt(&copy, toks, &val);
	r("c=%d val=%s sub=%s rest=%s errno=%d", c,
	    val ? esc(val) : "(null)", esc(suboptarg), esc(copy), errno);
	free(orig);
}

static void
case_getsubopt(int i)
{
	char *t[] = { "a", "b", NULL };
	char *t0[] = { NULL };

	switch (i) {
	case 0: gs_run("a=1", t); break;
	case 1: gs_run("a", t); break;
	case 2: gs_run("b=2", t); break;
	case 3: gs_run("c=3", t); break;
	case 4: gs_run("", t); break;
	case 5: {
		char *orig = strdup("a=,b");
		char *copy = orig;
		char *val = NULL;
		int c1 = getsubopt(&copy, t, &val);
		char v1[16];
		snprintf(v1, sizeof v1, "%s", val ? val : "(null)");
		val = NULL;
		int c2 = getsubopt(&copy, t, &val);
		r("c1=%d v1=%s c2=%d v2=%s rest=%s", c1, esc(v1), c2,
		    val ? esc(val) : "(null)", esc(copy));
		free(orig);
		break;
	}
	case 6: gs_run("a=b=c", t); break;
	case 7: gs_run("x,,a", t); break;
	case 8: gs_run("q=1", t0); break;
	default: r("nocase"); break;
	}
}

/* ---------------- C230: regexec backrefs and flags ---------------- */

static const struct recase2 {
	const char *pat, *str;
	int cflags, eflags, nmatch, startend;
} recases2[] = {
	{ "(a)\\1", "aa", REG_EXTENDED, 0, 6, 0 },
	{ "(ab)\\1", "abab", REG_EXTENDED, 0, 6, 0 },
	{ "\\(a*\\)\\1", "aaa", 0, 0, 6, 0 },
	{ "\\(ab\\)\\1", "abab", 0, 0, 6, 0 },
	{ "\\([a-z][a-z]*\\)-\\1", "abc-abc", 0, 0, 6, 0 },
	{ "^b", "a\nb", REG_EXTENDED | REG_NEWLINE, 0, 4, 0 },
	{ ".", "a\nb", REG_EXTENDED | REG_NEWLINE, 0, 4, 0 },
	{ "^a", "a", REG_EXTENDED, REG_NOTBOL, 4, 0 },
	{ "a$", "a", REG_EXTENDED, REG_NOTEOL, 4, 0 },
	{ "a", "xax", REG_EXTENDED | REG_NOSUB, 0, 4, 0 },
	{ "AbC", "xabcx", REG_ICASE, 0, 4, 0 },
	{ "[[:<:]]word[[:>:]]", "a word b", REG_EXTENDED, 0, 4, 0 },
	{ "b", "abc", REG_EXTENDED, REG_STARTEND, 4, 2 },
	{ "b", "a\0b", REG_EXTENDED, REG_STARTEND, 4, 3 },
	{ "(", "x", REG_EXTENDED, 0, 4, 0 },
	{ "[z-a]", "x", REG_EXTENDED, 0, 4, 0 },
	{ "", "abc", REG_EXTENDED, 0, 4, 0 },
	{ "x*", "abc", REG_EXTENDED, 0, 4, 0 },
	{ "((a)(b))", "ab", REG_EXTENDED, 0, 6, 0 },
	{ "(a)\\2", "aa", REG_EXTENDED, 0, 4, 0 },
	{ "a{2,3}", "aaaa", REG_EXTENDED, 0, 4, 0 },
	{ "(a){2}", "aa", REG_EXTENDED, 0, 4, 0 },
	{ "\\(a\\)\\1", "aa", 0, 0, 4, 0 },
};

static void
case_regex2(int i)
{
	const struct recase2 *c = &recases2[i];
	regex_t re;
	regmatch_t pm[8];
	char errbuf[128];
	int rc, j;

	errno = 0;
	rc = regcomp(&re, c->pat, c->cflags);
	if (rc != 0) {
		regerror(rc, &re, errbuf, sizeof errbuf);
		r("comp=%d errno=%d msg=%s", rc, errno, esc(errbuf));
		regfree(&re);
		return;
	}
	memset(pm, 0xff, sizeof pm);
	if (c->startend) {
		pm[0].rm_so = 0;
		pm[0].rm_eo = c->startend;
	}
	rc = regexec(&re, c->str, (size_t)c->nmatch, pm, c->eflags);
	r("exec=%d", rc);
	if (rc == 0) {
		for (j = 0; j < c->nmatch && j < 8; j++)
			r(" g%d=%d,%d", j, (int)pm[j].rm_so, (int)pm[j].rm_eo);
	} else {
		regerror(rc, &re, errbuf, sizeof errbuf);
		r(" msg=%s", esc(errbuf));
	}
	regfree(&re);
}

/* ---------------- C230: nl_langinfo breadth ---------------- */

static const struct nlcase {
	const char *name;
	nl_item item;
	int loc;
} nlcases[] = {
	{ "CODESET", CODESET, 0 },
	{ "D_T_FMT", D_T_FMT, 0 },
	{ "D_FMT", D_FMT, 0 },
	{ "T_FMT", T_FMT, 0 },
	{ "T_FMT_AMPM", T_FMT_AMPM, 0 },
	{ "AM_STR", AM_STR, 0 },
	{ "PM_STR", PM_STR, 0 },
	{ "DAY_4", DAY_4, 0 },
	{ "DAY_7", DAY_7, 0 },
	{ "ABDAY_7", ABDAY_7, 0 },
	{ "MON_2", MON_2, 0 },
	{ "MON_12", MON_12, 0 },
	{ "ABMON_12", ABMON_12, 0 },
	{ "ERA", ERA, 0 },
	{ "ERA_D_FMT", ERA_D_FMT, 0 },
	{ "ERA_D_T_FMT", ERA_D_T_FMT, 0 },
	{ "ERA_T_FMT", ERA_T_FMT, 0 },
	{ "ALT_DIGITS", ALT_DIGITS, 0 },
	{ "RADIXCHAR", RADIXCHAR, 0 },
	{ "THOUSEP", THOUSEP, 0 },
	{ "YESEXPR", YESEXPR, 0 },
	{ "NOEXPR", NOEXPR, 0 },
	{ "YESSTR", YESSTR, 0 },
	{ "NOSTR", NOSTR, 0 },
	{ "CRNCYSTR", CRNCYSTR, 0 },
	{ "D_MD_ORDER", D_MD_ORDER, 0 },
	{ "CODESET", CODESET, 1 },
	{ "D_T_FMT", D_T_FMT, 1 },
	{ "T_FMT_AMPM", T_FMT_AMPM, 1 },
	{ "AM_STR", AM_STR, 1 },
	{ "PM_STR", PM_STR, 1 },
	{ "DAY_1", DAY_1, 1 },
	{ "MON_1", MON_1, 1 },
	{ "ABMON_1", ABMON_1, 1 },
	{ "ALT_DIGITS", ALT_DIGITS, 1 },
	{ "RADIXCHAR", RADIXCHAR, 1 },
	{ "THOUSEP", THOUSEP, 1 },
	{ "YESEXPR", YESEXPR, 1 },
	{ "D_MD_ORDER", D_MD_ORDER, 1 },
};

static void
case_nl2(int i)
{
	const struct nlcase *c = &nlcases[i];
	char *s;

	if (c->loc == 1)
		setlocale(LC_ALL, "en_US.UTF-8");
	else
		setlocale(LC_ALL, "C");
	s = nl_langinfo(c->item);
	r("%s=%s", c->name, esc(or_null(s)));
}

/* ---------------- C230: strftime / strptime ---------------- */

static void
tm_base(struct tm *t)
{
	memset(t, 0, sizeof *t);
	t->tm_year = 124;
	t->tm_mon = 1;
	t->tm_mday = 29;
	t->tm_hour = 12;
	t->tm_min = 34;
	t->tm_sec = 56;
	t->tm_isdst = -1;
	(void)mktime(t);
}

static const char *const sfmts[] = {
	"%Y-%m-%d %H:%M:%S",
	"%F %T",
	"%s",
	"%z %Z",
	"%a|%A|%b|%B|%h",
	"%C|%y|%e|%k|%l|%p|%P|%r",
	"%j|%U|%W|%V|%G|%g|%u|%w",
	"%D|%x|%X|%c|%R",
	"%n|%t|%%",
	"%Q",
	"",
	"%5Y|%-d|%_m|%0e",
	"%Ec|%Ex|%EX|%Ey",
};

static void
case_sftime(int i)
{
	struct tm t;
	char buf[256], small[4];
	size_t n;
	int j;

	tm_base(&t);
	if (i < (int)(sizeof sfmts / sizeof sfmts[0])) {
		errno = 0;
		n = strftime(buf, sizeof buf, sfmts[i], &t);
		r("fmt=%s n=%zu out=%s errno=%d", esc(sfmts[i]), n, esc(buf),
		    errno);
		return;
	}
	i -= (int)(sizeof sfmts / sizeof sfmts[0]);
	switch (i) {
	case 0:
		setenv("TZ", "EST5EDT", 1);
		tzset();
		memset(&t, 0, sizeof t);
		t.tm_year = 124; t.tm_mon = 0; t.tm_mday = 15;
		t.tm_hour = 12; t.tm_isdst = -1;
		(void)mktime(&t);
		n = strftime(buf, sizeof buf, "%Z|%z|%s", &t);
		r("win n=%zu out=%s", n, esc(buf));
		t.tm_mon = 6; t.tm_mday = 15; t.tm_isdst = -1;
		(void)mktime(&t);
		n = strftime(buf, sizeof buf, "%Z|%z|%s", &t);
		r(" sum n=%zu out=%s", n, esc(buf));
		break;
	case 1:
		setenv("TZ", "UTC0", 1);
		tzset();
		n = strftime(buf, sizeof buf, "%Z|%z", &t);
		r("n=%zu out=%s", n, esc(buf));
		break;
	case 2:
		memset(small, 'X', sizeof small);
		n = strftime(small, sizeof small, "%Y-%m-%d", &t);
		r("n=%zu untouched=%d", n, small[0] == 'X');
		break;
	case 3:
		memset(&t, 0, sizeof t);
		t.tm_year = 124; t.tm_mon = 13; t.tm_mday = 0;
		t.tm_hour = 25; t.tm_min = 61; t.tm_sec = 61;
		t.tm_wday = 9; t.tm_yday = 400;
		n = strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S %w %j", &t);
		r("n=%zu out=%s", n, esc(buf));
		break;
	case 4:
		setenv("TZ", "", 1);
		tzset();
		n = strftime(buf, sizeof buf, "%Z|%z", &t);
		r("n=%zu out=%s", n, esc(buf));
		break;
	case 5: {
		static const char *const lf[] = { "%a", "%b", "%p", "%c" };

		setlocale(LC_TIME, "en_US.UTF-8");
		for (j = 0; j < 4; j++) {
			n = strftime(buf, sizeof buf, lf[j], &t);
			r(" %s=%zu:%s", lf[j], n, esc(buf));
		}
		break;
	}
	default:
		r("nocase");
		break;
	}
}

static const struct spcase {
	const char *in, *fmt;
} spcases[] = {
	{ "2024-02-29 12:34:56", "%Y-%m-%d %H:%M:%S" },
	{ "2024-02-29 12:34:56", "%F %T" },
	{ "29/02/24", "%d/%m/%y" },
	{ "12:34:56 PM", "%I:%M:%S %p" },
	{ "Feb 29 2024", "%b %d %Y" },
	{ "Thursday", "%A" },
	{ "2024-060", "%Y-%j" },
	{ "2024 09", "%Y %U" },
	{ "2024 09 4", "%G %V %u" },
	{ "2024-13-01", "%Y-%m-%d" },
	{ "2024-02-29xyz", "%Y-%m-%d" },
	{ "", "%Y" },
	{ "12", "%Y" },
	{ "2024-02-29", "" },
	{ "+0530", "%z" },
	{ "UTC", "%Z" },
	{ "  2024", " %Y" },
	{ "2024\t02", "%Y%t%m" },
	{ "12:34:56,123", "%H:%M:%S" },
};

static void
case_sptime(int i)
{
	const struct spcase *c = &spcases[i];
	struct tm t;
	char *p;

	memset(&t, 0, sizeof t);
	errno = 0;
	p = strptime(c->in, c->fmt, &t);
	if (p == NULL) {
		r("ret=NULL errno=%d", errno);
		return;
	}
	r("ret=%d y=%d mo=%d d=%d h=%d mi=%d s=%d wd=%d yd=%d dst=%d rest=%s",
	    (int)(p - c->in), t.tm_year, t.tm_mon, t.tm_mday, t.tm_hour,
	    t.tm_min, t.tm_sec, t.tm_wday, t.tm_yday, t.tm_isdst, esc(p));
}

/* ---------------- C230: setjmp / sigsetjmp signal masks ---------------- */

static jmp_buf jb;
static sigjmp_buf sjb;
static volatile sig_atomic_t jmp_sig;

static void
usr1_handler(int sig)
{
	jmp_sig = sig;
	siglongjmp(sjb, 7);
}

static void
case_jmp(int i)
{
	volatile int v = 0;
	sigset_t m, cur;
	struct sigaction sa, old;

	switch (i) {
	case 0:
		v = 1;
		switch (setjmp(jb)) {
		case 0:
			v = 2;
			longjmp(jb, 3);
			break;
		case 3:
			r("k=3 v=%d", v);
			break;
		default:
			r("other v=%d", v);
			break;
		}
		break;
	case 1:
		v = 1;
		switch (_setjmp(jb)) {
		case 0:
			v = 2;
			_longjmp(jb, 4);
			break;
		case 4:
			r("k=4 v=%d", v);
			break;
		default:
			r("other v=%d", v);
			break;
		}
		break;
	case 2:
		sigemptyset(&m);
		sigaddset(&m, SIGUSR1);
		sigprocmask(SIG_BLOCK, &m, NULL);
		switch (sigsetjmp(sjb, 1)) {
		case 0:
			siglongjmp(sjb, 5);
			break;
		case 5:
			sigprocmask(SIG_BLOCK, NULL, &cur);
			r("k=5 blocked=%d", sigismember(&cur, SIGUSR1));
			break;
		default:
			r("other");
			break;
		}
		break;
	case 3:
		sigemptyset(&m);
		sigaddset(&m, SIGUSR1);
		sigprocmask(SIG_BLOCK, &m, NULL);
		switch (sigsetjmp(sjb, 0)) {
		case 0:
			siglongjmp(sjb, 6);
			break;
		case 6:
			sigprocmask(SIG_BLOCK, NULL, &cur);
			r("k=6 blocked=%d", sigismember(&cur, SIGUSR1));
			break;
		default:
			r("other");
			break;
		}
		break;
	case 4:
		jmp_sig = 0;
		sigemptyset(&m);
		sigprocmask(SIG_SETMASK, &m, NULL);
		memset(&sa, 0, sizeof sa);
		sa.sa_handler = usr1_handler;
		sigemptyset(&sa.sa_mask);
		sigaction(SIGUSR1, &sa, &old);
		switch (sigsetjmp(sjb, 1)) {
		case 0:
			raise(SIGUSR1);
			break;
		case 7:
			sigprocmask(SIG_BLOCK, NULL, &cur);
			r("k=7 sig=%d blocked=%d", (int)jmp_sig,
			    sigismember(&cur, SIGUSR1));
			break;
		default:
			r("other");
			break;
		}
		sigaction(SIGUSR1, &old, NULL);
		break;
	case 5:
		switch (setjmp(jb)) {
		case 0:
			longjmp(jb, 0);
			break;
		default:
			r("k=1");
			break;
		}
		break;
	default:
		r("nocase");
		break;
	}
}

/* ---------------- C230: posix_spawn attributes ---------------- */

extern char **environ;

static void
spawn_out(const char *file, int st, int rc)
{
	char buf[512];
	FILE *f = fopen(file, "r");
	size_t n = 0;

	if (f) {
		n = fread(buf, 1, sizeof buf - 1, f);
		fclose(f);
	}
	buf[n] = 0;
	r("rc=%d exit=%d sig=%d out=%s", rc,
	    WIFEXITED(st) ? WEXITSTATUS(st) : -1,
	    WIFSIGNALED(st) ? WTERMSIG(st) : 0, esc(buf));
}

static void
case_spawn(int i)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	char *av[8];
	pid_t pid = -1;
	int rc = -1, st = 0;
	sigset_t m;
	short fl = 0;
	pid_t pg = -1;
	char file[32];

	snprintf(file, sizeof file, "%s/sp%d.out", c183_wd, i);
	posix_spawn_file_actions_init(&fa);
	posix_spawnattr_init(&at);
	av[0] = "/bin/sh";
	av[1] = "-c";
	av[2] = "printf 'hi\\n'";
	av[3] = NULL;
	switch (i) {
	case 0:
		posix_spawn_file_actions_addopen(&fa, 1, file,
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		rc = posix_spawn(&pid, "/bin/sh", &fa, NULL, av, environ);
		break;
	case 1:
		posix_spawn_file_actions_addopen(&fa, 3, file,
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		posix_spawn_file_actions_adddup2(&fa, 3, 2);
		av[2] = "echo err >&2";
		rc = posix_spawn(&pid, "/bin/sh", &fa, NULL, av, environ);
		break;
	case 2:
		posix_spawn_file_actions_addopen(&fa, 1, file,
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		posix_spawn_file_actions_addclose(&fa, 1);
		av[0] = (char *)self_path;
		av[1] = "--spawn-child";
		av[2] = NULL;
		rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		break;
	case 3:
		rc = posix_spawn(&pid, "/no/such/binary", NULL, NULL, av,
		    environ);
		break;
	case 4:
		sigemptyset(&m);
		sigaddset(&m, SIGUSR1);
		posix_spawnattr_setsigmask(&at, &m);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK);
		posix_spawn_file_actions_addopen(&fa, 1, file,
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		av[2] = "kill -USR1 $$; echo alive";
		rc = posix_spawn(&pid, "/bin/sh", &fa, &at, av, environ);
		break;
	case 5:
		sigemptyset(&m);
		sigaddset(&m, SIGUSR1);
		posix_spawnattr_setsigdefault(&at, &m);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGDEF);
		posix_spawn_file_actions_addopen(&fa, 1, file,
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		av[2] = "kill -USR1 $$; echo alive";
		rc = posix_spawn(&pid, "/bin/sh", &fa, &at, av, environ);
		break;
	case 6:
		posix_spawn_file_actions_addopen(&fa, 1, file,
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		av[0] = "sh";
		rc = posix_spawnp(&pid, "sh", &fa, NULL, av, environ);
		break;
	case 7:
		posix_spawn_file_actions_addopen(&fa, 1, file,
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		posix_spawn_file_actions_addchdir_np(&fa, "/");
		av[2] = "pwd";
		rc = posix_spawn(&pid, "/bin/sh", &fa, NULL, av, environ);
		break;
	case 8:
		posix_spawn_file_actions_addopen(&fa, 1, file,
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		av[2] = "printf '%s|' \"$@\"";
		av[3] = "x";
		av[4] = "a";
		av[5] = "b";
		av[6] = "c";
		av[7] = NULL;
		rc = posix_spawn(&pid, "/bin/sh", &fa, NULL, av, environ);
		break;
	case 9: {
		int r1 = posix_spawnattr_setflags(&at,
		    POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
		int r2 = posix_spawnattr_getflags(&at, &fl);
		int r3 = posix_spawnattr_setpgroup(&at, 0);
		int r4 = posix_spawnattr_getpgroup(&at, &pg);

		r("setflags=%d getflags=%d fl=%d setpg=%d getpg=%d pg=%d",
		    r1, r2, (int)fl, r3, r4, (int)pg);
		break;
	}
	default:
		break;
	}
	if (i == 9) {
		/* API round trip only */
	} else if (rc == 0 && pid > 0) {
		waitpid(pid, &st, 0);
		spawn_out(file, st, rc);
	} else {
		/* *pid is unspecified when posix_spawn fails (POSIX) */
		r("rc=%d", rc);
	}
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&at);
}

/* ---------------- C230: fmtmsg ---------------- */

static void
case_fmtmsg(int i)
{
	char buf[512];
	char path[PATH_MAX];
	int fd, saved, rc = -1;
	ssize_t n;

	snprintf(path, sizeof path, "%s/fmt.out", c183_wd);
	fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		r("open errno=%d", errno);
		return;
	}
	fflush(stderr);
	saved = dup(2);
	dup2(fd, 2);
	switch (i) {
	case 0:
		rc = fmtmsg(MM_PRINT, "LABEL", MM_ERROR, "text here", "do it",
		    "TAG");
		break;
	case 1:
		rc = fmtmsg(MM_PRINT, NULL, MM_NOSEV, "bare", NULL, NULL);
		break;
	case 2:
		rc = fmtmsg(MM_PRINT, "", MM_HALT, "", "", "");
		break;
	case 3:
		rc = fmtmsg(MM_PRINT, "L", MM_WARNING, "multi\nline",
		    "act\nline", "T");
		break;
	case 4:
		rc = fmtmsg(0, "L", MM_INFO, "no print", NULL, NULL);
		break;
	default:
		break;
	}
	fflush(stderr);
	dup2(saved, 2);
	close(saved);
	lseek(fd, 0, SEEK_SET);
	n = read(fd, buf, sizeof buf - 1);
	if (n < 0)
		n = 0;
	buf[n] = 0;
	close(fd);
	r("rc=%d out=%s", rc, esc(buf));
}

/* ---------------- C230: stdio stream corners ---------------- */

static void
hexshow(const char *tag, const void *p, size_t n)
{
	const unsigned char *b = p;
	size_t i;

	r("%s=", tag);
	for (i = 0; i < n; i++)
		r("%02x", b[i]);
}

static void
case_stdio3(int i)
{
	char path[PATH_MAX], b[64], m[16];
	FILE *f;
	fpos_t pos;
	size_t n;
	int k, k2, k3;

	snprintf(path, sizeof path, "%s/s3-%d", c183_wd, i);
	memset(b, 0, sizeof b);
	switch (i) {
	case 0:
		f = tmpfile();
		fputs("abc", f);
		k = (int)ftell(f);
		rewind(f);
		k2 = fgetc(f);
		k3 = fgetc(f);
		r("tell=%d first=%d next=%d", k, k2, k3);
		fclose(f);
		break;
	case 1:
		f = tmpfile();
		fputs("abc", f);
		fflush(f);
		rewind(f);
		k = fgetc(f);
		fseek(f, 0, SEEK_SET);
		k2 = fputc('X', f);
		fflush(f);
		fseek(f, 0, SEEK_SET);
		k3 = fgetc(f);
		r("read=%d put=%d again=%d", k, k2, k3);
		fclose(f);
		break;
	case 2:
		f = fopen(path, "w");
		fputs("old", f);
		fclose(f);
		f = fopen(path, "a+");
		fputs("new", f);
		k = (int)ftell(f);
		fflush(f);
		fseek(f, 0, SEEK_SET);
		n = fread(b, 1, sizeof b - 1, f);
		b[n] = 0;
		r("tell=%d all=%s", k, esc(b));
		fclose(f);
		break;
	case 3:
		f = fopen(path, "a");
		k = (int)ftell(f);
		fputs("xy", f);
		k2 = (int)ftell(f);
		fseek(f, 0, SEEK_SET);
		fputs("Z", f);
		fflush(f);
		fclose(f);
		f = fopen(path, "r");
		n = fread(b, 1, sizeof b - 1, f);
		b[n] = 0;
		r("tell0=%d tell1=%d all=%s", k, k2, esc(b));
		fclose(f);
		break;
	case 4:
		f = tmpfile();
		fputs("abcdef", f);
		rewind(f);
		k = fgetc(f);
		ungetc('Z', f);
		k2 = (int)ftell(f);
		fseek(f, 2, SEEK_SET);
		k3 = (int)ftell(f);
		r("got=%d tell_ungetc=%d tell_seek=%d", k, k2, k3);
		fclose(f);
		break;
	case 5:
		f = tmpfile();
		fputs("ab", f);
		rewind(f);
		k = ungetc(EOF, f);
		k2 = fgetc(f);
		r("ungetc_eof=%d next=%d", k, k2);
		fclose(f);
		break;
	case 6:
		f = tmpfile();
		fputs("ab", f);
		rewind(f);
		k = ungetc('1', f);
		k2 = ungetc('2', f);
		k3 = ungetc('3', f);
		r("k=%d,%d,%d get=%d,%d,%d", k, k2, k3, fgetc(f), fgetc(f),
		    fgetc(f));
		fclose(f);
		break;
	case 7:
		f = tmpfile();
		fputs("ab", f);
		rewind(f);
		ungetc('X', f);
		n = fread(b, 1, 3, f);
		b[n] = 0;
		r("n=%zu data=%s", n, esc(b));
		fclose(f);
		break;
	case 8:
		f = tmpfile();
		fseek(f, 10, SEEK_SET);
		fputc('X', f);
		fflush(f);
		fseek(f, 0, SEEK_END);
		k = (int)ftell(f);
		fseek(f, 0, SEEK_SET);
		n = fread(b, 1, sizeof b, f);
		r("size=%d n=%zu last=%02x", k, n,
		    n ? (unsigned char)b[n - 1] : 0);
		hexshow("data", b, n);
		fclose(f);
		break;
	case 9:
		f = tmpfile();
		fputs("abc", f);
		fseek(f, 10, SEEK_SET);
		k = fgetc(f);
		r("past_eof=%d feof=%d", k, feof(f) != 0);
		fclose(f);
		break;
	case 10:
		f = tmpfile();
		fputs("abc", f);
		rewind(f);
		n = fread(b, 1, 10, f);
		k = feof(f) != 0;
		k2 = (int)fread(b, 1, 10, f);
		r("n=%zu eof=%d next=%d", n, k, k2);
		fclose(f);
		break;
	case 11:
		f = fopen(path, "w");
		fputs("xyz", f);
		f = freopen(path, "r", f);
		k = f ? fgetc(f) : -1;
		r("ok=%d first=%d", f != NULL, k);
		if (f)
			fclose(f);
		break;
	case 12:
		f = tmpfile();
		fputs("x", f);
		errno = 0;
		k = setvbuf(f, NULL, _IONBF, 0);
		r("setvbuf=%d errno=%d", k, errno);
		fclose(f);
		break;
	case 13:
		f = fopen(path, "w");
		fputs("abcdef", f);
		fclose(f);
		f = fopen(path, "r");
		k = fgetc(f);
		k2 = fflush(f);
		k3 = fgetc(f);
		r("c=%d flush=%d next=%d", k, k2, k3);
		fclose(f);
		break;
	case 14:
		f = tmpfile();
		fputs("hello", f);
		rewind(f);
		fgetpos(f, &pos);
		fseek(f, 2, SEEK_SET);
		fsetpos(f, &pos);
		k = fgetc(f);
		k2 = (int)ftell(f);
		r("c=%d tell=%d", k, k2);
		fclose(f);
		break;
	case 15:
		strcpy(m, "abc");
		f = fmemopen(m, sizeof m, "r+");
		k = fgetc(f);
		fseek(f, 1, SEEK_SET);
		k2 = fputc('X', f);
		fflush(f);
		r("c=%d put=%d buf=%s", k, k2, esc(m));
		fclose(f);
		break;
	case 16: {
		wchar_t *wbuf = NULL;
		size_t sz = 0, j;

		f = open_wmemstream(&wbuf, &sz);
		fputws(L"a\u00e9", f);
		k = (int)ftell(f);
		fflush(f);
		r("tell=%d sz=%zu", k, sz);
		for (j = 0; j < sz && j < 8; j++)
			r(" %lx", (unsigned long)wbuf[j]);
		fclose(f);
		free(wbuf);
		break;
	}
	case 17: {
		wchar_t *wbuf = NULL;
		size_t sz = 0, j;

		f = open_wmemstream(&wbuf, &sz);
		fputws(L"abcd", f);
		fseek(f, 1, SEEK_SET);
		fputws(L"X", f);
		fflush(f);
		r("sz=%zu", sz);
		for (j = 0; j < sz && j < 8; j++)
			r(" %lx", (unsigned long)wbuf[j]);
		fclose(f);
		free(wbuf);
		break;
	}
	default:
		r("nocase");
	}
}

/* ---------------- C230: printf / scanf edges ---------------- */

static void
case_pf2(int i)
{
	char b[256], t[8];
	int n;

	b[0] = 0;
	switch (i) {
	case 0: errno = 0; n = snprintf(b, sizeof b, "%m", ENOENT); break;
	case 1: errno = ENOENT; n = snprintf(b, sizeof b, "%m", EINVAL); break;
	case 2: errno = EINVAL; n = snprintf(b, sizeof b, "x=%m!", EACCES); break;
	case 3: errno = EACCES; n = snprintf(b, sizeof b, "%1$m", EDOM); break;
	case 4: n = snprintf(b, sizeof b, "%#.0o|%#x|%#o", 0, 0, 0); break;
	case 5: n = snprintf(b, sizeof b, "%.0d|%+.0d|% .0d", 0, 0, 0); break;
	case 6: n = snprintf(b, sizeof b, "%08.3d|%-+6d|%+d", 42, 7, 0); break;
	case 7:
		n = snprintf(b, sizeof b, "%c%c%c", 'A', 0, 'B');
		r("n=%d b0=%d b1=%d b2=%d", n, b[0], b[1], b[2]);
		return;
	case 8: n = snprintf(b, sizeof b, "%lc|%lc", (wint_t)0xe9,
		    (wint_t)'Z'); break;
	case 9: n = snprintf(b, sizeof b, "%ls", L"a\u00e9"); break;
	case 10: n = snprintf(b, sizeof b, "%jd|%zd|%td", (intmax_t)-5,
		    (ssize_t)-6, (ptrdiff_t)-7); break;
	case 11: n = snprintf(b, sizeof b, "%La|%Lf|%Lg", 1.5L, 0.1L,
		    1e300L); break;
	case 12: n = snprintf(b, sizeof b, "%a|%a|%a", 1.0, 0.1, DBL_MIN); break;
	case 13: n = snprintf(b, sizeof b, "%g|%g|%g|%#g", 0.0, 1e-5,
		    123456789.0, 1.0); break;
	case 14: errno = ENOENT; n = snprintf(b, sizeof b, "%2$d %1$m", 7,
		    ERANGE); break;
	case 15:
		n = snprintf(t, 4, "%s", "abcdef");
		r("n=%d t=%s", n, esc(t));
		return;
	default: r("nocase"); return;
	}
	r("n=%d out=%s", n, esc(b));
}

static void
case_sc3(int i)
{
	char s[32], t[32], *q;
	int d, n, ret;
	double f;
	void *p;

	d = -1; n = -1; f = -1; p = NULL; q = NULL;
	strcpy(s, "(i)");
	strcpy(t, "(i)");
	switch (i) {
	case 0: ret = sscanf("0x1f", "%i", &d); break;
	case 1: ret = sscanf("077", "%i", &d); break;
	case 2: ret = sscanf("08", "%i", &d); break;
	case 3: ret = sscanf("0x1p3", "%lf", &f); break;
	case 4: ret = sscanf("3.5e2", "%lf", &f); break;
	case 5: ret = sscanf("abc", "%2c", s); s[2] = 0; break;
	case 6: ret = sscanf("", "%d", &d); break;
	case 7: ret = sscanf("a ", "a "); break;
	case 8: ret = sscanf("[x]", "%[]x]", s); break;
	case 9: ret = sscanf("^ab", "%[^^]", s); break;
	case 10: ret = sscanf("123456789012", "%3d%n", &d, &n); break;
	case 11: ret = sscanf("0x10", "%p", &p); break;
	case 12: ret = sscanf("hello", "%ms", &q); break;
	case 13: ret = sscanf("1,2,3", "%d,%d", &d, &n); break;
	default: r("nocase"); return;
	}
	r("ret=%d s=%s t=%s d=%d n=%d f=%g", ret, esc(s), esc(t), d, n, f);
	if (i == 11)
		r(" p=%p", p);
	if (i == 12) {
		r(" q=%s", q ? esc(q) : "(null)");
		free(q);
	}
}

/* ---------------- C230: regex corners ---------------- */

static void
case_reg4(int i)
{
	switch (i) {
	case 0: regshow("a{2,1}", REG_EXTENDED, "", 0, 1); break;
	case 1: regshow("(a", REG_EXTENDED, "a", 0, 2); break;
	case 2: regshow("a\\", REG_EXTENDED, "a\\", 0, 1); break;
	case 3: regshow("[[:alpha:]-z]+", REG_EXTENDED, "ab-z", 0, 1); break;
	case 4: regshow("[z-a]", REG_EXTENDED, "b", 0, 1); break;
	case 5: regshow("(a)(b)(c)(d)(e)(f)(g)(h)(i)", REG_EXTENDED,
		    "abcdefghi", 0, 8); break;
	case 6: regshow("^", REG_EXTENDED, "", REG_NOTBOL, 1); break;
	case 7: regshow("$", REG_EXTENDED, "", REG_NOTEOL, 1); break;
	case 8: regshow("a*", REG_EXTENDED, "b", 0, 1); break;
	case 9: regshow("\\<word\\>", REG_EXTENDED, "a word b", 0, 1); break;
	case 10: regshow("[[=a=]]", REG_EXTENDED, "a", 0, 1); break;
	case 11: regshow("[[.a.]]", REG_EXTENDED, "a", 0, 1); break;
	case 12: regshow("a\\{1,2\\}", 0, "aa", 0, 1); break;
	case 13: regshow("\\(a\\)\\1", 0, "aa", 0, 2); break;
	case 14: regshow("x{0}", REG_EXTENDED, "x", 0, 1); break;
	case 15: regshow("((a))", REG_EXTENDED, "a", 0, 3); break;
	default: r("nocase"); break;
	}
}

/* ---------------- C230: locale / multibyte breadth ---------------- */

static void
coll_one(const char *loc, const char *a, const char *b)
{
	char x1[128], x2[128];
	size_t n1, n2;
	int c, eq;

	c = strcoll(a, b);
	n1 = strxfrm(x1, a, sizeof x1);
	n2 = strxfrm(x2, b, sizeof x2);
	eq = -1;
	if (n1 < sizeof x1 && n2 < sizeof x2 && n1 == n2)
		eq = memcmp(x1, x2, n1) == 0;
	r("loc=%s a=%s b=%s cmp=%d n=%zu,%zu eq=%d", loc, esc(a), esc(b),
	    c < 0 ? -1 : c > 0 ? 1 : 0, n1, n2, eq);
}

static void
case_coll(int i)
{
	switch (i) {
	case 0: setlocale(LC_ALL, "C"); coll_one("C", "a", "b"); break;
	case 1: setlocale(LC_ALL, "C"); coll_one("C", "a", "A"); break;
	case 2: setlocale(LC_ALL, "C"); coll_one("C", "", "a"); break;
	case 3:
		if (setlocale(LC_ALL, "en_US.UTF-8"))
			coll_one("U", "a", "B");
		else
			r("SKIP no en_US.UTF-8");
		break;
	case 4:
		if (setlocale(LC_ALL, "en_US.UTF-8"))
			coll_one("U", "a", "A");
		else
			r("SKIP no en_US.UTF-8");
		break;
	case 5:
		if (setlocale(LC_ALL, "en_US.UTF-8"))
			coll_one("U", "\xc3\xa9", "e");
		else
			r("SKIP no en_US.UTF-8");
		break;
	case 6:
		if (setlocale(LC_ALL, "en_US.UTF-8"))
			coll_one("U", "a", "\xc3\xa1");
		else
			r("SKIP no en_US.UTF-8");
		break;
	case 7: {
		locale_t loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", NULL);
		int c;

		if (!loc) {
			r("SKIP no en_US.UTF-8");
			break;
		}
		c = strcoll_l("a", "B", loc);
		r("strcoll_l=%d", c < 0 ? -1 : c > 0 ? 1 : 0);
		freelocale(loc);
		break;
	}
	case 8: {
		wchar_t w[8];
		size_t n;

		setlocale(LC_ALL, "en_US.UTF-8");
		memset(w, 0, sizeof w);
		n = mbstowcs(w, "a\xc3\xa9", 8);
		r("n=%zu w=%lx,%lx", n, (unsigned long)w[0],
		    (unsigned long)w[1]);
		break;
	}
	case 9: {
		size_t n;

		setlocale(LC_ALL, "en_US.UTF-8");
		errno = 0;
		n = mbstowcs(NULL, "a\xff", 0);
		r("n=%zd errno=%d", (ssize_t)n, errno);
		break;
	}
	case 10: {
		wchar_t w[8];
		size_t n;

		setlocale(LC_ALL, "en_US.UTF-8");
		memset(w, 'x', sizeof w);
		n = mbstowcs(w, "abc", 2);
		r("n=%zu w=%lx,%lx", n, (unsigned long)w[0],
		    (unsigned long)w[1]);
		break;
	}
	case 11: {
		char m[16];
		size_t n;

		setlocale(LC_ALL, "en_US.UTF-8");
		memset(m, 0, sizeof m);
		n = wcstombs(m, L"a\u00e9", sizeof m);
		r("n=%zu m=%s", n, esc(m));
		break;
	}
	case 12: {
		const char *src = "a\xc3\xa9" "b";
		wchar_t w[8];
		size_t n;

		setlocale(LC_ALL, "en_US.UTF-8");
		memset(w, 0, sizeof w);
		n = mbsrtowcs(w, &src, 8, NULL);
		r("n=%zu left=%s w=%lx,%lx,%lx", n, esc(src),
		    (unsigned long)w[0], (unsigned long)w[1],
		    (unsigned long)w[2]);
		break;
	}
	case 13: {
		const wchar_t *wsrc = L"a\u00e9";
		char m[16];
		size_t n;

		setlocale(LC_ALL, "en_US.UTF-8");
		memset(m, 0, sizeof m);
		n = wcsrtombs(m, &wsrc, sizeof m, NULL);
		r("n=%zu m=%s left=%d", n, esc(m), wsrc != NULL);
		break;
	}
	case 14: {
		mbstate_t st;
		size_t n;

		setlocale(LC_ALL, "en_US.UTF-8");
		memset(&st, 0, sizeof st);
		n = mbrtowc(NULL, "\xc3", 1, &st);
		r("incomplete=%zd", (ssize_t)n);
		memset(&st, 0, sizeof st);
		errno = 0;
		n = mbrtowc(NULL, "\xff", 1, &st);
		r(" invalid=%zd errno=%d", (ssize_t)n, errno);
		memset(&st, 0, sizeof st);
		n = mbrtowc(NULL, "", 1, &st);
		r(" nul=%zd", (ssize_t)n);
		break;
	}
	case 15: {
		wchar_t w[4] = { 'a', 0xe9, 0 };
		int c;
		size_t n;

		setlocale(LC_ALL, "en_US.UTF-8");
		c = wcscoll(w, L"a");
		n = wcsxfrm(w, L"a\u00e9", 4);
		r("wcscoll=%d wcsxfrm=%zu", c < 0 ? -1 : c > 0 ? 1 : 0, n);
		break;
	}
	default: r("nocase"); break;
	}
}

/* ---------------- C230: stateful iconv ---------------- */

static const struct icase3 {
	const char *to, *from, *in;
	size_t inlen, cap;
} icases3[] = {
	{ "ISO-2022-JP", "UTF-8", "a\xe3\x81\x82" "b", 5, 256 },
	{ "ISO-2022-JP", "UTF-8", "a\xe3\x81\x82" "b", 5, 5 },
	{ "UTF-8", "ISO-2022-JP", "\x1b$B$\"\x1b(B", 8, 256 },
	{ "UTF-8", "UTF-8", "a\xc3", 2, 16 },
	{ "UTF-8", "UTF-8", "a\xff" "b", 3, 16 },
	{ "US-ASCII//IGNORE", "UTF-8", "a\xff" "b", 3, 16 },
	{ "US-ASCII//TRANSLIT", "UTF-8", "\xc3\xa9", 2, 16 },
	{ "UTF-8", "UTF-16LE", "A\x00\xd8\x00\xde", 6, 16 },
	{ "UTF-16", "UTF-8", "A", 1, 16 },
	{ "UTF-8", "EUC-JP", "\xa4\xa2", 2, 16 },
	{ "EUC-JP", "UTF-8", "\xa4", 1, 16 },
	{ "NO-SUCH-ENC", "UTF-8", "a", 1, 16 },
};

static void
case_iconv3(int i)
{
	const struct icase3 *c = &icases3[i];
	iconv_t cd;
	char out[256], *ip, *op;
	size_t il, ol, k, produced;
	int e, calls;

	cd = iconv_open(c->to, c->from);
	if (cd == (iconv_t)-1) {
		r("open_errno=%d", errno);
		return;
	}
	memset(out, 0, sizeof out);
	ip = (char *)c->in;
	il = c->inlen;
	op = out;
	ol = c->cap;
	e = 0;
	for (calls = 0; calls < 8; calls++) {
		k = iconv(cd, &ip, &il, &op, &ol);
		if (k != (size_t)-1)
			break;
		e = errno;
		if (e == E2BIG) {
			produced = (size_t)(op - out);
			if (produced + 8 >= sizeof out)
				break;
			ol = sizeof out - produced;
			continue;
		}
		break;
	}
	if (calls == 8) {
		r("loop");
	} else {
		int fl = iconv(cd, NULL, NULL, &op, &ol);

		produced = (size_t)(op - out);
		r("rc=%zd errno=%d calls=%d used=%zu left=%zu flush=%d",
		    (ssize_t)k, e, calls + 1, (size_t)(ip - c->in), il, fl);
		hexshow("out", out, produced);
	}
	iconv_close(cd);
}

/* ---------------- C230: fnmatch in two locales ---------------- */

static void
fnm_one(const char *pat, const char *str, int flags)
{
	int c, u;

	setlocale(LC_ALL, "C");
	c = fnmatch(pat, str, flags);
	if (setlocale(LC_ALL, "en_US.UTF-8"))
		u = fnmatch(pat, str, flags);
	else
		u = -99;
	r(" pat=%s str=%s fl=%d C=%d UTF8=%d", esc(pat), esc(str), flags,
	    c, u);
}

static void
case_fnm2(int i)
{
	switch (i) {
	case 0: fnm_one("*.txt", "a.txt", 0); break;
	case 1: fnm_one("a?c", "a\xc3\xa9" "c", 0); break;
	case 2: fnm_one("[[:alpha:]]", "\xc3\xa9", 0); break;
	case 3: fnm_one("a\\*b", "a*b", 0); break;
	case 4: fnm_one("a*b", "a/b", FNM_PATHNAME); break;
	case 5: fnm_one("*", ".a", FNM_PERIOD); break;
	case 6: fnm_one("A", "a", FNM_CASEFOLD); break;
	case 7: fnm_one("[a-z]", "B", FNM_CASEFOLD); break;
	case 8: fnm_one("*.c", "x.C", FNM_CASEFOLD); break;
	case 9: fnm_one("[!a]", "b", 0); break;
	case 10: fnm_one("a[", "a[", 0); break;
	case 11: fnm_one("[[:digit:]]", "7", 0); break;
	default: r("nocase"); break;
	}
}

/* ---------------- C230: dirname / basename edges ---------------- */

static void
case_path(int i)
{
	static const char *const ps[] = {
		"/usr/lib", "/usr/", "", "//", "a//b", "..", "/", "a/b//",
	};
	char a[PATH_MAX];
	const char *in = ps[i / 2];

	strcpy(a, in);
	if (i % 2 == 0)
		r("dirname(%s)=%s", esc(in), esc(dirname(a)));
	else
		r("basename(%s)=%s", esc(in), esc(basename(a)));
}

/* ---------------- C230: POSIX TZ strings ---------------- */

static void
tz2_show(const char *tz, time_t when)
{
	struct tm *t;

	tzsetstr(tz);
	t = localtime(&when);
	r("tz=%s when=%lld", tz, (long long)when);
	tmprint(t);
}

static void
case_tz2(int i)
{
	switch (i) {
	case 0: tz2_show("EST5EDT", 0); break;
	case 1: tz2_show("<+0530>-5:30", 0); break;
	case 2: tz2_show("GMT0BST,M3.5.0/1,M10.5.0/2", 1710000000); break;
	case 3: tz2_show("GMT0BST,M3.5.0/1,M10.5.0/2", 1700000000); break;
	case 4: tz2_show("UTC0", 1710000000); break;
	case 5: {
		char out[128];
		struct tm t;

		memset(&t, 0, sizeof t);
		t.tm_year = 124; t.tm_mon = 6; t.tm_mday = 1;
		t.tm_hour = 12; t.tm_isdst = 1;
		tzsetstr("EST5EDT");
		strftime(out, sizeof out, "%z|%Z|%s|%j", &t);
		r("out=%s", esc(out));
		break;
	}
	case 6: {
		struct tm t;
		char *e;

		memset(&t, 0, sizeof t);
		tzsetstr("EST5EDT");
		e = strptime("+0530", "%z", &t);
		r("end=%d off=%ld", e != NULL, (long)t.tm_gmtoff);
		break;
	}
	case 7: {
		struct tm t;
		char *e;

		memset(&t, 0, sizeof t);
		tzsetstr("EST5EDT");
		e = strptime("EST", "%Z", &t);
		r("end=%d isdst=%d", e != NULL, t.tm_isdst);
		break;
	}
	case 8: {
		struct tm t;
		time_t tt;

		memset(&t, 0, sizeof t);
		t.tm_year = 124; t.tm_mon = 0; t.tm_mday = 15; t.tm_hour = 12;
		t.tm_isdst = -1;
		tzsetstr("EST5EDT");
		tt = mktime(&t);
		r("epoch=%lld isdst=%d off=%ld", (long long)tt, t.tm_isdst,
		    (long)t.tm_gmtoff);
		break;
	}
	case 9: {
		time_t a = 1000000000, b = 1000000100;

		r("difftime=%g", difftime(b, a));
		break;
	}
	case 10: {
		if (access("/var/db/timezone/zoneinfo/America/New_York", R_OK) != 0)
			r("SKIP no tzdata");
		else
			tz2_show(":America/New_York", 1710000000);
		break;
	}
	default: r("nocase"); break;
	}
}

/* ---------------- C230: err / warn formats ---------------- */

static void
case_err2(int i)
{
	errno = 0;
	switch (i) {
	case 0: setprogname("myprog"); warnx("hello"); break;
	case 1: setprogname("p1"); errno = ENOENT; warnc(ENOENT, "wc"); break;
	case 2: setprogname("p2"); errc(3, EINVAL, "ec %d", 5); break;
	case 3: setprogname("/a/b/c"); r("prog=%s", getprogname()); break;
	case 4: setprogname(""); r("prog=[%s]", getprogname()); break;
	case 5: setprogname("p3"); errno = ERANGE; warnx("%m"); break;
	default: r("nocase"); break;
	}
}

/* ---------------- C230: setjmp / sigsetjmp masks ---------------- */

static jmp_buf jb2, jb3;
static sigjmp_buf sjb2;
static volatile sig_atomic_t jmpsig;

static void
jmpsig_handler(int sig)
{
	jmpsig = sig;
	siglongjmp(sjb2, 9);
}

static void
case_jmp2(int i)
{
	sigjmp_buf sj;
	sigset_t m, cur;
	struct sigaction sa, old;
	volatile int k;

	switch (i) {
	case 0:
		if (setjmp(jb2) == 0)
			longjmp(jb2, 0);
		else
			r("after0");
		break;
	case 1:
		if (sigsetjmp(sj, 1) == 0) {
			sigemptyset(&m);
			sigaddset(&m, SIGUSR1);
			sigprocmask(SIG_BLOCK, &m, NULL);
			siglongjmp(sj, 5);
		}
		sigprocmask(SIG_BLOCK, NULL, &cur);
		r("restored blocked=%d", sigismember(&cur, SIGUSR1));
		break;
	case 2:
		if (sigsetjmp(sj, 0) == 0) {
			sigemptyset(&m);
			sigaddset(&m, SIGUSR1);
			sigprocmask(SIG_BLOCK, &m, NULL);
			siglongjmp(sj, 5);
		}
		sigprocmask(SIG_BLOCK, NULL, &cur);
		r("kept blocked=%d", sigismember(&cur, SIGUSR1));
		sigprocmask(SIG_UNBLOCK, &m, NULL);
		break;
	case 3:
		sigemptyset(&m);
		sigprocmask(SIG_SETMASK, &m, NULL);
		memset(&sa, 0, sizeof sa);
		sa.sa_handler = jmpsig_handler;
		sigemptyset(&sa.sa_mask);
		sigaction(SIGUSR1, &sa, &old);
		jmpsig = 0;
		if (sigsetjmp(sjb2, 1) == 0)
			raise(SIGUSR1);
		sigprocmask(SIG_BLOCK, NULL, &cur);
		r("sig=%d blocked=%d", (int)jmpsig,
		    sigismember(&cur, SIGUSR1));
		sigaction(SIGUSR1, &old, NULL);
		break;
	case 4:
		k = 0;
		if (setjmp(jb2) == 0) {
			k = 1;
			longjmp(jb2, 7);
		}
		r("k=%d", k);
		break;
	case 5:
		if (setjmp(jb2) == 0) {
			if (setjmp(jb3) == 0)
				longjmp(jb2, 3);
			else
				r("inner");
		} else
			r("outer");
		break;
	default:
		r("nocase");
	}
}

/* ---------------- C230: sort edges ---------------- */

struct s2 {
	int key;
	int idx;
};

static int
s2cmp(const void *a, const void *b)
{
	const struct s2 *x = a, *y = b;

	return (x->key > y->key) - (x->key < y->key);
}

static int
s2cmp_arg(void *arg, const void *a, const void *b)
{
	int sign = *(int *)arg;

	return sign * s2cmp(a, b);
}

static int
s2icmp(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return (x > y) - (x < y);
}

static void
case_sort2(int i)
{
	struct s2 v[6] = {
		{ 2, 0 }, { 1, 1 }, { 2, 2 }, { 0, 3 }, { 1, 4 }, { 2, 5 },
	};
	int j, sign = -1;

	switch (i) {
	case 0:
		mergesort(v, 6, sizeof v[0], s2cmp);
		break;
	case 1:
		for (j = 0; j < 6; j++)
			v[j].key = 5 - j;
		qsort(v, 6, sizeof v[0], s2cmp);
		break;
	case 2:
		for (j = 0; j < 6; j++)
			v[j].key = 5 - j;
		qsort_r(v, 6, sizeof v[0], &sign, s2cmp_arg);
		break;
	case 3: {
		static const unsigned char *kp[4];
		unsigned char keys[4][5] = { "pear", "appl", "fig", "bana" };

		kp[0] = keys[0]; kp[1] = keys[1];
		kp[2] = keys[2]; kp[3] = keys[3];
		radixsort(kp, 4, NULL, 0);
		for (j = 0; j < 4; j++)
			r(" %s", kp[j]);
		return;
	}
	case 4: {
		static const unsigned char *kp[4];
		unsigned char keys[4][5] = { "pear", "appl", "fig", "bana" };

		kp[0] = keys[0]; kp[1] = keys[1];
		kp[2] = keys[2]; kp[3] = keys[3];
		sradixsort(kp, 4, NULL, 0);
		for (j = 0; j < 4; j++)
			r(" %s", kp[j]);
		return;
	}
	case 5: {
		int n[6] = { 3, 1, 3, 1, 3, 1 };

		heapsort(n, 6, sizeof n[0], s2icmp);
		for (j = 0; j < 6; j++)
			r(" %d", n[j]);
		return;
	}
	default:
		r("nocase");
		return;
	}
	for (j = 0; j < 6; j++)
		r(" %d/%d", v[j].key, v[j].idx);
}

/* ---------------- C230: newlocale by mask ---------------- */

static void
case_xl(int i)
{
	static const struct { const char *name; int mask; } ms[] = {
		{ "ALL", LC_ALL_MASK },
		{ "CTYPE", LC_CTYPE_MASK },
		{ "COLLATE", LC_COLLATE_MASK },
		{ "TIME", LC_TIME_MASK },
		{ "NUMERIC", LC_NUMERIC_MASK },
		{ "MESSAGES", LC_MESSAGES_MASK },
		{ "MONETARY", LC_MONETARY_MASK },
		{ "NONE", 0 },
	};
	locale_t loc;

	errno = 0;
	loc = newlocale(ms[i].mask, "en_US.UTF-8", NULL);
	r("mask=%s loc=%d errno=%d", ms[i].name, loc != NULL, errno);
	if (loc)
		freelocale(loc);
}

/* ---------------- main ---------------- */

/* ---------------- C230: stdio streams 2 ---------------- */

struct c230_ck {
	char data[64];
	size_t off;
	int reads, writes, seeks, closes;
};

static int
c230_ck_read(void *v, char *buf, int n)
{
	struct c230_ck *c = v;
	int k = 0;

	c->reads++;
	while (k < n && c->data[c->off])
		buf[k++] = c->data[c->off++];
	return k;
}

static int
c230_ck_write(void *v, const char *buf, int n)
{
	struct c230_ck *c = v;
	int k;

	c->writes++;
	for (k = 0; k < n && c->off < sizeof c->data; k++)
		c->data[c->off++] = buf[k];
	return k;
}

static fpos_t
c230_ck_seek(void *v, fpos_t off, int whence)
{
	struct c230_ck *c = v;
	fpos_t base = 0;

	c->seeks++;
	if (whence == SEEK_CUR)
		base = (fpos_t)c->off;
	else if (whence == SEEK_END)
		base = (fpos_t)strlen(c->data);
	c->off = (size_t)(base + off);
	return (fpos_t)c->off;
}

static int
c230_ck_close(void *v)
{
	struct c230_ck *c = v;

	c->closes++;
	return 0;
}

static void
case_stdio4(int i)
{
	static char m[64];
	char path[PATH_MAX], b[128];
	char *mb = NULL;
	size_t ms = 0, n;
	FILE *f;
	int k, k2;

	snprintf(path, sizeof path, "%s/s4-%d", c183_wd, i);
	memset(b, 0, sizeof b);
	switch (i) {
	case 0:
		f = fmemopen(NULL, 32, "w+");
		if (!f) {
			r("open=null errno=%d", errno);
			break;
		}
		fputs("hello", f);
		fflush(f);
		k = (int)ftell(f);
		rewind(f);
		n = fread(b, 1, sizeof b - 1, f);
		b[n] = 0;
		r("tell=%d n=%zu data=%s", k, n, esc(b));
		fclose(f);
		break;
	case 1:
		errno = 0;
		f = fmemopen(m, 0, "r");
		r("open=%d errno=%d", f != NULL, errno);
		if (f)
			fclose(f);
		break;
	case 2:
		memcpy(m, "ab\0cd", 6);
		f = fmemopen(m, 6, "r");
		if (!f) {
			r("open=null errno=%d", errno);
			break;
		}
		n = fread(b, 1, sizeof b - 1, f);
		k = feof(f) != 0;
		r("n=%zu eof=%d", n, k);
		hexshow("data", b, n);
		fclose(f);
		break;
	case 3:
		memset(m, 'q', sizeof m);
		m[0] = 'a';
		m[1] = 'b';
		f = fmemopen(m, 4, "r");
		if (!f) {
			r("open=null errno=%d", errno);
			break;
		}
		n = fread(b, 1, sizeof b - 1, f);
		r("n=%zu", n);
		hexshow("data", b, n);
		fclose(f);
		break;
	case 4:
		memset(m, 'Z', sizeof m);
		memcpy(m, "abc", 3);
		f = fmemopen(m, 8, "a");
		if (!f) {
			r("open=null errno=%d", errno);
			break;
		}
		k = (int)ftell(f);
		fputs("XY", f);
		k2 = (int)ftell(f);
		fflush(f);
		r("tell0=%d tell1=%d", k, k2);
		hexshow("buf", m, 8);
		fclose(f);
		break;
	case 5:
		memset(m, 'Z', sizeof m);
		f = fmemopen(m, 8, "w");
		if (!f) {
			r("open=null errno=%d", errno);
			break;
		}
		fputs("ab", f);
		k = (int)ftell(f);
		fflush(f);
		r("tell=%d", k);
		hexshow("buf", m, 8);
		fclose(f);
		break;
	case 6:
		memset(m, 0, sizeof m);
		memcpy(m, "abcdef", 6);
		f = fmemopen(m, 8, "r+");
		if (!f) {
			r("open=null errno=%d", errno);
			break;
		}
		k = fgetc(f);
		fseek(f, 1, SEEK_SET);
		k2 = fputc('X', f);
		fflush(f);
		r("c=%d put=%d", k, k2);
		hexshow("buf", m, 8);
		fclose(f);
		break;
	case 7:
		memset(m, 0, sizeof m);
		f = fmemopen(m, 4, "r+");
		if (!f) {
			r("open=null errno=%d", errno);
			break;
		}
		errno = 0;
		k = (int)fseek(f, 10, SEEK_SET);
		k2 = fputc('Q', f);
		r("seek=%d put=%d errno=%d", k, k2, errno);
		fclose(f);
		break;
	case 8:
		f = open_memstream(&mb, &ms);
		if (!f) {
			r("open=null errno=%d", errno);
			break;
		}
		fputs("abc", f);
		r("before=%zu", ms);
		fflush(f);
		r("after=%zu buf=%s", ms, esc(mb));
		fclose(f);
		r("closed=%zu buf=%s", ms, esc(mb));
		free(mb);
		break;
	case 9:
		f = open_memstream(&mb, &ms);
		if (!f) {
			r("open=null errno=%d", errno);
			break;
		}
		fputs("ab", f);
		fseek(f, 6, SEEK_SET);
		fputs("Z", f);
		fclose(f);
		r("size=%zu", ms);
		hexshow("buf", mb, ms);
		free(mb);
		break;
	case 10: {
		struct c230_ck ck;

		memset(&ck, 0, sizeof ck);
		strcpy(ck.data, "cookie-data");
		f = funopen(&ck, c230_ck_read, NULL, NULL, NULL);
		if (!f) {
			r("open=null errno=%d", errno);
			break;
		}
		n = fread(b, 1, sizeof b - 1, f);
		b[n] = 0;
		r("n=%zu data=%s reads=%d", n, esc(b), ck.reads);
		fclose(f);
		break;
	}
	case 11: {
		struct c230_ck ck;

		memset(&ck, 0, sizeof ck);
		f = funopen(&ck, NULL, c230_ck_write, c230_ck_seek,
		    c230_ck_close);
		if (!f) {
			r("open=null errno=%d", errno);
			break;
		}
		fputs("abc", f);
		fseek(f, 1, SEEK_SET);
		fputs("Z", f);
		fflush(f);
		r("w=%d s=%d c=%d data=%s off=%zu", ck.writes, ck.seeks,
		    ck.closes, esc(ck.data), ck.off);
		fclose(f);
		r("closes=%d", ck.closes);
		break;
	}
	case 12: {
		struct c230_ck ck;

		memset(&ck, 0, sizeof ck);
		f = funopen(&ck, NULL, c230_ck_write, NULL, NULL);
		if (!f) {
			r("open=null errno=%d", errno);
			break;
		}
		errno = 0;
		n = fread(b, 1, 4, f);
		r("n=%zu errno=%d ferror=%d", n, errno, ferror(f) != 0);
		fclose(f);
		break;
	}
	case 13:
		f = tmpfile();
		k = fwide(f, 0);
		fputc('a', f);
		k2 = fwide(f, 0);
		r("before=%d after_byte=%d set_wide=%d", k, k2, fwide(f, 1));
		fclose(f);
		break;
	case 14:
		f = tmpfile();
		fputs("xy", f);
		rewind(f);
		for (k = 0; k < 10; k++)
			ungetc('A' + k, f);
		r("g=");
		for (k = 0; k < 12; k++)
			r("%c", fgetc(f));
		fclose(f);
		break;
	case 15:
		f = tmpfile();
		fputs("abc", f);
		errno = 0;
		k = setvbuf(f, NULL, _IONBF, 0);
		r("setvbuf=%d errno=%d", k, errno);
		fclose(f);
		break;
	default:
		r("nocase");
	}
}

/* ---------------- C230: printf corners 2 ---------------- */

static void
case_pf3(int i)
{
	char b[512], t[8];
	int n, d = 0;

	b[0] = 0;
	t[0] = 0;
	switch (i) {
	case 0:
		n = snprintf(b, sizeof b, "%a|%.0a|%.1a|%.3a", 1.0, 1.0, 1.0,
		    1.0);
		break;
	case 1:
		n = snprintf(b, sizeof b, "%a|%a", 0.1, DBL_MAX);
		break;
	case 2:
		n = snprintf(b, sizeof b, "%A|%A", -1.5, 0.0);
		break;
	case 3:
		n = snprintf(b, sizeof b, "%a|%a|%A", (double)INFINITY,
		    (double)NAN, -(double)INFINITY);
		break;
	case 4:
		n = snprintf(b, sizeof b, "%2$*1$d|%1$d", 5, 42);
		break;
	case 5:
		n = snprintf(b, sizeof b, "%1$.*2$s", "abcdef", 3);
		break;
	case 6:
		n = snprintf(t, 4, "%500d", 7);
		r("n=%d t=%s", n, esc(t));
		return;
	case 7:
		n = snprintf(t, 8, "%.500f", 1.0);
		r("n=%d t=%s", n, esc(t));
		return;
	case 8:
		n = snprintf(b, sizeof b, "%1$s%2$n", "xy", &d);
		r("n=%d d=%d", n, d);
		return;
	case 9:
		n = snprintf(b, sizeof b, "%.2ls|%.3ls", L"\u00e9\u00e9",
		    L"\u00e9\u00e9");
		break;
	case 10:
		n = snprintf(b, sizeof b, "[%3c][%-3c]", 0, 'z');
		r("n=%d", n);
		hexshow("out", b, (size_t)(n > 0 ? n : 0));
		return;
	case 11:
		n = snprintf(b, sizeof b, "%'d|%'.3d", 1234567, 1234);
		break;
	case 12:
		n = snprintf(b, sizeof b, "%hhd|%hd|%hhu", 300, 70000, 300);
		break;
	case 13:
		n = snprintf(b, sizeof b, "%#.0e|%#.0f|%#.0g", 1.0, 2.0,
		    3.0);
		break;
	case 14:
		n = snprintf(b, sizeof b, "%g|%g|%.0g", 100000.0, 0.0001,
		    123.0);
		break;
	default:
		r("nocase");
		return;
	}
	r("n=%d out=%s", n, esc(b));
}

/* ---------------- C230: scanf corners 2 ---------------- */

static void
case_sc4(int i)
{
	char s[32], *q;
	int d, n, ret;
	double f;
	void *p;

	d = -1;
	n = -1;
	f = -1;
	q = NULL;
	p = NULL;
	s[0] = 0;
	switch (i) {
	case 0: ret = sscanf("0x1p3", "%la", &f); break;
	case 1: ret = sscanf("abcdef", "%3s", s); break;
	case 2: ret = sscanf("ab9", "%[a-z]", s); break;
	case 3: ret = sscanf("ab", "%d%n", &d, &n); break;
	case 4: ret = sscanf("nan", "%lf", &f); break;
	case 5: ret = sscanf("inf", "%lf", &f); break;
	case 6: {
		signed char hc = -1;

		ret = sscanf("300", "%hhd", &hc);
		d = hc;
		break;
	}
	case 7: ret = sscanf("12 34", "%*d%n", &n); break;
	case 8: ret = sscanf("12 34", "%2$d", &d, &d); break;
	case 9: ret = sscanf("abc", "%m[abc]", &q); break;
	case 10: ret = sscanf("xyz", "%c", s); break;
	case 11: ret = sscanf("5%", "%d%%", &d); break;
	default: r("nocase"); return;
	}
	r("ret=%d s=%s d=%d n=%d f=%g", ret, esc(s), d, n, f);
	if (i == 9) {
		r(" q=%s", q ? esc(q) : "(null)");
		free(q);
	}
	(void)p;
}

/* ---------------- C230: multibyte conversion corners ---------------- */

static void
case_mb3(int i)
{
	mbstate_t st;
	wchar_t wc;
	char buf[32];
	size_t k;
	const char *p;
	wint_t wi;

	memset(&st, 0, sizeof st);
	memset(buf, 0, sizeof buf);
	wc = 0;
	if (setlocale(LC_CTYPE, "en_US.UTF-8") == NULL) {
		r("SKIP no en_US.UTF-8");
		return;
	}
	switch (i) {
	case 0: k = mbrtowc(&wc, "\xc3\xa9", 2, &st); break;
	case 1: k = mbrtowc(&wc, "\xe2\x82\xac", 3, &st); break;
	case 2: k = mbrtowc(&wc, "\xf0\x9f\x98\x80", 4, &st); break;
	case 3:
		k = mbrtowc(&wc, "\xe2", 1, &st);
		r("first=%zu wc=%lx st=%d ", k, (unsigned long)wc,
		    mbsinit(&st));
		k = mbrtowc(&wc, "\x82\xac", 2, &st);
		r("second=%zu wc=%lx st=%d", k, (unsigned long)wc,
		    mbsinit(&st));
		return;
	case 4:
		errno = 0;
		k = mbrtowc(&wc, "\xff", 1, &st);
		r("k=%zu errno=%d wc=%lx", k, errno, (unsigned long)wc);
		return;
	case 5:
		k = mbrtowc(&wc, "\xe2\x82", 2, &st);
		r("k=%zu st=%d", k, mbsinit(&st));
		return;
	case 6:
		k = mbrtowc(&wc, "", 1, &st);
		r("k=%zu wc=%lx", k, (unsigned long)wc);
		return;
	case 7:
		k = wcrtomb(buf, L'\u00e9', &st);
		r("k=%zu", k);
		hexshow("bytes", buf, k <= sizeof buf ? k : 0);
		return;
	case 8:
		setlocale(LC_CTYPE, "C");
		errno = 0;
		k = wcrtomb(buf, L'\u00e9', &st);
		r("k=%zu errno=%d", k, errno);
		return;
	case 9:
		errno = 0;
		k = wcrtomb(buf, (wchar_t)0xd800, &st);
		r("k=%zu errno=%d", k, errno);
		return;
	case 10:
		p = "h\u00e9";
		k = mbsrtowcs(NULL, &p, 0, &st);
		r("k=%zu rest=%d", k, p != NULL && *p == 0);
		return;
	case 11: {
		const wchar_t *wsrc = L"h\u00e9";

		k = wcsrtombs(NULL, &wsrc, 0, &st);
		r("k=%zu", k);
		return;
	}
	case 12: {
		const char *src = "abcd";
		wchar_t wbuf[8];

		memset(wbuf, 0, sizeof wbuf);
		k = mbsnrtowcs(wbuf, &src, 2, 8, &st);
		r("k=%zu w0=%lx w1=%lx off=%d", k,
		    (unsigned long)wbuf[0], (unsigned long)wbuf[1],
		    (int)(src - (const char *)"abcd"));
		return;
	}
	case 13: {
		const wchar_t *wsrc = L"abcd";
		char cbuf[8];

		memset(cbuf, 0, sizeof cbuf);
		k = wcsnrtombs(cbuf, &wsrc, 2, 8, &st);
		r("k=%zu c0=%02x c1=%02x", k, (unsigned char)cbuf[0],
		    (unsigned char)cbuf[1]);
		return;
	}
	case 14:
		k = mbrlen("\xe2\x82", 2, &st);
		r("k=%zu", k);
		return;
	case 15:
		wi = btowc(0x80);
		r("btowc80=%x wctob_e9=%d btowc_eof=%x mbmax=%d",
		    (unsigned)wi, wctob(0xe9), (unsigned)btowc(EOF),
		    (int)MB_CUR_MAX);
		return;
	default:
		r("nocase");
		return;
	}
	hexshow("bytes", buf, k <= sizeof buf ? k : 0);
	r("k=%zu wc=%lx", k, (unsigned long)wc);
}

/* ---------------- C230: locale corners 3 ---------------- */

static void
case_loc3(int i)
{
	struct lconv *lc;
	locale_t loc, dup;

	switch (i) {
	case 0:
	case 1:
		if (i == 1 && setlocale(LC_ALL, "en_US.UTF-8") == NULL) {
			r("SKIP no en_US.UTF-8");
			break;
		}
		lc = localeconv();
		r("dp=%s ts=%s grp=%s fd=%d cs=%d ps=%d",
		    esc(lc->decimal_point), esc(lc->thousands_sep),
		    esc(lc->grouping), lc->frac_digits,
		    lc->currency_symbol ? (int)strlen(lc->currency_symbol) : -1,
		    lc->positive_sign ? (int)strlen(lc->positive_sign) : -1);
		break;
	case 2:
		r("%d %d %d", strcoll("a", "A"), strcoll("A", "a"),
		    strcoll("a", "b"));
		break;
	case 3:
		if (setlocale(LC_ALL, "en_US.UTF-8") == NULL) {
			r("SKIP no en_US.UTF-8");
			break;
		}
		r("%d %d", strcoll("\xc3\xa9", "e"), strcoll("e", "\xc3\xa9"));
		break;
	case 4:
		errno = 0;
		r("ret=%d errno=%d", (int)strxfrm(NULL, "abc", 0), errno);
		break;
	case 5:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		r("loc=%d ctype=%s", loc != NULL,
		    loc ? querylocale(LC_CTYPE_MASK, loc) : "-");
		if (loc)
			freelocale(loc);
		break;
	case 6:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		dup = loc ? duplocale(loc) : NULL;
		r("dup=%d ctype=%s", dup != NULL,
		    dup ? querylocale(LC_CTYPE_MASK, dup) : "-");
		if (dup)
			freelocale(dup);
		if (loc)
			freelocale(loc);
		break;
	case 7:
		r("C mb=%d", (int)MB_CUR_MAX);
		if (setlocale(LC_ALL, "en_US.UTF-8"))
			r(" utf8 mb=%d", (int)MB_CUR_MAX);
		else
			r(" SKIP no en_US.UTF-8");
		break;
	case 8:
		r("C cs=%s", nl_langinfo(CODESET));
		if (setlocale(LC_ALL, "en_US.UTF-8"))
			r(" utf8 cs=%s", nl_langinfo(CODESET));
		else
			r(" SKIP no en_US.UTF-8");
		break;
	case 9:
		r("initial=%s", setlocale(LC_ALL, NULL));
		setlocale(LC_ALL, "C");
		r(" reset=%s", setlocale(LC_ALL, NULL));
		break;
	case 10:
		if (setlocale(LC_ALL, "en_US.UTF-8") == NULL) {
			r("SKIP no en_US.UTF-8");
			break;
		}
		lc = localeconv();
		r("grp=%s ts=%s", esc(lc->grouping), esc(lc->thousands_sep));
		break;
	default:
		r("nocase");
	}
}

/* ---------------- C230: iconv error corners ---------------- */

static void
case_iconv4(int i)
{
	struct {
		const char *to, *from, *in;
		size_t inlen, outcap;
	} t;
	iconv_t cd;
	char out[64], inb[32];
	char *ip, *op;
	size_t inl, outl, k;
	int e;

	memset(&t, 0, sizeof t);
	out[0] = 0;
	inb[0] = 0;
	switch (i) {
	case 0: t.to = "UTF-16LE"; t.from = "UTF-8"; t.in = "a\xc3\xa9"; t.inlen = 3; t.outcap = sizeof out; break;
	case 1: t.to = "UTF-8"; t.from = "UTF-16LE"; t.in = "a\x00\xe9\x00"; t.inlen = 4; t.outcap = sizeof out; break;
	case 2: t.to = "UTF-8"; t.from = "UTF-16"; t.in = "\xff\xfe" "a\x00"; t.inlen = 4; t.outcap = sizeof out; break;
	case 3: t.to = "UTF-32LE"; t.from = "UTF-8"; t.in = "\xe2\x82\xac"; t.inlen = 3; t.outcap = sizeof out; break;
	case 4: t.to = "UTF-8"; t.from = "UTF-8"; t.in = "a\xff" "b"; t.inlen = 3; t.outcap = sizeof out; break;
	case 5: t.to = "UTF-8"; t.from = "UTF-8"; t.in = "a\xc3"; t.inlen = 2; t.outcap = sizeof out; break;
	case 6: t.to = "UTF-8"; t.from = "UTF-8"; t.in = "abcd"; t.inlen = 4; t.outcap = 2; break;
	case 7: t.to = "UTF-8"; t.from = "UTF-8"; t.in = "a\xc3\xa9"; t.inlen = 3; t.outcap = 2; break;
	case 8: t.to = "US-ASCII//IGNORE"; t.from = "UTF-8"; t.in = "a\xff" "z"; t.inlen = 3; t.outcap = sizeof out; break;
	case 9: t.to = "US-ASCII//TRANSLIT"; t.from = "UTF-8"; t.in = "h\xc3\xa9"; t.inlen = 3; t.outcap = sizeof out; break;
	case 10: t.to = "ISO-2022-JP"; t.from = "UTF-8"; t.in = "abc"; t.inlen = 3; t.outcap = sizeof out; break;
	case 11: t.to = "NOPE-ENC"; t.from = "UTF-8"; t.in = ""; t.inlen = 0; t.outcap = sizeof out; break;
	default: r("nocase"); return;
	}
	errno = 0;
	cd = iconv_open(t.to, t.from);
	if (cd == (iconv_t)-1) {
		r("open=-1 errno=%d", errno);
		return;
	}
	memcpy(inb, t.in, t.inlen);
	ip = inb;
	inl = t.inlen;
	op = out;
	outl = t.outcap;
	k = iconv(cd, &ip, &inl, &op, &outl);
	e = errno;
	r("k=%zd errno=%d inleft=%zu outleft=%zu", (ssize_t)k, e, inl,
	    outl);
	hexshow("out", out, (size_t)(op - out));
	if (i == 10) {
		outl = t.outcap - (size_t)(op - out);
		k = iconv(cd, NULL, NULL, &op, &outl);
		r("flush=%zd errno=%d outleft=%zu", (ssize_t)k, errno,
		    outl);
		hexshow("flushed", out, (size_t)(op - out));
	}
	iconv_close(cd);
}

/* ---------------- C230: regex anchors and limits ---------------- */

static void
case_reg5(int i)
{
	regex_t re;
	regmatch_t pm[2];
	char err[128];
	int rc;

	switch (i) {
	case 0: regshow("^b", REG_EXTENDED | REG_NEWLINE, "a\nb", 0, 1); break;
	case 1: regshow("a$", REG_EXTENDED | REG_NEWLINE, "a\nb", 0, 1); break;
	case 2: regshow(".", REG_EXTENDED | REG_NEWLINE, "\n", 0, 1); break;
	case 3: regshow("[^x]", REG_EXTENDED | REG_NEWLINE, "\n", 0, 1); break;
	case 4: regshow("(a)\\1", REG_EXTENDED, "aa", 0, 2); break;
	case 5: regshow("\\1", REG_EXTENDED, "aa", 0, 1); break;
	case 6: regshow("a{0,3}", REG_EXTENDED, "aaaa", 0, 1); break;
	case 7: regshow("[[:<:]]foo[[:>:]]", REG_EXTENDED, "a foo b", 0, 1); break;
	case 8: regshow("x", REG_NOSUB, "x", 0, 0); break;
	case 9: regshow("$(a)", REG_EXTENDED, "a", 0, 1); break;
	case 10: regshow("a*", REG_EXTENDED, "bbb", 0, 1); break;
	case 11: regshow("\\<a", REG_EXTENDED, "a", 0, 1); break;
	case 12: regshow("^$", REG_EXTENDED | REG_NEWLINE, "a\n\nb", 0, 1); break;
	case 13: regshow("[[:alpha:]]+", REG_EXTENDED, "abc", 0, 1); break;
	case 14:
		memset(&pm, 0, sizeof pm);
		pm[0].rm_so = 2;
		pm[0].rm_eo = 3;
		rc = regcomp(&re, "b", REG_EXTENDED);
		if (rc != 0) {
			regerror(rc, &re, err, sizeof err);
			r("comp=%d(%s)", rc, esc(err));
			return;
		}
		rc = regexec(&re, "xxbxx", 2, pm, REG_STARTEND);
		r("exec=%d m0=%ld,%ld", rc, (long)pm[0].rm_so,
		    (long)pm[0].rm_eo);
		regfree(&re);
		break;
	default:
		r("nocase");
	}
}

/* ---------------- C230: glob flags ---------------- */

static void
globshow(const char *pat, int flags, int offs)
{
	glob_t g;
	size_t j;
	int rc;

	memset(&g, 0, sizeof g);
	g.gl_offs = (size_t)offs;
	rc = glob(pat, flags, NULL, &g);
	r("rc=%d", rc);
	if (rc == 0) {
		r(" n=%zu mag=%d", g.gl_pathc,
		    (g.gl_flags & GLOB_MAGCHAR) != 0);
		for (j = 0; j < (size_t)offs; j++)
			r(" pad%zu=%d", j, g.gl_pathv[j] == NULL);
		for (j = 0; j < g.gl_pathc; j++)
			r(" [%zu]=%s", j, rel(g.gl_pathv[j + offs]));
	}
	globfree(&g);
}

static void
case_glob3(int i)
{
	glob_t g;
	int k, k2;

	if (!mkcase()) {
		r("mkcase failed");
		return;
	}
	touch("a.txt");
	touch("b.c");
	touch("b.txt");
	touch("c.txt");
	touch("sp ace");
	touch("a*");
	touch(".hidden");
	mkdir("dd", 0755);
	touch("dd/e.txt");
	symlink("dd", "link");
	switch (i) {
	case 0: globshow("*.txt", 0, 0); break;
	case 1: globshow("zzz", 0, 0); break;
	case 2: globshow("zzz", GLOB_NOCHECK, 0); break;
	case 3: globshow("dd", GLOB_MARK, 0); break;
	case 4: globshow("*", GLOB_MARK, 0); break;
	case 5: globshow("{a,b}.txt", GLOB_BRACE, 0); break;
	case 6:
		setenv("HOME", c183_wd, 1);
		globshow("~/a.txt", GLOB_TILDE, 0);
		break;
	case 7: globshow("a\\*", 0, 0); break;
	case 8: globshow("a\\*", GLOB_NOESCAPE, 0); break;
	case 9:
		memset(&g, 0, sizeof g);
		k = glob("a*", 0, NULL, &g);
		k2 = glob("*.c", GLOB_APPEND, NULL, &g);
		r("k=%d,%d n=%zu", k, k2, g.gl_pathc);
		{
			size_t j;

			for (j = 0; j < g.gl_pathc; j++)
				r(" [%zu]=%s", j, rel(g.gl_pathv[j]));
		}
		globfree(&g);
		break;
	case 10: globshow("*.txt", GLOB_DOOFFS, 2); break;
	case 11: globshow("a*", GLOB_MAGCHAR, 0); break;
	case 12: globshow("abc", GLOB_MAGCHAR, 0); break;
	case 13: globshow("a.txt/*", GLOB_ERR, 0); break;
	case 14: globshow("a.txt/*", 0, 0); break;
	case 15: globshow("a.txt/", 0, 0); break;
	default: r("nocase");
	}
}

/* ---------------- C230: strftime breadth ---------------- */

static void
case_sftime2(int i)
{
	static const char *fmts[] = {
		"%s", "%z|%Z", "%e|%k|%l", "%U|%W|%V", "%G|%g",
		"%P|%p|%r", "%+", "%F|%T", "%j|%C", "%D|%h|%n|%t",
		"%Q", "%A|%a|%B|%b", "%c|%x|%X", "%%%Y",
	};
	struct tm tm;
	char b[256];
	size_t n;

	if (i >= (int)(sizeof fmts / sizeof fmts[0])) {
		r("nocase");
		return;
	}
	memset(&tm, 0, sizeof tm);
	tm.tm_year = 121;
	tm.tm_mon = 2;
	tm.tm_mday = 4;
	tm.tm_hour = 5;
	tm.tm_min = 6;
	tm.tm_sec = 7;
	tm.tm_isdst = 0;
	if (mktime(&tm) == (time_t)-1) {
		r("mktime failed");
		return;
	}
	memset(b, 0, sizeof b);
	n = strftime(b, sizeof b, fmts[i], &tm);
	r("n=%zu out=%s", n, esc(b));
}

/* ---------------- C230: strptime breadth ---------------- */

static void
case_sptime2(int i)
{
	static const struct { const char *in, *fmt; } pt[] = {
		{ "68", "%y" }, { "69", "%y" }, { "70", "%y" },
		{ "99", "%y" }, { "00", "%y" }, { "2020-02-29", "%Y-%m-%d" },
		{ "20 21-03", "%C %y-%m" }, { "2020 05", "%Y %U" },
		{ "2020 05", "%Y %W" }, { "1600000000", "%s" },
		{ "+0530", "%z" }, { "UTC", "%Z" },
		{ "2020-01-02x", "%Y-%m-%d" }, { "12:34", "%H:%M" },
		{ "Thu Mar 4 2021", "%a %b %e %Y" },
		{ "2021-03-04 05:06:07", "%F %T" },
	};
	struct tm tm;
	const char *end;

	if (i >= (int)(sizeof pt / sizeof pt[0])) {
		r("nocase");
		return;
	}
	memset(&tm, 0, sizeof tm);
	tm.tm_sec = 999;
	tm.tm_min = 999;
	tm.tm_hour = 999;
	tm.tm_mday = 999;
	tm.tm_mon = 999;
	tm.tm_year = 999;
	tm.tm_wday = 999;
	tm.tm_yday = 999;
	tm.tm_isdst = 999;
	end = strptime(pt[i].in, pt[i].fmt, &tm);
	r("end=%d y=%d m=%d d=%d H=%d M=%d S=%d wd=%d yd=%d dst=%d",
	    end ? (int)(end - pt[i].in) : -1, tm.tm_year, tm.tm_mon,
	    tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, tm.tm_wday,
	    tm.tm_yday, tm.tm_isdst);
}

/* ---------------- C230: pwd/grp ---------------- */

static void
case_pwdgrp(int i)
{
	struct passwd pw, *res;
	struct group gr, *gres;
	char buf[1024];
	int k, ng, groups[16];

	res = NULL;
	gres = NULL;
	switch (i) {
	case 0:
		errno = 0;
		res = (struct passwd *)1;
		k = getpwnam_r("no-such-user-xyz", &pw, buf, sizeof buf,
		    &res);
		r("k=%d resnull=%d errno=%d", k, res == NULL, errno);
		break;
	case 1:
		res = NULL;
		k = getpwuid_r(0, &pw, buf, sizeof buf, &res);
		r("k=%d ok=%d name=%s uid=%d gid=%d", k, res != NULL,
		    res ? res->pw_name : "-", res ? (int)res->pw_uid : -1,
		    res ? (int)res->pw_gid : -1);
		break;
	case 2:
		res = NULL;
		k = getpwnam_r("root", &pw, buf, sizeof buf, &res);
		r("k=%d ok=%d name=%s uid=%d gid=%d", k, res != NULL,
		    res ? res->pw_name : "-", res ? (int)res->pw_uid : -1,
		    res ? (int)res->pw_gid : -1);
		break;
	case 3:
		errno = 0;
		res = (struct passwd *)1;
		k = getpwuid_r(999999, &pw, buf, sizeof buf, &res);
		r("k=%d resnull=%d errno=%d", k, res == NULL, errno);
		break;
	case 4:
		gres = NULL;
		k = getgrgid_r(0, &gr, buf, sizeof buf, &gres);
		r("k=%d ok=%d name=%s gid=%d", k, gres != NULL,
		    gres ? gres->gr_name : "-",
		    gres ? (int)gres->gr_gid : -1);
		break;
	case 5:
		errno = 0;
		gres = (struct group *)1;
		k = getgrnam_r("no-such-group-xyz", &gr, buf, sizeof buf,
		    &gres);
		r("k=%d resnull=%d errno=%d", k, gres == NULL, errno);
		break;
	case 6:
		ng = 16;
		k = getgrouplist("no-such-user-xyz", 42, groups, &ng);
		r("k=%d g0_42=%d", k, ng > 0 && groups[0] == 42);
		break;
	case 7:
		errno = 0;
		res = (struct passwd *)1;
		k = getpwnam_r("root", &pw, buf, 4, &res);
		r("k=%d resnull=%d errno=%d", k, res == NULL, errno);
		break;
	case 8: {
		struct passwd *p1, *p2;
		char n1[64], n2[64];

		n1[0] = n2[0] = 0;
		setpwent();
		p1 = getpwent();
		if (p1)
			snprintf(n1, sizeof n1, "%s", p1->pw_name);
		endpwent();
		setpwent();
		p2 = getpwent();
		if (p2)
			snprintf(n2, sizeof n2, "%s", p2->pw_name);
		endpwent();
		r("same=%d nonnull=%d", strcmp(n1, n2) == 0,
		    p1 != NULL && p2 != NULL);
		break;
	}
	default:
		r("nocase");
	}
}

/* ---------------- C230: fts depth and cycles ---------------- */

static int
c198_namecmp(const FTSENT **a, const FTSENT **b)
{
	return strcmp((*a)->fts_name, (*b)->fts_name);
}

static int
c198_revcmp(const FTSENT **a, const FTSENT **b)
{
	return strcmp((*b)->fts_name, (*a)->fts_name);
}

static void
case_fts2(int i)
{
	FTS *ft;
	FTSENT *e;
	char *argv[2];
	char deep[PATH_MAX];
	int k, cnt, seen;

	if (!mkcase()) {
		r("mkcase failed");
		return;
	}
	mkdir("t", 0755);
	touch("t/a");
	mkdir("t/b", 0755);
	touch("t/b/c");
	mkdir("t/d", 0755);
	mkdir("t/d/e", 0755);
	touch("t/d/e/f");
	symlink(".", "t/loop");
	symlink("a", "t/lf");
	strcpy(deep, "deep");
	mkdir(deep, 0755);
	for (k = 0; k < 20; k++) {
		char sub[16];

		snprintf(sub, sizeof sub, "/%02d", k);
		strcat(deep, sub);
		mkdir(deep, 0755);
	}
	argv[1] = NULL;
	switch (i) {
	case 0:
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, c198_namecmp);
		if (!ft) {
			r("open=null errno=%d", errno);
			return;
		}
		while ((e = fts_read(ft)) != NULL)
			r("%s=%d ", rel(e->fts_path), e->fts_info);
		fts_close(ft);
		break;
	case 1:
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL | FTS_NOSTAT, c198_namecmp);
		if (!ft) {
			r("open=null errno=%d", errno);
			return;
		}
		while ((e = fts_read(ft)) != NULL)
			r("%s=%d ", rel(e->fts_path), e->fts_info);
		fts_close(ft);
		break;
	case 2:
		argv[0] = "t";
		ft = fts_open(argv, FTS_LOGICAL, c198_namecmp);
		if (!ft) {
			r("open=null errno=%d", errno);
			return;
		}
		cnt = 0;
		while ((e = fts_read(ft)) != NULL && cnt++ < 30)
			r("%s=%d ", rel(e->fts_path), e->fts_info);
		r("stop=%d", cnt);
		fts_close(ft);
		break;
	case 3:
		argv[0] = "t/loop";
		ft = fts_open(argv, FTS_LOGICAL | FTS_COMFOLLOW, c198_namecmp);
		if (!ft) {
			r("open=null errno=%d", errno);
			return;
		}
		cnt = 0;
		while ((e = fts_read(ft)) != NULL && cnt++ < 20)
			r("%s=%d ", rel(e->fts_path), e->fts_info);
		fts_close(ft);
		break;
	case 4:
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, c198_namecmp);
		if (!ft) {
			r("open=null errno=%d", errno);
			return;
		}
		e = fts_read(ft);
		r("root=%s=%d", rel(e->fts_path), e->fts_info);
		for (e = fts_children(ft, 0); e; e = e->fts_link)
			r(" %s=%d", e->fts_name, e->fts_info);
		fts_close(ft);
		break;
	case 5:
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, c198_revcmp);
		if (!ft) {
			r("open=null errno=%d", errno);
			return;
		}
		e = fts_read(ft);
		r("root=%s", rel(e->fts_path));
		for (e = fts_children(ft, 0); e; e = e->fts_link)
			r(" %s", e->fts_name);
		fts_close(ft);
		break;
	case 6:
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) {
			r("open=null errno=%d", errno);
			return;
		}
		cnt = 0;
		seen = 0;
		while ((e = fts_read(ft)) != NULL) {
			cnt++;
			if (strcmp(e->fts_name, "b") == 0 &&
			    e->fts_info == FTS_D && !seen) {
				seen = fts_set(ft, e, FTS_SKIP);
				r("skip=%d ", seen);
			}
			if (strstr(e->fts_path, "b/c"))
				r("bad=%s ", rel(e->fts_path));
		}
		r("n=%d", cnt);
		fts_close(ft);
		break;
	case 7:
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) {
			r("open=null errno=%d", errno);
			return;
		}
		seen = 0;
		cnt = 0;
		while ((e = fts_read(ft)) != NULL) {
			if (strcmp(e->fts_name, "a") == 0 &&
			    e->fts_info == FTS_F) {
				cnt++;
				if (!seen) {
					seen = 1;
					fts_set(ft, e, FTS_AGAIN);
				}
			}
		}
		r("visits=%d", cnt);
		fts_close(ft);
		break;
	case 8:
		argv[0] = "deep";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) {
			r("open=null errno=%d", errno);
			return;
		}
		cnt = 0;
		seen = 0;
		while ((e = fts_read(ft)) != NULL) {
			cnt++;
			if (e->fts_level > seen)
				seen = e->fts_level;
		}
		r("n=%d maxlevel=%d", cnt, seen);
		fts_close(ft);
		break;
	case 9:
		argv[0] = "no-such-path";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) {
			r("open=null errno=%d", errno);
			return;
		}
		errno = 0;
		e = fts_read(ft);
		r("read=%d errno=%d", e != NULL, errno);
		fts_close(ft);
		break;
	case 10:
		argv[0] = "t/a";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) {
			r("open=null errno=%d", errno);
			return;
		}
		e = fts_read(ft);
		r("%s=%d level=%d", rel(e->fts_path), e->fts_info,
		    e->fts_level);
		fts_close(ft);
		break;
	default:
		r("nocase");
	}
}

/* ---------------- C230: termios/tty breadth ---------------- */

static void
case_tio(int i)
{
	struct termios tio, tio2;
	struct winsize ws;
	char name[128];
	int m, s, k, k2;

	if (openpty(&m, &s, NULL, NULL, NULL) != 0) {
		r("openpty=-1 errno=%d", errno);
		return;
	}
	memset(&tio, 0, sizeof tio);
	memset(&tio2, 0, sizeof tio2);
	switch (i) {
	case 0:
		k = tcgetattr(s, &tio);
		r("k=%d iflag=%lx oflag=%lx cflag=%lx lflag=%lx", k,
		    (unsigned long)tio.c_iflag, (unsigned long)tio.c_oflag,
		    (unsigned long)tio.c_cflag, (unsigned long)tio.c_lflag);
		break;
	case 1:
		tcgetattr(s, &tio);
		cfmakeraw(&tio);
		k = tcsetattr(s, TCSANOW, &tio);
		tcgetattr(s, &tio2);
		r("k=%d iflag=%lx oflag=%lx cflag=%lx lflag=%lx", k,
		    (unsigned long)tio2.c_iflag,
		    (unsigned long)tio2.c_oflag,
		    (unsigned long)tio2.c_cflag,
		    (unsigned long)tio2.c_lflag);
		break;
	case 2:
		tcgetattr(s, &tio);
		r("ispeed=%lu ospeed=%lu",
		    (unsigned long)cfgetispeed(&tio),
		    (unsigned long)cfgetospeed(&tio));
		break;
	case 3:
		tcgetattr(s, &tio);
		k = cfsetispeed(&tio, B9600);
		k2 = cfsetospeed(&tio, B19200);
		tcsetattr(s, TCSANOW, &tio);
		tcgetattr(s, &tio2);
		r("k=%d,%d ispeed=%lu ospeed=%lu", k, k2,
		    (unsigned long)cfgetispeed(&tio2),
		    (unsigned long)cfgetospeed(&tio2));
		break;
	case 4:
		tcgetattr(s, &tio);
		errno = 0;
		k = cfsetspeed(&tio, (speed_t)12345);
		r("k=%d errno=%d ispeed=%lu ospeed=%lu", k, errno,
		    (unsigned long)cfgetispeed(&tio),
		    (unsigned long)cfgetospeed(&tio));
		break;
	case 5:
		tcgetattr(s, &tio);
		tio.c_cc[VMIN] = 3;
		tio.c_cc[VTIME] = 7;
		tcsetattr(s, TCSANOW, &tio);
		tcgetattr(s, &tio2);
		r("vmin=%d vtime=%d", (int)tio2.c_cc[VMIN],
		    (int)tio2.c_cc[VTIME]);
		break;
	case 6:
		tcgetattr(s, &tio);
		tio.c_cflag |= PARENB | PARODD;
		tcsetattr(s, TCSANOW, &tio);
		tcgetattr(s, &tio2);
		r("parenb=%d parodd=%d", (tio2.c_cflag & PARENB) != 0,
		    (tio2.c_cflag & PARODD) != 0);
		break;
	case 7:
		tcgetattr(s, &tio);
		tio.c_cflag = (tio.c_cflag & ~(tcflag_t)CSIZE) | CS7;
		tcsetattr(s, TCSANOW, &tio);
		tcgetattr(s, &tio2);
		r("cs7=%d cs8=%d", (tio2.c_cflag & CSIZE) == CS7,
		    (tio2.c_cflag & CSIZE) == CS8);
		break;
	case 8:
		k = tcflush(s, TCIFLUSH);
		k2 = tcdrain(s);
		r("flush=%d drain=%d", k, k2);
		break;
	case 9: {
		char path[PATH_MAX];
		FILE *f;

		snprintf(path, sizeof path, "%s/tio-file", c183_wd);
		f = fopen(path, "w");

		if (!f) {
			r("open failed");
			break;
		}
		errno = 0;
		k = tcgetattr(fileno(f), &tio);
		r("k=%d errno=%d", k, errno);
		fclose(f);
		break;
	}
	case 10:
		memset(&ws, 0, sizeof ws);
		ws.ws_row = 24;
		ws.ws_col = 80;
		k = ioctl(s, TIOCSWINSZ, &ws);
		memset(&ws, 0, sizeof ws);
		k2 = ioctl(s, TIOCGWINSZ, &ws);
		r("k=%d,%d row=%d col=%d", k, k2, ws.ws_row, ws.ws_col);
		break;
	case 11:
		errno = 0;
		k = ttyname_r(s, name, sizeof name);
		r("k=%d errno=%d prefix=%d", k, errno,
		    k == 0 && strncmp(name, "/dev/", 5) == 0);
		break;
	case 12:
		r("master=%d slave=%d", isatty(m), isatty(s));
		break;
	case 13: {
		const char *p = ptsname(s);

		r("ptr=%d prefix=%d", p != NULL,
		    p && strncmp(p, "/dev/", 5) == 0);
		break;
	}
	default:
		r("nocase");
	}
	close(m);
	close(s);
}

/* ---------------- C230: syslog masks 2 ---------------- */

static void
case_syslog2(int i)
{
	int k, k2;

	switch (i) {
	case 0:
		k = setlogmask(LOG_UPTO(LOG_WARNING));
		r("old=%#x new=%#x", (unsigned)k,
		    (unsigned)setlogmask(0));
		break;
	case 1:
		k = setlogmask(LOG_MASK(LOG_ERR));
		k2 = setlogmask(0);
		r("prev=%#x cur=%#x", (unsigned)k, (unsigned)k2);
		break;
	case 2:
		for (k = 0; k < 8; k++)
			r("%#x ", (unsigned)LOG_MASK(k));
		break;
	case 3:
		r("%#x %d", (unsigned)LOG_MAKEPRI(LOG_USER, LOG_INFO),
		    LOG_PRI(LOG_MAKEPRI(LOG_DAEMON, LOG_DEBUG)));
		break;
	case 4:
		r("%#x", (unsigned)LOG_UPTO(LOG_DEBUG));
		break;
	case 5:
		closelog();
		openlog("C230", LOG_PID, LOG_USER);
		k = setlogmask(LOG_UPTO(LOG_ERR));
		r("k=%#x", (unsigned)k);
		closelog();
		break;
	default:
		r("nocase");
	}
}

/* ---------------- C230: dbm edges ---------------- */

static void
case_dbm2(int i)
{
	char path[PATH_MAX], kbuf[16], vbuf[1200];
	DBM *db;
	datum key, val, got;
	int k, j, cnt, sum;
	char seen[5];

	snprintf(path, sizeof path, "%s/d2-%d", c183_wd, i);
	db = NULL;
	switch (i) {
	case 0:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) {
			r("open=null errno=%d", errno);
			break;
		}
		got = dbm_firstkey(db);
		r("dsize=%d fetch=%d", got.dsize,
		    dbm_fetch(db, got).dptr != NULL);
		break;
	case 1:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		for (k = 0; k < 5; k++) {
			snprintf(kbuf, sizeof kbuf, "k%d", k);
			snprintf(vbuf, sizeof vbuf, "v%d", k * 10);
			key.dptr = kbuf;
			key.dsize = 2;
			val.dptr = vbuf;
			val.dsize = 2 + k;
			dbm_store(db, key, val, DBM_INSERT);
		}
		dbm_close(db);
		db = dbm_open(path, O_RDONLY, 0);
		strcpy(kbuf, "k3");
		key.dptr = kbuf;
		key.dsize = 2;
		got = dbm_fetch(db, key);
		r("dsize=%d data=%.*s", got.dsize, got.dsize > 0 ? got.dsize : 0,
		    got.dptr ? got.dptr : "");
		break;
	case 2:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		strcpy(kbuf, "dup");
		key.dptr = kbuf;
		key.dsize = 3;
		val.dptr = "one";
		val.dsize = 3;
		k = dbm_store(db, key, val, DBM_INSERT);
		val.dptr = "two";
		r("first=%d second=%d", k,
		    dbm_store(db, key, val, DBM_INSERT));
		break;
	case 3:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		strcpy(kbuf, "dup");
		key.dptr = kbuf;
		key.dsize = 3;
		val.dptr = "one";
		val.dsize = 3;
		dbm_store(db, key, val, DBM_INSERT);
		val.dptr = "two";
		k = dbm_store(db, key, val, DBM_REPLACE);
		got = dbm_fetch(db, key);
		r("k=%d data=%.*s", k, got.dsize > 0 ? got.dsize : 0,
		    got.dptr ? got.dptr : "");
		break;
	case 4:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		for (k = 0; k < 5; k++) {
			snprintf(kbuf, sizeof kbuf, "k%d", k);
			key.dptr = kbuf;
			key.dsize = 2;
			val.dptr = "v";
			val.dsize = 1;
			dbm_store(db, key, val, DBM_INSERT);
		}
		cnt = 0;
		sum = 0;
		memset(seen, 0, sizeof seen);
		for (got = dbm_firstkey(db); got.dptr;
		    got = dbm_nextkey(db)) {
			cnt++;
			if (got.dsize == 2 && got.dptr[0] == 'k' &&
			    got.dptr[1] >= '0' && got.dptr[1] <= '4')
				seen[got.dptr[1] - '0'] = 1;
		}
		for (j = 0; j < 5; j++)
			sum += seen[j];
		r("cnt=%d all=%d", cnt, sum);
		break;
	case 5:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		for (k = 0; k < 4; k++) {
			snprintf(kbuf, sizeof kbuf, "k%d", k);
			key.dptr = kbuf;
			key.dsize = 2;
			val.dptr = "v";
			val.dsize = 1;
			dbm_store(db, key, val, DBM_INSERT);
		}
		for (k = 0; k < 4; k += 2) {
			snprintf(kbuf, sizeof kbuf, "k%d", k);
			key.dptr = kbuf;
			key.dsize = 2;
			dbm_delete(db, key);
		}
		cnt = 0;
		for (got = dbm_firstkey(db); got.dptr;
		    got = dbm_nextkey(db))
			cnt++;
		r("cnt=%d", cnt);
		break;
	case 6:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		r("err=%d clear=%d dirfd=%d", dbm_error(db),
		    dbm_clearerr(db), dbm_dirfno(db) >= 0);
		break;
	case 7:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		memset(vbuf, 'x', sizeof vbuf);
		vbuf[0] = 'A';
		vbuf[999] = 'Z';
		key.dptr = "big";
		key.dsize = 3;
		val.dptr = vbuf;
		val.dsize = 1000;
		k = dbm_store(db, key, val, DBM_INSERT);
		got = dbm_fetch(db, key);
		r("k=%d dsize=%d first=%c last=%c", k, got.dsize,
		    got.dsize > 0 ? got.dptr[0] : '?',
		    got.dsize == 1000 ? got.dptr[999] : '?');
		break;
	case 8:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "z";
		key.dsize = 1;
		val.dptr = "";
		val.dsize = 0;
		k = dbm_store(db, key, val, DBM_INSERT);
		got = dbm_fetch(db, key);
		r("k=%d dptr=%d dsize=%d", k, got.dptr != NULL, got.dsize);
		break;
	default:
		r("nocase");
	}
	if (db)
		dbm_close(db);
}

/* ---------------- C230: sort stability and context ---------------- */

struct c198_kv {
	int key;
	char tag;
};

static int
c198_cmp_int(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return (x > y) - (x < y);
}

static int
c198_cmp_str(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static int
c198_cmp_key(const void *a, const void *b)
{
	const struct c198_kv *x = a, *y = b;

	return (x->key > y->key) - (x->key < y->key);
}

static int
c198_cmp_ctx(void *ctx, const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;
	int m = *(int *)ctx;

	return m * ((x > y) - (x < y));
}

static void
case_sort3(int i)
{
	int a[8], m, j;
	struct c198_kv kv[6];
	char *strs[4];
	void *found;

	switch (i) {
	case 0:
		m = 6;
		a[0] = 5; a[1] = 3; a[2] = 9; a[3] = 1; a[4] = 3; a[5] = 7;
		mergesort(a, (size_t)m, sizeof a[0], c198_cmp_int);
		break;
	case 1:
		m = 6;
		kv[0].key = 2; kv[0].tag = 'a';
		kv[1].key = 1; kv[1].tag = 'b';
		kv[2].key = 2; kv[2].tag = 'c';
		kv[3].key = 1; kv[3].tag = 'd';
		kv[4].key = 3; kv[4].tag = 'e';
		kv[5].key = 2; kv[5].tag = 'f';
		mergesort(kv, (size_t)m, sizeof kv[0], c198_cmp_key);
		for (j = 0; j < m; j++)
			r("%c", kv[j].tag);
		return;
	case 2:
		m = 6;
		a[0] = 5; a[1] = 3; a[2] = 9; a[3] = 1; a[4] = 3; a[5] = 7;
		heapsort(a, (size_t)m, sizeof a[0], c198_cmp_int);
		break;
	case 3:
		m = 4;
		strs[0] = "pear";
		strs[1] = "apple";
		strs[2] = "fig";
		strs[3] = "apple";
		heapsort(strs, (size_t)m, sizeof strs[0], c198_cmp_str);
		for (j = 0; j < m; j++)
			r("%s ", strs[j]);
		return;
	case 4:
		m = 5;
		a[0] = 4; a[1] = 1; a[2] = 5; a[3] = 2; a[4] = 3;
		m = -1;
		qsort_r(a, 5, sizeof a[0], &m, c198_cmp_ctx);
		m = 5;
		break;
	case 5:
		m = 0;
		qsort(NULL, 0, sizeof a[0], c198_cmp_int);
		r("ok");
		return;
	case 6:
		m = 5;
		a[0] = 1; a[1] = 3; a[2] = 5; a[3] = 7; a[4] = 9;
		found = bsearch(&a[3], a, (size_t)m, sizeof a[0],
		    c198_cmp_int);
		r("found=%d val=%d", found != NULL,
		    found ? *(int *)found : -1);
		return;
	case 7:
		m = 1;
		a[0] = 42;
		mergesort(a, (size_t)m, sizeof a[0], c198_cmp_int);
		break;
	case 8:
		m = 5;
		a[0] = 1; a[1] = 2; a[2] = 3; a[3] = 4; a[4] = 5;
		qsort(a, (size_t)m, sizeof a[0], c198_cmp_int);
		break;
	case 9:
		m = 5;
		a[0] = 1; a[1] = 3; a[2] = 5; a[3] = 7; a[4] = 9;
		found = bsearch(&a[2], a, (size_t)m, sizeof a[0],
		    c198_cmp_int);
		r("missing=%d", found == NULL);
		return;
	default:
		r("nocase");
		return;
	}
	for (j = 0; j < m; j++)
		r("%d ", a[j]);
}

/* ---------------- C230: getdate ---------------- */

static void
case_getdate(int i)
{
	char path[PATH_MAX];
	struct tm *tm;
	FILE *f;
	const char *input;

	snprintf(path, sizeof path, "%s/gd-%d", c183_wd, i);
	tm = NULL;
	input = "2020-01-01";
	switch (i) {
	case 0:
		f = fopen(path, "w");
		fputs("%Y-%m-%d %H:%M:%S\n", f);
		fclose(f);
		setenv("DATEMSK", path, 1);
		input = "2020-02-29 12:34:56";
		break;
	case 1:
		unsetenv("DATEMSK");
		break;
	case 2:
		setenv("DATEMSK", "/no/such/file", 1);
		break;
	case 3:
		f = fopen(path, "w");
		fclose(f);
		setenv("DATEMSK", path, 1);
		break;
	case 4:
		f = fopen(path, "w");
		fputs("%Y-%m-%d\n", f);
		fclose(f);
		setenv("DATEMSK", path, 1);
		input = "nope";
		break;
	case 5:
		f = fopen(path, "w");
		fputs("%m/%d/%Y\n%d.%m.%Y\n", f);
		fclose(f);
		setenv("DATEMSK", path, 1);
		input = "25.12.1999";
		break;
	case 6:
		f = fopen(path, "w");
		fputs("%m/%d/%Y\n", f);
		fclose(f);
		setenv("DATEMSK", path, 1);
		input = "12/25/1999";
		break;
	case 7:
		f = fopen(path, "w");
		fputs("%Y-%m-%d\n", f);
		fclose(f);
		setenv("DATEMSK", path, 1);
		input = "2020-13-40";
		break;
	case 8:
		f = fopen(path, "w");
		fputs("%Y-%m-%d\n", f);
		fclose(f);
		setenv("DATEMSK", path, 1);
		input = "2020-05-06 trailing";
		break;
	default:
		r("nocase");
		return;
	}
	getdate_err = 0;
	tm = getdate(input);
	if (!tm) {
		r("null err=%d", getdate_err);
		return;
	}
	/* partial templates inherit the current time: print only the date */
	if (i == 0)
		r("y=%d m=%d d=%d H=%d M=%d S=%d wd=%d yd=%d dst=%d",
		    tm->tm_year, tm->tm_mon, tm->tm_mday, tm->tm_hour,
		    tm->tm_min, tm->tm_sec, tm->tm_wday, tm->tm_yday,
		    tm->tm_isdst);
	else
		r("y=%d m=%d d=%d wd=%d yd=%d dst=%d", tm->tm_year,
		    tm->tm_mon, tm->tm_mday, tm->tm_wday, tm->tm_yday,
		    tm->tm_isdst);
}

/* ---------------- C230: stdio5 cookie/memstream edges ---------------- */

static int
c230_ck_fail_read(void *v, char *buf, int n)
{
	(void)v; (void)buf; (void)n;
	return -1;
}

static int
c230_ck_short_write(void *v, const char *buf, int n)
{
	struct c230_ck *c = v;
	int k = n > 2 ? 2 : n;
	int j;
	c->writes++;
	for (j = 0; j < k; j++)
		c->data[j] = buf[j];
	return k;
}

static fpos_t
c230_ck_bad_seek(void *v, fpos_t off, int whence)
{
	struct c230_ck *c = v;
	(void)off; (void)whence;
	c->seeks++;
	return (fpos_t)-1;
}

static void
case_stdio5(int i)
{
	static char m[64];
	char b[128];
	char *mb = NULL;
	size_t ms = 0, n;
	FILE *f;
	int k, k2;
	fpos_t pos;

	memset(b, 0, sizeof b);
	switch (i) {
	case 0:
		memset(m, 'Z', sizeof m);
		memcpy(m, "abc", 3);
		f = fmemopen(m, 8, "a+");
		if (!f) { r("open=null errno=%d", errno); break; }
		k = (int)ftell(f);
		fseek(f, 0, SEEK_SET);
		k2 = fgetc(f);
		r("tell=%d c=%d", k, k2);
		fclose(f);
		break;
	case 1:
		memset(m, 'Z', sizeof m);
		f = fmemopen(m, 6, "w+");
		if (!f) { r("open=null errno=%d", errno); break; }
		fputs("ab", f);
		fflush(f);
		r("tell=%d", (int)ftell(f));
		hexshow("buf", m, 6);
		fclose(f);
		break;
	case 2:
		memcpy(m, "ab", 2);
		f = fmemopen(m, 2, "r");
		if (!f) { r("open=null errno=%d", errno); break; }
		k = fgetc(f); k2 = fgetc(f);
		r("c1=%d c2=%d eof=%d err=%d", k, k2, feof(f) != 0, ferror(f) != 0);
		k = fgetc(f);
		r(" c3=%d eof=%d", k, feof(f) != 0);
		fclose(f);
		break;
	case 3:
		memcpy(m, "ab", 2);
		f = fmemopen(m, 2, "r");
		if (!f) { r("open=null errno=%d", errno); break; }
		errno = 0;
		k = (int)fseek(f, 5, SEEK_SET);
		r("seek=%d tell=%d errno=%d", k, (int)ftell(f), errno);
		k2 = fgetc(f);
		r(" c=%d", k2);
		fclose(f);
		break;
	case 4:
		f = open_memstream(&mb, &ms);
		if (!f) { r("open=null errno=%d", errno); break; }
		fputs("ab", f);
		k = (int)fseek(f, -2, SEEK_END);
		fputs("Z", f);
		fclose(f);
		r("seek=%d size=%zu", k, ms);
		hexshow("buf", mb, ms);
		free(mb);
		break;
	case 5:
		f = open_memstream(&mb, &ms);
		if (!f) { r("open=null errno=%d", errno); break; }
		fputs("abcdef", f);
		fseek(f, 0, SEEK_SET);
		fputs("XY", f);
		fclose(f);
		r("size=%zu buf=%s", ms, esc(mb));
		free(mb);
		break;
	case 6:
		f = open_memstream(&mb, &ms);
		if (!f) { r("open=null errno=%d", errno); break; }
		fwrite("a\0b", 1, 3, f);
		fclose(f);
		r("size=%zu", ms);
		hexshow("buf", mb, ms);
		free(mb);
		break;
	case 7: {
		struct c230_ck ck;
		memset(&ck, 0, sizeof ck);
		f = funopen(&ck, c230_ck_fail_read, NULL, NULL, NULL);
		if (!f) { r("open=null errno=%d", errno); break; }
		errno = 0;
		n = fread(b, 1, 4, f);
		r("n=%zu errno=%d err=%d eof=%d", n, errno, ferror(f) != 0, feof(f) != 0);
		fclose(f);
		break;
	}
	case 8: {
		struct c230_ck ck;
		memset(&ck, 0, sizeof ck);
		f = funopen(&ck, NULL, c230_ck_short_write, NULL, NULL);
		if (!f) { r("open=null errno=%d", errno); break; }
		errno = 0;
		n = fwrite("abcdef", 1, 6, f);
		k = (int)fflush(f);
		r("n=%zu flush=%d errno=%d writes=%d err=%d", n, k, errno, ck.writes, ferror(f) != 0);
		hexshow("data", ck.data, 6);
		fclose(f);
		break;
	}
	case 9: {
		struct c230_ck ck;
		memset(&ck, 0, sizeof ck);
		strcpy(ck.data, "xyz");
		f = funopen(&ck, c230_ck_read, NULL, c230_ck_bad_seek, NULL);
		if (!f) { r("open=null errno=%d", errno); break; }
		errno = 0;
		k = (int)fseek(f, 1, SEEK_SET);
		r("seek=%d errno=%d seeks=%d tell=%d", k, errno, ck.seeks, (int)ftell(f));
		fclose(f);
		break;
	}
	case 10:
		f = tmpfile();
		fputs("abcdef", f);
		rewind(f);
		n = fread(b, 3, 2, f);
		r("n=%zu tell=%d", n, (int)ftell(f));
		hexshow("buf", b, 6);
		fclose(f);
		break;
	case 11:
		f = tmpfile();
		k = fgetpos(f, &pos);
		fputs("abcd", f);
		k2 = fsetpos(f, &pos);
		r("g=%d s=%d tell=%d", k, k2, (int)ftell(f));
		fclose(f);
		break;
	case 12: {
		static char vb[8];
		memset(vb, 0, sizeof vb);
		f = tmpfile();
		k = setvbuf(f, vb, _IOFBF, sizeof vb);
		fputs("hi", f);
		k2 = (int)ftell(f);
		r("set=%d tell=%d", k, k2);
		fclose(f);
		break;
	}
	case 13:
		f = tmpfile();
		fputs("one\ntwo\n", f);
		rewind(f);
		k = setvbuf(f, NULL, _IOLBF, 0);
		n = fread(b, 1, sizeof b - 1, f);
		b[n] = 0;
		r("set=%d n=%zu", k, n);
		hexshow("buf", b, n);
		fclose(f);
		break;
	case 14:
		f = tmpfile();
		fwide(f, 1);
		k = fputc('a', f);
		r("put=%d wide=%d tell=%d", k, fwide(f, 0), (int)ftell(f));
		k2 = fgetwc(f);
		r(" getwc=%d err=%d", k2, ferror(f) != 0);
		fclose(f);
		break;
	case 15:
		f = tmpfile();
		fputwc(L'\u00e9', f);
		r("wide=%d tell=%d", fwide(f, 0), (int)ftell(f));
		rewind(f);
		k = fgetwc(f);
		r(" wc=%lx byte-after=%d", (unsigned long)k, fgetc(f));
		fclose(f);
		break;
	default:
		r("nocase");
	}
}

/* ---------------- C230: printf limits 2 ---------------- */

static void
case_pf4(int i)
{
	char b[1024];
	int n, d = 0;
	b[0] = 0;
	switch (i) {
	case 0: n = snprintf(b, sizeof b, "%lld|%llu", (long long)LLONG_MIN, (unsigned long long)ULLONG_MAX); break;
	case 1: n = snprintf(b, sizeof b, "%jd|%zu|%td", (intmax_t)-42, (size_t)42, (ptrdiff_t)-7); break;
	case 2: n = snprintf(b, sizeof b, "%.0f|%.0f|%.0f|%.2f", 0.5, 1.5, 2.5, 0.125); break;
	case 3: n = snprintf(b, sizeof b, "%e|%.15e|%g|%g", 0.0, 1.0, 1e20, 1e-5); break;
	case 4: n = snprintf(b, sizeof b, "%#o|%#x|%+d|% d", 0, 255, -3, 3); break;
	case 5: n = snprintf(b, sizeof b, "%3$s|%1$s|%2$s", "a", "b", "c"); break;
	case 6: n = snprintf(b, sizeof b, "%1$*2$d", 42, -6); break;
	case 7: n = snprintf(b, sizeof b, "%.*f", -1, 1.25); break;
	case 8: n = snprintf(b, sizeof b, "%.3s|%s", (char *)NULL, (char *)NULL); r("n=%d out=%s", n, esc(b)); return;
	case 9: n = snprintf(b, sizeof b, "%hhn", (signed char *)&d); break;
	case 10: n = snprintf(b, sizeof b, "ab%lncd", (long *)&d); r("n=%d d=%d", n, d); return;
	case 11: n = snprintf(b, sizeof b, "%lc|%ls", (wint_t)L'\u00e9', L"h\u00e9"); break;
	case 12: n = snprintf(b, sizeof b, "%p", (void *)NULL); break;
	case 13: n = snprintf(b, sizeof b, "%'f|%'d", 12345.5, 1234567); break;
	case 14: n = snprintf(b, sizeof b, "%2.0f|%05.1f|%-8.3f|", 1.25, 1.25, 1.25); break;
	case 15: n = snprintf(b, sizeof b, "%a|%a", 5e-324, 1.7976931348623157e308); break;
	default: r("nocase"); return;
	}
	r("n=%d out=%s", n, esc(b));
}

/* ---------------- C230: scanf corners 3 ---------------- */

static void
case_sc5(int i)
{
	char s[64], s2[64];
	int d = -99, n = -1, ret;
	double f = -99;
	long l = -99;
	unsigned u = 999;
	void *p = (void *)1;
	s[0] = s2[0] = 0;
	switch (i) {
	case 0: ret = sscanf("", "%d", &d); break;
	case 1: ret = sscanf("   ", "%d", &d); break;
	case 2: ret = sscanf("xyz", "%d", &d); break;
	case 3: ret = sscanf("999999999999999999999", "%d", &d); break;
	case 4: ret = sscanf("-1", "%u", &u); break;
	case 5: ret = sscanf("0x1f", "%i", &d); break;
	case 6: ret = sscanf("  007", "%3d", &d); break;
	case 7: ret = sscanf("abcdef", "%2s %s", s, s2); break;
	case 8: ret = sscanf("aab", "%[^a]", s); break;
	case 9: ret = sscanf("abc", "%3c", s); break;
	case 10: ret = sscanf("(nil)", "%p", &p); break;
	case 11: ret = sscanf("12xy", "%d%n", &d, &n); break;
	case 12: ret = sscanf("1e999", "%lf", &f); break;
	case 13: ret = sscanf("42", "%ld%*d", &l); break;
	default: r("nocase"); return;
	}
	r("ret=%d d=%d l=%ld u=%u f=%g n=%d pnull=%d s=%s s2=%s", ret, d, l, u, f, n, p == NULL, esc(s), esc(s2));
}

/* ---------------- C230: wchar conversion states 2 ---------------- */

static void
case_mb4(int i)
{
	mbstate_t st;
	wchar_t wc = 0;
	char buf[32];
	size_t k;
	if (setlocale(LC_CTYPE, "en_US.UTF-8") == NULL) {
		r("SKIP no en_US.UTF-8");
		return;
	}
	memset(&st, 0, sizeof st);
	memset(buf, 0, sizeof buf);
	switch (i) {
	case 0:
		k = mbrtowc(NULL, "\xc3\xa9", 2, &st);
		r("k=%zu init=%d", k, mbsinit(&st));
		return;
	case 1:
		k = wcrtomb(NULL, L'\u00e9', &st);
		r("k=%zu init=%d", k, mbsinit(&st));
		return;
	case 2:
		errno = 0;
		k = mbrtowc(&wc, "\xe2\x28\xac", 3, &st);
		r("k=%zu errno=%d wc=%lx", k, errno, (unsigned long)wc);
		return;
	case 3:
		errno = 0;
		k = mbrtowc(&wc, "\xc0\x80", 2, &st);
		r("k=%zu errno=%d wc=%lx", k, errno, (unsigned long)wc);
		return;
	case 4:
		errno = 0;
		k = mbrtowc(&wc, "\xed\xa0\x80", 3, &st);
		r("k=%zu errno=%d wc=%lx", k, errno, (unsigned long)wc);
		return;
	case 5:
		errno = 0;
		k = mbrtowc(&wc, "\xf4\x90\x80\x80", 4, &st);
		r("k=%zu errno=%d wc=%lx", k, errno, (unsigned long)wc);
		return;
	case 6: {
		const char *src = "a\xc3\xa9" "z";
		wchar_t wbuf[4] = {0,0,0,0};
		memset(&st, 0, sizeof st);
		k = mbsrtowcs(wbuf, &src, 2, &st);
		r("k=%zu off=%d w1=%lx", k, (int)(src - "a\xc3\xa9" "z"), (unsigned long)wbuf[1]);
		return;
	}
	case 7: {
		const wchar_t *wsrc = L"a\u00e9z";
		char cbuf[8] = {0};
		memset(&st, 0, sizeof st);
		k = wcsrtombs(cbuf, &wsrc, 2, &st);
		r("k=%zu consumed=%d", k, (int)(wsrc - L"a\u00e9z"));
		hexshow("bytes", cbuf, 2);
		return;
	}
	case 8: {
		const char *src = "abcd";
		wchar_t wbuf[4] = {0,0,0,0};
		memset(&st, 0, sizeof st);
		k = mbsnrtowcs(wbuf, &src, 0, 4, &st);
		r("k=%zu off=%d", k, (int)(src - "abcd"));
		return;
	}
	case 9: {
		FILE *f = tmpfile();
		wint_t w;
		fputwc(L'a', f);
		fputwc(L'\u00e9', f);
		rewind(f);
		w = fgetwc(f);
		r("w0=%lx w1=%lx", (unsigned long)w, (unsigned long)fgetwc(f));
		fclose(f);
		return;
	}
	case 10: {
		FILE *f = tmpfile();
		f = tmpfile();
		fputc('a', f);
		rewind(f);
		r("wide=%d wc=%lx err=%d", fwide(f, 1), (unsigned long)fgetwc(f), ferror(f) != 0);
		fclose(f);
		return;
	}
	case 11:
		k = mbrlen("\xf0\x9f\x98\x80", 4, &st);
		r("k=%zu init=%d", k, mbsinit(&st));
		return;
	case 12:
		k = mbrtowc(&wc, "\xff", 1, NULL);
		r("k=%zu errno=%d", k, errno);
		return;
	case 13:
		k = wcrtomb(buf, L'\0', &st);
		r("k=%zu b0=%d", k, (unsigned char)buf[0]);
		return;
	case 14:
		k = mbstowcs(NULL, "h\xe9", 0);
		r("k=%zu", k);
		return;
	case 15: {
		wchar_t wbuf[4] = {0,0,0,0};
		const char *src = "a\xff" "b";
		memset(&st, 0, sizeof st);
		errno = 0;
		k = mbsrtowcs(wbuf, &src, 4, &st);
		r("k=%zu errno=%d off=%d", k, errno, (int)(src - "a\xff" "b"));
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: locale/collation 2 ---------------- */

static void
case_loc4(int i)
{
	locale_t loc, old;
	switch (i) {
	case 0:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		old = uselocale(loc);
		r("old=%d now=%s", old != NULL, querylocale(LC_CTYPE_MASK, uselocale(NULL)));
		uselocale(old);
		if (loc) freelocale(loc);
		return;
	case 1:
		loc = duplocale((locale_t)0);
		r("dupglobal=%d nullret=%d", loc != NULL, loc == NULL);
		if (loc) freelocale(loc);
		return;
	case 2:
		errno = 0;
		loc = newlocale(LC_ALL_MASK, "NO-SUCH-LOCALE-XYZ", NULL);
		r("loc=%d errno=%d", loc != NULL, errno);
		if (loc) freelocale(loc);
		return;
	case 3:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		r("cs=%s zero=%d term=%d", loc ? querylocale(LC_MESSAGES_MASK, loc) : "-", loc ? querylocale(0, loc) != NULL : 0, loc ? querylocale(LC_ALL_MASK, loc) != NULL : 0);
		if (loc) freelocale(loc);
		return;
	case 4:
		if (setlocale(LC_ALL, "en_US.UTF-8") == NULL) { r("SKIP no en_US.UTF-8"); return; }
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", NULL);
		r("ok=%d ctype=%s", loc != NULL, loc ? querylocale(LC_CTYPE_MASK, loc) : "-");
		if (loc) freelocale(loc);
		return;
	case 5:
		setlocale(LC_ALL, "C");
		r("coll=%d xfrm=%zu", strcoll("a", "b") < 0, strxfrm(NULL, "abc", 0));
		return;
	case 6: {
		char b1[64], b2[64];
		size_t n1, n2;
		setlocale(LC_ALL, "C");
		n1 = strxfrm(b1, "abc", sizeof b1);
		n2 = strxfrm(b2, "abd", sizeof b2);
		r("n=%zu,%zu cmp=%d same0=%d", n1, n2, strcmp(b1, b2), b1[0] == 'a');
		return;
	}
	case 7:
		setlocale(LC_ALL, "C");
		r("wcscoll=%d", wcscoll(L"a", L"b") < 0);
		return;
	case 8:
		setlocale(LC_ALL, "C");
		r("radix=%s thou=%s yes=%d", nl_langinfo(RADIXCHAR), nl_langinfo(THOUSEP), nl_langinfo(YESEXPR)[0] != 0);
		return;
	case 9:
		loc = newlocale(LC_CTYPE_MASK, "C", NULL);
		r("ctype-only=%s numeric=%s", loc ? querylocale(LC_CTYPE_MASK, loc) : "-", loc ? querylocale(LC_NUMERIC_MASK, loc) : "-");
		if (loc) freelocale(loc);
		return;
	case 10: {
		locale_t c_loc = newlocale(LC_ALL_MASK, "C", NULL);
		locale_t res = c_loc ? duplocale(c_loc) : NULL;
		r("strcoll_l=%d dup=%d", c_loc ? strcoll_l("b", "a", c_loc) > 0 : -9, res != NULL);
		if (res) freelocale(res);
		if (c_loc) freelocale(c_loc);
		return;
	}
	case 11:
		setlocale(LC_ALL, "C");
		r("dtype=%d", (int)strlen(nl_langinfo(D_FMT)) > 0);
		return;
	case 12:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		old = uselocale(loc);
		r("mb=%d oldctype=%s", (int)MB_CUR_MAX, old ? querylocale(LC_CTYPE_MASK, old) : "-");
		uselocale(old);
		if (loc) freelocale(loc);
		return;
	case 13: {
		char buf[32];
		size_t n;
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		n = loc ? strxfrm_l(buf, "z", sizeof buf, loc) : 999;
		r("n=%zu out=%s", n, esc(buf));
		if (loc) freelocale(loc);
		return;
	}
	default: r("nocase");
	}
}

/* ---------------- C230: iconv state shifts ---------------- */

static void
iconvs(char *out, size_t cap, const char *to, const char *from, const char *in, size_t inlen, size_t outcap, size_t *kout, int *eout, size_t *il, size_t *ol)
{
	iconv_t cd = iconv_open(to, from);
	char *op = out, *ip = (char *)in;
	size_t outl = outcap;
	if (cd == (iconv_t)-1) { *kout = (size_t)-1; *eout = errno; return; }
	*kout = iconv(cd, &ip, &inlen, &op, &outl);
	*eout = errno; *il = inlen; *ol = outl;
	(void)cap;
	iconv_close(cd);
}

static void
case_iconv5(int i)
{
	char out[64], inb[64];
	iconv_t cd;
	char *ip, *op;
	size_t inl, outl, k;
	int e;
	memset(out, 0, sizeof out);
	memset(inb, 0, sizeof inb);
	switch (i) {
	case 0:
		cd = iconv_open("UTF-8", "ISO-2022-JP");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "\x1b$B$", "\x1b$B$"[0] ? 4 : 4);
		memcpy(inb, "\x1b$B$3$s\x1b(B", 8);
		ip = inb; inl = 8; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd inleft=%zu out=%d", (ssize_t)k, inl, (int)(op - out));
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 1:
		cd = iconv_open("ISO-2022-JP", "UTF-8");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "ab", 2);
		ip = inb; inl = 2; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd", (ssize_t)k);
		hexshow("pre", out, (size_t)(op - out));
		k = iconv(cd, NULL, NULL, &op, &outl);
		r(" flush=%zd", (ssize_t)k);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 2:
		cd = iconv_open("UTF-8", "UTF-16LE");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "\xe9", 1);
		ip = inb; inl = 1; op = out; outl = sizeof out;
		errno = 0; k = iconv(cd, &ip, &inl, &op, &outl); e = errno;
		r("k=%zd e=%d in=%zu", (ssize_t)k, e, inl);
		{ static char b2[1]; b2[0] = 0; ip = b2; inl = 1; k = iconv(cd, &ip, &inl, &op, &outl); }
		r(" k2=%zd outlen=%zu", (ssize_t)k, (size_t)(op - out));
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 3:
		cd = iconv_open("UTF-8", "UTF-8");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "a\xff" "b\xff" "c", 5);
		ip = inb; inl = 5; op = out; outl = sizeof out;
		errno = 0; k = iconv(cd, &ip, &inl, &op, &outl); e = errno;
		r("k=%zd e=%d inleft=%zu outlen=%zu", (ssize_t)k, e, inl, (size_t)(op - out));
		ip++; inl--;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r(" resume=%zd inleft=%zu", (ssize_t)k, inl);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 4:
		cd = iconv_open("UTF-16", "UTF-8");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "A", 1);
		ip = inb; inl = 1; op = out; outl = 3;
		errno = 0; k = iconv(cd, &ip, &inl, &op, &outl); e = errno;
		r("k=%zd e=%d outleft=%zu", (ssize_t)k, e, outl);
		hexshow("out", out, 3 - outl);
		iconv_close(cd);
		return;
	case 5:
		cd = iconv_open("UTF-16BE", "UTF-8");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "\xc3\xa9", 2);
		ip = inb; inl = 2; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 6:
		cd = iconv_open("UTF-8", "WINDOWS-1252");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "\x81\x93\x94", 3);
		ip = inb; inl = 3; op = out; outl = sizeof out;
		errno = 0; k = iconv(cd, &ip, &inl, &op, &outl); e = errno;
		r("k=%zd e=%d inleft=%zu", (ssize_t)k, e, inl);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 7:
		cd = iconv_open("UTF-8", "ISO-8859-1");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "\x80\xff", 2);
		ip = inb; inl = 2; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 8:
		cd = iconv_open("UTF-8", "UTF-32LE");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "\x00\xd8\x00\x00" "A\x00\x00\x00", 8);
		ip = inb; inl = 8; op = out; outl = sizeof out;
		errno = 0; k = iconv(cd, &ip, &inl, &op, &outl); e = errno;
		r("k=%zd e=%d inleft=%zu", (ssize_t)k, e, inl);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 9:
		k = 0; e = 0;
		iconvs(out, sizeof out, "UTF-8", "UTF-7", "a+b", 3, sizeof out, &k, &e, &inl, &outl);
		r("k=%zd e=%d out=%s", (ssize_t)k, e, esc(out));
		return;
	case 10:
		cd = iconv_open("UTF-8", "EUC-JP");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "\xa4\xa2", 2);
		ip = inb; inl = 2; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 11:
		cd = iconv_open("UTF-8", "UTF-8");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		k = iconv(cd, NULL, NULL, NULL, NULL);
		r("reset=%zd errno=%d", (ssize_t)k, errno);
		iconv_close(cd);
		return;
	case 12:
		cd = iconv_open("US-ASCII//IGNORE", "UTF-16LE");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "a\x00\xe9\x00z\x00", 6);
		ip = inb; inl = 6; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd out=%s", (ssize_t)k, esc(out));
		iconv_close(cd);
		return;
	case 13:
		cd = iconv_open("UTF-8", "ISO-2022-JP");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "\x1b(Babc", 6);
		ip = inb; inl = 6; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd out=%s", (ssize_t)k, esc(out));
		iconv_close(cd);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: regex limits 2 ---------------- */

static void
regshow2(const char *pat, int flags, const char *str, int nm, int so, int eo)
{
	regex_t re;
	regmatch_t pm[4];
	char err[128];
	int rc;
	rc = regcomp(&re, pat, flags);
	if (rc != 0) {
		regerror(rc, &re, err, sizeof err);
		r("comp=%d(%s)", rc, esc(err));
		return;
	}
	memset(pm, 0, sizeof pm);
	rc = regexec(&re, str, (size_t)nm, pm, 0);
	(void)so; (void)eo;
	if (rc == 0 && nm > 0)
		r("exec=0 m0=%ld,%ld m1=%ld,%ld", (long)pm[0].rm_so, (long)pm[0].rm_eo, (long)pm[1].rm_so, (long)pm[1].rm_eo);
	else
		r("exec=%d", rc);
	regfree(&re);
}

static void
case_reg6(int i)
{
	switch (i) {
	case 0: regshow2("a{2,}", REG_EXTENDED, "baaa", 1, 0, 0); break;
	case 1: regshow2("a{,3}", REG_EXTENDED, "aa", 1, 0, 0); break;
	case 2: regshow2("a{2,1}", REG_EXTENDED, "aa", 1, 0, 0); break;
	case 3: regshow2("(a", REG_EXTENDED, "a", 1, 0, 0); break;
	case 4: regshow2("*a", REG_EXTENDED, "a", 1, 0, 0); break;
	case 5: regshow2("a**", REG_EXTENDED, "a", 1, 0, 0); break;
	case 6: regshow2("[a-", REG_EXTENDED, "a", 1, 0, 0); break;
	case 7: regshow2("a\\", REG_EXTENDED, "a", 1, 0, 0); break;
	case 8: regshow2("[[:alpha:]]+", REG_EXTENDED, "123abc", 1, 0, 0); break;
	case 9: regshow2("[^[:space:]]+", REG_EXTENDED, "  xy ", 1, 0, 0); break;
	case 10: regshow2("\\<foo\\>", REG_EXTENDED, "afoo foo", 1, 0, 0); break;
	case 11: regshow2("(ab)+", REG_EXTENDED, "xababab", 2, 0, 0); break;
	case 12: regshow2("a|", REG_EXTENDED, "b", 1, 0, 0); break;
	case 13: regshow2("", REG_EXTENDED, "abc", 1, 0, 0); break;
	case 14: regshow2("^a", REG_EXTENDED | REG_NOTBOL, "a", 1, 0, 0); break;
	case 15: regshow2("a$", REG_EXTENDED | REG_NOTEOL, "a", 1, 0, 0); break;
	default: r("nocase");
	}
}

/* ---------------- C230: glob flags 2 ---------------- */

static void
case_glob4(int i)
{
	if (!mkcase()) { r("mkcase failed"); return; }
	touch("aa.txt"); touch("ab.txt"); touch("b.txt"); touch("a_star*");
	touch(".hid"); mkdir("dd", 0755); touch("dd/x.txt");
	symlink("dd", "sl");
	switch (i) {
	case 0: globshow("{a,{b,c}}*", GLOB_BRACE, 0); break;
	case 1: globshow("a*.txt/", 0, 0); break;
	case 2: globshow("dd/", 0, 0); break;
	case 3: globshow("sl/", 0, 0); break;
	case 4: globshow("[!a]*.txt", 0, 0); break;
	case 5: globshow("[a-c]*.txt", 0, 0); break;
	case 6: globshow("[z-a]*", 0, 0); break;
	case 7: globshow("", 0, 0); break;
	case 8: globshow("**/*.txt", 0, 0); break;
	case 9: globshow("*/x.txt", 0, 0); break;
	case 10: globshow("a_star\\*", 0, 0); break;
	case 11: globshow("a_star\\*", GLOB_NOESCAPE, 0); break;
	case 12: globshow("dd", GLOB_MARK, 0); break;
	case 13: globshow("sl", GLOB_MARK, 0); break;
	default: r("nocase");
	}
}

/* ---------------- C230: strftime corners 2 ---------------- */

static void
case_sftime3(int i)
{
	struct tm tm;
	char b[512];
	size_t n;
	memset(&tm, 0, sizeof tm);
	memset(b, 0, sizeof b);
	tm.tm_year = 120; tm.tm_mon = 1; tm.tm_mday = 29;
	tm.tm_hour = 0; tm.tm_min = 0; tm.tm_sec = 0; tm.tm_isdst = 0;
	setenv("TZ", "UTC0", 1); tzset();
	switch (i) {
	case 0: n = strftime(b, sizeof b, "%Y-%m-%d %j %U %W", &tm); break;
	case 1: tm.tm_year = 119; tm.tm_mon = 11; tm.tm_mday = 29; n = strftime(b, sizeof b, "%Y-%m-%d %G-W%V-%u", &tm); break;
	case 2: tm.tm_year = 120; tm.tm_mon = 0; tm.tm_mday = 1; n = strftime(b, sizeof b, "%Y-%m-%d %G-W%V-%u", &tm); break;
	case 3: tm.tm_year = 119; tm.tm_mon = 11; tm.tm_mday = 30; n = strftime(b, sizeof b, "%Y-%m-%d %G-W%V", &tm); break;
	case 4: tm.tm_hour = 12; tm.tm_min = 0; n = strftime(b, sizeof b, "%H %I %p %P", &tm); break;
	case 5: tm.tm_hour = 0; n = strftime(b, sizeof b, "%H %I %p %P %k %l", &tm); break;
	case 6: tm.tm_hour = 23; n = strftime(b, sizeof b, "%H %I %p", &tm); break;
	case 7: n = strftime(b, sizeof b, "%e|%_d|%-d|%0d", &tm); tm.tm_mday = 4; { char b2[64]; size_t n2 = strftime(b2, sizeof b2, "%e|%_d|%-d|%0d", &tm); r("n=%zu out=%s |%zu %s", n, esc(b), n2, esc(b2)); return; }
	case 8: n = strftime(b, sizeof b, "%Od|%_m|%-m", &tm); break;
	case 9: n = strftime(b, sizeof b, "%s", &tm); break;
	case 10: { time_t t = (time_t)-1; struct tm *g = gmtime(&t); n = g ? strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S %s", g) : 0; break; }
	case 11: n = strftime(b, sizeof b, "a%nb%tc%%", &tm); break;
	case 12: n = strftime(b, sizeof b, "%Ec|%Ex|%EX", &tm); break;
	case 13: tm.tm_mon = 1; tm.tm_mday = 30; (void)mktime(&tm); r("norm y=%d m=%d d=%d", tm.tm_year, tm.tm_mon, tm.tm_mday); return;
	case 14: n = strftime(b, 4, "%Y-%m-%d", &tm); { char f4[5]; memcpy(f4, b, 4); f4[4] = 0; r("n=%zu out=%s", n, esc(f4)); return; }
	case 16: memset(b, 'Z', sizeof b); n = strftime(b, 4, "%Y-%m-%d", &tm); { char f4[5]; memcpy(f4, b, 4); f4[4] = 0; r("n=%zu g4=%c g5=%c first4=%s", n, b[4], b[5], esc(f4)); return; }
	case 15: n = strftime(b, sizeof b, "%C|%g|%G|%y|%Y", &tm); break;
	default: r("nocase"); return;
	}
	r("n=%zu out=%s", n, esc(b));
}

/* ---------------- C230: strptime corners 2 ---------------- */

static void
case_sptime3(int i)
{
	static const struct { const char *in, *fmt; } pt[] = {
		{ "12:00 AM", "%I:%M %p" }, { "12:00 PM", "%I:%M %p" },
		{ "12:00 pm", "%I:%M %P" }, { "11:59 PM", "%I:%M %p" },
		{ "2020-02-29", "%Y-%m-%d" }, { "2019-02-29", "%Y-%m-%d" },
		{ " 4", "%e" }, { " 4", "%k" }, { "jan 5 2021", "%b %e %Y" },
		{ "JAN 5 2021", "%b %e %Y" }, { "January 5, 2021", "%B %e, %Y" },
		{ "2021-W01-1", "%G-W%V-%u" }, { "+05:30", "%z" },
		{ "Z", "%z" }, { "2020 366", "%Y %j" }, { "x", "%Q" },
	};
	struct tm tm;
	const char *end;
	if (i >= (int)(sizeof pt / sizeof pt[0])) { r("nocase"); return; }
	memset(&tm, 0, sizeof tm);
	tm.tm_year = tm.tm_mon = tm.tm_mday = tm.tm_hour = tm.tm_min = tm.tm_sec = tm.tm_wday = tm.tm_yday = tm.tm_isdst = 999;
	end = strptime(pt[i].in, pt[i].fmt, &tm);
	r("end=%d y=%d m=%d d=%d H=%d M=%d yd=%d", end ? (int)(end - pt[i].in) : -1, tm.tm_year, tm.tm_mon, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_yday);
}

/* ---------------- C230: pwd/grp edges 2 ---------------- */

static void
case_pwdgrp2(int i)
{
	struct passwd pw, *res = NULL;
	struct group gr, *gres = NULL;
	char buf[64];
	int k, ng;
	int groups[4];
	switch (i) {
	case 0:
		k = getpwnam_r("root", &pw, buf, 8, &res);
		r("k=%d resnull=%d errno_name=%d", k, res == NULL, k);
		break;
	case 1:
		k = getpwuid_r(0, &pw, buf, 16, &res);
		r("k=%d resnull=%d", k, res == NULL);
		break;
	case 2:
		k = getgrnam_r("wheel", &gr, buf, sizeof buf, &gres);
		r("k=%d ok=%d name=%s gid=%d", k, gres != NULL, gres ? gres->gr_name : "-", gres ? (int)gres->gr_gid : -1);
		break;
	case 3:
		errno = 0;
		k = getgrgid_r(999999, &gr, buf, sizeof buf, &gres);
		r("k=%d resnull=%d errno=%d", k, gres == NULL, errno);
		break;
	case 4: {
		int gg[64];
		ng = 64;
		k = getgrouplist("root", 0, gg, &ng);
		{ int has0 = 0, j; for (j = 0; j < ng && j < 64; j++) if (gg[j] == 0) has0 = 1; r("kpos=%d ngpos=%d has0=%d", k >= 0, ng > 0, has0); }
		break;
	}
	case 5:
		ng = 2;
		k = getgrouplist("no-such-user-xyz", 42, groups, &ng);
		r("k=%d g0_42=%d", k, ng > 0 && groups[0] == 42);
		break;
	case 6: {
		struct passwd *p = getpwuid(0);
		r("ok=%d name=%s shell_present=%d home_present=%d", p != NULL, p ? p->pw_name : "-", p && p->pw_shell && p->pw_shell[0], p && p->pw_dir && p->pw_dir[0]);
		break;
	}
	case 7: {
		struct group *g = getgrgid(0);
		r("ok=%d name=%s", g != NULL, g ? g->gr_name : "-");
		break;
	}
	case 8: {
		struct group *g;
		int found = 0, cnt = 0;
		setgrent();
		while ((g = getgrent()) != NULL && cnt++ < 1000) { if (strcmp(g->gr_name, "wheel") == 0) found = 1; }
		r("found=%d", found);
		endgrent();
		break;
	}
	case 9:
		k = getpwnam_r("root", &pw, buf, sizeof buf, &res);
		r("k=%d ok=%d uid=%d", k, res != NULL, res ? (int)res->pw_uid : -1);
		break;
	case 10:
		r("same=%d", getuid() == geteuid() && getgid() == getegid());
		break;
	case 11:
		{ struct passwd *pp = getpwuid(0); r("root_ok=%d", pp != NULL && pp->pw_name[0] != 0); }
		break;
	default: r("nocase");
	}
}

/* ---------------- C230: fts cycles 2 ---------------- */

static void
case_fts3(int i)
{
	FTS *ft;
	FTSENT *e;
	char *argv[2];
	int cnt;
	if (!mkcase()) { r("mkcase failed"); return; }
	mkdir("t", 0755); touch("t/a"); mkdir("t/sub", 0755); touch("t/sub/b");
	symlink("..", "t/sub/up");
	symlink("a", "t/self");
	mkfifo("t/pipe", 0644);
	argv[1] = NULL;
	switch (i) {
	case 0:
		argv[0] = "t"; ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; while ((e = fts_read(ft)) != NULL) cnt++;
		r("n=%d", cnt); fts_close(ft); break;
	case 1:
		argv[0] = "t"; ft = fts_open(argv, FTS_LOGICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; while ((e = fts_read(ft)) != NULL && cnt < 25) { cnt++; if (e->fts_info == FTS_DC) r("dc=%s ", rel(e->fts_path)); }
		r("n=%d", cnt); fts_close(ft); break;
	case 2:
		argv[0] = "t/pipe"; ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		e = fts_read(ft);
		r("info=%d name=%s", e ? e->fts_info : -1, e ? e->fts_name : "-"); fts_close(ft); break;
	case 3:
		argv[0] = "t/self"; ft = fts_open(argv, FTS_LOGICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		e = fts_read(ft);
		r("first=%d", e ? e->fts_info : -1);
		e = fts_read(ft);
		r(" second=%d", e ? e->fts_info : -1); fts_close(ft); break;
	case 4:
		argv[0] = "t"; ft = fts_open(argv, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; while ((e = fts_read(ft)) != NULL) cnt++;
		r("n=%d", cnt); fts_close(ft); break;
	case 5:
		argv[0] = "t"; ft = fts_open(argv, FTS_PHYSICAL | FTS_SEEDOT, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; while ((e = fts_read(ft)) != NULL) cnt++;
		r("n=%d", cnt); fts_close(ft); break;
	case 6:
		argv[0] = "t/sub/up"; ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		e = fts_read(ft);
		r("info=%d", e ? e->fts_info : -1); fts_close(ft); break;
	case 7:
		argv[0] = "t"; ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		while ((e = fts_read(ft)) != NULL) {
			if (strcmp(e->fts_name, "sub") == 0) { r("set=%d ", fts_set(ft, e, FTS_SKIP)); }
		}
		r("done"); fts_close(ft); break;
	case 8:
		argv[0] = "t/a"; ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		e = fts_read(ft);
		r("accmode=%d ino_pos=%d name=a", (int)e->fts_statp->st_mode != 0, e != NULL && strcmp(e->fts_name, "a") == 0); fts_close(ft); break;
	case 9:
		argv[0] = "nope"; ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		errno = 0; e = fts_read(ft);
		r("e=%d errno=%d", e != NULL, errno); fts_close(ft); break;
	case 10:
		argv[0] = "t"; ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		e = fts_read(ft);
		r("rootlevel=%d rootname=%s", e->fts_level, e->fts_name);
		e = fts_read(ft);
		r(" nextlevel=%d", e ? e->fts_level : -1); fts_close(ft); break;
	case 11:
		argv[0] = "t"; ft = fts_open(argv, FTS_LOGICAL | FTS_COMFOLLOW, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; while ((e = fts_read(ft)) != NULL && cnt < 25) cnt++;
		r("n=%d", cnt); fts_close(ft); break;
	default: r("nocase");
	}
}

/* ---------------- C230: termios 2 ---------------- */

static void
case_tio2(int i)
{
	struct termios tio, tio2;
	int m, s, k;
	if (openpty(&m, &s, NULL, NULL, NULL) != 0) { r("openpty=-1 errno=%d", errno); return; }
	memset(&tio, 0, sizeof tio); memset(&tio2, 0, sizeof tio2);
	switch (i) {
	case 0:
		tcgetattr(s, &tio);
		tio.c_iflag &= ~(BRKINT | ICRNL);
		k = tcsetattr(s, TCSANOW, &tio);
		tcgetattr(s, &tio2);
		r("k=%d brk=%d icrnl=%d", k, (tio2.c_iflag & BRKINT) != 0, (tio2.c_iflag & ICRNL) != 0);
		break;
	case 1:
		tcgetattr(s, &tio);
		tio.c_cc[VEOL] = 5; tio.c_cc[VEOF] = 4;
		k = tcsetattr(s, TCSANOW, &tio);
		tcgetattr(s, &tio2);
		r("k=%d veol=%d veof=%d", k, (int)tio2.c_cc[VEOL], (int)tio2.c_cc[VEOF]);
		break;
	case 2:
		tcgetattr(s, &tio);
		k = cfsetospeed(&tio, B38400);
		r("k=%d speed=%lu", k, (unsigned long)cfgetospeed(&tio));
		break;
	case 3:
		tcgetattr(s, &tio);
		k = cfsetispeed(&tio, B0);
		r("k=%d speed=%lu", k, (unsigned long)cfgetispeed(&tio));
		break;
	case 4:
		k = tcflow(s, TCOOFF);
		k = tcflow(s, TCOON);
		r("flow=%d", k);
		break;
	case 5:
		k = tcsendbreak(s, 0);
		r("k=%d", k);
		break;
	case 6:
		write(m, "x", 1);
		k = tcflush(s, TCIFLUSH);
		r("flush=%d", k);
		break;
	case 7:
		tcgetattr(s, &tio);
		tio.c_lflag &= ~(ECHO | ICANON);
		k = tcsetattr(s, TCSANOW, &tio);
		tcgetattr(s, &tio2);
		r("k=%d echo=%d canon=%d", k, (tio2.c_lflag & ECHO) != 0, (tio2.c_lflag & ICANON) != 0);
		break;
	case 8:
		tcgetattr(s, &tio);
		tio.c_oflag &= ~OPOST;
		k = tcsetattr(s, TCSANOW, &tio);
		tcgetattr(s, &tio2);
		r("k=%d opost=%d", k, (tio2.c_oflag & OPOST) != 0);
		break;
	case 9:
		r("cfmakeraw=%d", 1);
		tcgetattr(s, &tio);
		cfmakeraw(&tio);
		r(" raw_iflag=%lx lflag_has_icanon=%d", (unsigned long)tio.c_iflag, (tio.c_lflag & ICANON) != 0);
		break;
	case 10: {
		char nm[64];
		k = ttyname_r(s, nm, 2);
		r("k=%d errno=%d", k, errno);
		break;
	}
	case 11:
		r("isatty_bad=%d", isatty(-1));
		break;
	default: r("nocase");
	}
	close(m); close(s);
}

/* ---------------- C230: syslog masks 3 ---------------- */

static void
case_syslog3(int i)
{
	int k, k2;
	switch (i) {
	case 0:
		k = setlogmask(0);
		r("old=%#x", (unsigned)k);
		break;
	case 1:
		setlogmask(LOG_UPTO(LOG_CRIT));
		k = setlogmask(LOG_UPTO(LOG_INFO));
		k2 = setlogmask(0);
		r("prev=%#x cur=%#x", (unsigned)k, (unsigned)k2);
		break;
	case 2:
		r("%d %d %d", LOG_FAC(LOG_USER), LOG_PRI(LOG_USER), LOG_FAC(LOG_DAEMON | LOG_INFO) >> 3);
		break;
	case 3:
		r("err=%#x crit=%#x notice=%#x", (unsigned)LOG_MASK(LOG_ERR), (unsigned)LOG_MASK(LOG_CRIT), (unsigned)LOG_MASK(LOG_NOTICE));
		break;
	case 4:
		k = setlogmask(LOG_MASK(LOG_ERR) | LOG_MASK(LOG_CRIT));
		k2 = setlogmask(0);
		r("prev=%#x cur=%#x", (unsigned)k, (unsigned)k2);
		break;
	case 5:
		openlog("C230", LOG_NDELAY | LOG_PID, LOG_LOCAL0);
		k = setlogmask(LOG_UPTO(LOG_WARNING));
		r("k=%#x", (unsigned)k);
		closelog();
		break;
	case 6:
		r("%#x", (unsigned)LOG_MAKEPRI(LOG_LOCAL1, LOG_DEBUG));
		break;
	case 7:
		k = setlogmask(~0);
		k2 = setlogmask(0);
		r("allprev=%#x cur=%#x", (unsigned)k, (unsigned)k2);
		break;
	default: r("nocase");
	}
}

/* ---------------- C230: dbm beyond empty ---------------- */

static void
case_dbm3(int i)
{
	char path[PATH_MAX], kbuf[32];
	DBM *db = NULL;
	datum key, val, got;
	int k, cnt;
	snprintf(path, sizeof path, "%s/d3-%d", c183_wd, i);
	switch (i) {
	case 0:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("open=null errno=%d", errno); break; }
		key.dptr = "missing"; key.dsize = 7;
		got = dbm_fetch(db, key);
		r("dptrnull=%d dsize=%d err=%d", got.dptr == NULL, got.dsize, dbm_error(db));
		break;
	case 1:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "missing"; key.dsize = 7;
		k = dbm_delete(db, key);
		r("del=%d err=%d", k, dbm_error(db));
		break;
	case 2:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = ""; key.dsize = 0;
		val.dptr = "v"; val.dsize = 1;
		k = dbm_store(db, key, val, DBM_INSERT);
		got = dbm_fetch(db, key);
		r("store=%d dsize=%d", k, got.dsize);
		break;
	case 3:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		{ char kk[4] = {'a',0,'b','c'}; key.dptr = kk; key.dsize = 4; val.dptr = "nulkey"; val.dsize = 6; k = dbm_store(db, key, val, DBM_INSERT); got = dbm_fetch(db, key); r("store=%d dsize=%d", k, got.dsize); }
		break;
	case 4:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		for (k = 0; k < 50; k++) {
			snprintf(kbuf, sizeof kbuf, "key%02d", k);
			key.dptr = kbuf; key.dsize = 5;
			val.dptr = kbuf; val.dsize = 5;
			dbm_store(db, key, val, DBM_INSERT);
		}
		cnt = 0;
		for (got = dbm_firstkey(db); got.dptr; got = dbm_nextkey(db)) cnt++;
		r("cnt=%d", cnt);
		break;
	case 5:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "k"; key.dsize = 1; val.dptr = "v1"; val.dsize = 2;
		dbm_store(db, key, val, DBM_INSERT);
		dbm_close(db); db = NULL;
		db = dbm_open(path, O_RDONLY, 0);
		if (!db) { r("reopen=null errno=%d", errno); break; }
		got = dbm_fetch(db, key);
		r("persist=%d", got.dsize == 2 && got.dptr && got.dptr[0] == 'v');
		break;
	case 6:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "ro"; key.dsize = 2; val.dptr = "v"; val.dsize = 1;
		dbm_store(db, key, val, DBM_INSERT);
		dbm_close(db); db = NULL;
		db = dbm_open(path, O_RDONLY, 0);
		k = dbm_store(db, key, val, DBM_INSERT);
		r("store_ro=%d err=%d", k, db ? dbm_error(db) : -1);
		break;
	case 7:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "k"; key.dsize = 1; val.dptr = "v"; val.dsize = 1;
		dbm_store(db, key, val, DBM_INSERT);
		got = dbm_firstkey(db);
		r("first_size=%d", got.dsize);
		got = dbm_nextkey(db);
		r(" next_dptrnull=%d next_size=%d", got.dptr == NULL, got.dsize);
		break;
	case 8:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "k"; key.dsize = 1; val.dptr = "v"; val.dsize = 1;
		dbm_store(db, key, val, DBM_INSERT);
		dbm_clearerr(db);
		k = dbm_delete(db, key);
		got = dbm_fetch(db, key);
		r("del=%d fetchnull=%d err=%d", k, got.dptr == NULL, dbm_error(db));
		break;
	case 9:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("open=null errno=%d", errno); break; }
		r("dirfno_ge0=%d err=%d", dbm_dirfno(db) >= 0, dbm_error(db));
		break;
	case 10:
		db = dbm_open("/no/such/dir/db", O_RDWR | O_CREAT, 0644);
		r("open=%d errno=%d", db != NULL, errno);
		if (db) dbm_close(db);
		break;
	case 11:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "k"; key.dsize = 1; val.dptr = "v"; val.dsize = 1;
		dbm_store(db, key, val, DBM_INSERT);
		val.dptr = "v2"; val.dsize = 2;
		k = dbm_store(db, key, val, DBM_REPLACE);
		got = dbm_fetch(db, key);
		r("repl=%d dsize=%d first=%c", k, got.dsize, got.dsize > 0 ? got.dptr[0] : '?');
		break;
	default: r("nocase");
	}
	if (db) dbm_close(db);
}

/* ---------------- C230: sort stability/context 2 ---------------- */

static void
case_sort4(int i)
{
	int a[8], m, j;
	void *found;
	switch (i) {
	case 0:
		a[0]=9;a[1]=3;a[2]=7;a[3]=1;a[4]=8;a[5]=2;a[6]=6;a[7]=4;
		qsort(a, 8, sizeof a[0], c198_cmp_int);
		for (j = 0; j < 8; j++) r("%d ", a[j]);
		return;
	case 1:
		a[0]=5;a[1]=5;a[2]=5;a[3]=5;
		mergesort(a, 4, sizeof a[0], c198_cmp_int);
		r("all=%d", a[0] == 5 && a[3] == 5);
		return;
	case 2:
		a[0]=-3;a[1]=0;a[2]=-10;a[3]=7;
		heapsort(a, 4, sizeof a[0], c198_cmp_int);
		for (j = 0; j < 4; j++) r("%d ", a[j]);
		return;
	case 3:
		m = 0;
		r("mergesort0=%d", mergesort(a, 0, sizeof a[0], c198_cmp_int));
		return;
	case 4:
		m = 0;
		r("heapsort0=%d", heapsort(a, 0, sizeof a[0], c198_cmp_int));
		return;
	case 5:
		a[0]=1;a[1]=2;a[2]=3;
		found = bsearch(&a[0], a, 3, sizeof a[0], c198_cmp_int);
		r("first=%d", found != NULL && *(int *)found == 1);
		return;
	case 6:
		a[0]=1;a[1]=2;a[2]=3;
		found = bsearch(&a[2], a, 3, sizeof a[0], c198_cmp_int);
		r("last=%d", found != NULL && *(int *)found == 3);
		return;
	case 7: {
		struct c198_kv kv[8];
		kv[0]=(struct c198_kv){2,'a'}; kv[1]=(struct c198_kv){1,'b'}; kv[2]=(struct c198_kv){2,'c'}; kv[3]=(struct c198_kv){1,'d'};
		kv[4]=(struct c198_kv){3,'e'}; kv[5]=(struct c198_kv){2,'f'}; kv[6]=(struct c198_kv){1,'g'}; kv[7]=(struct c198_kv){3,'h'};
		mergesort(kv, 8, sizeof kv[0], c198_cmp_key);
		for (j = 0; j < 8; j++) r("%c", kv[j].tag);
		return;
	}
	case 8:
		a[0]=4;a[1]=2;a[2]=5;a[3]=1;a[4]=3; m = 1;
		qsort_r(a, 5, sizeof a[0], &m, c198_cmp_ctx);
		for (j = 0; j < 5; j++) r("%d ", a[j]);
		return;
	case 9:
		a[0]=4;a[1]=2;a[2]=5;a[3]=1;a[4]=3; m = -1;
		qsort_r(a, 5, sizeof a[0], &m, c198_cmp_ctx);
		for (j = 0; j < 5; j++) r("%d ", a[j]);
		return;
	case 10: {
		char *strs[3] = {"zebra", "apple", "mango"};
		qsort(strs, 3, sizeof strs[0], c198_cmp_str);
		for (j = 0; j < 3; j++) r("%s ", strs[j]);
		return;
	}
	case 11:
		a[0]=42;
		qsort(a, 1, sizeof a[0], c198_cmp_int);
		r("one=%d", a[0]);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: getdate corners 2 ---------------- */

static void
case_getdate2(int i)
{
	char path[PATH_MAX];
	struct tm *tm;
	FILE *f;
	const char *input = "2020-01-01";
	const char *tmpl = "%Y-%m-%d";
	snprintf(path, sizeof path, "%s/gd2-%d", c183_wd, i);
	switch (i) {
	case 0: input = "2020-02-29"; break;
	case 1: input = "2019-02-29"; break;
	case 2: tmpl = "%H:%M"; input = "25:00"; break;
	case 3: tmpl = "%H:%M"; input = "23:59"; break;
	case 4: tmpl = "%Y"; input = "2020x"; break;
	case 5: tmpl = "%Y %m %d %H %M %S"; input = "2020 01 02 03 04 05"; break;
	case 6: tmpl = "%a"; input = "Thu"; break;
	case 7: tmpl = "%s"; input = "1600000000"; break;
	case 8: tmpl = "%Y-%m-%d\n%H:%M"; input = "2020-01-01"; break;
	case 9: tmpl = ""; input = "2020"; break;
	case 10: tmpl = "%Y-%m-%d "; input = "2020-01-01 "; break;
	case 11: tmpl = "%Q"; input = "x"; break;
	default: r("nocase"); return;
	}
	f = fopen(path, "w");
	fputs(tmpl, f); fputc('\n', f); fclose(f);
	setenv("DATEMSK", path, 1);
	getdate_err = 0;
	tm = getdate(input);
	if (!tm) { r("null err=%d", getdate_err); return; }
	if (i == 3)
		r("H=%d M=%d", tm->tm_hour, tm->tm_min);
	else if (i == 6)
		r("wd=%d", tm->tm_wday);
	else if (i == 9)
		r("nonnull=1");
	else if (i == 5 || i == 7)
		r("y=%d m=%d d=%d H=%d M=%d S=%d", tm->tm_year, tm->tm_mon, tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec);
	else
		r("y=%d m=%d d=%d", tm->tm_year, tm->tm_mon, tm->tm_mday);
}

/* ---------------- C230: remaining surface ---------------- */

static int
c230_sn_cmp(const struct dirent **a, const struct dirent **b)
{
	return strcmp((*a)->d_name, (*b)->d_name);
}


static void
case_misc5(int i)
{
	switch (i) {
	case 0: {
		struct dirent **nl = NULL;
		int n, j;
		if (!mkcase()) { r("mkcase"); return; }
		touch("b2"); touch("a10"); touch("a2"); touch("a1");
		n = scandir(".", &nl, NULL, alphasort);
		r("n=%d", n);
		for (j = 0; j < n; j++) { r(" %s", nl[j]->d_name); free(nl[j]); }
		free(nl);
		return;
	}
	case 1: {
		struct dirent **nl = NULL;
		int n, j;
		if (!mkcase()) { r("mkcase"); return; }
		touch("keep.txt"); touch("skip.c"); touch("keep2.txt");
		n = scandir(".", &nl, (int (*)(const struct dirent *))NULL, alphasort);
		r("all=%d", n);
		for (j = 0; j < n; j++) { r(" %s", nl[j]->d_name); free(nl[j]); }
		free(nl);
		return;
	}
	case 2: {
		char *arr[4] = {"pear", "apple", "fig", "apple"};
		radixsort((const unsigned char **)arr, 4, NULL, 0);
		r("%s %s %s %s", arr[0], arr[1], arr[2], arr[3]);
		return;
	}
	case 3: {
		char *arr[4] = {"pear", "apple", "fig", "apple"};
		sradixsort((const unsigned char **)arr, 4, NULL, 0);
		r("%s %s %s %s", arr[0], arr[1], arr[2], arr[3]);
		return;
	}
	case 4: {
		char buf[32];
		strmode(S_IFREG | 0644, buf);
		r("%s", esc(buf));
		strmode(S_IFDIR | 0755, buf);
		r(" %s", esc(buf));
		return;
	}
	case 5: {
		char buf[32];
		strmode(S_IFLNK | 0777, buf);
		r("%s", esc(buf));
		strmode(S_IFCHR | 0660, buf);
		r(" %s", esc(buf));
		return;
	}
	case 6: {
		uuid_t u;
		char out[40];
		int k = uuid_parse("550e8400-e29b-41d4-a716-446655440000", u);
		uuid_unparse_lower(u, out);
		r("k=%d out=%s", k, out);
		return;
	}
	case 7: {
		uuid_t a, b;
		uuid_parse("550e8400-e29b-41d4-a716-446655440000", a);
		uuid_parse("550e8400-e29b-41d4-a716-446655440000", b);
		r("cmp=%d", uuid_compare(a, b));
		return;
	}
	case 8: {
		if (setlocale(LC_CTYPE, "en_US.UTF-8") == NULL) { r("SKIP no en_US.UTF-8"); return; }
		r("alpha_e=%d space20=%d print_e=%d upper=%d", iswalpha(L'\u00e9'), iswspace(0x2003), iswprint(L'\u00e9'), iswupper(L'\u00c9'));
		return;
	}
	case 9: {
		wctrans_t up;
		if (setlocale(LC_CTYPE, "en_US.UTF-8") == NULL) { r("SKIP no en_US.UTF-8"); return; }
		up = wctrans("toupper");
		r("up=%lx e=%lx lower=%lx", (unsigned long)towctrans(L'\u00e9', up), (unsigned long)towupper(L'\u00e9'), (unsigned long)towlower(L'\u00c9'));
		return;
	}
	case 10: {
		const char *e = NULL;
		long long v = strtonum("42", 0, 100, &e);
		r("v=%lld e=%s", v, e ? e : "(null)");
		return;
	}
	case 11: {
		const char *e = NULL;
		long long v = strtonum("999", 0, 100, &e);
		r("v=%lld e=%s", v, e ? e : "(null)");
		return;
	}
	case 12:
		r("l64a=%s a64l=%ld", l64a(12345), (long)a64l(l64a(12345)));
		return;
	case 13:
		r("prog=%s", getprogname());
		return;
	default: r("nocase"); return;
	}
}


/* ---------------- C230: stdio6 ---------------- */

static void
case_stdio6(int i)
{
	static char m[64];
	char b[64], path[PATH_MAX];
	char *mb = NULL;
	size_t ms = 0, n;
	FILE *f;
	int k, k2, fd;
	memset(b, 0, sizeof b);
	snprintf(path, sizeof path, "%s/st6-%d", c183_wd, i);
	switch (i) {
	case 0:
		memset(m, 0, sizeof m);
		memcpy(m, "abcdef", 6);
		f = fmemopen(m, 6, "r+");
		if (!f) { r("open=null errno=%d", errno); break; }
		fseek(f, 1, SEEK_SET);
		fputs("XY", f);
		fflush(f);
		hexshow("buf", m, 6);
		fclose(f);
		break;
	case 1:
		memset(m, 0, sizeof m);
		errno = 0;
		f = fmemopen(m, 0, "w+");
		r("open=%d errno=%d", f != NULL, errno);
		if (f) fclose(f);
		break;
	case 2:
		f = open_memstream(&mb, &ms);
		if (!f) { r("open=null errno=%d", errno); break; }
		fputs("ab", f);
		k = (int)fseek(f, 3, SEEK_END);
		fputc('x', f);
		fclose(f);
		r("seek=%d size=%zu", k, ms);
		hexshow("buf", mb, ms);
		free(mb);
		break;
	case 3:
		f = tmpfile();
		fputs("hello", f);
		rewind(f);
		k = ungetc('X', f);
		k2 = ungetc('Y', f);
		r("un1=%d un2=%d", k, k2);
		r(" c1=%d c2=%d c3=%d", fgetc(f), fgetc(f), fgetc(f));
		fclose(f);
		break;
	case 4:
		f = tmpfile();
		errno = 0;
		k = ungetc(EOF, f);
		r("unget_eof=%d errno=%d err=%d tell=%d", k, errno, ferror(f) != 0, (int)ftell(f));
		fclose(f);
		break;
	case 5:
		f = tmpfile();
		fputc('a', f);
		rewind(f);
		k = fgetc(f);
		k2 = fgetc(f);
		r("eof=%d err=%d first=%d second=%d", feof(f) != 0, ferror(f) != 0, k, k2);
		clearerr(f);
		r(" after_clear eof=%d err=%d", feof(f) != 0, ferror(f) != 0);
		fclose(f);
		break;
	case 6:
		f = tmpfile();
		fputs("abcdef", f);
		rewind(f);
		n = fread(b, 1, 2, f);
		k = fpurge(f);
		r("pre=%zu purge=%d tell=%d", n, k, (int)ftell(f));
		r(" next=%d", fgetc(f));
		fclose(f);
		break;
	case 7:
		r("fflush_null=%d", fflush(NULL));
		break;
	case 8:
		f = tmpfile();
		flockfile(f);
		k = fgetc(f);
		fputc('Q', f);
		funlockfile(f);
		r("get0=%d tell=%d", k, (int)ftell(f));
		rewind(f);
		r(" back=%d", fgetc(f));
		fclose(f);
		break;
	case 9:
		f = tmpfile();
		fputs("ab", f);
		rewind(f);
		errno = 0;
		n = fread(b, 0, 5, f);
		k = (int)fwrite("zz", 0, 5, f);
		r("fr0=%zu fw0=%d tell=%d eof=%d errno=%d", n, k, (int)ftell(f), feof(f) != 0, errno);
		fclose(f);
		break;
	case 10: {
		char *line = NULL;
		size_t cap = 0;
		static const char src[5] = {'a','b',0,'c','d'};
		memcpy(m, src, 5);
		f = fmemopen(m, 5, "r");
		if (!f) { r("open=null errno=%d", errno); break; }
		k = (int)getdelim(&line, &cap, 0, f);
		r("got=%d cap_ge=%d", k, cap >= 3);
		hexshow("line", line, k > 0 ? (size_t)k : 0);
		free(line);
		fclose(f);
		break;
	}
	case 11:
		f = tmpfile();
		fputs("ab", f);
		errno = 0;
		k = (int)fseek(f, -100, SEEK_END);
		r("seek=%d tell=%d errno=%d", k, (int)ftell(f), errno);
		fclose(f);
		break;
	case 12: {
		static char sb[4];
		memset(sb, 0, sizeof sb);
		f = tmpfile();
		setbuffer(f, sb, sizeof sb);
		fputs("hi", f);
		r("tell=%d", (int)ftell(f));
		fclose(f);
		break;
	}
	case 13:
		fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0644);
		if (fd < 0) { r("fd=-1 errno=%d", errno); break; }
		f = fdopen(fd, "r+");
		if (!f) { r("open=null errno=%d", errno); break; }
		fputs("data", f);
		fflush(f);
		fseek(f, 0, SEEK_SET);
		n = fread(b, 1, 4, f);
		r("n=%zu", n);
		hexshow("buf", b, n);
		fclose(f);
		break;
	case 14:
		f = tmpfile();
		fputc('a', f);
		fseek(f, 0, SEEK_SET);
		k = fputc('b', f);
		r("put=%d tell=%d err=%d", k, (int)ftell(f), ferror(f) != 0);
		rewind(f);
		r(" reread=%d%d", fgetc(f), fgetc(f));
		fclose(f);
		break;
	case 15:
		f = tmpfile();
		fputs("xy", f);
		rewind(f);
		k = (int)fread(b, 2, 0, f);
		r("items=%d tell=%d byte=%d", k, (int)ftell(f), fgetc(f));
		k2 = (int)fwrite(b, 5, 0, f);
		r(" witems=%d tell=%d", k2, (int)ftell(f));
		fclose(f);
		break;
	default:
		r("nocase");
	}
}

/* ---------------- C230: printf corners 5 ---------------- */

static void
case_pf5(int i)
{
	char b[1024];
	int n, d = 0;
	static int anchor;
	b[0] = 0;
	switch (i) {
	case 0: n = snprintf(b, sizeof b, "%#x|%#X|%#o", 16, 16, 8); break;
	case 1: n = snprintf(b, sizeof b, "%a|%A", 3.25, -0.0); break;
	case 2: n = snprintf(b, sizeof b, "%f|%F|%e|%g", INFINITY, NAN, INFINITY, NAN); break;
	case 3: n = snprintf(b, sizeof b, "%.20f|%.1f|%.1f|%.1f", 0.1, 0.25, 0.35, 0.45); break;
	case 4: n = snprintf(b, sizeof b, "%e|%E|%g|%G", 123456.789, 1e-300, 100000.0, 0.0001); break;
	case 5:
		memset(b, 'Z', sizeof b);
		n = snprintf(b, 8, "|%5c|%-5c|", 'A', 0);
		r("n=%d", n);
		hexshow("buf", b, 8);
		return;
	case 6: n = snprintf(b, sizeof b, "%10s|%-10.3s|", "hi", "hello"); break;
	case 7: n = snprintf(b, sizeof b, "%08.3f|%+08.3f|", -1.25, 1.25); break;
	case 8: n = snprintf(b, sizeof b, "%hhd|%hhu|%hd|%hu", 300, -1, 70000, -1); break;
	case 9: n = snprintf(b, sizeof b, "%1$d|%1$d|%1$05d", 7); break;
	case 10: n = snprintf(b, sizeof b, "%*.*f|", 10, 2, 1.25); break;
	case 11:
		memset(b, 'Z', sizeof b);
		n = snprintf(b, 6, "%s", "abcdefgh");
		r("n=%d", n);
		hexshow("buf", b, 6);
		return;
	case 12: {
		char b2[64];
		n = snprintf(b, sizeof b, "%p", (void *)&anchor);
		snprintf(b2, sizeof b2, "%p", (void *)&anchor);
		r("n=%d same=%d len=%zu pfx=%d", n, strcmp(b, b2) == 0, strlen(b), b[0] == '0' && b[1] == 'x');
		return;
	}
	case 13: n = snprintf(b, sizeof b, "%i|%02i|%-4i|", 5, 5, 5); break;
	case 14: n = snprintf(b, sizeof b, "%jd|%ju|%lu", (intmax_t)-42, (uintmax_t)42, (unsigned long)42); break;
	case 15: n = snprintf(b, sizeof b, "%.0e|%.0g|%#.0f|%#.0e", 12345.0, 12345.0, 1.0, 100.0); break;
	default: r("nocase"); return;
	}
	r("n=%d out=%s", n, esc(b));
}

/* ---------------- C230: scanf corners 6 ---------------- */

static void
case_sc6(int i)
{
	char s[64], s2[64];
	int d = -99, n = -1, ret;
	double f = -99;
	void *p = NULL;
	s[0] = s2[0] = 0;
	switch (i) {
	case 0: ret = sscanf("0x1.8p1", "%la", &f); break;
	case 1: ret = sscanf("inf", "%lf", &f); break;
	case 2: ret = sscanf("nan", "%lf", &f); break;
	case 3: ret = sscanf("abcabd", "%[a-c]", s); break;
	case 4: ret = sscanf("xyzab", "%[^a-c]", s); break;
	case 5: ret = sscanf("10-20", "%d%n-%d", &d, &n, &d); break;
	case 6: ret = sscanf("1234", "%2d%2d", &d, &n); break;
	case 7: ret = sscanf("   hi there", "%3s %s", s, s2); break;
	case 8: ret = sscanf("ab", "%c%c", s, s + 1); s[2] = 0; break;
	case 9: ret = sscanf("line1\nline2", "%[^\n]%*c%s", s, s2); break;
	case 10: ret = sscanf("08", "%i", &d); break;
	case 11: ret = sscanf("-x", "%d", &d); break;
	case 12: ret = sscanf("  -", "%d", &d); break;
	case 13: ret = sscanf(",a", "%5[^,]", s); break;
	case 14: ret = sscanf("1.5e3", "%lf", &f); break;
	case 15: ret = sscanf("0x10", "%p", &p); break;
	default: r("nocase"); return;
	}
	r("ret=%d d=%d n=%d f=%g pval=%lu s=%s s2=%s", ret, d, n, f, (unsigned long)(uintptr_t)p, esc(s), esc(s2));
}

/* ---------------- C230: multibyte corners 5 ---------------- */

static void
case_mb5(int i)
{
	mbstate_t st;
	wchar_t ws[16], wc = 0;
	char buf[32], src[32];
	const char *sp;
	const wchar_t *wsp;
	size_t k;
	if (setlocale(LC_CTYPE, "en_US.UTF-8") == NULL) {
		r("SKIP no en_US.UTF-8");
		return;
	}
	memset(&st, 0, sizeof st);
	memset(buf, 0, sizeof buf);
	memset(ws, 0, sizeof ws);
	switch (i) {
	case 0:
		sp = "h\xc3\xa9z";
		k = mbsrtowcs(NULL, &sp, 0, &st);
		r("k=%zu src_off=%ld", k, sp ? (long)(sp - "h\xc3\xa9z") : -1L);
		return;
	case 1:
		sp = "h\xc3\xa9z";
		ws[0] = L'Q';
		k = mbsrtowcs(ws, &sp, 0, &st);
		r("k=%zu ws0=%lx sp_off=%ld", k, (unsigned long)ws[0], (long)(sp - "h\xc3\xa9z"));
		return;
	case 2:
		wsp = L"h\xe9z";
		k = wcsrtombs(NULL, &wsp, 0, &st);
		r("k=%zu wsp_off=%ld", k, wsp ? (long)(wsp - L"h\xe9z") : -1L);
		return;
	case 3:
		k = wcstombs(buf, L"h\xe9z", 1);
		r("k=%zu buf0=%d", k, (unsigned char)buf[0]);
		return;
	case 4:
		k = mbstowcs(NULL, "h\xc3\xa9z", 4);
		r("k=%zu", k);
		return;
	case 5:
		errno = 0;
		k = mbrtowc(&wc, "\xc3", 1, &st);
		r("kpos=%d neg2=%d errno=%d init=%d", k > 0, (ssize_t)k == -2, errno, mbsinit(&st));
		return;
	case 6:
		k = mbrtowc(&wc, "\xe2\x82", 2, &st);
		r("neg2=%d init=%d", (ssize_t)k == -2, mbsinit(&st));
		return;
	case 7:
		errno = 0;
		k = mbrtowc(&wc, "\xc0\x80", 2, &st);
		r("neg1=%d errno=%d init=%d", (ssize_t)k == -1, errno, mbsinit(&st));
		return;
	case 8:
		errno = 0;
		k = mbrtowc(&wc, "\xed\xa0\x80", 3, &st);
		r("neg1=%d errno=%d", (ssize_t)k == -1, errno);
		return;
	case 9:
		r("a=%d e9neg=%d", btowc('a') == L'a', btowc(0xe9) == (wint_t)WEOF);
		return;
	case 10:
		r("a=%d e_neg=%d", wctob(L'a') == 'a', wctob(L'\xe9') == EOF);
		return;
	case 11: {
		FILE *f = tmpfile();
		k = (size_t)putwc((wchar_t)0xD800, f);
		r("sentinel_eq=%d err=%d tell=%d", k == (size_t)WEOF, ferror(f) != 0, (int)ftell(f));
		fclose(f);
		return;
	}
	case 12: {
		FILE *f = tmpfile();
		static const char src2[3] = {(char)0xff, 'a', 0};
		memcpy(buf, src2, 3);
		fwrite(buf, 1, 3, f);
		rewind(f);
		wint_t w1 = fgetwc(f);
		r("w1eof=%d err=%d w2=%d", w1 == WEOF, ferror(f) != 0, (int)fgetwc(f));
		fclose(f);
		return;
	}
	case 13: {
		FILE *f = tmpfile();
		fputwc(L'a', f);
		rewind(f);
		k = (size_t)ungetwc(L'x', f);
		r("un=%d c1=%d c2=%d", k != (size_t)WEOF, (int)fgetwc(f), (int)fgetwc(f));
		fclose(f);
		return;
	}
	case 14:
		memset(&st, 0, sizeof st);
		r("fresh_init=%d", mbsinit(&st));
		k = mbrtowc(&wc, "\xc3", 1, &st);
		r(" partial_init=%d neg2=%d", mbsinit(&st), (ssize_t)k == -2);
		k = mbrtowc(&wc, "\xa9", 1, &st);
		r(" done_init=%d wc=%lx", mbsinit(&st), (unsigned long)wc);
		return;
	case 15:
		errno = 0;
		k = wcrtomb(buf, (wchar_t)0xD800, &st);
		r("neg1=%d errno=%d", k == (size_t)-1, errno);
		return;
	default: r("nocase");
	}
}


/* ---------------- C230: locale corners 5 ---------------- */

static void
case_loc5(int i)
{
	locale_t loc, loc2, old;
	struct lconv *lc;
	switch (i) {
	case 0:
		setlocale(LC_NUMERIC, "C");
		errno = 0;
		r("badnull=%d errno=%d still=%s", setlocale(LC_NUMERIC, "NO-SUCH-LOCALE-XYZ") == NULL, errno, setlocale(LC_NUMERIC, NULL));
		return;
	case 1:
		loc = newlocale(0, "C", NULL);
		r("mask0=%d ctype=%s", loc != NULL, loc ? querylocale(LC_CTYPE_MASK, loc) : "-");
		if (loc) freelocale(loc);
		return;
	case 2:
		setlocale(LC_ALL, "C");
		loc = duplocale(LC_GLOBAL_LOCALE);
		r("glob_dup=%d numeric=%s", loc != NULL, loc ? querylocale(LC_NUMERIC_MASK, loc) : "-");
		if (loc) freelocale(loc);
		return;
	case 3:
		errno = 0;
		freelocale(NULL);
		r("survived=1 errno=%d", errno);
		return;
	case 4:
		setlocale(LC_ALL, "C");
		r("item0_len=%zu itemneg_len=%zu", strlen(nl_langinfo(0)), strlen(nl_langinfo(-1)));
		return;
	case 5:
		setlocale(LC_ALL, "C");
		lc = localeconv();
		r("dp=%s thou_len=%zu grp_len=%zu", lc->decimal_point, strlen(lc->thousands_sep), strlen(lc->grouping));
		return;
	case 6:
		if (setlocale(LC_ALL, "en_US.UTF-8") == NULL) { r("SKIP no en_US.UTF-8"); return; }
		lc = localeconv();
		r("dp=%s thou=%s grp0=%d", lc->decimal_point, esc(lc->thousands_sep), lc->grouping && lc->grouping[0] ? (unsigned char)lc->grouping[0] : -1);
		return;
	case 7:
		setlocale(LC_ALL, "C");
		r("cutf8_null=%d", setlocale(LC_ALL, "C.UTF-8") == NULL);
		return;
	case 8:
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", NULL);
		if (!loc) { r("SKIP no en_US.UTF-8 locale_t"); return; }
		r("coll=%d ctype=%s", strcoll_l("a", "b", loc) < 0 && strcoll_l("b", "a", loc) > 0, querylocale(LC_CTYPE_MASK, loc));
		freelocale(loc);
		return;
	case 9:
		loc2 = newlocale(LC_ALL_MASK, "C", NULL);
		loc = loc2 ? newlocale(LC_MESSAGES_MASK, "en_US.UTF-8", loc2) : NULL;
		r("ok=%d msg=%s ctype_from_base=%s", loc != NULL, loc ? querylocale(LC_MESSAGES_MASK, loc) : "-", loc ? querylocale(LC_CTYPE_MASK, loc) : "-");
		if (loc) freelocale(loc);
		if (loc2) freelocale(loc2);
		return;
	case 10:
		setlocale(LC_ALL, "C");
		old = uselocale(LC_GLOBAL_LOCALE);
		r("ret_cur=%d ctype=%s", old != NULL, old ? querylocale(LC_CTYPE_MASK, uselocale(NULL)) : "-");
		return;
	case 11:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		r("badmask_null=%d", loc ? querylocale(0x7fffffff, loc) == NULL : -1);
		if (loc) freelocale(loc);
		return;
	case 12:
		setlocale(LC_ALL, "C");
		r("mon1=%s abday0=%s d_fmt_len=%zu", nl_langinfo(MON_1), nl_langinfo(ABDAY_1), strlen(nl_langinfo(D_FMT)));
		return;
	case 13: {
		char buf[32];
		size_t n;
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		memset(buf, 'Z', sizeof buf);
		n = loc ? strxfrm_l(buf, "abc", 2, loc) : 999;
		r("n=%zu first=%s third=%c", n, esc(buf), buf[2]);
		if (loc) freelocale(loc);
		return;
	}
	default: r("nocase");
	}
}

/* ---------------- C230: iconv corners 6 ---------------- */

static void
case_iconv6(int i)
{
	char out[128], inb[64];
	iconv_t cd;
	char *ip, *op;
	size_t inl, outl, k, total;
	int e, round;
	memset(out, 0, sizeof out);
	memset(inb, 0, sizeof inb);
	switch (i) {
	case 0:
		errno = 0;
		cd = iconv_open("NO-SUCH-ENCODING-XYZ", "UTF-8");
		e = errno;
		r("to_bad=%d errno=%d", cd == (iconv_t)-1, e);
		if (cd != (iconv_t)-1) iconv_close(cd);
		errno = 0;
		cd = iconv_open("UTF-8", "NO-SUCH-ENCODING-XYZ");
		e = errno;
		r(" from_bad=%d errno=%d", cd == (iconv_t)-1, e);
		if (cd != (iconv_t)-1) iconv_close(cd);
		return;
	case 1:
		cd = iconv_open("UTF-8//IGNORE", "UTF-8");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "a\xff" "b\xc3\xa9z", 6);
		ip = inb; inl = 6; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd inleft=%zu out=%s", (ssize_t)k, inl, esc(out));
		iconv_close(cd);
		return;
	case 2:
		cd = iconv_open("US-ASCII//TRANSLIT", "UTF-16LE");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "a\x00\xe9\x00z\x00", 6);
		ip = inb; inl = 6; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd out=%s", (ssize_t)k, esc(out));
		iconv_close(cd);
		return;
	case 3:
		cd = iconv_open("SHIFT-JIS", "UTF-8");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "a\xc3\xa9z", 4);
		ip = inb; inl = 4; op = out; outl = sizeof out;
		for (round = 0; round < 4; round++) {
			char *one = inb + round;
			size_t oneleft = 1;
			k = iconv(cd, &one, &oneleft, &op, &outl);
			(void)k;
		}
		r("outlen=%zu inleft_total=%d", (size_t)(op - out), 0);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 4:
		cd = iconv_open("UTF-8", "UTF-16LE");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "a\x00\xe9\x00z\x00", 6);
		ip = inb; inl = 6; op = out; outl = sizeof out;
		for (round = 0; round < 6; round++) {
			char *one = inb + round;
			size_t oneleft = 1;
			k = iconv(cd, &one, &oneleft, &op, &outl);
			(void)k;
		}
		r("outlen=%zu out=%s", (size_t)(op - out), esc(out));
		iconv_close(cd);
		return;
	case 5:
		cd = iconv_open("UTF-16BE", "ISO-8859-1");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "a\xe9z", 3);
		ip = inb; inl = 3; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd", (ssize_t)k);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 6:
		cd = iconv_open("UTF-16LE", "UTF-8");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "h\xc3\xa9llo", 6);
		ip = inb; inl = 6; total = 0;
		while (inl > 0 && total < sizeof out - 2) {
			char chunk[2];
			char *op2 = chunk;
			size_t outleft = sizeof chunk;
			size_t before_in = inl;
			k = iconv(cd, &ip, &inl, &op2, &outleft);
			memcpy(out + total, chunk, sizeof chunk - outleft);
			total += sizeof chunk - outleft;
			if (k == (size_t)-1 && errno != E2BIG) break;
			if (inl == before_in && outleft == sizeof chunk) break;
		}
		r("total=%zu inleft=%zu", total, inl);
		hexshow("out", out, total);
		iconv_close(cd);
		return;
	case 7:
		cd = iconv_open("UTF-8", "UTF-16LE");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "a", 1);
		ip = inb; inl = 1; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		(void)k;
		iconv(cd, NULL, NULL, NULL, NULL);
		memset(out, 0, sizeof out);
		memcpy(inb, "Z\x00", 2);
		ip = inb; inl = 2; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("after_reset=%s k=%zd", esc(out), (ssize_t)k);
		iconv_close(cd);
		return;
	case 8:
		cd = iconv_open("UTF-8", "EUC-JP");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "\x8f\xa4", 2);
		ip = inb; inl = 2; op = out; outl = sizeof out;
		errno = 0;
		k = iconv(cd, &ip, &inl, &op, &outl);
		e = errno;
		r("k=%zd errno=%d inleft=%zu", (ssize_t)k, e, inl);
		iconv_close(cd);
		return;
	case 9:
		cd = iconv_open("WINDOWS-31J", "UTF-8");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "a\xc3\xa9z", 4);
		ip = inb; inl = 4; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd", (ssize_t)k);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 10:
		cd = iconv_open("UTF-32BE", "UTF-8");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "A\xf0\x9f\x98\x80z", 6);
		ip = inb; inl = 6; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd", (ssize_t)k);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 11:
		cd = iconv_open("UTF-8", "ISO-2022-JP");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "\x1b$B$3$s\x1b(B", 8);
		ip = inb; inl = 8; op = out; outl = sizeof out;
		iconv(cd, &ip, &inl, &op, &outl);
		r("pre=%zu", (size_t)(op - out));
		hexshow("prebuf", out, (size_t)(op - out));
		k = iconv(cd, NULL, NULL, &op, &outl);
		r(" flush=%zd total=%zu", (ssize_t)k, (size_t)(op - out));
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 12:
		cd = iconv_open("UTF-8", "UTF-16LE");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		memcpy(inb, "\x00\xd8\x00\xdc", 4);
		ip = inb; inl = 4; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd", (ssize_t)k);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 13:
		cd = iconv_open("UTF-8", "UTF-8");
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; }
		ip = inb; inl = 0; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("empty=%zd errno=%d outlen=%zu", (ssize_t)k, errno, (size_t)(op - out));
		iconv_close(cd);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: regex corners 7 ---------------- */

static void
regshowSE(const char *pat, int flags, const char *str, int nm, long so, long eo, int eflags)
{
	regex_t re;
	regmatch_t pm[4];
	char err[128];
	int rc;
	rc = regcomp(&re, pat, flags);
	if (rc != 0) {
		regerror(rc, &re, err, sizeof err);
		r("comp=%d(%s)", rc, esc(err));
		return;
	}
	memset(pm, 0, sizeof pm);
	if (flags & REG_STARTEND) {
		pm[0].rm_so = (regoff_t)so;
		pm[0].rm_eo = (regoff_t)eo;
	}
	rc = regexec(&re, str, (size_t)nm, nm ? pm : NULL, eflags | (flags & REG_STARTEND));
	if (rc == 0 && nm > 0)
		r("exec=0 m0=%ld,%ld m1=%ld,%ld", (long)pm[0].rm_so, (long)pm[0].rm_eo, (long)pm[1].rm_so, (long)pm[1].rm_eo);
	else
		r("exec=%d", rc);
	regfree(&re);
}

static void
case_reg7(int i)
{
	switch (i) {
	case 0: regshowSE("b", REG_EXTENDED | REG_STARTEND, "aab", 1, 2, 3, 0); break;
	case 1: regshowSE("b", REG_EXTENDED | REG_STARTEND, "ab", 1, 0, 1, 0); break;
	case 2: regshowSE("a+", REG_EXTENDED | REG_NOSUB, "baa", 0, 0, 0, 0); break;
	case 3: regshowSE("[a-z]+", REG_EXTENDED | REG_ICASE, "123ABC", 1, 0, 0, 0); break;
	case 4: regshowSE("a.b", REG_EXTENDED | REG_NEWLINE, "a\nb", 1, 0, 0, 0); break;
	case 5: regshowSE("^b", REG_EXTENDED | REG_NEWLINE, "a\nb", 1, 0, 0, 0); break;
	case 6: regshowSE("(a)\\1", REG_EXTENDED, "aa", 1, 0, 0, 0); break;
	case 7: regshowSE("\\(a\\)\\1", 0, "aa", 2, 0, 0, 0); break;
	case 8: regshowSE("[[:<:]]foo[[:>:]]", 0, "afoo foo", 1, 0, 0, 0); break;
	case 9: regshowSE("a.b", REG_NOSPEC, "a.b", 1, 0, 0, 0); break;
	case 10: regshowSE("a.b", REG_NOSPEC, "axb", 1, 0, 0, 0); break;
	case 11: regshowSE("(ab|a)", REG_EXTENDED, "a", 2, 0, 0, 0); break;
	case 12: regshowSE("(a+)+", REG_EXTENDED, "aaa", 2, 0, 0, 0); break;
	case 13: {
		regex_t re;
		char tiny[4];
		int rc = regcomp(&re, "a{2,1}", REG_EXTENDED);
		size_t need = regerror(rc, &re, tiny, sizeof tiny);
		r("rc=%d need=%zu tiny=%s", rc, need, esc(tiny));
		if (rc == 0) regfree(&re);
		break;
	}
	case 14: regshowSE("ch", REG_EXTENDED, "xch", 1, 0, 0, 0); break;
	case 15: regshowSE("[[=a=]]+", REG_EXTENDED, "1aab", 1, 0, 0, 0); break;
	default: r("nocase");
	}
}

/* ---------------- C230: glob corners 5 ---------------- */

static void
case_glob5(int i)
{
	if (!mkcase()) { r("mkcase failed"); return; }
	touch("a1"); touch("a2"); touch("b.txt"); touch("["); touch("x y");
	mkdir("dd", 0755); touch("dd/inner.txt"); mkdir("ee", 0755);
	symlink("dd", "dlink"); symlink("a1", "alink");
	switch (i) {
	case 0: globshow("z*", GLOB_NOCHECK, 0); break;
	case 1: globshow("a1", GLOB_NOMAGIC, 0); break;
	case 2: globshow("*/", 0, 0); break;
	case 3: globshow("d*/", GLOB_MARK, 0); break;
	case 4: globshow("{a1,{a2,}}", GLOB_BRACE, 0); break;
	case 5: globshow("{a1}", GLOB_BRACE, 0); break;
	case 6: globshow("[^a]*", 0, 0); break;
	case 7: globshow("a[[:digit:]]", 0, 0); break;
	case 8: globshow("a?.txt", 0, 0); break;
	case 9: globshow("a1/", 0, 0); break;
	case 10: globshow("dd/*", 0, 0); break;
	case 11: globshow("**", 0, 0); break;
	case 12: globshow("[[]", 0, 0); break;
	case 13: globshow("dlink/*", 0, 0); break;
	default: r("nocase");
	}
}


/* ---------------- C230: strftime corners 4 ---------------- */

static void
case_sftime4(int i)
{
	struct tm tm, lt;
	char b[512];
	size_t n;
	time_t t;
	memset(&tm, 0, sizeof tm);
	memset(b, 0, sizeof b);
	tm.tm_year = 120; tm.tm_mon = 6; tm.tm_mday = 15;
	tm.tm_hour = 12; tm.tm_min = 34; tm.tm_sec = 56; tm.tm_isdst = 0;
	setenv("TZ", "UTC0", 1); tzset();
	switch (i) {
	case 0:
		n = strftime(b, sizeof b, "%Z %z", &tm);
		break;
	case 1:
		setenv("TZ", "EST5EDT,M3.2.0/2,M11.1.0/2", 1); tzset();
		t = mktime(&tm);
		localtime_r(&t, &lt);
		n = strftime(b, sizeof b, "%Y-%m-%d %H %Z %z", &lt);
		r("n=%zu out=%s isdst=%d", n, esc(b), lt.tm_isdst);
		return;
	case 2:
		setenv("TZ", "EST5EDT,M3.2.0/2,M11.1.0/2", 1); tzset();
		tm.tm_mon = 0; tm.tm_mday = 15;
		t = mktime(&tm);
		localtime_r(&t, &lt);
		n = strftime(b, sizeof b, "%Y-%m-%d %H %Z %z", &lt);
		r("n=%zu out=%s isdst=%d", n, esc(b), lt.tm_isdst);
		return;
	case 3:
		setenv("TZ", "<+03>-3", 1); tzset();
		t = 0;
		localtime_r(&t, &lt);
		n = strftime(b, sizeof b, "%Y-%m-%d %H:%M %Z %z", &lt);
		break;
	case 4:
		n = strftime(b, sizeof b, "%Od|%OB|%Oy|%OH", &tm);
		break;
	case 5:
		tm.tm_isdst = -1;
		t = mktime(&tm);
		r("isdst=%d wday=%d yday=%d tpos=%d", tm.tm_isdst, tm.tm_wday, tm.tm_yday, t > 0);
		return;
	case 6:
		tm.tm_mon = 12; tm.tm_mday = 31; tm.tm_hour = 25; tm.tm_sec = 90;
		t = mktime(&tm);
		r("y=%d m=%d d=%d H=%d M=%d S=%d", tm.tm_year, tm.tm_mon, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
		return;
	case 7: {
		struct tm a = tm, c = tm;
		time_t t1, t2;
		c.tm_mday += 3;
		setenv("TZ", "UTC0", 1); tzset();
		t1 = mktime(&a);
		t2 = mktime(&c);
		r("diff=%g", difftime(t2, t1));
		return;
	}
	case 8: {
		struct tm g;
		time_t neg = (time_t)-86401;
		gmtime_r(&neg, &g);
		r("y=%d m=%d d=%d H=%d M=%d S=%d wd=%d", g.tm_year, g.tm_mon, g.tm_mday, g.tm_hour, g.tm_min, g.tm_sec, g.tm_wday);
		return;
	}
	case 9:
		setenv("TZ", "XXX-3:30", 1); tzset();
		t = 0;
		localtime_r(&t, &lt);
		n = strftime(b, sizeof b, "%Y-%m-%d %H:%M %Z %z", &lt);
		break;
	case 10:
		tm.tm_year = 60; tm.tm_mon = 0; tm.tm_mday = 1;
		tm.tm_hour = tm.tm_min = tm.tm_sec = 0;
		(void)mktime(&tm);
		n = strftime(b, sizeof b, "%Y-%m-%d %s", &tm);
		break;
	case 11: {
		char buf[64];
		char *s = asctime_r(&tm, buf);
		r("null=%d out=%s", s == NULL, esc(buf));
		return;
	}
	case 12: {
		char buf[64];
		time_t tt = (time_t)1600000000;
		char *s = ctime_r(&tt, buf);
		r("null=%d out=%s", s == NULL, esc(buf));
		return;
	}
	case 13:
		n = strftime(b, 11, "%Y-%m-%d", &tm);
		r("exact11=%zu out=%s", n, esc(b));
		memset(b, 'Z', sizeof b);
		n = strftime(b, 10, "%Y-%m-%d", &tm);
		r(" short10=%zu first10=%s g10=%c", n, escb(b, 10), b[10]);
		return;
	default:
		r("nocase");
		return;
	}
	r("n=%zu out=%s", n, esc(b));
}

/* ---------------- C230: strptime corners 4 ---------------- */

static void
case_sptime4(int i)
{
	static const struct { const char *in, *fmt; } pt[] = {
		{ "29 Feb 2020", "%d %b %Y" },
		{ "Feb 29 2020", "%b %d %Y" },
		{ "2020/02/29", "%Y/%m/%d" },
		{ "12:34:56.789", "%H:%M:%S" },
		{ "0", "%s" },
		{ "-86400", "%s" },
		{ "1600000000", "%s" },
		{ "+0530", "%z" },
		{ "2020-W09-6", "%G-W%V-%u" },
		{ "2020 060", "%Y %j" },
		{ "5 Jan 20", "%e %b %y" },
		{ "5 Jan 69", "%e %b %y" },
		{ "05 January 2020", "%d %B %Y" },
		{ "2020-02-29xyz", "%Y-%m-%d" },
	};
	struct tm tm;
	const char *end;
	if (i >= (int)(sizeof pt / sizeof pt[0])) { r("nocase"); return; }
	memset(&tm, 0, sizeof tm);
	tm.tm_year = tm.tm_mon = tm.tm_mday = tm.tm_hour = tm.tm_min = tm.tm_sec = tm.tm_wday = tm.tm_yday = tm.tm_isdst = 999;
	tm.tm_gmtoff = 777777;
	setenv("TZ", "UTC0", 1); tzset();
	end = strptime(pt[i].in, pt[i].fmt, &tm);
	r("end=%d y=%d m=%d d=%d H=%d M=%d S=%d yd=%d gmtoff=%ld", end ? (int)(end - pt[i].in) : -1, tm.tm_year, tm.tm_mon, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, tm.tm_yday, (long)tm.tm_gmtoff);
}

/* ---------------- C230: pwd/grp corners 3 ---------------- */

static void
case_pwdgrp3(int i)
{
	struct passwd pw, *res = NULL;
	struct group gr, *gres = NULL;
	char buf[1024];
	int k, ng;
	int groups[2];
	switch (i) {
	case 0:
		k = getpwnam_r("root", &pw, buf, 1, &res);
		r("k=%d resnull=%d erange=%d", k, res == NULL, k == ERANGE);
		break;
	case 1:
		k = getpwuid_r(0, &pw, buf, 0, &res);
		r("k=%d resnull=%d", k, res == NULL);
		break;
	case 2:
		k = getgrnam_r("wheel", &gr, buf, 4, &gres);
		r("k=%d resnull=%d erange=%d", k, gres == NULL, k == ERANGE);
		break;
	case 3:
		k = getgrnam_r("wheel", &gr, buf, sizeof buf, &gres);
		r("k=%d ok=%d name=%s gid_pos=%d", k, gres != NULL, gres ? gres->gr_name : "-", gres ? gres->gr_gid >= 0 : 0);
		break;
	case 4:
		errno = 0;
		res = NULL;
		k = getpwnam_r("no-such-user-xyz-209", &pw, buf, sizeof buf, &res);
		r("k=%d resnull=%d errno=%d", k, res == NULL, errno);
		break;
	case 5: {
		struct passwd *p;
		int isroot = 0, n = 0;
		setpwent();
		while ((p = getpwent()) != NULL && n++ < 1000) {
			if (strcmp(p->pw_name, "root") == 0) isroot = 1;
		}
		endpwent();
		r("root_seen=%d", isroot);
		break;
	}
	case 6:
		ng = 1;
		groups[0] = 4242;
		k = getgrouplist("root", 0, groups, &ng);
		r("k=%d ng=%d g0=%d", k, ng, groups[0]);
		break;
	case 7:
		ng = 1;
		groups[0] = 4242;
		k = getgrouplist("no-such-user-xyz-209", 42, groups, &ng);
		r("ng=%d g0=%d", ng, groups[0]);
		break;
	case 8:
		k = getgroups(0, NULL);
		r("npos=%d", k > 0);
		break;
	case 9: {
		struct group *g = getgrnam("wheel");
		int n = 0, hasroot = 0;
		if (g && g->gr_mem) {
			int j;
			for (j = 0; g->gr_mem[j]; j++) {
				n++;
				if (strcmp(g->gr_mem[j], "root") == 0) hasroot = 1;
			}
		}
		r("wheel_ok=%d npos=%d hasroot=%d", g != NULL, n > 0, hasroot);
		break;
	}
	case 10: {
		struct passwd *p;
		int n = 0;
		setpwent();
		while ((p = getpwent()) != NULL && n++ < 1000) { }
		endpwent();
		setpwent();
		p = getpwent();
		r("first_root=%d count_pos=%d", p && strcmp(p->pw_name, "root") == 0, n > 0);
		endpwent();
		break;
	}
	case 11:
		k = getgrgid_r(0, &gr, buf, sizeof buf, &gres);
		r("k=%d ok=%d named=%d", k, gres != NULL, gres && gres->gr_name && gres->gr_name[0] != 0);
		break;
	default: r("nocase");
	}
}

/* ---------------- C230: misc string/file surface 6 ---------------- */

static void
case_misc6(int i)
{
	switch (i) {
	case 0: {
		char s1[] = "a,b,c", s2[] = "1;2;3";
		char *sv1 = NULL, *sv2 = NULL, *t1, *t2;
		t1 = strtok_r(s1, ",", &sv1);
		t2 = strtok_r(s2, ";", &sv2);
		r("%s%s", t1 ? t1 : "-", t2 ? t2 : "-");
		t1 = strtok_r(NULL, ",", &sv1);
		t2 = strtok_r(NULL, ";", &sv2);
		r(" %s%s", t1 ? t1 : "-", t2 ? t2 : "-");
		t1 = strtok_r(NULL, ",", &sv1);
		t2 = strtok_r(NULL, ";", &sv2);
		r(" %s%s", t1 ? t1 : "-", t2 ? t2 : "-");
		return;
	}
	case 1: {
		char s[] = "x";
		char *sv = NULL, *t;
		t = strtok_r(s, ",", &sv);
		r("first=%s", t ? t : "-");
		t = strtok_r(NULL, ",", &sv);
		r(" next_null=%d", t == NULL);
		t = strtok_r(NULL, ",", &sv);
		r(" again_null=%d", t == NULL);
		return;
	}
	case 2: {
		char s[] = "a::b:";
		char *p = s, *t;
		t = strsep(&p, ":");
		r("%s|%s|", t ? t : "-", p ? p : "-null");
		t = strsep(&p, ":");
		r("%s|pnull=%d|", t && t[0] == 0 ? "empty" : "-", p == NULL);
		return;
	}
	case 3: {
		char pathbuf[64];
		static char base[PATH_MAX];
		strcpy(pathbuf, "/a/b/c.txt");
		r("base=%s", basename_r(pathbuf, base) ? base : "-");
		strcpy(pathbuf, "/a/b/c.txt");
		r(" dir=%s", dirname_r(pathbuf, base) ? base : "-");
		return;
	}
	case 4:
		r("root_base=%s root_dir=%s", basename("/"), dirname("/"));
		return;
	case 5: {
		char dst[16];
		void *p;
		memset(dst, 0, sizeof dst);
		p = memccpy(dst, "abXcd", 'X', sizeof dst);
		r("found_off=%ld dst=%s", p ? (long)((char *)p - dst) : -1L, esc(dst));
		p = memccpy(dst, "ab", 'X', sizeof dst);
		r(" notfound=%d", p == NULL);
		return;
	}
	case 6:
		r("dup3=%s dup0_len=%zu", strndup("hello", 3), strlen(strndup("hi", 0)));
		return;
	case 7: {
		char dst[8];
		size_t n;
		strcpy(dst, "abc");
		n = strlcat(dst, "defgh", sizeof dst);
		r("n=%zu dst=%s", n, esc(dst));
		return;
	}
	case 8:
		setprogname("c230probe");
		r("prog=%s", getprogname());
		return;
	case 9:
		r("eq=%d lt=%d gt=%d", strcasecmp("AbC", "aBc") == 0, strcasecmp("abc", "abd") < 0, strcasecmp("abd", "abc") > 0);
		return;
	case 10:
		r("pre3=%d full=%d", strncasecmp("abcx", "abcY", 3) == 0, strncasecmp("abcx", "abcY", 4) != 0);
		return;
	case 11: {
		const char *hay = "hello World hello";
		char *p = strcasestr(hay, "WORLD");
		r("off=%ld", p ? (long)(p - hay) : -1L);
		return;
	}
	case 12: {
		const char *s = "abc";
		r("empty_off=%ld end_off=%ld", (long)(strstr(s, "") - s), (long)(strchr(s, 0) - s));
		return;
	}
	case 13: {
		const char *s = "aab1";
		r("pbrk_off=%ld idx=%ld ridx=%ld", (long)(strpbrk(s, "1") - s), (long)(index(s, 'b') - s), (long)(rindex(s, 'b') - s));
		return;
	}
	case 14: {
		const char *s = "xxhaystackhay";
		const char *p = memmem(s, 13, "hay", 3);
		r("off=%ld missing=%d", p ? (long)(p - s) : -1L, memmem(s, 13, "zz", 2) == NULL);
		return;
	}
	case 15: {
		char p1[32] = "file.txt", p2[32] = "file.txt";
		r("basename_rel=%s dirname_rel=%s", basename(p1), dirname(p2));
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: sort corners 5 ---------------- */

static int c230_sort_desc;
static int
c230_cmp_int_dir(const void *a, const void *b)
{
	int ka = *(const int *)a, kb = *(const int *)b;
	int d = (ka > kb) - (ka < kb);
	return c230_sort_desc ? -d : d;
}

static int
c230_cmp_str_dir(const void *a, const void *b)
{
	const char *sa = *(char *const *)a;
	const char *sb = *(char *const *)b;
	return c230_sort_desc ? strcmp(sb, sa) : strcmp(sa, sb);
}

static void
case_sort5(int i)
{
	int a[8], j;
	switch (i) {
	case 0: {
		struct c198_kv kv[5] = {{2,'a'},{1,'b'},{2,'c'},{1,'d'},{3,'e'}};
		heapsort(kv, 5, sizeof kv[0], c198_cmp_key);
		for (j = 0; j < 5; j++) r("%c", kv[j].tag);
		return;
	}
	case 1:
		a[0]=3;a[1]=1;a[2]=2;
		c230_sort_desc = 1;
		mergesort(a, 3, sizeof a[0], c230_cmp_int_dir);
		for (j = 0; j < 3; j++) r("%d ", a[j]);
		return;
	case 2:
		a[0]=42;
		qsort(NULL, 0, sizeof a[0], c198_cmp_int);
		r("survived=%d val=%d", 1, a[0]);
		return;
	case 3: {
		char *arr[3];
		char s0[3] = {(char)0xff, 1, 0}, s1[3] = {'a', (char)0x80, 0}, s2[3] = {'b', 0, 0};
		arr[0]=s0; arr[1]=s1; arr[2]=s2;
		radixsort((const unsigned char **)arr, 3, NULL, 0);
		r("f0=%d f1=%d f2=%d", (unsigned char)arr[0][0], (unsigned char)arr[1][0], (unsigned char)arr[2][0]);
		return;
	}
	case 4: {
		char *arr[3];
		char s0[3] = {(char)0xff, 1, 0}, s1[3] = {'a', (char)0x80, 0}, s2[3] = {'b', 0, 0};
		arr[0]=s0; arr[1]=s1; arr[2]=s2;
		sradixsort((const unsigned char **)arr, 3, NULL, 0);
		r("f0=%d f1=%d f2=%d", (unsigned char)arr[0][0], (unsigned char)arr[1][0], (unsigned char)arr[2][0]);
		return;
	}
	case 5:
		a[0]=1;a[1]=2;a[2]=3;
		r("missing_null=%d high_null=%d", bsearch(&(int){9}, a, 3, sizeof a[0], c198_cmp_int) == NULL, bsearch(&(int){99}, a, 3, sizeof a[0], c198_cmp_int) == NULL);
		return;
	case 6:
		a[0]=1;a[1]=2;a[2]=3;a[3]=4;
		c230_sort_desc = 1;
		mergesort(a, 4, sizeof a[0], c230_cmp_int_dir);
		for (j = 0; j < 4; j++) r("%d ", a[j]);
		return;
	case 7:
		a[0]=7;
		heapsort(a, 1, sizeof a[0], c198_cmp_int);
		r("one=%d", a[0]);
		return;
	case 8: {
		char *arr[2] = {"b", "a"};
		radixsort((const unsigned char **)arr, 0, NULL, 0);
		r("zero_unchanged=%d%d", arr[0][0] == 'b', arr[1][0] == 'a');
		return;
	}
	case 9:
		a[0]=1;a[1]=2;a[2]=3;a[3]=4;a[4]=5;
		heapsort(a, 5, sizeof a[0], c198_cmp_int);
		for (j = 0; j < 5; j++) r("%d ", a[j]);
		return;
	case 10: {
		char *arr[3] = {"pear", "fig", "apple"};
		c230_sort_desc = 1;
		mergesort(arr, 3, sizeof arr[0], c230_cmp_str_dir);
		for (j = 0; j < 3; j++) r("%s ", arr[j]);
		return;
	}
	case 11:
		r("empty_null=%d", bsearch(&(int){1}, a, 0, sizeof a[0], c198_cmp_int) == NULL);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: dbm corners 4 ---------------- */

static void
case_dbm4(int i)
{
	char path[PATH_MAX];
	DBM *db = NULL;
	datum key, val, got;
	int k;
	snprintf(path, sizeof path, "%s/d4-%d", c183_wd, i);
	switch (i) {
	case 0:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); break; }
		key.dptr="k"; key.dsize=1; val.dptr="v1"; val.dsize=2;
		dbm_store(db, key, val, DBM_INSERT);
		val.dptr="v222"; val.dsize=4;
		k = dbm_store(db, key, val, DBM_INSERT);
		got = dbm_fetch(db, key);
		r("reinsert=%d dsize=%d err=%d", k, got.dsize, dbm_error(db));
		break;
	case 1:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr="k"; key.dsize=1; val.dptr="v1"; val.dsize=2;
		dbm_store(db, key, val, DBM_INSERT);
		dbm_delete(db, key);
		val.dptr="new"; val.dsize=3;
		k = dbm_store(db, key, val, DBM_INSERT);
		got = dbm_fetch(db, key);
		r("store=%d dsize=%d first=%c", k, got.dsize, got.dptr && got.dsize ? got.dptr[0] : '?');
		break;
	case 2:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr="k"; key.dsize=1; val.dptr="v"; val.dsize=1;
		dbm_store(db, key, val, DBM_INSERT);
		key.dsize=0;
		got = dbm_fetch(db, key);
		r("emptykey_null=%d dsize=%d", got.dptr == NULL, got.dsize);
		break;
	case 3: {
		int cnt = 0;
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr="a"; key.dsize=1; val.dptr="1"; val.dsize=1; dbm_store(db, key, val, DBM_INSERT);
		key.dptr="b"; key.dsize=1; dbm_store(db, key, val, DBM_INSERT);
		key.dptr="c"; key.dsize=1; dbm_store(db, key, val, DBM_INSERT);
		key.dptr="b"; key.dsize=1; dbm_delete(db, key);
		for (got = dbm_firstkey(db); got.dptr; got = dbm_nextkey(db)) cnt++;
		r("cnt=%d", cnt);
		break;
	}
	case 4:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr="k"; key.dsize=1;
		{ static const char bv[5] = {'a',0,'b',0,'c'}; val.dptr=(char *)bv; val.dsize=5; }
		k = dbm_store(db, key, val, DBM_INSERT);
		got = dbm_fetch(db, key);
		r("store=%d dsize=%d", k, got.dsize);
		hexshow("val", got.dptr, got.dsize > 0 ? got.dsize : 0);
		break;
	case 5: {
		static const char hb[3] = {(char)0xff, 0x01, (char)0x80};
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr=(char *)hb; key.dsize=3; val.dptr="hv"; val.dsize=2;
		k = dbm_store(db, key, val, DBM_INSERT);
		got = dbm_fetch(db, key);
		r("store=%d dsize=%d", k, got.dsize);
		break;
	}
	case 6:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr="nope"; key.dsize=4;
		got = dbm_fetch(db, key);
		r("missing_err=%d", dbm_error(db) != 0);
		dbm_clearerr(db);
		r(" cleared=%d", dbm_error(db) == 0);
		(void)got;
		break;
	case 7:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr="k"; key.dsize=1; val.dptr="persist"; val.dsize=7;
		dbm_store(db, key, val, DBM_INSERT);
		dbm_close(db); db = NULL;
		db = dbm_open(path, O_RDWR, 0);
		got = db ? dbm_fetch(db, key) : (datum){NULL, 0};
		r("dsize=%d first=%c", got.dsize, got.dptr && got.dsize ? got.dptr[0] : '?');
		break;
	case 8: {
		char path2[PATH_MAX];
		DBM *db2;
		snprintf(path2, sizeof path2, "%s/d4b-%d", c183_wd, i);
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		db2 = dbm_open(path2, O_RDWR | O_CREAT, 0644);
		key.dptr="same"; key.dsize=4; val.dptr="one"; val.dsize=3;
		dbm_store(db, key, val, DBM_INSERT);
		val.dptr="two"; val.dsize=3;
		dbm_store(db2, key, val, DBM_INSERT);
		{ datum g1 = dbm_fetch(db, key), g2 = dbm_fetch(db2, key);
		  r("one=%d two=%d", g1.dsize == 3 && g1.dptr && g1.dptr[0] == 'o', g2.dsize == 3 && g2.dptr && g2.dptr[0] == 't'); }
		dbm_close(db2);
		break;
	}
	case 9: {
		static char keys[3][4];
		int cnt = 0;
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr="zz"; key.dsize=2; val.dptr="1"; val.dsize=1; dbm_store(db, key, val, DBM_INSERT);
		key.dptr="aa"; key.dsize=2; dbm_store(db, key, val, DBM_INSERT);
		key.dptr="mm"; key.dsize=2; dbm_store(db, key, val, DBM_INSERT);
		for (got = dbm_firstkey(db); got.dptr && cnt < 3; got = dbm_nextkey(db)) {
			memcpy(keys[cnt], got.dptr, got.dsize < 3 ? got.dsize : 3);
			keys[cnt][got.dsize < 3 ? got.dsize : 3] = 0;
			cnt++;
		}
		{ char *arr[3] = {keys[0], keys[1], keys[2]}; int j;
		  qsort(arr, 3, sizeof arr[0], c198_cmp_str);
		  r("n=%d", cnt);
		  for (j = 0; j < 3; j++) r(" %s", arr[j]); }
		break;
	}
	case 10:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr="k"; key.dsize=1; val.dptr="x"; val.dsize=0;
		k = dbm_store(db, key, val, DBM_INSERT);
		got = dbm_fetch(db, key);
		r("store=%d dsize=%d nonnull=%d", k, got.dsize, got.dptr != NULL);
		break;
	case 11: {
		char child[PATH_MAX];
		FILE *tf = fopen(path, "w");
		if (tf) fclose(tf);
		snprintf(child, sizeof child, "%s/sub", path);
		db = dbm_open(child, O_RDWR | O_CREAT, 0644);
		r("under_file_open=%d errno=%d", db != NULL, errno);
		if (db) dbm_close(db);
		break;
	}
	case 12: {
		static char big[4096];
		int j, sum = 0;
		for (j = 0; j < (int)sizeof big; j++) big[j] = (char)(j & 0xff);
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr="big"; key.dsize=3; val.dptr=big; val.dsize=sizeof big;
		k = dbm_store(db, key, val, DBM_INSERT);
		got = dbm_fetch(db, key);
		if (got.dptr) for (j = 0; j < got.dsize; j++) sum += (unsigned char)got.dptr[j];
		r("store=%d dsize=%d sum=%d", k, got.dsize, sum);
		break;
	}
	default: r("nocase");
	}
	if (db) dbm_close(db);
}

/* ---------------- C230: fts corners 4 ---------------- */

static int
c230_fts_cmp(const FTSENT **a, const FTSENT **b)
{
	return strcmp((*b)->fts_name, (*a)->fts_name);
}

static void
case_fts4(int i)
{
	FTS *ft;
	FTSENT *e;
	char *argv[3];
	int cnt;
	if (!mkcase()) { r("mkcase failed"); return; }
	mkdir("t", 0755); touch("t/aa"); touch("t/bb"); touch("t/cc");
	mkdir("t/sub", 0755); touch("t/sub/dd");
	symlink("sub", "t/slink");
	argv[1] = NULL;
	argv[2] = NULL;
	switch (i) {
	case 0:
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, c230_fts_cmp);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0;
		while ((e = fts_read(ft)) != NULL && cnt++ < 20) r("%s ", e->fts_name);
		r("n=%d", cnt);
		fts_close(ft);
		break;
	case 1:
		argv[0] = "t"; ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0;
		while ((e = fts_read(ft)) != NULL) {
			cnt++;
			if (strcmp(e->fts_name, "aa") == 0) fts_set(ft, e, FTS_SKIP);
		}
		r("n=%d", cnt); fts_close(ft); break;
	case 2:
		argv[0] = "t"; ft = fts_open(argv, FTS_PHYSICAL | FTS_NOCHDIR | FTS_SEEDOT, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; while ((e = fts_read(ft)) != NULL) cnt++;
		r("n=%d", cnt); fts_close(ft); break;
	case 3:
		argv[0] = "t/aa"; argv[1] = "t/sub";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; while ((e = fts_read(ft)) != NULL) cnt++;
		r("n=%d", cnt); fts_close(ft); break;
	case 4:
		argv[0] = "t/slink"; ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		e = fts_read(ft);
		r("phys_info=%d", e ? e->fts_info : -1);
		e = fts_read(ft);
		r(" next_null=%d", e == NULL);
		fts_close(ft); break;
	case 5:
		argv[0] = "t/slink"; ft = fts_open(argv, FTS_LOGICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; while ((e = fts_read(ft)) != NULL && cnt < 20) cnt++;
		r("n=%d", cnt); fts_close(ft); break;
	case 6:
		argv[0] = "t/aa"; ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		while ((e = fts_read(ft)) != NULL) { }
		e = fts_read(ft);
		r("again_null=%d", e == NULL);
		fts_close(ft); break;
	case 7:
		argv[0] = "t"; ft = fts_open(argv, FTS_PHYSICAL | FTS_XDEV, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; while ((e = fts_read(ft)) != NULL) cnt++;
		r("n=%d", cnt); fts_close(ft); break;
	default: r("nocase");
	}
}

/* ---------------- C230: getdate corners 3 ---------------- */

static void
case_getdate3(int i)
{
	char path[PATH_MAX];
	struct tm *tm;
	FILE *f;
	const char *input = "2020-01-01";
	const char *tmpl = "%Y-%m-%d";
	snprintf(path, sizeof path, "%s/gd3-%d", c183_wd, i);
	switch (i) {
	case 0: tmpl = "%Y-%m-%d %H:%M %z"; input = "2020-01-01 12:00 +0530"; break;
	case 1: tmpl = "%s"; input = "-86400"; break;
	case 2: tmpl = "%Y %j"; input = "2020 060"; break;
	case 3: tmpl = "%B %d %Y"; input = "February 29 2020"; break;
	case 4: tmpl = "%a %Y-%m-%d"; input = "Mon 2020-01-01"; break;
	case 5: tmpl = "%I %p"; input = "12 am"; break;
	case 6: tmpl = "%H:%M"; input = "24:00"; break;
	case 7: tmpl = "# comment\n%Y-%m-%d"; input = "2021-06-15"; break;
	case 8: tmpl = "%Y-%m-%d\n%d/%m/%Y"; input = "15/06/2021"; break;
	default: r("nocase"); return;
	}
	f = fopen(path, "w");
	fputs(tmpl, f); fputc('\n', f); fclose(f);
	setenv("DATEMSK", path, 1);
	setenv("TZ", "UTC0", 1); tzset();
	getdate_err = 0;
	tm = getdate(input);
	if (!tm) { r("null err=%d", getdate_err); return; }
	if (i == 5) { r("H=%d", tm->tm_hour); return; }
	if (i == 6) { r("H=%d M=%d", tm->tm_hour, tm->tm_min); return; }
	if (i == 2 || i == 3 || i == 4 || i == 7 || i == 8) { r("y=%d m=%d d=%d wd=%d yd=%d", tm->tm_year, tm->tm_mon, tm->tm_mday, tm->tm_wday, tm->tm_yday); return; }
	if (i == 0) { r("y=%d m=%d d=%d H=%d M=%d wd=%d yd=%d gmtoff=%ld", tm->tm_year, tm->tm_mon, tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_wday, tm->tm_yday, (long)tm->tm_gmtoff); return; }
	r("y=%d m=%d d=%d H=%d M=%d S=%d wd=%d yd=%d gmtoff=%ld", tm->tm_year, tm->tm_mon, tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec, tm->tm_wday, tm->tm_yday, (long)tm->tm_gmtoff);
}

/* ---------------- C230: termios corners 3 ---------------- */

static void
case_tio3(int i)
{
	struct termios tio, tio2;
	struct winsize ws;
	int m, s, k;
	if (openpty(&m, &s, NULL, NULL, NULL) != 0) { r("openpty=-1 errno=%d", errno); return; }
	memset(&tio, 0, sizeof tio); memset(&tio2, 0, sizeof tio2);
	memset(&ws, 0, sizeof ws);
	switch (i) {
	case 0: {
		int pfd[2];
		if (pipe(pfd) != 0) { r("pipe=-1"); break; }
		r("m=%d s=%d pipe=%d bad=%d", isatty(m), isatty(s), isatty(pfd[0]), isatty(-1));
		close(pfd[0]); close(pfd[1]);
		break;
	}
	case 1: {
		const char *nm = ttyname(s);
		r("nonnull=%d pfx=%d", nm != NULL, nm && strncmp(nm, "/dev/", 5) == 0);
		break;
	}
	case 2:
		tcgetattr(s, &tio);
		k = cfsetispeed(&tio, B9600);
		k += cfsetospeed(&tio, B19200);
		r("k=%d is=%d os=%d", k, cfgetispeed(&tio) == B9600, cfgetospeed(&tio) == B19200);
		break;
	case 3:
		r("tcdrain=%d", tcdrain(s));
		break;
	case 4:
		tcgetattr(s, &tio);
		tio.c_lflag &= ~ECHO;
		k = tcsetattr(s, TCSAFLUSH, &tio);
		tcgetattr(s, &tio2);
		r("k=%d echo=%d", k, (tio2.c_lflag & ECHO) != 0);
		break;
	case 5:
		tcgetattr(s, &tio);
		cfsetispeed(&tio, B57600);
		r("eq57600=%d raw=%lu", cfgetispeed(&tio) == B57600, (unsigned long)cfgetispeed(&tio));
		break;
	case 6:
		ws.ws_row = 24; ws.ws_col = 80;
		k = ioctl(s, TIOCSWINSZ, &ws);
		memset(&ws, 0, sizeof ws);
		k += ioctl(s, TIOCGWINSZ, &ws);
		r("k=%d row=%d col=%d", k, ws.ws_row, ws.ws_col);
		break;
	case 7:
		r("flush=%d", tcflush(s, TCIOFLUSH));
		break;
	case 8:
		tcgetattr(s, &tio);
		cfmakeraw(&tio);
		r("vmin=%d vtime=%d icanon=%d echo=%d isig=%d", (int)tio.c_cc[VMIN], (int)tio.c_cc[VTIME], (tio.c_lflag & ICANON) != 0, (tio.c_lflag & ECHO) != 0, (tio.c_lflag & ISIG) != 0);
		break;
	default: r("nocase");
	}
	close(m); close(s);
}

/* ---------------- C230: syslog corners 4 ---------------- */

static void
case_syslog4(int i)
{
	int k, k2;
	switch (i) {
	case 0:
		setlogmask(LOG_MASK(LOG_ERR));
		closelog();
		k = setlogmask(0);
		r("prev_eq=%d", k == LOG_MASK(LOG_ERR));
		k2 = setlogmask(0);
		r(" again_eq=%d", k2 == 0);
		break;
	case 1:
		openlog("C230", 0, LOG_LOCAL3);
		k = setlogmask(LOG_MASK(LOG_CRIT));
		r("prev_nonzero=%d", k != 0);
		closelog();
		break;
	case 2:
		k = setlogmask(0);
		k2 = setlogmask(LOG_UPTO(LOG_INFO));
		r("prev0=%d", k2 == 0);
		r(" cur_eq=%d", setlogmask(0) == LOG_UPTO(LOG_INFO));
		(void)k;
		break;
	case 3:
		r("recon=%d", LOG_FAC(LOG_MAKEPRI(LOG_LOCAL2, LOG_NOTICE)) == LOG_LOCAL2 && LOG_PRI(LOG_MAKEPRI(LOG_LOCAL2, LOG_NOTICE)) == LOG_NOTICE);
		break;
	case 4:
		closelog();
		closelog();
		k = setlogmask(LOG_MASK(LOG_WARNING));
		r("after_double_close=%#x", (unsigned)k);
		break;
	case 5:
		openlog(NULL, LOG_PID, LOG_USER);
		k = setlogmask(LOG_MASK(LOG_ERR));
		r("prev=%#x", (unsigned)k);
		closelog();
		break;
	default: r("nocase");
	}
}


/* ---------------- C230: stdio corners 7 ---------------- */

static void
case_stdio7(int i)
{
	char b[128], path[PATH_MAX];
	char *line = NULL;
	size_t cap = 0, n;
	FILE *f;
	int k, k2, fd;
	fpos_t pos;
	memset(b, 0, sizeof b);
	snprintf(path, sizeof path, "%s/st7-%d", c183_wd, i);
	switch (i) {
	case 0:
		f = tmpfile();
		fputs("a;b;\nrest", f);
		rewind(f);
		k = (int)getdelim(&line, &cap, ';', f);
		k2 = (int)getdelim(&line, &cap, ';', f);
		r("k1=%d k2=%d cap_ge=%d", k, k2, cap >= 5);
		hexshow("line", line, k2 > 0 ? (size_t)k2 : 0);
		k = (int)getdelim(&line, &cap, ';', f);
		r(" k3=%d", k);
		hexshow("line3", line, k > 0 ? (size_t)k : 0);
		free(line);
		fclose(f);
		break;
	case 1:
		f = tmpfile();
		fputs("one\nlonger-second-line\nx\n", f);
		rewind(f);
		k = (int)getline(&line, &cap, f);
		k2 = (int)getline(&line, &cap, f);
		r("k1=%d k2=%d cap=%d line2=%s", k, k2, (int)cap, esc(line));
		free(line);
		line = NULL; cap = 0;
		k = (int)getline(&line, &cap, f);
		r(" k3=%d line3=%s eof_next=%d", k, esc(line), (int)getline(&line, &cap, f));
		free(line);
		fclose(f);
		break;
	case 2:
		f = tmpfile();
		fputs("abc", f);
		rewind(f);
		k = fgets(b, 1, f) != NULL;
		r("size1_ret=%d b0=%d tell=%d", k, b[0], (int)ftell(f));
		k = fgets(b, 2, f) != NULL;
		r(" size2_ret=%d b=%s tell=%d", k, esc(b), (int)ftell(f));
		fclose(f);
		break;
	case 3:
		f = fopen(".", "r");
		if (!f) { r("open=null errno=%d", errno); break; }
		errno = 0;
		n = fread(b, 1, 4, f);
		r("n=%zu err=%d eof=%d errno=%d", n, ferror(f) != 0, feof(f) != 0, errno);
		clearerr(f);
		r(" cleared_err=%d", ferror(f) != 0);
		k = (int)fread(b, 1, 4, f);
		r(" again=%d err=%d", k, ferror(f) != 0);
		fclose(f);
		break;
	case 4:
		f = tmpfile();
		fputs("ab", f);
		rewind(f);
		n = fread(b, 1, 2, f);
		r("n=%zu eof_before_extra=%d", n, feof(f) != 0);
		k = fgetc(f);
		r(" extra=%d eof_after=%d err=%d", k, feof(f) != 0, ferror(f) != 0);
		fclose(f);
		break;
	case 5:
		f = tmpfile();
		fputs("abc", f);
		r("getpos=%d", fgetpos(f, &pos) == 0);
		fputs("def", f);
		r(" setpos=%d", fsetpos(f, &pos) == 0);
		n = fread(b, 1, 3, f);
		r(" n=%zu", n);
		hexshow("buf", b, n);
		fclose(f);
		break;
	case 6:
		f = fopen(".", "r");
		if (!f) { r("open=null errno=%d", errno); break; }
		n = fread(b, 1, 4, f);
		k = ferror(f) != 0;
		rewind(f);
		r("n=%zu err_before=%d err_after=%d tell=%d", n, k, ferror(f) != 0, (int)ftell(f));
		fclose(f);
		break;
	case 7:
		f = tmpfile();
		fputs("ab", f);
		k = fseek(f, 2, SEEK_END);
		k2 = fputc('x', f);
		fflush(f);
		r("seek=%d put=%d", k, k2);
		rewind(f);
		n = fread(b, 1, 5, f);
		r(" n=%zu", n);
		hexshow("buf", b, n);
		fclose(f);
		break;
	case 8: {
		FILE *fr;
		fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0644);
		if (fd < 0) { r("fd=-1 errno=%d", errno); break; }
		f = fdopen(fd, "w+");
		if (!f) { r("open=null errno=%d", errno); break; }
		fputs("old", f);
		fflush(f);
		f = freopen(path, "w", f);
		r("freopen_null=%d", f == NULL);
		if (f) {
			fputs("new", f);
			fclose(f);
			fr = fopen(path, "r");
			n = fr ? fread(b, 1, sizeof b - 1, fr) : 0;
			b[n] = 0;
			r(" content=%s n=%zu", esc(b), n);
			if (fr) fclose(fr);
		}
		break;
	}
	case 9:
		f = tmpfile();
		fputs("abcde", f);
		rewind(f);
		n = fread(b, 2, 2, f);
		k = fgetc(f);
		r("items=%zu next=%d tell=%d", n, k, (int)ftell(f));
		hexshow("buf", b, 4);
		fclose(f);
		break;
	case 10:
		f = tmpfile();
		fputs("ab", f);
		fflush(f);
		fclose(f);
		f = fopen(path, "w");
		fputs("ab", f);
		fclose(f);
		f = fopen(path, "a");
		if (!f) { r("open=null errno=%d", errno); break; }
		fseek(f, 0, SEEK_SET);
		k = fputc('x', f);
		fclose(f);
		f = fopen(path, "r");
		n = fread(b, 1, sizeof b - 1, f);
		b[n] = 0;
		r("put=%d content=%s n=%zu", k, esc(b), n);
		fclose(f);
		break;
	case 11:
		f = tmpfile();
		k = fputc(256 + 'Q', f);
		fflush(f);
		rewind(f);
		r("put=%d back=%d", k, fgetc(f));
		fclose(f);
		break;
	case 12:
		f = tmpfile();
		fputs("abc", f);
		rewind(f);
		k = fgetc(f);
		k2 = ungetc('Z', f);
		k = fseek(f, 0, SEEK_SET);
		r("un=%d seek=%d next=%d", k2, k, fgetc(f));
		fclose(f);
		break;
	case 13:
		f = tmpfile();
		fputs("ab\ncd", f);
		rewind(f);
		k = fgets(b, 4, f) != NULL;
		r("r1=%d b1=%s tell=%d", k, esc(b), (int)ftell(f));
		k = fgets(b, 4, f) != NULL;
		r(" r2=%d b2=%s", k, esc(b));
		fclose(f);
		break;
	case 14:
		fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0644);
		if (fd < 0) { r("fd=-1 errno=%d", errno); break; }
		write(fd, "hi", 2);
		lseek(fd, 0, SEEK_SET);
		f = fdopen(fd, "w");
		r("fdopen_w_nonnull=%d", f != NULL);
		if (f) {
			errno = 0;
			k = fputc('x', f);
			k2 = fflush(f);
			r(" put=%d flush=%d errno=%d err=%d", k, k2, errno, ferror(f) != 0);
			fclose(f);
		} else {
			close(fd);
		}
		break;
	case 15:
		f = tmpfile();
		k = fputs("data", f);
		{
			struct stat st;
			k2 = fstat(fileno(f), &st);
			r("puts=%d fstat=%d isreg=%d nlink0=%d size=%lld", k, k2,
			    S_ISREG(st.st_mode), st.st_nlink == 0, (long long)st.st_size);
		}
		fclose(f);
		break;
	default: r("nocase");
	}
}

/* ---------------- C230: printf corners 6 ---------------- */

static void
case_pf6(int i)
{
	char b[1024];
	int n, d = 0;
	memset(b, 0, sizeof b);
	switch (i) {
	case 0: n = snprintf(b, sizeof b, "%.50f|%.30e", 0.1, 1.0/3.0); break;
	case 1: n = snprintf(b, sizeof b, "%.17g|%.17g|%.17g", 1.1, 123456789.123456789, 2.0/3.0); break;
	case 2: n = snprintf(b, sizeof b, "%f|%g|%e|%a", -0.0, -0.0, -0.0, -0.0); break;
	case 3:
		memset(b, 'Z', sizeof b);
		n = snprintf(b, 10, "%200d", 1);
		r("n=%d b9=%d guard=%d last_in=%d", n, b[9], b[10], b[8]);
		return;
	case 4: n = snprintf(b, sizeof b, "%*s|%-*s|", -8, "hi", -8, "hi"); break;
	case 5: n = snprintf(b, sizeof b, "[%10.0s][%.0s][%s]", "hello", "hello", ""); break;
	case 6: n = snprintf(b, sizeof b, "%c|%c|%c", 321, 0x141, -1); r("n=%d", n); hexshow("buf", b, 3); return;
	case 7: n = snprintf(b, sizeof b, "%.2f|%.2f|%.2f|%.2f", 2.675, 1.005, 0.125, 0.375); break;
	case 8: n = snprintf(b, sizeof b, "%e|%e|%.0e|%.0e", 1e100, 1e-100, 999.9, 9.99); break;
	case 9: n = snprintf(b, sizeof b, "%a|%.3a|%a", 1e-320, ldexp(1.0, -1074) * 3, ldexp(1.0, -1022)); break;
	case 10: n = snprintf(b, sizeof b, "%08.2f|%+f|% f", -0.0, -0.0, 0.0); break;
	case 11:
		n = snprintf(NULL, 0, "%d|%s|%f", 42, "hi", 1.5);
		r("null0_n=%d", n);
		return;
	case 12:
		memset(b, 'Z', sizeof b);
		n = snprintf(b, 1, "hello");
		r("n=%d b0=%d guard=%d", n, b[0], b[1]);
		return;
	case 13: n = snprintf(b, sizeof b, "%hhd|%hu|%hd|%hhu", 128, 65536, -32768, 257); break;
	case 14: n = snprintf(b, sizeof b, "%20ju|%-20.10zu|", (uintmax_t)42, (size_t)42); break;
	case 15: n = snprintf(b, sizeof b, "%.2ls|%8ls|%-8.2ls|", L"h\xe9llo", L"h\xe9", L"h\xe9llo"); break;
	default: r("nocase"); return;
	}
	r("n=%d out=%s", n, esc(b));
}

/* ---------------- C230: scanf corners 7 ---------------- */

static void
case_sc7(int i)
{
	char s[64], s2[64];
	int d = -99, d2 = -99, n = -1, ret;
	double f = -99;
	float fl = -99;
	void *p = (void *)1;
	wchar_t ws[16];
	memset(s, 'Q', sizeof s); s[sizeof s - 1] = 0;
	memset(s2, 0, sizeof s2);
	memset(ws, 0, sizeof ws);
	switch (i) {
	case 0: ret = sscanf("-12", "%2d%d", &d, &d2); r("ret=%d d=%d d2=%d", ret, d, d2); return;
	case 1: ret = sscanf("0x", "%x", (unsigned *)&d); r("ret=%d d=%d", ret, d); return;
	case 2: ret = sscanf("0z", "%i%c", &d, s); r("ret=%d d=%d c=%c", ret, d, s[0]); return;
	case 3: ret = sscanf("99999999999999999999", "%d", &d); r("ret=%d d=%d", ret, d); return;
	case 4: errno = 0; ret = sscanf("1e400", "%lf", &f); r("ret=%d inf=%d pos=%d errno=%d", ret, isinf(f) != 0, f > 0, errno); return;
	case 5: errno = 0; ret = sscanf("1e-400", "%lf", &f); r("ret=%d zero=%d errno=%d", ret, f == 0.0, errno); return;
	case 6: ret = sscanf("abcdef", "%3c", s); r("ret=%d", ret); hexshow("s", s, 4); return;
	case 7: ret = sscanf("9abc", "%[a-z]", s); r("ret=%d s0=%c", ret, s[0]); return;
	case 8:
		ret = sscanf("aX", "a%%", &d);
		r("mismatch_ret=%d", ret);
		ret = sscanf("a%", "a%%", &d);
		r(" match_ret=%d", ret);
		return;
	case 9: ret = sscanf("  ab cd", "%2s%s", s, s2); break;
	case 10:
		if (setlocale(LC_CTYPE, "en_US.UTF-8") == NULL) { r("SKIP no en_US.UTF-8"); return; }
		ret = sscanf("h\xc3\xa9llo", "%ls", ws);
		r("ret=%d ws0=%lx ws1=%lx ws2=%lx", ret, (unsigned long)ws[0], (unsigned long)ws[1], (unsigned long)ws[2]);
		return;
	case 11: ret = sscanf("(nil)", "%p", &p); r("ret=%d pnull=%d", ret, p == NULL); return;
	case 12: ret = sscanf("42x", "%*d%n", &n); r("ret=%d n=%d", ret, n); return;
	case 13:
		ret = sscanf("0x1.8p1", "%f", &fl);
		r("hexf_ret=%d fl_eq3=%d", ret, fl == 3.0f);
		ret = sscanf("1.5e", "%lf", &f);
		r(" ince_ret=%d f=%g", ret, f);
		return;
	default: r("nocase"); return;
	}
	r("ret=%d d=%d d2=%d n=%d f=%g s=%s s2=%s", ret, d, d2, n, f, esc(s), esc(s2));
}

/* ---------------- C230: multibyte corners 6 ---------------- */

static void
case_mb6(int i)
{
	mbstate_t st;
	wchar_t ws[16], wc = 0;
	char buf[32];
	const char *sp;
	const wchar_t *wsp;
	size_t k;
	FILE *f;
	if (setlocale(LC_CTYPE, "en_US.UTF-8") == NULL) {
		r("SKIP no en_US.UTF-8");
		return;
	}
	memset(&st, 0, sizeof st);
	memset(buf, 0, sizeof buf);
	memset(ws, 0, sizeof ws);
	switch (i) {
	case 0:
		k = mbrtowc(&wc, "\xf0\x9f\x98\x80", 4, &st);
		r("k=%zu wc=%lx init=%d", k, (unsigned long)wc, mbsinit(&st));
		return;
	case 1:
		errno = 0;
		k = mbrtowc(&wc, "\xc3\x28", 2, &st);
		r("neg1=%d errno=%d init_after=%d", (ssize_t)k == -1, errno, mbsinit(&st));
		k = mbrtowc(&wc, "a", 1, &st);
		r(" next=%zu wc=%lx", k, (unsigned long)wc);
		return;
	case 2:
		k = wcrtomb(buf, 0x1F600, &st);
		r("k=%zu", k);
		hexshow("buf", buf, k == (size_t)-1 ? 0 : k);
		return;
	case 3:
		k = mbrtowc(&wc, "\xe2", 1, &st);
		r("p1=%d init=%d", (ssize_t)k == -2, mbsinit(&st) == 0);
		k = mbrtowc(&wc, "\x82", 1, &st);
		r(" p2=%d", (ssize_t)k == -2);
		k = mbrtowc(&wc, "\xac", 1, &st);
		r(" p3=%zu wc=%lx init=%d", k, (unsigned long)wc, mbsinit(&st));
		return;
	case 4: {
		static const wchar_t wsrc[3] = { L'\xe9', L'\u20ac', 0 };
		const wchar_t *wpp = wsrc;
		errno = 0;
		memset(buf, 'Q', sizeof buf);
		k = wcsrtombs(buf, &wpp, 2, &st);
		r("neg1=%d errno=%d", k == (size_t)-1, errno);
		hexshow("buf", buf, 3);
		return;
	}
	case 5: {
		const char *srcs[2] = { "h\xc3\xa9", "zz" };
		memset(&st, 0, sizeof st);
		k = mbsnrtowcs(ws, srcs, 2, 8, &st);
		r("k=%zu ws0=%lx ws1=%lx ws2=%lx ws3=%lx", k,
		    (unsigned long)ws[0], (unsigned long)ws[1], (unsigned long)ws[2], (unsigned long)ws[3]);
		return;
	}
	case 6: {
		static const wchar_t a0[3] = { L'h', L'\xe9', 0 };
		static const wchar_t a1[3] = { L'z', L'z', 0 };
		const wchar_t *srcs[2] = { a0, a1 };
		memset(&st, 0, sizeof st);
		k = wcsnrtombs(buf, srcs, 2, 16, &st);
		r("k=%zu", k);
		hexshow("buf", buf, k == (size_t)-1 ? 0 : k);
		return;
	}
	case 7:
		k = mbstowcs(ws, "h\xe9z", 2);
		r("k=%zu ws0=%lx ws1=%lx", k, (unsigned long)ws[0], (unsigned long)ws[1]);
		return;
	case 8:
		k = wcstombs(NULL, L"h\xe9z", 0);
		r("k=%zu", k);
		return;
	case 9:
		r("eof_neg=%d b80=%lx b00=%lx", btowc(-1) == (wint_t)WEOF, (unsigned long)btowc(0x80), (unsigned long)btowc(0));
		return;
	case 10:
		r("euro=%d e9=%d ascii=%d", wctob(L'\u20ac'), wctob(L'\xe9'), wctob(L'a'));
		return;
	case 11:
		r("up_e9=%lx low_E9=%lx up_ss=%lx alpha_e9=%d upper_E=%d digit=%d",
		    (unsigned long)towupper(L'\xe9'), (unsigned long)towlower(L'\xc9'),
		    (unsigned long)towupper(L'\xdf'), iswalpha(L'\xe9'), iswupper(L'\xc9'), iswdigit(L'5'));
		return;
	case 12:
		r("nbsp_print=%d tab_cntrl=%d e9_print=%d space_blank=%d nl_cntrl=%d",
		    iswprint(L'\xa0'), iswcntrl(L'\t'), iswprint(L'\xe9'), iswblank(L' '), iswcntrl(L'\n'));
		return;
	case 13:
		f = tmpfile();
		fputws(L"h\xe9\nx", f);
		rewind(f);
		k = fgetws(ws, 3, f) != NULL;
		r("r1=%d len=%zu w0=%lx w1=%lx w2=%lx", (int)k, wcslen(ws),
		    (unsigned long)ws[0], (unsigned long)ws[1], (unsigned long)ws[2]);
		k = fgetws(ws, 16, f) != NULL;
		r(" r2=%d len=%zu w0=%lx", (int)k, wcslen(ws), (unsigned long)ws[0]);
		fclose(f);
		return;
	default: r("nocase");
	}
}

/* ---------------- C230: locale corners 6 ---------------- */

static void
case_loc6(int i)
{
	locale_t loc;
	struct lconv *lc;
	char buf[128];
	size_t n;
	int c1, c2;
	switch (i) {
	case 0:
		errno = 0;
		loc = newlocale(-1, "C", NULL);
		r("negmask_null=%d errno=%d", loc == NULL, errno);
		if (loc) freelocale(loc);
		return;
	case 1:
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		r("ok=%d", loc != NULL);
		if (loc) {
			locale_t old = uselocale(loc);
			const char *nm = setlocale(LC_CTYPE, NULL);
			r(" ctype=%s old_nonnull=%d", esc(nm), old != NULL);
			uselocale(LC_GLOBAL_LOCALE);
			freelocale(loc);
		}
		return;
	case 2:
		loc = newlocale(LC_TIME_MASK, "C", NULL);
		r("dfmt=%s tfmt=%s", loc ? esc(nl_langinfo_l(D_FMT, loc)) : "-", loc ? esc(nl_langinfo_l(T_FMT, loc)) : "-");
		if (loc) freelocale(loc);
		return;
	case 3:
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", NULL);
		if (!loc) { r("SKIP no en_US.UTF-8 locale_t"); return; }
		lc = localeconv_l(loc);
		r("dp=%s thou_len=%zu grp0=%d curr=%s", lc->decimal_point, strlen(lc->thousands_sep),
		    lc->grouping && lc->grouping[0] ? (unsigned char)lc->grouping[0] : -1, esc(lc->currency_symbol));
		freelocale(loc);
		return;
	case 4:
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", NULL);
		if (!loc) { r("SKIP no en_US.UTF-8 locale_t"); return; }
		c1 = strcoll_l("a", "B", loc);
		c2 = strcoll_l("B", "a", loc);
		r("a_lt_B=%d B_gt_a=%d", c1 < 0, c2 > 0);
		freelocale(loc);
		return;
	case 5:
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", NULL);
		if (!loc) { r("SKIP no en_US.UTF-8 locale_t"); return; }
		c1 = strcoll_l("a", "A", loc);
		r("a_vs_A_sign=%d ne=%d", (c1 > 0) - (c1 < 0), c1 != 0);
		freelocale(loc);
		return;
	case 6: {
		char b1[64], b2[64];
		size_t n1, n2;
		loc = newlocale(LC_ALL_MASK, "en_US.UTF-8", NULL);
		if (!loc) { r("SKIP no en_US.UTF-8 locale_t"); return; }
		n1 = strxfrm_l(b1, "apple", sizeof b1, loc);
		n2 = strxfrm_l(b2, "banana", sizeof b2, loc);
		r("ord=%d lens_pos=%d%d", strcmp(b1, b2) < 0, n1 > 0, n2 > 0);
		freelocale(loc);
		return;
	}
	case 7:
		setlocale(LC_ALL, "C");
		r("num_null=%d ctype_still=%s", setlocale(LC_NUMERIC, "en_US.UTF-8") == NULL, setlocale(LC_CTYPE, NULL));
		lc = localeconv();
		r(" dp=%s", lc->decimal_point);
		return;
	case 8:
		errno = 0;
		loc = newlocale(LC_MESSAGES_MASK, "NO-SUCH-LOCALE-XYZ", NULL);
		r("badmsg_null=%d errno=%d", loc == NULL, errno);
		if (loc) freelocale(loc);
		return;
	case 9:
		setlocale(LC_ALL, "C");
		loc = duplocale(LC_GLOBAL_LOCALE);
		r("free_dup=%d after_query=%s", loc ? freelocale(loc) : -9,
		    setlocale(LC_CTYPE, NULL));
		return;
	case 10:
		setlocale(LC_ALL, "C");
		r("radix=%s thou_len=%zu yes=%s", nl_langinfo(RADIXCHAR), strlen(nl_langinfo(THOUSEP)), nl_langinfo(YESSTR));
		return;
	case 11: {
		loc = newlocale(LC_ALL_MASK, "C", NULL);
		memset(buf, 0, sizeof buf);
		n = loc ? strfmon_l(buf, sizeof buf, loc, "%.2n", 1234.5) : 999;
		r("n=%zu out=%s", n, esc(buf));
		if (loc) freelocale(loc);
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: iconv corners 7 ---------------- */

static void
case_iconv7(int i)
{
	char out[128], inb[64];
	iconv_t cd;
	char *ip, *op;
	size_t inl, outl, outl0, k;
	int e;
	memset(out, 0, sizeof out);
	memset(inb, 0, sizeof inb);
#define IC7_OPEN(to_, from_) do { \
		cd = iconv_open(to_, from_); \
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; } \
	} while (0)
	switch (i) {
	case 0:
		IC7_OPEN("UTF-8", "ISO-8859-1");
		memcpy(inb, "\x80\x9f\xa0", 3);
		ip = inb; inl = 3; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd", (ssize_t)k);
		hexshow("out", out, (size_t)(op - out));
		break;
	case 1:
		IC7_OPEN("UTF-8", "UTF-16LE");
		memcpy(inb, "\x00\xd8" "A\x00", 4);
		ip = inb; inl = 4; op = out; outl = sizeof out;
		errno = 0;
		k = iconv(cd, &ip, &inl, &op, &outl);
		e = errno;
		r("k=%zd errno=%d inleft=%zu outlen=%zu", (ssize_t)k, e, inl, (size_t)(op - out));
		break;
	case 2:
		IC7_OPEN("UTF-16LE", "UTF-8");
		memcpy(inb, "\xf0\x9f\x98\x80", 4);
		ip = inb; inl = 4; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd", (ssize_t)k);
		hexshow("out", out, (size_t)(op - out));
		break;
	case 3:
		IC7_OPEN("UTF-8//IGNORE", "UTF-8");
		memcpy(inb, "a\xff" "b\xc3\x28z", 6);
		ip = inb; inl = 6; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd inleft=%zu", (ssize_t)k, inl);
		hexshow("out", out, (size_t)(op - out));
		break;
	case 4: {
		size_t total = 0;
		IC7_OPEN("UTF-8", "UTF-32LE");
		memcpy(inb, "a\x00\x00\x00\xe9\x00\x00\x00z\x00\x00\x00", 12);
		ip = inb; inl = 12;
		while (inl > 0 && total < sizeof out) {
			char chunk[3];
			char *op2 = chunk;
			size_t outleft = sizeof chunk;
			size_t before = inl;
			k = iconv(cd, &ip, &inl, &op2, &outleft);
			memcpy(out + total, chunk, sizeof chunk - outleft);
			total += sizeof chunk - outleft;
			if (k == (size_t)-1 && errno != E2BIG) break;
			if (inl == before && outleft == sizeof chunk) break;
		}
		r("total=%zu inleft=%zu", total, inl);
		hexshow("out", out, total);
		break;
	}
	case 5:
		IC7_OPEN("UTF-8", "SHIFT-JIS");
		memcpy(inb, "\xb6\xb7", 2);
		ip = inb; inl = 2; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd", (ssize_t)k);
		hexshow("out", out, (size_t)(op - out));
		break;
	case 6:
		IC7_OPEN("UTF-8", "EUC-JP");
		memcpy(inb, "\xa4\xa2", 2);
		ip = inb; inl = 2; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd", (ssize_t)k);
		hexshow("out", out, (size_t)(op - out));
		break;
	case 7:
		IC7_OPEN("ISO-2022-JP", "UTF-8");
		memcpy(inb, "\xe3\x81\x82", 3);
		ip = inb; inl = 3; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd pre=%zu", (ssize_t)k, (size_t)(op - out));
		hexshow("pre", out, (size_t)(op - out));
		k = iconv(cd, NULL, NULL, &op, &outl);
		r(" flush_k=%zd total=%zu", (ssize_t)k, (size_t)(op - out));
		hexshow("out", out, (size_t)(op - out));
		break;
	case 8:
		IC7_OPEN("UTF-8", "UTF-16LE");
		memcpy(inb, "a", 1);
		ip = inb; inl = 1; op = out; outl = sizeof out;
		(void)iconv(cd, &ip, &inl, &op, &outl);
		(void)iconv(cd, NULL, NULL, NULL, NULL);
		memset(out, 0, sizeof out);
		memcpy(inb, "Z\x00", 2);
		ip = inb; inl = 2; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("after1=%s", esc(out));
		(void)iconv(cd, NULL, NULL, NULL, NULL);
		memset(out, 0, sizeof out);
		memcpy(inb, "Y\x00", 2);
		ip = inb; inl = 2; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r(" after2=%s k=%zd", esc(out), (ssize_t)k);
		break;
	case 9:
		IC7_OPEN("UTF-8", "UTF-8");
		memcpy(inb, "abc", 3);
		ip = inb; inl = 3; op = out; outl0 = 0;
		errno = 0;
		k = iconv(cd, &ip, &inl, &op, &outl0);
		r("k=%zd errno=%d inleft=%zu op_same=%d", (ssize_t)k, errno, inl, op == out);
		break;
	case 10:
		IC7_OPEN("UTF-8", "WINDOWS-1252");
		memcpy(inb, "\x93\x94\x96", 3);
		ip = inb; inl = 3; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd", (ssize_t)k);
		hexshow("out", out, (size_t)(op - out));
		break;
	case 11:
		IC7_OPEN("US-ASCII//TRANSLIT", "UTF-8");
		memcpy(inb, "\xc3\x9f", 2);
		ip = inb; inl = 2; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd out=%s", (ssize_t)k, esc(out));
		break;
	case 12:
		IC7_OPEN("UTF-8", "EUC-JP");
		memcpy(inb, "\x8f\xa4", 2);
		ip = inb; inl = 2; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("part_k=%zd inleft=%zu", (ssize_t)k, inl);
		memcpy(inb, "\xa2", 1);
		ip = inb; inl = 1;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r(" rest_k=%zd total=%zu", (ssize_t)k, (size_t)(op - out));
		hexshow("out", out, (size_t)(op - out));
		break;
	case 13:
		IC7_OPEN("US-ASCII//TRANSLIT//IGNORE", "UTF-8");
		memcpy(inb, "a\xc3\xa9\xffz", 5);
		ip = inb; inl = 5; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%zd inleft=%zu out=%s", (ssize_t)k, inl, esc(out));
		break;
	default: r("nocase"); return;
	}
	iconv_close(cd);
#undef IC7_OPEN
}

/* ---------------- C230: regex corners 8 ---------------- */

static void
regshow8(const char *pat, int flags, const char *str, int nm, int eflags)
{
	regex_t re;
	regmatch_t pm[4];
	char err[128];
	int rc;
	rc = regcomp(&re, pat, flags);
	if (rc != 0) {
		regerror(rc, &re, err, sizeof err);
		r("comp=%d(%s)", rc, esc(err));
		return;
	}
	memset(pm, 0, sizeof pm);
	rc = regexec(&re, str, (size_t)nm, nm ? pm : NULL, eflags);
	if (rc == 0 && nm > 0)
		r("exec=0 m0=%ld,%ld m1=%ld,%ld m2=%ld,%ld", (long)pm[0].rm_so, (long)pm[0].rm_eo,
		    (long)pm[1].rm_so, (long)pm[1].rm_eo, (long)pm[2].rm_so, (long)pm[2].rm_eo);
	else
		r("exec=%d", rc);
	regfree(&re);
}

static void
case_reg8(int i)
{
	switch (i) {
	case 0: regshow8("**a", REG_EXTENDED, "a", 1, 0); break;
	case 1: regshow8("a**", REG_EXTENDED, "aa", 1, 0); break;
	case 2: regshow8("[z-a]", REG_EXTENDED, "m", 1, 0); break;
	case 3: regshow8("(", REG_EXTENDED, "a", 1, 0); break;
	case 4: regshow8("a\\", REG_EXTENDED, "a", 1, 0); break;
	case 5: regshow8("[[:nosuch:]]", REG_EXTENDED, "a", 1, 0); break;
	case 6: regshow8("[[.ch.]]", REG_EXTENDED, "xch", 1, 0); break;
	case 7: regshow8("(a|b)\\1", REG_EXTENDED, "bb", 2, 0); break;
	case 8: regshow8("\\(a\\)\\{2,3\\}", 0, "aaa", 2, 0); break;
	case 9: regshow8("a$", REG_EXTENDED | REG_NEWLINE, "a\nb", 1, 0); break;
	case 10: regshow8("a$", REG_EXTENDED, "a\nb", 1, 0); break;
	case 11: regshow8("^a", REG_EXTENDED, "a", 1, REG_NOTBOL); break;
	case 12: regshow8("a$", REG_EXTENDED, "a", 1, REG_NOTEOL); break;
	case 13: regshow8("", REG_EXTENDED, "abc", 1, 0); break;
	case 14: regshow8("a{0}", REG_EXTENDED, "aaa", 1, 0); break;
	case 15: regshow8("(a(b))", REG_EXTENDED, "xab", 3, 0); break;
	default: r("nocase");
	}
}

/* ---------------- C230: glob corners 6 ---------------- */

static void
case_glob6(int i)
{
	glob_t g;
	int rc, k2;
	if (!mkcase()) { r("mkcase failed"); return; }
	touch("a1"); touch("a2"); touch("b.txt"); touch(".hidden");
	touch("a*"); touch("a*.txt"); touch("sp ace");
	mkdir("dd", 0755); touch("dd/in.txt"); touch("dd/deep.txt");
	switch (i) {
	case 0: globshow("~", GLOB_TILDE | GLOB_NOCHECK, 0); break;
	case 1:
		memset(&g, 0, sizeof g);
		rc = glob("*.txt", 0, NULL, &g);
		k2 = (rc == 0) ? glob("a[12]", GLOB_APPEND, NULL, &g) : -9;
		r("rc1=%d rc2=%d n=%zu", rc, k2, g.gl_pathc);
		if (rc == 0 || k2 == 0) {
			size_t j;
			for (j = 0; j < g.gl_pathc; j++)
				r(" [%zu]=%s", j, rel(g.gl_pathv[j]));
		}
		globfree(&g);
		break;
	case 2: globshow("a\\*", GLOB_NOESCAPE, 0); break;
	case 3: globshow("a\\*.txt", GLOB_QUOTE, 0); break;
	case 4: globshow("*.txt", GLOB_DOOFFS, 2); break;
	case 5: globshow("*", GLOB_LIMIT, 0); break;
	case 6: {
		char pat[PATH_MAX];
		snprintf(pat, sizeof pat, "%s/*.txt", c183_cwd);
		globshow(pat, 0, 0);
		break;
	}
	case 7: globshow("dd/../*.txt", 0, 0); break;
	case 8: globshow("**/*.txt", 0, 0); break;
	case 9: globshow("[!a]*", 0, 0); break;
	case 10: globshow("dd/.", 0, 0); break;
	case 11:
		memset(&g, 0, sizeof g);
		rc = glob("*", GLOB_NOSORT, NULL, &g);
		r("rc=%d n_expect=%zu got_pos=%d", rc, (size_t)7, rc == 0 && g.gl_pathc > 0);
		globfree(&g);
		break;
	default: r("nocase");
	}
}

/* ---------------- C230: fnmatch corners 3 ---------------- */

static void
case_fnm3(int i)
{
	switch (i) {
	case 0: r("esc=%d noesc=%d", fnmatch("a\\*b", "a*b", 0), fnmatch("a\\*b", "a*b", FNM_NOESCAPE)); return;
	case 1: r("plain=%d period=%d x_period=%d", fnmatch("*.txt", ".h.txt", 0), fnmatch("*.txt", ".h.txt", FNM_PERIOD), fnmatch("*.txt", "x.txt", FNM_PERIOD)); return;
	case 2: r("path=%d star=%d lead=%d", fnmatch("a/b", "a/b", FNM_PATHNAME), fnmatch("a*b", "a/b", FNM_PATHNAME), fnmatch("a/b", "a/b/c", FNM_LEADING_DIR)); return;
	case 3: r("fold=%d plain=%d", fnmatch("AbC.txt", "aBc.TXT", FNM_CASEFOLD), fnmatch("AbC.txt", "aBc.TXT", 0)); return;
	case 4: r("bang=%d caret=%d", fnmatch("[!a]", "b", 0), fnmatch("[^a]", "b", 0)); return;
	case 5: r("q_empty=%d star_empty=%d", fnmatch("?", "", 0), fnmatch("*", "", 0)); return;
	case 6: r("traildash=%d lead_dash=%d", fnmatch("[a-]", "-", 0), fnmatch("[-a]", "-", 0)); return;
	case 7: r("emptyclass=%d", fnmatch("[]", "]", 0)); return;
	case 8: r("backslash=%d noesc=%d", fnmatch("\\\\", "\\", 0), fnmatch("\\", "\\", FNM_NOESCAPE)); return;
	case 9: r("alpha=%d alpha_bad=%d", fnmatch("[[:alpha:]]*", "abc1", 0), fnmatch("[[:alpha:]]*", "1abc", 0)); return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: strftime corners 5 ---------------- */

static void
case_sftime5(int i)
{
	struct tm tm, lt;
	char b[512];
	size_t n;
	time_t t;
	memset(&tm, 0, sizeof tm);
	memset(b, 0, sizeof b);
	tm.tm_year = 120; tm.tm_mon = 6; tm.tm_mday = 5;
	tm.tm_hour = 5; tm.tm_min = 34; tm.tm_sec = 56; tm.tm_isdst = 0;
	setenv("TZ", "UTC0", 1); tzset();
	switch (i) {
	case 0: n = strftime(b, sizeof b, "%F %T %v", &tm); break;
	case 1: n = strftime(b, sizeof b, "%e|%k|%l|%I|%p|%P", &tm); break;
	case 2:
		tm.tm_year = 70; tm.tm_mon = 0; tm.tm_mday = 1;
		tm.tm_hour = tm.tm_min = tm.tm_sec = 0;
		(void)mktime(&tm);
		n = strftime(b, sizeof b, "%Y-%m-%d %s", &tm);
		break;
	case 3:
		tm.tm_year = 120; tm.tm_mon = 11; tm.tm_mday = 31;
		(void)mktime(&tm);
		n = strftime(b, sizeof b, "%G-W%V-%u", &tm);
		break;
	case 4:
		tm.tm_year = 121; tm.tm_mon = 0; tm.tm_mday = 1;
		(void)mktime(&tm);
		n = strftime(b, sizeof b, "%G-W%V-%u|%U|%W|%j", &tm);
		break;
	case 5:
		tm.tm_year = 105;
		(void)mktime(&tm);
		n = strftime(b, sizeof b, "%C|%y|%G", &tm);
		break;
	case 6: n = strftime(b, sizeof b, "%_d|%-d|%0d", &tm); break;
	case 7: n = strftime(b, sizeof b, "%h|%b|%B", &tm); break;
	case 8: n = strftime(b, sizeof b, "%z|%:z|%::z", &tm); break;
	case 9:
		memset(b, 'Z', sizeof b);
		n = strftime(b, 1, "%Y", &tm);
		r("size1=%zu b0=%d guard=%d", n, b[0], b[1]);
		memset(b, 'Z', sizeof b);
		n = strftime(b, 5, "%Y", &tm);
		r(" size5=%zu out=%s guard=%d", n, esc(b), b[5]);
		return;
	case 10:
		setenv("TZ", "EST5EDT,M3.2.0/2,M11.1.0/2", 1); tzset();
		tm.tm_mon = 0; tm.tm_mday = 15; tm.tm_hour = 12;
		t = mktime(&tm);
		localtime_r(&t, &lt);
		n = strftime(b, sizeof b, "%Y-%m-%d %H %Z %z", &lt);
		r("n=%zu out=%s isdst=%d", n, esc(b), lt.tm_isdst);
		return;
	case 11:
		tm.tm_year = 60; tm.tm_mon = 0; tm.tm_mday = 2;
		tm.tm_hour = tm.tm_min = tm.tm_sec = 0;
		(void)mktime(&tm);
		n = strftime(b, sizeof b, "%Y-%m-%d %s", &tm);
		break;
	default: r("nocase"); return;
	}
	r("n=%zu out=%s", n, esc(b));
}

/* ---------------- C230: strptime corners 5 ---------------- */

static void
case_sptime5(int i)
{
	static const struct { const char *in, *fmt; } pt[] = {
		{ "2020-02-29 13:14:15", "%F %T" },
		{ "5-Jul-2020", "%v" },
		{ "Jul  5 2020", "%b %e %Y" },
		{ "5 PM", "%l %p" },
		{ "5 pm", "%I %p" },
		{ "Sat 29 Feb 2020", "%a %d %b %Y" },
		{ "2021 001", "%Y %j" },
		{ "2021 366", "%Y %j" },
		{ "29 Feb 2021", "%d %b %Y" },
		{ "+05:30", "%z" },
		{ "Z", "%z" },
		{ "02/29/20", "%D" },
	};
	struct tm tm;
	const char *end;
	if (i >= (int)(sizeof pt / sizeof pt[0])) { r("nocase"); return; }
	memset(&tm, 0, sizeof tm);
	tm.tm_year = tm.tm_mon = tm.tm_mday = tm.tm_hour = tm.tm_min = tm.tm_sec = tm.tm_wday = tm.tm_yday = tm.tm_isdst = 999;
	tm.tm_gmtoff = 777777;
	setenv("TZ", "UTC0", 1); tzset();
	end = strptime(pt[i].in, pt[i].fmt, &tm);
	r("end=%d y=%d m=%d d=%d H=%d M=%d S=%d yd=%d wd=%d gmtoff=%ld", end ? (int)(end - pt[i].in) : -1, tm.tm_year, tm.tm_mon, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, tm.tm_yday, tm.tm_wday, (long)tm.tm_gmtoff);
}

/* ---------------- C230: pwd/grp corners 4 ---------------- */

static void
case_pwdgrp4(int i)
{
	struct passwd pw, *res = NULL;
	struct group gr, *gres = NULL;
	char buf[1024];
	int k, ng;
	switch (i) {
	case 0: {
		static const int sz[] = { 16, 64, 256, 1024 };
		int j;
		for (j = 0; j < 4; j++) {
			res = NULL;
			k = getpwnam_r("root", &pw, buf, sz[j], &res);
			r(" s%d_ok=%d", sz[j], k == 0 && res != NULL);
		}
		return;
	}
	case 1: {
		static const int sz[] = { 16, 64, 1024 };
		int j;
		for (j = 0; j < 3; j++) {
			gres = NULL;
			k = getgrnam_r("wheel", &gr, buf, sz[j], &gres);
			r(" s%d_ok=%d", sz[j], k == 0 && gres != NULL);
		}
		return;
	}
	case 2:
		k = getpwuid_r(0, &pw, buf, sizeof buf, &res);
		r("k=%d uid0=%d name_root=%d gid_nonneg=%d shell_slash=%d", k,
		    res && res->pw_uid == 0, res && strcmp(res->pw_name, "root") == 0,
		    res && res->pw_gid >= 0, res && res->pw_shell && res->pw_shell[0] == '/');
		return;
	case 3: {
		struct passwd *p1 = getpwnam("root");
		struct passwd *p2;
		char n1[64] = "";

		if (p1 && p1->pw_name)
			snprintf(n1, sizeof n1, "%s", p1->pw_name);
		p2 = getpwnam("daemon");
		r("both=%d alias_daemon=%d p2_daemon=%d p1_nonnull=%d", p1 && p2,
		    strcmp(n1, "daemon") == 0,
		    p2 && strcmp(p2->pw_name, "daemon") == 0, p1 != NULL);
		return;
	}
	case 4: {
		struct group *g;
		int seen = 0, n = 0;
		setgrent();
		while ((g = getgrent()) != NULL && n++ < 1000) {
			if (strcmp(g->gr_name, "wheel") == 0) seen = 1;
		}
		endgrent();
		r("wheel_seen=%d npos=%d", seen, n > 0);
		return;
	}
	case 5: {
		int groups[64];
		ng = 64;
		groups[0] = -77;
		k = getgrouplist("root", 0, groups, &ng);
		r("k_nonneg=%d ng_pos=%d ng_le64=%d g0_zero=%d", k >= 0, ng > 0, ng <= 64, ng > 0 && groups[0] == 0);
		return;
	}
	case 6: {
		int groups[16];
		int n0 = getgroups(0, NULL);
		int n1 = getgroups(16, groups);
		r("n0_pos=%d eq=%d n1_le16=%d", n0 > 0, n0 == n1, n1 <= 16);
		return;
	}
	case 7: {
		struct group *g = getgrgid(0);
		r("wheel=%d nonnull=%d", g && strcmp(g->gr_name, "wheel") == 0, g != NULL);
		return;
	}
	case 8:
		res = NULL;
		k = getpwnam_r("no-such-user-xyz-213", &pw, buf, 1, &res);
		r("k=%d resnull=%d", k, res == NULL);
		return;
	case 9:
		res = NULL;
		k = getpwuid_r(999999, &pw, buf, sizeof buf, &res);
		r("k=%d resnull=%d", k, res == NULL);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: environment corners ---------------- */


static void
case_env(int i)
{
	switch (i) {
	case 0:
		r("s1=%d", setenv("C230X", "one", 1));
		r(" keep=%s", getenv("C230X"));
		r(" s0=%d", setenv("C230X", "two", 0));
		r(" still=%s", getenv("C230X"));
		r(" s1b=%d", setenv("C230X", "two", 1));
		r(" now=%s", getenv("C230X"));
		return;
	case 1:
		errno = 0;
		r("ret=%d errno=%d", setenv("A=B", "v", 1), errno);
		return;
	case 2:
		errno = 0;
		r("ret=%d errno=%d", setenv("", "v", 1), errno);
		return;
	case 3:
		setenv("C230Y", "a=b=c", 1);
		r("val=%s", getenv("C230Y"));
		return;
	case 4: {
		int u1, u2, nul;
		setenv("C230Z", "v", 1);
		u1 = unsetenv("C230Z");
		nul = getenv("C230Z") == NULL;
		u2 = unsetenv("C230Z");
		r("un=%d null_after=%d un_again=%d", u1, nul, u2);
		return;
	}
	case 5: {
		static char sbuf[16] = "C230W=aa";
		r("put=%d", putenv(sbuf));
		r(" before=%s", getenv("C230W"));
		sbuf[7] = 'b';
		r(" after_mutate=%s", getenv("C230W"));
		return;
	}
	case 6: {
		char **e;
		int before = 0, after = 0, u;
		setenv("C230HOME2", "x", 1);
		for (e = environ; e && *e; e++)
			before++;
		u = unsetenv("HOME");
		for (e = environ; e && *e; e++)
			after++;
		r("un=%d home_null=%d count_delta=%d", u, getenv("HOME") == NULL, before - after);
		return;
	}
	case 7:
		setenv("C230EMPTY", "", 1);
		r("nonnull=%d len=%zu missing_null=%d", getenv("C230EMPTY") != NULL,
		    getenv("C230EMPTY") ? strlen(getenv("C230EMPTY")) : 999, getenv("C230_NOPE_XYZ") == NULL);
		return;
	case 8: {
		static char d1[16] = "C230DUP=111";
		static char d2[16] = "C230DUP=222";
		int cnt = 0;
		char **e;
		putenv(d1);
		putenv(d2);
		for (e = environ; e && *e; e++) {
			if (strncmp(*e, "C230DUP=", 8) == 0)
				cnt++;
		}
		r("val=%s count=%d", getenv("C230DUP"), cnt);
		return;
	}
	case 9: {
		static char big[4097];
		memset(big, 'y', 4096);
		big[4096] = 0;
		setenv("C230BIG", big, 1);
		r("len=%zu first=%c", strlen(getenv("C230BIG")), getenv("C230BIG")[0]);
		return;
	}
	case 10:
		errno = 0;
		r("un_eq=%d errno=%d", unsetenv("=X"), errno);
		return;
	case 11:
		r("put_noeq=%d getenv_nonnull=%d", putenv("C230NOEQ"), getenv("C230NOEQ") != NULL);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: numeric conversion corners ---------------- */

static void
case_num(int i)
{
	char *end = NULL;
	long lv;
	unsigned long ulv;
	long long llv;
	double dv;
	float fv;
	int e;
	switch (i) {
	case 0:
		errno = 0; lv = strtol("9223372036854775807", &end, 10); e = errno;
		r("v_eq_max=%d errno=%d off=%ld", lv == LONG_MAX, e, (long)(end - "9223372036854775807"));
		return;
	case 1:
		errno = 0; lv = strtol("9223372036854775808", &end, 10); e = errno;
		r("v_eq_max=%d errno=%d erange=%d off=%ld", lv == LONG_MAX, e, e == ERANGE, (long)(end - "9223372036854775808"));
		return;
	case 2:
		errno = 0; lv = strtol("-9223372036854775809", &end, 10); e = errno;
		r("v_eq_min=%d errno=%d erange=%d", lv == LONG_MIN, e, e == ERANGE);
		return;
	case 3:
		errno = 0; ulv = strtoul("-1", &end, 10); e = errno;
		r("v_eq_max=%d errno=%d off=%d", ulv == ULONG_MAX, e, (int)(end - "-1"));
		return;
	case 4:
		errno = 0; ulv = strtoul("18446744073709551616", &end, 10); e = errno;
		r("v_eq_max=%d erange=%d off=%d", ulv == ULONG_MAX, e == ERANGE, (int)(end - "18446744073709551616"));
		return;
	case 5:
		llv = strtoll("0x7fffffffffffffff", &end, 0);
		r("v=%lld off=%d", llv, (int)(end - "0x7fffffffffffffff"));
		return;
	case 6:
		lv = strtol("010", &end, 0);
		r("oct=%ld off1=%d", lv, (int)(end - "010"));
		lv = strtol("08", &end, 0);
		r(" zero8=%ld off2=%d", lv, (int)(end - "08"));
		return;
	case 7:
		lv = strtol("0b101", &end, 0);
		r("bin=%ld off=%d", lv, (int)(end - "0b101"));
		return;
	case 8:
		errno = 0; lv = strtol("0x", &end, 0); e = errno;
		r("v=%ld off=%d errno=%d", lv, (int)(end - "0x"), e);
		return;
	case 9:
		lv = strtol("  +42xyz", &end, 10);
		r("v=%ld off=%d", lv, (int)(end - "  +42xyz"));
		return;
	case 10:
		errno = 123; lv = strtol("", &end, 10);
		r("v=%ld off=%d errno=%d", lv, (int)(end - ""), errno);
		return;
	case 11:
		errno = 123; lv = strtol("abc", &end, 10);
		r("v=%ld off=%d errno=%d", lv, (int)(end - "abc"), errno);
		return;
	case 12:
		r("v=%lld", (long long)strtoimax("-0x10", &end, 0));
		return;
	case 13:
		errno = 0; ulv = (unsigned long)strtoumax("99999999999999999999999", &end, 10); e = errno;
		r("v_eq=%d erange=%d off=%d", ulv == (unsigned long)UINTMAX_MAX, e == ERANGE, (int)(end - "99999999999999999999999"));
		return;
	case 14:
		errno = 0; dv = strtod("1e400", &end);
		r("inf=%d pos=%d errno=%d erange=%d", isinf(dv) != 0, dv > 0, errno, errno == ERANGE);
		return;
	case 15:
		errno = 0; dv = strtod("1e-400", &end); e = errno;
		r("zero=%d errno=%d erange=%d off=%d", dv == 0.0, e, e == ERANGE, (int)(end - "1e-400"));
		fv = strtof("0.5", &end);
		r(" f05_eq=%d hex=%g", fv == 0.5f, strtod("0x1.8p1", &end));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: getopt_long corners ---------------- */

static int c230_gopt_flag;

static const struct option c230_opts[] = {
	{ "alpha", no_argument, NULL, 'a' },
	{ "beta", required_argument, NULL, 'b' },
	{ "gamma", optional_argument, NULL, 'g' },
	{ "delta", no_argument, &c230_gopt_flag, 'd' },
	{ "foo", no_argument, NULL, 'f' },
	{ "force", no_argument, NULL, 'F' },
	{ NULL, 0, NULL, 0 }
};

static void
gopt_run(char *const *av, int argc, const char *optstring, int longonly)
{
	int li = -1, rc, guard = 0;

	optind = 1;
	optreset = 1;
	opterr = 0;
	c230_gopt_flag = 0;
	optopt = 0;
	while (guard++ < 8) {
		li = -1;
		rc = longonly ? getopt_long_only(argc, av, optstring, c230_opts, &li)
		              : getopt_long(argc, av, optstring, c230_opts, &li);
		r(" rc=%d optopt=%d arg=%s li=%d flag=%d ind=%d", rc, optopt,
		    optarg ? optarg : "-", li, c230_gopt_flag, optind);
		if (rc == -1)
			break;
	}
	if (optind < argc)
		r(" rest=%s", av[optind]);
}

static void
case_gopt2(int i)
{
	switch (i) {
	case 0: { char *av[] = { "p", "--alpha", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 1: { char *av[] = { "p", "--beta=val", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 2: { char *av[] = { "p", "--beta", "val", NULL }; gopt_run(av, 3, "ab:g::", 0); } return;
	case 3: { char *av[] = { "p", "--bet", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 4: { char *av[] = { "p", "--al", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 5: { char *av[] = { "p", "--nosuchopt", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 6: { char *av[] = { "p", "--alpha=extra", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 7: { char *av[] = { "p", "--alpha", "--", "rest", NULL }; gopt_run(av, 4, "ab:g::", 0); } return;
	case 8: { char *av[] = { "p", "-abval", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 9: { char *av[] = { "p", "--delta", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 10: { char *av[] = { "p", "-gval", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 11: { char *av[] = { "p", "-alpha", NULL }; gopt_run(av, 2, "ab:g::", 1); } return;
	case 12: { char *av[] = { "p", "--f", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 13: { char *av[] = { "p", "--foo", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 14: {
		char *av1[] = { "p", "-z", NULL };
		char *av2[] = { "p", "--beta", NULL };
		gopt_run(av1, 2, ":ab:", 0);
		r(" |");
		gopt_run(av2, 2, ":ab:", 0);
		return;
	}
	case 15: {
		char *av1[] = { "p", "-a", "file", "-b", NULL };
		char *av2[] = { "p", "file", "-a", NULL };
		gopt_run(av1, 4, "+ab:", 0);
		r(" |");
		setenv("POSIXLY_CORRECT", "1", 1);
		gopt_run(av2, 3, "ab:", 0);
		unsetenv("POSIXLY_CORRECT");
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: misc surface 7 (rand48/setmode/strmode/ctype) ---------------- */


static void
case_misc7(int i)
{
	switch (i) {
	case 0:
		srand48(1);
		r("seq=%ld,%ld,%ld", lrand48(), lrand48(), lrand48());
		return;
	case 1:
		srand48(0);
		r("seq=%ld,%ld", mrand48(), mrand48());
		return;
	case 2: {
		unsigned short seed[3] = { 1, 2, 3 };
		unsigned short *old = seed48(seed);
		long seq = lrand48();
		r("old_nonnull=%d old0=%u old1=%u old2=%u seq=%ld", old != NULL,
		    old ? old[0] : 9999, old ? old[1] : 9999, old ? old[2] : 9999, seq);
		return;
	}
	case 3: {
		unsigned short st[3] = { 1, 0, 0 };
		r("seq=%ld,%ld,%ld", nrand48(st), nrand48(st), nrand48(st));
		return;
	}
	case 4: {
		unsigned short st[3] = { 1, 0, 0 };
		r("seq=%ld,%ld,%ld", jrand48(st), jrand48(st), jrand48(st));
		return;
	}
	case 5:
		srand48(42);
		r("d=%a", drand48());
		return;
	case 6: {
		unsigned int seed = 1;
		r("seq=%d,%d,%d seed_after_pos=%d", rand_r(&seed), rand_r(&seed), rand_r(&seed), seed > 1);
		return;
	}
	case 7: {
		static char sbuf[256];
		char *oldst;
		long a1, a2, b1, b2;
		oldst = initstate(1, sbuf, 32);
		a1 = random();
		a2 = random();
		srandom(1);
		b1 = random();
		b2 = random();
		r("old_nonnull=%d init_seq=%ld,%ld plain_seq=%ld,%ld eq=%d", oldst != NULL, a1, a2, b1, b2, a1 == b1 && a2 == b2);
		return;
	}
	case 8: {
		void *p = setmode("u+rwx");
		r("nonnull=%d mode=%o", p != NULL, p ? (unsigned)getmode(p, 0644) : 0);
		if (p) free(p);
		return;
	}
	case 9: {
		void *p = setmode("not-a-mode-xyz");
		r("null=%d", p == NULL);
		if (p) free(p);
		return;
	}
	case 10: {
		void *p = setmode("g-w");
		r("mode=%o", p ? (unsigned)getmode(p, 0770) : 0);
		if (p) free(p);
		return;
	}
	case 11: {
		void *p = setmode("755");
		r("mode=%o", p ? (unsigned)getmode(p, 0) : 0);
		if (p) free(p);
		return;
	}
	case 12: {
		char *p = malloc(4);
		r("malloc_nonnull=%d", p != NULL);
		if (p) {
			char *q;
			memcpy(p, "KEEP", 4);
			q = realloc(p, 8192);
			r(" grow_nonnull=%d kept=%d", q != NULL, q && memcmp(q, "KEEP", 4) == 0);
			if (q) {
				free(q);
			} else {
				free(p);
			}
		}
		return;
	}
	case 13: {
		char b[64];
		strmode(S_IFSOCK | 0755, b); r("sock=%s", esc(b));
		strmode(S_IFIFO | 0640, b); r(" fifo=%s", esc(b));
		strmode(S_IFBLK | 0660, b); r(" blk=%s", esc(b));
		strmode(S_IFCHR | 0620, b); r(" chr=%s", esc(b));
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: sort corners 6 (qsort_r arg) ---------------- */

struct c230_qarg { int dir; int calls; };

static int
c230_qcmp_arg(void *arg, const void *a, const void *b)
{
	struct c230_qarg *q = arg;
	int x = *(const int *)a, y = *(const int *)b;

	q->calls++;
	return q->dir * ((x > y) - (x < y));
}

static int
c230_qcmp_str_arg(void *arg, const void *a, const void *b)
{
	struct c230_qarg *q = arg;
	const char *sa = *(char *const *)a;
	const char *sb = *(char *const *)b;

	q->calls++;
	return q->dir * strcmp(sa, sb);
}

static int
c230_mcmp_desc(const void *a, const void *b)
{
	const struct s2 *x = a, *y = b;

	return (y->key > x->key) - (y->key < x->key);
}

static void
case_sort6(int i)
{
	int a[8], j;
	struct c230_qarg q;
	switch (i) {
	case 0:
		a[0]=5;a[1]=1;a[2]=4;a[3]=2;a[4]=3;
		q.dir = 1; q.calls = 0;
		qsort_r(a, 5, sizeof a[0], &q, c230_qcmp_arg);
		for (j = 0; j < 5; j++) r("%d ", a[j]);
		r("calls_pos=%d", q.calls > 0);
		return;
	case 1:
		a[0]=5;a[1]=1;a[2]=4;a[3]=2;a[4]=3;
		q.dir = -1; q.calls = 0;
		qsort_r(a, 5, sizeof a[0], &q, c230_qcmp_arg);
		for (j = 0; j < 5; j++) r("%d ", a[j]);
		return;
	case 2: {
		char *arr[3] = { "pear", "fig", "apple" };
		q.dir = -1; q.calls = 0;
		qsort_r(arr, 3, sizeof arr[0], &q, c230_qcmp_str_arg);
		for (j = 0; j < 3; j++) r("%s ", arr[j]);
		return;
	}
	case 3:
		a[0] = 42;
		q.dir = 1; q.calls = 0;
		qsort_r(a, 0, sizeof a[0], &q, c230_qcmp_arg);
		r("survived=%d val=%d calls=%d", 1, a[0], q.calls);
		return;
	case 4:
		a[0] = 7;
		q.dir = 1; q.calls = 0;
		qsort_r(a, 1, sizeof a[0], &q, c230_qcmp_arg);
		r("val=%d calls=%d", a[0], q.calls);
		return;
	case 5: {
		struct s2 v[6] = { {2,0},{1,1},{2,2},{0,3},{1,4},{2,5} };
		mergesort(v, 6, sizeof v[0], c230_mcmp_desc);
		for (j = 0; j < 6; j++) r("%d/%d ", v[j].key, v[j].idx);
		return;
	}
	case 6:
		a[0] = 9; a[1] = 8;
		r("ret=%d a0=%d", heapsort(a, 0, 0, s2icmp), a[0]);
		return;
	case 7: {
		char *arr[2] = { "a", "ab" };
		radixsort((const unsigned char **)arr, 2, NULL, 0);
		r("first_is_ab=%d first_is_a=%d", arr[0][1] == 'b', arr[0][1] == 0);
		return;
	}
	case 8: {
		char *arr[2] = { "a", "ab" };
		radixsort((const unsigned char **)arr, 2, NULL, 0xff);
		r("first_is_ab=%d first_is_a=%d", arr[0][1] == 'b', arr[0][1] == 0);
		return;
	}
	case 9: {
		int keys[5] = { 1, 2, 2, 2, 3 };
		int *p = bsearch(&(int){2}, keys, 5, sizeof keys[0], s2icmp);
		r("found=%d val2=%d", p != NULL, p && *p == 2);
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: search corners 2 ---------------- */

static void
case_search2(int i)
{
	ENTRY e, *p;
	switch (i) {
	case 0:
		r("create=%d", hcreate(8));
		e.key = strdup("k1"); e.data = strdup("v1");
		p = hsearch(e, ENTER);
		r(" enter=%d", p != NULL);
		e.key = "k1"; e.data = NULL;
		p = hsearch(e, FIND);
		r(" find=%d data=%s", p != NULL, p ? (char *)p->data : "-");
		e.key = "missing";
		p = hsearch(e, FIND);
		r(" missing=%d", p != NULL);
		hdestroy();
		return;
	case 1:
		r("create=%d", hcreate(8));
		e.key = strdup("pre"); e.data = strdup("vp");
		p = hsearch(e, ENTER);
		r(" enter=%d", p != NULL);
		e.key = "pre";
		p = hsearch(e, FIND);
		r(" find=%d", p && strcmp((char *)p->data, "vp") == 0);
		hdestroy();
		return;
	case 2:
		r("c1=%d", hcreate(8));
		r(" c2=%d", hcreate(8));
		hdestroy();
		r(" c3=%d", hcreate(8));
		hdestroy();
		return;
	case 3: {
		void *root = NULL;
		int keys[7] = { 5, 3, 8, 1, 4, 9, 7 };
		int j, look = 1;
		for (j = 0; j < 7; j++)
			tsearch(&keys[j], &root, tree_cmp);
		r("del_leaf=%d", tdelete(&look, &root, tree_cmp) != NULL);
		r(" again_null=%d", tdelete(&look, &root, tree_cmp) == NULL);
		r(" find1=%d find5=%d", tfind(&look, &root, tree_cmp) != NULL,
		    tfind(&(int){5}, &root, tree_cmp) != NULL);
		return;
	}
	case 4: {
		int arr[4] = { 0, 0, 0, 0 };
		size_t n = 0;
		int k1 = 30, k2 = 10, *q;
		q = lsearch(&k1, arr, &n, sizeof arr[0], tree_cmp);
		r("ins1=%d n=%zu idx=%d", q != NULL && *q == 30, n, q ? (int)(q - arr) : -1);
		q = lsearch(&k2, arr, &n, sizeof arr[0], tree_cmp);
		r(" ins2_n=%zu", n);
		q = lfind(&k1, arr, &n, sizeof arr[0], tree_cmp);
		r(" find=%d", q && *q == 30);
		return;
	}
	case 5: {
		int arr[5] = { 10, 20, 30, 40, 0 };
		size_t n = 4;
		int key = 99, j;
		int *q = lsearch(&key, arr, &n, sizeof arr[0], tree_cmp);
		r("ins_end=%d n=%zu", q == &arr[4] || (q && *q == 99), n);
		for (j = 0; j < (int)n && j < 4; j++)
			r(" %d", arr[j]);
		r(" last99=%d", n == 5 && arr[4] == 99);
		return;
	}
	case 6: {
		int arr[3] = { 7, 8, 9 };
		size_t n = 3;
		int key = 7;
		int *q = lsearch(&key, arr, &n, sizeof arr[0], tree_cmp);
		r("dup_idx=%d n=%zu", q ? (int)(q - arr) : -1, n);
		return;
	}
	case 7: {
		static char keys[16][8], vals[16][8];
		int j, ok = 0;
		r("create=%d", hcreate(4));
		for (j = 0; j < 16; j++) {
			snprintf(keys[j], sizeof keys[j], "k%d", j);
			snprintf(vals[j], sizeof vals[j], "v%d", j);
			e.key = keys[j]; e.data = vals[j];
			hsearch(e, ENTER);
		}
		for (j = 0; j < 16; j++) {
			e.key = keys[j];
			p = hsearch(e, FIND);
			if (p && strcmp((char *)p->data, vals[j]) == 0)
				ok++;
		}
		r(" found=%d", ok);
		return;
	}
	case 8:
		r("create=%d", hcreate(8));
		e.key = strdup("a"); e.data = strdup("va");
		hsearch(e, ENTER);
		hdestroy();
		r(" c2=%d", hcreate(8));
		e.key = strdup("a"); e.data = strdup("vb");
		p = hsearch(e, ENTER);
		r(" enter=%d data=%s", p != NULL, p ? (char *)p->data : "-");
		hdestroy();
		return;
	case 9: {
		int arr[4] = { 1, 2, 3, 0 };
		size_t n = 0;
		int key = 2;
		int *q = lfind(&key, arr, &n, sizeof arr[0], tree_cmp);
		r("empty_null=%d n=%zu", q == NULL, n);
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: dbm corners 5 ---------------- */

static void
case_dbm5(int i)
{
	char path[PATH_MAX];
	DBM *db = NULL;
	datum key, val, got;
	int k;
	snprintf(path, sizeof path, "%s/d5-%d", c183_wd, i);
	switch (i) {
	case 0:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); break; }
		key.dptr = "rk"; key.dsize = 2; val.dptr = "rv"; val.dsize = 2;
		k = dbm_store(db, key, val, DBM_REPLACE);
		got = dbm_fetch(db, key);
		r("replace_new=%d dsize=%d", k, got.dsize);
		break;
	case 1:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "k"; key.dsize = 1; val.dptr = "v1"; val.dsize = 2;
		dbm_store(db, key, val, DBM_INSERT);
		val.dptr = "v222"; val.dsize = 4;
		k = dbm_store(db, key, val, DBM_REPLACE);
		got = dbm_fetch(db, key);
		r("replace=%d dsize=%d", k, got.dsize);
		break;
	case 2:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "nope"; key.dsize = 4;
		k = dbm_delete(db, key);
		r("del_missing=%d err=%d", k, dbm_error(db) != 0);
		break;
	case 3:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); break; }
		got = dbm_firstkey(db);
		r("first_null=%d dsize=%d err=%d", got.dptr == NULL, got.dsize, dbm_error(db) != 0);
		break;
	case 4: {
		struct stat st;
		int fd;
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); break; }
		fd = dbm_dirfno(db);
		r("fd_nonneg=%d isreg=%d", fd >= 0, fd >= 0 && fstat(fd, &st) == 0 && S_ISREG(st.st_mode));
		break;
	}
	case 5: {
		static const char kk[5] = { 'a', '\n', 'b', '\t', 'c' };
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = (char *)kk; key.dsize = 5; val.dptr = "vv"; val.dsize = 2;
		k = dbm_store(db, key, val, DBM_INSERT);
		got = dbm_fetch(db, key);
		r("store=%d eq=%d dsize=%d", k, got.dptr && got.dsize == 2 && memcmp(got.dptr, "vv", 2) == 0, got.dsize);
		break;
	}
	case 6: {
		char names[2][8];
		int cnt = 0, j;
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "zz"; key.dsize = 2; val.dptr = "1"; val.dsize = 1;
		dbm_store(db, key, val, DBM_INSERT);
		key.dptr = "aa"; dbm_store(db, key, val, DBM_INSERT);
		key.dptr = "mm"; dbm_store(db, key, val, DBM_INSERT);
		key.dptr = "zz"; key.dsize = 2;
		dbm_delete(db, key);
		for (got = dbm_firstkey(db); got.dptr && cnt < 2; got = dbm_nextkey(db)) {
			memset(names[cnt], 0, sizeof names[cnt]);
			memcpy(names[cnt], got.dptr, got.dsize < 7 ? got.dsize : 7);
			cnt++;
		}
		(void)j;
		r("cnt=%d", cnt);
		if (cnt == 2) {
			const char *a = names[0], *b = names[1];
			if (strcmp(a, b) > 0) { const char *tmp = a; a = b; b = tmp; }
			r(" %s %s", a, b);
		}
		break;
	}
	case 7: {
		static char big[8192];
		int j, sum = 0;
		for (j = 0; j < (int)sizeof big; j++) big[j] = (char)(j % 251);
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "big"; key.dsize = 3; val.dptr = big; val.dsize = sizeof big;
		k = dbm_store(db, key, val, DBM_INSERT);
		got = dbm_fetch(db, key);
		if (got.dptr) for (j = 0; j < got.dsize; j++) sum += (unsigned char)got.dptr[j];
		r("store=%d dsize=%d sum=%d", k, got.dsize, sum);
		break;
	}
	case 8:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "k"; key.dsize = 1; val.dptr = "v"; val.dsize = 1;
		dbm_store(db, key, val, DBM_INSERT);
		dbm_close(db); db = NULL;
		db = dbm_open(path, O_RDONLY, 0);
		if (!db) { r("ro_open_null errno=%d", errno); break; }
		k = dbm_store(db, key, val, DBM_INSERT);
		r("ro_store=%d err=%d", k, dbm_error(db) != 0);
		break;
	case 9:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "a"; key.dsize = 1; val.dptr = "one"; val.dsize = 3;
		dbm_store(db, key, val, DBM_INSERT);
		key.dptr = "aa"; key.dsize = 2; val.dptr = "two"; val.dsize = 3;
		dbm_store(db, key, val, DBM_INSERT);
		key.dptr = "a"; key.dsize = 1;
		got = dbm_fetch(db, key);
		r("a_is_one=%d dsize=%d", got.dptr && got.dsize == 3 && got.dptr[0] == 'o', got.dsize);
		break;
	case 10:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "only"; key.dsize = 4; val.dptr = "1"; val.dsize = 1;
		dbm_store(db, key, val, DBM_INSERT);
		got = dbm_firstkey(db);
		got = dbm_nextkey(db);
		r("past_null=%d", got.dptr == NULL);
		got = dbm_nextkey(db);
		r(" past2_null=%d err=%d", got.dptr == NULL, dbm_error(db) != 0);
		break;
	case 11:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "gone"; key.dsize = 4; val.dptr = "1"; val.dsize = 1;
		dbm_store(db, key, val, DBM_INSERT);
		key.dptr = "stay"; key.dsize = 4; val.dptr = "2"; val.dsize = 1;
		dbm_store(db, key, val, DBM_INSERT);
		key.dptr = "gone"; key.dsize = 4;
		dbm_delete(db, key);
		got = dbm_fetch(db, key);
		r("gone_null=%d err=%d", got.dptr == NULL, dbm_error(db) != 0);
		dbm_clearerr(db);
		key.dptr = "stay"; key.dsize = 4;
		got = dbm_fetch(db, key);
		r(" stay_dsize=%d err_after=%d", got.dsize, dbm_error(db) != 0);
		break;
	default: r("nocase");
	}
	if (db) dbm_close(db);
}

/* ---------------- C230: fts corners 5 ---------------- */

static void
case_fts5(int i)
{
	FTS *ft;
	FTSENT *e;
	char *argv[3];
	int cnt, seen;
	if (!mkcase()) { r("mkcase failed"); return; }
	mkdir("t", 0755); touch("t/aa"); touch("t/bb");
	mkdir("t/sub", 0755); touch("t/sub/cc");
	mkdir("t/sub/deep", 0755); touch("t/sub/deep/dd");
	symlink("sub", "t/slink");
	symlink("aa", "t/flink");
	argv[2] = NULL;
	switch (i) {
	case 0:
		argv[0] = "t/slink"; argv[1] = "t/aa";
		ft = fts_open(argv, FTS_PHYSICAL | FTS_COMFOLLOW, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; seen = 0;
		while ((e = fts_read(ft)) != NULL && cnt < 30) {
			cnt++;
			if (strcmp(e->fts_name, "cc") == 0) seen = 1;
		}
		r("n=%d seen_cc=%d", cnt, seen);
		fts_close(ft);
		break;
	case 1:
		symlink("..", "t/sub/loop");
		argv[0] = "t";
		ft = fts_open(argv, FTS_LOGICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; seen = 0;
		while ((e = fts_read(ft)) != NULL && cnt < 40) {
			cnt++;
			if (strcmp(e->fts_name, "loop") == 0) seen = e->fts_info;
		}
		r("n=%d loop_info=%d", cnt, seen);
		fts_close(ft);
		break;
	case 2:
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; seen = 0;
		while ((e = fts_read(ft)) != NULL && cnt < 30) {
			cnt++;
			if (strcmp(e->fts_name, "aa") == 0)
				seen = strncmp(e->fts_path, "t/", 2) == 0;
		}
		r("n=%d aa_tprefix=%d", cnt, seen);
		fts_close(ft);
		break;
	case 3:
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		e = fts_read(ft);
		{
			FTSENT *ch = e ? fts_children(ft, 0) : NULL;
			cnt = 0;
			while (ch && cnt < 20) { cnt++; ch = ch->fts_link; }
		}
		r("children=%d", cnt);
		while ((e = fts_read(ft)) != NULL) { }
		fts_close(ft);
		break;
	case 4:
		argv[0] = "t/sub/deep";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; seen = 0;
		while ((e = fts_read(ft)) != NULL) {
			cnt++;
			if (strcmp(e->fts_name, "dd") == 0) seen = 1;
		}
		r("n=%d seen_dd=%d", cnt, seen);
		fts_close(ft);
		break;
	case 5:
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; seen = 0;
		while ((e = fts_read(ft)) != NULL && cnt < 30) {
			cnt++;
			if (strcmp(e->fts_name, "sub") == 0) {
				seen = 1;
				fts_set(ft, e, FTS_SKIP);
			}
			if (strcmp(e->fts_name, "cc") == 0) seen = 99;
		}
		r("n=%d seen_sub=%d", cnt, seen);
		fts_close(ft);
		break;
	case 6:
		argv[0] = "t/aa"; argv[1] = "t/aa";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0;
		while ((e = fts_read(ft)) != NULL) cnt++;
		r("dup_root_n=%d", cnt);
		fts_close(ft);
		break;
	case 7:
		argv[0] = "t/flink";
		ft = fts_open(argv, FTS_LOGICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		e = fts_read(ft);
		r("info=%d name_flink=%d", e ? e->fts_info : -1, e && strcmp(e->fts_name, "flink") == 0);
		r(" next_null=%d", fts_read(ft) == NULL);
		fts_close(ft);
		break;
	case 8:
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		seen = 0; cnt = 0;
		while ((e = fts_read(ft)) != NULL && cnt < 30) {
			cnt++;
			if (strcmp(e->fts_name, "slink") == 0) seen = e->fts_info;
		}
		r("slink_info=%d is_sl=%d", seen, seen == FTS_SL);
		fts_close(ft);
		break;
	case 9: {
		FTSENT *ch;
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		e = fts_read(ft);
		ch = e ? fts_children(ft, 0) : NULL;
		r("first_child_nonnull=%d", ch != NULL);
		while ((e = fts_read(ft)) != NULL) { }
		fts_close(ft);
		break;
	}
	default: r("nocase");
	}
}

/* ---------------- C230: getdate corners 4 ---------------- */

static void
case_getdate4(int i)
{
	char path[PATH_MAX];
	struct tm *tm;
	FILE *f;
	const char *input = "2020-01-01";
	const char *tmpl = "%Y-%m-%d";
	snprintf(path, sizeof path, "%s/gd4-%d", c183_wd, i);
	switch (i) {
	case 0: tmpl = "%A %Y-%m-%d"; input = "Wednesday 2020-01-01"; break;
	case 1: tmpl = "%b %d %Y"; input = "Feb 29 2020"; break;
	case 2: tmpl = "%h %d %Y"; input = "Feb 29 2020"; break;
	case 3: tmpl = "%D"; input = "02/29/20"; break;
	case 4: tmpl = "%R"; input = "13:14"; break;
	case 5: tmpl = "%T %z"; input = "13:14:15 +0530"; break;
	case 6: tmpl = "%s %z"; input = "0 +0000"; break;
	case 7: tmpl = "%I %p"; input = "12 pm"; break;
	default: r("nocase"); return;
	}
	f = fopen(path, "w");
	fputs(tmpl, f); fputc('\n', f); fclose(f);
	setenv("DATEMSK", path, 1);
	setenv("TZ", "UTC0", 1); tzset();
	getdate_err = 0;
	tm = getdate(input);
	if (!tm) { r("null err=%d", getdate_err); return; }
	if (i == 4) { r("H=%d M=%d", tm->tm_hour, tm->tm_min); return; }
	if (i == 5) { r("H=%d M=%d S=%d gmtoff=%ld", tm->tm_hour, tm->tm_min, tm->tm_sec, (long)tm->tm_gmtoff); return; }
	if (i == 6) { r("H=%d M=%d S=%d gmtoff=%ld", tm->tm_hour, tm->tm_min, tm->tm_sec, (long)tm->tm_gmtoff); return; }
	if (i == 7) { r("H=%d", tm->tm_hour); return; }
	r("y=%d m=%d d=%d wd=%d yd=%d", tm->tm_year, tm->tm_mon, tm->tm_mday, tm->tm_wday, tm->tm_yday);
}

/* ---------------- C230: termios corners 4 ---------------- */

static void
case_tio4(int i)
{
	struct termios tio, tio2;
	int m, s, k;
	if (openpty(&m, &s, NULL, NULL, NULL) != 0) { r("openpty=-1 errno=%d", errno); return; }
	memset(&tio, 0, sizeof tio); memset(&tio2, 0, sizeof tio2);
	switch (i) {
	case 0:
		k = tcgetattr(s, &tio);
		r("k=%d icrnl=%d opost=%d icanon=%d echo=%d isig=%d", k,
		    (tio.c_iflag & ICRNL) != 0, (tio.c_oflag & OPOST) != 0,
		    (tio.c_lflag & ICANON) != 0, (tio.c_lflag & ECHO) != 0, (tio.c_lflag & ISIG) != 0);
		break;
	case 1:
		tcgetattr(s, &tio);
		k = cfsetspeed(&tio, B38400);
		r("k=%d is=%d os=%d", k, cfgetispeed(&tio) == B38400, cfgetospeed(&tio) == B38400);
		break;
	case 2: {
		char buf[64];
		memset(buf, 'Q', sizeof buf);
		k = ttyname_r(s, buf, 8);
		r("k=%d errno_eq_ret=%d b0=%d", k, k == ERANGE, (unsigned char)buf[0]);
		break;
	}
	case 3: {
		char buf[64];
		memset(buf, 0, sizeof buf);
		k = ttyname_r(s, buf, sizeof buf);
		r("k=%d pfx=%d", k, strncmp(buf, "/dev/", 5) == 0);
		break;
	}
	case 4:
		tcgetattr(s, &tio);
		tio.c_cc[VMIN] = 5;
		tio.c_cc[VTIME] = 7;
		k = tcsetattr(s, TCSANOW, &tio);
		tcgetattr(s, &tio2);
		r("k=%d vmin=%d vtime=%d", k, (int)tio2.c_cc[VMIN], (int)tio2.c_cc[VTIME]);
		break;
	case 5:
		tcgetattr(s, &tio);
		tio.c_cflag |= (CS8 | PARENB);
		k = tcsetattr(s, TCSANOW, &tio);
		tcgetattr(s, &tio2);
		r("k=%d cs8=%d parenb=%d", k, (tio2.c_cflag & CS8) == CS8, (tio2.c_cflag & PARENB) != 0);
		break;
	case 6:
		k = tcflow(s, TCOOFF);
		k += tcflow(s, TCOON);
		r("sum=%d", k);
		break;
	case 7:
		r("sendbreak0=%d", tcsendbreak(s, 0));
		break;
	default: r("nocase");
	}
	close(m); close(s);
}

/* ---------------- C230: syslog corners 5 ---------------- */

static void
case_syslog5(int i)
{
	int k, k2;
	switch (i) {
	case 0:
		k = setlogmask(LOG_MASK(LOG_ERR) | LOG_MASK(LOG_CRIT));
		k2 = setlogmask(0);
		r("prev_is_ff=%d combined_cur=%d", (unsigned)k == 0xFF, k2 == (LOG_MASK(LOG_ERR) | LOG_MASK(LOG_CRIT)));
		(void)k;
		break;
	case 1:
		r("upto_debug_ff=%d mask_emerg=%d", LOG_UPTO(LOG_DEBUG) == 0xff, LOG_MASK(LOG_EMERG) == 1);
		break;
	case 2:
		k = setlogmask((int)0xffffffff);
		k2 = setlogmask(0);
		r("cur_all=%d prev0=%d", (unsigned)k2 == 0xffffffffu, k == 0xFF);
		break;
	case 3:
		closelog();
		openlog(NULL, LOG_PID, LOG_USER);
		k = setlogmask(0);
		r("after_reopen_prev_nonzero=%d", k != 0);
		closelog();
		break;
	case 4:
		k = setlogmask(LOG_UPTO(LOG_EMERG));
		k2 = setlogmask(0);
		r("cur_eq=%d prev_is_ff=%d", k2 == LOG_MASK(LOG_EMERG), (unsigned)k == 0xFF);
		break;
	case 5:
		openlog("C230", LOG_CONS | LOG_NDELAY | LOG_PID, LOG_DAEMON);
		syslog(LOG_ERR, "C230 probe");
		k = setlogmask(0);
		r("mask_is_ff=%d", (unsigned)k == 0xFF);
		closelog();
		break;
	default: r("nocase");
	}
}


/* ---------------- C230: stdio corners 8 ---------------- */

static void
case_stdio8(int i)
{
	char b[128], path[PATH_MAX];
	char *line = NULL;
	size_t cap = 0, n;
	FILE *f;
	int k, k2, fd;
	memset(b, 0, sizeof b);
	snprintf(path, sizeof path, "%s/st8-%d", c183_wd, i);
	switch (i) {
	case 0:
		f = tmpfile();
		r("wide1=%d", fwide(f, 1));
		r(" wide0_after=%d", fwide(f, 0));
		r(" byte_after=%d", fwide(f, -1));
		fclose(f);
		break;
	case 1:
		f = tmpfile();
		fputc('x', f);
		r("wide_neg=%d", fwide(f, -1));
		r(" wide_pos=%d", fwide(f, 1));
		fclose(f);
		break;
	case 2:
		if (!setlocale(LC_CTYPE, "en_US.UTF-8")) { r("SKIP no en_US.UTF-8"); return; }
		f = tmpfile();
		k = fputws(L"hi", f);
		r("putws=%d wide=%d", k, fwide(f, 0));
		rewind(f);
		k = fgetwc(f);
		r(" getwc=%d", k == L'h');
		fclose(f);
		break;
	case 3:
		f = tmpfile();
		fputs("abc", f);
		fflush(f);
		k = fpurge(f);
		r("purge=%d tell=%d", k, (int)ftell(f));
		k = fputc('z', f);
		rewind(f);
		r(" put=%d first=%d", k, fgetc(f));
		fclose(f);
		break;
	case 4:
		f = tmpfile();
		fputs("ab", f);
		rewind(f);
		k = fgetc(f);
		k2 = fpurge(f);
		r("read=%d purge=%d next_is_eof=%d tell=%d", k,
		    k2, fgetc(f) == EOF, (int)ftell(f));
		fclose(f);
		break;
	case 5:
		r("fflush_null=%d", fflush(NULL) == 0);
		break;
	case 6:
		f = tmpfile();
		k = setvbuf(f, NULL, _IONBF, 0);
		k2 = setvbuf(f, NULL, _IOFBF, 64);
		r("mode_nb=%d mode_fb=%d", k, k2);
		fclose(f);
		break;
	case 7:
		f = tmpfile();
		k = setvbuf(f, b, _IOFBF, 1);
		fputs("xy", f);
		r("set=%d tell_after_write=%d", k, (int)ftell(f));
		fflush(f);
		r(" tell_after_flush=%d", (int)ftell(f));
		fclose(f);
		break;
	case 8:
		fd = open(path, O_RDONLY | O_CREAT | O_TRUNC, 0644);
		if (fd < 0) { r("fd=-1 errno=%d", errno); break; }
		f = fdopen(fd, "w");
		r("fdopen_w_on_rdonly=%d", f != NULL);
		if (f) fclose(f); else close(fd);
		break;
	case 9:
		f = tmpfile();
		flockfile(f);
		flockfile(f);
		k = ftrylockfile(f);
		r("try_nested=%d", k);
		funlockfile(f);
		funlockfile(f);
		k2 = ftrylockfile(f);
		r(" try_after_unlocks=%d", k2);
		if (k2 == 0) funlockfile(f);
		fclose(f);
		break;
	case 10:
		f = tmpfile();
		fputs("ab", f);
		k = fseeko(f, 100, SEEK_SET);
		k2 = fputc('x', f);
		fflush(f);
		r("seek=%d put=%d size=%ld", k, k2, (long)ftello(f));
		rewind(f);
		n = fread(b, 1, sizeof b, f);
		r(" n=%zu b0x=%d b100=%d", n, b[0] == 'a' && b[1] == 'b', b[100] == 'x');
		fclose(f);
		break;
	case 11: {
		char *p = tmpnam(NULL);
		r("nonnull=%d has_tmpdot=%d len_gt10=%d", p != NULL,
		    p && strstr(p, "tmp.") != NULL, p && strlen(p) > 10);
		break;
	}
	case 12:
		f = tmpfile();
		fputs("one two three", f);
		rewind(f);
		k = (int)getdelim(&line, &cap, ' ', f);
		k2 = (int)getdelim(&line, &cap, ' ', f);
		r("k1=%d k2=%d cap_ge=%d", k, k2, cap >= 8);
		hexshow("line2", line, k2 > 0 ? (size_t)k2 : 0);
		free(line);
		fclose(f);
		break;
	case 13:
		f = tmpfile();
		fputs("ab", f);
		rewind(f);
		k = ungetc('Z', f);
		k2 = fgetc(f);
		r("unget=%d got=%d then=%d", k, k2, fgetc(f));
		fclose(f);
		break;
	case 14:
		if (!setlocale(LC_CTYPE, "en_US.UTF-8")) { r("SKIP no en_US.UTF-8"); return; }
		f = tmpfile();
		k = fputwc(L'\xe9', f);
		r("putwc_ok=%d errno0=%d", k == L'\xe9', errno == 0);
		rewind(f);
		k2 = fgetwc(f);
		r(" got_e9=%d wide_state=%d", k2 == L'\xe9', fwide(f, 0));
		fclose(f);
		break;
	case 15:
		f = fdopen(dup(STDIN_FILENO), "r");
		k = isatty(fileno(f));
		r("fdopen_dup_stdin_nonnull=%d isatty_pipe_devnull=%d", f != NULL, k == 0);
		if (f) fclose(f);
		break;
	default: r("nocase");
	}
}

/* ---------------- C230: printf corners 7 ---------------- */

static void
case_pf7(int i)
{
	char b[1024];
	int n;
	memset(b, 0, sizeof b);
	switch (i) {
	case 0: n = snprintf(b, sizeof b, "%#.0f|%#.0f|%#g", 1.0, 0.0, 100.0); r("n=%d out=%s", n, esc(b)); return;
	case 1: n = snprintf(b, sizeof b, "%.20a", ldexp(1.0, -1074)); r("n=%d out=%s", n, esc(b)); return;
	case 2: n = snprintf(b, sizeof b, "%A|%A|%a", INFINITY, NAN, -INFINITY); r("n=%d out=%s", n, esc(b)); return;
	case 3: n = snprintf(b, sizeof b, "%.0f|%.0f|%.0f|%.1f", 2.5, 3.5, 9.5, 0.25); r("n=%d out=%s", n, esc(b)); return;
	case 4: n = snprintf(b, sizeof b, "[%.3s][%.0s][%10.3s]", "abcdef", "abcdef", "abcdef"); r("n=%d out=%s", n, esc(b)); return;
	case 5:
		memset(b, 'Q', sizeof b);
		n = snprintf(b, sizeof b, "a%cb", 0);
		r("n=%d", n);
		hexshow("buf", b, 3);
		return;
	case 6: n = snprintf(b, sizeof b, "%+d|% d|%08.3d|%-+8d|", -42, -42, -42, 42); r("n=%d out=%s", n, esc(b)); return;
	case 7: n = snprintf(b, sizeof b, "%hhd|%hhu|%hhd", 200, 70000, -200); r("n=%d out=%s", n, esc(b)); return;
	case 8: n = snprintf(b, sizeof b, "%p", (void *)0x1234); r("n=%d out=%s", n, esc(b)); return;
	case 9: {
		int cnt = -1;
		n = snprintf(b, sizeof b, "%5d%nX", 7, &cnt);
		r("n=%d cnt=%d out=%s", n, cnt, esc(b));
		return;
	}
	case 10: n = snprintf(b, sizeof b, "%*.*f|%*.*f", -12, 2, 1.5, 8, -1, 1.25); r("n=%d out=%s", n, esc(b)); return;
	case 11: n = snprintf(b, sizeof b, "%1$d %1$d %2$d", 7, 9); r("n=%d out=%s", n, esc(b)); return;
	case 12:
		b[0] = 'Q';
		n = snprintf(b, 1, "abcdef");
		r("n=%d b0nul=%d", n, b[0] == 0);
		return;
	case 13:
		n = snprintf(NULL, 0, "abc %d", 42);
		r("n=%d", n);
		return;
	case 14: n = snprintf(b, sizeof b, "[%#x][%#o][%#X]", 0, 0, 255); r("n=%d out=%s", n, esc(b)); return;
	case 15: n = snprintf(b, sizeof b, "%.20e|%.20f", -0.0, 0.1); r("n=%d out=%s", n, esc(b)); return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: scanf corners 8 ---------------- */

static void
case_sc8(int i)
{
	char s[64], s2[64];
	int d = -99, n1 = -1, ret;
	double f = -99;
	char *alloc = NULL;
	void *p = (void *)1;
	memset(s, 'Q', sizeof s); s[sizeof s - 1] = 0;
	memset(s2, 0, sizeof s2);
	switch (i) {
	case 0:
		ret = sscanf("0x1p4", "%a", &f);
		r("ret=%d is16=%d", ret, f == 16.0);
		return;
	case 1:
		ret = sscanf("5e-324", "%le", &f);
		r("ret=%d sub_pos=%d tiny=%d", ret, f > 0, f < 1e-300);
		return;
	case 2:
		ret = sscanf("hi there", "%ms", &alloc);
		r("ret=%d val=%s", ret, alloc ? esc(alloc) : "(null)");
		free(alloc);
		return;
	case 3: {
		FILE *tf = tmpfile();
		long before, after;
		fputs("abcdef", tf);
		rewind(tf);
		before = ftell(tf);
		ret = fscanf(tf, "%3s%n", s, &n1);
		after = ftell(tf);
		r("ret=%d s=%s n=%d pos=%ld,%ld", ret, esc(s), n1, before, after);
		fclose(tf);
		return;
	}
	case 4:
		ret = sscanf("abc1", "%[a-z]%n", s, &n1);
		r("ret=%d s=%s n=%d", ret, esc(s), n1);
		ret = sscanf("a,b", "%[^,]", s2);
		r(" ret2=%d s2=%s", ret, esc(s2));
		return;
	case 5:
		memset(s, 0, sizeof s);
		ret = sscanf("abcd", "%2c%1c", s, s2);
		r("ret=%d", ret);
		hexshow("a", s, 2);
		hexshow("b", s2, 1);
		return;
	case 6:
		ret = sscanf("0x1234", "%p", &p);
		r("ret=%d eq=%d", ret, p == (void *)0x1234);
		{
			void *p2 = (void *)1;
			ret = sscanf("(nil)", "%p", &p2);
			r(" nil_ret=%d isnull=%d", ret, p2 == NULL);
		}
		return;
	case 7:
		ret = sscanf("010", "%i", &d);
		r("ret=%d d8=%d", ret, d == 8);
		d = -99; s[0] = 0;
		ret = sscanf("0b101", "%i%c", &d, s);
		r(" ret2=%d d=%d c=%c", ret, d, s[0]);
		return;
	case 8: {
		unsigned u = 0;
		ret = sscanf("-1", "%u", &u);
		r("ret=%d max=%d", ret, u == UINT_MAX);
		return;
	}
	case 9:
		ret = sscanf("inf", "%lf", &f);
		r("inf_ret=%d isinf=%d sign_pos=%d", ret, isinf(f) != 0, f > 0);
		ret = sscanf("NAN", "%lf", &f);
		r(" nan_ret=%d isnan=%d", ret, isnan(f) != 0);
		return;
	case 10:
		ret = sscanf("", "%d", &d);
		r("empty_is_eof=%d ret=%d", ret == EOF, ret);
		return;
	case 11:
		ret = sscanf("   ", "%d", &d);
		r("ws_is_eof=%d ret=%d", ret == EOF, ret);
		return;
	case 12:
		ret = sscanf("12 34", "%d%n%d", &d, &n1, &d);
		r("ret=%d d_last=%d n=%d", ret, d, n1);
		return;
	case 13:
		ret = sscanf("12345", "%2d%2d", &d, &d);
		r("ret=%d last=%d", ret, d);
		d = -99;
		ret = sscanf("12345", "%2d%d", &d, &n1);
		r(" ret2=%d first=%d second=%d", ret, d, n1);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: multibyte corners 7 ---------------- */

static void
case_mb7(int i)
{
	mbstate_t st;
	wchar_t wc = 0;
	char buf[64];
	wchar_t ws[16];
	const char *src;
	const wchar_t *wsrc;
	size_t k;
	if (setlocale(LC_CTYPE, "en_US.UTF-8") == NULL) { r("SKIP no en_US.UTF-8"); return; }
	memset(&st, 0, sizeof st);
	memset(buf, 0, sizeof buf);
	memset(ws, 0, sizeof ws);
	switch (i) {
	case 0:
		r("b00=%lx b1f_ok=%d b7f=%lx b80=%lx",
		    (unsigned long)btowc(0), btowc(0x1f) == 0x1f,
		    (unsigned long)btowc(0x7f), btowc(0x80) == (wint_t)WEOF);
		return;
	case 1:
		r("bff=%lx b100=%lx b10ffff=%lx",
		    (unsigned long)btowc(0xff), (unsigned long)btowc(0x100),
		    (unsigned long)btowc(0x10ffff));
		return;
	case 2:
		r("w00=%d w7f=%d w80=%d wff=%d w100=%d",
		    wctob(0), wctob(0x7f), wctob(0x80), wctob(0xe9), wctob(0x100));
		return;
	case 3: {
		wchar_t bad[3] = { 0xD800, 0x110000, 0x7fffffff };
		int j;
		for (j = 0; j < 3; j++) {
			errno = 0;
			k = wcrtomb(buf, bad[j], &st);
			r(" j%d_neg1=%d errno=%d", j, (ssize_t)k == -1, errno);
		}
		return;
	}
	case 4:
		errno = 0;
		k = mbrtowc(&wc, "\xf8\x88\x80\x80\x80", 5, &st);
		r("fivebyte_neg1=%d errno=%d", (ssize_t)k == -1, errno);
		return;
	case 5: {
		mbstate_t s1, s2, s3, s4;
		memset(&s1, 0, sizeof s1); memset(&s2, 0, sizeof s2);
		memset(&s3, 0, sizeof s3); memset(&s4, 0, sizeof s4);
		r("p1=%d p2=%d p3=%d full=%d",
		    mbrlen("\xf0", 1, &s1) == (size_t)-2,
		    mbrlen("\xf0\x9f", 2, &s2) == (size_t)-2,
		    mbrlen("\xf0\x9f\x98", 3, &s3) == (size_t)-2,
		    mbrlen("\xf0\x9f\x98\x80", 4, &s4) == 4);
		return;
	}
	case 6:
		src = "a\xc3\xa9zz";
		memset(ws, 0, sizeof ws);
		k = mbsnrtowcs(ws, &src, 4, 2, &st);
		r("ret=%lld off=%ld", (long long)(ssize_t)k, (long)(src - "a\xc3\xa9zz"));
		wp(ws, 2);
		return;
	case 7:
		src = "a\xc3\xa9";
		k = mbsnrtowcs(NULL, &src, 3, 0, &st);
		r("count_ret=%lld src_off=%ld src_null=%d", (long long)(ssize_t)k,
		    src ? (long)(src - "a\xc3\xa9") : -1L, src == NULL);
		return;
	case 8:
		wsrc = L"a\xe9zzz";
		memset(buf, 0, sizeof buf);
		k = wcsnrtombs(buf, &wsrc, 4, 3, &st);
		r("ret=%lld off=%ld", (long long)(ssize_t)k, (long)(wsrc - L"a\xe9zzz"));
		hexshow("buf", buf, 3);
		return;
	case 9:
		k = wcrtomb(NULL, 0xe9, &st);
		r("nullbuf_ret=%lld", (long long)(ssize_t)k);
		return;
	case 10:
		errno = 0;
		k = mbrtowc(&wc, "\xff", 1, &st);
		r("bad_neg1=%d", (ssize_t)k == -1);
		memset(&st, 0, sizeof st);
		k = mbrtowc(&wc, "a", 1, &st);
		r(" a_after=%lld wc=%lx", (long long)(ssize_t)k, (unsigned long)wc);
		return;
	case 11:
		wsrc = L"abc";
		memset(buf, 0, sizeof buf);
		k = wcsrtombs(buf, &wsrc, 2, &st);
		r("ret=%lld src_off=%ld null_end=%d", (long long)(ssize_t)k,
		    wsrc ? (long)(wsrc - L"abc") : -1L, wsrc == NULL);
		hexshow("buf", buf, 2);
		return;
	case 12:
		k = wcrtomb(buf, 0x1f600, &st);
		r("ret=%lld", (long long)(ssize_t)k);
		hexshow("buf", buf, k == (size_t)-1 ? 0 : k);
		return;
	case 13:
		src = "\xc3\xa9";
		memset(ws, 0, sizeof ws);
		k = mbsrtowcs(ws, &src, 8, &st);
		r("ret=%lld first=%lx end_null=%d", (long long)(ssize_t)k,
		    (unsigned long)ws[0], src == NULL);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: locale corners 7 ---------------- */

static void
case_loc7(int i)
{
	struct lconv *lc;
	locale_t loc;
	char buf[256];
	size_t n;
	switch (i) {
	case 0:
		setlocale(LC_ALL, "C");
		lc = localeconv();
		r("dec=%s thou=%s grp=%s", esc(lc->decimal_point), esc(lc->thousands_sep), esc(lc->grouping));
		return;
	case 1:
		if (!setlocale(LC_ALL, "en_US.UTF-8")) { r("SKIP no en_US.UTF-8"); return; }
		lc = localeconv();
		r("dec=%s thou=%s grp=%s", esc(lc->decimal_point), esc(lc->thousands_sep), esc(lc->grouping));
		return;
	case 2:
		setlocale(LC_ALL, "C");
		r("c_coll_pos=%d", strcoll("a", "B") > 0);
		if (!setlocale(LC_COLLATE, "en_US.UTF-8")) { r(" SKIP"); return; }
		r(" en_coll_neg=%d", strcoll("a", "B") < 0);
		return;
	case 3:
		setlocale(LC_ALL, "C");
		n = strxfrm(buf, "hello", sizeof buf);
		r("len=%zu eq=%d", n, strcmp(buf, "hello") == 0);
		return;
	case 4:
		loc = newlocale(LC_NUMERIC_MASK, "C", NULL);
		if (!loc) { r("null=%d", 1); return; }
		{
			locale_t dup = duplocale(loc);
			r("dup_nonnull=%d", dup != NULL);
			if (dup) {
				const char *q = querylocale(LC_NUMERIC_MASK, dup);
				r(" q=%s", q ? esc(q) : "(null)");
				freelocale(dup);
			}
		}
		freelocale(loc);
		return;
	case 5:
		loc = newlocale(LC_NUMERIC_MASK, "en_US.UTF-8", NULL);
		if (!loc) { r("SKIP no en_US locale"); return; }
		{
			locale_t old = uselocale(loc);
			lc = localeconv();
			r("thou_comma=%d old_nonnull=%d", strcmp(lc->thousands_sep, ",") == 0, old != NULL);
			uselocale(LC_GLOBAL_LOCALE);
		}
		freelocale(loc);
		return;
	case 6:
		errno = 0;
		loc = newlocale(LC_ALL_MASK, "no-such-locale-zz9", NULL);
		r("null=%d errno=%d", loc == NULL, errno);
		if (loc) freelocale(loc);
		return;
	case 7: {
		const char *s;
		loc = newlocale(LC_TIME_MASK, "en_US.UTF-8", NULL);
		if (!loc) { r("SKIP no en_US locale"); return; }
		s = nl_langinfo_l(D_T_FMT, loc);
		r("nonnull=%d len_pos=%d has_space=%d", s != NULL, s && strlen(s) > 0,
		    s && strchr(s, ' ') != NULL);
		freelocale(loc);
		return;
	}
	case 8:
		setlocale(LC_ALL, "C");
		r("sun=%s sunday=%s jan=%s janf=%s", esc(nl_langinfo(ABDAY_1)),
		    esc(nl_langinfo(DAY_1)), esc(nl_langinfo(MON_1)), esc(nl_langinfo(MON_1 + 0) ? nl_langinfo(MON_1) : "-"));
		r(" am=%s pm=%s dfmt=%s tfmt=%s", esc(nl_langinfo(AM_STR)),
		    esc(nl_langinfo(PM_STR)), esc(nl_langinfo(D_FMT)), esc(nl_langinfo(T_FMT)));
		return;
	case 9:
		setlocale(LC_ALL, "C");
		lc = localeconv();
		r("frac=%d intfrac=%d intcurr_empty=%d curr=%s", lc->frac_digits,
		    lc->int_frac_digits, lc->int_curr_symbol[0] == 0, esc(lc->currency_symbol));
		return;
	case 10: {
		const char *s = setlocale(LC_NUMERIC, "C");
		r("ret=%s", s ? esc(s) : "(null)");
		return;
	}
	case 11: {
		locale_t base, derived;
		base = newlocale(LC_TIME_MASK, "en_US.UTF-8", NULL);
		if (!base) { r("SKIP no en_US locale"); return; }
		derived = newlocale(LC_NUMERIC_MASK, "C", base);
		r("derived_nonnull=%d", derived != NULL);
		if (derived) {
			const char *qt = querylocale(LC_TIME_MASK, derived);
			const char *qn = querylocale(LC_NUMERIC_MASK, derived);
			r(" time_is_en=%d num_is_c=%d",
			    qt && strstr(qt, "en_US") != NULL, qn && strcmp(qn, "C") == 0);
			freelocale(derived);
		}
		freelocale(base);
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: iconv corners 8 ---------------- */

static void
case_iconv8(int i)
{
	char out[128], inb[64];
	iconv_t cd;
	char *ip, *op;
	size_t inl, outl, k;
	int e;
	memset(out, 0, sizeof out);
	memset(inb, 0, sizeof inb);
#define IC8_OPEN(to_, from_) do { \
		cd = iconv_open(to_, from_); \
		if (cd == (iconv_t)-1) { r("open=-1 errno=%d", errno); return; } \
	} while (0)
	switch (i) {
	case 0:
		IC8_OPEN("UTF-7", "UTF-8");
		memcpy(inb, "a+\xc3\xa9z", 5);
		ip = inb; inl = 5; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%lld il=%zu out=", (long long)(ssize_t)k, inl);
		r("%s", escb(out, (size_t)(op - out)));
		iconv_close(cd);
		return;
	case 1:
		IC8_OPEN("UTF-8", "UTF-7");
		memcpy(inb, "a+-b", 4);
		ip = inb; inl = 4; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%lld il=%zu out=", (long long)(ssize_t)k, inl);
		r("%s", escb(out, (size_t)(op - out)));
		iconv_close(cd);
		return;
	case 2:
		IC8_OPEN("UTF-32BE", "UTF-32LE");
		memcpy(inb, "A\x00\x00\x00\xe9\x00\x00\x00", 8);
		ip = inb; inl = 8; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%lld il=%zu", (long long)(ssize_t)k, inl);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 3:
		IC8_OPEN("UTF-8", "UCS-2BE");
		memcpy(inb, "\x00A\x00\xe9", 4);
		ip = inb; inl = 4; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%lld il=%zu", (long long)(ssize_t)k, inl);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 4:
		IC8_OPEN("UTF-8", "WINDOWS-1252");
		memcpy(inb, "\x81", 1);
		ip = inb; inl = 1; op = out; outl = sizeof out;
		errno = 0;
		k = iconv(cd, &ip, &inl, &op, &outl);
		e = errno;
		r("k=%lld il=%zu errno=%d", (long long)(ssize_t)k, inl, e);
		iconv_close(cd);
		return;
	case 5:
		IC8_OPEN("UTF-8", "SHIFT-JIS");
		memcpy(inb, "\xff", 1);
		ip = inb; inl = 1; op = out; outl = sizeof out;
		errno = 0;
		k = iconv(cd, &ip, &inl, &op, &outl);
		e = errno;
		r("k=%lld il=%zu errno=%d", (long long)(ssize_t)k, inl, e);
		iconv_close(cd);
		return;
	case 6:
		errno = 0;
		cd = iconv_open("UTF-8", "");
		r("neg1=%d errno=%d", cd == (iconv_t)-1, errno);
		if (cd != (iconv_t)-1) iconv_close(cd);
		return;
	case 7:
		errno = 0;
		cd = iconv_open("", "UTF-8");
		r("neg1=%d errno=%d", cd == (iconv_t)-1, errno);
		if (cd != (iconv_t)-1) iconv_close(cd);
		return;
	case 8:
		IC8_OPEN("UTF-8", "ISO-8859-1");
		memcpy(inb, "\xc3\xa9", 0);
		inb[0] = (char)0xe9;
		ip = inb; inl = 1; op = out; outl = 0;
		errno = 0;
		k = iconv(cd, &ip, &inl, &op, &outl);
		e = errno;
		r("k=%lld il=%zu errno=%d e2big=%d", (long long)(ssize_t)k, inl, e, e == E2BIG);
		iconv_close(cd);
		return;
	case 9:
		IC8_OPEN("UTF-8", "ISO-8859-1");
		ip = inb; inl = 0; op = out; outl = sizeof out;
		errno = 0;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%lld errno=%d out0=%d", (long long)(ssize_t)k, errno, out[0] == 0);
		iconv_close(cd);
		return;
	case 10:
		IC8_OPEN("UTF-8", "UTF-8");
		inb[0] = (char)0xc3;
		ip = inb; inl = 1; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("partial_k=%lld il=%zu", (long long)(ssize_t)k, inl);
		op = out; outl = sizeof out;
		k = iconv(cd, NULL, NULL, &op, &outl);
		r(" reset_k=%lld", (long long)(ssize_t)k);
		ip = inb; inl = 1; op = out; outl = sizeof out;
		inb[0] = 'a';
		k = iconv(cd, &ip, &inl, &op, &outl);
		r(" then_k=%lld first=%d", (long long)(ssize_t)k, out[0]);
		iconv_close(cd);
		return;
	case 11:
		IC8_OPEN("ISO-2022-JP", "UTF-8");
		memcpy(inb, "\xe3\x81\x82", 3);
		ip = inb; inl = 3; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%lld il=%zu", (long long)(ssize_t)k, inl);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 12:
		IC8_OPEN("UTF-8", "EUC-KR");
		memcpy(inb, "\xc7\xd1", 2);
		ip = inb; inl = 2; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%lld il=%zu", (long long)(ssize_t)k, inl);
		hexshow("out", out, (size_t)(op - out));
		iconv_close(cd);
		return;
	case 13:
		IC8_OPEN("US-ASCII//TRANSLIT", "UTF-8");
		memcpy(inb, "\xf0\x9f\x98\x80", 4);
		ip = inb; inl = 4; op = out; outl = sizeof out;
		k = iconv(cd, &ip, &inl, &op, &outl);
		r("k=%lld il=%zu out=", (long long)(ssize_t)k, inl);
		r("%s", escb(out, (size_t)(op - out)));
		iconv_close(cd);
		return;
	default: r("nocase"); return;
	}
#undef IC8_OPEN
}

/* ---------------- C230: regex corners 9 ---------------- */

static void
case_reg9(int i)
{
	regex_t re;
	char ebuf[128];
	int rc;
	switch (i) {
	case 0: regshow8("(a|ab)(c|bcd)", REG_EXTENDED, "abcd", 3, 0); break;
	case 1: regshow8("(a|ab)", REG_EXTENDED, "ab", 2, 0); break;
	case 2: regshow8("a{2,1}", REG_EXTENDED, "aa", 1, 0); break;
	case 3: regshow8("a{,2}", REG_EXTENDED, "aa", 1, 0); break;
	case 4: regshow8("(?P<x>a)", REG_EXTENDED, "a", 1, 0); break;
	case 5: regshow8("[[:alpha:]]+", REG_EXTENDED | REG_ICASE, "123aBc", 1, 0); break;
	case 6: regshowSE("^b", REG_EXTENDED | REG_NEWLINE | REG_STARTEND, "a\nb", 1, 2, 3, 0); break;
	case 7: regshowSE("^b", REG_EXTENDED | REG_NEWLINE | REG_STARTEND, "a\nb", 1, 2, 3, REG_NOTBOL); break;
	case 8: {
		char small[8];
		size_t need0, need1, len5;
		memset(&re, 0, sizeof re);
		rc = regcomp(&re, "(", REG_EXTENDED);
		need0 = regerror(rc, &re, small, 0);
		small[0] = 'Q';
		need1 = regerror(rc, &re, small, 1);
		r("rc=%d need0_pos=%d need1_pos=%d b0nul=%d", rc, need0 > 0, need1 > 0, small[0] == 0);
		memset(small, 0, sizeof small);
		len5 = regerror(rc, &re, small, 5);
		r(" need5_pos=%d small5=%s", len5 > 0, esc(small));
		regfree(&re);
		break;
	}
	case 9: regshow8("\\<foo\\>", 0, "afoo foo.", 1, 0); break;
	case 10: regshow8("a\\{2\\}\\{3\\}", 0, "aaaaaa", 1, 0); break;
	case 11: regshow8("[]a]+", REG_EXTENDED, "]a]b", 1, 0); break;
	case 12: regshow8("[a\\-z]+", REG_EXTENDED, "a-z", 1, 0); break;
	case 13: regshow8("(a)\\1", REG_EXTENDED, "aa", 2, 0); break;
	case 14: regshowSE("b", REG_EXTENDED | REG_NOSUB | REG_STARTEND, "ab", 0, 1, 2, 0); break;
	case 15: regshow8("(a|)", REG_EXTENDED, "b", 2, 0); break;
	default: r("nocase");
	}
}

/* ---------------- C230: glob corners 7 ---------------- */

static void
case_glob7(int i)
{
	glob_t g;
	int rc;
	if (!mkcase()) { r("mkcase failed"); return; }
	touch("a.txt"); touch("b.txt"); touch("c.txt"); touch("a1.txt"); touch("b2.txt");
	touch(".h.txt"); touch(".txt"); touch("a*.txt"); touch("[a].txt");
	mkdir("dd", 0755); touch("dd/in.txt");
	switch (i) {
	case 0: globshow("{a,{b,c}}.txt", GLOB_BRACE, 0); break;
	case 1: globshow("{a,b}*.txt", GLOB_BRACE, 0); break;
	case 2: globshow("**/*.txt", 0, 0); break;
	case 3: globshow("*/", 0, 0); break;
	case 4: globshow("[!a]*.txt", 0, 0); break;
	case 5: globshow("[^a]*.txt", 0, 0); break;
	case 6: globshow("a[.]txt", 0, 0); break;
	case 7: globshow(".*", 0, 0); break;
	case 8:
		memset(&g, 0, sizeof g);
		rc = glob("a.txt/", GLOB_NOCHECK, NULL, &g);
		r("rc=%d n=%zu", rc, g.gl_pathc);
		if (rc == 0 && g.gl_pathc > 0)
			r(" [%zu]=%s", (size_t)0, esc(g.gl_pathv[0]));
		globfree(&g);
		break;
	case 9: globshow("{a..c}.txt", GLOB_BRACE, 0); break;
	case 10: globshow("a\\*.txt", 0, 0); break;
	case 11: globshow("{,a}.txt", GLOB_BRACE, 0); break;
	default: r("nocase");
	}
}

/* ---------------- C230: fnmatch corners 4 ---------------- */

static void
case_fnm4(int i)
{
	switch (i) {
	case 0:
		r("ch=%d e=%d x=%d", fnmatch("[[.ch.]]", "ch", 0),
		    fnmatch("[[.ch.]]", "c", 0), fnmatch("[[.ch.]]", "x", 0));
		return;
	case 1:
		r("e=%d E=%d a=%d", fnmatch("[[=e=]]", "e", 0),
		    fnmatch("[[=e=]]", "E", 0), fnmatch("[[=e=]]", "a", 0));
		return;
	case 2:
		r("trail_bs=%d bs_lit=%d plain=%d", fnmatch("\\", "\\", 0),
		    fnmatch("a\\", "a\\", 0), fnmatch("a\\", "a", 0));
		return;
	case 3:
		r("unterminated=%d litbracket=%d", fnmatch("[", "[", 0),
		    fnmatch("[a", "[a", 0));
		return;
	case 4:
		r("rbracket=%d a=%d b=%d", fnmatch("[]]", "]", 0),
		    fnmatch("[]]", "a", 0), fnmatch("[!]a]", "b", 0));
		return;
	case 5:
		r("bang_a=%d bang_bang=%d", fnmatch("[!]a]", "a", 0),
		    fnmatch("[!]a]", "!", 0));
		return;
	case 6:
		r("extglob_a=%d extglob_lit=%d", fnmatch("@(a|b)", "a", 0),
		    fnmatch("@(a|b)", "@(a|b)", 0));
		return;
	case 7:
		r("ds_ab=%d ds_path=%d ds_slash=%d",
		    fnmatch("a**b", "ab", FNM_PATHNAME),
		    fnmatch("a**b", "axb", FNM_PATHNAME),
		    fnmatch("a**b", "a/x/b", FNM_PATHNAME));
		return;
	case 8:
		r("badrange=%d m=%d", fnmatch("[z-a]", "z", 0),
		    fnmatch("[z-a]", "m", 0));
		return;
	case 9:
		r("class=%d class_no=%d range=%d",
		    fnmatch("[[:digit:]]", "5", 0),
		    fnmatch("[[:digit:]]", "x", 0),
		    fnmatch("[0-9a-f]*", "9z", 0));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: strftime corners 6 ---------------- */

static void
c230_tm6(struct tm *tm, int year, int mon, int mday, int hour, int min, int sec)
{
	memset(tm, 0, sizeof *tm);
	tm->tm_year = year - 1900;
	tm->tm_mon = mon - 1;
	tm->tm_mday = mday;
	tm->tm_hour = hour;
	tm->tm_min = min;
	tm->tm_sec = sec;
	tm->tm_isdst = 0;
	setenv("TZ", "UTC0", 1);
	tzset();
	(void)mktime(tm);
}

static void
case_sftime6(int i)
{
	struct tm tm;
	char b[512];
	size_t n;
	memset(b, 0, sizeof b);
	switch (i) {
	case 0: c230_tm6(&tm, 1960, 1, 1, 0, 0, 0); n = strftime(b, sizeof b, "%s", &tm); break;
	case 1: c230_tm6(&tm, 2020, 12, 31, 0, 0, 0); n = strftime(b, sizeof b, "%C|%g|%G|%u|%w|%j", &tm); break;
	case 2: c230_tm6(&tm, 2021, 1, 1, 0, 0, 0); n = strftime(b, sizeof b, "%C|%g|%G|%u|%w|%j", &tm); break;
	case 3: c230_tm6(&tm, 2020, 2, 29, 0, 0, 0); n = strftime(b, sizeof b, "%I %p|%l|%k", &tm); break;
	case 4: c230_tm6(&tm, 2020, 2, 29, 12, 0, 0); n = strftime(b, sizeof b, "%Z|%z", &tm); break;
	case 5: c230_tm6(&tm, 2020, 2, 29, 0, 0, 0); n = strftime(b, sizeof b, "%h|%b|%B|%a|%A", &tm); break;
	case 6: c230_tm6(&tm, 2020, 2, 29, 23, 59, 58); n = strftime(b, sizeof b, "%D|%F|%R|%T|%r", &tm); break;
	case 7: c230_tm6(&tm, 2038, 1, 19, 3, 14, 7); n = strftime(b, sizeof b, "%s", &tm); break;
	case 8: c230_tm6(&tm, 2020, 2, 29, 23, 59, 58); n = strftime(b, sizeof b, "%.3f", &tm); break;
	case 9: c230_tm6(&tm, 2020, 2, 29, 0, 0, 0); n = strftime(b, sizeof b, "%%|%n|%t", &tm); break;
	case 10: c230_tm6(&tm, 2020, 2, 5, 0, 0, 0); n = strftime(b, sizeof b, "[%_d][%-d][%0d]", &tm); break;
	case 11: c230_tm6(&tm, 999, 6, 15, 0, 0, 0); n = strftime(b, sizeof b, "%Y|%C|%y", &tm); break;
	default: r("nocase"); return;
	}
	r("n=%zu out=%s", n, esc(b));
}

/* ---------------- C230: strptime corners 6 ---------------- */

static void
case_sptime6(int i)
{
	struct tm tm;
	char b[128], *ret;
	const char *input;
	const char *fmt;
	memset(&tm, 0, sizeof tm);
	tm.tm_year = 70; tm.tm_mday = 1;
	setenv("TZ", "UTC0", 1); tzset();
	memset(b, 0, sizeof b);
	switch (i) {
	case 0:
		input = "-86400"; fmt = "%s";
		ret = strptime(input, fmt, &tm);
		if (!ret) { r("null=1"); return; }
		strftime(b, sizeof b, "%F %T", &tm);
		r("off=%ld out=%s", (long)(ret - input), esc(b));
		return;
	case 1:
		input = "2020 366"; fmt = "%Y %j";
		ret = strptime(input, fmt, &tm);
		if (!ret) { r("null=1"); return; }
		strftime(b, sizeof b, "%F", &tm);
		r("off=%ld out=%s", (long)(ret - input), esc(b));
		return;
	case 2:
		input = "2020 53 4"; fmt = "%G %V %u";
		ret = strptime(input, fmt, &tm);
		if (!ret) { r("null=1"); return; }
		strftime(b, sizeof b, "%F", &tm);
		r("off=%ld out=%s", (long)(ret - input), esc(b));
		return;
	case 3:
		input = "20 20-02-29"; fmt = "%C %y-%m-%d";
		ret = strptime(input, fmt, &tm);
		if (!ret) { r("null=1"); return; }
		strftime(b, sizeof b, "%Y-%m-%d", &tm);
		r("off=%ld out=%s", (long)(ret - input), esc(b));
		return;
	case 4:
		input = "24"; fmt = "%H";
		ret = strptime(input, fmt, &tm);
		r("ret_nonnull=%d hour=%d", ret != NULL, tm.tm_hour);
		return;
	case 5:
		input = " 5 Jan 2020"; fmt = "%e %b %Y";
		ret = strptime(input, fmt, &tm);
		if (!ret) { r("null=1"); return; }
		strftime(b, sizeof b, "%F", &tm);
		r("off=%ld out=%s", (long)(ret - input), esc(b));
		return;
	case 6:
		input = "2020-01-01xyz"; fmt = "%F";
		ret = strptime(input, fmt, &tm);
		r("ret_nonnull=%d off=%ld y=%d", ret != NULL, ret ? (long)(ret - input) : -1L, tm.tm_year + 1900);
		return;
	case 7:
		input = "2020/01/01"; fmt = "%F";
		ret = strptime(input, fmt, &tm);
		r("null=%d", ret == NULL);
		return;
	case 8:
		input = "+1400"; fmt = "%z";
		ret = strptime(input, fmt, &tm);
		r("ret_nonnull=%d gmtoff=%ld", ret != NULL, (long)tm.tm_gmtoff);
		return;
	case 9:
		input = "2020-01-01 UTC"; fmt = "%F %Z";
		ret = strptime(input, fmt, &tm);
		r("ret_nonnull=%d off=%ld y=%d gmtoff=%ld", ret != NULL,
		    ret ? (long)(ret - input) : -1L, tm.tm_year + 1900, (long)tm.tm_gmtoff);
		return;
	case 10:
		input = "2147483647"; fmt = "%s";
		ret = strptime(input, fmt, &tm);
		if (!ret) { r("null=1"); return; }
		strftime(b, sizeof b, "%F %T", &tm);
		r("off=%ld out=%s", (long)(ret - input), esc(b));
		return;
	case 11:
		input = "september 30 2021"; fmt = "%B %d %Y";
		ret = strptime(input, fmt, &tm);
		r("lower_ret=%d y=%d m=%d d=%d", ret != NULL, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: pwd/grp corners 5 ---------------- */

static void
case_pwdgrp5(int i)
{
	struct passwd pw, *res;
	struct group gr, *gres;
	char buf[512];
	int rc;
	memset(buf, 0, sizeof buf);
	memset(&pw, 0, sizeof pw);
	memset(&gr, 0, sizeof gr);
	switch (i) {
	case 0:
		res = (struct passwd *)1;
		rc = getpwnam_r("root", &pw, buf, 4, &res);
		r("rc_erange=%d resnull=%d", rc == ERANGE, res == NULL);
		return;
	case 1:
		res = (struct passwd *)1;
		rc = getpwnam_r("no-such-user-zz9", &pw, buf, sizeof buf, &res);
		r("rc=%d resnull=%d", rc, res == NULL);
		return;
	case 2:
		res = NULL;
		rc = getpwuid_r(0, &pw, buf, sizeof buf, &res);
		r("rc=%d name_root=%d uid0=%d dir_abs=%d", rc,
		    res && strcmp(res->pw_name, "root") == 0, res && res->pw_uid == 0,
		    res && res->pw_dir[0] == '/');
		return;
	case 3:
		res = (struct passwd *)1;
		rc = getpwuid_r((uid_t)-1, &pw, buf, sizeof buf, &res);
		r("rc=%d resnull=%d", rc, res == NULL);
		return;
	case 4:
		gres = (struct group *)1;
		rc = getgrnam_r("root", &gr, buf, 4, &gres);
		r("resnull=%d", gres == NULL);
		(void)rc;
		return;
	case 5:
		gres = NULL;
		rc = getgrgid_r(0, &gr, buf, sizeof buf, &gres);
		r("rc=%d name_root=%d gid0=%d", rc,
		    gres && strcmp(gres->gr_name, "root") == 0, gres && gres->gr_gid == 0);
		return;
	case 6:
		setpwent();
		{
			struct passwd *p = getpwent();
			int first_ok = p != NULL && p->pw_name[0] != 0;
			endpwent();
			r("first_nonnull=%d after_end_nonnull=%d", first_ok, getpwent() != NULL);
		}
		endpwent();
		return;
	case 7:
		setgrent();
		{
			struct group *g = getgrent();
			int first_ok = g != NULL && g->gr_name[0] != 0;
			endgrent();
			r("first_nonnull=%d after_end_nonnull=%d", first_ok, getgrent() != NULL);
		}
		endgrent();
		return;
	case 8: {
		gid_t groups[64];
		int ng = 64, k;
		k = getgrouplist("root", 0, groups, &ng);
		r("k_nonneg=%d ng_pos=%d ng_le64=%d", k >= 0, ng > 0, ng <= 64);
		return;
	}
	case 9: {
		struct group *g = getgrnam("wheel");
		r("wheel_nonnull=%d gid0=%d", g != NULL, g && g->gr_gid == 0);
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: environment corners 2 ---------------- */

static void
case_env2(int i)
{
	char big[6000];
	switch (i) {
	case 0:
		r("un1=%d un2=%d home_null=%d a_null=%d",
		    unsetenv("HOME"), unsetenv("C230A"),
		    getenv("HOME") == NULL, getenv("C230A") == NULL);
		return;
	case 1: {
		char *s1 = strdup("C230PE=hello");
		char *s2 = strdup("C230PE=world");
		r("p1=%d v1=%s", putenv(s1), esc(getenv("C230PE")));
		r(" p2=%d v2=%s same_env_string=%d", putenv(s2), esc(getenv("C230PE")),
		    getenv("C230PE") == s2 + 7);
		return;
	}
	case 2: {
		const char *v;
		int rc = putenv("C230NOEQ");
		v = getenv("C230NOEQ");
		r("rc=%d val_null=%d val_empty=%d", rc, v == NULL, v && v[0] == 0);
		return;
	}
	case 3:
		setenv("C230E0", "", 1);
		r("set0=%d still_empty=%d", setenv("C230E0", "v", 0),
		    getenv("C230E0") && getenv("C230E0")[0] == 0);
		return;
	case 4:
		errno = 0;
		r("neg1=%d errno=%d", unsetenv("") == -1, errno);
		return;
	case 5:
		r("missing_rc=%d", unsetenv("NO_SUCH_VAR_ZZ216"));
		return;
	case 6:
		r("empty_name_null=%d", getenv("") == NULL);
		return;
	case 7:
		setenv("C230NL", "a\nb", 1);
		r("val=%s eq=%d", esc(getenv("C230NL")), strcmp(getenv("C230NL"), "a\nb") == 0);
		return;
	case 8: {
		int rc = putenv((char *)"=bad216");
		r("rc=%d empty_null=%d", rc, getenv("") == NULL);
		return;
	}
	case 9:
		memset(big, 'y', sizeof big - 1);
		big[sizeof big - 1] = 0;
		big[5000] = 0;
		r("set=%d len=%zu", setenv("C230BIG", big, 1),
		    getenv("C230BIG") ? strlen(getenv("C230BIG")) : 0);
		return;
	case 10:
		setenv("C230RT", "one", 1);
		unsetenv("C230RT");
		r("gone=%d", getenv("C230RT") == NULL);
		r(" set2=%d val=%s", setenv("C230RT", "two", 1), esc(getenv("C230RT")));
		return;
	case 11:
		unsetenv("HOME");
		r("set=%d val=%s environ_nonnull=%d", setenv("HOME", "/x216", 1),
		    esc(getenv("HOME")), environ != NULL);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: numeric corners 2 ---------------- */

static void
case_num2(int i)
{
	char *end = NULL;
	wchar_t *wend = NULL;
	double dv;
	float fv;
	long lv;
	long long llv;
	unsigned long long ullv;
	int e;
	switch (i) {
	case 0:
		errno = 42;
		dv = strtod("0x1.8p1", &end);
		r("is3=%d errno42=%d off=%ld", dv == 3.0, errno == 42, (long)(end - "0x1.8p1"));
		return;
	case 1:
		r("inf=%d INF=%d infinity=%d",
		    isinf(strtod("inf", NULL)) != 0, isinf(strtod("INF", NULL)) != 0,
		    isinf(strtod("infinity", NULL)) != 0);
		return;
	case 2:
		dv = strtod("nan(payload216)", &end);
		r("isnan=%d off=%ld total=%ld", isnan(dv) != 0,
		    (long)(end - "nan(payload216)"), (long)strlen("nan(payload216)"));
		return;
	case 3:
		errno = 0;
		dv = strtod("5e-324", &end);
		e = errno;
		r("pos=%d tiny=%d errno=%d erange=%d", dv > 0, dv < 1e-300, e, e == ERANGE);
		return;
	case 4:
		errno = 0;
		dv = strtod("1e400", &end);
		r("huge=%d errno_erange=%d", dv == HUGE_VAL, errno == ERANGE);
		return;
	case 5:
		dv = strtod("   ", &end);
		r("v0=%d off0=%d", dv == 0, end && *end == ' ' && (end - "   ") == 0);
		return;
	case 6:
		dv = strtod("xyz", &end);
		r("v0=%d off0=%d", dv == 0, end && (end - "xyz") == 0);
		return;
	case 7:
		errno = 42;
		ullv = strtoull("-1", &end, 10);
		r("max=%d errno42=%d off=%ld", ullv == ULLONG_MAX, errno == 42, (long)(end - "-1"));
		return;
	case 8:
		lv = strtol("0b101", &end, 0);
		r("v=%ld off=%ld", lv, (long)(end - "0b101"));
		return;
	case 9:
		errno = 0;
		llv = strtoll("9223372036854775808", &end, 10);
		r("max=%d erange=%d off=%ld", llv == LLONG_MAX, errno == ERANGE,
		    (long)(end - "9223372036854775808"));
		return;
	case 10:
		dv = wcstod(L"2.5x", &wend);
		r("is25=%d off=%ld", dv == 2.5, (long)(wend - L"2.5x"));
		return;
	case 11:
		lv = wcstol(L"010", &wend, 0);
		r("is8=%d off=%ld", lv == 8, (long)(wend - L"010"));
		return;
	case 12:
		dv = strtod("1_000", &end);
		r("v1=%d off1=%d", dv == 1.0, end && (end - "1_000") == 1);
		return;
	case 13:
		fv = strtof("1e40", &end);
		r("isinf=%d off=%ld", isinf(fv) != 0, (long)(end - "1e40"));
		return;
	case 14:
		lv = strtol("0XdeadBEEF", &end, 0);
		r("eq=%d off=%ld", lv == 3735928559L, (long)(end - "0XdeadBEEF"));
		return;
	case 15:
		errno = 42;
		dv = strtod("xyz", &end);
		r("errno42=%d off0=%d", errno == 42, end && (end - "xyz") == 0);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: getopt_long corners 3 ---------------- */

static void
case_gopt3(int i)
{
	switch (i) {
	case 0: { char *av[] = { "p", "--gamma=xyz", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 1: { char *av[] = { "p", "--gamma", "xyz", NULL }; gopt_run(av, 3, "ab:g::", 0); } return;
	case 2: { char *av[] = { "p", "--g", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 3: { char *av[] = { "p", "--f", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 4: { char *av[] = { "p", "-beta=v", NULL }; gopt_run(av, 2, "ab:g::", 1); } return;
	case 5: { char *av[] = { "p", "--beta=", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 6: { char *av[] = { "p", "--delta=x", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 7: { char *av[] = { "p", "-W", "alpha", NULL }; gopt_run(av, 3, "W;ab:", 0); } return;
	case 8: { char *av[] = { "p", "file", "-a", NULL }; gopt_run(av, 3, "-ab:", 0); } return;
	case 9: { char *av[] = { "p", "-", "-a", NULL }; gopt_run(av, 3, "ab:", 0); } return;
	case 10: { char *av[] = { "p", "--", "-x", NULL }; gopt_run(av, 3, "ab:", 0); } return;
	case 11: { char *av[] = { "p", "-ag", "xyz", NULL }; gopt_run(av, 3, "ab:g::", 0); } return;
	case 12: { char *av[] = { "p", "--del", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 13: { char *av[] = { "p", "--beta", NULL }; gopt_run(av, 2, ":ab:g::", 0); } return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: misc surface 8 ---------------- */

static void
case_misc8(int i)
{
	switch (i) {
	case 0: {
		static char sb[256];
		long a1, a2;
		initstate(1, sb, 8);
		srandom(1);
		a1 = random(); a2 = random();
		r("seq=%ld,%ld", a1, a2);
		return;
	}
	case 1: {
		static char sb[512];
		long a1, a2;
		initstate(1, sb, 256);
		srandom(1);
		a1 = random(); a2 = random();
		r("seq=%ld,%ld", a1, a2);
		return;
	}
	case 2: {
		static char sb[256];
		char *old = initstate(1, sb, 64);
		long a1, a2;
		srandom(3);
		a1 = random(); a2 = random();
		r("old_nonnull=%d seq=%ld,%ld", old != NULL, a1, a2);
		return;
	}
	case 3: {
		static char sb[256], saved[256];
		long x1, x2, z1, w1;
		char *old;
		initstate(1, sb, 32);
		srandom(5);
		x1 = random(); x2 = random();
		memcpy(saved, sb, 32);
		z1 = random();
		old = setstate(saved);
		w1 = random();
		r("old_is_sb=%d x1=%ld x2=%ld next=%ld restored=%ld", old == sb, x1, x2, z1, w1);
		return;
	}
	case 4:
		r("unif1=%d unif2_lt2=%d unif100_lt100=%d",
		    arc4random_uniform(1) == 0, arc4random_uniform(2) < 2,
		    arc4random_uniform(100) < 100);
		return;
	case 5: {
		unsigned char buf[64];
		int allzero = 1, j;
		memset(buf, 0, sizeof buf);
		arc4random_buf(buf, sizeof buf);
		for (j = 0; j < 64; j++)
			if (buf[j]) allzero = 0;
		arc4random_buf(NULL, 0);
		r("filled_nonzero=%d survived_null0=%d", !allzero, 1);
		return;
	}
	case 6:
		srand48(0);
		r("drand_int=%llu", (unsigned long long)(drand48() * 9007199254740992.0));
		return;
	case 7: {
		void *p = setmode("a=rwx");
		r("mode=%o", p ? (unsigned)getmode(p, 0) : 0U);
		if (p) free(p);
		p = setmode("u=rw,g=r,o=");
		r(" mode2=%o", p ? (unsigned)getmode(p, 0777) : 0U);
		if (p) free(p);
		return;
	}
	case 8: {
		void *p = setmode("");
		r("null=%d", p == NULL);
		if (p) free(p);
		return;
	}
	case 9: {
		void *p = setmode("7555");
		r("mode=%o", p ? (unsigned)getmode(p, 0) : 0U);
		if (p) free(p);
		return;
	}
	case 10: {
		void *p = setmode("a+X");
		unsigned m600 = p ? (unsigned)getmode(p, 0600) : 0U;
		unsigned m700 = p ? (unsigned)getmode(p, 0700) : 0U;
		r("m600=%o m700=%o", m600, m700);
		if (p) free(p);
		return;
	}
	case 11:
		srand(1);
		r("seq=%d,%d,%d", rand(), rand(), rand());
		return;
	case 12: {
		unsigned short param[7] = { 0x1234, 0xabcd, 0x330e, 0x5678, 0x6158, 0, 0 };
		lcong48(param);
		r("seq=%ld,%ld", lrand48(), lrand48());
		return;
	}
	case 13: {
		static char sb[256];
		long a1;
		char *old = initstate(1, sb, 128);
		srandom(1);
		a1 = random();
		r("old_nonnull=%d a1=%ld", old != NULL, a1);
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: crypt corners 2 ---------------- */

static void
c230_cryptshow(const char *label, const char *pw, const char *salt)
{
	char *c = crypt(pw, salt);
	if (!c)
		r("%s=null", label);
	else
		r("%s=%s", label, esc(c));
}

static void
case_crypt2(int i)
{
	switch (i) {
	case 0: c230_cryptshow("c", "hello", "ab"); return;
	case 1: c230_cryptshow("c", "hello", "abc123"); return;
	case 2: c230_cryptshow("c", "hello", "$1$xyz$"); return;
	case 3: {
		char *c = crypt("hello", "!!");
		r("null=%d out=%s len=%zu", c == NULL, c ? esc(c) : "-", c ? strlen(c) : 0);
		return;
	}
	case 4: c230_cryptshow("c", "", "ab"); return;
	case 5: {
		char pw[101];
		memset(pw, 'a', 100);
		pw[100] = 0;
		c230_cryptshow("c", pw, "ab");
		return;
	}
	case 6: {
		char key[65], block[65];
		memset(key, '0', 64); key[64] = 0;
		key[0] = key[1] = key[2] = key[3] = '1';
		key[4] = key[5] = key[6] = key[7] = '1';
		memset(block, '0', 64); block[64] = 0; block[1] = '1';
		setkey(key);
		encrypt(block, 0);
		hexshow("block", block, 64);
		return;
	}
	case 7: {
		char key[65], block[65];
		memset(key, '0', 64); key[64] = 0;
		memset(block, '0', 64); block[64] = 0;
		setkey(key);
		encrypt(block, 0);
		hexshow("block", block, 64);
		return;
	}
	case 8: {
		char *c1raw = crypt("hello", "ab");
		char *c1 = c1raw ? strdup(c1raw) : NULL;
		char *c2raw = crypt("hello", "xy");
		char *c2 = c2raw ? strdup(c2raw) : NULL;
		r("diff=%d len13=%d,%d", c1 && c2 && strcmp(c1, c2) != 0,
		    c1 && strlen(c1) == 13, c2 && strlen(c2) == 13);
		free(c1); free(c2);
		return;
	}
	case 9: c230_cryptshow("c", "pw", ""); return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: vis/unvis corners 2 ---------------- */

static void
case_vis2(int i)
{
	char out[512], back[512];
	const char *src;
	int k;
	memset(out, 0, sizeof out);
	memset(back, 0, sizeof back);
	switch (i) {
	case 0:
		k = strnvis(out, sizeof out, "a b\tc\nd", VIS_WHITE);
		r("k=%d out=%s", k, esc(out));
		return;
	case 1: {
		char s[] = { 1, 127, (char)128, (char)255, 0 };
		k = strnvis(out, sizeof out, s, VIS_OCTAL | VIS_CSTYLE);
		r("k=%d out=%s", k, esc(out));
		return;
	}
	case 2:
		k = strnvis(out, sizeof out, "a b", VIS_HTTPSTYLE);
		r("k=%d out=%s", k, esc(out));
		return;
	case 3:
		k = strnvis(out, sizeof out, "a b", VIS_MIMESTYLE);
		r("k=%d out=%s", k, esc(out));
		return;
	case 4:
		k = strnvis(out, sizeof out, "a*b?c[d]", VIS_GLOB);
		r("k=%d out=%s", k, esc(out));
		return;
	case 5:
		k = strnvis(out, sizeof out, "a b;c", VIS_SHELL);
		r("k=%d out=%s", k, esc(out));
		return;
	case 6:
		k = strnvis(out, sizeof out, "abc XYZ", VIS_SAFE);
		r("k=%d out=%s", k, esc(out));
		return;
	case 7:
		src = "x\ty\nz";
		(void)strnvis(out, sizeof out, src, VIS_WHITE);
		k = strnunvis(back, sizeof back, out);
		r("k=%d eq_orig=%d", k, strcmp(back, src) == 0);
		return;
	case 8:
		k = strnunvis(back, sizeof back, "\\x");
		r("k=%d out=%s", k, esc(back));
		return;
	case 9:
		k = strnunvis(back, sizeof back, "\\M-a");
		r("k_pos=%d byte=%d", k >= 0, k > 0 ? (unsigned char)back[0] : -1);
		return;
	case 10:
		k = strnvis(out, 5, "abcdef", 0);
		r("k=%d out=%s", k, esc(out));
		return;
	case 11: {
		char *r1 = vis(out, '\t', 0, 0);
		r("ret_out=%d out=%s", r1 == out, esc(out));
		return;
	}
	case 12:
		k = strnvis(out, sizeof out, "a;b|c&d<e>f(g)h$i`j\"k'l\\m]n^o{p|q}r~s!t u", VIS_SHELL);
		r("k=%d out=%s", k, esc(out));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: sort corners 7 ---------------- */

static int c230_sort_calls;

static int
c230_cmp_asc_idx(const void *a, const void *b)
{
	const struct s2 *x = a, *y = b;
	return (x->key > y->key) - (x->key < y->key);
}

static int
c230_cmp_desc_idx(const void *a, const void *b)
{
	const struct s2 *x = a, *y = b;
	return (y->key > x->key) - (y->key < x->key);
}

static int
c230_cmp_str_desc(const void *a, const void *b)
{
	c230_sort_calls++;
	return strcmp(*(char *const *)b, *(char *const *)a);
}

static void
case_sort7(int i)
{
	int j;
	switch (i) {
	case 0: {
		struct s2 v[6] = { {2,0},{1,1},{2,2},{0,3},{1,4},{2,5} };
		mergesort(v, 6, sizeof v[0], c230_cmp_asc_idx);
		for (j = 0; j < 6; j++) r("%d/%d ", v[j].key, v[j].idx);
		return;
	}
	case 1: {
		struct s2 v[6] = { {2,0},{1,1},{2,2},{0,3},{1,4},{2,5} };
		heapsort(v, 6, sizeof v[0], c230_cmp_desc_idx);
		for (j = 0; j < 6; j++) r("%d ", v[j].key);
		return;
	}
	case 2: {
		char *arr[4] = { "pear", "", "fig", "apple" };
		c230_sort_calls = 0;
		qsort(arr, 4, sizeof arr[0], c230_cmp_str_desc);
		for (j = 0; j < 4; j++) r("[%s] ", esc(arr[j]));
		r("calls_pos=%d", c230_sort_calls > 0);
		return;
	}
	case 3: {
		const unsigned char *arr[3] = {
			(const unsigned char *)"banana",
			(const unsigned char *)"band",
			(const unsigned char *)"ban" };
		int posb = -1, posbd = -1, posba = -1;
		radixsort(arr, 3, NULL, 0);
		for (j = 0; j < 3; j++) {
			if (strcmp((const char *)arr[j], "ban") == 0) posb = j;
			if (strcmp((const char *)arr[j], "band") == 0) posbd = j;
			if (strcmp((const char *)arr[j], "banana") == 0) posba = j;
		}
		r("ban_first=%d band_before_banana=%d", posb == 0, posbd >= 0 && posbd < posba);
		return;
	}
	case 4: {
		int keys[5] = { 10, 20, 30, 40, 50 };
		int k20 = 20, k35 = 35;
		int *p = bsearch(&k20, keys, 5, sizeof keys[0], s2icmp);
		int *q = bsearch(&k35, keys, 5, sizeof keys[0], s2icmp);
		r("idx=%ld absent_null=%d", p ? (long)(p - keys) : -1L, q == NULL);
		return;
	}
	case 5: {
		struct s2 v[1] = { {7, 3} };
		c230_sort_calls = 0;
		mergesort(v, 0, sizeof v[0], c230_cmp_asc_idx);
		r("survived=%d val=%d calls=%d", 1, v[0].key, c230_sort_calls);
		return;
	}
	case 6: {
		struct s2 v[1] = { {9, 4} };
		heapsort(v, 1, sizeof v[0], c230_cmp_asc_idx);
		r("val=%d idx=%d", v[0].key, v[0].idx);
		return;
	}
	case 7: {
		int v[5] = { INT_MAX, INT_MIN, 0, -1, 1 };
		qsort(v, 5, sizeof v[0], s2icmp);
		for (j = 0; j < 5; j++) r("%d ", v[j]);
		return;
	}
	case 8: {
		const unsigned char *arr[4] = {
			(const unsigned char *)"dup",
			(const unsigned char *)"aaa",
			(const unsigned char *)"dup",
			(const unsigned char *)"zzz" };
		int adj = 0;
		radixsort(arr, 4, NULL, 0);
		for (j = 1; j < 4; j++)
			if (strcmp((const char *)arr[j], (const char *)arr[j - 1]) == 0)
				adj = 1;
		r("dup_adjacent=%d first_aaa=%d last_zzz=%d", adj,
		    strcmp((const char *)arr[0], "aaa") == 0,
		    strcmp((const char *)arr[3], "zzz") == 0);
		return;
	}
	case 9: {
		char *arr[4] = { "cccc", "a", "bb", "" };
		qsort(arr, 4, sizeof arr[0], c230_cmp_str_desc);
		for (j = 0; j < 4; j++) r("[%s] ", esc(arr[j]));
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: search corners 3 ---------------- */

static int c230_twalk_count;
static char c230_twalk_first[64];

static void
c230_twalk_act(const void *node, VISIT which, int depth)
{
	char **elem = *(char ***)node;
	const char *key = elem ? *elem : NULL;
	(void)depth;
	if (which == leaf || which == postorder) {
		c230_twalk_count++;
		if (c230_twalk_count == 1)
			snprintf(c230_twalk_first, sizeof c230_twalk_first, "%s", key ? key : "(null)");
	}
}

static int
c230_strcmp_node(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

struct c230_lent { int id; int v; };

static int
c230_lent_cmp(const void *a, const void *b)
{
	const struct c230_lent *x = a, *y = b;
	return (x->id > y->id) - (x->id < y->id);
}

static void
case_search3(int i)
{
	void *root = NULL;
	char *keys[3];
	char *found_data;
	void **p;
	switch (i) {
	case 0: {
		char *k0 = strdup("m"), *k1 = strdup("a"), *k2 = strdup("z");
		tsearch(&k0, &root, c230_strcmp_node);
		tsearch(&k1, &root, c230_strcmp_node);
		tsearch(&k2, &root, c230_strcmp_node);
		p = tfind(&k1, &root, c230_strcmp_node);
		r("found_a=%d val=%s", p != NULL, p ? esc(**(char ***)p) : "-");
		return;
	}
	case 1: {
		char *k0 = strdup("m"), *k1 = strdup("a"), *k2 = strdup("z");
		void *r1;
		tsearch(&k0, &root, c230_strcmp_node);
		tsearch(&k1, &root, c230_strcmp_node);
		tsearch(&k2, &root, c230_strcmp_node);
		p = tfind(&k1, &root, c230_strcmp_node);
		r1 = tdelete(&k1, &root, c230_strcmp_node);
		r("del_nonnull=%d root_nonnull=%d gone=%d",
		    r1 != NULL, root != NULL, tfind(&k1, &root, c230_strcmp_node) == NULL);
		return;
	}
	case 2: {
		char *k0 = strdup("m");
		char *miss = "nope";
		void *before, *after;
		tsearch(&k0, &root, c230_strcmp_node);
		before = root;
		after = tdelete(&miss, &root, c230_strcmp_node);
		r("same_root=%d still_found=%d", after == before,
		    tfind(&k0, &root, c230_strcmp_node) != NULL);
		return;
	}
	case 3: {
		char *k0 = strdup("dupkey");
		char *kdup = strdup("dupkey");
		void **first, **second;
		first = tsearch(&k0, &root, c230_strcmp_node);
		second = tsearch(&kdup, &root, c230_strcmp_node);
		r("same_node=%d is_first_ptr=%d", first == second, second && (*second == (void *)&k0));
		return;
	}
	case 4: {
		char *m = "mid";
		c230_twalk_count = 0;
		c230_twalk_first[0] = 0;
		tsearch(&m, &root, c230_strcmp_node);
		{
			char *a = "aaa", *z = "zzz";
			tsearch(&a, &root, c230_strcmp_node);
			tsearch(&z, &root, c230_strcmp_node);
		}
		twalk(root, c230_twalk_act);
		r("count=%d first=%s", c230_twalk_count, esc(c230_twalk_first));
		return;
	}
	case 5: {
		struct c230_lent base[4] = { {1, 10}, {3, 30}, {5, 50}, {9, 90} };
		struct c230_lent key = { 5, 0 };
		size_t n4 = 4;
		struct c230_lent *fp = lfind(&key, base, &n4, sizeof base[0], c230_lent_cmp);
		r("found_idx=%ld v=%d", fp ? (long)(fp - base) : -1L, fp ? fp->v : -1);
		return;
	}
	case 6: {
		struct c230_lent base[5] = { {1, 10}, {3, 30}, {5, 50}, {7, 70}, {0, 0} };
		struct c230_lent key = { 4, 40 };
		size_t n = 4;
		struct c230_lent *fp = lsearch(&key, base, &n, sizeof base[0], c230_lent_cmp);
		r("append_idx=%ld n_after=%zu stored_id=%d v=%d",
		    fp ? (long)(fp - base) : -1L, n, fp ? fp->id : -1, fp ? fp->v : -1);
		return;
	}
	case 7: {
		char *x = "x";
		r("del_empty_null=%d find_empty_null=%d",
		    tdelete(&x, &root, c230_strcmp_node) == NULL,
		    tfind(&x, &root, c230_strcmp_node) == NULL);
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: dbm corners 6 ---------------- */

static void
case_dbm6(int i)
{
	char path[PATH_MAX];
	DBM *db = NULL;
	datum key, val, got;
	int k;
	snprintf(path, sizeof path, "%s/d6-%d", c183_wd, i);
	switch (i) {
	case 0:
		errno = 0;
		db = dbm_open(path, O_RDONLY, 0644);
		r("null=%d errno=%d enoent=%d", db == NULL, errno, errno == ENOENT);
		if (db) dbm_close(db);
		return;
	case 1:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); return; }
		key.dptr = ""; key.dsize = 0;
		val.dptr = "v"; val.dsize = 1;
		k = dbm_store(db, key, val, DBM_REPLACE);
		got = dbm_fetch(db, key);
		r("store=%d fetch_dsize=%d", k, got.dsize);
		dbm_close(db);
		return;
	case 2:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); return; }
		key.dptr = "k"; key.dsize = 1;
		val.dptr = ""; val.dsize = 0;
		k = dbm_store(db, key, val, DBM_REPLACE);
		got = dbm_fetch(db, key);
		r("store=%d fetch_dsize=%d nonnull_dptr=%d", k, got.dsize, got.dptr != NULL);
		dbm_close(db);
		return;
	case 3:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); return; }
		got = dbm_firstkey(db);
		r("first_null=%d dsize=%d err0=%d", got.dptr == NULL, got.dsize, dbm_error(db) == 0);
		dbm_close(db);
		return;
	case 4:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); return; }
		key.dptr = "missing"; key.dsize = 7;
		got = dbm_fetch(db, key);
		r("dptr_null=%d dsize=%d err0=%d", got.dptr == NULL, got.dsize, dbm_error(db) == 0);
		dbm_close(db);
		return;
	case 5:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); return; }
		key.dptr = "missing"; key.dsize = 7;
		r("delete_ret=%d err_flag=%d", dbm_delete(db, key), dbm_error(db) != 0);
		dbm_close(db);
		return;
	case 6:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); return; }
		key.dptr = "k"; key.dsize = 1;
		val.dptr = "v1"; val.dsize = 2;
		(void)dbm_store(db, key, val, DBM_REPLACE);
		val.dptr = "v2-longer"; val.dsize = 9;
		k = dbm_store(db, key, val, DBM_REPLACE);
		got = dbm_fetch(db, key);
		r("store2=%d dsize=%d eq=%d", k, got.dsize,
		    got.dsize == 9 && memcmp(got.dptr, "v2-longer", 9) == 0);
		dbm_close(db);
		return;
	case 7: {
		char longkey[513];
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); return; }
		memset(longkey, 'k', 512);
		longkey[512] = 0;
		key.dptr = longkey; key.dsize = 512;
		val.dptr = "v"; val.dsize = 1;
		k = dbm_store(db, key, val, DBM_REPLACE);
		got = dbm_fetch(db, key);
		r("store=%d fetch_dsize=%d", k, got.dsize);
		dbm_close(db);
		return;
	}
	case 8: {
		char bk[3] = { 'a', 0, 'b' };
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); return; }
		key.dptr = bk; key.dsize = 3;
		val.dptr = "vv"; val.dsize = 2;
		k = dbm_store(db, key, val, DBM_REPLACE);
		got = dbm_fetch(db, key);
		r("store=%d eq=%d dsize=%d", k,
		    got.dsize == 2 && memcmp(got.dptr, "vv", 2) == 0, got.dsize);
		dbm_close(db);
		return;
	}
	case 9:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); return; }
		key.dptr = "persist"; key.dsize = 7;
		val.dptr = "pv"; val.dsize = 2;
		(void)dbm_store(db, key, val, DBM_REPLACE);
		dbm_close(db);
		db = dbm_open(path, O_RDONLY, 0644);
		if (!db) { r(" reopen_null errno=%d", errno); return; }
		got = dbm_fetch(db, key);
		r(" eq=%d dsize=%d", got.dsize == 2 && memcmp(got.dptr, "pv", 2) == 0, got.dsize);
		dbm_close(db);
		return;
	case 10:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); return; }
		r("dirfno_ge0=%d err0=%d", dbm_dirfno(db) >= 0, dbm_error(db) == 0);
		dbm_close(db);
		return;
	case 11:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); return; }
		key.dptr = "k"; key.dsize = 1;
		got = dbm_fetch(db, key);
		(void)got;
		r("clearerr_ret=%d err0_after=%d", dbm_clearerr(db), dbm_error(db) == 0);
		dbm_close(db);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: fts corners 6 ---------------- */

static void
case_fts6(int i)
{
	FTS *ft;
	FTSENT *e;
	char *argv[3];
	int cnt, saw_dc, saw_cc, saw_loop_sl;
	if (!mkcase()) { r("mkcase failed"); return; }
	mkdir("t", 0755); touch("t/aa"); touch("t/bb");
	mkdir("t/sub", 0755); touch("t/sub/cc");
	mkdir("t/sub/deep", 0755); touch("t/sub/deep/dd");
	symlink("sub", "t/slink");
	symlink("..", "t/sub/back");
	argv[2] = NULL;
	switch (i) {
	case 0:
		argv[0] = "t";
		ft = fts_open(argv, FTS_LOGICAL | FTS_NOCHDIR, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; saw_dc = 0; saw_cc = 0;
		while ((e = fts_read(ft)) != NULL && cnt < 60) {
			cnt++;
			if (e->fts_info == FTS_DC) saw_dc = 1;
			if (strcmp(e->fts_name, "cc") == 0) saw_cc = 1;
		}
		r("saw_dc=%d saw_cc=%d cnt_bounded=%d", saw_dc, saw_cc, cnt < 60);
		fts_close(ft);
		break;
	case 1: {
		int c1 = 0, c2 = 0;
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		while ((e = fts_read(ft)) != NULL && c1 < 60) c1++;
		fts_close(ft);
		ft = fts_open(argv, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
		if (!ft) { r("open2=null errno=%d", errno); return; }
		while ((e = fts_read(ft)) != NULL && c2 < 60) c2++;
		fts_close(ft);
		r("counts_eq=%d n=%d,%d", c1 == c2, c1, c2);
		break;
	}
	case 2:
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; saw_cc = 0;
		while ((e = fts_read(ft)) != NULL && cnt < 60) {
			cnt++;
			if (strcmp(e->fts_name, "sub") == 0)
				(void)fts_set(ft, e, FTS_SKIP);
			if (strcmp(e->fts_name, "cc") == 0) saw_cc = 1;
		}
		r("pruned_cc_absent=%d cnt_bounded=%d", !saw_cc, cnt < 60);
		fts_close(ft);
		break;
	case 3:
		argv[0] = ""; argv[1] = NULL;
		errno = 0;
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		e = fts_read(ft);
		r("first_nonnull=%d info=%d errno=%d", e != NULL, e ? e->fts_info : -1, errno);
		fts_close(ft);
		break;
	case 4:
		argv[0] = "no-such-zz216";
		errno = 0;
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		e = fts_read(ft);
		r("first_nonnull=%d info=%d errno=%d", e != NULL, e ? e->fts_info : -1, errno);
		fts_close(ft);
		break;
	case 5:
		argv[0] = "t/bb"; argv[1] = "t/aa";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		e = fts_read(ft);
		r("root1=%s", e ? esc(e->fts_name) : "-");
		e = fts_read(ft);
		r(" root2=%s", e ? esc(e->fts_name) : "-");
		fts_close(ft);
		break;
	case 6: {
		FTSENT *ch;
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		ch = fts_children(ft, 0);
		r("children_before_read_null=%d", ch == NULL);
		fts_close(ft);
		break;
	}
	case 7:
		argv[0] = "t/slink";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		cnt = 0; saw_loop_sl = 0;
		while ((e = fts_read(ft)) != NULL && cnt < 20) {
			cnt++;
			if (e->fts_info == FTS_SL) saw_loop_sl = 1;
		}
		r("cnt=%d root_is_sl=%d", cnt, saw_loop_sl);
		fts_close(ft);
		break;
	case 8: {
		int c1 = 0, c2 = 0;
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		while ((e = fts_read(ft)) != NULL && c1 < 60) c1++;
		fts_close(ft);
		ft = fts_open(argv, FTS_PHYSICAL | FTS_XDEV, NULL);
		if (!ft) { r("open2=null errno=%d", errno); return; }
		while ((e = fts_read(ft)) != NULL && c2 < 60) c2++;
		fts_close(ft);
		r("counts_eq=%d n=%d,%d", c1 == c2, c1, c2);
		break;
	}
	case 9:
		cnt = 0;
		argv[0] = "t";
		ft = fts_open(argv, FTS_PHYSICAL, NULL);
		if (!ft) { r("open=null errno=%d", errno); return; }
		saw_cc = 0; saw_loop_sl = 0;
		while ((e = fts_read(ft)) != NULL && cnt < 60) {
			cnt++;
			if (strcmp(e->fts_name, "dd") == 0 && e->fts_level == 3)
				saw_cc = 1;
			if (strcmp(e->fts_name, "back") == 0)
				saw_loop_sl = e->fts_info == FTS_SL;
		}
		r("deep_level3=%d back_is_sl=%d", saw_cc, saw_loop_sl);
		fts_close(ft);
		break;
	default: r("nocase");
	}
}

/* ---------------- C230: getdate corners 5 ---------------- */

static void
case_getdate5(int i)
{
	char path[PATH_MAX];
	struct tm *tm;
	FILE *f;
	const char *input, *tmpl;
	snprintf(path, sizeof path, "%s/gd5-%d", c183_wd, i);
	switch (i) {
	case 0: tmpl = "%Y-%m-%d %Z"; input = "2020-02-29 UTC"; break;
	case 1: tmpl = "%e %b %Y"; input = " 5 Jan 2020"; break;
	case 2: tmpl = "%C %y-%m-%d"; input = "20 20-02-29"; break;
	case 3: tmpl = "%F"; input = "2020-02-30"; break;
	case 4:
		unsetenv("DATEMSK");
		setenv("TZ", "UTC0", 1); tzset();
		getdate_err = 0;
		tm = getdate("2020-01-01");
		r("null=%d err=%d", tm == NULL, getdate_err);
		return;
	case 5:
		setenv("DATEMSK", "/no-such-dir-zz216/datemsk", 1);
		setenv("TZ", "UTC0", 1); tzset();
		getdate_err = 0;
		tm = getdate("2020-01-01");
		r("null=%d err=%d", tm == NULL, getdate_err);
		return;
	case 6: tmpl = "%s"; input = "-86400"; break;
	case 7: tmpl = "%F"; input = "2020-01-01 junk"; break;
	case 8: tmpl = "%B %d, %Y"; input = "February 29, 2020"; break;
	case 9: tmpl = "%a %b %e %T %Y"; input = "Mon Feb 29 23:59:58 2020"; break;
	case 10: tmpl = "%Y-%m-%dT%H:%M:%S%z"; input = "2020-02-29T23:59:58+0530"; break;
	default: r("nocase"); return;
	}
	f = fopen(path, "w");
	fputs(tmpl, f); fputc('\n', f); fclose(f);
	setenv("DATEMSK", path, 1);
	setenv("TZ", "UTC0", 1); tzset();
	getdate_err = 0;
	tm = getdate(input);
	if (!tm) { r("null=1 err=%d", getdate_err); return; }
	if (i == 6) {
		char b[64];
		strftime(b, sizeof b, "%F %T", tm);
		r("out=%s", esc(b));
		return;
	}
	if (i == 9 || i == 10) {
		r("y=%d m=%d d=%d H=%d M=%d S=%d", tm->tm_year + 1900, tm->tm_mon + 1,
		    tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec);
		return;
	}
	r("y=%d m=%d d=%d wd=%d yd=%d", tm->tm_year + 1900, tm->tm_mon + 1,
	    tm->tm_mday, tm->tm_wday, tm->tm_yday);
}

/* ---------------- C230: termios corners 5 ---------------- */

static void
case_tio5(int i)
{
	struct termios tio;
	char buf[64];
	int m = -1, s = -1, k, pfd[2];
	switch (i) {
	case 0:
		if (openpty(&m, &s, NULL, NULL, NULL) != 0) { r("openpty=-1 errno=%d", errno); return; }
		memset(buf, 'Q', sizeof buf);
		k = ptsname_r(m, buf, 4);
		r("erange=%d ret=%d", k == ERANGE, k);
		close(m); close(s);
		return;
	case 1:
		if (openpty(&m, &s, NULL, NULL, NULL) != 0) { r("openpty=-1 errno=%d", errno); return; }
		k = ptsname_r(m, buf, sizeof buf);
		r("k=%d prefix=%d", k, strncmp(buf, "/dev/", 5) == 0);
		close(m); close(s);
		return;
	case 2:
		if (openpty(&m, &s, NULL, NULL, NULL) != 0) { r("openpty=-1 errno=%d", errno); return; }
		r("grant=%d unlock=%d", grantpt(m), unlockpt(m));
		close(m); close(s);
		return;
	case 3:
		if (openpty(&m, &s, NULL, NULL, NULL) != 0) { r("openpty=-1 errno=%d", errno); return; }
		pipe(pfd);
		r("pty=%d pipe=%d", isatty(s), isatty(pfd[0]));
		close(pfd[0]); close(pfd[1]); close(m); close(s);
		return;
	case 4:
		pipe(pfd);
		errno = 0;
		k = tcgetattr(pfd[0], &tio);
		r("neg1=%d enotty=%d", k == -1, errno == ENOTTY);
		close(pfd[0]); close(pfd[1]);
		return;
	case 5:
		memset(&tio, 0, sizeof tio);
		k = cfsetspeed(&tio, (speed_t)9999);
		r("ret=%d", k);
		return;
	case 6:
		if (openpty(&m, &s, NULL, NULL, NULL) != 0) { r("openpty=-1 errno=%d", errno); return; }
		tcgetattr(s, &tio);
		k = tcsetattr(s, TCSADRAIN, &tio);
		{
			struct termios t2;
			tcgetattr(s, &t2);
			r("k=%d same_lflag=%d", k, t2.c_lflag == tio.c_lflag);
		}
		close(m); close(s);
		return;
	case 7:
		if (openpty(&m, &s, NULL, NULL, NULL) != 0) { r("openpty=-1 errno=%d", errno); return; }
		{
			const char *pn = ptsname(m);
			const char *tn = ttyname(s);
			r("both_nonnull=%d eq=%d", pn != NULL && tn != NULL,
			    pn && tn && strcmp(pn, tn) == 0);
		}
		close(m); close(s);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: syslog corners 6 ---------------- */

static void
c230_vlog(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsyslog(LOG_ERR, fmt, ap);
	va_end(ap);
}

static int
c230_syslog_file_contains(const char *path, const char *needle)
{
	char b[4096];
	FILE *f = fopen(path, "r");
	size_t n;
	if (!f) return -1;
	n = fread(b, 1, sizeof b - 1, f);
	b[n] = 0;
	fclose(f);
	return strstr(b, needle) != NULL;
}

static void
case_syslog6(int i)
{
	char path[PATH_MAX];
	int k, saved, fd;
	snprintf(path, sizeof path, "%s/sl6-%d", c183_wd, i);
	switch (i) {
	case 0:
		saved = dup(2);
		fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (fd < 0 || saved < 0) { r("redirect=-1 errno=%d", errno); return; }
		dup2(fd, 2);
		openlog("C230", LOG_PERROR, LOG_USER);
		syslog(LOG_ERR, "markerC230");
		closelog();
		dup2(saved, 2);
		close(saved); close(fd);
		r("contains_marker=%d contains_ident=%d",
		    c230_syslog_file_contains(path, "markerC230"),
		    c230_syslog_file_contains(path, "C230["));
		return;
	case 1:
		saved = dup(2);
		fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (fd < 0 || saved < 0) { r("redirect=-1 errno=%d", errno); return; }
		dup2(fd, 2);
		openlog("C230", LOG_PERROR, LOG_USER);
		c230_vlog("%s=%d", "val", 42);
		closelog();
		dup2(saved, 2);
		close(saved); close(fd);
		r("contains_val=%d", c230_syslog_file_contains(path, "val=42"));
		return;
	case 2:
		saved = dup(2);
		fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (fd < 0 || saved < 0) { r("redirect=-1 errno=%d", errno); return; }
		dup2(fd, 2);
		openlog("C230", LOG_CONS | LOG_PERROR, LOG_USER);
		syslog(LOG_ERR, "markerC230b");
		closelog();
		dup2(saved, 2);
		close(saved); close(fd);
		r("contains_marker=%d", c230_syslog_file_contains(path, "markerC230b"));
		return;
	case 3:
		(void)setlogmask(LOG_UPTO(LOG_WARNING));
		k = setlogmask(0);
		r("err_bit=%d crit_bit=%d warn_bit=%d info_bit=%d debug_bit=%d",
		    (k & LOG_MASK(LOG_ERR)) != 0, (k & LOG_MASK(LOG_CRIT)) != 0,
		    (k & LOG_MASK(LOG_WARNING)) != 0, (k & LOG_MASK(LOG_INFO)) != 0,
		    (k & LOG_MASK(LOG_DEBUG)) != 0);
		return;
	case 4:
		closelog();
		openlog(NULL, LOG_PID, LOG_USER);
		k = setlogmask(0);
		r("prev_ff=%d", (unsigned)k == 0xFF);
		closelog();
		return;
	case 5:
		r("fac32_is0=%d pri3=%d", LOG_FAC(LOG_MAKEPRI(32, LOG_ERR)) == 0,
		    LOG_PRI(LOG_MAKEPRI(32, LOG_ERR)) == LOG_ERR);
		return;
	case 6:
		(void)setlogmask(LOG_MASK(LOG_EMERG) | LOG_MASK(LOG_DEBUG));
		k = setlogmask(0);
		r("exact=%d", k == (LOG_MASK(LOG_EMERG) | LOG_MASK(LOG_DEBUG)));
		return;
	case 7:
		closelog();
		closelog();
		closelog();
		openlog("C230", LOG_NDELAY, LOG_USER);
		k = setlogmask(0);
		r("prev_nonzero=%d", k != 0);
		closelog();
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: wide-string corners 2 ---------------- */

static void
case_wcs2(int i)
{
	wchar_t dst[32];
	wchar_t *p;
	switch (i) {
	case 0:
		r("eq0=%d lt0=%d gt0=%d", wcscasecmp(L"AbC", L"aBc") == 0,
		    wcscasecmp(L"abc", L"abd") < 0, wcscasecmp(L"abd", L"abc") > 0);
		return;
	case 1:
		r("n3eq0=%d n0=%d n2lt=%d", wcsncasecmp(L"abcX", L"ABCx", 3) == 0,
		    wcsncasecmp(L"abc", L"xyz", 0) == 0, wcsncasecmp(L"abc", L"abd", 3) < 0);
		return;
	case 2: {
		wchar_t *d = wcsdup(L"wide216");
		r("nonnull=%d len=%zu eq=%d", d != NULL, d ? wcslen(d) : 0,
		    d && wcscmp(d, L"wide216") == 0);
		free(d);
		d = wcsdup(L"");
		r(" empty_nonnull=%d len0=%d", d != NULL, d && d[0] == 0);
		free(d);
		return;
	}
	case 3:
		memset(dst, L'Q', sizeof dst);
		p = wcpcpy(dst, L"abc");
		r("off=%ld eq=%d nul=%d", (long)(p - dst), wcscmp(dst, L"abc") == 0, dst[3] == 0);
		return;
	case 4:
		memset(dst, L'Q', sizeof dst);
		p = wcpncpy(dst, L"ab", 5);
		r("off2=%ld pad0=%d,%d,%d", (long)(p - dst), dst[2] == 0, dst[3] == 0, dst[4] == 0);
		memset(dst, L'Q', sizeof dst);
		p = wcpncpy(dst, L"abcdef", 3);
		r(" off3=%ld last=%d", (long)(p - dst), dst[2] == L'c');
		return;
	case 5: {
		const wchar_t *s = L"abca";
		const wchar_t *s2 = L"abc";
		r("rchr_off=%ld chr0=%d chr_off=%ld",
		    (long)(wcsrchr(s, L'a') - s), wcschr(s2, 0) == s2 + 3,
		    (long)(wcschr(s, L'c') - s));
		return;
	}
	case 6: {
		const wchar_t *s = L"hello";
		r("pbrk_off=%ld spn=%zu cspn=%zu",
		    (long)(wcspbrk(s, L"ol") - s),
		    wcsspn(s, L"he"), wcscspn(s, L"ol"));
		return;
	}
	case 7: {
		wchar_t a[] = { L'a', 0, L'b' };
		wchar_t b[] = { L'a', 0, L'c' };
		r("embedded_eq0=%d spn=%zu", wcscmp(a, b) == 0, wcsspn(L"aab1", L"ab"));
		return;
	}
	case 8:
		r("nlen_trunc=%zu nlen_full=%zu", wcsnlen(L"abc", 2), wcsnlen(L"ab", 10));
		return;
	case 9: {
		wchar_t a[] = { L'x', L'y', L'z' };
		wchar_t b[] = { L'x', L'y', L'z' };
		wchar_t c[] = { L'x', L'w', L'z' };
		r("wmemcmp_eq=%d wmemcmp_ne=%d wmemchr_off=%ld",
		    wmemcmp(a, b, 3) == 0, wmemcmp(a, c, 3) != 0,
		    (long)(wmemchr(a, L'y', 3) - a));
		return;
	}
	case 10:
		if (!setlocale(LC_CTYPE, "en_US.UTF-8")) { r("SKIP no en_US.UTF-8"); return; }
		r("lower_e=%d upper_e=%d alpha_class=%d",
		    towlower(L'\xc9') == L'\xe9', towupper(L'\xe9') == L'\xc9',
		    wctype("alpha") != NULL);
		return;
	case 11:
		setlocale(LC_CTYPE, "C");
		r("del_neg1=%d a_one=%d", wcwidth(0x7f) == -1, wcwidth(L'a') == 1);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: string corners 2 ---------------- */

static void
case_str2(int i)
{
	char dst[64];
	char *p, *tok, *saveptr, *s;
	switch (i) {
	case 0: {
		const char *h = "hello";
		r("off2=%d n2_null=%d",
		    strnstr(h, "ll", 5) == h + 2,
		    strnstr(h, "ll", 2) == NULL);
		return;
	}
	case 1: {
		const char *h = "hello";
		r("empty_needle_at_start=%d", strnstr(h, "", 3) == h);
		return;
	}
	case 2: {
		const char *h = "HeLLo";
		r("off2=%d absent_null=%d",
		    strcasestr(h, "ll") == h + 2,
		    strcasestr("abc", "D") == NULL);
		return;
	}
	case 3:
		r("eq0=%d ne=%d prefix_eq0=%d",
		    timingsafe_bcmp("abc", "abc", 3) == 0,
		    timingsafe_bcmp("abc", "abd", 3) != 0,
		    timingsafe_bcmp("abc", "abcX", 3) == 0);
		return;
	case 4:
		memset(dst, 'Q', sizeof dst);
		r("ret=%zu dst=%s", strlcpy(dst, "hello world", 4), esc(dst));
		memset(dst, 'Q', sizeof dst);
		r(" ret0=%zu unchanged=%d", strlcpy(dst, "hello world", 0), dst[0] == 'Q');
		return;
	case 5:
		strcpy(dst, "ab");
		r("ret=%zu dst=%s", strlcat(dst, "cdef", 4), esc(dst));
		return;
	case 6: {
		char *orig = strdup(",,a,");
		s = orig;
		tok = strsep(&s, ",");
		r("t1=[%s]", esc(tok));
		tok = strsep(&s, ",");
		r(" t2=[%s]", esc(tok));
		tok = strsep(&s, ",");
		r(" t3=[%s]", esc(tok));
		tok = strsep(&s, ",");
		r(" t4=[%s]", esc(tok));
		r(" t5null=%d", strsep(&s, ",") == NULL);
		free(orig);
		return;
	}
	case 7:
		s = strdup("a,b;c");
		tok = strtok_r(s, ",", &saveptr);
		r("t1=%s", esc(tok));
		tok = strtok_r(NULL, ";", &saveptr);
		r(" t2=%s", esc(tok));
		r(" t3=%s", esc(strtok_r(NULL, ";", &saveptr)));
		return;
	case 8:
		r("spn=%zu cspn=%zu pbrk_off=%ld",
		    strspn("aab1", "ab"), strcspn("aab1", "1"),
		    (long)(strpbrk("aab1", "1") - "aab1"));
		return;
	case 9: {
		const char *h = "abc";
		r("chrnul_off=%ld chrnul_end=%d",
		    (long)(strchrnul(h, 'b') - h),
		    strchrnul(h, 0) == h + 3);
		return;
	}
	case 10:
		memset(dst, 'Q', sizeof dst);
		r("sz_ok=%d x=%d", memset_s(dst, sizeof dst, 'x', 3) == 0, dst[0] == 'x' && dst[2] == 'x');
		r(" over_ret_ne0=%d", memset_s(dst, 4, 'y', 9) != 0);
		return;
	case 11:
		memset(dst, 'Q', sizeof dst);
		p = stpcpy(dst, "abc");
		r("stpcpy_off=%ld nul=%d", (long)(p - dst), *p == 0);
		memset(dst, 'Q', sizeof dst);
		p = stpncpy(dst, "ab", 5);
		r(" stpncpy_off=%ld pad=%d,%d", (long)(p - dst), dst[2] == 0, dst[4] == 0);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: nftw corners 2 ---------------- */

static void
case_nftw2(int i)
{
	mktree();
	switch (i) {
	case 0: nftw_run("top", FTW_PHYS, 10, "link"); break;
	case 1: nftw_run("top", FTW_PHYS | FTW_DEPTH, 10, NULL); break;
	case 2: nftw_run("top/flink", FTW_PHYS, 10, NULL); break;
	case 3: nftw_run("top", FTW_PHYS, 0, NULL); break;
	case 4: nftw_run("top", FTW_MOUNT, 10, NULL); break;
	case 5: nftw_run("top/broken", FTW_PHYS, 10, NULL); break;
	case 6: nftw_run("top/a.txt", FTW_PHYS, 10, NULL); break;
	case 7: nftw_run("top", FTW_PHYS | FTW_CHDIR, 10, "top/d1/sub"); break;
	default: r("nocase");
	}
}

/* ---------------- C230: spawn corners 2 ---------------- */

static void
case_spawn2(int i)
{
	posix_spawn_file_actions_t fa;
	pid_t pid;
	int rc, st;
	char path[PATH_MAX];
	char b[256];
	snprintf(path, sizeof path, "%s/sp2-%d.out", c183_wd, i);
	switch (i) {
	case 0: {
		char *av[] = { (char *)self_path, "--spawn-child", NULL };
		rc = posix_spawn(&pid, self_path, NULL, NULL, av, environ);
		if (rc != 0) { r("rc=%d", rc); return; }
		waitpid(pid, &st, 0);
		r("rc=%d exited=%d code=%d", rc, WIFEXITED(st) != 0,
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	}
	case 1: {
		char *av[] = { (char *)"no-such-prog-zz216", NULL };
		errno = 0;
		rc = posix_spawn(&pid, "no-such-prog-zz216", NULL, NULL, av, environ);
		r("rc=%d enoent=%d", rc, rc == ENOENT);
		return;
	}
	case 2:
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addclose(&fa, STDERR_FILENO);
		{
			char *av[] = { (char *)self_path, "--spawn-child", NULL };
			rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		}
		posix_spawn_file_actions_destroy(&fa);
		if (rc != 0) { r("rc=%d", rc); return; }
		waitpid(pid, &st, 0);
		r("exited=%d code=%d", WIFEXITED(st) != 0, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	case 3: {
		int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		FILE *f;
		size_t n;
		if (fd < 0) { r("open=-1 errno=%d", errno); return; }
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_adddup2(&fa, fd, STDOUT_FILENO);
		{
			char *av[] = { (char *)self_path, "--spawn-child", NULL };
			rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		}
		posix_spawn_file_actions_destroy(&fa);
		close(fd);
		if (rc != 0) { r("rc=%d", rc); return; }
		waitpid(pid, &st, 0);
		f = fopen(path, "r");
		n = f ? fread(b, 1, sizeof b - 1, f) : 0;
		b[n] = 0;
		if (f) fclose(f);
		r("code=%d content=%s n=%zu", WIFEXITED(st) ? WEXITSTATUS(st) : -1, esc(b), n);
		return;
	}
	case 4:
		posix_spawn_file_actions_init(&fa);
		rc = posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, path,
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		{
			char *av[] = { (char *)self_path, "--spawn-child", NULL };
			int rc2 = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
			posix_spawn_file_actions_destroy(&fa);
			if (rc2 != 0) { r("addopen=%d spawn=%d", rc, rc2); return; }
		}
		waitpid(pid, &st, 0);
		{
			FILE *f = fopen(path, "r");
			size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0;
			b[n] = 0;
			if (f) fclose(f);
			r("addopen=%d content=%s n=%zu", rc, esc(b), n);
		}
		return;
	case 5: {
		char *av[] = { "no-such-prog-zz216", NULL };
		rc = posix_spawnp(&pid, "no-such-prog-zz216-xyz", NULL, NULL, av, environ);
		r("rc=%d enoent=%d", rc, rc == ENOENT);
		return;
	}
	case 6: {
		char *av[] = { (char *)self_path, "--spawn-child", NULL };
		posix_spawnattr_t attr;
		posix_spawnattr_init(&attr);
		rc = posix_spawn(&pid, self_path, NULL, &attr, av, environ);
		posix_spawnattr_destroy(&attr);
		if (rc != 0) { r("rc=%d", rc); return; }
		waitpid(pid, &st, 0);
		r("exited=%d code=%d", WIFEXITED(st) != 0, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	}
	case 7:
		posix_spawn_file_actions_init(&fa);
		rc = posix_spawn_file_actions_addclose(&fa, 9999);
		r("addclose_return=%d", rc);
		posix_spawn_file_actions_destroy(&fa);
		return;
	case 8: {
		char *av[] = { (char *)self_path, "--spawn-child", NULL };
		char *env2[] = { "C230_SPAWNENV=1", NULL };
		rc = posix_spawn(&pid, self_path, NULL, NULL, av, env2);
		if (rc != 0) { r("rc=%d", rc); return; }
		waitpid(pid, &st, 0);
		r("exited=%d code=%d", WIFEXITED(st) != 0, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	}
	case 9: {
		/* child with stdout closed: --spawn-child write fails EBADF -> exit 3 */
		char *av[] = { (char *)self_path, "--spawn-child", NULL };
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addclose(&fa, STDOUT_FILENO);
		rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		if (rc != 0) { r("rc=%d", rc); return; }
		waitpid(pid, &st, 0);
		r("exited=%d code=%d is3=%d", WIFEXITED(st) != 0,
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1,
		    WIFEXITED(st) && WEXITSTATUS(st) == 3);
		return;
	}
	default: r("nocase"); return;
	}
}


/* ---------------- C230: stdio corners 9 ---------------- */

static void
case_stdio9(int i)
{
	char b[64], path[PATH_MAX];
	char *line = NULL;
	size_t cap = 0;
	FILE *f;
	int k, k2;
	memset(b, 0, sizeof b);
	snprintf(path, sizeof path, "%s/st9-%d", c183_wd, i);
	switch (i) {
	case 0:
		f = tmpfile();
		fputs("one\ntwo", f);
		rewind(f);
		k = (int)getline(&line, &cap, f);
		k2 = (int)getline(&line, &cap, f);
		r("k1=%d k2=%d line2=%s cap_ge8=%d", k, k2, esc(line), cap >= 8);
		free(line);
		fclose(f);
		break;
	case 1:
		f = tmpfile();
		k = (int)getline(&line, &cap, f);
		r("eof_k=%d line_null=%d feof=%d", k, line == NULL, feof(f) != 0);
		free(line);
		fclose(f);
		break;
	case 2:
		f = tmpfile();
		fputs("abc", f);
		rewind(f);
		k = fgetc(f);
		r("c=%d", k);
		r(" fread0=%zu tell=%ld", fread(b, 1, 0, f), ftell(f));
		r(" fwrite0=%zu tell=%ld", fwrite("z", 1, 0, f), ftell(f));
		fclose(f);
		break;
	case 3:
		f = tmpfile();
		fputs("ab", f);
		fseek(f, 0, SEEK_END);
		k = fgetc(f);
		k2 = feof(f) != 0;
		clearerr(f);
		r("eofc=%d feof=%d cleared=%d next=%d", k, k2, feof(f) == 0, fgetc(f));
		fclose(f);
		break;
	case 4:
		f = tmpfile();
		fputs("ab", f);
		rewind(f);
		(void)fgetc(f);
		(void)fgetc(f);
		k = fgetc(f);
		r("ateof=%d unget_eof=%d next=%d", k == EOF, ungetc(EOF, f), fgetc(f));
		fclose(f);
		break;
	case 5:
		f = tmpfile();
		k = fputc('x', f);
		rewind(f);
		k2 = fputc('y', f);
		r("put=%d put_after_rewind=%d tell=%ld", k, k2, ftell(f));
		fclose(f);
		break;
	case 6:
		f = fopen(path, "w");
		if (!f) { r("open_null errno=%d", errno); break; }
		fputs("data", f);
		fclose(f);
		f = fopen(path, "r");
		k = fseek(f, -2, SEEK_END);
		r("seek_end_m2=%d last2=%d%c tell=%ld", k, fgetc(f), fgetc(f), ftell(f));
		fclose(f);
		break;
	case 7:
		f = fopen(path, "r");
		r("open_missing=%d errno_enoent=%d", f == NULL, errno == ENOENT);
		break;
	case 8:
		f = tmpfile();
		fputs("q", f);
		rewind(f);
		memset(b, 0, sizeof b);
		{
			char *fg = fgets(b, 1, f);
			k = fg == b;
		}
		k2 = b[0] == 0;
		r("size1_ret_b=%d empty=%d tell=%ld", k, k2, ftell(f));
		fclose(f);
		break;
	case 9:
		f = tmpfile();
		fputs("hello", f);
		rewind(f);
		k = (int)fread(b, 2, 2, f);
		k2 = (int)ftell(f);
		r("n=%d tell=%d feof=%d", k, k2, feof(f) != 0);
		fclose(f);
		break;
	case 10:
		f = tmpfile();
		k = setvbuf(f, NULL, _IOLBF, 0);
		r("linebuf=%d", k);
		fclose(f);
		break;
	case 11:
		touch(path);
		k = remove(path);
		k2 = remove(path);
		r("rm=%d rm_again=%d enoent=%d", k, k2, errno == ENOENT);
		break;
	case 12: {
		char p2[PATH_MAX];
		FILE *g;
		snprintf(p2, sizeof p2, "%s/st9-ren", c183_wd);
		f = fopen(path, "w");
		if (f) fclose(f);
		k = rename(path, p2);
		g = fopen(p2, "r");
		r("rename=%d exists=%d", k, g != NULL);
		if (g) fclose(g);
		break;
	}
	case 13:
		f = tmpfile();
		k = fileno(f);
		r("fileno_nonneg=%d isatty=%d", k >= 0, isatty(k));
		fclose(f);
		r(" after_close=%d", 1);
		break;
	default: r("nocase");
	}
}

/* ---------------- C230: printf corners 8 ---------------- */

static void
case_pf8(int i)
{
	char b[1024];
	int n;
	memset(b, 0, sizeof b);
	switch (i) {
	case 0: n = snprintf(b, sizeof b, "%s|%s", (char *)NULL, "x"); r("n=%d out=%s", n, esc(b)); return;
	case 1: n = snprintf(b, sizeof b, "[%10s][%-10s]", "ab", "cd"); r("n=%d out=%s", n, esc(b)); return;
	case 2: n = snprintf(b, sizeof b, "%*s|%.*s", -6, "xy", -1, "abcdef"); r("n=%d out=%s", n, esc(b)); return;
	case 3: n = snprintf(b, sizeof b, "%d|%d|%d", INT_MIN, INT_MAX, -INT_MAX); r("n=%d out=%s", n, esc(b)); return;
	case 4: n = snprintf(b, sizeof b, "%u|%u|%x", UINT_MAX, 0u - 1u, UINT_MAX); r("n=%d out=%s", n, esc(b)); return;
	case 5: n = snprintf(b, sizeof b, "%.2f|%.2f|%.0f|%.1f", 2.675, 1.005, 0.5, 2.25); r("n=%d out=%s", n, esc(b)); return;
	case 6: n = snprintf(b, sizeof b, "%e|%E|%g|%G", 12345.678, 0.0000123, 100000.0, 1000000.0); r("n=%d out=%s", n, esc(b)); return;
	case 7: n = snprintf(b, sizeof b, "%a|%a", 0.0, ldexp(1.0, -1074)); r("n=%d out=%s", n, esc(b)); return;
	case 8: {
		errno = 0;
		n = snprintf(b, sizeof b, "%lc", (wint_t)0xffffffffu);
		r("n=%d errno=%d eilseq=%d", n, errno, errno == EILSEQ);
		return;
	}
	case 9: n = snprintf(b, sizeof b, "%.30f", 0.1); r("n=%d out=%s", n, esc(b)); return;
	case 10: n = snprintf(b, sizeof b, "%'d|%'d", 1234567, -1234); r("n=%d out=%s", n, esc(b)); return;
	case 11: {
		int cnt = -1;
		n = snprintf(b, sizeof b, "abc%hhn", (unsigned char *)&cnt);
		r("n=%d cnt_lo=%d", n, cnt & 0xff);
		return;
	}
	case 12: n = snprintf(b, sizeof b, "%3$d-%2$d-%1$d", 2024, 2, 29); r("n=%d out=%s", n, esc(b)); return;
	case 13: n = snprintf(b, sizeof b, "%jd|%zu|%td", (intmax_t)-9, (size_t)9, (ptrdiff_t)-3); r("n=%d out=%s", n, esc(b)); return;
	case 14: n = snprintf(b, sizeof b, "%p|%p", (void *)0, (void *)0xdeadbeef); r("n=%d out=%s", n, esc(b)); return;
	case 15: n = snprintf(b, sizeof b, "%#08x|%#08o", 0x123, 8); r("n=%d out=%s", n, esc(b)); return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: scanf corners 9 ---------------- */

static void
case_sc9(int i)
{
	char s[64], s2[64];
	int d = -99, n1 = -1, ret;
	double f = -99;
	void *p = NULL;
	char *alloc = NULL;
	memset(s, 0, sizeof s);
	memset(s2, 0, sizeof s2);
	switch (i) {
	case 0:
		ret = sscanf("4294967295", "%u", (unsigned *)&d);
		r("ret=%d u=%u", ret, (unsigned)d);
		return;
	case 1:
		ret = sscanf("-1", "%u", (unsigned *)&d);
		r("ret=%d ismax=%d", ret, (unsigned)d == UINT_MAX);
		return;
	case 2:
		ret = sscanf("  +42", "%d", &d);
		r("ret=%d d=%d", ret, d);
		return;
	case 3:
		ret = sscanf("0b101", "%i", &d);
		r("ret=%d d=%d", ret, d);
		return;
	case 4:
		ret = sscanf("inf", "%lf", &f);
		r("ret=%d isinf=%d pos=%d", ret, isinf(f) != 0, f > 0);
		return;
	case 5:
		ret = sscanf("nan", "%lf", &f);
		r("ret=%d isnan=%d", ret, isnan(f) != 0);
		return;
	case 6:
		ret = sscanf("0x10", "%p", &p);
		r("ret=%d p_ok=%d", ret, p == (void *)0x10);
		return;
	case 7:
		ret = sscanf("", "%d", &d);
		r("ret_eof=%d", ret == EOF);
		return;
	case 8:
		ret = sscanf("abc", "%d", &d);
		r("ret0=%d", ret == 0);
		return;
	case 9:
		ret = sscanf("abcdef", "%3s%n", s, &n1);
		r("ret=%d s=%s n=%d", ret, esc(s), n1);
		return;
	case 10:
		ret = sscanf("hi there", "%*s%ms", &alloc);
		r("ret=%d val=%s", ret, alloc ? esc(alloc) : "(null)");
		free(alloc);
		return;
	case 11:
		ret = sscanf("12x34", "%d%*c%d", &d, &n1);
		r("ret=%d d=%d next=%d", ret, d, n1);
		return;
	case 12:
		ret = sscanf("3.25", "%lf", &f);
		r("ret=%d q=%d", ret, f == 3.25);
		return;
	case 13:
		ret = sscanf("xyz", "%ms", &alloc);
		r("ret=%d eq=%d", ret, alloc && strcmp(alloc, "xyz") == 0);
		free(alloc);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: multibyte corners 8 ---------------- */

static void
case_mb8(int i)
{
	char mb[64];
	wchar_t wc[32];
	mbstate_t st;
	size_t n;
	memset(mb, 0, sizeof mb);
	memset(wc, 0, sizeof wc);
	memset(&st, 0, sizeof st);
	switch (i) {
	case 0: {
		const char *src = "hello";
		n = mbsrtowcs(NULL, &src, 3, &st);
		r("count_n=%zu", n);
		return;
	}
	case 1: {
		const wchar_t *src = L"hi";
		n = wcsrtombs(NULL, &src, 1, &st);
		r("wcount=%zu", n);
		return;
	}
	case 2:
		errno = 0;
		n = mbrtowc(wc, "\xff", 1, &st);
		r("inv=%zu eilseq=%d", n == (size_t)-1, errno == EILSEQ);
		return;
	case 3:
		n = mbrtowc(wc, "A", 1, &st);
		r("one=%zu wc=%ld", n, (long)wc[0]);
		return;
	case 4:
		n = mbtowc(NULL, "xy", 2);
		r("nullwc=%zu", n);
		return;
	case 5:
		n = wctomb(NULL, L'Q');
		r("nullmb=%zu", n);
		return;
	case 6:
		r("btowc_a=%d wctob_a=%d btowc_eof=%ld", btowc('a') == L'a',
		    wctob(L'a') == 'a', (long)btowc(EOF));
		return;
	case 7: {
		char *srcp = (char *)"abcdef";
		n = mbsnrtowcs(wc, (const char **)&srcp, 4, 2, &st);
		r("snrt_n=%zu wc1=%ld", n, (long)wc[1]);
		return;
	}
	case 8: {
		wchar_t *srcp = L"abcdef";
		n = wcsnrtombs(mb, (const wchar_t **)&srcp, 4, 3, &st);
		r("snrt_w=%zu mb2=%d mb3nul=%d", n, mb[2], mb[3] == 0);
		return;
	}
	case 9:
		n = mbrlen("ab", 1, &st);
		r("mbrlen_ok=%zu init=%d", n, mbrlen("", 0, &st) == (size_t)-2);
		return;
	case 10:
		errno = 0;
		n = wcrtomb(mb, (wchar_t)-1, &st);
		r("wcrtomb_inv=%zu eilseq=%d", n == (size_t)-1, errno == EILSEQ);
		return;
	case 11:
		n = mbstowcs(wc, "wcs", 8);
		r("mbstowcs=%zu eq=%d", n, wcscmp(wc, L"wcs") == 0);
		return;
	case 12:
		n = wcstombs(mb, L"mbc", 8);
		r("wcstombs=%zu eq=%d", n, strcmp(mb, "mbc") == 0);
		return;
	case 13:
		r("mblen_null=%zu mblen_a=%zu", mblen(NULL, 0), mblen("a", 1));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: locale _l corners 8 ---------------- */

static void
case_loc8(int i)
{
	locale_t loc, c_loc;
	char buf[256];
	size_t n;
	int k;
	loc = duplocale(LC_GLOBAL_LOCALE);
	c_loc = newlocale(LC_ALL_MASK, "C", NULL);
	switch (i) {
	case 0:
		r("c_strcasecmp=%d", strcasecmp_l("AbC", "aBc", c_loc) == 0);
		return;
	case 1:
		r("c_strncasecmp=%d,%d", strncasecmp_l("abcX", "ABCy", 3, c_loc) == 0,
		    strncasecmp_l("abc", "abd", 3, c_loc) < 0);
		return;
	case 2:
		r("c_strcoll=%d,%d,%d", strcoll_l("abc", "abd", c_loc) < 0,
		    strcoll_l("same", "same", c_loc) == 0, strcoll_l("b", "a", c_loc) > 0);
		return;
	case 3:
		n = strxfrm_l(buf, "abc", sizeof buf, c_loc);
		r("xfrm_n=%zu eq=%d", n, strcmp(buf, "abc") == 0);
		return;
	case 4:
		r("c_wcscoll=%d", wcscoll_l(L"abc", L"abd", c_loc) < 0);
		return;
	case 5:
		r("c_wcscasecmp=%d", wcscasecmp_l(L"AbC", L"aBc", c_loc) == 0);
		return;
	case 6: {
		locale_t bad = newlocale(LC_ALL_MASK, "no-such-locale-zz223", NULL);
		r("bad_null=%d errno_pred=%d", bad == (locale_t)0, errno != 0);
		return;
	}
	case 7: {
		locale_t prev = uselocale(c_loc);
		locale_t dup2 = duplocale(c_loc);
		k = freelocale(c_loc);
		r("use_prev_nonnull=%d free=%d dup_ok=%d", prev != NULL, k, dup2 != (locale_t)0);
		if (dup2 != (locale_t)0)
			freelocale(dup2);
		return;
	}
	case 8:
		if (loc == (locale_t)0) { r("SKIP dup global null"); return; }
		k = strcasecmp_l("KEY", "key", loc);
		r("global_case=%d", k == 0);
		return;
	case 9:
		uselocale((locale_t)0);
		r("restore_ok=%d", strcmp(setlocale(LC_CTYPE, "C"), "C") == 0);
		return;
	case 10:
		errno = 0;
		r("strcoll_errno0=%d", (strcoll_l("a", "b", c_loc) < 0) && errno == 0);
		return;
	case 11: {
		locale_t en = newlocale(LC_ALL_MASK, "en_US.UTF-8", NULL);
		if (en == (locale_t)0) { r("SKIP no en_US.UTF-8"); return; }
		r("en_case=%d", strcasecmp_l("HELLO", "hello", en) == 0);
		freelocale(en);
		return;
	}
	case 12:
		n = strxfrm_l(buf, "", sizeof buf, c_loc);
		r("xfrm_empty=%zu nul=%d", n, buf[0] == 0);
		return;
	case 13:
		r("case_bytes=%d,%d", strcasecmp_l("\x80", "\x80", c_loc) == 0,
		    strcasecmp_l("a", "A", c_loc) == 0);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: iconv corners 9 ---------------- */

static void
case_iconv9(int i)
{
	iconv_t cd;
	char inb[64], outb[64];
	char *ip, *op;
	size_t il, ol, n;
	switch (i) {
	case 0:
		errno = 0;
		cd = iconv_open("NO-SUCH-ENC-223", "UTF-8");
		r("badto=%d einval=%d", cd == (iconv_t)-1, errno == EINVAL);
		return;
	case 1:
		errno = 0;
		cd = iconv_open("UTF-8", "NO-SUCH-ENC-223");
		r("badfrom=%d einval=%d", cd == (iconv_t)-1, errno == EINVAL);
		return;
	case 2:
		cd = iconv_open("UTF-8", "UTF-8");
		memcpy(inb, "ab", 2); il = 2; ip = inb; op = outb; ol = sizeof outb;
		n = iconv(cd, &ip, &il, &op, &ol);
		r("n=%zu left=%zu out=%s", n, il, escb(outb, 2));
		iconv_close(cd);
		return;
	case 3:
		cd = iconv_open("ISO-8859-1", "UTF-8");
		memcpy(inb, "a\xc3\xa9", 3); il = 3; ip = inb; op = outb; ol = sizeof outb;
		n = iconv(cd, &ip, &il, &op, &ol);
		r("n=%zu e9=%d", n, (unsigned char)outb[1] == 0xe9);
		iconv_close(cd);
		return;
	case 4:
		cd = iconv_open("UTF-7", "UTF-8");
		memcpy(inb, "hi", 2); il = 2; ip = inb; op = outb; ol = sizeof outb;
		n = iconv(cd, &ip, &il, &op, &ol);
		r("utf7_n=%zu out=%s", n, escb(outb, 2));
		iconv_close(cd);
		return;
	case 5:
		cd = iconv_open("UTF-8", "KOI8-R");
		memcpy(inb, "\xf7", 1); il = 1; ip = inb; op = outb; ol = sizeof outb;
		n = iconv(cd, &ip, &il, &op, &ol);
		r("koi8_n=%zu outlen=%d", n, ol != sizeof outb);
		hexshow("koi8out", outb, sizeof outb - ol);
		iconv_close(cd);
		return;
	case 6:
		cd = iconv_open("UTF-8", "WINDOWS-1252");
		memcpy(inb, "\x93", 1); il = 1; ip = inb; op = outb; ol = sizeof outb;
		n = iconv(cd, &ip, &il, &op, &ol);
		hexshow("w1252", outb, sizeof outb - ol);
		r(" n=%zu", n);
		iconv_close(cd);
		return;
	case 7:
		cd = iconv_open("UTF-32BE", "UTF-8");
		memcpy(inb, "A", 1); il = 1; ip = inb; op = outb; ol = sizeof outb;
		n = iconv(cd, &ip, &il, &op, &ol);
		hexshow("u32be", outb, sizeof outb - ol);
		r(" n=%zu", n);
		iconv_close(cd);
		return;
	case 8:
		cd = iconv_open("UTF-8//IGNORE", "UTF-8");
		memcpy(inb, "a\xff" "b", 3); il = 3; ip = inb; op = outb; ol = sizeof outb;
		n = iconv(cd, &ip, &il, &op, &ol);
		r("ignore_n=%zu left=%zu out=%s", n, il, escb(outb, 2));
		iconv_close(cd);
		return;
	case 9:
		cd = iconv_open("UTF-8", "UTF-16LE");
		memcpy(inb, "A\0", 2); il = 2; ip = inb; op = outb; ol = sizeof outb;
		n = iconv(cd, &ip, &il, &op, &ol);
		r("u16le_n=%zu out=%s", n, escb(outb, 1));
		iconv_close(cd);
		return;
	case 10:
		cd = iconv_open("SHIFT_JIS", "UTF-8");
		memcpy(inb, "\xe3\x81\x82", 3); il = 3; ip = inb; op = outb; ol = sizeof outb;
		n = iconv(cd, &ip, &il, &op, &ol);
		hexshow("sjis", outb, sizeof outb - ol);
		r(" n=%zu", n);
		iconv_close(cd);
		return;
	case 11:
		cd = iconv_open("UTF-8", "UTF-8");
		ip = NULL; il = 0; op = NULL; ol = 0;
		n = iconv(cd, &ip, &il, &op, &ol);
		r("reset_n=%zu", n);
		iconv_close(cd);
		return;
	case 12:
		cd = iconv_open("EUC-JP", "UTF-8");
		memcpy(inb, "\xe3\x81\x82", 3); il = 3; ip = inb; op = outb; ol = sizeof outb;
		n = iconv(cd, &ip, &il, &op, &ol);
		hexshow("eucjp", outb, sizeof outb - ol);
		r(" n=%zu", n);
		iconv_close(cd);
		return;
	case 13:
		cd = iconv_open("UTF-8", "ISO-2022-JP");
		memcpy(inb, "\x1b$B$\"\x1b(B", 8); il = 8; ip = inb; op = outb; ol = sizeof outb;
		n = iconv(cd, &ip, &il, &op, &ol);
		hexshow("2022jp", outb, sizeof outb - ol);
		r(" n=%zu", n);
		iconv_close(cd);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: regex corners 10 ---------------- */

static void
case_reg10(int i)
{
	regex_t re;
	regmatch_t m[4];
	const char *s;
	int k;
	char errbuf[128];
	memset(&re, 0, sizeof re);
	memset(m, 0, sizeof m);
	switch (i) {
	case 0:
		k = regcomp(&re, "b+", REG_EXTENDED);
		s = "aabbbcc";
		if (k == 0) { r("match=%d so=%lld eo=%lld", regexec(&re, s, 0, NULL, 0) == 0, 0LL, 0LL); regfree(&re); }
		else r("comp=%d", k);
		return;
	case 1: {
		k = regcomp(&re, "b+", REG_EXTENDED | REG_STARTEND);
		if (k) { r("comp=%d", k); return; }
		m[0].rm_so = 2; m[0].rm_eo = 5;
		k = regexec(&re, "aabbbcc", 1, m, 0);
		r("startend=%d so=%lld eo=%lld", k == 0, (long long)m[0].rm_so, (long long)m[0].rm_eo);
		regfree(&re);
		return;
	}
	case 2: {
		k = regcomp(&re, "(b+)", REG_EXTENDED | REG_NOSUB);
		if (k) { r("comp=%d", k); return; }
		k = regexec(&re, "abb", 0, NULL, 0);
		r("nosub=%d", k == 0);
		regfree(&re);
		return;
	}
	case 3:
		k = regcomp(&re, "^b", REG_EXTENDED);
		if (k) { r("comp=%d", k); return; }
		r("notbol_nomatch=%d bol=%d", regexec(&re, "b", 1, m, REG_NOTBOL) != 0, regexec(&re, "b", 1, m, 0) == 0);
		regfree(&re);
		return;
	case 4:
		k = regcomp(&re, "a.c", REG_EXTENDED | REG_NEWLINE);
		if (k) { r("comp=%d", k); return; }
		r("nl_mid=%d", regexec(&re, "a\nc", 0, NULL, 0) != 0);
		regfree(&re);
		return;
	case 5:
		k = regcomp(&re, "[[:alpha:]]+", REG_EXTENDED);
		r("posixclass_comp=%d", k);
		if (k == 0) { r(" match=%d", regexec(&re, "123abc", 0, NULL, 0) == 0); regfree(&re); }
		return;
	case 6:
		k = regcomp(&re, "[[=a=]]", REG_EXTENDED);
		r("equiv_comp=%d", k);
		if (k == 0) { r(" match=%d", regexec(&re, "xa", 0, NULL, 0) == 0); regfree(&re); }
		return;
	case 7:
		k = regcomp(&re, "(", REG_EXTENDED);
		r("badparen=%d", k != 0);
		if (k) { regerror(k, &re, errbuf, sizeof errbuf); r(" err=%s", esc(errbuf)); }
		return;
	case 8:
		k = regcomp(&re, "*", REG_EXTENDED);
		r("badstar=%d", k != 0);
		if (k) { regerror(k, &re, errbuf, sizeof errbuf); r(" err=%s", esc(errbuf)); }
		return;
	case 9:
		k = regcomp(&re, "[z-a]", REG_EXTENDED);
		r("badrange=%d", k != 0);
		if (k) { regerror(k, &re, errbuf, sizeof errbuf); r(" err=%s", esc(errbuf)); }
		return;
	case 10:
		k = regcomp(&re, "a{2,1}", REG_EXTENDED);
		r("badinterval=%d", k != 0);
		if (k) { regerror(k, &re, errbuf, sizeof errbuf); r(" err=%s", esc(errbuf)); }
		return;
	case 11:
		k = regcomp(&re, "", REG_EXTENDED);
		r("empty_comp=%d", k == 0);
		if (k == 0) { r(" empty_match=%d", regexec(&re, "abc", 0, NULL, 0) == 0); regfree(&re); }
		return;
	case 12: {
		regex_t wre;
		k = regwcomp(&wre, L"a.c", REG_EXTENDED);
		if (k) { r("wcomp=%d", k); return; }
		r("wmatch=%d wnomatch=%d", regwexec(&wre, L"abc", 0, NULL, 0) == 0, regwexec(&wre, L"ax", 0, NULL, 0) != 0);
		regfree(&wre);
		return;
	}
	case 13:
		k = regcomp(&re, "HELLO", REG_EXTENDED | REG_ICASE);
		if (k) { r("comp=%d", k); return; }
		r("icase=%d", regexec(&re, "say hello there", 0, NULL, 0) == 0);
		regfree(&re);
		return;
	case 14:
		k = regcomp(&re, "c$", REG_EXTENDED);
		if (k) { r("comp=%d", k); return; }
		r("noteol=%d", regexec(&re, "abc", 0, NULL, REG_NOTEOL) != 0);
		r(" eol=%d", regexec(&re, "abc", 0, NULL, 0) == 0);
		regfree(&re);
		return;
	case 15:
		k = regcomp(&re, "\\1", REG_EXTENDED);
		r("backref_ere=%d", k != 0);
		if (k) { regerror(k, &re, errbuf, sizeof errbuf); r(" err=%s", esc(errbuf)); }
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: glob corners 8 ---------------- */

static void
case_glob8(int i)
{
	glob_t g;
	int ret, j, mag = -1;
	if (!mkcase()) { r("mkcase failed"); return; }
	touch("a1");
	touch("a2");
	touch("b1");
	touch("b2");
	touch(".hid");
	mkdir("d", 0755);
	touch("d/x");
	memset(&g, 0, sizeof g);
	switch (i) {
	case 0: ret = glob("{a*,b*}.txt", 0, NULL, &g); break;
	case 1: ret = glob("{a1,b1}", GLOB_BRACE, NULL, &g); break;
	case 2: ret = glob("{{a1,b1},a2}", GLOB_BRACE, NULL, &g); break;
	case 3: ret = glob("{a1}", GLOB_BRACE, NULL, &g); break;
	case 4: ret = glob("{a1,b1", GLOB_BRACE, NULL, &g); break;
	case 5: ret = glob(".*", GLOB_NOCHECK, NULL, &g); break;
	case 6: ret = glob("*", GLOB_MAGCHAR, NULL, &g); mag = (g.gl_flags & GLOB_MAGCHAR) != 0; break;
	case 7: {
		char home[PATH_MAX];
		snprintf(home, sizeof home, "%s/d", c183_cwd);
		setenv("HOME", home, 1);
		ret = glob("~/x", GLOB_TILDE, NULL, &g);
		break;
	}
	case 8: ret = glob("*.zzz", GLOB_NOMAGIC, NULL, &g); break;
	case 9: ret = glob("a?", GLOB_QUOTE, NULL, &g); break;
	case 10: ret = glob("a1", GLOB_QUOTE, NULL, &g); break;
	case 11: ret = glob("d/", GLOB_MARK, NULL, &g); break;
	default: r("nocase"); return;
	}
	r("ret=%d pathc=%zu mag=%d", ret, g.gl_pathc, mag);
	for (j = 0; j < (int)g.gl_pathc; j++)
		r(" [%d]=%s", j, g.gl_pathv[j] ? rel(g.gl_pathv[j]) : "(null)");
	globfree(&g);
}

/* ---------------- C230: fnmatch corners 5 ---------------- */

static void
case_fnm5(int i)
{
	switch (i) {
	case 0: r("period=%d", fnmatch(".*", ".hid", FNM_PERIOD) == 0); return;
	case 1: r("period_star=%d", fnmatch("*", ".hid", FNM_PERIOD) != 0); return;
	case 2: r("lead_dir=%d", fnmatch("foo", "foo/bar", FNM_LEADING_DIR) == 0); return;
	case 3: r("lead_dir2=%d", fnmatch("foo/*", "foo/bar/baz", FNM_LEADING_DIR) == 0); return;
	case 4: r("path_slash=%d", fnmatch("a*b", "a/b", FNM_PATHNAME) != 0); return;
	case 5: r("nopath_slash=%d", fnmatch("a*b", "a/b", 0) == 0); return;
	case 6: r("neg_bang=%d", fnmatch("[!a]x", "bx", 0) == 0 && fnmatch("[!a]x", "ax", 0) != 0); return;
	case 7: r("caret_lit=%d", fnmatch("[^a]x", "^x", 0) == 0); return;
	case 8: r("esc_star=%d", fnmatch("\\*", "*", 0) == 0 && fnmatch("\\*", "x", 0) != 0); return;
	case 9: r("range=%d", fnmatch("[a-c]9", "b9", 0) == 0 && fnmatch("[a-c]9", "d9", 0) != 0); return;
	case 10: r("pathname_q=%d", fnmatch("a?b", "a/b", FNM_PATHNAME) != 0); return;
	case 11: r("casefold_path=%d", fnmatch("A*Z", "a/z", FNM_CASEFOLD) == 0); return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: strftime corners 7 ---------------- */

static void
case_sftime7(int i)
{
	struct tm tm;
	char b[512];
	size_t n;
	memset(b, 0, sizeof b);
	switch (i) {
	case 0: c230_tm6(&tm, 2020, 2, 29, 13, 0, 0); n = strftime(b, sizeof b, "%P|%p", &tm); break;
	case 1: c230_tm6(&tm, 2020, 2, 5, 0, 0, 0); n = strftime(b, sizeof b, "[%e][%_e][%-e]", &tm); break;
	case 2: c230_tm6(&tm, 2020, 2, 29, 5, 4, 3); n = strftime(b, sizeof b, "%03j|%05Y", &tm); break;
	case 3: c230_tm6(&tm, 2020, 2, 29, 5, 4, 3); n = strftime(b, sizeof b, "[%_H][%-H][%0H]", &tm); break;
	case 4: c230_tm6(&tm, 2020, 2, 29, 5, 4, 3); n = strftime(b, sizeof b, "%v", &tm); break;
	case 5: c230_tm6(&tm, 2020, 2, 29, 5, 4, 3); n = strftime(b, sizeof b, "%+", &tm); break;
	case 6: c230_tm6(&tm, 2020, 2, 29, 5, 4, 3); n = strftime(b, sizeof b, "%Od|%OH", &tm); break;
	case 7: c230_tm6(&tm, 2020, 2, 29, 5, 4, 3); n = strftime(b, 4, "%Y-%m-%d", &tm); break;
	case 8: c230_tm6(&tm, 2020, 2, 29, 5, 4, 3); n = strftime(b, 0, "%Y", &tm); break;
	case 9: c230_tm6(&tm, 2021, 12, 31, 23, 59, 59); n = strftime(b, sizeof b, "%G-W%V-%u", &tm); break;
	case 10: c230_tm6(&tm, 2019, 12, 29, 0, 0, 0); n = strftime(b, sizeof b, "%G-W%V-%u", &tm); break;
	case 11: c230_tm6(&tm, 2020, 1, 1, 0, 0, 0); n = strftime(b, sizeof b, "%_m|%-m|%0m", &tm); break;
	case 12: c230_tm6(&tm, 2020, 6, 15, 12, 30, 45); n = strftime(b, sizeof b, "%r|%T %p", &tm); break;
	case 13: c230_tm6(&tm, 2020, 6, 15, 0, 0, 0); n = strftime(b, sizeof b, "%I|%l|%k|%H", &tm); break;
	default: r("nocase"); return;
	}
	r("n=%zu out=%s", n, esc(b));
}

/* ---------------- C230: strptime corners 7 ---------------- */

static void
case_sptime7(int i)
{
	struct tm tm;
	char *ret;
	const char *input, *fmt;
	memset(&tm, 0, sizeof tm);
	tm.tm_year = 70; tm.tm_mday = 1;
	setenv("TZ", "UTC0", 1); tzset();
	switch (i) {
	case 0:
		input = "5 pm"; fmt = "%I %P";
		ret = strptime(input, fmt, &tm);
		r("p_lower=%d hour=%d", ret != NULL, tm.tm_hour);
		return;
	case 1:
		input = "12 AM"; fmt = "%I %p";
		ret = strptime(input, fmt, &tm);
		r("midnight=%d", ret != NULL && tm.tm_hour == 0);
		return;
	case 2:
		input = "12 PM"; fmt = "%I %p";
		ret = strptime(input, fmt, &tm);
		r("noon=%d", ret != NULL && tm.tm_hour == 12);
		return;
	case 3:
		input = "+05:30"; fmt = "%:z";
		ret = strptime(input, fmt, &tm);
		r("colon_z=%d gmtoff=%ld", ret != NULL, (long)tm.tm_gmtoff);
		return;
	case 4:
		input = "23:59:60"; fmt = "%T";
		ret = strptime(input, fmt, &tm);
		r("leap=%d sec=%d", ret != NULL, tm.tm_sec);
		return;
	case 5:
		input = "2020 01 3 5"; fmt = "%Y %U %W %w";
		ret = strptime(input, fmt, &tm);
		r("weeks=%d y=%d m=%d d=%d wd=%d", ret != NULL, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_wday);
		return;
	case 6:
		input = "Sep 30 2021"; fmt = "%h %d %Y";
		ret = strptime(input, fmt, &tm);
		r("h_ret=%d m=%d", ret != NULL, tm.tm_mon + 1);
		return;
	case 7:
		input = "2020"; fmt = "%Q";
		ret = strptime(input, fmt, &tm);
		r("badfmt_null=%d", ret == NULL);
		return;
	case 8:
		input = "  7"; fmt = "%k";
		ret = strptime(input, fmt, &tm);
		r("k_ret=%d hour=%d", ret != NULL, tm.tm_hour);
		return;
	case 9:
		input = "0"; fmt = "%s";
		ret = strptime(input, fmt, &tm);
		r("epoch0=%d y=%d", ret != NULL, tm.tm_year + 1900);
		return;
	case 10:
		input = "20 99"; fmt = "%C %y";
		ret = strptime(input, fmt, &tm);
		r("century=%d y=%d", ret != NULL, tm.tm_year + 1900);
		return;
	case 11:
		input = "-0500"; fmt = "%z";
		ret = strptime(input, fmt, &tm);
		r("neg_z=%d gmtoff=%ld", ret != NULL, (long)tm.tm_gmtoff);
		return;
	case 12:
		input = "2020-02-30"; fmt = "%F";
		ret = strptime(input, fmt, &tm);
		r("feb30=%d d=%d m=%d", ret != NULL, tm.tm_mday, tm.tm_mon + 1);
		return;
	case 13:
		input = "29 Feb 2020 extra"; fmt = "%d %b %Y";
		ret = strptime(input, fmt, &tm);
		r("trail=%d off=%ld", ret != NULL, ret ? (long)(ret - input) : -1L);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: pwd/grp corners 6 ---------------- */

static void
case_pwdgrp6(int i)
{
	struct passwd pw, *pwp;
	struct group gr, *grp;
	char buf[4096];
	int k, ngroups;
	gid_t groups[16];
	memset(&pw, 0, sizeof pw);
	memset(&gr, 0, sizeof gr);
	switch (i) {
	case 0:
		k = getpwuid_r(0, &pw, buf, sizeof buf, &pwp);
		r("k=%d name_root=%d uid0=%d", k, pwp && strcmp(pwp->pw_name, "root") == 0, pwp && pwp->pw_uid == 0);
		return;
	case 1: {
		char tiny[8];
		k = getpwuid_r(0, &pw, tiny, sizeof tiny, &pwp);
		r("tiny_erange=%d", k == ERANGE);
		return;
	}
	case 2:
		k = getpwnam_r("no-such-user-zz223", &pw, buf, sizeof buf, &pwp);
		r("missing_null=%d k=%d", pwp == NULL, k == 0);
		return;
	case 3:
		k = getgrgid_r(0, &gr, buf, sizeof buf, &grp);
		r("k=%d gid0=%d name_nonempty=%d", k, grp && grp->gr_gid == 0, grp && grp->gr_name && grp->gr_name[0] != 0);
		return;
	case 4:
		k = getgrnam_r("no-such-group-zz223", &gr, buf, sizeof buf, &grp);
		r("gmissing_null=%d k=%d", grp == NULL, k == 0);
		return;
	case 5:
		ngroups = 16;
		k = getgrouplist("root", 0, groups, &ngroups);
		(void)k;
		r("n_pos=%d has0=%d", ngroups > 0, ngroups > 0 && groups[0] == 0);
		return;
	case 6:
		errno = 0;
		pwp = getpwuid(99999);
		r("uid99999_null=%d errno=%d", pwp == NULL, errno);
		return;
	case 7:
		k = getpwuid_r(0, &pw, buf, sizeof buf, &pwp);
		r("dir_slash=%d shell_nonnull=%d", pwp && pwp->pw_dir && pwp->pw_dir[0] == '/', pwp && pwp->pw_shell != NULL);
		return;
	case 8:
		grp = getgrgid(0);
		r("wheel_gid0=%d", grp && grp->gr_gid == 0);
		return;
	case 9:
		k = getpwnam_r("root", &pw, buf, sizeof buf, &pwp);
		r("root_k=%d uid0=%d", k, pwp && pwp->pw_uid == 0);
		return;
	case 10:
		ngroups = 0;
		k = getgrouplist("no-such-user-zz223", 0, groups, &ngroups);
		r("gl_missing=%d n=%d", k, ngroups);
		return;
	case 11:
		pwp = getpwnam("root");
		r("root_shell_path=%d", pwp && pwp->pw_shell && pwp->pw_shell[0] == '/');
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: env corners 3 ---------------- */

static void
case_env3(int i)
{
	char *s;
	int k;
	switch (i) {
	case 0:
		setenv("C230E3", "one", 1);
		k = setenv("C230E3", "two", 0);
		s = getenv("C230E3");
		r("nooverwrite=%d val=%s", k, s ? esc(s) : "(null)");
		return;
	case 1:
		setenv("C230E3", "two", 1);
		s = getenv("C230E3");
		r("overwrite=%s", s ? esc(s) : "(null)");
		return;
	case 2:
		errno = 0;
		k = setenv("A=B", "v", 1);
		r("eqname=%d einval=%d", k, errno == EINVAL);
		return;
	case 3:
		errno = 0;
		k = setenv("", "v", 1);
		r("emptyname=%d einval=%d", k, errno == EINVAL);
		return;
	case 4:
		setenv("C230E3", "a=b=c", 1);
		s = getenv("C230E3");
		r("val_eq=%s", s ? esc(s) : "(null)");
		return;
	case 5:
		setenv("C230E3", "", 1);
		s = getenv("C230E3");
		r("empty_val_nonnull=%d empty=%d", s != NULL, s && s[0] == 0);
		return;
	case 6:
		setenv("C230E3", "x", 1);
		k = unsetenv("C230E3");
		s = getenv("C230E3");
		r("unset=%d gone=%d", k, s == NULL);
		return;
	case 7:
		k = unsetenv("C230_NEVER_223");
		r("unset_missing=%d", k);
		return;
	case 8: {
		char *nv = strdup("C230E3=putval");
		k = putenv(nv);
		s = getenv("C230E3");
		r("putenv=%d val=%s", k, s ? esc(s) : "(null)");
		return;
	}
	case 9:
		setenv("C230E3", "x", 1);
		unsetenv("C230E3");
		s = getenv("C230E3");
		k = setenv("C230E3", "back", 1);
		r("cleared=%d re=%d val_back=%d", s == NULL, k, getenv("C230E3") && strcmp(getenv("C230E3"), "back") == 0);
		return;
	case 10:
		r("unset_getnull=%d", getenv("C230_UNSET") == NULL);
		return;
	case 11:
		setenv("C230E3", "v223", 1);
		{
			int found = 0;
			char **e;
			for (e = environ; *e; e++)
				if (strncmp(*e, "C230E3=", 7) == 0)
					found = 1;
			r("environ_has=%d", found);
		}
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: numeric corners 3 ---------------- */

static void
case_num3(int i)
{
	char *end;
	long lv;
	long long llv;
	unsigned long long ulv;
	double dv;
	float fv;
	wchar_t *wend;
	switch (i) {
	case 0:
		errno = 0; lv = strtol("99999999999999999999999", &end, 10);
		r("sat_max=%d erange=%d off=%d", lv == LONG_MAX, errno == ERANGE, (int)(end - "99999999999999999999999"));
		return;
	case 1:
		errno = 0; lv = strtol("-99999999999999999999999", &end, 10);
		r("sat_min=%d erange=%d", lv == LONG_MIN, errno == ERANGE);
		return;
	case 2:
		errno = 0; llv = strtoll("9999999999999999999999", &end, 10);
		r("ll_sat=%d erange=%d", llv == LLONG_MAX, errno == ERANGE);
		return;
	case 3:
		errno = 0; ulv = strtoull("18446744073709551616", &end, 10);
		r("ul_sat=%d erange=%d", ulv == ULLONG_MAX, errno == ERANGE);
		return;
	case 4:
		ulv = strtoull("-1", &end, 0);
		r("neg1_max=%d", ulv == ULLONG_MAX);
		return;
	case 5:
		errno = 0; dv = strtod("1e9999", &end);
		r("inf=%d erange=%d", isinf(dv) != 0 && dv > 0, errno == ERANGE);
		return;
	case 6:
		errno = 0; dv = strtod("1e-9999", &end);
		r("zero=%d erange=%d d=%g", dv == 0.0, errno == ERANGE, dv);
		return;
	case 7:
		errno = 0; fv = strtof("1e999", &end);
		r("f_inf=%d erange=%d", isinf(fv) != 0, errno == ERANGE);
		return;
	case 8:
		end = (char *)"abc";
		errno = 7; lv = strtol("abc", &end, 10);
		r("nodigit_end=%d val0=%d", end && *end == 'a', lv == 0);
		return;
	case 9:
		lv = strtol("  \t -42xyz", &end, 10);
		r("ws_sign=%ld rest=%s", lv, esc(end));
		return;
	case 10:
		lv = strtol("Z", &end, 36);
		r("base36=%ld", lv);
		return;
	case 11:
		lv = strtol("102", &end, 2);
		r("base2=%ld rest=%s", lv, esc(end));
		return;
	case 12:
		lv = wcstol(L"  77", &wend, 10);
		r("wcstol=%ld rest_empty=%d", lv, *wend == 0);
		return;
	case 13:
		dv = wcstod(L"2.5", &wend);
		r("wcstod=%g rest_empty=%d", dv, *wend == 0);
		return;
	case 14:
		dv = strtod("0x1p-1075", &end);
		r("hex_sub=%d pos=%d", dv >= 0.0, dv > 0.0);
		return;
	case 15:
		dv = strtod("nan(payload)", &end);
		r("nan_isnan=%d rest=%s", isnan(dv) != 0, esc(end));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: getopt corners 4 ---------------- */

static void
case_gopt4(int i)
{
	switch (i) {
	case 0: { char *av[] = { "p", "--fo", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 1: { char *av[] = { "p", "--force", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 2: { char *av[] = { "p", "-f", NULL }; gopt_run(av, 2, "ab:g::", 1); } return;
	case 3: { char *av[] = { "p", "--beta", "--alpha", NULL }; gopt_run(av, 3, "ab:g::", 0); } return;
	case 4: { char *av[] = { "p", "--beta=", "-a", NULL }; gopt_run(av, 3, "ab:g::", 0); } return;
	case 5: { char *av[] = { "p", "-ba", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 6: { char *av[] = { "p", "file", "--alpha", NULL }; gopt_run(av, 3, "-ab:g::", 0); } return;
	case 7: { char *av[] = { "p", "", "-a", NULL }; gopt_run(av, 3, "ab:g::", 0); } return;
	case 8: { char *av[] = { "p", "--gamma=", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 9: { char *av[] = { "p", "-W", "beta=v", NULL }; gopt_run(av, 3, "W;ab:", 0); } return;
	case 10: { char *av[] = { "p", "--alpha", "--alpha", NULL }; gopt_run(av, 3, "ab:g::", 0); } return;
	case 11: { char *av[] = { "p", "-b", "", NULL }; gopt_run(av, 3, "ab:", 0); } return;
	case 12: { char *av[] = { "p", "--unknown=x", NULL }; gopt_run(av, 2, "ab:g::", 0); } return;
	case 13: { char *av[] = { "p", "-a", "--", NULL }; gopt_run(av, 3, "ab:", 0); } return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: sort corners 8 ---------------- */

static int
c230_sort_cmp(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;
	return (x > y) - (x < y);
}

static int
c230_sort_cmp_r(void *thunk, const void *a, const void *b)
{
	int *dir = thunk;
	int x = *(const int *)a, y = *(const int *)b;
	int d = (x > y) - (x < y);
	return dir && *dir < 0 ? -d : d;
}

static void
case_sort8(int i)
{
	int a[8], rev = -1;
	const char *words[4];
	int k;
	switch (i) {
	case 0:
		a[0]=5;a[1]=2;a[2]=9;a[3]=1;a[4]=7;a[5]=2;a[6]=0;a[7]=-3;
		k = mergesort(a, 8, sizeof(int), c230_sort_cmp);
		r("merge=%d v0=%d v3=%d v7=%d", k, a[0], a[3], a[7]);
		return;
	case 1:
		a[0]=5;a[1]=2;a[2]=9;a[3]=1;a[4]=7;a[5]=2;a[6]=0;a[7]=-3;
		k = heapsort(a, 8, sizeof(int), c230_sort_cmp);
		r("heap=%d v0=%d v7=%d", k, a[0], a[7]);
		return;
	case 2:
		a[0]=5;a[1]=2;a[2]=9;a[3]=1;a[4]=7;a[5]=2;a[6]=0;a[7]=-3;
		qsort_r(a, 8, sizeof(int), &rev, c230_sort_cmp_r);
		r("qsortr_desc=%d,%d,%d", a[0], a[1], a[7]);
		return;
	case 3:
		words[0]="pear"; words[1]="apple"; words[2]="kiwi"; words[3]="apple";
		k = radixsort(words, 4, NULL, 0);
		r("radix=%d first=%s last=%s", k, words[0], words[3]);
		return;
	case 4:
		words[0]="pear"; words[1]="apple"; words[2]="kiwi"; words[3]="apple2";
		k = sradixsort(words, 4, NULL, 0);
		r("sradix=%d first=%s last=%s", k, words[0], words[3]);
		return;
	case 5:
		a[0]=1;
		k = mergesort(a, 1, sizeof(int), c230_sort_cmp);
		r("merge1=%d v=%d", k, a[0]);
		return;
	case 6:
		errno = 0;
		k = mergesort(NULL, 0, sizeof(int), c230_sort_cmp);
		r("merge0=%d errno=%d", k, errno);
		return;
	case 7:
		a[0]=3;a[1]=1;a[2]=2;
		k = heapsort(a, 3, sizeof(int), c230_sort_cmp);
		r("heap3=%d,%d,%d", a[0], a[1], a[2]);
		return;
	case 8:
		words[0]="b"; words[1]="aa"; words[2]="a"; words[3]="b";
		k = radixsort(words, 4, NULL, 0);
		r("radix2=%d %s %s %s %s", k, words[0], words[1], words[2], words[3]);
		return;
	case 9:
		a[0]=9;a[1]=8;a[2]=7;a[3]=6;a[4]=5;a[5]=4;a[6]=3;a[7]=2;
		k = mergesort(a, 8, sizeof(int), c230_sort_cmp);
		r("merge_rev=%d first=%d last=%d", k, a[0], a[7]);
		return;
	case 10:
		errno = 0;
		k = heapsort(NULL, 0, sizeof(int), c230_sort_cmp);
		r("heap0=%d", k);
		return;
	case 11:
		a[0]=4;a[1]=4;a[2]=4;
		qsort_r(a, 3, sizeof(int), NULL, c230_sort_cmp_r);
		r("qsortr_eq=%d,%d", a[0] == 4 && a[2] == 4, a[1]);
		return;
	default: r("nocase"); return;
	}
}

static int
c230_strcmp_cmp(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

/* ---------------- C230: hsearch corners 4 ---------------- */

static void
case_search4(int i)
{
	ENTRY e, *p;
	int k;
	switch (i) {
	case 0:
		k = hcreate(16);
		r("create=%d", k);
		e.key = "alpha"; e.data = (void *)"1";
		p = hsearch(e, ENTER);
		r(" enter=%d", p != NULL);
		e.key = "alpha";
		p = hsearch(e, FIND);
		r(" find=%d data=%s", p != NULL, p ? (char *)p->data : "-");
		/* no hdestroy: host aborts after ENTER */
		return;
	case 1:
		k = hcreate(16);
		e.key = "k"; e.data = (void *)"v1";
		(void)hsearch(e, ENTER);
		e.data = (void *)"v2";
		p = hsearch(e, ENTER);
		r("reenter_found=%d data=%s", p != NULL, p ? (char *)p->data : "-");
		/* no hdestroy: host aborts after ENTER */
		return;
	case 2:
		hcreate(8);
		e.key = "nope"; e.data = NULL;
		p = hsearch(e, FIND);
		r("find_missing_null=%d", p == NULL);
		/* no hdestroy: host aborts after ENTER */
		return;
	case 3:
		hcreate(16);
		e.key = "mut"; e.data = (void *)"before";
		p = hsearch(e, ENTER);
		r("enter_ptr=%d data=%s", p != NULL, p ? (char *)p->data : "-");
		if (p)
			p->data = (void *)"after";
		e.key = "mut";
		p = hsearch(e, FIND);
		r(" mutated_seen=%s", p ? (char *)p->data : "-");
		/* no hdestroy: host aborts after ENTER */
		return;
	case 4:
		hcreate(4);
		e.key = "a"; e.data = (void *)"1";
		(void)hsearch(e, ENTER);
		e.key = "b"; e.data = (void *)"2";
		(void)hsearch(e, ENTER);
		e.key = "b";
		p = hsearch(e, FIND);
		r("two=%s", p ? (char *)p->data : "-");
		/* no hdestroy: host aborts after ENTER */
		return;
	case 5:
		hcreate(16);
		e.key = "emptykey"; e.data = (void *)"";
		p = hsearch(e, ENTER);
		r("emptyval=%d found=%d", p != NULL, hsearch(e, FIND) != NULL);
		/* no hdestroy: host aborts after ENTER */
		return;
	case 6: {
		char *arr[3] = { "x", "y", "x" };
		char *kstr = "y";
		char **found;
		size_t n = 2;
		found = lfind(&kstr, arr, &n, sizeof(char *), c230_strcmp_cmp);
		r("lfind=%d", found != NULL);
		return;
	}
	case 7:
		hcreate(16);
		e.key = "Case"; e.data = (void *)"1";
		(void)hsearch(e, ENTER);
		e.key = "case";
		p = hsearch(e, FIND);
		r("case_sensitive_null=%d", p == NULL);
		/* no hdestroy: host aborts after ENTER */
		return;
	case 8:
		hcreate(32);
		e.key = "big"; e.data = (void *)(uintptr_t)12345;
		(void)hsearch(e, ENTER);
		p = hsearch(e, FIND);
		r("ptrdata=%d", p && (uintptr_t)p->data == 12345);
		/* no hdestroy: host aborts after ENTER */
		return;
	case 9:
		k = hcreate(1);
		e.key = "one"; e.data = (void *)"1";
		p = hsearch(e, ENTER);
		r("tiny_create=%d enter=%d", k, p != NULL);
		/* no hdestroy: host aborts after ENTER */
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: dbm corners 7 ---------------- */

static void
case_dbm7(int i)
{
	char path[PATH_MAX];
	DBM *db = NULL;
	datum key, val, got;
	int k, j;
	unsigned sum;
	snprintf(path, sizeof path, "%s/d7-%d", c183_wd, i);
	switch (i) {
	case 0:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); break; }
		key.dptr = "ek"; key.dsize = 2; val.dptr = ""; val.dsize = 0;
		k = dbm_store(db, key, val, DBM_INSERT);
		got = dbm_fetch(db, key);
		r("emptyval=%d got_dsize=%d", k, got.dsize);
		break;
	case 1: {
		static char big[5000];
		memset(big, 'B', sizeof big);
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); break; }
		key.dptr = "bigk"; key.dsize = 4; val.dptr = big; val.dsize = sizeof big;
		k = dbm_store(db, key, val, DBM_REPLACE);
		got = dbm_fetch(db, key);
		sum = 0;
		for (j = 0; j < got.dsize; j++) sum += (unsigned char)got.dptr[j];
		r("big_store=%d dsize=%d sumok=%d", k, got.dsize, sum == 5000u * 'B');
		break;
	}
	case 2:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "k1"; key.dsize = 2; val.dptr = "v1"; val.dsize = 2;
		(void)dbm_store(db, key, val, DBM_REPLACE);
		k = dbm_delete(db, key);
		got = dbm_fetch(db, key);
		r("del=%d gone=%d", k, got.dptr == NULL);
		break;
	case 3:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "missing"; key.dsize = 7;
		got = dbm_fetch(db, key);
		r("fetch_missing_null=%d err=%d", got.dptr == NULL, dbm_error(db) != 0);
		break;
	case 4:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "re"; key.dsize = 2; val.dptr = "open"; val.dsize = 4;
		(void)dbm_store(db, key, val, DBM_REPLACE);
		dbm_close(db);
		db = dbm_open(path, O_RDONLY, 0644);
		if (!db) { r("reopen_null errno=%d", errno); break; }
		got = dbm_fetch(db, key);
		r("reopen_fetch=%d", got.dsize == 4);
		break;
	case 5:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = ""; key.dsize = 0; val.dptr = "v"; val.dsize = 1;
		k = dbm_store(db, key, val, DBM_REPLACE);
		got = dbm_fetch(db, key);
		r("emptykey_store=%d dsize=%d", k, got.dsize);
		break;
	case 6: {
		int cnt = 0, seen[3] = { 0, 0, 0 };
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		for (j = 0; j < 3; j++) {
			char kb[8];
			snprintf(kb, sizeof kb, "kk%d", j);
			key.dptr = kb; key.dsize = 3; val.dptr = "v"; val.dsize = 1;
			(void)dbm_store(db, key, val, DBM_REPLACE);
		}
		{
			datum kk = dbm_firstkey(db);
			while (kk.dptr) {
				cnt++;
				if (kk.dsize == 3 && kk.dptr[0] == 'k' && kk.dptr[1] == 'k')
					seen[kk.dptr[2] - '0'] = 1;
				kk = dbm_nextkey(db);
			}
		}
		r("iter_count=%d seen=%d%d%d", cnt, seen[0], seen[1], seen[2]);
		break;
	}
	case 7:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = (char *)"a\0b"; key.dsize = 3; val.dptr = "bin"; val.dsize = 3;
		k = dbm_store(db, key, val, DBM_REPLACE);
		got = dbm_fetch(db, key);
		r("binkey=%d dsize=%d", k, got.dsize);
		break;
	case 8:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "clr"; key.dsize = 3;
		r("err0=%d", dbm_error(db) == 0);
		got = dbm_fetch(db, key);
		r(" after_missing_err=%d clear=%d", dbm_error(db) != 0, dbm_clearerr(db) == 0 && dbm_error(db) == 0);
		break;
	case 9:
		db = dbm_open("/nonexistent-dir-223/db", O_RDWR | O_CREAT, 0644);
		r("badpath_null=%d errno=%d", db == NULL, errno);
		break;
	case 10:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		key.dptr = "i"; key.dsize = 1; val.dptr = "first"; val.dsize = 5;
		(void)dbm_store(db, key, val, DBM_INSERT);
		val.dptr = "second"; val.dsize = 6;
		k = dbm_store(db, key, val, DBM_INSERT);
		got = dbm_fetch(db, key);
		r("insert_dup=%d dsize=%d", k, got.dsize);
		break;
	case 11:
		db = dbm_open(path, O_RDWR | O_CREAT, 0644);
		if (!db) { r("null errno=%d", errno); break; }
		r("dirfno_nonneg=%d", dbm_dirfno(db) >= 0);
		break;
	default: r("nocase");
	}
	if (db)
		dbm_close(db);
}

/* ---------------- C230: fts corners 7 ---------------- */

static void
case_fts7(int i)
{
	char *paths[2];
	FTS *fts;
	FTSENT *e;
	int n, types_ok, rv;
	char before[PATH_MAX], after[PATH_MAX];
	switch (i) {
	case 0:
		mktree();
		paths[0] = "top"; paths[1] = NULL;
		fts = fts_open(paths, FTS_PHYSICAL, fts_cmp);
		if (!fts) { r("open=NULL errno=%d", errno); return; }
		n = 0; types_ok = 1;
		while ((e = fts_read(fts)) != NULL) {
			n++;
			if (strcmp(e->fts_name, "link") == 0 && e->fts_info != FTS_SL)
				types_ok = 0;
		}
		r("n=%d link_is_sl=%d close=%d", n, types_ok, fts_close(fts));
		return;
	case 1:
		mktree();
		paths[0] = "top"; paths[1] = NULL;
		getcwd(before, sizeof before);
		fts = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, fts_cmp);
		if (!fts) { r("open=NULL errno=%d", errno); return; }
		while (fts_read(fts) != NULL)
			;
		getcwd(after, sizeof after);
		r("nochdir_cwd_same=%d close=%d", strcmp(before, after) == 0, fts_close(fts));
		return;
	case 2:
		mktree();
		paths[0] = "top"; paths[1] = NULL;
		fts = fts_open(paths, FTS_LOGICAL, fts_cmp);
		if (!fts) { r("open=NULL errno=%d", errno); return; }
		n = 0;
		while ((e = fts_read(fts)) != NULL) {
			n++;
			if (n > 40)
				break;
		}
		r("logical_n=%d", n);
		rv = fts_close(fts);
		r(" close=%d", rv);
		return;
	case 3:
		mktree();
		paths[0] = "top/a.txt"; paths[1] = NULL;
		fts = fts_open(paths, FTS_PHYSICAL, fts_cmp);
		if (!fts) { r("open=NULL errno=%d", errno); return; }
		n = 0;
		while ((e = fts_read(fts)) != NULL)
			n++;
		r("file_root_n=%d close=%d", n, fts_close(fts));
		return;
	case 4:
		mktree();
		paths[0] = "top"; paths[1] = NULL;
		fts = fts_open(paths, FTS_PHYSICAL, NULL);
		r("nullcmp_open=%d", fts != NULL);
		if (fts) fts_close(fts);
		return;
	case 5:
		mkcase();
		mkdir("loop", 0755);
		symlink("../loop", "loop/self");
		paths[0] = "loop"; paths[1] = NULL;
		fts = fts_open(paths, FTS_LOGICAL, fts_cmp);
		if (!fts) { r("open=NULL errno=%d", errno); return; }
		n = 0;
		while ((e = fts_read(fts)) != NULL) {
			n++;
			if (n > 20)
				break;
		}
		r("cycle_n_bounded=%d n=%d", n <= 20, n);
		rv = fts_close(fts);
		(void)rv;
		return;
	case 6: {
		FTSENT *kids;
		int cnt = 0;
		mktree();
		paths[0] = "top"; paths[1] = NULL;
		fts = fts_open(paths, FTS_PHYSICAL, fts_cmp);
		if (!fts) { r("open=NULL errno=%d", errno); return; }
		e = fts_read(fts);
		kids = e ? fts_children(fts, 0) : NULL;
		while (kids) { cnt++; kids = kids->fts_link; }
		r("children=%d", cnt);
		while (fts_read(fts) != NULL)
			;
		fts_close(fts);
		return;
	}
	case 7:
		mktree();
		paths[0] = "top/broken"; paths[1] = NULL;
		fts = fts_open(paths, FTS_PHYSICAL, fts_cmp);
		if (!fts) { r("open=NULL errno=%d", errno); return; }
		e = fts_read(fts);
		r("broken_info_sln=%d", e && e->fts_info == FTS_SLNONE);
		while (fts_read(fts) != NULL)
			;
		fts_close(fts);
		return;
	case 8:
		mktree();
		r("skip_root=%d", 1);
		paths[0] = "top"; paths[1] = NULL;
		fts = fts_open(paths, FTS_PHYSICAL, fts_cmp);
		if (!fts) { r("open=NULL errno=%d", errno); return; }
		e = fts_read(fts);
		r(" skip=%d", e ? fts_set(fts, e, FTS_SKIP) : -1);
		n = 0;
		while (fts_read(fts) != NULL)
			n++;
		r(" after_skip_n=%d", n);
		fts_close(fts);
		return;
	case 9: {
		char *p3[3];
		mktree();
		p3[0] = "top"; p3[1] = "top/d1"; p3[2] = NULL;
		fts = fts_open(p3, FTS_PHYSICAL, fts_cmp);
		if (!fts) { r("open=NULL errno=%d", errno); return; }
		n = 0;
		while (fts_read(fts) != NULL)
			n++;
		r("two_roots_n=%d", n);
		fts_close(fts);
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: string corners 3 ---------------- */

static void
case_str3(int i)
{
	char dst[64];
	const char *s;
	char *p;
	switch (i) {
	case 0:
		p = strnstr("hello world hello", "world", 17);
		r("off=%ld", p ? (long)(p - "hello world hello") : -1L);
		return;
	case 1:
		r("nstr_null=%d", strnstr("abc", "xyz", 3) == NULL);
		return;
	case 2:
		p = strcasestr("Hello World", "world");
		r("case_off=%ld", (long)(p - "Hello World"));
		return;
	case 3: {
		const char hay[] = "a\0b\0needle";
		p = memmem(hay, 11, "needle", 6);
		r("memmem=%d", p != NULL);
		return;
	}
	case 4:
		memset(dst, 'Q', sizeof dst);
		p = stpcpy(dst, "abc");
		r("off=%ld eq=%d nul=%d", (long)(p - dst), strcmp(dst, "abc") == 0, *p == 0);
		return;
	case 5:
		memset(dst, 'Q', sizeof dst);
		p = stpncpy(dst, "ab", 5);
		r("off=%ld pad=%d,%d", (long)(p - dst), dst[2] == 0, dst[4] == 0);
		return;
	case 6: {
		char *d = strndup("abcdef", 3);
		r("ndup=%s len=%zu", d ? esc(d) : "(null)", d ? strlen(d) : 0);
		free(d);
		return;
	}
	case 7:
		r("nlen_big=%zu nlen_cap=%zu", strnlen("abc", 100), strnlen("abcdef", 3));
		return;
	case 8: {
		char buf[] = "a,,b,";
		char *save = NULL, *t;
		int cnt = 0;
		t = strtok_r(buf, ",", &save);
		while (t) { cnt++; t = strtok_r(NULL, ",", &save); }
		r("strtok_r_cnt=%d", cnt);
		return;
	}
	case 9: {
		char strbuf[] = "x::y:";
		char *str = strbuf;
		char *tok;
		int cnt = 0;
		while ((tok = strsep(&str, ":")) != NULL) {
			cnt++;
			if (cnt > 6) break;
		}
		r("strsep_cnt_cap=%d", cnt <= 6);
		return;
	}
	case 10:
		s = "abcabc";
		r("chrnul=%ld", (long)(strchrnul(s, 'x') - s));
		return;
	case 11: {
		static const char hay[] = "abc";
		r("memmem_empty=%d", memmem(hay, 3, "", 0) == (const void *)hay);
		return;
	}
	case 12:
		r("strnstr_empty=%d", strnstr("abc", "", 3) != NULL);
		return;
	case 13: {
		char buf[] = "one two";
		char *a = strtok_r(buf, " ", &p);
		(void)a;
		r("first_tok=%s", esc(buf));
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: wide-string corners 3 ---------------- */

static void
case_wcs3(int i)
{
	wchar_t buf[64];
	switch (i) {
	case 0: {
		wchar_t s[] = L"a:b:c";
		wchar_t *save = NULL, *t;
		int cnt = 0;
		t = wcstok(s, L":", &save);
		while (t) { cnt++; t = wcstok(NULL, L":", &save); }
		r("wcstok_cnt=%d", cnt);
		return;
	}
	case 1: {
		wchar_t s[] = L"abcabc";
		wmemmove(s + 2, s, 3);
		r("wmemmove=%d,%d,%d", s[2] == L'a', s[3] == L'b', s[4] == L'c');
		return;
	}
	case 2:
		memset(buf, L'Q', sizeof buf);
		wcsncpy(buf, L"ab", 4);
		r("wncpy_pad=%d,%d", buf[2] == 0, wcscmp(buf, L"ab") == 0);
		return;
	case 3:
		r("wcsstr_empty=%d", wcsstr(L"abc", L"") != NULL);
		return;
	case 4:
		r("wcsncasecmp_n0=%d", wcsncasecmp(L"abc", L"xyz", 0) == 0);
		return;
	case 5:
		r("wcspbrk_null=%d", wcspbrk(L"abc", L"xyz") == NULL);
		return;
	case 6: {
		static const wchar_t ws[] = L"abc";
		r("wmemchr=%d", wmemchr(ws, L'b', 3) == ws + 1);
		return;
	}
	case 7:
		wcscpy(buf, L"dest");
		wcsncat(buf, L"ination", 3);
		r("wncat=%d", wcscmp(buf, L"destina") == 0);
		return;
	case 8:
		r("wcslen0=%zu wcsncmp_eq=%d", wcslen(L"") , wcsncmp(L"ab", L"ab", 2) == 0);
		return;
	case 9: {
		wchar_t dst[16];
		wmemcpy(dst, L"wide", 4);
		r("wmemcpy=%d", dst[3] == L'e');
		return;
	}
	case 10: {
		static const wchar_t ws[] = L"abc";
		r("wcschr_nul=%d", wcschr(ws, 0) == ws + 3);
		return;
	}
	case 11:
		r("wcscspn=%zu wcsspn=%zu", wcscspn(L"hello", L"ol"), wcsspn(L"hello", L"he"));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: vis corners 3 ---------------- */

static void
case_vis3(int i)
{
	char out[512], back[512];
	int k;
	memset(out, 0, sizeof out);
	memset(back, 0, sizeof back);
	switch (i) {
	case 0:
		k = strnvis(out, sizeof out, "a b\tc\nd", VIS_NL);
		r("nl=%d out=%s", k, esc(out));
		return;
	case 1:
		k = strnvis(out, sizeof out, "a\"b", VIS_DQ);
		r("dq=%d out=%s", k, esc(out));
		return;
	case 2: {
		char s[] = { 1, 2, 9, 10, 0 };
		k = strnvis(out, sizeof out, s, VIS_CSTYLE);
		r("cstyle=%d out=%s", k, esc(out));
		return;
	}
	case 3: {
		char s[] = { 1, 127, 0 };
		k = strnvis(out, sizeof out, s, VIS_OCTAL);
		r("octal=%d out=%s", k, esc(out));
		return;
	}
	case 4:
		k = strnvis(out, sizeof out, "a b", VIS_SP);
		r("sp=%d out=%s", k, esc(out));
		return;
	case 5: {
		char s[] = { (char)0x81, 0 };
		k = strnvis(out, sizeof out, s, VIS_META);
		r("meta=%d out=%s", k, esc(out));
		return;
	}
	case 6:
		k = strnunvis(back, sizeof back, "a\\nb");
		r("unvis_nl=%d out=%s", k, esc(back));
		return;
	case 7:
		k = strnunvis(back, sizeof back, "\\001x");
		r("unvis_oct=%d b0=%d esc=%s", k, k > 0 ? (unsigned char)back[0] : -1, esc(back));
		return;
	case 8:
		k = strnvis(out, sizeof out, "plain", 0);
		r("plain=%d out=%s", k, esc(out));
		return;
	case 9:
		k = strnvis(out, sizeof out, "tab\there", VIS_TAB);
		r("tab=%d out=%s", k, esc(out));
		return;
	case 10:
		k = strnunvis(back, sizeof back, "a b");
		r("unvis_plain=%d out=%s", k, esc(back));
		return;
	case 11:
		k = strnvis(out, 4, "abcdef", VIS_CSTYLE);
		r("trunc_k=%d out=%s", k, esc(out));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: misc corners 9 ---------------- */

static void
case_misc9(int i)
{
	unsigned char buf[32];
	int k;
	switch (i) {
	case 0:
		r("a64l_0=%ld ee=%ld", a64l(""), a64l(".."));
		return;
	case 1: {
		char *s = l64a(63);
		r("l64a63=%s roundtrip=%d", esc(s), a64l(s) == 63);
		return;
	}
	case 2:
		srand48(42);
		r("drand48=%.6f", drand48());
		return;
	case 3:
		srand48(1);
		r("lrand48_pos=%d first_ge0=%d", lrand48() >= 0, 1);
		return;
	case 4: {
		div_t d = div(17, 5);
		ldiv_t ld = ldiv(-17, 5);
		r("div=%d,%d ldiv=%ld,%ld", d.quot, d.rem, ld.quot, ld.rem);
		return;
	}
	case 5: {
		lldiv_t d = lldiv(17, 5);
		r("lldiv=%lld,%lld imaxabs=%d", d.quot, d.rem,
		    imaxabs(INTMAX_C(-42)) == 42);
		return;
	}
	case 6:
		r("imaxabs_min_wraps=%d", imaxabs(INTMAX_MIN) == INTMAX_MIN);
		return;
	case 7:
		r("abs_min_wraps=%d", abs(INT_MIN) == INT_MIN);
		return;
	case 8:
		r("rpmatch_y=%d rpmatch_n=%d", rpmatch("y") == 1, rpmatch("n") == 0);
		return;
	case 9:
		r("uniform1=%u", arc4random_uniform(1));
		return;
	case 10:
		k = getentropy(buf, sizeof buf);
		r("getentropy=%d", k);
		return;
	case 11:
		memset(buf, 0, sizeof buf);
		arc4random_buf(buf, sizeof buf);
		{
			int any = 0, j;
			for (j = 0; j < (int)sizeof buf; j++)
				any |= buf[j];
			r("arc4buf_nonzero=%d", any != 0);
		}
		return;
	case 12:
		r("srand48_drand48_pred=%d", (srand48(7), drand48() > 0.0 && drand48() < 1.0) ? 1 : 0);
		return;
	case 13:
		r("l64a0=%s", esc(l64a(0)));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: termios corners 6 ---------------- */

static void
case_tio6(int i)
{
	struct termios tio, tio2;
	int m, s, k;
	if (openpty(&m, &s, NULL, NULL, NULL) != 0) {
		r("openpty=-1 errno=%d", errno);
		return;
	}
	memset(&tio, 0, sizeof tio);
	memset(&tio2, 0, sizeof tio2);
	switch (i) {
	case 0:
		k = tcgetattr(s, &tio);
		r("get=%d ispeed_pos=%d", k, cfgetispeed(&tio) > 0);
		break;
	case 1:
		k = cfsetspeed(&tio, B9600);
		r("setspeed=%d ispeed=%lu", k, (unsigned long)cfgetispeed(&tio));
		break;
	case 2:
		tcgetattr(s, &tio);
		k = tcflush(s, TCIOFLUSH);
		r("flush=%d", k);
		break;
	case 3:
		k = tcdrain(s);
		r("drain=%d", k);
		break;
	case 4:
		k = tcflow(s, TCOON);
		r("flow_on=%d", k);
		break;
	case 5:
		tcgetattr(s, &tio);
		cfmakeraw(&tio);
		r("raw_vmin=%d vtime=%d", tio.c_cc[VMIN] == 1, tio.c_cc[VTIME] == 0);
		break;
	case 6:
		tcgetattr(s, &tio);
		k = tcsetattr(s, TCSANOW, &tio);
		tcgetattr(s, &tio2);
		r("set=%d roundtrip=%d", k, tio2.c_iflag == tio.c_iflag);
		break;
	case 7:
		k = cfsetispeed(&tio, B38400);
		r("setispeed=%d val=%lu", k, (unsigned long)cfgetispeed(&tio));
		break;
	case 8:
		k = tcflush(s, TCIFLUSH);
		r("flush_in=%d", k);
		break;
	case 9:
		tcgetattr(s, &tio);
		r("c_cc_vmin_pos=%d", tio.c_cc[VMIN] >= 0);
		break;
	default: r("nocase");
	}
	close(m);
	close(s);
}

/* ---------------- C230: syslog corners 7 ---------------- */

static void
case_syslog7(int i)
{
	int prev, prev2;
	switch (i) {
	case 0:
		prev = setlogmask(LOG_MASK(LOG_INFO));
		prev2 = setlogmask(LOG_UPTO(LOG_WARNING));
		r("mask_roundtrip=%d", prev2 == LOG_MASK(LOG_INFO));
		setlogmask(prev);
		return;
	case 1:
		openlog(NULL, LOG_PID, LOG_USER);
		syslog(LOG_INFO, "c230probe");
		r("openlog_null_ident_ok=%d", 1);
		closelog();
		return;
	case 2:
		openlog("c230", LOG_CONS, LOG_DAEMON);
		syslog(LOG_ERR, "c230probe err");
		r("openlog_cons_ok=%d", 1);
		closelog();
		return;
	case 3:
		prev = setlogmask(0);
		r("mask0_ret=%d", prev != 0);
		setlogmask(prev);
		return;
	case 4:
		prev = setlogmask(LOG_MASK(LOG_EMERG) | LOG_MASK(LOG_ALERT));
		prev2 = setlogmask(prev);
		r("restore=%d", prev2 == (LOG_MASK(LOG_EMERG) | LOG_MASK(LOG_ALERT)));
		return;
	case 5:
		closelog();
		prev = setlogmask(LOG_MASK(LOG_NOTICE));
		r("after_close_mask=%d", prev != 0);
		setlogmask(LOG_MASK(LOG_INFO));
		return;
	case 6:
		r("upto_gt_mask=%d", LOG_UPTO(LOG_INFO) > LOG_MASK(LOG_INFO));
		return;
	case 7:
		openlog("c230", 0, LOG_USER);
		syslog(LOG_DEBUG, "dbg %d", 7);
		r("debug_syslog_ok=%d", 1);
		closelog();
		return;
	case 8: {
		int v = LOG_UPTO(LOG_ERR);
		(void)setlogmask(v);
		prev = setlogmask(v);
		r("upto_err=%d", prev == v);
		return;
	}
	case 9:
		r("facmask=%d", LOG_MASK(LOG_DAEMON) != 0);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: nftw corners 3 ---------------- */

static char c230_nw_seq[32][64];
static int c230_nw_n;

static int
c230_nw_cb(const char *fpath, const struct stat *sb, int typeflag, struct FTW *ftwbuf)
{
	(void)sb;
	if (c230_nw_n < 32) {
		snprintf(c230_nw_seq[c230_nw_n], sizeof c230_nw_seq[0], "%s:%d",
		    fpath + ftwbuf->base, typeflag);
		c230_nw_n++;
	}
	return 0;
}

static void
case_nftw3(int i)
{
	int rc, j, root_is_last, file_before_dir;
	const char *stop;
	switch (i) {
	case 0:
		mktree();
		c230_nw_n = 0;
		rc = nftw("top", c230_nw_cb, 10, FTW_DEPTH | FTW_PHYS);
		root_is_last = c230_nw_n > 0 && strncmp(c230_nw_seq[c230_nw_n - 1], "top:", 4) == 0;
		r("depth_rc=%d n=%d root_last=%d", rc, c230_nw_n, root_is_last);
		return;
	case 1:
		mktree();
		c230_nw_n = 0;
		rc = nftw("top/nope", c230_nw_cb, 10, FTW_PHYS);
		r("missing_rc=%d enoent=%d n=%d", rc, errno == ENOENT, c230_nw_n);
		return;
	case 2:
		mktree();
		c230_nw_n = 0;
		rc = nftw("top/a.txt", c230_nw_cb, 10, FTW_PHYS);
		r("file_rc=%d n=%d first=%s", rc, c230_nw_n, c230_nw_n ? c230_nw_seq[0] : "-");
		return;
	case 3:
		mktree();
		c230_nw_n = 0;
		rc = nftw("top", c230_nw_cb, 0, FTW_PHYS);
		r("nopen0_rc=%d n=%d", rc, c230_nw_n);
		return;
	case 4:
		mktree();
		c230_nw_n = 0;
		rc = nftw("top", c230_nw_cb, 10, FTW_PHYS | FTW_CHDIR);
		{
			char cwd[PATH_MAX];
			getcwd(cwd, sizeof cwd);
			r("chdir_restored=%d n=%d", strcmp(cwd, c183_cwd) == 0, c230_nw_n);
		}
		return;
	case 5:
		mktree();
		file_before_dir = 0;
		c230_nw_n = 0;
		rc = nftw("top", c230_nw_cb, 10, FTW_DEPTH | FTW_PHYS);
		for (j = 0; j < c230_nw_n; j++)
			if (strcmp(c230_nw_seq[j], "b.txt:0") == 0)
				file_before_dir = 1;
		r("depth_file_seen=%d rc=%d", file_before_dir, rc);
		return;
	case 6:
		mktree();
		stop = "top/d1";
		(void)stop;
		c230_nw_n = 0;
		rc = nftw("top/link", c230_nw_cb, 10, FTW_PHYS);
		r("link_phys_rc=%d errno=%d n=%d first=%s", rc, errno, c230_nw_n,
		    c230_nw_n ? c230_nw_seq[0] : "-");
		return;
	case 7:
		mktree();
		c230_nw_n = 0;
		rc = nftw("top", c230_nw_cb, 10, FTW_MOUNT | FTW_PHYS);
		r("mount_rc=%d n=%d", rc, c230_nw_n);
		return;
	case 8:
		mktree();
		c230_nw_n = 0;
		rc = nftw("top/flink", c230_nw_cb, 10, 0);
		r("flink_logical_n=%d", c230_nw_n);
		return;
	case 9:
		mktree();
		c230_nw_n = 0;
		rc = nftw("top/broken", c230_nw_cb, 10, FTW_PHYS);
		r("broken_rc=%d errno=%d n=%d first=%s", rc, errno, c230_nw_n,
		    c230_nw_n ? c230_nw_seq[0] : "-");
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: spawn corners 3 ---------------- */

static void
case_spawn3(int i)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t attr;
	pid_t pid;
	int rc, st;
	char path[PATH_MAX], b[256];
	snprintf(path, sizeof path, "%s/sp3-%d.out", c183_wd, i);
	switch (i) {
	case 0: {
		char *av[] = { (char *)self_path, "--cwd-base", NULL };
		if (!mkcase()) { r("mkcase failed"); return; }
		mkdir("subcwd", 0755);
		posix_spawn_file_actions_init(&fa);
		rc = posix_spawn_file_actions_addchdir(&fa, "subcwd");
		if (rc != 0) { r("addchdir=%d", rc); posix_spawn_file_actions_destroy(&fa); return; }
		rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		if (rc != 0) { r("spawn=%d", rc); return; }
		waitpid(pid, &st, 0);
		r("exited=%d code=%d", WIFEXITED(st) != 0, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	}
	case 1: {
		char *av[] = { (char *)self_path, "--cwd-base", NULL };
		posix_spawn_file_actions_init(&fa);
		rc = posix_spawn_file_actions_addchdir(&fa, "/nonexistent-dir-223/sub");
		r("addchdir_bad_ret=%d", rc);
		(void)av;
		posix_spawn_file_actions_destroy(&fa);
		return;
	}
	case 2: {
		char *av[] = { (char *)self_path, "--spawn-child", NULL };
		posix_spawnattr_init(&attr);
		rc = posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGDEF);
		r("setflags=%d", rc);
		posix_spawnattr_destroy(&attr);
		(void)av;
		return;
	}
	case 3: {
		char *av[] = { (char *)self_path, "--spawn-child", NULL };
		posix_spawnattr_init(&attr);
		{
			sigset_t ss;
			sigemptyset(&ss);
			rc = posix_spawnattr_setsigmask(&attr, &ss);
		}
		r("setsigmask=%d", rc);
		rc = posix_spawn(&pid, self_path, NULL, &attr, av, environ);
		posix_spawnattr_destroy(&attr);
		if (rc == 0) waitpid(pid, &st, 0);
		r(" spawn=%d", rc);
		return;
	}
	case 4:
		posix_spawn_file_actions_init(&fa);
		rc = posix_spawn_file_actions_adddup2(&fa, -1, STDOUT_FILENO);
		r("adddup2_bad_ret=%d", rc);
		posix_spawn_file_actions_destroy(&fa);
		return;
	case 5: {
		char *av[] = { (char *)self_path, "--spawn-child", NULL };
		posix_spawn_file_actions_init(&fa);
		rc = posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO,
		    "/nonexistent-dir-223/out", O_WRONLY | O_CREAT, 0644);
		r("addopen_badpath_ret=%d", rc);
		(void)av;
		posix_spawn_file_actions_destroy(&fa);
		return;
	}
	case 6: {
		size_t n;
		FILE *f;
		char *av[] = { (char *)self_path, "--spawn-child", NULL };
		posix_spawn_file_actions_init(&fa);
		(void)posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, path,
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		rc = posix_spawn(&pid, self_path, &fa, NULL, av, environ);
		posix_spawn_file_actions_destroy(&fa);
		if (rc != 0) { r("spawn=%d", rc); return; }
		waitpid(pid, &st, 0);
		f = fopen(path, "r");
		n = f ? fread(b, 1, sizeof b - 1, f) : 0;
		b[n] = 0;
		if (f) fclose(f);
		r("content=%s n=%zu", esc(b), n);
		return;
	}
	case 7:
		posix_spawn_file_actions_init(&fa);
		rc = posix_spawn_file_actions_addclose(&fa, -5);
		r("addclose_neg=%d", rc);
		posix_spawn_file_actions_destroy(&fa);
		return;
	case 8: {
		char *av[] = { (char *)self_path, "--spawn-child", NULL };
		posix_spawnattr_init(&attr);
		rc = posix_spawnattr_setpgroup(&attr, 0);
		r("setpgroup=%d", rc);
		rc = posix_spawn(&pid, self_path, NULL, &attr, av, environ);
		posix_spawnattr_destroy(&attr);
		if (rc == 0) waitpid(pid, &st, 0);
		r(" spawn=%d", rc);
		return;
	}
	case 9: {
		char *av[] = { (char *)"custom-argv0", "--spawn-child", NULL };
		rc = posix_spawn(&pid, self_path, NULL, NULL, av, environ);
		if (rc != 0) { r("spawn_argv0=%d", rc); return; }
		waitpid(pid, &st, 0);
		r("argv0_exited=%d code=%d", WIFEXITED(st) != 0, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		return;
	}
	default: r("nocase"); return;
	}
}

/* ---------------- C230: time corners 2 ---------------- */

static void
case_time2(int i)
{
	struct timespec ts;
	struct tm tm;
	char b[64];
	time_t t;
	memset(&ts, 0, sizeof ts);
	memset(&tm, 0, sizeof tm);
	switch (i) {
	case 0:
		r("timespec_get=%d sec_pos=%d", timespec_get(&ts, TIME_UTC) == 1, ts.tv_sec > 0);
		return;
	case 1:
		r("timespec_bad=%d", timespec_get(&ts, 9999) == 0);
		return;
	case 2:
		tm.tm_year = 70; tm.tm_mon = 0; tm.tm_mday = 1;
		tm.tm_hour = tm.tm_min = tm.tm_sec = 0; tm.tm_isdst = 0;
		r("timegm_epoch=%lld", (long long)timegm(&tm));
		return;
	case 3:
		tm.tm_year = 120; tm.tm_mon = 1; tm.tm_mday = 31;
		tm.tm_hour = 12; tm.tm_min = 0; tm.tm_sec = 0; tm.tm_isdst = 0;
		setenv("TZ", "UTC0", 1); tzset();
		t = mktime(&tm);
		r("feb31_norm=%d m=%d d=%d t_pos=%d", tm.tm_mday == 2 || tm.tm_mday == 3, tm.tm_mon + 1, tm.tm_mday, t > 0);
		return;
	case 4: {
		struct timespec res;
		clock_getres(CLOCK_REALTIME, &res);
		r("clkres_pos=%d", res.tv_sec >= 0 && res.tv_nsec > 0);
		return;
	}
	case 5:
		tm.tm_year = 120; tm.tm_mon = 5; tm.tm_mday = 15;
		tm.tm_hour = 10; tm.tm_min = 30; tm.tm_sec = 45; tm.tm_isdst = 0;
		t = timegm(&tm);
		{
			struct tm out;
			gmtime_r(&t, &out);
			r("gmt=%d-%d-%d %d", out.tm_year + 1900, out.tm_mon + 1, out.tm_mday, out.tm_hour);
		}
		return;
	case 6:
		t = 0;
		r("ctime0=%s", esc(strchr(ctime(&t), '\n') ? "" : ""));
		{
			char *c = ctime(&t);
			r(" ctimenonnull=%d len_ok=%d", c != NULL, c && strlen(c) >= 24);
		}
		return;
	case 7: {
		char buf[64];
		tm.tm_year = 120; tm.tm_mon = 0; tm.tm_mday = 2;
		tm.tm_hour = 3; tm.tm_min = 4; tm.tm_sec = 5; tm.tm_wday = 4; tm.tm_yday = 1; tm.tm_isdst = 0;
		r("asctime_r=%s", esc(asctime_r(&tm, buf) ? buf : "(null)"));
		return;
	}
	case 8:
		r("difftime=%g", difftime(100, 40));
		return;
	case 9: {
		struct timeval a = { 1, 500000 }, bb = { 2, 0 };
		r("tv_cmp=%d", timercmp(&a, &bb, <) != 0 && timercmp(&bb, &a, >) != 0);
		return;
	}
	case 10:
		tm.tm_year = 70; tm.tm_mon = 0; tm.tm_mday = 1; tm.tm_isdst = 0;
		tm.tm_gmtoff = 0;
		r("gmtime0=%d", gmtime_r(&(time_t){0}, &tm) != NULL && tm.tm_year == 70);
		return;
	case 11:
		setenv("TZ", "UTC0", 1); tzset();
		r("tzname_utc=%d std=%s", timezone == 0, esc(tzname[0]));
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: math corners 2 ---------------- */

static void
case_math2(int i)
{
	double d;
	int e;
	switch (i) {
	case 0:
		r("nearbyint_2.5=%g nearbyint_3.5=%g", nearbyint(2.5), nearbyint(3.5));
		return;
	case 1:
		d = frexp(12.0, &e);
		r("frexp=%g e=%d", d, e);
		return;
	case 2: {
		double ip;
		d = modf(3.75, &ip);
		r("modf_frac=%g ip=%g", d, ip);
		return;
	}
	case 3:
		r("ldexp=%g scalbn=%g", ldexp(1.5, 3), scalbn(1.5, 3));
		return;
	case 4:
		r("ilogb_8=%d ilogb_0_fp=%d ilogb_inf=%d", ilogb(8.0), ilogb(0.0), ilogb(INFINITY));
		return;
	case 5:
		r("nextafter_pred=%d", nextafter(1.0, 2.0) > 1.0 && nextafter(1.0, 0.0) < 1.0);
		return;
	case 6:
		r("signbit=%d,%d", signbit(-0.0) != 0, signbit(0.0) == 0);
		return;
	case 7:
		r("copysign=%g", copysign(3.0, -1.0));
		return;
	case 8:
		r("remainder=%g", remainder(7.0, 3.0));
		return;
	case 9:
		r("fma=%d", fma(2.0, 3.0, 1.0) == 7.0);
		return;
	case 10:
		r("rint_2.5=%g rint_3.5=%g", rint(2.5), rint(3.5));
		return;
	case 11:
		r("fpclassify=%d,%d", fpclassify(0.0) == FP_ZERO, fpclassify(1.5) == FP_NORMAL);
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: scandir corners 3 ---------------- */

static int
c230_scan_filter(const struct dirent *d)
{
	return d->d_name[0] != '.';
}

static int
c230_scan_rev(const struct dirent **a, const struct dirent **b)
{
	return strcmp((*b)->d_name, (*a)->d_name);
}

static void
case_scan3(int i)
{
	struct dirent **list;
	int n, j, k;
	if (!mkcase()) { r("mkcase failed"); return; }
	touch("bb");
	touch("aa");
	touch("cc");
	touch(".hid");
	mkdir("dd", 0755);
	symlink("aa", "ee");
	switch (i) {
	case 0:
		n = scandir(".", &list, c230_scan_filter, alphasort);
		r("n=%d", n);
		for (j = 0; j < n; j++) { r(" %s", esc(list[j]->d_name)); free(list[j]); }
		free(list);
		return;
	case 1:
		n = scandir(".", &list, c230_scan_filter, c230_scan_rev);
		r("n=%d last=%s", n, n > 0 ? esc(list[n - 1]->d_name) : "-");
		for (j = 0; j < n; j++) free(list[j]);
		free(list);
		return;
	case 2:
		n = scandir(".", &list, NULL, alphasort);
		r("all_n=%d", n);
		for (j = 0; j < n; j++) free(list[j]);
		free(list);
		return;
	case 3:
		errno = 0;
		n = scandir("no-such-dir-223", &list, NULL, alphasort);
		r("n=%d enoent=%d", n, errno == ENOENT);
		return;
	case 4:
		n = scandir(".", &list, c230_scan_filter, NULL);
		r("nullcmp_n=%d", n);
		for (j = 0; j < n; j++) free(list[j]);
		free(list);
		return;
	case 5:
		n = scandir("dd", &list, NULL, alphasort);
		r("empty_dir=%d %s", n, n == 2 && strcmp(list[0]->d_name, ".") == 0 ? "dots" : "other");
		for (j = 0; j < n; j++) free(list[j]);
		free(list);
		return;
	case 6:
		n = scandir(".", &list, c230_scan_filter, alphasort);
		k = 0;
		for (j = 0; j < n; j++) {
			if (strcmp(list[j]->d_name, "aa") == 0) k = 1;
			free(list[j]);
		}
		free(list);
		r("has_aa=%d n=%d", k, n);
		return;
	case 7:
		n = scandir("aa", &list, NULL, alphasort);
		r("file_notdir=%d enotdir=%d", n, errno == ENOTDIR);
		return;
	case 8:
		n = scandir(".", &list, c230_scan_filter, alphasort);
		r("sorted=%d", n > 0 && strcmp(list[0]->d_name, "aa") == 0);
		for (j = 0; j < n; j++) free(list[j]);
		free(list);
		return;
	case 9:
		n = scandir("ee", &list, NULL, alphasort);
		r("link_file=%d enotdir=%d", n, errno == ENOTDIR);
		if (n >= 0) { for (j = 0; j < n; j++) free(list[j]); free(list); }
		return;
	default: r("nocase"); return;
	}
}

/* ---------------- C230: conf corners 2 ---------------- */

static void
case_conf2(int i)
{
	char hn[256];
	size_t len;
	int k;
	long v;
	switch (i) {
	case 0:
		r("pagesize_self=%d pos=%d", sysconf(_SC_PAGESIZE) == getpagesize(), getpagesize() > 0);
		return;
	case 1:
		errno = 0;
		v = sysconf(-9999);
		r("bad=-1 errno=%d", v == -1 && errno == EINVAL);
		return;
	case 2:
		if (access("/var/db/timezone/zoneinfo", F_OK) != 0) { r("SKIP no /var/db/timezone/zoneinfo"); return; }
		r("tzname_max_pos=%d login_pos=%d", sysconf(_SC_TZNAME_MAX) > 0, sysconf(_SC_LOGIN_NAME_MAX) > 0);
		return;
	case 3: {
		char *os = NULL;
		len = 0;
		k = sysctlbyname("kern.ostype", NULL, &len, NULL, 0);
		r("ostype_len=%d", k == 0 && len > 4);
		if (k == 0) {
			os = malloc(len + 1);
			if (os && sysctlbyname("kern.ostype", os, &len, NULL, 0) == 0)
				r(" ostype_darwin=%d", strcmp(os, "Darwin") == 0);
			free(os);
		}
		return;
	}
	case 4:
		hn[0] = 0;
		k = gethostname(hn, sizeof hn);
		r("hostname_ok=%d nonempty=%d", k == 0, hn[0] != 0);
		return;
	case 5:
		r("open_max_pos=%d child_max_pos=%d", sysconf(_SC_OPEN_MAX) > 0, sysconf(_SC_CHILD_MAX) > 0);
		return;
	case 6: {
		int ps = 0;
		len = sizeof ps;
		k = sysctlbyname("hw.pagesize", &ps, &len, NULL, 0);
		r("hw_pagesize=%d eq=%d", k == 0 && ps > 0, ps == getpagesize());
		return;
	}
	case 7:
		r("arg_max_pos=%d", sysconf(_SC_ARG_MAX) > 0);
		return;
	case 8:
		r("nproc_pos=%d", sysconf(_SC_NPROCESSORS_ONLN) > 0);
		return;
	case 9:
		r("stream_max_pos=%d", sysconf(_SC_STREAM_MAX) > 0);
		return;
	default: r("nocase"); return;
	}
}


#include "C230-ext.c"
#include "C230-ext2.c"

static int
run_case(const struct c183_case *c, char *out, size_t cap)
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
		alarm(15);
		c183_resn = 0;
		c183_res[0] = 0;
		errno = 0;
		c->fn(c->arg);
		(void)!write(1, c183_res, strlen(c183_res));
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
	setenv("C230A", "v v", 1);
	setenv("C230B", "", 1);
	unsetenv("C230_UNSET");
	setenv("HOME", "/c183home", 1);
	/* warm directory-service caches: cold DS lookups can exceed the case alarm */
	{ struct passwd *pw; struct group *gr;
	  setpwent(); pw = getpwent(); (void)pw; endpwent();
	  setgrent(); gr = getgrent(); (void)gr; endgrent(); }
	snprintf(c183_wd, sizeof(c183_wd), "/tmp/c183.XXXXXX");
	if (!mkdtemp(c183_wd)) {
		fprintf(stderr, "C230: cannot create work dir\n");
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
	for (i = 0; i < 19; i++)
		addf("realpath", i, case_realpath);
	for (i = 0; i < 7; i++)
		addf("syslog", i, case_syslog);
	for (i = 0; i < 11; i++)
		addf("err", i, case_err);
	for (i = 0; i < 16; i++)
		addf("dbm", i, case_dbm);
	for (i = 0; i < 30; i++)
		addf("reg", i, case_regex);
	for (i = 0; i < 14; i++)
		addf("ctype", i, case_ctype);
	for (i = 0; i < 31; i++)
		addf("wcwidth", i, case_wcwidth);
	for (i = 0; i < 5; i++)
		addf("sortr", i, case_sortr);
	for (i = 0; i < 10; i++)
		addf("tsearch", i, case_tsearch);
	for (i = 0; i < 17; i++)
		addf("fts", i, case_fts);
	for (i = 0; i < 9; i++)
		addf("nftw", i, case_nftw);
	for (i = 0; i < (int)(sizeof fmcases / sizeof fmcases[0]); i++)
		addf("fnm", i, case_fnm);
	for (i = 0; i < (int)(sizeof fcases / sizeof fcases[0]) + 2; i++)
		addf("ffmt", i, case_ffmt);
	for (i = 0; i < 8; i++)
		addf("scanfm", i, case_scanfm);
	for (i = 0; i < 9; i++)
		addf("mktemp", i, case_mktemp);
	for (i = 0; i < 10; i++)
		addf("tty", i, case_tty);
	for (i = 0; i < 29; i++)
		addf("conf", i, case_conf);
	for (i = 0; i < 8; i++)
		addf("wcnocmd", i, case_wcnocmd);
	for (i = 0; i < 3; i++)
		addf("hsearch", i, case_hsearch);
	for (i = 0; i < 3; i++)
		addf("lsearch", i, case_lsearch);
	for (i = 0; i < 10; i++)
		addf("wexp2", i, case_wexp2);
	for (i = 0; i < 26; i++)
		addf("locale", i, case_locale);
	for (i = 0; i < 56; i++)
		addf("pf", i, case_pf);
	for (i = 0; i < 31; i++)
		addf("sc2", i, case_sc2);
	for (i = 0; i < 44; i++)
		addf("str", i, case_str);
	for (i = 0; i < 13; i++)
		addf("glob2", i, case_glob2);
	for (i = 0; i < 12; i++)
		addf("wexp3", i, case_wexp3);
	for (i = 0; i < 15; i++)
		addf("iconv2", i, case_iconv2);
	for (i = 0; i < 22; i++)
		addf("mb2", i, case_mb2);
	for (i = 0; i < 23; i++)
		addf("stdio2", i, case_stdio2);
	for (i = 0; i < 15; i++)
		addf("getopt", i, case_getopt);
	for (i = 0; i < 9; i++)
		addf("getsubopt", i, case_getsubopt);
	for (i = 0; i < (int)(sizeof recases2 / sizeof recases2[0]); i++)
		addf("regex3", i, case_regex2);
	for (i = 0; i < (int)(sizeof nlcases / sizeof nlcases[0]); i++)
		addf("nl2", i, case_nl2);
	for (i = 0; i < (int)(sizeof sfmts / sizeof sfmts[0]) + 6; i++)
		addf("sftime", i, case_sftime);
	for (i = 0; i < (int)(sizeof spcases / sizeof spcases[0]); i++)
		addf("sptime", i, case_sptime);
	for (i = 0; i < 6; i++)
		addf("jmp", i, case_jmp);
	for (i = 0; i < 10; i++)
		addf("spawn", i, case_spawn);
	for (i = 0; i < 5; i++)
		addf("fmtmsg", i, case_fmtmsg);
	for (i = 0; i < 18; i++)
		addf("stdio3", i, case_stdio3);
	for (i = 0; i < 16; i++)
		addf("pf2", i, case_pf2);
	for (i = 0; i < 14; i++)
		addf("sc3", i, case_sc3);
	for (i = 0; i < 16; i++)
		addf("reg4", i, case_reg4);
	for (i = 0; i < 16; i++)
		addf("coll", i, case_coll);
	for (i = 0; i < (int)(sizeof icases3 / sizeof icases3[0]); i++)
		addf("iconv3", i, case_iconv3);
	for (i = 0; i < 12; i++)
		addf("fnm2", i, case_fnm2);
	for (i = 0; i < 16; i++)
		addf("path", i, case_path);
	for (i = 0; i < 11; i++)
		addf("tz2", i, case_tz2);
	for (i = 0; i < 6; i++)
		addf("err2", i, case_err2);
	for (i = 0; i < 6; i++)
		addf("jmp2", i, case_jmp2);
	for (i = 0; i < 6; i++)
		addf("sort2", i, case_sort2);
	for (i = 0; i < 8; i++)
		addf("xl", i, case_xl);
	for (i = 0; i < 16; i++)
		addf("stdio4", i, case_stdio4);
	for (i = 0; i < 15; i++)
		addf("pf3", i, case_pf3);
	for (i = 0; i < 12; i++)
		addf("sc4", i, case_sc4);
	for (i = 0; i < 16; i++)
		addf("mb3", i, case_mb3);
	for (i = 0; i < 11; i++)
		addf("loc3", i, case_loc3);
	for (i = 0; i < 12; i++)
		addf("iconv4", i, case_iconv4);
	for (i = 0; i < 15; i++)
		addf("reg5", i, case_reg5);
	for (i = 0; i < 16; i++)
		addf("glob3", i, case_glob3);
	for (i = 0; i < 14; i++)
		addf("sftime2", i, case_sftime2);
	for (i = 0; i < 16; i++)
		addf("sptime2", i, case_sptime2);
	for (i = 0; i < 9; i++)
		addf("pwdgrp", i, case_pwdgrp);
	for (i = 0; i < 11; i++)
		addf("fts2", i, case_fts2);
	for (i = 0; i < 14; i++)
		addf("tio", i, case_tio);
	for (i = 0; i < 6; i++)
		addf("syslog2", i, case_syslog2);
	for (i = 0; i < 9; i++)
		addf("dbm2", i, case_dbm2);
	for (i = 0; i < 10; i++)
		addf("sort3", i, case_sort3);
	for (i = 0; i < 9; i++)
		addf("getdate", i, case_getdate);
	for (i = 0; i < 16; i++)
		addf("stdio5", i, case_stdio5);
	for (i = 0; i < 16; i++)
		addf("pf4", i, case_pf4);
	for (i = 0; i < 14; i++)
		addf("sc5", i, case_sc5);
	for (i = 0; i < 16; i++)
		addf("mb4", i, case_mb4);
	for (i = 0; i < 14; i++)
		addf("loc4", i, case_loc4);
	for (i = 0; i < 14; i++)
		addf("iconv5", i, case_iconv5);
	for (i = 0; i < 16; i++)
		addf("reg6", i, case_reg6);
	for (i = 0; i < 14; i++)
		addf("glob4", i, case_glob4);
	for (i = 0; i < 17; i++)
		addf("sftime3", i, case_sftime3);
	for (i = 0; i < 16; i++)
		addf("sptime3", i, case_sptime3);
	for (i = 0; i < 12; i++)
		addf("pwdgrp2", i, case_pwdgrp2);
	for (i = 0; i < 12; i++)
		addf("fts3", i, case_fts3);
	for (i = 0; i < 12; i++)
		addf("tio2", i, case_tio2);
	for (i = 0; i < 8; i++)
		addf("syslog3", i, case_syslog3);
	for (i = 0; i < 12; i++)
		addf("dbm3", i, case_dbm3);
	for (i = 0; i < 12; i++)
		addf("sort4", i, case_sort4);
	for (i = 0; i < 12; i++)
		addf("getdate2", i, case_getdate2);
	for (i = 0; i < 14; i++)
		addf("misc5", i, case_misc5);
	for (i = 0; i < 16; i++)
		addf("stdio6", i, case_stdio6);
	for (i = 0; i < 16; i++)
		addf("pf5", i, case_pf5);
	for (i = 0; i < 16; i++)
		addf("sc6", i, case_sc6);
	for (i = 0; i < 16; i++)
		addf("mb5", i, case_mb5);
	for (i = 0; i < 14; i++)
		addf("loc5", i, case_loc5);
	for (i = 0; i < 14; i++)
		addf("iconv6", i, case_iconv6);
	for (i = 0; i < 16; i++)
		addf("reg7", i, case_reg7);
	for (i = 0; i < 14; i++)
		addf("glob5", i, case_glob5);
	for (i = 0; i < 14; i++)
		addf("sftime4", i, case_sftime4);
	for (i = 0; i < 14; i++)
		addf("sptime4", i, case_sptime4);
	for (i = 0; i < 12; i++)
		addf("pwdgrp3", i, case_pwdgrp3);
	for (i = 0; i < 16; i++)
		addf("misc6", i, case_misc6);
	for (i = 0; i < 12; i++)
		addf("sort5", i, case_sort5);
	for (i = 0; i < 13; i++)
		addf("dbm4", i, case_dbm4);
	for (i = 0; i < 8; i++)
		addf("fts4", i, case_fts4);
	for (i = 0; i < 9; i++)
		addf("getdate3", i, case_getdate3);
	for (i = 0; i < 9; i++)
		addf("tio3", i, case_tio3);
	for (i = 0; i < 6; i++)
		addf("syslog4", i, case_syslog4);
	for (i = 0; i < 16; i++)
		addf("stdio7", i, case_stdio7);
	for (i = 0; i < 16; i++)
		addf("pf6", i, case_pf6);
	for (i = 0; i < 14; i++)
		addf("sc7", i, case_sc7);
	for (i = 0; i < 14; i++)
		addf("mb6", i, case_mb6);
	for (i = 0; i < 12; i++)
		addf("loc6", i, case_loc6);
	for (i = 0; i < 14; i++)
		addf("iconv7", i, case_iconv7);
	for (i = 0; i < 16; i++)
		addf("reg8", i, case_reg8);
	for (i = 0; i < 12; i++)
		addf("glob6", i, case_glob6);
	for (i = 0; i < 10; i++)
		addf("fnm3", i, case_fnm3);
	for (i = 0; i < 12; i++)
		addf("sftime5", i, case_sftime5);
	for (i = 0; i < 12; i++)
		addf("sptime5", i, case_sptime5);
	for (i = 0; i < 10; i++)
		addf("pwdgrp4", i, case_pwdgrp4);
	for (i = 0; i < 12; i++)
		addf("env", i, case_env);
	for (i = 0; i < 16; i++)
		addf("num", i, case_num);
	for (i = 0; i < 16; i++)
		addf("gopt2", i, case_gopt2);
	for (i = 0; i < 14; i++)
		addf("misc7", i, case_misc7);
	for (i = 0; i < 10; i++)
		addf("sort6", i, case_sort6);
	for (i = 0; i < 10; i++)
		addf("search2", i, case_search2);
	for (i = 0; i < 12; i++)
		addf("dbm5", i, case_dbm5);
	for (i = 0; i < 10; i++)
		addf("fts5", i, case_fts5);
	for (i = 0; i < 8; i++)
		addf("getdate4", i, case_getdate4);
	for (i = 0; i < 8; i++)
		addf("tio4", i, case_tio4);
	for (i = 0; i < 6; i++)
		addf("syslog5", i, case_syslog5);

	for (i = 0; i < 16; i++)
		addf("stdio8", i, case_stdio8);
	for (i = 0; i < 16; i++)
		addf("pf7", i, case_pf7);
	for (i = 0; i < 14; i++)
		addf("sc8", i, case_sc8);
	for (i = 0; i < 14; i++)
		addf("mb7", i, case_mb7);
	for (i = 0; i < 12; i++)
		addf("loc7", i, case_loc7);
	for (i = 0; i < 14; i++)
		addf("iconv8", i, case_iconv8);
	for (i = 0; i < 16; i++)
		addf("reg9", i, case_reg9);
	for (i = 0; i < 12; i++)
		addf("glob7", i, case_glob7);
	for (i = 0; i < 10; i++)
		addf("fnm4", i, case_fnm4);
	for (i = 0; i < 12; i++)
		addf("sftime6", i, case_sftime6);
	for (i = 0; i < 12; i++)
		addf("sptime6", i, case_sptime6);
	for (i = 0; i < 10; i++)
		addf("pwdgrp5", i, case_pwdgrp5);
	for (i = 0; i < 12; i++)
		addf("env2", i, case_env2);
	for (i = 0; i < 16; i++)
		addf("num2", i, case_num2);
	for (i = 0; i < 14; i++)
		addf("gopt3", i, case_gopt3);
	for (i = 0; i < 14; i++)
		addf("misc8", i, case_misc8);
	for (i = 0; i < 10; i++)
		addf("crypt2", i, case_crypt2);
	for (i = 0; i < 13; i++)
		addf("vis2", i, case_vis2);
	for (i = 0; i < 10; i++)
		addf("sort7", i, case_sort7);
	for (i = 0; i < 8; i++)
		addf("search3", i, case_search3);
	for (i = 0; i < 12; i++)
		addf("dbm6", i, case_dbm6);
	for (i = 0; i < 10; i++)
		addf("fts6", i, case_fts6);
	for (i = 0; i < 11; i++)
		addf("getdate5", i, case_getdate5);
	for (i = 0; i < 8; i++)
		addf("tio5", i, case_tio5);
	for (i = 0; i < 8; i++)
		addf("syslog6", i, case_syslog6);
	for (i = 0; i < 12; i++)
		addf("wcs2", i, case_wcs2);
	for (i = 0; i < 12; i++)
		addf("str2", i, case_str2);
	for (i = 0; i < 8; i++)
		addf("nftw2", i, case_nftw2);
	for (i = 0; i < 10; i++)
		addf("spawn2", i, case_spawn2);

	for (i = 0; i < 14; i++)
		addf("stdio9", i, case_stdio9);
	for (i = 0; i < 16; i++)
		addf("pf8", i, case_pf8);
	for (i = 0; i < 14; i++)
		addf("sc9", i, case_sc9);
	for (i = 0; i < 14; i++)
		addf("mb8", i, case_mb8);
	for (i = 0; i < 14; i++)
		addf("loc8", i, case_loc8);
	for (i = 0; i < 14; i++)
		addf("iconv9", i, case_iconv9);
	for (i = 0; i < 16; i++)
		addf("reg10", i, case_reg10);
	for (i = 0; i < 12; i++)
		addf("glob8", i, case_glob8);
	for (i = 0; i < 12; i++)
		addf("fnm5", i, case_fnm5);
	for (i = 0; i < 14; i++)
		addf("sftime7", i, case_sftime7);
	for (i = 0; i < 14; i++)
		addf("sptime7", i, case_sptime7);
	for (i = 0; i < 12; i++)
		addf("pwdgrp6", i, case_pwdgrp6);
	for (i = 0; i < 12; i++)
		addf("env3", i, case_env3);
	for (i = 0; i < 16; i++)
		addf("num3", i, case_num3);
	for (i = 0; i < 14; i++)
		addf("gopt4", i, case_gopt4);
	for (i = 0; i < 12; i++)
		addf("sort8", i, case_sort8);
	for (i = 0; i < 10; i++)
		addf("search4", i, case_search4);
	for (i = 0; i < 12; i++)
		addf("dbm7", i, case_dbm7);
	for (i = 0; i < 10; i++)
		addf("fts7", i, case_fts7);
	for (i = 0; i < 14; i++)
		addf("str3", i, case_str3);
	for (i = 0; i < 12; i++)
		addf("wcs3", i, case_wcs3);
	for (i = 0; i < 12; i++)
		addf("vis3", i, case_vis3);
	for (i = 0; i < 14; i++)
		addf("misc9", i, case_misc9);
	for (i = 0; i < 10; i++)
		addf("tio6", i, case_tio6);
	for (i = 0; i < 10; i++)
		addf("syslog7", i, case_syslog7);
	for (i = 0; i < 10; i++)
		addf("nftw3", i, case_nftw3);
	for (i = 0; i < 10; i++)
		addf("spawn3", i, case_spawn3);
	for (i = 0; i < 12; i++)
		addf("time2", i, case_time2);
	for (i = 0; i < 12; i++)
		addf("math2", i, case_math2);
	for (i = 0; i < 10; i++)
		addf("scan3", i, case_scan3);
	for (i = 0; i < 10; i++)
		addf("conf2", i, case_conf2);
	c230_register();

	if (!check) {
		const char *only = getenv("C230_ONLY");

		for (i = 0; i < c183_ncases; i++) {
			char out[MAXRES];

			if (only && !strstr(c183_cases[i].name, only))
				continue;
			run_case(&c183_cases[i], out, sizeof out);
			printf("c230.%s=%s\n", c183_cases[i].name, out);
		}
		rmrf(c183_wd);
		return 0;
	}

	{
		FILE *f = fopen(argv[2], "r");
		char line[8192];

		if (!f) {
			fprintf(stderr, "C230: cannot open golden %s\n", argv[2]);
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

				snprintf(key, sizeof key, "c230.%s", c183_cases[j].name);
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
					printf("C230-SKIP %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				} else if (strcmp(out, host) == 0)
					matched++;
				else {
					diffs++;
					printf("C230-DIFF %s host=%s guest=%s\n",
					    c183_cases[j].name, host, out);
				}
				break;
			}
			if (!found) {
				diffs++;
				printf("C230-DIFF %s host=%s guest=(missing)\n", line, host);
			}
		}
		fclose(f);
	}
	n -= skipped;
	printf("C230-CHECK %s n=%d matched=%d diffs=%d skipped=%d\n",
	    diffs == 0 ? "PASS" : "FAIL", n, matched, diffs, skipped);
	rmrf(c183_wd);
	return diffs == 0 ? 0 : 1;
}
