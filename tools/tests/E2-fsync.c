/* E2: the guest sysroot has no sync(1), so the log-copy job stages this tiny
 * helper to flush dirty FAT buffers before the host reads the data disk.
 * sync(2) is Apple Libsystem (SDK: unistd.h). */
#include <unistd.h>

int
main(void)
{
	sync();
	return 0;
}
