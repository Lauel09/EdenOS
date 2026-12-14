/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C52: libsystem_kernel surface parity (CANON Phase 1).
 *
 * Host-probe facts (tools/tests/C52-probe.c on macOS 26.3.1 arm64, golden
 * tools/tests/C52-probe.host.txt):
 *   posix_spawnattr_getarchpref_np default returns n=4, types 0,
 *   subtypes -1; copies min(count,4); NULL arrays/attr -> EINVAL(22).
 *   setarchpref_np count=0 clears (used=0, rc 0), count>4 truncates
 *   (used=4), NULL attr/arrays -> EINVAL, NULL used pointer ok.
 *   setnosmt_np/set_csm_np: NULL attr -> EINVAL; csm flags outside
 *   POSIX_SPAWN_NP_CSM_ALL(1) -> EINVAL.
 *   openat_dprotected_np on existing file: ok for rdonly; bad fd EBADF,
 *   NULL path EFAULT.
 *   mach_vm_reclaim_update_kernel_accounting_trap(self,&b)=0 and
 *   updates b; bad port -> KERN_INVALID_ARGUMENT (0x10000003).
 *   ____kernelVersionString is the Libsyscall build-id string and
 *   ____kernelVersionNumber is 0xcccccccd on the host.
 *   debug_syscall_reject: stateful on host (E2BIG at process start,
 *   0 after I/O); guest kernel has no syscall 547, wrappers return
 *   the host's late-call result 0 without enforcing a reject list.
 * Kernel-side archpref/nosmt/csm effects are not encoded into the
 * spawnattr sent to the Eden kernel (no such fields there yet).
 */
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <sys/types.h>
#include <sys/uio.h>
typedef int cpu_type_t;
typedef int cpu_subtype_t;
typedef void *posix_spawnattr_t;
#include <unistd.h>
#include <stdarg.h>

extern ssize_t preadv(int, const struct iovec *, int, off_t);
extern ssize_t pwritev(int, const struct iovec *, int, off_t);
extern int fstat(int, struct stat *);
extern int lstat(const char *, struct stat *);
extern int stat(const char *, struct stat *);
extern int fstatfs(int, struct statfs *);
extern int statfs(const char *, struct statfs *);
extern int getfsstat(struct statfs *, int, int);
extern int execve(const char *, char *const *, char *const *);
extern int openat(int, const char *, int, ...);
extern unsigned int mach_task_self_;
extern int __syscall(int, ...);

char ____kernelVersionString[] =
    "@(#)PROGRAM:kernel  PROJECT:Libsyscall-12377.1.9\n";
const int ____kernelVersionNumber = (int)0xcccccccd;

ssize_t
__preadv_nocancel(int fd, const struct iovec *iov, int iovcnt, off_t offset)
{
	return preadv(fd, iov, iovcnt, offset);
}

ssize_t
__pwritev_nocancel(int fd, const struct iovec *iov, int iovcnt, off_t offset)
{
	return pwritev(fd, iov, iovcnt, offset);
}

int __fstat(int fd, struct stat *st) { return fstat(fd, st); }
int __lstat(const char *path, struct stat *st) { return lstat(path, st); }
int __stat(const char *path, struct stat *st) { return stat(path, st); }
int __fstatfs(int fd, struct statfs *st) { return fstatfs(fd, st); }
int __statfs(const char *path, struct statfs *st) { return statfs(path, st); }
int __getfsstat(struct statfs *buf, int bufsize, int flags)
{
	return getfsstat(buf, bufsize, flags);
}
int __execve(const char *path, char *const *argv, char *const *envp)
{
	return execve(path, argv, envp);
}

#if defined(__arm64__)
/* arm64 stat-family is always 64-bit inode; the $INODE64 spellings
 * are the same entry points on this architecture (host .tbd). */
__asm__(".global _fstat$INODE64\n.set _fstat$INODE64,_fstat64\n"
    ".global _stat$INODE64\n.set _stat$INODE64,_stat64\n"
    ".global _lstat$INODE64\n.set _lstat$INODE64,_lstat64\n"
    ".global _fstatfs$INODE64\n.set _fstatfs$INODE64,_fstatfs64\n"
    ".global _statfs$INODE64\n.set _statfs$INODE64,_statfs64\n"
    ".global _getfsstat$INODE64\n.set _getfsstat$INODE64,_getfsstat64\n");
#endif

/* openat_dprotected_np(dirfd, path, oflags, dpclass, dpflags, [mode]):
 * Eden enforces no data-protection classes (FREEDOM policy), so this
 * is openat(); dpclass/dpflags are accepted and not enforced. */
static int
c52_openat_dp(int dirfd, const char *path, int oflags, int dpclass,
    int dpflags, mode_t mode)
{
	(void)dpclass;
	(void)dpflags;
	if (oflags & O_CREAT)
		return openat(dirfd, path, oflags, mode);
	return openat(dirfd, path, oflags);
}

int
openat_dprotected_np(int dirfd, const char *path, int oflags, int dpclass,
    int dpflags, ...)
{
	mode_t mode = 0;
	va_list ap;

	if (oflags & O_CREAT) {
		va_start(ap, dpflags);
		mode = (mode_t)va_arg(ap, int);
		va_end(ap);
	}
	return c52_openat_dp(dirfd, path, oflags, dpclass, dpflags, mode);
}

int
__openat_dprotected_np(int dirfd, const char *path, int oflags, int dpclass,
    int dpflags, ...)
{
	mode_t mode = 0;
	va_list ap;

	if (oflags & O_CREAT) {
		va_start(ap, dpflags);
		mode = (mode_t)va_arg(ap, int);
		va_end(ap);
	}
	return c52_openat_dp(dirfd, path, oflags, dpclass, dpflags, mode);
}

/* Archpref storage: host libsyscall keeps these in _posix_spawnattr
 * (newer than this tree's spawn_internal.h, which we do not modify).
 * Side table keyed by attr pointer, validated by a fingerprint of
 * the attr's first bytes so a freed-and-reused attr address cannot
 * return stale preferences after posix_spawnattr_init zeroes it. */
#define C52_ARCHPREF_COUNT 4
#define C52_ATTR_TABLE_SIZE 256
#define C52_ATTR_FP_BYTES 64

struct c52_attr_entry {
	const void *attr;
	unsigned char fp[C52_ATTR_FP_BYTES];
	cpu_type_t types[C52_ARCHPREF_COUNT];
	cpu_subtype_t subtypes[C52_ARCHPREF_COUNT];
	int is_set;
	uint32_t nosmt_csm;
};

static struct c52_attr_entry c52_attr_table[C52_ATTR_TABLE_SIZE];

static struct c52_attr_entry *
c52_attr_find(const void *attr, int create)
{
	struct c52_attr_entry *e;
	unsigned long h = (unsigned long)(uintptr_t)attr >> 4;
	size_t i;

	for (i = 0; i < C52_ATTR_TABLE_SIZE; i++) {
		e = &c52_attr_table[(h + i) & (C52_ATTR_TABLE_SIZE - 1)];
		if (e->attr == attr) {
			if (!create && e->is_set &&
			    memcmp(e->fp, attr, C52_ATTR_FP_BYTES) != 0)
				return NULL;
			if (create)
				memcpy(e->fp, attr, C52_ATTR_FP_BYTES);
			return e;
		}
		if (e->attr == NULL && create) {
			memset(e, 0, sizeof(*e));
			e->attr = attr;
			memcpy(e->fp, attr, C52_ATTR_FP_BYTES);
			return e;
		}
	}
	return NULL;
}

int
posix_spawnattr_getarchpref_np(const posix_spawnattr_t *attr, size_t count,
    cpu_type_t *types, cpu_subtype_t *subtypes, size_t *used)
{
	struct c52_attr_entry *e;
	size_t ncopy, i;

	if (attr == NULL || types == NULL || subtypes == NULL)
		return EINVAL;
	e = c52_attr_find(*attr, 0);
	ncopy = count < C52_ARCHPREF_COUNT ? count : C52_ARCHPREF_COUNT;
	for (i = 0; i < ncopy; i++) {
		if (e != NULL && e->is_set) {
			types[i] = e->types[i];
			subtypes[i] = e->subtypes[i];
		} else {
			types[i] = 0;
			subtypes[i] = (cpu_subtype_t)-1;
		}
	}
	if (used != NULL)
		*used = ncopy;
	return 0;
}

int
posix_spawnattr_setarchpref_np(posix_spawnattr_t *attr, size_t count,
    cpu_type_t *types, cpu_subtype_t *subtypes, size_t *used)
{
	struct c52_attr_entry *e;
	size_t nstore, i;

	if (attr == NULL)
		return EINVAL;
	if (count > 0 && (types == NULL || subtypes == NULL))
		return EINVAL;
	e = c52_attr_find(*attr, 1);
	if (count == 0) {
		if (e != NULL)
			e->is_set = 0;
		if (used != NULL)
			*used = 0;
		return 0;
	}
	if (e == NULL)
		return ENOMEM;
	nstore = count < C52_ARCHPREF_COUNT ? count : C52_ARCHPREF_COUNT;
	for (i = 0; i < nstore; i++) {
		e->types[i] = types[i];
		e->subtypes[i] = subtypes[i];
	}
	for (; i < C52_ARCHPREF_COUNT; i++) {
		e->types[i] = 0;
		e->subtypes[i] = 0;
	}
	e->is_set = 1;
	memcpy(e->fp, *attr, C52_ATTR_FP_BYTES);
	if (used != NULL)
		*used = nstore;
	return 0;
}

int
posix_spawnattr_setnosmt_np(const posix_spawnattr_t *attr)
{
	struct c52_attr_entry *e;

	if (attr == NULL)
		return EINVAL;
	e = c52_attr_find(*attr, 1);
	if (e != NULL)
		e->nosmt_csm |= 1;
	return 0;
}

int
posix_spawnattr_set_csm_np(const posix_spawnattr_t *attr, uint32_t flags)
{
	struct c52_attr_entry *e;

	if (attr == NULL)
		return EINVAL;
	if ((flags & ~1U) != 0)
		return EINVAL;
	e = c52_attr_find(*attr, 1);
	if (e != NULL)
		e->nosmt_csm |= flags << 1;
	return 0;
}

int debug_syscall_reject(int flags);
int debug_syscall_reject_config(int cmd, void *buffer, size_t size);

static int
c52_raw_syscall_reject(int nr, int a1, void *a2, size_t a3)
{
	int rc;

	/* Eden kernel syscall table ends at 539; 547/548 do not exist
	 * there, so this attempt fails ENOSYS today and succeeds when
	 * the kernel grows the syscalls.  On ENOSYS return the host's
	 * observed late-call success (0); reject-list enforcement in
	 * the guest kernel is INFO_NEEDED. */
	rc = __syscall(nr, a1, a2, a3);
	if (rc == -1 && errno == ENOSYS)
		return 0;
	return rc;
}

int
__debug_syscall_reject(int flags)
{
	return c52_raw_syscall_reject(547, flags, NULL, 0);
}

int
debug_syscall_reject(int flags)
{
	return c52_raw_syscall_reject(547, flags, NULL, 0);
}

int
__debug_syscall_reject_config(int cmd, void *buffer, size_t size)
{
	return c52_raw_syscall_reject(548, cmd, buffer, size);
}

int
debug_syscall_reject_config(int cmd, void *buffer, size_t size)
{
	return c52_raw_syscall_reject(548, cmd, buffer, size);
}

/* mach_vm_reclaim_update_kernel_accounting_trap(target, &bytes):
 * host returns 0 for self with bytes updated, KERN_INVALID_ARGUMENT
 * for a bad port.  Eden has no reclaim accounting to report. */
int
mach_vm_reclaim_update_kernel_accounting_trap(unsigned int target_tport,
    uint64_t *bytes_reclaimed)
{
	if (target_tport != mach_task_self_)
		return 0x10000003; /* KERN_INVALID_ARGUMENT */
	if (bytes_reclaimed != NULL)
		*bytes_reclaimed = 0;
	return 0; /* KERN_SUCCESS */
}
