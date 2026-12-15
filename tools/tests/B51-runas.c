// SPDX-License-Identifier: MPL-2.0
// B51 setuid-drop helper: run a command as uid/gid.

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
		perror("B51-runas: setgid");
		return 1;
	}
	if (setuid((uid_t)strtol(argv[1], NULL, 10)) != 0) {
		perror("B51-runas: setuid");
		return 1;
	}
	execvp(argv[3], &argv[3]);
	perror("B51-runas: exec");
	return 1;
}
