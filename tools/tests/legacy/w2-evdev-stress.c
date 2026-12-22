/*
 * w2-evdev-stress - queue robustness for /dev/input/eventN.
 *
 * Fills the 128-slot ring well past capacity through the kernel test write
 * hook and checks that SYN_DROPPED (EV_SYN/SYN_DROPPED) is delivered, then
 * verifies close/reopen and two concurrent readers work without error.
 * This is the Linux evdev overflow contract (drivers/input/evdev.c).
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/fbio.h>
#include <sys/time.h>
#include <unistd.h>

struct test_event {
	struct timeval time;
	uint16_t type;
	uint16_t code;
	int32_t value;
};

#define STRESS_N 10000

static int fail;
static void check(int ok, const char *what)
{
	printf("W2STRESS %s %s\n", ok ? "OK" : "FAIL", what);
	if (!ok)
		fail = 1;
}

int main(void)
{
	struct test_event ev, *buf;
	int fd, fd2, saw_dropped = 0, nread;
	ssize_t n;

	buf = calloc(STRESS_N, sizeof(*buf));
	if (!buf) { printf("W2STRESS FAIL calloc\n"); return 1; }
	for (int i = 0; i < STRESS_N; i++) {
		buf[i].type = (i & 1) ? 0 : 1;   /* SYN / KEY */
		buf[i].code = (i & 1) ? 0 : 0x1e;/* SYN_REPORT / KEY_A */
		buf[i].value = (i & 1) ? 0 : 1;
	}

	fd = open("/dev/input/event0", O_RDWR | O_NONBLOCK);
	check(fd >= 0, "open");
	if (fd < 0) return 1;

	n = write(fd, buf, STRESS_N * sizeof(*buf));
	check(n == (ssize_t)(STRESS_N * sizeof(*buf)), "bulk write");

	nread = 0;
	while (read(fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
		nread++;
		if (ev.type == 0 && ev.code == 3)
			saw_dropped = 1;
	}
	check(saw_dropped, "SYN_DROPPED delivered on overflow");
	check(nread > 0 && nread <= 4096, "drain bounded");
	free(buf);

	/* close/reopen: queue state must not leak across opens. */
	close(fd);
	fd = open("/dev/input/event0", O_RDWR | O_NONBLOCK);
	check(fd >= 0, "reopen after close");
	if (fd >= 0) {
		memset(&ev, 0, sizeof(ev));
		ev.type = 1; ev.code = 0x1e; ev.value = 1;
		check(write(fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev), "write after reopen");
		check(read(fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev), "read after reopen");
	}

	/* two concurrent readers on the same node must both work. */
	fd2 = open("/dev/input/event0", O_RDWR | O_NONBLOCK);
	check(fd2 >= 0, "second reader open");
	if (fd2 >= 0) {
		memset(&ev, 0, sizeof(ev));
		ev.type = 1; ev.code = 0x1e; ev.value = 0;
		check(write(fd2, &ev, sizeof(ev)) == (ssize_t)sizeof(ev), "second reader write");
		check(read(fd2, &ev, sizeof(ev)) == (ssize_t)sizeof(ev), "second reader read");
		close(fd2);
	}
	close(fd);

	printf(fail ? "W2STRESS-FAIL\n" : "W2STRESS-PASS\n");
	return fail;
}
