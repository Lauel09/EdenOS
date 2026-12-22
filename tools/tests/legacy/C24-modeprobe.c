// SPDX-License-Identifier: MPL-2.0
#include <sys/stat.h>
#include <sys/xattr.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int mode_stat(const char *path)
{
	struct stat st;
	if (stat(path, &st) != 0) {
		printf("ERR %d\n", errno);
		return 1;
	}
	printf("0%o\n", (unsigned)st.st_mode);
	return 0;
}

static int mode_chmod(const char *path, const char *oct)
{
	if (chmod(path, (mode_t)strtol(oct, NULL, 8)) != 0)
		return 1;
	return 0;
}

static int mode_mkdir(const char *path, const char *oct)
{
	if (mkdir(path, (mode_t)strtol(oct, NULL, 8)) != 0)
		return 1;
	return 0;
}

static int mode_touch(const char *path)
{
	int fd = open(path, O_CREAT | O_WRONLY, 0644);
	if (fd < 0)
		return 1;
	close(fd);
	return 0;
}

static int mode_setxattr(const char *path, const char *name, const char *val)
{
	if (setxattr(path, name, val, strlen(val), 0, 0) != 0)
		return 1;
	return 0;
}

static int mode_getxattr(const char *path, const char *name)
{
	char buf[256];
	ssize_t n = getxattr(path, name, buf, sizeof(buf) - 1, 0, 0);
	if (n < 0) {
		printf("MISSING %d\n", errno);
		return 1;
	}
	buf[n] = '\0';
	printf("%s\n", buf);
	return 0;
}

int
main(int argc, char **argv)
{
	if (argc >= 3 && strcmp(argv[1], "stat") == 0)
		return mode_stat(argv[2]);
	if (argc >= 4 && strcmp(argv[1], "chmod") == 0)
		return mode_chmod(argv[3], argv[2]);
	if (argc >= 4 && strcmp(argv[1], "mkdir") == 0)
		return mode_mkdir(argv[3], argv[2]);
	if (argc >= 3 && strcmp(argv[1], "touch") == 0)
		return mode_touch(argv[2]);
	if (argc >= 5 && strcmp(argv[1], "setxattr") == 0)
		return mode_setxattr(argv[2], argv[3], argv[4]);
	if (argc >= 4 && strcmp(argv[1], "getxattr") == 0)
		return mode_getxattr(argv[2], argv[3]);
	fprintf(stderr, "usage: modeprobe stat|chmod <oct> <path>|mkdir <oct> <path>|touch|setxattr|getxattr\n");
	return 2;
}
