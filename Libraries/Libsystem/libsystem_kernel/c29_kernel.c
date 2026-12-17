/*
 * C29: libsystem_kernel export gaps vs host SDK .tbd (arm64-macos).
 *
 * Host-probe facts (tools/tests/C29-probe.c on macOS 26.3.1 arm64):
 *   task_read_for_pid(self,pid,&t)=0 with a fresh port; bad pid=-1/ESRCH,
 *   bad task=-1/EINVAL.  preadv/pwritev preserve the file offset,
 *   iovcnt=0 -> -1/EINVAL, NULL iovec -> -1/EFAULT.
 *   mkfifoat/mknodat by dirfd; file dirfd -> ENOTDIR, bad fd -> EBADF,
 *   AT_FDCWD -> cwd.
 *   freadlink works only on O_SYMLINK fds (regular file -> EINVAL,
 *   bad fd -> EBADF), truncates to bufsize without NUL.
 *   proc_pidpath_audittoken: tiny buffer -> 0/ENOMEM.
 *   posix_spawn_file_actions_addchdir/addfchdir return 0.
 *
 * The Eden kernel syscall table ends at 539 (task_read_for_pid); the
 * newer BSD syscalls (preadv 540, freadlink 551, mkfifoat 553,
 * mknodat 554) do not exist there, so eligible wrappers are emulated
 * in userland over the existing pread/pwrite/mkfifo/mknod/F_GETPATH/
 * readlink syscalls with the host-observed errno behaviour.
 */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>

extern ssize_t pread(int, void *, size_t, off_t);
extern ssize_t pwrite(int, const void *, size_t, off_t);
extern int mkfifo(const char *, mode_t);
extern int mknod(const char *, mode_t, dev_t);
extern ssize_t readlink(const char *, char *, size_t);
extern int proc_pidpath(int, void *, uint32_t);
extern int posix_spawn_file_actions_addchdir_np(void *, const char *);
extern int posix_spawn_file_actions_addfchdir_np(void *, int);
extern int __ulock_wait(uint32_t, void *, uint64_t, uint32_t);

#if defined(__arm64__)
/* Public arm64 wrappers over the generated ___task_* stubs in
 * libsyscalls.a (z7_task_read_for_pid.s covers __x86_64__ only).
 * The generated stubs use cerror_nocancel, matching the host's
 * -1/errno result convention. */
extern int __task_read_for_pid(unsigned int, int, unsigned int *);
extern int __task_inspect_for_pid(unsigned int, int, unsigned int *);

int
task_read_for_pid(unsigned int target_tport, int pid, unsigned int *t)
{
	if (t == NULL) {
		errno = EFAULT;
		return -1;
	}
	*t = 0;
	return __task_read_for_pid(target_tport, pid, t);
}

int
task_inspect_for_pid(unsigned int target_tport, int pid, unsigned int *t)
{
	if (t == NULL) {
		errno = EFAULT;
		return -1;
	}
	*t = 0;
	return __task_inspect_for_pid(target_tport, pid, t);
}
#endif

/* Host-pinned order for a negative preadv offset: the fd/type error wins
 * first (EBADF, ESPIPE for a pipe; EISDIR is reported as EINVAL), and only
 * a healthy fd gives EINVAL.  pread(...,0) surfaces the fd/type error. */
static ssize_t
c29_preadv_neg_offset(int fd)
{
	if (pread(fd, NULL, 0, 0) < 0) {
		if (errno == EISDIR)
			errno = EINVAL;
		return -1;
	}
	errno = EINVAL;
	return -1;
}

static ssize_t
c29_preadv_impl(int fd, const struct iovec *iov, int iovcnt, off_t offset)
{
	int i;
	ssize_t total = 0;
	int all_zero = 1;

	if (iovcnt <= 0 || iovcnt > IOV_MAX) {
		errno = EINVAL;
		return -1;
	}
	if (iov == NULL) {
		errno = EFAULT;
		return -1;
	}
	if (offset < 0)
		return c29_preadv_neg_offset(fd);
	for (i = 0; i < iovcnt; i++) {
		if (iov[i].iov_len != 0)
			all_zero = 0;
	}
	if (all_zero) {
		/* Zero-length iovecs still reach the file's read op on the
		 * host: a pipe gives ESPIPE, a directory EISDIR. */
		return pread(fd, NULL, 0, offset);
	}
	for (i = 0; i < iovcnt; i++) {
		const char *base = (const char *)iov[i].iov_base;
		size_t len = iov[i].iov_len;
		while (len > 0) {
			ssize_t n = pread(fd, (void *)base, len, offset);
			if (n < 0)
				return total > 0 ? total : -1;
			if (n == 0)
				return total;
			base += (size_t)n;
			len -= (size_t)n;
			offset += n;
			total += n;
		}
	}
	return total;
}

static ssize_t
c29_pwritev_impl(int fd, const struct iovec *iov, int iovcnt, off_t offset)
{
	int i;
	ssize_t total = 0;
	int all_zero = 1;

	if (iovcnt <= 0 || iovcnt > IOV_MAX) {
		errno = EINVAL;
		return -1;
	}
	if (iov == NULL) {
		errno = EFAULT;
		return -1;
	}
	/* Host order differs from preadv: a negative offset is EINVAL even
	 * for a bad fd or a pipe (host probe: pwritev(-1,..,-1) and
	 * pwritev(pipe,..,-1) are both EINVAL). */
	if (offset < 0) {
		errno = EINVAL;
		return -1;
	}
	for (i = 0; i < iovcnt; i++) {
		if (iov[i].iov_len != 0)
			all_zero = 0;
	}
	if (all_zero)
		return pwrite(fd, NULL, 0, offset);
	for (i = 0; i < iovcnt; i++) {
		const char *base = (const char *)iov[i].iov_base;
		size_t len = iov[i].iov_len;
		while (len > 0) {
			ssize_t n = pwrite(fd, base, len, offset);
			if (n < 0)
				return total > 0 ? total : -1;
			if (n == 0)
				return total;
			base += (size_t)n;
			len -= (size_t)n;
			offset += n;
			total += n;
		}
	}
	return total;
}

ssize_t preadv(int fd, const struct iovec *iov, int iovcnt, off_t offset);
ssize_t preadv$NOCANCEL(int fd, const struct iovec *iov, int iovcnt, off_t offset);

ssize_t
preadv(int fd, const struct iovec *iov, int iovcnt, off_t offset)
{
	return c29_preadv_impl(fd, iov, iovcnt, offset);
}

ssize_t
preadv$NOCANCEL(int fd, const struct iovec *iov, int iovcnt, off_t offset)
{
	return c29_preadv_impl(fd, iov, iovcnt, offset);
}

ssize_t pwritev(int fd, const struct iovec *iov, int iovcnt, off_t offset);
ssize_t pwritev$NOCANCEL(int fd, const struct iovec *iov, int iovcnt, off_t offset);

ssize_t
pwritev(int fd, const struct iovec *iov, int iovcnt, off_t offset)
{
	return c29_pwritev_impl(fd, iov, iovcnt, offset);
}

ssize_t
pwritev$NOCANCEL(int fd, const struct iovec *iov, int iovcnt, off_t offset)
{
	return c29_pwritev_impl(fd, iov, iovcnt, offset);
}

/* Resolve dirfd+relative path to an absolute path for mkfifo/mknod.
 * Returns 0 on success (fullpath filled), -1 with errno set. */
static int
c29_resolve_at(int dirfd, const char *path, char *fullpath, size_t fullpath_size)
{
	struct stat st;
	char dirpath[1024];
	size_t need;

	if (path == NULL) {
		errno = EFAULT;
		return -1;
	}
	if (path[0] == '\0') {
		/* The host validates the dirfd even for an empty path:
		 * mkfifoat(-1,"") is EBADF, mkfifoat(regfd,"") ENOTDIR,
		 * mkfifoat(dfd,"") ENOENT.  Never join "<dir>/" (EEXIST). */
		if (dirfd != AT_FDCWD) {
			if (fcntl(dirfd, F_GETPATH, dirpath) < 0)
				return -1;
			if (fstat(dirfd, &st) < 0)
				return -1;
			if (!S_ISDIR(st.st_mode)) {
				errno = ENOTDIR;
				return -1;
			}
		}
		fullpath[0] = '\0';
		return 0;
	}
	if (path[0] == '/' || dirfd == AT_FDCWD) {
		size_t len = strlen(path);
		if (len + 1 > fullpath_size) {
			errno = ENAMETOOLONG;
			return -1;
		}
		memcpy(fullpath, path, len + 1);
		return 0;
	}
	if (fcntl(dirfd, F_GETPATH, dirpath) < 0)
		return -1;
	if (fstat(dirfd, &st) < 0)
		return -1;
	if (!S_ISDIR(st.st_mode)) {
		errno = ENOTDIR;
		return -1;
	}
	need = strlen(dirpath) + 1 + strlen(path) + 1;
	if (need > fullpath_size) {
		errno = ENAMETOOLONG;
		return -1;
	}
	/* join dirpath + "/" + path, avoiding a double slash at root */
	if (dirpath[0] == '/' && dirpath[1] == '\0')
		snprintf(fullpath, fullpath_size, "/%s", path);
	else
		snprintf(fullpath, fullpath_size, "%s/%s", dirpath, path);
	return 0;
}

int
mkfifoat(int dirfd, const char *path, mode_t mode)
{
	char fullpath[1024];

	if (c29_resolve_at(dirfd, path, fullpath, sizeof(fullpath)) < 0)
		return -1;
	return mkfifo(fullpath, mode);
}

int
mknodat(int dirfd, const char *path, mode_t mode, dev_t dev)
{
	char fullpath[1024];

	if (c29_resolve_at(dirfd, path, fullpath, sizeof(fullpath)) < 0)
		return -1;
	return mknod(fullpath, mode, dev);
}

ssize_t
freadlink(int fd, char *buf, size_t bufsize)
{
	struct stat st;
	char pathbuf[1024];

	if (buf == NULL) {
		errno = EFAULT;
		return -1;
	}
	if (fstat(fd, &st) < 0)
		return -1;
	if (!S_ISLNK(st.st_mode)) {
		errno = EINVAL;
		return -1;
	}
	/* Eden kernel has no SYS_freadlink (551 > 539); emulate via
	 * F_GETPATH + readlink.  A symlink unlinked after open is not
	 * resolvable this way; the host's freadlink answers EINVAL there,
	 * so map the vanished path to EINVAL to match it. */
	if (fcntl(fd, F_GETPATH, pathbuf) < 0) {
		if (errno == ENOENT)
			errno = EINVAL;
		return -1;
	}
	{
		ssize_t n = readlink(pathbuf, buf, bufsize);

		/* F_GETPATH can still name the old path after unlink; the
		 * host's freadlink reads the vnode and answers EINVAL. */
		if (n < 0 && errno == ENOENT)
			errno = EINVAL;
		return n;
	}
}

struct c29_audit_token {
	unsigned int val[8];
};

int
proc_pidpath_audittoken(struct c29_audit_token *audittoken, void *buffer,
    uint32_t buffersize)
{
	/* The host validates the full token kernel-side (fabricated
	 * tokens get ESRCH); the Eden kernel proc_info has no
	 * audittoken flavour, so the pid in val[5] (BSM token layout,
	 * matching audit_token_to_pid) selects the process. */
	if (buffersize < 1024) {
		/* Host checks PROC_PIDPATHINFO_SIZE (MAXPATHLEN=1024) before token deref. */
		errno = ENOMEM;
		return 0;
	}
	if (audittoken == NULL) {
		errno = EFAULT;
		return 0;
	}
	return proc_pidpath((int)audittoken->val[5], buffer, buffersize);
}

int
posix_spawn_file_actions_addchdir(void *file_actions, const char *path)
{
	return posix_spawn_file_actions_addchdir_np(file_actions, path);
}

int
posix_spawn_file_actions_addfchdir(void *file_actions, int fd)
{
	return posix_spawn_file_actions_addfchdir_np(file_actions, fd);
}

/* Host __ulock_wait2 (SYS 544) does not exist in the Eden kernel
 * (table ends at 539).  Its 4th arg is timeout in nanoseconds and 5th
 * arg is value2 (verified on host: 50_000_000 -> 50ms ETIMEDOUT).
 * Emulate over __ulock_wait (515, microsecond timeout). */
int
__ulock_wait2(uint32_t operation, void *addr, uint64_t value,
    uint64_t timeout_ns, uint64_t value2)
{
	uint32_t timeout_us;

	(void)value2;
	if (timeout_ns == 0) {
		timeout_us = 0;
	} else {
		uint64_t us = timeout_ns / 1000ULL;
		if (us == 0)
			timeout_us = 1;
		else if (us > 0xffffffffULL)
			timeout_us = 0xffffffffU;
		else
			timeout_us = (uint32_t)us;
	}
	return __ulock_wait(operation, addr, value, timeout_us);
}
