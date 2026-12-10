/* shutdown [-h|-p|-r] [-k] time [message]: minimal; time is now or +minutes. */
#include <sys/types.h>
#include <err.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void
usage(void)
{
	fprintf(stderr, "usage: shutdown [-h|-p|-r] [-k] [-n] now|+minutes [message ...]\n");
	exit(1);
}

int
main(int argc, char *argv[])
{
	const char *prog = "/sbin/reboot";
	int ch, kidding = 0, nosync = 0, mins = 0;

	while ((ch = getopt(argc, argv, "hknpr")) != -1) {
		switch (ch) {
		case 'h': case 'p': prog = "/sbin/halt"; break;
		case 'r': prog = "/sbin/reboot"; break;
		case 'k': kidding = 1; break;
		case 'n': nosync = 1; break;
		default: usage();
		}
	}
	argc -= optind; argv += optind;
	if (argc < 1)
		usage();
	if (strcmp(argv[0], "now") == 0)
		mins = 0;
	else if (argv[0][0] == '+')
		mins = atoi(argv[0] + 1);
	else
		errx(1, "only 'now' and '+minutes' are supported");
	if (geteuid() != 0)
		errx(1, "NOT super-user");
	fprintf(stderr, "[shell] NOTE: shutdown: %s in %d minute(s)\n", prog, mins);
	if (mins > 0)
		sleep(mins * 60);
	if (kidding)
		return 0;
	if (nosync)
		execl(prog, prog, "-n", (char *)NULL);
	else
		execl(prog, prog, (char *)NULL);
	err(1, "%s", prog);
}
