// SPDX-License-Identifier: MPL-2.0
#include <unistd.h>

int
main(int argc __attribute__((unused)), char **argv __attribute__((unused)))
{
	sync();
	return (0);
}
