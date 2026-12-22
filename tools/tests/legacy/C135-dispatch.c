// SPDX-License-Identifier: MPL-2.0
// C135 differential probe: libdispatch breadth 12 - the mach channel trailer
// shape (max trailer, audit token), source cancellation from its handler and
// twice, workloop identity and FIFO, queue/block QoS override, group enter/
// leave recursion, data destructors retained by a subrange and by concat, and
// io close edges (double close, read after close, close with a pending read).
// Each check runs in a forked child with an alarm; output is deterministic:
// C135 <id> PASS|FAIL|CRASH|TIMEOUT <detail>

#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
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
		printf("C135 %s CRASH pipe\n", name);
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
		printf("C135 %s TIMEOUT\n", name);
	} else if (WIFSIGNALED(status)) {
		printf("C135 %s CRASH sig=%d\n", name, WTERMSIG(status));
	} else {
		char *nl = strchr(buf, '\n');
		if (nl) *nl = 0;
		printf("C135 %s %s\n", name, buf);
	}
}

static int make_tmpfile(char *path, size_t cap)
{
	snprintf(path, cap, "/tmp/c135.XXXXXX");
	return mkstemp(path);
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

static void check_mach_trailer(char *detail, size_t cap, int *fail)
{
	mach_port_t port = make_recv_port();
	if (port == MACH_PORT_NULL) { *fail = 1; detail_add(detail, cap, "port"); return; }
	dispatch_queue_t q = dispatch_queue_create("c135.mach", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block unsigned ttype = 999, tsize = 0, apid = 0, hasctx = 0;
	dispatch_mach_t a = dispatch_mach_create("c135.mach.a", q,
			^(dispatch_mach_reason_t r, dispatch_mach_msg_t m, mach_error_t e) {
		(void)e;
		if (r != DISPATCH_MACH_MESSAGE_RECEIVED || !m) return;
		mach_msg_header_t *h = dispatch_mach_msg_get_msg(m, NULL);
		if (!h) return;
		mach_msg_trailer_t *t = (mach_msg_trailer_t *)((char *)h + h->msgh_size);
		ttype = t->msgh_trailer_type;
		tsize = t->msgh_trailer_size;
		if (tsize >= sizeof(mach_msg_audit_trailer_t)) {
			mach_msg_audit_trailer_t *at = (mach_msg_audit_trailer_t *)t;
			apid = at->msgh_audit.val[5];
		}
		if (tsize >= sizeof(mach_msg_context_trailer_t)) {
			mach_msg_context_trailer_t *ct = (mach_msg_context_trailer_t *)t;
			hasctx = ct->msgh_context;
		}
		dispatch_semaphore_signal(sem);
	});
	dispatch_mach_connect(a, port, MACH_PORT_NULL, NULL);
	mach_msg_header_t hdr = { .msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0),
		.msgh_size = sizeof(hdr), .msgh_remote_port = port };
	if (mach_msg(&hdr, MACH_SEND_MSG, sizeof(hdr), 0, MACH_PORT_NULL, 0, 0) != KERN_SUCCESS) {
		*fail = 1; detail_add(detail, cap, "send"); dispatch_mach_cancel(a); return;
	}
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_mach_cancel(a);
	detail_add(detail, cap, "wait=%ld type=%u size=%u pid_ok=%d ctx=%u",
			w, ttype, tsize, apid == (unsigned)getpid(), hasctx);
	if (w != 0 || ttype != MACH_MSG_TRAILER_FORMAT_0 || tsize != sizeof(mach_msg_max_trailer_t))
		*fail = 1;
}

static void check_source_cancel_from_handler(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c135.src", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int events = 0, cancel_runs = 0;
	char *order = calloc(1, 16);
	dispatch_source_t s = dispatch_source_create(DISPATCH_SOURCE_TYPE_DATA_ADD, 0, 0, q);
	dispatch_source_set_event_handler(s, ^{
		events++;
		strcat(order, "E");
		if (events == 1) dispatch_source_cancel(s);
	});
	dispatch_source_set_cancel_handler(s, ^{
		cancel_runs++;
		strcat(order, "C");
		dispatch_semaphore_signal(sem);
	});
	dispatch_resume(s);
	dispatch_source_merge_data(s, 1);
	dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_source_merge_data(s, 1);
	dispatch_semaphore_wait(sem, ms_from_now(100));
	detail_add(detail, cap, "events=%d cancels=%d order=%s tc=%lu",
			events, cancel_runs, order, (unsigned long)dispatch_source_testcancel(s));
	if (events != 1 || cancel_runs != 1 || strcmp(order, "EC") != 0) *fail = 1;
}

static void check_source_cancel_twice(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c135.src2", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int cancel_runs = 0;
	dispatch_source_t s = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, q);
	dispatch_source_set_event_handler(s, ^{});
	dispatch_source_set_cancel_handler(s, ^{
		cancel_runs++;
		dispatch_semaphore_signal(sem);
	});
	dispatch_resume(s);
	dispatch_source_cancel(s);
	dispatch_source_cancel(s);
	dispatch_semaphore_wait(sem, ms_from_now(2000));
	dispatch_semaphore_wait(sem, ms_from_now(100));
	detail_add(detail, cap, "cancels=%d tc=%lu", cancel_runs,
			(unsigned long)dispatch_source_testcancel(s));
	if (cancel_runs != 1) *fail = 1;
}

static void check_workloop(char *detail, size_t cap, int *fail)
{
	dispatch_workloop_t wl = dispatch_workloop_create("c135.wl");
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block char *order = calloc(1, 16);
	__block int same = 0;
	__block dispatch_queue_t seen = NULL;
	dispatch_async(wl, ^{
		strcat(order, "1");
		seen = dispatch_get_current_queue();
		same = (seen == wl);
	});
	dispatch_async(wl, ^{
		strcat(order, "2");
		dispatch_semaphore_signal(sem);
	});
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	detail_add(detail, cap, "wait=%ld order=%s same=%d label=%s", w, order, same,
			dispatch_queue_get_label(seen));
	if (w != 0 || strcmp(order, "12") != 0) *fail = 1;
}

static void check_qos_override(char *detail, size_t cap, int *fail)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block unsigned attr_qos = 0, block_qos = 0;
	dispatch_queue_attr_t attr = dispatch_queue_attr_make_with_qos_class(
			DISPATCH_QUEUE_SERIAL, QOS_CLASS_UTILITY, 0);
	dispatch_queue_t q = dispatch_queue_create("c135.qos", attr);
	dispatch_async(q, ^{
		attr_qos = (unsigned)qos_class_self();
		dispatch_block_t b = dispatch_block_create_with_qos_class(
				DISPATCH_BLOCK_ENFORCE_QOS_CLASS, QOS_CLASS_USER_INTERACTIVE, 0, ^{
			block_qos = (unsigned)qos_class_self();
			dispatch_semaphore_signal(sem);
		});
		dispatch_async(q, b);
	});
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	detail_add(detail, cap, "wait=%ld attr=%u block=%u", w, attr_qos, block_qos);
	if (w != 0 || attr_qos != QOS_CLASS_UTILITY || block_qos != QOS_CLASS_USER_INTERACTIVE)
		*fail = 1;
}

static void check_group_recursion(char *detail, size_t cap, int *fail)
{
	dispatch_group_t g = dispatch_group_create();
	dispatch_group_enter(g);
	dispatch_group_enter(g);
	int t1 = dispatch_group_wait(g, ms_from_now(100));
	dispatch_group_leave(g);
	int t2 = dispatch_group_wait(g, ms_from_now(100));
	dispatch_group_leave(g);
	int t3 = dispatch_group_wait(g, ms_from_now(100));
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int notify_runs = 0;
	dispatch_group_notify(g, dispatch_get_global_queue(0, 0), ^{
		notify_runs++;
		dispatch_semaphore_signal(sem);
	});
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	detail_add(detail, cap, "waits=%d,%d,%d notify=%d wait=%ld",
			t1 != 0, t2 != 0, t3 == 0, notify_runs, w);
	if (t1 == 0 || t2 == 0 || t3 != 0 || notify_runs != 1 || w != 0) *fail = 1;
}

static void check_data_destructor(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c135.data", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block atomic_int runs = 0;
	void *buf = malloc(8);
	memcpy(buf, "abcdefgh", 8);
	dispatch_data_t d = dispatch_data_create(buf, 8, q, ^{
		atomic_fetch_add(&runs, 1);
		dispatch_semaphore_signal(sem);
	});
	dispatch_data_t sub = dispatch_data_create_subrange(d, 2, 4);
	size_t sublen = dispatch_data_get_size(sub);
	int before = atomic_load(&runs);
	dispatch_release(d);
	int after_parent = atomic_load(&runs);
	long w0 = dispatch_semaphore_wait(sem, ms_from_now(100));
	dispatch_release(sub);
	long w1 = dispatch_semaphore_wait(sem, ms_from_now(2000));
	int after_sub = atomic_load(&runs);
	detail_add(detail, cap, "sub=%zu before=%d after_parent=%d w0_timeout=%d w1=%ld runs=%d",
			sublen, before, after_parent, w0 != 0, w1, after_sub);
	if (sublen != 4 || before != 0 || after_parent != 0 || w0 == 0 || w1 != 0 || after_sub != 1)
		*fail = 1;
}

static void check_data_concat_destructor(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c135.data2", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block atomic_int runs = 0;
	void *b1 = malloc(4), *b2 = malloc(3);
	dispatch_data_t d1 = dispatch_data_create(b1, 4, q, ^{
		atomic_fetch_add(&runs, 1);
		dispatch_semaphore_signal(sem);
	});
	dispatch_data_t d2 = dispatch_data_create(b2, 3, q, ^{
		atomic_fetch_add(&runs, 1);
		dispatch_semaphore_signal(sem);
	});
	dispatch_data_t c = dispatch_data_create_concat(d1, d2);
	size_t clen = dispatch_data_get_size(c);
	dispatch_release(d1);
	dispatch_release(d2);
	int before = atomic_load(&runs);
	dispatch_release(c);
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	long w2 = dispatch_semaphore_wait(sem, ms_from_now(100));
	detail_add(detail, cap, "size=%zu before=%d w=%ld w2_timeout=%d runs=%d",
			clen, before, w, w2 != 0, atomic_load(&runs));
	if (before != 0 || w != 0 || atomic_load(&runs) != 2) *fail = 1;
}

static void check_io_close_edges(char *detail, size_t cap, int *fail)
{
	char path[64];
	int fd = make_tmpfile(path, sizeof(path));
	if (fd < 0) { *fail = 1; detail_add(detail, cap, "mkstemp"); return; }
	(void)pwrite(fd, "0123456789", 10, 0);
	dispatch_queue_t q = dispatch_queue_create("c135.io", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int handler_runs = 0, handler_err = -1;
	dispatch_io_t io = dispatch_io_create(DISPATCH_IO_RANDOM, fd, q, ^(int e) {
		handler_runs++;
		handler_err = e;
		dispatch_semaphore_signal(sem);
	});
	dispatch_io_close(io, 0);
	dispatch_io_close(io, DISPATCH_IO_STOP);
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	long w2 = dispatch_semaphore_wait(sem, ms_from_now(100));
	__block int read_err = 0;
	__block int got = 0;
	dispatch_io_read(io, 0, 3, q, ^(bool done, dispatch_data_t data, int e) {
		(void)done; (void)data;
		read_err = e;
		if (done) dispatch_semaphore_signal(sem);
	});
	long w3 = dispatch_semaphore_wait(sem, ms_from_now(2000));
	detail_add(detail, cap, "w=%ld w2_timeout=%d runs=%d err=%d read_err=%d w3=%ld got=%d",
			w, w2 != 0, handler_runs, handler_err, read_err, w3, got);
	if (w != 0 || w2 == 0 || handler_runs != 1 || handler_err != 0) *fail = 1;
	dispatch_release(io);
	close(fd);
	unlink(path);
}

static void check_io_close_pending(char *detail, size_t cap, int *fail)
{
	char path[64];
	int fd = make_tmpfile(path, sizeof(path));
	if (fd < 0) { *fail = 1; detail_add(detail, cap, "mkstemp"); return; }
	(void)pwrite(fd, "0123456789", 10, 0);
	dispatch_queue_t q = dispatch_queue_create("c135.io2", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int close_err = -1, read_err = -1;
	__block size_t got = 0;
	dispatch_io_t io = dispatch_io_create(DISPATCH_IO_RANDOM, fd, q, ^(int e) {
		close_err = e;
		dispatch_semaphore_signal(sem);
	});
	dispatch_io_read(io, 0, 4, q, ^(bool done, dispatch_data_t data, int e) {
		if (data) got += dispatch_data_get_size(data);
		if (e) read_err = e;
		if (done) dispatch_semaphore_signal(sem);
	});
	dispatch_io_close(io, 0);
	long w = dispatch_semaphore_wait(sem, ms_from_now(2000));
	long w2 = dispatch_semaphore_wait(sem, ms_from_now(2000));
	detail_add(detail, cap, "w=%ld w2=%ld got=%zu read_err=%d close_err=%d",
			w, w2, got, read_err, close_err);
	if (w != 0 || w2 != 0 || got != 4) *fail = 1;
	dispatch_release(io);
	close(fd);
	unlink(path);
}

static void run_all(void)
{
	run_check("mach_trailer", check_mach_trailer);
	run_check("src_cancel_handler", check_source_cancel_from_handler);
	run_check("src_cancel_twice", check_source_cancel_twice);
	run_check("workloop", check_workloop);
	run_check("qos_override", check_qos_override);
	run_check("group_recursion", check_group_recursion);
	run_check("data_destructor", check_data_destructor);
	run_check("data_concat_dtor", check_data_concat_destructor);
	run_check("io_close_edges", check_io_close_edges);
	run_check("io_close_pending", check_io_close_pending);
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
		printf("C135-CHECK ERROR cannot open %s\n", path);
		fclose(tmp);
		return 2;
	}
	fseek(gf, 0, SEEK_END);
	long want_len = ftell(gf);
	fseek(gf, 0, SEEK_SET);
	char *want = malloc((size_t)want_len + 1);
	if (!want || fread(want, 1, (size_t)want_len, gf) != (size_t)want_len) {
		printf("C135-CHECK ERROR read\n");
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
		printf("C135-CHECK ERROR read\n");
		fclose(tmp);
		return 2;
	}
	got[got_len] = '\0';
	fclose(tmp);

	if (strcmp(want, got) == 0) {
		printf("C135-CHECK PASS\n");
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
				printf("C135-DIFF host: %.*s\n", (int)wl, w ? w : "");
				printf("C135-DIFF eden: %.*s\n", (int)gl, g ? g : "");
				shown++;
			}
		}
		w = we ? we + 1 : NULL;
		g = ge ? ge + 1 : NULL;
	}
	printf("C135-CHECK DIFF\n");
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
