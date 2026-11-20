/*
 * w2-libinputprobe - diagnose the libinput/evdev handoff in the guest.
 * Uses the same udev/libinput setup as WSInput and logs device-add and
 * pointer/key events to stdout (console).
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <libudev.h>
#include <libinput.h>

static int open_restricted(const char *path, int flags, void *data)
{
	int fd = open(path, flags);
	printf("W2LI open %s -> %d (%s)\n", path, fd, strerror(errno));
	fflush(stdout);
	return fd < 0 ? -errno : fd;
}

static void close_restricted(int fd, void *data)
{
	close(fd);
}

static const struct libinput_interface iface = {
	.open_restricted = open_restricted,
	.close_restricted = close_restricted,
};

int main(void)
{
	struct udev *udev = udev_new();
	struct libinput *li = libinput_udev_create_context(&iface, NULL, udev);
	int fd, rc;
	struct pollfd pfd;

	printf("W2LI udev=%p li=%p\n", (void *)udev, (void *)li);
	fflush(stdout);
	if (!li)
		return 1;
	rc = libinput_udev_assign_seat(li, "seat0");
	printf("W2LI assign_seat rc=%d fd=%d\n", rc, libinput_get_fd(li));
	fflush(stdout);
	fd = libinput_get_fd(li);
	pfd.fd = fd;
	pfd.events = POLLIN;

	for (int i = 0; i < 200; i++) {
		struct libinput_event *ev;
		libinput_dispatch(li);
		while ((ev = libinput_get_event(li)) != NULL) {
			enum libinput_event_type t = libinput_event_get_type(ev);
			printf("W2LI event type=%d\n", t);
			if (t == LIBINPUT_EVENT_POINTER_MOTION) {
				struct libinput_event_pointer *p =
				    libinput_event_get_pointer_event(ev);
				printf("W2LI MOTION dx=%.2f dy=%.2f\n",
				    libinput_event_pointer_get_dx_unaccelerated(p),
				    libinput_event_pointer_get_dy_unaccelerated(p));
			}
			fflush(stdout);
			libinput_event_destroy(ev);
		}
		poll(&pfd, 1, 100);
	}
	printf("W2LI-DONE\n");
	fflush(stdout);
	return 0;
}
