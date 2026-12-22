/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C142-fprobe: the compiler-inserted libsystem_c entry points that host
 * binaries import most - stack protector, FortifySource _chk family,
 * stdio globals (__sF/__std*p) and abort. Every call that can abort runs in
 * a forked child so one failure cannot hide the checks after it.
 */
#include "C142-probe.h"

#include <signal.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/wait.h>

extern FILE __sF[];
extern FILE *__stdinp, *__stdoutp, *__stderrp;
extern int __mb_cur_max;
extern void __stack_chk_fail(void);
extern long __stack_chk_guard[8];
extern int __sprintf_chk(char *, int, size_t, const char *, ...);
extern int __snprintf_chk(char *, size_t, int, size_t, const char *, ...);
extern int __vsprintf_chk(char *, int, size_t, const char *, va_list);
extern int __vsnprintf_chk(char *, size_t, int, size_t, const char *, va_list);
extern char *__strcpy_chk(char *, const char *, size_t);
extern char *__strcat_chk(char *, const char *, size_t);
extern char *__strncpy_chk(char *, const char *, size_t, size_t);
extern char *__strncat_chk(char *, const char *, size_t, size_t);
extern char *__stpcpy_chk(char *, const char *, size_t);
extern char *__stpncpy_chk(char *, const char *, size_t, size_t);
extern size_t __strlcpy_chk(char *, const char *, size_t, size_t);
extern size_t __strlcat_chk(char *, const char *, size_t, size_t);
extern void *__memcpy_chk(void *, const void *, size_t, size_t);
extern void *__memmove_chk(void *, const void *, size_t, size_t);
extern void *__memset_chk(void *, int, size_t, size_t);
extern void *__memccpy_chk(void *, const void *, int, size_t, size_t);

/* Fork, run fn with stdout+stderr on a pipe, and pin exit code/signal/output. */
static void
run_child(const char *tag, void (*fn)(void))
{
	int p[2];
	pid_t pid;
	char buf[512];
	ssize_t n, off = 0;
	int st;

	if (pipe(p) != 0) {
		line(tag, "pipe-fail errno=%d", errno);
		return;
	}
	pid = fork();
	if (pid == 0) {
		dup2(p[1], 1);
		dup2(p[1], 2);
		close(p[0]);
		close(p[1]);
		fn();
		fflush(NULL);
		_exit(0);
	}
	close(p[1]);
	while (off < (ssize_t)sizeof buf - 1 &&
	    (n = read(p[0], buf + off, sizeof buf - 1 - (size_t)off)) > 0)
		off += n;
	close(p[0]);
	buf[off] = 0;
	{
		/* Eden's intentional fatal-signal reporter appends an
		 * address-bearing [EDEN-FATAL] dump; the host has none.
		 * Documented divergence, not pinnable. Keep everything before it. */
		char *dump = strstr(buf, "[EDEN-FATAL]");

		if (dump)
			*dump = 0;
	}
	waitpid(pid, &st, 0);
	line(tag, "code=%d sig=%d out=%s",
	    WIFEXITED(st) ? WEXITSTATUS(st) : -1,
	    WIFSIGNALED(st) ? WTERMSIG(st) : 0, esc(buf));
}

static void
hexout(const char *label, const unsigned char *b, size_t n)
{
	size_t i;

	printf("%s=", label);
	for (i = 0; i < n; i++)
		printf("%02x", b[i]);
}

/* --- globals ------------------------------------------------------- */

static void
globals(void)
{
	line("glob.ptrs", "in=%d out=%d err=%d",
	    __stdinp == stdin, __stdoutp == stdout, __stderrp == stderr);
	line("glob.sF", "in=%d out=%d err=%d",
	    __stdinp == &__sF[0], __stdoutp == &__sF[1], __stderrp == &__sF[2]);
	line("glob.fileno", "%d,%d,%d",
	    fileno(__stdinp), fileno(__stdoutp), fileno(__stderrp));
	line("glob.mb_cur_max", "%d,%d", __mb_cur_max, MB_CUR_MAX);
	line("glob.guard_exported", "%d", __stack_chk_guard[0] != 0 ||
	    __stack_chk_guard[1] != 0 || __stack_chk_guard[7] != 0);
}

/* --- abort / stack protector --------------------------------------- */

static void
f_abort(void)
{
	abort();
}

static void
abort_handler(int s)
{
	(void)s;
	write(2, "H", 1);
}

static void
f_abort_handler(void)
{
	signal(SIGABRT, abort_handler);
	abort();
}

__attribute__((noinline)) static void
smash9(void)
{
	volatile char b[8];
	int i;

	for (i = 0; i < 9; i++)
		((volatile char *)b)[i] = 'A';
	(void)b[0];
}

static void
f_smash(void)
{
	smash9();
}

static void
f_stack_fail(void)
{
	__stack_chk_fail();
}

static void
f_Exit(void)
{
	printf("buffered");
	_Exit(42);
}

/* --- FortifySource ------------------------------------------------- */

static void
chk_sprintf_ok(void)
{
	char b[32];

	memset(b, 0xAA, sizeof b);
	printf("r=%d ", __sprintf_chk(b, 0, sizeof b, "%s-%d", "hi", 42));
	hexout("b", (unsigned char *)b, 8);
}

static void
chk_sprintf_exact(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	printf("r=%d ", __sprintf_chk(b, 0, sizeof b, "%s", "1234567"));
	hexout("b", (unsigned char *)b, sizeof b);
}

static void
chk_sprintf_over(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	__sprintf_chk(b, 0, sizeof b, "%s", "12345678");
	printf("no-abort");
}

static void
chk_sprintf_flag1(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	printf("r=%d ", __sprintf_chk(b, 1, sizeof b, "%d", 7));
	hexout("b", (unsigned char *)b, 4);
}

static void
chk_snprintf_ok(void)
{
	char b[16];

	memset(b, 0xAA, sizeof b);
	printf("r=%d ", __snprintf_chk(b, sizeof b, 0, sizeof b, "%s", "hello"));
	hexout("b", (unsigned char *)b, 8);
}

static void
chk_snprintf_trunc(void)
{
	char b[16];

	memset(b, 0xAA, sizeof b);
	printf("r=%d ", __snprintf_chk(b, 4, 0, sizeof b, "%s", "hello"));
	hexout("b", (unsigned char *)b, 6);
}

static void
chk_snprintf_zero(void)
{
	char b[16];

	memset(b, 0xAA, sizeof b);
	printf("r=%d ", __snprintf_chk(b, 0, 0, sizeof b, "%s", "hello"));
	hexout("b", (unsigned char *)b, 4);
}

static void
chk_snprintf_over(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	__snprintf_chk(b, sizeof b + 1, 0, sizeof b, "%s", "x");
	printf("no-abort");
}

static void
do_vsprintf(char *b, size_t dstlen, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	printf("r=%d ", __vsprintf_chk(b, 0, dstlen, fmt, ap));
	va_end(ap);
}

static void
chk_vsprintf_ok(void)
{
	char b[32];

	memset(b, 0xAA, sizeof b);
	do_vsprintf(b, sizeof b, "%03d", 42);
	hexout("b", (unsigned char *)b, 6);
}

static void
chk_vsprintf_over(void)
{
	char b[4];

	memset(b, 0xAA, sizeof b);
	do_vsprintf(b, sizeof b, "%s", "abcdef");
	printf("no-abort");
}

static void
do_vsnprintf(char *b, size_t maxlen, size_t dstlen, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	printf("r=%d ", __vsnprintf_chk(b, maxlen, 0, dstlen, fmt, ap));
	va_end(ap);
}

static void
chk_vsnprintf_ok(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	do_vsnprintf(b, 5, sizeof b, "%s", "hello");
	hexout("b", (unsigned char *)b, 6);
}

static void
chk_vsnprintf_over(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	do_vsnprintf(b, sizeof b + 1, sizeof b, "%s", "x");
	printf("no-abort");
}

static void
chk_strcpy_ok(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	printf("r=%ld ", (long)(__strcpy_chk(b, "abc", sizeof b) - b));
	hexout("b", (unsigned char *)b, 5);
}

static void
chk_strcpy_exact(void)
{
	char b[4];

	memset(b, 0xAA, sizeof b);
	printf("r=%ld ", (long)(__strcpy_chk(b, "abc", sizeof b) - b));
	hexout("b", (unsigned char *)b, sizeof b);
}

static void
chk_strcpy_over(void)
{
	char b[4];

	__strcpy_chk(b, "abc", sizeof b - 1);
	printf("no-abort");
}

static void
chk_strcat_ok(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	strcpy(b, "ab");
	printf("r=%ld ", (long)(__strcat_chk(b, "cde", sizeof b) - b));
	hexout("b", (unsigned char *)b, 7);
}

static void
chk_strcat_over(void)
{
	char b[5];

	strcpy(b, "ab");
	__strcat_chk(b, "cde", sizeof b);
	printf("no-abort");
}

static void
chk_strncpy_ok(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	printf("r=%ld ", (long)(__strncpy_chk(b, "abcdef", 4, sizeof b) - b));
	hexout("b", (unsigned char *)b, 7);
}

static void
chk_strncpy_exact(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	printf("r=%ld ", (long)(__strncpy_chk(b, "abc", 8, sizeof b) - b));
	hexout("b", (unsigned char *)b, sizeof b);
}

static void
chk_strncpy_over(void)
{
	char b[8];

	__strncpy_chk(b, "abcdef", 9, sizeof b);
	printf("no-abort");
}

static void
chk_strncat_ok(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	strcpy(b, "ab");
	printf("r=%ld ", (long)(__strncat_chk(b, "cdef", 3, sizeof b) - b));
	hexout("b", (unsigned char *)b, 7);
}

static void
chk_strncat_over(void)
{
	char b[5];

	strcpy(b, "ab");
	__strncat_chk(b, "cdef", 3, sizeof b);
	printf("no-abort");
}

static void
chk_stpcpy_ok(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	printf("r=%ld ", (long)(__stpcpy_chk(b, "abc", sizeof b) - b));
	hexout("b", (unsigned char *)b, 5);
}

static void
chk_stpcpy_over(void)
{
	char b[4];

	__stpcpy_chk(b, "abc", sizeof b - 1);
	printf("no-abort");
}

static void
chk_stpncpy_ok(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	printf("r=%ld ", (long)(__stpncpy_chk(b, "abcdef", 4, sizeof b) - b));
	hexout("b", (unsigned char *)b, 7);
}

static void
chk_stpncpy_over(void)
{
	char b[4];

	__stpncpy_chk(b, "abcdef", 5, sizeof b);
	printf("no-abort");
}

static void
chk_strlcpy_ok(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	printf("r=%zu ", __strlcpy_chk(b, "abcdef", 4, sizeof b));
	hexout("b", (unsigned char *)b, 6);
}

static void
chk_strlcpy_exact(void)
{
	char b[4];

	memset(b, 0xAA, sizeof b);
	printf("r=%zu ", __strlcpy_chk(b, "abc", sizeof b, sizeof b));
	hexout("b", (unsigned char *)b, sizeof b);
}

static void
chk_strlcpy_over(void)
{
	char b[4];

	__strlcpy_chk(b, "abc", sizeof b + 1, sizeof b);
	printf("no-abort");
}

static void
chk_strlcat_ok(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	strcpy(b, "ab");
	printf("r=%zu ", __strlcat_chk(b, "cdef", 6, sizeof b));
	hexout("b", (unsigned char *)b, 7);
}

static void
chk_strlcat_over(void)
{
	char b[4];

	strcpy(b, "ab");
	__strlcat_chk(b, "c", sizeof b + 1, sizeof b);
	printf("no-abort");
}

static void
chk_memcpy_ok(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	printf("r=%ld ", (long)((char *)__memcpy_chk(b, "abcd", 4, sizeof b) - b));
	hexout("b", (unsigned char *)b, 6);
}

static void
chk_memcpy_exact(void)
{
	char b[4];

	memset(b, 0xAA, sizeof b);
	__memcpy_chk(b, "abcd", 4, sizeof b);
	hexout("b", (unsigned char *)b, sizeof b);
}

static void
chk_memcpy_over(void)
{
	char b[4];

	__memcpy_chk(b, "abcde", 5, sizeof b);
	printf("no-abort");
}

static void
chk_memmove_ok(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	memcpy(b, "abcdef", 6);
	printf("r=%ld ", (long)((char *)__memmove_chk(b + 1, b, 4, sizeof b) - b));
	hexout("b", (unsigned char *)b, 8);
}

static void
chk_memmove_over(void)
{
	char b[4];

	__memmove_chk(b, "abcde", 5, sizeof b);
	printf("no-abort");
}

static void
chk_memset_ok(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	printf("r=%ld ", (long)((char *)__memset_chk(b, 'x', 4, sizeof b) - b));
	hexout("b", (unsigned char *)b, 6);
}

static void
chk_memset_over(void)
{
	char b[4];

	__memset_chk(b, 'x', 5, sizeof b);
	printf("no-abort");
}

static void
chk_memccpy_ok(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	printf("r=%ld ", (long)((char *)__memccpy_chk(b, "abczdef", 'z', 7, sizeof b) - b));
	hexout("b", (unsigned char *)b, 8);
}

static void
chk_memccpy_nohit(void)
{
	char b[8];

	memset(b, 0xAA, sizeof b);
	printf("null=%d ", __memccpy_chk(b, "abcdef", 'z', 4, sizeof b) == NULL);
	hexout("b", (unsigned char *)b, 6);
}

static void
chk_memccpy_over(void)
{
	char b[4];

	__memccpy_chk(b, "abcde", 'z', 5, sizeof b);
	printf("no-abort");
}

int
main(int argc, char **argv)
{
	globals();

	run_child("abort.plain", f_abort);
	run_child("abort.handler", f_abort_handler);
	run_child("stack.fail_sig", f_stack_fail);
	run_child("stack.smash_sig", f_smash);
	run_child("exit._Exit", f_Exit);

	run_child("chk.sprintf.ok", chk_sprintf_ok);
	run_child("chk.sprintf.exact", chk_sprintf_exact);
	run_child("chk.sprintf.flag1", chk_sprintf_flag1);
	run_child("chk.sprintf.over", chk_sprintf_over);
	run_child("chk.snprintf.ok", chk_snprintf_ok);
	run_child("chk.snprintf.trunc", chk_snprintf_trunc);
	run_child("chk.snprintf.zero", chk_snprintf_zero);
	run_child("chk.snprintf.over", chk_snprintf_over);
	run_child("chk.vsprintf.ok", chk_vsprintf_ok);
	run_child("chk.vsprintf.over", chk_vsprintf_over);
	run_child("chk.vsnprintf.ok", chk_vsnprintf_ok);
	run_child("chk.vsnprintf.over", chk_vsnprintf_over);
	run_child("chk.strcpy.ok", chk_strcpy_ok);
	run_child("chk.strcpy.exact", chk_strcpy_exact);
	run_child("chk.strcpy.over", chk_strcpy_over);
	run_child("chk.strcat.ok", chk_strcat_ok);
	run_child("chk.strcat.over", chk_strcat_over);
	run_child("chk.strncpy.ok", chk_strncpy_ok);
	run_child("chk.strncpy.exact", chk_strncpy_exact);
	run_child("chk.strncpy.over", chk_strncpy_over);
	run_child("chk.strncat.ok", chk_strncat_ok);
	run_child("chk.strncat.over", chk_strncat_over);
	run_child("chk.stpcpy.ok", chk_stpcpy_ok);
	run_child("chk.stpcpy.over", chk_stpcpy_over);
	run_child("chk.stpncpy.ok", chk_stpncpy_ok);
	run_child("chk.stpncpy.over", chk_stpncpy_over);
	run_child("chk.strlcpy.ok", chk_strlcpy_ok);
	run_child("chk.strlcpy.exact", chk_strlcpy_exact);
	run_child("chk.strlcpy.over", chk_strlcpy_over);
	run_child("chk.strlcat.ok", chk_strlcat_ok);
	run_child("chk.strlcat.over", chk_strlcat_over);
	run_child("chk.memcpy.ok", chk_memcpy_ok);
	run_child("chk.memcpy.exact", chk_memcpy_exact);
	run_child("chk.memcpy.over", chk_memcpy_over);
	run_child("chk.memmove.ok", chk_memmove_ok);
	run_child("chk.memmove.over", chk_memmove_over);
	run_child("chk.memset.ok", chk_memset_ok);
	run_child("chk.memset.over", chk_memset_over);
	run_child("chk.memccpy.ok", chk_memccpy_ok);
	run_child("chk.memccpy.nohit", chk_memccpy_nohit);
	run_child("chk.memccpy.over", chk_memccpy_over);

	return c142_finish(argc, argv, "C142-fprobe");
}
