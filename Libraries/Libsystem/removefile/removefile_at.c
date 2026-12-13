/* SPDX-License-Identifier: MPL-2.0
 * removefileat: fd-relative removefile (SDK: removefile.h). The imported
 * tree walker is path-based, so resolve a relative path through the fd.
 */
#include "removefile.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <unistd.h>

int
removefileat(int fd, const char *path, removefile_state_t state,
    removefile_flags_t flags)
{
	char base[PATH_MAX];
	char full[PATH_MAX];

	if (path == NULL) {
		errno = EINVAL;
		return -1;
	}
	if (fd == AT_FDCWD || path[0] == '/')
		return removefile(path, state, flags);
	if (fcntl(fd, F_GETPATH, base) != 0)
		return -1;
	if (snprintf(full, sizeof(full), "%s/%s", base, path) >=
	    (int)sizeof(full)) {
		errno = ENAMETOOLONG;
		return -1;
	}
	return removefile(full, state, flags);
}
