/* SPDX-License-Identifier: MPL-2.0 */
/* C35 differential probe: libsystem_kernel/info/copyfile surface.
 * Runs identically on the host Mac and in the EdenOS guest; the host
 * output is the golden.  Every line is one check with normalized
 * values (booleans instead of pointers, pids, times and absolute
 * paths), so the output is deterministic across runs and machines. */
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <libproc.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/attr.h>
#include <sys/clonefile.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <copyfile.h>

extern char **environ;

#define P(...) do { printf(__VA_ARGS__); putchar('\n'); fflush(stdout); } while (0)

static char base[PATH_MAX];
static char exe[PATH_MAX];

static void rm_rf(const char *path)
{
	char cmd[PATH_MAX + 32];
	snprintf(cmd, sizeof(cmd), "rm -rf '%s'", path);
	if (system(cmd) != 0)
		{}
}

static int is_open(int fd)
{
	return fcntl(fd, F_GETFD) >= 0;
}

static const char *disp_name(int sig)
{
	struct sigaction sa;
	if (sigaction(sig, NULL, &sa) != 0)
		return "err";
	if (sa.sa_handler == SIG_DFL)
		return "dfl";
	if (sa.sa_handler == SIG_IGN)
		return "ign";
	return "other";
}

static int mask_member(int sig)
{
	sigset_t set;
	if (sigprocmask(SIG_SETMASK, NULL, &set) != 0)
		return -1;
	return sigismember(&set, sig);
}

static void suffix_of(const char *path, char *out, size_t outsz)
{
	size_t bl = strlen(base);
	if (strncmp(path, base, bl) == 0)
		snprintf(out, outsz, "%s", path[bl] ? path + bl : ".");
	else
		snprintf(out, outsz, "outside");
}

/* child mode: report the state posix_spawn handed to us */
static int child_report(int argc, char **argv)
{
	const char *basep = argc > 2 ? argv[2] : "/";
	int rfd = is_open(1) ? 1 : (is_open(3) ? 3 : -1);
	unsigned fds = 0;
	char fd5[32] = "closed";
	char cwd[PATH_MAX] = ".";
	int i;

	if (rfd < 0)
		return 1;
	for (i = 0; i < 10; i++)
		if (is_open(i))
			fds |= 1u << i;
	if (is_open(5)) {
		char b[16];
		lseek(5, 0, SEEK_SET);
		ssize_t n = read(5, b, sizeof(b) - 1);
		if (n < 0)
			n = 0;
		b[n] = 0;
		for (i = 0; b[i]; i++)
			if (b[i] == '\n')
				b[i] = 0;
		snprintf(fd5, sizeof(fd5), "%s", b);
	}
	if (getcwd(cwd, sizeof(cwd)) != NULL) {
		size_t bl = strlen(basep);
		if (strncmp(cwd, basep, bl) == 0)
			snprintf(cwd, sizeof(cwd), "%s", cwd[bl] ? cwd + bl : ".");
		else
			snprintf(cwd, sizeof(cwd), "outside");
	} else
		snprintf(cwd, sizeof(cwd), "errno%d", errno);
	dprintf(rfd, "fds=0x%x fd5=%s cwd=%s usr1=%s usr2=%s mask1=%d mask2=%d\n",
	    fds, fd5, cwd, disp_name(SIGUSR1), disp_name(SIGUSR2),
	    mask_member(SIGUSR1), mask_member(SIGUSR2));
	return 0;
}

/* child mode: hold a lock until stdin closes */
static int child_lock(int argc, char **argv)
{
	struct flock fl;
	int fd, rc, e;
	char c;

	if (argc < 3)
		return 2;
	fd = open(argv[2], O_RDWR);
	if (fd < 0) {
		printf("lock: open_errno=%d\n", errno);
		return 0;
	}
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	fl.l_start = 100;
	fl.l_len = 50;
	errno = 0;
	rc = fcntl(fd, F_SETLK, &fl);
	e = errno;
	printf("lock: rc=%d errno=%d\n", rc, e);
	fflush(stdout);
	if (rc == 0)
		(void)!read(0, &c, 1);
	close(fd);
	return 0;
}

/* ---------------- spawn helpers ---------------- */

struct cap {
	int out[2];
	int aux[2];
	pid_t pid;
};

static void set_cloexec(int fd)
{
	int f = fcntl(fd, F_GETFD);
	if (f >= 0)
		fcntl(fd, F_SETFD, f | FD_CLOEXEC);
}

/* move an fd to a fixed high number so the low table is deterministic */
static int move_high(int fd)
{
	int n = fcntl(fd, F_DUPFD, 20);
	if (n >= 0)
		close(fd);
	return n;
}

static char *child_argv[4];

static int cap_open(struct cap *c)
{
	c->pid = -1;
	if (pipe(c->out) != 0 || pipe(c->aux) != 0)
		return -1;
	c->out[0] = move_high(c->out[0]);
	c->out[1] = move_high(c->out[1]);
	c->aux[0] = move_high(c->aux[0]);
	c->aux[1] = move_high(c->aux[1]);
	set_cloexec(c->out[0]);
	set_cloexec(c->out[1]);
	set_cloexec(c->aux[0]);
	set_cloexec(c->aux[1]);
	return 0;
}

/* the first actions: child stdout on the pipe, a report fd on fd 3 */
static void cap_stdio(struct cap *c, posix_spawn_file_actions_t *fa)
{
	posix_spawn_file_actions_adddup2(fa, c->out[1], 1);
	posix_spawn_file_actions_adddup2(fa, c->aux[1], 3);
}

static int cap_spawn(struct cap *c, posix_spawn_file_actions_t *fa,
    posix_spawnattr_t *attr)
{
	int rc = posix_spawn(&c->pid, exe, fa, attr, child_argv, environ);
	close(c->out[1]);
	close(c->aux[1]);
	c->out[1] = -1;
	c->aux[1] = -1;
	return rc;
}

static void cap_finish(struct cap *c, const char *name, int spawn_rc)
{
	char buf[4096];
	size_t len = 0;
	ssize_t n;
	int status = 0;

	if (spawn_rc != 0) {
		P("%s: spawn_rc=%d", name, spawn_rc);
		return;
	}
	while (len < sizeof(buf) - 1 &&
	    (n = read(c->out[0], buf + len, sizeof(buf) - 1 - len)) > 0)
		len += (size_t)n;
	while ((n = read(c->aux[0], buf + len, sizeof(buf) - 1 - len)) > 0)
		len += (size_t)n;
	buf[len] = 0;
	for (size_t i = 0; i < len; i++)
		if (buf[i] == '\n')
			buf[i] = ' ';
	while (len && buf[len - 1] == ' ')
		buf[--len] = 0;
	close(c->out[0]);
	close(c->aux[0]);
	waitpid(c->pid, &status, 0);
	P("%s: spawn_rc=0 %s wstatus=%d", name, len ? buf : "",
	    WIFEXITED(status) ? WEXITSTATUS(status) : -1);
}

static void spawn_simple(const char *name)
{
	struct cap c;
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t attr;
	if (cap_open(&c) != 0)
		return;
	posix_spawn_file_actions_init(&fa);
	posix_spawnattr_init(&attr);
	cap_stdio(&c, &fa);
	int rc = cap_spawn(&c, &fa, &attr);
	cap_finish(&c, name, rc);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&attr);
}

static void test_spawn(void)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t attr;
	struct cap c;
	int rc, fd;
	char dir[PATH_MAX];
	sigset_t set;

	/* a file the child can read through an inherited fd 5 */
	fd = open("extra.txt", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	write(fd, "extra", 5);
	close(fd);
	fd = open("extra.txt", O_RDONLY);
	dup2(fd, 5);
	close(fd);

	child_argv[0] = "child-report";
	child_argv[1] = "report";
	child_argv[2] = base;
	child_argv[3] = NULL;

	spawn_simple("spawn.basic");

	/* POSIX_SPAWN_CLOEXEC_DEFAULT closes fd 5 */
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.cloexec_default", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* CLOEXEC_DEFAULT keeps an explicit addopen fd */
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
		posix_spawn_file_actions_addopen(&fa, 8, "extra.txt", O_RDONLY, 0);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.cloexec_keep_open", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* addopen */
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawn_file_actions_addopen(&fa, 7, "extra.txt", O_RDONLY, 0);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.addopen", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* addclose(1): the child reports through fd 3 */
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawn_file_actions_addclose(&fa, 1);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.addclose1", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* addclose of an fd that is not open */
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawn_file_actions_addclose(&fa, 9);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.addclose_closed", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* adddup2 of an open fd */
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawn_file_actions_adddup2(&fa, 5, 9);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.adddup2", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* adddup2 of a closed fd */
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawn_file_actions_adddup2(&fa, 6, 9);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.adddup2_closed", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* adddup2 to an invalid fd number */
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawn_file_actions_adddup2(&fa, 5, 100000);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.adddup2_badnew", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* order: open 7, dup2 7->8, close 7 */
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawn_file_actions_addopen(&fa, 7, "extra.txt", O_RDONLY, 0);
		posix_spawn_file_actions_adddup2(&fa, 7, 8);
		posix_spawn_file_actions_addclose(&fa, 7);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.order", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* addchdir */
	snprintf(dir, sizeof(dir), "%s/spawndir", base);
	mkdir(dir, 0755);
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawn_file_actions_addchdir_np(&fa, dir);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.addchdir", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* addchdir to a missing directory */
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawn_file_actions_addchdir_np(&fa, "/nonexistent-c35-dir");
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.addchdir_missing", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* addfchdir */
	fd = open(dir, O_RDONLY | O_DIRECTORY);
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawn_file_actions_addfchdir_np(&fa, fd);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.addfchdir", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}
	close(fd);

	/* addfchdir with a bad fd */
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawn_file_actions_addfchdir_np(&fa, 200);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.addfchdir_bad", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* SETSIGDEF: parent ignores USR1, child asks for default */
	signal(SIGUSR1, SIG_IGN);
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		sigemptyset(&set);
		sigaddset(&set, SIGUSR1);
		posix_spawnattr_setsigdefault(&attr, &set);
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGDEF);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.setsigdef", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* no SETSIGDEF: child inherits SIG_IGN */
	spawn_simple("spawn.inherit_ign");
	signal(SIGUSR1, SIG_DFL);

	/* SETSIGMASK */
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		sigemptyset(&set);
		sigaddset(&set, SIGUSR2);
		posix_spawnattr_setsigmask(&attr, &set);
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGMASK);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.setsigmask", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* posix_spawnp resolves through PATH */
	{
		char *p = strrchr(exe, '/');
		char oldpath[PATH_MAX];
		snprintf(oldpath, sizeof(oldpath), "%s", getenv("PATH") ? getenv("PATH") : "");
		if (p) {
			snprintf(dir, sizeof(dir), "%.*s", (int)(p - exe), exe);
			setenv("PATH", dir, 1);
		}
		child_argv[0] = "C35probe";
		if (cap_open(&c) == 0) {
			posix_spawn_file_actions_init(&fa);
			posix_spawnattr_init(&attr);
			cap_stdio(&c, &fa);
			pid_t pid = -1;
			errno = 0;
			int prc = posix_spawnp(&pid, "C35probe", &fa, &attr, child_argv, environ);
			int pe = errno;
			close(c.out[1]);
			close(c.aux[1]);
			char b[1024];
			ssize_t n = 0, m;
			while (n < (ssize_t)sizeof(b) - 1 &&
			    (m = read(c.out[0], b + n, sizeof(b) - 1 - n)) > 0)
				n += m;
			b[n] = 0;
			for (ssize_t i = 0; i < n; i++)
				if (b[i] == '\n')
					b[i] = ' ';
			close(c.out[0]);
			close(c.aux[0]);
			waitpid(pid, NULL, 0);
			P("spawn.spawnp: rc=%d errno=%d %s", prc, pe, n ? b : "(no-output)");
			posix_spawn_file_actions_destroy(&fa);
			posix_spawnattr_destroy(&attr);
		}
		setenv("PATH", oldpath, 1);
		child_argv[0] = "child-report";
	}

	/* spawn with a nonexistent executable */
	{
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		pid_t pid = -1;
		char *av[] = { "nope", NULL };
		errno = 0;
		rc = posix_spawn(&pid, "/nonexistent-c35-exe", &fa, &attr, av, environ);
		P("spawn.exe_missing: rc=%d errno=%d", rc, errno);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	/* addopen of a missing file fails the spawn */
	if (cap_open(&c) == 0) {
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		cap_stdio(&c, &fa);
		posix_spawn_file_actions_addopen(&fa, 7, "/nonexistent-c35/f", O_RDONLY, 0);
		rc = cap_spawn(&c, &fa, &attr);
		cap_finish(&c, "spawn.addopen_missing", rc);
		posix_spawn_file_actions_destroy(&fa);
		posix_spawnattr_destroy(&attr);
	}

	close(5);
}

/* ---------------- fcntl ---------------- */

static void test_fcntl(void)
{
	int fd, rc, pfd[2], lpfd[2];
	struct flock fl;
	char path[PATH_MAX];
	pid_t pid;
	char w[PATH_MAX];
	char sfx[PATH_MAX];

	snprintf(path, sizeof(path), "%s/lockme", base);
	fd = open(path, O_RDWR | O_CREAT, 0644);
	close(fd);
	fd = open("extra.txt", O_CREAT | O_WRONLY, 0644);
	close(fd);

	/* F_GETPATH on a directory fd */
	fd = open(".", O_RDONLY | O_DIRECTORY);
	memset(w, 0, sizeof(w));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, w);
	P("getpath.dir: rc=%d errno=%d eq_cwd=%d", rc, errno, strcmp(w, base) == 0);
	close(fd);

	/* F_GETPATH on a file */
	fd = open("extra.txt", O_RDONLY);
	memset(w, 0, sizeof(w));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, w);
	suffix_of(w, sfx, sizeof(sfx));
	P("getpath.file: rc=%d errno=%d suffix=%s", rc, errno, sfx);
	close(fd);

	/* F_GETPATH on an unlinked file */
	fd = open("gone.txt", O_RDWR | O_CREAT, 0644);
	unlink("gone.txt");
	memset(w, 0, sizeof(w));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, w);
	suffix_of(w, sfx, sizeof(sfx));
	P("getpath.unlinked: rc=%d errno=%d suffix=%s", rc, errno, sfx);
	close(fd);

	/* F_GETPATH on a closed fd */
	errno = 0;
	rc = fcntl(fd, F_GETPATH, w);
	P("getpath.closed: rc=%d errno=%d", rc, errno);

	/* F_GETPATH with NULL buffer */
	fd = open(".", O_RDONLY);
	errno = 0;
	rc = fcntl(fd, F_GETPATH, NULL);
	P("getpath.null: rc=%d errno=%d", rc, errno);
	close(fd);

	/* lock conflict with a child holding [100,150) write */
	pipe(pfd);
	pipe(lpfd);
	set_cloexec(pfd[0]);
	set_cloexec(pfd[1]);
	set_cloexec(lpfd[0]);
	set_cloexec(lpfd[1]);
	pid = fork();
	if (pid == 0) {
		close(pfd[1]);
		close(lpfd[0]);
		dup2(lpfd[1], 1);
		dup2(pfd[0], 0);
		close(lpfd[1]);
		close(pfd[0]);
		char *av[] = { "child-lock", "lock", path, NULL };
		execv(exe, av);
		_exit(127);
	}
	close(pfd[0]);
	close(lpfd[1]);
	{
		char b[128];
		ssize_t n = read(lpfd[0], b, sizeof(b) - 1);
		if (n < 0) n = 0;
		b[n] = 0;
		for (ssize_t i = 0; i < n; i++) if (b[i] == '\n') b[i] = ' ';
		P("lock.child: %s", b[0] ? b : "(none)");
	}
	fd = open(path, O_RDWR);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	fl.l_start = 0;
	fl.l_len = 0;
	errno = 0;
	rc = fcntl(fd, F_GETLK, &fl);
	P("lock.getlk_conflict: rc=%d errno=%d type=%d pid_is_child=%d start=%lld len=%lld",
	    rc, errno, fl.l_type, fl.l_pid == pid, (long long)fl.l_start,
	    (long long)fl.l_len);
	errno = 0;
	fl.l_type = F_RDLCK;
	fl.l_whence = SEEK_SET;
	fl.l_start = 120;
	fl.l_len = 10;
	rc = fcntl(fd, F_SETLK, &fl);
	P("lock.setlk_rd_conflict: rc=%d errno=%d", rc, errno);

	if (write(pfd[1], "x", 1) < 0) {}
	close(pfd[1]);
	waitpid(pid, NULL, 0);

	/* after the child exits the region is free */
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	fl.l_start = 100;
	fl.l_len = 50;
	errno = 0;
	rc = fcntl(fd, F_GETLK, &fl);
	P("lock.getlk_free: rc=%d errno=%d type=%d", rc, errno, fl.l_type);

	/* parent can lock it now */
	fl.l_type = F_WRLCK;
	errno = 0;
	rc = fcntl(fd, F_SETLK, &fl);
	P("lock.setlk_ok: rc=%d errno=%d", rc, errno);
	fl.l_type = F_UNLCK;
	rc = fcntl(fd, F_SETLK, &fl);
	P("lock.unlock: rc=%d errno=%d", rc, errno);
	close(fd);

	/* write lock through a read-only fd */
	fd = open(path, O_RDONLY);
	fl.l_type = F_WRLCK;
	fl.l_start = 0;
	fl.l_len = 0;
	errno = 0;
	rc = fcntl(fd, F_SETLK, &fl);
	P("lock.wr_on_rdonly: rc=%d errno=%d", rc, errno);
	close(fd);

	/* bad fd */
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	errno = 0;
	rc = fcntl(12345, F_SETLK, &fl);
	P("lock.badfd: rc=%d errno=%d", rc, errno);
	errno = 0;
	rc = fcntl(12345, F_GETLK, &fl);
	P("lock.getlk_badfd: rc=%d errno=%d", rc, errno);

#ifdef F_OFD_SETLK
	{
		int f2 = open(path, O_RDWR);
		memset(&fl, 0, sizeof(fl));
		fl.l_type = F_WRLCK;
		fl.l_whence = SEEK_SET;
		errno = 0;
		rc = fcntl(f2, F_OFD_SETLK, &fl);
		P("lock.ofd_setlk: rc=%d errno=%d", rc, errno);
		fl.l_type = F_UNLCK;
		fcntl(f2, F_OFD_SETLK, &fl);
		close(f2);
	}
#else
	P("lock.ofd_setlk: absent");
#endif
}

/* ---------------- realpath ---------------- */

static void test_realpath(void)
{
	char buf[PATH_MAX], *r;
	char *dyn;
	struct stat st;
	char sfx[PATH_MAX];

	errno = 0;
	r = realpath(".", buf);
	P("realpath.dot: ok=%d eq_cwd=%d errno=%d", r != NULL,
	    r != NULL && strcmp(buf, base) == 0, errno);

	mkdir("rp_a", 0755);
	mkdir("rp_a/rp_b", 0755);
	{
		int fd = open("rp_a/rp_b/rp_f", O_CREAT | O_WRONLY, 0644);
		close(fd);
	}
	errno = 0;
	r = realpath("rp_a/./rp_b/../rp_b//rp_f", buf);
	suffix_of(r ? buf : "", sfx, sizeof(sfx));
	P("realpath.norm: ok=%d suffix=%s errno=%d", r != NULL, sfx, errno);

	dyn = realpath("rp_a/rp_b", NULL);
	P("realpath.alloc: ok=%d exists=%d", dyn != NULL,
	    dyn != NULL && stat(dyn, &st) == 0);
	free(dyn);

	errno = 0;
	r = realpath("rp_missing", NULL);
	P("realpath.missing: ok=%d errno=%d", r != NULL, errno);

	errno = 0;
	r = realpath("", NULL);
	P("realpath.empty: ok=%d errno=%d", r != NULL, errno);

	symlink("rp_a/rp_b", "rp_link");
	errno = 0;
	r = realpath("rp_link", buf);
	suffix_of(r ? buf : "", sfx, sizeof(sfx));
	P("realpath.symlink: ok=%d suffix=%s errno=%d", r != NULL, sfx, errno);

	errno = 0;
	r = realpath("rp_a/rp_b/rp_f/", NULL);
	P("realpath.file_slash: ok=%d errno=%d", r != NULL, errno);
	free(r);

	errno = 0;
	r = realpath("./", NULL);
	P("realpath.dotslash: ok=%d eq_cwd=%d errno=%d", r != NULL,
	    r != NULL && strcmp(r, base) == 0, errno);
	free(r);
}

/* ---------------- getattrlist ---------------- */

static void ga_one(const char *name, const char *path, attrgroup_t common,
    attrgroup_t dir, int opts, size_t vlen)
{
	struct attrlist al;
	char buf[65536];
	attribute_set_t ret;
	int rc, e;
	size_t off = 0;

	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | common;
	al.dirattr = dir;
	errno = 0;
	rc = getattrlist(path, &al, buf, sizeof(buf), opts);
	e = errno;
	if (rc != 0) {
		P("ga.%s: rc=%d errno=%d", name, rc, e);
		return;
	}
	memcpy(&ret, buf + 4, sizeof(ret));
	off = 24; /* 4-byte length + 20-byte kernel attribute_set (5 groups) */
	uint32_t total;
	memcpy(&total, buf, sizeof(total));
	P("ga.%s: rc=0 len=%u vlen=%u ret=%d", name, total, (unsigned)vlen,
	    ret.commonattr != 0 || ret.dirattr != 0);
	if (vlen >= sizeof(uint32_t) && common == ATTR_CMN_OBJTYPE) {
		uint32_t v;
		memcpy(&v, buf + off, sizeof(v));
		P("ga.%s.value: objtype=%u", name, v);
	} else if (common == ATTR_CMN_ACCESSMASK) {
		uint32_t v;
		memcpy(&v, buf + off, sizeof(v));
		P("ga.%s.value: type=%u", name, v & S_IFMT);
	} else if (common == ATTR_CMN_FILEID) {
		uint64_t v;
		memcpy(&v, buf + off, sizeof(v));
		P("ga.%s.value: nonzero=%d", name, v != 0);
	} else if (common == ATTR_CMN_OWNERID) {
		uid_t v;
		memcpy(&v, buf + off, sizeof(v));
		P("ga.%s.value: owner_me=%d", name, v == getuid());
	} else if (common == ATTR_CMN_GRPID) {
		gid_t v;
		struct stat st;
		stat(path, &st);
		memcpy(&v, buf + off, sizeof(v));
		P("ga.%s.value: grp_eq_stat=%d", name, v == st.st_gid);
	} else if (common == ATTR_CMN_FLAGS) {
		uint32_t v;
		memcpy(&v, buf + off, sizeof(v));
		P("ga.%s.value: flags=%u", name, v);
	} else if (common == ATTR_CMN_MODTIME || common == ATTR_CMN_CRTIME ||
	    common == ATTR_CMN_ACCTIME || common == ATTR_CMN_BKUPTIME) {
		struct timespec v;
		memcpy(&v, buf + off, sizeof(v));
		P("ga.%s.value: tv_nsec_ok=%d", name,
		    v.tv_nsec >= 0 && v.tv_nsec < 1000000000);
	} else if (common == ATTR_CMN_NAME) {
		attrreference_t ref;
		memcpy(&ref, buf + off, sizeof(ref));
		P("ga.%s.value: name=%s dlen_eq=%d", name,
		    (char *)(buf + off) + ref.attr_dataoffset,
		    ref.attr_length == (uint32_t)strlen((char *)(buf + off) + ref.attr_dataoffset) + 1);
	} else if (dir == ATTR_DIR_ENTRYCOUNT) {
		uint32_t v;
		memcpy(&v, buf + off, sizeof(v));
		P("ga.%s.value: entrycount_pos=%d", name, v > 0);
	} else if (dir == ATTR_DIR_MOUNTSTATUS) {
		uint32_t v;
		memcpy(&v, buf + off, sizeof(v));
		P("ga.%s.value: notmountpoint=%d", name, (v & DIR_MNTSTATUS_MNTPOINT) == 0);
	}
}

static void test_getattrlist(void)
{
	char buf[65536];
	struct attrlist al;
	int rc;

	mkdir("ga_dir", 0755);
	{
		int fd = open("ga_dir/f", O_CREAT | O_WRONLY, 0644);
		close(fd);
	}
	symlink("ga_dir/f", "ga_link");

	ga_one("dir_name", "ga_dir", ATTR_CMN_NAME, 0, 0, sizeof(attrreference_t));
	ga_one("dir_objtype", "ga_dir", ATTR_CMN_OBJTYPE, 0, 0, sizeof(uint32_t));
	ga_one("dir_mode", "ga_dir", ATTR_CMN_ACCESSMASK, 0, 0, sizeof(uint32_t));
	ga_one("dir_fileid", "ga_dir", ATTR_CMN_FILEID, 0, 0, sizeof(uint64_t));
	ga_one("dir_owner", "ga_dir", ATTR_CMN_OWNERID, 0, 0, sizeof(uid_t));
	ga_one("dir_grp", "ga_dir", ATTR_CMN_GRPID, 0, 0, sizeof(gid_t));
	ga_one("dir_flags", "ga_dir", ATTR_CMN_FLAGS, 0, 0, sizeof(uint32_t));
	ga_one("dir_mtime", "ga_dir", ATTR_CMN_MODTIME, 0, 0, sizeof(struct timespec));
	ga_one("dir_crtime", "ga_dir", ATTR_CMN_CRTIME, 0, 0, sizeof(struct timespec));
	ga_one("dir_acctime", "ga_dir", ATTR_CMN_ACCTIME, 0, 0, sizeof(struct timespec));
	ga_one("dir_bkuptime", "ga_dir", ATTR_CMN_BKUPTIME, 0, 0, sizeof(struct timespec));
	ga_one("dir_entrycount", "ga_dir", 0, ATTR_DIR_ENTRYCOUNT, 0, sizeof(uint32_t));
	ga_one("dir_mountstatus", "ga_dir", 0, ATTR_DIR_MOUNTSTATUS, 0, sizeof(uint32_t));
	ga_one("file_name", "ga_dir/f", ATTR_CMN_NAME, 0, 0, sizeof(attrreference_t));
	ga_one("link_nofollow", "ga_link", ATTR_CMN_OBJTYPE, 0, FSOPT_NOFOLLOW, sizeof(uint32_t));
	ga_one("link_follow", "ga_link", ATTR_CMN_OBJTYPE, 0, 0, sizeof(uint32_t));

	/* combined request: packing size */
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE |
	    ATTR_CMN_MODTIME | ATTR_CMN_FILEID | ATTR_CMN_ACCESSMASK |
	    ATTR_CMN_OWNERID | ATTR_CMN_GRPID | ATTR_CMN_FLAGS;
	al.dirattr = ATTR_DIR_ENTRYCOUNT;
	errno = 0;
	rc = getattrlist("ga_dir", &al, buf, sizeof(buf), 0);
	{
		attribute_set_t ret;
		memcpy(&ret, buf + 4, sizeof(ret));
		P("ga.combined: rc=%d errno=%d name=%d objtype=%d modtime=%d fileid=%d amask=%d owner=%d grp=%d flags=%d",
		    rc, errno,
		    (ret.commonattr & ATTR_CMN_NAME) != 0,
		    (ret.commonattr & ATTR_CMN_OBJTYPE) != 0,
		    (ret.commonattr & ATTR_CMN_MODTIME) != 0,
		    (ret.commonattr & ATTR_CMN_FILEID) != 0,
		    (ret.commonattr & ATTR_CMN_ACCESSMASK) != 0,
		    (ret.commonattr & ATTR_CMN_OWNERID) != 0,
		    (ret.commonattr & ATTR_CMN_GRPID) != 0,
		    (ret.commonattr & ATTR_CMN_FLAGS) != 0);
	}

	/* no attributes requested */
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	errno = 0;
	rc = getattrlist("ga_dir", &al, buf, sizeof(buf), 0);
	P("ga.noattrs: rc=%d errno=%d", rc, errno);

	/* missing path */
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
	errno = 0;
	rc = getattrlist("ga_missing", &al, buf, sizeof(buf), 0);
	P("ga.missing: rc=%d errno=%d", rc, errno);

	/* empty path */
	errno = 0;
	rc = getattrlist("", &al, buf, sizeof(buf), 0);
	P("ga.emptypath: rc=%d errno=%d", rc, errno);

	/* NULL buffer */
	errno = 0;
	rc = getattrlist("ga_dir", &al, NULL, 0, 0);
	P("ga.nullbuf: rc=%d errno=%d", rc, errno);

	/* bad attrlist */
	memset(&al, 0, sizeof(al));
	al.bitmapcount = 12345;
	al.commonattr = ATTR_CMN_NAME;
	errno = 0;
	rc = getattrlist("ga_dir", &al, buf, sizeof(buf), 0);
	P("ga.badbitmap: rc=%d errno=%d", rc, errno);

	/* ATTR_CMN_ERROR with NOFOLLOW on a missing entry */
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_ERROR;
	errno = 0;
	rc = getattrlist("ga_missing2", &al, buf, sizeof(buf), FSOPT_NOFOLLOW);
	P("ga.error_missing: rc=%d errno=%d", rc, errno);
}

/* ---------------- getattrlistbulk ---------------- */

static int cmpstr(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static void bulk_names(void)
{
	struct attrlist al;
	char buf[4096];
	int fd = open("bulk", O_RDONLY | O_DIRECTORY);
	char *names[16];
	int nnames = 0, total = 0, calls = 0, rc;

	if (fd < 0) {
		P("bulk.names: open_fail");
		return;
	}
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
	for (;;) {
		rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
		if (rc < 0) {
			P("bulk.names: rc=%d errno=%d", rc, errno);
			close(fd);
			return;
		}
		if (rc == 0)
			break;
		calls++;
		size_t off = 0;
		for (int i = 0; i < rc; i++) {
			uint32_t len;
			size_t eoff;
			attribute_set_t ret;
			attrreference_t ref;
			memcpy(&len, buf + off, sizeof(len));
			eoff = off + 24; /* length + 20-byte kernel attribute_set */
			memcpy(&ret, buf + off + 4, sizeof(ret));
			memcpy(&ref, buf + eoff, sizeof(ref));
			if (nnames < 16)
				names[nnames++] = strdup((char *)(buf + eoff) + ref.attr_dataoffset);
			total++;
			off += len;
		}
	}
	close(fd);
	qsort(names, nnames, sizeof(names[0]), cmpstr);
	{
		char joined[256] = "";
		for (int i = 0; i < nnames; i++) {
			strncat(joined, names[i], sizeof(joined) - strlen(joined) - 2);
			if (i != nnames - 1)
				strncat(joined, ",", sizeof(joined) - strlen(joined) - 2);
		}
		P("bulk.names: total=%d calls_pos=%d names=%s", total, calls > 0, joined);
	}
	for (int i = 0; i < nnames; i++)
		free(names[i]);
}

static void test_bulk(void)
{
	char p[PATH_MAX];
	int fd, rc;

	mkdir("bulk", 0755);
	snprintf(p, sizeof(p), "%s/f1", "bulk");
	close(open(p, O_CREAT | O_WRONLY, 0644));
	snprintf(p, sizeof(p), "%s/f2", "bulk");
	close(open(p, O_CREAT | O_WRONLY, 0644));
	snprintf(p, sizeof(p), "%s/sub", "bulk");
	mkdir(p, 0755);

	bulk_names();

	/* objtype of the first entry */
	fd = open("bulk", O_RDONLY | O_DIRECTORY);
	{
		struct attrlist al;
		char buf[4096];
		memset(&al, 0, sizeof(al));
		al.bitmapcount = ATTR_BIT_MAP_COUNT;
		al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE;
		rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
		if (rc > 0) {
			uint32_t len, ot;
			attribute_set_t ret;
			memcpy(&len, buf, sizeof(len));
			memcpy(&ret, buf + 4, sizeof(ret));
			memcpy(&ot, buf + 32, sizeof(ot));
			P("bulk.objtype: rc_pos=%d len_pos=%d ot_valid=%d", rc > 0, len > 0,
			    ot >= 1 && ot <= 10);
		} else
			P("bulk.objtype: rc=%d errno=%d", rc, errno);
	}

	/* small buffer */
	lseek(fd, 0, SEEK_SET);
	{
		struct attrlist al;
		char buf[4096];
		memset(&al, 0, sizeof(al));
		al.bitmapcount = ATTR_BIT_MAP_COUNT;
		al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
		errno = 0;
		rc = getattrlistbulk(fd, &al, buf, 8, 0);
		P("bulk.small: rc=%d errno=%d", rc, errno);
		/* bad fd */
		errno = 0;
		rc = getattrlistbulk(12345, &al, buf, sizeof(buf), 0);
		P("bulk.badfd: rc=%d errno=%d", rc, errno);
		/* NULL buffer */
		lseek(fd, 0, SEEK_SET);
		errno = 0;
		rc = getattrlistbulk(fd, &al, NULL, 0, 0);
		P("bulk.nullbuf: rc=%d errno=%d", rc, errno);
	}
	close(fd);

	/* non-directory fd */
	fd = open("extra.txt", O_RDONLY);
	{
		struct attrlist al;
		char buf[4096];
		memset(&al, 0, sizeof(al));
		al.bitmapcount = ATTR_BIT_MAP_COUNT;
		al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME;
		errno = 0;
		rc = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
		P("bulk.notdir: rc=%d errno=%d", rc, errno);
	}
	close(fd);
}

/* ---------------- proc_pidpath / proc_pidinfo ---------------- */

static void test_proc(void)
{
	char buf[PROC_PIDPATHINFO_MAXSIZE];
	char namebuf[64];
	int rc;
	struct proc_bsdinfo bi;
	struct proc_taskinfo ti;
	struct proc_vnodepathinfo vi;
	struct proc_bsdshortinfo si;
	uint64_t th[64];
	struct proc_fdinfo fds[64];
	pid_t me = getpid();
	pid_t child;
	char exebase[64], sfx[PATH_MAX];

	snprintf(exebase, sizeof(exebase), "%s", strrchr(exe, '/') ? strrchr(exe, '/') + 1 : exe);
	P("proc.sizes: bsdinfo=%d taskinfo=%d vnode=%d short=%d taskall=%d fdinfo=%d",
	    (int)sizeof(struct proc_bsdinfo), (int)sizeof(struct proc_taskinfo),
	    (int)sizeof(struct proc_vnodepathinfo), (int)sizeof(struct proc_bsdshortinfo),
	    (int)sizeof(struct proc_taskallinfo), (int)sizeof(struct proc_fdinfo));

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(me, buf, sizeof(buf));
	P("proc.pidpath_self: rc_pos=%d base_eq=%d errno=%d", rc > 0,
	    rc > 0 && strcmp(strrchr(buf, '/') ? strrchr(buf, '/') + 1 : buf, exebase) == 0,
	    errno);

	errno = 0;
	rc = proc_pidpath(me, buf, 100);
	P("proc.pidpath_small: rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = proc_pidpath(99999, buf, sizeof(buf));
	P("proc.pidpath_bad: rc=%d errno=%d", rc, errno);

	memset(&bi, 0, sizeof(bi));
	errno = 0;
	rc = proc_pidinfo(me, PROC_PIDTBSDINFO, 0, &bi, sizeof(bi));
	P("proc.bsdinfo: ret_eq=%d pid_eq=%d ppid_pos=%d name_eq=%d comm_eq=%d uid_eq=%d",
	    rc == (int)sizeof(bi), bi.pbi_pid == me, bi.pbi_ppid > 0,
	    strcmp(bi.pbi_name, exebase) == 0, strcmp(bi.pbi_comm, exebase) == 0,
	    bi.pbi_uid == getuid());

	memset(&ti, 0, sizeof(ti));
	errno = 0;
	rc = proc_pidinfo(me, PROC_PIDTASKINFO, 0, &ti, sizeof(ti));
	P("proc.taskinfo: ret_eq=%d threads_pos=%d rss_pos=%d",
	    rc == (int)sizeof(ti), ti.pti_threadnum > 0, ti.pti_resident_size > 0);

	memset(&vi, 0, sizeof(vi));
	errno = 0;
	rc = proc_pidinfo(me, PROC_PIDVNODEPATHINFO, 0, &vi, sizeof(vi));
	suffix_of(vi.pvi_cdir.vip_path, sfx, sizeof(sfx));
	P("proc.vnode: ret_eq=%d cwd_suffix=%s", rc == (int)sizeof(vi), sfx);

	memset(&si, 0, sizeof(si));
	errno = 0;
	rc = proc_pidinfo(me, PROC_PIDT_SHORTBSDINFO, 0, &si, sizeof(si));
	P("proc.short: ret_eq=%d pid_eq=%d", rc == (int)sizeof(si), si.pbsi_pid == me);

	errno = 0;
	rc = proc_pidinfo(99999, PROC_PIDTBSDINFO, 0, &bi, sizeof(bi));
	P("proc.bad_pid: rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = proc_pidinfo(me, PROC_PIDLISTTHREADS, 0, th, sizeof(th));
	P("proc.listthreads: rc_mod=%d count_pos=%d errno=%d", rc % 8, rc > 0, errno);

	memset(fds, 0, sizeof(fds));
	rc = proc_pidinfo(me, PROC_PIDLISTFDS, 0, fds, sizeof(fds));
	{
		int have0 = 0, have1 = 0, have2 = 0;
		int n = rc / (int)sizeof(struct proc_fdinfo);
		for (int i = 0; i < n; i++) {
			if (fds[i].proc_fd == 0) have0 = 1;
			if (fds[i].proc_fd == 1) have1 = 1;
			if (fds[i].proc_fd == 2) have2 = 1;
		}
		P("proc.listfds: rc_mod=%d have012=%d%d%d", rc % (int)sizeof(struct proc_fdinfo),
		    have0, have1, have2);
	}

	/* a real child process */
	child = fork();
	if (child == 0) {
		pause();
		_exit(0);
	}
	memset(buf, 0, sizeof(buf));
	rc = proc_pidpath(child, buf, sizeof(buf));
	P("proc.pidpath_child: rc_pos=%d base_eq=%d", rc > 0,
	    rc > 0 && strcmp(strrchr(buf, '/') ? strrchr(buf, '/') + 1 : buf, exebase) == 0);
	memset(&bi, 0, sizeof(bi));
	rc = proc_pidinfo(child, PROC_PIDTBSDINFO, 0, &bi, sizeof(bi));
	P("proc.child_bsdinfo: pid_eq=%d ppid_eq=%d", bi.pbi_pid == child, bi.pbi_ppid == me);
	kill(child, SIGKILL);
	waitpid(child, NULL, 0);

	/* PROC_PIDTASKALLINFO layout */
	{
		struct proc_taskallinfo ta;
		errno = 0;
		rc = proc_pidinfo(me, PROC_PIDTASKALLINFO, 0, &ta, sizeof(ta));
		P("proc.taskall: ret_eq=%d bsd_off=%d task_off=%d", rc == (int)sizeof(ta),
		    (int)offsetof(struct proc_taskallinfo, pbsd) == 0,
		    (int)offsetof(struct proc_taskallinfo, ptinfo) == (int)sizeof(struct proc_bsdinfo));
	}

	/* proc_name */
	memset(namebuf, 0, sizeof(namebuf));
	errno = 0;
	rc = proc_name(me, namebuf, sizeof(namebuf));
	P("proc.name: rc_pos=%d eq=%d errno=%d", rc > 0, rc > 0 && strcmp(namebuf, exebase) == 0, errno);
}

/* ---------------- copyfile ---------------- */

static int status_cb(int what, int stage, copyfile_state_t s, const char *src,
    const char *dst, void *ctx)
{
	(void)what; (void)stage; (void)s; (void)src; (void)dst;
	int *n = ctx;
	(*n)++;
	return COPYFILE_CONTINUE;
}

static void test_copyfile(void)
{
	int fd, rc, e;
	char src[PATH_MAX], dst[PATH_MAX];
	struct stat ds;
	struct timeval tv[2];
	char b[32];
	int n;

	snprintf(src, sizeof(src), "%s/cf_src", base);
	snprintf(dst, sizeof(dst), "%s/cf_dst", base);
	fd = open(src, O_CREAT | O_WRONLY | O_TRUNC, 0640);
	write(fd, "hello-copyfile\n", 15);
	close(fd);
	chmod(src, 0640);
	tv[0].tv_sec = 1000000000; tv[0].tv_usec = 0;
	tv[1].tv_sec = 1000000000; tv[1].tv_usec = 0;
	utimes(src, tv);
	setxattr(src, "user.c35", "xyz", 3, 0, 0);

	unlink(dst);
	errno = 0;
	rc = copyfile(src, dst, NULL, COPYFILE_ALL);
	e = errno;
	stat(dst, &ds);
	fd = open(dst, O_RDONLY);
	n = fd >= 0 ? (int)read(fd, b, sizeof(b) - 1) : -1;
	if (fd >= 0)
		close(fd);
	if (n < 0)
		n = 0;
	b[n] = 0;
	{
		char xb[32];
		ssize_t xn = getxattr(dst, "user.c35", xb, sizeof(xb), 0, 0);
		P("cf.all: rc=%d errno=%d content_eq=%d mode_eq=%d mtime_eq=%d xattr_eq=%d",
		    rc, e, strcmp(b, "hello-copyfile\n") == 0,
		    (ds.st_mode & 07777) == 0640, ds.st_mtime == 1000000000,
		    xn == 3 && memcmp(xb, "xyz", 3) == 0);
	}

	/* DATA only */
	unlink(dst);
	fd = open(dst, O_CREAT | O_WRONLY, 0600);
	close(fd);
	chmod(dst, 0600);
	errno = 0;
	rc = copyfile(src, dst, NULL, COPYFILE_DATA);
	stat(dst, &ds);
	fd = open(dst, O_RDONLY);
	n = fd >= 0 ? (int)read(fd, b, sizeof(b) - 1) : -1;
	if (fd >= 0)
		close(fd);
	if (n < 0)
		n = 0;
	b[n] = 0;
	P("cf.data: rc=%d errno=%d content_eq=%d mode_kept=%d mtime_kept=%d",
	    rc, errno, strcmp(b, "hello-copyfile\n") == 0,
	    (ds.st_mode & 07777) == 0600, ds.st_mtime != 1000000000);

	/* EXCL on existing destination */
	errno = 0;
	rc = copyfile(src, dst, NULL, COPYFILE_ALL | COPYFILE_EXCL);
	P("cf.excl: rc=%d errno=%d", rc, errno);

	/* CHECK */
	errno = 0;
	rc = copyfile(src, dst, NULL, COPYFILE_CHECK);
	P("cf.check: rc_ge0=%d errno=%d", rc >= 0, errno);

	/* missing source */
	errno = 0;
	rc = copyfile("cf_missing", dst, NULL, COPYFILE_ALL);
	P("cf.missing: rc=%d errno=%d", rc, errno);

	/* directory destination */
	mkdir("cfdir", 0755);
	errno = 0;
	rc = copyfile(src, "cfdir", NULL, COPYFILE_ALL);
	P("cf.dstdir: rc=%d errno=%d", rc, errno);

	/* state: copied byte count + status callback */
	{
		copyfile_state_t st = copyfile_state_alloc();
		int ncb = 0;
		unlink(dst);
		errno = 0;
		rc = copyfile(src, dst, st, COPYFILE_DATA);
		off_t copied = -1;
		copyfile_state_get(st, COPYFILE_STATE_COPIED, &copied);
		P("cf.state_copied: rc=%d errno=%d copied_eq=%d", rc, errno, copied == 15);

		copyfile_state_free(st);
		st = copyfile_state_alloc();
		copyfile_state_set(st, COPYFILE_STATE_STATUS_CB, (void *)status_cb);
		copyfile_state_set(st, COPYFILE_STATE_STATUS_CTX, &ncb);
		unlink(dst);
		rc = copyfile(src, dst, st, COPYFILE_DATA);
		P("cf.state_cb: rc=%d calls_pos=%d", rc, ncb > 0);
		copyfile_state_free(st);
	}

	/* UNLINK */
	errno = 0;
	rc = copyfile(src, dst, NULL, COPYFILE_DATA | COPYFILE_UNLINK);
	P("cf.unlink: rc=%d errno=%d", rc, errno);

	/* symlink source with and without NOFOLLOW_SRC */
	unlink(dst);
	symlink("cf_src", "cf_link");
	errno = 0;
	rc = copyfile("cf_link", dst, NULL, COPYFILE_ALL | COPYFILE_NOFOLLOW_SRC);
	lstat(dst, &ds);
	P("cf.nofollow_src: rc=%d errno=%d dst_is_link=%d", rc, errno, S_ISLNK(ds.st_mode));
	unlink(dst);
	errno = 0;
	rc = copyfile("cf_link", dst, NULL, COPYFILE_ALL);
	stat(dst, &ds);
	fd = open(dst, O_RDONLY);
	n = fd >= 0 ? (int)read(fd, b, sizeof(b) - 1) : -1;
	if (fd >= 0)
		close(fd);
	if (n < 0)
		n = 0;
	b[n] = 0;
	P("cf.follow_src: rc=%d errno=%d dst_is_reg=%d content_eq=%d", rc, errno,
	    S_ISREG(ds.st_mode), strcmp(b, "hello-copyfile\n") == 0);

	/* CLONE flag: works on APFS, falls back elsewhere */
	unlink(dst);
	errno = 0;
	rc = copyfile(src, dst, NULL, COPYFILE_CLONE);
	P("cf.clone: rc=%d errno=%d exists=%d", rc, errno, access(dst, F_OK) == 0);

	/* NULL paths */
	errno = 0;
	rc = copyfile(NULL, dst, NULL, COPYFILE_ALL);
	P("cf.nullsrc: rc=%d errno=%d", rc, errno);
	errno = 0;
	rc = copyfile(src, NULL, NULL, COPYFILE_ALL);
	P("cf.nulldst: rc=%d errno=%d", rc, errno);

	/* src == dst */
	errno = 0;
	rc = copyfile(src, src, NULL, COPYFILE_ALL);
	P("cf.same: rc=%d errno=%d", rc, errno);

	/* state_get of an unknown state field */
	{
		copyfile_state_t st = copyfile_state_alloc();
		int v = 0;
		errno = 0;
		rc = copyfile_state_get(st, 9999, &v);
		P("cf.state_bad: rc=%d errno=%d", rc, errno);
		copyfile_state_free(st);
	}
}

/* ---------------- clonefile ---------------- */

static void test_clonefile(void)
{
	int fd, rc, e;
	char src[PATH_MAX], dst[PATH_MAX], dst2[PATH_MAX], dstdir[PATH_MAX];
	char b[32];
	struct stat st;
	int n;

	snprintf(src, sizeof(src), "%s/cl_src", base);
	snprintf(dst, sizeof(dst), "%s/cl_dst", base);
	snprintf(dst2, sizeof(dst2), "%s/cl_dst2", base);
	snprintf(dstdir, sizeof(dstdir), "%s/cl_dir", base);
	mkdir(dstdir, 0755);
	fd = open(src, O_CREAT | O_WRONLY | O_TRUNC, 0644);
	write(fd, "clone-me\n", 9);
	close(fd);
	chmod(src, 0640);

	unlink(dst);
	errno = 0;
	rc = clonefile(src, dst, 0);
	e = errno;
	fd = open(dst, O_RDONLY);
	n = fd >= 0 ? (int)read(fd, b, sizeof(b) - 1) : -1;
	if (fd >= 0)
		close(fd);
	if (n < 0)
		n = 0;
	b[n] = 0;
	P("clone.basic: rc=%d errno=%d exists=%d content_eq=%d", rc, e,
	    stat(dst, &st) == 0, strcmp(b, "clone-me\n") == 0);

	/* destination exists */
	errno = 0;
	rc = clonefile(src, dst, 0);
	P("clone.exists: rc=%d errno=%d", rc, errno);

	/* missing source */
	unlink(dst2);
	errno = 0;
	rc = clonefile("cl_missing", dst2, 0);
	P("clone.missing_src: rc=%d errno=%d", rc, errno);

	/* clone onto a directory path */
	errno = 0;
	rc = clonefile(src, dstdir, 0);
	P("clone.dst_dir: rc=%d errno=%d", rc, errno);

	/* CLONE_NOFOLLOW on a symlink source */
	unlink(dst2);
	symlink("cl_src", "cl_link");
	errno = 0;
	rc = clonefile("cl_link", dst2, CLONE_NOFOLLOW);
	P("clone.nofollow: rc=%d errno=%d", rc, errno);
	if (rc == 0 && lstat(dst2, &st) == 0) {
		P("clone.nofollow.dst: is_link=%d", S_ISLNK(st.st_mode));
		unlink(dst2);
	}

	/* unknown flag bit */
	errno = 0;
	rc = clonefile(src, dst2, 0x40000000);
	P("clone.badflag: rc=%d errno=%d", rc, errno);
	unlink(dst2);

	/* clonefileat relative to a dirfd */
	{
		int dfd = open(".", O_RDONLY | O_DIRECTORY);
		unlink(dst2);
		errno = 0;
		rc = clonefileat(dfd, "cl_src", dfd, "cl_dst2", 0);
		P("clone.at: rc=%d errno=%d exists=%d", rc, errno, access(dst2, F_OK) == 0);
		unlink(dst2);
		errno = 0;
		rc = clonefileat(dfd, "", dfd, "cl_empty", 0);
		P("clone.at_emptysrc: rc=%d errno=%d", rc, errno);
		close(dfd);
	}

	/* fclonefileat */
	{
		int sfd = open(src, O_RDONLY);
		int dfd = open(".", O_RDONLY | O_DIRECTORY);
		unlink(dst2);
		errno = 0;
		rc = fclonefileat(sfd, dfd, "cl_dst2", 0);
		P("clone.fd: rc=%d errno=%d exists=%d", rc, errno, access(dst2, F_OK) == 0);
		unlink(dst2);
		close(sfd);
		close(dfd);
	}

	/* clone a directory */
	{
		char sdir[PATH_MAX], ddir[PATH_MAX];
		snprintf(sdir, sizeof(sdir), "%s/cl_sdir", base);
		snprintf(ddir, sizeof(ddir), "%s/cl_ddir", base);
		mkdir(sdir, 0755);
		unlink(ddir);
		errno = 0;
		rc = clonefile(sdir, ddir, 0);
		P("clone.dir: rc=%d errno=%d is_dir=%d", rc, errno,
		    stat(ddir, &st) == 0 && S_ISDIR(st.st_mode));
	}
}

/* ---------------- check mode ---------------- */

static char **
read_lines(const char *path, int *count)
{
	FILE *f = fopen(path, "r");
	char **v = NULL;
	char buf[4096];
	int n = 0, cap = 0;

	*count = 0;
	if (f == NULL)
		return NULL;
	while (fgets(buf, sizeof(buf), f)) {
		size_t l = strlen(buf);
		while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r'))
			buf[--l] = 0;
		if (n == cap) {
			cap = cap ? cap * 2 : 128;
			v = realloc(v, (size_t)cap * sizeof(*v));
		}
		v[n++] = strdup(buf);
	}
	fclose(f);
	*count = n;
	return v;
}

/* Run the full probe as a child, tee its output, and compare it as a
 * multiset against the golden file: each golden line must be matched by
 * one guest line, and every unmatched guest line is a difference.
 * A variants file ("<exact golden line>\t<reason>") turns an unmatched
 * golden line into an enumerated VARIANT: it pairs with the guest line of
 * the same check name, or is reported absent, and never counts as a diff. */
static size_t
check_name_len(const char *line)
{
	const char *c = strchr(line, ':');

	return c ? (size_t)(c - line) : strlen(line);
}

static int
match_variant(char **variants, int vcount, const char *golden,
    const char **reason)
{
	for (int i = 0; i < vcount; i++) {
		const char *line = variants[i];
		const char *tab = strchr(line, '\t');
		size_t len = tab ? (size_t)(tab - line) : strlen(line);

		if (strlen(golden) == len && strncmp(golden, line, len) == 0) {
			*reason = tab ? tab + 1 : "no reason";
			return 1;
		}
	}
	return 0;
}

static int
run_check(const char *goldenfile, const char *variantsfile)
{
	char tmpl[] = "/tmp/c35check.XXXXXX";
	char exepath[PATH_MAX];
	uint32_t sz = sizeof(exepath);
	int fd, status = 0, gcount = 0, acount = 0, diffs = 0, nvariants = 0;
	int vcount = 0;
	char **variants = NULL;
	pid_t pid;

	if (_NSGetExecutablePath(exepath, &sz) != 0) {
		P("C35-CHECK FAIL reason=exe-path");
		return 2;
	}
	char realexe[PATH_MAX];
	if (realpath(exepath, realexe) != NULL)
		snprintf(exepath, sizeof(exepath), "%s", realexe);
	char **golden = read_lines(goldenfile, &gcount);
	if (golden == NULL || gcount == 0) {
		P("C35-CHECK FAIL reason=golden-unreadable file=%s", goldenfile);
		return 2;
	}
	if (variantsfile != NULL && *variantsfile != '\0') {
		variants = read_lines(variantsfile, &vcount);
		if (variants == NULL) {
			P("C35-CHECK FAIL reason=variants-unreadable file=%s",
			    variantsfile);
			return 2;
		}
	}
	fd = mkstemp(tmpl);
	if (fd < 0) {
		P("C35-CHECK FAIL reason=mkstemp errno=%d", errno);
		return 2;
	}
	pid = fork();
	if (pid == 0) {
		dup2(fd, STDOUT_FILENO);
		close(fd);
		execl(exepath, exepath, (char *)NULL);
		_exit(127);
	}
	close(fd);
	waitpid(pid, &status, 0);

	char **actual = read_lines(tmpl, &acount);
	unlink(tmpl);
	if (actual == NULL) {
		P("C35-CHECK FAIL reason=no-output status=%d", status);
		return 2;
	}
	for (int i = 0; i < acount; i++)
		P("%s", actual[i]);

	int *used = calloc((size_t)acount, sizeof(int));
	for (int i = 0; i < gcount; i++) {
		int hit = -1;
		for (int j = 0; j < acount; j++)
			if (!used[j] && strcmp(golden[i], actual[j]) == 0) {
				hit = j;
				break;
			}
		if (hit >= 0) {
			used[hit] = 1;
			continue;
		}
		const char *reason = NULL;
		if (match_variant(variants, vcount, golden[i], &reason)) {
			size_t nl = check_name_len(golden[i]);
			int vhit = -1;

			for (int j = 0; j < acount; j++)
				if (!used[j] && check_name_len(actual[j]) == nl &&
				    strncmp(actual[j], golden[i], nl) == 0 &&
				    actual[j][nl] == ':') {
					vhit = j;
					break;
				}
			if (vhit >= 0) {
				used[vhit] = 1;
				P("C35-VARIANT %s [%s]", actual[vhit], reason);
			} else {
				P("C35-VARIANT absent %.*s [%s]", (int)nl,
				    golden[i], reason);
			}
			nvariants++;
			continue;
		}
		P("C35-DIFF missing: %s", golden[i]);
		diffs++;
	}
	for (int j = 0; j < acount; j++)
		if (!used[j]) {
			P("C35-DIFF guest-only: %s", actual[j]);
			diffs++;
		}
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		P("C35-DIFF child-status: %d", status);
		diffs++;
	}
	if (diffs == 0)
		P("C35-CHECK PASS n=%d variants=%d", gcount, nvariants);
	else
		P("C35-CHECK FAIL diffs=%d golden=%d guest=%d", diffs,
		    gcount, acount);
	return diffs == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
	if (argc > 2 && strcmp(argv[1], "--check") == 0)
		return run_check(argv[2], argc > 3 ? argv[3] : NULL);
	if (argc > 1 && strcmp(argv[1], "report") == 0)
		return child_report(argc, argv);
	if (argc > 1 && strcmp(argv[1], "lock") == 0)
		return child_lock(argc, argv);

	uint32_t sz = sizeof(exe);
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		printf("exe-path-fail\n");
		return 2;
	}
	char real[PATH_MAX];
	if (realpath(exe, real))
		snprintf(exe, sizeof(exe), "%s", real);

	/* deterministic fd table: only 0-2 (and the test fds we manage) */
	for (int fd = 3; fd < 64; fd++)
		close(fd);

	const char *work = getenv("C35_WORKDIR");
	if (!work || !*work)
		work = "/tmp/c35work";
	rm_rf(work);
	if (mkdir(work, 0755) != 0 && errno != EEXIST) {
		printf("mkdir-fail errno=%d\n", errno);
		return 2;
	}
	if (realpath(work, base) == NULL) {
		printf("base-fail\n");
		return 2;
	}
	if (chdir(base) != 0) {
		printf("chdir-fail\n");
		return 2;
	}

	P("C35-BEGIN");
	test_realpath();
	test_fcntl();
	test_getattrlist();
	test_bulk();
	test_proc();
	test_copyfile();
	test_clonefile();
	test_spawn();
	P("C35-END rc=0");
	return 0;
}
