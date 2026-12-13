// SPDX-License-Identifier: MPL-2.0
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int
main(int argc, char **argv)
{
	if (argc != 3) {
		fprintf(stderr, "usage: link source_file target_file\n");
		return (1);
	}
	if (link(argv[1], argv[2]) != 0) {
		fprintf(stderr, "link: %s: %s\n", argv[1], strerror(errno));
		return (1);
	}
	return (0);
}
