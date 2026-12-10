/*
 * dmesg - print the kernel message buffer.
 *
 * Uses proc_kmsgbuf(), the public libproc wrapper around
 * PROC_INFO_CALL_KERNMSGBUF (Kernel/xnu/bsd/kern/proc_info.c), the same
 * interface Apple's system_cmds dmesg uses.  Keeping the tool in userland
 * means boot and crash output can be read even when syslogd is not running.
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libproc.h>

#define DMESG_BUFSIZE (1 << 20)

int
main(void)
{
	char *buf;
	int len;

	buf = malloc(DMESG_BUFSIZE);
	if (buf == NULL) {
		fprintf(stderr, "dmesg: %s\n", strerror(errno));
		return 1;
	}

	len = proc_kmsgbuf(buf, DMESG_BUFSIZE);
	if (len <= 0) {
		fprintf(stderr, "dmesg: cannot read kernel message buffer\n");
		free(buf);
		return 1;
	}

	(void)fwrite(buf, 1, (size_t)len, stdout);
	if (buf[len - 1] != '\n') {
		(void)putchar('\n');
	}

	free(buf);
	return 0;
}
