#ifndef _SYS_TIMERFD_H_
#define _SYS_TIMERFD_H_

#include <sys/types.h>
#include <time.h>

/* Minimal Linux timerfd API for libinput's event loop.  ravynOS does not
 * implement timerfds yet; the shim in libepoll returns ENOSYS. */
#define TFD_CLOEXEC	0x001
#define TFD_NONBLOCK	0x002
#define TFD_TIMER_ABSTIME 0x001

struct itimerspec {
	struct timespec it_interval;
	struct timespec it_value;
};

int timerfd_create(int clockid, int flags);
int timerfd_settime(int fd, int flags, const struct itimerspec *new_value,
    struct itimerspec *old_value);
int timerfd_gettime(int fd, struct itimerspec *curr_value);

#endif /* _SYS_TIMERFD_H_ */
