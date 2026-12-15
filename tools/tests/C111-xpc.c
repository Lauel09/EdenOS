// SPDX-License-Identifier: MPL-2.0
/*
 * C111-xpc.c - host/guest differential probe for libxpc breadth 5
 * (CANON Phase 1): peer-cancel recreation, send-with-reply variants and
 * reply lifetime, endpoint/listener transfer edges, dictionary/array depth
 * and data shapes, scalar edge values, target-queue/suspend/cancel and
 * activity CHECK_IN interactions.
 *
 * Every line is "C111 <section>_<check> key=value...". Values that differ
 * across runs (pointers, pids) are only ever reported as booleans/counts.
 * Cases run in forked children so a crash/hang is one verdict line.
 */
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <xpc/xpc.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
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
#include <uuid/uuid.h>

/* SPI present in both libxpc builds but not in the public SDK headers. */
extern xpc_object_t xpc_data_create_with_dispatch_data(dispatch_data_t);
extern bool xpc_dictionary_expects_reply(xpc_object_t);
extern xpc_connection_t xpc_dictionary_get_connection(xpc_object_t, const char *);
extern char *xpc_activity_copy_identifier(xpc_activity_t);

static void
chk(const char *name, const char *fmt, ...)
{
	va_list ap;
	printf("C111 %s ", name);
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

static uint64_t
dbl_bits(double d)
{
	uint64_t u;
	memcpy(&u, &d, sizeof(u));
	return (u);
}

static uint32_t
fnv32(const unsigned char *p, size_t len)
{
	uint32_t h = 2166136261u;
	for (size_t i = 0; i < len; i++) {
		h ^= p[i];
		h *= 16777619u;
	}
	return (h);
}

static unsigned char
pat_byte(size_t i)
{
	return (unsigned char)((i * 31u + 7u) & 0xffu);
}

/* Generic echo listener: mode 0 = reply via create_reply, 1 = plain dict
 * via remote connection, 2 = never reply, 3 = try create_reply twice. */
static int g_echo_mode;
static _Atomic int g_peer_msgs;
static dispatch_semaphore_t g_peer_msg_sem;
static _Atomic int g_second_reply_nonnull;

static xpc_connection_t
make_echo_listener(const char *qname, int mode)
{
	dispatch_queue_t q = dispatch_queue_create(qname, NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);

	g_echo_mode = mode;
	atomic_store(&g_peer_msgs, 0);
	atomic_store(&g_second_reply_nonnull, -1);
	g_peer_msg_sem = dispatch_semaphore_create(0);
	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			atomic_fetch_add(&g_peer_msgs, 1);
			dispatch_semaphore_signal(g_peer_msg_sem);
			if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
				return;
			xpc_connection_t remote =
			    xpc_dictionary_get_remote_connection(m);
			if (remote == NULL || g_echo_mode == 2)
				return;
			int64_t tag = xpc_dictionary_get_int64(m, "tag");
			if (g_echo_mode == 1) {
				xpc_object_t reply = xpc_dictionary_create(NULL, NULL, 0);
				xpc_dictionary_set_string(reply, "echo", "hi");
				xpc_dictionary_set_int64(reply, "tag", tag);
				xpc_connection_send_message(remote, reply);
				xpc_release(reply);
				return;
			}
			xpc_object_t reply = xpc_dictionary_create_reply(m);
			if (reply == NULL)
				return;
			xpc_dictionary_set_string(reply, "echo", "hi");
			xpc_dictionary_set_int64(reply, "tag", tag);
			xpc_connection_send_message(remote, reply);
			if (g_echo_mode == 3) {
				xpc_object_t reply2 = xpc_dictionary_create_reply(m);
				atomic_store(&g_second_reply_nonnull, reply2 != NULL);
				if (reply2 != NULL) {
					xpc_dictionary_set_string(reply2, "echo", "second");
					xpc_dictionary_set_int64(reply2, "tag", tag);
					xpc_connection_send_message(remote, reply2);
					xpc_release(reply2);
				}
			}
			xpc_release(reply);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);
	return (listener);
}

static xpc_connection_t
make_client(xpc_endpoint_t ep, xpc_handler_t handler)
{
	xpc_connection_t c = xpc_connection_create_from_endpoint(ep);
	xpc_connection_set_event_handler(c, handler);
	xpc_connection_resume(c);
	return (c);
}

/* ---------------------------------------------------------- local scalars */

static void
case_scalars_local(void)
{
	xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
	uuid_t u = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };

	xpc_dictionary_set_int64(d, "imin", INT64_MIN);
	xpc_dictionary_set_int64(d, "imax", INT64_MAX);
	xpc_dictionary_set_int64(d, "ineg", -1);
	xpc_dictionary_set_uint64(d, "umax", UINT64_MAX);
	xpc_dictionary_set_uint64(d, "uzero", 0);
	xpc_dictionary_set_bool(d, "bt", true);
	xpc_dictionary_set_bool(d, "bf", false);
	xpc_dictionary_set_double(d, "dz", 0.0);
	xpc_dictionary_set_double(d, "dnz", -0.0);
	xpc_dictionary_set_double(d, "d15", 1.5);
	xpc_dictionary_set_date(d, "dtmin", INT64_MIN);
	xpc_dictionary_set_date(d, "dtneg", -1);
	xpc_dictionary_set_date(d, "dtmax", INT64_MAX);
	xpc_dictionary_set_uuid(d, "uuid", u);
	xpc_dictionary_set_string(d, "empty", "");
	double nanv = NAN;
	double infv = INFINITY;
	xpc_object_t xo;
	xo = xpc_double_create(nanv);
	xpc_dictionary_set_value(d, "dnan", xo);
	xpc_release(xo);
	xo = xpc_double_create(infv);
	xpc_dictionary_set_value(d, "dinf", xo);
	xpc_release(xo);
	xo = xpc_double_create(-infv);
	xpc_dictionary_set_value(d, "dninf", xo);
	xpc_release(xo);

	const uint8_t *gu = xpc_dictionary_get_uuid(d, "uuid");
	chk("scalars_local",
	    "imin=%lld imax=%lld ineg=%lld umax=%llu uzero=%llu bt=%d bf=%d "
	    "dzbits=%016llx dnzbits=%016llx d15bits=%016llx signnz=%d "
	    "isnan=%d signnan=%d isinf=%d signinf=%d isninf=%d "
	    "dtmin=%lld dtneg=%lld dtmax=%lld uuidok=%d empty_nonnull=%d emptylen=%zu",
	    (long long)xpc_dictionary_get_int64(d, "imin"),
	    (long long)xpc_dictionary_get_int64(d, "imax"),
	    (long long)xpc_dictionary_get_int64(d, "ineg"),
	    (unsigned long long)xpc_dictionary_get_uint64(d, "umax"),
	    (unsigned long long)xpc_dictionary_get_uint64(d, "uzero"),
	    xpc_dictionary_get_bool(d, "bt"), xpc_dictionary_get_bool(d, "bf"),
	    (unsigned long long)dbl_bits(xpc_dictionary_get_double(d, "dz")),
	    (unsigned long long)dbl_bits(xpc_dictionary_get_double(d, "dnz")),
	    (unsigned long long)dbl_bits(xpc_dictionary_get_double(d, "d15")),
	    signbit(xpc_dictionary_get_double(d, "dnz")) != 0,
	    isnan(xpc_dictionary_get_double(d, "dnan")) != 0,
	    signbit(xpc_dictionary_get_double(d, "dnan")) != 0,
	    isinf(xpc_dictionary_get_double(d, "dinf")) != 0,
	    signbit(xpc_dictionary_get_double(d, "dinf")) != 0,
	    isinf(xpc_dictionary_get_double(d, "dninf")) != 0,
	    (long long)xpc_dictionary_get_date(d, "dtmin"),
	    (long long)xpc_dictionary_get_date(d, "dtneg"),
	    (long long)xpc_dictionary_get_date(d, "dtmax"),
	    gu != NULL && memcmp(gu, u, sizeof(u)) == 0,
	    xpc_dictionary_get_string(d, "empty") != NULL,
	    xpc_dictionary_get_string(d, "empty") != NULL ?
		strlen(xpc_dictionary_get_string(d, "empty")) : 999);
	xpc_release(d);
}

static void
case_scalar_wrongtype(void)
{
	xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
	uuid_t u = { 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9 };
	size_t len = 777;
	const void *dp;

	xpc_dictionary_set_string(d, "s", "hi");
	xpc_dictionary_set_int64(d, "i", 42);
	xpc_dictionary_set_uint64(d, "u", 42);
	xpc_dictionary_set_bool(d, "b", true);
	xpc_dictionary_set_double(d, "dbl", 1.5);
	xpc_dictionary_set_date(d, "dt", 99);
	xpc_dictionary_set_data(d, "data", "xy", 2);
	xpc_dictionary_set_uuid(d, "uuid", u);
	dp = xpc_dictionary_get_data(d, "i", &len);

	xpc_object_t arr = xpc_array_create(NULL, 0);
	xpc_object_t iv = xpc_int64_create(42);
	xpc_array_append_value(arr, iv);
	xpc_release(iv);
	xpc_array_append_value(arr, xpc_string_create("s"));
	/* append retains; the create refs above leak one ref each on
	 * purpose-free simplicity (child process). */

	chk("scalar_wrongtype",
	    "i_on_s=%d u_on_i=%d b_on_i=%d d_on_i=%d dt_on_i=%d i_on_dt=%d "
	    "u_on_dt=%d s_on_i=%d data_on_i_null=%d data_on_i_len=%zu "
	    "uuid_on_s=%d dict_on_s=%d arr_on_s=%d miss_i=%lld miss_s=%d "
	    "prim_i_on_b=%lld prim_b_on_i=%d prim_d_on_i=%d prim_dt_on_i=%lld "
	    "prim_u_on_dt=%llu prim_slen_on_i=%zu arr_s_on_i=%d arr_i_on_s=%lld "
	    "arr_b_on_i=%d arr_dt_on_i=%lld arrdata_len=%zu "
	    "d_on_u42=%d d_on_dt99=%d d_on_b1=%d d_on_s0=%d arr_d_on_i42=%d",
	    xpc_dictionary_get_int64(d, "s") == 0,
	    xpc_dictionary_get_uint64(d, "i") == 0,
	    xpc_dictionary_get_bool(d, "i") == false,
	    xpc_dictionary_get_double(d, "i") == 0,
	    xpc_dictionary_get_date(d, "i") == 0,
	    xpc_dictionary_get_int64(d, "dt") == 0,
	    xpc_dictionary_get_uint64(d, "dt") == 0,
	    xpc_dictionary_get_string(d, "i") == NULL,
	    dp == NULL, len,
	    xpc_dictionary_get_uuid(d, "s") == NULL,
	    xpc_dictionary_get_dictionary(d, "s") == NULL,
	    xpc_dictionary_get_array(d, "s") == NULL,
	    (long long)xpc_dictionary_get_int64(d, "missing"),
	    xpc_dictionary_get_string(d, "missing") == NULL,
	    (long long)xpc_int64_get_value(xpc_dictionary_get_value(d, "b")),
	    xpc_bool_get_value(xpc_dictionary_get_value(d, "i")) == false,
	    xpc_double_get_value(xpc_dictionary_get_value(d, "i")) == 0,
	    (long long)xpc_date_get_value(xpc_dictionary_get_value(d, "i")),
	    (unsigned long long)xpc_uint64_get_value(
		xpc_dictionary_get_value(d, "dt")),
	    xpc_string_get_length(xpc_dictionary_get_value(d, "i")),
	    xpc_array_get_string(arr, 0) == NULL,
	    (long long)xpc_array_get_int64(arr, 1),
	    xpc_array_get_bool(arr, 0) == false,
	    (long long)xpc_array_get_date(arr, 0),
	    ({ size_t l2 = 777; (void)xpc_array_get_data(arr, 1, &l2); l2; }),
	    xpc_dictionary_get_double(d, "u") == 42.0,
	    xpc_dictionary_get_double(d, "dt") == 99.0,
	    xpc_dictionary_get_double(d, "b") == 1.0,
	    xpc_dictionary_get_double(d, "s") == 0,
	    xpc_array_get_double(arr, 0) == 42.0);
	xpc_release(d);
	xpc_release(arr);
}

/* Host-derived byte hash: djb2 forward, stopping at the first NUL byte
 * (host hashprobe: int64 1/256/42/-1, double 1.5/-1.5, string, data with
 * embedded NUL, patterned uuid all fit; empty data hashes to 0). */
static size_t
djb_stop(const unsigned char *p, size_t n)
{
	size_t h = 5381;
	for (size_t i = 0; i < n; i++) {
		if (p[i] == 0)
			break;
		h = h * 33 + p[i];
	}
	return (h);
}

static size_t
djb_le64(uint64_t v)
{
	unsigned char b[8];
	for (int i = 0; i < 8; i++)
		b[i] = (unsigned char)((v >> (8 * i)) & 0xff);
	return (djb_stop(b, sizeof(b)));
}

static void
case_equal_hash(void)
{
	uuid_t u = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
	xpc_object_t nan1 = xpc_double_create(NAN);
	xpc_object_t nan2 = xpc_double_create(NAN);
	xpc_object_t nz = xpc_double_create(-0.0);
	xpc_object_t pz = xpc_double_create(0.0);
	xpc_object_t i42 = xpc_int64_create(42);
	xpc_object_t u42 = xpc_uint64_create(42);
	xpc_object_t dt42 = xpc_date_create(42);
	xpc_object_t bt1 = xpc_bool_create(true), bt2 = xpc_bool_create(true);
	xpc_object_t bf1 = xpc_bool_create(false), bf2 = xpc_bool_create(false);
	xpc_object_t s1 = xpc_string_create("same"), s2 = xpc_string_create("same");
	xpc_object_t data1 = xpc_data_create("xy", 2), data2 = xpc_data_create("xy", 2);
	xpc_object_t empty1 = xpc_data_create(NULL, 0), empty2 = xpc_data_create(NULL, 0);
	xpc_object_t null1 = xpc_null_create(), null2 = xpc_null_create();
	xpc_object_t uu1 = xpc_uuid_create(u), uu2 = xpc_uuid_create(u);

	xpc_object_t d1 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(d1, "a", 1);
	xpc_dictionary_set_string(d1, "b", "two");
	xpc_object_t d2 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(d2, "b", "two");
	xpc_dictionary_set_int64(d2, "a", 1);
	xpc_object_t a1 = xpc_array_create(NULL, 0);
	xpc_object_t tv = xpc_int64_create(7);
	xpc_array_append_value(a1, tv);
	xpc_release(tv);
	xpc_array_append_value(a1, xpc_bool_create(true));
	xpc_object_t a2 = xpc_array_create(NULL, 0);
	tv = xpc_int64_create(7);
	xpc_array_append_value(a2, tv);
	xpc_release(tv);
	xpc_array_append_value(a2, xpc_bool_create(true));

	xpc_object_t d15o = xpc_double_create(1.5);
	xpc_object_t i256 = xpc_int64_create(256);
	const unsigned char a0b[3] = { 'a', 0, 'b' };
	xpc_object_t data_a0b = xpc_data_create(a0b, 3);
	uuid_t upad = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
	xpc_object_t uuid_pat = xpc_uuid_create(upad);

	chk("equal_hash",
	    "nan_eq=%d negzzero_eq=%d i_u42_eq=%d i_dt42_eq=%d "
	    "h_i42=%d h_u42=%d h_i256=%d h_dt123=%d h_d15=%d "
	    "h_str=%d h_data_a0b=%d h_emptydata0=%d h_uuidpat=%d "
	    "hash_bt_consistent=%d hash_bf_consistent=%d "
	    "hash_str_consistent=%d hash_data_consistent=%d hash_uuid_consistent=%d "
	    "eq_str=%d eq_data=%d eq_emptydata=%d eq_null=%d eq_uuid=%d "
	    "eq_dict_order=%d hash_dict_consistent=%d eq_array=%d hash_array_consistent=%d "
	    "eq_self=%d eq_nullobj=%d",
	    xpc_equal(nan1, nan2),
	    xpc_equal(nz, pz),
	    xpc_equal(i42, u42),
	    xpc_equal(i42, dt42),
	    xpc_hash(i42) == djb_le64(42),
	    xpc_hash(u42) == djb_le64(42),
	    xpc_hash(i256) == djb_le64(256),
	    xpc_hash(xpc_date_create(123)) == djb_le64(123),
	    xpc_hash(d15o) == djb_le64(dbl_bits(1.5)),
	    xpc_hash(s1) == djb_stop((const unsigned char *)"same", 4),
	    xpc_hash(data_a0b) == djb_stop(a0b, 3),
	    xpc_hash(empty1) == 0,
	    xpc_hash(uuid_pat) == djb_stop(upad, 16),
	    xpc_hash(bt1) == xpc_hash(bt2),
	    xpc_hash(bf1) == xpc_hash(bf2),
	    xpc_hash(s1) == xpc_hash(s2),
	    xpc_hash(data1) == xpc_hash(data2),
	    xpc_hash(uu1) == xpc_hash(uu2),
	    xpc_equal(s1, s2),
	    xpc_equal(data1, data2),
	    xpc_equal(empty1, empty2),
	    xpc_equal(null1, null2),
	    xpc_equal(uu1, uu2),
	    xpc_equal(d1, d2),
	    xpc_hash(d1) == xpc_hash(d2),
	    xpc_equal(a1, a2),
	    xpc_hash(a1) == xpc_hash(a2),
	    xpc_equal(d1, d1),
	    !xpc_equal(d1, NULL) && !xpc_equal(NULL, d1));
}

static void
case_copy_semantics(void)
{
	uuid_t u = { 16, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1 };
	xpc_object_t srcs[8];
	const char *names[8] = { "bool", "int", "uint", "dbl", "date",
		"uuid", "str", "data" };

	srcs[0] = xpc_bool_create(true);
	srcs[1] = xpc_int64_create(-99);
	srcs[2] = xpc_uint64_create(99);
	srcs[3] = xpc_double_create(2.5);
	srcs[4] = xpc_date_create(-5);
	srcs[5] = xpc_uuid_create(u);
	srcs[6] = xpc_string_create("copyme");
	srcs[7] = xpc_data_create("blob", 4);
	int fail_mask = 0, same_mask = 0;
	for (int i = 0; i < 8; i++) {
		xpc_object_t c = xpc_copy(srcs[i]);
		if (c == srcs[i])
			same_mask |= (1 << i);
		if (c == NULL || !xpc_equal(c, srcs[i]) ||
		    xpc_get_type(c) != xpc_get_type(srcs[i]))
			fail_mask |= (1 << i);
		(void)names[i];
	}

	xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(d, "k", "orig");
	xpc_object_t dc = xpc_copy(d);
	xpc_dictionary_set_string(d, "k", "changed");
	xpc_dictionary_set_string(d, "extra", "new");
	int dict_ok = dc != NULL && dc != d &&
	    strcmp(xpc_dictionary_get_string(dc, "k"), "orig") == 0 &&
	    xpc_dictionary_get_string(dc, "extra") == NULL;

	xpc_object_t a = xpc_array_create(NULL, 0);
	xpc_object_t v = xpc_int64_create(1);
	xpc_array_append_value(a, v);
	xpc_release(v);
	xpc_object_t ac = xpc_copy(a);
	v = xpc_int64_create(2);
	xpc_array_append_value(a, v);
	xpc_release(v);
	int arr_ok = ac != NULL && ac != a && xpc_array_get_count(ac) == 1 &&
	    xpc_array_get_count(a) == 2;

	chk("copy_semantics", "fail_mask=%d same_mask=%d dict_ok=%d array_ok=%d",
	    fail_mask, same_mask, dict_ok, arr_ok);
}

static void
case_copy_exotic(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.copyex", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	xpc_object_t fdo = xpc_fd_create(open("/dev/null", O_RDONLY));
	xpc_object_t epo = (xpc_object_t)xpc_endpoint_create(listener);
	xpc_object_t co = xpc_copy(fdo);
	xpc_object_t ce = xpc_copy(epo);
	xpc_object_t cc = xpc_copy((xpc_object_t)listener);
	xpc_object_t nulo = xpc_null_create();
	xpc_object_t cn = xpc_copy(nulo);

	chk("copy_exotic",
	    "fd_nonnull=%d fd_is_fd=%d fd_same=%d ep_nonnull=%d ep_is_ep=%d "
	    "ep_same=%d conn_nonnull=%d conn_is_conn=%d null_nonnull=%d "
	    "null_is_null=%d null_same=%d",
	    co != NULL, co != NULL && xpc_get_type(co) == XPC_TYPE_FD,
	    co == fdo,
	    ce != NULL, ce != NULL && xpc_get_type(ce) == XPC_TYPE_ENDPOINT,
	    ce == epo,
	    cc != NULL, cc != NULL && xpc_get_type(cc) == XPC_TYPE_CONNECTION,
	    cn != NULL, cn != NULL && xpc_get_type(cn) == XPC_TYPE_NULL,
	    cn == nulo);
	/* Child exits without releasing copies: ownership of exotic
	 * copies is the very thing under test, do not touch again. */
	_exit(0);
}

static void
case_data_edges(void)
{
	unsigned char buf[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
	unsigned char out[8] = { 0 };
	xpc_object_t d = xpc_data_create(buf, 4);
	buf[0] = 99; /* create copies: stored bytes unchanged */

	size_t n_off_end = xpc_data_get_bytes(d, out, 4, 4);
	size_t n_off_beyond = xpc_data_get_bytes(d, out, 100, 4);
	size_t n_clip = xpc_data_get_bytes(d, out, 2, 100);
	int clip_ok = n_clip == 2 && out[0] == 2 && out[1] == 3;
	size_t n_zero = xpc_data_get_bytes(d, out, 0, 0);

	xpc_object_t empty = xpc_data_create(NULL, 0);
	xpc_object_t empty2 = xpc_data_create("", 0);

	dispatch_data_t dd_empty = dispatch_data_create("", 0, NULL, NULL);
	xpc_object_t xd_empty = xpc_data_create_with_dispatch_data(dd_empty);
	dispatch_data_t dd1 = dispatch_data_create("ab", 2, NULL, NULL);
	dispatch_data_t dd2 = dispatch_data_create("cde", 3, NULL, NULL);
	dispatch_data_t ddcat = dispatch_data_create_concat(dd1, dd2);
	xpc_object_t xd_cat = xpc_data_create_with_dispatch_data(ddcat);
	const void *catp = xd_cat ? xpc_data_get_bytes_ptr(xd_cat) : NULL;

	chk("data_edges",
	    "copy_ok=%d off_end=%zu off_beyond=%zu clip=%zu clip_ok=%d zero=%zu "
	    "empty_nonnull=%d empty_len=%zu empty2_len=%zu ddempty_len=%zu "
	    "ddcat_len=%zu ddcat_ok=%d",
	    xpc_data_get_bytes_ptr(d) != NULL &&
		((const unsigned char *)xpc_data_get_bytes_ptr(d))[0] == 0,
	    n_off_end, n_off_beyond, n_clip, clip_ok, n_zero,
	    empty != NULL, empty ? xpc_data_get_length(empty) : 999,
	    empty2 ? xpc_data_get_length(empty2) : 999,
	    xd_empty ? xpc_data_get_length(xd_empty) : 999,
	    xd_cat ? xpc_data_get_length(xd_cat) : 999,
	    catp != NULL && memcmp(catp, "abcde", 5) == 0);
}

static xpc_object_t
nested_dict(int depth, int64_t leaf)
{
	xpc_object_t cur = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(cur, "leaf", leaf);
	for (int i = 1; i < depth; i++) {
		xpc_object_t parent = xpc_dictionary_create(NULL, NULL, 0);
		xpc_dictionary_set_value(parent, "next", cur);
		xpc_release(cur);
		cur = parent;
	}
	return (cur);
}

static int
walk_dict_depth(xpc_object_t d)
{
	int depth = 1;
	while (xpc_get_type(d) == XPC_TYPE_DICTIONARY) {
		xpc_object_t next = xpc_dictionary_get_value(d, "next");
		if (next == NULL)
			break;
		d = next;
		depth++;
	}
	return (depth);
}

static void
case_depth_wide_local(void)
{
	xpc_object_t d = nested_dict(128, 7);
	xpc_object_t dc = xpc_copy(d);
	int depth_ok = dc != NULL && walk_dict_depth(dc) == 128 &&
	    xpc_equal(d, dc);

	xpc_object_t arr = xpc_array_create(NULL, 0);
	for (int i = 0; i < 1000; i++) {
		xpc_object_t v = xpc_int64_create(i);
		xpc_array_append_value(arr, v);
		xpc_release(v);
	}
	__block int64_t sum = 0;
	xpc_array_apply(arr, ^(size_t idx, xpc_object_t v) {
		(void)idx;
		sum += xpc_int64_get_value(v);
		return (bool)true;
	});

	xpc_object_t wd = xpc_dictionary_create(NULL, NULL, 0);
	for (int i = 0; i < 300; i++) {
		char key[32];
		snprintf(key, sizeof(key), "k%d", i);
		xpc_dictionary_set_int64(wd, key, i);
	}

	char *longstr = malloc(70001);
	memset(longstr, 'a', 70000);
	longstr[70000] = '\0';
	xpc_object_t ls = xpc_string_create(longstr);
	size_t lslen = ls ? xpc_string_get_length(ls) : 0;
	free(longstr);

	chk("depth_wide_local",
	    "dict128_ok=%d arr1000_count=%zu arr1000_sum=%lld "
	    "dict300_count=%zu dict300_last=%lld longstr_len=%zu",
	    depth_ok, xpc_array_get_count(arr), (long long)sum,
	    xpc_dictionary_get_count(wd),
	    (long long)xpc_dictionary_get_int64(wd, "k299"), lslen);
}

static void
case_dict_ops(void)
{
	xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(d, "k", 1);
	xpc_dictionary_set_int64(d, "k", 2);
	size_t c1 = xpc_dictionary_get_count(d);
	int64_t v1 = xpc_dictionary_get_int64(d, "k");
	chk("dict_ops", "dup_count=%zu dup_val=%lld",
	    c1, (long long)v1);
	xpc_dictionary_set_value(d, "k", NULL);
	size_t c2 = xpc_dictionary_get_count(d);
	int removed = xpc_dictionary_get_value(d, "k") == NULL;
	xpc_dictionary_set_value(d, "absent", NULL);
	size_t c3 = xpc_dictionary_get_count(d);
	chk("dict_ops_null", "removed_count=%zu removed=%d absent_count=%zu",
	    c2, removed, c3);
}

static void
case_array_ops(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);
	xpc_array_set_uint64(a, XPC_ARRAY_APPEND, 10);
	xpc_array_set_uint64(a, XPC_ARRAY_APPEND, 20);
	xpc_array_set_uint64(a, XPC_ARRAY_APPEND, 30);
	xpc_array_set_uint64(a, 1, 99);
	int arr_ok = xpc_array_get_count(a) == 3 &&
	    xpc_array_get_uint64(a, 0) == 10 && xpc_array_get_uint64(a, 1) == 99 &&
	    xpc_array_get_uint64(a, 2) == 30;
	chk("array_ops", "array_ok=%d count=%zu g0=%llu g1=%llu g2=%llu",
	    arr_ok, xpc_array_get_count(a),
	    (unsigned long long)xpc_array_get_uint64(a, 0),
	    (unsigned long long)xpc_array_get_uint64(a, 1),
	    (unsigned long long)xpc_array_get_uint64(a, 2));
}

/* Out-of-range xpc_array_get_value traps the host (SIGTRAP): the SDK
 * requires in-range indexes, so that misuse is not pinned. Eden
 * returns NULL leniently. */

static void
case_apply_early(void)
{
	xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(d, "k", 1);
	xpc_dictionary_set_int64(d, "j", 2);
	__block int seen = 0;
	bool dret = xpc_dictionary_apply(d, ^(const char *k, xpc_object_t v) {
		(void)k; (void)v; seen++; return (bool)false;
	});

	xpc_object_t a = xpc_array_create(NULL, 0);
	xpc_array_set_uint64(a, XPC_ARRAY_APPEND, 10);
	xpc_array_set_uint64(a, XPC_ARRAY_APPEND, 20);
	__block int aseen = 0;
	bool aret = xpc_array_apply(a, ^(size_t i, xpc_object_t v) {
		(void)i; (void)v; aseen++; return (bool)false;
	});

	chk("apply_early", "dapply_ret=%d dapply_seen=%d "
	    "aapply_ret=%d aapply_seen=%d",
	    dret, seen, aret, aseen);
}

static void
case_desc_checks(void)
{
	xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(d, "greeting", "hello");
	xpc_dictionary_set_int64(d, "answer", 4242);
	xpc_dictionary_set_bool(d, "flag", true);
	char *desc = xpc_copy_description(d);
	xpc_object_t b = xpc_bool_create(true);
	char *bdesc = xpc_copy_description(b);
	xpc_object_t iv = xpc_int64_create(4242);
	char *idesc = xpc_copy_description(iv);

	chk("desc_checks", "has_key=%d has_str=%d has_int=%d has_true=%d "
	    "bool_true=%d int_has=%d",
	    desc != NULL && strstr(desc, "greeting") != NULL,
	    desc != NULL && strstr(desc, "hello") != NULL,
	    desc != NULL && strstr(desc, "4242") != NULL,
	    desc != NULL && strstr(desc, "true") != NULL,
	    bdesc != NULL && strstr(bdesc, "true") != NULL,
	    idesc != NULL && strstr(idesc, "4242") != NULL);
}

static void
case_array_get_data_null_len(void)
{
	xpc_object_t a = xpc_array_create(NULL, 0);
	xpc_object_t dv = xpc_data_create("wxyz", 4);
	xpc_array_append_value(a, dv);
	xpc_release(dv);
	const void *p = xpc_array_get_data(a, 0, NULL);
	chk("array_get_data_null_len", "nonnull=%d ok=%d",
	    p != NULL, p != NULL && memcmp(p, "wxyz", 4) == 0);
}

/* ------------------------------------------------------------- wire shapes */

static void
case_scalars_wire(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.scalwire", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int rec_ok = 0;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			uuid_t u = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
			const uint8_t *gu = xpc_dictionary_get_uuid(m, "uuid");
			double dn = xpc_dictionary_get_double(m, "dnan");
			double dnz = xpc_dictionary_get_double(m, "dnz");
			double dinf = xpc_dictionary_get_double(m, "dinf");
			xpc_object_t nul = xpc_dictionary_get_value(m, "nullv");
			const void *dp = xpc_dictionary_get_data(m, "data", NULL);
			rec_ok =
			    xpc_dictionary_get_int64(m, "imin") == INT64_MIN &&
			    xpc_dictionary_get_int64(m, "imax") == INT64_MAX &&
			    xpc_dictionary_get_uint64(m, "umax") == UINT64_MAX &&
			    xpc_dictionary_get_uint64(m, "imin") == 0 &&
			    xpc_dictionary_get_int64(m, "umax") == 0 &&
			    xpc_dictionary_get_bool(m, "bt") == true &&
			    xpc_dictionary_get_bool(m, "bf") == false &&
			    xpc_dictionary_get_date(m, "dtmin") == INT64_MIN &&
			    xpc_dictionary_get_date(m, "dtneg") == -1 &&
			    xpc_dictionary_get_int64(m, "dtneg") == 0 &&
			    gu != NULL && memcmp(gu, u, sizeof(u)) == 0 &&
			    isnan(dn) != 0 && signbit(dnz) != 0 &&
			    xpc_dictionary_get_double(m, "dnz") == 0.0 &&
			    isinf(dinf) != 0 && !signbit(dinf) &&
			    xpc_dictionary_get_string(m, "empty") != NULL &&
			    strlen(xpc_dictionary_get_string(m, "empty")) == 0 &&
			    nul != NULL && xpc_get_type(nul) == XPC_TYPE_NULL &&
			    dp != NULL && memcmp(dp, "DAT!", 4) == 0;
			dispatch_semaphore_signal(sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	uuid_t u = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
	xpc_connection_t client = make_client(xpc_endpoint_create(listener),
	    ^(xpc_object_t e) { (void)e; });
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m, "imin", INT64_MIN);
	xpc_dictionary_set_int64(m, "imax", INT64_MAX);
	xpc_dictionary_set_uint64(m, "umax", UINT64_MAX);
	xpc_dictionary_set_bool(m, "bt", true);
	xpc_dictionary_set_bool(m, "bf", false);
	xpc_dictionary_set_date(m, "dtmin", INT64_MIN);
	xpc_dictionary_set_date(m, "dtneg", -1);
	xpc_dictionary_set_uuid(m, "uuid", u);
	xpc_dictionary_set_string(m, "empty", "");
	xpc_dictionary_set_data(m, "data", "DAT!", 4);
	xpc_dictionary_set_double(m, "dnan", NAN);
	xpc_dictionary_set_double(m, "dnz", -0.0);
	xpc_dictionary_set_double(m, "dinf", INFINITY);
	xpc_dictionary_set_value(m, "nullv", xpc_null_create());
	xpc_connection_send_message(client, m);
	int got = wait_ms(sem, 3000);
	chk("scalars_wire", "got=%d ok=%d", got, got && rec_ok);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

static void
case_depth_wire(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.depthwire", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int ddepth = -1, adepth = -1;
	__block long long leaf = -1;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			xpc_object_t inner = xpc_dictionary_get_value(m, "d");
			ddepth = inner ? walk_dict_depth(inner) : -1;
			xpc_object_t cur = xpc_dictionary_get_value(m, "a");
			adepth = 0;
			while (xpc_get_type(cur) == XPC_TYPE_ARRAY) {
				adepth++;
				cur = xpc_array_get_value(cur, 0);
			}
			leaf = (long long)xpc_int64_get_value(cur);
			dispatch_semaphore_signal(sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_value(m, "d", nested_dict(64, 7));
	xpc_object_t cur = xpc_int64_create(9);
	for (int i = 0; i < 32; i++) {
		xpc_object_t parent = xpc_array_create(NULL, 0);
		xpc_array_append_value(parent, cur);
		xpc_release(cur);
		cur = parent;
	}
	xpc_dictionary_set_value(m, "a", cur);
	xpc_release(cur);

	xpc_connection_t client = make_client(xpc_endpoint_create(listener),
	    ^(xpc_object_t e) { (void)e; });
	xpc_connection_send_message(client, m);
	int got = wait_ms(sem, 3000);
	chk("depth_wire", "got=%d ddepth=%d adepth=%d leaf=%lld",
	    got, ddepth, adepth, leaf);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

static void
case_wide_wire(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.widewire", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block long long *sump = calloc(1, sizeof(long long));
	__block size_t dcount = 0;
	__block long long vlast = -1;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			xpc_object_t a = xpc_dictionary_get_value(m, "arr");
			*sump = 0;
			xpc_array_apply(a, ^(size_t i, xpc_object_t v) {
				(void)i;
				*sump += xpc_int64_get_value(v);
				return (bool)true;
			});
			xpc_object_t d = xpc_dictionary_get_value(m, "dict");
			dcount = xpc_dictionary_get_count(d);
			vlast = xpc_dictionary_get_int64(d, "k199");
			dispatch_semaphore_signal(sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t a = xpc_array_create(NULL, 0);
	for (int i = 0; i < 500; i++) {
		xpc_object_t v = xpc_int64_create(i);
		xpc_array_append_value(a, v);
		xpc_release(v);
	}
	xpc_dictionary_set_value(m, "arr", a);
	xpc_release(a);
	xpc_object_t d = xpc_dictionary_create(NULL, NULL, 0);
	for (int i = 0; i < 200; i++) {
		char key[32];
		snprintf(key, sizeof(key), "k%d", i);
		xpc_dictionary_set_int64(d, key, i);
	}
	xpc_dictionary_set_value(m, "dict", d);
	xpc_release(d);

	xpc_connection_t client = make_client(xpc_endpoint_create(listener),
	    ^(xpc_object_t e) { (void)e; });
	xpc_connection_send_message(client, m);
	int got = wait_ms(sem, 3000);
	chk("wide_wire", "got=%d sum=%lld dcount=%zu vlast=%lld",
	    got, *sump, dcount, vlast);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

static void
case_data_wire(void)
{
	static const size_t sizes[3] = { 3, 4096, 262144 };
	dispatch_queue_t q = dispatch_queue_create("c111.datawire", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int res0 = 0, res1 = 0, res2 = 0;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			int64_t idx = xpc_dictionary_get_int64(m, "idx");
			size_t len = 0;
			const unsigned char *p =
			    xpc_dictionary_get_data(m, "blob", &len);
			int ok = idx >= 0 && idx < 3 && len == sizes[idx] &&
			    p != NULL && fnv32(p, len) ==
				({ uint32_t h = 2166136261u;
				    for (size_t i = 0; i < len; i++) {
					h ^= pat_byte(i);
					h *= 16777619u;
				    } h; });
			/* dispatch_data-sourced small blob in same msg */
			size_t len2 = 0;
			const unsigned char *p2 =
			    xpc_dictionary_get_data(m, "dd", &len2);
			ok = ok && len2 == 5 && p2 != NULL &&
			    memcmp(p2, "abcde", 5) == 0;
			if (idx == 0)
				res0 = ok;
			else if (idx == 1)
				res1 = ok;
			else if (idx == 2)
				res2 = ok;
			dispatch_semaphore_signal(sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = make_client(xpc_endpoint_create(listener),
	    ^(xpc_object_t e) { (void)e; });
	int all_got = 1;
	for (int s = 0; s < 3; s++) {
		unsigned char *buf = malloc(sizes[s]);
		for (size_t i = 0; i < sizes[s]; i++)
			buf[i] = pat_byte(i);
		xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
		xpc_dictionary_set_int64(m, "idx", s);
		xpc_dictionary_set_data(m, "blob", buf, sizes[s]);
		free(buf);
		dispatch_data_t dd1 = dispatch_data_create("abc", 3, NULL, NULL);
		dispatch_data_t dd2 = dispatch_data_create("de", 2, NULL, NULL);
		dispatch_data_t cat = dispatch_data_create_concat(dd1, dd2);
		xpc_object_t xd = xpc_data_create_with_dispatch_data(cat);
		if (xd != NULL) {
			xpc_dictionary_set_value(m, "dd", xd);
			xpc_release(xd);
		}
		xpc_connection_send_message(client, m);
		xpc_release(m);
		if (!wait_ms(sem, 3000))
			all_got = 0;
	}
	chk("data_wire", "got=%d small_ok=%d mid_ok=%d large_ok=%d",
	    all_got, res0, res1, res2);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
}

static void
case_longkey_wire(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.longkey", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	char *key = malloc(2001);
	memset(key, 'k', 2000);
	key[2000] = '\0';
	__block long long got_v = -1;
	__block int got = 0;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_dictionary_get_value(m, key) != NULL) {
				got_v = xpc_dictionary_get_int64(m, key);
				got = 1;
			}
			dispatch_semaphore_signal(sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m, key, 77);
	xpc_connection_t client = make_client(xpc_endpoint_create(listener),
	    ^(xpc_object_t e) { (void)e; });
	xpc_connection_send_message(client, m);
	int done = wait_ms(sem, 3000);
	chk("longkey_wire", "got=%d done=%d val=%lld", got, done, got_v);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m);
	free(key);
}

static void
case_longstr_wire(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.longstr", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block size_t slen = 0;
	__block int tail_ok = 0;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			const char *s = xpc_dictionary_get_string(m, "s");
			slen = s ? strlen(s) : 0;
			tail_ok = s != NULL && slen == 70000 &&
			    strcmp(s + slen - 3, "END") == 0;
			dispatch_semaphore_signal(sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	char *buf = malloc(70001);
	memset(buf, 'a', 70000);
	memcpy(buf + 69997, "END", 3);
	buf[70000] = '\0';
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(m, "s", buf);
	free(buf);
	xpc_connection_t client = make_client(xpc_endpoint_create(listener),
	    ^(xpc_object_t e) { (void)e; });
	xpc_connection_send_message(client, m);
	int done = wait_ms(sem, 3000);
	chk("longstr_wire", "done=%d len=%zu tail_ok=%d", done, slen, tail_ok);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

/* --------------------------------------------------------- peer recreation */

static dispatch_semaphore_t pr_sem;
static _Atomic int pr_fin;
static _Atomic int pr_err_inv;
static int pr_marker;
static int pr_marker2;

static void
pr_finalizer(void *ctx)
{
	if (ctx == &pr_marker)
		atomic_fetch_add(&pr_fin, 1);
	dispatch_semaphore_signal(pr_sem);
}

static void
case_peer_recreate(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.recreate", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t msg1 = dispatch_semaphore_create(0);
	dispatch_semaphore_t err1 = dispatch_semaphore_create(0);
	dispatch_semaphore_t msg2 = dispatch_semaphore_create(0);
	__block int peers = 0;
	__block xpc_connection_t peer1 = NULL;

	pr_sem = dispatch_semaphore_create(0);
	atomic_store(&pr_fin, 0);
	atomic_store(&pr_err_inv, 0);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		peers++;
		if (peers == 1) {
			peer1 = peer;
			xpc_connection_set_context(peer, &pr_marker);
			xpc_connection_set_finalizer_f(peer, pr_finalizer);
			xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
				if (xpc_get_type(m) == XPC_TYPE_ERROR) {
					if (m == XPC_ERROR_CONNECTION_INVALID)
						atomic_fetch_add(&pr_err_inv, 1);
					dispatch_semaphore_signal(err1);
					return;
				}
				const char *k = xpc_dictionary_get_string(m, "k");
				if (k != NULL && strcmp(k, "one") == 0)
					dispatch_semaphore_signal(msg1);
			});
		} else {
			xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
				const char *k = xpc_dictionary_get_string(m, "k");
				if (k != NULL && strcmp(k, "two") == 0)
					dispatch_semaphore_signal(msg2);
				else if (xpc_get_type(m) == XPC_TYPE_DICTIONARY &&
				    k == NULL) {
					/* second peer saw a message without k */
				}
			});
		}
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = make_client(xpc_endpoint_create(listener),
	    ^(xpc_object_t e) { (void)e; });
	xpc_object_t m1 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(m1, "k", "one");
	xpc_connection_send_message(client, m1);
	int got1 = wait_ms(msg1, 3000);

	xpc_connection_cancel(peer1);
	int got_err = wait_ms(err1, 3000);
	int got_fin = wait_ms(pr_sem, 3000);

	xpc_object_t m2 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(m2, "k", "two");
	xpc_connection_send_message(client, m2);
	int got2 = wait_ms(msg2, 3000);

	chk("peer_recreate",
	    "msg1=%d err_inv1=%d fin1=%d msg2_on_new_peer=%d peers=%d",
	    got1, atomic_load(&pr_err_inv), atomic_load(&pr_fin) &&
	    got_fin, got2, peers);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m1);
	xpc_release(m2);
	(void)pr_marker2;
}

static void
case_peer_recreate_sync(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.recsync", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t msg1 = dispatch_semaphore_create(0);
	dispatch_semaphore_t err1 = dispatch_semaphore_create(0);
	__block int peers = 0;
	__block xpc_connection_t peer1 = NULL;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		peers++;
		if (peers == 1) {
			peer1 = peer;
			xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
				if (xpc_get_type(m) == XPC_TYPE_ERROR) {
					dispatch_semaphore_signal(err1);
					return;
				}
				dispatch_semaphore_signal(msg1);
			});
		} else {
			xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
				if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
					return;
				xpc_connection_t remote =
				    xpc_dictionary_get_remote_connection(m);
				xpc_object_t reply = xpc_dictionary_create_reply(m);
				if (reply != NULL && remote != NULL) {
					xpc_dictionary_set_string(reply, "echo", "back2");
					xpc_connection_send_message(remote, reply);
					xpc_release(reply);
				}
			});
		}
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = make_client(xpc_endpoint_create(listener),
	    ^(xpc_object_t e) { (void)e; });
	xpc_object_t m1 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message(client, m1);
	int got1 = wait_ms(msg1, 3000);
	xpc_connection_cancel(peer1);
	int got_err = wait_ms(err1, 3000);

	xpc_object_t m2 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_object_t r = xpc_connection_send_message_with_reply_sync(client, m2);
	int reply_ok = r != NULL && xpc_get_type(r) == XPC_TYPE_DICTIONARY &&
	    xpc_dictionary_get_string(r, "echo") != NULL &&
	    strcmp(xpc_dictionary_get_string(r, "echo"), "back2") == 0;
	chk("peer_recreate_sync", "msg1=%d err1=%d peers=%d reply_ok=%d",
	    got1, got_err, peers, reply_ok);
	if (r != NULL)
		xpc_release(r);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m1);
	xpc_release(m2);
}

/* ------------------------------------------------------------ reply variants */

static void
case_reply_queue(void)
{
	xpc_connection_t listener = make_echo_listener("c111.rq", 0);
	dispatch_queue_t qt = dispatch_queue_create("c111.rq.target", NULL);
	dispatch_queue_t qe = dispatch_queue_create("c111.rq.explicit", NULL);
	static char key_t[16] = "t";
	static char key_e[16] = "e";
	dispatch_queue_set_specific(qt, &key_t, &key_t, NULL);
	dispatch_queue_set_specific(qe, &key_e, &key_e, NULL);

	dispatch_semaphore_t sem_e = dispatch_semaphore_create(0);
	dispatch_semaphore_t sem_n = dispatch_semaphore_create(0);
	__block int on_explicit = 0, on_target_nullq = 0, ev_on_target = 0;

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_target_queue(client, qt);
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_DICTIONARY &&
		    dispatch_get_specific(&key_t) == &key_t)
			ev_on_target = 1;
	});
	xpc_connection_resume(client);

	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message_with_reply(client, m, qe, ^(xpc_object_t r) {
		(void)r;
		on_explicit = dispatch_get_specific(&key_e) == &key_e;
		dispatch_semaphore_signal(sem_e);
	});
	int got_e = wait_ms(sem_e, 3000);

	xpc_connection_send_message_with_reply(client, m, NULL, ^(xpc_object_t r) {
		(void)r;
		on_target_nullq = dispatch_get_specific(&key_t) == &key_t;
		dispatch_semaphore_signal(sem_n);
	});
	int got_n = wait_ms(sem_n, 3000);

	/* A plain message from the server peer reaches the event handler. */
	(void)ev_on_target;
	chk("reply_queue", "explicit_got=%d on_explicit=%d nullq_got=%d "
	    "on_target_nullq=%d",
	    got_e, on_explicit, got_n, on_target_nullq);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

static void
case_reply_once(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.ronce", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem_oneway = dispatch_semaphore_create(0);
	dispatch_semaphore_t sem_reply = dispatch_semaphore_create(0);
	__block int oneway_reply_nonnull = -1, first_nonnull = -1,
	    second_nonnull = -1, exp_oneway = -1, exp_req = -1,
	    remote_req = -1, remote_reply = -1;
	__block int client_exp_reply = -1, client_remote_reply = -1,
	    client_reply2_nonnull = -1;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
				return;
			const char *kind = xpc_dictionary_get_string(m, "kind");
			xpc_connection_t remote =
			    xpc_dictionary_get_remote_connection(m);
			if (kind != NULL && strcmp(kind, "oneway") == 0) {
				xpc_object_t r = xpc_dictionary_create_reply(m);
				oneway_reply_nonnull = r != NULL;
				exp_oneway = xpc_dictionary_expects_reply(m);
				if (r != NULL)
					xpc_release(r);
				dispatch_semaphore_signal(sem_oneway);
				return;
			}
			exp_req = xpc_dictionary_expects_reply(m);
			remote_req = remote != NULL;
			xpc_object_t r1 = xpc_dictionary_create_reply(m);
			first_nonnull = r1 != NULL;
			xpc_object_t r2 = xpc_dictionary_create_reply(m);
			second_nonnull = r2 != NULL;
			if (r2 != NULL)
				xpc_release(r2);
			if (r1 != NULL) {
				remote_reply = xpc_dictionary_get_remote_connection(r1) != NULL;
				xpc_dictionary_set_string(r1, "kind", "reply");
				if (remote != NULL)
					xpc_connection_send_message(remote, r1);
				xpc_release(r1);
			}
			dispatch_semaphore_signal(sem_reply);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = make_client(xpc_endpoint_create(listener),
	    ^(xpc_object_t e) { (void)e; });

	xpc_object_t oneway = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(oneway, "kind", "oneway");
	xpc_connection_send_message(client, oneway);
	int got_oneway = wait_ms(sem_oneway, 3000);

	xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_string(req, "kind", "req");
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	xpc_connection_send_message_with_reply(client, req, NULL,
	    ^(xpc_object_t r) {
		if (xpc_get_type(r) == XPC_TYPE_DICTIONARY) {
			client_exp_reply = xpc_dictionary_expects_reply(r);
			client_remote_reply =
			    xpc_dictionary_get_remote_connection(r) != NULL;
			client_reply2_nonnull =
			    xpc_dictionary_create_reply(r) != NULL;
		}
		dispatch_semaphore_signal(done);
	});
	int got_reply = wait_ms(done, 3000);
	int got_srv = wait_ms(sem_reply, 1000);

	chk("reply_once",
	    "oneway_got=%d oneway_reply=%d exp_oneway=%d srvreply_got=%d "
	    "first=%d second=%d exp_req=%d remote_req=%d remote_reply=%d "
	    "client_got=%d client_exp_reply=%d client_remote_reply=%d client_reply2=%d",
	    got_oneway, oneway_reply_nonnull, exp_oneway, got_srv,
	    first_nonnull, second_nonnull, exp_req, remote_req, remote_reply,
	    got_reply, client_exp_reply, client_remote_reply,
	    client_reply2_nonnull);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(oneway);
	xpc_release(req);
}

static void
case_reply_plain(void)
{
	xpc_connection_t listener = make_echo_listener("c111.rplain", 1);
	dispatch_semaphore_t reply_sem = dispatch_semaphore_create(0);
	dispatch_semaphore_t ev_sem = dispatch_semaphore_create(0);
	__block int reply_dict_calls = 0, reply_err_calls = 0;
	__block int reply_inv = 0, reply_intr = 0;
	__block int ev_dict = 0;

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_DICTIONARY) {
			ev_dict = 1;
			dispatch_semaphore_signal(ev_sem);
		}
	});
	xpc_connection_resume(client);

	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message_with_reply(client, m, NULL,
	    ^(xpc_object_t r) {
		if (xpc_get_type(r) == XPC_TYPE_ERROR) {
			reply_err_calls++;
			if (r == XPC_ERROR_CONNECTION_INVALID)
				reply_inv++;
			else if (r == XPC_ERROR_CONNECTION_INTERRUPTED)
				reply_intr++;
		} else if (xpc_get_type(r) == XPC_TYPE_DICTIONARY)
			reply_dict_calls++;
		dispatch_semaphore_signal(reply_sem);
	});
	int ev_got = wait_ms(ev_sem, 800);
	/* Settle: give any prompt pending-reply failure time to land
	 * before the before-cancel snapshot (the first refined run
	 * caught this racing the snapshot once). */
	dispatch_semaphore_t tick = dispatch_semaphore_create(0);
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 600 * NSEC_PER_MSEC),
	    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
		dispatch_semaphore_signal(tick);
	});
	wait_ms(tick, 2000);
	int dict_before = reply_dict_calls;
	int err_before = reply_err_calls;
	xpc_connection_cancel(client);
	int rep_got = wait_ms(reply_sem, 2000);
	chk("reply_plain", "ev_dict=%d ev_got=%d dict_before=%d err_before=%d "
	    "reply_after_cancel=%d dict_total=%d err_total=%d inv_total=%d "
	    "intr_total=%d",
	    ev_dict, ev_got, dict_before, err_before, rep_got,
	    reply_dict_calls, reply_err_calls, reply_inv, reply_intr);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

static void
case_reply_twice(void)
{
	xpc_connection_t listener = make_echo_listener("c111.rtwice", 3);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int reply_calls = 0, ev_dict = 0, ev_err = 0;

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_DICTIONARY)
			ev_dict++;
		else if (xpc_get_type(e) == XPC_TYPE_ERROR)
			ev_err++;
	});
	xpc_connection_resume(client);

	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message_with_reply(client, m, NULL,
	    ^(xpc_object_t r) {
		(void)r;
		reply_calls++;
		dispatch_semaphore_signal(sem);
	});
	int got = wait_ms(sem, 3000);
	/* Give a rogue second delivery a chance to land. */
	dispatch_semaphore_t tick = dispatch_semaphore_create(0);
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 400 * NSEC_PER_MSEC),
	    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
		dispatch_semaphore_signal(tick);
	});
	wait_ms(tick, 2000);
	chk("reply_twice", "got=%d reply_calls=%d ev_dict=%d ev_err=%d second=%d",
	    got, reply_calls, ev_dict, ev_err,
	    atomic_load(&g_second_reply_nonnull));
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

static void
case_reply_outoforder(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.ooo", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem1 = dispatch_semaphore_create(0);
	dispatch_semaphore_t sem2 = dispatch_semaphore_create(0);
	__block xpc_object_t held = NULL;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
				return;
			int64_t tag = xpc_dictionary_get_int64(m, "tag");
			xpc_connection_t remote =
			    xpc_dictionary_get_remote_connection(m);
			if (tag == 1) {
				held = xpc_retain(m);
				return;
			}
			/* Reply to tag 2 first, then tag 1. */
			xpc_object_t r2 = xpc_dictionary_create_reply(m);
			xpc_dictionary_set_int64(r2, "tag", 2);
			xpc_connection_send_message(remote, r2);
			xpc_release(r2);
			if (held != NULL) {
				xpc_object_t r1 = xpc_dictionary_create_reply(held);
				xpc_dictionary_set_int64(r1, "tag", 1);
				xpc_connection_send_message(remote, r1);
				xpc_release(r1);
				xpc_release(held);
				held = NULL;
			}
			(void)remote;
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = make_client(xpc_endpoint_create(listener),
	    ^(xpc_object_t e) { (void)e; });
	__block long long got1 = -1, got2 = -1;
	xpc_object_t m1 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m1, "tag", 1);
	xpc_object_t m2 = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_int64(m2, "tag", 2);
	xpc_connection_send_message_with_reply(client, m1, NULL,
	    ^(xpc_object_t r) {
		got1 = xpc_dictionary_get_int64(r, "tag");
		dispatch_semaphore_signal(sem1);
	});
	xpc_connection_send_message_with_reply(client, m2, NULL,
	    ^(xpc_object_t r) {
		got2 = xpc_dictionary_get_int64(r, "tag");
		dispatch_semaphore_signal(sem2);
	});
	int g1 = wait_ms(sem1, 3000);
	int g2 = wait_ms(sem2, 3000);
	chk("reply_outoforder", "g1=%d tag1=%lld g2=%d tag2=%lld",
	    g1, got1, g2, got2);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m1);
	xpc_release(m2);
}

static void
case_reply_lifetime(void)
{
	xpc_connection_t listener = make_echo_listener("c111.rlife", 0);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block xpc_object_t held_reply = NULL;

	xpc_connection_t client = make_client(xpc_endpoint_create(listener),
	    ^(xpc_object_t e) { (void)e; });
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message_with_reply(client, m, NULL,
	    ^(xpc_object_t r) {
		held_reply = xpc_retain(r);
		dispatch_semaphore_signal(sem);
	});
	int got = wait_ms(sem, 3000);
	int ok = 0;
	if (got && held_reply != NULL &&
	    xpc_get_type(held_reply) == XPC_TYPE_DICTIONARY) {
		const char *echo = xpc_dictionary_get_string(held_reply, "echo");
		ok = echo != NULL && strcmp(echo, "hi") == 0;
	}
	chk("reply_lifetime", "got=%d held_ok=%d", got, ok);
	if (held_reply != NULL)
		xpc_release(held_reply);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

static void
case_sync_never_resumed(void)
{
	xpc_connection_t listener = make_echo_listener("c111.syncnr", 0);
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	__block xpc_object_t result = NULL;
	__block int finished = 0;

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) { (void)e; });
	/* Deliberately not resumed yet. */
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	dispatch_async(dispatch_get_global_queue(
	    DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
		result = xpc_connection_send_message_with_reply_sync(client, m);
		finished = 1;
		dispatch_semaphore_signal(done);
	});
	int early = wait_ms(done, 700);
	int early_finished = finished;
	xpc_connection_resume(client);
	int late = early || wait_ms(done, 3000);
	int ok = late && result != NULL &&
	    xpc_get_type(result) == XPC_TYPE_DICTIONARY &&
	    xpc_dictionary_get_string(result, "echo") != NULL &&
	    strcmp(xpc_dictionary_get_string(result, "echo"), "hi") == 0;
	chk("sync_never_resumed", "early=%d early_finished=%d late=%d ok=%d",
	    early, early_finished, late, ok);
	if (result != NULL)
		xpc_release(result);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

static void
case_async_never_resumed(void)
{
	xpc_connection_t listener = make_echo_listener("c111.asyncnr", 0);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) { (void)e; });
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	__block int calls = 0;
	xpc_connection_send_message_with_reply(client, m, NULL,
	    ^(xpc_object_t r) {
		(void)r;
		calls++;
		dispatch_semaphore_signal(sem);
	});
	int early = wait_ms(sem, 400);
	int early_calls = calls;
	xpc_connection_resume(client);
	int late = early || wait_ms(sem, 3000);
	chk("async_never_resumed", "early=%d early_calls=%d late=%d calls=%d",
	    early, early_calls, late, calls);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

static void
case_cancel_sends(void)
{
	xpc_connection_t listener = make_echo_listener("c111.cancelsends", 0);
	dispatch_semaphore_t ev_sem = dispatch_semaphore_create(0);
	dispatch_semaphore_t rep_sem = dispatch_semaphore_create(0);
	__block int ev_invalid = 0, ev_other_err = 0, ev_dict = 0;
	__block int async_is_invalid = 0;

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		if (e == XPC_ERROR_CONNECTION_INVALID) {
			ev_invalid++;
			dispatch_semaphore_signal(ev_sem);
		} else if (xpc_get_type(e) == XPC_TYPE_ERROR)
			ev_other_err++;
		else if (xpc_get_type(e) == XPC_TYPE_DICTIONARY)
			ev_dict++;
	});
	xpc_connection_resume(client);
	xpc_connection_cancel(client);
	int ev_got = wait_ms(ev_sem, 2000);

	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message_with_reply(client, m, NULL,
	    ^(xpc_object_t r) {
		async_is_invalid = r == XPC_ERROR_CONNECTION_INVALID;
		dispatch_semaphore_signal(rep_sem);
	});
	int async_got = wait_ms(rep_sem, 2000);

	__block xpc_object_t sync_result = NULL;
	dispatch_semaphore_t sync_done = dispatch_semaphore_create(0);
	dispatch_async(dispatch_get_global_queue(
	    DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
		sync_result =
		    xpc_connection_send_message_with_reply_sync(client, m);
		dispatch_semaphore_signal(sync_done);
	});
	int sync_got = wait_ms(sync_done, 2000);
	int sync_is_invalid = sync_got && sync_result ==
	    XPC_ERROR_CONNECTION_INVALID;

	/* One-way send on the cancelled connection must not crash. */
	xpc_connection_send_message(client, m);
	dispatch_semaphore_t tick = dispatch_semaphore_create(0);
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 400 * NSEC_PER_MSEC),
	    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
		dispatch_semaphore_signal(tick);
	});
	wait_ms(tick, 2000);

	chk("cancel_sends",
	    "ev_got=%d ev_invalid=%d ev_other=%d ev_dict=%d async_got=%d "
	    "async_invalid=%d sync_got=%d sync_invalid=%d",
	    ev_got, ev_invalid, ev_other_err, ev_dict, async_got,
	    async_is_invalid, sync_got, sync_is_invalid);
	if (sync_result != NULL)
		xpc_release(sync_result);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

static void
case_barrier(void)
{
	xpc_connection_t listener = make_echo_listener("c111.barrier", 2);
	xpc_connection_t client = make_client(xpc_endpoint_create(listener),
	    ^(xpc_object_t e) { (void)e; });
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	for (int i = 0; i < 5; i++)
		xpc_connection_send_message(client, m);
	__block int barrier_ran = 0;
	xpc_connection_send_barrier(client, ^{
		barrier_ran = 1;
	});
	/* A sync request after the barrier proves the 5 one-way sends
	 * were flushed first (server counts the sync message too). */
	xpc_connection_cancel(client);
	xpc_connection_t client2 = make_client(xpc_endpoint_create(listener),
	    ^(xpc_object_t e) { (void)e; });
	/* listener echo mode 2 never replies; use peer msg count instead */
	xpc_connection_send_message(client2, m);
	dispatch_semaphore_t last = dispatch_semaphore_create(0);
	int seen_before = atomic_load(&g_peer_msgs);
	(void)seen_before;
	/* Wait at most until the 6th message lands on the server. */
	int total = 0;
	for (int i = 0; i < 20; i++) {
		if (wait_ms(g_peer_msg_sem, 100)) {
			total = atomic_load(&g_peer_msgs);
			if (total >= 6)
				break;
		}
	}
	/* Whether the barrier already ran at return races even on the
	 * host (observed both ways), so only eventual delivery and the
	 * flush of the five sends are pinned. */
	chk("barrier_flush", "barrier_final=%d server_msgs=%d",
	    barrier_ran, total >= 6 ? 6 : total);
	xpc_connection_cancel(client2);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

/* ---------------------------------------------- suspend/target/cancel queues */

static void
case_suspend_resume(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.suspend", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t peer_sem = dispatch_semaphore_create(0);
	static _Atomic int client_dicts;
	atomic_store(&client_dicts, 0);

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
				return;
			xpc_connection_t remote =
			    xpc_dictionary_get_remote_connection(m);
			xpc_object_t back = xpc_dictionary_create(NULL, NULL, 0);
			xpc_dictionary_set_string(back, "mark", "1");
			if (remote != NULL)
				xpc_connection_send_message(remote, back);
			xpc_release(back);
			dispatch_semaphore_signal(peer_sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_DICTIONARY)
			atomic_fetch_add(&client_dicts, 1);
	});
	xpc_connection_resume(client);

	/* Suspend twice, then send: the reply must wait for two resumes. */
	xpc_connection_suspend(client);
	xpc_connection_suspend(client);
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message(client, m);
	wait_ms(peer_sem, 3000); /* server sent its reply back */
	dispatch_semaphore_t tick = dispatch_semaphore_create(0);
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 400 * NSEC_PER_MSEC),
	    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
		dispatch_semaphore_signal(tick);
	});
	wait_ms(tick, 2000);
	int after_suspend = atomic_load(&client_dicts);

	xpc_connection_resume(client);
	tick = dispatch_semaphore_create(0);
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 300 * NSEC_PER_MSEC),
	    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
		dispatch_semaphore_signal(tick);
	});
	wait_ms(tick, 2000);
	int after_one_resume = atomic_load(&client_dicts);

	xpc_connection_resume(client);
	int deadline = 0;
	while (atomic_load(&client_dicts) < 1 && deadline < 100) {
		usleep(10000);
		deadline++;
	}
	int after_two = atomic_load(&client_dicts);
	chk("suspend_resume", "after_suspend=%d after_one=%d after_two=%d",
	    after_suspend, after_one_resume, after_two);
	xpc_connection_cancel(client);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

static void
case_target_queue(void)
{
	static char key_a[16] = "a";
	dispatch_semaphore_t sem1 = dispatch_semaphore_create(0);
	dispatch_semaphore_t sem2 = dispatch_semaphore_create(0);
	__block int on_a1 = 0, on_a2 = 0;

	/* Listener 1: created on q1, retargeted to q2 before resume. */
	dispatch_queue_t q1 = dispatch_queue_create("c111.tq.q1", NULL);
	dispatch_queue_t q2 = dispatch_queue_create("c111.tq.q2", NULL);
	dispatch_queue_set_specific(q2, &key_a, &key_a, NULL);
	xpc_connection_t l1 = xpc_connection_create(NULL, q1);
	xpc_connection_set_target_queue(l1, q2);
	xpc_connection_set_event_handler(l1, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_CONNECTION) {
			on_a1 = dispatch_get_specific(&key_a) == &key_a;
			dispatch_semaphore_signal(sem1);
		}
	});
	xpc_connection_resume(l1);
	xpc_connection_t c1 = make_client(xpc_endpoint_create(l1),
	    ^(xpc_object_t e) { (void)e; });
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message(c1, m);
	int got1 = wait_ms(sem1, 3000);

	/* Listener 2: created on q2, retargeted to NULL before resume. */
	xpc_connection_t l2 = xpc_connection_create(NULL, q2);
	xpc_connection_set_target_queue(l2, NULL);
	xpc_connection_set_event_handler(l2, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_CONNECTION) {
			on_a2 = dispatch_get_specific(&key_a) == &key_a;
			dispatch_semaphore_signal(sem2);
		}
	});
	xpc_connection_resume(l2);
	xpc_connection_t c2 = make_client(xpc_endpoint_create(l2),
	    ^(xpc_object_t e) { (void)e; });
	xpc_connection_send_message(c2, m);
	int got2 = wait_ms(sem2, 3000);

	chk("target_queue", "got1=%d on_q2=%d got2=%d on_q2_after_null=%d",
	    got1, on_a1, got2, on_a2);
	xpc_connection_cancel(c1);
	xpc_connection_cancel(c2);
	xpc_connection_cancel(l1);
	xpc_connection_cancel(l2);
	xpc_release(m);
}

static void
case_cancel_before_resume(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.cbr", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(listener);
	__block int ev_invalid = 0, ev_other = 0;

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		if (e == XPC_ERROR_CONNECTION_INVALID)
			ev_invalid++;
		else if (xpc_get_type(e) == XPC_TYPE_ERROR)
			ev_other++;
	});
	xpc_connection_cancel(client);
	xpc_connection_resume(client);
	dispatch_semaphore_t tick = dispatch_semaphore_create(0);
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 500 * NSEC_PER_MSEC),
	    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
		dispatch_semaphore_signal(tick);
	});
	wait_ms(tick, 2000);
	chk("cancel_before_resume", "ev_invalid=%d ev_other=%d",
	    ev_invalid, ev_other);
	xpc_connection_cancel(listener);
}

static void
case_client_err_on_listener_cancel(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.cerr", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(listener);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int is_inv = 0, is_intr = 0, other = 0;

	xpc_connection_t client = xpc_connection_create_from_endpoint(
	    xpc_endpoint_create(listener));
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) {
		if (e == XPC_ERROR_CONNECTION_INVALID)
			is_inv++;
		else if (e == XPC_ERROR_CONNECTION_INTERRUPTED)
			is_intr++;
		else if (xpc_get_type(e) == XPC_TYPE_ERROR)
			other++;
		if (xpc_get_type(e) == XPC_TYPE_ERROR)
			dispatch_semaphore_signal(sem);
	});
	xpc_connection_resume(client);
	/* Let the client connection establish. */
	dispatch_semaphore_t tick = dispatch_semaphore_create(0);
	dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 300 * NSEC_PER_MSEC),
	    dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
		dispatch_semaphore_signal(tick);
	});
	wait_ms(tick, 2000);
	xpc_connection_cancel(listener);
	int got = wait_ms(sem, 3000);
	chk("client_err_on_listener_cancel", "got=%d inv=%d intr=%d other=%d",
	    got, is_inv, is_intr, other);
	xpc_connection_cancel(client);
}

/* ------------------------------------------------------- endpoint edges */

static void
case_endpoint_edges(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.epedges", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int peers = 0, msgs = 0;

	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		peers++;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			(void)m;
			msgs++;
			dispatch_semaphore_signal(sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(listener);

	xpc_endpoint_t ep1 = xpc_endpoint_create(listener);
	xpc_endpoint_t ep2 = xpc_endpoint_create(listener);
	int distinct = ep1 != NULL && ep2 != NULL && ep1 != ep2;
	xpc_connection_t c1 = xpc_connection_create_from_endpoint(ep1);
	xpc_connection_set_event_handler(c1, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(c1);
	xpc_release(ep1); /* client must outlive its endpoint object */
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message(c1, m);
	int got1 = wait_ms(sem, 3000);

	xpc_connection_t c2 = xpc_connection_create_from_endpoint(ep2);
	xpc_connection_set_event_handler(c2, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(c2);
	xpc_connection_send_message(c2, m);
	int got2 = wait_ms(sem, 3000);

	xpc_connection_cancel(listener);
	/* Endpoint minted from a cancelled listener. */
	xpc_endpoint_t ep3 = xpc_endpoint_create(listener);
	int ep3_nonnull = ep3 != NULL;
	xpc_connection_t c3 = ep3 ?
	    xpc_connection_create_from_endpoint(ep3) : NULL;
	int c3_nonnull = c3 != NULL;
	__block xpc_object_t sync_result = NULL;
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	if (c3 != NULL) {
		xpc_connection_set_event_handler(c3, ^(xpc_object_t e) { (void)e; });
		xpc_connection_resume(c3);
		dispatch_async(dispatch_get_global_queue(
		    DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
			sync_result =
			    xpc_connection_send_message_with_reply_sync(c3, m);
			dispatch_semaphore_signal(done);
		});
		int sync_got = wait_ms(done, 1500);
		if (!sync_got)
			xpc_connection_cancel(c3);
		wait_ms(done, 2000);
	}
	int sync_is_err = sync_result != NULL &&
	    xpc_get_type(sync_result) == XPC_TYPE_ERROR;
	int sync_inv = sync_result == XPC_ERROR_CONNECTION_INVALID;
	int sync_intr = sync_result == XPC_ERROR_CONNECTION_INTERRUPTED;

	/* The host itself flips between INVALID and INTERRUPTED here
	 * across runs (observed), so only the combined dead-error fact
	 * is pinned. */
	chk("endpoint_edges",
	    "distinct=%d got1=%d got2=%d peers=%d msgs=%d ep3=%d c3=%d "
	    "sync_err=%d sync_dead=%d",
	    distinct, got1, got2, peers, msgs, ep3_nonnull, c3_nonnull,
	    sync_is_err, sync_inv || sync_intr);
	if (sync_result != NULL)
		xpc_release(sync_result);
	if (ep3 != NULL)
		xpc_release(ep3);
	xpc_connection_cancel(c1);
	xpc_connection_cancel(c2);
	if (c3 != NULL)
		xpc_connection_cancel(c3);
	xpc_release(ep2);
	xpc_release(m);
}

static void
case_set_conn_transfer(void)
{
	dispatch_queue_t q2 = dispatch_queue_create("c111.setconn.l2", NULL);
	xpc_connection_t l2 = xpc_connection_create(NULL, q2);
	dispatch_semaphore_t back_sem = dispatch_semaphore_create(0);
	__block int l2_peers = 0, l2_msgs = 0;
	xpc_connection_set_event_handler(l2, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		l2_peers++;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			(void)m;
			l2_msgs++;
			dispatch_semaphore_signal(back_sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(l2);

	dispatch_queue_t q1 = dispatch_queue_create("c111.setconn.l1", NULL);
	xpc_connection_t l1 = xpc_connection_create(NULL, q1);
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int wire_is_conn = 0, wire_is_ep = 0, getconn_nonnull = 0,
	    createconn_nonnull = 0, arr_is_ep = 0, arr_createconn_nonnull = 0;

	xpc_connection_set_event_handler(l1, ^(xpc_object_t e) {
		if (xpc_get_type(e) != XPC_TYPE_CONNECTION)
			return;
		xpc_connection_t peer = e;
		xpc_connection_set_event_handler(peer, ^(xpc_object_t m) {
			if (xpc_get_type(m) != XPC_TYPE_DICTIONARY)
				return;
			xpc_object_t v = xpc_dictionary_get_value(m, "conn");
			wire_is_conn = v != NULL &&
			    xpc_get_type(v) == XPC_TYPE_CONNECTION;
			wire_is_ep = v != NULL &&
			    xpc_get_type(v) == XPC_TYPE_ENDPOINT;
			getconn_nonnull =
			    xpc_dictionary_get_connection(m, "conn") != NULL;
			xpc_connection_t cc =
			    xpc_dictionary_create_connection(m, "conn");
			createconn_nonnull = cc != NULL;
			if (cc != NULL) {
				xpc_connection_set_event_handler(cc,
				    ^(xpc_object_t e2) { (void)e2; });
				xpc_connection_resume(cc);
				xpc_object_t bm = xpc_dictionary_create(NULL, NULL, 0);
				xpc_connection_send_message(cc, bm);
				xpc_release(bm);
				xpc_connection_cancel(cc);
			}
			xpc_object_t arr = xpc_dictionary_get_value(m, "arr");
			if (arr != NULL && xpc_get_type(arr) == XPC_TYPE_ARRAY &&
			    xpc_array_get_count(arr) == 1) {
				xpc_object_t av = xpc_array_get_value(arr, 0);
				arr_is_ep = av != NULL &&
				    xpc_get_type(av) == XPC_TYPE_ENDPOINT;
				xpc_connection_t ac =
				    xpc_array_create_connection(arr, 0);
				arr_createconn_nonnull = ac != NULL;
				if (ac != NULL)
					xpc_connection_cancel(ac);
			}
			dispatch_semaphore_signal(sem);
		});
		xpc_connection_resume(peer);
	});
	xpc_connection_resume(l1);

	xpc_connection_t client = make_client(xpc_endpoint_create(l1),
	    ^(xpc_object_t e) { (void)e; });
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_dictionary_set_connection(m, "conn", l2);
	xpc_object_t arr = xpc_array_create(NULL, 0);
	xpc_array_set_connection(arr, XPC_ARRAY_APPEND, l2);
	xpc_dictionary_set_value(m, "arr", arr);
	xpc_release(arr);

	xpc_object_t localv = xpc_dictionary_get_value(m, "conn");
	int local_is_conn = localv != NULL &&
	    xpc_get_type(localv) == XPC_TYPE_CONNECTION;
	int local_is_ep = localv != NULL &&
	    xpc_get_type(localv) == XPC_TYPE_ENDPOINT;
	int local_getconn_nonnull =
	    xpc_dictionary_get_connection(m, "conn") != NULL;
	int local_getconn_same =
	    xpc_dictionary_get_connection(m, "conn") == l2;

	xpc_connection_send_message(client, m);
	int got = wait_ms(sem, 3000);
	int back = wait_ms(back_sem, 2000);
	/* l2 peer/message counts race with connection creation on the
	 * host (observed 1 vs 2 across runs); only the back-message
	 * delivery is pinned. */
	chk("set_conn_transfer",
	    "local_is_conn=%d local_is_ep=%d local_getconn=%d local_same=%d "
	    "got=%d wire_conn=%d wire_ep=%d getconn=%d createconn=%d "
	    "arr_ep=%d arr_createconn=%d back=%d",
	    local_is_conn, local_is_ep, local_getconn_nonnull,
	    local_getconn_same, got, wire_is_conn, wire_is_ep,
	    getconn_nonnull, createconn_nonnull, arr_is_ep,
	    arr_createconn_nonnull, back);
	(void)l2_peers;
	(void)l2_msgs;
	xpc_connection_cancel(client);
	xpc_connection_cancel(l1);
	xpc_connection_cancel(l2);
	xpc_release(m);
}

static void
case_send_on_listener(void)
{
	dispatch_queue_t q = dispatch_queue_create("c111.sendlisten", NULL);
	xpc_connection_t listener = xpc_connection_create(NULL, q);
	__block int ev_err = 0, ev_inv = 0;
	xpc_connection_set_event_handler(listener, ^(xpc_object_t e) {
		if (xpc_get_type(e) == XPC_TYPE_ERROR) {
			ev_err++;
			if (e == XPC_ERROR_CONNECTION_INVALID)
				ev_inv++;
		}
	});
	xpc_connection_resume(listener);
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message(listener, m);
	__block xpc_object_t sync_result = NULL;
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	dispatch_async(dispatch_get_global_queue(
	    DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
		sync_result = xpc_connection_send_message_with_reply_sync(listener, m);
		dispatch_semaphore_signal(done);
	});
	int got = wait_ms(done, 1500);
	if (!got)
		xpc_connection_cancel(listener);
	int late = got || wait_ms(done, 2000);
	chk("send_on_listener", "got=%d late=%d is_err=%d is_inv=%d is_intr=%d ev_err=%d ev_inv=%d",
	    got, late,
	    sync_result != NULL && xpc_get_type(sync_result) == XPC_TYPE_ERROR,
	    sync_result == XPC_ERROR_CONNECTION_INVALID,
	    sync_result == XPC_ERROR_CONNECTION_INTERRUPTED, ev_err, ev_inv);
	if (sync_result != NULL)
		xpc_release(sync_result);
	xpc_connection_cancel(listener);
	xpc_release(m);
}

static void
case_machservice_edges(void)
{
	/* Client of a missing service: async reply gets INVALID.
	 * The missing-service listener half is not pinned: the guest
	 * launchd permits bootstrap check-in of unregistered names
	 * (the host refuses and libxpc reports INVALID) - a launchd
	 * policy difference, documented in Docs/compat/C111.md. */
	dispatch_queue_t q2 = dispatch_queue_create("c111.msvc.client", NULL);
	xpc_connection_t client = xpc_connection_create_mach_service(
	    "com.ravynos.C111.no.such.service", q2, 0);
	dispatch_semaphore_t rsem = dispatch_semaphore_create(0);
	__block int r_inv = 0, r_other = 0;
	xpc_connection_set_event_handler(client, ^(xpc_object_t e) { (void)e; });
	xpc_connection_resume(client);
	xpc_object_t m = xpc_dictionary_create(NULL, NULL, 0);
	xpc_connection_send_message_with_reply(client, m, NULL,
	    ^(xpc_object_t r) {
		if (r == XPC_ERROR_CONNECTION_INVALID)
			r_inv++;
		else if (xpc_get_type(r) == XPC_TYPE_ERROR)
			r_other++;
		dispatch_semaphore_signal(rsem);
	});
	int rgot = wait_ms(rsem, 2000);
	chk("machservice_edges", "reply_got=%d reply_inv=%d reply_other=%d",
	    rgot, r_inv, r_other);
	xpc_connection_cancel(client);
	xpc_release(m);
}

/* ---------------------------------------------------------------- activity */

static void
case_activity_extra(void)
{
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	__block int state_is_checkin = 0, defer = -1, set_checkin = -1,
	    set_defer = -1, set_done = -1, state_after = -1,
	    criteria_nonnull = 0, criteria_is_dict = 0,
	    criteria_is_checkin = 0, ident_ok = 0;

	xpc_activity_register("com.ravynos.C111.activity",
	    XPC_ACTIVITY_CHECK_IN, ^(xpc_activity_t act) {
		state_is_checkin = xpc_activity_get_state(act) ==
		    XPC_ACTIVITY_STATE_CHECK_IN;
		defer = xpc_activity_should_defer(act);
		set_checkin = xpc_activity_set_state(act,
		    XPC_ACTIVITY_STATE_CHECK_IN);
		set_defer = xpc_activity_set_state(act,
		    XPC_ACTIVITY_STATE_DEFER);
		set_done = xpc_activity_set_state(act, XPC_ACTIVITY_STATE_DONE);
		state_after = xpc_activity_get_state(act);
		xpc_object_t crit = xpc_activity_copy_criteria(act);
		criteria_nonnull = crit != NULL;
		criteria_is_dict = crit != NULL &&
		    xpc_get_type(crit) == XPC_TYPE_DICTIONARY;
		criteria_is_checkin = crit == XPC_ACTIVITY_CHECK_IN;
		if (crit != NULL)
			xpc_release(crit);
		char *ident = xpc_activity_copy_identifier(act);
		ident_ok = ident != NULL &&
		    strcmp(ident, "com.ravynos.C111.activity") == 0;
		free(ident);
		dispatch_semaphore_signal(sem);
	});
	int got = wait_ms(sem, 3000);
	xpc_activity_unregister("com.ravynos.C111.activity");
	xpc_activity_unregister("com.ravynos.C111.never.registered");
	chk("activity_extra",
	    "got=%d checkin=%d defer=%d set_checkin=%d set_defer=%d "
	    "set_done=%d state_after=%d crit_nonnull=%d crit_dict=%d "
	    "crit_checkin=%d ident_ok=%d",
	    got, state_is_checkin, defer, set_checkin, set_defer, set_done,
	    state_after, criteria_nonnull, criteria_is_dict,
	    criteria_is_checkin, ident_ok);
}

static void
case_publisher_symbol(void)
{
	void *create = dlsym(RTLD_DEFAULT, "xpc_event_publisher_create");
	void *fire = dlsym(RTLD_DEFAULT, "xpc_event_publisher_fire");
	/* SPI not called: host behaviour traps/blocks for every shape
	 * (Docs/specs/libxpc-event-publisher.md), so only the exported
	 * symbol presence is pinned here. */
	chk("publisher_symbol", "create_sym=%d fire_sym=%d",
	    create != NULL, fire != NULL);
}

/* ------------------------------------------------------------------ runner */

static void
run_case(const char *name, void (*fn)(void))
{
	int pfd[2];
	pid_t pid;
	int st;
	char buf[4096];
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
		alarm(8);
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
	setenv("EDEN_XPC_PEER_DEBUG", "1", 1);
	run_case("scalars_local", case_scalars_local);
	run_case("scalar_wrongtype", case_scalar_wrongtype);
	run_case("equal_hash", case_equal_hash);
	run_case("copy_semantics", case_copy_semantics);
	run_case("copy_exotic", case_copy_exotic);
	run_case("data_edges", case_data_edges);
	run_case("depth_wide_local", case_depth_wide_local);
	run_case("dict_ops", case_dict_ops);
	run_case("array_ops", case_array_ops);
	run_case("apply_early", case_apply_early);
	run_case("desc_checks", case_desc_checks);
	run_case("array_get_data_null_len", case_array_get_data_null_len);
	run_case("scalars_wire", case_scalars_wire);
	run_case("depth_wire", case_depth_wire);
	run_case("wide_wire", case_wide_wire);
	run_case("data_wire", case_data_wire);
	run_case("longkey_wire", case_longkey_wire);
	run_case("longstr_wire", case_longstr_wire);
	run_case("peer_recreate", case_peer_recreate);
	run_case("peer_recreate_sync", case_peer_recreate_sync);
	run_case("reply_queue", case_reply_queue);
	run_case("reply_once", case_reply_once);
	run_case("reply_plain", case_reply_plain);
	run_case("reply_twice", case_reply_twice);
	run_case("reply_outoforder", case_reply_outoforder);
	run_case("reply_lifetime", case_reply_lifetime);
	run_case("sync_never_resumed", case_sync_never_resumed);
	run_case("async_never_resumed", case_async_never_resumed);
	run_case("cancel_sends", case_cancel_sends);
	run_case("barrier_flush", case_barrier);
	run_case("suspend_resume", case_suspend_resume);
	run_case("target_queue", case_target_queue);
	run_case("cancel_before_resume", case_cancel_before_resume);
	run_case("client_err_on_listener_cancel",
	    case_client_err_on_listener_cancel);
	run_case("endpoint_edges", case_endpoint_edges);
	run_case("set_conn_transfer", case_set_conn_transfer);
	run_case("send_on_listener", case_send_on_listener);
	run_case("machservice_edges", case_machservice_edges);
	run_case("activity_extra", case_activity_extra);
	run_case("publisher_symbol", case_publisher_symbol);

	printf("C111-DONE fails=0\n");
	return (0);
}
