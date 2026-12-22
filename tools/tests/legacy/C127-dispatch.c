// SPDX-License-Identifier: MPL-2.0
// C127 differential probe: libdispatch breadth 10 - mach_send/mach_recv and
// memorypressure sources, QoS floor (queue/workloop/source), dispatch_debug/
// debugv, and the remaining public _f entry points (after, apply, async_and_wait,
// barrier, group, once, source handlers), queue attr autorelease frequency and
// dispatch_allow_send_signals. Each check runs in a forked child with an alarm;
// output is deterministic: C127 <id> PASS|FAIL|CRASH|TIMEOUT <detail>.
// C127x lines are tracked expected differences filtered by the gate.

#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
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

// Public macOS SDK declarations the ravynOS SDK predates; repeated verbatim
// from the macOS SDK headers. Probe asset only.
extern void dispatch_set_finalizer_f(dispatch_object_t object,
		dispatch_function_t finalizer);
extern dispatch_queue_t dispatch_get_current_queue(void);
extern int dispatch_allow_send_signals(int preserve_signum);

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
		printf("C127 %s CRASH pipe\n", name);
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
		printf("C127 %s TIMEOUT\n", name);
		return;
	}
	waitpid(pid, &st, 0);
	buf[used] = '\0';
	if (used == 0) {
		printf("C127 %s CRASH\n", name);
		return;
	}
	printf("C127 %s %s\n", name, buf);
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

#pragma mark source checks

static void check_src_mach_recv(char *detail, size_t cap, int *fail)
{
	mach_port_t port = MACH_PORT_NULL;
	if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port) != 0) {
		*fail = 1;
		return;
	}
	dispatch_queue_t q = dispatch_queue_create("c127.recv", NULL);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_MACH_RECV,
			port, 0, q);
	if (!src) { *fail = 1; dispatch_release(q); return; }
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block unsigned long data = 0;
	__block int msgid = -1, mr = -2;
	dispatch_source_set_event_handler(src, ^{
		data = dispatch_source_get_data(src);
		union { mach_msg_header_t hdr; char buf[256]; } u = { { 0 } };
		mr = (int)mach_msg(&u.hdr, MACH_RCV_MSG, 0, sizeof(u.buf), port, 100,
				MACH_PORT_NULL);
		msgid = (int)u.hdr.msgh_id;
		dispatch_source_cancel(src);
	});
	dispatch_source_set_cancel_handler(src, ^{
		dispatch_semaphore_signal(done);
	});
	dispatch_activate(src);
	mach_msg_header_t msg = { 0 };
	msg.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MAKE_SEND, 0);
	msg.msgh_size = sizeof(msg);
	msg.msgh_remote_port = port;
	msg.msgh_id = 0x1234;
	mach_msg_return_t sent = mach_msg_send(&msg);
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	dispatch_release(src);
	dispatch_release(q);
	mach_port_mod_refs(mach_task_self(), port, MACH_PORT_RIGHT_RECEIVE, -1);
	*fail = waited != 0 || sent != 0 || data != 0x2 || msgid != 0x1234 || mr != 0;
	detail_add(detail, cap, "data=0x%lx id=0x%x mr=%d sent=%d wait=%ld",
			data, msgid, mr, (int)sent, waited);
}

static void check_src_mach_send(char *detail, size_t cap, int *fail)
{
	mach_port_t port = MACH_PORT_NULL;
	if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port) != 0) {
		*fail = 1;
		return;
	}
	mach_port_insert_right(mach_task_self(), port, port, MACH_MSG_TYPE_MAKE_SEND);
	dispatch_queue_t q = dispatch_queue_create("c127.send", NULL);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_MACH_SEND,
			port, DISPATCH_MACH_SEND_DEAD, q);
	if (!src) { *fail = 1; dispatch_release(q); return; }
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block unsigned long data = 0;
	__block int fired = 0;
	dispatch_source_set_event_handler(src, ^{
		fired = 1;
		data = dispatch_source_get_data(src);
		dispatch_source_cancel(src);
	});
	dispatch_source_set_cancel_handler(src, ^{
		dispatch_semaphore_signal(done);
	});
	dispatch_activate(src);
	mach_port_mod_refs(mach_task_self(), port, MACH_PORT_RIGHT_RECEIVE, -1);
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	unsigned long handle = dispatch_source_get_handle(src);
	dispatch_release(src);
	dispatch_release(q);
	*fail = waited != 0 || fired != 1 || data != DISPATCH_MACH_SEND_DEAD ||
			handle != (unsigned long)port;
	detail_add(detail, cap, "fired=%d data=0x%lx handle_ok=%d wait=%ld",
			fired, data, handle == (unsigned long)port, waited);
}

static void check_src_memorypressure(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c127.mp", NULL);
	dispatch_source_t src = dispatch_source_create(
			DISPATCH_SOURCE_TYPE_MEMORYPRESSURE, 0,
			DISPATCH_MEMORYPRESSURE_NORMAL | DISPATCH_MEMORYPRESSURE_WARN |
			DISPATCH_MEMORYPRESSURE_CRITICAL, q);
	if (!src) { *fail = 1; dispatch_release(q); return; }
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int events = 0;
	dispatch_source_set_event_handler(src, ^{ events++; });
	dispatch_source_set_cancel_handler(src, ^{
		dispatch_semaphore_signal(done);
	});
	unsigned long handle = dispatch_source_get_handle(src);
	unsigned long before = dispatch_source_get_data(src);
	dispatch_activate(src);
	long early = dispatch_semaphore_wait(done, ms_from_now(300));
	dispatch_source_cancel(src);
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	int tc = dispatch_source_testcancel(src) != 0;
	dispatch_release(src);
	dispatch_release(q);
	*fail = handle != 0 || before != 0 || early == 0 || events != 0 ||
			waited != 0 || !tc;
	detail_add(detail, cap,
			"handle=%lu data_before=0x%lx event_in_300ms=%d events=%d "
			"cancel_wait=%ld testcancel=%d",
			handle, before, early == 0, events, waited, tc);
}

#pragma mark qos floor checks

static void check_qos_floor_queue(char *detail, size_t cap, int *fail)
{
	// dispatch_set_qos_class_floor requires an inactive object; queues are
	// born active unless created with the initially-inactive attribute.
	dispatch_queue_attr_t attr = dispatch_queue_attr_make_with_qos_class(
			dispatch_queue_attr_make_initially_inactive(NULL),
			QOS_CLASS_DEFAULT, 0);
	dispatch_queue_t q = dispatch_queue_create("c127.qfq", attr);
	dispatch_set_qos_class_floor(q, QOS_CLASS_UTILITY, 0);
	dispatch_activate(q);
	__block int cls = -1;
	dispatch_sync(q, ^{ cls = (int)qos_class_self(); });
	dispatch_release(q);
	int ge = cls >= (int)QOS_CLASS_UTILITY;
	*fail = !ge;
	detail_add(detail, cap, "no_trap ge_floor=%d", ge);
}

static void check_qos_floor_wl(char *detail, size_t cap, int *fail)
{
	dispatch_workloop_t wl = dispatch_workloop_create_inactive("c127.wlf");
	dispatch_set_qos_class_floor(wl, QOS_CLASS_BACKGROUND, 0);
	dispatch_activate(wl);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block struct { char s[8]; } order;
	order.s[0] = '\0';
	dispatch_async(wl, ^{ strcat(order.s, "1"); });
	dispatch_async(wl, ^{
		strcat(order.s, "2");
		dispatch_semaphore_signal(done);
	});
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	int label_ok = strcmp(dispatch_queue_get_label(wl), "c127.wlf") == 0;
	dispatch_release(wl);
	// The item QoS is the submitter's and the floor only raises it, so the
	// exact class depends on the caller thread: pin order/label, not the class.
	*fail = waited != 0 || strcmp(order.s, "12") != 0 || !label_ok;
	detail_add(detail, cap, "order=%s label=%d wait=%ld",
			order.s, label_ok, waited);
}

static void check_qos_floor_source(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c127.qfs", NULL);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,
			0, 0, q);
	dispatch_set_qos_class_floor(src, QOS_CLASS_UTILITY, 0);
	dispatch_source_set_timer(src, ms_from_now(1), 0, 0);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int cls = -1, fired = 0;
	dispatch_source_set_event_handler(src, ^{
		fired = 1;
		cls = (int)qos_class_self();
		dispatch_semaphore_signal(done);
	});
	dispatch_activate(src);
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	dispatch_source_cancel(src);
	dispatch_release(src);
	dispatch_release(q);
	*fail = waited != 0 || fired != 1 || cls != (int)QOS_CLASS_UTILITY;
	detail_add(detail, cap, "fired=%d class=%d want=%d wait=%ld",
			fired, cls, (int)QOS_CLASS_UTILITY, waited);
}

#pragma mark debug checks

static void normalize_debug(const char *in, char *out, size_t cap)
{
	size_t o = 0;
	const char *p = in;
	out[0] = '\0';
	while (*p && o + 1 < cap) {
		const char *e = strchr(p, '\n');
		size_t len = e ? (size_t)(e - p) : strlen(p);
		if (!(len > 0 && strstr(p, "log file opened"))) {
			const char *s = p;
			while (s < p + len && (*s == ' ' || *s == '\t')) s++;
			while (s < p + len && *s >= '0' && *s <= '9') s++;
			while (s < p + len && (*s == ' ' || *s == '\t')) s++;
			if ((size_t)(p + len - s) > 11 &&
					strncmp(s, "libdispatch: ", 13) == 0) {
				s += 13;
			}
			for (const char *c = s; c < p + len && o + 1 < cap; c++) {
				if (c + 1 < p + len && c[0] == '0' && c[1] == 'x') {
					const char *h = c + 2;
					while (h < p + len && ((*h >= '0' && *h <= '9') ||
							(*h >= 'a' && *h <= 'f'))) h++;
					o += (size_t)snprintf(out + o, cap - o, "0xH");
					c = h - 1;
				} else if (*c >= '0' && *c <= '9') {
					while (c + 1 < p + len && c[1] >= '0' && c[1] <= '9') c++;
					o += (size_t)snprintf(out + o, cap - o, "N");
				} else {
					out[o++] = *c;
					out[o] = '\0';
				}
			}
			if (o + 1 < cap) out[o++] = '\n';
			out[o] = '\0';
		}
		if (!e) break;
		p = e + 1;
	}
}

static void debugv_helper(dispatch_object_t o, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	dispatch_debugv(o, fmt, ap);
	va_end(ap);
}

static void check_debug(char *detail, size_t cap, int *fail)
{
	int fds[2];
	if (pipe(fds) != 0) { *fail = 1; return; }
	int saved = dup(STDERR_FILENO);
	dup2(fds[1], STDERR_FILENO);
	close(fds[1]);
	dispatch_queue_t q = dispatch_queue_create("c.dbg", NULL);
	dispatch_debug(q, "hello %d", 42);
	debugv_helper(q, "via %d %s", 7, "v");
	dup2(saved, STDERR_FILENO);
	close(saved);
	char raw[2048] = "";
	size_t used = 0;
	for (;;) {
		ssize_t n = read(fds[0], raw + used, sizeof(raw) - 1 - used);
		if (n <= 0) break;
		used += (size_t)n;
		if (used >= sizeof(raw) - 1) break;
	}
	close(fds[0]);
	raw[used] = '\0';
	char norm[4096];
	normalize_debug(raw, norm, sizeof(norm));
	int label = strstr(norm, "c.dbg[") != NULL;
	int msg = strstr(norm, "hello N") != NULL;
	int vmsg = strstr(norm, "via N v") != NULL;
	dispatch_release(q);
	*fail = !label || !msg || !vmsg;
	detail_add(detail, cap, "label=%d msg=%d vmsg=%d", label, msg, vmsg);
}

#pragma mark _f entry point checks

struct after_ctx { int ran; dispatch_semaphore_t sem; };

static void after_f_cb(void *ctx)
{
	struct after_ctx *c = ctx;
	c->ran = 1;
	dispatch_semaphore_signal(c->sem);
}

static void check_after_f(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c127.after", NULL);
	struct after_ctx c = { 0, dispatch_semaphore_create(0) };
	__block struct { char s[8]; } order;
	order.s[0] = '\0';
	dispatch_after_f(ms_from_now(50), q, &c, after_f_cb);
	dispatch_async(q, ^{ strcat(order.s, "A"); });
	long waited = dispatch_semaphore_wait(c.sem, ms_from_now(2000));
	int immediate_first = strcmp(order.s, "A") == 0;
	dispatch_sync(q, ^{});
	dispatch_release(q);
	*fail = waited != 0 || c.ran != 1 || !immediate_first;
	detail_add(detail, cap, "ran=%d immediate_first=%d wait=%ld",
			c.ran, immediate_first, waited);
}

static void apply_f_cb(void *ctx, size_t i)
{
	int *counts = ctx;
	counts[i]++;
}

static void check_apply_f(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c127.apply", NULL);
	int counts[8] = { 0 };
	dispatch_apply_f(8, q, counts, apply_f_cb);
	dispatch_release(q);
	int sum = 0, once = 1;
	for (int i = 0; i < 8; i++) {
		sum += counts[i];
		if (counts[i] != 1) once = 0;
	}
	*fail = sum != 8 || !once;
	detail_add(detail, cap, "sum=%d each_once=%d", sum, once);
}

static void async_and_wait_f_cb(void *ctx)
{
	int *ran = ctx;
	*ran = 1;
}

static void check_async_and_wait_f(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c127.aaw", NULL);
	int ran = 0;
	dispatch_async_and_wait_f(q, &ran, async_and_wait_f_cb);
	dispatch_release(q);
	*fail = ran != 1;
	detail_add(detail, cap, "ran=%d", ran);
}

static void order_cb_A(void *ctx) { strcat((char *)ctx, "A"); }
static void order_cb_B(void *ctx) { strcat((char *)ctx, "B"); }
static void order_cb_C(void *ctx) { strcat((char *)ctx, "C"); }
static void order_cb_D(void *ctx) { strcat((char *)ctx, "D"); }

static void check_barrier_f(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t cq = dispatch_queue_create("c127.bar",
			DISPATCH_QUEUE_CONCURRENT);
	char order[8] = "";
	dispatch_async_f(cq, order, order_cb_A);
	dispatch_barrier_async_f(cq, order, order_cb_B);
	dispatch_async_f(cq, order, order_cb_C);
	dispatch_barrier_sync_f(cq, order, order_cb_D);
	int match = strcmp(order, "ABCD") == 0;
	dispatch_release(cq);
	*fail = !match;
	detail_add(detail, cap, "order=%s", order);
}

struct group_ctx { dispatch_semaphore_t sem; int ran; };

static void group_async_f_cb(void *ctx)
{
	struct group_ctx *c = ctx;
	c->ran |= 1;
}

static void group_notify_f_cb(void *ctx)
{
	struct group_ctx *c = ctx;
	c->ran |= 2;
	dispatch_semaphore_signal(c->sem);
}

static void check_group_f(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c127.grp", NULL);
	dispatch_group_t g = dispatch_group_create();
	struct group_ctx c = { dispatch_semaphore_create(0), 0 };
	dispatch_group_async_f(g, q, &c, group_async_f_cb);
	dispatch_group_notify_f(g, q, &c, group_notify_f_cb);
	long waited = dispatch_semaphore_wait(c.sem, ms_from_now(2000));
	dispatch_release(g);
	dispatch_release(q);
	*fail = waited != 0 || c.ran != 3;
	detail_add(detail, cap, "ran=%d wait=%ld", c.ran, waited);
}

static void once_f_cb(void *ctx)
{
	int *count = ctx;
	(*count)++;
}

static void check_once_f(char *detail, size_t cap, int *fail)
{
	static dispatch_once_t pred;
	int count = 0;
	dispatch_once_f(&pred, &count, once_f_cb);
	dispatch_once_f(&pred, &count, once_f_cb);
	*fail = count != 1;
	detail_add(detail, cap, "count=%d", count);
}

static void check_attr_autorelease(char *detail, size_t cap, int *fail)
{
	dispatch_queue_attr_t attr = dispatch_queue_attr_make_with_autorelease_frequency(
			NULL, DISPATCH_AUTORELEASE_FREQUENCY_NEVER);
	dispatch_queue_t q = dispatch_queue_create("c127.arf", attr);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int ran = 0;
	dispatch_async(q, ^{ ran = 1; dispatch_semaphore_signal(done); });
	long waited = dispatch_semaphore_wait(done, ms_from_now(2000));
	int label_ok = strcmp(dispatch_queue_get_label(q), "c127.arf") == 0;
	dispatch_release(q);
	*fail = waited != 0 || ran != 1 || !label_ok;
	detail_add(detail, cap, "ran=%d label=%d wait=%ld", ran, label_ok, waited);
}

struct src_ctx {
	int reg, ev, cancel;
	dispatch_semaphore_t sem;
};

static dispatch_source_t src_handlers_src;

static void src_event_f(void *ctx)
{
	struct src_ctx *c = ctx;
	c->ev++;
	dispatch_source_cancel(src_handlers_src);
	dispatch_semaphore_signal(c->sem);
}

static void src_cancel_f(void *ctx)
{
	struct src_ctx *c = ctx;
	c->cancel = 1;
	dispatch_semaphore_signal(c->sem);
}

static void src_registration_f(void *ctx)
{
	struct src_ctx *c = ctx;
	c->reg = 1;
}

static void check_source_handlers_f(char *detail, size_t cap, int *fail)
{
	dispatch_queue_t q = dispatch_queue_create("c127.shf", NULL);
	dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER,
			0, 0, q);
	struct src_ctx c = { 0, 0, 0, dispatch_semaphore_create(0) };
	src_handlers_src = src;
	dispatch_set_context(src, &c);
	dispatch_source_set_registration_handler_f(src, src_registration_f);
	dispatch_source_set_event_handler_f(src, src_event_f);
	dispatch_source_set_cancel_handler_f(src, src_cancel_f);
	dispatch_source_set_timer(src, ms_from_now(1), 0, 0);
	dispatch_activate(src);
	long waited = dispatch_semaphore_wait(c.sem, ms_from_now(2000));
	dispatch_source_cancel(src);
	long cwaited = dispatch_semaphore_wait(c.sem, ms_from_now(2000));
	dispatch_release(src);
	dispatch_release(q);
	*fail = waited != 0 || cwaited != 0 || c.reg != 1 || c.ev < 1 || c.cancel != 1;
	detail_add(detail, cap, "reg=%d ev=%d cancel=%d wait=%ld cwait=%ld",
			c.reg, c.ev, c.cancel, waited, cwaited);
}

static void check_allow_send_signals(char *detail, size_t cap, int *fail)
{
	int r1 = dispatch_allow_send_signals(1);
	int r0 = dispatch_allow_send_signals(0);
	*fail = r1 != 0 || r0 != 0;
	detail_add(detail, cap, "ret1=%d ret0=%d", r1, r0);
}

#pragma mark main

static void run_all(void)
{
	run_check("src_mach_recv", check_src_mach_recv);
	run_check("src_mach_send", check_src_mach_send);
	run_check("src_memorypressure", check_src_memorypressure);

	run_check("qos_floor_queue", check_qos_floor_queue);
	run_check("qos_floor_wl", check_qos_floor_wl);
	run_check("qos_floor_source", check_qos_floor_source);

	run_check("debug", check_debug);

	run_check("after_f", check_after_f);
	run_check("apply_f", check_apply_f);
	run_check("async_and_wait_f", check_async_and_wait_f);
	run_check("barrier_f", check_barrier_f);
	run_check("group_f", check_group_f);
	run_check("once_f", check_once_f);
	run_check("attr_autorelease", check_attr_autorelease);
	run_check("source_handlers_f", check_source_handlers_f);
	run_check("allow_send_signals", check_allow_send_signals);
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
		printf("C127-CHECK ERROR cannot open %s\n", path);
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
		printf("C127-CHECK ERROR read\n");
		free(want); free(got);
		return 2;
	}
	if (strcmp(want, got) == 0) {
		printf("C127-CHECK PASS\n");
		free(want); free(got);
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
				printf("C127-DIFF host: %.*s\n", (int)wl, w ? w : "");
				printf("C127-DIFF eden: %.*s\n", (int)gl, g ? g : "");
				shown++;
			}
		}
		if (we) w = we + 1;
		else w = NULL;
		if (ge) g = ge + 1;
		else g = NULL;
	}
	printf("C127-CHECK DIFF\n");
	free(want); free(got);
	return 1;
}

int main(int argc, char **argv)
{
	// libdispatch reads LIBDISPATCH_LOG when its logging initializes, which on
	// some builds happens before main: re-exec once with it in the environment.
	if (!getenv("LIBDISPATCH_LOG")) {
		setenv("LIBDISPATCH_LOG", "stderr", 1);
		execv(argv[0], argv);
	}
	if (argc == 3 && strcmp(argv[1], "--check") == 0) {
		return check_golden(argv[2]);
	}
	run_all();
	return 0;
}
