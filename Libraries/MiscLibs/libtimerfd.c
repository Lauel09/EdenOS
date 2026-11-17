/*
 * libtimerfd.c: minimal timerfd shim for ravynOS.
 *
 * libinput's event loop uses timerfd_create/timerfd_settime to drive its
 * timers.  Until the kernel provides timerfds, these stubs fail cleanly so
 * the input stack still builds and links without pretending to work.
 */
#include <errno.h>
#include <sys/timerfd.h>

int
timerfd_create(int __unused clockid, int __unused flags)
{
	errno = ENOSYS;
	return -1;
}

int
timerfd_settime(int __unused fd, int __unused flags,
    const struct itimerspec * __unused new_value,
    struct itimerspec * __unused old_value)
{
	errno = ENOSYS;
	return -1;
}

int
timerfd_gettime(int __unused fd, struct itimerspec * __unused curr_value)
{
	errno = ENOSYS;
	return -1;
}
