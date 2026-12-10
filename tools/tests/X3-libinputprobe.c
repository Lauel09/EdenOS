/*
 * X3-libinputprobe - diagnose libinput/udev device discovery in the guest.
 *
 * Uses the same udev/libinput setup as WSInput, but installs a debug log
 * handler so libinput's own device-rejection reasons are visible on the
 * console.  Prints X3LI-READY once assign_seat has returned and X3LI-DONE at
 * the end.  X3-owned diagnostic; not a product gate.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <libudev.h>
#include <libinput.h>

static void log_handler(struct libinput *li, enum libinput_log_priority pri,
                        const char *fmt, va_list args)
{
	printf("X3LI LOG p=%d: ", (int)pri);
	vprintf(fmt, args);
	fflush(stdout);
}

static int open_restricted(const char *path, int flags, void *data)
{
	int fd = open(path, flags);
	printf("X3LI open %s -> %d errno=%d (%s)\n", path, fd, errno,
	       strerror(errno));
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

static void log_device(struct libinput_device *dev)
{
	printf("X3LI DEVICE name='%s' kbd=%d ptr=%d touch=%d\n",
	       libinput_device_get_name(dev),
	       libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_KEYBOARD),
	       libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_POINTER),
	       libinput_device_has_capability(dev, LIBINPUT_DEVICE_CAP_TOUCH));
	fflush(stdout);
}

int main(void)
{
	struct udev *udev = udev_new();
	struct libinput *li = libinput_udev_create_context(&iface, NULL, udev);
	struct pollfd pfd;
	int rc, ndev = 0, nevent = 0;

	printf("X3LI-BEGIN udev=%p li=%p\n", (void *)udev, (void *)li);
	fflush(stdout);
	if (!li)
		return 1;
	libinput_log_set_handler(li, log_handler);
	libinput_log_set_priority(li, LIBINPUT_LOG_PRIORITY_DEBUG);
	rc = libinput_udev_assign_seat(li, "seat0");
	printf("X3LI assign_seat rc=%d fd=%d\n", rc, libinput_get_fd(li));
	fflush(stdout);
	printf("X3LI-READY\n");
	fflush(stdout);

	pfd.fd = libinput_get_fd(li);
	pfd.events = POLLIN;
	for (int i = 0; i < 300; i++) {
		struct libinput_event *ev;
		libinput_dispatch(li);
		while ((ev = libinput_get_event(li)) != NULL) {
			enum libinput_event_type t = libinput_event_get_type(ev);
			struct libinput_device *d = libinput_event_get_device(ev);
			printf("X3LI event type=%d dev=%p name=%s\n", (int)t,
			       (void *)d, d ? libinput_device_get_name(d) : "-");
			if (t == LIBINPUT_EVENT_DEVICE_ADDED) {
				ndev++;
				log_device(d);
			}
			if (t == LIBINPUT_EVENT_POINTER_MOTION) {
				struct libinput_event_pointer *p =
					libinput_event_get_pointer_event(ev);
				printf("X3LI MOTION dx=%.2f dy=%.2f\n",
				       libinput_event_pointer_get_dx_unaccelerated(p),
				       libinput_event_pointer_get_dy_unaccelerated(p));
			}
			nevent++;
			fflush(stdout);
			libinput_event_destroy(ev);
		}
		poll(&pfd, 1, 100);
	}
	printf("X3LI-DONE devices=%d events=%d\n", ndev, nevent);
	fflush(stdout);
	return 0;
}
