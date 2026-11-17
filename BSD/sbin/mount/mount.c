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

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <unistd.h>

#define PROGNAME "mount"
#define MOUNT_HFS "/sbin/mount_hfs"

/*
 * XNU mounts root with the placeholder f_mntfromname "root_device" (see
 * vfs_rootmountalloc_internal), which is not a node in /dev.  When the name
 * is not an existing absolute path, find the block device whose st_rdev is
 * the st_dev of "/" by scanning /dev (libSystem has no devname(3)).
 */
static const char *
root_device(char *buf, size_t buflen)
{
	struct statfs sfs;
	struct stat st, dst;
	struct dirent *de;
	DIR *d;
	const char *dev;

	if (statfs("/", &sfs) != 0) {
		fprintf(stderr, "%s: statfs(/): %s\n", PROGNAME, strerror(errno));
		return NULL;
	}
	dev = sfs.f_mntfromname;
	if (dev[0] == '/' && stat(dev, &st) == 0)
		return strcpy(buf, dev);
	if (stat("/", &st) == 0 && (d = opendir("/dev")) != NULL) {
		while ((de = readdir(d)) != NULL) {
			snprintf(buf, buflen, "/dev/%s", de->d_name);
			if (stat(buf, &dst) == 0 && S_ISBLK(dst.st_mode) &&
			    dst.st_rdev == st.st_dev) {
				closedir(d);
				return buf;
			}
		}
		closedir(d);
	}
	fprintf(stderr, "%s: cannot find root device for \"%s\"\n", PROGNAME, dev);
	return NULL;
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
