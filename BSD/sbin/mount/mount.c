/*
 * mount - minimal Apple-style mount dispatcher for ravynOS.
 *
 * launchctl's do_potential_fsck() finishes with "mount -uw /" to upgrade the
 * read-only root to read-write once fsck succeeds, and the multi-user path
 * also runs "mount -vat nonfs" (which mounts the entries in /etc/fstab).  This
 * sysroot has no fstab and its only filesystem tool is mount_hfs, so handle
 * the root remount with mount_hfs and treat the empty-fstab -vat case as a
 * successful no-op.
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <unistd.h>

#define MOUNT_HFS "/sbin/mount_hfs"

static const char *
root_device(char *buf, size_t buflen)
{
	struct statfs sfs;
	const char *dev;

	if (statfs("/", &sfs) != 0) {
		fprintf(stderr, "mount: statfs(/): %s\n", strerror(errno));
		return NULL;
	}
	dev = sfs.f_mntfromname;
	if (dev[0] != '/') {
		snprintf(buf, buflen, "/dev/%s", dev);
		dev = buf;
	}
	return dev;
}

int
main(int argc, char **argv)
{
	char devbuf[MAXPATHLEN];
	const char *dev;
	const char *mountpoint;
	char *nargv[6];
	int ch;

	optind = optreset = 1;
	while ((ch = getopt(argc, argv, "vat:uo:wfrn")) != -1) {
		switch (ch) {
		case 't':
		case 'u':
		case 'f':
		case 'r':
		case 'n':
			/* fstab is empty in the sysroot; nothing to mount. */
			break;
		default:
			break;
		}
	}
	argc -= optind;
	argv += optind;

	if (argc == 0)
		return 0;		/* e.g. "mount -vat nonfs", empty fstab */

	mountpoint = argv[argc - 1];
	if (strcmp(mountpoint, "/") != 0) {
		fprintf(stderr, "mount: unsupported mount point %s\n", mountpoint);
		return 1;
	}

	dev = root_device(devbuf, sizeof(devbuf));
	if (dev == NULL)
		return 2;

	nargv[0] = (char *)MOUNT_HFS;
	nargv[1] = (char *)"-o";
	nargv[2] = (char *)"update";
	nargv[3] = (char *)dev;
	nargv[4] = (char *)"/";
	nargv[5] = NULL;

	execv(MOUNT_HFS, nargv);
	fprintf(stderr, "mount: execv %s: %s\n", MOUNT_HFS, strerror(errno));
	return 2;
}
