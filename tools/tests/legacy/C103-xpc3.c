// SPDX-License-Identifier: MPL-2.0
/*
 * C103-xpc3.c - host/guest differential probe for libxpc serialization
 * edges and accessor corners (CANON Phase 1), plus the Mach audit token
 * attribution check (kernel-provided euid/pid vs geteuid/getpid).
 *
 * Every line is "C103 <section>_<check> key=value...". The full dictionary
 * round trip echoes each key over an in-process XPC connection and compares
 * it with xpc_equal, so a lost type or a truncated value names its key.
 */
#include <dispatch/dispatch.h>
#include <xpc/xpc.h>
#include <mach/mach.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <uuid/uuid.h>

extern const char *xpc_type_get_name(xpc_type_t type);

static void
chk(const char *name, const char *fmt, ...)
{
	va_list ap;
	printf("C103 %s ", name);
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
	printf("C103-DONE fails=99 watchdog=1\n");
	fflush(stdout);
	_exit(3);
}

static int
wait_ms(dispatch_semaphore_t sem, int ms)
{
	return dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW,
	    (int64_t)ms * NSEC_PER_MSEC)) == 0;
}

static void
sec_roundtrip(void)
{
	dispatch_queue_t q = dispatch_queue_create("c103.rt", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
		if (xpc_get_type(event) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = (xpc_connection_t)event;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
				return;
			if (xpc_dictionary_get_bool(m, "no_reply"))
				return;
			xpc_connection_t remote =
			    xpc_dictionary_get_remote_connection(m);
			xpc_object_t reply = xpc_dictionary_create_reply(m);
			if (reply == NULL)
				return;
			xpc_dictionary_apply(m, ^bool(const char *k,
			    xpc_object_t v) {
				xpc_dictionary_set_value(reply, k, v);
				return true;
			});
			xpc_connection_send_message(remote, reply);
			xpc_release(reply);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t event) {
		(void)event;
	});
	xpc_connection_resume(client);

	xpc_object_t sent = xpc_dictionary_create(NULL, NULL, 0);
	uuid_t zu = {0};
	uuid_t fu = {0xff,0xfe,0xfd,0xfc,0xfb,0xfa,0xf9,0xf8,
	    0xf7,0xf6,0xf5,0xf4,0xf3,0xf2,0xf1,0xf0};
	xpc_dictionary_set_string(sent, "empty_str", "");
	xpc_dictionary_set_data(sent, "empty_data", "", 0);
	xpc_dictionary_set_int64(sent, "i64min", INT64_MIN);
	xpc_dictionary_set_uint64(sent, "u64max", UINT64_MAX);
	xpc_dictionary_set_double(sent, "dbl_inf", 1.0 / 0.0);
	xpc_dictionary_set_double(sent, "dbl_negzero", -0.0);
	xpc_dictionary_set_bool(sent, "bool_false", false);
	xpc_dictionary_set_date(sent, "date_neg", -123456789);
	xpc_dictionary_set_uuid(sent, "uuid_zero", zu);
	xpc_dictionary_set_uuid(sent, "uuid_full", fu);
	xpc_dictionary_set_string(sent, "unicode", "h\xc3\xa9llo \xe2\x9c\x93");
	char big[65536];
	for (size_t i = 0; i < sizeof big; i++)
		big[i] = (char)(i * 7);
	xpc_dictionary_set_data(sent, "big", big, sizeof big);
	xpc_object_t empty_arr = xpc_array_create(NULL, 0);
	xpc_dictionary_set_value(sent, "empty_arr", empty_arr);
	xpc_release(empty_arr);
	xpc_object_t empty_dict = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_value(sent, "empty_dict", empty_dict);
	xpc_release(empty_dict);
	xpc_object_t deep = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t cur = deep;
	for (int i = 0; i < 8; i++) {
		xpc_object_t next = xpc_dictionary_create(NULL, NULL, 0);
		xpc_dictionary_set_uint64(next, "level", (uint64_t)i);
		xpc_dictionary_set_value(cur, "next", next);
		xpc_release(next);
		cur = xpc_dictionary_get_value(cur, "next");
	}
	xpc_dictionary_set_value(sent, "deep", deep);
	xpc_release(deep);
	xpc_object_t many = xpc_array_create(NULL, 0);
	for (int i = 0; i < 100; i++)
		xpc_array_append_value(many, xpc_int64_create(i));
	xpc_dictionary_set_value(sent, "many", many);
	xpc_release(many);

	xpc_object_t got = xpc_connection_send_message_with_reply_sync(client, sent);
	int all = 0;
	if (got != NULL && xpc_get_type(got) == XPC_TYPE_DICTIONARY) {
		static const char *keys[] = { "empty_str", "empty_data",
		    "i64min", "u64max", "dbl_inf", "dbl_negzero", "bool_false",
		    "date_neg", "uuid_zero", "uuid_full", "unicode", "big",
		    "empty_arr", "empty_dict", "deep", "many" };
		all = 1;
		for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
			int eq = xpc_equal(xpc_dictionary_get_value(sent, keys[i]),
			    xpc_dictionary_get_value(got, keys[i]));
			chk("s_rt", "key=%s eq=%d", keys[i], eq);
			if (!eq)
				all = 0;
		}
		chk("s_rt_count", "sent=%zu got=%zu",
		    xpc_dictionary_get_count(sent),
		    xpc_dictionary_get_count(got));
	} else {
		chk("s_rt", "reply_type=%s",
		    got ? xpc_type_get_name(xpc_get_type(got)) : "(null)");
	}
	chk("s_rt_all", "all_equal=%d", all);
	xpc_release(sent);
	if (got != NULL)
		xpc_release(got);

	/* A pending reply call must be failed with an error when the peer
	 * goes away, not left waiting forever. */
	dispatch_semaphore_t esem = dispatch_semaphore_create(0);
	__block int pending_is_error = -1, pending_invalid = 0;
	__block int pending_interrupted = 0;
	xpc_object_t noreply = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_bool(noreply, "no_reply", true);
	xpc_connection_send_message_with_reply(client, noreply, q,
	    ^(xpc_object_t r) {
		pending_is_error = r != NULL &&
		    xpc_get_type(r) == XPC_TYPE_ERROR;
		if (r != NULL) {
			pending_invalid = xpc_equal(r, XPC_ERROR_CONNECTION_INVALID);
			pending_interrupted = xpc_equal(r,
			    XPC_ERROR_CONNECTION_INTERRUPTED);
		}
		dispatch_semaphore_signal(esem);
	});
	xpc_release(noreply);
	xpc_connection_cancel(listener);
	int signalled = wait_ms(esem, 2000);
	chk("c_pending_peer_cancel",
	    "signalled=%d is_error=%d invalid=%d interrupted=%d", signalled,
	    pending_is_error, pending_invalid, pending_interrupted);

	/* Cancelling the connection that owns a pending reply fails it too. */
	xpc_connection_t l3 = xpc_connection_create(NULL, q);
	xpc_connection_set_event_handler(l3, ^(xpc_object_t ev) { (void)ev; });
	xpc_connection_resume(l3);
	xpc_connection_t c3 = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(l3));
	xpc_connection_set_event_handler(c3, ^(xpc_object_t ev) { (void)ev; });
	xpc_connection_resume(c3);
	dispatch_semaphore_t esem2 = dispatch_semaphore_create(0);
	__block int own_invalid = 0, own_interrupted = 0;
	xpc_object_t noreply2 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_bool(noreply2, "no_reply", true);
	xpc_connection_send_message_with_reply(c3, noreply2, q,
	    ^(xpc_object_t r) {
		if (r != NULL) {
			own_invalid = xpc_equal(r, XPC_ERROR_CONNECTION_INVALID);
			own_interrupted = xpc_equal(r,
			    XPC_ERROR_CONNECTION_INTERRUPTED);
		}
		dispatch_semaphore_signal(esem2);
	});
	xpc_release(noreply2);
	xpc_connection_cancel(c3);
	int signalled2 = wait_ms(esem2, 2000);
	chk("c_pending_own_cancel", "signalled=%d invalid=%d interrupted=%d",
	    signalled2, own_invalid, own_interrupted);

	xpc_connection_cancel(client);
	xpc_object_t after = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t ar = xpc_connection_send_message_with_reply_sync(client, after);
	chk("c_after_cancel", "is_error=%d is_invalid=%d",
	    ar != NULL && xpc_get_type(ar) == XPC_TYPE_ERROR,
	    ar != NULL && xpc_equal(ar, XPC_ERROR_CONNECTION_INVALID));
	if (ar != NULL)
		xpc_release(ar);
	xpc_release(after);
}

static void
sec_accessors(void)
{
	xpc_object_t d = xpc_data_create("abcdef", 6);
	char buf[16];
	size_t n;
	memset(buf, 'X', sizeof buf);
	n = xpc_data_get_bytes(d, buf, 4, 10);
	chk("a_bytes_tail", "n=%zu text=%.*s", n, (int)n, buf);
	memset(buf, 'X', sizeof buf);
	n = xpc_data_get_bytes(d, buf, 6, 1);
	chk("a_bytes_eof", "n=%zu first=%c", n, buf[0]);
	n = xpc_data_get_bytes(xpc_string_create("abc"), buf, 0, 3);
	chk("a_bytes_wrong_type", "n=%zu", n);
	xpc_release(d);

	int p[2];
	if (pipe(p) == 0) {
		xpc_object_t arr = xpc_array_create(NULL, 0);
		xpc_array_append_value(arr, xpc_fd_create(p[0]));
		xpc_array_append_value(arr, xpc_uint64_create(7));
		int fd = xpc_array_dup_fd(arr, 0);
		chk("a_arr_dup_fd", "fd_ok=%d non_fd=%d", fd >= 0,
		    xpc_array_dup_fd(arr, 1));
		if (fd >= 0)
			close(fd);
		xpc_release(arr);
		close(p[0]);
		close(p[1]);
	}

	xpc_object_t dict = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_uint64(dict, "a", 1);
	xpc_dictionary_set_value(dict, "missing", NULL);
	chk("a_dict_empty_set", "count=%zu", xpc_dictionary_get_count(dict));
	xpc_release(dict);

	xpc_object_t fmt = xpc_string_create_with_format("n=%d s=%s", 7, "x");
	chk("a_string_format", "text=%s len=%zu",
	    xpc_string_get_string_ptr(fmt), xpc_string_get_length(fmt));
	xpc_release(fmt);

	xpc_object_t c1 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(c1, "k", "v");
	xpc_object_t c2 = xpc_copy(c1);
	chk("a_copy_equal", "eq=%d is_copy=%d", xpc_equal(c1, c2), c1 != c2);
	xpc_release(c1);
	xpc_release(c2);
}

static void
sec_audit_token(void)
{
	audit_token_t tok;
	mach_msg_type_number_t count = TASK_AUDIT_TOKEN_COUNT;
	memset(&tok, 0, sizeof tok);
	kern_return_t kr = task_info(mach_task_self(), TASK_AUDIT_TOKEN,
	    (task_info_t)&tok, &count);
	chk("k_audit_token", "kr=%d euid_match=%d pid_match=%d",
	    kr, kr == KERN_SUCCESS && tok.val[1] == (unsigned)geteuid(),
	    kr == KERN_SUCCESS && tok.val[5] == (unsigned)getpid());
}

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	signal(SIGALRM, watchdog);
	alarm(30);
	printf("C103-BEGIN\n");
	sec_accessors();
	sec_roundtrip();
	sec_audit_token();
	printf("C103-DONE fails=0\n");
	return 0;
}
