/* SPDX-License-Identifier: MPL-2.0 */
/* C146 differential probe: libsystem_kernel primitives that no earlier probe
 * pinned - errno TLS, select edges, Mach task/port basics, mlock, getrusage,
 * setitimer, thread_policy_get, fsctl, getdtablesize, wait4, posix_spawn
 * attribute edges, and the Freedom-policy codesign answers (csr_check/csops).
 * Runs identically on the macOS host and in the guest; the host output is the
 * golden.  Every line is one check with normalized values (booleans, errno
 * numbers, base-relative suffixes), never pids, times or absolute paths. */
#define _DARWIN_C_SOURCE 1
#define _DARWIN_UNLIMITED_SELECT 1
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <mach/thread_act.h>
#include <mach-o/dyld.h>
#include <mach/thread_policy.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
extern int csops(pid_t pid, unsigned int ops, void *useraddr, size_t usersize);
extern int csr_check(int mask);

#define CS_OPS_STATUS 0
#define CSR_ALLOW_UNRESTRICTED_FS (1 << 1)
#define CSR_ALLOW_TASK_FOR_PID (1 << 2)

#define P(...) do { printf(__VA_ARGS__); putchar('\n'); fflush(stdout); } while (0)

static intptr_t g_main_errno_addr;

static void *thread_errno(void *arg)
{
	int *mainp = arg;

	errno = 33;
	P("err.thread_val val=%d addr_diff=%d", errno,
	    &errno != mainp);
	return NULL;
}

static void errno_checks(void)
{
	char tmpl[] = "/tmp/c146e.XXXXXX";
	int fd;

	g_main_errno_addr = (intptr_t)&errno;
	P("err.stable_ptr eq=%d", &errno == (int *)g_main_errno_addr);

	errno = 55;
	(void)getpid();
	P("err.success_keeps val=%d", errno);

	errno = 0;
	fd = open("/c146-no-such-file", O_RDONLY);
	P("err.fail_sets fd_neg=%d errno=%d", fd < 0, errno);
	if (fd >= 0)
		close(fd);

	errno = 11;
	fd = mkstemp(tmpl);
	P("err.after_mkstemp errno=%d fd_pos=%d", errno, fd >= 0);
	if (fd >= 0) {
		close(fd);
		unlink(tmpl);
	}

	{
		pid_t pid;

		errno = 11;
		pid = fork();
		if (pid == 0) {
			errno = 22;
			P("err.fork_child val=%d", errno);
			_exit(0);
		}
		if (pid > 0) {
			waitpid(pid, NULL, 0);
			P("err.fork_parent val=%d", errno);
		}
	}

	{
		pthread_t th;

		errno = 11;
		if (pthread_create(&th, NULL, thread_errno, &errno) == 0) {
			pthread_join(th, NULL);
			P("err.thread_parent val=%d", errno);
		}
	}
}

static void select_checks(void)
{
	struct timeval tv;
	fd_set rd;
	int pfd[2], rc;

	tv.tv_sec = 0;
	tv.tv_usec = 0;
	errno = 0;
	rc = select(0, NULL, NULL, NULL, &tv);
	P("sel.zero rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = select(-1, NULL, NULL, NULL, NULL);
	P("sel.neg rc=%d errno=%d", rc, errno);

	tv.tv_sec = 0;
	tv.tv_usec = 20000;
	errno = 0;
	rc = select(0, NULL, NULL, NULL, &tv);
	P("sel.timeout rc=%d errno=%d tv_zero=%d", rc, errno,
	    tv.tv_sec == 0 && tv.tv_usec == 0);

	if (pipe(pfd) == 0) {
		FD_ZERO(&rd);
		FD_SET(pfd[0], &rd);
		tv.tv_sec = 0;
		tv.tv_usec = 0;
		errno = 0;
		rc = select(pfd[0] + 1, &rd, NULL, NULL, &tv);
		P("sel.pipe_empty rc=%d errno=%d isset=%d", rc, errno,
		    FD_ISSET(pfd[0], &rd) != 0);

		if (write(pfd[1], "x", 1) == 1) {
			FD_ZERO(&rd);
			FD_SET(pfd[0], &rd);
			tv.tv_sec = 0;
			tv.tv_usec = 0;
			errno = 0;
			rc = select(pfd[0] + 1, &rd, NULL, NULL, &tv);
			P("sel.pipe_read rc=%d errno=%d isset=%d", rc, errno,
			    FD_ISSET(pfd[0], &rd) != 0);
		}
		close(pfd[0]);
		close(pfd[1]);
	}

	tv.tv_sec = 0;
	tv.tv_usec = 1000000;
	errno = 0;
	rc = select(0, NULL, NULL, NULL, &tv);
	P("sel.badtimeout rc=%d errno=%d", rc, errno);
}

static void mach_checks(void)
{
	mach_port_t *ports = NULL;
	mach_msg_type_number_t count = 0;
	kern_return_t kr;
	thread_policy_t tp = NULL;
	integer_t tbuf[8];
	mach_msg_type_number_t tcount = 0;
	boolean_t get_default = 0;
	int pid = -1;

	P("mach.task_self nonzero=%d", mach_task_self() != MACH_PORT_NULL);
	P("mach.is_self self=%d null=%d",
	    mach_task_is_self(mach_task_self()), mach_task_is_self(0));

	kr = pid_for_task(mach_task_self(), &pid);
	P("mach.pid_for_task kr=%d pid_eq=%d", kr, pid == getpid());

	P("mach.host_self nonzero=%d", mach_host_self() != MACH_PORT_NULL);

	kr = mach_ports_lookup(mach_task_self(), &ports, &count);
	{
		mach_port_t *saved = NULL;
		mach_msg_type_number_t saved_count = count;

		P("mach.ports_lookup kr=%d count_pos=%u null=%d", kr, count > 0,
		    ports == NULL);
		if (ports != NULL && count > 0) {
			saved = malloc(sizeof(*saved) * count);
			if (saved != NULL)
				memcpy(saved, ports, sizeof(*saved) * count);
			vm_deallocate(mach_task_self(), (vm_address_t)ports,
			    sizeof(*ports) * count);
			ports = NULL;
		}
		{
			mach_port_t one[1];

			one[0] = mach_task_self();
			kr = mach_ports_register(mach_task_self(), one, 1);
			P("mach.ports_reg1 kr=%d", kr);
			kr = mach_ports_lookup(mach_task_self(), &ports, &count);
			P("mach.ports_lookup1 kr=%d count_pos=%u first_nonzero=%d", kr,
			    count > 0, ports != NULL && count > 0 && ports[0] != 0);
			if (ports != NULL) {
				vm_deallocate(mach_task_self(), (vm_address_t)ports,
				    sizeof(*ports) * count);
				ports = NULL;
			}
		}
		if (saved != NULL) {
			(void)mach_ports_register(mach_task_self(), saved,
			    (mach_msg_type_number_t)saved_count);
			free(saved);
		}
	}

	P("mach.page_size pow2=%d eq_sysconf=%d kernel_ge=%d",
	    (vm_page_size & (vm_page_size - 1)) == 0,
	    vm_page_size == (size_t)sysconf(_SC_PAGESIZE),
	    vm_kernel_page_size >= vm_page_size);

	tp = (thread_policy_t)tbuf;
	kr = thread_policy_get(mach_thread_self(), THREAD_STANDARD_POLICY,
	    tp, &tcount, &get_default);
	P("mach.thread_policy_std kr=%d count=%u default=%d", kr, tcount,
	    get_default);
}

static void mem_checks(void)
{
	void *p;
	int rc;

	p = mmap(NULL, (size_t)vm_page_size * 2, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANON, -1, 0);
	P("mem.mmap ok=%d", p != MAP_FAILED);
	if (p == MAP_FAILED)
		return;

	errno = 0;
	rc = mlock(p, (size_t)vm_page_size);
	P("mem.mlock rc=%d errno=%d", rc, errno);
	errno = 0;
	rc = munlock(p, (size_t)vm_page_size);
	P("mem.munlock rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = mlock(NULL, (size_t)vm_page_size);
	P("mem.mlock_null rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = mlock(p, 0);
	P("mem.mlock_zero rc=%d errno=%d", rc, errno);

	munmap(p, (size_t)vm_page_size * 2);
}

static void rusage_checks(void)
{
	struct rusage ru;
	int rc;

	memset(&ru, 0, sizeof(ru));
	errno = 0;
	rc = getrusage(RUSAGE_SELF, &ru);
	P("ru.self rc=%d errno=%d utime_valid=%d maxrss_pos=%d", rc, errno,
	    ru.ru_utime.tv_sec >= 0 && ru.ru_utime.tv_usec >= 0 &&
	    ru.ru_utime.tv_usec < 1000000,
	    ru.ru_maxrss > 0);

	memset(&ru, 0, sizeof(ru));
	errno = 0;
	{
		int badwho = 999;

		rc = getrusage(badwho, &ru);
	}
	P("ru.bad rc=%d errno=%d", rc, errno);

	{
		pid_t pid = fork();
		int st = 0;

		if (pid == 0)
			_exit(7);
		if (pid > 0 && waitpid(pid, &st, 0) == pid) {
			memset(&ru, 0, sizeof(ru));
			errno = 0;
			rc = getrusage(RUSAGE_CHILDREN, &ru);
			P("ru.child rc=%d errno=%d exit=%d maxrss_nonneg=%d",
			    rc, errno, WIFEXITED(st) ? WEXITSTATUS(st) : -1,
			    ru.ru_maxrss >= 0);
		}
	}
}

static void itimer_checks(void)
{
	struct itimerval it, got;
	int rc;

	memset(&it, 0, sizeof(it));
	memset(&got, 0, sizeof(got));
	errno = 0;
	{
		int badwhich = 999;

		rc = setitimer(badwhich, &it, NULL);
		P("it.bad_set rc=%d errno=%d", rc, errno);
		errno = 0;
		rc = getitimer(badwhich, &got);
		P("it.bad_get rc=%d errno=%d", rc, errno);
	}

	it.it_value.tv_sec = 10;
	it.it_value.tv_usec = 500000;
	it.it_interval.tv_sec = 1;
	it.it_interval.tv_usec = 0;
	errno = 0;
	rc = setitimer(ITIMER_REAL, &it, NULL);
	memset(&got, 0, sizeof(got));
	{
		int grc = getitimer(ITIMER_REAL, &got);

		P("it.roundtrip rc=%d errno=%d get_rc=%d sec_in=%d usec_pos=%d",
		    rc, errno, grc,
		    got.it_value.tv_sec == 10 || got.it_value.tv_sec == 9,
		    got.it_value.tv_usec <= 500000);
	}
	memset(&it, 0, sizeof(it));
	(void)setitimer(ITIMER_REAL, &it, NULL);
	memset(&got, 0, sizeof(got));
	(void)getitimer(ITIMER_REAL, &got);
	P("it.disarm zero=%d", got.it_value.tv_sec == 0 &&
	    got.it_value.tv_usec == 0);
}

static void fsctl_checks(void)
{
	char path[] = "/tmp/c146fs.XXXXXX";
	int fd, on = 1, off = 0, rc;

	fd = mkstemp(path);
	if (fd < 0) {
		P("fs.mkstemp fail=%d", errno);
		return;
	}
	if (write(fd, "abc", 3) < 0)
		{}
	errno = 0;
	rc = fcntl(fd, F_NOCACHE, on);
	P("fs.nocache_on rc=%d errno=%d", rc, errno);
	errno = 0;
	rc = fcntl(fd, F_NOCACHE, off);
	P("fs.nocache_off rc=%d errno=%d", rc, errno);

	{
		struct radvisory ra;

		ra.ra_offset = 0;
		ra.ra_count = 2;
		errno = 0;
		rc = fcntl(fd, F_RDADVISE, &ra);
		P("fs.rdadvise rc=%d errno=%d", rc, errno);
	}

	errno = 0;
	{
		/* IOCPARM_LEN(0xdeadbeef) = 3757: the kernel copyin()s that many
		 * bytes, so the buffer must be fully mapped (a stack int is not). */
		void *buf = mmap(NULL, (size_t)vm_page_size, PROT_READ | PROT_WRITE,
		    MAP_PRIVATE | MAP_ANON, -1, 0);

		rc = fsctl(path, 0xdeadbeef, buf == MAP_FAILED ? NULL : buf, 0);
		if (buf != MAP_FAILED)
			munmap(buf, (size_t)vm_page_size);
	}
	P("fs.badcmd rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = fsctl("/c146-no-such", F_NOCACHE, &on, 0);
	P("fs.badpath rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = fcntl(fd, F_FULLFSYNC);
	P("fs.fullfsync rc=%d errno=%d", rc, errno);
	close(fd);
	unlink(path);
}

static void fdlimit_checks(void)
{
	struct rlimit rl;
	int n = getdtablesize();

	P("fd.tablesize pos=%d ge256=%d", n > 0, n >= 256);
	if (getrlimit(RLIMIT_NOFILE, &rl) == 0)
		P("fd.tablesize_le_rlimit le=%d", (rlim_t)n <= rl.rlim_cur);
}

static void wait_checks(void)
{
	pid_t pid = fork();

	if (pid == 0)
		_exit(9);
	if (pid > 0) {
		struct rusage ru;
		int st = 0;

		memset(&ru, 0, sizeof(ru));
		errno = 0;
		pid_t w = wait4(pid, &st, 0, &ru);
		P("wait4 ok=%d errno=%d exit=%d maxrss_nonneg=%d", w == pid,
		    errno, WIFEXITED(st) ? WEXITSTATUS(st) : -1,
		    ru.ru_maxrss >= 0);
	}
}

static void spawn_checks(void)
{
	posix_spawnattr_t a;
	posix_spawn_file_actions_t fa;
	short fl = 0;
	pid_t pg = 0;
	sigset_t ss, sg;
	int rc;

	rc = posix_spawnattr_init(&a);
	rc = posix_spawnattr_getflags(&a, &fl);
	P("sp.attr_flags_default rc=%d v=%d", rc, fl);
	rc = posix_spawnattr_setflags(&a, (short)0x7fff);
	posix_spawnattr_getflags(&a, &fl);
	P("sp.attr_flags_roundtrip rc=%d eq=%d", rc, fl == 0x7fff);
	P("sp.attr_setflags_null rc=%d",
	    posix_spawnattr_setflags(NULL, 0));
	P("sp.attr_getflags_null rc=%d",
	    posix_spawnattr_getflags(NULL, &fl));

	rc = posix_spawnattr_setpgroup(&a, -5);
	posix_spawnattr_getpgroup(&a, &pg);
	P("sp.attr_pgroup rc=%d eq=%d", rc, pg == -5);

	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR1);
	sigaddset(&ss, SIGTERM);
	rc = posix_spawnattr_setsigmask(&a, &ss);
	sigemptyset(&sg);
	posix_spawnattr_getsigmask(&a, &sg);
	P("sp.attr_sigmask rc=%d eq=%d", rc, sigismember(&sg, SIGUSR1) &&
	    sigismember(&sg, SIGTERM));
	rc = posix_spawnattr_setsigdefault(&a, &ss);
	sigemptyset(&sg);
	posix_spawnattr_getsigdefault(&a, &sg);
	P("sp.attr_sigdefault rc=%d eq=%d", rc, sigismember(&sg, SIGUSR1) &&
	    sigismember(&sg, SIGTERM));
	posix_spawnattr_destroy(&a);

	rc = posix_spawn_file_actions_init(&fa);
	P("sp.fa_init rc=%d", rc);
	P("sp.fa_addclose_neg rc=%d", posix_spawn_file_actions_addclose(&fa, -1));
	P("sp.fa_adddup2_same rc=%d", posix_spawn_file_actions_adddup2(&fa, 1, 1));
	P("sp.fa_addfchdir_bad rc=%d",
	    posix_spawn_file_actions_addfchdir_np(&fa, 9999));
	posix_spawn_file_actions_destroy(&fa);

	{
		char *argv[] = { (char *)"/c146-nope", NULL };
		pid_t pid = 0;

		errno = 0;
		rc = posix_spawn(&pid, "/c146-nope", NULL, NULL, argv, environ);
		P("sp.exec_missing rc=%d errno=%d", rc, errno);
	}

	{
		char *argv[] = { (char *)"c146nope", NULL };
		pid_t pid = 0;

		errno = 0;
		rc = posix_spawnp(&pid, "c146nope", NULL, NULL, argv, environ);
		P("sp.spawnp_missing rc=%d errno=%d", rc, errno);
	}

	{
		char *argv[] = { (char *)"/bin/sh", (char *)"-c",
		    (char *)"exit 5", NULL };
		pid_t pid = 0;
		int st = 0;

		rc = posix_spawn(&pid, "/bin/sh", NULL, NULL, argv, environ);
		if (rc == 0 && waitpid(pid, &st, 0) == pid)
			P("sp.effect rc=0 exit=%d", WIFEXITED(st) ?
			    WEXITSTATUS(st) : -1);
		else
			P("sp.effect rc=%d errno=%d", rc, errno);
	}

	/* file-action ordering: addchdir before a relative addopen */
	{
		char *argv[] = { (char *)"/usr/bin/true", NULL };
		pid_t pid = 0;
		int st = 0;

		mkdir("sd", 0755);
		{
			int f = open("sd/f", O_CREAT | O_WRONLY | O_TRUNC, 0644);

			if (f >= 0) {
				if (write(f, "x", 1) < 0)
					{}
				close(f);
			}
		}
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addchdir_np(&fa, "sd");
		posix_spawn_file_actions_addopen(&fa, 10, "f", O_RDONLY, 0);
		errno = 0;
		rc = posix_spawn(&pid, "/usr/bin/true", &fa, NULL, argv, environ);
		if (rc == 0 && waitpid(pid, &st, 0) == pid)
			P("sp.order_chdir_open rc=0 exit=%d", WIFEXITED(st) ?
			    WEXITSTATUS(st) : -1);
		else
			P("sp.order_chdir_open rc=%d errno=%d", rc, errno);
		posix_spawn_file_actions_destroy(&fa);

		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addopen(&fa, 10, "sd/nope", O_RDONLY, 0);
		errno = 0;
		rc = posix_spawn(&pid, "/usr/bin/true", &fa, NULL, argv, environ);
		P("sp.open_missing rc=%d errno=%d", rc, errno);
		if (rc == 0)
			waitpid(pid, &st, 0);
		posix_spawn_file_actions_destroy(&fa);
	}
}

static void codesign_checks(void)
{
	int flags = 0, rc;

	errno = 0;
	rc = csr_check(CSR_ALLOW_UNRESTRICTED_FS);
	P("csr.fs rc=%d errno=%d", rc, errno);
	errno = 0;
	rc = csr_check(CSR_ALLOW_TASK_FOR_PID);
	P("csr.task_for_pid rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = csops(getpid(), CS_OPS_STATUS, &flags, sizeof(flags));
	P("csops.status rc=%d errno=%d flags_nonzero=%d", rc, errno,
	    flags != 0);

	errno = 0;
	rc = csops(getpid(), 0xdead, &flags, sizeof(flags));
	P("csops.badcmd rc=%d errno=%d", rc, errno);

	errno = 0;
	rc = csops(0, CS_OPS_STATUS, &flags, sizeof(flags));
	P("csops.pid0 rc=%d errno=%d", rc, errno);
}

static void rm_rf(const char *path)
{
	char cmd[512];

	snprintf(cmd, sizeof(cmd), "rm -rf '%s'", path);
	if (system(cmd) != 0)
		{}
}

/* ---------------- check mode ---------------- */

static char **read_lines(const char *path, int *count)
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

static size_t
check_name_len(const char *line)
{
	const char *c = strchr(line, ' ');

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

static int run_check(const char *goldenfile, const char *variantsfile)
{
	char tmpl[] = "/tmp/c146chk.XXXXXX";
	char outpath[PATH_MAX];
	int tfd, ofd, status = 0, gcount = 0, acount = 0, diffs = 0;
	int vcount = 0, nvariants = 0;
	char **golden, **actual, **variants = NULL;
	pid_t pid;

	golden = read_lines(goldenfile, &gcount);
	if (golden == NULL) {
		P("C146-CHECK FAIL reason=golden-unreadable");
		return 1;
	}
	if (variantsfile != NULL && *variantsfile != '\0') {
		variants = read_lines(variantsfile, &vcount);
		if (variants == NULL) {
			P("C146-CHECK FAIL reason=variants-unreadable file=%s",
			    variantsfile);
			return 1;
		}
	}
	tfd = mkstemp(tmpl);
	if (tfd < 0) {
		P("C146-CHECK FAIL reason=tmp");
		return 1;
	}
	close(tfd);
	snprintf(outpath, sizeof(outpath), "%s", tmpl);
	unlink(outpath);
	ofd = open(outpath, O_CREAT | O_WRONLY | O_TRUNC, 0600);
	if (ofd < 0) {
		P("C146-CHECK FAIL reason=out");
		return 1;
	}
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		char self[PATH_MAX];
		uint32_t sz = sizeof(self);

		dup2(ofd, 1);
		dup2(ofd, 2);
		if (_NSGetExecutablePath(self, &sz) != 0)
			_exit(127);
		execl(self, self, NULL);
		_exit(127);
	}
	close(ofd);
	waitpid(pid, &status, 0);
	actual = read_lines(outpath, &acount);
	unlink(outpath);
	if (actual == NULL) {
		P("C146-CHECK FAIL reason=no-output");
		return 1;
	}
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
				    actual[j][nl] == ' ') {
					vhit = j;
					break;
				}
			if (vhit >= 0) {
				used[vhit] = 1;
				P("C146-VARIANT %s [%s]", actual[vhit], reason);
			} else {
				P("C146-VARIANT absent %.*s [%s]", (int)nl,
				    golden[i], reason);
			}
			nvariants++;
			continue;
		}
		P("C146-DIFF missing: %s", golden[i]);
		diffs++;
	}
	for (int j = 0; j < acount; j++)
		if (!used[j]) {
			P("C146-DIFF guest-only: %s", actual[j]);
			diffs++;
		}
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		P("C146-DIFF child-status: %d", status);
		diffs++;
	}
	if (diffs == 0)
		P("C146-CHECK PASS n=%d variants=%d", gcount, nvariants);
	else
		P("C146-CHECK FAIL diffs=%d golden=%d guest=%d", diffs, gcount,
		    acount);
	return diffs == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
	if (argc > 2 && strcmp(argv[1], "--check") == 0)
		return run_check(argv[2], argc > 3 ? argv[3] : NULL);

	for (int fd = 3; fd < 64; fd++)
		close(fd);
	umask(022);
	{
		const char *work = getenv("C146_WORKDIR");

		if (!work || !*work)
			work = "/tmp/c146work";
		rm_rf(work);
		if (mkdir(work, 0755) != 0 && errno != EEXIST) {
			printf("mkdir-fail errno=%d\n", errno);
			return 2;
		}
		if (chdir(work) != 0) {
			printf("chdir-fail\n");
			return 2;
		}
	}

	P("C146-BEGIN");
	alarm(120);
	errno_checks();
	select_checks();
	mach_checks();
	mem_checks();
	rusage_checks();
	itimer_checks();
	fsctl_checks();
	fdlimit_checks();
	wait_checks();
	spawn_checks();
	codesign_checks();
	P("C146-END rc=0");
	return 0;
}
