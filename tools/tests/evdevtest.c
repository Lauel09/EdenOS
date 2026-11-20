/*
 * evdevtest — exercise the /dev/input/eventN event queue without a guest
 * compositor.  Writes a KEY + SYN_REPORT pair through the kernel's test-only
 * write hook, reads it back with poll(), and checks the 24-byte ABI layout.
 * Output: "EVDEVTEST OK <n> events" or "EVDEVTEST FAIL <what>".
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/fbio.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <unistd.h>

struct test_event {
	struct timeval time;
	uint16_t type;
	uint16_t code;
	int32_t value;
};

int main(void)
{
	struct test_event out[2], in[4];
	struct pollfd pfd;
	int fd = open("/dev/input/event0", O_RDWR | O_NONBLOCK);
	ssize_t n;

	if (fd < 0) {
		printf("EVDEVTEST FAIL open: %s\n", strerror(errno));
		return 1;
	}
	memset(out, 0, sizeof(out));
	out[0].type = 1; out[0].code = 0x1e; out[0].value = 1;  /* KEY_A down */
	out[1].type = 0; out[1].code = 0;    out[1].value = 0;  /* SYN_REPORT */
	if (write(fd, out, sizeof(out)) != (ssize_t)sizeof(out)) {
		printf("EVDEVTEST FAIL write: %s\n", strerror(errno));
		return 1;
	}
	pfd.fd = fd;
	pfd.events = POLLIN;
	if (poll(&pfd, 1, 1000) <= 0) {
		printf("EVDEVTEST FAIL poll (queue never became readable)\n");
		return 1;
	}
	n = read(fd, in, sizeof(in));
	if (n <= 0 || n % (ssize_t)sizeof(struct test_event) != 0) {
		printf("EVDEVTEST FAIL read: %zd (%s)\n", n, strerror(errno));
		return 1;
	}
	if (n < (ssize_t)(2 * sizeof(struct test_event)) ||
	    in[0].type != 1 || in[0].code != 0x1e || in[0].value != 1 ||
	    in[1].type != 0) {
		printf("EVDEVTEST FAIL contents (%zd bytes)\n", n);
		return 1;
	}
	printf("EVDEVTEST OK %zd events\n", n / sizeof(struct test_event));
	printf("EVDEVTEST-PASS\n");
	close(fd);
	return 0;
}
