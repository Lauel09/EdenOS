/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Names macOS exports from libsystem_kernel that the public xnu sources do not
 * define: the library's version symbols and the double underscore spellings of
 * the stat family (tools/tests/C52-probe.c, golden C52-probe.host.txt).
 */
#include <sys/mount.h>
#include <sys/stat.h>

char ____kernelVersionString[] =
    "@(#)PROGRAM:kernel  PROJECT:Libsyscall-12377.121.6\n";
const int ____kernelVersionNumber = (int)0xcccccccd;

int __fstat(int fd, struct stat *st) { return fstat(fd, st); }
int __lstat(const char *path, struct stat *st) { return lstat(path, st); }
int __stat(const char *path, struct stat *st) { return stat(path, st); }
int __fstatfs(int fd, struct statfs *st) { return fstatfs(fd, st); }
int __statfs(const char *path, struct statfs *st) { return statfs(path, st); }
int __getfsstat(struct statfs *buf, int bufsize, int flags)
{
	return getfsstat(buf, bufsize, flags);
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
