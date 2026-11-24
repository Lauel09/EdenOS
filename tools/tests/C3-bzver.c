/* C3: guest probe for the real BZ2_bzlibVersion() string. */
#include <stdio.h>
#include <bzlib.h>

int
main(void)
{
	printf("%s\n", BZ2_bzlibVersion());
	return 0;
}
