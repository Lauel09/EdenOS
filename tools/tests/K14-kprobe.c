// SPDX-License-Identifier: MPL-2.0
#include <errno.h>
#include <mach-o/dyld.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static int fails;

static void ck(const char *name, int ok)
{
	printf("%s %s\n", ok ? "ok" : "FAIL", name);
	if (!ok)
		fails++;
}

static long sysctl_int(const char *name)
{
	int v = -1;
	size_t len = sizeof(v);
	if (sysctlbyname(name, &v, &len, NULL, 0) != 0)
		return -1;
	return v;
}

static int exec_errno(size_t arglen)
{
	char *buf = malloc(arglen + 1);
	char *argv[4];
	char *envp[1] = { NULL };
	int pfd[2];
	pid_t pid;
	int st;

	if (!buf)
		return -ENOMEM;
	memset(buf, 'a', arglen);
	buf[arglen] = 0;
	{
		static char self[1024];
		uint32_t sz = sizeof(self);
		if (_NSGetExecutablePath(self, &sz) != 0)
			return -ENOENT;
		argv[0] = self;
	}
	argv[1] = "--k14-exec-ok";
	argv[2] = buf;
	argv[3] = NULL;
	if (pipe(pfd) != 0) {
		free(buf);
		return -errno;
	}
	pid = fork();
	if (pid == 0) {
		int e;
		close(pfd[0]);
		execve(argv[0], argv, envp);
		e = errno;
		(void)!write(pfd[1], &e, sizeof(e));
		_exit(127);
	}
	close(pfd[1]);
	{
		int e = 0;
		ssize_t n = read(pfd[0], &e, sizeof(e));
		close(pfd[0]);
		free(buf);
		if (n == (ssize_t)sizeof(e)) {
			while (waitpid(pid, &st, 0) < 0 && errno == EINTR)
				;
			return e;
		}
	}
	while (waitpid(pid, &st, 0) < 0 && errno == EINTR)
		;
	if (WIFEXITED(st) && WEXITSTATUS(st) == 0)
		return 0;
	return -ECHILD;
}

int main(int argc, char **argv)
{
	if (argc > 1 && strcmp(argv[1], "--k14-exec-ok") == 0)
		return 0;
	long argmax_ctl = sysctl_int("kern.argmax");
	long perproc = sysctl_int("kern.maxfilesperproc");
	long maxfiles = sysctl_int("kern.maxfiles");
	long sysconf_argmax = sysconf(_SC_ARG_MAX);
	struct rlimit rl;
	int dt;
	int e300, e1100;

	printf("val.argmax_ctl %ld\n", argmax_ctl);
	printf("val.sysconf %ld\n", sysconf_argmax);
	printf("val.perproc %ld\n", perproc);
	printf("val.maxfiles %ld\n", maxfiles);
	ck("argmax.sysconf_eq_sysctl", sysconf_argmax == argmax_ctl && argmax_ctl > 0);
	ck("argmax.sysctl_eq_host", argmax_ctl == 1048576);
	e300 = exec_errno(300000);
	printf("val.exec300k_errno %d\n", e300);
	ck("exec.300k_ok", e300 == 0);
	e1100 = exec_errno(1100000);
	printf("val.exec1100k_errno %d\n", e1100);
	ck("exec.1100k_e2big", e1100 == E2BIG);

	if (getrlimit(RLIMIT_NOFILE, &rl) != 0) {
		ck("rlimit.get", 0);
		printf("K14-DONE fails=%d\n", fails);
		return fails != 0;
	}
	dt = getdtablesize();
	printf("val.dt_default %d cur %llu hard %llu\n", dt,
	    (unsigned long long)rl.rlim_cur, (unsigned long long)rl.rlim_max);
	ck("dt.default_eq_min_cur_perproc",
	    dt == (int)(rl.rlim_cur < (rlim_t)perproc ? rl.rlim_cur : (rlim_t)perproc));

	if (perproc > 0 && maxfiles > perproc) {
		struct rlimit want = rl;
		rlim_t target = (rlim_t)perproc + (rlim_t)(maxfiles - perproc) / 2;
		int rc;
		want.rlim_cur = target;
		if (geteuid() == 0 && want.rlim_max < target)
			want.rlim_max = target;
		rc = setrlimit(RLIMIT_NOFILE, &want);
		printf("val.setrlimit_mid rc %d errno %d target %llu uid %d\n", rc,
		    rc ? errno : 0, (unsigned long long)target, (int)geteuid());
		if (getrlimit(RLIMIT_NOFILE, &rl) == 0) {
			dt = getdtablesize();
			printf("val.dt_raised %d cur %llu\n", dt,
			    (unsigned long long)rl.rlim_cur);
			ck("dt.raised_eq_min_cur_perproc",
			    dt == (int)(rl.rlim_cur < (rlim_t)perproc ? rl.rlim_cur
			    : (rlim_t)perproc));
		} else {
			ck("dt.raised_eq_min_cur_perproc", 0);
		}
	}
	printf("K14-DONE fails=%d\n", fails);
	return fails != 0;
}
