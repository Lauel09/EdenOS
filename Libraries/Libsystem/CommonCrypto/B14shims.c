// SPDX-License-Identifier: MPL-2.0
#include <sys/types.h>
#include <sys/stat.h>

int fstat(int fd, struct stat *sb);
int fstat_inode64(int fd, struct stat *sb) __asm__("_fstat$INODE64");
int
fstat_inode64(int fd, struct stat *sb)
{
	return fstat(fd, sb);
}

int responsibility_get_responsible_for_pid(pid_t pid, pid_t *resp);
int
responsibility_get_responsible_for_pid(pid_t pid, pid_t *resp)
{
	(void)pid;
	(void)resp;
	return -1;
}
