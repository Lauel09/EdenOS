// SPDX-License-Identifier: MPL-2.0
// C76 differential probe: core libdispatch surface - queue attributes and
// labels, sync/async ordering, target-queue hierarchy, barriers on
// concurrent queues, after/group/semaphore, source timer/signal/read/write
// lifecycle with cancel handlers and data, dispatch_data, apply/once, QoS
// mapping, dispatch_io and the exported OS_* class names. Each check runs in
// a forked child with an alarm so a host-trapping call cannot take down the
// run. Output is deterministic: C76 <id> PASS|FAIL|CRASH|TIMEOUT <detail>;
// C76x lines are tracked expected differences filtered by the gate.

#include <dispatch/dispatch.h>
#include <errno.h>
#include <objc/runtime.h>
#include <poll.h>
#include <pthread/qos.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#if __has_include(<os/workgroup_parallel.h>)
#include <os/workgroup_parallel.h>
#else
extern void *os_workgroup_parallel_create(const char *name, void *attr);
#endif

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
		printf("C76 %s CRASH pipe\n", name);
		return;
	}
	pid_t pid = fork();
	if (pid == 0) {
		close(fds[0]);
		alarm(5);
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
	int pr = poll(&pfd, 1, 5000);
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
		printf("%s %s TIMEOUT\n", is_xfail(name) ? "C76x" : "C76", name);
		return;
	}
	waitpid(pid, &st, 0);
	buf[used] = '\0';
	if (used == 0) {
		printf("%s %s CRASH\n", is_xfail(name) ? "C76x" : "C76", name);
		return;
	}
	printf("%s %s %s\n", is_xfail(name) ? "C76x" : "C76", name, buf);
}

#pragma mark checks

static void check_queue_labels(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_queue_t serial = dispatch_queue_create("c76.serial", NULL);
	dispatch_queue_t conc = dispatch_queue_create("c76.concurrent",
			DISPATCH_QUEUE_CONCURRENT);
	dispatch_queue_t glob = dispatch_get_global_queue(QOS_CLASS_UTILITY, 0);
	dispatch_queue_t mainq = dispatch_get_main_queue();
	dispatch_queue_attr_t attr = dispatch_queue_attr_make_with_qos_class(
			DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INITIATED, -3);
	dispatch_queue_t qi = dispatch_queue_create("c76.qi", attr);
	int rel = -99;
	qos_class_t qc = dispatch_queue_get_qos_class(qi, &rel);
	*fail = strcmp(dispatch_queue_get_label(serial), "c76.serial") != 0 ||
			strcmp(dispatch_queue_get_label(conc), "c76.concurrent") != 0 ||
			strcmp(dispatch_queue_get_label(mainq), "com.apple.main-thread") != 0 ||
			strcmp(dispatch_queue_get_label(glob),
					"com.apple.root.utility-qos") != 0 ||
			mainq != dispatch_get_main_queue() || (int)qc != (int)QOS_CLASS_USER_INITIATED ||
			rel != -3;
	detail_add(detail, cap, "serial=%s conc=%s global=%s main=%s qos=%d rel=%d",
			dispatch_queue_get_label(serial),
			dispatch_queue_get_label(conc),
			dispatch_queue_get_label(glob),
			dispatch_queue_get_label(mainq), (int)qc, rel);
	dispatch_release(qi);
	dispatch_release(conc);
	dispatch_release(serial);
}

static void check_sync_async_order(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_queue_create("c76.order", NULL);
	char *order = calloc(1, 8);
	dispatch_async(q, ^{ strcat(order, "a"); });
	dispatch_async(q, ^{ strcat(order, "b"); });
	dispatch_sync(q, ^{ strcat(order, "c"); });
	dispatch_sync(q, ^{});
	*fail = strcmp(order, "abc") != 0;
	detail_add(detail, cap, "order=%s", order);
	free(order);
	dispatch_release(q);
}

static void check_target_specific(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	static int key;
	dispatch_queue_t q1 = dispatch_queue_create("c76.q1", NULL);
	dispatch_queue_t q2 = dispatch_queue_create("c76.q2", NULL);
	dispatch_queue_set_specific(q1, &key, (void *)0x76, NULL);
	dispatch_set_target_queue(q2, q1);
	__block void *seen2 = NULL, *seen1 = NULL, *own = NULL;
	dispatch_sync(q2, ^{
		seen2 = dispatch_get_specific(&key);
		own = dispatch_queue_get_specific(q2, &key);
	});
	dispatch_sync(q1, ^{ seen1 = dispatch_get_specific(&key); });
	*fail = seen2 != (void *)0x76 || seen1 != (void *)0x76 || own != NULL;
	detail_add(detail, cap, "via_target=%ld via_self=%ld q2_own=%ld",
			(long)seen2, (long)seen1, (long)own);
	dispatch_release(q2);
	dispatch_release(q1);
}

static void check_barrier_concurrent(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_queue_create("c76.bar",
			DISPATCH_QUEUE_CONCURRENT);
	dispatch_group_t g = dispatch_group_create();
	__block _Atomic int inflight = 0;
	__block _Atomic int barrier_alone = 0;
	__block _Atomic int after_seen = 0;
	for (int i = 0; i < 2; i++) {
		dispatch_group_async(g, q, ^{
			atomic_fetch_add(&inflight, 1);
			usleep(20000);
			atomic_fetch_sub(&inflight, 1);
		});
	}
	dispatch_barrier_async(q, ^{
		atomic_store(&barrier_alone, atomic_load(&inflight) == 0);
	});
	for (int i = 0; i < 2; i++) {
		dispatch_group_async(g, q, ^{
			if (atomic_load(&barrier_alone)) atomic_fetch_add(&after_seen, 1);
		});
	}
	dispatch_group_wait(g, ms_from_now(3000));
	*fail = !atomic_load(&barrier_alone) || atomic_load(&after_seen) != 2;
	detail_add(detail, cap, "barrier_alone=%d after=%d",
			atomic_load(&barrier_alone), atomic_load(&after_seen));
	dispatch_release(g);
	dispatch_release(q);
}

static void check_after(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_queue_create("c76.after", NULL);
	dispatch_semaphore_t s = dispatch_semaphore_create(0);
	uint64_t t0 = now_ms();
	__block uint64_t ran_at = 0;
	dispatch_after(ms_from_now(25), q, ^{
		ran_at = now_ms();
		dispatch_semaphore_signal(s);
	});
	int to = dispatch_semaphore_wait(s, ms_from_now(3000)) != 0;
	uint64_t delta = ran_at ? ran_at - t0 : 0;
	*fail = to || delta < 15;
	detail_add(detail, cap, "ran=%d late=%d timeout=%d",
			ran_at != 0, delta >= 15, to);
	dispatch_release(s);
	dispatch_release(q);
}

static void check_group(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_group_t g = dispatch_group_create();
	dispatch_queue_t q = dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);
	dispatch_semaphore_t s = dispatch_semaphore_create(0);
	__block _Atomic int ran = 0;
	dispatch_group_async(g, q, ^{ atomic_fetch_add(&ran, 1); });
	dispatch_group_async(g, q, ^{ atomic_fetch_add(&ran, 1); });
	long w = dispatch_group_wait(g, ms_from_now(3000));
	dispatch_group_notify(g, q, ^{ dispatch_semaphore_signal(s); });
	int nto = dispatch_semaphore_wait(s, ms_from_now(3000)) != 0;
	dispatch_group_t empty = dispatch_group_create();
	long ew = dispatch_group_wait(empty, DISPATCH_TIME_NOW);
	*fail = w != 0 || nto || ew != 0 || atomic_load(&ran) != 2;
	detail_add(detail, cap, "wait=%ld notify_timeout=%d empty=%ld ran=%d",
			w, nto, ew, atomic_load(&ran));
	dispatch_release(empty);
	dispatch_release(s);
	dispatch_release(g);
}

static void check_semaphore(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_semaphore_t s = dispatch_semaphore_create(2);
	long w1 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	long w2 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	long w3 = dispatch_semaphore_wait(s, ms_from_now(20));
	long sig = dispatch_semaphore_signal(s);
	long w4 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	*fail = w1 != 0 || w2 != 0 || w3 == 0 || sig != 0 || w4 != 0;
	detail_add(detail, cap, "wait=%ld,%ld third_nonzero=%d sig=%ld drain=%ld",
			w1, w2, w3 != 0, sig, w4);
	// The host traps on release after a timed-out wait; the child exits.
}

static void check_source_timer(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	dispatch_queue_t q = dispatch_queue_create("c76.timer", NULL);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,
			0, 0, q);
	__block int events = 0, cancelled = 0;
	dispatch_source_set_timer(src, DISPATCH_TIME_NOW, 10ull * NSEC_PER_MSEC, 0);
	dispatch_source_set_event_handler(src, ^{
		if (++events >= 2) dispatch_source_cancel(src);
	});
	dispatch_source_set_cancel_handler(src, ^{
		cancelled = 1;
		dispatch_semaphore_signal(done);
	});
	dispatch_resume(src);
	int to = dispatch_semaphore_wait(done, ms_from_now(3000)) != 0;
	*fail = to || events < 2 || !cancelled;
	detail_add(detail, cap, "events=%d cancelled=%d timeout=%d",
			events, cancelled, to);
	dispatch_release(src);
	dispatch_release(done);
	dispatch_release(q);
}

static void check_source_signal(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	sigset_t sigset;
	sigemptyset(&sigset);
	sigaddset(&sigset, SIGUSR1);
	sigprocmask(SIG_BLOCK, &sigset, NULL);
	dispatch_queue_t q = dispatch_queue_create("c76.sig", NULL);
	dispatch_semaphore_t ev = dispatch_semaphore_create(0);
	dispatch_semaphore_t reg = dispatch_semaphore_create(0);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL,
			SIGUSR1, 0, q);
	__block int hits = 0;
	dispatch_source_set_registration_handler(src, ^{
		dispatch_semaphore_signal(reg);
	});
	dispatch_source_set_event_handler(src, ^{
		hits++;
		dispatch_semaphore_signal(ev);
	});
	dispatch_resume(src);
	dispatch_semaphore_wait(reg, ms_from_now(3000));
	kill(getpid(), SIGUSR1);
	int to = dispatch_semaphore_wait(ev, ms_from_now(3000)) != 0;
	dispatch_source_cancel(src);
	*fail = to || hits != 1;
	detail_add(detail, cap, "hits=%d timeout=%d", hits, to);
	dispatch_release(src);
	dispatch_release(ev);
	dispatch_release(reg);
	dispatch_release(q);
}

static void check_source_read(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	int p[2];
	if (pipe(p) != 0) {
		*fail = 1;
		detail_add(detail, cap, "pipe=fail");
		return;
	}
	dispatch_queue_t q = dispatch_queue_create("c76.rd", NULL);
	int rfd = p[0];
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ,
			(uintptr_t)rfd, 0, q);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	char *buf = calloc(1, 8);
	__block ssize_t got = 0;
	__block int cancelled = 0;
	dispatch_source_set_event_handler(src, ^{
		got = read(rfd, buf, 7);
		dispatch_source_cancel(src);
	});
	dispatch_source_set_cancel_handler(src, ^{
		cancelled = 1;
		dispatch_semaphore_signal(done);
	});
	dispatch_resume(src);
	ssize_t wr = write(p[1], "abc", 3);
	int to = dispatch_semaphore_wait(done, ms_from_now(3000)) != 0;
	*fail = to || wr != 3 || got != 3 || memcmp(buf, "abc", 3) != 0 ||
			!cancelled;
	detail_add(detail, cap, "read=%ld text=%s cancelled=%d timeout=%d",
			(long)got, buf, cancelled, to);
	dispatch_release(src);
	dispatch_release(done);
	dispatch_release(q);
	close(p[0]);
	close(p[1]);
}

static void check_source_write(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	int p[2];
	if (pipe(p) != 0) {
		*fail = 1;
		detail_add(detail, cap, "pipe=fail");
		return;
	}
	dispatch_queue_t q = dispatch_queue_create("c76.wr", NULL);
	int wfd = p[1];
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_WRITE,
			(uintptr_t)wfd, 0, q);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	dispatch_source_set_event_handler(src, ^{
		ssize_t n = write(wfd, "bye", 3);
		dispatch_source_cancel(src);
		(void)n;
	});
	dispatch_source_set_cancel_handler(src, ^{
		dispatch_semaphore_signal(done);
	});
	dispatch_resume(src);
	int to = dispatch_semaphore_wait(done, ms_from_now(3000)) != 0;
	char buf[8] = "";
	ssize_t got = read(p[0], buf, sizeof(buf) - 1);
	*fail = to || got != 3 || memcmp(buf, "bye", 3) != 0;
	detail_add(detail, cap, "read=%ld text=%s timeout=%d", (long)got, buf, to);
	dispatch_release(src);
	dispatch_release(done);
	dispatch_release(q);
	close(p[0]);
	close(p[1]);
}

static void check_data(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	const char a[] = "ab", b[] = "cd";
	dispatch_data_t d1 = dispatch_data_create(a, 2, NULL,
			DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t d2 = dispatch_data_create(b, 2, NULL,
			DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t cat = dispatch_data_create_concat(d1, d2);
	__block size_t sum = 0;
	dispatch_data_apply(cat, ^bool(dispatch_data_t rg, size_t off,
			const void *buf, size_t len) {
		(void)rg; (void)off; (void)buf;
		sum += len;
		return true;
	});
	dispatch_data_t app = dispatch_data_create_concat(cat,
			dispatch_data_create("ef", 2, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT));
	size_t size = dispatch_data_get_size(app);
	const void *flat = NULL;
	size_t flatsize = 0;
	dispatch_data_t flatd = dispatch_data_create_map(app, &flat, &flatsize);
	int content = flat && flatsize == 6 && memcmp(flat, "abcdef", 6) == 0;
	const void *map = NULL;
	size_t mapsize = 0;
	dispatch_data_t mapd = dispatch_data_create_map(cat, &map, &mapsize);
	int mapok = map && mapsize == 4 && memcmp(map, "abcd", 4) == 0;
	*fail = sum != 4 || size != 6 || !content || !mapok;
	detail_add(detail, cap, "iterate=%zu size=%zu flat=%d map=%d",
			sum, size, content, mapok);
	dispatch_release(mapd);
	dispatch_release(flatd);
	dispatch_release(app);
	dispatch_release(cat);
	dispatch_release(d2);
	dispatch_release(d1);
}

static void check_apply_once(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	__block _Atomic int applied = 0;
	dispatch_queue_t q = dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);
	dispatch_apply(16, q, ^(size_t i) {
		(void)i;
		atomic_fetch_add(&applied, 1);
	});
	static dispatch_once_t once;
	__block _Atomic int once_ran = 0;
	dispatch_apply(16, q, ^(size_t i) {
		(void)i;
		dispatch_once(&once, ^{ atomic_fetch_add(&once_ran, 1); });
	});
	*fail = atomic_load(&applied) != 16 || atomic_load(&once_ran) != 1;
	detail_add(detail, cap, "applied=%d once=%d",
			atomic_load(&applied), atomic_load(&once_ran));
}

static void check_classes(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	const char *names[] = {
		"OS_dispatch_queue_serial_executor", "OS_os_eventlink",
		"OS_os_workgroup", "OS_os_workgroup_interval",
		"OS_os_workgroup_parallel",
	};
	int present = 0;
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		if (objc_getClass(names[i])) present++;
	}
	void *wg = os_workgroup_parallel_create("c76.wg", NULL);
	const char *wgcls = wg ? object_getClassName((id)wg) : "NULL";
	int wgok = wg && strcmp(wgcls, "OS_os_workgroup_parallel") == 0;
	*fail = present != 5 || !wgok;
	detail_add(detail, cap, "present=%d/5 workgroup=%s", present, wgcls);
}

static void check_io(char *detail, size_t cap, int *fail, int fd)
{
	(void)fd;
	int sv[2];
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
		*fail = 1;
		detail_add(detail, cap, "socketpair=fail");
		return;
	}
	dispatch_queue_t q = dispatch_queue_create("c76.io", NULL);
	dispatch_semaphore_t wr_done = dispatch_semaphore_create(0);
	dispatch_semaphore_t rd_done = dispatch_semaphore_create(0);
	__block int cleanup = 0;
	dispatch_io_t io_w = dispatch_io_create(DISPATCH_IO_STREAM, sv[0], q, ^(int err) {
		(void)err;
		cleanup++;
	});
	dispatch_io_t io_r = dispatch_io_create(DISPATCH_IO_STREAM, sv[1], q, ^(int err) {
		(void)err;
		cleanup++;
	});
	char *got = calloc(1, 8);
	__block size_t rdbytes = 0;
	__block int rd_err = -1, wr_err = -1;
	dispatch_io_read(io_r, 0, 5, q, ^(bool done, dispatch_data_t d, int err) {
		if (d) {
			const void *buf = NULL;
			size_t len = 0;
			dispatch_data_t m = dispatch_data_create_map(d, &buf, &len);
			if (m && len <= 7 - rdbytes) {
				memcpy(got + rdbytes, buf, len);
				rdbytes += len;
			}
			(void)m;
		}
		if (done) {
			rd_err = err;
			dispatch_semaphore_signal(rd_done);
		}
	});
	dispatch_io_write(io_w, 0, dispatch_data_create("hello", 5, NULL,
			DISPATCH_DATA_DESTRUCTOR_DEFAULT), q,
			^(bool done, dispatch_data_t d, int err) {
		(void)d;
		if (done) {
			wr_err = err;
			dispatch_semaphore_signal(wr_done);
		}
	});
	int wto = dispatch_semaphore_wait(wr_done, ms_from_now(3000)) != 0;
	int rto = dispatch_semaphore_wait(rd_done, ms_from_now(3000)) != 0;
	dispatch_io_close(io_w, 0);
	dispatch_io_close(io_r, 0);
	for (int i = 0; i < 100 && cleanup != 2; i++) {
		dispatch_sync(q, ^{});
		usleep(1000);
	}
	*fail = wto || rto || wr_err != 0 || rd_err != 0 || rdbytes != 5 ||
			memcmp(got, "hello", 5) != 0 || cleanup != 2;
	detail_add(detail, cap, "wr_err=%d rd_err=%d bytes=%zu text=%s cleanup=%d",
			wr_err, rd_err, rdbytes, got, cleanup);
	dispatch_release(wr_done);
	dispatch_release(rd_done);
	dispatch_release(q);
	close(sv[0]);
	close(sv[1]);
}

int main(void)
{
	run_check("queue_labels", check_queue_labels);
	run_check("sync_async_order", check_sync_async_order);
	run_check("target_specific", check_target_specific);
	run_check("barrier_concurrent", check_barrier_concurrent);
	run_check("after", check_after);
	run_check("group", check_group);
	run_check("semaphore", check_semaphore);
	run_check("source_timer", check_source_timer);
	run_check("source_signal", check_source_signal);
	run_check("source_read", check_source_read);
	run_check("source_write", check_source_write);
	run_check("data", check_data);
	run_check("apply_once", check_apply_once);
	run_check("classes", check_classes);
	run_check("io", check_io);
	printf("C76-END\n");
	return 0;
}
