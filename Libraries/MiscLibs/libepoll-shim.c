/*
 * libepoll-shim.c: Minimal epoll shim on top of kqueue for ravynOS
 *
 * Provides epoll_create1, epoll_ctl, epoll_wait using kqueue underneath.
 * Sufficient for libinput's event loop.
 */

#include <sys/types.h>
#include <sys/event.h>
#include <sys/time.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>

#include "libepoll-shim.h"

/* Maximum events tracked per epoll instance */
#define MAX_EPOLL_EVENTS 64
#define MAX_EPOLLS 16

struct epoll_entry {
	int fd;
	uint32_t events;
	epoll_data_t data;	/* opaque epoll data, preserved across wait */
};

struct epoll_ctx {
	int kq_fd;
	int count;
	struct epoll_entry entries[MAX_EPOLL_EVENTS];
};

static struct epoll_ctx epoll_ctxs[MAX_EPOLLS];

__attribute__((constructor))
static void
epoll_shim_init(void)
{
	for (int i = 0; i < MAX_EPOLLS; i++) {
		epoll_ctxs[i].kq_fd = -1;
		epoll_ctxs[i].count = 0;
		for (int j = 0; j < MAX_EPOLL_EVENTS; j++)
			epoll_ctxs[i].entries[j].fd = -1;
	}
}

static struct epoll_ctx *
epoll_ctx_find(int epfd)
{
	for (int i = 0; i < MAX_EPOLLS; i++) {
		if (epoll_ctxs[i].kq_fd == epfd)
			return &epoll_ctxs[i];
	}
	return NULL;
}

static int
epoll_events_to_kq_filter(uint32_t events)
{
	int filter = 0;
	if (events & (EPOLLIN | EPOLLRDNORM | EPOLLRDBAND))
		filter |= EVFILT_READ;
	if (events & (EPOLLOUT | EPOLLWRNORM | EPOLLWRBAND))
		filter |= EVFILT_WRITE;
	return filter;
}

static uint32_t
kq_filter_to_epoll_events(int filter)
{
	uint32_t events = 0;
	if (filter & EVFILT_READ)
		events |= EPOLLIN;
	if (filter & EVFILT_WRITE)
		events |= EPOLLOUT;
	return events;
}

int
epoll_create1(int flags)
{
	int kq = kqueue();
	if (kq < 0)
		return -1;

	if (flags & EPOLL_CLOEXEC) {
		int fd_flags = fcntl(kq, F_GETFD, 0);
		if (fd_flags >= 0)
			(void)fcntl(kq, F_SETFD, fd_flags | FD_CLOEXEC);
	}

	/* Find a free slot */
	for (int i = 0; i < MAX_EPOLLS; i++) {
		if (epoll_ctxs[i].kq_fd < 0) {
			epoll_ctxs[i].kq_fd = kq;
			epoll_ctxs[i].count = 0;
			memset(epoll_ctxs[i].entries, 0, sizeof(epoll_ctxs[i].entries));
			for (int j = 0; j < MAX_EPOLL_EVENTS; j++)
				epoll_ctxs[i].entries[j].fd = -1;
			return kq;
		}
	}

	close(kq);
	errno = ENOMEM;
	return -1;
}

int
epoll_ctl(int epfd, int op, int fd, struct epoll_event *event)
{
	struct epoll_ctx *ep;
	struct kevent kev[2];
	int nkev = 0;
	int filter;

	ep = epoll_ctx_find(epfd);
	if (ep == NULL) {
		errno = EBADF;
		return -1;
	}

	if (event == NULL && op != EPOLL_CTL_DEL) {
		errno = EINVAL;
		return -1;
	}

	filter = epoll_events_to_kq_filter(event ? event->events : 0);

	switch (op) {
	case EPOLL_CTL_ADD: {
		/* Check if already registered */
		for (int i = 0; i < MAX_EPOLL_EVENTS; i++) {
			if (ep->entries[i].fd == fd) {
				errno = EEXIST;
				return -1;
			}
		}
		/* Find free slot */
		for (int i = 0; i < MAX_EPOLL_EVENTS; i++) {
			if (ep->entries[i].fd < 0) {
				ep->entries[i].fd = fd;
				ep->entries[i].events = event->events;
				ep->entries[i].data = event->data;
				ep->count++;
				break;
			}
		}
		EV_SET(&kev[0], fd, EVFILT_READ, EV_ADD, 0, 0, NULL);
		EV_SET(&kev[1], fd, EVFILT_WRITE, EV_ADD, 0, 0, NULL);
		nkev = 2;
		break;
	}

	case EPOLL_CTL_DEL: {
		int found = 0;
		for (int i = 0; i < MAX_EPOLL_EVENTS; i++) {
			if (ep->entries[i].fd == fd) {
				ep->entries[i].fd = -1;
				ep->entries[i].events = 0;
				ep->count--;
				found = 1;
				break;
			}
		}
		if (!found) {
			errno = ENOENT;
			return -1;
		}
		EV_SET(&kev[0], fd, EVFILT_READ, EV_DELETE, 0, 0, NULL);
		EV_SET(&kev[1], fd, EVFILT_WRITE, EV_DELETE, 0, 0, NULL);
		nkev = 2;
		break;
	}

	case EPOLL_CTL_MOD: {
		int found = 0;
		for (int i = 0; i < MAX_EPOLL_EVENTS; i++) {
			if (ep->entries[i].fd == fd) {
				ep->entries[i].events = event->events;
				ep->entries[i].data = event->data;
				found = 1;
				break;
			}
		}
		if (!found) {
			errno = ENOENT;
			return -1;
		}
		EV_SET(&kev[0], fd, EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, NULL);
		EV_SET(&kev[1], fd, EVFILT_WRITE, EV_ADD | EV_ENABLE, 0, 0, NULL);
		nkev = 2;
		break;
	}

	default:
		errno = EINVAL;
		return -1;
	}

	if (kevent(ep->kq_fd, kev, nkev, NULL, 0, NULL) < 0)
		return -1;

	return 0;
}

int
epoll_wait(int epfd, struct epoll_event *events, int maxevents, int timeout)
{
	struct epoll_ctx *ep;
	struct kevent kev[MAX_EPOLL_EVENTS];
	struct timespec ts, *tsp = NULL;
	int n, nevents = 0;

	ep = epoll_ctx_find(epfd);
	if (ep == NULL) {
		errno = EBADF;
		return -1;
	}

	if (timeout >= 0) {
		ts.tv_sec = timeout / 1000;
		ts.tv_nsec = (timeout % 1000) * 1000000;
		tsp = &ts;
	}

	n = kevent(ep->kq_fd, NULL, 0, kev, maxevents, tsp);
	if (n < 0)
		return -1;

	for (int i = 0; i < n; i++) {
		int fd = kev[i].ident;
		uint32_t evflags = kq_filter_to_epoll_events(kev[i].filter);
		epoll_data_t data;
		data.fd = fd;		/* fallback when the fd is not registered */

		/* Merge with registered events for oneshot/et flags, and carry the
		 * opaque data the caller supplied to epoll_ctl() back to it.  Linux
		 * epoll_wait() returns data verbatim; libinput stores a source
		 * pointer there and dereferences it in libinput_dispatch(). */
		for (int j = 0; j < MAX_EPOLL_EVENTS; j++) {
			if (ep->entries[j].fd == fd) {
				data = ep->entries[j].data;
				evflags |= ep->entries[j].events & (EPOLLONESHOT | EPOLLET);
				break;
			}
		}

		if (evflags == 0)
			continue;

		events[nevents].events = evflags;
		events[nevents].data = data;
		nevents++;

		if (evflags & EPOLLONESHOT) {
			for (int j = 0; j < MAX_EPOLL_EVENTS; j++) {
				if (ep->entries[j].fd == fd) {
					ep->entries[j].events &= ~(EPOLLIN | EPOLLOUT);
					break;
				}
			}
			struct kevent delete_kev[2];
			EV_SET(&delete_kev[0], fd, EVFILT_READ, EV_DELETE, 0, 0, NULL);
			EV_SET(&delete_kev[1], fd, EVFILT_WRITE, EV_DELETE, 0, 0, NULL);
			kevent(ep->kq_fd, delete_kev, 2, NULL, 0, NULL);
		}
	}

	return nevents;
}
