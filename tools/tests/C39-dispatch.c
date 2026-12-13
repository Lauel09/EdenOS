// SPDX-License-Identifier: MPL-2.0
// C39 differential probe: libdispatch public API surface, built with the
// host SDK on macOS and with the guest SDK in ravynOS. Every check runs in a
// forked child (20 s alarm) so a host-trapping call cannot take down the run;
// output lines are deterministic (C39 <id> PASS|FAIL|CRASH|TIMEOUT <detail>).
// C39x lines are tracked expected differences (see xfail table).

#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <errno.h>
#include <poll.h>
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

static void detail_add(char *detail, size_t cap, const char *fmt, ...)
{
	size_t used = strlen(detail);
	if (used >= cap - 1) return;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(detail + used, cap - used, fmt, ap);
	va_end(ap);
}

typedef void (*check_fn)(char *detail, size_t cap, int *fail);

// Tracked expected differences: printed as C39x; compare.py records
// XFAIL while they differ and XPASS when they start matching.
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
		printf("C39 %s CRASH pipe\n", name);
		return;
	}
	pid_t pid = fork();
	if (pid == 0) {
		close(fds[0]);
		alarm(20);
		char detail[512] = "";
		int fail = 0;
		fn(detail, sizeof(detail), &fail);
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
		printf("%s %s TIMEOUT\n", is_xfail(name) ? "C39x" : "C39", name);
		return;
	}
	waitpid(pid, &st, 0);
	buf[used] = '\0';
	if (used == 0) {
		printf("%s %s CRASH\n", is_xfail(name) ? "C39x" : "C39", name);
		return;
	}
	printf("%s %s %s\n", is_xfail(name) ? "C39x" : "C39", name, buf);
}

#pragma mark checks

static void check_serial_order(char *detail, size_t cap, int *fail)
{
	char *order = calloc(16, 1);
	__block int n = 0;
	dispatch_queue_t q = dispatch_queue_create("c39.serial", NULL);
	for (int i = 1; i <= 3; i++) {
		dispatch_async(q, ^{ order[n++] = (char)('0' + i); });
	}
	dispatch_sync(q, ^{ order[n++] = '4'; });
	order[n] = '\0';
	*fail = strcmp(order, "1234") != 0;
	detail_add(detail, cap, "order=%s", order);
	dispatch_release(q);
	free(order);
}

static void check_async_and_wait(char *detail, size_t cap, int *fail)
{
	char *order = calloc(16, 1);
	__block int n = 0;
	dispatch_queue_t q = dispatch_queue_create("c39.andwait", NULL);
	dispatch_async(q, ^{ order[n++] = 'a'; });
	dispatch_async_and_wait(q, ^{ order[n++] = 'b'; });
	dispatch_async(q, ^{ order[n++] = 'c'; });
	dispatch_sync(q, ^{ order[n++] = 'd'; });
	order[n] = '\0';
	*fail = strcmp(order, "abcd") != 0;
	detail_add(detail, cap, "order=%s", order);
	dispatch_release(q);
	free(order);
}

static void check_concurrent_count(char *detail, size_t cap, int *fail)
{
	_Atomic int *counter = calloc(1, sizeof(*counter));
	dispatch_queue_t q = dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);
	dispatch_group_t g = dispatch_group_create();
	for (int i = 0; i < 16; i++) {
		dispatch_group_async(g, q, ^{ atomic_fetch_add(counter, 1); });
	}
	dispatch_group_wait(g, DISPATCH_TIME_FOREVER);
	*fail = atomic_load(counter) != 16;
	detail_add(detail, cap, "count=%d", atomic_load(counter));
	dispatch_release(g);
	free(counter);
}

static void check_apply_sum(char *detail, size_t cap, int *fail)
{
	__block int sum = 0;
	dispatch_queue_t q = dispatch_queue_create("c39.apply", NULL);
	dispatch_apply(8, q, ^(size_t i) { sum += (int)i; });
	*fail = sum != 28;
	detail_add(detail, cap, "sum=%d", sum);
	dispatch_release(q);
}

static void check_after_order(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c39.after", NULL);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	__block int flag = 0, saw = 0;
	uint64_t t0 = now_ms();
	dispatch_sync(q, ^{ flag = 1; });
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 50 * NSEC_PER_MSEC), q, ^{
		saw = flag;
		dispatch_semaphore_signal(sema);
	});
	int timedout = dispatch_semaphore_wait(sema, dispatch_time(DISPATCH_TIME_NOW,
			5 * NSEC_PER_SEC)) != 0;
	uint64_t dt = now_ms() - t0;
	const char *bucket = dt < 45 ? "early" : (dt <= 2000 ? "inrange" : "late");
	*fail = timedout || !saw || strcmp(bucket, "inrange") != 0;
	detail_add(detail, cap, "saw=%d timeout=%d bucket=%s", saw, timedout, bucket);
	dispatch_release(sema);
	dispatch_release(q);
}

static void check_timer_source(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c39.timer", NULL);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	dispatch_source_t t = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);
	__block int ticks = 0;
	dispatch_source_set_timer(t, DISPATCH_TIME_NOW, 5 * NSEC_PER_MSEC,
			1 * NSEC_PER_MSEC);
	dispatch_source_set_event_handler(t, ^{
		if (++ticks == 3) {
			dispatch_source_cancel(t);
			dispatch_semaphore_signal(sema);
		}
	});
	dispatch_resume(t);
	int timedout = dispatch_semaphore_wait(sema, dispatch_time(DISPATCH_TIME_NOW,
			10 * NSEC_PER_SEC)) != 0;
	*fail = timedout || ticks != 3;
	detail_add(detail, cap, "ticks=%d timeout=%d", ticks, timedout);
	dispatch_release(t);
	dispatch_release(sema);
	dispatch_release(q);
}

static void check_semaphore(char *detail, size_t cap, int *fail)
{
	dispatch_semaphore_t s = dispatch_semaphore_create(0);
	int before = dispatch_semaphore_signal(s);
	long r1 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	long r2 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	int after = dispatch_semaphore_signal(s);
	*fail = before != 0 || r1 != 0 || r2 == 0 || after != 0;
	detail_add(detail, cap, "before=%d r1=%ld r2nonzero=%d after=%d",
			before, r1, r2 != 0, after);
	dispatch_release(s);
}

static void check_group_notify(char *detail, size_t cap, int *fail)
{
	_Atomic int *counter = calloc(1, sizeof(*counter));
	dispatch_group_t g = dispatch_group_create();
	dispatch_queue_t q = dispatch_queue_create("c39.gnotify", NULL);
	dispatch_queue_t nq = dispatch_queue_create("c39.gnotify2", NULL);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	__block int done = 0, seen = -1;
	for (int i = 0; i < 4; i++) {
		dispatch_group_async(g, dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
			atomic_fetch_add(counter, 1);
		});
	}
	dispatch_group_notify(g, nq, ^{
		done = 1;
		seen = atomic_load(counter);
		dispatch_semaphore_signal(sema);
	});
	int timedout = dispatch_semaphore_wait(sema, dispatch_time(DISPATCH_TIME_NOW,
			5 * NSEC_PER_SEC)) != 0;
	*fail = timedout || !done || seen != 4;
	detail_add(detail, cap, "done=%d seen=%d timeout=%d", done, seen, timedout);
	dispatch_release(sema); dispatch_release(nq); dispatch_release(q);
	dispatch_release(g);
	free(counter);
}

static void check_group_wait(char *detail, size_t cap, int *fail)
{
	dispatch_group_t g = dispatch_group_create();
	dispatch_semaphore_t hold = dispatch_semaphore_create(0);
	dispatch_group_async(g, dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
		dispatch_semaphore_wait(hold, DISPATCH_TIME_FOREVER);
	});
	long r1 = dispatch_group_wait(g, dispatch_time(DISPATCH_TIME_NOW,
			100 * NSEC_PER_MSEC));
	dispatch_semaphore_signal(hold);
	long r2 = dispatch_group_wait(g, dispatch_time(DISPATCH_TIME_NOW,
			5 * NSEC_PER_SEC));
	*fail = r1 == 0 || r2 != 0;
	detail_add(detail, cap, "r1nonzero=%d r2=%ld", r1 != 0, r2);
	dispatch_release(hold);
	dispatch_release(g);
}

static void check_fd_source(char *detail, size_t cap, int *fail)
{
	int fds[2];
	if (pipe(fds) != 0) { *fail = 1; detail_add(detail, cap, "pipe=fail"); return; }
	int rfd = fds[0];
	dispatch_queue_t q = dispatch_queue_create("c39.fd", NULL);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ,
			(uintptr_t)rfd, 0, q);
	__block size_t total = 0;
	dispatch_source_set_event_handler(src, ^{
		char buf[16];
		ssize_t n = read(rfd, buf, sizeof(buf));
		if (n > 0) total += (size_t)n;
		if (total >= 5) {
			dispatch_source_cancel(src);
			dispatch_semaphore_signal(sema);
		}
	});
	dispatch_resume(src);
	ssize_t w = write(fds[1], "hello", 5);
	int timedout = dispatch_semaphore_wait(sema, dispatch_time(DISPATCH_TIME_NOW,
			5 * NSEC_PER_SEC)) != 0;
	*fail = w != 5 || timedout || total != 5;
	detail_add(detail, cap, "wrote=%ld total=%zu timeout=%d", (long)w, total,
			timedout);
	dispatch_release(src); dispatch_release(sema); dispatch_release(q);
	close(fds[0]); close(fds[1]);
}

static void check_data_concat(char *detail, size_t cap, int *fail)
{
	dispatch_data_t d1 = dispatch_data_create("hello", 5, NULL,
			DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t d2 = dispatch_data_create(" world", 6, NULL,
			DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t dc = dispatch_data_create_concat(d1, d2);
	size_t size = dispatch_data_get_size(dc);
	char *out = calloc(32, 1);
	__block size_t off = 0;
	__block int ranges = 0;
	dispatch_data_apply(dc, ^bool(dispatch_data_t region, size_t offset,
			const void *buf, size_t len) {
		(void)region; (void)offset;
		if (off + len < 32) {
			memcpy(out + off, buf, len);
		}
		off += len;
		ranges++;
		return true;
	});
	*fail = size != 11 || strcmp(out, "hello world") != 0 || ranges < 1;
	detail_add(detail, cap, "size=%zu text=%s ranges>=1:%d", size, out,
			ranges >= 1);
	dispatch_release(dc); dispatch_release(d2); dispatch_release(d1);
	free(out);
}

static void check_data_destructor(char *detail, size_t cap, int *fail)
{
	// The host runs the data destructor asynchronously after the last
	// release, so wait for it instead of sampling a flag.
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	char *buf = strdup("xyz");
	dispatch_data_t d = dispatch_data_create(buf, 3, NULL, ^{
		free(buf);
		dispatch_semaphore_signal(sema);
	});
	size_t size = dispatch_data_get_size(d);
	dispatch_release(d);
	int timedout = dispatch_semaphore_wait(sema, dispatch_time(DISPATCH_TIME_NOW,
			5 * NSEC_PER_SEC)) != 0;
	*fail = size != 3 || timedout;
	detail_add(detail, cap, "size=%zu destructor=%s", size,
			timedout ? "timeout" : "ran");
	dispatch_release(sema);
}

static void check_data_empty(char *detail, size_t cap, int *fail)
{
	dispatch_data_t e = dispatch_data_create("", 0, NULL, NULL);
	size_t size = dispatch_data_get_size(e);
	__block int applied = 0;
	dispatch_data_apply(e, ^bool(dispatch_data_t region, size_t offset,
			const void *buf, size_t len) {
		(void)region; (void)offset; (void)buf; (void)len;
		applied++;
		return true;
	});
	*fail = size != 0 || applied != 0;
	detail_add(detail, cap, "size=%zu applied=%d", size, applied);
	dispatch_release(e);
}

static void check_data_map(char *detail, size_t cap, int *fail)
{
	dispatch_data_t a = dispatch_data_create("ab", 2, NULL,
			DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t b = dispatch_data_create("cd", 2, NULL,
			DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t cat = dispatch_data_create_concat(a, b);
	__block int regions = 0;
	dispatch_data_apply(cat, ^bool(dispatch_data_t r, size_t o,
			const void *buf, size_t len) {
		(void)r; (void)o; (void)buf; (void)len;
		regions++;
		return true;
	});
	const void *ptr = NULL;
	size_t size = 0;
	dispatch_data_t flat = dispatch_data_create_map(cat, &ptr, &size);
	__block int flat_regions = 0;
	dispatch_data_apply(flat, ^bool(dispatch_data_t r, size_t o,
			const void *buf, size_t len) {
		(void)r; (void)o; (void)buf; (void)len;
		flat_regions++;
		return true;
	});
	*fail = size != 4 || flat_regions != 1 || regions < 2 || !ptr ||
			memcmp(ptr, "abcd", 4) != 0;
	detail_add(detail, cap, "size=%zu flat_regions=%d regions=%d text=%.4s",
			size, flat_regions, regions, ptr ? (const char *)ptr : "");
	dispatch_release(flat);
	dispatch_release(cat);
	dispatch_release(b);
	dispatch_release(a);
}

static void check_data_subrange(char *detail, size_t cap, int *fail)
{
	dispatch_data_t d = dispatch_data_create("0123456789", 10, NULL,
			DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t s = dispatch_data_create_subrange(d, 3, 5);
	size_t size = dispatch_data_get_size(s);
	char *out = calloc(8, 1);
	__block size_t off = 0;
	dispatch_data_apply(s, ^bool(dispatch_data_t r, size_t o,
			const void *buf, size_t len) {
		(void)r; (void)o;
		if (off + len < 8) memcpy(out + off, buf, len);
		off += len;
		return true;
	});
	*fail = size != 5 || strcmp(out, "34567") != 0;
	detail_add(detail, cap, "size=%zu text=%s", size, out);
	dispatch_release(s);
	dispatch_release(d);
	free(out);
}

static void check_group_enter_leave(char *detail, size_t cap, int *fail)
{
	dispatch_group_t g = dispatch_group_create();
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	dispatch_semaphore_t go = dispatch_semaphore_create(0);
	dispatch_group_enter(g);
	dispatch_async(dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
		dispatch_semaphore_wait(go, DISPATCH_TIME_FOREVER);
		dispatch_group_leave(g);
		dispatch_semaphore_signal(done);
	});
	long r1 = dispatch_group_wait(g, dispatch_time(DISPATCH_TIME_NOW,
			100 * NSEC_PER_MSEC));
	dispatch_semaphore_signal(go);
	dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
	long r2 = dispatch_group_wait(g, DISPATCH_TIME_FOREVER);
	*fail = r1 == 0 || r2 != 0;
	detail_add(detail, cap, "r1nonzero=%d r2=%ld", r1 != 0, r2);
	dispatch_release(done);
	dispatch_release(go);
	dispatch_release(g);
}

static void check_data_source(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c39.data", NULL);
	dispatch_source_t src = dispatch_source_create(
			DISPATCH_SOURCE_TYPE_DATA_ADD, 0, 0, q);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	__block unsigned long long total = 0;
	dispatch_source_set_event_handler(src, ^{
		total += dispatch_source_get_data(src);
		if (total >= 8) {
			dispatch_source_cancel(src);
			dispatch_semaphore_signal(sema);
		}
	});
	dispatch_resume(src);
	dispatch_source_merge_data(src, 5);
	dispatch_source_merge_data(src, 3);
	int timedout = dispatch_semaphore_wait(sema, dispatch_time(DISPATCH_TIME_NOW,
			5 * NSEC_PER_SEC)) != 0;
	*fail = timedout || total != 8;
	detail_add(detail, cap, "total=%llu timeout=%d", total, timedout);
	dispatch_release(src);
	dispatch_release(sema);
	dispatch_release(q);
}

static void check_barrier(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c39.barrier",
			DISPATCH_QUEUE_CONCURRENT);
	_Atomic int *before = calloc(1, sizeof(*before));
	dispatch_group_t g = dispatch_group_create();
	__block int seen = -1, after_seen = 0;
	for (int i = 0; i < 4; i++) {
		dispatch_group_async(g, q, ^{
			usleep(5000);
			atomic_fetch_add(before, 1);
		});
	}
	dispatch_barrier_async(q, ^{
		seen = atomic_load(before);
	});
	dispatch_group_async(g, q, ^{
		after_seen = (seen == 4);
	});
	dispatch_group_wait(g, DISPATCH_TIME_FOREVER);
	*fail = seen != 4 || !after_seen;
	detail_add(detail, cap, "barrier_seen=%d after=%d", seen, after_seen);
	dispatch_release(g);
	free(before);
}

static void check_dispatch_read(char *detail, size_t cap, int *fail)
{
	int fds[2];
	if (pipe(fds) != 0) {
		*fail = 1;
		detail_add(detail, cap, "pipe=fail");
		return;
	}
	dispatch_queue_t q = dispatch_queue_create("c39.read", NULL);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	__block size_t got = 0;
	__block int err = -1;
	char *text = calloc(8, 1);
	dispatch_read(fds[0], 5, q, ^(dispatch_data_t d, int error) {
		err = error;
		got = dispatch_data_get_size(d);
		dispatch_data_apply(d, ^bool(dispatch_data_t r, size_t o,
				const void *buf, size_t len) {
			(void)r; (void)o;
			if (len < 8) memcpy(text, buf, len);
			return true;
		});
		dispatch_semaphore_signal(sema);
	});
	ssize_t w = write(fds[1], "hello", 5);
	int timedout = dispatch_semaphore_wait(sema, dispatch_time(DISPATCH_TIME_NOW,
			5 * NSEC_PER_SEC)) != 0;
	*fail = w != 5 || timedout || err != 0 || got != 5 ||
			strcmp(text, "hello") != 0;
	detail_add(detail, cap, "wrote=%ld err=%d size=%zu text=%s timeout=%d",
			(long)w, err, got, text, timedout);
	free(text);
	dispatch_release(sema);
	dispatch_release(q);
	close(fds[0]);
	close(fds[1]);
}

static void check_once(char *detail, size_t cap, int *fail)
{
	static dispatch_once_t pred;
	_Atomic int *count = calloc(1, sizeof(*count));
	dispatch_apply(8, dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0),
			^(size_t i) {
		(void)i;
		dispatch_once(&pred, ^{ atomic_fetch_add(count, 1); });
	});
	*fail = atomic_load(count) != 1;
	detail_add(detail, cap, "count=%d", atomic_load(count));
	free(count);
}

static void check_lifecycle(char *detail, size_t cap, int *fail)
{
	static int token;
	dispatch_queue_t q = dispatch_queue_create("c39.life", NULL);
	dispatch_set_context(q, &token);
	void *got = dispatch_get_context(q);
	const char *label = dispatch_queue_get_label(q);
	dispatch_retain(q);
	dispatch_release(q);
	*fail = got != &token || strcmp(label, "c39.life") != 0;
	detail_add(detail, cap, "label=%s ctx_ok=%d", label, got == &token);
	dispatch_release(q);
}

static void check_suspend_resume(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c39.susp", NULL);
	dispatch_suspend(q);
	__block int ran = 0;
	for (int i = 0; i < 3; i++) {
		dispatch_async(q, ^{ ran++; });
	}
	int while_suspended = ran;
	dispatch_resume(q);
	dispatch_sync(q, ^{ });
	*fail = while_suspended != 0 || ran != 3;
	detail_add(detail, cap, "while_suspended=%d ran=%d", while_suspended, ran);
	dispatch_release(q);
}

static void check_qos_main(char *detail, size_t cap, int *fail)
{
	(void)fail;
	detail_add(detail, cap, "main=%d self=%d", (int)qos_class_main(),
			(int)qos_class_self());
}

static void check_qos_block(char *detail, size_t cap, int *fail)
{
	dispatch_queue_attr_t attr = dispatch_queue_attr_make_with_qos_class(
			DISPATCH_QUEUE_SERIAL, QOS_CLASS_UTILITY, 0);
	dispatch_queue_t q = dispatch_queue_create("c39.qos", attr);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	__block int cls = 0;
	dispatch_async(q, ^{
		cls = (int)qos_class_self();
		dispatch_semaphore_signal(sema);
	});
	dispatch_semaphore_wait(sema, DISPATCH_TIME_FOREVER);
	*fail = cls != (int)QOS_CLASS_UTILITY;
	detail_add(detail, cap, "utility_block=%d expected=%d", cls,
			(int)QOS_CLASS_UTILITY);
	dispatch_release(sema);
	dispatch_release(q);
}

static void check_qos_global(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_get_global_queue(QOS_CLASS_BACKGROUND, 0);
	dispatch_semaphore_t sema = dispatch_semaphore_create(0);
	__block int cls = 0;
	dispatch_async(q, ^{
		cls = (int)qos_class_self();
		dispatch_semaphore_signal(sema);
	});
	dispatch_semaphore_wait(sema, DISPATCH_TIME_FOREVER);
	*fail = cls != (int)QOS_CLASS_BACKGROUND;
	detail_add(detail, cap, "background_block=%d expected=%d", cls,
			(int)QOS_CLASS_BACKGROUND);
	dispatch_release(sema);
}

static void check_target_queue(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t target = dispatch_queue_create("c39.target", NULL);
	dispatch_queue_t q = dispatch_queue_create_with_target("c39.child",
			DISPATCH_QUEUE_SERIAL, target);
	__block int ran = 0;
	dispatch_sync(q, ^{ ran++; });
	dispatch_queue_t q2 = dispatch_queue_create("c39.retarget", NULL);
	dispatch_set_target_queue(q2, target);
	dispatch_sync(q2, ^{ ran++; });
	*fail = ran != 2;
	detail_add(detail, cap, "ran=%d label=%s", ran, dispatch_queue_get_label(q));
	dispatch_release(q2); dispatch_release(q); dispatch_release(target);
}

static void check_time(char *detail, size_t cap, int *fail)
{
	dispatch_time_t now = dispatch_time(DISPATCH_TIME_NOW, 0);
	dispatch_time_t later = dispatch_time(now, 100 * NSEC_PER_MSEC);
	dispatch_time_t wall = dispatch_walltime(NULL, 0);
	*fail = later <= now || wall == 0;
	detail_add(detail, cap, "later_gt_now=%d wall_nonzero=%d", later > now,
			wall != 0);
}

static void check_source_types(char *detail, size_t cap, int *fail)
{
	dispatch_source_type_t types[] = {
		DISPATCH_SOURCE_TYPE_DATA_ADD, DISPATCH_SOURCE_TYPE_DATA_OR,
		DISPATCH_SOURCE_TYPE_DATA_REPLACE, DISPATCH_SOURCE_TYPE_MACH_SEND,
		DISPATCH_SOURCE_TYPE_MACH_RECV, DISPATCH_SOURCE_TYPE_PROC,
		DISPATCH_SOURCE_TYPE_READ, DISPATCH_SOURCE_TYPE_SIGNAL,
		DISPATCH_SOURCE_TYPE_TIMER, DISPATCH_SOURCE_TYPE_VNODE,
		DISPATCH_SOURCE_TYPE_WRITE,
	};
	int present = 0;
	for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
		if (types[i]) present++;
	}
	*fail = present != (int)(sizeof(types) / sizeof(types[0]));
	detail_add(detail, cap, "present=%d/%zu", present,
			sizeof(types) / sizeof(types[0]));
}

static void check_symbol_presence(char *detail, size_t cap, int *fail)
{
	const char *names[] = {
		"os_workgroup_create", "os_workgroup_join", "os_workgroup_leave",
		"os_workgroup_cancel", "os_workgroup_testcancel",
		"os_workgroup_max_parallel_threads",
		"os_eventlink_create", "os_eventlink_signal",
		"os_eventlink_signal_and_wait", "os_eventlink_wait_until",
		"voucher_adopt", "voucher_get_current", "voucher_release",
		"_dispatch_log", "_dispatch_source_type_exclaves_notification",
		"_os_object_alloc_bridged",
	};
	int present = 0;
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		if (dlsym(RTLD_DEFAULT, names[i])) {
			present++;
		} else {
			detail_add(detail, cap, "missing=%s ", names[i]);
		}
	}
	*fail = 0;
	detail_add(detail, cap, "present=%d/%zu", present,
			sizeof(names) / sizeof(names[0]));
}

static void check_sync_reentrancy(char *detail, size_t cap, int *fail)
{
	(void)detail; (void)cap; (void)fail;
	dispatch_queue_t q = dispatch_queue_create("c39.reent", NULL);
	dispatch_sync(q, ^{
		dispatch_sync(q, ^{ });
	});
}

int main(void)
{
	run_check("serial_order", check_serial_order);
	run_check("async_and_wait", check_async_and_wait);
	run_check("concurrent_count", check_concurrent_count);
	run_check("apply_sum", check_apply_sum);
	run_check("after_order", check_after_order);
	run_check("timer_source", check_timer_source);
	run_check("semaphore", check_semaphore);
	run_check("group_notify", check_group_notify);
	run_check("group_wait", check_group_wait);
	run_check("fd_source", check_fd_source);
	run_check("data_concat", check_data_concat);
	run_check("data_destructor", check_data_destructor);
	run_check("data_empty", check_data_empty);
	run_check("data_map", check_data_map);
	run_check("data_subrange", check_data_subrange);
	run_check("group_enter_leave", check_group_enter_leave);
	run_check("data_source", check_data_source);
	run_check("barrier", check_barrier);
	run_check("dispatch_read", check_dispatch_read);
	run_check("once", check_once);
	run_check("lifecycle", check_lifecycle);
	run_check("suspend_resume", check_suspend_resume);
	run_check("qos_main", check_qos_main);
	run_check("qos_block", check_qos_block);
	run_check("qos_global", check_qos_global);
	run_check("target_queue", check_target_queue);
	run_check("time", check_time);
	run_check("source_types", check_source_types);
	run_check("symbol_presence", check_symbol_presence);
	run_check("sync_reentrancy", check_sync_reentrancy);
	printf("C39-END\n");
	return 0;
}
