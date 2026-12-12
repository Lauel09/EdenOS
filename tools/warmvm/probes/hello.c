#include <stdio.h>

int warmtest_value(void);

int
main(int argc, char **argv)
{
	int v = warmtest_value();
	printf("HELLO-OK argc=%d warmtest=%d", argc, v);
	for (int i = 1; i < argc; i++)
		printf(" %s", argv[i]);
	printf("\n");
	return v == 42 ? 0 : 3;
}
