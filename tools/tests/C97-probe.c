/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C97 differential probe: residual libsystem_kernel/c/darwin/malloc surface.
 * Same source runs on the macOS host and in the ravynOS guest; output is
 * deterministic and normalized (no pointers, pids, times or paths).
 *   C97-probe            emit all check lines
 *   C97-probe --check <golden> [variants]
 */
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <glob.h>
#include <libgen.h>
#include <limits.h>
#include <locale.h>
#include <math.h>
#include <regex.h>
#include <signal.h>
#include <search.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/attr.h>
#include <dirent.h>
#include <sys/event.h>
#include <sys/mman.h>
#include <sys/param.h>
#include <sys/poll.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>

#include <libproc.h>
#include <mach/mach.h>
#include <mach/mach_error.h>
#include <mach/mach_time.h>
#include <mach/semaphore.h>
#include <malloc/malloc.h>

/* private but stable libsystem_darwin SPIs (see os/variant_private.h) */
extern bool os_variant_has_internal_content(const char *);
extern bool os_variant_has_internal_diagnostics(const char *);
extern bool os_variant_has_internal_ui(const char *);
extern bool os_variant_allows_internal_security_policies(const char *);
extern bool os_variant_has_factory_content(const char *);
extern bool os_variant_is_darwinos(const char *);
extern bool os_variant_uses_ephemeral_storage(const char *);
extern bool os_variant_is_recovery(const char *);
extern bool os_variant_is_basesystem(void);
extern bool os_variant_allows_security_research(void);

static char root[PATH_MAX];

static void
mkpath(char *out, size_t n, const char *name)
{
	snprintf(out, n, "%s/%s", root, name);
}

static int
wrfile(const char *path, const void *buf, size_t len)
{
	int fd = open(path, O_CREAT | O_TRUNC | O_WRONLY, 0600);
	if (fd < 0)
		return -1;
	ssize_t r = write(fd, buf, len);
	int e = (r == (ssize_t)len) ? 0 : -1;
	close(fd);
	return e;
}

static void
k_fd_io(void)
{
	int fds[2], r = pipe(fds);
	int w = -1, rd = -1, c1 = -1, c2 = -1, rev = -1;
	if (r == 0) {
		w = write(fds[1], "abcd", 4);
		struct pollfd p = { .fd = fds[0], .events = POLLIN };
		poll(&p, 1, 0);
		rev = (p.revents == POLLIN);
		char b[8] = {0};
		rd = read(fds[0], b, sizeof(b));
		c1 = close(fds[0]);
		c2 = close(fds[1]);
	}
	printf("k.pipe=%d,%d,%d,%d,%d,%d\n", r, w, rev, rd, c1, c2);
	printf("k.poll_empty=%d\n", poll(NULL, 0, 0));

	int fds2[2];
	if (pipe(fds2) == 0) {
		fd_set rf;
		FD_ZERO(&rf);
		FD_SET(fds2[0], &rf);
		struct timeval tv = {0, 0};
		write(fds2[1], "x", 1);
		int s = select(fds2[0] + 1, &rf, NULL, NULL, &tv);
		printf("k.select=%d,%d\n", s, FD_ISSET(fds2[0], &rf) != 0);
		close(fds2[0]);
		close(fds2[1]);
	} else {
		printf("k.select=-1,0\n");
	}
}

static void
k_kqueue(void)
{
	int fds[2];
	if (pipe(fds) != 0) {
		printf("k.kqueue=-1,-1,-1,0,0\n");
		return;
	}
	int kq = kqueue();
	struct kevent ev;
	EV_SET(&ev, fds[0], EVFILT_READ, EV_ADD, 0, 0, NULL);
	int r1 = kevent(kq, &ev, 1, NULL, 0, NULL);
	write(fds[1], "abcd", 4);
	struct kevent out;
	struct timespec ts = {2, 0};
	memset(&out, 0, sizeof(out));
	int r2 = kevent(kq, NULL, 0, &out, 1, &ts);
	printf("k.kqueue=%d,%d,%d,%d,%d\n", kq >= 0, r1, r2,
	    out.filter == EVFILT_READ, (int)out.data);
	close(kq);
	close(fds[0]);
	close(fds[1]);
}

static void
k_fcntl(void)
{
	char p[PATH_MAX], got[PATH_MAX] = {0};
	mkpath(p, sizeof(p), "f");
	wrfile(p, "0123456789", 10);
	int fd = open(p, O_RDONLY);
	if (fd < 0) {
		printf("k.fcntl=-1,-1,-1,-1,-1\n");
		return;
	}
	int fd0 = fcntl(fd, F_GETFD);
	int set = fcntl(fd, F_SETFD, FD_CLOEXEC);
	int fd1 = fcntl(fd, F_GETFD);
	int fl = fcntl(fd, F_GETFL);
	int dup = fcntl(fd, F_DUPFD, 100);
	int gp = fcntl(fd, F_GETPATH, got);
	int tail = (gp == 0) && (strlen(got) >= 2) &&
	    (strcmp(got + strlen(got) - 2, "/f") == 0);
	printf("k.fcntl=%d,%d,%d,%d,%d,%d,%d\n", fd0, set, fd1,
	    fl & O_ACCMODE, dup >= 100, gp, tail);
	if (dup >= 0)
		close(dup);
	close(fd);
}

static void
k_stat(void)
{
	char p[PATH_MAX], l[PATH_MAX];
	mkpath(p, sizeof(p), "f");
	wrfile(p, "0123456789", 10);
	truncate(p, 1234);
	chmod(p, 0640);
	mkpath(l, sizeof(l), "sl");
	unlink(l);
	symlink("f", l);

	struct stat st, fst, lst, ast;
	int r1 = stat(p, &st);
	int fd = open(p, O_RDONLY);
	int r2 = fstat(fd, &fst);
	close(fd);
	int r3 = lstat(l, &lst);
	int r4 = stat(l, &ast);
	int r5 = fstatat(AT_FDCWD, p, &st, 0);
	printf("k.stat=%d,%d,%d,%d,%d\n", r1, r2, r3, r4, r5);
	printf("k.stat_size=%lld,%lld,%d\n", (long long)st.st_size,
	    (long long)fst.st_size, S_ISREG(st.st_mode) != 0);
	printf("k.stat_mode=%o,%o\n", st.st_mode & 07777, fst.st_mode & 07777);
	printf("k.stat_meta=%d,%d,%d,%d\n", st.st_nlink == 1,
	    st.st_blocks > 0, st.st_dev != 0, st.st_ino != 0);
	printf("k.stat_link=%d,%d,%d\n", S_ISLNK(lst.st_mode) != 0,
	    S_ISREG(ast.st_mode) != 0, (int)lst.st_size);
	char lb[64] = {0};
	ssize_t lr = readlink(l, lb, sizeof(lb));
	printf("k.stat_readlink=%d,%s\n", (int)lr, lb);

	errno = 0;
	int e1 = stat("/nonexistent-c97-x", &st);
	int n1 = errno;
	errno = 0;
	int e2 = stat(NULL, &st);
	int n2 = errno;
	errno = 0;
	int e3 = fstat(-1, &st);
	int n3 = errno;
	printf("k.stat_errno=%d,%d,%d,%d,%d,%d\n", e1, n1, e2, n2, e3, n3);

	errno = 0;
	int d = open(root, O_WRONLY);
	int nd = errno;
	int dr = open(root, O_RDONLY);
	char c;
	errno = 0;
	ssize_t rr = dr >= 0 ? read(dr, &c, 1) : -2;
	int nr = errno;
	printf("k.dirio=%d,%d,%d,%lld,%d\n", d, nd, dr >= 0, (long long)rr, nr);
	if (dr >= 0)
		close(dr);
}

static void
k_at(void)
{
	char d[PATH_MAX];
	mkpath(d, sizeof(d), "at");
	mkdir(d, 0700);
	int dfd = open(d, O_RDONLY | O_DIRECTORY);
	int fd = openat(dfd, "a", O_CREAT | O_WRONLY, 0600);
	int fr = renameat(dfd, "a", dfd, "b");
	int ur = unlinkat(dfd, "b", 0);
	int mr = mkdirat(dfd, "sub", 0700);
	int er = unlinkat(dfd, "missing", 0);
	int en = errno;
	int rr = unlinkat(dfd, "sub", AT_REMOVEDIR);
	printf("k.at=%d,%d,%d,%d,%d,%d,%d,%d\n", dfd >= 0, fd >= 0, fr, ur,
	    mr, er, en, rr);
	if (fd >= 0)
		close(fd);
	if (dfd >= 0)
		close(dfd);
}

static void
k_dirent(void)
{
	char d[PATH_MAX], p[PATH_MAX];
	mkpath(d, sizeof(d), "dir");
	mkdir(d, 0700);
	mkpath(p, sizeof(p), "dir/x1");
	wrfile(p, "1", 1);
	mkpath(p, sizeof(p), "dir/x2");
	wrfile(p, "2", 1);
	DIR *dp = opendir(d);
	int names = 0, types = 0;
	long pos = -1, pos2 = -1;
	struct dirent *de;
	if (dp) {
		while ((de = readdir(dp)) != NULL) {
			if (strncmp(de->d_name, "x", 1) == 0) {
				names++;
				if (de->d_type == DT_REG)
					types++;
			}
			if (pos < 0 && strcmp(de->d_name, "x1") == 0)
				pos = telldir(dp);
		}
		if (pos >= 0) {
			seekdir(dp, pos);
			de = readdir(dp);
			pos2 = de ? strcmp(de->d_name, "x2") : -2;
		}
		rewinddir(dp);
		int again = 0;
		while ((de = readdir(dp)) != NULL)
			if (strncmp(de->d_name, "x", 1) == 0)
				again++;
		closedir(dp);
		printf("k.dirent=%d,%d,%d,%ld,%d\n", names, types, pos >= 0,
		    pos2, again);
	} else {
		printf("k.dirent=-1,-1,-1,-1,-1\n");
	}
}

static void
k_attrlist(void)
{
	char p[PATH_MAX];
	mkpath(p, sizeof(p), "f");
	struct attrlist al;
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_NAME | ATTR_CMN_OBJTYPE | ATTR_CMN_MODTIME;
	char buf[1024];
	int r1 = getattrlist(p, &al, buf, sizeof(buf), 0);
	int len = 0, objok = 0;
	if (r1 == 0) {
		attribute_set_t *ret =
		    (attribute_set_t *)(buf + sizeof(uint32_t));
		len = (int)((uint32_t *)buf)[0];
		objok = (ret->commonattr & ATTR_CMN_OBJTYPE) != 0;
	}
	int fd = open(p, O_RDONLY);
	int r2 = fd >= 0 ? fgetattrlist(fd, &al, buf, sizeof(buf), 0) : -1;
	if (fd >= 0)
		close(fd);
	errno = 0;
	int r3 = getattrlist("/nonexistent-c97-x", &al, buf, sizeof(buf), 0);
	int n3 = errno;

	char d[PATH_MAX];
	mkpath(d, sizeof(d), "dir");
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME |
	    ATTR_CMN_OBJTYPE;
	int dfd = open(d, O_RDONLY | O_DIRECTORY);
	int count = 0, eof = -2;
	if (dfd >= 0) {
		for (int pass = 0; pass < 3; pass++) {
			char big[8192];
			int n = getattrlistbulk(dfd, &al, big, sizeof(big), 0);
			if (pass == 0)
				count = n;
			if (n == 0) {
				eof = pass;
				break;
			}
		}
		close(dfd);
	}
	printf("k.attrlist=%d,%d,%d,%d,%d,%d,%d\n", r1, len > 0, objok, r2,
	    r3, n3, count);
	printf("k.attrlistbulk_eof=%d\n", eof);
}

static void
k_mach_time(void)
{
	mach_timebase_info_data_t tb = {0, 0};
	kern_return_t kr = mach_timebase_info(&tb);
	uint64_t a = mach_absolute_time();
	uint64_t c = mach_continuous_time();
	kern_return_t w = mach_wait_until(a + 1000000);
	uint64_t a2 = mach_absolute_time();
	printf("k.mach_time=%d,%d,%d,%d,%d,%d\n", kr == KERN_SUCCESS,
	    tb.numer > 0, tb.denom > 0, a > 0, c >= a, w == KERN_SUCCESS);
	printf("k.mach_time_delta=%d\n", a2 > a);
}

static void
k_mach_error(void)
{
	printf("k.mach_error=%s|%s|%s\n",
	    mach_error_string(KERN_SUCCESS),
	    mach_error_string(KERN_INVALID_ARGUMENT),
	    mach_error_string(MACH_SEND_INVALID_DEST));
}

static void
k_mach_ports(void)
{
	semaphore_t sem = MACH_PORT_NULL;
	kern_return_t c = semaphore_create(mach_task_self(), &sem,
	    SYNC_POLICY_FIFO, 0);
	kern_return_t s = semaphore_signal(sem);
	kern_return_t w = semaphore_wait(sem);
	kern_return_t d = semaphore_destroy(mach_task_self(), sem);

	mach_port_t port = MACH_PORT_NULL;
	kern_return_t a = mach_port_allocate(mach_task_self(),
	    MACH_PORT_RIGHT_RECEIVE, &port);
	kern_return_t i = mach_port_insert_right(mach_task_self(), port, port,
	    MACH_MSG_TYPE_MAKE_SEND);
	kern_return_t dd = mach_port_deallocate(mach_task_self(), port);
	kern_return_t x = mach_port_destroy(mach_task_self(), port);

	mach_port_t th = mach_thread_self();
	kern_return_t td = mach_port_deallocate(mach_task_self(), th);

	printf("k.mach_ports=%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
	    c == KERN_SUCCESS, s == KERN_SUCCESS, w == KERN_SUCCESS,
	    d == KERN_SUCCESS, a == KERN_SUCCESS, i == KERN_SUCCESS,
	    dd == KERN_SUCCESS, x == KERN_SUCCESS, th != MACH_PORT_NULL,
	    td == KERN_SUCCESS);
}

static void
k_task_info(void)
{
	struct mach_task_basic_info info;
	mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
	kern_return_t kr = task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
	    (task_info_t)&info, &count);
	mach_msg_type_number_t badcount = 0;
	kern_return_t bad = task_info(mach_task_self(), 9999,
	    (task_info_t)&info, &badcount);
	printf("k.task_info=%d,%d,%d,%d,%d\n", kr == KERN_SUCCESS,
	    count == MACH_TASK_BASIC_INFO_COUNT, info.resident_size > 0,
	    info.virtual_size > 0, bad == KERN_INVALID_ARGUMENT);
}

static void
k_spawn_attrs(void)
{
	posix_spawnattr_t attr;
	int rc = posix_spawnattr_init(&attr);
	short flags = -1;
	int r1 = posix_spawnattr_getflags(&attr, &flags);
	int r2 = posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP |
	    POSIX_SPAWN_SETSIGDEF);
	short flags2 = -1;
	int r3 = posix_spawnattr_getflags(&attr, &flags2);
	pid_t pg = -1;
	int r4 = posix_spawnattr_setpgroup(&attr, 7);
	int r5 = posix_spawnattr_getpgroup(&attr, &pg);
	sigset_t mask, omask;
	sigemptyset(&mask);
	sigaddset(&mask, SIGUSR1);
	int r6 = posix_spawnattr_setsigmask(&attr, &mask);
	int r7 = posix_spawnattr_getsigmask(&attr, &omask);
	sigset_t def, odef;
	sigemptyset(&def);
	sigaddset(&def, SIGTERM);
	int r8 = posix_spawnattr_setsigdefault(&attr, &def);
	int r9 = posix_spawnattr_getsigdefault(&attr, &odef);
	cpu_type_t types[4] = {0}, otypes[4] = {0};
	cpu_subtype_t subs[4] = {0}, osubs[4] = {0};
	size_t n = 0, on = 0;
	int r10 = posix_spawnattr_getarchpref_np(&attr, 4, otypes, osubs, &on);
	int r11 = posix_spawnattr_setarchpref_np(&attr, 2, types, subs, &n);
	int r12 = posix_spawnattr_getarchpref_np(&attr, 4, otypes, osubs, &on);
	int r13 = posix_spawnattr_destroy(&attr);

	posix_spawn_file_actions_t fa;
	int f1 = posix_spawn_file_actions_init(&fa);
	int f2 = posix_spawn_file_actions_addopen(&fa, 7, "/dev/null",
	    O_RDONLY, 0);
	int f3 = posix_spawn_file_actions_addclose(&fa, 8);
	int f4 = posix_spawn_file_actions_adddup2(&fa, 1, 2);
	int f5 = posix_spawn_file_actions_addchdir_np(&fa, "/tmp");
	int f6 = posix_spawn_file_actions_destroy(&fa);

	printf("k.spawn_attrs=%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
	    rc, r1, flags, r2, r3, flags2 == (POSIX_SPAWN_SETPGROUP |
	    POSIX_SPAWN_SETSIGDEF), r4, r5, pg, r6, r7,
	    sigismember(&omask, SIGUSR1), r8, r9,
	    sigismember(&odef, SIGTERM), r10, on > 0, r11, r12,
	    r13 + f1 + f2 + f3 + f4 + f5 + f6);
}

static void
k_spawn_exec(void)
{
	pid_t pid = -1;
	char *argv[] = { (char *)"sh", (char *)"-c", (char *)"exit 7", NULL };
	char *envp[] = { (char *)"PATH=/usr/bin:/bin", NULL };
	int rc = posix_spawn(&pid, "/bin/sh", NULL, NULL, argv, envp);
	int st = -1;
	if (rc == 0)
		waitpid(pid, &st, 0);
	printf("k.spawn_exec=%d,%d,%d\n", rc, WIFEXITED(st),
	    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	pid = -1;
	rc = posix_spawn(&pid, "/nonexistent-c97-x", NULL, NULL, argv, envp);
	printf("k.spawn_missing=%d\n", rc);
	pid = -1;
	rc = posix_spawnp(&pid, "sh", NULL, NULL, argv, envp);
	st = -1;
	if (rc == 0)
		waitpid(pid, &st, 0);
	printf("k.spawnp=%d,%d\n", rc, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

static void
k_proc(void)
{
	char buf[PROC_PIDPATHINFO_MAXSIZE] = {0};
	int n = proc_pidpath(getpid(), buf, sizeof(buf));
	int tail = n > 0 && strstr(buf, "C97") != NULL;
	char b1[PROC_PIDPATHINFO_MAXSIZE] = {0};
	int n1 = proc_pidpath(1, b1, sizeof(b1));
	struct proc_taskinfo ti;
	memset(&ti, 0, sizeof(ti));
	int pi = proc_pidinfo(getpid(), PROC_PIDTASKINFO, 0, &ti, sizeof(ti));
	printf("k.proc=%d,%d,%d,%d,%d\n", n > 0, tail, n1 > 0,
	    pi == (int)sizeof(ti), ti.pti_resident_size > 0);
}

static void
k_mmap(void)
{
	size_t len = 8192;
	void *p = mmap(NULL, len, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	int ok = p != MAP_FAILED;
	int w = 0, mp = -1, rd = 0, mu = -1;
	if (ok) {
		memset(p, 0x5a, len);
		w = ((unsigned char *)p)[len - 1] == 0x5a;
		mp = mprotect(p, len, PROT_READ);
		rd = ((unsigned char *)p)[0] == 0x5a;
		mu = munmap(p, len);
	}
	printf("k.mmap=%d,%d,%d,%d,%d\n", ok, w, mp, rd, mu);
}

static void
k_statfs(void)
{
	struct statfs sf;
	int r = statfs("/", &sf);
	struct statfs many[8];
	int n = getfsstat(many, sizeof(many), MNT_NOWAIT);
	printf("k.statfs=%d,%d,%d,%d,%d\n", r, sf.f_bsize > 0,
	    sf.f_iosize > 0, sf.f_blocks > 0, n > 0);
}

static void
k_time(void)
{
	struct timeval tv;
	int g = gettimeofday(&tv, NULL);
	struct timespec ts;
	int c = clock_gettime(CLOCK_REALTIME, &ts);
	printf("k.time=%d,%d,%d,%d\n", g, tv.tv_sec > 0, c, ts.tv_sec > 0);
}

static void
c_base(void)
{
	const char *paths[] = { "/usr/lib/libx.dylib", "/", "foo", "a/b/",
	    "//" };
	for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
		char tb[PATH_MAX] = {0}, td[PATH_MAX] = {0};
		char *br = basename_r(paths[i], tb);
		char *dr = dirname_r(paths[i], td);
		printf("c.basename.%zu=%s|%s|%s|%s\n", i,
		    br ? tb : "(null)", dr ? td : "(null)",
		    basename((char *)paths[i]) ?: "(null)",
		    dirname((char *)paths[i]) ?: "(null)");
	}
}

static void
c_temp(void)
{
	char t1[PATH_MAX], t2[PATH_MAX], t3[PATH_MAX], t4[PATH_MAX];
	snprintf(t1, sizeof(t1), "%s/t1XXXXXX", root);
	snprintf(t2, sizeof(t2), "%s/t2XXXXXX", root);
	snprintf(t3, sizeof(t3), "%s/t3XXXXXXzz", root);
	snprintf(t4, sizeof(t4), "%s/t4XXXXX", root);
	int fd1 = mkstemp(t1);
	int fd2 = mkostemp(t2, O_CLOEXEC);
	int fd3 = mkostemps(t3, 2, 0);
	int fd4 = mkstemp(t4);
	struct stat st;
	int m1 = fd1 >= 0 ? fstat(fd1, &st) : -1;
	int clo = fd2 >= 0 ? fcntl(fd2, F_GETFD) : -1;
	int exists = access(t1, F_OK) == 0;
	int nox = strcmp(t1 + strlen(t1) - 6, "XXXXXX") != 0 &&
	    strcmp(t2 + strlen(t2) - 6, "XXXXXX") != 0;
	int suffix = strcmp(t3 + strlen(t3) - 2, "zz") == 0;
	printf("c.mkstemp=%d,%d,%d,%d,%d,%o,%d,%d,%d\n", fd1 >= 0, fd2 >= 0,
	    fd3 >= 0, fd4, m1, st.st_mode & 07777, clo, exists, nox);
	printf("c.mkstemp_suffix=%d\n", suffix);
	if (fd1 >= 0)
		close(fd1);
	if (fd2 >= 0)
		close(fd2);
	if (fd3 >= 0)
		close(fd3);

	char dt[PATH_MAX];
	snprintf(dt, sizeof(dt), "%s/dXXXXXX", root);
	char *dd = mkdtemp(dt);
	printf("c.mkdtemp=%d,%d\n", dd != NULL, dd ? access(dt, F_OK) == 0 : 0);
}

static void
c_entropy(void)
{
	unsigned char buf[16] = {0};
	int r = getentropy(buf, sizeof(buf));
	int nz = 0;
	for (size_t i = 0; i < sizeof(buf); i++)
		nz |= buf[i];
	errno = 0;
	unsigned char big[257];
	int r2 = getentropy(big, sizeof(big));
	printf("c.getentropy=%d,%d,%d,%d\n", r, nz != 0, r2, errno);
}

static void
c_misc(void)
{
	char a[4] = "abc", b[4] = "abd";
	printf("c.timingsafe=%d,%d,%d\n", timingsafe_bcmp(a, a, 3),
	    timingsafe_bcmp(a, b, 3) != 0, timingsafe_bcmp(a, b, 0));

	struct timespec res, t1, t2;
	int rr = clock_getres(CLOCK_REALTIME, &res);
	int r1 = clock_gettime(CLOCK_MONOTONIC, &t1);
	int r2 = clock_gettime(CLOCK_MONOTONIC, &t2);
	errno = 0;
	int r3 = clock_gettime((clockid_t)-12345, &t1);
	printf("c.clock=%d,%d,%d,%d,%d,%d\n", rr, res.tv_sec >= 0,
	    r1, r2, t2.tv_sec > t1.tv_sec || t2.tv_nsec >= t1.tv_nsec,
	    r3 == -1 && errno == EINVAL);
}

static void
c_strerror(void)
{
	int errs[] = { ENOENT, EBADF, EEXIST, EINVAL, ENOMEM, EAGAIN, EPIPE,
	    ETIMEDOUT, ECANCELED, ENOTSUP, 9999 };
	for (size_t i = 0; i < sizeof(errs) / sizeof(errs[0]); i++)
		printf("c.strerror.%d=%s\n", errs[i], strerror(errs[i]));

	char buf[256] = {0};
	int r = strerror_r(ENOENT, buf, sizeof(buf));
	printf("c.strerror_r=%d,%s\n", r, buf);
	char tiny[4] = {0};
	errno = 0;
	int r2 = strerror_r(ENOENT, tiny, sizeof(tiny));
	printf("c.strerror_r_tiny=%d,%d\n", r2, errno);
}

static void
c_printf(void)
{
	char b[512];
	snprintf(b, sizeof(b), "%.3a", 0.1);
	printf("c.printf.a=%s\n", b);
	snprintf(b, sizeof(b), "%a", 1.0);
	printf("c.printf.a1=%s\n", b);
	snprintf(b, sizeof(b), "%e|%g|%f", 1e300, 1e-300, 1e-7);
	printf("c.printf.eg=%s\n", b);
	snprintf(b, sizeof(b), "%f|%e|%g", INFINITY, -INFINITY, NAN);
	printf("c.printf.inf=%s\n", b);
	snprintf(b, sizeof(b), "%#x|%+05d|%lld|%zu", 255, 42, -7LL,
	    (size_t)123);
	printf("c.printf.int=%s\n", b);
	snprintf(b, sizeof(b), "%*.*s", 6, 3, "abcdef");
	printf("c.printf.star=%s\n", b);
	snprintf(b, sizeof(b), "%ls|%lc", L"wide", (wint_t)L'Z');
	printf("c.printf.wide=%s\n", b);
	errno = ENOENT;
	snprintf(b, sizeof(b), "%m");
	printf("c.printf.m=%s\n", b);
	snprintf(b, sizeof(b), "%.0d|%.0f", 0, 0.0);
	printf("c.printf.zero=%s\n", b);
}

static void
c_strtod(void)
{
	char *end = NULL;
	double d1 = strtod("0x1.8p1", &end);
	double d2 = strtod("  12.5xyz", &end);
	long off = end ? (long)(end - "  12.5xyz") : -1;
	errno = 0;
	double d3 = strtod("1e309", &end);
	int er = errno;
	double d4 = strtod("nan(123)", &end);
	float f1 = strtof("0x1p-1", &end);
	long double ld = strtold("0x1.8p1", &end);
	printf("c.strtod=%g,%g,%ld,%d,%g,%d,%d,%g,%Lg\n", d1, d2, off,
	    isnan(d3) || isinf(d3), d3, er == ERANGE, isnan(d4), (double)f1,
	    ld);
}

static void
c_locale(void)
{
	char *l = setlocale(LC_ALL, "C");
	printf("c.locale=%s\n", l ? l : "(null)");
	struct lconv *lc = localeconv();
	printf("c.localeconv=%s|%s|%s\n", lc->decimal_point, lc->thousands_sep,
	    lc->grouping);
	setlocale(LC_ALL, "");
	char *cur = setlocale(LC_ALL, NULL);
	printf("c.locale_restore=%d\n", cur != NULL);
	setlocale(LC_ALL, "C");
}

static void
c_time(void)
{
	setenv("TZ", "UTC0", 1);
	tzset();
	time_t t = 1000000000;
	struct tm gt, lt;
	gmtime_r(&t, &gt);
	localtime_r(&t, &lt);
	char b[128];
	strftime(b, sizeof(b), "%Y-%m-%dT%H:%M:%S%z", &gt);
	char b2[128];
	strftime(b2, sizeof(b2), "%Y-%m-%dT%H:%M:%S%z", &lt);
	time_t m = mktime(&gt);
	time_t g = timegm(&gt);
	printf("c.time=%d-%d-%d %d:%d:%d|%s|%s|%ld,%ld\n", gt.tm_year,
	    gt.tm_mon, gt.tm_mday, gt.tm_hour, gt.tm_min, gt.tm_sec, b, b2,
	    (long)(m - t), (long)(g - t));
	unsetenv("TZ");
	tzset();
}

static void
c_regex(void)
{
	regex_t re;
	int rc = regcomp(&re, "^ab[[:digit:]]+$", REG_EXTENDED);
	regmatch_t mt[2];
	int m1 = rc == 0 ? regexec(&re, "ab123", 2, mt, 0) : -1;
	int m2 = rc == 0 ? regexec(&re, "ab", 2, mt, 0) : -1;
	char eb[128] = {0};
	if (rc == 0)
		regerror(REG_NOMATCH, &re, eb, sizeof(eb));
	printf("c.regex=%d,%d,%lld,%lld,%d,%s\n", rc, m1, (long long)mt[0].rm_so,
	    (long long)mt[0].rm_eo, m2, eb);
	if (rc == 0)
		regfree(&re);
}

static void
c_fnmatch(void)
{
	printf("c.fnmatch=%d,%d,%d,%d\n",
	    fnmatch("*.txt", "a.txt", 0),
	    fnmatch("*.txt", "a.c", 0),
	    fnmatch("[a-c]?", "b1", 0),
	    fnmatch("*.TXT", "a.txt", FNM_CASEFOLD));
}

static void
c_glob(void)
{
	char d[PATH_MAX];
	mkpath(d, sizeof(d), "glob");
	mkdir(d, 0700);
	char p[PATH_MAX];
	mkpath(p, sizeof(p), "glob/b.txt");
	wrfile(p, "b", 1);
	mkpath(p, sizeof(p), "glob/a.txt");
	wrfile(p, "a", 1);
	char pat[PATH_MAX];
	snprintf(pat, sizeof(pat), "%s/glob/*.txt", root);
	glob_t g;
	int r = glob(pat, 0, NULL, &g);
	printf("c.glob=%d,%zu", r, r == 0 ? g.gl_pathc : 0);
	if (r == 0) {
		for (size_t i = 0; i < g.gl_pathc; i++)
			printf(",%c", g.gl_pathv[i][strlen(g.gl_pathv[i]) - 5]);
	}
	printf("\n");
	globfree(&g);
	snprintf(pat, sizeof(pat), "%s/glob/zz*", root);
	int r2 = glob(pat, 0, NULL, &g);
	printf("c.glob_nomatch=%d\n", r2 == GLOB_NOMATCH);
	globfree(&g);
}

static int
cmp_int(const void *a, const void *b)
{
	return *(const int *)a - *(const int *)b;
}

static void
c_search(void)
{
	int v[5] = { 5, 1, 4, 2, 3 };
	qsort(v, 5, sizeof(int), cmp_int);
	int key = 4;
	int *f = bsearch(&key, v, 5, sizeof(int), cmp_int);
	int key2 = 9;
	int *f2 = bsearch(&key2, v, 5, sizeof(int), cmp_int);
	printf("c.qsort=%d,%d,%d,%d,%d\n", v[0], v[4], f != NULL, f2 == NULL,
	    f ? *f : -1);

	void *tr = NULL;
	int vals[3] = { 30, 10, 20 };
	for (int i = 0; i < 3; i++)
		tsearch(&vals[i], &tr, cmp_int);
	int k = 20;
	int *tf = tfind(&k, &tr, cmp_int);
	int found = tf && *tf == 20;
	int k2 = 40;
	int miss = tfind(&k2, &tr, cmp_int) == NULL;
	printf("c.tsearch=%d,%d\n", found, miss);
}

static void
c_getopt(void)
{
	char *argv[] = { (char *)"prog", (char *)"-a", (char *)"-b",
	    (char *)"val", NULL };
	int argc = 4;
	optind = 1;
	int c1 = getopt(argc, argv, "ab:");
	char *o1 = optarg;
	int c2 = getopt(argc, argv, "ab:");
	char *o2 = optarg;
	int c3 = getopt(argc, argv, "ab:");
	printf("c.getopt=%c,%c,%s,%d\n", c1, c2, o2 ? o2 : "(null)", c3);
	(void)o1;
}

static void
c_path(void)
{
	char buf[PATH_MAX] = {0};
	size_t n = confstr(_CS_PATH, buf, sizeof(buf));
	long pm = pathconf("/", _PC_PATH_MAX);
	long nm = pathconf("/", _PC_NAME_MAX);
	printf("c.path=%zu,%s,%ld,%ld\n", n, buf, pm, nm);
}

static void
c_utimens(void)
{
	char p[PATH_MAX];
	mkpath(p, sizeof(p), "ut");
	wrfile(p, "x", 1);
	int fd = open(p, O_RDONLY);
	struct timespec ts[2] = { { 1000000000, 123456789 },
	    { 1100000000, 987654321 } };
	int r = futimens(fd, ts);
	struct stat st;
	fstat(fd, &st);
	int keep = 0;
	struct timespec ts2[2] = { { 0, UTIME_OMIT }, { 0, UTIME_NOW } };
	int r2 = futimens(fd, ts2);
	struct stat st2;
	fstat(fd, &st2);
	keep = st2.st_atime == st.st_atime;
	printf("c.utimens=%d,%lld,%lld,%d,%d\n", r,
	    (long long)st.st_mtime, (long long)st.st_mtimespec.tv_nsec, r2,
	    keep);
	close(fd);
}

static void
c_system(void)
{
	int r = system("exit 3");
	int f = fork();
	if (f == 0)
		_exit(5);
	int st = -1;
	if (f > 0)
		waitpid(f, &st, 0);
	printf("c.system=%d,%d,%d\n", r >> 8, WIFEXITED(st),
	    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

static void
c_sysctl(void)
{
	char ost[64] = {0};
	size_t n = sizeof(ost);
	int r = sysctlbyname("kern.ostype", ost, &n, NULL, 0);
	int arm = -1;
	n = sizeof(arm);
	int r2 = sysctlbyname("hw.optional.arm64", &arm, &n, NULL, 0);
	int mf = -1;
	n = sizeof(mf);
	int r3 = sysctlbyname("kern.maxfilesperproc", &mf, &n, NULL, 0);
	printf("c.sysctl=%d,%s,%d,%d,%d,%d\n", r, ost, r2, arm, r3, mf > 0);
}

static void
m_malloc(void)
{
	void *p0 = malloc(0);
	void *p1 = malloc(1);
	void *p2 = malloc(100);
	int distinct = p1 != p2;
	size_t us = malloc_size(p2);
	free(p0);
	free(p1);
	free(p2);
	printf("m.basic=%d,%d,%d,%d\n", p0 != NULL, p1 != NULL, distinct,
	    us >= 100);

	void *al = NULL;
	int r = posix_memalign(&al, 64, 100);
	int bad = posix_memalign(&al, 3, 100);
	errno = 0;
	void *huge = NULL;
	int rh = posix_memalign(&huge, 64, (size_t)1 << 60);
	int en = errno;
	free(al);
	printf("m.memalign=%d,%d,%d,%d,%d\n", r, ((uintptr_t)al % 64) == 0,
	    bad == EINVAL, rh == ENOMEM, en);

	void *c = calloc(10, 10);
	int zero = 1;
	for (int i = 0; i < 100; i++)
		zero &= ((unsigned char *)c)[i] == 0;
	volatile size_t huge_n = SIZE_MAX, huge_sz = 2;
	void *(*volatile vcalloc)(size_t, size_t) = calloc;
	errno = 0;
	void *ov = vcalloc(huge_n, huge_sz);
	int ove = errno;
	free(c);
	printf("m.calloc=%d,%d,%d,%d\n", c != NULL, zero, ov == NULL, ove);

	char *rp = realloc(NULL, 10);
	memset(rp, 'x', 10);
	char *rp2 = realloc(rp, 1000);
	int kept = 1;
	for (int i = 0; i < 10; i++)
		kept &= rp2[i] == 'x';
	char *rz = realloc(rp2, 0);
	printf("m.realloc=%d,%d,%d\n", rp2 != NULL, kept, rz == NULL);
	free(rz);

	void *mp = malloc(50);
	malloc_zone_t *z = malloc_zone_from_ptr(mp);
	int stack = 0;
	malloc_zone_t *zs = malloc_zone_from_ptr(&stack);
	int nul = malloc_zone_from_ptr(NULL) == NULL;
	size_t ms = malloc_size(mp);
	size_t gs = malloc_good_size(1);
	const char *zn = z ? z->zone_name : NULL;
	printf("m.zone=%d,%d,%d,%d,%d,%d\n", z != NULL, zs == NULL, nul,
	    ms >= 50, gs >= 1, zn != NULL && strlen(zn) > 0);

	malloc_statistics_t stats;
	memset(&stats, 0, sizeof(stats));
	malloc_zone_statistics(malloc_default_zone(), &stats);
	size_t relief = malloc_zone_pressure_relief(malloc_default_zone(), 0);
	printf("m.stats=%d,%d,%d\n", stats.size_in_use > 0,
	    stats.blocks_in_use > 0, relief <= ((size_t)-1));
	free(mp);

	void *va = valloc(100);
	printf("m.valloc=%d,%d\n", va != NULL,
	    ((uintptr_t)va % (uintptr_t)sysconf(_SC_PAGESIZE)) == 0);
	free(va);
}

static void
m_sizes(void)
{
	size_t req[] = { 1, 8, 16, 17, 100, 1000, 4096, 100000 };
	for (size_t i = 0; i < sizeof(req) / sizeof(req[0]); i++) {
		void *p = malloc(req[i]);
		printf("m.size.%zu=%zu\n", req[i], malloc_size(p));
		free(p);
	}
}

static void
d_variant(void)
{
	const char *sub = "com.apple.C97probe";
	printf("d.variant=%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
	    os_variant_has_internal_content(sub),
	    os_variant_has_internal_diagnostics(sub),
	    os_variant_has_internal_ui(sub),
	    os_variant_allows_internal_security_policies(sub),
	    os_variant_has_factory_content(sub),
	    os_variant_is_darwinos(sub),
	    os_variant_uses_ephemeral_storage(sub),
	    os_variant_is_recovery(sub),
	    os_variant_is_basesystem(),
	    os_variant_allows_security_research());
}

struct kv {
	char name[160];
	char val[512];
};

#define MAXKV 512
static struct kv emitted[MAXKV];
static int nemitted;
static struct kv variants[MAXKV];
static int nvariants;

static void
load_variants(const char *path)
{
	FILE *f = fopen(path, "r");
	char line[1024];
	if (!f)
		return;
	while (fgets(line, sizeof(line), f) && nvariants < MAXKV) {
		line[strcspn(line, "\r\n")] = 0;
		if (!line[0] || line[0] == '#')
			continue;
		char *eq = strchr(line, '=');
		if (!eq)
			continue;
		*eq = 0;
		char *v = eq + 1;
		char *tab = strchr(v, '\t');
		if (tab)
			*tab = 0;
		snprintf(variants[nvariants].name,
		    sizeof(variants[nvariants].name), "%s", line);
		snprintf(variants[nvariants].val,
		    sizeof(variants[nvariants].val), "%s", v);
		nvariants++;
	}
	fclose(f);
}

static const char *
lookup_emitted(const char *name)
{
	for (int i = 0; i < nemitted; i++)
		if (strcmp(emitted[i].name, name) == 0)
			return emitted[i].val;
	return NULL;
}

static int
variant_ok(const char *name, const char *got)
{
	for (int i = 0; i < nvariants; i++)
		if (strcmp(variants[i].name, name) == 0 &&
		    strcmp(variants[i].val, got) == 0)
			return 1;
	return 0;
}

static void
run_checks(void)
{
	k_fd_io();
	k_kqueue();
	k_fcntl();
	k_stat();
	k_at();
	k_dirent();
	k_attrlist();
	k_mach_time();
	k_mach_error();
	k_mach_ports();
	k_task_info();
	k_spawn_attrs();
	k_spawn_exec();
	k_proc();
	k_mmap();
	k_statfs();
	k_time();
	c_base();
	c_temp();
	c_entropy();
	c_misc();
	c_strerror();
	c_printf();
	c_strtod();
	c_locale();
	c_time();
	c_regex();
	c_fnmatch();
	c_glob();
	c_search();
	c_getopt();
	c_path();
	c_utimens();
	c_system();
	c_sysctl();
	m_malloc();
	m_sizes();
	d_variant();
}

int
main(int argc, char **argv)
{
	char tmpl[PATH_MAX];
	const char *tmp = getenv("TMPDIR");
	snprintf(tmpl, sizeof(tmpl), "%sC97.XXXXXX", tmp ? tmp : "/tmp/");
	if (!mkdtemp(tmpl)) {
		fprintf(stderr, "C97: mkdtemp failed\n");
		return 2;
	}
	snprintf(root, sizeof(root), "%s", tmpl);

	int check = argc >= 3 && strcmp(argv[1], "--check") == 0;
	char *cap = NULL;
	size_t caps = 0;
	FILE *mem = NULL;
	if (check) {
		mem = open_memstream(&cap, &caps);
		if (!mem)
			return 2;
		stdout = mem;
		if (argc >= 4)
			load_variants(argv[3]);
	}
	run_checks();
	if (check) {
		fflush(mem);
		fclose(mem);
		stdout = fdopen(1, "w");
		char *p = cap;
		while (p && *p) {
			char *nl = strchr(p, '\n');
			if (nl)
				*nl = 0;
			char *eq = strchr(p, '=');
			if (eq && nemitted < MAXKV) {
				*eq = 0;
				snprintf(emitted[nemitted].name,
				    sizeof(emitted[nemitted].name), "%s", p);
				snprintf(emitted[nemitted].val,
				    sizeof(emitted[nemitted].val), "%s", eq + 1);
				nemitted++;
			}
			p = nl ? nl + 1 : NULL;
		}
		free(cap);

		FILE *f = fopen(argv[2], "r");
		if (!f) {
			fprintf(stderr, "C97: cannot open golden %s\n", argv[2]);
			return 2;
		}
		int n = 0, matched = 0, nvar = 0, diffs = 0;
		char line[1024];
		while (fgets(line, sizeof(line), f)) {
			line[strcspn(line, "\r\n")] = 0;
			if (!line[0] || line[0] == '#')
				continue;
			char *eq = strchr(line, '=');
			if (!eq)
				continue;
			*eq = 0;
			n++;
			const char *got = lookup_emitted(line);
			if (got && strcmp(got, eq + 1) == 0) {
				matched++;
			} else if (got && variant_ok(line, got)) {
				nvar++;
			} else {
				diffs++;
				printf("C97-DIFF %s host=%s guest=%s\n", line,
				    eq + 1, got ? got : "(missing)");
			}
		}
		fclose(f);
		if (diffs == 0)
			printf("C97-CHECK PASS n=%d matched=%d variants=%d\n",
			    n, matched, nvar);
		else
			printf("C97-CHECK FAIL n=%d matched=%d variants=%d diffs=%d\n",
			    n, matched, nvar, diffs);
		return diffs == 0 ? 0 : 1;
	}
	printf("C97-EMIT done\n");
	return 0;
}
