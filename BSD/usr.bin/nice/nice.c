/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * nice - run a utility with an adjusted scheduling priority.
 *
 * Host probe (macOS 26): default increment 10; -n increment; legacy
 * -increment; usage and exit 1 without a utility; invalid increment exits 1;
 * a failed setpriority warns but still runs the utility; exec failure
 * exits 127.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/resource.h>

static void
usage(void)
{
	fprintf(stderr, "usage: nice [-n increment] utility [argument ...]\n");
	exit(1);
}

int
main(int argc, char *argv[])
{
	int incr = 10;
	int ch;
	char *end;
	long val;

	/* Legacy forms: nice -N utility, nice --N utility */
	if (argc > 1 && argv[1][0] == '-' && argv[1][1] != '\0' &&
	    strspn(argv[1] + 1, "0123456789") == strlen(argv[1] + 1)) {
		incr = atoi(argv[1] + 1);
		argc--;
		argv++;
	} else if (argc > 1 && argv[1][0] == '-' && argv[1][1] == '-' &&
	    argv[1][2] != '\0' &&
	    strspn(argv[1] + 2, "0123456789") == strlen(argv[1] + 2)) {
		incr = -atoi(argv[1] + 2);
		argc--;
		argv++;
	}

	while ((ch = getopt(argc, argv, "n:")) != -1) {
		switch (ch) {
		case 'n':
			errno = 0;
			val = strtol(optarg, &end, 10);
			if (errno != 0 || *end != '\0') {
				fprintf(stderr, "nice: %s: invalid nice value\n",
				    optarg);
				exit(1);
			}
			incr = (int)val;
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;
	/* Legacy form: nice -5 utility */
	if (argc > 0 && argv[0][0] == '-' && argv[0][1] >= '0' &&
	    argv[0][1] <= '9') {
		errno = 0;
		val = strtol(argv[0] + 1, &end, 10);
		if (errno == 0 && *end == '\0') {
			incr = (int)val;
			argc--;
			argv++;
		}
	}
	if (argc == 0)
		usage();

	errno = 0;
	val = getpriority(PRIO_PROCESS, 0);
	if (val == -1 && errno != 0) {
		perror("nice: getpriority");
	} else if (setpriority(PRIO_PROCESS, 0, (int)val + incr) == -1) {
		perror("nice: setpriority");
	}

	execvp(argv[0], argv);
	fprintf(stderr, "nice: %s: %s\n", argv[0], strerror(errno));
	return (127);
}
