#include <stdio.h>

extern const char *hello_lib(void);

int
main(void)
{
	printf("B5-HELLO-OK %s\n", hello_lib());
	return 0;
}
