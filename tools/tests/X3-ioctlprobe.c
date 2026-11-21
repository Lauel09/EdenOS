/* X3: print the result of every evdev ioctl libevdev issues, then try
 * libevdev_new_from_fd().  Diagnostic only; not committed. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/input.h>
#include <libevdev.h>

#define TRY(label, call) do { \
    errno = 0; int _rc = (call); \
    printf("X3IO %-22s rc=%d errno=%d (%s)\n", (label), _rc, errno, strerror(errno)); \
    fflush(stdout); \
} while (0)

int main(void)
{
    struct libevdev *dev = NULL;
    unsigned char bits[512];
    char buf[256];
    struct input_id id;
    int version = -1, fd;
    int rc;

    fd = open("/dev/input/event0", O_RDWR | O_NONBLOCK | O_CLOEXEC);
    printf("X3IO open event0 -> %d errno=%d\n", fd, errno);
    fflush(stdout);
    if (fd < 0)
        return 1;

    memset(bits, 0, sizeof(bits));
    TRY("EVIOCGBIT(0,512)", ioctl(fd, EVIOCGBIT(0, sizeof(bits)), bits));
    memset(buf, 0, sizeof(buf));
    TRY("EVIOCGNAME(255)", ioctl(fd, EVIOCGNAME(sizeof(buf)-1), buf));
    memset(buf, 0, sizeof(buf));
    TRY("EVIOCGPHYS(255)", ioctl(fd, EVIOCGPHYS(sizeof(buf)-1), buf));
    memset(buf, 0, sizeof(buf));
    TRY("EVIOCGUNIQ(255)", ioctl(fd, EVIOCGUNIQ(sizeof(buf)-1), buf));
    memset(&id, 0, sizeof(id));
    TRY("EVIOCGID", ioctl(fd, EVIOCGID, &id));
    TRY("EVIOCGVERSION", ioctl(fd, EVIOCGVERSION, &version));
    printf("X3IO version=0x%08x id.bus=0x%04x vend=0x%04x prod=0x%04x\n",
           version, id.bustype, id.vendor, id.product);
    fflush(stdout);
    memset(bits, 0, sizeof(bits));
    TRY("EVIOCGPROP", ioctl(fd, EVIOCGPROP(sizeof(bits)), bits));
    TRY("EVIOCGBIT(EV_REL)", ioctl(fd, EVIOCGBIT(EV_REL, sizeof(bits)), bits));
    TRY("EVIOCGBIT(EV_KEY)", ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits));

    errno = 0;
    rc = libevdev_new_from_fd(fd, &dev);
    printf("X3IO libevdev_new_from_fd rc=%d errno=%d (%s) dev=%p\n",
           rc, errno, strerror(errno), (void *)dev);
    if (dev) {
        printf("X3IO name='%s' keys=%d rels=%d\n",
               libevdev_get_name(dev),
               libevdev_has_event_type(dev, EV_KEY),
               libevdev_has_event_type(dev, EV_REL));
        libevdev_free(dev);
    }
    fflush(stdout);
    close(fd);
    return 0;
}
