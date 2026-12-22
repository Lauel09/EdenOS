// SPDX-License-Identifier: MPL-2.0
// C129 differential probe: libdispatch breadth 11 - the surface not pinned by
// C39/C54/B5/C124/C127: dispatch_io random offsets, STOP close, bad descriptor
// and the dispatch_read/dispatch_write conveniences; semaphore/group waits,
// dispatch_apply, queue suspend/resume, initially-inactive queues, queue
// specific inheritance, QoS class, block wait/cancel; dispatch_data concat/
// apply/subrange/map/copy_region; walltime and repeating timers, pipe read
// sources, main/global queue identity; and the dispatch mach channel SPI
// (receive, send, receive barrier, no-senders).
// Each check runs in a forked child with an alarm. Output is deterministic:
// C129 <id> PASS|FAIL|CRASH|TIMEOUT <detail>

#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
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

// libdispatch SPI used here; declarations copied from the libdispatch
// private/dispatch/mach_private.h header, probe asset only.
DISPATCH_DECL(dispatch_mach);
DISPATCH_DECL(dispatch_mach_msg);

typedef enum {
	DISPATCH_MACH_CONNECTED = 1,
	DISPATCH_MACH_MESSAGE_RECEIVED,
	DISPATCH_MACH_MESSAGE_SENT,
	DISPATCH_MACH_MESSAGE_SEND_FAILED,
	DISPATCH_MACH_MESSAGE_NOT_SENT,
	DISPATCH_MACH_BARRIER_COMPLETED,
	DISPATCH_MACH_DISCONNECTED,
	DISPATCH_MACH_CANCELED,
	DISPATCH_MACH_REPLY_RECEIVED,
	DISPATCH_MACH_NEEDS_DEFERRED_SEND,
	DISPATCH_MACH_SIGTERM_RECEIVED,
	DISPATCH_MACH_ASYNC_WAITER_DISCONNECTED,
	DISPATCH_MACH_NO_SENDERS,
} dispatch_mach_reason_t;

typedef void (^dispatch_mach_handler_t)(dispatch_mach_reason_t reason,
		dispatch_mach_msg_t message, mach_error_t error);

typedef enum {
	DISPATCH_MACH_MSG_DESTRUCTOR_DEFAULT = 0,
	DISPATCH_MACH_MSG_DESTRUCTOR_FREE,
	DISPATCH_MACH_MSG_DESTRUCTOR_VM_DEALLOCATE,
} dispatch_mach_msg_destructor_t;

extern dispatch_mach_t dispatch_mach_create(const char *label,
		dispatch_queue_t queue, dispatch_mach_handler_t handler);
extern void dispatch_mach_connect(dispatch_mach_t channel, mach_port_t receive,
		mach_port_t send, dispatch_mach_msg_t checkin);
extern void dispatch_mach_cancel(dispatch_mach_t channel);
extern void dispatch_mach_send(dispatch_mach_t channel,
		dispatch_mach_msg_t message, mach_msg_option_t options);
extern void dispatch_mach_receive_barrier(dispatch_mach_t channel,
		dispatch_block_t barrier);
extern void dispatch_mach_request_no_senders(dispatch_mach_t channel);
extern dispatch_mach_msg_t dispatch_mach_msg_create(mach_msg_header_t *msg,
		size_t size, dispatch_mach_msg_destructor_t destructor,
		mach_msg_header_t **msg_ptr);
extern mach_msg_header_t *dispatch_mach_msg_get_msg(
		dispatch_mach_msg_t message, size_t *size_ptr);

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
		printf("C129 %s CRASH pipe\n", name);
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
		int n = snprintf(line, sizeof(line), "%s %s", fail ? "FAIL" : "PASS", detail);
		if (n > 0) (void)!write(fds[1], line, (size_t)n);
		_exit(0);
	}
	close(fds[1]);
	char buf[600] = "";
	size_t used = 0;
	for (;;) {
		ssize_t r = read(fds[0], buf + used, sizeof(buf) - 1 - used);
		if (r <= 0) break;
		used += (size_t)r;
		if (used >= sizeof(buf) - 1) break;
	}
	close(fds[0]);
	int status = 0;
	waitpid(pid, &status, 0);
	buf[used] = 0;
	if (WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM) {
		printf("C129 %s TIMEOUT\n", name);
	} else if (WIFSIGNALED(status)) {
		printf("C129 %s CRASH sig=%d\n", name, WTERMSIG(status));
	} else {
		char *nl = strchr(buf, '\n');
		if (nl) *nl = 0;
		printf("C129 %s %s\n", name, buf);
	}
}

static int make_tmpfile(char *path, size_t cap)
{
	snprintf(path, cap, "/tmp/c129.XXXXXX");
	return mkstemp(path);
}

static void check_io_random(char *detail, size_t cap, int *fail)
{
	char path[64];
	int fd = make_tmpfile(path, sizeof(path));
	if (fd < 0) { *fail = 1; detail_add(detail, cap, "mkstemp errno=%d", errno); return; }
	if (pwrite(fd, "0123456789", 10, 0) != 10) { *fail = 1; detail_add(detail, cap, "pwrite"); close(fd); unlink(path); return; }
	dispatch_queue_t q = dispatch_queue_create("c129.io.random", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block char *got = calloc(1, 64);
	__block size_t gotlen = 0;
	__block int err = 0;
	dispatch_io_t io = dispatch_io_create(DISPATCH_IO_RANDOM, fd, q, ^(int e) { err = e; });
	if (!io) { *fail = 1; detail_add(detail, cap, "io NULL"); close(fd); unlink(path); return; }
	dispatch_io_read(io, 4, 3, q, ^(bool done, dispatch_data_t data, int e) {
		if (data) {
			dispatch_data_apply(data, ^bool(dispatch_data_t region, size_t off, const void *b, size_t sz) {
				(void)region; (void)off;
				if (gotlen + sz < 64) { memcpy(got + gotlen, b, sz); gotlen += sz; }
				return true;
			});
		}
		if (e) err = e;
		if (done) dispatch_semaphore_signal(sem);
	});
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_io_close(io, DISPATCH_IO_STOP);
	got[gotlen] = 0;
	detail_add(detail, cap, "w=%ld got=%s len=%zu err=%d", w, got, gotlen, err);
	if (w != 0 || strcmp(got, "456") != 0 || gotlen != 3) *fail = 1;
	close(fd);
	unlink(path);
}

static void check_io_stop(char *detail, size_t cap, int *fail)
{
	int p[2];
	if (pipe(p) != 0) { *fail = 1; return; }
	dispatch_queue_t q = dispatch_queue_create("c129.io.stop", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int dflag = -1;
	__block int had_data = -1;
	__block int err = 0;
	dispatch_io_t io = dispatch_io_create(DISPATCH_IO_STREAM, p[0], q, ^(int e) { (void)e; });
	if (!io) { *fail = 1; detail_add(detail, cap, "io NULL"); close(p[0]); close(p[1]); return; }
	dispatch_io_read(io, 0, 10, q, ^(bool done, dispatch_data_t data, int e) {
		if (data) had_data = 1;
		if (done) { dflag = 1; err = e; dispatch_semaphore_signal(sem); }
	});
	usleep(30 * 1000);
	dispatch_io_close(io, DISPATCH_IO_STOP);
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	detail_add(detail, cap, "w=%ld done=%d data=%d err_canceled=%d",
			w, dflag, had_data, err == ECANCELED);
	if (w != 0 || dflag != 1 || had_data == 1 || err != ECANCELED) *fail = 1;
	close(p[0]);
	close(p[1]);
}

static void check_io_badfd(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c129.io.bad", NULL);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int err = 0;
	dispatch_io_t io = dispatch_io_create(DISPATCH_IO_RANDOM, 999, q, ^(int e) { (void)e; });
	int created = io != NULL;
	if (io) {
		dispatch_io_read(io, 0, 4, q, ^(bool d, dispatch_data_t data, int e) {
			(void)data;
			if (e) err = e;
			if (d) dispatch_semaphore_signal(done);
		});
		(void)dispatch_semaphore_wait(done, ms_from_now(2000));
		dispatch_io_close(io, DISPATCH_IO_STOP);
	}
	detail_add(detail, cap, "created=%d err_badfd=%d", created, err == EBADF);
	if (!created || err != EBADF) *fail = 1;
}

static void check_rw_convenience(char *detail, size_t cap, int *fail)
{
	char path[64];
	int fd = make_tmpfile(path, sizeof(path));
	if (fd < 0) { *fail = 1; return; }
	if (pwrite(fd, "abcdef", 6, 0) != 6 || lseek(fd, 0, SEEK_SET) != 0) { *fail = 1; close(fd); unlink(path); return; }
	dispatch_queue_t q = dispatch_queue_create("c129.rw", NULL);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block size_t n1 = 0, n2 = 0;
	__block int e1 = 0, e2 = 0;
	dispatch_read(fd, 3, q, ^(dispatch_data_t data, int e) {
		n1 = data ? dispatch_data_get_size(data) : 0;
		e1 = e;
		dispatch_semaphore_signal(done);
	});
	(void)dispatch_semaphore_wait(done, ms_from_now(2000));
	dispatch_read(fd, 3, q, ^(dispatch_data_t data, int e) {
		n2 = data ? dispatch_data_get_size(data) : 0;
		e2 = e;
		dispatch_semaphore_signal(done);
	});
	(void)dispatch_semaphore_wait(done, ms_from_now(2000));
	off_t off = lseek(fd, 0, SEEK_CUR);
	dispatch_data_t wdata = dispatch_data_create("XY", 2, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_write(fd, wdata, q, ^(dispatch_data_t data, int e) {
		(void)data; (void)e;
		dispatch_semaphore_signal(done);
	});
	(void)dispatch_semaphore_wait(done, ms_from_now(2000));
	char tail[4] = "";
	ssize_t tr = pread(fd, tail, 2, 6);
	detail_add(detail, cap, "n1=%zu e1=%d n2=%zu e2=%d off=%lld tail=%.*s",
			n1, e1, n2, e2, (long long)off, (int)(tr > 0 ? tr : 0), tail);
	if (n1 != 3 || n2 != 3 || e1 || e2 || off != 6 || tr != 2 || memcmp(tail, "XY", 2) != 0) *fail = 1;
	close(fd);
	unlink(path);
}

static void check_sem_timeout(char *detail, size_t cap, int *fail)
{
	dispatch_semaphore_t s = dispatch_semaphore_create(0);
	long t0 = dispatch_semaphore_wait(s, ms_from_now(50));
	long t1 = dispatch_semaphore_wait(s, DISPATCH_TIME_NOW);
	long sig = dispatch_semaphore_signal(s);
	long t2 = dispatch_semaphore_wait(s, ms_from_now(50));
	detail_add(detail, cap, "t0_nonzero=%d t1_nonzero=%d sig=%ld t2=%ld",
			t0 != 0, t1 != 0, sig, t2);
	if (t0 == 0 || t1 == 0 || t2 != 0) *fail = 1;
}

static void check_group_wait(char *detail, size_t cap, int *fail)
{
	dispatch_group_t g = dispatch_group_create();
	dispatch_group_enter(g);
	long t0 = dispatch_group_wait(g, ms_from_now(50));
	dispatch_group_leave(g);
	long t1 = dispatch_group_wait(g, ms_from_now(50));
	detail_add(detail, cap, "before_nonzero=%d after=%ld", t0 != 0, t1);
	if (t0 == 0 || t1 != 0) *fail = 1;
}

static void check_apply(char *detail, size_t cap, int *fail)
{
	__block _Atomic int count = 0;
	__block _Atomic long sum = 0;
	dispatch_apply(64, dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^(size_t i) {
		atomic_fetch_add(&count, 1);
		atomic_fetch_add(&sum, (long)i);
	});
	detail_add(detail, cap, "count=%d sum=%ld", atomic_load(&count), atomic_load(&sum));
	if (atomic_load(&count) != 64 || atomic_load(&sum) != 64L * 63 / 2) *fail = 1;
}

static void check_suspend_resume(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c129.susp", NULL);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int ran = 0;
	dispatch_suspend(q);
	dispatch_async(q, ^{ ran = 1; dispatch_semaphore_signal(done); });
	long w0 = dispatch_semaphore_wait(done, ms_from_now(50));
	dispatch_resume(q);
	long w1 = dispatch_semaphore_wait(done, ms_from_now(1000));
	detail_add(detail, cap, "w0_nonzero=%d w1=%ld ran=%d", w0 != 0, w1, ran);
	if (w0 == 0 || w1 != 0 || ran != 1) *fail = 1;
}

static void check_initially_inactive(char *detail, size_t cap, int *fail)
{
	dispatch_queue_attr_t attr = dispatch_queue_attr_make_initially_inactive(NULL);
	dispatch_queue_t q = dispatch_queue_create("c129.inactive", attr);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int ran = 0;
	dispatch_async(q, ^{ ran = 1; dispatch_semaphore_signal(done); });
	long w0 = dispatch_semaphore_wait(done, ms_from_now(50));
	dispatch_activate(q);
	long w1 = dispatch_semaphore_wait(done, ms_from_now(1000));
	detail_add(detail, cap, "before_activate_nonzero=%d after=%ld ran=%d", w0 != 0, w1, ran);
	if (w0 == 0 || w1 != 0 || ran != 1) *fail = 1;
}

static void check_specific(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t target = dispatch_queue_create("c129.spec.t", NULL);
	dispatch_queue_t child = dispatch_queue_create_with_target("c129.spec.c", NULL, target);
	dispatch_queue_set_specific(target, "k", "v", NULL);
	void *inherited = dispatch_queue_get_specific(child, "k");
	void *direct = dispatch_queue_get_specific(target, "k");
	__block void *item_inherit = NULL;
	dispatch_sync(child, ^{ item_inherit = dispatch_get_specific("k"); });
	dispatch_queue_set_specific(child, "k", "w", NULL);
	void *over = dispatch_queue_get_specific(child, "k");
	__block void *from_item = NULL;
	dispatch_sync(child, ^{ from_item = dispatch_get_specific("k"); });
	detail_add(detail, cap, "inherited=%s direct=%s item_inherit=%s over=%s from_item=%s",
			inherited ? (char *)inherited : "(null)",
			direct ? (char *)direct : "(null)",
			item_inherit ? (char *)item_inherit : "(null)",
			over ? (char *)over : "(null)",
			from_item ? (char *)from_item : "(null)");
	if (inherited || !direct || strcmp(direct, "v") ||
			!item_inherit || strcmp(item_inherit, "v") ||
			!over || strcmp(over, "w") || !from_item || strcmp(from_item, "w"))
		*fail = 1;
}

static void check_qos_class(char *detail, size_t cap, int *fail)
{
	dispatch_queue_attr_t attr = dispatch_queue_attr_make_with_qos_class(
			DISPATCH_QUEUE_SERIAL, QOS_CLASS_UTILITY, 0);
	dispatch_queue_t q = dispatch_queue_create("c129.qos", attr);
	dispatch_qos_class_t cls = dispatch_queue_get_qos_class(q, NULL);
	dispatch_queue_t def = dispatch_queue_create("c129.qos.def", NULL);
	dispatch_qos_class_t dcls = dispatch_queue_get_qos_class(def, NULL);
	detail_add(detail, cap, "utility=%d default=%d", (int)cls, (int)dcls);
	if (cls != QOS_CLASS_UTILITY || dcls != QOS_CLASS_UNSPECIFIED) *fail = 1;
}

static void check_block_wait(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c129.block", NULL);
	dispatch_semaphore_t gate = dispatch_semaphore_create(0);
	dispatch_block_t b = dispatch_block_create(0, ^{
		dispatch_semaphore_wait(gate, DISPATCH_TIME_FOREVER);
	});
	dispatch_async(q, b);
	long t0 = dispatch_block_wait(b, ms_from_now(50));
	dispatch_semaphore_signal(gate);
	long t1 = dispatch_block_wait(b, ms_from_now(1000));
	detail_add(detail, cap, "before_nonzero=%d after=%ld", t0 != 0, t1);
	if (t0 == 0 || t1 != 0) *fail = 1;
}

static void check_block_cancel(char *detail, size_t cap, int *fail)
{
	dispatch_block_t b = dispatch_block_create(0, ^{});
	int c0 = dispatch_block_testcancel(b);
	dispatch_block_cancel(b);
	int c1 = dispatch_block_testcancel(b);
	detail_add(detail, cap, "before=%d after=%d", c0, c1);
	if (c0 != 0 || c1 == 0) *fail = 1;
}

static void check_data_api(char *detail, size_t cap, int *fail)
{
	dispatch_data_t a = dispatch_data_create("0123", 4, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t b = dispatch_data_create("4567", 4, NULL, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t ab = dispatch_data_create_concat(a, b);
	size_t size = dispatch_data_get_size(ab);
	__block size_t applied = 0;
	__block size_t chunks = 0;
	dispatch_data_apply(ab, ^bool(dispatch_data_t region, size_t off, const void *buf, size_t sz) {
		(void)region; (void)off; (void)buf;
		applied += sz;
		chunks++;
		return true;
	});
	dispatch_data_t sub = dispatch_data_create_subrange(ab, 2, 4);
	const void *mapbuf = NULL;
	size_t mapsize = 0;
	dispatch_data_t mapped = dispatch_data_create_map(sub, &mapbuf, &mapsize);
	int subok = mapsize == 4 && memcmp(mapbuf, "2345", 4) == 0;
	size_t region_off = 999;
	dispatch_data_t region = dispatch_data_copy_region(ab, 5, &region_off);
	size_t regionsize = region ? dispatch_data_get_size(region) : 0;
	detail_add(detail, cap, "size=%zu applied=%zu chunks=%zu sub=%zu subok=%d region=%zu roff=%zu",
			size, applied, chunks, dispatch_data_get_size(sub), subok, regionsize, region_off);
	if (size != 8 || applied != 8 || chunks != 2 || !subok) *fail = 1;
	(void)mapped;
}

static void check_timer_walltime(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c129.timer", NULL);
	dispatch_source_t t = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);
	dispatch_semaphore_t fired = dispatch_semaphore_create(0);
	__block uintptr_t data = 0;
	dispatch_source_set_event_handler(t, ^{
		data += dispatch_source_get_data(t);
		dispatch_semaphore_signal(fired);
	});
	dispatch_source_set_timer(t, dispatch_walltime(NULL, 0), DISPATCH_TIME_FOREVER, 0);
	dispatch_resume(t);
	long w = dispatch_semaphore_wait(fired, ms_from_now(2000));
	dispatch_source_cancel(t);
	long w2 = dispatch_semaphore_wait(fired, ms_from_now(100));
	detail_add(detail, cap, "w=%ld data=%lu second_nonzero=%d testcancel=%d",
			w, (unsigned long)data, w2 != 0, dispatch_source_testcancel(t));
	if (w != 0 || data == 0 || w2 == 0 || dispatch_source_testcancel(t) == 0) *fail = 1;
}

static void check_timer_repeat(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c129.timer2", NULL);
	dispatch_source_t t = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int count = 0;
	dispatch_source_set_event_handler(t, ^{
		count++;
		if (count >= 4) { dispatch_source_cancel(t); dispatch_semaphore_signal(done); }
	});
	dispatch_source_set_timer(t, dispatch_time(DISPATCH_TIME_NOW, 0), 10 * NSEC_PER_MSEC, 0);
	dispatch_resume(t);
	long w = dispatch_semaphore_wait(done, ms_from_now(2000));
	detail_add(detail, cap, "w=%ld count=%d", w, count);
	if (w != 0 || count != 4) *fail = 1;
}

static void check_read_source(char *detail, size_t cap, int *fail)
{
	int p[2];
	if (pipe(p) != 0) { *fail = 1; return; }
	int rd = p[0], wr = p[1];
	dispatch_queue_t q = dispatch_queue_create("c129.readsrc", NULL);
	dispatch_source_t s = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, rd, 0, q);
	dispatch_semaphore_t fired = dispatch_semaphore_create(0);
	__block uintptr_t data = 0;
	__block uintptr_t handle = 0;
	__block uintptr_t mask = 0;
	dispatch_source_set_event_handler(s, ^{
		data = dispatch_source_get_data(s);
		handle = dispatch_source_get_handle(s);
		mask = dispatch_source_get_mask(s);
		char b[16];
		(void)!read(rd, b, sizeof(b));
		dispatch_semaphore_signal(fired);
	});
	dispatch_resume(s);
	(void)!write(wr, "hello", 5);
	long w = dispatch_semaphore_wait(fired, ms_from_now(1000));
	dispatch_source_cancel(s);
	detail_add(detail, cap, "w=%ld data=%lu handle_match=%d mask=%lu",
			w, (unsigned long)data, handle == (uintptr_t)rd, (unsigned long)mask);
	if (w != 0 || data != 5 || handle != (uintptr_t)rd) *fail = 1;
	close(rd);
	close(wr);
}

static void check_main_queue(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t m = dispatch_get_main_queue();
	const char *label = dispatch_queue_get_label(m);
	dispatch_queue_t g = dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);
	const char *glabel = dispatch_queue_get_label(g);
	detail_add(detail, cap, "main=%s global=%s same=%d",
			label ? label : "(null)", glabel ? glabel : "(null)",
			dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0) == g);
	if (!label || strcmp(label, "com.apple.main-thread") != 0 || !glabel) *fail = 1;
}

static mach_port_t make_recv_port(void)
{
	mach_port_t r = MACH_PORT_NULL;
	if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &r) != KERN_SUCCESS)
		return MACH_PORT_NULL;
	if (mach_port_insert_right(mach_task_self(), r, r, MACH_MSG_TYPE_MAKE_SEND) != KERN_SUCCESS)
		return MACH_PORT_NULL;
	return r;
}

static void check_mach_send_recv(char *detail, size_t cap, int *fail)
{
	mach_port_t port = make_recv_port();
	if (port == MACH_PORT_NULL) { *fail = 1; detail_add(detail, cap, "no port"); return; }
	dispatch_queue_t q = dispatch_queue_create("c129.mach", NULL);
	dispatch_semaphore_t got = dispatch_semaphore_create(0);
	__block int msgid = -1;
	dispatch_mach_t a = dispatch_mach_create("c129.mach.a", q,
			^(dispatch_mach_reason_t r, dispatch_mach_msg_t m, mach_error_t e) {
		(void)e;
		if (r == DISPATCH_MACH_MESSAGE_RECEIVED && m) {
			mach_msg_header_t *h = dispatch_mach_msg_get_msg(m, NULL);
			msgid = h ? (int)h->msgh_id : -2;
			dispatch_semaphore_signal(got);
		}
	});
	dispatch_mach_connect(a, port, MACH_PORT_NULL, NULL);
	mach_msg_header_t hdr;
	memset(&hdr, 0, sizeof(hdr));
	hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	hdr.msgh_size = sizeof(hdr);
	hdr.msgh_id = 4242;
	hdr.msgh_remote_port = port;
	kern_return_t kr = mach_msg(&hdr, MACH_SEND_MSG, sizeof(hdr), 0, MACH_PORT_NULL, 0, 0);
	long w = dispatch_semaphore_wait(got, ms_from_now(1000));
	dispatch_mach_cancel(a);
	detail_add(detail, cap, "w=%ld msgid=%d kr=%d", w, msgid, kr);
	if (w != 0 || msgid != 4242 || kr != 0) *fail = 1;
}

static void check_mach_send_path(char *detail, size_t cap, int *fail)
{
	mach_port_t port = make_recv_port();
	if (port == MACH_PORT_NULL) { *fail = 1; detail_add(detail, cap, "no port"); return; }
	dispatch_queue_t q = dispatch_queue_create("c129.machs", NULL);
	dispatch_mach_t b = dispatch_mach_create("c129.machs.b", q,
			^(dispatch_mach_reason_t r, dispatch_mach_msg_t m, mach_error_t e) {
		(void)r; (void)m; (void)e;
	});
	dispatch_mach_connect(b, MACH_PORT_NULL, port, NULL);
	usleep(20 * 1000);
	mach_msg_header_t hdr;
	memset(&hdr, 0, sizeof(hdr));
	hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
	hdr.msgh_size = sizeof(hdr);
	hdr.msgh_id = 888;
	mach_msg_header_t *mp = NULL;
	dispatch_mach_msg_t msg = dispatch_mach_msg_create(&hdr, sizeof(hdr),
			DISPATCH_MACH_MSG_DESTRUCTOR_DEFAULT, &mp);
	dispatch_mach_send(b, msg, 0);
	union {
		mach_msg_header_t hdr;
		char buf[256];
	} rx;
	memset(&rx, 0, sizeof(rx));
	mach_msg_return_t kr = mach_msg(&rx.hdr, MACH_RCV_MSG, 0, sizeof(rx), port, 1000, 0);
	dispatch_mach_cancel(b);
	detail_add(detail, cap, "kr=%d id=%u", kr, rx.hdr.msgh_id);
	if (kr != 0 || rx.hdr.msgh_id != 888) *fail = 1;
}

static void check_mach_receive_barrier(char *detail, size_t cap, int *fail)
{
	mach_port_t port = make_recv_port();
	if (port == MACH_PORT_NULL) { *fail = 1; detail_add(detail, cap, "no port"); return; }
	dispatch_queue_t q = dispatch_queue_create("c129.machb", NULL);
	dispatch_semaphore_t got3 = dispatch_semaphore_create(0);
	dispatch_semaphore_t bar = dispatch_semaphore_create(0);
	__block char *seq = calloc(1, 64);
	__block int nmsg = 0;
	dispatch_mach_t a = dispatch_mach_create("c129.machb.a", q,
			^(dispatch_mach_reason_t r, dispatch_mach_msg_t m, mach_error_t e) {
		(void)e;
		if (r == DISPATCH_MACH_MESSAGE_RECEIVED && m) {
			nmsg++;
			strcat(seq, "M");
			if (nmsg == 3) dispatch_semaphore_signal(got3);
		} else if (r == DISPATCH_MACH_BARRIER_COMPLETED) {
			strcat(seq, "B");
			dispatch_semaphore_signal(bar);
		}
	});
	dispatch_mach_connect(a, port, MACH_PORT_NULL, NULL);
	for (int i = 0; i < 3; i++) {
		mach_msg_header_t hdr;
		memset(&hdr, 0, sizeof(hdr));
		hdr.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
		hdr.msgh_size = sizeof(hdr);
		hdr.msgh_id = 100 + i;
		hdr.msgh_remote_port = port;
		mach_msg(&hdr, MACH_SEND_MSG, sizeof(hdr), 0, MACH_PORT_NULL, 0, 0);
	}
	long w3 = dispatch_semaphore_wait(got3, ms_from_now(1000));
	dispatch_mach_receive_barrier(a, ^{});
	long wb = dispatch_semaphore_wait(bar, ms_from_now(1000));
	dispatch_mach_cancel(a);
	detail_add(detail, cap, "w3=%ld wb=%ld seq=%s", w3, wb, seq);
	if (w3 != 0 || wb != 0 || strcmp(seq, "MMMB") != 0) *fail = 1;
}

static void check_mach_no_senders(char *detail, size_t cap, int *fail)
{
	mach_port_t port = make_recv_port();
	if (port == MACH_PORT_NULL) { *fail = 1; detail_add(detail, cap, "no port"); return; }
	dispatch_queue_t q = dispatch_queue_create("c129.machn", NULL);
	dispatch_semaphore_t ns = dispatch_semaphore_create(0);
	__block int saw = 0;
	dispatch_mach_t a = dispatch_mach_create("c129.machn.a", q,
			^(dispatch_mach_reason_t r, dispatch_mach_msg_t m, mach_error_t e) {
		(void)m; (void)e;
		if (r == DISPATCH_MACH_NO_SENDERS) { saw = 1; dispatch_semaphore_signal(ns); }
	});
	dispatch_mach_request_no_senders(a);
	dispatch_mach_connect(a, port, MACH_PORT_NULL, NULL);
	mach_port_mod_refs(mach_task_self(), port, MACH_PORT_RIGHT_SEND, -1);
	long w = dispatch_semaphore_wait(ns, ms_from_now(1000));
	dispatch_mach_cancel(a);
	detail_add(detail, cap, "w=%ld saw=%d", w, saw);
	if (w != 0 || saw != 1) *fail = 1;
}

static void run_all(void)
{
	run_check("io_random", check_io_random);
	run_check("io_stop", check_io_stop);
	run_check("io_badfd", check_io_badfd);
	run_check("rw_convenience", check_rw_convenience);
	run_check("sem_timeout", check_sem_timeout);
	run_check("group_wait", check_group_wait);
	run_check("apply", check_apply);
	run_check("suspend_resume", check_suspend_resume);
	run_check("initially_inactive", check_initially_inactive);
	run_check("specific", check_specific);
	run_check("qos_class", check_qos_class);
	run_check("block_wait", check_block_wait);
	run_check("block_cancel", check_block_cancel);
	run_check("data_api", check_data_api);
	run_check("timer_walltime", check_timer_walltime);
	run_check("timer_repeat", check_timer_repeat);
	run_check("read_source", check_read_source);
	run_check("main_queue", check_main_queue);
	run_check("mach_send_recv", check_mach_send_recv);
	run_check("mach_send_path", check_mach_send_path);
	run_check("mach_receive_barrier", check_mach_receive_barrier);
	run_check("mach_no_senders", check_mach_no_senders);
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

	FILE *gf = fopen(path, "r");
	if (!gf) {
		printf("C129-CHECK ERROR cannot open %s\n", path);
		fclose(tmp);
		return 2;
	}
	fseek(gf, 0, SEEK_END);
	long want_len = ftell(gf);
	fseek(gf, 0, SEEK_SET);
	char *want = malloc((size_t)want_len + 1);
	if (!want || fread(want, 1, (size_t)want_len, gf) != (size_t)want_len) {
		printf("C129-CHECK ERROR read\n");
		fclose(gf);
		fclose(tmp);
		return 2;
	}
	want[want_len] = '\0';
	fclose(gf);

	fseek(tmp, 0, SEEK_END);
	long got_len = ftell(tmp);
	fseek(tmp, 0, SEEK_SET);
	char *got = malloc((size_t)got_len + 1);
	if (!got || fread(got, 1, (size_t)got_len, tmp) != (size_t)got_len) {
		printf("C129-CHECK ERROR read\n");
		fclose(tmp);
		return 2;
	}
	got[got_len] = '\0';
	fclose(tmp);

	if (strcmp(want, got) == 0) {
		printf("C129-CHECK PASS\n");
		free(want);
		free(got);
		return 0;
	}
	char *w = want, *g = got;
	int shown = 0;
	while ((w && *w) || (g && *g)) {
		char *we = w ? strchr(w, '\n') : NULL;
		char *ge = g ? strchr(g, '\n') : NULL;
		size_t wl = w ? (we ? (size_t)(we - w) : strlen(w)) : 0;
		size_t gl = g ? (ge ? (size_t)(ge - g) : strlen(g)) : 0;
		if (wl != gl || (wl && memcmp(w, g, wl) != 0)) {
			if (shown < 40) {
				printf("C129-DIFF host: %.*s\n", (int)wl, w ? w : "");
				printf("C129-DIFF eden: %.*s\n", (int)gl, g ? g : "");
				shown++;
			}
		}
		w = we ? we + 1 : NULL;
		g = ge ? ge + 1 : NULL;
	}
	printf("C129-CHECK DIFF\n");
	free(want);
	free(got);
	return 1;
}

int main(int argc, char **argv)
{
	if (argc == 3 && strcmp(argv[1], "--check") == 0)
		return check_golden(argv[2]);
	run_all();
	return 0;
}
