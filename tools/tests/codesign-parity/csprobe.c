// SPDX-License-Identifier: MPL-2.0
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include <mach-o/dyld.h>

static char g_self[4096];
extern char **environ;

#define CS_OPS_STATUS 0
#define CS_OPS_CDHASH 5
#define CS_OPS_PIDOFFSET 6
#define CS_OPS_ENTITLEMENTS_BLOB 7
#define CS_OPS_BLOB 10
#define CS_OPS_IDENTITY 11
#define CS_OPS_TEAMID 14

__attribute__((noinline)) int c19_tamper_target(void)
{
	return 1234;
}

static int my_csops(pid_t pid, unsigned ops, void *addr, size_t size)
{
	return (int)syscall(SYS_csops, pid, ops, addr, size);
}

static int my_csops_tok(pid_t pid, unsigned ops, void *addr, size_t size, void *tok)
{
	return (int)syscall(SYS_csops_audittoken, pid, ops, addr, size, tok);
}

static void hexbytes(const uint8_t *p, size_t n, char *out)
{
	static const char h[] = "0123456789abcdef";
	size_t i;
	for (i = 0; i < n; i++) {
		out[2*i] = h[p[i] >> 4];
		out[2*i+1] = h[p[i] & 15];
	}
	out[2*n] = 0;
}

static void do_status(const char *tag, pid_t pid)
{
	uint32_t flags = 0xdeadbeef;
	errno = 0;
	int rc = my_csops(pid, CS_OPS_STATUS, &flags, sizeof(flags));
	printf("C19-%s-status: rc=%d errno=%d flags=0x%08x\n", tag, rc, errno, flags);
	fflush(stdout);
}

static void do_cdhash(const char *tag, pid_t pid)
{
	uint8_t buf[20];
	char hex[41];
	memset(buf, 0xa5, sizeof(buf));
	errno = 0;
	int rc = my_csops(pid, CS_OPS_CDHASH, buf, sizeof(buf));
	hexbytes(buf, sizeof(buf), hex);
	printf("C19-%s-cdhash: rc=%d errno=%d hash=%s\n", tag, rc, errno, hex);
	fflush(stdout);
}

static void do_cdhash_badsize(const char *tag, pid_t pid)
{
	uint8_t buf[20];
	memset(buf, 0xa5, sizeof(buf));
	errno = 0;
	int rc = my_csops(pid, CS_OPS_CDHASH, buf, 10);
	printf("C19-%s-cdhash10: rc=%d errno=%d\n", tag, rc, errno);
	fflush(stdout);
}

static void do_identity(const char *tag, pid_t pid, unsigned ops, const char *name)
{
	uint8_t buf[1024];
	memset(buf, 0, sizeof(buf));
	errno = 0;
	int rc = my_csops(pid, ops, buf, sizeof(buf));
	uint32_t len = ((uint32_t)buf[4] << 24) | ((uint32_t)buf[5] << 16) |
	    ((uint32_t)buf[6] << 8) | buf[7];
	printf("C19-%s-%s: rc=%d errno=%d len=0x%08x str=%s\n", tag, name, rc, errno,
	    len, rc == 0 && len > 8 && len <= sizeof(buf) ? (char *)(buf + 8) : "");
	fflush(stdout);
}

static void do_blob(const char *tag, pid_t pid, unsigned ops, const char *name)
{
	uint8_t *buf = malloc(65536);
	memset(buf, 0, 65536);
	errno = 0;
	int rc = my_csops(pid, ops, buf, 65536);
	uint32_t magic = ((uint32_t)buf[0] << 24) | ((uint32_t)buf[1] << 16) |
	    ((uint32_t)buf[2] << 8) | buf[3];
	uint32_t len = ((uint32_t)buf[4] << 24) | ((uint32_t)buf[5] << 16) |
	    ((uint32_t)buf[6] << 8) | buf[7];
	printf("C19-%s-%s: rc=%d errno=%d magic=0x%08x len=0x%08x\n", tag, name, rc, errno, magic, len);
	fflush(stdout);
	free(buf);
}

static void do_pidoffset(const char *tag, pid_t pid)
{
	int64_t off = -1;
	errno = 0;
	int rc = my_csops(pid, CS_OPS_PIDOFFSET, &off, sizeof(off));
	printf("C19-%s-pidoffset: rc=%d errno=%d off=%lld\n", tag, rc, errno, (long long)off);
	fflush(stdout);
}

static void do_all_csops(const char *tag, pid_t pid)
{
	do_status(tag, pid);
	do_cdhash(tag, pid);
	do_identity(tag, pid, CS_OPS_IDENTITY, "identity");
	do_identity(tag, pid, CS_OPS_TEAMID, "teamid");
	do_blob(tag, pid, CS_OPS_ENTITLEMENTS_BLOB, "entitlements");
	do_blob(tag, pid, CS_OPS_BLOB, "blob");
	do_pidoffset(tag, pid);
}

static void child_wait_mode(void)
{
	printf("C19-CHILD-ALIVE\n");
	fflush(stdout);
	char c;
	ssize_t r = read(STDIN_FILENO, &c, 1);
	(void)r;
	_exit(7);
}

static void child_quick_mode(void)
{
	int v = c19_tamper_target();
	printf("C19-CHILD-QUICK-OK ret=%d\n", v);
	fflush(stdout);
	_exit(42);
}

static const char *outcome_of(int status, char *buf, size_t n)
{
	if (WIFEXITED(status))
		snprintf(buf, n, "exited=%d", WEXITSTATUS(status));
	else if (WIFSIGNALED(status))
		snprintf(buf, n, "signaled=%d", WTERMSIG(status));
	else
		snprintf(buf, n, "status=0x%x", status);
	return buf;
}

static void run_exec_variant(const char *name, const char *path)
{
	int pfd[2];
	if (pipe(pfd) != 0) {
		printf("C19-exec-%s: pipe errno=%d\n", name, errno);
		return;
	}
	fcntl(pfd[1], F_SETFD, FD_CLOEXEC);
	pid_t pid = fork();
	if (pid == 0) {
		close(pfd[0]);
		char *args[] = { (char *)path, "--child-quick", NULL };
		execve(path, args, environ);
		int e = errno;
		(void)!write(pfd[1], &e, sizeof(e));
		_exit(127);
	}
	close(pfd[1]);
	int exec_errno = 0;
	ssize_t r = read(pfd[0], &exec_errno, sizeof(exec_errno));
	close(pfd[0]);
	int status = 0;
	waitpid(pid, &status, 0);
	char ob[64];
	printf("C19-exec-%s: %s exec_errno=%d\n", name, outcome_of(status, ob, sizeof(ob)),
	    r == (ssize_t)sizeof(exec_errno) ? exec_errno : 0);
	fflush(stdout);
}

static void run_mmap_variant(const char *name, const char *path)
{
	pid_t pid = fork();
	if (pid == 0) {
		int fd = open(path, O_RDONLY);
		if (fd < 0)
			_exit(90);
		struct stat st;
		if (fstat(fd, &st) != 0)
			_exit(91);
		void *m = mmap(NULL, (size_t)st.st_size, PROT_READ | PROT_EXEC, MAP_PRIVATE, fd, 0);
		if (m == MAP_FAILED) {
			printf("C19-mmap-%s: failed errno=%d\n", name, errno);
			fflush(stdout);
			_exit(92);
		}
		printf("C19-mmap-%s: ok\n", name);
		fflush(stdout);
		_exit(93);
	}
	int status = 0;
	waitpid(pid, &status, 0);
	char ob[64];
	printf("C19-mmapcall-%s: %s\n", name, outcome_of(status, ob, sizeof(ob)));
	fflush(stdout);
}

static void run_child_csops(void)
{
	int inpipe[2], outpipe[2];
	if (pipe(inpipe) != 0 || pipe(outpipe) != 0)
		return;
	pid_t pid = fork();
	if (pid == 0) {
		dup2(inpipe[0], STDIN_FILENO);
		dup2(outpipe[1], STDOUT_FILENO);
		close(inpipe[0]); close(inpipe[1]);
		close(outpipe[0]); close(outpipe[1]);
		execl(g_self, g_self, "--child-wait", (char *)NULL);
		_exit(99);
	}
	close(inpipe[0]);
	close(outpipe[1]);
	char line[128];
	ssize_t total = 0;
	while (total < (ssize_t)sizeof(line) - 1) {
		ssize_t r = read(outpipe[0], line + total, 1);
		if (r <= 0)
			break;
		total += r;
		if (line[total - 1] == '\n')
			break;
	}
	line[total] = 0;
	printf("C19-child-ready: %s", total ? line : "none\n");
	fflush(stdout);
	do_all_csops("child", pid);
	do_cdhash_badsize("child", pid);
	char c = 'G';
	(void)!write(inpipe[1], &c, 1);
	close(inpipe[1]);
	close(outpipe[0]);
	int status = 0;
	waitpid(pid, &status, 0);
	char ob[64];
	printf("C19-child-exit: %s\n", outcome_of(status, ob, sizeof(ob)));
	fflush(stdout);
}

int main(int argc, char **argv)
{
	uint32_t sz = sizeof(g_self);
	signal(SIGPIPE, SIG_IGN);
	if (_NSGetExecutablePath(g_self, &sz) != 0)
		snprintf(g_self, sizeof(g_self), "%s", argv[0]);
	if (argc > 1 && strcmp(argv[1], "--child-wait") == 0)
		child_wait_mode();
	if (argc > 1 && strcmp(argv[1], "--child-quick") == 0)
		child_quick_mode();

	printf("C19-self-begin\n");
	fflush(stdout);
	do_all_csops("self", 0);
	do_cdhash_badsize("self", 0);

	uint32_t flags = 0;
	errno = 0;
	int rc = my_csops(999999, CS_OPS_STATUS, &flags, sizeof(flags));
	printf("C19-nosuch-status: rc=%d errno=%d\n", rc, errno);
	fflush(stdout);

	uint32_t tok[8];
	memset(tok, 0, sizeof(tok));
	tok[5] = (uint32_t)getpid();
	tok[7] = 0;
	flags = 0;
	errno = 0;
	rc = my_csops_tok(0, CS_OPS_STATUS, &flags, sizeof(flags), tok);
	printf("C19-audittoken-badver: rc=%d errno=%d flags=0x%08x\n", rc, errno, flags);
	fflush(stdout);

	errno = 0;
	rc = my_csops_tok(0, CS_OPS_STATUS, &flags, sizeof(flags), NULL);
	printf("C19-audittoken-null: rc=%d errno=%d\n", rc, errno);
	fflush(stdout);

	run_child_csops();

	if (argc > 1)
		run_exec_variant("signed", argv[1]);
	if (argc > 2)
		run_exec_variant("adhoc", argv[2]);
	if (argc > 3)
		run_exec_variant("tampered", argv[3]);
	if (argc > 4)
		run_exec_variant("unsigned", argv[4]);
	if (argc > 5)
		run_exec_variant("brokensig", argv[5]);
	if (argc > 3)
		run_mmap_variant("tampered", argv[3]);
	if (argc > 4)
		run_mmap_variant("unsigned", argv[4]);
	if (argc > 5)
		run_mmap_variant("brokensig", argv[5]);

	printf("C19-self-end\n");
	fflush(stdout);
	return 0;
}
