#include <copyfile.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <libproc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/attr.h>
#include <sys/wait.h>
#include <sys/clonefile.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <unistd.h>

static void
sysctl_str(const char *name)
{
	char buf[512];
	size_t len = sizeof(buf);

	memset(buf, 0, sizeof(buf));
	if (sysctlbyname(name, buf, &len, NULL, 0) == 0) {
		printf("B3 sysctl %s rc=0 value=%s\n", name, buf);
	} else {
		printf("B3 sysctl %s rc=-1 errno=%d\n", name, errno);
	}
}

static void
sysctl_num(const char *name)
{
	uint64_t v = 0;
	size_t len = sizeof(v);

	if (sysctlbyname(name, &v, &len, NULL, 0) == 0) {
		printf("B3 sysctl %s rc=0 value=%llu size=%zu\n", name,
		    (unsigned long long)v, len);
	} else {
		uint32_t v32 = 0;
		size_t len32 = sizeof(v32);

		if (sysctlbyname(name, &v32, &len32, NULL, 0) == 0) {
			printf("B3 sysctl %s rc=0 value=%u size=%zu\n", name, v32, len32);
		} else {
			printf("B3 sysctl %s rc=-1 errno=%d\n", name, errno);
		}
	}
}

int
main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : "/tmp";
	char src[512], dst[512], linkdst[512];
	char buf[1024];
	struct stat st;
	int fd, rc;

	printf("B3-BEGIN\n");
	sysctl_str("kern.ostype");
	sysctl_str("kern.osrelease");
	sysctl_str("kern.osversion");
	sysctl_str("kern.osproductversion");
	sysctl_num("hw.optional.arm64");
	sysctl_num("hw.pagesize");
	sysctl_num("hw.pagesize32");
	sysctl_str("hw.machine");

	snprintf(src, sizeof(src), "%s/b3src.txt", dir);
	snprintf(dst, sizeof(dst), "%s/b3clone.txt", dir);
	snprintf(linkdst, sizeof(linkdst), "%s/b3link.txt", dir);
	unlink(dst);
	unlink(linkdst);
	fd = open(src, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		printf("B3 create rc=-1 errno=%d\n", errno);
		return 1;
	}
	write(fd, "hello-b3\n", 9);
	close(fd);

	errno = 0;
	rc = clonefile(src, dst, 0);
	printf("B3 clonefile rc=%d errno=%d\n", rc, errno);
	if (rc == 0) {
		fd = open(dst, O_RDONLY);
		memset(buf, 0, sizeof(buf));
		rc = (int)read(fd, buf, sizeof(buf) - 1);
		close(fd);
		printf("B3 clonefile-content len=%d match=%d\n", rc,
		    strcmp(buf, "hello-b3\n") == 0 ? 1 : 0);
	}

	errno = 0;
	rc = link(src, linkdst);
	printf("B3 hardlink rc=%d errno=%d\n", rc, errno);

	{
		struct attrlist al;
		uid_t ids[2];

		ids[0] = getuid();
		ids[1] = getgid();
		memset(&al, 0, sizeof(al));
		al.bitmapcount = ATTR_BIT_MAP_COUNT;
		al.commonattr = ATTR_CMN_OWNERID | ATTR_CMN_GRPID;
		errno = 0;
		rc = setattrlist(src, &al, ids, sizeof(ids), FSOPT_NOFOLLOW);
		printf("B3 setattrlist-owner rc=%d errno=%d\n", rc, errno);
		if (stat(src, &st) == 0) {
			printf("B3 owner-after-setattrlist uid=%d gid=%d\n", (int)st.st_uid, (int)st.st_gid);
		}
	}

	{
		struct attrlist al;

		memset(&al, 0, sizeof(al));
		al.bitmapcount = ATTR_BIT_MAP_COUNT;
		al.commonattr = ATTR_CMN_NAME | ATTR_CMN_OBJTYPE | ATTR_CMN_ACCESSMASK;
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = getattrlist(src, &al, buf, sizeof(buf), FSOPT_NOFOLLOW);
		printf("B3 getattrlist rc=%d errno=%d\n", rc, errno);
	}

	{
		struct attrlist al;
		int dfd = open(dir, O_RDONLY);

		memset(&al, 0, sizeof(al));
		al.bitmapcount = ATTR_BIT_MAP_COUNT;
		al.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_NAME | ATTR_CMN_OBJTYPE;
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = dfd >= 0 ? getattrlistbulk(dfd, &al, buf, sizeof(buf), 0) : -1;
		printf("B3 getattrlistbulk rc=%d errno=%d\n", rc, errno);
		if (dfd >= 0) {
			close(dfd);
		}
	}

	fd = open(src, O_RDONLY);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = fcntl(fd, F_GETPATH, buf);
	printf("B3 F_GETPATH rc=%d errno=%d basename=%s\n", rc, errno,
	    rc == 0 ? strrchr(buf, '/') + 1 : "-");
	if (fd >= 0) {
		close(fd);
	}

	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = proc_pidpath(getpid(), buf, sizeof(buf));
	printf("B3 proc_pidpath rc=%d errno=%d basename=%s\n", rc, errno,
	    rc > 0 ? strrchr(buf, '/') + 1 : "-");

	{
		char dst2[512];
		int dfd;

		snprintf(dst2, sizeof(dst2), "%s/b3copyfile.txt", dir);
		unlink(dst2);
		errno = 0;
		rc = copyfile(src, dst2, NULL, COPYFILE_ALL | COPYFILE_CLONE);
		printf("B3 copyfile-clone rc=%d errno=%d\n", rc, errno);
		if (rc == 0) {
			fd = open(dst2, O_RDONLY);
			memset(buf, 0, sizeof(buf));
			if (fd >= 0) {
				rc = (int)read(fd, buf, sizeof(buf) - 1);
				close(fd);
			}
			printf("B3 copyfile-content len=%d match=%d\n", rc,
			    strcmp(buf, "hello-b3\n") == 0 ? 1 : 0);
		}

		dfd = open(src, O_RDONLY);
		unlink(dst2);
		errno = 0;
		rc = dfd >= 0 ? fclonefileat(dfd, AT_FDCWD, dst2, 0) : -1;
		printf("B3 fclonefileat rc=%d errno=%d\n", rc, errno);
		if (dfd >= 0) {
			close(dfd);
		}
	}

	{
		posix_spawnattr_t attr;
		posix_spawn_file_actions_t fa;
		pid_t pid = 0;
		char *argv2[] = { (char *)"/bin/sh", (char *)"-c", (char *)"exit 7", NULL };
		extern char **environ;
		int rc2 = -1;

		errno = 0;
		if (posix_spawnattr_init(&attr) == 0) {
			sigset_t empty_sigset;
			short flags = POSIX_SPAWN_CLOEXEC_DEFAULT | POSIX_SPAWN_SETSIGDEF;

			sigemptyset(&empty_sigset);
			(void)posix_spawnattr_setsigdefault(&attr, &empty_sigset);
			(void)posix_spawnattr_setflags(&attr, flags);
			(void)posix_spawn_file_actions_init(&fa);
			rc2 = posix_spawn(&pid, "/bin/sh", &fa, &attr, argv2, environ);
			(void)posix_spawn_file_actions_destroy(&fa);
			(void)posix_spawnattr_destroy(&attr);
		}
		printf("B3 posix_spawn-attrs rc=%d errno=%d", rc2, errno);
		if (rc2 == 0) {
			int status = 0;

			if (waitpid(pid, &status, 0) == pid) {
				printf(" exit=%d", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
			}
		}
		printf("\n");
	}

	printf("B3-END\n");
	return 0;
}
