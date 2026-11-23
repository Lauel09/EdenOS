/*-
 * ravynOS B3: missing libsystem entry points used by Apple's libarchive.
 *
 * - archive_allow_format(): Apple's entitlement gate (XAR).  An unentitled
 *   process is allowed every format by Apple's own code, so return true.
 * - mkfifoat()/mknodat(): ravynOS libsystem lacks the *at variants; implement
 *   them from the plain calls (AT_FDCWD is the only path libarchive uses).
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
#include <stdbool.h>

bool archive_allow_format(const char *format);

bool
archive_allow_format(const char *format)
{
	(void)format;
	return true;
}

int
mkfifoat(int fd, const char *path, mode_t mode)
{
	if (fd != AT_FDCWD) { errno = ENOTSUP; return -1; }
	return mkfifo(path, mode);
}

int
mknodat(int fd, const char *path, mode_t mode, dev_t dev)
{
	if (fd != AT_FDCWD) { errno = ENOTSUP; return -1; }
	return mknod(path, mode, dev);
}
