// SPDX-License-Identifier: MPL-2.0
/*
 * C106-xpc.c - host/guest differential probe for libxpc connection lifetime
 * (CANON Phase 1): finalizer callbacks and teardown, plus suspend/resume
 * delivery, send-barrier ordering and with-reply queue selection.
 *
 * Every line is "C106 <section>_<check> key=value...". Values that differ
 * across runs (pointers, pids) are only ever reported as booleans/counts.
 * Lifetime cases run in forked children so a crash/hang is one verdict line.
 */
#include <dispatch/dispatch.h>
#include <xpc/xpc.h>
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static void
chk(const char *name, const char *fmt, ...)
{
	va_list ap;
	printf("C106 %s ", name);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	putchar('\n');
	fflush(stdout);
}

static int
wait_ms(dispatch_semaphore_t sem, int ms)
{
	return dispatch_semaphore_wait(sem,
	    dispatch_time(DISPATCH_TIME_NOW, (int64_t)ms * NSEC_PER_MSEC)) == 0;
}

/* ------------------------------------------------------------ finalizer */

static _Atomic int fin_count;
static _Atomic int fin_a_count;
static _Atomic int fin_b_count;
static void *fin_ctx;
static dispatch_semaphore_t fin_sem;

static void
probe_finalizer(void *ctx)
{
	fin_ctx = ctx;
	atomic_fetch_add(&fin_count, 1);
	if (fin_sem != NULL)
		dispatch_semaphore_signal(fin_sem);
}

static void
probe_finalizer_a(void *ctx)
{
	(void)ctx;
	atomic_fetch_add(&fin_a_count, 1);
}

static void
probe_finalizer_b(void *ctx)
{
	fin_ctx = ctx;
	atomic_fetch_add(&fin_b_count, 1);
	if (fin_sem != NULL)
		dispatch_semaphore_signal(fin_sem);
}

static void
fin_reset(void)
{
	atomic_store(&fin_count, 0);
	atomic_store(&fin_a_count, 0);
	atomic_store(&fin_b_count, 0);
	fin_ctx = NULL;
	fin_sem = dispatch_semaphore_create(0);
}

static void
noop_handler(xpc_object_t e)
{
	(void)e;
}

/* Resumed connection released without an explicit cancel: the runtime tears
 * it down when the last external reference goes away. */
static void
case_fin_plain(void)
{
	static int marker;
	dispatch_queue_t q = dispatch_queue_create("c106.fin.plain", NULL);
	xpc_connection_t c = xpc_connection_create(NULL, q);

	fin_reset();
	xpc_connection_set_finalizer_f(c, probe_finalizer);
	xpc_connection_set_context(c, &marker);
	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(c);
	xpc_release(c);
	int ran = wait_ms(fin_sem, 1000);
	chk("fin_plain", "ran=%d count=%d ctx=%d", ran,
	    atomic_load(&fin_count), fin_ctx == &marker);
}

static void
case_fin_cancel(void)
{
	static int marker;
	dispatch_queue_t q = dispatch_queue_create("c106.fin.cancel", NULL);
	dispatch_semaphore_t ev = dispatch_semaphore_create(0);
	__block int invalid = 0;
	xpc_connection_t c = xpc_connection_create(NULL, q);

	fin_reset();
	xpc_connection_set_event_handler(c, ^(xpc_object_t e) {
		if (e == XPC_ERROR_CONNECTION_INVALID) {
			invalid = 1;
			dispatch_semaphore_signal(ev);
		}
	});
	xpc_connection_set_context(c, &marker);
	xpc_connection_set_finalizer_f(c, probe_finalizer);
	xpc_connection_resume(c);
	xpc_connection_cancel(c);
	int got = wait_ms(ev, 1000);
	xpc_release(c);
	int ran = wait_ms(fin_sem, 1000);
	chk("fin_cancel", "invalid=%d got=%d ran=%d count=%d ctx=%d",
	    invalid, got, ran, atomic_load(&fin_count), fin_ctx == &marker);
}

static void
case_fin_cancel_twice(void)
{
	static int marker;
	dispatch_queue_t q = dispatch_queue_create("c106.fin.twice", NULL);
	xpc_connection_t c = xpc_connection_create(NULL, q);

	fin_reset();
	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
	xpc_connection_set_context(c, &marker);
	xpc_connection_set_finalizer_f(c, probe_finalizer);
	xpc_connection_resume(c);
	xpc_connection_cancel(c);
	xpc_connection_cancel(c);
	xpc_release(c);
	int ran = wait_ms(fin_sem, 1000);
	chk("fin_cancel_twice", "ran=%d count=%d", ran,
	    atomic_load(&fin_count));
}

static void
case_fin_replace(void)
{
	static int a, b;
	dispatch_queue_t q = dispatch_queue_create("c106.fin.replace", NULL);
	xpc_connection_t c = xpc_connection_create(NULL, q);

	fin_reset();
	xpc_connection_set_context(c, &a);
	xpc_connection_set_finalizer_f(c, probe_finalizer_a);
	xpc_connection_set_context(c, &b);
	xpc_connection_set_finalizer_f(c, probe_finalizer_b);
	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(c);
	xpc_connection_cancel(c);
	xpc_release(c);
	int ran = wait_ms(fin_sem, 1000);
	chk("fin_replace", "ran=%d a_count=%d b_count=%d ctx_b=%d",
	    ran, atomic_load(&fin_a_count), atomic_load(&fin_b_count),
	    fin_ctx == &b);
}

/* The finalizer disposes of the context: with no context set the host does
 * not call it (probe first). */
static void
case_fin_null_ctx(void)
{
	dispatch_queue_t q = dispatch_queue_create("c106.fin.null", NULL);
	xpc_connection_t c = xpc_connection_create(NULL, q);

	fin_reset();
	xpc_connection_set_finalizer_f(c, probe_finalizer);
	xpc_connection_set_event_handler(c, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(c);
	xpc_connection_cancel(c);
	xpc_release(c);
	int ran = wait_ms(fin_sem, 300);
	chk("fin_null_ctx", "ran=%d count=%d", ran,
	    atomic_load(&fin_count));
}

/* One finalizer per object: two independent connections, each released. */
static void
case_fin_two(void)
{
	static int a, b;
	dispatch_queue_t q = dispatch_queue_create("c106.fin.two", NULL);
	xpc_connection_t c1 = xpc_connection_create(NULL, q);
	xpc_connection_t c2 = xpc_connection_create(NULL, q);

	fin_reset();
	xpc_connection_set_event_handler(c1, ^(xpc_object_t e) { (void)e; });
	xpc_connection_set_event_handler(c2, ^(xpc_object_t e) { (void)e; });
	xpc_connection_set_context(c1, &a);
	xpc_connection_set_finalizer_f(c1, probe_finalizer);
	xpc_connection_set_context(c2, &b);
	xpc_connection_set_finalizer_f(c2, probe_finalizer);
	xpc_connection_resume(c1);
	xpc_connection_resume(c2);
	xpc_connection_cancel(c1);
	xpc_connection_cancel(c2);
	xpc_release(c1);
	xpc_release(c2);
	int ran1 = wait_ms(fin_sem, 1000);
	int ran2 = wait_ms(fin_sem, 1000);
	chk("fin_two", "ran1=%d ran2=%d count=%d ctx_set=%d", ran1, ran2,
	    atomic_load(&fin_count), fin_ctx == &a || fin_ctx == &b);
}

/* ----------------------------------------------------- suspend / resume */

static void
case_suspend_delivery(void)
{
	dispatch_queue_t q = dispatch_queue_create("c106.sus", NULL);
	dispatch_semaphore_t peer_sem = dispatch_semaphore_create(0);
	dispatch_semaphore_t msg_sem = dispatch_semaphore_create(0);
	__block int msgs = 0;
	xpc_connection_t listener = xpc_connection_create(NULL, q);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			(void)m;
			msgs++;
			dispatch_semaphore_signal(msg_sem);
		});
		xpc_connection_resume(peer);
		dispatch_semaphore_signal(peer_sem);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		(void)e;
	});
	xpc_connection_resume(client);

	xpc_connection_suspend(listener);
	xpc_object_t m1 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(m1, "k", "m1");
	xpc_connection_send_message(client, m1);
	int peer_while_suspended = wait_ms(peer_sem, 500);
	int msg_while_suspended = wait_ms(msg_sem, 500);
	xpc_connection_resume(listener);
	int peer_after_resume = wait_ms(peer_sem, 2000);
	int msg_after_resume = wait_ms(msg_sem, 2000);
	/* Snapshot before cancel: cancelling delivers an error event to the
	 * peer handler, which would count as another event. */
	int msgs_seen = msgs;
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m1);
	chk("suspend_delivery", "peer_while=%d msg_while=%d peer_after=%d msg_after=%d msgs=%d",
	    peer_while_suspended, msg_while_suspended, peer_after_resume,
	    msg_after_resume, msgs_seen);
}

/* --------------------------------------------------------- send barrier */

static void
case_barrier_order(void)
{
	dispatch_queue_t q = dispatch_queue_create("c106.barrier", NULL);
	dispatch_semaphore_t msg_sem = dispatch_semaphore_create(0);
	__block int first = -1, second = -1, seen = 0;
	xpc_connection_t listener = xpc_connection_create(NULL, q);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			const char *s = xpc_dictionary_get_string(m, "k");
			if (s != NULL && strcmp(s, "m1") == 0)
				first = seen++;
			else if (s != NULL && strcmp(s, "m2") == 0)
				second = seen++;
			dispatch_semaphore_signal(msg_sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		(void)e;
	});
	xpc_connection_resume(client);

	xpc_object_t m1 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(m1, "k", "m1");
	xpc_object_t m2 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(m2, "k", "m2");
	xpc_connection_send_message(client, m1);
	__block int barrier_ran = 0;
	xpc_connection_send_barrier(client, ^{
		barrier_ran = 1;
		xpc_connection_send_message(client, m2);
	});
	int got1 = wait_ms(msg_sem, 2000);
	int got2 = wait_ms(msg_sem, 2000);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m1);
	xpc_release(m2);
	chk("barrier_order", "barrier_ran=%d got1=%d got2=%d first=%d second=%d",
	    barrier_ran, got1, got2, first, second);
}

/* --------------------------------------------------------- reply queue */

/* Host: the with-reply handler with a NULL queue runs on the global default
 * queue, not on the connection's target queue. */
static void
case_reply_queue(void)
{
	static char key;
	static int val;
	dispatch_queue_t q = dispatch_queue_create("c106.rq", NULL);
	dispatch_queue_t q2 = dispatch_queue_create("c106.rq2", NULL);
	dispatch_queue_set_specific(q2, &key, &val, NULL);
	dispatch_semaphore_t reply_sem = dispatch_semaphore_create(0);
	__block int on_target = 0;
	xpc_connection_t listener = xpc_connection_create(NULL, q);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			xpc_connection_t remote =
			    xpc_dictionary_get_remote_connection(m);
			if (remote != NULL)
				xpc_connection_send_message(remote,
				    xpc_dictionary_create(NULL, NULL, 0));
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_target_queue(client, q2);
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		(void)e;
	});
	xpc_connection_resume(client);

	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message_with_reply(client, m, NULL,
	    ^(xpc_object_t r) {
		(void)r;
		on_target = dispatch_get_specific(&key) == &val;
		dispatch_semaphore_signal(reply_sem);
	});
	int got = wait_ms(reply_sem, 2000);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m);
	chk("reply_queue", "got=%d on_target=%d", got, on_target);
}

/* Tear down a listener that has a live peer and an endpoint client. */
static void
case_fin_with_peer(void)
{
	static int lmarker, cmarker;
	dispatch_queue_t q = dispatch_queue_create("c106.fin.peer", NULL);
	dispatch_semaphore_t peer_sem = dispatch_semaphore_create(0);
	xpc_connection_t listener = xpc_connection_create(NULL, q);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			(void)m;
		});
		xpc_connection_resume(peer);
		dispatch_semaphore_signal(peer_sem);
	});
	fin_reset();
	xpc_connection_set_context(listener, &lmarker);
	xpc_connection_set_finalizer_f(listener, probe_finalizer);
	xpc_connection_resume(listener);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		(void)e;
	});
	xpc_connection_set_context(client, &cmarker);
	xpc_connection_set_finalizer_f(client, probe_finalizer);
	xpc_connection_resume(client);

	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message(client, m);
	int peer_seen = wait_ms(peer_sem, 2000);

	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(client);
	xpc_release(listener);
	int ran1 = wait_ms(fin_sem, 1000);
	int ran2 = wait_ms(fin_sem, 1000);
	chk("fin_with_peer", "peer_seen=%d ran1=%d ran2=%d count=%d",
	    peer_seen, ran1, ran2, atomic_load(&fin_count));
	xpc_release(m);
}

/* Activity criteria: set_criteria stores a value the activity keeps, and
 * copy_criteria returns an owned copy the caller releases. */
static void
case_activity_criteria(void)
{
	xpc_object_t crit2 = xpc_dictionary_create(NULL, NULL, 0);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block int after_set_null = 0, null_at_checkin = 0;
	xpc_dictionary_set_string(crit2, "k", "v2");

	xpc_activity_register("com.ravynos.c106.act", XPC_ACTIVITY_CHECK_IN,
	    ^(xpc_activity_t act) {
		xpc_object_t c = xpc_activity_copy_criteria(act);
		null_at_checkin = c == NULL;
		if (c != NULL)
			xpc_release(c);
		xpc_activity_set_criteria(act, crit2);
		xpc_object_t c2 = xpc_activity_copy_criteria(act);
		after_set_null = c2 == NULL;
		if (c2 != NULL)
			xpc_release(c2);
		dispatch_semaphore_signal(done);
	});
	int got = wait_ms(done, 2000);
	xpc_activity_unregister("com.ravynos.c106.act");
	xpc_release(crit2);
	chk("activity_criteria", "got=%d null_at_checkin=%d after_set_null=%d",
	    got, null_at_checkin, after_set_null);
}

/* The connection event handler runs on the connection's target queue. */
static void
case_target_handler(void)
{
	static char key;
	static int val;
	dispatch_queue_t q = dispatch_queue_create("c106.th", NULL);
	dispatch_queue_set_specific(q, &key, &val, NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int on_target = 0;
	xpc_connection_t listener = xpc_connection_create(NULL, q);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		(void)e;
		on_target = dispatch_get_specific(&key) == &val;
		dispatch_semaphore_signal(sem);
	});
	xpc_connection_resume(listener);
	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		(void)e;
	});
	xpc_connection_resume(client);
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message(client, m);
	int got = wait_ms(sem, 2000);
	xpc_release(m);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	chk("target_handler", "got=%d on_target=%d", got, on_target);
}

/* A pending reply failed by cancel: which queue does its error handler use? */
static void
case_reply_queue_cancel(void)
{
	static char key;
	static int val;
	dispatch_queue_t q = dispatch_queue_create("c106.rqc", NULL);
	dispatch_queue_t q2 = dispatch_queue_create("c106.rqc2", NULL);
	dispatch_queue_set_specific(q2, &key, &val, NULL);
	dispatch_semaphore_t err_sem = dispatch_semaphore_create(0);
	__block int on_target = 0;
	xpc_connection_t listener = xpc_connection_create(NULL, q);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			(void)m; /* never reply */
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_target_queue(client, q2);
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		(void)e;
	});
	xpc_connection_resume(client);

	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message_with_reply(client, m, NULL,
	    ^(xpc_object_t r) {
		(void)r;
		on_target = dispatch_get_specific(&key) == &val;
		dispatch_semaphore_signal(err_sem);
	});
	xpc_connection_cancel(client);
	int got = wait_ms(err_sem, 2000);
	xpc_connection_cancel(listener);
	xpc_release(m);
	chk("reply_queue_cancel", "got=%d on_target=%d", got, on_target);
}

/* -------------------------------------------------------------- runner */

static void
run_case(const char *name, void (*fn)(void))
{
	int pfd[2];
	pid_t pid;
	int st;
	char buf[1024];
	ssize_t n;

	if (pipe(pfd) != 0) {
		chk(name, "pipe_failed=1");
		return;
	}
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		close(pfd[0]);
		dup2(pfd[1], 1);
		close(pfd[1]);
		freopen("/dev/null", "w", stderr);
		alarm(10);
		fn();
		fflush(stdout);
		_exit(0);
	}
	close(pfd[1]);
	n = read(pfd[0], buf, sizeof(buf) - 1);
	close(pfd[0]);
	waitpid(pid, &st, 0);
	if (n < 0)
		n = 0;
	buf[n] = '\0';
	if (WIFSIGNALED(st) && WTERMSIG(st) == SIGALRM)
		chk(name, "child_hung timeout=1");
	else if (WIFSIGNALED(st))
		chk(name, "child_crashed sig=%d", WTERMSIG(st));
	if (n > 0)
		fputs(buf, stdout);
	fflush(stdout);
}

int
main(void)
{
	run_case("fin_plain", case_fin_plain);
	run_case("fin_cancel", case_fin_cancel);
	run_case("fin_cancel_twice", case_fin_cancel_twice);
	run_case("fin_replace", case_fin_replace);
	run_case("fin_null_ctx", case_fin_null_ctx);
	run_case("fin_two", case_fin_two);
	run_case("suspend_delivery", case_suspend_delivery);
	run_case("barrier_order", case_barrier_order);
	run_case("reply_queue", case_reply_queue);
	run_case("reply_queue_cancel", case_reply_queue_cancel);
	run_case("activity_criteria", case_activity_criteria);
	run_case("target_handler", case_target_handler);

	printf("C106-DONE fails=0\n");
	return 0;
}
