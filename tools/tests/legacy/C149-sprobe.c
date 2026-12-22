/* SPDX-License-Identifier: MPL-2.0 */
/* C149-sprobe: string/memory edge cases, stdio buffering and error paths,
 * error-code strings. Values, errno and boolean facts only. */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <locale.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wchar.h>
#include "C149-probe.h"


static void
string_checks(void)
{
	char b[16];
	char *p;
	size_t n;

	memset(b, 'X', sizeof b);
	n = strlcpy(b, "hello world", 8);
	line("strlcpy.trunc", "%zu %s", n, b);
	memset(b, 'X', sizeof b);
	n = strlcpy(b, "hello", 0);
	line("strlcpy.n0", "%zu %c", n, b[0]);
	memset(b, 'X', sizeof b);
	n = strlcpy(b, "hello", 1);
	line("strlcpy.n1", "%zu %d", n, (int)b[0]);
	strcpy(b, "hi");
	n = strlcat(b, "there", 8);
	line("strlcat.fit", "%zu %s", n, b);
	n = strlcat(b, "!", 8);
	line("strlcat.trunc", "%zu %s", n, b);
	n = strlcat(b, "x", 0);
	line("strlcat.n0", "%zu %s", n, b);

	memset(b, 'X', sizeof b);
	p = stpncpy(b, "ab", 5);
	line("stpncpy", "%td %d%d%d%d%d", p - b, b[0], b[1], b[2], b[3], b[4]);
	p = stpcpy(b, "q");
	line("stpcpy", "%td %s", p - b, b);

	line("strnlen", "%zu %zu %zu", strnlen("abc", 0), strnlen("abc", 3), strnlen("abc", 9));
	memset(b, 'X', sizeof b);
	strncpy(b, "ab", 5);
	line("strncpy.pad", "%d%d%d%d%d", b[0], b[1], b[2], b[3], b[4]);
	memset(b, 'X', sizeof b);
	strcpy(b, "a");
	strncat(b, "bcd", 2);
	line("strncat", "%s", b);

	{
		char src[8] = "abcdefg";
		p = memccpy(src, "xyQz", 'Q', 4);
		line("memccpy.hit", "%td %s", p ? p - src : -1, src);
		memcpy(src, "abcdefg", 8);
		p = memccpy(src, "xy", 'Q', 2);
		line("memccpy.miss", "%d %s", p == NULL, src);
	}
	{
		const char *h = "abcabc";
		p = memmem(h, 6, "", 0);
		line("memmem.empty", "%td", p ? p - h : -1);
		p = memmem(h, 6, "cab", 3);
		line("memmem.mid", "%td", p ? p - h : -1);
		p = memmem(h, 6, "zz", 2);
		line("memmem.miss", "%td", p ? p - h : -1);
		p = memmem("aaa", 3, "aa", 2);
		line("memmem.overlap", "%td", p ? p - "aaa" : -1);
	}
	{
		const char *h = "foo bar baz";
		p = strnstr(h, "bar", 3);
		line("strnstr.limit", "%td", p ? p - h : -1);
		p = strnstr(h, "bar", 7);
		line("strnstr.hit", "%td", p ? p - h : -1);
		p = strnstr(h, "", 3);
		line("strnstr.empty", "%td", p ? p - h : -1);
	}
	{
		char s[] = ",a,,b,";
		char *q = s;
		int i = 0;

		while (i < 6 && (p = strsep(&q, ",")) != NULL)
			line_n("strsep.%d", i++, "[%s]", p);
		line("strsep.count", "%d", i);
	}
	{
		char s[] = "  a  b ";
		char *save = NULL;

		p = strtok_r(s, " ", &save);
		line("strtok_r.1", "%s", p ? p : "null");
		p = strtok_r(NULL, " ", &save);
		line("strtok_r.2", "%s", p ? p : "null");
		p = strtok_r(NULL, " ", &save);
		line("strtok_r.3", "%s", p ? p : "null");
	}
	{
		char s[] = " a b ";
		int i = 0;

		for (p = strtok(s, " "); p && i < 4; p = strtok(NULL, " "))
			line_n("strtok.%d", i++, "%s", p);
	}
	p = strcasestr("Hello WORLD", "world");
	line("strcasestr", "%td", p ? p - "Hello WORLD" : -1);
	line("strcasecmp", "%d %d", strcasecmp("AbC", "abc"), strncasecmp("aXc", "abc", 2));
	{
		static const mode_t modes[] = { 0755, 0644, 01777, 04755, 0 };
		char mb[12];
		int i;

		for (i = 0; modes[i] || i == 0; i++) {
			strmode(modes[i], mb);
			line_n("strmode.%d", i, "%s", mb);
			if (i > 2)
				break;
		}
	}
	line("strsignal.abrt", "%s", esc(strsignal(SIGABRT)));
	line("strsignal.segv", "%s", esc(strsignal(SIGSEGV)));
	line("strsignal.usr1", "%s", esc(strsignal(SIGUSR1)));
	{
		char eb[64];
		int r;

		memset(eb, 0, sizeof eb);
		errno = 0;
		r = strerror_r(ENOENT, eb, sizeof eb);
		line("strerror_r.xsi", "%d errno=%d %s", r, errno, eb);
		memset(eb, 0, sizeof eb);
		errno = 0;
		r = strerror_r(12345, eb, sizeof eb);
		line("strerror_r.bad", "%d errno=%d %s", r, errno, eb);
		memset(eb, 0, sizeof eb);
		errno = 0;
		r = strerror_r(ENOENT, eb, 3);
		line("strerror_r.small", "%d errno=%d %s", r, errno, esc(eb));
	}
	{
		char a[12] = "0123456789";

		memmove(a + 2, a, 5);
		line("memmove.fwd", "%s", a);
		memmove(a, a + 2, 5);
		line("memmove.bwd", "%s", a);
	}
	line("bcmp", "%d %d", bcmp("abc", "abc", 3), bcmp("abc", "abd", 3) != 0);
	line("memchr.n0", "%d", memchr("abc", 'a', 0) == NULL);
	line("strchr.nul", "%td", strchr("abc", '\0') - "abc");
	line("strspn", "%zu %zu %zu", strspn("aabbc", "ab"), strcspn("aabbc", "c"),
	    strspn("", "ab"));
	line("strpbrk", "%td %d", strpbrk("hello", "lo") - "hello",
	    strpbrk("hello", "z") == NULL);
	{
		char sw[8] = "abcdefg", sd[8];

		memset(sd, 0, sizeof sd);
		swab(sw, sd, 6);
		line_hex("swab", sd, 8);
	}
	line("timingsafe", "%d %d", timingsafe_bcmp("abc", "abc", 3),
	    timingsafe_bcmp("abc", "abd", 3) != 0);
	{
		wchar_t wd[8];
		size_t r;

		r = wcslcpy(wd, L"wide", 8);
		line("wcslcpy", "%zu %d", r, (int)wd[4]);
		r = wcslcat(wd, L"!", 8);
		line("wcslcat", "%zu %d", r, (int)wd[5]);
		memset(wd, 0, sizeof wd);
		r = wcslcpy(wd, L"wide", 3);
		line("wcslcpy.trunc", "%zu %d %d", r, (int)wd[2], (int)wd[3]);
	}
	{
		char xf[64];
		size_t r = strxfrm(xf, "hello", sizeof xf);

		line("strxfrm", "%zu %s %d", r, xf, strcoll("a", "b") < 0);
	}
	{
		char s1[8] = "abc";

		strcat(s1, "de");
		line("strcat.ret", "%s", s1);
	}
	{
		char s2[8] = "ab";

		p = strrchr(s2, 'b');
		line("strrchr", "%td %d", p - s2, strrchr(s2, 'z') == NULL);
	}
	{
		const char *e = "";
		const char *h = "hay";

		line("strstr.edge", "%td %td %td", strstr(e, e) - e,
		    strstr(h, e) - h, strstr(h, "ay") - h);
	}
}

static long
fsize(FILE *f)
{
	struct stat st;

	if (fstat(fileno(f), &st) != 0)
		return -1;
	return (long)st.st_size;
}

static void
stdio_checks(void)
{
	char tdir[] = "/tmp/c149-s.XXXXXX";
	char b[64];
	int i, fd, r;
	FILE *f;
	char fbuf[16];
	char cwd[PATH_MAX];

	if (getcwd(cwd, sizeof cwd) == NULL)
		cwd[0] = 0;
	if (mkdtemp(tdir) == NULL) {
		line("fs.mkdtemp", "fail errno=%d", errno);
		return;
	}
	if (chdir(tdir) != 0) {
		line("fs.chdir", "fail errno=%d", errno);
		rmdir(tdir);
		return;
	}
	umask(022);

	i = snprintf(b, sizeof b, "%d/%u/%lld", INT_MIN, 4000000000u, LLONG_MIN);
	line("snprintf.ints", "%d %s", i, b);
	i = snprintf(b, sizeof b, "%#x|%#o|%05d|%-5d|%+d", 255, 8, 42, 42, 42);
	line("snprintf.flags", "%d %s", i, b);
	i = snprintf(NULL, 0, "%s-%d", "abc", 7);
	line("snprintf.null", "%d", i);
	memset(b, 'X', sizeof b);
	i = snprintf(b, 0, "%d", 12345);
	line("snprintf.size0", "%d %c", i, b[0]);
	i = snprintf(b, 4, "%s", "abcdef");
	line("snprintf.trunc", "%d %s", i, b);
	i = snprintf(b, sizeof b, "%.0f|%.0f|%.1f", 2.5, 3.5, 0.25);
	line("snprintf.round", "%d %s", i, b);
	i = snprintf(b, sizeof b, "%e|%g|%a", 1234.5, 0.0001234, 1.5);
	line("snprintf.flt", "%d %s", i, b);
	i = snprintf(b, sizeof b, "%*d|%.*s", -5, 42, 2, "abcdef");
	line("snprintf.star", "%d %s", i, b);
	{
		int nn = -1;

		i = snprintf(b, sizeof b, "ab%nc", &nn);
		line("snprintf.pn", "%d %d %s", i, nn, b);
	}
	{
		char z[8];

		i = snprintf(z, sizeof z, "a%cb", '\0');
		line("snprintf.nul", "%d", i);
		line_hex("snprintf.nul.hex", z, 4);
	}
	i = snprintf(b, sizeof b, "%p|%s", (void *)0, (char *)NULL);
	line("snprintf.nullptr", "%d %s", i, b);

	if ((f = fopen("t1", "w+")) == NULL) {
		line("stdio.open", "fail errno=%d", errno);
	} else {
		r = setvbuf(f, fbuf, _IOFBF, sizeof fbuf);
		line("setvbuf.full", "%d", r);
		fwrite("0123456789", 1, 10, f);
		line("setvbuf.full.flushed", "%ld", fsize(f));
		fflush(f);
		line("setvbuf.full.after", "%ld", fsize(f));
		line("setvbuf.late", "%d", setvbuf(f, NULL, _IONBF, 0));
		fclose(f);
	}
	if ((f = fopen("t2", "w+")) == NULL) {
		line("stdio.open2", "fail errno=%d", errno);
	} else {
		setvbuf(f, NULL, _IONBF, 0);
		fwrite("abc", 1, 3, f);
		line("setvbuf.none", "%ld", fsize(f));
		fclose(f);
	}
	if ((f = fopen("t3", "w+")) == NULL) {
		line("stdio.open3", "fail errno=%d", errno);
	} else {
		setvbuf(f, NULL, _IOLBF, 0);
		fwrite("ab", 1, 2, f);
		line("setvbuf.line1", "%ld", fsize(f));
		fwrite("\n", 1, 1, f);
		line("setvbuf.line2", "%ld", fsize(f));
		fclose(f);
	}
	if ((f = fmemopen("abc", 3, "r")) != NULL) {
		int c1 = getc(f), c2 = ungetc('Z', f), c3 = getc(f);
		int c4 = ungetc(EOF, f);

		line("ungetc.basic", "%d %d %d %d", c1, c2, c3, c4);
		line("ungetc.after", "%d", getc(f));
		while (getc(f) != EOF)
			;
		line("ungetc.eof", "%d %d %d", feof(f) != 0, ungetc('q', f), getc(f));
		fclose(f);
	} else {
		line("ungetc.open", "fail errno=%d", errno);
	}
	{
		char mb[8] = "xyz";

		f = fmemopen(mb, sizeof mb, "w");
		if (f) {
			fwrite("ab", 1, 2, f);
			line("fmemopen.before", "%d %d %d", (int)mb[0], (int)mb[1], (int)mb[2]);
			fflush(f);
			line("fmemopen.flush", "%d %d %d", (int)mb[0], (int)mb[1], (int)mb[2]);
			fclose(f);
			line("fmemopen.close", "%d %d %d %d", (int)mb[0], (int)mb[1], (int)mb[2], (int)mb[3]);
		} else
			line("fmemopen.w", "fail errno=%d", errno);
	}
	{
		char *buf = NULL;
		size_t sz = 0;

		f = open_memstream(&buf, &sz);
		if (f) {
			fwrite("ab", 1, 2, f);
			line("memstream.before", "%zu %d", sz, buf ? (int)strlen(buf) : -1);
			fflush(f);
			line("memstream.flush", "%zu %d", sz, buf ? (int)strlen(buf) : -1);
			fputc('\0', f);
			fwrite("cd", 1, 2, f);
			fclose(f);
			line("memstream.close", "%zu %d %d %d", sz, buf[0], buf[2], buf[3]);
			free(buf);
		} else
			line("memstream.open", "fail errno=%d", errno);
	}
	{
		char text[] = "one\ntwo";

		f = fmemopen(text, strlen(text), "r");
		if (f) {
			char *ln = NULL;
			size_t cap = 0;
			ssize_t g1 = getline(&ln, &cap, f);
			ssize_t g2 = getline(&ln, &cap, f);
			ssize_t g3 = getline(&ln, &cap, f);
			line("getline", "%td:%s %td:%s %td feof=%d", g1, esc(ln),
			    g2, esc(ln), g3, feof(f) != 0);
			free(ln);
			fclose(f);
		}
	}
	{
		char text[] = "one\ntwo";

		f = fmemopen(text, strlen(text), "r");
		if (f) {
			size_t len = 0;
			char *lp = fgetln(f, &len);
			line("fgetln", "%zu %d", len, lp ? lp[len - 1] : -1);
			lp = fgetln(f, &len);
			line("fgetln2", "%zu %d", len, lp ? lp[len - 1] : -1);
			fclose(f);
		}
	}
	if ((fd = open("t4", O_WRONLY | O_CREAT | O_TRUNC, 0644)) >= 0) {
		f = fdopen(fd, "w");
		if (f) {
			fputs("hi", f);
			fclose(f);
			errno = 0;
			r = fcntl(fd, F_GETFD);
			line("fdopen.close", "%d errno=%d", r, errno);
		}
	}
	if ((f = fopen("t5", "w")) != NULL) {
		line("fflush.all", "%d", fflush(NULL));
		fputs("x", f);
		fclose(f);
	}
	{
		char rbuf[4] = "abc";
		FILE *ro = fmemopen(rbuf, 3, "r");

		if (ro) {
			errno = 0;
			r = fputc('x', ro);
			line("ferror.write", "%d errno=%d ferror=%d", r, errno, ferror(ro) != 0);
			clearerr(ro);
			line("ferror.cleared", "%d", ferror(ro) != 0);
			fclose(ro);
		}
	}
	{
		char rfb[7] = "abcdef";
		FILE *rf = fmemopen(rfb, 6, "r");

		if (rf) {
			char pair[2];

			r = (int)fread(pair, 2, 5, rf);
			line("fread.short", "%d feof=%d ferror=%d", r, feof(rf) != 0,
			    ferror(rf) != 0);
			line("fread.size0", "%zu feof=%d", fread(pair, 0, 5, rf), feof(rf) != 0);
			fclose(rf);
		}
	}
	{
		char wfb[1] = "";

		FILE *wf = fmemopen(wfb, 0, "w");

		if (wf) {
			line("fwide.before", "%d", fwide(wf, 0));
			line("fwide.set", "%d", fwide(wf, 1));
			line("fwide.after", "%d", fwide(wf, 0));
			fclose(wf);
		} else
			line("fwide.open", "fail errno=%d", errno);
	}
	{
		FILE *bf = fopen("t6", "w+");

		if (bf) {
			line("fwide.byte.before", "%d", fwide(bf, 0));
			fputc('a', bf);
			line("fwide.byte.after", "%d", fwide(bf, 1));
			fclose(bf);
		}
	}
	{
		FILE *ap = fopen("t7", "a+");

		if (ap) {
			fputs("12", ap);
			fseek(ap, 0, SEEK_SET);
			fputs("X", ap);
			fseek(ap, 0, SEEK_SET);
			r = fgetc(ap);
			line("append.seek", "%d %ld", r, ftell(ap));
			fclose(ap);
		}
	}
	{
		FILE *sk = fopen("t8", "w+");

		if (sk) {
			fseek(sk, 5, SEEK_SET);
			fputs("z", sk);
			line("seek.hole", "%ld", ftell(sk));
			fseek(sk, 0, SEEK_END);
			line("seek.end", "%ld", ftell(sk));
			fseek(sk, -1, SEEK_END);
			line("seek.back", "%d", fgetc(sk));
			fclose(sk);
		}
	}
	if ((f = tmpfile()) != NULL) {
		fputs("tmp", f);
		rewind(f);
		line("tmpfile", "%d", fgetc(f));
		fclose(f);
	} else
		line("tmpfile.open", "fail errno=%d", errno);
	{
		char ab[64];
		char *ap = ab;

		r = asprintf(&ap, "%s=%d", "k", 42);
		line("asprintf", "%d %s", r, ap == ab ? "same" : ap);
		if (ap != ab)
			free(ap);
	}
	if ((fd = open("t9", O_WRONLY | O_CREAT | O_TRUNC, 0644)) >= 0) {
		r = dprintf(fd, "d%d", 7);
		close(fd);
		f = fopen("t9", "r");
		if (f) {
			line("dprintf", "%d %s", r, fgets(b, sizeof b, f) ? b : "eof");
			fclose(f);
		}
		errno = 0;
		line("dprintf.bad", "%d errno=%d", dprintf(-1, "x"), errno);
	}
	{
		int saved = dup(2);
		int efd = open("err.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);

		if (efd >= 0 && saved >= 0) {
			dup2(efd, 2);
			errno = ENOENT;
			perror("pfx");
			dup2(saved, 2);
			close(efd);
			close(saved);
			f = fopen("err.txt", "r");
			if (f) {
				b[0] = 0;
				fgets(b, sizeof b, f);
				line("perror", "%s", esc(b));
				fclose(f);
			}
		}
	}
	{
		char uqb[2] = "a";
		FILE *uq = fmemopen(uqb, 1, "r");

		if (uq) {
			int c = fgetc(uq);

			ungetc(c, uq);
			fpurge(uq);
			line("fpurge", "%d %d", c, fgetc(uq));
			fclose(uq);
		}
	}
	{
		static const char *names[] = { "t1", "t2", "t3", "t4", "t5", "t6",
		    "t7", "t8", "t9", "err.txt" };
		size_t k;

		for (k = 0; k < sizeof names / sizeof names[0]; k++)
			unlink(names[k]);
	}
	if (cwd[0])
		chdir(cwd);
	{
		char cmd[64];

		snprintf(cmd, sizeof cmd, "rm -rf %s", tdir);
		if (system(cmd) != 0)
			rmdir(tdir);
	}
}

static void
errlist_checks(void)
{
	line("err0", "%s", esc(strerror(0)));
	line("err1", "%s", esc(strerror(ENOENT)));
	line("err2", "%s", esc(strerror(EACCES)));
	line("err3", "%s", esc(strerror(EAGAIN)));
	line("err4", "%s", esc(strerror(EPIPE)));
	line("err5", "%s", esc(strerror(ENOTCAPABLE)));
	line("err6", "%s", esc(strerror(108)));
	line("err7", "%s", esc(strerror(4095)));
	line("err.list0", "%s", esc(sys_errlist[0]));
	line("err.list2", "%s", esc(sys_errlist[ENOENT]));
	line("err.nerr", "%d", sys_nerr);
}

int
main(int argc, char **argv)
{
	string_checks();
	stdio_checks();
	errlist_checks();
	return c149_finish(argc, argv, "C149-sprobe");
}
