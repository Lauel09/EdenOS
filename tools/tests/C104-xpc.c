// SPDX-License-Identifier: MPL-2.0
/*
 * C104-xpc.c - host/guest differential probe for libxpc breadth (CANON
 * Phase 1): accessors on NULL/edge/wrong-typed objects, serialization edges,
 * connection async handler/cancel/credentials/audit token, xpc_activity.
 *
 * Every line is "C104 <section>_<check> key=value...". Values that differ
 * across runs (pointers, pids, time) are only ever reported as booleans.
 * Accessors that the host may treat as a programming error run in a forked
 * child so the verdict line is deterministic either way.
 */
#include <dispatch/dispatch.h>
#include <xpc/xpc.h>
#include <mach/mach.h>
#include <bsm/audit.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <uuid/uuid.h>

extern const char *xpc_type_get_name(xpc_type_t type);
extern void xpc_dictionary_get_audit_token(xpc_object_t xdict,
    audit_token_t *token);
extern void xpc_connection_get_audit_token(xpc_connection_t connection,
    audit_token_t *token);
extern char *xpc_activity_copy_identifier(xpc_activity_t activity);
/* The ravynOS SDK xpc.h still hides this declaration (#if 0); the host
 * declares it and libxpc implements it. */
extern xpc_object_t xpc_data_create_with_dispatch_data(dispatch_data_t ddata);

static int fails;

static void
chk(const char *name, const char *fmt, ...)
{
	va_list ap;
	printf("C104 %s ", name);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	putchar('\n');
	fflush(stdout);
}

static void
bad(const char *name)
{
	fails++;
	chk(name, "FAIL");
}

static char *
tname(xpc_object_t o)
{
	if (o == NULL)
		return strdup("(null)");
	return strdup(xpc_type_get_name(xpc_get_type(o)));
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
watchdog(int sig)
{
	(void)sig;
	printf("C104-DONE fails=99 watchdog=1\n");
	fflush(stdout);
	_exit(3);
}

/* openbsm audit_token_to_au32 field order: val[1] euid, val[2] egid,
 * val[5] pid (Libraries/openbsm/libbsm/bsm_wrappers.c). */
static uid_t
tok_euid(audit_token_t t)
{
	return (uid_t)t.val[1];
}

static gid_t
tok_egid(audit_token_t t)
{
	return (gid_t)t.val[2];
}

static pid_t
tok_pid(audit_token_t t)
{
	return (pid_t)t.val[5];
}

static int
wait_ms(dispatch_semaphore_t sem, int ms)
{
	return dispatch_semaphore_wait(sem,
	    dispatch_time(DISPATCH_TIME_NOW, (int64_t)ms * NSEC_PER_MSEC)) == 0;
}

/* ------------------------------------------------------- risky accessors */

static void
risky(const char *name, void (*fn)(void))
{
	int pfd[2];
	pid_t pid;
	int st;
	char buf[256];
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
	chk(name, "child=%s exit=%d sig=%d", n > 0 ? buf : "-",
	    WIFEXITED(st) ? WEXITSTATUS(st) : -1,
	    WIFSIGNALED(st) ? WTERMSIG(st) : 0);
}

static void x_i64_on_string(void) { printf("val=%lld", (long long)
    xpc_int64_get_value(xpc_string_create("s"))); }
static void x_u64_on_int(void) { printf("val=%llu", (unsigned long long)
    xpc_uint64_get_value(xpc_int64_create(-1))); }
static void x_dbl_on_string(void) { printf("val=%g",
    xpc_double_get_value(xpc_string_create("s"))); }
static void x_bool_on_int(void) { printf("val=%d",
    xpc_bool_get_value(xpc_int64_create(1))); }
static void x_date_on_string(void) { printf("val=%lld", (long long)
    xpc_date_get_value(xpc_string_create("s"))); }
static void x_uuid_on_string(void) { printf("val=%p",
    (void *)xpc_uuid_get_bytes(xpc_string_create("s"))); }
static void x_fd_on_string(void) { printf("val=%d",
    xpc_fd_dup(xpc_string_create("s"))); }
static void x_str_on_int(void) { printf("val=%p",
    (void *)xpc_string_get_string_ptr(xpc_int64_create(1))); }
static void x_data_on_string(void) { printf("val=%p",
    (void *)xpc_data_get_bytes_ptr(xpc_string_create("s"))); }
static void x_arrval_on_dict(void) { printf("val=%p", (void *)
    xpc_array_get_value(xpc_dictionary_create(NULL, NULL, 0), 0)); }
static void x_dictval_on_arr(void) { printf("val=%p", (void *)
    xpc_dictionary_get_value(xpc_array_create(NULL, 0), "k")); }
static void x_arrcount_on_dict(void) { printf("val=%zu",
    xpc_array_get_count(xpc_dictionary_create(NULL, NULL, 0))); }
static void x_desc_on_int(void) {
	char *d = xpc_copy_description(xpc_int64_create(7));
	printf("prefix=%d suffix=%d", d != NULL && strncmp(d, "<int64", 6) == 0,
	    d != NULL && strstr(d, ": 7") != NULL);
	free(d);
}
static void x_get_type_null(void) { printf("is_null=%d",
    xpc_get_type(NULL) == NULL); }

static void
sec_risky(void)
{
	risky("x_i64_on_string", x_i64_on_string);
	risky("x_u64_on_int", x_u64_on_int);
	risky("x_dbl_on_string", x_dbl_on_string);
	risky("x_bool_on_int", x_bool_on_int);
	risky("x_date_on_string", x_date_on_string);
	risky("x_uuid_on_string", x_uuid_on_string);
	risky("x_fd_on_string", x_fd_on_string);
	risky("x_str_on_int", x_str_on_int);
	risky("x_data_on_string", x_data_on_string);
	risky("x_arrval_on_dict", x_arrval_on_dict);
	risky("x_dictval_on_arr", x_dictval_on_arr);
	risky("x_arrcount_on_dict", x_arrcount_on_dict);
	risky("x_desc_on_int", x_desc_on_int);
	risky("x_get_type_null", x_get_type_null);
}

/* ------------------------------------------------------------ accessors */

static void
sec_accessors(void)
{
	xpc_object_t b = xpc_bool_create(true);
	xpc_object_t i = xpc_int64_create(INT64_MIN);
	xpc_object_t u = xpc_uint64_create(UINT64_MAX);
	xpc_object_t d = xpc_double_create(-2.5);
	xpc_object_t dt = xpc_date_create(-1234567890123LL);
	xpc_object_t nul = xpc_null_create();
	xpc_object_t s = xpc_string_create("héllo");
	uuid_t uu = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
	xpc_object_t ud = xpc_uuid_create(uu);

	chk("a_bool", "true=%d false=%d null=%d type=%s",
	    xpc_bool_get_value(b),
	    xpc_bool_get_value(xpc_bool_create(false)),
	    xpc_bool_get_value(NULL), tname(b));
	chk("a_i64", "min=%lld null=%lld", (long long)xpc_int64_get_value(i),
	    (long long)xpc_int64_get_value(NULL));
	chk("a_u64", "max=%llu null=%llu",
	    (unsigned long long)xpc_uint64_get_value(u),
	    (unsigned long long)xpc_uint64_get_value(NULL));
	chk("a_dbl", "val=%g null=%g", xpc_double_get_value(d),
	    xpc_double_get_value(NULL));
	chk("a_date", "neg=%lld null=%lld",
	    (long long)xpc_date_get_value(dt),
	    (long long)xpc_date_get_value(NULL));
	chk("a_uuid", "eq=%d null=%p", memcmp(xpc_uuid_get_bytes(ud), uu, 16) == 0,
	    (void *)xpc_uuid_get_bytes(NULL));
	chk("a_string", "text=%s len=%zu null_ptr=%p null_len=%zu",
	    xpc_string_get_string_ptr(s), xpc_string_get_length(s),
	    (void *)xpc_string_get_string_ptr(NULL),
	    xpc_string_get_length(NULL));
	xpc_object_t empty = xpc_data_create(NULL, 0);
	chk("a_data", "empty_ptr_nonnull=%d empty_len=%zu null_ptr=%p null_len=%zu",
	    xpc_data_get_bytes_ptr(empty) != NULL, xpc_data_get_length(empty),
	    (void *)xpc_data_get_bytes_ptr(NULL), xpc_data_get_length(NULL));
	char *nd = xpc_copy_description(nul);
	normptrs(nd);
	dispatch_data_t dd = dispatch_data_create("ddata", 5, NULL, NULL);
	xpc_object_t dx = xpc_data_create_with_dispatch_data(dd);
	chk("a_data_dispatch", "len=%zu text=%.*s",
	    xpc_data_get_length(dx), (int)xpc_data_get_length(dx),
	    (const char *)xpc_data_get_bytes_ptr(dx));
	xpc_release(dx);
	dispatch_release(dd);
	chk("a_null", "type=%s eq=%d desc=%s", tname(nul),
	    xpc_equal(nul, xpc_null_create()), nd);
	free(nd);

	int64_t now = xpc_date_get_value(xpc_date_create_from_current());
	chk("a_date_current", "nonzero=%d plausible=%d", now != 0,
	    now > 1700000000000000000LL && now < 1800000000000000000LL);

	int pfd[2];
	if (pipe(pfd) == 0) {
		xpc_object_t f = xpc_fd_create(pfd[0]);
		int fd2 = xpc_fd_dup(f);
		char rb[2] = {0};
		ssize_t wn = write(pfd[1], "z", 1);
		ssize_t rn = fd2 >= 0 ? read(fd2, rb, 1) : -1;
		if (fd2 >= 0)
			close(fd2);
		chk("a_fd", "dup_ok=%d distinct=%d roundtrip=%d null=%d",
		    fd2 >= 0, fd2 != pfd[0], wn == 1 && rn == 1 && rb[0] == 'z',
		    xpc_fd_dup(NULL));
		close(pfd[0]);
		close(pfd[1]);
	}

	chk("a_error", "intr=%s inval=%s term=%s eq_self=%d eq_diff=%d",
	    tname(XPC_ERROR_CONNECTION_INTERRUPTED),
	    tname(XPC_ERROR_CONNECTION_INVALID),
	    tname(XPC_ERROR_TERMINATION_IMMINENT),
	    xpc_equal(XPC_ERROR_CONNECTION_INTERRUPTED,
	    XPC_ERROR_CONNECTION_INTERRUPTED),
	    xpc_equal(XPC_ERROR_CONNECTION_INTERRUPTED,
	    XPC_ERROR_CONNECTION_INVALID));

	xpc_release(b);
	xpc_release(i);
	xpc_release(u);
	xpc_release(d);
	xpc_release(dt);
	xpc_release(nul);
	xpc_release(s);
	xpc_release(ud);
	xpc_release(empty);
}

/* ----------------------------------------------------------- serializer */

static const char *rt_keys[] = {
	"btrue", "bfalse", "i64min", "i64max", "u64max", "dnan", "dinf",
	"dnegzero", "dateneg", "datemax", "uuid", "str_empty", "str_utf8",
	"data0", "data8k", "deep", "nullv"
};

static void
sec_serializer(void)
{
	dispatch_queue_t q = dispatch_queue_create("c104.ser", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
		if (xpc_get_type(event) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = event;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
				return;
			xpc_connection_t remote =
			    xpc_dictionary_get_remote_connection(m);
			xpc_object_t reply = xpc_dictionary_create_reply(m);
			if (reply == NULL || remote == NULL)
				return;
			for (size_t k = 0; k < sizeof(rt_keys) / sizeof(rt_keys[0]); k++) {
				xpc_object_t v = xpc_dictionary_get_value(m, rt_keys[k]);
				if (v != NULL)
					xpc_dictionary_set_value(reply, rt_keys[k], v);
			}
			xpc_connection_send_message(remote, reply);
			xpc_release(reply);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);
	xpc_connection_t client =
	    xpc_connection_create_from_endpoint(xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t event) {
		(void)event;
	});
	xpc_connection_resume(client);

	uuid_t uu = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
	uint8_t big[8192];
	for (size_t k = 0; k < sizeof(big); k++)
		big[k] = (uint8_t)(k * 7);
	xpc_object_t send = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_bool(send, "btrue", true);
	xpc_dictionary_set_bool(send, "bfalse", false);
	xpc_dictionary_set_int64(send, "i64min", INT64_MIN);
	xpc_dictionary_set_int64(send, "i64max", INT64_MAX);
	xpc_dictionary_set_uint64(send, "u64max", UINT64_MAX);
	xpc_dictionary_set_double(send, "dnan", NAN);
	xpc_dictionary_set_double(send, "dinf", -INFINITY);
	xpc_dictionary_set_double(send, "dnegzero", -0.0);
	xpc_dictionary_set_date(send, "dateneg", INT64_MIN);
	xpc_dictionary_set_date(send, "datemax", INT64_MAX);
	xpc_dictionary_set_uuid(send, "uuid", uu);
	xpc_dictionary_set_string(send, "str_empty", "");
	xpc_dictionary_set_string(send, "str_utf8", "héllo ✓");
	xpc_dictionary_set_data(send, "data0", NULL, 0);
	xpc_dictionary_set_data(send, "data8k", big, sizeof(big));
	xpc_object_t deep = xpc_string_create("leaf");
	for (int k = 0; k < 8; k++) {
		xpc_object_t arr = xpc_array_create(NULL, 0);
		xpc_array_append_value(arr, deep);
		xpc_release(deep);
		deep = arr;
	}
	xpc_dictionary_set_value(send, "deep", deep);
	xpc_release(deep);
	xpc_dictionary_set_value(send, "nullv", xpc_null_create());

	dispatch_semaphore_t rsem = dispatch_semaphore_create(0);
	__block xpc_object_t reply = NULL;
	xpc_connection_send_message_with_reply(client, send, NULL,
	    ^(xpc_object_t r) {
		reply = xpc_retain(r);
		dispatch_semaphore_signal(rsem);
	});
	int rgot = wait_ms(rsem, 3000);
	if (!rgot || reply == NULL || xpc_get_type(reply) != XPC_TYPE_DICTIONARY) {
		xpc_type_t rt = xpc_get_type(reply);
		chk("s_reply", "got=%d type=%s dict=%d err=%d null=%d conn=%d arr=%d shmem=%d data=%d str=%d u64=%d",
		    rgot, tname(reply), rt == XPC_TYPE_DICTIONARY,
		    rt == XPC_TYPE_ERROR, rt == XPC_TYPE_NULL,
		    rt == XPC_TYPE_CONNECTION, rt == XPC_TYPE_ARRAY,
		    rt == XPC_TYPE_SHMEM, rt == XPC_TYPE_DATA,
		    rt == XPC_TYPE_STRING, rt == XPC_TYPE_UINT64);
	} else {
		for (size_t k = 0; k < sizeof(rt_keys) / sizeof(rt_keys[0]); k++) {
			const char *key = rt_keys[k];
			xpc_object_t a = xpc_dictionary_get_value(send, key);
			xpc_object_t b = xpc_dictionary_get_value(reply, key);
			int eq;
			if (a == NULL || b == NULL)
				eq = -1;
			else if (strcmp(key, "dnan") == 0)
				eq = isnan(xpc_double_get_value(b));
			else if (strcmp(key, "dinf") == 0)
				eq = isinf(xpc_double_get_value(b)) &&
				    signbit(xpc_double_get_value(b));
			else if (strcmp(key, "dnegzero") == 0)
				eq = xpc_double_get_value(b) == 0.0 &&
				    signbit(xpc_double_get_value(b));
			else
				eq = xpc_equal(a, b);
			chk(key, "type=%s eq=%d", tname(b), eq);
		}
		xpc_release(reply);
	}
	xpc_release(send);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
}

/* ----------------------------------------------------------- connection */

static void
sec_connection(void)
{
	dispatch_queue_t q = dispatch_queue_create("c104.conn", NULL);
	dispatch_semaphore_t peer_sem = dispatch_semaphore_create(0);
	dispatch_semaphore_t push_sem = dispatch_semaphore_create(0);
	dispatch_semaphore_t cancel_sem = dispatch_semaphore_create(0);
	__block int peer_ids = 0;
	__block int msg_token = 0;
	__block int push_order = 0;
	__block int push_seen = 0;
	__block int cancel_invalid = 0;

	xpc_connection_t listener = xpc_connection_create(NULL, q);
	xpc_connection_set_event_handler(listener, ^(xpc_object_t event) {
		if (xpc_get_type(event) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = event;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
				return;
			if (xpc_dictionary_get_value(m, "hello") != NULL) {
				audit_token_t tok;
				memset(&tok, 0, sizeof(tok));
				xpc_dictionary_get_audit_token(m, &tok);
				uid_t euid = tok_euid(tok);
				pid_t pid = tok_pid(tok);
				peer_ids = xpc_connection_get_pid(peer) == getpid() &&
				    xpc_connection_get_euid(peer) == geteuid() &&
				    xpc_connection_get_egid(peer) == getegid();
				msg_token = pid == getpid() && euid == geteuid();
				dispatch_semaphore_signal(peer_sem);
				for (int k = 1; k <= 3; k++) {
					xpc_object_t p = xpc_dictionary_create(NULL, NULL, 0);
					xpc_dictionary_set_int64(p, "seq", k);
					xpc_connection_send_message(peer, p);
					xpc_release(p);
				}
				xpc_object_t end = xpc_dictionary_create(NULL, NULL, 0);
				xpc_dictionary_set_bool(end, "end", true);
				xpc_connection_send_message(peer, end);
				xpc_release(end);
			}
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);
	xpc_connection_t client =
	    xpc_connection_create_from_endpoint(xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t event) {
		if (xpc_get_type(event) == XPC_TYPE_ERROR) {
			if (xpc_equal(event, XPC_ERROR_CONNECTION_INVALID))
				cancel_invalid = 1;
			dispatch_semaphore_signal(cancel_sem);
			return;
		}
		if (xpc_get_type(event) != XPC_TYPE_DICTIONARY)
			return;
		if (xpc_dictionary_get_bool(event, "end")) {
			dispatch_semaphore_signal(push_sem);
			return;
		}
		int64_t seq = xpc_dictionary_get_int64(event, "seq");
		push_seen++;
		push_order = push_order * 10 + (int)seq;
	});
	xpc_connection_resume(client);

	audit_token_t ctok;
	memset(&ctok, 0, sizeof(ctok));
	xpc_connection_get_audit_token(client, &ctok);
	uint32_t c0 = ((uint32_t *)&ctok)[0];
	int fresh_zero = 1;
	for (size_t k = 0; k < sizeof(ctok) / sizeof(uint32_t); k++)
		if (((uint32_t *)&ctok)[k] != 0)
			fresh_zero = 0;
	(void)c0;

	xpc_object_t hello = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_bool(hello, "hello", true);
	xpc_connection_send_message(client, hello);
	xpc_release(hello);
	int peer_ok = wait_ms(peer_sem, 2000);
	int push_ok = wait_ms(push_sem, 2000);
	chk("c_peer", "got=%d ids_self=%d msg_token_self=%d",
	    peer_ok, peer_ids, msg_token);
	chk("c_push", "done=%d count=%d order=%d", push_ok, push_seen,
	    push_order);

	memset(&ctok, 0, sizeof(ctok));
	xpc_connection_get_audit_token(client, &ctok);
	uid_t ceuid = tok_euid(ctok);
	pid_t cpid = tok_pid(ctok);
	chk("c_conn_token", "fresh_zero=%d pid_self=%d euid_self=%d",
	    fresh_zero, cpid == getpid(), ceuid == geteuid());

	xpc_connection_cancel(client);
	int cancelled = wait_ms(cancel_sem, 2000);
	chk("c_cancel_event", "signal=%d invalid=%d", cancelled, cancel_invalid);

	/* Not resumed: whether launchd accepts a check-in for an undeclared
	 * service is launchd policy (macOS refuses, ravynOS accepts), not a
	 * libxpc fact; only the connection's identity is pinned here. */
	xpc_connection_t ml = xpc_connection_create_mach_service(
	    "com.ravynos.c104.listen", q, XPC_CONNECTION_MACH_SERVICE_LISTENER);
	chk("c_mach_listener", "created=%d name_ok=%d pid_self=%d euid_self=%d egid_self=%d",
	    ml != NULL, ml != NULL && strcmp(xpc_connection_get_name(ml),
	    "com.ravynos.c104.listen") == 0,
	    ml != NULL && xpc_connection_get_pid(ml) == getpid(),
	    ml != NULL && xpc_connection_get_euid(ml) == geteuid(),
	    ml != NULL && xpc_connection_get_egid(ml) == getegid());
	xpc_connection_cancel(ml);

	xpc_connection_t mc = xpc_connection_create_mach_service(
	    "com.ravynos.c104.missing", q, 0);
	xpc_connection_set_event_handler(mc, ^(xpc_object_t event) {
		(void)event;
	});
	xpc_connection_resume(mc);
	/* pid is the stable part; the host's euid/egid for a failed Mach
	 * lookup are not deterministic (not self and not zero), so unpinned. */
	chk("c_mach_client_ids", "pid_zero=%d name_ok=%d",
	    xpc_connection_get_pid(mc) == 0,
	    strcmp(xpc_connection_get_name(mc), "com.ravynos.c104.missing") == 0);
	xpc_connection_cancel(mc);

	xpc_connection_cancel(listener);
}

/* ------------------------------------------------------------- activity */

static void
sec_activity(void)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int64_t state = -1;
	__block int64_t crit_count = -2;
	__block int ident_ok = 0;
	__block int defer = -1;
	__block int set_done = -1;
	__block int state_after = -1;

	xpc_activity_register("com.ravynos.c104.activity", XPC_ACTIVITY_CHECK_IN,
	    ^(xpc_activity_t act) {
		state = xpc_activity_get_state(act);
		char *id = xpc_activity_copy_identifier(act);
		ident_ok = id != NULL &&
		    strcmp(id, "com.ravynos.c104.activity") == 0;
		free(id);
		xpc_object_t crit = xpc_activity_copy_criteria(act);
		crit_count = crit == NULL ? -1 : xpc_dictionary_get_count(crit);
		defer = xpc_activity_should_defer(act);
		set_done = xpc_activity_set_state(act, XPC_ACTIVITY_STATE_DONE);
		state_after = (int)xpc_activity_get_state(act);
		dispatch_semaphore_signal(sem);
	});
	int got = wait_ms(sem, 3000);
	chk("act_checkin",
	    "got=%d state=%lld ident=%d crit_null=%d defer=%d set_done=%d state_after=%lld",
	    got, (long long)state, ident_ok, crit_count == -1, defer, set_done,
	    (long long)state_after);
	xpc_activity_unregister("com.ravynos.c104.activity");

	dispatch_semaphore_t sem2 = dispatch_semaphore_create(0);
	xpc_object_t crit = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(crit, XPC_ACTIVITY_INTERVAL, 3600);
	xpc_activity_register("com.ravynos.c104.activity2", crit,
	    ^(xpc_activity_t act) {
		(void)act;
		dispatch_semaphore_signal(sem2);
	});
	int got2 = wait_ms(sem2, 500);
	chk("act_future", "handler_now=%d", got2);
	xpc_activity_unregister("com.ravynos.c104.activity2");
}

int
main(void)
{
	signal(SIGALRM, watchdog);
	alarm(120);
	printf("C104-BEGIN\n");
	fflush(stdout);

	sec_risky();
	sec_accessors();
	sec_serializer();
	sec_connection();
	sec_activity();

	printf("C104-DONE fails=%d\n", fails);
	return fails == 0 ? 0 : 1;
}
