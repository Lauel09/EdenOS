// SPDX-License-Identifier: MPL-2.0
/*
 * C113-xpc.c - host/guest differential probe for libxpc breadth 6
 * (CANON Phase 1): array typed setters/getters, shmem and mach-send
 * transfers, connection ids, activate and invalidation reasons,
 * peer requirements and their setters, rich errors, sessions
 * (missing-service and endpoint SPI paths) and listeners.
 *
 * Every line is "C113 <section>_<check> key=value...". Values that
 * differ across runs (pointers, pids) are only ever reported as
 * booleans/counts. Cases run in forked children so a crash/hang is
 * one verdict line. Host-only traps (API misuse) are not pinned.
 */
#include <dispatch/dispatch.h>
#include <dispatch/group.h>
#include <mach/mach.h>
#include <xpc/xpc.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <uuid/uuid.h>

/* SPI / macOS 26 symbols absent from the guest SDK headers. */
#ifndef __XPC_SESSION_H__
typedef struct xpc_object *xpc_session_t;
typedef struct xpc_object *xpc_listener_t;
typedef struct xpc_object *xpc_peer_requirement_t;
typedef struct xpc_object *xpc_rich_error_t;
#define XPC_SESSION_CREATE_NONE 0
#define XPC_SESSION_CREATE_INACTIVE 1
#define XPC_LISTENER_CREATE_INACTIVE 1
#endif
#ifndef XPC_TYPE_RICH_ERROR
extern const struct _xpc_type_s _xpc_type_rich_error;
#define XPC_TYPE_RICH_ERROR (&_xpc_type_rich_error)
#endif
extern xpc_object_t xpc_dictionary_create_empty(void);
extern xpc_object_t xpc_array_create_empty(void);
extern xpc_object_t xpc_array_get_array(xpc_object_t, size_t);
extern xpc_object_t xpc_array_get_dictionary(xpc_object_t, size_t);
extern const char *xpc_type_get_name(xpc_type_t);
extern void xpc_dictionary_set_mach_send(xpc_object_t, const char *,
    mach_port_t);
extern mach_port_t xpc_dictionary_copy_mach_send(xpc_object_t, const char *);
extern void xpc_connection_activate(xpc_connection_t);
extern xpc_object_t xpc_session_create_xpc_endpoint(xpc_endpoint_t,
    dispatch_queue_t, uint64_t, xpc_rich_error_t *);
extern xpc_session_t xpc_session_create_mach_service(const char *,
    dispatch_queue_t, uint64_t, xpc_rich_error_t *);
extern xpc_session_t xpc_session_create_xpc_service(const char *,
    dispatch_queue_t, uint64_t, xpc_rich_error_t *);
extern bool xpc_session_activate(xpc_session_t, xpc_rich_error_t *);
extern void xpc_session_cancel(xpc_session_t);
extern char *xpc_session_copy_description(xpc_session_t);
extern void xpc_session_set_incoming_message_handler(xpc_session_t,
    void (^)(xpc_object_t));
extern void xpc_session_set_cancel_handler(xpc_session_t,
    void (^)(xpc_rich_error_t));
extern xpc_rich_error_t xpc_session_send_message(xpc_session_t, xpc_object_t);
extern xpc_object_t xpc_session_send_message_with_reply_sync(xpc_session_t,
    xpc_object_t, xpc_rich_error_t *);
extern void xpc_session_send_message_with_reply_async(xpc_session_t,
    xpc_object_t, void (^)(xpc_object_t, xpc_rich_error_t));
extern int xpc_session_set_peer_code_signing_requirement(xpc_session_t,
    const char *);
extern void xpc_session_set_peer_requirement(xpc_session_t,
    xpc_peer_requirement_t);
extern xpc_listener_t xpc_listener_create(const char *, dispatch_queue_t,
    uint64_t, void (^)(xpc_session_t), xpc_rich_error_t *);
extern void xpc_listener_cancel(xpc_listener_t);
extern char *xpc_listener_copy_description(xpc_listener_t);
extern int xpc_listener_set_peer_code_signing_requirement(xpc_listener_t,
    const char *);
extern void xpc_listener_set_peer_requirement(xpc_listener_t,
    xpc_peer_requirement_t);
extern xpc_peer_requirement_t xpc_peer_requirement_create_entitlement_exists(
    const char *, xpc_rich_error_t *);
extern xpc_peer_requirement_t xpc_peer_requirement_create_entitlement_matches_value(
    const char *, xpc_object_t, xpc_rich_error_t *);
extern xpc_peer_requirement_t xpc_peer_requirement_create_team_identity(
    const char *, xpc_rich_error_t *);
extern xpc_peer_requirement_t xpc_peer_requirement_create_platform_identity(
    const char *, xpc_rich_error_t *);
extern xpc_peer_requirement_t xpc_peer_requirement_create_lwcr(xpc_object_t,
    xpc_rich_error_t *);
extern bool xpc_peer_requirement_match_received_message(
    xpc_peer_requirement_t, xpc_object_t, xpc_rich_error_t *);
extern bool xpc_rich_error_can_retry(xpc_rich_error_t);
extern char *xpc_rich_error_copy_description(xpc_rich_error_t);
extern int xpc_connection_set_peer_code_signing_requirement(
    xpc_connection_t, const char *);
extern int xpc_connection_set_peer_entitlement_exists_requirement(
    xpc_connection_t, const char *);
extern int xpc_connection_set_peer_entitlement_matches_value_requirement(
    xpc_connection_t, const char *, xpc_object_t);
extern int xpc_connection_set_peer_team_identity_requirement(
    xpc_connection_t, const char *);
extern int xpc_connection_set_peer_platform_identity_requirement(
    xpc_connection_t, const char *);
extern int xpc_connection_set_peer_lightweight_code_requirement(
    xpc_connection_t, xpc_object_t);
extern void xpc_connection_set_peer_requirement(xpc_connection_t,
    xpc_peer_requirement_t);
extern char *xpc_connection_copy_invalidation_reason(xpc_connection_t);
extern xpc_object_t xpc_string_create_with_format_and_arguments(const char *,
    va_list);

#define C113_MISSING_SERVICE "com.ravynos.c113.nope"
#define C113_LOOKUP_DESC \
    "Underlying connection was invalidated. Reason: " \
    "failed at lookup with error 3 - No such process"

static void
chk(const char *name, const char *fmt, ...)
{
	va_list ap;
	printf("C113 %s ", name);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	putchar('\n');
	fflush(stdout);
}

static int
wait_ms(dispatch_semaphore_t sem, int ms)
{
	return (dispatch_semaphore_wait(sem,
	    dispatch_time(DISPATCH_TIME_NOW, (int64_t)ms * NSEC_PER_MSEC)) == 0);
}

static kern_return_t
make_send_port(mach_port_t *out)
{
	kern_return_t kr;

	*out = MACH_PORT_NULL;
	kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, out);
	if (kr != KERN_SUCCESS)
		return (kr);
	return (mach_port_insert_right(mach_task_self(), *out, *out,
	    MACH_MSG_TYPE_MAKE_SEND));
}

static xpc_object_t
lwcr_example(void)
{
	xpc_object_t orv = xpc_dictionary_create_empty();
	xpc_object_t lwcr = xpc_dictionary_create_empty();

	xpc_dictionary_set_string(orv, "team-identifier", "8XCUU22SN2");
	xpc_dictionary_set_int64(orv, "validation-category", 1);
	xpc_dictionary_set_value(lwcr, "$or", orv);
	xpc_release(orv);
	return (lwcr);
}

/* ------------------------------------------------------------ array typed */

static xpc_object_t
build_typed_array(int fd)
{
	uuid_t u = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
	xpc_object_t a = xpc_array_create_empty();
	xpc_object_t inner = xpc_array_create_empty();
	xpc_object_t ind = xpc_dictionary_create_empty();

	xpc_array_set_bool(a, XPC_ARRAY_APPEND, true);
	xpc_array_set_int64(a, XPC_ARRAY_APPEND, -42);
	xpc_array_set_double(a, XPC_ARRAY_APPEND, 2.5);
	xpc_array_set_date(a, XPC_ARRAY_APPEND, 99);
	xpc_array_set_data(a, XPC_ARRAY_APPEND, "dat!", 4);
	xpc_array_set_string(a, XPC_ARRAY_APPEND, "strv");
	xpc_array_set_uuid(a, XPC_ARRAY_APPEND, u);
	xpc_array_set_int64(inner, XPC_ARRAY_APPEND, 7);
	xpc_array_set_value(a, XPC_ARRAY_APPEND, inner);
	xpc_release(inner);
	xpc_dictionary_set_string(ind, "k", "v");
	xpc_array_set_value(a, XPC_ARRAY_APPEND, ind);
	xpc_release(ind);
	xpc_array_set_fd(a, XPC_ARRAY_APPEND, fd);
	return (a);
}

static int
typed_array_ok(xpc_object_t a)
{
	uuid_t u = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
	const uint8_t *gu;

	if (a == NULL || xpc_array_get_count(a) != 10)
		return (0);
	gu = xpc_array_get_uuid(a, 6);
	return (xpc_array_get_bool(a, 0) == true &&
	    xpc_array_get_int64(a, 1) == -42 &&
	    xpc_array_get_double(a, 2) == 2.5 &&
	    xpc_array_get_date(a, 3) == 99 &&
	    xpc_array_get_data(a, 4, NULL) != NULL &&
	    memcmp(xpc_array_get_data(a, 4, NULL), "dat!", 4) == 0 &&
	    xpc_array_get_string(a, 5) != NULL &&
	    strcmp(xpc_array_get_string(a, 5), "strv") == 0 &&
	    gu != NULL && memcmp(gu, u, 16) == 0 &&
	    xpc_array_get_array(a, 7) != NULL &&
	    xpc_array_get_int64(xpc_array_get_array(a, 7), 0) == 7 &&
	    xpc_array_get_dictionary(a, 8) != NULL &&
	    strcmp(xpc_dictionary_get_string(
		xpc_array_get_dictionary(a, 8), "k"), "v") == 0 &&
	    xpc_array_dup_fd(a, 9) >= 0);
}

static void
case_array_typed_local(void)
{
	int fd = open("/dev/null", O_RDONLY);
	xpc_object_t a = build_typed_array(fd);
	xpc_object_t d = xpc_dictionary_create_empty();
	int wrong_arr = xpc_array_get_array(a, 1) == NULL;
	int wrong_dict = xpc_array_get_dictionary(a, 1) == NULL;

	chk("array_typed_local", "ok=%d wrong_arr_null=%d wrong_dict_null=%d "
	    "empty_dict_count=%zu empty_arr_count=%zu",
	    typed_array_ok(a), wrong_arr, wrong_dict,
	    xpc_dictionary_get_count(d), xpc_array_get_count(a));
	(void)d;
}

static void
case_dict_init(void)
{
	xpc_object_t v1 = xpc_int64_create(1);
	xpc_object_t v2 = xpc_string_create("two");
	const char *keys[] = { "a", "b", "a" };
	xpc_object_t vals[] = { v1, v2, NULL };
	xpc_object_t d = xpc_dictionary_create(keys, vals, 3);
	xpc_object_t av[] = { v1, v2 };
	xpc_object_t a = xpc_array_create(av, 2);

	chk("dict_init", "count=%zu a_null=%d b=%s arr_count=%zu arr1=%lld",
	    d ? xpc_dictionary_get_count(d) : 999,
	    d ? xpc_dictionary_get_value(d, "a") == NULL : 9,
	    d && xpc_dictionary_get_string(d, "b") ?
		xpc_dictionary_get_string(d, "b") : "(null)",
	    xpc_array_get_count(a),
	    (long long)xpc_int64_get_value(xpc_array_get_value(a, 0)));
}

static xpc_object_t
fmt_via_helper(const char *fmt, ...)
{
	va_list ap;
	xpc_object_t o;

	va_start(ap, fmt);
	o = xpc_string_create_with_format_and_arguments(fmt, ap);
	va_end(ap);
	return (o);
}

static void
case_strfmt_date(void)
{
	xpc_object_t s = xpc_string_create_with_format(
	    "%lld-%s-%d-%f-%c", (long long)-7, "hi", 42, 1.5, 'Z');
	const char *p = s ? xpc_string_get_string_ptr(s) : NULL;
	xpc_object_t s2 = fmt_via_helper("v=%lld", (long long)9);
	struct timespec tb, ta;
	xpc_object_t d;
	int64_t v, lo, hi;

	clock_gettime(CLOCK_REALTIME, &tb);
	d = xpc_date_create_from_current();
	clock_gettime(CLOCK_REALTIME, &ta);
	v = d ? xpc_date_get_value(d) : -1;
	lo = (int64_t)tb.tv_sec * 1000000000LL + tb.tv_nsec - 2000000000LL;
	hi = (int64_t)ta.tv_sec * 1000000000LL + ta.tv_nsec + 2000000000LL;
	chk("strfmt_date", "fmt=%s len=%zu fmt2=%s date_in_window=%d date_is_date=%d",
	    p ? p : "(null)", s ? xpc_string_get_length(s) : 999,
	    s2 && xpc_string_get_string_ptr(s2) ?
		xpc_string_get_string_ptr(s2) : "(null)",
	    v >= lo && v <= hi, d && xpc_get_type(d) == XPC_TYPE_DATE);
}

static void
case_shmem_local(void)
{
	void *reg = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
	    MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	xpc_object_t s;
	xpc_object_t z, n, bad;
	void *out = NULL;
	size_t len, want;
	size_t plen = (size_t)getpagesize();

	if (reg == MAP_FAILED) {
		chk("shmem_local", "mmapfail=1");
		return;
	}
	memcpy(reg, "shm!", 4);
	s = xpc_shmem_create(reg, 16);
	len = s ? xpc_shmem_map(s, &out) : 0;
	want = ((16 + plen - 1) / plen) * plen;
	z = xpc_shmem_create(reg, 0);
	n = xpc_shmem_create(NULL, 16);
	bad = xpc_int64_create(1);
	{
		void *o2 = NULL;
		size_t bl = xpc_shmem_map(bad, &o2);

		chk("shmem_local", "nonnull=%d is_shmem=%d map_len_ok=%d "
		    "ptr_nonnull=%d typename=%s zero_null=%d null_null=%d "
		    "wrongtype_len=%zu wrongtype_out_null=%d",
		    s != NULL, s && xpc_get_type(s) == XPC_TYPE_SHMEM,
		    len == want, out != NULL,
		    s ? xpc_type_get_name(xpc_get_type(s)) : "(null)",
		    z == NULL, n == NULL, bl, o2 == NULL);
	}
}

static void
case_machsend_fd_local(void)
{
	mach_port_t sem = MACH_PORT_NULL;
	kern_return_t kr = make_send_port(&sem);
	xpc_object_t d = xpc_dictionary_create_empty();
	mach_port_t got = MACH_PORT_NULL, miss = MACH_PORT_NULL;
	int fd, fgot, fmiss, fwrong;

	if (kr == KERN_SUCCESS)
		xpc_dictionary_set_mach_send(d, "sem", sem);
	got = xpc_dictionary_copy_mach_send(d, "sem");
	miss = xpc_dictionary_copy_mach_send(d, "nope");
	fd = open("/dev/null", O_RDONLY);
	xpc_dictionary_set_fd(d, "fd", fd);
	xpc_dictionary_set_string(d, "s", "x");
	fgot = xpc_dictionary_dup_fd(d, "fd");
	fmiss = xpc_dictionary_dup_fd(d, "nope");
	fwrong = xpc_dictionary_dup_fd(d, "s");
	chk("machsend_fd_local", "kr_ok=%d got_nonnull=%d got_eq=%d "
	    "miss_null=%d fd_nonneg=%d fd_miss=%d fd_wrong=%d",
	    kr == KERN_SUCCESS, got != MACH_PORT_NULL, got == sem,
	    miss == MACH_PORT_NULL, fgot >= 0, fmiss, fwrong);
	if (fd >= 0)
		close(fd);
	if (fgot >= 0)
		close(fgot);
}

/* --------------------------------------------------------------- wire */

typedef void (^wire_done_fn)(void);

static void
case_wire_extra(void)
{
	dispatch_queue_t q = dispatch_queue_create("c113.wire", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int ok_arr = 0, ok_shm = 0, ok_mach = 0, ok_fds = 0;
	__block int shm_ack = 0;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			xpc_object_t a = xpc_dictionary_get_array(m, "arr");
			xpc_object_t sh = xpc_dictionary_get_value(m, "shm");
			void *reg = NULL;
			size_t len = sh ? xpc_shmem_map(sh, &reg) : 0;
			size_t plen = (size_t)getpagesize();
			mach_port_t p;
			int dfd, afd;

			ok_arr = typed_array_ok(a);
			p = xpc_dictionary_copy_mach_send(m, "sem");
			ok_mach = p != MACH_PORT_NULL;
			if (p != MACH_PORT_NULL)
				mach_port_deallocate(mach_task_self(), p);
			dfd = xpc_dictionary_dup_fd(m, "dfd");
			afd = a ? xpc_array_dup_fd(a, 9) : -1;
			ok_fds = dfd >= 0 && afd >= 0;
			if (dfd >= 0)
				close(dfd);
			if (afd >= 0)
				close(afd);
			if (reg != NULL && len == plen &&
			    memcmp(reg, "shm!", 4) == 0) {
				memcpy(reg, "ACK!", 4);
				ok_shm = 1;
			}
			dispatch_semaphore_signal(sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	{
		xpc_connection_t client = xpc_connection_create_from_endpoint(
		    xpc_endpoint_create(listener));
		void *reg;
		xpc_object_t sh, a, m;
		mach_port_t semport = MACH_PORT_NULL;
		int fd = open("/dev/null", O_RDONLY);
		int got;

		xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
			(void)e;
		});
		xpc_connection_resume(client);
		a = build_typed_array(fd);
		reg = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
		    MAP_SHARED | MAP_ANONYMOUS, -1, 0);
		memcpy(reg, "shm!", 4);
		sh = xpc_shmem_create(reg, 16);
		make_send_port(&semport);
		m = xpc_dictionary_create_empty();
		xpc_dictionary_set_value(m, "arr", a);
		if (sh != NULL)
			xpc_dictionary_set_value(m, "shm", sh);
		if (semport != MACH_PORT_NULL)
			xpc_dictionary_set_mach_send(m, "sem", semport);
		xpc_dictionary_set_fd(m, "dfd", fd);
		xpc_connection_send_message(client, m);
		got = wait_ms(sem, 3000);
		dispatch_semaphore_t tick = dispatch_semaphore_create(0);

		dispatch_after(dispatch_time(DISPATCH_TIME_NOW,
		    300 * NSEC_PER_MSEC), dispatch_get_global_queue(0, 0), ^{
			dispatch_semaphore_signal(tick);
		});
		wait_ms(tick, 2000);
		shm_ack = ok_shm && memcmp(reg, "ACK!", 4) == 0;
		chk("wire_extra", "got=%d arr=%d shm=%d shm_ack=%d mach=%d fds=%d",
		    got, ok_arr, ok_shm, shm_ack, ok_mach, ok_fds);
		xpc_connection_cancel(client);
		xpc_connection_cancel(listener);
	}
}

/* ------------------------------------------------------- connection ids */

static void
case_conn_ids(void)
{
	dispatch_queue_t q = dispatch_queue_create("c113.ids", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int peer_pid_self = 0, peer_euid = 0, peer_egid = 0;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;

		peer_pid_self = xpc_connection_get_pid(peer) == getpid();
		peer_euid = xpc_connection_get_euid(peer) == geteuid();
		peer_egid = xpc_connection_get_egid(peer) == getegid();
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			(void)m;
		});
		xpc_connection_resume(peer);
		dispatch_semaphore_signal(sem);
	});
	xpc_connection_resume(listener);

	{
		xpc_connection_t client = xpc_connection_create_from_endpoint(
		    xpc_endpoint_create(listener));

		xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
			(void)e;
		});
		xpc_connection_resume(client);
		xpc_connection_send_message(client,
		    xpc_dictionary_create_empty());
		int got = wait_ms(sem, 3000);

		chk("conn_ids", "got=%d client_pid=%d client_euid=%d "
		    "client_egid=%d client_asid=%lld peer_pid_self=%d "
		    "peer_euid=%d peer_egid=%d listener_pid_self=%d "
		    "listener_euid=%d listener_name_null=%d client_name_null=%d",
		    got, (int)xpc_connection_get_pid(client),
		    (int)xpc_connection_get_euid(client),
		    (int)xpc_connection_get_egid(client),
		    (long long)xpc_connection_get_asid(client),
		    peer_pid_self, peer_euid, peer_egid,
		    xpc_connection_get_pid(listener) == getpid(),
		    xpc_connection_get_euid(listener) == geteuid(),
		    xpc_connection_get_name(listener) == NULL,
		    xpc_connection_get_name(client) == NULL);
		xpc_connection_cancel(client);
		xpc_connection_cancel(listener);
	}
}

static void
case_activate(void)
{
	dispatch_queue_t q = dispatch_queue_create("c113.act", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;

		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_get_type(m) == XPC_TYPE_DICTIONARY) {
				char *s = xpc_dictionary_get_string(m, "k");
				if (s != NULL && strcmp(s, "ping") == 0) {
					xpc_connection_t remote =
					    xpc_dictionary_get_remote_connection(m);
					xpc_object_t r =
					    xpc_dictionary_create_reply(m);
					if (r != NULL && remote != NULL) {
						xpc_dictionary_set_string(r, "k",
						    "pong");
						xpc_connection_send_message(remote,
						    r);
						xpc_release(r);
					}
				}
				dispatch_semaphore_signal(sem);
			}
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	{
		xpc_connection_t client = xpc_connection_create_from_endpoint(
		    xpc_endpoint_create(listener));
		xpc_object_t m = xpc_dictionary_create_empty();
		int early, got;

		xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
			(void)e;
		});
		xpc_dictionary_set_string(m, "k", "ping");
		xpc_connection_send_message(client, m);
		early = dispatch_semaphore_wait(sem,
		    dispatch_time(DISPATCH_TIME_NOW, 300 * NSEC_PER_MSEC)) == 0;
		xpc_connection_activate(client);
		got = early || wait_ms(sem, 3000);
		chk("activate", "early=%d got_after=%d", early, got);
		xpc_connection_cancel(client);
		xpc_connection_cancel(listener);
		xpc_release(m);
	}
}

static void
case_endpoint_session(void)
{
	dispatch_queue_t q = dispatch_queue_create("c113.epsess", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	xpc_rich_error_t err0 = NULL;
	xpc_session_t sess;
	char *desc;
	__block int async_ok = 0, async_err_null = 0;
	dispatch_semaphore_t asem = dispatch_semaphore_create(0);
	xpc_object_t m, r;
	xpc_rich_error_t se, e2 = NULL;
	int got;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;

		xpc_connection_set_event_handler(peer, ^(xpc_object_t mm) {
			xpc_connection_t remote;
			xpc_object_t rr;

			if (xpc_get_type(mm) != XPC_TYPE_DICTIONARY)
				return;
			remote = xpc_dictionary_get_remote_connection(mm);
			rr = xpc_dictionary_create_reply(mm);
			if (rr != NULL && remote != NULL) {
				xpc_dictionary_set_string(rr, "k", "pong");
				xpc_connection_send_message(remote, rr);
				xpc_release(rr);
			}
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	sess = (xpc_session_t)xpc_session_create_xpc_endpoint(
	    xpc_endpoint_create(listener), dispatch_get_global_queue(0, 0),
	    0, &err0);
	desc = sess ? xpc_session_copy_description(sess) : NULL;
	m = xpc_dictionary_create_empty();
	xpc_dictionary_set_string(m, "k", "ping");
	if (sess != NULL) {
		xpc_session_send_message_with_reply_async(sess, m,
		    ^(xpc_object_t reply, xpc_rich_error_t e) {
			async_err_null = e == NULL;
			async_ok = reply != NULL &&
			    xpc_dictionary_get_string(reply, "k") != NULL &&
			    strcmp(xpc_dictionary_get_string(reply, "k"),
				"pong") == 0;
			dispatch_semaphore_signal(asem);
		    });
	}
	got = sess ? wait_ms(asem, 3000) : 0;
	r = sess ? xpc_session_send_message_with_reply_sync(sess, m, &e2) : NULL;
	se = sess ? xpc_session_send_message(sess, m) : (xpc_rich_error_t)1;
	chk("endpoint_session", "nonnull=%d err0_null=%d desc=[%s] "
	    "typename_unknown=%d async_got=%d async_ok=%d async_err_null=%d "
	    "sync_ok=%d sync_err_null=%d send_err_null=%d",
	    sess != NULL, err0 == NULL, desc ? desc : "(null)",
	    sess && strcmp(xpc_type_get_name(xpc_get_type(
		(xpc_object_t)sess)), "<unknown>") == 0,
	    got, async_ok, async_err_null,
	    r != NULL && xpc_dictionary_get_string(r, "k") != NULL &&
		strcmp(xpc_dictionary_get_string(r, "k"), "pong") == 0,
	    e2 == NULL, se == NULL);
	if (sess != NULL)
		xpc_session_cancel(sess);
	xpc_connection_cancel(listener);
}

static void
case_endpoint_session_inactive(void)
{
	dispatch_queue_t q = dispatch_queue_create("c113.epinact", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	xpc_rich_error_t err = NULL;
	xpc_session_t sess;
	char *d0, *d1 = NULL;
	bool ok = false;
	xpc_rich_error_t e2 = NULL;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_set_event_handler((xpc_connection_t)e,
		    ^(xpc_object_t m) { (void)m; });
		xpc_connection_resume((xpc_connection_t)e);
	});
	xpc_connection_resume(listener);
	sess = (xpc_session_t)xpc_session_create_xpc_endpoint(
	    xpc_endpoint_create(listener), dispatch_get_global_queue(0, 0),
	    XPC_SESSION_CREATE_INACTIVE, &err);
	d0 = sess ? xpc_session_copy_description(sess) : NULL;
	if (sess != NULL) {
		ok = xpc_session_activate(sess, &e2);
		d1 = xpc_session_copy_description(sess);
		xpc_session_cancel(sess);
	}
	chk("endpoint_session_inactive", "nonnull=%d err_null=%d desc0=[%s] "
	    "activate_ok=%d act_err_null=%d desc1=[%s]",
	    sess != NULL, err == NULL, d0 ? d0 : "(null)", ok, e2 == NULL,
	    d1 ? d1 : "(null)");
	xpc_connection_cancel(listener);
}

/* ---------------------------------------------------------- invalidation */

static void
case_invalidation(void)
{
	dispatch_queue_t q = dispatch_queue_create("c113.invrun", NULL);
	xpc_connection_t dummy = xpc_connection_create(NULL, q);
	xpc_connection_t client =
	    xpc_connection_create_from_endpoint(xpc_endpoint_create(dummy));
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	xpc_connection_t c2;
	char *r0, *r1, *r2;
	int got;
	dispatch_semaphore_t tick;

	xpc_connection_set_event_handler(client, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(client);
	r0 = xpc_connection_copy_invalidation_reason(client);
	c2 = xpc_connection_create_mach_service(C113_MISSING_SERVICE,
	    dispatch_get_global_queue(0, 0), 0);
	xpc_connection_set_event_handler(c2, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_ERROR)
			dispatch_semaphore_signal(sem);
	});
	xpc_connection_resume(c2);
	got = wait_ms(sem, 3000);
	r1 = xpc_connection_copy_invalidation_reason(c2);
	xpc_connection_cancel(client);
	tick = dispatch_semaphore_create(0);
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 300 * NSEC_PER_MSEC),
	    dispatch_get_global_queue(0, 0), ^{
		dispatch_semaphore_signal(tick);
	    });
	wait_ms(tick, 2000);
	r2 = xpc_connection_copy_invalidation_reason(client);
	chk("invalidation", "fresh_null=%d lookup_got=%d lookup_reason_eq=%d "
	    "cancel_reason_eq=%d",
	    r0 == NULL, got,
	    r1 != NULL && strcmp(r1,
		"failed at lookup with error 3 - No such process") == 0,
	    r2 != NULL && strcmp(r2, "xpc_connection_cancel()") == 0);
	xpc_connection_cancel(c2);
	xpc_connection_cancel(dummy);
}

static void
case_invalidation_listener_death(void)
{
	dispatch_queue_t q = dispatch_queue_create("c113.invld", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t csem = dispatch_semaphore_create(0);
	dispatch_semaphore_t psem = dispatch_semaphore_create(0);
	__block int intr = 0, inv = 0;
	xpc_connection_t client;
	int got;
	char *r;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_set_event_handler((xpc_connection_t)e,
		    ^(xpc_object_t m) { (void)m; });
		xpc_connection_resume((xpc_connection_t)e);
	});
	xpc_connection_resume(listener);
	client = xpc_connection_create_from_endpoint(xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		if (e == XPC_ERROR_CONNECTION_INTERRUPTED)
			intr++;
		else if (e == XPC_ERROR_CONNECTION_INVALID)
			inv++;
		if (xpc_get_type(e) == XPC_TYPE_ERROR)
			dispatch_semaphore_signal(csem);
	});
	xpc_connection_resume(client);
	xpc_connection_send_message(client, xpc_dictionary_create_empty());
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 400 * NSEC_PER_MSEC),
	    dispatch_get_global_queue(0, 0), ^{
		dispatch_semaphore_signal(psem);
	    });
	wait_ms(psem, 2000);
	xpc_connection_cancel(listener);
	got = wait_ms(csem, 3000);
	r = xpc_connection_copy_invalidation_reason(client);
	chk("invalidation_listener_death", "got=%d intr=%d inv=%d reason_null=%d",
	    got, intr, inv, r == NULL);
	xpc_connection_cancel(client);
}

/* --------------------------------------------------------- peer requirements */

static int
codesign_rc(const char *s)
{
	xpc_connection_t c = xpc_connection_create(NULL,
	    dispatch_get_global_queue(0, 0));
	int rc = xpc_connection_set_peer_code_signing_requirement(c, s);

	xpc_connection_cancel(c);
	/* Settle: the host validates peer requirements asynchronously;
	 * cancelling back-to-back connections can trip its misuse
	 * trap. A short drain makes the sequence deterministic. */
	usleep(30000);
	return (rc);
}

static void
settle_ms(int ms)
{
	dispatch_semaphore_t tick = dispatch_semaphore_create(0);

	dispatch_after(dispatch_time(DISPATCH_TIME_NOW,
	    (int64_t)ms * NSEC_PER_MSEC),
	    dispatch_get_global_queue(0, 0), ^{
		dispatch_semaphore_signal(tick);
	    });
	wait_ms(tick, 2000);
}

static void
case_peer_req_create(void)
{
	xpc_rich_error_t e = NULL;
	xpc_peer_requirement_t r;
	xpc_object_t bv = xpc_bool_create(true);
	xpc_object_t sv = xpc_string_create("yes");
	xpc_object_t iv = xpc_int64_create(3);
	xpc_object_t lw = lwcr_example();
	xpc_rich_error_t e8 = NULL;
	xpc_peer_requirement_t rl8;
	char *d8 = NULL;
	int ent1, entm_b, entm_s, entm_i, team0, team1, plat0, plat1, lwcr1;

	r = xpc_peer_requirement_create_entitlement_exists(
	    "com.apple.private.test", &e);
	ent1 = r != NULL && e == NULL;
	r = xpc_peer_requirement_create_entitlement_matches_value(
	    "ent", bv, &e);
	entm_b = r != NULL && e == NULL;
	r = xpc_peer_requirement_create_entitlement_matches_value(
	    "ent", sv, &e);
	entm_s = r != NULL;
	r = xpc_peer_requirement_create_entitlement_matches_value(
	    "ent", iv, &e);
	entm_i = r != NULL;
	r = xpc_peer_requirement_create_team_identity(NULL, &e);
	team0 = r != NULL;
	r = xpc_peer_requirement_create_team_identity("8XCUU22SN2", &e);
	team1 = r != NULL;
	r = xpc_peer_requirement_create_platform_identity(NULL, &e);
	plat0 = r != NULL;
	r = xpc_peer_requirement_create_platform_identity("com.apple.x", &e);
	plat1 = r != NULL;
	r = xpc_peer_requirement_create_lwcr(lw, &e);
	lwcr1 = r != NULL && e == NULL;
	rl8 = xpc_peer_requirement_create_lwcr(xpc_dictionary_create_empty(),
	    &e8);
	if (e8 != NULL)
		d8 = xpc_rich_error_copy_description(e8);
	chk("peer_req_create", "ent=%d entm_bool=%d entm_str=%d entm_int=%d "
	    "team_null=%d team_val=%d plat_null=%d plat_val=%d lwcr=%d "
	    "lwcr_empty_null=%d lwcr_empty_rich=%d lwcr_empty_retry=%d "
	    "lwcr_empty_desc_eq=%d",
	    ent1, entm_b, entm_s, entm_i, team0, team1, plat0, plat1, lwcr1,
	    rl8 == NULL, e8 != NULL && xpc_get_type((xpc_object_t)e8) ==
		XPC_TYPE_RICH_ERROR, e8 ? (int)xpc_rich_error_can_retry(e8) : -1,
	    d8 != NULL && strcmp(d8,
		"Unable to convert LWCR dictionary to LWCR data") == 0);
}

static void
case_set_peer_rcs(void)
{
	xpc_connection_t c;
	xpc_object_t bv = xpc_bool_create(true);
	xpc_object_t lw = lwcr_example();
	int r_ent, r_ent_empty, r_team, r_plat, r_entm, r_lwcr, r_lwcr_empty;
	xpc_session_t sess;
	xpc_listener_t listener;
	xpc_peer_requirement_t req;
	int s_valid, s_invalid, l_valid, l_invalid;

	c = xpc_connection_create(NULL, dispatch_get_global_queue(0, 0));
	r_ent = xpc_connection_set_peer_entitlement_exists_requirement(c,
	    "com.apple.private.test");
	xpc_connection_cancel(c);
	c = xpc_connection_create(NULL, dispatch_get_global_queue(0, 0));
	r_ent_empty = xpc_connection_set_peer_entitlement_exists_requirement(c, "");
	xpc_connection_cancel(c);
	c = xpc_connection_create(NULL, dispatch_get_global_queue(0, 0));
	r_team = xpc_connection_set_peer_team_identity_requirement(c, NULL);
	xpc_connection_cancel(c);
	c = xpc_connection_create(NULL, dispatch_get_global_queue(0, 0));
	r_plat = xpc_connection_set_peer_platform_identity_requirement(c, NULL);
	xpc_connection_cancel(c);
	c = xpc_connection_create(NULL, dispatch_get_global_queue(0, 0));
	r_entm = xpc_connection_set_peer_entitlement_matches_value_requirement(
	    c, "ent", bv);
	xpc_connection_cancel(c);
	c = xpc_connection_create(NULL, dispatch_get_global_queue(0, 0));
	r_lwcr = xpc_connection_set_peer_lightweight_code_requirement(c, lw);
	xpc_connection_cancel(c);
	c = xpc_connection_create(NULL, dispatch_get_global_queue(0, 0));
	r_lwcr_empty = xpc_connection_set_peer_lightweight_code_requirement(c,
	    xpc_dictionary_create_empty());
	xpc_connection_cancel(c);
	req = xpc_peer_requirement_create_lwcr(lw, NULL);
	c = xpc_connection_create(NULL, dispatch_get_global_queue(0, 0));
	xpc_connection_set_peer_requirement(c, req);
	xpc_connection_cancel(c);

	/* A second peer-requirement setter on one object is a host API
	 * misuse trap, so every call below uses a fresh object. */
	sess = xpc_session_create_mach_service(C113_MISSING_SERVICE, NULL,
	    XPC_SESSION_CREATE_INACTIVE, NULL);
	s_valid = sess ? xpc_session_set_peer_code_signing_requirement(sess,
	    "anchor apple") : -9;
	sess = xpc_session_create_mach_service(C113_MISSING_SERVICE, NULL,
	    XPC_SESSION_CREATE_INACTIVE, NULL);
	s_invalid = sess ? xpc_session_set_peer_code_signing_requirement(sess,
	    "(((garbage") : -9;
	sess = xpc_session_create_mach_service(C113_MISSING_SERVICE, NULL,
	    XPC_SESSION_CREATE_INACTIVE, NULL);
	if (sess != NULL)
		xpc_session_set_peer_requirement(sess, req);

	listener = xpc_listener_create(C113_MISSING_SERVICE, NULL,
	    XPC_LISTENER_CREATE_INACTIVE, ^(xpc_session_t p) { (void)p; }, NULL);
	l_valid = listener ? xpc_listener_set_peer_code_signing_requirement(
	    listener, "anchor apple") : -9;
	listener = xpc_listener_create(C113_MISSING_SERVICE, NULL,
	    XPC_LISTENER_CREATE_INACTIVE, ^(xpc_session_t p) { (void)p; }, NULL);
	l_invalid = listener ? xpc_listener_set_peer_code_signing_requirement(
	    listener, "") : -9;
	listener = xpc_listener_create(C113_MISSING_SERVICE, NULL,
	    XPC_LISTENER_CREATE_INACTIVE, ^(xpc_session_t p) { (void)p; }, NULL);
	if (listener != NULL)
		xpc_listener_set_peer_requirement(listener, req);
	settle_ms(400);

	chk("set_peer_rcs", "codesign_valid=%d codesign_ident=%d "
	    "codesign_and=%d codesign_garbage=%d codesign_empty=%d "
	    "codesign_anchor_only=%d codesign_not=%d codesign_unbalanced=%d "
	    "ent=%d ent_empty=%d team_null=%d plat_null=%d ent_match=%d "
	    "lwcr=%d lwcr_empty=%d sess_valid=%d sess_invalid=%d "
	    "listen_valid=%d listen_invalid=%d",
	    codesign_rc("anchor apple"),
	    codesign_rc("identifier \"com.example.app\""),
	    codesign_rc("anchor apple and identifier \"x\""),
	    codesign_rc("garbage tokens here"),
	    codesign_rc(""),
	    codesign_rc("anchor"),
	    codesign_rc("not (anchor apple)"),
	    codesign_rc("((anchor apple)"),
	    r_ent, r_ent_empty, r_team, r_plat, r_entm, r_lwcr, r_lwcr_empty,
	    s_valid, s_invalid, l_valid, l_invalid);
	if (listener != NULL)
		xpc_listener_cancel(listener);
	_exit(0);
}

static void
case_match_received(void)
{
	dispatch_queue_t q = dispatch_queue_create("c113.match", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int m_team = -1, m_plat = -1, m_ent = -1, m_lwcr = -1,
	    m_entm = -1, e_team = -1, e_lwcr = -1;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;

		xpc_connection_set_event_handler(peer, ^(xpc_object_t msg) {
			xpc_rich_error_t er = NULL;
			xpc_peer_requirement_t rt =
			    xpc_peer_requirement_create_team_identity(NULL, NULL);
			xpc_peer_requirement_t rp =
			    xpc_peer_requirement_create_platform_identity(NULL,
				NULL);
			xpc_peer_requirement_t re =
			    xpc_peer_requirement_create_entitlement_exists(
				"com.apple.private.test", NULL);
			xpc_peer_requirement_t rl =
			    xpc_peer_requirement_create_lwcr(lwcr_example(),
				NULL);
			xpc_object_t bv = xpc_bool_create(true);
			xpc_peer_requirement_t rm =
			    xpc_peer_requirement_create_entitlement_matches_value(
				"com.apple.private.test", bv, NULL);
			xpc_rich_error_t el = NULL;

			if (rt != NULL) {
				m_team = xpc_peer_requirement_match_received_message(
				    rt, msg, &er);
				e_team = er != NULL;
			}
			if (rp != NULL)
				m_plat = xpc_peer_requirement_match_received_message(
				    rp, msg, NULL);
			if (re != NULL)
				m_ent = xpc_peer_requirement_match_received_message(
				    re, msg, NULL);
			if (rl != NULL) {
				m_lwcr = xpc_peer_requirement_match_received_message(
				    rl, msg, &el);
				e_lwcr = el != NULL;
			}
			if (rm != NULL)
				m_entm = xpc_peer_requirement_match_received_message(
				    rm, msg, NULL);
			dispatch_semaphore_signal(sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	{
		xpc_connection_t client = xpc_connection_create_from_endpoint(
		    xpc_endpoint_create(listener));
		int got;

		xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
			(void)e;
		});
		xpc_connection_resume(client);
		xpc_connection_send_message(client, xpc_dictionary_create_empty());
		got = wait_ms(sem, 3000);
		chk("match_received", "got=%d team=%d team_err=%d plat=%d "
		    "ent=%d lwcr=%d lwcr_err=%d entmatch=%d",
		    got, m_team, e_team, m_plat, m_ent, m_lwcr, e_lwcr, m_entm);
		xpc_connection_cancel(client);
		xpc_connection_cancel(listener);
	}
}

/* ------------------------------------------------------------- sessions */

static void
case_rich_error(void)
{
	xpc_rich_error_t e = NULL;
	xpc_session_t s = xpc_session_create_mach_service(
	    C113_MISSING_SERVICE, NULL, XPC_SESSION_CREATE_NONE, &e);
	char *d = e ? xpc_rich_error_copy_description(e) : NULL;
	char *gd = e ? xpc_copy_description((xpc_object_t)e) : NULL;
	xpc_object_t cp = e ? xpc_copy((xpc_object_t)e) : NULL;
	char *cd = cp ? xpc_rich_error_copy_description((xpc_rich_error_t)cp) :
	    NULL;

	chk("rich_error", "sess_null=%d err_nonnull=%d err_rich=%d retry=%d "
	    "desc_eq=%d generic_eq=%d typename_rich=%d copy_new=%d "
	    "copy_type_rich=%d copy_desc_eq=%d",
	    s == NULL, e != NULL,
	    e != NULL && xpc_get_type((xpc_object_t)e) == XPC_TYPE_RICH_ERROR,
	    e ? (int)xpc_rich_error_can_retry(e) : -1,
	    d != NULL && strcmp(d, C113_LOOKUP_DESC) == 0,
	    gd != NULL && strcmp(gd,
		"Can Retry: 0. Description:\"" C113_LOOKUP_DESC "\"") == 0,
	    e != NULL && strcmp(xpc_type_get_name(xpc_get_type(
		(xpc_object_t)e)), "rich error") == 0,
	    cp != NULL && cp != (xpc_object_t)e,
	    cp != NULL && xpc_get_type(cp) == XPC_TYPE_RICH_ERROR,
	    cd != NULL && d != NULL && strcmp(cd, d) == 0);
	{
		xpc_rich_error_t e2 = NULL;
		xpc_session_t s2 = xpc_session_create_xpc_service(
		    C113_MISSING_SERVICE, NULL, XPC_SESSION_CREATE_NONE, &e2);
		char *d2 = e2 ? xpc_rich_error_copy_description(e2) : NULL;

		chk("rich_error_xpcsvc", "sess_null=%d err_nonnull=%d desc_eq=%d",
		    s2 == NULL, e2 != NULL,
		    d2 != NULL && strcmp(d2, C113_LOOKUP_DESC) == 0);
	}
}

static void
case_session_missing(void)
{
	xpc_session_t s = xpc_session_create_mach_service(
	    C113_MISSING_SERVICE, NULL, XPC_SESSION_CREATE_INACTIVE, NULL);
	char *d0 = s ? xpc_session_copy_description(s) : NULL;
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int cancel_calls = 0, cancel_rich = 0;
	xpc_rich_error_t e = NULL;
	bool ok = false;
	int got = 0;
	char *d1 = NULL;

	if (s != NULL) {
		xpc_session_set_cancel_handler(s, ^(xpc_rich_error_t er) {
			cancel_calls++;
			cancel_rich = er != NULL &&
			    xpc_get_type((xpc_object_t)er) == XPC_TYPE_RICH_ERROR;
			dispatch_semaphore_signal(sem);
		});
		ok = xpc_session_activate(s, &e);
		got = wait_ms(sem, 2000);
		d1 = xpc_session_copy_description(s);
	}
	chk("session_missing", "inactive_nonnull=%d desc0=[%s] activate_ok=%d "
	    "err_nonnull=%d err_retry=%d cancel_got=%d cancel_calls=%d "
	    "cancel_rich=%d desc1=[%s]",
	    s != NULL, d0 ? d0 : "(null)", ok, e != NULL,
	    e ? (int)xpc_rich_error_can_retry(e) : -1,
	    got, cancel_calls, cancel_rich, d1 ? d1 : "(null)");
	_exit(0);
}

static void
case_session_cancelled_send(void)
{
	xpc_session_t s = xpc_session_create_mach_service(
	    C113_MISSING_SERVICE, NULL, XPC_SESSION_CREATE_INACTIVE, NULL);
	xpc_object_t m = xpc_dictionary_create_empty();
	xpc_rich_error_t se;
	char *sd = NULL;
	__block int a_called = 0, a_null = 0, a_rich = 0;
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	xpc_rich_error_t e3 = NULL;
	xpc_object_t r;
	int got = 0;

	if (s == NULL) {
		chk("session_cancelled_send", "no_session=1");
		return;
	}
	xpc_session_activate(s, NULL);
	se = xpc_session_send_message(s, m);
	if (se != NULL)
		sd = xpc_rich_error_copy_description(se);
	xpc_session_send_message_with_reply_async(s, m,
	    ^(xpc_object_t reply, xpc_rich_error_t er) {
		a_called = 1;
		a_null = reply == NULL;
		a_rich = er != NULL &&
		    xpc_get_type((xpc_object_t)er) == XPC_TYPE_RICH_ERROR;
		dispatch_semaphore_signal(sem);
	    });
	got = wait_ms(sem, 2000);
	r = xpc_session_send_message_with_reply_sync(s, m, &e3);
	chk("session_cancelled_send", "send_err_nonnull=%d send_desc_eq=%d "
	    "retry=%d async_got=%d async_called=%d async_reply_null=%d "
	    "async_err_rich=%d sync_reply_null=%d sync_err_nonnull=%d",
	    se != NULL,
	    sd != NULL && strcmp(sd,
		"Attempting to send message using a canceled session") == 0,
	    se ? (int)xpc_rich_error_can_retry(se) : -1,
	    got, a_called, a_null, a_rich, r == NULL, e3 != NULL);
	_exit(0);
}

static void
case_listener_inactive(void)
{
	xpc_listener_t l = xpc_listener_create(C113_MISSING_SERVICE, NULL,
	    XPC_LISTENER_CREATE_INACTIVE, ^(xpc_session_t p) { (void)p; }, NULL);
	char *d0 = l ? xpc_listener_copy_description(l) : NULL;
	char *d1 = NULL;

	if (l != NULL) {
		xpc_listener_cancel(l);
		d1 = xpc_listener_copy_description(l);
	}
	chk("listener_inactive", "nonnull=%d desc0=[%s] desc1=[%s]",
	    l != NULL, d0 ? d0 : "(null)", d1 ? d1 : "(null)");
	_exit(0);
}

/* ------------------------------------------------------------- dispatch */

static void
case_dispatch_extra(void)
{
	__block int ran = 0, cancelled_ran = 0, notify = 0;
	dispatch_block_t wi = dispatch_block_create(0, ^{
		ran = 1;
	});
	dispatch_block_t wc = dispatch_block_create(0, ^{
		cancelled_ran = 1;
	});
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	dispatch_group_t g;
	dispatch_queue_t q;
	char *label;
	int wrc;

	wi();
	dispatch_block_cancel(wc);
	dispatch_block_notify(wc, dispatch_get_global_queue(0, 0), ^{
		notify = 1;
		dispatch_semaphore_signal(sem);
	});
	wait_ms(sem, 2000);
	g = dispatch_group_create();
	dispatch_group_enter(g);
	wrc = (int)dispatch_group_wait(g,
	    dispatch_time(DISPATCH_TIME_NOW, 200 * NSEC_PER_MSEC));
	dispatch_group_leave(g);
	dispatch_group_wait(g, DISPATCH_TIME_FOREVER);
	q = dispatch_queue_create("c113.labelled", NULL);
	label = (char *)dispatch_queue_get_label(q);
	chk("dispatch_extra", "workitem_ran=%d cancelled_ran=%d notify=%d "
	    "group_wait_timeout=%d label_eq=%d",
	    ran, cancelled_ran, notify, wrc != 0,
	    label != NULL && strcmp(label, "c113.labelled") == 0);
}

/* ------------------------------------------------------------------ main */

typedef void (*case_fn)(void);

static const struct {
	const char *name;
	case_fn fn;
} cases[] = {
	{ "array_typed_local", case_array_typed_local },
	{ "dict_init", case_dict_init },
	{ "strfmt_date", case_strfmt_date },
	{ "shmem_local", case_shmem_local },
	{ "machsend_fd_local", case_machsend_fd_local },
	{ "wire_extra", case_wire_extra },
	{ "conn_ids", case_conn_ids },
	{ "activate", case_activate },
	{ "endpoint_session", case_endpoint_session },
	{ "endpoint_session_inactive", case_endpoint_session_inactive },
	{ "invalidation", case_invalidation },
	{ "invalidation_listener_death", case_invalidation_listener_death },
	{ "peer_req_create", case_peer_req_create },
	{ "set_peer_rcs", case_set_peer_rcs },
	{ "match_received", case_match_received },
	{ "rich_error", case_rich_error },
	{ "session_missing", case_session_missing },
	{ "session_cancelled_send", case_session_cancelled_send },
	{ "listener_inactive", case_listener_inactive },
	{ "dispatch_extra", case_dispatch_extra },
};

int
main(void)
{
	size_t i;

	setvbuf(stdout, NULL, _IOLBF, 0);
	printf("C113-BEGIN\n");
	fflush(stdout);
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		pid_t pid = fork();

		if (pid == 0) {
			alarm(10);
			cases[i].fn();
			fflush(stdout);
			_exit(0);
		}
		{
			int st = 0;

			waitpid(pid, &st, 0);
			if (WIFSIGNALED(st))
				printf("C113 %s CRASH sig=%d\n", cases[i].name,
				    WTERMSIG(st));
			else if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
				printf("C113 %s EXIT st=%d\n", cases[i].name, st);
			fflush(stdout);
		}
	}
	printf("C113-DONE fails=0\n");
	return (0);
}
