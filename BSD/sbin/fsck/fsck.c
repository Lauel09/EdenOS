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
#include <unistd.h>

#define FSCK_HFS "/sbin/fsck_hfs"

static const char *
root_device(char *buf, size_t buflen)
{
	struct statfs sfs;
	const char *dev;

	if (statfs("/", &sfs) != 0) {
		fprintf(stderr, "fsck: statfs(/): %s\n", strerror(errno));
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
