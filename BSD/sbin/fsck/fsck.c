/*
 * fsck - minimal Apple-style filesystem consistency dispatcher for ravynOS.
 *
 * launchctl's do_potential_fsck() (BSD/old-launchd/support/launchctl.c) runs
 * "fsck -q" (quick check) on the boot volume and, if that reports the volume
 * dirty, falls back to "fsck -fy" (force, assume yes).  The sysroot only ships
 * the HFS-specific tool, so translate those calls into fsck_hfs invocations
 * against the root device.  execv() keeps fsck_hfs's own exit status, so
 * launchctl observes the real result of the check.
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <unistd.h>

#define PROGNAME "fsck"
#define FSCK_HFS "/sbin/fsck_hfs"

/*
 * XNU mounts root with the placeholder f_mntfromname "root_device" (see
 * vfs_rootmountalloc_internal), which is not a node in /dev.  When the name
 * is not an existing absolute path, find the block device whose st_rdev is
 * the st_dev of "/".  libSystem has no devname(3), and readdir(3) on devfs
 * stops after ~190 entries, so probe the IOMediaBSDClient names (diskN,
 * diskNsM) directly.
 */
static const char *
root_device(char *buf, size_t buflen)
{
	struct statfs sfs;
	struct stat st, dst;
	const char *dev;
	int unit, slice;

	if (statfs("/", &sfs) != 0) {
		fprintf(stderr, "%s: statfs(/): %s\n", PROGNAME, strerror(errno));
		return NULL;
	}
	dev = sfs.f_mntfromname;
	if (dev[0] == '/' && stat(dev, &st) == 0)
		return strcpy(buf, dev);
	if (stat("/", &st) == 0) {
		for (unit = 0; unit < 16; unit++) {
			for (slice = 0; slice < 16; slice++) {
				if (slice == 0)
					snprintf(buf, buflen, "/dev/disk%d", unit);
				else
					snprintf(buf, buflen, "/dev/disk%ds%d", unit, slice);
				if (stat(buf, &dst) == 0 && S_ISBLK(dst.st_mode) &&
				    dst.st_rdev == st.st_dev)
					return buf;
			}
		}
	}
	fprintf(stderr, "%s: cannot find root device for \"%s\"\n", PROGNAME, dev);
	return NULL;
}

int
main(int argc, char **argv)
{
	char devbuf[MAXPATHLEN];
	const char *dev;
	char *nargv[16];
	int i, n = 0;

	dev = root_device(devbuf, sizeof(devbuf));
	if (dev == NULL)
		return 2;

	nargv[n++] = (char *)FSCK_HFS;
	/* launchctl passes -q or -fy; fsck_hfs accepts both verbatim. */
	for (i = 1; i < argc && n < 12; i++) {
		if (argv[i][0] == '-')
			nargv[n++] = argv[i];
	}
	nargv[n++] = (char *)dev;
	nargv[n] = NULL;

	execv(FSCK_HFS, nargv);
	fprintf(stderr, "fsck: execv %s: %s\n", FSCK_HFS, strerror(errno));
	return 2;
}
