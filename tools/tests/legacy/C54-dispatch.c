// SPDX-License-Identifier: MPL-2.0
// C54 differential probe: libdispatch behavior beyond C39 - main queue,
// write/signal sources, registration/cancel handlers, dispatch blocks,
// semaphore counts, queue specifics, inactive queues, data regions,
// barrier_sync, real concurrency, function variants, group notify on an
// empty group, dispatch_write/read-EOF, QoS relative priority, label
// changes and os_workgroup C API. Built with the host SDK on macOS and the
// guest SDK in ravynOS; every check runs in a forked child (20 s alarm) so
// a host-trapping call cannot take down the run. Output lines are
// deterministic: C54 <id> PASS|FAIL|CRASH|TIMEOUT <detail>; C54x lines are
// tracked expected differences filtered by the gate.

#include <dispatch/dispatch.h>
#if __has_include(<os/workgroup.h>)
#include <os/workgroup.h>
#else
#include "C54-workgroup-compat.h"
#endif
#include <errno.h>
#include <poll.h>
#include <pthread/qos.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static uint64_t now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

static dispatch_time_t ms_from_now(uint64_t ms)
{
	return dispatch_time(DISPATCH_TIME_NOW, (int64_t)ms * NSEC_PER_MSEC);
}

static void detail_add(char *detail, size_t cap, const char *fmt, ...)
{
	size_t used = strlen(detail);
	if (used >= cap - 1) return;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(detail + used, cap - used, fmt, ap);
	va_end(ap);
}

typedef void (*check_fn)(char *detail, size_t cap, int *fail, int fd);

static const char *const xfail_names[] = {
	NULL,
};

static int is_xfail(const char *name)
{
	for (size_t i = 0; xfail_names[i]; i++) {
		if (strcmp(xfail_names[i], name) == 0) return 1;
	}
	return 0;
}

static void run_check(const char *name, check_fn fn)
{
	int fds[2];
	if (pipe(fds) != 0) {
		printf("C54 %s CRASH pipe\n", name);
		return;
	}
	pid_t pid = fork();
	if (pid == 0) {
		close(fds[0]);
		alarm(20);
		char detail[512] = "";
		int fail = 0;
		fn(detail, sizeof(detail), &fail, fds[1]);
		char line[600];
		int n = snprintf(line, sizeof(line), "%s %s",
				fail ? "FAIL" : "PASS", detail);
		if (n > 0) write(fds[1], line, (size_t)n);
		_exit(0);
	}
	close(fds[1]);
	char buf[600] = "";
	size_t used = 0;
	struct pollfd pfd = { .fd = fds[0], .events = POLLIN };
	int pr = poll(&pfd, 1, 20000);
	if (pr > 0) {
		for (;;) {
			ssize_t n = read(fds[0], buf + used, sizeof(buf) - 1 - used);
			if (n <= 0) break;
			used += (size_t)n;
			if (used >= sizeof(buf) - 1) break;
		}
	}
	close(fds[0]);
	int st = 0;
	if (pr <= 0) {
		kill(pid, SIGKILL);
		waitpid(pid, &st, 0);
		printf("%s %s TIMEOUT\n", is_xfail(name) ? "C54x" : "C54", name);
		return;
	}
	waitpid(pid, &st, 0);
	buf[used] = '\0';
	if (used == 0) {
		printf("%s %s CRASH\n", is_xfail(name) ? "C54x" : "C54", name);
		return;
	}
	printf("%s %s %s\n", is_xfail(name) ? "C54x" : "C54", name, buf);
}

#pragma mark checks

static void check_main_queue_props(char *detail, size_t cap, int *fail,
		int fd)
{
	(void)fd;
	dispatch_queue_t mq = dispatch_get_main_queue();
	dispatch_queue_t mq2 = dispatch_get_main_queue();
	const char *label = dispatch_queue_get_label(mq);
	int relprio = -99;
	qos_class_t qc = dispatch_queue_get_qos_class(mq, &relprio);
	*fail = mq != mq2 || strcmp(label, "com.apple.main-thread") != 0;
	detail_add(detail, cap, "label=%s same=%d qos=%d rel=%d", label,
			mq == mq2, (int)qc, relprio);
}

static void check_main_queue_run(char *detail, size_t cap, int *fail, int fd)
{
	dispatch_queue_t mq = dispatch_get_main_queue();
	__block int seen_same = -1, seen_specific = -1;
	static int key;
	dispatch_queue_set_specific(mq, &key, (void *)77, NULL);
	dispatch_async(mq, ^{
		seen_same = (dispatch_get_main_queue() == mq);
		seen_specific = (dispatch_get_specific(&key) == (void *)77);
		char line[128];
		int n = snprintf(line, sizeof(line), "PASS ran=1 same=%d specific=%d",
				seen_same, seen_specific);
		if (n > 0) write(fd, line, (size_t)n);
		_exit(0);
	});
	dispatch_main();
	(void)detail; (void)cap; (void)fail;
}

static void check_write_source(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	int fds[2];
	if (pipe(fds) != 0) {
		*fail = 1;
		detail_add(detail, cap, "pipe=fail");
		return;
	}
	dispatch_queue_t q = dispatch_queue_create("c54.wsrc", NULL);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	int wfd = fds[1];
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_WRITE,
			(uintptr_t)wfd, 0, q);
	dispatch_source_set_event_handler(src, ^{
		ssize_t n = write(wfd, "bye", 3);
		dispatch_source_cancel(src);
		dispatch_semaphore_signal(sema);
		if (n != 3) { /* reported by the reader below */ }
	});
	dispatch_resume(src);
	int timedout = dispatch_semaphore_wait(sema, ms_from_now(5000)) != 0;
	char buf[8] = "";
	ssize_t got = read(fds[0], buf, sizeof(buf) - 1);
	*fail = timedout || got != 3 || memcmp(buf, "bye", 3) != 0;
	detail_add(detail, cap, "read=%ld text=%s timeout=%d", (long)got, buf,
			timedout);
	dispatch_release(src); dispatch_release(sema); dispatch_release(q);
	close(fds[0]); close(fds[1]);
}

static void check_signal_source(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	sigset_t sigset;
	sigemptyset(&sigset);
	sigaddset(&sigset, SIGUSR1);
	sigprocmask(SIG_BLOCK, &sigset, NULL);
	dispatch_queue_t q = dispatch_queue_create("c54.sig", NULL);
	dispatch_semaphore_t reg = dispatch_semaphore_create(0);
	dispatch_semaphore_t ev = dispatch_semaphore_create(0);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL,
			SIGUSR1, 0, q);
	__block int hits = 0;
	dispatch_source_set_registration_handler(src, ^{
		dispatch_semaphore_signal(reg);
	});
	dispatch_source_set_event_handler(src, ^{
		hits++;
		dispatch_source_cancel(src);
		dispatch_semaphore_signal(ev);
	});
	dispatch_resume(src);
	int reg_timeout = dispatch_semaphore_wait(reg, ms_from_now(5000)) != 0;
	if (!reg_timeout) kill(getpid(), SIGUSR1);
	int ev_timeout = dispatch_semaphore_wait(ev, ms_from_now(5000)) != 0;
	*fail = reg_timeout || ev_timeout || hits != 1;
	detail_add(detail, cap, "hits=%d reg_timeout=%d ev_timeout=%d", hits,
			reg_timeout, ev_timeout);
	dispatch_release(src); dispatch_release(ev); dispatch_release(reg);
	dispatch_release(q);
}

static void check_source_registration(char *detail, size_t cap, int *fail,
		int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_queue_create("c54.reg", NULL);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_DATA_ADD,
			0, 0, q);
	char *order = calloc(8, 1);
	__block int n = 0;
	dispatch_source_set_registration_handler(src, ^{
		order[n++] = 'r';
		order[n] = '\0';
	});
	dispatch_source_set_event_handler(src, ^{
		order[n++] = 'e';
		order[n] = '\0';
	});
	dispatch_resume(src);
	dispatch_source_merge_data(src, 1);
	dispatch_sync(q, ^{ });
	*fail = strcmp(order, "re") != 0;
	detail_add(detail, cap, "order=%s", order);
	free(order);
	dispatch_release(src); dispatch_release(q);
}

static void check_source_cancel_handler(char *detail, size_t cap, int *fail,
		int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_queue_create("c54.cancel", NULL);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_DATA_ADD,
			0, 0, q);
	char *order = calloc(8, 1);
	__block int n = 0;
	dispatch_source_set_event_handler(src, ^{
		order[n++] = 'e';
		order[n] = '\0';
		dispatch_source_cancel(src);
	});
	dispatch_source_set_cancel_handler(src, ^{
		order[n++] = 'c';
		order[n] = '\0';
		dispatch_semaphore_signal(sema);
	});
	dispatch_resume(src);
	dispatch_source_merge_data(src, 1);
	int timedout = dispatch_semaphore_wait(sema, ms_from_now(5000)) != 0;
	*fail = timedout || strcmp(order, "ec") != 0;
	detail_add(detail, cap, "order=%s timeout=%d", order, timedout);
	free(order);
	dispatch_release(src); dispatch_release(sema); dispatch_release(q);
}

static void check_source_handle(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	int fds[2];
	if (pipe(fds) != 0) {
		*fail = 1;
		detail_add(detail, cap, "pipe=fail");
		return;
	}
	dispatch_queue_t q = dispatch_queue_create("c54.handle", NULL);
	dispatch_source_t rd = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ,
			(uintptr_t)fds[0], 0, q);
	dispatch_source_t tm = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,
			0, 0, q);
	uintptr_t h1 = dispatch_source_get_handle(rd);
	uintptr_t h2 = dispatch_source_get_handle(tm);
	unsigned long mask = dispatch_source_get_mask(rd);
	*fail = h1 != (uintptr_t)fds[0] || h2 != 0;
	detail_add(detail, cap, "fd_handle_ok=%d timer_handle=%lu read_mask=%lu",
			h1 == (uintptr_t)fds[0], (unsigned long)h2,
			(unsigned long)mask);
	close(fds[0]); close(fds[1]);
}

static void check_after_cancel(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_queue_create("c54.aftercancel", NULL);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	__block int ran = 0;
	dispatch_block_t blk = dispatch_block_create(0, ^{ ran = 1; });
	dispatch_after(ms_from_now(50), q, blk);
	dispatch_block_cancel(blk);
	dispatch_after(ms_from_now(300), q, ^{
		dispatch_semaphore_signal(sema);
	});
	int timedout = dispatch_semaphore_wait(sema, ms_from_now(5000)) != 0;
	*fail = timedout || ran != 0;
	detail_add(detail, cap, "ran=%d timeout=%d", ran, timedout);
	dispatch_release(sema); dispatch_release(q);
}

static void check_block_wait(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_queue_create("c54.bwait", NULL);
	__block int ran = 0;
	dispatch_block_t blk = dispatch_block_create(0, ^{
		usleep(10000);
		ran = 1;
	});
	dispatch_async(q, blk);
	long r = dispatch_block_wait(blk, ms_from_now(5000));
	*fail = r != 0 || ran != 1;
	detail_add(detail, cap, "wait=%ld ran=%d", r, ran);
	dispatch_release(q);
}

static void check_block_notify(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_queue_create("c54.bnotify", NULL);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	__block int ran = 0, notified = 0;
	dispatch_block_t blk = dispatch_block_create(0, ^{ ran = 1; });
	dispatch_async(q, blk);
	dispatch_block_notify(blk, q, ^{
		notified = ran;
		dispatch_semaphore_signal(sema);
	});
	int timedout = dispatch_semaphore_wait(sema, ms_from_now(5000)) != 0;
	*fail = timedout || notified != 1;
	detail_add(detail, cap, "notified=%d timeout=%d", notified, timedout);
	dispatch_release(sema); dispatch_release(q);
}

static void check_block_cancel_before_run(char *detail, size_t cap, int *fail,
		int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_queue_create("c54.bcancel", NULL);
	dispatch_suspend(q);
	__block int ran = 0;
	dispatch_block_t blk = dispatch_block_create(0, ^{ ran = 1; });
	dispatch_async(q, blk);
	dispatch_block_cancel(blk);
	dispatch_resume(q);
	dispatch_sync(q, ^{ });
	*fail = ran != 0;
	detail_add(detail, cap, "ran=%d", ran);
	dispatch_release(q);
}

static void check_semaphore_count(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_semaphore_t s = dispatch_semaphore_create(1);
	long w1 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	long w2 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	long r1 = dispatch_semaphore_signal(s);
	long r2 = dispatch_semaphore_signal(s);
	long w3 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	long w4 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	long w5 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	*fail = w1 != 0 || w2 == 0 || r1 != 0 || r2 != 0 || w3 != 0 ||
			w4 != 0 || w5 == 0;
	detail_add(detail, cap, "wait=%ld,%ld sig=%ld,%ld drain=%ld,%ld third_nonzero=%d",
			w1, w2, r1, r2, w3, w4, w5 != 0);
	// A timed-out wait leaves the host semaphore value negative, so a
	// release afterwards traps; the check runs in a child that exits.
	(void)0;
}

static void check_queue_specific(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	static int key;
	dispatch_queue_t q = dispatch_queue_create("c54.specific", NULL);
	dispatch_queue_set_specific(q, &key, (void *)42, NULL);
	__block void *inside = NULL;
	dispatch_sync(q, ^{ inside = dispatch_get_specific(&key); });
	void *outside = dispatch_get_specific(&key);
	*fail = inside != (void *)42 || outside != NULL;
	detail_add(detail, cap, "inside_ok=%d outside_null=%d",
			inside == (void *)42, outside == NULL);
	dispatch_release(q);
}

static void check_inactive_attr(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_queue_attr_t attr =
			dispatch_queue_attr_make_initially_inactive(DISPATCH_QUEUE_SERIAL);
	dispatch_queue_t q = dispatch_queue_create("c54.inactive", attr);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	__block int ran = 0;
	dispatch_async(q, ^{
		ran = 1;
		dispatch_semaphore_signal(sema);
	});
	usleep(20000);
	int before = ran;
	dispatch_activate(q);
	int timedout = dispatch_semaphore_wait(sema, ms_from_now(5000)) != 0;
	*fail = before != 0 || timedout || ran != 1;
	detail_add(detail, cap, "before=%d ran=%d timeout=%d", before, ran,
			timedout);
	dispatch_release(sema); dispatch_release(q);
}

static void check_data_copy_region(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_data_t a = dispatch_data_create("ab", 2, NULL,
			DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t b = dispatch_data_create("cd", 2, NULL,
			DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t cat = dispatch_data_create_concat(a, b);
	size_t region_offset = 999;
	dispatch_data_t region = dispatch_data_copy_region(cat, 3, &region_offset);
	size_t size = dispatch_data_get_size(region);
	char *out = calloc(8, 1);
	dispatch_data_apply(region, ^bool(dispatch_data_t r, size_t o,
			const void *buf, size_t len) {
		(void)r; (void)o;
		if (len < sizeof(out)) memcpy(out, buf, len);
		return true;
	});
	*fail = size != 2 || region_offset != 2 || strcmp(out, "cd") != 0;
	detail_add(detail, cap, "size=%zu offset=%zu text=%s", size,
			region_offset, out);
	free(out);
	dispatch_release(region); dispatch_release(cat);
	dispatch_release(b); dispatch_release(a);
}

static void check_data_offsets(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_data_t a = dispatch_data_create("ab", 2, NULL,
			DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t b = dispatch_data_create("cd", 2, NULL,
			DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t cat = dispatch_data_create_concat(a, b);
	size_t *offsets = calloc(4, sizeof(*offsets));
	__block int n = 0;
	dispatch_data_apply(cat, ^bool(dispatch_data_t r, size_t o,
			const void *buf, size_t len) {
		(void)r; (void)buf; (void)len;
		if (n < 4) offsets[n] = o;
		n++;
		return true;
	});
	*fail = n != 2 || offsets[0] != 0 || offsets[1] != 2;
	detail_add(detail, cap, "regions=%d offsets=%zu,%zu", n, offsets[0],
			offsets[1]);
	free(offsets);
	dispatch_release(cat); dispatch_release(b); dispatch_release(a);
}

static void check_barrier_sync(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_queue_create("c54.barrier",
			DISPATCH_QUEUE_CONCURRENT);
	_Atomic int *counter = calloc(1, sizeof(*counter));
	for (int i = 0; i < 4; i++) {
		dispatch_async(q, ^{
			usleep(5000);
			atomic_fetch_add(counter, 1);
		});
	}
	__block int seen = -1;
	dispatch_barrier_sync(q, ^{
		seen = atomic_load(counter);
	});
	*fail = seen != 4;
	detail_add(detail, cap, "barrier_seen=%d", seen);
	free(counter); dispatch_release(q);
}

static void check_concurrent_parallel(char *detail, size_t cap, int *fail,
		int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);
	dispatch_semaphore_t entered = dispatch_semaphore_create(0);
	dispatch_semaphore_t gate = dispatch_semaphore_create(0);
	for (int i = 0; i < 4; i++) {
		dispatch_async(q, ^{
			dispatch_semaphore_signal(entered);
			dispatch_semaphore_wait(gate, ms_from_now(3000));
		});
	}
	int got = 0;
	for (; got < 4; got++) {
		if (dispatch_semaphore_wait(entered, ms_from_now(2000)) != 0) {
			break;
		}
	}
	for (int i = 0; i < 4; i++) {
		dispatch_semaphore_signal(gate);
	}
	*fail = got != 4;
	detail_add(detail, cap, "inflight=%d", got);
	dispatch_release(gate); dispatch_release(entered);
}

static void _append_ctx(void *ctx)
{
	char *p = ctx;
	p[0] = 'f';
}

struct order_ctx { char *order; int *n; char c; };

static void _order_fn(void *ctx)
{
	struct order_ctx *oc = ctx;
	oc->order[(*oc->n)++] = oc->c;
	oc->order[*oc->n] = '\0';
}

static void check_async_f_sync_f(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	char *order = calloc(16, 1);
	int n = 0;
	dispatch_queue_t q = dispatch_queue_create("c54.fn", NULL);
	struct order_ctx a = { order, &n, 'a' }, b = { order, &n, 'b' },
			c = { order, &n, 'c' }, d = { order, &n, 'd' };
	dispatch_async_f(q, &a, _order_fn);
	dispatch_async_f(q, &b, _order_fn);
	dispatch_sync_f(q, &c, _order_fn);
	dispatch_sync_f(q, &d, _order_fn);
	*fail = strcmp(order, "abcd") != 0;
	detail_add(detail, cap, "order=%s", order);
	dispatch_release(q); free(order);
}

static void check_group_empty_notify(char *detail, size_t cap, int *fail,
		int fd)
{
	(void)fd;
	dispatch_group_t g = dispatch_group_create();
	dispatch_queue_t q = dispatch_queue_create("c54.gempty", NULL);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	__block int ran = 0;
	dispatch_group_notify(g, q, ^{
		ran = 1;
		dispatch_semaphore_signal(sema);
	});
	int timedout = dispatch_semaphore_wait(sema, ms_from_now(5000)) != 0;
	*fail = timedout || ran != 1;
	detail_add(detail, cap, "ran=%d timeout=%d", ran, timedout);
	dispatch_release(sema); dispatch_release(q); dispatch_release(g);
}

static void check_dispatch_write(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	int fds[2];
	if (pipe(fds) != 0) {
		*fail = 1;
		detail_add(detail, cap, "pipe=fail");
		return;
	}
	dispatch_queue_t q = dispatch_queue_create("c54.write", NULL);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	dispatch_data_t data = dispatch_data_create("world", 5, NULL,
			DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	__block int err = -1;
	__block size_t leftover = 999;
	dispatch_write(fds[1], data, q, ^(dispatch_data_t d, int error) {
		err = error;
		leftover = d ? dispatch_data_get_size(d) : 0;
		dispatch_semaphore_signal(sema);
	});
	int timedout = dispatch_semaphore_wait(sema, ms_from_now(5000)) != 0;
	char buf[8] = "";
	ssize_t got = read(fds[0], buf, sizeof(buf) - 1);
	*fail = timedout || err != 0 || leftover != 0 || got != 5 ||
			strcmp(buf, "world") != 0;
	detail_add(detail, cap, "err=%d leftover=%zu read=%ld text=%s timeout=%d",
			err, leftover, (long)got, buf, timedout);
	dispatch_release(data); dispatch_release(sema); dispatch_release(q);
	close(fds[0]); close(fds[1]);
}

static void check_read_eof(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	int fds[2];
	if (pipe(fds) != 0) {
		*fail = 1;
		detail_add(detail, cap, "pipe=fail");
		return;
	}
	close(fds[1]);
	dispatch_queue_t q = dispatch_queue_create("c54.eof", NULL);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	__block int err = -1;
	__block size_t size = 999;
	dispatch_read(fds[0], 16, q, ^(dispatch_data_t d, int error) {
		err = error;
		size = d ? dispatch_data_get_size(d) : 0;
		dispatch_semaphore_signal(sema);
	});
	int timedout = dispatch_semaphore_wait(sema, ms_from_now(5000)) != 0;
	*fail = timedout || err != 0 || size != 0;
	detail_add(detail, cap, "err=%d size=%zu timeout=%d", err, size, timedout);
	dispatch_release(sema); dispatch_release(q);
	close(fds[0]);
}

static void check_qos_relprio(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_queue_attr_t attr = dispatch_queue_attr_make_with_qos_class(
			DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INITIATED, -2);
	dispatch_queue_t q = dispatch_queue_create("c54.relprio", attr);
	int rel = -99;
	qos_class_t qc = dispatch_queue_get_qos_class(q, &rel);
	*fail = qc != QOS_CLASS_USER_INITIATED || rel != -2;
	detail_add(detail, cap, "qos=%d rel=%d", (int)qc, rel);
	dispatch_release(q);
}

static void check_workgroup_lifecycle(char *detail, size_t cap, int *fail,
		int fd)
{
	(void)fd;
	os_workgroup_t wg = os_workgroup_parallel_create("c54.wg", NULL);
	int created = wg != NULL;
	os_workgroup_join_token_s tok;
	memset(&tok, 0, sizeof(tok));
	int join = created ? os_workgroup_join(wg, &tok) : -1;
	if (join == 0) os_workgroup_leave(wg, &tok);
	if (created) os_workgroup_cancel(wg);
	int cancelled = created ? (int)os_workgroup_testcancel(wg) : -1;
	os_workgroup_join_token_s tok2;
	memset(&tok2, 0, sizeof(tok2));
	int join_after_cancel = created ? os_workgroup_join(wg, &tok2) : -1;
	*fail = !created || join != 0 || cancelled != 1 || join_after_cancel == 0;
	detail_add(detail, cap, "created=%d join=%d cancel=%d join_after=%d",
			created, join, cancelled, join_after_cancel);
}

static void check_workgroup_arena(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	os_workgroup_t wg = os_workgroup_parallel_create("c54.wg.arena", NULL);
	char *arena = calloc(64, 1);
	int set = wg ? os_workgroup_set_working_arena(wg, arena, 4, NULL) : -1;
	os_workgroup_join_token_s tok;
	memset(&tok, 0, sizeof(tok));
	int join = wg ? os_workgroup_join(wg, &tok) : -1;
	os_workgroup_index idx = 999;
	void *got = (wg && join == 0) ? os_workgroup_get_working_arena(wg, &idx) : NULL;
	if (join == 0) os_workgroup_leave(wg, &tok);
	*fail = wg == NULL || set != 0 || join != 0 || got != arena;
	detail_add(detail, cap, "set=%d join=%d got_same=%d idx_zero=%d", set,
			join, got == (void *)arena, idx == 0);
	free(arena);
}

int main(void)
{
	run_check("main_queue_props", check_main_queue_props);
	run_check("main_queue_run", check_main_queue_run);
	run_check("write_source", check_write_source);
	run_check("signal_source", check_signal_source);
	run_check("source_registration", check_source_registration);
	run_check("source_cancel_handler", check_source_cancel_handler);
	run_check("source_handle", check_source_handle);
	run_check("after_cancel", check_after_cancel);
	run_check("block_wait", check_block_wait);
	run_check("block_notify", check_block_notify);
	run_check("block_cancel_before_run", check_block_cancel_before_run);
	run_check("semaphore_count", check_semaphore_count);
	run_check("queue_specific", check_queue_specific);
	run_check("inactive_attr", check_inactive_attr);
	run_check("data_copy_region", check_data_copy_region);
	run_check("data_offsets", check_data_offsets);
	run_check("barrier_sync", check_barrier_sync);
	run_check("concurrent_parallel", check_concurrent_parallel);
	run_check("async_f_sync_f", check_async_f_sync_f);
	run_check("group_empty_notify", check_group_empty_notify);
	run_check("dispatch_write", check_dispatch_write);
	run_check("read_eof", check_read_eof);
	run_check("qos_relprio", check_qos_relprio);
	run_check("workgroup_lifecycle", check_workgroup_lifecycle);
	run_check("workgroup_arena", check_workgroup_arena);
	printf("C54-END\n");
	return 0;
}
