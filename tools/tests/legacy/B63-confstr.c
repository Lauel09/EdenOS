// SPDX-License-Identifier: MPL-2.0
// B63: print confstr(_CS_DARWIN_USER_TEMP_DIR), the per-uid temp dir.
#include <unistd.h>
#include <stdio.h>

int
main(void)
{
	char buf[4096];
	size_t n = confstr(_CS_DARWIN_USER_TEMP_DIR, buf, sizeof(buf));

	if (n == 0) {
		perror("confstr");
		return 1;
	}
	printf("%s\n", buf);
	return 0;
}
