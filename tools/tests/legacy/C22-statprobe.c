#include <sys/stat.h>
#include <sys/syscall.h>
#include <stdio.h>
#include <unistd.h>

int
main(int argc, char **argv)
{
	struct stat st;
	long mode;

	if (argc != 2)
		return (2);
	if (syscall(SYS_stat64, argv[1], &st) != 0)
		return (1);
	mode = (long)st.st_mode;
	printf("0%lo\n", mode);
	return (0);
}
