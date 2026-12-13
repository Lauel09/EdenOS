// SPDX-License-Identifier: MPL-2.0
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int
main(int argc, char **argv)
{
	if (argc > 1 && strcmp(argv[1], "--") == 0) {
		argv++;
		argc--;
	}
	if (argc != 2) {
		fprintf(stderr,
		    "usage: rm [-f | -i] [-dIPRrvWx] file ...\n"
		    "       unlink [--] file\n");
		return (64);
	}
	if (unlink(argv[1]) != 0) {
		fprintf(stderr, "unlink: %s: %s\n", argv[1], strerror(errno));
		return (1);
	}
	return (0);
}
