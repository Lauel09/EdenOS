/*
 * C4-parity.c — CANON Phase 1 host/guest differential probe (<2s, no network).
 * Exact-identity sysctls must match host byte-for-byte; machine-variant
 * sysctls are also printed raw and classified by the tester (see
 * Docs/compat/C4.md). Fixed strings only; no argv/env dependence except the
 * optional working directory and the posix_spawn self-child mode.
 */
#include <copyfile.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <pwd.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/attr.h>
#include <sys/clonefile.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__has_include)
#if __has_include(<libproc.h>)
#include <libproc.h>
#define C4_HAVE_LIBPROC 1
#endif
#endif
#ifndef C4_HAVE_LIBPROC
int proc_pidpath(int pid, void *buf, uint32_t bufsize);
#endif

extern char **environ;

static void
sysctl_str(const char *name)
{
	char buf[1024];
	size_t len = sizeof(buf);

	memset(buf, 0, sizeof(buf));
	errno = 0;
	if (sysctlbyname(name, buf, &len, NULL, 0) == 0) {
		printf("C4 sysctl %s rc=0 len=%zu value=%s\n", name, len, buf);
	} else {
		printf("C4 sysctl %s rc=-1 errno=%d\n", name, errno);
	}
}

static void
sysctl_num(const char *name)
{
	uint64_t v64 = 0;
	size_t len = sizeof(v64);

	errno = 0;
	if (sysctlbyname(name, &v64, &len, NULL, 0) == 0) {
		printf("C4 sysctl %s rc=0 len=%zu value=%llu\n", name, len,
		    (unsigned long long)v64);
		return;
	}
	int e64 = errno;
	uint32_t v32 = 0;
	size_t len32 = sizeof(v32);

	errno = 0;
	if (sysctlbyname(name, &v32, &len32, NULL, 0) == 0) {
		printf("C4 sysctl %s rc=0 len=%zu value=%u\n", name, len32, v32);
		return;
	}
	printf("C4 sysctl %s rc=-1 errno64=%d errno32=%d\n", name, e64, errno);
}

static const char *
base_of(const char *p)
{
	const char *s = strrchr(p, '/');
	return s ? s + 1 : p;
}

static int
read_all(const char *path, char *buf, size_t cap)
{
	int fd = open(path, O_RDONLY);
	int n;

	if (fd < 0)
		return -1;
	memset(buf, 0, cap);
	n = (int)read(fd, buf, cap - 1);
	close(fd);
	return n;
}

static void
check_gai(const char *label, const char *node, const char *svc, int family,
    int flags)
{
	struct addrinfo hints, *res = NULL;
	int rc, has4 = 0, has6 = 0, count = 0;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = family;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_flags = flags;
	errno = 0;
	rc = getaddrinfo(node, svc, &hints, &res);
	for (struct addrinfo *a = res; a; a = a->ai_next) {
		count++;
		if (a->ai_family == AF_INET)
			has4 = 1;
		if (a->ai_family == AF_INET6)
			has6 = 1;
	}
	printf("C4 getaddrinfo %s rc=%d count=%d has4=%d has6=%d\n", label, rc,
	    count, has4, has6);
	if (res)
		freeaddrinfo(res);
}

int
main(int argc, char **argv)
{
	const char *dir = argc > 1 && argv[1][0] != '-' ? argv[1] : "/tmp";
	char src[512], clone_dst[512], copy_dst[512], buf[1024], buf2[1024];
	struct stat st;
	int fd, rc;

	if (argc > 1 && strcmp(argv[1], "--c4child") == 0)
		return argc == 2 ? 7 : 9;
	if (argc > 1 && strcmp(argv[1], "--c4sigchild") == 0) {
		struct sigaction sa;

		memset(&sa, 0, sizeof(sa));
		sigaction(SIGUSR1, NULL, &sa);
		return sa.sa_handler == SIG_IGN ? 12 : 11;
	}

	printf("C4PARITY-BEGIN\n");

	/* identity sysctls (exact host match expected; see C4.md) */
	sysctl_str("kern.ostype");
	sysctl_str("kern.osrelease");
	sysctl_str("kern.osversion");
	sysctl_str("kern.osproductversion");
	sysctl_num("hw.optional.arm64");
	sysctl_num("hw.pagesize");
	sysctl_str("hw.machine");
	sysctl_str("hw.model");

	/* neighbours (machine-variant values printed raw for classification) */
	sysctl_num("hw.pagesize32");
	sysctl_num("hw.ncpu");
	sysctl_num("hw.physicalcpu");
	sysctl_num("hw.logicalcpu");
	sysctl_num("hw.memsize");
	sysctl_num("kern.osrevision");
	sysctl_str("machdep.cpu.brand_string");
	sysctl_str("kern.version");
	sysctl_str("kern.hostname");
	sysctl_num("hw.optional.arm64e");
	sysctl_str("hw.machine_arch");

	printf("C4 pagesize getpagesize=%d sysconf=%ld\n", getpagesize(),
	    sysconf(_SC_PAGESIZE));

	{
		struct utsname un;

		memset(&un, 0, sizeof(un));
		errno = 0;
		rc = uname(&un);
		printf("C4 uname rc=%d errno=%d sysname=%s release=%s version=%s "
		    "machine=%s nodename_nonempty=%d\n",
		    rc, errno, rc == 0 ? un.sysname : "-", rc == 0 ? un.release : "-",
		    rc == 0 ? un.version : "-", rc == 0 ? un.machine : "-",
		    rc == 0 && un.nodename[0] != '\0' ? 1 : 0);
	}

	snprintf(src, sizeof(src), "%s/c4src.txt", dir);
	snprintf(clone_dst, sizeof(clone_dst), "%s/c4clone.txt", dir);
	snprintf(copy_dst, sizeof(copy_dst), "%s/c4copy.txt", dir);
	unlink(clone_dst);
	unlink(copy_dst);
	fd = open(src, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		printf("C4 create rc=-1 errno=%d\n", errno);
		printf("C4PARITY-END\n");
		return 1;
	}
	(void)!write(fd, "hello-c4\n", 9);
	close(fd);

	errno = 0;
	rc = clonefile(src, clone_dst, 0);
	printf("C4 clonefile rc=%d errno=%d\n", rc, errno);
	if (rc == 0) {
		int n = read_all(clone_dst, buf, sizeof(buf));
		printf("C4 clonefile-content len=%d match=%d\n", n,
		    n == 9 && strcmp(buf, "hello-c4\n") == 0 ? 1 : 0);
	}

	{
		copyfile_state_t stt = copyfile_state_alloc();
		uint32_t flags = COPYFILE_DATA;
		errno = 0;
		rc = copyfile(src, copy_dst, stt, flags);
		printf("C4 copyfile rc=%d errno=%d\n", rc, errno);
		if (stt)
			copyfile_state_free(stt);
		if (rc == 0) {
			int n = read_all(copy_dst, buf, sizeof(buf));
			printf("C4 copyfile-content len=%d match=%d\n", n,
			    n == 9 && strcmp(buf, "hello-c4\n") == 0 ? 1 : 0);
		}
	}

	{
		struct attrlist al;
		char bulkdir[512];
		int dfd;

		snprintf(bulkdir, sizeof(bulkdir), "%s/c4bulk", dir);
		mkdir(bulkdir, 0755);
		for (int i = 0; i < 3; i++) {
			char f[128];
			int ffd;

			snprintf(f, sizeof(f), "%s/f%d", bulkdir, i);
			ffd = open(f, O_WRONLY | O_CREAT | O_TRUNC, 0644);
			if (ffd >= 0)
				close(ffd);
		}
		dfd = open(bulkdir, O_RDONLY);

		memset(&al, 0, sizeof(al));
		al.bitmapcount = ATTR_BIT_MAP_COUNT;
		al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME |
		    ATTR_CMN_OBJTYPE;
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = dfd >= 0 ? getattrlistbulk(dfd, &al, buf, sizeof(buf), 0) : -1;
		printf("C4 getattrlistbulk rc=%d errno=%d\n", rc, errno);
		if (dfd >= 0)
			close(dfd);
	}

	fd = open(src, O_RDONLY);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = fd >= 0 ? fcntl(fd, F_GETPATH, buf) : -1;
	printf("C4 F_GETPATH rc=%d errno=%d basename=%s\n", rc, errno,
	    rc == 0 ? base_of(buf) : "-");
	if (fd >= 0)
		close(fd);

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(getpid(), buf, sizeof(buf));
	printf("C4 proc_pidpath rc=%d errno=%d basename=%s\n", rc, errno,
	    rc > 0 ? base_of(buf) : "-");

	/* posix_spawn: self-child, exits 7 */
	{
		posix_spawnattr_t attr;
		pid_t pid = 0;
		int status = 0;
		char *child_argv[] = { argv[0], "--c4child", NULL };
		char *child_env[] = { "C4CHILD=1", NULL };
		char selfpath[1024];

		memset(selfpath, 0, sizeof(selfpath));
		if (proc_pidpath(getpid(), selfpath, sizeof(selfpath)) <= 0)
			snprintf(selfpath, sizeof(selfpath), "%s", argv[0]);

		memset(&attr, 0, sizeof(attr));
		rc = posix_spawnattr_init(&attr);
		printf("C4 spawnattr-init rc=%d\n", rc);
		if (rc == 0) {
			short flags = 0;

			rc = posix_spawnattr_setflags(&attr,
			    POSIX_SPAWN_SETSIGDEF);
			printf("C4 spawnattr-setflags rc=%d\n", rc);
			rc = posix_spawnattr_getflags(&attr, &flags);
			printf("C4 spawnattr-getflags rc=%d flags=%d\n", rc,
			    (int)flags);
		}
		fflush(stdout);
		errno = 0;
		rc = posix_spawn(&pid, selfpath, NULL, &attr, child_argv,
		    child_env);
		printf("C4 posix_spawn rc=%d errno=%d pid_nonzero=%d\n", rc, errno,
		    pid != 0 ? 1 : 0);
		if (rc == 0 && waitpid(pid, &status, 0) == pid) {
			printf("C4 spawn-wait exited=%d status=%d signaled=%d\n",
			    WIFEXITED(status) ? 1 : 0,
			    WIFEXITED(status) ? WEXITSTATUS(status) : -1,
			    WIFSIGNALED(status) ? WTERMSIG(status) : 0);
		} else {
			printf("C4 spawn-wait rc-wait-failed\n");
		}
		posix_spawnattr_destroy(&attr);

		errno = 0;
		rc = posix_spawn(&pid, "/nonexistent/c4-no-such-bin", NULL, NULL,
		    child_argv, child_env);
		printf("C4 posix_spawn-missing rc=%d errno=%d\n", rc, errno);
	}

	/* POSIX_SPAWN_SETSIGDEF must reset SIGUSR1 to SIG_DFL in the child. */
	{
		posix_spawnattr_t attr;
		sigset_t defs;
		pid_t pid = 0;
		int status = 0;
		char *child_argv[] = { argv[0], "--c4sigchild", NULL };
		char selfpath[1024];

		memset(selfpath, 0, sizeof(selfpath));
		if (proc_pidpath(getpid(), selfpath, sizeof(selfpath)) <= 0)
			snprintf(selfpath, sizeof(selfpath), "%s", argv[0]);
		signal(SIGUSR1, SIG_IGN);
		sigemptyset(&defs);
		sigaddset(&defs, SIGUSR1);
		posix_spawnattr_init(&attr);
		posix_spawnattr_setsigdefault(&attr, &defs);
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGDEF);
		fflush(stdout);
		errno = 0;
		rc = posix_spawn(&pid, selfpath, NULL, &attr, child_argv,
		    environ);
		if (rc == 0 && waitpid(pid, &status, 0) == pid) {
			printf("C4 spawn-sigdef child_disposition=%s\n",
			    WIFEXITED(status) ?
			    (WEXITSTATUS(status) == 11 ? "DFL" :
			    WEXITSTATUS(status) == 12 ? "IGN" : "OTHER") : "SIGNALED");
		} else {
			printf("C4 spawn-sigdef spawn-failed rc=%d errno=%d\n", rc,
			    errno);
		}
		signal(SIGUSR1, SIG_DFL);
		posix_spawnattr_destroy(&attr);
	}

	/* pwd basics */
	{
		struct passwd *pw;
		int e;

		errno = 0;
		pw = getpwnam("root");
		e = errno;
		printf("C4 getpwnam-root found=%d errno=%d uid=%d gid=%d "
		    "shell_base=%s dir_base=%s\n",
		    pw ? 1 : 0, pw ? 0 : e, pw ? (int)pw->pw_uid : -1,
		    pw ? (int)pw->pw_gid : -1, pw ? base_of(pw->pw_shell) : "-",
		    pw ? base_of(pw->pw_dir) : "-");
		errno = 0;
		pw = getpwnam("c4-no-such-user-xyz");
		printf("C4 getpwnam-missing found=%d errno=%d\n", pw ? 1 : 0,
		    errno);
		pw = getpwuid(0);
		printf("C4 getpwuid0 found=%d name=%s uid=%d\n", pw ? 1 : 0,
		    pw ? pw->pw_name : "-", pw ? (int)pw->pw_uid : -1);
	}

	/* resolver basics: numeric + passive only (no network, no DNS) */
	check_gai("numeric4", "127.0.0.1", "80", AF_INET, AI_NUMERICHOST);
	check_gai("numeric6", "::1", "80", AF_INET6, AI_NUMERICHOST);
	check_gai("passive-null", NULL, "80", AF_UNSPEC, AI_PASSIVE);
	check_gai("bad-numeric", "999.1.1.1", "80", AF_INET,
	    AI_NUMERICHOST);
	check_gai("localhost", "localhost", "80", AF_UNSPEC, 0);
	if (stat(src, &st) == 0)
		printf("C4 src-stat size=%lld mode_ok=%d\n",
		    (long long)st.st_size, (st.st_mode & 0777) == 0644 ? 1 : 0);
	(void)buf2;
	printf("C4PARITY-END\n");
	return 0;
}
