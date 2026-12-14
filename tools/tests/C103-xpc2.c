// SPDX-License-Identifier: MPL-2.0
/*
 * C103-xpc2.c - extended host/guest differential probe for libxpc and
 * libdispatch (CANON Phase 1): object accessors, copy/equal/hash, apply,
 * dictionary/array edge cases, connection create/send/reply/cancel paths,
 * dispatch QoS mapping, timers, sources, blocks, data and IO.
 *
 * One binary, built with the host SDK and with the guest SDK; every line is
 * "C103 <section>_<check> key=value...". Nothing depends on pid, time or
 * pointers (pointers are normalized to 0xPTR in descriptions).
 *
 * Usage: C103-xpc2
 */
#include <dispatch/dispatch.h>
#include <xpc/xpc.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <uuid/uuid.h>

extern const char *xpc_type_get_name(xpc_type_t type);
extern int xpc_endpoint_compare(xpc_endpoint_t endpoint1, xpc_endpoint_t endpoint2);
extern unsigned int qos_class_main(void);
extern unsigned int qos_class_self(void);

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

static void
normptrs(char *s)
{
	for (char *p = s; (p = strstr(p, "0x")) != NULL;) {
		char *e = p + 2;
		while ((*e >= '0' && *e <= '9') || (*e >= 'a' && *e <= 'f'))
			e++;
		if (e > p + 2) {
			memmove(p + 5, e, strlen(e) + 1);
			memcpy(p, "0xPTR", 5);
			p += 5;
		} else
			p += 2;
	}
}

static void
desc(const char *tag, xpc_object_t o)
{
	char *s = o ? xpc_copy_description(o) : NULL;
	if (s)
		normptrs(s);
	chk(tag, "type=%s desc=%s",
	    o ? xpc_type_get_name(xpc_get_type(o)) : "(null)",
	    s ? s : "(null)");
	free(s);
}

static int
wait_ms(dispatch_semaphore_t sem, int ms)
{
	dispatch_time_t t = dispatch_time(DISPATCH_TIME_NOW,
	    (int64_t)ms * NSEC_PER_MSEC);
	return dispatch_semaphore_wait(sem, t) == 0;
}

/* ---------------------------------------------------------------- objects */

static void
sec_objects(void)
{
	xpc_object_t o;
	uuid_t uu = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};

	/* type names for every public type */
	o = xpc_null_create();
	chk("o_type_null", "name=%s", xpc_type_get_name(xpc_get_type(o)));
	xpc_release(o);
	o = xpc_bool_create(true);
	chk("o_type_bool", "name=%s", xpc_type_get_name(xpc_get_type(o)));
	xpc_release(o);
	o = xpc_int64_create(-7);
	chk("o_type_int64", "name=%s", xpc_type_get_name(xpc_get_type(o)));
	xpc_release(o);
	o = xpc_uint64_create(7);
	chk("o_type_uint64", "name=%s", xpc_type_get_name(xpc_get_type(o)));
	xpc_release(o);
	o = xpc_double_create(1.5);
	chk("o_type_double", "name=%s", xpc_type_get_name(xpc_get_type(o)));
	xpc_release(o);
	o = xpc_date_create(0);
	chk("o_type_date", "name=%s", xpc_type_get_name(xpc_get_type(o)));
	xpc_release(o);
	o = xpc_data_create("x", 1);
	chk("o_type_data", "name=%s", xpc_type_get_name(xpc_get_type(o)));
	xpc_release(o);
	o = xpc_string_create("x");
	chk("o_type_string", "name=%s", xpc_type_get_name(xpc_get_type(o)));
	xpc_release(o);
	o = xpc_uuid_create(uu);
	chk("o_type_uuid", "name=%s", xpc_type_get_name(xpc_get_type(o)));
	xpc_release(o);
	o = xpc_array_create(NULL, 0);
	chk("o_type_array", "name=%s", xpc_type_get_name(xpc_get_type(o)));
	xpc_release(o);
	o = xpc_dictionary_create(NULL, NULL, 0);
	chk("o_type_dict", "name=%s", xpc_type_get_name(xpc_get_type(o)));
	xpc_release(o);
	chk("o_type_error", "name=%s",
	    xpc_type_get_name(xpc_get_type(XPC_ERROR_CONNECTION_INVALID)));
	o = xpc_fd_create(open("/dev/null", O_RDONLY));
	chk("o_type_fd", "name=%s", xpc_type_get_name(xpc_get_type(o)));
	xpc_release(o);

	/* scalars: round trips and edge values */
	o = xpc_int64_create(INT64_MIN);
	chk("o_i64min", "got=%lld", (long long)xpc_int64_get_value(o));
	xpc_release(o);
	o = xpc_int64_create(INT64_MAX);
	chk("o_i64max", "got=%lld", (long long)xpc_int64_get_value(o));
	xpc_release(o);
	o = xpc_uint64_create(UINT64_MAX);
	chk("o_u64max", "got=%llu",
	    (unsigned long long)xpc_uint64_get_value(o));
	xpc_release(o);
	o = xpc_double_create(-0.0);
	chk("o_dbl_negzero", "signbit=%d value=%.1f",
	    signbit(xpc_double_get_value(o)) ? 1 : 0, xpc_double_get_value(o));
	xpc_release(o);
	o = xpc_double_create(1e300);
	chk("o_dbl_big", "eq=%d", xpc_double_get_value(o) == 1e300);
	xpc_release(o);
	o = xpc_date_create(123456789);
	chk("o_date", "got=%lld", (long long)xpc_date_get_value(o));
	xpc_release(o);

	/* strings: length is bytes, not characters */
	o = xpc_string_create("h\xc3\xa9llo");
	chk("o_string_utf8", "len=%zu strlen=%zu ptrlen=%zu",
	    xpc_string_get_length(o), strlen("h\xc3\xa9llo"),
	    strlen(xpc_string_get_string_ptr(o)));
	xpc_release(o);

	/* data: empty and partial reads */
	o = xpc_data_create("", 0);
	chk("o_data_empty", "len=%zu ptr_null=%d", xpc_data_get_length(o),
	    xpc_data_get_bytes_ptr(o) == NULL);
	xpc_release(o);
	o = xpc_data_create("abcdef", 6);
	unsigned char part[3] = {0};
	size_t n = xpc_data_get_bytes(o, part, 2, 3);
	chk("o_data_partial", "n=%zu bytes=%c%c%c", n, part[0], part[1], part[2]);
	xpc_release(o);

	/* uuid bytes */
	o = xpc_uuid_create(uu);
	const uint8_t *ub = xpc_uuid_get_bytes(o);
	chk("o_uuid", "first=%u last=%u", ub[0], ub[15]);
	xpc_release(o);

	/* fd dup: same file description, independent descriptor */
	int fd = open("/dev/null", O_RDONLY);
	o = xpc_fd_create(fd);
	int fd2 = xpc_fd_dup(o);
	struct stat st;
	chk("o_fd_dup", "dup_ok=%d fstat_ok=%d", fd2 >= 0,
	    fd2 >= 0 && fstat(fd2, &st) == 0);
	if (fd2 >= 0)
		close(fd2);
	xpc_release(o);
	close(fd);

	/* equality across independently created objects */
	xpc_object_t a = xpc_string_create("same");
	xpc_object_t b = xpc_string_create("same");
	xpc_object_t c = xpc_string_create("diff");
	chk("o_eq_string", "eq_same=%d eq_diff=%d hash_same=%d",
	    xpc_equal(a, b), xpc_equal(a, c), xpc_hash(a) == xpc_hash(b));
	xpc_release(a); xpc_release(b); xpc_release(c);

	xpc_object_t d1 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t d2 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_uint64(d1, "k1", 1);
	xpc_dictionary_set_string(d1, "k2", "v");
	xpc_dictionary_set_string(d2, "k2", "v");
	xpc_dictionary_set_uint64(d2, "k1", 1);
	chk("o_eq_dict_order", "eq=%d hash=%d", xpc_equal(d1, d2),
	    xpc_hash(d1) == xpc_hash(d2));
	xpc_release(d1); xpc_release(d2);

	xpc_object_t i1 = xpc_int64_create(1);
	xpc_object_t i2 = xpc_uint64_create(1);
	chk("o_eq_int_uint", "eq=%d", xpc_equal(i1, i2));
	xpc_release(i1); xpc_release(i2);

	xpc_object_t e1 = xpc_data_create("zz", 2);
	xpc_object_t e2 = xpc_data_create("zz", 2);
	chk("o_eq_data", "eq=%d hash=%d", xpc_equal(e1, e2),
	    xpc_hash(e1) == xpc_hash(e2));
	xpc_release(e1); xpc_release(e2);

	chk("o_eq_error", "same=%d diff=%d",
	    xpc_equal(XPC_ERROR_CONNECTION_INVALID, XPC_ERROR_CONNECTION_INVALID),
	    xpc_equal(XPC_ERROR_CONNECTION_INVALID,
	    XPC_ERROR_CONNECTION_INTERRUPTED));
	desc("o_desc_error", XPC_ERROR_CONNECTION_INVALID);

	/* copy is deep and independent */
	xpc_object_t src = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t arr = xpc_array_create(NULL, 0);
	xpc_array_append_value(arr, xpc_string_create("one"));
	xpc_dictionary_set_value(src, "arr", arr);
	xpc_release(arr);
	xpc_object_t cp = xpc_copy(src);
	chk("o_copy_initial", "eq=%d", xpc_equal(src, cp));
	xpc_object_t cp_arr = xpc_dictionary_get_value(cp, "arr");
	xpc_array_append_value(cp_arr, xpc_string_create("two"));
	chk("o_copy_deep", "src_count=%zu copy_count=%zu eq_after=%d",
	    xpc_array_get_count(xpc_dictionary_get_value(src, "arr")),
	    xpc_array_get_count(cp_arr), xpc_equal(src, cp));
	xpc_release(cp);
	xpc_release(src);

	/* containers: counts, apply, bounds, removal */
	xpc_object_t dict = xpc_dictionary_create(NULL, NULL, 0);
	for (int i = 0; i < 5; i++) {
		char key[8];
		snprintf(key, sizeof key, "k%d", i);
		xpc_dictionary_set_int64(dict, key, i);
	}
	__block int64_t sum = 0;
	__block int cnt = 0;
	xpc_dictionary_apply(dict, ^bool(const char *k, xpc_object_t v) {
		(void)k;
		sum += xpc_int64_get_value(v);
		cnt++;
		return true;
	});
	chk("o_dict_apply", "count=%d sum=%lld get_count=%zu", cnt,
	    (long long)sum, xpc_dictionary_get_count(dict));
	xpc_dictionary_set_value(dict, "k0", NULL);
	chk("o_dict_remove", "count=%zu has=%d", xpc_dictionary_get_count(dict),
	    xpc_dictionary_get_value(dict, "k0") != NULL);
	xpc_release(dict);

	xpc_object_t xa = xpc_array_create(NULL, 0);
	for (int i = 0; i < 4; i++)
		xpc_array_append_value(xa, xpc_uint64_create((uint64_t)(i * 10)));
	__block uint64_t asum = 0;
	xpc_array_apply(xa, ^bool(size_t idx, xpc_object_t v) {
		(void)idx;
		asum += xpc_uint64_get_value(v);
		return true;
	});
	chk("o_array_apply", "count=%zu sum=%llu last=%llu idx3_eq=%d",
	    xpc_array_get_count(xa), (unsigned long long)asum,
	    (unsigned long long)xpc_array_get_uint64(xa, 3),
	    xpc_equal(xpc_array_get_value(xa, 3), xpc_uint64_create(30)));
	xpc_release(xa);

	/* missing-key getters */
	xpc_object_t md = xpc_dictionary_create(NULL, NULL, 0);
	size_t dlen = 12345;
	chk("o_dict_missing",
	    "str_null=%d u64=%llu bool=%d data_null=%d len=%zu",
	    xpc_dictionary_get_string(md, "nope") == NULL,
	    (unsigned long long)xpc_dictionary_get_uint64(md, "nope"),
	    xpc_dictionary_get_bool(md, "nope"),
	    xpc_dictionary_get_data(md, "nope", &dlen) == NULL, dlen);
	xpc_release(md);
}

/* ------------------------------------------------------------- connection */

static void
sec_connection(void)
{
	dispatch_queue_t q = dispatch_queue_create("c103.xpc", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	__block uint64_t sync_reply = 0;
	__block int replied = 0;
	__block int plain_reply_null = -1;
	__block int fd_read = -1;
	dispatch_semaphore_t psem = dispatch_semaphore_create(0);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
		if (xpc_get_type(event) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = (xpc_connection_t)event;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
				return;
			xpc_connection_t remote =
			    xpc_dictionary_get_remote_connection(m);
			if (xpc_dictionary_get_value(m, "rich") != NULL) {
				xpc_object_t reply = xpc_dictionary_create_reply(m);
				if (reply == NULL)
					return;
				static const char *keys[] = { "str", "data",
				    "i64", "u64", "boolv", "dbl", "date",
				    "uuid", "arr", "nested" };
				for (size_t i = 0; i < 10; i++)
					xpc_dictionary_set_value(reply, keys[i],
					    xpc_dictionary_get_value(m, keys[i]));
				xpc_dictionary_set_bool(reply, "seen", true);
				xpc_connection_send_message(remote, reply);
				xpc_release(reply);
				return;
			}
			if (xpc_dictionary_get_value(m, "plain") != NULL) {
				plain_reply_null =
				    xpc_dictionary_create_reply(m) == NULL;
				xpc_object_t push =
				    xpc_dictionary_create(NULL, NULL, 0);
				xpc_dictionary_set_bool(push, "pushed", true);
				xpc_connection_send_message(remote, push);
				xpc_release(push);
				return;
			}
			if (xpc_dictionary_get_value(m, "fdmsg") != NULL) {
				xpc_object_t fdo =
				    xpc_dictionary_get_value(m, "fdmsg");
				int fd = xpc_fd_dup(fdo);
				char buf[4] = {0};
				ssize_t n = fd >= 0 ? read(fd, buf, 3) : -1;
				if (fd >= 0)
					close(fd);
				xpc_object_t reply = xpc_dictionary_create_reply(m);
				if (reply == NULL)
					return;
				xpc_dictionary_set_int64(reply, "fdread", n);
				xpc_connection_send_message(remote, reply);
				xpc_release(reply);
				return;
			}
			xpc_object_t reply = xpc_dictionary_create_reply(m);
			if (reply == NULL)
				return;
			replied = 1;
			xpc_dictionary_set_uint64(reply, "r",
			    xpc_dictionary_get_uint64(m, "n") * 2);
			xpc_connection_send_message(remote, reply);
			xpc_release(reply);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	chk("c_listen_name", "name_null=%d pid_self=%d",
	    xpc_connection_get_name(listener) == NULL,
	    xpc_connection_get_pid(listener) == getpid());
	xpc_connection_t named = xpc_connection_create("c103.named", q);
	chk("c_named_name", "name=%s",
	    xpc_connection_get_name(named) ?: "(null)");
	xpc_connection_cancel(named);

	xpc_endpoint_t ep = xpc_endpoint_create(listener);
	xpc_endpoint_t ep2 = xpc_endpoint_create(listener);
	xpc_connection_t l2 = xpc_connection_create(NULL, q);
	xpc_endpoint_t ep3 = xpc_endpoint_create(l2);
	xpc_connection_t client = xpc_connection_create_from_endpoint(ep);
	xpc_connection_set_event_handler(client, ^(xpc_object_t event) {
		if (xpc_get_type(event) != XPC_TYPE_DICTIONARY)
			return;
		if (xpc_dictionary_get_value(event, "pushed") != NULL)
			dispatch_semaphore_signal(psem);
	});
	xpc_connection_resume(client);

	/* Only zero versus nonzero is stable: for different endpoints the
	 * host returns an address-order value (-1 or 1 across runs). */
	chk("c_endpoint_compare", "self=%d same_listener=%d diff_nonzero=%d",
	    xpc_endpoint_compare(ep, ep), xpc_endpoint_compare(ep, ep2),
	    xpc_endpoint_compare(ep, ep3) != 0);
	chk("c_client_name", "name_null=%d",
	    xpc_connection_get_name(client) == NULL);

	xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_uint64(msg, "n", 21);
	xpc_object_t reply = xpc_connection_send_message_with_reply_sync(client, msg);
	if (reply != NULL && xpc_get_type(reply) == XPC_TYPE_DICTIONARY)
		sync_reply = xpc_dictionary_get_uint64(reply, "r");
	chk("c_sync_reply", "reply=%llu server_replied=%d",
	    (unsigned long long)sync_reply, replied);
	if (reply != NULL)
		xpc_release(reply);
	xpc_release(msg);

	int ctx = 42;
	xpc_connection_set_context(client, &ctx);
	chk("c_context", "same=%d value=%d",
	    xpc_connection_get_context(client) == &ctx,
	    *(int *)xpc_connection_get_context(client));
	xpc_connection_set_context(client, NULL);

	chk("c_client_ids", "pid_self=%d euid_self=%d gid_self=%d asid_nonzero=%d",
	    xpc_connection_get_pid(client) == getpid(),
	    xpc_connection_get_euid(client) == geteuid(),
	    xpc_connection_get_egid(client) == getegid(),
	    xpc_connection_get_asid(client) != 0);

	/* rich dictionary round trip: every public type survives packing */
	xpc_object_t rich = xpc_dictionary_create(NULL, NULL, 0);
	uuid_t ru = {9,8,7,6,5,4,3,2,1,0,1,2,3,4,5,6};
	xpc_dictionary_set_string(rich, "str", "hello");
	xpc_dictionary_set_data(rich, "data", "abc", 3);
	xpc_dictionary_set_int64(rich, "i64", -1234567890123LL);
	xpc_dictionary_set_uint64(rich, "u64", 12345678901234567890ULL);
	xpc_dictionary_set_bool(rich, "boolv", true);
	xpc_dictionary_set_double(rich, "dbl", 3.25);
	xpc_dictionary_set_date(rich, "date", 123456789);
	xpc_dictionary_set_uuid(rich, "uuid", ru);
	xpc_object_t rarr = xpc_array_create(NULL, 0);
	xpc_array_append_value(rarr, xpc_string_create("a1"));
	xpc_array_append_value(rarr, xpc_uint64_create(99));
	xpc_dictionary_set_value(rich, "arr", rarr);
	xpc_release(rarr);
	xpc_object_t rnested = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(rnested, "k", "v");
	xpc_dictionary_set_value(rich, "nested", rnested);
	xpc_release(rnested);
	xpc_dictionary_set_bool(rich, "rich", true);
	reply = xpc_connection_send_message_with_reply_sync(client, rich);
	int rich_ok = 0, rich_seen = 0;
	if (reply != NULL && xpc_get_type(reply) == XPC_TYPE_DICTIONARY) {
		rich_seen = xpc_dictionary_get_bool(reply, "seen");
		static const char *keys[] = { "str", "data", "i64", "u64",
		    "boolv", "dbl", "date", "uuid", "arr", "nested" };
		rich_ok = 1;
		for (size_t i = 0; i < 10; i++)
			if (!xpc_equal(xpc_dictionary_get_value(reply, keys[i]),
			    xpc_dictionary_get_value(rich, keys[i])))
				rich_ok = 0;
	}
	chk("c_rich_roundtrip", "seen=%d all_equal=%d", rich_seen, rich_ok);
	if (reply != NULL)
		xpc_release(reply);
	xpc_release(rich);

	/* plain send: create_reply must be NULL, push comes back */
	xpc_object_t plain = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_bool(plain, "plain", true);
	xpc_connection_send_message(client, plain);
	xpc_release(plain);
	int pushed = wait_ms(psem, 2000);
	chk("c_plain_reply", "pushed=%d reply_null=%d", pushed,
	    plain_reply_null);

	/* fd transfer through the connection */
	int pfd[2];
	if (pipe(pfd) == 0) {
		(void)!write(pfd[1], "fd!", 3);
		xpc_object_t fdmsg = xpc_dictionary_create(NULL, NULL, 0);
		xpc_dictionary_set_value(fdmsg, "fdmsg", xpc_fd_create(pfd[0]));
		reply = xpc_connection_send_message_with_reply_sync(client, fdmsg);
		if (reply != NULL && xpc_get_type(reply) == XPC_TYPE_DICTIONARY)
			fd_read = (int)xpc_dictionary_get_int64(reply, "fdread");
		chk("c_fd_roundtrip", "read=%d", fd_read);
		if (reply != NULL)
			xpc_release(reply);
		xpc_release(fdmsg);
		close(pfd[0]);
		close(pfd[1]);
	}

	/* missing Mach service: sync send returns the invalid error */
	xpc_connection_t miss = xpc_connection_create_mach_service(
	    "com.ravynos.c103.missing", q, 0);
	xpc_connection_set_event_handler(miss, ^(xpc_object_t event) {
		(void)event;
	});
	xpc_connection_resume(miss);
	chk("c_mach_name", "name=%s",
	    xpc_connection_get_name(miss) ?: "(null)");
	xpc_object_t m2 = xpc_dictionary_create(NULL, NULL, 0);
	reply = xpc_connection_send_message_with_reply_sync(miss, m2);
	chk("c_mach_missing_sync", "is_error=%d is_invalid=%d",
	    reply != NULL && xpc_get_type(reply) == XPC_TYPE_ERROR,
	    reply != NULL && xpc_equal(reply, XPC_ERROR_CONNECTION_INVALID));
	if (reply != NULL)
		xpc_release(reply);
	xpc_release(m2);
	xpc_connection_cancel(miss);

	/* double cancel must be safe; transactions do not crash */
	xpc_connection_cancel(client);
	xpc_connection_cancel(client);
	xpc_transaction_begin();
	xpc_transaction_end();
	chk("c_cancel_twice", "ok=%d", 1);

	xpc_connection_cancel(listener);
	xpc_connection_cancel(l2);
	xpc_release(ep);
	xpc_release(ep2);
	xpc_release(ep3);
}

/* --------------------------------------------------------------- dispatch */

static void
sec_dispatch(void)
{
	dispatch_queue_t bq2 = dispatch_queue_create("c103.blk", NULL);

	/* QoS attribute on a custom queue maps to qos_class_self in a block */
	dispatch_queue_attr_t battr = dispatch_queue_attr_make_with_qos_class(
	    DISPATCH_QUEUE_SERIAL, QOS_CLASS_BACKGROUND, 0);
	dispatch_queue_t bq = dispatch_queue_create("c103.bg", battr);
	__block unsigned int bgqos = 0;
	dispatch_semaphore_t qsem = dispatch_semaphore_create(0);
	dispatch_async(bq, ^{ bgqos = qos_class_self(); dispatch_semaphore_signal(qsem); });
	wait_ms(qsem, 2000);
	chk("d_qos_attr_bg", "self=%u want=%u", bgqos,
	    (unsigned)QOS_CLASS_BACKGROUND);

	dispatch_queue_attr_t uattr = dispatch_queue_attr_make_with_qos_class(
	    DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INTERACTIVE, 0);
	dispatch_queue_t uq = dispatch_queue_create("c103.ui", uattr);
	__block unsigned int uiqos = 0;
	qsem = dispatch_semaphore_create(0);
	dispatch_async(uq, ^{ uiqos = qos_class_self(); dispatch_semaphore_signal(qsem); });
	wait_ms(qsem, 2000);
	chk("d_qos_attr_ui", "self=%u want=%u", uiqos,
	    (unsigned)QOS_CLASS_USER_INTERACTIVE);

	/* target queue's QoS is inherited */
	dispatch_queue_t tq = dispatch_queue_create("c103.target", battr);
	dispatch_queue_t cq = dispatch_queue_create("c103.child", NULL);
	dispatch_set_target_queue(cq, tq);
	__block unsigned int tqos = 0;
	qsem = dispatch_semaphore_create(0);
	dispatch_async(cq, ^{ tqos = qos_class_self(); dispatch_semaphore_signal(qsem); });
	wait_ms(qsem, 2000);
	chk("d_qos_target", "self=%u want=%u", tqos,
	    (unsigned)QOS_CLASS_BACKGROUND);

	/* time arithmetic */
	dispatch_time_t now = dispatch_time(DISPATCH_TIME_NOW, 0);
	dispatch_time_t later = dispatch_time(now, 1000);
	dispatch_time_t forever = dispatch_time(DISPATCH_TIME_FOREVER, 1000);
	dispatch_time_t wall = dispatch_walltime(NULL, 0);
	chk("d_time", "later_gt_now=%d forever=%d wall_nonzero=%d",
	    later > now, forever == DISPATCH_TIME_FOREVER, wall != 0);

	/* timer source fires repeatedly */
	dispatch_source_t timer = dispatch_source_create(
	    DISPATCH_SOURCE_TYPE_TIMER, 0, 0,
	    dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0));
	dispatch_semaphore_t tsem = dispatch_semaphore_create(0);
	__block int ticks = 0;
	dispatch_source_set_event_handler(timer, ^{
		ticks++;
		if (ticks == 3) {
			dispatch_source_cancel(timer);
			dispatch_semaphore_signal(tsem);
		}
	});
	dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, 0),
	    5 * NSEC_PER_MSEC, 1 * NSEC_PER_MSEC);
	dispatch_resume(timer);
	int fired = wait_ms(tsem, 3000);
	chk("d_timer_ticks", "fired=%d ticks=%d", fired, ticks);

	/* user-data source: merges accumulate */
	dispatch_source_t uds = dispatch_source_create(
	    DISPATCH_SOURCE_TYPE_DATA_ADD, 0, 0,
	    dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0));
	dispatch_semaphore_t usem = dispatch_semaphore_create(0);
	__block unsigned long utotal = 0;
	dispatch_source_set_event_handler(uds, ^{
		utotal += dispatch_source_get_data(uds);
		if (utotal >= 12)
			dispatch_semaphore_signal(usem);
	});
	dispatch_resume(uds);
	dispatch_source_merge_data(uds, 5);
	dispatch_source_merge_data(uds, 7);
	fired = wait_ms(usem, 2000);
	chk("d_source_merge", "fired=%d data=%lu", fired, utotal);
	dispatch_source_cancel(uds);

	/* registration then cancel handler, both observed */
	dispatch_source_t hs = dispatch_source_create(
	    DISPATCH_SOURCE_TYPE_DATA_ADD, 0, 0,
	    dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0));
	dispatch_semaphore_t regsem = dispatch_semaphore_create(0);
	dispatch_semaphore_t cansem = dispatch_semaphore_create(0);
	__block int add_ran = 0, cancel_ran = 0;
	dispatch_source_set_event_handler(hs, ^{});
	dispatch_source_set_registration_handler(hs, ^{
		add_ran = 1;
		dispatch_semaphore_signal(regsem);
	});
	dispatch_source_set_cancel_handler(hs, ^{
		cancel_ran = 1;
		dispatch_semaphore_signal(cansem);
	});
	dispatch_resume(hs);
	int reg = wait_ms(regsem, 2000);
	dispatch_source_cancel(hs);
	int can = wait_ms(cansem, 2000);
	chk("d_source_handlers", "reg_fired=%d add_ran=%d can_fired=%d cancel_ran=%d",
	    reg, add_ran, can, cancel_ran);

	/* blocks: create, wait, cancel */
	dispatch_block_t blk = dispatch_block_create(0, ^{});
	dispatch_async(bq2, blk);
	long bwait = dispatch_block_wait(blk,
	    dispatch_time(DISPATCH_TIME_NOW, 2000 * NSEC_PER_MSEC));
	chk("d_block_wait", "rc=%ld", bwait);
	__block int cancelled_ran = 0;
	dispatch_block_t blk2 = dispatch_block_create(0, ^{ cancelled_ran = 1; });
	dispatch_block_cancel(blk2);
	dispatch_async(bq2, blk2);
	dispatch_block_wait(blk2, DISPATCH_TIME_FOREVER);
	chk("d_block_cancel", "ran=%d", cancelled_ran);

	/* dispatch_data: concat, map, apply, subrange */
	dispatch_data_t da = dispatch_data_create("abc", 3, NULL,
	    DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t db = dispatch_data_create("de", 2, NULL,
	    DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	dispatch_data_t dc = dispatch_data_create_concat(da, db);
	const void *mapbuf = NULL;
	size_t mapsz = 0;
	dispatch_data_t mapped = dispatch_data_create_map(dc, &mapbuf, &mapsz);
	__block int dsum = 0;
	dispatch_data_apply(dc, ^bool(dispatch_data_t r, size_t off,
	    const void *buf, size_t len) {
		(void)r; (void)off;
		for (size_t i = 0; i < len; i++)
			dsum += ((const char *)buf)[i];
		return true;
	});
	dispatch_data_t sub = dispatch_data_create_subrange(dc, 1, 3);
	const void *subbuf = NULL;
	size_t subsz = 0;
	dispatch_data_t subm = dispatch_data_create_map(sub, &subbuf, &subsz);
	chk("d_data", "size=%zu map_size=%zu map_text=%.5s sub_size=%zu sub_text=%.3s sum=%d",
	    dispatch_data_get_size(dc), mapsz, (const char *)mapbuf, subsz,
	    (const char *)subbuf, dsum);
	(void)mapped;
	(void)subm;

	/* apply: zero range runs nothing, normal range sums */
	__block int apply_zero = 0, apply_sum = 0;
	dispatch_apply(0, bq2, ^(size_t i) { (void)i; apply_zero++; });
	dispatch_apply(5, bq2, ^(size_t i) { apply_sum += (int)i; });
	chk("d_apply", "zero=%d sum=%d", apply_zero, apply_sum);

	/* empty group notify still fires */
	dispatch_group_t g = dispatch_group_create();
	dispatch_semaphore_t gsem = dispatch_semaphore_create(0);
	dispatch_group_notify(g, bq2, ^{ dispatch_semaphore_signal(gsem); });
	fired = wait_ms(gsem, 2000);
	chk("d_group_empty_notify", "fired=%d", fired);

	/* semaphore signalled before wait returns immediately */
	dispatch_semaphore_t ssem = dispatch_semaphore_create(0);
	dispatch_semaphore_signal(ssem);
	long swait = dispatch_semaphore_wait(ssem, DISPATCH_TIME_NOW);
	chk("d_sem_pre", "rc=%ld", swait);

	/* once */
	__block int once_count = 0;
	for (int i = 0; i < 5; i++) {
		static dispatch_once_t once;
		dispatch_once(&once, ^{ once_count++; });
	}
	chk("d_once", "count=%d", once_count);

	/* queue-specific data and labels */
	dispatch_queue_set_specific(bq2, "c103.key", (void *)0x103, NULL);
	__block int spec = 0;
	dispatch_sync(bq2, ^{
		spec = dispatch_get_specific("c103.key") == (void *)0x103;
	});
	chk("d_specific", "match=%d label=%s", spec,
	    dispatch_queue_get_label(bq2));

	/* after: fires */
	dispatch_semaphore_t asem = dispatch_semaphore_create(0);
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_MSEC),
	    bq2, ^{ dispatch_semaphore_signal(asem); });
	fired = wait_ms(asem, 2000);
	chk("d_after", "fired=%d", fired);

	/* dispatch_read over a pipe with known bytes */
	int fds[2];
	if (pipe(fds) == 0) {
		dispatch_semaphore_t rsem = dispatch_semaphore_create(0);
		__block size_t got = 0;
		__block int rerr = -1;
		dispatch_read(fds[0], 32, bq2, ^(dispatch_data_t d, int err) {
			if (d)
				got += dispatch_data_get_size(d);
			rerr = err;
			dispatch_semaphore_signal(rsem);
		});
		(void)!write(fds[1], "hello", 5);
		close(fds[1]);
		fired = wait_ms(rsem, 2000);
		chk("d_read", "fired=%d bytes=%zu err=%d", fired, got, rerr);
		close(fds[0]);
	}

	/* dispatch_io: write then read the same file */
	char path[] = "/tmp/c103ioXXXXXX";
	int tfd = mkstemp(path);
	if (tfd >= 0) {
		dispatch_io_t io = dispatch_io_create(DISPATCH_IO_RANDOM, tfd,
		    bq2, ^(int err) { (void)err; });
		dispatch_semaphore_t wsem = dispatch_semaphore_create(0);
		dispatch_data_t wd = dispatch_data_create("abcdef", 6, NULL,
		    DISPATCH_DATA_DESTRUCTOR_DEFAULT);
		dispatch_io_write(io, 0, wd, bq2, ^(bool done, dispatch_data_t d,
		    int err) {
			(void)d; (void)err;
			if (done)
				dispatch_semaphore_signal(wsem);
		});
		int wfired = wait_ms(wsem, 2000);
		dispatch_semaphore_t iosem = dispatch_semaphore_create(0);
		__block size_t iosz = 0;
		dispatch_io_read(io, 0, 6, bq2, ^(bool done, dispatch_data_t d,
		    int err) {
			(void)err;
			if (d)
				iosz += dispatch_data_get_size(d);
			if (done)
				dispatch_semaphore_signal(iosem);
		});
		int rfired = wait_ms(iosem, 2000);
		dispatch_io_close(io, 0);
		chk("d_io", "write_fired=%d read_fired=%d bytes=%zu", wfired,
		    rfired, iosz);
		unlink(path);
	}

	dispatch_release(bq);
	dispatch_release(uq);
	dispatch_release(tq);
	dispatch_release(cq);
	dispatch_release(bq2);
}

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	signal(SIGALRM, watchdog);
	alarm(30);
	printf("C103-BEGIN\n");
	sec_objects();
	sec_connection();
	sec_dispatch();
	printf("C103-DONE fails=0\n");
	return 0;
}
