/* SPDX-License-Identifier: MPL-2.0 */
#define _DARWIN_C_SOURCE 1
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __BLOCKS__
#include <Block.h>
#endif
#include "C118-probe.h"

extern unsigned long long _rand48_seed, _rand48_mult, _rand48_add;

static void
vw_(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vwarn(fmt, ap);
	va_end(ap);
}

static void
handler_exit(int eval)
{
	char buf[64];
	int n = snprintf(buf, sizeof(buf), "handler=%d\n", eval);
	(void)!write(3, buf, (size_t)n);
	_exit(42);
}

static int
read_file_lines(const char *path, const char *prefix)
{
	FILE *f = fopen(path, "r");
	char buf[512];
	int i = 0;

	if (!f)
		return -1;
	while (fgets(buf, sizeof(buf), f)) {
		char nm[160];
		buf[strcspn(buf, "\r\n")] = 0;
		snprintf(nm, sizeof(nm), "%s.%d", prefix, i++);
		line_str(nm, buf);
	}
	fclose(f);
	return i;
}

static void
tmp_path(char *dst, size_t n, const char *tag)
{
	snprintf(dst, n, "/tmp/c118-%s-%ld.txt", tag, (long)getpid());
}

int
main(int argc, char **argv)
{
	char path[128], path2[128], path3[128];
	int r, st;
	pid_t pid;

	/* rand48 data symbols + seeded sequences (read init first) */
	line("rand48.init", "%llx/%llx/%llx", _rand48_seed, _rand48_mult,
	    _rand48_add);
	srand48(1);
	line("rand48.srand1_vars", "%llx/%llx/%llx", _rand48_seed,
	    _rand48_mult, _rand48_add);
	line("rand48.srand1_lrand", "%ld", lrand48());
	line("rand48.srand1_seed_after", "%llx", _rand48_seed);
	_rand48_seed = 0x1234;
	_rand48_mult = 0x5deece66dULL;
	_rand48_add = 0xb;
	line("rand48.assign_lrand", "%ld", lrand48());
	line("rand48.assign_seed_after", "%llx", _rand48_seed);
	srand48(0x12345678UL);
	line("rand48.s78_lrand1", "%ld", lrand48());
	line("rand48.s78_lrand2", "%ld", lrand48());
	line("rand48.s78_drand", "%a", drand48());

	/* vwarn direct: stderr redirected to a file in-process */
	tmp_path(path, sizeof(path), "vwarn");
	{
		int saved = dup(2);
		int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		FILE *tf = fdopen(fd, "w");
		if (tf && saved >= 0) {
			dup2(fd, 2);
			errno = ESRCH;
			vw_("direct %s", "y");
			fflush(stderr);
			dup2(saved, 2);
		}
		if (tf)
			fclose(tf);
		if (saved >= 0)
			close(saved);
	}
	line("vwarn.lines", "%d", read_file_lines(path, "vwarn.line"));
	unlink(path);

	/* err_set_file + vwarn/errx in a child (default exit handler) */
	tmp_path(path, sizeof(path), "errfile");
	pid = fork();
	if (pid == 0) {
		int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		FILE *tf = fdopen(fd, "w");
		err_set_file(tf);
		errno = ENOENT;
		vw_("warn %d", 7);
		errx(3, "fatal %s", "x");
		_exit(99);
	}
	waitpid(pid, &st, 0);
	line("errfile.child_exit",
	    "%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	line("errfile.lines", "%d", read_file_lines(path, "errfile.line"));
	unlink(path);

	/* err_set_exit custom handler in a child */
	tmp_path(path2, sizeof(path2), "errhandler");
	pid = fork();
	if (pid == 0) {
		int fd = open(path2, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		dup2(fd, 3);
		err_set_exit(handler_exit);
		errx(5, "boom");
		_exit(88);
	}
	waitpid(pid, &st, 0);
	line("errhandler.child_exit",
	    "%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	line("errhandler.lines", "%d",
	    read_file_lines(path2, "errhandler.line"));
	unlink(path2);

	/* err_set_exit_b block handler in a child */
	tmp_path(path3, sizeof(path3), "errb");
	pid = fork();
	if (pid == 0) {
		int fd = open(path3, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		dup2(fd, 3);
		err_set_exit_b(^void(int e) {
			char buf[32];
			int n = snprintf(buf, sizeof(buf), "bhandler=%d\n", e);
			(void)!write(3, buf, (size_t)n);
			_exit(17);
		});
		errx(4, "x");
		_exit(88);
	}
	waitpid(pid, &st, 0);
	line("errb.child_exit", "%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	line("errb.lines", "%d", read_file_lines(path3, "errb.line"));
	unlink(path3);

	/* err_set_exit(NULL) restores the default exit handler */
	tmp_path(path, sizeof(path), "errreset");
	pid = fork();
	if (pid == 0) {
		int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		FILE *tf = fdopen(fd, "w");
		err_set_file(tf);
		err_set_exit_b(^void(int e) { _exit(55); });
		err_set_exit(NULL);
		errx(3, "resetmsg");
		_exit(88);
	}
	waitpid(pid, &st, 0);
	line("errreset.child_exit",
	    "%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	line("errreset.lines", "%d", read_file_lines(path, "errreset.line"));
	unlink(path);

	/* atexit_b block runs at exit() in a child */
	tmp_path(path2, sizeof(path2), "atexitb");
	pid = fork();
	if (pid == 0) {
		int fd = open(path2, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		dup2(fd, 3);
		r = atexit_b(^void(void) {
			(void)!write(3, "b-run\n", 6);
		});
		(void)!write(3, (r == 0) ? "reg-ok\n" : "reg-bad\n", 7);
		exit(9);
	}
	waitpid(pid, &st, 0);
	line("atexitb.child_exit",
	    "%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	line("atexitb.lines", "%d", read_file_lines(path2, "atexitb.line"));
	unlink(path2);

	/* block-comparator sorts/search */
	{
		int arr[] = { 5, 2, 9, 1, 5 };
		int *hit = bsearch_b(&arr[2], arr, 5, sizeof(int),
		    ^int(const void *a, const void *b) {
			return *(const int *)a - *(const int *)b;
		    });
		int missv = 7;
		int *miss = bsearch_b(&missv, arr, 5, sizeof(int),
		    ^int(const void *a, const void *b) {
			return *(const int *)a - *(const int *)b;
		    });
		line("bsearch_b.hit_off", "%ld",
		    hit ? (long)(hit - arr) : -1L);
		line("bsearch_b.miss_null", "%d", miss == NULL);
	}
	{
		int a1[] = { 5, 2, 9, 1 };
		int a2[] = { 5, 2, 9, 1 };
		int a3[] = { 5, 2, 9, 1 };
		r = heapsort_b(a1, 4, sizeof(int),
		    ^int(const void *a, const void *b) {
			return *(const int *)a - *(const int *)b;
		    });
		line("heapsort_b", "%d/%d/%d/%d/%d", r, a1[0], a1[1], a1[2],
		    a1[3]);
		r = mergesort_b(a2, 4, sizeof(int),
		    ^int(const void *a, const void *b) {
			return *(const int *)a - *(const int *)b;
		    });
		line("mergesort_b", "%d/%d/%d/%d/%d", r, a2[0], a2[1], a2[2],
		    a2[3]);
		psort_b(a3, 4, sizeof(int),
		    ^int(const void *a, const void *b) {
			return *(const int *)a - *(const int *)b;
		    });
		line("psort_b", "%d/%d/%d/%d", a3[0], a3[1], a3[2], a3[3]);
	}
	{
		struct kv { int k, s; } kv[] = { {2,0}, {1,1}, {2,2}, {1,3} };
		r = mergesort_b(kv, 4, sizeof(kv[0]),
		    ^int(const void *a, const void *b) {
			return ((const struct kv *)a)->k -
			    ((const struct kv *)b)->k;
		    });
		line("mergesort_b.stable", "%d/%d/%d/%d/%d/%d", r,
		    kv[0].k, kv[0].s, kv[1].k, kv[1].s, kv[2].k);
		line("mergesort_b.stable2", "%d/%d", kv[2].s, kv[3].s);
	}

	/* ctermid_r / devname_r shapes */
	{
		char buf[64];
		char *p = ctermid_r(buf);
		line_str("ctermid_r.buf", p);
		p = ctermid_r(NULL);
		line("ctermid_r.null.nonnull", "%d", p != NULL);
		line_str("ctermid_r.null.str", p ? p : "(null)");
	}
	{
		char buf[64];
		char *p = devname_r(0, S_IFCHR, buf, sizeof(buf));
		line_str("devname_r.console_chr", p);
		p = devname_r(0, S_IFDIR, buf, sizeof(buf));
		line_str("devname_r.console_dir", p);
	}

	return c118_finish(argc, argv, "C118MP");
}
