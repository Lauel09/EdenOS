/* C3: guest probe for the real lzma_version_string(). */
#include <stdio.h>
#include <lzma.h>

int
main(void)
{
	printf("%s\n", lzma_version_string());
	return 0;
}
