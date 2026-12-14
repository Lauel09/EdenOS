// SPDX-License-Identifier: MPL-2.0
/*
 * C14-xpc-dispatch.c - CANON Phase 1 host/guest differential probe for
 * libdispatch and libxpc (<2s, no network).
 *
 * One binary, built with the host SDK and run unmodified in the guest.
 * Every line is "C14 <section>_<check> key=value..."; the classifier
 * tools/tests/C14-classify.py compares host and guest output per check.
 * Nothing depends on pid, time, hostname or the executable's path.
 *
 * Usage: C14-xpc-dispatch
 */
#include <dispatch/dispatch.h>
#include <xpc/xpc.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

extern const char *xpc_type_get_name(xpc_type_t type);

static int fails;

static void
chk(const char *name, const char *fmt, ...)
{
	va_list ap;
	printf("C14 %s ", name);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	putchar('\n');
	fflush(stdout);
}

static void
watchdog(int sig)
{
	(void)sig;
	printf("C14-DONE fails=99 watchdog=1\n");
	fflush(stdout);
	_exit(3);
}

static long
wait_ms(dispatch_semaphore_t sem, long ms)
{
	return dispatch_semaphore_wait(sem,
	    dispatch_time(DISPATCH_TIME_NOW, ms * 1000000LL));
}

static void
sec_dispatch(void)
{
	dispatch_queue_t serial = dispatch_queue_create("c14.serial", NULL);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int order = 0;
	__block int n = 0;
	for (int i = 0; i < 3; i++) {
		dispatch_async(serial, ^{
			order = order * 10 + (i + 1);
			if (++n == 3)
				dispatch_semaphore_signal(sem);
		});
	}
	int rc = wait_ms(sem, 2000) == 0;
	chk("d_serial", "order=%d", rc ? order : -1);

	dispatch_queue_t conc = dispatch_queue_create("c14.conc",
	    DISPATCH_QUEUE_CONCURRENT);
	dispatch_group_t grp = dispatch_group_create();
	sem = dispatch_semaphore_create(0);
	__block int group_count = 0;
	__sync_lock_test_and_set(&group_count, 0);
	for (int i = 0; i < 4; i++) {
		dispatch_group_async(grp, conc, ^{
			__sync_fetch_and_add(&group_count, 1);
		});
	}
	dispatch_group_notify(grp, serial, ^{
		dispatch_semaphore_signal(sem);
	});
	rc = wait_ms(sem, 2000) == 0;
	chk("d_group", "count=%d rc=%d", group_count, rc);
	dispatch_group_wait(grp, DISPATCH_TIME_FOREVER);
	chk("d_group_wait", "count=%d", group_count);

	sem = dispatch_semaphore_create(0);
	long trc = dispatch_semaphore_wait(sem,
	    dispatch_time(DISPATCH_TIME_NOW, 20 * 1000000LL));
	dispatch_semaphore_signal(sem);
	long wrc = dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
	chk("d_semaphore", "timeout_rc=%ld wait_rc=%ld", trc != 0, wrc);

	static int once_count;
	sem = dispatch_semaphore_create(0);
	__block int once_done = 0;
	for (int i = 0; i < 8; i++) {
		dispatch_async(conc, ^{
			static dispatch_once_t once;
			dispatch_once(&once, ^{
				__sync_fetch_and_add(&once_count, 1);
			});
			if (__sync_fetch_and_add(&once_done, 1) == 7)
				dispatch_semaphore_signal(sem);
		});
	}
	rc = wait_ms(sem, 2000) == 0;
	chk("d_once", "count=%d rc=%d", once_count, rc);

	struct timespec ts0, ts1;
	clock_gettime(CLOCK_MONOTONIC, &ts0);
	sem = dispatch_semaphore_create(0);
	__block int after_fired = 0;
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 30 * 1000000LL),
	    serial, ^{
		after_fired = 1;
		dispatch_semaphore_signal(sem);
	});
	rc = wait_ms(sem, 2000) == 0;
	clock_gettime(CLOCK_MONOTONIC, &ts1);
	long elapsed = (ts1.tv_sec - ts0.tv_sec) * 1000 +
	    (ts1.tv_nsec - ts0.tv_nsec) / 1000000;
	chk("d_after", "fired=%d late=%d rc=%d", after_fired,
	    elapsed >= 20, rc);

	sem = dispatch_semaphore_create(0);
	dispatch_source_t timer = dispatch_source_create(
	    DISPATCH_SOURCE_TYPE_TIMER, 0, 0, serial);
	__block int timer_fired = 0;
	dispatch_source_set_timer(timer,
	    dispatch_time(DISPATCH_TIME_NOW, 20 * 1000000LL),
	    DISPATCH_TIME_FOREVER, 0);
	dispatch_source_set_event_handler(timer, ^{
		timer_fired++;
		dispatch_source_cancel(timer);
		dispatch_semaphore_signal(sem);
	});
	clock_gettime(CLOCK_MONOTONIC, &ts0);
	dispatch_resume(timer);
	rc = wait_ms(sem, 2000) == 0;
	clock_gettime(CLOCK_MONOTONIC, &ts1);
	elapsed = (ts1.tv_sec - ts0.tv_sec) * 1000 +
	    (ts1.tv_nsec - ts0.tv_nsec) / 1000000;
	chk("d_timer", "fired=%d late=%d rc=%d", timer_fired, elapsed >= 10, rc);

	int pfd[2];
	(void)pipe(pfd);
	int rfd = pfd[0], wfd = pfd[1];
	sem = dispatch_semaphore_create(0);
	dispatch_source_t rs = dispatch_source_create(
	    DISPATCH_SOURCE_TYPE_READ, (uintptr_t)rfd, 0, serial);
	__block int read_bytes = 0;
	dispatch_source_set_event_handler(rs, ^{
		char buf[16];
		ssize_t got = read(rfd, buf, sizeof buf);
		if (got > 0)
			read_bytes += (int)got;
		dispatch_source_cancel(rs);
		dispatch_semaphore_signal(sem);
	});
	dispatch_resume(rs);
	(void)!write(wfd, "hello", 5);
	rc = wait_ms(sem, 2000) == 0;
	chk("d_read_source", "bytes=%d rc=%d", read_bytes, rc);
	close(pfd[0]);
	close(pfd[1]);

	sem = dispatch_semaphore_create(0);
	signal(SIGUSR1, SIG_IGN);
	dispatch_source_t ss = dispatch_source_create(
	    DISPATCH_SOURCE_TYPE_SIGNAL, SIGUSR1, 0, serial);
	__block int signal_fired = 0;
	dispatch_source_set_event_handler(ss, ^{
		signal_fired++;
		dispatch_source_cancel(ss);
		dispatch_semaphore_signal(sem);
	});
	dispatch_resume(ss);
	kill(getpid(), SIGUSR1);
	rc = wait_ms(sem, 2000) == 0;
	chk("d_signal_source", "fired=%d rc=%d", signal_fired, rc);

	pid_t child = 0;
	char *argv[] = { "/bin/sh", "-c", "exit 7", NULL };
	int prc = posix_spawn(&child, "/bin/sh", NULL, NULL, argv, environ);
	if (prc != 0)
		child = 0;
	sem = dispatch_semaphore_create(0);
	dispatch_source_t ps = dispatch_source_create(
	    DISPATCH_SOURCE_TYPE_PROC, (uintptr_t)child, DISPATCH_PROC_EXIT,
	    serial);
	__block int proc_fired = 0;
	dispatch_source_set_event_handler(ps, ^{
		proc_fired++;
		dispatch_source_cancel(ps);
		dispatch_semaphore_signal(sem);
	});
	dispatch_resume(ps);
	rc = wait_ms(sem, 2000) == 0;
	if (child) {
		int status = 0;
		(void)waitpid(child, &status, 0);
		chk("d_proc_source", "fired=%d rc=%d", proc_fired, rc);
	} else {
		chk("d_proc_source", "fired=%d rc=%d spawn_failed=%d",
		    proc_fired, rc, prc);
	}

	int iofd[2];
	(void)pipe(iofd);
	sem = dispatch_semaphore_create(0);
	dispatch_queue_t ioq = dispatch_queue_create("c14.io", NULL);
	__block int io_bytes = 0;
	dispatch_io_t ch = dispatch_io_create(DISPATCH_IO_STREAM, iofd[0], ioq,
	    ^(int err) { (void)err; });
	dispatch_io_read(ch, 0, 5, ioq,
	    ^(bool done, dispatch_data_t data, int err) {
		if (data != NULL)
			io_bytes += (int)dispatch_data_get_size(data);
		if (done) {
			if (err)
				io_bytes = -1;
			dispatch_semaphore_signal(sem);
		}
	});
	(void)!write(iofd[1], "world", 5);
	close(iofd[1]);
	rc = wait_ms(sem, 2000) == 0;
	dispatch_io_close(ch, 0);
	dispatch_release(ch);
	close(iofd[0]);
	chk("d_io", "bytes=%d rc=%d", io_bytes, rc);

	dispatch_queue_attr_t attr = dispatch_queue_attr_make_with_qos_class(
	    DISPATCH_QUEUE_SERIAL, QOS_CLASS_UTILITY, 0);
	dispatch_queue_t qq = dispatch_queue_create("c14.qos", attr);
	qos_class_t qc = QOS_CLASS_UNSPECIFIED;
	(void)dispatch_queue_get_qos_class(qq, NULL);
	qc = dispatch_queue_get_qos_class(qq, NULL);
	qos_class_t gq = dispatch_queue_get_qos_class(
	    dispatch_get_global_queue(QOS_CLASS_BACKGROUND, 0), NULL);
	chk("d_qos", "queue=%d global=%d want=%d/%d", (int)qc, (int)gq,
	    (int)QOS_CLASS_UTILITY, (int)QOS_CLASS_BACKGROUND);

	__block int sum = 0;
	dispatch_apply(10, conc, ^(size_t i) {
		__sync_fetch_and_add(&sum, (int)i);
	});
	chk("d_apply", "sum=%d", sum);

	__block int done_count = 0;
	__block int barrier_before = -1;
	sem = dispatch_semaphore_create(0);
	for (int i = 0; i < 3; i++) {
		dispatch_async(conc, ^{
			__sync_fetch_and_add(&done_count, 1);
		});
	}
	dispatch_barrier_async(conc, ^{
		barrier_before = done_count;
		dispatch_semaphore_signal(sem);
	});
	rc = wait_ms(sem, 2000) == 0;
	chk("d_barrier", "before=%d rc=%d", barrier_before, rc);

	__block int sync_value = 0;
	dispatch_sync(serial, ^{
		sync_value = 42;
	});
	chk("d_sync", "value=%d", sync_value);
}

static void
sec_xpc_objects(void)
{
	xpc_object_t dict = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(dict, "i", -7);
	xpc_dictionary_set_uint64(dict, "u", 42);
	xpc_dictionary_set_bool(dict, "b", true);
	xpc_dictionary_set_double(dict, "d", 1.5);
	xpc_dictionary_set_string(dict, "s", "hello");
	xpc_dictionary_set_data(dict, "data", "abc", 3);
	xpc_dictionary_set_date(dict, "date", 123456789);
	chk("x_types", "int64=%lld uint64=%llu bool=%d double=%.1f string=%s",
	    xpc_dictionary_get_int64(dict, "i"),
	    xpc_dictionary_get_uint64(dict, "u"),
	    xpc_dictionary_get_bool(dict, "b"),
	    xpc_dictionary_get_double(dict, "d"),
	    xpc_dictionary_get_string(dict, "s"));
	size_t dlen = 0;
	const void *dptr = xpc_dictionary_get_data(dict, "data", &dlen);
	chk("x_data", "len=%zu text=%.3s date=%lld", dlen,
	    dptr ? (const char *)dptr : "nil",
	    xpc_dictionary_get_date(dict, "date"));
	chk("x_dict", "count=%zu has_i=%d missing=%d", xpc_dictionary_get_count(dict),
	    xpc_dictionary_get_value(dict, "i") != NULL,
	    xpc_dictionary_get_value(dict, "nope") == NULL);

	xpc_object_t arr = xpc_array_create(NULL, 0);
	for (int i = 0; i < 4; i++)
		xpc_array_append_value(arr, xpc_int64_create(i * 10));
	__block long long asum = 0;
	xpc_array_apply(arr, ^bool(size_t index, xpc_object_t value) {
		(void)index;
		asum += xpc_int64_get_value(value);
		return true;
	});
	chk("x_array", "count=%zu sum=%lld last=%lld",
	    xpc_array_get_count(arr), asum,
	    xpc_int64_get_value(xpc_array_get_value(arr, 3)));

	xpc_object_t copy = xpc_copy(dict);
	chk("x_copy", "equal=%d distinct=%d", xpc_equal(dict, copy),
	    copy != dict);

	char *desc = xpc_copy_description(dict);
	chk("x_desc", "nonempty=%d has_s=%d", desc != NULL && desc[0] != '\0',
	    desc != NULL && strstr(desc, "hello") != NULL);
	free(desc);

	const char *tn = NULL;
	xpc_object_t str = xpc_string_create("abc");
	tn = xpc_type_get_name(xpc_get_type(str));
	chk("x_type_name", "string=%s dict=%s", tn,
	    xpc_type_get_name(xpc_get_type(dict)));

	xpc_release(str);
	chk("x_rel_string", "ok=1");
	xpc_release(copy);
	chk("x_rel_copy", "ok=1");
	xpc_release(arr);
	chk("x_rel_array", "ok=1");
	xpc_release(dict);
	chk("x_rel_dict", "ok=1");
}

static void
sec_xpc_connection(void)
{
	dispatch_queue_t q = dispatch_queue_create("c14.xpc", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block uint64_t roundtrip = 0;
	__block int got_msg = 0;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
		if (xpc_get_type(event) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = (xpc_connection_t)event;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
				return;
			got_msg = 1;
			xpc_object_t reply = xpc_dictionary_create_reply(m);
			if (reply == NULL)
				return;
			xpc_dictionary_set_uint64(reply, "n",
			    xpc_dictionary_get_uint64(m, "n") + 1);
			xpc_connection_send_message(
			    xpc_dictionary_get_remote_connection(m), reply);
			xpc_release(reply);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);
	xpc_endpoint_t ep = xpc_endpoint_create(listener);
	xpc_connection_t client = xpc_connection_create_from_endpoint(ep);
	xpc_connection_set_event_handler(client, ^(xpc_object_t event) {
		(void)event;
	});
	xpc_connection_resume(client);
	xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_uint64(msg, "n", 41);
	xpc_connection_send_message_with_reply(client, msg, q,
	    ^(xpc_object_t reply) {
		if (xpc_get_type(reply) == XPC_TYPE_DICTIONARY)
			roundtrip = xpc_dictionary_get_uint64(reply, "n");
		dispatch_semaphore_signal(sem);
	});
	long rc = wait_ms(sem, 2000);
	chk("x_conn", "roundtrip=%llu got_msg=%d rc=%ld",
	    (unsigned long long)roundtrip, got_msg, rc);
	xpc_release(msg);

	/* Error event: cancelling the listener must invalidate the client;
	 * the event handler observes the error and its description. */
	sem = dispatch_semaphore_create(0);
	static char errdesc[64] = "none";
	__block int err_is_error = 0;
	xpc_connection_set_event_handler(client, ^(xpc_object_t event) {
		if (xpc_get_type(event) == XPC_TYPE_ERROR) {
			const char *s = xpc_dictionary_get_string(event,
			    XPC_ERROR_KEY_DESCRIPTION);
			if (!err_is_error && s != NULL)
				snprintf(errdesc, sizeof errdesc, "%s", s);
			err_is_error = 1;
			dispatch_semaphore_signal(sem);
		}
	});
	xpc_connection_cancel(listener);
	rc = wait_ms(sem, 2000);
	chk("x_error", "is_error=%d desc=%s rc=%ld", err_is_error,
	    errdesc, rc);

	/* Missing Mach service: create + resume + send must deliver an error
	 * event instead of a message. */
	sem = dispatch_semaphore_create(0);
	__block int mach_err = 0;
	xpc_connection_t missing = xpc_connection_create_mach_service(
	    "com.ravynos.c14.missing", q, 0);
	if (missing == NULL) {
		chk("x_mach_missing", "conn=null");
	} else {
		xpc_connection_set_event_handler(missing, ^(xpc_object_t event) {
			if (xpc_get_type(event) == XPC_TYPE_ERROR) {
				mach_err = 1;
				dispatch_semaphore_signal(sem);
			} else if (xpc_get_type(event) == XPC_TYPE_DICTIONARY) {
				dispatch_semaphore_signal(sem);
			}
		});
		xpc_connection_resume(missing);
		xpc_object_t m2 = xpc_dictionary_create(NULL, NULL, 0);
		xpc_connection_send_message(missing, m2);
		xpc_release(m2);
		rc = wait_ms(sem, 2000);
		chk("x_mach_missing", "is_error=%d rc=%ld", mach_err, rc);
		xpc_connection_cancel(missing);
	}

	xpc_connection_cancel(client);
	xpc_release(ep);
}

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	signal(SIGALRM, watchdog);
	alarm(20);
	printf("C14-BEGIN\n");
	sec_dispatch();
	sec_xpc_objects();
	sec_xpc_connection();
	printf("C14-DONE fails=%d\n", fails);
	return fails ? 1 : 0;
}
