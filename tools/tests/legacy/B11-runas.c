#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int
main(int argc, char **argv)
{
	if (argc < 4) {
		fprintf(stderr, "usage: %s uid gid command [args...]\n", argv[0]);
		return 2;
	}
	if (setgid((gid_t)strtol(argv[2], NULL, 10)) != 0) {
		perror("B11-runas: setgid");
		return 1;
	}
	if (setuid((uid_t)strtol(argv[1], NULL, 10)) != 0) {
		perror("B11-runas: setuid");
		return 1;
	}
	execvp(argv[3], &argv[3]);
	perror("B11-runas: exec");
	return 1;
}
