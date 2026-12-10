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
#include <sys/stat.h>
#include <unistd.h>

#define PROGNAME "mount"
#define MOUNT_HFS "/sbin/mount_hfs"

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

	if (argc == 0) {
		/*
		 * No arguments: list mounted filesystems like mount(8), and say
		 * read-write/read-only explicitly so the multi-user gate can see
		 * that "/" came up read-write.
		 */
		struct statfs *mnt;
		int n, i;

		n = getmntinfo(&mnt, MNT_NOWAIT);
		if (n <= 0) {
			fprintf(stderr, "%s: getmntinfo: %s\n", PROGNAME,
			    strerror(errno));
			return 1;
		}
		for (i = 0; i < n; i++) {
			printf("%s on %s (%s, %s)\n",
			    mnt[i].f_mntfromname, mnt[i].f_mntonname,
			    mnt[i].f_fstypename,
			    (mnt[i].f_flags & MNT_RDONLY) ?
			    "read-only" : "read-write");
		}
		return 0;
	}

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
