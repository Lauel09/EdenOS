/*
 * w2-evdev-qmp - capture real PS/2 events delivered through /dev/input/eventN.
 *
 * Opens both nodes non-blocking, announces W2QMP-READY, then drains events for
 * a fixed window and prints each as "W2QMP EV <dev> <type> <code> <value>".
 * The host gate drives QEMU's HMP send-key/mouse_move/mouse_button after it
 * sees W2QMP-READY in the serial log, then checks for the expected records.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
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

#define CAPTURE_MS 20000

int main(void)
{
	struct pollfd pfd[2];
	struct test_event ev;
	struct timeval start, now;
	int fd[2], captured = 0;

	fd[0] = open("/dev/input/event0", O_RDONLY | O_NONBLOCK);
	fd[1] = open("/dev/input/event1", O_RDONLY | O_NONBLOCK);
	if (fd[0] < 0 || fd[1] < 0) {
		printf("W2QMP FAIL open: %s %s\n", strerror(errno),
		    fd[0] < 0 ? "event0" : "event1");
		return 1;
	}
	printf("W2QMP-READY\n");
	fflush(stdout);
	gettimeofday(&start, NULL);

	for (;;) {
		/* Wall-clock deadline: poll() can return immediately when a node
		 * is perpetually readable, so decrementing a counter per call
		 * would exhaust the capture window in milliseconds. */
		gettimeofday(&now, NULL);
		long elapsed = (now.tv_sec - start.tv_sec) * 1000 +
		    (now.tv_usec - start.tv_usec) / 1000;
		if (elapsed >= CAPTURE_MS)
			break;
		/* Read-driven capture: every read() enters evdev_read(), which
		 * calls ps2_poll() to drain the i8042.  poll()/kqueue registers
		 * a readiness filter only once and never re-runs ps2_poll when
		 * a scancode arrives (no IRQ), so a poll-based capture would
		 * deadlock with an empty queue. */
		(void)pfd;
		for (int i = 0; i < 2; i++) {
			for (;;) {
				ssize_t n = read(fd[i], &ev, sizeof(ev));
				if (n == (ssize_t)sizeof(ev)) {
					printf("W2QMP EV %d %u %u %d\n", i,
					    ev.type, ev.code, ev.value);
					fflush(stdout);
					captured++;
				} else {
					break;
				}
			}
		}
		usleep(500);
	}
	printf("W2QMP CAPTURED %d\n", captured);
	printf("W2QMP-DONE\n");
	fflush(stdout);
	close(fd[0]);
	close(fd[1]);
	return 0;
}
