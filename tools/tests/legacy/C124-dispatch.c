// SPDX-License-Identifier: MPL-2.0
// C124 differential probe: libdispatch extended-object surface - dispatch_io
// (path/fd/with_io channels, low/high water, interval, barrier, descriptor),
// dispatch_workloop (inactive + setters + serialization), sources (proc exit,
// vnode write/delete, data add/or/replace, cancel), blocks (QoS class,
// perform, cancel) and queue facilities (finalizer, assert_queue family,
// current queue, barrier_async_and_wait). Each check runs in a forked child
// with an alarm; output is deterministic: C124 <id> PASS|FAIL|CRASH|TIMEOUT
// <detail>. C124x lines are tracked expected differences filtered by the gate.

#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread/qos.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

// Public macOS SDK declarations the ravynOS SDK predates (task_get_current_queue
// era); repeated verbatim from the macOS SDK queue.h. Probe asset only.
extern void dispatch_set_finalizer_f(dispatch_object_t object,
		dispatch_function_t finalizer);
extern dispatch_queue_t dispatch_get_current_queue(void);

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

typedef void (*check_fn)(char *detail, size_t cap, int *fail);

static void run_check(const char *name, check_fn fn)
{
	int fds[2];
	if (pipe(fds) != 0) {
		printf("C124 %s CRASH pipe\n", name);
		return;
	}
	pid_t pid = fork();
	if (pid == 0) {
		close(fds[0]);
		int devnull = open("/dev/null", O_WRONLY);
		if (devnull >= 0) dup2(devnull, STDERR_FILENO);
		alarm(5);
		char detail[512] = "";
		int fail = 0;
		fn(detail, sizeof(detail), &fail);
		char line[600];
		int n = snprintf(line, sizeof(line), "%s %s",
				fail ? "FAIL" : "PASS", detail);
		if (n > 0) (void)!write(fds[1], line, (size_t)n);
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
		printf("C124 %s TIMEOUT\n", name);
		return;
	}
	waitpid(pid, &st, 0);
	buf[used] = '\0';
	if (used == 0) {
		printf("C124 %s CRASH\n", name);
		return;
	}
	printf("C124 %s %s\n", name, buf);
}

#pragma mark helpers

static int write_file(const char *path, const char *data, size_t len)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd < 0) return -1;
	ssize_t n = write(fd, data, len);
	close(fd);
	return n == (ssize_t)len ? 0 : -1;
}

static int read_file(const char *path, char *buf, size_t cap)
{
	int fd = open(path, O_RDONLY);
	if (fd < 0) return -1;
	size_t used = 0;
	for (;;) {
		ssize_t n = read(fd, buf + used, cap - 1 - used);
		if (n <= 0) break;
		used += (size_t)n;
		if (used >= cap - 1) break;
	}
	close(fd);
	buf[used] = '\0';
	return (int)used;
}

static char tmpdir_path[128];

static const char *tmp_path(const char *name)
{
	static char buf[256];
	snprintf(buf, sizeof(buf), "%s/%s", tmpdir_path, name);
	return buf;
}

#pragma mark io checks

static void check_io_path_read(char *detail, size_t cap, int *fail)
{
	const char *path = tmp_path("io-read.txt");
	write_file(path, "abcdefghijklmnopqrstuvwxyz", 26);
	dispatch_queue_t q = dispatch_queue_create("c124.io", NULL);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int total = 0, maxchunk = 0, matches = 1;
	__block struct { char s[64]; } got;
	got.s[0] = '\0';
	dispatch_io_t ch = dispatch_io_create_with_path(DISPATCH_IO_RANDOM,
			path, O_RDONLY, 0, q, ^(int err) {
		(void)err;
	});
	dispatch_io_set_low_water(ch, 4);
	dispatch_io_set_high_water(ch, 8);
	dispatch_io_read(ch, 0, 26, q, ^(bool done_read, dispatch_data_t data, int error) {
		if (data) {
			size_t len = dispatch_data_get_size(data);
			dispatch_data_apply(data, ^bool(dispatch_data_t d, size_t off, const void *buf, size_t sz) {
				(void)d; (void)off;
				if (total + (int)sz < (int)sizeof(got.s) - 1) {
					memcpy(got.s + total, buf, sz);
				}
				total += (int)sz;
				return true;
			});
			if ((int)len > maxchunk) maxchunk = (int)len;
		}
		if (error) matches = -1;
		if (done_read) dispatch_semaphore_signal(done);
	});
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	got.s[total < (int)sizeof(got.s) ? total : (int)sizeof(got.s) - 1] = '\0';
	matches = matches == 1 && strcmp(got.s, "abcdefghijklmnopqrstuvwxyz") == 0;
	dispatch_io_close(ch, 0);
	dispatch_release(ch);
	dispatch_release(q);
	*fail = waited != 0 || total != 26 || !matches || maxchunk > 8;
	detail_add(detail, cap, "total=%d match=%d maxchunk_le_high=%d wait=%ld",
			total, matches, maxchunk <= 8, waited);
}

static void check_io_write_low_water(char *detail, size_t cap, int *fail)
{
	int fds[2];
	if (pipe(fds) != 0) { *fail = 1; return; }
	dispatch_queue_t q = dispatch_queue_create("c124.iow", NULL);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int written = 0, calls = 0, err = 0;
	dispatch_io_t ch = dispatch_io_create(DISPATCH_IO_STREAM, fds[1], q, ^(int error) {
		(void)error;
	});
	dispatch_io_set_low_water(ch, 16);
	dispatch_io_set_high_water(ch, 32);
	dispatch_data_t data = dispatch_data_create("hello", 5, q, NULL);
	dispatch_io_write(ch, 0, data, q, ^(bool done_write, dispatch_data_t rem, int error) {
		calls++;
		if (done_write) written = 5 - (rem ? (int)dispatch_data_get_size(rem) : 0);
		if (error) err = error;
		if (done_write) dispatch_semaphore_signal(done);
	});
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	dispatch_io_close(ch, 0);
	char buf[8] = "";
	ssize_t n = read(fds[0], buf, 5);
	close(fds[0]);
	dispatch_release(ch);
	dispatch_release(q);
	*fail = waited != 0 || err != 0 || written != 5 || n != 5 || memcmp(buf, "hello", 5) != 0;
	detail_add(detail, cap, "written=%d calls=%d err=%d read=%d match=%d wait=%ld",
			written, calls, err, (int)n, n == 5 && memcmp(buf, "hello", 5) == 0, waited);
}

static void check_io_barrier(char *detail, size_t cap, int *fail)
{
	const char *path = tmp_path("io-barrier.txt");
	int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
	if (fd < 0) { *fail = 1; return; }
	dispatch_queue_t q = dispatch_queue_create("c124.iob", NULL);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int seen_at_barrier = -1;
	dispatch_io_t ch = dispatch_io_create(DISPATCH_IO_STREAM, fd, q, ^(int error) {
		(void)error;
	});
	dispatch_data_t a = dispatch_data_create("AAAA", 4, q, NULL);
	dispatch_data_t b = dispatch_data_create("BBBB", 4, q, NULL);
	dispatch_io_write(ch, 0, a, q, ^(bool done_write, dispatch_data_t rem, int error) {
		(void)done_write; (void)rem; (void)error;
	});
	dispatch_io_barrier(ch, ^{
		char buf[8] = "";
		ssize_t n = pread(fd, buf, sizeof(buf), 0);
		seen_at_barrier = (int)n;
	});
	dispatch_io_write(ch, 4, b, q, ^(bool d2, dispatch_data_t r2, int e2) {
		(void)r2; (void)e2;
		if (d2) dispatch_semaphore_signal(done);
	});
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	dispatch_io_close(ch, 0);
	dispatch_release(ch);
	dispatch_release(q);
	char buf[16] = "";
	int n = read_file(path, buf, sizeof(buf));
	*fail = waited != 0 || seen_at_barrier != 4 || n != 8 || strcmp(buf, "AAAABBBB") != 0;
	detail_add(detail, cap, "seen_at_barrier=%d len=%d match=%d wait=%ld",
			seen_at_barrier, n, n == 8 && strcmp(buf, "AAAABBBB") == 0, waited);
}

static void check_io_descriptor(char *detail, size_t cap, int *fail)
{
	const char *path = tmp_path("io-desc.txt");
	write_file(path, "xyz", 3);
	int fd = open(path, O_RDONLY);
	dispatch_queue_t q = dispatch_queue_create("c124.iod", NULL);
	dispatch_io_t ch = dispatch_io_create(DISPATCH_IO_STREAM, fd, q, ^(int error) {
		(void)error;
	});
	int got = dispatch_io_get_descriptor(ch);
	int flags = fcntl(got, F_GETFD);
	dispatch_io_close(ch, 0);
	dispatch_release(ch);
	dispatch_release(q);
	close(fd);
	*fail = got < 0 || flags < 0;
	detail_add(detail, cap, "fd_valid=%d nonblock_ok=%d", got >= 0, flags >= 0);
}

static void check_io_with_io(char *detail, size_t cap, int *fail)
{
	const char *path = tmp_path("io-with-io.txt");
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd < 0) { *fail = 1; return; }
	dispatch_queue_t q = dispatch_queue_create("c124.iowi", NULL);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int inner_err = 0;
	dispatch_io_t outer = dispatch_io_create(DISPATCH_IO_STREAM, fd, q, ^(int error) {
		(void)error;
	});
	dispatch_io_t ch = dispatch_io_create_with_io(DISPATCH_IO_STREAM, outer, q,
			^(int error) { inner_err = error; });
	dispatch_data_t data = dispatch_data_create("withio", 6, q, NULL);
	dispatch_io_write(ch, 0, data, q, ^(bool done_write, dispatch_data_t rem, int error) {
		(void)rem; (void)error;
		if (done_write) dispatch_semaphore_signal(done);
	});
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	dispatch_io_close(ch, 0);
	dispatch_io_close(outer, 0);
	dispatch_release(ch);
	dispatch_release(outer);
	dispatch_release(q);
	char buf[16] = "";
	int n = read_file(path, buf, sizeof(buf));
	*fail = waited != 0 || inner_err != 0 || n != 6 || strcmp(buf, "withio") != 0;
	detail_add(detail, cap, "len=%d match=%d inner_err=%d wait=%ld",
			n, n == 6 && strcmp(buf, "withio") == 0, inner_err, waited);
}

static void check_io_interval(char *detail, size_t cap, int *fail)
{
	const char *path = tmp_path("io-interval.txt");
	write_file(path, "0123456789", 10);
	dispatch_queue_t q = dispatch_queue_create("c124.ioi", NULL);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int total = 0;
	dispatch_io_t ch = dispatch_io_create_with_path(DISPATCH_IO_RANDOM,
			path, O_RDONLY, 0, q, ^(int err) { (void)err; });
	dispatch_io_set_interval(ch, 1 * NSEC_PER_MSEC, 0);
	dispatch_io_read(ch, 0, 10, q, ^(bool done_read, dispatch_data_t data, int error) {
		(void)error;
		if (data) total += (int)dispatch_data_get_size(data);
		if (done_read) dispatch_semaphore_signal(done);
	});
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	dispatch_io_close(ch, 0);
	dispatch_release(ch);
	dispatch_release(q);
	*fail = waited != 0 || total != 10;
	detail_add(detail, cap, "total=%d wait=%ld", total, waited);
}

#pragma mark workloop checks

static void check_wl_inactive(char *detail, size_t cap, int *fail)
{
	dispatch_workloop_t wl = dispatch_workloop_create_inactive("c124.wl");
	dispatch_workloop_set_autorelease_frequency(wl,
			DISPATCH_AUTORELEASE_FREQUENCY_NEVER);
	dispatch_activate(wl);
	__block struct { char s[8]; } order;
	order.s[0] = '\0';
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	dispatch_async(wl, ^{ strcat(order.s, "1"); });
	dispatch_async(wl, ^{ strcat(order.s, "2"); });
	dispatch_async(wl, ^{ strcat(order.s, "3"); dispatch_semaphore_signal(done); });
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	int match = strcmp(order.s, "123") == 0 && waited == 0;
	int label_ok = strcmp(dispatch_queue_get_label(wl), "c124.wl") == 0;
	dispatch_release(wl);
	*fail = !match || !label_ok;
	detail_add(detail, cap, "order=%s label=%d", order.s, label_ok);
}

static void check_wl_active(char *detail, size_t cap, int *fail)
{
	dispatch_workloop_t wl = dispatch_workloop_create("c124.wl2");
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int ran = 0;
	dispatch_async(wl, ^{ ran = 1; dispatch_semaphore_signal(done); });
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	dispatch_release(wl);
	*fail = waited != 0 || ran != 1;
	detail_add(detail, cap, "ran=%d wait=%ld", ran, waited);
}

static void check_wl_serial(char *detail, size_t cap, int *fail)
{
	dispatch_workloop_t wl = dispatch_workloop_create("c124.wl3");
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	static _Atomic int inside;
	atomic_store(&inside, 0);
	dispatch_async(wl, ^{
		atomic_store(&inside, 1);
		usleep(20000);
	});
	__block int observed = -1;
	dispatch_async(wl, ^{
		observed = atomic_load(&inside);
		dispatch_semaphore_signal(done);
	});
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	dispatch_release(wl);
	*fail = waited != 0 || observed != 1;
	detail_add(detail, cap, "overlap_observed=%d wait=%ld", observed, waited);
}

#pragma mark source checks

static void check_src_proc(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c124.proc", NULL);
	pid_t pid = fork();
	if (pid == 0) _exit(7);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_PROC,
			(uintptr_t)pid, DISPATCH_PROC_EXIT, q);
	if (!src) { *fail = 1; dispatch_release(q); return; }
	__block int fired = 0;
	__block unsigned long data = 0;
	dispatch_source_set_event_handler(src, ^{
		fired = 1;
		data = dispatch_source_get_data(src);
		dispatch_source_cancel(src);
	});
	dispatch_source_set_cancel_handler(src, ^{
		dispatch_semaphore_signal(dispatch_get_context(src));
	});
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	dispatch_set_context(src, done);
	dispatch_activate(src);
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	int status = 0;
	waitpid(pid, &status, 0);
	int handle_ok = dispatch_source_get_handle(src) == (uintptr_t)pid;
	int tc = dispatch_source_testcancel(src) != 0;
	dispatch_release(src);
	dispatch_release(q);
	*fail = waited != 0 || fired != 1 || !tc || !handle_ok;
	detail_add(detail, cap, "fired=%d data=0x%lx handle=%d testcancel=%d wait=%ld",
			fired, data, handle_ok, tc, waited);
}

static void check_src_vnode(char *detail, size_t cap, int *fail)
{
	const char *path = tmp_path("vnode.txt");
	write_file(path, "a", 1);
	int fd = open(path, O_RDONLY);
	if (fd < 0) { *fail = 1; return; }
	dispatch_queue_t q = dispatch_queue_create("c124.vnode", NULL);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_VNODE,
			(uintptr_t)fd, DISPATCH_VNODE_WRITE | DISPATCH_VNODE_DELETE, q);
	if (!src) { *fail = 1; close(fd); dispatch_release(q); return; }
	__block unsigned long data = 0;
	__block int fired = 0;
	dispatch_source_set_event_handler(src, ^{
		fired = 1;
		data = dispatch_source_get_data(src);
		dispatch_source_cancel(src);
	});
	dispatch_source_set_cancel_handler(src, ^{
		dispatch_semaphore_signal(dispatch_get_context(src) ?: NULL);
	});
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	dispatch_set_context(src, done);
	dispatch_activate(src);
	write_file(path, "b", 1);
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	int tc = dispatch_source_testcancel(src) != 0;
	dispatch_release(src);
	close(fd);
	dispatch_release(q);
	*fail = waited != 0 || fired != 1 || !(data & DISPATCH_VNODE_WRITE) || !tc;
	detail_add(detail, cap, "fired=%d write_bit=%d testcancel=%d wait=%ld",
			fired, (data & DISPATCH_VNODE_WRITE) != 0, tc, waited);
}

static void check_src_data_add(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c124.dadd", NULL);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_DATA_ADD,
			0, 0, q);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block unsigned long total = 0;
	dispatch_source_set_event_handler(src, ^{
		total += dispatch_source_get_data(src);
		if (total >= 7) dispatch_semaphore_signal(done);
	});
	dispatch_activate(src);
	dispatch_source_merge_data(src, 3);
	dispatch_source_merge_data(src, 4);
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	dispatch_source_cancel(src);
	dispatch_release(src);
	dispatch_release(q);
	*fail = waited != 0 || total != 7;
	detail_add(detail, cap, "total=%lu wait=%ld", total, waited);
}

static void check_src_data_or(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c124.dor", NULL);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_DATA_OR,
			0, 0, q);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block unsigned long total = 0;
	dispatch_source_set_event_handler(src, ^{
		total |= dispatch_source_get_data(src);
		if ((total & 7) == 7) dispatch_semaphore_signal(done);
	});
	dispatch_activate(src);
	dispatch_source_merge_data(src, 1);
	dispatch_source_merge_data(src, 2);
	dispatch_source_merge_data(src, 4);
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	dispatch_source_cancel(src);
	dispatch_release(src);
	dispatch_release(q);
	*fail = waited != 0 || total != 7;
	detail_add(detail, cap, "total=%lu wait=%ld", total, waited);
}

static void check_src_data_replace(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c124.drep", NULL);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_DATA_REPLACE,
			0, 0, q);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block unsigned long last = 0;
	dispatch_source_set_event_handler(src, ^{
		last = dispatch_source_get_data(src);
		if (last == 7) dispatch_semaphore_signal(done);
	});
	dispatch_activate(src);
	dispatch_source_merge_data(src, 5);
	dispatch_source_merge_data(src, 7);
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	dispatch_source_cancel(src);
	dispatch_release(src);
	dispatch_release(q);
	*fail = waited != 0 || last != 7;
	detail_add(detail, cap, "last=%lu wait=%ld", last, waited);
}

static void check_src_timer_cancel(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c124.timer", NULL);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,
			0, 0, q);
	dispatch_source_set_timer(src, ms_from_now(1), 10 * NSEC_PER_MSEC, 0);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int fires = 0;
	dispatch_source_set_event_handler(src, ^{
		fires++;
		if (fires == 1) dispatch_source_cancel(src);
	});
	dispatch_source_set_cancel_handler(src, ^{
		dispatch_semaphore_signal(done);
	});
	int before = dispatch_source_testcancel(src) != 0;
	dispatch_activate(src);
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	int after = dispatch_source_testcancel(src) != 0;
	dispatch_release(src);
	dispatch_release(q);
	*fail = waited != 0 || before != 0 || !after || fires < 1;
	detail_add(detail, cap, "testcancel_before=%d after=%d fires=%d wait=%ld",
			before, after, fires, waited);
}

#pragma mark block checks

static void check_block_qos(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int cls = -1;
	dispatch_block_t block = dispatch_block_create_with_qos_class(0,
			QOS_CLASS_UTILITY, 0, ^{
		cls = (int)qos_class_self();
		dispatch_semaphore_signal(done);
	});
	dispatch_async(q, block);
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	*fail = waited != 0 || cls != (int)QOS_CLASS_UTILITY;
	detail_add(detail, cap, "class=%d want=%d wait=%ld", cls,
			(int)QOS_CLASS_UTILITY, waited);
}

static void check_block_perform(char *detail, size_t cap, int *fail)
{
	__block int ran = 0;
	__block int qos = -1;
	dispatch_block_perform(DISPATCH_BLOCK_DETACHED, ^{
		ran = 1;
		qos = (int)qos_class_self();
	});
	*fail = ran != 1;
	detail_add(detail, cap, "ran=%d qos_set=%d", ran, qos != -1);
}

static void check_block_cancel(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c124.bcancel", NULL);
	dispatch_group_t group = dispatch_group_create();
	__block int ran = 0;
	dispatch_block_t block = dispatch_block_create(0, ^{ ran = 1; });
	int before = dispatch_block_testcancel(block) != 0;
	dispatch_block_cancel(block);
	int after = dispatch_block_testcancel(block) != 0;
	dispatch_group_async(group, q, block);
	long waited = dispatch_group_wait(group, ms_from_now(2000));
	dispatch_release(group);
	dispatch_release(q);
	*fail = before != 0 || !after || ran != 0 || waited != 0;
	detail_add(detail, cap, "before=%d after=%d ran=%d wait=%ld",
			before, after, ran, waited);
}

#pragma mark queue checks

static void finalizer_fn(void *ctx)
{
	dispatch_semaphore_t sem = ctx;
	dispatch_semaphore_signal(sem);
}

static void check_queue_finalizer(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c124.fin", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	dispatch_set_context(q, sem);
	dispatch_set_finalizer_f(q, finalizer_fn);
	dispatch_release(q);
	long waited = dispatch_semaphore_wait(sem, ms_from_now(2000));
	*fail = waited != 0;
	detail_add(detail, cap, "finalized=%d", waited == 0);
}

static void check_assert_queue(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c124.aq", NULL);
	dispatch_queue_t other = dispatch_queue_create("c124.aq2", NULL);
	__block int survived = 0;
	dispatch_sync(q, ^{
		dispatch_assert_queue(q);
		dispatch_assert_queue_not(other);
		survived = 1;
	});
	dispatch_release(other);
	dispatch_release(q);
	*fail = survived != 1;
	detail_add(detail, cap, "survived=%d", survived);
}

static void check_assert_wrong(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c124.aqw", NULL);
	dispatch_queue_t other = dispatch_queue_create("c124.aqw2", NULL);
	dispatch_sync(q, ^{
		dispatch_assert_queue(other);
	});
	dispatch_release(other);
	dispatch_release(q);
	*fail = 0;
	detail_add(detail, cap, "no_trap");
}

static void check_assert_barrier(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t cq = dispatch_queue_create("c124.aqb",
			DISPATCH_QUEUE_CONCURRENT);
	__block int survived = 0;
	dispatch_barrier_sync(cq, ^{
		dispatch_assert_queue_barrier(cq);
		survived = 1;
	});
	dispatch_release(cq);
	*fail = survived != 1;
	detail_add(detail, cap, "survived=%d", survived);
}

static void check_current_queue(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c124.cq", NULL);
	__block int same = 0;
	__block struct { char s[128]; } label;
	label.s[0] = '\0';
	dispatch_sync(q, ^{
		dispatch_queue_t cur = dispatch_get_current_queue();
		same = cur == q;
		const char *l = dispatch_queue_get_label(cur);
		snprintf(label.s, sizeof(label.s), "%s", l ? l : "(null)");
	});
	dispatch_release(q);
	*fail = 0;
	detail_add(detail, cap, "same=%d label=%s", same, label.s);
}

static void check_barrier_aw(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t cq = dispatch_queue_create("c124.baw",
			DISPATCH_QUEUE_CONCURRENT);
	__block struct { char s[16]; } order;
	order.s[0] = '\0';
	dispatch_async(cq, ^{ strcat(order.s, "A"); });
	dispatch_barrier_async_and_wait(cq, ^{ strcat(order.s, "C"); });
	dispatch_async(cq, ^{ strcat(order.s, "D"); });
	dispatch_barrier_async_and_wait(cq, ^{});
	int match = strcmp(order.s, "ACD") == 0;
	dispatch_release(cq);
	*fail = !match;
	detail_add(detail, cap, "order=%s", order.s);
}

struct baw_ctx {
	char order[16];
	int barrier_seen;
};

static void baw_append(void *ctx)
{
	struct baw_ctx *c = ctx;
	strcat(c->order, "A");
}

static void baw_barrier(void *ctx)
{
	struct baw_ctx *c = ctx;
	c->barrier_seen = strchr(c->order, 'A') != NULL;
	strcat(c->order, "F");
}

static void baw_tail(void *ctx)
{
	struct baw_ctx *c = ctx;
	strcat(c->order, "T");
}

static void check_barrier_aw_f(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t cq = dispatch_queue_create("c124.bawf",
			DISPATCH_QUEUE_CONCURRENT);
	struct baw_ctx c = { .order = "", .barrier_seen = 0 };
	dispatch_async_f(cq, &c, baw_append);
	dispatch_barrier_async_and_wait_f(cq, &c, baw_barrier);
	dispatch_async_f(cq, &c, baw_tail);
	dispatch_barrier_async_and_wait_f(cq, &c, baw_tail);
	int match = strcmp(c.order, "AFTT") == 0;
	dispatch_release(cq);
	*fail = !match || !c.barrier_seen;
	detail_add(detail, cap, "order=%s barrier_after_a=%d", c.order, c.barrier_seen);
}

#pragma mark main

static void run_all(void)
{
	run_check("io_path_read", check_io_path_read);
	run_check("io_write_low_water", check_io_write_low_water);
	run_check("io_barrier", check_io_barrier);
	run_check("io_descriptor", check_io_descriptor);
	run_check("io_with_io", check_io_with_io);
	run_check("io_interval", check_io_interval);

	run_check("wl_inactive", check_wl_inactive);
	run_check("wl_active", check_wl_active);
	run_check("wl_serial", check_wl_serial);

	run_check("src_proc", check_src_proc);
	run_check("src_vnode", check_src_vnode);
	run_check("src_data_add", check_src_data_add);
	run_check("src_data_or", check_src_data_or);
	run_check("src_data_replace", check_src_data_replace);
	run_check("src_timer_cancel", check_src_timer_cancel);

	run_check("block_qos", check_block_qos);
	run_check("block_perform", check_block_perform);
	run_check("block_cancel", check_block_cancel);

	run_check("queue_finalizer", check_queue_finalizer);
	run_check("assert_queue", check_assert_queue);
	run_check("assert_wrong", check_assert_wrong);
	run_check("assert_barrier", check_assert_barrier);
	run_check("current_queue", check_current_queue);
	run_check("barrier_aw", check_barrier_aw);
	run_check("barrier_aw_f", check_barrier_aw_f);
}

static int check_golden(const char *path)
{
	int saved = dup(STDOUT_FILENO);
	FILE *tmp = tmpfile();
	if (saved < 0 || !tmp) return 2;
	fflush(stdout);
	dup2(fileno(tmp), STDOUT_FILENO);
	run_all();
	fflush(stdout);
	dup2(saved, STDOUT_FILENO);
	close(saved);

	char *want = NULL;
	long want_len = 0;
	FILE *gf = fopen(path, "r");
	if (!gf) {
		printf("C124-CHECK ERROR cannot open %s\n", path);
		fclose(tmp);
		return 2;
	}
	fseek(gf, 0, SEEK_END);
	want_len = ftell(gf);
	fseek(gf, 0, SEEK_SET);
	want = malloc((size_t)want_len + 1);
	if (want && fread(want, 1, (size_t)want_len, gf) == (size_t)want_len) {
		want[want_len] = '\0';
	} else {
		want = NULL;
	}
	fclose(gf);

	char *got = NULL;
	long got_len = 0;
	fseek(tmp, 0, SEEK_END);
	got_len = ftell(tmp);
	fseek(tmp, 0, SEEK_SET);
	got = malloc((size_t)got_len + 1);
	if (got && fread(got, 1, (size_t)got_len, tmp) == (size_t)got_len) {
		got[got_len] = '\0';
	} else {
		got = NULL;
	}
	fclose(tmp);
	if (!want || !got) {
		printf("C124-CHECK ERROR read\n");
		free(want); free(got);
		return 2;
	}
	if (strcmp(want, got) == 0) {
		printf("C124-CHECK PASS\n");
		free(want); free(got);
		return 0;
	}
	// Line-wise report, bounded so a runaway probe cannot flood serial.
	char *w = want, *g = got;
	int shown = 0;
	while ((w && *w) || (g && *g)) {
		char *we = w ? strchr(w, '\n') : NULL;
		char *ge = g ? strchr(g, '\n') : NULL;
		size_t wl = w ? (we ? (size_t)(we - w) : strlen(w)) : 0;
		size_t gl = g ? (ge ? (size_t)(ge - g) : strlen(g)) : 0;
		if (wl != gl || (wl && memcmp(w, g, wl) != 0)) {
			if (shown < 40) {
				printf("C124-DIFF host: %.*s\n", (int)wl, w ? w : "");
				printf("C124-DIFF eden: %.*s\n", (int)gl, g ? g : "");
				shown++;
			}
		}
		if (we) w = we + 1;
		else w = NULL;
		if (ge) g = ge + 1;
		else g = NULL;
	}
	printf("C124-CHECK DIFF\n");
	free(want); free(got);
	return 1;
}

int main(int argc, char **argv)
{
	char tmpl[] = "/tmp/c124.XXXXXX";
	char *dir = mkdtemp(tmpl);
	if (!dir) return 1;
	snprintf(tmpdir_path, sizeof(tmpdir_path), "%s", dir);
	if (argc == 3 && strcmp(argv[1], "--check") == 0) {
		return check_golden(argv[2]);
	}
	run_all();
	return 0;
}
