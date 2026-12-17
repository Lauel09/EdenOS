/* SPDX-License-Identifier: MPL-2.0 */
/* C317 differential probe: libsystem_kernel CANON Phase 1 breadth 30;
 * C317 groups (extended open/stat wrappers, guarded fd, fileport,
 * posix_spawnattr private getters, kevent_qos/kevent_id/workloop_ctl,
 * select/poll alternate entry points) appended to the C309 set unchanged.
 * C309 differential probe: libsystem_kernel CANON Phase 1 breadth 29;
 * C309 groups (guard pages, fault signal info, invalid-argument errno
 * matrix, pthread/thread traps, process/wait/id corners, clock corners,
 * mmap/madvise/mincore matrix, socket argument corners, mach port and
 * semaphore corners, fd/fcntl corners, *at path corners, readv/writev
 * corners, posix_spawn corners, select/poll corners, sysctl/misc wrap,
 * file offset/truncate corners) appended to the C298 set unchanged.
 * C298 differential probe: libsystem_kernel CANON Phase 1 breadth 28;
 * C298 groups (preadv/pwritev corners, mkfifoat/mknodat corners, freadlink
 * corners, __ulock semantics, kqueue edges, select/poll corners, posix_spawn
 * file-action/attr corners, shm/semaphore edges, aio completion corners,
 * clock_gettime variants, thread/port info traps, proc/pidinfo edges, mmap
 * MAP_* matrix, socket wrappers, remaining syscall wrappers and mach traps)
 * appended to the C295 set unchanged.
 * C295 differential probe: libsystem_kernel CANON Phase 1 breadth 27;
 * C295 groups (pipe/dup/fd edges, fcntl matrix, mmap/madvise corners,
 * aio completion edges, sigprocmask/sigwait/SA_RESETHAND/altstack,
 * clock ids/timebase/itimer/nanosleep EINTR, named sem/shm edges,
 * posix_spawn attr/action edges) appended to the C284 set unchanged.
 * C284 differential probe: libsystem_kernel CANON Phase 1 breadth 26;
 * C284 groups (fd dup/pipe edges, fcntl lock matrix with F_SETLKW/OFD/
 * pipe fcntls, mmap/madvise corners, sigwait/sigsuspend/SA_NODEFER,
 * posix_spawn file-action ordering, semaphore edges) appended to the
 * C279 set unchanged.
 * C279 differential probe: libsystem_kernel CANON Phase 1 breadth 25;
 * C279 groups (posix_spawn file actions, fcntl lock matrix, aio
 * corners, sigwait/sigmask, mmap/madvise, clock/timer, errno and
 * syscall/mach-trap matrix) appended to the C273 set unchanged.
 * C273 differential probe: libsystem_kernel CANON Phase 1 breadth 24;
 * C273 groups (thread/task policy flavors, socket options, posix_spawn
 * attribute getters and roundtrip, kqueue oneshot/timer/signal/proc/
 * receipt edges, proc_info task/fd/rusage flavors, POSIX shared memory
 * with Mach memory entry and page info) appended to the C257 set
 * unchanged.
 * C257 differential probe: libsystem_kernel CANON Phase 1 breadth 23;
 * C257 groups (exception ports set/get/swap + delivery/reply, task and
 * thread special ports, thread get/set state flavors and counts, mach
 * port attributes/context/mscount/peek/allocate_qos, itimer virtual/prof
 * and nanosleep edges, vfs open/stat/link/utimens/fchdir/revoke/ioctl
 * edges) appended to the C251 set unchanged.
 * C251 differential probe: libsystem_kernel CANON Phase 1 breadth 22;
 * C251 groups (mach message overwrite/reply-port/move-receive/destroy,
 * port right lifecycle, vfs locks and vector/truncate edges, signal
 * stop/continue and suspend edges, spawn attributes and exec errors,
 * thread suspend/policy/switch) appended to the C246 set unchanged.
 * C243 differential probe: libsystem_kernel CANON Phase 1 breadth 20;
 * C243 groups (fd dup/lock/OFD/nosigpipe/owner/open edges, mmap/mprotect
 * edges, proc_info bsd/task/fd/thread/vnodepath/workqueue flavors,
 * signal actions/masks/altstack/wait, unix SCM_RIGHTS and TCP loopback
 * options) appended to the C233 set unchanged.
 * C233 differential probe: libsystem_kernel CANON Phase 1 breadth 19;
 * C233 groups (clock approx, port seqno/srights/dnrequest, VM region
 * extended/top flavors + minherit + behavior + vm_copy, sparse-file
 * SEEK_HOLE + rlimit mlock + unmapped mincore/msync, semaphore_signal_thread,
 * thread policy/suspend2/task_threads, host processor info + assignment,
 * pid_for_task/regionfilename/listchild/listpgrp/rusage V4/dtablesize,
 * sysctl loadavg/osrelease/arm64/kinfo, mkfifoat/pathconf/getfh/fsgetpath/
 * futimes/fchflags/fchownat/renameat/fchmodat, kqueue vnode/receipt/kevent64,
 * unix dgram source path) appended to the C228 set unchanged.
 * C228 differential probe: libsystem_kernel CANON Phase 1 breadth 18;
 * C228 groups (svipc/sem/msg, machvm6, machport6, machsem4, kqev3,
 * mmap6, thr6, signal3, sysctl6, sockx5) appended to the C225 set
 * unchanged.
 * C225 groups (absent5/machvm5/machport5/machsem3/kqev2/mmap5/thrpol3/
 * sysctl5/sigtim2/sync5/sockx4) appended to the C222 set unchanged.
 * C208 set unchanged plus c212 groups (absent APIs, xattr, ptrace,
 * getdirentries, aio/lio edges, barrier/spin/timedlock, mach_vm
 * read_overwrite/purgable, mach dead-name notify/thread_switch,
 * TCP/UDP loopback, kevent ABSTIME/vnode, pgid/pthread_kill,
 * utimes/faccess edges, spawnp PATH/execve errors.)
 * C206 set unchanged (incl. c206 groups) plus c208 groups (posix timer/
 * sem-cond timeouts, sigwaitinfo-missing, kevent64/proc/vm filters,
 * mmap corners, unix-dgram/shutdown sockets, utimensat/chflags/at-links,
 * fcntl rdahead/fioclex, clock/sysctl/proc flavors, mach semaphore,
 * spawn env).
 * C185's 606-line set unchanged plus posix_spawn file-action and
 * attribute edges, socketpair/SCM_RIGHTS and poll/select corners, kqueue
 * filter edges, mach clock conversions, thread policy and task/thread
 * info flavors, shared memory and mmap edges.
 * Each case runs in a fork so a crash is one line.  Prints deterministic
 * codes, errnos and booleans only - no pids, paths or pointers.
 * Usage: C189-probe [--check <golden>]
 *        C189-probe --child-pgid | --child-report | --child-fd O C |
 *        --child-maskcheck | --child-session | --child-mode FD |
 *        --child-cwd */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/attr.h>
#include <sys/wait.h>
#include <sys/param.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/fsgetpath.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/sem.h>
#include <sys/msg.h>
#include <sys/sysctl.h>
#include <sys/random.h>
#include <sys/ucred.h>
#include <netinet/tcp.h>
#include <sys/proc.h>
#include <sys/stdio.h>
#include <sys/file.h>
#include <dirent.h>
#include <sys/proc_info.h>
#include <sys/ioctl.h>
#include <sys/event.h>
#include <sys/select.h>
#include <sys/resource.h>
#include <sys/times.h>
#include <poll.h>
#include <termios.h>
#include <time.h>
#include <mach/mach.h>
#include <mach/clock.h>
#include <mach/host_info.h>
#include <mach/mach_host.h>
#include <mach/vm_statistics.h>
#include <mach_debug/ipc_info.h>
#include <mach/mach_time.h>
#include <mach/mach_port.h>
#include <mach/mach_vm.h>
#include <mach/message.h>
#include <mach/exc.h>
#include <mach/task_special_ports.h>
#include <mach/thread_special_ports.h>
#include <mach/thread_act.h>
#include <mach/task_info.h>
#include <mach/thread_info.h>
#include <mach/thread_state.h>
#include <mach/vm_region.h>
#include <mach/arm/thread_status.h>
#include <mach/policy.h>
#include <mach/thread_policy.h>
#include <mach/thread_switch.h>
#include <mach/semaphore.h>
#include <libproc.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#define _XOPEN_SOURCE 600
#include <ucontext.h>
#undef _XOPEN_SOURCE
#include <sys/utsname.h>
#include <sys/uio.h>
#include <sys/syscall.h>
#include <sys/ptrace.h>
#include <sys/xattr.h>
#include <sys/time.h>
#include <sys/time.h>
#include <aio.h>
#include <pthread.h>
#include <os/lock.h>
#include <mach-o/dyld.h>
#include <copyfile.h>
#include <semaphore.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <unistd.h>

extern char **environ;

static FILE *g_out;
static char g_td[PATH_MAX];

static void
emit(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vfprintf(g_out, fmt, ap);
	va_end(ap);
	fputc('\n', g_out);
	fflush(g_out);
}

static void
case_run(const char *name, void (*fn)(void))
{
	pid_t pid;
	int st;

	fflush(g_out);
	pid = fork();
	if (pid == 0) {
		alarm(5);
		fn();
		fflush(g_out);
		_exit(0);
	}
	if (pid < 0) {
		emit("%s fork_errno=%d", name, errno);
		return;
	}
	if (waitpid(pid, &st, 0) != pid) {
		emit("%s wait_errno=%d", name, errno);
		return;
	}
	if (WIFSIGNALED(st)) {
		emit("%s signal=%d", name, WTERMSIG(st));
	} else if (WEXITSTATUS(st) != 0) {
		emit("%s exit=%d", name, WEXITSTATUS(st));
	}
}

static void
case_dir(const char *name)
{
	char buf[PATH_MAX];

	snprintf(buf, sizeof(buf), "%s/%s", g_td, name);
	mkdir(buf, 0700);
	if (chdir(buf) != 0) {
		emit("%s chdir_errno=%d", name, errno);
	}
}

static int
write_file(const char *path, const char *data, mode_t mode)
{
	int fd;
	size_t len = strlen(data);
	ssize_t n;

	fd = open(path, O_CREAT | O_TRUNC | O_WRONLY, mode);
	if (fd < 0) {
		return -1;
	}
	n = write(fd, data, len);
	close(fd);
	return n == (ssize_t)len ? 0 : -1;
}

static int
file_eq(const char *path, const char *data)
{
	char buf[256];
	int fd;
	ssize_t n;

	fd = open(path, O_RDONLY);
	if (fd < 0) {
		return 0;
	}
	n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n < 0) {
		return 0;
	}
	buf[n] = '\0';
	return strcmp(buf, data) == 0;
}

static void *
sym(const char *name)
{
	return dlsym(RTLD_DEFAULT, name);
}

static void
case_fgetpath(void)
{
	char buf[PATH_MAX], cwd[PATH_MAX];
	int fd, r, suffix;

	case_dir("fgetpath");
	if (getcwd(cwd, sizeof(cwd)) == NULL) {
		cwd[0] = '\0';
	}
	fd = open(".", O_RDONLY);
	memset(buf, 0, sizeof(buf));
	r = fcntl(fd, F_GETPATH, buf);
	emit("fgetpath.dot r=%d eq_cwd=%d", r, r == 0 && strcmp(buf, cwd) == 0);
	close(fd);

	write_file("f1", "x", 0644);
	fd = open("f1", O_RDONLY);
	memset(buf, 0, sizeof(buf));
	r = fcntl(fd, F_GETPATH, buf);
	suffix = r == 0 && strlen(buf) >= 3 && strcmp(buf + strlen(buf) - 3, "/f1") == 0;
	emit("fgetpath.file r=%d suffix=%d", r, suffix);
	unlink("f1");
	memset(buf, 0, sizeof(buf));
	r = fcntl(fd, F_GETPATH, buf);
	suffix = r == 0 && strlen(buf) >= 3 && strcmp(buf + strlen(buf) - 3, "/f1") == 0;
	emit("fgetpath.unlinked r=%d suffix=%d", r, suffix);
	errno = 0;
	r = fcntl(-1, F_GETPATH, buf);
	emit("fgetpath.badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_GETPATH, (char *)NULL);
	emit("fgetpath.nullbuf r=%d errno=%d", r, errno);
	close(fd);
}

static void
case_procpidpath(void)
{
	int (*pp)(int, void *, uint32_t);
	char buf[PATH_MAX], exe[PATH_MAX], real[PATH_MAX], *rp;
	uint32_t sz = sizeof(exe);
	int r, eq, r_eq_len;

	case_dir("procpidpath");
	pp = (int (*)(int, void *, uint32_t))sym("proc_pidpath");
	if (pp == NULL) {
		emit("procpidpath missing");
		return;
	}
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		exe[0] = '\0';
	}
	rp = realpath(exe, real);
	if (rp == NULL) {
		strlcpy(real, exe, sizeof(real));
	}

	memset(buf, 0, sizeof(buf));
	errno = 0;
	r = pp(getpid(), buf, sizeof(buf));
	eq = strcmp(buf, real) == 0;
	r_eq_len = r == (int)strlen(buf);
	emit("procpidpath.self errno=%d eq=%d r_eq_len=%d",
	    errno, eq, r_eq_len);

	errno = 0;
	r = pp(getpid(), buf, 1);
	emit("procpidpath.tiny r=%d errno=%d", r, errno);

	errno = 0;
	r = pp(-1, buf, sizeof(buf));
	emit("procpidpath.badpid r=%d errno=%d", r, errno);

	errno = 0;
	r = pp(0x7ffffff0, buf, sizeof(buf));
	emit("procpidpath.nopid r=%d errno=%d", r, errno);

	errno = 0;
	r = pp(getpid(), NULL, 0);
	emit("procpidpath.null r=%d errno=%d", r, errno);
}

static void
case_misc(void)
{
	uint64_t vals[4] = { 0, 1, 12345, ~(uint64_t)0 };
	unsigned int pvals[8] = { 0, 1, 0x35, 0x100, 0xffffffffu,
	    0x00060100, 0x0006ff00, 0x00010001 };
	size_t i;
	extern uint64_t kdebug_timestamp_from_absolute(uint64_t);
	extern uint64_t kdebug_timestamp_from_continuous(uint64_t);
	extern unsigned int mach_msg_priority_encode(uint8_t, uint8_t, int);
	extern unsigned int mach_msg_priority_qos(unsigned int);
	extern int mach_msg_priority_relpri(unsigned int);
	extern unsigned int mach_msg_priority_overide_qos(unsigned int);
	extern int mach_msg_priority_is_pthread_priority(unsigned int);

	for (i = 0; i < 4; i++) {
		uint64_t t = vals[i];

		emit("misc.kdebug_abs t_eq=%d",
		    kdebug_timestamp_from_absolute(t) == t);
		emit("misc.kdebug_cont t_eq=%d",
		    kdebug_timestamp_from_continuous(t) == t);
	}
	emit("misc.prio_encode e=0x%x", mach_msg_priority_encode(5, 2, 3));
	emit("misc.prio_encode2 e=0x%x", mach_msg_priority_encode(0, 0, 0));
	emit("misc.prio_encode3 e=0x%x", mach_msg_priority_encode(1, 7, 1));
	emit("misc.prio_encode4 e=0x%x", mach_msg_priority_encode(7, 6, 0x100));
	for (i = 0; i < 8; i++) {
		unsigned int p = pvals[i];

		emit("misc.prio p=0x%x qos=0x%x relpri=%d overide=0x%x is_pth=%d",
		    p, mach_msg_priority_qos(p), mach_msg_priority_relpri(p),
		    mach_msg_priority_overide_qos(p),
		    mach_msg_priority_is_pthread_priority(p));
	}
}

#define CALL_EMIT(label, call) do { \
	pid_t _p; int _st; \
	fflush(g_out); \
	_p = fork(); \
	if (_p == 0) { int _r; errno = 0; _r = (call); \
		fprintf(g_out, "%s r=%d errno=%d\n", label, _r, errno); \
		fflush(g_out); _exit(0); } \
	if (_p < 0) { emit("%s fork_errno=%d", label, errno); } \
	else { waitpid(_p, &_st, 0); \
		if (WIFSIGNALED(_st)) emit("%s signal=%d", label, WTERMSIG(_st)); \
		else if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) emit("%s exit=%d", label, WIFEXITED(_st) ? WEXITSTATUS(_st) : -1); } \
} while (0)

static void
case_spawnfile(void)
{
	posix_spawn_file_actions_t fa;
	char exe[PATH_MAX], buf[256];
	uint32_t sz = sizeof(exe);
	char *argv[3];
	pid_t pid;
	int r, st, fd;
	int open_ok, cwd_ok, stdin_closed, exit_ok;

	case_dir("spawnfile");
	mkdir("sub", 0700);
	r = posix_spawn_file_actions_init(&fa);
	emit("spawnfile.init r=%d", r);
	CALL_EMIT("spawnfile.close_badfd", posix_spawn_file_actions_addclose(&fa, 12345));
	CALL_EMIT("spawnfile.dup2_badfd", posix_spawn_file_actions_adddup2(&fa, -1, 1));
	CALL_EMIT("spawnfile.fchdir_badfd", posix_spawn_file_actions_addfchdir_np(&fa, -1));
	CALL_EMIT("spawnfile.inherit_badfd", posix_spawn_file_actions_addinherit_np(&fa, -1));
	{
		int pfd[2];

		pipe(pfd);
		CALL_EMIT("spawnfile.open_ok", posix_spawn_file_actions_addopen(&fa, pfd[0], "x", O_RDONLY, 0));
		close(pfd[0]);
		close(pfd[1]);
	}
	posix_spawn_file_actions_destroy(&fa);
	CALL_EMIT("spawnfile.destroyed", posix_spawn_file_actions_addclose(&fa, 1));

	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("spawnfile noexe");
		return;
	}
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "out", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	posix_spawn_file_actions_addchdir_np(&fa, "sub");
	posix_spawn_file_actions_addclose(&fa, 0);
	argv[0] = exe;
	argv[1] = "--child-report";
	argv[2] = NULL;
	errno = 0;
	r = posix_spawn(&pid, exe, &fa, NULL, argv, environ);
	emit("spawnfile.spawn r=%d errno=%d", r, errno);
	exit_ok = 0;
	if (r == 0) {
		waitpid(pid, &st, 0);
		exit_ok = WIFEXITED(st) && WEXITSTATUS(st) == 0;
	}
	posix_spawn_file_actions_destroy(&fa);
	open_ok = cwd_ok = stdin_closed = 0;
	fd = open("out", O_RDONLY);
	if (fd >= 0) {
		ssize_t n = read(fd, buf, sizeof(buf) - 1);

		close(fd);
		if (n > 0) {
			buf[n] = '\0';
			open_ok = strstr(buf, "stdout_file=1") != NULL;
			cwd_ok = strstr(buf, "cwd_sub=1") != NULL;
			stdin_closed = strstr(buf, "stdin_closed=1") != NULL;
		}
	}
	emit("spawnfile.apply open=%d cwd=%d stdin_closed=%d exit=%d",
	    open_ok, cwd_ok, stdin_closed, exit_ok);
}

static void
case_spawnattr2(void)
{
	typedef int (*setter)(void *, uint64_t);
	static const struct {
		const char *name;
		const char *sym;
	} names[] = {
		{ "disable_ptrauth", "posix_spawnattr_disable_ptr_auth_a_keys_np" },
		{ "alt_rosetta", "posix_spawnattr_set_alt_rosetta_np" },
		{ "conclave_id", "posix_spawnattr_set_conclave_id_np" },
		{ "conclave_mem", "posix_spawnattr_set_conclavememlimit_ext" },
		{ "crash_deadline", "posix_spawnattr_set_crash_behavior_deadline_np" },
		{ "crash_count", "posix_spawnattr_set_crash_count_np" },
		{ "filedesc_limit", "posix_spawnattr_set_filedesclimit_ext" },
		{ "kqworkloop", "posix_spawnattr_set_kqworklooplimit_ext" },
		{ "platform", "posix_spawnattr_set_platform_np" },
		{ "portlimits", "posix_spawnattr_set_portlimits_ext" },
		{ "ptrauth_port", "posix_spawnattr_set_ptrauth_task_port_np" },
		{ "subsystem_root", "posix_spawnattr_set_subsystem_root_path_np" },
		{ "sec_shims", "posix_spawnattr_set_use_sec_transition_shims_np" },
		{ "dataless", "posix_spawnattr_setdataless_iopolicy_np" },
	};
	uint64_t vals[4] = { 0, 1, 2, ~(uint64_t)0 };
	size_t i, j;

	case_dir("spawnattr2");
	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		setter fn = (setter)sym(names[i].sym);

		if (fn == NULL) {
			emit("spawnattr2.%s missing", names[i].name);
			continue;
		}
		{
			char label[128];

			snprintf(label, sizeof(label), "spawnattr2.%s.null", names[i].name);
			CALL_EMIT(label, fn(NULL, 0));
		}
		for (j = 0; j < 4; j++) {
			posix_spawnattr_t a2;
			char label[128];

			/* Private APIs with no SDK declaration: the host
			 * SIGSEGVs on the value cases, so the parameter
			 * is not a plain integer and its type is unknown. */
			if (strcmp(names[i].name, "conclave_id") == 0 ||
			    strcmp(names[i].name, "subsystem_root") == 0) {
				emit("spawnattr2.%s.v=%llu skipped host_sigsegv",
				    names[i].name, (unsigned long long)vals[j]);
				continue;
			}
			posix_spawnattr_init(&a2);
			snprintf(label, sizeof(label), "spawnattr2.%s.v=%llu",
			    names[i].name, (unsigned long long)vals[j]);
			CALL_EMIT(label, fn(&a2, vals[j]));
			posix_spawnattr_destroy(&a2);
		}
	}
}

static void
case_fcntl(void)
{
	struct flock fl;
	struct radvisory ra;
	fstore_t fs;
	char buf[PATH_MAX];
	int fd, fd2, r, cloexec;

	case_dir("fcntl");
	write_file("f", "hello", 0644);
	fd = open("f", O_RDWR);
	memset(&ra, 0, sizeof(ra));
	ra.ra_offset = 0;
	ra.ra_count = 5;
	errno = 0;
	r = fcntl(fd, F_RDADVISE, &ra);
	emit("fcntl.rdadvise r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_NOCACHE, 1);
	emit("fcntl.nocache r=%d errno=%d", r, errno);
	memset(&fs, 0, sizeof(fs));
	fs.fst_flags = F_ALLOCATECONTIG;
	fs.fst_posmode = F_PEOFPOSMODE;
	fs.fst_offset = 0;
	fs.fst_length = 4096;
	errno = 0;
	r = fcntl(fd, F_PREALLOCATE, &fs);
	emit("fcntl.prealloc r=%d errno=%d flags=0x%x bytes=%llu", r, errno,
	    fs.fst_flags, (unsigned long long)fs.fst_bytesalloc);
	errno = 0;
	r = fcntl(fd, F_FULLFSYNC);
	emit("fcntl.fullfsync r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_GETNOSIGPIPE);
	emit("fcntl.getnosigpipe r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_SETNOSIGPIPE, 1);
	emit("fcntl.setnosigpipe r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_GETPROTECTIONCLASS);
	emit("fcntl.getprot r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_SETPROTECTIONCLASS, 0);
	emit("fcntl.setprot r=%d errno=%d", r, errno);
	fd2 = fcntl(fd, F_DUPFD_CLOEXEC, 10);
	cloexec = fd2 >= 10 ? (fcntl(fd2, F_GETFD) & FD_CLOEXEC) != 0 : 0;
	emit("fcntl.dupfd_cloexec ok=%d cloexec=%d", fd2 >= 10, cloexec);
	if (fd2 >= 0) {
		close(fd2);
	}
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	fl.l_start = 0;
	fl.l_len = 2;
	errno = 0;
	r = fcntl(fd, F_SETLK, &fl);
	emit("fcntl.setlk r=%d errno=%d", r, errno);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	fl.l_start = 0;
	fl.l_len = 2;
	errno = 0;
	r = fcntl(fd, F_GETLK, &fl);
	emit("fcntl.getlk_self r=%d type=%d errno=%d", r, fl.l_type, errno);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	r = fcntl(fd, F_GETPATH, buf);
	emit("fcntl.getpath r=%d suffix=%d", r,
	    r == 0 && strlen(buf) >= 2 && strcmp(buf + strlen(buf) - 2, "/f") == 0);
	close(fd);
}

static void
case_attrlist(void)
{
	struct attrlist al;
	char buf[4096];
	int fd, r;
	uint32_t len = 0, objtype = 0;
	attrreference_t *ref = NULL;
	int name_ok = 0;

	case_dir("attrlist");
	write_file("f", "hello", 0644);
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE;
	memset(buf, 0, sizeof(buf));
	errno = 0;
	r = getattrlist("f", &al, buf, sizeof(buf), 0);
	emit("attrlist.get r=%d errno=%d", r, errno);
	if (r == 0) {
		len = *(uint32_t *)buf;
		ref = (attrreference_t *)(buf + 4 + 5 * sizeof(uint32_t));
		objtype = *(uint32_t *)(buf + 4 + 5 * sizeof(uint32_t) + sizeof(attrreference_t));
		if (ref->attr_dataoffset != 0) {
			char *nm = ((char *)ref) + ref->attr_dataoffset;

			name_ok = strcmp(nm, "f") == 0 &&
			    ref->attr_length == strlen(nm) + 1;
		}
		emit("attrlist.getbuf len_gt0=%d ret_eq=%d objtype=%d name_ok=%d",
		    len > 0,
		    *(uint32_t *)(buf + 4) == al.commonattr &&
		    *(uint32_t *)(buf + 8) == 0,
		    objtype, name_ok);
	}
	errno = 0;
	r = getattrlist("f", &al, buf, 1, 0);
	emit("attrlist.small r=%d errno=%d", r, errno);
	errno = 0;
	r = getattrlist("missing", &al, buf, sizeof(buf), 0);
	emit("attrlist.missing r=%d errno=%d", r, errno);
	errno = 0;
	r = getattrlist(NULL, &al, buf, sizeof(buf), 0);
	emit("attrlist.nullpath r=%d errno=%d", r, errno);
	fd = open("f", O_RDONLY);
	errno = 0;
	r = fgetattrlist(fd, &al, buf, sizeof(buf), 0);
	emit("attrlist.fget r=%d errno=%d", r, errno);
	errno = 0;
	r = fgetattrlist(-1, &al, buf, sizeof(buf), 0);
	emit("attrlist.fget_badfd r=%d errno=%d", r, errno);
	close(fd);
}

static void
case_procinfo(void)
{
	struct proc_bsdinfo bi;
	struct proc_taskinfo ti;
	char name[64], exe[PATH_MAX], *base;
	uint32_t sz = sizeof(exe);
	int r, eq;

	case_dir("procinfo");
	memset(&bi, 0, sizeof(bi));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDTBSDINFO, 0, &bi, sizeof(bi));
	emit("proc.bsd r_eq_size=%d pid_eq=%d errno=%d",
	    r == (int)sizeof(bi), bi.pbi_pid == (uint32_t)getpid(), errno);
	memset(&ti, 0, sizeof(ti));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDTASKINFO, 0, &ti, sizeof(ti));
	emit("proc.task r_eq_size=%d errno=%d",
	    r == (int)sizeof(ti), errno);
	errno = 0;
	r = proc_pidinfo(getpid(), 0x1234, 0, &bi, sizeof(bi));
	emit("proc.badflavor r=%d errno=%d", r, errno);
	errno = 0;
	r = proc_pidinfo(-1, PROC_PIDTBSDINFO, 0, &bi, sizeof(bi));
	emit("proc.badpid r=%d errno=%d", r, errno);
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDTBSDINFO, 0, NULL, 0);
	emit("proc.null r=%d errno=%d", r, errno);
	memset(name, 0, sizeof(name));
	base = NULL;
	if (_NSGetExecutablePath(exe, &sz) == 0) {
		base = strrchr(exe, '/');
		base = base ? base + 1 : exe;
	}
	errno = 0;
	r = proc_name(getpid(), name, sizeof(name));
	eq = base != NULL && strncmp(name, base, strlen(name)) == 0;
	emit("proc.name r_gt0=%d eq=%d errno=%d", r > 0, eq, errno);
	errno = 0;
	r = proc_name(-1, name, sizeof(name));
	emit("proc.name_badpid r=%d errno=%d", r, errno);
}

static void
case_aio(void)
{
	struct aiocb cb;
	const struct aiocb *list[1];
	struct timespec ts;
	char wbuf[4] = "abc", rbuf[8];
	int fd, r;

	case_dir("aio");
	write_file("f", "", 0644);
	fd = open("f", O_RDWR);

	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = wbuf;
	cb.aio_nbytes = 3;
	cb.aio_offset = 0;
	errno = 0;
	r = aio_write(&cb);
	emit("aio.write r=%d errno=%d", r, errno);
	list[0] = &cb;
	errno = 0;
	r = aio_suspend(list, 1, NULL);
	emit("aio.suspend r=%d errno=%d", r, errno);
	emit("aio.write_error e=%d", aio_error(&cb));
	emit("aio.write_return r=%d", aio_return(&cb));

	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = rbuf;
	cb.aio_nbytes = 3;
	cb.aio_offset = 0;
	errno = 0;
	r = aio_read(&cb);
	emit("aio.read r=%d errno=%d", r, errno);
	list[0] = &cb;
	errno = 0;
	r = aio_suspend(list, 1, NULL);
	emit("aio.read_suspend r=%d errno=%d", r, errno);
	emit("aio.read_error e=%d", aio_error(&cb));
	r = aio_return(&cb);
	memcpy(rbuf + 3, "", 1);
	emit("aio.read_return r=%d content=%d", r, strcmp(rbuf, "abc") == 0);

	memset(&ts, 0, sizeof(ts));
	errno = 0;
	r = aio_suspend(NULL, 0, &ts);
	emit("aio.suspend_empty r=%d errno=%d", r, errno);
	errno = 0;
	r = aio_write(NULL);
	emit("aio.write_null r=%d errno=%d", r, errno);
	errno = 0;
	r = aio_return(NULL);
	emit("aio.return_null r=%d errno=%d", r, errno);
	close(fd);
}

static void
case_names(void)
{
	sem_t *sp;
	int fd, r;

	errno = 0;
	fd = shm_open("C175nolead", O_RDWR, 0600);
	emit("names.shm_nolead ok=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		close(fd);
		shm_unlink("C175nolead");
	}
	shm_unlink("/C175shm");
	errno = 0;
	fd = shm_open("/C175shm", O_CREAT | O_RDWR | O_EXCL, 0600);
	emit("names.shm_create ok=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		close(fd);
	}
	errno = 0;
	r = shm_unlink("/C175shm");
	emit("names.shm_unlink r=%d errno=%d", r, errno);
	errno = 0;
	r = shm_unlink("/C175shm");
	emit("names.shm_unlink2 r=%d errno=%d", r, errno);
	errno = 0;
	sp = sem_open("C175nolead", O_CREAT, 0600, 1);
	emit("names.sem_nolead ok=%d errno=%d", sp != SEM_FAILED, errno);
	if (sp != SEM_FAILED) {
		sem_close(sp);
		sem_unlink("C175nolead");
	}
	errno = 0;
	r = sem_unlink("/C175nosuch");
	emit("names.sem_unlink_missing r=%d errno=%d", r, errno);
	errno = 0;
	sp = sem_open("/C175nosuch", 0);
	emit("names.sem_open_missing ok=%d errno=%d", sp != SEM_FAILED, errno);
	if (sp != SEM_FAILED) {
		sem_close(sp);
	}
}

static void
case_mmap(void)
{
	char *p;
	size_t pg = (size_t)getpagesize();
	char vec = 0;
	int r;

	p = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	emit("mmap.anon ok=%d", p != MAP_FAILED);
	if (p == MAP_FAILED) {
		return;
	}
	p[0] = 1;
	errno = 0;
	r = mprotect(p, pg, PROT_READ);
	emit("mmap.mprotect r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, pg, MADV_DONTNEED);
	emit("mmap.madvise r=%d errno=%d", r, errno);
	errno = 0;
	r = msync(p, pg, MS_SYNC);
	emit("mmap.msync r=%d errno=%d", r, errno);
	errno = 0;
	r = mincore(p, pg, &vec);
	emit("mmap.mincore r=%d resident=%d errno=%d", r, vec & 1, errno);
	errno = 0;
	r = madvise(p, pg, 0x7fff);
	emit("mmap.madvise_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = munmap(p, 0);
	emit("mmap.munmap_zero r=%d errno=%d", r, errno);
	errno = 0;
	r = munmap(p, pg);
	emit("mmap.munmap r=%d errno=%d", r, errno);
	errno = 0;
	r = mincore(p, pg, &vec);
	emit("mmap.mincore_gone r=%d errno=%d", r, errno);
}

static void
case_ulock(void)
{
	extern int __ulock_wait(uint32_t, void *, uint64_t, uint32_t);
	extern int __ulock_wake(uint32_t, void *, uint64_t);
extern mach_port_t mach_reply_port(void);
	uint32_t v = 0;
	int r;

	errno = 0;
	r = __ulock_wake(1, &v, 0);
	emit("ulock.wake_none r=%d errno=%d", r, errno);
	errno = 0;
	r = __ulock_wait(1, &v, 0, 1000);
	emit("ulock.wait_timeout0 r=%d errno=%d", r, errno);
	errno = 0;
	r = __ulock_wait(1, &v, 1, 0);
	emit("ulock.wait_mismatch r=%d errno=%d", r, errno);
	errno = 0;
	r = __ulock_wake(1, &v, 0x100);
	emit("ulock.wake_all_none r=%d errno=%d", r, errno);
}


static volatile sig_atomic_t g_flag;

static void
handler_usr1(int sig)
{
	(void)sig;
	g_flag = 1;
}

static void
case_pipeflags(void)
{
	struct winsize ws;
	int p[2], r, n, fl;
	char buf[8];

	case_dir("pipeflags");
	errno = 0;
	r = pipe(p);
	emit("pipe.create r=%d errno=%d", r, errno);
	if (r != 0) {
		return;
	}
	emit("pipe.getfd rd=%d wr=%d", fcntl(p[0], F_GETFD), fcntl(p[1], F_GETFD));
	fl = fcntl(p[0], F_GETFL);
	errno = 0;
	r = fcntl(p[0], F_SETFL, fl | O_NONBLOCK);
	emit("pipe.setfl_nonblock r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)read(p[0], buf, 1);
	emit("pipe.read_empty r=%d errno=%d", r, errno);
	write(p[1], "hello", 5);
	n = -1;
	errno = 0;
	r = ioctl(p[0], FIONREAD, &n);
	emit("pipe.fionread r=%d n=%d errno=%d", r, n, errno);
	read(p[0], buf, 2);
	n = -1;
	r = ioctl(p[0], FIONREAD, &n);
	emit("pipe.fionread2 r=%d n=%d errno=%d", r, n, errno);
	errno = 0;
	r = ioctl(p[0], TIOCGWINSZ, &ws);
	emit("pipe.winsize r=%d errno=%d", r, errno);
	close(p[0]);
	close(p[1]);
}

static void
case_selpoll(void)
{
	struct pollfd pfd;
	struct timeval tv;
	fd_set rfds;
	struct kevent kev, out;
	struct timespec ts0 = { 0, 0 };
	int p[2], r, kq;

	case_dir("selpoll");
	pipe(p);
	write(p[1], "hello", 5);

	errno = 0;
	r = poll(NULL, 0, 0);
	emit("selpoll.poll_empty r=%d errno=%d", r, errno);
	pfd.fd = p[0];
	pfd.events = POLLIN;
	pfd.revents = 0;
	errno = 0;
	r = poll(&pfd, 1, 0);
	emit("selpoll.poll_read r=%d revents_in=%d errno=%d", r,
	    (pfd.revents & POLLIN) != 0, errno);
	pfd.fd = 9999;
	pfd.events = POLLIN;
	pfd.revents = 0;
	errno = 0;
	r = poll(&pfd, 1, 0);
	emit("selpoll.poll_badfd r=%d nval=%d errno=%d", r,
	    (pfd.revents & POLLNVAL) != 0, errno);

	tv.tv_sec = 0;
	tv.tv_usec = 0;
	errno = 0;
	r = select(0, NULL, NULL, NULL, &tv);
	emit("selpoll.select_empty r=%d errno=%d", r, errno);
	FD_ZERO(&rfds);
	FD_SET(p[0], &rfds);
	tv.tv_sec = 0;
	tv.tv_usec = 0;
	errno = 0;
	r = select(p[0] + 1, &rfds, NULL, NULL, &tv);
	emit("selpoll.select_read r=%d isset=%d errno=%d", r,
	    FD_ISSET(p[0], &rfds) != 0, errno);
	errno = 0;
	r = select(-1, NULL, NULL, NULL, &tv);
	emit("selpoll.select_neg r=%d errno=%d", r, errno);

	kq = kqueue();
	emit("selpoll.kqueue ok=%d", kq >= 0);
	EV_SET(&kev, p[0], EVFILT_READ, EV_ADD, 0, 0, NULL);
	errno = 0;
	r = kevent(kq, &kev, 1, &out, 1, &ts0);
	emit("selpoll.kevent r=%d filter_read=%d data5=%d errno=%d", r,
	    out.filter == EVFILT_READ, out.data == 5, errno);
	EV_SET(&kev, 9999, EVFILT_READ, EV_ADD, 0, 0, NULL);
	errno = 0;
	r = kevent(kq, &kev, 1, &out, 1, &ts0);
	emit("selpoll.kevent_badfd r=%d error=%d data=%d errno=%d", r,
	    (out.flags & EV_ERROR) != 0, (int)out.data, errno);
	close(kq);
	close(p[0]);
	close(p[1]);
}

static void
case_sigops(void)
{
	struct sigaction sa, old;
	sigset_t ss, pend;
	int r;

	case_dir("sigops");
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler_usr1;
	sigemptyset(&sa.sa_mask);
	errno = 0;
	r = sigaction(SIGUSR1, &sa, &old);
	emit("sig.action r=%d old_dfl=%d errno=%d", r, old.sa_handler == SIG_DFL, errno);
	errno = 0;
	r = sigaction(-1, &sa, &old);
	emit("sig.action_bad r=%d errno=%d", r, errno);
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR1);
	r = sigprocmask(SIG_BLOCK, &ss, NULL);
	sigpending(&pend);
	emit("sig.block r=%d pending=%d", r, sigismember(&pend, SIGUSR1) == 1);
	raise(SIGUSR1);
	emit("sig.raise_blocked flag=%d", g_flag != 0);
	sigprocmask(SIG_UNBLOCK, &ss, NULL);
	emit("sig.unblock flag=%d", g_flag != 0);
	errno = 0;
	r = kill(getpid(), 0);
	emit("sig.kill0 r=%d errno=%d", r, errno);
	errno = 0;
	r = kill(getpid(), -1);
	emit("sig.kill_badsig r=%d errno=%d", r, errno);
	errno = 0;
	r = kill(0x7ffffff0, 0);
	emit("sig.kill_nopid r=%d errno=%d", r, errno);
}

static void
case_procfd(void)
{
	struct vnode_fdinfowithpath vp;
	struct proc_fdinfo fds[64];
	uint64_t rbuf[64];
	int fd, r;
	size_t plen;

	case_dir("procfd");
	write_file("f", "hello", 0644);
	fd = open("f", O_RDONLY);
	memset(&vp, 0, sizeof(vp));
	errno = 0;
	r = proc_pidfdinfo(getpid(), fd, PROC_PIDFDVNODEPATHINFO, &vp, sizeof(vp));
	plen = strlen(vp.pvip.vip_path);
	emit("procfd.vnode r_eq_size=%d suffix=%d errno=%d",
	    r == (int)sizeof(vp),
	    plen >= 2 && strcmp(vp.pvip.vip_path + plen - 2, "/f") == 0, errno);
	errno = 0;
	r = proc_pidfdinfo(getpid(), 9999, PROC_PIDFDVNODEPATHINFO, &vp, sizeof(vp));
	emit("procfd.badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDLISTFDS, 0, fds, sizeof(fds));
	emit("proc.fds r_gt0=%d mult=%d errno=%d", r > 0,
	    r > 0 && r % (int)sizeof(struct proc_fdinfo) == 0, errno);
	memset(rbuf, 0, sizeof(rbuf));
	errno = 0;
	r = proc_pid_rusage(getpid(), RUSAGE_INFO_V2, (rusage_info_t *)rbuf);
	emit("proc.rusage r=%d errno=%d", r, errno);
	close(fd);
}

static void
case_renamex(void)
{
	int r;

	case_dir("renamex");
	write_file("a", "A", 0644);
	write_file("b", "B", 0644);
	errno = 0;
	r = renamex_np("a", "c", 0);
	emit("renamex.basic r=%d errno=%d", r, errno);
	errno = 0;
	r = renamex_np("b", "c", RENAME_EXCL);
	emit("renamex.excl_exist r=%d errno=%d", r, errno);
	errno = 0;
	r = renamex_np("a", "b", 0);
	emit("renamex.missing r=%d errno=%d", r, errno);
	errno = 0;
	r = renamex_np("c", "b", RENAME_SWAP);
	emit("renamex.swap r=%d errno=%d b_is_a=%d c_is_b=%d", r, errno,
	    file_eq("b", "A"), file_eq("c", "B"));
	errno = 0;
	r = renamex_np("c", "b", 0x4000);
	emit("renamex.badflag r=%d errno=%d", r, errno);
}

static void
case_iopolicy(void)
{
	int r, v;

	errno = 0;
	v = getiopolicy_np(IOPOL_TYPE_DISK, IOPOL_SCOPE_THREAD);
	emit("iop.get_disk_thread v=%d errno=%d", v, errno);
	errno = 0;
	r = setiopolicy_np(IOPOL_TYPE_DISK, IOPOL_SCOPE_THREAD, IOPOL_THROTTLE);
	emit("iop.set_throttle r=%d errno=%d", r, errno);
	v = getiopolicy_np(IOPOL_TYPE_DISK, IOPOL_SCOPE_THREAD);
	emit("iop.get2 v=%d", v);
	setiopolicy_np(IOPOL_TYPE_DISK, IOPOL_SCOPE_THREAD, IOPOL_DEFAULT);
	errno = 0;
	r = setiopolicy_np(999, 0, 0);
	emit("iop.set_badtype r=%d errno=%d", r, errno);
	errno = 0;
	v = getiopolicy_np(IOPOL_TYPE_DISK, 999);
	emit("iop.get_badscope v=%d errno=%d", v, errno);
	errno = 0;
	r = setiopolicy_np(IOPOL_TYPE_VFS_ATIME_UPDATES, IOPOL_SCOPE_PROCESS, 12345);
	emit("iop.set_badpolicy r=%d errno=%d", r, errno);
}

static void
case_times(void)
{
	struct timespec ts1, ts2, res, z;
	struct timeval tv;
	mach_timebase_info_data_t tb;
	int r;

	memset(&ts1, 0, sizeof(ts1));
	memset(&ts2, 0, sizeof(ts2));
	errno = 0;
	r = clock_gettime(CLOCK_MONOTONIC, &ts1);
	r |= clock_gettime(CLOCK_MONOTONIC, &ts2);
	emit("times.monotonic r=%d ns_ok=%d inc=%d", r,
	    ts1.tv_nsec < 1000000000 && ts2.tv_nsec < 1000000000,
	    ts2.tv_sec > ts1.tv_sec ||
	    (ts2.tv_sec == ts1.tv_sec && ts2.tv_nsec >= ts1.tv_nsec));
	errno = 0;
	r = clock_gettime(CLOCK_REALTIME, &ts1);
	emit("times.realtime r=%d ns_ok=%d", r, ts1.tv_nsec < 1000000000);
	errno = 0;
	r = clock_gettime(CLOCK_UPTIME_RAW, &ts1);
	emit("times.uptime r=%d ns_ok=%d", r, ts1.tv_nsec < 1000000000);
	errno = 0;
	r = clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts1);
	emit("times.cpu r=%d ns_ok=%d", r, ts1.tv_nsec < 1000000000);
	errno = 0;
	r = clock_gettime(-1, &ts1);
	emit("times.bad r=%d errno=%d", r, errno);
	errno = 0;
	r = clock_getres(CLOCK_MONOTONIC, &res);
	emit("times.res r=%d ok=%d errno=%d", r,
	    res.tv_sec == 0 && res.tv_nsec > 0 && res.tv_nsec <= 1000000000, errno);
	errno = 0;
	r = gettimeofday(&tv, NULL);
	emit("times.gettimeofday r=%d us_ok=%d errno=%d", r,
	    tv.tv_usec >= 0 && tv.tv_usec < 1000000, errno);
	z.tv_sec = 0;
	z.tv_nsec = 0;
	errno = 0;
	r = nanosleep(&z, NULL);
	emit("times.nanosleep0 r=%d errno=%d", r, errno);
	emit("times.mach_abs_gt0=%d", mach_absolute_time() > 0);
	r = mach_timebase_info(&tb);
	emit("times.timebase kr=%d ok=%d", r, tb.numer > 0 && tb.denom > 0);
	emit("times.wait_until=%d", mach_wait_until(mach_absolute_time()));
}

static void
case_spawnp(void)
{
	posix_spawnattr_t at;
	pid_t pid;
	char exe[PATH_MAX], dir[PATH_MAX], pathenv[PATH_MAX + 8], *slash, *cmd;
	char *argv[3], *envp[2];
	uint32_t sz = sizeof(exe);
	sigset_t ss;
	int r, st;

	case_dir("spawnp");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("spawnp noexe");
		return;
	}
	strlcpy(dir, exe, sizeof(dir));
	slash = strrchr(dir, '/');
	if (slash != NULL) {
		*slash = '\0';
	}
	cmd = slash != NULL ? slash + 1 : exe;
	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK);
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR1);
	posix_spawnattr_setsigmask(&at, &ss);
	snprintf(pathenv, sizeof(pathenv), "PATH=%s", dir);
	setenv("PATH", dir, 1);
	envp[0] = pathenv;
	envp[1] = NULL;
	argv[0] = (char *)"C175-probe";
	argv[1] = "--child-sigmask";
	argv[2] = NULL;
	errno = 0;
	r = posix_spawnp(&pid, cmd, NULL, &at, argv, envp);
	emit("spawnp.call r=%d errno=%d", r, errno);
	if (r == 0) {
		waitpid(pid, &st, 0);
		emit("spawnp.child exit=%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	}
	posix_spawnattr_destroy(&at);
	errno = 0;
	r = posix_spawnp(&pid, "C175nosuchcmd", NULL, NULL, argv, envp);
	emit("spawnp.missing r=%d errno=%d", r, errno);
}

static void
case_csm(void)
{
	extern int proc_set_csm(unsigned int);
	extern int proc_setthread_csm(unsigned int);
	extern int proc_set_no_smt(void);
	extern int proc_setthread_no_smt(void);
	unsigned int v[7] = { 0, 1, 2, 3, 7, 8, 0xffffffffu };
	size_t i;
	int r;

	case_dir("csm");
	for (i = 0; i < 7; i++) {
		errno = 0;
		r = proc_set_csm(v[i]);
		emit("csm.proc v=%u r=%d errno=%d", v[i], r, errno);
		errno = 0;
		r = proc_setthread_csm(v[i]);
		emit("csm.thread v=%u r=%d errno=%d", v[i], r, errno);
	}
	errno = 0;
	r = proc_set_no_smt();
	emit("csm.proc_no_smt r=%d errno=%d", r, errno);
	errno = 0;
	r = proc_setthread_no_smt();
	emit("csm.thread_no_smt r=%d errno=%d", r, errno);
}

static void
case_getattrlistbulk(void)
{
	struct attrlist al;
	char buf[4096];
	int fd, n, total = 0, calls = 0, last = -1, err = 0;

	case_dir("galb");
	mkdir("d", 0700);
	write_file("d/a", "a", 0644);
	write_file("d/b", "bb", 0644);
	write_file("d/c", "ccc", 0644);
	memset(&al, 0, sizeof(al));
	al.bitmapcount = ATTR_BIT_MAP_COUNT;
	al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE;

	fd = open("d", O_RDONLY);
	errno = 0;
	while ((n = getattrlistbulk(fd, &al, buf, sizeof(buf), 0)) > 0) {
		total += n;
		calls++;
		last = n;
		if (calls > 8) {
			break;
		}
	}
	if (n < 0) {
		err = errno;
	}
	emit("galb.read calls=%d total=%d last=%d final=%d errno=%d",
	    calls, total, last, n, err);
	close(fd);

	fd = open("d", O_RDONLY);
	errno = 0;
	n = getattrlistbulk(fd, &al, buf, 4, 0);
	emit("galb.small n=%d errno=%d", n, errno);
	close(fd);

	fd = open("d/a", O_RDONLY);
	errno = 0;
	n = getattrlistbulk(fd, &al, buf, sizeof(buf), 0);
	emit("galb.file n=%d errno=%d", n, errno);
	close(fd);

	errno = 0;
	n = getattrlistbulk(-1, &al, buf, sizeof(buf), 0);
	emit("galb.badfd n=%d errno=%d", n, errno);
}

static void
case_copyfile(void)
{
	int (*cp)(const char *, const char *, void *, uint32_t);
	int (*fc)(int, int, void *, uint32_t);
	void *(*sa)(void);
	int (*sf)(void *);
	struct stat ss, ds;
	int r, sfd, dfd, mode_eq = 0;
	void *st;

	case_dir("copyfile");
	cp = (int (*)(const char *, const char *, void *, uint32_t))sym("copyfile");
	fc = (int (*)(int, int, void *, uint32_t))sym("fcopyfile");
	sa = (void *(*)(void))sym("copyfile_state_alloc");
	sf = (int (*)(void *))sym("copyfile_state_free");
	if (cp == NULL) {
		emit("copyfile missing");
		return;
	}
	write_file("src", "hello", 0640);

	errno = 0;
	r = cp("src", "dst", NULL, COPYFILE_ALL);
	stat("src", &ss);
	stat("dst", &ds);
	mode_eq = (ss.st_mode & 07777) == (ds.st_mode & 07777);
	emit("copyfile.all r=%d errno=%d content=%d mode_eq=%d",
	    r, errno, file_eq("dst", "hello"), mode_eq);

	errno = 0;
	r = cp("src", "dst", NULL, COPYFILE_EXCL);
	emit("copyfile.excl r=%d errno=%d", r, errno);

	errno = 0;
	r = cp("missing", "dst2", NULL, COPYFILE_ALL);
	emit("copyfile.missing r=%d errno=%d", r, errno);

	errno = 0;
	r = cp("src", "dst2", NULL, COPYFILE_DATA);
	emit("copyfile.data r=%d errno=%d content=%d",
	    r, errno, file_eq("dst2", "hello"));

	if (fc != NULL && sa != NULL && sf != NULL) {
		sfd = open("src", O_RDONLY);
		dfd = open("dst3", O_CREAT | O_TRUNC | O_WRONLY, 0644);
		st = sa();
		errno = 0;
		r = fc(sfd, dfd, st, COPYFILE_DATA);
		emit("copyfile.fcopy r=%d errno=%d content=%d",
		    r, errno, file_eq("dst3", "hello"));
		sf(st);
		close(sfd);
		close(dfd);
	} else {
		emit("copyfile.fcopy missing");
	}
}

static void
case_clonefile(void)
{
	int (*cf)(const char *, const char *, uint32_t);
	int (*cfa)(int, const char *, int, const char *, uint32_t);
	int (*fcfa)(int, int, const char *, uint32_t);
	struct stat ss, ds;
	int r, fd, mode_eq = 0;

	case_dir("clonefile");
	cf = (int (*)(const char *, const char *, uint32_t))sym("clonefile");
	cfa = (int (*)(int, const char *, int, const char *, uint32_t))sym("clonefileat");
	fcfa = (int (*)(int, int, const char *, uint32_t))sym("fclonefileat");
	if (cf == NULL) {
		emit("clonefile missing");
		return;
	}
	write_file("src", "hello", 0640);

	errno = 0;
	r = cf("src", "dst", 0);
	stat("src", &ss);
	stat("dst", &ds);
	mode_eq = (ss.st_mode & 07777) == (ds.st_mode & 07777);
	emit("clonefile.basic r=%d errno=%d content=%d mode_eq=%d",
	    r, errno, file_eq("dst", "hello"), mode_eq);

	errno = 0;
	r = cf("src", "dst", 0);
	emit("clonefile.exist r=%d errno=%d", r, errno);

	errno = 0;
	r = cf("missing", "dst2", 0);
	emit("clonefile.missing r=%d errno=%d", r, errno);

	errno = 0;
	r = cf("src", "dst3", 0x40000000);
	emit("clonefile.badflag r=%d errno=%d", r, errno);

	if (cfa != NULL) {
		errno = 0;
		r = cfa(AT_FDCWD, "src", AT_FDCWD, "dst4", 0);
		emit("clonefileat.basic r=%d errno=%d content=%d",
		    r, errno, file_eq("dst4", "hello"));
	} else {
		emit("clonefileat missing");
	}

	if (fcfa != NULL) {
		fd = open("src", O_RDONLY);
		errno = 0;
		r = fcfa(fd, AT_FDCWD, "dst5", 0);
		emit("fclonefileat.basic r=%d errno=%d content=%d",
		    r, errno, file_eq("dst5", "hello"));
		close(fd);
	} else {
		emit("fclonefileat missing");
	}
}

static void
case_spawnattrs(void)
{
	posix_spawnattr_t at;
	short fl = -1;
	pid_t pg = -1;
	sigset_t ss, gs;
	int r;
	int (*lt)(void *, uint64_t);
	int (*cb)(void *, uint64_t);
	int (*sap)(void *, size_t, void *, void *, size_t *);
	int (*gap)(void *, size_t, void *, void *, size_t *);
	cpu_type_t pref[2] = { CPU_TYPE_ARM64, CPU_TYPE_X86_64 };
	cpu_type_t got[2] = { 0, 0 };
	cpu_subtype_t prefsub[2] = { 0, 3 };
	cpu_subtype_t gotsub[2] = { 0, 0 };
	size_t count, gotcount = 0;

	case_dir("spawnattrs");
	r = posix_spawnattr_init(&at);
	emit("spawnattr.init r=%d", r);
	r = posix_spawnattr_getflags(&at, &fl);
	emit("spawnattr.getflags0 r=%d fl=%d", r, fl);
	r = posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK);
	emit("spawnattr.setflags r=%d", r);
	r = posix_spawnattr_getflags(&at, &fl);
	emit("spawnattr.getflags1 r=%d eq=%d", r,
	    fl == (POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK));
	r = posix_spawnattr_setpgroup(&at, 4321);
	r |= posix_spawnattr_getpgroup(&at, &pg);
	emit("spawnattr.pgroup r=%d eq=%d", r, pg == 4321);
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR1);
	r = posix_spawnattr_setsigmask(&at, &ss);
	r |= posix_spawnattr_getsigmask(&at, &gs);
	emit("spawnattr.sigmask r=%d eq=%d", r, sigismember(&gs, SIGUSR1));
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR2);
	r = posix_spawnattr_setsigdefault(&at, &ss);
	r |= posix_spawnattr_getsigdefault(&at, &gs);
	emit("spawnattr.sigdefault r=%d eq=%d", r, sigismember(&gs, SIGUSR2));

	lt = (int (*)(void *, uint64_t))sym("posix_spawnattr_set_launch_type_np");
	cb = (int (*)(void *, uint64_t))sym("posix_spawnattr_set_crash_behavior_np");
	sap = (int (*)(void *, size_t, void *, void *, size_t *))sym("posix_spawnattr_setarchpref_np");
	gap = (int (*)(void *, size_t, void *, void *, size_t *))sym("posix_spawnattr_getarchpref_np");
	if (lt != NULL) {
		uint64_t vals[4] = { 0, 1, 2, 0xffffffffULL };
		size_t i;

		errno = 0;
		r = lt(NULL, 0);
		emit("spawnattr.launch_null r=%d errno=%d", r, errno);
		for (i = 0; i < 4; i++) {
			posix_spawnattr_t a2;

			posix_spawnattr_init(&a2);
			r = lt(&a2, vals[i]);
			emit("spawnattr.launch_v=%llu r=%d",
			    (unsigned long long)vals[i], r);
			posix_spawnattr_destroy(&a2);
		}
	} else {
		emit("spawnattr.launch missing");
	}
	if (cb != NULL) {
		uint64_t vals[4] = { 0, 1, 2, 0xffffffffULL };
		size_t i;

		errno = 0;
		r = cb(NULL, 0);
		emit("spawnattr.crash_null r=%d errno=%d", r, errno);
		for (i = 0; i < 4; i++) {
			posix_spawnattr_t a2;

			posix_spawnattr_init(&a2);
			r = cb(&a2, vals[i]);
			emit("spawnattr.crash_v=%llu r=%d",
			    (unsigned long long)vals[i], r);
			posix_spawnattr_destroy(&a2);
		}
	} else {
		emit("spawnattr.crash missing");
	}
	if (sap != NULL && gap != NULL) {
		count = 2;
		r = sap(&at, 2, pref, prefsub, &count);
		emit("spawnattr.setarchpref r=%d count=%zu", r, count);
		count = 2;
		r = gap(&at, 2, got, gotsub, &gotcount);
		emit("spawnattr.getarchpref r=%d count=%zu eq=%d", r, gotcount,
		    gotcount == 2 && got[0] == pref[0] && got[1] == pref[1] &&
		    gotsub[0] == prefsub[0] && gotsub[1] == prefsub[1]);
		count = 0;
		r = sap(&at, 0, pref, prefsub, &count);
		emit("spawnattr.setarchpref0 r=%d count=%zu", r, count);
		count = 0;
		r = gap(&at, 0, got, gotsub, &gotcount);
		emit("spawnattr.getarchpref0 r=%d count=%zu", r, gotcount);
		pref[0] = (cpu_type_t)0x1234;
		count = 1;
		r = sap(&at, 1, pref, prefsub, &count);
		emit("spawnattr.setarchpref_bad r=%d count=%zu", r, count);
	} else {
		emit("spawnattr.archpref missing");
	}

	posix_spawnattr_destroy(&at);
	errno = 0;
	r = posix_spawnattr_getflags(&at, &fl);
	emit("spawnattr.destroyed r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawnattr_setflags(NULL, 0);
	emit("spawnattr.null_setflags r=%d errno=%d", r, errno);
}

static void
case_spawnapply(void)
{
	posix_spawnattr_t at;
	char exe[PATH_MAX];
	uint32_t sz = sizeof(exe);
	char *argv[3];
	pid_t pid;
	int st, r;

	case_dir("spawnapply");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("spawnapply noexe");
		return;
	}
	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
	posix_spawnattr_setpgroup(&at, 0);
	argv[0] = exe;
	argv[1] = "--child-pgid";
	argv[2] = NULL;
	errno = 0;
	r = posix_spawn(&pid, exe, NULL, &at, argv, environ);
	emit("spawnapply.pgid r=%d errno=%d", r, errno);
	if (r == 0) {
		waitpid(pid, &st, 0);
		emit("spawnapply.pgid child_exit=%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	}
	posix_spawnattr_destroy(&at);
}

/* ---------------- C175: next ranked host-pinnable slice ---------------- */

static int
spawn_wait(const char *exe, posix_spawn_file_actions_t *fa,
    posix_spawnattr_t *at, char *const argv[], int *exitcode)
{
	pid_t pid;
	int st, r;

	*exitcode = -99;
	fflush(g_out);
	errno = 0;
	r = posix_spawn(&pid, exe, fa, at, argv, environ);
	if (r != 0) {
		return r;
	}
	if (waitpid(pid, &st, 0) != pid) {
		return -1;
	}
	*exitcode = WIFEXITED(st) ? WEXITSTATUS(st) : -WTERMSIG(st);
	return 0;
}

static int
read_first_line(const char *path, char *buf, size_t bufsz)
{
	int fd;
	ssize_t n;

	fd = open(path, O_RDONLY);
	if (fd < 0) {
		return -1;
	}
	n = read(fd, buf, bufsz - 1);
	close(fd);
	if (n <= 0) {
		return -1;
	}
	buf[n] = '\0';
	return 0;
}

static void
case_spawnfa2(void)
{
	posix_spawn_file_actions_t fa;
	char exe[PATH_MAX], num[16], num2[16], buf[256];
	uint32_t sz = sizeof(exe);
	char *argv[5];
	int r, fd, exitcode, ok;

	case_dir("spawnfa2");
	mkdir("sub", 0700);
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("spawnfa2 noexe");
		return;
	}
	argv[0] = exe;
	argv[1] = (char *)"--child-report";
	argv[2] = NULL;

	posix_spawn_file_actions_init(&fa);
	CALL_EMIT("spawnfa2.close_neg", posix_spawn_file_actions_addclose(&fa, -1));
	CALL_EMIT("spawnfa2.dup2_neg", posix_spawn_file_actions_adddup2(&fa, 0, -1));
	CALL_EMIT("spawnfa2.open_neg", posix_spawn_file_actions_addopen(&fa, -1, "x", O_RDONLY, 0));
	CALL_EMIT("spawnfa2.chdir_null", posix_spawn_file_actions_addchdir_np(&fa, NULL));
	posix_spawn_file_actions_destroy(&fa);
	CALL_EMIT("spawnfa2.after_destroy", posix_spawn_file_actions_addclose(&fa, 1));

	write_file("data", "xyz", 0644);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 3, "data", O_RDONLY, 0);
	posix_spawn_file_actions_adddup2(&fa, 3, 4);
	posix_spawn_file_actions_addclose(&fa, 3);
	posix_spawn_file_actions_addopen(&fa, 1, "out", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	snprintf(num, sizeof(num), "4");
	snprintf(num2, sizeof(num2), "3");
	argv[1] = (char *)"--child-fd";
	argv[2] = num;
	argv[3] = num2;
	argv[4] = NULL;
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("spawnfa2.order r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	ok = 0;
	if (read_first_line("out", buf, sizeof(buf)) == 0) {
		ok = strstr(buf, "fd4_open=1 fd3_open=0") != NULL;
	}
	emit("spawnfa2.order_report ok=%d", ok);
	argv[1] = (char *)"--child-report";
	argv[2] = NULL;
	argv[3] = NULL;
	argv[4] = NULL;

	fd = open("sub", O_RDONLY);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "out2", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	errno = 0;
	r = posix_spawn_file_actions_addfchdir_np(&fa, fd);
	emit("spawnfa2.fchdir_ok r=%d errno=%d", r, errno);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("spawnfa2.fchdir r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	if (read_first_line("out2", buf, sizeof(buf)) == 0) {
		emit("spawnfa2.fchdir_report %s", buf);
	} else {
		emit("spawnfa2.fchdir_report missing");
	}
	close(fd);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addchdir_np(&fa, "nodir");
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("spawnfa2.chdir_missing r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "nodir/out", O_CREAT | O_WRONLY, 0644);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("spawnfa2.open_missing r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);

	write_file("idata", "i", 0644);
	fd = open("idata", O_RDONLY);
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	snprintf(num, sizeof(num), "%d", fd);
	argv[1] = (char *)"--child-fd";
	argv[2] = num;
	argv[3] = (char *)"0";
	argv[4] = NULL;
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "out3", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("spawnfa2.cloexec r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	ok = 0;
	if (read_first_line("out3", buf, sizeof(buf)) == 0) {
		ok = strstr(buf, "_open=0") != NULL;
	}
	emit("spawnfa2.cloexec_report closed=%d", ok);

	posix_spawn_file_actions_init(&fa);
	errno = 0;
	r = posix_spawn_file_actions_addinherit_np(&fa, fd);
	emit("spawnfa2.inherit_ok r=%d errno=%d", r, errno);
	posix_spawn_file_actions_addopen(&fa, 1, "out4", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("spawnfa2.inherit r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	ok = 0;
	if (read_first_line("out4", buf, sizeof(buf)) == 0) {
		ok = strstr(buf, "_open=1") != NULL;
	}
	emit("spawnfa2.inherit_report open=%d", ok);
	close(fd);

	argv[1] = (char *)"--child-report";
	argv[2] = NULL;
	argv[3] = NULL;
	argv[4] = NULL;
	posix_spawn_file_actions_init(&fa);
	CALL_EMIT("spawnfa2.dup2_same", posix_spawn_file_actions_adddup2(&fa, 1, 1));
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("spawnfa2.dup2_same_spawn r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addclose(&fa, 0);
	posix_spawn_file_actions_addclose(&fa, 0);
	posix_spawn_file_actions_addopen(&fa, 1, "out5", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("spawnfa2.double_close r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	ok = 0;
	if (read_first_line("out5", buf, sizeof(buf)) == 0) {
		ok = strstr(buf, "stdin_closed=1") != NULL;
	}
	emit("spawnfa2.double_close_report closed=%d", ok);
}

static void
case_spawnattr3(void)
{
	posix_spawnattr_t at;
	char exe[PATH_MAX], *argv[3];
	uint32_t sz = sizeof(exe);
	short fl = -1;
	pid_t pg = -1;
	sigset_t ss, gs, oldmask;
	struct sigaction sa, old1, old2;
	int r, exitcode;

	case_dir("spawnattr3");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("spawnattr3 noexe");
		return;
	}
	argv[0] = exe;
	argv[1] = (char *)"--child-maskcheck";
	argv[2] = NULL;

	posix_spawnattr_init(&at);
	errno = 0;
	r = posix_spawnattr_getpgroup(&at, &pg);
	emit("spawnattr3.pgroup0 r=%d v=%d errno=%d", r, pg, errno);
	sigfillset(&gs);
	r = posix_spawnattr_getsigmask(&at, &gs);
	emit("spawnattr3.sigmask0 r=%d empty=%d", r, !sigismember(&gs, SIGUSR1));
	sigfillset(&gs);
	r = posix_spawnattr_getsigdefault(&at, &gs);
	emit("spawnattr3.sigdefault0 r=%d empty=%d", r, !sigismember(&gs, SIGUSR1));
	CALL_EMIT("spawnattr3.setflags_all", posix_spawnattr_setflags(&at, (short)0xffff));
	r = posix_spawnattr_getflags(&at, &fl);
	emit("spawnattr3.getflags_all r=%d eq=%d", r, fl == (short)0xffff);
	posix_spawnattr_destroy(&at);

	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, (short)0x4000);
	r = spawn_wait(exe, NULL, &at, argv, &exitcode);
	emit("spawnattr3.badflags_spawn r=%d exit=%d", r, exitcode);
	posix_spawnattr_destroy(&at);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = SIG_IGN;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGUSR1, &sa, &old1);
	sigaction(SIGUSR2, &sa, &old2);
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR2);
	sigprocmask(SIG_BLOCK, &ss, &oldmask);

	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK |
	    POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR1);
	posix_spawnattr_setsigmask(&at, &ss);
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR1);
	posix_spawnattr_setsigdefault(&at, &ss);
	posix_spawnattr_setpgroup(&at, 0);
	r = spawn_wait(exe, NULL, &at, argv, &exitcode);
	emit("spawnattr3.combo r=%d exit=%d", r, exitcode);
	posix_spawnattr_destroy(&at);

	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, 0);
	r = spawn_wait(exe, NULL, &at, argv, &exitcode);
	emit("spawnattr3.nomask r=%d exit=%d", r, exitcode);
	posix_spawnattr_destroy(&at);

	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
	posix_spawnattr_setpgroup(&at, -1);
	r = spawn_wait(exe, NULL, &at, argv, &exitcode);
	emit("spawnattr3.pgroup_neg r=%d exit=%d", r, exitcode);
	posix_spawnattr_destroy(&at);

	sigprocmask(SIG_SETMASK, &oldmask, NULL);
	sigaction(SIGUSR1, &old1, NULL);
	sigaction(SIGUSR2, &old2, NULL);

	{
		pid_t pid = 0;
		int rr;

		errno = 0;
		rr = posix_spawn(&pid, "C175nosuch", NULL, NULL, argv, environ);
		emit("spawnattr3.missing r=%d pid0=%d errno=%d", rr, pid == 0, errno);
	}
	sigemptyset(&ss);
	CALL_EMIT("spawnattr3.getflags_null", posix_spawnattr_getflags(NULL, &fl));
	CALL_EMIT("spawnattr3.getpgroup_null", posix_spawnattr_getpgroup(NULL, &pg));
	CALL_EMIT("spawnattr3.setpgroup_null", posix_spawnattr_setpgroup(NULL, 0));
	CALL_EMIT("spawnattr3.setsigmask_null", posix_spawnattr_setsigmask(NULL, &ss));
	CALL_EMIT("spawnattr3.getsigmask_null", posix_spawnattr_getsigmask(NULL, &ss));
	CALL_EMIT("spawnattr3.addclose_null", posix_spawn_file_actions_addclose(NULL, 0));
}

static void
case_procinfo2(void)
{
	struct proc_taskallinfo tai;
	struct proc_bsdshortinfo bsi;
	struct proc_vnodepathinfo vpi;
	struct proc_archinfo pai;
	struct proc_workqueueinfo wqi;
	struct proc_regioninfo pri;
	struct proc_threadinfo pti;
	struct proc_bsdinfo bi;
	uint32_t threads[64];
	char pathbuf[4 * MAXPATHLEN];
	int r, n, suffix;

	case_dir("procinfo2");
	memset(&tai, 0, sizeof(tai));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDTASKALLINFO, 0, &tai, sizeof(tai));
	emit("proc2.taskall r_eq_size=%d pid_eq=%d rss_gt0=%d errno=%d",
	    r == (int)sizeof(tai), tai.pbsd.pbi_pid == (uint32_t)getpid(),
	    tai.ptinfo.pti_resident_size > 0, errno);
	memset(&bsi, 0, sizeof(bsi));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDT_SHORTBSDINFO, 0, &bsi, sizeof(bsi));
	emit("proc2.shortbsd r_eq_size=%d ppid_gt0=%d errno=%d",
	    r == (int)sizeof(bsi), bsi.pbsi_ppid > 0, errno);
	memset(&vpi, 0, sizeof(vpi));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDVNODEPATHINFO, 0, &vpi, sizeof(vpi));
	n = (int)strlen(vpi.pvi_cdir.vip_path);
	suffix = n >= 9 && strcmp(vpi.pvi_cdir.vip_path + n - 9, "procinfo2") == 0;
	emit("proc2.vnode r_eq_size=%d cwd_suffix=%d errno=%d",
	    r == (int)sizeof(vpi), suffix, errno);
	memset(&pai, 0, sizeof(pai));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDARCHINFO, 0, &pai, sizeof(pai));
	emit("proc2.arch r_eq_size=%d arm64=%d errno=%d",
	    r == (int)sizeof(pai), pai.p_cputype == CPU_TYPE_ARM64, errno);
	memset(&wqi, 0, sizeof(wqi));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDWORKQUEUEINFO, 0, &wqi, sizeof(wqi));
	emit("proc2.wq r_eq_size=%d errno=%d", r == (int)sizeof(wqi), errno);
	memset(&pri, 0, sizeof(pri));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDREGIONINFO,
	    (uint64_t)(uintptr_t)&tai, &pri, sizeof(pri));
	emit("proc2.region r_eq_size=%d prot_ne0=%d share_le4=%d errno=%d",
	    r == (int)sizeof(pri), pri.pri_protection != 0,
	    pri.pri_share_mode <= 4, errno);
	memset(threads, 0, sizeof(threads));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDLISTTHREADS, 0, threads, sizeof(threads));
	emit("proc2.threads r_gt0=%d mult4=%d errno=%d",
	    r > 0, r > 0 && r % 4 == 0, errno);
	if (r >= 4) {
		memset(&pti, 0, sizeof(pti));
		errno = 0;
		r = proc_pidinfo(getpid(), PROC_PIDTHREADINFO, threads[0],
		    &pti, sizeof(pti));
		emit("proc2.thread r_eq_size=%d state_le4=%d maxpri_gt0=%d errno=%d",
		    r == (int)sizeof(pti),
		    pti.pth_run_state >= 0 && pti.pth_run_state <= 4,
		    pti.pth_maxpriority > 0, errno);
	}
	memset(pathbuf, 0, sizeof(pathbuf));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDPATHINFO, 0, pathbuf, sizeof(pathbuf));
	n = (int)strlen(pathbuf);
	emit("proc2.path r0=%d slash=%d errno=%d",
	    r == 0, n > 0 && strchr(pathbuf, '/') != NULL, errno);
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDLISTFDS, 0, NULL, 0);
	emit("proc2.listfds_query r_gt0=%d mult=%d errno=%d",
	    r > 0, r > 0 && r % (int)sizeof(struct proc_fdinfo) == 0, errno);
	memset(&bi, 0, sizeof(bi));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDTBSDINFO, 0, &bi, sizeof(bi) - 1);
	emit("proc2.short r=%d errno=%d", r, errno);
	memset(&bi, 0, sizeof(bi));
	errno = 0;
	r = proc_pidinfo(0, PROC_PIDTBSDINFO, 0, &bi, sizeof(bi));
	emit("proc2.pid0 r_eq_size=%d pid=%d errno=%d",
	    r == (int)sizeof(bi), (int)bi.pbi_pid, errno);
	memset(&bi, 0, sizeof(bi));
	errno = 0;
	r = proc_pidinfo(getpid(), 0x1234, 0, &bi, sizeof(bi));
	emit("proc2.badflavor r=%d errno=%d", r, errno);
	memset(&bi, 0, sizeof(bi));
	errno = 0;
	r = proc_pidinfo(0x7ffffff0, PROC_PIDTBSDINFO, 0, &bi, sizeof(bi));
	emit("proc2.nopid r=%d errno=%d", r, errno);
}

static void
case_fdinfo2(void)
{
	struct vnode_fdinfo vi;
	struct vnode_fdinfowithpath vp;
	struct pipe_fdinfo pi;
	struct socket_fdinfo si;
	struct kqueue_fdinfo ki;
	struct proc_fileportinfo fpi[16];
	int fd, pfd[2], sfd[2], kq, r;

	case_dir("fdinfo2");
	write_file("f", "hello", 0644);
	fd = open("f", O_RDONLY);
	memset(&vi, 0, sizeof(vi));
	errno = 0;
	r = proc_pidfdinfo(getpid(), fd, PROC_PIDFDVNODEINFO, &vi, sizeof(vi));
	emit("fdinfo2.vnode r_eq_size=%d rdonly=%d errno=%d",
	    r == (int)sizeof(vi), (vi.pfi.fi_openflags & O_ACCMODE) == O_RDONLY, errno);
	memset(&vp, 0, sizeof(vp));
	errno = 0;
	r = proc_pidfdinfo(getpid(), fd, PROC_PIDFDVNODEPATHINFO, &vp, sizeof(vp) - 1);
	emit("fdinfo2.short r=%d errno=%d", r, errno);
	errno = 0;
	r = proc_pidfdinfo(getpid(), fd, 999, &vi, sizeof(vi));
	emit("fdinfo2.badflavor r=%d errno=%d", r, errno);
	memset(&si, 0, sizeof(si));
	errno = 0;
	r = proc_pidfdinfo(getpid(), fd, PROC_PIDFDSOCKETINFO, &si, sizeof(si));
	emit("fdinfo2.wrongflavor r=%d errno=%d", r, errno);
	close(fd);
	errno = 0;
	r = proc_pidfdinfo(getpid(), fd, PROC_PIDFDVNODEINFO, &vi, sizeof(vi));
	emit("fdinfo2.closed r=%d errno=%d", r, errno);
	pipe(pfd);
	memset(&pi, 0, sizeof(pi));
	errno = 0;
	r = proc_pidfdinfo(getpid(), pfd[0], PROC_PIDFDPIPEINFO, &pi, sizeof(pi));
	emit("fdinfo2.pipe r_eq_size=%d handle_ne0=%d peer_ne0=%d errno=%d",
	    r == (int)sizeof(pi), pi.pipeinfo.pipe_handle != 0,
	    pi.pipeinfo.pipe_peerhandle != 0, errno);
	socketpair(AF_UNIX, SOCK_STREAM, 0, sfd);
	memset(&si, 0, sizeof(si));
	errno = 0;
	r = proc_pidfdinfo(getpid(), sfd[0], PROC_PIDFDSOCKETINFO, &si, sizeof(si));
	emit("fdinfo2.socket r_eq_size=%d unix=%d stream=%d errno=%d",
	    r == (int)sizeof(si), si.psi.soi_family == AF_UNIX,
	    si.psi.soi_type == SOCK_STREAM, errno);
	kq = kqueue();
	memset(&ki, 0, sizeof(ki));
	errno = 0;
	r = proc_pidfdinfo(getpid(), kq, PROC_PIDFDKQUEUEINFO, &ki, sizeof(ki));
	emit("fdinfo2.kqueue r_eq_size=%d errno=%d", r == (int)sizeof(ki), errno);
	memset(fpi, 0, sizeof(fpi));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDLISTFILEPORTS, 0, fpi, sizeof(fpi));
	emit("fdinfo2.fileports r_ge0=%d mult=%d errno=%d", r >= 0,
	    r > 0 ? r % (int)sizeof(struct proc_fileportinfo) == 0 : 1, errno);
	close(pfd[0]);
	close(pfd[1]);
	close(sfd[0]);
	close(sfd[1]);
	close(kq);
}

static void
case_sigmask2(void)
{
	sigset_t ss, old, cur, pend;
	struct sigaction sa, saved;
	stack_t st;
	void *alt;
	int r;

	sigemptyset(&ss);
	sigfillset(&ss);
	errno = 0;
	r = sigprocmask(SIG_BLOCK, &ss, &old);
	emit("sig2.block_all r=%d errno=%d", r, errno);
	sigprocmask(SIG_SETMASK, NULL, &cur);
	emit("sig2.blocked kill=%d stop=%d usr1=%d usr2=%d",
	    sigismember(&cur, SIGKILL), sigismember(&cur, SIGSTOP),
	    sigismember(&cur, SIGUSR1), sigismember(&cur, SIGUSR2));
	errno = 0;
	r = sigprocmask(999, &ss, NULL);
	emit("sig2.badhow r=%d errno=%d", r, errno);
	errno = 0;
	r = sigaddset(&ss, -1);
	emit("sig2.add_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = sigaddset(&ss, 0);
	emit("sig2.add_0 r=%d errno=%d", r, errno);
	errno = 0;
	r = sigdelset(&ss, 999);
	emit("sig2.del_bad r=%d errno=%d", r, errno);
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR2);
	errno = 0;
	r = sigismember(&ss, 999);
	emit("sig2.member_bad r=%d errno=%d", r, errno);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler_usr1;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGUSR2, &sa, &saved);
	raise(SIGUSR2);
	sigpending(&pend);
	emit("sig2.pending usr2=%d", sigismember(&pend, SIGUSR2) == 1);
	memset(&sa, 0, sizeof(sa));
	errno = 0;
	r = sigaction(SIGKILL, &sa, NULL);
	emit("sig2.kill_action r=%d errno=%d", r, errno);
	errno = 0;
	r = sigaction(999, &sa, NULL);
	emit("sig2.bad_action r=%d errno=%d", r, errno);
	memset(&st, 0, sizeof(st));
	r = sigaltstack(NULL, &st);
	emit("sig2.altstack_get r=%d disabled=%d", r, (st.ss_flags & SS_DISABLE) != 0);
	alt = malloc(128);
	st.ss_size = 128;
	st.ss_sp = alt;
	st.ss_flags = 0;
	errno = 0;
	r = sigaltstack(&st, NULL);
	emit("sig2.altstack_small r=%d errno=%d", r, errno);
	free(alt);
	st.ss_flags = SS_DISABLE;
	st.ss_sp = NULL;
	st.ss_size = 0;
	r = sigaltstack(&st, NULL);
	emit("sig2.altstack_disable r=%d", r);
	CALL_EMIT("sig2.pending_null", sigpending(NULL));
	sigemptyset(&ss);
	errno = 0;
	r = sigsuspend(&ss);
	emit("sig2.suspend r=%d errno=%d flag=%d", r, errno, g_flag != 0);
	sigpending(&pend);
	emit("sig2.consumed usr2=%d", sigismember(&pend, SIGUSR2) == 0);
	sigaction(SIGUSR2, &saved, NULL);
	sigprocmask(SIG_SETMASK, &old, NULL);
}

static void
case_machport(void)
{
	mach_port_t rp = MACH_PORT_NULL, set = MACH_PORT_NULL, dead = MACH_PORT_NULL;
	kern_return_t kr, kr2;
	mach_port_urefs_t refs;
	mach_port_type_t type;
	mach_port_limits_t lim;
	mach_msg_type_number_t cnt;
	mach_port_context_t ctx;
	mach_port_name_array_t names = NULL;
	mach_port_type_array_t types = NULL;
	mach_msg_type_number_t ncnt = 0, tcnt = 0;
	mach_port_t poly = MACH_PORT_NULL;
	mach_msg_type_name_t gottype = 0;
	uint32_t i;
	int found;

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
	emit("mach.alloc kr=%d name_ne0=%d", kr, rp != MACH_PORT_NULL);
	kr = mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);
	emit("mach.insert kr=%d", kr);
	kr = mach_port_insert_right(mach_task_self(), rp, rp, 0);
	emit("mach.insert_badtype kr=%d", kr);
	kr = mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("mach.refs1 kr=%d n=%u", kr, refs);
	kr = mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, 1);
	kr2 = mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("mach.modup kr=%d kr2=%d n=%u", kr, kr2, refs);
	kr = mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, -2);
	kr2 = mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("mach.moddown kr=%d kr2=%d n=%u", kr, kr2, refs);
	kr = mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, -5);
	emit("mach.modtoo_far kr=%d", kr);
	kr = mach_port_extract_right(mach_task_self(), rp,
	    MACH_MSG_TYPE_MAKE_SEND, &poly, &gottype);
	emit("mach.extract kr=%d poly_ne0=%d type_send=%d", kr,
	    poly != MACH_PORT_NULL, gottype == MACH_MSG_TYPE_PORT_SEND);
	if (poly != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), poly);
	}
	kr = mach_port_deallocate(mach_task_self(), rp);
	kr2 = mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("mach.dealloc kr=%d kr2=%d n=%u", kr, kr2, refs);
	kr = mach_port_deallocate(mach_task_self(), MACH_PORT_NULL);
	emit("mach.dealloc_null kr=%d", kr);
	kr = mach_port_deallocate(mach_task_self(), 0x12345);
	emit("mach.dealloc_bad kr=%d", kr);
	kr = mach_port_type(mach_task_self(), rp, &type);
	emit("mach.type kr=%d recv=%d send=%d", kr,
	    (type & MACH_PORT_TYPE_RECEIVE) != 0, (type & MACH_PORT_TYPE_SEND) != 0);
	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &set);
	emit("mach.set_alloc kr=%d", kr);
	kr = mach_port_move_member(mach_task_self(), rp, set);
	kr2 = mach_port_type(mach_task_self(), set, &type);
	emit("mach.move_in kr=%d kr2=%d set_type=%d", kr, kr2,
	    (type & MACH_PORT_TYPE_PORT_SET) != 0);
	kr = mach_port_move_member(mach_task_self(), rp, MACH_PORT_NULL);
	emit("mach.move_out kr=%d", kr);
	kr = mach_port_move_member(mach_task_self(), rp, 0x12345);
	emit("mach.move_bad kr=%d", kr);
	memset(&lim, 0, sizeof(lim));
	cnt = MACH_PORT_LIMITS_INFO_COUNT;
	kr = mach_port_get_attributes(mach_task_self(), rp, MACH_PORT_LIMITS_INFO,
	    (mach_port_info_t)&lim, &cnt);
	emit("mach.getattr kr=%d cnt=%u qlimit_gt0=%d", kr, (unsigned)cnt,
	    lim.mpl_qlimit > 0);
	lim.mpl_qlimit = 5;
	kr = mach_port_set_attributes(mach_task_self(), rp, MACH_PORT_LIMITS_INFO,
	    (mach_port_info_t)&lim, MACH_PORT_LIMITS_INFO_COUNT);
	memset(&lim, 0, sizeof(lim));
	cnt = MACH_PORT_LIMITS_INFO_COUNT;
	kr2 = mach_port_get_attributes(mach_task_self(), rp, MACH_PORT_LIMITS_INFO,
	    (mach_port_info_t)&lim, &cnt);
	emit("mach.setattr kr=%d kr2=%d qlimit5=%d", kr, kr2, lim.mpl_qlimit == 5);
	ctx = 0;
	kr = mach_port_get_context(mach_task_self(), rp, &ctx);
	emit("mach.ctx0 kr=%d v0=%d", kr, ctx == 0);
	kr = mach_port_set_context(mach_task_self(), rp, (mach_port_context_t)42);
	kr2 = mach_port_get_context(mach_task_self(), rp, &ctx);
	emit("mach.ctx kr=%d kr2=%d v42=%d", kr, kr2, ctx == 42);
	kr = mach_port_names(mach_task_self(), &names, &ncnt, &types, &tcnt);
	found = 0;
	for (i = 0; i < ncnt && i < 16384; i++) {
		if (names[i] == rp) {
			found = 1;
		}
	}
	emit("mach.names kr=%d count_gt0=%d eq=%d found=%d", kr, ncnt > 0,
	    ncnt == tcnt, found);
	if (names != NULL) {
		vm_deallocate(mach_task_self(), (vm_address_t)names,
		    ncnt * sizeof(*names));
	}
	if (types != NULL) {
		vm_deallocate(mach_task_self(), (vm_address_t)types,
		    tcnt * sizeof(*types));
	}
	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_DEAD_NAME, &dead);
	emit("mach.alloc_dead kr=%d name_ne0=%d", kr, dead != MACH_PORT_NULL);
	if (kr == KERN_SUCCESS) {
		mach_port_deallocate(mach_task_self(), dead);
	}
	kr = mach_port_destroy(mach_task_self(), rp);
	emit("mach.destroy kr=%d", kr);
	kr = mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, &refs);
	emit("mach.after_destroy kr=%d", kr);
	kr = mach_port_destroy(mach_task_self(), set);
	emit("mach.destroy_set kr=%d", kr);
}

static void
case_clock2(void)
{
	static const struct {
		const char *name;
		clockid_t id;
	} clocks[] = {
		{ "monotonic", CLOCK_MONOTONIC },
		{ "monotonic_raw", CLOCK_MONOTONIC_RAW },
		{ "monotonic_raw_approx", CLOCK_MONOTONIC_RAW_APPROX },
		{ "uptime_raw", CLOCK_UPTIME_RAW },
		{ "uptime_raw_approx", CLOCK_UPTIME_RAW_APPROX },
		{ "process_cpu", CLOCK_PROCESS_CPUTIME_ID },
		{ "thread_cpu", CLOCK_THREAD_CPUTIME_ID },
	};
	struct timespec ts, ts2, res;
	struct itimerval itv, old;
	struct sigaction sa;
	size_t i;
	int r;

	for (i = 0; i < sizeof(clocks) / sizeof(clocks[0]); i++) {
		memset(&ts, 0, sizeof(ts));
		errno = 0;
		r = clock_gettime(clocks[i].id, &ts);
		emit("clock2.%s r=%d ns_ok=%d errno=%d", clocks[i].name, r,
		    ts.tv_nsec >= 0 && ts.tv_nsec < 1000000000, errno);
		memset(&res, 0, sizeof(res));
		errno = 0;
		r = clock_getres(clocks[i].id, &res);
		emit("clock2.%s.res r=%d ns_ok=%d errno=%d", clocks[i].name, r,
		    res.tv_nsec > 0 && res.tv_nsec <= 1000000000, errno);
	}
	errno = 0;
	r = clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
	r |= clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts2);
	emit("clock2.cpu_inc r=%d inc=%d", r,
	    ts2.tv_sec > ts.tv_sec ||
	    (ts2.tv_sec == ts.tv_sec && ts2.tv_nsec >= ts.tv_nsec));
	CALL_EMIT("clock2.res_null", clock_getres(CLOCK_MONOTONIC, NULL));
	memset(&ts, 0, sizeof(ts));
	errno = 0;
	r = clock_settime(CLOCK_MONOTONIC, &ts);
	emit("clock2.set_mono r=%d errno=%d", r, errno);
	ts.tv_sec = 0;
	ts.tv_nsec = 2000000000L;
	errno = 0;
	r = nanosleep(&ts, NULL);
	emit("clock2.nanosleep_big r=%d errno=%d", r, errno);
	ts.tv_sec = 0;
	ts.tv_nsec = -1;
	errno = 0;
	r = nanosleep(&ts, NULL);
	emit("clock2.nanosleep_neg r=%d errno=%d", r, errno);
	CALL_EMIT("clock2.gettime_null", clock_gettime(CLOCK_MONOTONIC, NULL));
	CALL_EMIT("clock2.sleep_null", nanosleep(NULL, NULL));
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler_usr1;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGALRM, &sa, NULL);
	memset(&itv, 0, sizeof(itv));
	itv.it_value.tv_usec = 50000;
	errno = 0;
	r = setitimer(ITIMER_REAL, &itv, NULL);
	emit("clock2.setitimer r=%d errno=%d", r, errno);
	ts.tv_sec = 2;
	ts.tv_nsec = 0;
	memset(&ts2, 0, sizeof(ts2));
	errno = 0;
	r = nanosleep(&ts, &ts2);
	emit("clock2.sleep_intr r=%d errno=%d rem_gt0=%d", r, errno,
	    ts2.tv_sec > 0 || ts2.tv_nsec > 0);
	memset(&itv, 0, sizeof(itv));
	setitimer(ITIMER_REAL, &itv, &old);
	emit("clock2.itimer_disarm old_gt0=%d", old.it_value.tv_sec > 0 ||
	    old.it_value.tv_usec > 0);
	memset(&itv, 0, sizeof(itv));
	errno = 0;
	r = getitimer(ITIMER_REAL, &itv);
	emit("clock2.getitimer r=%d zero=%d errno=%d", r,
	    itv.it_value.tv_sec == 0 && itv.it_value.tv_usec == 0, errno);
	emit("clock2.cont_gt0=%d", mach_continuous_time() > 0);
}

static void
case_mktimer(void)
{
	typedef mach_port_name_t (*create_fn)(void);
	typedef kern_return_t (*arm_fn)(mach_port_name_t, uint64_t);
	typedef kern_return_t (*cancel_fn)(mach_port_name_t, uint64_t *);
	typedef kern_return_t (*destroy_fn)(mach_port_name_t);
	create_fn create = (create_fn)sym("mk_timer_create");
	arm_fn arm = (arm_fn)sym("mk_timer_arm");
	cancel_fn cancel = (cancel_fn)sym("mk_timer_cancel");
	destroy_fn destroy = (destroy_fn)sym("mk_timer_destroy");
	mach_port_name_t t;
	uint64_t res = 0;
	kern_return_t kr;

	if (create == NULL || arm == NULL || cancel == NULL || destroy == NULL) {
		emit("mktimer missing");
		return;
	}
	t = create();
	emit("mktimer.create name_ne0=%d", t != MACH_PORT_NULL);
	kr = arm(t, mach_absolute_time() + 100000000000ULL);
	emit("mktimer.arm kr=%d", kr);
	kr = cancel(t, &res);
	emit("mktimer.cancel kr=%d res_gt0=%d", kr, res > 0);
	kr = cancel(t, &res);
	emit("mktimer.cancel2 kr=%d", kr);
	kr = destroy(t);
	emit("mktimer.destroy kr=%d", kr);
	kr = arm(t, 0);
	emit("mktimer.arm_dead kr=%d", kr);
}

/* ---------------- C178: breadth 6 ---------------- */

static void
case_machmsg(void)
{
	typedef struct {
		mach_msg_header_t hdr;
		mach_msg_body_t body;
		mach_msg_port_descriptor_t port;
		mach_msg_trailer_t trailer;
	} port_msg_t;
	typedef struct {
		mach_msg_header_t hdr;
		mach_msg_body_t body;
		mach_msg_ool_descriptor_t ool;
		mach_msg_trailer_t trailer;
	} ool_msg_t;
	typedef struct {
		mach_msg_header_t hdr;
		mach_msg_body_t body;
		mach_msg_ool_ports_descriptor_t oolp;
		mach_msg_trailer_t trailer;
	} oolp_msg_t;
	port_msg_t pm;
	ool_msg_t om;
	oolp_msg_t opm;
	mach_msg_header_t shdr, rhdr;
	char rbuf[sizeof(mach_msg_header_t) + sizeof(mach_msg_trailer_t)];
	mach_port_t rp = MACH_PORT_NULL;
	mach_port_urefs_t refs;
	char *page;
	vm_size_t pg = (vm_size_t)getpagesize();
	mach_msg_size_t psize = (mach_msg_size_t)offsetof(port_msg_t, trailer);
	mach_msg_size_t osize = (mach_msg_size_t)offsetof(ool_msg_t, trailer);
	mach_msg_size_t opsize = (mach_msg_size_t)offsetof(oolp_msg_t, trailer);
	kern_return_t kr;

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
	mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);

	memset(&pm, 0, sizeof(pm));
	pm.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,
	    MACH_MSG_TYPE_MAKE_SEND) | MACH_MSGH_BITS_COMPLEX;
	pm.hdr.msgh_size = psize;
	pm.hdr.msgh_remote_port = rp;
	pm.hdr.msgh_local_port = rp;
	pm.hdr.msgh_id = 0x1780;
	pm.body.msgh_descriptor_count = 1;
	pm.port.name = rp;
	pm.port.disposition = MACH_MSG_TYPE_COPY_SEND;
	pm.port.type = MACH_MSG_PORT_DESCRIPTOR;
	kr = mach_msg(&pm.hdr, MACH_SEND_MSG | MACH_RCV_MSG, psize,
	    sizeof(pm), rp, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c178.machmsg.port kr=%d id_eq=%d disp_send=%d name_ne0=%d size_eq=%d cnt_eq=%d",
	    kr, pm.hdr.msgh_id == 0x1780,
	    pm.port.disposition == MACH_MSG_TYPE_PORT_SEND,
	    pm.port.name != MACH_PORT_NULL, pm.hdr.msgh_size == psize,
	    pm.body.msgh_descriptor_count == 1);
	if (kr == KERN_SUCCESS && pm.port.name != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), pm.port.name);
	}

	mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("c178.machmsg.refs_before n=%u", refs);
	memset(&pm, 0, sizeof(pm));
	pm.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,
	    MACH_MSG_TYPE_MAKE_SEND) | MACH_MSGH_BITS_COMPLEX;
	pm.hdr.msgh_size = psize;
	pm.hdr.msgh_remote_port = rp;
	pm.hdr.msgh_id = 0x1781;
	pm.body.msgh_descriptor_count = 1;
	pm.port.name = rp;
	pm.port.disposition = MACH_MSG_TYPE_MOVE_SEND;
	pm.port.type = MACH_MSG_PORT_DESCRIPTOR;
	kr = mach_msg(&pm.hdr, MACH_SEND_MSG | MACH_RCV_MSG, psize,
	    sizeof(pm), rp, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("c178.machmsg.move kr=%d disp_send=%d refs_after=%u",
	    kr, pm.port.disposition == MACH_MSG_TYPE_PORT_SEND, refs);
	if (kr == KERN_SUCCESS) {
		mach_port_deallocate(mach_task_self(), pm.port.name);
	}
	mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("c178.machmsg.refs_final n=%u", refs);

	page = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE,
	    -1, 0);
	memset(page, 'Q', 64);
	memset(&om, 0, sizeof(om));
	om.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0) |
	    MACH_MSGH_BITS_COMPLEX;
	om.hdr.msgh_size = osize;
	om.hdr.msgh_remote_port = rp;
	om.hdr.msgh_id = 0x1782;
	om.body.msgh_descriptor_count = 1;
	om.ool.address = page;
	om.ool.size = 64;
	om.ool.copy = MACH_MSG_VIRTUAL_COPY;
	om.ool.deallocate = FALSE;
	om.ool.type = MACH_MSG_OOL_DESCRIPTOR;
	kr = mach_msg(&om.hdr, MACH_SEND_MSG | MACH_RCV_MSG, osize,
	    sizeof(om), rp, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c178.machmsg.ool kr=%d addr_ne0=%d size_eq=%d content=%d type=%d",
	    kr, om.ool.address != NULL, om.ool.size == 64,
	    om.ool.address != NULL && memcmp(om.ool.address, "QQQQ", 4) == 0,
	    om.ool.type == MACH_MSG_OOL_DESCRIPTOR);
	if (kr == KERN_SUCCESS && om.ool.address != NULL) {
		vm_deallocate(mach_task_self(), (vm_address_t)om.ool.address,
		    om.ool.size);
	}
	munmap(page, pg);

	memset(&opm, 0, sizeof(opm));
	{
		mach_port_t ports[2];

		ports[0] = rp;
		ports[1] = rp;
		opm.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0) |
		    MACH_MSGH_BITS_COMPLEX;
		opm.hdr.msgh_size = opsize;
		opm.hdr.msgh_remote_port = rp;
		opm.hdr.msgh_id = 0x1783;
		opm.body.msgh_descriptor_count = 1;
		opm.oolp.address = ports;
		opm.oolp.count = 2;
		opm.oolp.copy = MACH_MSG_PHYSICAL_COPY;
		opm.oolp.deallocate = FALSE;
		opm.oolp.disposition = MACH_MSG_TYPE_MAKE_SEND;
		opm.oolp.type = MACH_MSG_OOL_PORTS_DESCRIPTOR;
	}
	kr = mach_msg(&opm.hdr, MACH_SEND_MSG | MACH_RCV_MSG, opsize,
	    sizeof(opm), rp, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c178.machmsg.oolp kr=%d addr_ne0=%d count2=%d disp_send=%d type=%d",
	    kr, kr == KERN_SUCCESS && opm.oolp.address != NULL,
	    kr == KERN_SUCCESS && opm.oolp.count == 2,
	    kr == KERN_SUCCESS &&
	    opm.oolp.disposition == MACH_MSG_TYPE_PORT_SEND,
	    kr == KERN_SUCCESS &&
	    opm.oolp.type == MACH_MSG_OOL_PORTS_DESCRIPTOR);
	if (kr == KERN_SUCCESS && opm.oolp.address != NULL) {
		mach_port_t *got = opm.oolp.address;
		uint32_t i;

		for (i = 0; i < opm.oolp.count && i < 2; i++) {
			mach_port_deallocate(mach_task_self(), got[i]);
		}
		vm_deallocate(mach_task_self(), (vm_address_t)opm.oolp.address,
		    opm.oolp.count * sizeof(mach_port_t));
	}

	memset(&pm, 0, sizeof(pm));
	pm.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	pm.hdr.msgh_size = sizeof(mach_msg_header_t);
	pm.hdr.msgh_remote_port = MACH_PORT_NULL;
	kr = mach_msg(&pm.hdr, MACH_SEND_MSG, pm.hdr.msgh_size, 0,
	    MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c178.machmsg.nodest kr=%d", kr);

	memset(&pm, 0, sizeof(pm));
	kr = mach_msg(&pm.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
	    sizeof(mach_msg_header_t) + sizeof(mach_msg_trailer_t), rp, 0,
	    MACH_PORT_NULL);
	emit("c178.machmsg.rcv_timeout kr=%d", kr);

	memset(&pm, 0, sizeof(pm));
	pm.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	pm.hdr.msgh_remote_port = rp;
	kr = mach_msg(&pm.hdr, MACH_SEND_MSG, 0, 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c178.machmsg.send_small kr=%d", kr);

	memset(&pm, 0, sizeof(pm));
	pm.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0) |
	    MACH_MSGH_BITS_COMPLEX;
	pm.hdr.msgh_size = psize;
	pm.hdr.msgh_remote_port = rp;
	pm.hdr.msgh_id = 0x1784;
	pm.body.msgh_descriptor_count = 1;
	pm.port.name = rp;
	pm.port.disposition = MACH_MSG_TYPE_MAKE_SEND;
	pm.port.type = MACH_MSG_PORT_DESCRIPTOR;
	kr = mach_msg(&pm.hdr, MACH_SEND_MSG, psize, 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c178.machmsg.queue kr=%d", kr);
	memset(&pm, 0, sizeof(pm));
	kr = mach_msg(&pm.hdr, MACH_RCV_MSG | MACH_RCV_LARGE, 0,
	    sizeof(mach_msg_header_t), rp, MACH_MSG_TIMEOUT_NONE,
	    MACH_PORT_NULL);
	emit("c178.machmsg.rcv_large kr=%d", kr);
	memset(&pm, 0, sizeof(pm));
	kr = mach_msg(&pm.hdr, MACH_RCV_MSG, 0, sizeof(pm), rp,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c178.machmsg.rcv_after kr=%d id_eq=%d", kr,
	    pm.hdr.msgh_id == 0x1784);
	if (kr == KERN_SUCCESS) {
		mach_port_deallocate(mach_task_self(), pm.port.name);
	}

	memset(&pm, 0, sizeof(pm));
	pm.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0) |
	    MACH_MSGH_BITS_COMPLEX;
	pm.hdr.msgh_size = psize;
	pm.hdr.msgh_remote_port = rp;
	pm.body.msgh_descriptor_count = 1;
	pm.port.name = rp;
	pm.port.disposition = MACH_MSG_TYPE_COPY_SEND;
	pm.port.type = MACH_MSG_PORT_DESCRIPTOR;
	kr = mach_msg(&pm.hdr, MACH_SEND_MSG | MACH_RCV_MSG, psize,
	    sizeof(pm), rp, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("c178.machmsg.destroy_before kr=%d n=%u", kr, refs);
	if (kr == KERN_SUCCESS) {
		mach_msg_destroy(&pm.hdr);
	}
	mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("c178.machmsg.destroy_after n=%u", refs);

	memset(&shdr, 0, sizeof(shdr));
	shdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	shdr.msgh_size = sizeof(shdr);
	shdr.msgh_remote_port = rp;
	shdr.msgh_id = 0x1785;
	kr = mach_msg(&shdr, MACH_SEND_MSG, sizeof(shdr), 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	memset(&rhdr, 0, sizeof(rhdr));
	memset(rbuf, 0, sizeof(rbuf));
	kr = mach_msg_overwrite(&rhdr, MACH_RCV_MSG, 0, sizeof(rbuf), rp,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL, (mach_msg_header_t *)rbuf, 0);
	emit("c178.machmsg.overwrite kr=%d id_eq=%d", kr,
	    ((mach_msg_header_t *)rbuf)->msgh_id == 0x1785);

	mach_port_destroy(mach_task_self(), rp);
}

static void
case_taskinfo(void)
{
	mach_task_basic_info_data_t mbi;
	task_vm_info_data_t tvi;
	task_absolutetime_info_data_t ati;
	task_thread_times_info_data_t tti;
	audit_token_t tok;
	thread_basic_info_data_t tbi;
	thread_identifier_info_data_t tidi;
	thread_extended_info_data_t tei;
	arm_thread_state64_t ats;
	arm_exception_state64_t aes;
	mach_msg_type_number_t cnt;
	mach_port_t th;
	thread_array_t threads;
	mach_msg_type_number_t nth;
	kern_return_t kr;
	uint32_t i;

	memset(&mbi, 0, sizeof(mbi));
	cnt = MACH_TASK_BASIC_INFO_COUNT;
	kr = task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
	    (task_info_t)&mbi, &cnt);
	emit("c178.task.basic kr=%d cnt_eq=%d vsize_gt0=%d rss_gt0=%d rss_le_vsize=%d",
	    kr, cnt == MACH_TASK_BASIC_INFO_COUNT, mbi.virtual_size > 0,
	    mbi.resident_size > 0, mbi.resident_size <= mbi.virtual_size);

	memset(&tvi, 0, sizeof(tvi));
	cnt = TASK_VM_INFO_COUNT;
	kr = task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&tvi, &cnt);
	emit("c178.task.vm kr=%d cnt_eq=%d pagesize_eq=%d phys_gt0=%d rss_le_vsize=%d comp_le_phys=%d",
	    kr, cnt == TASK_VM_INFO_COUNT,
	    (vm_size_t)tvi.page_size == (vm_size_t)getpagesize(),
	    tvi.phys_footprint > 0,
	    tvi.resident_size <= tvi.virtual_size,
	    tvi.compressed <= tvi.phys_footprint);

	memset(&ati, 0, sizeof(ati));
	cnt = TASK_ABSOLUTETIME_INFO_COUNT;
	kr = task_info(mach_task_self(), TASK_ABSOLUTETIME_INFO,
	    (task_info_t)&ati, &cnt);
	emit("c178.task.abs kr=%d cnt_eq=%d thr_user_le_total=%d thr_sys_le_total=%d",
	    kr, cnt == TASK_ABSOLUTETIME_INFO_COUNT,
	    ati.threads_user <= ati.total_user,
	    ati.threads_system <= ati.total_system);

	memset(&tti, 0, sizeof(tti));
	cnt = TASK_THREAD_TIMES_INFO_COUNT;
	kr = task_info(mach_task_self(), TASK_THREAD_TIMES_INFO,
	    (task_info_t)&tti, &cnt);
	emit("c178.task.thtimes kr=%d cnt_eq=%d us_ge0=%d", kr,
	    cnt == TASK_THREAD_TIMES_INFO_COUNT, tti.user_time.seconds >= 0);

	memset(&tok, 0, sizeof(tok));
	cnt = TASK_AUDIT_TOKEN_COUNT;
	kr = task_info(mach_task_self(), TASK_AUDIT_TOKEN, (task_info_t)&tok,
	    &cnt);
	emit("c178.task.audit kr=%d cnt_eq=%d pid_eq=%d euid_eq=%d asid_gt0=%d",
	    kr, cnt == TASK_AUDIT_TOKEN_COUNT,
	    (pid_t)tok.val[5] == getpid(), (uid_t)tok.val[1] == geteuid(),
	    tok.val[6] > 0);

	memset(&mbi, 0, sizeof(mbi));
	cnt = MACH_TASK_BASIC_INFO_COUNT;
	kr = task_info(mach_task_self(), 0x1234, (task_info_t)&mbi, &cnt);
	emit("c178.task.badflavor kr=%d", kr);
	cnt = 1;
	kr = task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
	    (task_info_t)&mbi, &cnt);
	emit("c178.task.smallcnt kr=%d cnt=%u", kr, (unsigned)cnt);
	kr = task_info(TASK_NULL, MACH_TASK_BASIC_INFO, (task_info_t)&mbi,
	    &cnt);
	emit("c178.task.null kr=%d", kr);

	threads = NULL;
	nth = 0;
	kr = task_threads(mach_task_self(), &threads, &nth);
	emit("c178.task.threads kr=%d n_ge1=%d n_le8=%d", kr, nth >= 1,
	    nth <= 8);
	if (kr == KERN_SUCCESS) {
		for (i = 0; i < nth; i++) {
			mach_port_deallocate(mach_task_self(), threads[i]);
		}
		vm_deallocate(mach_task_self(), (vm_address_t)threads,
		    nth * sizeof(*threads));
	}

	th = mach_thread_self();
	memset(&tbi, 0, sizeof(tbi));
	cnt = THREAD_BASIC_INFO_COUNT;
	kr = thread_info(th, THREAD_BASIC_INFO, (thread_info_t)&tbi, &cnt);
	emit("c178.thread.basic kr=%d cnt_eq=%d state_le4=%d suspend0=%d sleep_ge0=%d policy_le5=%d",
	    kr, cnt == THREAD_BASIC_INFO_COUNT, tbi.run_state <= 4,
	    tbi.suspend_count == 0, tbi.sleep_time >= 0, tbi.policy <= 5);

	memset(&tidi, 0, sizeof(tidi));
	cnt = THREAD_IDENTIFIER_INFO_COUNT;
	kr = thread_info(th, THREAD_IDENTIFIER_INFO, (thread_info_t)&tidi,
	    &cnt);
	emit("c178.thread.id kr=%d cnt_eq=%d tid_ne0=%d", kr,
	    cnt == THREAD_IDENTIFIER_INFO_COUNT, tidi.thread_id != 0);

	memset(&tei, 0, sizeof(tei));
	cnt = THREAD_EXTENDED_INFO_COUNT;
	kr = thread_info(th, THREAD_EXTENDED_INFO, (thread_info_t)&tei, &cnt);
	emit("c178.thread.ext kr=%d cnt_eq=%d state_le4=%d pri_gt0=%d", kr,
	    cnt == THREAD_EXTENDED_INFO_COUNT, tei.pth_run_state <= 4,
	    tei.pth_priority > 0);

	memset(&tbi, 0, sizeof(tbi));
	cnt = THREAD_BASIC_INFO_COUNT;
	kr = thread_info(th, 0x1234, (thread_info_t)&tbi, &cnt);
	emit("c178.thread.badflavor kr=%d", kr);
	kr = thread_info(THREAD_NULL, THREAD_BASIC_INFO, (thread_info_t)&tbi,
	    &cnt);
	emit("c178.thread.null kr=%d", kr);

	memset(&ats, 0, sizeof(ats));
	cnt = ARM_THREAD_STATE64_COUNT;
	kr = thread_get_state(th, ARM_THREAD_STATE64, (thread_state_t)&ats,
	    &cnt);
	emit("c178.thread.state kr=%d cnt_eq=%d pc_ne0=%d sp_ne0=%d el0=%d",
	    kr, cnt == ARM_THREAD_STATE64_COUNT, ats.__pc != 0, ats.__sp != 0,
	    (ats.__cpsr & 0x1f) == 0);

	memset(&aes, 0, sizeof(aes));
	cnt = ARM_EXCEPTION_STATE64_COUNT;
	kr = thread_get_state(th, ARM_EXCEPTION_STATE64, (thread_state_t)&aes,
	    &cnt);
	emit("c178.thread.exc kr=%d cnt_eq=%d", kr,
	    cnt == ARM_EXCEPTION_STATE64_COUNT);

	mach_port_deallocate(mach_task_self(), th);
}

static void
case_vmregion(void)
{
	vm_address_t addr = 0, addr2 = 0, region;
	vm_size_t size, rsize;
	memory_object_size_t esize;
	vm_region_basic_info_data_64_t bi;
	vm_region_submap_info_data_64_t si;
	mach_msg_type_number_t cnt;
	mach_port_t obj = MACH_PORT_NULL, entry = MACH_PORT_NULL;
	natural_t depth;
	kern_return_t kr, kr2;
	int page = getpagesize();

	case_dir("vmregion");

	size = (vm_size_t)page * 4;
	kr = vm_allocate(mach_task_self(), &addr, size, VM_FLAGS_ANYWHERE);
	emit("c178.vm.alloc kr=%d addr_ne0=%d", kr, addr != 0);
	if (kr != KERN_SUCCESS) {
		return;
	}
	memset((void *)addr, 0x5a, size);

	region = addr;
	rsize = 0;
	obj = MACH_PORT_NULL;
	cnt = VM_REGION_BASIC_INFO_COUNT_64;
	memset(&bi, 0, sizeof(bi));
	kr = vm_region_64(mach_task_self(), &region, &rsize,
	    VM_REGION_BASIC_INFO_64, (vm_region_info_t)&bi, &cnt, &obj);
	emit("c178.vm.region kr=%d cnt_eq=%d region_le=%d size_ge=%d rw=%d obj_ne0=%d",
	    kr, cnt == VM_REGION_BASIC_INFO_COUNT_64, region <= addr,
	    rsize >= size,
	    (bi.protection & (VM_PROT_READ | VM_PROT_WRITE)) ==
	    (VM_PROT_READ | VM_PROT_WRITE), obj != MACH_PORT_NULL);
	if (obj != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), obj);
	}

	region = addr;
	rsize = 0;
	depth = 0;
	obj = MACH_PORT_NULL;
	cnt = VM_REGION_SUBMAP_INFO_COUNT_64;
	memset(&si, 0, sizeof(si));
	kr = vm_region_recurse_64(mach_task_self(), &region, &rsize, &depth,
	    (vm_region_info_t)&si, &cnt);
	emit("c178.vm.recurse kr=%d cnt_eq=%d size_ge=%d refcount_gt0=%d",
	    kr, cnt == VM_REGION_SUBMAP_INFO_COUNT_64, rsize >= size,
	    si.ref_count > 0);

	{
		char local[64];

		memset(local, 1, sizeof(local));
		region = (vm_address_t)(uintptr_t)local;
		rsize = 0;
		obj = MACH_PORT_NULL;
		cnt = VM_REGION_BASIC_INFO_COUNT_64;
		kr = vm_region_64(mach_task_self(), &region, &rsize,
		    VM_REGION_BASIC_INFO_64, (vm_region_info_t)&bi, &cnt, &obj);
		emit("c178.vm.stack kr=%d region_le=%d size_ge_page=%d read=%d obj_ne0=%d cnt_eq=%d",
		    kr, region <= (vm_address_t)(uintptr_t)local,
		    rsize >= (vm_size_t)page, (bi.protection & VM_PROT_READ) != 0,
		    obj != MACH_PORT_NULL, cnt == VM_REGION_BASIC_INFO_COUNT_64);
		if (obj != MACH_PORT_NULL) {
			mach_port_deallocate(mach_task_self(), obj);
		}
	}

	{
		int fd;
		char *fp;

		fd = open("vmfile", O_CREAT | O_RDWR | O_TRUNC, 0644);
		if (fd >= 0 && write(fd, "x", 1) == 1) {
			fp = mmap(NULL, (size_t)page, PROT_READ, MAP_SHARED, fd,
			    0);
			region = (vm_address_t)(uintptr_t)fp;
			rsize = 0;
			obj = MACH_PORT_NULL;
			cnt = VM_REGION_BASIC_INFO_COUNT_64;
			kr = fp != MAP_FAILED ? vm_region_64(mach_task_self(),
			    &region, &rsize, VM_REGION_BASIC_INFO_64,
			    (vm_region_info_t)&bi, &cnt, &obj) : (kern_return_t)-1;
			emit("c178.vm.file kr=%d read=%d obj_ne0=%d", kr,
			    (bi.protection & VM_PROT_READ) != 0,
			    obj != MACH_PORT_NULL);
			if (obj != MACH_PORT_NULL) {
				mach_port_deallocate(mach_task_self(), obj);
			}
			if (fp != MAP_FAILED) {
				munmap(fp, (size_t)page);
			}
		}
		if (fd >= 0) {
			close(fd);
		}
	}

	region = addr;
	rsize = 0;
	cnt = VM_REGION_BASIC_INFO_COUNT_64;
	kr = vm_region_64(mach_task_self(), &region, &rsize, 0x1234,
	    (vm_region_info_t)&bi, &cnt, &obj);
	emit("c178.vm.badflavor kr=%d", kr);

	esize = size;
	entry = MACH_PORT_NULL;
	kr = mach_make_memory_entry_64(mach_task_self(), &esize,
	    (memory_object_offset_t)addr, VM_PROT_READ | VM_PROT_WRITE,
	    &entry, MACH_PORT_NULL);
	emit("c178.vm.entry kr=%d entry_ne0=%d size_ge=%d", kr,
	    entry != MACH_PORT_NULL, esize >= size);
	addr2 = 0;
	kr2 = (kern_return_t)-1;
	if (kr == KERN_SUCCESS) {
		kr2 = vm_map(mach_task_self(), &addr2, size, 0,
		    VM_FLAGS_ANYWHERE, entry, 0, FALSE,
		    VM_PROT_READ | VM_PROT_WRITE, VM_PROT_READ | VM_PROT_WRITE,
		    VM_INHERIT_NONE);
	}
	emit("c178.vm.map kr=%d alias_read=%d", kr2,
	    kr2 == KERN_SUCCESS && *(unsigned char *)addr2 == 0x5a);
	{
		int alias_sees = 0;

		if (kr2 == KERN_SUCCESS) {
			*(unsigned char *)addr2 = 0x7b;
			alias_sees = *(unsigned char *)addr == 0x7b;
		}
		emit("c178.vm.alias original_sees=%d", alias_sees);
	}
	region = addr2;
	rsize = 0;
	obj = MACH_PORT_NULL;
	cnt = VM_REGION_BASIC_INFO_COUNT_64;
	kr = (kern_return_t)-1;
	if (kr2 == KERN_SUCCESS) {
		kr = vm_region_64(mach_task_self(), &region, &rsize,
		    VM_REGION_BASIC_INFO_64, (vm_region_info_t)&bi, &cnt, &obj);
	}
	emit("c178.vm.map_region kr=%d obj_ne0=%d", kr,
	    obj != MACH_PORT_NULL);
	if (obj != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), obj);
	}
	if (kr2 == KERN_SUCCESS) {
		vm_deallocate(mach_task_self(), addr2, size);
	}
	if (entry != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), entry);
	}

	kr = vm_protect(mach_task_self(), addr, (vm_size_t)page, FALSE,
	    VM_PROT_READ);
	region = addr;
	rsize = 0;
	obj = MACH_PORT_NULL;
	cnt = VM_REGION_BASIC_INFO_COUNT_64;
	kr2 = vm_region_64(mach_task_self(), &region, &rsize,
	    VM_REGION_BASIC_INFO_64, (vm_region_info_t)&bi, &cnt, &obj);
	emit("c178.vm.protect kr=%d rdonly=%d", kr,
	    kr2 == KERN_SUCCESS && bi.protection == VM_PROT_READ);
	if (obj != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), obj);
	}
	kr = vm_protect(mach_task_self(), addr, (vm_size_t)page, FALSE,
	    VM_PROT_READ | VM_PROT_WRITE);
	emit("c178.vm.protect_restore kr=%d", kr);

	kr = vm_allocate(mach_task_self(), &addr, size, VM_FLAGS_FIXED);
	emit("c178.vm.fixed_busy kr=%d", kr);
	kr = vm_deallocate(mach_task_self(), addr, 0);
	emit("c178.vm.dealloc0 kr=%d", kr);
	kr = vm_deallocate(mach_task_self(), addr, size);
	emit("c178.vm.dealloc kr=%d", kr);
	region = addr;
	rsize = 0;
	obj = MACH_PORT_NULL;
	cnt = VM_REGION_BASIC_INFO_COUNT_64;
	kr = vm_region_64(mach_task_self(), &region, &rsize,
	    VM_REGION_BASIC_INFO_64, (vm_region_info_t)&bi, &cnt, &obj);
	emit("c178.vm.gone kr=%d", kr);
	kr = vm_deallocate(mach_task_self(), addr, (vm_size_t)page);
	emit("c178.vm.dealloc_bad kr=%d", kr);
}

static void
case_semkq(void)
{
	sem_t s;
	sem_t *sp;
	struct timespec ts, zero;
	struct kevent kev, ev;
	struct itimerval itv;
	struct sigaction sa;
	int r, v, kq, pfd[2], fd, n, st;
	pid_t cp;
	int (*stw)(sem_t *, const struct timespec *);

	case_dir("semkq");
	memset(&s, 0, sizeof(s));
	errno = 0;
	r = sem_init(&s, 0, 1);
	emit("c178.sem.init r=%d errno=%d", r, errno);
	if (r == 0) {
		sem_getvalue(&s, &v);
		emit("c178.sem.init_value v1=%d", v == 1);
		sem_destroy(&s);
	}
	errno = 0;
	r = sem_init(&s, 1, 0);
	emit("c178.sem.init_pshared r=%d errno=%d", r, errno);
	if (r == 0) {
		sem_destroy(&s);
	}

	sem_unlink("/C178sem");
	errno = 0;
	sp = sem_open("/C178sem", O_CREAT | O_EXCL, 0600, 1);
	emit("c178.sem.open ok=%d errno=%d", sp != SEM_FAILED, errno);
	if (sp == SEM_FAILED) {
		return;
	}
	{
		sem_t *sp2;

		errno = 0;
		sp2 = sem_open("/C178sem", O_CREAT | O_EXCL, 0600, 1);
		emit("c178.sem.open_excl ok=%d errno=%d", sp2 != SEM_FAILED,
		    errno);
		if (sp2 != SEM_FAILED) {
			sem_close(sp2);
		}
	}
	v = -1;
	r = sem_getvalue(sp, &v);
	emit("c178.sem.value1 r=%d v1=%d", r, v == 1);
	errno = 0;
	r = sem_trywait(sp);
	emit("c178.sem.trywait r=%d errno=%d", r, errno);
	errno = 0;
	r = sem_trywait(sp);
	emit("c178.sem.trywait2 r=%d errno=%d", r, errno);
	r = sem_post(sp);
	r |= sem_post(sp);
	v = -1;
	{
		int gr = sem_getvalue(sp, &v);

		emit("c178.sem.post2 r=%d getvalue=%d v_ge1=%d", r, gr, v >= 1);
	}
	r = sem_wait(sp);
	emit("c178.sem.wait r=%d", r);
	stw = (int (*)(sem_t *, const struct timespec *))sym("sem_timedwait");
	if (stw == NULL) {
		emit("c178.sem.timedwait missing");
	} else {
		clock_gettime(CLOCK_REALTIME, &ts);
		errno = 0;
		r = stw(sp, &ts);
		emit("c178.sem.timedwait r=%d errno=%d", r, errno);
		ts.tv_sec -= 1;
		errno = 0;
		r = stw(sp, &ts);
		emit("c178.sem.timedwait_past r=%d errno=%d", r, errno);
		r = sem_post(sp);
		clock_gettime(CLOCK_REALTIME, &ts);
		ts.tv_sec += 5;
		r |= stw(sp, &ts);
		emit("c178.sem.timedwait_ok r=%d", r);
	}
	while (sem_trywait(sp) == 0) {
	}
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler_usr1;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGALRM, &sa, NULL);
	memset(&itv, 0, sizeof(itv));
	itv.it_value.tv_usec = 10000;
	setitimer(ITIMER_REAL, &itv, NULL);
	errno = 0;
	r = sem_wait(sp);
	emit("c178.sem.wait_intr r=%d errno=%d", r, errno);
	memset(&itv, 0, sizeof(itv));
	setitimer(ITIMER_REAL, &itv, NULL);
	emit("c178.sem.flag g_flag=%d", g_flag != 0);
	sem_close(sp);
	sem_unlink("/C178sem");

	errno = 0;
	sp = sem_open("/C178sem", O_CREAT | O_EXCL, 0600, SEM_VALUE_MAX);
	emit("c178.sem.open_max ok=%d errno=%d", sp != SEM_FAILED, errno);
	if (sp != SEM_FAILED) {
		errno = 0;
		r = sem_post(sp);
		emit("c178.sem.post_max r=%d errno=%d", r, errno);
		sem_close(sp);
		sem_unlink("/C178sem");
	}
	errno = 0;
	sp = sem_open("/C178nosuch", 0);
	emit("c178.sem.open_missing ok=%d errno=%d", sp != SEM_FAILED, errno);
	if (sp != SEM_FAILED) {
		sem_close(sp);
	}
	errno = 0;
	r = sem_unlink("/C178nosuch");
	emit("c178.sem.unlink_missing r=%d errno=%d", r, errno);
	{
		char nm[80];

		snprintf(nm, sizeof(nm), "/C178sem_%s",
		    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
		errno = 0;
		sp = sem_open(nm, O_CREAT, 0600, 1);
		emit("c178.sem.name_long ok=%d errno=%d", sp != SEM_FAILED,
		    errno);
		if (sp != SEM_FAILED) {
			sem_close(sp);
			sem_unlink(nm);
		}
	}

	kq = kqueue();
	emit("c178.kq.create ge0=%d", kq >= 0);
	EV_SET(&kev, 0x1234, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
	errno = 0;
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	emit("c178.kq.user_add r=%d errno=%d", r, errno);
	EV_SET(&kev, 0x1234, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	emit("c178.kq.user_trigger r=%d", r);
	memset(&ev, 0, sizeof(ev));
	memset(&zero, 0, sizeof(zero));
	n = kevent(kq, NULL, 0, &ev, 1, &zero);
	emit("c178.kq.user_wait n=%d filter=%d fflags=0x%x", n,
	    ev.filter == EVFILT_USER, (unsigned)ev.fflags);
	close(kq);

	kq = kqueue();
	pipe(pfd);
	if (write(pfd[1], "z", 1) != 1) {
		emit("c178.kq.pipe_write failed");
	}
	EV_SET(&kev, pfd[0], EVFILT_READ, EV_ADD, 0, 0, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	memset(&ev, 0, sizeof(ev));
	n = kevent(kq, NULL, 0, &ev, 1, &zero);
	emit("c178.kq.read n=%d filter=%d data1=%d", n,
	    ev.filter == EVFILT_READ, ev.data == 1);
	{
		char c;

		if (read(pfd[0], &c, 1) != 1) {
			emit("c178.kq.pipe_read failed");
		}
	}
	EV_SET(&kev, pfd[1], EVFILT_WRITE, EV_ADD, 0, 0, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	memset(&ev, 0, sizeof(ev));
	n = kevent(kq, NULL, 0, &ev, 1, &zero);
	emit("c178.kq.write n=%d filter=%d data_gt0=%d", n,
	    ev.filter == EVFILT_WRITE, ev.data > 0);
	close(pfd[0]);
	close(pfd[1]);
	close(kq);

	kq = kqueue();
	EV_SET(&kev, 9999, EVFILT_READ, EV_ADD, 0, 0, NULL);
	memset(&ev, 0, sizeof(ev));
	n = kevent(kq, &kev, 1, &ev, 1, NULL);
	emit("c178.kq.badfd n=%d err=%d data_ebadf=%d", n,
	    (ev.flags & EV_ERROR) != 0, ev.data == EBADF);
	EV_SET(&kev, 9998, EVFILT_READ, EV_DELETE, 0, 0, NULL);
	memset(&ev, 0, sizeof(ev));
	n = kevent(kq, &kev, 1, &ev, 1, NULL);
	emit("c178.kq.del_missing n=%d err=%d data_enoent=%d", n,
	    (ev.flags & EV_ERROR) != 0, ev.data == ENOENT);
	close(kq);

	kq = kqueue();
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler_usr1;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGUSR2, &sa, NULL);
	EV_SET(&kev, SIGUSR2, EVFILT_SIGNAL, EV_ADD, 0, 0, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	kill(getpid(), SIGUSR2);
	memset(&ev, 0, sizeof(ev));
	ts.tv_sec = 0;
	ts.tv_nsec = 100000000L;
	n = kevent(kq, NULL, 0, &ev, 1, &ts);
	emit("c178.kq.signal n=%d filter=%d data1=%d", n,
	    ev.filter == EVFILT_SIGNAL, ev.data == 1);
	close(kq);

	kq = kqueue();
	EV_SET(&kev, 0x99, EVFILT_TIMER, EV_ADD, 0, 1, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	ts.tv_sec = 0;
	ts.tv_nsec = 100000000L;
	memset(&ev, 0, sizeof(ev));
	n = kevent(kq, NULL, 0, &ev, 1, &ts);
	emit("c178.kq.timer n=%d filter=%d data_gt0=%d", n,
	    ev.filter == EVFILT_TIMER, ev.data > 0);
	close(kq);

	kq = kqueue();
	cp = fork();
	if (cp == 0) {
		_exit(0);
	}
	EV_SET(&kev, cp, EVFILT_PROC, EV_ADD, NOTE_EXIT, 0, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	ts.tv_sec = 5;
	ts.tv_nsec = 0;
	memset(&ev, 0, sizeof(ev));
	n = kevent(kq, NULL, 0, &ev, 1, &ts);
	emit("c178.kq.proc n=%d filter=%d exit=%d", n,
	    ev.filter == EVFILT_PROC, (ev.fflags & NOTE_EXIT) != 0);
	waitpid(cp, &st, 0);
	close(kq);

	kq = kqueue();
	fd = open("vf", O_CREAT | O_RDWR, 0644);
	EV_SET(&kev, fd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
	    NOTE_DELETE | NOTE_WRITE, 0, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	unlink("vf");
	ts.tv_sec = 5;
	ts.tv_nsec = 0;
	memset(&ev, 0, sizeof(ev));
	n = kevent(kq, NULL, 0, &ev, 1, &ts);
	emit("c178.kq.vnode n=%d filter=%d del=%d", n,
	    ev.filter == EVFILT_VNODE, (ev.fflags & NOTE_DELETE) != 0);
	close(fd);
	close(kq);

	kq = kqueue();
	memset(&zero, 0, sizeof(zero));
	n = kevent(kq, NULL, 0, NULL, 0, NULL);
	emit("c178.kq.noevents n=%d", n);
	memset(&ev, 0, sizeof(ev));
	n = kevent(kq, NULL, 0, &ev, 1, &zero);
	emit("c178.kq.timeout n=%d", n);
	close(kq);
}

static void
case_shm(void)
{
	int fd, fd2, r;
	char *p1, *p2;
	struct stat sb;
	size_t pg = (size_t)getpagesize();
	char name[80];

	case_dir("shm");
	shm_unlink("/C178shm");
	errno = 0;
	fd = shm_open("/C178shm", O_CREAT | O_RDWR | O_EXCL, 0600);
	emit("c178.shm.create ok=%d errno=%d", fd >= 0, errno);
	if (fd < 0) {
		return;
	}
	errno = 0;
	fd2 = shm_open("/C178shm", O_CREAT | O_RDWR | O_EXCL, 0600);
	emit("c178.shm.excl ok=%d errno=%d", fd2 >= 0, errno);
	if (fd2 >= 0) {
		close(fd2);
	}
	errno = 0;
	r = ftruncate(fd, (off_t)pg);
	emit("c178.shm.trunc r=%d errno=%d", r, errno);
	memset(&sb, 0, sizeof(sb));
	r = fstat(fd, &sb);
	emit("c178.shm.stat r=%d size_eq=%d", r, sb.st_size == (off_t)pg);
	errno = 0;
	r = ftruncate(fd, -1);
	emit("c178.shm.trunc_neg r=%d errno=%d", r, errno);
	p1 = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	emit("c178.shm.map ok=%d", p1 != MAP_FAILED);
	if (p1 == MAP_FAILED) {
		close(fd);
		shm_unlink("/C178shm");
		return;
	}
	memset(p1, 'S', 16);
	p2 = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	emit("c178.shm.map2 ok=%d sees=%d", p2 != MAP_FAILED,
	    p2 != MAP_FAILED && memcmp(p2, p1, 16) == 0);
	errno = 0;
	r = msync(p1, pg, MS_SYNC);
	emit("c178.shm.msync r=%d errno=%d", r, errno);
	errno = 0;
	p2 = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 1);
	emit("c178.shm.map_off ok=%d errno=%d", p2 != MAP_FAILED, errno);
	if (p2 != MAP_FAILED) {
		munmap(p2, pg);
	}
	errno = 0;
	p2 = mmap(NULL, 0, PROT_READ, MAP_SHARED, fd, 0);
	emit("c178.shm.map_zero ok=%d errno=%d", p2 != MAP_FAILED, errno);
	if (p2 != MAP_FAILED) {
		munmap(p2, 0);
	}
	munmap(p1, pg);
	close(fd);
	errno = 0;
	r = shm_unlink("/C178shm");
	emit("c178.shm.unlink r=%d errno=%d", r, errno);
	errno = 0;
	fd = shm_open("/C178shm", O_RDWR, 0);
	emit("c178.shm.gone ok=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		close(fd);
	}
	snprintf(name, sizeof(name), "/C178shm_%s",
	    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
	errno = 0;
	fd = shm_open(name, O_RDWR, 0);
	emit("c178.shm.name_long ok=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		close(fd);
	}
	p1 = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED, -1,
	    0);
	emit("c178.shm.anon_shared ok=%d", p1 != MAP_FAILED);
	if (p1 != MAP_FAILED) {
		munmap(p1, pg);
	}
}

static void
case_spawnfa3(void)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	char exe[PATH_MAX], buf[256], num[16];
	uint32_t sz = sizeof(exe);
	char *argv[6];
	struct proc_bsdinfo bi;
	int r, fd, exitcode, pfd[2], wst, pr;
	pid_t pid;

	case_dir("spawnfa3");
	mkdir("d1", 0700);
	mkdir("d1/d2", 0700);
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("c178.spawn noexe");
		return;
	}
	argv[0] = exe;
	argv[1] = (char *)"--child-report";
	argv[2] = NULL;
	argv[3] = NULL;
	argv[4] = NULL;

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addchdir_np(&fa, "d1");
	posix_spawn_file_actions_addchdir_np(&fa, "d2");
	posix_spawn_file_actions_addopen(&fa, 1, "out", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c178.spawn.chdir2 r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	emit("c178.spawn.chdir2_file exists=%d", access("d1/d2/out", F_OK) == 0);

	fd = open("d1", O_RDONLY);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addfchdir_np(&fa, fd);
	posix_spawn_file_actions_addopen(&fa, 1, "out2", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c178.spawn.fchdir_open r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	emit("c178.spawn.fchdir_file exists=%d", access("d1/out2", F_OK) == 0);
	close(fd);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "outA", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	posix_spawn_file_actions_addopen(&fa, 1, "outB", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c178.spawn.open_twice r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	{
		struct stat sa, sb;

		emit("c178.spawn.open_twice_files a_empty=%d b_nonempty=%d",
		    stat("outA", &sa) == 0 && sa.st_size == 0,
		    stat("outB", &sb) == 0 && sb.st_size > 0);
	}

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addclose(&fa, 12345);
	posix_spawn_file_actions_addopen(&fa, 1, "outC", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c178.spawn.close_bad r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	emit("c178.spawn.close_bad_file exists=%d", access("outC", F_OK) == 0);

	write_file("data0", "q", 0644);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 0, "data0", O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&fa, 1, "outD", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c178.spawn.stdin_open r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	if (read_first_line("outD", buf, sizeof(buf)) == 0) {
		emit("c178.spawn.stdin_report %s", buf);
	}

	write_file("app", "abc", 0644);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "app", O_WRONLY | O_APPEND, 0644);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c178.spawn.append r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	{
		char abuf[256];
		int afd = open("app", O_RDONLY);
		ssize_t an = afd >= 0 ? read(afd, abuf, sizeof(abuf) - 1) : -1;

		if (afd >= 0) {
			close(afd);
		}
		if (an > 0) {
			abuf[an] = '\0';
		} else {
			abuf[0] = '\0';
		}
		emit("c178.spawn.append_report prefix=%d has_stdout=%d",
		    strncmp(abuf, "abc", 3) == 0,
		    strstr(abuf, "stdout_file=1") != NULL);
	}

	pipe(pfd);
	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_CLOEXEC_DEFAULT);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "outE", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	snprintf(num, sizeof(num), "%d", pfd[0]);
	argv[1] = (char *)"--child-fd";
	argv[2] = num;
	argv[3] = (char *)"0";
	argv[4] = NULL;
	r = spawn_wait(exe, &fa, &at, argv, &exitcode);
	emit("c178.spawn.cloexec_default r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&at);
	if (read_first_line("outE", buf, sizeof(buf)) == 0) {
		emit("c178.spawn.cloexec_report closed=%d",
		    strstr(buf, "_open=0") != NULL);
	}
	close(pfd[0]);
	close(pfd[1]);

	argv[1] = (char *)"--child-session";
	argv[2] = NULL;
	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSID);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "outF", O_CREAT | O_WRONLY | O_TRUNC, 0644);
	r = spawn_wait(exe, &fa, &at, argv, &exitcode);
	emit("c178.spawn.setsid r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&at);
	if (read_first_line("outF", buf, sizeof(buf)) == 0) {
		emit("c178.spawn.setsid_report %s", buf);
	}

	argv[1] = (char *)"--child-ok";
	argv[2] = NULL;
	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_START_SUSPENDED);
	pid = 0;
	r = posix_spawn(&pid, exe, NULL, &at, argv, environ);
	emit("c178.spawn.suspended r=%d pid_ne0=%d", r, pid != 0);
	if (r == 0) {
		memset(&bi, 0, sizeof(bi));
		pr = proc_pidinfo(pid, PROC_PIDTBSDINFO, 0, &bi, sizeof(bi));
		emit("c178.spawn.suspended_status r_eq=%d stopped=%d",
		    pr == (int)sizeof(bi), bi.pbi_status == SSTOP);
		kill(pid, SIGCONT);
		wst = 0;
		waitpid(pid, &wst, 0);
		emit("c178.spawn.suspended_exit exited=%d code=%d",
		    WIFEXITED(wst), WIFEXITED(wst) ? WEXITSTATUS(wst) : -1);
	}
	posix_spawnattr_destroy(&at);

	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_RESETIDS);
	argv[1] = (char *)"--child-ok";
	argv[2] = NULL;
	r = spawn_wait(exe, NULL, &at, argv, &exitcode);
	emit("c178.spawn.resetids r=%d exit=%d", r, exitcode);
	posix_spawnattr_destroy(&at);

	pid = fork();
	if (pid == 0) {
		posix_spawnattr_init(&at);
		posix_spawnattr_setflags(&at, POSIX_SPAWN_SETEXEC);
		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addopen(&fa, 1, "outG", O_CREAT | O_WRONLY | O_TRUNC, 0644);
		argv[1] = (char *)"--child-report";
		posix_spawn(&pid, exe, &fa, &at, argv, environ);
		_exit(99);
	}
	wst = 0;
	waitpid(pid, &wst, 0);
	emit("c178.spawn.setexec exited=%d code=%d", WIFEXITED(wst),
	    WIFEXITED(wst) ? WEXITSTATUS(wst) : -1);
	{
		struct stat sg;

		emit("c178.spawn.setexec_file nonempty=%d",
		    stat("outG", &sg) == 0 && sg.st_size > 0);
	}
}

/* ---------------- C185: breadth 7 ---------------- */

static void
case_machmsg2(void)
{
	typedef struct {
		mach_msg_header_t hdr;
		mach_msg_body_t body;
		mach_msg_ool_descriptor_t ool[2];
		mach_msg_trailer_t trailer;
	} ool2_msg_t;
	union {
		mach_msg_header_t hdr;
		mach_msg_max_trailer_t trailer;
		char buf[1024];
	} rcv;
	mach_msg_header_t shdr;
	mach_msg_trailer_t *tr;
	mach_port_t rp = MACH_PORT_NULL, dead = MACH_PORT_NULL;
	mach_port_limits_t lim;
	mach_msg_type_number_t cnt;
	mach_msg_size_t o2size = (mach_msg_size_t)offsetof(ool2_msg_t, trailer);
	ool2_msg_t o2;
	char *page;
	vm_size_t pg = (vm_size_t)getpagesize();
	kern_return_t kr, kr2;

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
	mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);

	memset(&shdr, 0, sizeof(shdr));
	shdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	shdr.msgh_size = sizeof(shdr);
	shdr.msgh_remote_port = rp;
	shdr.msgh_id = 0x1850;
	kr = mach_msg(&shdr, MACH_SEND_MSG, sizeof(shdr), 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	memset(&rcv, 0, sizeof(rcv));
	kr = mach_msg(&rcv.hdr, MACH_RCV_MSG |
	    MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0) |
	    MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_SEQNO), 0,
	    sizeof(rcv), rp, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	tr = (mach_msg_trailer_t *)((char *)&rcv.hdr + rcv.hdr.msgh_size);
	emit("c185.machmsg.trailer_seqno kr=%d id_eq=%d size_gt_base=%d",
	    kr, rcv.hdr.msgh_id == 0x1850,
	    tr->msgh_trailer_size > sizeof(mach_msg_trailer_t));

	memset(&shdr, 0, sizeof(shdr));
	shdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	shdr.msgh_size = sizeof(shdr);
	shdr.msgh_remote_port = rp;
	shdr.msgh_id = 0x1851;
	mach_msg(&shdr, MACH_SEND_MSG, sizeof(shdr), 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	memset(&rcv, 0, sizeof(rcv));
	kr = mach_msg(&rcv.hdr, MACH_RCV_MSG |
	    MACH_RCV_TRAILER_TYPE(MACH_MSG_TRAILER_FORMAT_0) |
	    MACH_RCV_TRAILER_ELEMENTS(MACH_RCV_TRAILER_AUDIT), 0,
	    sizeof(rcv), rp, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	tr = (mach_msg_trailer_t *)((char *)&rcv.hdr + rcv.hdr.msgh_size);
	emit("c185.machmsg.trailer_audit kr=%d size_ge_seqno=%d",
	    kr, tr->msgh_trailer_size >= sizeof(mach_msg_seqno_trailer_t));

	memset(&lim, 0, sizeof(lim));
	cnt = MACH_PORT_LIMITS_INFO_COUNT;
	kr = mach_port_get_attributes(mach_task_self(), rp,
	    MACH_PORT_LIMITS_INFO, (mach_port_info_t)&lim, &cnt);
	lim.mpl_qlimit = 1;
	kr = mach_port_set_attributes(mach_task_self(), rp,
	    MACH_PORT_LIMITS_INFO, (mach_port_info_t)&lim, cnt);
	memset(&shdr, 0, sizeof(shdr));
	shdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	shdr.msgh_size = sizeof(shdr);
	shdr.msgh_remote_port = rp;
	shdr.msgh_id = 0x1852;
	kr = mach_msg(&shdr, MACH_SEND_MSG, sizeof(shdr), 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	memset(&shdr, 0, sizeof(shdr));
	shdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	shdr.msgh_size = sizeof(shdr);
	shdr.msgh_remote_port = rp;
	shdr.msgh_id = 0x1853;
	kr2 = mach_msg(&shdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
	    sizeof(shdr), 0, MACH_PORT_NULL, 20, MACH_PORT_NULL);
	emit("c185.machmsg.send_timeout kr=%d kr2=%d", kr, kr2);
	memset(&rcv, 0, sizeof(rcv));
	kr = mach_msg(&rcv.hdr, MACH_RCV_MSG, 0, sizeof(rcv), rp,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	memset(&rcv, 0, sizeof(rcv));
	kr2 = mach_msg(&rcv.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
	    sizeof(rcv), rp, 20, MACH_PORT_NULL);
	emit("c185.machmsg.rcv_timeout2 kr=%d kr2=%d", kr, kr2);

	memset(&shdr, 0, sizeof(shdr));
	shdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	shdr.msgh_size = sizeof(shdr);
	shdr.msgh_remote_port = rp;
	shdr.msgh_id = 0x1854;
	mach_msg(&shdr, MACH_SEND_MSG, sizeof(shdr), 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	memset(&rcv, 0, sizeof(rcv));
	kr = mach_msg(&rcv.hdr, MACH_RCV_MSG, 0, sizeof(mach_msg_header_t),
	    rp, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	memset(&rcv, 0, sizeof(rcv));
	kr2 = mach_msg(&rcv.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
	    sizeof(rcv), rp, 20, MACH_PORT_NULL);
	memset(&shdr, 0, sizeof(shdr));
	shdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	shdr.msgh_size = sizeof(shdr);
	shdr.msgh_remote_port = rp;
	shdr.msgh_id = 0x1857;
	mach_msg(&shdr, MACH_SEND_MSG, sizeof(shdr), 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	memset(&rcv, 0, sizeof(rcv));
	kern_return_t kr3 = mach_msg(&rcv.hdr, MACH_RCV_MSG | MACH_RCV_LARGE,
	    0, sizeof(mach_msg_header_t), rp, MACH_MSG_TIMEOUT_NONE,
	    MACH_PORT_NULL);
	memset(&rcv, 0, sizeof(rcv));
	kern_return_t kr4 = mach_msg(&rcv.hdr, MACH_RCV_MSG, 0, sizeof(rcv), rp,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c185.machmsg.too_large kr=%d kr2=%d kr3=%d kr4=%d id_eq=%d", kr,
	    kr2, kr3, kr4, kr4 == KERN_SUCCESS && rcv.hdr.msgh_id == 0x1857);

	page = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE,
	    -1, 0);
	memset(page, 'A', 64);
	memset(page + 64, 'B', 64);
	memset(&o2, 0, sizeof(o2));
	o2.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0) |
	    MACH_MSGH_BITS_COMPLEX;
	o2.hdr.msgh_size = o2size;
	o2.hdr.msgh_remote_port = rp;
	o2.hdr.msgh_id = 0x1855;
	o2.body.msgh_descriptor_count = 2;
	o2.ool[0].address = page;
	o2.ool[0].size = 64;
	o2.ool[0].copy = MACH_MSG_VIRTUAL_COPY;
	o2.ool[0].deallocate = FALSE;
	o2.ool[0].type = MACH_MSG_OOL_DESCRIPTOR;
	o2.ool[1].address = page + 64;
	o2.ool[1].size = 64;
	o2.ool[1].copy = MACH_MSG_VIRTUAL_COPY;
	o2.ool[1].deallocate = FALSE;
	o2.ool[1].type = MACH_MSG_OOL_DESCRIPTOR;
	kr = mach_msg(&o2.hdr, MACH_SEND_MSG | MACH_RCV_MSG, o2size,
	    sizeof(o2), rp, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c185.machmsg.ool2 kr=%d a=%d b=%d sz=%d",
	    kr, kr == KERN_SUCCESS && o2.ool[0].address != NULL &&
	    memcmp(o2.ool[0].address, "AAAA", 4) == 0,
	    kr == KERN_SUCCESS && o2.ool[1].address != NULL &&
	    memcmp(o2.ool[1].address, "BBBB", 4) == 0,
	    kr == KERN_SUCCESS && o2.ool[0].size == 64 && o2.ool[1].size == 64);
	if (kr == KERN_SUCCESS) {
		if (o2.ool[0].address != NULL) {
			vm_deallocate(mach_task_self(),
			    (vm_address_t)o2.ool[0].address, o2.ool[0].size);
		}
		if (o2.ool[1].address != NULL) {
			vm_deallocate(mach_task_self(),
			    (vm_address_t)o2.ool[1].address, o2.ool[1].size);
		}
	}
	munmap(page, pg);

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_DEAD_NAME, &dead);
	memset(&shdr, 0, sizeof(shdr));
	shdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	shdr.msgh_size = sizeof(shdr);
	shdr.msgh_remote_port = dead;
	shdr.msgh_id = 0x1856;
	kr = mach_msg(&shdr, MACH_SEND_MSG, sizeof(shdr), 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c185.machmsg.dead_send kr=%d", kr);
	mach_port_deallocate(mach_task_self(), dead);

	mach_port_destroy(mach_task_self(), rp);
}

static void
case_port2(void)
{
	mach_port_t rp = MACH_PORT_NULL, rp3 = MACH_PORT_NULL;
	mach_port_t np = MACH_PORT_NULL, np2 = MACH_PORT_NULL;
	mach_port_t prev = MACH_PORT_NULL, set = MACH_PORT_NULL;
	mach_port_t poly = MACH_PORT_NULL;
	mach_port_name_t cname = MACH_PORT_NULL, qn = MACH_PORT_NULL;
	mach_port_options_t opts;
	mach_port_qos_t qos;
	mach_port_context_t ctx = 0;
	mach_port_type_t type = 0;
	mach_msg_type_name_t gtype = 0;
	mach_port_name_array_t members = NULL;
	mach_msg_type_number_t mcnt = 0;
	ipc_info_space_t sinfo;
	ipc_info_name_array_t table = NULL;
	mach_msg_type_number_t tcnt = 0;
	ipc_info_tree_name_array_t tree = NULL;
	mach_msg_type_number_t trcnt = 0;
	ipc_info_object_type_t objtype = 0;
	mach_vm_address_t objaddr = 0;
	mach_port_seqno_t seqno = 0;
	mach_msg_size_t msize = 0;
	mach_msg_id_t mid = 0;
	char trbuf[sizeof(mach_msg_max_trailer_t)];
	mach_msg_trailer_info_t trinfo = trbuf;
	mach_msg_type_number_t trcnt2 = 0;
	mach_msg_header_t hdr;
	kern_return_t kr, kr2;

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
	mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);
	kr = mach_port_kobject(mach_task_self(), rp, &objtype, &objaddr);
	emit("c185.port.kobject kr=%d type_ne0=%d addr_ne0=%d",
	    kr, objtype != 0, objaddr != 0);

	memset(&opts, 0, sizeof(opts));
	opts.flags = MPO_QLIMIT;
	opts.mpl.mpl_qlimit = 3;
	kr = mach_port_construct(mach_task_self(), &opts,
	    (mach_port_context_t)0x1234, &cname);
	ctx = 0;
	kr2 = mach_port_get_context(mach_task_self(), cname, &ctx);
	emit("c185.port.construct kr=%d name_ne0=%d kr2=%d ctx_eq=%d",
	    kr, cname != MACH_PORT_NULL, kr2, ctx == 0x1234);
	kr = mach_port_destruct(mach_task_self(), cname, 0,
	    (mach_port_context_t)0x1234);
	emit("c185.port.destruct kr=%d", kr);

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &np);
	kr = mach_port_request_notification(mach_task_self(), rp,
	    MACH_NOTIFY_NO_SENDERS, 0, np, MACH_MSG_TYPE_MAKE_SEND, &prev);
	emit("c185.port.req_nosenders kr=%d prev_null=%d",
	    kr, prev == MACH_PORT_NULL);
	mach_port_deallocate(mach_task_self(), rp);
	memset(&hdr, 0, sizeof(hdr));
	kr = mach_msg(&hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
	    sizeof(hdr) + sizeof(mach_msg_trailer_t), np, 200, MACH_PORT_NULL);
	emit("c185.port.nosenders_msg kr=%d id_eq=%d size_eq=%d", kr,
	    hdr.msgh_id == MACH_NOTIFY_NO_SENDERS,
	    hdr.msgh_size == sizeof(mach_msg_header_t));
	if (kr == KERN_SUCCESS) {
		mach_msg_destroy(&hdr);
	}
	mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp3);
	mach_port_insert_right(mach_task_self(), rp3, rp3, MACH_MSG_TYPE_MAKE_SEND);
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &np2);
	kr = mach_port_request_notification(mach_task_self(), rp3,
	    MACH_NOTIFY_DEAD_NAME, 0, np2, MACH_MSG_TYPE_MAKE_SEND, &prev);
	kern_return_t kreq = kr;
	kr2 = mach_port_destroy(mach_task_self(), rp3);
	memset(&hdr, 0, sizeof(hdr));
	kr = mach_msg(&hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
	    sizeof(hdr) + sizeof(mach_msg_trailer_t), np2, 200, MACH_PORT_NULL);
	emit("c185.port.deadname_msg kr=%d req=%d kr2=%d id_eq=%d size_ge=%d",
	    kr, kreq, kr2, hdr.msgh_id == MACH_NOTIFY_DEAD_NAME,
	    hdr.msgh_size >= sizeof(mach_msg_header_t));
	if (kr == KERN_SUCCESS) {
		mach_msg_destroy(&hdr);
	}

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &set);
	mach_port_move_member(mach_task_self(), rp, set);
	kr = mach_port_get_set_status(mach_task_self(), set, &members, &mcnt);
	emit("c185.port.set_status kr=%d cnt1=%d member_eq=%d", kr,
	    mcnt == 1, mcnt == 1 && members[0] == rp);
	if (members != NULL) {
		vm_deallocate(mach_task_self(), (vm_address_t)members,
		    mcnt * sizeof(*members));
	}
	mach_port_move_member(mach_task_self(), rp, MACH_PORT_NULL);

	memset(&sinfo, 0, sizeof(sinfo));
	kr = mach_port_space_info(mach_task_self(), &sinfo, &table, &tcnt,
	    &tree, &trcnt);
	emit("c185.port.space_info kr=%d table_gt0=%d tcnt_eq=%d tree_eq=%d",
	    kr, tcnt > 0, tcnt == sinfo.iis_table_size, trcnt == sinfo.iis_tree_size);
	if (table != NULL) {
		vm_deallocate(mach_task_self(), (vm_address_t)table,
		    tcnt * sizeof(*table));
	}
	if (tree != NULL) {
		vm_deallocate(mach_task_self(), (vm_address_t)tree,
		    trcnt * sizeof(*tree));
	}

	memset(&hdr, 0, sizeof(hdr));
	hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	hdr.msgh_size = sizeof(hdr);
	hdr.msgh_remote_port = rp;
	hdr.msgh_id = 0x1860;
	kr = mach_msg(&hdr, MACH_SEND_MSG, sizeof(hdr), 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	seqno = 0;
	msize = 0;
	mid = 0;
	memset(trbuf, 0, sizeof(trbuf));
	trcnt2 = sizeof(trbuf);
	kr = mach_port_peek(mach_task_self(), rp, MACH_RCV_TRAILER_NULL,
	    &seqno, &msize, &mid, trinfo, &trcnt2);
	emit("c185.port.peek kr=%d seq_gt0=%d size_eq=%d id_eq=%d tr_eq=%d",
	    kr, seqno > 0, msize == sizeof(mach_msg_header_t), mid == 0x1860,
	    trcnt2 == sizeof(mach_msg_trailer_t));
	memset(&hdr, 0, sizeof(hdr));
	kr = mach_msg(&hdr, MACH_RCV_MSG, 0,
	    sizeof(hdr) + sizeof(mach_msg_trailer_t), rp,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c185.port.peek_recv kr=%d id_eq=%d", kr, hdr.msgh_id == 0x1860);

	mach_port_t gp = MACH_PORT_NULL;
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &gp);
	kr = mach_port_guard(mach_task_self(), gp,
	    (mach_port_context_t)0x5678, FALSE);
	ctx = 0;
	kr2 = mach_port_get_context(mach_task_self(), gp, &ctx);
	emit("c185.port.guard kr=%d kr2=%d ctx_eq=%d", kr, kr2, ctx == 0x5678);
	kr = mach_port_unguard(mach_task_self(), gp,
	    (mach_port_context_t)0x5678);
	emit("c185.port.unguard kr=%d", kr);
	mach_port_mod_refs(mach_task_self(), gp, MACH_PORT_RIGHT_RECEIVE, -1);

	kr = mach_port_set_mscount(mach_task_self(), rp, 7);
	emit("c185.port.mscount kr=%d", kr);
	kr = mach_port_insert_right(mach_task_self(), rp, rp,
	    MACH_MSG_TYPE_MAKE_SEND_ONCE);
	kr2 = mach_port_type(mach_task_self(), rp, &type);
	emit("c185.port.send_once kr=%d kr2=%d type_so=%d", kr, kr2,
	    (type & MACH_PORT_TYPE_SEND_ONCE) != 0);
	kr = mach_port_mod_refs(mach_task_self(), rp,
	    MACH_PORT_RIGHT_SEND_ONCE, -1);
	emit("c185.port.send_once_drop kr=%d", kr);

	memset(&qos, 0, sizeof(qos));
	kr = mach_port_allocate_qos(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &qos, &qn);
	emit("c185.port.alloc_qos kr=%d name_ne0=%d", kr, qn != MACH_PORT_NULL);
	if (qn != MACH_PORT_NULL) {
		mach_port_mod_refs(mach_task_self(), qn,
		    MACH_PORT_RIGHT_RECEIVE, -1);
	}

	mach_port_t rn1 = MACH_PORT_NULL, rn2 = MACH_PORT_NULL;

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rn1);
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rn2);
	kr = mach_port_rename(mach_task_self(), rn1, rn2);
	emit("c185.port.rename_busy kr=%d name_exists=%d", kr,
	    kr == KERN_NAME_EXISTS);
	mach_port_mod_refs(mach_task_self(), rn1, MACH_PORT_RIGHT_RECEIVE, -1);
	mach_port_mod_refs(mach_task_self(), rn2, MACH_PORT_RIGHT_RECEIVE, -1);

	kr = mach_port_extract_right(mach_task_self(), rp,
	    MACH_MSG_TYPE_PORT_RECEIVE, &poly, &gtype);
	emit("c185.port.extract_recv kr=%d poly_ne0=%d type_recv=%d", kr,
	    poly != MACH_PORT_NULL, gtype == MACH_MSG_TYPE_PORT_RECEIVE);
	kr = mach_port_type(mach_task_self(), rp, &type);
	emit("c185.port.after_extract kr=%d type=0x%x", kr, (unsigned)type);
	if (poly != MACH_PORT_NULL) {
		mach_port_mod_refs(mach_task_self(), poly,
		    MACH_PORT_RIGHT_RECEIVE, -1);
	}
	mach_port_destroy(mach_task_self(), set);
	mach_port_destroy(mach_task_self(), np);
	mach_port_destroy(mach_task_self(), np2);
}

static void
case_taskinfo2(void)
{
	static const struct {
		const char *name;
		task_flavor_t flavor;
		mach_msg_type_number_t want;
	} tf[] = {
		{ "events", TASK_EVENTS_INFO, TASK_EVENTS_INFO_COUNT },
		{ "dyld", TASK_DYLD_INFO, TASK_DYLD_INFO_COUNT },
		{ "kernelmem", TASK_KERNELMEMORY_INFO, TASK_KERNELMEMORY_INFO_COUNT },
		{ "power", TASK_POWER_INFO, TASK_POWER_INFO_COUNT },
	};
	task_info_data_t info;
	mach_msg_type_number_t cnt;
	thread_info_data_t tinfo;
	thread_act_t th = mach_thread_self();
	arm_neon_state64_t neon;
	arm_debug_state64_t dbg;
	thread_extended_policy_data_t ep;
	mach_msg_type_number_t scnt;
	boolean_t getdefault = FALSE;
	kern_return_t kr;
	size_t i;

	for (i = 0; i < sizeof(tf) / sizeof(tf[0]); i++) {
		memset(&info, 0, sizeof(info));
		cnt = TASK_INFO_MAX;
		kr = task_info(mach_task_self(), tf[i].flavor,
		    (task_info_t)&info, &cnt);
		emit("c185.task.%s kr=%d cnt_eq=%d", tf[i].name, kr,
		    cnt == tf[i].want);
	}

	memset(&tinfo, 0, sizeof(tinfo));
	cnt = THREAD_INFO_MAX;
	kr = thread_info(th, THREAD_SCHED_TIMESHARE_INFO, (thread_info_t)&tinfo,
	    &cnt);
	emit("c185.thread.sched_ts kr=%d cnt_gt0=%d", kr, cnt > 0);
	memset(&tinfo, 0, sizeof(tinfo));
	cnt = THREAD_INFO_MAX;
	kr = thread_info(th, THREAD_SCHED_RR_INFO, (thread_info_t)&tinfo, &cnt);
	emit("c185.thread.sched_rr kr=%d cnt_gt0=%d", kr, cnt > 0);
	memset(&tinfo, 0, sizeof(tinfo));
	cnt = THREAD_INFO_MAX;
	kr = thread_info(th, THREAD_SCHED_FIFO_INFO, (thread_info_t)&tinfo,
	    &cnt);
	emit("c185.thread.sched_fifo kr=%d cnt_gt0=%d", kr, cnt > 0);

	memset(&neon, 0, sizeof(neon));
	cnt = ARM_NEON_STATE64_COUNT;
	kr = thread_get_state(th, ARM_NEON_STATE64, (thread_state_t)&neon,
	    &cnt);
	emit("c185.thread.neon kr=%d cnt_eq=%d", kr,
	    cnt == ARM_NEON_STATE64_COUNT);
	memset(&dbg, 0, sizeof(dbg));
	cnt = ARM_DEBUG_STATE64_COUNT;
	kr = thread_get_state(th, ARM_DEBUG_STATE64, (thread_state_t)&dbg,
	    &cnt);
	emit("c185.thread.debug kr=%d cnt_eq=%d", kr,
	    cnt == ARM_DEBUG_STATE64_COUNT);

	memset(&ep, 0, sizeof(ep));
	scnt = THREAD_EXTENDED_POLICY_COUNT;
	getdefault = FALSE;
	kr = thread_policy_get(th, THREAD_EXTENDED_POLICY,
	    (thread_policy_t)&ep, &scnt, &getdefault);
	emit("c185.thread.policy kr=%d cnt_eq=%d getdefault=%d", kr,
	    scnt == THREAD_EXTENDED_POLICY_COUNT, getdefault);
	mach_port_deallocate(mach_task_self(), th);
}

static void
case_mem2(void)
{
	char *page;
	vm_size_t pg = (vm_size_t)getpagesize();
	mach_vm_address_t target = 0;
	mach_vm_size_t outsize = 0;
	vm_address_t vtarget = 0;
	vm_prot_t cur = 0, maxp = 0;
	mach_port_t entry = MACH_PORT_NULL, mobj = MACH_PORT_NULL;
	integer_t disp = 0, refs = 0;
	char rbuf[16];
	kern_return_t kr;

	page = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE,
	    -1, 0);
	memset(page, 'M', 16);
	outsize = pg;
	kr = mach_make_memory_entry_64(mach_task_self(), &outsize,
	    (mach_vm_address_t)page, VM_PROT_READ | VM_PROT_WRITE, &entry,
	    MACH_PORT_NULL);
	emit("c185.mem.entry kr=%d entry_ne0=%d size_ge=%d", kr,
	    entry != MACH_PORT_NULL, outsize >= pg);
	kr = mach_memory_object_memory_entry_64(mach_host_self(), TRUE, pg,
	    VM_PROT_READ | VM_PROT_WRITE, MACH_PORT_NULL, &mobj);
	emit("c185.mem.object kr=%d obj_ne0=%d", kr, mobj != MACH_PORT_NULL);
	if (mobj != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), mobj);
	}

	kr = mach_vm_remap(mach_task_self(), &target, pg, 0, VM_FLAGS_ANYWHERE,
	    mach_task_self(), (mach_vm_address_t)page, FALSE, &cur, &maxp,
	    VM_INHERIT_NONE);
	emit("c185.mem.remap kr=%d addr_ne0=%d content=%d", kr, target != 0,
	    kr == KERN_SUCCESS && ((char *)target)[0] == 'M');
	if (kr == KERN_SUCCESS) {
		((char *)target)[0] = 'X';
		emit("c185.mem.remap_alias shared=%d", page[0] == 'X');
		page[0] = 'M';
		mach_vm_deallocate(mach_task_self(), target, pg);
	}
	kr = vm_remap(mach_task_self(), &vtarget, pg, 0, VM_FLAGS_ANYWHERE,
	    mach_task_self(), (vm_address_t)page, TRUE, &cur, &maxp,
	    VM_INHERIT_NONE);
	emit("c185.mem.vm_remap kr=%d addr_ne0=%d", kr, vtarget != 0);
	if (kr == KERN_SUCCESS) {
		((char *)vtarget)[0] = 'Y';
		emit("c185.mem.vm_remap_copy independent=%d", page[0] == 'M');
		vm_deallocate(mach_task_self(), vtarget, pg);
	}

	outsize = 0;
	memset(rbuf, 0, sizeof(rbuf));
	kr = mach_vm_read_overwrite(mach_task_self(), (mach_vm_address_t)page,
	    4, (mach_vm_address_t)rbuf, &outsize);
	emit("c185.mem.read kr=%d size_eq=%d content=%d", kr, outsize == 4,
	    rbuf[0] == 'M');
	kr = mach_vm_write(mach_task_self(), (mach_vm_address_t)(page + 8),
	    (vm_offset_t)(uintptr_t)"WRT", 3);
	emit("c185.mem.write kr=%d back=%d", kr,
	    memcmp(page + 8, "WRT", 3) == 0);
	kr = mach_vm_msync(mach_task_self(), (mach_vm_address_t)page, pg,
	    VM_SYNC_SYNCHRONOUS);
	emit("c185.mem.msync kr=%d", kr);
	kr = mach_vm_page_query(mach_task_self(), (mach_vm_address_t)page,
	    &disp, &refs);
	emit("c185.mem.page_query kr=%d disp_ge0=%d refs_gt0=%d", kr,
	    disp >= 0, refs > 0);
	kr = mach_vm_behavior_set(mach_task_self(), (mach_vm_address_t)page,
	    pg, VM_BEHAVIOR_RANDOM);
	emit("c185.mem.behavior kr=%d", kr);
	kr = mach_vm_inherit(mach_task_self(), (mach_vm_address_t)page, pg,
	    VM_INHERIT_COPY);
	emit("c185.mem.inherit kr=%d", kr);
	kr = mach_vm_protect(mach_task_self(), (mach_vm_address_t)page, pg,
	    FALSE, VM_PROT_READ);
	kern_return_t kr2 = mach_vm_protect(mach_task_self(),
	    (mach_vm_address_t)page, pg, FALSE, VM_PROT_READ | VM_PROT_WRITE);

	emit("c185.mem.protect kr=%d kr2=%d", kr, kr2);
	munmap(page, pg);
	if (entry != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), entry);
	}
}

static void
case_hostclock(void)
{
	host_t host = mach_host_self();
	vm_size_t pg = 0;
	host_basic_info_data_t hbi;
	vm_statistics64_data_t vs;
	mach_msg_type_number_t cnt;
	clock_serv_t rt = 0, cal = 0;
	mach_timespec_t ts, sleep_t, wake_t;
	int attrbuf[8];
	clock_attr_t attr = attrbuf;
	mach_msg_type_number_t acnt = 0;
	mach_timebase_info_data_t tb;
	uint64_t t1, t2, deadline;
	struct timeval tv1, tv2;
	struct timespec res;
	kern_return_t kr, kr2;
	int r;

	kr = host_page_size(host, &pg);
	emit("c185.host.pagesize kr=%d eq_getpagesize=%d", kr,
	    pg == (vm_size_t)getpagesize());
	memset(&hbi, 0, sizeof(hbi));
	cnt = HOST_BASIC_INFO_COUNT;
	kr = host_info(host, HOST_BASIC_INFO, (host_info_t)&hbi, &cnt);
	emit("c185.host.basic kr=%d cnt_eq=%d mem_gt0=%d cpu_gt0=%d", kr,
	    cnt == HOST_BASIC_INFO_COUNT, hbi.memory_size > 0,
	    hbi.logical_cpu_max > 0);
	memset(&vs, 0, sizeof(vs));
	cnt = HOST_VM_INFO64_COUNT;
	kr = host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&vs, &cnt);
	emit("c185.host.vm64 kr=%d cnt_eq=%d wire_gt0=%d", kr,
	    cnt == HOST_VM_INFO64_COUNT, vs.wire_count > 0);

	kr = host_get_clock_service(host, REALTIME_CLOCK, &rt);
	kr2 = host_get_clock_service(host, CALENDAR_CLOCK, &cal);
	emit("c185.host.clock_ports kr=%d kr2=%d rt_ne0=%d cal_ne0=%d", kr,
	    kr2, rt != 0, cal != 0);
	memset(&ts, 0, sizeof(ts));
	kr = clock_get_time(rt, &ts);
	emit("c185.host.time_rt kr=%d sec_gt0=%d nsec_lt1e9=%d", kr,
	    ts.tv_sec > 0, ts.tv_nsec < 1000000000);
	memset(&ts, 0, sizeof(ts));
	kr = clock_get_time(cal, &ts);
	emit("c185.host.time_cal kr=%d sec_gt0=%d nsec_lt1e9=%d", kr,
	    ts.tv_sec > 0, ts.tv_nsec < 1000000000);
	memset(attrbuf, 0, sizeof(attrbuf));
	acnt = 8;
	kr = clock_get_attributes(rt, CLOCK_GET_TIME_RES, attr, &acnt);
	emit("c185.host.clock_attr kr=%d cnt_gt0=%d res_gt0=%d", kr, acnt > 0,
	    acnt > 0 && attrbuf[0] > 0);

	kr = mach_timebase_info(&tb);
	emit("c185.host.timebase kr=%d numer_gt0=%d denom_gt0=%d", kr,
	    tb.numer > 0, tb.denom > 0);
	t1 = mach_absolute_time();
	deadline = t1 + (1000000ull * tb.denom) / tb.numer;
	kr = mach_wait_until(deadline);
	t2 = mach_absolute_time();
	emit("c185.host.wait_until kr=%d reached=%d", kr, t2 >= deadline);
	emit("c185.host.cont_time gt0=%d", mach_continuous_time() > 0);

	sleep_t.tv_sec = 0;
	sleep_t.tv_nsec = 20 * 1000 * 1000;
	wake_t.tv_sec = 0;
	wake_t.tv_nsec = 0;
	kr = clock_sleep(cal, TIME_RELATIVE, sleep_t, &wake_t);
	emit("c185.host.clock_sleep kr=%d", kr);

	r = gettimeofday(&tv1, NULL);
	r = gettimeofday(&tv2, NULL);
	emit("c185.host.gettimeofday r=%d nondecr=%d", r,
	    tv2.tv_sec > tv1.tv_sec ||
	    (tv2.tv_sec == tv1.tv_sec && tv2.tv_usec >= tv1.tv_usec));
	r = clock_getres(CLOCK_REALTIME, &res);
	emit("c185.host.getres r=%d res_gt0=%d", r,
	    res.tv_sec > 0 || res.tv_nsec > 0);
	emit("c185.host.errstr invalid=%d nonempty=%d",
	    strstr(mach_error_string(KERN_INVALID_ARGUMENT), "invalid") != NULL,
	    mach_error_string(KERN_INVALID_ARGUMENT)[0] != '\0');
	emit("c185.host.errtype mach=%d",
	    strcmp(mach_error_type(KERN_INVALID_ARGUMENT), "mach") == 0);
	if (rt != 0) {
		mach_port_deallocate(mach_task_self(), rt);
	}
	if (cal != 0) {
		mach_port_deallocate(mach_task_self(), cal);
	}
	mach_port_deallocate(mach_task_self(), host);
}

static void
case_semkq2(void)
{
	sem_t *sp = SEM_FAILED;
	int fds[2], sv[2], kq, fd, r, r2, v = 0, st;
	pid_t pid;
	char c;
	struct kevent ke, out[4];
	struct timespec ts, t0, t1;

	sem_unlink("/C185sem2");
	sp = sem_open("/C185sem2", O_CREAT | O_EXCL, 0600, 0);
	emit("c185.sem2.open ok=%d", sp != SEM_FAILED);
	if (sp != SEM_FAILED) {
		if (pipe(fds) != 0) {
			emit("c185.sem2.pipe failed");
		} else {
			pid = fork();
			if (pid == 0) {
				close(fds[0]);
				if (write(fds[1], "x", 1) != 1) {
					_exit(9);
				}
				close(fds[1]);
				_exit(sem_wait(sp) == 0 ? 0 : 1);
			}
			close(fds[1]);
			if (read(fds[0], &c, 1) == 1) {
				sem_post(sp);
			}
			close(fds[0]);
			waitpid(pid, &st, 0);
			emit("c185.sem2.child wait_exit=%d",
			    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
		}
		r = sem_post(sp);
		r2 = sem_getvalue(sp, &v);
		emit("c185.sem2.post r=%d r2=%d v_ge1=%d", r, r2, v >= 1);
		sem_unlink("/C185sem2");
		sem_close(sp);
	}

	kq = kqueue();
	emit("c185.kq2.create ge0=%d", kq >= 0);
	if (kq < 0) {
		return;
	}
	EV_SET(&ke, 1, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	emit("c185.kq2.user_add r=%d", r);
	EV_SET(&ke, 1, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	r = kevent(kq, &ke, 1, out, 4, NULL);
	emit("c185.kq2.user_trigger r=%d filter=%d data=%d", r,
	    r == 1 ? out[0].filter : -1, r == 1 ? (int)out[0].data : -1);
	ts.tv_sec = 0;
	ts.tv_nsec = 20 * 1000 * 1000;
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c185.kq2.user_clear n=%d", r);

	EV_SET(&ke, 2, EVFILT_TIMER, EV_ADD | EV_ONESHOT, 0, 10, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	ts.tv_sec = 1;
	ts.tv_nsec = 0;
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c185.kq2.timer_oneshot n=%d filter=%d", r,
	    r == 1 ? out[0].filter : -1);

	ts.tv_sec = 0;
	ts.tv_nsec = 20 * 1000 * 1000;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	r = kevent(kq, NULL, 0, out, 4, &ts);
	clock_gettime(CLOCK_MONOTONIC, &t1);
	emit("c185.kq2.timeout n=%d elapsed_ge=%d", r,
	    (t1.tv_sec - t0.tv_sec) * 1000000000LL +
	    (t1.tv_nsec - t0.tv_nsec) >= 10000000);

	EV_SET(&ke, 0x12345, EVFILT_READ, EV_ADD | EV_RECEIPT, 0, 0, NULL);
	r = kevent(kq, &ke, 1, out, 4, NULL);
	emit("c185.kq2.receipt_badfd n=%d err=%d data_ebadf=%d", r,
	    r >= 1 ? (out[0].flags & EV_ERROR) != 0 : 0,
	    r >= 1 ? out[0].data == EBADF : 0);

	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	EV_SET(&ke, sv[0], EVFILT_READ, EV_ADD, 0, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	if (write(sv[1], "z", 1) != 1) {
		emit("c185.kq2.sock_write failed");
	}
	ts.tv_sec = 0;
	ts.tv_nsec = 100 * 1000 * 1000;
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c185.kq2.sock_read n=%d filter=%d data_gt0=%d", r,
	    r == 1 ? out[0].filter : -1, r == 1 ? out[0].data > 0 : 0);
	if (read(sv[0], &c, 1) != 1) {
		/* nothing to do */
	}

	fd = open("kqv", O_CREAT | O_RDWR, 0600);
	close(fd);
	fd = open("kqv", O_RDONLY);
	EV_SET(&ke, fd, EVFILT_VNODE, EV_ADD | EV_CLEAR, NOTE_DELETE, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	unlink("kqv");
	ts.tv_sec = 0;
	ts.tv_nsec = 100 * 1000 * 1000;
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c185.kq2.vnode_delete n=%d fflags=%d", r,
	    r == 1 ? (out[0].fflags & NOTE_DELETE) != 0 : 0);
	close(fd);

	EV_SET(&ke, sv[0], EVFILT_READ, EV_DISABLE, 0, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	if (write(sv[1], "w", 1) != 1) {
		emit("c185.kq2.sock_write2 failed");
	}
	ts.tv_sec = 0;
	ts.tv_nsec = 50 * 1000 * 1000;
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c185.kq2.disabled n=%d", r);
	EV_SET(&ke, sv[0], EVFILT_READ, EV_ENABLE, 0, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	ts.tv_sec = 0;
	ts.tv_nsec = 100 * 1000 * 1000;
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c185.kq2.enabled n=%d", r);
	if (read(sv[0], &c, 1) != 1) {
		/* nothing to do */
	}
	close(sv[0]);
	close(sv[1]);

	close(kq);
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c185.kq2.closed r=%d errno_ebadf=%d", r, errno == EBADF);
}
static void
case_spawnfa4(void)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	char exe[PATH_MAX], num[16];
	uint32_t sz = sizeof(exe);
	char *argv[4];
	int r, exitcode, ok;
	struct stat sb;
	struct rlimit rl;
	int bigfd = 9999;
	int (*addchdir)(posix_spawn_file_actions_t *, const char *);

	/* fd numbers above RLIMIT_NOFILE fail with EBADF, so keep the
	 * "big fd" inside this machine's limit; the host's limit is large. */
	if (getrlimit(RLIMIT_NOFILE, &rl) == 0 && rl.rlim_cur != RLIM_INFINITY &&
	    (rlim_t)bigfd >= rl.rlim_cur) {
		bigfd = (int)rl.rlim_cur - 1;
	}

	case_dir("spawnfa4");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("c189.spawnfa4 noexe");
		return;
	}
	snprintf(num, sizeof(num), "5");
	argv[0] = exe;
	argv[1] = (char *)"--child-mode";
	argv[2] = num;
	argv[3] = NULL;

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 5, "mfile",
	    O_CREAT | O_WRONLY | O_TRUNC, 0666);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c189.spawnfa4.openmode r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	ok = 0;
	if (stat("mfile", &sb) == 0) {
		ok = (sb.st_mode & 0777) == 0644;
	}
	emit("c189.spawnfa4.openmode_mode eq644=%d", ok);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, 0, bigfd);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c189.spawnfa4.dup2_big r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, bigfd, "mfile2",
	    O_CREAT | O_WRONLY, 0644);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c189.spawnfa4.open_big r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addclose(&fa, bigfd);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c189.spawnfa4.close_big r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	CALL_EMIT("c189.spawnfa4.inherit_neg",
	    posix_spawn_file_actions_addinherit_np(&fa, -1));
	posix_spawn_file_actions_destroy(&fa);

	mkdir("sub2", 0700);
	posix_spawn_file_actions_init(&fa);
	addchdir = (int (*)(posix_spawn_file_actions_t *, const char *))
	    sym("posix_spawn_file_actions_addchdir");
	if (addchdir == NULL) {
		emit("c189.spawnfa4.addchdir missing");
	} else {
		errno = 0;
		r = addchdir(&fa, "sub2");
		emit("c189.spawnfa4.addchdir r=%d errno=%d", r, errno);
	}
	argv[1] = (char *)"--child-cwd";
	argv[2] = NULL;
	argv[3] = NULL;
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c189.spawnfa4.addchdir_spawn r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawnattr_init(&at);
	{
		size_t n = 7;
		cpu_type_t pref[4];
		int i;

		for (i = 0; i < 4; i++) {
			pref[i] = 0;
		}
		errno = 0;
		r = posix_spawnattr_setbinpref_np(&at, 0, pref, &n);
		emit("c189.spawnattr4.setbinpref0 r=%d n=%zu errno=%d",
		    r, n, errno);
		n = 0;
		errno = 0;
		r = posix_spawnattr_getbinpref_np(&at, 0, NULL, &n);
		emit("c189.spawnattr4.getbinpref0 r=%d n=%zu errno=%d",
		    r, n, errno);
	}
	errno = 0;
	r = posix_spawnattr_setnosmt_np(&at);
	emit("c189.spawnattr4.nosmt r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawnattr_setexceptionports_np(&at, EXC_MASK_BAD_ACCESS,
	    MACH_PORT_NULL, EXCEPTION_DEFAULT, ARM_THREAD_STATE64);
	emit("c189.spawnattr4.excports r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawnattr_setspecialport_np(&at, MACH_PORT_NULL, 11);
	emit("c189.spawnattr4.specialport r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawnattr_setauditsessionport_np(&at, MACH_PORT_NULL);
	emit("c189.spawnattr4.auditsession r=%d errno=%d", r, errno);
	posix_spawnattr_destroy(&at);
}

static void
case_sock2(void)
{
	int sv[2], r, on, fd, fd2, af;
	socklen_t ol;
	char buf[16];
	struct msghdr mh;
	struct iovec iov;
	char cbuf[CMSG_SPACE(sizeof(int))];
	struct cmsghdr *cm;
	struct sockaddr_un sun;
	struct stat sb;

	case_dir("sock2");
	r = socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	emit("c189.sock.stream r=%d", r);
	if (r == 0) {
		on = 0;
		ol = sizeof(on);
		r = getsockopt(sv[0], SOL_SOCKET, SO_TYPE, &on, &ol);
		emit("c189.sock.type r=%d v=%d", r, on);
		r = (int)send(sv[0], "abc", 3, 0);
		emit("c189.sock.send r=%d", r);
		memset(buf, 0, sizeof(buf));
		r = (int)recv(sv[1], buf, 2, MSG_PEEK);
		emit("c189.sock.peek r=%d first=%c", r, buf[0]);
		r = (int)recv(sv[1], buf, 3, 0);
		emit("c189.sock.recv r=%d same=%d", r, buf[0] == 'a');
		fd = open("data", O_CREAT | O_RDWR, 0644);
		if (fd >= 0) {
			write(fd, "x", 1);
			lseek(fd, 0, SEEK_SET);
			memset(&mh, 0, sizeof(mh));
			iov.iov_base = "z";
			iov.iov_len = 1;
			mh.msg_iov = &iov;
			mh.msg_iovlen = 1;
			mh.msg_control = cbuf;
			mh.msg_controllen = sizeof(cbuf);
			cm = CMSG_FIRSTHDR(&mh);
			cm->cmsg_level = SOL_SOCKET;
			cm->cmsg_type = SCM_RIGHTS;
			cm->cmsg_len = CMSG_LEN(sizeof(int));
			memcpy(CMSG_DATA(cm), &fd, sizeof(int));
			r = (int)sendmsg(sv[0], &mh, 0);
			emit("c189.sock.sendfd r=%d", r);
			memset(&mh, 0, sizeof(mh));
			iov.iov_base = buf;
			iov.iov_len = 1;
			mh.msg_iov = &iov;
			mh.msg_iovlen = 1;
			mh.msg_control = cbuf;
			mh.msg_controllen = sizeof(cbuf);
			fd2 = -1;
			r = (int)recvmsg(sv[1], &mh, 0);
			cm = CMSG_FIRSTHDR(&mh);
			if (cm != NULL && cm->cmsg_type == SCM_RIGHTS) {
				memcpy(&fd2, CMSG_DATA(cm), sizeof(int));
			}
			emit("c189.sock.recvfd r=%d got=%d", r, fd2 >= 0);
			if (fd2 >= 0) {
				memset(&sb, 0, sizeof(sb));
				r = fstat(fd2, &sb);
				emit("c189.sock.recvfd_stat r=%d reg=%d size=%lld",
				    r, S_ISREG(sb.st_mode),
				    (long long)sb.st_size);
				close(fd2);
			}
			close(fd);
		}
		r = shutdown(sv[0], SHUT_WR);
		emit("c189.sock.shutdown r=%d", r);
		r = (int)recv(sv[1], buf, sizeof(buf), 0);
		emit("c189.sock.eof r=%d", r);
		close(sv[0]);
		close(sv[1]);
	}

	r = socketpair(AF_UNIX, SOCK_DGRAM, 0, sv);
	emit("c189.sock.dgram r=%d", r);
	if (r == 0) {
		send(sv[0], "hello", 5, 0);
		r = (int)recv(sv[1], buf, sizeof(buf), 0);
		emit("c189.sock.dgram_rw r=%d", r);
		close(sv[0]);
		close(sv[1]);
	}

	errno = 0;
	r = socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv);
	emit("c189.sock.seqpacket r=%d errno=%d", r, errno);
	if (r == 0) {
		close(sv[0]);
		close(sv[1]);
	}

	errno = 0;
	r = socketpair(AF_INET, SOCK_STREAM, 0, sv);
	emit("c189.sock.baddomain r=%d errno=%d", r, errno);

	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	snprintf(sun.sun_path, sizeof(sun.sun_path), "%s/nope", g_td);
	errno = 0;
	r = connect(fd, (struct sockaddr *)&sun, sizeof(sun));
	emit("c189.sock.connect_missing r=%d errno=%d", r, errno);
	close(fd);

	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	snprintf(sun.sun_path, sizeof(sun.sun_path), "%s/sock", g_td);
	errno = 0;
	r = bind(fd, (struct sockaddr *)&sun, sizeof(sun));
	emit("c189.sock.bind r=%d errno=%d", r, errno);
	r = listen(fd, 1);
	emit("c189.sock.listen r=%d", r);
	fd2 = socket(AF_UNIX, SOCK_STREAM, 0);
	r = connect(fd2, (struct sockaddr *)&sun, sizeof(sun));
	emit("c189.sock.connect r=%d", r);
	af = accept(fd, NULL, NULL);
	emit("c189.sock.accept ge0=%d", af >= 0);
	if (af >= 0) {
		close(af);
	}
	close(fd2);
	close(fd);
	unlink(sun.sun_path);
}

static void
case_poll2(void)
{
	int p[2], r;
	char c = 'x';
	struct pollfd pf;
	fd_set rf, wf;
	struct timeval tv;
	struct timespec ts;

	pipe(p);
	pf.fd = p[0];
	pf.events = POLLIN;
	pf.revents = 0;
	r = poll(&pf, 1, 0);
	emit("c189.poll.empty r=%d rev=0x%x", r, pf.revents);
	write(p[1], &c, 1);
	pf.revents = 0;
	r = poll(&pf, 1, 0);
	emit("c189.poll.read r=%d in=%d", r, (pf.revents & POLLIN) != 0);
	pf.events = 0;
	pf.revents = 0;
	r = poll(&pf, 1, 0);
	emit("c189.poll.noevents r=%d rev=0x%x", r, pf.revents);

	FD_ZERO(&rf);
	FD_SET(p[0], &rf);
	tv.tv_sec = 0;
	tv.tv_usec = 0;
	r = select(p[0] + 1, &rf, NULL, NULL, &tv);
	emit("c189.poll.select_read r=%d isset=%d", r,
	    FD_ISSET(p[0], &rf) != 0);
	FD_ZERO(&wf);
	FD_SET(p[1], &wf);
	tv.tv_sec = 0;
	tv.tv_usec = 0;
	r = select(p[1] + 1, NULL, &wf, NULL, &tv);
	emit("c189.poll.select_write r=%d isset=%d", r,
	    FD_ISSET(p[1], &wf) != 0);
	tv.tv_sec = 0;
	tv.tv_usec = 0;
	r = select(0, NULL, NULL, NULL, &tv);
	emit("c189.poll.select_nfds0 r=%d", r);
	errno = 0;
	tv.tv_sec = 0;
	tv.tv_usec = 0;
	r = select(FD_SETSIZE + 1, NULL, NULL, NULL, &tv);
	emit("c189.poll.select_big r=%d errno=%d", r, errno);
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	errno = 0;
	r = pselect(0, NULL, NULL, NULL, &ts, NULL);
	emit("c189.poll.pselect0 r=%d errno=%d", r, errno);
	FD_ZERO(&rf);
	FD_SET(p[0], &rf);
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	r = pselect(p[0] + 1, &rf, NULL, NULL, &ts, NULL);
	emit("c189.poll.pselect_read r=%d isset=%d", r,
	    FD_ISSET(p[0], &rf) != 0);

	close(p[1]);
	pf.fd = p[0];
	pf.events = POLLIN;
	pf.revents = 0;
	r = poll(&pf, 1, 0);
	emit("c189.poll.hup r=%d hup=%d in=%d", r,
	    (pf.revents & POLLHUP) != 0, (pf.revents & POLLIN) != 0);
	pf.fd = 9999;
	pf.events = POLLIN;
	pf.revents = 0;
	r = poll(&pf, 1, 0);
	emit("c189.poll.nval r=%d nval=%d", r, (pf.revents & POLLNVAL) != 0);
	close(p[0]);
}

static void
case_kq3(void)
{
	struct kevent ke, out;
	struct timespec zero;
	struct sigaction sa;
	int kq, p[2], r, fd;
	char buf[8];

	case_dir("kq3");
	kq = kqueue();
	emit("c189.kq.create ge0=%d", kq >= 0);
	if (kq < 0) {
		return;
	}
	memset(&zero, 0, sizeof(zero));
	pipe(p);
	EV_SET(&ke, p[0], EVFILT_READ, EV_ADD | EV_CLEAR, 0, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	emit("c189.kq.add r=%d", r);
	write(p[1], "abcd", 4);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &zero);
	emit("c189.kq.read r=%d data=%d", r, (int)out.data);
	if (read(p[0], buf, 1) == 1) {
		memset(&out, 0, sizeof(out));
		r = kevent(kq, NULL, 0, &out, 1, &zero);
		emit("c189.kq.clear r=%d data=%d", r, (int)out.data);
	}
	EV_SET(&ke, p[1], EVFILT_WRITE, EV_ADD, 0, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	emit("c189.kq.add_write r=%d", r);
	close(p[0]);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &zero);
	emit("c189.kq.write_eof r=%d eof=%d", r,
	    (out.flags & EV_EOF) != 0);
	close(p[1]);

	EV_SET(&ke, 7, EVFILT_USER, EV_ADD | EV_CLEAR, NOTE_TRIGGER, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	emit("c189.kq.user_add r=%d", r);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &zero);
	emit("c189.kq.user_trigger r=%d", r);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &zero);
	emit("c189.kq.user_clear r=%d", r);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler_usr1;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGUSR2, &sa, NULL);
	EV_SET(&ke, SIGUSR2, EVFILT_SIGNAL, EV_ADD | EV_ONESHOT, 0, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	emit("c189.kq.sig_add r=%d", r);
	kill(getpid(), SIGUSR2);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &zero);
	emit("c189.kq.sig_one r=%d data=%d", r, (int)out.data);
	kill(getpid(), SIGUSR2);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &zero);
	emit("c189.kq.sig_gone r=%d", r);

	fd = open("vfile", O_CREAT | O_RDWR, 0644);
	EV_SET(&ke, fd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
	    NOTE_WRITE | NOTE_RENAME, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	emit("c189.kq.vnode_add r=%d", r);
	write(fd, "x", 1);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &zero);
	emit("c189.kq.vnode_write r=%d fflags=0x%x", r, out.fflags);
	rename("vfile", "vfile2");
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &zero);
	emit("c189.kq.vnode_rename r=%d fflags=0x%x", r, out.fflags);
	close(fd);

	memset(&out, 0, sizeof(out));
	EV_SET(&ke, 9999, EVFILT_READ, EV_ADD | EV_RECEIPT, 0, 0, NULL);
	r = kevent(kq, &ke, 1, &out, 1, &zero);
	emit("c189.kq.receipt r=%d err=%d data=%d", r,
	    (out.flags & EV_ERROR) != 0, (int)out.data);

	memset(&out, 0, sizeof(out));
	EV_SET(&ke, 0, 12345, EV_ADD | EV_RECEIPT, 0, 0, NULL);
	r = kevent(kq, &ke, 1, &out, 1, &zero);
	emit("c189.kq.badfilter r=%d err=%d data=%d", r,
	    (out.flags & EV_ERROR) != 0, (int)out.data);

	EV_SET(&ke, 9, EVFILT_USER, EV_ADD | EV_DISPATCH, 0, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	EV_SET(&ke, 9, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &zero);
	emit("c189.kq.dispatch1 r=%d", r);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &zero);
	emit("c189.kq.dispatch2 r=%d", r);
	EV_SET(&ke, 9, EVFILT_USER, EV_ENABLE, 0, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &zero);
	emit("c189.kq.dispatch_enable r=%d", r);
	close(kq);
}

static void
case_clock3(void)
{
	mach_timebase_info_data_t tb;
	struct timespec ts, rq, rm;
	clock_serv_t clk;
	mach_timespec_t mts;
	int abuf[8];
	mach_msg_type_number_t ac;
	uint64_t t0, t1, ticks, el_ns;
	int r;
	kern_return_t kr;

	kr = mach_timebase_info(&tb);
	emit("c189.clock.timebase kr=%d pos=%d", kr,
	    tb.numer > 0 && tb.denom > 0);
	t0 = mach_absolute_time();
	emit("c189.clock.abs_gt0 gt0=%d", t0 > 0);
	emit("c189.clock.cont_gt0 gt0=%d", mach_continuous_time() > 0);
	r = clock_gettime(CLOCK_MONOTONIC, &ts);
	emit("c189.clock.mono r=%d ns_ok=%d", r,
	    ts.tv_nsec >= 0 && ts.tv_nsec < 1000000000);
	kr = host_get_clock_service(mach_host_self(), SYSTEM_CLOCK, &clk);
	emit("c189.clock.sys_service kr=%d", kr);
	if (kr == KERN_SUCCESS) {
		kr = clock_get_time(clk, &mts);
		emit("c189.clock.sys_time kr=%d sec_gt0=%d",
		    kr, mts.tv_sec > 0);
		memset(abuf, 0, sizeof(abuf));
		ac = 8;
		kr = clock_get_attributes(clk, CLOCK_GET_TIME_RES,
		    (clock_attr_t)abuf, &ac);
		emit("c189.clock.sys_attr kr=%d cnt_gt0=%d res_gt0=%d", kr,
		    ac > 0, ac > 0 && abuf[0] > 0);
		mts.tv_sec = 0;
		mts.tv_nsec = 10 * 1000 * 1000;
		clock_sleep(clk, TIME_RELATIVE, mts, &mts);
		emit("c189.clock.sys_sleep reached=1");
		mach_port_deallocate(mach_task_self(), clk);
	}
	ticks = (uint64_t)((1000000ULL * tb.denom) / tb.numer);
	t0 = mach_absolute_time();
	mach_wait_until(t0 + ticks);
	t1 = mach_absolute_time();
	el_ns = (t1 - t0) * tb.numer / tb.denom;
	emit("c189.clock.wait ge1ms=%d lt10s=%d", el_ns >= 1000000ULL,
	    el_ns < 10000000000ULL);
	mach_wait_until(mach_absolute_time());
	emit("c189.clock.wait_now reached=1");
	rq.tv_sec = 0;
	rq.tv_nsec = 1000000;
	r = nanosleep(&rq, &rm);
	emit("c189.clock.nanosleep r=%d", r);
	r = clock_getres(CLOCK_MONOTONIC, &ts);
	emit("c189.clock.res r=%d gt0=%d", r,
	    ts.tv_sec > 0 || ts.tv_nsec > 0);
}

static void
case_sem3(void)
{
	sem_t *sp;
	struct timespec ts;
	struct sigaction sa;
	struct itimerval itv;
	int r, v, st;
	pid_t cp;

	case_dir("sem3");
	sem_unlink("/C189sem");
	errno = 0;
	sp = sem_open("/C189sem", O_CREAT | O_EXCL, 0600, 0);
	emit("c189.sem.open ok=%d errno=%d", sp != SEM_FAILED, errno);
	if (sp == SEM_FAILED) {
		return;
	}
	v = -1;
	r = sem_getvalue(sp, &v);
	emit("c189.sem.getvalue r=%d v0=%d", r, v == 0);
	r = sem_post(sp);
	emit("c189.sem.post r=%d", r);
	r = sem_trywait(sp);
	emit("c189.sem.trywait r=%d", r);
	errno = 0;
	r = sem_trywait(sp);
	emit("c189.sem.trywait2 r=%d errno=%d", r, errno);
	{
		int (*stw)(sem_t *, const struct timespec *);

		stw = (int (*)(sem_t *, const struct timespec *))
		    sym("sem_timedwait");
		if (stw == NULL) {
			emit("c189.sem.timedwait missing");
		} else {
			clock_gettime(CLOCK_REALTIME, &ts);
			ts.tv_sec -= 1;
			errno = 0;
			r = stw(sp, &ts);
			emit("c189.sem.timedwait_past r=%d errno=%d", r, errno);
			sem_post(sp);
			clock_gettime(CLOCK_REALTIME, &ts);
			ts.tv_sec += 5;
			errno = 0;
			r = stw(sp, &ts);
			emit("c189.sem.timedwait_ok r=%d errno=%d", r, errno);
		}
	}
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler_usr1;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGALRM, &sa, NULL);
	memset(&itv, 0, sizeof(itv));
	itv.it_value.tv_usec = 10000;
	setitimer(ITIMER_REAL, &itv, NULL);
	errno = 0;
	r = sem_wait(sp);
	emit("c189.sem.wait_intr r=%d errno=%d", r, errno);
	memset(&itv, 0, sizeof(itv));
	setitimer(ITIMER_REAL, &itv, NULL);
	fflush(g_out);
	cp = fork();
	if (cp == 0) {
		_exit(sem_wait(sp) == 0 ? 0 : 1);
	}
	sem_post(sp);
	waitpid(cp, &st, 0);
	emit("c189.sem.child wait_exit=%d",
	    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	sem_close(sp);
	sem_unlink("/C189sem");
}

static void
case_task3(void)
{
	mach_task_basic_info_data_t mbi;
	mach_msg_type_number_t cnt;
	task_thread_times_info_data_t tti;
	task_absolutetime_info_data_t ati;
	task_affinity_tag_info_data_t aff;
	task_extmod_info_data_t ext;
	task_vm_info_data_t vmi;
	thread_identifier_info_data_t tid;
	thread_act_t thr;
	policy_timeshare_info_data_t pts;
	boolean_t def;
	mach_msg_type_number_t pcnt;
	mach_port_t sp;
	kern_return_t kr;

	cnt = MACH_TASK_BASIC_INFO_COUNT;
	kr = task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
	    (task_info_t)&mbi, &cnt);
	emit("c189.task.basic64 kr=%d cnt_eq=%d vsize_gt0=%d rss_le=%d", kr,
	    cnt == MACH_TASK_BASIC_INFO_COUNT, mbi.virtual_size > 0,
	    mbi.resident_size <= mbi.virtual_size);
	cnt = TASK_THREAD_TIMES_INFO_COUNT;
	kr = task_info(mach_task_self(), TASK_THREAD_TIMES_INFO,
	    (task_info_t)&tti, &cnt);
	emit("c189.task.thtimes kr=%d cnt_eq=%d", kr,
	    cnt == TASK_THREAD_TIMES_INFO_COUNT);
	cnt = TASK_ABSOLUTETIME_INFO_COUNT;
	kr = task_info(mach_task_self(), TASK_ABSOLUTETIME_INFO,
	    (task_info_t)&ati, &cnt);
	emit("c189.task.abs kr=%d cnt_eq=%d", kr,
	    cnt == TASK_ABSOLUTETIME_INFO_COUNT);
	cnt = TASK_AFFINITY_TAG_INFO_COUNT;
	kr = task_info(mach_task_self(), TASK_AFFINITY_TAG_INFO,
	    (task_info_t)&aff, &cnt);
	emit("c189.task.affinity kr=%d cnt_eq=%d", kr,
	    cnt == TASK_AFFINITY_TAG_INFO_COUNT);
	cnt = TASK_EXTMOD_INFO_COUNT;
	kr = task_info(mach_task_self(), TASK_EXTMOD_INFO,
	    (task_info_t)&ext, &cnt);
	emit("c189.task.extmod kr=%d cnt_eq=%d", kr,
	    cnt == TASK_EXTMOD_INFO_COUNT);
	cnt = TASK_VM_INFO_COUNT;
	kr = task_info(mach_task_self(), TASK_VM_INFO_PURGEABLE,
	    (task_info_t)&vmi, &cnt);
	emit("c189.task.vm_purgeable kr=%d cnt_eq=%d", kr,
	    cnt == TASK_VM_INFO_COUNT);

	thr = mach_thread_self();
	cnt = THREAD_IDENTIFIER_INFO_COUNT;
	kr = thread_info(thr, THREAD_IDENTIFIER_INFO,
	    (thread_info_t)&tid, &cnt);
	emit("c189.thr.ident kr=%d cnt_eq=%d id_ne0=%d", kr,
	    cnt == THREAD_IDENTIFIER_INFO_COUNT, tid.thread_id != 0);
	pcnt = POLICY_TIMESHARE_INFO_COUNT;
	def = 0;
	memset(&pts, 0, sizeof(pts));
	kr = thread_policy_get(thr, POLICY_TIMESHARE,
	    (thread_policy_t)&pts, &pcnt, &def);
	emit("c189.thr.policy_get kr=%d cnt_eq=%d def=%d pri_gt0=%d", kr,
	    pcnt == POLICY_TIMESHARE_INFO_COUNT, def, pts.base_priority > 0);
	kr = thread_policy_set(thr, POLICY_TIMESHARE,
	    (thread_policy_t)&pts, POLICY_TIMESHARE_INFO_COUNT);
	emit("c189.thr.policy_set kr=%d", kr);
	sp = MACH_PORT_NULL;
	kr = thread_get_special_port(thr, THREAD_KERNEL_PORT, &sp);
	emit("c189.thr.kernel_port kr=%d ne0=%d", kr, sp != MACH_PORT_NULL);
	if (sp != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), sp);
	}
	mach_port_deallocate(mach_task_self(), thr);
}

static void
case_mmap2(void)
{
	int fd, r;
	void *p, *p2;
	size_t ps = (size_t)getpagesize();
	char vec[8];
	pid_t cp;

	case_dir("mmap2");
	errno = 0;
	fd = shm_open("/C189shm", O_CREAT | O_EXCL | O_RDWR, 0600);
	emit("c189.mmap2.shm_create fd_ge0=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		errno = 0;
		r = ftruncate(fd, (off_t)ps);
		emit("c189.mmap2.trunc r=%d errno=%d", r, errno);
		p = mmap(NULL, ps, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		p2 = mmap(NULL, ps, PROT_READ, MAP_SHARED, fd, 0);
		emit("c189.mmap2.map shared=%d ro=%d", p != MAP_FAILED,
		    p2 != MAP_FAILED);
		if (p != MAP_FAILED && p2 != MAP_FAILED) {
			memcpy(p, "abc", 4);
			emit("c189.mmap2.visible sees=%d",
			    memcmp(p2, "abc", 4) == 0);
			r = msync(p, ps, MS_SYNC | MS_INVALIDATE);
			emit("c189.mmap2.msync r=%d", r);
			r = mincore(p, ps, vec);
			emit("c189.mmap2.mincore r=%d resident=%d", r,
			    r == 0 && (vec[0] & 1) != 0);
			r = madvise(p, ps, MADV_DONTNEED);
			emit("c189.mmap2.madvise r=%d", r);
			r = posix_madvise(p, ps, POSIX_MADV_DONTNEED);
			emit("c189.mmap2.posix_madvise r=%d", r);
			r = mprotect(p, ps, PROT_READ);
			emit("c189.mmap2.protect_ro r=%d", r);
			r = mprotect(p, ps, PROT_READ | PROT_WRITE);
			emit("c189.mmap2.protect_rw r=%d", r);
		}
		if (p2 != MAP_FAILED) {
			munmap(p2, ps);
		}
		if (p != MAP_FAILED) {
			munmap(p, ps);
		}
		errno = 0;
		p = mmap(NULL, ps, PROT_READ, MAP_SHARED, fd, 1);
		emit("c189.mmap2.bad_offset failed=%d errno=%d",
		    p == MAP_FAILED, errno);
		if (p != MAP_FAILED) {
			munmap(p, ps);
		}
		close(fd);
		shm_unlink("/C189shm");
	}
	errno = 0;
	p = mmap(NULL, ps, PROT_READ, MAP_SHARED, -1, 0);
	emit("c189.mmap2.shared_nofd ok=%d errno=%d", p != MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		munmap(p, ps);
	}
	p = mmap(NULL, ps, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED,
	    -1, 0);
	if (p != MAP_FAILED) {
		*(int *)p = 7;
		fflush(g_out);
		cp = fork();
		if (cp == 0) {
			int v = *(int *)p;

			*(int *)p = v + 1;
			_exit(0);
		}
		waitpid(cp, NULL, 0);
		emit("c189.mmap2.anon_shared v8=%d", *(int *)p == 8);
		munmap(p, ps);
	}
	p = mmap(NULL, ps, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE | MAP_NORESERVE, -1, 0);
	if (p != MAP_FAILED) {
		errno = 0;
		r = mlock(p, ps);
		emit("c189.mmap2.mlock r=%d errno=%d", r, errno);
		errno = 0;
		r = munlock(p, ps);
		emit("c189.mmap2.munlock r=%d errno=%d", r, errno);
		munmap(p, ps);
	}
	p = mmap(NULL, ps, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE,
	    -1, 0);
	if (p != MAP_FAILED) {
		p2 = mmap(p, ps, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0);
		emit("c189.mmap2.fixed same=%d", p2 == p);
		if (p2 != MAP_FAILED) {
			munmap(p2, ps);
		} else {
			munmap(p, ps);
		}
	}
}

static void
rm_rf(const char *path)
{
	struct stat sb;
	char cmd[PATH_MAX + 16];

	if (lstat(path, &sb) != 0) {
		return;
	}
	if (S_ISDIR(sb.st_mode)) {
		/* Small fixed tree: let the shell do it, path is ours. */
		snprintf(cmd, sizeof(cmd), "rm -rf '%s'", path);
		if (system(cmd) != 0) {
			/* nothing to do */
		}
	} else {
		unlink(path);
	}
}

/* ---- C195: libsystem_kernel breadth 9 ---- */

static int g_c195_pipe[2];
static void *g_c195_alt;
static size_t g_c195_altsz;
static volatile sig_atomic_t g_c195_onstack;
static volatile sig_atomic_t g_c195_blocked;

static void
c195_restart_handler(int sig)
{
	(void)sig;
	write(g_c195_pipe[1], "x", 1);
}

static void
c195_stack_handler(int sig)
{
	char local;

	(void)sig;
	g_c195_onstack = (void *)&local >= g_c195_alt &&
	    (void *)&local < (void *)((char *)g_c195_alt + g_c195_altsz);
}

static void
c195_mask_handler(int sig)
{
	sigset_t cur;

	sigprocmask(SIG_BLOCK, NULL, &cur);
	g_c195_blocked = sigismember(&cur, sig) == 1;
}

static void
case_wait4(void)
{
	int p[2], st, r;
	pid_t pid, w;
	siginfo_t si;
	struct rusage ru;

	case_dir("wait4");
	pipe(p);
	pid = fork();
	if (pid == 0) {
		char c;

		read(p[0], &c, 1);
		_exit(42);
	}
	close(p[0]);
	errno = 0;
	w = waitpid(pid, &st, WNOHANG);
	emit("c195.wait4.nohang w_zero=%d errno=%d", w == 0, errno);
	write(p[1], "x", 1);
	close(p[1]);
	errno = 0;
	memset(&ru, 0, sizeof(ru));
	w = waitpid(pid, &st, 0);
	emit("c195.wait4.exit w_eq_pid=%d exited=%d code=%d errno=%d",
	    w == pid, WIFEXITED(st) != 0, WEXITSTATUS(st), errno);
	pid = fork();
	if (pid == 0) {
		for (;;) {
			pause();
		}
	}
	kill(pid, SIGSTOP);
	errno = 0;
	w = waitpid(pid, &st, WUNTRACED);
	emit("c195.wait4.stopped w_eq_pid=%d stopped=%d sig_stop=%d errno=%d",
	    w == pid, WIFSTOPPED(st) != 0, WSTOPSIG(st) == SIGSTOP, errno);
	kill(pid, SIGCONT);
	w = waitpid(pid, &st, WCONTINUED);
	emit("c195.wait4.cont w_eq_pid=%d continued=%d", w == pid,
	    WIFCONTINUED(st) != 0);
	kill(pid, SIGKILL);
	waitpid(pid, &st, 0);
	pid = fork();
	if (pid == 0) {
		_exit(7);
	}
	memset(&si, 0, sizeof(si));
	errno = 0;
	r = waitid(P_PID, (id_t)pid, &si, WEXITED | WNOWAIT);
	emit("c195.wait4.nowait r=%d pid_eq=%d code=%d errno=%d", r,
	    si.si_pid == pid, si.si_code, errno);
	errno = 0;
	w = waitpid(pid, &st, 0);
	emit("c195.wait4.reap w_eq_pid=%d code=%d errno=%d", w == pid,
	    WEXITSTATUS(st), errno);
	pid = fork();
	if (pid == 0) {
		_exit(9);
	}
	memset(&si, 0, sizeof(si));
	errno = 0;
	r = waitid(P_ALL, 0, &si, WEXITED);
	emit("c195.wait4.waitid_all r=%d pid_eq=%d code=%d status9=%d errno=%d",
	    r, si.si_pid == pid, si.si_code, si.si_status == 9, errno);
	errno = 0;
	w = waitpid(-1, &st, WNOHANG);
	emit("c195.wait4.echild w=%d errno=%d", w == -1, errno);
	errno = 0;
	w = wait4(-1, &st, 0, &ru);
	emit("c195.wait4.wait4_echild w=%d errno=%d", w == -1, errno);
}

static void
case_sig5(void)
{
	struct sigaction sa, old;
	stack_t st, gst;
	sigset_t set, pend;
	struct itimerval it;
	int r, sig;
	char c;

	case_dir("sig5");
	g_c195_altsz = 64 * 1024;
	g_c195_alt = malloc(g_c195_altsz);
	memset(&st, 0, sizeof(st));
	st.ss_sp = g_c195_alt;
	st.ss_size = g_c195_altsz;
	st.ss_flags = 0;
	errno = 0;
	r = sigaltstack(&st, NULL);
	emit("c195.sig5.altstack_set r=%d errno=%d", r, errno);
	memset(&gst, 0, sizeof(gst));
	r = sigaltstack(NULL, &gst);
	emit("c195.sig5.altstack_get r=%d enabled=%d size_eq=%d", r,
	    (gst.ss_flags & SS_DISABLE) == 0, gst.ss_size == g_c195_altsz);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c195_stack_handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_ONSTACK;
	sigaction(SIGUSR1, &sa, NULL);
	raise(SIGUSR1);
	emit("c195.sig5.onstack in_alt=%d", g_c195_onstack != 0);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c195_mask_handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_NODEFER;
	sigaction(SIGUSR1, &sa, NULL);
	raise(SIGUSR1);
	emit("c195.sig5.nodefer blocked_in_handler=%d", g_c195_blocked != 0);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c195_mask_handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	sigaction(SIGUSR1, &sa, NULL);
	raise(SIGUSR1);
	emit("c195.sig5.no_nodefer blocked_in_handler=%d", g_c195_blocked != 0);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c195_stack_handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_RESETHAND;
	sigaction(SIGUSR1, &sa, NULL);
	raise(SIGUSR1);
	memset(&old, 0, sizeof(old));
	sigaction(SIGUSR1, NULL, &old);
	emit("c195.sig5.resethand dfl_after=%d", old.sa_handler == SIG_DFL);

	pipe(g_c195_pipe);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c195_restart_handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_RESTART;
	sigaction(SIGALRM, &sa, NULL);
	memset(&it, 0, sizeof(it));
	it.it_value.tv_usec = 10000;
	setitimer(ITIMER_REAL, &it, NULL);
	errno = 0;
	r = read(g_c195_pipe[0], &c, 1);
	emit("c195.sig5.restart r=%d errno=%d", r, errno);
	close(g_c195_pipe[0]);
	close(g_c195_pipe[1]);
	pipe(g_c195_pipe);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c195_restart_handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	sigaction(SIGALRM, &sa, NULL);
	setitimer(ITIMER_REAL, &it, NULL);
	errno = 0;
	r = read(g_c195_pipe[0], &c, 1);
	emit("c195.sig5.no_restart r=%d errno=%d", r, errno);
	close(g_c195_pipe[0]);
	close(g_c195_pipe[1]);
	alarm(5);

	sigemptyset(&set);
	sigaddset(&set, SIGUSR2);
	sigprocmask(SIG_BLOCK, &set, NULL);
	raise(SIGUSR2);
	sig = 0;
	r = sigwait(&set, &sig);
	emit("c195.sig5.wait r=%d sig_usr2=%d", r, sig == SIGUSR2);
	sigpending(&pend);
	emit("c195.sig5.wait_cleared pending=%d",
	    sigismember(&pend, SIGUSR2) == 1);
	sigprocmask(SIG_UNBLOCK, &set, NULL);
	st.ss_flags = SS_DISABLE;
	st.ss_sp = NULL;
	st.ss_size = 0;
	sigaltstack(&st, NULL);
	free(g_c195_alt);
}

static void *
c195_park(void *arg)
{
	(void)arg;
	for (;;) {
		pause();
	}
	return NULL;
}

static void
case_thread4(void)
{
	thread_t self = mach_thread_self();
	pthread_t pt;
	kern_return_t kr;
	thread_info_data_t ti;
	mach_msg_type_number_t cnt, nmasks;
	integer_t suspend_count = -1;
	mach_port_t excport = MACH_PORT_NULL;
	exception_mask_t masks[EXC_TYPES_COUNT];
	mach_port_t handlers[EXC_TYPES_COUNT];
	exception_behavior_t behaviors[EXC_TYPES_COUNT];
	thread_state_flavor_t flavors[EXC_TYPES_COUNT];

	pthread_create(&pt, NULL, c195_park, NULL);
	thread_t th = pthread_mach_thread_np(pt);

	kr = thread_suspend(th);
	emit("c195.thread4.suspend kr=%d", kr);
	cnt = THREAD_BASIC_INFO_COUNT;
	memset(&ti, 0, sizeof(ti));
	kr = thread_info(th, THREAD_BASIC_INFO, (thread_info_t)ti, &cnt);
	if (kr == KERN_SUCCESS) {
		suspend_count = ((thread_basic_info_t)ti)->suspend_count;
	}
	emit("c195.thread4.suspend_count kr=%d count=%d", kr, suspend_count);
	kr = thread_resume(th);
	emit("c195.thread4.resume kr=%d", kr);
	kr = thread_resume(th);
	emit("c195.thread4.resume_extra kr=%d", kr);
	kr = thread_suspend(MACH_PORT_NULL);
	emit("c195.thread4.suspend_null kr=%d", kr);

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &excport);
	emit("c195.thread4.excport kr=%d name_ne0=%d", kr,
	    excport != MACH_PORT_NULL);
	kr = mach_port_insert_right(mach_task_self(), excport, excport,
	    MACH_MSG_TYPE_MAKE_SEND);
	emit("c195.thread4.excsend kr=%d", kr);
	kr = thread_set_exception_ports(self, EXC_MASK_ARITHMETIC, excport,
	    EXCEPTION_DEFAULT, ARM_THREAD_STATE64);
	emit("c195.thread4.setexc kr=%d", kr);
	nmasks = 0;
	memset(masks, 0, sizeof(masks));
	memset(behaviors, 0, sizeof(behaviors));
	memset(flavors, 0, sizeof(flavors));
	kr = thread_get_exception_ports(self, EXC_MASK_ARITHMETIC, masks, &nmasks,
	    handlers, behaviors, flavors);
	emit("c195.thread4.getexc kr=%d n=%d mask_eq=%d beh_default=%d flavor_arm=%d",
	    kr, nmasks, nmasks > 0 && masks[0] == EXC_MASK_ARITHMETIC,
	    nmasks > 0 &&
	    (behaviors[0] & ~MACH_EXCEPTION_CODES) == EXCEPTION_DEFAULT,
	    nmasks > 0 && flavors[0] == ARM_THREAD_STATE64);
	nmasks = 0;
	kr = thread_swap_exception_ports(self, EXC_MASK_ARITHMETIC,
	    MACH_PORT_NULL, EXCEPTION_DEFAULT, ARM_THREAD_STATE64, masks, &nmasks,
	    handlers, behaviors, flavors);
	emit("c195.thread4.swapexc kr=%d n=%d", kr, nmasks);
	mach_port_mod_refs(mach_task_self(), excport, MACH_PORT_RIGHT_RECEIVE, -1);
	mach_port_deallocate(mach_task_self(), self);
}

static void
case_vm3(void)
{
	mach_vm_address_t addr = 0, addr2 = 0, src = 0, dst = 0;
	mach_vm_size_t size = 0, gotsz = 0;
	mach_port_t obj = MACH_PORT_NULL;
	vm_region_basic_info_data_64_t info;
	mach_msg_type_number_t info_cnt;
	kern_return_t kr;
	int p[2], st, modes[3], mi;
	pid_t pid;
	char rbuf[64];

	modes[0] = VM_INHERIT_NONE;
	modes[1] = VM_INHERIT_COPY;
	modes[2] = VM_INHERIT_SHARE;
	kr = mach_vm_allocate(mach_task_self(), &addr, 3 * 4096,
	    VM_FLAGS_ANYWHERE);
	emit("c195.vm3.alloc kr=%d addr_ne0=%d", kr, addr != 0);
	addr2 = addr;
	kr = mach_vm_allocate(mach_task_self(), &addr2, 4096, VM_FLAGS_FIXED);
	emit("c195.vm3.fixed_busy kr=%d", kr);
	addr2 = addr;
	memset((void *)addr, 0x55, 4096);
	kr = mach_vm_allocate(mach_task_self(), &addr2, 4096,
	    VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE);
	emit("c195.vm3.overwrite kr=%d same=%d zeroed=%d", kr, addr2 == addr,
	    ((char *)addr)[0] == 0);
	addr2 = addr;
	size = 0;
	info_cnt = VM_REGION_BASIC_INFO_COUNT_64;
	kr = mach_vm_region(mach_task_self(), &addr2, &size,
	    VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &info_cnt, &obj);
	emit("c195.vm3.region kr=%d size_ge_page=%d prot_rw=%d", kr,
	    size >= 4096, (info.protection & VM_PROT_READ) != 0 &&
	    (info.protection & VM_PROT_WRITE) != 0);
	if (obj != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), obj);
	}
	kr = mach_vm_protect(mach_task_self(), addr, 4096, FALSE, VM_PROT_READ);
	emit("c195.vm3.protect_ro kr=%d", kr);
	kr = mach_vm_protect(mach_task_self(), addr, 4096, TRUE, VM_PROT_READ);
	emit("c195.vm3.set_max_ro kr=%d", kr);
	kr = mach_vm_protect(mach_task_self(), addr, 4096, FALSE,
	    VM_PROT_READ | VM_PROT_WRITE);
	emit("c195.vm3.protect_rw_over_max kr=%d", kr);
	kr = mach_vm_protect(mach_task_self(), addr, 4096, TRUE,
	    VM_PROT_READ | VM_PROT_WRITE);
	kr = mach_vm_protect(mach_task_self(), addr, 4096, FALSE,
	    VM_PROT_READ | VM_PROT_WRITE);
	emit("c195.vm3.restore_max kr=%d", kr);

	kr = mach_vm_allocate(mach_task_self(), &src, 8192, VM_FLAGS_ANYWHERE);
	kr = mach_vm_allocate(mach_task_self(), &dst, 8192, VM_FLAGS_ANYWHERE);
	strcpy((char *)src, "copy-src");
	kr = mach_vm_copy(mach_task_self(), src, 8192, dst);
	emit("c195.vm3.copy kr=%d equal=%d", kr,
	    strcmp((char *)dst, "copy-src") == 0);
	((char *)dst)[0] = 'X';
	emit("c195.vm3.copy_indep src_unchanged=%d",
	    strcmp((char *)src, "copy-src") == 0);
	kr = mach_vm_deallocate(mach_task_self(), dst, 8192);
	kr = mach_vm_read_overwrite(mach_task_self(), dst, 8,
	    (mach_vm_address_t)(uintptr_t)rbuf, &gotsz);
	emit("c195.vm3.read_gone kr=%d", kr);

	for (mi = 0; mi < 3; mi++) {
		mach_vm_address_t ma = 0;
		char *mp;
		int seen = 0, ckr = -1;

		kr = mach_vm_allocate(mach_task_self(), &ma, 4096,
		    VM_FLAGS_ANYWHERE);
		mp = (char *)ma;
		strcpy(mp, "orig");
		kr = mach_vm_inherit(mach_task_self(), ma, 4096,
		    (vm_inherit_t)modes[mi]);
		pipe(p);
		pid = fork();
		if (pid == 0) {
			mach_vm_address_t ca = ma;
			mach_vm_size_t cs = 0;
			mach_port_t co = MACH_PORT_NULL;
			vm_region_basic_info_data_64_t ci;
			mach_msg_type_number_t ci_cnt =
			    VM_REGION_BASIC_INFO_COUNT_64;

			close(p[0]);
			ckr = mach_vm_region(mach_task_self(), &ca, &cs,
			    VM_REGION_BASIC_INFO_64, (vm_region_info_t)&ci,
			    &ci_cnt, &co);
			seen = ckr == KERN_SUCCESS &&
			    strcmp((char *)ma, "orig") == 0;
			if (ckr == KERN_SUCCESS) {
				strcpy((char *)ma, "kid");
			}
			write(p[1], &seen, sizeof(seen));
			write(p[1], &ckr, sizeof(ckr));
			_exit(0);
		}
		close(p[1]);
		read(p[0], &seen, sizeof(seen));
		read(p[0], &ckr, sizeof(ckr));
		close(p[0]);
		waitpid(pid, &st, 0);
		emit("c195.vm3.inherit m=%d seen=%d kr=%d parent_kid=%d",
		    modes[mi], seen, ckr, strcmp(mp, "kid") == 0);
	}
}

static kern_return_t
c195_send_port(mach_port_t dest, mach_port_t name, mach_msg_type_name_t disp)
{
	char buf[256];
	mach_msg_header_t *mh = (mach_msg_header_t *)buf;
	mach_msg_body_t *body;
	mach_msg_port_descriptor_t *pd;

	memset(buf, 0, sizeof(buf));
	mh->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0) |
	    MACH_MSGH_BITS_COMPLEX;
	mh->msgh_size = sizeof(*mh) + sizeof(*body) + sizeof(*pd);
	mh->msgh_remote_port = dest;
	mh->msgh_local_port = MACH_PORT_NULL;
	mh->msgh_id = 300;
	body = (mach_msg_body_t *)(mh + 1);
	body->msgh_descriptor_count = 1;
	pd = (mach_msg_port_descriptor_t *)(body + 1);
	pd->name = name;
	pd->disposition = disp;
	pd->type = MACH_MSG_PORT_DESCRIPTOR;
	return mach_msg(mh, MACH_SEND_MSG, mh->msgh_size, 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
}

static kern_return_t
c195_recv_port(mach_port_t from, mach_port_t *name,
    mach_msg_type_name_t *disp)
{
	char buf[256];
	mach_msg_header_t *mh = (mach_msg_header_t *)buf;
	mach_msg_body_t *body;
	mach_msg_port_descriptor_t *pd;
	kern_return_t kr;

	memset(buf, 0, sizeof(buf));
	kr = mach_msg(mh, MACH_RCV_MSG, 0, sizeof(buf), from,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	if (kr == MACH_MSG_SUCCESS) {
		body = (mach_msg_body_t *)(mh + 1);
		pd = (mach_msg_port_descriptor_t *)(body + 1);
		*name = pd->name;
		*disp = pd->disposition;
	}
	return kr;
}

static void
case_port3(void)
{
	mach_port_t rp = MACH_PORT_NULL, qp = MACH_PORT_NULL;
	mach_port_t set = MACH_PORT_NULL, dp = MACH_PORT_NULL;
	mach_port_t so = MACH_PORT_NULL, got = MACH_PORT_NULL;
	mach_port_urefs_t refs = 0;
	mach_port_type_t type = 0;
	mach_port_name_array_t members = NULL;
	mach_msg_type_number_t nmembers = 0;
	mach_msg_type_name_t gottype = 0, rdisp = 0;
	mach_msg_header_t mh;
	char rbuf[256];
	kern_return_t kr;

	memset(&mh, 0, sizeof(mh));
	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &qp);
	kr = mach_port_insert_right(mach_task_self(), qp, qp,
	    MACH_MSG_TYPE_MAKE_SEND);
	kr = mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND,
	    &refs);
	emit("c195.port3.send_refs0 kr=%d n=%d", kr, refs);
	kr = c195_send_port(qp, rp, MACH_MSG_TYPE_MAKE_SEND);
	mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("c195.port3.make_send kr=%d refs=%d", kr, refs);
	kr = c195_recv_port(qp, &got, &rdisp);
	mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("c195.port3.recv_make_send kr=%d refs=%d name_eq=%d disp_send=%d",
	    kr, refs, got == rp, rdisp == MACH_MSG_TYPE_PORT_SEND);
	kr = c195_send_port(qp, rp, MACH_MSG_TYPE_MOVE_SEND);
	mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("c195.port3.move_send kr=%d refs=%d", kr, refs);
	kr = c195_recv_port(qp, &got, &rdisp);
	mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("c195.port3.recv_move_send kr=%d refs=%d", kr, refs);
	kr = c195_send_port(qp, rp, MACH_MSG_TYPE_COPY_SEND);
	mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("c195.port3.copy_send kr=%d refs=%d", kr, refs);
	kr = c195_recv_port(qp, &got, &rdisp);
	mach_port_get_refs(mach_task_self(), rp, MACH_PORT_RIGHT_SEND, &refs);
	emit("c195.port3.recv_copy_send kr=%d refs=%d", kr, refs);

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET,
	    &set);
	emit("c195.port3.set_alloc kr=%d", kr);
	kr = mach_port_move_member(mach_task_self(), rp, set);
	emit("c195.port3.set_move kr=%d", kr);
	kr = mach_port_get_set_status(mach_task_self(), set, &members,
	    &nmembers);
	emit("c195.port3.set_status kr=%d n=%d member_eq=%d", kr, nmembers,
	    nmembers == 1 && members[0] == rp);
	mh.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	mh.msgh_size = sizeof(mh);
	mh.msgh_remote_port = rp;
	mh.msgh_local_port = MACH_PORT_NULL;
	mh.msgh_id = 400;
	kr = mach_msg(&mh, MACH_SEND_MSG, mh.msgh_size, 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c195.port3.set_send kr=%d", kr);
	memset(rbuf, 0, sizeof(rbuf));
	kr = mach_msg((mach_msg_header_t *)rbuf, MACH_RCV_MSG, 0, sizeof(rbuf),
	    set, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c195.port3.set_recv kr=%d id=%d", kr,
	    ((mach_msg_header_t *)rbuf)->msgh_id);

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &dp);
	kr = mach_port_insert_right(mach_task_self(), dp, dp,
	    MACH_MSG_TYPE_MAKE_SEND);
	kr = mach_port_mod_refs(mach_task_self(), dp, MACH_PORT_RIGHT_RECEIVE,
	    -1);
	mach_port_type(mach_task_self(), dp, &type);
	emit("c195.port3.dead type_dead=%d", (type & MACH_PORT_TYPE_DEAD_NAME)
	    != 0);
	memset(&mh, 0, sizeof(mh));
	mh.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	mh.msgh_size = sizeof(mh);
	mh.msgh_remote_port = dp;
	mh.msgh_local_port = MACH_PORT_NULL;
	mh.msgh_id = 401;
	kr = mach_msg(&mh, MACH_SEND_MSG, mh.msgh_size, 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c195.port3.dead_send kr=%d", kr);
	kr = mach_port_mod_refs(mach_task_self(), dp, MACH_PORT_RIGHT_DEAD_NAME,
	    -1);
	emit("c195.port3.dead_dealloc kr=%d", kr);

	kr = mach_port_extract_right(mach_task_self(), rp,
	    MACH_MSG_TYPE_MAKE_SEND_ONCE, &so, &gottype);
	emit("c195.port3.extract_so kr=%d type_so=%d", kr,
	    gottype == MACH_MSG_TYPE_PORT_SEND_ONCE);
	mach_port_deallocate(mach_task_self(), so);
}

static void
case_fd4(void)
{
	struct flock fl;
	struct stat s1, s2;
	struct statfs sf;
	int fd, fd2, r, p[2], wst;
	pid_t pid;
	char longname[300];
	char rp[PATH_MAX];

	case_dir("fd4");
	write_file("a", "hello", 0644);
	fd = open("a", O_RDWR);
	fd2 = open("a", O_RDWR);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	errno = 0;
	r = fcntl(fd, F_SETLK, &fl);
	emit("c195.fd4.setlk r=%d errno=%d", r, errno);
	pipe(p);
	pid = fork();
	if (pid == 0) {
		struct flock cf;
		int cr, ct, cp;

		close(p[0]);
		memset(&cf, 0, sizeof(cf));
		cf.l_type = F_WRLCK;
		cf.l_whence = SEEK_SET;
		errno = 0;
		cr = fcntl(fd2, F_GETLK, &cf);
		ct = cf.l_type;
		cp = cr == 0 && cf.l_type == F_WRLCK && cf.l_pid == getppid();
		write(p[1], &cr, sizeof(cr));
		write(p[1], &ct, sizeof(ct));
		write(p[1], &cp, sizeof(cp));
		_exit(0);
	}
	close(p[1]);
	r = 0;
	{
		int ct = 0, cp = 0;

		read(p[0], &r, sizeof(r));
		read(p[0], &ct, sizeof(ct));
		read(p[0], &cp, sizeof(cp));
		emit("c195.fd4.getlk r=%d type_wr=%d pid_parent=%d", r,
		    ct == F_WRLCK, cp);
	}
	close(p[0]);
	waitpid(pid, &wst, 0);
	fl.l_type = F_UNLCK;
	fcntl(fd, F_SETLK, &fl);
	close(fd2);

	write_file("b", "x", 0644);
	fd = open("b", O_RDWR);
	fd2 = open("b", O_RDWR);
	r = flock(fd, LOCK_EX);
	pipe(p);
	pid = fork();
	if (pid == 0) {
		int cr, ce;

		close(p[0]);
		errno = 0;
		cr = flock(fd2, LOCK_EX | LOCK_NB);
		ce = errno;
		write(p[1], &cr, sizeof(cr));
		write(p[1], &ce, sizeof(ce));
		_exit(0);
	}
	close(p[1]);
	r = 0;
	{
		int ce = 0;

		read(p[0], &r, sizeof(r));
		read(p[0], &ce, sizeof(ce));
		emit("c195.fd4.flock_child r=%d errno=%d", r, ce);
	}
	close(p[0]);
	waitpid(pid, &wst, 0);
	flock(fd, LOCK_UN);

	fd = open("a", O_RDONLY);
	r = dup2(fd, fd);
	emit("c195.fd4.dup2_same r_eq=%d", r == fd);
	errno = 0;
	r = dup2(fd, 40);
	emit("c195.fd4.dup2_40 r=%d errno=%d", r, errno);
	errno = 0;
	r = dup2(fd, -1);
	emit("c195.fd4.dup2_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = dup2(999, 41);
	emit("c195.fd4.dup2_badfd r=%d errno=%d", r, errno);
	r = fcntl(fd, F_DUPFD_CLOEXEC, 41);
	emit("c195.fd4.dupfd_cloexec r=%d cloexec=%d", r,
	    r >= 0 && (fcntl(r, F_GETFD) & FD_CLOEXEC) != 0);
	close(40);
	close(41);
	close(fd);

	symlink("a", "ln");
	memset(&s1, 0, sizeof(s1));
	errno = 0;
	r = lstat("ln", &s1);
	emit("c195.fd4.lstat r=%d islnk=%d errno=%d", r, S_ISLNK(s1.st_mode),
	    errno);
	memset(&s1, 0, sizeof(s1));
	r = stat("ln", &s1);
	emit("c195.fd4.stat_follows r=%d isreg=%d", r, S_ISREG(s1.st_mode));
	memset(&s2, 0, sizeof(s2));
	r = fstatat(AT_FDCWD, "ln", &s2, AT_SYMLINK_NOFOLLOW);
	emit("c195.fd4.fstatat_nofollow r=%d islnk=%d", r,
	    S_ISLNK(s2.st_mode));
	memset(&sf, 0, sizeof(sf));
	r = statfs(".", &sf);
	emit("c195.fd4.statfs r=%d bsize_gt0=%d", r, sf.f_bsize > 0);
	fd = open("a", O_RDONLY);
	memset(&s1, 0, sizeof(s1));
	r = fstat(fd, &s1);
	emit("c195.fd4.fstat r=%d isreg=%d nlink1=%d", r, S_ISREG(s1.st_mode),
	    s1.st_nlink == 1);
	close(fd);

	errno = 0;
	fd = open("", O_RDONLY);
	emit("c195.fd4.empty r=%d errno=%d", fd, errno);
	errno = 0;
	fd = open("a/", O_RDONLY);
	emit("c195.fd4.trailing_slash r=%d errno=%d", fd, errno);
	memset(longname, 'x', 256);
	longname[256] = '\0';
	errno = 0;
	fd = open(longname, O_RDONLY);
	emit("c195.fd4.longname r=%d errno=%d", fd, errno);
	symlink("loop2", "loop1");
	symlink("loop1", "loop2");
	errno = 0;
	fd = open("loop1", O_RDONLY);
	emit("c195.fd4.loop r=%d errno=%d", fd, errno);
	errno = 0;
	fd = open("a", O_RDONLY | O_DIRECTORY);
	emit("c195.fd4.odirectory_file r=%d errno=%d", fd, errno);
	errno = 0;
	fd = open("ln", O_RDONLY | O_NOFOLLOW);
	emit("c195.fd4.nofollow_link r=%d errno=%d", fd, errno);
	fd = open("a", O_RDONLY | O_NOFOLLOW);
	emit("c195.fd4.nofollow_file fd_ge0=%d", fd >= 0);
	close(fd);
	errno = 0;
	r = access("nope", F_OK);
	emit("c195.fd4.access r=%d errno=%d", r, errno);
	errno = 0;
	rp[0] = '\0';
	r = realpath("nope", rp) == NULL;
	emit("c195.fd4.realpath failed=%d errno=%d", r, errno);
	fd = open("t", O_RDWR | O_CREAT, 0644);
	ftruncate(fd, 100);
	fstat(fd, &s1);
	emit("c195.fd4.truncate size=%lld", (long long)s1.st_size);
	close(fd);
}

static void
case_sock3(void)
{
	struct sockaddr_un su, got;
	socklen_t gl, optlen;
	int s[2], r, r2, type = 0, err = 0;
	struct timeval tv, gtv;
	struct linger li, gli;
	int l, a, c, nb, d, i;
	char cbuf[CMSG_SPACE(sizeof(int) * 4)];
	struct msghdr mh;
	struct iovec iov;
	int fds[4];
	char b;

	case_dir("sock3");
	r = socketpair(AF_UNIX, SOCK_STREAM, 0, s);
	emit("c195.sock3.pair r=%d", r);
	gl = sizeof(got);
	memset(&got, 0, sizeof(got));
	r = getsockname(s[0], (struct sockaddr *)&got, &gl);
	emit("c195.sock3.getsockname r=%d family_un=%d", r,
	    got.sun_family == AF_UNIX);
	gl = sizeof(got);
	memset(&got, 0, sizeof(got));
	r = getpeername(s[0], (struct sockaddr *)&got, &gl);
	emit("c195.sock3.getpeername r=%d family_un=%d", r,
	    got.sun_family == AF_UNIX);
	optlen = sizeof(type);
	r = getsockopt(s[0], SOL_SOCKET, SO_TYPE, &type, &optlen);
	emit("c195.sock3.so_type r=%d stream=%d", r, type == SOCK_STREAM);
	tv.tv_sec = 1;
	tv.tv_usec = 250000;
	r = setsockopt(s[0], SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	memset(&gtv, 0, sizeof(gtv));
	optlen = sizeof(gtv);
	r2 = getsockopt(s[0], SOL_SOCKET, SO_RCVTIMEO, &gtv, &optlen);
	emit("c195.sock3.rcvtimeo r=%d r2=%d sec1=%d usec=%d", r, r2,
	    gtv.tv_sec == 1, (int)gtv.tv_usec);
	li.l_onoff = 1;
	li.l_linger = 3;
	r = setsockopt(s[0], SOL_SOCKET, SO_LINGER, &li, sizeof(li));
	memset(&gli, 0, sizeof(gli));
	optlen = sizeof(gli);
	r2 = getsockopt(s[0], SOL_SOCKET, SO_LINGER, &gli, &optlen);
	emit("c195.sock3.linger r=%d r2=%d on=%d linger=%d", r, r2,
	    gli.l_onoff, (int)gli.l_linger);
	optlen = sizeof(type);
	errno = 0;
	r = getsockopt(s[0], 12345, SO_TYPE, &type, &optlen);
	emit("c195.sock3.badlevel r=%d errno=%d", r, errno);

	d = socket(AF_UNIX, SOCK_DGRAM, 0);
	gl = sizeof(got);
	memset(&got, 0, sizeof(got));
	errno = 0;
	r = getpeername(d, (struct sockaddr *)&got, &gl);
	emit("c195.sock3.peer_unconn r=%d errno=%d", r, errno);
	errno = 0;
	shutdown(d, SHUT_WR);
	emit("c195.sock3.shutdown_unconn errno=%d", errno);
	close(d);

	memset(&su, 0, sizeof(su));
	su.sun_family = AF_UNIX;
	strcpy(su.sun_path, "listener");
	unlink("listener");
	l = socket(AF_UNIX, SOCK_STREAM, 0);
	r = bind(l, (struct sockaddr *)&su, sizeof(su));
	r2 = listen(l, 1);
	emit("c195.sock3.listen r=%d r2=%d", r, r2);
	memset(&su, 0, sizeof(su));
	su.sun_family = AF_UNIX;
	strcpy(su.sun_path, "refused");
	unlink("refused");
	nb = socket(AF_UNIX, SOCK_STREAM, 0);
	r = bind(nb, (struct sockaddr *)&su, sizeof(su));
	c = socket(AF_UNIX, SOCK_STREAM, 0);
	errno = 0;
	r = connect(c, (struct sockaddr *)&su, sizeof(su));
	emit("c195.sock3.connect_refused r=%d errno=%d", r, errno);
	err = 0;
	optlen = sizeof(err);
	r2 = getsockopt(c, SOL_SOCKET, SO_ERROR, &err, &optlen);
	emit("c195.sock3.so_error r=%d err=%d", r2, err);
	err = 99;
	optlen = sizeof(err);
	getsockopt(c, SOL_SOCKET, SO_ERROR, &err, &optlen);
	emit("c195.sock3.so_error_cleared err=%d", err);
	close(c);
	close(nb);

	fcntl(l, F_SETFL, O_NONBLOCK);
	errno = 0;
	a = accept(l, NULL, NULL);
	emit("c195.sock3.accept_nb a=%d errno=%d", a, errno);
	memset(&su, 0, sizeof(su));
	su.sun_family = AF_UNIX;
	strcpy(su.sun_path, "listener");
	c = socket(AF_UNIX, SOCK_STREAM, 0);
	r = connect(c, (struct sockaddr *)&su, sizeof(su));
	a = accept(l, NULL, NULL);
	emit("c195.sock3.accept r_connect=%d a_ge0=%d", r, a >= 0);
	close(a);
	close(c);
	close(l);

	write_file("a", "x", 0644);
	for (i = 0; i < 4; i++) {
		fds[i] = open("a", O_RDONLY);
	}
	memset(&mh, 0, sizeof(mh));
	iov.iov_base = &b;
	iov.iov_len = 1;
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = cbuf;
	mh.msg_controllen = CMSG_SPACE(sizeof(int) * 4);
	{
		struct cmsghdr *cm = CMSG_FIRSTHDR(&mh);

		cm->cmsg_level = SOL_SOCKET;
		cm->cmsg_type = SCM_RIGHTS;
		cm->cmsg_len = CMSG_LEN(sizeof(int) * 4);
		memcpy(CMSG_DATA(cm), fds, sizeof(int) * 4);
	}
	r = sendmsg(s[0], &mh, 0);
	emit("c195.sock3.send_fds r=%d", r);
	memset(cbuf, 0, sizeof(cbuf));
	memset(&mh, 0, sizeof(mh));
	iov.iov_base = &b;
	iov.iov_len = 1;
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = cbuf;
	mh.msg_controllen = CMSG_SPACE(sizeof(int) * 2);
	if (r == 1) {
		r = recvmsg(s[1], &mh, 0);
	} else {
		r = -2;
	}
	{
		struct cmsghdr *cm = CMSG_FIRSTHDR(&mh);

		emit("c195.sock3.recv_fds r=%d ctrunc=%d cmsg_len=%d", r,
		    (mh.msg_flags & MSG_CTRUNC) != 0,
		    cm != NULL ? (int)cm->cmsg_len : -1);
	}
	signal(SIGPIPE, SIG_IGN);
	close(s[0]);
	errno = 0;
	r = send(s[1], "x", 1, 0);
	emit("c195.sock3.epipe r=%d errno=%d", r, errno);
	close(s[1]);
}

static void
case_kq4(void)
{
	int kq, fd, r, r2, p[2], wst;
	struct kevent kev, out;
	struct timespec ts, z;
	pid_t pid;

	case_dir("kq4");
	kq = kqueue();
	emit("c195.kq4.kqueue kq_ge0=%d", kq >= 0);
	EV_SET(&kev, 1, EVFILT_TIMER, EV_ADD | EV_ONESHOT, NOTE_USECONDS,
	    20000, NULL);
	ts.tv_sec = 2;
	ts.tv_nsec = 0;
	memset(&out, 0, sizeof(out));
	r = kevent(kq, &kev, 1, &out, 1, &ts);
	emit("c195.kq4.timer r=%d filter_timer=%d data_gt0=%d", r,
	    out.filter == EVFILT_TIMER, out.data > 0);
	EV_SET(&kev, 2, EVFILT_TIMER, EV_ADD, 0, 500, NULL);
	z.tv_sec = 0;
	z.tv_nsec = 0;
	r = kevent(kq, &kev, 1, &out, 1, &z);
	emit("c195.kq4.timer_now r=%d", r);
	EV_SET(&kev, 2, EVFILT_TIMER, EV_DELETE, 0, 0, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	emit("c195.kq4.timer_del r=%d", r);

	write_file("v", "abc", 0644);
	fd = open("v", O_RDWR);
	EV_SET(&kev, fd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
	    NOTE_EXTEND | NOTE_WRITE | NOTE_DELETE, 0, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	emit("c195.kq4.vnode_add r=%d", r);
	write(fd, "def", 3);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &z);
	emit("c195.kq4.vnode_write r=%d extend=%d write=%d", r,
	    (out.fflags & NOTE_EXTEND) != 0, (out.fflags & NOTE_WRITE) != 0);
	unlink("v");
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &z);
	emit("c195.kq4.vnode_delete r=%d delete=%d", r,
	    (out.fflags & NOTE_DELETE) != 0);
	close(fd);

	pipe(p);
	pid = fork();
	if (pid == 0) {
		char c;

		close(p[1]);
		read(p[0], &c, 1);
		_exit(3);
	}
	close(p[0]);
	EV_SET(&kev, pid, EVFILT_PROC, EV_ADD | EV_ONESHOT, NOTE_EXIT, 0, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	write(p[1], "x", 1);
	close(p[1]);
	ts.tv_sec = 2;
	ts.tv_nsec = 0;
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c195.kq4.proc r=%d exit=%d data=%ld", r,
	    (out.fflags & NOTE_EXIT) != 0, (long)out.data);
	waitpid(pid, &wst, 0);

	pipe(p);
	EV_SET(&kev, p[0], EVFILT_READ, EV_ADD | EV_ONESHOT, 0, 0, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	write(p[1], "x", 1);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &z);
	r2 = kevent(kq, NULL, 0, &out, 1, &z);
	emit("c195.kq4.oneshot r=%d r2=%d", r, r2);
	close(p[0]);
	close(p[1]);
	close(kq);
}

static void
case_clock4(void)
{
	mach_timebase_info_data_t tb;
	uint64_t t1, t2, deadline;
	struct timespec a, b, res, bad;
	struct timeval tv;
	int r;

	memset(&tb, 0, sizeof(tb));
	(void)mach_timebase_info(&tb);
	emit("c195.clock4.timebase numer_gt0=%d denom_gt0=%d", tb.numer > 0,
	    tb.denom > 0);
	t1 = mach_absolute_time();
	t2 = mach_absolute_time();
	emit("c195.clock4.mono t2_ge_t1=%d", t2 >= t1);
	r = clock_getres(CLOCK_REALTIME, &res);
	emit("c195.clock4.getres r=%d res_gt0=%d", r,
	    res.tv_sec > 0 || res.tv_nsec > 0);
	r = clock_gettime(CLOCK_MONOTONIC, &a);
	r = clock_gettime(CLOCK_MONOTONIC, &b);
	emit("c195.clock4.mono_ts r=%d nondecreasing=%d", r,
	    b.tv_sec > a.tv_sec ||
	    (b.tv_sec == a.tv_sec && b.tv_nsec >= a.tv_nsec));
	r = clock_gettime(CLOCK_UPTIME_RAW, &a);
	emit("c195.clock4.uptime_raw r=%d sec_ge0=%d", r, a.tv_sec >= 0);
	deadline = mach_absolute_time() +
	    (10000000ULL * tb.denom) / tb.numer;
	(void)mach_wait_until(deadline);
	emit("c195.clock4.wait_until reached=%d",
	    mach_absolute_time() >= deadline);
	bad.tv_sec = 0;
	bad.tv_nsec = -1;
	errno = 0;
	r = nanosleep(&bad, NULL);
	emit("c195.clock4.nanosleep_bad r=%d errno=%d", r, errno);
	gettimeofday(&tv, NULL);
	emit("c195.clock4.gtod sec_gt0=%d", tv.tv_sec > 0);
}

static void
case_shm2(void)
{
	char name[64];
	int fd, fd2, ro, p[2], wst, seen;
	char *m, *pm;
	pid_t pid;
	struct stat s1, s2;
	void *bad;

	case_dir("shm2");
	snprintf(name, sizeof(name), "/C195shm.%d", getpid());
	shm_unlink(name);
	fd = shm_open(name, O_CREAT | O_EXCL | O_RDWR, 0600);
	emit("c195.shm2.create fd_ge0=%d", fd >= 0);
	fd2 = shm_open(name, O_RDWR, 0);
	fstat(fd, &s1);
	fstat(fd2, &s2);
	emit("c195.shm2.same ino_eq=%d dev_eq=%d", s1.st_ino == s2.st_ino,
	    s1.st_dev == s2.st_dev);
	close(fd2);
	ftruncate(fd, 8192);
	m = mmap(NULL, 8192, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	emit("c195.shm2.mmap ok=%d", m != MAP_FAILED);
	strcpy(m, "abc");
	pipe(p);
	pid = fork();
	if (pid == 0) {
		int s = strcmp(m, "abc") == 0;

		m[0] = 'X';
		write(p[1], &s, sizeof(s));
		_exit(0);
	}
	close(p[1]);
	seen = 0;
	read(p[0], &seen, sizeof(seen));
	close(p[0]);
	waitpid(pid, &wst, 0);
	emit("c195.shm2.shared child_saw=%d parent_saw=%d", seen,
	    m[0] == 'X');

	ro = open("pf", O_RDWR | O_CREAT, 0644);
	ftruncate(ro, 8192);
	pm = mmap(NULL, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE, ro, 0);
	strcpy(pm, "priv");
	pipe(p);
	pid = fork();
	if (pid == 0) {
		int s = strcmp(pm, "priv") == 0;

		pm[0] = 'Z';
		write(p[1], &s, sizeof(s));
		_exit(0);
	}
	close(p[1]);
	seen = 0;
	read(p[0], &seen, sizeof(seen));
	close(p[0]);
	waitpid(pid, &wst, 0);
	emit("c195.shm2.private child_saw=%d parent_unchanged=%d", seen,
	    pm[0] == 'p');

	shm_unlink(name);
	errno = 0;
	fd2 = shm_open(name, O_RDWR, 0);
	emit("c195.shm2.unlinked fd=%d errno=%d", fd2, errno);

	snprintf(name, sizeof(name), "/C195shm2.%d", getpid());
	shm_unlink(name);
	fd = shm_open(name, O_CREAT | O_RDWR, 0600);
	ftruncate(fd, 4096);
	ro = shm_open(name, O_RDONLY, 0);
	errno = 0;
	bad = mmap(NULL, 4096, PROT_WRITE, MAP_SHARED, ro, 0);
	emit("c195.shm2.ro_write failed=%d errno=%d", bad == MAP_FAILED,
	    errno);
	errno = 0;
	bad = mmap(NULL, 0, PROT_READ, MAP_SHARED, fd, 0);
	emit("c195.shm2.len0 failed=%d errno=%d", bad == MAP_FAILED, errno);
	m = mmap(NULL, 8192, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	emit("c195.shm2.map2 ok=%d", m != MAP_FAILED);
	ftruncate(fd, 4096);
	pipe(p);
	pid = fork();
	if (pid == 0) {
		volatile char c = m[4096];

		(void)c;
		_exit(0);
	}
	close(p[0]);
	close(p[1]);
	waitpid(pid, &wst, 0);
	emit("c195.shm2.trunc_sigbus signaled=%d sigbus=%d", WIFSIGNALED(wst),
	    WIFSIGNALED(wst) && WTERMSIG(wst) == SIGBUS);
	shm_unlink(name);
}

static void
case_procctl(void)
{
	pid_t pid;
	int st, r;
	char *envp[] = { NULL };

	case_dir("procctl");
	fflush(g_out);
	pid = fork();
	if (pid == 0) {
		_exit(7);
	}
	if (pid > 0) {
		r = waitpid(pid, &st, 0) == pid;
		emit("c197.procctl.fork ok=%d exit=%d", r,
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	}
	fflush(g_out);
	pid = vfork();
	if (pid == 0) {
		execl("/usr/bin/true", "true", (char *)NULL);
		_exit(9);
	}
	if (pid > 0) {
		r = waitpid(pid, &st, 0) == pid;
		emit("c197.procctl.vfork ok=%d exit=%d", r,
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	}
	write_file("plain", "x", 0644);
	write_file("noexec", "x", 0644);
	write_file("textexec", "not a binary\n", 0755);
	errno = 0;
	r = execve("missing", (char *[]){ "missing", NULL }, envp);
	emit("c197.procctl.exec.enoent r=%d errno=%d", r, errno);
	errno = 0;
	r = execve("noexec", (char *[]){ "noexec", NULL }, envp);
	emit("c197.procctl.exec.eacces r=%d errno=%d", r, errno);
	errno = 0;
	r = execve("textexec", (char *[]){ "textexec", NULL }, envp);
	emit("c197.procctl.exec.enoexec r=%d errno=%d", r, errno);
	errno = 0;
	r = execve("plain/x", (char *[]){ "x", NULL }, envp);
	emit("c197.procctl.exec.enotdir r=%d errno=%d", r, errno);
	errno = 0;
	r = execve("/usr/bin/true", (char *[]){ (char *)1, NULL }, envp);
	emit("c197.procctl.exec.badargv r=%d errno=%d", r, errno);
	errno = 0;
	r = execve("/usr/bin/true", (char *[]){ "true", NULL },
	    (char *[]){ (char *)1, NULL });
	emit("c197.procctl.exec.badenvp r=%d errno=%d", r, errno);
}

static void
case_spawnx(void)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	char exe[PATH_MAX], *argv[5], num[16];
	uint32_t sz = sizeof(exe);
	int r, exitcode, fd;

	case_dir("spawnx");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("c197.spawnx.noexe");
		return;
	}
	argv[0] = exe;
	argv[1] = (char *)"--child-ok";
	argv[2] = NULL;
	mkdir("sub2", 0700);
	write_file("sub2/marker", "x", 0644);

	posix_spawn_file_actions_init(&fa);
	errno = 0;
	r = posix_spawn_file_actions_addchdir_np(&fa, "sub2");
	emit("c197.spawnx.chdir r=%d errno=%d", r, errno);
	argv[1] = (char *)"--child-cwd";
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c197.spawnx.chdir_spawn r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	errno = 0;
	r = posix_spawn_file_actions_addchdir_np(&fa, "nodir");
	emit("c197.spawnx.chdir_missing r=%d errno=%d", r, errno);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c197.spawnx.chdir_missing_spawn r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);

	write_file("f1", "x", 0644);
	fd = open("f1", O_RDONLY | O_CLOEXEC);
	snprintf(num, sizeof(num), "%d", fd);
	posix_spawn_file_actions_init(&fa);
	errno = 0;
	r = posix_spawn_file_actions_addinherit_np(&fa, fd);
	emit("c197.spawnx.inherit r=%d errno=%d", r, errno);
	argv[1] = (char *)"--child-fd";
	argv[2] = num;
	argv[3] = (char *)"-1";
	argv[4] = NULL;
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c197.spawnx.inherit_spawn r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_CLOEXEC_DEFAULT);
	r = spawn_wait(exe, &fa, &at, argv, &exitcode);
	emit("c197.spawnx.cloexec_default r=%d exit=%d", r, exitcode);
	posix_spawnattr_destroy(&at);
	posix_spawn_file_actions_destroy(&fa);
	close(fd);
}

static void
case_openflags(void)
{
	int fd, fd2, p[2], r, fl, st;
	pid_t pid;
	struct flock flk;
	char buf[8];
	struct stat sb;

	case_dir("openflags");
	fd = open("f", O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	fl = fcntl(fd, F_GETFD);
	emit("c197.openflags.cloexec fd_ge0=%d cloexec=%d", fd >= 0,
	    (fl & FD_CLOEXEC) != 0);
	write(fd, "abc", 3);
	close(fd);

	errno = 0;
	fd = open("f", O_RDWR | O_EXCL);
	emit("c197.openflags.excl_nocreate r=%d errno=%d", fd, errno);
	if (fd >= 0) {
		close(fd);
	}
	errno = 0;
	fd = open("f", O_RDWR | O_CREAT | O_EXCL, 0644);
	emit("c197.openflags.excl_create r=%d errno=%d", fd, errno);
	if (fd >= 0) {
		close(fd);
	}
	errno = 0;
	fd = open("f", O_RDONLY | O_DIRECTORY);
	emit("c197.openflags.directory_file r=%d errno=%d", fd, errno);
	if (fd >= 0) {
		close(fd);
	}

	write_file("tr", "hello", 0644);
	fd = open("tr", O_RDONLY | O_TRUNC);
	memset(&sb, 0, sizeof(sb));
	if (fd >= 0) {
		fstat(fd, &sb);
		close(fd);
	}
	emit("c197.openflags.trunc_rdonly fd_ge0=%d size=%lld", fd >= 0,
	    (long long)sb.st_size);

	fd = open("app", O_RDWR | O_CREAT | O_TRUNC, 0644);
	write(fd, "ab", 2);
	lseek(fd, 0, SEEK_SET);
	fd2 = open("app", O_WRONLY | O_APPEND);
	write(fd2, "cd", 2);
	lseek(fd2, 0, SEEK_SET);
	write(fd2, "e", 1);
	close(fd2);
	close(fd);
	emit("c197.openflags.append eq=%d", file_eq("app", "abcde"));

	fd = open("sync", O_RDWR | O_CREAT | O_SYNC, 0644);
	fl = fcntl(fd, F_GETFL);
	emit("c197.openflags.sync_getfl sync=%d", (fl & O_SYNC) != 0);
	close(fd);

	pipe(p);
	fcntl(p[0], F_SETFL, O_NONBLOCK);
	errno = 0;
	r = read(p[0], buf, 1);
	emit("c197.openflags.nb_read r=%d errno=%d", r, errno);
	close(p[0]);
	close(p[1]);

	fd = open("lk", O_RDWR | O_CREAT | O_EXLOCK, 0644);
	errno = 0;
	fd2 = open("lk", O_RDWR | O_EXLOCK | O_NONBLOCK);
	emit("c197.openflags.exlock_conflict r=%d errno=%d", fd2, errno);
	if (fd2 >= 0) {
		close(fd2);
	}
	close(fd);
	errno = 0;
	fd2 = open("lk", O_RDWR | O_EXLOCK | O_NONBLOCK);
	emit("c197.openflags.exlock_after r=%d errno=%d", fd2, errno);
	if (fd2 >= 0) {
		close(fd2);
	}

	fd = open("lock", O_RDWR | O_CREAT, 0644);
	pipe(p);
	fflush(g_out);
	pid = fork();
	if (pid == 0) {
		struct flock cfl;

		close(p[0]);
		memset(&cfl, 0, sizeof(cfl));
		cfl.l_type = F_WRLCK;
		cfl.l_whence = SEEK_SET;
		cfl.l_len = 1;
		fcntl(fd, F_SETLK, &cfl);
		write(p[1], "x", 1);
		pause();
		_exit(0);
	}
	close(p[1]);
	read(p[0], buf, 1);
	memset(&flk, 0, sizeof(flk));
	flk.l_type = F_WRLCK;
	flk.l_whence = SEEK_SET;
	flk.l_len = 1;
	errno = 0;
	r = fcntl(fd, F_SETLK, &flk);
	emit("c197.openflags.fcntl_conflict r=%d errno=%d", r, errno);
	memset(&flk, 0, sizeof(flk));
	flk.l_type = F_WRLCK;
	flk.l_whence = SEEK_SET;
	flk.l_len = 1;
	errno = 0;
	r = fcntl(fd, F_GETLK, &flk);
	emit("c197.openflags.fcntl_getlk r=%d type_wr=%d pid_eq=%d errno=%d",
	    r, flk.l_type == F_WRLCK, flk.l_pid == pid, errno);
	kill(pid, SIGKILL);
	waitpid(pid, &st, 0);
	close(p[0]);
	errno = 0;
	r = lockf(fd, F_TLOCK, 0);
	emit("c197.openflags.lockf_released r=%d errno=%d", r, errno);
	close(fd);
}

static void
case_sendfile2(void)
{
	int fd, sp[2], r, n;
	off_t off, len;
	char buf[16];

	case_dir("sendfile2");
	fd = open("src", O_RDWR | O_CREAT | O_TRUNC, 0644);
	write(fd, "0123456789", 10);
	socketpair(AF_UNIX, SOCK_STREAM, 0, sp);
	off = 0;
	len = 4;
	errno = 0;
	r = sendfile(fd, sp[0], off, &len, NULL, 0);
	n = read(sp[1], buf, sizeof(buf));
	emit("c197.sendfile.basic r=%d sent=%lld read=%d eq=%d errno=%d", r,
	    (long long)len, n, n == 4 && memcmp(buf, "0123", 4) == 0, errno);
	off = 2;
	len = 3;
	errno = 0;
	r = sendfile(fd, sp[0], off, &len, NULL, 0);
	n = read(sp[1], buf, sizeof(buf));
	emit("c197.sendfile.offset r=%d sent=%lld read=%d eq=%d errno=%d", r,
	    (long long)len, n, n == 3 && memcmp(buf, "234", 3) == 0, errno);
	off = 0;
	len = 0;
	errno = 0;
	r = sendfile(fd, sp[0], off, &len, NULL, 0);
	emit("c197.sendfile.zero r=%d sent=%lld errno=%d", r, (long long)len,
	    errno);
	off = -1;
	len = 1;
	errno = 0;
	r = sendfile(fd, sp[0], off, &len, NULL, 0);
	emit("c197.sendfile.negoff r=%d errno=%d", r, errno);
	off = 0;
	len = 1;
	errno = 0;
	r = sendfile(fd, fd, off, &len, NULL, 0);
	emit("c197.sendfile.notsock r=%d errno=%d", r, errno);
	close(sp[0]);
	close(sp[1]);
	close(fd);
}

static void
case_copyfile2(void)
{
	copyfile_state_t st;
	uint64_t copied = 0;
	struct stat sb;
	int fd, out, r, sr, mode_eq = 0;

	case_dir("copyfile2");
	write_file("a", "hello", 0640);
	errno = 0;
	r = copyfile("a", "b", NULL, COPYFILE_DATA);
	emit("c197.copyfile.data r=%d eq=%d errno=%d", r, file_eq("b", "hello"),
	    errno);
	errno = 0;
	r = copyfile("a", "b", NULL, COPYFILE_DATA | COPYFILE_EXCL);
	emit("c197.copyfile.excl r=%d errno=%d", r, errno);
	errno = 0;
	r = copyfile("missing", "c", NULL, COPYFILE_DATA);
	emit("c197.copyfile.missing r=%d errno=%d", r, errno);
	errno = 0;
	r = copyfile("a", "nodir/x", NULL, COPYFILE_DATA);
	emit("c197.copyfile.nodir r=%d errno=%d", r, errno);
	errno = 0;
	r = copyfile("a", "c", NULL, COPYFILE_ALL);
	if (stat("c", &sb) == 0) {
		mode_eq = (sb.st_mode & 0777) == 0640;
	}
	emit("c197.copyfile.all r=%d eq=%d mode_eq=%d errno=%d", r,
	    file_eq("c", "hello"), mode_eq, errno);
	fd = open("a", O_RDONLY);
	out = open("d", O_WRONLY | O_CREAT | O_TRUNC, 0644);
	errno = 0;
	r = fcopyfile(fd, out, NULL, COPYFILE_DATA);
	emit("c197.copyfile.fd r=%d eq=%d errno=%d", r, file_eq("d", "hello"),
	    errno);
	close(fd);
	close(out);
	st = copyfile_state_alloc();
	errno = 0;
	r = copyfile("a", "e", st, COPYFILE_DATA);
	sr = copyfile_state_get(st, COPYFILE_STATE_COPIED, &copied);
	emit("c197.copyfile.state r=%d get=%d copied=%lld errno=%d", r, sr,
	    (long long)copied, errno);
	copyfile_state_free(st);
}

static void
case_statfs2(void)
{
	struct statfs s, small[1];
	struct statfs *mnt = NULL;
	int n, r, fd, p[2];

	case_dir("statfs2");
	memset(&s, 0, sizeof(s));
	errno = 0;
	r = statfs(g_td, &s);
	emit("c197.statfs.dir r=%d bsize_pow2=%d iosize_gt0=%d type_ne0=%d errno=%d",
	    r, s.f_bsize > 0 && (s.f_bsize & (s.f_bsize - 1)) == 0,
	    s.f_iosize > 0, s.f_type != 0, errno);
	errno = 0;
	r = statfs("missing", &s);
	emit("c197.statfs.missing r=%d errno=%d", r, errno);
	write_file("f", "x", 0644);
	fd = open("f", O_RDONLY);
	memset(&s, 0, sizeof(s));
	errno = 0;
	r = fstatfs(fd, &s);
	emit("c197.statfs.fstat r=%d bsize_gt0=%d errno=%d", r, s.f_bsize > 0,
	    errno);
	pipe(p);
	memset(&s, 0, sizeof(s));
	errno = 0;
	r = fstatfs(p[0], &s);
	emit("c197.statfs.pipe r=%d errno=%d", r, errno);
	close(p[0]);
	close(p[1]);
	close(fd);
	errno = 0;
	n = getfsstat(NULL, 0, MNT_NOWAIT);
	emit("c197.statfs.count n_gt0=%d errno=%d", n > 0, errno);
	errno = 0;
	n = getmntinfo(&mnt, MNT_NOWAIT);
	emit("c197.statfs.mntinfo n_gt0=%d nonnull=%d errno=%d", n > 0,
	    mnt != NULL, errno);
	if (n > 0 && mnt != NULL) {
		emit("c197.statfs.mnt fsname_ne0=%d type_ne0=%d",
		    mnt[0].f_mntfromname[0] != 0, mnt[0].f_fstypename[0] != 0);
	}
	errno = 0;
	n = getfsstat(small, sizeof(small), MNT_NOWAIT);
	emit("c197.statfs.small n_ge1=%d errno=%d", n >= 1, errno);
}

static void
case_rand(void)
{
	unsigned char b[300];
	int r, i, ok = 1;

	case_dir("rand");
	memset(b, 0, sizeof(b));
	errno = 0;
	r = getentropy(b, 256);
	emit("c197.rand.entropy256 r=%d errno=%d", r, errno);
	errno = 0;
	r = getentropy(b, 257);
	emit("c197.rand.entropy257 r=%d errno=%d", r, errno);
	errno = 0;
	r = getentropy(NULL, 1);
	emit("c197.rand.entropy_null r=%d errno=%d", r, errno);
	errno = 0;
	r = getentropy(b, 0);
	emit("c197.rand.entropy0 r=%d errno=%d", r, errno);
	emit("c197.rand.uniform0 u=%u", arc4random_uniform(0));
	emit("c197.rand.uniform1 u=%u", arc4random_uniform(1));
	for (i = 0; i < 32; i++) {
		if (arc4random_uniform(7) >= 7) {
			ok = 0;
		}
	}
	emit("c197.rand.uniform7 in_range=%d", ok);
	arc4random_buf(b, sizeof(b));
	emit("c197.rand.buf done=1");
}

static void
case_sysctl2(void)
{
	int v = 0, r, mib[2];
	size_t len;
	char str[64];
	uint64_t m = 0;

	case_dir("sysctl2");
	len = sizeof(v);
	errno = 0;
	r = sysctlbyname("hw.pagesize", &v, &len, NULL, 0);
	emit("c197.sysctl.pagesize r=%d eq=%d len_eq=%d errno=%d", r,
	    v == getpagesize(), len == sizeof(v), errno);
	len = sizeof(v);
	errno = 0;
	r = sysctlbyname("hw.ncpu", &v, &len, NULL, 0);
	emit("c197.sysctl.ncpu r=%d ge1=%d errno=%d", r, v >= 1, errno);
	len = sizeof(v);
	r = sysctlbyname("hw.logicalcpu", &v, &len, NULL, 0);
	emit("c197.sysctl.logicalcpu r=%d ge1=%d", r, v >= 1);
	len = sizeof(m);
	r = sysctlbyname("hw.memsize", &m, &len, NULL, 0);
	emit("c197.sysctl.memsize r=%d gt0=%d", r, m > 0);
	len = sizeof(v);
	r = sysctlbyname("kern.maxproc", &v, &len, NULL, 0);
	emit("c197.sysctl.maxproc r=%d ge1=%d", r, v >= 1);
	len = sizeof(v);
	r = sysctlbyname("kern.maxfiles", &v, &len, NULL, 0);
	emit("c197.sysctl.maxfiles r=%d ge1=%d", r, v >= 1);
	len = sizeof(v);
	r = sysctlbyname("kern.argmax", &v, &len, NULL, 0);
	emit("c197.sysctl.argmax r=%d ge4096=%d", r, v >= 4096);
	len = sizeof(str);
	memset(str, 0, sizeof(str));
	errno = 0;
	r = sysctlbyname("kern.ostype", str, &len, NULL, 0);
	emit("c197.sysctl.ostype r=%d nonempty=%d errno=%d", r,
	    len > 0 && str[0] != 0, errno);
	len = sizeof(v);
	errno = 0;
	r = sysctlbyname("kern.nosuchname", &v, &len, NULL, 0);
	emit("c197.sysctl.badname r=%d errno=%d", r, errno);
	len = 1;
	errno = 0;
	r = sysctlbyname("hw.memsize", &m, &len, NULL, 0);
	emit("c197.sysctl.smallbuf r=%d errno=%d", r, errno);
	len = 0;
	errno = 0;
	r = sysctlbyname("hw.pagesize", NULL, &len, NULL, 0);
	emit("c197.sysctl.sizeonly r=%d len_ge4=%d errno=%d", r, len >= 4,
	    errno);
	mib[0] = CTL_HW;
	mib[1] = HW_PAGESIZE;
	len = sizeof(v);
	errno = 0;
	r = sysctl(mib, 2, &v, &len, NULL, 0);
	emit("c197.sysctl.mib_pagesize r=%d eq=%d errno=%d", r,
	    v == getpagesize(), errno);
	mib[1] = 9999;
	len = sizeof(v);
	errno = 0;
	r = sysctl(mib, 2, &v, &len, NULL, 0);
	emit("c197.sysctl.mib_bad r=%d errno=%d", r, errno);
}

static void
case_proc2(void)
{
	struct rusage_info_v0 r0;
	struct rusage_info_v4 r4;
	struct proc_threadinfo ti;
	struct proc_regionwithpathinfo rp;
	struct proc_fileportinfo fp;
	struct socket_fdinfo si;
	char name[64];
	uint32_t thr[32];
	int fd, r, rthr;

	case_dir("proc2");
	errno = 0;
	r = proc_name(getpid(), NULL, 0);
	emit("c197.proc.name_null r=%d errno=%d", r, errno);
	memset(name, 0, sizeof(name));
	errno = 0;
	r = proc_name(getpid(), name, 1);
	emit("c197.proc.name_tiny r=%d errno=%d", r, errno);
	memset(&r0, 0, sizeof(r0));
	errno = 0;
	r = proc_pid_rusage(getpid(), RUSAGE_INFO_V0, (rusage_info_t *)&r0);
	emit("c197.proc.rusage0 r=%d errno=%d", r, errno);
	memset(&r4, 0, sizeof(r4));
	errno = 0;
	r = proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&r4);
	emit("c197.proc.rusage4 r=%d errno=%d", r, errno);
	errno = 0;
	r = proc_listpids(PROC_ALL_PIDS, 0, NULL, 0);
	emit("c197.proc.listpids r_gt0=%d errno=%d", r > 0, errno);
	rthr = proc_pidinfo(getpid(), PROC_PIDLISTTHREADS, 0, thr, sizeof(thr));
	memset(&ti, 0, sizeof(ti));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDTHREADID64INFO, rthr > 0 ? thr[0] : 0,
	    &ti, sizeof(ti));
	emit("c197.proc.thread64 r=%d errno=%d", r, errno);
	memset(&rp, 0, sizeof(rp));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDREGIONPATHINFO, 0, &rp, sizeof(rp));
	emit("c197.proc.regionpath r=%d errno=%d", r, errno);
	fd = open(".", O_RDONLY);
	memset(&fp, 0, sizeof(fp));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDLISTFILEPORTS, 0, &fp, sizeof(fp));
	emit("c197.proc.fileports r_ge0=%d errno=%d", r >= 0, errno);
	close(fd);
	{
		int sp[2];

		socketpair(AF_UNIX, SOCK_STREAM, 0, sp);
		memset(&si, 0, sizeof(si));
		errno = 0;
		r = proc_pidfdinfo(getpid(), sp[0], PROC_PIDFDSOCKETINFO, &si,
		    sizeof(si));
		emit("c197.proc.fdsock r=%d family=%d kind=%d errno=%d", r,
		    si.psi.soi_family, si.psi.soi_kind, errno);
		close(sp[0]);
		close(sp[1]);
	}
}

static void
case_machtrap(void)
{
	mach_port_t port, dead, exc;
	mach_msg_return_t kr;
	struct {
		mach_msg_header_t hdr;
		char body[1024];
	} big;
	struct {
		mach_msg_header_t hdr;
		char body[32];
	} small;
	exception_mask_t masks[EXC_TYPES_COUNT];
	mach_port_t ports[EXC_TYPES_COUNT];
	exception_behavior_t behaviors[EXC_TYPES_COUNT];
	thread_state_flavor_t flavors[EXC_TYPES_COUNT];
	mach_msg_type_number_t count;

	case_dir("machtrap");
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port);
	mach_port_insert_right(mach_task_self(), port, port,
	    MACH_MSG_TYPE_MAKE_SEND);
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &dead);
	mach_port_mod_refs(mach_task_self(), dead, MACH_PORT_RIGHT_RECEIVE, -1);

	memset(&big, 0, sizeof(big));
	big.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
	big.hdr.msgh_size = sizeof(big.hdr) + 64;
	big.hdr.msgh_remote_port = port;
	big.hdr.msgh_id = 0x197;
	kr = mach_msg(&big.hdr, MACH_SEND_MSG, big.hdr.msgh_size, 0,
	    MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c197.mach.send kr=%d", kr);
	memset(&small, 0, sizeof(small));
	kr = mach_msg(&small.hdr, MACH_RCV_MSG | MACH_RCV_LARGE, 0,
	    sizeof(small), port, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c197.mach.rcv_large kr=%d too_large=%d size_ge64=%d", kr,
	    kr == MACH_RCV_TOO_LARGE, small.hdr.msgh_size >= 64);
	memset(&big, 0, sizeof(big));
	kr = mach_msg(&big.hdr, MACH_RCV_MSG, 0, sizeof(big), port,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c197.mach.rcv_drain kr=%d id_eq=%d", kr,
	    kr == MACH_MSG_SUCCESS && big.hdr.msgh_id == 0x197);
	/* A non-LARGE too-large receive wedges the queue on the host, so
	 * that case gets its own port which is destroyed afterwards. */
	mach_port_t port2;

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port2);
	mach_port_insert_right(mach_task_self(), port2, port2,
	    MACH_MSG_TYPE_MAKE_SEND);
	memset(&big, 0, sizeof(big));
	big.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
	big.hdr.msgh_size = sizeof(big.hdr) + 64;
	big.hdr.msgh_remote_port = port2;
	big.hdr.msgh_id = 0x198;
	mach_msg(&big.hdr, MACH_SEND_MSG, big.hdr.msgh_size, 0,
	    MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	memset(&small, 0, sizeof(small));
	kr = mach_msg(&small.hdr, MACH_RCV_MSG, 0, sizeof(small), port2,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c197.mach.rcv_small kr=%d too_large=%d", kr,
	    kr == MACH_RCV_TOO_LARGE);
	mach_port_destroy(mach_task_self(), port2);
	big.hdr.msgh_size = 2;
	kr = mach_msg(&big.hdr, MACH_SEND_MSG, 2, 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c197.mach.send_small kr=%d too_small=%d", kr,
	    kr == MACH_SEND_MSG_TOO_SMALL);
	big.hdr.msgh_size = sizeof(big.hdr);
	big.hdr.msgh_remote_port = MACH_PORT_NULL;
	kr = mach_msg(&big.hdr, MACH_SEND_MSG, sizeof(big.hdr), 0,
	    MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c197.mach.send_null kr=%d invalid_dest=%d", kr,
	    kr == MACH_SEND_INVALID_DEST);
	big.hdr.msgh_remote_port = dead;
	kr = mach_msg(&big.hdr, MACH_SEND_MSG, sizeof(big.hdr), 0,
	    MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c197.mach.send_dead kr=%d invalid_dest=%d", kr,
	    kr == MACH_SEND_INVALID_DEST);
	memset(&small, 0, sizeof(small));
	kr = mach_msg(&small.hdr, MACH_RCV_MSG, 0, sizeof(small),
	    MACH_PORT_NULL, 100, MACH_PORT_NULL);
	emit("c197.mach.rcv_null kr=%d", kr);

	count = EXC_TYPES_COUNT;
	kr = task_get_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS,
	    masks, &count, ports, behaviors, flavors);
	emit("c197.mach.exc_get kr=%d count_ge1=%d", kr, count >= 1);
	count = EXC_TYPES_COUNT;
	kr = task_get_exception_ports(mach_task_self(), EXC_MASK_CRASH,
	    masks, &count, ports, behaviors, flavors);
	emit("c197.mach.exc_crash kr=%d count_ge1=%d mask_crash=%d", kr,
	    count >= 1, count >= 1 && (masks[0] & EXC_MASK_CRASH) != 0);
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &exc);
	mach_port_insert_right(mach_task_self(), exc, exc,
	    MACH_MSG_TYPE_MAKE_SEND);
	count = EXC_TYPES_COUNT;
	kr = task_swap_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS,
	    exc, EXCEPTION_DEFAULT, THREAD_STATE_NONE, masks, &count, ports,
	    behaviors, flavors);
	emit("c197.mach.exc_swap kr=%d count_ge1=%d", kr, count >= 1);
	count = EXC_TYPES_COUNT;
	kr = task_get_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS,
	    masks, &count, ports, behaviors, flavors);
	emit("c197.mach.exc_get2 kr=%d port_eq=%d beh_default=%d", kr,
	    count >= 1 && ports[0] == exc,
	    count >= 1 && behaviors[0] == EXCEPTION_DEFAULT);
	kr = task_set_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS,
	    ports[0], behaviors[0], flavors[0]);
	emit("c197.mach.exc_restore kr=%d", kr);
	count = EXC_TYPES_COUNT;
	kr = thread_get_exception_ports(mach_thread_self(),
	    EXC_MASK_BAD_ACCESS, masks, &count, ports, behaviors, flavors);
	emit("c197.mach.thr_exc_get kr=%d count_ge1=%d", kr, count >= 1);
}

static void
case_sem2(void)
{
	sem_t s;
	int v = -1, r;
	char longname[300];

	case_dir("sem2");
	errno = 0;
	r = sem_init(&s, 0, 2);
	emit("c197.sem.init r=%d errno=%d", r, errno);
	sem_trywait(&s);
	sem_trywait(&s);
	errno = 0;
	r = sem_trywait(&s);
	emit("c197.sem.try_empty r=%d errno=%d", r, errno);
	sem_getvalue(&s, &v);
	emit("c197.sem.value0 v=%d", v);
	sem_post(&s);
	sem_getvalue(&s, &v);
	emit("c197.sem.posted v=%d", v);
	sem_wait(&s);
	errno = 0;
	r = sem_destroy(&s);
	emit("c197.sem.destroy r=%d errno=%d", r, errno);
	errno = 0;
	r = sem_wait(&s);
	emit("c197.sem.wait_destroyed r=%d errno=%d", r, errno);

	sem_t *n1, *n2;

	errno = 0;
	n1 = sem_open("/c197-sem", O_CREAT | O_EXCL, 0600, 1);
	emit("c197.sem.open valid=%d errno=%d", n1 != SEM_FAILED, errno);
	errno = 0;
	n2 = sem_open("/c197-sem", O_CREAT | O_EXCL, 0600, 1);
	emit("c197.sem.open_excl fail=%d errno=%d", n2 == SEM_FAILED, errno);
	if (n2 != SEM_FAILED) {
		sem_close(n2);
	}
	sem_close(n1);
	errno = 0;
	r = sem_unlink("/c197-sem");
	emit("c197.sem.unlink r=%d errno=%d", r, errno);
	errno = 0;
	r = sem_unlink("/c197-sem");
	emit("c197.sem.unlink2 r=%d errno=%d", r, errno);
	errno = 0;
	n1 = sem_open("noslash", O_CREAT, 0600, 1);
	emit("c197.sem.badname fail=%d errno=%d", n1 == SEM_FAILED, errno);
	if (n1 != SEM_FAILED) {
		sem_close(n1);
		sem_unlink("noslash");
	}
	longname[0] = '/';
	memset(longname + 1, 'x', 298);
	longname[299] = '\0';
	errno = 0;
	n1 = sem_open(longname, O_CREAT, 0600, 1);
	emit("c197.sem.longname fail=%d errno=%d", n1 == SEM_FAILED, errno);
	if (n1 != SEM_FAILED) {
		sem_close(n1);
		sem_unlink(longname);
	}
}

static void
case_shm3(void)
{
	int fd, r;
	struct stat sb;
	void *m;
	char longname[300];

	case_dir("shm3");
	errno = 0;
	fd = shm_open("/c197-shm", O_CREAT | O_EXCL | O_RDWR, 0600);
	emit("c197.shm.create fd_ge0=%d errno=%d", fd >= 0, errno);
	errno = 0;
	r = shm_open("/c197-shm", O_CREAT | O_EXCL | O_RDWR, 0600);
	emit("c197.shm.excl r=%d errno=%d", r, errno);
	if (r >= 0) {
		close(r);
	}
	errno = 0;
	r = shm_open("noslash", O_RDWR, 0);
	emit("c197.shm.badname r=%d errno=%d", r, errno);
	if (r >= 0) {
		close(r);
	}
	errno = 0;
	r = ftruncate(fd, 8192);
	emit("c197.shm.trunc r=%d errno=%d", r, errno);
	memset(&sb, 0, sizeof(sb));
	fstat(fd, &sb);
	emit("c197.shm.fstat size=%lld", (long long)sb.st_size);
	m = mmap(NULL, 8192, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	emit("c197.shm.map ok=%d", m != MAP_FAILED);
	if (m != MAP_FAILED) {
		memset(m, 0x5a, 8192);
		errno = 0;
		r = msync(m, 8192, MS_SYNC);
		emit("c197.shm.msync r=%d errno=%d", r, errno);
		munmap(m, 8192);
	}
	errno = 0;
	r = ftruncate(fd, 4096);
	emit("c197.shm.shrink r=%d errno=%d", r, errno);
	close(fd);
	errno = 0;
	r = shm_unlink("/c197-shm");
	emit("c197.shm.unlink r=%d errno=%d", r, errno);
	errno = 0;
	fd = shm_open("/c197-shm", O_RDWR, 0);
	emit("c197.shm.gone fd=%d errno=%d", fd, errno);
	longname[0] = '/';
	memset(longname + 1, 'x', 298);
	longname[299] = '\0';
	errno = 0;
	fd = shm_open(longname, O_CREAT | O_RDWR, 0600);
	emit("c197.shm.longname fd=%d errno=%d", fd, errno);
	if (fd >= 0) {
		shm_unlink(longname);
		close(fd);
	}
}

static void
case_kq5(void)
{
	int kq, r, st;
	struct kevent ev, got;
	struct timespec zero = { 0, 0 };
	pid_t pid;

	case_dir("kq5");
	kq = kqueue();
	emit("c197.kq.kqueue ge0=%d", kq >= 0);
	EV_SET(&ev, 42, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c197.kq.user_add r=%d", r);
	EV_SET(&ev, 42, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c197.kq.user_trigger r=%d", r);
	memset(&got, 0, sizeof(got));
	r = kevent(kq, NULL, 0, &got, 1, &zero);
	emit("c197.kq.user_rcv n=%d ident_eq=%d filter_user=%d", r,
	    got.ident == 42, got.filter == EVFILT_USER);
	EV_SET(&ev, 42, EVFILT_USER, EV_DISABLE, 0, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	EV_SET(&ev, 42, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	memset(&got, 0, sizeof(got));
	r = kevent(kq, NULL, 0, &got, 1, &zero);
	emit("c197.kq.user_disabled n=%d", r);
	EV_SET(&ev, 42, EVFILT_USER, EV_ENABLE, 0, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	memset(&got, 0, sizeof(got));
	r = kevent(kq, NULL, 0, &got, 1, &zero);
	emit("c197.kq.user_enabled n=%d", r);
	EV_SET(&ev, 42, EVFILT_USER, EV_DELETE, 0, 0, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c197.kq.user_del r=%d", r);
	errno = 0;
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c197.kq.user_del2 r=%d errno=%d", r, errno);
	EV_SET(&ev, 7, EVFILT_READ, EV_ADD | EV_RECEIPT, 0, 0, NULL);
	memset(&got, 0, sizeof(got));
	r = kevent(kq, &ev, 1, &got, 1, &zero);
	emit("c197.kq.receipt n=%d err_set=%d", r,
	    (got.flags & EV_ERROR) != 0);
	EV_SET(&ev, 9999, EVFILT_READ, EV_ADD, 0, 0, NULL);
	memset(&got, 0, sizeof(got));
	errno = 0;
	r = kevent(kq, &ev, 1, &got, 1, &zero);
	emit("c197.kq.badfd n=%d err_set=%d errno=%d", r,
	    (got.flags & EV_ERROR) != 0, errno);
	fflush(g_out);
	{
		int pfd[2];

		pipe(pfd);
		pid = fork();
		if (pid == 0) {
			char ch;

			close(pfd[1]);
			read(pfd[0], &ch, 1);
			_exit(3);
		}
		if (pid > 0) {
			close(pfd[0]);
			EV_SET(&ev, pid, EVFILT_PROC, EV_ADD,
			    NOTE_EXIT | NOTE_EXITSTATUS, 0, NULL);
			r = kevent(kq, &ev, 1, NULL, 0, NULL);
			write(pfd[1], "x", 1);
			close(pfd[1]);
			memset(&got, 0, sizeof(got));
			r = kevent(kq, NULL, 0, &got, 1, NULL);
			waitpid(pid, &st, 0);
			emit("c197.kq.proc_exit n=%d filter_proc=%d "
			    "exit_flag=%d data=%u", r, got.filter == EVFILT_PROC,
			    (got.fflags & NOTE_EXIT) != 0, (unsigned)got.data);
		}
	}
	close(kq);
}

static volatile sig_atomic_t g_got_usr1;

static void
handler_usr1_c197(int sig)
{
	(void)sig;
	g_got_usr1 = 1;
}

static void
case_sig6(void)
{
	sigset_t set, old, pend;
	struct sigaction sa;
	stack_t ss, oss;
	int r, sig;

	case_dir("sig6");
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = handler_usr1_c197;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGUSR1, &sa, NULL);
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	sigprocmask(SIG_BLOCK, &set, &old);
	raise(SIGUSR1);
	sigpending(&pend);
	emit("c197.sig.pending member=%d", sigismember(&pend, SIGUSR1));
	errno = 0;
	r = sigsuspend(&old);
	emit("c197.sig.suspend r=%d errno=%d handler=%d", r, errno,
	    g_got_usr1);
	sigpending(&pend);
	emit("c197.sig.pending_after member=%d", sigismember(&pend, SIGUSR1));
	sigprocmask(SIG_SETMASK, &old, NULL);
	sigprocmask(SIG_BLOCK, &set, NULL);
	raise(SIGUSR1);
	sig = -1;
	errno = 0;
	r = sigwait(&set, &sig);
	emit("c197.sig.wait r=%d sig_eq=%d errno=%d", r, sig == SIGUSR1,
	    errno);
	sigprocmask(SIG_SETMASK, &old, NULL);
	sigprocmask(SIG_SETMASK, &old, NULL);
	errno = 0;
	r = kill(getpid(), 9999);
	emit("c197.sig.kill_badsig r=%d errno=%d", r, errno);
	ss.ss_sp = NULL;
	ss.ss_size = 0;
	ss.ss_flags = SS_DISABLE;
	memset(&oss, 0, sizeof(oss));
	errno = 0;
	r = sigaltstack(&ss, &oss);
	emit("c197.sig.altstack_disable r=%d was_disabled=%d errno=%d", r,
	    (oss.ss_flags & SS_DISABLE) != 0, errno);
}

static void
case_taskinfo3(void)
{
	mach_msg_type_number_t count;
	kern_return_t kr;
	struct task_basic_info tbi;
	struct task_vm_info tvi;
	struct task_dyld_info tdi;
	struct task_thread_times_info ttti;
	struct task_absolutetime_info tai;
	mach_task_basic_info_data_t mbi;
	struct host_basic_info hbi;
	vm_statistics64_data_t vmstat;
	vm_statistics_data_t vmstat32;
	host_t host = mach_host_self();

	case_dir("taskinfo3");
	memset(&tbi, 0, sizeof(tbi));
	count = TASK_BASIC_INFO_COUNT;
	kr = task_info(mach_task_self(), TASK_BASIC_INFO, (task_info_t)&tbi,
	    &count);
	emit("c197.task.basic kr=%d count_eq=%d virt_gt0=%d", kr,
	    count == TASK_BASIC_INFO_COUNT, tbi.virtual_size > 0);
	memset(&tvi, 0, sizeof(tvi));
	count = TASK_VM_INFO_COUNT;
	kr = task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&tvi,
	    &count);
	emit("c197.task.vm kr=%d count_eq=%d ps_eq=%d res_gt0=%d", kr,
	    count == TASK_VM_INFO_COUNT, tvi.page_size == (int)vm_page_size,
	    tvi.resident_size > 0);
	memset(&tdi, 0, sizeof(tdi));
	count = TASK_DYLD_INFO_COUNT;
	kr = task_info(mach_task_self(), TASK_DYLD_INFO, (task_info_t)&tdi,
	    &count);
	emit("c197.task.dyld kr=%d count_eq=%d", kr,
	    count == TASK_DYLD_INFO_COUNT);
	memset(&ttti, 0, sizeof(ttti));
	count = TASK_THREAD_TIMES_INFO_COUNT;
	kr = task_info(mach_task_self(), TASK_THREAD_TIMES_INFO,
	    (task_info_t)&ttti, &count);
	emit("c197.task.thr_times kr=%d count_eq=%d", kr,
	    count == TASK_THREAD_TIMES_INFO_COUNT);
	memset(&tai, 0, sizeof(tai));
	count = TASK_ABSOLUTETIME_INFO_COUNT;
	kr = task_info(mach_task_self(), TASK_ABSOLUTETIME_INFO,
	    (task_info_t)&tai, &count);
	emit("c197.task.abs kr=%d count_eq=%d", kr,
	    count == TASK_ABSOLUTETIME_INFO_COUNT);
	memset(&mbi, 0, sizeof(mbi));
	count = MACH_TASK_BASIC_INFO_COUNT;
	kr = task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
	    (task_info_t)&mbi, &count);
	emit("c197.task.mach_basic kr=%d count_eq=%d", kr,
	    count == MACH_TASK_BASIC_INFO_COUNT);
	memset(&hbi, 0, sizeof(hbi));
	count = HOST_BASIC_INFO_COUNT;
	kr = host_info(host, HOST_BASIC_INFO, (host_info_t)&hbi, &count);
	emit("c197.task.host_basic kr=%d count_eq=%d cpu_ge1=%d mem_gt0=%d",
	    kr, count == HOST_BASIC_INFO_COUNT, hbi.logical_cpu >= 1,
	    hbi.memory_size > 0);
	memset(&vmstat, 0, sizeof(vmstat));
	count = HOST_VM_INFO64_COUNT;
	kr = host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&vmstat,
	    &count);
	emit("c197.task.host_vm64 kr=%d count_eq=%d ps_gt0=%d", kr,
	    count == HOST_VM_INFO64_COUNT, vmstat.free_count >= 0);
	memset(&vmstat32, 0, sizeof(vmstat32));
	count = HOST_VM_INFO_COUNT;
	kr = host_statistics(host, HOST_VM_INFO, (host_info_t)&vmstat32,
	    &count);
	emit("c197.task.host_vm kr=%d count_eq=%d", kr,
	    count == HOST_VM_INFO_COUNT);
	mach_port_deallocate(mach_task_self(), host);
}

static void
case_poll3(void)
{
	struct pollfd pfd;
	struct timespec ts;
	fd_set rfds;
	int p[2], r;
	char c = 'x';

	case_dir("poll3");
	pipe(p);
	pfd.fd = p[0];
	pfd.events = POLLIN;
	pfd.revents = 0;
	r = poll(&pfd, 1, 0);
	emit("c197.poll.empty n=%d", r);
	write(p[1], &c, 1);
	r = poll(&pfd, 1, 0);
	emit("c197.poll.readable n=%d revents_in=%d", r,
	    (pfd.revents & POLLIN) != 0);
	read(p[0], &c, 1);
	close(p[0]);
	pfd.fd = p[0];
	pfd.revents = 0;
	r = poll(&pfd, 1, 0);
	emit("c197.poll.nval n=%d nval=%d", r, (pfd.revents & POLLNVAL) != 0);
	pfd.fd = -1;
	pfd.events = POLLIN;
	pfd.revents = 0;
	r = poll(&pfd, 1, 0);
	emit("c197.poll.negfd n=%d revents=%d", r, pfd.revents);
	pfd.fd = p[1];
	pfd.events = 0;
	pfd.revents = 0;
	r = poll(&pfd, 1, 0);
	emit("c197.poll.zero_events n=%d revents=%d", r, pfd.revents);
	r = poll(NULL, 0, 0);
	emit("c197.poll.nofds n=%d", r);
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000000L;
	FD_ZERO(&rfds);
	errno = 0;
	r = pselect(0, &rfds, NULL, NULL, &ts, NULL);
	emit("c197.poll.pselect_badts r=%d errno=%d", r, errno);
	close(p[1]);
}

static void
case_sockopt2(void)
{
	int sp[2], s, r, r2, v;
	struct linger lg, lg2;
	struct timeval tv, tv2;
	struct xucred xc;
	socklen_t sl;

	case_dir("sockopt2");
	socketpair(AF_UNIX, SOCK_STREAM, 0, sp);
	memset(&lg, 0, sizeof(lg));
	lg.l_onoff = 1;
	lg.l_linger = 5;
	errno = 0;
	r = setsockopt(sp[0], SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
	sl = sizeof(lg2);
	memset(&lg2, 0, sizeof(lg2));
	r2 = getsockopt(sp[0], SOL_SOCKET, SO_LINGER, &lg2, &sl);
	emit("c197.sockopt.linger r=%d r2=%d on=%d ling=%d len_eq=%d errno=%d",
	    r, r2, lg2.l_onoff, lg2.l_linger, sl == sizeof(lg2), errno);
	tv.tv_sec = 2;
	tv.tv_usec = 250000;
	r = setsockopt(sp[0], SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
	sl = sizeof(tv2);
	memset(&tv2, 0, sizeof(tv2));
	r2 = getsockopt(sp[0], SOL_SOCKET, SO_SNDTIMEO, &tv2, &sl);
	emit("c197.sockopt.sndtimeo r=%d r2=%d sec2=%d usec_eq=%d", r, r2,
	    tv2.tv_sec == 2, tv2.tv_usec == 250000);
	v = 1;
	r = setsockopt(sp[0], SOL_SOCKET, SO_NOSIGPIPE, &v, sizeof(v));
	sl = sizeof(v);
	v = 0;
	r2 = getsockopt(sp[0], SOL_SOCKET, SO_NOSIGPIPE, &v, &sl);
	emit("c197.sockopt.nosigpipe r=%d r2=%d v1=%d", r, r2, v == 1);
	sl = sizeof(v);
	v = -1;
	r = getsockopt(sp[0], SOL_SOCKET, SO_ACCEPTCONN, &v, &sl);
	emit("c197.sockopt.acceptconn r=%d v0=%d", r, v == 0);
	sl = 2;
	errno = 0;
	r = getsockopt(sp[0], SOL_SOCKET, SO_LINGER, &lg2, &sl);
	emit("c197.sockopt.small_len r=%d errno=%d", r, errno);
	sl = sizeof(v);
	errno = 0;
	r = getsockopt(sp[0], SOL_SOCKET, 0xffff, &v, &sl);
	emit("c197.sockopt.badopt r=%d errno=%d", r, errno);
	sl = sizeof(xc);
	memset(&xc, 0, sizeof(xc));
	errno = 0;
	r = getsockopt(sp[0], SOL_LOCAL, LOCAL_PEERCRED, &xc, &sl);
	emit("c197.sockopt.peercred r=%d uid_eq=%d errno=%d", r,
	    xc.cr_uid == getuid(), errno);
	close(sp[0]);
	close(sp[1]);
	s = socket(AF_INET, SOCK_STREAM, 0);
	v = 1;
	r = setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &v, sizeof(v));
	sl = sizeof(v);
	v = 0;
	r2 = getsockopt(s, IPPROTO_TCP, TCP_NODELAY, &v, &sl);
	emit("c197.sockopt.nodelay r=%d r2=%d v1=%d", r, r2, v == 1);
	v = 4096;
	r = setsockopt(s, SOL_SOCKET, SO_RCVBUF, &v, sizeof(v));
	sl = sizeof(v);
	v = 0;
	r2 = getsockopt(s, SOL_SOCKET, SO_RCVBUF, &v, &sl);
	emit("c197.sockopt.rcvbuf r=%d r2=%d ge_set=%d", r, r2, v >= 4096);
	close(s);
	s = socket(AF_INET, SOCK_DGRAM, 0);
	v = 8192;
	r = setsockopt(s, SOL_SOCKET, SO_SNDBUF, &v, sizeof(v));
	sl = sizeof(v);
	v = 0;
	r2 = getsockopt(s, SOL_SOCKET, SO_SNDBUF, &v, &sl);
	emit("c197.sockopt.udp_sndbuf r=%d r2=%d ge_set=%d", r, r2, v >= 8192);
	close(s);
}

/* C206 new groups: pipe/dup, rw/preadv, mmap/madvise/msync, kqueue
 * EXCEPT/timer, sigaltstack/ucontext, wait4 rusage, rlimits, rusage,
 * OFD locks, sendmsg/recvmsg, mach messages, spawn attrs, semaphore
 * edges, clock corners, proc_info flavors. */

static volatile sig_atomic_t g_c202_alt_onstack = -1;

static void
c202_alt_handler(int sig)
{
	stack_t ss;

	(void)sig;
	if (sigaltstack(NULL, &ss) == 0) {
		g_c202_alt_onstack = ss.ss_flags == SS_ONSTACK;
	}
}

static void
c202_noop_handler(int sig)
{
	(void)sig;
}

static void
case_c202_pipe_dup(void)
{
	int p[2], q[2], fd, fd2, r;
	char buf[16];

	if (pipe(p) != 0) {
		emit("c202.pipe.create errno=%d", errno);
		return;
	}
	emit("c202.pipe.cloexec_default c=%d",
	    (fcntl(p[0], F_GETFD) & FD_CLOEXEC) != 0);
	emit("c202.pipe.nonblock_default n=%d",
	    (fcntl(p[0], F_GETFL) & O_NONBLOCK) != 0);
	if (write(p[1], "abc", 3) != 3) {
		emit("c202.pipe.write errno=%d", errno);
	}
	memset(buf, 0, sizeof(buf));
	r = (int)read(p[0], buf, 2);
	emit("c202.pipe.read r=%d data=%s", r, buf);
	fd = fcntl(p[1], F_DUPFD_CLOEXEC, 10);
	emit("c202.pipe.dupfd_cloexec ge10=%d c=%d", fd >= 10,
	    fd >= 0 ? (fcntl(fd, F_GETFD) & FD_CLOEXEC) != 0 : -1);
	fd2 = fcntl(fd, F_DUPFD, 3);
	emit("c202.pipe.dupfd ge3=%d", fd2 >= 3);
	close(fd);
	close(fd2);
	fd = dup2(p[1], p[1]);
	emit("c202.pipe.dup2_same r=%d", fd == p[1]);
	errno = 0;
	r = (int)dup2(-1, p[1]);
	emit("c202.pipe.dup2_bad r=%d errno=%d", r, errno);
	fd = fcntl(p[0], F_DUPFD, 200);
	emit("c202.pipe.dupfd_high eq200=%d", fd == 200);
	close(fd);
	close(p[1]);
	memset(buf, 0, sizeof(buf));
	r = (int)read(p[0], buf, sizeof(buf));
	emit("c202.pipe.eof r=%d", r);
	close(p[0]);
	errno = 0;
	r = close(p[0]);
	emit("c202.pipe.close_twice r=%d errno=%d", r, errno);
	errno = 0;
	r = close(-1);
	emit("c202.pipe.close_neg r=%d errno=%d", r, errno);
	signal(SIGPIPE, SIG_IGN);
	if (pipe(q) == 0) {
		close(q[0]);
		errno = 0;
		r = (int)write(q[1], "x", 1);
		emit("c202.pipe.epipe r=%d errno=%d", r, errno);
		close(q[1]);
	}
}

static void
case_c202_rw(void)
{
	int fd, wfd, r;
	char b[16];
	struct iovec iov[2];
	ssize_t n;
	off_t off;

	case_dir("c202rw");
	if (write_file("f", "0123456789", 0644) != 0) {
		emit("c202.rw.create errno=%d", errno);
		return;
	}
	fd = open("f", O_RDWR);
	memset(b, 0, sizeof(b));
	n = pread(fd, b, 4, 2);
	off = lseek(fd, 0, SEEK_CUR);
	emit("c202.rw.pread n=%lld off=%lld data=%s",
	    (long long)n, (long long)off, b);
	n = pread(fd, b, 4, 100);
	emit("c202.rw.pread_eof n=%lld", (long long)n);
	errno = 0;
	n = pread(fd, b, 4, -1);
	emit("c202.rw.pread_neg n=%lld errno=%d", (long long)n, errno);
	iov[0].iov_base = b;
	iov[0].iov_len = 2;
	iov[1].iov_base = b + 2;
	iov[1].iov_len = 3;
	n = preadv(fd, iov, 2, 1);
	emit("c202.rw.preadv n=%lld head=%.2s", (long long)n, b);
	iov[0].iov_base = (void *)"AB";
	iov[0].iov_len = 2;
	iov[1].iov_base = (void *)"CDE";
	iov[1].iov_len = 3;
	n = pwritev(fd, iov, 2, 10);
	emit("c202.rw.pwritev n=%lld", (long long)n);
	n = pwrite(fd, "XY", 2, 2);
	emit("c202.rw.pwrite n=%lld eq=%d", (long long)n,
	    file_eq("f", "01XY456789ABCDE"));
	iov[0].iov_base = b;
	iov[0].iov_len = sizeof(b);
	errno = 0;
	n = readv(fd, iov, 0);
	emit("c202.rw.readv0 n=%lld errno=%d", (long long)n, errno);
	errno = 0;
	n = write(-1, "x", 1);
	emit("c202.rw.write_badfd n=%lld errno=%d", (long long)n, errno);
	close(fd);
	fd = open("/", O_RDONLY);
	errno = 0;
	n = read(fd, b, 1);
	emit("c202.rw.read_dir n=%lld errno=%d", (long long)n, errno);
	close(fd);
	wfd = open("w", O_WRONLY | O_CREAT | O_TRUNC, 0644);
	errno = 0;
	n = read(wfd, b, 1);
	emit("c202.rw.read_wronly n=%lld errno=%d", (long long)n, errno);
	n = write(wfd, "abc", 3);
	emit("c202.rw.write n=%lld", (long long)n);
	r = (int)lseek(wfd, 1, SEEK_SET);
	n = write(wfd, "Z", 1);
	emit("c202.rw.write_after_seek r=%d n=%lld eq=%d", r,
	    (long long)n, file_eq("w", "aZc"));
	close(wfd);
}

static void
case_c202_mmap(void)
{
	char *p, *q;
	int fd, r;
	size_t pg = (size_t)getpagesize();

	errno = 0;
	p = mmap(NULL, 0, PROT_READ, MAP_ANON | MAP_PRIVATE, -1, 0);
	emit("c202.mmap.len0 failed=%d errno=%d", p == MAP_FAILED, errno);
	p = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE,
	    -1, 0);
	emit("c202.mmap.anon ok=%d", p != MAP_FAILED);
	if (p != MAP_FAILED) {
		p[0] = 'A';
		errno = 0;
		r = mprotect(p, pg, PROT_NONE);
		emit("c202.mmap.prot_none r=%d errno=%d", r, errno);
		errno = 0;
		r = mprotect(p, pg, PROT_READ | PROT_WRITE);
		emit("c202.mmap.prot_rw r=%d errno=%d", r, errno);
		p[0] = 'B';
		errno = 0;
		r = msync(p, pg, MS_ASYNC);
		emit("c202.mmap.msync_async r=%d errno=%d", r, errno);
		errno = 0;
		r = msync(p, pg, MS_INVALIDATE);
		emit("c202.mmap.msync_inval r=%d errno=%d", r, errno);
		errno = 0;
		r = madvise(p, pg, MADV_DONTNEED);
		emit("c202.mmap.madv_dontneed r=%d errno=%d", r, errno);
		errno = 0;
		r = madvise(p, pg, MADV_FREE_REUSABLE);
		emit("c202.mmap.madv_free_reuse r=%d errno=%d", r, errno);
		errno = 0;
		r = madvise(p, pg, 12345);
		emit("c202.mmap.madv_bad r=%d errno=%d", r, errno);
		errno = 0;
		q = mmap(NULL, 3 * pg, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);
		if (q != MAP_FAILED) {
			munmap(q + pg, pg);
			r = mprotect(q + pg, pg, PROT_READ);
			emit("c202.mmap.prot_unmapped r=%d errno=%d", r,
			    errno);
			munmap(q, pg);
			munmap(q + 2 * pg, pg);
		} else {
			emit("c202.mmap.prot_unmapped r=%d errno=%d", -1,
			    errno);
		}
		errno = 0;
		q = mmap(p, pg, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0);
		emit("c202.mmap.fixed same=%d errno=%d", q == p, errno);
		if (q != MAP_FAILED) {
			munmap(q, pg);
		}
	}
	write_file("mf", "hello", 0644);
	fd = open("mf", O_RDONLY);
	errno = 0;
	p = mmap(NULL, pg, PROT_READ, MAP_PRIVATE, fd, 1);
	emit("c202.mmap.unaligned failed=%d errno=%d", p == MAP_FAILED, errno);
	p = mmap(NULL, pg, PROT_READ, MAP_PRIVATE, fd, 0);
	emit("c202.mmap.file failed=%d data0=%d", p == MAP_FAILED,
	    p != MAP_FAILED && p[0] == 'h');
	if (p != MAP_FAILED) {
		errno = 0;
		r = msync(p, pg, MS_SYNC);
		emit("c202.mmap.msync_rdonly r=%d errno=%d", r, errno);
		munmap(p, pg);
	}
	close(fd);
	errno = 0;
	r = munmap((void *)0x1000, pg);
	emit("c202.mmap.munmap_unmapped r=%d errno=%d", r, errno);
}

static void
case_c202_kq(void)
{
	int kq, p[2], r, lfd, afd, cfd;
	struct kevent ev, out[4];
	struct timespec ts;
	struct sockaddr_in sin;
	socklen_t sl;

	kq = kqueue();
	emit("c202.kq.create ge0=%d", kq >= 0);
	EV_SET(&ev, 77, EVFILT_TIMER, EV_ADD | EV_ONESHOT, NOTE_USECONDS,
	    1000, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c202.kq.timer_add r=%d", r);
	ts.tv_sec = 2;
	ts.tv_nsec = 0;
	memset(out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c202.kq.timer_wait r=%d ident=%d", r,
	    r > 0 ? (int)out[0].ident : -1);
	memset(out, 0, sizeof(out));
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c202.kq.timer_oneshot_gone r=%d", r);
	EV_SET(&ev, 5, EVFILT_USER, EV_ADD, 0, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	EV_SET(&ev, 5, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	memset(out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c202.kq.user r=%d ident=%d", r,
	    r > 0 ? (int)out[0].ident : -1);
	EV_SET(&ev, 5, EVFILT_USER, EV_DELETE, 0, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	pipe(p);
	EV_SET(&ev, p[1], EVFILT_WRITE, EV_ADD, 0, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	memset(out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c202.kq.write r=%d filt=%d", r, r > 0 ? (int)out[0].filter : 0);
	EV_SET(&ev, p[1], EVFILT_WRITE, EV_DELETE, 0, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	signal(SIGUSR1, SIG_IGN);
	EV_SET(&ev, SIGUSR1, EVFILT_SIGNAL, EV_ADD, 0, 0, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c202.kq.signal_add r=%d", r);
	kill(getpid(), SIGUSR1);
	memset(out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c202.kq.signal r=%d filt=%d data_pos=%d", r,
	    r > 0 ? (int)out[0].filter : 0,
	    r > 0 ? (int)out[0].data > 0 : -1);
	EV_SET(&ev, SIGUSR1, EVFILT_SIGNAL, EV_DELETE, 0, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	signal(SIGUSR1, SIG_DFL);
	errno = 0;
	EV_SET(&ev, 0, -12345, EV_ADD, 0, 0, NULL);
	memset(out, 0, sizeof(out));
	r = kevent(kq, &ev, 1, out, 1, &ts);
	emit("c202.kq.badfilter r=%d errno=%d everr=%d", r, errno,
	    r > 0 ? (out[0].flags & EV_ERROR) != 0 : -1);
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	lfd = socket(AF_INET, SOCK_STREAM, 0);
	bind(lfd, (struct sockaddr *)&sin, sizeof(sin));
	listen(lfd, 1);
	sl = sizeof(sin);
	getsockname(lfd, (struct sockaddr *)&sin, &sl);
	afd = socket(AF_INET, SOCK_STREAM, 0);
	r = connect(afd, (struct sockaddr *)&sin, sl);
	cfd = accept(lfd, NULL, NULL);
	emit("c202.kq.tcp connect=%d accept=%d", r == 0, cfd >= 0);
	if (cfd >= 0) {
		EV_SET(&ev, cfd, EVFILT_EXCEPT, EV_ADD, NOTE_OOB, 0, NULL);
		r = kevent(kq, &ev, 1, NULL, 0, NULL);
		emit("c202.kq.except_add r=%d", r);
		EV_SET(&ev, cfd, EVFILT_EXCEPT, EV_DELETE, 0, 0, NULL);
		r = kevent(kq, &ev, 1, NULL, 0, NULL);
		emit("c202.kq.except_del r=%d", r);
		memset(out, 0, sizeof(out));
		EV_SET(&ev, p[0], EVFILT_EXCEPT, EV_ADD, NOTE_OOB, 0, NULL);
		r = kevent(kq, &ev, 1, out, 1, NULL);
		emit("c202.kq.except_pipe r=%d everr=%d err=%d", r,
		    r > 0 ? (out[0].flags & EV_ERROR) != 0 : -1,
		    r > 0 ? (int)out[0].data : -1);
		close(cfd);
	}
	close(afd);
	close(lfd);
	close(p[0]);
	close(p[1]);
	close(kq);
}

static void
case_c202_sigalt(void)
{
	stack_t ss, cur;
	struct sigaction sa;
	sigset_t set;
	char *st;
	int r;

	memset(&ss, 0, sizeof(ss));
	ss.ss_size = SIGSTKSZ;
	st = malloc(ss.ss_size);
	ss.ss_sp = st;
	ss.ss_flags = 0;
	errno = 0;
	r = sigaltstack(&ss, NULL);
	emit("c202.sigalt.set r=%d errno=%d", r, errno);
	memset(&cur, 0, sizeof(cur));
	r = sigaltstack(NULL, &cur);
	emit("c202.sigalt.get r=%d flags=%d size_eq=%d", r,
	    (int)cur.ss_flags, cur.ss_size == ss.ss_size);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c202_alt_handler;
	sa.sa_flags = SA_ONSTACK;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGUSR1, &sa, NULL);
	g_c202_alt_onstack = -1;
	kill(getpid(), SIGUSR1);
	emit("c202.sigalt.onstack v=%d", (int)g_c202_alt_onstack);
	errno = 0;
	ss.ss_flags = SS_DISABLE;
	r = sigaltstack(&ss, NULL);
	emit("c202.sigalt.disable r=%d errno=%d", r, errno);
	ss.ss_size = 0;
	errno = 0;
	r = sigaltstack(&ss, NULL);
	emit("c202.sigalt.disable_bad r=%d errno=%d", r, errno);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c202_noop_handler;
	sa.sa_flags = 0;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGALRM, &sa, NULL);
	alarm(1);
	sigemptyset(&set);
	errno = 0;
	r = sigsuspend(&set);
	emit("c202.sigalt.sigsuspend r=%d errno=%d", r, errno);
	alarm(0);
	{
		ucontext_t uc;

		memset(&uc, 0, sizeof(uc));
		errno = 0;
		r = getcontext(&uc);
		emit("c202.sigalt.getcontext r=%d errno=%d sp_pos=%d", r,
		    errno, uc.uc_mcontext->__ss.__sp != 0);
	}
	free(st);
}

static void
case_c202_wait(void)
{
	pid_t pid;
	int st, r;
	struct rusage ru;

	memset(&ru, 0, sizeof(ru));
	errno = 0;
	r = (int)wait4(-1, &st, WNOHANG, &ru);
	emit("c202.wait.nohang r=%d errno=%d", r, errno);
	pid = fork();
	if (pid == 0) {
		_exit(7);
	}
	st = 0;
	memset(&ru, 0, sizeof(ru));
	r = (int)wait4(pid, &st, 0, &ru);
	emit("c202.wait.child same=%d exited=%d status=%d", r == pid,
	    WIFEXITED(st), WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	emit("c202.wait.rusage maxrss_pos=%d utime_ok=%d", ru.ru_maxrss > 0,
	    ru.ru_utime.tv_sec >= 0 && ru.ru_utime.tv_usec >= 0);
	errno = 0;
	r = (int)wait4(pid, &st, 0, NULL);
	emit("c202.wait.echild r=%d errno=%d", r, errno);
	pid = fork();
	if (pid == 0) {
		pause();
		_exit(0);
	}
	kill(pid, SIGSTOP);
	st = 0;
	r = (int)wait4(pid, &st, WUNTRACED, NULL);
	emit("c202.wait.stopped same=%d stopped=%d sig=%d", r == pid,
	    WIFSTOPPED(st), WIFSTOPPED(st) ? WSTOPSIG(st) : -1);
	kill(pid, SIGKILL);
	st = 0;
	r = (int)wait4(pid, &st, 0, NULL);
	emit("c202.wait.killed same=%d signaled=%d sig=%d", r == pid,
	    WIFSIGNALED(st), WIFSIGNALED(st) ? WTERMSIG(st) : -1);
	pid = fork();
	if (pid == 0) {
		_exit(3);
	}
	{
		siginfo_t si;

		memset(&si, 0, sizeof(si));
		errno = 0;
		r = waitid(P_PID, (id_t)pid, &si, WEXITED | WNOWAIT);
		emit("c202.wait.waitid_nowait r=%d errno=%d code=%d status=%d",
		    r, errno, si.si_code, si.si_status);
		memset(&si, 0, sizeof(si));
		r = waitid(P_PID, (id_t)pid, &si, WEXITED);
		emit("c202.wait.waitid r=%d code=%d status=%d", r,
		    si.si_code, si.si_status);
	}
}

static void
case_c202_rlimits(void)
{
	struct rlimit rl, old;
	rlim_t want;
	int r;

	errno = 0;
	r = getrlimit(RLIMIT_NOFILE, &rl);
	emit("c202.rlim.nofile r=%d cur_le_max=%d cur_pos=%d", r,
	    rl.rlim_cur <= rl.rlim_max, rl.rlim_cur > 2);
	errno = 0;
	r = getrlimit((int)12345, &rl);
	emit("c202.rlim.bad r=%d errno=%d", r, errno);
	getrlimit(RLIMIT_CORE, &old);
	rl = old;
	rl.rlim_cur = 0;
	errno = 0;
	r = setrlimit(RLIMIT_CORE, &rl);
	emit("c202.rlim.core0 r=%d errno=%d", r, errno);
	rl.rlim_cur = old.rlim_cur;
	setrlimit(RLIMIT_CORE, &rl);
	getrlimit(RLIMIT_NOFILE, &old);
	rl = old;
	want = old.rlim_cur < 256 ? old.rlim_cur : 256;
	rl.rlim_cur = want;
	errno = 0;
	r = setrlimit(RLIMIT_NOFILE, &rl);
	emit("c202.rlim.nofile_lower r=%d errno=%d", r, errno);
	rl.rlim_cur = old.rlim_cur;
	setrlimit(RLIMIT_NOFILE, &rl);
	getrlimit(RLIMIT_NOFILE, &rl);
	rl.rlim_cur = rl.rlim_max == RLIM_INFINITY ? RLIM_INFINITY :
	    rl.rlim_max + 1;
	if (rl.rlim_cur != RLIM_INFINITY) {
		errno = 0;
		r = setrlimit(RLIMIT_NOFILE, &rl);
		emit("c202.rlim.soft_gt_hard r=%d errno=%d", r, errno);
	}
	getrlimit(RLIMIT_STACK, &rl);
	emit("c202.rlim.stack cur_pos=%d max_inf=%d", rl.rlim_cur > 0,
	    rl.rlim_max == RLIM_INFINITY);
	getrlimit(RLIMIT_AS, &rl);
	emit("c202.rlim.as inf=%d", rl.rlim_cur == RLIM_INFINITY);
}

static void
case_c202_rusage(void)
{
	struct rusage ru;
	pid_t pid;
	int r;
	volatile int i;

	memset(&ru, 0, sizeof(ru));
	errno = 0;
	r = getrusage(RUSAGE_SELF, &ru);
	emit("c202.rusage.self r=%d maxrss_pos=%d utime_ok=%d", r,
	    ru.ru_maxrss > 0,
	    ru.ru_utime.tv_sec >= 0 && ru.ru_utime.tv_usec >= 0 &&
	    ru.ru_utime.tv_usec < 1000000);
	memset(&ru, 0, sizeof(ru));
#ifdef RUSAGE_THREAD
	errno = 0;
	r = getrusage(RUSAGE_THREAD, &ru);
	emit("c202.rusage.thread r=%d errno=%d usec_ok=%d", r, errno,
	    ru.ru_utime.tv_usec >= 0 && ru.ru_utime.tv_usec < 1000000);
#else
	emit("c202.rusage.thread missing");
#endif
	for (i = 0; i < 100000; i++) {
	}
	pid = fork();
	if (pid == 0) {
		for (i = 0; i < 1000000; i++) {
		}
		_exit(0);
	}
	waitpid(pid, NULL, 0);
	memset(&ru, 0, sizeof(ru));
	r = getrusage(RUSAGE_CHILDREN, &ru);
	emit("c202.rusage.children r=%d utime_ok=%d", r,
	    ru.ru_utime.tv_usec >= 0 && ru.ru_utime.tv_usec < 1000000);
	errno = 0;
	r = getrusage((int)99, &ru);
	emit("c202.rusage.bad r=%d errno=%d", r, errno);
}

static void
case_c202_ofd(void)
{
	struct flock fl;
	int fd1, fd2, fd3, r;

	case_dir("c202ofd");
	write_file("lock", "x", 0644);
	fd1 = open("lock", O_RDWR);
	fd2 = open("lock", O_RDWR);
	fd3 = dup(fd1);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	errno = 0;
	r = fcntl(fd1, F_OFD_SETLK, &fl);
	emit("c202.ofd.setlk r=%d errno=%d", r, errno);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	errno = 0;
	r = fcntl(fd2, F_OFD_GETLK, &fl);
	emit("c202.ofd.getlk_conflict r=%d type=%d errno=%d", r,
	    (int)fl.l_type, errno);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	errno = 0;
	r = fcntl(fd2, F_OFD_SETLK, &fl);
	emit("c202.ofd.setlk_conflict r=%d errno=%d", r, errno);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_RDLCK;
	fl.l_whence = SEEK_SET;
	errno = 0;
	r = fcntl(fd3, F_OFD_SETLK, &fl);
	emit("c202.ofd.setlk_dup r=%d errno=%d", r, errno);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_UNLCK;
	fl.l_whence = SEEK_SET;
	errno = 0;
	r = fcntl(fd2, F_OFD_SETLK, &fl);
	emit("c202.ofd.unlock_other r=%d errno=%d", r, errno);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_UNLCK;
	fl.l_whence = SEEK_SET;
	r = fcntl(fd1, F_OFD_SETLK, &fl);
	emit("c202.ofd.unlock r=%d", r);
	r = fcntl(fd1, F_SETNOSIGPIPE, 1);
	emit("c202.ofd.setnosigpipe r=%d get=%d", r,
	    fcntl(fd1, F_GETNOSIGPIPE));
	emit("c202.ofd.getown=%d", fcntl(fd1, F_GETOWN));
	close(fd1);
	close(fd2);
	close(fd3);
}

static void
case_c202_sockmsg(void)
{
	int sv[2], fd, got = -1, r;
	char b[16], cbuf[CMSG_SPACE(sizeof(int))];
	struct iovec iov;
	struct msghdr mh;
	struct cmsghdr *cm;
	struct stat sb;
	char path[PATH_MAX];

	case_dir("c202sock");
	write_file("s", "z", 0644);
	fd = open("s", O_RDONLY);
	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	memset(cbuf, 0, sizeof(cbuf));
	memset(&mh, 0, sizeof(mh));
	iov.iov_base = (void *)"A";
	iov.iov_len = 1;
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = cbuf;
	mh.msg_controllen = sizeof(cbuf);
	cm = CMSG_FIRSTHDR(&mh);
	cm->cmsg_level = SOL_SOCKET;
	cm->cmsg_type = SCM_RIGHTS;
	cm->cmsg_len = CMSG_LEN(sizeof(int));
	memcpy(CMSG_DATA(cm), &fd, sizeof(fd));
	r = (int)sendmsg(sv[0], &mh, 0);
	emit("c202.sockmsg.send_fd r=%d", r);
	memset(b, 0, sizeof(b));
	memset(cbuf, 0, sizeof(cbuf));
	memset(&mh, 0, sizeof(mh));
	iov.iov_base = b;
	iov.iov_len = sizeof(b);
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = cbuf;
	mh.msg_controllen = 4;
	r = (int)recvmsg(sv[1], &mh, 0);
	emit("c202.sockmsg.recv_ctrunc r=%d ctrunc=%d data=%c", r,
	    (mh.msg_flags & MSG_CTRUNC) != 0, b[0]);
	memset(cbuf, 0, sizeof(cbuf));
	memset(&mh, 0, sizeof(mh));
	iov.iov_base = b;
	iov.iov_len = sizeof(b);
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = cbuf;
	mh.msg_controllen = sizeof(cbuf);
	r = (int)recvmsg(sv[1], &mh, 0);
	cm = CMSG_FIRSTHDR(&mh);
	if (cm != NULL && cm->cmsg_len >= CMSG_LEN(sizeof(int))) {
		memcpy(&got, CMSG_DATA(cm), sizeof(got));
	}
	memset(&sb, 0, sizeof(sb));
	emit("c202.sockmsg.recv_fd r=%d got=%d isreg=%d", r, got >= 0,
	    got >= 0 && fstat(got, &sb) == 0 && S_ISREG(sb.st_mode));
	if (got >= 0) {
		close(got);
	}
	write(sv[0], "hello", 5);
	memset(b, 0, sizeof(b));
	r = (int)recv(sv[1], b, 2, MSG_PEEK);
	emit("c202.sockmsg.peek r=%d data=%.2s", r, b);
	r = (int)recv(sv[1], b, 2, 0);
	emit("c202.sockmsg.after_peek r=%d data=%.2s", r, b);
	errno = 0;
	r = (int)recv(sv[1], b, 1, MSG_DONTWAIT);
	emit("c202.sockmsg.dontwait r=%d errno=%d", r, errno);
	close(sv[1]);
	errno = 0;
	r = (int)send(sv[0], "x", 1, MSG_NOSIGNAL);
	emit("c202.sockmsg.epipe r=%d errno=%d", r, errno);
	close(sv[0]);
	close(fd);
	(void)path;
}

static void
case_c202_machmsg(void)
{
	mach_port_t p, set;
	mach_msg_return_t mr;
	mach_msg_header_t *hdr;
	char buf[sizeof(mach_msg_header_t) + 16];
	kern_return_t kr;
	mach_msg_timeout_t to = 200;

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &p);
	emit("c202.mach.alloc kr=%d", kr);
	if (kr != KERN_SUCCESS) {
		return;
	}
	hdr = (mach_msg_header_t *)buf;
	memset(buf, 0, sizeof(buf));
	hdr->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
	hdr->msgh_remote_port = p;
	hdr->msgh_local_port = MACH_PORT_NULL;
	hdr->msgh_size = sizeof(mach_msg_header_t);
	mr = mach_msg(hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
	    sizeof(mach_msg_header_t), 0, MACH_PORT_NULL, to,
	    MACH_PORT_NULL);
	emit("c202.mach.send mr=%d", mr);
	memset(buf, 0, sizeof(buf));
	mr = mach_msg((mach_msg_header_t *)buf,
	    MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(mach_msg_header_t), p,
	    to, MACH_PORT_NULL);
	emit("c202.mach.recv mr=%d", mr);
	hdr = (mach_msg_header_t *)buf;
	memset(buf, 0, sizeof(buf));
	hdr->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
	hdr->msgh_remote_port = p;
	hdr->msgh_size = sizeof(mach_msg_header_t);
	mr = mach_msg(hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
	    sizeof(mach_msg_header_t), 0, MACH_PORT_NULL, to,
	    MACH_PORT_NULL);
	memset(buf, 0, sizeof(buf));
	mr = mach_msg((mach_msg_header_t *)buf,
	    MACH_RCV_MSG | MACH_RCV_LARGE | MACH_RCV_TIMEOUT, 0,
	    sizeof(mach_msg_header_t) - 1, p, to, MACH_PORT_NULL);
	emit("c202.mach.too_large mr=%d", mr);
	mach_msg((mach_msg_header_t *)buf, MACH_RCV_MSG, 0, sizeof(buf), p,
	    to, MACH_PORT_NULL);
	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET,
	    &set);
	emit("c202.mach.portset_alloc kr=%d", kr);
	kr = mach_port_insert_member(mach_task_self(), p, set);
	emit("c202.mach.portset_insert kr=%d", kr);
	kr = mach_port_extract_member(mach_task_self(), p, set);
	emit("c202.mach.portset_extract kr=%d", kr);
	kr = mach_port_mod_refs(mach_task_self(), p, MACH_PORT_RIGHT_RECEIVE,
	    -1);
	emit("c202.mach.dealloc kr=%d", kr);
}

static void
case_c202_spawnattr(void)
{
	posix_spawnattr_t attr;
	posix_spawn_file_actions_t fa;
	pid_t pid;
	int st, r, fd;
	sigset_t mask;
	char exe[PATH_MAX];
	uint32_t sz = sizeof(exe);
	char *cargv[] = { exe, "--child-maskcheck", NULL };

	_NSGetExecutablePath(exe, &sz);
	r = posix_spawnattr_init(&attr);
	sigemptyset(&mask);
	sigaddset(&mask, SIGUSR1);
	posix_spawnattr_setsigmask(&attr, &mask);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGMASK);
	fd = open("spawnmask.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, fd, 1);
	posix_spawn_file_actions_addclose(&fa, fd);
	st = 0;
	r = posix_spawn(&pid, exe, &fa, &attr, cargv, environ);
	close(fd);
	waitpid(pid, &st, 0);
	emit("c202.spawn.mask spawn=%d exited=%d", r,
	    WIFEXITED(st) && WEXITSTATUS(st) == 0);
	emit("c202.spawn.mask_out blk1=%d", file_eq("spawnmask.txt",
	    "blk1=1 blk2=0 ign1=0 dfl1=1 dfl2=1 pgrp_self=1\n"));
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&attr);

	r = posix_spawnattr_init(&attr);
	posix_spawnattr_setsigdefault(&attr, &mask);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGDEF);
	fd = open("spawndef.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, fd, 1);
	posix_spawn_file_actions_addclose(&fa, fd);
	st = 0;
	r = posix_spawn(&pid, exe, &fa, &attr, cargv, environ);
	close(fd);
	waitpid(pid, &st, 0);
	emit("c202.spawn.def spawn=%d exited=%d", r,
	    WIFEXITED(st) && WEXITSTATUS(st) == 0);
	emit("c202.spawn.def_out blk1=%d", file_eq("spawndef.txt",
	    "blk1=0 blk2=0 ign1=0 dfl1=1 dfl2=1 pgrp_self=1\n"));
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&attr);

	{
		char *sargv[] = { "/bin/sh", "-c", "echo hi", NULL };

		posix_spawn_file_actions_init(&fa);
		posix_spawn_file_actions_addopen(&fa, 9, "spawnopen.txt",
		    O_WRONLY | O_CREAT | O_TRUNC, 0644);
		posix_spawn_file_actions_adddup2(&fa, 9, 1);
		posix_spawn_file_actions_addclose(&fa, 9);
		st = 0;
		r = posix_spawn(&pid, "/bin/sh", &fa, NULL, sargv, environ);
		waitpid(pid, &st, 0);
		emit("c202.spawn.open spawn=%d exited=%d out=%d", r,
		    WIFEXITED(st) && WEXITSTATUS(st) == 0,
		    file_eq("spawnopen.txt", "hi\n"));
		posix_spawn_file_actions_destroy(&fa);
	}
}

static void
case_c202_sem(void)
{
	sem_t s;
	sem_t *ns;
	pid_t pid;
	int v, r, st;

	v = -999;
	r = sem_init(&s, 0, 2);
	emit("c202.sem.init r=%d errno=%d", r, errno);
	sem_getvalue(&s, &v);
	emit("c202.sem.init_value v=%d", v);
	r = sem_trywait(&s);
	sem_getvalue(&s, &v);
	emit("c202.sem.trywait r=%d v=%d", r, v);
	r = sem_wait(&s);
	sem_getvalue(&s, &v);
	emit("c202.sem.wait r=%d v=%d", r, v);
	errno = 0;
	r = sem_trywait(&s);
	emit("c202.sem.trywait_empty r=%d errno=%d", r, errno);
	r = sem_post(&s);
	emit("c202.sem.post r=%d", r);
	r = sem_destroy(&s);
	emit("c202.sem.destroy r=%d", r);
	errno = 0;
	r = sem_post(&s);
	emit("c202.sem.post_destroy r=%d errno=%d", r, errno);

	sem_init(&s, 0, 0);
	pid = fork();
	if (pid == 0) {
		sem_wait(&s);
		_exit(0);
	}
	sem_post(&s);
	st = 0;
	r = (int)waitpid(pid, &st, 0);
	emit("c202.sem.crossproc same=%d exited=%d", r == pid,
	    WIFEXITED(st) && WEXITSTATUS(st) == 0);
	sem_destroy(&s);

	sem_unlink("/c202sem");
	errno = 0;
	ns = sem_open("/c202sem", O_CREAT | O_EXCL, 0644, 1);
	emit("c202.sem.named open=%d errno=%d", ns != SEM_FAILED, errno);
	if (ns != SEM_FAILED) {
		sem_getvalue(ns, &v);
		emit("c202.sem.named_value v=%d", v);
		sem_close(ns);
	}
	sem_unlink("/c202sem");
}

static void
case_c202_clock(void)
{
	struct timespec ts, ts2, res, rem;
	struct timeval tv;
	struct sigaction sa;
	int r;

	errno = 0;
	r = clock_getres(CLOCK_MONOTONIC, &res);
	emit("c202.clock.getres r=%d pos=%d errno=%d", r,
	    res.tv_sec >= 0 && res.tv_nsec > 0, errno);
	errno = 0;
	r = clock_gettime((clockid_t)12345, &ts);
	emit("c202.clock.bad r=%d errno=%d", r, errno);
	r = clock_gettime(CLOCK_REALTIME, &ts);
	gettimeofday(&tv, NULL);
	emit("c202.clock.realtime r=%d close=%d", r,
	    ts.tv_sec - tv.tv_sec <= 2 && tv.tv_sec - ts.tv_sec <= 2);
	r = clock_gettime(CLOCK_MONOTONIC, &ts);
	clock_gettime(CLOCK_MONOTONIC, &ts2);
	emit("c202.clock.mono_monotonic=%d",
	    (ts2.tv_sec > ts.tv_sec) ||
	    (ts2.tv_sec == ts.tv_sec && ts2.tv_nsec >= ts.tv_nsec));
	emit("c202.clock.mono_nonneg=%d", ts.tv_sec >= 0);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c202_noop_handler;
	sa.sa_flags = 0;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGALRM, &sa, NULL);
	alarm(1);
	ts.tv_sec = 5;
	ts.tv_nsec = 0;
	memset(&rem, 0, sizeof(rem));
	errno = 0;
	r = nanosleep(&ts, &rem);
	emit("c202.clock.nanosleep_eintr r=%d errno=%d rem_pos=%d", r, errno,
	    rem.tv_sec > 0 || rem.tv_nsec > 0);
	alarm(0);
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000000;
	errno = 0;
	r = nanosleep(&ts, NULL);
	emit("c202.clock.nanosleep_bad r=%d errno=%d", r, errno);
}

static void
case_c202_procinfo3(void)
{
	int (*pi)(int, int, uint64_t, void *, int);
	struct proc_taskinfo ti;
	struct proc_vnodepathinfo vi;
	struct proc_workqueueinfo wq;
	char buf[4096];
	int n;

	pi = (int (*)(int, int, uint64_t, void *, int))sym("proc_pidinfo");
	if (pi == NULL) {
		emit("c202.procinfo.missing");
		return;
	}
	memset(&ti, 0, sizeof(ti));
	n = pi(getpid(), PROC_PIDTASKINFO, 0, &ti, sizeof(ti));
	emit("c202.procinfo.taskinfo n_eq=%d rss_pos=%d",
	    n == (int)sizeof(ti), ti.pti_resident_size > 0);
	memset(&vi, 0, sizeof(vi));
	n = pi(getpid(), PROC_PIDVNODEPATHINFO, 0, &vi, sizeof(vi));
	emit("c202.procinfo.vnode n_eq=%d cwd_abs=%d",
	    n == (int)sizeof(vi), vi.pvi_cdir.vip_path[0] == '/');
	n = pi(getpid(), PROC_PIDLISTFDS, 0, buf, sizeof(buf));
	emit("c202.procinfo.listfds n_pos=%d mod=%d", n > 0,
	    n > 0 ? n % (int)sizeof(struct proc_fdinfo) : -1);
	n = pi(getpid(), PROC_PIDLISTTHREADS, 0, buf, sizeof(buf));
	emit("c202.procinfo.listthreads n_pos=%d mod=%d", n > 0,
	    n > 0 ? n % (int)sizeof(uint64_t) : -1);
	memset(&wq, 0, sizeof(wq));
	n = pi(getpid(), PROC_PIDWORKQUEUEINFO, 0, &wq, sizeof(wq));
	emit("c202.procinfo.wq n_eq=%d", n == (int)sizeof(wq));
	errno = 0;
	n = pi(getpid(), 0x7fffff00, 0, buf, sizeof(buf));
	emit("c202.procinfo.bad n=%d errno=%d", n, errno);
}

/* C206 new groups: fd sync/truncate/seek/flock, open-flag corners,
 * mach_vm_*, SA_SIGINFO/ucontext, proc_info trunc/flavors, renamex_np/
 * exchangedata edges, EVFILT_VNODE notes, dirent, mlock/mincore,
 * pthread edges, posix_spawn inherit. */

static volatile sig_atomic_t g_c206_siginfo_code = -999;
static volatile sig_atomic_t g_c206_siginfo_signo = -999;
static volatile sig_atomic_t g_c206_sig_is_self = -1;
static volatile sig_atomic_t g_c206_ctx_flag = 0;
static ucontext_t g_c206_ctx_main, g_c206_ctx_work;
static char g_c206_ctx_stack[16384];

static void
c206_siginfo_handler(int sig, siginfo_t *si, void *uc)
{
	(void)uc;
	g_c206_siginfo_signo = sig;
	g_c206_siginfo_code = si != NULL ? si->si_code : -998;
	g_c206_sig_is_self = (si != NULL && si->si_pid == getpid());
}

static void
c206_ctx_func(void)
{
	g_c206_ctx_flag = 1;
}

static void *
c206_pthread_ret42(void *arg)
{
	(void)arg;
	return (void *)42;
}

static void
case_c206_fd_sync(void)
{
	int fd, fd2, r;
	struct stat st;
	char c;

	case_dir("c206fd");
	if (write_file("f", "0123456789", 0644) != 0) {
		emit("c206.fd.create errno=%d", errno);
		return;
	}
	fd = open("f", O_RDWR);
	emit("c206.fd.fsync r=%d", fsync(fd));
	errno = 0;
	r = lseek(fd, 0, SEEK_END);
	emit("c206.fd.seek_end r=%lld", (long long)r);
	errno = 0;
	r = (int)lseek(fd, -100, SEEK_CUR);
	emit("c206.fd.seek_before0 r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)lseek(fd, -1, SEEK_SET);
	emit("c206.fd.seek_neg r=%d errno=%d", r, errno);
	r = ftruncate(fd, 6);
	stat("f", &st);
	emit("c206.fd.trunc_shrink r=%d size=%lld", r, (long long)st.st_size);
	r = ftruncate(fd, 9);
	stat("f", &st);
	c = '?';
	if (pread(fd, &c, 1, 7) == 1) {
		/* grown byte must read zero */
	}
	emit("c206.fd.trunc_grow r=%d size=%lld zero=%d", r,
	    (long long)st.st_size, c == '\0');
	errno = 0;
	r = ftruncate(fd, -1);
	emit("c206.fd.trunc_neg r=%d errno=%d", r, errno);
	fd2 = open("f", O_RDONLY);
	errno = 0;
	r = ftruncate(fd2, 3);
	emit("c206.fd.trunc_rdonly r=%d errno=%d", r, errno);
	close(fd2);
	emit("c206.fd.fsync_bad r=%d", fsync(-1));
	r = flock(fd, LOCK_EX | LOCK_NB);
	emit("c206.fd.flock_ex r=%d", r);
	fd2 = open("f", O_RDWR);
	errno = 0;
	r = flock(fd2, LOCK_EX | LOCK_NB);
	emit("c206.fd.flock_conflict r=%d errno=%d", r, errno);
	r = flock(fd2, LOCK_SH | LOCK_NB);
	emit("c206.fd.flock_sh_conflict r=%d errno=%d", r, errno);
	flock(fd, LOCK_UN);
	r = flock(fd2, LOCK_EX | LOCK_NB);
	emit("c206.fd.flock_after_unlock r=%d", r);
	flock(fd2, LOCK_UN);
	close(fd2);
	errno = 0;
	r = flock(-1, LOCK_EX);
	emit("c206.fd.flock_badfd r=%d errno=%d", r, errno);
	close(fd);
	fd = open(".", O_RDONLY);
	emit("c206.fd.fsync_dir r=%d errno=%d", fsync(fd), errno);
	close(fd);
}

static void
case_c206_open2(void)
{
	int fd, r;
	char buf[64];
	struct stat st;
	ssize_t n;

	case_dir("c206open");
	write_file("tgt", "DATA", 0644);
	symlink("tgt", "lnk");
	fd = open("lnk", O_SYMLINK | O_RDONLY);
	if (fd >= 0) {
		memset(buf, 0, sizeof(buf));
		n = read(fd, buf, sizeof(buf) - 1);
		emit("c206.open.symlink_read n=%lld eq=%d", (long long)n,
		    strcmp(buf, "tgt") == 0);
		close(fd);
	} else {
		emit("c206.open.symlink_read errno=%d", errno);
	}
	errno = 0;
	fd = open("lnk", O_NOFOLLOW | O_RDONLY);
	emit("c206.open.nofollow_link fd_ge0=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		close(fd);
	}
	errno = 0;
	fd = open("lnk", O_EVTONLY);
	emit("c206.open.evtonly_link fd_ge0=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		memset(buf, 0, sizeof(buf));
		errno = 0;
		n = read(fd, buf, 4);
		emit("c206.open.evtonly_read n=%lld errno=%d", (long long)n, errno);
		close(fd);
	}
	fd = open("tgt", O_EVTONLY);
	if (fd >= 0) {
		errno = 0;
		r = (int)write(fd, "x", 1);
		emit("c206.open.evtonly_write r=%d errno=%d", r, errno);
		close(fd);
	} else {
		emit("c206.open.evtonly_file errno=%d", errno);
	}
	errno = 0;
	fd = open(".", O_RDWR);
	emit("c206.open.dir_rdwr fd_ge0=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		close(fd);
	}
	fd = open("app", O_CREAT | O_RDWR | O_APPEND, 0600);
	if (fd >= 0) {
		fstat(fd, &st);
		emit("c206.open.create_mode m=%o", (unsigned)(st.st_mode & 0777));
		write(fd, "AB", 2);
		lseek(fd, 0, SEEK_SET);
		write(fd, "C", 1);
		close(fd);
		emit("c206.open.append_data eq=%d", file_eq("app", "ABC"));
	} else {
		emit("c206.open.create errno=%d", errno);
	}
	fd = openat(AT_FDCWD, "missing_xyz", O_RDONLY);
	emit("c206.open.openat_missing fd=%d errno=%d", fd, errno);
}

static void
case_c206_machvm(void)
{
	mach_vm_address_t addr = 0;
	mach_vm_size_t sz = 0;
	vm_offset_t data = 0;
	vm_size_t dsz = 0;
	kern_return_t kr;

	kr = mach_vm_allocate(mach_task_self(), &addr, 8192, VM_FLAGS_ANYWHERE);
	emit("c206.mvm.alloc kr0=%d aligned=%d nz=%d", kr == KERN_SUCCESS,
	    addr % 4096 == 0, addr != 0);
	if (kr != KERN_SUCCESS) {
		return;
	}
	kr = mach_vm_write(mach_task_self(), addr, (vm_offset_t)"ABCD", 4);
	emit("c206.mvm.write kr0=%d", kr == KERN_SUCCESS);
	{
		char rbuf[16];
		mach_vm_address_t dst = (mach_vm_address_t)rbuf;
		mach_vm_size_t osz = 0;

		memset(rbuf, 0, sizeof(rbuf));
		kr = mach_vm_read_overwrite(mach_task_self(), addr, 4, dst, &osz);
		emit("c206.mvm.read_over kr0=%d sz=%llu eq=%d",
		    kr == KERN_SUCCESS, (unsigned long long)osz,
		    kr == KERN_SUCCESS && osz == 4 &&
		    memcmp(rbuf, "ABCD", 4) == 0);
	}
	kr = mach_vm_protect(mach_task_self(), addr, 8192, FALSE,
	    VM_PROT_READ);
	emit("c206.mvm.protect_ro kr0=%d", kr == KERN_SUCCESS);
	kr = mach_vm_write(mach_task_self(), addr, (vm_offset_t)"Z", 1);
	emit("c206.mvm.write_ro kr0=%d kr=%d", kr == KERN_SUCCESS, (int)kr);
	kr = mach_vm_protect(mach_task_self(), addr, 8192, FALSE,
	    VM_PROT_READ | VM_PROT_WRITE);
	emit("c206.mvm.protect_rw kr0=%d", kr == KERN_SUCCESS);
	{
		mach_msg_type_number_t dcnt = 0;

		kr = mach_vm_read(mach_task_self(), 0, 4096, &data, &dcnt);
		dsz = dcnt;
	}
	emit("c206.mvm.read_unmapped kr0=%d", kr == KERN_SUCCESS);
	if (data != 0) {
		vm_deallocate(mach_task_self(), data, dsz);
	}
	(void)sz;
	kr = mach_vm_deallocate(mach_task_self(), addr, 8192);
	emit("c206.mvm.dealloc kr0=%d", kr == KERN_SUCCESS);
	kr = mach_vm_deallocate(mach_task_self(), addr, 8192);
	emit("c206.mvm.dealloc_twice kr0=%d", kr == KERN_SUCCESS);
}

static void
case_c206_signal2(void)
{
	struct sigaction sa, old;
	sigset_t set, pend;
	stack_t ss;
	int r;

	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = c206_siginfo_handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_SIGINFO;
	r = sigaction(SIGUSR1, &sa, &old);
	emit("c206.sig.siginfo_install r=%d", r);
	g_c206_siginfo_code = -999;
	g_c206_siginfo_signo = -999;
	g_c206_sig_is_self = -1;
	kill(getpid(), SIGUSR1);
	emit("c206.sig.siginfo signo_eq=%d code=%d self=%d",
	    g_c206_siginfo_signo == SIGUSR1,
	    (int)g_c206_siginfo_code, (int)g_c206_sig_is_self);
	sigaction(SIGUSR1, &old, NULL);
	memset(&ss, 0, sizeof(ss));
	ss.ss_sp = g_c206_ctx_stack;
	ss.ss_size = 1;
	errno = 0;
	r = sigaltstack(&ss, NULL);
	emit("c206.sig.altstack_tiny r=%d errno=%d", r, errno);
	sigemptyset(&set);
	sigaddset(&set, SIGUSR2);
	sigprocmask(SIG_BLOCK, &set, NULL);
	kill(getpid(), SIGUSR2);
	sigpending(&pend);
	emit("c206.sig.pending_blocked p=%d", sigismember(&pend, SIGUSR2) == 1);
	sigprocmask(SIG_UNBLOCK, &set, NULL);
	r = getcontext(&g_c206_ctx_main);
	emit("c206.sig.getcontext r=%d", r);
	g_c206_ctx_flag = 0;
	g_c206_ctx_work.uc_link = &g_c206_ctx_main;
	g_c206_ctx_work.uc_stack.ss_sp = g_c206_ctx_stack;
	g_c206_ctx_work.uc_stack.ss_size = sizeof(g_c206_ctx_stack);
	g_c206_ctx_work.uc_stack.ss_flags = 0;
	makecontext(&g_c206_ctx_work, c206_ctx_func, 0);
	r = swapcontext(&g_c206_ctx_main, &g_c206_ctx_work);
	emit("c206.sig.swapcontext r=%d ran=%d", r, (int)g_c206_ctx_flag);
}

static void
case_c206_procinfo4(void)
{
	char buf[1024];
	struct proc_archinfo ai;
	struct rusage_info_v0 ru;
	int r;
	pid_t self = getpid();

	memset(buf, 0, sizeof(buf));
	r = proc_pidinfo(self, PROC_PIDPATHINFO, 0, buf, 4);
	emit("c206.proc.pathinfo_trunc r=%d", r);
	memset(buf, 0, sizeof(buf));
	r = proc_pidinfo(self, PROC_PIDPATHINFO, 0, buf, sizeof(buf));
	emit("c206.proc.pathinfo r=%d slash=%d", r,
	    r > 0 && buf[0] == '/');
	r = proc_pidinfo(self, PROC_PIDTBSDINFO, 0, buf, 4);
	emit("c206.proc.tbsd_trunc r=%d", r);
	memset(&ai, 0, sizeof(ai));
	r = proc_pidinfo(self, PROC_PIDARCHINFO, 0, &ai, sizeof(ai));
	emit("c206.proc.archinfo r=%d cpu_type=%d", r, (int)ai.p_cputype);
	memset(&ru, 0, sizeof(ru));
	r = proc_pid_rusage(self, RUSAGE_INFO_V0, (rusage_info_t)&ru);
	emit("c206.proc.rusage_v0 r=%d", r);
	r = proc_pidinfo(self, PROC_PIDTHREADID64INFO, 0, buf, sizeof(buf));
	emit("c206.proc.threadid64 r_ge0=%d", r >= 0);
	r = proc_pidinfo(self, PROC_PIDTHREADPATHINFO, 0, buf, sizeof(buf));
	emit("c206.proc.threadpathinfo0 r_ge0=%d", r >= 0);
	r = (int)proc_listallpids(buf, 1);
	emit("c206.proc.listall_trunc r=%d", r);
	r = (int)getpgrp();
	emit("c206.proc.getpgrp_self gt0=%d", r > 0);
}

static void
case_c206_renamex2(void)
{
	int dfd, r;

	case_dir("c206ren");
	write_file("a", "AAA", 0644);
	write_file("b", "BBB", 0644);
	mkdir("d", 0700);
	errno = 0;
	r = renamex_np("a", "b", RENAME_EXCL);
	emit("c206.ren.excl_existing r=%d errno=%d eq=%d", r, errno,
	    file_eq("a", "AAA") && file_eq("b", "BBB"));
	errno = 0;
	r = exchangedata("a", "b", 0);
	emit("c206.ren.exchangedata r=%d errno=%d swapped=%d", r, errno,
	    file_eq("a", "BBB") && file_eq("b", "AAA"));
	errno = 0;
	r = exchangedata("a", "missing_xyz", 0);
	emit("c206.ren.exchange_missing r=%d errno=%d", r, errno);
	errno = 0;
	r = exchangedata("a", "d", 0);
	emit("c206.ren.exchange_dir r=%d errno=%d", r, errno);
	{
		char before[8];

		memset(before, 0, sizeof(before));
		{
			int tfd = open("a", O_RDONLY);
			if (tfd >= 0) {
				(void)read(tfd, before, sizeof(before) - 1);
				close(tfd);
			}
		}
		errno = 0;
		r = exchangedata("a", "a", 0);
		emit("c206.ren.exchange_same r=%d errno=%d unchanged=%d", r, errno,
		    file_eq("a", before));
	}
	dfd = open(".", O_RDONLY);
	errno = 0;
	r = renameatx_np(dfd, "a", dfd, "c", RENAME_SWAP);
	emit("c206.ren.renameatx_swap r=%d errno=%d", r, errno);
	close(dfd);
	errno = 0;
	r = renamex_np("a", "d", 0);
	emit("c206.ren.onto_dir r=%d errno=%d", r, errno);
	errno = 0;
	r = renamex_np("d", "b", 0);
	emit("c206.ren.dir_onto_file r=%d errno=%d", r, errno);
}

static int
c206_kq_note(unsigned note, const char *what)
{
	struct kevent kev;
	struct timespec ts;
	int kq, fd, nev;

	(void)what;
	kq = kqueue();
	fd = open("kv", O_RDWR | O_CREAT, 0644);
	if (kq < 0 || fd < 0) {
		return -1;
	}
	EV_SET(&kev, fd, EVFILT_VNODE, EV_ADD | EV_CLEAR, note, 0, NULL);
	if (kevent(kq, &kev, 1, NULL, 0, NULL) != 0) {
		close(fd);
		close(kq);
		return -2;
	}
	if (note == NOTE_ATTRIB) {
		chmod("kv", 0600);
	} else if (note == NOTE_EXTEND || note == NOTE_WRITE) {
		write(fd, "xy", 2);
	} else if (note == NOTE_LINK) {
		link("kv", "kv2");
	}
	ts.tv_sec = 0;
	ts.tv_nsec = 300000000;
	nev = kevent(kq, NULL, 0, &kev, 1, &ts);
	close(fd);
	close(kq);
	if (nev < 1) {
		return 0;
	}
	return (kev.fflags & note) != 0 ? 1 : 2;
}

static void
case_c206_kqvnode(void)
{
	case_dir("c206kq");
	write_file("kv", "q", 0644);
	emit("c206.kq.attrib seen=%d", c206_kq_note(NOTE_ATTRIB, "attrib"));
	emit("c206.kq.extend seen=%d", c206_kq_note(NOTE_EXTEND, "extend"));
	emit("c206.kq.link seen=%d", c206_kq_note(NOTE_LINK, "link"));
	emit("c206.kq.write seen=%d", c206_kq_note(NOTE_WRITE, "write"));
}

static int
c206_cmpstr(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static void
case_c206_dirent(void)
{
	DIR *d;
	struct dirent *de;
	char *names[16];
	int n, r;
	long pos;
	char first[64];

	case_dir("c206dir");
	write_file("bfile", "1", 0644);
	write_file("afile", "1", 0644);
	mkdir("mdir", 0700);
	d = opendir(".");
	if (d == NULL) {
		emit("c206.dir.open errno=%d", errno);
		return;
	}
	n = 0;
	memset(first, 0, sizeof(first));
	while ((de = readdir(d)) != NULL && n < 16) {
		if (strcmp(de->d_name, ".") == 0 ||
		    strcmp(de->d_name, "..") == 0) {
			continue;
		}
		if (n == 0) {
			snprintf(first, sizeof(first), "%s", de->d_name);
		}
		names[n++] = strdup(de->d_name);
	}
	emit("c206.dir.count n=%d", n);
	qsort(names, n, sizeof(char *), c206_cmpstr);
	emit("c206.dir.sorted first=%s last=%s", n > 0 ? names[0] : "-",
	    n > 0 ? names[n - 1] : "-");
	rewinddir(d);
	de = readdir(d);
	pos = telldir(d);
	emit("c206.dir.telldir_pos gt0=%d first_is_dot=%d", pos > 0,
	    de != NULL && strcmp(de->d_name, ".") == 0);
	seekdir(d, pos);
	de = readdir(d);
	emit("c206.dir.seekdir_next_is_dotdot=%d",
	    de != NULL && strcmp(de->d_name, "..") == 0);
	closedir(d);
	r = scandir(".", NULL, NULL, NULL);
	emit("c206.dir.scandir_nullfilter r=%d", r);
}

static void
case_c206_mlock(void)
{
	char *p;
	int r;

	p = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (p == MAP_FAILED) {
		emit("c206.lock.map errno=%d", errno);
		return;
	}
	p[0] = 'x';
	errno = 0;
	r = mlockall(0);
	emit("c206.lock.mlockall0 r=%d errno=%d", r, errno);
	emit("c206.lock.mlockall_cur r=%d", mlockall(MCL_CURRENT));
	emit("c206.lock.mlockall_fut r=%d", mlockall(MCL_FUTURE));
	emit("c206.lock.munlockall r=%d", munlockall());
	emit("c206.lock.mlock_page r=%d", mlock(p, 4096));
	{
		char vec = 0;

		r = mincore(p, 4096, &vec);
		emit("c206.lock.mincore_mapped r=%d resident=%d", r, vec & 1);
	}
	emit("c206.lock.munlock_page r=%d", munlock(p, 4096));
	{
		char vec2 = 0;
		char *gone = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
		    MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

		if (gone != MAP_FAILED) {
			munmap(gone, 4096);
			errno = 0;
			r = mincore(gone, 4096, &vec2);
			emit("c206.lock.mincore_unmapped r=%d errno=%d", r, errno);
			errno = 0;
			r = mlock(gone, 4096);
			emit("c206.lock.mlock_unmapped r=%d errno=%d", r, errno);
		} else {
			emit("c206.lock.mincore_unmapped r=-1 errno=%d", errno);
			emit("c206.lock.mlock_unmapped r=-1 errno=%d", errno);
		}
	}
	munmap(p, 4096);
}

static pthread_key_t g_c206_key;
static pthread_once_t g_c206_once = PTHREAD_ONCE_INIT;
static volatile int g_c206_once_count = 0;

static void
c206_once_fn(void)
{
	g_c206_once_count++;
}

static void
case_c206_pthread2(void)
{
	pthread_t th;
	void *ret = NULL;
	int r;

	r = pthread_create(&th, NULL, c206_pthread_ret42, NULL);
	emit("c206.thr.create r=%d", r);
	if (r == 0) {
		r = pthread_join(th, &ret);
		emit("c206.thr.join r=%d val=%d", r, ret == (void *)42);
	}
	r = pthread_create(&th, NULL, c206_pthread_ret42, NULL);
	if (r == 0) {
		pthread_detach(th);
		r = pthread_join(th, &ret);
		emit("c206.thr.join_detached r_non0=%d", r != 0);
	} else {
		emit("c206.thr.create2 r=%d", r);
	}
	pthread_once(&g_c206_once, c206_once_fn);
	pthread_once(&g_c206_once, c206_once_fn);
	emit("c206.thr.once count=%d", g_c206_once_count);
	r = pthread_key_create(&g_c206_key, NULL);
	pthread_setspecific(g_c206_key, (void *)7);
	emit("c206.thr.keycreate r=%d get7=%d", r,
	    pthread_getspecific(g_c206_key) == (void *)7);
	emit("c206.thr.equal_self=%d", pthread_equal(pthread_self(),
	    pthread_self()) != 0);
}

static void
case_c206_spawn2(void)
{
	posix_spawn_file_actions_t fa;
	char exe[PATH_MAX], buf[256], num[32];
	uint32_t sz = sizeof(exe);
	char *argv[5];
	int r, exitcode, fd, ok;

	case_dir("c206spawn");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("c206.spawn.noexe");
		return;
	}
	argv[0] = exe;
	write_file("idata", "i", 0644);
	fd = open("idata", O_RDONLY);
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	snprintf(num, sizeof(num), "%d", fd);
	argv[1] = (char *)"--child-fd";
	argv[2] = num;
	argv[3] = (char *)"0";
	argv[4] = NULL;
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "out_inh",
	    O_CREAT | O_WRONLY | O_TRUNC, 0644);
	r = posix_spawn_file_actions_addinherit_np(&fa, fd);
	emit("c206.spawn.addinherit r=%d", r);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c206.spawn.inherit r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	ok = 0;
	if (read_first_line("out_inh", buf, sizeof(buf)) == 0) {
		ok = strstr(buf, "_open=1") != NULL;
	}
	emit("c206.spawn.inherit_report ok=%d", ok);
	close(fd);
	/* Same fd without inherit stays closed in the child (cloexec). */
	fd = open("idata", O_RDONLY);
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	snprintf(num, sizeof(num), "%d", fd);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "out_noinh",
	    O_CREAT | O_WRONLY | O_TRUNC, 0644);
	r = spawn_wait(exe, &fa, NULL, argv, &exitcode);
	emit("c206.spawn.noinherit r=%d exit=%d", r, exitcode);
	posix_spawn_file_actions_destroy(&fa);
	ok = 0;
	if (read_first_line("out_noinh", buf, sizeof(buf)) == 0) {
		ok = strstr(buf, "_open=0") != NULL;
	}
	emit("c206.spawn.noinherit_report ok=%d", ok);
	close(fd);
}


/* C208 new groups: absent-API parity, cond/rwlock timed waits, named
 * semaphore edges, kevent64/PROC/VM filters, mmap corners, unix-dgram
 * and shutdown socket edges, utimensat/chflags/at-link corners, fcntl
 * rdahead/fioclex/append corners, clock/sysctl/proc flavors, mach
 * semaphore + thread suspend, spawn custom envp. */

static void
case_c208_absent(void)
{
	static const char *names[] = {
		"timer_create", "timer_gettime", "clock_nanosleep",
		"sigtimedwait", "sigwaitinfo", "sigqueue", "sem_clockwait",
		"kqueue1", "posix_fadvise", "accept4", "faccessat",
		"timespec_get", "pthread_cond_timedwait_relative_np",
		NULL
	};
	size_t i;

	for (i = 0; names[i] != NULL; i++) {
		emit("c208.absent.%s present=%d", names[i],
		    sym(names[i]) != NULL);
	}
}

static void
c208_add_ms(struct timespec *ts, long ms)
{
	ts->tv_nsec += ms * 1000000L;
	while (ts->tv_nsec >= 1000000000L) {
		ts->tv_nsec -= 1000000000L;
		ts->tv_sec++;
	}
}

static void
case_c208_condrw(void)
{
	pthread_cond_t cond;
	pthread_mutex_t mu;
	pthread_rwlock_t rw;
	pthread_mutexattr_t ma;
	pthread_mutex_t em, rm;
	struct timespec ts, rel;
	int r;

	pthread_cond_init(&cond, NULL);
	pthread_mutex_init(&mu, NULL);
	pthread_mutex_lock(&mu);
	clock_gettime(CLOCK_REALTIME, &ts);
	c208_add_ms(&ts, 200);
	r = pthread_cond_timedwait(&cond, &mu, &ts);
	emit("c208.cond.timedwait_timeout r=%d", r);
	rel.tv_sec = 0;
	rel.tv_nsec = 200000000L;
	r = pthread_cond_timedwait_relative_np(&cond, &mu, &rel);
	emit("c208.cond.timedwait_rel_timeout r=%d", r);
	pthread_cond_signal(&cond);
	clock_gettime(CLOCK_REALTIME, &ts);
	c208_add_ms(&ts, 200);
	r = pthread_cond_timedwait(&cond, &mu, &ts);
	emit("c208.cond.signal_lost_timeout r=%d", r);
	pthread_mutex_unlock(&mu);
	pthread_cond_destroy(&cond);
	pthread_mutex_destroy(&mu);

	pthread_rwlock_init(&rw, NULL);
	emit("c208.cond.rw_wrlock r=%d", pthread_rwlock_wrlock(&rw));
	emit("c208.cond.rw_tryrd_after_wr r=%d",
	    pthread_rwlock_tryrdlock(&rw));
	emit("c208.cond.rw_trywr_after_wr r=%d",
	    pthread_rwlock_trywrlock(&rw));
	pthread_rwlock_unlock(&rw);
	emit("c208.cond.rw_rdlock r=%d", pthread_rwlock_rdlock(&rw));
	emit("c208.cond.rw_trywr_after_rd r=%d",
	    pthread_rwlock_trywrlock(&rw));
	emit("c208.cond.rw_tryrd_after_rd r=%d",
	    pthread_rwlock_tryrdlock(&rw));
	pthread_rwlock_unlock(&rw);
	pthread_rwlock_unlock(&rw);
	pthread_rwlock_destroy(&rw);

	pthread_mutexattr_init(&ma);
	pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_ERRORCHECK);
	pthread_mutex_init(&em, &ma);
	emit("c208.cond.ec_lock r=%d", pthread_mutex_lock(&em));
	emit("c208.cond.ec_trylock_self r=%d", pthread_mutex_trylock(&em));
	emit("c208.cond.ec_unlock r=%d", pthread_mutex_unlock(&em));
	emit("c208.cond.ec_trylock_again r=%d", pthread_mutex_trylock(&em));
	pthread_mutex_unlock(&em);
	pthread_mutex_destroy(&em);
	pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(&rm, &ma);
	r = pthread_mutex_lock(&rm);
	r |= pthread_mutex_lock(&rm);
	emit("c208.cond.rec_double_lock r0=%d", r == 0);
	pthread_mutex_unlock(&rm);
	emit("c208.cond.rec_unlock_inner r=%d", pthread_mutex_unlock(&rm));
	pthread_mutex_destroy(&rm);
	pthread_mutexattr_destroy(&ma);
}

static void
case_c208_semtime(void)
{
	sem_t s, *ns, *ns2;
	char longname[280];
	int r, v;

	errno = 0;
	r = sem_init(&s, 1, 0);
	emit("c208.sem.pshared_init r=%d errno=%d", r, errno);
	errno = 0;
	r = sem_init(&s, 0, 0);
	emit("c208.sem.init0 r=%d errno=%d", r, errno);
	(void)v;

	sem_unlink("/c208semx");
	ns = sem_open("/c208semx", O_CREAT | O_EXCL, 0600, 1);
	emit("c208.sem.named_create ok=%d", ns != SEM_FAILED);
	if (ns == SEM_FAILED) {
		return;
	}
	errno = 0;
	ns2 = sem_open("/c208semx", O_CREAT | O_EXCL, 0600, 1);
	emit("c208.sem.named_excl failed=%d errno=%d", ns2 == SEM_FAILED,
	    errno);
	sem_post(ns);
	sem_close(ns);
	ns = sem_open("/c208semx", 0);
	emit("c208.sem.named_reopen ok=%d", ns != SEM_FAILED);
	v = -9;
	errno = 0;
	r = ns != SEM_FAILED ? sem_getvalue(ns, &v) : -99;
	emit("c208.sem.named_getvalue r=%d errno=%d v=%d", r, errno, v);
	r = ns != SEM_FAILED ? sem_trywait(ns) : -99;
	emit("c208.sem.named_trywait_reopen r=%d", r);
	errno = 0;
	r = ns != SEM_FAILED ? sem_trywait(ns) : -99;
	emit("c208.sem.named_trywait_second r=%d errno=%d", r, errno);
	r = sem_unlink("/c208semx");
	emit("c208.sem.named_unlink_open r=%d", r);
	r = ns != SEM_FAILED ? sem_post(ns) : -99;
	emit("c208.sem.post_after_unlink r=%d", r);
	r = ns != SEM_FAILED ? sem_trywait(ns) : -99;
	emit("c208.sem.trywait_after_unlink r=%d", r);
	if (ns != SEM_FAILED) {
		sem_close(ns);
	}
	errno = 0;
	ns2 = sem_open("/c208semx", 0);
	emit("c208.sem.open_after_unlink failed=%d errno=%d",
	    ns2 == SEM_FAILED, errno);
	memset(longname, 'x', sizeof(longname) - 1);
	longname[0] = '/';
	longname[sizeof(longname) - 1] = '\0';
	errno = 0;
	ns2 = sem_open(longname, O_CREAT | O_EXCL, 0600, 0);
	emit("c208.sem.longname failed=%d errno=%d", ns2 == SEM_FAILED,
	    errno);
	if (ns2 != SEM_FAILED) {
		sem_close(ns2);
		sem_unlink(longname);
	}
	errno = 0;
	ns2 = sem_open("c208noslash", O_CREAT | O_EXCL, 0600, 0);
	emit("c208.sem.noslash failed=%d errno=%d", ns2 == SEM_FAILED,
	    errno);
	if (ns2 != SEM_FAILED) {
		sem_close(ns2);
		sem_unlink("c208noslash");
	}
}

static void
case_c208_kq64(void)
{
	int kq, p[2], r, wst;
	pid_t pid;
	struct kevent64_s ev64, out64;
	struct kevent ev, out;
	struct timespec ts;
	char c;

	kq = kqueue();
	memset(&ev64, 0, sizeof(ev64));
	EV_SET64(&ev64, 4242, EVFILT_TIMER, EV_ADD | EV_ONESHOT,
	    NOTE_NSECONDS, 1000000, 0, 0, 0);
	r = kevent64(kq, &ev64, 1, NULL, 0, 0, NULL);
	emit("c208.kq.k64_timer_add r=%d", r);
	ts.tv_sec = 2;
	ts.tv_nsec = 0;
	memset(&out64, 0, sizeof(out64));
	r = kevent64(kq, NULL, 0, &out64, 1, 0, &ts);
	emit("c208.kq.k64_timer r=%d ident_eq=%d filt_eq=%d", r,
	    r > 0 && out64.ident == 4242,
	    r > 0 && out64.filter == EVFILT_TIMER);

	/* Host: plain kevent() on a kevent64-used kqueue fails EINVAL. */
	memset(&ev, 0, sizeof(ev));
	EV_SET(&ev, 991, EVFILT_TIMER, EV_ADD | EV_ONESHOT,
	    NOTE_USECONDS, 5000, NULL);
	errno = 0;
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c208.kq.kevent_after_k64 r=%d errno=%d", r, errno);
	close(kq);

	kq = kqueue();
	memset(&ev, 0, sizeof(ev));
	EV_SET(&ev, 991, EVFILT_TIMER, EV_ADD | EV_ONESHOT,
	    NOTE_USECONDS, 5000, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c208.kq.timer_ms_add r=%d", r);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c208.kq.timer_ms r=%d ident_eq=%d", r,
	    r > 0 && out.ident == 991);

	pipe(p);
	memset(&ev, 0, sizeof(ev));
	EV_SET(&ev, p[0], EVFILT_READ, EV_DELETE, 0, 0, NULL);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, &ev, 1, &out, 1, NULL);
	emit("c208.kq.delete_missing r=%d everr=%d data=%lld", r,
	    r > 0 ? (out.flags & EV_ERROR) != 0 : -1,
	    r > 0 ? (long long)out.data : -1LL);
	close(p[0]);
	close(p[1]);

	memset(&ev, 0, sizeof(ev));
	EV_SET(&ev, 0, EVFILT_VM, EV_ADD, NOTE_VM_PRESSURE, 0, NULL);
	memset(&out, 0, sizeof(out));
	r = kevent(kq, &ev, 1, &out, 1, NULL);
	emit("c208.kq.vm_add r=%d everr=%d data=%lld", r,
	    r > 0 ? (out.flags & EV_ERROR) != 0 : -1,
	    r > 0 ? (long long)out.data : -1LL);

	pipe(p);
	pid = fork();
	if (pid == 0) {
		close(p[1]);
		if (read(p[0], &c, 1) == 1) {
			/* released below */
		}
		_exit(5);
	}
	close(p[0]);
	memset(&ev, 0, sizeof(ev));
	EV_SET(&ev, (uintptr_t)pid, EVFILT_PROC, EV_ADD | EV_CLEAR,
	    NOTE_EXIT, 0, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c208.kq.proc_add r=%d", r);
	if (write(p[1], "x", 1) != 1) {
		/* child still exits on pipe close */
	}
	close(p[1]);
	ts.tv_sec = 3;
	ts.tv_nsec = 0;
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c208.kq.proc_exit r=%d ident_eq=%d exitflag=%d", r,
	    r > 0 && out.ident == (uintptr_t)pid,
	    r > 0 && (out.fflags & NOTE_EXIT) != 0);
	waitpid(pid, &wst, 0);
	close(kq);
}

static void
case_c208_mmap2(void)
{
	char *p, *q;
	int fd, dfd, r;
	size_t pg = (size_t)getpagesize();
	char vec = 0;

	errno = 0;
	p = mmap(NULL, pg, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE | MAP_32BIT, -1, 0);
	emit("c208.mmap.map32 failed=%d errno=%d", p == MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		munmap(p, pg);
	}
	dfd = open(".", O_RDONLY);
	errno = 0;
	p = mmap(NULL, pg, PROT_READ, MAP_PRIVATE, dfd, 0);
	emit("c208.mmap.dir_fd failed=%d errno=%d", p == MAP_FAILED, errno);
	close(dfd);
	errno = 0;
	p = mmap(NULL, pg, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, 42, 0);
	emit("c208.mmap.anon_badfd failed=%d errno=%d", p == MAP_FAILED,
	    errno);
	if (p != MAP_FAILED) {
		munmap(p, pg);
	}
	p = mmap(NULL, 1, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	emit("c208.mmap.len1 ok=%d", p != MAP_FAILED);
	if (p != MAP_FAILED) {
		p[0] = 'Q';
		r = mincore(p, 1, &vec);
		emit("c208.mmap.len1_mincore r=%d resident=%d val=%d", r,
		    vec & 1, p[0] == 'Q');
		errno = 0;
		r = mprotect(p + 1, pg, PROT_READ);
		emit("c208.mmap.protect_unaligned r=%d errno=%d", r, errno);
		errno = 0;
		r = madvise(p, pg, MADV_RANDOM);
		emit("c208.mmap.madv_random r=%d errno=%d", r, errno);
		errno = 0;
		r = madvise(p, pg, MADV_WILLNEED);
		emit("c208.mmap.madv_willneed r=%d errno=%d", r, errno);
		errno = 0;
		r = munmap(p, 0);
		emit("c208.mmap.munmap0 r=%d errno=%d", r, errno);
		munmap(p, pg);
	}
	case_dir("c208mmap");
	fd = open("big", O_CREAT | O_RDWR, 0644);
	if (fd >= 0) {
		ftruncate(fd, (off_t)(pg * 3));
		lseek(fd, (off_t)(pg + 7), SEEK_SET);
		if (write(fd, "Z", 1) != 1) {
			/* best effort */
		}
		q = mmap(NULL, pg * 3, PROT_READ, MAP_SHARED, fd, 0);
		emit("c208.mmap.shared_page2 failed=%d val=%d",
		    q == MAP_FAILED,
		    q != MAP_FAILED && q[pg + 7] == 'Z');
		if (q != MAP_FAILED) {
			munmap(q, pg * 3);
		}
		close(fd);
	}
}

static void
case_c208_sockedge(void)
{
	int sv[2], st[2], d, c, r, r2, avail, flags, one, gv;
	socklen_t olen;
	struct sockaddr_un su, from, got;
	socklen_t fl, gl;
	char buf[64];
	ssize_t n;

	r = socketpair(AF_UNIX, SOCK_DGRAM, 0, sv);
	emit("c208.sock.dgram_pair r=%d", r);
	r = (int)send(sv[0], "hello", 5, 0);
	memset(buf, 0, sizeof(buf));
	fl = sizeof(from);
	memset(&from, 0, sizeof(from));
	n = recvfrom(sv[1], buf, sizeof(buf), MSG_TRUNC,
	    (struct sockaddr *)&from, &fl);
	emit("c208.sock.dgram_recv send=%d n=%lld data=%s fam_un=%d", r,
	    (long long)n, buf, from.sun_family == AF_UNIX);
	send(sv[0], "hello", 5, 0);
	memset(buf, 0, sizeof(buf));
	n = recv(sv[1], buf, 2, MSG_TRUNC);
	emit("c208.sock.dgram_trunc n=%lld data=%.2s", (long long)n, buf);

	socketpair(AF_UNIX, SOCK_STREAM, 0, st);
	write(st[0], "a", 1);
	avail = -1;
	r = ioctl(st[1], FIONREAD, &avail);
	emit("c208.sock.fionread r=%d avail=%d", r, avail);
	one = 1;
	r = ioctl(st[1], FIONBIO, &one);
	flags = fcntl(st[1], F_GETFL);
	emit("c208.sock.fionbio_set r=%d nonblock=%d", r,
	    (flags & O_NONBLOCK) != 0);
	one = 0;
	r = ioctl(st[1], FIONBIO, &one);
	flags = fcntl(st[1], F_GETFL);
	emit("c208.sock.fionbio_clear r=%d nonblock=%d", r,
	    (flags & O_NONBLOCK) != 0);
	memset(buf, 0, sizeof(buf));
	n = recv(st[1], buf, 1, MSG_WAITALL);
	emit("c208.sock.waitall_partial n=%lld data_eq=%d",
	    (long long)n, buf[0] == 'a');
	errno = 0;
	r = shutdown(st[1], SHUT_RD);
	emit("c208.sock.shutdown_rd r=%d errno=%d", r, errno);
	r = shutdown(st[0], SHUT_WR);
	emit("c208.sock.shutdown_wr r=%d", r);
	memset(buf, 0, sizeof(buf));
	n = recv(st[1], buf, sizeof(buf), 0);
	emit("c208.sock.peer_eof n=%lld", (long long)n);
	close(st[0]);
	close(st[1]);

	case_dir("c208sock");
	memset(&su, 0, sizeof(su));
	su.sun_family = AF_UNIX;
	strcpy(su.sun_path, "dg");
	d = socket(AF_UNIX, SOCK_DGRAM, 0);
	r = bind(d, (struct sockaddr *)&su, sizeof(su));
	emit("c208.sock.unixdg_bind r=%d", r);
	memset(&got, 0, sizeof(got));
	gl = sizeof(got);
	r = getsockname(d, (struct sockaddr *)&got, &gl);
	emit("c208.sock.unixdg_name r=%d path_eq=%d len_pos=%d", r,
	    strcmp(got.sun_path, "dg") == 0, gl > 4);
	c = socket(AF_UNIX, SOCK_DGRAM, 0);
	r = (int)sendto(c, "hi", 2, 0, (struct sockaddr *)&su, sizeof(su));
	emit("c208.sock.unixdg_sendto_unbound r=%d", r);
	memset(buf, 0, sizeof(buf));
	memset(&from, 0, sizeof(from));
	fl = sizeof(from);
	n = recvfrom(d, buf, sizeof(buf), 0, (struct sockaddr *)&from,
	    &fl);
	emit("c208.sock.unixdg_recv n=%lld data=%.2s fromlen_pos=%d",
	    (long long)n, buf, fl > 0);
	close(c);
	close(d);
	one = 4096;
	r = setsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &one, sizeof(one));
	gv = 0;
	olen = sizeof(gv);
	r2 = getsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &gv, &olen);
	emit("c208.sock.sndbuf set=%d get=%d val=%d", r, r2, gv);
	close(sv[0]);
	close(sv[1]);
}

static void
case_c208_filetime(void)
{
	int fd, dfd, lfd, rfd, wfd;
	struct timespec ts[2], ts2[2];
	struct stat st, st2, lst;
	char tbuf[32];
	ssize_t n;
	int r;

	case_dir("c208file");
	fd = open("f", O_CREAT | O_RDWR, 0644);
	if (fd < 0) {
		emit("c208.file.create errno=%d", errno);
		return;
	}
	write(fd, "abc", 3);
	ts[0].tv_sec = 1000000000;
	ts[0].tv_nsec = 123000000;
	ts[1] = ts[0];
	r = utimensat(AT_FDCWD, "f", ts, 0);
	stat("f", &st);
	emit("c208.file.utimens_specific r=%d sec_eq=%d nsec_eq=%d", r,
	    (long long)st.st_mtimespec.tv_sec == 1000000000LL,
	    (long)st.st_mtimespec.tv_nsec == 123000000L);
	ts2[0].tv_sec = 0;
	ts2[0].tv_nsec = UTIME_OMIT;
	ts2[1].tv_sec = 0;
	ts2[1].tv_nsec = UTIME_NOW;
	r = futimens(fd, ts2);
	fstat(fd, &st2);
	emit("c208.file.futimens_now_omit r=%d mtime_after=%d atime_eq=%d",
	    r, st2.st_mtimespec.tv_sec > 1000000000,
	    st2.st_atimespec.tv_sec == st.st_atimespec.tv_sec);
	ts[0].tv_sec = -5;
	ts[0].tv_nsec = 0;
	ts[1].tv_sec = 0;
	ts[1].tv_nsec = 0;
	errno = 0;
	r = utimensat(AT_FDCWD, "f", ts, 0);
	emit("c208.file.utimens_negsec r=%d errno=%d", r, errno);
	ts[0].tv_sec = 1000000000;
	ts[0].tv_nsec = 2000000000L;
	errno = 0;
	r = utimensat(AT_FDCWD, "f", ts, 0);
	emit("c208.file.utimens_bignsec r=%d errno=%d", r, errno);
	errno = 0;
	ts[0].tv_sec = 0;
	ts[0].tv_nsec = UTIME_NOW;
	r = utimensat(AT_FDCWD, "missing_xyz", ts, 0);
	emit("c208.file.utimens_missing r=%d errno=%d", r, errno);
	errno = 0;
	r = truncate("f", 2);
	stat("f", &st);
	emit("c208.file.truncate_path r=%d size=%lld", r,
	    (long long)st.st_size);
	errno = 0;
	r = truncate(".", 2);
	emit("c208.file.truncate_dir r=%d errno=%d", r, errno);
	r = chflags("f", UF_NODUMP);
	stat("f", &st);
	emit("c208.file.chflags_nodump r=%d flag=%d", r,
	    (st.st_flags & UF_NODUMP) != 0);
	r = chflags("f", 0);
	emit("c208.file.chflags_clear r=%d", r);
	close(fd);
	symlink("f", "ln");
	r = lchflags("ln", UF_NODUMP);
	lstat("ln", &lst);
	emit("c208.file.lchflags_link r=%d flag=%d islnk=%d", r,
	    (lst.st_flags & UF_NODUMP) != 0, S_ISLNK(lst.st_mode));
	lchflags("ln", 0);
	lfd = open("ln", O_RDONLY | O_SYMLINK);
	memset(tbuf, 0, sizeof(tbuf));
	errno = 0;
	n = lfd >= 0 ? readlinkat(lfd, "", tbuf, sizeof(tbuf) - 1) : -99;
	emit("c208.file.readlinkat_empty n=%lld errno=%d", (long long)n,
	    errno);
	{
		char t2[32];

		memset(t2, 0, sizeof(t2));
		n = readlinkat(AT_FDCWD, "ln", t2, sizeof(t2) - 1);
		emit("c208.file.readlinkat_path n=%lld eq=%d",
		    (long long)n, strcmp(t2, "f") == 0);
	}
	if (lfd >= 0) {
		close(lfd);
	}
	dfd = open(".", O_RDONLY);
	r = linkat(dfd, "f", AT_FDCWD, "f2", 0);
	emit("c208.file.linkat r=%d", r);
	r = symlinkat("f", dfd, "ln2");
	memset(tbuf, 0, sizeof(tbuf));
	n = readlink("ln2", tbuf, sizeof(tbuf) - 1);
	emit("c208.file.symlinkat r=%d target_eq=%d", r,
	    strcmp(tbuf, "f") == 0);
	mkdir("d1", 0700);
	errno = 0;
	r = unlinkat(dfd, "d1", AT_REMOVEDIR);
	emit("c208.file.unlinkat_removedir r=%d", r);
	errno = 0;
	r = unlinkat(dfd, "f", AT_REMOVEDIR);
	emit("c208.file.unlinkat_file_removedir r=%d errno=%d", r, errno);
	close(dfd);
	errno = 0;
	r = faccessat(AT_FDCWD, "f", F_OK, 0);
	emit("c208.file.faccessat_ok r=%d errno=%d", r, errno);
	errno = 0;
	r = faccessat(AT_FDCWD, "missing_xyz", F_OK, 0);
	emit("c208.file.faccessat_missing r=%d errno=%d", r, errno);
	errno = 0;
	r = mknodat(AT_FDCWD, "fifo1", S_IFIFO | 0644, 0);
	stat("fifo1", &st);
	emit("c208.file.mknodat_fifo r=%d isfifo=%d errno=%d", r,
	    S_ISFIFO(st.st_mode), errno);
	rfd = open("fifo1", O_RDONLY | O_NONBLOCK);
	wfd = (rfd >= 0) ? open("fifo1", O_WRONLY | O_NONBLOCK) : -1;
	emit("c208.file.fifo_open rd=%d wr=%d", rfd >= 0, wfd >= 0);
	if (rfd >= 0) {
		errno = 0;
		n = read(rfd, tbuf, sizeof(tbuf));
		emit("c208.file.fifo_read_empty n=%lld errno=%d",
		    (long long)n, errno);
	}
	if (wfd >= 0) {
		close(wfd);
	}
	if (rfd >= 0) {
		close(rfd);
	}
	(void)ts;
}

static void
case_c208_fcntl2(void)
{
	int fd, dfd, r, avail;
	char buf[8];

	case_dir("c208fcntl");
	fd = open("f", O_RDWR | O_CREAT, 0644);
	if (fd < 0) {
		emit("c208.fctl.create errno=%d", errno);
		return;
	}
	emit("c208.fctl.rdahead_get v=%d", fcntl(fd, F_GETFL) >= 0
	    ? fcntl(fd, F_RDAHEAD) : -99);
	r = fcntl(fd, F_RDAHEAD, 1);
	emit("c208.fctl.rdahead_set1 r=%d get=%d", r, fcntl(fd, F_RDAHEAD));
	r = ioctl(fd, FIOCLEX);
	emit("c208.fctl.fioclex r=%d cloexec=%d", r,
	    (fcntl(fd, F_GETFD) & FD_CLOEXEC) != 0);
	r = ioctl(fd, FIONCLEX);
	emit("c208.fctl.fionclex r=%d cloexec=%d", r,
	    (fcntl(fd, F_GETFD) & FD_CLOEXEC) != 0);
	write(fd, "a", 1);
	lseek(fd, 0, SEEK_SET);
	r = fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_APPEND);
	write(fd, "b", 1);
	r |= fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_APPEND);
	lseek(fd, 0, SEEK_SET);
	write(fd, "C", 1);
	emit("c208.fctl.append_toggle r=%d eq=%d", r, file_eq("f", "Cb"));
	emit("c208.fctl.fdatasync r=%d", fdatasync(fd));
	avail = -1;
	errno = 0;
	r = ioctl(fd, FIONREAD, &avail);
	emit("c208.fctl.fionread_file r=%d errno=%d avail=%d", r, errno,
	    avail);
	close(fd);
	fd = open("f", O_RDONLY | O_SYNC);
	emit("c208.fctl.osync fd=%d syncbit=%d", fd >= 0,
	    fd >= 0 && (fcntl(fd, F_GETFL) & O_SYNC) != 0);
	if (fd >= 0) {
		close(fd);
	}
#ifdef O_DSYNC
	fd = open("f", O_RDONLY | O_DSYNC);
	emit("c208.fctl.odsync fd=%d syncbit=%d", fd >= 0,
	    fd >= 0 && (fcntl(fd, F_GETFL) & O_DSYNC) != 0);
	if (fd >= 0) {
		close(fd);
	}
#else
	emit("c208.fctl.odsync missing");
#endif
	dfd = open(".", O_RDONLY);
	errno = 0;
	r = fdatasync(dfd);
	emit("c208.fctl.fdatasync_dir r=%d errno=%d", r, errno);
	close(dfd);
	memset(buf, 0, sizeof(buf));
	(void)buf;
}

static void
case_c208_clockx(void)
{
	int (*tsg)(struct timespec *, int);
	struct timespec ts;
	struct timeval tv;
	struct timezone tz;
	struct tm tmv, out;
	time_t t;
	char sbuf[64];
	size_t n;
	int r, base;

	tsg = (int (*)(struct timespec *, int))sym("timespec_get");
	if (tsg == NULL) {
		emit("c208.clock.timespec_get missing");
	} else {
		errno = 0;
		ts.tv_sec = 0;
		ts.tv_nsec = 0;
		base = tsg(&ts, TIME_UTC);
		emit("c208.clock.timespec_get_utc base=%d sec_pos=%d ns_ok=%d errno=%d",
		    base, ts.tv_sec > 0,
		    ts.tv_nsec >= 0 && ts.tv_nsec < 1000000000, errno);
		errno = 0;
		base = tsg(&ts, 99);
		emit("c208.clock.timespec_get_bad base=%d errno=%d", base,
		    errno);
	}
#ifdef CLOCK_REALTIME_COARSE
		memset(&ts, 0, sizeof(ts));
		r = clock_gettime(CLOCK_REALTIME_COARSE, &ts);
		emit("c208.clock.realtime_coarse r=%d sec_pos=%d", r,
		    ts.tv_sec > 0);
#endif
	errno = 0;
	r = gettimeofday(NULL, NULL);
	emit("c208.clock.gettimeofday_null r=%d errno=%d", r, errno);
	memset(&tv, 0, sizeof(tv));
	memset(&tz, 0, sizeof(tz));
	r = gettimeofday(&tv, &tz);
	emit("c208.clock.gettimeofday_tz r=%d sec_pos=%d", r, tv.tv_sec > 0);
	memset(&tmv, 0, sizeof(tmv));
	tmv.tm_year = 101;
	tmv.tm_mon = 8;
	tmv.tm_mday = 9;
	tmv.tm_hour = 1;
	tmv.tm_min = 46;
	tmv.tm_sec = 40;
	t = timegm(&tmv);
	emit("c208.clock.timegm eq=%d", t == (time_t)1000000000);
	memset(&out, 0, sizeof(out));
	{
		struct tm *g = gmtime_r(&t, &out);

		emit("c208.clock.gmtime_r fields=%d", g != NULL &&
		    out.tm_year == 101 && out.tm_mon == 8 &&
		    out.tm_mday == 9 && out.tm_hour == 1 &&
		    out.tm_min == 46 && out.tm_sec == 40);
	}
	memset(sbuf, 0, sizeof(sbuf));
	n = strftime(sbuf, sizeof(sbuf), "%Y-%m-%d %H:%M:%S", &out);
	emit("c208.clock.strftime n_pos=%d eq=%d", n > 0,
	    strcmp(sbuf, "2001-09-09 01:46:40") == 0);
	setenv("TZ", "UTC0", 1);
	tzset();
	memset(&tmv, 0, sizeof(tmv));
	tmv.tm_year = 101;
	tmv.tm_mon = 8;
	tmv.tm_mday = 9;
	tmv.tm_hour = 1;
	tmv.tm_min = 46;
	tmv.tm_sec = 40;
	tmv.tm_isdst = -1;
	t = mktime(&tmv);
	emit("c208.clock.mktime_utc eq=%d", t == (time_t)1000000000);
	memset(&out, 0, sizeof(out));
	{
		struct tm *g = localtime_r(&t, &out);

		emit("c208.clock.localtime_utc hour1=%d", g != NULL &&
		    out.tm_hour == 1 && out.tm_year == 101);
	}
	unsetenv("TZ");
	tzset();
	emit("c208.clock.difftime eq=%d", difftime(3, 1) == 2.0);
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000;
	r = nanosleep(&ts, NULL);
	emit("c208.clock.nanosleep_1ms r=%d", r);
	errno = 0;
	r = clock_getres((clockid_t)12345, &ts);
	emit("c208.clock.getres_bad r=%d errno=%d", r, errno);
}

static void
case_c208_sysctlproc(void)
{
	char ob[64];
	size_t sz;
	int r, kid, mib[4];
	struct timeval bt;
	struct kinfo_proc kp;
	struct rusage_info_v1 ru1;
	struct rusage_info_v2 ru2;
	struct rlimit rl, orig;
	int ncpu;

	memset(ob, 0, sizeof(ob));
	sz = 0;
	r = sysctlbyname("kern.ostype", NULL, &sz, NULL, 0);
	emit("c208.sys.ostype_sizequery r=%d sz7=%d", r, sz == 7);
	sz = sizeof(ob);
	r = sysctlbyname("kern.ostype", ob, &sz, NULL, 0);
	emit("c208.sys.ostype r=%d eq=%d", r, strcmp(ob, "Darwin") == 0);
	errno = 0;
	sz = sizeof(ob);
	r = sysctlbyname("kern.no_such_thing_xyz", ob, &sz, NULL, 0);
	emit("c208.sys.missing r=%d errno=%d", r, errno);
	memset(&bt, 0, sizeof(bt));
	sz = sizeof(bt);
	r = sysctlbyname("kern.boottime", &bt, &sz, NULL, 0);
	emit("c208.sys.boottime r=%d sec_pos=%d", r, bt.tv_sec > 0);
	ncpu = 0;
	sz = sizeof(ncpu);
	r = sysctlbyname("hw.ncpu", &ncpu, &sz, NULL, 0);
	emit("c208.sys.hwncpu r=%d sz4=%d pos=%d", r, sz == sizeof(int),
	    ncpu > 0);

	memset(&kp, 0, sizeof(kp));
	sz = sizeof(kp);
	mib[0] = CTL_KERN;
	mib[1] = KERN_PROC;
	mib[2] = KERN_PROC_PID;
	mib[3] = getpid();
	r = sysctl(mib, 4, &kp, &sz, NULL, 0);
	emit("c208.proc.kernproc_pid r=%d sz_eq=%d pid_eq=%d ppid_pos=%d uid_eq=%d",
	    r, sz == sizeof(kp), kp.kp_proc.p_pid == getpid(),
	    kp.kp_eproc.e_ppid > 0,
	    kp.kp_eproc.e_ucred.cr_uid == getuid());
	memset(&kp, 0, sizeof(kp));
	sz = sizeof(kp);
	mib[3] = 0x7ffffff0;
	errno = 0;
	r = sysctl(mib, 4, &kp, &sz, NULL, 0);
	emit("c208.proc.kernproc_nopid r=%d errno=%d", r, errno);

	memset(&ru1, 0, sizeof(ru1));
	r = proc_pid_rusage(getpid(), RUSAGE_INFO_V1, (rusage_info_t)&ru1);
	emit("c208.proc.rusage_v1 r=%d resident_pos=%d", r,
	    ru1.ri_resident_size > 0);
	memset(&ru2, 0, sizeof(ru2));
	r = proc_pid_rusage(getpid(), RUSAGE_INFO_V2, (rusage_info_t)&ru2);
	emit("c208.proc.rusage_v2 r=%d", r);
	errno = 0;
	r = proc_pid_rusage(getpid(), 99, (rusage_info_t)&ru2);
	emit("c208.proc.rusage_badver r=%d errno=%d", r, errno);
	kid = (int)proc_listallpids(NULL, 0);
	emit("c208.proc.listall_sizequery pos=%d", kid > 0);

	memset(&rl, 0, sizeof(rl));
	errno = 0;
	r = getrlimit(RLIMIT_NPROC, &rl);
	emit("c208.rlim.nproc r=%d curinf=%d maxinf=%d", r,
	    rl.rlim_cur == RLIM_INFINITY, rl.rlim_max == RLIM_INFINITY);
	r = getrlimit(RLIMIT_MEMLOCK, &rl);
	emit("c208.rlim.memlock r=%d cur_pos=%d", r, rl.rlim_cur > 0);
#ifdef RLIMIT_KQUEUE
	r = getrlimit(RLIMIT_KQUEUE, &rl);
	emit("c208.rlim.kqueue r=%d cur_pos=%d", r, rl.rlim_cur > 0);
#endif
	getrlimit(RLIMIT_MEMLOCK, &orig);
	rl = orig;
	rl.rlim_cur = 0;
	r = setrlimit(RLIMIT_MEMLOCK, &rl);
	emit("c208.rlim.memlock_zero r=%d", r);
	r = setrlimit(RLIMIT_MEMLOCK, &orig);
	emit("c208.rlim.memlock_restore r=%d", r);
}

static semaphore_t g_c208_sem;

static void *
c208_sem_thread(void *arg)
{
	(void)arg;
	semaphore_wait(g_c208_sem);
	return NULL;
}

static void
case_c208_machsem(void)
{
	semaphore_t sem;
	pthread_t th;
	thread_t mth;
	host_basic_info_data_t hi;
	mach_msg_type_number_t cnt;
	char sbuf[1024];
	kern_return_t kr, kr2;
	mach_vm_address_t addr, fixed;
	int r;

	kr = semaphore_create(mach_task_self(), &sem, SYNC_POLICY_FIFO, 0);
	emit("c208.msem.create kr=%d", (int)kr);
	if (kr != KERN_SUCCESS) {
		return;
	}
	kr = semaphore_timedwait(sem, (mach_timespec_t) { 0, 0 });
	emit("c208.msem.timedwait_zero kr=%d", (int)kr);
	emit("c208.msem.signal kr=%d", (int)semaphore_signal(sem));
	emit("c208.msem.wait kr=%d", (int)semaphore_wait(sem));
	kr = semaphore_timedwait(sem, (mach_timespec_t) { 0, 0 });
	emit("c208.msem.timedwait_empty kr=%d", (int)kr);
	emit("c208.msem.destroy kr=%d",
	    (int)semaphore_destroy(mach_task_self(), sem));

	g_c208_sem = MACH_PORT_NULL;
	kr = semaphore_create(mach_task_self(), &g_c208_sem,
	    SYNC_POLICY_FIFO, 0);
	r = pthread_create(&th, NULL, c208_sem_thread, NULL);
	emit("c208.msem.thread_create kr=%d pt=%d", (int)kr, r);
	if (r == 0 && kr == KERN_SUCCESS) {
		mth = pthread_mach_thread_np(th);
		kr = thread_suspend(mth);
		emit("c208.msem.thread_suspend kr=%d", (int)kr);
		kr = thread_resume(mth);
		emit("c208.msem.thread_resume kr=%d", (int)kr);
		semaphore_signal(g_c208_sem);
		r = pthread_join(th, NULL);
		emit("c208.msem.thread_join r=%d", r);
	}
	if (g_c208_sem != MACH_PORT_NULL) {
		semaphore_destroy(mach_task_self(), g_c208_sem);
	}

	memset(&hi, 0, sizeof(hi));
	cnt = HOST_BASIC_INFO_COUNT;
	kr = host_info(mach_host_self(), HOST_BASIC_INFO,
	    (host_info_t)&hi, &cnt);
	emit("c208.msem.host_basic kr=%d cnt_eq=%d cpu_pos=%d mem_pos=%d",
	    (int)kr, cnt == HOST_BASIC_INFO_COUNT, hi.max_cpus > 0,
	    hi.memory_size > 0);
	memset(sbuf, 0, sizeof(sbuf));
	cnt = HOST_SCHED_INFO_COUNT;
	kr = host_info(mach_host_self(), HOST_SCHED_INFO,
	    (host_info_t)sbuf, &cnt);
	emit("c208.msem.host_sched kr=%d cnt_eq=%d", (int)kr,
	    cnt == HOST_SCHED_INFO_COUNT);

	addr = 0;
	kr = mach_vm_allocate(mach_task_self(), &addr, 4096,
	    VM_FLAGS_ANYWHERE);
	fixed = addr;
	kr2 = kr == KERN_SUCCESS
	    ? mach_vm_allocate(mach_task_self(), &fixed, 4096,
		VM_FLAGS_FIXED)
	    : KERN_FAILURE;
	emit("c208.msem.vm_fixed_existing nonzero=%d", kr2 != KERN_SUCCESS);
	if (kr == KERN_SUCCESS) {
		mach_vm_deallocate(mach_task_self(), addr, 4096);
	}
}

static void
case_c208_spawnenv(void)
{
	posix_spawn_file_actions_t fa;
	char exe[PATH_MAX];
	uint32_t sz = sizeof(exe);
	pid_t pid;
	int st, r;
	char *argv[4];
	char *envp1[3];
	char *envp0[1];

	case_dir("c208spawn");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("c208.spawnenv.noexe");
		return;
	}
	argv[0] = exe;
	argv[1] = (char *)"--child-env";
	argv[2] = (char *)"EDEN_C208_X";
	argv[3] = NULL;
	envp1[0] = (char *)"EDEN_C208_X=hello42";
	envp1[1] = (char *)"OTHER=1";
	envp1[2] = NULL;
	envp0[0] = NULL;
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "envout.txt",
	    O_CREAT | O_WRONLY | O_TRUNC, 0644);
	st = 0;
	r = posix_spawn(&pid, exe, &fa, NULL, argv, envp1);
	if (r == 0) {
		waitpid(pid, &st, 0);
	}
	emit("c208.spawnenv.custom r=%d exit=%d eq=%d", r,
	    r == 0 && WIFEXITED(st) ? WEXITSTATUS(st) : -1,
	    file_eq("envout.txt", "v=hello42\n"));
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "envout0.txt",
	    O_CREAT | O_WRONLY | O_TRUNC, 0644);
	st = 0;
	r = posix_spawn(&pid, exe, &fa, NULL, argv, envp0);
	if (r == 0) {
		waitpid(pid, &st, 0);
	}
	emit("c208.spawnenv.empty r=%d exit=%d eq=%d", r,
	    r == 0 && WIFEXITED(st) ? WEXITSTATUS(st) : -1,
	    file_eq("envout0.txt", "v=(null)\n"));
	posix_spawn_file_actions_destroy(&fa);

	argv[1] = (char *)"--child-env";
	argv[2] = (char *)"PATH";
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 1, "envoutp.txt",
	    O_CREAT | O_WRONLY | O_TRUNC, 0644);
	st = 0;
	r = posix_spawn(&pid, exe, &fa, NULL, argv, envp0);
	if (r == 0) {
		waitpid(pid, &st, 0);
	}
	emit("c208.spawnenv.no_path r=%d exit=%d eq=%d", r,
	    r == 0 && WIFEXITED(st) ? WEXITSTATUS(st) : -1,
	    file_eq("envoutp.txt", "v=(null)\n"));
	posix_spawn_file_actions_destroy(&fa);
}


/* C212 new groups: absent Linux/timedlock APIs, xattr options, ptrace,
 * getdirentries, aio/lio edges, os_unfair_lock + key dtor + atfork,
 * mach_vm_read_overwrite/page_query/protect, mach no-senders notify,
 * TCP/UDP loopback edges, kevent ABSTIME/vnode sequence, process-group
 * and signal edges, execve/execlp/spawnp PATH edges. */

static volatile sig_atomic_t g_c212_sig1;
static volatile sig_atomic_t g_c212_siginfo_ok;
static volatile int g_c212_siginfo_code;
static volatile int g_c212_siginfo_pid_eq;
static pthread_key_t g_c212_key;
static volatile int g_c212_key_dtor_ok;
static volatile int g_c212_atfork_prep;
static volatile int g_c212_atfork_parent;
static volatile int g_c212_atfork_child;

static void
c212_sig1_handler(int sig)
{
	(void)sig;
	g_c212_sig1 = 1;
}

static void
c212_siginfo_handler(int sig, siginfo_t *info, void *ctx)
{
	(void)ctx;
	g_c212_siginfo_code = info != NULL ? info->si_code : 999;
	g_c212_siginfo_pid_eq = info != NULL && info->si_pid == getpid();
	g_c212_siginfo_ok = sig == SIGUSR2 && info != NULL &&
	    info->si_signo == SIGUSR2 && info->si_code == 0 &&
	    info->si_pid == getpid();
}

static void
c212_key_dtor(void *v)
{
	g_c212_key_dtor_ok = v == (void *)7;
}

static void *
c212_key_thread(void *arg)
{
	(void)arg;
	pthread_setspecific(g_c212_key, (void *)7);
	return NULL;
}

static void
c212_atfork_prepare(void)
{
	g_c212_atfork_prep++;
}

static void
c212_atfork_parent(void)
{
	g_c212_atfork_parent++;
}

static void
c212_atfork_child(void)
{
	g_c212_atfork_child = 1;
}

static void
case_c212_absent2(void)
{
	static const char *absent[] = {
		"pipe2", "dup3", "eventfd", "timerfd_create", "signalfd",
		"epoll_create", "memfd_create", "getrandom", "statx",
		"openat2", "renameat2", "copy_file_range", "futex", "clone",
		"unshare", "ppoll", "pthread_mutex_timedlock",
		"pthread_rwlock_timedrdlock", "pthread_rwlock_timedwrlock",
		"pthread_barrier_init", "pthread_barrier_wait",
		"pthread_spin_lock", "pthread_spin_init",
		"pthread_condattr_setclock", "futimesat", "lgetxattr",
		"sem_clockwait", "timer_create", "clock_nanosleep", NULL
	};
	static const char *present[] = {
		"getdirentries", "mach_vm_read_overwrite",
		"mach_vm_page_query", "aio_cancel", "lio_listio", "ptrace",
		"gethostuuid", "fchmodat", "lchmod", "utimes", "lutimes",
		"getentropy", "os_unfair_lock_lock", "pthread_atfork",
		"mach_port_request_notification", NULL
	};
	size_t i;

	for (i = 0; absent[i] != NULL; i++) {
		emit("c212.absent.%s present=%d", absent[i],
		    sym(absent[i]) != NULL);
	}
	for (i = 0; present[i] != NULL; i++) {
		emit("c212.present.%s present=%d", present[i],
		    sym(present[i]) != NULL);
	}
}

static void
case_c212_xattr(void)
{
	int fd, r;
	ssize_t n;
	char buf[64], list[256];

	case_dir("c212xattr");
	fd = open("f", O_CREAT | O_RDWR, 0644);
	if (fd < 0) {
		emit("c212.xattr.create errno=%d", errno);
		return;
	}
	write(fd, "abc", 3);
	errno = 0;
	r = setxattr("f", "user.test", "val", 3, 0, 0);
	emit("c212.xattr.set r=%d errno=%d", r, errno);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	n = getxattr("f", "user.test", buf, sizeof(buf), 0, 0);
	emit("c212.xattr.get n=%lld eq=%d errno=%d", (long long)n,
	    n == 3 && memcmp(buf, "val", 3) == 0, errno);
	memset(list, 0, sizeof(list));
	errno = 0;
	n = listxattr("f", list, sizeof(list), 0);
	emit("c212.xattr.list n=%lld has=%d errno=%d", (long long)n,
	    n > 0 && strstr(list, "user.test") != NULL, errno);
	errno = 0;
	n = listxattr("f", NULL, 0, 0);
	emit("c212.xattr.list_sizequery pos=%d errno=%d", n > 0, errno);
	errno = 0;
	n = getxattr("f", "user.missing", buf, sizeof(buf), 0, 0);
	emit("c212.xattr.get_missing n=%lld errno=%d", (long long)n, errno);
	errno = 0;
	r = fsetxattr(fd, "user.fd", "fv", 2, 0, 0);
	memset(buf, 0, sizeof(buf));
	n = r == 0 ? fgetxattr(fd, "user.fd", buf, sizeof(buf), 0, 0) : -99;
	emit("c212.xattr.fsetget r=%d n=%lld eq=%d errno=%d", r,
	    (long long)n, n == 2 && memcmp(buf, "fv", 2) == 0, errno);
	errno = 0;
	r = setxattr("missing_xyz", "user.test", "v", 1, 0, 0);
	emit("c212.xattr.set_missingfile r=%d errno=%d", r, errno);
	errno = 0;
	r = removexattr("f", "user.test", 0);
	emit("c212.xattr.remove r=%d errno=%d", r, errno);
	errno = 0;
	r = removexattr("f", "user.test", 0);
	emit("c212.xattr.remove_again r=%d errno=%d", r, errno);
	symlink("f", "ln");
	errno = 0;
	r = setxattr("ln", "user.link", "lv", 2, 0, 0);
	emit("c212.xattr.set_via_link r=%d errno=%d", r, errno);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	n = getxattr("f", "user.link", buf, sizeof(buf), 0, 0);
	emit("c212.xattr.get_on_target n=%lld eq=%d errno=%d",
	    (long long)n, n == 2 && memcmp(buf, "lv", 2) == 0, errno);
	errno = 0;
	n = getxattr("ln", "user.link", buf, sizeof(buf), 0,
	    XATTR_NOFOLLOW);
	emit("c212.xattr.get_link_nofollow n=%lld errno=%d",
	    (long long)n, errno);
	errno = 0;
	n = getxattr("ln", "user.link", buf, sizeof(buf), 0, 0);
	emit("c212.xattr.get_link_follow n=%lld errno=%d",
	    (long long)n, errno);
	errno = 0;
	n = listxattr("missing_xyz", list, sizeof(list), 0);
	emit("c212.xattr.list_missing n=%lld errno=%d", (long long)n,
	    errno);
	close(fd);
}

static void
case_c212_ptrace(void)
{
	int pp[2], r, e, wst, cread;
	pid_t pid;

	pipe(pp);
	pid = fork();
	if (pid == 0) {
		int rr, ee;
		close(pp[0]);
		errno = 0;
		rr = ptrace(PT_TRACE_ME, 0, NULL, 0);
		ee = errno;
		if (write(pp[1], &ee, sizeof(ee)) < 0) {
		}
		if (write(pp[1], &rr, sizeof(rr)) < 0) {
		}
		raise(SIGSTOP);
		_exit(7);
	}
	close(pp[1]);
	e = -9;
	r = -9;
	cread = read(pp[0], &e, sizeof(e)) == (ssize_t)sizeof(e) &&
	    read(pp[0], &r, sizeof(r)) == (ssize_t)sizeof(r);
	close(pp[0]);
	emit("c212.ptrace.traceme read=%d r=%d errno=%d", cread, r, e);
	wst = 0;
	waitpid(pid, &wst, 0);
	emit("c212.ptrace.stopped stopped=%d sig_stop=%d",
	    WIFSTOPPED(wst), WIFSTOPPED(wst) && WSTOPSIG(wst) == SIGSTOP);
	errno = 0;
	r = ptrace(PT_CONTINUE, pid, NULL, 1);
	emit("c212.ptrace.continue r=%d errno=%d", r, errno);
	errno = 0;
	r = ptrace(PT_KILL, pid, NULL, 0);
	emit("c212.ptrace.kill r=%d errno=%d", r, errno);
	wst = 0;
	waitpid(pid, &wst, 0);
	emit("c212.ptrace.killed signaled=%d sig_kill=%d",
	    WIFSIGNALED(wst), WIFSIGNALED(wst) && WTERMSIG(wst) == SIGKILL);
	errno = 0;
	r = ptrace(-33, getpid(), NULL, 0);
	emit("c212.ptrace.badreq r=%d errno=%d", r, errno);
	errno = 0;
	r = ptrace(PT_ATTACHEXC, 999999, NULL, 0);
	emit("c212.ptrace.attach_nonexist r=%d errno=%d", r, errno);
	errno = 0;
	r = ptrace(PT_DENY_ATTACH, 0, NULL, 0);
	emit("c212.ptrace.deny_attach r=%d errno=%d", r, errno);
}

static void
case_c212_dirent2(void)
{
	typedef int (*gde_fn)(int, char *, int, long *);
	gde_fn gde;
	int fd, dfd, count, found_dot, found_dd, found_a, found_b, found_sd;
	int isreg_a, r;
	long base;
	ssize_t n;
	char buf[8192];
	DIR *dir;
	struct dirent ent, *res;
	int have_a, pre;

	case_dir("c212dir");
	write_file("a1", "x", 0644);
	write_file("b2", "y", 0644);
	mkdir("sd", 0700);
	gde = (gde_fn)sym("getdirentries");
	fd = open(".", O_RDONLY);
	memset(buf, 0, sizeof(buf));
	base = 0;
	errno = 0;
	n = (fd >= 0 && gde != NULL) ? gde(fd, buf, sizeof(buf), &base) : -99;
	count = 0;
	found_dot = found_dd = found_a = found_b = found_sd = isreg_a = 0;
	if (n > 0) {
		/* Legacy getdirentries dirent: ino32, reclen16 at +4,
		 * type at +6, name at +8 (host dump). */
		ssize_t off = 0;
		while (off + 8 <= n) {
			uint16_t reclen;
			unsigned char dtype;
			const char *nm = buf + off + 8;
			memcpy(&reclen, buf + off + 4, sizeof(reclen));
			dtype = (unsigned char)buf[off + 6];
			if (reclen < 12 || off + reclen > n) {
				break;
			}
			count++;
			if (strcmp(nm, ".") == 0) {
				found_dot = 1;
			} else if (strcmp(nm, "..") == 0) {
				found_dd = 1;
			} else if (strcmp(nm, "a1") == 0) {
				found_a = 1;
				isreg_a = dtype == DT_REG;
			} else if (strcmp(nm, "b2") == 0) {
				found_b = 1;
			} else if (strcmp(nm, "sd") == 0) {
				found_sd = 1;
			}
			off += reclen;
		}
	}
	emit("c212.dir.getdirentries n_pos=%d count=%d dot=%d dotdot=%d "
	    "a1=%d reg=%d b2=%d sd=%d errno=%d", n > 0, count, found_dot,
	    found_dd, found_a, isreg_a, found_b, found_sd, errno);
	errno = 0;
	n = (fd >= 0 && gde != NULL) ? gde(fd, buf, sizeof(buf), &base) : -99;
	emit("c212.dir.getdirentries2 n_pos=%d errno=%d", n > 0, errno);
	dfd = open("a1", O_RDONLY);
	errno = 0;
	n = (dfd >= 0 && gde != NULL) ? gde(dfd, buf, sizeof(buf), &base) : -99;
	emit("c212.dir.getdirentries_file n=%lld errno=%d",
	    (long long)n, errno);
	errno = 0;
	n = gde != NULL ? gde(-1, buf, sizeof(buf), &base) : -99;
	emit("c212.dir.getdirentries_badfd n=%lld errno=%d",
	    (long long)n, errno);
	errno = 0;
	dir = dfd >= 0 ? fdopendir(dfd) : NULL;
	emit("c212.dir.fdopendir_file null=%d errno=%d", dir == NULL, errno);
	if (dir != NULL) {
		closedir(dir);
	}
	if (dfd >= 0) {
		close(dfd);
	}
	dir = opendir(".");
	have_a = 0;
	pre = 0;
	if (dir != NULL) {
		pre = telldir(dir) >= 0;
		memset(&ent, 0, sizeof(ent));
		(void)readdir_r(dir, &ent, &res);
		seekdir(dir, 0);
		while (readdir_r(dir, &ent, &res) == 0 && res != NULL) {
			if (strcmp(ent.d_name, "a1") == 0) {
				have_a = 1;
			}
		}
		emit("c212.dir.readdir_r telldir_pos=%d found_a1=%d "
		    "dirfd_pos=%d", pre, have_a, dirfd(dir) >= 0);
		r = closedir(dir);
		emit("c212.dir.closedir r=%d", r);
	} else {
		emit("c212.dir.readdir_r open_failed errno=%d", errno);
	}
	if (fd >= 0) {
		close(fd);
	}
}

static void
case_c212_aio2(void)
{
	struct aiocb rd, wr, fs, dc;
	struct aiocb *list[2];
	struct timespec zero;
	char rbuf[8], buf[8];
	int fd, dfd, r, r2;

	case_dir("c212aio");
	fd = open("f", O_CREAT | O_RDWR, 0644);
	if (fd < 0) {
		emit("c212.aio.create errno=%d", errno);
		return;
	}
	write(fd, "abcdef", 6);
	memset(rbuf, 0, sizeof(rbuf));
	memset(&rd, 0, sizeof(rd));
	rd.aio_fildes = fd;
	rd.aio_buf = rbuf;
	rd.aio_nbytes = 3;
	rd.aio_offset = 0;
	rd.aio_lio_opcode = LIO_READ;
	memset(&wr, 0, sizeof(wr));
	wr.aio_fildes = fd;
	wr.aio_buf = "XYZ";
	wr.aio_nbytes = 3;
	wr.aio_offset = 3;
	wr.aio_lio_opcode = LIO_WRITE;
	list[0] = &rd;
	list[1] = &wr;
	errno = 0;
	r = lio_listio(LIO_WAIT, list, 2, NULL);
	memset(buf, 0, sizeof(buf));
	r2 = (int)pread(fd, buf, 3, 3);
	emit("c212.aio.lio_wait r=%d errno=%d rd_err=%d wr_err=%d "
	    "rd_data=%d wr_data=%d", r, errno, aio_error(&rd),
	    aio_error(&wr), memcmp(rbuf, "abc", 3) == 0,
	    r2 == 3 && memcmp(buf, "XYZ", 3) == 0);
	errno = 0;
	r = lio_listio(99, NULL, 0, NULL);
	emit("c212.aio.lio_badmode r=%d errno=%d", r, errno);
	errno = 0;
	r = lio_listio(LIO_WAIT, NULL, 1, NULL);
	emit("c212.aio.lio_null_list r=%d errno=%d", r, errno);

	memset(rbuf, 0, sizeof(rbuf));
	memset(&rd, 0, sizeof(rd));
	rd.aio_fildes = fd;
	rd.aio_buf = rbuf;
	rd.aio_nbytes = 2;
	rd.aio_offset = 4;
	rd.aio_lio_opcode = LIO_READ;
	list[0] = &rd;
	errno = 0;
	r = lio_listio(LIO_NOWAIT, list, 1, NULL);
	memset(&zero, 0, sizeof(zero));
	r2 = aio_suspend(list, 1, &zero);
	emit("c212.aio.lio_nowait r=%d suspend0=%d err=%d", r, r2,
	    aio_error(&rd));
	{
		struct aiocb *one[1];
		one[0] = &rd;
		r2 = aio_suspend(one, 1, NULL);
		emit("c212.aio.lio_nowait_done suspend=%d err=%d data=%d",
		    r2, aio_error(&rd), memcmp(rbuf, "ef", 2) == 0);
	}
	memset(&dc, 0, sizeof(dc));
	dc.aio_fildes = -1;
	dc.aio_buf = buf;
	dc.aio_nbytes = 1;
	errno = 0;
	r = aio_cancel(-1, &dc);
	emit("c212.aio.cancel_badfd r=%d errno=%d", r, errno);
	memset(&fs, 0, sizeof(fs));
	fs.aio_fildes = fd;
	errno = 0;
	r = aio_fsync(O_SYNC, &fs);
	{
		struct aiocb *one[1];
		one[0] = &fs;
		r2 = r == 0 ? aio_suspend(one, 1, NULL) : -99;
		emit("c212.aio.fsync r=%d suspend=%d err=%d errno=%d", r,
		    r2, r == 0 ? aio_error(&fs) : -99, errno);
	}
	dfd = open(".", O_RDONLY);
	memset(&dc, 0, sizeof(dc));
	dc.aio_fildes = dfd;
	dc.aio_buf = buf;
	dc.aio_nbytes = 4;
	dc.aio_offset = 0;
	errno = 0;
	r = aio_read(&dc);
	{
		struct aiocb *one[1];
		one[0] = &dc;
		r2 = r == 0 ? aio_suspend(one, 1, NULL) : -99;
		emit("c212.aio.read_dir r=%d suspend=%d err=%d ret_neg=%d "
		    "errno=%d", r, r2, r == 0 ? aio_error(&dc) : -99,
		    r == 0 ? aio_return(&dc) < 0 : -1, errno);
	}
	if (dfd >= 0) {
		close(dfd);
	}
	close(fd);
}

static void
case_c212_sync2(void)
{
	os_unfair_lock lk = OS_UNFAIR_LOCK_INIT;
	pthread_t th;
	struct sigaction sa0;
	int r, prep0, parent0;

	os_unfair_lock_lock(&lk);
	emit("c212.sync.unfair_try_held=%d",
	    os_unfair_lock_trylock(&lk));
	os_unfair_lock_unlock(&lk);
	r = os_unfair_lock_trylock(&lk);
	emit("c212.sync.unfair_try_free=%d", r);
	os_unfair_lock_unlock(&lk);

	g_c212_key_dtor_ok = 0;
	r = pthread_key_create(&g_c212_key, c212_key_dtor);
	emit("c212.sync.key_create r=%d", r);
	if (r == 0) {
		r = pthread_create(&th, NULL, c212_key_thread, NULL);
		if (r == 0) {
			pthread_join(th, NULL);
		}
		emit("c212.sync.key_dtor_seen=%d", g_c212_key_dtor_ok);
		pthread_key_delete(g_c212_key);
	}
	prep0 = g_c212_atfork_prep;
	parent0 = g_c212_atfork_parent;
	r = pthread_atfork(c212_atfork_prepare, c212_atfork_parent,
	    c212_atfork_child);
	emit("c212.sync.atfork_register r=%d", r);
	if (r == 0) {
		int pp[2], wst, got = -1, ok = 0;
		pid_t pid;
		pipe(pp);
		pid = fork();
		if (pid == 0) {
			close(pp[0]);
			got = g_c212_atfork_child;
			if (write(pp[1], &got, sizeof(got)) < 0) {
			}
			_exit(0);
		}
		close(pp[1]);
		got = read(pp[0], &got, sizeof(got)) == (ssize_t)sizeof(got)
		    ? got : -9;
		close(pp[0]);
		wst = 0;
		waitpid(pid, &wst, 0);
		ok = WIFEXITED(wst) && WEXITSTATUS(wst) == 0;
		emit("c212.sync.atfork child_flag=%d prep=%d parent=%d "
		    "child_exit=%d", got, g_c212_atfork_prep > prep0,
		    g_c212_atfork_parent > parent0, ok);
	}
	memset(&sa0, 0, sizeof(sa0));
	sa0.sa_handler = SIG_DFL;
	r = sigaction(SIGUSR1, &sa0, NULL);
	emit("c212.sync.sigaction_dfl r=%d", r);
}

static void
case_c212_machvm2(void)
{
	mach_vm_address_t addr = 0, addr2 = 0;
	mach_vm_size_t sz;
	kern_return_t kr;
	size_t pg = (size_t)getpagesize();
	char out[4];
	integer_t disp, refs;

	kr = mach_vm_allocate(mach_task_self(), &addr, pg * 2,
	    VM_FLAGS_ANYWHERE);
	emit("c212.mvm.alloc2 kr=%d nz=%d", kr, addr != 0);
	if (kr != KERN_SUCCESS) {
		return;
	}
	*(char *)addr = 'A';
	*(char *)(addr + pg) = 'B';
	memset(out, 0, sizeof(out));
	sz = 1;
	kr = mach_vm_read_overwrite(mach_task_self(), addr, 1,
	    (mach_vm_address_t)(uintptr_t)out, &sz);
	emit("c212.mvm.read_overwrite1 kr=%d val=%d sz_eq=%d", kr,
	    out[0] == 'A', sz == 1);
	*(char *)(addr + pg - 1) = 'C';
	memset(out, 0, sizeof(out));
	sz = 2;
	kr = mach_vm_read_overwrite(mach_task_self(), addr + pg - 1, 2,
	    (mach_vm_address_t)(uintptr_t)out, &sz);
	emit("c212.mvm.read_overwrite2 kr=%d vals=%d", kr,
	    out[0] == 'C' && out[1] == 'B');
	sz = 1;
	kr = mach_vm_read_overwrite(mach_task_self(),
	    (mach_vm_address_t)0x100000000000ULL, 1,
	    (mach_vm_address_t)(uintptr_t)out, &sz);
	emit("c212.mvm.read_overwrite_unmapped nonzero=%d", kr != 0);
	kr = mach_vm_protect(mach_task_self(), addr, pg, FALSE, VM_PROT_READ);
	emit("c212.mvm.protect_ro kr=%d", kr);
	kr = mach_vm_write(mach_task_self(), addr,
	    (vm_offset_t)(uintptr_t)"y", 1);
	emit("c212.mvm.write_ro nonzero=%d unchanged=%d", kr != 0,
	    *(char *)addr == 'A');
	kr = mach_vm_protect(mach_task_self(), addr, pg, FALSE,
	    VM_PROT_READ | VM_PROT_WRITE);
	emit("c212.mvm.protect_rw_back kr=%d", kr);
	kr = mach_vm_write(mach_task_self(), addr,
	    (vm_offset_t)(uintptr_t)"y", 1);
	emit("c212.mvm.write_rw kr=%d val=%d", kr, *(char *)addr == 'y');
	kr = mach_vm_page_query(mach_task_self(), addr, &disp, &refs);
	emit("c212.mvm.page_query kr=%d", kr);
	kr = mach_vm_page_query(mach_task_self(), addr + pg * 64, &disp,
	    &refs);
	emit("c212.mvm.page_query_unmapped kr=%d", kr);
	{
		mach_vm_address_t a0 = 0;
		kr = mach_vm_allocate(mach_task_self(), &a0, 0,
		    VM_FLAGS_ANYWHERE);
		emit("c212.mvm.alloc0 kr=%d", kr);
		if (kr == KERN_SUCCESS && a0 != 0) {
			mach_vm_deallocate(mach_task_self(), a0, 0);
		}
	}
	{
		mach_vm_address_t a3 = 0;

		kr = mach_vm_allocate(mach_task_self(), &a3, pg,
		    VM_FLAGS_ANYWHERE);
		if (kr == KERN_SUCCESS) {
			mach_vm_deallocate(mach_task_self(), a3, pg);
			kr = mach_vm_deallocate(mach_task_self(), a3, pg);
		}
	}
	emit("c212.mvm.dealloc_unmapped nonzero=%d", kr != 0);
	kr = mach_vm_allocate(mach_task_self(), &addr2, pg * 3,
	    VM_FLAGS_ANYWHERE);
	if (kr == KERN_SUCCESS) {
		char *p = (char *)addr2;
		p[0] = 'p';
		p[pg] = 'q';
		p[pg * 2] = 'r';
		kr = mach_vm_deallocate(mach_task_self(), addr2 + pg, pg);
		sz = 1;
		emit("c212.mvm.dealloc_mid kr=%d p0=%d p2=%d hole_nonzero=%d",
		    kr, p[0] == 'p', p[pg * 2] == 'r',
		    mach_vm_read_overwrite(mach_task_self(), addr2 + pg, 1,
			(mach_vm_address_t)(uintptr_t)out, &sz) != 0);
		mach_vm_deallocate(mach_task_self(), addr2, pg);
		mach_vm_deallocate(mach_task_self(), addr2 + pg * 2, pg);
	}
	mach_vm_deallocate(mach_task_self(), addr, pg * 2);
}

static void
case_c212_machnotify(void)
{
	mach_port_t recv = MACH_PORT_NULL, prev = MACH_PORT_NULL;
	mach_port_type_t type = 0;
	mach_msg_header_t hdr;
	kern_return_t kr;
	int r;

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &recv);
	emit("c212.mnotify.alloc kr=%d nz=%d", kr, recv != MACH_PORT_NULL);
	if (kr != KERN_SUCCESS) {
		return;
	}
	kr = mach_port_insert_right(mach_task_self(), recv, recv,
	    MACH_MSG_TYPE_MAKE_SEND);
	emit("c212.mnotify.insert_send kr=%d", kr);
	kr = mach_port_type(mach_task_self(), recv, &type);
	emit("c212.mnotify.type kr=%d has_recv=%d has_send=%d", kr,
	    (type & MACH_PORT_TYPE_RECEIVE) != 0,
	    (type & MACH_PORT_TYPE_SEND) != 0);
	kr = mach_port_request_notification(mach_task_self(), recv,
	    MACH_NOTIFY_NO_SENDERS, 0, recv, MACH_MSG_TYPE_MAKE_SEND_ONCE,
	    &prev);
	emit("c212.mnotify.req_nosenders kr=%d prev_null=%d", kr,
	    prev == MACH_PORT_NULL);
(void)type;
	kr = mach_port_mod_refs(mach_task_self(), recv, MACH_PORT_RIGHT_SEND,
	    -1);
	emit("c212.mnotify.modrefs_send_down kr=%d", kr);
	memset(&hdr, 0, sizeof(hdr));
	r = (int)mach_msg(&hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
	    sizeof(hdr), recv, 1000, MACH_PORT_NULL);
	emit("c212.mnotify.recv id_nosenders=%d size_eq=%d remote_pos=%d",
	    (int)hdr.msgh_id == MACH_NOTIFY_NO_SENDERS,
	    hdr.msgh_size == sizeof(hdr),
	    hdr.msgh_remote_port != MACH_PORT_NULL);
	kr = mach_port_request_notification(mach_task_self(), recv, 9999, 0,
	    recv, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
	emit("c212.mnotify.req_badid nonzero=%d kr=%d", kr != 0, kr);
	kr = mach_port_request_notification(mach_task_self(),
	    MACH_PORT_NULL, MACH_NOTIFY_NO_SENDERS, 0, recv,
	    MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
	emit("c212.mnotify.req_null kr=%d", kr);
	kr = mach_port_request_notification(mach_task_self(), 999999,
	    MACH_NOTIFY_NO_SENDERS, 0, recv, MACH_MSG_TYPE_MAKE_SEND_ONCE,
	    &prev);
	emit("c212.mnotify.req_invalid kr=%d", kr);
	(void)type;
	(void)r;
	kr = thread_switch(mach_thread_self(), 1, 0);
	emit("c212.mnotify.thread_switch kr=%d", kr);
	kr = mach_port_deallocate(mach_task_self(), recv);
	emit("c212.mnotify.dealloc_recv kr=%d", kr);
}

static void
case_c212_tcpudp(void)
{
	int lfd, cfd = -1, afd, u1, u2, s2, r, r2, one, fl;
	struct sockaddr_in sin, got;
	socklen_t sl;
	char buf[32];
	ssize_t n;

	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sin.sin_port = 0;
	lfd = socket(AF_INET, SOCK_STREAM, 0);
	r = bind(lfd, (struct sockaddr *)&sin, sizeof(sin));
	sl = sizeof(got);
	memset(&got, 0, sizeof(got));
	r2 = getsockname(lfd, (struct sockaddr *)&got, &sl);
	emit("c212.tcp.bind_ephemeral r=%d r2=%d port_pos=%d", r, r2,
	    ntohs(got.sin_port) > 0);
	{
		int fd2 = socket(AF_INET, SOCK_STREAM, 0);
		errno = 0;
		r = bind(fd2, (struct sockaddr *)&got, sl);
		emit("c212.tcp.bind_twice r=%d errno=%d", r, errno);
		close(fd2);
	}
	r = listen(lfd, 1);
	emit("c212.tcp.listen r=%d", r);
	one = 1;
	r = setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	memset(&got, 0, sizeof(got));
	sl = sizeof(got);
	(void)getsockname(lfd, (struct sockaddr *)&got, &sl);
	emit("c212.tcp.reuseaddr_after_bind r=%d port_pos=%d", r,
	    ntohs(got.sin_port) > 0);
	cfd = socket(AF_INET, SOCK_STREAM, 0);
	r = connect(cfd, (struct sockaddr *)&got, sl);
	afd = accept(lfd, NULL, NULL);
	emit("c212.tcp.connect_accept r=%d accept_pos=%d", r, afd >= 0);
	if (afd >= 0) {
		struct sockaddr_in peer;
		socklen_t pl = sizeof(peer);
		memset(&peer, 0, sizeof(peer));
		r = getpeername(cfd, (struct sockaddr *)&peer, &pl);
		emit("c212.tcp.peername r=%d fam_inet=%d port_eq=%d", r,
		    peer.sin_family == AF_INET,
		    peer.sin_port == got.sin_port);
		r = (int)send(cfd, "ping", 4, 0);
		memset(buf, 0, sizeof(buf));
		n = recv(afd, buf, sizeof(buf), 0);
		emit("c212.tcp.data send=%d recv_eq=%d", r,
		    n == 4 && memcmp(buf, "ping", 4) == 0);
		r = shutdown(cfd, SHUT_WR);
		n = recv(afd, buf, sizeof(buf), 0);
		emit("c212.tcp.shutdown_wr_eof r=%d n=%lld", r,
		    (long long)n);
		close(afd);
	}
	fl = fcntl(lfd, F_GETFL);
	fcntl(lfd, F_SETFL, fl | O_NONBLOCK);
	errno = 0;
	r = accept(lfd, NULL, NULL);
	emit("c212.tcp.accept_empty_nb r=%d errno=%d", r, errno);
	if (cfd >= 0) {
		close(cfd);
	}
	close(lfd);

	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	u1 = socket(AF_INET, SOCK_DGRAM, 0);
	r = bind(u1, (struct sockaddr *)&sin, sizeof(sin));
	sl = sizeof(got);
	memset(&got, 0, sizeof(got));
	r2 = u1 >= 0 ? getsockname(u1, (struct sockaddr *)&got, &sl) : -99;
	emit("c212.udp.bind_ephemeral r=%d r2=%d port_pos=%d", r, r2,
	    ntohs(got.sin_port) > 0);
	s2 = socket(AF_INET, SOCK_DGRAM, 0);
	errno = 0;
	r = (int)sendto(s2, "u1", 2, 0, (struct sockaddr *)&got,
	    sizeof(got) - 4);
	emit("c212.udp.sendto_shortaddr r=%d errno=%d", r, errno);
	r = (int)sendto(s2, "u1", 2, 0, (struct sockaddr *)&got, sl);
	{
		struct sockaddr_in from;
		socklen_t fl2 = sizeof(from);
		memset(buf, 0, sizeof(buf));
		memset(&from, 0, sizeof(from));
		n = recvfrom(u1, buf, sizeof(buf), 0,
		    (struct sockaddr *)&from, &fl2);
		emit("c212.udp.sendto_recv send=%d n=%lld eq=%d "
		    "from_port_pos=%d", r, (long long)n,
		    n == 2 && memcmp(buf, "u1", 2) == 0,
		    ntohs(from.sin_port) > 0);
	}
	fl = fcntl(u1, F_GETFL);
	fcntl(u1, F_SETFL, fl | O_NONBLOCK);
	errno = 0;
	n = recvfrom(u1, buf, sizeof(buf), 0, NULL, NULL);
	emit("c212.udp.recv_empty_nb n=%lld errno=%d", (long long)n,
	    errno);
	r = connect(s2, (struct sockaddr *)&got, sl);
	r2 = (int)send(s2, "u2", 2, 0);
	memset(buf, 0, sizeof(buf));
	fcntl(u1, F_SETFL, fl);
	n = recv(u1, buf, sizeof(buf), 0);
	emit("c212.udp.connect_send recv_eq=%d", r == 0 && r2 == 2 &&
	    n == 2 && memcmp(buf, "u2", 2) == 0);
	close(s2);
	close(u1);
	u2 = u1;
	(void)u2;
}

static void
case_c212_kqabs(void)
{
	int kq, p[2], fd, r, wst;
	pid_t pid;
	struct kevent ev, out;
	struct timespec ts;
	char c;

	kq = kqueue();
	emit("c212.kqabs.create ge0=%d", kq >= 0);
	if (kq < 0) {
		return;
	}
	memset(&ev, 0, sizeof(ev));
	EV_SET(&ev, 555, EVFILT_TIMER, EV_ADD | EV_ONESHOT,
	    NOTE_ABSOLUTE | NOTE_SECONDS, 0, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c212.kqabs.abstime_add r=%d", r);
	ts.tv_sec = 2;
	ts.tv_nsec = 0;
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c212.kqabs.abstime_past r=%d ident_eq=%d filt_timer=%d", r,
	    r > 0 && out.ident == 555, r > 0 && out.filter == EVFILT_TIMER);

	case_dir("c212kq");
	fd = open("vf", O_CREAT | O_RDWR, 0644);
	if (fd >= 0) {
		memset(&ev, 0, sizeof(ev));
		EV_SET(&ev, (uintptr_t)fd, EVFILT_VNODE,
		    EV_ADD | EV_CLEAR, NOTE_ATTRIB | NOTE_RENAME | NOTE_DELETE,
		    0, NULL);
		r = kevent(kq, &ev, 1, NULL, 0, NULL);
		emit("c212.kqabs.vnode_add r=%d", r);
		chmod("vf", 0600);
		ts.tv_sec = 2;
		ts.tv_nsec = 0;
		memset(&out, 0, sizeof(out));
		r = kevent(kq, NULL, 0, &out, 1, &ts);
		emit("c212.kqabs.vnode_attrib r=%d attrib=%d", r,
		    r > 0 && (out.fflags & NOTE_ATTRIB) != 0);
		rename("vf", "vf2");
		memset(&out, 0, sizeof(out));
		r = kevent(kq, NULL, 0, &out, 1, &ts);
		emit("c212.kqabs.vnode_rename r=%d rename=%d", r,
		    r > 0 && (out.fflags & NOTE_RENAME) != 0);
		unlink("vf2");
		memset(&out, 0, sizeof(out));
		r = kevent(kq, NULL, 0, &out, 1, &ts);
		emit("c212.kqabs.vnode_delete r=%d delete=%d", r,
		    r > 0 && (out.fflags & NOTE_DELETE) != 0);
		close(fd);
	}
	pipe(p);
	memset(&ev, 0, sizeof(ev));
	EV_SET(&ev, (uintptr_t)p[0], EVFILT_READ, EV_ADD | EV_ONESHOT, 0, 0,
	    NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c212.kqabs.oneshot_add r=%d", r);
	write(p[1], "x", 1);
	ts.tv_sec = 2;
	ts.tv_nsec = 0;
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c212.kqabs.oneshot_first r=%d filt_read=%d", r,
	    r > 0 && out.filter == EVFILT_READ);
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c212.kqabs.oneshot_second r=%d", r);
	close(p[0]);
	close(p[1]);
	pipe(p);
	memset(&ev, 0, sizeof(ev));
	EV_SET(&ev, (uintptr_t)p[1], EVFILT_WRITE,
	    EV_ADD | EV_DISPATCH, 0, 0, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c212.kqabs.dispatch_add r=%d", r);
	ts.tv_sec = 2;
	ts.tv_nsec = 0;
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c212.kqabs.dispatch_first r=%d filt_write=%d", r,
	    r > 0 && out.filter == EVFILT_WRITE);
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	memset(&out, 0, sizeof(out));
	r = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c212.kqabs.dispatch_second r=%d", r);
	close(p[0]);
	close(p[1]);
	(void)pid;
	(void)wst;
	(void)c;
	close(kq);
}

static void
case_c212_sigpg(void)
{
	struct sigaction sa;
	unsigned int prev;
	int r;

	emit("c212.sigpg.getpgid_self_eq=%d", getpgid(0) == getpgrp());
	errno = 0;
	r = (int)getpgid(-1);
	emit("c212.sigpg.getpgid_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = setpgid(-1, 0);
	emit("c212.sigpg.setpgid_negpid r=%d errno=%d", r, errno);
	errno = 0;
	r = setpgid(0, -1);
	emit("c212.sigpg.setpgid_negpgid r=%d errno=%d", r, errno);
	errno = 0;
	r = killpg(-1, 0);
	emit("c212.sigpg.killpg_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = killpg(0, 0);
	emit("c212.sigpg.killpg_self_sig0 r=%d errno=%d", r, errno);
	errno = 0;
	r = setsid();
	emit("c212.sigpg.setsid r_pos=%d sid_self=%d errno=%d", r > 0,
	    getsid(0) == getpid(), errno);
	errno = 0;
	prev = alarm(60);
	emit("c212.sigpg.alarm_prev_pos=%d", prev > 0);
	alarm(5);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c212_sig1_handler;
	sigemptyset(&sa.sa_mask);
	g_c212_sig1 = 0;
	r = sigaction(SIGUSR1, &sa, NULL);
	emit("c212.sigpg.install_usr1 r=%d", r);
	r = pthread_kill(pthread_self(), SIGUSR1);
	emit("c212.sigpg.pthread_kill r=%d flag=%d", r, g_c212_sig1 != 0);
	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = c212_siginfo_handler;
	sa.sa_flags = SA_SIGINFO;
	sigemptyset(&sa.sa_mask);
	g_c212_siginfo_ok = 0;
	r = sigaction(SIGUSR2, &sa, NULL);
	emit("c212.sigpg.install_siginfo r=%d", r);
	r = kill(getpid(), SIGUSR2);
	emit("c212.sigpg.kill_siginfo r=%d ok=%d code=%d pid_eq=%d", r,
	    g_c212_siginfo_ok, g_c212_siginfo_code,
	    g_c212_siginfo_pid_eq);
	signal(SIGUSR1, SIG_DFL);
	signal(SIGUSR2, SIG_DFL);
}

static int
c212_execve_errno(const char *path, char *const argv[])
{
	int pp[2], wst, got = -1;
	pid_t pid;

	pipe(pp);
	pid = fork();
	if (pid == 0) {
		int ee;
		char *envp[1];
		close(pp[0]);
		envp[0] = NULL;
		execve(path, argv, envp);
		ee = errno;
		if (write(pp[1], &ee, sizeof(ee)) < 0) {
		}
		_exit(42);
	}
	close(pp[1]);
	if (read(pp[0], &got, sizeof(got)) != (ssize_t)sizeof(got)) {
		got = -9;
	}
	close(pp[0]);
	wst = 0;
	waitpid(pid, &wst, 0);
	if (!WIFEXITED(wst) || WEXITSTATUS(wst) != 42) {
		return -99;
	}
	return got;
}

static void
case_c212_forkexec(void)
{
	char exe[PATH_MAX], dir[PATH_MAX], base[PATH_MAX];
	uint32_t sz = sizeof(exe);
	char *argv_missing[2], *argv_null[1], *argv_ok[3];
	int r, wst, e;
	pid_t pid;

	case_dir("c212exec");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("c212.exec.noexe");
		return;
	}
	snprintf(dir, sizeof(dir), "%s", exe);
	{
		char *slash = strrchr(dir, '/');
		if (slash != NULL) {
			snprintf(base, sizeof(base), "%s", slash + 1);
			*slash = '\0';
		} else {
			snprintf(base, sizeof(base), "%s", exe);
			dir[0] = '\0';
		}
	}
	argv_missing[0] = (char *)"no-such-prog-xyz";
	argv_missing[1] = NULL;
	argv_null[0] = NULL;
	write_file("textfile", "hello\n", 0755);
	e = c212_execve_errno("/nonexistent-dir-xyz/prog", argv_missing);
	emit("c212.exec.execve_missing errno=%d", e);
	e = c212_execve_errno(".", argv_missing);
	emit("c212.exec.execve_dir errno=%d", e);
	e = c212_execve_errno("textfile", argv_missing);
	emit("c212.exec.execve_text errno=%d", e);
	e = c212_execve_errno(exe, argv_null);
	emit("c212.exec.execve_nullargv errno=%d code42=%d", e, e != -99);

	argv_ok[0] = base;
	argv_ok[1] = (char *)"--child-ok";
	argv_ok[2] = NULL;
	if (setenv("PATH", dir, 1) == 0) {
		pid = fork();
		if (pid == 0) {
			execlp(base, base, "--child-ok", (char *)NULL);
			_exit(99);
		}
		wst = 0;
		waitpid(pid, &wst, 0);
		emit("c212.exec.execlp_path exit0=%d",
		    WIFEXITED(wst) && WEXITSTATUS(wst) == 0);
	}
	pid = fork();
	if (pid == 0) {
		execlp("no-such-prog-xyz-212", "no-such-prog-xyz-212",
		    (char *)NULL);
		_exit(88);
	}
	wst = 0;
	waitpid(pid, &wst, 0);
	emit("c212.exec.execlp_missing exit88=%d",
	    WIFEXITED(wst) && WEXITSTATUS(wst) == 88);
	{
		char pathenv[PATH_MAX];
		char *envp[2];
		pid_t spid = 0;
		snprintf(pathenv, sizeof(pathenv), "PATH=%s", dir);
		envp[0] = pathenv;
		envp[1] = NULL;
		r = posix_spawnp(&spid, base, NULL, NULL, argv_ok, envp);
		wst = 0;
		if (r == 0) {
			waitpid(spid, &wst, 0);
		}
		emit("c212.exec.spawnp_path r=%d exit0=%d", r,
		    r == 0 && WIFEXITED(wst) && WEXITSTATUS(wst) == 0);
		(void)unsetenv("PATH");
		envp[0] = (char *)"PATH=/nonexistent-dir-xyz-212";
		envp[1] = NULL;
		spid = 0;
		r = posix_spawnp(&spid, base, NULL, NULL, argv_ok, envp);
		emit("c212.exec.spawnp_badpath r_non0=%d r_enoent=%d", r != 0,
		    r == ENOENT);
		(void)spid;
	}
}


/* C225 new groups: absent3 dlsym, sync edges (mutex types/cond/key-dtor2/
 * atfork order/unfair-lock contention), mach_vm read-copy/protect/FIXED,
 * notify destroyed/dead-name/portset-receive, kqueue dir-vnode/pipe-EOF/
 * udata-replace/timer-periodic, aio past-EOF/NULL-buf/fsync-rdonly/double-
 * return/LIO-NULL-cb, xattr CREATE/REPLACE/small-buf/fd-variants/empty,
 * ptrace attach/detach, unix-stream + closed-port socket edges, file
 * openat-abs/NOFOLLOW/EXCL/*at-family/posix_fallocate/close_range,
 * sigwait/SA_NOCLDWAIT/sigsuspend/setitimer, wait WCONTINUED/rusage/vfork. */

static volatile int g_c218_ulock_tri1;
static volatile int g_c218_ulock_tri2;
static os_unfair_lock g_c218_ulock = OS_UNFAIR_LOCK_INIT;
static pthread_mutex_t g_c218_cond_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_c218_cond = PTHREAD_COND_INITIALIZER;
static volatile int g_c218_cond_in;
static volatile int g_c218_cond_woke;
static pthread_key_t g_c218_key2;
static volatile int g_c218_key2_calls;
static volatile int g_c218_key2_second9;
static volatile int g_c218_atfork_seq;

static void
c218_key2_dtor(void *v)
{
	if (g_c218_key2_calls == 0) {
		g_c218_key2_calls = 1;
		if (v == (void *)7) {
			pthread_setspecific(g_c218_key2, (void *)9);
		}
	} else {
		g_c218_key2_calls = 2;
		g_c218_key2_second9 = v == (void *)9;
	}
}

static void *
c218_key2_thread(void *arg)
{
	(void)arg;
	pthread_setspecific(g_c218_key2, (void *)7);
	return NULL;
}

static void
c218_atfork_a_prep(void)
{
	g_c218_atfork_seq = g_c218_atfork_seq * 10 + 1;
}

static void
c218_atfork_a_parent(void)
{
	g_c218_atfork_seq = g_c218_atfork_seq * 10 + 2;
}

static void
c218_atfork_a_child(void)
{
	g_c218_atfork_seq = g_c218_atfork_seq * 10 + 3;
}

static void
c218_atfork_b_prep(void)
{
	g_c218_atfork_seq = g_c218_atfork_seq * 10 + 4;
}

static void
c218_atfork_b_parent(void)
{
	g_c218_atfork_seq = g_c218_atfork_seq * 10 + 5;
}

static void
c218_atfork_b_child(void)
{
	g_c218_atfork_seq = g_c218_atfork_seq * 10 + 6;
}

static void *
c218_ulock_thread(void *arg)
{
	(void)arg;
	if (!os_unfair_lock_trylock(&g_c218_ulock)) {
		g_c218_ulock_tri1 = 1;
	}
	os_unfair_lock_lock(&g_c218_ulock);
	g_c218_ulock_tri2 = 1;
	os_unfair_lock_unlock(&g_c218_ulock);
	return NULL;
}

static void *
c218_cond_waiter(void *arg)
{
	(void)arg;
	pthread_mutex_lock(&g_c218_cond_mu);
	g_c218_cond_in++;
	pthread_cond_wait(&g_c218_cond, &g_c218_cond_mu);
	g_c218_cond_woke++;
	pthread_mutex_unlock(&g_c218_cond_mu);
	return NULL;
}

static void
case_c218_absent3(void)
{
	static const char *absent[] = {
		"fanotify_init", "inotify_init", "inotify_add_watch",
		"pidfd_open", "pidfd_send_signal", "clone3",
		"open_by_handle_at", "name_to_handle_at", "io_uring_setup",
		"io_uring_enter", "landlock_create_ruleset", "mount_setattr",
		"move_mount", "fsopen", "userfaultfd", "perf_event_open",
		"seccomp", "membarrier", "rseq", "process_madvise",
		"cachestat", "statmount", "listmount", "mq_open",
		"mq_timedsend", "mq_receive", "futex_wait", "close_range",
		"posix_fallocate", NULL
	};
	static const char *present[] = {
		"mach_vm_read_list", "flistxattr", "fremovexattr", "sigwait",
		"clock_getres", "waitid", "mach_port_insert_member",
		"mach_port_extract_member", "pthread_cond_broadcast",
		"pthread_mutexattr_settype", "sem_getvalue", "vfork",
		"sigaction", "kevent", "aio_fsync", "faccessat", "utimensat",
		"futimens", NULL
	};
	size_t i;

	for (i = 0; absent[i] != NULL; i++) {
		emit("c218.absent.%s present=%d", absent[i],
		    sym(absent[i]) != NULL);
	}
	for (i = 0; present[i] != NULL; i++) {
		emit("c218.present.%s present=%d", present[i],
		    sym(present[i]) != NULL);
	}
}

static void
case_c218_sync3(void)
{
	pthread_mutexattr_t at;
	pthread_mutex_t mu;
	pthread_t th, th2;
	struct timespec now;
	int r, i;

	os_unfair_lock_lock(&g_c218_ulock);
	r = os_unfair_lock_trylock(&g_c218_ulock) ? 1 : 0;
	emit("c218.sync.ulock_selftry got=%d", r);
	g_c218_ulock_tri1 = 0;
	g_c218_ulock_tri2 = 0;
	r = pthread_create(&th, NULL, c218_ulock_thread, NULL);
	for (i = 0; i < 1000 && !g_c218_ulock_tri1; i++) {
		struct timespec ts = { 0, 1000000 };
		nanosleep(&ts, NULL);
	}
	emit("c218.sync.ulock_contend create=%d tri1=%d", r == 0,
	    g_c218_ulock_tri1 != 0);
	os_unfair_lock_unlock(&g_c218_ulock);
	pthread_join(th, NULL);
	emit("c218.sync.ulock_contend acquired=%d", g_c218_ulock_tri2 != 0);

	pthread_mutexattr_init(&at);
	pthread_mutexattr_settype(&at, PTHREAD_MUTEX_ERRORCHECK);
	pthread_mutex_init(&mu, &at);
	r = pthread_mutex_lock(&mu);
	r = r * 1000 + pthread_mutex_lock(&mu);
	emit("c218.sync.mutex_errcheck_relock r_combined=%d", r);
	r = pthread_mutex_unlock(&mu);
	emit("c218.sync.mutex_errcheck_unlock r=%d", r);
	r = pthread_mutex_unlock(&mu);
	emit("c218.sync.mutex_errcheck_unlock2 r=%d", r);
	pthread_mutex_destroy(&mu);

	pthread_mutexattr_settype(&at, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(&mu, &at);
	r = pthread_mutex_lock(&mu);
	r = r * 10 + (pthread_mutex_lock(&mu) == 0 ? 1 : 0);
	r = r * 10 + (pthread_mutex_lock(&mu) == 0 ? 1 : 0);
	r = r * 10 + (pthread_mutex_trylock(&mu) == 0 ? 1 : 0);
	pthread_mutex_unlock(&mu);
	pthread_mutex_unlock(&mu);
	pthread_mutex_unlock(&mu);
	emit("c218.sync.mutex_recursive r=%d try_after=%d", r,
	    pthread_mutex_trylock(&mu) == 0);
	pthread_mutex_unlock(&mu);
	pthread_mutex_destroy(&mu);
	pthread_mutexattr_destroy(&at);

	pthread_mutex_lock(&g_c218_cond_mu);
	clock_gettime(CLOCK_REALTIME, &now);
	now.tv_sec -= 10;
	r = pthread_cond_timedwait(&g_c218_cond, &g_c218_cond_mu, &now);
	pthread_mutex_unlock(&g_c218_cond_mu);
	emit("c218.sync.cond_timedwait_past r=%d is_etimedout=%d", r,
	    r == ETIMEDOUT);

	g_c218_cond_in = 0;
	g_c218_cond_woke = 0;
	pthread_create(&th, NULL, c218_cond_waiter, NULL);
	pthread_create(&th2, NULL, c218_cond_waiter, NULL);
	for (i = 0; i < 1000; i++) {
		int seen;
		pthread_mutex_lock(&g_c218_cond_mu);
		seen = g_c218_cond_in;
		pthread_mutex_unlock(&g_c218_cond_mu);
		if (seen >= 2) {
			break;
		}
		struct timespec ts = { 0, 1000000 };
		nanosleep(&ts, NULL);
	}
	pthread_cond_broadcast(&g_c218_cond);
	pthread_join(th, NULL);
	pthread_join(th2, NULL);
	emit("c218.sync.cond_broadcast in=%d woke=%d", g_c218_cond_in,
	    g_c218_cond_woke);

	g_c218_key2_calls = 0;
	g_c218_key2_second9 = 0;
	r = pthread_key_create(&g_c218_key2, c218_key2_dtor);
	pthread_create(&th, NULL, c218_key2_thread, NULL);
	pthread_join(th, NULL);
	emit("c218.sync.key_dtor2 create=%d calls=%d second9=%d", r == 0,
	    g_c218_key2_calls, g_c218_key2_second9);
	pthread_key_delete(g_c218_key2);

	{
		int pp[2], seq_child = -1, ok = 0;
		pid_t pid;
		int wst;
		pipe(pp);
		g_c218_atfork_seq = 0;
		pthread_atfork(c218_atfork_a_prep, c218_atfork_a_parent,
		    c218_atfork_a_child);
		pthread_atfork(c218_atfork_b_prep, c218_atfork_b_parent,
		    c218_atfork_b_child);
		pid = fork();
		if (pid == 0) {
			close(pp[0]);
			if (write(pp[1], &g_c218_atfork_seq,
			    sizeof(g_c218_atfork_seq)) < 0) {
			}
			_exit(0);
		}
		close(pp[1]);
		ok = read(pp[0], &seq_child, sizeof(seq_child)) ==
		    (ssize_t)sizeof(seq_child);
		close(pp[0]);
		waitpid(pid, &wst, 0);
		emit("c218.sync.atfork_order read=%d parent_seq=%d child_seq=%d",
		    ok, g_c218_atfork_seq, seq_child);
	}
}

static void
case_c218_machvm3(void)
{
	mach_vm_address_t addr = 0;
	vm_offset_t data = 0;
	mach_msg_type_number_t dcnt = 0;
	kern_return_t kr, kr2;
	char byte = 0;

	kr = mach_vm_allocate(mach_task_self(), &addr, 8192,
	    VM_FLAGS_ANYWHERE);
	emit("c218.mvm.alloc2 kr=%d nz=%d", kr, addr != 0);
	if (kr != KERN_SUCCESS) {
		return;
	}
	*(volatile unsigned char *)addr = 0x5a;
	*(volatile unsigned char *)(addr + 8191) = 0xa5;
	kr = mach_vm_read(mach_task_self(), addr, 8192, &data, &dcnt);
	emit("c218.mvm.readcopy kr=%d cnt8192=%d first=%d last=%d", kr,
	    dcnt == 8192,
	    kr == KERN_SUCCESS && data != 0 && ((unsigned char *)data)[0] == 0x5a,
	    kr == KERN_SUCCESS && data != 0 &&
	    ((unsigned char *)data)[8191] == 0xa5);
	if (kr == KERN_SUCCESS) {
		mach_vm_deallocate(mach_task_self(), data, dcnt);
	}
	kr = mach_vm_protect(mach_task_self(), addr + 4096, 4096, 0,
	    PROT_NONE);
	byte = 0;
	kr2 = mach_vm_write(mach_task_self(), addr + 4096, (vm_offset_t)"Z", 1);
	emit("c218.mvm.protect_none kr=%d write_non0=%d", kr, kr2 != 0);
	kr = mach_vm_read(mach_task_self(), addr + 4096, 16, &data, &dcnt);
	emit("c218.mvm.read_none_non0=%d", kr != 0);
	if (kr == KERN_SUCCESS) {
		mach_vm_deallocate(mach_task_self(), data, dcnt);
	}
	kr = mach_vm_protect(mach_task_self(), addr + 4096, 4096, 0,
	    PROT_READ | PROT_WRITE);
	emit("c218.mvm.protect_restore kr=%d", kr);
	{
		mach_vm_size_t one = 1;
		kr2 = mach_vm_read_overwrite(mach_task_self(), addr + 4096, 1,
		    (mach_vm_address_t)&byte, &one);
	}
	emit("c218.mvm.read_after_restore kr=%d", kr2);
	kr = mach_vm_allocate(mach_task_self(), &addr, 4096, VM_FLAGS_FIXED);
	emit("c218.mvm.fixed_no_overwrite_non0=%d kr=%d", kr != 0, kr);
	kr = mach_vm_allocate(mach_task_self(), &addr, 4096,
	    VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE);
	emit("c218.mvm.fixed_overwrite kr=%d zero=%d", kr,
	    kr == KERN_SUCCESS && *(volatile unsigned char *)addr == 0);
	kr = mach_vm_deallocate(mach_task_self(), addr + 1, 4096);
	{
		char b = 0;
		mach_vm_size_t one = 1;
		kern_return_t kr3 = mach_vm_read_overwrite(mach_task_self(),
		    addr, 1, (mach_vm_address_t)&b, &one);
		emit("c218.mvm.dealloc_unaligned kr=%d intact=%d", kr,
		    kr3 == KERN_SUCCESS && b == 0);
		/* if unaligned dealloc removed the pages, realloc for cleanup below is unnecessary */
		(void)kr3;
	}
	mach_vm_deallocate(mach_task_self(), addr, 8192);
	{
		mach_vm_address_t a1 = 0;
		kr = mach_vm_allocate(mach_task_self(), &a1, 1,
		    VM_FLAGS_ANYWHERE);
		kr2 = kr == KERN_SUCCESS ? mach_vm_deallocate(mach_task_self(),
		    a1, 1) : 99;
		emit("c218.mvm.alloc1_dealloc kr=%d kr2=%d", kr, kr2);
	}
}

static void
c218_recv_flags(mach_port_t np, int *destroyed, int *dead, int *deleted,
    int *other_id)
{
	int i;
	for (i = 0; i < 2; i++) {
		char buf[128];
		mach_msg_header_t *hdr = (mach_msg_header_t *)buf;
		mach_msg_return_t mr;
		memset(buf, 0, sizeof(buf));
		mr = mach_msg(hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
		    sizeof(buf), np, 1000, MACH_PORT_NULL);
		if (mr != MACH_MSG_SUCCESS) {
			break;
		}
		if ((int)hdr->msgh_id == MACH_NOTIFY_PORT_DESTROYED) {
			*destroyed = 1;
		} else if ((int)hdr->msgh_id == MACH_NOTIFY_DEAD_NAME) {
			*dead = 1;
		} else if ((int)hdr->msgh_id == MACH_NOTIFY_PORT_DELETED) {
			*deleted = 1;
		} else if (*other_id == 0) {
			*other_id = (int)hdr->msgh_id;
		}
	}
}

static void
case_c218_mnotify2(void)
{
	mach_port_t np, np2, rp, set = MACH_PORT_NULL, prev = MACH_PORT_NULL;
	kern_return_t kr, kr2;
	int destroyed = 0, dead = 0, other = 0;

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &np2);
	mach_port_insert_right(mach_task_self(), np2, np2, MACH_MSG_TYPE_MAKE_SEND);
	kr2 = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
	emit("c218.notify.dead_alloc ok=%d", kr == KERN_SUCCESS &&
	    kr2 == KERN_SUCCESS);
	mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);
	kr = mach_port_request_notification(mach_task_self(), rp,
	    MACH_NOTIFY_DEAD_NAME, 0, np2, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
	emit("c218.notify.dead_req kr=%d prev_null=%d", kr, prev == MACH_PORT_NULL);
	kr = mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
	emit("c218.notify.dead_droprecv kr=%d", kr);
	{
		int del = 0;
		c218_recv_flags(np2, &destroyed, &dead, &del, &other);
		emit("c218.notify.dead_flags dead=%d destroyed=%d deleted=%d other=%d",
		    dead, destroyed, del, other);
	}
	mach_port_deallocate(mach_task_self(), rp);
	mach_port_deallocate(mach_task_self(), np2);

	destroyed = 0;
	dead = 0;
	other = 0;
	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &np);
	mach_port_insert_right(mach_task_self(), np, np, MACH_MSG_TYPE_MAKE_SEND);
	kr2 = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
	kr = mach_port_request_notification(mach_task_self(), rp,
	    MACH_NOTIFY_PORT_DESTROYED, 0, np, MACH_MSG_TYPE_MAKE_SEND_ONCE,
	    &prev);
	emit("c218.notify.destroyed_req kr=%d alloc_ok=%d", kr,
	    kr2 == KERN_SUCCESS);
	kr = mach_port_destroy(mach_task_self(), rp);
	emit("c218.notify.destroyed_destroy kr=%d", kr);
	{
		int del = 0;
		c218_recv_flags(np, &destroyed, &dead, &del, &other);
		emit("c218.notify.destroyed_flags destroyed=%d dead=%d deleted=%d other=%d",
		    destroyed, dead, del, other);
	}
	(void)kr2;
	mach_port_deallocate(mach_task_self(), np);

	kr = mach_port_allocate(mach_task_self(),
	    MACH_PORT_RIGHT_PORT_SET, &set);
	kr2 = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp);
	mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND);
	emit("c218.notify.set_alloc kr=%d member_alloc=%d", kr, kr2 == KERN_SUCCESS);
	kr = mach_port_insert_member(mach_task_self(), rp, set);
	emit("c218.notify.set_insert kr=%d", kr);
	{
		mach_msg_header_t hdr;
		char rbuf[128];
		mach_msg_header_t *rhdr = (mach_msg_header_t *)rbuf;
		mach_msg_return_t mr;
		memset(&hdr, 0, sizeof(hdr));
		hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
		hdr.msgh_remote_port = rp;
		hdr.msgh_local_port = MACH_PORT_NULL;
		hdr.msgh_id = 4242;
		hdr.msgh_size = sizeof(hdr);
		mr = mach_msg(&hdr, MACH_SEND_MSG, sizeof(hdr), 0,
		    MACH_PORT_NULL, 0, MACH_PORT_NULL);
		memset(rbuf, 0, sizeof(rbuf));
		{
			mach_msg_return_t rr = mach_msg(rhdr,
			    MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf),
			    set, 1000, MACH_PORT_NULL);
			emit("c218.notify.set_recv send=%d recv_ok=%d id4242=%d",
			    mr == MACH_MSG_SUCCESS, rr == MACH_MSG_SUCCESS,
			    (int)rhdr->msgh_id == 4242);
		}
	}
	kr = mach_port_extract_member(mach_task_self(), rp, set);
	emit("c218.notify.set_extract kr=%d", kr);
	mach_port_deallocate(mach_task_self(), rp);
	mach_port_deallocate(mach_task_self(), set);
}

static void
case_c218_kq(void)
{
	int kq, fd, p[2], r, n = 0, first = 0, secondpipe = 0;
	struct kevent ev, out[4];
	struct timespec ts = { 3, 0 };

	kq = kqueue();
	emit("c218.kq.create ok=%d", kq >= 0);
	if (kq < 0) {
		return;
	}
	mkdir("kd", 0755);
	EV_SET(&ev, 0, 0, 0, 0, 0, NULL);
	{
		int dfd = open("kd", O_RDONLY);
		EV_SET(&ev, (uintptr_t)dfd, EVFILT_VNODE, EV_ADD, NOTE_WRITE, 0, NULL);
		r = kevent(kq, &ev, 1, NULL, 0, NULL);
		fd = open("kd/newfile", O_CREAT | O_WRONLY, 0644);
		if (fd >= 0) {
			write(fd, "x", 1);
			close(fd);
		}
		memset(out, 0, sizeof(out));
		n = kevent(kq, NULL, 0, out, 4, &ts);
		emit("c218.kq.dir_write add=%d n=%d note_write=%d", r == 0, n,
		    n > 0 && out[0].filter == EVFILT_VNODE &&
		    (out[0].fflags & NOTE_WRITE) != 0);
		close(dfd);
	}
	pipe(p);
	EV_SET(&ev, (uintptr_t)p[0], EVFILT_READ, EV_ADD | EV_CLEAR, 0, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	close(p[1]);
	memset(out, 0, sizeof(out));
	n = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c218.kq.pipe_eof n=%d eof=%d data0=%d", n,
	    n > 0 && (out[0].fflags & EV_EOF) != 0,
	    n > 0 && out[0].data == 0);
	close(p[0]);

	EV_SET(&ev, 77, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, (void *)111);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	EV_SET(&ev, 77, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, (void *)222);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	EV_SET(&ev, 77, EVFILT_USER, 0, NOTE_TRIGGER, 0, (void *)333);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	memset(out, 0, sizeof(out));
	n = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c218.kq.udata_trigger n=%d udata333=%d", n,
	    n > 0 && out[0].udata == (void *)333);
	EV_SET(&ev, 77, EVFILT_USER, EV_DELETE, 0, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	EV_SET(&ev, 77, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, (void *)444);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	EV_SET(&ev, 77, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	memset(out, 0, sizeof(out));
	n = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c218.kq.udata_nulltrig n=%d udata0=%d", n,
	    n > 0 && out[0].udata == NULL);
	EV_SET(&ev, 77, EVFILT_USER, EV_DELETE, 0, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);

	EV_SET(&ev, 78, EVFILT_TIMER, EV_ADD, 0, 50, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	first = 0;
	secondpipe = 0;
	{
		struct timespec t2 = { 3, 0 };
		int got = 0, i;
		for (i = 0; i < 2; i++) {
			memset(out, 0, sizeof(out));
			n = kevent(kq, NULL, 0, out, 4, &t2);
			if (n > 0) {
				got++;
			}
		}
		first = r;
		secondpipe = got;
	}
	emit("c218.kq.timer_periodic add=%d got2=%d", first == 0,
	    secondpipe == 2);
	EV_SET(&ev, 78, EVFILT_TIMER, EV_DELETE, 0, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	close(kq);
}

static int
c218_aio_wait1(struct aiocb *cb)
{
	struct aiocb *list[1];
	list[0] = cb;
	if (aio_suspend(list, 1, NULL) != 0) {
		return -1;
	}
	return 0;
}

static void
case_c218_aio3(void)
{
	struct aiocb cb;
	int fd, r, wst, lioe;
	char buf[16];

	case_dir("c218aio");
	fd = open("f", O_CREAT | O_RDWR, 0644);
	if (fd < 0) {
		emit("c218.aio.create errno=%d", errno);
		return;
	}
	write(fd, "abc", 3);

	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = buf;
	cb.aio_nbytes = 4;
	cb.aio_offset = 100;
	memset(buf, 0, sizeof(buf));
	r = aio_read(&cb);
	c218_aio_wait1(&cb);
	emit("c218.aio.read_past_eof r=%d err=%d ret=%lld", r,
	    aio_error(&cb), (long long)aio_return(&cb));

	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = "xy";
	cb.aio_nbytes = 2;
	cb.aio_offset = 10;
	r = aio_write(&cb);
	c218_aio_wait1(&cb);
	{
		struct stat st;
		char c = 0;
		r = r * 100 + (aio_error(&cb) == 0 ? 1 : 0);
		(void)aio_return(&cb);
		fstat(fd, &st);
		if (pread(fd, &c, 1, 10) == 1) {
			/* c stays */
		}
		emit("c218.aio.write_extend r100=%d size=%lld byte_y=%d", r,
		    (long long)st.st_size, c == 'x');
	}

	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = NULL;
	cb.aio_nbytes = 4;
	cb.aio_offset = 0;
	errno = 0;
	r = aio_read(&cb);
	emit("c218.aio.read_nullbuf r=%d errno=%d", r, errno);
	if (r == 0) {
		c218_aio_wait1(&cb);
		emit("c218.aio.read_nullbuf_err err=%d", aio_error(&cb));
	}

	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = buf;
	cb.aio_nbytes = 3;
	cb.aio_offset = 0;
	r = aio_read(&cb);
	c218_aio_wait1(&cb);
	{
		ssize_t v1 = aio_return(&cb);
		ssize_t v2 = aio_return(&cb);
		emit("c218.aio.double_return first=%lld second=%lld err=%d",
		    (long long)v1, (long long)v2, aio_error(&cb));
	}

	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	r = aio_fsync(O_SYNC, &cb);
	c218_aio_wait1(&cb);
	emit("c218.aio.fsync_rdwr r=%d err=%d", r, aio_error(&cb));
	if (r == 0) {
		(void)aio_return(&cb);
	}
	close(fd);
	fd = open("f", O_RDONLY);
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	errno = 0;
	r = aio_fsync(O_SYNC, &cb);
	{
		int e = errno;
		if (r == 0) {
			c218_aio_wait1(&cb);
			e = aio_error(&cb);
		}
		emit("c218.aio.fsync_rdonly r=%d err=%d", r, e);
	}
	close(fd);

	fd = open("f", O_RDWR);
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = buf;
	cb.aio_nbytes = 3;
	cb.aio_offset = 0;
	cb.aio_lio_opcode = LIO_READ;
	memset(buf, 0, sizeof(buf));
	memset(&cb.aio_sigevent, 0, sizeof(cb.aio_sigevent));
	cb.aio_sigevent.sigev_notify = SIGEV_NONE;
	{
		struct aiocb *list[1];
		list[0] = &cb;
		errno = 0;
		r = lio_listio(LIO_WAIT, list, 1, NULL);
		emit("c218.aio.lio_null_sigev r=%d errno=%d", r, errno);
		if (r == 0) {
			emit("c218.aio.lio_null_sigev_err err=%d", aio_error(&cb));
			(void)aio_return(&cb);
		}
		{
			struct sigevent sev;
			memset(&sev, 0, sizeof(sev));
			sev.sigev_notify = SIGEV_NONE;
			memset(buf, 0, sizeof(buf));
			errno = 0;
			r = lio_listio(LIO_WAIT, list, 1, &sev);
			lioe = errno;
		}
	}
	emit("c218.aio.lio_wait_none r=%d errno=%d err=%d eq=%d", r,
	    lioe, aio_error(&cb), memcmp(buf, "abc", 3) == 0);
	close(fd);
	(void)wst;
}

static void
case_c218_xattr2(void)
{
	int fd, r;
	ssize_t n;
	char buf[64], list[256], cwd[PATH_MAX];

	case_dir("c218xattr");
	fd = open("f", O_CREAT | O_RDWR, 0644);
	if (fd < 0) {
		emit("c218.xattr2.create errno=%d", errno);
		return;
	}
	errno = 0;
	r = setxattr("f", "user.a", "val", 3, 0, XATTR_CREATE);
	emit("c218.xattr2.create_new r=%d errno=%d", r, errno);
	errno = 0;
	r = setxattr("f", "user.a", "new", 3, 0, XATTR_CREATE);
	emit("c218.xattr2.create_existing r=%d errno=%d", r, errno);
	errno = 0;
	r = setxattr("f", "user.miss", "v", 1, 0, XATTR_REPLACE);
	emit("c218.xattr2.replace_missing r=%d errno=%d", r, errno);
	memset(buf, 0, sizeof(buf));
	n = getxattr("f", "user.a", buf, sizeof(buf), 0, 0);
	emit("c218.xattr2.value_unchanged n=%lld eq_val=%d", (long long)n,
	    n == 3 && memcmp(buf, "val", 3) == 0);
	r = setxattr("f", "user.a", "rep", 3, 0, XATTR_REPLACE);
	memset(buf, 0, sizeof(buf));
	n = getxattr("f", "user.a", buf, sizeof(buf), 0, 0);
	emit("c218.xattr2.replace_existing r=%d eq_rep=%d", r,
	    n == 3 && memcmp(buf, "rep", 3) == 0);
	errno = 0;
	n = getxattr("f", "user.a", buf, 1, 0, 0);
	emit("c218.xattr2.get_small n=%lld errno=%d", (long long)n, errno);
	errno = 0;
	n = listxattr("f", list, 1, 0);
	emit("c218.xattr2.list_small n=%lld errno=%d", (long long)n, errno);
	errno = 0;
	n = getxattr("f", "user.a", NULL, 0, 0, 0);
	emit("c218.xattr2.get_sizequery n=%lld errno=%d", (long long)n, errno);
	memset(list, 0, sizeof(list));
	n = flistxattr(fd, list, sizeof(list), 0);
	emit("c218.xattr2.flist n_gt0=%d has_a=%d", n > 0,
	    n > 0 && strstr(list, "user.a") != NULL);
	r = fremovexattr(fd, "user.a", 0);
	errno = 0;
	n = fgetxattr(fd, "user.a", buf, sizeof(buf), 0, 0);
	emit("c218.xattr2.fremove r=%d get_after n=%lld errno=%d", r,
	    (long long)n, errno);
	r = setxattr("f", "user.empty", "", 0, 0, 0);
	memset(buf, 'x', sizeof(buf));
	n = getxattr("f", "user.empty", buf, sizeof(buf), 0, 0);
	emit("c218.xattr2.empty r=%d n0=%d", r, n == 0);
	mkdir("dd", 0755);
	r = setxattr("dd", "user.dir", "dv", 2, 0, 0);
	memset(buf, 0, sizeof(buf));
	n = getxattr("dd", "user.dir", buf, sizeof(buf), 0, 0);
	emit("c218.xattr2.dir r=%d eq=%d", r,
	    n == 2 && memcmp(buf, "dv", 2) == 0);
	(void)cwd;
	close(fd);
}

static void
case_c218_ptrace2(void)
{
	int pp[2], r, wst, i;
	pid_t pid;
	char ch = 0;

	pipe(pp);
	pid = fork();
	if (pid == 0) {
		close(pp[0]);
		if (write(pp[1], "R", 1) < 0) {
		}
		close(pp[1]);
		pause();
		_exit(9);
	}
	close(pp[1]);
	if (read(pp[0], &ch, 1) != 1) {
		ch = 0;
	}
	close(pp[0]);
	errno = 0;
	r = ptrace(PT_ATTACH, pid, NULL, 0);
	emit("c218.ptrace.attach r=%d errno=%d ready=%d", r, errno, ch == 'R');
	{
		int stopped = 0;
		for (i = 0; i < 20; i++) {
			pid_t w;
			wst = 0;
			w = waitpid(pid, &wst, WNOHANG | WUNTRACED);
			if (w == pid && WIFSTOPPED(wst)) {
				stopped = 1;
				break;
			}
			if (w == pid) {
				break;
			}
			{
				struct timespec ts = { 0, 5000000 };
				nanosleep(&ts, NULL);
			}
		}
		emit("c218.ptrace.attach_stopped_poll stopped=%d", stopped);
	}
	errno = 0;
	r = ptrace(PT_DETACH, pid, NULL, 0);
	emit("c218.ptrace.detach r=%d errno=%d", r, errno);
	errno = 0;
	r = ptrace(PT_ATTACH, getpid(), NULL, 0);
	emit("c218.ptrace.attach_self r=%d errno=%d", r, errno);
	errno = 0;
	r = ptrace(PT_ATTACH, 999999, NULL, 0);
	emit("c218.ptrace.attach_nonexist r=%d errno=%d", r, errno);
	kill(pid, SIGKILL);
	wst = 0;
	waitpid(pid, &wst, 0);
	emit("c218.ptrace.reaped signaled=%d sigkill=%d", WIFSIGNALED(wst),
	    WIFSIGNALED(wst) && WTERMSIG(wst) == SIGKILL);
}

static void
case_c218_sockx2(void)
{
	struct sockaddr_un sun;
	struct sockaddr_in sin;
	int fd, lfd = -1, cfd, afd, ufd, r, closedport, one;
	socklen_t sl;
	char buf[16];
	struct stat st;

	case_dir("c218sock");
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	snprintf(sun.sun_path, sizeof(sun.sun_path), "usock");
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	errno = 0;
	r = bind(fd, (struct sockaddr *)&sun, sizeof(sun));
	emit("c218.sock.unix_bind r=%d errno=%d", r, errno);
	{
		int fd2 = socket(AF_UNIX, SOCK_STREAM, 0);
		errno = 0;
		r = bind(fd2, (struct sockaddr *)&sun, sizeof(sun));
		emit("c218.sock.unix_bind_again r=%d errno=%d", r, errno);
		close(fd2);
	}
	r = listen(fd, 4);
	cfd = socket(AF_UNIX, SOCK_STREAM, 0);
	r = r * 10 + connect(cfd, (struct sockaddr *)&sun, sizeof(sun));
	afd = accept(fd, NULL, NULL);
	emit("c218.sock.unix_connect r10=%d accepted=%d", r, afd >= 0);
	write(cfd, "hi", 2);
	memset(buf, 0, sizeof(buf));
	r = recv(afd, buf, sizeof(buf), 0);
	emit("c218.sock.unix_data r=%d eq=%d", r, memcmp(buf, "hi", 2) == 0);
	close(cfd);
	close(afd);
	close(fd);
	unlink("usock");
	write(open("ureg", O_CREAT | O_WRONLY, 0644), "x", 1);
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	snprintf(sun.sun_path, sizeof(sun.sun_path), "ureg");
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	errno = 0;
	r = connect(fd, (struct sockaddr *)&sun, sizeof(sun));
	emit("c218.sock.connect_regular r=%d errno=%d", r, errno);
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	snprintf(sun.sun_path, sizeof(sun.sun_path), "unope-path-xyz");
	errno = 0;
	r = connect(fd, (struct sockaddr *)&sun, sizeof(sun));
	emit("c218.sock.connect_missing r=%d errno=%d", r, errno);
	close(fd);
	(void)st;
	(void)lfd;

	fd = socket(AF_INET, SOCK_STREAM, 0);
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sin.sin_port = 0;
	r = bind(fd, (struct sockaddr *)&sin, sizeof(sin));
	sl = sizeof(sin);
	getsockname(fd, (struct sockaddr *)&sin, &sl);
	closedport = ntohs(sin.sin_port);
	close(fd);
	fd = socket(AF_INET, SOCK_STREAM, 0);
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sin.sin_port = htons((unsigned short)closedport);
	errno = 0;
	r = connect(fd, (struct sockaddr *)&sin, sizeof(sin));
	emit("c218.sock.tcp_closed r=%d errno=%d", r, errno);
	errno = 0;
	one = -7;
	sl = sizeof(one);
	r = getsockopt(fd, 9999, SO_ERROR, &one, &sl);
	emit("c218.sock.getopt_badlevel r=%d errno=%d", r, errno);
	one = -7;
	sl = sizeof(one);
	r = getsockopt(fd, SOL_SOCKET, SO_ERROR, &one, &sl);
	emit("c218.sock.getopt_soerror r=%d val0=%d", r, one == 0);
	close(fd);

	fd = socket(AF_INET, SOCK_DGRAM, 0);
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sin.sin_port = htons((unsigned short)closedport);
	r = connect(fd, (struct sockaddr *)&sin, sizeof(sin));
	r = r * 10 + send(fd, "x", 1, 0);
	{
		struct timespec ts = { 0, 100000000 };
		nanosleep(&ts, NULL);
	}
	fcntl(fd, F_SETFL, O_NONBLOCK);
	errno = 0;
	{
		int tries = 0, r2;

		do {
			errno = 0;
			r2 = (int)recv(fd, buf, sizeof(buf), 0);
			if (r2 >= 0 || errno != EAGAIN)
				break;
			{
				struct timespec ts = { 0, 50000000 };

				nanosleep(&ts, NULL);
			}
		} while (++tries < 40);
		r = r * 1000 + r2;
	}
	emit("c218.sock.udp_closed r1000=%d errno=%d", r, errno);
	close(fd);
}

static void
case_c218_filex2(void)
{
	int dfd, fd, r;
	char cwd[PATH_MAX], abspath[PATH_MAX], buf[64];
	struct stat st1, st2;
	(void)buf;

	case_dir("c218file");
	fd = open("f", O_CREAT | O_RDWR, 0644);
	write(fd, "data", 4);
	close(fd);
	mkdir("d", 0755);
	dfd = open("d", O_RDONLY);
	r = openat(dfd, "inner", O_CREAT | O_WRONLY, 0644);
	emit("c218.file.openat_inner ok=%d stat=%d", r >= 0,
	    stat("d/inner", &st1) == 0);
	if (r >= 0) {
		close(r);
	}
	getcwd(cwd, sizeof(cwd));
	snprintf(abspath, sizeof(abspath), "%s/absf", cwd);
	r = openat(dfd, abspath, O_CREAT | O_WRONLY, 0644);
	emit("c218.file.openat_abs ok=%d stat=%d", r >= 0,
	    stat(abspath, &st1) == 0);
	if (r >= 0) {
		close(r);
	}
	close(dfd);

	symlink("f", "ln");
	errno = 0;
	r = open("ln", O_RDONLY | O_NOFOLLOW);
	emit("c218.file.open_nofollow_link r=%d errno=%d", r, errno);
	if (r >= 0) {
		close(r);
	}
	errno = 0;
	r = open("f", O_CREAT | O_EXCL | O_WRONLY, 0644);
	emit("c218.file.open_excl_exist r=%d errno=%d", r, errno);
	if (r >= 0) {
		close(r);
	}
	r = fstatat(AT_FDCWD, "ln", &st1, AT_SYMLINK_NOFOLLOW);
	emit("c218.file.fstatat_nofollow r=%d islink=%d", r,
	    r == 0 && S_ISLNK(st1.st_mode));
	dfd = open("d", O_RDONLY);
	r = symlinkat("nope-target", dfd, "lnk2");
	{
		ssize_t n = readlinkat(dfd, "lnk2", buf, sizeof(buf) - 1);
		if (n >= 0) {
			buf[n] = 0;
		}
		emit("c218.file.symlinkat_readlinkat r=%d n=%lld eq=%d", r,
		    (long long)n, n == 11 && memcmp(buf, "nope-target", 11) == 0);
	}
	r = mkdirat(dfd, "md", 0755);
	emit("c218.file.mkdirat r=%d stat=%d", r, stat("d/md", &st1) == 0 && S_ISDIR(st1.st_mode));
	close(dfd);
	r = linkat(AT_FDCWD, "ln", AT_FDCWD, "hard_follow", AT_SYMLINK_FOLLOW);
	stat("f", &st1);
	stat("hard_follow", &st2);
	emit("c218.file.linkat_follow r=%d ino_eq_target=%d", r,
	    r == 0 && st1.st_ino == st2.st_ino);
	errno = 0;
	fd = open("f", O_RDONLY);
	r = ftruncate(fd, 100);
	emit("c218.file.ftruncate_rdonly r=%d errno=%d", r, errno);
	close(fd);

	{
		typedef int (*falloc_fn)(int, off_t, off_t);
		typedef int (*closerange_fn)(unsigned int, unsigned int, int);
		falloc_fn fa = (falloc_fn)sym("posix_fallocate");
		closerange_fn cr = (closerange_fn)sym("close_range");
		emit("c218.file.falloc_present=%d closerange_present=%d",
		    fa != NULL, cr != NULL);
		if (fa != NULL) {
			int a = open("fa", O_CREAT | O_RDWR, 0644);
			r = fa(a, 0, 4096);
			stat("fa", &st1);
			emit("c218.file.fallocate r=%d size=%lld", r,
			    (long long)st1.st_size);
			close(a);
		}
		if (cr != NULL) {
			int a = open("f", O_RDONLY);
			int b = open("f", O_RDONLY);
			r = cr((unsigned int)a, (unsigned int)b, 0);
			emit("c218.file.close_range r=%d a_closed=%d b_closed=%d",
			    r, fcntl(a, F_GETFD) == -1 && errno == EBADF,
			    fcntl(b, F_GETFD) == -1 && errno == EBADF);
		}
	}
}

static volatile sig_atomic_t g_c218_flag;

static void
c218_flag_handler(int sig)
{
	(void)sig;
	g_c218_flag = 1;
}

static void
case_c218_sigwait2(void)
{
	sigset_t set, oldset;
	struct sigaction sa;
	struct itimerval it, oit;
	int sig = 0, r, wst;
	pid_t pid;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c218_flag_handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	sigaction(SIGUSR1, &sa, NULL);
	sigaction(SIGUSR2, &sa, NULL);

	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	pthread_sigmask(SIG_BLOCK, &set, &oldset);
	raise(SIGUSR1);
	r = sigwait(&set, &sig);
	emit("c218.sig.sigwait r=%d signo_eq=%d", r, sig == SIGUSR1);
	pthread_sigmask(SIG_SETMASK, &oldset, NULL);

	g_c218_flag = 0;
	sigemptyset(&set);
	sigaddset(&set, SIGUSR2);
	pthread_sigmask(SIG_BLOCK, &set, NULL);
	raise(SIGUSR2);
	{
		sigset_t empt;
		sigemptyset(&empt);
		errno = 0;
		r = sigsuspend(&empt);
		emit("c218.sig.sigsuspend r=%d errno_eintr=%d flag=%d", r,
		    errno == EINTR, g_c218_flag != 0);
	}
	pthread_sigmask(SIG_SETMASK, &oldset, NULL);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = SIG_DFL;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_NOCLDWAIT | SA_NOCLDSTOP;
	sigaction(SIGCHLD, &sa, NULL);
	pid = fork();
	if (pid == 0) {
		_exit(5);
	}
	{
		struct timespec ts = { 0, 100000000 };
		nanosleep(&ts, NULL);
	}
	errno = 0;
	r = (int)waitpid(-1, &wst, WNOHANG);
	emit("c218.sig.nocldwait_reap r=%d errno=%d", r, errno);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = SIG_DFL;
	sigaction(SIGCHLD, &sa, NULL);

	memset(&it, 0, sizeof(it));
	it.it_value.tv_sec = 100;
	r = setitimer(ITIMER_REAL, &it, &oit);
	emit("c218.sig.setitimer r=%d prev_non0=%d", r,
	    oit.it_value.tv_sec > 0 || oit.it_value.tv_usec > 0);
	memset(&it, 0, sizeof(it));
	setitimer(ITIMER_REAL, &it, &oit);
	emit("c218.sig.setitimer_disarm prev99_100=%d",
	    oit.it_value.tv_sec >= 99 && oit.it_value.tv_sec <= 100);
}

static void
case_c218_wait3(void)
{
	pid_t pid, w;
	int wst, r;
	struct rusage ru;

	pid = fork();
	if (pid == 0) {
		raise(SIGSTOP);
		_exit(6);
	}
	wst = 0;
	w = waitpid(pid, &wst, WUNTRACED);
	emit("c218.wait.stopped w_eq=%d stopped=%d", w == pid,
	    WIFSTOPPED(wst) != 0);
	kill(pid, SIGCONT);
	wst = 0;
	w = waitpid(pid, &wst, WCONTINUED);
	emit("c218.wait.continued w_eq=%d continued=%d", w == pid,
	    WIFCONTINUED(wst) != 0);
	wst = 0;
	waitpid(pid, &wst, 0);
	emit("c218.wait.after_cont exit6=%d",
	    WIFEXITED(wst) && WEXITSTATUS(wst) == 6);

	pid = fork();
	if (pid == 0) {
		_exit(0);
	}
	memset(&ru, 0, sizeof(ru));
	w = wait4(pid, &wst, 0, &ru);
	emit("c218.wait.wait4_rusage w_eq=%d maxrss_pos=%d",
	    w == pid, ru.ru_maxrss > 0);

	pid = fork();
	if (pid == 0) {
		pause();
		_exit(3);
	}
	errno = 0;
	r = (int)waitpid(pid, &wst, WNOHANG);
	emit("c218.wait.wnohang_running r0=%d", r == 0);
	kill(pid, SIGKILL);
	waitpid(pid, &wst, 0);
	emit("c218.wait.killed sigkill=%d",
	    WIFSIGNALED(wst) && WTERMSIG(wst) == SIGKILL);

	pid = vfork();
	if (pid == 0) {
		_exit(11);
	}
	wst = 0;
	waitpid(pid, &wst, 0);
	emit("c218.wait.vfork exit11=%d",
	    WIFEXITED(wst) && WEXITSTATUS(wst) == 11);
}


/* C225 new groups: absent4 dlsym round 4, mach_vm copy/msync/rounding,
 * mach semaphore remaining policies/signal_all/wait_signal, portset
 * remaining (get_set_status/insert-move/double-insert/bad sets/mscount),
 * kevent remaining (EVFILT_MACHPORT/SIGNAL-clear counts/poll0-timeout/
 * VNODE delete-twice/TIMER seconds/READ regular-file), mmap remaining
 * (MADV_FREE/ZERO/REUSE-contiguous lengths/MAP_JIT/EXEC/unaligned-offset/
 * PROT_NONE msync), thread policy remaining (truncated/default/bad
 * flavors), sysctl remaining (empty/mib-short/small-buffer/version/
 * swapusage), sync4 (pshared attr/key delete),
 * xattr3 (empty/slash names/NOFOLLOW-on-regular/exact-fit/fget-pos),
 * sockx3 (MSG_PEEK double/iov0-recvmsg/unnamed-unix/abstract-unix/
 * listen-neg/IPv6 loopback/NODELAY). */

#ifndef MADV_ZERO
#define MADV_ZERO 11 /* SDK sys/mman.h; ravyn SDK lacks it */
#endif

static void
case_c222_absent4(void)
{
	static const char *absent[] = {
		"epoll_pwait2", "pidfd_getfd", "open_tree", "bpf", "kcmp",
		"keyctl", "add_key", "personality", "prctl", "sched_setattr",
		"sched_getattr", "setns", "io_pgetevents", "process_vm_readv",
		"process_vm_writev", "fanotify_mark", "inotify_init1",
		"eventfd2", "timerfd_gettime", "signalfd4", NULL
	};
	static const char *present[] = {
		"mach_vm_copy", "mach_vm_msync", "semaphore_signal_all",
		"semaphore_timedwait_signal", "semaphore_wait_signal",
		"thread_policy_set", "thread_policy_get",
		"mach_port_get_set_status", "mach_port_set_mscount", "kevent64",
		"mincore", "msync", "madvise", "posix_madvise", "mlockall",
		"mach_absolute_time", NULL
	};
	size_t i;

	for (i = 0; absent[i] != NULL; i++) {
		emit("c222.absent.%s present=%d", absent[i],
		    sym(absent[i]) != NULL);
	}
	for (i = 0; present[i] != NULL; i++) {
		emit("c222.present.%s present=%d", present[i],
		    sym(present[i]) != NULL);
	}
}

static void
case_c222_machvm4(void)
{
	mach_vm_address_t addr = 0, dst = 0;
	kern_return_t kr, kr2;
	size_t pg = (size_t)getpagesize();
	char byte = 0;
	mach_vm_size_t one;

	kr = mach_vm_allocate(mach_task_self(), &addr, pg * 2,
	    VM_FLAGS_ANYWHERE);
	emit("c222.mvm.alloc2 kr=%d nz=%d", kr, addr != 0);
	if (kr != KERN_SUCCESS) {
		return;
	}
	*(volatile unsigned char *)addr = 0x11;
	*(volatile unsigned char *)(addr + pg) = 0x22;
	kr = mach_vm_allocate(mach_task_self(), &dst, pg * 2,
	    VM_FLAGS_ANYWHERE);
	kr2 = mach_vm_copy(mach_task_self(), addr, pg * 2, dst);
	emit("c222.mvm.copy_alloc kr=%d copy_kr=%d bytes=%d", kr, kr2,
	    kr == KERN_SUCCESS && kr2 == KERN_SUCCESS &&
	    *(volatile unsigned char *)dst == 0x11 &&
	    *(volatile unsigned char *)(dst + pg) == 0x22);
	emit("c222.mvm.copy_zero kr=%d",
	    (int)mach_vm_copy(mach_task_self(), addr, 0, dst));
	emit("c222.mvm.copy_self kr=%d intact=%d",
	    (int)mach_vm_copy(mach_task_self(), addr, pg, addr),
	    *(volatile unsigned char *)addr == 0x11);
	emit("c222.mvm.copy_far_src_non0=%d",
	    mach_vm_copy(mach_task_self(), 0x100000000000ULL, pg, dst) != 0);
	emit("c222.mvm.copy_far_dst_non0=%d intact=%d",
	    mach_vm_copy(mach_task_self(), addr, pg,
	    0x100000000000ULL) != 0,
	    *(volatile unsigned char *)addr == 0x11);
	emit("c222.mvm.msync_sync kr=%d async=%d zero=%d far_non0=%d",
	    (int)mach_vm_msync(mach_task_self(), addr, pg * 2,
	    VM_SYNC_SYNCHRONOUS),
	    (int)mach_vm_msync(mach_task_self(), addr, pg * 2,
	    VM_SYNC_ASYNCHRONOUS),
	    (int)mach_vm_msync(mach_task_self(), addr, 0,
	    VM_SYNC_SYNCHRONOUS),
	    mach_vm_msync(mach_task_self(), 0x100000000000ULL, pg,
	    VM_SYNC_SYNCHRONOUS) != 0);
	emit("c222.mvm.inherit_far_non0=%d",
	    mach_vm_inherit(mach_task_self(), 0x100000000000ULL, pg,
	    VM_INHERIT_SHARE) != 0);
	emit("c222.mvm.dealloc0 kr=%d",
	    (int)mach_vm_deallocate(mach_task_self(), addr, 0));
	emit("c222.mvm.protect_len1 kr=%d byte_intact=%d",
	    (int)mach_vm_protect(mach_task_self(), addr, 1, FALSE,
	    VM_PROT_READ | VM_PROT_WRITE),
	    *(volatile unsigned char *)addr == 0x11);
	kr = mach_vm_deallocate(mach_task_self(), addr, pg);
	one = 1;
	byte = 0;
	kr2 = mach_vm_read_overwrite(mach_task_self(), addr + pg, 1,
	    (mach_vm_address_t)&byte, &one);
	emit("c222.mvm.dealloc_first kr=%d second_intact=%d byte=%d", kr,
	    kr2 == KERN_SUCCESS && byte == 0x22, byte);
	mach_vm_deallocate(mach_task_self(), addr + pg, pg);
	mach_vm_deallocate(mach_task_self(), dst, pg * 2);
}

static semaphore_t g_c222_wait_sem;
static semaphore_t g_c222_sig_sem;
static kern_return_t g_c222_waitsig_kr;

static void *
c222_sem_thread(void *arg)
{
	(void)arg;
	g_c222_waitsig_kr = semaphore_wait_signal(g_c222_wait_sem,
	    g_c222_sig_sem);
	return NULL;
}

static semaphore_t g_c222_wake_sem;
static volatile int g_c222_wake_count;

static void *
c222_sem_waiter(void *arg)
{
	(void)arg;
	if (semaphore_wait(g_c222_wake_sem) == KERN_SUCCESS) {
		g_c222_wake_count++;
	}
	return NULL;
}

static void
case_c222_machsem2(void)
{
	semaphore_t sem;
	pthread_t th;
	kern_return_t kr;
	int r, r2;

	kr = semaphore_create(mach_task_self(), &sem, 0x99, 0);
	emit("c222.msem.create_badpolicy kr=%d non0=%d", (int)kr, kr != 0);
	if (kr == KERN_SUCCESS) {
		semaphore_destroy(mach_task_self(), sem);
	}
	kr = semaphore_create(mach_task_self(), &sem, SYNC_POLICY_FIFO, -1);
	emit("c222.msem.create_negval kr=%d non0=%d", (int)kr, kr != 0);
	if (kr == KERN_SUCCESS) {
		emit("c222.msem.negval_timedwait0 kr=%d",
		    (int)semaphore_timedwait(sem, (mach_timespec_t) { 0, 0 }));
		semaphore_destroy(mach_task_self(), sem);
	}
	kr = semaphore_create(mach_task_self(), &sem, SYNC_POLICY_FIFO, 0);
	emit("c222.msem.create kr=%d", (int)kr);
	if (kr != KERN_SUCCESS) {
		return;
	}
	emit("c222.msem.signal_null non0=%d",
	    semaphore_signal(MACH_PORT_NULL) != 0);
	emit("c222.msem.timedwait_future30 kr=%d",
	    (int)semaphore_timedwait(sem, (mach_timespec_t) { 0, 30000000 }));
	{
		int woke1 = 0, woke2 = 0;
		pthread_t w1, w2;
		g_c222_wake_sem = sem;
		g_c222_wake_count = 0;
		r = pthread_create(&w1, NULL, c222_sem_waiter, NULL);
		r2 = pthread_create(&w2, NULL, c222_sem_waiter, NULL);
		emit("c222.msem.signal_all_threads create=%d/%d", r == 0,
		    r2 == 0);
		if (r == 0 && r2 == 0) {
			struct timespec ts = { 0, 50000000 };
			nanosleep(&ts, NULL);
			emit("c222.msem.signal_all kr=%d",
			    (int)semaphore_signal_all(sem));
			pthread_join(w1, NULL);
			pthread_join(w2, NULL);
			woke1 = g_c222_wake_count >= 1;
			woke2 = g_c222_wake_count >= 2;
		}
		emit("c222.msem.signal_all_woke woke1=%d woke2=%d count=%d",
		    woke1, woke2, g_c222_wake_count);
	}
	emit("c222.msem.destroy kr=%d destroy2_non0=%d",
	    (int)semaphore_destroy(mach_task_self(), sem),
	    semaphore_destroy(mach_task_self(), sem) != 0);

	kr = semaphore_create(mach_task_self(), &sem, SYNC_POLICY_LIFO, 1);
	emit("c222.msem.lifo_create kr=%d wait=%d", (int)kr,
	    kr == KERN_SUCCESS ? (int)semaphore_wait(sem) : 99);
	if (kr == KERN_SUCCESS) {
		semaphore_destroy(mach_task_self(), sem);
	}
	kr = semaphore_create(mach_task_self(), &sem,
	    SYNC_POLICY_FIXED_PRIORITY, 0);
	emit("c222.msem.fixedpri_create kr=%d", (int)kr);
	if (kr == KERN_SUCCESS) {
		semaphore_signal(sem);
		emit("c222.msem.fixedpri_wait kr=%d",
		    (int)semaphore_wait(sem));
		semaphore_destroy(mach_task_self(), sem);
	}

	g_c222_wait_sem = MACH_PORT_NULL;
	g_c222_sig_sem = MACH_PORT_NULL;
	g_c222_waitsig_kr = 99;
	r = 0;
	if (semaphore_create(mach_task_self(), &g_c222_wait_sem,
	    SYNC_POLICY_FIFO, 0) == KERN_SUCCESS &&
	    semaphore_create(mach_task_self(), &g_c222_sig_sem,
	    SYNC_POLICY_FIFO, 0) == KERN_SUCCESS) {
		r = pthread_create(&th, NULL, c222_sem_thread, NULL);
	}
	emit("c222.msem.waitsig_create r=%d ok=%d", r,
	    g_c222_wait_sem != MACH_PORT_NULL &&
	    g_c222_sig_sem != MACH_PORT_NULL);
	if (r == 0) {
		struct timespec ts = { 0, 50000000 };
		kern_return_t sk;
		nanosleep(&ts, NULL);
		sk = semaphore_signal(g_c222_wait_sem);
		pthread_join(th, NULL);
		emit("c222.msem.waitsig signal_kr=%d thread_kr=%d", (int)sk,
		    (int)g_c222_waitsig_kr);
		emit("c222.msem.waitsig_after sig_tw0=%d wait_tw0=%d",
		    (int)semaphore_timedwait(g_c222_sig_sem,
		    (mach_timespec_t) { 0, 0 }),
		    (int)semaphore_timedwait(g_c222_wait_sem,
		    (mach_timespec_t) { 0, 0 }));
	}
	if (g_c222_wait_sem != MACH_PORT_NULL) {
		semaphore_destroy(mach_task_self(), g_c222_wait_sem);
	}
	if (g_c222_sig_sem != MACH_PORT_NULL) {
		semaphore_destroy(mach_task_self(), g_c222_sig_sem);
	}
}

static void
case_c222_portset2(void)
{
	mach_port_t p = MACH_PORT_NULL, set = MACH_PORT_NULL;
	mach_port_t set2 = MACH_PORT_NULL;
	mach_port_name_array_t members = NULL;
	mach_msg_type_number_t cnt = 0;
	kern_return_t kr, kr2;
	mach_msg_return_t mr;
	mach_msg_header_t hdr;
	char rbuf[128];
	mach_msg_header_t *rhdr = (mach_msg_header_t *)rbuf;

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
	mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);
	kr2 = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET,
	    &set);
	emit("c222.ps.alloc kr=%d set_kr=%d", kr, kr2);
	if (kr != KERN_SUCCESS || kr2 != KERN_SUCCESS) {
		return;
	}
	emit("c222.ps.insert kr=%d insert2=%d",
	    (int)mach_port_insert_member(mach_task_self(), p, set),
	    (int)mach_port_insert_member(mach_task_self(), p, set));
	cnt = 0;
	members = NULL;
	kr = mach_port_get_set_status(mach_task_self(), set, &members, &cnt);
	emit("c222.ps.status kr=%d cnt1=%d member_eq=%d", kr, cnt == 1,
	    members != NULL && cnt >= 1 && members[0] == p);
	if (members != NULL) {
		vm_deallocate(mach_task_self(), (vm_address_t)members,
		    cnt * sizeof(mach_port_name_t));
		members = NULL;
	}
	kr2 = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET,
	    &set2);
	emit("c222.ps.insert_move kr=%d",
	    (int)mach_port_insert_member(mach_task_self(), p, set2));
	cnt = 99;
	members = NULL;
	kr = mach_port_get_set_status(mach_task_self(), set, &members, &cnt);
	emit("c222.ps.oldset kr=%d cnt0=%d set2_kr=%d", kr, cnt == 0, kr2);
	if (members != NULL) {
		vm_deallocate(mach_task_self(), (vm_address_t)members,
		    cnt * sizeof(mach_port_name_t));
		members = NULL;
	}
	cnt = 0;
	kr = mach_port_get_set_status(mach_task_self(), set2, &members, &cnt);
	emit("c222.ps.newset kr=%d cnt1=%d member_eq=%d", kr, cnt == 1,
	    members != NULL && cnt >= 1 && members[0] == p);
	if (members != NULL) {
		vm_deallocate(mach_task_self(), (vm_address_t)members,
		    cnt * sizeof(mach_port_name_t));
		members = NULL;
	}
	emit("c222.ps.move_member_self kr=%d",
	    (int)mach_port_move_member(mach_task_self(), p, p));
	memset(&hdr, 0, sizeof(hdr));
	hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
	hdr.msgh_remote_port = p;
	hdr.msgh_id = 4243;
	hdr.msgh_size = sizeof(hdr);
	mr = mach_msg(&hdr, MACH_SEND_MSG, sizeof(hdr), 0, MACH_PORT_NULL, 0,
	    MACH_PORT_NULL);
	memset(rbuf, 0, sizeof(rbuf));
	{
		mach_msg_return_t rr = mach_msg(rhdr,
		    MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), set2,
		    1000, MACH_PORT_NULL);
		emit("c222.ps.set_recv send_ok=%d recv_ok=%d id4243=%d",
		    mr == MACH_MSG_SUCCESS, rr == MACH_MSG_SUCCESS,
		    (int)rhdr->msgh_id == 4243);
	}
	emit("c222.ps.extract kr=%d extract2_non0=%d",
	    (int)mach_port_extract_member(mach_task_self(), p, set2),
	    mach_port_extract_member(mach_task_self(), p, set2) != 0);
	emit("c222.ps.insert_nullset_non0=%d insert_nullmember_non0=%d",
	    mach_port_insert_member(mach_task_self(), p,
	    MACH_PORT_NULL) != 0,
	    mach_port_insert_member(mach_task_self(), MACH_PORT_NULL,
	    set) != 0);
	emit("c222.ps.set_mscount kr=%d",
	    (int)mach_port_set_mscount(mach_task_self(), p, 0));
	mach_port_deallocate(mach_task_self(), p);
	mach_port_deallocate(mach_task_self(), set);
	mach_port_deallocate(mach_task_self(), set2);
}

static void
case_c222_kqev(void)
{
	int kq, fd, p[2], r, n;
	struct kevent ev, out[4];
	struct timespec ts = { 2, 0 }, tz = { 0, 0 };
	mach_port_t mp = MACH_PORT_NULL, set = MACH_PORT_NULL;
	kern_return_t kr;

	(void)kr;
	kq = kqueue();
	emit("c222.kq.create ok=%d", kq >= 0);
	if (kq < 0) {
		return;
	}
	write_file("kf", "hello", 0644);
	fd = open("kf", O_RDONLY);
	EV_SET(&ev, (uintptr_t)fd, EVFILT_READ, EV_ADD, 0, 0, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	memset(out, 0, sizeof(out));
	n = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c222.kq.regfile_read add=%d n=%d data5=%d filt=%d", r == 0, n,
	    n > 0 && out[0].data == 5, n > 0 && out[0].filter == EVFILT_READ);
	EV_SET(&ev, (uintptr_t)fd, EVFILT_READ, EV_DELETE, 0, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	close(fd);

	{
		sigset_t ss;
		sigemptyset(&ss);
		sigaddset(&ss, SIGUSR1);
		pthread_sigmask(SIG_BLOCK, &ss, NULL);
		EV_SET(&ev, SIGUSR1, EVFILT_SIGNAL, EV_ADD | EV_CLEAR, 0, 0, NULL);
		r = kevent(kq, &ev, 1, NULL, 0, NULL);
		kill(getpid(), SIGUSR1);
		kill(getpid(), SIGUSR1);
		memset(out, 0, sizeof(out));
		n = kevent(kq, NULL, 0, out, 4, &ts);
		emit("c222.kq.signal_clear add=%d n=%d data_ge1=%d data=%llu",
		    r == 0, n, n > 0 && out[0].data >= 1,
		    n > 0 ? (unsigned long long)out[0].data : 0ULL);
		memset(out, 0, sizeof(out));
		n = kevent(kq, NULL, 0, out, 4, &tz);
		emit("c222.kq.signal_clear_second n=%d", n);
		EV_SET(&ev, SIGUSR1, EVFILT_SIGNAL, EV_DELETE, 0, 0, NULL);
		kevent(kq, &ev, 1, NULL, 0, NULL);
		/* SIGUSR1 stays blocked: unblocking delivers the pending
		 * kills and the default action terminates the case. */
	}

	pipe(p);
	EV_SET(&ev, (uintptr_t)p[0], EVFILT_READ, EV_ADD, 0, 0, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	memset(out, 0, sizeof(out));
	n = kevent(kq, NULL, 0, out, 4, &tz);
	emit("c222.kq.poll0_empty add=%d n=%d", r == 0, n);
	write(p[1], "x", 1);
	memset(out, 0, sizeof(out));
	n = kevent(kq, NULL, 0, out, 4, &tz);
	emit("c222.kq.poll0_ready n=%d data1=%d", n,
	    n > 0 && out[0].data == 1);
	EV_SET(&ev, (uintptr_t)p[0], EVFILT_READ, EV_DELETE, 0, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	close(p[0]);
	close(p[1]);

	fd = open("kf", O_RDONLY);
	EV_SET(&ev, (uintptr_t)fd, EVFILT_VNODE, EV_ADD, NOTE_DELETE, 0, NULL);
	kevent(kq, &ev, 1, NULL, 0, NULL);
	EV_SET(&ev, (uintptr_t)fd, EVFILT_VNODE, EV_DELETE, 0, 0, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c222.kq.vnode_del1 r=%d", r);
	EV_SET(&ev, (uintptr_t)fd, EVFILT_VNODE, EV_DELETE, 0, 0, NULL);
	errno = 0;
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c222.kq.vnode_del2 r=%d errno=%d", r, errno);
	close(fd);

	EV_SET(&ev, 4242, EVFILT_TIMER, EV_ADD | EV_ONESHOT, NOTE_SECONDS, 1,
	    NULL);
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	memset(out, 0, sizeof(out));
	n = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c222.kq.timer_seconds add=%d n=%d filt=%d", r == 0, n,
	    n > 0 && out[0].filter == EVFILT_TIMER);

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &mp);
	mach_port_insert_right(mach_task_self(), mp, mp,
	    MACH_MSG_TYPE_MAKE_SEND);
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &set);
	kr = mach_port_insert_member(mach_task_self(), mp, set);
	EV_SET(&ev, (uintptr_t)set, EVFILT_MACHPORT, EV_ADD, 0, 0, NULL);
	errno = 0;
	r = kevent(kq, &ev, 1, NULL, 0, NULL);
	emit("c222.kq.machport_add kr=%d r=%d errno=%d", (int)kr, r, errno);
	{
		mach_msg_header_t hdr;
		memset(&hdr, 0, sizeof(hdr));
		hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
		hdr.msgh_remote_port = mp;
		hdr.msgh_id = 777;
		hdr.msgh_size = sizeof(hdr);
		mach_msg(&hdr, MACH_SEND_MSG, sizeof(hdr), 0, MACH_PORT_NULL, 0,
		    MACH_PORT_NULL);
	}
	memset(out, 0, sizeof(out));
	n = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c222.kq.machport n=%d filt=%d ident_set=%d data_member=%d",
	    n, n > 0 && out[0].filter == EVFILT_MACHPORT,
	    n > 0 && out[0].ident == (uintptr_t)set,
	    n > 0 && out[0].data == (uintptr_t)mp);
	{
		char rbuf[128];
		mach_msg_header_t *rh = (mach_msg_header_t *)rbuf;
		mach_msg_return_t mr;
		memset(rbuf, 0, sizeof(rbuf));
		mr = mach_msg(rh, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
		    sizeof(rbuf), mp, 1000, MACH_PORT_NULL);
		emit("c222.kq.machport_drain mr_ok=%d id777=%d",
		    mr == MACH_MSG_SUCCESS, (int)rh->msgh_id == 777);
	}
	mach_port_deallocate(mach_task_self(), mp);
	mach_port_deallocate(mach_task_self(), set);
	close(kq);
}

static void
case_c222_mmap4(void)
{
	size_t pg = (size_t)getpagesize();
	char *p, *q;
	int fd, r, r2;
	char vec[4];

	case_dir("mmap4");
	p = mmap(NULL, pg * 2, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	emit("c222.mm.alloc2 ok=%d", p != MAP_FAILED);
	if (p != MAP_FAILED) {
		p[0] = 7;
		p[pg] = 8;
		memset(vec, 0, sizeof(vec));
		r = mincore(p, pg * 2, vec);
		emit("c222.mm.mincore2 r=%d resident=%d", r,
		    (vec[0] & 1) + (vec[1] & 1));
		r = madvise(p, pg, MADV_FREE);
		emit("c222.mm.madv_free r=%d byte0=%d", r, p[0] == 0);
		p[0] = 9;
		errno = 0;
		r = madvise(p, pg, MADV_ZERO);
		emit("c222.mm.madv_zero r=%d errno=%d byte0=%d", r, errno,
		    p[0] == 0);
		r = madvise(p, pg, MADV_FREE_REUSABLE);
		r2 = madvise(p, pg, MADV_FREE_REUSE);
		emit("c222.mm.madv_reuse r=%d reuse=%d", r, r2);
		r = madvise((char *)0x100000000000ULL, pg, MADV_DONTNEED);
		emit("c222.mm.madv_far r=%d errno=%d", r, errno);
		mprotect(p, pg * 2, PROT_NONE);
		errno = 0;
		r = msync(p, pg, MS_SYNC);
		emit("c222.mm.msync_none r=%d errno=%d", r, errno);
		munmap(p, pg * 2);
	}
	p = mmap(NULL, pg, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE | MAP_JIT, -1, 0);
	emit("c222.mm.map_jit ok=%d byte=%d", p != MAP_FAILED,
	    p != MAP_FAILED ? (p[0] = 3, p[0]) : -1);
	if (p != MAP_FAILED) {
		munmap(p, pg);
	}
	p = mmap(NULL, pg, PROT_READ | PROT_WRITE | PROT_EXEC,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	emit("c222.mm.map_rwx ok=%d", p != MAP_FAILED);
	if (p != MAP_FAILED) {
		munmap(p, pg);
	}
	p = mmap(NULL, pg, PROT_READ | PROT_EXEC,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	emit("c222.mm.map_rx ok=%d byte0=%d", p != MAP_FAILED,
	    p != MAP_FAILED ? p[0] : -1);
	if (p != MAP_FAILED) {
		munmap(p, pg);
	}
	fd = open("mf", O_CREAT | O_RDWR, 0644);
	write(fd, "AB", 2);
	if (ftruncate(fd, (off_t)pg * 2) == 0) {
	}
	p = mmap(NULL, pg * 2, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	emit("c222.mm.map_file2 ok=%d byte_pg=%d", p != MAP_FAILED,
	    p != MAP_FAILED ? p[pg] : -1);
	errno = 0;
	q = mmap(NULL, pg, PROT_READ, MAP_SHARED, fd, 1);
	emit("c222.mm.map_unaligned_off failed=%d errno=%d",
	    q == MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		p[0] = 'C';
		q = mmap(p + pg, pg, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0);
		emit("c222.mm.fixed_mid q_eq=%d zero=%d first_intact=%d",
		    q == p + pg, q != MAP_FAILED && q[0] == 0, p[0] == 'C');
		munmap(p, pg * 2);
	}
	close(fd);
	r = posix_madvise((char *)0x100000000000ULL, pg, POSIX_MADV_WILLNEED);
	emit("c222.mm.posix_madv_willneed_far r=%d errno=%d", r, errno);
}

static void
case_c222_thrpol2(void)
{
	thread_t thr;
	policy_timeshare_info_data_t pts, before;
	mach_msg_type_number_t cnt;
	boolean_t def;
	kern_return_t kr;
	thread_basic_info_data_t tbi;
	mach_msg_type_number_t tcnt;

	thr = mach_thread_self();
	memset(&pts, 0, sizeof(pts));
	cnt = 0;
	def = 0;
	kr = thread_policy_get(thr, POLICY_TIMESHARE,
	    (thread_policy_t)&pts, &cnt, &def);
	emit("c222.tp.get_cnt0 kr=%d cnt=%u def=%d", (int)kr, cnt, def);
	cnt = 1;
	kr = thread_policy_get(thr, POLICY_TIMESHARE,
	    (thread_policy_t)&pts, &cnt, &def);
	emit("c222.tp.get_cnt1 kr=%d cnt=%u", (int)kr, cnt);
	cnt = POLICY_TIMESHARE_INFO_COUNT;
	memset(&pts, 0, sizeof(pts));
	kr = thread_policy_get(thr, POLICY_TIMESHARE,
	    (thread_policy_t)&pts, &cnt, &def);
	before = pts;
	emit("c222.tp.get_full kr=%d cnt_eq=%d def=%d", (int)kr,
	    cnt == POLICY_TIMESHARE_INFO_COUNT, def);
	kr = thread_policy_set(thr, POLICY_TIMESHARE,
	    (thread_policy_t)&before, POLICY_TIMESHARE_INFO_COUNT - 1);
	emit("c222.tp.set_trunc kr=%d non0=%d", (int)kr, kr != 0);
	kr = thread_policy_set(thr, POLICY_TIMESHARE,
	    (thread_policy_t)&before, POLICY_TIMESHARE_INFO_COUNT);
	emit("c222.tp.set_same kr=%d", (int)kr);
	cnt = POLICY_TIMESHARE_INFO_COUNT;
	memset(&pts, 0, sizeof(pts));
	def = 1;
	kr = thread_policy_get(thr, POLICY_TIMESHARE,
	    (thread_policy_t)&pts, &cnt, &def);
	emit("c222.tp.get_default kr=%d def=%d base_pos=%d", (int)kr, def,
	    pts.base_priority > 0);
	cnt = POLICY_TIMESHARE_INFO_COUNT;
	kr = thread_policy_get(thr, 0x7777, (thread_policy_t)&pts, &cnt, &def);
	emit("c222.tp.get_badflavor kr=%d non0=%d", (int)kr, kr != 0);
	kr = thread_policy_set(THREAD_NULL, POLICY_TIMESHARE,
	    (thread_policy_t)&before, POLICY_TIMESHARE_INFO_COUNT);
	emit("c222.tp.set_null non0=%d", kr != 0);
	memset(&tbi, 0, sizeof(tbi));
	tcnt = 1;
	kr = thread_info(thr, THREAD_BASIC_INFO, (thread_info_t)&tbi, &tcnt);
	emit("c222.tp.thread_info_cnt1 kr=%d tcnt=%u full=%d", (int)kr, tcnt,
	    tcnt == THREAD_BASIC_INFO_COUNT);
	mach_port_deallocate(mach_task_self(), thr);
}

static void
case_c222_sysctl4(void)
{
	char buf[128];
	size_t sz;
	int r, v, mib[3];

	memset(buf, 0, sizeof(buf));
	sz = sizeof(buf);
	errno = 0;
	r = sysctlbyname("", buf, &sz, NULL, 0);
	emit("c222.sys.empty_name r=%d errno=%d", r, errno);
	mib[0] = CTL_KERN;
	errno = 0;
	sz = sizeof(v);
	r = sysctl(mib, 1, &v, &sz, NULL, 0);
	emit("c222.sys.mib_len1 r=%d errno=%d", r, errno);
	errno = 0;
	r = sysctl(mib, 0, &v, &sz, NULL, 0);
	emit("c222.sys.mib_len0 r=%d errno=%d", r, errno);
	sz = 1;
	errno = 0;
	r = sysctlbyname("hw.pagesize", buf, &sz, NULL, 0);
	emit("c222.sys.pagesize_small r=%d errno=%d len_out=%d", r, errno,
	    (int)sz);
	sz = 0;
	errno = 0;
	r = sysctlbyname("kern.argmax", buf, &sz, NULL, 0);
	emit("c222.sys.argmax_len0 r=%d errno=%d len_out=%d", r, errno,
	    (int)sz);
	sz = sizeof(buf);
	memset(buf, 0, sizeof(buf));
	r = sysctlbyname("kern.version", buf, &sz, NULL, 0);
	emit("c222.sys.version r=%d len_pos=%d nonempty=%d", r, sz > 16,
	    buf[0] != '\0');
	sz = sizeof(v);
	v = -7;
	r = sysctlbyname("kern.securelevel", &v, &sz, NULL, 0);
	emit("c222.sys.securelevel r=%d sz4=%d val_ge0=%d", r,
	    sz == sizeof(int), v >= 0);
	mib[0] = CTL_KERN;
	mib[1] = KERN_PROC;
	mib[2] = KERN_PROC_PID;
	sz = sizeof(v);
	errno = 0;
	r = sysctl(mib, 3, &v, &sz, NULL, 0);
	emit("c222.sys.kernproc_len3 r=%d errno=%d", r, errno);
	memset(buf, 0, sizeof(buf));
	sz = sizeof(buf);
	r = sysctlbyname("vm.swapusage", buf, &sz, NULL, 0);
	emit("c222.sys.swapusage r=%d sz_pos=%d", r, sz > 0);
	sz = 7;
	memset(buf, 0, sizeof(buf));
	r = sysctlbyname("kern.argmax", buf, &sz, NULL, 0);
	emit("c222.sys.argmax_len7 r=%d sz=%d", r, (int)sz);
}

static pthread_key_t g_c222_key;
static pthread_cond_t g_c222_cond = PTHREAD_COND_INITIALIZER;

static void
case_c222_sync4(void)
{
	pthread_mutexattr_t ma;
	int r, r2, pshared = -1;

	r = pthread_mutexattr_init(&ma);
	r2 = pthread_mutexattr_setpshared(&ma, 999);
	emit("c222.sync.pshared_bad init=%d set=%d einval=%d", r, r2,
	    r2 == EINVAL);
	r = pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_PRIVATE);
	r2 = pthread_mutexattr_getpshared(&ma, &pshared);
	emit("c222.sync.pshared_priv set=%d get=%d eq=%d", r, r2,
	    pshared == PTHREAD_PROCESS_PRIVATE);
	r = pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_SHARED);
	r2 = pthread_mutexattr_getpshared(&ma, &pshared);
	emit("c222.sync.pshared_shared set=%d get=%d eq=%d", r, r2,
	    pshared == PTHREAD_PROCESS_SHARED);
	pthread_mutexattr_destroy(&ma);

	r = pthread_key_create(&g_c222_key, NULL);
	pthread_setspecific(g_c222_key, (void *)5);
	r2 = pthread_getspecific(g_c222_key) != NULL;
	pthread_key_delete(g_c222_key);
	emit("c222.sync.key_delete create=%d val=%d after_null=%d",
	    r == 0, r2, pthread_getspecific(g_c222_key) == NULL);
	errno = 0;
	r = pthread_setspecific(g_c222_key, (void *)6);
	emit("c222.sync.key_set_deleted r=%d errno=%d", r, errno);
}

static void
case_c222_xattr3(void)
{
	int fd, r;
	char buf[32];

	case_dir("xattr3");
	write_file("xf", "data", 0644);
	errno = 0;
	r = setxattr("xf", "", "v", 1, 0, 0);
	emit("c222.xattr.empty_name r=%d errno=%d", r, errno);
	errno = 0;
	r = setxattr("xf", "a/b", "v", 1, 0, 0);
	emit("c222.xattr.slash_name r=%d errno=%d", r, errno);
	errno = 0;
	r = setxattr("xf", "user.x", "new", 3, 0, XATTR_NOFOLLOW);
	emit("c222.xattr.set_nofollow_reg r=%d errno=%d", r, errno);
	memset(buf, 0, sizeof(buf));
	r = (int)getxattr("xf", "user.x", buf, 3, 0, 0);
	emit("c222.xattr.get_exactfit r=%d eq=%d", r,
	    r == 3 && memcmp(buf, "new", 3) == 0);
	fd = open("xf", O_RDWR);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	r = (int)fgetxattr(fd, "user.x", buf, sizeof(buf), 5, 0);
	emit("c222.xattr.fget_pos5 r=%d eq=%d errno=%d", r,
	    r == 3 && memcmp(buf, "new", 3) == 0, errno);
	errno = 0;
	r = (int)getxattr("xf", "user.missing", buf, sizeof(buf), 0,
	    XATTR_NOFOLLOW);
	emit("c222.xattr.get_missing_nf r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)fremovexattr(fd, "user.x", 0);
	emit("c222.xattr.fremove_nf_pos r=%d errno=%d", r, errno);
	close(fd);
}

static void
case_c222_sockx3(void)
{
	int sv[2], ls, r, r2, bindr, nd = 0, ka = 0;
	socklen_t nlen;
	char b1[16], b2[16];
	ssize_t n1, n2;
	struct sockaddr_un un;
	socklen_t ulen;
	int ab;
	struct sockaddr_in in4;
	struct sockaddr_in6 in6, got6;
	socklen_t l6;

	r = socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	emit("c222.sock.pair r=%d", r);
	if (r != 0) {
		return;
	}
	write(sv[1], "hello", 5);
	memset(b1, 0, sizeof(b1));
	memset(b2, 0, sizeof(b2));
	n1 = recv(sv[0], b1, 5, MSG_PEEK | MSG_DONTWAIT);
	n2 = recv(sv[0], b2, 5, MSG_PEEK);
	emit("c222.sock.peek n1=%d n2=%d eq=%d", (int)n1, (int)n2,
	    memcmp(b1, b2, 5) == 0 && memcmp(b1, "hello", 5) == 0);
	n1 = recv(sv[0], b1, 5, 0);
	emit("c222.sock.peek_drain n=%d eq=%d", (int)n1,
	    memcmp(b1, "hello", 5) == 0);
	{
		struct iovec ziov;
		struct msghdr zm;
		ziov.iov_base = NULL;
		ziov.iov_len = 0;
		memset(&zm, 0, sizeof(zm));
		zm.msg_iov = &ziov;
		zm.msg_iovlen = 0;
		errno = 0;
		n1 = recvmsg(sv[0], &zm, MSG_DONTWAIT);
		emit("c222.sock.recvmsg_iov0 n=%d errno=%d", (int)n1, errno);
	}
	memset(&un, 0, sizeof(un));
	ulen = sizeof(un);
	r = getsockname(sv[0], (struct sockaddr *)&un, &ulen);
	emit("c222.sock.unnamed r=%d len0=%d fam_unix=%d", r, ulen == 0,
	    un.sun_family == AF_UNIX);
	close(sv[0]);
	close(sv[1]);

	ab = socket(AF_UNIX, SOCK_STREAM, 0);
	memset(&un, 0, sizeof(un));
	un.sun_family = AF_UNIX;
	un.sun_len = 3;
	memcpy(un.sun_path + 1, "absname", 7);
	errno = 0;
	r = bind(ab, (struct sockaddr *)&un, 10);
	emit("c222.sock.abstract_bind r=%d errno=%d", r, errno);
	close(ab);

	ls = socket(AF_INET, SOCK_STREAM, 0);
	memset(&in4, 0, sizeof(in4));
	in4.sin_family = AF_INET;
	in4.sin_addr.s_addr = htonl(0x7f000001);
	bindr = bind(ls, (struct sockaddr *)&in4, sizeof(in4));
	errno = 0;
	r = listen(ls, -1);
	emit("c222.sock.listen_neg bind0=%d r=%d errno=%d", bindr == 0, r,
	    errno);
	nlen = sizeof(nd);
	r = setsockopt(ls, IPPROTO_TCP, TCP_NODELAY, &(int) { 1 }, sizeof(int));
	(void)r;
	nd = 0;
	getsockopt(ls, IPPROTO_TCP, TCP_NODELAY, &nd, &nlen);
	emit("c222.sock.nodelay val=%d", nd);
	nlen = sizeof(ka);
	ka = 0;
	r = setsockopt(ls, SOL_SOCKET, SO_KEEPALIVE, &(int) { 1 }, sizeof(int));
	getsockopt(ls, SOL_SOCKET, SO_KEEPALIVE, &ka, &nlen);
	emit("c222.sock.keepalive set=%d val=%d", r, ka);
	close(ls);

	memset(&in6, 0, sizeof(in6));
	in6.sin6_family = AF_INET6;
	in6.sin6_addr = in6addr_loopback;
	ls = socket(AF_INET6, SOCK_STREAM, 0);
	errno = 0;
	r = ls >= 0 ? bind(ls, (struct sockaddr *)&in6, sizeof(in6)) : -1;
	memset(&got6, 0, sizeof(got6));
	l6 = sizeof(got6);
	r2 = ls >= 0 ? getsockname(ls, (struct sockaddr *)&got6, &l6) : -9;
	emit("c222.sock.v6_loopback bind=%d getsock=%d fam6=%d port_pos=%d err=%d",
	    r, r2, got6.sin6_family == AF_INET6, ntohs(got6.sin6_port) > 0,
	    errno);
	if (ls >= 0) {
		close(ls);
	}
}

#ifndef VM_PURGABLE_SET_STATE
#define VM_PURGABLE_SET_STATE 0 /* SDK mach/vm_purgable.h */
#endif
#ifndef VM_PURGABLE_GET_STATE
#define VM_PURGABLE_GET_STATE 1 /* SDK mach/vm_purgable.h */
#endif
#ifndef VM_PURGABLE_NONVOLATILE
#define VM_PURGABLE_NONVOLATILE 0 /* SDK mach/vm_purgable.h */
#endif
#ifndef VM_PURGABLE_VOLATILE
#define VM_PURGABLE_VOLATILE 1 /* SDK mach/vm_purgable.h */
#endif
#ifndef VM_PURGABLE_EMPTY
#define VM_PURGABLE_EMPTY 2 /* SDK mach/vm_purgable.h */
#endif

static void
case_c225_absent5(void)
{
	static const char *absent[] = {
		"copy_file_range", "pidfd_open", "eventfd2", "timerfd_create",
		"timerfd_gettime", "signalfd4", "io_uring_setup", "clone3",
		"gettid", "membarrier", "landlock_create_ruleset", "futex_wait",
		"close_range", "open_tree", "timer_create",
		"mach_port_get_seqno", "mach_vm_write_list", NULL
	};
	static const char *present[] = {
		"mach_vm_purgable_control", "mach_vm_read_list",
		"mach_vm_behavior_set", "mach_vm_page_query",
		"mach_port_move_member", "semaphore_signal_thread",
		"thread_switch", "mach_port_type", "mach_port_mod_refs",
		"mach_port_request_notification", "sigpending", "sigwait",
		"ualarm", "pthread_rwlock_trywrlock", "alarm", NULL
	};
	size_t i;

	for (i = 0; absent[i] != NULL; i++) {
		emit("c225.absent.%s present=%d", absent[i],
		    sym(absent[i]) != NULL);
	}
	for (i = 0; present[i] != NULL; i++) {
		emit("c225.present.%s present=%d", present[i],
		    sym(present[i]) != NULL);
	}
}

static void
case_c225_machvm5(void)
{
	mach_vm_address_t addr = 0;
	kern_return_t kr;
	size_t pg = (size_t)getpagesize();
	int state, gst;

	kr = mach_vm_allocate(mach_task_self(), &addr, pg * 2,
	    VM_FLAGS_ANYWHERE);
	emit("c225.mvm.alloc kr=%d nz=%d", (int)kr, addr != 0);
	if (kr != KERN_SUCCESS) {
		return;
	}
	*(volatile unsigned char *)addr = 0x41;
	emit("c225.mvm.behavior_willneed kr=%d random=%d bad=%d",
	    (int)mach_vm_behavior_set(mach_task_self(), addr, pg * 2,
	    VM_BEHAVIOR_WILLNEED),
	    (int)mach_vm_behavior_set(mach_task_self(), addr, pg * 2,
	    VM_BEHAVIOR_RANDOM),
	    (int)mach_vm_behavior_set(mach_task_self(), addr, pg * 2,
	    (vm_behavior_t)9999));
	emit("c225.mvm.behavior_far_non0=%d",
	    mach_vm_behavior_set(mach_task_self(), 0x100000000000ULL, pg,
	    VM_BEHAVIOR_DEFAULT) != 0);
	state = VM_PURGABLE_VOLATILE;
	kr = mach_vm_purgable_control(mach_task_self(), addr,
	    VM_PURGABLE_SET_STATE, &state);
	emit("c225.mvm.purg_setvol kr=%d byte=%d", (int)kr,
	    *(volatile unsigned char *)addr == 0x41);
	state = VM_PURGABLE_NONVOLATILE;
	kr = mach_vm_purgable_control(mach_task_self(), addr,
	    VM_PURGABLE_SET_STATE, &state);
	emit("c225.mvm.purg_setnonvol kr=%d", (int)kr);
	gst = -1;
	kr = mach_vm_purgable_control(mach_task_self(), addr,
	    VM_PURGABLE_GET_STATE, &gst);
	emit("c225.mvm.purg_get kr=%d state_neg=%d byte=%d", (int)kr,
	    gst < 0, *(volatile unsigned char *)addr == 0x41);
	state = VM_PURGABLE_EMPTY;
	kr = mach_vm_purgable_control(mach_task_self(), addr,
	    VM_PURGABLE_SET_STATE, &state);
	emit("c225.mvm.purg_setempty kr=%d byte=%d", (int)kr,
	    *(volatile unsigned char *)addr == 0x41);
	emit("c225.mvm.purg_far_non0=%d",
	    mach_vm_purgable_control(mach_task_self(),
	    0x100000000000ULL, VM_PURGABLE_SET_STATE, &state) != 0);
	mach_vm_deallocate(mach_task_self(), addr, pg * 2);
}

static void
case_c225_machport5(void)
{
	mach_port_t rp = MACH_PORT_NULL;
	mach_port_type_t t = 0;
	kern_return_t kr;

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &rp);
	emit("c225.mp.alloc kr=%d nz=%d", (int)kr, rp != MACH_PORT_NULL);
	if (kr != KERN_SUCCESS) {
		return;
	}
	kr = mach_port_type(mach_task_self(), rp, &t);
	emit("c225.mp.type_recv kr=%d recv=%d send0=%d", (int)kr,
	    (t & MACH_PORT_TYPE_RECEIVE) != 0,
	    (t & MACH_PORT_TYPE_SEND) == 0);
	kr = mach_port_insert_right(mach_task_self(), rp, rp,
	    MACH_MSG_TYPE_MAKE_SEND);
	t = 0;
	mach_port_type(mach_task_self(), rp, &t);
	emit("c225.mp.make_send kr=%d send=%d recv=%d", (int)kr,
	    (t & MACH_PORT_TYPE_SEND) != 0,
	    (t & MACH_PORT_TYPE_RECEIVE) != 0);
	emit("c225.mp.modrefs_p1 kr=%d m2=%d zero=%d badr=%d",
	    (int)mach_port_mod_refs(mach_task_self(), rp,
	    MACH_PORT_RIGHT_SEND, 1),
	    (int)mach_port_mod_refs(mach_task_self(), rp,
	    MACH_PORT_RIGHT_SEND, -2),
	    (int)mach_port_mod_refs(mach_task_self(), rp,
	    MACH_PORT_RIGHT_SEND, 0),
	    (int)mach_port_mod_refs(mach_task_self(), rp, 9999, 1));
	emit("c225.mp.insert_badtype kr=%d copysend=%d",
	    (int)mach_port_insert_right(mach_task_self(), rp, rp, 9999),
	    (int)mach_port_insert_right(mach_task_self(), rp, rp,
	    MACH_MSG_TYPE_COPY_SEND));
	emit("c225.mp.destroy kr=%d",
	    (int)mach_port_destroy(mach_task_self(), rp));
	t = 0;
	emit("c225.mp.type_dead kr=%d",
	    (int)mach_port_type(mach_task_self(), rp, &t));
}

static void
case_c225_machsem3(void)
{
	semaphore_t sem = SEMAPHORE_NULL;
	mach_timespec_t past = { 0, 0 }, soon = { 0, 20000000 };
	kern_return_t kr;

	kr = semaphore_create(mach_task_self(), &sem, SYNC_POLICY_FIFO, 0);
	emit("c225.msem.create kr=%d", (int)kr);
	if (kr != KERN_SUCCESS) {
		return;
	}
	emit("c225.msem.timedwait_past kr=%d", (int)semaphore_timedwait(sem,
	    past));
	emit("c225.msem.signal2 s1=%d s2=%d",
	    (int)semaphore_signal(sem), (int)semaphore_signal(sem));
	emit("c225.msem.wait2 w1=%d w2=%d empty20=%d",
	    (int)semaphore_wait(sem), (int)semaphore_wait(sem),
	    (int)semaphore_timedwait(sem, soon));
	emit("c225.msem.destroy kr=%d", (int)semaphore_destroy(
	    mach_task_self(), sem));
	emit("c225.msem.wait_dead kr=%d signal_dead=%d", (int)semaphore_wait(sem),
	    (int)semaphore_signal(sem));
}

static void
case_c225_kqev2(void)
{
	int kq, fd, pp[2], r, n;
	struct kevent kev, out;
	struct timespec ts = { 2, 0 };
	char path[PATH_MAX], lpath[PATH_MAX];

	snprintf(path, sizeof(path), "%s/kq2file", g_td);
	snprintf(lpath, sizeof(lpath), "%s/kq2link", g_td);
	kq = kqueue();
	fd = open(path, O_CREAT | O_RDWR | O_TRUNC, 0644);
	emit("c225.kq.create ok=%d fdok=%d", kq >= 0, fd >= 0);
	if (kq < 0 || fd < 0) {
		return;
	}
	EV_SET(&kev, fd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
	    NOTE_ATTRIB | NOTE_EXTEND | NOTE_LINK, 0, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	fchmod(fd, 0600);
	n = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c225.kq.attrib add=%d n=%d filt=%d attrib=%d", r, n,
	    n > 0 ? (int)out.filter : 0,
	    n > 0 ? (out.fflags & NOTE_ATTRIB) != 0 : 0);
	write(fd, "hello", 5);
	n = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c225.kq.extend n=%d extend=%d filt=%d", n,
	    n > 0 ? (out.fflags & NOTE_EXTEND) != 0 : 0,
	    n > 0 ? (int)out.filter : 0);
	r = link(path, lpath);
	n = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c225.kq.link r=%d n=%d linkbit=%d", r, n,
	    n > 0 ? (out.fflags & NOTE_LINK) != 0 : 0);
	unlink(lpath);
	EV_SET(&kev, 99999, EVFILT_READ, EV_ADD | EV_RECEIPT, 0, 0, NULL);
	n = kevent(kq, &kev, 1, &out, 1, &ts);
	emit("c225.kq.receipt_badfd n=%d filt=%d eerror=%d data=%lld", n,
	    n > 0 ? (int)out.filter : 0,
	    n > 0 ? (out.flags & EV_ERROR) != 0 : 0,
	    n > 0 ? (long long)out.data : 0LL);
	EV_SET(&kev, 77, EVFILT_TIMER, EV_ADD | EV_ONESHOT, 0, 100000, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	EV_SET(&kev, 77, EVFILT_TIMER, EV_DELETE, 0, 0, NULL);
	errno = 0;
	emit("c225.kq.timer_add_del add=%d del=%d", r,
	    kevent(kq, &kev, 1, NULL, 0, NULL));
	EV_SET(&kev, 77, EVFILT_TIMER, EV_DELETE, 0, 0, NULL);
	errno = 0;
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	emit("c225.kq.timer_del2 r=%d errno=%d", r, errno);
	r = pipe(pp);
	EV_SET(&kev, pp[0], EVFILT_VNODE, EV_ADD, NOTE_DELETE, 0, NULL);
	n = kevent(kq, &kev, 1, &out, 1, &ts);
	emit("c225.kq.vnode_pipe pipe=%d n=%d eerror=%d data=%lld", r, n,
	    n > 0 ? (out.flags & EV_ERROR) != 0 : 0,
	    n > 0 ? (long long)out.data : 0LL);
	close(pp[0]);
	close(pp[1]);
	close(fd);
	close(kq);
}

static void
case_c225_mmap5(void)
{
	char *p;
	void *q;
	int r, r2, r3;

	p = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	emit("c225.mm.alloc ok=%d", p != MAP_FAILED);
	if (p == MAP_FAILED) {
		return;
	}
	p[0] = 7;
	errno = 0;
	r = madvise(p, 4096, MADV_DONTNEED);
	r2 = p[0] == 7;
	p[0] = 9;
	r3 = posix_madvise(p, 4096, POSIX_MADV_DONTNEED);
	emit("c225.mm.dontneed r=%d byte_stays7=%d posix=%d byte_stays9=%d",
	    r, r2, r3, p[0] == 9);
	emit("c225.mm.advise_seq r=%d willneed=%d random=%d",
	    madvise(p, 4096, MADV_SEQUENTIAL),
	    madvise(p, 4096, MADV_WILLNEED), madvise(p, 4096, MADV_RANDOM));
	errno = 0;
	q = mmap(NULL, 0, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	emit("c225.mm.len0 fail=%d errno=%d", q == MAP_FAILED, errno);
	errno = 0;
	q = mmap(NULL, 4096, PROT_READ, MAP_ANON | MAP_PRIVATE, -1, -4096);
	emit("c225.mm.negoff fail=%d errno=%d", q == MAP_FAILED, errno);
	q = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE | MAP_JIT, -1, 0);
	emit("c225.mm.jit_rw ok=%d", q != MAP_FAILED);
	if (q != MAP_FAILED) {
		*(volatile unsigned char *)q = 3;
		emit("c225.mm.jit_rw.byte=%d",
		    *(volatile unsigned char *)q == 3);
		munmap(q, 4096);
	}
	munmap(p, 4096);
}

static void
case_c225_thrpol3(void)
{
	thread_port_t th;
	thread_extended_info_data_t ext;
	thread_precedence_policy_data_t prec;
	mach_msg_type_number_t cnt;
	boolean_t def = FALSE;
	kern_return_t kr;

	th = mach_thread_self();
	memset(&ext, 0, sizeof(ext));
	cnt = THREAD_EXTENDED_INFO_COUNT;
	kr = thread_info(th, THREAD_EXTENDED_INFO, (thread_info_t)&ext, &cnt);
	emit("c225.tp.extinfo kr=%d cntfull=%d pri_pos=%d", (int)kr,
	    cnt == THREAD_EXTENDED_INFO_COUNT, ext.pth_priority > 0);
	prec.importance = 5;
	kr = thread_policy_set(th, THREAD_PRECEDENCE_POLICY,
	    (thread_policy_t)&prec, THREAD_PRECEDENCE_POLICY_COUNT);
	emit("c225.tp.prec_set kr=%d", (int)kr);
	prec.importance = 0;
	cnt = THREAD_PRECEDENCE_POLICY_COUNT;
	kr = thread_policy_get(th, THREAD_PRECEDENCE_POLICY,
	    (thread_policy_t)&prec, &cnt, &def);
	emit("c225.tp.prec_get kr=%d imp5=%d cnt1=%d def0=%d", (int)kr,
	    prec.importance == 5, cnt == 1, def == FALSE);
	prec.importance = 0;
	emit("c225.tp.prec_restore kr=%d",
	    (int)thread_policy_set(th, THREAD_PRECEDENCE_POLICY,
	    (thread_policy_t)&prec, THREAD_PRECEDENCE_POLICY_COUNT));
	prec.importance = 5;
	cnt = THREAD_PRECEDENCE_POLICY_COUNT;
	emit("c225.tp.info_null_non0=%d",
	    thread_info(THREAD_NULL, THREAD_BASIC_INFO,
	    (thread_info_t)&ext, &cnt) != 0);
	mach_port_deallocate(mach_task_self(), th);
}

static void
case_c225_sysctl5(void)
{
	char buf[256];
	size_t sz;
	int r, ncpu = 0, logi = 0, phys = 0, ct = 0, maxp = 0;
	uint64_t mem = 0;
	struct timeval tv;

	sz = sizeof(buf);
	memset(buf, 0, sizeof(buf));
	r = sysctlbyname("kern.ostype", buf, &sz, NULL, 0);
	emit("c225.sys.ostype r=%d darwin=%d", r, strcmp(buf, "Darwin") == 0);
	sz = sizeof(buf);
	memset(buf, 0, sizeof(buf));
	r = sysctlbyname("hw.machine", buf, &sz, NULL, 0);
	emit("c225.sys.machine r=%d arm64=%d", r, strcmp(buf, "arm64") == 0);
	sz = 0;
	r = sysctlbyname("kern.osversion", NULL, &sz, NULL, 0);
	emit("c225.sys.osver_query r=%d sz_pos=%d", r, sz > 0);
	memset(&tv, 0, sizeof(tv));
	sz = sizeof(tv);
	r = sysctlbyname("kern.boottime", &tv, &sz, NULL, 0);
	emit("c225.sys.boottime r=%d sz16=%d sec_pos=%d", r, sz == 16,
	    tv.tv_sec > 0);
	sz = sizeof(ncpu);
	sysctlbyname("hw.ncpu", &ncpu, &sz, NULL, 0);
	sz = sizeof(logi);
	sysctlbyname("hw.logicalcpu", &logi, &sz, NULL, 0);
	sz = sizeof(phys);
	sysctlbyname("hw.physicalcpu", &phys, &sz, NULL, 0);
	emit("c225.sys.cpus eq=%d phys_le=%d logi_pos=%d", ncpu == logi,
	    phys > 0 && phys <= logi, logi > 0);
	sz = sizeof(mem);
	r = sysctlbyname("hw.memsize", &mem, &sz, NULL, 0);
	emit("c225.sys.memsize r=%d pos=%d", r, mem > 0);
	sz = sizeof(ct);
	r = sysctlbyname("hw.cputype", &ct, &sz, NULL, 0);
	emit("c225.sys.cputype r=%d arm64low=%d", r, (ct & 0xff) == 12);
	sz = sizeof(maxp);
	r = sysctlbyname("kern.maxproc", &maxp, &sz, NULL, 0);
	emit("c225.sys.maxproc r=%d pos=%d", r, maxp > 0);
	sz = sizeof(buf);
	errno = 0;
	r = sysctlbyname("kern.nonexist225", buf, &sz, NULL, 0);
	emit("c225.sys.nonexist r=%d errno=%d", r, errno);
}

static char g_c225_altstack[65536];

static void
case_c225_sigtim2(void)
{
	stack_t st, cur;
	sigset_t set, pend;
	unsigned a1, a2, a3;
	useconds_t u1, u2;
	int r, sgn = 0, sr;

	memset(&st, 0, sizeof(st));
	st.ss_sp = g_c225_altstack;
	st.ss_size = 100;
	st.ss_flags = 0;
	errno = 0;
	r = sigaltstack(&st, NULL);
	emit("c225.sig.altstack_small r=%d errno=%d", r, errno);
	st.ss_sp = g_c225_altstack;
	st.ss_size = 0;
	st.ss_flags = SS_DISABLE;
	r = sigaltstack(&st, NULL);
	memset(&cur, 0, sizeof(cur));
	sigaltstack(NULL, &cur);
	emit("c225.sig.altstack_disable r=%d dis=%d sz0=%d", r,
	    (cur.ss_flags & SS_DISABLE) != 0, cur.ss_size == 0);
	st.ss_size = sizeof(g_c225_altstack);
	st.ss_flags = 0;
	r = sigaltstack(&st, NULL);
	memset(&cur, 0, sizeof(cur));
	sigaltstack(NULL, &cur);
	emit("c225.sig.altstack_install r=%d flags0=%d sz_eq=%d", r,
	    cur.ss_flags == 0, cur.ss_size == sizeof(g_c225_altstack));
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	sigprocmask(SIG_BLOCK, &set, NULL);
	raise(SIGUSR1);
	sigpending(&pend);
	emit("c225.sig.pending usr1=%d", sigismember(&pend, SIGUSR1) == 1);
	sr = sigwait(&set, &sgn);
	sigpending(&pend);
	emit("c225.sig.sigwait r=%d signo_eq=%d pending_after0=%d", sr,
	    sgn == SIGUSR1, sigismember(&pend, SIGUSR1) == 0);
	sigprocmask(SIG_UNBLOCK, &set, NULL);
	a1 = alarm(100);
	a2 = alarm(0);
	a3 = alarm(0);
	emit("c225.sig.alarm first0=%d prev99_100=%d prev0=%d", a1 == 0,
	    a2 >= 99 && a2 <= 100, a3 == 0);
	u1 = ualarm(100000, 0);
	u2 = ualarm(0, 0);
	emit("c225.sig.ualarm first0=%d disarm_prev_pos=%d", u1 == 0, u2 > 0);
}

static void
case_c225_sync5(void)
{
	pthread_rwlock_t rw;
	sem_t ms;
	int r, r1, r2, r3;

	r = pthread_rwlock_init(&rw, NULL);
	r1 = pthread_rwlock_rdlock(&rw);
	r2 = pthread_rwlock_trywrlock(&rw);
	r3 = pthread_rwlock_tryrdlock(&rw);
	emit("c225.sync.rw init=%d rd=%d trywr_busy=%d tryrd=%d", r, r1,
	    r2 == EBUSY, r3);
	pthread_rwlock_unlock(&rw);
	pthread_rwlock_unlock(&rw);
	r = pthread_rwlock_trywrlock(&rw);
	emit("c225.sync.rw.trywr_after=%d", r);
	if (r == 0) {
		pthread_rwlock_unlock(&rw);
	}
	pthread_rwlock_destroy(&rw);
	errno = 0;
	r = sem_init(&ms, 0, 0);
	emit("c225.sync.sem_init0 r=%d errno=%d", r, errno);
	errno = 0;
	r = sem_init(&ms, 1, 0);
	emit("c225.sync.sem_init_shared r=%d errno=%d", r, errno);
	errno = 0;
	r = sem_init(&ms, 0, 9999);
	emit("c225.sync.sem_init_huge r=%d errno=%d", r, errno);
}

static void
case_c225_sockx4(void)
{
	int sv[2], s1, r;
	ssize_t n;
	char ch = 0;
	struct sockaddr_un un;
	socklen_t ul;
	struct sockaddr_in sin4;
	int one = 1, rb = 0;
	socklen_t rl;

	r = socketpair(AF_UNIX, SOCK_DGRAM, 0, sv);
	ul = sizeof(un);
	memset(&un, 0, sizeof(un));
	emit("c225.sock.dgram_unnamed pair=%d getsock=%d len16=%d", r,
	    getsockname(sv[0], (struct sockaddr *)&un, &ul), ul == 16);
	emit("c225.sock.dgram_sdwr send=%d shutdown=%d", (int)send(sv[0],
	    "x", 1, 0), shutdown(sv[0], SHUT_WR));
	n = recv(sv[1], &ch, 1, 0);
	emit("c225.sock.dgram_after=%d chx=%d", (int)n, ch == 'x');
	close(sv[0]);
	close(sv[1]);
	s1 = socket(AF_INET, SOCK_STREAM, 0);
	memset(&sin4, 0, sizeof(sin4));
	sin4.sin_family = AF_INET;
	sin4.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sin4.sin_port = 0;
	bind(s1, (struct sockaddr *)&sin4, sizeof(sin4));
	errno = 0;
	r = accept(s1, NULL, NULL);
	emit("c225.sock.accept_nonlisten r=%d errno=%d", r, errno);
	r = setsockopt(s1, SOL_SOCKET, SO_RCVBUF, &one, sizeof(one));
	rl = sizeof(rb);
	getsockopt(s1, SOL_SOCKET, SO_RCVBUF, &rb, &rl);
	emit("c225.sock.rcvbuf set=%d get_pos=%d", r, rb > 0);
	close(s1);
}

/* C228 groups */
static volatile sig_atomic_t g_c228_sig;

static void
h_c228_sig(int s)
{
	g_c228_sig = s;
}

static void
case_c228_svipc(void)
{
	struct shmid_ds shds;
	int id, r;
	char *p;

	id = shmget(IPC_PRIVATE, 4096, IPC_CREAT | 0600);
	emit("c228.sv.shmget id_ge0=%d errno=%d", id >= 0, id >= 0 ? 0 : errno);
	if (id < 0) {
		return;
	}
	p = shmat(id, NULL, 0);
	emit("c228.sv.shmat ok=%d", p != (char *)-1);
	if (p != (char *)-1) {
		p[0] = 'x';
		emit("c228.sv.shm.byt=%d", p[0] == 'x');
		memset(&shds, 0, sizeof(shds));
		r = shmctl(id, IPC_STAT, &shds);
		emit("c228.sv.shmstat r=%d size=%llu natt=%d mode=%o", r,
		    (unsigned long long)shds.shm_segsz, (int)shds.shm_nattch,
		    (unsigned)(shds.shm_perm.mode & 0777));
		emit("c228.sv.shmdt r=%d", shmdt(p));
	}
	emit("c228.sv.shmrm r=%d", shmctl(id, IPC_RMID, NULL));
	errno = 0;
	p = shmat(id, NULL, 0);
	emit("c228.sv.shmat_gone fail=%d errno=%d", p == (char *)-1, errno);
}

static void
case_c228_svipc_sem(void)
{
	union semun u;
	struct semid_ds sds;
	struct sembuf op;
	int id;

	id = semget(IPC_PRIVATE, 2, IPC_CREAT | 0600);
	emit("c228.sv.semget id_ge0=%d", id >= 0);
	if (id < 0) {
		return;
	}
	u.val = 5;
	emit("c228.sv.semsetval r=%d", semctl(id, 0, SETVAL, u));
	op.sem_num = 0;
	op.sem_op = -1;
	op.sem_flg = 0;
	emit("c228.sv.semop r=%d", semop(id, &op, 1));
	emit("c228.sv.semgetval v5=%d", semctl(id, 0, GETVAL) == 4);
	memset(&sds, 0, sizeof(sds));
	u.buf = &sds;
	emit("c228.sv.semstat r=%d nsems=%d", semctl(id, 0, IPC_STAT, u),
	    (int)sds.sem_nsems);
	op.sem_op = 0;
	op.sem_flg = IPC_NOWAIT;
	errno = 0;
	emit("c228.sv.semop_nowait r=%d errno=%d", semop(id, &op, 1), errno);
	emit("c228.sv.semrm r=%d", semctl(id, 0, IPC_RMID));
}

struct msgbuf1 {
	long mtype;
	char mtext[16];
};

static void
case_c228_svipc_msg(void)
{
	struct msgbuf1 m, g;
	struct msqid_ds mds;
	int id;

	id = msgget(IPC_PRIVATE, IPC_CREAT | 0600);
	emit("c228.sv.msgget id_ge0=%d", id >= 0);
	if (id < 0) {
		return;
	}
	m.mtype = 7;
	memcpy(m.mtext, "hi", 3);
	emit("c228.sv.msgsnd r=%d", msgsnd(id, &m, 3, 0));
	memset(&g, 0, sizeof(g));
	errno = 0;
	emit("c228.sv.msgrcv n=%zd type7=%d eq=%d errno=%d",
	    msgrcv(id, &g, sizeof(g.mtext), 0, 0), g.mtype == 7,
	    memcmp(g.mtext, "hi", 3) == 0, errno);
	memset(&mds, 0, sizeof(mds));
	emit("c228.sv.msgstat r=%d qnum=%d", msgctl(id, IPC_STAT, &mds),
	    (int)mds.msg_qnum);
	emit("c228.sv.msgrm r=%d", msgctl(id, IPC_RMID, NULL));
}

static void
case_c228_machvm6(void)
{
	mach_vm_address_t addr = 0, eaddr = 0;
	mach_vm_size_t esize = 0;
	vm_region_submap_info_data_64_t ri;
	mach_msg_type_number_t cnt;
	natural_t depth = 0;
	integer_t disp = 0;
	integer_t refs = 0;
	mach_port_t entry = MACH_PORT_NULL;
	struct vm_region_submap_short_info_64 shorti;
	uint64_t data = 0x1122334455667788ULL;
	uint64_t got = 0;
	mach_vm_size_t gotsz = 0;
	kern_return_t kr;
	size_t pg = (size_t)getpagesize();

	kr = mach_vm_allocate(mach_task_self(), &addr, pg * 2,
	    VM_FLAGS_ANYWHERE);
	emit("c228.mvm.alloc kr=%d", (int)kr);
	if (kr != KERN_SUCCESS) {
		return;
	}
	*(volatile uint64_t *)addr = data;
	memset(&ri, 0, sizeof(ri));
	cnt = VM_REGION_SUBMAP_INFO_COUNT_64;
	depth = 0;
	kr = mach_vm_region_recurse(mach_task_self(), &addr, &esize, &depth,
	    (vm_region_recurse_info_t)&ri, &cnt);
	emit("c228.mvm.recurse kr=%d depth0=%d protrw=%d inh=%d "
	    "resident_pos=%d offz=%llu", (int)kr, depth == 0,
	    (ri.protection & (VM_PROT_READ | VM_PROT_WRITE)) ==
	    (VM_PROT_READ | VM_PROT_WRITE), (int)ri.inheritance ==
	    VM_INHERIT_DEFAULT, ri.pages_resident > 0,
	    (unsigned long long)ri.offset);
	memset(&shorti, 0, sizeof(shorti));
	cnt = VM_REGION_SUBMAP_SHORT_INFO_COUNT_64;
	depth = 0;
	kr = mach_vm_region_recurse(mach_task_self(), &addr, &esize, &depth,
	    (vm_region_recurse_info_t)&shorti, &cnt);
	emit("c228.mvm.recurse_short kr=%d user_tag=%d", (int)kr,
	    (int)shorti.user_tag);
	kr = mach_vm_page_query(mach_task_self(), addr, &disp, &refs);
	emit("c228.mvm.pageq kr=%d present=%d refs_pos=%d", (int)kr,
	    (disp & VM_PAGE_QUERY_PAGE_PRESENT) != 0, refs > 0);
	kr = mach_make_memory_entry_64(mach_task_self(), &esize, addr,
	    VM_PROT_READ, &entry, MACH_PORT_NULL);
	emit("c228.mvm.mkentry kr=%d size_ge=%d port_nz=%d", (int)kr,
	    esize >= pg, entry != MACH_PORT_NULL);
	if (kr == KERN_SUCCESS && entry != MACH_PORT_NULL) {
		kr = mach_vm_map(mach_task_self(), &eaddr, pg, 0,
		    VM_FLAGS_ANYWHERE, entry, 0, TRUE, VM_PROT_READ,
		    VM_PROT_READ, VM_INHERIT_NONE);
		emit("c228.mvm.map_copy kr=%d", (int)kr);
		got = kr == KERN_SUCCESS ? *(volatile uint64_t *)eaddr : 0;
		emit("c228.mvm.map_copy.data_eq=%d", got == data);
		if (kr == KERN_SUCCESS) {
			mach_vm_deallocate(mach_task_self(), eaddr, pg);
		}
		mach_port_deallocate(mach_task_self(), entry);
	}
	kr = mach_vm_read_overwrite(mach_task_self(), addr, 8,
	    (mach_vm_address_t)&got, &gotsz);
	emit("c228.mvm.read_ov kr=%d sz8=%d eq=%d", (int)kr, gotsz == 8,
	    got == data);
	kr = mach_vm_wire(mach_host_self(), mach_task_self(), addr, pg,
	    VM_PROT_READ | VM_PROT_WRITE);
	emit("c228.mvm.wire kr=%d", (int)kr);
	kr = mach_vm_inherit(mach_task_self(), addr, pg, VM_INHERIT_COPY);
	emit("c228.mvm.inherit kr=%d", (int)kr);
	kr = mach_vm_msync(mach_task_self(), addr, pg, VM_SYNC_ASYNCHRONOUS);
	emit("c228.mvm.msync_async kr=%d", (int)kr);
	kr = mach_vm_protect(mach_task_self(), addr + pg, pg, FALSE,
	    VM_PROT_NONE);
	emit("c228.mvm.protect_none kr=%d", (int)kr);
	kr = mach_vm_protect(mach_task_self(), addr + pg, pg, TRUE,
	    VM_PROT_READ | VM_PROT_WRITE);
	emit("c228.mvm.protect_rw_set kr=%d", (int)kr);
	mach_vm_deallocate(mach_task_self(), addr, pg * 2);
}

static void
case_c228_machport6(void)
{
	mach_port_t rp = MACH_PORT_NULL;
	mach_port_limits_t lim;
	mach_port_status_t st;
	mach_msg_type_number_t cnt;
	mach_port_context_t ctx = 0;
	mach_port_name_t en = 0;
	mach_msg_type_name_t et = 0;
	ipc_info_space_t si;
	ipc_info_name_array_t table = NULL;
	ipc_info_tree_name_array_t tree = NULL;
	mach_msg_type_number_t tcnt = 0, trcnt = 0;
	kern_return_t kr;

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &rp);
	emit("c228.mp.alloc kr=%d", (int)kr);
	if (kr != KERN_SUCCESS) {
		return;
	}
	cnt = MACH_PORT_LIMITS_INFO_COUNT;
	kr = mach_port_get_attributes(mach_task_self(), rp,
	    MACH_PORT_LIMITS_INFO, (mach_port_info_t)&lim, &cnt);
	emit("c228.mp.limits_get kr=%d cnt=%d qlimit_pos=%d", (int)kr,
	    (int)cnt, lim.mpl_qlimit > 0);
	{
		mach_port_limits_t nlim = { 1 };

		kr = mach_port_set_attributes(mach_task_self(), rp,
		    MACH_PORT_LIMITS_INFO, (mach_port_info_t)&nlim,
		    MACH_PORT_LIMITS_INFO_COUNT);
		cnt = MACH_PORT_LIMITS_INFO_COUNT;
		mach_port_get_attributes(mach_task_self(), rp,
		    MACH_PORT_LIMITS_INFO, (mach_port_info_t)&lim, &cnt);
		emit("c228.mp.limits_set kr=%d qlim1=%d", (int)kr,
		    lim.mpl_qlimit == 1);
	}
	memset(&st, 0, sizeof(st));
	cnt = MACH_PORT_RECEIVE_STATUS_COUNT;
	kr = mach_port_get_attributes(mach_task_self(), rp,
	    MACH_PORT_RECEIVE_STATUS, (mach_port_info_t)&st, &cnt);
	emit("c228.mp.recv_status kr=%d msgcount0=%d seqno_pos=%d", (int)kr,
	    st.mps_msgcount == 0, st.mps_seqno > 0);
	kr = mach_port_set_context(mach_task_self(), rp,
	    (mach_port_context_t)0x1234);
	emit("c228.mp.setctx kr=%d", (int)kr);
	kr = mach_port_get_context(mach_task_self(), rp, &ctx);
	emit("c228.mp.getctx kr=%d eq=%d", (int)kr, ctx == 0x1234);
	kr = mach_port_extract_right(mach_task_self(), rp,
	    MACH_MSG_TYPE_MAKE_SEND, &en, &et);
	emit("c228.mp.extract kr=%d nz=%d type_send=%d", (int)kr, en != 0,
	    et == MACH_MSG_TYPE_PORT_SEND);
	if (kr == KERN_SUCCESS) {
		mach_port_deallocate(mach_task_self(), en);
	}
	{
		struct {
			mach_msg_header_t hdr;
			mach_msg_trailer_t tr;
		} mb;
		mach_msg_type_number_t cc = MACH_PORT_RECEIVE_STATUS_COUNT;
		mach_port_status_t ps;

		memset(&mb, 0, sizeof(mb));
		mb.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
		mb.hdr.msgh_size = sizeof(mach_msg_header_t);
		mb.hdr.msgh_remote_port = rp;
		mb.hdr.msgh_local_port = MACH_PORT_NULL;
		mb.hdr.msgh_id = 4242;
		kr = mach_msg(&mb.hdr, MACH_SEND_MSG,
		    sizeof(mach_msg_header_t), 0, MACH_PORT_NULL,
		    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
		memset(&ps, 0, sizeof(ps));
		mach_port_get_attributes(mach_task_self(), rp,
		    MACH_PORT_RECEIVE_STATUS, (mach_port_info_t)&ps, &cc);
		emit("c228.mp.send kr=%d msgcount1=%d", (int)kr,
		    ps.mps_msgcount == 1);
		memset(&mb, 0, sizeof(mb));
		kr = mach_msg(&mb.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
		    0, sizeof(mb), rp, 10000, MACH_PORT_NULL);
		emit("c228.mp.recv kr=%d id=%d", (int)kr, mb.hdr.msgh_id == 4242);
	}
	memset(&si, 0, sizeof(si));
	kr = mach_port_space_info(mach_task_self(), &si, &table, &tcnt,
	    &tree, &trcnt);
	emit("c228.mp.space_info kr=%d table_pos=%d tcnt_pos=%d tree_cnt=%d",
	    (int)kr, table != NULL, tcnt > 0, (int)trcnt);
	if (table != NULL) {
		vm_deallocate(mach_task_self(), (vm_address_t)table,
		    tcnt * sizeof(*table));
	}
	if (tree != NULL) {
		vm_deallocate(mach_task_self(), (vm_address_t)tree,
		    trcnt * sizeof(*tree));
	}
	kr = mach_port_insert_right(mach_task_self(), rp, rp,
	    MACH_MSG_TYPE_MAKE_SEND);
	kr = mach_port_destruct(mach_task_self(), rp, -1, 0);
	emit("c228.mp.destruct kr=%d", (int)kr);
	mach_port_type_t pt = 0;
	kr = mach_port_type(mach_task_self(), rp, &pt);
	emit("c228.mp.destruct_type kr=%d dead=%d", (int)kr, pt == 0);
}

static void
case_c228_machsem4(void)
{
	semaphore_t a = SEMAPHORE_NULL, b = SEMAPHORE_NULL;
	mach_timespec_t zero = { 0, 0 }, soon = { 0, 10000000 };
	kern_return_t kr;

	kr = semaphore_create(mach_task_self(), &a, SYNC_POLICY_FIFO, 0);
	kr = semaphore_create(mach_task_self(), &b, SYNC_POLICY_LIFO, 0);
	emit("c228.msem.create a=%d b=%d", (int)kr, (int)kr);
	if (a == SEMAPHORE_NULL || b == SEMAPHORE_NULL) {
		return;
	}
	emit("c228.msem.timedwait_zero kr=%d", (int)semaphore_timedwait(a, zero));
	emit("c228.msem.sig a=%d b=%d", (int)semaphore_signal(a),
	    (int)semaphore_signal(b));
	kr = semaphore_timedwait_signal(a, b, soon);
	emit("c228.msem.timedwait_signal kr=%d b_wait_kr=%d", (int)kr,
	    (int)semaphore_wait(b));
	emit("c228.msem.timedwait_empty kr=%d",
	    (int)semaphore_timedwait(a, soon));
	emit("c228.msem.sig_self a=%d", (int)semaphore_signal(a));
	emit("c228.msem.wait_signal_self kr=%d a_after=%d",
	    (int)semaphore_wait_signal(a, a),
	    (int)semaphore_timedwait(a, soon));
	emit("c228.msem.timedwait_signal_past kr=%d",
	    (int)semaphore_timedwait_signal(a, b, zero));
	semaphore_destroy(mach_task_self(), a);
	semaphore_destroy(mach_task_self(), b);
}

static void
case_c228_kqev3(void)
{
	int kq, sp[2], n, r;
	pid_t child;
	struct kevent kev, out;
	struct timespec ts = { 1, 0 };
	char c;

	kq = kqueue();
	emit("c228.kq.create ok=%d", kq >= 0);
	if (kq < 0) {
		return;
	}
	child = fork();
	if (child == 0) {
		_exit(7);
	}
	if (child > 0) {
		int st;

		EV_SET(&kev, child, EVFILT_PROC, EV_ADD,
		    NOTE_EXIT | NOTE_FORK | NOTE_EXEC, 0, NULL);
		r = kevent(kq, &kev, 1, NULL, 0, NULL);
		n = kevent(kq, NULL, 0, &out, 1, &ts);
		waitpid(child, &st, 0);
		emit("c228.kq.proc add=%d n=%d filt_proc=%d exitbit=%d data=%lld "
		    "waitstat=%d", r, n, n > 0 && out.filter == EVFILT_PROC,
		    n > 0 && (out.fflags & NOTE_EXIT) != 0,
		    n > 0 ? (long long)out.data : -1LL, st);
	}
	EV_SET(&kev, 1, EVFILT_USER, EV_ADD | EV_CLEAR, NOTE_FFNOP, 0, NULL);
	r = kevent(kq, &kev, 1, NULL, 0, NULL);
	EV_SET(&kev, 1, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	r += kevent(kq, &kev, 1, NULL, 0, NULL);
	n = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c228.kq.user add=%d n=%d filt_user=%d trig=%d", r, n,
	    n > 0 && out.filter == EVFILT_USER,
	    n > 0 && (out.fflags & NOTE_TRIGGER) != 0);
	EV_SET(&kev, 2, EVFILT_USER, EV_ADD | EV_DISPATCH, 0, 0, NULL);
	kevent(kq, &kev, 1, NULL, 0, NULL);
	EV_SET(&kev, 2, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	kevent(kq, &kev, 1, NULL, 0, NULL);
	n = kevent(kq, NULL, 0, &out, 1, &ts);
	{
		struct timespec z = { 0, 0 };
		int n2 = kevent(kq, NULL, 0, &out, 1, &z);

		EV_SET(&kev, 2, EVFILT_USER, EV_ENABLE, 0, 0, NULL);
		kevent(kq, &kev, 1, NULL, 0, NULL);
		EV_SET(&kev, 2, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
		kevent(kq, &kev, 1, NULL, 0, NULL);
		emit("c228.kq.dispatch n1=%d n2=%d n3=%d", n, n2,
		    kevent(kq, NULL, 0, &out, 1, &z));
	}
	socketpair(AF_UNIX, SOCK_STREAM, 0, sp);
	write(sp[0], "abc", 3);
	EV_SET(&kev, sp[1], EVFILT_READ, EV_ADD, 0, 0, NULL);
	kevent(kq, &kev, 1, NULL, 0, NULL);
	n = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c228.kq.read n=%d data3=%d", n, n > 0 && out.data == 3);
	read(sp[1], &c, 1);
	n = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c228.kq.read2 n=%d data2=%d", n, n > 0 && out.data == 2);
	read(sp[1], &c, 1);
	read(sp[1], &c, 1);
	EV_SET(&kev, sp[1], EVFILT_WRITE, EV_ADD, 0, 0, NULL);
	kevent(kq, &kev, 1, NULL, 0, NULL);
	n = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c228.kq.write n=%d filt_write=%d", n,
	    n > 0 && out.filter == EVFILT_WRITE);
	close(sp[0]);
	close(sp[1]);
	close(kq);
}

static void
case_c228_mmap6(void)
{
	char path[256];
	int fd, r;
	char *p, *q;
	struct stat st;
	char vec[4096];
	void *z;
	size_t pg = (size_t)getpagesize();

	snprintf(path, sizeof(path), "/tmp/c228mm.%d", (int)getpid());
	fd = open(path, O_CREAT | O_RDWR | O_TRUNC, 0600);
	ftruncate(fd, pg * 2);
	p = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	emit("c228.mm.map_shared ok=%d", p != MAP_FAILED);
	p[0] = 'A';
	r = msync(p, pg, MS_SYNC);
	lseek(fd, 0, SEEK_SET);
	{
		char b = 0;

		read(fd, &b, 1);
		emit("c228.mm.msync r=%d fileA=%d", r, b == 'A');
	}
	q = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
	emit("c228.mm.map_priv ok=%d seesA=%d", q != MAP_FAILED,
	    q != MAP_FAILED && q[0] == 'A');
	q[0] = 'B';
	{
		char b = 0;

		lseek(fd, 0, SEEK_SET);
		read(fd, &b, 1);
		emit("c228.mm.priv_write fileA=%d mapB=%d", b == 'A', q[0] == 'B');
	}
	munmap(q, pg);
	errno = 0;
	emit("c228.mm.msync_async r=%d errno=%d", (int)msync(p, pg, MS_ASYNC),
	    errno);
	emit("c228.mm.mlock r=%d", mlock(p, pg));
	emit("c228.mm.munlock r=%d", munlock(p, pg));
	memset(vec, 0, sizeof(vec));
	memset(p, 0x55, pg);
	errno = 0;
	r = mincore(p, pg, vec);
	emit("c228.mm.mincore r=%d inc0=%d errno=%d", r, vec[0] & 1, errno);
	errno = 0;
	r = mincore((char *)p + 1, 1, vec);
	emit("c228.mm.mincore_len1 r=%d errno=%d", r, errno);
	z = mmap(NULL, pg, PROT_NONE, MAP_ANON | MAP_PRIVATE, -1, 0);
	emit("c228.mm.prot_none ok=%d", z != MAP_FAILED);
	emit("c228.mm.mprotect rw=%d", mprotect(z, pg, PROT_READ |
	    PROT_WRITE));
	*(volatile char *)z = 1;
	emit("c228.mm.prot_write=%d", *(volatile char *)z == 1);
	munmap(z, pg);
	{
		void *nr = mmap(NULL, pg, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE | MAP_NORESERVE, -1, 0);

		emit("c228.mm.noreserve ok=%d", nr != MAP_FAILED);
		if (nr != MAP_FAILED) {
			munmap(nr, pg);
		}
	}
	{
		char *two = mmap(NULL, pg * 2, PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_PRIVATE, -1, 0);

		two[0] = 1;
		two[pg] = 2;
		r = munmap(two, pg);
		emit("c228.mm.partial r=%d second=%d", r, two[pg] == 2);
		munmap(two + pg, pg);
	}
	memset(&st, 0, sizeof(st));
	fstat(fd, &st);
	emit("c228.mm.file_size sz=%lld", (long long)st.st_size);
	munmap(p, pg);
	close(fd);
	unlink(path);
}

static void *
thr_fn(void *arg)
{
	(void)arg;
	usleep(200000);
	return NULL;
}

static void
case_c228_thr6(void)
{
	pthread_t th;
	thread_port_t tp;
	thread_basic_info_data_t bi;
	mach_msg_type_number_t cnt;
	arm_thread_state64_t st;
	kern_return_t kr;

	memset(&bi, 0, sizeof(bi));
	cnt = THREAD_BASIC_INFO_COUNT;
	kr = thread_info(mach_thread_self(), THREAD_BASIC_INFO,
	    (thread_info_t)&bi, &cnt);
	emit("c228.thr.basic kr=%d cntfull=%d susp0=%d policy_ts=%d "
	    "utime_ge0=%d stime_ge0=%d sleep_ge0=%d cpu_le1000=%d", (int)kr,
	    cnt == THREAD_BASIC_INFO_COUNT, bi.suspend_count == 0,
	    bi.policy == POLICY_TIMESHARE,
	    bi.user_time.seconds >= 0 && bi.user_time.microseconds >= 0,
	    bi.system_time.seconds >= 0, bi.sleep_time >= 0,
	    bi.cpu_usage <= 1000);
	pthread_create(&th, NULL, thr_fn, NULL);
	tp = pthread_mach_thread_np(th);
	kr = thread_suspend(tp);
	emit("c228.thr.suspend kr=%d", (int)kr);
	memset(&bi, 0, sizeof(bi));
	cnt = THREAD_BASIC_INFO_COUNT;
	kr = thread_info(tp, THREAD_BASIC_INFO, (thread_info_t)&bi, &cnt);
	emit("c228.thr.suspended_info kr=%d susp1=%d", (int)kr,
	    bi.suspend_count == 1);
	{
		thread_identifier_info_data_t ti;

		memset(&ti, 0, sizeof(ti));
		cnt = THREAD_IDENTIFIER_INFO_COUNT;
		kr = thread_info(tp, THREAD_IDENTIFIER_INFO,
		    (thread_info_t)&ti, &cnt);
		emit("c228.thr.ident kr=%d cntfull=%d tid_nz=%d taddr_nz=%d",
		    (int)kr, cnt == THREAD_IDENTIFIER_INFO_COUNT,
		    ti.thread_id != 0, ti.thread_handle != 0);
	}
	memset(&st, 0, sizeof(st));
	cnt = ARM_THREAD_STATE64_COUNT;
	kr = thread_get_state(tp, ARM_THREAD_STATE64, (thread_state_t)&st,
	    &cnt);
	emit("c228.thr.getstate kr=%d cnt=%d pc_nz=%d sp_nz=%d",
	    (int)kr, (int)cnt, st.__pc != 0, st.__sp != 0);
	kr = thread_resume(tp);
	emit("c228.thr.resume kr=%d", (int)kr);
	pthread_join(th, NULL);
}

static void
case_c228_signal3(void)
{
	struct sigaction sa, q;
	sigset_t set, pend, old;
	int r;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = h_c228_sig;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_RESTART | SA_RESETHAND | SA_NODEFER;
	r = sigaction(SIGUSR1, &sa, NULL);
	memset(&q, 0, sizeof(q));
	sigaction(SIGUSR1, NULL, &q);
	emit("c228.sig.install r=%d restart=%d reseth=%d nodefer=%d", r,
	    (q.sa_flags & SA_RESTART) != 0, (q.sa_flags & SA_RESETHAND) != 0,
	    (q.sa_flags & SA_NODEFER) != 0);
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	sigprocmask(SIG_BLOCK, &set, &old);
	g_c228_sig = 0;
	r = raise(SIGUSR1);
	sigpending(&pend);
	emit("c228.sig.pending raise=%d is=%d", r,
	    sigismember(&pend, SIGUSR1) == 1);
	sigsuspend(&old);
	emit("c228.sig.suspend handler=%d", (int)g_c228_sig == SIGUSR1);
	sigpending(&pend);
	emit("c228.sig.pending_after is=%d", sigismember(&pend, SIGUSR1) == 1);
	sigprocmask(SIG_SETMASK, &old, NULL);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = SIG_IGN;
	sigaction(SIGUSR2, &sa, NULL);
	emit("c228.sig.raise_ign r=%d", raise(SIGUSR2));
	sa.sa_handler = SIG_DFL;
	sigaction(SIGUSR2, &sa, NULL);
	emit("c228.sig.kill0 r=%d", kill(getpid(), 0));
	errno = 0;
	emit("c228.sig.kill_bad r=%d errno=%d", kill(getpid(), 9999), errno);
	emit("c228.sig.sigqueue_present=%d",
	    dlsym(RTLD_DEFAULT, "sigqueue") != NULL);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = h_c228_sig;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGUSR1, &sa, NULL);
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	sigprocmask(SIG_BLOCK, &set, &old);
	raise(SIGUSR1);
	emit("c228.sig.raise_pending=%d", sigpending(&pend) == 0 &&
	    sigismember(&pend, SIGUSR1) == 1);
	sigprocmask(SIG_SETMASK, &old, NULL);
	emit("c228.sig.raise_delivered=%d", (int)g_c228_sig == SIGUSR1);
}

static void
case_c228_sysctl6(void)
{
	int mib[2], r, ps = 0, vps = 0;
	size_t sz;
	int maxfiles = 0, maxfpp = 0, argmax = 0;
	int64_t memsz = 0;
	struct xsw_usage xs;
	char ver[256];

	ps = getpagesize();
	mib[0] = CTL_HW;
	mib[1] = HW_PAGESIZE;
	sz = sizeof(vps);
	r = sysctl(mib, 2, &vps, &sz, NULL, 0);
	emit("c228.sys.pagesize r=%d eq=%d", r, vps == ps);
	mib[1] = HW_PAGESIZE;
	sz = sizeof(vps);
	r = sysctl(mib, 2, &vps, &sz, NULL, 0);
	emit("c228.sys.vm_pagesize r=%d eq_getpagesize=%d", r, vps == ps);
	mib[1] = HW_MEMSIZE;
	sz = sizeof(memsz);
	r = sysctl(mib, 2, &memsz, &sz, NULL, 0);
	emit("c228.sys.memsize r=%d pos=%d sz8=%d", r, memsz > 0,
	    sz == sizeof(memsz));
	mib[0] = CTL_KERN;
	mib[1] = KERN_MAXFILES;
	sz = sizeof(maxfiles);
	sysctl(mib, 2, &maxfiles, &sz, NULL, 0);
	mib[1] = KERN_MAXFILESPERPROC;
	sz = sizeof(maxfpp);
	sysctl(mib, 2, &maxfpp, &sz, NULL, 0);
	mib[1] = KERN_ARGMAX;
	sz = sizeof(argmax);
	sysctl(mib, 2, &argmax, &sz, NULL, 0);
	emit("c228.sys.limits maxfiles_pos=%d maxfpp_pos=%d argmax_pos=%d",
	    maxfiles > 0, maxfpp > 0, argmax > 0);
	memset(&xs, 0, sizeof(xs));
	sz = sizeof(xs);
	errno = 0;
	r = sysctlbyname("vm.swapusage", &xs, &sz, NULL, 0);
	emit("c228.sys.swap r=%d sz=%zu used_le=%d errno=%d", r, sz,
	    xs.xsu_used <= xs.xsu_total, errno);
	memset(ver, 0, sizeof(ver));
	sz = sizeof(ver);
	r = sysctlbyname("kern.osproductversion", ver, &sz, NULL, 0);
	emit("c228.sys.osver r=%d len_pos=%d has_dot=%d", r, sz > 0,
	    strchr(ver, '.') != NULL);
	sz = 0;
	r = sysctlbyname("hw.machine", NULL, &sz, NULL, 0);
	emit("c228.sys.size_query r=%d sz_pos=%d", r, sz > 0);
	mib[0] = CTL_KERN;
	mib[1] = 10000;
	errno = 0;
	r = sysctl(mib, 2, NULL, &sz, NULL, 0);
	emit("c228.sys.badmib r=%d errno=%d", r, errno);
}

static void
case_c228_sockx5(void)
{
	int sp[2], r, fd;
	char buf[8];
	struct msghdr mh;
	struct iovec iov;
	char cbuf[CMSG_SPACE(sizeof(int))];
	struct cmsghdr *cm;
	int fl = 0;
	char path[256];

	socketpair(AF_UNIX, SOCK_STREAM, 0, sp);
	getsockopt(sp[0], SOL_SOCKET, SO_TYPE, &fl, &(socklen_t){ sizeof(fl) });
	emit("c228.sock.type stream=%d", fl == SOCK_STREAM);
	fl = 1;
	getsockopt(sp[0], SOL_SOCKET, SO_ACCEPTCONN, &fl, &(socklen_t){ sizeof(fl) });
	emit("c228.sock.acceptconn 0=%d", fl == 0);
	write(sp[0], "hello", 5);
	memset(buf, 0, sizeof(buf));
	r = (int)recv(sp[1], buf, sizeof(buf), MSG_PEEK);
	emit("c228.sock.peek n=%d hello=%d", r, memcmp(buf, "hello", 5) == 0);
	memset(buf, 0, sizeof(buf));
	r = (int)recv(sp[1], buf, sizeof(buf), 0);
	emit("c228.sock.after_peek n=%d", r);
	errno = 0;
	r = (int)recv(sp[1], buf, sizeof(buf), MSG_DONTWAIT);
	emit("c228.sock.nonblock r=%d eagain=%d", r, errno == EAGAIN);
	shutdown(sp[1], SHUT_RD);
	emit("c228.sock.shut_rd read0=%d", read(sp[1], buf, 1) == 0);
	close(sp[0]);
	close(sp[1]);
	socketpair(AF_UNIX, SOCK_STREAM, 0, sp);
	snprintf(path, sizeof(path), "/tmp/c228fd.%d", (int)getpid());
	fd = open(path, O_CREAT | O_RDWR, 0640);
	memset(&mh, 0, sizeof(mh));
	memset(cbuf, 0, sizeof(cbuf));
	iov.iov_base = (void *)"x";
	iov.iov_len = 1;
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = cbuf;
	mh.msg_controllen = sizeof(cbuf);
	cm = CMSG_FIRSTHDR(&mh);
	cm->cmsg_level = SOL_SOCKET;
	cm->cmsg_type = SCM_RIGHTS;
	cm->cmsg_len = CMSG_LEN(sizeof(int));
	memcpy(CMSG_DATA(cm), &fd, sizeof(int));
	r = (int)sendmsg(sp[0], &mh, 0);
	memset(buf, 0, sizeof(buf));
	memset(cbuf, 0, sizeof(cbuf));
	iov.iov_base = buf;
	iov.iov_len = 1;
	mh.msg_iov = &iov;
	mh.msg_control = cbuf;
	mh.msg_controllen = sizeof(cbuf);
	r = (int)recvmsg(sp[1], &mh, 0);
	cm = CMSG_FIRSTHDR(&mh);
	{
		int got = -1;
		struct stat st;

		if (cm != NULL && cm->cmsg_type == SCM_RIGHTS) {
			memcpy(&got, CMSG_DATA(cm), sizeof(int));
		}
		emit("c228.sock.rights n=%d got_ok=%d mode640=%d", r, got >= 0,
		    got >= 0 && fstat(got, &st) == 0 &&
		    (st.st_mode & 0777) == 0640);
		if (got >= 0) {
			close(got);
		}
	}
	close(fd);
	unlink(path);
	close(sp[0]);
	close(sp[1]);
	{
		int d = socket(AF_INET, SOCK_DGRAM, 0);
		struct sockaddr_in sin;
		struct sockaddr_in got;
		socklen_t gl = sizeof(got);
		struct linger lg = { 1, 3 }, lg2 = { 0, 0 };
		socklen_t ll = sizeof(lg2);

		memset(&sin, 0, sizeof(sin));
		sin.sin_family = AF_INET;
		sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		sin.sin_port = 0;
		r = d >= 0 ? bind(d, (struct sockaddr *)&sin, sizeof(sin)) : -1;
		memset(&got, 0, sizeof(got));
		emit("c228.sock.udp_bind r=%d port_pos=%d", r,
		    getsockname(d, (struct sockaddr *)&got, &gl) == 0 &&
		    ntohs(got.sin_port) > 0);
		setsockopt(d, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
		getsockopt(d, SOL_SOCKET, SO_LINGER, &lg2, &ll);
		emit("c228.sock.linger on=%d sec3=%d len=%d", lg2.l_onoff == 1,
		    lg2.l_linger == 3, (int)ll == (int)sizeof(lg2));
		close(d);
	}
}

static void
case_c233_clock2(void)
{
	uint64_t a, ap, c, cp;

	ap = mach_approximate_time();
	a = mach_absolute_time();
	cp = mach_continuous_approximate_time();
	c = mach_continuous_time();
	emit("c233.clock.approx pos=%d le_abs=%d", ap > 0, ap <= a);
	emit("c233.clock.cont_approx pos=%d le_cont=%d", cp > 0, cp <= c);
}

static void
case_c233_ports2(void)
{
	mach_port_t p = MACH_PORT_NULL, q = MACH_PORT_NULL, prev = MACH_PORT_NULL;
	mach_port_status_t st;
	mach_msg_type_number_t cnt;
	mach_port_urefs_t sr = 0;
	unsigned int total = 0, used = 0;
	kern_return_t kr, kr2, kr3;

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
	kr2 = mach_port_set_seqno(mach_task_self(), p, 42);
	memset(&st, 0, sizeof(st));
	cnt = MACH_PORT_RECEIVE_STATUS_COUNT;
	kr3 = mach_port_get_attributes(mach_task_self(), p,
	    MACH_PORT_RECEIVE_STATUS, (mach_port_info_t)&st, &cnt);
	emit("c233.ports.seqno alloc=%d set=%d get=%d seqno42=%d cntfull=%d",
	    (int)kr, (int)kr2, (int)kr3, st.mps_seqno == 42,
	    cnt == MACH_PORT_RECEIVE_STATUS_COUNT);
	mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);
	mach_port_get_srights(mach_task_self(), p, &sr);
	emit("c233.ports.srights1 one=%d", sr == 1);
	mach_port_mod_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND, 1);
	mach_port_get_srights(mach_task_self(), p, &sr);
	emit("c233.ports.srights2 two=%d", sr == 2);
	mach_port_mod_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND, -2);
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &q);
	kr = mach_port_request_notification(mach_task_self(), p,
	    MACH_NOTIFY_DEAD_NAME, 0, q, MACH_MSG_TYPE_MAKE_SEND, &prev);
	kr2 = mach_port_dnrequest_info(mach_task_self(), p, &total, &used);
	emit("c233.ports.dnrequest req=%d info=%d used_pos=%d total_ge=%d",
	    (int)kr, (int)kr2, used > 0, total >= used);
	mach_port_destroy(mach_task_self(), p);
	mach_port_destroy(mach_task_self(), q);
}

static void
case_c233_vm4(void)
{
	mach_vm_address_t a1 = 0, a2 = 0, ra;
	mach_vm_size_t rs, size = (mach_vm_size_t)getpagesize();
	mach_port_t obj = MACH_PORT_NULL;
	vm_region_extended_info_data_t ext;
	vm_region_top_info_data_t top;
	vm_region_submap_info_data_t sub;
	mach_msg_type_number_t cnt;
	unsigned int depth;
	mach_vm_size_t outsz;
	uint64_t out;
	kern_return_t kr;
	int r;

	kr = mach_vm_allocate(mach_task_self(), &a1, size, VM_FLAGS_ANYWHERE);
	memset((void *)a1, 0x5a, size);
	memset(&ext, 0, sizeof(ext));
	cnt = VM_REGION_EXTENDED_INFO_COUNT;
	ra = a1;
	rs = 0;
	kr = mach_vm_region(mach_task_self(), &ra, &rs,
	    VM_REGION_EXTENDED_INFO, (vm_region_info_t)&ext, &cnt, &obj);
	emit("c233.vm.ext kr=%d cntfull=%d rw=%d resident_pos=%d share=%u",
	    (int)kr, cnt == VM_REGION_EXTENDED_INFO_COUNT,
	    ext.protection == (VM_PROT_READ | VM_PROT_WRITE),
	    ext.pages_resident > 0, (unsigned)ext.share_mode);
	memset(&top, 0, sizeof(top));
	cnt = VM_REGION_TOP_INFO_COUNT;
	ra = a1;
	rs = 0;
	kr = mach_vm_region(mach_task_self(), &ra, &rs,
	    VM_REGION_TOP_INFO, (vm_region_info_t)&top, &cnt, &obj);
	emit("c233.vm.top kr=%d cntfull=%d share=%u private_pos=%d obj_nz=%d",
	    (int)kr, cnt == VM_REGION_TOP_INFO_COUNT, (unsigned)top.share_mode,
	    top.private_pages_resident > 0, top.obj_id != 0);
	errno = 0;
	r = minherit((void *)a1, (size_t)size, VM_INHERIT_NONE);
	memset(&sub, 0, sizeof(sub));
	cnt = VM_REGION_SUBMAP_INFO_COUNT;
	ra = a1;
	rs = 0;
	depth = 0;
	kr = mach_vm_region_recurse(mach_task_self(), &ra, &rs, &depth,
	    (vm_region_recurse_info_t)&sub, &cnt);
	emit("c233.vm.inherit r=%d errno=%d kr=%d none=%d",
	    r, errno, (int)kr, sub.inheritance == VM_INHERIT_NONE);
	minherit((void *)a1, (size_t)size, VM_INHERIT_COPY);
	kr = mach_vm_behavior_set(mach_task_self(), a1, size,
	    VM_BEHAVIOR_RANDOM);
	memset(&sub, 0, sizeof(sub));
	cnt = VM_REGION_SUBMAP_INFO_COUNT;
	ra = a1;
	rs = 0;
	depth = 0;
	mach_vm_region_recurse(mach_task_self(), &ra, &rs, &depth,
	    (vm_region_recurse_info_t)&sub, &cnt);
	emit("c233.vm.behavior set=%d random=%d", (int)kr,
	    sub.behavior == VM_BEHAVIOR_RANDOM);
	mach_vm_allocate(mach_task_self(), &a2, size, VM_FLAGS_ANYWHERE);
	memset((void *)a2, 0, size);
	kr = vm_copy(mach_task_self(), (vm_address_t)a1, (vm_size_t)size,
	    (vm_address_t)a2);
	emit("c233.vm.copy kr=%d eq=%d", (int)kr,
	    memcmp((void *)a1, (void *)a2, size) == 0);
	out = 0xdead;
	outsz = sizeof(out);
	kr = mach_vm_read_overwrite(mach_task_self(), a1, 0,
	    (mach_vm_address_t)(uintptr_t)&out, &outsz);
	emit("c233.vm.read0 kr=%d sz0=%d unchanged=%d", (int)kr, outsz == 0,
	    out == 0xdead);
	{
		mach_vm_address_t a3 = 0;

		mach_vm_allocate(mach_task_self(), &a3, 2 * size,
		    VM_FLAGS_ANYWHERE);
		memset((void *)a3, 0x11, (size_t)size);
		mach_vm_deallocate(mach_task_self(), a3 + size, size);
		outsz = sizeof(out);
		kr = mach_vm_read_overwrite(mach_task_self(), a3 + size - 4, 8,
		    (mach_vm_address_t)(uintptr_t)&out, &outsz);
		emit("c233.vm.read_partial kr=%d sz=%llu", (int)kr,
		    (unsigned long long)outsz);
		mach_vm_deallocate(mach_task_self(), a3, size);
	}
	mach_vm_deallocate(mach_task_self(), a1, size);
	mach_vm_deallocate(mach_task_self(), a2, size);
}

static void
case_c233_mm4(void)
{
	int fd, r, ps = getpagesize();
	void *p;
	char vec[1];
	off_t d0, h0, d1;
	struct rlimit rl, old;

	fd = open("sparse", O_CREAT | O_RDWR | O_TRUNC, 0644);
	pwrite(fd, "a", 1, 0);
	pwrite(fd, "b", 1, 4 * ps);
	d0 = lseek(fd, 0, SEEK_DATA);
	h0 = lseek(fd, 0, SEEK_HOLE);
	d1 = h0 > 0 ? lseek(fd, h0, SEEK_DATA) : -1;
	emit("c233.mm.seek data0=%d hole_pos=%d data_after=%d", d0 == 0,
	    h0 > 0, h0 > 0 && d1 > h0);
	close(fd);

	p = mmap(NULL, ps, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	munmap(p, ps);
	errno = 0;
	r = mincore(p, ps, vec);
	emit("c233.mm.mincore_unmapped r=%d errno=%d", r, errno);
	errno = 0;
	r = msync(p, ps, MS_SYNC);
	emit("c233.mm.msync_unmapped r=%d errno=%d", r, errno);

	fd = open("sparse", O_RDONLY);
	errno = 0;
	p = mmap(NULL, ps, PROT_READ, MAP_PRIVATE, fd, 1);
	emit("c233.mm.offset1 fail=%d errno=%d", p == MAP_FAILED, errno);
	close(fd);

	p = mmap(NULL, ps, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	emit("c233.mm.posix_madvise willneed=%d dontneed=%d",
	    posix_madvise(p, ps, POSIX_MADV_WILLNEED),
	    posix_madvise(p, ps, POSIX_MADV_DONTNEED));
	munmap(p, ps);

	getrlimit(RLIMIT_MEMLOCK, &old);
	rl.rlim_cur = ps;
	rl.rlim_max = old.rlim_max;
	r = setrlimit(RLIMIT_MEMLOCK, &rl);
	p = mmap(NULL, 2 * ps, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE,
	    -1, 0);
	memset(p, 1, 2 * ps);
	errno = 0;
	{
		int mr = mlock(p, 2 * ps);

		emit("c233.mm.mlock_rlim set=%d r=%d errno=%d", r, mr, errno);
	}
	munmap(p, 2 * ps);
	setrlimit(RLIMIT_MEMLOCK, &old);
}

static semaphore_t g_c233_sem;
static volatile int g_c233_sem_ready;
static volatile kern_return_t g_c233_sem_kr = -1;

static void *
c233_sem_waiter(void *arg)
{
	(void)arg;
	g_c233_sem_ready = 1;
	g_c233_sem_kr = semaphore_wait(g_c233_sem);
	return NULL;
}

static void
case_c233_msem2(void)
{
	semaphore_t s;
	pthread_t th;
	kern_return_t kr, kr2;
	int spins = 0;

	kr = semaphore_create(mach_task_self(), &s, SYNC_POLICY_FIFO, 0);
	g_c233_sem = s;
	pthread_create(&th, NULL, c233_sem_waiter, NULL);
	while (!g_c233_sem_ready && spins++ < 2000) {
		usleep(1000);
	}
	{
		thread_basic_info_data_t bi;
		mach_msg_type_number_t bc;
		thread_t mt = pthread_mach_thread_np(th);
		int blocked = 0;

		for (spins = 0; spins < 2000 && !blocked; spins++) {
			memset(&bi, 0, sizeof(bi));
			bc = THREAD_BASIC_INFO_COUNT;
			if (thread_info(mt, THREAD_BASIC_INFO,
			    (thread_info_t)&bi, &bc) == KERN_SUCCESS &&
			    bi.run_state == TH_STATE_WAITING) {
				blocked = 1;
			} else {
				usleep(1000);
			}
		}
		kr2 = blocked ? semaphore_signal_thread(s, mt) : -1;
	}
	pthread_join(th, NULL);
	emit("c233.msem.sigthread create=%d sig=%d wait=%d", (int)kr,
	    (int)kr2, (int)g_c233_sem_kr);
	emit("c233.msem.destroy kr=%d", (int)semaphore_destroy(mach_task_self(), s));
}

static void
case_c233_thr3(void)
{
	thread_extended_policy_data_t ep = { 0 }, gp = { 1 };
	mach_msg_type_number_t cnt = THREAD_EXTENDED_POLICY_COUNT;
	boolean_t def = TRUE;
	thread_act_array_t ths;
	mach_msg_type_number_t nth, i;
	thread_basic_info_data_t bi;
	thread_port_t tp;
	pthread_t th;
	kern_return_t kr, kr2, kr3;

	kr = thread_policy_set(mach_thread_self(), THREAD_EXTENDED_POLICY,
	    (thread_policy_t)&ep, THREAD_EXTENDED_POLICY_COUNT);
	kr2 = thread_policy_get(mach_thread_self(), THREAD_EXTENDED_POLICY,
	    (thread_policy_t)&gp, &cnt, &def);
	emit("c233.thr.ext set=%d get=%d timeshare=%d cnt1=%d def=%d",
	    (int)kr, (int)kr2, gp.timeshare == 0,
	    cnt == THREAD_EXTENDED_POLICY_COUNT, def != 0);
	pthread_create(&th, NULL, thr_fn, NULL);
	tp = pthread_mach_thread_np(th);
	kr = thread_suspend(tp);
	kr2 = thread_suspend(tp);
	memset(&bi, 0, sizeof(bi));
	cnt = THREAD_BASIC_INFO_COUNT;
	kr3 = thread_info(tp, THREAD_BASIC_INFO, (thread_info_t)&bi, &cnt);
	emit("c233.thr.susp2 kr=%d kr2=%d info=%d susp2=%d", (int)kr,
	    (int)kr2, (int)kr3, bi.suspend_count == 2);
	thread_resume(tp);
	thread_resume(tp);
	pthread_join(th, NULL);
	kr = task_threads(mach_task_self(), &ths, &nth);
	{
		int all = nth > 0;

		for (i = 0; i < nth; i++) {
			if (ths[i] == MACH_PORT_NULL) {
				all = 0;
			}
		}
		emit("c233.thr.task_threads kr=%d ge1=%d all_nz=%d",
		    (int)kr, nth >= 1, all);
	}
	for (i = 0; i < nth; i++) {
		mach_port_deallocate(mach_task_self(), ths[i]);
	}
	vm_deallocate(mach_task_self(), (vm_address_t)ths,
	    nth * sizeof(thread_t));
}

static void
case_c233_host3(void)
{
	natural_t nproc = 0, i, j;
	processor_info_array_t info = NULL;
	mach_msg_type_number_t cnt = 0;
	host_load_info_data_t hli;
	processor_set_name_t pset = MACH_PORT_NULL;
	thread_t th = mach_thread_self();
	host_t host = mach_host_self();
	unsigned long ticks;
	kern_return_t kr;
	int ncpu = (int)sysconf(_SC_NPROCESSORS_ONLN);
	int arm = 1;

	kr = host_processor_info(host, PROCESSOR_BASIC_INFO, &nproc, &info,
	    &cnt);
	for (i = 0; i < nproc; i++) {
		processor_basic_info_t b = (processor_basic_info_t)
		    ((char *)info + i * PROCESSOR_BASIC_INFO_COUNT *
		    sizeof(integer_t));

		if (b->cpu_type != CPU_TYPE_ARM64) {
			arm = 0;
		}
	}
	emit("c233.host.proc_basic kr=%d ncpu_eq=%d cnt_eq=%d arm64=%d",
	    (int)kr, (int)nproc == ncpu,
	    cnt == nproc * PROCESSOR_BASIC_INFO_COUNT, arm);
	vm_deallocate(mach_task_self(), (vm_address_t)info,
	    cnt * sizeof(integer_t));
	info = NULL;
	kr = host_processor_info(host, PROCESSOR_CPU_LOAD_INFO, &nproc, &info,
	    &cnt);
	ticks = 0;
	for (i = 0; i < nproc; i++) {
		processor_cpu_load_info_t l = (processor_cpu_load_info_t)
		    ((char *)info + i * PROCESSOR_CPU_LOAD_INFO_COUNT *
		    sizeof(integer_t));

		for (j = 0; j < CPU_STATE_MAX; j++) {
			ticks += l->cpu_ticks[j];
		}
	}
	emit("c233.host.proc_load kr=%d ncpu_eq=%d cnt_eq=%d ticks_pos=%d",
	    (int)kr, (int)nproc == ncpu,
	    cnt == nproc * PROCESSOR_CPU_LOAD_INFO_COUNT, ticks > 0);
	vm_deallocate(mach_task_self(), (vm_address_t)info,
	    cnt * sizeof(integer_t));
	kr = thread_get_assignment(th, &pset);
	emit("c233.host.thr_assign kr=%d nz=%d", (int)kr,
	    pset != MACH_PORT_NULL);
	if (pset != MACH_PORT_NULL) {
		mach_port_deallocate(mach_task_self(), pset);
	}
	mach_port_deallocate(mach_task_self(), th);
	memset(&hli, 0, sizeof(hli));
	cnt = HOST_LOAD_INFO_COUNT;
	kr = host_statistics(host, HOST_LOAD_INFO, (host_info_t)&hli, &cnt);
	emit("c233.host.load kr=%d cntfull=%d avenrun0_nonneg=%d", (int)kr,
	    cnt == HOST_LOAD_INFO_COUNT, hli.avenrun[0] >= 0);
	mach_port_deallocate(mach_task_self(), host);
}

static void
case_c233_proc4(void)
{
	int pid = getpid(), n, i, found, tp = -1;
	int pids[1024];
	char got[PATH_MAX];
	void *m;
	int fd;
	struct proc_taskallinfo tai;
	struct proc_bsdshortinfo bsi;
	struct rusage_info_v4 ru;
	struct rlimit rl;
	uint64_t tids[64];
	char fdbuf[4096];

	n = pid_for_task(mach_task_self(), &tp);
	emit("c233.proc.pid_for_task kr=%d eq=%d", n, tp == pid);
	write_file("regf", "hello", 0644);
	fd = open("regf", O_RDONLY);
	m = mmap(NULL, getpagesize(), PROT_READ, MAP_PRIVATE, fd, 0);
	memset(got, 0, sizeof(got));
	n = proc_regionfilename(pid, (uint64_t)(uintptr_t)m, got, sizeof(got));
	emit("c233.proc.regionfile n_pos=%d suffix=%d", n > 0,
	    n > 0 && strstr(got, "regf") != NULL);
	munmap(m, getpagesize());
	close(fd);
	{
		pid_t ch = fork();

		if (ch == 0) {
			usleep(300000);
			_exit(0);
		}
		usleep(50000);
		n = proc_listchildpids(pid, pids, sizeof(pids));
		found = 0;
		for (i = 0; i < n && i < (int)(sizeof(pids) / sizeof(pids[0]));
		    i++) {
			if (pids[i] == ch) {
				found = 1;
			}
		}
		emit("c233.proc.listchild n_pos=%d found=%d", n > 0, found);
		waitpid(ch, NULL, 0);
	}
	n = proc_listpgrppids(getpgrp(), pids, sizeof(pids));
	found = 0;
	for (i = 0; i < n && i < (int)(sizeof(pids) / sizeof(pids[0])); i++) {
		if (pids[i] == pid) {
			found = 1;
		}
	}
	emit("c233.proc.listpgrp n_pos=%d found=%d", n > 0, found);
	memset(&tai, 0, sizeof(tai));
	n = proc_pidinfo(pid, PROC_PIDTASKALLINFO, 0, &tai, sizeof(tai));
	emit("c233.proc.taskallinfo nfull=%d pid_eq=%d ppid_eq=%d thr1=%d",
	    n == (int)sizeof(tai), tai.pbsd.pbi_pid == (uint32_t)pid,
	    tai.pbsd.pbi_ppid == (uint32_t)getppid(),
	    tai.ptinfo.pti_threadnum == 1);
	memset(&bsi, 0, sizeof(bsi));
	n = proc_pidinfo(pid, PROC_PIDT_SHORTBSDINFO, 0, &bsi, sizeof(bsi));
	emit("c233.proc.shortbsd nfull=%d pid_eq=%d uid_eq=%d",
	    n == (int)sizeof(bsi), bsi.pbsi_pid == (uint32_t)pid,
	    bsi.pbsi_uid == getuid());
	memset(fdbuf, 0, sizeof(fdbuf));
	n = proc_pidinfo(pid, PROC_PIDLISTFDS, 0, fdbuf, sizeof(fdbuf));
	found = 0;
	for (i = 0; i + (int)sizeof(struct proc_fdinfo) <= n;
	    i += sizeof(struct proc_fdinfo)) {
		struct proc_fdinfo *fi = (struct proc_fdinfo *)(fdbuf + i);

		if (fi->proc_fd == 0) {
			found = 1;
		}
	}
	emit("c233.proc.listfds mult=%d has0=%d", n > 0 &&
	    n % sizeof(struct proc_fdinfo) == 0, found);
	memset(tids, 0, sizeof(tids));
	n = proc_pidinfo(pid, PROC_PIDLISTTHREADS, 0, tids, sizeof(tids));
	emit("c233.proc.listthreads one=%d tid_pos=%d",
	    n == (int)sizeof(uint64_t), n > 0 && tids[0] != 0);
	write_file("pv", "abcde", 0644);
	fd = open("pv", O_RDONLY);
	{
		struct vnode_fdinfowithpath vp;
		char want[PATH_MAX];

		memset(&vp, 0, sizeof(vp));
		n = proc_pidfdinfo(pid, fd, PROC_PIDFDVNODEPATHINFO, &vp,
		    sizeof(vp));
		getcwd(want, sizeof(want));
		strlcat(want, "/pv", sizeof(want));
		emit("c233.proc.fdvnodepath nfull=%d size5=%d path_eq=%d",
		    n == (int)sizeof(vp),
		    vp.pvip.vip_vi.vi_stat.vst_size == 5,
		    strcmp(vp.pvip.vip_path, want) == 0);
	}
	close(fd);
	memset(&ru, 0, sizeof(ru));
	n = proc_pid_rusage(pid, RUSAGE_INFO_V4, (rusage_info_t *)&ru);
	emit("c233.proc.rusage_v4 r=%d start_pos=%d phys_pos=%d", n,
	    ru.ri_proc_start_abstime > 0, ru.ri_phys_footprint > 0);
	getrlimit(RLIMIT_NOFILE, &rl);
	{
		struct rlimit low = rl;
		int sr, dt;

		low.rlim_cur = 256;
		sr = setrlimit(RLIMIT_NOFILE, &low);
		dt = getdtablesize();
		setrlimit(RLIMIT_NOFILE, &rl);
		emit("c233.proc.dtablesize set=%d eq256=%d pos=%d", sr,
		    dt == 256, dt > 0);
	}
	emit("c233.proc.issetugid v=%d", issetugid());
	{
		int before = getpriority(PRIO_PROCESS, pid);
		int nr = nice(5);
		int after = getpriority(PRIO_PROCESS, pid);
		int want = before + 5 > 20 ? 20 : before + 5;

		emit("c233.proc.prio range=%d nr_eq_after=%d after_want=%d",
		    before >= -20 && before <= 20, nr == after, after == want);
	}
}

static void
case_c233_sys3(void)
{
	struct loadavg la;
	size_t sz;
	int r, ncpu = 0, argmax = 0, arm = 0, bo = 0;
	char rel[128];
	int mib[4];
	struct kinfo_proc kp;

	memset(&la, 0, sizeof(la));
	sz = sizeof(la);
	errno = 0;
	r = sysctlbyname("vm.loadavg", &la, &sz, NULL, 0);
	emit("c233.sys.loadavg r=%d sz=%zu scale_pos=%d errno=%d", r, sz,
	    la.fscale > 0, errno);
	rel[0] = '\0';
	sz = sizeof(rel);
	r = sysctlbyname("kern.osrelease", rel, &sz, NULL, 0);
	emit("c233.sys.osrelease r=%d len_pos=%d digit=%d", r, sz > 0,
	    rel[0] >= '0' && rel[0] <= '9');
	sz = sizeof(ncpu);
	r = sysctlbyname("hw.ncpu", &ncpu, &sz, NULL, 0);
	emit("c233.sys.ncpu r=%d eq_sysconf=%d", r,
	    ncpu == (int)sysconf(_SC_NPROCESSORS_ONLN));
	sz = sizeof(argmax);
	r = sysctlbyname("kern.argmax", &argmax, &sz, NULL, 0);
	emit("c233.sys.argmax r=%d eq_sysconf=%d", r,
	    argmax == (int)sysconf(_SC_ARG_MAX));
	sz = sizeof(arm);
	r = sysctlbyname("hw.optional.arm64", &arm, &sz, NULL, 0);
	emit("c233.sys.arm64 r=%d v1=%d", r, arm == 1);
	sz = sizeof(bo);
	r = sysctlbyname("hw.byteorder", &bo, &sz, NULL, 0);
	emit("c233.sys.byteorder r=%d le=%d", r, bo == 1234);
	{
		unsigned long long cll = 0;

		sz = sizeof(cll);
		errno = 0;
		r = sysctlbyname("hw.cachelinesize", &cll, &sz, NULL, 0);
		emit("c233.sys.cacheline r=%d pow2=%d szfull=%d errno=%d", r,
		    cll > 0 && (cll & (cll - 1)) == 0, sz == sizeof(cll),
		    errno);
	}
	mib[0] = CTL_KERN;
	mib[1] = KERN_PROC;
	mib[2] = KERN_PROC_PID;
	mib[3] = getpid();
	memset(&kp, 0, sizeof(kp));
	sz = sizeof(kp);
	errno = 0;
	r = sysctl(mib, 4, &kp, &sz, NULL, 0);
	emit("c233.sys.kinfo r=%d szfull=%d pid_eq=%d ppid_eq=%d errno=%d", r,
	    sz == sizeof(kp), kp.kp_proc.p_pid == getpid(),
	    kp.kp_eproc.e_ppid == getppid(), errno);
}

static void
case_c233_file4(void)
{
	int dfd, fd, fd2, r;
	struct stat st;
	struct statfs fsb;
	struct timeval tv[2];
	char got[PATH_MAX], want[PATH_MAX];

	case_dir("c233file");
	dfd = open(".", O_RDONLY | O_DIRECTORY);
	errno = 0;
	r = mkfifoat(dfd, "fifo", 0600);
	memset(&st, 0, sizeof(st));
	fstatat(dfd, "fifo", &st, AT_SYMLINK_NOFOLLOW);
	emit("c233.file.mkfifoat r=%d fifo=%d mode=%o errno=%d", r,
	    S_ISFIFO(st.st_mode), (unsigned)(st.st_mode & 0777), errno);
	unlinkat(dfd, "fifo", 0);
	write_file("f", "12345", 0644);
	errno = 0;
	emit("c233.file.pathconf name_pos=%d errno=%d",
	    pathconf(".", _PC_NAME_MAX) > 0, errno);
	{
		int pf[2];

		pipe(pf);
		emit("c233.file.pipebuf val=%ld pos=%d",
		    fpathconf(pf[0], _PC_PIPE_BUF),
		    fpathconf(pf[0], _PC_PIPE_BUF) > 0);
		close(pf[0]);
		close(pf[1]);
	}
	fd = open("f", O_RDONLY);
	memset(&st, 0, sizeof(st));
	memset(&fsb, 0, sizeof(fsb));
	fstat(fd, &st);
	fstatfs(fd, &fsb);
	if (getcwd(want, sizeof(want)) == NULL) {
		want[0] = '\0';
	}
	strlcat(want, "/f", sizeof(want));
	memset(got, 0, sizeof(got));
	errno = 0;
	r = (int)fsgetpath(got, sizeof(got), &fsb.f_fsid, st.st_ino);
	emit("c233.file.fsgetpath r_pos=%d path_eq=%d errno=%d", r > 0,
	    strcmp(got, want) == 0, errno);
	memset(tv, 0, sizeof(tv));
	tv[0].tv_sec = 1111111111;
	tv[1].tv_sec = 1234567890;
	futimes(fd, tv);
	fstat(fd, &st);
	emit("c233.file.futimes mtime_eq=%d",
	    (long long)st.st_mtimespec.tv_sec == 1234567890);
	fchflags(fd, UF_NODUMP);
	fstat(fd, &st);
	r = (st.st_flags & UF_NODUMP) != 0;
	fchflags(fd, 0);
	fstat(fd, &st);
	emit("c233.file.fchflags set=%d clear=%d", r,
	    (st.st_flags & UF_NODUMP) == 0);
	errno = 0;
	r = fchownat(dfd, "f", -1, -1, 0);
	emit("c233.file.fchownat r=%d errno=%d", r, errno);
	errno = 0;
	r = fchmodat(dfd, "f", 0640, 0);
	fstatat(dfd, "f", &st, 0);
	emit("c233.file.fchmodat r=%d mode640=%d errno=%d", r,
	    (st.st_mode & 0777) == 0640, errno);
	renameat(dfd, "f", dfd, "g");
	fd2 = openat(dfd, "g", O_RDONLY);
	emit("c233.file.renameat g=%d f_gone=%d", fd2 >= 0,
	    openat(dfd, "f", O_RDONLY) < 0);
	close(fd2);
	close(fd);
	close(dfd);
}

static void
case_c233_filefh(void)
{
	fhandle_t fh;
	char got[PATH_MAX], want[PATH_MAX];
	int fd2, r;

	case_dir("c233fh");
	write_file("h", "abc", 0644);
	memset(&fh, 0, sizeof(fh));
	errno = 0;
	r = getfh("h", &fh);
	fd2 = r == 0 ? fhopen(&fh, O_RDONLY) : -1;
	memset(got, 0, sizeof(got));
	if (fd2 >= 0) {
		fcntl(fd2, F_GETPATH, got);
	}
	if (getcwd(want, sizeof(want)) == NULL) {
		want[0] = '\0';
	}
	strlcat(want, "/h", sizeof(want));
	emit("c233.file.getfh r=%d len_pos=%d open_ok=%d path_eq=%d", r,
	    fh.fh_len > 0, fd2 >= 0, strcmp(got, want) == 0);
	if (fd2 >= 0) {
		close(fd2);
	}
}

static void
case_c233_kq5(void)
{
	int kq, fd, n;
	struct kevent ch, ev;
	struct kevent64_s c64, e64;
	struct timespec ts = { 1, 0 };

	kq = kqueue();
	fd = open("vnode", O_CREAT | O_RDWR, 0644);
	EV_SET(&ch, fd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
	    NOTE_WRITE | NOTE_DELETE, 0, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);
	write(fd, "x", 1);
	n = kevent(kq, NULL, 0, &ev, 1, &ts);
	emit("c233.kq.vnode_write n=%d write=%d", n,
	    n == 1 && (ev.fflags & NOTE_WRITE) != 0);
	unlink("vnode");
	n = kevent(kq, NULL, 0, &ev, 1, &ts);
	emit("c233.kq.vnode_delete n=%d del=%d", n,
	    n == 1 && (ev.fflags & NOTE_DELETE) != 0);
	close(fd);
	close(kq);
	kq = kqueue();
	EV_SET(&ch, 1, EVFILT_USER, EV_ADD | EV_RECEIPT, 0, 0, NULL);
	n = kevent(kq, &ch, 1, &ev, 1, &ts);
	emit("c233.kq.receipt_ok n=%d error_flag=%d data0=%d", n,
	    n == 1 && (ev.flags & EV_ERROR) != 0, n == 1 && ev.data == 0);
	close(kq);
	kq = kqueue();
	EV_SET64(&c64, 7, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, 0, 0, 0);
	kevent64(kq, &c64, 1, NULL, 0, 0, NULL);
	EV_SET64(&c64, 7, EVFILT_USER, 0, NOTE_TRIGGER, 0, 0, 0, 0);
	kevent64(kq, &c64, 1, NULL, 0, 0, NULL);
	n = kevent64(kq, NULL, 0, &e64, 1, 0, &ts);
	emit("c233.kq.k64_user n=%d user=%d ident7=%d", n,
	    n == 1 && e64.filter == EVFILT_USER, n == 1 && e64.ident == 7);
	close(kq);
}

static void
case_c233_sock4(void)
{
	int a, b, r;
	char pa[128], pb[128], buf[8];
	struct sockaddr_un sa, sb, from;
	socklen_t fl;

	snprintf(pa, sizeof(pa), "/tmp/c233a.%d", (int)getpid());
	snprintf(pb, sizeof(pb), "/tmp/c233b.%d", (int)getpid());
	a = socket(AF_UNIX, SOCK_DGRAM, 0);
	b = socket(AF_UNIX, SOCK_DGRAM, 0);
	memset(&sa, 0, sizeof(sa));
	sa.sun_family = AF_UNIX;
	strlcpy(sa.sun_path, pa, sizeof(sa.sun_path));
	memset(&sb, 0, sizeof(sb));
	sb.sun_family = AF_UNIX;
	strlcpy(sb.sun_path, pb, sizeof(sb.sun_path));
	bind(a, (struct sockaddr *)&sa, SUN_LEN(&sa));
	bind(b, (struct sockaddr *)&sb, SUN_LEN(&sb));
	sendto(a, "x", 1, 0, (struct sockaddr *)&sb, SUN_LEN(&sb));
	memset(&from, 0, sizeof(from));
	fl = sizeof(from);
	r = (int)recvfrom(b, buf, sizeof(buf), 0, (struct sockaddr *)&from, &fl);
	emit("c233.sock.dgram_src n=%d path_eq=%d fam_un=%d", r,
	    strcmp(from.sun_path, pa) == 0, from.sun_family == AF_UNIX);
	unlink(pa);
	unlink(pb);
	close(a);
	close(b);
	a = socket(AF_UNIX, SOCK_DGRAM, 0);
	errno = 0;
	r = (int)send(a, "x", 1, 0);
	emit("c233.sock.dgram_nodest r=%d errno=%d", r, errno);
	close(a);
}

/* --- C243 groups: fd edges, mmap/mprotect edges, proc_info flavors,
 * signals, sockets.  Deterministic values only (booleans, errnos). --- */

static volatile sig_atomic_t g_c243_sigflag;
static volatile sig_atomic_t g_c243_sigblocked;
static char g_c243_altstack[SIGSTKSZ];

static void
c243_h_simple(int sig)
{
	g_c243_sigflag = sig;
}

static void
c243_h_nodefer(int sig)
{
	sigset_t ss;

	sigprocmask(SIG_BLOCK, NULL, &ss);
	g_c243_sigblocked = sigismember(&ss, sig);
	g_c243_sigflag = sig;
}

static void
case_c243_fd(void)
{
	int a, b, c, d, x, r, p[2];
	struct flock lk;
	struct fstore fst;
	char buf[8];

	case_dir("c243_fd");
	a = open("fdfile", O_CREAT | O_RDWR | O_TRUNC, 0644);
	write(a, "0123456789", 10);
	b = fcntl(a, F_DUPFD, 20);
	emit("c243.fd.dupfd ge20=%d cloexec=%d same_fl=%d", b >= 20,
	    (fcntl(b, F_GETFD) & FD_CLOEXEC) != 0,
	    fcntl(b, F_GETFL) == fcntl(a, F_GETFL));
	c = fcntl(a, F_DUPFD_CLOEXEC, 0);
	emit("c243.fd.dupfd_cloexec ok=%d cloexec=%d", c >= 0,
	    c >= 0 && (fcntl(c, F_GETFD) & FD_CLOEXEC) != 0);
	r = dup2(a, a);
	emit("c243.fd.dup2_self ok=%d", r == a);
	errno = 0;
	r = dup2(a, -1);
	emit("c243.fd.dup2_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = dup2(a, 1000000);
	emit("c243.fd.dup2_huge r=%d errno=%d", r, errno);
	emit("c243.fd.shared_off eq=%d",
	    lseek(a, 0, SEEK_CUR) == lseek(b, 0, SEEK_CUR));
	fcntl(a, F_SETFL, fcntl(a, F_GETFL) | O_NONBLOCK);
	emit("c243.fd.nonblock on=%d",
	    (fcntl(a, F_GETFL) & O_NONBLOCK) != 0);
	fcntl(a, F_SETFL, fcntl(a, F_GETFL) & ~O_NONBLOCK);
	errno = 0;
	r = fcntl(a, F_NOCACHE, 1);
	emit("c243.fd.nocache r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(a, F_RDAHEAD, 1);
	emit("c243.fd.rdahead r=%d errno=%d", r, errno);
	memset(&fst, 0, sizeof(fst));
	fst.fst_flags = F_ALLOCATECONTIG;
	fst.fst_posmode = F_PEOFPOSMODE;
	fst.fst_length = getpagesize();
	errno = 0;
	r = fcntl(a, F_PREALLOCATE, &fst);
	emit("c243.fd.prealloc pos=%d errno=%d", r >= 0, errno);

	d = open("fdfile", O_RDWR);
	memset(&lk, 0, sizeof(lk));
	lk.l_type = F_WRLCK;
	lk.l_whence = SEEK_SET;
	lk.l_len = 4;
	r = fcntl(a, F_SETLK, &lk);
	memset(&lk, 0, sizeof(lk));
	lk.l_type = F_WRLCK;
	lk.l_whence = SEEK_SET;
	lk.l_len = 4;
	r = fcntl(d, F_GETLK, &lk);
	emit("c243.fd.lock_sameproc getlk=%d unlock=%d", r,
	    lk.l_type == F_UNLCK);
	memset(&lk, 0, sizeof(lk));
	lk.l_type = F_UNLCK;
	lk.l_whence = SEEK_SET;
	lk.l_len = 4;
	fcntl(a, F_SETLK, &lk);
	memset(&lk, 0, sizeof(lk));
	lk.l_type = F_WRLCK;
	lk.l_whence = SEEK_SET;
	lk.l_len = 4;
	r = fcntl(a, F_OFD_SETLK, &lk);
	memset(&lk, 0, sizeof(lk));
	lk.l_type = F_WRLCK;
	lk.l_whence = SEEK_SET;
	lk.l_len = 4;
	r = fcntl(d, F_OFD_GETLK, &lk);
	emit("c243.fd.ofd_conflict r=%d type_wr=%d", r, lk.l_type == F_WRLCK);
	memset(&lk, 0, sizeof(lk));
	lk.l_type = F_WRLCK;
	lk.l_whence = SEEK_SET;
	lk.l_len = 4;
	r = fcntl(b, F_OFD_GETLK, &lk);
	emit("c243.fd.ofd_same_ofd r=%d unlock=%d", r, lk.l_type == F_UNLCK);
	memset(&lk, 0, sizeof(lk));
	lk.l_type = F_UNLCK;
	lk.l_whence = SEEK_SET;
	lk.l_len = 4;
	fcntl(a, F_OFD_SETLK, &lk);
	memset(&lk, 0, sizeof(lk));
	lk.l_type = F_WRLCK;
	lk.l_whence = SEEK_SET;
	lk.l_len = 4;
	r = fcntl(d, F_OFD_GETLK, &lk);
	emit("c243.fd.ofd_released r=%d unlock=%d", r, lk.l_type == F_UNLCK);

	pipe(p);
	emit("c243.fd.nosigpipe default=%d", fcntl(p[1], F_GETNOSIGPIPE));
	fcntl(p[1], F_SETNOSIGPIPE, 1);
	emit("c243.fd.nosigpipe set=%d", fcntl(p[1], F_GETNOSIGPIPE));
	errno = 0;
	r = fcntl(p[0], F_FULLFSYNC, 0);
	emit("c243.fd.fullfsync_pipe r=%d errno=%d", r, errno);
	fcntl(p[0], F_SETOWN, getpid());
	r = fcntl(p[0], F_GETOWN);
	emit("c243.fd.setown pos=%d pgrp=%d", r > 0, r == getpgrp());
	close(p[0]);
	close(p[1]);
	errno = 0;
	r = fcntl(p[0], F_GETFD);
	emit("c243.fd.closed r=%d errno=%d", r, errno);

	errno = 0;
	x = open("fdfile", O_RDONLY | O_DIRECTORY);
	emit("c243.fd.opendir_file fail=%d errno=%d", x < 0, errno);
	if (x >= 0)
		close(x);
	symlink("fdfile", "fdlink");
	errno = 0;
	x = open("fdlink", O_RDONLY | O_NOFOLLOW);
	emit("c243.fd.nofollow fail=%d errno=%d", x < 0, errno);
	if (x >= 0)
		close(x);
	errno = 0;
	x = openat(-1, "fdfile", O_RDONLY);
	emit("c243.fd.openat_badfd fail=%d errno=%d", x < 0, errno);
	if (x >= 0)
		close(x);
	x = open("fdfile", O_RDONLY);
	errno = 0;
	r = ftruncate(x, 0);
	emit("c243.fd.trunc_rdonly r=%d errno=%d", r, errno);
	close(x);
	x = open("/dev/null", O_WRONLY);
	errno = 0;
	r = ftruncate(x, 0);
	emit("c243.fd.trunc_null r=%d errno=%d", r, errno);
	close(x);
	unlink("fdlink");

	close(a);
	errno = 0;
	r = (int)read(b, buf, sizeof(buf));
	emit("c243.fd.dup_after_close r=%d errno=%d", r, errno);
	close(b);
	close(c);
	close(d);
	unlink("fdfile");
}

static void
case_c243_mmap(void)
{
	int ps = getpagesize(), fd, r;
	void *p, *q;
	char vec[1], c;

	case_dir("c243_mmap");
	p = mmap(NULL, 2 * ps, PROT_NONE, MAP_ANON | MAP_PRIVATE, -1, 0);
	errno = 0;
	r = mprotect(p, ps, PROT_READ | PROT_WRITE);
	emit("c243.mmap.prot_none r=%d errno=%d", r, errno);
	if (r == 0) {
		((char *)p)[0] = 7;
		c = ((char *)p)[0];
		emit("c243.mmap.rw_value v=%d", c == 7);
	}
	errno = 0;
	r = mprotect(p, 2 * ps, PROT_READ);
	emit("c243.mmap.prot_span r=%d errno=%d", r, errno);
	errno = 0;
	r = mprotect(p, ps, 0x40000000);
	emit("c243.mmap.prot_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = mprotect((char *)p + 1, ps, PROT_READ);
	emit("c243.mmap.prot_unalign r=%d errno=%d", r, errno);
	errno = 0;
	r = munmap((char *)p + 1, ps);
	emit("c243.mmap.munmap_unalign r=%d errno=%d", r, errno);
	munmap(p, 2 * ps);

	errno = 0;
	p = mmap(NULL, 0, PROT_READ, MAP_ANON | MAP_PRIVATE, -1, 0);
	emit("c243.mmap.len0 fail=%d errno=%d", p == MAP_FAILED, errno);
	errno = 0;
	p = mmap(NULL, ps, PROT_READ, MAP_PRIVATE, 999, 0);
	emit("c243.mmap.badfd fail=%d errno=%d", p == MAP_FAILED, errno);
	errno = 0;
	p = mmap(NULL, ps, PROT_READ, MAP_SHARED | MAP_ANON, -1, 0);
	emit("c243.mmap.shared_anon fail=%d errno=%d", p == MAP_FAILED, errno);
	if (p != MAP_FAILED)
		munmap(p, ps);

	fd = open("mmfile", O_CREAT | O_RDWR | O_TRUNC, 0644);
	write(fd, "abc", 3);
	ftruncate(fd, ps);
	p = mmap(NULL, ps, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	((char *)p)[0] = 'x';
	r = msync(p, ps, MS_SYNC);
	lseek(fd, 0, SEEK_SET);
	read(fd, vec, 1);
	emit("c243.mmap.msync r=%d visible=%d", r, vec[0] == 'x');
	errno = 0;
	r = msync(p, ps, 0x4000);
	emit("c243.mmap.msync_badflags r=%d errno=%d", r, errno);
	errno = 0;
	r = msync((char *)p + 1, ps, MS_SYNC);
	emit("c243.mmap.msync_unalign r=%d errno=%d", r, errno);
	vec[0] = 0;
	errno = 0;
	r = mincore(p, ps, vec);
	emit("c243.mmap.mincore r=%d errno=%d resident=%d", r, errno,
	    r == 0 ? (vec[0] & 1) : 0);
	errno = 0;
	r = madvise(p, ps, MADV_DONTNEED);
	emit("c243.mmap.madv_dontneed r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, ps, MADV_FREE_REUSABLE);
	emit("c243.mmap.madv_free_reusable r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, ps, MADV_FREE_REUSE);
	emit("c243.mmap.madv_free_reuse r=%d errno=%d", r, errno);
	q = mmap(p, ps, PROT_READ, MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0);
	emit("c243.mmap.fixed same=%d", q == p);
	munmap(q, ps);
	close(fd);

	p = mmap(NULL, ps, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	errno = 0;
	r = posix_madvise(p, ps, 999);
	emit("c243.mmap.posix_madv_bad r=%d errno=%d", r, errno);
	munmap(p, ps);
	unlink("mmfile");
}

static void
case_c243_procinfo5(void)
{
	struct proc_bsdinfo bi;
	struct proc_taskinfo ti;
	struct proc_threadinfo th;
	struct proc_fdinfo fdi[256];
	struct vnode_fdinfowithpath vp;
	struct pipe_fdinfo pi;
	struct proc_vnodepathinfo vpi;
	struct proc_workqueueinfo wq;
	uint64_t tids[64];
	char buf[256], *base;
	int n, cnt, i, fd, pfd[2], r, has_fd;

	case_dir("c243_procinfo");
	fd = open("pf", O_CREAT | O_RDWR, 0644);
	pipe(pfd);
	memset(&bi, 0, sizeof(bi));
	n = proc_pidinfo(getpid(), PROC_PIDTBSDINFO, 0, &bi, sizeof(bi));
	emit("c243.proc.bsd n=%d self=%d uid=%d nfiles_pos=%d", n,
	    (pid_t)bi.pbi_pid == getpid(), bi.pbi_uid == getuid(),
	    bi.pbi_nfiles > 0);
	memset(&ti, 0, sizeof(ti));
	n = proc_pidinfo(getpid(), PROC_PIDTASKINFO, 0, &ti, sizeof(ti));
	emit("c243.proc.task n=%d virt_ge_res=%d res_pos=%d threads_pos=%d", n,
	    ti.pti_virtual_size >= ti.pti_resident_size,
	    ti.pti_resident_size > 0, ti.pti_threadnum >= 1);
	memset(fdi, 0, sizeof(fdi));
	n = proc_pidinfo(getpid(), PROC_PIDLISTFDS, 0, fdi, sizeof(fdi));
	cnt = n / (int)sizeof(fdi[0]);
	has_fd = 0;
	for (i = 0; i < cnt && i < 256; i++)
		if (fdi[i].proc_fd == fd)
			has_fd = 1;
	emit("c243.proc.listfds mod0=%d cnt3=%d our_fd=%d type_nz=%d",
	    n % (int)sizeof(fdi[0]) == 0, cnt >= 3, has_fd,
	    cnt > 0 && fdi[0].proc_fdtype != 0);
	memset(&vp, 0, sizeof(vp));
	n = proc_pidfdinfo(getpid(), fd, PROC_PIDFDVNODEPATHINFO, &vp,
	    sizeof(vp));
	base = strrchr(vp.pvip.vip_path, '/');
	emit("c243.proc.fdvnode n=%d vnode=%d base_pf=%d rdwr=%d", n,
	    vp.pfi.fi_type == PROX_FDTYPE_VNODE,
	    base != NULL && strcmp(base + 1, "pf") == 0,
	    (vp.pfi.fi_openflags & O_RDWR) == O_RDWR);
	memset(&pi, 0, sizeof(pi));
	n = proc_pidfdinfo(getpid(), pfd[0], PROC_PIDFDPIPEINFO, &pi,
	    sizeof(pi));
	emit("c243.proc.fdpipe n=%d pipe=%d", n,
	    pi.pfi.fi_type == PROX_FDTYPE_PIPE);
	memset(tids, 0, sizeof(tids));
	n = proc_pidinfo(getpid(), PROC_PIDLISTTHREADS, 0, tids, sizeof(tids));
	cnt = n / (int)sizeof(tids[0]);
	memset(&th, 0, sizeof(th));
	r = cnt > 0 ? proc_pidinfo(getpid(), PROC_PIDTHREADINFO, tids[0], &th,
	    sizeof(th)) : 0;
	emit("c243.proc.thread mod0=%d cnt_pos=%d full=%d state_le5=%d "
	    "prio_pos=%d", n % (int)sizeof(tids[0]) == 0, cnt >= 1,
	    r == (int)sizeof(th),
	    th.pth_run_state >= 0 && th.pth_run_state <= 5,
	    th.pth_priority > 0);
	memset(&vpi, 0, sizeof(vpi));
	n = proc_pidinfo(getpid(), PROC_PIDVNODEPATHINFO, 0, &vpi, sizeof(vpi));
	base = strrchr(vpi.pvi_cdir.vip_path, '/');
	emit("c243.proc.vnodepath n=%d cdir_base=%d rdir_empty=%d", n,
	    base != NULL && strcmp(base + 1, "c243_procinfo") == 0,
	    vpi.pvi_rdir.vip_path[0] == '\0');
	memset(&wq, 0, sizeof(wq));
	n = proc_pidinfo(getpid(), PROC_PIDWORKQUEUEINFO, 0, &wq, sizeof(wq));
	emit("c243.proc.wq n=%d full=%d", n, n == (int)sizeof(wq));
	r = proc_name(getpid(), buf, sizeof(buf));
	emit("c243.proc.name pos=%d", r > 0);
	{
		char bigpath[PROC_PIDPATHINFO_MAXSIZE];

		memset(bigpath, 0, sizeof(bigpath));
		r = proc_pidpath(getpid(), bigpath, sizeof(bigpath));
		emit("c243.proc.pidpath pos=%d abs=%d", r > 0,
		    r > 0 && bigpath[0] == '/');
	}
	{
		pid_t kid = fork();

		if (kid == 0) {
			pause();
			_exit(0);
		}
		if (kid > 0) {
			memset(&bi, 0, sizeof(bi));
			errno = 0;
			n = proc_pidinfo(kid, PROC_PIDTBSDINFO, 0, &bi,
			    sizeof(bi));
			emit("c243.proc.child n=%d errno=%d pid_eq=%d ppid_eq=%d",
			    n, errno, n > 0 && bi.pbi_pid == kid,
			    n > 0 && bi.pbi_ppid == getpid());
			kill(kid, SIGKILL);
			waitpid(kid, NULL, 0);
		}
	}
	errno = 0;
	n = proc_pidinfo(getpid(), 0x7ff, 0, buf, sizeof(buf));
	emit("c243.proc.badflavor n=%d errno=%d", n, errno);
	errno = 0;
	memset(&vp, 0, sizeof(vp));
	n = proc_pidfdinfo(getpid(), 999, PROC_PIDFDVNODEPATHINFO, &vp,
	    sizeof(vp));
	emit("c243.proc.fd_bad n=%d errno=%d", n, errno);
	close(fd);
	close(pfd[0]);
	close(pfd[1]);
}

static void
case_c243_sig(void)
{
	struct sigaction sa, q;
	sigset_t ss, pend;
	stack_t st, cur, old;
	int r, got;

	case_dir("c243_sig");
	memset(&sa, 0, sizeof(sa));
	sigemptyset(&sa.sa_mask);
	sa.sa_handler = SIG_IGN;
	sa.sa_flags = SA_RESTART;
	sigaction(SIGUSR2, &sa, NULL);
	memset(&q, 0, sizeof(q));
	sigaction(SIGUSR2, NULL, &q);
	emit("c243.sig.ign handler=%d restart=%d", q.sa_handler == SIG_IGN,
	    (q.sa_flags & SA_RESTART) != 0);
	sa.sa_handler = SIG_DFL;
	sa.sa_flags = 0;
	sigaction(SIGUSR2, &sa, NULL);
	errno = 0;
	r = sigaction(SIGKILL, &sa, NULL);
	emit("c243.sig.kill_action r=%d errno=%d", r, errno);

	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR1);
	sigprocmask(SIG_BLOCK, &ss, NULL);
	raise(SIGUSR1);
	sigpending(&pend);
	emit("c243.sig.pending usr1=%d", sigismember(&pend, SIGUSR1) == 1);
	got = 0;
	r = sigwait(&ss, &got);
	emit("c243.sig.sigwait r=%d got_usr1=%d", r, got == SIGUSR1);
	sigprocmask(SIG_UNBLOCK, &ss, NULL);

	sigemptyset(&ss);
	sigaddset(&ss, SIGKILL);
	sigaddset(&ss, SIGSTOP);
	r = sigprocmask(SIG_BLOCK, &ss, NULL);
	sigprocmask(SIG_BLOCK, NULL, &pend);
	emit("c243.sig.block_unblockable r=%d kill=%d stop=%d", r,
	    sigismember(&pend, SIGKILL) == 1,
	    sigismember(&pend, SIGSTOP) == 1);

	memset(&sa, 0, sizeof(sa));
	sigemptyset(&sa.sa_mask);
	sa.sa_handler = c243_h_simple;
	sa.sa_flags = SA_RESETHAND;
	g_c243_sigflag = 0;
	sigaction(SIGUSR2, &sa, NULL);
	raise(SIGUSR2);
	memset(&q, 0, sizeof(q));
	sigaction(SIGUSR2, NULL, &q);
	emit("c243.sig.resethand fired=%d reset=%d",
	    g_c243_sigflag == SIGUSR2, q.sa_handler == SIG_DFL);

	memset(&sa, 0, sizeof(sa));
	sigemptyset(&sa.sa_mask);
	sa.sa_handler = c243_h_nodefer;
	sa.sa_flags = SA_NODEFER;
	g_c243_sigflag = 0;
	g_c243_sigblocked = -1;
	sigaction(SIGUSR2, &sa, NULL);
	raise(SIGUSR2);
	emit("c243.sig.nodefer fired=%d blocked=%d",
	    g_c243_sigflag == SIGUSR2, (int)g_c243_sigblocked);
	sa.sa_flags = 0;
	sigaction(SIGUSR2, &sa, NULL);
	g_c243_sigblocked = -1;
	raise(SIGUSR2);
	emit("c243.sig.defer blocked=%d", (int)g_c243_sigblocked);

	st.ss_sp = g_c243_altstack;
	st.ss_size = sizeof(g_c243_altstack);
	st.ss_flags = 0;
	memset(&old, 0, sizeof(old));
	r = sigaltstack(&st, &old);
	memset(&cur, 0, sizeof(cur));
	sigaltstack(NULL, &cur);
	emit("c243.sig.altstack set=%d enabled=%d old_disabled=%d", r,
	    (cur.ss_flags & SS_DISABLE) == 0,
	    (old.ss_flags & SS_DISABLE) != 0);
	memset(&st, 0, sizeof(st));
	st.ss_flags = SS_DISABLE;
	sigaltstack(&st, NULL);
	sigaltstack(NULL, &cur);
	emit("c243.sig.altstack_off disabled=%d",
	    (cur.ss_flags & SS_DISABLE) != 0);

	sigfillset(&ss);
	emit("c243.sig.fill kill=%d stop=%d usr1=%d",
	    sigismember(&ss, SIGKILL) == 1, sigismember(&ss, SIGSTOP) == 1,
	    sigismember(&ss, SIGUSR1) == 1);

	errno = 0;
	r = kill(0, 0);
	emit("c243.sig.kill0 r=%d errno=%d", r, errno);
	errno = 0;
	r = kill(-getpgrp(), 0);
	emit("c243.sig.killpgrp r=%d errno=%d", r, errno);

	{
		pid_t pid = fork();
		int st2 = 0;

		if (pid == 0) {
			raise(SIGSTOP);
			_exit(0);
		}
		if (pid > 0) {
			r = waitpid(pid, &st2, WUNTRACED);
			emit("c243.sig.wait_stop ok=%d stopped=%d sig=%d",
			    r == pid, WIFSTOPPED(st2),
			    WIFSTOPPED(st2) ? WSTOPSIG(st2) : -1);
			kill(pid, SIGCONT);
			waitpid(pid, &st2, 0);
			emit("c243.sig.wait_exit exited=%d code=%d",
			    WIFEXITED(st2),
			    WIFEXITED(st2) ? WEXITSTATUS(st2) : -1);
		}
	}

	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR1);
	pthread_sigmask(SIG_BLOCK, &ss, NULL);
	pthread_sigmask(SIG_BLOCK, NULL, &pend);
	emit("c243.sig.pthread usr1=%d", sigismember(&pend, SIGUSR1) == 1);
	pthread_sigmask(SIG_UNBLOCK, &ss, NULL);
}

static void
case_c243_sock(void)
{
	int sv[2], dv[2], fd, rfd, ls, cs, as, us, r, v, e;
	int one = 1;
	socklen_t sl;
	struct sockaddr_in sin, peer, local;
	struct msghdr mh;
	struct iovec iov;
	char cbuf[CMSG_SPACE(sizeof(int))];
	struct cmsghdr *cm;
	char buf[32];
	struct linger lg, lg2;
	struct stat sb;

	case_dir("c243_sock");
	r = socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	emit("c243.sock.pair r=%d", r);
	fd = open("sf", O_CREAT | O_RDWR, 0644);
	memset(&mh, 0, sizeof(mh));
	iov.iov_base = (void *)"x";
	iov.iov_len = 1;
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = cbuf;
	mh.msg_controllen = sizeof(cbuf);
	cm = CMSG_FIRSTHDR(&mh);
	cm->cmsg_level = SOL_SOCKET;
	cm->cmsg_type = SCM_RIGHTS;
	cm->cmsg_len = CMSG_LEN(sizeof(int));
	memcpy(CMSG_DATA(cm), &fd, sizeof(int));
	r = (int)sendmsg(sv[0], &mh, 0);
	memset(cbuf, 0, sizeof(cbuf));
	iov.iov_base = buf;
	iov.iov_len = sizeof(buf);
	memset(&mh, 0, sizeof(mh));
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = cbuf;
	mh.msg_controllen = sizeof(cbuf);
	r = (int)recvmsg(sv[1], &mh, 0);
	rfd = -1;
	cm = CMSG_FIRSTHDR(&mh);
	if (cm != NULL && cm->cmsg_level == SOL_SOCKET &&
	    cm->cmsg_type == SCM_RIGHTS)
		memcpy(&rfd, CMSG_DATA(cm), sizeof(int));
	memset(&sb, 0, sizeof(sb));
	emit("c243.sock.scm_rights r=%d got=%d stat=%d", r, rfd >= 0,
	    rfd >= 0 && fstat(rfd, &sb) == 0);
	if (rfd >= 0)
		close(rfd);
	close(fd);
	close(sv[0]);
	close(sv[1]);

	socketpair(AF_UNIX, SOCK_DGRAM, 0, dv);
	send(dv[0], "", 0, 0);
	r = (int)recv(dv[1], buf, sizeof(buf), 0);
	emit("c243.sock.dgram_zero recv=%d", r);
	close(dv[0]);
	close(dv[1]);

	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	signal(SIGPIPE, SIG_IGN);
	close(sv[1]);
	errno = 0;
	r = (int)send(sv[0], "x", 1, 0);
	e = errno;
	emit("c243.sock.epipe r=%d errno=%d", r, e);
	close(sv[0]);

	ls = socket(AF_INET, SOCK_STREAM, 0);
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sin.sin_port = 0;
	r = bind(ls, (struct sockaddr *)&sin, sizeof(sin));
	sl = sizeof(sin);
	getsockname(ls, (struct sockaddr *)&sin, &sl);
	listen(ls, 1);
	emit("c243.sock.tcp_listen bind=%d port_pos=%d", r,
	    ntohs(sin.sin_port) != 0);
	cs = socket(AF_INET, SOCK_STREAM, 0);
	r = connect(cs, (struct sockaddr *)&sin, sizeof(sin));
	sl = sizeof(peer);
	as = accept(ls, (struct sockaddr *)&peer, &sl);
	memset(&local, 0, sizeof(local));
	sl = sizeof(local);
	getsockname(cs, (struct sockaddr *)&local, &sl);
	emit("c243.sock.tcp_accept conn=%d acc=%d port_eq=%d addr_lo=%d", r,
	    as >= 0, ntohs(peer.sin_port) == ntohs(local.sin_port),
	    (ntohl(peer.sin_addr.s_addr) >> 24) == 127);
	sl = sizeof(v);
	v = 0;
	getsockopt(ls, SOL_SOCKET, SO_ACCEPTCONN, &v, &sl);
	emit("c243.sock.acceptconn v=%d", v);
	setsockopt(cs, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
	v = 0;
	sl = sizeof(v);
	getsockopt(cs, IPPROTO_TCP, TCP_NODELAY, &v, &sl);
	emit("c243.sock.nodelay v=%d", v);
	memset(&lg, 0, sizeof(lg));
	lg.l_onoff = 1;
	lg.l_linger = 3;
	memset(&lg2, 0, sizeof(lg2));
	sl = sizeof(lg2);
	r = setsockopt(cs, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
	getsockopt(cs, SOL_SOCKET, SO_LINGER, &lg2, &sl);
	emit("c243.sock.linger set=%d on=%d sec=%d", r, lg2.l_onoff,
	    lg2.l_linger);
	v = 1;
	setsockopt(cs, SOL_SOCKET, SO_RCVBUF, &v, sizeof(v));
	v = 0;
	sl = sizeof(v);
	getsockopt(cs, SOL_SOCKET, SO_RCVBUF, &v, &sl);
	emit("c243.sock.rcvbuf pos=%d", v > 0);
	sl = sizeof(v);
	errno = 0;
	r = getsockopt(cs, SOL_SOCKET, 0x7fff, &v, &sl);
	emit("c243.sock.badopt r=%d errno=%d", r, errno);

	fcntl(ls, F_SETFL, O_NONBLOCK);
	errno = 0;
	r = accept(ls, NULL, NULL);
	emit("c243.sock.accept_nb r=%d errno=%d", r, errno);

	write(cs, "abc", 3);
	r = (int)recv(as, buf, sizeof(buf), MSG_PEEK);
	v = (int)recv(as, buf, sizeof(buf), 0);
	emit("c243.sock.peek peek=%d full=%d", r, v);

	us = socket(AF_INET, SOCK_STREAM, 0);
	errno = 0;
	r = shutdown(us, SHUT_WR);
	emit("c243.sock.shutdown_unconn r=%d errno=%d", r, errno);
	close(us);
	lg.l_onoff = 0;
	lg.l_linger = 0;
	setsockopt(cs, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
	close(as);
	close(cs);
	close(ls);
}

/* ---- C246 groups: edges the earlier breadth probes left unpinned. ---- */

static void
case_c246_ps(void)
{
	struct rusage ru;
	struct rlimit rl, orig, now;
	struct tms t0, t1;
	struct timespec ts;
	pid_t kid, par;
	int st, r, p0, p1;
	int g1, s1, eq1, restore;
	clock_t tk0, tk1;
	volatile unsigned long spin;

	case_dir("c246_ps");
	memset(&ru, 0, sizeof(ru));
	r = getrusage(RUSAGE_SELF, &ru);
	emit("c246.ps.self r=%d maxrss_pos=%d utime_nonneg=%d stime_nonneg=%d",
	    r, ru.ru_maxrss > 0,
	    ru.ru_utime.tv_sec >= 0 && ru.ru_utime.tv_usec >= 0,
	    ru.ru_stime.tv_sec >= 0 && ru.ru_stime.tv_usec >= 0);

	par = getpid();
	kid = fork();
	if (kid == 0) {
		pid_t me = getpid();
		char *p = malloc(4 << 20);
		int sr = setpgid(0, 0);

		if (p != NULL) {
			memset(p, 1, 4 << 20);
		}
		emit("c246.ps.child ppid_eq=%d setpgid=%d pgrp_self=%d "
		    "sid_nonneg=%d", getppid() == par, sr, getpgrp() == me,
		    getsid(0) >= 0);
		_exit(7);
	}
	memset(&ru, 0, sizeof(ru));
	st = 0;
	r = (int)wait4(kid, &st, 0, &ru);
	emit("c246.ps.wait4 r_eq=%d exited7=%d maxrss_pos=%d utime_nonneg=%d",
	    r == kid, WIFEXITED(st) && WEXITSTATUS(st) == 7, ru.ru_maxrss > 0,
	    ru.ru_utime.tv_sec >= 0 && ru.ru_utime.tv_usec >= 0);

	kid = fork();
	if (kid == 0) {
		_exit(5);
	}
	{
		siginfo_t si;
		int code, stat5, r2, wst = 0;

		memset(&si, 0, sizeof(si));
		r = waitid(P_PID, (id_t)kid, &si, WEXITED | WNOWAIT);
		code = si.si_code;
		stat5 = si.si_status;
		r2 = (int)waitpid(kid, &wst, 0);
		emit("c246.ps.waitid_nowait r=%d code_exited=%d status5=%d "
		    "reap_eq=%d wstat5=%d", r, code == CLD_EXITED, stat5 == 5,
		    r2 == kid, WIFEXITED(wst) && WEXITSTATUS(wst) == 5);
	}
	st = 0;
	errno = 0;
	r = (int)waitpid(kid, &st, WNOHANG);
	emit("c246.ps.wait_echild r=%d errno=%d", r, errno);

	errno = 0;
	p0 = getpriority(PRIO_PROCESS, 0);
	emit("c246.ps.getprio range=%d errno=%d", p0 >= -20 && p0 <= 20,
	    errno);
	r = setpriority(PRIO_PROCESS, 0, 10);
	p1 = getpriority(PRIO_PROCESS, 0);
	emit("c246.ps.setprio10 r=%d got=%d", r, p1);

	memset(&orig, 0, sizeof(orig));
	g1 = getrlimit(RLIMIT_NOFILE, &orig);
	rl = orig;
	if (rl.rlim_cur > 64) {
		rl.rlim_cur = 64;
	}
	s1 = setrlimit(RLIMIT_NOFILE, &rl);
	memset(&now, 0, sizeof(now));
	(void)getrlimit(RLIMIT_NOFILE, &now);
	eq1 = now.rlim_cur == rl.rlim_cur;
	restore = setrlimit(RLIMIT_NOFILE, &orig);
	emit("c246.ps.rlim get=%d set=%d got_eq=%d restore=%d "
	    "soft_le_hard=%d", g1, s1, eq1, restore,
	    orig.rlim_cur <= orig.rlim_max);

	memset(&t0, 0, sizeof(t0));
	memset(&t1, 0, sizeof(t1));
	tk0 = times(&t0);
	for (spin = 0; spin < 20000000UL; spin++) {
	}
	tk1 = times(&t1);
	emit("c246.ps.times t0_pos=%d t1_ge=%d utime_nondec=%d "
	    "stime_nondec=%d", tk0 > 0, tk1 >= tk0,
	    t1.tms_utime >= t0.tms_utime, t1.tms_stime >= t0.tms_stime);

	memset(&ts, 0, sizeof(ts));
	r = clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
	emit("c246.ps.proc_cputime r=%d nonneg=%d", r,
	    ts.tv_sec >= 0 && ts.tv_nsec >= 0);
}

static void
case_c246_mm(void)
{
	mach_vm_address_t addr = 0, qaddr;
	mach_vm_size_t qsize;
	vm_region_basic_info_data_64_t bi;
	mach_port_t obj = MACH_PORT_NULL;
	mach_msg_type_number_t cnt;
	vm_size_t psz = 0;
	kern_return_t kr, kr2;
	int fd, r, kid, st;
	char *p, vec[8], first;

	case_dir("c246_mm");
	emit("c246.mm.page_size pow2=%d ge4k=%d",
	    (vm_page_size & (vm_page_size - 1)) == 0, vm_page_size >= 4096);
	r = host_page_size(mach_host_self(), &psz);
	emit("c246.mm.host_page r=%d eq=%d", r, psz == vm_page_size);

	kr = mach_vm_allocate(mach_task_self(), &addr, vm_page_size,
	    VM_FLAGS_ANYWHERE);
	emit("c246.mm.alloc kr=%d aligned=%d nz=%d", (int)kr,
	    addr % vm_page_size == 0, addr != 0);
	if (kr == KERN_SUCCESS) {
		qaddr = addr;
		qsize = 0;
		cnt = VM_REGION_BASIC_INFO_COUNT_64;
		memset(&bi, 0, sizeof(bi));
		kr2 = mach_vm_region(mach_task_self(), &qaddr, &qsize,
		    VM_REGION_BASIC_INFO_64, (vm_region_info_t)&bi, &cnt, &obj);
		emit("c246.mm.region kr=%d found=%d size_ge=%d rw=%d share_le1=%d",
		    (int)kr2, qaddr == addr, qsize >= vm_page_size,
		    (bi.protection & (VM_PROT_READ | VM_PROT_WRITE)) ==
		    (VM_PROT_READ | VM_PROT_WRITE), bi.shared <= 1);
		if (obj != MACH_PORT_NULL) {
			mach_port_deallocate(mach_task_self(), obj);
		}
		kr2 = mach_vm_protect(mach_task_self(), addr, vm_page_size,
		    FALSE, VM_PROT_READ);
		qaddr = addr;
		qsize = 0;
		cnt = VM_REGION_BASIC_INFO_COUNT_64;
		obj = MACH_PORT_NULL;
		memset(&bi, 0, sizeof(bi));
		kr = mach_vm_region(mach_task_self(), &qaddr, &qsize,
		    VM_REGION_BASIC_INFO_64, (vm_region_info_t)&bi, &cnt, &obj);
		emit("c246.mm.protect kr=%d rdonly=%d", (int)kr2,
		    (bi.protection & VM_PROT_WRITE) == 0);
		if (obj != MACH_PORT_NULL) {
			mach_port_deallocate(mach_task_self(), obj);
		}
		kr = mach_vm_deallocate(mach_task_self(), addr, vm_page_size);
		kr2 = mach_vm_deallocate(mach_task_self(), addr, vm_page_size);
		emit("c246.mm.dealloc first=%d second=%d", (int)kr, (int)kr2);
		kr = mach_vm_msync(mach_task_self(), addr, vm_page_size,
		    VM_SYNC_SYNCHRONOUS);
		emit("c246.mm.msync_gone kr=%d", (int)kr);
	}
	qaddr = 0;
	kr = mach_vm_map(mach_task_self(), &qaddr, 0, 0, VM_FLAGS_ANYWHERE,
	    MACH_PORT_NULL, 0, FALSE, VM_PROT_DEFAULT, VM_PROT_DEFAULT,
	    VM_INHERIT_NONE);
	emit("c246.mm.map0 kr=%d", (int)kr);

	write_file("mf", "hello", 0644);
	fd = open("mf", O_RDONLY);
	p = mmap(NULL, vm_page_size, PROT_READ, MAP_SHARED, fd, 0);
	errno = 0;
	r = p == MAP_FAILED ? -99 :
	    mprotect(p, vm_page_size, PROT_READ | PROT_WRITE);
	emit("c246.mm.prot_shared_ro r=%d errno=%d", r, errno);
	if (p != MAP_FAILED) {
		munmap(p, vm_page_size);
	}
	close(fd);

	fd = open("mf", O_RDWR);
	p = mmap(NULL, vm_page_size, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
	memset(vec, 0, sizeof(vec));
	if (p != MAP_FAILED) {
		first = p[0];
		r = mincore(p, vm_page_size, vec);
		emit("c246.mm.mincore_file r=%d res=%d byte_h=%d", r,
		    (vec[0] & 1) != 0, first == 'h');
		munmap(p, vm_page_size);
	}
	close(fd);

	p = mmap(NULL, vm_page_size, PROT_READ | PROT_WRITE,
	    MAP_SHARED | MAP_ANON, -1, 0);
	{
		int seen = -1;

		if (p != MAP_FAILED) {
			p[0] = 'A';
			kid = fork();
			if (kid == 0) {
				p[0] = 'Z';
				_exit(0);
			}
			waitpid(kid, &st, 0);
			seen = p[0] == 'Z';
			munmap(p, vm_page_size);
		}
		emit("c246.mm.anon_shared map=%d child_seen=%d",
		    p != MAP_FAILED, seen);
	}

	p = mmap(NULL, vm_page_size, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANON, -1, 0);
	r = p == MAP_FAILED ? -99 : mlock(p, vm_page_size);
	emit("c246.mm.mlock r=%d munlock=%d", r,
	    p == MAP_FAILED ? -99 : munlock(p, vm_page_size));
	if (p != MAP_FAILED) {
		munmap(p, vm_page_size);
	}
}

static void
case_c246_ipc(void)
{
	mach_port_t p = MACH_PORT_NULL, set, p2, th1, th2;
	mach_port_urefs_t refs, refs0;
	mach_msg_header_t hdr, rhdr;
	mach_msg_return_t mr, mr2;
	mach_port_limits_t lim;
	kern_return_t kr, kr2;
	char small[64], big[4096];
	char *data;

	case_dir("c246_ipc");
	memset(&hdr, 0, sizeof(hdr));
	hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	hdr.msgh_size = sizeof(hdr);
	hdr.msgh_remote_port = MACH_PORT_NULL;
	hdr.msgh_local_port = MACH_PORT_NULL;
	hdr.msgh_id = 1;
	mr = mach_msg(&hdr, MACH_SEND_MSG, sizeof(hdr), 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	emit("c246.ipc.send_null mr=%d invalid_dest=%d", (int)mr,
	    mr == MACH_SEND_INVALID_DEST);

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
	mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);
	{
		struct {
			mach_msg_header_t h;
			mach_msg_trailer_t t;
		} rb;

		memset(&rb, 0, sizeof(rb));
		rb.h.msgh_local_port = p;
		rb.h.msgh_size = sizeof(rb);
		mr = mach_msg(&rb.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
		    sizeof(rb), p, 0, MACH_PORT_NULL);
	}
	emit("c246.ipc.recv_timeout alloc=%d mr=%d timed_out=%d", (int)kr,
	    (int)mr, mr == MACH_RCV_TIMED_OUT);

	lim.mpl_qlimit = 1;
	kr = mach_port_set_attributes(mach_task_self(), p,
	    MACH_PORT_LIMITS_INFO, (mach_port_info_t)&lim,
	    MACH_PORT_LIMITS_INFO_COUNT);
	memset(&hdr, 0, sizeof(hdr));
	hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
	hdr.msgh_size = sizeof(hdr);
	hdr.msgh_remote_port = p;
	hdr.msgh_id = 10;
	mr = mach_msg(&hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(hdr), 0,
	    MACH_PORT_NULL, 0, MACH_PORT_NULL);
	hdr.msgh_id = 11;
	mr2 = mach_msg(&hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(hdr), 0,
	    MACH_PORT_NULL, 0, MACH_PORT_NULL);
	emit("c246.ipc.send_full set=%d first=%d second_timeout=%d", (int)kr,
	    (int)mr, mr2 == MACH_SEND_TIMED_OUT);
	{
		struct {
			mach_msg_header_t h;
			mach_msg_trailer_t t;
		} rb;

		memset(&rb, 0, sizeof(rb));
		rb.h.msgh_local_port = p;
		rb.h.msgh_size = sizeof(rb);
		mr = mach_msg(&rb.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
		    sizeof(rb), p, 0, MACH_PORT_NULL);
		rb.h.msgh_size = sizeof(rb);
		mr2 = mach_msg(&rb.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
		    sizeof(rb), p, 0, MACH_PORT_NULL);
	}
	emit("c246.ipc.drain first=%d second=%d", (int)mr, (int)mr2);

	memset(big, 0, sizeof(big));
	((mach_msg_header_t *)big)->msgh_bits =
	    MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
	((mach_msg_header_t *)big)->msgh_size = 512;
	((mach_msg_header_t *)big)->msgh_remote_port = p;
	((mach_msg_header_t *)big)->msgh_id = 77;
	mr = mach_msg((mach_msg_header_t *)big, MACH_SEND_MSG, 512, 0,
	    MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	memset(small, 0, sizeof(small));
	((mach_msg_header_t *)small)->msgh_local_port = p;
	((mach_msg_header_t *)small)->msgh_size = sizeof(small);
	mr2 = mach_msg((mach_msg_header_t *)small,
	    MACH_RCV_MSG | MACH_RCV_LARGE, 0, sizeof(small), p, 0,
	    MACH_PORT_NULL);
	emit("c246.ipc.recv_large send=%d mr=%d too_large=%d size512=%d",
	    (int)mr, (int)mr2, mr2 == MACH_RCV_TOO_LARGE,
	    ((mach_msg_header_t *)small)->msgh_size == 512);
	memset(big, 0, sizeof(big));
	((mach_msg_header_t *)big)->msgh_local_port = p;
	((mach_msg_header_t *)big)->msgh_size = sizeof(big);
	mr = mach_msg((mach_msg_header_t *)big, MACH_RCV_MSG, 0, sizeof(big),
	    p, 0, MACH_PORT_NULL);
	emit("c246.ipc.recv_retry mr=%d id77=%d", (int)mr,
	    ((mach_msg_header_t *)big)->msgh_id == 77);

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &set);
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p2);
	mach_port_insert_right(mach_task_self(), p2, p2,
	    MACH_MSG_TYPE_MAKE_SEND);
	kr = mach_port_move_member(mach_task_self(), p, set);
	kr2 = mach_port_move_member(mach_task_self(), p2, set);
	memset(&hdr, 0, sizeof(hdr));
	hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
	hdr.msgh_size = sizeof(hdr);
	hdr.msgh_remote_port = p2;
	hdr.msgh_id = 22;
	mr = mach_msg(&hdr, MACH_SEND_MSG, sizeof(hdr), 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	{
		struct {
			mach_msg_header_t h;
			mach_msg_trailer_t t;
		} rb;

		memset(&rb, 0, sizeof(rb));
		rb.h.msgh_local_port = set;
		rb.h.msgh_size = sizeof(rb);
		mr2 = mach_msg(&rb.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
		    sizeof(rb), set, 1000, MACH_PORT_NULL);
		emit("c246.ipc.portset move=%d move2=%d send=%d recv=%d "
		    "id22=%d local_set=%d local_p2=%d", (int)kr, (int)kr2,
		    (int)mr, (int)mr2, rb.h.msgh_id == 22,
		    rb.h.msgh_local_port == set, rb.h.msgh_local_port == p2);
	}

	(void)mach_port_move_member(mach_task_self(), p2, MACH_PORT_NULL);
	data = malloc(8192);
	if (data != NULL) {
		struct {
			mach_msg_header_t hdr;
			mach_msg_body_t body;
			mach_msg_ool_descriptor_t ool;
		} snd;
		struct {
			mach_msg_header_t hdr;
			mach_msg_body_t body;
			mach_msg_ool_descriptor_t ool;
			mach_msg_trailer_t tr;
		} rcv;

		memset(data, 0x5a, 8192);
		memset(&snd, 0, sizeof(snd));
		snd.hdr.msgh_bits =
		    MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0) |
		    MACH_MSGH_BITS_COMPLEX;
		snd.hdr.msgh_size = sizeof(snd);
		snd.hdr.msgh_remote_port = p2;
		snd.hdr.msgh_id = 33;
		snd.body.msgh_descriptor_count = 1;
		snd.ool.address = data;
		snd.ool.size = 8192;
		snd.ool.deallocate = FALSE;
		snd.ool.copy = MACH_MSG_VIRTUAL_COPY;
		snd.ool.type = MACH_MSG_OOL_DESCRIPTOR;
		mr = mach_msg(&snd.hdr, MACH_SEND_MSG, sizeof(snd), 0,
		    MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
		memset(&rcv, 0, sizeof(rcv));
		rcv.hdr.msgh_local_port = p2;
		rcv.hdr.msgh_size = sizeof(rcv);
		mr2 = mach_msg(&rcv.hdr, MACH_RCV_MSG, 0, sizeof(rcv), p2, 0,
		    MACH_PORT_NULL);
		emit("c246.ipc.ool send=%d recv=%d size_eq=%d data_eq=%d",
		    (int)mr, (int)mr2, rcv.ool.size == 8192,
		    mr2 == MACH_MSG_SUCCESS &&
		    memcmp(rcv.ool.address, data, 8192) == 0);
		if (mr2 == MACH_MSG_SUCCESS) {
			mach_vm_deallocate(mach_task_self(),
			    (mach_vm_address_t)rcv.ool.address, 8192);
		}
		free(data);
	}

	th1 = mach_thread_self();
	th2 = mach_thread_self();
	refs = 0;
	kr = mach_port_get_refs(mach_task_self(), th1, MACH_PORT_RIGHT_SEND,
	    &refs);
	emit("c246.ipc.thread_self same=%d refs_ge2=%d kr=%d", th1 == th2,
	    refs >= 2, (int)kr);
	mach_port_deallocate(mach_task_self(), th1);
	mach_port_deallocate(mach_task_self(), th2);

	refs0 = 0;
	mach_port_get_refs(mach_task_self(), p2, MACH_PORT_RIGHT_SEND, &refs0);
	kr = mach_port_insert_right(mach_task_self(), p2, p2,
	    MACH_MSG_TYPE_MAKE_SEND);
	refs = 0;
	kr2 = mach_port_get_refs(mach_task_self(), p2, MACH_PORT_RIGHT_SEND,
	    &refs);
	emit("c246.ipc.insert_send ins=%d refs0=%d get=%d refs=%d",
	    (int)kr, (int)refs0, (int)kr2, (int)refs);
}

static void
case_c246_aio(void)
{
	struct aiocb cb;
	struct aiocb *list[1];
	const struct aiocb *clist[1];
	struct timespec ts;
	int fd, pp[2], r;
	char buf[16];

	case_dir("c246_aio");
	fd = open("f", O_CREAT | O_RDWR, 0644);
	write(fd, "abcdef", 6);
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = buf;
	cb.aio_nbytes = 4;
	errno = 0;
	r = aio_error(&cb);
	{
		int e = errno;
		ssize_t rr;

		errno = 0;
		rr = aio_return(&cb);
		emit("c246.aio.unsubmitted err=%d errno=%d ret=%lld "
		    "ret_errno=%d", r, e, (long long)rr, errno);
	}

	pipe(pp);
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = pp[0];
	cb.aio_buf = buf;
	cb.aio_nbytes = 4;
	errno = 0;
	r = aio_read(&cb);
	emit("c246.aio.pipe_read submit=%d errno=%d", r, errno);
	if (r == 0) {
		c218_aio_wait1(&cb);
		emit("c246.aio.pipe_read_err err=%d ret=%lld", aio_error(&cb),
		    (long long)aio_return(&cb));
	}

	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = pp[1];
	cb.aio_buf = "pqr";
	cb.aio_nbytes = 3;
	r = aio_write(&cb);
	if (r == 0) {
		char rb[4];
		ssize_t ret;

		c218_aio_wait1(&cb);
		ret = aio_return(&cb);
		memset(rb, 0, sizeof(rb));
		if (ret == 3) {
			(void)read(pp[0], rb, 3);
		}
		emit("c246.aio.pipe_write ret=%lld data=%d", (long long)ret,
		    memcmp(rb, "pqr", 3) == 0);
	} else {
		emit("c246.aio.pipe_write submit=%d errno=%d", r, errno);
	}
	close(pp[0]);
	close(pp[1]);

	fd = open("f", O_RDONLY);
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = "zz";
	cb.aio_nbytes = 2;
	errno = 0;
	r = aio_write(&cb);
	if (r == 0) {
		c218_aio_wait1(&cb);
		emit("c246.aio.write_rdonly err=%d ret=%lld", aio_error(&cb),
		    (long long)aio_return(&cb));
	} else {
		emit("c246.aio.write_rdonly submit=%d errno=%d", r, errno);
	}
	close(fd);

	fd = open(".", O_RDONLY);
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = buf;
	cb.aio_nbytes = 4;
	errno = 0;
	r = aio_read(&cb);
	if (r == 0) {
		c218_aio_wait1(&cb);
		emit("c246.aio.read_dir err=%d ret=%lld", aio_error(&cb),
		    (long long)aio_return(&cb));
	} else {
		emit("c246.aio.read_dir submit=%d errno=%d", r, errno);
	}
	close(fd);

	fd = open("f", O_RDWR);
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = buf;
	cb.aio_nbytes = 3;
	r = aio_read(&cb);
	c218_aio_wait1(&cb);
	(void)aio_return(&cb);
	errno = 0;
	r = aio_cancel(fd, NULL);
	emit("c246.aio.cancel_none r=%d alldone=%d errno=%d", r,
	    r == AIO_ALLDONE, errno);
	errno = 0;
	r = aio_cancel(fd, &cb);
	emit("c246.aio.cancel_done r=%d errno=%d", r, errno);

	memset(&ts, 0, sizeof(ts));
	ts.tv_nsec = 100000000;
	errno = 0;
	r = aio_suspend(NULL, 0, &ts);
	emit("c246.aio.suspend_null r=%d errno=%d", r, errno);

	clist[0] = &cb;
	errno = 0;
	r = aio_suspend(clist, 1, NULL);
	emit("c246.aio.suspend_done r=%d errno=%d", r, errno);

	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = buf;
	cb.aio_nbytes = 1;
	cb.aio_lio_opcode = 99;
	list[0] = &cb;
	errno = 0;
	r = lio_listio(LIO_WAIT, list, 1, NULL);
	emit("c246.aio.lio_badop r=%d errno=%d", r, errno);

	close(fd);
}

static void
case_c246_ptrace(void)
{
	pid_t kid;
	int r, st;

	case_dir("c246_ptrace");
	kid = fork();
	if (kid == 0) {
		pause();
		_exit(0);
	}
	errno = 0;
	r = ptrace(PT_READ_I, kid, (caddr_t)0, 0);
	emit("c246.ptrace.read_i_unattached r=%d errno=%d", r, errno);
	errno = 0;
	r = ptrace(PT_WRITE_D, kid, (caddr_t)0, 0);
	emit("c246.ptrace.write_d_unattached r=%d errno=%d", r, errno);
	errno = 0;
	r = ptrace(PT_READ_D, kid, (caddr_t)0, 0);
	emit("c246.ptrace.read_d_unattached r=%d errno=%d", r, errno);
	errno = 0;
	r = ptrace(PT_CONTINUE, kid, (caddr_t)1, 0);
	emit("c246.ptrace.cont_unattached r=%d errno=%d", r, errno);
	errno = 0;
	r = ptrace(PT_STEP, kid, (caddr_t)1, 0);
	emit("c246.ptrace.step_unattached r=%d errno=%d", r, errno);
	errno = 0;
	r = ptrace(PT_THUPDATE, kid, (caddr_t)0, 0);
	emit("c246.ptrace.thupdate_unattached r=%d errno=%d", r, errno);
	errno = 0;
	r = ptrace(PT_ATTACHEXC, kid, NULL, 0);
	emit("c246.ptrace.attachexc_child r=%d errno=%d", r, errno);
	kill(kid, SIGKILL);
	waitpid(kid, &st, 0);

	kid = fork();
	if (kid == 0) {
		pause();
		_exit(0);
	}
	errno = 0;
	r = ptrace(PT_KILL, kid, NULL, 0);
	emit("c246.ptrace.kill_unattached r=%d errno=%d", r, errno);
	kill(kid, SIGKILL);
	waitpid(kid, &st, 0);

	errno = 0;
	r = ptrace(PT_TRACE_ME, 0, NULL, 0);
	emit("c246.ptrace.traceme_self r=%d errno=%d", r, errno);
}

static void
case_c246_proc(void)
{
	struct proc_taskallinfo ta;
	struct proc_regioninfo ri;
	struct proc_regionwithpathinfo rp;
	struct vnode_fdinfo vi;
	struct socket_fdinfo si;
	struct rusage_info_v0 ru0;
	struct rusage_info_v4 ru4;
	struct proc_bsdinfo bi;
	vm_address_t addr;
	char buf[64], tiny[2], *base;
	int n, fd, sv[2], r;

	case_dir("c246_proc");
	memset(&ta, 0, sizeof(ta));
	n = proc_pidinfo(getpid(), PROC_PIDTASKALLINFO, 0, &ta, sizeof(ta));
	emit("c246.proc.taskall full=%d pid_eq=%d thr_pos=%d virt_ge_res=%d",
	    n == (int)sizeof(ta), n > 0 && ta.pbsd.pbi_pid == getpid(),
	    n > 0 && ta.ptinfo.pti_threadnum >= 1,
	    n > 0 && ta.ptinfo.pti_virtual_size >= ta.ptinfo.pti_resident_size);

	addr = (vm_address_t)malloc(4 * vm_page_size);
	if (addr != 0) {
		memset((void *)addr, 1, 4 * vm_page_size);
		memset(&ri, 0, sizeof(ri));
		n = proc_pidinfo(getpid(), PROC_PIDREGIONINFO, addr, &ri,
		    sizeof(ri));
		emit("c246.proc.region full=%d in_range=%d rw=%d share_le8=%d",
		    n == (int)sizeof(ri),
		    addr >= ri.pri_address &&
		    addr < ri.pri_address + ri.pri_size,
		    (ri.pri_protection & 3) == 3, ri.pri_share_mode <= SM_LARGE_PAGE);
		free((void *)addr);
	}

	write_file("rf", "abc", 0644);
	fd = open("rf", O_RDONLY);
	{
		char *m = mmap(NULL, vm_page_size, PROT_READ, MAP_PRIVATE, fd, 0);

		memset(&rp, 0, sizeof(rp));
		n = m == MAP_FAILED ? -1 : proc_pidinfo(getpid(),
		    PROC_PIDREGIONPATHINFO, (uint64_t)(uintptr_t)m, &rp,
		    sizeof(rp));
		base = strrchr(rp.prp_vip.vip_path, '/');
		emit("c246.proc.regionpath full=%d base_rf=%d in_range=%d "
		    "off0=%d", n == (int)sizeof(rp),
		    base != NULL && strcmp(base + 1, "rf") == 0,
		    m != MAP_FAILED &&
		    (uintptr_t)m >= rp.prp_prinfo.pri_address &&
		    (uintptr_t)m < rp.prp_prinfo.pri_address +
		    rp.prp_prinfo.pri_size, rp.prp_prinfo.pri_offset == 0);
		if (m != MAP_FAILED) {
			munmap(m, vm_page_size);
		}
	}
	memset(&vi, 0, sizeof(vi));
	n = proc_pidfdinfo(getpid(), fd, PROC_PIDFDVNODEINFO, &vi, sizeof(vi));
	emit("c246.proc.fdvnode full=%d vnode=%d rdonly=%d",
	    n == (int)sizeof(vi), vi.pfi.fi_type == PROX_FDTYPE_VNODE,
	    (vi.pfi.fi_openflags & O_ACCMODE) == O_RDONLY);
	close(fd);

	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	memset(&si, 0, sizeof(si));
	n = proc_pidfdinfo(getpid(), sv[0], PROC_PIDFDSOCKETINFO, &si,
	    sizeof(si));
	emit("c246.proc.fdsock full=%d stream=%d unix=%d", n == (int)sizeof(si),
	    si.psi.soi_type == SOCK_STREAM, si.psi.soi_family == AF_UNIX);
	close(sv[0]);
	close(sv[1]);

	memset(&ru0, 0, sizeof(ru0));
	r = proc_pid_rusage(getpid(), RUSAGE_INFO_V0, (rusage_info_t *)&ru0);
	emit("c246.proc.rusage0 kr=%d footprint_pos=%d start_pos=%d", r,
	    ru0.ri_phys_footprint > 0, ru0.ri_proc_start_abstime > 0);
	memset(&ru4, 0, sizeof(ru4));
	r = proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&ru4);
	emit("c246.proc.rusage4 kr=%d footprint_pos=%d lifetime_pos=%d", r,
	    ru4.ri_phys_footprint > 0, ru4.ri_lifetime_max_phys_footprint > 0);

	errno = 0;
	r = proc_pid_rusage(999999, RUSAGE_INFO_V0, (rusage_info_t *)&ru0);
	emit("c246.proc.rusage_bad kr=%d errno=%d", r, errno);

	errno = 0;
	n = proc_pidinfo(999999, PROC_PIDTBSDINFO, 0, &bi, sizeof(bi));
	emit("c246.proc.badpid n=%d errno=%d", n, errno);

	errno = 0;
	r = proc_name(getpid(), buf, 0);
	emit("c246.proc.name0 r=%d errno=%d", r, errno);
	memset(tiny, 0, sizeof(tiny));
	errno = 0;
	r = proc_pidpath(getpid(), tiny, sizeof(tiny));
	emit("c246.proc.pidpath_tiny r=%d errno=%d buf0=%d", r, errno,
	    tiny[0] != '\0');
}

static void
c251_alrm(int sig)
{
	(void)sig;
}

static volatile int c251_park_done;

static void *
c251_park(void *arg)
{
	(void)arg;
	while (!c251_park_done) {
		usleep(1000);
	}
	return NULL;
}

static int
c251_spawn_out(const char *exe, char *const argv[], posix_spawnattr_t *atp,
    char *out, size_t outsz)
{
	posix_spawn_file_actions_t fa;
	pid_t pid;
	int pfd[2], st, r;
	ssize_t n;

	out[0] = '\0';
	if (pipe(pfd) != 0) {
		return -1;
	}
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, pfd[1], 1);
	posix_spawn_file_actions_addclose(&fa, pfd[0]);
	r = posix_spawn(&pid, exe, &fa, atp, argv, environ);
	posix_spawn_file_actions_destroy(&fa);
	close(pfd[1]);
	if (r == 0) {
		waitpid(pid, &st, 0);
	}
	n = read(pfd[0], out, outsz - 1);
	close(pfd[0]);
	out[n > 0 ? n : 0] = '\0';
	return r;
}

static void
case_c251_msg(void)
{
	mach_port_t p = MACH_PORT_NULL, p2 = MACH_PORT_NULL;
	mach_port_urefs_t refs1 = 0;
	mach_port_type_t type = 0, type2 = 0;
	mach_msg_header_t hdr, *rh;
	mach_msg_return_t mr, mr2;
	mach_port_status_t st;
	mach_msg_type_number_t cnt;
	struct sigaction sa, osa;
	struct itimerval it, oit;
	kern_return_t kr, kr2, kr3;
	char rbuf[256];

	case_dir("c251_msg");
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
	mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);

	memset(&hdr, 0, sizeof(hdr));
	hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
	hdr.msgh_size = sizeof(hdr);
	hdr.msgh_remote_port = p;
	hdr.msgh_id = 101;
	memset(rbuf, 0, sizeof(rbuf));
	mr = mach_msg_overwrite(&hdr, MACH_SEND_MSG | MACH_RCV_MSG,
	    sizeof(hdr), sizeof(rbuf), p, MACH_MSG_TIMEOUT_NONE,
	    MACH_PORT_NULL, (mach_msg_header_t *)rbuf, 0);
	rh = (mach_msg_header_t *)rbuf;
	emit("c251.msg.overwrite_sendrecv mr=%d id101=%d local_eq=%d",
	    (int)mr, mr == MACH_MSG_SUCCESS && rh->msgh_id == 101,
	    rh->msgh_local_port == p);

	cnt = MACH_PORT_RECEIVE_STATUS_COUNT;
	memset(&st, 0, sizeof(st));
	kr = mach_port_get_attributes(mach_task_self(), p,
	    MACH_PORT_RECEIVE_STATUS, (mach_port_info_t)&st, &cnt);
	emit("c251.msg.recv_status kr=%d msgcount=%d qlimit_pos=%d count=%d",
	    (int)kr, st.mps_msgcount, st.mps_qlimit > 0, (int)cnt);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c251_alrm;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	sigaction(SIGALRM, &sa, &osa);
	memset(&it, 0, sizeof(it));
	it.it_value.tv_usec = 50000;
	setitimer(ITIMER_REAL, &it, &oit);
	memset(rbuf, 0, sizeof(rbuf));
	((mach_msg_header_t *)rbuf)->msgh_local_port = p;
	((mach_msg_header_t *)rbuf)->msgh_size = sizeof(rbuf);
	mr = mach_msg((mach_msg_header_t *)rbuf,
	    MACH_RCV_MSG | MACH_RCV_INTERRUPT, 0, sizeof(rbuf), p,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	setitimer(ITIMER_REAL, &oit, NULL);
	sigaction(SIGALRM, &osa, NULL);
	emit("c251.msg.rcv_interrupt mr=%d interrupted=%d", (int)mr,
	    mr == MACH_RCV_INTERRUPTED);

	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &p2);
	memset(&hdr, 0, sizeof(hdr));
	hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND,
	    MACH_MSG_TYPE_MAKE_SEND_ONCE);
	hdr.msgh_size = sizeof(hdr);
	hdr.msgh_remote_port = p;
	hdr.msgh_local_port = p2;
	hdr.msgh_id = 102;
	mr = mach_msg(&hdr, MACH_SEND_MSG, sizeof(hdr), 0, MACH_PORT_NULL,
	    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
	kr2 = mach_port_get_refs(mach_task_self(), p2,
	    MACH_PORT_RIGHT_SEND_ONCE, &refs1);
	memset(rbuf, 0, sizeof(rbuf));
	((mach_msg_header_t *)rbuf)->msgh_local_port = p;
	((mach_msg_header_t *)rbuf)->msgh_size = sizeof(rbuf);
	mr2 = mach_msg((mach_msg_header_t *)rbuf,
	    MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), p, 1000,
	    MACH_PORT_NULL);
	rh = (mach_msg_header_t *)rbuf;
	kr3 = mach_port_type(mach_task_self(), rh->msgh_local_port, &type);
	mach_msg_destroy(rh);
	mach_port_type(mach_task_self(), rh->msgh_local_port, &type2);
	emit("c251.msg.sonce alloc=%d send=%d refs_kr=%d refs1=%d recv=%d "
	    "id102=%d right_so=%d type_kr=%d dead=%d", (int)kr, (int)mr,
	    (int)kr2, (int)refs1, (int)mr2,
	    mr2 == MACH_MSG_SUCCESS && rh->msgh_id == 102,
	    (type & MACH_PORT_TYPE_SEND_ONCE) != 0, (int)kr3,
	    (type2 & MACH_PORT_TYPE_SEND_ONCE) == 0);

	{
		struct {
			mach_msg_header_t hdr;
			mach_msg_body_t body;
			mach_msg_port_descriptor_t port;
		} snd;
		struct {
			mach_msg_header_t hdr;
			mach_msg_body_t body;
			mach_msg_port_descriptor_t port;
			mach_msg_trailer_t tr;
		} rcv;
		mach_port_t p3 = MACH_PORT_NULL;
		mach_port_type_t ta = 0, tg = 0;

		mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
		    &p3);
		memset(&snd, 0, sizeof(snd));
		snd.hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0) |
		    MACH_MSGH_BITS_COMPLEX;
		snd.hdr.msgh_size = sizeof(snd);
		snd.hdr.msgh_remote_port = p;
		snd.hdr.msgh_id = 103;
		snd.body.msgh_descriptor_count = 1;
		snd.port.name = p3;
		snd.port.disposition = MACH_MSG_TYPE_MOVE_RECEIVE;
		snd.port.type = MACH_MSG_PORT_DESCRIPTOR;
		mr = mach_msg(&snd.hdr, MACH_SEND_MSG, sizeof(snd), 0,
		    MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
		mach_port_type(mach_task_self(), p3, &ta);
		memset(&rcv, 0, sizeof(rcv));
		rcv.hdr.msgh_local_port = p;
		rcv.hdr.msgh_size = sizeof(rcv);
		mr2 = mach_msg(&rcv.hdr, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
		    sizeof(rcv), p, 1000, MACH_PORT_NULL);
		mach_port_type(mach_task_self(), rcv.port.name, &tg);
		emit("c251.msg.move_recv send=%d after_has_recv=%d recv=%d "
		    "got_recv=%d", (int)mr,
		    (ta & MACH_PORT_TYPE_RECEIVE) != 0, (int)mr2,
		    (tg & MACH_PORT_TYPE_RECEIVE) != 0);
		if (mr2 == MACH_MSG_SUCCESS) {
			mach_port_destroy(mach_task_self(), rcv.port.name);
		}
	}

	{
		mach_port_t p4 = MACH_PORT_NULL;
		mach_port_type_t t4 = 0;
		kern_return_t dkr;

		mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
		    &p4);
		mach_port_insert_right(mach_task_self(), p4, p4,
		    MACH_MSG_TYPE_MAKE_SEND);
		memset(&hdr, 0, sizeof(hdr));
		hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
		hdr.msgh_size = sizeof(hdr);
		hdr.msgh_remote_port = p4;
		hdr.msgh_id = 104;
		mr = mach_msg(&hdr, MACH_SEND_MSG, sizeof(hdr), 0,
		    MACH_PORT_NULL, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
		mach_port_destroy(mach_task_self(), p4);
		dkr = mach_port_type(mach_task_self(), p4, &t4);
		emit("c251.msg.destroy_queued send=%d type_kr=%d type=%d",
		    (int)mr, (int)dkr, (int)t4);
	}
}

static void
case_c251_port(void)
{
	mach_port_t p = MACH_PORT_NULL, q = MACH_PORT_NULL;
	mach_port_t set = MACH_PORT_NULL, name = MACH_PORT_NULL;
	mach_port_t r = MACH_PORT_NULL, *members = NULL;
	mach_port_urefs_t refs0 = 0, refs1 = 0;
	mach_port_type_t type = 0;
	mach_msg_type_number_t nmem = 0;
	mach_msg_type_name_t tn = 0;
	mach_port_context_t guard = 0x1234;
	kern_return_t kr, kr2, kr3, kr4;

	case_dir("c251_port");
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
	mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);
	mach_port_get_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND, &refs0);
	kr = mach_port_mod_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND, 1);
	mach_port_get_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND, &refs1);
	kr2 = mach_port_mod_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND, -3);
	kr3 = mach_port_mod_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND, -1);
	emit("c251.port.modrefs refs0=%d inc=%d refs1=%d dec_gt=%d dec1=%d",
	    (int)refs0, (int)kr, (int)refs1, (int)kr2, (int)kr3);

	kr = mach_port_extract_right(mach_task_self(), p,
	    MACH_MSG_TYPE_MOVE_SEND, &name, &tn);
	mach_port_get_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND, &refs0);
	emit("c251.port.extract_move kr=%d tn=%d name_pos=%d refs_left=%d",
	    (int)kr, (int)tn, name != MACH_PORT_NULL, (int)refs0);
	mach_port_deallocate(mach_task_self(), name);

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &q);
	mach_port_insert_right(mach_task_self(), q, q, MACH_MSG_TYPE_MAKE_SEND);
	mach_port_destroy(mach_task_self(), q);
	mach_port_type(mach_task_self(), q, &type);
	kr = mach_port_rename(mach_task_self(), p, q);
	emit("c251.port.rename_busy dead=%d kr=%d",
	    (type & MACH_PORT_TYPE_DEAD_NAME) != 0, (int)kr);

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &r);
	mach_port_deallocate(mach_task_self(), r);
	kr = mach_port_rename(mach_task_self(), p, r);
	mach_port_type(mach_task_self(), r, &type);
	emit("c251.port.rename_free kr=%d recv=%d", (int)kr,
	    (type & MACH_PORT_TYPE_RECEIVE) != 0);
	p = r;

	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_PORT_SET, &set);
	kr = mach_port_move_member(mach_task_self(), p, set);
	kr2 = mach_port_get_set_status(mach_task_self(), set, &members, &nmem);
	emit("c251.port.portset move=%d status=%d nmem=%d member_eq=%d",
	    (int)kr, (int)kr2, (int)nmem,
	    nmem == 1 && members != NULL && members[0] == p);
	if (members != NULL) {
		mach_vm_deallocate(mach_task_self(),
		    (mach_vm_address_t)members,
		    nmem * sizeof(mach_port_name_t));
	}
	members = NULL;
	nmem = 0;
	kr3 = mach_port_extract_member(mach_task_self(), p, set);
	kr2 = mach_port_get_set_status(mach_task_self(), set, &members, &nmem);
	kr = mach_port_move_member(mach_task_self(), p, set);
	kr4 = mach_port_move_member(mach_task_self(), p, MACH_PORT_NULL);
	emit("c251.port.portset2 extract=%d status=%d nmem=%d re_move=%d "
	    "remove=%d", (int)kr3, (int)kr2, (int)nmem, (int)kr, (int)kr4);
	if (members != NULL) {
		mach_vm_deallocate(mach_task_self(),
		    (mach_vm_address_t)members,
		    nmem * sizeof(mach_port_name_t));
	}
	members = NULL;
	nmem = 0;
	kr = mach_port_get_set_status(mach_task_self(), p, &members, &nmem);
	emit("c251.port.setstatus_nonset kr=%d", (int)kr);

	{
		mach_port_t gp = MACH_PORT_NULL, dp = MACH_PORT_NULL;

		mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
		    &gp);
		kr = mach_port_guard(mach_task_self(), gp, guard, 0);
		kr2 = mach_port_guard(mach_task_self(), gp, guard, 0);
		kr3 = mach_port_unguard(mach_task_self(), gp, guard);
		emit("c251.port.guard set=%d reguard_same=%d unguard=%d",
		    (int)kr, (int)kr2, (int)kr3);

		mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
		    &dp);
		mach_port_insert_right(mach_task_self(), dp, dp,
		    MACH_MSG_TYPE_MAKE_SEND);
		kr = mach_port_destruct(mach_task_self(), dp, 1, 0);
		mach_port_type(mach_task_self(), dp, &type);
		emit("c251.port.destruct kr=%d type=%d", (int)kr, (int)type);
	}
}

static void
case_c251_vfs(void)
{
	char buf[16];
	struct iovec iov[2];
	struct flock fl;
	struct fstore fst;
	struct radvisory ra;
	pid_t kid;
	int fd, fd2, pfd[2], st, r;
	ssize_t n;
	off_t o;

	case_dir("c251_vfs");
	write_file("f1", "hello", 0644);
	fd = open("f1", O_RDWR);
	errno = 0;
	n = pread(fd, buf, sizeof(buf), -1);
	emit("c251.vfs.pread_neg n=%d errno=%d", (int)n, errno);
	errno = 0;
	n = pwrite(fd, "x", 1, -1);
	emit("c251.vfs.pwrite_neg n=%d errno=%d", (int)n, errno);
	errno = 0;
	r = ftruncate(fd, -1);
	emit("c251.vfs.ftruncate_neg r=%d errno=%d", r, errno);
	errno = 0;
	o = lseek(fd, -1, SEEK_SET);
	emit("c251.vfs.lseek_neg off=%lld errno=%d", (long long)o, errno);
	iov[0].iov_base = buf;
	iov[0].iov_len = 4;
	iov[1].iov_base = buf;
	iov[1].iov_len = 0;
	errno = 0;
	n = readv(fd, iov, 0);
	emit("c251.vfs.readv0 n=%d errno=%d", (int)n, errno);
	iov[0].iov_len = (size_t)-1;
	errno = 0;
	n = readv(fd, iov, 1);
	emit("c251.vfs.readv_neg n=%d errno=%d", (int)n, errno);
	iov[0].iov_len = 0;
	errno = 0;
	n = writev(fd, iov, 0);
	emit("c251.vfs.writev0 n=%d errno=%d", (int)n, errno);

	pipe(pfd);
	errno = 0;
	o = lseek(pfd[0], 0, SEEK_SET);
	emit("c251.vfs.pipe_lseek off=%lld errno=%d", (long long)o, errno);
	errno = 0;
	r = fsync(pfd[0]);
	emit("c251.vfs.pipe_fsync r=%d errno=%d", r, errno);
	errno = 0;
	r = fdatasync(pfd[0]);
	emit("c251.vfs.pipe_fdatasync r=%d errno=%d", r, errno);
	errno = 0;
	n = pwrite(pfd[1], "x", 1, 0);
	emit("c251.vfs.pipe_pwrite n=%d errno=%d", (int)n, errno);
	close(pfd[0]);
	close(pfd[1]);

	fd2 = open("lock", O_CREAT | O_RDWR, 0644);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	r = fcntl(fd2, F_SETLK, &fl);
	kid = fork();
	if (kid == 0) {
		struct flock c, g;
		int rc, ce, rg;

		memset(&c, 0, sizeof(c));
		c.l_type = F_WRLCK;
		c.l_whence = SEEK_SET;
		errno = 0;
		rc = fcntl(fd2, F_SETLK, &c);
		ce = errno;
		memset(&g, 0, sizeof(g));
		g.l_type = F_WRLCK;
		g.l_whence = SEEK_SET;
		rg = fcntl(fd2, F_GETLK, &g);
		fprintf(g_out, "c251.vfs.lock_child set=%d errno=%d getlk=%d "
		    "type_wr=%d pid_pos=%d\n", rc, ce, rg,
		    g.l_type == F_WRLCK, g.l_pid > 0);
		fflush(g_out);
		_exit(0);
	}
	waitpid(kid, &st, 0);
	fl.l_type = F_UNLCK;
	fcntl(fd2, F_SETLK, &fl);

	{
		int f3 = open("lock2", O_CREAT | O_RDWR, 0644);
		int rf;

		flock(f3, LOCK_EX);
		kid = fork();
		if (kid == 0) {
			int f4 = open("lock2", O_RDWR);
			int rf2;

			errno = 0;
			rf2 = flock(f4, LOCK_EX | LOCK_NB);
			fprintf(g_out, "c251.vfs.flock_child nb=%d errno=%d\n",
			    rf2, errno);
			fflush(g_out);
			_exit(0);
		}
		waitpid(kid, &st, 0);
		rf = flock(f3, LOCK_UN);
		emit("c251.vfs.flock_unlock r=%d", rf);
		close(f3);
	}

	mkdir("d", 0700);
	write_file("reg", "x", 0644);
	errno = 0;
	r = rename("reg", "d");
	emit("c251.vfs.rename_file_dir r=%d errno=%d", r, errno);
	errno = 0;
	r = rename("d", "reg");
	emit("c251.vfs.rename_dir_file r=%d errno=%d", r, errno);
	errno = 0;
	r = link("reg", "reg");
	emit("c251.vfs.link_exist r=%d errno=%d", r, errno);
	symlink("loop", "loop");
	errno = 0;
	fd2 = open("loop", O_RDONLY);
	emit("c251.vfs.symlink_loop fd=%d errno=%d", fd2, errno);

	memset(&fst, 0, sizeof(fst));
	fst.fst_flags = F_ALLOCATEALL;
	fst.fst_posmode = F_PEOFPOSMODE;
	fst.fst_length = 4096;
	errno = 0;
	r = fcntl(fd, F_PREALLOCATE, &fst);
	emit("c251.vfs.preallocate r=%d errno=%d alloc_pos=%d", r, errno,
	    fst.fst_bytesalloc > 0);
	r = fcntl(fd, F_NOCACHE, 1);
	emit("c251.vfs.nocache r=%d", r);
	memset(&ra, 0, sizeof(ra));
	ra.ra_offset = 0;
	ra.ra_count = 5;
	r = fcntl(fd, F_RDADVISE, &ra);
	emit("c251.vfs.rdadvise r=%d", r);
	close(fd);
}

static void
case_c251_sig(void)
{
	struct sigaction sa, osa;
	sigset_t ss, empty, pend;
	struct itimerval it, oit;
	pid_t kid;
	stack_t cur, alt, got;
	char *mem;
	int st, r;

	case_dir("c251_sig");
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = SIG_IGN;
	errno = 0;
	r = sigaction(SIGKILL, &sa, NULL);
	emit("c251.sig.action_kill r=%d errno=%d", r, errno);
	errno = 0;
	r = sigaction(SIGSTOP, &sa, NULL);
	emit("c251.sig.action_stop r=%d errno=%d", r, errno);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c251_alrm;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	sigaction(SIGUSR1, &sa, NULL);
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR1);
	sigprocmask(SIG_BLOCK, &ss, NULL);
	raise(SIGUSR1);
	sigemptyset(&empty);
	errno = 0;
	r = sigsuspend(&empty);
	emit("c251.sig.suspend_pending r=%d errno=%d", r, errno);
	memset(&pend, 0, sizeof(pend));
	sigpending(&pend);
	emit("c251.sig.pending_after member=%d",
	    sigismember(&pend, SIGUSR1) == 1);

	sigaction(SIGALRM, &sa, &osa);
	memset(&it, 0, sizeof(it));
	it.it_value.tv_usec = 50000;
	setitimer(ITIMER_REAL, &it, &oit);
	errno = 0;
	r = sigsuspend(&empty);
	setitimer(ITIMER_REAL, &oit, NULL);
	sigaction(SIGALRM, &osa, NULL);
	emit("c251.sig.suspend_timer r=%d errno=%d", r, errno);

	kid = fork();
	if (kid == 0) {
		raise(SIGSTOP);
		for (;;) {
			pause();
		}
	}
	st = 0;
	r = waitpid(kid, &st, WUNTRACED);
	emit("c251.sig.stop wait_eq=%d stopped=%d sigstop=%d", r == kid,
	    WIFSTOPPED(st), WIFSTOPPED(st) && WSTOPSIG(st) == SIGSTOP);
	kill(kid, SIGCONT);
	st = 0;
	r = waitpid(kid, &st, WCONTINUED);
	emit("c251.sig.cont wait_eq=%d continued=%d", r == kid,
	    WIFCONTINUED(st));
	kill(kid, SIGKILL);
	st = 0;
	r = waitpid(kid, &st, 0);
	emit("c251.sig.kill wait_eq=%d signaled=%d sigkill=%d", r == kid,
	    WIFSIGNALED(st), WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL);

	memset(&cur, 0, sizeof(cur));
	r = sigaltstack(NULL, &cur);
	emit("c251.sig.altstack_default r=%d disabled=%d", r,
	    (cur.ss_flags & SS_DISABLE) != 0);
	mem = malloc(65536);
	memset(&alt, 0, sizeof(alt));
	alt.ss_sp = mem;
	alt.ss_size = 65536;
	alt.ss_flags = 0;
	r = sigaltstack(&alt, NULL);
	memset(&got, 0, sizeof(got));
	{
		int r2 = sigaltstack(NULL, &got);

		emit("c251.sig.altstack_set r=%d get=%d enabled=%d same=%d",
		    r, r2, (got.ss_flags & SS_DISABLE) == 0,
		    got.ss_sp == mem);
	}
	memset(&alt, 0, sizeof(alt));
	alt.ss_flags = SS_DISABLE;
	sigaltstack(&alt, NULL);
	free(mem);
}

static void
case_c251_spawn(void)
{
	posix_spawnattr_t at;
	posix_spawn_file_actions_t fa;
	char exe[PATH_MAX], msg[256];
	uint32_t sz = sizeof(exe);
	char *argv_ok[3] = { exe, "--child-ok", NULL };
	char *argv_session[3] = { exe, "--child-session", NULL };
	char *argv_mask[3] = { exe, "--child-maskcheck", NULL };
	sigset_t ss;
	struct sigaction ign, old;
	pid_t pid;
	int r, r2, r3;

	case_dir("c251_spawn");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("c251.spawn noexe");
		return;
	}
	posix_spawnattr_init(&at);
	errno = 0;
	r = posix_spawnattr_setflags(&at, 0x1000);
	emit("c251.spawn.attr_badflag r=%d errno=%d", r, errno);
	posix_spawnattr_destroy(&at);

	posix_spawnattr_init(&at);
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR1);
	r = posix_spawnattr_setsigmask(&at, &ss);
	r2 = posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK);
	r3 = c251_spawn_out(exe, argv_mask, &at, msg, sizeof(msg));
	posix_spawnattr_destroy(&at);
	emit("c251.spawn.setsigmask set=%d flags=%d spawn=%d blk1=%d",
	    r, r2, r3, strstr(msg, "blk1=1") != NULL);

	memset(&ign, 0, sizeof(ign));
	ign.sa_handler = SIG_IGN;
	sigaction(SIGUSR2, &ign, &old);
	posix_spawnattr_init(&at);
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR2);
	r = posix_spawnattr_setsigdefault(&at, &ss);
	r2 = posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGDEF);
	r3 = c251_spawn_out(exe, argv_mask, &at, msg, sizeof(msg));
	posix_spawnattr_destroy(&at);
	sigaction(SIGUSR2, &old, NULL);
	emit("c251.spawn.setsigdef set=%d flags=%d spawn=%d dfl2=%d ign2=%d",
	    r, r2, r3, strstr(msg, "dfl2=1") != NULL,
	    strstr(msg, "ign2=1") != NULL);

	posix_spawnattr_init(&at);
	r = posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSID);
	r2 = c251_spawn_out(exe, argv_session, &at, msg, sizeof(msg));
	posix_spawnattr_destroy(&at);
	emit("c251.spawn.setsid flags=%d spawn=%d sid_self=%d pgrp_self=%d",
	    r, r2, strstr(msg, "sid_self=1") != NULL,
	    strstr(msg, "pgrp_self=1") != NULL);

	CALL_EMIT("c251.spawn.argv_null",
	    posix_spawn(&pid, exe, NULL, NULL, NULL, environ));
	CALL_EMIT("c251.spawn.exec_dir", execl("/", "x", (char *)NULL));
	CALL_EMIT("c251.spawn.exec_missing",
	    execl("/nonexistent-c251", "x", (char *)NULL));

	errno = 0;
	r = posix_spawnp(&pid, "/nonexistent-c251", NULL, NULL, argv_ok,
	    environ);
	emit("c251.spawn.spawnp_slash r=%d errno=%d", r, errno);

	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_adddup2(&fa, 1, 1);
	r2 = posix_spawn_file_actions_addclose(&fa, 0);
	r3 = posix_spawn_file_actions_addclose(&fa, 0);
	emit("c251.spawn.fa_dup2_same dup2=%d close1=%d close2=%d",
	    r, r2, r3);
	posix_spawn_file_actions_destroy(&fa);
}

static void
case_c251_thr(void)
{
	thread_t th = mach_thread_self(), tp;
	pthread_t pt;
	thread_basic_info_data_t bi;
	mach_msg_type_number_t cnt;
	thread_extended_policy_data_t ep, ep2;
	boolean_t gd = 0;
	semaphore_t sem = MACH_PORT_NULL;
	mach_timespec_t mt;
	kern_return_t kr, kr2, kr3;
	int susp1 = -1, susp2 = -1, susp3 = -1;

	case_dir("c251_thr");
	c251_park_done = 0;
	pthread_create(&pt, NULL, c251_park, NULL);
	tp = pthread_mach_thread_np(pt);
	cnt = THREAD_BASIC_INFO_COUNT;
	memset(&bi, 0, sizeof(bi));
	kr = thread_info(tp, THREAD_BASIC_INFO, (thread_info_t)&bi, &cnt);
	susp1 = bi.suspend_count;
	kr2 = thread_suspend(tp);
	kr3 = thread_suspend(tp);
	cnt = THREAD_BASIC_INFO_COUNT;
	memset(&bi, 0, sizeof(bi));
	thread_info(tp, THREAD_BASIC_INFO, (thread_info_t)&bi, &cnt);
	susp2 = bi.suspend_count;
	thread_resume(tp);
	thread_resume(tp);
	cnt = THREAD_BASIC_INFO_COUNT;
	memset(&bi, 0, sizeof(bi));
	thread_info(tp, THREAD_BASIC_INFO, (thread_info_t)&bi, &cnt);
	susp3 = bi.suspend_count;
	emit("c251.thr.suspend info=%d before=%d s1=%d s2=%d after=%d",
	    (int)kr, susp1, (int)kr2, susp2, susp3);

	memset(&ep, 0, sizeof(ep));
	ep.timeshare = 1;
	kr = thread_policy_set(th, THREAD_EXTENDED_POLICY,
	    (thread_policy_t)&ep, THREAD_EXTENDED_POLICY_COUNT);
	cnt = THREAD_EXTENDED_POLICY_COUNT;
	memset(&ep2, 0, sizeof(ep2));
	kr2 = thread_policy_get(th, THREAD_EXTENDED_POLICY,
	    (thread_policy_t)&ep2, &cnt, &gd);
	emit("c251.thr.policy set=%d get=%d timeshare=%d count=%d",
	    (int)kr, (int)kr2, ep2.timeshare, (int)cnt);

	kr = thread_switch(MACH_PORT_NULL, SWITCH_OPTION_NONE, 0);
	emit("c251.thr.switch_none kr=%d", (int)kr);

	kr = semaphore_create(mach_task_self(), &sem, SYNC_POLICY_FIFO, 0);
	mt.tv_sec = 0;
	mt.tv_nsec = 1000000;
	kr2 = semaphore_timedwait(sem, mt);
	kr3 = semaphore_signal(sem);
	emit("c251.thr.sem create=%d timeout=%d signal=%d",
	    (int)kr, (int)kr2, (int)kr3);
	kr = semaphore_timedwait(sem, mt);
	kr2 = semaphore_destroy(mach_task_self(), sem);
	emit("c251.thr.sem2 wait=%d destroy=%d", (int)kr, (int)kr2);

	c251_park_done = 1;
	pthread_join(pt, NULL);
	mach_port_deallocate(mach_task_self(), th);
	mach_port_deallocate(mach_task_self(), tp);
}

static void *
c257_fault_thread(void *arg)
{
	volatile int *p = (volatile int *)0;

	(void)arg;
	*p = 1;
	return NULL;
}

static void
case_c257_exc(void)
{
	struct {
		__Request__exception_raise_t req;
		char pad[64];
	} m;
	__Reply__exception_raise_t rep;
	mach_port_t p = MACH_PORT_NULL;
	mach_port_t th;
	exception_mask_t masks[4];
	exception_handler_t handlers[4];
	exception_behavior_t behs[4];
	thread_state_flavor_t flavs[4];
	mach_msg_type_number_t cnt;
	mach_msg_return_t mr;
	kern_return_t kr, kr2;
	pthread_t ft;
	int i;

	case_dir("c257_exc");
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
	mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);

	cnt = 4;
	kr = task_get_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS,
	    masks, &cnt, handlers, behs, flavs);
	emit("c257.exc.task_default kr=%d cnt=%d mask=%d null=%d",
	    (int)kr, (int)cnt, cnt > 0 ? (int)masks[0] : -1,
	    cnt > 0 ? handlers[0] == MACH_PORT_NULL : -1);
	for (i = 0; i < (int)cnt; i++) {
		if (handlers[i] != MACH_PORT_NULL) {
			mach_port_deallocate(mach_task_self(), handlers[i]);
		}
	}

	kr = task_set_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS, p,
	    EXCEPTION_DEFAULT, ARM_THREAD_STATE64);
	cnt = 4;
	kr2 = task_get_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS,
	    masks, &cnt, handlers, behs, flavs);
	emit("c257.exc.task_set set=%d get=%d cnt=%d mask_eq=%d name_eq=%d "
	    "beh=%d flav=%d", (int)kr, (int)kr2, (int)cnt,
	    cnt > 0 && masks[0] == EXC_MASK_BAD_ACCESS,
	    cnt > 0 && handlers[0] == p, cnt > 0 ? (int)behs[0] : -1,
	    cnt > 0 ? (int)flavs[0] : -1);
	for (i = 0; i < (int)cnt; i++) {
		if (handlers[i] != MACH_PORT_NULL) {
			mach_port_deallocate(mach_task_self(), handlers[i]);
		}
	}

	kr = task_set_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS, p,
	    0, ARM_THREAD_STATE64);
	emit("c257.exc.badbeh kr=%d", (int)kr);

	cnt = 4;
	kr = task_swap_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS,
	    MACH_PORT_NULL, EXCEPTION_DEFAULT, ARM_THREAD_STATE64,
	    masks, &cnt, handlers, behs, flavs);
	emit("c257.exc.task_swap kr=%d cnt=%d name_eq=%d",
	    (int)kr, (int)cnt, cnt > 0 && handlers[0] == p);
	for (i = 0; i < (int)cnt; i++) {
		if (handlers[i] != MACH_PORT_NULL) {
			mach_port_deallocate(mach_task_self(), handlers[i]);
		}
	}
	cnt = 4;
	kr = task_get_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS,
	    masks, &cnt, handlers, behs, flavs);
	emit("c257.exc.task_cleared kr=%d cnt=%d mask=%d null=%d",
	    (int)kr, (int)cnt, cnt > 0 ? (int)masks[0] : -1,
	    cnt > 0 ? handlers[0] == MACH_PORT_NULL : -1);

	th = mach_thread_self();
	cnt = 4;
	kr = thread_get_exception_ports(th, EXC_MASK_BAD_ACCESS, masks, &cnt,
	    handlers, behs, flavs);
	emit("c257.exc.thread_default kr=%d cnt=%d mask=%d null=%d",
	    (int)kr, (int)cnt, cnt > 0 ? (int)masks[0] : -1,
	    cnt > 0 ? handlers[0] == MACH_PORT_NULL : -1);
	for (i = 0; i < (int)cnt; i++) {
		if (handlers[i] != MACH_PORT_NULL) {
			mach_port_deallocate(mach_task_self(), handlers[i]);
		}
	}
	kr = thread_set_exception_ports(th, EXC_MASK_BAD_ACCESS, p,
	    EXCEPTION_DEFAULT, ARM_THREAD_STATE64);
	cnt = 4;
	kr2 = thread_get_exception_ports(th, EXC_MASK_BAD_ACCESS, masks, &cnt,
	    handlers, behs, flavs);
	emit("c257.exc.thread_set set=%d get=%d cnt=%d name_eq=%d beh=%d "
	    "flav=%d", (int)kr, (int)kr2, (int)cnt,
	    cnt > 0 && handlers[0] == p, cnt > 0 ? (int)behs[0] : -1,
	    cnt > 0 ? (int)flavs[0] : -1);
	for (i = 0; i < (int)cnt; i++) {
		if (handlers[i] != MACH_PORT_NULL) {
			mach_port_deallocate(mach_task_self(), handlers[i]);
		}
	}
	cnt = 4;
	kr = thread_swap_exception_ports(th, EXC_MASK_BAD_ACCESS,
	    MACH_PORT_NULL, EXCEPTION_DEFAULT, ARM_THREAD_STATE64,
	    masks, &cnt, handlers, behs, flavs);
	emit("c257.exc.thread_swap kr=%d cnt=%d name_eq=%d",
	    (int)kr, (int)cnt, cnt > 0 && handlers[0] == p);
	for (i = 0; i < (int)cnt; i++) {
		if (handlers[i] != MACH_PORT_NULL) {
			mach_port_deallocate(mach_task_self(), handlers[i]);
		}
	}
	mach_port_deallocate(mach_task_self(), th);

	kr = task_set_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS, p,
	    EXCEPTION_DEFAULT, ARM_THREAD_STATE64);
	emit("c257.exc.deliver_set kr=%d", (int)kr);
	pthread_create(&ft, NULL, c257_fault_thread, NULL);
	memset(&m, 0, sizeof(m));
	mr = mach_msg(&m.req.Head, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0,
	    sizeof(m), p, 2000, MACH_PORT_NULL);
	emit("c257.exc.deliver mr=%d id=%d exc=%d code_cnt=%d thread=%d "
	    "task=%d", (int)mr,
	    mr == MACH_MSG_SUCCESS ? (int)m.req.Head.msgh_id : -1,
	    mr == MACH_MSG_SUCCESS ? (int)m.req.exception : -1,
	    mr == MACH_MSG_SUCCESS ? (int)m.req.codeCnt : -1,
	    mr == MACH_MSG_SUCCESS && m.req.thread.name != MACH_PORT_NULL,
	    mr == MACH_MSG_SUCCESS && m.req.task.name != MACH_PORT_NULL);
	if (mr == MACH_MSG_SUCCESS) {
		memset(&rep, 0, sizeof(rep));
		rep.Head.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND, 0);
		rep.Head.msgh_remote_port = m.req.Head.msgh_local_port;
		rep.Head.msgh_local_port = MACH_PORT_NULL;
		rep.Head.msgh_id = m.req.Head.msgh_id + 100;
		rep.Head.msgh_size = sizeof(rep);
		rep.NDR = m.req.NDR;
		rep.RetCode = KERN_FAILURE;
		mr = mach_msg(&rep.Head, MACH_SEND_MSG, sizeof(rep), 0,
		    MACH_PORT_NULL, 0, MACH_PORT_NULL);
		emit("c257.exc.reply mr=%d", (int)mr);
	}
	task_set_exception_ports(mach_task_self(), EXC_MASK_BAD_ACCESS,
	    MACH_PORT_NULL, EXCEPTION_DEFAULT, ARM_THREAD_STATE64);
	usleep(50000);
	emit("c257.exc.after");
}

static void
case_c257_special(void)
{
	mach_port_t self = mach_task_self();
	mach_port_t got = MACH_PORT_NULL, kp = MACH_PORT_NULL;
	mach_port_t hp = MACH_PORT_NULL, bp = MACH_PORT_NULL;
	mach_port_t ap = MACH_PORT_NULL, dp = MACH_PORT_NULL;
	mach_port_type_t type = 0;
	thread_t th;
	kern_return_t kr, kr2;

	case_dir("c257_special");
	kr = task_get_special_port(self, TASK_KERNEL_PORT, &kp);
	mach_port_type(self, kp, &type);
	emit("c257.special.kernel kr=%d nonnull=%d recv=%d", (int)kr,
	    kp != MACH_PORT_NULL, (type & MACH_PORT_TYPE_RECEIVE) != 0);
	kr = task_get_special_port(self, TASK_HOST_PORT, &hp);
	emit("c257.special.host kr=%d nonnull=%d", (int)kr, hp != MACH_PORT_NULL);
	kr = task_get_special_port(self, TASK_BOOTSTRAP_PORT, &bp);
	emit("c257.special.boot kr=%d nonnull=%d", (int)kr, bp != MACH_PORT_NULL);
	kr = task_get_special_port(self, TASK_ACCESS_PORT, &ap);
	emit("c257.special.access kr=%d nonnull=%d", (int)kr, ap != MACH_PORT_NULL);
	kr = task_get_special_port(self, TASK_DEBUG_CONTROL_PORT, &dp);
	emit("c257.special.debug kr=%d nonnull=%d", (int)kr, dp != MACH_PORT_NULL);
	kr = task_get_special_port(self, 9999, &got);
	emit("c257.special.badflavor kr=%d", (int)kr);

	kr = task_set_special_port(self, TASK_HOST_PORT, hp);
	kr2 = task_get_special_port(self, TASK_HOST_PORT, &got);
	emit("c257.special.set_host set=%d get=%d eq=%d", (int)kr, (int)kr2,
	    got == hp);
	mach_port_deallocate(self, got);

	kr = task_set_special_port(self, TASK_BOOTSTRAP_PORT, MACH_PORT_NULL);
	kr2 = task_get_special_port(self, TASK_BOOTSTRAP_PORT, &got);
	emit("c257.special.clear_boot set=%d get=%d null=%d", (int)kr, (int)kr2,
	    got == MACH_PORT_NULL);
	kr = task_set_special_port(self, TASK_BOOTSTRAP_PORT, bp);
	kr2 = task_get_special_port(self, TASK_BOOTSTRAP_PORT, &got);
	emit("c257.special.restore_boot set=%d get=%d eq=%d", (int)kr,
	    (int)kr2, got == bp);
	mach_port_deallocate(self, got);

	kr = task_set_special_port(self, TASK_ACCESS_PORT, ap);
	emit("c257.special.set_access kr=%d", (int)kr);
	kr = task_set_special_port(self, TASK_DEBUG_CONTROL_PORT, dp);
	emit("c257.special.set_debug kr=%d", (int)kr);

	th = mach_thread_self();
	kr = thread_get_special_port(th, THREAD_KERNEL_PORT, &got);
	mach_port_type(self, got, &type);
	emit("c257.special.thread_kernel kr=%d recv=%d", (int)kr,
	    (type & MACH_PORT_TYPE_RECEIVE) != 0);
	mach_port_deallocate(self, got);
	kr = thread_set_special_port(th, THREAD_KERNEL_PORT, MACH_PORT_NULL);
	emit("c257.special.thread_set_kernel kr=%d", (int)kr);
	kr = thread_get_special_port(th, 9999, &got);
	emit("c257.special.thread_badflavor kr=%d", (int)kr);
	mach_port_deallocate(self, th);

	mach_port_deallocate(self, kp);
	mach_port_deallocate(self, hp);
	mach_port_deallocate(self, bp);
	mach_port_deallocate(self, ap);
	mach_port_deallocate(self, dp);
}

static volatile int c257_park_done;

static void *
c257_park(void *arg)
{
	(void)arg;
	while (!c257_park_done) {
		usleep(1000);
	}
	return NULL;
}

static void
case_c257_tstate(void)
{
	pthread_t pt;
	thread_t th;
	arm_thread_state64_t st, st2, saved;
	arm_neon_state64_t ne;
	arm_exception_state64_t es;
	arm_debug_state64_t dbg;
	mach_msg_type_number_t cnt;
	kern_return_t kr, kr2;
	uint64_t pc0, sp0;

	case_dir("c257_tstate");
	c257_park_done = 0;
	if (pthread_create(&pt, NULL, c257_park, NULL) != 0) {
		emit("c257.tstate create=1");
		return;
	}
	usleep(30000);
	th = pthread_mach_thread_np(pt);
	kr = thread_suspend(th);
	cnt = ARM_THREAD_STATE64_COUNT;
	memset(&st, 0, sizeof(st));
	kr2 = thread_get_state(th, ARM_THREAD_STATE64, (thread_state_t)&st,
	    &cnt);
	pc0 = st.__pc;
	sp0 = st.__sp;
	emit("c257.tstate.get susp=%d kr=%d cnt=%d pc_non0=%d sp_non0=%d",
	    (int)kr, (int)kr2, (int)cnt, pc0 != 0, sp0 != 0);

	saved = st;
	st.__x[0] = 0x12345678;
	cnt = ARM_THREAD_STATE64_COUNT;
	kr = thread_set_state(th, ARM_THREAD_STATE64, (thread_state_t)&st, cnt);
	cnt = ARM_THREAD_STATE64_COUNT;
	memset(&st2, 0, sizeof(st2));
	kr2 = thread_get_state(th, ARM_THREAD_STATE64, (thread_state_t)&st2,
	    &cnt);
	emit("c257.tstate.setx set=%d get=%d x0_eq=%d pc_same=%d", (int)kr,
	    (int)kr2, st2.__x[0] == 0x12345678, st2.__pc == pc0);
	cnt = ARM_THREAD_STATE64_COUNT;
	kr = thread_set_state(th, ARM_THREAD_STATE64, (thread_state_t)&saved,
	    cnt);
	emit("c257.tstate.restore kr=%d", (int)kr);

	cnt = 0;
	kr = thread_get_state(th, ARM_THREAD_STATE64, (thread_state_t)&st2,
	    &cnt);
	emit("c257.tstate.cnt0 kr=%d cnt=%d", (int)kr, (int)cnt);
	cnt = 8;
	kr = thread_get_state(th, ARM_THREAD_STATE64, (thread_state_t)&st2,
	    &cnt);
	emit("c257.tstate.cntsmall kr=%d cnt=%d", (int)kr, (int)cnt);
	cnt = ARM_THREAD_STATE64_COUNT;
	kr = thread_get_state(th, 9999, (thread_state_t)&st2, &cnt);
	emit("c257.tstate.badflavor kr=%d cnt=%d", (int)kr, (int)cnt);
	cnt = ARM_NEON_STATE64_COUNT;
	memset(&ne, 0, sizeof(ne));
	kr = thread_get_state(th, ARM_NEON_STATE64, (thread_state_t)&ne, &cnt);
	emit("c257.tstate.neon kr=%d cnt=%d", (int)kr, (int)cnt);
	cnt = ARM_EXCEPTION_STATE64_COUNT;
	memset(&es, 0, sizeof(es));
	kr = thread_get_state(th, ARM_EXCEPTION_STATE64, (thread_state_t)&es,
	    &cnt);
	emit("c257.tstate.exc kr=%d cnt=%d", (int)kr, (int)cnt);
	cnt = ARM_DEBUG_STATE64_COUNT;
	memset(&dbg, 0, sizeof(dbg));
	kr = thread_get_state(th, ARM_DEBUG_STATE64, (thread_state_t)&dbg,
	    &cnt);
	emit("c257.tstate.debug kr=%d cnt=%d", (int)kr, (int)cnt);

	kr = thread_resume(th);
	emit("c257.tstate.resume kr=%d", (int)kr);
	c257_park_done = 1;
	pthread_join(pt, NULL);
}

static void
case_c257_portattr(void)
{
	mach_port_t p = MACH_PORT_NULL, q = MACH_PORT_NULL;
	mach_port_status_t st;
	mach_port_limits_t lim;
	mach_port_qos_t qos;
	mach_msg_type_number_t cnt;
	mach_port_context_t ctx = 0;
	mach_port_seqno_t seq = 0;
	mach_msg_size_t msz = 0;
	mach_msg_id_t mid = 0;
	mach_msg_type_number_t trcnt = 8;
	int trailer[8];
	mach_port_name_t name = MACH_PORT_NULL, name2 = MACH_PORT_NULL;
	mach_port_name_t name3 = MACH_PORT_NULL;
	mach_port_urefs_t srights = 0;
	mach_port_type_t type = 0;
	mach_msg_header_t hdr;
	kern_return_t kr, kr2, kr3;
	int dnr = -1;

	case_dir("c257_portattr");
	mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
	mach_port_insert_right(mach_task_self(), p, p, MACH_MSG_TYPE_MAKE_SEND);

	cnt = MACH_PORT_RECEIVE_STATUS_COUNT;
	memset(&st, 0, sizeof(st));
	kr = mach_port_get_attributes(mach_task_self(), p,
	    MACH_PORT_RECEIVE_STATUS, (mach_port_info_t)&st, &cnt);
	emit("c257.pattr.status kr=%d cnt=%d qlimit=%d msgcount=%d seqno=%d "
	    "srights=%d", (int)kr, (int)cnt, st.mps_qlimit, st.mps_msgcount,
	    st.mps_seqno, st.mps_srights);

	memset(&st, 0, sizeof(st));
	st.mps_qlimit = 7;
	cnt = MACH_PORT_RECEIVE_STATUS_COUNT;
	kr = mach_port_set_attributes(mach_task_self(), p,
	    MACH_PORT_RECEIVE_STATUS, (mach_port_info_t)&st, cnt);
	cnt = MACH_PORT_RECEIVE_STATUS_COUNT;
	memset(&st, 0, sizeof(st));
	kr2 = mach_port_get_attributes(mach_task_self(), p,
	    MACH_PORT_RECEIVE_STATUS, (mach_port_info_t)&st, &cnt);
	emit("c257.pattr.qlimit set=%d get=%d qlimit=%d", (int)kr, (int)kr2,
	    st.mps_qlimit);

	memset(&lim, 0, sizeof(lim));
	lim.mpl_qlimit = 3;
	kr = mach_port_set_attributes(mach_task_self(), p,
	    MACH_PORT_LIMITS_INFO, (mach_port_info_t)&lim,
	    MACH_PORT_LIMITS_INFO_COUNT);
	cnt = MACH_PORT_LIMITS_INFO_COUNT;
	memset(&lim, 0, sizeof(lim));
	kr2 = mach_port_get_attributes(mach_task_self(), p,
	    MACH_PORT_LIMITS_INFO, (mach_port_info_t)&lim, &cnt);
	emit("c257.pattr.limits set=%d get=%d qlimit=%d", (int)kr, (int)kr2,
	    lim.mpl_qlimit);

	cnt = MACH_PORT_DNREQUESTS_SIZE_COUNT;
	kr = mach_port_get_attributes(mach_task_self(), p,
	    MACH_PORT_DNREQUESTS_SIZE, (mach_port_info_t)&dnr, &cnt);
	emit("c257.pattr.dnr kr=%d cnt=%d dnr=%d", (int)kr, (int)cnt, dnr);

	kr = mach_port_get_context(mach_task_self(), p, &ctx);
	kr2 = mach_port_set_context(mach_task_self(), p, 0x1234);
	kr3 = mach_port_get_context(mach_task_self(), p, &ctx);
	emit("c257.pattr.ctx get=%d set=%d get2=%d eq=%d", (int)kr, (int)kr2,
	    (int)kr3, ctx == 0x1234);

	kr = mach_port_set_mscount(mach_task_self(), p, 42);
	cnt = MACH_PORT_RECEIVE_STATUS_COUNT;
	memset(&st, 0, sizeof(st));
	kr2 = mach_port_get_attributes(mach_task_self(), p,
	    MACH_PORT_RECEIVE_STATUS, (mach_port_info_t)&st, &cnt);
	emit("c257.pattr.mscount set=%d get=%d mscount=%d", (int)kr, (int)kr2,
	    st.mps_mscount);
	kr = mach_port_get_srights(mach_task_self(), p, &srights);
	emit("c257.pattr.srights kr=%d srights=%d", (int)kr, srights);

	memset(&hdr, 0, sizeof(hdr));
	hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	hdr.msgh_remote_port = p;
	hdr.msgh_local_port = MACH_PORT_NULL;
	hdr.msgh_id = 0x1234;
	hdr.msgh_size = sizeof(hdr);
	kr = mach_msg(&hdr, MACH_SEND_MSG, sizeof(hdr), 0, MACH_PORT_NULL, 0,
	    MACH_PORT_NULL);
	kr2 = mach_port_peek(mach_task_self(), p, MACH_RCV_TRAILER_NULL, &seq,
	    &msz, &mid, (mach_msg_trailer_info_t)&trailer, &trcnt);
	emit("c257.pattr.peek send=%d peek=%d seqno_pos=%d size_pos=%d "
	    "id_eq=%d", (int)kr, (int)kr2, seq > 0, msz > 0, mid == 0x1234);
	memset(&hdr, 0, sizeof(hdr));
	mach_msg(&hdr, MACH_RCV_MSG, 0, sizeof(hdr), p, 0, MACH_PORT_NULL);

	memset(&qos, 0, sizeof(qos));
	kr = mach_port_allocate_qos(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &qos, &name);
	mach_port_type(mach_task_self(), name, &type);
	emit("c257.pattr.alloc_qos kr=%d recv=%d len=%d", (int)kr,
	    (type & MACH_PORT_TYPE_RECEIVE) != 0, qos.len);
	memset(&qos, 0, sizeof(qos));
	qos.prealloc = 1;
	kr = mach_port_allocate_qos(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &qos, &name2);
	emit("c257.pattr.alloc_qos_pre kr=%d len=%d", (int)kr, qos.len);
	memset(&qos, 0, sizeof(qos));
	kr = mach_port_allocate_full(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    MACH_PORT_NULL, &qos, &name3);
	mach_port_type(mach_task_self(), name3, &type);
	emit("c257.pattr.alloc_full kr=%d recv=%d", (int)kr,
	    (type & MACH_PORT_TYPE_RECEIVE) != 0);
	cnt = MACH_PORT_RECEIVE_STATUS_COUNT;
	kr = mach_port_get_attributes(mach_task_self(), p, 99,
	    (mach_port_info_t)&st, &cnt);
	emit("c257.pattr.badflavor kr=%d", (int)kr);

	mach_port_destroy(mach_task_self(), p);
	mach_port_destroy(mach_task_self(), name);
	mach_port_destroy(mach_task_self(), name2);
	mach_port_destroy(mach_task_self(), name3);
	(void)q;
}

static void
case_c257_timer(void)
{
	struct itimerval it, oit;
	struct timespec ts;
	sigset_t set;
	int r;

	case_dir("c257_timer");
	sigemptyset(&set);
	sigaddset(&set, SIGALRM);
	sigaddset(&set, SIGVTALRM);
	sigaddset(&set, SIGPROF);
	sigprocmask(SIG_BLOCK, &set, NULL);

	memset(&it, 0, sizeof(it));
	setitimer(ITIMER_REAL, &it, NULL);
	it.it_value.tv_usec = 200000;
	errno = 0;
	r = setitimer(ITIMER_REAL, &it, &oit);
	emit("c257.timer.real r=%d errno=%d", r, errno);
	errno = 0;
	r = getitimer(ITIMER_REAL, &oit);
	emit("c257.timer.real_get r=%d errno=%d pos=%d le=%d", r, errno,
	    oit.it_value.tv_sec > 0 || oit.it_value.tv_usec > 0,
	    oit.it_value.tv_sec == 0 && oit.it_value.tv_usec <= 200000);
	usleep(300000);
	r = getitimer(ITIMER_REAL, &oit);
	emit("c257.timer.expired r=%d zero=%d", r,
	    oit.it_value.tv_sec == 0 && oit.it_value.tv_usec == 0);

	memset(&it, 0, sizeof(it));
	it.it_value.tv_usec = 100000;
	errno = 0;
	r = setitimer(ITIMER_VIRTUAL, &it, &oit);
	emit("c257.timer.virt r=%d errno=%d", r, errno);
	errno = 0;
	r = setitimer(ITIMER_PROF, &it, &oit);
	emit("c257.timer.prof r=%d errno=%d", r, errno);
	memset(&it, 0, sizeof(it));
	setitimer(ITIMER_VIRTUAL, &it, NULL);
	setitimer(ITIMER_PROF, &it, NULL);

	errno = 0;
	r = setitimer(99, &it, &oit);
	emit("c257.timer.badwhich r=%d errno=%d", r, errno);
	errno = 0;
	r = getitimer(ITIMER_REAL, NULL);
	emit("c257.timer.getnull r=%d errno=%d", r, errno);

	ts.tv_sec = 0;
	ts.tv_nsec = 1000000000L;
	errno = 0;
	r = nanosleep(&ts, NULL);
	emit("c257.timer.nanosleep_nsec r=%d errno=%d", r, errno);
	ts.tv_sec = -1;
	ts.tv_nsec = 0;
	errno = 0;
	r = nanosleep(&ts, NULL);
	emit("c257.timer.nanosleep_neg r=%d errno=%d", r, errno);
}

static void
case_c257_vfs(void)
{
	struct stat sb;
	struct timespec ts[2];
	char buf[PATH_MAX];
	int fd, fd2, pfd[2], r, n;

struct statfs sfs;

	case_dir("c257_vfs");
	write_file("f", "hello", 0644);
	mkdir("d", 0700);
	symlink("f", "lf");
	symlink("loop", "loop");

	errno = 0;
	fd = open("f", O_RDONLY | O_DIRECTORY);
	emit("c257.vfs.open_dir_file fd_ok=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		close(fd);
	}
	errno = 0;
	fd = open("lf", O_RDONLY | O_NOFOLLOW);
	emit("c257.vfs.open_nofollow fd_ok=%d errno=%d", fd >= 0, errno);
	errno = 0;
	fd = open("lf", O_RDONLY | O_SYMLINK);
	emit("c257.vfs.open_symlink fd_ok=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		close(fd);
	}
	errno = 0;
	r = chdir("f");
	emit("c257.vfs.chdir_file r=%d errno=%d", r, errno);
	fd = open("f", O_RDONLY);
	errno = 0;
	r = fchdir(fd);
	emit("c257.vfs.fchdir_file r=%d errno=%d", r, errno);
	close(fd);
	fd = open("d", O_RDONLY);
	r = fchdir(fd);
	emit("c257.vfs.fchdir_dir r=%d", r);
	chdir("..");
	close(fd);

	errno = 0;
	r = stat(NULL, &sb);
	emit("c257.vfs.stat_null r=%d errno=%d", r, errno);
	errno = 0;
	r = lstat("f/", &sb);
	emit("c257.vfs.lstat_slash_file r=%d errno=%d", r, errno);
	errno = 0;
	r = mkdir("d", 0700);
	emit("c257.vfs.mkdir_exist r=%d errno=%d", r, errno);
	errno = 0;
	r = rmdir("f");
	emit("c257.vfs.rmdir_file r=%d errno=%d", r, errno);
	errno = 0;
	r = unlink("d");
	emit("c257.vfs.unlink_dir r=%d errno=%d", r, errno);
	fd = open(".", O_RDONLY);
	errno = 0;
	r = readlinkat(fd, "f", buf, sizeof(buf));
	emit("c257.vfs.readlinkat_file r=%d errno=%d", r, errno);
	close(fd);
	memset(buf, 0, sizeof(buf));
	r = readlink("lf", buf, sizeof(buf));
	emit("c257.vfs.readlink r=%d eq=%d", r, r == 1 && buf[0] == 'f');
	errno = 0;
	r = readlink("loop", buf, sizeof(buf));
	emit("c257.vfs.readlink_loop r=%d errno=%d", r, errno);

	fd = open("f", O_RDONLY);
	ts[0].tv_sec = 0;
	ts[0].tv_nsec = UTIME_NOW;
	ts[1].tv_sec = 0;
	ts[1].tv_nsec = UTIME_OMIT;
	errno = 0;
	r = futimens(fd, ts);
	emit("c257.vfs.futimens_now r=%d errno=%d", r, errno);
	ts[0].tv_nsec = 1000000000L;
	errno = 0;
	r = futimens(fd, ts);
	emit("c257.vfs.futimens_bad r=%d errno=%d", r, errno);
	close(fd);

	pipe(pfd);
	errno = 0;
	r = fsync(pfd[1]);
	emit("c257.vfs.fsync_pipe r=%d errno=%d", r, errno);
	write(pfd[1], "abc", 3);
	n = -1;
	r = ioctl(pfd[0], FIONREAD, &n);
	emit("c257.vfs.fionread r=%d n=%d", r, n);
	errno = 0;
	r = ioctl(-1, FIONREAD, &n);
	emit("c257.vfs.fionread_badfd r=%d errno=%d", r, errno);
	close(pfd[0]);
	close(pfd[1]);

	errno = 0;
	r = revoke("f");
	emit("c257.vfs.revoke_file r=%d errno=%d", r, errno);
	errno = 0;
	r = revoke("nope");
	emit("c257.vfs.revoke_missing r=%d errno=%d", r, errno);
	errno = 0;
	r = truncate("d", 0);
	emit("c257.vfs.truncate_dir r=%d errno=%d", r, errno);
	errno = 0;
	r = access("f", 0x100);
	emit("c257.vfs.access_badmode r=%d errno=%d", r, errno);
	fd = open("f", O_RDONLY);
	errno = 0;
	r = fstatfs(fd, &sfs);
	emit("c257.vfs.fstatfs r=%d errno=%d", r, errno);
	close(fd);
	errno = 0;
	fd2 = open("nodir/x", O_CREAT | O_WRONLY, 0644);
	emit("c257.vfs.open_nodir fd_ok=%d errno=%d", fd2 >= 0, errno);
}

/* ---- C273 groups: families C257 left unpinned. ---- */

static void
case_c273_thrpol(void)
{
	thread_port_t th;
	thread_time_constraint_policy_data_t tc, tcg;
	thread_affinity_policy_data_t aff, affg;
	thread_extended_policy_data_t ext;
	task_category_policy_data_t cat;
	mach_msg_type_number_t cnt;
	boolean_t def;
	kern_return_t kr, kr2;

	th = mach_thread_self();
	memset(&tc, 0, sizeof(tc));
	cnt = THREAD_TIME_CONSTRAINT_POLICY_COUNT;
	def = FALSE;
	kr = thread_policy_get(th, THREAD_TIME_CONSTRAINT_POLICY,
	    (thread_policy_t)&tc, &cnt, &def);
	emit("c273.tp.tc_get kr=%d cntfull=%d def=%d period0=%d", (int)kr,
	    cnt == THREAD_TIME_CONSTRAINT_POLICY_COUNT, def, tc.period == 0);
	tc.period = 1000000;
	tc.computation = 100000;
	tc.constraint = 200000;
	tc.preemptible = 1;
	kr = thread_policy_set(th, THREAD_TIME_CONSTRAINT_POLICY,
	    (thread_policy_t)&tc, THREAD_TIME_CONSTRAINT_POLICY_COUNT);
	emit("c273.tp.tc_set kr=%d", (int)kr);
	memset(&tcg, 0, sizeof(tcg));
	cnt = THREAD_TIME_CONSTRAINT_POLICY_COUNT;
	def = FALSE;
	kr = thread_policy_get(th, THREAD_TIME_CONSTRAINT_POLICY,
	    (thread_policy_t)&tcg, &cnt, &def);
	emit("c273.tp.tc_get2 kr=%d period_eq=%d comp_eq=%d preempt_eq=%d",
	    (int)kr, tcg.period == tc.period, tcg.computation == tc.computation,
	    tcg.preemptible == tc.preemptible);
	tcg.period = 0;
	tcg.computation = 0;
	tcg.constraint = 0;
	tcg.preemptible = 0;
	kr = thread_policy_set(th, THREAD_TIME_CONSTRAINT_POLICY,
	    (thread_policy_t)&tcg, THREAD_TIME_CONSTRAINT_POLICY_COUNT);
	emit("c273.tp.tc_restore kr=%d", (int)kr);

	aff.affinity_tag = 42;
	kr = thread_policy_set(th, THREAD_AFFINITY_POLICY,
	    (thread_policy_t)&aff, THREAD_AFFINITY_POLICY_COUNT);
	emit("c273.tp.aff_set kr=%d", (int)kr);
	memset(&affg, 0, sizeof(affg));
	cnt = THREAD_AFFINITY_POLICY_COUNT;
	def = FALSE;
	kr = thread_policy_get(th, THREAD_AFFINITY_POLICY,
	    (thread_policy_t)&affg, &cnt, &def);
	emit("c273.tp.aff_get kr=%d tag_eq=%d cnt=%u", (int)kr,
	    affg.affinity_tag == 42, cnt);
	aff.affinity_tag = 0;
	kr = thread_policy_set(th, THREAD_AFFINITY_POLICY,
	    (thread_policy_t)&aff, THREAD_AFFINITY_POLICY_COUNT);
	emit("c273.tp.aff_restore kr=%d", (int)kr);

	memset(&ext, 0, sizeof(ext));
	cnt = THREAD_EXTENDED_POLICY_COUNT;
	def = FALSE;
	kr = thread_policy_get(th, THREAD_EXTENDED_POLICY,
	    (thread_policy_t)&ext, &cnt, &def);
	emit("c273.tp.ext_get kr=%d cnt=%u def=%d", (int)kr, cnt, def);
	ext.timeshare = 0;
	kr = thread_policy_set(th, THREAD_EXTENDED_POLICY,
	    (thread_policy_t)&ext, THREAD_EXTENDED_POLICY_COUNT);
	ext.timeshare = 1;
	kr2 = thread_policy_set(th, THREAD_EXTENDED_POLICY,
	    (thread_policy_t)&ext, THREAD_EXTENDED_POLICY_COUNT);
	emit("c273.tp.ext_set kr0=%d kr1=%d", (int)kr, (int)kr2);

	cnt = THREAD_EXTENDED_POLICY_COUNT;
	kr = thread_policy_get(th, 0x7778, (thread_policy_t)&ext, &cnt, &def);
	emit("c273.tp.get_badflavor non0=%d", kr != 0);
	kr = thread_policy_set(th, THREAD_EXTENDED_POLICY,
	    (thread_policy_t)&ext, 0);
	emit("c273.tp.set_cnt0 non0=%d", kr != 0);

	memset(&cat, 0, sizeof(cat));
	cnt = TASK_CATEGORY_POLICY_COUNT;
	def = FALSE;
	kr = task_policy_get(mach_task_self(), TASK_CATEGORY_POLICY,
	    (task_policy_t)&cat, &cnt, &def);
	emit("c273.tp.task_get kr=%d cnt=%u role=%d", (int)kr, cnt,
	    (int)cat.role);
	kr = task_policy_set(mach_task_self(), TASK_CATEGORY_POLICY,
	    (task_policy_t)&cat, TASK_CATEGORY_POLICY_COUNT);
	emit("c273.tp.task_set_same kr=%d", (int)kr);
	cnt = TASK_CATEGORY_POLICY_COUNT;
	kr = task_policy_get(mach_task_self(), 0x7779, (task_policy_t)&cat,
	    &cnt, &def);
	emit("c273.tp.task_badflavor non0=%d", kr != 0);
	mach_port_deallocate(mach_task_self(), th);
}

static void
case_c273_sockopt(void)
{
	int ls, cs, as, u, v6, r, v, one, snd, tos, pk;
	socklen_t sl;
	struct sockaddr_in sin;
	struct linger lg, lg2;
	struct timeval tv, tv2;
	char buf[8];

	case_dir("c273_sockopt");
	ls = socket(AF_INET, SOCK_STREAM, 0);
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sin.sin_port = 0;
	r = bind(ls, (struct sockaddr *)&sin, sizeof(sin));
	sl = sizeof(sin);
	getsockname(ls, (struct sockaddr *)&sin, &sl);
	listen(ls, 1);
	cs = socket(AF_INET, SOCK_STREAM, 0);
	r = connect(cs, (struct sockaddr *)&sin, sizeof(sin));
	as = accept(ls, NULL, NULL);
	emit("c273.so.conn conn=%d acc=%d", r, as >= 0);

	v = -1;
	sl = sizeof(v);
	r = getsockopt(cs, SOL_SOCKET, SO_TYPE, &v, &sl);
	emit("c273.so.type r=%d stream=%d len4=%d", r, v == SOCK_STREAM,
	    sl == sizeof(int));
	v = -1;
	sl = sizeof(v);
	r = getsockopt(ls, SOL_SOCKET, SO_ACCEPTCONN, &v, &sl);
	emit("c273.so.acceptconn r=%d v=%d", r, v);
	v = -1;
	sl = sizeof(v);
	r = getsockopt(cs, SOL_SOCKET, SO_ACCEPTCONN, &v, &sl);
	emit("c273.so.acceptconn_c r=%d v=%d", r, v);
	v = -1;
	sl = sizeof(v);
	r = getsockopt(cs, SOL_SOCKET, SO_ERROR, &v, &sl);
	emit("c273.so.error r=%d v=%d", r, v);

	v = -1;
	sl = sizeof(v);
	r = getsockopt(cs, SOL_SOCKET, SO_RCVLOWAT, &v, &sl);
	emit("c273.so.rcvlowat_def r=%d v=%d", r, v);
	v = 4;
	r = setsockopt(cs, SOL_SOCKET, SO_RCVLOWAT, &v, sizeof(v));
	v = -1;
	sl = sizeof(v);
	getsockopt(cs, SOL_SOCKET, SO_RCVLOWAT, &v, &sl);
	emit("c273.so.rcvlowat_set r=%d v4=%d", r, v == 4);
	v = -1;
	sl = sizeof(v);
	r = getsockopt(cs, SOL_SOCKET, SO_SNDLOWAT, &v, &sl);
	emit("c273.so.sndlowat_def r=%d v=%d", r, v);
	v = 4;
	r = setsockopt(cs, SOL_SOCKET, SO_SNDLOWAT, &v, sizeof(v));
	v = -1;
	sl = sizeof(v);
	getsockopt(cs, SOL_SOCKET, SO_SNDLOWAT, &v, &sl);
	emit("c273.so.sndlowat_set r=%d v4=%d", r, v == 4);

	snd = 65536;
	r = setsockopt(cs, SOL_SOCKET, SO_SNDBUF, &snd, sizeof(snd));
	v = -1;
	sl = sizeof(v);
	getsockopt(cs, SOL_SOCKET, SO_SNDBUF, &v, &sl);
	emit("c273.so.sndbuf r=%d pos=%d clamped=%d", r, v > 0, v != 65536);
	tv.tv_sec = 2;
	tv.tv_usec = 250000;
	r = setsockopt(cs, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	memset(&tv2, 0, sizeof(tv2));
	sl = sizeof(tv2);
	getsockopt(cs, SOL_SOCKET, SO_RCVTIMEO, &tv2, &sl);
	emit("c273.so.rcvtimeo r=%d eq=%d", r,
	    tv2.tv_sec == 2 && tv2.tv_usec == 250000);
	one = 1;
	r = setsockopt(cs, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
	v = -1;
	sl = sizeof(v);
	getsockopt(cs, SOL_SOCKET, SO_NOSIGPIPE, &v, &sl);
	emit("c273.so.nosigpipe r=%d v=%d", r, v);
	one = 1;
	r = setsockopt(cs, SOL_SOCKET, SO_REUSEPORT, &one, sizeof(one));
	v = -1;
	sl = sizeof(v);
	getsockopt(cs, SOL_SOCKET, SO_REUSEPORT, &v, &sl);
	emit("c273.so.reuseport r=%d v=%d", r, v);
	one = 60;
	r = setsockopt(cs, IPPROTO_TCP, TCP_KEEPALIVE, &one, sizeof(one));
	v = -1;
	sl = sizeof(v);
	getsockopt(cs, IPPROTO_TCP, TCP_KEEPALIVE, &v, &sl);
	emit("c273.so.keepalive r=%d pos=%d", r, v > 0);

	write(cs, "abc", 3);
	memset(buf, 0, sizeof(buf));
	pk = (int)recv(as, buf, 3, MSG_PEEK);
	v = -1;
	sl = sizeof(v);
	r = getsockopt(as, SOL_SOCKET, SO_NREAD, &v, &sl);
	emit("c273.so.nread peek=%d r=%d v3=%d", pk, r, v == 3);
	v = -1;
	sl = sizeof(v);
	r = getsockopt(cs, SOL_SOCKET, SO_NWRITE, &v, &sl);
	emit("c273.so.nwrite r=%d nonneg=%d", r, v >= 0);

	memset(&lg, 0, sizeof(lg));
	lg.l_onoff = 1;
	lg.l_linger = 1;
	memset(&lg2, 0, sizeof(lg2));
	sl = 1;
	errno = 0;
	r = getsockopt(cs, SOL_SOCKET, SO_LINGER, &lg2, &sl);
	emit("c273.so.linger_short r=%d errno=%d onoff=%d", r, errno,
	    lg2.l_onoff);
	errno = 0;
	r = setsockopt(cs, SOL_SOCKET, SO_LINGER, &lg, 1);
	emit("c273.so.set_short r=%d errno=%d", r, errno);
	sl = sizeof(v);
	v = 0;
	errno = 0;
	r = getsockopt(-1, SOL_SOCKET, SO_TYPE, &v, &sl);
	emit("c273.so.badfd r=%d errno=%d", r, errno);
	lg.l_onoff = 0;
	lg.l_linger = 0;
	setsockopt(cs, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
	close(as);
	close(cs);
	close(ls);

	u = socket(AF_INET, SOCK_DGRAM, 0);
	tos = 0x10;
	r = setsockopt(u, IPPROTO_IP, IP_TOS, &tos, sizeof(tos));
	tos = -1;
	sl = sizeof(tos);
	getsockopt(u, IPPROTO_IP, IP_TOS, &tos, &sl);
	emit("c273.so.iptos r=%d v16=%d", r, tos == 0x10);
	close(u);

	v6 = socket(AF_INET6, SOCK_STREAM, 0);
	if (v6 >= 0) {
		one = 1;
		r = setsockopt(v6, IPPROTO_IPV6, IPV6_V6ONLY, &one,
		    sizeof(one));
		v = -1;
		sl = sizeof(v);
		getsockopt(v6, IPPROTO_IPV6, IPV6_V6ONLY, &v, &sl);
		emit("c273.so.v6only r=%d v=%d", r, v);
		close(v6);
	} else {
		emit("c273.so.v6only missing errno=%d", errno);
	}
}

static void
case_c273_spawnattr(void)
{
	posix_spawnattr_t at;
	sigset_t ss, ss2;
	short fl;
	pid_t pg;
	size_t n;
	cpu_type_t prefs[2];
	int r;

	case_dir("c273_spawnattr");
	r = posix_spawnattr_init(&at);
	emit("c273.sp.init r=%d", r);
	fl = -1;
	r = posix_spawnattr_getflags(&at, &fl);
	emit("c273.sp.getflags r=%d fl=%d", r, fl);
	pg = -1;
	r = posix_spawnattr_getpgroup(&at, &pg);
	emit("c273.sp.getpgroup r=%d pg0=%d", r, pg == 0);
	sigemptyset(&ss);
	r = posix_spawnattr_getsigmask(&at, &ss);
	emit("c273.sp.getsigmask r=%d usr1=%d", r,
	    sigismember(&ss, SIGUSR1) == 1);
	sigemptyset(&ss);
	r = posix_spawnattr_getsigdefault(&at, &ss);
	emit("c273.sp.getsigdef r=%d usr1=%d", r,
	    sigismember(&ss, SIGUSR1) == 1);
	memset(prefs, 0, sizeof(prefs));
	n = 99;
	r = posix_spawnattr_getbinpref_np(&at, 0, prefs, &n);
	emit("c273.sp.getbinpref0 r=%d n=%zu", r, n);

	fl = (short)(POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK |
	    POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_CLOEXEC_DEFAULT |
	    POSIX_SPAWN_START_SUSPENDED | POSIX_SPAWN_SETSID |
	    POSIX_SPAWN_RESETIDS);
	r = posix_spawnattr_setflags(&at, fl);
	fl = 0;
	posix_spawnattr_getflags(&at, &fl);
	emit("c273.sp.setflags_all r=%d", r);
	emit("c273.sp.getflags_all eq=%d", fl == (POSIX_SPAWN_SETPGROUP |
	    POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF |
	    POSIX_SPAWN_CLOEXEC_DEFAULT | POSIX_SPAWN_START_SUSPENDED |
	    POSIX_SPAWN_SETSID | POSIX_SPAWN_RESETIDS));
	r = posix_spawnattr_setpgroup(&at, 4321);
	pg = 0;
	posix_spawnattr_getpgroup(&at, &pg);
	emit("c273.sp.pgroup r=%d eq=%d", r, pg == 4321);
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR1);
	r = posix_spawnattr_setsigmask(&at, &ss);
	sigemptyset(&ss2);
	posix_spawnattr_getsigmask(&at, &ss2);
	emit("c273.sp.sigmask r=%d usr1=%d usr2=%d", r,
	    sigismember(&ss2, SIGUSR1) == 1, sigismember(&ss2, SIGUSR2) == 1);
	sigemptyset(&ss);
	sigaddset(&ss, SIGUSR2);
	r = posix_spawnattr_setsigdefault(&at, &ss);
	sigemptyset(&ss2);
	posix_spawnattr_getsigdefault(&at, &ss2);
	emit("c273.sp.sigdef r=%d usr2=%d usr1=%d", r,
	    sigismember(&ss2, SIGUSR2) == 1, sigismember(&ss2, SIGUSR1) == 1);
	prefs[0] = 3;
	prefs[1] = 5;
	n = 0;
	r = posix_spawnattr_setbinpref_np(&at, 2, prefs, &n);
	emit("c273.sp.setbinpref r=%d n=%zu", r, n);
	memset(prefs, 0, sizeof(prefs));
	n = 0;
	r = posix_spawnattr_getbinpref_np(&at, 2, prefs, &n);
	emit("c273.sp.getbinpref2 r=%d n=%zu eq=%d", r, n,
	    prefs[0] == 3 && prefs[1] == 5);
	posix_spawnattr_destroy(&at);
}

static void
c273_sig_noop(int sig)
{
	(void)sig;
}

static void
case_c273_kq(void)
{
	int kq, pfd[2], r;
	struct kevent ch, ev;
	struct timespec ts, zero;
	pid_t kid;
	int st;
	struct sigaction sa;

	case_dir("c273_kq");
	kq = kqueue();
	emit("c273.kq.open pos=%d", kq >= 0);

	EV_SET(&ch, 1, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
	r = kevent(kq, &ch, 1, NULL, 0, NULL);
	emit("c273.kq.user_add r=%d", r);
	EV_SET(&ch, 1, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	r = kevent(kq, &ch, 1, NULL, 0, NULL);
	memset(&ev, 0, sizeof(ev));
	memset(&zero, 0, sizeof(zero));
	r = kevent(kq, NULL, 0, &ev, 1, &zero);
	emit("c273.kq.user_get r=%d filt=%d trig=%d", r, (int)ev.filter,
	    (ev.fflags & NOTE_TRIGGER) != 0);
	EV_SET(&ch, 1, EVFILT_USER, EV_DELETE, 0, 0, NULL);
	r = kevent(kq, &ch, 1, NULL, 0, NULL);
	emit("c273.kq.user_del r=%d", r);

	EV_SET(&ch, 2, EVFILT_USER, EV_ADD | EV_ONESHOT, 0, 0, NULL);
	r = kevent(kq, &ch, 1, NULL, 0, NULL);
	EV_SET(&ch, 2, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);
	r = kevent(kq, NULL, 0, &ev, 1, &zero);
	emit("c273.kq.oneshot1 r=%d", r);
	r = kevent(kq, NULL, 0, &ev, 1, &zero);
	emit("c273.kq.oneshot2 r=%d", r);

	EV_SET(&ch, 3, EVFILT_TIMER, EV_ADD | EV_ONESHOT, 0, 10, NULL);
	r = kevent(kq, &ch, 1, NULL, 0, NULL);
	ts.tv_sec = 2;
	ts.tv_nsec = 0;
	r = kevent(kq, NULL, 0, &ev, 1, &ts);
	emit("c273.kq.timer r=%d filt=%d", r, (int)ev.filter);
	ts.tv_sec = 0;
	r = kevent(kq, NULL, 0, &ev, 1, &ts);
	emit("c273.kq.timer2 r=%d", r);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c273_sig_noop;
	sigaction(SIGUSR2, &sa, NULL);
	EV_SET(&ch, SIGUSR2, EVFILT_SIGNAL, EV_ADD, 0, 0, NULL);
	r = kevent(kq, &ch, 1, NULL, 0, NULL);
	raise(SIGUSR2);
	memset(&ev, 0, sizeof(ev));
	ts.tv_sec = 1;
	ts.tv_nsec = 0;
	r = kevent(kq, NULL, 0, &ev, 1, &ts);
	emit("c273.kq.signal r=%d filt_ok=%d data1=%d", r,
	    r == 1 && ev.filter == EVFILT_SIGNAL, r == 1 && ev.data == 1);

	kid = fork();
	if (kid == 0) {
		_exit(0);
	}
	EV_SET(&ch, kid, EVFILT_PROC, EV_ADD | EV_ONESHOT, NOTE_EXIT, 0, NULL);
	r = kevent(kq, &ch, 1, NULL, 0, NULL);
	ts.tv_sec = 2;
	ts.tv_nsec = 0;
	memset(&ev, 0, sizeof(ev));
	r = kevent(kq, NULL, 0, &ev, 1, &ts);
	emit("c273.kq.proc r=%d filt_ok=%d note_exit=%d data0=%d", r,
	    r == 1 && ev.filter == EVFILT_PROC,
	    r == 1 && (ev.fflags & NOTE_EXIT) != 0, r == 1 && ev.data == 0);
	waitpid(kid, &st, 0);

	pipe(pfd);
	EV_SET(&ch, pfd[0], EVFILT_READ, EV_ADD, 0, 0, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);
	write(pfd[1], "abc", 3);
	r = kevent(kq, NULL, 0, &ev, 1, &zero);
	emit("c273.kq.pipe r=%d filt=%d data=%d", r, (int)ev.filter,
	    (int)ev.data);
	close(pfd[0]);
	close(pfd[1]);

	EV_SET(&ch, 4, EVFILT_USER, EV_ADD | EV_RECEIPT, 0, 0, NULL);
	memset(&ev, 0, sizeof(ev));
	r = kevent(kq, &ch, 1, &ev, 1, &zero);
	emit("c273.kq.receipt r=%d filt=%d err=%d data0=%d", r, (int)ev.filter,
	    (ev.flags & EV_ERROR) != 0, ev.data == 0);
	EV_SET(&ch, 4, EVFILT_USER, EV_DELETE, 0, 0, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);

	errno = 0;
	r = kevent(kq, &ch, -1, NULL, 0, NULL);
	emit("c273.kq.neg r=%d errno=%d", r, errno);
	close(kq);
	errno = 0;
	r = kevent(kq, NULL, 0, &ev, 1, &zero);
	emit("c273.kq.badfd r=%d errno=%d", r, errno);
}

static void
case_c273_procinfo(void)
{
	struct proc_taskinfo pti;
	struct proc_taskallinfo pta;
	struct proc_fdinfo fds[64];
	struct pipe_fdinfo pinfo;
	struct kqueue_fdinfo kinfo;
	rusage_info_t ri;
	struct rusage_info_v4 *v4 = (struct rusage_info_v4 *)&ri;
	int r, n, i, has_pipe = 0, has_kq = 0, nfd = 0;
	int pfd[2], kq;
	pid_t pid = getpid();

	case_dir("c273_procinfo");
	memset(&pti, 0, sizeof(pti));
	r = proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &pti, sizeof(pti));
	emit("c273.proc.taskinfo r_eq=%d thr_pos=%d vsz_pos=%d rss_pos=%d",
	    r == (int)sizeof(pti), pti.pti_threadnum >= 1,
	    pti.pti_virtual_size > 0, pti.pti_resident_size > 0);
	memset(&pta, 0, sizeof(pta));
	r = proc_pidinfo(pid, PROC_PIDTASKALLINFO, 0, &pta, sizeof(pta));
	emit("c273.proc.taskall r_eq=%d thr_pos=%d", r == (int)sizeof(pta),
	    pta.ptinfo.pti_threadnum >= 1);
	memset(&pti, 0, sizeof(pti));
	errno = 0;
	r = proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &pti, 8);
	emit("c273.proc.small r=%d errno=%d", r, errno);
	errno = 0;
	r = proc_pidinfo(pid, 0x999, 0, &pti, sizeof(pti));
	emit("c273.proc.badflavor r=%d errno=%d", r, errno);
	errno = 0;
	r = proc_pidinfo(-1, PROC_PIDTASKINFO, 0, &pti, sizeof(pti));
	emit("c273.proc.badpid r=%d errno=%d", r, errno);

	pipe(pfd);
	kq = kqueue();
	n = proc_pidinfo(pid, PROC_PIDLISTFDS, 0, fds, sizeof(fds));
	for (i = 0; i < n / (int)sizeof(fds[0]); i++) {
		nfd++;
		if (fds[i].proc_fdtype == PROX_FDTYPE_PIPE) {
			has_pipe = 1;
		}
		if (fds[i].proc_fdtype == PROX_FDTYPE_KQUEUE) {
			has_kq = 1;
		}
	}
	emit("c273.proc.listfds n_pos=%d nfd_pos=%d pipe=%d kq=%d", n > 0,
	    nfd > 0, has_pipe, has_kq);
	memset(&pinfo, 0, sizeof(pinfo));
	r = proc_pidfdinfo(pid, pfd[0], PROC_PIDFDPIPEINFO, &pinfo,
	    sizeof(pinfo));
	emit("c273.proc.pipeinfo r_eq=%d status_nonneg=%d",
	    r == (int)sizeof(pinfo), pinfo.pipeinfo.pipe_status >= 0);
	memset(&kinfo, 0, sizeof(kinfo));
	r = proc_pidfdinfo(pid, kq, PROC_PIDFDKQUEUEINFO, &kinfo, sizeof(kinfo));
	emit("c273.proc.kqinfo r_eq=%d state=%u", r == (int)sizeof(kinfo),
	    kinfo.kqueueinfo.kq_state);
	close(pfd[0]);
	close(pfd[1]);
	close(kq);

	memset(&ri, 0, sizeof(ri));
	r = proc_pid_rusage(pid, RUSAGE_INFO_V4, &ri);
	emit("c273.proc.rusage r=%d start_pos=%d phys_pos=%d ut_nonneg=%d",
	    r, v4->ri_proc_start_abstime > 0, v4->ri_phys_footprint > 0,
	    v4->ri_user_time >= 0);
}

static void
case_c273_shm(void)
{
	int fd, r, r2;
	void *p, *p2;
	struct stat sb;
	mach_port_t entry = MACH_PORT_NULL;
	memory_object_size_t msize;
	mach_vm_address_t addr = 0;
	vm_page_info_basic_data_t pi;
	mach_msg_type_number_t pcnt;
	kern_return_t kr;
	char name[300];

	case_dir("c273_shm");
	shm_unlink("/C273shm");
	errno = 0;
	fd = shm_open("/C273shm", O_CREAT | O_RDWR | O_EXCL, 0600);
	emit("c273.shm.open fd_ok=%d errno=%d", fd >= 0, errno);
	r = ftruncate(fd, 4096);
	memset(&sb, 0, sizeof(sb));
	fstat(fd, &sb);
	emit("c273.shm.trunc r=%d size4k=%d", r, sb.st_size == 4096);
	p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	emit("c273.shm.mmap ok=%d", p != MAP_FAILED);
	if (p != MAP_FAILED) {
		memcpy(p, "hello", 6);
		p2 = mmap(NULL, 4096, PROT_READ, MAP_SHARED, fd, 0);
		emit("c273.shm.shared eq=%d",
		    p2 != MAP_FAILED && strcmp((char *)p2, "hello") == 0);
		if (p2 != MAP_FAILED) {
			munmap(p2, 4096);
		}
		msize = 4096;
		kr = mach_make_memory_entry_64(mach_task_self(), &msize,
		    (memory_object_offset_t)p, VM_PROT_READ | VM_PROT_WRITE,
		    &entry, MACH_PORT_NULL);
		emit("c273.shm.entry kr=%d size_pos=%d", (int)kr, msize > 0);
		if (entry != MACH_PORT_NULL) {
			kr = mach_vm_map(mach_task_self(), &addr, 4096, 0,
			    VM_FLAGS_ANYWHERE, entry, 0, FALSE, VM_PROT_READ,
			    VM_PROT_READ, VM_INHERIT_NONE);
			emit("c273.shm.remap kr=%d eq=%d", (int)kr,
			    kr == KERN_SUCCESS &&
			    strcmp((char *)addr, "hello") == 0);
			mach_port_deallocate(mach_task_self(), entry);
			if (kr == KERN_SUCCESS) {
				mach_vm_deallocate(mach_task_self(), addr,
				    4096);
			}
		}
		memset(&pi, 0, sizeof(pi));
		pcnt = VM_PAGE_INFO_BASIC_COUNT;
		kr = mach_vm_page_info(mach_task_self(),
		    (mach_vm_address_t)p, VM_PAGE_INFO_BASIC,
		    (vm_page_info_t)&pi, &pcnt);
		emit("c273.shm.pageinfo kr=%d cntfull=%d present=%d ref_pos=%d",
		    (int)kr, pcnt == VM_PAGE_INFO_BASIC_COUNT,
		    (pi.disposition & VM_PAGE_QUERY_PAGE_PRESENT) != 0,
		    pi.ref_count > 0);
		munmap(p, 4096);
	}
	errno = 0;
	fd = shm_open("", O_RDWR, 0);
	emit("c273.shm.empty fd_ok=%d errno=%d", fd >= 0, errno);
	memset(name, 'a', sizeof(name));
	name[0] = '/';
	name[sizeof(name) - 1] = '\0';
	errno = 0;
	fd = shm_open(name, O_RDWR, 0);
	emit("c273.shm.long fd_ok=%d errno=%d", fd >= 0, errno);
	errno = 0;
	fd = shm_open("/C273nosuch", O_RDWR, 0);
	emit("c273.shm.missing fd_ok=%d errno=%d", fd >= 0, errno);
	r = shm_unlink("/C273shm");
	errno = 0;
	r2 = shm_unlink("/C273shm");
	emit("c273.shm.unlink r=%d r2=%d errno=%d", r, r2, errno);
}

/* ---- C279 groups: families C273 left unpinned. ---- */

#define C279_E(name, expr) do { \
	long _r; \
	errno = 0; \
	_r = (long)(expr); \
	emit("c279.en.%s r=%ld errno=%d", name, _r, errno); \
} while (0)

static int
c279_spawn_exit(const char *exe, char *const argv[],
    posix_spawn_file_actions_t *fa, posix_spawnattr_t *at)
{
	pid_t pid;
	int r, st;

	r = posix_spawn(&pid, exe, fa, at, argv, environ);
	if (r != 0) {
		return -r;
	}
	if (waitpid(pid, &st, 0) != pid) {
		return -1000;
	}
	if (WIFEXITED(st)) {
		return WEXITSTATUS(st);
	}
	return WIFSIGNALED(st) ? 1000 + WTERMSIG(st) : 1001;
}

static void
case_c279_spawnfa(void)
{
	posix_spawnattr_t at;
	posix_spawn_file_actions_t fa;
	char exe[PATH_MAX];
	uint32_t sz = sizeof(exe);
	char *argv_mask[5] = { exe, "--child-fdmask", "3", "4", NULL };
	char *argv_mask7[5] = { exe, "--child-fdmask", "7", "3", NULL };
	char *argv_cwd[4] = { exe, "--child-cwdname", "sub2", NULL };
	char *argv_fd3[3] = { exe, "--child-fdopen", "3", NULL };
	char *argv_ok[3] = { exe, "--child-ok", NULL };
	char *argv_true[2] = { "/usr/bin/true", NULL };
	pid_t pid;
	int r, r2, fd, code, st;

	case_dir("c279_spawnfa");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("c279.sf.noexe");
		return;
	}

	posix_spawn_file_actions_init(&fa);
	fd = open("f", O_CREAT | O_RDWR, 0644);
	r = posix_spawn_file_actions_addinherit_np(&fa, fd);
	r2 = posix_spawn_file_actions_adddup2(&fa, fd, 3);
	{
		int r3 = posix_spawn_file_actions_adddup2(&fa, fd, 4);

		emit("c279.sf.addinherit r=%d dup3=%d dup4=%d", r, r2, r3);
	}
	code = c279_spawn_exit(exe, argv_mask, &fa, NULL);
	emit("c279.sf.spawn_dup2 code=%d both=%d", code, code == 3);
	posix_spawn_file_actions_destroy(&fa);
	close(fd);

	posix_spawn_file_actions_init(&fa);
	fd = open("f", O_RDWR);
	r = fcntl(fd, F_SETFD, FD_CLOEXEC);
	r2 = posix_spawn_file_actions_addinherit_np(&fa, fd);
	code = c279_spawn_exit(exe, argv_fd3, &fa, NULL);
	emit("c279.sf.inherit_cloexec setfd=%d add=%d code=%d open=%d",
	    r, r2, code, code == 0);
	posix_spawn_file_actions_destroy(&fa);
	close(fd);

	mkdir("sub2", 0700);
	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_addchdir(&fa, "sub2");
	code = c279_spawn_exit(exe, argv_cwd, &fa, NULL);
	emit("c279.sf.chdir add=%d code=%d ok=%d", r, code, code == 0);
	posix_spawn_file_actions_destroy(&fa);

	fd = open("sub2", O_RDONLY);
	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_addfchdir(&fa, fd);
	code = c279_spawn_exit(exe, argv_cwd, &fa, NULL);
	emit("c279.sf.fchdir add=%d code=%d ok=%d", r, code, code == 0);
	posix_spawn_file_actions_destroy(&fa);
	close(fd);

	posix_spawn_file_actions_init(&fa);
	errno = 0;
	r = posix_spawn_file_actions_addclose(&fa, -1);
	emit("c279.sf.addclose_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawn_file_actions_adddup2(&fa, -1, 5);
	emit("c279.sf.adddup2_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawn_file_actions_addinherit_np(&fa, -1);
	emit("c279.sf.addinherit_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawn_file_actions_addfchdir(&fa, -1);
	emit("c279.sf.addfchdir_bad r=%d errno=%d", r, errno);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_addchdir(&fa, "C279nosuch");
	errno = 0;
	r2 = posix_spawn(&pid, exe, &fa, NULL, argv_ok, environ);
	emit("c279.sf.chdir_missing add=%d r=%d errno=%d", r, r2, errno);
	if (r2 == 0) {
		waitpid(pid, &st, 0);
		emit("c279.sf.chdir_missing_status exit=%d",
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	}
	posix_spawn_file_actions_destroy(&fa);

	write_file("notexec", "hello\n", 0755);
	errno = 0;
	r = posix_spawn(&pid, "notexec", NULL, NULL, argv_true, environ);
	emit("c279.sf.enoexec r=%d errno=%d", r, errno);
	if (r == 0) {
		waitpid(pid, &st, 0);
		emit("c279.sf.enoexec_status exit=%d",
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	}

	posix_spawnattr_init(&at);
	r = posix_spawnattr_setflags(&at, POSIX_SPAWN_CLOEXEC_DEFAULT);
	posix_spawn_file_actions_init(&fa);
	fd = open("f", O_RDWR);
	r2 = posix_spawn_file_actions_adddup2(&fa, fd, 7);
	code = c279_spawn_exit(exe, argv_mask7, &fa, &at);
	emit("c279.sf.cloexec_default set=%d dup=%d code=%d only7=%d",
	    r, r2, code, code == 1);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&at);
	close(fd);
}

static void
case_c279_lock2(void)
{
	struct flock fl, q;
	pid_t pid;
	int fd, fdw, pp[2], r, st;

	case_dir("c279_lock2");
	write_file("lk", "0123456789", 0644);
	fd = open("lk", O_RDWR);

	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_RDLCK;
	fl.l_whence = SEEK_SET;
	errno = 0;
	r = fcntl(fd, F_SETLK, &fl);
	emit("c279.lk.rd r=%d errno=%d", r, errno);
	fl.l_type = F_WRLCK;
	errno = 0;
	r = fcntl(fd, F_SETLK, &fl);
	emit("c279.lk.upgrade r=%d errno=%d", r, errno);
	memset(&q, 0, sizeof(q));
	q.l_type = F_WRLCK;
	q.l_whence = SEEK_SET;
	errno = 0;
	r = fcntl(fd, F_GETLK, &q);
	emit("c279.lk.getlk_own r=%d type=%d errno=%d", r, (int)q.l_type,
	    errno);

	pid = fork();
	if (pid == 0) {
		struct flock cfl;

		memset(&cfl, 0, sizeof(cfl));
		cfl.l_type = F_WRLCK;
		cfl.l_whence = SEEK_SET;
		errno = 0;
		r = fcntl(fd, F_SETLK, &cfl);
		emit("c279.lk.child_set r=%d errno=%d", r, errno);
		memset(&cfl, 0, sizeof(cfl));
		cfl.l_type = F_WRLCK;
		cfl.l_whence = SEEK_SET;
		errno = 0;
		r = fcntl(fd, F_GETLK, &cfl);
		emit("c279.lk.child_get r=%d type=%d pidpos=%d errno=%d", r,
		    (int)cfl.l_type, cfl.l_pid > 0, errno);
		_exit(0);
	}
	waitpid(pid, &st, 0);
	fl.l_type = F_UNLCK;
	fcntl(fd, F_SETLK, &fl);

	errno = 0;
	r = flock(fd, LOCK_EX | LOCK_NB);
	emit("c279.lk.flock_ex r=%d errno=%d", r, errno);
	errno = 0;
	r = flock(fd, LOCK_UN);
	emit("c279.lk.flock_un r=%d errno=%d", r, errno);

	errno = 0;
	r = fcntl(fd, F_DUPFD_CLOEXEC, 10);
	emit("c279.lk.dupfd fd10=%d cloexec=%d errno=%d", r == 10,
	    r >= 0 && (fcntl(r, F_GETFD) & FD_CLOEXEC) != 0, errno);
	if (r >= 0) {
		close(r);
	}

	errno = 0;
	r = fcntl(fd, F_SETFD, FD_CLOEXEC);
	{
		int g = fcntl(fd, F_GETFD);

		emit("c279.lk.setfd r=%d cloexec=%d", r,
		    (g & FD_CLOEXEC) != 0);
	}
	fcntl(fd, F_SETFD, 0);

	{
		int g = fcntl(fd, F_GETFL);

		emit("c279.lk.getfl acc=%d", g & O_ACCMODE);
		errno = 0;
		r = fcntl(fd, F_SETFL, O_APPEND | O_NONBLOCK);
		g = fcntl(fd, F_GETFL);
		emit("c279.lk.setfl r=%d app=%d nonb=%d errno=%d", r,
		    (g & O_APPEND) != 0, (g & O_NONBLOCK) != 0, errno);
		fcntl(fd, F_SETFL, g & ~(O_APPEND | O_NONBLOCK));
	}

	{
		int g = fcntl(fd, F_GETOWN);

		errno = 0;
		r = fcntl(fd, F_SETOWN, getpid());
		{
			int eq = fcntl(fd, F_GETOWN) == getpid();

			emit("c279.lk.getown dflt=%d set r=%d eq=%d errno=%d",
			    g, r, eq, errno);
		}
		fcntl(fd, F_SETOWN, g);
	}

	fdw = open("lk", O_WRONLY);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_RDLCK;
	fl.l_whence = SEEK_SET;
	errno = 0;
	r = fcntl(fdw, F_SETLK, &fl);
	emit("c279.lk.rdlck_wronly r=%d errno=%d", r, errno);
	close(fdw);

	errno = 0;
	r = fcntl(-1, F_GETFD);
	emit("c279.lk.badfd r=%d errno=%d", r, errno);

	pipe(pp);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	errno = 0;
	r = fcntl(pp[0], F_SETLK, &fl);
	emit("c279.lk.pipe_setlk r=%d errno=%d", r, errno);
	close(pp[0]);
	close(pp[1]);
	close(fd);
}

static void
case_c279_aio2(void)
{
	struct aiocb c1, c2, c3;
	struct aiocb *list[2];
	const struct aiocb *clist[2];
	char b1[16], b2[16], b3[8], wb[4] = "WXYZ";
	int fd, pp[2], r, fl;
	ssize_t rr;

	case_dir("c279_aio2");
	fd = open("f", O_CREAT | O_RDWR | O_TRUNC, 0644);
	write(fd, "abcdefghijklmnopqrstuvwx", 24);

	memset(&c1, 0, sizeof(c1));
	c1.aio_fildes = fd;
	c1.aio_buf = b1;
	c1.aio_nbytes = 8;
	c1.aio_offset = 0;
	memset(&c2, 0, sizeof(c2));
	c2.aio_fildes = fd;
	c2.aio_buf = b2;
	c2.aio_nbytes = 8;
	c2.aio_offset = 8;
	errno = 0;
	r = aio_read(&c1);
	emit("c279.aio.read1 r=%d errno=%d", r, errno);
	r = aio_read(&c2);
	clist[0] = &c1;
	clist[1] = &c2;
	r = aio_suspend(clist, 2, NULL);
	c218_aio_wait1(&c1);
	c218_aio_wait1(&c2);
	emit("c279.aio.suspend2 r=%d e1=%d e2=%d", r, aio_error(&c1),
	    aio_error(&c2));
	emit("c279.aio.ret1 n=%lld data=%d", (long long)aio_return(&c1),
	    memcmp(b1, "abcdefgh", 8) == 0);
	emit("c279.aio.ret2 n=%lld data=%d", (long long)aio_return(&c2),
	    memcmp(b2, "ijklmnop", 8) == 0);
	errno = 0;
	rr = aio_return(&c1);
	emit("c279.aio.ret_again n=%lld errno=%d", (long long)rr, errno);

	memset(&c1, 0, sizeof(c1));
	c1.aio_fildes = fd;
	c1.aio_buf = b1;
	c1.aio_nbytes = 4;
	c1.aio_offset = 0;
	c1.aio_lio_opcode = LIO_READ;
	memset(&c2, 0, sizeof(c2));
	c2.aio_fildes = fd;
	c2.aio_buf = wb;
	c2.aio_nbytes = 4;
	c2.aio_offset = 20;
	c2.aio_lio_opcode = LIO_WRITE;
	list[0] = &c1;
	list[1] = &c2;
	errno = 0;
	r = lio_listio(LIO_WAIT, list, 2, NULL);
	emit("c279.aio.lio_wait r=%d errno=%d e1=%d e2=%d ret2=%lld", r,
	    errno, aio_error(&c1), aio_error(&c2), (long long)aio_return(&c2));

	memset(&c1, 0, sizeof(c1));
	c1.aio_fildes = fd;
	c1.aio_buf = b1;
	c1.aio_nbytes = 4;
	c1.aio_offset = 4;
	c1.aio_lio_opcode = LIO_READ;
	memset(&c2, 0, sizeof(c2));
	c2.aio_fildes = fd;
	c2.aio_buf = b2;
	c2.aio_nbytes = 4;
	c2.aio_offset = 12;
	c2.aio_lio_opcode = LIO_READ;
	list[0] = &c1;
	list[1] = &c2;
	errno = 0;
	r = lio_listio(LIO_NOWAIT, list, 2, NULL);
	emit("c279.aio.lio_nowait r=%d errno=%d", r, errno);
	if (r == 0) {
		clist[0] = &c1;
		clist[1] = &c2;
		r = aio_suspend(clist, 2, NULL);
		c218_aio_wait1(&c1);
		c218_aio_wait1(&c2);
		emit("c279.aio.lio_nowait_done sus=%d e1=%d e2=%d", r,
		    aio_error(&c1), aio_error(&c2));
	}

	memset(&c3, 0, sizeof(c3));
	c3.aio_fildes = fd;
	errno = 0;
	r = aio_fsync(O_SYNC, &c3);
	emit("c279.aio.fsync r=%d errno=%d", r, errno);
	if (r == 0) {
		c218_aio_wait1(&c3);
		emit("c279.aio.fsync_done err=%d ret=%lld", aio_error(&c3),
		    (long long)aio_return(&c3));
	}

	pipe(pp);
	fl = fcntl(pp[1], F_GETFL);
	fcntl(pp[1], F_SETFL, fl | O_NONBLOCK);
	for (;;) {
		r = (int)write(pp[1], b1, sizeof(b1));
		if (r < 0) {
			break;
		}
	}
	memset(&c1, 0, sizeof(c1));
	c1.aio_fildes = pp[1];
	c1.aio_buf = b3;
	c1.aio_nbytes = 1;
	errno = 0;
	r = aio_write(&c1);
	emit("c279.aio.pipe_full_submit r=%d errno=%d", r, errno);
	if (r == 0) {
		c218_aio_wait1(&c1);
		emit("c279.aio.pipe_full err=%d ret=%lld", aio_error(&c1),
		    (long long)aio_return(&c1));
	}
	fl = fcntl(pp[0], F_GETFL);
	fcntl(pp[0], F_SETFL, fl | O_NONBLOCK);
	while (read(pp[0], b1, sizeof(b1)) > 0) {
	}
	close(pp[0]);
	close(pp[1]);

	pipe(pp);
	fl = fcntl(pp[0], F_GETFL);
	fcntl(pp[0], F_SETFL, fl | O_NONBLOCK);
	memset(&c2, 0, sizeof(c2));
	c2.aio_fildes = pp[0];
	c2.aio_buf = b1;
	c2.aio_nbytes = 1;
	errno = 0;
	r = aio_read(&c2);
	emit("c279.aio.pipe_empty_submit r=%d errno=%d", r, errno);
	if (r == 0) {
		c218_aio_wait1(&c2);
		emit("c279.aio.pipe_empty err=%d ret=%lld", aio_error(&c2),
		    (long long)aio_return(&c2));
	}
	close(pp[0]);
	close(pp[1]);

	errno = 0;
	r = lio_listio(LIO_WAIT, NULL, 0, NULL);
	emit("c279.aio.lio0 r=%d errno=%d", r, errno);
	close(fd);
}

static volatile sig_atomic_t g279_sigcount;

static void
c279_handler(int sig)
{
	(void)sig;
	g279_sigcount++;
}

static void
case_c279_sigmask(void)
{
	struct sigaction sa, sa2, oldsa, old2;
	sigset_t set, old, pend, full, cur;
	int r, r2, sig;

	case_dir("c279_sigmask");
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	r = sigprocmask(SIG_BLOCK, &set, &old);
	emit("c279.sig.block r=%d was=%d", r, sigismember(&old, SIGUSR1));
	raise(SIGUSR1);
	r = sigpending(&pend);
	emit("c279.sig.pending r=%d member=%d", r,
	    sigismember(&pend, SIGUSR1));
	sig = 0;
	errno = 0;
	r = sigwait(&set, &sig);
	emit("c279.sig.wait r=%d sig=%d errno=%d", r, sig, errno);
	sigpending(&pend);
	emit("c279.sig.pending2 member=%d", sigismember(&pend, SIGUSR1));
	sigprocmask(SIG_SETMASK, &old, NULL);

	sigfillset(&full);
	r = sigprocmask(SIG_SETMASK, &full, NULL);
	sigprocmask(SIG_SETMASK, NULL, &cur);
	emit("c279.sig.full r=%d kill=%d stop=%d usr1=%d", r,
	    sigismember(&cur, SIGKILL), sigismember(&cur, SIGSTOP),
	    sigismember(&cur, SIGUSR1));
	sigprocmask(SIG_SETMASK, &old, NULL);

	errno = 0;
	r = sigprocmask(9999, NULL, NULL);
	emit("c279.sig.badhow r=%d errno=%d", r, errno);

	memset(&sa, 0, sizeof(sa));
	r = sigaction(SIGUSR2, NULL, &sa);
	emit("c279.sig.get_default r=%d dfl=%d ign=%d", r,
	    sa.sa_handler == SIG_DFL, sa.sa_handler == SIG_IGN);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c279_handler;
	sa.sa_flags = SA_RESTART | SA_NODEFER | SA_RESETHAND;
	r = sigaction(SIGUSR2, &sa, &oldsa);
	r2 = sigaction(SIGUSR2, NULL, &sa2);
	emit("c279.sig.set_flags r=%d get=%d restart=%d nodefer=%d reseth=%d",
	    r, r2, (sa2.sa_flags & SA_RESTART) != 0,
	    (sa2.sa_flags & SA_NODEFER) != 0,
	    (sa2.sa_flags & SA_RESETHAND) != 0);
	siginterrupt(SIGUSR2, 1);
	sigaction(SIGUSR2, NULL, &sa2);
	emit("c279.sig.siginterrupt restart=%d",
	    (sa2.sa_flags & SA_RESTART) != 0);
	sigaction(SIGUSR2, &oldsa, NULL);

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c279_handler;
	sa.sa_flags = SA_RESETHAND;
	sigaction(SIGUSR2, &sa, &old2);
	raise(SIGUSR2);
	sigaction(SIGUSR2, NULL, &sa2);
	emit("c279.sig.resethand reset=%d", sa2.sa_handler == SIG_DFL);
	sigaction(SIGUSR2, &old2, NULL);

	g279_sigcount = 0;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c279_handler;
	sigaction(SIGUSR1, &sa, &oldsa);
	sigprocmask(SIG_UNBLOCK, &set, NULL);
	raise(SIGUSR1);
	emit("c279.sig.handler count=%d", (int)g279_sigcount);
	sigaction(SIGUSR1, &oldsa, NULL);

	r = pthread_sigmask(SIG_BLOCK, &set, &old);
	r2 = pthread_sigmask(SIG_SETMASK, NULL, &cur);
	emit("c279.sig.pthread r=%d get=%d member=%d", r, r2,
	    sigismember(&cur, SIGUSR1));
	pthread_sigmask(SIG_SETMASK, &old, NULL);

	errno = 0;
	r = kill(getpid(), 0);
	emit("c279.sig.kill0 r=%d errno=%d", r, errno);
	errno = 0;
	r = kill(getpid(), 9999);
	emit("c279.sig.kill_badsig r=%d errno=%d", r, errno);
	errno = 0;
	r = sigaction(9999, NULL, NULL);
	emit("c279.sig.badsig r=%d errno=%d", r, errno);
	errno = 0;
	r = sigaddset(&set, 9999);
	emit("c279.sig.addset_bad r=%d errno=%d", r, errno);
}

static void
case_c279_mmapadv(void)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	size_t len = 4 * pg;
	char *p, *q, *f;
	char vec[8];
	int fd, r;

	case_dir("c279_mmapadv");
	if (pg < 4096 || pg > 65536) {
		emit("c279.mm.bad_pagesize");
		return;
	}
	p = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE,
	    -1, 0);
	emit("c279.mm.anon mapped=%d", p != MAP_FAILED);
	if (p == MAP_FAILED) {
		return;
	}
	p[0] = 'a';
	r = madvise(p, len, MADV_WILLNEED);
	emit("c279.mm.willneed r=%d", r);
	r = madvise(p, len, MADV_DONTNEED);
	emit("c279.mm.dontneed r=%d", r);
	r = madvise(p, len, MADV_FREE);
	emit("c279.mm.free r=%d", r);
	r = madvise(p, len, MADV_FREE_REUSABLE);
	emit("c279.mm.free_reusable r=%d", r);
	r = madvise(p, len, MADV_FREE_REUSE);
	emit("c279.mm.free_reuse r=%d", r);
	p[0] = 'b';
	errno = 0;
	r = madvise(p, len, 999);
	emit("c279.mm.bad_advice r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, 0, MADV_NORMAL);
	emit("c279.mm.len0_advice r=%d errno=%d", r, errno);

	r = mprotect(p, len, PROT_READ);
	emit("c279.mm.prot_rd r=%d", r);
	r = mprotect(p, len, PROT_READ | PROT_WRITE | PROT_EXEC);
	emit("c279.mm.prot_rwx r=%d", r);
	errno = 0;
	r = mprotect(p, len, 0x8);
	emit("c279.mm.prot_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = mprotect(p, len, PROT_READ | PROT_WRITE);
	emit("c279.mm.prot_rw r=%d errno=%d", r, errno);

	p[0] = 'c';
	r = mincore(p, len, vec);
	emit("c279.mm.mincore r=%d resident=%d", r,
	    r == 0 ? (vec[0] & 1) : -1);
	errno = 0;
	r = msync(p, len, MS_ASYNC);
	emit("c279.mm.msync_async r=%d errno=%d", r, errno);
	errno = 0;
	r = msync(p, len, MS_SYNC | MS_INVALIDATE);
	emit("c279.mm.msync_sync r=%d errno=%d", r, errno);

	errno = 0;
	q = mmap(NULL, 0, PROT_READ, MAP_ANON | MAP_PRIVATE, -1, 0);
	emit("c279.mm.len0_map failed=%d errno=%d", q == MAP_FAILED, errno);
	errno = 0;
	q = mmap(NULL, pg, PROT_READ, MAP_ANON | MAP_SHARED, -1, 0);
	emit("c279.mm.shared_anon ok=%d errno=%d", q != MAP_FAILED, errno);
	if (q != MAP_FAILED) {
		munmap(q, pg);
	}

	fd = open("f", O_CREAT | O_RDWR, 0644);
	ftruncate(fd, (off_t)(2 * pg));
	f = mmap(NULL, pg, PROT_READ, MAP_SHARED, fd, 0);
	emit("c279.mm.file mapped=%d", f != MAP_FAILED);
	errno = 0;
	q = mmap(NULL, pg, PROT_READ, MAP_SHARED, fd, 1);
	emit("c279.mm.file_off1 failed=%d errno=%d", q == MAP_FAILED, errno);
	errno = 0;
	q = mmap(NULL, pg, PROT_READ, MAP_PRIVATE, -1, 0);
	emit("c279.mm.fd_bad failed=%d errno=%d", q == MAP_FAILED, errno);
	if (f != MAP_FAILED) {
		msync(f, pg, MS_SYNC);
		munmap(f, pg);
	}
	close(fd);

	errno = 0;
	r = munmap((void *)0x1, pg);
	emit("c279.mm.munmap_bad r=%d errno=%d", r, errno);

	q = mmap(p + pg, pg, PROT_READ, MAP_FIXED | MAP_ANON | MAP_PRIVATE,
	    -1, 0);
	emit("c279.mm.fixed same=%d", q == p + pg);
	munmap(p, len);
}

static void
case_c279_clock(void)
{
	static const clockid_t ids[] = { CLOCK_REALTIME, CLOCK_MONOTONIC,
	    CLOCK_PROCESS_CPUTIME_ID, CLOCK_THREAD_CPUTIME_ID,
	    CLOCK_UPTIME_RAW, CLOCK_MONOTONIC_RAW };
	struct timespec ts, ts2, res;
	mach_timebase_info_data_t tb;
	size_t i;
	int r;

	case_dir("c279_clock");
	for (i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
		memset(&res, 0, sizeof(res));
		errno = 0;
		r = clock_getres(ids[i], &res);
		emit("c279.ck.res%d r=%d nz=%d errno=%d", (int)i, r,
		    res.tv_sec != 0 || res.tv_nsec != 0, errno);
		memset(&ts, 0, sizeof(ts));
		errno = 0;
		r = clock_gettime(ids[i], &ts);
		emit("c279.ck.get%d r=%d range=%d errno=%d", (int)i, r,
		    ts.tv_nsec >= 0 && ts.tv_nsec < 1000000000L, errno);
	}
	errno = 0;
	r = clock_gettime((clockid_t)9999, &ts);
	emit("c279.ck.get_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = clock_getres((clockid_t)9999, &ts);
	emit("c279.ck.res_bad r=%d errno=%d", r, errno);
	memset(&ts, 0, sizeof(ts));
	errno = 0;
	r = clock_settime(CLOCK_MONOTONIC, &ts);
	emit("c279.ck.set_mono r=%d errno=%d", r, errno);

	clock_gettime(CLOCK_MONOTONIC, &ts);
	clock_gettime(CLOCK_MONOTONIC, &ts2);
	emit("c279.ck.mono_order ge=%d",
	    ts2.tv_sec > ts.tv_sec || (ts2.tv_sec == ts.tv_sec &&
	    ts2.tv_nsec >= ts.tv_nsec));
	memset(&tb, 0, sizeof(tb));
	r = mach_timebase_info(&tb);
	emit("c279.ck.timebase kr=%d nz=%d", r,
	    tb.numer != 0 && tb.denom != 0);
	{
		uint64_t t0 = mach_absolute_time();
		struct timespec sl;

		sl.tv_sec = 0;
		sl.tv_nsec = 1000000;
		nanosleep(&sl, NULL);
		emit("c279.ck.abs_inc inc=%d", mach_absolute_time() > t0);
	}
}

static void
case_c279_errno(void)
{
	char buf[8];
	struct stat st;
	pid_t pid;
	int p[2], v, wst;
	char *argv_true[2] = { "/usr/bin/true", NULL };

	case_dir("c279_errno");
	C279_E("close_bad", close(-1));
	C279_E("read_bad", read(-1, buf, 1));
	C279_E("write_bad", write(-1, buf, 1));
	C279_E("lseek_bad", lseek(-1, 0, SEEK_SET));
	C279_E("ftruncate_bad", ftruncate(-1, 0));
	C279_E("dup_bad", dup(-1));
	C279_E("dup2_bad", dup2(-1, 200));
	C279_E("fcntl_bad", fcntl(-1, F_GETFD));
	C279_E("ioctl_bad", ioctl(-1, FIONREAD, &v));
	C279_E("open_empty", open("", O_RDONLY));
	C279_E("open_dir_wr", open(".", O_WRONLY));
	C279_E("unlink_empty", unlink(""));
	C279_E("mkdir_empty", mkdir("", 0700));
	C279_E("chmod_empty", chmod("", 0600));
	C279_E("access_empty", access("", F_OK));
	C279_E("stat_empty", stat("", &st));
	C279_E("wait4_nokid", wait4(-1, &wst, WNOHANG, NULL));
	C279_E("kill_badsig", kill(getpid(), 9999));
	C279_E("sigaction_badsig", sigaction(9999, NULL, NULL));
	C279_E("socket_bad", socket(9999, SOCK_STREAM, 0));
	C279_E("sem_post_failed", sem_post(SEM_FAILED));
	C279_E("sem_unlink_missing", sem_unlink("/C279nosuch"));
	C279_E("shm_unlink_missing", shm_unlink("/C279nosuch"));
	C279_E("munmap_bad", munmap((void *)0x1, 4096));
	C279_E("mprotect_bad", mprotect((void *)-1, 4096, PROT_READ));
	C279_E("msync_bad", msync((void *)-1, 4096, MS_ASYNC));
	C279_E("madvise_bad", madvise((void *)-1, 4096, MADV_NORMAL));
	C279_E("spawn_missing", posix_spawn(&pid, "C279nosuch", NULL, NULL,
	    argv_true, environ));
	{
		int dfd = open(".", O_RDONLY);

		C279_E("read_dir", read(dfd, buf, 1));
		close(dfd);
	}
	{
		sem_t *s;

		sem_unlink("/C279sem");
		s = sem_open("/C279sem", O_CREAT | O_EXCL, 0600, 1);
		emit("c279.en.sem_open failed=%d", s == SEM_FAILED);
		if (s != SEM_FAILED) {
			int val = -1;

			C279_E("sem_getvalue", sem_getvalue(s, &val));
			emit("c279.en.sem_value val=%d", val);
			C279_E("sem_trywait", sem_trywait(s));
			C279_E("sem_trywait_empty", sem_trywait(s));
			C279_E("sem_post", sem_post(s));
			C279_E("sem_close", sem_close(s));
			C279_E("sem_unlink", sem_unlink("/C279sem"));
		}
	}
	{
		int sfd;

		shm_unlink("/C279shm");
		sfd = shm_open("/C279shm", O_CREAT | O_RDWR, 0600);
		emit("c279.en.shm_open fd_ok=%d", sfd >= 0);
		if (sfd >= 0) {
			C279_E("shm_ftruncate", ftruncate(sfd, 0));
			C279_E("shm_fstat", fstat(sfd, &st));
			close(sfd);
		}
		C279_E("shm_unlink", shm_unlink("/C279shm"));
		C279_E("shm_unlink2", shm_unlink("/C279shm"));
	}
	C279_E("pipe_ok", pipe(p));

	emit("c279.en.sys_getpid eq=%d", syscall(SYS_getpid) == (long)getpid());
	emit("c279.en.sys_getuid eq=%d", syscall(SYS_getuid) == (long)getuid());
	emit("c279.en.sys_geteuid eq=%d", syscall(SYS_geteuid) == (long)geteuid());
	emit("c279.en.sys_getgid eq=%d", syscall(SYS_getgid) == (long)getgid());
	emit("c279.en.sys_getegid eq=%d", syscall(SYS_getegid) == (long)getegid());
	emit("c279.en.sys_getppid eq=%d", syscall(SYS_getppid) == (long)getppid());

	emit("c279.en.mt_abs nz=%d", mach_absolute_time() != 0);
	{
		uint64_t a = mach_absolute_time();
		uint64_t c = mach_continuous_time();

		emit("c279.en.mt_cont ge=%d", c >= a);
	}
	emit("c279.en.mt_wait kr=%d", mach_wait_until(mach_absolute_time()));
	emit("c279.en.mt_switch kr=%d",
	    thread_switch(MACH_PORT_NULL, SWITCH_OPTION_NONE, 0));
	emit("c279.en.mt_switch_bad kr=%d",
	    thread_switch(MACH_PORT_NULL, 99, 0));
	emit("c279.en.mt_switch_wait kr=%d",
	    thread_switch(MACH_PORT_NULL, SWITCH_OPTION_WAIT, 1));
}

#undef C279_E

static volatile sig_atomic_t g_c284_usr1;
static volatile sig_atomic_t g_c284_blocked;

static void
c284_usr1_handler(int sig)
{
	(void)sig;
	g_c284_usr1++;
}

static void
c284_blocked_handler(int sig)
{
	sigset_t cur;

	g_c284_blocked = -1;
	if (sigprocmask(SIG_BLOCK, NULL, &cur) == 0) {
		g_c284_blocked = sigismember(&cur, sig) ? 1 : 0;
	}
}

static void
case_c284_fd(void)
{
	char buf[8], *big;
	ssize_t n;
	int fd, fd2, p[2], r, hi = 1000;
	struct rlimit rl;

	/* fd numbers above RLIMIT_NOFILE are refused, so keep the "high"
	 * fd inside this machine's limit; the host's limit is large. */
	if (getrlimit(RLIMIT_NOFILE, &rl) == 0 && rl.rlim_cur != RLIM_INFINITY &&
	    (rlim_t)hi >= rl.rlim_cur) {
		hi = (int)rl.rlim_cur - 1;
	}

	case_dir("c284_fd");
	fd = open("f", O_CREAT | O_RDWR, 0644);
	emit("c284.fd.open ok=%d", fd >= 0);
	fd2 = dup(fd);
	emit("c284.fd.dup ne=%d ge=%d", fd2 != fd, fd2 >= 0);
	r = dup2(fd, fd);
	emit("c284.fd.dup2_same eq=%d", r == fd);
	r = dup2(fd, hi);
	emit("c284.fd.dup2_hi eq=%d", r == hi);
	emit("c284.fd.getfd_hi fl=%d", fcntl(hi, F_GETFD));
	close(hi);
	errno = 0;
	r = fcntl(fd, F_DUPFD, 0);
	emit("c284.fd.dupfd0 ge3=%d errno=%d", r >= 3, errno);
	if (r >= 0) {
		close(r);
	}
	errno = 0;
	r = fcntl(fd, F_DUPFD, hi);
	emit("c284.fd.dupfd_hi ge=%d errno=%d", r >= hi, errno);
	if (r >= 0) {
		close(r);
	}
	errno = 0;
	r = dup(-1);
	emit("c284.fd.dup_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = dup2(fd, -1);
	emit("c284.fd.dup2_neg r=%d errno=%d", r, errno);
	close(fd2);
	close(fd);
	errno = 0;
	r = close(fd);
	emit("c284.fd.close_twice r=%d errno=%d", r, errno);
	errno = 0;
	n = read(fd, buf, 1);
	emit("c284.fd.read_closed n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = write(fd, buf, 1);
	emit("c284.fd.write_closed n=%ld errno=%d", (long)n, errno);

	r = pipe(p);
	emit("c284.fd.pipe r=%d", r);
	emit("c284.fd.pipe_acc rd=%d wr=%d", fcntl(p[0], F_GETFL) & O_ACCMODE,
	    fcntl(p[1], F_GETFL) & O_ACCMODE);
	errno = 0;
	n = read(p[1], buf, 1);
	emit("c284.fd.read_wr n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = write(p[0], buf, 1);
	emit("c284.fd.write_rd n=%ld errno=%d", (long)n, errno);
	fcntl(p[1], F_SETFL, O_NONBLOCK);
	errno = 0;
	n = write(p[1], buf, sizeof(buf));
	emit("c284.fd.write_small n=%ld errno=%d", (long)n, errno);
	big = malloc(65536);
	if (big == NULL) {
		emit("c284.fd.nomem");
	} else {
		memset(big, 'x', 65536);
		errno = 0;
		n = write(p[1], big, 65536);
		emit("c284.fd.fill n_gt0=%d errno=%d", n > 0, errno);
		errno = 0;
		n = write(p[1], big, 1);
		emit("c284.fd.full n=%ld errno=%d", (long)n, errno);
		close(p[1]);
		n = read(p[0], big, 65536);
		emit("c284.fd.drain n_gt0=%d", n > 0);
		do {
			n = read(p[0], big, 65536);
		} while (n > 0);
		emit("c284.fd.eof n=%ld", (long)n);
		close(p[0]);
		free(big);
	}
}

static void
case_c284_lock3(void)
{
	struct flock fl;
	fstore_t fst;
	char path[PATH_MAX];
	int fd, p[2], r, st;
	pid_t pid;

	case_dir("c284_lock3");
	fd = open("f", O_CREAT | O_RDWR, 0644);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	fl.l_len = 10;
	r = fcntl(fd, F_SETLK, &fl);
	emit("c284.lk.set r=%d", r);

	pid = fork();
	if (pid == 0) {
		struct flock cfl;
		int cfd = open("f", O_RDWR);

		memset(&cfl, 0, sizeof(cfl));
		cfl.l_type = F_WRLCK;
		cfl.l_whence = SEEK_SET;
		cfl.l_len = 10;
		errno = 0;
		_exit(fcntl(cfd, F_SETLK, &cfl) == -1 ? errno : 0);
	}
	waitpid(pid, &st, 0);
	emit("c284.lk.child_setlk errno=%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);

	pid = fork();
	if (pid == 0) {
		struct flock cfl;
		int cfd = open("f", O_RDWR);
		int code = 0;

		memset(&cfl, 0, sizeof(cfl));
		cfl.l_type = F_WRLCK;
		cfl.l_whence = SEEK_SET;
		cfl.l_len = 10;
		if (fcntl(cfd, F_GETLK, &cfl) == 0) {
			code = cfl.l_type == F_WRLCK ? (cfl.l_pid > 0 ? 1 : 2) : 3;
		}
		_exit(code);
	}
	waitpid(pid, &st, 0);
	emit("c284.lk.child_getlk seen=%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);

	pid = fork();
	if (pid == 0) {
		struct flock cfl;
		struct timespec t0, t1;
		int cfd = open("f", O_RDWR);
		int e, rr;
		long ms;

		alarm(5);
		memset(&cfl, 0, sizeof(cfl));
		cfl.l_type = F_WRLCK;
		cfl.l_whence = SEEK_SET;
		cfl.l_len = 10;
		clock_gettime(CLOCK_MONOTONIC, &t0);
		errno = 0;
		rr = fcntl(cfd, F_SETLKW, &cfl);
		e = errno;
		clock_gettime(CLOCK_MONOTONIC, &t1);
		ms = (t1.tv_sec - t0.tv_sec) * 1000 +
		    (t1.tv_nsec - t0.tv_nsec) / 1000000;
		_exit(rr == 0 ? (ms >= 100 ? 1 : 2) : (e == EDEADLK ? 3 : 4));
	}
	usleep(200000);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_UNLCK;
	fl.l_whence = SEEK_SET;
	fl.l_len = 10;
	fcntl(fd, F_SETLK, &fl);
	waitpid(pid, &st, 0);
	emit("c284.lk.setlkw code=%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);

	r = flock(fd, LOCK_EX);
	emit("c284.lk.flock_ex r=%d", r);
	pid = fork();
	if (pid == 0) {
		int cfd = open("f", O_RDWR);

		errno = 0;
		_exit(flock(cfd, LOCK_EX | LOCK_NB) == -1 ? errno : 0);
	}
	waitpid(pid, &st, 0);
	emit("c284.lk.flock_conflict errno=%d", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	flock(fd, LOCK_UN);

	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	fl.l_len = 10;
	errno = 0;
	r = fcntl(fd, F_OFD_SETLK, &fl);
	emit("c284.lk.ofd_set r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_OFD_GETLK, &fl);
	emit("c284.lk.ofd_get r=%d type=%d errno=%d", r, fl.l_type, errno);
	if (r == 0 && fl.l_type != F_UNLCK) {
		fl.l_type = F_UNLCK;
		fcntl(fd, F_OFD_SETLK, &fl);
	}
	close(fd);

	pipe(p);
	errno = 0;
	r = fcntl(p[0], F_FULLFSYNC);
	emit("c284.lk.fullfsync_pipe r=%d errno=%d", r, errno);
	memset(path, 0, sizeof(path));
	errno = 0;
	r = fcntl(p[0], F_GETPATH, path);
	emit("c284.lk.getpath_pipe r=%d errno=%d", r, errno);
	memset(&fst, 0, sizeof(fst));
	fst.fst_flags = F_ALLOCATECONTIG;
	fst.fst_posmode = F_PEOFPOSMODE;
	fst.fst_length = 4096;
	errno = 0;
	r = fcntl(p[0], F_PREALLOCATE, &fst);
	emit("c284.lk.prealloc_pipe r=%d errno=%d", r, errno);
	emit("c284.lk.nosigpipe get=%d", fcntl(p[0], F_GETNOSIGPIPE));
	r = fcntl(p[0], F_SETNOSIGPIPE, 1);
	emit("c284.lk.nosigpipe set=%d get=%d", r, fcntl(p[0], F_GETNOSIGPIPE));
	close(p[0]);
	close(p[1]);
}

static void
case_c284_mm2(void)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);
	size_t len = 4 * pg;
	char *p, *q, *f;
	char vec[8];
	int fd, r;

	case_dir("c284_mm2");
	if (pg < 4096 || pg > 65536) {
		emit("c284.mm.bad_pagesize");
		return;
	}
	p = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	emit("c284.mm.anon mapped=%d", p != MAP_FAILED);
	if (p == MAP_FAILED) {
		return;
	}
	p[0] = 'a';
	emit("c284.mm.seq r=%d", madvise(p, len, MADV_SEQUENTIAL));
	emit("c284.mm.rand r=%d", madvise(p, len, MADV_RANDOM));
	emit("c284.mm.norm r=%d", madvise(p, len, MADV_NORMAL));
	errno = 0;
	q = mmap(NULL, pg, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE | MAP_NORESERVE, -1, 0);
	emit("c284.mm.norsv ok=%d errno=%d", q != MAP_FAILED, errno);
	if (q != MAP_FAILED) {
		munmap(q, pg);
	}
	errno = 0;
	q = mmap(NULL, pg, PROT_READ, MAP_PRIVATE, -1, 0);
	emit("c284.mm.fd_m1 failed=%d errno=%d", q == MAP_FAILED, errno);
	if (q != MAP_FAILED) {
		munmap(q, pg);
	}
	errno = 0;
	q = mmap(NULL, pg, PROT_READ, MAP_PRIVATE, 9999, 0);
	emit("c284.mm.fd_bad failed=%d errno=%d", q == MAP_FAILED, errno);
	if (q != MAP_FAILED) {
		munmap(q, pg);
	}
	r = mprotect(p, pg, PROT_NONE);
	emit("c284.mm.prot_none r=%d", r);
	errno = 0;
	r = mincore(p, pg, vec);
	emit("c284.mm.mincore_none r=%d errno=%d", r, errno);
	errno = 0;
	r = mincore(p, 0, vec);
	emit("c284.mm.mincore_len0 r=%d errno=%d", r, errno);
	r = mprotect(p, pg, PROT_READ | PROT_WRITE);
	emit("c284.mm.prot_rw r=%d", r);
	p[0] = 'b';
	fd = open("f", O_CREAT | O_RDWR, 0644);
	write_file("f", "hello", 0644);
	f = mmap(NULL, pg, PROT_READ, MAP_SHARED, fd, 0);
	emit("c284.mm.file first=%c", f != MAP_FAILED ? f[0] : '?');
	if (f != MAP_FAILED) {
		r = madvise(f, pg, MADV_DONTNEED);
		emit("c284.mm.file_dontneed r=%d first=%c", r, f[0]);
		munmap(f, pg);
	}
	close(fd);
	errno = 0;
	r = msync(p, pg, MS_INVALIDATE);
	emit("c284.mm.msync_inval r=%d errno=%d", r, errno);
	munmap(p, len);
}

static void
case_c284_sigt(void)
{
	struct sigaction sa, got;
	sigset_t set, old, pend;
	int sig, r;

	case_dir("c284_sigt");
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	r = sigprocmask(SIG_BLOCK, &set, &old);
	emit("c284.sg.block r=%d", r);
	raise(SIGUSR1);
	sigemptyset(&pend);
	sigpending(&pend);
	emit("c284.sg.pending has=%d", sigismember(&pend, SIGUSR1));
	pthread_kill(pthread_self(), SIGUSR1);
	sigemptyset(&pend);
	sigpending(&pend);
	emit("c284.sg.pthread_kill has=%d", sigismember(&pend, SIGUSR1));
	sig = 0;
	r = sigwait(&set, &sig);
	emit("c284.sg.wait r=%d sig=%d", r, sig);
	sigemptyset(&pend);
	sigpending(&pend);
	emit("c284.sg.after_wait has=%d", sigismember(&pend, SIGUSR1));
	raise(SIGUSR1);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c284_usr1_handler;
	sigaction(SIGUSR1, &sa, NULL);
	g_c284_usr1 = 0;
	errno = 0;
	r = sigsuspend(&old);
	emit("c284.sg.suspend r=%d errno=%d handled=%d", r, errno,
	    (int)g_c284_usr1);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c284_blocked_handler;
	sa.sa_flags = SA_NODEFER;
	sigaction(SIGUSR2, &sa, NULL);
	g_c284_blocked = -1;
	raise(SIGUSR2);
	emit("c284.sg.nodefer blocked_in_handler=%d", (int)g_c284_blocked);
	sa.sa_flags = 0;
	sigaction(SIGUSR2, &sa, NULL);
	g_c284_blocked = -1;
	raise(SIGUSR2);
	emit("c284.sg.defer blocked_in_handler=%d", (int)g_c284_blocked);
	{
		void (*prev)(int) = signal(SIGUSR2, SIG_IGN);

		emit("c284.sg.signal_prev_handler=%d", prev == c284_blocked_handler);
		prev = signal(SIGUSR2, SIG_DFL);
		emit("c284.sg.signal_prev_ign=%d", prev == SIG_IGN);
	}
	memset(&got, 0, sizeof(got));
	r = sigaction(SIGUSR1, NULL, &got);
	emit("c284.sg.get_only r=%d handler=%d", r,
	    got.sa_handler == c284_usr1_handler);
	errno = 0;
	r = sigaction(999, NULL, &got);
	emit("c284.sg.bad_sig r=%d errno=%d", r, errno);
	sigprocmask(SIG_SETMASK, &old, NULL);
}

static void
case_c284_spawn(void)
{
	posix_spawn_file_actions_t fa;
	char exe[PATH_MAX];
	uint32_t sz = sizeof(exe);
	char *argv_ok[3] = { exe, "--child-ok", NULL };
	char *argv_fd4[4] = { exe, "--child-fdopen", "4", NULL };
	char *argv_fd3[4] = { exe, "--child-fdopen", "3", NULL };
	pid_t pid;
	int r, r2, fd, code;

	case_dir("c284_spawn");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("c284.sp.noexe");
		return;
	}
	code = c279_spawn_exit(exe, argv_ok, NULL, NULL);
	emit("c284.sp.basic code=%d", code);
	errno = 0;
	r = posix_spawn(&pid, "C284nosuch", NULL, NULL, argv_ok, environ);
	emit("c284.sp.missing r=%d errno=%d", r, errno);
	{
		char *argvp[3] = { "C284nosuch", "--child-ok", NULL };

		errno = 0;
		r = posix_spawnp(&pid, "C284nosuch", NULL, NULL, argvp,
		    environ);
		emit("c284.sp.spawnp_missing r=%d errno=%d", r, errno);
	}
	write_file("data", "x", 0644);
	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_addopen(&fa, 3, "data", O_RDWR, 0);
	r2 = posix_spawn_file_actions_adddup2(&fa, 3, 4);
	code = c279_spawn_exit(exe, argv_fd4, &fa, NULL);
	emit("c284.sp.open_dup2 add=%d dup=%d code=%d ok=%d", r, r2, code,
	    code == 0);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawn_file_actions_init(&fa);
	fd = open("data", O_RDWR);
	r = posix_spawn_file_actions_adddup2(&fa, fd, 3);
	r2 = posix_spawn_file_actions_addclose(&fa, 3);
	code = c279_spawn_exit(exe, argv_fd3, &fa, NULL);
	emit("c284.sp.dup2_close dup=%d close=%d code=%d closed=%d", r, r2,
	    code, code != 0);
	posix_spawn_file_actions_destroy(&fa);
	close(fd);
	posix_spawn_file_actions_init(&fa);
	fd = open("data", O_RDWR);
	{
		int src = fcntl(fd, F_DUPFD, 50);

		r = posix_spawn_file_actions_addclose(&fa, 3);
		r2 = posix_spawn_file_actions_adddup2(&fa, src, 3);
		code = c279_spawn_exit(exe, argv_fd3, &fa, NULL);
		emit("c284.sp.close_dup2 close=%d dup=%d code=%d ok=%d", r, r2,
		    code, code == 0);
		close(src);
	}
	posix_spawn_file_actions_destroy(&fa);
	close(fd);
	posix_spawn_file_actions_init(&fa);
	fd = open("data", O_RDWR);
	errno = 0;
	r = posix_spawn_file_actions_adddup2(&fa, fd, fd);
	emit("c284.sp.dup2_same r=%d errno=%d", r, errno);
	posix_spawn_file_actions_destroy(&fa);
	close(fd);
	mkdir("sub", 0700);
	write_file("sub/inner", "x", 0644);
	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_addchdir(&fa, "sub");
	r2 = posix_spawn_file_actions_addopen(&fa, 3, "inner", O_RDONLY, 0);
	code = c279_spawn_exit(exe, argv_fd3, &fa, NULL);
	emit("c284.sp.chdir_open chdir=%d open=%d code=%d ok=%d", r, r2, code,
	    code == 0);
	posix_spawn_file_actions_destroy(&fa);
}

static void
case_c284_sem(void)
{
	sem_t *s;
	struct timespec ts;
	struct sigaction sa;
	int (*stw)(sem_t *, const struct timespec *);
	int r, st;
	pid_t pid;

	case_dir("c284_sem");
	stw = (int (*)(sem_t *, const struct timespec *))sym("sem_timedwait");
	emit("c284.sem.timedwait_present present=%d", stw != NULL);
	sem_unlink("/c284sem");
	errno = 0;
	s = sem_open("/c284sem", O_CREAT | O_EXCL, 0644, 2);
	emit("c284.sem.open ok=%d errno=%d", s != SEM_FAILED, errno);
	if (s == SEM_FAILED) {
		return;
	}
	errno = 0;
	r = sem_trywait(s);
	emit("c284.sem.trywait r=%d errno=%d", r, errno);
	errno = 0;
	r = sem_trywait(s);
	emit("c284.sem.trywait2 r=%d errno=%d", r, errno);
	errno = 0;
	r = sem_trywait(s);
	emit("c284.sem.trywait_empty r=%d errno=%d", r, errno);
	r = sem_post(s);
	emit("c284.sem.post r=%d", r);
	if (stw != NULL) {
		clock_gettime(CLOCK_REALTIME, &ts);
		ts.tv_sec += 1;
		errno = 0;
		r = stw(s, &ts);
		emit("c284.sem.timedwait_ok r=%d errno=%d", r, errno);
		clock_gettime(CLOCK_REALTIME, &ts);
		ts.tv_nsec += 20000000;
		if (ts.tv_nsec >= 1000000000) {
			ts.tv_sec++;
			ts.tv_nsec -= 1000000000;
		}
		errno = 0;
		r = stw(s, &ts);
		emit("c284.sem.timedwait_to r=%d errno=%d", r, errno);
		ts.tv_nsec = 1000000001;
		errno = 0;
		r = stw(s, &ts);
		emit("c284.sem.timedwait_einval r=%d errno=%d", r, errno);
	}
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c284_usr1_handler;
	sigaction(SIGALRM, &sa, NULL);
	while (sem_trywait(s) == 0) {
		/* drain to zero before the EINTR check */
	}
	pid = fork();
	if (pid == 0) {
		int i;

		for (i = 0; i < 40; i++) {
			usleep(10000);
			kill(getppid(), SIGALRM);
		}
		_exit(0);
	}
	errno = 0;
	r = sem_wait(s);
	emit("c284.sem.wait_intr r=%d errno=%d", r, errno);
	kill(pid, SIGKILL);
	waitpid(pid, &st, 0);
	pid = fork();
	if (pid == 0) {
		usleep(50000);
		sem_post(s);
		_exit(0);
	}
	errno = 0;
	r = sem_wait(s);
	emit("c284.sem.child_post r=%d errno=%d", r, errno);
	waitpid(pid, &st, 0);
	sem_close(s);
	sem_unlink("/c284sem");
}

static void
case_c295_fd2(void)
{
	char buf[8];
	struct iovec iov[2];
	ssize_t n;
	int p[2], q[2], fd, r;

	case_dir("c295_fd2");
	r = pipe(p);
	emit("c295.fd.pipe r=%d", r);
	r = fcntl(p[0], F_SETFD, FD_CLOEXEC);
	emit("c295.fd.setfd r=%d cloexec=%d", r,
	    !!(fcntl(p[0], F_GETFD) & FD_CLOEXEC));
	errno = 0;
	fd = fcntl(p[1], F_DUPFD_CLOEXEC, 10);
	emit("c295.fd.dupfd_cloexec ge=%d errno=%d cloexec=%d", fd >= 10,
	    errno, fd >= 0 ? !!(fcntl(fd, F_GETFD) & FD_CLOEXEC) : -1);
	if (fd >= 0) {
		close(fd);
	}
	errno = 0;
	r = dup2(p[1], 9);
	emit("c295.fd.dup2_to9 eq=%d errno=%d", r == 9, errno);
	if (r == 9) {
		close(9);
	}
	iov[0].iov_base = buf;
	iov[0].iov_len = 4;
	iov[1].iov_base = buf;
	iov[1].iov_len = 4;
	n = writev(p[1], iov, 2);
	emit("c295.fd.writev2 n=%ld", (long)n);
	errno = 0;
	n = readv(p[0], iov, 0);
	emit("c295.fd.readv0 n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = writev(p[1], iov, 0);
	emit("c295.fd.writev0 n=%ld errno=%d", (long)n, errno);
	n = read(p[0], buf, sizeof(buf));
	emit("c295.fd.read8 n=%ld", (long)n);
	n = write(p[1], buf, 0);
	emit("c295.fd.write0 n=%ld", (long)n);
	n = read(p[0], buf, 0);
	emit("c295.fd.read0 n=%ld", (long)n);
	emit("c295.fd.getown wr=%d rd=%d", fcntl(p[1], F_GETOWN),
	    fcntl(p[0], F_GETOWN));
	{
		void (*old)(int) = signal(SIGPIPE, SIG_IGN);

		close(p[0]);
		errno = 0;
		n = write(p[1], "x", 1);
		emit("c295.fd.epipe n=%ld errno=%d", (long)n, errno);
		signal(SIGPIPE, old);
	}
	close(p[1]);
	r = pipe(q);
	fcntl(q[0], F_SETFL, O_NONBLOCK);
	emit("c295.fd.nb rd=%d wr=%d", !!(fcntl(q[0], F_GETFL) & O_NONBLOCK),
	    !!(fcntl(q[1], F_GETFL) & O_NONBLOCK));
	errno = 0;
	n = read(q[0], buf, sizeof(buf));
	emit("c295.fd.nb_empty n=%ld errno=%d", (long)n, errno);
	errno = 0;
	r = dup2(q[1], q[0]);
	emit("c295.fd.dup2_over eq=%d errno=%d", r == q[0], errno);
	errno = 0;
	n = read(q[0], buf, sizeof(buf));
	emit("c295.fd.read_over n=%ld errno=%d", (long)n, errno);
	close(q[0]);
	close(q[1]);
}

static void
case_c295_fcntl2(void)
{
	char path[PATH_MAX];
	struct flock fl;
	struct fstore fst;
	struct radvisory ra;
	int fd, fd2, r;

	case_dir("c295_fcntl2");
	fd = open("f", O_CREAT | O_RDWR, 0644);
	write(fd, "hello", 5);
	errno = 0;
	memset(path, 0, sizeof(path));
	r = fcntl(fd, F_GETPATH, path);
	emit("c295.fc.getpath_file r=%d errno=%d named=%d", r, errno,
	    r == 0 && strstr(path, "f") != NULL);
	errno = 0;
	r = fcntl(fd, F_FULLFSYNC);
	emit("c295.fc.fullfsync_file r=%d errno=%d", r, errno);
	memset(&fst, 0, sizeof(fst));
	fst.fst_flags = F_ALLOCATEALL;
	fst.fst_posmode = F_PEOFPOSMODE;
	fst.fst_length = 65536;
	errno = 0;
	r = fcntl(fd, F_PREALLOCATE, &fst);
	emit("c295.fc.prealloc r=%d errno=%d bytes_ge=%d", r, errno,
	    fst.fst_bytesalloc >= 4096);
	memset(&ra, 0, sizeof(ra));
	ra.ra_offset = 0;
	ra.ra_count = 5;
	errno = 0;
	r = fcntl(fd, F_RDADVISE, &ra);
	emit("c295.fc.rdadvise_file r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_NOCACHE, 1);
	emit("c295.fc.nocache_set r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_NOCACHE, 1);
	emit("c295.fc.nocache_get r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_GETNOSIGPIPE);
	emit("c295.fc.nosigpipe_file r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_GETPROTECTIONCLASS);
	emit("c295.fc.protclass_get r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_SETPROTECTIONCLASS, 0);
	emit("c295.fc.protclass_set_bad r=%d errno=%d", r, errno);
	memset(&fl, 0, sizeof(fl));
	fl.l_type = F_WRLCK;
	fl.l_whence = SEEK_SET;
	fl.l_start = 0;
	fl.l_len = 4;
	errno = 0;
	r = fcntl(fd, F_GETLK, &fl);
	emit("c295.fc.getlk_free r=%d errno=%d type=%d", r, errno, fl.l_type);
	errno = 0;
	r = fcntl(fd, F_SETLK, &fl);
	emit("c295.fc.setlk_wr r=%d errno=%d", r, errno);
	fl.l_type = F_UNLCK;
	r = fcntl(fd, F_GETLK, &fl);
	emit("c295.fc.getlk_own_same r=%d type=%d", r, fl.l_type);
	fd2 = dup(fd);
	fl.l_type = F_UNLCK;
	r = fcntl(fd2, F_GETLK, &fl);
	emit("c295.fc.getlk_own_dup r=%d type=%d pid_pos=%d", r, fl.l_type,
	    fl.l_pid > 0);
	close(fd2);
	{
		int ro = open("f", O_RDONLY);
		struct flock rl;

		memset(&rl, 0, sizeof(rl));
		rl.l_type = F_RDLCK;
		rl.l_whence = SEEK_SET;
		rl.l_start = 8;
		rl.l_len = 1;
		errno = 0;
		r = fcntl(ro, F_SETLK, &rl);
		emit("c295.fc.setlk_rd_rdonly r=%d errno=%d", r, errno);
		close(ro);
	}
	errno = 0;
	r = fcntl(-1, F_GETPATH, path);
	emit("c295.fc.getpath_bad r=%d errno=%d", r, errno);
	close(fd);
	fd = open(".", O_RDONLY);
	errno = 0;
	memset(path, 0, sizeof(path));
	r = fcntl(fd, F_GETPATH, path);
	emit("c295.fc.getpath_dir r=%d errno=%d abs=%d", r, errno,
	    r == 0 && path[0] == '/');
	close(fd);
}

static void
case_c295_mm3(void)
{
	char *p, vec[8];
	long ps = sysconf(_SC_PAGESIZE);
	int fd, r;

	case_dir("c295_mm3");
	errno = 0;
	p = mmap(NULL, (size_t)ps, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANON, -1, 1);
	emit("c295.mm.offset1 mapped=%d errno=%d", p != MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		munmap(p, (size_t)ps);
	}
	errno = 0;
	p = mmap(NULL, 0, PROT_READ, MAP_PRIVATE | MAP_ANON, -1, 0);
	emit("c295.mm.len0 mapped=%d errno=%d", p != MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		munmap(p, 0);
	}
	errno = 0;
	p = mmap(NULL, (size_t)ps, PROT_READ | PROT_WRITE,
	    MAP_SHARED | MAP_ANON, -1, 0);
	emit("c295.mm.shared_anon mapped=%d errno=%d", p != MAP_FAILED,
	    errno);
	if (p != MAP_FAILED) {
		memset(p, 'a', 64);
		errno = 0;
		r = msync(p, (size_t)ps, MS_ASYNC);
		emit("c295.mm.msync_async r=%d errno=%d", r, errno);
		errno = 0;
		r = madvise(p, (size_t)ps, MADV_FREE_REUSABLE);
		emit("c295.mm.madv_freereuse r=%d errno=%d", r, errno);
		errno = 0;
		r = madvise(p, (size_t)ps, MADV_PAGEOUT);
		emit("c295.mm.madv_pagout_anon r=%d errno=%d", r, errno);
		errno = 0;
		r = mprotect(p, (size_t)ps, PROT_NONE);
		emit("c295.mm.prot_none r=%d errno=%d", r, errno);
		memset(vec, 0, sizeof(vec));
		errno = 0;
		r = mincore(p, (size_t)ps, vec);
		emit("c295.mm.mincore_none r=%d errno=%d in=%d", r, errno,
		    r == 0 ? (vec[0] & 1) : -1);
		errno = 0;
		r = mprotect(p, (size_t)ps, PROT_READ | PROT_WRITE);
		emit("c295.mm.prot_rw r=%d errno=%d", r, errno);
		munmap(p, (size_t)ps);
	}
	fd = open("mf", O_CREAT | O_RDWR | O_TRUNC, 0644);
	write(fd, "0123456789abcdef", 16);
	p = mmap(NULL, (size_t)ps, PROT_READ, MAP_SHARED, fd, 0);
	emit("c295.mm.file mapped=%d", p != MAP_FAILED);
	if (p != MAP_FAILED) {
		errno = 0;
		r = madvise(p, (size_t)ps, MADV_WILLNEED);
		emit("c295.mm.madv_willneed r=%d errno=%d", r, errno);
		errno = 0;
		r = madvise(p, (size_t)ps, MADV_PAGEOUT);
		emit("c295.mm.madv_pagout_file r=%d errno=%d", r, errno);
		errno = 0;
		r = msync(p, (size_t)ps, MS_SYNC);
		emit("c295.mm.msync_sync_rdonly r=%d errno=%d", r, errno);
		errno = 0;
		r = msync(p + 1, 1, MS_SYNC);
		emit("c295.mm.msync_unaligned r=%d errno=%d", r, errno);
		munmap(p, (size_t)ps);
	}
	close(fd);
	unlink("mf");
}

static void
case_c295_aio3(void)
{
	struct aiocb cb;
	struct aiocb *list[2];
	char buf[16];
	int fd, r;

	case_dir("c295_aio3");
	fd = open("af", O_CREAT | O_RDWR | O_TRUNC, 0644);
	write(fd, "abcdefgh", 8);
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = buf;
	cb.aio_nbytes = 4;
	cb.aio_offset = 0;
	errno = 0;
	r = aio_read(&cb);
	emit("c295.aio.read r=%d errno=%d", r, errno);
	list[0] = &cb;
	list[1] = NULL;
	r = aio_suspend((const struct aiocb *const *)list, 1, NULL);
	emit("c295.aio.suspend r=%d err=%d ret=%ld",
	    r, aio_error(&cb), (long)aio_return(&cb));
	errno = 0;
	r = (int)aio_return(&cb);
	emit("c295.aio.ret_again r=%d errno=%d", r, errno);
	errno = 0;
	r = aio_cancel(fd, &cb);
	emit("c295.aio.cancel_done r=%d errno=%d", r, errno);
	errno = 0;
	r = aio_cancel(fd, NULL);
	emit("c295.aio.cancel_all r=%d errno=%d", r, errno);
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	errno = 0;
	r = aio_error(&cb);
	emit("c295.aio.err_zeroed r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)aio_return(&cb);
	emit("c295.aio.ret_zeroed r=%d errno=%d", r, errno);
	errno = 0;
	r = lio_listio(LIO_WAIT, NULL, 0, NULL);
	emit("c295.aio.lio_null r=%d errno=%d", r, errno);
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = buf;
	cb.aio_nbytes = 2;
	cb.aio_offset = 2;
	errno = 0;
	r = aio_write(&cb);
	emit("c295.aio.write r=%d errno=%d", r, errno);
	list[0] = &cb;
	r = aio_suspend((const struct aiocb *const *)list, 1, NULL);
	emit("c295.aio.write_wait r=%d err=%d ret=%ld",
	    r, aio_error(&cb), (long)aio_return(&cb));
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	errno = 0;
	r = aio_fsync(O_SYNC, &cb);
	emit("c295.aio.fsync r=%d errno=%d", r, errno);
	if (r == 0) {
		list[0] = &cb;
		r = aio_suspend((const struct aiocb *const *)list, 1, NULL);
		emit("c295.aio.fsync_wait r=%d err=%d", r, aio_error(&cb));
	}
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = 999;
	cb.aio_buf = buf;
	cb.aio_nbytes = 1;
	errno = 0;
	r = aio_read(&cb);
	emit("c295.aio.read_badfd r=%d errno=%d", r, errno);
	if (r == 0) {
		list[0] = &cb;
		r = aio_suspend((const struct aiocb *const *)list, 1, NULL);
		emit("c295.aio.read_badfd_wait r=%d err=%d", r,
		    aio_error(&cb));
	}
	close(fd);
	unlink("af");
}

static volatile sig_atomic_t g_c295_hit;

static void
c295_hit_handler(int sig)
{
	g_c295_hit++;
}

static void
case_c295_sig8(void)
{
	struct sigaction sa, got;
	sigset_t set, two, old, cur, pend;
	struct itimerval it, oldit;
	struct timespec ts, rem;
	stack_t ss, gs;
	int r, sig;

	case_dir("c295_sig8");
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	errno = 0;
	r = sigprocmask(SIG_BLOCK, &set, &old);
	emit("c295.sg.block r=%d errno=%d old_has=%d", r, errno,
	    sigismember(&old, SIGUSR1));
	sigprocmask(SIG_BLOCK, NULL, &cur);
	emit("c295.sg.cur has=%d", sigismember(&cur, SIGUSR1));
	raise(SIGUSR1);
	sigpending(&pend);
	emit("c295.sg.pending has=%d", sigismember(&pend, SIGUSR1));
	sig = 0;
	r = sigwait(&set, &sig);
	emit("c295.sg.wait r=%d sig_usr1=%d", r, sig == SIGUSR1);
	sigpending(&pend);
	emit("c295.sg.after has=%d", sigismember(&pend, SIGUSR1));
	sigemptyset(&two);
	sigaddset(&two, SIGUSR1);
	sigaddset(&two, SIGUSR2);
	sigprocmask(SIG_BLOCK, &two, NULL);
	raise(SIGUSR1);
	raise(SIGUSR2);
	sig = 0;
	r = sigwait(&two, &sig);
	sigpending(&pend);
	emit("c295.sg.two r=%d got_usr=%d left_usr1=%d left_usr2=%d", r,
	    sig == SIGUSR1 || sig == SIGUSR2,
	    sigismember(&pend, SIGUSR1), sigismember(&pend, SIGUSR2));
	sig = 0;
	r = sigwait(&two, &sig);
	sigpending(&pend);
	emit("c295.sg.two2 r=%d left_any=%d", r,
	    sigismember(&pend, SIGUSR1) || sigismember(&pend, SIGUSR2));
	sigprocmask(SIG_UNBLOCK, &two, NULL);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c295_hit_handler;
	sa.sa_flags = SA_RESETHAND;
	sigaction(SIGUSR2, &sa, NULL);
	raise(SIGUSR2);
	sigaction(SIGUSR2, NULL, &got);
	emit("c295.sg.resethand dfl=%d", got.sa_handler == SIG_DFL);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c295_hit_handler;
	sigaction(SIGUSR2, &sa, NULL);
	raise(SIGUSR2);
	sigaction(SIGUSR2, NULL, &got);
	emit("c295.sg.keep handler=%d hits_gt0=%d", got.sa_handler ==
	    c295_hit_handler, (int)g_c295_hit > 0);
	ss.ss_sp = malloc(SIGSTKSZ);
	ss.ss_size = SIGSTKSZ;
	ss.ss_flags = 0;
	errno = 0;
	r = sigaltstack(&ss, NULL);
	emit("c295.sg.altstack_set r=%d errno=%d", r, errno);
	errno = 0;
	r = sigaltstack(NULL, &gs);
	emit("c295.sg.altstack_get r=%d errno=%d enabled=%d size_gt0=%d", r,
	    errno, !(gs.ss_flags & SS_DISABLE), gs.ss_size > 0);
	ss.ss_flags = SS_DISABLE;
	sigaltstack(&ss, NULL);
	sigaltstack(NULL, &gs);
	emit("c295.sg.altstack_off disabled=%d", !!(gs.ss_flags & SS_DISABLE));
	errno = 0;
	r = kill(0, 0);
	emit("c295.sg.kill0 r=%d errno=%d", r, errno);
	errno = 0;
	r = kill(getpid(), 0);
	emit("c295.sg.kill_self r=%d errno=%d", r, errno);
	errno = 0;
	r = kill(-getpgrp(), 0);
	emit("c295.sg.kill_pgrp r=%d errno=%d", r, errno);
	errno = 0;
	r = kill(getpid(), -1);
	emit("c295.sg.kill_badsig r=%d errno=%d", r, errno);
	errno = 0;
	r = sigaction(999, NULL, &got);
	emit("c295.sg.bad_sig r=%d errno=%d", r, errno);
	sigemptyset(&cur);
	r = sigdelset(&cur, SIGUSR1);
	emit("c295.sg.delset r=%d", r);
	r = sigismember(&cur, 999);
	emit("c295.sg.ismember_bad r=%d", r);
	{
		void (*prev)(int);

		g_c295_hit = 0;
		prev = signal(SIGUSR2, c295_hit_handler);
		emit("c295.sg.signal_prev dfl=%d", prev == SIG_DFL);
		raise(SIGUSR2);
		emit("c295.sg.signal_hit hits_gt0=%d", (int)g_c295_hit > 0);
		signal(SIGUSR2, prev);
	}
	sigprocmask(SIG_SETMASK, &old, NULL);
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = c295_hit_handler;
	sigaction(SIGALRM, &sa, NULL);
	memset(&it, 0, sizeof(it));
	it.it_value.tv_usec = 100000;
	setitimer(ITIMER_REAL, &it, &oldit);
	ts.tv_sec = 0;
	ts.tv_nsec = 500000000;
	g_c295_hit = 0;
	errno = 0;
	r = nanosleep(&ts, &rem);
	emit("c295.sg.nanosleep_eintr r=%d errno=%d hit=%d rem_lt=%d", r,
	    errno, (int)g_c295_hit > 0,
	    rem.tv_sec == 0 && rem.tv_nsec < 500000000);
	memset(&it, 0, sizeof(it));
	setitimer(ITIMER_REAL, &it, NULL);
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	emit("c295.sg.nanosleep_zero r=%d", nanosleep(&ts, NULL));
}

static void
case_c295_clock5(void)
{
	clockid_t ids[] = { CLOCK_REALTIME, CLOCK_MONOTONIC,
	    CLOCK_MONOTONIC_RAW, CLOCK_UPTIME_RAW, CLOCK_PROCESS_CPUTIME_ID,
	    CLOCK_THREAD_CPUTIME_ID };
	struct timespec t, t2, res;
	struct itimerval it, got;
	struct timeval tv;
	mach_timebase_info_data_t tb;
	int i, r;
	time_t now;
	uint64_t a, b;

	for (i = 0; i < 6; i++) {
		r = clock_gettime(ids[i], &t);
		int rr = clock_getres(ids[i], &res);

		emit("c295.ck[%d] get=%d nonneg=%d res=%d ok=%d", i, r,
		    t.tv_sec >= 0 && t.tv_nsec >= 0, rr,
		    rr == 0 && res.tv_nsec > 0 && res.tv_nsec < 1000000000);
	}
	errno = 0;
	r = clock_gettime((clockid_t)-5, &t);
	emit("c295.ck.bad r=%d errno=%d", r, errno);
	errno = 0;
	r = clock_getres((clockid_t)-5, &res);
	emit("c295.ck.badres r=%d errno=%d", r, errno);
	r = clock_gettime(CLOCK_MONOTONIC, &t);
	usleep(2000);
	r = clock_gettime(CLOCK_MONOTONIC, &t2);
	emit("c295.ck.mono_incr le=%d", t.tv_sec < t2.tv_sec ||
	    (t.tv_sec == t2.tv_sec && t.tv_nsec <= t2.tv_nsec));
	r = mach_timebase_info(&tb);
	a = mach_absolute_time();
	b = mach_absolute_time();
	emit("c295.ck.timebase r=%d numer_gt0=%d denom_gt0=%d mono=%d", r,
	    tb.numer > 0, tb.denom > 0, b >= a);
	emit("c295.ck.wait_now kr=%d", mach_wait_until(mach_absolute_time()));
	gettimeofday(&tv, NULL);
	now = time(NULL);
	emit("c295.ck.tod sec_close=%d usec_ok=%d",
	    tv.tv_sec == now || tv.tv_sec == now - 1 || tv.tv_sec == now + 1,
	    tv.tv_usec >= 0 && tv.tv_usec < 1000000);
	memset(&it, 0, sizeof(it));
	it.it_value.tv_usec = 30000;
	it.it_interval.tv_usec = 20000;
	errno = 0;
	r = setitimer(ITIMER_REAL, &it, NULL);
	emit("c295.ck.setitimer_real r=%d errno=%d", r, errno);
	memset(&got, 0, sizeof(got));
	r = getitimer(ITIMER_REAL, &got);
	emit("c295.ck.getitimer_real r=%d v_gt0=%d iv_gt0=%d", r,
	    got.it_value.tv_sec > 0 || got.it_value.tv_usec > 0,
	    got.it_interval.tv_sec > 0 || got.it_interval.tv_usec > 0);
	memset(&it, 0, sizeof(it));
	setitimer(ITIMER_REAL, &it, NULL);
	memset(&it, 0, sizeof(it));
	it.it_value.tv_usec = 10000;
	errno = 0;
	r = setitimer(ITIMER_VIRTUAL, &it, NULL);
	emit("c295.ck.setitimer_virt r=%d errno=%d", r, errno);
	memset(&it, 0, sizeof(it));
	setitimer(ITIMER_VIRTUAL, &it, NULL);
	errno = 0;
	r = setitimer(99, &it, NULL);
	emit("c295.ck.setitimer_bad r=%d errno=%d", r, errno);
}

static void
case_c295_sem2(void)
{
	sem_t *s;
	char *p, *q;
	int fd, r, v;

	case_dir("c295_sem2");
	sem_unlink("/c295sem");
	errno = 0;
	s = sem_open("/c295sem", O_CREAT | O_EXCL, 0600, 0);
	emit("c295.sem.open ok=%d errno=%d", s != SEM_FAILED, errno);
	if (s == SEM_FAILED) {
		return;
	}
	errno = 0;
	r = sem_trywait(s);
	emit("c295.sem.try0 r=%d errno=%d", r, errno);
	r = sem_post(s);
	emit("c295.sem.post r=%d", r);
	r = sem_trywait(s);
	emit("c295.sem.try1 r=%d", r);
	errno = 0;
	v = -1;
	r = sem_getvalue(s, &v);
	emit("c295.sem.getvalue r=%d errno=%d v=%d", r, errno,
	    r == 0 ? v : -2);
	errno = 0;
	s = sem_open("/c295sem", O_CREAT | O_EXCL, 0600, 0);
	emit("c295.sem.open_exist fail=%d errno=%d", s == SEM_FAILED, errno);
	errno = 0;
	s = sem_open("/c295nosuch", 0);
	emit("c295.sem.open_missing fail=%d errno=%d", s == SEM_FAILED, errno);
	errno = 0;
	r = sem_unlink("/c295nosuch");
	emit("c295.sem.unlink_missing r=%d errno=%d", r, errno);
	sem_unlink("/c295sem");
	{
		sem_t local;

		errno = 0;
		r = sem_init(&local, 0, 0);
		emit("c295.sem.init r=%d errno=%d", r, errno);
	}
	shm_unlink("/c295shm");
	errno = 0;
	fd = shm_open("/c295shm", O_CREAT | O_EXCL | O_RDWR, 0600);
	emit("c295.shm.open fd_ge0=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		r = ftruncate(fd, 4096);
		emit("c295.shm.truncate r=%d", r);
		p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		q = mmap(NULL, 4096, PROT_READ, MAP_SHARED, fd, 0);
		emit("c295.shm.map both=%d", p != MAP_FAILED && q != MAP_FAILED);
		if (p != MAP_FAILED && q != MAP_FAILED) {
			memcpy(p, "shmdata", 8);
			emit("c295.shm.alias eq=%d", memcmp(q, "shmdata", 8) == 0);
		}
		if (p != MAP_FAILED) {
			munmap(p, 4096);
		}
		if (q != MAP_FAILED) {
			munmap(q, 4096);
		}
		errno = 0;
		fd = shm_open("/c295shm", O_CREAT | O_EXCL | O_RDWR, 0600);
		emit("c295.shm.open_exist fd=%d errno=%d", fd, errno);
		shm_unlink("/c295shm");
		errno = 0;
		fd = shm_open("/c295shm", O_RDWR, 0);
		emit("c295.shm.open_gone fd=%d errno=%d", fd, errno);
	}
	errno = 0;
	fd = shm_open("noslash", O_CREAT | O_RDWR, 0600);
	emit("c295.shm.noslash fd_ge0=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		close(fd);
		shm_unlink("noslash");
	}
	errno = 0;
	fd = shm_open("", O_CREAT | O_RDWR, 0600);
	emit("c295.shm.empty fd=%d errno=%d", fd, errno);
	if (fd >= 0) {
		close(fd);
	}
}

static void
case_c295_spawn2(void)
{
	posix_spawnattr_t at;
	posix_spawn_file_actions_t fa;
	char exe[PATH_MAX];
	uint32_t sz = sizeof(exe);
	char *argv_ok[3] = { exe, "--child-ok", NULL };
	char *argv_mask[3] = { exe, "--child-maskcheck", NULL };
	char *argv_pgid[3] = { exe, "--child-pgid", NULL };
	char *argv_fd3[4] = { exe, "--child-fdopen", "3", NULL };
	char *argvp[2] = { "true", NULL };
	char *envp[2] = { "PATH=", NULL };
	sigset_t mask, def, got;
	short fl = 0;
	int r, code, fd;
	pid_t pid;

	case_dir("c295_spawn2");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("c295.sp.noexe");
		return;
	}
	posix_spawnattr_init(&at);
	errno = 0;
	r = posix_spawnattr_setflags(&at, 0x4000);
	posix_spawnattr_getflags(&at, &fl);
	emit("c295.sp.flags_unknown r=%d errno=%d get=%d", r, errno, fl);
	posix_spawnattr_destroy(&at);
	posix_spawnattr_init(&at);
	sigemptyset(&mask);
	sigaddset(&mask, SIGUSR1);
	sigemptyset(&def);
	sigaddset(&def, SIGUSR2);
	r = posix_spawnattr_setsigmask(&at, &mask);
	int r2 = posix_spawnattr_setsigdefault(&at, &def);
	r2 |= posix_spawnattr_setflags(&at,
	    POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
	sigemptyset(&got);
	posix_spawnattr_getsigmask(&at, &got);
	sigset_t gdef;
	sigemptyset(&gdef);
	posix_spawnattr_getsigdefault(&at, &gdef);
	emit("c295.sp.attr_mask set=%d usr1=%d def_usr2=%d", r,
	    sigismember(&got, SIGUSR1), sigismember(&gdef, SIGUSR2));
	code = c279_spawn_exit(exe, argv_mask, NULL, &at);
	emit("c295.sp.mask_child code=%d", code);
	posix_spawnattr_destroy(&at);
	posix_spawnattr_init(&at);
	posix_spawnattr_setpgroup(&at, 0);
	r = posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);
	code = c279_spawn_exit(exe, argv_pgid, NULL, &at);
	emit("c295.sp.pgroup set=%d code=%d", r, code);
	posix_spawnattr_destroy(&at);
	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_addopen(&fa, 3, ".", O_WRONLY, 0);
	emit("c295.sp.addopen_dir r=%d", r);
	errno = 0;
	r = posix_spawn(&pid, exe, &fa, NULL, argv_ok, environ);
	emit("c295.sp.spawn_open_dir r=%d errno=%d", r, errno);
	if (r == 0) {
		int st;

		waitpid(pid, &st, 0);
	}
	posix_spawn_file_actions_destroy(&fa);
	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_addchdir_np(&fa, "nosuchdir");
	emit("c295.sp.addchdir_missing r=%d", r);
	errno = 0;
	r = posix_spawn(&pid, exe, &fa, NULL, argv_ok, environ);
	emit("c295.sp.spawn_chdir_missing r=%d errno=%d", r, errno);
	if (r == 0) {
		int st;

		waitpid(pid, &st, 0);
	}
	posix_spawn_file_actions_destroy(&fa);
	write_file("dfile", "x", 0644);
	posix_spawn_file_actions_init(&fa);
	fd = open("dfile", O_RDONLY);
	r = posix_spawn_file_actions_addopen(&fa, 3, "dfile", O_RDONLY |
	    O_CLOEXEC, 0);
	code = c279_spawn_exit(exe, argv_fd3, &fa, NULL);
	emit("c295.sp.open_cloexec r=%d code=%d closed=%d", r, code, code != 0);
	posix_spawn_file_actions_destroy(&fa);
	close(fd);
	posix_spawn_file_actions_init(&fa);
	errno = 0;
	r = posix_spawn_file_actions_addopen(&fa, -1, "dfile", O_RDONLY, 0);
	emit("c295.sp.addopen_badfd r=%d errno=%d", r, errno);
	posix_spawn_file_actions_destroy(&fa);
	{
		char *args[2] = { "/usr/bin/false", NULL };

		errno = 0;
		r = posix_spawn(&pid, "/usr/bin/false", NULL, NULL, args,
		    environ);
		if (r == 0) {
			int st;

			waitpid(pid, &st, 0);
			emit("c295.sp.exit_status code=%d", WEXITSTATUS(st));
		} else {
			emit("c295.sp.exit_status r=%d errno=%d", r, errno);
		}
	}
	errno = 0;
	r = posix_spawnp(&pid, "echo", NULL, NULL, argvp, envp);
	emit("c295.sp.spawnp_empty_path r=%d errno=%d", r, errno);
	if (r == 0) {
		int st;

		waitpid(pid, &st, 0);
	}
}


static void
case_c295_lsk(void)
{
	char b[64];
	struct iovec iov[2];
	struct stat st;
	ssize_t n;
	off_t off;
	int fd, r, fifo;

	case_dir("c295_lsk");
	fd = open("f", O_CREAT | O_RDWR, 0644);
	write(fd, "abcdef", 6);
	lseek(fd, 0, SEEK_SET);
	iov[0].iov_base = b;
	iov[0].iov_len = 2;
	iov[1].iov_base = b + 2;
	iov[1].iov_len = 2;
	errno = 0;
	n = preadv(fd, iov, 0, 0);
	emit("c295.lsk.preadv0 n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = preadv(fd, NULL, 1, 0);
	emit("c295.lsk.preadv_null n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = preadv(fd, iov, -1, 0);
	emit("c295.lsk.preadv_neg n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = preadv(fd, iov, 2, 2);
	off = lseek(fd, 0, SEEK_CUR);
	emit("c295.lsk.preadv2 n=%ld data4=%d off=%ld errno=%d", (long)n,
	    memcmp(b, "cdef", 4) == 0, (long)off, errno);
	iov[0].iov_base = (void *)"WXYZ";
	iov[0].iov_len = 4;
	errno = 0;
	n = pwritev(fd, iov, 1, 1);
	off = lseek(fd, 0, SEEK_CUR);
	emit("c295.lsk.pwritev n=%ld off=%ld errno=%d", (long)n, (long)off,
	    errno);
	memset(b, 0, sizeof(b));
	pread(fd, b, 6, 0);
	emit("c295.lsk.after eq=%d", memcmp(b, "aWXYZf", 6) == 0);
	close(fd);
	symlink("/tmp/c295_lsk_target", "link");
	fd = open("link", O_RDONLY | O_SYMLINK);
	emit("c295.lsk.open_symlink fd_ge0=%d", fd >= 0);
	if (fd >= 0) {
		memset(b, 'q', sizeof(b));
		errno = 0;
		n = freadlink(fd, b, sizeof(b));
		emit("c295.lsk.freadlink n=%ld errno=%d len_eq=%d no_nul=%d",
		    (long)n, errno,
		    n == (ssize_t)strlen("/tmp/c295_lsk_target"),
		    n > 0 && n < (ssize_t)sizeof(b) && b[n] == 'q');
		errno = 0;
		n = freadlink(fd, b, 4);
		emit("c295.lsk.freadlink_small n=%ld errno=%d", (long)n, errno);
		close(fd);
	}
	fd = open("f", O_RDWR);
	errno = 0;
	n = freadlink(fd, b, sizeof(b));
	emit("c295.lsk.freadlink_regular n=%ld errno=%d", (long)n, errno);
	close(fd);
	errno = 0;
	n = freadlink(-1, b, sizeof(b));
	emit("c295.lsk.freadlink_bad n=%ld errno=%d", (long)n, errno);
	errno = 0;
	r = mkfifoat(AT_FDCWD, "fifo", 0600);
	fifo = r == 0 && stat("fifo", &st) == 0 && S_ISFIFO(st.st_mode);
	emit("c295.lsk.mkfifoat r=%d fifo=%d errno=%d", r, fifo, errno);
	errno = 0;
	r = mkfifoat(AT_FDCWD, "fifo", 0600);
	emit("c295.lsk.mkfifoat_dup r=%d errno=%d", r, errno);
	fd = open("f", O_RDWR);
	errno = 0;
	r = mkfifoat(fd, "fifo3", 0600);
	emit("c295.lsk.mkfifoat_file r=%d errno=%d", r, errno);
	errno = 0;
	r = mkfifoat(999, "fifo4", 0600);
	emit("c295.lsk.mkfifoat_bad r=%d errno=%d", r, errno);
	close(fd);
	{
		posix_spawnattr_t at;
		cpu_type_t types[8], t2[4];
		cpu_subtype_t subs[8], s2[4];
		size_t used;

		posix_spawnattr_init(&at);
		used = 99;
		memset(types, 0x55, sizeof(types));
		memset(subs, 0x55, sizeof(subs));
		r = posix_spawnattr_getarchpref_np(&at, 8, types, subs, &used);
		emit("c295.lsk.archpref_default r=%d used=%zu t0=%d s0=%d", r,
		    used, types[0], subs[0]);
		types[0] = 7;
		subs[0] = 3;
		used = 99;
		r = posix_spawnattr_setarchpref_np(&at, 1, types, subs, &used);
		emit("c295.lsk.archpref_set1 r=%d used=%zu", r, used);
		used = 99;
		memset(t2, 0x55, sizeof(t2));
		memset(s2, 0x55, sizeof(s2));
		r = posix_spawnattr_getarchpref_np(&at, 8, t2, s2, &used);
		emit("c295.lsk.archpref_get1 r=%d used=%zu t0=%d s0=%d", r, used,
		    t2[0], s2[0]);
		used = 99;
		r = posix_spawnattr_setarchpref_np(&at, 0, t2, s2, &used);
		emit("c295.lsk.archpref_clear r=%d used=%zu", r, used);
		used = 99;
		r = posix_spawnattr_getarchpref_np(&at, 8, t2, s2, &used);
		emit("c295.lsk.archpref_after_clear r=%d used=%zu t0=%d s0=%d",
		    r, used, t2[0], s2[0]);
		errno = 0;
		r = posix_spawnattr_setarchpref_np(&at, 1, NULL, s2, NULL);
		emit("c295.lsk.archpref_null r=%d errno=%d", r, errno);
		posix_spawnattr_destroy(&at);
		errno = 0;
		r = posix_spawnattr_setarchpref_np(NULL, 1, types, subs, &used);
		emit("c295.lsk.archpref_nullattr r=%d errno=%d", r, errno);
	}
}

/* ---- C298 breadth 28: remaining unpinned families ---- */

extern int __ulock_wait(uint32_t, void *, uint64_t, uint32_t);
extern int __ulock_wait2(uint32_t, void *, uint64_t, uint64_t, uint64_t);
extern int __ulock_wake(uint32_t, void *, uint64_t);
extern mach_port_t mach_reply_port(void);

static void
case_c298_vec(void)
{
	struct iovec iov[2];
	char buf[64], rbuf[64];
	ssize_t n;
	int fd, p[2], r;

	case_dir("c298_vec");
	write_file("f", "0123456789abcdef", 0600);
	fd = open("f", O_RDWR);
	memset(buf, 0, sizeof(buf));
	iov[0].iov_base = buf;
	iov[0].iov_len = 4;
	iov[1].iov_base = buf + 4;
	iov[1].iov_len = 4;
	errno = 0;
	n = preadv(fd, iov, 2, 2);
	emit("c298.vec.two n=%ld errno=%d data=%s", (long)n, errno, buf);
	errno = 0;
	n = preadv(fd, iov, 2, -1);
	emit("c298.vec.neg n=%ld errno=%d", (long)n, errno);
	iov[0].iov_len = 0;
	errno = 0;
	n = preadv(fd, iov, 1, -1);
	emit("c298.vec.neg_len0 n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = preadv(-1, iov, 1, -1);
	emit("c298.vec.neg_badfd n=%ld errno=%d", (long)n, errno);
	if (pipe(p) == 0) {
		errno = 0;
		n = preadv(p[0], iov, 1, -1);
		emit("c298.vec.neg_pipe n=%ld errno=%d", (long)n, errno);
		errno = 0;
		n = preadv(p[0], iov, 1, 0);
		emit("c298.vec.len0_pipe n=%ld errno=%d", (long)n, errno);
		close(p[0]);
		close(p[1]);
	}
	r = open(".", O_RDONLY);
	errno = 0;
	n = preadv(r, iov, 1, -1);
	emit("c298.vec.neg_dir n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = preadv(r, iov, 1, 0);
	emit("c298.vec.len0_dir n=%ld errno=%d", (long)n, errno);
	close(r);
	errno = 0;
	n = pwritev(-1, iov, 1, -1);
	emit("c298.vec.pw_neg_badfd n=%ld errno=%d", (long)n, errno);
	iov[0].iov_len = 8;
	errno = 0;
	n = preadv(fd, iov, IOV_MAX + 1, 0);
	emit("c298.vec.over n=%ld errno=%d", (long)n, errno);
	iov[0].iov_base = NULL;
	iov[0].iov_len = 4;
	errno = 0;
	n = preadv(fd, iov, 1, 0);
	emit("c298.vec.nullbase n=%ld errno=%d", (long)n, errno);
	iov[0].iov_base = buf;
	iov[0].iov_len = 8;
	errno = 0;
	n = preadv(fd, iov, 1, 12);
	emit("c298.vec.eof n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = preadv(fd, iov, 1, 100);
	emit("c298.vec.past n=%ld errno=%d", (long)n, errno);
	if (pipe(p) == 0) {
		errno = 0;
		n = preadv(p[0], iov, 1, 0);
		emit("c298.vec.pipe n=%ld errno=%d", (long)n, errno);
		close(p[0]);
		close(p[1]);
	}
	errno = 0;
	n = preadv(-1, iov, 1, 0);
	emit("c298.vec.badfd n=%ld errno=%d", (long)n, errno);
	iov[0].iov_base = (void *)"ABCD";
	iov[0].iov_len = 4;
	iov[1].iov_base = (void *)"EF";
	iov[1].iov_len = 2;
	errno = 0;
	n = pwritev(fd, iov, 2, 4);
	memset(rbuf, 0, sizeof(rbuf));
	r = pread(fd, rbuf, 6, 4);
	emit("c298.vec.pw n=%ld errno=%d rd=%d data=%s", (long)n, errno, r, rbuf);
	errno = 0;
	n = pwritev(fd, iov, 2, -1);
	emit("c298.vec.pw_neg n=%ld errno=%d", (long)n, errno);
	if (pipe(p) == 0) {
		errno = 0;
		n = pwritev(p[1], iov, 1, 0);
		emit("c298.vec.pw_pipe n=%ld errno=%d", (long)n, errno);
		close(p[0]);
		close(p[1]);
	}
	r = open("f", O_RDONLY);
	errno = 0;
	n = pwritev(r, iov, 1, 0);
	emit("c298.vec.pw_rdonly n=%ld errno=%d", (long)n, errno);
	close(r);
	close(fd);
}

static void
case_c298_fifo(void)
{
	char longpath[5000];
	struct stat st;
	int dfd, r;

	case_dir("c298_fifo");
	memset(longpath, 'a', sizeof(longpath) - 1);
	longpath[sizeof(longpath) - 1] = '\0';
	unlink("f1");
	errno = 0;
	r = mkfifoat(AT_FDCWD, "", 0600);
	emit("c298.fifo.empty r=%d errno=%d", r, errno);
	errno = 0;
	r = mkfifoat(AT_FDCWD, NULL, 0600);
	emit("c298.fifo.null r=%d errno=%d", r, errno);
	errno = 0;
	r = mkfifoat(AT_FDCWD, "f1", 0600);
	memset(&st, 0, sizeof(st));
	stat("f1", &st);
	emit("c298.fifo.ok r=%d errno=%d isfifo=%d mode=%o", r, errno,
	    S_ISFIFO(st.st_mode), (unsigned)(st.st_mode & 0777));
	errno = 0;
	r = mkfifoat(AT_FDCWD, "f1", 0600);
	emit("c298.fifo.exist r=%d errno=%d", r, errno);
	mkdir("d", 0700);
	dfd = open("d", O_RDONLY | O_DIRECTORY);
	errno = 0;
	r = mkfifoat(dfd, "f2", 0600);
	emit("c298.fifo.dirfd r=%d errno=%d made=%d", r, errno,
	    stat("d/f2", &st) == 0);
	errno = 0;
	r = mkfifoat(dfd, "", 0600);
	emit("c298.fifo.dirfd_empty r=%d errno=%d", r, errno);
	errno = 0;
	r = mkfifoat(-1, "", 0600);
	emit("c298.fifo.badfd_empty r=%d errno=%d", r, errno);
	write_file("rf", "x", 0644);
	r = open("rf", O_RDONLY);
	errno = 0;
	r = mkfifoat(r, "", 0600);
	emit("c298.fifo.regfd_empty r=%d errno=%d", r, errno);
	close(r);
	errno = 0;
	r = mkfifoat(dfd, "nodir/f3", 0600);
	emit("c298.fifo.missing r=%d errno=%d", r, errno);
	errno = 0;
	r = mkfifoat(AT_FDCWD, longpath, 0600);
	emit("c298.fifo.long r=%d errno=%d", r, errno);
	errno = 0;
	r = mkfifoat(-1, "f3", 0600);
	emit("c298.fifo.badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = mkfifoat(dfd, "f2/", 0600);
	emit("c298.fifo.slash r=%d errno=%d", r, errno);
	errno = 0;
	r = mknodat(AT_FDCWD, "reg", S_IFREG | 0640, 0);
	memset(&st, 0, sizeof(st));
	stat("reg", &st);
	emit("c298.mknod.reg r=%d errno=%d reg=%d mode=%o", r, errno,
	    S_ISREG(st.st_mode), (unsigned)(st.st_mode & 0777));
	errno = 0;
	r = mknodat(AT_FDCWD, "fifo2", S_IFIFO | 0600, 0);
	memset(&st, 0, sizeof(st));
	stat("fifo2", &st);
	emit("c298.mknod.fifo r=%d errno=%d fifo=%d", r, errno,
	    S_ISFIFO(st.st_mode));
	close(dfd);
}

static void
case_c298_flink(void)
{
	char b[64];
	ssize_t n;
	int fd, rfd;

	case_dir("c298_flink");
	symlink("target", "lnk");
	fd = open("lnk", O_RDONLY | O_SYMLINK);
	if (fd < 0) {
		emit("c298.flink.open errno=%d", errno);
		return;
	}
	memset(b, 0, sizeof(b));
	errno = 0;
	n = freadlink(fd, b, sizeof(b));
	emit("c298.flink.ok n=%ld errno=%d b=%s", (long)n, errno, b);
	memset(b, 0, sizeof(b));
	errno = 0;
	n = freadlink(fd, b, 0);
	emit("c298.flink.zero n=%ld errno=%d", (long)n, errno);
	memset(b, 0, sizeof(b));
	errno = 0;
	n = freadlink(fd, b, 3);
	emit("c298.flink.trunc n=%ld errno=%d b=%s", (long)n, errno, b);
	errno = 0;
	n = freadlink(fd, NULL, 8);
	emit("c298.flink.null n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = freadlink(-1, b, 8);
	emit("c298.flink.badfd n=%ld errno=%d", (long)n, errno);
	write_file("reg", "x", 0644);
	rfd = open("reg", O_RDONLY);
	errno = 0;
	n = freadlink(rfd, b, 8);
	emit("c298.flink.reg n=%ld errno=%d", (long)n, errno);
	close(rfd);
	unlink("lnk");
	errno = 0;
	n = freadlink(fd, b, sizeof(b));
	emit("c298.flink.unlinked n=%ld errno=%d", (long)n, errno);
	close(fd);
	symlink("/nonexistent/target", "dang");
	fd = open("dang", O_RDONLY | O_SYMLINK);
	if (fd >= 0) {
		memset(b, 0, sizeof(b));
		errno = 0;
		n = freadlink(fd, b, sizeof(b));
		emit("c298.flink.dangling n=%ld errno=%d b=%s", (long)n,
		    errno, b);
		close(fd);
	}
}

static void
case_c298_ulock(void)
{
	uint32_t w = 1;
	int r;

	case_dir("c298_ulock");
	errno = 0;
	r = __ulock_wait(1, &w, 2, 0);
	emit("c298.ulock.mismatch r=%d errno=%d", r, errno);
	w = 2;
	errno = 0;
	r = __ulock_wait(1, &w, 2, 1000);
	emit("c298.ulock.to_us r=%d errno=%d", r, errno);
	errno = 0;
	r = __ulock_wait2(1, &w, 2, 1000000, 1);
	emit("c298.ulock.to_ns r=%d errno=%d", r, errno);
	errno = 0;
	r = __ulock_wake(1, &w, 0);
	emit("c298.ulock.wake_none r=%d errno=%d", r, errno);
	errno = 0;
	r = __ulock_wait(1, NULL, 2, 0);
	emit("c298.ulock.nulladdr r=%d errno=%d", r, errno);
}

static void
case_c298_kq5(void)
{
	struct kevent ke, out[4];
	struct timespec ts;
	int kq, p[2], r;

	case_dir("c298_kq5");
	kq = kqueue();
	emit("c298.kq.open nz=%d", kq >= 0);
	if (pipe(p) != 0) {
		return;
	}
	memset(&ke, 0, sizeof(ke));
	EV_SET(&ke, p[0], EVFILT_READ, EV_ADD | EV_CLEAR, 0, 0, NULL);
	errno = 0;
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	emit("c298.kq.add r=%d errno=%d", r, errno);
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	memset(out, 0, sizeof(out));
	errno = 0;
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c298.kq.empty r=%d errno=%d", r, errno);
	write(p[1], "x", 1);
	memset(out, 0, sizeof(out));
	errno = 0;
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c298.kq.rd r=%d errno=%d ident_eq=%d data=%ld flags=%x",
	    r, errno, r == 1 ? (int)out[0].ident == p[0] : -1,
	    r == 1 ? (long)out[0].data : -1L, r == 1 ? out[0].flags : 0);
	memset(out, 0, sizeof(out));
	errno = 0;
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c298.kq.clear r=%d errno=%d", r, errno);
	close(p[1]);
	memset(out, 0, sizeof(out));
	errno = 0;
	r = kevent(kq, NULL, 0, out, 4, &ts);
	emit("c298.kq.eof r=%d eof=%d", r,
	    r == 1 ? !!(out[0].flags & EV_EOF) : -1);
	memset(&ke, 0, sizeof(ke));
	EV_SET(&ke, p[0], EVFILT_READ, EV_DELETE, 0, 0, NULL);
	errno = 0;
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	emit("c298.kq.del r=%d errno=%d", r, errno);
	errno = 0;
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	emit("c298.kq.del2 r=%d errno=%d", r, errno);
	close(p[0]);
	memset(&ke, 0, sizeof(ke));
	EV_SET(&ke, 1, EVFILT_TIMER, EV_ADD | EV_ONESHOT, 0, 10, NULL);
	ts.tv_sec = 1;
	ts.tv_nsec = 0;
	memset(out, 0, sizeof(out));
	errno = 0;
	r = kevent(kq, &ke, 1, out, 1, &ts);
	emit("c298.kq.timer r=%d errno=%d filter=%d", r, errno,
	    r == 1 ? out[0].filter : -1);
	memset(&ke, 0, sizeof(ke));
	EV_SET(&ke, 7, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, NULL);
	r = kevent(kq, &ke, 1, NULL, 0, NULL);
	memset(&ke, 0, sizeof(ke));
	EV_SET(&ke, 7, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	memset(out, 0, sizeof(out));
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	errno = 0;
	r = kevent(kq, &ke, 1, out, 1, &ts);
	emit("c298.kq.user r=%d errno=%d filter=%d", r, errno,
	    r == 1 ? out[0].filter : -1);
	memset(&ke, 0, sizeof(ke));
	EV_SET(&ke, 999, EVFILT_READ, EV_ADD, 0, 0, NULL);
	memset(out, 0, sizeof(out));
	errno = 0;
	r = kevent(kq, &ke, 1, out, 1, &ts);
	emit("c298.kq.badident r=%d errno=%d err=%d", r, errno,
	    r == 1 ? (int)out[0].data : -1);
	errno = 0;
	r = kevent(-1, NULL, 0, out, 1, &ts);
	emit("c298.kq.badkq r=%d errno=%d", r, errno);
	memset(&ke, 0, sizeof(ke));
	EV_SET(&ke, 1, EVFILT_TIMER, EV_ADD | EV_RECEIPT, 0, 10, NULL);
	memset(out, 0, sizeof(out));
	errno = 0;
	r = kevent(kq, &ke, 1, out, 1, &ts);
	emit("c298.kq.receipt r=%d errno=%d flags=%x data=%ld", r, errno,
	    r == 1 ? out[0].flags : 0, r == 1 ? (long)out[0].data : -1L);
	close(kq);
}

static void
case_c298_sel(void)
{
	fd_set rs;
	struct timeval tv;
	struct pollfd pf[2];
	char c;
	int p[2], r;

	case_dir("c298_sel");
	pipe(p);
	FD_ZERO(&rs);
	memset(&tv, 0, sizeof(tv));
	errno = 0;
	r = select(0, NULL, NULL, NULL, &tv);
	emit("c298.sel.zero r=%d errno=%d", r, errno);
	errno = 0;
	r = select(-1, NULL, NULL, NULL, &tv);
	emit("c298.sel.neg r=%d errno=%d", r, errno);
	FD_ZERO(&rs);
	FD_SET(p[0], &rs);
	memset(&tv, 0, sizeof(tv));
	errno = 0;
	r = select(p[0] + 1, &rs, NULL, NULL, &tv);
	emit("c298.sel.empty r=%d errno=%d set=%d", r, errno,
	    FD_ISSET(p[0], &rs));
	write(p[1], "x", 1);
	FD_ZERO(&rs);
	FD_SET(p[0], &rs);
	memset(&tv, 0, sizeof(tv));
	errno = 0;
	r = select(p[0] + 1, &rs, NULL, NULL, &tv);
	emit("c298.sel.rd r=%d errno=%d set=%d", r, errno,
	    FD_ISSET(p[0], &rs));
	read(p[0], &c, 1);
	FD_ZERO(&rs);
	FD_SET(999, &rs);
	memset(&tv, 0, sizeof(tv));
	errno = 0;
	r = select(1000, &rs, NULL, NULL, &tv);
	emit("c298.sel.badfd r=%d errno=%d", r, errno);
	FD_ZERO(&rs);
	FD_SET(p[1], &rs);
	memset(&tv, 0, sizeof(tv));
	tv.tv_usec = 100000;
	errno = 0;
	r = select(p[1] + 1, NULL, &rs, NULL, &tv);
	emit("c298.sel.wr r=%d errno=%d", r, errno);
	memset(&tv, 0, sizeof(tv));
	tv.tv_usec = 20000;
	errno = 0;
	r = select(0, NULL, NULL, NULL, &tv);
	emit("c298.sel.timeout r=%d errno=%d", r, errno);
	memset(pf, 0, sizeof(pf));
	pf[0].fd = p[0];
	pf[0].events = POLLIN;
	errno = 0;
	r = poll(pf, 1, 0);
	emit("c298.poll.empty r=%d errno=%d rev=%x", r, errno, pf[0].revents);
	pf[0].events = 0;
	r = poll(pf, 1, 0);
	emit("c298.poll.ev0 r=%d rev=%x", r, pf[0].revents);
	close(p[1]);
	pf[0].events = POLLIN;
	r = poll(pf, 1, 0);
	emit("c298.poll.hup r=%d rev=%x", r, pf[0].revents);
	pf[0].fd = -1;
	pf[0].events = POLLIN;
	r = poll(pf, 1, 0);
	emit("c298.poll.negfd r=%d rev=%x", r, pf[0].revents);
	pf[0].fd = 999;
	r = poll(pf, 1, 0);
	emit("c298.poll.nval r=%d rev=%x", r, pf[0].revents);
	r = poll(NULL, 0, 0);
	emit("c298.poll.none r=%d", r);
	r = poll(NULL, 0, 10);
	emit("c298.poll.none_to r=%d", r);
	close(p[0]);
}

static void
case_c298_sp3(void)
{
	posix_spawnattr_t at;
	posix_spawn_file_actions_t fa;
	char exe[PATH_MAX];
	uint32_t sz = sizeof(exe);
	char *argv_ok[3] = { exe, "--child-ok", NULL };
	char *argv_fdmask[4] = { exe, "--child-fdmask", "4", "5" };
	char *argv_mode[4] = { exe, "--child-mode", "3", NULL };
	char *argv_report[3] = { exe, "--child-report", NULL };
	char *argv_cwd[4] = { exe, "--child-cwdname", "sub2", NULL };
	char *argv_session[3] = { exe, "--child-session", NULL };
	short fl = 0;
	int dfd, r, code, kfd;
	pid_t pid;

	case_dir("c298_sp3");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("c298.sp.noexe");
		return;
	}
	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_addopen(&fa, 3, "created",
	    O_CREAT | O_WRONLY, 0640);
	code = c279_spawn_exit(exe, argv_mode, &fa, NULL);
	emit("c298.sp.addopen_create r=%d code=%d", r, code);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 4, "created", O_RDONLY, 0);
	posix_spawn_file_actions_addclose(&fa, 4);
	code = c279_spawn_exit(exe, argv_fdmask, &fa, NULL);
	emit("c298.sp.addopen_close code=%d", code);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addclose(&fa, 0);
	code = c279_spawn_exit(exe, argv_report, &fa, NULL);
	emit("c298.sp.addclose0 code=%d", code);
	posix_spawn_file_actions_destroy(&fa);

	mkdir("sub", 0700);
	mkdir("sub2", 0700);
	write_file("sub/rel", "x", 0644);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addchdir_np(&fa, "sub");
	posix_spawn_file_actions_addopen(&fa, 3, "rel", O_RDONLY, 0);
	code = c279_spawn_exit(exe, argv_fdmask, &fa, NULL);
	emit("c298.sp.chdir_open code=%d", code);
	posix_spawn_file_actions_destroy(&fa);

	dfd = open("sub2", O_RDONLY | O_DIRECTORY);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addchdir_np(&fa, "sub");
	posix_spawn_file_actions_addfchdir_np(&fa, dfd);
	code = c279_spawn_exit(exe, argv_cwd, &fa, NULL);
	emit("c298.sp.chdir_then_fchdir code=%d", code);
	posix_spawn_file_actions_destroy(&fa);
	close(dfd);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 6, "created", O_RDONLY, 0);
	posix_spawn_file_actions_adddup2(&fa, 6, 5);
	posix_spawn_file_actions_addclose(&fa, 6);
	code = c279_spawn_exit(exe, argv_fdmask, &fa, NULL);
	emit("c298.sp.dup2_5 code=%d", code);
	posix_spawn_file_actions_destroy(&fa);

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, 42, 5);
	errno = 0;
	r = posix_spawn(&pid, exe, &fa, NULL, argv_ok, environ);
	emit("c298.sp.dup2_bad r=%d errno=%d", r, errno);
	if (r == 0) {
		int st;

		waitpid(pid, &st, 0);
	}
	posix_spawn_file_actions_destroy(&fa);

	kfd = open("created", O_RDONLY);
	dup2(kfd, 4);
	code = c279_spawn_exit(exe, argv_fdmask, NULL, NULL);
	emit("c298.sp.inherit4 code=%d", code);
	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_CLOEXEC_DEFAULT);
	code = c279_spawn_exit(exe, argv_fdmask, NULL, &at);
	emit("c298.sp.cloexec_default code=%d", code);
	posix_spawnattr_destroy(&at);

	posix_spawnattr_init(&at);
	r = posix_spawnattr_setflags(&at,
	    POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSID);
	posix_spawnattr_getflags(&at, &fl);
	code = c279_spawn_exit(exe, argv_session, NULL, &at);
	emit("c298.sp.setsid r=%d fl=%x code=%d", r, (unsigned)fl, code);
	posix_spawnattr_destroy(&at);

	posix_spawnattr_init(&at);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_START_SUSPENDED);
	errno = 0;
	r = posix_spawn(&pid, exe, NULL, &at, argv_ok, environ);
	emit("c298.sp.start_susp r=%d errno=%d", r, errno);
	if (r == 0) {
		int st;

		kill(pid, SIGKILL);
		waitpid(pid, &st, 0);
		emit("c298.sp.start_susp_sig sig=%d", WIFSIGNALED(st) ?
		    WTERMSIG(st) : -1);
	}
	posix_spawnattr_destroy(&at);
}

static void
case_c298_ipc(void)
{
	sem_t *s, *sl;
	struct stat st;
	char *p, *p2;
	char longname[300];
	int fd, fd2, v, r;

	case_dir("c298_ipc");
	sem_unlink("/c298sem");
	s = sem_open("/c298sem", O_CREAT | O_EXCL, 0600, 2);
	if (s == SEM_FAILED) {
		emit("c298.ipc.sem_open errno=%d", errno);
		return;
	}
	v = -1;
	r = sem_getvalue(s, &v);
	emit("c298.ipc.sem_init r=%d v=%d", r, v);
	sem_wait(s);
	sem_getvalue(s, &v);
	emit("c298.ipc.sem_wait v=%d", v);
	sem_post(s);
	sem_getvalue(s, &v);
	emit("c298.ipc.sem_post v=%d", v);
	sem_unlink("/c298sem");
	errno = 0;
	r = sem_wait(s);
	emit("c298.ipc.sem_unlinked_wait r=%d errno=%d", r, errno);
	sem_post(s);
	sem_close(s);
	memset(longname, 'a', sizeof(longname));
	longname[0] = '/';
	longname[sizeof(longname) - 1] = '\0';
	errno = 0;
	sl = sem_open(longname, O_CREAT, 0600, 0);
	emit("c298.ipc.sem_long open=%d errno=%d", sl != SEM_FAILED, errno);
	if (sl != SEM_FAILED) {
		sem_close(sl);
		sem_unlink(longname);
	}
	shm_unlink("/c298shm");
	fd = shm_open("/c298shm", O_CREAT | O_RDWR, 0600);
	r = ftruncate(fd, 8192);
	p = mmap(NULL, 8192, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (p != MAP_FAILED) {
		p[0] = 'A';
	}
	fd2 = shm_open("/c298shm", O_RDONLY, 0);
	memset(&st, 0, sizeof(st));
	fstat(fd2, &st);
	emit("c298.ipc.shm_size trunc=%d size=%lld", r, (long long)st.st_size);
	p2 = mmap(NULL, 8192, PROT_READ, MAP_SHARED, fd2, 0);
	emit("c298.ipc.shm_ro_alias same=%d", p2 != MAP_FAILED && p2[0] == 'A');
	errno = 0;
	p2 = mmap(NULL, 8192, PROT_READ | PROT_WRITE, MAP_SHARED, fd2, 0);
	emit("c298.ipc.shm_wo_rdonly failed=%d errno=%d", p2 == MAP_FAILED,
	    errno);
	ftruncate(fd, 4096);
	memset(&st, 0, sizeof(st));
	fstat(fd, &st);
	emit("c298.ipc.shm_trunc size=%lld", (long long)st.st_size);
	shm_unlink("/c298shm");
	errno = 0;
	fd2 = shm_open("/c298shm", O_RDONLY, 0);
	emit("c298.ipc.shm_gone fd=%d errno=%d", fd2, errno);
	close(fd);
}

static void
case_c298_aio4(void)
{
	struct aiocb cb, cb2;
	struct timespec ts;
	char buf[32];
	int fd, p[2], r, err, ret, i;

	case_dir("c298_aio4");
	write_file("af", "0123456789abcdef", 0600);
	fd = open("af", O_RDWR);
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = buf;
	cb.aio_nbytes = 4;
	cb.aio_offset = 0;
	memset(buf, 0, sizeof(buf));
	errno = 0;
	r = aio_read(&cb);
	emit("c298.aio.read r=%d errno=%d", r, errno);
	for (i = 0; i < 200 && aio_error(&cb) == EINPROGRESS; i++) {
		usleep(1000);
	}
	errno = 0;
	err = aio_error(&cb);
	ret = aio_return(&cb);
	emit("c298.aio.done e=%d n=%d data=%s errno=%d", err, ret, buf, errno);
	errno = 0;
	ret = aio_return(&cb);
	emit("c298.aio.ret_twice n=%d errno=%d", ret, errno);
	errno = 0;
	r = aio_cancel(fd, &cb);
	emit("c298.aio.cancel_done r=%d errno=%d", r, errno);
	if (pipe(p) == 0) {
		memset(&cb2, 0, sizeof(cb2));
		cb2.aio_fildes = p[0];
		cb2.aio_buf = buf;
		cb2.aio_nbytes = 1;
		errno = 0;
		r = aio_read(&cb2);
		err = aio_error(&cb2);
		emit("c298.aio.pipe_pending r=%d e=%d errno=%d", r, err, errno);
		errno = 0;
		ret = aio_return(&cb2);
		emit("c298.aio.pipe_ret_pending n=%d errno=%d", ret, errno);
		errno = 0;
		int cr = aio_cancel(p[0], &cb2);
		emit("c298.aio.pipe_cancel c=%d errno=%d", cr, errno);
		write(p[1], "y", 1);
		for (i = 0; i < 200 && aio_error(&cb2) == EINPROGRESS; i++) {
			usleep(1000);
		}
		errno = 0;
		err = aio_error(&cb2);
		ret = aio_return(&cb2);
		emit("c298.aio.pipe_done e=%d n=%d errno=%d", err, ret, errno);
		close(p[0]);
		close(p[1]);
	}
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = buf;
	cb.aio_nbytes = 4;
	cb.aio_offset = 100;
	aio_read(&cb);
	for (i = 0; i < 200 && aio_error(&cb) == EINPROGRESS; i++) {
		usleep(1000);
	}
	errno = 0;
	err = aio_error(&cb);
	ret = aio_return(&cb);
	emit("c298.aio.past e=%d n=%d errno=%d", err, ret, errno);
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = buf;
	cb.aio_nbytes = 1;
	cb.aio_offset = 0;
	errno = 0;
	r = aio_fsync(O_SYNC, &cb);
	emit("c298.aio.fsync r=%d errno=%d", r, errno);
	for (i = 0; i < 200 && aio_error(&cb) == EINPROGRESS; i++) {
		usleep(1000);
	}
	errno = 0;
	err = aio_error(&cb);
	ret = aio_return(&cb);
	emit("c298.aio.fsync_done e=%d n=%d errno=%d", err, ret, errno);
	memset(&ts, 0, sizeof(ts));
	errno = 0;
	r = aio_suspend(NULL, 0, &ts);
	emit("c298.aio.suspend_none r=%d errno=%d", r, errno);
	memset(&cb, 0, sizeof(cb));
	cb.aio_fildes = fd;
	cb.aio_buf = buf;
	cb.aio_nbytes = 4;
	cb.aio_offset = 0;
	aio_read(&cb);
	const struct aiocb *list[1] = { &cb };
	memset(&ts, 0, sizeof(ts));
	ts.tv_sec = 1;
	errno = 0;
	r = aio_suspend(list, 1, &ts);
	emit("c298.aio.suspend_one r=%d errno=%d", r, errno);
	aio_return(&cb);
	close(fd);
}

static void
case_c298_clock6(void)
{
	clockid_t ids[] = { CLOCK_REALTIME, CLOCK_MONOTONIC,
	    CLOCK_MONOTONIC_RAW, CLOCK_UPTIME_RAW, CLOCK_PROCESS_CPUTIME_ID,
	    CLOCK_THREAD_CPUTIME_ID, CLOCK_MONOTONIC_RAW_APPROX,
	    CLOCK_UPTIME_RAW_APPROX };
	struct timespec t, res;
	uint64_t n1, n2, n, rn;
	mach_timebase_info_data_t tb;
	time_t now;
	int i, r;

	case_dir("c298_clock6");
	for (i = 0; i < 8; i++) {
		memset(&t, 0, sizeof(t));
		memset(&res, 0, sizeof(res));
		errno = 0;
		r = clock_gettime(ids[i], &t);
		int rr = clock_getres(ids[i], &res);
		n = clock_gettime_nsec_np(ids[i]);
		emit("c298.ck[%d] get=%d errno=%d res=%d res_ns=%ld n_ok=%d", i,
		    r, errno, rr, rr == 0 ? (long)res.tv_nsec : -1L,
		    (i == 4 || i == 5) ? (int)(n != (uint64_t)-1) : n > 0);
	}
	errno = 0;
	r = clock_gettime((clockid_t)-7, &t);
	emit("c298.ck.bad r=%d errno=%d", r, errno);
	errno = 0;
	n = clock_gettime_nsec_np((clockid_t)-7);
	emit("c298.ck.badn n_gt0=%d errno=%d", n > 0, errno);
	mach_timebase_info(&tb);
	n1 = mach_continuous_time();
	n2 = mach_continuous_time();
	emit("c298.ck.cont numer_gt0=%d denom_gt0=%d mono=%d", tb.numer > 0,
	    tb.denom > 0, n2 >= n1);
	now = time(NULL);
	rn = clock_gettime_nsec_np(CLOCK_REALTIME);
	emit("c298.ck.real close=%d", rn / 1000000000ULL >=
	    (uint64_t)now - 2 && rn / 1000000000ULL <= (uint64_t)now + 2);
}

static void
case_c298_thr5(void)
{
	mach_port_t th = mach_thread_self();
	mach_port_t port = MACH_PORT_NULL;
	kern_return_t kr;
	thread_basic_info_data_t bi;
	mach_msg_type_number_t cnt;
	arm_thread_state64_t ts;
	thread_extended_policy_data_t pol;
	integer_t polcnt;
	int pf = 0;
	mach_port_array_t members = NULL;
	mach_msg_type_number_t mcnt = 0;
	thread_act_array_t threads = NULL;
	mach_msg_type_number_t tcnt = 0;
	mach_port_limits_t limits;
	uint32_t refs = 0;
	unsigned int i;

	case_dir("c298_thr5");
	emit("c298.thr.self nz=%d", th != MACH_PORT_NULL);
	memset(&bi, 0, sizeof(bi));
	cnt = THREAD_BASIC_INFO_COUNT;
	kr = thread_info(th, THREAD_BASIC_INFO, (thread_info_t)&bi, &cnt);
	emit("c298.thr.basic kr=%d cnt_ok=%d state_le6=%d", kr,
	    cnt == THREAD_BASIC_INFO_COUNT, bi.run_state <= 6);
	memset(&ts, 0, sizeof(ts));
	cnt = ARM_THREAD_STATE64_COUNT;
	kr = thread_get_state(th, ARM_THREAD_STATE64, (thread_state_t)&ts,
	    &cnt);
	emit("c298.thr.state kr=%d cnt=%d pc_nz=%d sp_nz=%d", kr, (int)cnt,
	    ts.__pc != 0, ts.__sp != 0);
	memset(&pol, 0, sizeof(pol));
	polcnt = THREAD_EXTENDED_POLICY_COUNT;
	kr = thread_policy_get(th, THREAD_EXTENDED_POLICY,
	    (thread_policy_t)&pol, &polcnt, &pf);
	emit("c298.thr.policy kr=%d flavor=%d cnt=%d timeshare_le1=%d", kr,
	    pf, (int)polcnt, pol.timeshare <= 1);
	kr = mach_port_get_refs(mach_task_self(), th, MACH_PORT_RIGHT_SEND,
	    &refs);
	emit("c298.thr.refs kr=%d gt0=%d", kr, refs > 0);
	kr = mach_port_get_set_status(mach_task_self(), th, &members, &mcnt);
	emit("c298.thr.setstatus kr=%d ok_cnt=%d", kr,
	    kr == KERN_SUCCESS ? mcnt >= 0 : -1);
	if (kr == KERN_SUCCESS) {
		vm_deallocate(mach_task_self(), (vm_address_t)members,
		    mcnt * sizeof(mach_port_t));
	}
	kr = task_threads(mach_task_self(), &threads, &tcnt);
	emit("c298.thr.task_threads kr=%d cnt_ge1=%d", kr, tcnt >= 1);
	if (kr == KERN_SUCCESS) {
		for (i = 0; i < tcnt; i++) {
			mach_port_deallocate(mach_task_self(), threads[i]);
		}
		vm_deallocate(mach_task_self(), (vm_address_t)threads,
		    tcnt * sizeof(thread_t));
	}
	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
	    &port);
	memset(&limits, 0, sizeof(limits));
	cnt = MACH_PORT_LIMITS_INFO_COUNT;
	kr = mach_port_get_attributes(mach_task_self(), port,
	    MACH_PORT_LIMITS_INFO, (mach_port_info_t)&limits, &cnt);
	emit("c298.thr.port_attr kr=%d qlim_gt0=%d", kr, limits.mpl_qlimit > 0);
	mach_port_mod_refs(mach_task_self(), port, MACH_PORT_RIGHT_SEND, 1);
	kr = mach_port_get_refs(mach_task_self(), port, MACH_PORT_RIGHT_SEND,
	    &refs);
	emit("c298.thr.port_refs kr=%d n_ge1=%d", kr, refs >= 1);
	mach_port_deallocate(mach_task_self(), port);
	mach_port_mod_refs(mach_task_self(), port, MACH_PORT_RIGHT_RECEIVE,
	    -1);
	mach_port_deallocate(mach_task_self(), th);
}

static void
case_c298_proc5(void)
{
	struct proc_bsdinfo bi;
	struct proc_bsdshortinfo sb;
	struct proc_taskinfo ti;
	struct proc_vnodepathinfo vpi;
	char path[PATH_MAX], name[64];
	int r, tport = MACH_PORT_NULL, fd;
	pid_t me = getpid(), pid = -1;
	kern_return_t kr;

	case_dir("c298_proc5");
	memset(&bi, 0, sizeof(bi));
	r = proc_pidinfo(me, PROC_PIDTBSDINFO, 0, &bi, sizeof(bi));
	emit("c298.proc.bsd r=%d pid=%d ppid=%d comm_nz=%d", r,
	    (int)bi.pbi_pid == me, (int)bi.pbi_ppid == getppid(),
	    bi.pbi_comm[0] != 0);
	memset(&sb, 0, sizeof(sb));
	r = proc_pidinfo(me, PROC_PIDT_SHORTBSDINFO, 0, &sb, sizeof(sb));
	emit("c298.proc.short r=%d pid=%d ppid=%d", r, (int)sb.pbsi_pid == me,
	    (int)sb.pbsi_ppid == getppid());
	memset(&ti, 0, sizeof(ti));
	r = proc_pidinfo(me, PROC_PIDTASKINFO, 0, &ti, sizeof(ti));
	emit("c298.proc.task r=%d thr_ge1=%d", r, ti.pti_threadnum >= 1);
	memset(&vpi, 0, sizeof(vpi));
	r = proc_pidinfo(me, PROC_PIDVNODEPATHINFO, 0, &vpi, sizeof(vpi));
	emit("c298.proc.vnode r=%d cdir_tmp=%d cdir_case=%d", r,
	    strncmp(vpi.pvi_cdir.vip_path, "/tmp/C228.", 10) == 0,
	    strstr(vpi.pvi_cdir.vip_path, "c298_proc5") != NULL);
	errno = 0;
	r = proc_pidinfo(me, 9999, 0, &bi, sizeof(bi));
	emit("c298.proc.badflavor r=%d errno=%d", r, errno);
	errno = 0;
	r = proc_pidinfo(99999, PROC_PIDTBSDINFO, 0, &bi, sizeof(bi));
	emit("c298.proc.badpid r=%d errno=%d", r, errno);
	errno = 0;
	r = proc_pidinfo(me, PROC_PIDTBSDINFO, 0, NULL, 0);
	emit("c298.proc.nullbuf r=%d errno=%d", r, errno);
	memset(&vpi, 0, sizeof(vpi));
	fd = open(".", O_RDONLY);
	r = proc_pidfdinfo(me, fd, PROC_PIDFDVNODEPATHINFO, &vpi,
	    sizeof(vpi));
	emit("c298.proc.fdinfo r=%d size=%d", r == (int)sizeof(vpi),
	    (int)sizeof(vpi));
	close(fd);
	memset(path, 0, sizeof(path));
	r = proc_pidpath(me, path, sizeof(path));
	emit("c298.proc.path r_gt0=%d has_C298=%d", r > 0,
	    strstr(path, "C298") != NULL);
	errno = 0;
	memset(path, 0, sizeof(path));
	r = proc_pidpath(99999, path, sizeof(path));
	emit("c298.proc.path_bad r=%d errno=%d", r, errno);
	memset(name, 0, sizeof(name));
	r = proc_name(me, name, sizeof(name));
	emit("c298.proc.name r_gt0=%d has_C298=%d", r > 0,
	    strstr(name, "C298") != NULL);
	kr = task_for_pid(mach_task_self(), me, &tport);
	emit("c298.proc.task_for_pid kr=%d nz=%d", kr,
	    tport != MACH_PORT_NULL);
	if (kr == KERN_SUCCESS) {
		kr = pid_for_task(tport, &pid);
		emit("c298.proc.pid_for_task kr=%d eq=%d", kr, pid == me);
		mach_port_deallocate(mach_task_self(), tport);
	}
}

static void
case_c298_mm4(void)
{
	void *p;
	int fd, r;

	case_dir("c298_mm4");
	write_file("f", "0123456789abcdef", 0600);
	fd = open("f", O_RDONLY);
	errno = 0;
	p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1,
	    0);
	emit("c298.mm.priv_anon ok=%d errno=%d", p != MAP_FAILED, errno);
	munmap(p, 4096);
	errno = 0;
	p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);
	emit("c298.mm.shared_anon ok=%d errno=%d", p != MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		munmap(p, 4096);
	}
	errno = 0;
	p = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANON | MAP_HASSEMAPHORE, -1, 0);
	emit("c298.mm.hassem ok=%d errno=%d", p != MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		munmap(p, 4096);
	}
	errno = 0;
	p = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANON | MAP_NOCACHE, -1, 0);
	emit("c298.mm.nocache ok=%d errno=%d", p != MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		munmap(p, 4096);
	}
	errno = 0;
	p = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
	    MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);
	emit("c298.mm.jit ok=%d errno=%d", p != MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		munmap(p, 4096);
	}
	errno = 0;
	p = mmap(NULL, 0, PROT_READ, MAP_PRIVATE | MAP_ANON, -1, 0);
	emit("c298.mm.len0 ok=%d errno=%d", p != MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		munmap(p, 0);
	}
	errno = 0;
	p = mmap(NULL, 4096, PROT_READ, MAP_PRIVATE, fd, 1);
	emit("c298.mm.off1 ok=%d errno=%d", p != MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		munmap(p, 4096);
	}
	errno = 0;
	p = mmap(NULL, 4096, PROT_READ, MAP_PRIVATE, -1, 0);
	emit("c298.mm.nofd ok=%d errno=%d", p != MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		munmap(p, 4096);
	}
	errno = 0;
	p = mmap(NULL, 4096, PROT_WRITE, MAP_SHARED, fd, 0);
	emit("c298.mm.wr_rdonly ok=%d errno=%d", p != MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		munmap(p, 4096);
	}
	errno = 0;
	p = mmap(NULL, 4096, PROT_READ, MAP_PRIVATE | MAP_RESILIENT_CODESIGN,
	    fd, 0);
	emit("c298.mm.resilient ok=%d errno=%d", p != MAP_FAILED, errno);
	if (p != MAP_FAILED) {
		munmap(p, 4096);
	}
	p = mmap(NULL, 4096, PROT_READ, MAP_PRIVATE, fd, 0);
	errno = 0;
	r = mprotect(p, 4096, PROT_READ | PROT_EXEC);
	emit("c298.mm.prot_exec r=%d errno=%d", r, errno);
	errno = 0;
	r = msync(p, 4096, MS_ASYNC | 0x1000);
	emit("c298.mm.msync_badflags r=%d errno=%d", r, errno);
	errno = 0;
	r = mincore(p, 4096, NULL);
	emit("c298.mm.mincore_null r=%d errno=%d", r, errno);
	munmap(p, 4096);
	close(fd);
}

static void
case_c298_sock4(void)
{
	struct sockaddr_un sa, got;
	socklen_t glen;
	char buf[32];
	ssize_t n;
	int s, c, a, p[2], r, one, v;

	case_dir("c298_sock4");
	signal(SIGPIPE, SIG_IGN);
	s = socket(AF_UNIX, SOCK_STREAM, 0);
	emit("c298.sock.open ge0=%d", s >= 0);
	memset(&got, 0, sizeof(got));
	glen = sizeof(got);
	errno = 0;
	r = getsockname(s, (struct sockaddr *)&got, &glen);
	emit("c298.sock.getsock_unbound r=%d errno=%d len=%d", r, errno,
	    (int)glen);
	memset(&sa, 0, sizeof(sa));
	sa.sun_family = AF_UNIX;
	strcpy(sa.sun_path, "sock");
	errno = 0;
	r = bind(s, (struct sockaddr *)&sa, sizeof(sa));
	emit("c298.sock.bind r=%d errno=%d", r, errno);
	errno = 0;
	r = bind(s, (struct sockaddr *)&sa, sizeof(sa));
	emit("c298.sock.bind2 r=%d errno=%d", r, errno);
	errno = 0;
	r = listen(s, 1);
	emit("c298.sock.listen r=%d errno=%d", r, errno);
	memset(&got, 0, sizeof(got));
	glen = sizeof(got);
	errno = 0;
	r = getsockname(s, (struct sockaddr *)&got, &glen);
	emit("c298.sock.getsock_bound r=%d errno=%d named=%d", r, errno,
	    strcmp(got.sun_path, "sock") == 0);
	c = socket(AF_UNIX, SOCK_STREAM, 0);
	errno = 0;
	r = connect(c, (struct sockaddr *)&sa, sizeof(sa));
	emit("c298.sock.connect r=%d errno=%d", r, errno);
	errno = 0;
	a = accept(s, NULL, NULL);
	emit("c298.sock.accept ge0=%d errno=%d", a >= 0, errno);
	if (a >= 0) {
		close(a);
	}
	close(c);
	close(s);
	c = socket(AF_UNIX, SOCK_STREAM, 0);
	memset(&sa, 0, sizeof(sa));
	sa.sun_family = AF_UNIX;
	strcpy(sa.sun_path, "nosuch");
	errno = 0;
	r = connect(c, (struct sockaddr *)&sa, sizeof(sa));
	emit("c298.sock.connect_no r=%d errno=%d", r, errno);
	close(c);
	errno = 0;
	r = socket(99, SOCK_STREAM, 0);
	emit("c298.sock.badfam fd=%d errno=%d", r, errno);
	errno = 0;
	r = socket(AF_INET, 99, 0);
	emit("c298.sock.badtype fd=%d errno=%d", r, errno);
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, p) == 0) {
		errno = 0;
		n = send(p[0], "hello", 5, 0);
		emit("c298.sock.send n=%ld errno=%d", (long)n, errno);
		memset(buf, 0, sizeof(buf));
		errno = 0;
		n = recv(p[1], buf, 3, MSG_PEEK);
		emit("c298.sock.peek n=%ld errno=%d b=%s", (long)n, errno, buf);
		memset(buf, 0, sizeof(buf));
		errno = 0;
		n = recv(p[1], buf, 5, MSG_PEEK);
		emit("c298.sock.peek2 n=%ld errno=%d b=%s", (long)n, errno,
		    buf);
		memset(buf, 0, sizeof(buf));
		errno = 0;
		n = recv(p[1], buf, sizeof(buf), 0);
		emit("c298.sock.recv n=%ld errno=%d", (long)n, errno);
		r = shutdown(p[0], SHUT_WR);
		errno = 0;
		n = recv(p[1], buf, sizeof(buf), 0);
		emit("c298.sock.eof shut=%d n=%ld errno=%d", r, (long)n, errno);
		errno = 0;
		n = send(p[0], "x", 1, 0);
		emit("c298.sock.send_shut n=%ld errno=%d", (long)n, errno);
		close(p[0]);
		close(p[1]);
	}
	s = socket(AF_INET, SOCK_DGRAM, 0);
	v = -1;
	glen = sizeof(v);
	r = getsockopt(s, SOL_SOCKET, SO_TYPE, &v, &glen);
	emit("c298.sock.type r=%d v=%d", r, v);
	one = 1;
	setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	v = 0;
	glen = sizeof(v);
	getsockopt(s, SOL_SOCKET, SO_REUSEADDR, &v, &glen);
	emit("c298.sock.reuse v=%d", v);
	v = -1;
	glen = sizeof(v);
	getsockopt(s, SOL_SOCKET, SO_ERROR, &v, &glen);
	emit("c298.sock.soerror v=%d", v);
	errno = 0;
	r = accept(s, NULL, NULL);
	emit("c298.sock.accept_dgram r=%d errno=%d", r, errno);
	close(s);
}

static void
case_c298_sys2(void)
{
	struct rusage ru;
	siginfo_t si;
	mach_port_t rp, tp, hs;
	semaphore_t sem = MACH_PORT_NULL;
	mach_msg_header_t msg;
	mach_msg_return_t mr;
	kern_return_t kr;
	unsigned char eb[300];
	int r, st;
	pid_t pid;

	case_dir("c298_sys2");
	emit("c298.sys.dtablesize pos=%d", getdtablesize() > 0);
	emit("c298.sys.pagesize pow2=%d",
	    getpagesize() > 0 && (getpagesize() & (getpagesize() - 1)) == 0);
	errno = 0;
	r = sched_yield();
	emit("c298.sys.yield r=%d errno=%d", r, errno);
	errno = 0;
	r = swtch_pri(0);
	emit("c298.sys.swtch ok=%d errno=%d", r >= 0, errno);
	errno = 0;
	r = thread_switch(MACH_PORT_NULL, SWITCH_OPTION_NONE, 0);
	emit("c298.sys.thrswitch kr=%d errno=%d", r, errno);
	errno = 0;
	r = getentropy(eb, 0);
	emit("c298.sys.ent0 r=%d errno=%d", r, errno);
	errno = 0;
	r = getentropy(eb, 256);
	emit("c298.sys.ent256 r=%d errno=%d", r, errno);
	errno = 0;
	r = getentropy(eb, 257);
	emit("c298.sys.ent257 r=%d errno=%d", r, errno);
	errno = 0;
	r = getentropy(NULL, 1);
	emit("c298.sys.entnull r=%d errno=%d", r, errno);
	errno = 0;
	r = issetugid();
	emit("c298.sys.issetugid r=%d errno=%d", r, errno);
	errno = 0;
	r = getpriority(PRIO_PROCESS, 0);
	emit("c298.sys.pri r=%d errno=%d inrange=%d", r, errno,
	    r >= -20 && r <= 19);
	int pbase = r;
	errno = 0;
	r = setpriority(PRIO_PROCESS, 0, pbase);
	int p2 = getpriority(PRIO_PROCESS, 0);
	emit("c298.sys.setpri r=%d errno=%d same=%d", r, errno, p2 == pbase);
	errno = 0;
	r = getpriority(PRIO_PROCESS, 99999);
	emit("c298.sys.pri_badpid r=%d errno=%d", r, errno);
	memset(&ru, 0, sizeof(ru));
	errno = 0;
	r = getrusage(RUSAGE_SELF, &ru);
	emit("c298.sys.rusage_self r=%d errno=%d nonneg=%d", r, errno,
	    ru.ru_maxrss >= 0 && ru.ru_ixrss >= 0 && ru.ru_nvcsw >= 0);
	memset(&ru, 0, sizeof(ru));
	errno = 0;
	r = getrusage(RUSAGE_CHILDREN, &ru);
	emit("c298.sys.rusage_child r=%d errno=%d", r, errno);
	errno = 0;
	r = getrusage(99, &ru);
	emit("c298.sys.rusage_bad r=%d errno=%d", r, errno);
	pid = fork();
	if (pid == 0) {
		syscall(9999);
		_exit(0);
	}
	waitpid(pid, &st, 0);
	emit("c298.sys.badnr sig=%d code=%d",
	    WIFSIGNALED(st) ? WTERMSIG(st) : -1,
	    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	pid = fork();
	if (pid == 0) {
		_exit(7);
	}
	memset(&si, 0, sizeof(si));
	errno = 0;
	r = waitid(P_PID, pid, &si, WEXITED | WNOWAIT);
	emit("c298.sys.waitid r=%d errno=%d pid=%d status=%d", r, errno,
	    (int)si.si_pid == pid, si.si_status);
	r = waitpid(pid, &st, 0);
	emit("c298.sys.waitpid r=%d code=%d", (int)r == pid,
	    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	rp = mach_reply_port();
	emit("c298.sys.reply_port nz=%d", rp != MACH_PORT_NULL);
	mach_port_mod_refs(mach_task_self(), rp, MACH_PORT_RIGHT_RECEIVE, -1);
	hs = mach_host_self();
	emit("c298.sys.host_self nz=%d", hs != MACH_PORT_NULL);
	mach_port_deallocate(mach_task_self(), hs);
	tp = mach_thread_self();
	emit("c298.sys.thr_self nz=%d", tp != MACH_PORT_NULL);
	mach_port_deallocate(mach_task_self(), tp);
	kr = semaphore_create(mach_task_self(), &sem, SYNC_POLICY_FIFO, 0);
	emit("c298.sys.sem_create kr=%d nz=%d", kr, sem != MACH_PORT_NULL);
	kr = semaphore_signal(sem);
	emit("c298.sys.sem_signal kr=%d", kr);
	kr = semaphore_wait(sem);
	emit("c298.sys.sem_wait kr=%d", kr);
	kr = semaphore_destroy(mach_task_self(), sem);
	emit("c298.sys.sem_destroy kr=%d", kr);
	memset(&msg, 0, sizeof(msg));
	msg.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	msg.msgh_size = sizeof(msg);
	msg.msgh_remote_port = MACH_PORT_NULL;
	mr = mach_msg(&msg, MACH_SEND_MSG, sizeof(msg), 0, MACH_PORT_NULL,
	    0, MACH_PORT_NULL);
	emit("c298.sys.mach_msg_null mr=%d", mr);
}


extern int task_read_for_pid(unsigned int, int, unsigned int *);
extern int task_inspect_for_pid(unsigned int, int, unsigned int *);

static void
case_c298_more(void)
{
	unsigned int t;
	int fd, r;

	case_dir("c298_more");
	t = 0x5a5a;
	errno = 0;
	r = task_read_for_pid(mach_task_self(), -1, &t);
	emit("c298.more.trfp_badpid r=%d errno=%d untouched=%d", r, errno,
	    t == 0x5a5a);
	t = 0x5a5a;
	errno = 0;
	r = task_inspect_for_pid(mach_task_self(), -1, &t);
	emit("c298.more.tifp_badpid r=%d errno=%d untouched=%d", r, errno,
	    t == 0x5a5a);
	t = 0x5a5a;
	errno = 0;
	r = task_read_for_pid(mach_task_self(), getpid(), &t);
	emit("c298.more.trfp_self r=%d errno=%d nz=%d", r, errno, t != 0);
	if (r == 0) {
		mach_port_deallocate(mach_task_self(), t);
	}
	write_file("dpfile", "x", 0600);
	errno = 0;
	r = openat_dprotected_np(AT_FDCWD, "dpfile", O_RDONLY, 99, 0);
	emit("c298.more.dp_class99 r_ge0=%d errno=%d", r >= 0, errno);
	if (r >= 0) {
		close(r);
	}
	errno = 0;
	r = openat_dprotected_np(AT_FDCWD, "dpfile", O_RDONLY, 3, 0x100);
	emit("c298.more.dp_flags r_ge0=%d errno=%d", r >= 0, errno);
	if (r >= 0) {
		close(r);
	}
}

static const char *g_sig_name;
static char *g_sig_lo;
static char *g_sig_hi;

static void
c309_on_sig(int sig, siginfo_t *si, void *uc)
{
	int zone = -1;

	(void)uc;
	if (si->si_addr == NULL) {
		zone = 0;
	} else if (g_sig_lo != NULL && (char *)si->si_addr >= g_sig_lo &&
	    (char *)si->si_addr < g_sig_hi) {
		zone = 1;
	}
	emit("%s sig=%d code=%d zone=%d", g_sig_name, sig, si->si_code, zone);
	_exit(0);
}

static void
c309_sig_child(const char *name, void (*fn)(void), char *lo, char *hi)
{
	struct sigaction sa;
	pid_t pid;
	int st;

	fflush(g_out);
	pid = fork();
	if (pid == 0) {
		memset(&sa, 0, sizeof(sa));
		sa.sa_sigaction = c309_on_sig;
		sa.sa_flags = SA_SIGINFO;
		sigaction(SIGSEGV, &sa, NULL);
		sigaction(SIGBUS, &sa, NULL);
		sigaction(SIGILL, &sa, NULL);
		g_sig_name = name;
		g_sig_lo = lo;
		g_sig_hi = hi;
		fn();
		emit("%s nofault", name);
		_exit(0);
	}
	if (pid < 0) {
		emit("%s fork_errno=%d", name, errno);
		return;
	}
	if (waitpid(pid, &st, 0) != pid) {
		emit("%s wait_errno=%d", name, errno);
		return;
	}
	if (WIFSIGNALED(st)) {
		emit("%s killed=%d", name, WTERMSIG(st));
	} else if (WEXITSTATUS(st) != 0) {
		emit("%s exit=%d", name, WEXITSTATUS(st));
	}
}

static char *g_c309_guard;
static int g_c309_busfd;
static int g_c309_pipefd;

static void
c309_t_null(void)
{
	*(volatile int *)0 = 1;
}

static void
c309_t_guard(void)
{
	g_c309_guard[getpagesize()] = 1;
}

static void
c309_t_freed(void)
{
	char *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);

	munmap(p, 4096);
	p[0] = 1;
}

static void
c309_t_bus_trunc(void)
{
	char v;

	ftruncate(g_c309_busfd, 0);
	v = *(char *)mmap(NULL, 4096, PROT_READ, MAP_SHARED, g_c309_busfd, 0);
	emit("c309.crash.bus_value=%d", v);
}

static void
c309_t_bus_hole(void)
{
	size_t pg = (size_t)getpagesize();
	volatile char *p = mmap(NULL, pg * 2, PROT_READ, MAP_SHARED,
	    g_c309_busfd, 0);

	emit("c309.crash.hole_first=%d", p[pg]);
}

static void
c309_t_pipe(void)
{
	(void)write(g_c309_pipefd, "x", 1);
}

static void
c309_t_exec(void)
{
	void (*f)(void) = (void (*)(void))(void *)mmap(NULL, 4096, PROT_READ,
	    MAP_ANON | MAP_PRIVATE, -1, 0);

	f();
}

static void
case_c309_guard(void)
{
	size_t pg = (size_t)getpagesize();
	char *p, *g;
	char vec[8];
	int r, pp[2];

	case_dir("c309_guard");
	p = mmap(NULL, pg * 3, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	if (p == MAP_FAILED) {
		emit("c309.guard.map errno=%d", errno);
		return;
	}
	g = p + pg;
	errno = 0;
	r = mprotect(g, pg, PROT_NONE);
	emit("c309.guard.protect r=%d errno=%d", r, errno);
	memset(vec, 0xff, sizeof(vec));
	errno = 0;
	r = mincore(g, pg, vec);
	emit("c309.guard.mincore r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(g, pg, MADV_NORMAL);
	emit("c309.guard.madvise r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(g, pg, MADV_DONTNEED);
	emit("c309.guard.madv_dontneed r=%d errno=%d", r, errno);
	errno = 0;
	r = msync(g, pg, MS_SYNC);
	emit("c309.guard.msync r=%d errno=%d", r, errno);
	errno = 0;
	r = mprotect(g + 1, pg, PROT_READ);
	emit("c309.guard.protect_unaligned r=%d errno=%d", r, errno);
	(void)pipe(pp);
	errno = 0;
	r = (int)write(pp[1], g - 1, 2);
	emit("c309.guard.write_span r=%d errno=%d", r, errno);
	(void)write(pp[1], "ab", 2);
	errno = 0;
	r = (int)read(pp[0], g - 1, 2);
	emit("c309.guard.read_span r=%d errno=%d", r, errno);
	errno = 0;
	r = mprotect(g, pg, PROT_READ | PROT_WRITE);
	emit("c309.guard.unprotect r=%d errno=%d", r, errno);
	memset(vec, 0xff, sizeof(vec));
	errno = 0;
	r = mincore(g, pg, vec);
	emit("c309.guard.mincore2 r=%d errno=%d", r, errno);
	close(pp[0]);
	close(pp[1]);
	munmap(p, pg * 3);
}

static void
case_c309_crash(void)
{
	size_t pg = (size_t)getpagesize();
	char *p;
	int pp[2];

	case_dir("c309_crash");
	p = mmap(NULL, pg * 3, PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	if (p != MAP_FAILED) {
		mprotect(p + pg, pg, PROT_NONE);
		g_c309_guard = p;
		c309_sig_child("c309.crash.null", c309_t_null, NULL, NULL);
		c309_sig_child("c309.crash.guard", c309_t_guard, p + pg,
		    p + pg * 2);
		c309_sig_child("c309.crash.freed", c309_t_freed, NULL, NULL);
		c309_sig_child("c309.crash.exec", c309_t_exec, NULL, NULL);
	}
	write_file("bus", "x", 0600);
	g_c309_busfd = open("bus", O_RDWR);
	if (g_c309_busfd >= 0) {
		c309_sig_child("c309.crash.bus_trunc", c309_t_bus_trunc, NULL,
		    NULL);
		c309_sig_child("c309.crash.bus_hole", c309_t_bus_hole, NULL,
		    NULL);
		close(g_c309_busfd);
	}
	if (pipe(pp) == 0) {
		close(pp[0]);
		g_c309_pipefd = pp[1];
		signal(SIGPIPE, SIG_DFL);
		c309_sig_child("c309.crash.pipe_dfl", c309_t_pipe, NULL, NULL);
		signal(SIGPIPE, SIG_IGN);
		errno = 0;
		emit("c309.crash.pipe_ign r=%d errno=%d",
		    (int)write(pp[1], "x", 1), errno);
		close(pp[1]);
		signal(SIGPIPE, SIG_DFL);
	}
}

static void
case_c309_e1(void)
{
	char buf[16];
	int fd, r;
	struct stat st;
	struct timeval tv;
	struct pollfd pfd;
	sigset_t set;
	void *m;

	case_dir("c309_e1");
	write_file("f", "hello", 0600);
	fd = open("f", O_RDONLY);
	errno = 0;
	r = (int)read(-1, buf, 4);
	emit("c309.e1.read_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)read(fd, NULL, 4);
	emit("c309.e1.read_nullbuf r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)write(fd, buf, 4);
	emit("c309.e1.write_rdonly r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)write(-1, buf, 4);
	emit("c309.e1.write_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)pread(fd, buf, 4, -1);
	emit("c309.e1.pread_negoff r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)pread(-1, buf, 4, 0);
	emit("c309.e1.pread_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = open(NULL, O_RDONLY);
	emit("c309.e1.open_null ok=%d errno=%d", r >= 0, errno);
	errno = 0;
	r = stat(NULL, &st);
	emit("c309.e1.stat_null r=%d errno=%d", r, errno);
	errno = 0;
	r = access(NULL, F_OK);
	emit("c309.e1.access_null r=%d errno=%d", r, errno);
	errno = 0;
	r = chdir(NULL);
	emit("c309.e1.chdir_null r=%d errno=%d", r, errno);
	errno = 0;
	r = unlink(NULL);
	emit("c309.e1.unlink_null r=%d errno=%d", r, errno);
	errno = 0;
	r = dup(-1);
	emit("c309.e1.dup_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = dup2(-1, -1);
	emit("c309.e1.dup2_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = dup2(fd, fd);
	emit("c309.e1.dup2_same eq=%d errno=%d", r == fd, errno);
	errno = 0;
	r = socket(-1, -1, -1);
	emit("c309.e1.socket_bad ok=%d errno=%d", r >= 0, errno);
	errno = 0;
	r = connect(-1, NULL, 0);
	emit("c309.e1.connect_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = listen(-1, -1);
	emit("c309.e1.listen_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = shutdown(-1, -1);
	emit("c309.e1.shutdown_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = setsockopt(-1, -1, -1, NULL, 0);
	emit("c309.e1.setsockopt_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)sendto(-1, buf, (size_t)-1, 0, NULL, 0);
	emit("c309.e1.send_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)recvfrom(-1, buf, sizeof(buf), 0, NULL, NULL);
	emit("c309.e1.recv_badfd r=%d errno=%d", r, errno);
	tv.tv_sec = 0;
	tv.tv_usec = 0;
	errno = 0;
	r = select(-1, NULL, NULL, NULL, &tv);
	emit("c309.e1.select_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = select(0, NULL, NULL, NULL, &tv);
	emit("c309.e1.select_zero r=%d errno=%d", r, errno);
	pfd.fd = -1;
	pfd.events = POLLIN;
	pfd.revents = 0;
	errno = 0;
	r = poll(&pfd, 1, 0);
	emit("c309.e1.poll_badfd r=%d errno=%d revents=%x", r, errno,
	    pfd.revents);
	errno = 0;
	r = poll(NULL, 0, 0);
	emit("c309.e1.poll_null r=%d errno=%d", r, errno);
	errno = 0;
	r = poll(&pfd, -1, 0);
	emit("c309.e1.poll_neg r=%d errno=%d", r, errno);
	{
		int kq = kqueue();

		errno = 0;
		r = kevent(kq, NULL, -1, NULL, 0, NULL);
		emit("c309.e1.kevent_neg r=%d errno=%d", r, errno);
		errno = 0;
		r = kevent(-1, NULL, 0, NULL, 0, NULL);
		emit("c309.e1.kevent_badkq r=%d errno=%d", r, errno);
		close(kq);
	}
	errno = 0;
	r = sigprocmask(SIG_SETMASK, NULL, NULL);
	emit("c309.e1.sigmask_null r=%d errno=%d", r, errno);
	sigemptyset(&set);
	errno = 0;
	r = sigprocmask(-1, &set, NULL);
	emit("c309.e1.sigmask_badhow r=%d errno=%d", r, errno);
	errno = 0;
	r = kill(-2, 0);
	emit("c309.e1.kill_neg2 r=%d errno=%d", r, errno);
	errno = 0;
	r = kill(99999, 0);
	emit("c309.e1.kill_bad r=%d errno=%d", r, errno);
	{
		int wst;

		errno = 0;
		r = wait4(-1, &wst, 0xdead, NULL);
		emit("c309.e1.wait4_badopt r=%d errno=%d", r, errno);
	}
	m = mmap(NULL, (size_t)getpagesize(), PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_PRIVATE, -1, 0);
	if (m != MAP_FAILED) {
		errno = 0;
		r = madvise(m, (size_t)getpagesize(), -1);
		emit("c309.e1.madv_bad r=%d errno=%d", r, errno);
		munmap(m, (size_t)getpagesize());
	}
	errno = 0;
	r = mprotect(NULL, 4096, PROT_READ);
	emit("c309.e1.mprotect_null r=%d errno=%d", r, errno);
	errno = 0;
	r = msync(NULL, 4096, MS_SYNC);
	emit("c309.e1.msync_null r=%d errno=%d", r, errno);
	errno = 0;
	r = mincore(NULL, 4096, (char *)buf);
	emit("c309.e1.mincore_null r=%d errno=%d", r, errno);
	errno = 0;
	m = mmap(NULL, 0, PROT_READ, MAP_PRIVATE | MAP_ANON, -1, 0);
	emit("c309.e1.mmap_len0 ok=%d errno=%d", m != MAP_FAILED, errno);
	errno = 0;
	m = mmap(NULL, 4096, PROT_READ, MAP_PRIVATE, -1, 0);
	emit("c309.e1.mmap_fdneg ok=%d errno=%d", m != MAP_FAILED, errno);
	errno = 0;
	m = mmap(NULL, 4096, PROT_READ, MAP_PRIVATE, fd, -4096);
	emit("c309.e1.mmap_negoff ok=%d errno=%d", m != MAP_FAILED, errno);
	errno = 0;
	r = ftruncate(-1, 0);
	emit("c309.e1.ftrunc_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = truncate(NULL, 0);
	emit("c309.e1.trunc_null r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)lseek(-1, 0, SEEK_SET);
	emit("c309.e1.lseek_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)lseek(fd, -1, SEEK_SET);
	emit("c309.e1.lseek_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(-1, F_GETFL);
	emit("c309.e1.fcntl_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, -1);
	emit("c309.e1.fcntl_badcmd r=%d errno=%d", r, errno);
	errno = 0;
	r = fsync(-1);
	emit("c309.e1.fsync_badfd r=%d errno=%d", r, errno);
	{
		int (*gde)(int, char *, int, long *) =
		    (int (*)(int, char *, int, long *))sym("getdirentries");

		errno = 0;
		r = gde != NULL ? gde(-1, buf, sizeof(buf), NULL) : -99;
		emit("c309.e1.dirent_badfd r=%d errno=%d", r, errno);
	}
	close(fd);
}

static void
case_c309_e1pipe(void)
{
	int r = pipe(NULL);

	emit("c309.e1.pipe_null r=%d errno=%d", r, errno);
}

static void
case_c309_e1shm(void)
{
	int r = shm_open(NULL, O_RDONLY, 0);

	emit("c309.e1.shm_null ok=%d errno=%d", r >= 0, errno);
}

static void
case_c309_e1sem(void)
{
	sem_t *s = sem_open(NULL, 0);

	emit("c309.e1.sem_null ok=%d errno=%d", s != SEM_FAILED, errno);
	if (s != SEM_FAILED) {
		sem_close(s);
	}
}

static void
case_c309_thr6(void)
{
	mach_port_t th = mach_thread_self();
	kern_return_t kr;
	pthread_t self = pthread_self();
	sigset_t set;
	int r;

	case_dir("c309_thr6");
	errno = 0;
	r = pthread_kill(self, 0);
	emit("c309.thr.pk0 r=%d errno=%d", r, errno);
	errno = 0;
	r = pthread_kill(self, -1);
	emit("c309.thr.pk_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = pthread_kill(self, 999);
	emit("c309.thr.pk_bad r=%d errno=%d", r, errno);
	{
		pthread_t nullth;

		memset(&nullth, 0, sizeof(nullth));
		errno = 0;
		r = pthread_kill(nullth, 0);
	}
	emit("c309.thr.pk_null r=%d errno=%d", r, errno);
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	errno = 0;
	r = pthread_sigmask(-1, &set, NULL);
	emit("c309.thr.mask_badhow r=%d errno=%d", r, errno);
	errno = 0;
	r = pthread_sigmask(SIG_BLOCK, NULL, NULL);
	emit("c309.thr.mask_null r=%d errno=%d", r, errno);
	{
		struct sched_param sp;
		int policy = -1;

		errno = 0;
		r = pthread_getschedparam(self, &policy, &sp);
		emit("c309.thr.getsched r=%d errno=%d", r, errno);
		errno = 0;
		r = pthread_setschedparam(self, -1, &sp);
		emit("c309.thr.setsched_bad r=%d errno=%d", r, errno);
	}
	kr = thread_suspend(MACH_PORT_NULL);
	emit("c309.thr.susp_null kr=%d", (int)kr);
	kr = thread_resume(MACH_PORT_NULL);
	emit("c309.thr.res_null kr=%d", (int)kr);
	kr = thread_policy_set(th, -1, NULL, 0);
	emit("c309.thr.pol_badflavor kr=%d", (int)kr);
	{
		struct thread_extended_policy ep;
		mach_msg_type_number_t cnt = THREAD_EXTENDED_POLICY_COUNT;
		boolean_t def = FALSE;

		ep.timeshare = 1;
		kr = thread_policy_set(th, THREAD_EXTENDED_POLICY,
		    (thread_policy_t)&ep, THREAD_EXTENDED_POLICY_COUNT);
		emit("c309.thr.ext_set kr=%d", (int)kr);
		kr = thread_policy_get(th, THREAD_EXTENDED_POLICY,
		    (thread_policy_t)&ep, &cnt, &def);
		emit("c309.thr.ext_get kr=%d cnt=%u def=%d",
		    (int)kr, (unsigned)cnt, (int)def);
	}
	{
		arm_thread_state64_t st;
		mach_msg_type_number_t cnt = ARM_THREAD_STATE64_COUNT;

		memset(&st, 0, sizeof(st));
		kr = thread_get_state(th, -1, (thread_state_t)&st, &cnt);
		emit("c309.thr.state_badflavor kr=%d", (int)kr);
	}
	{
		integer_t usage[THREAD_BASIC_INFO_COUNT];
		mach_msg_type_number_t cnt = THREAD_BASIC_INFO_COUNT;

		kr = thread_info(th, -1, (thread_info_t)usage, &cnt);
		emit("c309.thr.info_badflavor kr=%d", (int)kr);
	}
	mach_port_deallocate(mach_task_self(), th);
}

static void
case_c309_proc6(void)
{
	struct rusage ru;
	pid_t pid, c;
	int r, st;

	case_dir("c309_proc6");
	errno = 0;
	r = wait4(-1, &st, WNOHANG, NULL);
	emit("c309.proc.wait4_nohang r=%d errno=%d", r, errno);
	errno = 0;
	r = wait4(-1, &st, 0xdead, NULL);
	emit("c309.proc.wait4_badopt r=%d errno=%d", r, errno);
	errno = 0;
	r = waitpid(99999, &st, 0);
	emit("c309.proc.wait_badpid r=%d errno=%d", r, errno);
	errno = 0;
	r = waitid(P_PID, 99999, NULL, WEXITED | WNOHANG);
	emit("c309.proc.waitid_null r=%d errno=%d", r, errno);
	memset(&ru, 0, sizeof(ru));
	errno = 0;
	r = getrusage(-1, &ru);
	emit("c309.proc.rusage_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = getrusage(RUSAGE_CHILDREN, &ru);
	emit("c309.proc.rusage_children r=%d errno=%d", r, errno);
	errno = 0;
	pid = getsid(-1);
	emit("c309.proc.getsid_neg ok=%d errno=%d", pid >= 0, errno);
	errno = 0;
	pid = getsid(getpid());
	emit("c309.proc.getsid_self ok=%d errno=%d", pid == getsid(0), errno);
	errno = 0;
	pid = getpgid(-1);
	emit("c309.proc.getpgid_neg r=%d errno=%d", pid, errno);
	errno = 0;
	pid = getpgid(99999);
	emit("c309.proc.getpgid_bad r=%d errno=%d", pid, errno);
	errno = 0;
	r = setpgid(-1, 0);
	emit("c309.proc.setpgid_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = setpgid(getpid(), -1);
	emit("c309.proc.setpgid_negpg r=%d errno=%d", r, errno);
	errno = 0;
	r = getpriority(-1, 0);
	emit("c309.proc.pri_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = getpriority(PRIO_USER, 99999);
	emit("c309.proc.pri_baduser r=%d errno=%d", r, errno);
	errno = 0;
	r = setpriority(-1, 0, 0);
	emit("c309.proc.setpri_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = kill(0, 0);
	emit("c309.proc.kill0 r=%d errno=%d", r, errno);
	errno = 0;
	r = kill(99999, 0);
	emit("c309.proc.kill_bad r=%d errno=%d", r, errno);
	{
		posix_spawn_file_actions_t fa;

		posix_spawn_file_actions_init(&fa);
		errno = 0;
		r = posix_spawn(NULL, "/nonexistent/x", &fa, NULL,
		    (char *[]){ "x", NULL }, environ);
		emit("c309.proc.spawn_nullpid r=%d errno=%d", r, errno);
		errno = 0;
		r = posix_spawn(&pid, "/nonexistent/x", &fa, NULL,
		    (char *[]){ "x", NULL }, environ);
		emit("c309.proc.spawn_noent r=%d errno=%d", r, errno);
		posix_spawn_file_actions_destroy(&fa);
	}
	c = fork();
	if (c == 0) {
		char *av[] = { NULL };

		execve("/nonexistent/x", av, environ);
		_exit(errno == ENOENT ? 0 : 1);
	}
	if (c > 0) {
		int st2;

		waitpid(c, &st2, 0);
		emit("c309.proc.execve_child ok=%d",
		    WIFEXITED(st2) && WEXITSTATUS(st2) == 0);
	}
	c = fork();
	if (c == 0) {
		_exit(7);
	}
	if (c > 0) {
		int st2;

		waitpid(c, &st2, 0);
		emit("c309.proc.wait_exit code=%d",
		    WIFEXITED(st2) ? WEXITSTATUS(st2) : -1);
	}
}

static void
case_c309_clock7(void)
{
	struct timespec ts, res;
	int r;

	case_dir("c309_clock7");
	errno = 0;
	r = clock_gettime(-1, &ts);
	emit("c309.clk.neg r=%d errno=%d", r, errno);
	errno = 0;
	r = clock_gettime(99999, &ts);
	emit("c309.clk.big r=%d errno=%d", r, errno);
	errno = 0;
	r = clock_gettime(CLOCK_MONOTONIC, NULL);
	emit("c309.clk.null r=%d errno=%d", r, errno);
	errno = 0;
	r = clock_getres(-1, &res);
	emit("c309.clk.res_neg r=%d errno=%d", r, errno);
	memset(&res, 0, sizeof(res));
	errno = 0;
	r = clock_getres(CLOCK_MONOTONIC, &res);
	emit("c309.clk.res_mono r=%d errno=%d nz=%d", r, errno,
	    res.tv_nsec > 0);
	errno = 0;
	r = clock_gettime(CLOCK_MONOTONIC_RAW, &ts);
	emit("c309.clk.raw r=%d errno=%d sec_gt0=%d", r, errno, ts.tv_sec > 0);
	errno = 0;
	r = clock_gettime(CLOCK_UPTIME_RAW, &ts);
	emit("c309.clk.uptime r=%d errno=%d sec_ge0=%d", r, errno,
	    ts.tv_sec >= 0);
	errno = 0;
	r = clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
	emit("c309.clk.pcpu r=%d errno=%d", r, errno);
	errno = 0;
	r = clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
	emit("c309.clk.tcpu r=%d errno=%d", r, errno);
	ts.tv_sec = 0;
	ts.tv_nsec = -1;
	errno = 0;
	r = nanosleep(&ts, NULL);
	emit("c309.clk.nano_neg r=%d errno=%d", r, errno);
	ts.tv_sec = 0;
	ts.tv_nsec = 1000000000;
	errno = 0;
	r = nanosleep(&ts, NULL);
	emit("c309.clk.nano_big r=%d errno=%d", r, errno);
	errno = 0;
	r = nanosleep(NULL, NULL);
	emit("c309.clk.nano_null r=%d errno=%d", r, errno);
	{
		struct itimerval it;

		memset(&it, 0, sizeof(it));
		errno = 0;
		r = setitimer(-1, &it, NULL);
		emit("c309.clk.itimer_bad r=%d errno=%d", r, errno);
		errno = 0;
		r = getitimer(-1, &it);
		emit("c309.clk.gitimer_bad r=%d errno=%d", r, errno);
	}
	{
		uint64_t now = mach_absolute_time();

		emit("c309.clk.wait_past kr=%d",
		    (int)mach_wait_until(now > 1000000 ? now - 1000000 : 0));
	}
	{
		struct timeval tv;

		errno = 0;
		r = gettimeofday(NULL, NULL);
		emit("c309.clk.gtod_null r=%d errno=%d", r, errno);
		errno = 0;
		r = gettimeofday(&tv, NULL);
		emit("c309.clk.gtod r=%d errno=%d sec_gt0=%d", r, errno,
		    tv.tv_sec > 0);
		errno = 0;
		r = settimeofday(NULL, NULL);
		emit("c309.clk.stod_null r=%d errno=%d", r, errno);
	}
}

static void
case_c309_mm5(void)
{
	size_t pg = (size_t)getpagesize();
	char *p, *q;
	int fd, r;
	char vec[8];

	case_dir("c309_mm5");
	write_file("f", "abc", 0600);
	fd = open("f", O_RDWR);
	p = mmap(NULL, pg, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	if (p == MAP_FAILED) {
		emit("c309.mm.map errno=%d", errno);
		return;
	}
	errno = 0;
	r = mprotect(p + 1, pg, PROT_READ);
	emit("c309.mm.prot_unalign r=%d errno=%d", r, errno);
	errno = 0;
	r = mprotect(p, 0, PROT_READ);
	emit("c309.mm.prot_len0 r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, pg, -1);
	emit("c309.mm.madv_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, pg, MADV_RANDOM);
	emit("c309.mm.madv_random r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, pg, MADV_SEQUENTIAL);
	emit("c309.mm.madv_seq r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, pg, MADV_WILLNEED);
	emit("c309.mm.madv_willneed r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, pg, MADV_DONTNEED);
	emit("c309.mm.madv_dontneed r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, pg, MADV_FREE);
	emit("c309.mm.madv_free r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, pg, MADV_FREE_REUSABLE);
	emit("c309.mm.madv_reusable r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, pg, MADV_FREE_REUSE);
	emit("c309.mm.madv_reuse r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, pg, MADV_ZERO);
	emit("c309.mm.madv_zero r=%d errno=%d", r, errno);
	errno = 0;
	r = madvise(p, pg, MADV_PAGEOUT);
	emit("c309.mm.madv_pageout r=%d errno=%d", r, errno);
	errno = 0;
	r = msync(p, pg, MS_SYNC);
	emit("c309.mm.msync_anon r=%d errno=%d", r, errno);
	errno = 0;
	r = mincore(p + 1, pg, vec);
	emit("c309.mm.mincore_unalign r=%d errno=%d", r, errno);
	errno = 0;
	r = mlock(p, pg);
	emit("c309.mm.mlock r=%d errno=%d", r, errno);
	errno = 0;
	r = munlock(p, pg);
	emit("c309.mm.munlock r=%d errno=%d", r, errno);
	errno = 0;
	q = mmap(p, pg, PROT_READ, MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0);
	emit("c309.mm.fixed ok=%d errno=%d", q != MAP_FAILED, errno);
	errno = 0;
	q = mmap(p + 1, pg, PROT_READ, MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0);
	emit("c309.mm.fixed_unalign ok=%d errno=%d", q != MAP_FAILED, errno);
	errno = 0;
	q = mmap(NULL, pg, PROT_READ, MAP_SHARED, fd, (off_t)-pg);
	emit("c309.mm.negoff ok=%d errno=%d", q != MAP_FAILED, errno);
	errno = 0;
	q = mmap(NULL, pg, PROT_READ, MAP_SHARED, fd, 1);
	emit("c309.mm.unalign_off ok=%d errno=%d", q != MAP_FAILED, errno);
	errno = 0;
	q = mmap(NULL, pg, PROT_WRITE, MAP_SHARED, fd, 0);
	emit("c309.mm.shared_rdonly ok=%d errno=%d", q != MAP_FAILED, errno);
	{
		vm_size_t size = 0;
		mach_port_t obj = MACH_PORT_NULL;
		kern_return_t kr;

		kr = mach_make_memory_entry_64(mach_task_self(), &size, 0,
		    VM_PROT_READ, &obj, MACH_PORT_NULL);
		emit("c309.mm.mem_entry kr=%d size_nz=%d", (int)kr,
		    size != 0);
		if (obj != MACH_PORT_NULL) {
			mach_port_deallocate(mach_task_self(), obj);
		}
	}
	close(fd);
	munmap(p, pg);
}

static void
case_c309_sock5(void)
{
	int fd, p2[2], r;
	struct sockaddr_un un;
	socklen_t sl;

	case_dir("c309_sock5");
	errno = 0;
	fd = socket(-1, SOCK_STREAM, 0);
	emit("c309.sock.dom_neg ok=%d errno=%d", fd >= 0, errno);
	errno = 0;
	fd = socket(AF_INET, -1, 0);
	emit("c309.sock.type_neg ok=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		close(fd);
	}
	errno = 0;
	fd = socket(AF_UNIX, SOCK_STREAM, 99);
	emit("c309.sock.proto_bad ok=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		close(fd);
	}
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd >= 0) {
		errno = 0;
		r = listen(fd, -1);
		emit("c309.sock.listen_unbound r=%d errno=%d", r, errno);
		errno = 0;
		r = accept(fd, NULL, NULL);
		emit("c309.sock.accept_nonlisten r=%d errno=%d", r, errno);
		memset(&un, 0, sizeof(un));
		un.sun_family = AF_UNIX;
		sl = sizeof(un);
		errno = 0;
		r = getsockname(fd, (struct sockaddr *)&un, &sl);
		emit("c309.sock.name_unbound r=%d errno=%d fam=%d", r, errno,
		    r == 0 ? un.sun_family : -1);
		sl = sizeof(un);
		errno = 0;
		r = getpeername(fd, (struct sockaddr *)&un, &sl);
		emit("c309.sock.peer_unconn r=%d errno=%d", r, errno);
		errno = 0;
		r = shutdown(fd, -1);
		emit("c309.sock.shut_bad r=%d errno=%d", r, errno);
		errno = 0;
		r = setsockopt(fd, -1, -1, NULL, 0);
		emit("c309.sock.so_bad r=%d errno=%d", r, errno);
		errno = 0;
		r = getsockopt(fd, -1, -1, NULL, NULL);
		emit("c309.sock.go_bad r=%d errno=%d", r, errno);
		errno = 0;
		r = (int)sendto(fd, "x", (size_t)-1, 0, NULL, 0);
		emit("c309.sock.send_neg r=%d errno=%d", r, errno);
		errno = 0;
		r = (int)recvfrom(fd, NULL, 4, 0, NULL, NULL);
		emit("c309.sock.recv_null r=%d errno=%d", r, errno);
		close(fd);
	}
	errno = 0;
	r = socketpair(-1, -1, -1, p2);
	emit("c309.sock.pair_bad r=%d errno=%d", r, errno);
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, p2) == 0) {
		char b[8];

		signal(SIGPIPE, SIG_IGN);
		shutdown(p2[0], SHUT_WR);
		errno = 0;
		r = (int)read(p2[1], b, sizeof(b));
		emit("c309.sock.eof r=%d errno=%d", r, errno);
		errno = 0;
		r = (int)write(p2[0], "x", 1);
		emit("c309.sock.epipe r=%d errno=%d", r, errno);
		signal(SIGPIPE, SIG_DFL);
		close(p2[0]);
		close(p2[1]);
	}
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd >= 0) {
		memset(&un, 'a', sizeof(un));
		un.sun_family = AF_UNIX;
		un.sun_path[0] = '/';
		errno = 0;
		r = bind(fd, (struct sockaddr *)&un, sizeof(un));
		emit("c309.sock.bind_long r=%d errno=%d", r, errno);
		errno = 0;
		r = bind(fd, (struct sockaddr *)&un, 0);
		emit("c309.sock.bind_len0 r=%d errno=%d", r, errno);
		errno = 0;
		r = connect(fd, (struct sockaddr *)&un, 2);
		emit("c309.sock.conn_short r=%d errno=%d", r, errno);
		memset(&un, 0, sizeof(un));
		un.sun_family = AF_UNIX;
		snprintf(un.sun_path, sizeof(un.sun_path),
		    "%s/no-such-sock", g_td);
		errno = 0;
		r = connect(fd, (struct sockaddr *)&un, sizeof(un));
		emit("c309.sock.conn_noent r=%d errno=%d", r, errno);
		close(fd);
	}
}

static void
case_c309_ipc2(void)
{
	mach_port_t p = MACH_PORT_NULL, old = MACH_PORT_NULL;
	mach_port_t sem = MACH_PORT_NULL;
	kern_return_t kr;
	mach_port_type_t ptype = 0;
	mach_port_urefs_t refs = 0;

	case_dir("c309_ipc2");
	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p);
	emit("c309.ipc.alloc kr=%d nz=%d", (int)kr, p != MACH_PORT_NULL);
	kr = mach_port_insert_right(mach_task_self(), p, p, -1);
	emit("c309.ipc.ins_right_bad kr=%d", (int)kr);
	kr = mach_port_insert_right(mach_task_self(), p, p,
	    MACH_MSG_TYPE_MAKE_SEND);
	emit("c309.ipc.ins_right kr=%d", (int)kr);
	kr = mach_port_deallocate(mach_task_self(), MACH_PORT_NULL);
	emit("c309.ipc.dealloc_null kr=%d", (int)kr);
	kr = mach_port_deallocate(mach_task_self(), 999999);
	emit("c309.ipc.dealloc_bad kr=%d", (int)kr);
	kr = mach_port_request_notification(mach_task_self(), p,
	    MACH_NOTIFY_PORT_DESTROYED, 0, MACH_PORT_NULL,
	    MACH_MSG_TYPE_MAKE_SEND_ONCE, &old);
	emit("c309.ipc.notify_null kr=%d", (int)kr);
	kr = mach_port_request_notification(mach_task_self(), p, -1, 0, p,
	    MACH_MSG_TYPE_MAKE_SEND_ONCE, &old);
	emit("c309.ipc.notify_bad kr=%d", (int)kr);
	kr = mach_port_type(mach_task_self(), p, &ptype);
	emit("c309.ipc.type kr=%d ptype=%x", (int)kr, (unsigned)ptype);
	kr = mach_port_get_refs(mach_task_self(), p, MACH_PORT_RIGHT_SEND,
	    &refs);
	emit("c309.ipc.refs_send kr=%d refs=%u", (int)kr, (unsigned)refs);
	kr = mach_port_get_refs(mach_task_self(), p, MACH_PORT_RIGHT_RECEIVE,
	    &refs);
	emit("c309.ipc.refs_recv kr=%d refs=%u", (int)kr, (unsigned)refs);
	kr = mach_port_mod_refs(mach_task_self(), p, MACH_PORT_RIGHT_RECEIVE, 1);
	emit("c309.ipc.mod_recv_plus kr=%d", (int)kr);
	kr = mach_port_mod_refs(mach_task_self(), p, MACH_PORT_RIGHT_RECEIVE,
	    -1);
	emit("c309.ipc.mod_recv_minus kr=%d", (int)kr);
	{
		mach_port_name_t *names = NULL;
		mach_port_type_t *types = NULL;
		mach_msg_type_number_t ncnt = 0, tcnt = 0;

		kr = mach_port_names(mach_task_self(), &names, &ncnt,
		    &types, &tcnt);
		emit("c309.ipc.names kr=%d nz=%d", (int)kr, ncnt > 0);
		if (kr == KERN_SUCCESS) {
			vm_deallocate(mach_task_self(),
			    (vm_address_t)names, ncnt * sizeof(*names));
			vm_deallocate(mach_task_self(),
			    (vm_address_t)types, tcnt * sizeof(*types));
		}
	}
	kr = semaphore_create(mach_task_self(), &sem, -1, 0);
	emit("c309.ipc.sem_badpolicy kr=%d", (int)kr);
	kr = semaphore_create(mach_task_self(), &sem, SYNC_POLICY_FIFO, 0);
	emit("c309.ipc.sem_create kr=%d nz=%d", (int)kr, sem != MACH_PORT_NULL);
	kr = semaphore_signal(MACH_PORT_NULL);
	emit("c309.ipc.sem_sig_null kr=%d", (int)kr);
	kr = semaphore_wait(MACH_PORT_NULL);
	emit("c309.ipc.sem_wait_null kr=%d", (int)kr);
	{
		mach_timespec_t mts;

		mts.tv_sec = 0;
		mts.tv_nsec = 1000000;
		kr = semaphore_timedwait(sem, mts);
		emit("c309.ipc.sem_timed kr=%d", (int)kr);
	}
	kr = semaphore_signal(sem);
	emit("c309.ipc.sem_sig kr=%d", (int)kr);
	kr = semaphore_wait(sem);
	emit("c309.ipc.sem_wait kr=%d", (int)kr);
	kr = semaphore_signal_all(sem);
	emit("c309.ipc.sem_sigall kr=%d", (int)kr);
	kr = semaphore_destroy(mach_task_self(), sem);
	emit("c309.ipc.sem_destroy kr=%d", (int)kr);
	kr = mach_port_destroy(mach_task_self(), p);
	emit("c309.ipc.destroy kr=%d", (int)kr);
}

static void
case_c309_fd5(void)
{
	int fd, fd2, r, fl;
	char path[PATH_MAX];

	case_dir("c309_fd5");
	write_file("f", "x", 0600);
	fd = open("f", O_RDONLY);
	fd2 = open("f", O_WRONLY);
	errno = 0;
	r = dup2(fd, fd);
	emit("c309.fd.dup2_same eq=%d errno=%d", r == fd, errno);
	errno = 0;
	r = dup2(fd, -1);
	emit("c309.fd.dup2_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = dup2(-1, fd2);
	emit("c309.fd.dup2_src_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_DUPFD, 100);
	emit("c309.fd.dupfd ge100=%d errno=%d", r >= 100, errno);
	if (r >= 0) {
		close(r);
	}
	errno = 0;
	r = fcntl(fd, F_DUPFD, -1);
	emit("c309.fd.dupfd_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_DUPFD_CLOEXEC, 200);
	emit("c309.fd.dupfd_cloexec ge200=%d errno=%d", r >= 200, errno);
	if (r >= 0) {
		emit("c309.fd.cloexec flag=%d",
		    !!(fcntl(r, F_GETFD) & FD_CLOEXEC));
		close(r);
	}
	fl = fcntl(fd, F_GETFL);
	emit("c309.fd.getfl accmode=%d", fl & O_ACCMODE);
	errno = 0;
	r = fcntl(fd, F_SETFL, O_NONBLOCK);
	emit("c309.fd.setfl_nb r=%d errno=%d nb=%d", r, errno,
	    !!(fcntl(fd, F_GETFL) & O_NONBLOCK));
	fcntl(fd, F_SETFL, 0);
	errno = 0;
	r = fcntl(fd, F_GETOWN);
	emit("c309.fd.getown r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_SETOWN, 0);
	emit("c309.fd.setown r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_GETPATH, path);
	emit("c309.fd.getpath r=%d errno=%d absol=%d", r, errno,
	    r == 0 && path[0] == '/');
	errno = 0;
	r = fcntl(-1, F_GETPATH, path);
	emit("c309.fd.getpath_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_GETPATH, NULL);
	emit("c309.fd.getpath_null r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_NOCACHE, 1);
	emit("c309.fd.nocache r=%d errno=%d", r, errno);
	errno = 0;
	r = fcntl(fd, F_RDAHEAD, 1);
	emit("c309.fd.rdahead r=%d errno=%d", r, errno);
	errno = 0;
	r = fsync(fd);
	emit("c309.fd.fsync_rdonly r=%d errno=%d", r, errno);
	errno = 0;
	r = fsync(fd2);
	emit("c309.fd.fsync_wr r=%d errno=%d", r, errno);
	errno = 0;
	r = fdatasync(fd2);
	emit("c309.fd.fdatasync r=%d errno=%d", r, errno);
	{
		struct flock lk;

		memset(&lk, 0, sizeof(lk));
		lk.l_type = F_WRLCK;
		lk.l_whence = SEEK_SET;
		errno = 0;
		r = fcntl(fd, F_SETLK, &lk);
		emit("c309.fd.setlk_rdonly r=%d errno=%d", r, errno);
		errno = 0;
		r = fcntl(fd2, F_SETLK, &lk);
		emit("c309.fd.setlk_wr r=%d errno=%d", r, errno);
		lk.l_type = F_UNLCK;
		errno = 0;
		r = fcntl(fd2, F_SETLK, &lk);
		emit("c309.fd.unlk r=%d errno=%d", r, errno);
		memset(&lk, 0, sizeof(lk));
		lk.l_type = F_WRLCK;
		lk.l_whence = SEEK_SET;
		errno = 0;
		r = fcntl(fd2, F_GETLK, &lk);
		emit("c309.fd.getlk r=%d errno=%d type=%d", r, errno,
		    lk.l_type);
	}
	close(fd2);
	errno = 0;
	r = close(fd2);
	emit("c309.fd.close_twice r=%d errno=%d", r, errno);
	close(fd);
}

static void
case_c309_filex3(void)
{
	struct stat st;
	char buf[8];
	int fd, dfd, r;

	case_dir("c309_filex3");
	mkdir("d", 0700);
	write_file("f", "x", 0600);
	symlink("f", "lnk");
	dfd = open("d", O_RDONLY | O_DIRECTORY);
	errno = 0;
	r = openat(-1, "f", O_RDONLY);
	emit("c309.file.openat_badfd ok=%d errno=%d", r >= 0, errno);
	if (r >= 0) {
		close(r);
	}
	errno = 0;
	r = openat(dfd, NULL, O_RDONLY);
	emit("c309.file.openat_null r=%d errno=%d", r >= 0 ? 1 : r, errno);
	errno = 0;
	r = openat(dfd, "", O_RDONLY);
	emit("c309.file.openat_empty r=%d errno=%d", r >= 0 ? 1 : r, errno);
	errno = 0;
	r = open("f", O_DIRECTORY);
	emit("c309.file.dir_on_file ok=%d errno=%d", r >= 0, errno);
	errno = 0;
	r = open("lnk", O_NOFOLLOW);
	emit("c309.file.nofollow ok=%d errno=%d", r >= 0, errno);
	errno = 0;
	r = open("lnk", O_RDONLY);
	emit("c309.file.follow ok=%d errno=%d", r >= 0, errno);
	if (r >= 0) {
		close(r);
	}
	errno = 0;
	r = open("d", O_WRONLY | O_DIRECTORY);
	emit("c309.file.dir_wr ok=%d errno=%d", r >= 0, errno);
	errno = 0;
	r = unlinkat(-1, "f", 0);
	emit("c309.file.unlinkat_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = unlinkat(dfd, "f", AT_REMOVEDIR);
	emit("c309.file.unlinkat_notdir r=%d errno=%d", r, errno);
	errno = 0;
	r = unlinkat(dfd, "nope", 0);
	emit("c309.file.unlinkat_missing r=%d errno=%d", r, errno);
	errno = 0;
	r = renameat(-1, "f", dfd, "g");
	emit("c309.file.renameat_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = renameat(dfd, "f", dfd, "g");
	emit("c309.file.renameat_cross r=%d errno=%d", r, errno);
	errno = 0;
	r = linkat(-1, "f", dfd, "h", 0);
	emit("c309.file.linkat_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = linkat(AT_FDCWD, "lnk", AT_FDCWD, "h2", 0);
	emit("c309.file.linkat_nofollow r=%d errno=%d", r, errno);
	errno = 0;
	r = linkat(AT_FDCWD, "lnk", AT_FDCWD, "h3", AT_SYMLINK_FOLLOW);
	emit("c309.file.linkat_follow r=%d errno=%d", r, errno);
	errno = 0;
	r = symlinkat("target", dfd, NULL);
	emit("c309.file.symlinkat_null r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)readlink("lnk", buf, 0);
	emit("c309.file.readlink_zero r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)readlink("lnk", NULL, 4);
	emit("c309.file.readlink_null r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)readlink("f", buf, sizeof(buf));
	emit("c309.file.readlink_reg r=%d errno=%d", r, errno);
	fd = open("f", O_RDONLY);
	errno = 0;
	r = fstatat(fd, "x", &st, 0);
	emit("c309.file.fstatat_regfd r=%d errno=%d", r, errno);
	errno = 0;
	r = fstatat(-1, "f", &st, 0);
	emit("c309.file.fstatat_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = fchmodat(-1, "f", 0600, 0);
	emit("c309.file.fchmodat_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = fchownat(-1, "f", -1, -1, 0);
	emit("c309.file.fchownat_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = utimensat(-1, "f", NULL, 0);
	emit("c309.file.utimensat_badfd r=%d errno=%d", r, errno);
	close(fd);
	close(dfd);
}

static void
case_c309_vec2(void)
{
	struct iovec iov[3];
	int fd, fdw, pp[2];
	ssize_t n;
	char b[8];

	case_dir("c309_vec2");
	write_file("f", "abcdef", 0600);
	fd = open("f", O_RDONLY);
	iov[0].iov_base = b;
	iov[0].iov_len = 4;
	errno = 0;
	n = readv(fd, iov, -1);
	emit("c309.vec.rv_negcnt n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = readv(fd, NULL, 1);
	emit("c309.vec.rv_nulllist n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = readv(fd, iov, 0);
	emit("c309.vec.rv_zero n=%ld errno=%d", (long)n, errno);
	iov[0].iov_base = b;
	iov[0].iov_len = 0;
	errno = 0;
	n = readv(fd, iov, 1);
	emit("c309.vec.rv_len0 n=%ld errno=%d", (long)n, errno);
	iov[0].iov_base = NULL;
	iov[0].iov_len = 4;
	errno = 0;
	n = readv(fd, iov, 1);
	emit("c309.vec.rv_nullbase n=%ld errno=%d", (long)n, errno);
	iov[0].iov_base = b;
	iov[0].iov_len = 4;
	iov[1].iov_base = b + 4;
	iov[1].iov_len = 4;
	lseek(fd, 0, SEEK_SET);
	errno = 0;
	n = readv(fd, iov, 2);
	emit("c309.vec.rv_two n=%ld errno=%d", (long)n, errno);
	close(fd);
	fdw = open("w", O_CREAT | O_TRUNC | O_WRONLY, 0600);
	iov[0].iov_base = (void *)"abc";
	iov[0].iov_len = 3;
	iov[1].iov_base = (void *)"de";
	iov[1].iov_len = 2;
	errno = 0;
	n = writev(fdw, iov, 2);
	emit("c309.vec.wv_two n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = writev(fdw, iov, -1);
	emit("c309.vec.wv_negcnt n=%ld errno=%d", (long)n, errno);
	iov[0].iov_len = 0;
	errno = 0;
	n = writev(fdw, iov, 1);
	emit("c309.vec.wv_len0 n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = writev(-1, iov, 1);
	emit("c309.vec.wv_badfd n=%ld errno=%d", (long)n, errno);
	close(fdw);
	if (pipe(pp) == 0) {
		iov[0].iov_base = b;
		iov[0].iov_len = 4;
		(void)write(pp[1], "xy", 2);
		errno = 0;
		n = readv(pp[0], iov, 1);
		emit("c309.vec.rv_pipe n=%ld errno=%d", (long)n, errno);
		close(pp[0]);
		close(pp[1]);
	}
	fd = open("f", O_RDONLY);
	iov[0].iov_base = b;
	iov[0].iov_len = 3;
	iov[1].iov_base = b + 3;
	iov[1].iov_len = 3;
	errno = 0;
	n = preadv(fd, iov, -1, 0);
	emit("c309.vec.pv_negcnt n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = preadv(fd, NULL, 1, 0);
	emit("c309.vec.pv_nulllist n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = preadv(fd, iov, 0, 0);
	emit("c309.vec.pv_cnt0 n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = preadv(fd, NULL, IOV_MAX + 1, 0);
	emit("c309.vec.pv_cntmax n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = preadv(fd, iov, 2, 4);
	emit("c309.vec.pv_partial n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = preadv(fd, iov, 2, 100);
	emit("c309.vec.pv_eof n=%ld errno=%d", (long)n, errno);
	iov[0].iov_base = b;
	iov[0].iov_len = 0;
	iov[1].iov_base = b;
	iov[1].iov_len = 2;
	errno = 0;
	n = preadv(fd, iov, 2, 1);
	emit("c309.vec.pv_midzero n=%ld errno=%d", (long)n, errno);
	iov[0].iov_base = NULL;
	iov[0].iov_len = 2;
	errno = 0;
	n = preadv(fd, iov, 1, 0);
	emit("c309.vec.pv_nullbase n=%ld errno=%d", (long)n, errno);
	close(fd);
	fdw = open("w2", O_CREAT | O_TRUNC | O_WRONLY, 0600);
	iov[0].iov_base = (void *)"ab";
	iov[0].iov_len = 2;
	errno = 0;
	n = pwritev(fdw, iov, -1, 0);
	emit("c309.vec.pw_negcnt n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = pwritev(fdw, NULL, 1, 0);
	emit("c309.vec.pw_nulllist n=%ld errno=%d", (long)n, errno);
	errno = 0;
	n = pwritev(fdw, iov, 0, 0);
	emit("c309.vec.pw_cnt0 n=%ld errno=%d", (long)n, errno);
	fd = open("f", O_RDONLY);
	errno = 0;
	n = pwritev(fd, iov, 1, 0);
	emit("c309.vec.pw_rdonly n=%ld errno=%d", (long)n, errno);
	close(fd);
	close(fdw);
}

static void
case_c309_sp4(void)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	pid_t pid;
	int r, st, p[2];

	case_dir("c309_sp4");
	write_file("f", "x", 0600);
	posix_spawn_file_actions_init(&fa);
	errno = 0;
	r = posix_spawn_file_actions_addclose(&fa, -1);
	emit("c309.sp.addclose_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawn_file_actions_adddup2(&fa, -1, 0);
	emit("c309.sp.adddup2_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawn_file_actions_adddup2(&fa, 5, 5);
	emit("c309.sp.adddup2_same r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawn_file_actions_addopen(&fa, -1, "f", O_RDONLY, 0);
	emit("c309.sp.addopen_negfd r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawn_file_actions_addopen(&fa, 3, NULL, O_RDONLY, 0);
	emit("c309.sp.addopen_null r=%d errno=%d", r, errno);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawn_file_actions_init(&fa);
	errno = 0;
	r = posix_spawn(&pid, "/bin/echo", &fa, NULL,
	    (char *[]){ "echo", "hi", NULL }, environ);
	emit("c309.sp.spawn_echo r=%d errno=%d", r, errno);
	if (r == 0) {
		waitpid(pid, &st, 0);
		emit("c309.sp.echo_status ex=%d code=%d", WIFEXITED(st),
		    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
	}
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_init(&at);
	{
		sigset_t s;
		short fl = 0;

		sigemptyset(&s);
		errno = 0;
		r = posix_spawnattr_setsigmask(&at, &s);
		emit("c309.sp.attr_sigmask r=%d errno=%d", r, errno);
		errno = 0;
		r = posix_spawnattr_setsigdefault(&at, &s);
		emit("c309.sp.attr_sigdef r=%d errno=%d", r, errno);
		errno = 0;
		r = posix_spawnattr_setflags(&at, -1);
		emit("c309.sp.attr_flags_bad r=%d errno=%d", r, errno);
		errno = 0;
		r = posix_spawnattr_getflags(&at, &fl);
		emit("c309.sp.attr_getflags r=%d errno=%d f=%d", r, errno, fl);
	}
	posix_spawnattr_destroy(&at);
	errno = 0;
	r = posix_spawn(&pid, "f", NULL, NULL, (char *[]){ "f", NULL }, environ);
	emit("c309.sp.spawn_rel r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawnp(&pid, "no-such-cmd-xyz", NULL, NULL,
	    (char *[]){ "x", NULL }, environ);
	emit("c309.sp.spawnp_none r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawn(&pid, "/bin/echo", NULL, NULL, NULL, environ);
	emit("c309.sp.spawn_nullargv r=%d errno=%d", r, errno);
	if (r == 0) {
		waitpid(pid, &st, 0);
		emit("c309.sp.nullargv_status ex=%d", WIFEXITED(st));
	}
	{
		posix_spawn_file_actions_t f2;

		posix_spawn_file_actions_init(&f2);
		(void)pipe(p);
		posix_spawn_file_actions_adddup2(&f2, p[1], 1);
		posix_spawn_file_actions_addclose(&f2, p[0]);
		errno = 0;
		r = posix_spawn(&pid, "/bin/echo", &f2, NULL,
		    (char *[]){ "echo", "redirected", NULL }, environ);
		close(p[1]);
		if (r == 0) {
			char b[32] = "";
			ssize_t n;

			waitpid(pid, &st, 0);
			n = read(p[0], b, sizeof(b) - 1);
			if (n > 0) {
				b[n] = '\0';
			}
			emit("c309.sp.redirect got_eq=%d",
			    strcmp(b, "redirected\n") == 0);
		} else {
			emit("c309.sp.redirect r=%d errno=%d", r, errno);
		}
		close(p[0]);
		posix_spawn_file_actions_destroy(&f2);
	}
}

static void
case_c309_sel2(void)
{
	fd_set rd;
	struct timeval tv;
	struct pollfd p[2];
	int pp[2], r;

	case_dir("c309_sel2");
	if (pipe(pp) != 0) {
		emit("c309.sel.pipe errno=%d", errno);
		return;
	}
	FD_ZERO(&rd);
	tv.tv_sec = 0;
	tv.tv_usec = 0;
	errno = 0;
	r = select(-1, &rd, NULL, NULL, &tv);
	emit("c309.sel.neg r=%d errno=%d", r, errno);
	errno = 0;
	r = select(0, NULL, NULL, NULL, &tv);
	emit("c309.sel.null_all r=%d errno=%d", r, errno);
	tv.tv_sec = -1;
	tv.tv_usec = 0;
	errno = 0;
	r = select(1, &rd, NULL, NULL, &tv);
	emit("c309.sel.negtime r=%d errno=%d", r, errno);
	tv.tv_sec = 0;
	tv.tv_usec = -1;
	errno = 0;
	r = select(1, &rd, NULL, NULL, &tv);
	emit("c309.sel.negusec r=%d errno=%d", r, errno);
	FD_SET(pp[0], &rd);
	tv.tv_sec = 0;
	tv.tv_usec = 0;
	errno = 0;
	r = select(pp[0] + 1, &rd, NULL, NULL, &tv);
	emit("c309.sel.empty r=%d errno=%d", r, errno);
	(void)write(pp[1], "x", 1);
	FD_ZERO(&rd);
	FD_SET(pp[0], &rd);
	errno = 0;
	r = select(pp[0] + 1, &rd, NULL, NULL, &tv);
	emit("c309.sel.rdy r=%d errno=%d", r, errno);
	FD_ZERO(&rd);
	FD_SET(pp[0], &rd);
	errno = 0;
	r = select(pp[0] + 2, &rd, NULL, NULL, &tv);
	emit("c309.sel.wide r=%d errno=%d", r, errno);
	p[0].fd = pp[0];
	p[0].events = POLLIN;
	p[0].revents = 0;
	errno = 0;
	r = poll(p, 1, 0);
	emit("c309.sel.poll r=%d errno=%d rev=%x", r, errno, p[0].revents);
	p[0].fd = -1;
	p[0].events = POLLIN;
	p[0].revents = 0;
	errno = 0;
	r = poll(p, 1, 0);
	emit("c309.sel.poll_badfd r=%d errno=%d rev=%x", r, errno,
	    p[0].revents);
	errno = 0;
	r = poll(p, 1, -2);
	emit("c309.sel.poll_negto r=%d errno=%d", r, errno);
	{
		sigset_t s;
		struct timespec ts = { 0, 0 };

		sigemptyset(&s);
		errno = 0;
		r = pselect(0, NULL, NULL, NULL, &ts, &s);
		emit("c309.sel.pselect r=%d errno=%d", r, errno);
		errno = 0;
		r = pselect(0, NULL, NULL, NULL, &ts, (sigset_t *)-1);
		emit("c309.sel.pselect_badmask r=%d errno=%d", r, errno);
	}
	close(pp[0]);
	close(pp[1]);
}

static void
case_c309_sys3(void)
{
	int r, mib[2];
	size_t len;
	char buf[64];
	struct utsname un;

	case_dir("c309_sys3");
	errno = 0;
	r = sysctlbyname("no.such.name", NULL, NULL, NULL, 0);
	emit("c309.sys.name_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = sysctl(NULL, 0, NULL, NULL, NULL, 0);
	emit("c309.sys.null r=%d errno=%d", r, errno);
	mib[0] = -1;
	mib[1] = -1;
	errno = 0;
	r = sysctl(mib, 2, NULL, NULL, NULL, 0);
	emit("c309.sys.badmib r=%d errno=%d", r, errno);
	len = sizeof(buf);
	errno = 0;
	r = sysctlbyname("kern.ostype", buf, &len, NULL, 0);
	emit("c309.sys.ostype r=%d errno=%d len_gt0=%d", r, errno, len > 0);
	len = 0;
	errno = 0;
	r = sysctlbyname("kern.ostype", buf, &len, NULL, 0);
	emit("c309.sys.ostype_len0 r=%d errno=%d", r, errno);
	errno = 0;
	r = sysctlbyname("kern.ostype", NULL, NULL, NULL, 0);
	emit("c309.sys.ostype_null r=%d errno=%d", r, errno);
	errno = 0;
	r = uname(&un);
	emit("c309.sys.uname r=%d errno=%d sys_eq=%d", r, errno,
	    strcmp(un.sysname, "Darwin") == 0);
	errno = 0;
	r = gethostname(buf, sizeof(buf));
	emit("c309.sys.gethostname r=%d errno=%d", r, errno);
	errno = 0;
	r = gethostname(buf, 0);
	emit("c309.sys.gethostname0 r=%d errno=%d", r, errno);
	errno = 0;
	r = gethostname(NULL, 10);
	emit("c309.sys.gethostname_null r=%d errno=%d", r, errno);
	{
		char e[4];

		errno = 0;
		r = getentropy(e, sizeof(e));
		emit("c309.sys.entropy r=%d errno=%d", r, errno);
		errno = 0;
		r = getentropy(e, 257);
		emit("c309.sys.entropy_big r=%d errno=%d", r, errno);
		errno = 0;
		r = getentropy(NULL, 4);
		emit("c309.sys.entropy_null r=%d errno=%d", r, errno);
	}
	emit("c309.sys.dtablesize nz=%d", getdtablesize() > 0);
	emit("c309.sys.pagesize nz=%d", getpagesize() > 0);
	errno = 0;
	r = sched_yield();
	emit("c309.sys.yield r=%d errno=%d", r, errno);
	errno = 0;
	r = swtch();
	emit("c309.sys.swtch ok=%d errno=%d", r >= 0, errno);
	errno = 0;
	r = getloadavg((double *)buf, 0);
	emit("c309.sys.loadavg0 r=%d errno=%d", r, errno);
	{
		struct statfs sf;

		errno = 0;
		r = statfs(NULL, &sf);
		emit("c309.sys.statfs_null r=%d errno=%d", r, errno);
		errno = 0;
		r = statfs("/", &sf);
		emit("c309.sys.statfs_root r=%d errno=%d", r, errno);
		errno = 0;
		r = fstatfs(-1, &sf);
		emit("c309.sys.fstatfs_bad r=%d errno=%d", r, errno);
	}
	errno = 0;
	r = pathconf("/", -1);
	emit("c309.sys.pathconf_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = pathconf(NULL, _PC_NAME_MAX);
	emit("c309.sys.pathconf_null r=%d errno=%d", r, errno);
	errno = 0;
	r = fpathconf(-1, _PC_NAME_MAX);
	emit("c309.sys.fpathconf_bad r=%d errno=%d", r, errno);
}

static void
case_c309_more2(void)
{
	struct stat st;
	int fd, r;
	char buf[16];
	off_t o;

	case_dir("c309_more2");
	write_file("f", "0123456789", 0600);
	fd = open("f", O_RDWR);
	errno = 0;
	o = lseek(fd, -1, SEEK_SET);
	emit("c309.more.seek_neg r=%ld errno=%d", (long)o, errno);
	errno = 0;
	o = lseek(fd, 0, SEEK_END);
	emit("c309.more.seek_end r=%ld errno=%d", (long)o, errno);
	errno = 0;
	o = lseek(fd, 0, -1);
	emit("c309.more.seek_badwhence r=%ld errno=%d", (long)o, errno);
	errno = 0;
	r = ftruncate(fd, -1);
	emit("c309.more.ftrunc_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = ftruncate(fd, 4);
	emit("c309.more.ftrunc_short r=%d errno=%d", r, errno);
	errno = 0;
	r = ftruncate(fd, 20);
	emit("c309.more.ftrunc_extend r=%d errno=%d", r, errno);
	fstat(fd, &st);
	emit("c309.more.size_eq %d", st.st_size == 20);
	errno = 0;
	r = truncate("f", -1);
	emit("c309.more.trunc_neg r=%d errno=%d", r, errno);
	errno = 0;
	r = truncate("nope", 0);
	emit("c309.more.trunc_missing r=%d errno=%d", r, errno);
	errno = 0;
	r = fchmod(-1, 0600);
	emit("c309.more.fchmod_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = fchmod(fd, (mode_t)-1);
	emit("c309.more.fchmod_modebad r=%d errno=%d", r, errno);
	errno = 0;
	r = fchown(-1, -1, -1);
	emit("c309.more.fchown_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = fstat(-1, NULL);
	emit("c309.more.fstat_bad r=%d errno=%d", r, errno);
	errno = 0;
	r = fstat(fd, NULL);
	emit("c309.more.fstat_null r=%d errno=%d", r, errno);
	{
		int (*gde)(int, char *, int, long *) =
		    (int (*)(int, char *, int, long *))sym("getdirentries");
		int dfd = open(".", O_RDONLY);
		long base = 0;

		errno = 0;
		r = gde != NULL ? gde(-1, buf, sizeof(buf), NULL) : -99;
		emit("c309.more.dirent_bad r=%d errno=%d", r, errno);
		errno = 0;
		r = gde != NULL ? gde(fd, buf, sizeof(buf), NULL) : -99;
		emit("c309.more.dirent_reg r=%d errno=%d", r, errno);
		errno = 0;
		r = gde != NULL ? gde(dfd, buf, sizeof(buf), &base) : -99;
		emit("c309.more.dirent_dir gt0=%d errno=%d", r > 0, errno);
		errno = 0;
		r = gde != NULL ? gde(dfd, buf, 0, &base) : -99;
		emit("c309.more.dirent_len0 r=%d errno=%d", r, errno);
		errno = 0;
		r = gde != NULL ? gde(dfd, buf, sizeof(buf), NULL) : -99;
		emit("c309.more.dirent_nullbase r=%d errno=%d", r, errno);
		close(dfd);
	}
	errno = 0;
	r = fsync(-1);
	emit("c309.more.fsync_bad r=%d errno=%d", r, errno);
	{
		int pp[2];

		(void)pipe(pp);
		errno = 0;
		r = fsync(pp[1]);
		emit("c309.more.fsync_pipe r=%d errno=%d", r, errno);
		errno = 0;
		r = ftruncate(pp[1], 0);
		emit("c309.more.ftrunc_pipe r=%d errno=%d", r, errno);
		close(pp[0]);
		close(pp[1]);
	}
	close(fd);
}

/* ---- C317 additions (breadth 30) ----
 * Prototypes below are copied from the ravynOS SDK private headers
 * (sys/guarded.h, sys/fileport.h, apple/spawn_private.h, sys/event.h,
 * mach/mach_traps.h) and XNU bsd/kern/syscalls.master: the host SDK does
 * not ship them.  APIs the guest library may not export go through sym(). */

typedef uint64_t c317_guardid_t;
#define C317_GUARD_CLOSE (1u << 0) /* sys/guarded.h */
#define C317_GUARD_DUP (1u << 1)
#define C317_GUARD_WRITE (1u << 4)
extern int __open_extended(const char *, int, uid_t, gid_t, int, void *);
extern int __mkdir_extended(const char *, uid_t, gid_t, int, void *);
extern int __mkfifo_extended(const char *, uid_t, gid_t, int, void *);
extern int __fchmod_extended(int, uid_t, gid_t, int, void *);
extern int __fstat_extended(int, void *, void *, size_t);
extern int __lstat_extended(const char *, void *, void *, size_t);
extern int __chmod_extended(const char *, uid_t, gid_t, int, void *);

extern int guarded_open_np(const char *, const c317_guardid_t *, unsigned int, int, ...);
extern int guarded_open_dprotected_np(const char *, const c317_guardid_t *, unsigned int, int, int, int, ...);
extern int guarded_kqueue_np(const c317_guardid_t *, unsigned int);
extern int guarded_close_np(int, const c317_guardid_t *);
extern int change_fdguard_np(int, const c317_guardid_t *, unsigned int, const c317_guardid_t *, unsigned int, int *);
extern ssize_t guarded_write_np(int, const c317_guardid_t *, const void *, size_t);
extern ssize_t guarded_pwrite_np(int, const c317_guardid_t *, const void *, size_t, off_t);
extern ssize_t guarded_writev_np(int, const c317_guardid_t *, const struct iovec *, int);

extern int fileport_makeport(int, mach_port_t *);
extern int fileport_makefd(mach_port_t);
extern int posix_spawn_file_actions_add_fileportdup2_np(posix_spawn_file_actions_t *, mach_port_t, int);

extern int posix_spawnattr_getpcontrol_np(const posix_spawnattr_t *, int *);
extern int posix_spawnattr_getprocesstype_np(const posix_spawnattr_t *, int *);
extern int posix_spawnattr_getcpumonitor(posix_spawnattr_t *, uint64_t *, uint64_t *);
extern int posix_spawnattr_setcpumonitor(posix_spawnattr_t *, uint64_t, uint64_t);
extern int posix_spawnattr_setcpumonitor_default(posix_spawnattr_t *);
extern int posix_spawnattr_getmacpolicyinfo_np(const posix_spawnattr_t *, const char *, void **, size_t *);
extern int posix_spawnattr_get_qos_clamp_np(const posix_spawnattr_t *, uint64_t *);

struct kevent_qos_s;
extern int kevent_qos(int, const struct kevent_qos_s *, int, struct kevent_qos_s *, int, void *, size_t *, unsigned int);
extern int kevent_id(uint64_t, const struct kevent_qos_s *, int, struct kevent_qos_s *, int, void *, size_t *, unsigned int);
extern int __kqueue_workloop_ctl(uintptr_t, uint64_t, void *, size_t);

static void
case_c317_openx(void)
{
	struct stat st;
	int fd, r;

	case_dir("c317_openx");
	errno = 0;
	fd = __open_extended("f1", O_CREAT | O_RDWR, getuid(), getgid(),
	    0600, NULL);
	emit("c317.openx.open ok=%d errno=%d", fd >= 0, errno);
	errno = 0;
	r = __mkdir_extended("d1", -1, -1, 0700, NULL);
	emit("c317.openx.mkdir r=%d errno=%d", r, errno);
	errno = 0;
	r = __mkfifo_extended("p1", getuid(), getgid(), 0600, NULL);
	emit("c317.openx.mkfifo r=%d errno=%d", r, errno);
	if (fd >= 0) {
		errno = 0;
		r = __fchmod_extended(fd, getuid(), getgid(), 0640, NULL);
		emit("c317.openx.fchmod r=%d errno=%d", r, errno);
		memset(&st, 0, sizeof(st));
		r = fstat(fd, &st);
		emit("c317.openx.mode r=%d mode=%o", r,
		    (unsigned)(st.st_mode & 0777));
		memset(&st, 0, sizeof(st));
		errno = 0;
		r = __fstat_extended(fd, &st, NULL, 0);
		emit("c317.openx.fstat r=%d errno=%d", r, errno);
		close(fd);
	}
	memset(&st, 0, sizeof(st));
	errno = 0;
	r = __lstat_extended("f1", &st, NULL, 0);
	emit("c317.openx.lstat r=%d errno=%d", r, errno);
	errno = 0;
	r = __chmod_extended("f1", getuid(), getgid(), 0644, NULL);
	emit("c317.openx.chmod r=%d errno=%d", r, errno);
	errno = 0;
	r = __open_extended("no/such", O_RDONLY, -1, -1, 0, NULL);
	emit("c317.openx.open_missing ok=%d errno=%d", r >= 0, errno);
}

static void
case_c317_guarded(void)
{
	c317_guardid_t g = 0x317317317ULL;
	struct iovec iov;
	char b = 'z';
	int fd, kq, r, fdflags = 0;

	case_dir("c317_guarded");
	write_file("gf", "hello", 0600);
	errno = 0;
	fd = guarded_open_np("gf", &g, C317_GUARD_DUP | C317_GUARD_WRITE,
	    O_RDWR | O_CLOEXEC);
	emit("c317.guarded.open ok=%d errno=%d", fd >= 0, errno);
	if (fd < 0) {
		return;
	}
	errno = 0;
	r = (int)guarded_write_np(fd, &g, &b, 1);
	emit("c317.guarded.write r=%d errno=%d", r, errno);
	errno = 0;
	r = (int)guarded_pwrite_np(fd, &g, &b, 1, 0);
	emit("c317.guarded.pwrite r=%d errno=%d", r, errno);
	iov.iov_base = &b;
	iov.iov_len = 1;
	errno = 0;
	r = (int)guarded_writev_np(fd, &g, &iov, 1);
	emit("c317.guarded.writev r=%d errno=%d", r, errno);
	errno = 0;
	r = change_fdguard_np(fd, &g, C317_GUARD_DUP | C317_GUARD_WRITE, NULL, 0,
	    &fdflags);
	emit("c317.guarded.clear r=%d errno=%d fdflags=%x", r, errno, fdflags);
	errno = 0;
	r = guarded_close_np(fd, &g);
	emit("c317.guarded.close_cleared r=%d errno=%d", r, errno);
	errno = 0;
	fd = guarded_open_np("gf", &g, C317_GUARD_DUP, O_RDONLY | O_CLOEXEC);
	emit("c317.guarded.open2 ok=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		errno = 0;
		r = guarded_close_np(fd, &g);
		emit("c317.guarded.close r=%d errno=%d", r, errno);
	}
	errno = 0;
	fd = guarded_open_np("gf", &g, C317_GUARD_DUP, O_RDONLY);
	emit("c317.guarded.open_nocloexec ok=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		guarded_close_np(fd, &g);
	}
	errno = 0;
	kq = guarded_kqueue_np(&g, C317_GUARD_DUP);
	emit("c317.guarded.kqueue ok=%d errno=%d", kq >= 0, errno);
	if (kq >= 0) {
		errno = 0;
		r = guarded_close_np(kq, &g);
		emit("c317.guarded.kq_close r=%d errno=%d", r, errno);
	}
}

static void
case_c317_fileport(void)
{
	posix_spawn_file_actions_t fa;
	struct stat st;
	mach_port_t port = 0, pport = 0;
	int fd, fd2, pp[2], r, st2;
	pid_t pid;
	char exe[PATH_MAX];
	uint32_t sz = sizeof(exe);

	case_dir("c317_fileport");
	write_file("fp", "abcdef", 0600);
	fd = open("fp", O_RDONLY);
	errno = 0;
	r = fileport_makeport(fd, &port);
	emit("c317.fileport.makeport r=%d errno=%d nonzero=%d", r, errno,
	    port != 0);
	errno = 0;
	fd2 = fileport_makefd(port);
	memset(&st, 0, sizeof(st));
	emit("c317.fileport.makefd ok=%d errno=%d size=%lld", fd2 >= 0, errno,
	    fd2 >= 0 && fstat(fd2, &st) == 0 ? (long long)st.st_size : -1);
	if (fd2 >= 0) {
		close(fd2);
	}
	if (pipe(pp) == 0) {
		errno = 0;
		r = fileport_makeport(pp[0], &pport);
		emit("c317.fileport.pipe r=%d errno=%d", r, errno);
		close(pp[0]);
		close(pp[1]);
	}
	if (port != 0 && _NSGetExecutablePath(exe, &sz) == 0 &&
	    posix_spawn_file_actions_init(&fa) == 0) {
		r = posix_spawn_file_actions_add_fileportdup2_np(&fa, port, 50);
		emit("c317.fileport.adddup2 r=%d", r);
		if (r == 0) {
			char *av[] = { exe, "--child-fd", "50", "0", NULL };

			errno = 0;
			r = posix_spawn(&pid, exe, &fa, NULL, av, environ);
			emit("c317.fileport.spawn r=%d errno=%d", r, errno);
			if (r == 0 && waitpid(pid, &st2, 0) == pid) {
				emit("c317.fileport.child status=%d",
				    WIFEXITED(st2) ? WEXITSTATUS(st2) : -1);
			}
		}
		posix_spawn_file_actions_destroy(&fa);
	}
	close(fd);
}

static void
case_c317_spawnnp(void)
{
	posix_spawnattr_t attr;
	int r, iv = -1;
	uint64_t a = 0, b = 0, q = 0;
	void *mbuf = NULL;
	size_t mlen = 0;

	errno = 0;
	r = posix_spawnattr_init(&attr);
	emit("c317.spawnnp.init r=%d errno=%d", r, errno);
	if (r != 0) {
		return;
	}
	errno = 0;
	r = posix_spawnattr_getpcontrol_np(&attr, &iv);
	emit("c317.spawnnp.pcontrol r=%d errno=%d v=%d", r, errno, iv);
	iv = -1;
	errno = 0;
	r = posix_spawnattr_getprocesstype_np(&attr, &iv);
	emit("c317.spawnnp.processtype r=%d errno=%d v=%d", r, errno, iv);
	errno = 0;
	r = posix_spawnattr_get_qos_clamp_np(&attr, &q);
	emit("c317.spawnnp.qos_clamp r=%d errno=%d v=%llu", r, errno,
	    (unsigned long long)q);
	errno = 0;
	r = posix_spawnattr_getcpumonitor(&attr, &a, &b);
	emit("c317.spawnnp.cpumon_get r=%d errno=%d a=%llu b=%llu", r, errno,
	    (unsigned long long)a, (unsigned long long)b);
	errno = 0;
	r = posix_spawnattr_setcpumonitor_default(&attr);
	emit("c317.spawnnp.cpumon_default r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawnattr_getmacpolicyinfo_np(&attr, "nonexistent", &mbuf, &mlen);
	emit("c317.spawnnp.mac_none r=%d errno=%d len=%zu", r, errno, mlen);
	posix_spawnattr_destroy(&attr);
}

static void
case_c317_kq_ext(void)
{
	int kq = kqueue(), r;
	size_t avail = 0;

	if (kq < 0) {
		emit("c317.kqx.kqueue ok=0 errno=%d", errno);
		return;
	}
	errno = 0;
	r = kevent_qos(-1, NULL, 0, NULL, 0, NULL, NULL, 0);
	emit("c317.kqx.qos_badkq r=%d errno=%d", r, errno);
	errno = 0;
	r = kevent_qos(kq, NULL, -1, NULL, 0, NULL, NULL, 0);
	emit("c317.kqx.qos_negch r=%d errno=%d", r, errno);
	errno = 0;
	r = kevent_qos(kq, NULL, 0, NULL, 0, NULL, NULL, 0);
	emit("c317.kqx.qos_empty r=%d errno=%d", r, errno);
	errno = 0;
	r = kevent_qos(kq, NULL, 0, NULL, 0, NULL, &avail, 0xffffffff);
	emit("c317.kqx.qos_badflags r=%d errno=%d", r, errno);
	errno = 0;
	r = kevent_id(0, NULL, 0, NULL, 0, NULL, NULL, 0);
	emit("c317.kqx.id_badid r=%d errno=%d", r, errno);
	errno = 0;
	r = __kqueue_workloop_ctl(0, 0, NULL, 0);
	emit("c317.kqx.wl_cmd0 r=%d errno=%d", r, errno);
	errno = 0;
	r = __kqueue_workloop_ctl((uintptr_t)-1, 0, NULL, 0);
	emit("c317.kqx.wl_badcmd r=%d errno=%d", r, errno);
	close(kq);
}

static void
case_c317_sel_ext(void)
{
	typedef int (*sel_fn)(int, fd_set *, fd_set *, fd_set *, struct timeval *);
	typedef int (*poll_fn)(struct pollfd *, unsigned int, int);
	struct timeval tv;
	struct pollfd pfd;
	fd_set rs;
	sel_fn s1 = (sel_fn)sym("select$DARWIN_EXTSN");
	sel_fn s2 = (sel_fn)sym("select$NOCANCEL");
	poll_fn p1 = (poll_fn)sym("poll$NOCANCEL");
	poll_fn p2 = (poll_fn)sym("poll_nocancel");
	int r;

	tv.tv_sec = 0;
	tv.tv_usec = 0;
	emit("c317.selx.present extsn=%d nocancel=%d pollnoc=%d pollnc=%d",
	    s1 != NULL, s2 != NULL, p1 != NULL, p2 != NULL);
	if (s1 != NULL) {
		errno = 0;
		r = s1(0, NULL, NULL, NULL, &tv);
		emit("c317.selx.extsn_zero r=%d errno=%d", r, errno);
		FD_ZERO(&rs);
		FD_SET(999, &rs);
		tv.tv_usec = 20000;
		errno = 0;
		r = s1(1000, &rs, NULL, NULL, &tv);
		emit("c317.selx.extsn_badfd r=%d errno=%d", r, errno);
	}
	if (s2 != NULL) {
		errno = 0;
		r = s2(-1, NULL, NULL, NULL, &tv);
		emit("c317.selx.nocancel_neg r=%d errno=%d", r, errno);
	}
	if (p1 != NULL) {
		pfd.fd = 999;
		pfd.events = POLLIN;
		pfd.revents = 0;
		errno = 0;
		r = p1(&pfd, 1, 0);
		emit("c317.selx.pollnoc_badfd r=%d errno=%d revents=%x", r, errno,
		    pfd.revents);
	}
	if (p2 != NULL) {
		errno = 0;
		r = p2(NULL, 0, 0);
		emit("c317.selx.pollnc_null r=%d errno=%d", r, errno);
	}
}

/* ---------------- C322: libsystem_kernel breadth 31 ---------------- */

static void
case_c322_rlimit(void)
{
	struct rlimit rl, old;
	int r;

	case_dir("c322_rlimit");
	errno = 0;
	r = getrlimit(RLIMIT_NOFILE, &rl);
	emit("c322.rlim.nofile r=%d ok=%d cur_pos=%d", r,
	    rl.rlim_cur <= rl.rlim_max, rl.rlim_cur > 2);
	errno = 0;
	r = getrlimit(RLIMIT_STACK, &rl);
	emit("c322.rlim.stack r=%d cur_pos=%d max_ge=%d", r, rl.rlim_cur > 0,
	    rl.rlim_max == RLIM_INFINITY || rl.rlim_max >= rl.rlim_cur);
	errno = 0;
	r = getrlimit(RLIMIT_AS, &rl);
	emit("c322.rlim.as r=%d inf=%d", r, rl.rlim_cur == RLIM_INFINITY);
	errno = 0;
	r = getrlimit(12345, &rl);
	emit("c322.rlim.bad r=%d errno=%d", r, errno);
	errno = 0;
	r = getrlimit(RLIMIT_NOFILE, &old);
	if (r == 0 && old.rlim_max != RLIM_INFINITY) {
		rl = old;
		rl.rlim_cur = old.rlim_max + 1;
		errno = 0;
		r = setrlimit(RLIMIT_NOFILE, &rl);
		emit("c322.rlim.soft_gt_hard r=%d errno=%d", r, errno);
	} else {
		emit("c322.rlim.soft_gt_hard skip=1");
	}
	getrlimit(RLIMIT_CORE, &old);
	rl = old;
	rl.rlim_cur = 0;
	errno = 0;
	r = setrlimit(RLIMIT_CORE, &rl);
	getrlimit(RLIMIT_CORE, &rl);
	emit("c322.rlim.core0 r=%d cur0=%d errno=%d", r, rl.rlim_cur == 0,
	    errno);
	setrlimit(RLIMIT_CORE, &old);
	getrlimit(RLIMIT_NOFILE, &old);
	rl = old;
	rl.rlim_cur = 64;
	errno = 0;
	r = setrlimit(RLIMIT_NOFILE, &rl);
	getrlimit(RLIMIT_NOFILE, &rl);
	emit("c322.rlim.lower r=%d cur64=%d errno=%d", r, rl.rlim_cur == 64,
	    errno);
}

static void
case_c322_thr_policy(void)
{
	thread_t th = mach_thread_self();
	policy_timeshare_info_data_t ts;
	thread_time_constraint_policy_data_t tc, tc2;
	mach_msg_type_number_t cnt;
	boolean_t gd;
	kern_return_t kr;

	case_dir("c322_thr");
	memset(&ts, 0, sizeof(ts));
	cnt = POLICY_TIMESHARE_INFO_COUNT;
	gd = 0;
	kr = thread_policy_get(th, POLICY_TIMESHARE,
	    (policy_info_t *)&ts, &cnt, &gd);
	emit("c322.thr.ts_get kr=%d cnt=%u base_pos=%d le_max=%d quantum_pos=%d",
	    kr, (unsigned)cnt, ts.base_priority > 0,
	    ts.base_priority <= ts.max_priority, ts.depress_priority >= 0);
	memset(&ts, 0, sizeof(ts));
	cnt = 0;
	gd = 0;
	kr = thread_policy_get(th, POLICY_TIMESHARE,
	    (policy_info_t *)&ts, &cnt, &gd);
	emit("c322.thr.ts_cnt0 kr=%d cnt=%u", kr, (unsigned)cnt);
	memset(&ts, 0, sizeof(ts));
	cnt = POLICY_TIMESHARE_INFO_COUNT;
	gd = 0;
	kr = thread_policy_get(th, 12345, (policy_info_t *)&ts, &cnt, &gd);
	emit("c322.thr.bad_flavor kr=%d", kr);
	memset(&tc, 0, sizeof(tc));
	tc.period = 1000000;
	tc.computation = 100000;
	tc.constraint = 200000;
	tc.preemptible = 0;
	kr = thread_policy_set(th, THREAD_TIME_CONSTRAINT_POLICY,
	    (thread_policy_t)&tc, THREAD_TIME_CONSTRAINT_POLICY_COUNT);
	memset(&tc2, 0, sizeof(tc2));
	cnt = THREAD_TIME_CONSTRAINT_POLICY_COUNT;
	gd = 0;
	{
		kern_return_t kr2 = thread_policy_get(th,
		    THREAD_TIME_CONSTRAINT_POLICY,
		    (policy_info_t *)&tc2, &cnt, &gd);

		emit("c322.thr.tc_set_get set=%d get=%d eq=%d cnt=%u", kr, kr2,
		    tc.period == tc2.period && tc.computation == tc2.computation &&
		    tc.constraint == tc2.constraint,
		    (unsigned)cnt);
	}
	memset(&ts, 0, sizeof(ts));
	cnt = POLICY_TIMESHARE_INFO_COUNT;
	gd = 0;
	kr = thread_policy_set(th, POLICY_TIMESHARE,
	    (thread_policy_t)&ts, 0);
	emit("c322.thr.set_cnt0 kr=%d", kr);
	memset(&ts, 0, sizeof(ts));
	cnt = POLICY_TIMESHARE_INFO_COUNT;
	gd = 0;
	kr = thread_policy_get(th, POLICY_FIFO, (policy_info_t *)&ts,
	    &cnt, &gd);
	emit("c322.thr.fifo_get kr=%d cnt=%u", kr, (unsigned)cnt);
	kr = thread_policy_set(th, POLICY_TIMESHARE,
	    (thread_policy_t)&ts, POLICY_TIMESHARE_INFO_COUNT);
	emit("c322.thr.restore kr=%d", kr);
	mach_port_deallocate(mach_task_self(), th);
}

static void
case_c322_workq(void)
{
	typedef int (*c322_wq_open_fn)(void);
	typedef int (*c322_wq_kr_fn)(int, void *, int, int);
	c322_wq_open_fn wo = (c322_wq_open_fn)dlsym(RTLD_DEFAULT, "workq_open");
	c322_wq_kr_fn wk = (c322_wq_kr_fn)dlsym(RTLD_DEFAULT,
	    "workq_kernreturn");
	struct proc_workqueueinfo wq;
	int r;

	case_dir("c322_workq");
	emit("c322.wq.present open=%d kernret=%d ops=%d", wo != NULL,
	    wk != NULL, dlsym(RTLD_DEFAULT, "workq_ops") != NULL);
	errno = 0;
	r = wo != NULL ? wo() : -99;
	emit("c322.wq.open r=%d errno=%d", r, errno);
	errno = 0;
	r = wo != NULL ? wo() : -99;
	emit("c322.wq.open2 r=%d errno=%d", r, errno);
	errno = 0;
	r = wk != NULL ? wk(0x80000000, NULL, 0, 0) : -99;
	emit("c322.wq.kernret_badopts r=%d errno=%d", r, errno);
	memset(&wq, 0, sizeof(wq));
	errno = 0;
	r = proc_pidinfo(getpid(), PROC_PIDWORKQUEUEINFO,
	    (uint64_t)0, &wq, PROC_PIDWORKQUEUEINFO_SIZE);
	emit("c322.wq.info r=%d errno=%d nthreads_pos=%d", r, errno,
	    wq.pwq_nthreads > 0);
	emit("c322.wq.consts return=%d reqthreads=%d", 0x004, 0x020);
}

static void
case_c322_sem(void)
{
	char name[64];
	sem_t *s, *s2;
	int v, r, g;

	case_dir("c322_sem");
	snprintf(name, sizeof(name), "/c322sem.%d", (int)getpid());
	sem_unlink(name);
	errno = 0;
	s = sem_open(name, O_CREAT | O_EXCL, 0600, 0);
	emit("c322.sem.open ok=%d errno=%d", s != SEM_FAILED, errno);
	if (s == SEM_FAILED) {
		return;
	}
	errno = 0;
	v = -999;
	g = sem_getvalue(s, &v);
	emit("c322.sem.get0 r=%d gv=%d v=%d errno=%d", r, g == 0,
	    g == 0 ? v : -999, errno);
	sem_post(s);
	sem_post(s);
	errno = 0;
	v = -999;
	g = sem_getvalue(s, &v);
	emit("c322.sem.get2 r=%d gv=%d v=%d errno=%d", r, g == 0,
	    g == 0 ? v : -999, errno);
	errno = 0;
	v = -999;
	r = sem_trywait(s);
	g = sem_getvalue(s, &v);
	emit("c322.sem.trywait r=%d gv=%d v=%d errno=%d", r, g == 0,
	    g == 0 ? v : -999, errno);
	errno = 0;
	v = -999;
	r = sem_wait(s);
	g = sem_getvalue(s, &v);
	emit("c322.sem.wait r=%d gv=%d v=%d errno=%d", r, g == 0,
	    g == 0 ? v : -999, errno);
	errno = 0;
	r = sem_unlink(name);
	emit("c322.sem.unlink r=%d errno=%d", r, errno);
	errno = 0;
	s2 = sem_open(name, 0, 0, 0);
	emit("c322.sem.reopen_gone ok=%d errno=%d", s2 != SEM_FAILED, errno);
	if (s2 != SEM_FAILED) {
		sem_close(s2);
		sem_unlink(name);
	}
	sem_close(s);
	{
		sem_t local;

		errno = 0;
		r = sem_init(&local, 0, 1);
		emit("c322.sem.init r=%d errno=%d", r, errno);
		errno = 0;
		r = sem_destroy(&local);
		emit("c322.sem.destroy r=%d errno=%d", r, errno);
	}
}

static void
case_c322_shm(void)
{
	char name[64], *p, *q;
	struct stat st;
	int fd, fd2, r;

	case_dir("c322_shm");
	snprintf(name, sizeof(name), "/c322shm.%d", (int)getpid());
	shm_unlink(name);
	errno = 0;
	fd = shm_open(name, O_CREAT | O_EXCL | O_RDWR, 0600);
	emit("c322.shm.open ok=%d errno=%d", fd >= 0, errno);
	if (fd < 0) {
		return;
	}
	errno = 0;
	r = ftruncate(fd, 4096);
	emit("c322.shm.trunc r=%d errno=%d", r, errno);
	p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	emit("c322.shm.map ok=%d", p != MAP_FAILED);
	if (p == MAP_FAILED) {
		close(fd);
		return;
	}
	p[0] = 'A';
	p[4095] = 'Z';
	q = mmap(NULL, 4096, PROT_READ, MAP_SHARED, fd, 0);
	emit("c322.shm.alias ok=%d eq=%d", q != MAP_FAILED,
	    q != MAP_FAILED && q[0] == 'A' && q[4095] == 'Z');
	if (q != MAP_FAILED) {
		munmap(q, 4096);
	}
	memset(&st, 0, sizeof(st));
	errno = 0;
	r = fstat(fd, &st);
	emit("c322.shm.fstat r=%d size_ge=%d errno=%d", r,
	    st.st_size >= 4096, errno);
	errno = 0;
	r = shm_unlink(name);
	emit("c322.shm.unlink r=%d errno=%d", r, errno);
	errno = 0;
	fd2 = shm_open(name, 0, 0);
	emit("c322.shm.gone fd=%d errno=%d", fd2, errno);
	if (fd2 >= 0) {
		close(fd2);
	}
	munmap(p, 4096);
	close(fd);
}

static void
case_c322_mq(void)
{
	const char *names[] = { "mq_open", "mq_send", "mq_receive", "mq_unlink",
	    "mq_getattr", "mq_close", "mq_notify" };
	size_t i;

	case_dir("c322_mq");
	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		void *p = dlsym(RTLD_DEFAULT, names[i]);

		emit("c322.mq.%s present=%d", names[i], p != NULL);
	}
}

static void
case_c322_sendmsg(void)
{
	struct iovec iov;
	struct msghdr mh;
	struct cmsghdr *cm;
	union {
		struct cmsghdr hdr;
		char buf[CMSG_SPACE(sizeof(int))];
	} cbuf;
	char data[16], rbuf[16];
	int sv[2], sv2[2], fd, rfd, r;
	ssize_t n;

	case_dir("c322_msg");
	/* MSG_NOSIGNAL is not honoured by every kernel here; the case is
	 * about cmsg edges, so keep SIGPIPE out of it. */
	signal(SIGPIPE, SIG_IGN);
	write_file("mfd", "x", 0600);
	socketpair(AF_UNIX, SOCK_DGRAM, 0, sv);
	memset(data, 0, sizeof(data));
	strcpy(data, "abc");
	iov.iov_base = data;
	iov.iov_len = 3;
	memset(&mh, 0, sizeof(mh));
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = NULL;
	mh.msg_controllen = 0;
	errno = 0;
	n = sendmsg(sv[0], &mh, 0);
	emit("c322.msg.send_nocontrol n=%d errno=%d", (int)n, errno);
	memset(rbuf, 0, sizeof(rbuf));
	iov.iov_base = rbuf;
	iov.iov_len = sizeof(rbuf);
	memset(&mh, 0, sizeof(mh));
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = &cbuf;
	mh.msg_controllen = sizeof(cbuf);
	n = recvmsg(sv[1], &mh, 0);
	emit("c322.msg.recv_plain n=%d data=%s flags=%x clen=%u", (int)n,
	    n > 0 ? rbuf : "", mh.msg_flags, (unsigned)mh.msg_controllen);
	iov.iov_base = data;
	iov.iov_len = 3;
	memset(&mh, 0, sizeof(mh));
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = &cbuf;
	mh.msg_controllen = 0;
	errno = 0;
	n = sendmsg(sv[0], &mh, 0);
	emit("c322.msg.send_ctrl_len0 n=%d errno=%d", (int)n, errno);
	fd = open("mfd", O_RDONLY);
	iov.iov_base = data;
	iov.iov_len = 1;
	memset(&mh, 0, sizeof(mh));
	memset(&cbuf, 0, sizeof(cbuf));
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = &cbuf;
	mh.msg_controllen = sizeof(cbuf);
	cm = CMSG_FIRSTHDR(&mh);
	cm->cmsg_level = SOL_SOCKET;
	cm->cmsg_type = SCM_RIGHTS;
	cm->cmsg_len = CMSG_LEN(sizeof(int));
	memcpy(CMSG_DATA(cm), &fd, sizeof(int));
	errno = 0;
	n = sendmsg(sv[0], &mh, 0);
	emit("c322.msg.send_rights n=%d errno=%d", (int)n, errno);
	close(fd);
	memset(&cbuf, 0, sizeof(cbuf));
	iov.iov_base = rbuf;
	iov.iov_len = sizeof(rbuf);
	memset(&mh, 0, sizeof(mh));
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = &cbuf;
	mh.msg_controllen = sizeof(cbuf);
	rfd = -1;
	errno = 0;
	n = recvmsg(sv[1], &mh, 0);
	cm = CMSG_FIRSTHDR(&mh);
	if (cm != NULL && cm->cmsg_level == SOL_SOCKET &&
	    cm->cmsg_type == SCM_RIGHTS) {
		memcpy(&rfd, CMSG_DATA(cm), sizeof(int));
	}
	r = rfd >= 0 ? fcntl(rfd, F_GETFD) : -1;
	emit("c322.msg.recv_rights n=%d fd=%d fdok=%d errno=%d", (int)n,
	    rfd >= 0, r >= 0, errno);
	if (rfd >= 0) {
		close(rfd);
	}
	fd = open("mfd", O_RDONLY);
	iov.iov_base = data;
	iov.iov_len = 1;
	memset(&mh, 0, sizeof(mh));
	memset(&cbuf, 0, sizeof(cbuf));
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = &cbuf;
	mh.msg_controllen = sizeof(cbuf);
	cm = CMSG_FIRSTHDR(&mh);
	cm->cmsg_level = SOL_SOCKET;
	cm->cmsg_type = SCM_RIGHTS;
	cm->cmsg_len = CMSG_LEN(sizeof(int));
	memcpy(CMSG_DATA(cm), &fd, sizeof(int));
	sendmsg(sv[0], &mh, 0);
	close(fd);
	memset(&cbuf, 0, sizeof(cbuf));
	iov.iov_base = rbuf;
	iov.iov_len = sizeof(rbuf);
	memset(&mh, 0, sizeof(mh));
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = &cbuf;
	mh.msg_controllen = sizeof(struct cmsghdr);
	n = recvmsg(sv[1], &mh, 0);
	emit("c322.msg.recv_trunc n=%d ctrunc=%d", (int)n,
	    (mh.msg_flags & MSG_CTRUNC) != 0);
	iov.iov_base = data;
	iov.iov_len = 1;
	memset(&mh, 0, sizeof(mh));
	memset(&cbuf, 0, sizeof(cbuf));
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	mh.msg_control = &cbuf;
	mh.msg_controllen = sizeof(cbuf);
	cm = CMSG_FIRSTHDR(&mh);
	cm->cmsg_level = SOL_SOCKET;
	cm->cmsg_type = SCM_RIGHTS;
	cm->cmsg_len = 1;
	errno = 0;
	n = sendmsg(sv[0], &mh, 0);
	emit("c322.msg.send_badlen n=%d errno=%d", (int)n, errno);
	socketpair(AF_UNIX, SOCK_STREAM, 0, sv2);
	close(sv2[0]);
	iov.iov_base = data;
	iov.iov_len = 1;
	memset(&mh, 0, sizeof(mh));
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	errno = 0;
	n = sendmsg(sv2[1], &mh, MSG_NOSIGNAL);
	emit("c322.msg.send_epipe n=%d errno=%d", (int)n, errno);
	iov.iov_base = rbuf;
	iov.iov_len = sizeof(rbuf);
	memset(&mh, 0, sizeof(mh));
	mh.msg_iov = &iov;
	mh.msg_iovlen = 1;
	errno = 0;
	n = recvmsg(sv[1], &mh, MSG_DONTWAIT);
	emit("c322.msg.recv_empty n=%d errno=%d", (int)n, errno);
	close(sv[0]);
	close(sv[1]);
	close(sv2[1]);
}

static void
case_c322_spawnfa(void)
{
	posix_spawn_file_actions_t fa;
	char exe[PATH_MAX];
	uint32_t sz = sizeof(exe);
	char num[16];
	char *argv[4];
	int r, exitcode, dirfd, fd5;

	case_dir("c322_spawn");
	if (_NSGetExecutablePath(exe, &sz) != 0) {
		emit("c322.sp noexe");
		return;
	}
	mkdir("sub", 0700);
	write_file("sf1", "x", 0600);
	errno = 0;
	r = posix_spawn_file_actions_init(&fa);
	emit("c322.sp.init r=%d errno=%d", r, errno);
	posix_spawn_file_actions_destroy(&fa);
	argv[0] = exe;
	argv[1] = (char *)"--child-fdopen";
	argv[2] = num;
	argv[3] = NULL;
	snprintf(num, sizeof(num), "3");
	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_addopen(&fa, 3, "sf1", O_RDONLY, 0);
	{
		int r2 = spawn_wait(exe, &fa, NULL, argv, &exitcode);

		emit("c322.sp.addopen r=%d spawn=%d exit=%d", r, r2, exitcode);
	}
	posix_spawn_file_actions_destroy(&fa);
	snprintf(num, sizeof(num), "0");
	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_addclose(&fa, 0);
	{
		int r2 = spawn_wait(exe, &fa, NULL, argv, &exitcode);

		emit("c322.sp.addclose r=%d spawn=%d exit=%d", r, r2,
		    exitcode);
	}
	posix_spawn_file_actions_destroy(&fa);
	snprintf(num, sizeof(num), "7");
	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_adddup2(&fa, 1, 7);
	{
		int r2 = spawn_wait(exe, &fa, NULL, argv, &exitcode);

		emit("c322.sp.adddup2 r=%d spawn=%d exit=%d", r, r2, exitcode);
	}
	posix_spawn_file_actions_destroy(&fa);
	argv[1] = (char *)"--child-cwdname";
	argv[2] = (char *)"sub";
	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_addchdir_np(&fa, "sub");
	{
		int r2 = spawn_wait(exe, &fa, NULL, argv, &exitcode);

		emit("c322.sp.addchdir r=%d spawn=%d exit=%d", r, r2,
		    exitcode);
	}
	posix_spawn_file_actions_destroy(&fa);
	dirfd = open("sub", O_RDONLY);
	posix_spawn_file_actions_init(&fa);
	errno = 0;
	r = posix_spawn_file_actions_addfchdir_np(&fa, dirfd);
	{
		int r2 = spawn_wait(exe, &fa, NULL, argv, &exitcode);

		emit("c322.sp.addfchdir r=%d spawn=%d exit=%d errno=%d", r, r2,
		    exitcode, errno);
	}
	posix_spawn_file_actions_destroy(&fa);
	close(dirfd);
	argv[1] = (char *)"--child-fdopen";
	fd5 = open("sf1", O_RDONLY | O_CLOEXEC);
	snprintf(num, sizeof(num), "%d", fd5);
	argv[2] = num;
	posix_spawn_file_actions_init(&fa);
	r = posix_spawn_file_actions_addinherit_np(&fa, fd5);
	{
		int r2 = spawn_wait(exe, &fa, NULL, argv, &exitcode);

		emit("c322.sp.addinherit r=%d spawn=%d exit=%d", r, r2,
		    exitcode);
	}
	posix_spawn_file_actions_destroy(&fa);
	close(fd5);
	posix_spawn_file_actions_init(&fa);
	errno = 0;
	r = posix_spawn_file_actions_addopen(&fa, -1, "sf1", O_RDONLY, 0);
	emit("c322.sp.addopen_badfd r=%d errno=%d", r, errno);
	errno = 0;
	r = posix_spawn_file_actions_adddup2(&fa, -1, 1);
	emit("c322.sp.adddup2_badfd r=%d errno=%d", r, errno);
	posix_spawn_file_actions_destroy(&fa);
	argv[1] = (char *)"--child-fdopen";
	snprintf(num, sizeof(num), "1");
	argv[2] = num;
	r = spawn_wait(exe, NULL, NULL, argv, &exitcode);
	emit("c322.sp.null_fa spawn=%d exit=%d", r, exitcode);
}

static void
case_c322_kq_timer(void)
{
	struct kevent ev, out;
	struct timespec ts;
	int kq, n, r;

	case_dir("c322_kq");
	kq = kqueue();
	EV_SET(&ev, 1, EVFILT_TIMER, EV_ADD, 0, 50, NULL);
	ts.tv_sec = 0;
	ts.tv_nsec = 500000000;
	memset(&out, 0, sizeof(out));
	errno = 0;
	n = kevent(kq, &ev, 1, &out, 1, &ts);
	emit("c322.kq.ms n=%d filt=%d errno=%d", n,
	    n > 0 ? out.filter == EVFILT_TIMER : -1, errno);
	EV_SET(&ev, 2, EVFILT_TIMER, EV_ADD | EV_ONESHOT, 0, 1000000, NULL);
	ts.tv_sec = 2;
	ts.tv_nsec = 0;
	memset(&out, 0, sizeof(out));
	errno = 0;
	n = kevent(kq, &ev, 1, &out, 1, &ts);
	emit("c322.kq.oneshot n=%d errno=%d", n, errno);
	ts.tv_sec = 0;
	ts.tv_nsec = 10000000;
	memset(&out, 0, sizeof(out));
	errno = 0;
	n = kevent(kq, NULL, 0, &out, 1, &ts);
	emit("c322.kq.oneshot_again n=%d errno=%d", n, errno);
	EV_SET(&ev, 3, EVFILT_TIMER, EV_ADD, NOTE_USECONDS, 1000, NULL);
	ts.tv_sec = 0;
	ts.tv_nsec = 100000000;
	memset(&out, 0, sizeof(out));
	errno = 0;
	n = kevent(kq, &ev, 1, &out, 1, &ts);
	emit("c322.kq.usec n=%d errno=%d", n, errno);
	EV_SET(&ev, 4, EVFILT_TIMER, EV_ADD, NOTE_NSECONDS, 1000000, NULL);
	ts.tv_sec = 0;
	ts.tv_nsec = 100000000;
	memset(&out, 0, sizeof(out));
	errno = 0;
	n = kevent(kq, &ev, 1, &out, 1, &ts);
	emit("c322.kq.nsec n=%d errno=%d", n, errno);
	{
		int kq2 = kqueue();

		EV_SET(&ev, 7, EVFILT_TIMER, EV_ADD, 0, 1000000, NULL);
		kevent(kq2, &ev, 1, NULL, 0, NULL);
		EV_SET(&ev, 7, EVFILT_TIMER, EV_DISABLE, 0, 0, NULL);
		r = kevent(kq2, &ev, 1, NULL, 0, NULL);
		ts.tv_sec = 0;
		ts.tv_nsec = 50000000;
		memset(&out, 0, sizeof(out));
		n = kevent(kq2, NULL, 0, &out, 1, &ts);
		emit("c322.kq.disable r=%d n=%d", r, n);
		close(kq2);
	}
	EV_SET(&ev, 6, EVFILT_TIMER, EV_ADD, 0, 1000000, NULL);
	ts.tv_sec = 0;
	ts.tv_nsec = 0;
	kevent(kq, &ev, 1, NULL, 0, &ts);
	EV_SET(&ev, 6, EVFILT_TIMER, EV_DELETE, 0, 0, NULL);
	r = kevent(kq, &ev, 1, NULL, 0, &ts);
	errno = 0;
	n = kevent(kq, &ev, 1, NULL, 0, &ts);
	emit("c322.kq.delete r=%d again=%d errno=%d", r, n, errno);
	EV_SET(&ev, 5, EVFILT_TIMER, EV_ADD, 0, -1, NULL);
	ts.tv_sec = 0;
	ts.tv_nsec = 10000000;
	memset(&out, 0, sizeof(out));
	errno = 0;
	n = kevent(kq, &ev, 1, &out, 1, &ts);
	emit("c322.kq.negtimer n=%d errno=%d", n, errno);
	close(kq);
}

static void
case_c322_machvm(void)
{
	mach_vm_address_t addr = 0, qaddr;
	mach_vm_size_t qsize;
	vm_region_basic_info_data_64_t info;
	mach_msg_type_number_t cnt;
	mach_port_t obj = MACH_PORT_NULL;
	vm_offset_t src;
	integer_t disp, count;
	kern_return_t kr;
	int i;

	case_dir("c322_mm");
	kr = mach_vm_allocate(mach_task_self(), &addr, 2 * 4096,
	    VM_FLAGS_ANYWHERE);
	emit("c322.mm.alloc kr=%d aligned=%d nonzero=%d", kr,
	    (addr & 4095) == 0, addr != 0);
	if (kr != KERN_SUCCESS) {
		return;
	}
	for (i = 0; i < 4096; i++) {
		((char *)addr)[i] = (char)i;
	}
	src = addr;
	kr = mach_vm_write(mach_task_self(), addr + 4096, src, 4096);
	emit("c322.mm.write kr=%d", kr);
	qaddr = addr;
	qsize = 0;
	cnt = VM_REGION_BASIC_INFO_COUNT_64;
	kr = mach_vm_region(mach_task_self(), &qaddr, &qsize,
	    VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &cnt, &obj);
	emit("c322.mm.region kr=%d covered=%d size_pos=%d read=%d", kr,
	    qaddr <= addr, qsize > 0,
	    (info.protection & VM_PROT_READ) != 0);
	kr = mach_vm_protect(mach_task_self(), addr, 4096, FALSE,
	    VM_PROT_READ);
	emit("c322.mm.protect kr=%d", kr);
	kr = mach_vm_msync(mach_task_self(), addr, 4096, VM_SYNC_SYNCHRONOUS);
	emit("c322.mm.msync kr=%d", kr);
	disp = 0;
	count = 0;
	kr = mach_vm_page_query(mach_task_self(), addr, &disp, &count);
	emit("c322.mm.pageq kr=%d count_pos=%d", kr, count > 0);
	kr = mach_vm_deallocate(mach_task_self(), addr, 2 * 4096);
	emit("c322.mm.dealloc kr=%d", kr);
	kr = mach_vm_protect(mach_task_self(), addr, 4096, FALSE,
	    VM_PROT_READ);
	emit("c322.mm.protect_gone kr=%d", kr);
}

static void
case_c322_guarded2(void)
{
	c317_guardid_t g = 0x322322ULL, bad = 0x999999ULL;
	struct iovec iov[2];
	char b[8];
	int fd, kq, r, fdflags = 0;

	case_dir("c322_guard");
	write_file("gf2", "hello", 0600);
	errno = 0;
	fd = guarded_open_np("gf2", NULL, C317_GUARD_CLOSE, O_RDONLY);
	emit("c322.gd.null_guard fd=%d errno=%d", fd, errno);
	if (fd >= 0) {
		guarded_close_np(fd, NULL);
	}
	errno = 0;
	fd = guarded_open_np("gf2", &g, C317_GUARD_DUP | C317_GUARD_WRITE,
	    O_RDWR | O_CLOEXEC);
	emit("c322.gd.open ok=%d errno=%d", fd >= 0, errno);
	if (fd < 0) {
		return;
	}
	errno = 0;
	r = guarded_close_np(fd, &bad);
	emit("c322.gd.close_badguard r=%d errno=%d", r, errno);
	errno = 0;
	r = change_fdguard_np(fd, &g, C317_GUARD_DUP | C317_GUARD_WRITE,
	    &g, C317_GUARD_DUP | C317_GUARD_WRITE | C317_GUARD_CLOSE,
	    &fdflags);
	emit("c322.gd.change r=%d errno=%d fdflags=%x", r, errno, fdflags);
	errno = 0;
	guarded_close_np(fd, &g);
	emit("c322.gd.close_changed errno=%d", errno);
	errno = 0;
	fd = guarded_open_np("gf2", &g, C317_GUARD_DUP | C317_GUARD_WRITE,
	    O_RDWR | O_CLOEXEC);
	emit("c322.gd.open_rw ok=%d errno=%d", fd >= 0, errno);
	if (fd >= 0) {
		iov[0].iov_base = (void *)"ab";
		iov[0].iov_len = 2;
		iov[1].iov_base = b;
		iov[1].iov_len = 2;
		errno = 0;
		r = (int)guarded_writev_np(fd, &g, iov, 2);
		emit("c322.gd.writev r=%d errno=%d", r, errno);
		errno = 0;
		r = (int)guarded_pwrite_np(fd, &g, "z", 1, 0);
		emit("c322.gd.pwrite r=%d errno=%d", r, errno);
		errno = 0;
		r = (int)guarded_write_np(fd, &bad, "x", 1);
		emit("c322.gd.write_badguard r=%d errno=%d", r, errno);
		errno = 0;
		r = change_fdguard_np(fd, &g,
		    C317_GUARD_DUP | C317_GUARD_WRITE | C317_GUARD_CLOSE,
		    &g, C317_GUARD_DUP | C317_GUARD_WRITE, &fdflags);
		emit("c322.gd.clear_close r=%d errno=%d fdflags=%x", r, errno,
		    fdflags);
		guarded_close_np(fd, &g);
	}
	errno = 0;
	kq = guarded_kqueue_np(&g, C317_GUARD_DUP | C317_GUARD_CLOSE);
	emit("c322.gd.kqueue ok=%d errno=%d", kq >= 0, errno);
	if (kq >= 0) {
		guarded_close_np(kq, &g);
	}
	errno = 0;
	r = change_fdguard_np(STDIN_FILENO, &g, 0, NULL, 0, &fdflags);
	emit("c322.gd.change_plain r=%d errno=%d", r, errno);
}

static void
case_c322_clock_np(void)
{
	uint64_t a, b;
	int bad_errno;

	case_dir("c322_clock");
	a = clock_gettime_nsec_np(CLOCK_REALTIME);
	emit("c322.ck.realtime nz=%d", a != 0);
	b = clock_gettime_nsec_np(CLOCK_MONOTONIC);
	a = clock_gettime_nsec_np(CLOCK_MONOTONIC);
	emit("c322.ck.monotonic nz=%d nondec=%d", b != 0, a >= b);
	emit("c322.ck.uptime nz=%d", clock_gettime_nsec_np(CLOCK_UPTIME_RAW) != 0);
	emit("c322.ck.monotonic_raw nz=%d",
	    clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) != 0);
	emit("c322.ck.proc_cpu nz=%d",
	    clock_gettime_nsec_np(CLOCK_PROCESS_CPUTIME_ID) != 0);
	emit("c322.ck.thr_cpu nz=%d",
	    clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID) != 0);
	errno = 0;
	a = clock_gettime_nsec_np((clockid_t)12345);
	bad_errno = errno;
	{
		struct timespec ts;

		clock_gettime(CLOCK_REALTIME, &ts);
		b = clock_gettime_nsec_np(CLOCK_REALTIME);
		emit("c322.ck.bad v0=%d errno=%d", a == 0, bad_errno);
		emit("c322.ck.agree secdiff_le1=%d",
		    (b / 1000000000ULL) >= (uint64_t)ts.tv_sec - 1 &&
		    (b / 1000000000ULL) <= (uint64_t)ts.tv_sec + 1);
	}
}

static void
case_c322_osreason(void)
{
	const char *names[] = { "os_reason_create", "os_reason_free",
	    "os_reason_get_symbol", "os_reason_set_flags",
	    "os_reason_get_flags", "os_reason_alloc_buffer",
	    "os_reason_compact" };
	size_t i;

	case_dir("c322_osreason");
	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		emit("c322.osr.%s present=%d", names[i],
		    dlsym(RTLD_DEFAULT, names[i]) != NULL);
	}
}

static void
case_c322_ulock2(void)
{
	extern int __ulock_wait(uint32_t, void *, uint64_t, uint32_t);
	extern int __ulock_wake(uint32_t, void *, uint64_t);
	extern int __ulock_wait2(uint32_t, void *, uint64_t, uint64_t, uint64_t);
	uint32_t v = 0;
	int r;

	case_dir("c322_ulock");
	errno = 0;
	r = __ulock_wake(1, &v, 0);
	emit("c322.ul.wake_none r=%d errno=%d", r, errno);
	errno = 0;
	r = __ulock_wait(1, &v, 1, 0);
	emit("c322.ul.wait_mismatch r=%d errno=%d", r, errno);
	errno = 0;
	r = __ulock_wait(1, &v, 0, 20000);
	emit("c322.ul.wait_timeout r=%d errno=%d etimedout=%d", r, errno,
	    errno == ETIMEDOUT);
	errno = 0;
	r = __ulock_wake(999, &v, 0);
	emit("c322.ul.wake_badop r=%d errno=%d", r, errno);
	errno = 0;
	r = __ulock_wait2(1, &v, 0, 20000000, 0);
	emit("c322.ul.wait2_timeout r=%d errno=%d etimedout=%d", r, errno,
	    errno == ETIMEDOUT);
	errno = 0;
	r = __ulock_wake(1 | 0x100, &v, 0);
	emit("c322.ul.wake_all_none r=%d errno=%d", r, errno);
	errno = 0;
	r = __ulock_wait(0, &v, 0, 0);
	emit("c322.ul.wait_badop r=%d errno=%d", r, errno);
}

static void
case_c322_kdebug_audit(void)
{
	extern uint64_t kdebug_timestamp(void);
	extern uint64_t kdebug_timestamp_from_absolute(uint64_t);
	extern uint64_t kdebug_timestamp_from_continuous(uint64_t);
	audit_token_t tok;
	struct {
		audit_token_t audit_token;
	} tinfo;
	mach_msg_type_number_t cnt = TASK_AUDIT_TOKEN_COUNT;
	char path[PATH_MAX], *base;
	uint64_t t1, t2;
	kern_return_t kr;
	int r;

	case_dir("c322_kda");
	t1 = kdebug_timestamp();
	t2 = kdebug_timestamp();
	emit("c322.kd.ts nz=%d nondec=%d", t1 != 0, t2 >= t1);
	emit("c322.kd.from_abs id=%d", kdebug_timestamp_from_absolute(12345) ==
	    12345);
	emit("c322.kd.from_cont id=%d",
	    kdebug_timestamp_from_continuous(12345) == 12345);
	kr = task_info(mach_task_self(), TASK_AUDIT_TOKEN,
	    (task_info_t)&tinfo, &cnt);
	tok = tinfo.audit_token;
	emit("c322.au.taskinfo kr=%d cnt=%u", kr, (unsigned)cnt);
	memset(path, 0, sizeof(path));
	errno = 0;
	r = proc_pidpath_audittoken(&tok, path, sizeof(path));
	base = strrchr(path, '/');
	emit("c322.au.pidpath r_pos=%d same_exe=%d errno=%d", r > 0,
	    base != NULL && strcmp(base + 1, getprogname()) == 0, errno);
	errno = 0;
	r = proc_signal_with_audittoken(&tok, 0);
	emit("c322.au.signal0 r=%d errno=%d", r, errno);
	errno = 0;
	r = proc_signal_with_audittoken(&tok, 99999);
	emit("c322.au.signal_bad r=%d errno=%d", r, errno);
	emit("c322.au.pid_field_eq pid=%d", (pid_t)tok.val[5] == getpid());
}

static void
emit_cases(void)
{
	snprintf(g_td, sizeof(g_td), "/tmp/C228.XXXXXX");
	if (mkdtemp(g_td) == NULL) {
		printf("C225 FAIL reason=mkdtemp errno=%d\n", errno);
		return;
	}
	if (chdir(g_td) != 0) {
		printf("C225 FAIL reason=chdir errno=%d\n", errno);
		return;
	}
	case_run("fgetpath", case_fgetpath);
	case_run("procpidpath", case_procpidpath);
	case_run("galb", case_getattrlistbulk);
	case_run("copyfile", case_copyfile);
	case_run("clonefile", case_clonefile);
	case_run("spawnattrs", case_spawnattrs);
	case_run("spawnattr2", case_spawnattr2);
	case_run("spawnfile", case_spawnfile);
	case_run("spawnapply", case_spawnapply);
	case_run("fcntl", case_fcntl);
	case_run("attrlist", case_attrlist);
	case_run("procinfo", case_procinfo);
	case_run("aio", case_aio);
	case_run("names", case_names);
	case_run("mmap", case_mmap);
	case_run("ulock", case_ulock);
	case_run("pipeflags", case_pipeflags);
	case_run("selpoll", case_selpoll);
	case_run("sigops", case_sigops);
	case_run("procfd", case_procfd);
	case_run("renamex", case_renamex);
	case_run("iopolicy", case_iopolicy);
	case_run("times", case_times);
	case_run("spawnp", case_spawnp);
	case_run("csm", case_csm);
	case_run("misc", case_misc);
	case_run("spawnfa2", case_spawnfa2);
	case_run("spawnattr3", case_spawnattr3);
	case_run("procinfo2", case_procinfo2);
	case_run("fdinfo2", case_fdinfo2);
	case_run("sigmask2", case_sigmask2);
	case_run("machport", case_machport);
	case_run("clock2", case_clock2);
	case_run("mktimer", case_mktimer);
	case_run("machmsg", case_machmsg);
	case_run("taskinfo", case_taskinfo);
	case_run("vmregion", case_vmregion);
	case_run("semkq", case_semkq);
	case_run("shm", case_shm);
	case_run("spawnfa3", case_spawnfa3);
	case_run("machmsg2", case_machmsg2);
	case_run("port2", case_port2);
	case_run("taskinfo2", case_taskinfo2);
	case_run("mem2", case_mem2);
	case_run("hostclock", case_hostclock);
	case_run("semkq2", case_semkq2);
	case_run("spawnfa4", case_spawnfa4);
	case_run("sock2", case_sock2);
	case_run("poll2", case_poll2);
	case_run("kq3", case_kq3);
	case_run("clock3", case_clock3);
	case_run("sem3", case_sem3);
	case_run("task3", case_task3);
	case_run("mmap2", case_mmap2);
	case_run("wait4", case_wait4);
	case_run("sig5", case_sig5);
	case_run("thread4", case_thread4);
	case_run("vm3", case_vm3);
	case_run("port3", case_port3);
	case_run("fd4", case_fd4);
	case_run("sock3", case_sock3);
	case_run("kq4", case_kq4);
	case_run("clock4", case_clock4);
	case_run("shm2", case_shm2);
	case_run("procctl", case_procctl);
	case_run("spawnx", case_spawnx);
	case_run("openflags", case_openflags);
	case_run("sendfile2", case_sendfile2);
	case_run("copyfile2", case_copyfile2);
	case_run("statfs2", case_statfs2);
	case_run("rand", case_rand);
	case_run("sysctl2", case_sysctl2);
	case_run("machtrap", case_machtrap);
	case_run("sem2", case_sem2);
	case_run("shm3", case_shm3);
	case_run("kq5", case_kq5);
	case_run("sig6", case_sig6);
	case_run("taskinfo3", case_taskinfo3);
	case_run("poll3", case_poll3);
	case_run("sockopt2", case_sockopt2);
	case_run("proc2", case_proc2);
	case_run("c202_pipe_dup", case_c202_pipe_dup);
	case_run("c202_rw", case_c202_rw);
	case_run("c202_mmap", case_c202_mmap);
	case_run("c202_kq", case_c202_kq);
	case_run("c202_sigalt", case_c202_sigalt);
	case_run("c202_wait", case_c202_wait);
	case_run("c202_rlimits", case_c202_rlimits);
	case_run("c202_rusage", case_c202_rusage);
	case_run("c202_ofd", case_c202_ofd);
	case_run("c202_sockmsg", case_c202_sockmsg);
	case_run("c202_machmsg", case_c202_machmsg);
	case_run("c202_spawnattr", case_c202_spawnattr);
	case_run("c202_sem", case_c202_sem);
	case_run("c202_clock", case_c202_clock);
	case_run("c202_procinfo3", case_c202_procinfo3);
	case_run("c206_fd_sync", case_c206_fd_sync);
	case_run("c206_open2", case_c206_open2);
	case_run("c206_machvm", case_c206_machvm);
	case_run("c206_signal2", case_c206_signal2);
	case_run("c206_procinfo4", case_c206_procinfo4);
	case_run("c206_renamex2", case_c206_renamex2);
	case_run("c206_kqvnode", case_c206_kqvnode);
	case_run("c206_dirent", case_c206_dirent);
	case_run("c206_mlock", case_c206_mlock);
	case_run("c206_pthread2", case_c206_pthread2);
	case_run("c206_spawn2", case_c206_spawn2);
	case_run("c208_absent", case_c208_absent);
	case_run("c208_condrw", case_c208_condrw);
	case_run("c208_semtime", case_c208_semtime);
	case_run("c208_kq64", case_c208_kq64);
	case_run("c208_mmap2", case_c208_mmap2);
	case_run("c208_sockedge", case_c208_sockedge);
	case_run("c208_filetime", case_c208_filetime);
	case_run("c208_fcntl2", case_c208_fcntl2);
	case_run("c208_clockx", case_c208_clockx);
	case_run("c208_sysctlproc", case_c208_sysctlproc);
	case_run("c208_machsem", case_c208_machsem);
	case_run("c208_spawnenv", case_c208_spawnenv);
	case_run("c212_absent2", case_c212_absent2);
	case_run("c212_xattr", case_c212_xattr);
	case_run("c212_ptrace", case_c212_ptrace);
	case_run("c212_dirent2", case_c212_dirent2);
	case_run("c212_aio2", case_c212_aio2);
	case_run("c212_sync2", case_c212_sync2);
	case_run("c212_machvm2", case_c212_machvm2);
	case_run("c212_machnotify", case_c212_machnotify);
	case_run("c212_tcpudp", case_c212_tcpudp);
	case_run("c212_kqabs", case_c212_kqabs);
	case_run("c212_sigpg", case_c212_sigpg);
	case_run("c212_forkexec", case_c212_forkexec);
	case_run("c218_absent3", case_c218_absent3);
	case_run("c218_sync3", case_c218_sync3);
	case_run("c218_machvm3", case_c218_machvm3);
	case_run("c218_mnotify2", case_c218_mnotify2);
	case_run("c218_kq", case_c218_kq);
	case_run("c218_aio3", case_c218_aio3);
	case_run("c218_xattr2", case_c218_xattr2);
	case_run("c218_ptrace2", case_c218_ptrace2);
	case_run("c218_sockx2", case_c218_sockx2);
	case_run("c218_filex2", case_c218_filex2);
	case_run("c218_sigwait2", case_c218_sigwait2);
	case_run("c218_wait3", case_c218_wait3);
	case_run("c222_absent4", case_c222_absent4);
	case_run("c222_machvm4", case_c222_machvm4);
	case_run("c222_machsem2", case_c222_machsem2);
	case_run("c222_portset2", case_c222_portset2);
	case_run("c222_kqev", case_c222_kqev);
	case_run("c222_mmap4", case_c222_mmap4);
	case_run("c222_thrpol2", case_c222_thrpol2);
	case_run("c222_sysctl4", case_c222_sysctl4);
	case_run("c222_sync4", case_c222_sync4);
	case_run("c222_xattr3", case_c222_xattr3);
	case_run("c222_sockx3", case_c222_sockx3);
	case_run("c225_absent5", case_c225_absent5);
	case_run("c225_machvm5", case_c225_machvm5);
	case_run("c225_machport5", case_c225_machport5);
	case_run("c225_machsem3", case_c225_machsem3);
	case_run("c225_kqev2", case_c225_kqev2);
	case_run("c225_mmap5", case_c225_mmap5);
	case_run("c225_thrpol3", case_c225_thrpol3);
	case_run("c225_sysctl5", case_c225_sysctl5);
	case_run("c225_sigtim2", case_c225_sigtim2);
	case_run("c225_sync5", case_c225_sync5);
	case_run("c225_sockx4", case_c225_sockx4);
	case_run("c228_svipc", case_c228_svipc);
	case_run("c228_svipc_sem", case_c228_svipc_sem);
	case_run("c228_svipc_msg", case_c228_svipc_msg);
	case_run("c228_machvm6", case_c228_machvm6);
	case_run("c228_machport6", case_c228_machport6);
	case_run("c228_machsem4", case_c228_machsem4);
	case_run("c228_kqev3", case_c228_kqev3);
	case_run("c228_mmap6", case_c228_mmap6);
	case_run("c228_thr6", case_c228_thr6);
	case_run("c228_signal3", case_c228_signal3);
	case_run("c228_sysctl6", case_c228_sysctl6);
	case_run("c228_sockx5", case_c228_sockx5);
	case_run("c233_clock2", case_c233_clock2);
	case_run("c233_ports2", case_c233_ports2);
	case_run("c233_vm4", case_c233_vm4);
	case_run("c233_mm4", case_c233_mm4);
	case_run("c233_msem2", case_c233_msem2);
	case_run("c233_thr3", case_c233_thr3);
	case_run("c233_host3", case_c233_host3);
	case_run("c233_proc4", case_c233_proc4);
	case_run("c233_sys3", case_c233_sys3);
	case_run("c233_file4", case_c233_file4);
	case_run("c233_filefh", case_c233_filefh);
	case_run("c233_kq5", case_c233_kq5);
	case_run("c233_sock4", case_c233_sock4);
	case_run("c243_fd", case_c243_fd);
	case_run("c243_mmap", case_c243_mmap);
	case_run("c243_proc", case_c243_procinfo5);
	case_run("c243_sig", case_c243_sig);
	case_run("c243_sock", case_c243_sock);
	case_run("c246_ps", case_c246_ps);
	case_run("c246_mm", case_c246_mm);
	case_run("c246_ipc", case_c246_ipc);
	case_run("c246_aio", case_c246_aio);
	case_run("c246_ptrace", case_c246_ptrace);
	case_run("c246_proc", case_c246_proc);
	case_run("c251_msg", case_c251_msg);
	case_run("c251_port", case_c251_port);
	case_run("c251_vfs", case_c251_vfs);
	case_run("c251_sig", case_c251_sig);
	case_run("c251_spawn", case_c251_spawn);
	case_run("c251_thr", case_c251_thr);
	case_run("c257_exc", case_c257_exc);
	case_run("c257_special", case_c257_special);
	case_run("c257_tstate", case_c257_tstate);
	case_run("c257_portattr", case_c257_portattr);
	case_run("c257_timer", case_c257_timer);
	case_run("c257_vfs", case_c257_vfs);
	case_run("c273_thrpol", case_c273_thrpol);
	case_run("c273_sockopt", case_c273_sockopt);
	case_run("c273_spawnattr", case_c273_spawnattr);
	case_run("c273_kq", case_c273_kq);
	case_run("c273_procinfo", case_c273_procinfo);
	case_run("c273_shm", case_c273_shm);
	case_run("c279_spawnfa", case_c279_spawnfa);
	case_run("c279_lock2", case_c279_lock2);
	case_run("c279_aio2", case_c279_aio2);
	case_run("c279_sigmask", case_c279_sigmask);
	case_run("c279_mmapadv", case_c279_mmapadv);
	case_run("c279_clock", case_c279_clock);
	case_run("c279_errno", case_c279_errno);
	case_run("c284_fd", case_c284_fd);
	case_run("c284_lock3", case_c284_lock3);
	case_run("c284_mm2", case_c284_mm2);
	case_run("c284_sigt", case_c284_sigt);
	case_run("c284_spawn", case_c284_spawn);
	case_run("c284_sem", case_c284_sem);
	case_run("c295_fd2", case_c295_fd2);
	case_run("c295_fcntl2", case_c295_fcntl2);
	case_run("c295_mm3", case_c295_mm3);
	case_run("c295_aio3", case_c295_aio3);
	case_run("c295_sig8", case_c295_sig8);
	case_run("c295_clock5", case_c295_clock5);
	case_run("c295_sem2", case_c295_sem2);
	case_run("c295_spawn2", case_c295_spawn2);
	case_run("c295_lsk", case_c295_lsk);
	case_run("c298_vec", case_c298_vec);
	case_run("c298_fifo", case_c298_fifo);
	case_run("c298_flink", case_c298_flink);
	case_run("c298_ulock", case_c298_ulock);
	case_run("c298_kq5", case_c298_kq5);
	case_run("c298_sel", case_c298_sel);
	case_run("c298_sp3", case_c298_sp3);
	case_run("c298_ipc", case_c298_ipc);
	case_run("c298_aio4", case_c298_aio4);
	case_run("c298_clock6", case_c298_clock6);
	case_run("c298_thr5", case_c298_thr5);
	case_run("c298_proc5", case_c298_proc5);
	case_run("c298_mm4", case_c298_mm4);
	case_run("c298_sock4", case_c298_sock4);
	case_run("c298_sys2", case_c298_sys2);
	case_run("c298_more", case_c298_more);
	case_run("c309_guard", case_c309_guard);
	case_run("c309_crash", case_c309_crash);
	case_run("c309_e1", case_c309_e1);
	case_run("c309_e1pipe", case_c309_e1pipe);
	case_run("c309_e1shm", case_c309_e1shm);
	case_run("c309_e1sem", case_c309_e1sem);
	case_run("c309_thr6", case_c309_thr6);
	case_run("c309_proc6", case_c309_proc6);
	case_run("c309_clock7", case_c309_clock7);
	case_run("c309_mm5", case_c309_mm5);
	case_run("c309_sock5", case_c309_sock5);
	case_run("c309_ipc2", case_c309_ipc2);
	case_run("c309_fd5", case_c309_fd5);
	case_run("c309_filex3", case_c309_filex3);
	case_run("c309_vec2", case_c309_vec2);
	case_run("c309_sp4", case_c309_sp4);
	case_run("c309_sel2", case_c309_sel2);
	case_run("c309_sys3", case_c309_sys3);
	case_run("c309_more2", case_c309_more2);
	case_run("c317_openx", case_c317_openx);
	case_run("c317_guarded", case_c317_guarded);
	case_run("c317_fileport", case_c317_fileport);
	case_run("c317_spawnnp", case_c317_spawnnp);
	case_run("c317_kq_ext", case_c317_kq_ext);
	case_run("c317_sel_ext", case_c317_sel_ext);
	case_run("rlimit", case_c322_rlimit);
	case_run("thr_policy", case_c322_thr_policy);
	case_run("workq", case_c322_workq);
	case_run("sem", case_c322_sem);
	case_run("shm", case_c322_shm);
	case_run("mq", case_c322_mq);
	case_run("sendmsg", case_c322_sendmsg);
	case_run("spawnfa", case_c322_spawnfa);
	case_run("kq_timer", case_c322_kq_timer);
	case_run("machvm", case_c322_machvm);
	case_run("guarded2", case_c322_guarded2);
	case_run("clock_np", case_c322_clock_np);
	case_run("osreason", case_c322_osreason);
	case_run("ulock2", case_c322_ulock2);
	case_run("kdebug_audit", case_c322_kdebug_audit);
	if (chdir("/") != 0) {
		/* best effort */
	}
	rm_rf(g_td);
}

static int
capture(char *out, size_t outsz)
{
	char exe[PATH_MAX];
	uint32_t sz = sizeof(exe);
	int fds[2], st;
	pid_t pid;
	ssize_t n;
	size_t off = 0;

	if (_NSGetExecutablePath(exe, &sz) != 0) {
		return -1;
	}
	if (pipe(fds) != 0) {
		return -1;
	}
	pid = fork();
	if (pid == 0) {
		close(fds[0]);
		dup2(fds[1], 1);
		close(fds[1]);
		execl(exe, exe, "--emit", (char *)NULL);
		_exit(127);
	}
	close(fds[1]);
	while (off < outsz - 1 && (n = read(fds[0], out + off, outsz - 1 - off)) > 0) {
		off += n;
	}
	out[off] = '\0';
	close(fds[0]);
	if (waitpid(pid, &st, 0) != pid || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
		return -1;
	}
	return (int)off;
}

/* Case lines whose diff is documented as out of lane in the C175 report.
 * They are still printed as C189-DIFF; only a diff outside this list fails. */
static const struct {
	const char *prefix;
	const char *reason;
} known_outoflane[] = {
	{ "galb.small ", "HFS: EINVAL instead of ERANGE for a small buffer" },
	{ "fcntl.getprot ", "VFS: protection class" },
	{ "fcntl.setprot ", "VFS: protection class" },
	{ "renamex.swap ", "HFS lacks RENAME_SWAP" },
	{ "spawnattr3.missing ", "kernel: pid not set when spawn exec fails" },
	{ "proc2.pid0 ", "kernel proc_info: pid 0 not EPERM" },
	{ "fdinfo2.wrongflavor ", "kernel proc_info: EOPNOTSUPP vs ENOSYS" },
	{ "c178.task.vm ", "kernel task_info: TASK_VM_INFO count short" },
	{ "c178.vm.region ", "kernel VM: vm_region_64 MIG_BAD_ARGUMENTS (C55)" },
	{ "c178.vm.recurse ", "kernel VM: vm_region_recurse_64 MIG_BAD_ARGUMENTS" },
	{ "c178.vm.stack ", "kernel VM: vm_region_64 MIG_BAD_ARGUMENTS (C55)" },
	{ "c178.vm.file ", "kernel VM: vm_region_64 MIG_BAD_ARGUMENTS (C55)" },
	{ "c178.vm.badflavor ", "kernel VM: vm_region_64 MIG_BAD_ARGUMENTS (C55)" },
	{ "c178.vm.map ", "kernel VM: vm_map MIG_BAD_ARGUMENTS" },
	{ "c178.vm.alias ", "consequence of vm_map failing" },
	{ "c178.vm.map_region ", "consequence of vm_map failing" },
	{ "c178.vm.gone ", "consequence of vm_region_64 failing" },
	{ "c178.vm.protect ", "consequence of vm_region_64 failing" },
	{ "c185.port.kobject ", "kernel mach_port_kobject: object_type not set" },
	{ "c185.port.rename_busy ", "kernel mach_port_rename: KERN_NOT_SUPPORTED vs host MIG_BAD_ID" },
	{ "c185.mem.vm_remap ", "kernel VM: vm_remap MIG_BAD_ARGUMENTS (C55)" },
	{ "c185.mem.vm_remap_copy ", "consequence of vm_remap failing" },
	{ "c185.host.vm64 ", "kernel host_statistics64: count short" },
	{ "c189.spawnattr4.getbinpref0 ", "xnu libsyscall: host returns EINVAL for count 0" },
	{ "c189.poll.select_big ", "kernel select: fd_nfiles clamp instead of host EINVAL" },
	{ "c189.task.vm_purgeable ", "kernel task_info: TASK_VM_INFO count short" },
	{ "c189.thr.kernel_port ", "kernel thread_get_special_port: THREAD_KERNEL_PORT succeeds" },
	{ "c195.sig5.onstack ", "kernel signal delivery: SA_ONSTACK not honoured" },
	{ "sendfile2 ", "kernel: sendfile syscall not implemented (SIGSYS)" },
	{ "c197.sendfile.", "kernel: sendfile syscall not implemented (SIGSYS)" },
	{ "c197.task.vm ", "kernel task_info: TASK_VM_INFO count short" },
	{ "c197.task.host_vm64 ", "kernel host_statistics64: count short" },
	{ "c202.mmap.prot_unmapped ", "kernel VM: mprotect on an unmapped range succeeds" },
	{ "c202.sigalt.onstack ", "kernel signal delivery: SA_ONSTACK not honoured (same as c195.sig5.onstack)" },
	{ "c206.ren.exchangedata ", "kernel VFS: exchangedata swap succeeds in guest; host kernel returns ENOTSUP (deprecated syscall unsupported, verified on host APFS home and /tmp)" },
	{ "c208.mmap.map32 ", "kernel VM: guest mmap accepts MAP_32BIT (0x8000, undefined on Darwin) and allocates; host returns ENOMEM (verified on host)" },
	{ "c208.file.utimens_specific ", "kernel VFS: guest HFS stores whole-second timestamps (nsec truncated to 0); host APFS preserves tv_nsec=123000000" },
	{ "c218.aio.lio_wait_none ", "guest lio_listio with SIGEV_NONE sigevent returns -1 (data correct, aio_error 0) where host returns 0; aio/lio implementation is libsystem_c (no lio wrapper in libsystem_kernel glue), handover from libsystem_kernel lane" },
	{ "c218.ptrace.attach ", "guest kernel sys_ptrace PT_ATTACH returns ENOTSUP(45) where host returns EPERM(1) for own child (host micro-probe pinned); ptrace is a direct syscall, no wrapper in libsystem_kernel, kernel handover" },
	{ "c218.ptrace.attach_self ", "guest kernel sys_ptrace PT_ATTACH self returns ENOTSUP(45) where host returns EINVAL(22); same direct-syscall kernel handover as attach" },
	{ "c218.ptrace.attach_stopped_poll ", "consequence of the c218.ptrace.attach known diff: guest attach succeeds so the child is stopped, host attach is EPERM" },
	{ "c218.ptrace.detach ", "consequence of the c218.ptrace.attach known diff: guest detach succeeds after a successful attach, host has nothing attached" },
	{ "c212.mnotify.req_null ", "kernel mach_port_request_notification: guest XNU returns KERN_INVALID_RIGHT(17) for MACH_PORT_NULL/NO_SENDERS (osfmk/ipc/mach_port.c); host returns KERN_INVALID_ARGUMENT(4)" },
	{ "c222.ps.extract ", "kernel IPC: guest mach_port_extract_member from the second portset returns kr12 where host returns 0 (port is a member of both sets on host; get_set_status lines matched); libsystem_kernel stub is a MIG pass-through, kernel handover" },
	{ "c222.mm.madv_zero ", "kernel BSD: guest Kernel/xnu/bsd/kern/kern_mman.c madvise switch has no MADV_ZERO(11) case (default EINVAL, contents preserved) where host returns 0 and zeroes; _madvise in libsystem_kernel is a trap stub with no advice translation, kernel handover" },
	{ "c222.mm.map_rwx ", "kernel VM: guest vm_map allows PROT_WRITE|PROT_EXEC anon mapping (no W^X enforcement) where host fails; same class as c208.mmap.map32 known diff, kernel handover" },
	{ "c279.mm.prot_rwx ", "kernel VM: guest allows mprotect to RWX on anon memory (no W^X enforcement) where host refuses; FREEDOM (Eden never enforces W^X/code-signing), kernel handover, same class as c222.mm.map_rwx" },
	{ "c212.sigpg.killpg_neg ", "kernel kill permission: killpg(-1,0) is libc __kill(1,0) (host-verified EPERM for a non-owner of pid 1); guest r=0, so the kernel permission check differs; stub/wrapper code is identical" },
	{ "c228.mvm.wire ", "kernel VM: guest mach_vm_wire with mach_host_self() returns kr0 where host returns kr22 (argument/privilege validation differs in the kernel); _mach_vm_wire in libsystem_kernel is a MIG pass-through, kernel handover" },
	{ "c233.vm.copy ", "kernel VM: guest vm_copy returns MIG_BAD_ARGUMENTS(-304) where host returns kr0 and copies; vm_copy is a kernel mach trap and the libsystem_kernel stub is a MIG pass-through, kernel handover" },
	{ "c233.mm.seek ", "kernel VFS: guest lseek SEEK_DATA/SEEK_HOLE returns -1 where host APFS reports data at 0, hole and data again; lseek is a kernel syscall with no libsystem_kernel wrapper logic, kernel handover" },
	{ "c233.host.thr_assign ", "kernel mach: guest thread_get_assignment returns kr0 with a pset port where host returns MIG_BAD_ID(-303); host_* MIG calls are answered by the kernel and the stub is a pass-through, kernel handover (guest more capable)" },
	{ "c233_filefh signal=", "guest kernel has no getfh/fhopen syscall: the case dies with SIGSYS(12) (host returns EPERM for getfh), kernel handover; split from c233_file4 so the other file checks still run" },
	{ "c233.file.getfh ", "not reached in the guest: preceding getfh call kills the case with SIGSYS; host pins r=-1 EPERM, kernel handover (same as c233_filefh signal)" },
	{ "c246.ptrace.attachexc_child ", "guest kernel sys_ptrace PT_ATTACHEXC on a running own child returns 0 where host returns EPERM(1); ptrace is a direct syscall with no wrapper in libsystem_kernel (no ptrace symbol there), kernel handover (same class as c218.ptrace.attach)" },
	{ "c251.port.rename_busy ", "kernel mach_port_rename: guest returns KERN_NAME_EXISTS(46) for an existing dead name, host returns MIG_BAD_ID(-303); the libsystem_kernel stub is a MIG pass-through, same class as c185.port.rename_busy" },
	{ "c251.port.rename_free ", "consequence of the same kernel mach_port_rename handover: guest returns KERN_NAME_EXISTS(46) even for a free name, host MIG_BAD_ID(-303)" },
	{ "c257.special.kernel ", "kernel task_get_special_port: guest returns the kernel port (kr0, send right) where host returns KERN_DENIED(53) (platform policy); the libsystem_kernel stub is a MIG pass-through, kernel handover (same class as c189.thr.kernel_port)" },
	{ "c257.special.access ", "kernel task_get_special_port: guest returns kr0 with MACH_PORT_NULL for TASK_ACCESS_PORT where host returns a real port; stub is a MIG pass-through, kernel handover" },
	{ "c257.special.debug ", "kernel task_get_special_port: guest returns kr0 with MACH_PORT_NULL for TASK_DEBUG_CONTROL_PORT where host returns a real port; stub is a MIG pass-through, kernel handover" },
	{ "c257.special.set_host ", "kernel task_set_special_port: host denies TASK_HOST_PORT with KERN_NO_ACCESS(8) under platform policy, guest policy differs; stub is a MIG pass-through, kernel handover" },
	{ "c257.special.set_access ", "consequence of the TASK_ACCESS_PORT handover: host has a port to set and returns KERN_NO_ACCESS(8), guest has MACH_PORT_NULL" },
	{ "c257.special.set_debug ", "consequence of the TASK_DEBUG_CONTROL_PORT handover: host has a port to set and returns 0, guest has MACH_PORT_NULL" },
	{ "c257.special.thread_kernel ", "kernel thread_get_special_port: guest returns the kernel port (kr0) where host returns KERN_DENIED(53); same class as c189.thr.kernel_port, stub is a MIG pass-through, kernel handover" },
	{ "c257.special.thread_set_kernel ", "consequence of the THREAD_KERNEL_PORT handover: guest permits the set on a port it can read, host is denied the port at get" },
	{ "c233.thr.task_threads ", "host nondeterministic: thread port names all non-zero varies between identical host runs (all_nz 1 and 0), C273 observed" },
	{ "c273.kq.proc ", "host nondeterministic: EVFILT_PROC NOTE_EXIT data observed 0 and 1 on identical host runs" },
	{ "c295.fc.protclass_get ", "kernel VFS: guest HFS image has no protection classes, fcntl F_GETPROTECTIONCLASS returns -1 ENOTSUP(45) where host APFS returns PROTECTION_CLASS_D(3); fcntl is a direct syscall and libsystem_kernel has no protection-class wrapper logic, kernel handover" },
	{ "c295.fc.protclass_set_bad ", "kernel VFS: guest kernel accepts F_SETPROTECTIONCLASS with an invalid class 0 (r=0) where host APFS rejects it with EINVAL(22); fcntl is a direct syscall, kernel handover" },
	{ "c298.aio.pipe_cancel ", "kernel AIO: guest kern_aio.c do_aio_cancel_locked finds the pending pipe aiocb and returns AIO_NOTCANCELED(1) where host returns -1 EBADF(9); aio_cancel is a kernel syscall stub in libsystem_kernel, kernel handover" },
	{ "c298.sys.pri ", "kernel scheduler: getpriority(PRIO_PROCESS,0) returns 0 in the guest where the host returns 5 for the same inherited nice state; getpriority is a generated libsyscall stub, kernel handover" },
	{ "c309.e1.send_neg ", "kernel sys_sendto: guest reports EBADF for a bad fd where host reports EINVAL for a (size_t)-1 length (argument validation order); sendto is a syscall stub, kernel handover" },
	{ "c309.e1.kill_neg2 ", "kernel kill permission: kill(-2,0) succeeds in the guest where the host process group 2 is not ours (EPERM); same class as c212.sigpg.killpg_neg, kernel handover" },
	{ "c309.mm.mem_entry ", "kernel mach_make_memory_entry_64: address 0 size 0 gives KERN_INVALID_ARGUMENT(1) in the guest where host gives KERN_INVALID_ADDRESS(4); mach trap, kernel handover" },
	{ "c309.sock.bind_long ", "kernel socket bind: an oversized sockaddr_un path gives EADDRINUSE(48) in the guest where host gives EROFS(30) from the / lookup; kernel handover" },
	{ "c309.file.linkat_nofollow ", "kernel linkat: guest returns EOPNOTSUPP(45) for linking a symlink itself (flags 0) where host succeeds; kernel handover" },
	{ "c309.vec.rv_nullbase ", "kernel readv: with a NULL iov_base the guest returns 0 at EOF where host returns EFAULT (host validates the iovec first); readv is a syscall stub, kernel handover" },
	{ "c309.more.fchmod_modebad ", "fchmod(fd, -1) succeeds on both; host leaves errno=EPERM(1) from an internal check, guest leaves 0; fchmod is a direct syscall, kernel handover" },
	{ "c309.more.dirent_", "kernel getdirentries: a 16-byte buffer makes the host return EINVAL (smaller than a dirent) before validating the base pointer, while the guest returns entries or EFAULT; syscall stub, kernel handover" },
};

static int
is_known_outoflane(const char *line)
{
	size_t i;

	if (line == NULL) {
		return 0;
	}
	for (i = 0; i < sizeof(known_outoflane) / sizeof(known_outoflane[0]); i++) {
		if (strncmp(line, known_outoflane[i].prefix,
		    strlen(known_outoflane[i].prefix)) == 0) {
			return 1;
		}
	}
	return 0;
}

#define C178_MAX_LINES 8192
#define C178_MAX_SHOW 300

static int
split_lines(char *buf, char *lines[], int max)
{
	int n = 0;
	char *p = buf, *nl;

	while (p != NULL && *p != '\0' && n < max) {
		nl = strchr(p, '\n');
		if (nl != NULL) {
			*nl = '\0';
		}
		if (*p != '\0') {
			lines[n++] = p;
		}
		p = nl != NULL ? nl + 1 : NULL;
	}
	return n;
}

static void
report_diff(int *seq, int *diffs, int *known, int *inlane,
    const char *m, const char *g)
{
	const char *mtext = m != NULL ? m : "<none>";
	const char *gtext = g != NULL ? g : "<none>";

	(*diffs)++;
	if (is_known_outoflane(m) || is_known_outoflane(g)) {
		(*known)++;
	} else {
		(*inlane)++;
	}
	if (*diffs <= C178_MAX_SHOW) {
		printf("C228-DIFF %d mine=[%s] golden=[%s]\n", ++(*seq),
		    mtext, gtext);
	}
}

static int
run_check(const char *golden)
{
	char *mine = NULL, *g = NULL;
	char *ml[C178_MAX_LINES], *gl[C178_MAX_LINES];
	size_t glen = 0;
	FILE *gf;
	int nm = 0, ng = 0, i = 0, j = 0;
	int seq = 0, diffs = 0, known = 0, inlane = 0;

	mine = malloc(1 << 20);
	if (mine == NULL || capture(mine, 1 << 20) < 0) {
		printf("C317-CHECK FAIL reason=capture\n");
		free(mine);
		return 1;
	}

	gf = fopen(golden, "r");
	if (gf == NULL) {
		printf("C317-CHECK FAIL reason=golden_open errno=%d\n", errno);
		free(mine);
		return 1;
	}
	if (fseek(gf, 0, SEEK_END) != 0) {
		fclose(gf);
		free(mine);
		return 1;
	}
	glen = (size_t)ftell(gf);
	rewind(gf);
	g = malloc(glen + 1);
	if (g == NULL || fread(g, 1, glen, gf) != glen) {
		fclose(gf);
		free(g);
		free(mine);
		return 1;
	}
	g[glen] = '\0';
	fclose(gf);

	nm = split_lines(mine, ml, C178_MAX_LINES);
	ng = split_lines(g, gl, C178_MAX_LINES);

	while (i < nm || j < ng) {
		int k = 0, l = 0, d, kk, ll, found = 0;

		if (i < nm && j < ng && strcmp(ml[i], gl[j]) == 0) {
			i++;
			j++;
			continue;
		}
		/* Resync on the nearest later identical non-empty line so a
		 * line the guest lost does not shift every later diff. */
		for (d = 1; d <= 40 && !found; d++) {
			for (kk = 0; kk <= d && kk <= 24 && !found; kk++) {
				ll = d - kk;
				if (ll > 24 || kk + ll == 0) {
					continue;
				}
				if (i + kk < nm && j + ll < ng &&
				    ml[i + kk][0] != '\0' &&
				    strcmp(ml[i + kk], gl[j + ll]) == 0) {
					k = kk;
					l = ll;
					found = 1;
				}
			}
		}
		if (!found) {
			k = i < nm ? 1 : 0;
			l = j < ng ? 1 : 0;
		}
		if (k == 1 && l == 1) {
			report_diff(&seq, &diffs, &known, &inlane, ml[i], gl[j]);
			i++;
			j++;
			continue;
		}
		for (kk = 0; kk < k; kk++) {
			report_diff(&seq, &diffs, &known, &inlane, ml[i + kk], NULL);
		}
		for (ll = 0; ll < l; ll++) {
			report_diff(&seq, &diffs, &known, &inlane, NULL, gl[j + ll]);
		}
		i += k;
		j += l;
	}
	if (diffs == 0) {
		printf("C317-CHECK PASS n=%d\n", ng);
	} else if (inlane == 0) {
		printf("C317-CHECK PASS n=%d diffs=%d known_outoflane=%d\n",
		    ng, diffs, known);
	} else {
		printf("C317-CHECK FAIL n=%d diffs=%d inlane=%d known_outoflane=%d\n",
		    ng, diffs, inlane, known);
	}
	free(g);
	free(mine);
	return inlane == 0 ? 0 : 1;
}

int
main(int argc, char **argv)
{
	if (argc == 0 || argv[0] == NULL) {
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "--child-pgid") == 0) {
		return getpid() == getpgrp() ? 0 : 3;
	}
	if (argc > 1 && strcmp(argv[1], "--child-sigmask") == 0) {
		sigset_t ss;

		sigprocmask(SIG_BLOCK, NULL, &ss);
		return sigismember(&ss, SIGUSR1) == 1 ? 0 : 4;
	}
	if (argc > 1 && strcmp(argv[1], "--child-fd") == 0) {
		int ofd = argc > 2 ? atoi(argv[2]) : -1;
		int cfd = argc > 3 ? atoi(argv[3]) : -1;

		printf("fd%d_open=%d fd%d_open=%d\n", ofd,
		    fcntl(ofd, F_GETFD) >= 0, cfd, fcntl(cfd, F_GETFD) >= 0);
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "--child-maskcheck") == 0) {
		sigset_t ss;
		struct sigaction sa1, sa2;

		sigprocmask(SIG_BLOCK, NULL, &ss);
		sigaction(SIGUSR1, NULL, &sa1);
		sigaction(SIGUSR2, NULL, &sa2);
		printf("blk1=%d blk2=%d ign1=%d dfl1=%d dfl2=%d pgrp_self=%d\n",
		    sigismember(&ss, SIGUSR1) == 1,
		    sigismember(&ss, SIGUSR2) == 1,
		    sa1.sa_handler == SIG_IGN, sa1.sa_handler == SIG_DFL,
		    sa2.sa_handler == SIG_DFL, getpid() == getpgrp());
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "--child-session") == 0) {
		printf("sid_self=%d pgrp_self=%d\n", getsid(0) == getpid(),
		    getpgrp() == getpid());
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "--child-ok") == 0) {
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "--child-mode") == 0) {
		int fd = argc > 2 ? atoi(argv[2]) : -1;
		struct stat sb;
		int r;

		memset(&sb, 0, sizeof(sb));
		r = fstat(fd, &sb);
		printf("mode=%o size=%lld\n",
		    r == 0 ? (unsigned)(sb.st_mode & 0777) : 0,
		    r == 0 ? (long long)sb.st_size : -1);
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "--child-cwd") == 0) {
		char cwd[PATH_MAX], *p;
		int sub = 0;

		if (getcwd(cwd, sizeof(cwd)) != NULL) {
			p = strrchr(cwd, '/');
			sub = p != NULL && strcmp(p + 1, "sub2") == 0;
		}
		printf("cwd_sub2=%d\n", sub);
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "--child-report") == 0) {
		char cwd[PATH_MAX], *base = "";
		int fd0;

		if (getcwd(cwd, sizeof(cwd)) != NULL) {
			char *p = strrchr(cwd, '/');

			base = p != NULL ? p + 1 : cwd;
		}
		fd0 = fcntl(0, F_GETFD);
		printf("cwd_sub=%d stdout_file=1 stdin_closed=%d\n",
		    strcmp(base, "sub") == 0, fd0 < 0);
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "--child-env") == 0) {
		const char *v = argc > 2 ? getenv(argv[2]) : NULL;

		printf("v=%s\n", v != NULL ? v : "(null)");
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "--child-fdopen") == 0) {
		int fd = argc > 2 ? atoi(argv[2]) : -1;

		return fcntl(fd, F_GETFD) >= 0 ? 0 : 1;
	}
	if (argc > 1 && strcmp(argv[1], "--child-fdmask") == 0) {
		int a = argc > 2 ? atoi(argv[2]) : -1;
		int b = argc > 3 ? atoi(argv[3]) : -1;

		return (fcntl(a, F_GETFD) >= 0 ? 1 : 0) |
		    (fcntl(b, F_GETFD) >= 0 ? 2 : 0);
	}
	if (argc > 1 && strcmp(argv[1], "--child-cwdname") == 0) {
		char cwd[PATH_MAX], *p;

		if (getcwd(cwd, sizeof(cwd)) == NULL) {
			return 3;
		}
		p = strrchr(cwd, '/');
		return strcmp(p != NULL ? p + 1 : cwd,
		    argc > 2 ? argv[2] : "") == 0 ? 0 : 2;
	}
	if (argc > 1 && strcmp(argv[1], "--check") == 0 && argc > 2) {
		return run_check(argv[2]);
	}

	g_out = stdout;
	/* Inherited fds above stderr shift the fd numbers cases observe. */
	{
		int fd;

		for (fd = 3; fd < 256; fd++) {
			close(fd);
		}
	}
	emit_cases();
	return 0;
}
