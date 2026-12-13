// SPDX-License-Identifier: MPL-2.0
/*
 * C40: libxpc breadth-2 differential probe (Apple libxpc on the host,
 * ravyn libxpc in the guest). Same C source on both sides.
 *
 *   C40-probe server <service-name>
 *   C40-probe client <service-name>
 *
 * The server checks in a bootstrap Mach service; the client drives it and
 * prints one line per check:
 *   - xpc_array/dictionary serialization edges over the wire (empty, bool,
 *     int64, uint64, double, date, uuid, string, data, nested, 1000-element
 *     array, 100-key dictionary, 256 KiB data)
 *   - launchd registration/lookup lifecycle: check-in, lookup, credentials,
 *     XPC_ERROR_CONNECTION_INVALID for a missing name, INTERRUPTED when the
 *     peer exits
 *   - xpc_pipe_create from a service name + xpc_pipe_routine round trip
 *   - xpc_transaction_begin/end and xpc_transactions_enable
 *   - send_message_with_reply_sync ordering (sync sequence and
 *     async-then-sync FIFO)
 */

#include <xpc/xpc.h>
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <uuid/uuid.h>

typedef xpc_object_t xpc_pipe_t;
extern xpc_pipe_t xpc_pipe_create(const char *name, uint64_t flags);
extern void xpc_pipe_invalidate(xpc_pipe_t pipe);
extern int xpc_pipe_routine(xpc_pipe_t pipe, xpc_object_t msg, xpc_object_t *reply);
extern void xpc_transactions_enable(void);

#define TIMEOUT_NS (8 * NSEC_PER_SEC)

static int g_pass;
static int g_fail;

static void
check(const char *name, int ok)
{
	printf("C40 check=%s %s\n", name, ok ? "PASS" : "FAIL");
	if (ok)
		g_pass++;
	else
		g_fail++;
}

/* ---- probe-local deep equality (independent of libxpc's xpc_equal) ---- */

static bool
deep_eq(xpc_object_t a, xpc_object_t b)
{
	xpc_type_t ta, tb;

	if (a == NULL || b == NULL)
		return (a == b);
	ta = xpc_get_type(a);
	tb = xpc_get_type(b);
	if (ta != tb)
		return (false);
	if (ta == XPC_TYPE_BOOL)
		return (xpc_bool_get_value(a) == xpc_bool_get_value(b));
	if (ta == XPC_TYPE_INT64)
		return (xpc_int64_get_value(a) == xpc_int64_get_value(b));
	if (ta == XPC_TYPE_UINT64)
		return (xpc_uint64_get_value(a) == xpc_uint64_get_value(b));
	if (ta == XPC_TYPE_DOUBLE) {
		double x = xpc_double_get_value(a);
		double y = xpc_double_get_value(b);
		return (memcmp(&x, &y, sizeof(x)) == 0);
	}
	if (ta == XPC_TYPE_DATE)
		return (xpc_date_get_value(a) == xpc_date_get_value(b));
	if (ta == XPC_TYPE_STRING) {
		size_t la = xpc_string_get_length(a), lb = xpc_string_get_length(b);
		return (la == lb && memcmp(xpc_string_get_string_ptr(a),
		    xpc_string_get_string_ptr(b), la) == 0);
	}
	if (ta == XPC_TYPE_DATA) {
		size_t la = xpc_data_get_length(a), lb = xpc_data_get_length(b);
		return (la == lb && memcmp(xpc_data_get_bytes_ptr(a),
		    xpc_data_get_bytes_ptr(b), la) == 0);
	}
	if (ta == XPC_TYPE_UUID)
		return (memcmp(xpc_uuid_get_bytes(a), xpc_uuid_get_bytes(b),
		    sizeof(uuid_t)) == 0);
	if (ta == XPC_TYPE_ARRAY) {
		size_t i, n = xpc_array_get_count(a);
		if (n != xpc_array_get_count(b))
			return (false);
		for (i = 0; i < n; i++)
			if (!deep_eq(xpc_array_get_value(a, i),
			    xpc_array_get_value(b, i)))
				return (false);
		return (true);
	}
	if (ta == XPC_TYPE_DICTIONARY) {
		__block bool eq = true;
		if (xpc_dictionary_get_count(a) !=
		    xpc_dictionary_get_count(b))
			return (false);
		xpc_dictionary_apply(a, ^bool(const char *k, xpc_object_t v) {
			eq = deep_eq(v, xpc_dictionary_get_value(b, k));
			return eq;
		});
		return (eq);
	}
	return (false);
}

/* ---- value table shared by both sides ---- */

static const char *g_names[] = {
	"empty-array", "empty-dict", "bool", "int64", "uint64", "double",
	"date", "uuid", "string-empty", "string-utf8", "string-long",
	"data", "nested", "array1000", "dict100", "large-data", "dict-types",
};
#define NNAMES (sizeof(g_names) / sizeof(g_names[0]))

static xpc_object_t
mk_value(const char *name)
{
	if (strcmp(name, "empty-array") == 0)
		return (xpc_array_create(NULL, 0));
	if (strcmp(name, "empty-dict") == 0)
		return (xpc_dictionary_create(NULL, NULL, 0));
	if (strcmp(name, "bool") == 0) {
		xpc_object_t a = xpc_array_create(NULL, 0);
		xpc_array_append_value(a, xpc_bool_create(true));
		xpc_array_append_value(a, xpc_bool_create(false));
		xpc_array_append_value(a, xpc_bool_create(true));
		return (a);
	}
	if (strcmp(name, "int64") == 0) {
		int64_t v[] = { INT64_MIN, -1, 0, 1, INT64_MAX };
		xpc_object_t a = xpc_array_create(NULL, 0);
		for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); i++)
			xpc_array_append_value(a, xpc_int64_create(v[i]));
		return (a);
	}
	if (strcmp(name, "uint64") == 0) {
		uint64_t v[] = { 0, 1, UINT64_MAX };
		xpc_object_t a = xpc_array_create(NULL, 0);
		for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); i++)
			xpc_array_append_value(a, xpc_uint64_create(v[i]));
		return (a);
	}
	if (strcmp(name, "double") == 0) {
		double v[] = { 0.5, -2.25, 1e300, 1.0 / 3.0 };
		xpc_object_t a = xpc_array_create(NULL, 0);
		for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); i++)
			xpc_array_append_value(a, xpc_double_create(v[i]));
		return (a);
	}
	if (strcmp(name, "date") == 0) {
		xpc_object_t a = xpc_array_create(NULL, 0);
		xpc_array_append_value(a, xpc_date_create(0));
		xpc_array_append_value(a, xpc_date_create(1700000000123456789LL));
		return (a);
	}
	if (strcmp(name, "uuid") == 0) {
		uuid_t u1, u2;
		xpc_object_t a = xpc_array_create(NULL, 0);
		for (int i = 0; i < 16; i++) {
			u1[i] = (uint8_t)i;
			u2[i] = (uint8_t)(0xff - i);
		}
		xpc_array_append_value(a, xpc_uuid_create(u1));
		xpc_array_append_value(a, xpc_uuid_create(u2));
		return (a);
	}
	if (strcmp(name, "string-empty") == 0) {
		xpc_object_t a = xpc_array_create(NULL, 0);
		xpc_array_append_value(a, xpc_string_create(""));
		return (a);
	}
	if (strcmp(name, "string-utf8") == 0) {
		xpc_object_t a = xpc_array_create(NULL, 0);
		xpc_array_append_value(a, xpc_string_create("h\xc3\xa9llo \xe2\x98\x83"));
		return (a);
	}
	if (strcmp(name, "string-long") == 0) {
		char *big = malloc(4097);
		xpc_object_t a = xpc_array_create(NULL, 0);
		memset(big, 'a', 4096);
		big[4096] = '\0';
		xpc_array_append_value(a, xpc_string_create(big));
		free(big);
		return (a);
	}
	if (strcmp(name, "data") == 0) {
		uint8_t one = 0x5a;
		uint8_t *buf = malloc(65536);
		xpc_object_t a = xpc_array_create(NULL, 0);
		for (int i = 0; i < 65536; i++)
			buf[i] = (uint8_t)(i * 7);
		xpc_array_append_value(a, xpc_data_create(NULL, 0));
		xpc_array_append_value(a, xpc_data_create(&one, 1));
		xpc_array_append_value(a, xpc_data_create(buf, 65536));
		free(buf);
		return (a);
	}
	if (strcmp(name, "nested") == 0) {
		xpc_object_t cur = xpc_string_create("leaf");
		for (int depth = 0; depth < 10; depth++) {
			xpc_object_t next;
			if (depth % 2 == 0) {
				next = xpc_array_create(NULL, 0);
				xpc_array_append_value(next, cur);
				xpc_array_append_value(next,
				    xpc_int64_create(depth));
			} else {
				char key[16];
				snprintf(key, sizeof(key), "d%d", depth);
				next = xpc_dictionary_create(NULL, NULL, 0);
				xpc_dictionary_set_value(next, key, cur);
				xpc_dictionary_set_bool(next, "even",
				    depth % 2 == 0);
			}
			xpc_release(cur);
			cur = next;
		}
		return (cur);
	}
	if (strcmp(name, "array1000") == 0) {
		xpc_object_t a = xpc_array_create(NULL, 0);
		for (uint64_t i = 0; i < 1000; i++)
			xpc_array_append_value(a, xpc_uint64_create(i * 977));
		return (a);
	}
	if (strcmp(name, "dict100") == 0) {
		xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
		char key[16];
		for (int i = 0; i < 100; i++) {
			snprintf(key, sizeof(key), "k%d", i);
			switch (i % 5) {
			case 0:
				xpc_dictionary_set_uint64(d, key, (uint64_t)i);
				break;
			case 1:
				xpc_dictionary_set_string(d, key, "str");
				break;
			case 2:
				xpc_dictionary_set_bool(d, key, i % 2 == 0);
				break;
			case 3:
				xpc_dictionary_set_double(d, key, i / 3.0);
				break;
			default:
				xpc_dictionary_set_int64(d, key, -i);
				break;
			}
		}
		return (d);
	}
	if (strcmp(name, "large-data") == 0) {
		size_t n = 256 * 1024;
		uint8_t *buf = malloc(n);
		for (size_t i = 0; i < n; i++)
			buf[i] = (uint8_t)(i ^ (i >> 8));
		xpc_object_t o = xpc_data_create(buf, n);
		free(buf);
		return (o);
	}
	if (strcmp(name, "dict-types") == 0) {
		uuid_t u;
		uint8_t blob[32];
		xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
		for (int i = 0; i < 16; i++)
			u[i] = (uint8_t)(i * 3);
		for (int i = 0; i < 32; i++)
			blob[i] = (uint8_t)(255 - i);
		xpc_dictionary_set_bool(d, "bool", true);
		xpc_dictionary_set_int64(d, "int64", INT64_MIN);
		xpc_dictionary_set_uint64(d, "uint64", UINT64_MAX);
		xpc_dictionary_set_double(d, "double", -1.5);
		xpc_dictionary_set_date(d, "date", 1234567890123456789LL);
		xpc_dictionary_set_uuid(d, "uuid", u);
		xpc_dictionary_set_string(d, "string", "value");
		xpc_dictionary_set_data(d, "data", blob, sizeof(blob));
		return (d);
	}
	return (NULL);
}

/* ---- server ---- */

static void
server_reply(xpc_connection_t peer, xpc_object_t msg, bool ok, xpc_object_t echo)
{
	xpc_object_t rep = xpc_dictionary_create_reply(msg);

	if (rep == NULL)
		return;
	xpc_dictionary_set_bool(rep, "ok", ok);
	if (xpc_dictionary_get_value(msg, "seq") != NULL)
		xpc_dictionary_set_uint64(rep, "seq",
		    xpc_dictionary_get_uint64(msg, "seq"));
	if (echo != NULL)
		xpc_dictionary_set_value(rep, "echo", echo);
	xpc_connection_send_message(peer, rep);
	xpc_release(rep);
}

static void
server_message(xpc_connection_t peer, xpc_object_t msg)
{
	const char *chk;

	if (xpc_get_type(msg) != XPC_TYPE_DICTIONARY) {
		server_reply(peer, msg, false, NULL);
		return;
	}
	chk = xpc_dictionary_get_string(msg, "check");
	if (chk == NULL) {
		server_reply(peer, msg, false, NULL);
		return;
	}
	if (strcmp(chk, "die") == 0) {
		server_reply(peer, msg, true, NULL);
		usleep(200000);
		exit(0);
	}
	if (strcmp(chk, "creds") == 0) {
		xpc_object_t rep = xpc_dictionary_create_reply(msg);
		if (rep != NULL) {
			xpc_dictionary_set_bool(rep, "ok",
			    xpc_connection_get_pid(peer) ==
			    (pid_t)xpc_dictionary_get_int64(msg, "pid"));
			xpc_dictionary_set_int64(rep, "spid", getpid());
			xpc_connection_send_message(peer, rep);
			xpc_release(rep);
		}
		return;
	}
	{
		xpc_object_t v = xpc_dictionary_get_value(msg, "value");
		xpc_object_t exp = mk_value(chk);
		bool ok = exp != NULL && deep_eq(v, exp);
		if (exp != NULL)
			xpc_release(exp);
		server_reply(peer, msg, ok, v);
	}
}

static int
run_server(const char *name)
{
	xpc_connection_t l;

	setvbuf(stdout, NULL, _IONBF, 0);
	l = xpc_connection_create_mach_service(name, NULL,
	    XPC_CONNECTION_MACH_SERVICE_LISTENER);
	if (l == NULL) {
		fprintf(stderr, "C40 server: listener NULL\n");
		return (1);
	}
	xpc_connection_set_event_handler(l, ^(xpc_object_t ev) {
		if (xpc_get_type(ev) == XPC_TYPE_CONNECTION) {
			xpc_connection_t peer = ev;
			xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
				server_message(peer, m);
			});
			xpc_connection_resume(peer);
		}
	});
	xpc_connection_resume(l);
	printf("C40 server-ready\n");
	dispatch_main();
	return (0);
}

/* ---- client ---- */

static xpc_connection_t g_conn;

static xpc_object_t
send_sync(xpc_connection_t c, xpc_object_t msg)
{
	__block xpc_object_t result = NULL;
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);

	xpc_connection_send_message_with_reply(c, msg, NULL,
	    ^(xpc_object_t o) {
		result = xpc_retain(o);
		dispatch_semaphore_signal(sem);
	});
	if (dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW,
	    TIMEOUT_NS)) != 0) {
		printf("C40 send-timeout\n");
		result = NULL;
	}
	dispatch_release(sem);
	return (result);
}

static void
detail_ser(const char *name, xpc_object_t sent, xpc_object_t rep)
{
	xpc_object_t echo = NULL;

	if (rep != NULL && xpc_get_type(rep) == XPC_TYPE_DICTIONARY)
		echo = xpc_dictionary_get_value(rep, "echo");
	fprintf(stderr, "C40 detail ser-%s ok=%d echo=%p\n", name,
	    rep != NULL && xpc_dictionary_get_bool(rep, "ok"), echo);
	if (sent != NULL && echo != NULL &&
	    xpc_get_type(sent) == XPC_TYPE_ARRAY &&
	    xpc_get_type(echo) == XPC_TYPE_ARRAY) {
		size_t n = xpc_array_get_count(sent);
		for (size_t i = 0; i < n; i++) {
			xpc_object_t a = xpc_array_get_value(sent, i);
			xpc_object_t b = xpc_array_get_value(echo, i);
			if (xpc_get_type(a) == XPC_TYPE_STRING)
				fprintf(stderr,
				    "C40 detail [%zu] sent-len=%zu got-len=%zu\n",
				    i, xpc_string_get_length(a),
				    b != NULL ? xpc_string_get_length(b) : 0);
		}
	}
}

static void
ser_checks(xpc_connection_t c)
{
	for (size_t i = 0; i < NNAMES; i++) {
		const char *n = g_names[i];
		xpc_object_t v = mk_value(n);
		xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
		xpc_object_t rep, echo;
		char label[64];
		bool ok = false;

		xpc_dictionary_set_string(msg, "check", n);
		xpc_dictionary_set_value(msg, "value", v);
		rep = send_sync(c, msg);
		if (rep != NULL && xpc_get_type(rep) == XPC_TYPE_DICTIONARY) {
			echo = xpc_dictionary_get_value(rep, "echo");
			ok = xpc_dictionary_get_bool(rep, "ok") &&
			    deep_eq(echo, v);
		}
		snprintf(label, sizeof(label), "ser-%s", n);
		check(label, ok);
		if (!ok)
			detail_ser(n, v, rep);
		if (rep != NULL)
			xpc_release(rep);
		xpc_release(msg);
		xpc_release(v);
	}
}

static xpc_object_t g_err_event;
static dispatch_semaphore_t g_err_sem;

static void
error_handler(xpc_object_t ev)
{
	if (xpc_get_type(ev) == XPC_TYPE_ERROR) {
		if (g_err_event == NULL)
			g_err_event = xpc_retain(ev);
		dispatch_semaphore_signal(g_err_sem);
	}
}

static void
lifecycle_checks(xpc_connection_t c, const char *name)
{
	char missing[256];
	xpc_connection_t m;
	xpc_object_t msg, rep;

	/* Lookup of a name nobody registered: XPC_ERROR_CONNECTION_INVALID. */
	snprintf(missing, sizeof(missing), "%s.missing", name);
	g_err_event = NULL;
	g_err_sem = dispatch_semaphore_create(0);
	m = xpc_connection_create_mach_service(missing, NULL, 0);
	xpc_connection_set_event_handler(m, ^(xpc_object_t ev) {
		error_handler(ev);
	});
	xpc_connection_resume(m);
	dispatch_semaphore_wait(g_err_sem, dispatch_time(DISPATCH_TIME_NOW,
	    TIMEOUT_NS));
	check("lookup-missing", g_err_event == XPC_ERROR_CONNECTION_INVALID);
	if (g_err_event != NULL)
		xpc_release(g_err_event);
	g_err_event = NULL;
	dispatch_release(g_err_sem);
	xpc_connection_cancel(m);

	/* Credentials both ways: peer pid as seen by each side. */
	msg = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(msg, "check", "creds");
	xpc_dictionary_set_int64(msg, "pid", getpid());
	rep = send_sync(c, msg);
	check("creds-peer-pid", rep != NULL &&
	    xpc_dictionary_get_bool(rep, "ok") &&
	    xpc_connection_get_pid(c) ==
	    (pid_t)xpc_dictionary_get_int64(rep, "spid"));
	if (rep != NULL)
		xpc_release(rep);
	xpc_release(msg);

	/* The client's own credentials are sane (uid matches getuid). */
	check("creds-self-uid", xpc_connection_get_euid(c) == geteuid());
}

static void
pipe_checks(const char *name)
{
	char missing[256];
	xpc_pipe_t p;
	xpc_object_t msg, rep;
	int r;

	snprintf(missing, sizeof(missing), "%s.missing", name);
	p = xpc_pipe_create(missing, 0);
	check("pipe-create-missing", p == NULL);
	if (p != NULL)
		xpc_pipe_invalidate(p);

	p = xpc_pipe_create(name, 0);
	check("pipe-create", p != NULL);
	if (p == NULL)
		return;
	msg = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(msg, "check", "empty-dict");
	xpc_dictionary_set_value(msg, "value",
	    xpc_dictionary_create(NULL, NULL, 0));
	rep = NULL;
	r = xpc_pipe_routine(p, msg, &rep);
	check("pipe-routine", r == 0 && rep != NULL &&
	    xpc_dictionary_get_bool(rep, "ok"));
	if (rep != NULL)
		xpc_release(rep);
	xpc_release(msg);
	xpc_pipe_invalidate(p);
}

static void
transaction_checks(void)
{
	dispatch_semaphore_t sem;

	xpc_transactions_enable();
	xpc_transaction_begin();
	xpc_transaction_begin();
	sem = dispatch_semaphore_create(0);
	dispatch_async(dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^{
		dispatch_semaphore_signal(sem);
	});
	xpc_transaction_end();
	xpc_transaction_end();
	check("transaction-balanced",
	    dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW,
	    TIMEOUT_NS)) == 0);
	dispatch_release(sem);
}

static void
order_checks(xpc_connection_t c)
{
	bool ok = true;
	int i;

	for (i = 0; i < 16; i++) {
		xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
		xpc_object_t rep;
		xpc_dictionary_set_uint64(msg, "seq", (uint64_t)i);
		rep = send_sync(c, msg);
		if (rep == NULL || xpc_get_type(rep) != XPC_TYPE_DICTIONARY ||
		    xpc_dictionary_get_uint64(rep, "seq") != (uint64_t)i)
			ok = false;
		if (rep != NULL)
			xpc_release(rep);
		xpc_release(msg);
	}
	check("order-sync", ok);

	/* Async replies then a sync reply: per-connection FIFO. */
	{
		static uint64_t seen[8];
		__block int nseen = 0;
		dispatch_semaphore_t done = dispatch_semaphore_create(0);
		dispatch_queue_t q = dispatch_queue_create("c40.order", NULL);
		xpc_object_t msg, rep;

		memset(seen, 0, sizeof(seen));
		for (i = 0; i < 8; i++) {
			char key[16];
			msg = xpc_dictionary_create(NULL, NULL, 0);
			snprintf(key, sizeof(key), "a%d", i);
			xpc_dictionary_set_uint64(msg, "seq", (uint64_t)i);
			xpc_dictionary_set_string(msg, "tag", key);
			xpc_connection_send_message_with_reply(c, msg, q,
			    ^(xpc_object_t o) {
				if (xpc_get_type(o) == XPC_TYPE_DICTIONARY &&
				    nseen < 8)
					seen[nseen++] =
					    xpc_dictionary_get_uint64(o, "seq");
				dispatch_semaphore_signal(done);
			});
			xpc_release(msg);
		}
		msg = xpc_dictionary_create(NULL, NULL, 0);
		xpc_dictionary_set_uint64(msg, "seq", 100);
		rep = send_sync(c, msg);
		check("order-sync-after-async", rep != NULL &&
		    xpc_dictionary_get_uint64(rep, "seq") == 100);
		if (rep != NULL)
			xpc_release(rep);
		xpc_release(msg);
		for (i = 0; i < 8; i++)
			dispatch_semaphore_wait(done,
			    dispatch_time(DISPATCH_TIME_NOW, TIMEOUT_NS));
		ok = nseen == 8;
		for (i = 0; i < 8 && ok; i++)
			if (seen[i] != (uint64_t)i)
				ok = false;
		check("order-async-fifo", ok);
		dispatch_release(done);
		dispatch_release(q);
	}
}

static void
die_check(xpc_connection_t c)
{
	xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t rep;

	/* The host does not deterministically report a dead service through a
	 * kept-open pipe (routine can still succeed), so only the interruption
	 * event is pinned here. */
	xpc_dictionary_set_string(msg, "check", "die");
	rep = send_sync(c, msg);
	if (rep != NULL)
		xpc_release(rep);
	xpc_release(msg);
	g_err_event = NULL;
	g_err_sem = dispatch_semaphore_create(0);
	dispatch_semaphore_wait(g_err_sem, dispatch_time(DISPATCH_TIME_NOW,
	    TIMEOUT_NS));
	check("error-interrupted", g_err_event == XPC_ERROR_CONNECTION_INTERRUPTED);
	if (g_err_event != NULL)
		xpc_release(g_err_event);
	g_err_event = NULL;
	dispatch_release(g_err_sem);
}

static int
run_client(const char *name)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	g_conn = xpc_connection_create_mach_service(name, NULL, 0);
	if (g_conn == NULL) {
		printf("C40 client: connection NULL\n");
		return (1);
	}
	g_err_sem = dispatch_semaphore_create(0);
	xpc_connection_set_event_handler(g_conn, ^(xpc_object_t ev) {
		error_handler(ev);
	});
	xpc_connection_resume(g_conn);

	ser_checks(g_conn);
	lifecycle_checks(g_conn, name);
	pipe_checks(name);
	transaction_checks();
	order_checks(g_conn);
	die_check(g_conn);

	printf("C40-END pass=%d fail=%d\n", g_pass, g_fail);
	return (g_fail == 0 ? 0 : 1);
}

int
main(int argc, char **argv)
{
	if (argc != 3) {
		fprintf(stderr, "usage: C40-probe server|client <name>\n");
		return (2);
	}
	if (strcmp(argv[1], "server") == 0)
		return (run_server(argv[2]));
	if (strcmp(argv[1], "client") == 0)
		return (run_client(argv[2]));
	fprintf(stderr, "C40-probe: unknown mode %s\n", argv[1]);
	return (2);
}
