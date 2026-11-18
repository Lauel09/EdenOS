/* reboot / halt / poweroff: sync, then reboot(2). argv[0] selects the mode. */
#include <sys/types.h>
#include <sys/reboot.h>
#include <err.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void
usage(void)
{
	fprintf(stderr, "usage: reboot|halt|poweroff [-nq]\n");
	exit(1);
}

int
main(int argc, char *argv[])
{
	const char *p = strrchr(argv[0], '/');
	int ch, howto = 0, nosync = 0, quick = 0;

	p = p ? p + 1 : argv[0];
	if (strcmp(p, "halt") == 0 || strcmp(p, "poweroff") == 0)
		howto = RB_HALT;
	while ((ch = getopt(argc, argv, "dlnpq")) != -1) {
		switch (ch) {
		case 'd': case 'l': break;
		case 'n': nosync = 1; break;
		case 'p': howto |= RB_HALT; break;
		case 'q': quick = 1; break;
		default: usage();
		}
	}
	if (geteuid() != 0)
		errx(1, "Operation not permitted. Superuser only.");
	if (!nosync)
		sync();
	if (nosync)
		howto |= RB_NOSYNC;
	if (quick)
		howto |= RB_QUICK;
	fprintf(stderr, "[shell] NOTE: %s: reboot(%#x)\n", p, howto);
	if (reboot(howto) == -1)
		err(1, "reboot");
	for (;;)
		pause();
}
