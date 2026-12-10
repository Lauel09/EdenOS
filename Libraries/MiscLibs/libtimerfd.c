/*
 * libtimerfd.c — timerfd(2) for ravynOS, built from a pipe and a timer thread.
 *
 * libinput's event loop drives its timers with timerfd_create/settime and
 * read()s a uint64_t expiration count from the descriptor.  XNU has no
 * timerfd, and a kqueue descriptor cannot be read(), so each timerfd is a
 * pipe: the read end is what the caller gets (so poll/kqueue/epoll-shim all
 * work on it), and one thread per timer writes the expiration count into the
 * write end.  The thread retires itself when the reader has closed the fd
 * (write returns EPIPE) or when the timer is destroyed.
 *
 * CLOCK_REALTIME/CLOCK_MONOTONIC are treated alike except for the absolute
 * time conversion in timerfd_settime().
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

#define MAX_TIMERFDS 64

struct tfd {
	int		used;
	int		rd, wr;
	int		clockid;
	dev_t		dev;
	ino_t		ino;
	int		armed;
	struct timespec	next;		/* next expiration (CLOCK_MONOTONIC) */
	struct timespec	interval;	/* zero: one shot */
	pthread_mutex_t	mu;
	pthread_cond_t	cv;
};

static struct tfd tfds[MAX_TIMERFDS];
static pthread_mutex_t table_mu = PTHREAD_MUTEX_INITIALIZER;

static void
now_mono(struct timespec *ts)
{
	clock_gettime(CLOCK_MONOTONIC, ts);
}

static int
ts_cmp(const struct timespec *a, const struct timespec *b)
{
	if (a->tv_sec != b->tv_sec)
		return a->tv_sec < b->tv_sec ? -1 : 1;
	if (a->tv_nsec != b->tv_nsec)
		return a->tv_nsec < b->tv_nsec ? -1 : 1;
	return 0;
}

static void
ts_add(struct timespec *a, const struct timespec *b)
{
	a->tv_sec += b->tv_sec;
	a->tv_nsec += b->tv_nsec;
	if (a->tv_nsec >= 1000000000L) {
		a->tv_nsec -= 1000000000L;
		a->tv_sec++;
	}
}

static void
ts_sub(struct timespec *r, const struct timespec *a, const struct timespec *b)
{
	r->tv_sec = a->tv_sec - b->tv_sec;
	r->tv_nsec = a->tv_nsec - b->tv_nsec;
	if (r->tv_nsec < 0) {
		r->tv_nsec += 1000000000L;
		r->tv_sec--;
	}
}

static int
ts_zero(const struct timespec *a)
{
	return a->tv_sec == 0 && a->tv_nsec == 0;
}

/* The fd still names our pipe (the caller may have closed it and reused it). */
static int
tfd_valid(const struct tfd *t)
{
	struct stat st;

	return t->used && fstat(t->rd, &st) == 0 &&
	    st.st_dev == t->dev && st.st_ino == t->ino;
}

static void
tfd_retire(struct tfd *t)
{
	close(t->wr);
	pthread_mutex_lock(&table_mu);
	t->used = 0;
	t->armed = 0;
	pthread_mutex_unlock(&table_mu);
}

static void *
tfd_thread(void *arg)
{
	struct tfd *t = arg;

	pthread_mutex_lock(&t->mu);
	while (t->used) {
		struct timespec now;
		uint64_t count;

		if (!t->armed) {
			pthread_cond_wait(&t->cv, &t->mu);
			continue;
		}
		now_mono(&now);
		if (ts_cmp(&now, &t->next) < 0) {
			struct timespec rel;

			ts_sub(&rel, &t->next, &now);
			pthread_cond_timedwait_relative_np(&t->cv, &t->mu, &rel);
			continue;
		}
		count = 1;
		if (!ts_zero(&t->interval)) {
			struct timespec late;
			uint64_t ns_late, ns_int;

			ts_sub(&late, &now, &t->next);
			ns_late = (uint64_t)late.tv_sec * 1000000000ull + (uint64_t)late.tv_nsec;
			ns_int = (uint64_t)t->interval.tv_sec * 1000000000ull +
			    (uint64_t)t->interval.tv_nsec;
			count += ns_late / ns_int;
			for (uint64_t i = 0; i < count; i++)
				ts_add(&t->next, &t->interval);
		} else {
			t->armed = 0;
		}
		pthread_mutex_unlock(&t->mu);
		if (write(t->wr, &count, sizeof(count)) < 0 && errno != EAGAIN) {
			/* reader closed the timerfd: retire */
			tfd_retire(t);
			return NULL;
		}
		pthread_mutex_lock(&t->mu);
	}
	pthread_mutex_unlock(&t->mu);
	return NULL;
}

static struct tfd *
tfd_find(int fd)
{
	int i;

	for (i = 0; i < MAX_TIMERFDS; i++)
		if (tfds[i].used && tfds[i].rd == fd && tfd_valid(&tfds[i]))
			return &tfds[i];
	return NULL;
}

int
timerfd_create(int clockid, int flags)
{
	struct tfd *t = NULL;
	struct stat st;
	pthread_t th;
	pthread_attr_t attr;
	int p[2], i;

	signal(SIGPIPE, SIG_IGN);	/* a closed reader must give EPIPE */
	if (pipe(p) < 0)
		return -1;
	fcntl(p[0], F_SETFD, FD_CLOEXEC);
	fcntl(p[1], F_SETFD, FD_CLOEXEC);
	/* Never block the timer thread, and honour TFD_NONBLOCK for the reader. */
	fcntl(p[1], F_SETFL, O_NONBLOCK);
	if (flags & TFD_NONBLOCK)
		fcntl(p[0], F_SETFL, O_NONBLOCK);
	if (fstat(p[0], &st) < 0)
		goto fail;

	pthread_mutex_lock(&table_mu);
	for (i = 0; i < MAX_TIMERFDS; i++) {
		if (!tfds[i].used) {
			t = &tfds[i];
			break;
		}
	}
	if (t == NULL) {
		pthread_mutex_unlock(&table_mu);
		errno = EMFILE;
		goto fail;
	}
	memset(t, 0, sizeof(*t));
	t->used = 1;
	t->rd = p[0];
	t->wr = p[1];
	t->clockid = clockid;
	t->dev = st.st_dev;
	t->ino = st.st_ino;
	pthread_mutex_init(&t->mu, NULL);
	pthread_cond_init(&t->cv, NULL);
	pthread_mutex_unlock(&table_mu);

	pthread_attr_init(&attr);
	pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
	if (pthread_create(&th, &attr, tfd_thread, t) != 0) {
		pthread_attr_destroy(&attr);
		t->used = 0;
		errno = EAGAIN;
		goto fail;
	}
	pthread_attr_destroy(&attr);
	return p[0];

fail:
	close(p[0]);
	close(p[1]);
	return -1;
}

int
timerfd_settime(int fd, int flags, const struct itimerspec *new_value,
    struct itimerspec *old_value)
{
	struct tfd *t = tfd_find(fd);
	struct timespec now, rel;

	if (t == NULL || new_value == NULL) {
		errno = t == NULL ? EINVAL : EFAULT;
		return -1;
	}
	if (old_value != NULL)
		timerfd_gettime(fd, old_value);

	pthread_mutex_lock(&t->mu);
	now_mono(&now);
	if (ts_zero(&new_value->it_value)) {
		t->armed = 0;
	} else {
		rel = new_value->it_value;
		if (flags & TFD_TIMER_ABSTIME) {
			struct timespec ref;

			clock_gettime(t->clockid, &ref);
			if (ts_cmp(&rel, &ref) <= 0) {
				rel.tv_sec = 0;
				rel.tv_nsec = 0;	/* already past: fire now */
			} else {
				ts_sub(&rel, &new_value->it_value, &ref);
			}
		}
		t->next = now;
		ts_add(&t->next, &rel);
		t->armed = 1;
	}
	t->interval = new_value->it_interval;
	pthread_cond_signal(&t->cv);
	pthread_mutex_unlock(&t->mu);
	return 0;
}

int
timerfd_gettime(int fd, struct itimerspec *curr_value)
{
	struct tfd *t = tfd_find(fd);
	struct timespec now;

	if (t == NULL || curr_value == NULL) {
		errno = EINVAL;
		return -1;
	}
	memset(curr_value, 0, sizeof(*curr_value));
	pthread_mutex_lock(&t->mu);
	if (t->armed) {
		now_mono(&now);
		if (ts_cmp(&now, &t->next) < 0)
			ts_sub(&curr_value->it_value, &t->next, &now);
		else
			curr_value->it_value.tv_nsec = 1;	/* due */
	}
	curr_value->it_interval = t->interval;
	pthread_mutex_unlock(&t->mu);
	return 0;
}
