/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C105 probe 1: stdlib + string/mem + errno/assert parity.
 * Prints named checks; --check compares against the macOS host golden.
 */
#include "C105-probe.h"

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <locale.h>
#include <regex.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static void
probe_strtod_one(const char *label, const char *s)
{
	char *end = NULL;
	double d;
	int e;

	errno = 0;
	d = strtod(s, &end);
	e = errno;
	line_l("strtod.%s.val", label, "%a", d);
	line_l("strtod.%s.errno", label, "%d", e);
	line_l("strtod.%s.end", label, "%d", end == NULL ? -1 : (int)(end - s));
}

static void
probe_strtof_one(const char *label, const char *s)
{
	char *end = NULL;
	float f;
	int e;

	errno = 0;
	f = strtof(s, &end);
	e = errno;
	line_l("strtof.%s.val", label, "%a", (double)f);
	line_l("strtof.%s.errno", label, "%d", e);
	line_l("strtof.%s.end", label, "%d", end == NULL ? -1 : (int)(end - s));
}

static void
probe_strtold_one(const char *label, const char *s)
{
	char *end = NULL;
	long double ld;
	int e;

	errno = 0;
	ld = strtold(s, &end);
	e = errno;
	line_l("strtold.%s.val", label, "%La", ld);
	line_l("strtold.%s.errno", label, "%d", e);
	line_l("strtold.%s.end", label, "%d", end == NULL ? -1 : (int)(end - s));
}

static void
probe_strtol_one(const char *label, const char *s, int base)
{
	char *end = NULL;
	long v;
	int e;

	errno = 0;
	v = strtol(s, &end, base);
	e = errno;
	line_l("strtol.%s.val", label, "%ld", v);
	line_l("strtol.%s.errno", label, "%d", e);
	line_l("strtol.%s.end", label, "%d", end == NULL ? -1 : (int)(end - s));
}

static void
probe_strtoul_one(const char *label, const char *s, int base)
{
	char *end = NULL;
	unsigned long v;
	int e;

	errno = 0;
	v = strtoul(s, &end, base);
	e = errno;
	line_l("strtoul.%s.val", label, "%lu", v);
	line_l("strtoul.%s.errno", label, "%d", e);
	line_l("strtoul.%s.end", label, "%d", end == NULL ? -1 : (int)(end - s));
}

static void
probe_strtoll_one(const char *label, const char *s, int base)
{
	char *end = NULL;
	long long v;
	int e;

	errno = 0;
	v = strtoll(s, &end, base);
	e = errno;
	line_l("strtoll.%s.val", label, "%lld", v);
	line_l("strtoll.%s.errno", label, "%d", e);
	line_l("strtoll.%s.end", label, "%d", end == NULL ? -1 : (int)(end - s));
}

static void
probe_strtoull_one(const char *label, const char *s, int base)
{
	char *end = NULL;
	unsigned long long v;
	int e;

	errno = 0;
	v = strtoull(s, &end, base);
	e = errno;
	line_l("strtoull.%s.val", label, "%llu", v);
	line_l("strtoull.%s.errno", label, "%d", e);
	line_l("strtoull.%s.end", label, "%d", end == NULL ? -1 : (int)(end - s));
}

static int
cmp_int_asc(const void *a, const void *b)
{
	int x = *(const int *)a, y = *(const int *)b;

	return (x > y) - (x < y);
}

static int
cmp_int_desc(const void *a, const void *b)
{
	return cmp_int_asc(b, a);
}

static int
cmp_str(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int
cmp_r(void *thunk, const void *a, const void *b)
{
	int m = *(const int *)thunk;
	int x = *(const int *)a, y = *(const int *)b;

	return m * ((x > y) - (x < y));
}

static void
probe_qsort(void)
{
	int a[] = { 5, 3, 9, 1, 7, 2, 8, 6, 4, 0 };
	int n = (int)(sizeof a / sizeof a[0]), i;
	const char *s[] = { "pear", "apple", "fig", "banana" };
	char buf[64];
	int off = 0, m = -1;

	qsort(a, (size_t)n, sizeof a[0], cmp_int_asc);
	off = 0;
	for (i = 0; i < n; i++)
		off += snprintf(buf + off, sizeof buf - (size_t)off, "%d,", a[i]);
	line("qsort.asc", "%s", buf);
	qsort(a, (size_t)n, sizeof a[0], cmp_int_desc);
	off = 0;
	for (i = 0; i < n; i++)
		off += snprintf(buf + off, sizeof buf - (size_t)off, "%d,", a[i]);
	line("qsort.desc", "%s", buf);
	qsort(s, 4, sizeof s[0], cmp_str);
	line("qsort.str", "%s,%s,%s,%s", s[0], s[1], s[2], s[3]);
	a[0] = 9; a[1] = -3; a[2] = 4;
	qsort_r(a, 3, sizeof a[0], &m, cmp_r);
	line("qsort_r.neg", "%d,%d,%d", a[0], a[1], a[2]);
	{
		int key = 6, *found;

		found = bsearch(&key, a, 3, sizeof a[0], cmp_int_asc);
		line("bsearch.hit", "%d", found ? (int)(found - a) : -1);
		key = 42;
		found = bsearch(&key, a, 3, sizeof a[0], cmp_int_asc);
		line("bsearch.miss", "%d", found ? (int)(found - a) : -1);
	}
}

static void
probe_realpath(void)
{
	char buf[PATH_MAX];
	char *r;

	r = realpath("/", buf);
	line_str("realpath.root", r ? r : "(null)");
	r = realpath("/.", buf);
	line_str("realpath.rootdot", r ? r : "(null)");
	errno = 0;
	r = realpath("/no/such/c105/path", buf);
	line("realpath.enone", "r=%d errno=%d", r != NULL, errno);
	r = realpath("/", NULL);
	line("realpath.alloc", "r=%d val=%s", r != NULL, r ? r : "(null)");
	free(r);
	r = realpath(".", buf);
	line("realpath.dot", "r=%d abs=%d clean=%d", r != NULL,
	    r != NULL && r[0] == '/',
	    r != NULL && strstr(r, "/./") == NULL && strstr(r, "/../") == NULL);
}

static void
probe_tempfiles(void)
{
	char t[] = "/tmp/c105XXXXXX";
	char d[] = "/tmp/c105dXXXXXX";
	int fd;
	struct stat st;
	char c = 'z', got = 0;

	umask(022);
	fd = mkstemp(t);
	line("mkstemp.fd", "%d", fd >= 0);
	if (fd >= 0) {
		fstat(fd, &st);
		line("mkstemp.mode", "%o", st.st_mode & 0777);
		line("mkstemp.suffix", "%d", strcmp(t + strlen(t) - 6, "XXXXXX") != 0);
		line("mkstemp.write", "%d", write(fd, &c, 1));
		lseek(fd, 0, SEEK_SET);
		line("mkstemp.read", "%d %c", read(fd, &got, 1), got);
		close(fd);
		line("mkstemp.unlink", "%d", unlink(t));
		line("mkstemp.gone", "%d", access(t, F_OK));
	}
	d[0] = 0;
	if (mkdtemp(d) != NULL) {
		line("mkdtemp.ok", "1");
		line("mkdtemp.rmdir", "%d", rmdir(d));
	} else {
		line("mkdtemp.ok", "0");
	}
}

static void
probe_env(void)
{
	setenv("C105_A", "one", 1);
	setenv("C105_A", "two", 0);
	line_str("env.keep", getenv("C105_A"));
	setenv("C105_A", "two", 1);
	line_str("env.over", getenv("C105_A"));
	line("env.unset", "%d", unsetenv("C105_A"));
	line("env.gone", "%d", getenv("C105_A") == NULL);
	line("env.unset2", "%d", unsetenv("C105_A"));
	line("env.empty", "%d", setenv("C105_A", "", 1));
	line_str("env.emptyval", getenv("C105_A"));
	unsetenv("C105_A");
}

static void
probe_strings(void)
{
	char dst[16];
	char src[] = "abcdef";
	char tokbuf[] = "a,,b,c";
	char t2[] = "  aa  bb ";
	char *tok, *save;
	size_t n;
	int off;

	char *sp = tokbuf;

	memset(dst, 0, sizeof dst);
	n = (size_t)-1;
	if (memccpy(dst, src, 'd', 6) != NULL)
		n = (size_t)((char *)memccpy(dst, src, 'd', 6) - dst);
	line("memccpy.hit", "%d", (int)n);
	line_hex("memccpy.hit.bytes", dst, 5);
	line("memccpy.miss", "%d", memccpy(dst, src, 'z', 6) != NULL ? 1 : 0);
	line_str("strndup.2", strndup("hello", 2));
	line_str("strndup.10", strndup("hello", 10));
	line_str("strndup.0", strndup("hello", 0));
	off = 0; dst[0] = 0;
	for (tok = strsep(&sp, ","); tok; tok = strsep(&sp, ","))
		off += snprintf(dst + off, sizeof dst - (size_t)off, "[%s]", tok);
	line_str("strsep.tokens", dst);
	line("strlcpy.short", "%zu", strlcpy(dst, "hi", 8));
	line_str("strlcpy.short.v", dst);
	line("strlcpy.trunc", "%zu", strlcpy(dst, "1234567890", 8));
	line_str("strlcpy.trunc.v", dst);
	line("strlcpy.zero", "%zu", strlcpy(dst, "abc", 0));
	line_str("strlcpy.zero.v", dst);
	strcpy(dst, "abc");
	line("strlcat.fit", "%zu", strlcat(dst, "def", 8));
	line_str("strlcat.fit.v", dst);
	line("strlcat.trunc", "%zu", strlcat(dst, "ghi", 8));
	line_str("strlcat.trunc.v", dst);
	line("strnlen.3", "%zu", strnlen("hello", 3));
	line("strnlen.10", "%zu", strnlen("hi", 10));
	line("strnlen.0", "%zu", strnlen("hi", 0));
	stpcpy(dst, "xy");
	line("stpcpy", "%d", (int)(stpcpy(dst, "xy") - dst));
	line_str("stpcpy.v", dst);
	n = 4;
	line("stpncpy.ret", "%d", (int)(stpncpy(dst, "ab", n) - dst));
	line_hex("stpncpy.v", dst, 4);
	line("memmem.hit", "%d", (char *)memmem("abcabc", 6, "cab", 3) != NULL ? (int)((char *)memmem("abcabc", 6, "cab", 3) - "abcabc") : -1);
	line("memmem.miss", "%d", memmem("abcabc", 6, "zz", 2) != NULL ? 1 : 0);
	line("strcasestr.hit", "%d", strcasestr("AbCdEf", "cde") != NULL ? (int)(strcasestr("AbCdEf", "cde") - "AbCdEf") : -1);
	line("strcasestr.miss", "%d", strcasestr("AbCdEf", "xyz") != NULL ? 1 : 0);
	save = NULL;
	dst[0] = 0;
	off = 0;
	for (tok = strtok_r(t2, " ", &save); tok; tok = strtok_r(NULL, " ", &save))
		off += snprintf(dst + off, sizeof dst - (size_t)off, "<%s>", tok);
	line_str("strtok_r", dst);
	{
		static const int errs[] = { 0, EPERM, ENOENT, EINTR, EIO, EBADF, EAGAIN,
		    ENOMEM, EACCES, EEXIST, EINVAL, ERANGE, ENOTDIR, EISDIR,
		    EMFILE, ENOSPC, EPIPE, EDOM, EILSEQ, 4095 };
		char b[512];
		int i, o = 0;

		for (i = 0; i < (int)(sizeof errs / sizeof errs[0]); i++)
			o += snprintf(b + o, sizeof b - (size_t)o, "%d=%s;",
			    errs[i], strerror(errs[i]));
		line("strerror", "%s", b);
	}
	line_str("strsignal.segv", strsignal(SIGSEGV));
	line_str("strsignal.pipe", strsignal(SIGPIPE));
	line_str("strsignal.abrt", strsignal(SIGABRT));
	line_str("strsignal.kill", strsignal(SIGKILL));
	line_str("strsignal.unk", strsignal(99));
	{
		char mb[16];

		memset(mb, 0, sizeof mb);
		strmode(0100754, mb);
		line_str("strmode", mb);
		strmode(S_IFDIR | 0755, mb);
		line_str("strmode.dir", mb);
	}
	{
		char *end;
		long v;

		errno = EDOM;
		v = strtol("123", &end, 10);
		line("errno.preserved", "%ld errno=%d", v, errno);
	}
	{
		regex_t re;
		int rc = regcomp(&re, "[", 0);

		line("regex.badcomp", "%d", rc);
		line("regex.badexec", "%d", regexec(&re, "x", 0, NULL, 0));
		regfree(&re);
	}
}

static void
probe_assert(void)
{
	int fds[2];
	pid_t pid;
	char buf[512];
	ssize_t n;
	int st;
	size_t off = 0;

	if (pipe(fds) != 0) {
		line("assert.pipe", "0");
		return;
	}
	pid = fork();
	if (pid == 0) {
		struct rlimit rl = { 0, 0 };

		close(fds[0]);
		dup2(fds[1], 2);
		close(fds[1]);
		setrlimit(RLIMIT_CORE, &rl);
		assert(1 == 2);
		_exit(0);
	}
	close(fds[1]);
	while (off < sizeof buf - 1 && (n = read(fds[0], buf + off, sizeof buf - 1 - off)) > 0)
		off += (size_t)n;
	buf[off] = 0;
	close(fds[0]);
	waitpid(pid, &st, 0);
	while (off > 0 && (buf[off - 1] == '\n' || buf[off - 1] == '\r'))
		buf[--off] = 0;
	line("assert.status", "sig=%d", WIFSIGNALED(st) ? WTERMSIG(st) : -1);
	{
		char *fatal = strstr(buf, "\n[EDEN-FATAL]");

		if (fatal)
			*fatal = 0;
	}
	line_str("assert.msg", buf);
}

int
main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	umask(022);

	probe_strtod_one("plain", "3.25");
	probe_strtod_one("hex", "0x1.8p3");
	probe_strtod_one("hexneg", "-0x1.8p-2");
	probe_strtod_one("big", "1e9999");
	probe_strtod_one("tiny", "1e-9999");
	probe_strtod_one("neg", "-2.5e2");
	probe_strtod_one("trail", "  42abc");
	probe_strtod_one("partial", "1e");
	probe_strtod_one("dot", ".5");
	probe_strtod_one("inf", "infinity");
	probe_strtod_one("nan", "nan");
	probe_strtod_one("hexprefix", "0x");
	probe_strtod_one("empty", "");
	probe_strtod_one("space", "   ");
	probe_strtod_one("plusz", "+0");
	probe_strtof_one("big", "1e99");
	probe_strtof_one("plain", "0.1");
	probe_strtold_one("plain", "0.1");
	probe_strtold_one("big", "1e9999");

	probe_strtol_one("hex", "0x10", 0);
	probe_strtol_one("octal", "010", 0);
	probe_strtol_one("bin2", "1010", 2);
	probe_strtol_one("b36", "zz", 36);
	probe_strtol_one("neghex", "-0x10", 0);
	probe_strtol_one("max", "9223372036854775807", 10);
	probe_strtol_one("over", "9223372036854775808", 10);
	probe_strtol_one("under", "-9223372036854775809", 10);
	probe_strtol_one("min", "-9223372036854775808", 10);
	probe_strtol_one("plus77", "+77", 8);
	probe_strtol_one("space", "  -12x", 10);
	probe_strtol_one("empty", "", 10);
	probe_strtol_one("dash", "-", 10);
	probe_strtol_one("0b", "0b101", 0);
	probe_strtoul_one("neg", "-1", 10);
	probe_strtoul_one("over", "18446744073709551616", 10);
	probe_strtoul_one("max", "18446744073709551615", 10);
	probe_strtoll_one("over", "9223372036854775808", 10);
	probe_strtoull_one("neg", "-1", 10);
	probe_strtoull_one("max", "18446744073709551615", 10);
	line("atoi", "%d", atoi("  -123abc"));
	line("atol", "%ld", atol("456xyz"));
	line("atoll", "%lld", atoll("-789"));
	{
		div_t d = div(-7, 2);
		ldiv_t ld = ldiv(-7L, 2L);
		lldiv_t lld = lldiv(-7LL, 2LL);

		line("div", "%d %d", d.quot, d.rem);
		line("ldiv", "%ld %ld", ld.quot, ld.rem);
		line("lldiv", "%lld %lld", lld.quot, lld.rem);
	}

	probe_qsort();
	probe_realpath();
	probe_tempfiles();
	probe_env();
	probe_strings();
	probe_assert();
	return c105_finish(argc, argv, "C105");
}
