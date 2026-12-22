#include <stdio.h>
#include <unistd.h>

int
main(int argc, char **argv)
{
	const char *m = argc > 1 ? argv[1] : "";

	printf("PRINTF-LINE\n");
	if (m[0] == 'f')
		fflush(stdout);
	if (m[0] == 'w')
		write(1, "WRITE-LINE\n", 11);
	return 0;
}
