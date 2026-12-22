// SPDX-License-Identifier: MPL-2.0
// B44 nice - minimal nice(1) for the guest (Homebrew execs `nice` before
// running a formula's build). EdenOS has no nice(1) source in this tree.
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

int
main(int argc, char **argv)
{
	int inc = 10, i = 1;

	if (i < argc && strcmp(argv[i], "-n") == 0 && i + 1 < argc) {
		inc = atoi(argv[i + 1]);
		i += 2;
	} else if (i < argc && argv[i][0] == '-' &&
	    argv[i][1] >= '0' && argv[i][1] <= '9') {
		inc = atoi(argv[i] + 1);
		i++;
	} else if (i < argc && strcmp(argv[i], "--") == 0) {
		i++;
	}
	if (i >= argc) {
		fprintf(stderr, "usage: nice [-n increment] command [args ...]\n");
		return 2;
	}
	errno = 0;
	int prio = getpriority(PRIO_PROCESS, 0);
	if (setpriority(PRIO_PROCESS, 0, prio + inc) == -1) {
		perror("nice");
		return 1;
	}
	execvp(argv[i], &argv[i]);
	perror(argv[i]);
	return 127;
}
