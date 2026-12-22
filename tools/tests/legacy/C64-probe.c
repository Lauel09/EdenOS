// SPDX-License-Identifier: MPL-2.0
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static void *gsym(const char *n) { return dlsym(RTLD_DEFAULT, n); }
static int present(const char *n) { return gsym(n) != NULL ? 1 : 0; }

typedef void encfn(void *, const char *, char **);

static void enc16(const char *s) {
	uint16_t out = 0xffff;
	char *sp = NULL;
	encfn *f = (encfn *)gsym("strtoencf16");
	f(&out, s, &sp);
	printf("e16 [%s] %04x spoff=%ld\n", s, out, sp ? (long)(sp - s) : -1L);
}
static void enc32(const char *s) {
	uint32_t out = 0xffffffffu;
	char *sp = NULL;
	encfn *f = (encfn *)gsym("strtoencf32");
	f(&out, s, &sp);
	printf("e32 [%s] %08x spoff=%ld\n", s, out, sp ? (long)(sp - s) : -1L);
}
static void enc64(const char *s) {
	uint64_t out = 0xffffffffffffffffULL;
	char *sp = NULL;
	encfn *f = (encfn *)gsym("strtoencf64");
	f(&out, s, &sp);
	printf("e64 [%s] %016llx spoff=%ld\n", s, (unsigned long long)out,
	    sp ? (long)(sp - s) : -1L);
}
static void enc64x(const char *s) {
	uint64_t out[2] = { 0xffffffffffffffffULL, 9 };
	char *sp = NULL;
	encfn *f = (encfn *)gsym("strtoencf64x");
	f(out, s, &sp);
	printf("e64x [%s] %016llx hi=%llx spoff=%ld\n", s,
	    (unsigned long long)out[0], (unsigned long long)out[1],
	    sp ? (long)(sp - s) : -1L);
}

int main(void) {
	setvbuf(stdout, NULL, _IONBF, 0);
	printf("sym_xlocale_C_collate=%d\n", present("__xlocale_C_collate"));
	printf("sym_collate_lookup=%d\n", present("_collate_lookup"));
	printf("sym_os_debug_log_error_offset=%d\n",
	    present("_os_debug_log_error_offset"));
	printf("sym_subsystem_init=%d\n", present("_subsystem_init"));
	printf("sym_libc_set_introspection_hooks=%d\n",
	    present("libc_set_introspection_hooks"));
	printf("sym_open_with_subsystem=%d\n", present("open_with_subsystem"));
	printf("sym_stat_with_subsystem=%d\n", present("stat_with_subsystem"));
	printf("sym_strtoencf16=%d\n", present("strtoencf16"));
	printf("sym_strtoencf32=%d\n", present("strtoencf32"));
	printf("sym_strtoencf64=%d\n", present("strtoencf64"));
	printf("sym_strtoencf64x=%d\n", present("strtoencf64x"));

	{
		unsigned char *p = (unsigned char *)gsym("__xlocale_C_collate");
		printf("x_refcount=%d\n", p ? *(int *)p : -1);
		printf("x_freeextra_null=%d\n", p && *(void **)(p + 8) == NULL);
		printf("x_encoding=%.31s\n", p ? (char *)p + 16 : "?");
	}
	{
		/* Host: hooks install before any _subsystem_init faults. */
		pid_t pid = fork();
		if (pid == 0) {
			void (*f)(void *) =
			    (void (*)(void *))gsym("libc_set_introspection_hooks");
			f(NULL);
			_exit(42);
		}
		int st = 0;
		waitpid(pid, &st, 0);
		/* Host dies by signal; guest EDEN-FATAL handler exits
		 * instead (C59 normalization): either death counts. */
		printf("intro_preinit_died=%d\n",
		    (WIFSIGNALED(st) ||
		    (WIFEXITED(st) && WEXITSTATUS(st) != 42)) ? 1 : 0);
	}
	{
		long (*f)(void *) = (long (*)(void *))gsym("_subsystem_init");
		static unsigned long zeroed[8];
		static unsigned long named[8];
		const char *subname = "mysubsystem";
		named[0] = (unsigned long)subname;
		printf("sub_null=%ld\n", f(NULL));
		printf("sub_zero=%ld\n", f(zeroed));
		printf("sub_name=%ld\n", f(named));
		printf("sub_name_kept=%d\n", named[0] == (unsigned long)subname);
	}
	{
		typedef int (*openfn)(const char *, int, int, void *);
		typedef int (*statfn)(const char *, struct stat *, void *);
		openfn of = (openfn)gsym("open_with_subsystem");
		statfn sf = (statfn)gsym("stat_with_subsystem");
		const char *path = "/tmp/c64-probe-file";
		const char *newpath = "/tmp/c64-probe-newfile";
		struct stat st;
		char buf[16] = { 0 };
		ssize_t n;
		int fd;

		unlink(path);
		unlink(newpath);
		fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (fd >= 0) {
			(void)write(fd, "hello", 5);
			close(fd);
		}
		memset(&st, 0, sizeof st);
		printf("stat_tfile_r=%d\n", sf(path, &st, NULL));
		printf("stat_tfile_size=%lld\n", (long long)st.st_size);
		printf("stat_tfile_mode=%03o\n", st.st_mode & 0777);
		printf("stat_tfile_isreg=%d\n", S_ISREG(st.st_mode) ? 1 : 0);
		fd = of(path, O_RDONLY, 0, (void *)"ignored-subsystem");
		n = fd >= 0 ? read(fd, buf, sizeof buf - 1) : -1;
		printf("open_read=%zd content=%s\n", n, buf);
		if (fd >= 0)
			close(fd);
		fd = of(path, O_WRONLY, 0, NULL);
		printf("open_wronly_ok=%d\n", fd >= 0);
		if (fd >= 0)
			close(fd);
		errno = 0;
		fd = of(newpath, O_WRONLY | O_CREAT | O_TRUNC, 0600, NULL);
		printf("open_creat=%d errno=%d\n", fd, errno);
		printf("open_creat_absent=%d\n", access(newpath, F_OK) != 0);
		errno = 0;
		fd = of("/tmp/c64-probe-missing-xyz", O_RDONLY, 0, NULL);
		printf("open_missing=%d errno=%d\n", fd, errno);
		errno = 0;
		printf("stat_missing_r=%d errno=%d\n",
		    sf("/tmp/c64-probe-missing-xyz", &st, NULL), errno);
		unlink(path);
		unlink(newpath);
	}
	{
		void (*f)(const unsigned char *, int *, int *, int *) =
		    (void (*)(const unsigned char *, int *, int *, int *))
		    gsym("__collate_lookup");
		int len = -9, prim = -9, sec = -9;
		f((const unsigned char *)"a", &len, &prim, &sec);
		printf("collate3_a len=%d prim=%d sec=%d\n", len, prim, sec);
	}
	enc16("1.5"); enc16("2.5"); enc16("1e10"); enc16("1e-6");
	enc16("-0"); enc16("nan"); enc16("65504"); enc16("65520");
	enc16("abc"); enc16("");
	enc32("1.5"); enc32("1e40"); enc32("abc"); enc32("-0");
	enc64("1.5"); enc64("  -2.5e2xyz"); enc64("inf"); enc64("nan(123)");
	enc64("0x1p4"); enc64("abc");
	enc64("nan(0x10)"); enc64("nan(0X1f)"); enc64("nan(1a)");
	enc32("nan(123)"); enc32("nan(0x10)");
	{
		uint64_t out = 0;
		encfn *f = (encfn *)gsym("strtoencf64");
		f(&out, "1.5", NULL);
		printf("e64nullsp %016llx\n", (unsigned long long)out);
	}
	enc64x("0.1"); enc64x("1e5000"); enc64x("1.5");
	printf("C64-DONE\n");
	return 0;
}
